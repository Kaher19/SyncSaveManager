//! Line and frame encoding of docs/protocol.md.

use crate::save::{MAX_BYTES, MAX_FILES, hash::sha256_hex, id::is_valid_id, path::is_valid_rel_path};
use std::io::{self, BufRead, Read, Write};

pub const MAX_LINE: usize = 255;

/// A protocol error: `ERR <code> <message>`.
#[derive(Debug, PartialEq)]
pub struct ProtoError {
    pub code: u16,
    pub msg: String,
}

pub fn err(code: u16, msg: impl Into<String>) -> ProtoError {
    ProtoError { code, msg: msg.into() }
}

#[derive(Debug, PartialEq)]
pub enum Command {
    List,
    Manifest(String),
    Get(String),
    Put { id: String, files: usize, bytes: u64, hash: String },
    Bye,
    Status,
    AppInfo,
    GetApp,
    Check { id: String, wii: Option<String>, base_wii: Option<String> },
    Pair1 { console_id: String, commit: [u8; 32] },
    Pair2 { pk_wii: [u8; 32] },
    PairWait,
    Auth { console_id: String, nonce_wii: [u8; 16] },
    AuthOk { proof: [u8; 32] },
    Titles(Vec<String>),
}

/// Most IDs one TITLES line may carry (5 bytes each, within MAX_LINE).
pub const MAX_TITLES: usize = 40;

impl Command {
    /// Commands allowed before AUTHOK.
    pub fn is_pre_auth(&self) -> bool {
        matches!(self, Command::Auth { .. } | Command::AuthOk { .. } | Command::Pair1 { .. } | Command::Pair2 { .. } | Command::PairWait | Command::Bye)
    }
}

/// 12 lowercase hex digits (the Wii's MAC).
pub fn is_console_id(s: &str) -> bool {
    s.len() == 12 && s.bytes().all(|b| matches!(b, b'0'..=b'9' | b'a'..=b'f'))
}

fn key_arg(s: &str) -> Result<[u8; 32], ProtoError> {
    crate::pair::exchange::unhex::<32>(s).ok_or_else(|| err(400, "malformed key"))
}

fn console_arg(s: &str) -> Result<String, ProtoError> {
    if is_console_id(s) { Ok(s.to_string()) } else { Err(err(400, "malformed console id")) }
}

fn is_hash(s: &str) -> bool {
    s.len() == 64 && s.bytes().all(|b| matches!(b, b'0'..=b'9' | b'a'..=b'f'))
}

/// A hash or `-` (absent).
fn opt_hash(s: &str) -> Result<Option<String>, ProtoError> {
    match s {
        "-" => Ok(None),
        h if is_hash(h) => Ok(Some(h.to_string())),
        _ => Err(err(400, "malformed hash")),
    }
}

fn id_arg(s: &str) -> Result<String, ProtoError> {
    if is_valid_id(s) { Ok(s.to_string()) } else { Err(err(422, "invalid game ID")) }
}

pub fn parse_command(line: &str) -> Result<Command, ProtoError> {
    let parts: Vec<&str> = line.split(' ').collect();
    match parts.as_slice() {
        ["LIST"] => Ok(Command::List),
        ["BYE"] => Ok(Command::Bye),
        ["STATUS"] => Ok(Command::Status),
        ["APPINFO"] => Ok(Command::AppInfo),
        ["GETAPP"] => Ok(Command::GetApp),
        ["PAIR1", id, commit] => Ok(Command::Pair1 { console_id: console_arg(id)?, commit: key_arg(commit)? }),
        ["PAIR2", pk] => Ok(Command::Pair2 { pk_wii: key_arg(pk)? }),
        ["PAIRWAIT"] => Ok(Command::PairWait),
        ["AUTH", id, nonce] => Ok(Command::Auth {
            console_id: console_arg(id)?,
            nonce_wii: crate::pair::exchange::unhex::<16>(nonce).ok_or_else(|| err(400, "malformed nonce"))?,
        }),
        ["AUTHOK", proof] => Ok(Command::AuthOk { proof: key_arg(proof)? }),
        ["CHECK", id, wii, base] => {
            Ok(Command::Check { id: id_arg(id)?, wii: opt_hash(wii)?, base_wii: opt_hash(base)? })
        }
        ["MANIFEST", id] => Ok(Command::Manifest(id_arg(id)?)),
        ["GET", id] => Ok(Command::Get(id_arg(id)?)),
        ["PUT", id, n, bytes, hash] => {
            let id = id_arg(id)?;
            let (files, bytes) = match (n.parse::<usize>(), bytes.parse::<u64>()) {
                (Ok(f), Ok(b)) if is_hash(hash) => (f, b),
                _ => return Err(err(400, "malformed PUT")),
            };
            if files > MAX_FILES || bytes > MAX_BYTES {
                return Err(err(413, "save exceeds limits"));
            }
            Ok(Command::Put { id, files, bytes, hash: hash.to_string() })
        }
        ["TITLES", ids @ ..] if (1..=MAX_TITLES).contains(&ids.len()) => {
            Ok(Command::Titles(ids.iter().map(|i| id_arg(i)).collect::<Result<_, _>>()?))
        }
        _ => Err(err(400, "unknown or malformed command")),
    }
}

/// Reads one `\n`-terminated line (at most MAX_LINE bytes). None at clean EOF.
pub fn read_line(r: &mut impl BufRead) -> io::Result<Option<String>> {
    let mut buf = Vec::new();
    let n = r.take(MAX_LINE as u64 + 1).read_until(b'\n', &mut buf)?;
    if n == 0 {
        return Ok(None);
    }
    if buf.pop() != Some(b'\n') {
        return Err(io::Error::new(io::ErrorKind::InvalidData, "line too long or truncated"));
    }
    String::from_utf8(buf)
        .map(Some)
        .map_err(|_| io::Error::new(io::ErrorKind::InvalidData, "non-UTF-8 line"))
}

pub fn write_frame(w: &mut impl Write, path: &str, data: &[u8]) -> io::Result<()> {
    write!(w, "FILE {} {} {}\n", sha256_hex(data), data.len(), path)?;
    w.write_all(data)
}

/// Reads and verifies one file frame. `budget` is the byte allowance left for this save.
pub fn read_frame(r: &mut impl BufRead, budget: u64) -> Result<(String, Vec<u8>), ProtoError> {
    let line = read_line(r)
        .map_err(|e| err(400, e.to_string()))?
        .ok_or_else(|| err(400, "connection closed mid-save"))?;
    let mut it = line.splitn(4, ' ');
    let (tag, sha, size, path) = (it.next(), it.next(), it.next(), it.next());
    let (sha, size, path) = match (tag, sha, size.and_then(|s| s.parse::<u64>().ok()), path) {
        (Some("FILE"), Some(sha), Some(size), Some(path)) if is_hash(sha) => (sha, size, path),
        _ => return Err(err(400, "malformed FILE frame")),
    };
    if size > budget {
        return Err(err(413, "save exceeds limits"));
    }
    let mut data = vec![0u8; size as usize];
    r.read_exact(&mut data).map_err(|_| err(400, "connection closed mid-file"))?;
    if !is_valid_rel_path(path) {
        return Err(err(422, format!("invalid path {path:?}")));
    }
    if sha256_hex(&data) != sha {
        return Err(err(422, format!("hash mismatch for {path:?}")));
    }
    Ok((path.to_string(), data))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parses_commands() {
        let h = "a".repeat(64);
        assert_eq!(parse_command("LIST"), Ok(Command::List));
        assert_eq!(parse_command("GET RSPE"), Ok(Command::Get("RSPE".into())));
        assert_eq!(
            parse_command(&format!("PUT RSPE 2 10 {h}")),
            Ok(Command::Put { id: "RSPE".into(), files: 2, bytes: 10, hash: h.clone() })
        );
        assert_eq!(
            parse_command(&format!("CHECK RSPE {h} -")),
            Ok(Command::Check { id: "RSPE".into(), wii: Some(h.clone()), base_wii: None })
        );
        assert_eq!(parse_command("CHECK RSPE xyz -").unwrap_err().code, 400);
        assert_eq!(parse_command("GET ../x").unwrap_err().code, 422);
        assert_eq!(parse_command("get RSPE").unwrap_err().code, 400);
        assert_eq!(parse_command("TITLES RSPE RMCE"), Ok(Command::Titles(vec!["RSPE".into(), "RMCE".into()])));
        assert_eq!(parse_command("TITLES").unwrap_err().code, 400);
        assert_eq!(parse_command("TITLES ../x").unwrap_err().code, 422);
        assert_eq!(parse_command(&vec!["RSPE"; 41].join(" ").replacen("RSPE", "TITLES RSPE", 1)).unwrap_err().code, 400);
        assert_eq!(parse_command(&format!("PUT RSPE 999 10 {h}")).unwrap_err().code, 413);
        assert_eq!(parse_command("PUT RSPE 1 10 nothex").unwrap_err().code, 400);
    }

    #[test]
    fn frame_round_trip_and_rejections() {
        let mut buf = Vec::new();
        write_frame(&mut buf, "sub/a.dat", b"hello").unwrap();
        let (p, d) = read_frame(&mut buf.as_slice(), 100).unwrap();
        assert_eq!((p.as_str(), d.as_slice()), ("sub/a.dat", &b"hello"[..]));

        assert_eq!(read_frame(&mut buf.as_slice(), 3).unwrap_err().code, 413);

        let mut bad = Vec::new();
        write_frame(&mut bad, "../evil", b"x").unwrap();
        assert_eq!(read_frame(&mut bad.as_slice(), 100).unwrap_err().code, 422);

        let mut tampered = buf.clone();
        *tampered.last_mut().unwrap() = b'X';
        assert_eq!(read_frame(&mut tampered.as_slice(), 100).unwrap_err().code, 422);
    }
}
