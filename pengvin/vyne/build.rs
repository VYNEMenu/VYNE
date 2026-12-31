//! Compiles VYNE's C++ (the rest of this repository), the stand-ins (compat/) and the port's start
//! (port/) into one archive, linked whole into the cdylib only: the unit tests of the Rust
//! half never run VYNE's static constructors.
//!
//! VYNE's own files are never changed. A copy of them goes to `OUT_DIR`, where [`rewrite`] turns
//! what is Windows' into what compat/ has, and `port/port.patch` makes the changes that need thought.
//! To change the patch, see CLAUDE.md.
use std::{
    fs,
    path::{Path, PathBuf},
};

/// What the port uses of ScriptHook VI's core. PengVIn does the rest: the loader, the window
/// hook and the Direct3D overlay.
const CORE: [&str; 10] = [
    "crossmap",
    "denylist",
    "invoker",
    "native_table",
    "online_guard",
    "overlay_drawlist",
    "pattern",
    "pe",
    "probes",
    "worldfx_shapes",
];

/// The folders of the repository the port is built from.
const SOURCES: [&str; 4] = ["samples/trainer", "sdk/include", "src/core", "src/games"];

/// VYNE is written for Visual C++: its exceptions, its path separators, and functions of the
/// title that are Win64's without saying so.
fn rewrite(text: &str) -> String {
    text.replace("\r\n", "\n")
        .split_inclusive('\n')
        .map(|line| {
            let line = match line.strip_prefix("#ifdef _WIN32") {
                Some(rest) => format!("#if defined(_WIN32) || defined(VYNE_PENGVIN){rest}"),
                None => line.to_owned(),
            };
            line.replace("__try", "VY_TRY")
                .replace("__except", "VY_EXCEPT")
                .replace("std::fopen(", "vyFopen(")
                .replace("(*)(", "(__fastcall*)(")
                // What a function of the title starts with, whatever another mod put there.
                .replace("std::memcmp(", "vyMemcmp(")
                .replace("at[j] == 0x83 && at[j + 1] == 0x79 && at[j + 2] == 0x10", "vyIsNative(at, j)")
                .replace("p[k] == 0x83 && p[k + 1] == 0x79 && p[k + 2] == 0x10", "vyIsNative(p, k)")
        })
        .collect()
}

/// One place of a file that `port.patch` changes: the line it is expected at, and what it was and is.
struct Hunk<'a> {
    line: usize,
    old: Vec<&'a str>,
    new: Vec<&'a str>,
}

/// The files of a unified diff made with `diff -u`, and their hunks.
fn parse(patch: &str) -> Vec<(&str, Vec<Hunk<'_>>)> {
    let mut files: Vec<(&str, Vec<Hunk<'_>>)> = Vec::new();
    let mut left = (0, 0); // lines of the current hunk still to come: old, new
    for line in patch.split_inclusive('\n') {
        if left == (0, 0) {
            if let Some(name) = line.strip_prefix("+++ b/") {
                files.push((name.trim_end(), Vec::new()));
            } else if let Some(head) = line.strip_prefix("@@ -") {
                let mut parts = head.split(' ');
                let mut range = || {
                    let part = parts.next().expect("a hunk's range").trim_start_matches('+');
                    let (at, len) = part.split_once(',').unwrap_or((part, "1"));
                    (at.parse::<usize>().expect("a line"), len.parse::<usize>().expect("a length"))
                };
                let (old, new) = (range(), range());
                left = (old.1, new.1);
                let hunks = &mut files.last_mut().expect("a file before its hunks").1;
                hunks.push(Hunk { line: old.0, old: Vec::new(), new: Vec::new() });
            }
            continue;
        }
        let hunk = files.last_mut().and_then(|(_, hunks)| hunks.last_mut()).expect("a hunk");
        let (mark, text) = line.split_at(1);
        if mark != "+" {
            hunk.old.push(text);
            left.0 -= 1;
        }
        if mark != "-" {
            hunk.new.push(text);
            left.1 -= 1;
        }
    }
    files
}

/// `text` with `hunks` applied, each at the matching place nearest to where it is expected.
fn apply(name: &str, text: &str, hunks: &[Hunk<'_>]) -> String {
    let lines: Vec<&str> = text.split_inclusive('\n').collect();
    let (mut out, mut done, mut moved) = (String::with_capacity(text.len()), 0, 0isize);
    for hunk in hunks {
        let want = (hunk.line as isize - 1 + moved).max(0) as usize;
        let at = (done..=lines.len().saturating_sub(hunk.old.len()))
            .filter(|&at| lines[at..].starts_with(&hunk.old))
            .min_by_key(|at| at.abs_diff(want))
            .unwrap_or_else(|| {
                panic!(
                    "port.patch: {name} changed near line {} (see \"Fixing the patch\" in CLAUDE.md):\n{}",
                    hunk.line,
                    hunk.old.concat()
                )
            });
        moved = at as isize - (hunk.line as isize - 1);
        out.extend(lines[done..at].iter().copied());
        out.extend(hunk.new.iter().copied());
        done = at + hunk.old.len();
    }
    out.extend(lines[done..].iter().copied());
    out
}

/// Copies VYNE's sources to `to`, as the port needs them.
fn prepare(vyne: &Path, to: &Path) {
    let patch = fs::read_to_string("port/port.patch").expect("port/port.patch");
    let mut files = parse(&patch);
    let _ = fs::remove_dir_all(to);
    let mut folders: Vec<PathBuf> = SOURCES.iter().map(PathBuf::from).collect();
    while let Some(folder) = folders.pop() {
        let from = vyne.join(&folder);
        println!("cargo::rerun-if-changed={}", from.display());
        fs::create_dir_all(to.join(&folder)).expect("OUT_DIR is writable");
        for entry in fs::read_dir(&from).unwrap_or_else(|e| panic!("{}: {e}", from.display())) {
            let entry = entry.expect("a readable folder");
            let path = folder.join(entry.file_name());
            if entry.file_type().expect("a file type").is_dir() {
                folders.push(path);
                continue;
            }
            let bytes = fs::read(entry.path()).unwrap_or_else(|e| panic!("{}: {e}", path.display()));
            let Ok(text) = String::from_utf8(bytes) else { continue };
            let mut text = rewrite(&text);
            if let Some(at) = files.iter().position(|(name, _)| Path::new(name) == path) {
                let (name, hunks) = files.swap_remove(at);
                text = apply(name, &text, &hunks);
            }
            fs::write(to.join(&path), text).expect("OUT_DIR is writable");
        }
    }
    assert!(files.is_empty(), "port.patch: VYNE no longer has {}", files[0].0);
}

fn sources(dir: &Path) -> Vec<PathBuf> {
    let mut files: Vec<PathBuf> = fs::read_dir(dir)
        .unwrap_or_else(|e| panic!("{}: {e}", dir.display()))
        .map(|entry| entry.expect("a readable folder").path())
        .filter(|path| path.extension().is_some_and(|ext| ext == "cpp"))
        .collect();
    files.sort();
    files
}

/// The flags the port was tested with in the title, whatever the profile.
fn build(root: &Path, out: &Path, vyne: &Path) -> cc::Build {
    let mut b = cc::Build::new();
    b.cpp(true)
        .std("c++20")
        .opt_level(2)
        .debug(false)
        .cargo_metadata(false)
        .include("compat/include")
        .include("compat/vicehook/inc")
        .include(vyne.join("sdk/include"))
        .include(vyne.join("src"))
        .include("port")
        .include("crates/pengvin-mod/include")
        .define("PENGVIN_NATIVE", "1")
        .define("VYNE_PENGVIN", "1")
        .flag("-g1")
        .flag("-fno-omit-frame-pointer")
        .flag("-include")
        .flag("compat/include/glibc_floor.h")
        // A GNU unique symbol would pin the library and share statics with other mods.
        .flag("-fno-gnu-unique")
        // VYNE calls the title's Win64 functions through __fastcall pointers.
        .flag("-maccumulate-outgoing-args")
        .flag(format!("-ffile-prefix-map={}=.", root.display()))
        .flag(format!("-ffile-prefix-map={}=.", out.display()));
    b
}

fn main() {
    let folder = |var| PathBuf::from(std::env::var_os(var).unwrap_or_else(|| panic!("cargo sets {var}")));
    let (root, out) = (folder("CARGO_MANIFEST_DIR"), folder("OUT_DIR"));
    for path in ["build.rs", "compat", "port", "crates/pengvin-mod/include"] {
        println!("cargo::rerun-if-changed={path}");
    }
    for var in ["CXX", "CXXFLAGS"] {
        println!("cargo::rerun-if-env-changed={var}");
    }
    let vyne = out.join("vyne");
    prepare(root.ancestors().nth(2).expect("VYNE's repository around this folder"), &vyne);
    // The flags are GCC's, as in the runtime the port comes from.
    let compiler = build(&root, &out, &vyne).get_compiler();
    assert!(compiler.is_like_gnu(), "VYNE builds with GCC: set CXX to g++ ({} is not GCC)", compiler.path().display());
    // Written for another compiler: its warnings are not the port's.
    let upstream = build(&root, &out, &vyne)
        .warnings(false)
        .flag("-w")
        .flag("-fpermissive")
        .files(CORE.iter().map(|name| vyne.join(format!("src/core/{name}.cpp"))))
        .file(vyne.join("src/games/gta6/gta6_profile.cpp"))
        .files(sources(&vyne.join("samples/trainer")))
        .compile_intermediates();
    build(&root, &out, &vyne)
        .flag("-Wno-unused-parameter")
        .flag("-Wno-missing-field-initializers")
        .flag("-Wno-class-memaccess")
        .flag("-Wno-volatile")
        .flag("-Wno-unknown-pragmas")
        .files(sources(Path::new("compat")))
        .files(sources(Path::new("port")))
        .objects(upstream)
        .compile("vyne_cpp");
    let archive = out.join("libvyne_cpp.a");
    for arg in [
        "-Wl,--whole-archive".to_owned(),
        archive.display().to_string(),
        "-Wl,--no-whole-archive".to_owned(),
        "-lstdc++".to_owned(),
        // VYNE's float maths (sincosf, atan2f, fmodf, roundf) is libm's; nothing else on the
        // link line is guaranteed to bring libm in after the archive.
        "-lm".to_owned(),
        // Every symbol resolves inside the library or against libc, libm, libgcc_s and libstdc++.
        "-Wl,-z,defs".to_owned(),
    ] {
        println!("cargo::rustc-cdylib-link-arg={arg}");
    }
}
