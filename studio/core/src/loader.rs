//! The ASI loader: which one the game has, whether it really loads mods from bin64, and installing
//! Ultimate ASI Loader when there is none.
//!
//! A file name says little: other mods ship a winmm.dll or version.dll too. So this goes by the file's own
//! version info, and reads the loader's settings the way the loader does (`source/loader/core/loader.cpp`).

use std::path::{Path, PathBuf};

use serde::Serialize;

use crate::bsx_config::read_ini_value;
use crate::i18n::tr;
use crate::{ids_update, pe, scripter, text};

/// The names the game loads a DLL under from bin64, so a loader with this name runs.
const LOADED: &[&str] = &[
    "winmm.dll",
    "version.dll",
    "wininet.dll",
    "winhttp.dll",
    "dxgi.dll",
    "d3d11.dll",
    "d3d12.dll",
    "xinput1_4.dll",
];
/// Names the loader has in other games. Crimson Desert loads none of these.
const NOT_LOADED: &[&str] = &["dinput8.dll", "dsound.dll", "xinput1_3.dll"];
/// Where Ultimate ASI Loader looks for its settings after `<its own name>.ini`. The last one wins.
const GLOBAL_INIS: &[&str] = &["global.ini", "scripts/global.ini", "plugins/global.ini", "update/global.ini"];

const RELEASE: &str = "https://api.github.com/repos/ThirteenAG/Ultimate-ASI-Loader/releases/latest";
/// The loader for 64-bit games, the smaller file (without debug symbols) first.
const ASSETS: &[&str] = &["Ultimate-ASI-Loader-NoPDB_x64.zip", "Ultimate-ASI-Loader_x64.zip"];

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize)]
#[serde(rename_all = "kebab-case")]
pub enum State {
    /// It loads .asi files from bin64.
    Working,
    /// There, but one of its settings keeps it from loading .asi files from bin64 (`setting`).
    SwitchedOff,
    /// OptiScaler loads .asi files, from its own plugins folder.
    OptiScaler,
    /// No Ultimate ASI Loader the game loads.
    Missing,
}

#[derive(Debug, Clone, PartialEq, Eq, Serialize)]
pub struct Setting {
    /// The file, relative to bin64.
    pub file: String,
    pub key: String,
    pub value: String,
}

#[derive(Debug, Clone, Serialize)]
pub struct Loader {
    pub state: State,
    /// Ultimate ASI Loader files the game loads, and their version.
    pub files: Vec<String>,
    pub version: Option<String>,
    /// Ultimate ASI Loader files under a name the game doesn't load.
    pub unused: Vec<String>,
    pub duplicate: bool,
    /// The setting that switches it off.
    pub setting: Option<Setting>,
    /// `install` would work: there is no loader, and winmm.dll is free.
    pub can_install: bool,
    /// What was found and what to do about it, in the user's language.
    pub detail: String,
    pub fix: String,
}

impl Loader {
    pub fn ready(&self) -> bool {
        self.state == State::Working
    }
}

/// What a DLL calls itself, "" when it has no version info.
fn product(b: &[u8]) -> String {
    ["ProductName", "FileDescription"]
        .iter()
        .filter_map(|k| pe::version_string_bytes(b, k))
        .collect::<Vec<_>>()
        .join(" / ")
}

fn is_ual(b: &[u8]) -> bool {
    pe::is_64bit(b) && product(b).replace('-', " ").to_lowercase().contains("ultimate asi loader")
}

/// A number from an ini as Windows reads it: its leading digits, 0 for any other text.
fn ini_number(v: &str) -> i64 {
    let v = v.trim();
    let (sign, digits) = v.strip_prefix('-').map_or((1, v), |d| (-1, d));
    let end = digits.find(|c: char| !c.is_ascii_digit()).unwrap_or(digits.len());
    sign * digits[..end].parse::<i64>().unwrap_or(0)
}

/// Reads an INI file, handling UTF-16LE/BE with BOM (which Windows `GetPrivateProfileIntW` reads) as well
/// as UTF-8 or ANSI/legacy encodings.
fn read_ini_file(p: &Path) -> Option<String> {
    scripter::read_text_utf8_or_utf16(p).ok().or_else(|| text::read_lossy(p).ok())
}

/// The value the loader `stem`.dll ends up with for a `[GlobalSets]` key, and the file it comes from.
fn setting(bin64: &Path, stem: &str, key: &str) -> Option<Setting> {
    std::iter::once(format!("{stem}.ini"))
        .chain(GLOBAL_INIS.iter().map(|f| f.to_string()))
        .filter_map(|file| {
            let value = read_ini_value(&read_ini_file(&bin64.join(&file))?, "GlobalSets", key)?;
            Some(Setting { file: file.replace('/', "\\"), key: key.into(), value })
        })
        .next_back()
}

/// The setting that keeps the loader `stem`.dll from loading the .asi files in bin64.
fn switched_off(bin64: &Path, stem: &str) -> Option<Setting> {
    setting(bin64, stem, "LoadPlugins")
        .filter(|s| ini_number(&s.value) == 0)
        .or_else(|| setting(bin64, stem, "LoadFromScriptsOnly").filter(|s| ini_number(&s.value) != 0))
}

/// The folder OptiScaler loads .asi files from, when it is installed and told to.
fn optiscaler_folder(bin64: &Path, products: &[String]) -> Option<PathBuf> {
    if !products.iter().any(|p| p.to_lowercase().contains("optiscaler")) && !bin64.join("OptiScaler.asi").is_file() {
        return None;
    }
    let ini = read_ini_file(&bin64.join("OptiScaler.ini"))
        .or_else(|| read_ini_file(&bin64.join("OptiScaler").join("OptiScaler.ini")))?;
    if !read_ini_value(&ini, "Plugins", "LoadAsiPlugins")?.eq_ignore_ascii_case("true") {
        return None;
    }
    let path = read_ini_value(&ini, "Plugins", "Path").filter(|p| !p.is_empty() && !p.eq_ignore_ascii_case("auto"));
    Some(bin64.join(path.unwrap_or_else(|| "plugins".into())))
}

/// Looks at bin64. Changes nothing.
pub fn inspect(bin64: &Path) -> Loader {
    let (mut files, mut unused, mut products) = (Vec::new(), Vec::new(), Vec::new());
    let (mut version, mut winmm) = (None, None);
    for name in LOADED.iter().chain(NOT_LOADED) {
        let p = bin64.join(name);
        let Ok(b) = std::fs::read(&p) else {
            if p.exists() {
                winmm = winmm.or((*name == "winmm.dll").then(String::new)); // there, but unreadable: not free
            }
            continue;
        };
        if !is_ual(&b) {
            let who = product(&b);
            if *name == "winmm.dll" {
                winmm = Some(who.clone());
            }
            products.push(who);
        } else if NOT_LOADED.contains(name) {
            unused.push(name.to_string());
        } else {
            version = version.or_else(|| pe::file_version_bytes(&b));
            files.push(name.to_string());
        }
    }
    let off: Vec<Option<Setting>> = files.iter().map(|f| switched_off(bin64, f.trim_end_matches(".dll"))).collect();
    let opti = optiscaler_folder(bin64, &products);
    let same = |a: &Path, b: &Path| matches!((a.canonicalize(), b.canonicalize()), (Ok(a), Ok(b)) if a == b);
    let opti_bin64 = opti.as_deref().is_some_and(|d| same(d, bin64));
    let active_ual = off.iter().filter(|o| o.is_none()).count();

    // One loader that works is enough, whatever another one's settings say.
    let setting = if active_ual > 0 { None } else { off.iter().flatten().next().cloned() };
    let state = match (&setting, &opti) {
        (None, _) if !files.is_empty() => State::Working,
        (_, Some(_)) if opti_bin64 => State::Working,
        (Some(_), _) => State::SwitchedOff,
        (None, Some(_)) => State::OptiScaler,
        (None, None) => State::Missing,
    };
    let ual_duplicate = active_ual > 1;
    let opti_duplicate = active_ual > 0 && opti_bin64;
    let duplicate = ual_duplicate || opti_duplicate;
    let can_install = state == State::Missing && winmm.is_none();

    let list = files.join(", ");
    let install = || tr("Install Ultimate ASI Loader into bin64 (as winmm.dll for most Crimson Desert mods).", &[]);
    let (detail, fix) = match (state, &setting, &winmm) {
        _ if ual_duplicate => (
            tr("Ultimate ASI Loader is installed more than once ({files}), so a mod can be loaded twice.", &[("files", list)]),
            tr("Keep one of them, winmm.dll if you have it, and remove the others from bin64.", &[]),
        ),
        _ if opti_duplicate => (
            tr("Both Ultimate ASI Loader ({files}) and OptiScaler load .asi mods from bin64, so a mod can be loaded twice.", &[("files", list.clone())]),
            tr("Set LoadAsiPlugins=false in OptiScaler.ini, or remove {files} from bin64.", &[("files", list)]),
        ),
        (State::Working, ..) if files.is_empty() => (tr("OptiScaler loads the .asi mods in bin64.", &[]), String::new()),
        (State::Working, ..) => (tr("Found {loaders}.", &[("loaders", format!("{list} (Ultimate ASI Loader)"))]), String::new()),
        (State::SwitchedOff, Some(s), _) => {
            let args = [("files", list), ("ini", s.file.clone()), ("setting", format!("{}={}", s.key, s.value))];
            let want = if s.key == "LoadPlugins" { "LoadPlugins=1" } else { "LoadFromScriptsOnly=0" };
            (
                tr("Found {files}, but {setting} in {ini} keeps it from loading the mods in bin64.", &args),
                tr("Set {setting} in bin64\\{ini}.", &[("setting", want.into()), ("ini", s.file.clone())]),
            )
        }
        (State::OptiScaler, ..) => (
            tr("OptiScaler loads .asi mods from {folder} only, not the ones in bin64.", &[("folder", opti.unwrap_or_default().display().to_string())]),
            tr("Set LoadAsiPlugins=false in OptiScaler.ini, then install Ultimate ASI Loader into bin64.", &[]),
        ),
        (_, _, Some(who)) => {
            let who = if who.is_empty() { tr("no name in the file", &[]) } else { who.clone() };
            (
                tr("The winmm.dll in bin64 isn't Ultimate ASI Loader ({name}), so .asi mods won't load.", &[("name", who)]),
                tr("Install Ultimate ASI Loader as version.dll, next to that winmm.dll.", &[]),
            )
        }
        _ if !unused.is_empty() => (
            tr("Ultimate ASI Loader is in bin64 only as {files}, which the game doesn't load, so .asi mods won't load.", &[("files", unused.join(", "))]),
            install(),
        ),
        _ => (tr("No Ultimate ASI Loader found in bin64, so .asi mods won't load.", &[]), install()),
    };
    Loader { state, files, version, unused, duplicate, setting, can_install, detail, fix }
}

/// (download address, SHA-256) of the loader in a GitHub release.
fn pick(release: &[u8]) -> Option<(String, String)> {
    let v: serde_json::Value = serde_json::from_slice(release).ok()?;
    let assets = v.get("assets")?.as_array()?;
    ASSETS.iter().find_map(|name| {
        let a = assets.iter().find(|a| a["name"] == *name)?;
        let url = a["url"].as_str().filter(|u| u.starts_with("https://api.github.com/repos/ThirteenAG/"))?;
        let sha = a["digest"].as_str()?.strip_prefix("sha256:")?;
        (sha.len() == 64 && sha.chars().all(|c| c.is_ascii_hexdigit())).then(|| (url.to_string(), sha.to_ascii_lowercase()))
    })
}

/// The loader's DLL from its zip, after checking the zip's SHA-256 and that the DLL is what it should be.
fn unpack(zip: &[u8], sha256: &str) -> Result<Vec<u8>, String> {
    if ids_update::sha256_hex(zip) != sha256 {
        return Err(tr("The download doesn't match its SHA-256 on GitHub, so Studio didn't use it. Try again later.", &[]));
    }
    // Only inflate .dll entries so the fallback zip's large .pdb doesn't trip the unpack size cap.
    let entries = scripter::read_zip_entries_matching(zip, |parts| {
        parts.last().is_some_and(|n| n.to_ascii_lowercase().ends_with(".dll"))
    })
    .map_err(|e| {
        tr(
            "Couldn't unpack the Ultimate ASI Loader download ({error}).",
            &[("error", e.to_string())],
        )
    })?;
    entries
        .into_iter()
        .map(|(_, data)| data)
        .find(|data| is_ual(data))
        .ok_or_else(|| tr("The download isn't Ultimate ASI Loader for 64-bit games, so Studio didn't use it.", &[]))
}

/// Puts `dll` into bin64 as winmm.dll. Never replaces a file: a winmm.dll that is there by now stays.
fn place(bin64: &Path, dll: &[u8]) -> Result<(), String> {
    use std::io::Write;
    let to = bin64.join("winmm.dll");
    let failed = |e: std::io::Error| tr("Couldn't write {file}: {error}", &[("file", to.display().to_string()), ("error", e.to_string())]);
    let mut f = std::fs::OpenOptions::new().write(true).create_new(true).open(&to).map_err(failed)?;
    if let Err(e) = f.write_all(dll).and_then(|_| f.sync_all()) {
        drop(f);
        let _ = std::fs::remove_file(&to); // half a DLL would keep the game from starting
        return Err(failed(e));
    }
    Ok(())
}

/// Downloads the newest official Ultimate ASI Loader and installs it as winmm.dll, when bin64 has no loader
/// and no other winmm.dll. Returns what bin64 has then.
pub fn install(bin64: &Path) -> Result<Loader, String> {
    let now = inspect(bin64);
    if now.ready() {
        return Ok(now);
    }
    if !now.can_install {
        return Err(format!("{} {}", now.detail, now.fix));
    }
    if !bin64.join(crate::doctor::EXE).is_file() {
        let args = [("folder", bin64.display().to_string()), ("exe", crate::doctor::EXE.to_string())];
        return Err(tr("{folder} has no {exe}.", &args));
    }
    if crate::installer::game_running(bin64) {
        return Err(tr("Close the game first, then try again.", &[]));
    }
    let release = ids_update::fetch_bytes(RELEASE, "application/vnd.github+json")?;
    let (url, sha) = pick(&release).ok_or_else(|| {
        tr("The newest Ultimate ASI Loader release has no 64-bit download with a SHA-256, so Studio didn't use it.", &[])
    })?;
    let dll = unpack(&ids_update::fetch_bytes(&url, "application/octet-stream")?, &sha)?;
    place(bin64, &dll)?;
    Ok(inspect(bin64))
}

#[cfg(test)]
pub(crate) mod tests {
    use super::*;

    /// A small PE file with only a version resource in it.
    pub(crate) fn dll(product: &str, x64: bool) -> Vec<u8> {
        let utf16 = |s: &str| s.encode_utf16().chain([0]).flat_map(u16::to_le_bytes).collect::<Vec<u8>>();
        let mut blob = vec![0u8; 40];
        blob.extend(0xFEEF_04BDu32.to_le_bytes());
        blob.extend([0u8; 4]);
        blob.extend(((10u32 << 16) | 1).to_le_bytes());
        blob.extend((3u32 << 16).to_le_bytes());
        for (k, v) in [("ProductName", product), ("FileDescription", "")] {
            blob.resize(blob.len().next_multiple_of(4), 0);
            blob.extend(0u16.to_le_bytes());
            blob.extend((v.encode_utf16().count() as u16 + u16::from(!v.is_empty())).to_le_bytes());
            blob.extend(1u16.to_le_bytes());
            blob.extend(utf16(k));
            blob.resize(blob.len().next_multiple_of(4), 0);
            blob.extend(utf16(v));
        }
        let mut b = vec![0u8; 0x200];
        b[0..2].copy_from_slice(b"MZ");
        b[0x3C..0x40].copy_from_slice(&0x80u32.to_le_bytes());
        b[0x80..0x84].copy_from_slice(b"PE\0\0");
        b[0x86] = 1; // one section
        b[0x94] = 0xF0; // the optional header's size
        b[0x98..0x9A].copy_from_slice(&(if x64 { 0x20Bu16 } else { 0x10B }).to_le_bytes());
        let dirs = 0x98 + if x64 { 112 } else { 96 };
        b[dirs + 16..dirs + 20].copy_from_slice(&0x1000u32.to_le_bytes());
        let sec = 0x98 + 0xF0;
        for (at, v) in [(8, 0x2000u32), (12, 0x1000), (16, 0x2000), (20, 0x200)] {
            b[sec + at..sec + at + 4].copy_from_slice(&v.to_le_bytes());
        }
        // Type 16, then one name, then one language, each a table with a single entry.
        for (id, next) in [(16u32, 0x8000_0018u32), (1, 0x8000_0030), (0, 0x48)] {
            b.extend([0u8; 14]);
            b.extend(1u16.to_le_bytes());
            b.extend(id.to_le_bytes());
            b.extend(next.to_le_bytes());
        }
        b.extend(0x1058u32.to_le_bytes());
        b.extend((blob.len() as u32).to_le_bytes());
        b.extend([0u8; 8]);
        b.extend(blob);
        b
    }

    fn folder(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("studio-loader-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(d.join("scripts")).unwrap();
        d
    }

    #[test]
    fn goes_by_the_files_own_name_not_the_file_name() {
        let d = folder("names");
        let put = |n: &str, b: Vec<u8>| std::fs::write(d.join(n), b).unwrap();
        let l = inspect(&d);
        assert!(l.state == State::Missing && l.can_install);

        // The game doesn't load dinput8.dll, so a loader there is no loader, and nothing in the way either.
        put("dinput8.dll", dll("Ultimate-ASI-Loader", true));
        let l = inspect(&d);
        assert!(l.state == State::Missing && l.can_install && l.unused == ["dinput8.dll"], "{l:?}");

        // Another mod's winmm.dll, a 32-bit loader and a file that is no DLL: no loader, and not ours to replace.
        for other in [dll("Some Camera Mod", true), dll("Ultimate-ASI-Loader", false), b"x".to_vec()] {
            put("winmm.dll", other.clone());
            let l = inspect(&d);
            assert!(l.state == State::Missing && !l.can_install, "{l:?}");
            assert!(install(&d).is_err() && place(&d, b"new").is_err());
            assert_eq!(std::fs::read(d.join("winmm.dll")).unwrap(), other);
        }

        // Ultimate ASI Loader next to it works, under the name it has in either spelling.
        for name in ["Ultimate-ASI-Loader", "Ultimate ASI Loader x64"] {
            put("version.dll", dll(name, true));
            let l = inspect(&d);
            assert!(l.ready() && l.files == ["version.dll"] && l.version.as_deref() == Some("10.1.3.0"), "{l:?}");
        }
        put("winmm.dll", dll("Ultimate-ASI-Loader", true));
        assert!(inspect(&d).duplicate);
        std::fs::remove_dir_all(d).ok();
    }

    #[test]
    fn reads_the_settings_in_the_loaders_order() {
        let d = folder("ini");
        let ini = |n: &str, t: &str| std::fs::write(d.join(n), t).unwrap();
        std::fs::write(d.join("winmm.dll"), dll("Ultimate-ASI-Loader", true)).unwrap();
        ini("winmm.ini", "[Globals]\nLoadPlugins=0\n"); // another section: the loader doesn't read it
        assert!(inspect(&d).ready());
        ini("winmm.ini", "[GlobalSets]\r\nLoadPlugins=0 ; off\r\n");
        let l = inspect(&d);
        assert_eq!(l.state, State::SwitchedOff);
        assert_eq!(l.setting.unwrap().file, "winmm.ini");
        assert!(!l.can_install);
        // A later file wins, both ways.
        ini("global.ini", "[GlobalSets]\nLoadPlugins=1\nLoadFromScriptsOnly=1\n");
        let l = inspect(&d);
        assert_eq!(l.setting.unwrap(), Setting { file: "global.ini".into(), key: "LoadFromScriptsOnly".into(), value: "1".into() });
        ini("scripts/global.ini", "[GlobalSets]\nLoadFromScriptsOnly=0\n");
        assert!(inspect(&d).ready());
        // Settings of a loader that isn't there don't count: version.dll would read version.ini.
        ini("version.ini", "[GlobalSets]\nLoadPlugins=0\n");
        assert!(inspect(&d).ready());
        // UTF-16LE with BOM (written by Notepad or PowerShell) is read by GetPrivateProfileIntW too.
        let mut utf16 = vec![0xFFu8, 0xFE];
        for u in "[GlobalSets]\r\nLoadPlugins=0\r\n".encode_utf16() {
            utf16.extend(u.to_le_bytes());
        }
        std::fs::write(d.join("scripts/global.ini"), utf16).unwrap();
        let l = inspect(&d);
        assert_eq!(l.state, State::SwitchedOff);
        assert_eq!(l.setting.unwrap().file, "scripts\\global.ini");
        std::fs::remove_dir_all(d).ok();
    }

    #[test]
    fn optiscaler_with_its_own_plugins_is_left_alone() {
        let d = folder("opti");
        std::fs::write(d.join("dxgi.dll"), dll("OptiScaler", true)).unwrap();
        std::fs::write(d.join("OptiScaler.ini"), "[Plugins]\nPath=auto\nLoadAsiPlugins=auto\n").unwrap();
        assert!(inspect(&d).can_install);
        std::fs::write(d.join("OptiScaler.ini"), "[Plugins]\nPath=auto\nLoadAsiPlugins=true\n").unwrap();
        let l = inspect(&d);
        assert!(l.state == State::OptiScaler && !l.can_install, "{l:?}");
        std::fs::write(d.join("OptiScaler.ini"), "[Plugins]\nPath=.\nLoadAsiPlugins=true\n").unwrap();
        assert!(inspect(&d).ready());
        assert!(!inspect(&d).duplicate);
        // Ultimate ASI Loader alongside OptiScaler targeting bin64 loads mods twice.
        std::fs::write(d.join("winmm.dll"), dll("Ultimate-ASI-Loader", true)).unwrap();
        let l = inspect(&d);
        assert!(l.ready() && l.duplicate && l.fix.contains("OptiScaler.ini"), "{l:?}");
        std::fs::remove_dir_all(d).ok();
    }

    #[test]
    fn takes_only_the_official_64_bit_file_with_its_sha256() {
        let sha = "ab".repeat(32);
        let asset = |name: &str, url: &str, digest: &str| serde_json::json!({ "name": name, "url": url, "digest": digest });
        let release = |assets: Vec<serde_json::Value>| serde_json::to_vec(&serde_json::json!({ "assets": assets })).unwrap();
        let api = "https://api.github.com/repos/ThirteenAG/Ultimate-ASI-Loader/releases/assets/1";
        let digest = format!("sha256:{sha}");
        assert_eq!(pick(&release(vec![asset(ASSETS[1], api, &digest)])), Some((api.into(), sha)));
        assert_eq!(pick(&release(vec![asset(ASSETS[0], api, "")])), None);
        assert_eq!(pick(&release(vec![asset(ASSETS[0], "https://example.com/x", &digest)])), None);
        assert_eq!(pick(&release(vec![asset("Ultimate-ASI-Loader.zip", api, &digest)])), None);
        assert!(unpack(b"zip", &"0".repeat(64)).is_err());
        let bad_zip = unpack(b"not a zip", &ids_update::sha256_hex(b"not a zip")).unwrap_err();
        assert!(bad_zip.contains("Couldn't unpack"), "{bad_zip}");

        // Fallback archive with a large .pdb (> 32 MiB declared) still unpacks the .dll cleanly.
        let payload = dll("Ultimate-ASI-Loader", true);
        let zip = stored_zip(&[
            ("dinput8.pdb", &[], 40 * 1024 * 1024),
            ("dinput8.dll", &payload, payload.len() as u32),
        ]);
        let unpacked = unpack(&zip, &ids_update::sha256_hex(&zip)).unwrap();
        assert_eq!(unpacked, payload);
    }

    fn stored_zip(entries: &[(&str, &[u8], u32)]) -> Vec<u8> {
        fn crc32(data: &[u8]) -> u32 {
            let mut crc = 0xFFFF_FFFFu32;
            for &b in data {
                crc ^= u32::from(b);
                for _ in 0..8 {
                    crc = if (crc & 1) != 0 { (crc >> 1) ^ 0xEDB8_8320 } else { crc >> 1 };
                }
            }
            !crc
        }
        let mut out = Vec::new();
        let mut cd = Vec::new();
        for &(name, data, declared_uncomp) in entries {
            let off = out.len() as u32;
            let crc = crc32(data);
            out.extend_from_slice(&0x0403_4B50u32.to_le_bytes());
            out.extend_from_slice(&20u16.to_le_bytes());
            out.extend_from_slice(&0u16.to_le_bytes());
            out.extend_from_slice(&0u16.to_le_bytes());
            out.extend_from_slice(&0u16.to_le_bytes());
            out.extend_from_slice(&0u16.to_le_bytes());
            out.extend_from_slice(&crc.to_le_bytes());
            out.extend_from_slice(&(data.len() as u32).to_le_bytes());
            out.extend_from_slice(&declared_uncomp.to_le_bytes());
            out.extend_from_slice(&(name.len() as u16).to_le_bytes());
            out.extend_from_slice(&0u16.to_le_bytes());
            out.extend_from_slice(name.as_bytes());
            out.extend_from_slice(data);

            cd.extend_from_slice(&0x0201_4B50u32.to_le_bytes());
            cd.extend_from_slice(&20u16.to_le_bytes());
            cd.extend_from_slice(&20u16.to_le_bytes());
            cd.extend_from_slice(&0u16.to_le_bytes());
            cd.extend_from_slice(&0u16.to_le_bytes());
            cd.extend_from_slice(&0u16.to_le_bytes());
            cd.extend_from_slice(&0u16.to_le_bytes());
            cd.extend_from_slice(&crc.to_le_bytes());
            cd.extend_from_slice(&(data.len() as u32).to_le_bytes());
            cd.extend_from_slice(&declared_uncomp.to_le_bytes());
            cd.extend_from_slice(&(name.len() as u16).to_le_bytes());
            cd.extend_from_slice(&0u16.to_le_bytes());
            cd.extend_from_slice(&0u16.to_le_bytes());
            cd.extend_from_slice(&0u16.to_le_bytes());
            cd.extend_from_slice(&0u16.to_le_bytes());
            cd.extend_from_slice(&0u32.to_le_bytes());
            cd.extend_from_slice(&off.to_le_bytes());
            cd.extend_from_slice(name.as_bytes());
        }
        let cd_off = out.len() as u32;
        let cd_len = cd.len() as u32;
        out.extend_from_slice(&cd);
        out.extend_from_slice(&0x0605_4B50u32.to_le_bytes());
        out.extend_from_slice(&0u16.to_le_bytes());
        out.extend_from_slice(&0u16.to_le_bytes());
        out.extend_from_slice(&(entries.len() as u16).to_le_bytes());
        out.extend_from_slice(&(entries.len() as u16).to_le_bytes());
        out.extend_from_slice(&cd_len.to_le_bytes());
        out.extend_from_slice(&cd_off.to_le_bytes());
        out.extend_from_slice(&0u16.to_le_bytes());
        out
    }
}
