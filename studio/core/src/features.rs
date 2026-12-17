//! The features a mod's source declares, read the same way as `cdal enroll --source` (mods.py scan_source):
//! each `require({...})` call and each C array of `CDAL_ID_...` constants is one feature; a BSX Lua script's
//! `script.json` is one feature with its `needs_ids`.

use std::collections::{HashMap, HashSet};
use std::path::Path;
use std::sync::OnceLock;

use regex::Regex;
use serde::{Deserialize, Serialize};

use crate::catalog::Catalog;
use crate::text;
use crate::{Error, Result};

/// The C++ files `cdal enroll` reads (mods.py SOURCE_EXTS).
const SOURCE_EXTS: &[&str] =
    &[".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".inl", ".ipp", ".inc", ".ixx", ".cppm", ".tpp"];
const SKIP_DIRS: &[&str] = &[
    ".git",
    ".vs",
    "build",
    "out",
    "bin",
    "obj",
    "x64",
    "external",
    "extern",
    "third_party",
    "thirdparty",
    "3rdparty",
    "vendor",
    "deps",
    "_deps",
    "cdal",
    "node_modules",
    "packaging",
];

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct Feature {
    pub name: String,
    pub ids: Vec<String>,
    #[serde(default, skip_serializing_if = "std::ops::Not::not")]
    pub core: bool,
    /// Where the feature was found (`file:line`), when read from source.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub at: Option<String>,
}

#[derive(Debug, Clone, Default, Serialize)]
pub struct SourceFeatures {
    pub features: Vec<Feature>,
    pub site_pack: bool,
    pub pinned_addresses: bool,
    pub bsx_plugin: bool,
    /// The script.json fields, when the folder is a BSX Lua script.
    pub script: Option<Script>,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct Script {
    pub name: String,
    #[serde(default)]
    pub author: Option<String>,
    pub version: String,
    #[serde(default)]
    pub needs_ids: Vec<String>,
    #[serde(default)]
    pub needs_plugins: Vec<String>,
    #[serde(default)]
    pub packs: Vec<String>,
    #[serde(default)]
    pub lua_api: Option<u32>,
    #[serde(default)]
    pub changes: bool,
    #[serde(default)]
    pub native: bool,
    #[serde(default)]
    pub data_only: bool,
    #[serde(default)]
    pub uses: Vec<String>,
    #[serde(default)]
    pub requires: Vec<String>,
}

fn capability_ids(cap: &str) -> Option<&'static [&'static str]> {
    match cap {
        "player" => Some(&[
            "WorldSystem::sInstance", "WorldSystem::ActorManager", "ClientActorManager::ControlledActor",
            "Actor::Components", "ActorComponents::Status", "CommonStatusActorComponent::StatContainer",
            "ActorComponents::Equipment", "pa::ClientEquipSlotActorComponent::vftable",
        ]),
        "snapshots" => Some(&[
            "ClientActorManager::FindActorScope", "ClientActorScope::Release",
            "ReadLockScope::Acquire", "ClientActor::GetCutsceneHandle",
        ]),
        "positions" => Some(&[
            "WorldSystem::sInstance", "WorldSystem::ActorManager", "ClientActorManager::ControlledActor",
            "pa::ClientActorManager::vftable", "pa::ClientChildOnlyInGameActor::vftable",
            "Actor::Components", "ActorComponents::TransformSync",
            "pa::ClientTransformSyncActorComponent::vftable",
            "CommonTransformSyncActorComponent::TransformSnapshot",
            "ClientTransformSyncActorComponent::Owner", "TransformSnapshot::RelativeFrame",
            "ViewRenderer::sInstance", "ViewRenderer::CameraPosition", "ViewRenderer::ActiveCameraReference",
        ]),
        "inventory" => Some(&[
            "WorldSystem::sInstance", "WorldSystem::ActorManager", "ClientActorManager::ControlledActor",
            "pa::ClientActorManager::vftable", "pa::ClientNormalInGameActor::vftable",
            "pa::ClientChildOnlyInGameActor::vftable", "Actor::Key",
            "Actor::Components", "ActorComponents::Equipment", "pa::ClientEquipSlotActorComponent::vftable",
            "CommonEquipSlotActorComponent::StorageOffset", "EquipmentSlotRecord::Stride",
            "EquipmentSlotRecord::SlotTag",
            "ActorComponents::Inventory", "pa::ClientInventoryActorComponent::vftable",
            "InventoryHolder::Buckets", "InventoryHolder::BucketCount", "InventoryBucket::SlotCount",
            "InventoryBucket::Tag", "InventoryItem::Stride", "InventoryItem::Row",
            "InventoryItem::Amount", "InventoryItem::ItemNo",
            "Inventory::GetHolder", "Inventory::GetItem", "Inventory::GetBucketForItemRow",
            "ClientRequest::SendPacket", "ClientRequest::UseItemPacketKind",
            "UsableItem::Construct", "UsableItem::Copy", "UsableItem::Destroy", "UsableItem::Use",
        ]),
        "definitions" => Some(&[
            "ItemInfoManager::sInstance", "pa::ItemInfoManager::vftable", "ItemInfoManager::sEmptyRow",
            "StatusInfo::sTable", "DefinitionTable::Capacity", "DefinitionTable::CachedRows",
            "DefinitionRow::Key", "DefinitionRow::InternalName",
            "Localization::sTextPoolManager",
            "ItemInfo::MaxStackCount", "ItemInfo::MaxDurability",
            "ItemInfo::CategoryRow", "ItemInfo::DisplayName", "ItemInfo::ItemType",
        ]),
        "world" => Some(&[
            "FieldTime::sClientTime", "WorldSystem::sInstance", "WorldSystem::RenderManager",
            "RenderManager::WeatherState", "WeatherState::Resource", "WeatherResource::Climate",
            "Climate::RainBase", "Climate::SnowBase",
            "Climate::DustTermA", "Climate::DustTermB",
            "Weather::GetRainIntensity", "Weather::GetSnowIntensity",
        ]),
        "bus" | "ui" | "hud" | "blood" | "physics" | "combat" | "camera" | "photo" | "server_stats" | "server_commands" => Some(&[]),
        _ => None,
    }
}

struct Res {
    require: Regex,
    braces: Regex,
    feature_decl: Regex,
    receiver: Regex,
    cpp_token: Regex,
    c_token: Regex,
    comment: Regex,
    pack: Regex,
    bsx_plugin: Regex,
    forbidden: Regex,
}

fn res() -> &'static Res {
    static R: OnceLock<Res> = OnceLock::new();
    R.get_or_init(|| Res {
        // cdal::require({...}) and Studio's own cdal_port::require("Feature", {...}), whose string names the feature.
        require: Regex::new(r#"(?s)\brequire\s*\(\s*(?:"((?:[^"\\\n]|\\.)*)"\s*,\s*)?\{([^{}]*)\}"#).unwrap(),
        // cdal::Feature x{"Owner", "Name"} (or an owner constant, or parentheses): x.require({...}) is the feature "Name".
        feature_decl: Regex::new(r#"\bcdal::Feature\s+(\w+)\s*[({]\s*(?:"(?:[^"\\\n]|\\.)*"|[\w:.]+)\s*,\s*"((?:[^"\\\n]|\\.)*)""#).unwrap(),
        receiver: Regex::new(r"(\w+)\s*(?:\.|->)\s*$").unwrap(),
        braces: Regex::new(r"(?s)\{([^{}]*)\}").unwrap(),
        cpp_token: Regex::new(r"[A-Za-z_]\w*(?:\s*::\s*[A-Za-z_]\w*)*").unwrap(),
        c_token: Regex::new(r"\bCDAL_ID_\w+").unwrap(),
        comment: Regex::new(r"^\s*(?://+|/\*+)\s*(.*?)\s*(?:\*+/)?\s*$").unwrap(),
        pack: Regex::new(r"\bcdal::Pack\b|\bcdal_pack_open\b").unwrap(),
        bsx_plugin: Regex::new(r"\bbsx_plugin_query\b|\bbsx_plugin_load\b").unwrap(),
        forbidden: Regex::new(r"[*_`~|\[\]<>@#\\\n\r\t]").unwrap(),
    })
}

/// Characters not allowed in names shown on the Discord board.
pub fn forbidden_chars() -> &'static Regex {
    &res().forbidden
}

/// Files Studio writes next to a mod (the plan, its per-feature code, the agent prompt): not the mod's code.
fn generated(path: &Path) -> bool {
    let n = path
        .file_name()
        .map(|n| n.to_string_lossy().to_lowercase())
        .unwrap_or_default();
    n.starts_with("cdal-port-") || n.starts_with("cdal-agent-")
}

/// The name the call gives (`cdal_port::require("Name", ...)`), the comment on the line above, or where it is.
fn feature_name(lines: &[&str], line_no: usize, at: &str, given: Option<&str>) -> String {
    if let Some(g) = given {
        let cleaned = res().forbidden.replace_all(g, " ");
        let joined = cleaned.split_whitespace().collect::<Vec<_>>().join(" ");
        let name = text::take_chars(&joined, 60).trim().to_string();
        if !name.is_empty() {
            return name;
        }
    }
    if line_no >= 2 {
        if let Some(c) = res().comment.captures(lines[line_no - 2]) {
            let t = c.get(1).map(|m| m.as_str()).unwrap_or("");
            if !t.is_empty() {
                let cleaned = res().forbidden.replace_all(t, " ");
                let joined = cleaned.split_whitespace().collect::<Vec<_>>().join(" ");
                let name = text::take_chars(&joined, 60).trim().to_string();
                if !name.is_empty() {
                    return name;
                }
            }
        }
    }
    format!("{at}:{line_no}")
}

pub fn read_script(path: &Path) -> Result<Script> {
    let raw = text::read_lossy(path)?;
    let s: Script = serde_json::from_str(&raw).map_err(|e| Error::new(format!("{}: {e}", path.display())))?;
    if s.name.trim().is_empty() {
        return Err(Error::new("script.json: name is empty"));
    }
    if !s.uses.is_empty() && s.lua_api.unwrap_or(1) < 4 {
        return Err(Error::new("script.json: uses requires lua_api 4"));
    }
    if s.uses.len() > 32 {
        return Err(Error::new("script.json: uses allows at most 32 capabilities"));
    }
    for u in &s.uses {
        if capability_ids(u).is_none() {
            return Err(Error::new(format!("script.json: unknown uses capability '{u}'")));
        }
    }
    Ok(s)
}

/// Reads a mod's source folder (or one file) for its features.
pub fn read(cat: &Catalog, folder: &Path) -> Result<SourceFeatures> {
    let manifest = if folder.file_name().is_some_and(|n| n == "script.json") {
        Some(folder.to_path_buf())
    } else {
        Some(folder.join("script.json")).filter(|p| p.is_file())
    };
    if let Some(m) = manifest {
        let s = read_script(&m)?;
        let mut ids: Vec<String> = Vec::new();
        for i in &s.needs_ids {
            if !ids.contains(i) {
                ids.push(i.clone());
            }
        }
        for u in &s.uses {
            if let Some(cap_ids) = capability_ids(u) {
                for i in cap_ids {
                    if !ids.iter().any(|x| x == i) {
                        ids.push((*i).to_string());
                    }
                }
            }
        }
        let script_root = m.parent().unwrap_or(folder);
        let skip = |d: &str| SKIP_DIRS.contains(&d.to_lowercase().as_str());
        if let Ok(lua_files) = text::walk_checked(script_root, &skip) {
            let mut joined = String::new();
            for p in lua_files {
                if text::ext_lower(&p) == ".lua" {
                    if let Ok(content) = text::read_lossy(&p) {
                        joined.push_str(&content);
                        joined.push('\n');
                    }
                }
            }
            if !joined.is_empty() {
                let api_rules: &[(&str, &[&str])] = &[
                    ("game.ui.state", &[
                        "UiControlManager::GetMenuTimeScale",
                        "UiControl::DescriptorLink",
                        "UiControlDescriptor::RequestedTimeScale",
                        "pa::uiCommonScript::UIGamePlayControlRootWorldMap::vftable",
                        "pa::uiCommonScript::UIGamePlayControl_Root_MainMenu::vftable",
                    ]),
                    ("game.world.target", &[
                        "CommonTargetActorComponent::UpdateTargetKey",
                    ]),
                    ("game.input.set_capture", &[
                        "Camera::BuildParameterSnapshot",
                        "PlatformInput::PollXInput",
                        "PlayerCameraMode::Slot4",
                        "PlayerCameraTPSMode::Slot2",
                    ]),
                    ("game.hud.", &[
                        "UIClassList::Remove",
                        "UIElement::RefreshClassStyle",
                        "UiControlManager::FindByName",
                        "UiNameList::AddAndRefresh",
                        "Unclassified::UIScriptSetFloatProperty",
                        "pa::IndexedStringA::Global_CppNone",
                        "pa::uiCommonScript::UiLetterBoxControlView::InterpolateValue_StoreRounded",
                    ]),
                ];
                for (needle, names) in api_rules {
                    if !joined.contains(needle) {
                        continue;
                    }
                    for name in *names {
                        if cat.by_name(name).is_some_and(|sym| !sym.retired && sym.name == *name)
                            && !ids.iter().any(|x| x == name)
                        {
                            ids.push((*name).to_string());
                        }
                    }
                }
            }
        }
        return Ok(SourceFeatures {
            features: vec![Feature {
                name: "Script".into(),
                ids,
                core: true,
                at: Some("script.json".into()),
            }],
            site_pack: !s.packs.is_empty(),
            pinned_addresses: false,
            bsx_plugin: false,
            script: Some(s),
        });
    }
    let r = res();
    let skip = |d: &str| SKIP_DIRS.contains(&d.to_lowercase().as_str());
    let files: Vec<_> = text::walk_checked(folder, &skip)?
        .into_iter()
        .filter(|p| folder.is_file() || (SOURCE_EXTS.contains(&text::ext_lower(p).as_str()) && !generated(p)))
        .collect();
    let mut out = SourceFeatures::default();
    let mut seen: HashSet<Vec<String>> = HashSet::new();
    // cdal::Feature declarations name the features whose require() they call, in any file of the mod.
    let mut declared: HashMap<String, String> = HashMap::new();
    for path in &files {
        let Ok(content) = text::read_lossy(path) else { continue };
        for c in r.feature_decl.captures_iter(&content) {
            declared.entry(c[1].to_string()).or_insert_with(|| c[2].to_string());
        }
    }
    let pe_timestamps = crate::scan::build_pe_timestamps(cat);
    for path in files {
        let Ok(content) = text::read_lossy(&path) else { continue };
        out.site_pack |= r.pack.is_match(&content);
        out.bsx_plugin |= r.bsx_plugin.is_match(&content);
        let lines = text::splitlines(&content);
        let at = text::rel(folder, &path);
        if !out.pinned_addresses {
            let (dropped, _) = crate::scan::left_out(&lines);
            let kept: String = lines
                .iter()
                .zip(dropped)
                .map(|(l, d)| if d { "" } else { *l })
                .collect::<Vec<_>>()
                .join("\n");
            if crate::scan::binary_hits_with_builds(&at, &kept, false, Some(&pe_timestamps))
                .iter()
                .any(|h| h.kind == "pin")
            {
                out.pinned_addresses = true;
            }
        }
        let mut groups: Vec<(usize, Vec<String>, Option<String>)> = Vec::new();
        for c in r.require.captures_iter(&content) {
            let mut names = Vec::new();
            for tok in r.cpp_token.find_iter(&c[2]) {
                let parts: Vec<&str> = tok.as_str().split("::").map(str::trim).collect();
                // cdal::ids::X::Y, ids::X::Y or X::Y; a pack's own IDs (cdal::packs::...) are not CDAL IDs.
                for k in 0..parts.len() {
                    if k == 0 || parts[k - 1] == "ids" {
                        let key = parts[k..].join("::");
                        if let Some(s) = cat.by_name(&key).filter(|s| !s.retired && s.short_cpp() == key) {
                            names.push(s.name.clone());
                            break;
                        }
                    }
                }
            }
            let start = c.get(0).unwrap().start();
            let given = c.get(1).map(|m| m.as_str().to_string()).or_else(|| {
                let mut from = start.saturating_sub(64);
                while !content.is_char_boundary(from) {
                    from += 1;
                }
                r.receiver
                    .captures(&content[from..start])
                    .and_then(|x| declared.get(&x[1]).cloned())
            });
            groups.push((start, names, given));
        }
        for c in r.braces.captures_iter(&content) {
            let names: Vec<String> = r
                .c_token
                .find_iter(&c[1])
                .filter_map(|t| cat.by_name(t.as_str()).filter(|s| !s.retired && s.c == t.as_str()))
                .map(|s| s.name.clone())
                .collect();
            if !names.is_empty() {
                groups.push((c.get(0).unwrap().start(), names, None));
            }
        }
        groups.sort_by_key(|g| g.0);
        for (pos, names, given) in groups {
            let mut ids: Vec<String> = Vec::new();
            for n in names {
                if !ids.contains(&n) {
                    ids.push(n);
                }
            }
            let mut key = ids.clone();
            key.sort();
            if ids.is_empty() || !seen.insert(key) {
                continue;
            }
            let line_no = content[..pos].matches('\n').count() + 1;
            let mut name = feature_name(&lines, line_no, &at, given.as_deref());
            if out.features.iter().any(|f| f.name == name) {
                name = text::take_chars(&format!("{name} ({at}:{line_no})"), 60);
            }
            out.features.push(Feature {
                name,
                ids,
                core: false,
                at: Some(format!("{at}:{line_no}")),
            });
        }
    }
    Ok(out)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn reads_require_calls_and_c_arrays() {
        let cat = Catalog::embedded().unwrap();
        let dir = std::env::temp_dir().join(format!("studio-feat-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        std::fs::write(
            dir.join("a.cpp"),
            "void f() {\n  // Fast travel\n  cdal::require({ids::WorldSystem::sInstance, cdal::ids::StatEntry::Current}, &m);\n}\n\
             static const uint32_t needs[] = {CDAL_ID_WorldSystem_sInstance};\n",
        )
        .unwrap();
        let f = read(&cat, &dir).unwrap();
        assert_eq!(f.features.len(), 2);
        assert_eq!(f.features[0].name, "Fast travel");
        assert_eq!(f.features[0].ids, vec!["WorldSystem::sInstance", "StatEntry::Current"]);
        assert_eq!(f.features[1].ids, vec!["WorldSystem::sInstance"]);
        assert_eq!(f.features[1].name, "a.cpp:5");
        std::fs::remove_dir_all(dir).ok();
    }

    #[test]
    fn names_a_feature_by_its_cdal_feature_declaration() {
        let cat = Catalog::embedded().unwrap();
        let dir = std::env::temp_dir().join(format!("studio-feat-decl-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        std::fs::write(
            dir.join("features.h"),
            "static cdal::Feature g_travel{kOwner, \"Fast travel\"};\n",
        )
        .unwrap();
        std::fs::write(
            dir.join("main.cpp"),
            "void f() {\n  // not this comment\n  if (!g_travel.require({ids::WorldSystem::sInstance})) return;\n}\n\
             void g() {\n  cdal::Feature hud(\"My Mod\", \"HUD\");\n  hud.require({ids::StatEntry::Current});\n}\n",
        )
        .unwrap();
        let f = read(&cat, &dir).unwrap();
        let names: Vec<_> = f.features.iter().map(|x| x.name.as_str()).collect();
        assert_eq!(names, vec!["Fast travel", "HUD"]);
        std::fs::remove_dir_all(dir).ok();
    }

    #[test]
    fn reads_studio_port_requires_and_skips_its_generated_files() {
        let cat = Catalog::embedded().unwrap();
        let dir = std::env::temp_dir().join(format!("studio-feat-port-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        std::fs::write(
            dir.join("features.cpp"),
            "void f() {\n  if (!cdal_port::require(\"Half damage\", {ids::StatusComponent::ApplyStatDelta})) return;\n}\n\
             void g() {\n  if (!cdal_port::require(\"Player\",\n      {ids::WorldSystem::sInstance, ids::WorldSystem::ActorManager})) return;\n}\n",
        )
        .unwrap();
        // The plan's per-feature code names IDs too, but it is not the mod's code.
        std::fs::write(
            dir.join("cdal-port-features.cpp"),
            "cdal::require({ids::Game::Update}, &m);\n",
        )
        .unwrap();
        let f = read(&cat, &dir).unwrap();
        let names: Vec<_> = f.features.iter().map(|x| x.name.as_str()).collect();
        assert_eq!(names, vec!["Half damage", "Player"]);
        assert_eq!(f.features[1].ids, vec!["WorldSystem::sInstance", "WorldSystem::ActorManager"]);
        std::fs::remove_dir_all(dir).ok();
    }
}
