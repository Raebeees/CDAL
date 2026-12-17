//! CDAL Studio's window: thin Tauri commands over `cdal-studio-core`. All work happens in the core; slow
//! work (scans, the doctor) runs off the UI thread.

use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

use serde::{Deserialize, Serialize};
use studio_core::catalog::{Catalog, Filter, Id};
use studio_core::i18n::tr;
use studio_core::{autoport, bsx_config, build, check, dev_bridge, doctor, enroll, features, hookslog, installer, lastrun, loader, plan, scaffold, scan, scripter, status, workcopy};
use tauri::{Emitter, Manager, State};
use tauri_plugin_opener::OpenerExt;

type CmdResult<T> = Result<T, String>;

struct AppState {
    catalog: Mutex<Arc<Catalog>>,
    last_scan: Mutex<Option<scan::Report>>,
    last_poll_error: Mutex<Option<String>>,
    /// Problems found while starting (a damaged settings file, a saved catalog that no longer loads),
    /// handed to the window once with the settings.
    notices: Mutex<Vec<String>>,
    /// The SDK ID list last looked at (path and change time), so a set-up check reads it only once.
    sdk_catalog_seen: Mutex<Option<(PathBuf, Option<std::time::SystemTime>)>>,
    settings_file: PathBuf,
    log_file: PathBuf,
    /// What the Hub and GitHub last said, for which game build, and when.
    online_seen: Arc<Mutex<Option<(Instant, Option<String>, status::Online)>>>,
    /// Studio is changing the game folder, so the window stays open.
    changing_game: Arc<AtomicBool>,
}

// ---------------------------------------------------------------- Studio's own log

/// Appends one line to studio.log (in the app's log folder); keeps one older file at 1 MB.
fn write_log(file: &Path, level: &str, msg: &str) {
    use std::io::Write;
    if let Some(d) = file.parent() {
        let _ = std::fs::create_dir_all(d);
    }
    if std::fs::metadata(file).map(|m| m.len() > 1 << 20).unwrap_or(false) {
        let _ = std::fs::rename(file, file.with_extension("log.1"));
    }
    let secs = std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .map(|d| d.as_secs())
        .unwrap_or(0);
    if let Ok(mut f) = std::fs::OpenOptions::new().create(true).append(true).open(file) {
        let one_line = msg.replace(['\r', '\n'], " ");
        let _ = writeln!(f, "{} {level:<5} {one_line}", utc(secs));
    }
}

/// `YYYY-MM-DD HH:MM:SSZ` from Unix seconds, without a date library.
fn utc(secs: u64) -> String {
    let days = (secs / 86400) as i64;
    let (h, m, s) = ((secs % 86400) / 3600, (secs % 3600) / 60, secs % 60);
    let z = days + 719468;
    let era = z.div_euclid(146097);
    let doe = z - era * 146097;
    let yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    let doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    let mp = (5 * doy + 2) / 153;
    let d = doy - (153 * mp + 2) / 5 + 1;
    let mo = if mp < 10 { mp + 3 } else { mp - 9 };
    let y = yoe + era * 400 + if mo <= 2 { 1 } else { 0 };
    format!("{y:04}-{mo:02}-{d:02} {h:02}:{m:02}:{s:02}Z")
}

impl AppState {
    fn log(&self, level: &str, msg: &str) {
        write_log(&self.log_file, level, msg);
    }
}

/// Logs a failed command with its name, then hands the error back to the window.
fn logged<T>(st: &AppState, cmd: &str, r: Result<T, String>) -> Result<T, String> {
    if let Err(e) = &r {
        st.log("ERROR", &format!("{cmd}: {e}"));
    }
    r
}

impl AppState {
    fn cat(&self) -> Arc<Catalog> {
        // A poisoned lock only means a command panicked mid-update; the catalog itself is immutable.
        self.catalog.lock().unwrap_or_else(|p| p.into_inner()).clone()
    }
}

fn s<E: std::fmt::Display>(e: E) -> String {
    e.to_string()
}

/// The words of a panic, for the error the window shows.
fn panic_words(p: Box<dyn std::any::Any + Send>) -> String {
    p.downcast_ref::<&str>()
        .map(|s| s.to_string())
        .or_else(|| p.downcast_ref::<String>().cloned())
        .unwrap_or_else(|| "unknown cause".into())
}

/// Runs a command's work on a worker thread, so the window never freezes on a slow disk or a big folder.
/// A bug in Studio (a panic) becomes an error the window shows, instead of a request that never answers;
/// the panic hook has already written where it happened to studio.log. Failures are logged with `cmd`.
async fn work<T: Send + 'static>(st: &AppState, cmd: &str, f: impl FnOnce() -> CmdResult<T> + Send + 'static) -> CmdResult<T> {
    let r = tauri::async_runtime::spawn_blocking(move || {
        std::panic::catch_unwind(std::panic::AssertUnwindSafe(f)).unwrap_or_else(|p| {
            Err(tr(
                "Studio hit a bug here ({cause}). The details are in the Studio log; Settings > Make a report for a bug collects them.",
                &[("cause", panic_words(p))],
            ))
        })
    })
    .await
    .unwrap_or_else(|e| Err(tr("Studio's worker stopped unexpectedly: {error}", &[("error", e.to_string())])));
    logged(st, cmd, r)
}

// ---------------------------------------------------------------- settings

#[derive(Debug, Clone, Default, Serialize, Deserialize)]
struct Settings {
    #[serde(default)]
    game: Option<String>,
    #[serde(default)]
    sdk: Option<String>,
    #[serde(default)]
    catalog: Option<String>,
    /// When Studio last asked GitHub for a newer ID list (Unix seconds), so it asks at most once a day.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    ids_checked: Option<u64>,
    #[serde(default)]
    author: String,
    #[serde(default)]
    recent: Vec<String>,
    #[serde(default)]
    theme: Option<String>,
    /// Advanced mode (every step, tool and detail). Off by default: basic mode.
    #[serde(default)]
    advanced: bool,
    /// The window's side: `player` (install, update, status) or `author` (the mod tools). None: not chosen yet.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    view: Option<String>,
    /// The window's language (studio/locales/<lang>.json); None: the system language, else English.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    language: Option<String>,
    /// UI zoom percentage (`75..=125`). None keeps `100`.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    ui_scale: Option<u16>,
    /// Script editor font size in pixels (`9..=22`). None keeps `12`.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    editor_font_size: Option<u16>,
    /// Output / live-log drawer height in pixels (`120..=640`). None keeps `220`.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    output_height: Option<u16>,
    /// Lua scripter left sidebar width in pixels (`220..=640`). None keeps `290`.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    scripter_sidebar_width: Option<u16>,
    /// Shown once by the window (e.g. the file was damaged); never saved.
    #[serde(default, skip_deserializing, skip_serializing_if = "Option::is_none")]
    notice: Option<String>,
}

/// Reads settings.json. A file that no longer parses is kept as settings.json.bad and logged,
/// so a damaged file costs the author their recent folders, not a Studio that won't start.
fn load_settings(p: &Path, log: &Path) -> Settings {
    let Ok(t) = std::fs::read_to_string(p) else {
        return Settings::default();
    };
    match serde_json::from_str(&t) {
        Ok(v) => v,
        Err(e) => {
            let bad = p.with_extension("json.bad");
            let _ = std::fs::rename(p, &bad);
            write_log(
                log,
                "WARN",
                &format!(
                    "settings file was damaged ({e}); kept it as {} and started fresh",
                    bad.display()
                ),
            );
            Settings {
                notice: Some(format!(
                    "Studio's settings were damaged, so it started with defaults (your old file is kept as {}). Choose the game and SDK folders again on Set up if they aren't found.",
                    bad.display()
                )),
                ..Settings::default()
            }
        }
    }
}

#[tauri::command]
async fn settings_get(st: State<'_, AppState>) -> CmdResult<Settings> {
    let (p, log) = (st.settings_file.clone(), st.log_file.clone());
    let mut v = work(&st, "settings_get", move || Ok(load_settings(&p, &log))).await?;
    let mut notes: Vec<String> = std::mem::take(&mut *st.notices.lock().unwrap_or_else(|e| e.into_inner()));
    notes.extend(v.notice.take());
    v.notice = (!notes.is_empty()).then(|| notes.join(" "));
    Ok(v)
}

#[tauri::command]
async fn settings_set(st: State<'_, AppState>, settings: Settings) -> CmdResult<()> {
    let p = st.settings_file.clone();
    work(&st, "settings_set", move || {
        if let Some(d) = p.parent() {
            std::fs::create_dir_all(d).map_err(|e| tr("Couldn't make {folder}: {error}", &[("folder", d.display().to_string()), ("error", e.to_string())]))?;
        }
        // Write a new file, then swap it in: a crash mid-write never leaves half a settings file.
        let tmp = p.with_extension("json.tmp");
        std::fs::write(&tmp, serde_json::to_string_pretty(&settings).map_err(s)?)
            .and_then(|_| std::fs::rename(&tmp, &p))
            .map_err(|e| tr("Couldn't save the settings to {file}: {error}", &[("file", p.display().to_string()), ("error", e.to_string())]))
    })
    .await
}

/// The window's language, for the texts the core makes (check items, set-up checks). The command line never
/// calls this, so its output stays English.
#[tauri::command]
fn set_language(lang: String) {
    studio_core::i18n::set_language(&lang);
}

// ---------------------------------------------------------------- catalog

#[derive(Serialize)]
struct CatalogInfo {
    source: studio_core::catalog::Source,
    count: usize,
    retired: usize,
    builds: Vec<studio_core::catalog::Build>,
    latest: Option<String>,
    areas: Vec<(String, usize)>,
    kinds: Vec<(String, usize)>,
}

fn info(c: &Catalog) -> CatalogInfo {
    let mut kinds: std::collections::BTreeMap<String, usize> = Default::default();
    for i in c.ids.iter().filter(|i| !i.retired) {
        *kinds.entry(i.kind.clone()).or_default() += 1;
    }
    CatalogInfo {
        source: c.source.clone(),
        count: c.ids.iter().filter(|i| !i.retired).count(),
        retired: c.ids.iter().filter(|i| i.retired).count(),
        builds: c.builds.clone(),
        latest: c.latest().map(|b| b.build.clone()),
        areas: c.areas(),
        kinds: kinds.into_iter().collect(),
    }
}

#[derive(Serialize)]
struct IdsUpdate {
    info: CatalogInfo,
    /// The ids.json Studio now uses, to remember in the settings.
    path: String,
    /// The data release it came from, data-<build>.
    tag: String,
    /// A new file came from GitHub (false: the newest was already here).
    downloaded: bool,
    /// Studio switched to it (false: the list it uses is newer, such as an SDK's).
    adopted: bool,
}

/// "Update from GitHub": the newest ID list from CDAL's data releases (studio_core::ids_update), used
/// when it isn't older than the one Studio has.
#[tauri::command]
async fn catalog_update(app: tauri::AppHandle, st: State<'_, AppState>) -> CmdResult<IdsUpdate> {
    let dir = app.path().app_config_dir().map_err(s)?.join("catalog");
    let u = work(&st, "catalog_update", move || studio_core::ids_update::update(&dir)).await?;
    let p = u.path.clone();
    let new = work(&st, "catalog_update", move || Catalog::load(Path::new(&p)).map_err(s)).await?;
    let cur = st.cat();
    let same_file = cur.source.path.as_deref() == Some(u.path.as_str());
    let adopted = same_file
        || new.builds.len() > cur.builds.len()
        || (new.builds.len() == cur.builds.len() && new.ids.len() >= cur.ids.len());
    st.log(
        "INFO",
        &format!(
            "ID list from GitHub: {} ({} IDs, newest build {}), downloaded {}, used {}",
            u.tag,
            new.ids.len(),
            new.latest().map(|b| b.build.as_str()).unwrap_or("none"),
            u.downloaded,
            adopted
        ),
    );
    if adopted {
        *st.catalog.lock().unwrap_or_else(|p| p.into_inner()) = Arc::new(new);
    }
    Ok(IdsUpdate {
        info: info(&st.cat()),
        path: u.path,
        tag: u.tag,
        downloaded: u.downloaded,
        adopted,
    })
}

#[tauri::command]
fn catalog_info(st: State<AppState>) -> CatalogInfo {
    info(&st.cat())
}

#[tauri::command]
async fn catalog_load(st: State<'_, AppState>, path: Option<String>) -> CmdResult<CatalogInfo> {
    let c = work(&st, "catalog_load", move || match path.as_deref().filter(|p| !p.is_empty()) {
        Some(p) => Catalog::load(Path::new(p)).map_err(|e| {
            tr(
                "{error}. Choose a CDAL repository or SDK folder (it has docs/reference/ids.json), or the ids.json file itself.",
                &[("error", e.to_string())],
            )
        }),
        None => Catalog::embedded().map_err(s),
    })
    .await?;
    let i = info(&c);
    st.log(
        "INFO",
        &format!(
            "catalog: {} IDs, newest build {}, from {}",
            i.count,
            i.latest.as_deref().unwrap_or("none"),
            c.source.path.as_deref().unwrap_or("built in")
        ),
    );
    *st.catalog.lock().unwrap_or_else(|p| p.into_inner()) = Arc::new(c);
    Ok(i)
}

#[derive(Serialize)]
struct IdRow {
    id: u32,
    name: String,
    cpp: String,
    kind: String,
    area: String,
    retired: bool,
    status: Option<String>,
    summary: String,
    has_prototype: bool,
}

fn row(c: &Catalog, i: &Id) -> IdRow {
    let latest = c.latest().map(|b| b.build.as_str()).unwrap_or("");
    let mut summary: String = i.description.split(". ").next().unwrap_or("").chars().take(160).collect();
    if summary.len() < i.description.len() && !summary.ends_with('.') {
        summary.push('…');
    }
    IdRow {
        id: i.id,
        name: i.name.clone(),
        cpp: i.cpp.clone(),
        kind: i.kind.clone(),
        area: i.area.clone(),
        retired: i.retired,
        status: i.value_on(latest).map(|v| v.status.clone()),
        summary,
        has_prototype: i.prototype.is_some(),
    }
}

#[derive(Serialize)]
struct SearchResult {
    total: usize,
    rows: Vec<IdRow>,
    micros: u128,
}

#[tauri::command(async)]
fn catalog_search(st: State<AppState>, query: String, filter: Filter, limit: usize) -> SearchResult {
    let t = std::time::Instant::now();
    let c = st.cat();
    let hits = c.search(&query, &filter, usize::MAX);
    let total = hits.len();
    let rows = hits.iter().take(limit.max(1)).map(|h| row(&c, &c.ids[h.index])).collect();
    SearchResult {
        total,
        rows,
        micros: t.elapsed().as_micros(),
    }
}

#[tauri::command]
fn catalog_get(st: State<AppState>, id: u32) -> CmdResult<serde_json::Value> {
    let c = st.cat();
    let i = c.get(id).ok_or_else(|| format!("no ID {id} in this catalog"))?;
    let builds: Vec<_> = c
        .builds
        .iter()
        .map(|b| serde_json::json!({"build": b.build, "value": i.value_on(&b.build).map(|v| format!("0x{:X}", v.value)), "status": i.value_on(&b.build).map(|v| v.status.clone())}))
        .collect();
    let mut v = serde_json::to_value(i).map_err(s)?;
    v["build_values"] = serde_json::Value::Array(builds);
    v["short"] = serde_json::Value::String(i.short_cpp().to_string());
    if let Some((ret, args)) = plan::function_signature(i) {
        v["cpp_signature"] = serde_json::json!({"ret": ret, "args": args});
    }
    Ok(v)
}

/// Resolves a list of names for chips: name, status on the newest build, kind.
#[tauri::command]
fn catalog_names(st: State<AppState>, names: Vec<String>) -> Vec<Option<IdRow>> {
    let c = st.cat();
    names.iter().map(|n| c.by_name(n).map(|i| row(&c, i))).collect()
}

// ---------------------------------------------------------------- doctor

/// When the chosen SDK carries a newer ID list than the one built into Studio, use it: authors then
/// see new IDs and builds without loading anything by hand. A list the author loaded on purpose
/// (Settings) is never replaced. Returns where the new list came from.
async fn adopt_sdk_catalog(st: &AppState, sdk: Option<&str>) -> Option<String> {
    let path = doctor::sdk_catalog(Path::new(sdk.filter(|s| !s.is_empty())?))?;
    let cur = st.cat();
    if cur.source.path.is_some() && cur.source.path.as_deref() != Some(&*path.display().to_string()) {
        return None;
    }
    let stamp = std::fs::metadata(&path).and_then(|m| m.modified()).ok();
    {
        let mut seen = st.sdk_catalog_seen.lock().unwrap_or_else(|p| p.into_inner());
        if seen.as_ref() == Some(&(path.clone(), stamp)) {
            return None;
        }
        *seen = Some((path.clone(), stamp));
    }
    let p2 = path.clone();
    let new = tauri::async_runtime::spawn_blocking(move || Catalog::load(&p2)).await.ok()?;
    let new = match new {
        Ok(c) => c,
        Err(e) => {
            st.log("WARN", &format!("the SDK's ID list {} didn't load: {e}", path.display()));
            return None;
        }
    };
    let newer = new.builds.len() > cur.builds.len() || (new.builds.len() == cur.builds.len() && new.ids.len() > cur.ids.len());
    if !newer {
        return None;
    }
    st.log(
        "INFO",
        &format!(
            "using the SDK's newer ID list {} ({} IDs, {} builds; built in: {} IDs, {} builds)",
            path.display(),
            new.ids.len(),
            new.builds.len(),
            cur.ids.len(),
            cur.builds.len()
        ),
    );
    *st.catalog.lock().unwrap_or_else(|p| p.into_inner()) = Arc::new(new);
    Some(path.display().to_string())
}

#[tauri::command]
async fn run_doctor(st: State<'_, AppState>, game: Option<String>, sdk: Option<String>) -> CmdResult<doctor::Report> {
    let sdk_switch = adopt_sdk_catalog(&st, sdk.as_deref()).await;
    let c = st.cat();
    let r = tauri::async_runtime::spawn_blocking(move || {
        doctor::run(
            &c,
            game.as_deref().filter(|g| !g.is_empty()).map(Path::new),
            sdk.as_deref().filter(|g| !g.is_empty()).map(Path::new),
            true,
        )
    })
    .await
    .map_err(|e| tr("The set-up check stopped unexpectedly: {error}", &[("error", e.to_string())]));
    let mut r = logged(&st, "run_doctor", r)?;
    if let Some(from) = sdk_switch {
        if let Some(c) = r.checks.iter_mut().find(|c| c.id == "catalog") {
            c.detail = format!("{} {}", c.detail, tr("Studio uses the newer list from your SDK ({from}).", &[("from", from.to_string())]));
        }
    }
    // Studio installed inside the game folder: its files don't belong there, and an update of the game or a
    // "verify files" in Steam can break it.
    let exe = std::env::current_exe().ok();
    let root = r.game.as_ref().and_then(|g| Path::new(&g.bin64).parent().map(Path::to_path_buf));
    if let (Some(exe), Some(root)) = (exe, root) {
        if doctor::is_inside(&exe, &root) {
            let at = exe.parent().map(|p| p.display().to_string()).unwrap_or_default();
            r.checks.push(doctor::Check {
                id: "studio_in_game".into(),
                title: tr("CDAL Studio in the game folder", &[]),
                state: doctor::State::Warn,
                detail: tr("Studio is installed in {folder}, inside the game folder. Nothing of Studio goes into the game.", &[("folder", at.clone())]),
                fix: tr("Uninstall it with uninstall.exe in {folder}, then run the CDAL Studio setup again and keep its default folder.", &[("folder", at)]),
            });
        }
    }
    let line: Vec<String> = r
        .checks
        .iter()
        .map(|c| format!("{}={:?}", c.id, c.state).to_lowercase())
        .collect();
    st.log(
        "INFO",
        &format!(
            "doctor: build {}; {}",
            r.game
                .as_ref()
                .and_then(|g| g.build.clone())
                .unwrap_or_else(|| "unknown".into()),
            line.join(" ")
        ),
    );
    for c in r
        .checks
        .iter()
        .filter(|c| matches!(c.state, doctor::State::Fail | doctor::State::Warn))
    {
        st.log("WARN", &format!("doctor {}: {} {}", c.id, c.detail, c.fix));
    }
    Ok(r)
}

#[tauri::command]
async fn find_games(st: State<'_, AppState>) -> CmdResult<Vec<String>> {
    work(&st, "find_games", || {
        Ok(doctor::find_games().into_iter().map(|p| p.display().to_string()).collect())
    })
    .await
}

// ---------------------------------------------------------------- port: scan and plan

#[derive(Serialize)]
struct ScanResult {
    report: scan::Report,
    findings: Vec<plan::Finding>,
    features: Vec<plan::PlanFeature>,
    markdown: String,
    millis: u128,
}

#[tauri::command]
async fn run_scan(st: State<'_, AppState>, folder: String, all: bool) -> CmdResult<ScanResult> {
    let c = st.cat();
    let t = std::time::Instant::now();
    let f2 = folder.clone();
    let r = work(&st, "run_scan", move || -> CmdResult<ScanResult> {
        let report = scan::scan(&c, Path::new(&f2), all).map_err(s)?;
        let findings = plan::findings_linked(&c, &report, Path::new(&f2));
        let features = plan::auto_features(&findings);
        let markdown = scan::to_markdown(&report, &c);
        Ok(ScanResult {
            report,
            findings,
            features,
            markdown,
            millis: 0,
        })
    })
    .await?;
    st.log(
        "INFO",
        &format!(
            "scan {folder}: {} files, {} patterns, {} values, {} hooks, process check {}",
            r.report.files,
            r.report.patterns.len(),
            r.report.values.len(),
            r.report.hooks.len(),
            r.report.game_check
        ),
    );
    if r.report.files == 0 {
        st.log(
            "WARN",
            &format!("scan {folder}: no source files (.cpp .h .c .rs .cs .lua .ini .json ...) outside bundled-library folders"),
        );
    }
    *st.last_scan.lock().unwrap_or_else(|p| p.into_inner()) = Some(r.report.clone());
    Ok(ScanResult {
        millis: t.elapsed().as_millis(),
        ..r
    })
}

#[tauri::command]
async fn render_plan(st: State<'_, AppState>, plan: plan::Plan) -> CmdResult<plan::Rendered> {
    let c = st.cat();
    let rep = st.last_scan.lock().unwrap_or_else(|p| p.into_inner()).clone();
    work(&st, "render_plan", move || {
        let rep = rep.ok_or_else(|| tr("Scan the mod first: open Map with the mod's source folder.", &[]))?;
        Ok(plan::render(&c, &rep, &plan))
    })
    .await
}

#[tauri::command]
async fn write_text(st: State<'_, AppState>, path: String, text: String) -> CmdResult<String> {
    let n = text.len();
    let r = work(&st, "write_text", move || {
        let p = PathBuf::from(&path);
        if let Some(d) = p.parent() {
            std::fs::create_dir_all(d).map_err(|e| format!("couldn't make {}: {e}", d.display()))?;
        }
        std::fs::write(&p, &text).map_err(|e| format!("couldn't write {}: {e}", p.display()))?;
        Ok(p.display().to_string())
    })
    .await?;
    st.log("INFO", &format!("wrote {r} ({n} bytes)"));
    Ok(r)
}

#[tauri::command]
fn path_join(base: String, name: String) -> String {
    Path::new(&base).join(name).display().to_string()
}

/// A missing or slow (network) drive must not freeze the window, so this runs off the UI thread too.
#[tauri::command(async)]
fn path_exists(path: String) -> bool {
    Path::new(&path).exists()
}

/// "dir", "file" or "none": what a dropped or remembered path is.
#[tauri::command(async)]
fn path_kind(path: String) -> &'static str {
    let p = Path::new(&path);
    if p.is_dir() {
        "dir"
    } else if p.is_file() {
        "file"
    } else {
        "none"
    }
}

/// What a built mod (.asi or .dll) uses, for porting it without its source in hand.
#[tauri::command]
async fn inspect_binary(st: State<'_, AppState>, path: String) -> CmdResult<studio_core::inspect::Inspection> {
    let c = st.cat();
    let r = work(&st, "inspect_binary", move || {
        studio_core::inspect::inspect(&c, Path::new(&path)).map_err(s)
    })
    .await?;
    st.log(
        "INFO",
        &format!(
            "inspected {}: cdal={} hook libs={:?} patterns={} links={}",
            r.file,
            r.uses_cdal,
            r.hook_libraries,
            r.scan.patterns.len(),
            r.links.len()
        ),
    );
    Ok(r)
}

/// Downloads a mod's source from its GitHub link into Documents\CDAL Studio\sources and returns
/// the folder to port.
#[tauri::command]
async fn fetch_source(app: tauri::AppHandle, st: State<'_, AppState>, url: String) -> CmdResult<String> {
    // Documents, else the home folder's Documents, else Studio's own data folder.
    let p = app.path();
    let base = p
        .document_dir()
        .or_else(|_| p.home_dir().map(|h| h.join("Documents")))
        .or_else(|_| p.app_data_dir())
        .map_err(|e| format!("couldn't find a folder to download into: {e}"))?;
    let parent = base.join("CDAL Studio").join("sources");
    let u2 = url.clone();
    let dir = work(&st, "fetch_source", move || {
        studio_core::fetch::download_github(&u2, &parent).map_err(s)
    })
    .await?;
    st.log("INFO", &format!("downloaded {url} to {}", dir.display()));
    Ok(dir.display().to_string())
}

/// The folder inside a download wrapper (`Mod@1a2b3c4/Mod`) that holds the mod's source.
#[tauri::command(async)]
fn source_root(path: String) -> String {
    scan::source_root(Path::new(&path)).display().to_string()
}

/// A cheap fingerprint of a mod's source files (how many, total size, newest change), so the window can
/// re-run Check when the author saves a file. Same files as the scan reads.
#[tauri::command]
async fn source_stamp(st: State<'_, AppState>, folder: String) -> CmdResult<String> {
    work(&st, "source_stamp", move || {
        let files = scan::source_files(Path::new(&folder), false).map_err(s)?;
        let (mut size, mut newest) = (0u64, 0u128);
        for f in &files {
            if let Ok(m) = std::fs::metadata(f) {
                size += m.len();
                let t = m.modified().ok().and_then(|t| t.duration_since(std::time::UNIX_EPOCH).ok());
                newest = newest.max(t.map(|d| d.as_nanos()).unwrap_or(0));
            }
        }
        Ok(format!("{}:{size}:{newest}", files.len()))
    })
    .await
}

// ---------------------------------------------------------------- check, new, enroll

#[tauri::command]
async fn run_check(st: State<'_, AppState>, folder: String) -> CmdResult<check::Report> {
    let c = st.cat();
    let f2 = folder.clone();
    let r = work(&st, "run_check", move || check::run(&c, Path::new(&f2)).map_err(s)).await?;
    let line: Vec<String> = r
        .items
        .iter()
        .map(|i| format!("{}={:?}", i.id, i.state).to_lowercase())
        .collect();
    st.log(
        "INFO",
        &format!(
            "check {folder} ({}): {}; requires CDAL {}",
            r.flavor,
            line.join(" "),
            r.requires_cdal
        ),
    );
    Ok(r)
}

#[tauri::command]
async fn scaffold_preview(st: State<'_, AppState>, options: scaffold::Options) -> CmdResult<Vec<(String, String)>> {
    work(&st, "scaffold_preview", move || scaffold::preview(&options).map_err(s)).await
}

#[tauri::command]
async fn scaffold_create(st: State<'_, AppState>, options: scaffold::Options) -> CmdResult<scaffold::Created> {
    let flavor = options.flavor;
    let c = work(&st, "scaffold_create", move || scaffold::create(&options).map_err(s)).await?;
    st.log("INFO", &format!("new {flavor:?} project {}", c.folder));
    Ok(c)
}

#[tauri::command]
async fn bsx_config_get(st: State<'_, AppState>, game: Option<String>) -> CmdResult<bsx_config::ConfigReport> {
    work(&st, "bsx_config_get", move || {
        let bin = match game.filter(|g| !g.trim().is_empty()) {
            Some(g) => PathBuf::from(g),
            None => doctor::find_games().into_iter().next().ok_or("no game folder set")?,
        };
        Ok(bsx_config::read(&bin))
    })
    .await
}

#[tauri::command]
async fn bsx_config_set(
    st: State<'_, AppState>,
    game: Option<String>,
    updates: Vec<(String, String)>,
) -> CmdResult<bsx_config::ConfigReport> {
    let r = work(&st, "bsx_config_set", move || {
        let bin = match game.filter(|g| !g.trim().is_empty()) {
            Some(g) => PathBuf::from(g),
            None => doctor::find_games().into_iter().next().ok_or("no game folder set")?,
        };
        bsx_config::set(&bin, &updates).map_err(s)
    })
    .await?;
    st.log("INFO", &format!("bsx-config updated ({})", r.bin64));
    Ok(r)
}

#[tauri::command]
async fn scripter_list_scripts(
    st: State<'_, AppState>,
    game: Option<String>,
) -> CmdResult<Vec<scripter::InstalledScript>> {
    work(&st, "scripter_list_scripts", move || {
        let bin = match game.filter(|g| !g.trim().is_empty()) {
            Some(g) => PathBuf::from(g),
            None => doctor::find_games().into_iter().next().ok_or("no game folder set")?,
        };
        scripter::list_installed_scripts(&bin).map_err(s)
    })
    .await
}

#[tauri::command]
async fn scripter_list_files(st: State<'_, AppState>, root: String) -> CmdResult<Vec<String>> {
    work(&st, "scripter_list_files", move || {
        scripter::list_files(Path::new(&root)).map_err(s)
    })
    .await
}

#[tauri::command]
async fn scripter_read_file(st: State<'_, AppState>, root: String, rel: String) -> CmdResult<String> {
    work(&st, "scripter_read_file", move || {
        scripter::read_file(Path::new(&root), &rel).map_err(s)
    })
    .await
}

#[tauri::command]
async fn scripter_write_file(
    st: State<'_, AppState>,
    root: String,
    rel: String,
    content: String,
) -> CmdResult<()> {
    work(&st, "scripter_write_file", move || {
        scripter::write_file(Path::new(&root), &rel, &content).map_err(s)
    })
    .await
}

#[tauri::command]
async fn scripter_deploy_approve(
    st: State<'_, AppState>,
    source: String,
    game: Option<String>,
    script_id: Option<String>,
) -> CmdResult<scripter::DeployOutcome> {
    let r = work(&st, "scripter_deploy_approve", move || {
        let bin = match game.filter(|g| !g.trim().is_empty()) {
            Some(g) => PathBuf::from(g),
            None => doctor::find_games().into_iter().next().ok_or("no game folder set")?,
        };
        scripter::deploy_and_approve(Path::new(&source), &bin, script_id.as_deref()).map_err(s)
    })
    .await?;
    st.log("INFO", &format!("deployed BSX Lua script {} -> {}", r.script_id, r.target_folder));
    Ok(r)
}

#[tauri::command]
async fn scripter_list_examples(st: State<'_, AppState>, sdk: Option<String>) -> CmdResult<Vec<scripter::GalleryExample>> {
    work(&st, "scripter_list_examples", move || {
        let p = sdk.filter(|v| !v.trim().is_empty()).map(PathBuf::from);
        Ok(scripter::list_gallery_examples(p.as_deref()))
    })
    .await
}

#[tauri::command]
async fn scripter_clone_example(
    st: State<'_, AppState>,
    sdk: Option<String>,
    example_id: String,
    parent: String,
    name: String,
    author: String,
) -> CmdResult<scaffold::Created> {
    work(&st, "scripter_clone_example", move || {
        let p = sdk.filter(|v| !v.trim().is_empty()).map(PathBuf::from);
        scripter::clone_gallery_example(p.as_deref(), &example_id, Path::new(&parent), &name, &author).map_err(s)
    })
    .await
}

#[tauri::command]
async fn scripter_export_zip(
    st: State<'_, AppState>,
    source: String,
    out_zip: String,
    layout: Option<scripter::ExportLayout>,
) -> CmdResult<scripter::ExportOutcome> {
    let cat = st.cat();
    let r = work(&st, "scripter_export_zip", move || {
        scripter::export_mod_zip_with_layout(
            &cat,
            Path::new(&source),
            Path::new(&out_zip),
            layout.unwrap_or(scripter::ExportLayout::Bin64Root),
        )
        .map_err(s)
    })
    .await?;
    st.log("INFO", &format!("exported BSX Lua zip {} ({} files, layout={})", r.zip_path, r.files_packed, r.layout));
    Ok(r)
}

#[tauri::command]
async fn scripter_approve_with_caps(
    st: State<'_, AppState>,
    game: Option<String>,
    script_id: String,
) -> CmdResult<scripter::ConsentOutcome> {
    let r = work(&st, "scripter_approve_with_caps", move || {
        let bin = match game.filter(|g| !g.trim().is_empty()) {
            Some(g) => PathBuf::from(g),
            None => doctor::find_games().into_iter().next().ok_or("no game folder set")?,
        };
        scripter::approve_with_capabilities(&bin, &script_id).map_err(s)
    })
    .await?;
    st.log(
        "INFO",
        &format!("approved {} + enabled {} capability flag(s)", r.script.id, r.enabled_caps.len()),
    );
    Ok(r)
}

#[tauri::command]
async fn scripter_preflight(
    st: State<'_, AppState>,
    source: String,
    game: Option<String>,
) -> CmdResult<scripter::PreflightReport> {
    work(&st, "scripter_preflight", move || {
        let bin = match game.filter(|g| !g.trim().is_empty()) {
            Some(g) => PathBuf::from(g),
            None => doctor::find_games().into_iter().next().ok_or("no game folder set")?,
        };
        scripter::deploy_preflight(Path::new(&source), &bin).map_err(s)
    })
    .await
}

#[tauri::command]
async fn scripter_test_offline(
    st: State<'_, AppState>,
    source: String,
    sdk: Option<String>,
) -> CmdResult<scripter::OfflineTestOutcome> {
    let src_copy = source.clone();
    let r = work(&st, "scripter_test_offline", move || {
        let p = sdk.filter(|v| !v.trim().is_empty()).map(PathBuf::from);
        scripter::run_offline_test(Path::new(&src_copy), p.as_deref()).map_err(s)
    })
    .await?;
    st.log(
        if r.ok { "INFO" } else { "WARN" },
        &format!(
            "offline test {}: ok={} ({} ms, {} script(s), {} UI panel(s))",
            source,
            r.ok,
            r.duration_ms,
            r.scripts.len(),
            r.panels.len()
        ),
    );
    Ok(r)
}

#[tauri::command]
async fn scripter_set_enabled(
    st: State<'_, AppState>,
    game: Option<String>,
    script_id: String,
    enabled: bool,
) -> CmdResult<scripter::InstalledScript> {
    let r = work(&st, "scripter_set_enabled", move || {
        let bin = match game.filter(|g| !g.trim().is_empty()) {
            Some(g) => PathBuf::from(g),
            None => doctor::find_games().into_iter().next().ok_or("no game folder set")?,
        };
        scripter::set_script_enabled(&bin, &script_id, enabled).map_err(s)
    })
    .await?;
    st.log(
        "INFO",
        &format!("script {} {}", r.id, if r.enabled { "enabled" } else { "disabled" }),
    );
    Ok(r)
}

#[tauri::command]
async fn scripter_set_approval(
    st: State<'_, AppState>,
    game: Option<String>,
    script_id: String,
    approved: bool,
) -> CmdResult<scripter::InstalledScript> {
    let r = work(&st, "scripter_set_approval", move || {
        let bin = match game.filter(|g| !g.trim().is_empty()) {
            Some(g) => PathBuf::from(g),
            None => doctor::find_games().into_iter().next().ok_or("no game folder set")?,
        };
        scripter::set_script_approval(&bin, &script_id, approved).map_err(s)
    })
    .await?;
    st.log(
        "INFO",
        &format!(
            "script {} approval {}",
            r.id,
            if approved { "granted" } else { "revoked" }
        ),
    );
    Ok(r)
}

#[tauri::command]
async fn scripter_import_zip(
    st: State<'_, AppState>,
    zip_path: String,
    game: Option<String>,
) -> CmdResult<scripter::ImportOutcome> {
    let r = work(&st, "scripter_import_zip", move || {
        let bin = match game.filter(|g| !g.trim().is_empty()) {
            Some(g) => PathBuf::from(g),
            None => doctor::find_games().into_iter().next().ok_or("no game folder set")?,
        };
        scripter::import_mod_zip(Path::new(&zip_path), &bin).map_err(s)
    })
    .await?;
    st.log(
        "INFO",
        &format!("imported BSX Lua script {} ({} files) -> {}", r.script_id, r.files_extracted, r.target_folder),
    );
    Ok(r)
}

#[tauri::command]
async fn scripter_open_vscode(
    st: State<'_, AppState>,
    source: String,
    sdk: Option<String>,
) -> CmdResult<scripter::VscodeOutcome> {
    work(&st, "scripter_open_vscode", move || {
        let p = sdk.filter(|v| !v.trim().is_empty()).map(PathBuf::from);
        scripter::open_in_vscode(Path::new(&source), p.as_deref()).map_err(s)
    })
    .await
}

#[tauri::command]
async fn scripter_install_kit(st: State<'_, AppState>, folder: String) -> CmdResult<String> {
    work(&st, "scripter_install_kit", move || {
        scripter::install_helper_kit(Path::new(&folder)).map_err(s)
    })
    .await
}

#[tauri::command]
async fn scripter_agent_prompt(
    st: State<'_, AppState>,
    folder: String,
    goal: String,
) -> CmdResult<String> {
    let (sp, lp) = (st.settings_file.clone(), st.log_file.clone());
    work(&st, "scripter_agent_prompt", move || {
        let cfg = load_settings(&sp, &lp);
        let sdk = cfg.sdk.filter(|v| !v.trim().is_empty()).map(PathBuf::from);
        let game = cfg.game.filter(|v| !v.trim().is_empty()).map(PathBuf::from);
        Ok(scripter::render_lua_agent_prompt(
            Path::new(&folder),
            &goal,
            sdk.as_deref(),
            game.as_deref(),
        ))
    })
    .await
}

#[tauri::command]
async fn scripter_with_agent(
    st: State<'_, AppState>,
    folder: String,
    goal: String,
    agent: String,
) -> CmdResult<AgentStart> {
    let (sp, lp) = (st.settings_file.clone(), st.log_file.clone());
    let r = work(&st, "scripter_with_agent", move || {
        let f = Path::new(&folder);
        if !f.is_dir() {
            return Err(format!("{} is not a folder", f.display()));
        }
        let cfg = load_settings(&sp, &lp);
        let sdk = cfg.sdk.filter(|v| !v.trim().is_empty()).map(PathBuf::from);
        let game = cfg.game.filter(|v| !v.trim().is_empty()).map(PathBuf::from);
        let prompt = scripter::render_lua_agent_prompt(f, &goal, sdk.as_deref(), game.as_deref());
        let data_dir = f.join("data");
        std::fs::create_dir_all(&data_dir).map_err(s)?;
        std::fs::write(data_dir.join("cdal-agent-prompt.txt"), prompt).map_err(s)?;
        let _ = scripter::write_luarc_for_project(f, sdk.as_deref());
        let files = scripter::list_files(f).map_err(s)?.len();
        let kickoff = "Read data/cdal-agent-prompt.txt in this folder and implement or update the BSX Lua script cleanly. Verify with Studio MCP check_script and test_script_offline when done.";
        let found = workcopy::agents().into_iter().find(|a| a.id == agent);
        let (how, name, error) = match (agent.as_str(), found) {
            ("", _) => ("copy", String::new(), String::new()),
            (_, None) => ("missing", agent.clone(), String::new()),
            (_, Some(a)) => match launch_with_kickoff(&a, f, "CDAL Lua", kickoff) {
                Ok(()) if a.terminal => ("terminal", a.name.clone(), String::new()),
                Ok(()) => ("editor", a.name.clone(), String::new()),
                Err(e) => ("failed", a.name.clone(), e),
            },
        };
        Ok(AgentStart {
            folder: f.display().to_string(),
            files,
            skipped: vec![],
            launched: how == "terminal" || how == "editor",
            how,
            agent: name,
            error,
        })
    })
    .await?;
    st.log(
        "INFO",
        &format!(
            "scripter with agent: {} ({} files), launched {}",
            r.folder, r.files, r.launched
        ),
    );
    Ok(r)
}

#[tauri::command]
async fn dev_bridge_status(st: State<'_, AppState>) -> CmdResult<dev_bridge::DevBridgeStatus> {
    work(&st, "dev_bridge_status", || Ok(dev_bridge::status())).await
}

#[tauri::command]
async fn dev_bridge_reload(st: State<'_, AppState>, folder: Option<String>) -> CmdResult<dev_bridge::DevBridgeReloadOutcome> {
    let r = work(&st, "dev_bridge_reload", move || Ok(dev_bridge::reload(folder.as_deref()))).await?;
    if r.connected && r.ok {
        st.log(
            "INFO",
            &format!(
                "dev bridge hot-reloaded {} ({} script(s))",
                r.folder.as_deref().unwrap_or("all"),
                r.reloaded
            ),
        );
    }
    Ok(r)
}

#[tauri::command]
async fn dev_bridge_eval(st: State<'_, AppState>, code: String) -> CmdResult<dev_bridge::DevBridgeEvalOutcome> {
    work(&st, "dev_bridge_eval", move || Ok(dev_bridge::eval(&code))).await
}

#[tauri::command]
async fn dev_bridge_inspect(st: State<'_, AppState>) -> CmdResult<dev_bridge::DevBridgeInspectOutcome> {
    work(&st, "dev_bridge_inspect", || Ok(dev_bridge::inspect())).await
}

#[tauri::command]
async fn dev_bridge_item_search(
    st: State<'_, AppState>,
    query: String,
    limit: Option<u32>,
) -> CmdResult<dev_bridge::DevBridgeItemSearchOutcome> {
    work(&st, "dev_bridge_item_search", move || Ok(dev_bridge::item_search(&query, limit))).await
}

#[tauri::command]
async fn dev_bridge_table_search(
    st: State<'_, AppState>,
    table: String,
    query: String,
    limit: Option<u32>,
    cursor: Option<u32>,
) -> CmdResult<dev_bridge::DevBridgeTableSearchOutcome> {
    work(&st, "dev_bridge_table_search", move || {
        Ok(dev_bridge::table_search(&table, &query, limit, cursor))
    })
    .await
}

#[tauri::command]
async fn dev_bridge_tweaks_preview(
    st: State<'_, AppState>,
    tweaks_json: String,
) -> CmdResult<dev_bridge::DevBridgeTweaksPreviewOutcome> {
    work(&st, "dev_bridge_tweaks_preview", move || Ok(dev_bridge::tweaks_preview(&tweaks_json))).await
}

#[tauri::command]
async fn dev_bridge_tweaks_revert(st: State<'_, AppState>) -> CmdResult<dev_bridge::DevBridgeTweaksRevertOutcome> {
    work(&st, "dev_bridge_tweaks_revert", || Ok(dev_bridge::tweaks_revert())).await
}

#[tauri::command]
async fn dev_bridge_hooks_override(
    st: State<'_, AppState>,
    channel: Option<String>,
    script_id: Option<String>,
    priority: Option<i32>,
    muted: Option<bool>,
    clear: bool,
) -> CmdResult<dev_bridge::DevBridgeHooksOverrideOutcome> {
    work(&st, "dev_bridge_hooks_override", move || {
        Ok(dev_bridge::hooks_override(
            channel.as_deref(),
            script_id.as_deref(),
            priority,
            muted,
            clear,
        ))
    })
    .await
}

#[tauri::command]
async fn dev_bridge_approve_script(
    st: State<'_, AppState>,
    folder: String,
    caps_mask: u32,
) -> CmdResult<dev_bridge::DevBridgeApproveOutcome> {
    work(&st, "dev_bridge_approve_script", move || Ok(dev_bridge::approve_script(&folder, caps_mask))).await
}

#[tauri::command]
async fn dev_bridge_event_spy(
    st: State<'_, AppState>,
    since_seq: Option<u64>,
    limit: Option<u32>,
    filter: Option<String>,
) -> CmdResult<dev_bridge::DevBridgeEventSpyOutcome> {
    work(&st, "dev_bridge_event_spy", move || {
        Ok(dev_bridge::event_spy(since_seq, limit, filter.as_deref()))
    })
    .await
}

#[tauri::command]
fn launch_game(app: tauri::AppHandle, st: State<'_, AppState>) -> CmdResult<()> {
    let uri = dev_bridge::game_launch_uri();
    st.log("INFO", &format!("launching Crimson Desert via {uri}"));
    app.opener().open_url(uri, None::<&str>).map_err(s)
}

// ---------------------------------------------------------------- the player's side: CDAL in the game

/// How long an answer from the Hub and GitHub is good for. GitHub allows 60 questions an hour without a sign-in.
const ONLINE_GOOD_FOR: Duration = Duration::from_secs(600);

#[derive(Serialize)]
struct PlayerStatus {
    #[serde(flatten)]
    status: status::Status,
    /// Every copy Steam has, when there is more than one and none is chosen: the player picks first.
    games: Vec<String>,
}

#[tauri::command]
async fn player_status(st: State<'_, AppState>, game: Option<String>, fresh: bool) -> CmdResult<PlayerStatus> {
    let seen = st.online_seen.clone();
    work(&st, "player_status", move || {
        if game.is_none() {
            let games = doctor::find_games();
            if games.len() > 1 {
                return Ok(PlayerStatus {
                    status: status::Status { local: None, loader: None, online: None, next: status::Next::ChooseGame },
                    games: games.iter().map(|g| g.display().to_string()).collect(),
                });
            }
        }
        let ask = |build: Option<&str>| {
            let mut seen = seen.lock().unwrap_or_else(|p| p.into_inner());
            if let Some((at, b, o)) = seen.as_ref() {
                if !fresh && at.elapsed() < ONLINE_GOOD_FOR && b.as_deref() == build {
                    return Some(o.clone());
                }
            }
            let o = status::read_online(build);
            // A failed question is asked again next time.
            *seen = o.error.is_none().then(|| (Instant::now(), build.map(str::to_string), o.clone()));
            Some(o)
        };
        Ok(PlayerStatus { status: status::read_with(game.as_deref().map(Path::new), ask), games: vec![] })
    })
    .await
}

#[derive(Debug, Clone, Copy, Deserialize)]
#[serde(tag = "kind", rename_all = "kebab-case")]
enum PlayerAction {
    Install { bsx: bool },
    Repair { bsx: bool },
    Uninstall { bsx_only: bool, delete_user_files: bool },
    AutoUpdate { on: bool },
}

/// Keeps the window open while the game folder changes, also when the work ends in an error.
struct Changing(Arc<AtomicBool>);

impl Changing {
    fn start(flag: &Arc<AtomicBool>) -> CmdResult<Self> {
        if flag.swap(true, Ordering::SeqCst) {
            return Err(tr("Studio is still installing or removing CDAL. Wait until that is done.", &[]));
        }
        Ok(Changing(flag.clone()))
    }
}

impl Drop for Changing {
    fn drop(&mut self) {
        self.0.store(false, Ordering::SeqCst);
    }
}

#[tauri::command]
async fn player_run(
    st: State<'_, AppState>,
    game: String,
    action: PlayerAction,
    on_step: tauri::ipc::Channel<installer::Step>,
) -> CmdResult<installer::Outcome> {
    let changing = Changing::start(&st.changing_game)?;
    st.log("INFO", &format!("player: {action:?} in {game}"));
    let action = match action {
        PlayerAction::Install { bsx } => installer::Action::Install { bsx },
        PlayerAction::Repair { bsx } => installer::Action::Repair { bsx },
        PlayerAction::Uninstall { bsx_only, delete_user_files } => installer::Action::Uninstall { bsx_only, delete_user_files },
        PlayerAction::AutoUpdate { on } => installer::Action::AutoUpdate { on },
    };
    let r = work(&st, "player_run", move || {
        let _changing = changing;
        installer::run(&doctor::normalize_game_path(Path::new(&game)), action, |s| {
            let _ = on_step.send(s.clone());
        })
    })
    .await;
    if let Ok(o) = &r {
        let level = if o.code == 0 { "INFO" } else { "WARN" };
        st.log(level, &format!("player: {} {} {} changed: {}", o.status, o.reason, o.message, o.changed.join(", ")));
    }
    r
}

/// Adds the official Ultimate ASI Loader, when the game has no loader.
#[tauri::command]
async fn player_loader(st: State<'_, AppState>, game: String) -> CmdResult<loader::Loader> {
    let changing = Changing::start(&st.changing_game)?;
    st.log("INFO", &format!("player: ASI loader in {game}"));
    work(&st, "player_loader", move || {
        let _changing = changing;
        loader::install(&doctor::normalize_game_path(Path::new(&game)))
    })
    .await
}

#[tauri::command]
async fn asi_hook_overlaps(st: State<'_, AppState>, bin64: String) -> CmdResult<dev_bridge::AsiHookOverlapsReport> {
    work(&st, "asi_hook_overlaps", move || Ok(dev_bridge::asi_hook_overlaps(Path::new(&bin64)))).await
}

#[derive(Serialize)]
struct Enrollment {
    key: String,
    file: String,
    text: String,
    errors: Vec<String>,
    statuses: Vec<enroll::BuildStatus>,
    /// The one-line code for the Discord "Enroll my mod" form; None while the file has errors or when the code
    /// is longer than the form takes (then the author saves the file instead).
    code: Option<String>,
    r#mod: enroll::Mod,
}

fn enrollment(c: &Catalog, m: enroll::Mod) -> Enrollment {
    let key = enroll::slug(&m.name);
    let errors = enroll::validate(c, &key, &m);
    let code = if errors.is_empty() {
        enroll::to_code(c, &key, &m).ok().filter(|s| s.chars().count() <= enroll::CODE_LIMIT)
    } else {
        None
    };
    Enrollment {
        file: format!("db/mods/{key}.json"),
        text: enroll::to_json(&m),
        errors,
        statuses: enroll::statuses(c, &m),
        code,
        key,
        r#mod: m,
    }
}

#[tauri::command]
async fn enroll_from_source(st: State<'_, AppState>, folder: String, name: String, author: String) -> CmdResult<Enrollment> {
    let c = st.cat();
    let (c2, f2) = (c.clone(), folder.clone());
    let sf = work(&st, "enroll_from_source", move || {
        features::read(&c2, Path::new(&f2)).map_err(s)
    })
    .await?;
    if sf.features.is_empty() {
        st.log(
            "WARN",
            &format!("enroll {folder}: no require({{...}}) call or CDAL_ID_ array found"),
        );
    }
    let name = if name.trim().is_empty() {
        sf.script.as_ref().map(|s| s.name.clone()).unwrap_or_default()
    } else {
        name
    };
    let author = if author.trim().is_empty() {
        sf.script.as_ref().and_then(|s| s.author.clone()).unwrap_or_default()
    } else {
        author
    };
    let m = enroll::Mod {
        name,
        author,
        site_pack: sf.site_pack,
        pinned_addresses: sf.pinned_addresses,
        bsx_plugin: sf.bsx_plugin,
        script: sf.script.as_ref().map(|s| enroll::ScriptMeta {
            version: s.version.clone(),
            needs_plugins: s.needs_plugins.clone(),
            packs: s.packs.clone(),
        }),
        features: sf.features,
        ..Default::default()
    };
    Ok(enrollment(&c, m))
}

#[tauri::command]
fn enroll_render(st: State<AppState>, r#mod: enroll::Mod) -> Enrollment {
    enrollment(&st.cat(), r#mod)
}

// ---------------------------------------------------------------- hooks.log

#[derive(Serialize)]
struct HooksChunk {
    path: String,
    exists: bool,
    #[serde(flatten)]
    chunk: Option<hookslog::Chunk>,
}

/// Polled every second by the Live log with the `end` and `head` of its last read.
#[tauri::command]
async fn hooks_read(st: State<'_, AppState>, bin64: String, from: u64, head: u64) -> CmdResult<HooksChunk> {
    let path = doctor::normalize_game_path(Path::new(&bin64)).join("CDAL").join("hooks.log");
    let p2 = path.clone();
    let r = tauri::async_runtime::spawn_blocking(move || {
        if !p2.is_file() {
            return Ok(None);
        }
        std::panic::catch_unwind(|| hookslog::read_from(&p2, from, head))
            .map_err(|p| tr("Studio hit a bug reading the log ({cause})", &[("cause", panic_words(p))]))?
            .map(Some)
            .map_err(|e| tr("Couldn't read {file}: {error}", &[("file", p2.display().to_string()), ("error", e.to_string())]))
    })
    .await
    .unwrap_or_else(|e| Err(tr("Studio's worker stopped unexpectedly: {error}", &[("error", e.to_string())])));
    // Polled every second: log a failure once, not every time.
    {
        let mut last = st.last_poll_error.lock().unwrap_or_else(|p| p.into_inner());
        match &r {
            Err(e) if last.as_deref() != Some(e.as_str()) => {
                st.log("ERROR", &format!("hooks_read: {e}"));
                *last = Some(e.clone());
            }
            Ok(_) => *last = None,
            _ => {}
        }
    }
    let chunk = r?;
    if let Some(c) = &chunk {
        if c.restarted {
            st.log("INFO", "hooks.log started over (the game restarted)");
        }
        for e in c.entries.iter().filter(|e| e.kind == hookslog::Kind::Refused) {
            st.log("WARN", &format!("hooks.log: {}", e.text));
        }
    }
    Ok(HooksChunk {
        path: path.display().to_string(),
        exists: chunk.is_some(),
        chunk,
    })
}

#[tauri::command]
async fn last_run_read(st: State<'_, AppState>, bin64: String, run: Option<String>) -> CmdResult<lastrun::LastRunReport> {
    work(&st, "last_run_read", move || {
        Ok(lastrun::read(
            Path::new(&bin64),
            run.as_deref().filter(|r| !r.trim().is_empty()),
        ))
    })
    .await
}

/// The last `max` lines of a mod's own log, read from at most its last 256 KB.
#[tauri::command]
async fn tail_file(st: State<'_, AppState>, path: String, max: usize) -> CmdResult<Vec<String>> {
    work(&st, "tail_file", move || {
        use std::io::{Read, Seek, SeekFrom};
        let mut f = std::fs::File::open(&path).map_err(|e| format!("{path}: {e}"))?;
        let len = f.metadata().map_err(s)?.len();
        let start = len.saturating_sub(256 << 10);
        f.seek(SeekFrom::Start(start)).map_err(s)?;
        let mut b = Vec::new();
        f.read_to_end(&mut b).map_err(s)?;
        let text = String::from_utf8_lossy(&b);
        let mut lines: Vec<&str> = text.lines().collect();
        if start > 0 && !lines.is_empty() {
            lines.remove(0); // half a line
        }
        Ok(lines[lines.len().saturating_sub(max)..]
            .iter()
            .map(|l| l.to_string())
            .collect())
    })
    .await
}

// ---------------------------------------------------------------- porting: the work copy, the setup, agents

#[derive(Serialize)]
struct PortSetup {
    folder: String,
    files: usize,
    skipped: Vec<String>,
    steps: Vec<autoport::Step>,
    todo: Vec<autoport::Todo>,
}

/// The last scan, if it was of `folder` (the original the copy is made from).
fn scan_of(st: &AppState, folder: &str) -> Result<scan::Report, String> {
    let rep = st.last_scan.lock().unwrap_or_else(|p| p.into_inner()).clone();
    rep.filter(|r| Path::new(&r.root) == Path::new(folder) || r.root == folder)
        .ok_or_else(|| tr("Scan the mod first: open Map with the mod's source folder.", &[]))
}

/// "Let Studio do the setup": a copy next to the mod with the setup done in it, and the to-do list.
#[tauri::command]
async fn port_setup(st: State<'_, AppState>, folder: String, plan: plan::Plan) -> CmdResult<PortSetup> {
    let c = st.cat();
    let rep = scan_of(&st, &folder).or_else(|_| scan::scan(&c, Path::new(&folder), false).map_err(s))?;
    let r = work(&st, "port_setup", move || {
        let (wc, saved) = autoport::start(&c, &rep, &plan, Path::new(&folder))?;
        let (_, todo) = autoport::todos_for(&c, &wc.folder)?;
        Ok(PortSetup {
            folder: wc.folder.display().to_string(),
            files: wc.files,
            skipped: wc.skipped,
            steps: saved.steps,
            todo,
        })
    })
    .await?;
    st.log(
        "INFO",
        &format!("port setup: copy {} ({} files), {} to-do", r.folder, r.files, r.todo.len()),
    );
    if !r.skipped.is_empty() {
        st.log(
            "WARN",
            &format!("port setup skipped {} item(s): {}", r.skipped.len(), r.skipped.join(", ")),
        );
    }
    Ok(r)
}

/// The to-do list of a copy Studio set up, from a fresh scan of it.
#[tauri::command]
async fn port_todos(st: State<'_, AppState>, folder: String) -> CmdResult<Vec<autoport::Todo>> {
    let c = st.cat();
    work(&st, "port_todos", move || {
        autoport::todos_for(&c, Path::new(&folder)).map(|(_, t)| t)
    })
    .await
}

/// The AI coding agents installed on this PC.
#[tauri::command]
async fn port_agents(st: State<'_, AppState>) -> CmdResult<Vec<workcopy::Agent>> {
    work(&st, "port_agents", || Ok(workcopy::agents())).await
}

#[derive(Serialize)]
struct AgentStart {
    folder: String,
    files: usize,
    skipped: Vec<String>,
    /// The agent was started (a terminal agent) or opened on the copy (an editor).
    launched: bool,
    /// What happened, for the window to say in the author's language: "copy" (no agent asked for),
    /// "missing" (the agent isn't on this PC), "terminal" (started in its own "CDAL port" window),
    /// "editor" (opened the copy) or "failed" (`error` says why).
    how: &'static str,
    /// The agent's name, or the id asked for when it isn't installed.
    agent: String,
    error: String,
}

#[cfg(windows)]
fn launch_with_kickoff(agent: &workcopy::Agent, folder: &Path, title: &str, kickoff: &str) -> Result<(), String> {
    use std::os::windows::process::CommandExt;
    const CREATE_NO_WINDOW: u32 = 0x0800_0000;
    let exe = agent.path.display().to_string();
    let dir = folder.display().to_string();
    let mut cmd = std::process::Command::new("cmd");
    if agent.terminal {
        cmd.raw_arg(format!(
            "/c start \"{title}\" /D \"{dir}\" cmd /k \"\"{exe}\" \"{kickoff}\"\"",
        ));
    } else {
        cmd.raw_arg(format!("/c \"\"{exe}\" \"{dir}\"\""));
    }
    cmd.creation_flags(CREATE_NO_WINDOW)
        .current_dir(folder)
        .spawn()
        .map(|_| ())
        .map_err(|e| tr("Couldn't start {agent}: {error}", &[("agent", agent.name.clone()), ("error", e.to_string())]))
}

#[cfg(not(windows))]
fn launch_with_kickoff(agent: &workcopy::Agent, folder: &Path, _title: &str, _kickoff: &str) -> Result<(), String> {
    let mut cmd = std::process::Command::new(&agent.path);
    if agent.terminal {
        return Err(tr("Start {agent} in a terminal in {folder}", &[("agent", agent.name.clone()), ("folder", folder.display().to_string())]));
    }
    cmd.arg(folder)
        .spawn()
        .map(|_| ())
        .map_err(|e| tr("Couldn't start {agent}: {error}", &[("agent", agent.name.clone()), ("error", e.to_string())]))
}

fn launch(agent: &workcopy::Agent, folder: &Path) -> Result<(), String> {
    launch_with_kickoff(agent, folder, "CDAL port", workcopy::AGENT_KICKOFF)
}

/// "Port it with an AI agent": a copy next to the mod with the plan and the prompt in it, then the agent
/// started in it (or "" for no agent: the copy only, for any other AI).
#[tauri::command]
async fn port_with_agent(st: State<'_, AppState>, folder: String, plan: plan::Plan, agent: String) -> CmdResult<AgentStart> {
    let c = st.cat();
    let rep = scan_of(&st, &folder).or_else(|_| scan::scan(&c, Path::new(&folder), false).map_err(s))?;
    let r = work(&st, "port_with_agent", move || {
        let files = autoport::plan_files(&c, &rep, &plan);
        let wc = workcopy::make_with(Path::new(&folder), &files, &autoport::part_dirs(&plan))?;
        let saved = autoport::Saved {
            plan: plan.clone(),
            before: plan::findings_linked(&c, &rep, Path::new(&folder)),
            port_cpp: String::new(),
            steps: vec![],
        };
        autoport::save(&wc.folder, &saved)?;
        let found = workcopy::agents().into_iter().find(|a| a.id == agent);
        let (how, name, error) = match (agent.as_str(), found) {
            ("", _) => ("copy", String::new(), String::new()),
            (_, None) => ("missing", agent.clone(), String::new()),
            (_, Some(a)) => match launch(&a, &wc.folder) {
                Ok(()) if a.terminal => ("terminal", a.name.clone(), String::new()),
                Ok(()) => ("editor", a.name.clone(), String::new()),
                Err(e) => ("failed", a.name.clone(), e),
            },
        };
        Ok(AgentStart {
            folder: wc.folder.display().to_string(),
            files: wc.files,
            skipped: wc.skipped,
            launched: how == "terminal" || how == "editor",
            how,
            agent: name,
            error,
        })
    })
    .await?;
    st.log(
        "INFO",
        &format!(
            "port with agent: copy {} ({} files), launched {}",
            r.folder, r.files, r.launched
        ),
    );
    if !r.skipped.is_empty() {
        st.log(
            "WARN",
            &format!("workcopy skipped {} item(s): {}", r.skipped.len(), r.skipped.join(", ")),
        );
    }
    Ok(r)
}

// ---------------------------------------------------------------- build, put it in the game, request IDs

/// Builds the port (Release, x64) with Visual Studio's CMake or MSBuild.
#[tauri::command]
async fn build_mod(st: State<'_, AppState>, folder: String) -> CmdResult<build::BuildResult> {
    let f2 = folder.clone();
    let r = work(&st, "build_mod", move || build::build(Path::new(&f2)).map_err(s)).await?;
    st.log(
        "INFO",
        &format!(
            "build {folder} with {}: ok={} outputs={:?} errors={}",
            r.tool,
            r.ok,
            r.outputs,
            r.errors.len()
        ),
    );
    Ok(r)
}

/// Copies a built mod into the game's bin64; a different file of the same name goes to CDAL\backup\mods.
#[tauri::command]
async fn install_mod(st: State<'_, AppState>, output: String, bin64: String) -> CmdResult<build::Installed> {
    let r = work(&st, "install_mod", move || {
        build::install(Path::new(&output), &doctor::normalize_game_path(Path::new(&bin64))).map_err(s)
    })
    .await?;
    st.log("INFO", &format!("installed {} (backup {:?})", r.path, r.backup));
    Ok(r)
}

/// Starts the SDK's ID request tool (tools\request-ids.ps1) in its own PowerShell window. It asks its own
/// questions there and runs the game with the mod to record every address it uses.
#[tauri::command]
async fn start_request_tool(st: State<'_, AppState>, sdk: String) -> CmdResult<()> {
    let r = work(&st, "start_request_tool", move || {
        let tools = Path::new(&sdk).join("tools");
        if !tools.join("request-ids.ps1").is_file() {
            return Err(tr(
                "{folder} has no tools\\request-ids.ps1. Choose the unzipped CDAL SDK in Settings.",
                &[("folder", sdk.clone())],
            ));
        }
        start_powershell(&tools, "request-ids.ps1", "CDAL ID request")
    })
    .await;
    if r.is_ok() {
        st.log("INFO", "started the ID request tool");
    }
    r
}

#[cfg(windows)]
fn start_powershell(dir: &Path, script: &str, title: &str) -> Result<(), String> {
    use std::os::windows::process::CommandExt;
    const CREATE_NO_WINDOW: u32 = 0x0800_0000;
    std::process::Command::new("cmd")
        .raw_arg(format!(
            "/c start \"{title}\" /D \"{}\" powershell -NoExit -ExecutionPolicy Bypass -File \"{script}\"",
            dir.display()
        ))
        .creation_flags(CREATE_NO_WINDOW)
        .current_dir(dir)
        .spawn()
        .map(|_| ())
        .map_err(|e| tr("Couldn't start PowerShell: {error}", &[("error", e.to_string())]))
}

#[cfg(not(windows))]
fn start_powershell(dir: &Path, script: &str, _title: &str) -> Result<(), String> {
    Err(tr("Run {script} in PowerShell from {folder} (Windows only)", &[("script", script.to_string()), ("folder", dir.display().to_string())]))
}

// ---------------------------------------------------------------- opening things

#[tauri::command(async)]
fn open_folder(app: tauri::AppHandle, path: String) -> CmdResult<()> {
    let p = PathBuf::from(&path);
    let target = if p.is_dir() {
        p
    } else {
        p.parent().map(Path::to_path_buf).ok_or_else(|| tr("No such folder: {folder}", &[("folder", path.clone())]))?
    };
    if !target.is_dir() {
        return Err(tr("{folder} isn't a folder", &[("folder", target.display().to_string())]));
    }
    app.opener()
        .open_path(target.display().to_string(), None::<&str>)
        .map_err(|e| tr("Windows couldn't open {folder}: {error}", &[("folder", target.display().to_string()), ("error", e.to_string())]))
}

const SITES: &[&str] = &[
    "https://github.com/",
    "https://www.nexusmods.com/",
    "https://cli.github.com",
    "https://code.claude.com/",
    "https://www.python.org/",
    "https://discord.com/developers/docs",
    "https://discord.gg/Ucyp39ayUX",
    "https://cdal-dev.github.io/",
];

fn url_allowed(url: &str) -> bool {
    SITES.iter().any(|p| url.starts_with(p))
}

#[tauri::command(async)]
fn open_url(app: tauri::AppHandle, url: String) -> CmdResult<()> {
    if !url_allowed(&url) {
        return Err(tr("Studio only opens links to CDAL's own sites and the tools it names, not {url}", &[("url", url.clone())]));
    }
    app.opener().open_url(url, None::<&str>).map_err(s)
}

// ---------------------------------------------------------------- the log, for the window and for bug reports

/// The window reports its own errors here (a failed command, an exception), so the log has everything.
#[tauri::command(async)]
fn log_event(st: State<AppState>, level: String, message: String) {
    let level = match level.as_str() {
        "error" => "ERROR",
        "warn" => "WARN",
        _ => "INFO",
    };
    st.log(level, &format!("ui: {}", message.chars().take(2000).collect::<String>()));
}

#[derive(Serialize)]
struct LogInfo {
    path: String,
    lines: Vec<String>,
    errors: usize,
}

#[tauri::command(async)]
fn log_tail(st: State<AppState>, max: usize) -> LogInfo {
    let text = std::fs::read_to_string(&st.log_file).unwrap_or_default();
    let lines: Vec<String> = text.lines().map(str::to_string).collect();
    let tail = lines[lines.len().saturating_sub(max)..].to_vec();
    LogInfo {
        path: st.log_file.display().to_string(),
        errors: tail.iter().filter(|l| l.contains(" ERROR ")).count(),
        lines: tail,
    }
}

/// A report to paste into a bug report: versions, catalog, set-up checks and the log's tail, with the
/// user's home folder replaced by %USERPROFILE%.
#[tauri::command]
async fn diagnostics(st: State<'_, AppState>) -> CmdResult<String> {
    let c = st.cat();
    let settings = load_settings(&st.settings_file, &st.log_file);
    let (game, sdk) = (settings.game.clone(), settings.sdk.clone());
    let c2 = c.clone();
    let d = tauri::async_runtime::spawn_blocking(move || {
        doctor::run(&c2, game.as_deref().map(Path::new), sdk.as_deref().map(Path::new), true)
    })
    .await
    .map_err(s)?;
    let mut out = String::new();
    out += &format!(
        "CDAL Studio {} on {} {}\n",
        studio_core::STUDIO_VERSION,
        std::env::consts::OS,
        std::env::consts::ARCH
    );
    out += &format!(
        "Catalog: {} IDs, newest build {}, {}\n",
        c.ids.len(),
        c.latest().map(|b| b.build.as_str()).unwrap_or("none"),
        c.source.path.as_deref().unwrap_or("built in")
    );
    out += &match &d.game {
        Some(g) => format!(
            "Game: build {}, PE timestamp {}, SizeOfImage {}\n",
            g.build.as_deref().unwrap_or("unknown to CDAL"),
            g.pe_timestamp,
            g.size_of_image
        ),
        None => "Game: not found\n".into(),
    };
    out += "\nSet-up checks:\n";
    for ch in &d.checks {
        out += &format!("  [{:?}] {}: {}\n", ch.state, ch.title, ch.detail);
    }
    out += "\nStudio log (last 80 lines):\n";
    let text = std::fs::read_to_string(&st.log_file).unwrap_or_default();
    let lines: Vec<&str> = text.lines().collect();
    for l in &lines[lines.len().saturating_sub(80)..] {
        out += "  ";
        out += l;
        out.push('\n');
    }
    for var in ["USERPROFILE", "HOME"] {
        if let Some(h) = std::env::var_os(var)
            .map(|h| h.to_string_lossy().into_owned())
            .filter(|h| h.len() > 3)
        {
            out = out.replace(&h, &format!("%{var}%"));
        }
    }
    st.log("INFO", "diagnostics report made");
    Ok(out)
}

pub fn run() {
    let catalog = Catalog::embedded().expect("the embedded catalog is part of the build");
    tauri::Builder::default()
        .plugin(tauri_plugin_dialog::init())
        .plugin(tauri_plugin_opener::init())
        // Opens where and as big as the author left it.
        .plugin(tauri_plugin_window_state::Builder::default().build())
        .setup(move |app| {
            let dir = app
                .path()
                .app_config_dir()
                .unwrap_or_else(|_| std::env::temp_dir().join("cdal-studio"));
            let settings_file = dir.join("settings.json");
            let log_file = app.path().app_log_dir().unwrap_or_else(|_| dir.clone()).join("studio.log");
            // A catalog the author loaded before replaces the embedded one, when it still loads.
            // A crash in Studio's own code lands in the log with where it happened, before the usual report.
            let panic_log = log_file.clone();
            let default_hook = std::panic::take_hook();
            std::panic::set_hook(Box::new(move |info| {
                write_log(&panic_log, "PANIC", &info.to_string());
                default_hook(info);
            }));
            write_log(
                &log_file,
                "INFO",
                &format!(
                    "CDAL Studio {} started on {} {}",
                    studio_core::STUDIO_VERSION,
                    std::env::consts::OS,
                    std::env::consts::ARCH
                ),
            );
            let mut notices = Vec::new();
            let start = load_settings(&settings_file, &log_file);
            notices.extend(start.notice);
            let cat = match start.catalog {
                Some(p) => match Catalog::load(Path::new(&p)) {
                    Ok(c) => c,
                    Err(e) => {
                        write_log(
                            &log_file,
                            "WARN",
                            &format!("saved catalog {p} didn't load ({e}); using the built-in one"),
                        );
                        notices.push(format!(
                            "The ID catalog you loaded from {p} didn't load ({e}), so Studio uses its built-in one. Load it again in Settings > ID catalog."
                        ));
                        catalog.clone()
                    }
                },
                None => catalog.clone(),
            };
            write_log(
                &log_file,
                "INFO",
                &format!(
                    "catalog: {} IDs, newest build {}",
                    cat.ids.len(),
                    cat.latest().map(|b| b.build.as_str()).unwrap_or("none")
                ),
            );
            app.manage(AppState {
                catalog: Mutex::new(Arc::new(cat)),
                last_scan: Mutex::new(None),
                last_poll_error: Mutex::new(None),
                notices: Mutex::new(notices),
                sdk_catalog_seen: Mutex::new(None),
                settings_file,
                log_file,
                online_seen: Arc::default(),
                changing_game: Arc::default(),
            });
            Ok(())
        })
        // The updater would go on without Studio, but nobody would see how it ended.
        .on_window_event(|window, event| {
            if let tauri::WindowEvent::CloseRequested { api, .. } = event {
                if window.state::<AppState>().changing_game.load(Ordering::SeqCst) {
                    api.prevent_close();
                    let _ = window.emit("still-changing-game", ());
                }
            }
        })
        .invoke_handler(tauri::generate_handler![
            settings_get,
            settings_set,
            set_language,
            catalog_info,
            catalog_load,
            catalog_update,
            catalog_search,
            catalog_get,
            catalog_names,
            run_doctor,
            find_games,
            run_scan,
            render_plan,
            write_text,
            path_join,
            path_exists,
            path_kind,
            source_root,
            inspect_binary,
            fetch_source,
            source_stamp,
            run_check,
            scaffold_preview,
            scaffold_create,
            bsx_config_get,
            bsx_config_set,
            scripter_list_scripts,
            scripter_list_files,
            scripter_read_file,
            scripter_write_file,
            scripter_deploy_approve,
            scripter_list_examples,
            scripter_clone_example,
            scripter_export_zip,
            scripter_approve_with_caps,
            scripter_preflight,
            scripter_test_offline,
            scripter_set_enabled,
            scripter_set_approval,
            scripter_import_zip,
            scripter_open_vscode,
            scripter_install_kit,
            scripter_agent_prompt,
            scripter_with_agent,
            dev_bridge_status,
            dev_bridge_reload,
            dev_bridge_eval,
            dev_bridge_inspect,
            dev_bridge_item_search,
            dev_bridge_table_search,
            dev_bridge_tweaks_preview,
            dev_bridge_tweaks_revert,
            dev_bridge_hooks_override,
            dev_bridge_approve_script,
            dev_bridge_event_spy,
            launch_game,
            player_status,
            player_run,
            player_loader,
            asi_hook_overlaps,
            enroll_from_source,
            enroll_render,
            hooks_read,
            last_run_read,
            tail_file,
            port_setup,
            port_todos,
            port_agents,
            port_with_agent,
            build_mod,
            install_mod,
            start_request_tool,
            open_folder,
            open_url,
            log_event,
            log_tail,
            diagnostics,
        ])
        .run(tauri::generate_context!())
        .expect("CDAL Studio failed to start");
}

#[cfg(test)]
mod tests {
    use super::url_allowed;

    #[test]
    fn open_url_allowlist_permits_discord_and_github() {
        assert!(url_allowed("https://discord.gg/Ucyp39ayUX"));
        assert!(url_allowed("https://github.com/cdal-dev/CDAL"));
        assert!(url_allowed("https://github.com/some-author/my-mod"));
        assert!(url_allowed("https://cdal-dev.github.io/"));
        assert!(!url_allowed("https://cdal-dev.github.io.example.com/"));
        assert!(!url_allowed("https://discord.gg/other"));
        assert!(!url_allowed("https://example.com/"));
        assert!(!url_allowed("file:///C:/Windows/System32/calc.exe"));
    }
}
