//! LAN server: TCP sessions (docs/protocol.md) and UDP discovery.

pub mod app;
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
    pub cloud: Mutex<crate::cloud::worker::CloudStatus>,
    /// Set to make the cloud worker run a pass now (after a PUT, connect or disconnect).
    pub cloud_kick: std::sync::atomic::AtomicBool,
    /// The state each game got in the last CHECK from a Wii this session (shown by the window).
    pub last_wii: Mutex<std::collections::HashMap<String, String>>,
    /// The last Wii that searched for or connected to this PC, and when (shown by the window).
    pub wii_seen: Mutex<Option<(std::net::IpAddr, std::time::Instant)>>,
}

impl Ctx {
    pub fn saw_wii(&self, ip: std::net::IpAddr) {
        *self.wii_seen.lock().unwrap_or_else(|e| e.into_inner()) = Some((ip, std::time::Instant::now()));
    }

    pub fn new(dolphin: PathBuf, app_data: PathBuf, use_keyring: bool) -> Self {
        Ctx {
            dolphin,
            app_data,
            put_lock: Mutex::new(()),
            pairing: Mutex::default(),
            use_keyring,
            cloud: Mutex::default(),
            cloud_kick: Default::default(),
            last_wii: Mutex::default(),
            wii_seen: Mutex::default(),
        }
    }

    pub fn cloud(&self) -> std::sync::MutexGuard<'_, crate::cloud::worker::CloudStatus> {
        self.cloud.lock().unwrap_or_else(|e| e.into_inner())
    }

    /// Approves or rejects the waiting pairing attempt; on approval stores the console. Returns its name.
    pub fn decide_pairing(&self, approve: bool) -> io::Result<Option<String>> {
        let Some(a) = self.pairing().decide(approve) else { return Ok(None) };
        let name = crate::pair::console_name(&a.console_id);
        crate::pair::store::save(&self.app_data, self.use_keyring, &a.console_id, &name, &a.secret)?;
        Ok(Some(name))
    }

    pub fn pairing(&self) -> std::sync::MutexGuard<'_, crate::pair::Pairing> {
        self.pairing.lock().unwrap_or_else(|e| e.into_inner())
    }
}

/// Per-connection state.
#[derive(Default)]
struct Session {
    pair_id: Option<String>,
    authed: bool,
    /// Between AUTH and AUTHOK: (console_id, secret, nonce_wii, nonce_pc).
    challenge: Option<(String, crate::pair::exchange::Key, [u8; 16], [u8; 16])>,
}

/// Accepts sessions forever, one thread each.
pub fn serve_on(listener: TcpListener, ctx: Arc<Ctx>) -> io::Result<()> {
    for stream in listener.incoming() {
        let stream = stream?;
        let ctx = ctx.clone();
        if let Ok(a) = stream.peer_addr() {
            ctx.saw_wii(a.ip());
        }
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
    if !sess.authed && !cmd.is_pre_auth() {
        return Err(err(401, "authenticate first (AUTH)"));
    }
    match cmd {
        Command::Auth { console_id, nonce_wii } => {
            use crate::pair::exchange;
            let secret = crate::pair::store::load(&ctx.app_data, ctx.use_keyring, &console_id)
                .ok_or_else(|| err(401, "unknown console: pair it first"))?;
            let nonce_pc = exchange::random::<16>();
            let proof = exchange::proof_pc(&secret, &console_id, &nonce_wii, &nonce_pc);
            sess.challenge = Some((console_id, secret, nonce_wii, nonce_pc));
            write!(w, "OK {} {}\n", exchange::hex(&nonce_pc), exchange::hex(&proof)).map_err(io_err)?;
        }
        Command::AuthOk { proof } => {
            let (id, secret, nw, np) = sess.challenge.take().ok_or_else(|| err(401, "send AUTH first"))?;
            if !crate::pair::exchange::verify_wii(&secret, &id, &nw, &np, &proof) {
                write_err(w, &err(401, "authentication failed")).map_err(io_err)?;
                return Ok(false);
            }
            sess.authed = true;
            write!(w, "OK\n").map_err(io_err)?;
        }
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
        Command::Titles(ids) => {
            let titles = dolphin::titles_dir(&ctx.dolphin);
            write!(w, "OK {}\n", ids.len()).map_err(io_err)?;
            for id in ids {
                write!(w, "{}\n", title_line(&id, &crate::games::info(&id, &titles))).map_err(io_err)?;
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
            Ok(h) => {
                ctx.cloud_kick.store(true, std::sync::atomic::Ordering::SeqCst); // upload it (§15.7)
                write!(w, "OK {h}\n").map_err(io_err)?
            }
            // The stream may be mid-frame, so a failed PUT always ends the session.
            Err(e) => {
                write_err(w, &e).map_err(io_err)?;
                return Ok(false);
            }
        },
        Command::Status => {
            let (global, last) = {
                let c = ctx.cloud();
                (c.global, c.last_sync.clone())
            };
            let l = crate::sync::check::status_line(&ctx.app_data, global.as_str(), last.as_deref()).map_err(io_err)?;
            write!(w, "{l}\n").map_err(io_err)?;
        }
        Command::Check { id, wii, base_wii } => {
            // put_lock also serializes state.txt updates
            let _guard = ctx.put_lock.lock().unwrap_or_else(|e| e.into_inner());
            let cloud = ctx.cloud().view(&id);
            let l = crate::sync::check::check_line(
                &ctx.dolphin,
                &ctx.app_data,
                &id,
                wii.as_deref(),
                base_wii.as_deref(),
                cloud.as_view(),
            )
            .map_err(io_err)?;
            if let Some(state) = l.split(' ').nth(1) {
                ctx.last_wii.lock().unwrap_or_else(|e| e.into_inner()).insert(id.clone(), state.to_string());
            }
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
        Command::AppInfo => match app::bundle(&ctx.app_data) {
            Some(b) => write!(w, "OK {} {} {}\n", b.version, b.sha256, b.bytes.len()).map_err(io_err)?,
            None => write!(w, "OK none\n").map_err(io_err)?,
        },
        Command::GetApp => match app::bundle(&ctx.app_data) {
            Some(b) => {
                write!(w, "OK {} {}\n", b.bytes.len(), b.sha256).map_err(io_err)?;
                w.write_all(&b.bytes).map_err(io_err)?;
            }
            None => write_err(w, &err(404, "no Wii app bundled with the PC app")).map_err(io_err)?,
        },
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

/// One TITLES reply line: `<ID4>\t<title>\t<region>\t<publisher>\t<year>`, "-" for unknown values.
fn title_line(id: &str, g: &crate::games::GameInfo) -> String {
    let clean = |v: &str| {
        let v: String = v.chars().map(|c| if c.is_control() { ' ' } else { c }).collect();
        if v.trim().is_empty() { "-".to_string() } else { v.trim().to_string() }
    };
    format!("{id}\t{}\t{}\t{}\t{}", clean(&g.title), clean(&g.region), clean(&g.publisher), clean(&g.year))
}

#[test]
fn title_lines_have_no_tabs_inside_values() {
    let g = crate::games::GameInfo { title: "A\tB\nC".into(), year: "2006".into(), ..Default::default() };
    assert_eq!(title_line("RSPE", &g), "RSPE\tA B C\t-\t-\t2006");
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

    pub struct Server {
        pub addr: std::net::SocketAddr,
        pub ctx: Arc<Ctx>,
    }

    impl Server {
        pub fn connect(&self) -> (BufReader<TcpStream>, TcpStream) {
            let s = TcpStream::connect(self.addr).unwrap();
            (BufReader::new(s.try_clone().unwrap()), s)
        }

        /// A paired, authenticated session.
        pub fn login(&self) -> (BufReader<TcpStream>, TcpStream) {
            use crate::pair::exchange::{hex, proof_pc, unhex};
            let (id, secret, nw) = ("0017ab123456", [9u8; 32], [1u8; 16]);
            crate::pair::store::save(&self.ctx.app_data, false, id, "Wii 123456", &secret).unwrap();
            let (mut r, mut w) = self.connect();
            w.write_all(format!("AUTH {id} {}\n", hex(&nw)).as_bytes()).unwrap();
            let l = line(&mut r);
            let (np, proof) = l.strip_prefix("OK ").unwrap().split_once(' ').unwrap();
            let np = unhex::<16>(np).unwrap();
            assert_eq!(unhex::<32>(proof).unwrap(), proof_pc(&secret, id, &nw, &np), "PC proves it knows the secret");
            let mut m = <hmac::Hmac<sha2::Sha256> as hmac::KeyInit>::new_from_slice(&secret).unwrap();
            for p in [&b"SSM-AUTH-WII-1"[..], id.as_bytes(), &nw, &np] {
                hmac::Mac::update(&mut m, p);
            }
            let mine = hmac::Mac::finalize(m).into_bytes();
            w.write_all(format!("AUTHOK {}\n", hex(&mine)).as_bytes()).unwrap();
            assert_eq!(line(&mut r), "OK");
            (r, w)
        }
    }

    pub fn start(dolphin: PathBuf) -> Server {
        let listener = TcpListener::bind("127.0.0.1:0").unwrap();
        let addr = listener.local_addr().unwrap();
        let app_data = dolphin.join("appdata");
        let ctx = Arc::new(Ctx::new(dolphin, app_data, false));
        let c = ctx.clone();
        std::thread::spawn(move || serve_on(listener, c));
        Server { addr, ctx }
    }

    pub fn line(r: &mut impl BufRead) -> String {
        read_line(r).unwrap().unwrap()
    }

    #[test]
    fn requires_auth_and_rejects_unknown_or_wrong_proofs() {
        let root = fixture_dolphin("auth");
        let srv = start(root.clone());
        let ctx = &srv.ctx;
        let (mut r, mut w) = srv.connect();
        w.write_all(b"LIST\n").unwrap();
        assert!(line(&mut r).starts_with("ERR 401 "));
        w.write_all(b"AUTH 0017ab123456 00000000000000000000000000000000\n").unwrap();
        assert!(line(&mut r).starts_with("ERR 401 "), "unknown console");
        crate::pair::store::save(&ctx.app_data, false, "0017ab123456", "Wii", &[9u8; 32]).unwrap();
        w.write_all(b"AUTH 0017ab123456 00000000000000000000000000000000\n").unwrap();
        assert!(line(&mut r).starts_with("OK "));
        w.write_all(format!("AUTHOK {}\n", "0".repeat(64)).as_bytes()).unwrap();
        assert!(line(&mut r).starts_with("ERR 401 "));
        let mut rest = Vec::new();
        r.read_to_end(&mut rest).unwrap();
        assert!(rest.is_empty(), "closed after a wrong proof");
        std::fs::remove_dir_all(root).unwrap();
    }

    #[test]
    fn list_and_get_round_trip() {
        let root = fixture_dolphin("srv");
        let (mut r, mut w) = start(root.clone()).login();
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
        w.write_all(b"TITLES RZZE RZZP\n").unwrap();
        assert_eq!(line(&mut r), "OK 2");
        assert_eq!(line(&mut r), "RZZE\tRZZE\t-\t-\t-");
        assert_eq!(line(&mut r), "RZZP\tRZZP\t-\t-\t-");

        w.write_all(b"APPINFO\n").unwrap();
        assert_eq!(line(&mut r), "OK none");
        let dol = b"\x00\x01SSM-VERSION:0.0.2\x00code".to_vec();
        let wii = root.join("appdata/wii");
        std::fs::create_dir_all(&wii).unwrap();
        std::fs::write(wii.join("boot.dol"), &dol).unwrap();
        let sha = hash::sha256_hex(&dol);
        w.write_all(b"APPINFO\n").unwrap();
        assert_eq!(line(&mut r), format!("OK 0.0.2 {sha} {}", dol.len()));
        w.write_all(b"GETAPP\n").unwrap();
        assert_eq!(line(&mut r), format!("OK {} {sha}", dol.len()));
        let mut got = vec![0u8; dol.len()];
        r.read_exact(&mut got).unwrap();
        assert_eq!(got, dol);

        w.write_all(b"BYE\n").unwrap();
        assert_eq!(line(&mut r), "OK");
        let mut rest = Vec::new();
        r.read_to_end(&mut rest).unwrap();
        assert!(rest.is_empty());
        std::fs::remove_dir_all(root).unwrap();
    }
}
