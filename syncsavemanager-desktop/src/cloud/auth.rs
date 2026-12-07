//! OAuth for an installed app: authorization code + PKCE with a loopback redirect (spec "Auth").

use super::{CloudError, OAuthClient, oauth_client};
use crate::pair::exchange::random;
use crate::pair::store::{SERVICE, file_store, save_private};
use reqwest::Url;
use sha2::{Digest, Sha256};
use std::io::{BufRead, BufReader, Write};
use std::net::TcpListener;
use std::path::Path;
use std::time::{Duration, Instant};

const AUTH_URL: &str = "https://accounts.google.com/o/oauth2/v2/auth";
const TOKEN_URL: &str = "https://oauth2.googleapis.com/token";
pub const SCOPE: &str = "https://www.googleapis.com/auth/drive.file";
const KEYRING_USER: &str = "google:refresh";
const FILE_KEY: &str = "google_refresh";

/// base64url without padding (RFC 4648 §5), as PKCE needs.
pub fn b64url(bytes: &[u8]) -> String {
    const A: &[u8; 64] = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    let mut out = String::new();
    for c in bytes.chunks(3) {
        let n = (c[0] as u32) << 16 | (*c.get(1).unwrap_or(&0) as u32) << 8 | *c.get(2).unwrap_or(&0) as u32;
        for i in 0..=c.len() {
            out.push(A[(n >> (18 - 6 * i) & 63) as usize] as char);
        }
    }
    out
}

pub fn pkce_challenge(verifier: &str) -> String {
    b64url(&Sha256::digest(verifier.as_bytes()))
}

pub fn auth_url(client_id: &str, redirect: &str, challenge: &str, state: &str) -> String {
    let params = [
        ("client_id", client_id),
        ("redirect_uri", redirect),
        ("response_type", "code"),
        ("scope", SCOPE),
        ("code_challenge", challenge),
        ("code_challenge_method", "S256"),
        ("state", state),
        ("access_type", "offline"),
        ("prompt", "consent"),
    ];
    Url::parse_with_params(AUTH_URL, params).expect("static URL").to_string()
}

fn open_browser(url: &str) {
    let wsl = std::fs::read_to_string("/proc/version").is_ok_and(|v| v.to_lowercase().contains("microsoft"));
    let tries: &[(&str, &[&str])] = if cfg!(windows) {
        &[("rundll32", &["url.dll,FileProtocolHandler"])]
    } else if cfg!(target_os = "macos") {
        &[("open", &[])]
    } else if wsl {
        &[("wslview", &[]), ("explorer.exe", &[])]
    } else {
        &[("xdg-open", &[])]
    };
    for (cmd, args) in tries {
        if std::process::Command::new(cmd).args(*args).arg(url).spawn().is_ok() {
            return;
        }
    }
}

/// Waits for the browser's redirect and returns the `code`. Ignores stray requests (favicon).
/// The page the browser shows after Google redirects back: logo, brand colors, the user's language.
fn signin_page(ok: bool) -> String {
    use crate::ui::{i18n::tr, theme};
    let hex = |c: eframe::egui::Color32| format!("#{:02X}{:02X}{:02X}", c.r(), c.g(), c.b());
    let (badge, title, line1, line2, accent) = if ok {
        (
            "🎉 🎮 ☁️",
            tr("You're all set!"),
            tr("SyncSaveManager is now connected to your Google Drive."),
            tr("Your Wii saves will travel safely between your console, Dolphin and the cloud. Happy gaming! ✨"),
            theme::TURQUOISE,
        )
    } else {
        (
            "😕 ⚠️",
            tr("Something went wrong"),
            tr("SyncSaveManager could not connect to Google Drive."),
            tr("Go back to the app and try again. Your saves were not touched. 💾"),
            theme::CORAL,
        )
    };
    let svg = include_str!("../../../assets/brand/mark.svg");
    let logo = &svg[svg.find("<svg").unwrap_or(0)..];
    include_str!("signin.html")
        .replace("{lang}", if tr("Open") == "Open" { "en" } else { "es" })
        .replace("{navy}", &hex(theme::NAVY))
        .replace("{surface}", &hex(theme::SURFACE))
        .replace("{indigo_light}", &hex(theme::INDIGO_LIGHT))
        .replace("{indigo}", &hex(theme::INDIGO))
        .replace("{accent}", &hex(accent))
        .replace("{logo}", logo)
        .replace("{badge}", badge)
        .replace("{title}", title)
        .replace("{line1}", line1)
        .replace("{line2}", line2)
        .replace("{hint}", tr("You can close this tab and go back to SyncSaveManager."))
}

fn wait_for_code(listener: &TcpListener, state: &str) -> Result<String, CloudError> {
    let deadline = Instant::now() + Duration::from_secs(300);
    listener.set_nonblocking(true).map_err(|e| CloudError::Other(e.to_string()))?;
    while Instant::now() < deadline {
        let Ok((stream, _)) = listener.accept() else {
            std::thread::sleep(Duration::from_millis(100));
            continue;
        };
        let _ = stream.set_nonblocking(false);
        let mut line = String::new();
        let _ = BufReader::new(&stream).read_line(&mut line);
        let path = line.split_whitespace().nth(1).unwrap_or("/");
        let Ok(url) = Url::parse(&format!("http://localhost{path}")) else { continue };
        let q = |k: &str| url.query_pairs().find(|(n, _)| n == k).map(|(_, v)| v.into_owned());
        let (code, error) = (q("code"), q("error"));
        if code.is_none() && error.is_none() {
            let _ = (&stream).write_all(b"HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n");
            continue;
        }
        let ok = code.is_some() && q("state").as_deref() == Some(state);
        let body = signin_page(ok);
        let _ = write!(&stream, "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: {}\r\nConnection: close\r\n\r\n{body}", body.len());
        return match (ok, code) {
            (true, Some(c)) => Ok(c),
            _ => Err(CloudError::Other(format!("Google sign-in failed: {}", error.unwrap_or_else(|| "state mismatch".into())))),
        };
    }
    Err(CloudError::Other("timed out waiting for the browser".into()))
}

#[derive(serde::Deserialize)]
struct TokenReply {
    access_token: Option<String>,
    refresh_token: Option<String>,
    expires_in: Option<u64>,
    error: Option<String>,
}

fn token_request(form: &[(&str, &str)]) -> Result<TokenReply, CloudError> {
    let reply: TokenReply = reqwest::blocking::Client::new().post(TOKEN_URL).form(form).send()?.json()?;
    match reply.error.as_deref() {
        None => Ok(reply),
        Some("invalid_grant") => Err(CloudError::NoSession),
        Some(e) => Err(CloudError::Other(format!("Google token error: {e}"))),
    }
}

fn store_refresh(app_data: &Path, use_keyring: bool, token: &str) -> std::io::Result<()> {
    let entry = || keyring::Entry::new(SERVICE, KEYRING_USER).ok();
    if use_keyring && entry().is_some_and(|e| e.set_password(token).is_ok()) {
        return Ok(());
    }
    if use_keyring {
        eprintln!("warning: no OS keyring available; storing the Google token in secrets.txt");
    }
    let mut s = file_store(app_data, "secrets.txt")?;
    s.insert(FILE_KEY.into(), token.into());
    save_private(app_data, &s)
}

fn load_refresh(app_data: &Path, use_keyring: bool) -> Option<String> {
    let k = use_keyring.then(|| keyring::Entry::new(SERVICE, KEYRING_USER).ok()?.get_password().ok()).flatten();
    k.or_else(|| file_store(app_data, "secrets.txt").ok()?.get(FILE_KEY).cloned())
}

pub fn disconnect(app_data: &Path, use_keyring: bool) -> std::io::Result<()> {
    if use_keyring && let Ok(e) = keyring::Entry::new(SERVICE, KEYRING_USER) {
        let _ = e.delete_credential();
    }
    let mut s = file_store(app_data, "secrets.txt")?;
    if s.remove(FILE_KEY).is_some() {
        save_private(app_data, &s)?;
    }
    Ok(())
}

/// Runs the browser flow once and stores the refresh token.
pub fn connect(app_data: &Path, use_keyring: bool) -> Result<Session, CloudError> {
    let client = oauth_client().ok_or_else(|| {
        CloudError::Other("this build has no Google OAuth client ID (see oauth.env.example)".into())
    })?;
    let listener = TcpListener::bind("127.0.0.1:0").map_err(|e| CloudError::Other(e.to_string()))?;
    let port = listener.local_addr().map_err(|e| CloudError::Other(e.to_string()))?.port();
    let redirect = format!("http://127.0.0.1:{port}");
    let verifier = b64url(&random::<32>());
    let state = b64url(&random::<16>());
    let url = auth_url(client.id, &redirect, &pkce_challenge(&verifier), &state);
    println!("Opening your browser to sign in to Google. If it doesn't open, visit:\n{url}");
    open_browser(&url);
    let code = wait_for_code(&listener, &state)?;
    let reply = token_request(&[
        ("code", &code),
        ("client_id", client.id),
        ("client_secret", client.secret),
        ("redirect_uri", &redirect),
        ("grant_type", "authorization_code"),
        ("code_verifier", &verifier),
    ])?;
    let refresh = reply.refresh_token.ok_or_else(|| CloudError::Other("Google sent no refresh token".into()))?;
    store_refresh(app_data, use_keyring, &refresh).map_err(|e| CloudError::Other(e.to_string()))?;
    let mut s = Session { client, refresh, access: None };
    if let (Some(a), Some(exp)) = (reply.access_token, reply.expires_in) {
        s.access = Some((a, Instant::now() + Duration::from_secs(exp)));
    }
    Ok(s)
}

/// A signed-in Google session. The access token is kept in memory only.
pub struct Session {
    client: OAuthClient,
    refresh: String,
    access: Option<(String, Instant)>,
}

impl Session {
    /// The stored session, or None when the cloud is disabled (no client or never connected).
    pub fn load(app_data: &Path, use_keyring: bool) -> Option<Session> {
        Some(Session { client: oauth_client()?, refresh: load_refresh(app_data, use_keyring)?, access: None })
    }

    /// A valid access token, refreshed a minute before it expires.
    pub fn token(&mut self) -> Result<String, CloudError> {
        if let Some((t, exp)) = &self.access
            && Instant::now() + Duration::from_secs(60) < *exp
        {
            return Ok(t.clone());
        }
        let reply = token_request(&[
            ("client_id", self.client.id),
            ("client_secret", self.client.secret),
            ("refresh_token", &self.refresh),
            ("grant_type", "refresh_token"),
        ])?;
        let t = reply.access_token.ok_or_else(|| CloudError::Other("Google sent no access token".into()))?;
        self.access = Some((t.clone(), Instant::now() + Duration::from_secs(reply.expires_in.unwrap_or(3600))));
        Ok(t)
    }

    /// Forget the access token (after a 401) so the next call refreshes it.
    pub fn expire(&mut self) {
        self.access = None;
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn signin_page_fills_every_placeholder() {
        for ok in [true, false] {
            let page = super::signin_page(ok);
            assert!(page.contains("<svg") && page.contains("SyncSaveManager"));
            assert!(!page.contains("{title}") && !page.contains("{navy}") && !page.contains("{logo}"), "unfilled placeholder");
        }
    }

    #[test]
    fn pkce_and_url() {
        // RFC 7636 appendix B
        assert_eq!(pkce_challenge("dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk"), "E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM");
        assert_eq!(b64url(b"f"), "Zg");
        assert_eq!(b64url(b"foob"), "Zm9vYg");
        let u = auth_url("cid", "http://127.0.0.1:5000", "chal", "st");
        for p in ["client_id=cid", "code_challenge_method=S256", "access_type=offline", "state=st", "redirect_uri=http%3A%2F%2F127.0.0.1%3A5000", "drive.file"] {
            assert!(u.contains(p), "{p} missing in {u}");
        }
    }
}
