//! The per-game state function (spec/SPEC-sync-engine.md). Pure: hashes in, decision out.

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Replica {
    Wii,
    Pc,
    Cloud,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum CloudView<'a> {
    Disabled,
    Unavailable,
    /// Reachable; `None` = no copy there yet.
    Present(Option<&'a str>),
}

#[derive(Clone, Copy, Debug, Default)]
pub struct Input<'a> {
    pub wii: Option<&'a str>,
    pub pc: Option<&'a str>,
    pub cloud: CloudView<'a>,
    pub base_wii: Option<&'a str>,
    pub base_cloud: Option<&'a str>,
}

impl Default for CloudView<'_> {
    fn default() -> Self {
        CloudView::Disabled
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum State {
    UpToDate,
    NoCloud,
    Unverified,
    PendingUpload,
    PendingDownload,
    Conflict,
}

impl State {
    pub fn as_str(self) -> &'static str {
        match self {
            State::UpToDate => "up_to_date",
            State::NoCloud => "no_cloud",
            State::Unverified => "unverified",
            State::PendingUpload => "pending_upload",
            State::PendingDownload => "pending_download",
            State::Conflict => "conflict",
        }
    }
}

#[derive(Debug, PartialEq, Eq)]
pub struct Decision {
    pub state: State,
    pub source: Option<Replica>,
    pub targets: Vec<Replica>,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum Link {
    Eq,
    Left,
    Right,
    Conflict,
    Off,
}

/// One link: which end changed since `base`. A present end beats an absent one.
fn link(l: Option<&str>, r: Option<&str>, base: Option<&str>) -> Link {
    match (l, r) {
        (None, None) => Link::Eq,
        (Some(_), None) => Link::Left,
        (None, Some(_)) => Link::Right,
        (Some(l), Some(r)) if l == r => Link::Eq,
        (Some(l), Some(r)) => match base {
            Some(b) if r == b => Link::Left,
            Some(b) if l == b => Link::Right,
            _ => Link::Conflict, // both changed, or no base to tell
        },
    }
}

pub fn decide(i: &Input) -> Decision {
    let w = if i.wii.is_none() { Link::Off } else { link(i.wii, i.pc, i.base_wii) };
    let cloud_hash = match i.cloud {
        CloudView::Present(h) => h,
        _ => None,
    };
    let c = match i.cloud {
        CloudView::Present(h) => link(i.pc, h, i.base_cloud),
        _ => Link::Off,
    };
    let conflict = Decision { state: State::Conflict, source: None, targets: vec![] };
    let source = match (w, c) {
        (Link::Conflict, _) | (_, Link::Conflict) => return conflict,
        (Link::Left, Link::Right) if i.wii == cloud_hash => Replica::Wii,
        (Link::Left, Link::Right) => return conflict,
        (Link::Left, _) => Replica::Wii,
        (Link::Right, Link::Right) => Replica::Cloud,
        (Link::Right, _) => Replica::Pc,
        (_, Link::Left) => Replica::Pc,
        (_, Link::Right) => Replica::Cloud,
        _ => {
            let state = match i.cloud {
                CloudView::Present(_) => State::UpToDate,
                CloudView::Disabled => State::NoCloud,
                CloudView::Unavailable => State::Unverified,
            };
            return Decision { state, source: None, targets: vec![] };
        }
    };
    let hash_of = |r| match r {
        Replica::Wii => i.wii,
        Replica::Pc => i.pc,
        Replica::Cloud => cloud_hash,
    };
    let want = hash_of(source);
    let mut targets = Vec::new();
    if i.wii.is_some() && i.wii != want {
        targets.push(Replica::Wii);
    }
    if i.pc != want {
        targets.push(Replica::Pc);
    }
    if matches!(i.cloud, CloudView::Present(_)) && cloud_hash != want {
        targets.push(Replica::Cloud);
    }
    let state = if source == Replica::Cloud { State::PendingDownload } else { State::PendingUpload };
    Decision { state, source: Some(source), targets }
}

/// Bases to store after observing `i`: a link's base moves only when both its ends hold the same content.
pub fn new_bases(i: &Input) -> (Option<String>, Option<String>) {
    let both = |a: Option<&str>, b: Option<&str>| match (a, b) {
        (Some(a), Some(b)) if a == b => Some(a.to_string()),
        _ => None,
    };
    let cloud = match i.cloud {
        CloudView::Present(h) => h,
        _ => None,
    };
    (both(i.wii, i.pc), both(i.pc, cloud))
}

#[cfg(test)]
mod tests {
    use super::Replica::*;
    use super::State::*;
    use super::*;

    fn d(i: Input) -> (State, Option<Replica>, Vec<Replica>) {
        let r = decide(&i);
        (r.state, r.source, r.targets)
    }
    fn on(h: &str) -> CloudView<'_> {
        CloudView::Present(Some(h))
    }

    #[test]
    fn state_table() {
        let (a, b, c) = (Some("A"), Some("B"), Some("C"));
        #[rustfmt::skip]
        let rows: Vec<(&str, Input, (State, Option<Replica>, Vec<Replica>))> = vec![
            // §15.6 row 1: all equal
            ("all equal", Input { wii: a, pc: a, cloud: on("A"), base_wii: a, base_cloud: a }, (UpToDate, None, vec![])),
            ("all equal, no bases yet", Input { wii: a, pc: a, cloud: on("A"), ..Default::default() }, (UpToDate, None, vec![])),
            // row 2: only the Wii changed
            ("wii changed", Input { wii: b, pc: a, cloud: on("A"), base_wii: a, base_cloud: a }, (PendingUpload, Some(Wii), vec![Pc, Cloud])),
            // row 3: only the PC changed
            ("pc changed", Input { wii: a, pc: b, cloud: on("A"), base_wii: a, base_cloud: a }, (PendingUpload, Some(Pc), vec![Wii, Cloud])),
            // row 4: only the cloud changed
            ("cloud changed", Input { wii: a, pc: a, cloud: on("B"), base_wii: a, base_cloud: a }, (PendingDownload, Some(Cloud), vec![Wii, Pc])),
            ("cloud newer than a stale wii", Input { wii: a, pc: b, cloud: on("C"), base_wii: a, base_cloud: b }, (PendingDownload, Some(Cloud), vec![Wii, Pc])),
            // row 5: two replicas changed differently
            ("wii and pc differ", Input { wii: b, pc: c, cloud: on("A"), base_wii: a, base_cloud: a }, (Conflict, None, vec![])),
            ("wii and cloud differ", Input { wii: b, pc: a, cloud: on("C"), base_wii: a, base_cloud: a }, (Conflict, None, vec![])),
            ("wii and cloud same change", Input { wii: b, pc: a, cloud: on("B"), base_wii: a, base_cloud: a }, (PendingUpload, Some(Wii), vec![Pc])),
            ("pc and cloud differ", Input { wii: None, pc: b, cloud: on("C"), base_wii: None, base_cloud: a }, (Conflict, None, vec![])),
            // row 6: no base and different
            ("no base, wii vs pc", Input { wii: a, pc: b, ..Default::default() }, (Conflict, None, vec![])),
            ("no base, pc vs cloud", Input { wii: None, pc: a, cloud: on("B"), ..Default::default() }, (Conflict, None, vec![])),
            // row 7: cloud unavailable / disabled: Wii <-> PC still works
            ("cloud offline, wii changed", Input { wii: b, pc: a, cloud: CloudView::Unavailable, base_wii: a, base_cloud: a }, (PendingUpload, Some(Wii), vec![Pc])),
            ("cloud offline, in sync", Input { wii: a, pc: a, cloud: CloudView::Unavailable, base_wii: a, base_cloud: a }, (Unverified, None, vec![])),
            ("cloud disabled, in sync", Input { wii: a, pc: a, ..Default::default() }, (NoCloud, None, vec![])),
            ("cloud disabled, pc changed", Input { wii: a, pc: b, base_wii: a, ..Default::default() }, (PendingUpload, Some(Pc), vec![Wii])),
            // absent replicas
            ("only on the wii", Input { wii: a, ..Default::default() }, (PendingUpload, Some(Wii), vec![Pc])),
            ("not on the wii", Input { wii: None, pc: a, cloud: on("A"), base_cloud: a, ..Default::default() }, (UpToDate, None, vec![])),
            ("cloud has no copy", Input { wii: a, pc: a, cloud: CloudView::Present(None), base_wii: a, ..Default::default() }, (PendingUpload, Some(Pc), vec![Cloud])),
            ("only in the cloud", Input { cloud: on("A"), ..Default::default() }, (PendingDownload, Some(Cloud), vec![Pc])),
        ];
        for (name, input, want) in rows {
            assert_eq!(d(input), want, "{name}");
        }
    }

    #[test]
    fn bases_move_only_on_equality() {
        let i = Input { wii: Some("X"), pc: Some("X"), cloud: CloudView::Unavailable, base_wii: None, base_cloud: Some("Z") };
        assert_eq!(new_bases(&i), (Some("X".into()), None));
        let i = Input { wii: None, pc: Some("X"), cloud: CloudView::Present(Some("X")), ..Default::default() };
        assert_eq!(new_bases(&i), (None, Some("X".into())));
        // Offline cloud then back with the old Z: the PC's X is uploaded, not overwritten.
        let i = Input { wii: Some("X"), pc: Some("X"), cloud: CloudView::Present(Some("Z")), base_wii: Some("X"), base_cloud: Some("Z") };
        assert_eq!(d(i), (PendingUpload, Some(Pc), vec![Cloud]));
    }
}
