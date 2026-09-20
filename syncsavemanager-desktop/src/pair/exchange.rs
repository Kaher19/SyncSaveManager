//! Pairing and auth derivations (spec/SPEC-pairing.md). Must match source/net/auth.cpp on the Wii.

use hmac::{Hmac, KeyInit, Mac};
use sha2::{Digest, Sha256};
use x25519_dalek::{PublicKey, StaticSecret};

pub type Key = [u8; 32];

fn sha(parts: &[&[u8]]) -> Key {
    let mut h = Sha256::new();
    for p in parts {
        h.update(p);
    }
    h.finalize().into()
}

pub fn random<const N: usize>() -> [u8; N] {
    let mut b = [0u8; N];
    getrandom::fill(&mut b).expect("OS random source");
    b
}

/// A fresh X25519 key pair: (secret, public).
pub fn key_pair() -> (StaticSecret, Key) {
    let sk = StaticSecret::from(random::<32>());
    let pk = PublicKey::from(&sk).to_bytes();
    (sk, pk)
}

pub fn commit(pk_wii: &Key) -> Key {
    sha(&[b"SSM-PAIR-COMMIT-1", pk_wii])
}

pub fn shared(sk: &StaticSecret, peer: &Key) -> Key {
    sk.diffie_hellman(&PublicKey::from(*peer)).to_bytes()
}

pub fn secret(shared: &Key, pk_wii: &Key, pk_pc: &Key) -> Key {
    sha(&[b"SSM-PAIR-SECRET-1", shared, pk_wii, pk_pc])
}

/// Six-digit comparison code shown on both screens.
pub fn code(shared: &Key, pk_wii: &Key, pk_pc: &Key) -> String {
    let h = sha(&[b"SSM-PAIR-CODE-1", pk_wii, pk_pc, shared]);
    format!("{:06}", u32::from_be_bytes([h[0], h[1], h[2], h[3]]) % 1_000_000)
}

fn mac(secret: &Key, label: &[u8], console_id: &str, nonce_wii: &[u8; 16], nonce_pc: &[u8; 16]) -> Hmac<Sha256> {
    let mut m = Hmac::<Sha256>::new_from_slice(secret).expect("any key length");
    for p in [label, console_id.as_bytes(), nonce_wii, nonce_pc] {
        m.update(p);
    }
    m
}

pub fn proof_pc(secret: &Key, console_id: &str, nonce_wii: &[u8; 16], nonce_pc: &[u8; 16]) -> Key {
    mac(secret, b"SSM-AUTH-PC-1", console_id, nonce_wii, nonce_pc).finalize().into_bytes().into()
}

/// Constant-time check of the Wii's proof.
pub fn verify_wii(secret: &Key, console_id: &str, nonce_wii: &[u8; 16], nonce_pc: &[u8; 16], proof: &[u8]) -> bool {
    mac(secret, b"SSM-AUTH-WII-1", console_id, nonce_wii, nonce_pc).verify_slice(proof).is_ok()
}

pub fn hex(b: &[u8]) -> String {
    b.iter().map(|x| format!("{x:02x}")).collect()
}

/// Lowercase hex of exactly N bytes.
pub fn unhex<const N: usize>(s: &str) -> Option<[u8; N]> {
    if s.len() != N * 2 || !s.bytes().all(|b| matches!(b, b'0'..=b'9' | b'a'..=b'f')) {
        return None;
    }
    let mut out = [0u8; N];
    for (i, o) in out.iter_mut().enumerate() {
        *o = u8::from_str_radix(&s[i * 2..i * 2 + 2], 16).ok()?;
    }
    Some(out)
}

#[cfg(test)]
pub mod tests {
    use super::*;
    use std::collections::HashMap;

    pub fn vector() -> HashMap<String, String> {
        let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../testdata/pair-vectors.txt");
        std::fs::read_to_string(path)
            .unwrap()
            .lines()
            .filter(|l| !l.starts_with('#'))
            .filter_map(|l| l.split_once(' '))
            .map(|(k, v)| (k.to_string(), v.to_string()))
            .collect()
    }

    #[test]
    fn matches_shared_vector() {
        let v = vector();
        let k = |n: &str| unhex::<32>(&v[n]).unwrap();
        let n = |n: &str| unhex::<16>(&v[n]).unwrap();
        let (sk_w, sk_p) = (StaticSecret::from(k("sk_wii")), StaticSecret::from(k("sk_pc")));
        let (pk_w, pk_p) = (PublicKey::from(&sk_w).to_bytes(), PublicKey::from(&sk_p).to_bytes());
        assert_eq!((pk_w, pk_p), (k("pk_wii"), k("pk_pc")));
        let s = shared(&sk_p, &pk_w);
        assert_eq!(s, shared(&sk_w, &pk_p), "both sides agree");
        assert_eq!(s, k("shared"));
        assert_eq!(commit(&pk_w), k("commit"));
        let sec = secret(&s, &pk_w, &pk_p);
        assert_eq!(sec, k("secret"));
        assert_eq!(code(&s, &pk_w, &pk_p), v["code"]);
        let id = &v["console_id"];
        assert_eq!(proof_pc(&sec, id, &n("nonce_wii"), &n("nonce_pc")), k("proof_pc"));
        assert!(verify_wii(&sec, id, &n("nonce_wii"), &n("nonce_pc"), &k("proof_wii")));
        assert!(!verify_wii(&sec, id, &n("nonce_pc"), &n("nonce_wii"), &k("proof_wii")));
    }
}
