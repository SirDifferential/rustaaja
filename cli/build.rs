use std::{env, path::PathBuf, process::Command};

fn main() {
    println!("cargo:rerun-if-changed=src/crash.c");
    println!("cargo:rerun-if-changed=src/crash.h");
    println!("cargo:rerun-if-env-changed=CC");
    let object = PathBuf::from(env::var_os("OUT_DIR").unwrap()).join("crash.o");
    // Only the executable needs the Linux signal handler shared with Qt.
    let status = Command::new(env::var_os("CC").unwrap_or_else(|| "cc".into()))
        .args([
            "-std=c11",
            "-O2",
            "-g1",
            "-fPIC",
            "-Wall",
            "-Wextra",
            "-c",
            "src/crash.c",
            "-o",
        ])
        .arg(&object)
        .status()
        .expect("C compiler required for Linux diagnostics");
    assert!(status.success());
    println!("cargo:rustc-link-arg-bin=rustaaja-cli={}", object.display());
    println!("cargo:rustc-link-arg-bin=rustaaja-cli=-Wl,--build-id=sha1");
}
