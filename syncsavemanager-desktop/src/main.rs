mod cloud;
mod pair;
mod save;
mod server;
mod sync;

use std::net::UdpSocket;
use std::path::PathBuf;
use std::process::ExitCode;

const USAGE: &str = "usage: syncsavemanager-desktop <list|serve|listen|connect|disconnect> [--dolphin-dir DIR]";

fn main() -> ExitCode {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let dolphin_override = args
        .iter()
        .position(|a| a == "--dolphin-dir")
        .and_then(|i| args.get(i + 1))
        .map(PathBuf::from);
    let result = match args.first().map(String::as_str) {
        Some("list") => dolphin_dir(dolphin_override).and_then(|d| list(&d)),
        Some("connect") => connect(&save::backup::app_data_dir()),
        Some("disconnect") => cloud::auth::disconnect(&save::backup::app_data_dir(), true).map(|_| println!("Disconnected from Google Drive.")),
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
    // shortcut: a one-off check until the cloud worker (T25) keeps the state.
    match cloud::auth::Session::load(&save::backup::app_data_dir(), true) {
        _ if cloud::oauth_client().is_none() => {
            println!("Google Drive: not available in this build (no OAuth client ID; see oauth.env.example)")
        }
        None => println!("Google Drive: not connected (type connect)"),
        Some(s) => match cloud::drive::Drive::new(s).root() {
            Ok(_) => println!("Google Drive: connected"),
            Err(e) => println!("Google Drive: {e}"),
        },
    }
    let ctx = std::sync::Arc::new(server::Ctx::new(dolphin, save::backup::app_data_dir(), true));
    let c = ctx.clone();
    std::thread::spawn(move || {
        if let Err(e) = server::serve_on(listener, c) {
            eprintln!("server stopped: {e}");
            std::process::exit(1);
        }
    });
    println!("{CONSOLE_HELP}");
    for line in std::io::stdin().lines() {
        let line = line?;
        let words: Vec<&str> = line.split_whitespace().collect();
        let app_data = &ctx.app_data;
        match words.as_slice() {
            ["pair"] => {
                ctx.pairing().open();
                println!("Pairing open for {} s: choose \"Pair\" on the Wii.", pair::WINDOW.as_secs());
            }
            [w @ ("approve" | "reject")] => match ctx.pairing().decide(*w == "approve") {
                Some(a) => {
                    let name = pair::console_name(&a.console_id);
                    pair::store::save(app_data, ctx.use_keyring, &a.console_id, &name, &a.secret)?;
                    println!("{name} paired.");
                }
                None if *w == "reject" => println!("Rejected."),
                None => println!("No pairing request is waiting (or the window closed)."),
            },
            ["consoles"] => {
                for (id, name) in pair::store::consoles(app_data)? {
                    println!("{id}  {name}");
                }
            }
            ["revoke", id] => {
                let known = pair::store::revoke(app_data, ctx.use_keyring, id)?;
                println!("{}", if known { "Revoked." } else { "No such console." });
            }
            ["connect"] => connect(app_data)?,
            ["disconnect"] => {
                cloud::auth::disconnect(app_data, ctx.use_keyring)?;
                println!("Disconnected from Google Drive.");
            }
            ["quit"] => return Ok(()),
            [] => {}
            _ => println!("{CONSOLE_HELP}"),
        }
    }
    Ok(())
}

const CONSOLE_HELP: &str =
    "commands: pair | approve | reject | consoles | revoke <console_id> | connect | disconnect | quit";

/// Signs in to Google once (browser) and makes sure the Drive folder exists.
fn connect(app_data: &std::path::Path) -> std::io::Result<()> {
    std::fs::create_dir_all(app_data)?;
    let r = cloud::auth::connect(app_data, true).and_then(|s| cloud::drive::Drive::new(s).root());
    match r {
        Ok(_) => println!("Connected to Google Drive. Saves go to the SyncSaveManager folder."),
        Err(e) => eprintln!("Google Drive: {e}"),
    }
    Ok(())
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
