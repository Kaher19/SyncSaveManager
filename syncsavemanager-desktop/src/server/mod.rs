//! LAN server: TCP sessions (docs/protocol.md) and UDP discovery.

pub mod discovery;
pub mod proto;
pub mod put;

use crate::save::{dolphin, hash};
use proto::{Command, ProtoError, err, parse_command, read_line, write_frame};
use std::io::{self, BufRead, BufReader, BufWriter, Write};
use std::net::{TcpListener, TcpStream};
use std::path::PathBuf;
use std::sync::{Arc, Mutex};

pub const TCP_PORT: u16 = 48201;

pub struct Ctx {
    pub dolphin: PathBuf,
    pub app_data: PathBuf,
    pub put_lock: Mutex<()>,
    pub pairing: Mutex<crate::pair::Pairing>,
    /// False in tests: secrets go to the app data file store only.
    pub use_keyring: bool,
}

impl Ctx {
    pub fn new(dolphin: PathBuf, app_data: PathBuf, use_keyring: bool) -> Self {
        Ctx { dolphin, app_data, put_lock: Mutex::new(()), pairing: Mutex::default(), use_keyring }
    }

    pub fn pairing(&self) -> std::sync::MutexGuard<'_, crate::pair::Pairing> {
        self.pairing.lock().unwrap_or_else(|e| e.into_inner())
    }
}

/// Per-connection state.
#[derive(Default)]
struct Session {
    pair_id: Option<String>,
}

/// Accepts sessions forever, one thread each.
pub fn serve_on(listener: TcpListener, ctx: Arc<Ctx>) -> io::Result<()> {
    for stream in listener.incoming() {
        let stream = stream?;
        let ctx = ctx.clone();
        std::thread::spawn(move || {
            let peer = stream.peer_addr().map(|a| a.to_string()).unwrap_or_default();
            if let Err(e) = session(stream, &ctx) {
                eprintln!("session {peer}: {e}");
            }
        });
    }
    Ok(())
}

fn session(stream: TcpStream, ctx: &Ctx) -> io::Result<()> {
    let mut r = BufReader::new(stream.try_clone()?);
    let mut w = BufWriter::new(stream);
    let mut sess = Session::default();
    loop {
        let line = match read_line(&mut r) {
            Ok(Some(l)) => l,
            Ok(None) => return Ok(()),
            Err(e) => {
                write_err(&mut w, &err(400, e.to_string()))?;
                return Ok(());
            }
        };
        let result = parse_command(&line).and_then(|cmd| run(cmd, ctx, &mut sess, &mut r, &mut w));
        match result {
            Ok(true) => {}
            Ok(false) => return w.flush(),
            Err(e) => {
                write_err(&mut w, &e)?;
                if e.code == 400 {
                    return Ok(());
                }
            }
        }
        w.flush()?;
    }
}

fn write_err(w: &mut impl Write, e: &ProtoError) -> io::Result<()> {
    write!(w, "ERR {} {}\n", e.code, e.msg)?;
    w.flush()
}

fn io_err(e: io::Error) -> ProtoError {
    err(500, e.to_string())
}

/// Runs one command. Ok(false) ends the session.
fn run(cmd: Command, ctx: &Ctx, sess: &mut Session, r: &mut impl BufRead, w: &mut impl Write) -> Result<bool, ProtoError> {
    match cmd {
        Command::List => {
            let lines: Vec<String> = dolphin::saves(&ctx.dolphin)
                .map_err(io_err)?
                .iter()
                .filter_map(|s| dolphin::list_line(s).ok())
                .collect();
            write!(w, "OK {}\n", lines.len()).map_err(io_err)?;
            for l in lines {
                write!(w, "{l}\n").map_err(io_err)?;
            }
        }
        Command::Manifest(id) => {
            let mut files = read(ctx, &id)?;
            files.sort_by(|a, b| a.path.as_bytes().cmp(b.path.as_bytes()));
            write!(w, "OK {}\n", files.len()).map_err(io_err)?;
            for f in &files {
                write!(w, "{} {} {}\n", hash::sha256_hex(&f.data), f.data.len(), f.path).map_err(io_err)?;
            }
        }
        Command::Get(id) => {
            let mut files = read(ctx, &id)?;
            let total: u64 = files.iter().map(|f| f.data.len() as u64).sum();
            let h = hash::content_hash(&mut files);
            write!(w, "OK {} {} {}\n", files.len(), total, h).map_err(io_err)?;
            for f in &files {
                write_frame(w, &f.path, &f.data).map_err(io_err)?;
            }
        }
        Command::Put { id, files, bytes, hash } => match put::put(ctx, r, &id, files, bytes, &hash) {
            Ok(h) => write!(w, "OK {h}\n").map_err(io_err)?,
            // The stream may be mid-frame, so a failed PUT always ends the session.
            Err(e) => {
                write_err(w, &e).map_err(io_err)?;
                return Ok(false);
            }
        },
        Command::Status => {
            let l = crate::sync::check::status_line(&ctx.app_data).map_err(io_err)?;
            write!(w, "{l}\n").map_err(io_err)?;
        }
        Command::Check { id, wii, base_wii } => {
            // put_lock also serializes state.txt updates
            let _guard = ctx.put_lock.lock().unwrap_or_else(|e| e.into_inner());
            let l = crate::sync::check::check_line(&ctx.dolphin, &ctx.app_data, &id, wii.as_deref(), base_wii.as_deref())
                .map_err(io_err)?;
            write!(w, "{l}\n").map_err(io_err)?;
        }
        Command::Pair1 { console_id, commit } => {
            let pk = ctx.pairing().pair1(&console_id, commit)?;
            sess.pair_id = Some(console_id);
            write!(w, "OK {}\n", crate::pair::exchange::hex(&pk)).map_err(io_err)?;
        }
        Command::Pair2 { pk_wii } => {
            let id = sess.pair_id.clone().ok_or_else(|| err(403, "send PAIR1 first"))?;
            let code = ctx.pairing().pair2(&id, pk_wii)?;
            println!("Pairing request from {}: code {code}. Type 'approve' if the Wii shows the same code, or 'reject'.", crate::pair::console_name(&id));
            write!(w, "OK\n").map_err(io_err)?;
        }
        Command::PairWait => {
            let id = sess.pair_id.clone().ok_or_else(|| err(403, "send PAIR1 first"))?;
            let answer = ctx.pairing().wait(&id)?;
            write!(w, "OK {answer}\n").map_err(io_err)?;
        }
        Command::Bye => {
            write!(w, "OK\n").map_err(io_err)?;
            return Ok(false);
        }
    }
    Ok(true)
}

fn read(ctx: &Ctx, id: &str) -> Result<Vec<hash::SaveFile>, ProtoError> {
    let save = dolphin::find(&ctx.dolphin, id).ok_or_else(|| err(404, format!("no save for {id}")))?;
    hash::read_save(&save.data_dir).map_err(|e| err(500, format!("cannot read save: {e}")))
}

#[cfg(test)]
pub mod tests {
    use super::*;
    use std::io::Read;
    use std::path::Path;

    /// A temp Dolphin user dir with RSPE = testdata vector "single".
    pub fn fixture_dolphin(tag: &str) -> PathBuf {
        let root = std::env::temp_dir().join(format!("ssm-{tag}-{}", std::process::id()));
        let data = dolphin::titles_dir(&root).join("52535045").join("data");
        std::fs::create_dir_all(&data).unwrap();
        let src = Path::new(env!("CARGO_MANIFEST_DIR")).join("../testdata/hash-vectors/single/data.bin");
        std::fs::copy(src, data.join("data.bin")).unwrap();
        root
    }

    pub fn start(dolphin: PathBuf) -> (TcpStream, Arc<Ctx>) {
        let listener = TcpListener::bind("127.0.0.1:0").unwrap();
        let addr = listener.local_addr().unwrap();
        let app_data = dolphin.join("appdata");
        let ctx = Arc::new(Ctx::new(dolphin, app_data, false));
        let c = ctx.clone();
        std::thread::spawn(move || serve_on(listener, c));
        (TcpStream::connect(addr).unwrap(), ctx)
    }

    pub fn line(r: &mut impl BufRead) -> String {
        read_line(r).unwrap().unwrap()
    }

    #[test]
    fn list_and_get_round_trip() {
        let root = fixture_dolphin("srv");
        let (s, _) = start(root.clone());
        let mut r = BufReader::new(s.try_clone().unwrap());
        let mut w = s;
        let want = "9db183e2b3f2616170d903a13c2699fc5e73c104717fa073f7838ed96d7a0d95";

        w.write_all(b"LIST\n").unwrap();
        assert_eq!(line(&mut r), "OK 1");
        assert_eq!(line(&mut r), format!("RSPE {want} 1 10"));

        w.write_all(b"GET RSPE\n").unwrap();
        assert_eq!(line(&mut r), format!("OK 1 10 {want}"));
        let (path, data) = proto::read_frame(&mut r, 100).unwrap();
        assert_eq!((path.as_str(), data.as_slice()), ("data.bin", &b"hello wii\n"[..]));

        w.write_all(b"GET RMCE\n").unwrap();
        assert!(line(&mut r).starts_with("ERR 404 "));

        w.write_all(format!("CHECK RSPE {want} -\n").as_bytes()).unwrap();
        assert_eq!(line(&mut r), format!("OK no_cloud none {want}"));
        w.write_all(b"CHECK RMCE - -\n").unwrap();
        assert_eq!(line(&mut r), "OK no_cloud none -");
        w.write_all(b"STATUS\n").unwrap();
        assert_eq!(line(&mut r), "OK automatic disabled -");

        w.write_all(b"BYE\n").unwrap();
        assert_eq!(line(&mut r), "OK");
        let mut rest = Vec::new();
        r.read_to_end(&mut rest).unwrap();
        assert!(rest.is_empty());
        std::fs::remove_dir_all(root).unwrap();
    }
}
