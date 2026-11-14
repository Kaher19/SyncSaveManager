//! Google Drive (spec/SPEC-cloud-drive.md).

pub mod auth;
pub mod archive;
pub mod drive;
pub mod worker;

/// The OAuth "Desktop app" client baked in at build time (see build.rs), if one was configured.
/// Desktop clients use PKCE, so the secret isn't confidential (Google says so for installed apps);
/// it's kept out of git only so forks use their own Google project.
pub struct OAuthClient {
    pub id: &'static str,
    pub secret: &'static str,
}

pub fn oauth_client() -> Option<OAuthClient> {
    let id = env!("SSM_GOOGLE_CLIENT_ID");
    (!id.is_empty()).then(|| OAuthClient { id, secret: env!("SSM_GOOGLE_CLIENT_SECRET") })
}

/// Why a cloud call failed; maps onto the global state of §17.1.
#[derive(Debug)]
pub enum CloudError {
    /// Google refused the refresh token (revoked or expired): "No session".
    NoSession,
    /// Couldn't reach Google.
    Offline,
    Other(String),
}

impl std::fmt::Display for CloudError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            CloudError::NoSession => write!(f, "Google session expired or revoked; run connect again"),
            CloudError::Offline => write!(f, "can't reach Google"),
            CloudError::Other(m) => write!(f, "{m}"),
        }
    }
}

impl From<reqwest::Error> for CloudError {
    fn from(e: reqwest::Error) -> Self {
        if e.is_connect() || e.is_timeout() { CloudError::Offline } else { CloudError::Other(e.to_string()) }
    }
}
