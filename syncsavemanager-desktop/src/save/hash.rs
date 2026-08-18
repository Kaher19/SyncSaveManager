//! Canonical content hash of a save (spec/SPEC-save-hash.md).

use super::{MAX_BYTES, MAX_FILES, path::is_valid_rel_path};
use sha2::{Digest, Sha256};
use std::io;
use std::path::Path;

const TAG: &[u8] = b"SSM-HASH-1\0";

/// One file of a save: relative path and contents.
pub struct SaveFile {
    pub path: String,
    pub data: Vec<u8>,
}

/// Hash, file count and total bytes of a save.
#[derive(Debug, PartialEq)]
pub struct Summary {
    pub hash: String,
    pub files: usize,
    pub bytes: u64,
}

/// SHA-256 of `data` as lowercase hex (per-file frame hash).
pub fn sha256_hex(data: &[u8]) -> String {
    Sha256::digest(data).iter().map(|b| format!("{b:02x}")).collect()
}

/// Canonical hash of `files` (any order); lowercase hex.
pub fn content_hash(files: &mut [SaveFile]) -> String {
    files.sort_by(|a, b| a.path.as_bytes().cmp(b.path.as_bytes()));
    let mut h = Sha256::new();
    h.update(TAG);
    for f in files.iter() {
        h.update((f.path.len() as u32).to_be_bytes());
        h.update(f.path.as_bytes());
        h.update((f.data.len() as u64).to_be_bytes());
        h.update(&f.data);
    }
    h.finalize().iter().map(|b| format!("{b:02x}")).collect()
}

/// Reads every regular file under `dir` (the save's `data/`), enforcing path rules and limits.
/// Symlinks and other non-regular entries are an error, never followed.
pub fn read_save(dir: &Path) -> io::Result<Vec<SaveFile>> {
    let mut out = Vec::new();
    let mut total = 0u64;
    walk(dir, "", &mut out, &mut total)?;
    Ok(out)
}

fn walk(dir: &Path, prefix: &str, out: &mut Vec<SaveFile>, total: &mut u64) -> io::Result<()> {
    for entry in std::fs::read_dir(dir)? {
        let entry = entry?;
        let name = entry.file_name().into_string().map_err(|_| invalid("non-UTF-8 file name"))?;
        let rel = if prefix.is_empty() { name } else { format!("{prefix}/{name}") };
        if !is_valid_rel_path(&rel) {
            return Err(invalid(&format!("invalid path in save: {rel:?}")));
        }
        let ty = entry.file_type()?;
        if ty.is_dir() {
            walk(&entry.path(), &rel, out, total)?;
        } else if ty.is_file() {
            let data = std::fs::read(entry.path())?;
            *total += data.len() as u64;
            if out.len() >= MAX_FILES || *total > MAX_BYTES {
                return Err(invalid("save exceeds file-count or size limit"));
            }
            out.push(SaveFile { path: rel, data });
        } else {
            return Err(invalid(&format!("not a regular file: {rel:?}")));
        }
    }
    Ok(())
}

/// Hash, count and size of the save in `dir`.
pub fn summarize(dir: &Path) -> io::Result<Summary> {
    let mut files = read_save(dir)?;
    let bytes = files.iter().map(|f| f.data.len() as u64).sum();
    Ok(Summary { files: files.len(), bytes, hash: content_hash(&mut files) })
}

fn invalid(msg: &str) -> io::Error {
    io::Error::new(io::ErrorKind::InvalidData, msg.to_string())
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::path::PathBuf;

    fn vectors() -> PathBuf {
        PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../testdata/hash-vectors")
    }

    #[test]
    fn matches_shared_vectors() {
        let expected = std::fs::read_to_string(vectors().join("expected.txt")).unwrap();
        for line in expected.lines() {
            let (case, want) = line.split_once(' ').unwrap();
            let got = if case == "empty" {
                content_hash(&mut [])
            } else {
                summarize(&vectors().join(case)).unwrap().hash
            };
            assert_eq!(got, want, "vector {case}");
        }
    }

    #[test]
    fn order_of_input_does_not_matter() {
        let mk = |p: &str, d: &[u8]| SaveFile { path: p.into(), data: d.to_vec() };
        let a = content_hash(&mut [mk("b", b"2"), mk("a", b"1")]);
        let b = content_hash(&mut [mk("a", b"1"), mk("b", b"2")]);
        assert_eq!(a, b);
    }
}
