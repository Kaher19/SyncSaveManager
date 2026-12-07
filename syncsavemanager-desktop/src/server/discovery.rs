//! UDP discovery responder (docs/protocol.md, "Discovery").

use std::net::UdpSocket;

pub const PORT: u16 = 48200;

/// The reply to send for `datagram`, or None if it isn't a v1 HELLO.
pub fn reply_for(datagram: &[u8], tcp_port: u16, host: &str) -> Option<String> {
    (datagram == b"SYNCSAVEMANAGER_HELLO v1\n")
        .then(|| format!("SYNCSAVEMANAGER_HERE v1 {tcp_port} {host}\n"))
}

/// Best-effort machine name for the reply.
pub fn host_name() -> String {
    std::env::var("COMPUTERNAME")
        .or_else(|_| std::env::var("HOSTNAME"))
        .ok()
        .or_else(|| std::fs::read_to_string("/etc/hostname").ok())
        .map(|h| h.trim().to_string())
        .filter(|h| !h.is_empty())
        .unwrap_or_else(|| "PC".to_string())
}

/// Answers HELLOs forever.
pub fn run(sock: UdpSocket, tcp_port: u16, seen: impl Fn(std::net::IpAddr)) -> std::io::Result<()> {
    let host = host_name();
    let mut buf = [0u8; 512];
    loop {
        let (n, from) = sock.recv_from(&mut buf)?;
        if let Some(reply) = reply_for(&buf[..n], tcp_port, &host) {
            println!("discovery: HELLO from {from}");
            seen(from.ip());
            sock.send_to(reply.as_bytes(), from)?;
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn answers_only_v1_hello() {
        assert_eq!(
            reply_for(b"SYNCSAVEMANAGER_HELLO v1\n", 48201, "My PC").as_deref(),
            Some("SYNCSAVEMANAGER_HERE v1 48201 My PC\n")
        );
        for bad in [&b"SYNCSAVEMANAGER_HELLO v2\n"[..], b"SYNCSAVEMANAGER_HELLO v1", b"", b"hello"] {
            assert_eq!(reply_for(bad, 48201, "x"), None);
        }
    }
}
