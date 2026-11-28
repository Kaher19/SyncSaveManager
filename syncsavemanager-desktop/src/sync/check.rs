//! CHECK and STATUS (spec/SPEC-sync-engine.md, "Protocol additions").

use super::state::{CloudView, Decision, Input, Replica, State, decide, new_bases};
use super::store;
use crate::save::{dolphin, hash};
use std::io;
use std::path::Path;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Mode {
    Automatic,
    Ask,
    BackupOnly,
}

impl Mode {
    pub fn parse(s: &str) -> Mode {
        match s {
            "ask" => Mode::Ask,
            "backup_only" => Mode::BackupOnly,
            _ => Mode::Automatic,
        }
    }
    pub fn as_str(self) -> &'static str {
        match self {
            Mode::Automatic => "automatic",
            Mode::Ask => "ask",
            Mode::BackupOnly => "backup_only",
        }
    }
}

/// What the Wii should do about a decision.
pub fn wii_action(d: &Decision, mode: Mode) -> &'static str {
    let action = match d.source {
        _ if d.state == State::Conflict => "ask",
        None => "none",
        Some(Replica::Cloud) => "wait",
        Some(Replica::Pc) if d.targets.contains(&Replica::Wii) => "get",
        Some(Replica::Wii) if d.targets.contains(&Replica::Pc) => "put",
        Some(_) => "none",
    };
    if mode == Mode::BackupOnly && matches!(action, "get" | "put") { "none" } else { action }
}

pub fn mode(app_data: &Path) -> io::Result<Mode> {
    Ok(Mode::parse(store::load(&app_data.join("settings.txt"))?.get("mode").map_or("", |s| s)))
}

pub fn set_mode(app_data: &Path, m: Mode) -> io::Result<()> {
    let path = app_data.join("settings.txt");
    let mut s = store::load(&path)?;
    s.insert("mode".into(), m.as_str().into());
    store::save(&path, &s)
}

/// `OK <mode> <cloud_state> <last_cloud_sync|->`.
pub fn status_line(app_data: &Path, cloud_state: &str, last_sync: Option<&str>) -> io::Result<String> {
    Ok(format!("OK {} {cloud_state} {}", mode(app_data)?.as_str(), last_sync.unwrap_or("-")))
}

/// Runs the state function for one game and returns `OK <state> <action> <new_base_wii|->`.
/// Stores a new `base_cloud` when the PC and cloud agree.
pub fn check_line(
    dolphin_dir: &Path,
    app_data: &Path,
    id: &str,
    wii: Option<&str>,
    base_wii: Option<&str>,
    cloud: CloudView,
) -> io::Result<String> {
    let pc = match dolphin::find(dolphin_dir, id) {
        Some(s) => Some(hash::summarize(&s.data_dir)?.hash),
        None => None,
    };
    let state_path = app_data.join("state.txt");
    let mut st = store::load(&state_path)?;
    let key = format!("base_cloud.{id}");
    let input = Input {
        wii,
        pc: pc.as_deref(),
        cloud,
        base_wii,
        base_cloud: st.get(&key).map(String::as_str),
    };
    let d = decide(&input);
    let action = wii_action(&d, mode(app_data)?);
    let (new_wii, new_cloud) = new_bases(&input);
    if let Some(b) = new_cloud.filter(|b| st.get(&key) != Some(b)) {
        st.insert(key, b);
        store::save(&state_path, &st)?;
    }
    Ok(format!("OK {} {action} {}", d.state.as_str(), new_wii.as_deref().unwrap_or("-")))
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::sync::state::Replica::*;

    #[test]
    fn actions_for_the_wii() {
        let dec = |state, source, targets: Vec<Replica>| Decision { state, source, targets };
        let a = Mode::Automatic;
        assert_eq!(wii_action(&dec(State::Conflict, None, vec![]), a), "ask");
        assert_eq!(wii_action(&dec(State::NoCloud, None, vec![]), a), "none");
        assert_eq!(wii_action(&dec(State::PendingUpload, Some(Pc), vec![Wii]), a), "get");
        assert_eq!(wii_action(&dec(State::PendingUpload, Some(Wii), vec![Pc, Cloud]), a), "put");
        assert_eq!(wii_action(&dec(State::PendingUpload, Some(Pc), vec![Cloud]), a), "none");
        assert_eq!(wii_action(&dec(State::PendingDownload, Some(Cloud), vec![Wii, Pc]), a), "wait");
        assert_eq!(wii_action(&dec(State::PendingUpload, Some(Wii), vec![Pc]), Mode::BackupOnly), "none");
        assert_eq!(wii_action(&dec(State::Conflict, None, vec![]), Mode::BackupOnly), "ask");
    }
}
