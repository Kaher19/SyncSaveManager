//! Google Drive v3 REST calls (spec "Drive layout").

use super::CloudError;
use super::auth::Session;
use reqwest::blocking::{Client, RequestBuilder, Response};
use std::collections::HashMap;

const API: &str = "https://www.googleapis.com/drive/v3/files";
const FOLDER: &str = "application/vnd.google-apps.folder";

#[derive(serde::Deserialize, Debug, Default)]
#[serde(rename_all = "camelCase", default)]
pub struct File {
    pub id: String,
    pub app_properties: HashMap<String, String>,
    pub sha256_checksum: Option<String>,
    pub size: Option<String>,
}

#[derive(serde::Deserialize)]
#[serde(rename_all = "camelCase")]
struct FileList {
    files: Vec<File>,
    next_page_token: Option<String>,
}

pub struct Drive {
    pub session: Session,
    http: Client,
    root: Option<String>,
}

impl Drive {
    pub fn new(session: Session) -> Drive {
        let http = Client::builder().timeout(std::time::Duration::from_secs(120)).build().expect("TLS backend");
        Drive { session, http, root: None }
    }

    /// Sends an authorized request, refreshing the token once on a 401. Non-2xx is an error.
    fn send(&mut self, build: impl Fn(&Client) -> RequestBuilder) -> Result<Response, CloudError> {
        for retry in [true, false] {
            let token = self.session.token()?;
            let r = build(&self.http).bearer_auth(token).send()?;
            if r.status() == reqwest::StatusCode::UNAUTHORIZED && retry {
                self.session.expire();
                continue;
            }
            if !r.status().is_success() {
                let status = r.status();
                return Err(CloudError::Other(format!("Drive {status}: {}", r.text().unwrap_or_default())));
            }
            return Ok(r);
        }
        unreachable!()
    }

    /// Every non-trashed file the app can see that matches `q`.
    pub fn list(&mut self, q: &str) -> Result<Vec<File>, CloudError> {
        let mut out = Vec::new();
        let mut page: Option<String> = None;
        loop {
            let q = format!("{q} and trashed=false");
            let p = page.clone().unwrap_or_default();
            let list: FileList = self
                .send(|h| {
                    h.get(API).query(&[
                        ("q", q.as_str()),
                        ("pageSize", "1000"),
                        ("pageToken", p.as_str()),
                        ("fields", "nextPageToken,files(id,appProperties,sha256Checksum,size)"),
                    ])
                })?
                .json()?;
            out.extend(list.files);
            page = list.next_page_token;
            if page.is_none() {
                return Ok(out);
            }
        }
    }

    fn create_folder(&mut self, name: &str, parent: Option<&str>, props: serde_json::Value) -> Result<String, CloudError> {
        let mut meta = serde_json::json!({ "name": name, "mimeType": FOLDER, "appProperties": props });
        if let Some(p) = parent {
            meta["parents"] = serde_json::json!([p]);
        }
        let f: File = self.send(|h| h.post(API).query(&[("fields", "id")]).json(&meta))?.json()?;
        Ok(f.id)
    }

    /// The `SyncSaveManager/` folder, created on first use.
    pub fn root(&mut self) -> Result<String, CloudError> {
        if let Some(r) = &self.root {
            return Ok(r.clone());
        }
        let found = self.list("appProperties has { key='ssm' and value='root' }")?;
        let id = match found.into_iter().next() {
            Some(f) => f.id,
            None => self.create_folder("SyncSaveManager", None, serde_json::json!({ "ssm": "root" }))?,
        };
        self.root = Some(id.clone());
        Ok(id)
    }
}
