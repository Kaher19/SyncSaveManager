//! Paired consoles: names in `<appdata>/consoles.txt`, secrets in the OS keyring
//! (fallback: `<appdata>/secrets.txt`, mode 0600, where no keyring is available).

use super::exchange::{Key, hex, unhex};
use crate::sync::store;
use std::io;
use std::path::Path;

pub(crate) const SERVICE: &str = "SyncSaveManager";

fn entry(id: &str) -> Option<keyring::Entry> {
    keyring::Entry::new(SERVICE, &format!("console:{id}")).ok()
}

pub(crate) fn file_store(app_data: &Path, name: &str) -> io::Result<store::Store> {
    store::load(&app_data.join(name))
}

pub(crate) fn save_private(app_data: &Path, s: &store::Store) -> io::Result<()> {
    let path = app_data.join("secrets.txt");
    store::save(&path, s)?;
    #[cfg(unix)]
    {
        use std::os::unix::fs::PermissionsExt;
        std::fs::set_permissions(&path, std::fs::Permissions::from_mode(0o600))?;
    }
    Ok(())
}

pub fn consoles(app_data: &Path) -> io::Result<store::Store> {
    file_store(app_data, "consoles.txt")
}

pub fn save(app_data: &Path, use_keyring: bool, id: &str, name: &str, secret: &Key) -> io::Result<()> {
    let in_keyring = use_keyring && entry(id).is_some_and(|e| e.set_password(&hex(secret)).is_ok());
    if !in_keyring {
        if use_keyring {
            eprintln!("warning: no OS keyring available; storing the console secret in secrets.txt");
        }
        let mut s = file_store(app_data, "secrets.txt")?;
        s.insert(id.to_string(), hex(secret));
        save_private(app_data, &s)?;
    }
    let mut c = consoles(app_data)?;
    c.insert(id.to_string(), name.to_string());
    store::save(&app_data.join("consoles.txt"), &c)
}

/// The secret of a paired console, or None if it isn't paired (or was revoked).
pub fn load(app_data: &Path, use_keyring: bool, id: &str) -> Option<Key> {
    if !consoles(app_data).ok()?.contains_key(id) {
        return None;
    }
    let from_keyring = use_keyring.then(|| entry(id)?.get_password().ok()).flatten();
    let hexed = from_keyring.or_else(|| file_store(app_data, "secrets.txt").ok()?.get(id).cloned())?;
    unhex::<32>(&hexed)
}

/// Returns false if the console wasn't paired.
pub fn revoke(app_data: &Path, use_keyring: bool, id: &str) -> io::Result<bool> {
    let mut c = consoles(app_data)?;
    let known = c.remove(id).is_some();
    store::save(&app_data.join("consoles.txt"), &c)?;
    if use_keyring && let Some(e) = entry(id) {
        let _ = e.delete_credential();
    }
    let mut s = file_store(app_data, "secrets.txt")?;
    if s.remove(id).is_some() {
        save_private(app_data, &s)?;
    }
    Ok(known)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn save_load_revoke_with_file_store() {
        let dir = std::env::temp_dir().join(format!("ssm-pairstore-{}", std::process::id()));
        let id = "0017ab123456";
        assert_eq!(load(&dir, false, id), None);
        save(&dir, false, id, "Wii 123456", &[7u8; 32]).unwrap();
        assert_eq!(load(&dir, false, id), Some([7u8; 32]));
        assert!(revoke(&dir, false, id).unwrap());
        assert_eq!(load(&dir, false, id), None);
        std::fs::remove_dir_all(dir).unwrap();
    }
}
