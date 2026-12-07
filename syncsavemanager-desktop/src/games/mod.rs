//! Game details for display: GameTDB first, then the save's own banner, then the ID.

pub mod tdb;

use std::collections::HashMap;
use std::io::Read;
use std::path::{Path, PathBuf};
use std::sync::RwLock;
use std::time::{Duration, SystemTime};

pub use tdb::GameInfo;

const MAX_AGE: Duration = Duration::from_secs(30 * 24 * 3600);

struct Db {
    games: HashMap<String, GameInfo>,
    date: SystemTime,
}

static DB: RwLock<Option<Db>> = RwLock::new(None);

/// Download again when there is no copy or it's older than 30 days.
fn stale(age: Option<Duration>) -> bool {
    age.is_none_or(|a| a > MAX_AGE)
}

fn load(file: &Path, lang: &str) {
    let (Ok(xml), Ok(meta)) = (std::fs::read_to_string(file), std::fs::metadata(file)) else { return };
    let date = meta.modified().unwrap_or(SystemTime::UNIX_EPOCH);
    *DB.write().unwrap() = Some(Db { games: tdb::parse(&xml, lang), date });
}

fn download(lang: &str) -> Result<String, String> {
    let url = format!("https://www.gametdb.com/wiitdb.zip?LANG={lang}");
    let bytes = reqwest::blocking::get(url).and_then(|r| r.error_for_status()).and_then(|r| r.bytes()).map_err(|e| e.to_string())?;
    let mut zip = zip::ZipArchive::new(std::io::Cursor::new(bytes)).map_err(|e| e.to_string())?;
    let mut xml = String::new();
    zip.by_name("wiitdb.xml").map_err(|e| e.to_string())?.read_to_string(&mut xml).map_err(|e| e.to_string())?;
    if !xml.contains("<WiiTDB") {
        return Err("not a wiitdb.xml".into());
    }
    Ok(xml)
}

/// Loads the cached GameTDB file and refreshes it in the background when stale. Never blocks; failures keep the old copy.
pub fn start(app_data: PathBuf) {
    std::thread::spawn(move || {
        let lang = if crate::ui::i18n::spanish() { "ES" } else { "EN" };
        let dir = app_data.join("gametdb");
        let file = dir.join("wiitdb.xml");
        load(&file, lang);
        let age = std::fs::metadata(&file).and_then(|m| m.modified()).ok().and_then(|t| t.elapsed().ok());
        if !stale(age) {
            return;
        }
        let tmp = dir.join("wiitdb.xml.tmp");
        match download(lang).and_then(|xml| {
            std::fs::create_dir_all(&dir).and_then(|_| std::fs::write(&tmp, xml)).and_then(|_| std::fs::rename(&tmp, &file)).map_err(|e| e.to_string())
        }) {
            Ok(()) => load(&file, lang),
            Err(e) => eprintln!("GameTDB: {e}"),
        }
    });
}

/// When the GameTDB data in use was downloaded, if any.
pub fn db_date() -> Option<SystemTime> {
    DB.read().unwrap().as_ref().map(|d| d.date)
}

/// Details for a game. `titles` is Dolphin's `title/00010000` folder, for the banner fallback.
pub fn info(id: &str, titles: &Path) -> GameInfo {
    if let Some(g) = DB.read().unwrap().as_ref().and_then(|d| d.games.get(id)).filter(|g| !g.title.is_empty()) {
        return g.clone();
    }
    let banner = crate::save::id::id_to_hex(id)
        .and_then(|hex| std::fs::read(titles.join(hex).join("data").join("banner.bin")).ok())
        .and_then(|b| crate::save::banner::title(&b));
    GameInfo { title: banner.unwrap_or_else(|| id.to_string()), ..Default::default() }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn refreshes_after_thirty_days() {
        assert!(stale(None));
        assert!(!stale(Some(Duration::from_secs(29 * 24 * 3600))));
        assert!(stale(Some(Duration::from_secs(31 * 24 * 3600))));
    }

    #[test]
    fn lookup_falls_back_to_banner_then_id() {
        let dir = std::env::temp_dir().join(format!("ssm-games-{}", std::process::id()));
        let data = dir.join("57465346").join("data"); // WFSF
        std::fs::create_dir_all(&data).unwrap();
        std::fs::write(data.join("banner.bin"), crate::save::banner::fixture("Fan Disc")).unwrap();
        *DB.write().unwrap() = Some(Db { games: tdb::parse("<game name=\"x\"><id>RSPE01</id><locale lang=\"EN\"><title>Wii Sports</title></locale></game>", "EN"), date: SystemTime::now() });
        assert_eq!(info("RSPE", &dir).title, "Wii Sports");
        assert_eq!(info("WFSF", &dir).title, "Fan Disc");
        assert_eq!(info("RZZE", &dir).title, "RZZE");
        std::fs::remove_dir_all(&dir).unwrap();
    }
}
