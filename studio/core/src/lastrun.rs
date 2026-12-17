//! Reads local CDAL run diagnostics from `<bin64>/CDAL/` (`session.json`, `hooks.log`,
//! `crash-*.txt`, `hang-*.txt`, `exit-*.txt`, `.off` switches, and `CDAL/runs/<run>/`),
//! plus `BSX/bsx.log` when present. Read-only.

use std::fs::File;
use std::io::{Read, Seek, SeekFrom};
use std::path::{Path, PathBuf};

use serde::{Deserialize, Serialize};

use crate::doctor;
use crate::hookslog;
use crate::i18n::tr;

const MAX_READ_BYTES: u64 = 256 << 10;
const MAX_HOOKS_TAIL: usize = 200;
const MAX_BSX_TAIL: usize = 80;

#[derive(Debug, Clone, Serialize)]
pub struct RunSummary {
    pub id: String,
    pub current: bool,
    pub started: String,
    pub updated: String,
    pub pid: Option<u64>,
    pub build: String,
    pub build_matched: bool,
    pub cdal: String,
    pub state: String,
    pub ended: String,
    pub failed: bool,
    pub hooks: u32,
    pub refused: u32,
    pub features_off: usize,
    pub notes_count: usize,
}

#[derive(Debug, Clone, Default, Serialize, Deserialize)]
pub struct SessionModule {
    #[serde(default)]
    pub file: String,
    #[serde(default)]
    pub owners: Vec<String>,
    #[serde(default)]
    pub hooks: u32,
    #[serde(default)]
    pub refused: u32,
}

#[derive(Debug, Clone, Default, Serialize, Deserialize)]
pub struct SessionFeature {
    #[serde(default)]
    pub module: String,
    #[serde(default)]
    pub owner: String,
    #[serde(default)]
    pub feature: String,
    #[serde(default)]
    pub state: String,
    #[serde(default)]
    pub reason: String,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub error_code: Option<String>,
}

#[derive(Debug, Clone, Default, Serialize, Deserialize)]
pub struct DuplicateModule {
    #[serde(default)]
    pub file: String,
    #[serde(default)]
    pub locations: Vec<String>,
}

#[derive(Debug, Clone, Default, Serialize, Deserialize)]
pub struct RunBinary {
    #[serde(default)]
    pub file: String,
    #[serde(default)]
    pub role: String,
    #[serde(default = "default_true")]
    pub found: bool,
    #[serde(default)]
    pub size: Option<u64>,
    #[serde(default)]
    pub version: Option<String>,
    #[serde(default)]
    pub sha256: Option<String>,
    #[serde(default)]
    pub modified: Option<String>,
    #[serde(default)]
    pub changed_since_run: bool,
}

fn default_true() -> bool {
    true
}

#[derive(Debug, Clone, Serialize)]
pub struct NoteSummary {
    pub file: String,
    pub path: String,
    pub kind: String,
    pub headline: String,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub signature: Option<String>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub crash_context: Option<String>,
    pub suspects: Vec<String>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub recovered: Option<String>,
    pub text: String,
}

#[derive(Debug, Clone, Default, Serialize)]
pub struct RunDetail {
    pub id: String,
    pub folder: String,
    pub current: bool,
    pub cdal: String,
    pub c_api: Option<u32>,
    pub hooks_api: Option<u32>,
    pub build: String,
    pub build_matched: bool,
    pub pid: Option<u64>,
    pub started: String,
    pub updated: String,
    pub state: String,
    pub ended: String,
    pub failed: bool,
    pub hooks: u32,
    pub refused: u32,
    pub longest_window_stall_s: u32,
    pub longest_frame_stall_s: u32,
    pub modules: Vec<SessionModule>,
    pub foreign_hooks: Vec<String>,
    pub features: Vec<SessionFeature>,
    pub duplicates: Vec<DuplicateModule>,
    pub notes: Vec<NoteSummary>,
    pub notes_missing: Vec<String>,
    pub binaries: Vec<RunBinary>,
    pub hooks_tail: Vec<hookslog::Entry>,
    pub has_bsx_log: bool,
    pub bsx_tail: Vec<String>,
}

#[derive(Debug, Clone, Serialize)]
pub struct LastRunReport {
    pub bin64: String,
    pub cdal_dir: String,
    pub exists: bool,
    pub disabled_switches: Vec<String>,
    pub init_failures: Vec<String>,
    pub runs: Vec<RunSummary>,
    pub selected: Option<RunDetail>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub parse_warning: Option<String>,
}

#[derive(Debug, Default, Deserialize)]
struct RawSession {
    #[serde(default)]
    cdal: String,
    #[serde(default)]
    c_api: Option<u32>,
    #[serde(default)]
    hooks_api: Option<u32>,
    #[serde(default)]
    build: String,
    #[serde(default)]
    build_matched: bool,
    #[serde(default)]
    pid: Option<u64>,
    #[serde(default)]
    started: String,
    #[serde(default)]
    updated: String,
    #[serde(default)]
    state: String,
    #[serde(default)]
    hooks: u32,
    #[serde(default)]
    refused: u32,
    #[serde(default)]
    longest_window_stall_s: u32,
    #[serde(default)]
    longest_frame_stall_s: u32,
    #[serde(default)]
    modules: Vec<SessionModule>,
    #[serde(default)]
    foreign_hooks: Vec<String>,
    #[serde(default)]
    notes: Vec<String>,
    #[serde(default)]
    features: Vec<SessionFeature>,
    #[serde(default)]
    duplicates: Vec<DuplicateModule>,
}

#[derive(Debug, Default, Deserialize)]
struct RawRunMeta {
    #[serde(default)]
    started: String,
    #[serde(default)]
    pid: Option<u64>,
    #[serde(default)]
    state: String,
    #[serde(default)]
    ended: String,
    #[serde(default)]
    failed: Option<bool>,
    #[serde(default)]
    notes_missing: Vec<String>,
}

#[derive(Debug, Default, Deserialize)]
struct RawBinaries {
    #[serde(default)]
    files: Vec<RunBinary>,
}

pub fn is_plain_name(name: &str) -> bool {
    !name.is_empty()
        && name.len() <= 120
        && name != "."
        && name != ".."
        && !name.contains("..")
        && !name
            .chars()
            .any(|c| c == '/' || c == '\\' || c == ':' || (c as u32) < 0x20)
}

fn is_run_folder_name(name: &str) -> bool {
    let b = name.as_bytes();
    if b.len() < 17 || b.len() > 26 || b[8] != b'-' || b[15] != b'-' {
        return false;
    }
    b.iter()
        .enumerate()
        .all(|(i, &c)| i == 8 || i == 15 || c.is_ascii_digit())
}

fn read_tail_text(path: &Path, max_bytes: u64) -> Option<String> {
    let mut f = File::open(path).ok()?;
    let len = f.metadata().ok()?.len();
    let start = len.saturating_sub(max_bytes);
    f.seek(SeekFrom::Start(start)).ok()?;
    let mut buf = Vec::new();
    f.read_to_end(&mut buf).ok()?;
    let text = String::from_utf8_lossy(&buf);
    if start > 0 {
        if let Some(pos) = text.find('\n') {
            return Some(text[pos + 1..].to_string());
        }
    }
    Some(text.into_owned())
}

fn read_capped_text(path: &Path, max_bytes: u64) -> Option<String> {
    let f = File::open(path).ok()?;
    let mut buf = Vec::new();
    f.take(max_bytes).read_to_end(&mut buf).ok()?;
    Some(String::from_utf8_lossy(&buf).into_owned())
}

fn read_note(dir: &Path, name: &str) -> Option<NoteSummary> {
    if !is_plain_name(name) {
        return None;
    }
    let path = dir.join(name);
    let text = read_capped_text(&path, MAX_READ_BYTES)?;
    let lower = name.to_ascii_lowercase();
    let kind = if lower.starts_with("crash-") {
        "crash"
    } else if lower.starts_with("hang-") {
        "hang"
    } else if lower.starts_with("exit-") {
        "exit"
    } else {
        "other"
    }
    .to_string();

    let mut headline = String::new();
    let mut signature = None;
    let mut crash_context = None;
    let mut suspects = Vec::new();
    let mut recovered = None;

    for raw in text.lines() {
        let line = raw.trim();
        if headline.is_empty()
            && (line.starts_with("Crash: ") || line.starts_with("Hang: ") || line.starts_with("Exit: "))
        {
            headline = line.to_string();
        }
        if signature.is_none() {
            if let Some(sig) = line.strip_prefix("Signature:") {
                let s = sig.trim();
                if !s.is_empty() {
                    signature = Some(s.to_string());
                }
            }
        }
        if crash_context.is_none() {
            if let Some(ctx) = line.strip_prefix("active crash context:") {
                let c = ctx.trim();
                if !c.is_empty() {
                    crash_context = Some(c.to_string());
                }
            }
        }
        if line.contains("<<") || line.starts_with("Closed by:") {
            let entry = line.to_string();
            if !suspects.contains(&entry) {
                suspects.push(entry);
            }
        }
        if recovered.is_none() && line.starts_with("recovered after ") {
            recovered = Some(line.to_string());
        }
    }
    if headline.is_empty() {
        headline = text
            .lines()
            .map(str::trim)
            .find(|l| !l.is_empty())
            .unwrap_or(name)
            .to_string();
    }

    Some(NoteSummary {
        file: name.to_string(),
        path: path.display().to_string(),
        kind,
        headline,
        signature,
        crash_context,
        suspects,
        recovered,
        text,
    })
}

fn read_bsx_tail(path: &Path) -> (bool, Vec<String>) {
    let Some(text) = read_tail_text(path, MAX_READ_BYTES) else {
        return (false, Vec::new());
    };
    let lines: Vec<String> = text.lines().map(str::to_string).collect();
    let start = lines.len().saturating_sub(MAX_BSX_TAIL);
    (true, lines[start..].to_vec())
}

fn read_hooks_tail(path: &Path) -> Vec<hookslog::Entry> {
    let Some(text) = read_tail_text(path, MAX_READ_BYTES) else {
        return Vec::new();
    };
    let mut entries = hookslog::parse(&text);
    if entries.len() > MAX_HOOKS_TAIL {
        entries.drain(0..entries.len() - MAX_HOOKS_TAIL);
    }
    entries
}

struct LoadedRun {
    summary: RunSummary,
    detail: RunDetail,
}

fn derive_current_outcome(state: &str, note_count: usize) -> (String, bool) {
    let ended = match state {
        "exited" if note_count > 0 => "exited, with notes",
        "" => "unknown",
        other => other,
    }
    .to_string();
    let failed = state == "crashed" || state == "hung" || (state == "exited" && note_count > 0);
    (ended, failed)
}

fn derive_archived_outcome(state: &str, note_count: usize, meta: Option<&RawRunMeta>) -> (String, bool) {
    if let Some(m) = meta {
        let ended = if !m.ended.is_empty() {
            m.ended.clone()
        } else {
            match state {
                "exited" if note_count > 0 => "exited, with notes".to_string(),
                "running" => "unclean exit (still running at the next start)".to_string(),
                "crashed" | "hung" => state.to_string(),
                _ => "unknown".to_string(),
            }
        };
        let failed = m.failed.unwrap_or_else(|| state != "exited" || note_count > 0);
        (ended, failed)
    } else {
        let ended = match state {
            "exited" if note_count > 0 => "exited, with notes".to_string(),
            "running" => "unclean exit (still running at the next start)".to_string(),
            "crashed" | "hung" => state.to_string(),
            _ => "unknown".to_string(),
        };
        let failed = state != "exited" || note_count > 0;
        (ended, failed)
    }
}

fn load_current_run(bin64: &Path, cdal_dir: &Path, warning: &mut Option<String>) -> Option<LoadedRun> {
    let session_path = cdal_dir.join("session.json");
    if !session_path.is_file() {
        return None;
    }
    let raw_text = match read_capped_text(&session_path, 4 << 20) {
        Some(t) => t,
        None => {
            *warning = Some(tr(
                "Couldn't read {file}: {error}",
                &[
                    ("file", session_path.display().to_string()),
                    ("error", "unreadable".to_string()),
                ],
            ));
            return None;
        }
    };
    let s: RawSession = match serde_json::from_str(&raw_text) {
        Ok(v) => v,
        Err(e) => {
            *warning = Some(tr(
                "Couldn't read {file}: {error}",
                &[
                    ("file", session_path.display().to_string()),
                    ("error", e.to_string()),
                ],
            ));
            return None;
        }
    };
    let notes: Vec<NoteSummary> = s.notes.iter().filter_map(|n| read_note(cdal_dir, n)).collect();
    let (ended, failed) = derive_current_outcome(&s.state, notes.len());
    let features_off = s.features.iter().filter(|f| f.state != "on").count();
    let (has_bsx_log, bsx_tail) = read_bsx_tail(&bin64.join("BSX").join("bsx.log"));
    let hooks_tail = read_hooks_tail(&cdal_dir.join("hooks.log"));
    let summary = RunSummary {
        id: "current".to_string(),
        current: true,
        started: s.started.clone(),
        updated: s.updated.clone(),
        pid: s.pid,
        build: s.build.clone(),
        build_matched: s.build_matched,
        cdal: s.cdal.clone(),
        state: s.state.clone(),
        ended: ended.clone(),
        failed,
        hooks: s.hooks,
        refused: s.refused,
        features_off,
        notes_count: notes.len(),
    };
    let detail = RunDetail {
        id: "current".to_string(),
        folder: cdal_dir.display().to_string(),
        current: true,
        cdal: s.cdal,
        c_api: s.c_api,
        hooks_api: s.hooks_api,
        build: s.build,
        build_matched: s.build_matched,
        pid: s.pid,
        started: s.started,
        updated: s.updated,
        state: s.state,
        ended,
        failed,
        hooks: s.hooks,
        refused: s.refused,
        longest_window_stall_s: s.longest_window_stall_s,
        longest_frame_stall_s: s.longest_frame_stall_s,
        modules: s.modules,
        foreign_hooks: s.foreign_hooks,
        features: s.features,
        duplicates: s.duplicates,
        notes,
        notes_missing: Vec::new(),
        binaries: Vec::new(),
        hooks_tail,
        has_bsx_log,
        bsx_tail,
    };
    Some(LoadedRun { summary, detail })
}

fn load_archived_run(run_dir: &Path, folder_name: &str) -> Option<LoadedRun> {
    let session_path = run_dir.join("session.json");
    let run_meta_path = run_dir.join("run.json");
    let meta: Option<RawRunMeta> = read_capped_text(&run_meta_path, 256 << 10)
        .and_then(|t| serde_json::from_str(&t).ok());
    let session: Option<RawSession> = read_capped_text(&session_path, 4 << 20)
        .and_then(|t| serde_json::from_str(&t).ok());
    if meta.is_none() && session.is_none() {
        return None;
    }
    let s = session.unwrap_or_default();
    let state = if !s.state.is_empty() {
        s.state.clone()
    } else {
        meta.as_ref().map(|m| m.state.clone()).unwrap_or_default()
    };
    let started = if !s.started.is_empty() {
        s.started.clone()
    } else {
        meta.as_ref().map(|m| m.started.clone()).unwrap_or_default()
    };
    let pid = s.pid.or_else(|| meta.as_ref().and_then(|m| m.pid));
    let notes: Vec<NoteSummary> = s.notes.iter().filter_map(|n| read_note(run_dir, n)).collect();
    let (ended, failed) = derive_archived_outcome(&state, notes.len(), meta.as_ref());
    let notes_missing = meta.map(|m| m.notes_missing).unwrap_or_default();
    let binaries = read_capped_text(&run_dir.join("binaries.json"), 1 << 20)
        .and_then(|t| serde_json::from_str::<RawBinaries>(&t).ok())
        .map(|b| b.files)
        .unwrap_or_default();
    let features_off = s.features.iter().filter(|f| f.state != "on").count();
    let (has_bsx_log, bsx_tail) = read_bsx_tail(&run_dir.join("bsx.log"));
    let hooks_tail = read_hooks_tail(&run_dir.join("hooks.log"));
    let summary = RunSummary {
        id: folder_name.to_string(),
        current: false,
        started: started.clone(),
        updated: s.updated.clone(),
        pid,
        build: s.build.clone(),
        build_matched: s.build_matched,
        cdal: s.cdal.clone(),
        state: state.clone(),
        ended: ended.clone(),
        failed,
        hooks: s.hooks,
        refused: s.refused,
        features_off,
        notes_count: notes.len(),
    };
    let detail = RunDetail {
        id: folder_name.to_string(),
        folder: run_dir.display().to_string(),
        current: false,
        cdal: s.cdal,
        c_api: s.c_api,
        hooks_api: s.hooks_api,
        build: s.build,
        build_matched: s.build_matched,
        pid,
        started,
        updated: s.updated,
        state,
        ended,
        failed,
        hooks: s.hooks,
        refused: s.refused,
        longest_window_stall_s: s.longest_window_stall_s,
        longest_frame_stall_s: s.longest_frame_stall_s,
        modules: s.modules,
        foreign_hooks: s.foreign_hooks,
        features: s.features,
        duplicates: s.duplicates,
        notes,
        notes_missing,
        binaries,
        hooks_tail,
        has_bsx_log,
        bsx_tail,
    };
    Some(LoadedRun { summary, detail })
}

pub fn read(bin64: &Path, selected_run: Option<&str>) -> LastRunReport {
    let bin = doctor::normalize_game_path(bin64);
    let cdal_dir = bin.join("CDAL");
    let mut disabled_switches = Vec::new();
    for name in ["crash-notes.off", "hang-notes.off", "frame-signal.off"] {
        if cdal_dir.join(name).is_file() {
            disabled_switches.push(name.to_string());
        }
    }

    let mut parse_warning = None;
    let mut loaded = Vec::new();
    if let Some(cur) = load_current_run(&bin, &cdal_dir, &mut parse_warning) {
        loaded.push(cur);
    }

    let runs_dir = cdal_dir.join("runs");
    if let Ok(rd) = std::fs::read_dir(&runs_dir) {
        let mut dirs: Vec<(String, PathBuf)> = rd
            .filter_map(|e| e.ok())
            .filter(|e| e.path().is_dir())
            .filter_map(|e| {
                let name = e.file_name().to_str()?.to_string();
                let p = e.path();
                if is_run_folder_name(&name) || p.join("run.json").is_file() || p.join("session.json").is_file() {
                    Some((name, p))
                } else {
                    None
                }
            })
            .collect();
        dirs.sort_by(|a, b| b.0.cmp(&a.0));
        for (name, path) in dirs {
            if let Some(run) = load_archived_run(&path, &name) {
                loaded.push(run);
            }
        }
    }

    let mut init_failures = Vec::new();
    if !cdal_dir.join("session.json").is_file() {
        if let Some(text) = read_tail_text(&cdal_dir.join("hooks.log"), MAX_READ_BYTES) {
            for line in text.lines() {
                if line.contains("cdal_init failed") {
                    init_failures.push(line.trim().to_string());
                }
            }
        }
    }

    let chosen_idx = selected_run
        .and_then(|want| loaded.iter().position(|r| r.summary.id == want))
        .or_else(|| (!loaded.is_empty()).then_some(0));

    let runs: Vec<RunSummary> = loaded.iter().map(|r| r.summary.clone()).collect();
    let selected = chosen_idx.map(|i| loaded.swap_remove(i).detail);

    LastRunReport {
        bin64: bin.display().to_string(),
        cdal_dir: cdal_dir.display().to_string(),
        exists: !runs.is_empty(),
        disabled_switches,
        init_failures,
        runs,
        selected,
        parse_warning,
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn temp_dir(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("studio-lastrun-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(&d).unwrap();
        d
    }

    #[test]
    fn empty_dir_and_init_failure() {
        let d = temp_dir("initfail");
        let r0 = read(&d, None);
        assert!(!r0.exists);
        assert!(r0.runs.is_empty());
        assert!(r0.selected.is_none());
        assert!(r0.init_failures.is_empty());

        std::fs::create_dir_all(d.join("CDAL")).unwrap();
        std::fs::write(d.join("CDAL/crash-notes.off"), "").unwrap();
        std::fs::write(d.join("CDAL/frame-signal.off"), "").unwrap();
        std::fs::write(
            d.join("CDAL/hooks.log"),
            "2026-12-03 10:00:00  cdal_init failed (cdal.dll 0.8.1, pid 42): no database found\n",
        )
        .unwrap();

        let r1 = read(&d, None);
        assert!(!r1.exists);
        assert_eq!(r1.disabled_switches, vec!["crash-notes.off", "frame-signal.off"]);
        assert_eq!(r1.init_failures.len(), 1);
        assert!(r1.init_failures[0].contains("no database found"));
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn reads_current_and_archived_runs_with_notes_and_error_codes() {
        let d = temp_dir("full");
        let cdal = d.join("CDAL");
        let bsx = d.join("BSX");
        let arch = cdal.join("runs/20261201-120000-111");
        std::fs::create_dir_all(&cdal).unwrap();
        std::fs::create_dir_all(&bsx).unwrap();
        std::fs::create_dir_all(&arch).unwrap();

        std::fs::write(
            cdal.join("session.json"),
            r#"{
              "cdal_session": 1,
              "cdal": "0.8.1",
              "c_api": 9,
              "hooks_api": 2,
              "build": "1.0.0.3850",
              "build_matched": true,
              "pid": 222,
              "started": "2026-12-03 14:00:00",
              "updated": "2026-12-03 14:02:00",
              "state": "hung",
              "hooks": 3,
              "refused": 1,
              "longest_window_stall_s": 0,
              "longest_frame_stall_s": 65,
              "modules": [{"file": "ModA.asi", "owners": ["Mod A"], "hooks": 3, "refused": 1}],
              "foreign_hooks": ["OldMod.asi"],
              "notes": ["hang-20261203-140100-222.txt", "../secret.txt"],
              "features": [
                {"module": "ModA.asi", "owner": "Mod A", "feature": "Feat1", "state": "off", "reason": "overlap", "error_code": "hook_conflict"},
                {"module": "ModA.asi", "owner": "Mod A", "feature": "Feat2", "state": "on", "reason": ""}
              ],
              "duplicates": [{"file": "Dup.asi", "locations": ["(game folder)", "scripts"]}]
            }"#,
        )
        .unwrap();
        std::fs::write(
            cdal.join("hang-20261203-140100-222.txt"),
            "CDAL hang note\nHang: Game::Update has not run for about 60 s while the game's window still answered Windows (frame 99).\n  thread 12: inside Mod A's mid hook callback at exe+0x10  << the stuck thread\nrecovered after 65 s: Game::Update is running again, so this was a long stall, not a freeze.\n",
        )
        .unwrap();
        std::fs::write(
            cdal.join("hooks.log"),
            "2026-12-03 14:00:00  session start: cdal.dll 0.8.1 (C API 9), game build 1.0.0.3850 (database matches exactly), pid 222\n2026-12-03 14:00:01  refused patch at exe+0x10 for Mod A: overlaps the function hook at exe+0x10 (owner Other)\n",
        )
        .unwrap();
        std::fs::write(bsx.join("bsx.log"), "BSX ready\n").unwrap();

        std::fs::write(
            arch.join("session.json"),
            r#"{
              "cdal": "0.8.1",
              "build": "1.0.0.3850",
              "build_matched": true,
              "pid": 111,
              "started": "2026-12-01 12:00:00",
              "updated": "2026-12-01 12:05:00",
              "state": "crashed",
              "hooks": 1,
              "refused": 0,
              "modules": [],
              "foreign_hooks": [],
              "notes": ["crash-20261201-120500-111.txt"],
              "features": [],
              "duplicates": []
            }"#,
        )
        .unwrap();
        std::fs::write(
            arch.join("run.json"),
            r#"{"cdal_run": 1, "folder": "20261201-120000-111", "started": "2026-12-01 12:00:00", "pid": 111, "state": "crashed", "ended": "crashed", "failed": true, "notes_missing": ["missing.txt"]}"#,
        )
        .unwrap();
        std::fs::write(
            arch.join("binaries.json"),
            r#"{"cdal_binaries": 1, "files": [{"file": "cdal.dll", "role": "cdal", "size": 100, "version": "0.8.1.0", "changed_since_run": true}]}"#,
        )
        .unwrap();
        std::fs::write(
            arch.join("crash-20261201-120500-111.txt"),
            "CDAL crash note\nCrash: access violation (0xC0000005)\nSignature: build=1.0.0.3850 cdal=0.8.1/abc exc=0xC0000005 at=ModA.asi+0x10\nactive crash context: BSX:Test (load)\n  ModA (priority 0)  << on the crashed stack\n",
        )
        .unwrap();

        let rep = read(&d, None);
        assert!(rep.exists);
        assert_eq!(rep.runs.len(), 2);
        let cur = rep.selected.expect("current selected");
        assert!(cur.current);
        assert_eq!(cur.longest_frame_stall_s, 65);
        assert_eq!(cur.notes.len(), 1); // ../secret.txt rejected
        assert_eq!(cur.notes[0].kind, "hang");
        assert!(cur.notes[0].recovered.is_some());
        assert_eq!(cur.features[0].error_code.as_deref(), Some("hook_conflict"));
        assert_eq!(cur.duplicates.len(), 1);
        assert!(cur.has_bsx_log);
        assert_eq!(cur.hooks_tail.len(), 2);

        let old = read(&d, Some("20261201-120000-111")).selected.expect("archived selected");
        assert!(!old.current);
        assert_eq!(old.ended, "crashed");
        assert!(old.failed);
        assert_eq!(old.notes_missing, vec!["missing.txt"]);
        assert_eq!(old.binaries.len(), 1);
        assert!(old.binaries[0].changed_since_run);
        assert_eq!(old.notes[0].signature.as_deref(), Some("build=1.0.0.3850 cdal=0.8.1/abc exc=0xC0000005 at=ModA.asi+0x10"));
        assert_eq!(old.notes[0].crash_context.as_deref(), Some("BSX:Test (load)"));

        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn corrupt_session_json_sets_warning_and_never_panics() {
        let d = temp_dir("corrupt");
        std::fs::create_dir_all(d.join("CDAL")).unwrap();
        std::fs::write(d.join("CDAL/session.json"), "{not json").unwrap();
        let rep = read(&d, None);
        assert!(rep.parse_warning.is_some());
        assert!(!rep.exists);
        let _ = std::fs::remove_dir_all(&d);
    }
}
