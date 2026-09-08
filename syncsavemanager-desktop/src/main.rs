mod save;
mod server;
mod sync;

use std::net::UdpSocket;
use std::path::PathBuf;
use std::process::ExitCode;

const USAGE: &str = "usage: syncsavemanager-desktop <list|serve|listen> [--dolphin-dir DIR]";

fn main() -> ExitCode {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let dolphin_override = args
        .iter()
        .position(|a| a == "--dolphin-dir")
        .and_then(|i| args.get(i + 1))
        .map(PathBuf::from);
    let result = match args.first().map(String::as_str) {
        Some("list") => dolphin_dir(dolphin_override).and_then(|d| list(&d)),
        Some("serve") => dolphin_dir(dolphin_override).and_then(serve),
        Some("listen") => listen(),
        _ => {
            eprintln!("{USAGE}");
            return ExitCode::from(2);
        }
    };
    match result {
        Ok(()) => ExitCode::SUCCESS,
        Err(e) => {
            eprintln!("error: {e}");
            ExitCode::FAILURE
        }
    }
}

fn dolphin_dir(overridden: Option<PathBuf>) -> std::io::Result<PathBuf> {
    save::dolphin::pick(overridden, &save::dolphin::candidates()).ok_or_else(|| {
        std::io::Error::new(
            std::io::ErrorKind::NotFound,
            "Dolphin user folder not found; pass --dolphin-dir",
        )
    })
}

/// Prints `<ID4> <hash> <files> <bytes>` for every Dolphin save.
fn list(user: &std::path::Path) -> std::io::Result<()> {
    for s in save::dolphin::saves(user)? {
        match save::dolphin::list_line(&s) {
            Ok(line) => println!("{line}"),
            Err(e) => eprintln!("warning: {} skipped: {e}", s.id),
        }
    }
    Ok(())
}

/// Runs the LAN server until killed.
fn serve(dolphin: PathBuf) -> std::io::Result<()> {
    let udp = UdpSocket::bind(("0.0.0.0", server::discovery::PORT))?;
    std::thread::spawn(|| {
        if let Err(e) = server::discovery::run(udp, server::TCP_PORT) {
            eprintln!("discovery stopped: {e}");
        }
    });
    let listener = std::net::TcpListener::bind(("0.0.0.0", server::TCP_PORT))?;
    println!(
        "serving {} on tcp/{} (discovery on udp/{})",
        dolphin.display(),
        server::TCP_PORT,
        server::discovery::PORT
    );
    server::serve_on(listener, std::sync::Arc::new(server::Ctx::new(dolphin, save::backup::app_data_dir())))
}

/// T3 spike: print every datagram that reaches the discovery port.
fn listen() -> std::io::Result<()> {
    let port = server::discovery::PORT;
    let sock = UdpSocket::bind(("0.0.0.0", port))?;
    println!("listening on udp/{port}");
    let mut buf = [0u8; 512];
    loop {
        let (n, from) = sock.recv_from(&mut buf)?;
        println!("{from}: {}", String::from_utf8_lossy(&buf[..n]).trim_end());
    }
}
