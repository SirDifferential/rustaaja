//! Save only the source position of an escaping panic. A hook alone would
//! also report panics caught inside a library.
use std::{cell::RefCell, ffi::CString, panic, process::ExitCode};

unsafe extern "C" {
    fn crash_install(
        version: *const libc::c_char,
        revision: *const libc::c_char,
        qt: *const libc::c_char,
    );
    fn crash_panic(file: *const libc::c_char, line: u32);
}

thread_local! {
    static LOCATION: RefCell<Option<(CString, u32)>> = const { RefCell::new(None) };
}

pub fn supervise(run: fn() -> ExitCode) -> ExitCode {
    let version = cstring(env!("CARGO_PKG_VERSION"));
    let revision = option_env!("RUSTAAJA_REVISION")
        .filter(|s| !s.is_empty() && s.bytes().all(|b| b.is_ascii_hexdigit()))
        .unwrap_or("unknown");
    let revision = cstring(revision);
    // SAFETY: Called once during startup. The C side copies both strings.
    unsafe { crash_install(version.as_ptr(), revision.as_ptr(), std::ptr::null()) };
    panic::set_hook(Box::new(|info| {
        let location = info.location().and_then(|loc| {
            let path = loc.file();
            if path.starts_with("cli/src/")
                && path.ends_with(".rs")
                && path.len() <= 240
                && path
                    .bytes()
                    .all(|b| b.is_ascii_alphanumeric() || b"/_-.".contains(&b))
                && !path.contains("..")
            {
                Some((cstring(path), loc.line()))
            } else {
                None
            }
        });
        LOCATION.set(location);
    }));
    match panic::catch_unwind(run) {
        Ok(status) => status,
        Err(payload) => {
            let (file, line) = LOCATION.take().unwrap_or_else(|| (cstring("-"), 0));
            // SAFETY: The record is written synchronously from a live C string.
            unsafe { crash_panic(file.as_ptr(), line) };
            eprintln!("Rustaaja CLI panicked. Check Help → Crash diagnostics in Rustaaja.");
            panic::resume_unwind(payload)
        }
    }
}

fn cstring(s: &str) -> CString {
    CString::new(s).expect("validated ASCII build metadata")
}
