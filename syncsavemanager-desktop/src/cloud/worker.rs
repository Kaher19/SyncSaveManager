//! The cloud as a replica (spec "The cloud as a replica"): one thread keeps the cloud view and runs
//! the PC ↔ cloud pass on startup, after a PUT, when Dolphin closes, and every minute.

use super::CloudError;
use super::auth::Session;
use super::drive::{CloudSave, Drive};
use crate::save::{backup, dolphin, hash};
use crate::server::Ctx;
use crate::sync::check::{Mode, mode};
use crate::sync::state::{CloudView, Decision, Input, Replica, State, decide, new_bases};
use crate::sync::store;
use std::collections::{BTreeSet, HashMap};
use std::sync::atomic::Ordering;
use std::time::{Duration, Instant};

#[derive(Clone, Copy, Debug, PartialEq, Eq, Default)]
pub enum Global {
    Active,
    #[default]
    Disabled,
    NoSession,
    Offline,
    Error,
}

impl Global {
    pub fn as_str(self) -> &'static str {
        match self {
            Global::Active => "active",
            Global::Disabled => "disabled",
            Global::NoSession => "no_session",
            Global::Offline => "offline",
            Global::Error => "error",
        }
    }
}

/// What CHECK and STATUS read: the last listing and the global state (§17.1).
#[derive(Default)]
pub struct CloudStatus {
    pub global: Global,
    pub saves: HashMap<String, CloudSave>,
    /// `YYYYMMDD-HHMMSS` UTC of the last pass that finished.
    pub last_sync: Option<String>,
    /// The Google account, for the PC window only (never sent to the Wii).
    pub account: Option<String>,
    /// What the worker is doing right now: (msgid with one %s, game ID), for the window.
    pub activity: Option<(&'static str, String)>,
    /// Why the last pass failed, shown in the window when the state is `error`.
    pub last_error: Option<String>,
}

impl CloudStatus {
    /// The cloud as the state function sees it for one game.
    pub fn view(&self, id: &str) -> CloudViewOwned {
        match self.global {
            Global::Active => CloudViewOwned::Present(self.saves.get(id).map(|s| s.content_sha256.clone())),
            Global::Disabled => CloudViewOwned::Disabled,
            _ => CloudViewOwned::Unavailable,
        }
    }
}

/// `CloudView` without the borrow, so it can outlive the status lock.
pub enum CloudViewOwned {
    Disabled,
    Unavailable,
    Present(Option<String>),
}

impl CloudViewOwned {
    pub fn as_view(&self) -> CloudView<'_> {
        match self {
            CloudViewOwned::Disabled => CloudView::Disabled,
            CloudViewOwned::Unavailable => CloudView::Unavailable,
            CloudViewOwned::Present(h) => CloudView::Present(h.as_deref()),
        }
    }
}

#[derive(Debug, PartialEq, Eq)]
pub enum Action {
    None,
    Upload,
    Download,
    /// A download that must wait: Dolphin is running, or the mode never writes Dolphin.
    Held,
    Conflict,
}

/// What the PC does with the cloud for one decision (made with no Wii in the picture).
pub fn plan(d: &Decision, mode: Mode, dolphin_running: bool) -> Action {
    match d.source {
        _ if d.state == State::Conflict => Action::Conflict,
        Some(Replica::Pc) if d.targets.contains(&Replica::Cloud) => Action::Upload,
        Some(Replica::Cloud) if d.targets.contains(&Replica::Pc) => {
            if mode == Mode::BackupOnly || dolphin_running { Action::Held } else { Action::Download }
        }
        _ => Action::None,
    }
}

fn other(e: impl std::fmt::Display) -> CloudError {
    CloudError::Other(e.to_string())
}

fn pc_hash(ctx: &Ctx, id: &str) -> Result<Option<String>, CloudError> {
    match dolphin::find(&ctx.dolphin, id) {
        Some(s) => Ok(Some(hash::summarize(&s.data_dir).map_err(other)?.hash)),
        None => Ok(None),
    }
}

/// One PC ↔ cloud pass over every game the PC or the cloud has.
fn pass(ctx: &Ctx, drive: &mut Drive) -> Result<(), CloudError> {
    if ctx.cloud().account.is_none() {
        let email = drive.email().ok();
        ctx.cloud().account = email;
    }
    let saves = drive.saves()?;
    {
        // Drive answered: show the session as active now, not only after every transfer is done.
        let mut status = ctx.cloud();
        status.global = Global::Active;
        status.saves = saves.clone();
        status.last_error = None;
    }
    let mut ids: BTreeSet<String> = saves.keys().cloned().collect();
    ids.extend(dolphin::saves(&ctx.dolphin).map_err(other)?.into_iter().map(|s| s.id));
    let mode = mode(&ctx.app_data).map_err(other)?;
    let running = backup::dolphin_running();
    let state_path = ctx.app_data.join("state.txt");
    for id in &ids {
        // shortcut: held for the whole game, transfers included, so a Wii PUT/CHECK waits; saves are small.
        let _guard = ctx.put_lock.lock().unwrap_or_else(|e| e.into_inner());
        let pc = pc_hash(ctx, id)?;
        let st = store::load(&state_path).map_err(other)?;
        let base = st.get(&format!("base_cloud.{id}")).cloned();
        let cloud = saves.get(id);
        let input = Input {
            pc: pc.as_deref(),
            cloud: CloudView::Present(cloud.map(|c| c.content_sha256.as_str())),
            base_cloud: base.as_deref(),
            ..Default::default()
        };
        let action = plan(&decide(&input), mode, running);
        ctx.cloud().activity = match action {
            Action::Upload => Some(("Uploading %s to Google Drive...", id.clone())),
            Action::Download => Some(("Downloading %s from Google Drive...", id.clone())),
            _ => None,
        };
        match action {
            Action::Upload => {
                let s = dolphin::find(&ctx.dolphin, id).ok_or_else(|| other("save vanished"))?;
                let mut files = hash::read_save(&s.data_dir).map_err(other)?;
                drive.upload_save(id, &mut files, cloud)?;
                println!("Google Drive: {id} uploaded");
            }
            Action::Download => {
                let files = drive.download_save(cloud.ok_or_else(|| other("cloud save vanished"))?)?;
                crate::server::put::install(&ctx.dolphin, &ctx.app_data, id, &files).map_err(other)?;
                println!("Google Drive: {id} downloaded (old save backed up)");
            }
            Action::Conflict => println!("Google Drive: {id} differs between the PC and the cloud (conflict)"),
            Action::Held | Action::None => {}
        }
    }
    // Bases move only on equality observed in a fresh listing (a remote change mid-upload shows up here).
    ctx.cloud().activity = None;
    let saves = drive.saves()?;
    let _guard = ctx.put_lock.lock().unwrap_or_else(|e| e.into_inner());
    let mut st = store::load(&state_path).map_err(other)?;
    let before = st.clone();
    for id in &ids {
        let pc = pc_hash(ctx, id)?;
        let input = Input {
            pc: pc.as_deref(),
            cloud: CloudView::Present(saves.get(id).map(|c| c.content_sha256.as_str())),
            ..Default::default()
        };
        if let (_, Some(b)) = new_bases(&input) {
            st.insert(format!("base_cloud.{id}"), b);
        }
    }
    if st != before {
        store::save(&state_path, &st).map_err(other)?;
    }
    let mut status = ctx.cloud();
    status.global = Global::Active;
    status.saves = saves;
    status.last_sync = Some(backup::now_timestamp());
    Ok(())
}

/// The user's choice for a PC <-> cloud conflict (desktop-ui): keep the PC's copy (upload over the
/// cloud) or the cloud's (back up, then install into Dolphin). The worker then sets the base.
pub fn resolve(ctx: &Ctx, id: &str, keep_pc: bool) -> Result<(), CloudError> {
    let session = Session::load(&ctx.app_data, ctx.use_keyring).ok_or(CloudError::NoSession)?;
    let mut drive = Drive::new(session);
    let saves = drive.saves()?;
    let _guard = ctx.put_lock.lock().unwrap_or_else(|e| e.into_inner());
    if keep_pc {
        let s = dolphin::find(&ctx.dolphin, id).ok_or_else(|| other("no save in Dolphin"))?;
        let mut files = hash::read_save(&s.data_dir).map_err(other)?;
        drive.upload_save(id, &mut files, saves.get(id))?;
    } else {
        if backup::dolphin_running() {
            return Err(other("Dolphin is running; close it first"));
        }
        let files = drive.download_save(saves.get(id).ok_or_else(|| other("not in the cloud"))?)?;
        crate::server::put::install(&ctx.dolphin, &ctx.app_data, id, &files).map_err(other)?;
    }
    ctx.cloud_kick.store(true, Ordering::SeqCst);
    Ok(())
}

fn set_global(ctx: &Ctx, g: Global) {
    let mut s = ctx.cloud();
    if s.global != g {
        println!("Google Drive: {}", g.as_str().replace('_', " "));
    }
    s.global = g;
}

/// Runs forever on its own thread.
pub fn run(ctx: &Ctx) {
    const BASE: Duration = Duration::from_secs(60);
    let mut drive: Option<Drive> = None;
    let mut interval = BASE;
    let mut due = Instant::now();
    let mut was_running = backup::dolphin_running();
    let mut last_poll = Instant::now();
    let mut reload = true;
    loop {
        std::thread::sleep(Duration::from_secs(1));
        if last_poll.elapsed() >= Duration::from_secs(5) {
            last_poll = Instant::now();
            let running = backup::dolphin_running();
            if was_running && !running {
                due = Instant::now(); // Dolphin just closed (§15.7)
            }
            was_running = running;
        }
        if ctx.cloud_kick.swap(false, Ordering::SeqCst) {
            due = Instant::now();
            reload = true;
            interval = BASE;
        }
        if Instant::now() < due {
            continue;
        }
        if reload || drive.is_none() {
            drive = Session::load(&ctx.app_data, ctx.use_keyring).map(Drive::new);
            reload = false;
        }
        let Some(d) = drive.as_mut() else {
            set_global(ctx, Global::Disabled);
            due = Instant::now() + BASE;
            continue;
        };
        let result = pass(ctx, d);
        ctx.cloud().activity = None;
        match result {
            Ok(()) => {
                set_global(ctx, Global::Active);
                interval = BASE;
            }
            Err(e) => {
                let g = match e {
                    CloudError::NoSession => Global::NoSession,
                    CloudError::Offline => Global::Offline,
                    CloudError::Other(_) => Global::Error,
                };
                if g == Global::Error {
                    eprintln!("Google Drive: {e}");
                    ctx.cloud().last_error = Some(e.to_string());
                }
                set_global(ctx, g);
                if g == Global::NoSession {
                    ctx.cloud().account = None;
                    drive = None; // stays signed out until `connect` kicks the worker
                    interval = Duration::from_secs(1800);
                } else {
                    interval = (interval * 2).min(Duration::from_secs(1800)); // offline/quota backoff
                }
            }
        }
        due = Instant::now() + interval;
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::sync::state::Replica::*;

    #[test]
    fn plan_per_decision_and_mode() {
        let dec = |state, source, targets: Vec<Replica>| Decision { state, source, targets };
        let up = dec(State::PendingUpload, Some(Pc), vec![Cloud]);
        let down = dec(State::PendingDownload, Some(Cloud), vec![Pc]);
        assert_eq!(plan(&up, Mode::Automatic, false), Action::Upload);
        assert_eq!(plan(&up, Mode::BackupOnly, true), Action::Upload); // backup_only still uploads
        assert_eq!(plan(&down, Mode::Automatic, false), Action::Download);
        assert_eq!(plan(&down, Mode::Automatic, true), Action::Held);
        assert_eq!(plan(&down, Mode::BackupOnly, false), Action::Held);
        assert_eq!(plan(&dec(State::Conflict, None, vec![]), Mode::Automatic, false), Action::Conflict);
        assert_eq!(plan(&dec(State::UpToDate, None, vec![]), Mode::Automatic, false), Action::None);
    }
}
