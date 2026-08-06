mod save;

use std::net::UdpSocket;
use std::path::PathBuf;
use std::process::ExitCode;

/// UDP discovery port (ecosystem spec §5.1, provisional).
const DISCOVERY_PORT: u16 = 48200;

const USAGE: &str = "usage: syncsavemanager-desktop <list|listen> [--dolphin-dir DIR]";

fn main() -> ExitCode {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let dolphin_override = args
        .iter()
        .position(|a| a == "--dolphin-dir")
        .and_then(|i| args.get(i + 1))
        .map(PathBuf::from);
    let result = match args.first().map(String::as_str) {
        Some("list") => dolphin_dir(dolphin_override).and_then(|d| list(&d)),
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

/// T3 spike: print every datagram that reaches the discovery port.
fn listen() -> std::io::Result<()> {
    let sock = UdpSocket::bind(("0.0.0.0", DISCOVERY_PORT))?;
    println!("listening on udp/{DISCOVERY_PORT}");
    let mut buf = [0u8; 512];
    loop {
        let (n, from) = sock.recv_from(&mut buf)?;
        println!("{from}: {}", String::from_utf8_lossy(&buf[..n]).trim_end());
    }
}
