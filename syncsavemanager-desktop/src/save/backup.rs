//! App data folder, timestamped backups, and Dolphin process detection.

use std::io;
use std::path::{Path, PathBuf};
use std::time::{SystemTime, UNIX_EPOCH};

/// `%APPDATA%\SyncSaveManager` on Windows, `$XDG_DATA_HOME/SyncSaveManager` (or
/// `~/.local/share/SyncSaveManager`) elsewhere.
pub fn app_data_dir() -> PathBuf {
    let env = |k: &str| std::env::var_os(k).map(PathBuf::from);
    let base = if cfg!(windows) {
        env("APPDATA")
    } else {
        env("XDG_DATA_HOME").or_else(|| env("HOME").map(|h| h.join(".local/share")))
    };
    base.unwrap_or_else(|| PathBuf::from(".")).join("SyncSaveManager")
}

/// UTC `YYYYMMDD-HHMMSS` for `secs` since the Unix epoch.
pub fn timestamp(secs: u64) -> String {
    let (days, rem) = (secs / 86_400, secs % 86_400);
    // civil-from-days (Howard Hinnant), valid for dates after 1970
    let z = days as i64 + 719_468;
    let era = z / 146_097;
    let doe = z - era * 146_097;
    let yoe = (doe - doe / 1460 + doe / 36_524 - doe / 146_096) / 365;
    let doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    let mp = (5 * doy + 2) / 153;
    let d = doy - (153 * mp + 2) / 5 + 1;
    let m = if mp < 10 { mp + 3 } else { mp - 9 };
    let y = yoe + era * 400 + i64::from(m <= 2);
    format!("{y:04}{m:02}{d:02}-{:02}{:02}{:02}", rem / 3600, rem % 3600 / 60, rem % 60)
}

pub fn now_timestamp() -> String {
    timestamp(SystemTime::now().duration_since(UNIX_EPOCH).map(|d| d.as_secs()).unwrap_or(0))
}

/// Copies the directory tree `src` to `dst` (created). Regular files and dirs only.
pub fn copy_tree(src: &Path, dst: &Path) -> io::Result<()> {
    std::fs::create_dir_all(dst)?;
    for entry in std::fs::read_dir(src)? {
        let entry = entry?;
        let ty = entry.file_type()?;
        let to = dst.join(entry.file_name());
        if ty.is_dir() {
            copy_tree(&entry.path(), &to)?;
        } else if ty.is_file() {
            std::fs::copy(entry.path(), to)?;
        }
    }
    Ok(())
}

/// Copies `data_dir` to `<app_data>/backups/<id>/<timestamp>/` and returns that path.
pub fn backup(app_data: &Path, id: &str, data_dir: &Path) -> io::Result<PathBuf> {
    let base = app_data.join("backups").join(id);
    let mut dst = base.join(now_timestamp());
    let mut n = 1;
    while dst.exists() {
        dst = base.join(format!("{}-{n}", now_timestamp()));
        n += 1;
    }
    copy_tree(data_dir, &dst)?;
    Ok(dst)
}

/// True if a Dolphin process is running on this machine.
/// shortcut: under WSL this only sees Linux processes, not a Windows Dolphin.exe; fine for native builds.
pub fn dolphin_running() -> bool {
    use sysinfo::{ProcessRefreshKind, ProcessesToUpdate, RefreshKind, System};
    let Ok(mut sys) = System::new_with_specifics(RefreshKind::nothing()) else {
        return false;
    };
    sys.refresh_processes_specifics(ProcessesToUpdate::All, true, ProcessRefreshKind::nothing());
    sys.processes().values().any(|p| {
        let name = p.name().to_string_lossy().to_lowercase();
        matches!(name.as_str(), "dolphin.exe" | "dolphin-emu" | "dolphin-emu-nogui" | "dolphin")
    })
}

#[cfg(test)]
mod tests {
    use super::timestamp;

    #[test]
    fn formats_utc_timestamps() {
        assert_eq!(timestamp(0), "19700101-000000");
        assert_eq!(timestamp(951_782_400), "20000229-000000");
        assert_eq!(timestamp(1_796_593_259), "20261206-214059");
    }
}
