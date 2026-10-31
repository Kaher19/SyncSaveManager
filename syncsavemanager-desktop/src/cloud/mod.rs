//! Google Drive (spec/SPEC-cloud-drive.md).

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
