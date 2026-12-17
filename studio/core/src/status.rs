//! The state of a player's CDAL in one look: what is installed, what the public Hub and GitHub say is out, and
//! the one thing to do next. Changes nothing. The texts for it belong to whoever shows it; this gives codes.

use std::path::{Path, PathBuf};

use serde::Serialize;

use crate::{bsx_config, doctor, ids_update, installer, lastrun, loader, pe, scripter};

/// Whether CDAL's data for a game build is out. One file for everyone, so the request doesn't say which build.
const DELIVERY: &str = "https://cdal-dev.github.io/status/delivery.json";

/// The Hub's results for every enrolled mod, per game build. One file for everyone too.
const HUB: &str = "https://cdal-dev.github.io/status/status.json";

/// The newest game run CDAL wrote down.
#[derive(Debug, Clone, Default, Serialize)]
pub struct Run {
    /// Crash and hang notes.
    pub notes: usize,
}

/// A mod of the player's that uses CDAL: one that did in the last game run, or that is installed and would.
#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize)]
pub struct MyMod {
    /// The name it gives CDAL; its file's name when it hasn't run yet.
    pub name: String,
    /// It used CDAL in the last run, and that run was on the game build that is installed now.
    pub ran: bool,
    /// Its features that were off then.
    pub features_off: usize,
    /// A Lua script that waits for the player's approval.
    pub needs_approval: bool,
    /// It loads through BSX, which isn't installed (any more).
    pub needs_bsx: bool,
}

/// An enrolled mod as the Hub shows it. `state`: `ok`, `partly`, `broken` or `unknown`.
#[derive(Debug, Clone, PartialEq, Eq, Serialize)]
pub struct HubMod {
    pub name: String,
    pub url: String,
    pub state: String,
}

/// The Hub's results for the player's game build.
#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize)]
pub struct Hub {
    pub mods: Vec<HubMod>,
    /// CDAL is still being updated for this build, so these are early results.
    pub updating: bool,
    /// CDAL's addresses that are ready for this build, of how many.
    pub ready: u64,
    pub total: u64,
}

#[derive(Debug, Clone, Default, Serialize)]
pub struct Local {
    pub bin64: String,
    /// The game's own version, "1.0.0.4014".
    pub game_build: Option<String>,
    pub game_running: bool,
    /// cdal.dll is there. `cdal` is its version, when it has one.
    pub cdal_installed: bool,
    pub cdal: Option<String>,
    /// CDAL's data for exactly this game build is installed.
    pub data_matches: bool,
    pub bsx: bool,
    /// BSX.asi's own version, "0.7.2", when it has one.
    pub bsx_version: Option<String>,
    /// The CDAL release the BSX files came from, when the updater installed them.
    pub bsx_release: Option<String>,
    pub bsx_lua: bool,
    /// BSX.Overlay.dll is installed and Overlay.Enabled=1 in BSX.Overlay.dll.ini.
    pub bsx_overlay: bool,
    pub auto_update: bool,
    pub last_run: Option<Run>,
    pub mods: Vec<MyMod>,
}

/// What is out, from the Hub and GitHub.
#[derive(Debug, Clone, Default, Serialize)]
pub struct Online {
    /// The data for this game build: `available`, `checking`, `publishing`, `failed`, `unlisted` or `unknown`.
    pub data: String,
    /// The newest CDAL release, "0.9.2".
    pub newest: Option<String>,
    /// None when the Hub has no results for this build or couldn't be reached.
    pub hub: Option<Hub>,
    /// What couldn't be reached, in the user's language.
    pub error: Option<String>,
}

/// The one thing to do next.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize)]
#[serde(rename_all = "kebab-case")]
pub enum Next {
    ChooseGame,
    Install,
    InstallLoader,
    /// The loader needs the player: `loader.detail` and `loader.fix` say what.
    FixLoader,
    Update,
    /// CDAL's data for this game build isn't out yet.
    WaitForData,
    Ready,
}

#[derive(Debug, Clone, Serialize)]
pub struct Status {
    pub local: Option<Local>,
    pub loader: Option<loader::Loader>,
    pub online: Option<Online>,
    pub next: Next,
}

fn short(v: String) -> String {
    v.split('.').take(3).collect::<Vec<_>>().join(".")
}

fn read_local(bin: &Path) -> Local {
    let exe = bin.join(doctor::EXE);
    let cdal = bin.join("cdal.dll");
    let plugins = bin.join("BSX").join("plugins");
    let data_matches = pe::fingerprint(&exe).is_ok_and(|fp| {
        std::fs::read_dir(bin.join("CDAL")).into_iter().flatten().flatten().any(|e| {
            e.path().extension().is_some_and(|x| x == "cdal")
                && doctor::read_cdal_header(&e.path()).is_some_and(|d| {
                    d.has_values && !d.runtime_generated && (d.pe_timestamp, d.size_of_image) == (fp.pe_timestamp, fp.size_of_image)
                })
        })
    });
    let bsx_path = bin.join("BSX.asi");
    let bsx = bsx_path.is_file();
    let overlay_on = || bsx_config::read(bin).settings.iter().any(|s| s.key == "Overlay.Enabled" && s.value == "1");
    let bsx_lua = plugins.join("BSX.Lua.dll").is_file();
    let game_build = pe::exe_version(&exe);
    let run = lastrun::read(bin, None);
    let scripts = if bsx_lua || !bsx { scripter::list_installed_scripts(bin).unwrap_or_default() } else { vec![] };
    let mods = my_mods(run.selected.as_ref(), game_build.as_deref(), &scripts, &asi_using_cdal(bin), bsx);
    Local {
        bin64: bin.display().to_string(),
        game_build,
        game_running: installer::game_running(bin),
        cdal_installed: cdal.is_file(),
        cdal: pe::file_version(&cdal).map(short).filter(|v| v != "0.0.0"),
        data_matches,
        bsx,
        bsx_version: bsx.then(|| pe::file_version(&bsx_path).map(short).filter(|v| v != "0.0.0")).flatten(),
        bsx_release: bsx_release(bin),
        bsx_lua,
        bsx_overlay: plugins.join("BSX.Overlay.dll").is_file() && overlay_on(),
        auto_update: installer::auto_update_on(),
        last_run: run.runs.first().map(|r| Run { notes: r.notes_count }),
        mods,
    }
}

/// The .asi files in bin64 that import cdal.dll.
fn asi_using_cdal(bin: &Path) -> Vec<String> {
    let files = std::fs::read_dir(bin).into_iter().flatten().flatten().map(|e| e.path());
    files
        .filter(|p| p.extension().is_some_and(|x| x.eq_ignore_ascii_case("asi")))
        .filter(|p| {
            let imports = std::fs::read(p).ok().and_then(|b| pe::imports_bytes(&b).ok());
            imports.is_some_and(|i| i.iter().any(|d| d.eq_ignore_ascii_case("cdal.dll")))
        })
        .filter_map(|p| Some(p.file_name()?.to_string_lossy().into_owned()))
        .collect()
}

/// The player's mods: what CDAL wrote down in the last run, then installed scripts and .asi files it didn't see.
fn my_mods(run: Option<&lastrun::RunDetail>, build: Option<&str>, scripts: &[scripter::InstalledScript], asi: &[String], bsx: bool) -> Vec<MyMod> {
    // CDAL and BSX use CDAL too, but aren't mods the player looks for.
    let own = |n: &str| n.is_empty() || ["cdal", "bsx"].contains(&n.split('.').next().unwrap_or("").to_lowercase().as_str());
    let mut all: Vec<MyMod> = Vec::new();
    let mut add = |name: &str| -> usize {
        all.iter().position(|m| m.name.eq_ignore_ascii_case(name)).unwrap_or_else(|| {
            all.push(MyMod { name: name.to_string(), ..Default::default() });
            all.len() - 1
        })
    };
    // BSX loads the .dll plugins and runs the Lua scripts. A script that was deleted along with BSX is gone.
    let by_bsx = |f: &str| f.to_lowercase().starts_with("bsx.") || f.to_lowercase().ends_with(".dll");
    let deleted = |f: &lastrun::SessionFeature| !bsx && f.module.eq_ignore_ascii_case("BSX.Lua.dll") && !scripts.iter().any(|s| s.name.eq_ignore_ascii_case(&f.owner));
    let (mut through_bsx, mut without): (Vec<usize>, Vec<usize>) = Default::default();
    let mut seen: Vec<(usize, usize)> = Vec::new();
    let mut files: Vec<&str> = Vec::new();
    if let Some(r) = run {
        for m in &r.modules {
            files.push(&m.file);
            for o in m.owners.iter().filter(|o| !own(o)) {
                let i = add(o);
                seen.push((i, 0));
                if by_bsx(&m.file) { &mut through_bsx } else { &mut without }.push(i);
            }
        }
        for f in &r.features {
            files.push(&f.module);
            if !own(&f.owner) && !deleted(f) {
                let i = add(&f.owner);
                seen.push((i, (f.state != "on") as usize));
                if by_bsx(&f.module) { &mut through_bsx } else { &mut without }.push(i);
            }
        }
    }
    let mut waiting: Vec<usize> = Vec::new();
    for s in scripts.iter().filter(|s| s.enabled) {
        let i = add(&s.name);
        through_bsx.push(i);
        if s.needs_approval {
            waiting.push(i);
        }
    }
    for a in asi.iter().filter(|a| !files.iter().any(|f| f.eq_ignore_ascii_case(a))) {
        let stem = a.rsplit_once('.').map_or(a.as_str(), |(s, _)| s);
        if !own(stem) {
            add(stem);
        }
    }
    // An older game build's run says nothing about this one.
    if run.is_some_and(|r| Some(r.build.as_str()) == build) {
        for (i, off) in seen {
            all[i].ran = true;
            all[i].features_off += off;
        }
    }
    for i in waiting {
        all[i].needs_approval = true;
    }
    if !bsx {
        for i in through_bsx.into_iter().filter(|i| !without.contains(i)) {
            all[i].needs_bsx = true;
        }
    }
    all.sort_by_key(|m| m.name.to_lowercase());
    all
}

fn bsx_release(bin: &Path) -> Option<String> {
    let t = std::fs::read_to_string(bin.join("CDAL").join("bsx-release.json")).ok()?;
    let v: serde_json::Value = serde_json::from_str(t.trim_start_matches('\u{feff}')).ok()?;
    Some(v["tag"].as_str()?.trim_start_matches('v').to_string())
}

fn is_hex(s: &str, len: usize) -> bool {
    s.len() == len && s.bytes().all(|b| matches!(b, b'0'..=b'9' | b'a'..=b'f'))
}

fn release_matches_delivery(releases: &[u8], build: &str, row: &serde_json::Value) -> bool {
    if !row["revision"].as_str().is_some_and(|s| is_hex(s, 40)) {
        return false;
    }
    let Some(zip_sha) = row["zip_sha256"].as_str().filter(|s| is_hex(s, 64)) else {
        return false;
    };
    let Some(cat_sha) = row["catalog_sha256"].as_str().filter(|s| is_hex(s, 64)) else {
        return false;
    };
    let Ok(all) = serde_json::from_slice::<Vec<serde_json::Value>>(releases) else {
        return false;
    };
    let tag = format!("data-{build}");
    let Some(rel) = all
        .iter()
        .find(|r| r["draft"] != true && r["prerelease"] != true && r["tag_name"].as_str() == Some(tag.as_str()))
    else {
        return false;
    };
    let Some(assets) = rel["assets"].as_array() else {
        return false;
    };
    let asset_ok = |name: &str, sha: &str| {
        let want = format!("sha256:{sha}");
        let mut hits = assets.iter().filter(|a| a["name"].as_str() == Some(name));
        matches!((hits.next(), hits.next()), (Some(a), None) if a["digest"].as_str() == Some(want.as_str()))
    };
    asset_ok(&format!("CDAL-data-{build}.zip"), zip_sha) && asset_ok("ids.json.gz", cat_sha)
}

/// The Hub's word on the data for `build`, read as `tools/update-data.ps1` reads it:
/// an `available` row counts only when its hashes match the `data-<build>` release assets.
fn delivery(json: &[u8], build: Option<&str>, releases: Option<&[u8]>) -> String {
    let Ok(rows) = serde_json::from_slice::<Vec<serde_json::Value>>(json) else {
        return "unknown".into();
    };
    let Some(build) = build else { return "unknown".into() };
    let matching: Vec<&serde_json::Value> = rows.iter().filter(|r| r["build"] == build).collect();
    match matching[..] {
        [] => "unlisted",
        [row] => match row["state"].as_str().unwrap_or("") {
            s @ ("checking" | "publishing" | "failed") => s,
            "available" if releases.is_some_and(|r| release_matches_delivery(r, build, row)) => "available",
            _ => "unknown",
        },
        _ => "unknown",
    }
    .into()
}

/// The Hub's results for `build`. While patch day runs for it, they are the early ones from `latest_game.progress`.
fn hub(json: &[u8], build: &str) -> Option<Hub> {
    let v: serde_json::Value = serde_json::from_slice(json).ok()?;
    let latest = &v["latest_game"];
    let early = (latest["version"] == build).then(|| &latest["progress"]).filter(|p| p["mods"].is_object());
    let mods: Vec<HubMod> = v["mods"]
        .as_array()?
        .iter()
        .filter(|m| m["group"] == "enrolled")
        .filter_map(|m| {
            let state = match early {
                Some(p) => &p["mods"][m["key"].as_str()?],
                None => &m["builds"].get(build)?["status"],
            };
            Some(HubMod {
                name: m["name"].as_str()?.to_string(),
                url: m["nexus"].as_str().unwrap_or("").to_string(),
                state: state.as_str().filter(|s| ["ok", "partly", "broken"].contains(s)).unwrap_or("unknown").to_string(),
            })
        })
        .collect();
    if mods.is_empty() {
        return None;
    }
    let (ready, total) = match early {
        Some(p) => (&p["resolved"], &p["total"]),
        None if v["patch"]["build"] == build => (&v["patch"]["ids"]["found"], &v["patch"]["ids"]["total"]),
        None => (&serde_json::Value::Null, &serde_json::Value::Null),
    };
    let updating = early.is_some() || (latest["version"] == build && latest["repairs_in_progress"] == true);
    Some(Hub { mods, updating, ready: ready.as_u64().unwrap_or(0), total: total.as_u64().unwrap_or(0) })
}

/// The newest CDAL release in GitHub's list: `vX.Y.Z`, not a draft or a data release.
fn newest(releases: &[u8]) -> Option<String> {
    let all: Vec<serde_json::Value> = serde_json::from_slice(releases).ok()?;
    all.iter()
        .filter(|r| r["draft"] != true && r["prerelease"] != true)
        .filter_map(|r| r["tag_name"].as_str()?.strip_prefix('v'))
        .filter_map(|v| {
            let parts = v.split('.').map(|p| p.parse::<u32>().ok()).collect::<Option<Vec<_>>>()?;
            (parts.len() == 3).then(|| (parts, v.to_string()))
        })
        .max()
        .map(|(_, v)| v)
}

/// Asks the Hub and GitHub. Both answer without a sign-in.
pub fn read_online(build: Option<&str>) -> Online {
    let url = format!("https://api.github.com/repos/{}/releases?per_page=100", ids_update::REPO);
    let delivered = ids_update::fetch_bytes(DELIVERY, "application/json");
    let results = build.and_then(|b| hub(&ids_update::fetch_bytes(HUB, "application/json").ok()?, b));
    let releases = ids_update::fetch_bytes(&url, "application/vnd.github+json");
    Online {
        data: delivered
            .as_deref()
            .map_or_else(|_| "unknown".into(), |j| delivery(j, build, releases.as_deref().ok())),
        newest: releases.as_deref().ok().and_then(newest),
        hub: results,
        error: delivered.err().or(releases.err()),
    }
}

fn next(l: &Local, loader: &loader::Loader, online: Option<&Online>) -> Next {
    let older = |a: &str, b: &str| crate::version_cmp(a, b) == Some(std::cmp::Ordering::Less);
    let behind = match (&l.cdal, online.and_then(|o| o.newest.as_deref())) {
        (Some(have), Some(new)) => older(have, new),
        _ => false,
    };
    // BSX has its own version numbers, so it is compared by the CDAL release it came from.
    let bsx_behind = l.bsx && matches!((&l.bsx_release, &l.cdal), (Some(b), Some(c)) if older(b, c));
    if !l.cdal_installed {
        Next::Install
    } else if loader.can_install {
        Next::InstallLoader
    } else if !loader.ready() || loader.duplicate {
        Next::FixLoader
    } else if behind || bsx_behind {
        Next::Update
    } else if l.data_matches {
        Next::Ready
    } else {
        // Offline, trying the update is what finds out.
        match online.map(|o| o.data.as_str()) {
            None | Some("available" | "unknown") => Next::Update,
            Some(_) => Next::WaitForData,
        }
    }
}

/// `game` overrides the Steam search. Without `online`, nothing is asked of the network.
pub fn read(game: Option<&Path>, online: bool) -> Status {
    read_with(game, |build| online.then(|| read_online(build)))
}

/// Like `read`, with the online part from `ask`, which gets the game's build. For a caller that remembers an
/// earlier answer, as GitHub limits how often anyone may ask.
pub fn read_with(game: Option<&Path>, ask: impl FnOnce(Option<&str>) -> Option<Online>) -> Status {
    let bin: Option<PathBuf> = game
        .map(doctor::normalize_game_path)
        .or_else(|| doctor::find_games().into_iter().next())
        .filter(|b| b.join(doctor::EXE).is_file());
    let Some(bin) = bin else {
        return Status { local: None, loader: None, online: ask(None), next: Next::ChooseGame };
    };
    let local = read_local(&bin);
    let loader = loader::inspect(&bin);
    let online = ask(local.game_build.as_deref());
    let next = next(&local, &loader, online.as_ref());
    Status { local: Some(local), loader: Some(loader), online, next }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn reads_the_hub_and_the_releases() {
        let rev = "a".repeat(40);
        let zip_sha = "b".repeat(64);
        let cat_sha = "c".repeat(64);
        let other_sha = "d".repeat(64);
        let j = format!(
            r#"[
            {{"build":"1.0.0.5","state":"checking"}},
            {{"build":"1.0.0.4","state":"available","revision":"{rev}","zip_sha256":"{zip_sha}","catalog_sha256":"{cat_sha}"}},
            {{"build":"1.0.0.6","state":"available","revision":"{rev}","zip_sha256":"{other_sha}","catalog_sha256":"{cat_sha}"}},
            {{"build":"1.0.0.3","state":"new word"}},
            {{"build":"1.0.0.2","state":"available"}},
            {{"build":"1.0.0.2","state":"failed"}}
        ]"#
        );
        let rels = format!(
            r#"[
            {{"tag_name":"data-1.0.0.4","draft":false,"prerelease":false,"assets":[
                {{"name":"CDAL-data-1.0.0.4.zip","digest":"sha256:{zip_sha}"}},
                {{"name":"ids.json.gz","digest":"sha256:{cat_sha}"}}
            ]}},
            {{"tag_name":"data-1.0.0.6","draft":false,"prerelease":false,"assets":[
                {{"name":"CDAL-data-1.0.0.6.zip","digest":"sha256:{zip_sha}"}},
                {{"name":"ids.json.gz","digest":"sha256:{cat_sha}"}}
            ]}},
            {{"tag_name":"data-1.0.0.9"}},
            {{"tag_name":"v0.9.2"}},
            {{"tag_name":"v0.10.0"}},
            {{"tag_name":"v0.11.0","draft":true}},
            {{"tag_name":"v0.12.0","prerelease":true}},
            {{"tag_name":"v1.0"}},
            {{"tag_name":"v2.0.0-rc1"}}
        ]"#
        );
        for (build, want) in [
            ("1.0.0.5", "checking"),
            ("1.0.0.4", "available"),
            ("1.0.0.6", "unknown"),
            ("1.0.0.3", "unknown"),
            ("1.0.0.2", "unknown"),
            ("1.0.0.1", "unlisted"),
        ] {
            assert_eq!(delivery(j.as_bytes(), Some(build), Some(rels.as_bytes())), want, "{build}");
        }
        assert_eq!(delivery(j.as_bytes(), Some("1.0.0.4"), None), "unknown");
        assert_eq!(delivery(j.as_bytes(), Some("1.0.0.5"), None), "checking");
        assert_eq!(delivery(b"<html>", Some("1.0.0.4"), Some(rels.as_bytes())), "unknown");
        assert_eq!(delivery(j.as_bytes(), None, Some(rels.as_bytes())), "unknown");
        assert_eq!(newest(rels.as_bytes()).as_deref(), Some("0.10.0"));
        assert_eq!(newest(b"{}"), None);
    }

    #[test]
    fn lists_the_players_own_mods() {
        let run: lastrun::SessionModule = serde_json::from_str(r#"{"file":"Jump.asi","owners":["Super Jump"]}"#).unwrap();
        let feature = |o: &str, s: &str| lastrun::SessionFeature { module: "BSX.Lua.dll".into(), owner: o.into(), state: s.into(), ..Default::default() };
        let detail = lastrun::RunDetail {
            build: "1.0.0.4".into(),
            modules: vec![run],
            features: vec![feature("BSX.Lua", "off"), feature("Frame", "on"), feature("Frame", "off"), feature("super jump", "on")],
            ..Default::default()
        };
        let asi = ["jump.asi".to_string(), "New Mod.asi".into(), "BSX.asi".into()];
        let got = |build: &str| my_mods(Some(&detail), Some(build), &[], &asi, true).into_iter().map(|m| (m.name, m.ran, m.features_off)).collect::<Vec<_>>();
        let row = |n: &str, ran, off| (n.to_string(), ran, off);
        assert_eq!(got("1.0.0.4"), [row("Frame", true, 1), row("New Mod", false, 0), row("Super Jump", true, 0)]);
        assert_eq!(got("1.0.0.5"), [row("Frame", false, 0), row("New Mod", false, 0), row("Super Jump", false, 0)]);
        assert_eq!(my_mods(None, None, &[], &[], true), []);
        // Without BSX its plugins don't load, and a Lua script that was deleted with it is gone. An .asi still runs.
        let plugin = lastrun::SessionFeature { module: "BSX.asi".into(), owner: "Glow".into(), state: "on".into(), ..Default::default() };
        let detail = lastrun::RunDetail { features: [detail.features.clone(), vec![plugin]].concat(), ..detail.clone() };
        let gone = my_mods(Some(&detail), Some("1.0.0.4"), &[], &asi, false);
        assert_eq!(gone.iter().map(|m| (m.name.as_str(), m.needs_bsx)).collect::<Vec<_>>(), [("Glow", true), ("New Mod", false), ("Super Jump", false)]);
    }

    #[test]
    fn reads_the_hubs_mods_early_and_final() {
        let j = br#"{
            "latest_game": {"version":"1.0.0.5","progress":{"resolved":90,"total":100,"mods":{"a":"ok","b":"broken"}}},
            "patch": {"build":"1.0.0.4","ids":{"found":99,"total":100}},
            "mods": [
                {"key":"a","name":"A","group":"enrolled","nexus":"https://www.nexusmods.com/x","builds":{"1.0.0.4":{"status":"ok"}}},
                {"key":"b","name":"B","group":"enrolled","nexus":null,"builds":{"1.0.0.4":{"status":"partly"},"1.0.0.3":{"status":"new word"}}},
                {"key":"c","name":"C","group":"scanned","builds":{"1.0.0.4":{"status":"ok"}}}
            ]}"#;
        let states = |h: &Hub| h.mods.iter().map(|m| format!("{} {}", m.name, m.state)).collect::<Vec<_>>();
        let early = hub(j, "1.0.0.5").unwrap();
        assert_eq!(states(&early), ["A ok", "B broken"]);
        assert_eq!((early.updating, early.ready, early.total), (true, 90, 100));
        let done = hub(j, "1.0.0.4").unwrap();
        assert_eq!(states(&done), ["A ok", "B partly"]);
        assert_eq!((done.updating, done.ready, done.total), (false, 99, 100));
        assert_eq!(states(&hub(j, "1.0.0.3").unwrap()), ["B unknown"]);
        assert_eq!(hub(j, "1.0.0.2"), None);
        assert_eq!(hub(b"<html>", "1.0.0.4"), None);
    }

    #[test]
    fn names_the_one_thing_to_do_next() {
        let bin = std::env::temp_dir().join(format!("studio-status-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&bin);
        std::fs::create_dir_all(&bin).unwrap();
        assert_eq!(read(Some(&bin), false).next, Next::ChooseGame);

        let none = loader::inspect(&bin);
        std::fs::write(bin.join("winmm.dll"), loader::tests::dll("Ultimate-ASI-Loader", true)).unwrap();
        let ok = loader::inspect(&bin);
        std::fs::write(bin.join("winmm.ini"), "[GlobalSets]\nLoadPlugins=0\n").unwrap();
        let off = loader::inspect(&bin);
        std::fs::remove_dir_all(&bin).ok();

        let online = |data: &str, newest: &str| Online { data: data.into(), newest: Some(newest.into()), hub: None, error: None };
        let mut l = Local::default();
        assert_eq!(next(&l, &none, None), Next::Install);
        l.cdal_installed = true;
        l.cdal = Some("0.9.2".into());
        assert_eq!(next(&l, &none, None), Next::InstallLoader);
        assert_eq!(next(&l, &off, None), Next::FixLoader);
        // No data for this build: worth a try offline, and no use while the Hub says it isn't out.
        assert_eq!(next(&l, &ok, None), Next::Update);
        assert_eq!(next(&l, &ok, Some(&online("available", "0.9.2"))), Next::Update);
        assert_eq!(next(&l, &ok, Some(&online("checking", "0.9.2"))), Next::WaitForData);
        assert_eq!(next(&l, &ok, Some(&online("checking", "0.9.3"))), Next::Update);
        l.data_matches = true;
        assert_eq!(next(&l, &ok, Some(&online("available", "0.9.2"))), Next::Ready);
        assert_eq!(next(&l, &ok, Some(&online("available", "0.10.0"))), Next::Update);
        l.bsx = true;
        l.bsx_release = Some("0.9.1".into());
        assert_eq!(next(&l, &ok, None), Next::Update);
        l.bsx_release = None; // unzipped by hand: nothing to compare
        assert_eq!(next(&l, &ok, None), Next::Ready);
    }
}
