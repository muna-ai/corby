/*
*   Corby
*   Copyright © 2026 NatML Inc. All rights reserved.
*/

use std::env;
use std::fs;
use std::io::Read;
use std::path::{Path, PathBuf};

// Must track COR_ABI_VERSION in include/corby/corby.h.
const ABI_VERSION: u32 = 2;

fn main() {
    let target_os = env::var("CARGO_CFG_TARGET_OS").unwrap();
    let target_arch = env::var("CARGO_CFG_TARGET_ARCH").unwrap();
    let out_dir = PathBuf::from(env::var_os("OUT_DIR").unwrap());
    let (linked, versioned) = match target_os.as_str() {
        "macos" => ("libcorby.dylib".to_owned(), format!("libcorby.{ABI_VERSION}.dylib")),
        "linux" => ("libcorby.so".to_owned(), format!("libcorby.so.{ABI_VERSION}")),
        _ => panic!("Corby supports Linux and macOS, not {target_os}"),
    };
    println!("cargo:rerun-if-env-changed=CORBY_LIBRARY_DIR");
    println!("cargo:rerun-if-changed=build.rs");
    println!("cargo:rerun-if-changed=Cargo.toml");

    // A local server build wins; otherwise use the server published with
    // this crate's version.
    let library = match env::var_os("CORBY_LIBRARY_DIR").map(PathBuf::from) {
        Some(source) => {
            let library = [&linked, &versioned]
                .into_iter()
                .map(|name| source.join(name))
                .find(|path| path.is_file())
                .unwrap_or_else(|| panic!("No {linked} or {versioned} in {}", source.display()));
            println!("cargo:rerun-if-changed={}", library.display());
            library
        }
        None => download_release(&target_os, &target_arch, &out_dir),
    };

    // The linker needs the unversioned name. The loader looks for the
    // versioned one, which is the server's soname or install name.
    copy(&library, &out_dir.join(&linked));
    copy(&library, &out_dir.join(&versioned));
    println!("cargo:rustc-link-search=native={}", out_dir.display());
    println!("cargo:rustc-link-lib=dylib=corby");
    // Applies to this crate's tests only. Dependents ship the library beside
    // their binary and read its path from DEP_CORBY_LIBRARY.
    println!("cargo:rustc-link-arg=-Wl,-rpath,{}", out_dir.display());
    println!("cargo:library={}", out_dir.join(&versioned).display());
}

/// Download the server library attached to the GitHub release tagged with
/// this crate's version, reusing it while the version is unchanged.
fn download_release(
    os: &str,
    arch: &str,
    out_dir: &Path
) -> PathBuf {
    let asset = match (os, arch) {
        ("linux", "x86_64") => "libcorby-x86_64-unknown-linux-gnu.so",
        _ => panic!(
            "No prebuilt Corby server for {os}-{arch}. Set CORBY_LIBRARY_DIR to the directory \
             that contains a built Corby server library"
        ),
    };
    let version = env::var("CARGO_PKG_VERSION").unwrap();
    let library = out_dir.join(asset);
    let marker = out_dir.join(".corby-version");
    let cached = fs::read_to_string(&marker).unwrap_or_default();
    if cached.trim() == version && library.is_file() {
        return library;
    }
    let url = format!("https://github.com/muna-ai/corby/releases/download/{version}/{asset}");
    eprintln!("Downloading {url}");
    let response = ureq::get(&url)
        .call()
        .unwrap_or_else(|error| panic!("Failed to download {url}: {error}"));
    let mut bytes = Vec::new();
    response
        .into_body()
        .into_reader()
        .read_to_end(&mut bytes)
        .unwrap_or_else(|error| panic!("Failed to read {url}: {error}"));
    fs::write(&library, &bytes).unwrap_or_else(|error| panic!("Failed to write {}: {error}", library.display()));
    fs::write(&marker, &version).expect("Failed to write Corby version marker");
    library
}

fn copy(
    from: &Path,
    to: &Path
) {
    let _ = fs::remove_file(to);
    fs::copy(from, to).unwrap_or_else(|error| panic!("Failed to copy {} to {}: {error}", from.display(), to.display()));
}
