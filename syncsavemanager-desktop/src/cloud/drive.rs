//! Google Drive v3 REST calls (spec "Drive layout").

use super::CloudError;
use super::archive::{self, Manifest};
use super::auth::Session;
use crate::save::hash::{SaveFile, content_hash, sha256_hex};
use reqwest::blocking::{Client, RequestBuilder, Response};
use std::collections::HashMap;

const API: &str = "https://www.googleapis.com/drive/v3/files";
const UPLOAD: &str = "https://www.googleapis.com/upload/drive/v3/files";
const FIELDS: &str = "id,name,appProperties,sha256Checksum,size";
/// Largest save.zip we'll download: a 32 MiB save stored without compression, plus headers.
const MAX_BLOB: u64 = crate::save::MAX_BYTES + (1 << 20);
const FOLDER: &str = "application/vnd.google-apps.folder";

#[derive(serde::Deserialize, Debug, Default)]
#[serde(rename_all = "camelCase", default)]
pub struct File {
    pub id: String,
    pub name: String,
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
                        ("fields", &format!("nextPageToken,files({FIELDS})")),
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

    /// Creates (`existing` None) or replaces a file's bytes with a resumable upload.
    fn upload(&mut self, existing: Option<&str>, meta: serde_json::Value, mime: &str, bytes: Vec<u8>) -> Result<File, CloudError> {
        let start = self.send(|h| {
            let r = match existing {
                Some(id) => h.patch(format!("{UPLOAD}/{id}")),
                None => h.post(UPLOAD),
            };
            r.query(&[("uploadType", "resumable"), ("fields", FIELDS)]).header("X-Upload-Content-Type", mime).json(&meta)
        })?;
        let session = start
            .headers()
            .get("location")
            .and_then(|v| v.to_str().ok())
            .ok_or_else(|| CloudError::Other("Drive gave no upload URL".into()))?
            .to_string();
        Ok(self.send(|h| h.put(&session).header("Content-Type", mime).body(bytes.clone()))?.json()?)
    }

    fn game_folder(&mut self, id: &str) -> Result<String, CloudError> {
        let q = format!("appProperties has {{ key='ssm' and value='game' }} and appProperties has {{ key='game_id' and value='{id}' }}");
        if let Some(f) = self.list(&q)?.into_iter().next() {
            return Ok(f.id);
        }
        let root = self.root()?;
        self.create_folder(id, Some(&root), serde_json::json!({ "ssm": "game", "game_id": id }))
    }

    /// The signed-in account's email (for the PC window).
    pub fn email(&mut self) -> Result<String, CloudError> {
        #[derive(serde::Deserialize)]
        #[serde(rename_all = "camelCase")]
        struct User {
            email_address: String,
        }
        #[derive(serde::Deserialize)]
        struct About {
            user: User,
        }
        let a: About = self
            .send(|h| h.get("https://www.googleapis.com/drive/v3/about").query(&[("fields", "user(emailAddress)")]))?
            .json()?;
        Ok(a.user.email_address)
    }

    /// Every save in the cloud by ID4, from one listing (§15.4).
    pub fn saves(&mut self) -> Result<HashMap<String, CloudSave>, CloudError> {
        let mut out = HashMap::new();
        for f in self.list("appProperties has { key='ssm' and value='save' }")? {
            let p = &f.app_properties;
            let (Some(id), Some(h)) = (p.get("game_id"), p.get("content_sha256")) else { continue };
            out.insert(
                id.clone(),
                CloudSave {
                    file_id: f.id.clone(),
                    content_sha256: h.clone(),
                    blob_sha256: f.sha256_checksum.clone().unwrap_or_default(),
                    size: f.size.as_deref().and_then(|s| s.parse().ok()).unwrap_or(0),
                    revision: p.get("revision").and_then(|r| r.parse().ok()).unwrap_or(0),
                },
            );
        }
        Ok(out)
    }

    /// Uploads `files` as the cloud copy of `id`. Returns the content hash Drive now holds.
    pub fn upload_save(&mut self, id: &str, files: &mut [SaveFile], previous: Option<&CloudSave>) -> Result<String, CloudError> {
        let hash = content_hash(files);
        let blob = archive::zip(files).map_err(|e| CloudError::Other(e.to_string()))?;
        let blob_sha = sha256_hex(&blob);
        let revision = previous.map_or(0, |p| p.revision) + 1;
        let props = serde_json::json!({ "ssm": "save", "game_id": id, "content_sha256": hash, "revision": revision.to_string() });
        let size = blob.len() as u64;
        let folder = self.game_folder(id)?;
        let meta = match previous {
            Some(_) => serde_json::json!({ "appProperties": props }),
            None => serde_json::json!({ "name": "save.zip", "parents": [folder], "appProperties": props }),
        };
        let f = self.upload(previous.map(|p| p.file_id.as_str()), meta, "application/zip", blob)?;
        // The content hash is re-checked on every download, so a missing checksum isn't fatal.
        if f.sha256_checksum.as_deref().is_some_and(|c| c != blob_sha) {
            return Err(CloudError::Other(format!("{id}: Drive stored different bytes than were sent")));
        }
        let manifest = Manifest {
            schema_version: 1,
            game_id: id.into(),
            content_sha256: hash.clone(),
            blob_sha256: blob_sha,
            size,
            file_count: files.len(),
            updated_at: archive::iso(&crate::save::backup::now_timestamp()),
            origin_device: crate::server::discovery::host_name(),
            revision,
        };
        let json = serde_json::to_vec_pretty(&manifest).map_err(|e| CloudError::Other(e.to_string()))?;
        let q = format!("'{folder}' in parents and name='manifest.json'");
        let existing = self.list(&q)?.into_iter().next().map(|f| f.id);
        let meta = match existing {
            Some(_) => serde_json::json!({}),
            None => serde_json::json!({ "name": "manifest.json", "parents": [folder], "appProperties": { "ssm": "manifest", "game_id": id } }),
        };
        self.upload(existing.as_deref(), meta, "application/json", json)?;
        Ok(hash)
    }

    /// Downloads and fully verifies a cloud save: blob checksum, safe unzip, content hash.
    pub fn download_save(&mut self, s: &CloudSave) -> Result<Vec<SaveFile>, CloudError> {
        if s.size > MAX_BLOB {
            return Err(CloudError::Other("cloud save is too big".into()));
        }
        let id = s.file_id.clone();
        let blob = self.send(|h| h.get(format!("{API}/{id}")).query(&[("alt", "media")]))?.bytes()?;
        if !s.blob_sha256.is_empty() && sha256_hex(&blob) != s.blob_sha256 {
            return Err(CloudError::Other("the cloud save arrived damaged".into()));
        }
        let mut files = archive::unzip(&blob).map_err(CloudError::Other)?;
        if content_hash(&mut files) != s.content_sha256 {
            return Err(CloudError::Other("the cloud save doesn't match its hash".into()));
        }
        Ok(files)
    }
}

/// One game's copy in the cloud, as the listing reports it.
#[derive(Clone, Debug, PartialEq)]
pub struct CloudSave {
    pub file_id: String,
    pub content_sha256: String,
    pub blob_sha256: String,
    pub size: u64,
    pub revision: u64,
}
