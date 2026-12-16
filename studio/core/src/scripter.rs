//! Scripter workbench helpers: browse installed BSX scripts, safely list/read/write
//! project files inside a root directory, and deploy + approve scripts to `bin64/BSX`.

use std::collections::{BTreeMap, BTreeSet};
use std::fs;
use std::io::{Read, Write};
use std::path::{Component, Path, PathBuf};
use std::process::{Command, Stdio};
use std::time::{Duration, Instant};

use flate2::read::DeflateDecoder;
use flate2::write::DeflateEncoder;
use flate2::{Compression, Crc};
use serde::{Deserialize, Serialize};
use serde_json::Value;
use sha2::{Digest, Sha256};

use crate::bsx_config::{self, read_ini_value, remove_ini_key, upsert_ini};
use crate::catalog::Catalog;
use crate::doctor::{self, State};
use crate::enroll::slug;
use crate::i18n::tr;
use crate::{check, scaffold, Error, Result};

const SKIP_DIRS: &[&str] = &[".git", "target", "node_modules", "build", "__pycache__"];
const MAX_EDIT_BYTES: u64 = 2 * 1024 * 1024;
const MAX_HASH_TOTAL: usize = 8 * 1024 * 1024;

#[derive(Debug, Clone, Serialize)]
pub struct InstalledScript {
    pub id: String,
    pub folder: String,
    pub name: String,
    pub version: String,
    pub lua_api: u32,
    pub enabled: bool,
    pub changes: bool,
    pub native: bool,
    pub approved_changes: bool,
    pub approved_native: bool,
    pub needs_approval: bool,
    pub missing_caps: Vec<String>,
    pub current_sha256: Option<String>,
}

#[derive(Debug, Clone, Serialize)]
pub struct ConsentOutcome {
    pub script: InstalledScript,
    pub enabled_caps: Vec<String>,
    pub restart_required: bool,
}

#[derive(Debug, Clone, Serialize)]
pub struct ImportOutcome {
    pub script_id: String,
    pub target_folder: String,
    pub files_extracted: usize,
    pub changes: bool,
    pub native: bool,
    pub needs_approval: bool,
}

#[derive(Debug, Clone, Serialize)]
pub struct VscodeOutcome {
    pub luarc_path: String,
    pub types_dir: Option<String>,
    pub launched: bool,
}

#[derive(Debug, Clone, Serialize)]
pub struct DeployOutcome {
    pub script_id: String,
    pub target_folder: String,
    pub files_copied: usize,
    pub sha256: String,
    pub approved_changes: bool,
    pub approved_native: bool,
    pub ini_path: String,
}

pub fn valid_script_id(id: &str) -> bool {
    !id.is_empty()
        && id.len() <= 64
        && !id.eq_ignore_ascii_case("data")
        && id.bytes().all(|b| b.is_ascii_alphanumeric() || b == b'_' || b == b'-')
}

pub(crate) fn read_text_utf8_or_utf16(path: &Path) -> Result<String> {
    let raw = fs::read(path)?;
    if raw.len() >= 2 && ((raw[0] == 0xFF && raw[1] == 0xFE) || (raw[0] == 0xFE && raw[1] == 0xFF)) {
        let be = raw[0] == 0xFE;
        let body = &raw[2..];
        if body.len() % 2 != 0 {
            return Err(Error::new("invalid UTF-16 INI encoding"));
        }
        let u16s: Vec<u16> = body
            .chunks_exact(2)
            .map(|c| if be { u16::from_be_bytes([c[0], c[1]]) } else { u16::from_le_bytes([c[0], c[1]]) })
            .collect();
        return String::from_utf16(&u16s).map_err(|_| Error::new("invalid UTF-16 INI encoding"));
    }
    let slice = raw.strip_prefix(&[0xEF, 0xBB, 0xBF]).unwrap_or(&raw);
    String::from_utf8(slice.to_vec()).map_err(|_| Error::new("INI file is not valid UTF-8"))
}

fn resolve_contained(root: &Path, rel: &str) -> Result<PathBuf> {
    if rel.is_empty() || rel.contains('\0') {
        return Err(Error::new("file path must not be empty"));
    }
    let root_canon = fs::canonicalize(root)?;
    let normalized = rel.replace('\\', "/");
    let rel_path = Path::new(&normalized);
    if rel_path.is_absolute() {
        return Err(Error::new("absolute paths are not allowed"));
    }
    let mut cleaned = PathBuf::new();
    for comp in rel_path.components() {
        match comp {
            Component::Normal(p) => cleaned.push(p),
            Component::CurDir => {}
            Component::ParentDir | Component::RootDir | Component::Prefix(_) => {
                return Err(Error::new(format!("path {rel:?} escapes the project folder")));
            }
        }
    }
    if cleaned.as_os_str().is_empty() {
        return Err(Error::new("file path must name a file"));
    }
    let target = root_canon.join(&cleaned);
    // Canonicalize the nearest existing ancestor to catch symlink/junction escapes before writing.
    let mut probe = target.as_path();
    while !probe.exists() {
        probe = probe
            .parent()
            .ok_or_else(|| Error::new("invalid parent directory"))?;
    }
    let canon_ancestor = fs::canonicalize(probe)?;
    if !canon_ancestor.starts_with(&root_canon) {
        return Err(Error::new(format!("path {rel:?} escapes via a link")));
    }
    Ok(target)
}

fn collect_files(root: &Path, dir: &Path, out: &mut Vec<String>, ignore_data_dir: bool) -> Result<()> {
    let mut entries: Vec<fs::DirEntry> = fs::read_dir(dir)?.collect::<std::result::Result<_, _>>()?;
    entries.sort_by_key(|e| e.file_name());
    for entry in entries {
        let name = entry.file_name().to_string_lossy().to_string();
        let path = entry.path();
        let meta = fs::symlink_metadata(&path)?;
        if meta.file_type().is_symlink() {
            continue;
        }
        let rel = path
            .strip_prefix(root)
            .map_err(|e| Error::new(e.to_string()))?
            .to_string_lossy()
            .replace('\\', "/");
        if meta.is_dir() {
            let depth0 = dir == root;
            if SKIP_DIRS.iter().any(|d| d.eq_ignore_ascii_case(&name))
                || (ignore_data_dir && depth0 && name.eq_ignore_ascii_case("data"))
            {
                continue;
            }
            collect_files(root, &path, out, ignore_data_dir)?;
        } else if meta.is_file() {
            out.push(rel);
        }
    }
    Ok(())
}

fn is_bundled_data_rel(rel: &str) -> bool {
    let lower = rel.to_ascii_lowercase();
    lower.starts_with("data/catalogs/") || lower.starts_with("data/presets/")
}

fn collect_files_with_bundled_data(root: &Path, out: &mut Vec<String>) -> Result<()> {
    let mut all = Vec::new();
    collect_files(root, root, &mut all, false)?;
    for rel in all {
        let lower = rel.to_ascii_lowercase();
        if !lower.starts_with("data/") || is_bundled_data_rel(&lower) {
            out.push(rel);
        }
    }
    Ok(())
}

pub fn list_files(root: &Path) -> Result<Vec<String>> {
    if !root.is_dir() {
        return Err(Error::new(format!("not a folder: {}", root.display())));
    }
    let mut out = Vec::new();
    collect_files(root, root, &mut out, false)?;
    Ok(out)
}

pub fn read_file(root: &Path, rel: &str) -> Result<String> {
    let target = resolve_contained(root, rel)?;
    let meta = fs::metadata(&target)?;
    if !meta.is_file() {
        return Err(Error::new(format!("{rel} is not a file")));
    }
    if meta.len() > MAX_EDIT_BYTES {
        return Err(Error::new(format!("{rel} exceeds the 2 MiB editor limit")));
    }
    Ok(fs::read_to_string(&target)?)
}

pub fn write_file(root: &Path, rel: &str, content: &str) -> Result<()> {
    let target = resolve_contained(root, rel)?;
    if let Some(parent) = target.parent() {
        fs::create_dir_all(parent)?;
    }
    fs::write(&target, content.as_bytes())?;
    Ok(())
}

/// Computes the exact `"BSX changes v1\n"` SHA-256 hex digest expected by `BSX.Lua.dll`
/// and `tools/bsx-approve.ps1` (ordinal-sorted relative paths excluding top-level `data/`
/// and `settings.ini`).
pub fn changes_sha256(script_dir: &Path) -> Result<String> {
    let mut rels = Vec::new();
    collect_files(script_dir, script_dir, &mut rels, true)?;
    let mut map: BTreeMap<String, Vec<u8>> = BTreeMap::new();
    let mut total: usize = 0;
    for rel in rels {
        if rel.eq_ignore_ascii_case("settings.ini") {
            continue;
        }
        let bytes = fs::read(script_dir.join(&rel))?;
        total = total.saturating_add(bytes.len());
        if total > MAX_HASH_TOTAL {
            return Err(Error::new("script exceeds 8 MiB approval snapshot limit"));
        }
        map.insert(rel, bytes);
    }
    let mut hasher = Sha256::new();
    hasher.update(b"BSX changes v1\n");
    for (name, bytes) in map {
        hasher.update((name.len() as u64).to_le_bytes());
        hasher.update(name.as_bytes());
        hasher.update((bytes.len() as u64).to_le_bytes());
        hasher.update(&bytes);
    }
    let digest = hasher.finalize();
    Ok(digest.iter().map(|b| format!("{b:02x}")).collect())
}

fn manifest_summary(dir: &Path, fallback_id: &str) -> Option<(String, String, u32, bool, bool)> {
    let text = fs::read_to_string(dir.join("script.json")).ok()?;
    let v: Value = serde_json::from_str(&text).ok()?;
    let name = v.get("name")?.as_str().unwrap_or(fallback_id).to_string();
    let version = v.get("version")?.as_str().unwrap_or("0.0.0").to_string();
    let lua_api = v.get("lua_api").and_then(|n| n.as_u64()).unwrap_or(2) as u32;
    let changes = v.get("changes").and_then(|b| b.as_bool()).unwrap_or(false);
    let native = v.get("native").and_then(|b| b.as_bool()).unwrap_or(false);
    Some((name, version, lua_api, changes, native))
}

fn read_installed_dir(
    bin64: &Path,
    dir: &Path,
    enabled: bool,
    ini_text: &str,
    out: &mut Vec<InstalledScript>,
) -> Result<()> {
    if !dir.is_dir() {
        return Ok(());
    }
    let mut entries: Vec<fs::DirEntry> = fs::read_dir(dir)?.collect::<std::result::Result<_, _>>()?;
    entries.sort_by_key(|e| e.file_name());
    for entry in entries {
        let path = entry.path();
        if !path.is_dir() {
            continue;
        }
        let id = entry.file_name().to_string_lossy().to_string();
        if !valid_script_id(&id) {
            continue;
        }
        let Some((name, version, lua_api, changes, native)) = manifest_summary(&path, &id) else {
            continue;
        };
        let digest = if changes || native {
            changes_sha256(&path).ok()
        } else {
            None
        };
        let check_tier = |section: &str, sha_section: &str| -> bool {
            let Some(ref d) = digest else {
                return false;
            };
            read_ini_value(ini_text, section, &id).as_deref() == Some("1")
                && read_ini_value(ini_text, sha_section, &id)
                    .map(|s| s.eq_ignore_ascii_case(d))
                    .unwrap_or(false)
        };
        let approved_changes = !changes || check_tier("Changes", "Changes.SHA256");
        let approved_native = !native || check_tier("Native", "Native.SHA256");
        let missing_caps: Vec<String> = if native {
            Vec::new()
        } else {
            deploy_preflight(&path, bin64)
                .map(|r| r.items.into_iter().filter(|i| !i.ok).map(|i| i.key).collect())
                .unwrap_or_default()
        };
        let needs_approval = !approved_changes || !approved_native;
        out.push(InstalledScript {
            id,
            folder: path.display().to_string(),
            name,
            version,
            lua_api,
            enabled,
            changes,
            native,
            approved_changes,
            approved_native,
            needs_approval,
            missing_caps,
            current_sha256: digest,
        });
    }
    Ok(())
}

pub fn list_installed_scripts(bin64: &Path) -> Result<Vec<InstalledScript>> {
    let bin64 = doctor::normalize_game_path(bin64);
    let scripts_dir = bin64.join("BSX").join("scripts");
    let disabled_dir = bin64.join("BSX").join("scripts_disabled");
    let ini_path = bin64.join("BSX").join("plugins").join("BSX.Lua.dll.ini");
    let ini_text = if ini_path.is_file() {
        read_text_utf8_or_utf16(&ini_path).unwrap_or_default()
    } else {
        String::new()
    };
    let mut out = Vec::new();
    read_installed_dir(&bin64, &scripts_dir, true, &ini_text, &mut out)?;
    read_installed_dir(&bin64, &disabled_dir, false, &ini_text, &mut out)?;
    out.sort_by(|a, b| a.id.cmp(&b.id));
    Ok(out)
}

pub fn set_script_enabled(bin64: &Path, id: &str, enabled: bool) -> Result<InstalledScript> {
    if !valid_script_id(id) {
        return Err(Error::new(format!("invalid script id {id:?}")));
    }
    let bin64 = doctor::normalize_game_path(bin64);
    let active_dir = bin64.join("BSX").join("scripts").join(id);
    let disabled_dir = bin64.join("BSX").join("scripts_disabled").join(id);
    let (src, dst) = if enabled {
        (&disabled_dir, &active_dir)
    } else {
        (&active_dir, &disabled_dir)
    };
    if dst.exists() && !src.exists() {
        // Already in desired state.
    } else if src.is_dir() {
        if dst.exists() {
            return Err(Error::new(format!(
                "cannot move {id}: {} already exists",
                dst.display()
            )));
        }
        if let Some(parent) = dst.parent() {
            fs::create_dir_all(parent)?;
        }
        fs::rename(src, dst)?;
    } else {
        return Err(Error::new(format!("installed script {id:?} was not found")));
    }
    list_installed_scripts(&bin64)?
        .into_iter()
        .find(|s| s.id == id)
        .ok_or_else(|| Error::new(format!("script {id:?} could not be read after moving")))
}

pub fn set_script_approval(bin64: &Path, id: &str, approved: bool) -> Result<InstalledScript> {
    if !valid_script_id(id) {
        return Err(Error::new(format!("invalid script id {id:?}")));
    }
    let bin64 = doctor::normalize_game_path(bin64);
    let active_dir = bin64.join("BSX").join("scripts").join(id);
    let disabled_dir = bin64.join("BSX").join("scripts_disabled").join(id);
    let script_dir = if active_dir.is_dir() {
        active_dir
    } else if disabled_dir.is_dir() {
        disabled_dir
    } else {
        return Err(Error::new(format!("installed script {id:?} was not found")));
    };
    let (_, _, _, changes, native) = manifest_summary(&script_dir, id)
        .ok_or_else(|| Error::new(format!("{id}/script.json is missing required fields")))?;
    let sha256 = changes_sha256(&script_dir)?;
    let ini_path = bin64.join("BSX").join("plugins").join("BSX.Lua.dll.ini");
    if let Some(parent) = ini_path.parent() {
        fs::create_dir_all(parent)?;
    }
    let mut ini = if ini_path.is_file() {
        read_text_utf8_or_utf16(&ini_path)?
    } else {
        String::new()
    };
    if approved {
        if changes {
            ini = upsert_ini(&ini, "Changes", id, "1");
            ini = upsert_ini(&ini, "Changes.SHA256", id, &sha256);
        }
        if native {
            ini = upsert_ini(&ini, "Native", id, "1");
            ini = upsert_ini(&ini, "Native.SHA256", id, &sha256);
        }
    } else {
        ini = remove_ini_key(&ini, "Changes", id);
        ini = remove_ini_key(&ini, "Changes.SHA256", id);
        ini = remove_ini_key(&ini, "Native", id);
        ini = remove_ini_key(&ini, "Native.SHA256", id);
    }
    let tmp = ini_path.with_extension("ini.tmp");
    fs::write(&tmp, ini.as_bytes())?;
    fs::rename(&tmp, &ini_path)?;

    list_installed_scripts(&bin64)?
        .into_iter()
        .find(|s| s.id == id)
        .ok_or_else(|| Error::new(format!("script {id:?} could not be read after updating INI")))
}

pub fn approve_with_capabilities(bin64: &Path, id: &str) -> Result<ConsentOutcome> {
    if !valid_script_id(id) {
        return Err(Error::new(format!("invalid script id {id:?}")));
    }
    let bin64 = doctor::normalize_game_path(bin64);
    let active_dir = bin64.join("BSX").join("scripts").join(id);
    let disabled_dir = bin64.join("BSX").join("scripts_disabled").join(id);
    let script_dir = if active_dir.is_dir() {
        active_dir
    } else if disabled_dir.is_dir() {
        disabled_dir
    } else {
        return Err(Error::new(format!("installed script {id:?} was not found")));
    };
    let (_, _, _, changes, native) = manifest_summary(&script_dir, id)
        .ok_or_else(|| Error::new(format!("{id}/script.json is missing required fields")))?;
    if native {
        return Err(Error::new(
            "Native-tier scripts cannot be auto-unlocked here; approve them manually in BSX.Lua.dll.ini",
        ));
    }

    let pre = deploy_preflight(&script_dir, &bin64)?;
    let updates: Vec<(String, String)> = pre
        .items
        .into_iter()
        .filter(|i| !i.ok)
        .map(|i| (i.key, i.wanted))
        .collect();
    let enabled_caps: Vec<String> = updates.iter().map(|(k, _)| k.clone()).collect();
    if !updates.is_empty() {
        bsx_config::set(&bin64, &updates)?;
    }
    let script = if changes {
        set_script_approval(&bin64, id, true)?
    } else {
        list_installed_scripts(&bin64)?
            .into_iter()
            .find(|s| s.id == id)
            .ok_or_else(|| Error::new(format!("script {id:?} could not be read after updating INI")))?
    };
    let restart_required = !enabled_caps.is_empty();
    Ok(ConsentOutcome {
        script,
        enabled_caps,
        restart_required,
    })
}

pub fn deploy_and_approve(source_dir: &Path, bin64: &Path, script_id: Option<&str>) -> Result<DeployOutcome> {
    if !source_dir.join("script.json").is_file() {
        return Err(Error::new("source folder has no script.json"));
    }
    let bin64 = doctor::normalize_game_path(bin64);
    let id = match script_id {
        Some(s) => s.trim().to_string(),
        None => source_dir
            .file_name()
            .and_then(|s| s.to_str())
            .unwrap_or("")
            .to_string(),
    };
    if !valid_script_id(&id) {
        return Err(Error::new(format!(
            "script folder name {id:?} must use 1..64 ASCII letters, digits, _ or -"
        )));
    }
    let (_, _, _, changes, native) = manifest_summary(source_dir, &id)
        .ok_or_else(|| Error::new("script.json is missing required name/version fields"))?;

    let target = bin64.join("BSX").join("scripts").join(&id);
    fs::create_dir_all(&target)?;
    let mut files = Vec::new();
    collect_files_with_bundled_data(source_dir, &mut files)?;
    let same_dir = fs::canonicalize(source_dir)
        .and_then(|a| fs::canonicalize(&target).map(|b| a == b))
        .unwrap_or(false);
    let mut copied = 0usize;
    if !same_dir {
        let mut old_files = Vec::new();
        collect_files(&target, &target, &mut old_files, false)?;
        let wanted: BTreeSet<String> = files
            .iter()
            .filter(|rel| {
                let lower = rel.to_ascii_lowercase();
                !lower.ends_with(".tmp") && !lower.ends_with(".zip")
            })
            .cloned()
            .collect();
        for old in old_files {
            let lower = old.to_ascii_lowercase();
            if lower.ends_with(".tmp") || lower.ends_with(".zip") {
                continue;
            }
            if lower.starts_with("data/") && !is_bundled_data_rel(&lower) {
                continue;
            }
            if !wanted.contains(&old) {
                let _ = fs::remove_file(target.join(&old));
            }
        }
        for rel in &files {
            if !wanted.contains(rel) {
                continue;
            }
            let src = source_dir.join(rel);
            let dst = target.join(rel);
            if let Some(parent) = dst.parent() {
                fs::create_dir_all(parent)?;
            }
            fs::copy(&src, &dst)?;
            copied += 1;
        }
    }

    let sha256 = changes_sha256(&target)?;
    let ini_path = bin64.join("BSX").join("plugins").join("BSX.Lua.dll.ini");
    if changes || native {
        if let Some(parent) = ini_path.parent() {
            fs::create_dir_all(parent)?;
        }
        let mut ini = if ini_path.is_file() {
            read_text_utf8_or_utf16(&ini_path)?
        } else {
            String::new()
        };
        if changes {
            ini = upsert_ini(&ini, "Changes", &id, "1");
            ini = upsert_ini(&ini, "Changes.SHA256", &id, &sha256);
        }
        if native {
            ini = upsert_ini(&ini, "Native", &id, "1");
            ini = upsert_ini(&ini, "Native.SHA256", &id, &sha256);
        }
        let tmp = ini_path.with_extension("ini.tmp");
        fs::write(&tmp, ini.as_bytes())?;
        fs::rename(&tmp, &ini_path)?;
    }

    Ok(DeployOutcome {
        script_id: id,
        target_folder: target.display().to_string(),
        files_copied: copied,
        sha256,
        approved_changes: changes,
        approved_native: native,
        ini_path: ini_path.display().to_string(),
    })
}

#[derive(Debug, Clone, Serialize)]
pub struct GalleryExample {
    pub id: String,
    pub name: String,
    pub summary: String,
    pub source_dir: String,
    pub lua_api: u32,
    pub changes: bool,
    pub native: bool,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, Default)]
#[serde(rename_all = "snake_case")]
pub enum ExportLayout {
    #[default]
    Bin64Root,
    BsxScripts,
}

#[derive(Debug, Clone, Serialize)]
pub struct ExportOutcome {
    pub zip_path: String,
    pub script_id: String,
    pub files_packed: usize,
    pub bytes: u64,
    pub layout: String,
    pub warnings: Vec<String>,
    pub nexus_bbcode: String,
    pub nexus_markdown: String,
    pub enroll_command: String,
}

#[derive(Debug, Clone, Serialize)]
pub struct PreflightItem {
    pub key: String,
    pub file: String,
    pub section: String,
    pub ini_key: String,
    pub wanted: String,
    pub current: String,
    pub ok: bool,
    pub reason: String,
}

#[derive(Debug, Clone, Serialize)]
pub struct PreflightReport {
    pub items: Vec<PreflightItem>,
    pub missing_count: usize,
}

#[derive(Debug, Clone, Serialize)]
pub struct OfflineScriptSummary {
    pub folder: String,
    pub name: String,
    pub state: String,
    pub detail: String,
}

#[derive(Debug, Clone, Serialize)]
pub struct OfflinePanelSummary {
    pub owner: String,
    pub title: String,
    pub widgets: u32,
    pub max_widgets: u32,
}

#[derive(Debug, Clone, Serialize)]
pub struct OfflineTestOutcome {
    pub ok: bool,
    pub exit_code: i32,
    pub runner_path: String,
    pub duration_ms: u64,
    pub scripts: Vec<OfflineScriptSummary>,
    pub panels: Vec<OfflinePanelSummary>,
    pub lines: Vec<String>,
}

const FEATURED_EXAMPLES: &[(&str, &str)] = &[
    ("dps_meter", "Safe combat DPS meter, floating combat text, and 3D nameplates with manual exclusions & buff filters"),
    ("camera_gamepad_studio", "API 9 interactive TPS camera rig, FOV, turn speed, and right-stick gamepad curve/deadzone studio"),
    ("adaptive_hud_demo", "API 9 native HUD panel toggle, style class, float property, and letterbox controller"),
    ("havok_physics_ragdoll_blood", "API 9 4-tab Havok physics, destruction, active ragdolls, blood/gore, combat & profile manager"),
    ("crimson_frame", "Crimson Frame: API 9 4-tab Photo Studio with 4,806 catalog entries, timeline scrub, 19-bone gizmo/IK, Studio Lights, wind/cloth, grid & presets"),
    ("zero_code_camera_pack", "Data-only tweaks.json v6 mod tuning TPS camera rig and right-stick gamepad feel with zero Lua"),
    ("zero_code_hud_pack", "Data-only tweaks.json v6 mod configuring letterbox and hidden native HUD panels"),
    ("zero_code_blood_physics_pack", "Data-only tweaks.json v6 mod for persistent blood decals, ground pools, ragdolls, and debris physics"),
    ("godmode_sandbox", "Standalone sandbox & invulnerability panel (God Mode, infinite stamina/MP, no fall damage, Free Fly)"),
    ("world_controller", "Time dial, volumetric weather presets & fine-tuning, time scale, waypoints, map pin, raycast TP, and Quick Menu"),
    ("auto_potion_lifesaver", "Searchable bag food/consumable picker with low-HP auto-eat and fallback"),
    ("resume_anywhere", "Save exact XYZ/weather location to JSON & CoSave and warp back with raycast surface snap"),
    ("fast_travel_bookmarks", "Saved world coordinate bookmarks with live search, teleport, and clipboard sharing"),
    ("fishing_gathering_qol", "Cozy life-skill catch/gather multipliers, instant interact, and Dragon Anywhere toggles"),
    ("combat_overhaul_kit", "API 8 combat overhaul kit for tempo, hitstop, knockback, life steal, groggy, buffs, regen, audio & render"),
    ("api7_showcase", "API 7 showcase for UI/4 tables/tweens/audio, recipes v4, wind/fishing/pet domains, and passive events"),
    ("world_explorer_api6", "API 6 tabbed browser for all 7 tables, active buffs/quests/factions/sublevels/dyes, and cooldown/loot hooks"),
    ("multi_file_kit", "Modular multi-file script using require(), bsx.json, sandboxed bsx.fs, UI v3 tabs/colors, and Draw v2 scaling"),
    ("zero_code_balance_pack", "Data-only tweaks.json v5 mod (item/store/buff/recipe rows, gameplay scales, composable hooks, zero Lua)"),
    ("smart_town_sprint", "Visual Flow Builder example boosting town movement speed when out of combat"),
    ("wardrobe_presets", "API 6 appearance export/apply JSON slots with equipped dyes, visual items, and town auto-apply"),
    ("gameplay_tweaks", "Combat, camera FOV, stamina/MP/ammo/item tweaks, craft cost, map zoom, mini HUD, and bag manager"),
    ("appearance_studio", "Live outfit & appearance part visibility overrides, equipped gear, and JSON presets"),
    ("hud_overlay", "Schema-driven bsx.ui.mcm menu, camera world_to_screen projection, and 2D bsx.draw foreground overlay"),
    ("player_toolkit", "Live HP/Stamina/MP bars, full item catalog/spawner, and copper/silver adder"),
    ("world_inspector", "Live nearby actor & stat monitor with localized actor names"),
    ("spellcraft_enchants", "Experimental Test: native .effect weapon VFX enchantments and 3D blade socket gizmo"),
    ("smart_memory_trim", "Safe working-set RAM trimmer on world entry, title screen, Alt-Tab idle, or threshold"),
    ("load_profiler", "Load-time timing breakdown and CSV history panel"),
    ("perf_hud", "Lightweight viewport, FPS, 1% low, and RAM performance HUD"),
    ("fastload_qol", "FastLoad companion QoL with loading audio, instant interact, and quick-freeze"),
    ("waypoints", "Save/load named world teleport waypoints to BSX CoSave"),
    ("weapon_watch", "React cleanly to weapon swaps and equipment requests"),
    ("weather_dial", "Cycle precipitation and climate presets on hotkeys"),
    ("api4_panel", "Minimal two-section BSX Overlay UI v2 starter panel"),
    ("heal_hotkey", "Heal on a configurable hotkey using ServerCommands"),
    ("first_mod", "Hello-world BSX Lua script with frame logger"),
];

fn push_lua_dirs(roots: &mut Vec<PathBuf>, base: &Path) {
    for rel in ["bsx/lua/examples", "bsx/lua/cookbook"] {
        let p = base.join(rel);
        if p.is_dir() && !roots.contains(&p) {
            roots.push(p);
        }
    }
}

fn example_roots(sdk: Option<&Path>) -> Vec<PathBuf> {
    let mut roots = Vec::new();
    if let Some(s) = sdk {
        push_lua_dirs(&mut roots, s);
        let p2 = s.join("examples").join("lua");
        if p2.is_dir() && !roots.contains(&p2) {
            roots.push(p2);
        }
    }
    if let Ok(exe) = std::env::current_exe() {
        if let Some(dir) = exe.parent() {
            push_lua_dirs(&mut roots, &dir.join("resources"));
            for anc in dir.ancestors().take(4) {
                push_lua_dirs(&mut roots, anc);
            }
        }
    }
    if let Ok(cwd) = std::env::current_dir() {
        for base in [Some(cwd.as_path()), cwd.parent(), cwd.parent().and_then(|p| p.parent())] {
            if let Some(b) = base {
                push_lua_dirs(&mut roots, b);
            }
        }
    }
    #[cfg(debug_assertions)]
    {
        let repo = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../..");
        push_lua_dirs(&mut roots, &repo);
    }
    roots
}

fn read_example_summary(dir: &Path, id: &str) -> String {
    if let Some((_, curated)) = FEATURED_EXAMPLES.iter().find(|(eid, _)| *eid == id) {
        return (*curated).to_string();
    }
    for rel in ["README.md", "main.lua"] {
        if let Ok(txt) = fs::read_to_string(dir.join(rel)) {
            for line in txt.lines().take(6) {
                let s = line.trim().trim_start_matches("--").trim_start_matches('#').trim();
                if !s.is_empty() && !s.starts_with("SPDX") && !s.starts_with("!") {
                    return s.chars().take(120).collect();
                }
            }
        }
    }
    format!("BSX Lua example ({id})")
}

pub fn list_gallery_examples(sdk: Option<&Path>) -> Vec<GalleryExample> {
    let mut out = Vec::new();
    let mut seen = BTreeSet::new();
    let roots = example_roots(sdk);
    // Pass 1: curated featured order across all roots (examples + cookbook).
    for &(fid, _) in FEATURED_EXAMPLES {
        if seen.contains(fid) {
            continue;
        }
        for root in &roots {
            let p = root.join(fid);
            if let Some((name, _, lua_api, changes, native)) = manifest_summary(&p, fid) {
                seen.insert(fid.to_string());
                out.push(GalleryExample {
                    id: fid.to_string(),
                    name,
                    summary: read_example_summary(&p, fid),
                    source_dir: p.display().to_string(),
                    lua_api,
                    changes,
                    native,
                });
                break;
            }
        }
    }
    // Pass 2: any remaining valid folders.
    for root in &roots {
        if let Ok(rd) = fs::read_dir(root) {
            let mut entries: Vec<_> = rd.flatten().collect();
            entries.sort_by_key(|e| e.file_name());
            for entry in entries {
                let p = entry.path();
                if !p.is_dir() {
                    continue;
                }
                let eid = entry.file_name().to_string_lossy().to_string();
                if !valid_script_id(&eid) || seen.contains(&eid) {
                    continue;
                }
                if let Some((name, _, lua_api, changes, native)) = manifest_summary(&p, &eid) {
                    seen.insert(eid.clone());
                    out.push(GalleryExample {
                        id: eid.clone(),
                        name,
                        summary: read_example_summary(&p, &eid),
                        source_dir: p.display().to_string(),
                        lua_api,
                        changes,
                        native,
                    });
                }
            }
        }
    }
    if out.is_empty() {
        for (id, name, summary, api, chg) in [
            ("template:gameplay", "Gameplay Starter", "Interact, durability, gather, and damage starter panel", 4, true),
            ("template:panel", "Overlay Panel Starter", "Live position HUD panel with BSX Overlay v2 controls", 4, false),
            ("template:tweak_pack", "Zero-Code Tweak Pack", "Data-only tweaks.json v5 balance pack with zero Lua", 8, true),
            ("template:visual_flow", "Visual Flow Starter", "Visual Flow Builder starter with flow.json -> main.lua", 5, true),
            ("template:basic", "Minimal Hello World", "Clean Lua script with world_ready and save_load hooks", 1, false),
        ] {
            out.push(GalleryExample {
                id: id.to_string(),
                name: name.to_string(),
                summary: summary.to_string(),
                source_dir: id.to_string(),
                lua_api: api,
                changes: chg,
                native: false,
            });
        }
    }
    out
}

pub fn clone_gallery_example(
    sdk: Option<&Path>,
    example_id: &str,
    dest_parent: &Path,
    new_name: &str,
    author: &str,
) -> Result<scaffold::Created> {
    let clean_name = new_name.trim();
    if clean_name.is_empty() {
        return Err(Error::new("give the mod a name"));
    }
    if let Some(tpl) = example_id.strip_prefix("template:") {
        return scaffold::create(&scaffold::Options {
            flavor: scaffold::Flavor::Lua,
            name: clean_name.to_string(),
            author: author.trim().to_string(),
            parent: dest_parent.to_path_buf(),
            sdk: sdk.map(PathBuf::from),
            template: Some(tpl.to_string()),
            features: None,
        });
    }
    let examples = list_gallery_examples(sdk);
    let found = examples
        .into_iter()
        .find(|e| e.id == example_id && !e.source_dir.starts_with("template:"))
        .ok_or_else(|| Error::new(format!("unknown or missing BSX example {example_id:?}")))?;
    let src = PathBuf::from(&found.source_dir);
    let mut key = slug(clean_name).replace('-', "_");
    if key.is_empty() || !valid_script_id(&key) {
        key = format!("{}_copy", found.id);
    }
    let dest = dest_parent.join(&key);
    if dest.exists() && fs::read_dir(&dest).map(|mut d| d.next().is_some()).unwrap_or(true) {
        return Err(Error::new(format!(
            "{} already exists and isn't empty; choose another name or folder",
            dest.display()
        )));
    }
    let mut files = Vec::new();
    collect_files_with_bundled_data(&src, &mut files)?;
    fs::create_dir_all(&dest)?;
    let mut copied = Vec::new();
    for rel in files {
        if rel.ends_with(".tmp") || rel.ends_with(".zip") {
            continue;
        }
        let s_path = src.join(&rel);
        let d_path = dest.join(&rel);
        if let Some(parent) = d_path.parent() {
            fs::create_dir_all(parent)?;
        }
        if rel == "script.json" {
            let text = fs::read_to_string(&s_path)?;
            if let Ok(mut v) = serde_json::from_str::<Value>(&text) {
                if let Some(obj) = v.as_object_mut() {
                    obj.insert("name".into(), Value::String(clean_name.to_string()));
                    if !author.trim().is_empty() {
                        obj.insert("author".into(), Value::String(author.trim().to_string()));
                    }
                }
                fs::write(&d_path, serde_json::to_string_pretty(&v).map_err(|e| Error::new(e.to_string()))?)?;
            } else {
                fs::copy(&s_path, &d_path)?;
            }
        } else {
            fs::copy(&s_path, &d_path)?;
        }
        copied.push(rel);
    }
    Ok(scaffold::Created {
        folder: dest.display().to_string(),
        files: copied,
        next_steps: vec![
            format!("Edit main.lua or script.json in {}.", dest.display()),
            "Run Check, then Deploy & Approve to test in Crimson Desert\\bin64.".into(),
        ],
    })
}

fn write_zip_bundle(out_zip: &Path, entries: &[(String, Vec<u8>)]) -> Result<u64> {
    struct CdRecord {
        name: Vec<u8>,
        crc: u32,
        comp_size: u32,
        uncomp_size: u32,
        offset: u32,
        method: u16,
    }
    let mut buf: Vec<u8> = Vec::new();
    let mut cd: Vec<CdRecord> = Vec::with_capacity(entries.len());

    for (name, data) in entries {
        let name_bytes = name.as_bytes();
        if data.len() > u32::MAX as usize || name_bytes.len() > u16::MAX as usize {
            return Err(Error::new(format!("{name} exceeds ZIP entry size limit")));
        }
        let mut crc_calc = Crc::new();
        crc_calc.update(data);
        let crc = crc_calc.sum();

        let mut encoder = DeflateEncoder::new(Vec::new(), Compression::default());
        encoder.write_all(data)?;
        let compressed = encoder.finish()?;
        let (method, payload): (u16, &[u8]) = if compressed.len() < data.len() {
            (8u16, &compressed)
        } else {
            (0u16, data.as_slice())
        };
        let offset = u32::try_from(buf.len()).map_err(|_| Error::new("ZIP archive exceeds 4 GiB"))?;

        // Local file header (30 bytes + name)
        buf.extend_from_slice(&0x04034B50u32.to_le_bytes());
        buf.extend_from_slice(&20u16.to_le_bytes()); // version needed 2.0
        buf.extend_from_slice(&0x0800u16.to_le_bytes()); // UTF-8 filename flag
        buf.extend_from_slice(&method.to_le_bytes());
        buf.extend_from_slice(&0u16.to_le_bytes()); // mtime
        buf.extend_from_slice(&0x5421u16.to_le_bytes()); // mdate (2022-01-01)
        buf.extend_from_slice(&crc.to_le_bytes());
        buf.extend_from_slice(&(payload.len() as u32).to_le_bytes());
        buf.extend_from_slice(&(data.len() as u32).to_le_bytes());
        buf.extend_from_slice(&(name_bytes.len() as u16).to_le_bytes());
        buf.extend_from_slice(&0u16.to_le_bytes()); // extra len
        buf.extend_from_slice(name_bytes);
        buf.extend_from_slice(payload);

        cd.push(CdRecord {
            name: name_bytes.to_vec(),
            crc,
            comp_size: payload.len() as u32,
            uncomp_size: data.len() as u32,
            offset,
            method,
        });
    }

    let cd_offset = u32::try_from(buf.len()).map_err(|_| Error::new("ZIP archive exceeds 4 GiB"))?;
    for rec in &cd {
        buf.extend_from_slice(&0x02014B50u32.to_le_bytes());
        buf.extend_from_slice(&20u16.to_le_bytes()); // version made by
        buf.extend_from_slice(&20u16.to_le_bytes()); // version needed
        buf.extend_from_slice(&0x0800u16.to_le_bytes()); // UTF-8
        buf.extend_from_slice(&rec.method.to_le_bytes());
        buf.extend_from_slice(&0u16.to_le_bytes());
        buf.extend_from_slice(&0x5421u16.to_le_bytes());
        buf.extend_from_slice(&rec.crc.to_le_bytes());
        buf.extend_from_slice(&rec.comp_size.to_le_bytes());
        buf.extend_from_slice(&rec.uncomp_size.to_le_bytes());
        buf.extend_from_slice(&(rec.name.len() as u16).to_le_bytes());
        buf.extend_from_slice(&0u16.to_le_bytes()); // extra
        buf.extend_from_slice(&0u16.to_le_bytes()); // comment
        buf.extend_from_slice(&0u16.to_le_bytes()); // disk
        buf.extend_from_slice(&0u16.to_le_bytes()); // internal attrs
        buf.extend_from_slice(&0u32.to_le_bytes()); // external attrs
        buf.extend_from_slice(&rec.offset.to_le_bytes());
        buf.extend_from_slice(&rec.name);
    }
    let cd_size = (buf.len() as u32) - cd_offset;
    let count = u16::try_from(cd.len()).map_err(|_| Error::new("too many files in ZIP"))?;
    buf.extend_from_slice(&0x06054B50u32.to_le_bytes());
    buf.extend_from_slice(&0u16.to_le_bytes());
    buf.extend_from_slice(&0u16.to_le_bytes());
    buf.extend_from_slice(&count.to_le_bytes());
    buf.extend_from_slice(&count.to_le_bytes());
    buf.extend_from_slice(&cd_size.to_le_bytes());
    buf.extend_from_slice(&cd_offset.to_le_bytes());
    buf.extend_from_slice(&0u16.to_le_bytes()); // comment len

    if let Some(parent) = out_zip.parent() {
        fs::create_dir_all(parent)?;
    }
    let tmp = out_zip.with_extension("zip.tmp");
    fs::write(&tmp, &buf)?;
    if out_zip.exists() {
        let _ = fs::remove_file(out_zip);
    }
    fs::rename(&tmp, out_zip)?;
    Ok(buf.len() as u64)
}

pub(crate) fn validate_tweaks_file(source_dir: &Path, warnings: &mut Vec<String>) {
    let tweaks_path = source_dir.join("tweaks.json");
    if !tweaks_path.is_file() {
        return;
    }
    let Ok(raw) = fs::read_to_string(&tweaks_path) else {
        warnings.push("[Warn] tweaks.json: could not read file".into());
        return;
    };
    let v: Value = match serde_json::from_str(&raw) {
        Ok(v) => v,
        Err(e) => {
            warnings.push(format!("[Warn] tweaks.json: invalid JSON ({e})"));
            return;
        }
    };
    let Some(obj) = v.as_object() else {
        warnings.push("[Warn] tweaks.json: root must be a JSON object".into());
        return;
    };
    if let Some(sv) = obj.get("schema_version") {
        let ok = sv.as_u64().map(|n| (1..=6).contains(&n)).unwrap_or(false);
        if !ok {
            warnings.push("[Warn] tweaks.json: schema_version must be 1, 2, 3, 4, 5, or 6".into());
        }
    }
    for k in obj.keys() {
        if !matches!(
            k.as_str(),
            "schema_version" | "description" | "items" | "gameplay" | "hooks" | "stores"
            | "buffs" | "craft_tools" | "recipes" | "camera" | "gamepad" | "hud" | "blood" | "physics"
        ) {
            warnings.push(format!("[Warn] tweaks.json: unknown key {k:?}"));
        }
    }
    if let Some(items) = obj.get("items") {
        if let Some(map) = items.as_object() {
            if map.len() > 256 {
                warnings.push("[Warn] tweaks.json: items exceeds 256-row limit".into());
            }
            for (row_s, entry) in map {
                if row_s.parse::<u16>().is_err() {
                    warnings.push(format!("[Warn] tweaks.json: invalid item row key {row_s:?} (expected 0..65535)"));
                    continue;
                }
                if let Some(eobj) = entry.as_object() {
                    for (fk, fv) in eobj {
                        if fk == "name" || fk == "note" { continue; }
                        let valid = match fk.as_str() {
                            "max_stack" => fv.as_u64().is_some_and(|v| (1..=1_000_000_000).contains(&v)),
                            "max_durability" => fv.as_u64().is_some_and(|v| v <= 65535),
                            "cooldown_ms" => fv.as_u64().is_some_and(|v| v <= 3_600_000),
                            _ => false,
                        };
                        if !valid {
                            warnings.push(format!("[Warn] tweaks.json: item {row_s} invalid field {fk:?}"));
                        }
                    }
                } else {
                    warnings.push(format!("[Warn] tweaks.json: item {row_s} must be an object"));
                }
            }
        } else {
            warnings.push("[Warn] tweaks.json: 'items' must be an object".into());
        }
    }
    if let Some(stores) = obj.get("stores") {
        if let Some(map) = stores.as_object() {
            if map.len() > 256 {
                warnings.push("[Warn] tweaks.json: stores exceeds 256-row limit".into());
            }
            for (row_s, entry) in map {
                if row_s.parse::<u16>().is_err() {
                    warnings.push(format!("[Warn] tweaks.json: invalid store row key {row_s:?} (expected 0..65535)"));
                    continue;
                }
                let Some(sobj) = entry.as_object() else {
                    warnings.push(format!("[Warn] tweaks.json: store {row_s} must be an object"));
                    continue;
                };
                for (fk, fv) in sobj {
                    if fk == "name" || fk == "note" { continue; }
                    let valid = match fk.as_str() {
                        "sell_percents" => fv.as_u64().is_some_and(|v| v <= 10_000),
                        "sellable_stock_count" | "buyable_stock_count" =>
                            fv.as_i64().is_some_and(|v| (-1..=1_000_000).contains(&v)),
                        "is_blocked" | "fixed_price" => fv.is_boolean(),
                        "reset_day" => fv.as_u64().is_some_and(|v| v <= 365),
                        "reset_hour" => fv.as_u64().is_some_and(|v| v <= 23),
                        _ => false,
                    };
                    if !valid {
                        warnings.push(format!("[Warn] tweaks.json: store {row_s} invalid field {fk:?}"));
                    }
                }
            }
        } else {
            warnings.push("[Warn] tweaks.json: 'stores' must be an object".into());
        }
    }
    if let Some(buffs) = obj.get("buffs") {
        if let Some(map) = buffs.as_object() {
            if map.len() > 256 {
                warnings.push("[Warn] tweaks.json: buffs exceeds 256-row limit".into());
            }
            for (row_s, entry) in map {
                if row_s.parse::<u16>().is_err() {
                    warnings.push(format!("[Warn] tweaks.json: invalid buff row key {row_s:?} (expected 0..65535)"));
                    continue;
                }
                let Some(bobj) = entry.as_object() else {
                    warnings.push(format!("[Warn] tweaks.json: buff {row_s} must be an object"));
                    continue;
                };
                for (fk, fv) in bobj {
                    if fk == "name" || fk == "note" { continue; }
                    let valid = match fk.as_str() {
                        "min_level" | "max_level" => fv.as_u64().is_some_and(|v| v <= 1000),
                        "use_global_timer" => fv.is_boolean(),
                        _ => false,
                    };
                    if !valid {
                        warnings.push(format!("[Warn] tweaks.json: buff {row_s} invalid field {fk:?}"));
                    }
                }
            }
        } else {
            warnings.push("[Warn] tweaks.json: 'buffs' must be an object".into());
        }
    }
    if let Some(tools) = obj.get("craft_tools") {
        if let Some(map) = tools.as_object() {
            if map.len() > 256 {
                warnings.push("[Warn] tweaks.json: craft_tools exceeds 256-row limit".into());
            }
            for (row_s, entry) in map {
                if row_s.parse::<u16>().is_err() {
                    warnings.push(format!("[Warn] tweaks.json: invalid craft_tool row key {row_s:?} (expected 0..65535)"));
                    continue;
                }
                let Some(tobj) = entry.as_object() else {
                    warnings.push(format!("[Warn] tweaks.json: craft_tool {row_s} must be an object"));
                    continue;
                };
                for (fk, fv) in tobj {
                    if fk == "name" || fk == "note" { continue; }
                    let valid = match fk.as_str() {
                        "is_blocked" => fv.is_boolean(),
                        "fail_item_row" => fv.as_u64().is_some_and(|v| v <= 65535),
                        _ => false,
                    };
                    if !valid {
                        warnings.push(format!("[Warn] tweaks.json: craft_tool {row_s} invalid field {fk:?}"));
                    }
                }
            }
        } else {
            warnings.push("[Warn] tweaks.json: 'craft_tools' must be an object".into());
        }
    }
    if let Some(recipes) = obj.get("recipes") {
        if let Some(map) = recipes.as_object() {
            if map.len() > 256 {
                warnings.push("[Warn] tweaks.json: recipes exceeds 256-row limit".into());
            }
            for (row_s, entry) in map {
                if row_s.parse::<u16>().is_err() {
                    warnings.push(format!("[Warn] tweaks.json: invalid recipe row key {row_s:?} (expected 0..65535)"));
                    continue;
                }
                let Some(robj) = entry.as_object() else {
                    warnings.push(format!("[Warn] tweaks.json: recipe {row_s} must be an object"));
                    continue;
                };
                for (fk, fv) in robj {
                    if fk == "name" || fk == "note" { continue; }
                    let valid = match fk.as_str() {
                        "craft_tool_row" | "required_knowledge_row" => fv.as_u64().is_some_and(|v| v <= 65535),
                        "apply_enchant_level" => fv.is_boolean(),
                        "material_count_scale" => fv.as_f64().is_some_and(|v| (0.0..=10.0).contains(&v)),
                        _ => false,
                    };
                    if !valid {
                        warnings.push(format!("[Warn] tweaks.json: recipe {row_s} invalid field {fk:?}"));
                    }
                }
            }
        } else {
            warnings.push("[Warn] tweaks.json: 'recipes' must be an object".into());
        }
    }
    if let Some(gp) = obj.get("gameplay") {
        if let Some(map) = gp.as_object() {
            for (gk, gv) in map {
                if gk == "note" { continue; }
                let valid = match gk.as_str() {
                    "damage_dealt" => gv.as_f64().is_some_and(|n| (0.0..=20.0).contains(&n)),
                    "damage_taken" | "stamina_cost_scale" | "mp_cost_scale" | "shop_price_scale"
                    | "wind_scale" | "conquest_gauge_scale" | "knockback_scale" =>
                        gv.as_f64().is_some_and(|n| (0.0..=5.0).contains(&n)),
                    "craft_cost_scale" | "durability_wear" | "menu_time_scale" | "life_steal" =>
                        gv.as_f64().is_some_and(|n| (0.0..=1.0).contains(&n)),
                    "attack_speed_scale" | "move_speed_stat_scale" =>
                        gv.as_f64().is_some_and(|n| (0.25..=3.0).contains(&n)),
                    "action_speed_scale" =>
                        gv.as_f64().is_some_and(|n| (0.1..=3.0).contains(&n)),
                    "resolution_scale" =>
                        gv.as_f64().is_some_and(|n| (0.25..=2.0).contains(&n)),
                    "gather_multiplier" => gv.as_u64().is_some_and(|n| (1..=10).contains(&n)),
                    "fish_catch_multiplier" | "bug_catch_multiplier" =>
                        gv.as_u64().is_some_and(|n| (1..=100).contains(&n)),
                    "skill_xp_multiplier" =>
                        gv.as_f64().is_some_and(|n| (0.0..=100.0).contains(&n)),
                    "day_speed" =>
                        gv.as_f64().is_some_and(|n| (0.0..=20.0).contains(&n)),
                    "interact_hold" => gv.as_f64().is_some_and(|n| (0.0..=5.0).contains(&n)),
                    "parry_window_scale" => gv.as_f64().is_some_and(|n| (0.5..=5.0).contains(&n)),
                    "jump_scale" => gv.as_f64().is_some_and(|n| (0.1..=5.0).contains(&n)),
                    "parry_range_scale" => gv.as_f64().is_some_and(|n| (0.25..=5.0).contains(&n)),
                    "move_speed" | "trap_chance_scale" =>
                        gv.as_f64().is_some_and(|n| (if gk == "move_speed" { 0.1 } else { 0.0 }..=10.0).contains(&n)),
                    "boss_rush_limit_scale" => gv.as_f64().is_some_and(|n| (0.25..=10.0).contains(&n)),
                    "fly_speed" => gv.as_f64().is_some_and(|n| (5.0..=200.0).contains(&n)),
                    "game_speed" => gv.as_f64().is_some_and(|n| (0.05..=5.0).contains(&n)),
                    "infinite_items" => gv.as_u64().is_some_and(|n| n <= 2),
                    "ammo_saving" | "flight_freedom" | "no_timewrap_cooldown" | "stealth" | "no_wanted"
                    | "ignore_wanted_surcharge" | "trails_enabled" | "pet_loose_loot_blocked"
                    | "pet_body_loot_blocked" | "minigame_ban_bypass" | "dragon_anywhere"
                    | "mount_display_stamina_lock" | "fast_travel_anywhere" | "no_fall_damage" =>
                        gv.is_boolean(),
                    "item_cooldown_scale" | "groggy_scale" | "hp_regen_scale"
                    | "stamina_regen_scale" | "mp_regen_scale" =>
                        gv.as_f64().is_some_and(|n| (0.0..=10.0).contains(&n)),
                    "loot_drop_scale" => gv.as_f64().is_some_and(|n| (0.0..=20.0).contains(&n)),
                    "camera_distance_scale" => gv.as_f64().is_some_and(|n| (0.25..=4.0).contains(&n)),
                    "camera_offset_x" | "camera_offset_y" => gv.as_f64().is_some_and(|n| (-3.0..=3.0).contains(&n)),
                    "camera_offset_z" => gv.as_f64().is_some_and(|n| (-5.0..=5.0).contains(&n)),
                    "camera_yaw_speed" | "camera_pitch_speed" | "gamepad_sensitivity_x" | "gamepad_sensitivity_y" =>
                        gv.as_f64().is_some_and(|n| (0.1..=5.0).contains(&n)),
                    "camera_input_damping" => gv.as_f64().is_some_and(|n| (0.0..=1.0).contains(&n)),
                    "camera_pivot_smoothing" => gv.as_f64().is_some_and(|n| (0.0..=100.0).contains(&n)),
                    "camera_sway_scale" => gv.as_f64().is_some_and(|n| (0.0..=3.0).contains(&n)),
                    "camera_pitch_zoom" | "camera_shake" | "hud_letterbox"
                    | "blood_player_only" | "blood_npc_only" | "blood_decal_all_surfaces"
                    | "blood_crisp_decals"
                    | "physics_destruction_persistent"
                    | "physics_destruction_easy_shatter"
                    | "physics_npc_collision" | "physics_ragdoll_instant_free_fall"
                    | "physics_ragdoll_never_freeze" | "physics_ragdoll_unclamp_speed"
                    | "free_cam" | "free_fly" => gv.is_boolean(),
                    "camera_fov" => gv.as_f64().is_some_and(|n| (30.0..=140.0).contains(&n)),
                    "camera_roll" => gv.as_f64().is_some_and(|n| (-180.0..=180.0).contains(&n)),
                    "free_cam_speed" => gv.as_f64().is_some_and(|n| (1.0..=200.0).contains(&n)),
                    "map_zoom_scale" => gv.as_f64().is_some_and(|n| (0.2..=4.0).contains(&n)),
                    "time_scale" => gv.as_f64().is_some_and(|n| (0.1..=3.0).contains(&n)),
                    "gamepad_inner_deadzone" => gv.as_f64().is_some_and(|n| (0.0..=0.6).contains(&n)),
                    "gamepad_outer_deadzone" => gv.as_f64().is_some_and(|n| (0.0..=0.5).contains(&n)),
                    "gamepad_curve" => gv.as_f64().is_some_and(|n| (0.25..=4.0).contains(&n)),
                    "hud_letterbox_scale" => gv.as_f64().is_some_and(|n| (0.0..=4.0).contains(&n)),
                    "blood_decal_lifetime_scale" | "blood_splatter_lifetime_scale"
                    | "blood_wetness_duration_scale"
                    | "physics_destruction_lifetime_scale" | "physics_debris_fade_scale" =>
                        gv.as_f64().is_some_and(|n| (0.05..=100.0).contains(&n)),
                    "blood_decal_fade_scale" | "blood_droplet_count_scale" =>
                        gv.as_f64().is_some_and(|n| (0.05..=20.0).contains(&n)),
                    "blood_spray_velocity_scale" => gv.as_f64().is_some_and(|n| (0.0..=20.0).contains(&n)),
                    "blood_gravity_scale" | "physics_ragdoll_gravity_factor" =>
                        gv.as_f64().is_some_and(|n| (-5.0..=10.0).contains(&n)),
                    "blood_sim_speed_scale" => gv.as_f64().is_some_and(|n| (0.05..=10.0).contains(&n)),
                    "blood_opacity_scale" => gv.as_f64().is_some_and(|n| (0.0..=10.0).contains(&n)),
                    "blood_splatter_scale" | "blood_pool_scale" =>
                        gv.as_f64().is_some_and(|n| (0.05..=10.0).contains(&n)),
                    "blood_pool_lifetime_scale" => gv.as_f64().is_some_and(|n| (0.1..=30.0).contains(&n)),
                    "blood_max_body_decals" => gv.as_u64().is_some_and(|n| (6..=32).contains(&n)),
                    "blood_tint_r" | "blood_tint_g" | "blood_tint_b" =>
                        gv.as_f64().is_some_and(|n| (n - -1.0).abs() <= 1e-4 || (0.05..=2.0).contains(&n)),
                    "blood_body_wet_gloss" | "blood_body_slope_sharpness" =>
                        gv.as_f64().is_some_and(|n| (n - -1.0).abs() <= 1e-4 || (0.0..=1.0).contains(&n)),
                    "blood_body_stain_opacity" =>
                        gv.as_f64().is_some_and(|n| (n - -1.0).abs() <= 1e-4 || (0.2..=2.5).contains(&n)),
                    "blood_body_scale" => gv.as_f64().is_some_and(|n| (0.25..=3.0).contains(&n)),
                    "physics_destruction_distance_scale" => gv.as_f64().is_some_and(|n| (0.1..=20.0).contains(&n)),
                    "physics_destruction_max_pieces" => gv.as_u64().is_some_and(|n| (100..=10_000_000).contains(&n)),
                    "physics_destruction_full_physics" => gv.is_boolean(),
                    "physics_destruction_fragility" => gv.as_u64().is_some_and(|n| n <= 10),
                    "physics_destruction_contact_scale" => gv.as_f64().is_some_and(|n| (0.05..=20.0).contains(&n)),
                    "physics_destruction_scatter_scale" => gv.as_f64().is_some_and(|n| (0.0..=10.0).contains(&n)),
                    "physics_destruction_debris_gravity" => gv.as_f64().is_some_and(|n| (-5.0..=10.0).contains(&n)),
                    "physics_destruction_debris_lin_damp" | "physics_destruction_debris_ang_damp" =>
                        gv.as_f64().is_some_and(|n| (-1.0..=50.0).contains(&n)),
                    "physics_destruction_debris_mass" =>
                        gv.as_f64().is_some_and(|n| (n - -1.0).abs() <= 1e-4 || (0.5..=500.0).contains(&n)),
                    "physics_destruction_damage_scale" => gv.as_f64().is_some_and(|n| (0.1..=100.0).contains(&n)),
                    "physics_destruction_one_hit" | "physics_destruction_debris_no_cull"
                    | "physics_ragdoll_suppress_cam_lock" | "physics_ragdoll_suppress_atk_rot"
                    | "physics_ragdoll_corpse_piling" | "physics_ragdoll_debris_ragdolls"
                    | "physics_ragdoll_debris_npcs" | "physics_ragdoll_corpses_npcs" => gv.is_boolean(),
                    "physics_destruction_chain_scale" => gv.as_f64().is_some_and(|n| (0.1..=20.0).contains(&n)),
                    "physics_destruction_debris_restit" =>
                        gv.as_f64().is_some_and(|n| (n - -1.0).abs() <= 1e-4 || (0.0..=0.98).contains(&n)),
                    "physics_destruction_debris_friction" =>
                        gv.as_f64().is_some_and(|n| (n - -1.0).abs() <= 1e-4 || (0.0..=4.0).contains(&n)),
                    "physics_destruction_debris_max_lin" | "physics_destruction_debris_max_ang" =>
                        gv.as_f64().is_some_and(|n| (n - -1.0).abs() <= 1e-4 || (1.0..=500.0).contains(&n)),
                    "physics_destruction_debris_density" =>
                        gv.as_f64().is_some_and(|n| (n - -1.0).abs() <= 1e-4 || (0.01..=100.0).contains(&n)),
                    "physics_destruction_unlock_disabled" =>
                        gv.as_u64().is_some_and(|n| n <= 2)
                            || gv.as_str().is_some_and(|s| matches!(s, "off" | "safe_world_props" | "all_fractured_sandbox")),
                    "physics_air_density" =>
                        gv.as_f64().is_some_and(|n| (n - -1.0).abs() <= 1e-4 || (0.0..=20.0).contains(&n)),
                    "physics_world_gravity_scale" => gv.as_f64().is_some_and(|n| (0.0..=5.0).contains(&n)),
                    "physics_ragdoll_impulse_scale" | "physics_ragdoll_horizontal_scale" =>
                        gv.as_f64().is_some_and(|n| (0.0..=10.0).contains(&n)),
                    "physics_ragdoll_death_launch_scale" => gv.as_f64().is_some_and(|n| (0.0..=50.0).contains(&n)),
                    "physics_ragdoll_linear_damping" | "physics_ragdoll_angular_damping" =>
                        gv.as_f64().is_some_and(|n| (-1.0..=50.0).contains(&n)),
                    "physics_ragdoll_upward_lift" => gv.as_f64().is_some_and(|n| (-20.0..=25.0).contains(&n)),
                    "physics_ragdoll_velocity_scale"
                    | "physics_ragdoll_motor_tau" | "physics_ragdoll_motor_damping"
                    | "physics_ragdoll_motor_max_force" | "physics_ragdoll_hierarchy_gain" =>
                        gv.as_f64().is_some_and(|n| (0.0..=5.0).contains(&n)),
                    "physics_ragdoll_transition_scale" => gv.as_f64().is_some_and(|n| (0.1..=5.0).contains(&n)),
                    "physics_ragdoll_motor_stiffness" | "physics_ragdoll_hit_react_dur"
                    | "physics_ragdoll_cancel_window" =>
                        gv.as_f64().is_some_and(|n| (0.0..=1.0).contains(&n)),
                    "physics_ragdoll_hit_pushback" | "physics_ragdoll_player_hitstop"
                    | "physics_ragdoll_npc_hitstop" =>
                        gv.as_f64().is_some_and(|n| (0.0..=2.0).contains(&n)),
                    "physics_ragdoll_disable_finishers" =>
                        gv.as_u64().is_some_and(|n| n <= 2)
                            || gv.as_str().is_some_and(|s| matches!(s, "off" | "fatal_groggy" | "lethal_assassination")),
                    "physics_ragdoll_finisher_hp_thresh" => gv.as_f64().is_some_and(|n| (0.0..=0.5).contains(&n)),
                    "physics_ragdoll_player_atk_speed" => gv.as_f64().is_some_and(|n| (0.5..=3.0).contains(&n)),
                    "physics_ragdoll_player_rec_speed" => gv.as_f64().is_some_and(|n| (1.0..=3.0).contains(&n)),
                    "physics_ragdoll_npc_react_speed" => gv.as_f64().is_some_and(|n| (1.0..=4.0).contains(&n)),
                    "physics_ragdoll_impulse_mode" =>
                        gv.as_u64().is_some_and(|n| n <= 2)
                            || gv.as_str().is_some_and(|s| matches!(s, "directional" | "limb_whip" | "spinless")),
                    "physics_ragdoll_dir_falloff" | "physics_ragdoll_point_falloff" =>
                        gv.as_f64().is_some_and(|n| (n - -1.0).abs() <= 1e-4 || (0.0..=1.0).contains(&n)),
                    "physics_ragdoll_bowling_thresh" => gv.as_f64().is_some_and(|n| (0.0..=30.0).contains(&n)),
                    "physics_corpse_lifetime_sec" => gv.as_f64().is_some_and(|n| (1.0..=3600.0).contains(&n)),
                    "physics_max_dead_bodies" => gv.as_u64().is_some_and(|n| (5..=500).contains(&n)),
                    _ => false,
                };
                if !valid {
                    warnings.push(format!("[Warn] tweaks.json: gameplay key {gk:?} has unsupported key or out-of-range value"));
                }
            }
        } else {
            warnings.push("[Warn] tweaks.json: 'gameplay' must be an object".into());
        }
    }
    if let Some(cam) = obj.get("camera") {
        if let Some(map) = cam.as_object() {
            for (ck, cv) in map {
                if ck == "note" { continue; }
                let valid = match ck.as_str() {
                    "distance_scale" => cv.as_f64().is_some_and(|n| (0.25..=4.0).contains(&n)),
                    "offset_x" | "offset_y" => cv.as_f64().is_some_and(|n| (-3.0..=3.0).contains(&n)),
                    "offset_z" => cv.as_f64().is_some_and(|n| (-5.0..=5.0).contains(&n)),
                    "yaw_speed" | "pitch_speed" | "turn_speed" => cv.as_f64().is_some_and(|n| (0.1..=5.0).contains(&n)),
                    "input_damping" => cv.as_f64().is_some_and(|n| (0.0..=1.0).contains(&n)),
                    "pivot_smoothing" => cv.as_f64().is_some_and(|n| (0.0..=100.0).contains(&n)),
                    "sway_scale" => cv.as_f64().is_some_and(|n| (0.0..=3.0).contains(&n)),
                    "pitch_zoom" | "camera_shake" => cv.is_boolean(),
                    "fov" => cv.as_f64().is_some_and(|n| (30.0..=140.0).contains(&n)),
                    "roll" => cv.as_f64().is_some_and(|n| (-180.0..=180.0).contains(&n)),
                    _ => false,
                };
                if !valid {
                    warnings.push(format!("[Warn] tweaks.json: camera key {ck:?} has unsupported key or out-of-range value"));
                }
            }
        } else {
            warnings.push("[Warn] tweaks.json: 'camera' must be an object".into());
        }
    }
    if let Some(pad) = obj.get("gamepad") {
        if let Some(map) = pad.as_object() {
            for (pk, pv) in map {
                if pk == "note" { continue; }
                let valid = match pk.as_str() {
                    "sensitivity" | "sensitivity_x" | "sensitivity_y" => pv.as_f64().is_some_and(|n| (0.1..=5.0).contains(&n)),
                    "inner_deadzone" => pv.as_f64().is_some_and(|n| (0.0..=0.6).contains(&n)),
                    "outer_deadzone" => pv.as_f64().is_some_and(|n| (0.0..=0.5).contains(&n)),
                    "curve" => pv.as_f64().is_some_and(|n| (0.25..=4.0).contains(&n)),
                    _ => false,
                };
                if !valid {
                    warnings.push(format!("[Warn] tweaks.json: gamepad key {pk:?} has unsupported key or out-of-range value"));
                }
            }
        } else {
            warnings.push("[Warn] tweaks.json: 'gamepad' must be an object".into());
        }
    }
    if let Some(hud) = obj.get("hud") {
        if let Some(map) = hud.as_object() {
            for (hk, hv) in map {
                if hk == "note" { continue; }
                let valid = match hk.as_str() {
                    "letterbox" => hv.is_boolean(),
                    "letterbox_scale" => hv.as_f64().is_some_and(|n| (0.0..=4.0).contains(&n)),
                    "hide_elements" | "show_elements" => hv
                        .as_array()
                        .is_some_and(|arr| arr.iter().all(|v| v.as_str().is_some_and(|s| !s.trim().is_empty()))),
                    _ => false,
                };
                if !valid {
                    warnings.push(format!("[Warn] tweaks.json: hud key {hk:?} has unsupported key or out-of-range value"));
                }
            }
        } else {
            warnings.push("[Warn] tweaks.json: 'hud' must be an object".into());
        }
    }
    if let Some(blood) = obj.get("blood") {
        if let Some(map) = blood.as_object() {
            for (bk, bv) in map {
                if bk == "note" { continue; }
                let valid = match bk.as_str() {
                    "decal_lifetime_scale" | "splatter_lifetime_scale" | "wetness_duration_scale" => bv.as_f64().is_some_and(|n| (0.05..=100.0).contains(&n)),
                    "decal_fade_scale" | "droplet_count_scale" => bv.as_f64().is_some_and(|n| (0.05..=20.0).contains(&n)),
                    "spray_velocity_scale" => bv.as_f64().is_some_and(|n| (0.0..=20.0).contains(&n)),
                    "gravity_scale" => bv.as_f64().is_some_and(|n| (-5.0..=10.0).contains(&n)),
                    "sim_speed_scale" => bv.as_f64().is_some_and(|n| (0.05..=10.0).contains(&n)),
                    "opacity_scale" => bv.as_f64().is_some_and(|n| (0.0..=10.0).contains(&n)),
                    "splatter_scale" | "pool_scale" => bv.as_f64().is_some_and(|n| (0.05..=10.0).contains(&n)),
                    "pool_lifetime_scale" | "pool_lifetime" => bv.as_f64().is_some_and(|n| (0.1..=30.0).contains(&n)),
                    "max_body_decals" => bv.as_u64().is_some_and(|n| (6..=32).contains(&n)),
                    "multi_hit_blood_count" => bv.as_u64().is_some_and(|n| (1..=5).contains(&n)),
                    "max_spawned_blood_pools" => bv.as_u64().is_some_and(|n| (32..=256).contains(&n)),
                    "spawned_blood_scale" => bv.as_f64().is_some_and(|n| (0.15..=2.5).contains(&n)),
                    "weapon_blood_lifetime_scale" => bv.as_f64().is_some_and(|n| (0.5..=10.0).contains(&n)),
                    "weapon_blood_opacity_scale" => bv.as_f64().is_some_and(|n| (0.5..=3.0).contains(&n)),
                    "player_spatter_intensity" => bv.as_f64().is_some_and(|n| (0.2..=3.0).contains(&n)),
                    "player_blood_duration_sec" => bv.as_f64().is_some_and(|n| (15.0..=300.0).contains(&n)),
                    "player_only" | "npc_only" | "decal_all_surfaces" | "crisp_blood_decals"
                    | "unlimited_blood_pools" | "player_attacker_spatter" | "spawn_hit_blood_pools"
                    | "corpse_bleed_pools" | "arterial_spray_bursts" | "bloody_footprints" => bv.is_boolean(),
                    "blood_tint_r" | "blood_tint_g" | "blood_tint_b" =>
                        bv.as_f64().is_some_and(|n| (n - -1.0).abs() <= 1e-4 || (0.05..=2.0).contains(&n)),
                    "body_wet_gloss" | "body_slope_sharpness" =>
                        bv.as_f64().is_some_and(|n| (n - -1.0).abs() <= 1e-4 || (0.0..=1.0).contains(&n)),
                    "body_stain_opacity" =>
                        bv.as_f64().is_some_and(|n| (n - -1.0).abs() <= 1e-4 || (0.2..=2.5).contains(&n)),
                    "body_blood_scale" => bv.as_f64().is_some_and(|n| (0.25..=3.0).contains(&n)),
                    _ => false,
                };
                if !valid {
                    warnings.push(format!("[Warn] tweaks.json: blood key {bk:?} has unsupported key or out-of-range value"));
                }
            }
        } else {
            warnings.push("[Warn] tweaks.json: 'blood' must be an object".into());
        }
    }
    if let Some(phys) = obj.get("physics") {
        if let Some(map) = phys.as_object() {
            for (pk, pv) in map {
                if pk == "note" { continue; }
                if pk == "ragdoll" {
                    if let Some(rmap) = pv.as_object() {
                        for (rk, rv) in rmap {
                            if rk == "note" { continue; }
                            let rvalid = match rk.as_str() {
                                "impulse_scale" | "horizontal_scale" => rv.as_f64().is_some_and(|n| (0.0..=10.0).contains(&n)),
                                "upward_lift" => rv.as_f64().is_some_and(|n| (-20.0..=25.0).contains(&n)),
                                "velocity_scale" | "motor_tau_scale" | "motor_damping_scale"
                                | "motor_max_force_scale" | "hierarchy_gain_scale" =>
                                    rv.as_f64().is_some_and(|n| (0.0..=5.0).contains(&n)),
                                "transition_scale" => rv.as_f64().is_some_and(|n| (0.1..=5.0).contains(&n)),
                                "corpse_lifetime_sec" => rv.as_f64().is_some_and(|n| (1.0..=3600.0).contains(&n)),
                                "max_dead_bodies" => rv.as_u64().is_some_and(|n| (5..=500).contains(&n)),
                                "instant_free_fall" | "never_freeze" | "unclamp_speed"
                                | "frame0_death_ragdoll" | "no_kill_animations" | "bypass_fatal_bleedout"
                                | "hit_flinch_enabled" | "heavy_hit_trips" | "sprint_bump_trips"
                                | "suppress_combat_camera_lock" | "suppress_forced_attack_rotation"
                                | "corpse_piling" | "debris_hits_ragdolls" | "debris_hits_npcs"
                                | "corpses_hit_npcs" => rv.is_boolean(),
                                "motor_stiffness" | "hit_flinch_stiffness" | "heavy_hit_chance"
                                | "hit_reaction_duration_scale" | "attack_cancel_window_scale" =>
                                    rv.as_f64().is_some_and(|n| (0.0..=1.0).contains(&n)),
                                "death_launch_scale" => rv.as_f64().is_some_and(|n| (0.0..=50.0).contains(&n)),
                                "gravity_factor" => rv.as_f64().is_some_and(|n| (-5.0..=10.0).contains(&n)),
                                "linear_damping" | "angular_damping" => rv.as_f64().is_some_and(|n| (-1.0..=50.0).contains(&n)),
                                "suppress_kill_slowmo" | "suppress_finisher_camera" =>
                                    rv.as_u64().is_some_and(|n| n <= 2)
                                        || rv.as_str().is_some_and(|s| matches!(s, "off" | "kills_only" | "all_combat")),
                                "reduce_hit_reactions" =>
                                    rv.as_u64().is_some_and(|n| n <= 3)
                                        || rv.as_str().is_some_and(|s| matches!(s, "off" | "reduce_pushback" | "suppress_all" | "full_strip" | "full_server_and_anim_strip")),
                                "disable_finisher_grabs" =>
                                    rv.as_u64().is_some_and(|n| n <= 2)
                                        || rv.as_str().is_some_and(|s| matches!(s, "off" | "fatal_groggy" | "lethal_assassination")),
                                "finisher_hp_threshold" => rv.as_f64().is_some_and(|n| (0.0..=0.5).contains(&n)),
                                "hit_pushback_scale" | "player_hitstop_scale" | "npc_hitstop_scale" =>
                                    rv.as_f64().is_some_and(|n| (0.0..=2.0).contains(&n)),
                                "player_attack_anim_speed" => rv.as_f64().is_some_and(|n| (0.5..=3.0).contains(&n)),
                                "player_recovery_speed" => rv.as_f64().is_some_and(|n| (1.0..=3.0).contains(&n)),
                                "npc_hit_reaction_speed" => rv.as_f64().is_some_and(|n| (1.0..=4.0).contains(&n)),
                                "impulse_mode" =>
                                    rv.as_u64().is_some_and(|n| n <= 2)
                                        || rv.as_str().is_some_and(|s| matches!(s, "directional" | "limb_whip" | "spinless")),
                                "directional_falloff" | "point_falloff" =>
                                    rv.as_f64().is_some_and(|n| (n - -1.0).abs() <= 1e-4 || (0.0..=1.0).contains(&n)),
                                "bowling_trip_threshold" | "heavy_hit_impulse" | "sprint_bump_impulse" =>
                                    rv.as_f64().is_some_and(|n| (0.0..=30.0).contains(&n)),
                                "hit_flinch_preset" => rv.as_u64().is_some_and(|n| n <= 16) || rv.is_string(),
                                "hit_flinch_duration" => rv.as_f64().is_some_and(|n| (0.05..=3.0).contains(&n)),
                                "hit_flinch_impulse" => rv.as_f64().is_some_and(|n| (0.0..=25.0).contains(&n)),
                                "hit_flinch_cooldown" => rv.as_f64().is_some_and(|n| (0.05..=10.0).contains(&n)),
                                "heavy_hit_min_damage" => rv.as_f64().is_some_and(|n| (1.0..=100000.0).contains(&n)),
                                "heavy_hit_cooldown" | "sprint_bump_cooldown" => rv.as_f64().is_some_and(|n| (0.2..=30.0).contains(&n)),
                                "sprint_bump_target" =>
                                    rv.as_u64().is_some_and(|n| n <= 1)
                                        || rv.as_str().is_some_and(|s| matches!(s, "enemies_only" | "all_npcs")),
                                "sprint_bump_min_speed" => rv.as_f64().is_some_and(|n| (1.0..=30.0).contains(&n)),
                                _ => false,
                            };
                            if !rvalid {
                                warnings.push(format!("[Warn] tweaks.json: physics.ragdoll key {rk:?} has unsupported key or out-of-range value"));
                            }
                        }
                    } else {
                        warnings.push("[Warn] tweaks.json: 'physics.ragdoll' must be an object".into());
                    }
                    continue;
                }
                let valid = match pk.as_str() {
                    "destruction_lifetime_scale" | "debris_fade_scale" => pv.as_f64().is_some_and(|n| (0.05..=100.0).contains(&n)),
                    "destruction_distance_scale" => pv.as_f64().is_some_and(|n| (0.1..=20.0).contains(&n)),
                    "destruction_max_pieces" => pv.as_u64().is_some_and(|n| (100..=10_000_000).contains(&n)),
                    "destruction_fragility" => pv.as_u64().is_some_and(|n| n <= 10),
                    "destruction_contact_break_scale" => pv.as_f64().is_some_and(|n| (0.05..=20.0).contains(&n)),
                    "destruction_debris_scatter_scale" => pv.as_f64().is_some_and(|n| (0.0..=10.0).contains(&n)),
                    "destruction_debris_gravity_factor" => pv.as_f64().is_some_and(|n| (-5.0..=10.0).contains(&n)),
                    "destruction_debris_linear_damping" | "destruction_debris_angular_damping" =>
                        pv.as_f64().is_some_and(|n| (-1.0..=50.0).contains(&n)),
                    "destruction_debris_mass" =>
                        pv.as_f64().is_some_and(|n| (n - -1.0).abs() <= 1e-4 || (0.5..=500.0).contains(&n)),
                    "destruction_damage_scale" => pv.as_f64().is_some_and(|n| (0.1..=100.0).contains(&n)),
                    "destruction_chain_reaction_scale" => pv.as_f64().is_some_and(|n| (0.1..=20.0).contains(&n)),
                    "destruction_debris_restitution" =>
                        pv.as_f64().is_some_and(|n| (n - -1.0).abs() <= 1e-4 || (0.0..=0.98).contains(&n)),
                    "destruction_debris_friction" =>
                        pv.as_f64().is_some_and(|n| (n - -1.0).abs() <= 1e-4 || (0.0..=4.0).contains(&n)),
                    "destruction_debris_max_linear_speed" | "destruction_debris_max_angular_speed" =>
                        pv.as_f64().is_some_and(|n| (n - -1.0).abs() <= 1e-4 || (1.0..=500.0).contains(&n)),
                    "destruction_debris_density" =>
                        pv.as_f64().is_some_and(|n| (n - -1.0).abs() <= 1e-4 || (0.01..=100.0).contains(&n)),
                    "destruction_unlock_disabled" | "unlock_disabled_destructibles" =>
                        pv.as_u64().is_some_and(|n| n <= 2)
                            || pv.as_str().is_some_and(|s| matches!(s, "off" | "safe_world_props" | "all_fractured_sandbox")),
                    "air_density" =>
                        pv.as_f64().is_some_and(|n| (n - -1.0).abs() <= 1e-4 || (0.0..=20.0).contains(&n)),
                    "world_gravity_scale" => pv.as_f64().is_some_and(|n| (0.0..=5.0).contains(&n)),
                    "destruction_persistent" | "destruction_full_physics_debris" | "destruction_easy_shatter"
                    | "destruction_one_hit_destroy" | "destruction_debris_no_cull"
                    | "npc_collision" | "ragdoll_instant_free_fall" | "ragdoll_never_freeze" | "ragdoll_unclamp_speed" => pv.is_boolean(),
                    "ragdoll_impulse_scale" | "ragdoll_horizontal_scale" => pv.as_f64().is_some_and(|n| (0.0..=10.0).contains(&n)),
                    "ragdoll_death_launch_scale" => pv.as_f64().is_some_and(|n| (0.0..=50.0).contains(&n)),
                    "ragdoll_gravity_factor" => pv.as_f64().is_some_and(|n| (-5.0..=10.0).contains(&n)),
                    "ragdoll_linear_damping" | "ragdoll_angular_damping" => pv.as_f64().is_some_and(|n| (-1.0..=50.0).contains(&n)),
                    "ragdoll_upward_lift" => pv.as_f64().is_some_and(|n| (-20.0..=25.0).contains(&n)),
                    "ragdoll_velocity_scale" => pv.as_f64().is_some_and(|n| (0.0..=5.0).contains(&n)),
                    "ragdoll_transition_scale" => pv.as_f64().is_some_and(|n| (0.1..=5.0).contains(&n)),
                    "ragdoll_motor_stiffness" => pv.as_f64().is_some_and(|n| (0.0..=1.0).contains(&n)),
                    "corpse_lifetime_sec" => pv.as_f64().is_some_and(|n| (1.0..=3600.0).contains(&n)),
                    "max_dead_bodies" => pv.as_u64().is_some_and(|n| (5..=500).contains(&n)),
                    _ => false,
                };
                if !valid {
                    warnings.push(format!("[Warn] tweaks.json: physics key {pk:?} has unsupported key or out-of-range value"));
                }
            }
        } else {
            warnings.push("[Warn] tweaks.json: 'physics' must be an object".into());
        }
    }
    if let Some(hooks) = obj.get("hooks") {
        if let Some(arr) = hooks.as_array() {
            if arr.len() > 32 {
                warnings.push("[Warn] tweaks.json: 'hooks' exceeds 32 entries".into());
            }
            for (idx, h) in arr.iter().enumerate() {
                let Some(hobj) = h.as_object() else {
                    warnings.push(format!("[Warn] tweaks.json: hooks[{idx}] must be an object"));
                    continue;
                };
                let ch = hobj.get("channel").and_then(|x| x.as_str()).unwrap_or("");
                if !matches!(
                    ch,
                    "on_damage" | "on_stamina_cost" | "on_mp_cost" | "on_shop_price" | "on_craft_cost"
                    | "on_gather_mult" | "on_parry_window" | "on_move_speed" | "on_jump_scale"
                    | "on_skill_xp" | "on_durability_wear" | "on_item_cooldown" | "on_loot_drop"
                    | "on_catch_quantity" | "on_trap_chance" | "on_parry_range" | "on_wind"
                    | "on_conquest_gauge" | "on_boss_rush_limit" | "on_camera_distance"
                    | "on_camera_turn_speed" | "on_gamepad_sensitivity"
                    | "on_blood_decal_lifetime" | "on_blood_splatter_scale" | "on_destruction_lifetime"
                ) {
                    warnings.push(format!("[Warn] tweaks.json: hooks[{idx}] unknown channel {ch:?}"));
                }
                for (fk, fv) in hobj {
                    if fk == "channel" || fk == "note" { continue; }
                    let valid = match fk.as_str() {
                        "target" => ch == "on_damage" && fv.as_str().is_some_and(|s| s == "dealt" || s == "taken"),
                        "priority" => fv.as_i64().is_some_and(|n| (-1000..=1000).contains(&n)),
                        "mult" => fv.as_f64().is_some_and(|n| (0.0..=100.0).contains(&n)),
                        "add" => fv.as_f64().is_some_and(|n| (-1000.0..=1000.0).contains(&n)),
                        "enabled" => fv.is_boolean(),
                        _ => false,
                    };
                    if !valid {
                        warnings.push(format!("[Warn] tweaks.json: hooks[{idx}] invalid field {fk:?}"));
                    }
                }
            }
        } else {
            warnings.push("[Warn] tweaks.json: 'hooks' must be an array".into());
        }
    }
}

pub fn export_mod_zip(cat: &Catalog, source_dir: &Path, out_zip: &Path) -> Result<ExportOutcome> {
    export_mod_zip_with_layout(cat, source_dir, out_zip, ExportLayout::Bin64Root)
}

pub fn export_mod_zip_with_layout(
    cat: &Catalog,
    source_dir: &Path,
    out_zip: &Path,
    layout: ExportLayout,
) -> Result<ExportOutcome> {
    if !source_dir.join("script.json").is_file() {
        return Err(Error::new("source folder has no script.json"));
    }
    let id = source_dir
        .file_name()
        .and_then(|s| s.to_str())
        .unwrap_or("")
        .trim()
        .to_string();
    if !valid_script_id(&id) {
        return Err(Error::new(format!(
            "script folder name {id:?} must use 1..64 ASCII letters, digits, _ or -"
        )));
    }
    let (name, version, lua_api, changes, native) = manifest_summary(source_dir, &id)
        .ok_or_else(|| Error::new("script.json is missing required name/version fields"))?;
    let report = check::run(cat, source_dir)?;
    let mut warnings: Vec<String> = report
        .items
        .iter()
        .filter(|i| matches!(i.state, State::Fail | State::Warn))
        .map(|i| format!("[{:?}] {}: {}", i.state, i.title, i.detail))
        .collect();
    validate_tweaks_file(source_dir, &mut warnings);

    let mut author = String::new();
    let mut requires: Vec<String> = Vec::new();
    let mut uses_ui = false;
    if let Ok(sj_raw) = fs::read_to_string(source_dir.join("script.json")) {
        if let Ok(sj) = serde_json::from_str::<Value>(&sj_raw) {
            if let Some(a) = sj.get("author").and_then(|x| x.as_str()) {
                author = a.trim().to_string();
            }
            if let Some(uarr) = sj.get("uses").and_then(|x| x.as_array()) {
                uses_ui = uarr.iter().any(|u| u.as_str() == Some("ui"));
            }
            if let Some(arr) = sj.get("requires").and_then(|x| x.as_array()) {
                for dep in arr {
                    if let Some(ds) = dep.as_str() {
                        if !valid_script_id(ds) {
                            warnings.push(format!("[Warn] script.json requires: invalid mod id {ds:?}"));
                        } else {
                            requires.push(ds.to_string());
                        }
                    }
                }
            }
        }
    }

    let root_prefix = match layout {
        ExportLayout::Bin64Root => format!("bin64/BSX/scripts/{id}"),
        ExportLayout::BsxScripts => format!("BSX/scripts/{id}"),
    };
    let layout_str = match layout {
        ExportLayout::Bin64Root => "bin64_root".to_string(),
        ExportLayout::BsxScripts => "bsx_scripts".to_string(),
    };

    let mut rels = Vec::new();
    collect_files_with_bundled_data(source_dir, &mut rels)?;
    let mut entries: Vec<(String, Vec<u8>)> = Vec::new();
    let mut has_install_doc = false;
    for rel in rels {
        let lower = rel.to_ascii_lowercase();
        if lower.ends_with(".zip") || lower.ends_with(".tmp") {
            continue;
        }
        if lower == "install.txt" {
            has_install_doc = true;
        }
        let bytes = fs::read(source_dir.join(&rel))?;
        if lower.ends_with(".lua") {
            let txt = String::from_utf8_lossy(&bytes);
            if txt.contains("bsx.ui") || txt.contains("bsx.draw") {
                uses_ui = true;
            }
        }
        entries.push((format!("{root_prefix}/{rel}"), bytes));
    }

    let caps_desc = match (changes, native) {
        (_, true) => "Native + Changes (manual approval in BSX.Lua.dll.ini)",
        (true, false) => "Changes (1-click approval & enable in BSX Overlay or CDAL Studio)",
        (false, false) => "Read-only / Safe tier (no extra INI approval needed)",
    };

    if !has_install_doc {
        let mut txt = format!(
            "{name} v{version} (BSX Lua API {lua_api})\n==========================================\n\n"
        );
        txt.push_str(&format!("{}\n\n", report.mod_page_line));
        txt.push_str("Install (Vortex / MO2 or manual):\n");
        if matches!(layout, ExportLayout::Bin64Root) {
            txt.push_str("1. Install CDAL and BSX into Crimson Desert\\bin64.\n");
            txt.push_str("2. Install this archive via Vortex / MO2 (set game root if asked so bin64\\ aligns with Crimson Desert\\bin64), or extract bin64\\ into your game folder.\n");
        } else {
            txt.push_str("1. Install CDAL and BSX into Crimson Desert\\bin64.\n");
            txt.push_str(&format!("2. Copy BSX\\scripts\\{id} into Crimson Desert\\bin64\\BSX\\scripts\\{id}.\n"));
        }
        if !requires.is_empty() {
            txt.push_str(&format!("Required script dependencies: {}\n", requires.join(", ")));
        }
        if uses_ui {
            txt.push_str("UI / Overlay: set [Overlay] Enabled=1 in BSX\\plugins\\BSX.Overlay.dll.ini (or enable Overlay in CDAL Studio -> Set up).\n");
        }
        if changes && !native {
            txt.push_str("3. Launch the game and press F10 to open BSX Overlay -> click 'Approve & Enable' (or use CDAL Studio Deploy & Approve).\n");
        } else if native {
            txt.push_str(&format!("3. Native tier: approve {id} manually in BSX\\plugins\\BSX.Lua.dll.ini ([Native] / [Native.SHA256]).\n"));
        }
        entries.push((format!("{root_prefix}/INSTALL.txt"), txt.into_bytes()));
    }

    let reqs_line = if requires.is_empty() {
        String::new()
    } else {
        format!("\n- Required BSX scripts: `{}`", requires.join("`, `"))
    };
    let reqs_bb = if requires.is_empty() {
        String::new()
    } else {
        format!("\n[*] Required BSX scripts: [b]{}[/b]", requires.join(", "))
    };
    let overlay_line = if uses_ui {
        "\n- **BSX Overlay**: make sure `[Overlay] Enabled=1` is enabled in `BSX\\plugins\\BSX.Overlay.dll.ini`"
    } else {
        ""
    };
    let overlay_bb = if uses_ui {
        "\n[*] [b]BSX Overlay[/b]: ensure [code][Overlay] Enabled=1[/code] in [code]BSX\\plugins\\BSX.Overlay.dll.ini[/code]"
    } else {
        ""
    };
    let author_line = if author.is_empty() { String::new() } else { format!(" by {author}") };

    let nexus_bbcode = format!(
        "[size=4][b]{name} v{version}[/b]{author_line}[/size]\n\n\
         [b]Requirements[/b]\n\
         [list]\n\
         [*] {req}\n\
         [*] [b]BSX Lua API {lua_api}[/b]: {caps}{overlay_bb}{reqs_bb}\n\
         [/list]\n\n\
         [b]Installation[/b]\n\
         [list=1]\n\
         [*] Install CDAL + BSX into [code]Crimson Desert\\bin64[/code].\n\
         [*] Install this archive with Vortex/MO2 or extract it so files land in [code]Crimson Desert\\bin64\\BSX\\scripts\\{id}[/code].\n\
         {step3}\
         [/list]",
        req = report.mod_page_line,
        caps = caps_desc,
        step3 = if changes && !native {
            "[*] Launch the game, open BSX Overlay ([code]F10[/code]), and click [b]Approve & Enable[/b].\n"
        } else if native {
            "[*] Native script: add SHA-256 approval under [code][Native][/code] in [code]BSX\\plugins\\BSX.Lua.dll.ini[/code].\n"
        } else {
            ""
        }
    );

    let nexus_markdown = format!(
        "## {name} v{version}{author_line}\n\n\
         ### Requirements\n\
         - {req}\n\
         - **BSX Lua API {lua_api}**: {caps}{overlay_line}{reqs_line}\n\n\
         ### Installation\n\
         1. Install CDAL + BSX into `Crimson Desert\\bin64`.\n\
         2. Install this archive with Vortex/MO2 or extract it so files land in `Crimson Desert\\bin64\\BSX\\scripts\\{id}`.\n\
         {step3}",
        req = report.mod_page_line,
        caps = caps_desc,
        step3 = if changes && !native {
            "3. Launch the game, open BSX Overlay (`F10`), and click **Approve & Enable**.\n"
        } else if native {
            "3. Native script: add SHA-256 approval under `[Native]` in `BSX\\plugins\\BSX.Lua.dll.ini`.\n"
        } else {
            ""
        }
    );

    let enroll_command = format!(
        "cdal-studio enroll \"{}\" --name \"{}\" --author \"{}\"",
        source_dir.display(),
        name.replace('"', ""),
        if author.is_empty() { "YourHandle".into() } else { author.replace('"', "") }
    );

    let packed = entries.len();
    let bytes = write_zip_bundle(out_zip, &entries)?;
    Ok(ExportOutcome {
        zip_path: out_zip.display().to_string(),
        script_id: id,
        files_packed: packed,
        bytes,
        layout: layout_str,
        warnings,
        nexus_bbcode,
        nexus_markdown,
        enroll_command,
    })
}

pub fn find_types_lua(sdk: Option<&Path>) -> Option<PathBuf> {
    let mut candidates: Vec<PathBuf> = Vec::new();
    if let Some(s) = sdk {
        candidates.push(s.join("bsx").join("lua").join("types").join("bsx.lua"));
        candidates.push(s.join("lua").join("types").join("bsx.lua"));
    }
    if let Ok(exe) = std::env::current_exe() {
        if let Some(dir) = exe.parent() {
            candidates.push(dir.join("resources").join("bsx").join("lua").join("types").join("bsx.lua"));
            candidates.push(dir.join("bsx").join("lua").join("types").join("bsx.lua"));
            for anc in dir.ancestors().take(4) {
                candidates.push(anc.join("bsx").join("lua").join("types").join("bsx.lua"));
            }
        }
    }
    if let Ok(cwd) = std::env::current_dir() {
        for anc in cwd.ancestors().take(4) {
            candidates.push(anc.join("bsx").join("lua").join("types").join("bsx.lua"));
        }
    }
    #[cfg(debug_assertions)]
    {
        let repo_root = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../..");
        candidates.push(repo_root.join("bsx").join("lua").join("types").join("bsx.lua"));
    }
    candidates.into_iter().find(|p| p.is_file())
}

pub fn write_luarc_for_project(source_dir: &Path, sdk: Option<&Path>) -> Result<(PathBuf, Option<PathBuf>)> {
    if !source_dir.is_dir() {
        return Err(Error::new(format!("{} is not a folder", source_dir.display())));
    }
    let types_file = find_types_lua(sdk);
    let types_dir = types_file.as_ref().and_then(|p| p.parent().map(Path::to_path_buf));
    let luarc_path = source_dir.join(".luarc.json");
    let mut libs: Vec<String> = Vec::new();
    if let Some(ref td) = types_dir {
        libs.push(td.display().to_string());
    }
    let obj = serde_json::json!({
        "$schema": "https://raw.githubusercontent.com/LuaLS/vscode-lua/master/setting/schema.json",
        "runtime.version": "LuaJIT",
        "workspace.library": libs,
        "workspace.checkThirdParty": false,
        "diagnostics.globals": ["bsx", "game", "cdal", "config", "mem"],
    });
    let pretty = serde_json::to_string_pretty(&obj).map_err(|e| Error::new(e.to_string()))?;
    fs::write(&luarc_path, format!("{pretty}\n"))?;
    Ok((luarc_path, types_dir))
}

pub fn open_in_vscode(source_dir: &Path, sdk: Option<&Path>) -> Result<VscodeOutcome> {
    let (luarc_path, types_dir) = write_luarc_for_project(source_dir, sdk)?;
    let launched = {
        let mut cmd = match crate::workcopy::find_agent("code") {
            Some(exe) => Command::new(exe),
            None => Command::new("code"),
        };
        cmd.arg(source_dir);
        #[cfg(windows)]
        {
            use std::os::windows::process::CommandExt;
            cmd.creation_flags(0x0800_0000);
        }
        cmd.spawn().is_ok()
    };
    Ok(VscodeOutcome {
        luarc_path: luarc_path.display().to_string(),
        types_dir: types_dir.map(|p| p.display().to_string()),
        launched,
    })
}

fn read_u16_le(b: &[u8], off: usize) -> Result<u16> {
    b.get(off..off + 2)
        .map(|s| u16::from_le_bytes([s[0], s[1]]))
        .ok_or_else(|| Error::new("truncated ZIP integer"))
}

fn read_u32_le(b: &[u8], off: usize) -> Result<u32> {
    b.get(off..off + 4)
        .map(|s| u32::from_le_bytes([s[0], s[1], s[2], s[3]]))
        .ok_or_else(|| Error::new("truncated ZIP integer"))
}

fn sanitize_zip_parts(raw_name: &str) -> Result<Option<Vec<String>>> {
    if raw_name.ends_with('/') || raw_name.ends_with('\\') {
        return Ok(None);
    }
    let norm = raw_name.replace('\\', "/");
    if norm.starts_with('/') || norm.contains(':') {
        return Err(Error::new(format!("unsafe ZIP entry path {raw_name:?}")));
    }
    let mut parts = Vec::new();
    for seg in norm.split('/') {
        if seg.is_empty() || seg == "." {
            continue;
        }
        if seg == ".." || seg.contains('\0') {
            return Err(Error::new(format!("unsafe ZIP entry path {raw_name:?}")));
        }
        parts.push(seg.to_string());
    }
    if parts.is_empty() {
        Ok(None)
    } else {
        Ok(Some(parts))
    }
}

pub(crate) fn read_zip_entries(raw: &[u8]) -> Result<Vec<(Vec<String>, Vec<u8>)>> {
    read_zip_entries_matching(raw, |_| true)
}

pub(crate) fn read_zip_entries_matching(
    raw: &[u8],
    keep: impl Fn(&[String]) -> bool,
) -> Result<Vec<(Vec<String>, Vec<u8>)>> {
    use std::io::Read;
    const MAX_ENTRIES: usize = 256;
    const MAX_TOTAL_BYTES: usize = 32 * 1024 * 1024;

    if raw.len() < 22 {
        return Err(Error::new("file is too small to be a valid ZIP archive"));
    }
    let search_start = raw.len().saturating_sub(65536 + 22);
    let eocd_off = (search_start..=raw.len() - 22)
        .rev()
        .find(|&i| raw[i..i + 4] == [0x50, 0x4B, 0x05, 0x06])
        .ok_or_else(|| Error::new("ZIP end-of-central-directory signature not found"))?;
    let total_entries = read_u16_le(raw, eocd_off + 10)? as usize;
    let cd_size = read_u32_le(raw, eocd_off + 12)? as usize;
    let cd_off = read_u32_le(raw, eocd_off + 16)? as usize;
    if total_entries > MAX_ENTRIES {
        return Err(Error::new("ZIP contains too many entries (> 256)"));
    }
    if cd_off.checked_add(cd_size).is_none_or(|end| end > eocd_off) {
        return Err(Error::new("ZIP central directory extends past EOF"));
    }

    let mut pos = cd_off;
    let mut out = Vec::with_capacity(total_entries);
    let mut total_unpacked = 0usize;
    for _ in 0..total_entries {
        if pos + 46 > cd_off + cd_size || raw[pos..pos + 4] != [0x50, 0x4B, 0x01, 0x02] {
            return Err(Error::new("invalid ZIP central directory entry"));
        }
        let flags = read_u16_le(raw, pos + 8)?;
        if (flags & 1) != 0 {
            return Err(Error::new("encrypted ZIP entries are not supported"));
        }
        let method = read_u16_le(raw, pos + 10)?;
        let expected_crc = read_u32_le(raw, pos + 16)?;
        let comp_size = read_u32_le(raw, pos + 20)? as usize;
        let uncomp_size = read_u32_le(raw, pos + 24)? as usize;
        let name_len = read_u16_le(raw, pos + 28)? as usize;
        let extra_len = read_u16_le(raw, pos + 30)? as usize;
        let comment_len = read_u16_le(raw, pos + 32)? as usize;
        let local_off = read_u32_le(raw, pos + 42)? as usize;
        let name_end = pos + 46 + name_len;
        if name_end + extra_len + comment_len > cd_off + cd_size {
            return Err(Error::new("truncated ZIP central directory record"));
        }
        let name = String::from_utf8_lossy(&raw[pos + 46..name_end]).to_string();
        pos = name_end + extra_len + comment_len;

        let Some(parts) = sanitize_zip_parts(&name)? else {
            continue;
        };
        if !keep(&parts) {
            continue;
        }
        if uncomp_size > MAX_TOTAL_BYTES || total_unpacked + uncomp_size > MAX_TOTAL_BYTES {
            return Err(Error::new("ZIP extracted size exceeds 32 MiB limit"));
        }
        if local_off + 30 > cd_off || raw[local_off..local_off + 4] != [0x50, 0x4B, 0x03, 0x04] {
            return Err(Error::new(format!("invalid local file header for {name}")));
        }
        let lh_name_len = read_u16_le(raw, local_off + 26)? as usize;
        let lh_extra_len = read_u16_le(raw, local_off + 28)? as usize;
        let data_start = local_off + 30 + lh_name_len + lh_extra_len;
        let data_end = data_start
            .checked_add(comp_size)
            .ok_or_else(|| Error::new("ZIP size overflow"))?;
        if data_end > cd_off {
            return Err(Error::new(format!("truncated payload for {name}")));
        }
        let payload = &raw[data_start..data_end];
        let mut data = Vec::with_capacity(uncomp_size);
        match method {
            0 => data.extend_from_slice(payload),
            8 => {
                DeflateDecoder::new(payload)
                    .take((MAX_TOTAL_BYTES - total_unpacked + 1) as u64)
                    .read_to_end(&mut data)
                    .map_err(|e| Error::new(format!("failed to inflate {name}: {e}")))?;
            }
            m => return Err(Error::new(format!("unsupported ZIP compression method {m} for {name}"))),
        }
        let mut crc = Crc::new();
        crc.update(&data);
        if crc.sum() != expected_crc {
            return Err(Error::new(format!("CRC mismatch in ZIP entry {name}")));
        }
        total_unpacked += data.len();
        out.push((parts, data));
    }
    Ok(out)
}

pub fn import_mod_zip(zip_path: &Path, bin64: &Path) -> Result<ImportOutcome> {
    if !zip_path.is_file() {
        return Err(Error::new(format!("{} does not exist", zip_path.display())));
    }
    let raw = fs::read(zip_path)?;
    let entries = read_zip_entries(&raw)?;
    let manifest_pos = entries
        .iter()
        .filter(|(parts, _)| parts.last().is_some_and(|p| p.eq_ignore_ascii_case("script.json")))
        .min_by_key(|(parts, _)| parts.len())
        .map(|(parts, _)| parts[..parts.len() - 1].to_vec())
        .ok_or_else(|| Error::new("ZIP contains no BSX Lua script.json manifest"))?;

    let id = match manifest_pos.last() {
        Some(dir) => dir.clone(),
        None => {
            let stem = zip_path
                .file_stem()
                .and_then(|s| s.to_str())
                .unwrap_or("imported_mod");
            let s = slug(stem);
            if s.is_empty() { "imported_mod".into() } else { s }
        }
    };
    if !valid_script_id(&id) {
        return Err(Error::new(format!(
            "script folder name {id:?} inside ZIP must use 1..64 ASCII letters, digits, _ or -"
        )));
    }

    let prefix_len = manifest_pos.len();
    let mut staged: Vec<(PathBuf, Vec<u8>)> = Vec::new();
    for (parts, data) in entries {
        if parts.len() <= prefix_len || parts[..prefix_len] != manifest_pos[..] {
            continue;
        }
        let rel_parts = &parts[prefix_len..];
        let mut rel = PathBuf::new();
        for seg in rel_parts {
            rel.push(seg);
        }
        if let Some(ext) = rel.extension().and_then(|e| e.to_str()) {
            let lower = ext.to_ascii_lowercase();
            if matches!(lower.as_str(), "exe" | "dll" | "asi") {
                return Err(Error::new(format!(
                    "refusing executable file {} inside script ZIP",
                    rel.display()
                )));
            }
        }
        staged.push((rel, data));
    }
    if staged.is_empty() {
        return Err(Error::new("ZIP contained no files for the script"));
    }

    let bin64 = doctor::normalize_game_path(bin64);
    let target = bin64.join("BSX").join("scripts").join(&id);
    let stage_tmp = bin64.join("BSX").join("scripts").join(format!(".import-{id}-{}", std::process::id()));
    let _ = fs::remove_dir_all(&stage_tmp);
    fs::create_dir_all(&stage_tmp)?;
    for (rel, data) in &staged {
        let out = stage_tmp.join(rel);
        if let Some(p) = out.parent() {
            fs::create_dir_all(p)?;
        }
        fs::write(&out, data)?;
    }
    let Some((_, _, _, changes, native)) = manifest_summary(&stage_tmp, &id) else {
        let _ = fs::remove_dir_all(&stage_tmp);
        return Err(Error::new("script.json inside ZIP is missing required name/version fields"));
    };

    if target.exists() {
        fs::remove_dir_all(&target)?;
    }
    if let Some(parent) = target.parent() {
        fs::create_dir_all(parent)?;
    }
    fs::rename(&stage_tmp, &target)?;

    let needs_approval = changes || native;
    Ok(ImportOutcome {
        script_id: id,
        target_folder: target.display().to_string(),
        files_extracted: staged.len(),
        changes,
        native,
        needs_approval,
    })
}

/// Installs Studio's lightweight `lib/kit.lua` helper module into a script folder.
pub fn install_helper_kit(folder: &Path) -> Result<String> {
    if !folder.is_dir() {
        return Err(Error::new(format!("{} is not a folder", folder.display())));
    }
    let rel = PathBuf::from("lib").join("kit.lua");
    let dst = folder.join(&rel);
    if let Some(p) = dst.parent() {
        fs::create_dir_all(p)?;
    }
    fs::write(&dst, crate::scaffold::LUA_HELPER_KIT)?;
    Ok(rel.to_string_lossy().replace('\\', "/"))
}

/// Renders a focused engineering prompt so an AI coding agent can build or extend a BSX Lua script
/// directly in `folder` using CDAL Studio's MCP server, helper kit, and offline checks.
pub fn render_lua_agent_prompt(
    folder: &Path,
    goal: &str,
    sdk: Option<&Path>,
    game: Option<&Path>,
) -> String {
    let manifest = fs::read_to_string(folder.join("script.json")).unwrap_or_default();
    let files = list_files(folder).unwrap_or_default();
    let has_kit = folder.join("lib/kit.lua").is_file();
    let sdk_str = sdk
        .map(|p| p.display().to_string())
        .unwrap_or_else(|| "(configure SDK folder in CDAL Studio if needed)".into());
    let game_str = game
        .map(|p| p.display().to_string())
        .unwrap_or_else(|| "(configure game bin64 folder in CDAL Studio)".into());
    let goal_txt = goal.trim();
    let goal_section = if goal_txt.is_empty() {
        "Inspect this BSX Lua script and improve or extend it cleanly."
    } else {
        goal_txt
    };

    format!(
        "# BSX Lua Mod Task (Crimson Desert / CDAL Studio)\n\n\
         ## Goal\n{goal_section}\n\n\
         ## Workspace\n\
         - Script folder: `{}`\n\
         - CDAL SDK: `{sdk_str}`\n\
         - Game bin64: `{game_str}`\n\
         - Current files: {}\n\
         - Helper kit present (`lib/kit.lua`): {}\n\n\
         ## script.json\n```json\n{}\n```\n\n\
         ## Rules & Best Practices\n\
         1. Use `bsx/lua/types/bsx.lua` and Studio MCP tools (`list_bsx_lua_api`, `search_table`, `inspect_game`, `watch_events`, `check_script`, `test_script_offline`) instead of guessing API names or raw table rows.\n\
         2. Keep `main.lua` below 64 KiB (split helpers into `lib/*.lua` or `modules/*.lua` via `require(...)`; you can use `lib/kit.lua` for debounced `settings.ini`, `hud_draw` menu suppression, `enemies`, and `on_unload` cleanup).\n\
         3. Keep `script.json` accurate: declare only needed `uses` (`ui`, `player`, `snapshots`, `positions`, `world`, `inventory`, `definitions`, `combat`, `server_commands`), set `changes: true` if calling mutators, and keep `on_unload()` reverting any active `game.tweaks.*` / `game.gameplay.*` overrides.\n\
         4. Debounce `config.save()` on sliders (e.g. `kit.settings` or `bsx.every(350)`), guard UI/HUD overlays with `game.ui.state()` (`world_map_open`, `menu_open`, `in_cutscene`), and stay within `BSX.Lua.UI/5` (128 widgets/panel).\n\
         5. Avoid watchdog and catalog-cap pitfalls: gate `bsx.on(\"frame\", ...)` work on `world_ready`, use `os.clock()` instead of per-frame `bsx.system.info()`/`bsx.memory.info()`/`bsx.fs.*`, call `bsx.i18n.load()` once at module top level (not inside `language_changed`), and check `docs/pitfalls/README.md` before adding new host loops.\n\
         6. Never invent addresses or byte patterns. Verify with `check_script` and `test_script_offline` (or `cdal-studio check` / `bsx-lua-run --mock-world`) before finishing.\n",
        folder.display(),
        if files.is_empty() { "(none yet)".into() } else { files.join(", ") },
        if has_kit { "yes (use `local kit = require('lib.kit')`)" } else { "no (create or install via Studio `+ Helper Kit` if helpful)" },
        if manifest.trim().is_empty() { "{}" } else { manifest.trim() },
    )
}

pub fn deploy_preflight(source_dir: &Path, bin64: &Path) -> Result<PreflightReport> {
    let bin64 = doctor::normalize_game_path(bin64);
    let mut uses: Vec<String> = Vec::new();
    let mut manifest_changes = false;
    let sj_path = source_dir.join("script.json");
    if sj_path.is_file() {
        let raw = fs::read_to_string(&sj_path)?;
        if let Ok(v) = serde_json::from_str::<Value>(&raw) {
            manifest_changes = v.get("changes").and_then(|b| b.as_bool()).unwrap_or(false);
            if let Some(arr) = v.get("uses").and_then(|u| u.as_array()) {
                for item in arr {
                    if let Some(s) = item.as_str() {
                        uses.push(s.to_string());
                    }
                }
            }
        }
    }

    let mut rels = Vec::new();
    if source_dir.is_dir() {
        collect_files(source_dir, source_dir, &mut rels, true)?;
    }
    let mut lua_text = String::new();
    for rel in rels {
        if rel.to_ascii_lowercase().ends_with(".lua") {
            if let Ok(t) = fs::read_to_string(source_dir.join(&rel)) {
                lua_text.push_str(&t);
                lua_text.push('\n');
            }
        }
    }

    let need_snap = uses.iter().any(|u| u == "snapshots")
        || lua_text.contains("game.actors")
        || lua_text.contains("game.player_state")
        || lua_text.contains("game.stats.read")
        || lua_text.contains("game.position")
        || lua_text.contains("game.player_position")
        || lua_text.contains("game.in_cutscene")
        || lua_text.contains("game.world.target")
        || lua_text.contains("game.world.map_marker")
        || lua_text.contains("game.world.ground_height")
        || lua_text.contains("game.world.raycast")
        || lua_text.contains("game.world.map_zoom")
        || lua_text.contains("game.world.time")
        || lua_text.contains("game.weather.")
        || lua_text.contains("game.camera.pose")
        || lua_text.contains("game.camera.dof")
        || lua_text.contains("game.appearance.parts")
        || lua_text.contains("game.appearance.customization")
        || lua_text.contains("game.ui.observed_panels")
        || lua_text.contains("game.ui.state")
        || lua_text.contains("game.combat.")
        || lua_text.contains("game.categories.")
        || lua_text.contains("game.audio.")
        || lua_text.contains("game.render.")
        || lua_text.contains("game.buffs.")
        || lua_text.contains("game.quests.")
        || lua_text.contains("game.factions.")
        || lua_text.contains("game.tables.")
        || lua_text.contains("game.recipes.");

    let need_cmd = manifest_changes
        || source_dir.join("tweaks.json").is_file()
        || uses.iter().any(|u| u == "server_commands")
        || lua_text.contains("game.stats.add")
        || lua_text.contains("game.equipment.")
        || lua_text.contains("game.world.set_")
        || lua_text.contains("game.world.reset_")
        || lua_text.contains("game.world.teleport")
        || lua_text.contains("game.gameplay.set_")
        || lua_text.contains("game.movement.set_")
        || lua_text.contains("game.camera.set_")
        || lua_text.contains("game.appearance.set_")
        || lua_text.contains("game.appearance.clear_")
        || lua_text.contains("game.appearance.apply_preset")
        || lua_text.contains("game.hooks.add")
        || lua_text.contains("game.tweaks.set_")
        || lua_text.contains("game.tweaks.revert_")
        || lua_text.contains("game.input.set_capture")
        || lua_text.contains("game.ui.open_panel")
        || lua_text.contains("game.ui.close_panel")
        || lua_text.contains("game.ui.set_")
        || lua_text.contains("game.ui.add_class")
        || lua_text.contains("game.ui.remove_class")
        || lua_text.contains("game.ui.clear_hud_overrides")
        || lua_text.contains("game.camera.reset_rig")
        || lua_text.contains("game.input.set_gamepad_camera")
        || lua_text.contains("game.input.reset_gamepad_camera")
        || lua_text.contains("game.blood.set_")
        || lua_text.contains("game.blood.configure")
        || lua_text.contains("game.blood.reset")
        || lua_text.contains("game.blood.clear_spawned_blood")
        || lua_text.contains("game.blood.clean_player_blood")
        || lua_text.contains("game.physics.set_")
        || lua_text.contains("game.physics.reset")
        || lua_text.contains("game.physics.trigger_ragdoll")
        || lua_text.contains("game.physics.trigger_fall")
        || lua_text.contains("game.physics.apply_ragdoll_impulse")
        || lua_text.contains("game.physics.blast_ragdolls")
        || lua_text.contains("game.physics.wake_area")
        || lua_text.contains("game.physics.break_radius")
        || lua_text.contains("game.physics.blast_bodies")
        || lua_text.contains("game.physics.vortex_step")
        || lua_text.contains("game.physics.antigrav_pulse")
        || lua_text.contains("game.physics.apply_bone_impulse")
        || lua_text.contains("game.audio.play")
        || lua_text.contains("game.audio.stop")
        || lua_text.contains("game.render.set_")
        || lua_text.contains("game.render.reset_")
        || lua_text.contains("game.vfx.")
        || lua_text.contains("game.buffs.apply")
        || lua_text.contains("game.buffs.remove")
        || lua_text.contains("game.pet.")
        || lua_text.contains("game.vehicle.")
        || lua_text.contains("game.inventory.add")
        || lua_text.contains("game.inventory.remove");

    let need_overlay = uses.iter().any(|u| u == "ui") || lua_text.contains("bsx.ui") || lua_text.contains("bsx.draw");
    let need_cosave = lua_text.contains("bsx.save");
    let need_keys = uses.iter().any(|u| u == "key")
        || lua_text.contains("bsx.hotkey")
        || lua_text.contains("bsx.on(\"key\"")
        || lua_text.contains("bsx.on('key'");
    let need_gamepad = uses.iter().any(|u| u == "gamepad")
        || lua_text.contains("bsx.on(\"gamepad\"")
        || lua_text.contains("bsx.on('gamepad'");

    let mut wants: Vec<(&str, String)> = Vec::new();
    if need_cmd {
        wants.push(("Lua.ServerCommands", tr("Required for gameplay, world, camera, stats, and equipment changes", &[])));
    }
    if need_snap {
        wants.push(("Lua.SnapshotProvider", tr("Required for player, actor, target, raycast, and observer snapshots", &[])));
    }
    if need_overlay {
        wants.push(("Overlay.Enabled", tr("Required to draw bsx.ui panels, HUDs, and toasts in game", &[])));
    }
    if need_cosave {
        wants.push(("BSX.CoSave", tr("Required by bsx.save for per-save slot persistence", &[])));
    }
    if need_keys {
        wants.push(("BSX.Keys", tr("Required by bsx.hotkey keyboard listeners", &[])));
    }
    if need_gamepad {
        wants.push(("BSX.Gamepad", tr("Required for gamepad button events", &[])));
    }

    let cfg = bsx_config::read(&bin64);
    let mut items = Vec::new();
    let mut missing_count = 0usize;
    for (key, reason) in wants {
        if let Some(entry) = cfg.settings.iter().find(|s| s.key == key) {
            let ok = entry.value == "1";
            if !ok {
                missing_count += 1;
            }
            items.push(PreflightItem {
                key: entry.key.clone(),
                file: entry.file.clone(),
                section: entry.section.clone(),
                ini_key: entry.ini_key.clone(),
                wanted: "1".into(),
                current: entry.value.clone(),
                ok,
                reason,
            });
        }
    }
    Ok(PreflightReport {
        items,
        missing_count,
    })
}

pub fn find_lua_runner(sdk: Option<&Path>) -> Option<PathBuf> {
    let exe_name = if cfg!(windows) { "bsx-lua-run.exe" } else { "bsx-lua-run" };
    let mut candidates: Vec<PathBuf> = Vec::new();
    if let Some(s) = sdk {
        candidates.push(s.join("bsx").join("bin").join(exe_name));
        candidates.push(s.join("build").join("bsx").join("lua").join("Release").join(exe_name));
        candidates.push(s.join("tools").join(exe_name));
    }
    if let Ok(exe) = std::env::current_exe() {
        if let Some(dir) = exe.parent() {
            candidates.push(dir.join(exe_name));
            candidates.push(dir.join("resources").join("bsx").join("bin").join(exe_name));
            candidates.push(dir.join("bsx").join("bin").join(exe_name));
            for anc in dir.ancestors().take(4) {
                candidates.push(anc.join("build").join("bsx").join("lua").join("Release").join(exe_name));
                candidates.push(anc.join("build").join("bsx").join("lua").join("Debug").join(exe_name));
                candidates.push(anc.join("bsx").join("bin").join(exe_name));
            }
        }
    }
    if let Ok(cwd) = std::env::current_dir() {
        for anc in cwd.ancestors().take(4) {
            candidates.push(anc.join("build").join("bsx").join("lua").join("Release").join(exe_name));
            candidates.push(anc.join("build").join("bsx").join("lua").join("Debug").join(exe_name));
            candidates.push(anc.join("bsx").join("bin").join(exe_name));
        }
    }
    #[cfg(debug_assertions)]
    {
        let repo_root = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../..");
        candidates.push(repo_root.join("build").join("bsx").join("lua").join("Release").join(exe_name));
        candidates.push(repo_root.join("build").join("bsx").join("lua").join("Debug").join(exe_name));
    }
    if let Ok(path_var) = std::env::var("PATH") {
        for dir in std::env::split_paths(&path_var) {
            candidates.push(dir.join(exe_name));
        }
    }
    candidates.into_iter().find(|p| p.is_file())
}

fn parse_offline_output(stdout: &str, stderr: &str) -> (Vec<OfflineScriptSummary>, Vec<OfflinePanelSummary>, Vec<String>) {
    enum Section {
        None,
        Scripts,
        Panels,
        Toasts,
    }
    let mut section = Section::None;
    let mut scripts = Vec::new();
    let mut panels = Vec::new();
    let mut lines: Vec<String> = Vec::new();

    for raw in stdout.lines() {
        let trimmed = raw.trim();
        lines.push(raw.to_string());
        if trimmed == "scripts at the end:" {
            section = Section::Scripts;
            continue;
        }
        if trimmed.starts_with("ui panels:") {
            section = Section::Panels;
            continue;
        }
        if trimmed.starts_with("toasts:") {
            section = Section::Toasts;
            continue;
        }
        if trimmed.starts_with("Mock-world run only:") || trimmed.starts_with("Offline run only:") || trimmed.is_empty() {
            section = Section::None;
            continue;
        }
        match section {
            Section::Scripts => {
                if let Some((lhs, rhs)) = trimmed.split_once("): ") {
                    if let Some((folder, name)) = lhs.split_once(" (") {
                        let state = rhs.split(';').next().unwrap_or(rhs).trim().to_string();
                        scripts.push(OfflineScriptSummary {
                            folder: folder.trim().to_string(),
                            name: name.trim().to_string(),
                            state,
                            detail: rhs.to_string(),
                        });
                    }
                }
            }
            Section::Panels => {
                if let Some(after_open) = trimmed.strip_prefix('[') {
                    if let Some((owner, rest)) = after_open.split_once("] ") {
                        if let Some((title, counts)) = rest.rsplit_once(" (") {
                            let nums = counts.trim_end_matches(" widgets)").trim_end_matches(')');
                            if let Some((w_str, m_str)) = nums.split_once('/') {
                                if let (Ok(w), Ok(m)) = (w_str.parse::<u32>(), m_str.parse::<u32>()) {
                                    panels.push(OfflinePanelSummary {
                                        owner: owner.to_string(),
                                        title: title.to_string(),
                                        widgets: w,
                                        max_widgets: m,
                                    });
                                }
                            }
                        }
                    }
                }
            }
            Section::None | Section::Toasts => {}
        }
    }
    for err_line in stderr.lines() {
        if !err_line.trim().is_empty() {
            lines.push(format!("stderr: {err_line}"));
        }
    }
    (scripts, panels, lines)
}

pub fn run_offline_test(source_dir: &Path, sdk: Option<&Path>) -> Result<OfflineTestOutcome> {
    if !source_dir.join("script.json").is_file() {
        return Err(Error::new("source folder has no script.json"));
    }
    let runner = find_lua_runner(sdk).ok_or_else(|| {
        Error::new(tr(
            "bsx-lua-run.exe not found (reinstall CDAL Studio, choose the CDAL SDK folder in Set up, or build bsx_lua_run).",
            &[],
        ))
    })?;
    let started = Instant::now();
    let mut cmd = Command::new(&runner);
    cmd.arg(source_dir)
        .arg("--mock-world")
        .arg("--fast")
        .arg("--seconds")
        .arg("1")
        .stdout(Stdio::piped())
        .stderr(Stdio::piped());
    #[cfg(windows)]
    {
        use std::os::windows::process::CommandExt;
        const CREATE_NO_WINDOW: u32 = 0x0800_0000;
        cmd.creation_flags(CREATE_NO_WINDOW);
    }
    let mut child = cmd.spawn().map_err(|e| Error::new(format!("{}: {e}", runner.display())))?;
    let out_pipe = child.stdout.take();
    let err_pipe = child.stderr.take();
    let out_reader = std::thread::spawn(move || {
        let mut buf = Vec::new();
        if let Some(mut p) = out_pipe {
            let _ = p.read_to_end(&mut buf);
        }
        buf
    });
    let err_reader = std::thread::spawn(move || {
        let mut buf = Vec::new();
        if let Some(mut p) = err_pipe {
            let _ = p.read_to_end(&mut buf);
        }
        buf
    });
    let deadline = Duration::from_secs(30);
    let status = loop {
        match child.try_wait() {
            Ok(Some(s)) => break s,
            Ok(None) => {
                if started.elapsed() >= deadline {
                    let _ = child.kill();
                    let _ = child.wait();
                    return Err(Error::new(tr("Offline test timed out after 30 seconds.", &[])));
                }
                std::thread::sleep(Duration::from_millis(25));
            }
            Err(e) => return Err(Error::new(format!("{}: {e}", runner.display()))),
        }
    };
    let duration_ms = started.elapsed().as_millis() as u64;
    let exit_code = status.code().unwrap_or(-1);
    let stdout_raw = out_reader.join().unwrap_or_default();
    let stderr_raw = err_reader.join().unwrap_or_default();
    let stdout = String::from_utf8_lossy(&stdout_raw);
    let stderr = String::from_utf8_lossy(&stderr_raw);
    let (scripts, panels, mut lines) = parse_offline_output(&stdout, &stderr);
    if exit_code == -1073741515 {
        lines.insert(
            0,
            tr(
                "bsx-lua-run.exe failed to start (0xC0000135: missing Visual C++ runtime DLL). Install Microsoft Visual C++ 2015-2022 x64 Redistributable.",
                &[],
            ),
        );
    }
    Ok(OfflineTestOutcome {
        ok: status.success(),
        exit_code,
        runner_path: runner.display().to_string(),
        duration_ms,
        scripts,
        panels,
        lines,
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    fn temp_dir(label: &str) -> PathBuf {
        let dir = std::env::temp_dir().join(format!("studio-scripter-{label}-{}", std::process::id()));
        let _ = fs::remove_dir_all(&dir);
        fs::create_dir_all(&dir).unwrap();
        dir
    }

    #[test]
    fn rejects_path_traversal_and_reads_writes_safely() {
        let root = temp_dir("paths");
        assert!(write_file(&root, "../evil.lua", "x").is_err());
        assert!(write_file(&root, "/abs/path.lua", "x").is_err());
        assert!(write_file(&root, "C:\\abs.lua", "x").is_err());
        write_file(&root, "sub/helper.lua", "return 42\n").unwrap();
        assert_eq!(read_file(&root, "sub/helper.lua").unwrap(), "return 42\n");
        let files = list_files(&root).unwrap();
        assert_eq!(files, vec!["sub/helper.lua".to_string()]);
        let _ = fs::remove_dir_all(&root);
    }

    #[test]
    fn sha256_matches_bsx_format_and_ignores_settings_and_data() {
        let dir = temp_dir("sha");
        fs::write(dir.join("script.json"), br#"{"name":"T","version":"1","lua_api":4,"changes":true}"#).unwrap();
        fs::write(dir.join("main.lua"), b"bsx.log('ok')\n").unwrap();
        let h1 = changes_sha256(&dir).unwrap();
        fs::write(dir.join("settings.ini"), b"[Main]\nX=1\n").unwrap();
        fs::create_dir_all(dir.join("data")).unwrap();
        fs::write(dir.join("data/state.txt"), b"saved").unwrap();
        let h2 = changes_sha256(&dir).unwrap();
        assert_eq!(h1, h2);
        // Verify exact byte-for-byte SHA-256 vector independently.
        let mut manual = Sha256::new();
        manual.update(b"BSX changes v1\n");
        manual.update((8u64).to_le_bytes());
        manual.update(b"main.lua");
        manual.update((14u64).to_le_bytes());
        manual.update(b"bsx.log('ok')\n");
        manual.update((11u64).to_le_bytes());
        manual.update(b"script.json");
        let sj = br#"{"name":"T","version":"1","lua_api":4,"changes":true}"#;
        manual.update((sj.len() as u64).to_le_bytes());
        manual.update(sj);
        let expected: String = manual.finalize().iter().map(|b| format!("{b:02x}")).collect();
        assert_eq!(h1, expected);
        let _ = fs::remove_dir_all(&dir);
    }

    #[test]
    fn deploy_and_approve_updates_ini_and_lists_installed() {
        let root = temp_dir("deploy");
        let src = root.join("src_mod");
        let bin64 = root.join("bin64");
        fs::create_dir_all(&src).unwrap();
        fs::create_dir_all(bin64.join("BSX/plugins")).unwrap();
        fs::write(bin64.join("BSX/plugins/BSX.Lua.dll.ini"), "[Lua]\r\nServerCommands=1\r\n").unwrap();
        fs::write(src.join("script.json"), br#"{"name":"My Tweaks","version":"1.0","lua_api":4,"changes":true}"#).unwrap();
        fs::write(src.join("main.lua"), b"bsx.log('hi')\n").unwrap();

        let out = deploy_and_approve(&src, &bin64, Some("my_tweaks")).unwrap();
        assert!(out.approved_changes && !out.approved_native && out.files_copied == 2);
        let installed = list_installed_scripts(&bin64).unwrap();
        assert_eq!(installed.len(), 1);
        assert_eq!(installed[0].id, "my_tweaks");
        assert!(installed[0].approved_changes && !installed[0].needs_approval);
        let ini = fs::read_to_string(bin64.join("BSX/plugins/BSX.Lua.dll.ini")).unwrap();
        assert!(ini.contains("ServerCommands=1"));
        assert!(ini.contains("[Changes.SHA256]"));
        let _ = fs::remove_dir_all(&root);
    }

    #[test]
    fn lists_clones_examples_and_exports_valid_zip() {
        use std::io::Read;
        let examples = list_gallery_examples(None);
        assert!(!examples.is_empty());
        assert!(examples.iter().any(|e| e.id == "dps_meter"));
        assert!(examples.iter().any(|e| e.id == "godmode_sandbox"));

        let root = temp_dir("export-zip");
        let work = root.join("work");
        fs::create_dir_all(&work).unwrap();
        let changes_ex = examples.iter().find(|e| e.changes).expect("at least one changes example");
        let created = clone_gallery_example(None, &changes_ex.id, &work, "My Test Tweaks", "AuthorX").unwrap();
        let mod_dir = PathBuf::from(&created.folder);
        assert!(mod_dir.join("script.json").is_file());
        let sj: Value = serde_json::from_str(&fs::read_to_string(mod_dir.join("script.json")).unwrap()).unwrap();
        assert_eq!(sj["name"], "My Test Tweaks");
        assert_eq!(sj["author"], "AuthorX");

        // Ensure data/ is excluded and INSTALL.txt is packed
        fs::create_dir_all(mod_dir.join("data")).unwrap();
        fs::write(mod_dir.join("data/secret.json"), b"{}").unwrap();
        let zip_path = root.join("release.zip");
        let cat = Catalog::embedded().unwrap();
        let exp = export_mod_zip(&cat, &mod_dir, &zip_path).unwrap();
        assert!(exp.files_packed >= 3 && exp.bytes > 100);
        let raw = fs::read(&zip_path).unwrap();
        assert!(raw.starts_with(b"PK\x03\x04"));
        // Verify EOCD at tail and local header inflation of script.json
        assert!(raw.windows(4).any(|w| w == b"PK\x05\x06"));
        let name_len = u16::from_le_bytes([raw[26], raw[27]]) as usize;
        let extra_len = u16::from_le_bytes([raw[28], raw[29]]) as usize;
        let comp_size = u32::from_le_bytes([raw[18], raw[19], raw[20], raw[21]]) as usize;
        let method = u16::from_le_bytes([raw[8], raw[9]]);
        let first_name = std::str::from_utf8(&raw[30..30 + name_len]).unwrap();
        assert!(first_name.starts_with("bin64/BSX/scripts/my_test_tweaks/"));
        assert_eq!(exp.layout, "bin64_root");
        assert!(exp.nexus_bbcode.contains("My Test Tweaks") && exp.nexus_markdown.contains("Approve & Enable"));
        assert!(exp.enroll_command.contains("cdal-studio enroll"));

        let bsx_zip = root.join("release_bsx.zip");
        let exp2 = export_mod_zip_with_layout(&cat, &mod_dir, &bsx_zip, ExportLayout::BsxScripts).unwrap();
        assert_eq!(exp2.layout, "bsx_scripts");
        let raw2 = fs::read(&bsx_zip).unwrap();
        let name_len2 = u16::from_le_bytes([raw2[26], raw2[27]]) as usize;
        assert!(std::str::from_utf8(&raw2[30..30 + name_len2]).unwrap().starts_with("BSX/scripts/my_test_tweaks/"));

        // Valid v3 tweaks.json produces zero warnings.
        fs::write(
            mod_dir.join("tweaks.json"),
            br#"{"schema_version":3,"items":{"1980":{"cooldown_ms":250}},"stores":{"1":{"sell_percents":150,"is_blocked":false}},"buffs":{"2":{"max_level":10,"use_global_timer":true}},"craft_tools":{"1":{"fail_item_row":1980}}}"#,
        )
        .unwrap();
        let ok_zip = root.join("ok_v3.zip");
        let exp_v3 = export_mod_zip(&cat, &mod_dir, &ok_zip).unwrap();
        assert!(!exp_v3.warnings.iter().any(|w| w.contains("tweaks.json")), "{:?}", exp_v3.warnings);

        // Valid v4 tweaks.json with recipes + Wave 20 gameplay/hooks produces zero warnings.
        fs::write(
            mod_dir.join("tweaks.json"),
            br#"{"schema_version":4,"recipes":{"1":{"craft_tool_row":2,"required_knowledge_row":0,"apply_enchant_level":false,"material_count_scale":0.5}},"gameplay":{"wind_scale":1.5,"parry_range_scale":1.25,"fish_catch_multiplier":3,"dragon_anywhere":true},"hooks":[{"channel":"on_wind","mult":1.5,"add":0.0,"priority":0,"enabled":true}]}"#,
        )
        .unwrap();
        let v4_zip = root.join("ok_v4.zip");
        let exp_v4 = export_mod_zip(&cat, &mod_dir, &v4_zip).unwrap();
        assert!(!exp_v4.warnings.iter().any(|w| w.contains("tweaks.json")), "{:?}", exp_v4.warnings);

        // Valid v5 tweaks.json with all 13 API 8 gameplay keys produces zero warnings.
        fs::write(
            mod_dir.join("tweaks.json"),
            br#"{"schema_version":5,"gameplay":{"attack_speed_scale":1.2,"action_speed_scale":1.15,"move_speed_stat_scale":1.1,"knockback_scale":1.5,"life_steal":0.15,"groggy_scale":1.4,"hp_regen_scale":2.0,"stamina_regen_scale":2.5,"mp_regen_scale":1.5,"day_speed":2.0,"fast_travel_anywhere":true,"no_fall_damage":true,"resolution_scale":0.75}}"#,
        )
        .unwrap();
        let v5_zip = root.join("ok_v5.zip");
        let exp_v5 = export_mod_zip(&cat, &mod_dir, &v5_zip).unwrap();
        assert!(!exp_v5.warnings.iter().any(|w| w.contains("tweaks.json")), "{:?}", exp_v5.warnings);

        // Valid v6 tweaks.json with camera/gamepad/hud/blood/physics sections and API 9 hooks produces zero warnings.
        fs::write(
            mod_dir.join("tweaks.json"),
            br#"{"schema_version":6,"camera":{"distance_scale":1.35,"offset_x":0.4,"turn_speed":1.2,"pitch_zoom":false},"gamepad":{"sensitivity":1.4,"inner_deadzone":0.08,"curve":1.2},"hud":{"letterbox":false,"hide_elements":["CompassPanel"]},"blood":{"decal_lifetime_scale":10.0,"splatter_scale":1.5,"pool_scale":1.4,"pool_lifetime_scale":6.0,"max_body_decals":24},"physics":{"destruction_persistent":true,"npc_collision":false,"ragdoll":{"instant_free_fall":true,"motor_stiffness":0.5,"corpse_lifetime_sec":180.0,"max_dead_bodies":100}},"hooks":[{"channel":"on_camera_distance","mult":1.15,"add":0.0,"priority":0,"enabled":true}]}"#,
        )
        .unwrap();
        let v6_zip = root.join("ok_v6.zip");
        let exp_v6 = export_mod_zip(&cat, &mod_dir, &v6_zip).unwrap();
        assert!(!exp_v6.warnings.iter().any(|w| w.contains("tweaks.json")), "{:?}", exp_v6.warnings);

        // Invalid v6 ranges and removed keys warn cleanly.
        let mut v6_bad_warn = Vec::new();
        fs::write(
            mod_dir.join("tweaks.json"),
            br#"{"schema_version":6,"camera":{"distance_scale":9.0,"auto_follow":false},"hud":{"minimap_icon_scale":1.2},"blood":{"decal_fade_scale":99.0,"max_body_decals":64},"physics":{"ragdoll":{"motor_stiffness":2.5}},"hooks":[{"channel":"on_minimap_icon_scale","mult":1.2}]}"#,
        )
        .unwrap();
        validate_tweaks_file(&mod_dir, &mut v6_bad_warn);
        assert!(v6_bad_warn.iter().any(|w| w.contains("distance_scale")));
        assert!(v6_bad_warn.iter().any(|w| w.contains("auto_follow")));
        assert!(v6_bad_warn.iter().any(|w| w.contains("minimap_icon_scale")));
        assert!(v6_bad_warn.iter().any(|w| w.contains("decal_fade_scale")));
        assert!(v6_bad_warn.iter().any(|w| w.contains("max_body_decals")));
        assert!(v6_bad_warn.iter().any(|w| w.contains("motor_stiffness")));
        assert!(v6_bad_warn.iter().any(|w| w.contains("on_minimap_icon_scale")));

        // Invalid tweaks.json produces an export warning cleanly.
        fs::write(mod_dir.join("tweaks.json"), br#"{"items":{"99999":{"max_stack":0}}}"#).unwrap();
        let warn_zip = root.join("warn.zip");
        let exp_w = export_mod_zip(&cat, &mod_dir, &warn_zip).unwrap();
        assert!(exp_w.warnings.iter().any(|w| w.contains("tweaks.json")));
        let _ = fs::remove_file(mod_dir.join("tweaks.json"));
        let payload = &raw[30 + name_len + extra_len..30 + name_len + extra_len + comp_size];
        let mut inflated = Vec::new();
        if method == 8 {
            flate2::read::DeflateDecoder::new(payload).read_to_end(&mut inflated).unwrap();
        } else {
            inflated.extend_from_slice(payload);
        }
        assert!(!inflated.is_empty());
        assert!(!String::from_utf8_lossy(&raw).contains("secret.json"));
        let _ = fs::remove_dir_all(&root);
    }

    #[test]
    fn deploy_preflight_detects_and_clears_missing_ini_flags() {
        let root = temp_dir("preflight");
        let src = root.join("my_cam");
        let bin64 = root.join("bin64");
        fs::create_dir_all(&src).unwrap();
        fs::create_dir_all(bin64.join("BSX/plugins")).unwrap();
        fs::write(
            src.join("script.json"),
            br#"{"name":"My Cam","version":"1.0","lua_api":4,"changes":true,"uses":["ui","snapshots","server_commands"]}"#,
        )
        .unwrap();
        fs::write(
            src.join("main.lua"),
            b"local p = bsx.ui.panel('Cam')\nbsx.save.get('k')\nbsx.hotkey('f8', function() end)\ngame.camera.set_free_cam(true)\n",
        )
        .unwrap();

        let pre = deploy_preflight(&src, &bin64).unwrap();
        assert_eq!(pre.missing_count, 3); // ServerCommands, Overlay.Enabled, BSX.CoSave (SnapshotProvider and Keys default to 1)
        assert!(pre.items.iter().any(|i| i.key == "BSX.Keys" && i.ok));
        assert!(pre.items.iter().any(|i| i.key == "Lua.SnapshotProvider" && i.ok));

        let updates: Vec<(String, String)> = pre
            .items
            .iter()
            .filter(|i| !i.ok)
            .map(|i| (i.key.clone(), i.wanted.clone()))
            .collect();
        bsx_config::set(&bin64, &updates).unwrap();

        let post = deploy_preflight(&src, &bin64).unwrap();
        assert_eq!(post.missing_count, 0);
        let _ = fs::remove_dir_all(&root);
    }

    #[test]
    fn parses_mock_world_runner_stdout() {
        let sample = "\
mock-world run of x, 1 s [fast]\n\
info  [BSX.Lua] [photo_studio] PHOTO_STUDIO_READY\n\
\n\
scripts at the end:\n\
  photo_studio (Photo Studio): on; peak memory 154540 bytes, last callback 0.00 ms\n\
\n\
ui panels: 2\n\
  [photo_studio] Photo Studio (29/32 widgets)\n\
  [photo_studio] Photo Studio: DOF & Lighting (22/32 widgets)\n\
Mock-world run only: simulated snapshot/server state. Verify in game too.\n";
        let (scripts, panels, lines) = parse_offline_output(sample, "");
        assert_eq!(scripts.len(), 1);
        assert_eq!(scripts[0].folder, "photo_studio");
        assert_eq!(scripts[0].state, "on");
        assert_eq!(panels.len(), 2);
        assert_eq!(panels[0].widgets, 29);
        assert_eq!(panels[1].widgets, 22);
        assert!(!lines.is_empty());
    }

    #[test]
    fn script_manager_enable_disable_approval_and_zip_import() {
        let root = temp_dir("mgr");
        let bin64 = root.join("bin64");
        let mod_src = root.join("cool_hud");
        fs::create_dir_all(&mod_src).unwrap();
        fs::write(
            mod_src.join("script.json"),
            br#"{"name":"Cool HUD","version":"1.2","lua_api":4,"changes":true,"uses":["ui"]}"#,
        )
        .unwrap();
        fs::write(mod_src.join("main.lua"), b"bsx.log('cool')\n").unwrap();

        let zip_path = root.join("cool_hud.zip");
        let cat = Catalog::embedded().unwrap();
        export_mod_zip(&cat, &mod_src, &zip_path).unwrap();

        // Import into bin64/BSX/scripts without pre-approving changes
        let imp = import_mod_zip(&zip_path, &bin64).unwrap();
        assert_eq!(imp.script_id, "cool_hud");
        assert!(imp.changes);
        assert!(imp.needs_approval);
        assert!(bin64.join("BSX/scripts/cool_hud/main.lua").is_file());

        let listed = list_installed_scripts(&bin64).unwrap();
        assert_eq!(listed.len(), 1);
        assert!(listed[0].enabled);
        assert!(listed[0].needs_approval);

        // Approve, then revoke
        let app = set_script_approval(&bin64, "cool_hud", true).unwrap();
        assert!(app.approved_changes && !app.needs_approval);
        let rev = set_script_approval(&bin64, "cool_hud", false).unwrap();
        assert!(!rev.approved_changes && rev.needs_approval);

        // Disable (moves to BSX/scripts_disabled) and re-enable
        let dis = set_script_enabled(&bin64, "cool_hud", false).unwrap();
        assert!(!dis.enabled);
        assert!(bin64.join("BSX/scripts_disabled/cool_hud/main.lua").is_file());
        assert!(!bin64.join("BSX/scripts/cool_hud").exists());
        let en = set_script_enabled(&bin64, "cool_hud", true).unwrap();
        assert!(en.enabled);
        assert!(bin64.join("BSX/scripts/cool_hud/main.lua").is_file());

        // .luarc.json writer
        let (luarc, _) = write_luarc_for_project(&mod_src, None).unwrap();
        let luarc_txt = fs::read_to_string(luarc).unwrap();
        assert!(luarc_txt.contains("LuaJIT") && luarc_txt.contains("bsx"));

        // Consent approval unlocks both SHA-256 and missing INI capabilities in one call (including explicit SnapshotProvider=0)
        bsx_config::set(&bin64, &[("Lua.SnapshotProvider".into(), "0".into())]).unwrap();
        let cap_src = root.join("cap_mod");
        fs::create_dir_all(&cap_src).unwrap();
        fs::write(
            cap_src.join("script.json"),
            br#"{"name":"Cap Mod","version":"1.0","lua_api":4,"changes":true,"uses":["server_commands","snapshots"]}"#,
        )
        .unwrap();
        fs::write(cap_src.join("main.lua"), b"game.gameplay.set_move_speed(1.5)\n").unwrap();
        let cap_zip = root.join("cap_mod.zip");
        export_mod_zip(&cat, &cap_src, &cap_zip).unwrap();
        let cap_imp = import_mod_zip(&cap_zip, &bin64).unwrap();
        assert!(cap_imp.needs_approval);
        let consent = approve_with_capabilities(&bin64, "cap_mod").unwrap();
        assert!(consent.script.approved_changes && consent.script.missing_caps.is_empty());
        assert!(!consent.script.needs_approval);
        assert!(consent.enabled_caps.iter().any(|c| c == "Lua.ServerCommands"));
        assert!(consent.enabled_caps.iter().any(|c| c == "Lua.SnapshotProvider"));
        assert!(consent.restart_required);

        // Redeploy removes stale deleted files and normalizes game root path
        fs::write(bin64.join("CrimsonDesert.exe"), b"").unwrap();
        fs::write(cap_src.join("old_helper.lua"), b"return {}\n").unwrap();
        deploy_and_approve(&cap_src, &root, None).unwrap();
        assert!(bin64.join("BSX/scripts/cap_mod/old_helper.lua").is_file());
        fs::remove_file(cap_src.join("old_helper.lua")).unwrap();
        deploy_and_approve(&cap_src, &root, None).unwrap();
        assert!(!bin64.join("BSX/scripts/cap_mod/old_helper.lua").exists());

        // Strict tweaks validation checks bounds and item/hook fields
        let mut tw_warnings = Vec::new();
        fs::write(
            cap_src.join("tweaks.json"),
            br#"{"schema_version":5,"items":{"10":{"cooldown_ms":100,"bogus":1}},"gameplay":{"day_speed":25,"parry_window_scale":0.2},"hooks":[{"channel":"on_damage","target":"bogus"}]}"#,
        )
        .unwrap();
        validate_tweaks_file(&cap_src, &mut tw_warnings);
        let joined = tw_warnings.join("\n");
        assert!(joined.contains("bogus"));
        assert!(joined.contains("day_speed"));
        assert!(joined.contains("parry_window_scale"));
        assert!(joined.contains("invalid field \"target\""));

        // Export ZIP checks UI overlay note and positional enroll command
        fs::write(cap_src.join("main.lua"), b"bsx.draw.rect(1,2,3,4)\n").unwrap();
        let exp2 = root.join("cap_mod.zip");
        let out2 = export_mod_zip(&cat, &cap_src, &exp2).unwrap();
        assert!(out2.nexus_markdown.contains("Enabled=1"));
        assert!(out2.nexus_markdown.contains("Crimson Desert\\bin64"));
        assert!(out2.enroll_command.starts_with("cdal-studio enroll \""));

        // Preflight detects bsx.draw & gamepad events
        fs::write(cap_src.join("main.lua"), b"bsx.draw.rect(1,2,3,4)\nbsx.on('gamepad', function() end)\n").unwrap();
        let pre2 = deploy_preflight(&cap_src, &root).unwrap();
        assert!(pre2.items.iter().any(|i| i.key == "Overlay.Enabled"));
        assert!(pre2.items.iter().any(|i| i.key == "BSX.Gamepad"));

        let kit_rel = install_helper_kit(&cap_src).unwrap();
        assert_eq!(kit_rel, "lib/kit.lua");
        assert!(cap_src.join("lib/kit.lua").is_file());
        let prompt = render_lua_agent_prompt(&cap_src, "Add an F10 God Mode toggle", None, Some(&bin64));
        assert!(prompt.contains("Add an F10 God Mode toggle"));
        assert!(prompt.contains("require('lib.kit')"));
        assert!(prompt.contains("list_bsx_lua_api"));

        let _ = fs::remove_dir_all(&root);
    }

    #[test]
    fn crimson_frame_gallery_clone_deploy_export_keeps_catalogs_and_locales() {
        let examples = list_gallery_examples(None);
        let psp = examples
            .iter()
            .find(|e| e.id == "crimson_frame")
            .expect("crimson_frame in gallery");
        assert!(psp.summary.contains("4,806 catalog entries"));

        let root = temp_dir("psp-bundled-data");
        let work = root.join("work");
        fs::create_dir_all(&work).unwrap();
        let created = clone_gallery_example(None, "crimson_frame", &work, "My Pose Studio", "AuthorY").unwrap();
        let mod_dir = PathBuf::from(&created.folder);
        assert!(mod_dir.join("locales/ENG.json").is_file());
        assert!(mod_dir.join("data/catalogs/manifest.tsv").is_file());

        let h_before = changes_sha256(&mod_dir).unwrap();
        fs::write(mod_dir.join("data/secret.json"), b"{\"token\":1}").unwrap();
        let h_after = changes_sha256(&mod_dir).unwrap();
        assert_eq!(h_before, h_after);

        let bin64 = root.join("game/bin64");
        fs::create_dir_all(&bin64).unwrap();
        fs::write(bin64.join("CrimsonDesert.exe"), b"").unwrap();
        let target_data = bin64.join("BSX/scripts/my_pose_studio/data");
        fs::create_dir_all(&target_data).unwrap();
        fs::write(target_data.join("bookmarks.json"), b"{\"keep\":true}").unwrap();

        deploy_and_approve(&mod_dir, &bin64, None).unwrap();
        assert!(bin64.join("BSX/scripts/my_pose_studio/locales/ENG.json").is_file());
        assert!(bin64.join("BSX/scripts/my_pose_studio/data/catalogs/manifest.tsv").is_file());
        assert!(target_data.join("bookmarks.json").is_file());

        let cat = Catalog::embedded().unwrap();
        let zip_path = root.join("psp_export.zip");
        export_mod_zip(&cat, &mod_dir, &zip_path).unwrap();
        let raw = fs::read(&zip_path).unwrap();
        let has_entry = |needle: &str| raw.windows(needle.len()).any(|w| w == needle.as_bytes());
        assert!(has_entry("data/catalogs/manifest.tsv"));
        assert!(has_entry("locales/ENG.json"));
        assert!(!has_entry("data/secret.json"));

        let _ = fs::remove_dir_all(&root);
    }
}
