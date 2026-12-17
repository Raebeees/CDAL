//! Enrollment files (db/mods/<key>.json, docs/guides/ENROLL.md): the same fields, checks and status rules as
//! python/cdal_tools/mods.py, so a file Studio writes passes `cdal validate`.

use crate::i18n::tr;
use std::collections::BTreeMap;
use std::sync::OnceLock;

use regex::Regex;
use serde::{Deserialize, Serialize};

use crate::catalog::Catalog;
use crate::features::{forbidden_chars, Feature};

#[derive(Debug, Clone, Default, Serialize, Deserialize)]
pub struct Pack {
    pub sites: u32,
    pub signed: u32,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct ScriptMeta {
    pub version: String,
    pub needs_plugins: Vec<String>,
    pub packs: Vec<String>,
}

/// One enrolled mod, field for field as in db/mods/<key>.json.
#[derive(Debug, Clone, Default, Serialize, Deserialize)]
pub struct Mod {
    pub name: String,
    #[serde(default)]
    pub author: String,
    #[serde(default, skip_serializing_if = "String::is_empty")]
    pub nexus: String,
    #[serde(default, skip_serializing_if = "String::is_empty")]
    pub discord: String,
    #[serde(default, skip_serializing_if = "std::ops::Not::not")]
    pub site_pack: bool,
    #[serde(default, skip_serializing_if = "std::ops::Not::not")]
    pub pinned_addresses: bool,
    #[serde(default, skip_serializing_if = "std::ops::Not::not")]
    pub bsx_plugin: bool,
    #[serde(default, skip_serializing_if = "std::ops::Not::not")]
    pub public_ids: bool,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub pack: Option<Pack>,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub script: Option<ScriptMeta>,
    #[serde(default)]
    pub features: Vec<Feature>,
}

/// `name` as a file key: what `cdal enroll` derives when no `--key` is given.
pub fn slug(name: &str) -> String {
    let mut s = String::new();
    let mut dash = false;
    for c in name.to_lowercase().chars() {
        if c.is_ascii_lowercase() || c.is_ascii_digit() {
            s.push(c);
            dash = false;
        } else if !dash {
            s.push('-');
            dash = true;
        }
    }
    let s = s.trim_matches('-');
    let s: String = s.chars().take(40).collect();
    s.trim_matches('-').to_string()
}

fn re(cell: &'static OnceLock<Regex>, pat: &str) -> &'static Regex {
    cell.get_or_init(|| Regex::new(pat).unwrap())
}

fn text_error(what: &str, text: &str, limit: usize) -> Option<String> {
    if text.trim().is_empty() {
        return Some(tr("{what} is empty", &[("what", what.to_string())]));
    }
    if text.chars().count() > limit {
        return Some(tr("{what} is longer than {limit} characters", &[("what", what.to_string()), ("limit", limit.to_string())]));
    }
    if text != text.trim() || forbidden_chars().is_match(text) {
        return Some(tr(
            "{what} has leading or trailing spaces, or one of * _ ` ~ | [ ] < > @ # \\",
            &[("what", what.to_string())],
        ));
    }
    None
}

/// The problems `cdal validate` would report for this enrollment, in plain words.
pub fn validate(cat: &Catalog, key: &str, m: &Mod) -> Vec<String> {
    static KEY: OnceLock<Regex> = OnceLock::new();
    static NEXUS: OnceLock<Regex> = OnceLock::new();
    static DISCORD: OnceLock<Regex> = OnceLock::new();
    let mut errors = Vec::new();
    if !re(&KEY, r"^[a-z0-9][a-z0-9-]{0,39}$").is_match(key) {
        errors.push(tr("the file name must be 1-40 characters of a-z, 0-9 and -, e.g. my-mod.json", &[]));
    }
    for (what, text, limit) in [("name", &m.name, 60), ("author", &m.author, 40)] {
        if let Some(e) = text_error(what, text, limit) {
            errors.push(e);
        }
    }
    if !m.nexus.is_empty() && !re(&NEXUS, r"^https://www\.nexusmods\.com/crimsondesert/mods/\d+$").is_match(&m.nexus) {
        errors.push(tr("nexus must look like https://www.nexusmods.com/crimsondesert/mods/123", &[]));
    }
    if !m.discord.is_empty() && !re(&DISCORD, r"^\d{17,20}$").is_match(&m.discord) {
        errors.push(tr("discord must be a Discord user ID (17 to 20 digits), not a user name", &[]));
    }
    if let Some(p) = &m.pack {
        if p.signed > p.sites {
            errors.push(tr("pack: signed can't be more than sites", &[]));
        }
    }
    if m.features.is_empty() {
        errors.push(tr("list at least one feature", &[]));
    }
    let mut seen = std::collections::HashSet::new();
    for (i, f) in m.features.iter().enumerate() {
        let fw = tr("feature {n}", &[("n", (i + 1).to_string())]);
        if let Some(e) = text_error("its name", &f.name, 60) {
            errors.push(format!("{fw}: {e}"));
        }
        if !seen.insert(f.name.to_lowercase()) {
            errors.push(tr("{fw}: two features are called \"{name}\"", &[("fw", fw.clone()), ("name", f.name.clone())]));
        }
        if f.ids.is_empty() && m.script.is_none() {
            errors.push(tr("{fw} ({name}): list the IDs it needs", &[("fw", (fw).to_string()), ("name", (f.name).to_string())]));
        }
        for n in &f.ids {
            match cat.by_name(n).filter(|s| s.name == *n) {
                None => errors.push(tr(
                    "{fw} ({feature}): no ID is called \"{n}\" (names as in docs/reference/ids.md, e.g. WorldSystem::sInstance)",
                    &[("fw", fw.clone()), ("feature", f.name.clone()), ("n", n.to_string())],
                )),
                Some(s) if s.retired => errors.push(tr("{fw} ({name}): {n} is retired; its description in docs/reference/ids.md says what to use instead", &[("fw", (fw).to_string()), ("name", (f.name).to_string()), ("n", (n).to_string())])),
                _ => {}
            }
        }
    }
    errors
}

#[derive(Debug, Clone, Serialize)]
pub struct Off {
    pub feature: String,
    pub missing: Vec<String>,
}

#[derive(Debug, Clone, Serialize)]
pub struct BuildStatus {
    pub build: String,
    /// ok, partly or broken.
    pub status: String,
    pub off: Vec<Off>,
}

/// The mod's status on every build, oldest first: ok (all on), partly (some off), broken (a core feature or
/// more than half off). A feature is off on a build when one of its IDs has no value there.
pub fn statuses(cat: &Catalog, m: &Mod) -> Vec<BuildStatus> {
    let is_script = m.script.is_some();
    cat.builds
        .iter()
        .map(|b| {
            let has_exact = |name: &str| match cat.by_name(name).filter(|s| s.name == name) {
                Some(s) => !s.retired && s.value_on(&b.build).is_some(),
                None => false,
            };
            let has_id = |name: &str| {
                if has_exact(name) {
                    return true;
                }
                if is_script {
                    if name == "DefinitionTable::CachedRows" {
                        return has_exact("DefinitionTable::RowEntries")
                            && has_exact("DefinitionEntry::Row");
                    }
                    if name == "DefinitionRow::InternalName" {
                        return has_exact("DefinitionEntry::InternalName");
                    }
                }
                false
            };
            let mut off = Vec::new();
            let mut core_off = false;
            for f in &m.features {
                let missing: Vec<String> = f
                    .ids
                    .iter()
                    .filter(|n| !has_id(n))
                    .cloned()
                    .collect();
                if !missing.is_empty() {
                    core_off |= f.core;
                    off.push(Off {
                        feature: f.name.clone(),
                        missing,
                    });
                }
            }
            let status = if off.is_empty() {
                "ok"
            } else if core_off || 2 * off.len() > m.features.len() {
                "broken"
            } else {
                "partly"
            };
            BuildStatus {
                build: b.build.clone(),
                status: status.into(),
                off,
            }
        })
        .collect()
}

/// The file's text, exactly as `cdal enroll` writes it (two-space JSON, field order, trailing newline).
pub fn to_json(m: &Mod) -> String {
    // serde_json keeps struct field order; features drop the `at` hint.
    let mut v = serde_json::to_value(m).unwrap();
    if let Some(fs) = v.get_mut("features").and_then(|f| f.as_array_mut()) {
        for f in fs.iter_mut() {
            if let Some(o) = f.as_object_mut() {
                o.remove("at");
                // mods.py writes name, core, ids in that order.
                let name = o.remove("name");
                let core = o.remove("core");
                let ids = o.remove("ids");
                let mut n = serde_json::Map::new();
                if let Some(x) = name {
                    n.insert("name".into(), x);
                }
                if let Some(x) = core {
                    n.insert("core".into(), x);
                }
                if let Some(x) = ids {
                    n.insert("ids".into(), x);
                }
                *o = n;
            }
        }
    }
    let mut s = serde_json::to_string_pretty(&v).unwrap();
    s.push('\n');
    s
}

/// The start of an enrollment code: what an author pastes into the Discord "Enroll my mod" form.
pub const CODE_PREFIX: &str = "CDAL-ENROLL-1:";
/// The most characters Discord's form field takes.
pub const CODE_LIMIT: usize = 4000;

fn json_str(s: &str) -> String {
    serde_json::to_string(s).unwrap()
}

fn json_list(items: &[String]) -> String {
    format!("[{}]", items.iter().map(|s| json_str(s)).collect::<Vec<_>>().join(","))
}

/// The enrollment code, byte for byte what `cdal enroll --code` prints (python/cdal_tools/mods.py, to_code):
/// CODE_PREFIX, then the file as minified JSON with "key" first and each ID as its number. Written by hand so
/// the field order never depends on serde_json's map features.
pub fn to_code(cat: &Catalog, key: &str, m: &Mod) -> Result<String, String> {
    let mut s = format!("{CODE_PREFIX}{{\"key\":{},\"name\":{},\"author\":{}", json_str(key), json_str(&m.name), json_str(&m.author));
    if !m.nexus.is_empty() {
        s += &format!(",\"nexus\":{}", json_str(&m.nexus));
    }
    if !m.discord.is_empty() {
        s += &format!(",\"discord\":{}", json_str(&m.discord));
    }
    if m.site_pack || m.pack.is_some() {
        s += ",\"site_pack\":true";
    }
    if m.pinned_addresses {
        s += ",\"pinned_addresses\":true";
    }
    if m.bsx_plugin {
        s += ",\"bsx_plugin\":true";
    }
    if m.public_ids {
        s += ",\"public_ids\":true";
    }
    if let Some(p) = &m.pack {
        s += &format!(",\"pack\":{{\"sites\":{},\"signed\":{}}}", p.sites, p.signed);
    }
    if let Some(sc) = &m.script {
        s += &format!(
            ",\"script\":{{\"version\":{},\"needs_plugins\":{},\"packs\":{}}}",
            json_str(&sc.version),
            json_list(&sc.needs_plugins),
            json_list(&sc.packs)
        );
    }
    let mut feats = Vec::new();
    for f in &m.features {
        let mut ids = Vec::new();
        for n in &f.ids {
            match cat.by_name(n).filter(|x| x.name == *n) {
                Some(x) => ids.push(x.id.to_string()),
                None => return Err(format!("feature {:?}: no ID is called {n:?}", f.name)),
            }
        }
        feats.push(format!(
            "{{\"name\":{}{},\"ids\":[{}]}}",
            json_str(&f.name),
            if f.core { ",\"core\":true" } else { "" },
            ids.join(",")
        ));
    }
    s += &format!(",\"features\":[{}]}}", feats.join(","));
    Ok(s)
}

/// The enroll command for the author's terminal, for when they prefer the Python tool.
pub fn command(m: &Mod, source: Option<&str>) -> String {
    let mut parts = vec!["python -m cdal_tools enroll".to_string(), format!("--name {:?}", m.name)];
    if !m.author.is_empty() {
        parts.push(format!("--author {:?}", m.author));
    }
    if !m.nexus.is_empty() {
        parts.push(format!("--nexus {}", m.nexus));
    }
    if m.pinned_addresses {
        parts.push("--pinned-addresses".into());
    }
    if m.bsx_plugin {
        parts.push("--bsx-plugin".into());
    }
    if m.public_ids {
        parts.push("--public-ids".into());
    }
    if let Some(s) = source {
        parts.push(format!("--source {s:?}"));
    } else {
        for f in &m.features {
            parts.push(format!("--feature {:?}", format!("{}={}", f.name, f.ids.join(","))));
        }
    }
    for f in m.features.iter().filter(|f| f.core) {
        parts.push(format!("--core {:?}", f.name));
    }
    parts.join(" ")
}

/// Count of ok/partly/broken across builds, for a summary line.
pub fn summary(st: &[BuildStatus]) -> BTreeMap<String, usize> {
    let mut m = BTreeMap::new();
    for s in st {
        *m.entry(s.status.clone()).or_default() += 1;
    }
    m
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn slug_matches_cli() {
        assert_eq!(slug("My Mod!"), "my-mod");
        assert_eq!(slug("  Crimson FastLoad  "), "crimson-fastload");
    }

    #[test]
    fn validates_and_writes() {
        let cat = Catalog::embedded().unwrap();
        let m = Mod {
            name: "My Mod".into(),
            author: "me".into(),
            features: vec![Feature {
                name: "World".into(),
                ids: vec!["WorldSystem::sInstance".into()],
                core: true,
                at: Some("a.cpp:1".into()),
            }],
            ..Default::default()
        };
        assert!(validate(&cat, "my-mod", &m).is_empty());
        let j = to_json(&m);
        assert!(j.contains("\"core\": true"));
        assert!(!j.contains("a.cpp"));
        let st = statuses(&cat, &m);
        assert_eq!(st.last().unwrap().status, "ok");
        let bad = Mod {
            name: "Bad*".into(),
            ..m.clone()
        };
        assert!(!validate(&cat, "Bad", &bad).is_empty());
    }

    #[test]
    fn code_is_one_line_with_id_numbers() {
        let cat = Catalog::embedded().unwrap();
        let m = Mod {
            name: "My \"Mod\"".into(),
            author: "me".into(),
            nexus: "https://www.nexusmods.com/crimsondesert/mods/1".into(),
            features: vec![Feature {
                name: "World".into(),
                ids: vec!["WorldSystem::sInstance".into()],
                core: true,
                at: None,
            }],
            ..Default::default()
        };
        let id = cat.by_name("WorldSystem::sInstance").unwrap().id;
        let code = to_code(&cat, "my-mod", &m).unwrap();
        assert_eq!(
            code,
            format!(
                "CDAL-ENROLL-1:{{\"key\":\"my-mod\",\"name\":\"My \\\"Mod\\\"\",\"author\":\"me\",\"nexus\":\"https://www.nexusmods.com/crimsondesert/mods/1\",\"features\":[{{\"name\":\"World\",\"core\":true,\"ids\":[{id}]}}]}}"
            )
        );
        let v: serde_json::Value = serde_json::from_str(&code[CODE_PREFIX.len()..]).unwrap();
        assert_eq!(v["features"][0]["ids"][0], id);
        let unknown = Mod {
            features: vec![Feature { name: "X".into(), ids: vec!["No::Such".into()], core: false, at: None }],
            ..m
        };
        assert!(to_code(&cat, "my-mod", &unknown).is_err());
    }

    #[test]
    fn public_ids_serializes_only_when_enabled() {
        let cat = Catalog::embedded().unwrap();
        let base = Mod {
            name: "My Mod".into(),
            author: "me".into(),
            features: vec![Feature {
                name: "World".into(),
                ids: vec!["WorldSystem::sInstance".into()],
                core: true,
                at: None,
            }],
            ..Default::default()
        };
        assert!(!to_json(&base).contains("public_ids"));
        assert!(!to_code(&cat, "my-mod", &base).unwrap().contains("public_ids"));
        assert!(!command(&base, None).contains("--public-ids"));

        let opt_in = Mod {
            public_ids: true,
            ..base.clone()
        };
        assert!(to_json(&opt_in).contains("\"public_ids\": true"));
        let code = to_code(&cat, "my-mod", &opt_in).unwrap();
        assert!(code.contains("\"public_ids\":true"));
        assert!(command(&opt_in, None).contains("--public-ids"));

        assert!(!to_json(&base).contains("pinned_addresses"));
        assert!(!to_code(&cat, "my-mod", &base).unwrap().contains("pinned_addresses"));
        assert!(!command(&base, None).contains("--pinned-addresses"));

        let hybrid = Mod {
            pinned_addresses: true,
            public_ids: true,
            ..base
        };
        let hybrid_json = to_json(&hybrid);
        assert!(hybrid_json.contains("\"pinned_addresses\": true"));
        let hybrid_code = to_code(&cat, "my-mod", &hybrid).unwrap();
        assert!(hybrid_code.contains("\"pinned_addresses\":true,\"public_ids\":true"));
        assert!(command(&hybrid, None).contains("--pinned-addresses"));
    }

    #[test]
    fn bsx_plugin_serializes_only_when_enabled() {
        let cat = Catalog::embedded().unwrap();
        let base = Mod {
            name: "My Plugin".into(),
            author: "me".into(),
            features: vec![Feature {
                name: "World".into(),
                ids: vec!["WorldSystem::sInstance".into()],
                core: true,
                at: None,
            }],
            ..Default::default()
        };
        assert!(!to_json(&base).contains("bsx_plugin"));
        assert!(!to_code(&cat, "my-plugin", &base).unwrap().contains("bsx_plugin"));
        assert!(!command(&base, None).contains("--bsx-plugin"));

        let plugin = Mod {
            bsx_plugin: true,
            ..base
        };
        assert!(to_json(&plugin).contains("\"bsx_plugin\": true"));
        let code = to_code(&cat, "my-plugin", &plugin).unwrap();
        assert!(code.contains("\"bsx_plugin\":true"));
        assert!(command(&plugin, None).contains("--bsx-plugin"));
    }

    #[test]
    fn script_uses_definition_table_fallback_on_newer_builds() {
        let cat = Catalog::embedded().unwrap();
        let def_ids = vec![
            "DefinitionTable::CachedRows".to_string(),
            "DefinitionRow::InternalName".to_string(),
        ];
        let asi = Mod {
            name: "ASI Def Mod".into(),
            author: "me".into(),
            features: vec![Feature { name: "Core".into(), ids: def_ids.clone(), core: true, at: None }],
            ..Default::default()
        };
        let script = Mod {
            name: "Lua Def Mod".into(),
            author: "me".into(),
            script: Some(ScriptMeta {
                version: "1.0.0".into(),
                needs_plugins: vec![],
                packs: vec![],
            }),
            features: vec![Feature { name: "Script".into(), ids: def_ids, core: true, at: None }],
            ..Default::default()
        };
        let asi_latest = statuses(&cat, &asi).pop().unwrap();
        let script_latest = statuses(&cat, &script).pop().unwrap();
        assert_eq!(asi_latest.status, "broken");
        assert_eq!(script_latest.status, "ok");
    }
}
