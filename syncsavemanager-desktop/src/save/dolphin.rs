//! Dolphin user folder detection and save listing (spec/SPEC-desktop-server.md).

use super::{hash, id::hex_to_id};
use std::path::{Path, PathBuf};

/// Candidate Dolphin user folders for this OS, most likely first.
pub fn candidates() -> Vec<PathBuf> {
    let env = |k: &str| std::env::var_os(k).map(PathBuf::from);
    let mut c = Vec::new();
    if cfg!(windows) {
        c.extend(env("USERPROFILE").map(|h| h.join("Documents").join("Dolphin Emulator")));
        c.extend(env("APPDATA").map(|a| a.join("Dolphin Emulator")));
    } else if cfg!(target_os = "macos") {
        c.extend(env("HOME").map(|h| h.join("Library/Application Support/Dolphin")));
    } else {
        let data = env("XDG_DATA_HOME").or_else(|| env("HOME").map(|h| h.join(".local/share")));
        c.extend(data.map(|d| d.join("dolphin-emu")));
        c.extend(env("HOME").map(|h| h.join(".var/app/org.DolphinEmu.dolphin-emu/data/dolphin-emu")));
    }
    c
}

/// The override if given, otherwise the first candidate that contains `Wii/`.
pub fn pick(overridden: Option<PathBuf>, candidates: &[PathBuf]) -> Option<PathBuf> {
    overridden.or_else(|| candidates.iter().find(|c| c.join("Wii").is_dir()).cloned())
}

/// `<user>/Wii/title/00010000`.
pub fn titles_dir(user: &Path) -> PathBuf {
    user.join("Wii").join("title").join("00010000")
}

/// A save found in Dolphin's folder.
pub struct Save {
    pub id: String,
    pub data_dir: PathBuf,
}

/// Every `<hex>/data` with a valid ID, sorted by ID. Prints a warning for skipped names.
pub fn saves(user: &Path) -> std::io::Result<Vec<Save>> {
    let mut out = Vec::new();
    let dir = titles_dir(user);
    if !dir.is_dir() {
        return Ok(out);
    }
    for entry in std::fs::read_dir(dir)? {
        let entry = entry?;
        let name = entry.file_name().to_string_lossy().into_owned();
        let data_dir = entry.path().join("data");
        match hex_to_id(&name) {
            Some(id) if data_dir.is_dir() => out.push(Save { id, data_dir }),
            Some(_) => {}
            None => eprintln!("warning: skipping title dir {name:?} (not a valid game ID)"),
        }
    }
    out.sort_by(|a, b| a.id.cmp(&b.id));
    Ok(out)
}

/// Finds one save by ID.
pub fn find(user: &Path, id: &str) -> Option<Save> {
    let hex = super::id::id_to_hex(id)?;
    let data_dir = titles_dir(user).join(hex).join("data");
    data_dir.is_dir().then(|| Save { id: id.to_string(), data_dir })
}

/// `<ID4> <hash> <files> <bytes>` line used by `list` and the LIST command.
pub fn list_line(save: &Save) -> std::io::Result<String> {
    let s = hash::summarize(&save.data_dir)?;
    Ok(format!("{} {} {} {}", save.id, s.hash, s.files, s.bytes))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn override_wins_then_first_candidate_with_wii_dir() {
        let tmp = std::env::temp_dir().join(format!("ssm-dolphin-{}", std::process::id()));
        let (a, b) = (tmp.join("a"), tmp.join("b"));
        std::fs::create_dir_all(b.join("Wii")).unwrap();
        std::fs::create_dir_all(&a).unwrap();
        let cands = vec![a.clone(), b.clone()];
        assert_eq!(pick(None, &cands), Some(b));
        assert_eq!(pick(Some(a.clone()), &cands), Some(a));
        assert_eq!(pick(None, &[tmp.join("missing")]), None);
        std::fs::remove_dir_all(tmp).unwrap();
    }
}
