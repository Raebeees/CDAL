//! `cdal-studio`: CDAL Studio without a window. Every command takes `--json` for AI agents and CI.

use std::path::{Path, PathBuf};
use std::process::ExitCode;

use studio_core::catalog::{Catalog, Filter};
use studio_core::doctor::State;
use studio_core::{autoport, bsx_config, build, check, doctor, enroll, features, hookslog, installer, lastrun, loader, mcp, plan, scaffold, scan, status};

const HELP: &str = "cdal-studio: onboarding and checks for CDAL mod authors

Usage: cdal-studio <command> [options]

Commands:
  doctor                 Find the game and check CDAL, its data, the ASI loader and BSX
      --game <bin64>       the game folder, if Steam doesn't know it
      --sdk <folder>       the unzipped CDAL SDK
  status                 What a player has installed, what is out, and the one thing to do next
      --game <bin64>       the game folder, if Steam doesn't know it
      --offline            ask neither the CDAL Hub nor GitHub
  install                Install or update CDAL and its data, and BSX when it is installed (as Update CDAL.cmd does)
      --bsx                install BSX too
      --loader             also install Ultimate ASI Loader as winmm.dll, when the game has no ASI loader
      --repair             download the data again and put back missing or changed files
      --game <bin64>       the game folder, if Steam doesn't know it
  uninstall              Remove CDAL and BSX; the ASI loader, other mods, and your scripts and settings stay
      --yes                required: go ahead
      --bsx-only           remove only BSX and keep CDAL
      --delete-user-files  also delete BSX scripts and settings
      --game <bin64>       the game folder, if Steam doesn't know it
  ids [words...]         Search the CDAL IDs (an ID number shows that ID in full)
      --kind <k>           function, code, data, vtable or offset
      --area <a>           an area such as items or stats
      --limit <n>          how many to list (default 20)
  scan <mod source>      The port scan: patterns, hardcoded addresses, hook calls, start-up
      --all                include bundled libraries (minhook/, imgui/...)
      -o <file.md>         write the report (default: print it)
  plan <mod source>      The port plan: features, C++ for each, and a prompt for your AI agent
      --name <mod name>    required
      --author <name>
      --sdk <folder>       the CDAL SDK, named in the AI prompt
      --part <file>=<folder>  where the source of another program the mod carries or loads is (repeatable;
                         <file>= with no folder: there is none, and that part stays off)
      -o <folder>          write cdal-port-plan.md, cdal-port-features.cpp, cdal-agent-prompt.txt,
                           cdal-port-scan.md and cdal-port-ids.md (and a part's scan) there
  setup <mod source>     Port without an AI agent: Studio copies the mod to <folder>-cdal next to it and does
                         the mechanical part there (CDAL start-up, DllMain, build), then lists what's left
      --name <mod name>    required
      --sdk <folder>       required: the unzipped CDAL SDK
      --author <name>
      --part <file>=<folder>  as for plan: the part's source is copied into parts/ in the copy
  todo <copy>            What's left to port in a copy setup made, ticked off from a fresh scan
  build <mod source>     Build the port (Release, x64) with Visual Studio's CMake or MSBuild, and list what it built
      --install            then copy the built .asi into the game's bin64 (the old file goes to CDAL\\backup\\mods)
      --game <bin64>       the game folder, if Steam doesn't know it
  check <mod source>     AGENTS.md's \"Done means\" checklist, checked against the source, then the verdict
                         (Fully ported, Partly ported or Not ported yet) and what's left; exit 1 on a failure
  new <cpp|bsx|lua>      Make a new project that already follows the rules
      --name <mod name>    required
      --author <name>
      --dir <parent>       where to make it (default: the current folder)
      --sdk <folder>       the CDAL SDK, written into the build files
      --template <name>    for bsx: basic (default) or hud; for lua: basic (default), panel, gameplay, tweak_pack or visual_flow
  bsx-config             Read or update BSX, BSX Lua, and BSX Overlay INI switches cleanly
      --game <bin64>       the game folder, if Steam doesn't know it
      --set <key=value>    set a switch (repeatable), e.g. Lua.DevMode=1 BSX.Delay=5
  mcp                    Start the stdio Model Context Protocol (MCP) server for AI assistants
      --game <bin64>       default game folder for preflight and live logs
      --sdk <folder>       CDAL SDK folder (for bsx.lua types and offline runner)
      --allow-deploy       allow AI assistants to call deploy_and_approve
  enroll <mod source>    Write db/mods/<key>.json for the mod status board
      --name <mod name>    required unless the source is a Lua script with script.json
      --author <name>  --nexus <url>  --discord <user id>  --core <feature name> (repeatable)
      -o <file>            write it (default: print it)
      --code               print the one-line enrollment code for the Discord Enroll my mod form instead
      --pinned-addresses   mark a hybrid mod that also keeps private build-pinned addresses outside CDAL and site packs
      --bsx-plugin         mark this mod as a native BSX plugin gated by bsx_checked on new builds
      --public-ids         opt in to show this mod's name next to its declared IDs on the public ID Explorer
  inspect <file.asi>     A built mod without its source: the patterns it keeps as text and their CDAL IDs,
                         whether it already uses CDAL, its hook library, and where its source may be
  fetch <github link>    Download a mod's source from GitHub and print the folder it is in
      --dir <parent>       where to put it (default: the current folder)
  hooks                  Read CDAL/hooks.log
      --game <bin64>       the game folder, if Steam doesn't know it
      --owner <mod name>   only this mod's lines
  last-run               Read local CDAL run diagnostics (session.json, notes, kept runs, logs)
      --game <bin64>       the game folder, if Steam doesn't know it
      --run <id>           choose a run ('current' or a folder in CDAL/runs/)

Options for every command:
  --json                 print JSON instead of text
  --catalog <path>       use this docs/reference/ids.json (or a CDAL repository/SDK folder) instead of the built-in one
";

struct Args {
    cmd: String,
    pos: Vec<String>,
    flags: Vec<(String, String)>,
    json: bool,
    all: bool,
    install: bool,
    allow_deploy: bool,
}

impl Args {
    fn parse() -> Result<Args, String> {
        let mut it = std::env::args().skip(1);
        let mut cmd = it.next().unwrap_or_else(|| "help".into());
        if matches!(cmd.as_str(), "-h" | "--help" | "/?") {
            cmd = "help".into();
        }
        let mut a = Args {
            cmd,
            pos: vec![],
            flags: vec![],
            json: false,
            all: false,
            install: false,
            allow_deploy: false,
        };
        let takes_value = [
            "--game",
            "--sdk",
            "--kind",
            "--area",
            "--limit",
            "-o",
            "--name",
            "--author",
            "--dir",
            "--nexus",
            "--discord",
            "--core",
            "--owner",
            "--catalog",
            "--part",
            "--template",
            "--source",
            "--set",
            "--run",
        ];
        while let Some(x) = it.next() {
            match x.as_str() {
                "--json" => a.json = true,
                "--all" => a.all = true,
                "--install" => a.install = true,
                "--allow-deploy" => a.allow_deploy = true,
                "--code" => a.flags.push(("--code".into(), String::new())),
                f @ ("--pinned-addresses" | "--bsx-plugin" | "--public-ids" | "--offline" | "--bsx" | "--bsx-only" | "--loader" | "--repair" | "--yes" | "--delete-user-files") => {
                    a.flags.push((f.into(), String::new()))
                }
                "-h" | "--help" => a.cmd = "help".into(),
                f if takes_value.contains(&f) => {
                    let v = it.next().ok_or_else(|| format!("{f} needs a value"))?;
                    a.flags.push((f.to_string(), v));
                }
                f if f.starts_with('-') => return Err(format!("unknown option {f} (cdal-studio help lists them)")),
                _ => a.pos.push(x),
            }
        }
        Ok(a)
    }
    fn get(&self, f: &str) -> Option<&str> {
        self.flags.iter().rev().find(|(k, _)| k == f).map(|(_, v)| v.as_str())
    }
    fn all_of(&self, f: &str) -> Vec<String> {
        self.flags.iter().filter(|(k, _)| k == f).map(|(_, v)| v.clone()).collect()
    }
    /// `--part <file>=<folder>` options as plan parts.
    fn parts(&self) -> Vec<plan::Part> {
        self.all_of("--part")
            .into_iter()
            .map(|v| match v.split_once('=') {
                Some((n, f)) => plan::Part { name: n.trim().into(), source: f.trim().into() },
                None => plan::Part { name: v.trim().into(), source: String::new() },
            })
            .collect()
    }
    fn path(&self, i: usize, what: &str) -> Result<PathBuf, String> {
        self.pos.get(i).map(PathBuf::from).ok_or_else(|| format!("give the {what}"))
    }
}

fn mark(s: State) -> &'static str {
    match s {
        State::Ok => "ok  ",
        State::Warn => "WARN",
        State::Fail => "FAIL",
        State::Info => "info",
    }
}

fn print_json<T: serde::Serialize>(v: &T) {
    println!("{}", serde_json::to_string_pretty(v).unwrap());
}

/// The one game to change. With several copies, the player has to say which.
fn game_to_change(a: &Args) -> Result<PathBuf, String> {
    if let Some(g) = a.get("--game") {
        return Ok(doctor::normalize_game_path(Path::new(g)));
    }
    let found = doctor::find_games();
    match &found[..] {
        [one] => Ok(one.clone()),
        [] => Err("didn't find the game; pass --game <bin64>".into()),
        _ => {
            let list: Vec<String> = found.iter().map(|f| f.display().to_string()).collect();
            Err(format!("Steam has the game in more than one folder; pass --game with one of: {}", list.join("; ")))
        }
    }
}

/// Runs the updater and prints its steps to stderr and how it ended to stdout.
fn run_updater(a: &Args, bin: &Path, action: installer::Action) -> Result<ExitCode, String> {
    let o = installer::run(bin, action, |s| eprintln!("{} {}", s.step, s.detail))?;
    if a.json {
        print_json(&o);
    } else {
        let why = if o.reason.is_empty() { String::new() } else { format!(" ({})", o.reason) };
        println!("{}{why}", o.status);
        if !o.changed.is_empty() {
            println!("changed: {}", o.changed.join(", "));
        }
        if !o.message.is_empty() {
            println!("{}", o.message);
        }
        for k in &o.kept {
            println!("kept: {k}");
        }
    }
    Ok(ExitCode::from(o.code.clamp(0, 255) as u8))
}

fn print_status(s: &status::Status) {
    let yes = |b: bool| if b { "yes" } else { "no" };
    if let Some(l) = &s.local {
        println!("Game       {} ({})", l.game_build.as_deref().unwrap_or("unknown build"), l.bin64);
        println!("Running    {}", yes(l.game_running));
        println!("CDAL       {}", if l.cdal_installed { l.cdal.as_deref().unwrap_or("installed") } else { "not installed" });
        println!("Data       {}", if l.data_matches { "for this game build" } else { "none for this game build" });
        let on = |b: bool, n: &str| if b { format!(" + {n}") } else { String::new() };
        let bsx = format!("{}{}{}", l.bsx_version.as_deref().unwrap_or("installed"), on(l.bsx_lua, "Lua"), on(l.bsx_overlay, "Overlay"));
        println!("BSX        {}", if l.bsx { bsx.as_str() } else { "not installed" });
        println!("Auto data  {}", if l.auto_update { "on" } else { "off" });
    }
    if let Some(l) = &s.loader {
        println!("ASI loader {}{}{}", l.detail, if l.fix.is_empty() { "" } else { " " }, l.fix);
    }
    if let Some(o) = &s.online {
        println!("Online     newest CDAL {}; data for this game build: {}", o.newest.as_deref().unwrap_or("unknown"), o.data);
        if let Some(e) = &o.error {
            println!("           {e}");
        }
    }
    println!("Next       {}", serde_json::to_value(s.next).ok().and_then(|v| v.as_str().map(str::to_string)).unwrap_or_default());
}

fn write(path: &Path, text: &str) -> Result<(), String> {
    std::fs::write(path, text).map_err(|e| format!("{}: {e}", path.display()))?;
    eprintln!("wrote {}", path.display());
    Ok(())
}

fn run(a: &Args) -> Result<ExitCode, String> {
    if a.cmd == "help" {
        print!("{HELP}");
        return Ok(ExitCode::SUCCESS);
    }
    if a.cmd == "version" || a.cmd == "--version" {
        println!("cdal-studio {}", studio_core::STUDIO_VERSION);
        return Ok(ExitCode::SUCCESS);
    }
    let cat = match a.get("--catalog") {
        Some(p) => Catalog::load(Path::new(p)),
        None => Catalog::embedded(),
    }
    .map_err(|e| e.to_string())?;

    match a.cmd.as_str() {
        "doctor" => {
            let r = doctor::run(&cat, a.get("--game").map(Path::new), a.get("--sdk").map(Path::new), true);
            if a.json {
                print_json(&r);
            } else {
                for c in &r.checks {
                    println!("{} {}: {}", mark(c.state), c.title, c.detail);
                    if !c.fix.is_empty() && c.state != State::Ok {
                        println!("       -> {}", c.fix);
                    }
                }
            }
            let bad = r.checks.iter().any(|c| c.state == State::Fail);
            Ok(if bad { ExitCode::from(1) } else { ExitCode::SUCCESS })
        }
        "status" => {
            let s = status::read(a.get("--game").map(Path::new), a.get("--offline").is_none());
            if a.json {
                print_json(&s);
            } else {
                print_status(&s);
            }
            Ok(if s.next == status::Next::ChooseGame { ExitCode::from(1) } else { ExitCode::SUCCESS })
        }
        "install" => {
            let bin = game_to_change(a)?;
            let bsx = a.get("--bsx").is_some();
            if a.get("--loader").is_some() {
                eprintln!("{}", loader::install(&bin)?.detail);
            }
            let repair = a.get("--repair").is_some();
            run_updater(a, &bin, if repair { installer::Action::Repair { bsx } } else { installer::Action::Install { bsx } })
        }
        "uninstall" => {
            let bin = game_to_change(a)?;
            let delete_user_files = a.get("--delete-user-files").is_some();
            let bsx_only = a.get("--bsx-only").is_some();
            if a.get("--yes").is_none() {
                let what = if bsx_only { "BSX" } else { "CDAL and BSX" };
                let also = if delete_user_files { ", and your BSX scripts and settings" } else { "" };
                return Err(format!("this removes {what} from {}{also}. Add --yes to go ahead", bin.display()));
            }
            run_updater(a, &bin, installer::Action::Uninstall { bsx_only, delete_user_files })
        }
        "ids" => {
            let q = a.pos.join(" ");
            if let Ok(n) = q.trim().parse::<u32>() {
                let s = cat.get(n).ok_or_else(|| format!("no ID {n}"))?;
                if a.json {
                    print_json(s);
                } else {
                    println!(
                        "{} {} ({}, area {}){}",
                        s.id,
                        s.cpp,
                        s.kind,
                        s.area,
                        if s.retired { " RETIRED" } else { "" }
                    );
                    println!("C: {}\n\n{}\n", s.c, s.description);
                    for b in &cat.builds {
                        match s.value_on(&b.build) {
                            Some(v) => println!("  {:<12} 0x{:X} ({})", b.build, v.value, v.status),
                            None => println!("  {:<12} none", b.build),
                        }
                    }
                }
                return Ok(ExitCode::SUCCESS);
            }
            let f = Filter {
                kind: a.get("--kind").map(str::to_string),
                area: a.get("--area").map(str::to_string),
                has_value_on: None,
                include_retired: false,
            };
            let limit = a.get("--limit").and_then(|l| l.parse().ok()).unwrap_or(20);
            let hits = cat.search(&q, &f, limit);
            let latest = cat.latest().map(|b| b.build.clone()).unwrap_or_default();
            if a.json {
                let v: Vec<_> = hits.iter().map(|h| &cat.ids[h.index]).collect();
                print_json(&v);
            } else {
                for h in hits {
                    let s = &cat.ids[h.index];
                    let st = s.value_on(&latest).map(|v| v.status.as_str()).unwrap_or("none");
                    println!("{:>5}  {:<55} {:<9} {}", s.id, s.short_cpp(), s.kind, st);
                }
            }
            Ok(ExitCode::SUCCESS)
        }
        "fetch" => {
            let url = a.pos.first().ok_or("give the mod's GitHub link")?;
            let parent = a.get("--dir").map(PathBuf::from).unwrap_or_else(|| PathBuf::from("."));
            let dir = studio_core::fetch::download_github(url, &parent).map_err(|e| e.to_string())?;
            if a.json {
                print_json(&serde_json::json!({ "folder": dir.display().to_string() }));
            } else {
                println!("{}", dir.display());
            }
            Ok(ExitCode::SUCCESS)
        }
        "inspect" => {
            let file = a.path(0, "mod's .asi or .dll")?;
            let r = studio_core::inspect::inspect(&cat, &file).map_err(|e| e.to_string())?;
            if a.json {
                print_json(&r);
            } else {
                println!(
                    "{} ({} KB{})",
                    r.file,
                    r.size / 1024,
                    r.version.as_deref().map(|v| format!(", version {v}")).unwrap_or_default()
                );
                println!("\n{}\n", r.verdict);
                println!(
                    "Imports: {}",
                    if r.imports.is_empty() {
                        "none".into()
                    } else {
                        r.imports.join(", ")
                    }
                );
                if !r.hook_libraries.is_empty() {
                    println!("Hook library inside: {}", r.hook_libraries.join(", "));
                }
                println!(
                    "Checks for CrimsonDesert.exe: {}",
                    if r.process_check { "probably" } else { "no sign of it" }
                );
                if let Some(p) = &r.pdb {
                    println!("Debug symbols name: {p}");
                }
                for l in &r.links {
                    println!("Link: {l}");
                }
                if !r.scan.patterns.is_empty() {
                    println!("\nPatterns:");
                    for p in &r.scan.patterns {
                        let ids: Vec<String> = p
                            .matches
                            .iter()
                            .take(3)
                            .map(|m| format!("{} ({})", m.cpp, m.status.as_deref().unwrap_or("none")))
                            .collect();
                        println!(
                            "  {}\n    -> {}",
                            p.pattern,
                            if ids.is_empty() { "no CDAL ID".into() } else { ids.join(", ") }
                        );
                    }
                }
                if !r.next_steps.is_empty() {
                    println!("\nNext:");
                    for (i, s) in r.next_steps.iter().enumerate() {
                        println!("  {}. {s}", i + 1);
                    }
                }
            }
            Ok(ExitCode::SUCCESS)
        }
        "scan" => {
            let root = a.path(0, "mod's source folder")?;
            let rep = scan::scan(&cat, &root, a.all).map_err(|e| e.to_string())?;
            if a.json {
                print_json(&rep);
            } else {
                let md = scan::to_markdown(&rep, &cat);
                match a.get("-o") {
                    Some(o) => write(Path::new(o), &md)?,
                    None => println!("{md}"),
                }
            }
            Ok(ExitCode::SUCCESS)
        }
        "plan" => {
            let root = a.path(0, "mod's source folder")?;
            let name = a.get("--name").ok_or("give the mod's --name")?.to_string();
            let rep = scan::scan(&cat, &root, a.all).map_err(|e| e.to_string())?;
            let fs = plan::findings_linked(&cat, &rep, &root);
            let p = plan::Plan {
                mod_name: name,
                author: a.get("--author").unwrap_or("").into(),
                sdk: a.get("--sdk").unwrap_or("").into(),
                features: plan::auto_features(&fs),
                parts: a.parts(),
            };
            let r = plan::render(&cat, &rep, &p);
            if a.json {
                print_json(&serde_json::json!({"plan": p, "findings": fs, "rendered": r}));
            } else if let Some(o) = a.get("-o") {
                let d = Path::new(o);
                std::fs::create_dir_all(d).map_err(|e| e.to_string())?;
                for (name, text) in autoport::plan_files(&cat, &rep, &p) {
                    write(&d.join(name), &text)?;
                }
            } else {
                println!(
                    "{}\n\n```cpp\n{}```\n\n## Prompt for your AI agent\n\n{}",
                    r.markdown, r.cpp, r.agent_prompt
                );
            }
            Ok(ExitCode::SUCCESS)
        }
        "setup" => {
            let root = a.path(0, "mod's source folder")?;
            let name = a.get("--name").ok_or("give the mod's --name")?.to_string();
            let rep = scan::scan(&cat, &root, a.all).map_err(|e| e.to_string())?;
            let fs = plan::findings_linked(&cat, &rep, &root);
            let p = plan::Plan {
                mod_name: name,
                author: a.get("--author").unwrap_or("").into(),
                sdk: a.get("--sdk").ok_or("give the CDAL SDK folder with --sdk")?.into(),
                features: plan::auto_features(&fs),
                parts: a.parts(),
            };
            let (wc, saved) = autoport::start(&cat, &rep, &p, &root)?;
            let (_, list) = autoport::todos_for(&cat, &wc.folder)?;
            if a.json {
                print_json(&serde_json::json!({"copy": wc, "steps": saved.steps, "todo": list}));
            } else {
                println!(
                    "Copied the mod to {} ({} files); the original is unchanged.\n",
                    wc.folder.display(),
                    wc.files
                );
                if !wc.skipped.is_empty() {
                    println!(
                        "Note: skipped {} symlink or unreadable item(s) when copying: {}\n",
                        wc.skipped.len(),
                        wc.skipped.join(", ")
                    );
                }
                for s in &saved.steps {
                    println!(
                        "{} {}{}: {}",
                        if s.done { "[done]" } else { "[you] " },
                        s.title,
                        if s.file.is_empty() {
                            String::new()
                        } else {
                            format!(" ({})", s.file)
                        },
                        s.detail
                    );
                }
                print_todos(&list);
            }
            Ok(ExitCode::SUCCESS)
        }
        "todo" => {
            let root = a.path(0, "copy that setup made")?;
            let (_, list) = autoport::todos_for(&cat, &root)?;
            if a.json {
                print_json(&list);
            } else {
                print_todos(&list);
            }
            let left = list.iter().any(|t| !t.done && t.group != "gone" && t.group != "missing");
            Ok(if left { ExitCode::from(1) } else { ExitCode::SUCCESS })
        }
        "build" => {
            let root = a.path(0, "mod's source folder (the port)")?;
            let r = build::build(&root).map_err(|e| e.to_string())?;
            let mut installed = None;
            if r.ok && a.install {
                let bin64 = match a.get("--game") {
                    Some(g) => doctor::normalize_game_path(Path::new(g)),
                    None => doctor::find_games()
                        .into_iter()
                        .next()
                        .ok_or("the game wasn't found through Steam: give --game <bin64>")?,
                };
                let out = r.outputs.first().ok_or("the build made no .asi or .dll")?;
                installed = Some(build::install(Path::new(out), &bin64).map_err(|e| e.to_string())?);
            }
            if a.json {
                print_json(&serde_json::json!({"build": r, "installed": installed}));
            } else {
                for c in &r.commands {
                    println!("> {c}");
                }
                if r.ok {
                    println!("Built with {}.", r.tool);
                    for o in &r.outputs {
                        println!("  {o}");
                    }
                } else {
                    for l in r.log.iter().rev().take(40).collect::<Vec<_>>().into_iter().rev() {
                        println!("{l}");
                    }
                    println!("\nThe build failed.");
                    for e in &r.errors {
                        println!("  {e}");
                    }
                }
                if let Some(i) = &installed {
                    println!("Put into the game: {}", i.path);
                    if let Some(b) = &i.backup {
                        println!("The file that was there is kept as {b}");
                    }
                }
            }
            Ok(if r.ok { ExitCode::SUCCESS } else { ExitCode::from(1) })
        }
        "check" => {
            let root = a.path(0, "mod's source folder")?;
            let r = check::run(&cat, &root).map_err(|e| e.to_string())?;
            if a.json {
                print_json(&r);
            } else {
                for i in &r.items {
                    println!("{} {}: {}", mark(i.state), i.title, i.detail);
                    for at in i.at.iter().take(8) {
                        println!("       {at}");
                    }
                }
                println!("\nFor the mod page: {} ({})", r.mod_page_line, r.requires_reason);
                let verdict = match r.verdict.as_str() {
                    "fully" => "Fully ported".to_string(),
                    "not" => "Not ported yet".to_string(),
                    _ => format!("Partly ported: {} left", r.left.len()),
                };
                println!("\n{verdict}");
                for (n, l) in r.left.iter().enumerate() {
                    println!("  {}. {}", n + 1, l.text);
                    if !l.at.is_empty() {
                        println!("     at {}", l.at.iter().take(4).cloned().collect::<Vec<_>>().join(", "));
                    }
                    if !l.url.is_empty() {
                        println!("     request: {}", l.url);
                    }
                }
                if !r.notes.is_empty() {
                    println!("\nNotes:");
                    for (n, l) in r.notes.iter().enumerate() {
                        println!("  {}. {}", n + 1, l.text);
                        if !l.at.is_empty() {
                            println!("     at {}", l.at.iter().take(4).cloned().collect::<Vec<_>>().join(", "));
                        }
                    }
                }
            }
            let bad = r.items.iter().any(|i| i.state == State::Fail);
            Ok(if bad { ExitCode::from(1) } else { ExitCode::SUCCESS })
        }
        "new" => {
            let flavor: scaffold::Flavor = a
                .pos
                .first()
                .ok_or("give the project type: cpp, bsx or lua")?
                .parse()
                .map_err(|e: studio_core::Error| e.to_string())?;
            let o = scaffold::Options {
                flavor,
                name: a.get("--name").ok_or("give the mod's --name")?.into(),
                author: a.get("--author").unwrap_or("").into(),
                parent: a.get("--dir").map(PathBuf::from).unwrap_or_else(|| PathBuf::from(".")),
                sdk: a.get("--sdk").map(PathBuf::from),
                template: a.get("--template").map(str::to_string),
                features: None,
            };
            let c = scaffold::create(&o).map_err(|e| e.to_string())?;
            if a.json {
                print_json(&c);
            } else {
                println!("Made {} with {}.", c.folder, c.files.join(", "));
                for (i, s) in c.next_steps.iter().enumerate() {
                    println!("  {}. {s}", i + 1);
                }
            }
            Ok(ExitCode::SUCCESS)
        }
        "enroll" => {
            let root = a
                .get("--source")
                .map(PathBuf::from)
                .map(Ok)
                .unwrap_or_else(|| a.path(0, "mod's source folder"))?;
            let sf = features::read(&cat, &root).map_err(|e| e.to_string())?;
            let name = a
                .get("--name")
                .map(str::to_string)
                .or_else(|| sf.script.as_ref().map(|s| s.name.clone()))
                .ok_or("give the mod's --name")?;
            let mut m = enroll::Mod {
                name: name.clone(),
                author: a
                    .get("--author")
                    .map(str::to_string)
                    .or_else(|| sf.script.as_ref().and_then(|s| s.author.clone()))
                    .unwrap_or_default(),
                nexus: a.get("--nexus").unwrap_or("").into(),
                discord: a.get("--discord").unwrap_or("").into(),
                site_pack: sf.site_pack,
                pinned_addresses: sf.pinned_addresses || a.get("--pinned-addresses").is_some(),
                bsx_plugin: sf.bsx_plugin || a.get("--bsx-plugin").is_some(),
                public_ids: a.get("--public-ids").is_some(),
                script: sf.script.as_ref().map(|s| enroll::ScriptMeta {
                    version: s.version.clone(),
                    needs_plugins: s.needs_plugins.clone(),
                    packs: s.packs.clone(),
                }),
                features: sf.features.clone(),
                ..Default::default()
            };
            if m.features.is_empty() {
                return Err(format!(
                    "found no cdal::require({{...}}) call or CDAL_ID_ array in {}",
                    root.display()
                ));
            }
            for c in a.all_of("--core") {
                let f = m
                    .features
                    .iter_mut()
                    .find(|f| f.name == c)
                    .ok_or_else(|| format!("--core {c:?}: no feature with that name"))?;
                f.core = true;
            }
            let key = enroll::slug(&name);
            let errors = enroll::validate(&cat, &key, &m);
            let st = enroll::statuses(&cat, &m);
            let text = enroll::to_json(&m);
            if a.get("--code").is_some() {
                for e in &errors {
                    eprintln!("error: {e}");
                }
                if !errors.is_empty() {
                    return Ok(ExitCode::from(1));
                }
                let code = enroll::to_code(&cat, &key, &m)?;
                if code.chars().count() > enroll::CODE_LIMIT {
                    return Err(format!(
                        "the enrollment code is {} characters, more than the {} the Discord form takes; use -o and paste the file into the Enroll a mod form on GitHub instead",
                        code.chars().count(),
                        enroll::CODE_LIMIT
                    ));
                }
                println!("{code}");
                return Ok(ExitCode::SUCCESS);
            }
            if a.json {
                print_json(
                    &serde_json::json!({"key": key, "file": format!("db/mods/{key}.json"), "text": text, "errors": errors, "statuses": st}),
                );
            } else {
                match a.get("-o") {
                    Some(o) => write(Path::new(o), &text)?,
                    None => print!("{text}"),
                }
                for e in &errors {
                    eprintln!("error: {e}");
                }
                for s in &st {
                    eprintln!(
                        "  {:<12} {}{}",
                        s.build,
                        s.status,
                        if s.off.is_empty() {
                            String::new()
                        } else {
                            format!(
                                " (off: {})",
                                s.off.iter().map(|o| o.feature.as_str()).collect::<Vec<_>>().join(", ")
                            )
                        }
                    );
                }
                eprintln!("Paste it into the Enroll a mod form on GitHub, or run this again with --code for the Discord form (docs/guides/ENROLL.md).");
            }
            Ok(if errors.is_empty() {
                ExitCode::SUCCESS
            } else {
                ExitCode::from(1)
            })
        }
        "hooks" => {
            let bin = match a.get("--game") {
                Some(g) => doctor::normalize_game_path(Path::new(g)),
                None => doctor::find_games()
                    .into_iter()
                    .next()
                    .ok_or("didn't find the game; pass --game <bin64>")?,
            };
            let log = bin.join("CDAL").join("hooks.log");
            if !log.is_file() {
                return Err(format!(
                    "{} isn't there yet: start the game once with a mod that hooks through CDAL",
                    log.display()
                ));
            }
            let chunk = hookslog::read_from(&log, 0, 0).map_err(|e| format!("{}: {e}", log.display()))?;
            if chunk.skipped > 0 && !a.json {
                eprintln!("(the log is long: showing its last {} MB)", hookslog::FIRST_READ_MAX >> 20);
            }
            let mut entries = chunk.entries;
            if let Some(o) = a.get("--owner") {
                entries.retain(|e| e.owner.as_deref() == Some(o) || e.chain.iter().any(|c| c == o));
            }
            if a.json {
                print_json(&serde_json::json!({"summary": hookslog::summarize(&entries), "entries": entries}));
            } else {
                for e in &entries {
                    println!("{}  {}", e.time, e.text);
                    if let Some(adv) = e.advice.as_deref().filter(|_| e.kind == hookslog::Kind::Refused) {
                        println!("                     -> {adv}");
                    }
                }
                let s = hookslog::summarize(&entries);
                println!(
                    "\n{} hook(s), {} patch(es), {} refused, {} hooked outside CDAL.",
                    s.hooks, s.patches, s.refused, s.foreign
                );
            }
            Ok(ExitCode::SUCCESS)
        }
        "last-run" => {
            let bin = match a.get("--game") {
                Some(g) => doctor::normalize_game_path(Path::new(g)),
                None => doctor::find_games()
                    .into_iter()
                    .next()
                    .ok_or("didn't find the game; pass --game <bin64>")?,
            };
            let rep = lastrun::read(&bin, a.get("--run"));
            if a.json {
                print_json(&rep);
            } else {
                println!("CDAL folder: {}", rep.cdal_dir);
                if !rep.disabled_switches.is_empty() {
                    println!("Disabled switches: {}", rep.disabled_switches.join(", "));
                }
                if let Some(w) = &rep.parse_warning {
                    println!("Warning: {w}");
                }
                for line in &rep.init_failures {
                    println!("Init failure: {line}");
                }
                if let Some(sel) = &rep.selected {
                    println!(
                        "\nRun {} ({}): build {} ({}), CDAL {}, pid {}",
                        sel.id,
                        sel.ended,
                        if sel.build.is_empty() { "unknown" } else { &sel.build },
                        if sel.build_matched { "exact" } else { "scan" },
                        if sel.cdal.is_empty() { "?" } else { &sel.cdal },
                        sel.pid.map(|p| p.to_string()).unwrap_or_else(|| "?".into())
                    );
                    println!(
                        "Started: {} | Updated: {}",
                        sel.started,
                        if sel.updated.is_empty() { "-" } else { &sel.updated }
                    );
                    println!(
                        "Hooks: {} | Refused: {} | Window stall: {} s | Frame stall: {} s",
                        sel.hooks, sel.refused, sel.longest_window_stall_s, sel.longest_frame_stall_s
                    );
                    if !sel.notes.is_empty() {
                        println!("\nNotes ({}):", sel.notes.len());
                        for n in &sel.notes {
                            println!("  [{}] {}: {}", n.kind, n.file, n.headline);
                            if let Some(sig) = &n.signature {
                                println!("    Signature: {sig}");
                            }
                            if let Some(ctx) = &n.crash_context {
                                println!("    Crash context: {ctx}");
                            }
                            for s in &n.suspects {
                                println!("    Suspect: {s}");
                            }
                            if let Some(rec) = &n.recovered {
                                println!("    {rec}");
                            }
                        }
                    }
                    let off: Vec<_> = sel.features.iter().filter(|f| f.state != "on").collect();
                    if !off.is_empty() {
                        println!("\nFeatures off ({}):", off.len());
                        for f in off {
                            let code = f
                                .error_code
                                .as_deref()
                                .map(|c| format!(" [{c}]"))
                                .unwrap_or_default();
                            let name = if f.feature.is_empty() {
                                "(require)".to_string()
                            } else {
                                f.feature.clone()
                            };
                            let owner = if f.owner.is_empty() {
                                String::new()
                            } else {
                                format!("{} / ", f.owner)
                            };
                            println!("  {owner}{name} ({}): {}{code}", f.module, f.reason);
                        }
                    }
                    if !sel.duplicates.is_empty() {
                        println!("\nDuplicate modules ({}):", sel.duplicates.len());
                        for dup in &sel.duplicates {
                            println!("  {}: {}", dup.file, dup.locations.join(", "));
                        }
                    }
                    if !sel.foreign_hooks.is_empty() {
                        println!("\nHooked outside CDAL: {}", sel.foreign_hooks.join(", "));
                    }
                    if rep.runs.len() > 1 {
                        println!("\nAvailable runs ({}):", rep.runs.len());
                        for r in &rep.runs {
                            println!("  {:<24} {:<12} {}", r.id, r.build, r.ended);
                        }
                    }
                } else {
                    println!("No CDAL run recorded yet in {}.", rep.cdal_dir);
                }
            }
            Ok(ExitCode::SUCCESS)
        }
        "bsx-config" => {
            let bin = match a.get("--game") {
                Some(g) => doctor::normalize_game_path(Path::new(g)),
                None => doctor::find_games()
                    .into_iter()
                    .next()
                    .ok_or("didn't find the game; pass --game <bin64>")?,
            };
            let mut updates = Vec::new();
            for raw in a.all_of("--set") {
                let (k, v) = raw
                    .split_once('=')
                    .ok_or_else(|| format!("expected --set <key>=<value> (got {raw:?})"))?;
                updates.push((k.trim().to_string(), v.trim().to_string()));
            }
            let rep = if updates.is_empty() {
                bsx_config::read(&bin)
            } else {
                bsx_config::set(&bin, &updates).map_err(|e| e.to_string())?
            };
            if a.json {
                print_json(&rep);
            } else {
                println!("BSX settings in {}:", rep.bin64);
                for s in &rep.settings {
                    let src = if s.present { "ini" } else { "default" };
                    println!("  {:<22} = {:<4} ({}, {} [{}])", s.key, s.value, src, s.file, s.section);
                }
            }
            Ok(ExitCode::SUCCESS)
        }
        "mcp" => {
            let cfg = mcp::McpConfig {
                game: a.get("--game").map(PathBuf::from),
                sdk: a.get("--sdk").map(PathBuf::from),
                allow_deploy: a.allow_deploy,
            };
            mcp::serve_stdio(&cat, &cfg).map_err(|e| e.to_string())?;
            Ok(ExitCode::SUCCESS)
        }
        other => Err(format!("unknown command {other:?} (cdal-studio help lists them)")),
    }
}

fn print_todos(list: &[autoport::Todo]) {
    let yours = |t: &&autoport::Todo| t.group != "gone" && t.group != "missing";
    let left = list.iter().filter(yours).filter(|t| !t.done).count();
    let wait = list.iter().filter(|t| !yours(t) && !t.done).count();
    println!("\nLeft for you: {left} ({wait} more wait on a CDAL ID or are gone from the game)");
    for t in list {
        let at = match (t.file.is_empty(), t.line) {
            (true, _) => String::new(),
            (false, 0) => format!(" {}", t.file),
            (false, n) => format!(" {}:{n}", t.file),
        };
        let feat = if t.feature.is_empty() {
            String::new()
        } else {
            format!("[{}] ", t.feature)
        };
        println!(
            "{} {feat}{}{at}\n       {}",
            if t.done { "[x]" } else { "[ ]" },
            t.title,
            t.detail
        );
        if !t.code.is_empty() && !t.done {
            println!("       {}", t.code.replace('\n', "\n       "));
        }
        if !t.note.is_empty() && !t.done {
            println!(
                "       CDAL's note on {}: {}",
                t.ids.first().map(String::as_str).unwrap_or("it"),
                t.note
            );
        }
        if t.fix == "request" && !t.done {
            println!("       Request a new place (filled in): {}", t.url);
        }
    }
}

/// Where the Studio installer puts the app: `%LOCALAPPDATA%\CDAL Studio\<app>.exe`.
fn installed_app() -> Option<PathBuf> {
    let dir = PathBuf::from(std::env::var_os("LOCALAPPDATA")?).join("CDAL Studio");
    let mut exes: Vec<PathBuf> = std::fs::read_dir(&dir)
        .ok()?
        .flatten()
        .map(|e| e.path())
        .filter(|p| {
            let name = p.file_name().and_then(|n| n.to_str()).unwrap_or("").to_ascii_lowercase();
            name.ends_with(".exe") && !name.starts_with("uninstall")
        })
        .collect();
    exes.sort();
    exes.into_iter().next()
}

/// True when this program has its console window to itself: someone double-clicked `cdal-studio.exe`
/// in Explorer instead of typing a command in a terminal. Windows closes that window the moment we
/// exit, so without a pause the person sees a window flash and vanish with nothing to read.
#[cfg(windows)]
fn own_console() -> bool {
    #[link(name = "kernel32")]
    extern "system" {
        fn GetConsoleProcessList(list: *mut u32, count: u32) -> u32;
    }
    let mut ids = [0u32; 4];
    // SAFETY: the buffer is valid for `ids.len()` entries; the call only writes process IDs into it.
    unsafe { GetConsoleProcessList(ids.as_mut_ptr(), ids.len() as u32) == 1 }
}

#[cfg(not(windows))]
fn own_console() -> bool {
    false
}

fn wait_for_enter(what: &str) {
    use std::io::{BufRead, Write};
    print!("\n{what}");
    let _ = std::io::stdout().flush();
    let _ = std::io::stdin().lock().read_line(&mut String::new());
}

const DOUBLE_CLICKED: &str = "This is cdal-studio.exe, the COMMAND-LINE version of CDAL Studio. It has no window of
its own: it runs one command typed in a terminal and closes.

To open CDAL Studio, the app with a window:
  1. Download CDAL-Studio-<version>-setup.exe from the CDAL releases page
     (https://github.com/cdal-dev/CDAL/releases), the same page as the SDK zip.
  2. Run it. It installs for your Windows user only.
  3. Start \"CDAL Studio\" from the Start menu.

To use this command-line version instead: in this folder, click the address bar, type cmd and
press Enter, then type for example
  cdal-studio scan \"C:\\path\\to\\your mod's source\"
and press Enter. cdal-studio help lists every command.
";

fn main() -> ExitCode {
    // Only when nobody redirected stdin/stdout: a tool that runs us with pipes never waits on a pause.
    let alone = {
        use std::io::IsTerminal;
        own_console() && std::io::stdin().is_terminal() && std::io::stdout().is_terminal()
    };
    if alone && std::env::args().len() == 1 {
        if let Some(app) = installed_app() {
            println!(
                "This is the command-line version of CDAL Studio. Opening the CDAL Studio app instead:\n  {}",
                app.display()
            );
            match std::process::Command::new(&app)
                .current_dir(app.parent().unwrap_or(Path::new(".")))
                .spawn()
            {
                Ok(_) => {
                    std::thread::sleep(std::time::Duration::from_secs(3));
                    return ExitCode::SUCCESS;
                }
                Err(e) => println!("It didn't start: {e}\n"),
            }
        }
        print!("{DOUBLE_CLICKED}");
        wait_for_enter("Press Enter to close this window.");
        return ExitCode::SUCCESS;
    }
    let code = match Args::parse().and_then(|a| run(&a)) {
        Ok(c) => c,
        Err(e) => {
            eprintln!("error: {e}");
            ExitCode::from(2)
        }
    };
    if alone {
        // Started from Explorer with arguments (a shortcut, or a folder dropped on the exe): keep the result readable.
        wait_for_enter("Done. Press Enter to close this window.");
    }
    code
}
