use serde_json::Value;
use std::{
    fs::{self, DirBuilder, File},
    io::{Read, Write},
    os::unix::{fs::DirBuilderExt, process::CommandExt},
    path::{Path, PathBuf},
    process::{Child, Command, Stdio},
    thread,
    time::{Duration, Instant},
};

type Result<T> = std::result::Result<T, &'static str>;

#[derive(serde::Serialize)]
pub struct Worker {
    pub server: PathBuf,
    pub model: PathBuf,
    pub batch: u32,
    pub gpu_layers: String,
}

struct Socket(PathBuf);

impl Socket {
    fn new() -> Result<Self> {
        use std::sync::atomic::{AtomicU64, Ordering};
        static NEXT: AtomicU64 = AtomicU64::new(0);
        let root = std::env::temp_dir().join(format!(
            "rustaaja-probe-{}-{}",
            std::process::id(),
            NEXT.fetch_add(1, Ordering::Relaxed)
        ));
        // --host accepts a comma-separated list. Only allow one local socket.
        let path = root.join("worker.sock");
        let bytes = path.as_os_str().as_encoded_bytes();
        if !root.is_absolute() || bytes.contains(&b',') || bytes.len() >= 108 {
            return Err("Use a short absolute TMPDIR without commas");
        }
        DirBuilder::new()
            .mode(0o700)
            .create(&root)
            .map_err(|_| "Cannot create private socket directory")?;
        Ok(Self(path))
    }
}

impl Drop for Socket {
    fn drop(&mut self) {
        let _ = fs::remove_file(&self.0);
        let _ = fs::remove_dir(self.0.parent().unwrap());
    }
}

pub struct Server {
    process: Child,
    socket: Socket,
}

impl Drop for Server {
    fn drop(&mut self) {
        let _ = self.process.kill();
        let _ = self.process.wait();
    }
}

pub(super) fn command(args: &Worker, socket: &Path) -> Result<Command> {
    if !args.server.is_absolute() || !args.server.is_file() {
        return Err("Supply an absolute path to the installed llama-server executable");
    }
    let mut magic = [0; 4];
    if !args.model.is_absolute()
        || !args.model.is_file()
        || File::open(&args.model)
            .and_then(|mut f| f.read_exact(&mut magic))
            .is_err()
        || &magic != b"GGUF"
    {
        return Err("Supply an absolute path to a readable local GGUF model");
    }
    let mut cmd = Command::new(&args.server);
    cmd.env_clear()
        .arg("--model")
        .arg(&args.model)
        .arg("--host")
        .arg(socket)
        .args([
            "--offline",
            "--no-ui",
            "--no-agent",
            "--no-mmproj",
            "--no-slots",
            "--no-cache-prompt",
            "--no-cache-idle-slots",
            "--cache-ram",
            "0",
            "--no-context-shift",
            "--reasoning",
            "off",
            "--no-repack",
            "--threads",
            "8",
            "--threads-batch",
            "8",
            "--parallel",
            "1",
            "--ctx-size",
            "2048",
            "--log-disable",
        ])
        .arg("--batch-size")
        .arg(args.batch.to_string())
        .arg("--ubatch-size")
        .arg(args.batch.to_string())
        .arg("--gpu-layers")
        .arg(&args.gpu_layers);
    if args.gpu_layers == "auto" {
        cmd.args(["--fit", "on", "--fit-target", "1024", "--fit-ctx", "2048"]);
    } else {
        cmd.args(["--fit", "off"]);
    }
    Ok(cmd)
}

impl Server {
    pub fn start(args: &Worker) -> Result<Self> {
        let socket = Socket::new()?;
        Self::spawn(command(args, &socket.0)?, socket, Duration::from_secs(120))
    }

    fn spawn(mut command: Command, socket: Socket, timeout: Duration) -> Result<Self> {
        let parent = std::process::id();
        // SAFETY: Linux only. The child uses only async-signal-safe operations
        // before exec. Refuse to run if the supervisor died before prctl.
        unsafe {
            command.pre_exec(move || {
                if libc::prctl(libc::PR_SET_PDEATHSIG, libc::SIGKILL) < 0 {
                    return Err(std::io::Error::last_os_error());
                }
                if libc::getppid() as u32 != parent {
                    return Err(std::io::ErrorKind::Interrupted.into());
                }
                Ok(())
            });
        }
        let process = command
            .current_dir(socket.0.parent().unwrap())
            .stdin(Stdio::null())
            .stdout(Stdio::null())
            .stderr(Stdio::null())
            .spawn()
            .map_err(|_| "Cannot start llama-server")?;
        let mut server = Self { process, socket };
        let start = Instant::now();
        while start.elapsed() < timeout {
            server.alive()?;
            if server.socket.0.exists() {
                match server.request("health", None, 1) {
                    Ok(v) if v["status"] == "ok" => return Ok(server),
                    Err("Cannot run /usr/bin/curl") => return Err("Cannot run /usr/bin/curl"),
                    _ => {}
                }
            }
            thread::sleep(Duration::from_millis(50));
        }
        Err("Worker startup timed out")
    }

    fn alive(&mut self) -> Result<()> {
        match self.process.try_wait() {
            Ok(None) => Ok(()),
            _ => Err("Worker exited unexpectedly. Check the model, runtime and memory limits"),
        }
    }

    pub fn peak_kib(&self) -> Option<u64> {
        fs::read_to_string(format!("/proc/{}/status", self.process.id()))
            .ok()?
            .lines()
            .find_map(|line| {
                line.strip_prefix("VmHWM:")?
                    .split_whitespace()
                    .next()?
                    .parse()
                    .ok()
            })
    }

    pub fn complete(&mut self, data: &Value, seconds: u32) -> Result<Value> {
        self.alive()?;
        let result = self.request("v1/chat/completions", Some(data), seconds);
        self.alive()?;
        result
    }

    // curl owns HTTP framing and timeouts. Disable config files, proxies and
    // redirects. Text goes through stdin only, never argv, files or diagnostics.
    pub(super) fn request(&self, route: &str, data: Option<&Value>, seconds: u32) -> Result<Value> {
        let mut curl = Command::new("/usr/bin/curl");
        curl.env_clear()
            .args([
                "-q",
                "--silent",
                "--fail",
                "--max-filesize",
                "65536",
                "--connect-timeout",
                "1",
                "--max-time",
            ])
            .arg(seconds.to_string())
            .arg("--unix-socket")
            .arg(&self.socket.0)
            .arg(format!("http://localhost/{route}"))
            .stdin(Stdio::null())
            .stdout(Stdio::piped())
            .stderr(Stdio::null());
        if data.is_some() {
            curl.args([
                "--header",
                "Content-Type: application/json",
                "--data-binary",
                "@-",
            ])
            .stdin(Stdio::piped());
        }
        let mut child = curl.spawn().map_err(|_| "Cannot run /usr/bin/curl")?;
        if let Some(value) = data {
            if child
                .stdin
                .take()
                .unwrap()
                .write_all(value.to_string().as_bytes())
                .is_err()
            {
                let _ = child.kill();
                let _ = child.wait();
                return Err("Cannot send worker request");
            }
        }
        let output = child
            .wait_with_output()
            .map_err(|_| "Worker transport failed")?;
        if !output.status.success() || output.stdout.len() > 65536 {
            return Err("Worker request failed, timed out or exceeded 64 KiB");
        }
        serde_json::from_slice(&output.stdout).map_err(|_| "Malformed worker reply")
    }
}
