//! Pairing (spec/SPEC-pairing.md): the approval window and in-flight attempts.

pub mod exchange;
pub mod store;

use crate::server::proto::{ProtoError, err};
use exchange::Key;
use std::time::{Duration, Instant};
use x25519_dalek::StaticSecret;

pub const WINDOW: Duration = Duration::from_secs(120);

struct Attempt {
    console_id: String,
    sk: StaticSecret,
    pk_pc: Key,
    commit: Key,
    secret: Option<Key>,
    code: Option<String>,
    approved: Option<bool>,
}

#[derive(Default)]
pub struct Pairing {
    open_until: Option<Instant>,
    attempt: Option<Attempt>, // V1: one pairing at a time
}

/// The secret to store once the user approves.
pub struct Approved {
    pub console_id: String,
    pub secret: Key,
}

pub fn console_name(id: &str) -> String {
    format!("Wii {}", &id[id.len().saturating_sub(6)..])
}

impl Pairing {
    pub fn open(&mut self) {
        self.open_until = Some(Instant::now() + WINDOW);
        self.attempt = None;
    }

    /// Time left in the pairing window, None when closed.
    pub fn remaining(&self) -> Option<Duration> {
        self.open_until.and_then(|t| t.checked_duration_since(Instant::now())).filter(|d| !d.is_zero())
    }

    pub fn is_open(&self) -> bool {
        self.open_until.is_some_and(|t| Instant::now() < t)
    }

    /// PAIR1: returns the PC's public key.
    pub fn pair1(&mut self, console_id: &str, commit: Key) -> Result<Key, ProtoError> {
        if !self.is_open() {
            return Err(err(403, "pairing is not open on the PC"));
        }
        let (sk, pk_pc) = exchange::key_pair();
        self.attempt = Some(Attempt {
            console_id: console_id.to_string(),
            sk,
            pk_pc,
            commit,
            secret: None,
            code: None,
            approved: None,
        });
        Ok(pk_pc)
    }

    /// PAIR2: checks the commitment and returns the comparison code.
    pub fn pair2(&mut self, console_id: &str, pk_wii: Key) -> Result<String, ProtoError> {
        let open = self.is_open();
        let a = self.attempt.as_mut().filter(|a| a.console_id == console_id && open);
        let a = a.ok_or_else(|| err(403, "no pairing in progress"))?;
        if exchange::commit(&pk_wii) != a.commit {
            self.attempt = None;
            return Err(err(422, "commitment does not match"));
        }
        let shared = exchange::shared(&a.sk, &pk_wii);
        let code = exchange::code(&shared, &pk_wii, &a.pk_pc);
        a.secret = Some(exchange::secret(&shared, &pk_wii, &a.pk_pc));
        a.code = Some(code.clone());
        Ok(code)
    }

    /// The user's answer on the PC. Returns what to store on approval.
    pub fn decide(&mut self, approve: bool) -> Option<Approved> {
        let open = self.is_open();
        let a = self.attempt.as_mut().filter(|a| a.secret.is_some() && a.approved.is_none() && open)?;
        a.approved = Some(approve);
        approve.then(|| Approved { console_id: a.console_id.clone(), secret: a.secret.unwrap() })
    }

    /// PAIRWAIT: "pending" or "approved"; rejection or an expired window is an error.
    pub fn wait(&mut self, console_id: &str) -> Result<&'static str, ProtoError> {
        let open = self.is_open();
        let a = self.attempt.as_ref().filter(|a| a.console_id == console_id);
        let a = a.ok_or_else(|| err(403, "no pairing in progress"))?;
        match a.approved {
            Some(true) => {
                self.attempt = None;
                Ok("approved")
            }
            Some(false) => {
                self.attempt = None;
                Err(err(403, "pairing rejected on the PC"))
            }
            None if open => Ok("pending"),
            None => Err(err(403, "pairing window closed")),
        }
    }

    /// The attempt waiting for the user's decision: (console_id, code).
    pub fn pending_code(&self) -> Option<(String, String)> {
        let a = self.attempt.as_ref().filter(|a| a.approved.is_none() && self.is_open())?;
        Some((a.console_id.clone(), a.code.clone()?))
    }
}

#[cfg(test)]
mod tests {
    #[test]
    fn remaining_counts_down_and_closes() {
        let mut p = super::Pairing::default();
        assert!(p.remaining().is_none());
        p.open();
        let left = p.remaining().unwrap();
        assert!(left <= super::WINDOW && left > super::WINDOW - std::time::Duration::from_secs(5));
    }

    use super::exchange::{self, hex, unhex};
    use crate::server::tests::{fixture_dolphin, line, start};
    use std::io::Write;

    #[test]
    fn pairs_only_inside_the_window_and_with_approval() {
        let root = fixture_dolphin("pair");
        let srv = start(root.clone());
        let ctx = &srv.ctx;
        let (mut r, mut w) = srv.connect();
        let id = "0017ab123456";
        let (sk_w, pk_w) = exchange::key_pair();
        let pair1 = format!("PAIR1 {id} {}\n", hex(&exchange::commit(&pk_w)));

        w.write_all(pair1.as_bytes()).unwrap();
        assert!(line(&mut r).starts_with("ERR 403 "), "window closed");

        ctx.pairing().open();
        w.write_all(pair1.as_bytes()).unwrap();
        let pk_pc = unhex::<32>(line(&mut r).strip_prefix("OK ").unwrap()).unwrap();
        w.write_all(format!("PAIR2 {}\nPAIRWAIT\n", hex(&pk_w)).as_bytes()).unwrap();
        assert_eq!(line(&mut r), "OK");
        assert_eq!(line(&mut r), "OK pending");

        let shared = exchange::shared(&sk_w, &pk_pc);
        let (_, code) = ctx.pairing().pending_code().unwrap();
        assert_eq!(code, exchange::code(&shared, &pk_w, &pk_pc), "same code on both screens");
        let approved = ctx.pairing().decide(true).unwrap();
        assert_eq!(approved.secret, exchange::secret(&shared, &pk_w, &pk_pc));
        w.write_all(b"PAIRWAIT\n").unwrap();
        assert_eq!(line(&mut r), "OK approved");
        std::fs::remove_dir_all(root).unwrap();
    }
}
