// Release builds on Windows are GUI apps (no console window); CLI commands re-attach to the caller's console.
#![cfg_attr(all(windows, not(debug_assertions)), windows_subsystem = "windows")]

mod cloud;
mod games;
mod pair;
mod save;
mod server;
mod sync;
mod ui;

use std::net::UdpSocket;
use std::path::PathBuf;
use std::process::ExitCode;

const USAGE: &str = "usage: syncsavemanager-desktop [list|serve|listen|connect|disconnect|cloud list|cloud push ID|cloud pull ID] (no command: open the window) [--dolphin-dir DIR]";

#[cfg(windows)]
fn attach_console() {
    #[link(name = "kernel32")]
    unsafe extern "system" {
        fn AttachConsole(pid: u32) -> i32;
    }
    // SAFETY: plain Win32 call; failing (no parent console) is fine.
    unsafe { AttachConsole(u32::MAX) }; // ATTACH_PARENT_PROCESS
}

fn main() -> ExitCode {
    let args: Vec<String> = std::env::args().skip(1).collect();
    #[cfg(windows)]
    if args.first().is_some_and(|a| a != "--dolphin-dir") {
        attach_console();
    }
    let dolphin_override = args
        .iter()
        .position(|a| a == "--dolphin-dir")
        .and_then(|i| args.get(i + 1))
        .map(PathBuf::from);
    let result = match args.first().map(String::as_str) {
        Some("list") => dolphin_dir(dolphin_override).and_then(|d| list(&d)),
        Some("connect") => connect(&save::backup::app_data_dir()),
        Some("disconnect") => cloud::auth::disconnect(&save::backup::app_data_dir(), true).map(|_| println!("Disconnected from Google Drive.")),
        Some("cloud") => dolphin_dir(dolphin_override.clone()).and_then(|d| cloud_cmd(&d, &args[1..])),
        Some("serve") => dolphin_dir(dolphin_override).and_then(serve),
        Some("listen") => listen(),
        None | Some("--dolphin-dir") => ui::run(dolphin_dir(dolphin_override)),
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
/// Starts discovery, the TCP server and the cloud worker; shared by `serve` and the window.
pub fn start_services(dolphin: PathBuf) -> std::io::Result<std::sync::Arc<server::Ctx>> {
    let udp = UdpSocket::bind(("0.0.0.0", server::discovery::PORT))?;
    let listener = std::net::TcpListener::bind(("0.0.0.0", server::TCP_PORT))?;
    println!(
        "serving {} on tcp/{} (discovery on udp/{})",
        dolphin.display(),
        server::TCP_PORT,
        server::discovery::PORT
    );
    if cloud::oauth_client().is_none() {
        println!("Google Drive: not available in this build (no OAuth client ID; see oauth.env.example)");
    }
    games::start(save::backup::app_data_dir());
    let ctx = std::sync::Arc::new(server::Ctx::new(dolphin, save::backup::app_data_dir(), true));
    let c = ctx.clone();
    std::thread::spawn(move || {
        if let Err(e) = server::discovery::run(udp, server::TCP_PORT, |ip| c.saw_wii(ip)) {
            eprintln!("discovery stopped: {e}");
        }
    });
    if cloud::oauth_client().is_some() {
        let c = ctx.clone();
        std::thread::spawn(move || cloud::worker::run(&c));
    }
    let c = ctx.clone();
    std::thread::spawn(move || {
        if let Err(e) = server::serve_on(listener, c) {
            eprintln!("server stopped: {e}");
            std::process::exit(1);
        }
    });
    Ok(ctx)
}

fn serve(dolphin: PathBuf) -> std::io::Result<()> {
    let ctx = start_services(dolphin)?;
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
            [w @ ("approve" | "reject")] => match ctx.decide_pairing(*w == "approve")? {
                Some(name) => println!("{name} paired."),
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
            ["connect"] => {
                connect(app_data)?;
                ctx.cloud_kick.store(true, std::sync::atomic::Ordering::SeqCst);
            }
            ["disconnect"] => {
                cloud::auth::disconnect(app_data, ctx.use_keyring)?;
                ctx.cloud_kick.store(true, std::sync::atomic::Ordering::SeqCst);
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

/// Manual cloud transfers (T24 check): `cloud list`, `cloud push ID`, `cloud pull ID`.
fn cloud_cmd(dolphin: &std::path::Path, args: &[String]) -> std::io::Result<()> {
    let app_data = save::backup::app_data_dir();
    let Some(session) = cloud::auth::Session::load(&app_data, true) else {
        eprintln!("Google Drive isn't connected (run connect first)");
        return Ok(());
    };
    let mut drive = cloud::drive::Drive::new(session);
    let run = |drive: &mut cloud::drive::Drive| -> Result<(), cloud::CloudError> {
        let saves = drive.saves()?;
        let other = |e: std::io::Error| cloud::CloudError::Other(e.to_string());
        match args.iter().map(String::as_str).collect::<Vec<_>>().as_slice() {
            ["list"] => {
                for (id, s) in &saves {
                    println!("{id} {} rev {} {} bytes", s.content_sha256, s.revision, s.size);
                }
            }
            ["push", id] => {
                let s = save::dolphin::find(dolphin, id).ok_or_else(|| cloud::CloudError::Other(format!("{id}: no save in Dolphin")))?;
                let mut files = save::hash::read_save(&s.data_dir).map_err(other)?;
                println!("{id}: uploaded {}", drive.upload_save(id, &mut files, saves.get(*id))?);
            }
            ["pull", id] => {
                let s = saves.get(*id).ok_or_else(|| cloud::CloudError::Other(format!("{id}: not in the cloud")))?;
                if save::backup::dolphin_running() {
                    return Err(cloud::CloudError::Other("Dolphin is running; close it first".into()));
                }
                let files = drive.download_save(s)?;
                server::put::install(dolphin, &app_data, id, &files).map_err(other)?;
                println!("{id}: installed {} (old save backed up)", s.content_sha256);
            }
            _ => eprintln!("usage: cloud list | cloud push <ID4> | cloud pull <ID4>"),
        }
        Ok(())
    };
    if let Err(e) = run(&mut drive) {
        eprintln!("Google Drive: {e}");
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
