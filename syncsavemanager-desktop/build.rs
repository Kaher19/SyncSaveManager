//! Bakes the Google OAuth client into the binary: environment variables win, then `oauth.env`.

const KEYS: [&str; 2] = ["SSM_GOOGLE_CLIENT_ID", "SSM_GOOGLE_CLIENT_SECRET"];

fn main() {
    println!("cargo:rerun-if-changed=oauth.env");
    let file = std::fs::read_to_string("oauth.env").unwrap_or_default();
    for key in KEYS {
        println!("cargo:rerun-if-env-changed={key}");
        let from_file = file
            .lines()
            .filter_map(|l| l.split_once('='))
            .find(|(k, _)| k.trim() == key)
            .map(|(_, v)| v.trim().trim_matches('"').to_string());
        let value = std::env::var(key).ok().filter(|v| !v.is_empty()).or(from_file).unwrap_or_default();
        println!("cargo:rustc-env={key}={value}");
    }
}
