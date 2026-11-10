//! PUT: receive a whole save, verify it, back up the old one, swap the new one in.

use super::Ctx;
use super::proto::{ProtoError, err, read_frame};
use crate::save::{MAX_BYTES, backup, dolphin, hash, id};
use std::fs;
use std::io::BufRead;
use std::path::Path;

/// Reads `files` frames from `r` and replaces the save `id`. Returns the new content hash.
pub fn put(
    ctx: &Ctx,
    r: &mut impl BufRead,
    id: &str,
    files: usize,
    bytes: u64,
    want: &str,
) -> Result<String, ProtoError> {
    let mut received = Vec::with_capacity(files);
    let mut budget = bytes.min(MAX_BYTES);
    for _ in 0..files {
        let (path, data) = read_frame(r, budget)?;
        budget -= data.len() as u64;
        received.push(hash::SaveFile { path, data });
    }
    if budget != 0 {
        return Err(err(422, "byte count does not match the header"));
    }
    let got = hash::content_hash(&mut received); // also sorts by path
    if received.windows(2).any(|w| w[0].path == w[1].path) {
        return Err(err(422, "duplicate path"));
    }
    if got != want {
        return Err(err(422, "save hash does not match"));
    }
    if backup::dolphin_running() {
        return Err(err(409, "Dolphin is running; close it and retry"));
    }

    let _guard = ctx.put_lock.lock().unwrap_or_else(|e| e.into_inner());
    if !id::is_valid_id(id) {
        return Err(err(422, "invalid ID"));
    }
    install(&ctx.dolphin, &ctx.app_data, id, &received).map_err(|e| err(500, format!("write failed: {e}")))?;
    Ok(got)
}

/// Replaces Dolphin's save `id` (a valid ID4) with `files`: stage, back up the old save, swap.
/// The caller holds `put_lock` and has verified the content.
pub fn install(dolphin_dir: &Path, app_data: &Path, id: &str, files: &[hash::SaveFile]) -> std::io::Result<()> {
    let hex = id::id_to_hex(id).ok_or_else(|| std::io::Error::other("invalid ID"))?;
    swap_in(app_data, id, &dolphin::titles_dir(dolphin_dir).join(hex), files)
}

fn swap_in(app_data: &Path, id: &str, title: &Path, files: &[hash::SaveFile]) -> std::io::Result<()> {
    // Staged next to the target so the final renames never cross filesystems.
    let (data, new, old) = (title.join("data"), title.join("data.ssm-new"), title.join("data.ssm-old"));
    for stale in [&new, &old] {
        if stale.exists() {
            fs::remove_dir_all(stale)?;
        }
    }
    for f in files {
        let to = new.join(&f.path);
        fs::create_dir_all(to.parent().unwrap_or(&new))?;
        fs::write(to, &f.data)?;
    }
    fs::create_dir_all(&new)?; // a save with zero files is still a dir
    let had_data = data.exists();
    if had_data {
        backup::backup(app_data, id, &data)?;
        fs::rename(&data, &old)?;
    }
    if let Err(e) = fs::rename(&new, &data) {
        if had_data {
            fs::rename(&old, &data)?;
        }
        return Err(e);
    }
    if had_data {
        fs::remove_dir_all(&old)?;
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use crate::save::hash;
    use crate::server::proto::{read_line, write_frame};
    use crate::server::tests::{fixture_dolphin, start};
    use std::io::Write;

    fn put_line(files: &[(&str, &[u8])], hash: &str) -> Vec<u8> {
        let bytes: usize = files.iter().map(|f| f.1.len()).sum();
        let mut out = format!("PUT RSPE {} {bytes} {hash}\n", files.len()).into_bytes();
        for (p, d) in files {
            write_frame(&mut out, p, d).unwrap();
        }
        out
    }

    #[test]
    fn put_replaces_save_and_keeps_backup() {
        let root = fixture_dolphin("put");
        let srv = start(root.clone());
        let (mut r, mut w) = srv.login();
        let new: &[(&str, &[u8])] = &[("data.bin", b"new data"), ("sub/x.dat", b"x")];
        let mut sf: Vec<_> =
            new.iter().map(|(p, d)| hash::SaveFile { path: p.to_string(), data: d.to_vec() }).collect();
        let h = hash::content_hash(&mut sf);

        // Bad hash: rejected, save untouched.
        w.write_all(&put_line(new, &"0".repeat(64))).unwrap();
        assert!(read_line(&mut r).unwrap().unwrap().starts_with("ERR 422 "));
        let data = crate::save::dolphin::find(&root, "RSPE").unwrap().data_dir;
        assert_eq!(std::fs::read(data.join("data.bin")).unwrap(), b"hello wii\n");

        let (mut r, mut w) = srv.login(); // a failed PUT ends the session
        w.write_all(&put_line(new, &h)).unwrap();
        assert_eq!(read_line(&mut r).unwrap().unwrap(), format!("OK {h}"));
        assert_eq!(hash::summarize(&data).unwrap().hash, h);
        let backups: Vec<_> = std::fs::read_dir(root.join("appdata/backups/RSPE")).unwrap().collect();
        assert_eq!(backups.len(), 1);
        let b = backups[0].as_ref().unwrap().path();
        assert_eq!(std::fs::read(b.join("data.bin")).unwrap(), b"hello wii\n");
        std::fs::remove_dir_all(root).unwrap();
    }
}
