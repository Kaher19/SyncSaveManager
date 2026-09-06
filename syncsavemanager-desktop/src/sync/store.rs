//! `<appdata>/state.txt` and `settings.txt`: `key=value` lines, same format as the Wii's state.txt.

use std::collections::BTreeMap;
use std::io;
use std::path::Path;

pub type Store = BTreeMap<String, String>;

pub fn parse(text: &str) -> Store {
    text.lines()
        .filter_map(|l| l.split_once('='))
        .filter(|(k, _)| !k.is_empty())
        .map(|(k, v)| (k.to_string(), v.trim_end_matches('\r').to_string()))
        .collect()
}

pub fn format(store: &Store) -> String {
    store
        .iter()
        .filter(|(k, v)| !k.contains(['=', '\n']) && !v.contains('\n'))
        .map(|(k, v)| format!("{k}={v}\n"))
        .collect()
}

/// Missing file = empty store.
pub fn load(path: &Path) -> io::Result<Store> {
    match std::fs::read_to_string(path) {
        Ok(t) => Ok(parse(&t)),
        Err(e) if e.kind() == io::ErrorKind::NotFound => Ok(Store::new()),
        Err(e) => Err(e),
    }
}

/// Written to a sibling temp file and renamed, so a crash never leaves half a file.
pub fn save(path: &Path, store: &Store) -> io::Result<()> {
    if let Some(dir) = path.parent() {
        std::fs::create_dir_all(dir)?;
    }
    let tmp = path.with_extension("tmp");
    std::fs::write(&tmp, format(store))?;
    std::fs::rename(tmp, path)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn round_trip_and_bad_lines() {
        let s = parse("base_cloud.RSPE=abc\r\njunk\n=x\nmode=automatic\n");
        assert_eq!(s.len(), 2);
        assert_eq!(parse(&format(&s)), s);
        let dir = std::env::temp_dir().join(format!("ssm-store-{}", std::process::id()));
        let p = dir.join("state.txt");
        assert!(load(&p).unwrap().is_empty());
        save(&p, &s).unwrap();
        assert_eq!(load(&p).unwrap(), s);
        std::fs::remove_dir_all(dir).unwrap();
    }
}
