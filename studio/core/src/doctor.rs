//! Set-up checks: finds Crimson Desert through Steam, names its build, and checks what an author needs
//! installed (CDAL, its data for this exact build, an ASI loader, BSX, optional tools). Read-only.

use crate::i18n::tr;
use std::path::{Path, PathBuf};
use std::process::Command;

use serde::Serialize;

use crate::catalog::Catalog;
use crate::pe;

pub const GAME_DIR: &str = "Crimson Desert";
pub const EXE: &str = "CrimsonDesert.exe";

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize)]
#[serde(rename_all = "lowercase")]
pub enum State {
    Ok,
    Warn,
    Fail,
    Info,
}

#[derive(Debug, Clone, Serialize)]
pub struct Check {
    pub id: String,
    pub title: String,
    pub state: State,
    pub detail: String,
    /// What to do about it, in one line; empty when nothing.
    pub fix: String,
}

#[derive(Debug, Clone, Serialize)]
pub struct Game {
    pub bin64: String,
    pub pe_timestamp: String,
    pub size_of_image: String,
    /// The CDAL build name for this executable, when the catalog or the CDAL data installed in the game
    /// knows it.
    pub build: Option<String>,
}

/// One .asi in bin64, and whether it already goes through CDAL.
#[derive(Debug, Clone, Serialize)]
pub struct InstalledMod {
    pub file: String,
    /// It imports cdal.dll.
    pub uses_cdal: bool,
}

#[derive(Debug, Clone, Serialize)]
pub struct Report {
    pub game: Option<Game>,
    pub checks: Vec<Check>,
    pub installed_asi: Vec<String>,
    pub installed_mods: Vec<InstalledMod>,
    /// The installed cdal.dll's version, "0.6.0".
    pub cdal_version: Option<String>,
    /// The chosen SDK's version, from its cdal.hpp.
    pub sdk_version: Option<String>,
    /// The CDAL release this Studio was built with.
    pub cdal_known: String,
}

/// "a.b.c" from a file version "a.b.c.d".
fn short_version(v: &str) -> String {
    let p: Vec<&str> = v.split('.').collect();
    if p.len() > 3 {
        p[..3].join(".")
    } else {
        v.to_string()
    }
}

/// CDAL_VERSION_STRING from an SDK's (or checkout's) include/cdal/cdal.hpp.
pub fn sdk_version(sdk: &Path) -> Option<String> {
    let t = std::fs::read_to_string(sdk.join("include").join("cdal").join("cdal.hpp")).ok()?;
    t.lines()
        .find_map(|l| l.trim().strip_prefix("#define CDAL_VERSION_STRING"))
        .map(|v| v.trim().trim_matches('"').to_string())
}

/// The ID catalog an SDK or repository checkout carries (docs/reference/ids.json), if any.
pub fn sdk_catalog(sdk: &Path) -> Option<PathBuf> {
    let p = crate::catalog::catalog_path(sdk);
    p.is_file().then_some(p)
}

fn check(id: &str, title: &str, state: State, detail: impl Into<String>, fix: impl Into<String>) -> Check {
    Check {
        id: id.into(),
        title: title.into(),
        state,
        detail: detail.into(),
        fix: fix.into(),
    }
}

/// The `"path"` values of a Steam libraryfolders.vdf.
pub fn library_paths(vdf: &str) -> Vec<PathBuf> {
    let mut out = Vec::new();
    for line in vdf.lines() {
        let t = line.trim();
        if let Some(rest) = t.strip_prefix("\"path\"") {
            let v = rest.trim().trim_matches('"').replace("\\\\", "\\");
            if !v.is_empty() {
                out.push(PathBuf::from(v));
            }
        }
    }
    out
}

fn steam_roots() -> Vec<PathBuf> {
    let mut roots = Vec::new();
    #[cfg(windows)]
    {
        use winreg::enums::{HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE};
        use winreg::RegKey;
        if let Ok(k) = RegKey::predef(HKEY_CURRENT_USER).open_subkey("Software\\Valve\\Steam") {
            if let Ok(p) = k.get_value::<String, _>("SteamPath") {
                roots.push(PathBuf::from(p.replace('/', "\\")));
            }
        }
        for key in ["SOFTWARE\\WOW6432Node\\Valve\\Steam", "SOFTWARE\\Valve\\Steam"] {
            if let Ok(k) = RegKey::predef(HKEY_LOCAL_MACHINE).open_subkey(key) {
                if let Ok(p) = k.get_value::<String, _>("InstallPath") {
                    roots.push(PathBuf::from(p));
                }
            }
        }
        roots.push(PathBuf::from("C:\\Program Files (x86)\\Steam"));
    }
    #[cfg(not(windows))]
    if let Some(h) = std::env::var_os("HOME") {
        let h = PathBuf::from(h);
        roots.push(h.join(".steam/steam"));
        roots.push(h.join(".local/share/Steam"));
    }
    roots
}

/// Every bin64 folder that holds CrimsonDesert.exe, found through Steam's libraries.
pub fn find_games() -> Vec<PathBuf> {
    let mut libs: Vec<PathBuf> = Vec::new();
    for root in steam_roots() {
        libs.push(root.clone());
        if let Ok(v) = std::fs::read_to_string(root.join("steamapps").join("libraryfolders.vdf")) {
            libs.extend(library_paths(&v));
        }
    }
    let mut out: Vec<PathBuf> = Vec::new();
    for l in libs {
        let bin = l.join("steamapps").join("common").join(GAME_DIR).join("bin64");
        if bin.join(EXE).is_file() && !out.iter().any(|o| same_path(o, &bin)) {
            out.push(bin);
        }
    }
    out
}

/// `p` is `root` or inside it, compared without letter case on Windows.
pub fn is_inside(p: &Path, root: &Path) -> bool {
    let norm = |x: &Path| {
        let x = std::fs::canonicalize(x).unwrap_or_else(|_| x.to_path_buf());
        let s = x.display().to_string().replace('/', "\\");
        let s = s.trim_end_matches('\\').to_string();
        if cfg!(windows) { s.to_lowercase() } else { s }
    };
    let (p, r) = (norm(p), norm(root));
    p == r || p.starts_with(&format!("{r}\\"))
}

/// The SDK's own files that show it was unzipped into bin64 (the players' zip has none of them).
pub fn sdk_files_in(bin64: &Path) -> bool {
    bin64.join("include").join("cdal").join("cdal.hpp").is_file() || bin64.join("lib").join("cdal.dll").is_file()
}

fn same_path(a: &Path, b: &Path) -> bool {
    match (a.canonicalize(), b.canonicalize()) {
        (Ok(x), Ok(y)) => x == y,
        _ => a == b,
    }
}

/// Accepts the game folder, its bin64 or the exe itself.
pub fn normalize_game_path(p: &Path) -> PathBuf {
    if p.is_file() {
        return p.parent().map(Path::to_path_buf).unwrap_or_default();
    }
    if p.join("bin64").join(EXE).is_file() {
        return p.join("bin64");
    }
    p.to_path_buf()
}

#[derive(Debug, Clone, Serialize)]
pub struct CdalData {
    pub file: String,
    pub build: String,
    pub pe_timestamp: u32,
    pub size_of_image: u32,
    /// Flags bit 0: a build's values (not the signatures-only file).
    pub has_values: bool,
    /// Flags bit 1: written by cdal.dll for a build it had no file for.
    pub runtime_generated: bool,
    /// Flags bit 3: BSX verified on this game build.
    pub bsx_checked: bool,
}

/// The header of a compiled .cdal file (docs/reference/FORMAT.md).
pub fn read_cdal_header(p: &Path) -> Option<CdalData> {
    use std::io::Read;
    let mut f = std::fs::File::open(p).ok()?;
    let mut h = [0u8; 64];
    f.read_exact(&mut h).ok()?;
    if &h[0..4] != b"CDAL" {
        return None;
    }
    let u32_at = |o: usize| u32::from_le_bytes([h[o], h[o + 1], h[o + 2], h[o + 3]]);
    let build = String::from_utf8_lossy(&h[40..64]).trim_end_matches('\0').to_string();
    let flags = u16::from_le_bytes([h[6], h[7]]);
    Some(CdalData {
        file: p.file_name()?.to_string_lossy().into_owned(),
        build,
        pe_timestamp: u32_at(8),
        size_of_image: u32_at(12),
        has_values: flags & 1 != 0,
        runtime_generated: flags & 2 != 0,
        bsx_checked: flags & 8 != 0,
    })
}

fn tool_version(cmd: impl AsRef<std::ffi::OsStr>, args: &[&str]) -> Option<String> {
    let mut c = Command::new(cmd);
    c.args(args);
    #[cfg(windows)]
    {
        use std::os::windows::process::CommandExt;
        c.creation_flags(0x0800_0000); // CREATE_NO_WINDOW: no console flash
    }
    // A tool that hangs (a store stub waiting for input, a slow network drive) must not hang the check.
    c.stdin(std::process::Stdio::null())
        .stdout(std::process::Stdio::piped())
        .stderr(std::process::Stdio::piped());
    let mut child = c.spawn().ok()?;
    let start = std::time::Instant::now();
    loop {
        match child.try_wait() {
            Ok(Some(_)) => break,
            Ok(None) if start.elapsed() < std::time::Duration::from_secs(5) => {
                std::thread::sleep(std::time::Duration::from_millis(20))
            }
            _ => {
                let _ = child.kill();
                let _ = child.wait();
                return None;
            }
        }
    }
    let out = child.wait_with_output().ok()?;
    if !out.status.success() {
        return None;
    }
    let s = String::from_utf8_lossy(&out.stdout).to_string() + &String::from_utf8_lossy(&out.stderr);
    s.lines().find(|l| !l.trim().is_empty()).map(|l| l.trim().to_string())
}

/// Runs every check. `game` overrides the Steam search; `sdk` is the author's CDAL SDK or repository folder.
pub fn run(cat: &Catalog, game: Option<&Path>, sdk: Option<&Path>, tools: bool) -> Report {
    let mut checks = Vec::new();
    let mut installed_asi = Vec::new();
    let mut installed_mods = Vec::new();
    let mut cdal_version: Option<String> = None;
    let cdal_known = crate::CDAL_KNOWN_VERSION;
    let found = if game.is_none() { find_games() } else { Vec::new() };
    let bin64 = match game {
        Some(p) => Some(normalize_game_path(p)),
        None => found.first().cloned(),
    };
    let mut game_info = None;
    match &bin64 {
        None => checks.push(check(
            "game",
            &tr("Crimson Desert", &[]),
            State::Fail,
            tr("Not found in any Steam library.", &[]),
            tr("Choose the game's bin64 folder (the one with CrimsonDesert.exe).", &[]),
        )),
        Some(bin) if !bin.join(EXE).is_file() => checks.push(check(
            "game",
            &tr("Crimson Desert", &[]),
            State::Fail,
            tr("{folder} has no {exe}.", &[("folder", bin.display().to_string()), ("exe", EXE.to_string())]),
            tr("Choose the game's bin64 folder (the one with CrimsonDesert.exe).", &[]),
        )),
        Some(bin) => match pe::fingerprint(&bin.join(EXE)) {
            Err(e) => checks.push(check(
                "game",
                &tr("Crimson Desert", &[]),
                State::Fail,
                e.to_string(),
                tr("Verify the game files in Steam.", &[]),
            )),
            Ok(fp) => {
                let mut known = cat.build_for(fp.pe_timestamp, fp.size_of_image).map(|b| b.build.clone());
                // The CDAL data in the game, which Update CDAL.cmd keeps current, knows builds that came out
                // after this Studio was made: name the game's build from it, and the newest one it has.
                let installed: Vec<CdalData> = std::fs::read_dir(bin.join("CDAL"))
                    .map(|rd| {
                        rd.filter_map(|e| e.ok())
                            .map(|e| e.path())
                            .filter(|p| p.extension().is_some_and(|x| x == "cdal"))
                            .filter_map(|p| read_cdal_header(&p))
                            .filter(|d| d.has_values && !d.runtime_generated)
                            .collect()
                    })
                    .unwrap_or_default();
                let from_data = known.is_none().then(|| {
                    installed
                        .iter()
                        .find(|d| d.pe_timestamp == fp.pe_timestamp && d.size_of_image == fp.size_of_image)
                        .map(|d| d.build.clone())
                });
                let from_data = from_data.flatten();
                let mut latest = cat.latest().map(|b| b.build.clone()).unwrap_or_default();
                let latest_stamp = cat.latest().map(|b| b.pe_timestamp).unwrap_or(0);
                if let Some(d) = installed.iter().filter(|d| d.pe_timestamp > latest_stamp).max_by_key(|d| d.pe_timestamp) {
                    latest = d.build.clone();
                }
                if let Some(b) = &from_data {
                    checks.push(check(
                        "game",
                        &tr("Crimson Desert", &[]),
                        State::Ok,
                        tr("Game build {b}, at {folder}. The CDAL data in the game knows it; Studio's own ID list is older (see Studio's ID list below).", &[("b", b.clone()), ("folder", bin.display().to_string())]),
                        "",
                    ));
                    known = from_data.clone();
                } else {
                checks.push(match &known {
                    Some(b) => check(
                        "game",
                        &tr("Crimson Desert", &[]),
                        State::Ok,
                        tr("Game build {b}{newest}, at {folder}.", &[
                            ("b", (b).to_string()),
                            (
                                "newest",
                                if *b == latest {
                                    tr(" (the newest build Studio and the CDAL data in the game know)", &[])
                                } else if !latest.is_empty() {
                                    tr(" (a newer one, {latest}, is out: if Steam has that update, let it finish and start Studio again)", &[("latest", latest.clone())])
                                } else {
                                    String::new()
                                },
                            ),
                            ("folder", (bin.display()).to_string()),
                        ]),
                        "",
                    ),
                    None => check(
                        "game",
                        &tr("Crimson Desert", &[]),
                        State::Warn,
                        tr(
                            "A game build this catalog doesn't know yet (PE timestamp {stamp}). Mods still start: CDAL finds most IDs by scanning.",
                            &[("stamp", format!("0x{:08X}", fp.pe_timestamp))],
                        ),
                        tr("Press Update from GitHub in Settings > ID catalog, or wait for CDAL's data for this build, then run CDAL\\Update CDAL.cmd.", &[]),
                    ),
                });
                }
                // More than one copy of the game: say which one Studio reads, so an author who plays another
                // doesn't chase a wrong build or a missing CDAL folder.
                if found.len() > 1 {
                    checks.push(check(
                        "games",
                        &tr("More than one game folder", &[]),
                        State::Warn,
                        tr("Steam has Crimson Desert in {n} folders: {folders}. Studio reads the first one. If you play from another, choose its bin64 folder.", &[
                            ("n", found.len().to_string()),
                            ("folders", found.iter().map(|f| f.display().to_string()).collect::<Vec<_>>().join("; ")),
                        ]),
                        tr("Choose the game's bin64 folder (the one with CrimsonDesert.exe).", &[]),
                    ));
                }
                // The SDK unzipped into the game: a second cdal.dll in lib, and its bsx folder mixed into BSX's.
                if sdk_files_in(bin) {
                    checks.push(check(
                        "sdk_in_game",
                        &tr("CDAL SDK files in the game", &[]),
                        State::Warn,
                        tr("bin64 holds files from the CDAL SDK (include, lib, docs, tools). The SDK is for building mods and doesn't go into the game: its lib\\cdal.dll is a second copy of cdal.dll, and its bsx folder mixes with the game's BSX folder.", &[]),
                        tr("Unzip CDAL-SDK-<version>.zip into a folder of its own outside the game, such as C:\\CDAL-SDK, and choose it here. Then remove the SDK's files from bin64: STUDIO.md, \"The SDK unzipped into the game\", lists them.", &[]),
                    ));
                }
                game_info = Some(Game {
                    bin64: bin.display().to_string(),
                    pe_timestamp: format!("0x{:08X}", fp.pe_timestamp),
                    size_of_image: format!("0x{:X}", fp.size_of_image),
                    build: known,
                });

                // cdal.dll
                let dll = bin.join("cdal.dll");
                checks.push(if dll.is_file() {
                    let v = pe::file_version(&dll).map(|v| short_version(&v));
                    cdal_version = v.clone();
                    match v.as_deref().and_then(|v| crate::version_cmp(v, cdal_known).map(|o| (v, o))) {
                        Some((v, std::cmp::Ordering::Less)) => check(
                            "cdal",
                            &tr("CDAL runtime (cdal.dll)", &[]),
                            State::Warn,
                            tr("Installed, version {v}, older than CDAL {cdal_known}, the release this Studio knows. Mods that need {cdal_known} switch features off or won't load.", &[("v", (v).to_string()), ("cdal_known", (cdal_known).to_string())]),
                            tr("Run Update CDAL.cmd in bin64\\CDAL and answer Y (the one from CDAL 0.7.1 on; older ones only update the data), or download the newest CDAL-<version>.zip from the CDAL releases and unzip it into bin64, replacing the old files.", &[]),
                        ),
                        Some((v, std::cmp::Ordering::Greater)) => check(
                            "cdal",
                            &tr("CDAL runtime (cdal.dll)", &[]),
                            State::Info,
                            tr("Installed, version {v}, newer than CDAL {cdal_known}, which this Studio was made with. Studio's ID list may be missing the newest IDs.", &[("v", (v).to_string()), ("cdal_known", (cdal_known).to_string())]),
                            tr("Choose the matching CDAL SDK on this page: Studio then uses the SDK's ID list.", &[]),
                        ),
                        Some((v, _)) => check("cdal", &tr("CDAL runtime (cdal.dll)", &[]), State::Ok, tr("Installed, version {v} (current).", &[("v", (v).to_string())]), ""),
                        None => check("cdal", &tr("CDAL runtime (cdal.dll)", &[]), State::Ok, tr("Installed (its version couldn't be read).", &[]), ""),
                    }
                } else {
                    check(
                        "cdal",
                        &tr("CDAL runtime (cdal.dll)", &[]),
                        State::Fail,
                        tr("Not installed. Mods that hook through CDAL can't load without it.", &[]),
                        tr("Unzip CDAL-<version>.zip from the CDAL releases into bin64.", &[]),
                    )
                });

                // CDAL data for this exact build.
                let dir = bin.join("CDAL");
                let data: Vec<CdalData> = std::fs::read_dir(&dir)
                    .map(|rd| {
                        rd.filter_map(|e| e.ok())
                            .map(|e| e.path())
                            .filter(|p| p.extension().is_some_and(|x| x == "cdal"))
                            .filter_map(|p| read_cdal_header(&p))
                            .collect()
                    })
                    .unwrap_or_default();
                let release = std::fs::read_to_string(dir.join("release.txt"))
                    .ok()
                    .map(|s| s.trim().to_string());
                let matching = data
                    .iter()
                    .find(|d| d.pe_timestamp == fp.pe_timestamp && d.size_of_image == fp.size_of_image);
                checks.push(match (dir.is_dir(), matching) {
                    (false, _) => check(
                        "data",
                        &tr("CDAL data", &[]),
                        State::Fail,
                        tr("No CDAL folder in bin64.", &[]),
                        tr("Unzip CDAL-<version>.zip from the CDAL releases into bin64.", &[]),
                    ),
                    (true, Some(d)) => check(
                        "data",
                        &tr("CDAL data", &[]),
                        State::Ok,
                        tr("{file} matches this game build{release}.", &[("file", (d.file).to_string()), ("release", (release.as_deref().map(|r| tr("; CDAL release {release}", &[("release", r.to_string())])).unwrap_or_default()).to_string())]),
                        "",
                    ),
                    (true, None) => check(
                        "data",
                        &tr("CDAL data", &[]),
                        State::Warn,
                        tr("No data file for this exact build ({count} file(s) for other builds). CDAL scans instead, which is slower and may miss IDs.", &[("count", (data.len()).to_string())]),
                        tr("Close the game and double-click CDAL\\Update CDAL.cmd.", &[]),
                    ),
                });

                // Studio's ID list against the CDAL data installed: data for a build the list doesn't know
                // means the list is older than the player's CDAL.
                let unknown: Vec<&str> = data
                    .iter()
                    .filter(|d| d.has_values && !d.runtime_generated)
                    .filter(|d| cat.build_for(d.pe_timestamp, d.size_of_image).is_none())
                    .map(|d| d.build.as_str())
                    .collect();
                checks.push(if unknown.is_empty() {
                    check(
                        "catalog",
                        &tr("Studio's ID list", &[]),
                        State::Ok,
                        tr("{count} IDs, up to game build {build}.", &[("count", (cat.ids.iter().filter(|i| !i.retired).count()).to_string()), ("build", cat.latest().map(|b| b.build.clone()).unwrap_or_else(|| tr("none", &[])))]),
                        "",
                    )
                } else {
                    check(
                        "catalog",
                        &tr("Studio's ID list", &[]),
                        State::Warn,
                        tr("Older than your CDAL: it doesn't know game build {builds}, which your CDAL data covers. Statuses and new IDs may be missing.", &[("builds", (unknown.join(", ")).to_string())]),
                        tr("Press Update from GitHub in Settings > ID catalog, or choose the newest CDAL SDK folder on this page (Studio then uses its ID list).", &[]),
                    )
                });

                // ASI loader and mods.
                let l = crate::loader::inspect(bin);
                let state = if l.ready() && !l.duplicate { State::Ok } else { State::Warn };
                checks.push(check("asi", &tr("ASI loader", &[]), state, l.detail, l.fix));
                if let Ok(rd) = std::fs::read_dir(bin) {
                    let mut v: Vec<String> = rd
                        .filter_map(|e| e.ok())
                        .map(|e| e.file_name().to_string_lossy().into_owned())
                        .filter(|n| n.to_lowercase().ends_with(".asi"))
                        .collect();
                    v.sort();
                    installed_mods = v
                        .iter()
                        .map(|f| InstalledMod {
                            file: f.clone(),
                            uses_cdal: std::fs::read(bin.join(f))
                                .ok()
                                .and_then(|b| pe::imports_bytes(&b).ok())
                                .is_some_and(|i| i.iter().any(|d| d.eq_ignore_ascii_case("cdal.dll"))),
                        })
                        .collect();
                    installed_asi = v;
                }

                // BSX (optional).
                let bsx = bin.join("BSX.asi");
                checks.push(if bsx.is_file() {
                    let plugins = std::fs::read_dir(bin.join("BSX").join("plugins"))
                        .map(|rd| {
                            rd.filter_map(|e| e.ok())
                                .filter(|e| e.path().extension().is_some_and(|x| x.eq_ignore_ascii_case("dll")))
                                .count()
                        })
                        .unwrap_or(0);
                    let unchecked_ok = crate::bsx_config::read(&bin)
                        .settings
                        .iter()
                        .any(|s| s.key == "BSX.UncheckedBuild" && s.value == "1");
                    let unverified = matching.is_some_and(|d| !d.bsx_checked) && !unchecked_ok;
                    if plugins == 0 {
                        check(
                            "bsx",
                            &tr("BSX plugin loader", &[]),
                            State::Warn,
                            tr("Installed, 0 plugin(s) in BSX/plugins.", &[]),
                            tr("Unzip CDAL-BSX-<version>.zip or place plugins in BSX\\plugins.", &[]),
                        )
                    } else if unverified {
                        check(
                            "bsx",
                            &tr("BSX plugin loader", &[]),
                            State::Warn,
                            tr("Installed ({plugins} plugin(s)), but this CDAL data build is not BSX-checked yet.", &[("plugins", (plugins).to_string())]),
                            tr("Update CDAL data or enable UncheckedBuild=1 in Set up -> BSX settings for testing.", &[]),
                        )
                    } else {
                        check(
                            "bsx",
                            &tr("BSX plugin loader", &[]),
                            State::Ok,
                            tr("Installed, {plugins} plugin(s) in BSX/plugins.", &[("plugins", (plugins).to_string())]),
                            "",
                        )
                    }
                } else {
                    check(
                        "bsx",
                        &tr("BSX plugin loader", &[]),
                        State::Info,
                        tr("Not installed. Only needed for BSX plugins and BSX Lua scripts.", &[]),
                        tr("To write a BSX plugin or Lua script, unzip CDAL-BSX-<version>.zip into bin64.", &[]),
                    )
                });

                let log = dir.join("hooks.log");
                checks.push(if log.is_file() {
                    check(
                        "hookslog",
                        &tr("CDAL/hooks.log", &[]),
                        State::Ok,
                        tr("Present: the Live log can follow it while you play.", &[]),
                        "",
                    )
                } else {
                    check(
                        "hookslog",
                        &tr("CDAL/hooks.log", &[]),
                        State::Info,
                        tr("Not written yet. CDAL writes it the first time a mod hooks through CDAL.", &[]),
                        "",
                    )
                });
            }
        },
    }

    let mut sdk_ver = None;
    if let Some(sdk) = sdk {
        let hdr = sdk.join("include").join("cdal").join("cdal.hpp");
        let lib = sdk.join("lib").join("cdal.lib");
        sdk_ver = sdk_version(sdk);
        let v = sdk_ver.clone().unwrap_or_else(|| "unknown".into());
        let older_than_known =
            sdk_ver.as_deref().and_then(|s| crate::version_cmp(s, cdal_known)) == Some(std::cmp::Ordering::Less);
        let newer_than_dll = match (sdk_ver.as_deref(), cdal_version.as_deref()) {
            (Some(s), Some(d)) => crate::version_cmp(s, d) == Some(std::cmp::Ordering::Greater),
            _ => false,
        };
        let in_game = bin64.as_deref().and_then(Path::parent).is_some_and(|root| is_inside(sdk, root));
        checks.push(match (hdr.is_file(), lib.is_file()) {
            (true, _) if in_game => check(
                "sdk",
                &tr("CDAL SDK", &[]),
                State::Warn,
                tr("Version {v} at {folder}, inside the game folder. The SDK is for building mods and doesn't go into the game.", &[("v", (v).to_string()), ("folder", (sdk.display()).to_string())]),
                tr("Unzip CDAL-SDK-<version>.zip into a folder of its own outside the game, such as C:\\CDAL-SDK, and choose that folder.", &[]),
            ),
            (true, true) if older_than_known => check(
                "sdk",
                &tr("CDAL SDK", &[]),
                State::Warn,
                tr("Version {v} at {folder}, older than CDAL {cdal_known}. Newer IDs and functions are missing from its headers.", &[("v", (v).to_string()), ("folder", (sdk.display()).to_string()), ("cdal_known", (cdal_known).to_string())]),
                tr("Download the newest CDAL-SDK-<version>.zip, unzip it and choose that folder.", &[]),
            ),
            (true, true) if newer_than_dll => check(
                "sdk",
                &tr("CDAL SDK", &[]),
                State::Warn,
                tr("Version {v} at {folder}, newer than the cdal.dll in your game ({dll}). A mod built with it may need features your game's CDAL doesn't have yet.", &[("v", (v).to_string()), ("folder", (sdk.display()).to_string()), ("dll", (cdal_version.as_deref().unwrap_or("?")).to_string())]),
                tr("Unzip the matching CDAL-<version>.zip into bin64 so you test with the same CDAL you build against.", &[]),
            ),
            (true, true) => check(
                "sdk",
                &tr("CDAL SDK", &[]),
                State::Ok,
                tr("Version {v}: headers and cdal.lib at {folder}.", &[("v", (v).to_string()), ("folder", (sdk.display()).to_string())]),
                "",
            ),
            (true, false) => check(
                "sdk",
                &tr("CDAL SDK", &[]),
                State::Warn,
                tr("Headers at {folder}, but no lib/cdal.lib (a repository checkout, not the SDK zip).", &[("folder", (sdk.display()).to_string())]),
                tr("Hooks need cdal.lib: use CDAL-SDK-<version>.zip, or build cdal with CMake.", &[]),
            ),
            _ => check(
                "sdk",
                &tr("CDAL SDK", &[]),
                State::Fail,
                tr("{folder} has no include/cdal/cdal.hpp.", &[("folder", (sdk.display()).to_string())]),
                tr("Unzip CDAL-SDK-<version>.zip and choose that folder.", &[]),
            ),
        });
    } else {
        checks.push(check(
            "sdk",
            &tr("CDAL SDK", &[]),
            State::Info,
            tr("Not chosen. New projects and the build checks need its folder.", &[]),
            tr("Unzip CDAL-SDK-<version>.zip from the CDAL releases, then choose its folder.", &[]),
        ));
    }

    if tools {
        let py = tool_version("python", &["--version"]).or_else(|| tool_version("py", &["-3", "--version"]));
        checks.push(match py {
            Some(v) => check("python", &tr("Python (optional)", &[]), State::Ok, v, ""),
            None => check(
                "python",
                &tr("Python (optional)", &[]),
                State::Info,
                tr("Not found. Studio doesn't need it; the ID request and site pack tools still do.", &[]),
                tr("Install Python 3.10+ from python.org with \"Add python.exe to PATH\" ticked, when you need those tools.", &[]),
            ),
        });
        // The same search as the ID list update, so a CLI installed while Studio was open still counts.
        let gh = crate::ids_update::find_gh().and_then(|gh| tool_version(gh, &["--version"]));
        checks.push(match gh {
            Some(v) => check("gh", &tr("GitHub CLI (optional)", &[]), State::Ok, v, ""),
            None => check(
                "gh",
                &tr("GitHub CLI (optional)", &[]),
                State::Info,
                tr("Not found. Without it, ID requests open in the browser instead of being filed for you.", &[]),
                tr("Install it from cli.github.com and run gh auth login.", &[]),
            ),
        });
    }
    Report {
        game: game_info,
        checks,
        installed_asi,
        installed_mods,
        cdal_version,
        sdk_version: sdk_ver,
        cdal_known: cdal_known.to_string(),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parses_libraryfolders() {
        let vdf = r#""libraryfolders"
{
	"0"
	{
		"path"		"C:\\Program Files (x86)\\Steam"
	}
	"1"
	{
		"path"		"D:\\SteamLibrary"
		"label"		""
	}
}"#;
        let v = library_paths(vdf);
        assert_eq!(
            v,
            vec![
                PathBuf::from("C:\\Program Files (x86)\\Steam"),
                PathBuf::from("D:\\SteamLibrary")
            ]
        );
    }

    #[test]
    fn doctor_on_a_fake_install() {
        let cat = Catalog::embedded().unwrap();
        let b = cat.latest().unwrap();
        let dir = std::env::temp_dir().join(format!("studio-doc-{}", std::process::id()));
        std::fs::create_dir_all(dir.join("CDAL")).unwrap();
        let mut exe = vec![0u8; 512];
        exe[0..2].copy_from_slice(b"MZ");
        exe[0x3C..0x40].copy_from_slice(&0x80u32.to_le_bytes());
        exe[0x80..0x84].copy_from_slice(b"PE\0\0");
        exe[0x88..0x8C].copy_from_slice(&b.pe_timestamp.to_le_bytes());
        exe[0x80 + 80..0x80 + 84].copy_from_slice(&b.size_of_image.to_le_bytes());
        std::fs::write(dir.join(EXE), &exe).unwrap();
        let mut h = vec![0u8; 64];
        h[0..4].copy_from_slice(b"CDAL");
        h[6] = 1; // has_values
        h[8..12].copy_from_slice(&b.pe_timestamp.to_le_bytes());
        h[12..16].copy_from_slice(&b.size_of_image.to_le_bytes());
        h[40..40 + b.build.len()].copy_from_slice(b.build.as_bytes());
        std::fs::write(dir.join("CDAL").join(format!("cdal-{}.cdal", b.build)), &h).unwrap();
        std::fs::write(dir.join("winmm.dll"), crate::loader::tests::dll("Ultimate-ASI-Loader", true)).unwrap();
        std::fs::write(dir.join("MyMod.asi"), b"x").unwrap();
        let r = run(&cat, Some(&dir), None, false);
        let state = |id: &str| r.checks.iter().find(|c| c.id == id).unwrap().state;
        assert_eq!(r.game.as_ref().unwrap().build.as_deref(), Some(b.build.as_str()));
        assert_eq!(state("game"), State::Ok);
        assert_eq!(state("data"), State::Ok);
        assert_eq!(state("cdal"), State::Fail);
        assert_eq!(state("asi"), State::Ok);
        assert_eq!(r.installed_asi, vec!["MyMod.asi"]);
        assert!(!r.installed_mods[0].uses_cdal);
        assert_eq!(state("catalog"), State::Ok);
        // CDAL data for a build the catalog doesn't know: the list is out of date.
        h[8..12].copy_from_slice(&0x1234_5678u32.to_le_bytes());
        h[40..64].fill(0);
        h[40..49].copy_from_slice(b"1.0.0.999");
        std::fs::write(dir.join("CDAL").join("cdal-1.0.0.999.cdal"), &h).unwrap();
        // An SDK that is older than what Studio knows.
        let sdk = dir.join("sdk");
        std::fs::create_dir_all(sdk.join("include/cdal")).unwrap();
        std::fs::create_dir_all(sdk.join("lib")).unwrap();
        std::fs::write(sdk.join("include/cdal/cdal.hpp"), "#define CDAL_VERSION_STRING \"0.1.0\"\n").unwrap();
        std::fs::write(sdk.join("lib/cdal.lib"), b"x").unwrap();
        let r = run(&cat, Some(&dir), Some(&sdk), false);
        let state = |id: &str| r.checks.iter().find(|c| c.id == id).unwrap().state;
        assert_eq!(state("catalog"), State::Warn);
        assert_eq!(state("sdk"), State::Warn);
        assert_eq!(r.sdk_version.as_deref(), Some("0.1.0"));
        std::fs::remove_dir_all(dir).ok();
    }

    #[test]
    fn a_build_only_the_installed_cdal_data_knows_is_named() {
        let cat = Catalog::embedded().unwrap();
        let dir = std::env::temp_dir().join(format!("studio-doc-data-{}", std::process::id()));
        std::fs::create_dir_all(dir.join("CDAL")).unwrap();
        let (stamp, size) = (0x7FFF_FF00u32, 0x1234_0000u32);
        let mut exe = vec![0u8; 512];
        exe[0..2].copy_from_slice(b"MZ");
        exe[0x3C..0x40].copy_from_slice(&0x80u32.to_le_bytes());
        exe[0x80..0x84].copy_from_slice(b"PE\0\0");
        exe[0x88..0x8C].copy_from_slice(&stamp.to_le_bytes());
        exe[0x80 + 80..0x80 + 84].copy_from_slice(&size.to_le_bytes());
        std::fs::write(dir.join(EXE), &exe).unwrap();
        let r = run(&cat, Some(&dir), None, false);
        assert_eq!(r.game.as_ref().unwrap().build, None);
        let mut h = vec![0u8; 64];
        h[0..4].copy_from_slice(b"CDAL");
        h[6] = 1;
        h[8..12].copy_from_slice(&stamp.to_le_bytes());
        h[12..16].copy_from_slice(&size.to_le_bytes());
        h[40..50].copy_from_slice(b"1.0.0.9999");
        std::fs::write(dir.join("CDAL").join("cdal-1.0.0.9999.cdal"), &h).unwrap();
        let r = run(&cat, Some(&dir), None, false);
        assert_eq!(r.game.as_ref().unwrap().build.as_deref(), Some("1.0.0.9999"));
        assert_eq!(r.checks.iter().find(|c| c.id == "game").unwrap().state, State::Ok);
        assert_eq!(r.checks.iter().find(|c| c.id == "catalog").unwrap().state, State::Warn);
        std::fs::remove_dir_all(dir).ok();
    }

    #[test]
    fn sdk_inside_the_game_folder_is_named() {
        let cat = Catalog::embedded().unwrap();
        let root = std::env::temp_dir().join(format!("studio-doc-in-{}", std::process::id()));
        let bin = root.join("Crimson Desert").join("bin64");
        std::fs::create_dir_all(&bin).unwrap();
        std::fs::write(bin.join(EXE), b"MZ").unwrap();
        assert!(is_inside(&bin, &root.join("Crimson Desert")));
        assert!(!is_inside(&root.join("Crimson Desert2"), &root.join("Crimson Desert")));
        assert!(!sdk_files_in(&bin));
        // The SDK zip unzipped straight into bin64, and chosen as the SDK there.
        std::fs::create_dir_all(bin.join("include/cdal")).unwrap();
        std::fs::create_dir_all(bin.join("lib")).unwrap();
        std::fs::write(bin.join("include/cdal/cdal.hpp"), format!("#define CDAL_VERSION_STRING \"{}\"\n", crate::CDAL_KNOWN_VERSION)).unwrap();
        std::fs::write(bin.join("lib/cdal.lib"), b"x").unwrap();
        std::fs::write(bin.join("lib/cdal.dll"), b"x").unwrap();
        assert!(sdk_files_in(&bin));
        let r = run(&cat, Some(&bin), Some(&bin), false);
        let sdk = r.checks.iter().find(|c| c.id == "sdk").unwrap();
        assert_eq!(sdk.state, State::Warn);
        assert!(sdk.detail.contains("inside the game folder"), "{}", sdk.detail);
        // The same SDK outside the game is fine.
        let outside = root.join("CDAL-SDK");
        std::fs::create_dir_all(outside.join("include/cdal")).unwrap();
        std::fs::create_dir_all(outside.join("lib")).unwrap();
        std::fs::copy(bin.join("include/cdal/cdal.hpp"), outside.join("include/cdal/cdal.hpp")).unwrap();
        std::fs::write(outside.join("lib/cdal.lib"), b"x").unwrap();
        let r = run(&cat, Some(&bin), Some(&outside), false);
        assert!(!r.checks.iter().find(|c| c.id == "sdk").unwrap().detail.contains("inside the game folder"));
        std::fs::remove_dir_all(root).ok();
    }

    #[test]
    fn bsx_check_warns_on_missing_plugins_or_unchecked_build() {
        let cat = Catalog::embedded().unwrap();
        let root = std::env::temp_dir().join(format!("studio-doc-bsx-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&root);
        let bin = root.join("bin64");
        std::fs::create_dir_all(bin.join("CDAL")).unwrap();
        std::fs::create_dir_all(bin.join("BSX").join("plugins")).unwrap();
        let (stamp, size) = (0x7FFF_EE00u32, 0x1111_0000u32);
        let mut exe = vec![0u8; 512];
        exe[0..2].copy_from_slice(b"MZ");
        exe[0x3C..0x40].copy_from_slice(&0x80u32.to_le_bytes());
        exe[0x80..0x84].copy_from_slice(b"PE\0\0");
        exe[0x88..0x8C].copy_from_slice(&stamp.to_le_bytes());
        exe[0x80 + 80..0x80 + 84].copy_from_slice(&size.to_le_bytes());
        std::fs::write(bin.join(EXE), &exe).unwrap();
        std::fs::write(bin.join("BSX.asi"), b"bsx").unwrap();

        let mut h = vec![0u8; 64];
        h[0..4].copy_from_slice(b"CDAL");
        h[6] = 1; // has_values only, bsx_checked bit 3 is 0
        h[8..12].copy_from_slice(&stamp.to_le_bytes());
        h[12..16].copy_from_slice(&size.to_le_bytes());
        h[40..49].copy_from_slice(b"1.0.0.999");
        std::fs::write(bin.join("CDAL").join("cdal-1.0.0.999.cdal"), &h).unwrap();

        // 0 plugins -> Warn
        let r0 = run(&cat, Some(&bin), None, false);
        assert_eq!(r0.checks.iter().find(|c| c.id == "bsx").unwrap().state, State::Warn);

        // Add plugin, unchecked build -> Warn
        std::fs::write(bin.join("BSX").join("plugins").join("BSX.Lua.dll"), b"dll").unwrap();
        let r1 = run(&cat, Some(&bin), None, false);
        assert_eq!(r1.checks.iter().find(|c| c.id == "bsx").unwrap().state, State::Warn);

        // Set UncheckedBuild=1 -> Ok
        crate::bsx_config::set(&bin, &[("BSX.UncheckedBuild".into(), "1".into())]).unwrap();
        let r2 = run(&cat, Some(&bin), None, false);
        assert_eq!(r2.checks.iter().find(|c| c.id == "bsx").unwrap().state, State::Ok);

        // Checked flag bit 3 without UncheckedBuild -> Ok
        crate::bsx_config::set(&bin, &[("BSX.UncheckedBuild".into(), "0".into())]).unwrap();
        h[6] = 1 | 8;
        std::fs::write(bin.join("CDAL").join("cdal-1.0.0.999.cdal"), &h).unwrap();
        let r3 = run(&cat, Some(&bin), None, false);
        assert_eq!(r3.checks.iter().find(|c| c.id == "bsx").unwrap().state, State::Ok);

        let _ = std::fs::remove_dir_all(root);
    }
}
