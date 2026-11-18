//! The Wii app bundled with the PC app: APPINFO and GETAPP (spec/SPEC-wii-self-update.md).

use crate::save::hash::sha256_hex;
use std::path::{Path, PathBuf};

pub const MAX_APP: u64 = 16 * 1024 * 1024;
const MARKER: &[u8] = b"SSM-VERSION:";

/// The version embedded in a boot.dol as `SSM-VERSION:<digits and dots>\0`.
pub fn version_of(dol: &[u8]) -> Option<String> {
    let at = dol.windows(MARKER.len()).position(|w| w == MARKER)? + MARKER.len();
    let rest = &dol[at..];
    let v = &rest[..rest.iter().position(|&b| b == 0)?];
    let ok = !v.is_empty() && v.len() <= 32 && v.iter().all(|b| b.is_ascii_digit() || *b == b'.');
    ok.then(|| String::from_utf8_lossy(v).into_owned())
}

pub struct Bundle {
    pub bytes: Vec<u8>,
    pub version: String,
    pub sha256: String,
}

fn candidates(app_data: &Path) -> Vec<PathBuf> {
    let mut c = Vec::new();
    if let Some(dir) = std::env::current_exe().ok().and_then(|e| e.parent().map(Path::to_path_buf)) {
        c.push(dir.join("wii/boot.dol"));
    }
    c.push(app_data.join("wii/boot.dol"));
    c
}

/// The bundled boot.dol, if one exists, fits the limit and carries a version.
pub fn bundle(app_data: &Path) -> Option<Bundle> {
    let path = candidates(app_data).into_iter().find(|p| p.is_file())?;
    if std::fs::metadata(&path).ok()?.len() > MAX_APP {
        return None;
    }
    let bytes = std::fs::read(path).ok()?;
    let version = version_of(&bytes)?;
    let sha256 = sha256_hex(&bytes);
    Some(Bundle { bytes, version, sha256 })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn finds_the_version_marker() {
        assert_eq!(version_of(b"\x00junkSSM-VERSION:1.2.10\x00more").as_deref(), Some("1.2.10"));
        assert_eq!(version_of(b"SSM-VERSION:1.2"), None); // no terminator
        assert_eq!(version_of(b"SSM-VERSION:\x00"), None);
        assert_eq!(version_of(b"SSM-VERSION:1;rm\x00"), None);
        assert_eq!(version_of(b"nothing here"), None);
    }
}
