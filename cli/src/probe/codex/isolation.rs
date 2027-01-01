//! Constrain the synthetic test child only. A TCP port is not a host allowlist.
//! No real credentials, remote endpoints or book input in this experiment.
use std::{
    fs::File,
    io,
    os::{
        fd::{AsRawFd, FromRawFd, OwnedFd},
        unix::process::CommandExt,
    },
    path::Path,
    process::Command,
};

// Linux Landlock UAPI. ABI 6 includes file truncation, device ioctls, TCP
// bind/connect and abstract Unix socket and signal scopes.
#[repr(C)]
struct Rules {
    fs: u64,
    net: u64,
    scopes: u64,
}
#[repr(C, packed)]
struct Beneath {
    rights: u64,
    fd: i32,
}
#[repr(C)]
struct Port {
    rights: u64,
    port: u64,
}

fn checked(result: libc::c_long) -> io::Result<libc::c_long> {
    if result < 0 {
        Err(io::Error::last_os_error())
    } else {
        Ok(result)
    }
}

fn prepare(binary: &Path, private: &Path, work: &Path, port: u16) -> io::Result<OwnedFd> {
    const EXEC: u64 = 1;
    const READ: u64 = 1 << 2;
    const FILE_OPS: u64 = (1 << 16) - 1;
    const CONNECT: u64 = 2;
    // SAFETY: query mode takes no attribute pointer.
    let abi = checked(unsafe { libc::syscall(libc::SYS_landlock_create_ruleset, 0, 0, 1) })?;
    if abi < 6 {
        return Err(io::Error::other("Landlock ABI 6 required"));
    }
    let rules = Rules {
        fs: FILE_OPS,
        net: 3,
        scopes: 3,
    };
    // SAFETY: the kernel copies the supplied structure and returns a new owned fd.
    let fd = unsafe {
        let raw = checked(libc::syscall(
            libc::SYS_landlock_create_ruleset,
            &rules,
            size_of::<Rules>(),
            0,
        ))?;
        OwnedFd::from_raw_fd(raw as i32)
    };
    for (path, rights) in [
        (binary, EXEC | READ),
        (work, READ | 8),
        (private, FILE_OPS & !EXEC),
        (Path::new("/dev/null"), READ | 2),
    ] {
        let file = File::open(path)?;
        let rule = Beneath {
            rights,
            fd: file.as_raw_fd(),
        };
        // SAFETY: both descriptors and the packed path attribute live through the call.
        checked(unsafe {
            libc::syscall(libc::SYS_landlock_add_rule, fd.as_raw_fd(), 1, &rule, 0)
        })?;
    }
    let network = Port {
        rights: CONNECT,
        port: port.into(),
    };
    // SAFETY: the kernel copies the port attribute synchronously.
    checked(unsafe { libc::syscall(libc::SYS_landlock_add_rule, fd.as_raw_fd(), 2, &network, 0) })?;
    Ok(fd)
}

// Keep this async-signal-safe for use between fork and exec.
fn apply(fd: &OwnedFd) -> io::Result<()> {
    // SAFETY: no pointers and a live ruleset descriptor.
    unsafe {
        checked(libc::prctl(libc::PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0).into())?;
        checked(libc::syscall(
            libc::SYS_landlock_restrict_self,
            fd.as_raw_fd(),
            0,
        ))?;
    }
    Ok(())
}

pub fn confine(
    cmd: &mut Command,
    binary: &Path,
    private: &Path,
    work: &Path,
    port: u16,
) -> io::Result<()> {
    let fd = prepare(binary, private, work, port)?;
    // SAFETY: apply only runs syscalls. The descriptor stays open until exec.
    unsafe {
        cmd.pre_exec(move || apply(&fd));
    }
    Ok(())
}

#[test]
#[ignore = "requires Linux Landlock ABI 6 and loopback"]
fn restrictions() {
    use std::{
        fs,
        net::{TcpListener, TcpStream},
        os::unix::fs::DirBuilderExt,
    };
    let root = Path::new("/tmp").join(format!("rustaaja-restrictions-{}", std::process::id()));
    fs::DirBuilder::new().mode(0o700).create(&root).unwrap();
    let dir = super::Private(root.clone());
    let home = root.join("home");
    let work = root.join("work");
    fs::create_dir(&home).unwrap();
    fs::create_dir(&work).unwrap();
    let sentinel = root.join("sentinel");
    fs::write(&sentinel, b"canary").unwrap();
    let allowed = TcpListener::bind("127.0.0.1:0").unwrap();
    let other = TcpListener::bind("127.0.0.1:0").unwrap();
    let fd = prepare(
        &std::env::current_exe().unwrap(),
        &home,
        &work,
        allowed.local_addr().unwrap().port(),
    )
    .unwrap();
    // Restrict only this thread. The parent test harness retains cleanup access.
    std::thread::spawn(move || {
        apply(&fd).unwrap();
        let denied = io::ErrorKind::PermissionDenied;
        assert_eq!(fs::read(&sentinel).unwrap_err().kind(), denied);
        assert_eq!(fs::write(&sentinel, b"x").unwrap_err().kind(), denied);
        assert_eq!(fs::write(work.join("x"), b"x").unwrap_err().kind(), denied);
        fs::write(home.join("x"), b"x").unwrap();
        assert_eq!(
            Command::new("/bin/true").status().unwrap_err().kind(),
            denied
        );
        TcpStream::connect(allowed.local_addr().unwrap()).unwrap();
        assert_eq!(
            TcpStream::connect(other.local_addr().unwrap())
                .unwrap_err()
                .kind(),
            denied
        );
    })
    .join()
    .unwrap();
    drop(dir);
    assert!(!root.exists());
}
