/*
*   Corby
*   Copyright © 2026 NatML Inc. All rights reserved.
*/

use std::env;
use std::fs;
use std::path::{Path, PathBuf};

// Must track COR_ABI_VERSION in include/corby/corby.h.
const ABI_VERSION: u32 = 2;

fn main() {
    let target_os = env::var("CARGO_CFG_TARGET_OS").unwrap();
    let out_dir = PathBuf::from(env::var_os("OUT_DIR").unwrap());
    let (linked, versioned) = match target_os.as_str() {
        "macos" => ("libcorby.dylib".to_owned(), format!("libcorby.{ABI_VERSION}.dylib")),
        "linux" => ("libcorby.so".to_owned(), format!("libcorby.so.{ABI_VERSION}")),
        _ => panic!("Corby supports Linux and macOS, not {target_os}"),
    };
    println!("cargo:rerun-if-env-changed=CORBY_LIBRARY_DIR");
    println!("cargo:rerun-if-changed=build.rs");

    // Prebuilt servers are not published yet, so a local build is required.
    let Some(source) = env::var_os("CORBY_LIBRARY_DIR").map(PathBuf::from) else {
        panic!("Set CORBY_LIBRARY_DIR to the directory that contains a built Corby server library");
    };
    let library = [&linked, &versioned]
        .into_iter()
        .map(|name| source.join(name))
        .find(|path| path.is_file())
        .unwrap_or_else(|| panic!("No {linked} or {versioned} in {}", source.display()));
    println!("cargo:rerun-if-changed={}", library.display());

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

fn copy(
    from: &Path,
    to: &Path
) {
    let _ = fs::remove_file(to);
    fs::copy(from, to).unwrap_or_else(|error| panic!("Failed to copy {} to {}: {error}", from.display(), to.display()));
}
