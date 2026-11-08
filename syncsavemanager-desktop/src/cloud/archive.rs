//! save.zip and manifest.json (spec "Drive layout"). Pure: bytes in, bytes out.

use crate::save::hash::SaveFile;
use crate::save::path::is_valid_rel_path;
use crate::save::{MAX_BYTES, MAX_FILES};
use std::io::{Cursor, Read, Write};
use zip::write::SimpleFileOptions;

/// The files of `data/`, paths relative to it, deflated.
pub fn zip(files: &[SaveFile]) -> std::io::Result<Vec<u8>> {
    let mut w = zip::ZipWriter::new(Cursor::new(Vec::new()));
    let opts = SimpleFileOptions::default().compression_method(zip::CompressionMethod::Deflated);
    for f in files {
        w.start_file(f.path.as_str(), opts).map_err(std::io::Error::other)?;
        w.write_all(&f.data)?;
    }
    Ok(w.finish().map_err(std::io::Error::other)?.into_inner())
}

/// Unpacks a save.zip with the same rules as PUT: safe relative paths, no duplicates, limits.
pub fn unzip(bytes: &[u8]) -> Result<Vec<SaveFile>, String> {
    let mut a = zip::ZipArchive::new(Cursor::new(bytes)).map_err(|e| format!("bad zip: {e}"))?;
    if a.len() > MAX_FILES {
        return Err("too many files".into());
    }
    let mut out: Vec<SaveFile> = Vec::new();
    let mut budget = MAX_BYTES;
    for i in 0..a.len() {
        let mut f = a.by_index(i).map_err(|e| format!("bad zip entry: {e}"))?;
        if f.is_dir() {
            continue;
        }
        let path = f.name().map_err(|e| format!("bad zip name: {e}"))?.to_string();
        if !is_valid_rel_path(&path) || out.iter().any(|o| o.path == path) {
            return Err(format!("unsafe or duplicate path: {path}"));
        }
        let mut data = Vec::new();
        // The header's size can lie, so cap the actual read.
        (&mut f).take(budget + 1).read_to_end(&mut data).map_err(|e| format!("bad zip data: {e}"))?;
        if data.len() as u64 > budget {
            return Err("save too big".into());
        }
        budget -= data.len() as u64;
        out.push(SaveFile { path, data });
    }
    Ok(out)
}

#[derive(serde::Serialize, serde::Deserialize, Debug, PartialEq)]
pub struct Manifest {
    pub schema_version: u32,
    pub game_id: String,
    pub content_sha256: String,
    pub blob_sha256: String,
    pub size: u64,
    pub file_count: usize,
    pub updated_at: String,
    pub origin_device: String,
    pub revision: u64,
}

/// `YYYYMMDD-HHMMSS` (backup::timestamp) as ISO 8601 UTC.
pub fn iso(ts: &str) -> String {
    let d = |r: std::ops::Range<usize>| ts.get(r).unwrap_or("00");
    format!("{}-{}-{}T{}:{}:{}Z", d(0..4), d(4..6), d(6..8), d(9..11), d(11..13), d(13..15))
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::save::hash::content_hash;

    fn f(p: &str, d: &[u8]) -> SaveFile {
        SaveFile { path: p.into(), data: d.to_vec() }
    }

    #[test]
    fn round_trip_keeps_the_hash() {
        let mut files = vec![f("banner.bin", b"b"), f("sub/x.dat", &[0u8; 5000]), f("empty", b"")];
        let h = content_hash(&mut files);
        let mut back = unzip(&zip(&files).unwrap()).unwrap();
        assert_eq!(content_hash(&mut back), h);
        assert_eq!(iso("20261207-101502"), "2026-12-07T10:15:02Z");
    }

    #[test]
    fn rejects_unsafe_archives() {
        for bad in ["../x", "/abs", "a/../../b"] {
            assert!(unzip(&zip(&[f(bad, b"x")]).unwrap()).is_err(), "{bad}");
        }
        assert!(unzip(b"not a zip").is_err());
    }
}
