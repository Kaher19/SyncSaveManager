mod save;

use std::net::UdpSocket;
use std::process::ExitCode;

/// UDP discovery port (ecosystem spec §5.1, provisional).
const DISCOVERY_PORT: u16 = 48200;

fn main() -> ExitCode {
    match std::env::args().nth(1).as_deref() {
        Some("listen") => match listen() {
            Ok(()) => ExitCode::SUCCESS,
            Err(e) => {
                eprintln!("listen failed: {e}");
                ExitCode::FAILURE
            }
        },
        _ => {
            eprintln!("usage: syncsavemanager-desktop listen");
            ExitCode::from(2)
        }
    }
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
