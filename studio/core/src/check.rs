//! AGENTS.md's "Done means" checklist, checked against the mod's source, plus the "Requires CDAL x.y" line
//! for the mod page (MOD_AUTHORS.md, "What to ship").

use crate::i18n::tr;
use std::collections::BTreeSet;
use std::path::Path;
use std::sync::OnceLock;

use regex::Regex;
use serde::Serialize;

use crate::catalog::Catalog;
use crate::doctor::State;
use crate::features;
use crate::scan;
use crate::text;
use crate::Result;

#[derive(Debug, Clone, Serialize)]
pub struct Item {
    pub id: String,
    pub title: String,
    pub state: State,
    pub detail: String,
    /// `file:line` places the author should look at.
    pub at: Vec<String>,
}

/// One line of "What's left": one action, in plain words.
#[derive(Debug, Clone, Serialize)]
pub struct Left {
    pub text: String,
    /// "request" (an ID to ask for: `url` is the filled-in request), "pack", "part", "pin", "agent" (from the
    /// agent's handover) or "fix" (a red line of the checklist).
    pub kind: String,
    /// The feature it switches off, when known.
    #[serde(default)]
    pub feature: String,
    /// Raw mod-page note when `kind == "agent"` (from `## Off until you do something`).
    #[serde(default, skip_serializing_if = "String::is_empty")]
    pub mod_page_note: String,
    #[serde(default)]
    pub url: String,
    pub at: Vec<String>,
}

#[derive(Debug, Clone, Serialize)]
pub struct Report {
    /// cpp, bsx or lua.
    pub flavor: String,
    /// "fully" (nothing left), "partly" (the `left` list) or "not" (nothing ported yet).
    pub verdict: String,
    /// What's left, one action per line, built from the items below and the agent's handover.
    pub left: Vec<Left>,
    /// Non-blocking informational notes from the agent's handover (`## I could not do`).
    #[serde(default)]
    pub notes: Vec<Left>,
    pub items: Vec<Item>,
    pub requires_cdal: String,
    pub requires_reason: String,
    /// The line for the mod page and README.
    pub mod_page_line: String,
    /// Every CDAL ID the source names.
    pub ids_used: Vec<String>,
}

struct Res {
    cpp_id: Regex,
    c_id: Regex,
    install: Regex,
    owner_const: Regex,
    hook_lib_build: Regex,
    shared: Regex,
    cdal_lib: Regex,
    init: Regex,
    last_error: Regex,
    bsx_load: Regex,
    pack: Regex,
    read_original: Regex,
    build_supports: Regex,
    pack_sub32: Regex,
    pack_func_ops: Regex,
    pack_find_ptr: Regex,
    pack_store32: Regex,
    vtable_api: Regex,
    hooks_used: Regex,
    function_hook_id: Regex,
    mid_hook_id: Regex,
    pack_recipe: Regex,
    pack_guard: Regex,
}

fn res() -> &'static Res {
    static R: OnceLock<Res> = OnceLock::new();
    R.get_or_init(|| Res {
        cpp_id: Regex::new(r"\bids::([A-Za-z_]\w*(?:::[A-Za-z_]\w*)+)").unwrap(),
        c_id: Regex::new(r"\bCDAL_ID_\w+").unwrap(),
        install: Regex::new(
            r"(?s)(?:\.install|\.install_at|MidHook::create(?:_at)?|Patch::create(?:_at)?)\s*\(([^;]*?)\)\s*[;)]",
        )
        .unwrap(),
        owner_const: Regex::new(r"\{\s*[A-Za-z_][\w:.]*\s*,\s*-?\d+\s*\}").unwrap(),
        hook_lib_build: Regex::new(r"(?i)minhook|safetyhook|detours|polyhook").unwrap(),
        shared: Regex::new(r"(?:\b|[-/]D)CDAL_SHARED\b").unwrap(),
        cdal_lib: Regex::new(r"(?i)\bcdal\.lib\b|\bcdal::cdal\b|target_link_libraries\([^)]*\bcdal\b|-lcdal\b|\blibcdal(?:\.dll)?\.a\b").unwrap(),
        init: Regex::new(r"\bcdal::init\s*\(|\bcdal_init\s*\(").unwrap(),
        last_error: Regex::new(r"\blast_error\s*\(|\bcdal_last_error\s*\(").unwrap(),
        bsx_load: Regex::new(r"\bbsx_plugin_load\b").unwrap(),
        pack: Regex::new(r"\bcdal::Pack\b|\bcdal_pack_open\b").unwrap(),
        read_original: Regex::new(r"\bread_original\s*\(|\bcdal_hook_read_original\b").unwrap(),
        build_supports: Regex::new(r"\bcdal_build_supports\b|\bbuild_supports\s*\(").unwrap(),
        pack_sub32: Regex::new(r"\bread\s+sub32\b").unwrap(),
        pack_func_ops: Regex::new(r#""(?:func_start|find_in_func)\b"#).unwrap(),
        pack_find_ptr: Regex::new(r#""find_ptr""#).unwrap(),
        pack_store32: Regex::new(r#""\s*read\s+store32\s+[+-]?(?:0[xX][[:xdigit:]]+|[0-9]+)\s*""#).unwrap(),
        vtable_api: Regex::new(r"\bfind_vtable\s*\(|\bclass_name\s*\(|\bcdal_find_vtable\b|\bcdal_class_name\b").unwrap(),
        hooks_used: Regex::new(r"\bFunctionHook\b|\bMidHook\b|\bPatch::create|\bcdal_hook_|\bcdal_patch").unwrap(),
        function_hook_id: Regex::new(r"\.install\s*\(\s*ids::([A-Za-z_]\w*::[A-Za-z_]\w*)").unwrap(),
        mid_hook_id: Regex::new(r"MidHook::create\s*\(\s*ids::([A-Za-z_]\w*::[A-Za-z_]\w*)").unwrap(),
        pack_recipe: Regex::new(r#""(?:ptr|expect)\b"#).unwrap(),
        // PORTING.md recipe 9b's guard for a pack header that exists only once the pack is signed.
        pack_guard: Regex::new(r#"__has_include\s*\(\s*["<][^">]*-ids\.hpp[">]|\b\w*_HAS_PACK\b"#).unwrap(),
    })
}

fn item(id: &str, title: &str, state: State, detail: impl Into<String>, at: Vec<String>) -> Item {
    Item {
        id: id.into(),
        title: title.into(),
        state,
        detail: detail.into(),
        at,
    }
}

const BUILD_FILES: &[&str] = &[
    "cmakelists.txt",
    "premake5.lua",
    "xmake.lua",
    "meson.build",
    "build.zig",
    "cargo.toml",
    "makefile",
    "gnumakefile",
];

fn is_build_file(p: &Path) -> bool {
    let n = p.file_name().map(|n| n.to_string_lossy().to_lowercase()).unwrap_or_default();
    if BUILD_FILES.contains(&n.as_str()) || n.ends_with(".vcxproj") || n.ends_with(".props") || n.ends_with(".cmake") {
        return true;
    }
    let is_script = n.ends_with(".bat") || n.ends_with(".cmd") || n.ends_with(".ps1") || n.ends_with(".sh");
    is_script && (n.starts_with("build.") || n.starts_with("build_") || n.starts_with("build-"))
}

fn hit_at(b: &scan::BinaryHit) -> String {
    if b.line == 0 {
        b.file.clone()
    } else {
        format!("{}:{}", b.file, b.line)
    }
}

/// Runs the checks on a mod's source folder.
pub fn run(cat: &Catalog, root: &Path) -> Result<Report> {
    let r = res();
    let latest = cat.latest().map(|b| b.build.clone()).unwrap_or_default();
    let feats = features::read(cat, root)?;
    if let Some(script) = &feats.script {
        return Ok(run_lua(cat, root, script, &latest));
    }
    let rep = scan::scan(cat, root, false)?;

    // Read the mod's own source once (bundled libraries skipped as the scan does).
    let mut src = String::new();
    let mut src_files: Vec<(String, String)> = Vec::new();
    let mut build_text = String::new();
    let mut build_names: Vec<String> = Vec::new();
    let skip = |d: &str| scan::VENDOR_DIRS.contains(&d.to_lowercase().as_str()) || d.starts_with('.');
    let all = text::walk_checked(root, &skip)?;
    let mut shipped_dll: Vec<String> = Vec::new();
    for p in all.iter().filter(|p| !scan::is_generated(p)) {
        let ext = text::ext_lower(p);
        let rel = text::rel(root, p);
        if p.file_name().is_some_and(|n| n.eq_ignore_ascii_case("cdal.dll")) {
            shipped_dll.push(rel.clone());
        }
        if is_build_file(p) {
            if let Ok(t) = text::read_lossy(p) {
                build_text += &t;
                build_text.push('\n');
                build_names.push(rel.clone());
            }
        } else if [".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".inl", ".ipp", ".inc", ".ixx", ".cppm", ".tpp"]
            .contains(&ext.as_str())
        {
            if let Ok(t) = text::read_lossy(p) {
                let kept = scan::strip_left_out(&t);
                src += &kept;
                src.push('\n');
                src_files.push((rel, kept));
            }
        }
    }
    let is_bsx = r.bsx_load.is_match(&src);
    let flavor = if is_bsx { "bsx" } else { "cpp" };
    let uses_hooks = r.hooks_used.is_match(&src);
    let mut items = Vec::new();

    // 1. Start-up: what DllMain actually does (crate::startup), not only whether a process check exists.
    let startup_title = tr("DllMain only checks the process and starts a thread", &[]);
    let dm = crate::startup::read(&src_files);
    if is_bsx {
        items.push(item(
            "startup",
            &startup_title,
            State::Info,
            tr("A BSX plugin: BSX checks the process and starts CDAL for it.", &[]),
            vec![],
        ));
    } else if rep.dllmain.is_empty() {
        items.push(item(
            "startup",
            &startup_title,
            State::Warn,
            tr("No DllMain found. An ASI needs one that checks in_game_process() and starts a worker thread.", &[]),
            vec![],
        ));
    } else if !rep.game_check {
        items.push(item("startup", &startup_title, State::Fail, tr("DllMain doesn't check for CrimsonDesert.exe: ASI loaders also load mods into crashpad_handler.exe. Add in_game_process() (PORTING.md step 3).", &[]), rep.dllmain.clone()));
    } else {
        match dm.as_deref() {
            None | Some([]) => items.push(item(
                "startup",
                &startup_title,
                State::Warn,
                tr("Studio couldn't read DllMain's body. Look by eye: it may only check the process and start a thread (no cdal::init(), no hooks, no file work).", &[]),
                rep.dllmain.clone(),
            )),
            Some(list) => {
                let problems: Vec<&crate::startup::Problem> = list.iter().flat_map(|d| d.problems.iter()).collect();
                if !problems.is_empty() {
                    let mut calls: Vec<String> = Vec::new();
                    for p in &problems {
                        if !calls.contains(&p.call) {
                            calls.push(p.call.clone());
                        }
                    }
                    items.push(item(
                        "startup",
                        &startup_title,
                        State::Fail,
                        tr("DllMain, or a function it calls, does more than check the process and start a thread: {calls}. Move it into the worker thread (PORTING.md step 3).", &[("calls", calls.join(", "))]),
                        problems.iter().map(|p| p.at.clone()).collect(),
                    ));
                } else if !list.iter().any(|d| d.checks_process) {
                    items.push(item(
                        "startup",
                        &startup_title,
                        State::Warn,
                        tr("The CrimsonDesert.exe check is in the source, but DllMain doesn't call it. Make it DllMain's first check.", &[]),
                        list.iter().map(|d| d.at.clone()).collect(),
                    ));
                } else {
                    items.push(item(
                        "startup",
                        &startup_title,
                        State::Ok,
                        tr("DllMain checks for CrimsonDesert.exe and starts a thread, nothing else.", &[]),
                        list.iter().map(|d| d.at.clone()).collect(),
                    ));
                }
            }
        }
    }

    // 2. init + last_error.
    if is_bsx {
        items.push(item(
            "init",
            &tr("The thread calls cdal::init() and logs cdal::last_error()", &[]),
            State::Info,
            tr("BSX starts CDAL before loading plugins.", &[]),
            vec![],
        ));
    } else if !r.init.is_match(&src) {
        items.push(item(
            "init",
            &tr("The thread calls cdal::init() and logs cdal::last_error()", &[]),
            State::Fail,
            tr("No cdal::init() call found.", &[]),
            vec![],
        ));
    } else if !r.last_error.is_match(&src) {
        items.push(item(
            "init",
            &tr("The thread calls cdal::init() and logs cdal::last_error()", &[]),
            State::Warn,
            tr("cdal::init() is called, but cdal::last_error() is never logged when it fails.", &[]),
            vec![],
        ));
    } else {
        items.push(item(
            "init",
            &tr("The thread calls cdal::init() and logs cdal::last_error()", &[]),
            State::Ok,
            tr("Found both.", &[]),
            vec![],
        ));
    }

    // 3. require() per feature, and IDs outside every require().
    let mut used: BTreeSet<String> = BTreeSet::new();
    let mut retired: Vec<String> = Vec::new();
    for (rel, t) in &src_files {
        for (n, line) in text::splitlines(t).into_iter().enumerate() {
            let mut names: Vec<String> = Vec::new();
            for c in r.cpp_id.captures_iter(line) {
                if let Some(s) = cat.by_name(&c[1]).filter(|s| s.short_cpp() == &c[1]) {
                    names.push(s.name.clone());
                    if s.retired {
                        retired.push(format!("{rel}:{} {}", n + 1, s.name));
                    }
                }
            }
            for m in r.c_id.find_iter(line) {
                if let Some(s) = cat.by_name(m.as_str()).filter(|s| s.c == m.as_str()) {
                    names.push(s.name.clone());
                    if s.retired {
                        retired.push(format!("{rel}:{} {}", n + 1, s.name));
                    }
                }
            }
            used.extend(names);
        }
    }
    let required: BTreeSet<String> = feats.features.iter().flat_map(|f| f.ids.iter().cloned()).collect();
    let outside: Vec<String> = used.difference(&required).cloned().collect();
    if feats.features.is_empty() {
        items.push(item(
            "require",
            &tr("Each feature has one require() with all its IDs", &[]),
            if used.is_empty() { State::Warn } else { State::Fail },
            if used.is_empty() {
                tr("No CDAL IDs used yet.", &[])
            } else {
                tr(
                    "{n} ID(s) used but no require() call: a missing ID must switch the feature off with a log line.",
                    &[("n", used.len().to_string())],
                )
            },
            vec![],
        ));
    } else if !outside.is_empty() {
        items.push(item(
            "require",
            &tr("Each feature has one require() with all its IDs", &[]),
            State::Warn,
            tr("{count} feature(s). Used but in no require(): {ids}.", &[("count", (feats.features.len()).to_string()), ("ids", (outside.join(", ")).to_string())]),
            feats.features.iter().filter_map(|f| f.at.clone()).collect(),
        ));
    } else {
        items.push(item(
            "require",
            &tr("Each feature has one require() with all its IDs", &[]),
            State::Ok,
            tr("{count} feature(s), every ID used is required.", &[("count", (feats.features.len()).to_string())]),
            feats.features.iter().filter_map(|f| f.at.clone()).collect(),
        ));
    }
    if !retired.is_empty() {
        items.push(item(
            "retired",
            &tr("No retired IDs", &[]),
            State::Fail,
            tr("These IDs are retired; their descriptions in docs/reference/ids.md say what replaces them.", &[]),
            retired,
        ));
    }
    let no_value: Vec<String> = used
        .iter()
        .filter(|n| cat.by_name(n).is_some_and(|s| !s.retired && s.value_on(&latest).is_none()))
        .cloned()
        .collect();
    let feature_of = |id: &str| -> Vec<String> {
        feats.features.iter().filter(|f| f.ids.iter().any(|i| i == id)).map(|f| f.name.clone()).collect()
    };
    if !no_value.is_empty() {
        let named: Vec<String> = no_value
            .iter()
            .map(|n| match feature_of(n).as_slice() {
                [] => n.clone(),
                fs => format!("{n} ({})", fs.join(", ")),
            })
            .collect();
        items.push(item(
            "novalue",
            &tr("IDs with no value on the newest build", &[]),
            State::Warn,
            tr("{ids} has no stored value on {latest}: the feature that needs it is off there (require() switches it off, or a scan finds it). Keep the feature. Rule 10.", &[("ids", named.join(", ")), ("latest", latest.clone())]),
            vec![],
        ));
    }

    // 4. No game addresses left.
    let mut at: Vec<String> = rep.patterns.iter().map(|p| format!("{}:{}", p.file, p.line)).collect();
    at.extend(rep.values.iter().map(|v| format!("{}:{}", v.file, v.line)));
    at.dedup();
    items.push(if at.is_empty() {
        item(
            "addresses",
            &tr("No game address, RVA or byte pattern left", &[]),
            State::Ok,
            tr("None found by the scan (a text scan: byte arrays and macros need a look by eye).", &[]),
            vec![],
        )
    } else {
        item(
            "addresses",
            &tr("No game address, RVA or byte pattern left", &[]),
            State::Fail,
            tr("{patterns} pattern(s) and {values} hardcoded address(es) left. Move them to CDAL IDs or the site pack.", &[("patterns", (rep.patterns.len()).to_string()), ("values", (rep.values.len()).to_string())]),
            at,
        )
    });

    // 5. Hooks through cdal::hooks, with an owner.
    let non_setup_game_hooks: Vec<&scan::HookHit> = rep
        .hooks
        .iter()
        .filter(|h| !h.what.contains("DirectX") && !h.what.contains("DLL export") && h.what != "MinHook set-up")
        .collect();
    let has_kept_non_game_hook = rep
        .hooks
        .iter()
        .any(|h| h.what.contains("DirectX") || h.what.contains("DLL export"));
    let game_hooks: Vec<&scan::HookHit> = if non_setup_game_hooks.is_empty() && has_kept_non_game_hook {
        vec![]
    } else {
        rep.hooks
            .iter()
            .filter(|h| !h.what.contains("DirectX") && !h.what.contains("DLL export"))
            .collect()
    };
    let mut no_owner: Vec<String> = Vec::new();
    for (rel, t) in &src_files {
        // Commented-out code isn't a hook: blank those lines, keeping the line numbers.
        let code: String = t
            .lines()
            .map(|l| if l.trim_start().starts_with("//") { "" } else { l })
            .collect::<Vec<_>>()
            .join("\n");
        for c in r.install.captures_iter(&code) {
            let args = &c[1];
            // `{"Mod Name", 0}`, an Options value, an owner() helper, or `{kModName, 0}` with the name in a constant.
            if !(args.contains("{\"") || args.contains("Options") || args.contains("owner") || r.owner_const.is_match(args)) {
                let line = code[..c.get(0).unwrap().start()].matches('\n').count() + 1;
                no_owner.push(format!("{rel}:{line}"));
            }
        }
    }
    items.push(if !game_hooks.is_empty() {
        item(
            "hooks",
            &tr("Every game hook and patch goes through cdal::hooks with an owner", &[]),
            State::Fail,
            tr("{count} hook or patch call(s) outside CDAL (MinHook, SafetyHook, Detours, VirtualProtect...).", &[("count", (game_hooks.len()).to_string())]),
            game_hooks.iter().map(|h| format!("{}:{}", h.file, h.line)).collect(),
        )
    } else if !no_owner.is_empty() {
        item(
            "hooks",
            &tr("Every game hook and patch goes through cdal::hooks with an owner", &[]),
            State::Warn,
            tr("These installs don't pass {\"Mod Name\", 0} as the owner (or Studio can't see it).", &[]),
            no_owner,
        )
    } else if uses_hooks {
        item(
            "hooks",
            &tr("Every game hook and patch goes through cdal::hooks with an owner", &[]),
            State::Ok,
            tr("All hooks go through cdal::hooks. Check each result is tested and logged.", &[]),
            vec![],
        )
    } else {
        item(
            "hooks",
            &tr("Every game hook and patch goes through cdal::hooks with an owner", &[]),
            State::Info,
            tr("The mod doesn't hook or patch.", &[]),
            vec![],
        )
    });

    // 6. Hook libraries removed from the build.
    items.push(if build_names.is_empty() {
        item(
            "hooklibs",
            &tr("MinHook, SafetyHook or Detours removed from the build", &[]),
            State::Info,
            tr("No build file found (CMakeLists.txt, .vcxproj...).", &[]),
            vec![],
        )
    } else if r.hook_lib_build.is_match(&build_text) {
        item(
            "hooklibs",
            &tr("MinHook, SafetyHook or Detours removed from the build", &[]),
            if game_hooks.is_empty() { State::Warn } else { State::Info },
            tr("The build still names a hook library. Remove it if nothing else (a DirectX hook) uses it.", &[]),
            build_names.clone(),
        )
    } else {
        item(
            "hooklibs",
            &tr("MinHook, SafetyHook or Detours removed from the build", &[]),
            State::Ok,
            tr("No hook library in the build files.", &[]),
            vec![],
        )
    });

    // 7. CDAL_SHARED + cdal.lib, and no cdal.dll shipped.
    let shared = r.shared.is_match(&build_text) || r.shared.is_match(&src);
    let lib = r.cdal_lib.is_match(&build_text) || src.contains("pragma comment(lib, \"cdal");
    items.push(match (uses_hooks || is_bsx, shared, lib) {
        (_, true, true) => item(
            "build",
            &tr("The build defines CDAL_SHARED and links cdal.lib", &[]),
            State::Ok,
            tr("Both found.", &[]),
            build_names.clone(),
        ),
        (false, _, _) => item(
            "build",
            &tr("The build defines CDAL_SHARED and links cdal.lib", &[]),
            State::Info,
            tr("No hooks: header-only mode works too. Use the shared mode when in doubt.", &[]),
            build_names.clone(),
        ),
        (true, s, l) => item(
            "build",
            &tr("The build defines CDAL_SHARED and links cdal.lib", &[]),
            State::Fail,
            tr("Hooks need both.{shared}{lib}", &[("shared", if s { String::new() } else { tr(" CDAL_SHARED not found.", &[]) }), ("lib", if l { String::new() } else { tr(" cdal.lib not linked.", &[]) })]),
            build_names.clone(),
        ),
    });
    let shipped: Vec<String> = shipped_dll
        .into_iter()
        .filter(|p| !p.to_lowercase().contains("sdk"))
        .collect();
    items.push(if shipped.is_empty() {
        item(
            "nodll",
            &tr("The mod doesn't ship cdal.dll", &[]),
            State::Ok,
            tr("No cdal.dll in the mod's folders.", &[]),
            vec![],
        )
    } else {
        item(
            "nodll",
            &tr("The mod doesn't ship cdal.dll", &[]),
            State::Warn,
            tr("A cdal.dll sits in the mod's folders: players install CDAL once; don't package it.", &[]),
            shipped,
        )
    });

    // Other programs the mod carries or loads, and exe pins (scan's `binaries`).
    let mut left: Vec<Left> = Vec::new();
    let groups = scan::binary_groups(&rep.binaries);
    let parts: Vec<&(&str, Vec<&scan::BinaryHit>)> = groups.iter().filter(|(g, _)| *g != "pin").collect();
    if !parts.is_empty() {
        // Red while the mod still loads it (or writes into another mod); yellow once only the file is left.
        let loaded = parts.iter().any(|(_, bs)| bs.iter().any(|b| b.kind != "file"));
        let names: Vec<String> = parts
            .iter()
            .map(|(_, bs)| if bs[0].name.is_empty() { tr("a program Studio can't name", &[]) } else { bs[0].name.clone() })
            .collect();
        items.push(item(
            "binaries",
            &tr("No other program is carried or loaded unported", &[]),
            if loaded { State::Fail } else { State::Warn },
            if loaded {
                tr("The mod loads or writes into another program: {names}. That is a mod of its own: port its source too (PORTING.md recipe 12), or remove the code that loads it and that part stays off.", &[("names", names.join(", "))])
            } else {
                tr("The mod's folder still holds {names}, but nothing loads it. Leave it out of what you ship.", &[("names", names.join(", "))])
            },
            parts.iter().flat_map(|(_, bs)| bs.iter().map(|b| hit_at(b))).collect(),
        ));
        for ((g, bs), name) in parts.iter().zip(&names) {
            if bs.iter().all(|b| b.kind == "file") {
                continue;
            }
            left.push(Left {
                text: if *g == "other_mod" {
                    tr("The mod writes into another mod's memory ({name}). Don't: port that part from its source, or leave it off.", &[("name", name.clone())])
                } else {
                    tr("The mod uses {name}, a program of its own that isn't ported. Port its source too, or remove the code that loads it; until then that part stays off.", &[("name", name.clone())])
                },
                kind: "part".into(),
                feature: String::new(),
                mod_page_note: String::new(),
                url: String::new(),
                at: bs.iter().map(|b| hit_at(b)).collect(),
            });
        }
    }
    let pins: Vec<String> = rep.binaries.iter().filter(|b| b.kind == "pin").map(hit_at).collect();
    if !pins.is_empty() {
        items.push(item(
            "pin",
            &tr("No check of the game exe's hash or version", &[]),
            State::Fail,
            tr("The mod checks the game exe's hash, version, timestamp or size, so it stops on the next game update. Remove the check: CDAL says which game build runs (PORTING.md step 7).", &[]),
            pins.clone(),
        ));
        left.push(Left {
            text: tr("Remove the check of the game exe's hash or version: the mod would stop on every game update.", &[]),
            kind: "pin".into(),
            feature: String::new(),
            mod_page_note: String::new(),
            url: String::new(),
            at: pins,
        });
    }

    // A feature waiting for a site pack that doesn't exist yet, or was never signed.
    let pack_code: Vec<String> = src_files
        .iter()
        .flat_map(|(rel, t)| {
            text::splitlines(t)
                .into_iter()
                .enumerate()
                .filter(|(_, l)| r.pack_guard.is_match(l) || r.pack.is_match(l))
                .map(|(n, _)| format!("{rel}:{}", n + 1))
                .collect::<Vec<_>>()
        })
        .collect();
    if !pack_code.is_empty() {
        let packs: Vec<&std::path::PathBuf> =
            all.iter().filter(|p| p.file_name().is_some_and(|n| n.eq_ignore_ascii_case("pack.json"))).collect();
        let signed = packs.iter().any(|p| {
            p.parent().and_then(|d| std::fs::read_dir(d).ok()).is_some_and(|rd| {
                rd.flatten().any(|e| e.file_name().to_string_lossy().to_lowercase().ends_with("-ids.hpp"))
            })
        });
        let (state, detail, todo) = if packs.is_empty() {
            (
                State::Fail,
                tr("The code waits for a site pack, but the mod has no pack.json, so those features never run.", &[]),
                tr("Make the mod's site pack (pack.json, docs/guides/PACKS.md), or request the IDs it would hold: until then the features that need it are off.", &[]),
            )
        } else if !signed {
            (
                State::Warn,
                tr("pack.json is there but was never signed, so the pack's header and data don't exist yet and those features are off.", &[]),
                tr("Sign the site pack once on its reference game build: run tools\\pack.ps1 -Pack <your pack folder> (docs/guides/PACKS.md).", &[]),
            )
        } else {
            (State::Ok, tr("The site pack has a pack.json and was signed.", &[]), String::new())
        };
        items.push(item("pack", &tr("Site pack code has a signed pack", &[]), state, detail, pack_code.clone()));
        if !todo.is_empty() {
            left.push(Left { text: todo, kind: "pack".into(), feature: String::new(), mod_page_note: String::new(), url: String::new(), at: pack_code });
        }
    }

    // Requires CDAL x.y.
    let pack_recipes = all
        .iter()
        .filter(|p| p.file_name().is_some_and(|n| n == "pack.json"))
        .any(|p| text::read_lossy(p).map(|t| r.pack_recipe.is_match(&t)).unwrap_or(false));
    let fh: BTreeSet<&str> = r
        .function_hook_id
        .captures_iter(&src)
        .map(|c| c.get(1).unwrap().as_str())
        .collect();
    let shared_site = r
        .mid_hook_id
        .captures_iter(&src)
        .any(|c| fh.contains(c.get(1).unwrap().as_str()));
    let uses_pack = r.pack.is_match(&src) || feats.site_pack;
    let pack_sub32 = all
        .iter()
        .filter(|p| p.file_name().is_some_and(|n| n == "pack.json"))
        .any(|p| text::read_lossy(p).map(|t| r.pack_sub32.is_match(&t)).unwrap_or(false));
    let pack_func_ops = all
        .iter()
        .filter(|p| p.file_name().is_some_and(|n| n == "pack.json"))
        .any(|p| text::read_lossy(p).map(|t| r.pack_func_ops.is_match(&t)).unwrap_or(false));
    let pack_find_ptr = all
        .iter()
        .filter(|p| p.file_name().is_some_and(|n| n == "pack.json"))
        .any(|p| text::read_lossy(p).map(|t| r.pack_find_ptr.is_match(&t)).unwrap_or(false));
    let needs_store32 = uses_pack && all
        .iter()
        .filter(|p| p.file_name().is_some_and(|n| n == "pack.json"))
        .any(|p| text::read_lossy(p).map(|t| r.pack_store32.is_match(&t)).unwrap_or(false));
    let (ver, why) = if needs_store32 {
        ("0.9.2", tr("its site pack uses a read store32 recipe", &[]))
    } else if uses_pack && pack_find_ptr {
        ("0.9", tr("its site pack uses a find_ptr recipe", &[]))
    } else if uses_pack && pack_func_ops {
        ("0.8", tr("its site pack uses a func_start or find_in_func recipe", &[]))
    } else if r.build_supports.is_match(&src) {
        ("0.7", tr("uses build_supports", &[]))
    } else if uses_pack && pack_sub32 {
        ("0.7", tr("its site pack uses a read sub32 recipe", &[]))
    } else if r.read_original.is_match(&src) {
        ("0.6", tr("uses read_original", &[]))
    } else if shared_site {
        ("0.5", tr("a function hook and a mid hook share an address", &[]))
    } else if uses_pack && pack_recipes {
        ("0.5", tr("its site pack uses ptr or expect recipes", &[]))
    } else if uses_pack {
        ("0.4", tr("it uses a site pack", &[]))
    } else if r.vtable_api.is_match(&src) {
        ("0.3", tr("uses find_vtable or class_name", &[]))
    } else {
        ("0.2", tr("uses IDs and hooks only", &[]))
    };
    let mod_page_line = format!("Requires CDAL {ver} or later (install it once from the CDAL releases page; don't bundle cdal.dll).");

    // What's left: IDs to request, then what the agent said, then the other red lines.
    let mod_name = crate::autoport::load(root).map(|s| s.plan.mod_name).unwrap_or_default();
    let mut requests: Vec<Left> = Vec::new();
    for n in &no_value {
        let fs = feature_of(n);
        let feature = fs.join(", ");
        requests.push(Left {
            text: if feature.is_empty() {
                tr("A feature is off on game build {build}, because CDAL has no address for {id} there. Request it, or wait for the next CDAL data update.", &[("build", latest.clone()), ("id", n.clone())])
            } else {
                tr("{feature} is off on game build {build}, because CDAL has no address for {id} there. Request it, or wait for the next CDAL data update.", &[("feature", feature.clone()), ("build", latest.clone()), ("id", n.clone())])
            },
            kind: "request".into(),
            mod_page_note: String::new(),
            url: crate::autoport::value_request_url(cat, n, &latest, &mod_name, &feature),
            feature,
            at: vec![],
        });
    }
    left.splice(0..0, requests);
    let mut notes: Vec<Left> = Vec::new();
    let handover = crate::handover::read(root);
    if let Some(h) = &handover {
        for l in &h.off {
            left.push(Left {
                text: tr("The agent says this is off: {line}", &[("line", l.clone())]),
                kind: "agent".into(),
                feature: String::new(),
                mod_page_note: l.clone(),
                url: String::new(),
                at: vec![crate::plan::HANDOVER_FILE.into()],
            });
        }
        for l in &h.could_not {
            notes.push(Left {
                text: tr("The agent couldn't do this: {line}", &[("line", l.clone())]),
                kind: "note".into(),
                feature: String::new(),
                mod_page_note: String::new(),
                url: String::new(),
                at: vec![crate::plan::HANDOVER_FILE.into()],
            });
        }
    }
    let covered = ["binaries", "pin", "pack", "novalue"];
    let fails: Vec<&Item> = items.iter().filter(|i| i.state == State::Fail && !covered.contains(&i.id.as_str())).collect();
    for i in &fails {
        left.push(Left { text: tr("Fix: {title}. {detail}", &[("title", i.title.clone()), ("detail", i.detail.clone())]), kind: "fix".into(), feature: String::new(), mod_page_note: String::new(), url: String::new(), at: i.at.clone() });
    }
    if handover.as_ref().is_some_and(|h| h.says_fully) && items.iter().any(|i| i.state == State::Fail) {
        left.insert(0, Left {
            text: tr("The agent's handover says the mod is fully ported, but Check still finds red lines. Ask the agent to fix them.", &[]),
            kind: "agent".into(),
            feature: String::new(),
            mod_page_note: String::new(),
            url: String::new(),
            at: vec![crate::plan::HANDOVER_FILE.into()],
        });
    }
    let started = !used.is_empty() || r.init.is_match(&src) || r.hooks_used.is_match(&src);
    let verdict = if !started && !is_bsx { "not" } else if left.is_empty() { "fully" } else { "partly" };
    Ok(Report {
        flavor: flavor.into(),
        verdict: verdict.into(),
        left,
        notes,
        items,
        requires_cdal: ver.into(),
        requires_reason: why,
        mod_page_line,
        ids_used: used.into_iter().collect(),
    })
}

fn lua_uses_has(uses: &[String], cap: &str) -> bool {
    uses.iter().any(|u| u == cap)
}

fn find_lua_locs(sources: &[(String, String)], needles: &[&str]) -> Vec<String> {
    let mut locs = Vec::new();
    for (rel, content) in sources {
        for (idx, line) in content.lines().enumerate() {
            if needles.iter().any(|n| line.contains(n)) {
                locs.push(format!("{rel}:{}", idx + 1));
                if locs.len() >= 8 {
                    return locs;
                }
            }
        }
    }
    locs
}

fn check_long_bracket(b: &[u8], i: usize) -> Option<(usize, usize)> {
    if i >= b.len() || b[i] != b'[' {
        return None;
    }
    let mut j = i + 1;
    while j < b.len() && b[j] == b'=' {
        j += 1;
    }
    if j < b.len() && b[j] == b'[' {
        Some((j - i - 1, j + 1))
    } else {
        None
    }
}

fn find_closing_long_bracket(b: &[u8], mut i: usize, eqs: usize, line: &mut usize) -> Option<usize> {
    while i < b.len() {
        if b[i] == b'\n' {
            *line += 1;
            i += 1;
            continue;
        }
        if b[i] == b']' {
            let mut k = 0usize;
            while i + 1 + k < b.len() && b[i + 1 + k] == b'=' && k < eqs {
                k += 1;
            }
            if k == eqs && i + 1 + k < b.len() && b[i + 1 + k] == b']' {
                return Some(i + 2 + k);
            }
        }
        i += 1;
    }
    None
}

fn check_lua_syntax(sources: &[(String, String)]) -> (Vec<String>, Vec<String>) {
    #[derive(Clone, Copy, PartialEq, Eq)]
    enum BlockKind {
        Function,
        If,
        Loop,
        Do,
        Repeat,
    }
    let mut errs = Vec::new();
    let mut locs = Vec::new();
    for (rel, src) in sources {
        let b = src.as_bytes();
        let mut i = 0usize;
        let mut line = 1usize;
        let mut delims: Vec<(u8, usize)> = Vec::new();
        let mut blocks: Vec<(BlockKind, usize)> = Vec::new();
        let mut pending_loop_do = false;

        'scan: while i < b.len() {
            let ch = b[i];
            if ch == b'\n' {
                line += 1;
                i += 1;
                continue;
            }
            if ch == b'-' && i + 1 < b.len() && b[i + 1] == b'-' {
                if let Some((eqs, after)) = check_long_bracket(b, i + 2) {
                    let start_line = line;
                    if let Some(end_idx) = find_closing_long_bracket(b, after, eqs, &mut line) {
                        i = end_idx;
                        continue;
                    }
                    errs.push(format!("{rel}:{start_line}: unclosed block comment"));
                    locs.push(format!("{rel}:{start_line}"));
                    break 'scan;
                }
                while i < b.len() && b[i] != b'\n' {
                    i += 1;
                }
                continue;
            }
            if ch == b'\'' || ch == b'"' {
                let q = ch;
                let start_line = line;
                i += 1;
                let mut closed = false;
                while i < b.len() {
                    if b[i] == b'\\' && i + 1 < b.len() {
                        if b[i + 1] == b'\r' && i + 2 < b.len() && b[i + 2] == b'\n' {
                            line += 1;
                            i += 3;
                            continue;
                        }
                        if b[i + 1] == b'\n' {
                            line += 1;
                        }
                        i += 2;
                        continue;
                    }
                    if b[i] == b'\n' {
                        break;
                    }
                    if b[i] == q {
                        i += 1;
                        closed = true;
                        break;
                    }
                    i += 1;
                }
                if !closed {
                    errs.push(format!("{rel}:{start_line}: unclosed string literal"));
                    locs.push(format!("{rel}:{start_line}"));
                    break 'scan;
                }
                continue;
            }
            if let Some((eqs, after)) = check_long_bracket(b, i) {
                let start_line = line;
                if let Some(end_idx) = find_closing_long_bracket(b, after, eqs, &mut line) {
                    i = end_idx;
                    continue;
                }
                errs.push(format!("{rel}:{start_line}: unclosed long string [[...]]"));
                locs.push(format!("{rel}:{start_line}"));
                break 'scan;
            }
            if matches!(ch, b'(' | b'[' | b'{') {
                delims.push((ch, line));
                i += 1;
                continue;
            }
            if matches!(ch, b')' | b']' | b'}') {
                let want = match ch {
                    b')' => b'(',
                    b']' => b'[',
                    _ => b'{',
                };
                match delims.pop() {
                    Some((got, _)) if got == want => {}
                    Some((got, open_line)) => {
                        errs.push(format!(
                            "{rel}:{line}: '{}' closes '{}' opened on line {open_line}",
                            ch as char, got as char
                        ));
                        locs.push(format!("{rel}:{line}"));
                        break 'scan;
                    }
                    None => {
                        errs.push(format!("{rel}:{line}: unmatched '{}'", ch as char));
                        locs.push(format!("{rel}:{line}"));
                        break 'scan;
                    }
                }
                i += 1;
                continue;
            }
            if ch.is_ascii_alphabetic() || ch == b'_' {
                let start = i;
                while i < b.len() && (b[i].is_ascii_alphanumeric() || b[i] == b'_') {
                    i += 1;
                }
                let prev_member = start > 0 && (b[start - 1] == b':' || (b[start - 1] == b'.' && !(start >= 2 && b[start - 2] == b'.')));
                if !prev_member {
                    let word = &src[start..i];
                    match word {
                        "function" => {
                            pending_loop_do = false;
                            blocks.push((BlockKind::Function, line));
                        }
                        "if" => {
                            pending_loop_do = false;
                            blocks.push((BlockKind::If, line));
                        }
                        "for" | "while" => {
                            pending_loop_do = true;
                            blocks.push((BlockKind::Loop, line));
                        }
                        "do" => {
                            if pending_loop_do {
                                pending_loop_do = false;
                            } else {
                                blocks.push((BlockKind::Do, line));
                            }
                        }
                        "repeat" => {
                            pending_loop_do = false;
                            blocks.push((BlockKind::Repeat, line));
                        }
                        "until" => {
                            pending_loop_do = false;
                            match blocks.pop() {
                                Some((BlockKind::Repeat, _)) => {}
                                Some((_, open_line)) => {
                                    errs.push(format!("{rel}:{line}: 'until' does not match block opened on line {open_line}"));
                                    locs.push(format!("{rel}:{line}"));
                                    break 'scan;
                                }
                                None => {
                                    errs.push(format!("{rel}:{line}: unexpected 'until'"));
                                    locs.push(format!("{rel}:{line}"));
                                    break 'scan;
                                }
                            }
                        }
                        "end" => {
                            pending_loop_do = false;
                            match blocks.pop() {
                                Some((BlockKind::Repeat, open_line)) => {
                                    errs.push(format!("{rel}:{line}: 'end' cannot close 'repeat' from line {open_line} (use 'until')"));
                                    locs.push(format!("{rel}:{line}"));
                                    break 'scan;
                                }
                                Some(_) => {}
                                None => {
                                    errs.push(format!("{rel}:{line}: unexpected 'end'"));
                                    locs.push(format!("{rel}:{line}"));
                                    break 'scan;
                                }
                            }
                        }
                        _ => {}
                    }
                }
                continue;
            }
            i += 1;
        }
        if errs.is_empty() {
            if let Some((ch, open_line)) = delims.pop() {
                errs.push(format!("{rel}:{open_line}: unclosed '{}'", ch as char));
                locs.push(format!("{rel}:{open_line}"));
            } else if let Some((bk, open_line)) = blocks.pop() {
                let name = match bk {
                    BlockKind::Function => "function",
                    BlockKind::If => "if",
                    BlockKind::Loop => "for/while",
                    BlockKind::Do => "do",
                    BlockKind::Repeat => "repeat",
                };
                errs.push(format!("{rel}:{open_line}: unclosed '{name}' block (missing 'end')"));
                locs.push(format!("{rel}:{open_line}"));
            }
        }
        if errs.len() >= 6 {
            break;
        }
    }
    (errs, locs)
}

fn scan_lua_cdal_ids(
    cat: &Catalog,
    s: &features::Script,
    sources: &[(String, String)],
) -> (Vec<String>, Vec<String>, Vec<String>, Vec<String>) {
    static ID_RE: OnceLock<Regex> = OnceLock::new();
    let re = ID_RE.get_or_init(|| {
        Regex::new(r#"\bcdal\.(?:address|value|rule|patch|status)\s*\(\s*["']([A-Za-z_][A-Za-z0-9_:]+)["']"#).unwrap()
    });
    let mut bad_ids = BTreeSet::new();
    let mut bad_locs = Vec::new();
    let mut missing_ids = BTreeSet::new();
    let mut missing_locs = Vec::new();
    for (rel, src) in sources {
        for (idx, line) in src.lines().enumerate() {
            let trimmed = line.trim_start();
            if trimmed.starts_with("--") {
                continue;
            }
            for cap in re.captures_iter(line) {
                let id_name = &cap[1];
                let loc = format!("{rel}:{}", idx + 1);
                match cat.by_name(id_name).filter(|x| x.name == id_name || x.short_cpp() == id_name) {
                    None => {
                        bad_ids.insert(id_name.to_string());
                        if !bad_locs.contains(&loc) && bad_locs.len() < 8 {
                            bad_locs.push(loc);
                        }
                    }
                    Some(x) if x.retired => {
                        bad_ids.insert(format!("{id_name} (retired)"));
                        if !bad_locs.contains(&loc) && bad_locs.len() < 8 {
                            bad_locs.push(loc);
                        }
                    }
                    Some(_) => {
                        if !s.needs_ids.iter().any(|n| n == id_name) {
                            missing_ids.insert(id_name.to_string());
                            if !missing_locs.contains(&loc) && missing_locs.len() < 8 {
                                missing_locs.push(loc);
                            }
                        }
                    }
                }
            }
        }
    }
    (
        bad_ids.into_iter().collect(),
        bad_locs,
        missing_ids.into_iter().collect(),
        missing_locs,
    )
}

fn valid_manifest_str(v: &serde_json::Value) -> bool {
    v.as_str().is_some_and(|st| {
        !st.is_empty() && st.len() <= 256 && !st.chars().any(|c| c < ' ' || c == '\x7f')
    })
}

fn safe_manifest_rel(p: &str) -> bool {
    if p.is_empty() || p.len() > 240 || p.contains(':') {
        return false;
    }
    if p.starts_with('/') || p.starts_with('\\') {
        return false;
    }
    let parts: Vec<&str> = p.split(['/', '\\']).collect();
    parts.len() <= 8
        && parts.iter().all(|part| {
            !part.is_empty()
                && part.len() <= 80
                && *part != "."
                && *part != ".."
                && !part.ends_with('.')
                && !part.ends_with(' ')
                && part.bytes().all(|b| b.is_ascii_alphanumeric() || matches!(b, b'_' | b'.' | b' ' | b'-'))
        })
}

fn validate_script_manifest(root: &Path, s: &features::Script, api: u32) -> Option<String> {
    let sj_path = root.join("script.json");
    let raw = match std::fs::read(&sj_path) {
        Ok(b) => b,
        Err(e) => return Some(format!("could not read script.json: {e}")),
    };
    if raw.len() > 65536 {
        return Some("script.json exceeds 65,536 bytes.".into());
    }
    let val: serde_json::Value = match serde_json::from_slice(&raw) {
        Ok(v) => v,
        Err(e) => return Some(format!("invalid JSON in script.json: {e}")),
    };
    let Some(obj) = val.as_object() else {
        return Some("script.json root must be a JSON object.".into());
    };
    const VALID_KEYS: &[&str] = &[
        "name", "version", "author", "needs_ids", "needs_plugins", "packs",
        "lua_api", "uses", "requires", "changes", "native", "data_only",
    ];
    const VALID_CAPS: &[&str] = &[
        "player", "snapshots", "positions", "inventory", "definitions", "world",
        "bus", "ui", "hud", "blood", "physics", "combat", "camera", "photo",
        "server_stats", "server_commands",
    ];
    for (k, v) in obj {
        if !VALID_KEYS.contains(&k.as_str()) {
            return Some(format!("script.json has unknown key {k:?}."));
        }
        match k.as_str() {
            "name" | "version" | "author" => {
                if !valid_manifest_str(v) {
                    return Some(format!("script.json {k:?} must be a non-empty string (<= 256 bytes, no control characters)."));
                }
            }
            "lua_api" => {
                if !v.as_u64().is_some_and(|n| (1..=10).contains(&n)) {
                    return Some("script.json \"lua_api\" must be an integer 1..10.".into());
                }
            }
            "changes" | "native" | "data_only" => {
                if !v.is_boolean() {
                    return Some(format!("script.json {k:?} must be boolean true or false."));
                }
            }
            "needs_ids" | "needs_plugins" | "packs" | "uses" | "requires" => {
                let Some(arr) = v.as_array() else {
                    return Some(format!("script.json {k:?} must be an array."));
                };
                let limit = if k == "uses" { 32 } else { 128 };
                if arr.len() > limit {
                    return Some(format!("script.json {k:?} exceeds {limit}-entry limit."));
                }
                let mut seen = BTreeSet::new();
                for item in arr {
                    if !valid_manifest_str(item) {
                        return Some(format!("script.json {k:?} entries must be non-empty strings (<= 256 bytes, no control characters)."));
                    }
                    let st = item.as_str().unwrap_or("");
                    if !seen.insert(st.to_string()) {
                        return Some(format!("script.json {k:?} contains duplicate entry {st:?}."));
                    }
                    if k == "uses" && !VALID_CAPS.contains(&st) {
                        return Some(format!("script.json \"uses\" has unknown capability {st:?}."));
                    }
                    if k == "packs" && !safe_manifest_rel(st) {
                        return Some(format!("script.json \"packs\" has unsafe relative path {st:?}."));
                    }
                    if k == "requires" && (st.contains('/') || st.contains('\\') || !safe_manifest_rel(st)) {
                        return Some(format!("script.json \"requires\" must list script folder names without slashes ({st:?})."));
                    }
                }
            }
            _ => {}
        }
    }
    if s.name.trim().is_empty() || s.version.trim().is_empty() {
        return Some("script.json \"name\" and \"version\" are required non-empty strings.".into());
    }
    if (s.changes || s.native) && api < 3 {
        return Some("script.json \"changes\" and \"native\" require \"lua_api\": 3+.".into());
    }
    if !s.uses.is_empty() && api < 4 {
        return Some("script.json \"uses\" requires \"lua_api\": 4+.".into());
    }
    if !s.requires.is_empty() && api < 4 {
        return Some("script.json \"requires\" requires \"lua_api\": 4+.".into());
    }
    if s.uses.iter().any(|u| u == "server_commands" || u == "server_stats") && !s.changes {
        return Some("script.json \"uses\" server_commands/server_stats requires \"changes\": true.".into());
    }
    if s.data_only && (!s.changes || api < 4) {
        return Some(format!("{} {} declares data_only=true, which requires lua_api 4+ and changes=true.", s.name, s.version));
    }
    None
}

fn run_lua(cat: &Catalog, root: &Path, s: &features::Script, latest: &str) -> Report {
    let mut items = Vec::new();
    let mut unknown = Vec::new();
    let mut retired = Vec::new();
    let mut no_value = Vec::new();
    for n in &s.needs_ids {
        match cat.by_name(n).filter(|x| x.name == *n || x.short_cpp() == n) {
            None => unknown.push(n.clone()),
            Some(x) if x.retired => retired.push(n.clone()),
            Some(x) if x.value_on(latest).is_none() => no_value.push(n.clone()),
            _ => {}
        }
    }
    let api = s.lua_api.unwrap_or(1);
    let main_lua = root.join("main.lua");
    let tweaks_json = root.join("tweaks.json");
    let has_main = main_lua.is_file();
    let has_tweaks = tweaks_json.is_file();
    let entry_ok = has_main || (s.data_only && has_tweaks);
    let manifest_err = validate_script_manifest(root, s, api);

    items.push(item(
        "manifest",
        &tr("script.json is complete", &[]),
        if manifest_err.is_some() { State::Fail } else { State::Ok },
        manifest_err.unwrap_or_else(|| {
            tr("{name} {version} (Lua API {api}).", &[("name", (s.name).to_string()), ("version", (s.version).to_string()), ("api", api.to_string())])
        }),
        vec!["script.json".into()],
    ));
    items.push(if has_main {
        item("entry", "main.lua or data_only tweaks.json exists", State::Ok, "main.lua present.", vec!["main.lua".into()])
    } else if entry_ok {
        item("entry", "main.lua or data_only tweaks.json exists", State::Ok, "data_only pack uses tweaks.json.", vec!["tweaks.json".into()])
    } else {
        item("entry", "main.lua or data_only tweaks.json exists", State::Fail, "Missing main.lua in the script folder (or tweaks.json with data_only=true).", vec!["script.json".into()])
    });
    if let Ok(meta) = std::fs::metadata(&main_lua) {
        let bytes = meta.len();
        let (state, detail, at) = if bytes > 65536 {
            (
                State::Fail,
                format!("main.lua is {bytes} bytes, over BSX.Lua's 65,536-byte limit; split helpers into modules."),
                vec!["main.lua".into()],
            )
        } else if bytes > 60000 {
            (
                State::Warn,
                format!("main.lua is {bytes} bytes (close to BSX.Lua's 65,536-byte limit)."),
                vec!["main.lua".into()],
            )
        } else {
            (
                State::Ok,
                format!("main.lua is {bytes} / 65,536 bytes."),
                vec![],
            )
        };
        items.push(item("main_size", "main.lua fits BSX.Lua's 64 KiB file limit", state, detail, at));
    }

    let skip = |d: &str| scan::VENDOR_DIRS.contains(&d.to_lowercase().as_str()) || d.starts_with('.');
    let mut lua_text = String::new();
    let mut lua_files = Vec::new();
    let mut lua_sources: Vec<(String, String)> = Vec::new();
    if let Ok(paths) = text::walk_checked(root, &skip) {
        for p in paths {
            if text::ext_lower(&p) == ".lua" {
                if let Ok(t) = text::read_lossy(&p) {
                    let rel = text::rel(root, &p);
                    lua_files.push(rel.clone());
                    lua_text.push_str(&t);
                    lua_text.push('\n');
                    lua_sources.push((rel, t));
                }
            }
        }
    }

    if has_tweaks {
        let mut tw_warnings = Vec::new();
        crate::scripter::validate_tweaks_file(root, &mut tw_warnings);
        items.push(if tw_warnings.is_empty() {
            item(
                "tweaks_json",
                "tweaks.json schema and value ranges are valid",
                State::Ok,
                "tweaks.json passed schema and range validation.",
                vec![],
            )
        } else {
            item(
                "tweaks_json",
                "tweaks.json schema and value ranges are valid",
                State::Fail,
                tw_warnings.join("; "),
                vec!["tweaks.json".into()],
            )
        });
    }

    let uses_ui = lua_text.contains("bsx.ui") || lua_text.contains("bsx.draw");
    let uses_bus = lua_text.contains("bsx.bus");
    let uses_save = lua_text.contains("bsx.save");
    let uses_off = lua_text.contains("bsx.off(");
    let uses_audio = lua_text.contains("bsx.audio.");
    let uses_tween = lua_text.contains("bsx.tween.");
    let uses_i18n = lua_text.contains("bsx.i18n.")
        || lua_text.contains("\"language_changed\"")
        || lua_text.contains("'language_changed'");
    let action_helpers = [
        "game.combat.action(", "game.combat.watch_actions", "game.targeting.acquire",
        "game.combat.damage_actor", "game.combat.damage_result",
        "game.projectiles.launch_vfx",
    ];
    let uses_action_snapshot = action_helpers.iter().any(|name| lua_text.contains(name));
    let uses_snap = uses_action_snapshot || lua_text.contains("game.actors")
        || lua_text.contains("game.player_state")
        || lua_text.contains("game.focused_player")
        || lua_text.contains("character_changed")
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
        || lua_text.contains("game.appearance.equipped_dyes")
        || lua_text.contains("game.appearance.visual_items")
        || lua_text.contains("game.buffs.active")
        || lua_text.contains("game.quests.status")
        || lua_text.contains("game.quests.active")
        || lua_text.contains("game.factions.agreement")
        || lua_text.contains("game.skills.sublevel")
        || lua_text.contains("game.ui.observed_panels")
        || lua_text.contains("game.ui.state")
        || lua_text.contains("game.combat.")
        || lua_text.contains("game.categories.")
        || lua_text.contains("game.audio.")
        || lua_text.contains("game.render.")
        || lua_text.contains("game.recipes.")
        || lua_text.contains("game.tables.");
    let uses_server_cmd = lua_text.contains("game.stats.add")
        || lua_text.contains("game.equipment.equip")
        || lua_text.contains("game.equipment.unequip")
        || lua_text.contains("game.world.set_time")
        || lua_text.contains("game.world.set_weather")
        || lua_text.contains("game.world.reset_weather")
        || lua_text.contains("game.world.teleport")
        || lua_text.contains("game.world.set_time_scale")
        || lua_text.contains("game.world.set_game_speed")
        || lua_text.contains("game.world.set_map_zoom_scale")
        || lua_text.contains("game.gameplay.set_")
        || lua_text.contains("game.movement.set_")
        || lua_text.contains("game.camera.set_")
        || lua_text.contains("game.appearance.set_")
        || lua_text.contains("game.appearance.clear_")
        || lua_text.contains("game.appearance.rebuild")
        || lua_text.contains("game.ui.open_panel")
        || lua_text.contains("game.ui.close_panel")
        || lua_text.contains("game.ui.set_menu_time_scale")
        || lua_text.contains("game.inventory.add")
        || lua_text.contains("game.inventory.remove")
        || lua_text.contains("game.fishing.set_")
        || lua_text.contains("game.pets.set_")
        || lua_text.contains("game.pets.summon")
        || lua_text.contains("game.pets.dismiss")
        || lua_text.contains("game.mounts.set_")
        || lua_text.contains("game.minigames.set_")
        || lua_text.contains("game.skills.set_max_level")
        || lua_text.contains("game.skills.learn")
        || lua_text.contains("game.skills.reset")
        || lua_text.contains("game.interaction.auto_pickup")
        || lua_text.contains("game.combat.set_")
        || lua_text.contains("game.combat.hitstop")
        || lua_text.contains("game.combat.damage_actor")
        || lua_text.contains("game.combat.damage_result")
        || lua_text.contains("game.combat.clear_stat_bonuses")
        || lua_text.contains("game.buffs.apply")
        || lua_text.contains("game.buffs.remove")
        || lua_text.contains("game.buffs.clear")
        || lua_text.contains("game.actors.add_groggy")
        || lua_text.contains("game.actors.apply_impulse")
        || lua_text.contains("game.audio.post")
        || lua_text.contains("game.audio.stop")
        || lua_text.contains("game.audio.set_")
        || lua_text.contains("game.render.set_")
        || lua_text.contains("game.render.reset_")
        || lua_text.contains("game.camera.reset_rig")
        || lua_text.contains("game.input.set_gamepad_camera")
        || lua_text.contains("game.input.reset_gamepad_camera")
        || lua_text.contains("game.ui.set_")
        || lua_text.contains("game.ui.add_class")
        || lua_text.contains("game.ui.remove_class")
        || lua_text.contains("game.ui.clear_hud_overrides")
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
        || lua_text.contains("game.tweaks.set_")
        || lua_text.contains("game.tweaks.revert_")
        || has_tweaks;
    let uses_api5 = lua_text.contains("game.actors.nearby")
        || lua_text.contains("game.actors.screen_bounds")
        || lua_text.contains("game.camera.unproject_ray")
        || lua_text.contains("game.input.")
        || lua_text.contains("game.appearance.export_preset")
        || lua_text.contains("game.appearance.apply_preset")
        || lua_text.contains("game.item_is_dyeable");
    let uses_api6 = lua_text.contains("game.characters.")
        || lua_text.contains("game.skills.")
        || lua_text.contains("game.buffs.")
        || lua_text.contains("game.quests.")
        || lua_text.contains("game.stores.")
        || lua_text.contains("game.craft_tools.")
        || lua_text.contains("game.factions.")
        || lua_text.contains("game.items.info")
        || lua_text.contains("game.appearance.equipped_dyes")
        || lua_text.contains("game.appearance.visual_items")
        || lua_text.contains("game.gameplay.item_cooldown_scale")
        || lua_text.contains("game.gameplay.set_item_cooldown_scale")
        || lua_text.contains("game.gameplay.loot_drop_scale")
        || lua_text.contains("game.gameplay.set_loot_drop_scale")
        || lua_text.contains("game.tweaks.set_store")
        || lua_text.contains("game.tweaks.revert_store")
        || lua_text.contains("game.tweaks.store_list")
        || lua_text.contains("game.tweaks.set_buff")
        || lua_text.contains("game.tweaks.revert_buff")
        || lua_text.contains("game.tweaks.buff_list")
        || lua_text.contains("game.tweaks.set_craft_tool")
        || lua_text.contains("game.tweaks.revert_craft_tool")
        || lua_text.contains("game.tweaks.craft_tool_list");
    let uses_api7 = lua_text.contains("game.recipes.")
        || lua_text.contains("game.fishing.")
        || lua_text.contains("game.pets.")
        || lua_text.contains("game.mounts.")
        || lua_text.contains("game.minigames.")
        || lua_text.contains("game.interaction.")
        || lua_text.contains("game.actors.has_aggro")
        || lua_text.contains("game.skills.max_level")
        || lua_text.contains("game.skills.set_max_level")
        || lua_text.contains("game.skills.learn")
        || lua_text.contains("game.skills.reset")
        || lua_text.contains("game.world.wind_scale")
        || lua_text.contains("game.world.set_wind_scale")
        || lua_text.contains("game.world.trails_enabled")
        || lua_text.contains("game.world.set_trails_enabled")
        || lua_text.contains("game.world.raycast_segment")
        || lua_text.contains("game.world.raycast_dir")
        || lua_text.contains("game.gameplay.parry_range_scale")
        || lua_text.contains("game.gameplay.set_parry_range_scale")
        || lua_text.contains("game.gameplay.conquest_gauge_scale")
        || lua_text.contains("game.gameplay.set_conquest_gauge_scale")
        || lua_text.contains("game.gameplay.ignore_wanted_surcharge")
        || lua_text.contains("game.gameplay.set_ignore_wanted_surcharge")
        || lua_text.contains("game.appearance.character_scale")
        || lua_text.contains("game.appearance.set_character_scale")
        || lua_text.contains("game.appearance.dye_palettes")
        || lua_text.contains("game.appearance.set_decoration")
        || lua_text.contains("game.appearance.rebuild")
        || lua_text.contains("game.ui.close_panel")
        || lua_text.contains("game.tweaks.set_recipe")
        || lua_text.contains("game.tweaks.revert_recipe")
        || lua_text.contains("game.tweaks.recipe_list")
        || [
            "fishing_result", "loot_pickup", "skill_learned", "skill_reset",
            "pet_summoned", "quest_dialogue", "journal_unlocked", "minigame_record", "boss_rush_event", "weapon_draw",
        ]
        .iter()
        .any(|ev| lua_text.contains(&format!("\"{ev}\"")) || lua_text.contains(&format!("'{ev}'")));
    let uses_api8 = lua_text.contains("game.combat.")
        || lua_text.contains("game.audio.")
        || lua_text.contains("game.render.")
        || lua_text.contains("game.vfx.")
        || lua_text.contains("game.categories.")
        || lua_text.contains("bsx.memory.")
        || lua_text.contains("bsx.system.")
        || lua_text.contains("game.ui.state")
        || lua_text.contains("game.ui.set_menu_time_scale")
        || lua_text.contains("game.ui.menu_time_scale")
        || lua_text.contains("game.stats.find_by_name")
        || lua_text.contains("game.buffs.has")
        || lua_text.contains("game.buffs.apply")
        || lua_text.contains("game.buffs.remove")
        || lua_text.contains("game.buffs.clear")
        || lua_text.contains("game.actors.is_groggy")
        || lua_text.contains("game.actors.add_groggy")
        || lua_text.contains("game.actors.apply_impulse")
        || lua_text.contains("game.actors.stat")
        || lua_text.contains("game.gameplay.hp_regen_scale")
        || lua_text.contains("game.gameplay.set_hp_regen_scale")
        || lua_text.contains("game.gameplay.stamina_regen_scale")
        || lua_text.contains("game.gameplay.set_stamina_regen_scale")
        || lua_text.contains("game.gameplay.mp_regen_scale")
        || lua_text.contains("game.gameplay.set_mp_regen_scale")
        || lua_text.contains("game.gameplay.no_fall_damage")
        || lua_text.contains("game.gameplay.set_no_fall_damage")
        || lua_text.contains("game.world.day_speed")
        || lua_text.contains("game.world.set_day_speed")
        || lua_text.contains("game.world.fast_travel_anywhere")
        || lua_text.contains("game.world.set_fast_travel_anywhere")
        || [
            "attack_hit", "kill", "just_action", "groggy_changed", "buff_applied", "buff_removed",
            "interaction_request", "interaction_received", "interaction_result",
        ]
        .iter()
        .any(|ev| lua_text.contains(&format!("\"{ev}\"")) || lua_text.contains(&format!("'{ev}'")));
    let uses_api9 = lua_text.contains("game.blood.")
        || lua_text.contains("game.physics.")
        || lua_text.contains("game.photo.")
        || lua_text.contains("game.camera.distance_scale")
        || lua_text.contains("game.camera.set_distance_scale")
        || lua_text.contains("game.camera.offset")
        || lua_text.contains("game.camera.set_offset")
        || lua_text.contains("game.camera.turn_speed")
        || lua_text.contains("game.camera.set_turn_speed")
        || lua_text.contains("game.camera.rig")
        || lua_text.contains("game.camera.set_rig")
        || lua_text.contains("game.camera.reset_rig")
        || lua_text.contains("game.input.gamepad_camera")
        || lua_text.contains("game.input.set_gamepad_camera")
        || lua_text.contains("game.input.reset_gamepad_camera")
        || lua_text.contains("game.ui.letterbox")
        || lua_text.contains("game.ui.set_letterbox")
        || lua_text.contains("game.ui.hud_elements")
        || lua_text.contains("game.ui.hud_element")
        || lua_text.contains("game.ui.set_hud_element")
        || lua_text.contains("game.ui.add_class")
        || lua_text.contains("game.ui.remove_class")
        || lua_text.contains("game.ui.set_float_property")
        || lua_text.contains("game.ui.clear_hud_overrides")
        || [
            "on_camera_distance", "on_camera_turn_speed", "on_gamepad_sensitivity",
            "on_blood_decal_lifetime", "on_blood_splatter_scale",
            "on_destruction_lifetime",
        ]
        .iter()
        .any(|ch| lua_text.contains(&format!("\"{ch}\"")) || lua_text.contains(&format!("'{ch}'")));
    let uses_changes = uses_server_cmd
        || lua_text.contains("game.vfx.spawn")
        || lua_text.contains("game.vfx.stop_all")
        || lua_text.contains("game.projectiles.launch_vfx")
        || lua_text.contains("game.input.set_capture")
        || lua_text.contains("game.appearance.apply_preset")
        || lua_text.contains("game.hooks.add")
        || lua_text.contains("game.request.")
        || lua_text.contains("game.weather.scale_")
        || lua_text.contains("game.weather.reset_")
        || lua_text.contains("game.photo.play_pose")
        || lua_text.contains("game.photo.stop_pose")
        || lua_text.contains("game.photo.set_")
        || lua_text.contains("game.photo.clear_")
        || lua_text.contains("game.photo.reset");
    let uses_native = lua_text.contains("require('ffi')")
        || lua_text.contains("require(\"ffi\")")
        || lua_text.contains("cdal.patch")
        || lua_text.contains("cdal.rule")
        || lua_text.contains("mem.write_");

    let mut api_errs: Vec<String> = Vec::new();
    let mut api_locs: Vec<String> = vec!["script.json".into()];
    let mut tier_errs: Vec<String> = Vec::new();
    let mut tier_locs: Vec<String> = vec!["script.json".into()];
    if api < 10 && (uses_action_snapshot || lua_text.contains("game.equipment.has_item")
        || lua_text.contains("game.abilities.new") || lua_text.contains("game.audio.post_banked")) {
        api_errs.push("Combat action samples, targeting, equipment checks, abilities, VFX projectiles and on-demand sound banks require Lua API 10.".into());
        api_locs.extend(find_lua_locs(&lua_sources, &action_helpers));
        api_locs.extend(find_lua_locs(&lua_sources, &["game.equipment.has_item", "game.abilities.new", "game.audio.post_banked"]));
    }
    if s.needs_ids.is_empty() && api >= 10 {
        if uses_action_snapshot && !lua_uses_has(&s.uses, "snapshots") {
            api_errs.push("Action samples, targeting and visual shots need snapshots in uses.".into());
            api_locs.extend(find_lua_locs(&lua_sources, &action_helpers));
        }
        if lua_text.contains("game.equipment.has_item") && (!lua_uses_has(&s.uses, "inventory")
            || !lua_uses_has(&s.uses, "definitions")) {
            api_errs.push("game.equipment.has_item needs inventory and definitions in uses.".into());
            api_locs.extend(find_lua_locs(&lua_sources, &["game.equipment.has_item"]));
        }
    }
    if uses_api9 && api < 9 {
        api_errs.push("Lua API 9 helpers (game.blood, game.physics, game.photo, camera rig/offset/turn_speed, gamepad_camera, native HUD controls, and API 9 hook channels) require \"lua_api\": 9".into());
        api_locs.extend(find_lua_locs(&lua_sources, &[
            "game.blood.", "game.physics.", "game.photo.",
            "game.camera.distance_scale", "game.camera.set_distance_scale",
            "game.camera.offset", "game.camera.set_offset",
            "game.camera.turn_speed", "game.camera.set_turn_speed",
            "game.camera.rig", "game.camera.set_rig", "game.camera.reset_rig",
            "game.input.gamepad_camera", "game.input.set_gamepad_camera", "game.input.reset_gamepad_camera",
            "game.ui.letterbox", "game.ui.set_letterbox",
            "game.ui.hud_elements", "game.ui.hud_element", "game.ui.set_hud_element",
            "game.ui.add_class", "game.ui.remove_class", "game.ui.set_float_property",
            "game.ui.clear_hud_overrides",
            "on_camera_distance", "on_camera_turn_speed", "on_gamepad_sensitivity",
            "on_blood_decal_lifetime", "on_blood_splatter_scale",
            "on_destruction_lifetime",
        ]));
    }
    if uses_api8 && api < 8 {
        api_errs.push("Lua API 8 helpers (game.combat, game.audio, game.render, game.vfx, game.categories, game.ui.state, bsx.memory, bsx.system, game.buffs mutators, game.actors groggy/impulse/stat, regen scales, no_fall_damage, day_speed, fast_travel_anywhere, API 8 combat/buff events) require \"lua_api\": 8".into());
        api_locs.extend(find_lua_locs(&lua_sources, &[
            "game.combat.", "game.audio.", "game.render.", "game.vfx.", "game.categories.",
            "bsx.memory.", "bsx.system.", "game.ui.state", "game.ui.set_menu_time_scale", "game.ui.menu_time_scale",
            "game.stats.find_by_name",
            "game.buffs.has", "game.buffs.apply", "game.buffs.remove", "game.buffs.clear",
            "game.actors.is_groggy", "game.actors.add_groggy", "game.actors.apply_impulse", "game.actors.stat",
            "game.gameplay.hp_regen_scale", "game.gameplay.set_hp_regen_scale",
            "game.gameplay.stamina_regen_scale", "game.gameplay.set_stamina_regen_scale",
            "game.gameplay.mp_regen_scale", "game.gameplay.set_mp_regen_scale",
            "game.gameplay.no_fall_damage", "game.gameplay.set_no_fall_damage",
            "game.world.day_speed", "game.world.set_day_speed",
            "game.world.fast_travel_anywhere", "game.world.set_fast_travel_anywhere",
            "attack_hit", "kill", "just_action", "groggy_changed", "buff_applied", "buff_removed",
            "interaction_request", "interaction_received", "interaction_result",
        ]));
    }
    if uses_api7 && api < 7 {
        api_errs.push("Lua API 7 helpers (recipes/fishing/pets/mounts/minigames/interaction/raycast_segment/raycast_dir/dye_palettes/character_scale/wind/parry_range/conquest_gauge/API 7 events) require \"lua_api\": 7".into());
        api_locs.extend(find_lua_locs(&lua_sources, &[
            "game.recipes.", "game.fishing.", "game.pets.", "game.mounts.",
            "game.minigames.", "game.interaction.", "game.actors.has_aggro",
            "game.skills.max_level", "game.skills.set_max_level", "game.skills.learn", "game.skills.reset",
            "game.world.wind_scale", "game.world.set_wind_scale", "game.world.trails_enabled", "game.world.set_trails_enabled",
            "game.world.raycast_segment", "game.world.raycast_dir",
            "game.gameplay.parry_range_scale", "game.gameplay.conquest_gauge_scale", "game.gameplay.ignore_wanted_surcharge",
            "game.appearance.character_scale", "game.appearance.dye_palettes", "game.appearance.set_decoration", "game.appearance.rebuild",
            "game.ui.close_panel", "game.tweaks.set_recipe", "game.tweaks.revert_recipe", "game.tweaks.recipe_list",
            "fishing_result", "loot_pickup", "skill_learned", "skill_reset",
            "pet_summoned", "quest_dialogue", "journal_unlocked", "minigame_record", "boss_rush_event", "weapon_draw",
        ]));
    }
    if uses_api6 && api < 6 {
        api_errs.push("Lua API 6 helpers (game.characters/skills/buffs/quests/stores/craft_tools/factions, equipped_dyes/visual_items, cooldown/loot scales, game.items.info, multi-table tweaks) require \"lua_api\": 6".into());
        api_locs.extend(find_lua_locs(&lua_sources, &[
            "game.characters.", "game.skills.", "game.buffs.", "game.quests.",
            "game.stores.", "game.craft_tools.", "game.factions.", "game.items.info",
            "game.appearance.equipped_dyes", "game.appearance.visual_items",
            "game.gameplay.item_cooldown_scale", "game.gameplay.set_item_cooldown_scale",
            "game.gameplay.loot_drop_scale", "game.gameplay.set_loot_drop_scale",
            "game.tweaks.set_store", "game.tweaks.set_buff", "game.tweaks.set_craft_tool",
        ]));
    }
    if uses_api5 && api < 5 {
        api_errs.push("Lua API 5 helpers (actors.nearby/screen_bounds, unproject_ray, game.input, presets, item_is_dyeable) require \"lua_api\": 5".into());
        api_locs.extend(find_lua_locs(&lua_sources, &[
            "game.actors.nearby", "game.actors.screen_bounds", "game.camera.unproject_ray",
            "game.input.", "game.appearance.export_preset", "game.appearance.apply_preset",
            "game.item_is_dyeable",
        ]));
    }
    if (uses_ui || uses_bus || uses_off || uses_audio || uses_tween || uses_i18n || !s.uses.is_empty()) && api < 4 {
        api_errs.push("uses, bsx.ui, bsx.draw, bsx.bus, bsx.audio, bsx.tween, bsx.i18n, language_changed, and bsx.off require \"lua_api\": 4 in script.json".into());
        api_locs.extend(find_lua_locs(&lua_sources, &["bsx.ui", "bsx.draw", "bsx.bus", "bsx.audio.", "bsx.tween.", "bsx.i18n.", "language_changed", "bsx.off("]));
    }
    if uses_save && api < 3 {
        api_errs.push("bsx.save requires \"lua_api\": 3 or higher in script.json".into());
        api_locs.extend(find_lua_locs(&lua_sources, &["bsx.save"]));
    }
    if uses_ui && !lua_uses_has(&s.uses, "ui") {
        api_errs.push("bsx.ui and bsx.draw require \"ui\" in script.json \"uses\"".into());
        api_locs.extend(find_lua_locs(&lua_sources, &["bsx.ui", "bsx.draw"]));
    }
    if uses_bus && !lua_uses_has(&s.uses, "bus") {
        api_errs.push("bsx.bus requires \"bus\" in script.json \"uses\"".into());
        api_locs.extend(find_lua_locs(&lua_sources, &["bsx.bus"]));
    }
    if uses_changes && (!s.changes || api < 3) {
        tier_errs.push("game.stats.add / game.world / game.gameplay.set_* / game.movement.set_* / game.camera.set_* / game.appearance / game.ui.open_panel / game.ui.set_menu_time_scale / game.vfx / game.equipment / game.inventory.add|remove / game.request require \"lua_api\": 3+ and \"changes\": true".into());
        tier_locs.extend(find_lua_locs(&lua_sources, &[
            "game.vfx.spawn", "game.vfx.stop_all", "game.projectiles.launch_vfx",
            "game.stats.add", "game.equipment.equip", "game.equipment.unequip",
            "game.world.set_", "game.world.reset_", "game.world.teleport",
            "game.gameplay.set_", "game.movement.set_", "game.camera.set_",
            "game.camera.reset_rig", "game.input.set_gamepad_camera", "game.input.reset_gamepad_camera",
            "game.appearance.set_", "game.appearance.clear_", "game.ui.open_panel",
            "game.ui.close_panel", "game.ui.set_", "game.ui.add_class", "game.ui.remove_class",
            "game.ui.clear_hud_overrides",
            "game.blood.set_", "game.blood.configure", "game.blood.reset",
            "game.blood.clear_spawned_blood", "game.blood.clean_player_blood",
            "game.physics.set_", "game.physics.reset", "game.physics.trigger_ragdoll",
            "game.physics.trigger_fall",
            "game.physics.apply_ragdoll_impulse", "game.physics.blast_ragdolls", "game.physics.wake_area",
            "game.physics.break_radius", "game.physics.blast_bodies", "game.physics.vortex_step",
            "game.physics.antigrav_pulse", "game.physics.apply_bone_impulse",
            "game.render.set_", "game.render.reset_",
            "game.inventory.add", "game.inventory.remove",
            "game.request.", "game.weather.scale_", "game.weather.reset_",
            "game.photo.play_pose", "game.photo.stop_pose", "game.photo.set_",
            "game.photo.clear_", "game.photo.reset",
        ]));
    }
    if uses_server_cmd && !lua_uses_has(&s.uses, "server_commands") && s.needs_ids.is_empty() && api >= 4 {
        api_errs.push("server commands need \"server_commands\" in \"uses\" or explicit needs_ids".into());
        api_locs.extend(find_lua_locs(&lua_sources, &[
            "game.stats.add", "game.equipment.equip", "game.equipment.unequip",
            "game.world.set_", "game.world.reset_", "game.world.teleport",
            "game.gameplay.set_", "game.movement.set_", "game.camera.set_",
            "game.camera.reset_rig", "game.input.set_gamepad_camera", "game.input.reset_gamepad_camera",
            "game.appearance.set_", "game.appearance.clear_", "game.ui.open_panel",
            "game.ui.close_panel", "game.ui.set_", "game.ui.add_class", "game.ui.remove_class",
            "game.ui.clear_hud_overrides",
            "game.blood.set_", "game.blood.configure", "game.blood.reset",
            "game.blood.clear_spawned_blood", "game.blood.clean_player_blood",
            "game.physics.set_", "game.physics.reset", "game.physics.trigger_ragdoll",
            "game.physics.trigger_fall",
            "game.physics.apply_ragdoll_impulse", "game.physics.blast_ragdolls", "game.physics.wake_area",
            "game.physics.break_radius", "game.physics.blast_bodies", "game.physics.vortex_step",
            "game.physics.antigrav_pulse", "game.physics.apply_bone_impulse",
            "game.render.set_", "game.render.reset_",
            "game.inventory.add", "game.inventory.remove",
        ]));
    }
    if uses_native && (!s.native || api < 3) {
        tier_errs.push("ffi / cdal.patch / cdal.rule / mem.write_* require \"lua_api\": 3+ and \"native\": true".into());
        tier_locs.extend(find_lua_locs(&lua_sources, &["ffi", "cdal.patch", "cdal.rule", "mem.write_"]));
    }

    items.push(if api_errs.is_empty() {
        item(
            "lua_api",
            "Lua API version and uses capabilities match script",
            State::Ok,
            format!("{} Lua file(s) match Lua API {api}.", lua_files.len()),
            vec![],
        )
    } else {
        item(
            "lua_api",
            "Lua API version and uses capabilities match script",
            State::Fail,
            api_errs.join("; "),
            api_locs,
        )
    });

    items.push(if tier_errs.is_empty() {
        item(
            "lua_tiers",
            "Changes and native approvals match script calls",
            State::Ok,
            format!("changes={}, native={}.", s.changes, s.native),
            vec![],
        )
    } else {
        item(
            "lua_tiers",
            "Changes and native approvals match script calls",
            State::Fail,
            tier_errs.join("; "),
            tier_locs,
        )
    });

    if uses_snap || uses_server_cmd || uses_ui || uses_save {
        let mut reqs = Vec::new();
        if uses_snap { reqs.push("[Lua] SnapshotProvider=1"); }
        if uses_server_cmd { reqs.push("[Lua] ServerCommands=1"); }
        if uses_ui { reqs.push("[Overlay] Enabled=1 for BSX Overlay panels"); }
        if uses_save { reqs.push("[BSX] CoSave=1 for bsx.save"); }
        items.push(item(
            "host_opts",
            "BSX.Lua / BSX.Overlay host opt-ins required at runtime",
            State::Info,
            format!("Mention for players: {}.", reqs.join(", ")),
            vec![],
        ));
    }

    items.push(if unknown.is_empty() && retired.is_empty() {
        item(
            "needs_ids",
            &tr("needs_ids lists real, current CDAL IDs", &[]),
            State::Ok,
            tr("{count} ID(s).", &[("count", (s.needs_ids.len()).to_string())]),
            vec![],
        )
    } else {
        item(
            "needs_ids",
            &tr("needs_ids lists real, current CDAL IDs", &[]),
            State::Fail,
            tr("Unknown: {unknown}. Retired: {retired}.", &[("unknown", (if unknown.is_empty() {
                    tr("none", &[])
                } else {
                    unknown.join(", ")
                }).to_string()), ("retired", (if retired.is_empty() {
                    tr("none", &[])
                } else {
                    retired.join(", ")
                }).to_string())]),
            vec!["script.json".into()],
        )
    });
    if !no_value.is_empty() {
        items.push(item(
            "novalue",
            &tr("IDs with no value on the newest build", &[]),
            State::Info,
            tr("{ids} has no stored value on {latest}: BSX Lua leaves the script off there.", &[("ids", (no_value.join(", ")).to_string()), ("latest", (latest).to_string())]),
            vec![],
        ));
    }

    let (syn_errs, syn_locs) = check_lua_syntax(&lua_sources);
    items.push(if syn_errs.is_empty() {
        item(
            "lua_syntax",
            "Lua syntax structure checks pass",
            State::Ok,
            format!("{} Lua file(s) passed block, string, and delimiter checks.", lua_files.len()),
            vec![],
        )
    } else {
        item(
            "lua_syntax",
            "Lua syntax structure checks pass",
            State::Fail,
            syn_errs.join("; "),
            syn_locs,
        )
    });

    let (bad_ref_ids, bad_ref_locs, missing_decl_ids, missing_decl_locs) =
        scan_lua_cdal_ids(cat, s, &lua_sources);
    if !bad_ref_ids.is_empty() {
        items.push(item(
            "lua_ids_unknown",
            "CDAL IDs used in Lua exist in the catalog",
            State::Fail,
            format!("Unknown or retired ID referenced in Lua: {}.", bad_ref_ids.join(", ")),
            bad_ref_locs,
        ));
    }
    if !missing_decl_ids.is_empty() {
        items.push(item(
            "lua_ids_undeclared",
            "Lua cdal.* IDs are declared in script.json needs_ids",
            State::Warn,
            format!("Missing from needs_ids: {}", missing_decl_ids.join(", ")),
            missing_decl_locs,
        ));
    }
    let left: Vec<Left> = items
        .iter()
        .filter(|i| i.state == State::Fail)
        .map(|i| Left { text: tr("Fix: {title}. {detail}", &[("title", i.title.clone()), ("detail", i.detail.clone())]), kind: "fix".into(), feature: String::new(), mod_page_note: String::new(), url: String::new(), at: i.at.clone() })
        .collect();
    let req_cdal = if api >= 4 || uses_snap || uses_server_cmd || uses_ui { "0.8" } else if api >= 3 { "0.7" } else { "0.6" };
    Report {
        flavor: "lua".into(),
        verdict: if left.is_empty() { "fully" } else { "partly" }.into(),
        left,
        notes: vec![],
        items,
        requires_cdal: req_cdal.into(),
        requires_reason: tr(
            "BSX Lua API {api} requires CDAL {req_cdal} or later.",
            &[("api", api.to_string()), ("req_cdal", req_cdal.to_string())],
        ),
        mod_page_line: format!(
            "Requires CDAL {req_cdal} or later and BSX with BSX Lua (Lua API {api}).",
        ),
        ids_used: s.needs_ids.clone(),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn checks_a_good_and_a_bad_mod() {
        let cat = Catalog::embedded().unwrap();
        let dir = std::env::temp_dir().join(format!("studio-check-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        std::fs::write(
            dir.join("CMakeLists.txt"),
            "target_compile_definitions(m PRIVATE CDAL_SHARED)\ntarget_link_libraries(m PRIVATE \"${SDK}/lib/cdal.lib\")\n",
        )
        .unwrap();
        std::fs::write(
            dir.join("main.cpp"),
            "static bool in_game_process();\nBOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) { if (in_game_process()) {} }\n\
             void start() { if (!cdal::init()) log(cdal::last_error()); std::string m;\n\
             // World\n if (!cdal::require({ids::WorldSystem::sInstance}, &m)) return;\n\
             g.install(ids::WorldSystem::sInstance, &f, {\"My Mod\", 0}, &err); }\nFunctionHook<F> g;\n",
        )
        .unwrap();
        let r = run(&cat, &dir).unwrap();
        let st = |id: &str| r.items.iter().find(|i| i.id == id).unwrap().state;
        assert_eq!(st("startup"), State::Ok);
        assert_eq!(st("init"), State::Ok);
        assert_eq!(st("require"), State::Ok);
        assert_eq!(st("addresses"), State::Ok);
        assert_eq!(st("hooks"), State::Ok);
        assert_eq!(st("build"), State::Ok);
        assert_eq!(r.requires_cdal, "0.2");
        std::fs::write(
            dir.join("bad.cpp"),
            "MH_CreateHook(a,b,c); auto x = 0x6D69190; auto y = ids::StatEntry::Current; read_original(1, 2);\n",
        )
        .unwrap();
        let r = run(&cat, &dir).unwrap();
        let st = |id: &str| r.items.iter().find(|i| i.id == id).unwrap().state;
        assert_eq!(st("hooks"), State::Fail);
        assert_eq!(st("addresses"), State::Fail);
        assert_eq!(st("require"), State::Warn);
        assert_eq!(r.requires_cdal, "0.6");
        std::fs::write(
            dir.join("gate.cpp"),
            "if (lib.build_supports(ids::WorldSystem::sInstance, true)) {}\n",
        )
        .unwrap();
        assert_eq!(run(&cat, &dir).unwrap().requires_cdal, "0.7");
        std::fs::write(dir.join("pack.cpp"), "auto pack = cdal::Pack::open(\"my-pack\");
").unwrap();
        std::fs::write(
            dir.join("pack.json"),
            "{\"sites\": [{\"name\": \"Pack::Site\", \"ops\": [\"func_start\", \"find_in_func 48 8B 05\"]}]}
",
        )
        .unwrap();
        assert_eq!(run(&cat, &dir).unwrap().requires_cdal, "0.8");
        std::fs::write(
            dir.join("pack.json"),
            "{\"sites\": [{\"name\": \"Pack::Site\", \"ops\": [\"find_ptr\", \"add -0x10\"]}]}\n",
        )
        .unwrap();
        assert_eq!(run(&cat, &dir).unwrap().requires_cdal, "0.9");
        std::fs::write(
            dir.join("pack.json"),
            r#"{"symbols":[{"signatures":[{"ops":["find_ptr","ptr 0","read store32 0"]}]}]}"#,
        )
        .unwrap();
        let r = run(&cat, &dir).unwrap();
        assert_eq!(r.requires_cdal, "0.9.2");
        assert!(r.requires_reason.contains("read store32"));
        assert_eq!(r.mod_page_line, "Requires CDAL 0.9.2 or later (install it once from the CDAL releases page; don't bundle cdal.dll).");
        std::fs::remove_dir_all(dir).ok();
    }

    #[test]
    fn the_verdict_and_whats_left() {
        let cat = Catalog::embedded().unwrap();
        let latest = cat.latest().unwrap().build.clone();
        let none = cat.ids.iter().find(|s| !s.retired && s.value_on(&latest).is_none() && s.kind == "function").unwrap();
        let dir = std::env::temp_dir().join(format!("studio-check-left-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        std::fs::write(
            dir.join("CMakeLists.txt"),
            "target_compile_definitions(m PRIVATE CDAL_SHARED)\ntarget_link_libraries(m PRIVATE \"${SDK}/lib/cdal.lib\")\n",
        )
        .unwrap();
        let main = |dllmain_extra: &str, more: &str| {
            format!(
                "static bool in_game_process();\nBOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) {{ if (in_game_process()) {{ {dllmain_extra} }} return TRUE; }}\n\
                 void start() {{ if (!cdal::init()) log(cdal::last_error()); std::string m;\n\
                 // World\n if (!cdal::require({{ids::WorldSystem::sInstance}}, &m)) return;\n\
                 g.install(ids::WorldSystem::sInstance, &f, {{\"My Mod\", 0}}, &err); }}\nFunctionHook<F> g;\n{more}"
            )
        };
        std::fs::write(dir.join("main.cpp"), main("", "")).unwrap();
        let r = run(&cat, &dir).unwrap();
        assert_eq!((r.verdict.as_str(), r.left.len()), ("fully", 0), "{:?}", r.left);

        // A loaded program, an exe pin, a pack guard with no pack, an ID with no value and file work in DllMain.
        std::fs::write(
            dir.join("main.cpp"),
            main(
                "CopyFileW(L\"a\", L\"b\", FALSE);",
                &format!(
                    "void core() {{ LoadLibraryW(L\"Tiny Core.asi\"); }}\nbool pin(IMAGE_NT_HEADERS* h) {{ return h->FileHeader.TimeDateStamp == 1; }}\n\
                     #if __has_include(\"pack/my-mod-ids.hpp\")\n#define MY_MOD_HAS_PACK 1\n#endif\n\
                     void markers() {{ std::string m;\n // Markers\n if (!cdal::require({{ids::{}}}, &m)) return; }}\n",
                    none.short_cpp()
                ),
            ),
        )
        .unwrap();
        std::fs::write(
            dir.join(crate::plan::HANDOVER_FILE),
            "## Verdict\n\nFully ported\n\n## Off until you do something\n\n- Markers: no ID yet.\n\n## I could not do\n\nNone.\n",
        )
        .unwrap();
        let r = run(&cat, &dir).unwrap();
        let st = |id: &str| r.items.iter().find(|i| i.id == id).map(|i| i.state);
        assert_eq!(st("startup"), Some(State::Fail));
        assert_eq!(st("binaries"), Some(State::Fail));
        assert_eq!(st("pin"), Some(State::Fail));
        assert_eq!(st("pack"), Some(State::Fail));
        assert_eq!(st("novalue"), Some(State::Warn));
        assert_eq!(r.verdict, "partly");
        let kinds: Vec<&str> = r.left.iter().map(|l| l.kind.as_str()).collect();
        // The agent said fully ported while Check finds red lines: that comes first.
        assert_eq!(kinds, vec!["agent", "request", "part", "pin", "pack", "agent", "fix"], "{:?}", r.left);
        assert_eq!(r.left[1].feature, "Markers");
        assert!(r.left[1].url.contains("template=request-id.yml"));
        assert!(r.left[5].text.contains("Markers: no ID yet."));

        // The program left in the folder but no longer loaded is yellow, and not in the list.
        std::fs::write(dir.join("main.cpp"), main("", "")).unwrap();
        std::fs::remove_file(dir.join(crate::plan::HANDOVER_FILE)).unwrap();
        std::fs::create_dir_all(dir.join("bin")).unwrap();
        std::fs::write(dir.join("bin").join("Tiny Core.asi"), b"MZ").unwrap();
        let r = run(&cat, &dir).unwrap();
        assert_eq!(r.items.iter().find(|i| i.id == "binaries").map(|i| i.state), Some(State::Warn));
        assert_eq!(r.verdict, "fully");
        std::fs::remove_dir_all(dir).ok();
    }

    #[test]
    fn an_owner_in_a_constant_counts_and_commented_code_does_not() {
        let cat = Catalog::embedded().unwrap();
        let dir = std::env::temp_dir().join(format!("studio-check-owner-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let head =
            "static bool in_game_process();\nBOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) { if (in_game_process()) {} }\n\
             void start() { if (!cdal::init()) log(cdal::last_error()); std::string m;\n\
             if (!cdal::require({ids::WorldSystem::sInstance}, &m)) return;\n";
        let hooks = |r: &Report| r.items.iter().find(|i| i.id == "hooks").unwrap().state;
        std::fs::write(
            dir.join("main.cpp"),
            format!(
                "{head} g.install(ids::WorldSystem::sInstance, &f, {{kModName, 0}}, &err);\n\
             // h.install(ids::WorldSystem::sInstance, &f2, nullptr, &err);\n}}\nFunctionHook<F> g;\n"
            ),
        )
        .unwrap();
        assert_eq!(hooks(&run(&cat, &dir).unwrap()), State::Ok);
        std::fs::write(
            dir.join("main.cpp"),
            format!("{head} g.install(ids::WorldSystem::sInstance, &f, {{}}, &err);\n}}\nFunctionHook<F> g;\n"),
        )
        .unwrap();
        assert_eq!(hooks(&run(&cat, &dir).unwrap()), State::Warn, "no owner at all still warns");
        std::fs::remove_dir_all(dir).ok();
    }

    #[test]
    fn a_new_project_passes_its_own_check() {
        let cat = Catalog::embedded().unwrap();
        let base = std::env::temp_dir().join(format!("studio-check-new-{}", std::process::id()));
        for flavor in [
            crate::scaffold::Flavor::Cpp,
            crate::scaffold::Flavor::Bsx,
            crate::scaffold::Flavor::Lua,
        ] {
            let c = crate::scaffold::create(&crate::scaffold::Options {
                flavor,
                name: "My First Mod".into(),
                author: "me".into(),
                parent: base.clone(),
                sdk: None,
                template: None,
                features: None,
            })
            .unwrap();
            let r = run(&cat, std::path::Path::new(&c.folder)).unwrap();
            for i in &r.items {
                assert!(
                    !matches!(i.state, State::Fail | State::Warn),
                    "a fresh {flavor:?} project: {} is {:?}: {}",
                    i.title,
                    i.state,
                    i.detail
                );
            }
            std::fs::remove_dir_all(&c.folder).ok();
        }
        let panel = crate::scaffold::create(&crate::scaffold::Options {
            flavor: crate::scaffold::Flavor::Lua,
            name: "Panel Mod".into(),
            author: "me".into(),
            parent: base.clone(),
            sdk: None,
            template: Some("panel".into()),
            features: None,
        })
        .unwrap();
        let pr = run(&cat, std::path::Path::new(&panel.folder)).unwrap();
        assert_eq!(pr.verdict, "fully", "{:?}", pr.left);
        assert_eq!(pr.requires_cdal, "0.8");

        // Missing changes approval and wrong lua_api fail cleanly.
        std::fs::write(
            Path::new(&panel.folder).join("main.lua"),
            "game.world.set_time(12, 0)\n",
        )
        .unwrap();
        let bad = run(&cat, std::path::Path::new(&panel.folder)).unwrap();
        assert_eq!(bad.verdict, "partly");
        assert!(bad.items.iter().any(|i| i.id == "lua_tiers"
            && i.state == State::Fail
            && i.at.iter().any(|loc| loc == "main.lua:1")));
        std::fs::remove_dir_all(&panel.folder).ok();
        std::fs::remove_dir_all(&base).ok();
    }

    #[test]
    fn detects_lua_syntax_errors_and_undeclared_cdal_ids() {
        let cat = Catalog::embedded().unwrap();
        let dir = std::env::temp_dir().join(format!("studio-lua-lint-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(&dir).unwrap();
        std::fs::write(
            dir.join("script.json"),
            r#"{"name":"Lint","version":"1.0","lua_api":4,"changes":true,"uses":["server_commands"],"needs_ids":[]}"#,
        )
        .unwrap();
        // Unclosed if + undeclared valid ID + unknown ID + game.camera.set_fov + game.movement.set_ check
        std::fs::write(
            dir.join("main.lua"),
            "local a = cdal.address(\"WorldSystem::sInstance\")\nlocal b = cdal.address(\"NoSuch::FakeId\")\ngame.camera.set_fov(90)\ngame.movement.set_free_fly(true)\nif true then\n  bsx.log('hi')\n",
        )
        .unwrap();
        let r = run(&cat, &dir).unwrap();
        assert_eq!(r.verdict, "partly");
        assert!(r.items.iter().any(|i| i.id == "lua_syntax"
            && i.state == State::Fail
            && i.at.iter().any(|loc| loc == "main.lua:5")));
        assert!(r.items.iter().any(|i| i.id == "lua_ids_unknown"
            && i.state == State::Fail
            && i.at.iter().any(|loc| loc == "main.lua:2")));
        assert!(r.items.iter().any(|i| i.id == "lua_ids_undeclared"
            && i.state == State::Warn
            && i.detail.contains("WorldSystem::sInstance")
            && i.at.iter().any(|loc| loc == "main.lua:1")));

        // Verify loop `for ... do ... end` and `repeat ... until` pass cleanly
        std::fs::write(
            dir.join("main.lua"),
            "for i = 1, 3 do\n  repeat\n    i = i + 1\n  until i > 2\nend\n",
        )
        .unwrap();
        let r2 = run(&cat, &dir).unwrap();
        assert_eq!(r2.items.iter().find(|i| i.id == "lua_syntax").map(|i| i.state), Some(State::Ok));
        assert_eq!(r2.items.iter().find(|i| i.id == "main_size").map(|i| i.state), Some(State::Ok));

        // Verify Wave B setter checks + main.lua 65,536-byte limit check
        let big = format!("game.camera.set_free_cam(true)\ngame.appearance.set_part_visibility(1, 0)\ngame.ui.open_panel(\"WorldMapView\")\n-- {}\n", "x".repeat(66000));
        std::fs::write(dir.join("main.lua"), big).unwrap();
        std::fs::write(
            dir.join("script.json"),
            r#"{"name":"Lint","version":"1.0","lua_api":4,"changes":false,"uses":[],"needs_ids":[]}"#,
        )
        .unwrap();
        let r3 = run(&cat, &dir).unwrap();
        assert_eq!(r3.items.iter().find(|i| i.id == "main_size").map(|i| i.state), Some(State::Fail));
        assert_eq!(r3.items.iter().find(|i| i.id == "lua_api").map(|i| i.state), Some(State::Fail));
        assert_eq!(r3.items.iter().find(|i| i.id == "lua_tiers").map(|i| i.state), Some(State::Fail));

        // Verify data_only tweak pack passes check without main.lua.
        let pack = crate::scaffold::create(&crate::scaffold::Options {
            flavor: crate::scaffold::Flavor::Lua,
            name: "Zero Code Pack".into(),
            author: "me".into(),
            parent: dir.clone(),
            sdk: None,
            template: Some("tweak_pack".into()),
            features: None,
        })
        .unwrap();
        let pack_r = run(&cat, std::path::Path::new(&pack.folder)).unwrap();
        assert_eq!(pack_r.verdict, "fully", "{:?}", pack_r.left);

        // Verify Lua API 7 check + missing changes approval.
        std::fs::write(
            dir.join("script.json"),
            r#"{"name":"Api7Test","version":"1.0","lua_api":6,"changes":false,"uses":[],"needs_ids":[]}"#,
        )
        .unwrap();
        std::fs::write(
            dir.join("main.lua"),
            "game.recipes.find('arrow')\ngame.fishing.set_catch_multiplier(2)\nbsx.on('fishing_result', function() end)\n",
        )
        .unwrap();
        let api7_bad = run(&cat, &dir).unwrap();
        assert_eq!(api7_bad.items.iter().find(|i| i.id == "lua_api").map(|i| i.state), Some(State::Fail));
        assert_eq!(api7_bad.items.iter().find(|i| i.id == "lua_tiers").map(|i| i.state), Some(State::Fail));
        std::fs::write(
            dir.join("script.json"),
            r#"{"name":"Api7Test","version":"1.0","lua_api":7,"changes":true,"uses":["server_commands"],"needs_ids":[]}"#,
        )
        .unwrap();
        let api7_ok = run(&cat, &dir).unwrap();
        assert_eq!(api7_ok.items.iter().find(|i| i.id == "lua_api").map(|i| i.state), Some(State::Ok));
        assert_eq!(api7_ok.items.iter().find(|i| i.id == "lua_tiers").map(|i| i.state), Some(State::Ok));

        // Verify Lua API 8 check + missing changes approval.
        std::fs::write(
            dir.join("script.json"),
            r#"{"name":"Api8Test","version":"1.0","lua_api":7,"changes":false,"uses":[],"needs_ids":[]}"#,
        )
        .unwrap();
        std::fs::write(
            dir.join("main.lua"),
            "game.combat.set_attack_speed_scale(1.2)\ngame.audio.post('ui_click')\nbsx.on('attack_hit', function() end)\n",
        )
        .unwrap();
        let api8_bad = run(&cat, &dir).unwrap();
        assert_eq!(api8_bad.items.iter().find(|i| i.id == "lua_api").map(|i| i.state), Some(State::Fail));
        assert_eq!(api8_bad.items.iter().find(|i| i.id == "lua_tiers").map(|i| i.state), Some(State::Fail));
        std::fs::write(
            dir.join("script.json"),
            r#"{"name":"Api8Test","version":"1.0","lua_api":8,"changes":true,"uses":["combat","server_commands"],"needs_ids":[]}"#,
        )
        .unwrap();
        let api8_ok = run(&cat, &dir).unwrap();
        assert_eq!(api8_ok.items.iter().find(|i| i.id == "manifest").map(|i| i.state), Some(State::Ok));
        assert_eq!(api8_ok.items.iter().find(|i| i.id == "lua_api").map(|i| i.state), Some(State::Ok));
        assert_eq!(api8_ok.items.iter().find(|i| i.id == "lua_tiers").map(|i| i.state), Some(State::Ok));

        // Verify Lua API 9 check + missing changes approval.
        std::fs::write(
            dir.join("script.json"),
            r#"{"name":"Api9Test","version":"1.0","lua_api":8,"changes":false,"uses":["camera","hud","blood","physics"],"needs_ids":[]}"#,
        )
        .unwrap();
        std::fs::write(
            dir.join("main.lua"),
            "game.blood.set_decal_lifetime_scale(5.0)\ngame.physics.set_npc_collision(false)\ngame.ui.set_letterbox(false)\n",
        )
        .unwrap();
        let api9_bad = run(&cat, &dir).unwrap();
        assert_eq!(api9_bad.items.iter().find(|i| i.id == "lua_api").map(|i| i.state), Some(State::Fail));
        assert_eq!(api9_bad.items.iter().find(|i| i.id == "lua_tiers").map(|i| i.state), Some(State::Fail));
        std::fs::write(
            dir.join("script.json"),
            r#"{"name":"Api9Test","version":"1.0","lua_api":9,"changes":true,"uses":["camera","hud","blood","physics","server_commands"],"needs_ids":[]}"#,
        )
        .unwrap();
        let api9_ok = run(&cat, &dir).unwrap();
        assert_eq!(api9_ok.items.iter().find(|i| i.id == "manifest").map(|i| i.state), Some(State::Ok));
        assert_eq!(api9_ok.items.iter().find(|i| i.id == "lua_api").map(|i| i.state), Some(State::Ok));
        assert_eq!(api9_ok.items.iter().find(|i| i.id == "lua_tiers").map(|i| i.state), Some(State::Ok));

        std::fs::write(dir.join("main.lua"),
            "game.audio.post_banked('sfx_cast','sfx_magic')\n").unwrap();
        let bank = run(&cat, &dir).unwrap();
        assert_eq!(bank.items.iter().find(|i| i.id == "lua_api").unwrap().state, State::Fail);

        // API 10 visuals use live snapshots and Changes approval without a server queue.
        std::fs::write(dir.join("main.lua"),
            "game.combat.action(1)\ngame.vfx.catalog('spark')\ngame.projectiles.launch_vfx{}\n").unwrap();
        let old_api = run(&cat, &dir).unwrap();
        assert_eq!(old_api.items.iter().find(|i| i.id == "lua_api").unwrap().state, State::Fail);
        std::fs::write(dir.join("script.json"),
            r#"{"name":"Api10Test","version":"1","lua_api":10,"changes":true,"uses":["snapshots"]}"#).unwrap();
        let visual = run(&cat, &dir).unwrap();
        for id in ["manifest", "lua_api", "lua_tiers"] {
            assert_eq!(visual.items.iter().find(|i| i.id == id).unwrap().state, State::Ok);
        }

        // CRLF line continuation in Lua strings passes syntax check cleanly.
        std::fs::write(dir.join("main.lua"), "local s = \"hello\\\r\nworld\"\n").unwrap();
        let crlf_r = run(&cat, &dir).unwrap();
        assert_eq!(crlf_r.items.iter().find(|i| i.id == "lua_syntax").map(|i| i.state), Some(State::Ok));

        // bsx.save requires Lua API 3+ (not API 2).
        std::fs::write(
            dir.join("script.json"),
            r#"{"name":"SaveTest","version":"1.0","lua_api":2}"#,
        )
        .unwrap();
        std::fs::write(dir.join("main.lua"), "bsx.save.set('k', 'v')\n").unwrap();
        let save_r = run(&cat, &dir).unwrap();
        assert_eq!(save_r.items.iter().find(|i| i.id == "lua_api").map(|i| i.state), Some(State::Fail));

        // bsx.draw and API 8 vfx/memory/ui.state checks.
        std::fs::write(
            dir.join("script.json"),
            r#"{"name":"DrawTest","version":"1.0","lua_api":7,"changes":false,"uses":[]}"#,
        )
        .unwrap();
        std::fs::write(
            dir.join("main.lua"),
            "bsx.draw.rect(0, 0, 10, 10)\ngame.vfx.spawn(1)\nbsx.memory.used()\n",
        )
        .unwrap();
        let draw_r = run(&cat, &dir).unwrap();
        assert_eq!(draw_r.items.iter().find(|i| i.id == "lua_api").map(|i| i.state), Some(State::Fail));
        assert_eq!(draw_r.items.iter().find(|i| i.id == "lua_tiers").map(|i| i.state), Some(State::Fail));

        // Strict manifest checks: empty author, unknown key, dup array, server_commands without changes.
        for bad_manifest in [
            r#"{"name":"Bad","version":"1.0","author":""}"#,
            r#"{"name":"Bad","version":"1.0","bogus":1}"#,
            r#"{"name":"Bad","version":"1.0","lua_api":4,"uses":["ui","ui"]}"#,
            r#"{"name":"Bad","version":"1.0","lua_api":4,"changes":false,"uses":["server_commands"]}"#,
        ] {
            std::fs::write(dir.join("script.json"), bad_manifest).unwrap();
            std::fs::write(dir.join("main.lua"), "bsx.log('ok')\n").unwrap();
            let mr = run(&cat, &dir).unwrap();
            assert_eq!(
                mr.items.iter().find(|i| i.id == "manifest").map(|i| i.state),
                Some(State::Fail),
                "expected manifest fail for {bad_manifest}"
            );
        }

        // Invalid tweaks.json fails check::run directly.
        std::fs::write(
            dir.join("script.json"),
            r#"{"name":"BadTweaks","version":"1.0","lua_api":8,"changes":true,"data_only":true,"uses":["server_commands"]}"#,
        )
        .unwrap();
        let _ = std::fs::remove_file(dir.join("main.lua"));
        std::fs::write(dir.join("tweaks.json"), r#"{"schema_version":5,"gameplay":{"day_speed":99}}"#).unwrap();
        let tw_r = run(&cat, &dir).unwrap();
        assert_eq!(tw_r.items.iter().find(|i| i.id == "tweaks_json").map(|i| i.state), Some(State::Fail));

        // BSX HUD C++ template passes check::run cleanly.
        let hud_dir = dir.join("hud_out");
        std::fs::create_dir_all(&hud_dir).unwrap();
        let hud = crate::scaffold::create(&crate::scaffold::Options {
            flavor: crate::scaffold::Flavor::Bsx,
            name: "Hud Check".into(),
            author: "me".into(),
            parent: hud_dir,
            sdk: None,
            template: Some("hud".into()),
            features: None,
        })
        .unwrap();
        let hud_r = run(&cat, std::path::Path::new(&hud.folder)).unwrap();
        assert_eq!(hud_r.verdict, "fully", "{:?}", hud_r.left);
        let _ = std::fs::remove_dir_all(&dir);
    }

    #[test]
    fn handover_notes_do_not_make_clean_port_partly_and_script_builds_pass() {
        let cat = Catalog::embedded().unwrap();
        let dir = std::env::temp_dir().join(format!("studio-check-notes-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(&dir).unwrap();
        std::fs::write(
            dir.join("build.bat"),
            "cl /DCDAL_SHARED main.cpp /link cdal.lib\n",
        )
        .unwrap();
        std::fs::write(
            dir.join("build_linux.sh"),
            "x86_64-w64-mingw32-g++ -DCDAL_SHARED main.cpp -lcdal\n",
        )
        .unwrap();
        std::fs::write(
            dir.join("main.cpp"),
            "static bool in_game_process();\nBOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) { if (in_game_process()) {} }\n\
             void start() { if (!cdal::init()) log(cdal::last_error()); std::string m;\n\
             // World\n if (!cdal::require({ids::WorldSystem::sInstance}, &m)) return;\n\
             g.install(ids::WorldSystem::sInstance, &f, {\"My Mod\", 0}, &err); }\nFunctionHook<F> g;\n",
        )
        .unwrap();
        std::fs::write(
            dir.join(crate::plan::HANDOVER_FILE),
            "## Verdict\n\nFully ported\n\n## Off until you do something\n\nNone.\n\n## I could not do\n\n1. Test in game.\n2. Run enroll (Python not installed).\n",
        )
        .unwrap();

        let r = run(&cat, &dir).unwrap();
        assert_eq!(r.items.iter().find(|i| i.id == "build").map(|i| i.state), Some(State::Ok));
        assert_eq!(r.verdict, "fully", "{:?}", r.left);
        assert!(r.left.is_empty(), "{:?}", r.left);
        assert_eq!(r.notes.len(), 2, "{:?}", r.notes);
        assert!(r.notes.iter().all(|n| n.kind == "note"));

        // Off-until items stay in left with mod_page_note and mark partly.
        std::fs::write(
            dir.join(crate::plan::HANDOVER_FILE),
            "## Verdict\n\nPartly ported\n\n## Off until you do something\n\n- Overlay: missing DX12 hook.\n\n## I could not do\n\nNone.\n",
        )
        .unwrap();
        let r2 = run(&cat, &dir).unwrap();
        assert_eq!(r2.verdict, "partly");
        assert_eq!(r2.left.len(), 1);
        assert_eq!(r2.left[0].kind, "agent");
        assert_eq!(r2.left[0].mod_page_note, "Overlay: missing DX12 hook.");
        assert!(r2.notes.is_empty());

        // MinGW static/import library path (`libcdal.dll.a` / `libcdal.a`) also satisfies the build check.
        let _ = std::fs::remove_file(dir.join("build.bat"));
        std::fs::write(
            dir.join("build_linux.sh"),
            "x86_64-w64-mingw32-g++ -DCDAL_SHARED main.cpp lib/libcdal.dll.a\n",
        )
        .unwrap();
        let r3 = run(&cat, &dir).unwrap();
        assert_eq!(r3.items.iter().find(|i| i.id == "build").map(|i| i.state), Some(State::Ok));
        let _ = std::fs::remove_dir_all(&dir);
    }

    #[test]
    fn dual_build_dllmain_and_system_dll_hooks_pass_check() {
        let cat = Catalog::embedded().unwrap();
        let dir = std::env::temp_dir().join(format!("studio-check-dual-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(&dir).unwrap();
        std::fs::write(
            dir.join("CMakeLists.txt"),
            "target_compile_definitions(m PRIVATE CDAL_SHARED)\ntarget_link_libraries(m PRIVATE \"${SDK}/lib/cdal.lib\")\n",
        )
        .unwrap();
        std::fs::write(
            dir.join("main.cpp"),
            "static bool in_game_process();\n\
             static void open_paths() { CopyFileW(L\"a\", L\"b\", FALSE); }\n\
             BOOL WINAPI DllMain(HINSTANCE, DWORD r, LPVOID) {\n\
               if (r == DLL_PROCESS_ATTACH && in_game_process()) {\n\
             #ifdef KC_CDAL\n\
                 HANDLE t = CreateThread(nullptr, 0, nullptr, nullptr, 0, nullptr);\n\
             #else\n\
                 open_paths();\n\
             #endif\n\
               }\n\
               return TRUE;\n\
             }\n\
             void start() {\n\
               if (!cdal::init()) log(cdal::last_error());\n\
               std::string m;\n\
               if (!cdal::require({ids::WorldSystem::sInstance}, &m)) return;\n\
               g.install(ids::WorldSystem::sInstance, &f, {\"My Mod\", 0}, &err);\n\
               MH_Initialize();\n\
               HMODULE u = GetModuleHandleW(L\"user32.dll\");\n\
               void* clip = (void*)GetProcAddress(u, \"ClipCursor\");\n\
               if (clip) MH_CreateHook(clip, &hk, &orig);\n\
             }\n\
             FunctionHook<F> g;\n",
        )
        .unwrap();
        let r = run(&cat, &dir).unwrap();
        assert_eq!(r.items.iter().find(|i| i.id == "startup").map(|i| i.state), Some(State::Ok), "{:?}", r.items);
        assert_eq!(r.items.iter().find(|i| i.id == "hooks").map(|i| i.state), Some(State::Ok), "{:?}", r.items);
        assert_eq!(r.verdict, "fully", "{:?}", r.left);

        // Leftover MH_Initialize() with no DirectX or DLL-export hooks still fails.
        std::fs::write(
            dir.join("main.cpp"),
            "static bool in_game_process();\n\
             BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) { if (in_game_process()) {} return TRUE; }\n\
             void start() {\n\
               if (!cdal::init()) log(cdal::last_error());\n\
               std::string m;\n\
               if (!cdal::require({ids::WorldSystem::sInstance}, &m)) return;\n\
               g.install(ids::WorldSystem::sInstance, &f, {\"My Mod\", 0}, &err);\n\
               MH_Initialize();\n\
             }\n\
             FunctionHook<F> g;\n",
        )
        .unwrap();
        let r2 = run(&cat, &dir).unwrap();
        assert_eq!(r2.items.iter().find(|i| i.id == "hooks").map(|i| i.state), Some(State::Fail), "{:?}", r2.items);
        let _ = std::fs::remove_dir_all(&dir);
    }

    #[test]
    fn overlay_wrappers_rc_data_bins_and_sysdir_dxgi_pass_check() {
        let cat = Catalog::embedded().unwrap();
        let dir = std::env::temp_dir().join(format!("studio-check-overlay-fp-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(dir.join("res")).unwrap();
        std::fs::create_dir_all(dir.join("data")).unwrap();
        std::fs::create_dir_all(dir.join("src")).unwrap();
        std::fs::write(dir.join("data/pictures.bin"), b"KCBP\x2c\x02\x00\x00img").unwrap();
        std::fs::write(dir.join("res/mod.rc"), "1001 RCDATA \"../data/pictures.bin\"\n").unwrap();
        std::fs::write(
            dir.join("CMakeLists.txt"),
            "target_compile_definitions(m PRIVATE CDAL_SHARED)\ntarget_link_libraries(m PRIVATE \"${SDK}/lib/cdal.lib\")\n",
        )
        .unwrap();
        std::fs::write(
            dir.join("src/OwnedHookInstall.h"),
            "namespace dl_owned_hook {\n\
             inline bool Arm(void* target, void* detour, void** orig) {\n\
               return MH_CreateHook(target, detour, orig) == MH_OK;\n\
             }\n\
             }\n",
        )
        .unwrap();
        std::fs::write(
            dir.join("src/main.cpp"),
            "static bool in_game_process();\n\
             BOOL WINAPI DllMain(HINSTANCE, DWORD r, LPVOID) {\n\
               if (r == DLL_PROCESS_ATTACH && in_game_process()) CreateThread(nullptr, 0, nullptr, nullptr, 0, nullptr);\n\
               return TRUE;\n\
             }\n\
             static bool PatchVtableSlot(void** vt, int i, void* fn) {\n\
               DWORD old = 0;\n\
               if (!VirtualProtect(&vt[i], sizeof(void*), PAGE_READWRITE, &old)) return false;\n\
               VirtualProtect(&vt[i], sizeof(void*), old, &old);\n\
               return true;\n\
             }\n\
             void setup_overlay(IDXGISwapChain* sc, IDXGIFactory2* fac) {\n\
               MH_Initialize();\n\
               wchar_t sys[MAX_PATH]; if (GetSystemDirectoryW(sys, MAX_PATH)) { wcscat_s(sys, L\"\\\\dxgi.dll\"); LoadLibraryW(sys); }\n\
               void** fvt = *reinterpret_cast<void***>(fac);\n\
               PatchVtableSlot(fvt, 15, nullptr);\n\
               void** svt = *reinterpret_cast<void***>(sc);\n\
               dl_owned_hook::Arm(svt[8], nullptr, nullptr);\n\
             }\n\
             void start() {\n\
               if (!cdal::init()) log(cdal::last_error());\n\
               std::string m;\n\
               if (!cdal::require({ids::WorldSystem::sInstance}, &m)) return;\n\
               g.install(ids::WorldSystem::sInstance, &f, {\"My Mod\", 0}, &err);\n\
             }\n\
             FunctionHook<F> g;\n",
        )
        .unwrap();

        let r = run(&cat, &dir).unwrap();
        assert_eq!(r.items.iter().find(|i| i.id == "hooks").map(|i| i.state), Some(State::Ok), "{:?}", r.items);
        assert!(r.items.iter().all(|i| i.id != "binaries"), "{:?}", r.items);
        assert_eq!(r.verdict, "fully", "{:?}", r.left);
        let _ = std::fs::remove_dir_all(&dir);
    }
}
