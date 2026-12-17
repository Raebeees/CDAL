"""Patch Day v2, PR 5: the Python orchestrator (`cdal patch-day`): the lock, the mod journal, the hang watch,
the Wave 1 merge gate, the pull request bodies, the files the progress window and the patch watch read."""

import json
import struct
import pytest

from cdal_tools import cli, fixture, patch_day as pd, pe


# --- One run per PC -----------------------------------------------------------------------------------------

def test_the_lock_refuses_a_second_run_and_frees_itself(tmp_path):
    path = tmp_path / "CDAL" / "patch-day.lock"
    first = pd.Lock(path)
    assert first.acquire("patch day (process 1, started now)")
    second = pd.Lock(path)
    assert not second.acquire("-Check (process 2)")
    assert second.owner == "patch day (process 1, started now)"
    first.release()
    third = pd.Lock(path)
    assert third.acquire("-Check (process 3)")
    third.release()


def test_a_busy_run_changes_nothing_and_exits_4(tmp_path, monkeypatch):
    held = pd.Lock(tmp_path / "patch-day.lock")
    assert held.acquire("patch day (process 1)")
    touched = []
    monkeypatch.setattr(pd.Run, "_main", lambda self, rf: touched.append(1) or 0)
    code = pd.Run(pd.Options(state_dir=tmp_path, check=True)).main()
    held.release()
    assert code == pd.EXIT_BUSY and not touched
    assert not (tmp_path / "patch-day-result.json").exists()


def test_a_failed_run_writes_its_result_and_keeps_the_lock_free(tmp_path, monkeypatch):
    def boom(self, rf):
        self.result = {"build": "1.0.0.9"}
        raise pd.Failure("cdal resolve failed")
    monkeypatch.setattr(pd.Run, "_main", boom)
    monkeypatch.setattr(pd.Run, "archive_worktree", lambda self: None)
    assert pd.Run(pd.Options(state_dir=tmp_path)).main() == 1
    r = json.loads((tmp_path / "patch-day-result.json").read_text(encoding="utf-8"))
    assert r["state"] == "failed" and r["exit_code"] == 1 and r["build"] == "1.0.0.9"
    assert "cdal resolve failed" in r["detail"]
    lock = pd.Lock(tmp_path / "patch-day.lock")
    assert lock.acquire("next run")
    lock.release()


def test_a_planned_stop_is_a_result_too(tmp_path, monkeypatch):
    def known(self, rf):
        raise pd.Stop("The database already has this exe. Nothing to do.")
    monkeypatch.setattr(pd.Run, "_main", known)
    monkeypatch.setattr(pd.Run, "remove_worktree", lambda self: None)
    assert pd.Run(pd.Options(state_dir=tmp_path)).main() == 0
    r = json.loads((tmp_path / "patch-day-result.json").read_text(encoding="utf-8"))
    assert (r["state"], r["exit_code"]) == ("nothing", 0)


# --- The game on this PC ------------------------------------------------------------------------------------

def test_steam_files(tmp_path):
    (tmp_path / "libraryfolders.vdf").write_text('"libraryfolders"\n{\n "0" { "path" "C:\\\\Steam" }\n '
                                                 '"1" { "path" "D:\\\\Games\\\\Steam" }\n}\n', encoding="utf-8")
    assert [str(p) for p in pd.library_folders(tmp_path / "libraryfolders.vdf")] == \
        [str(pd.Path("C:\\Steam")), str(pd.Path("D:\\Games\\Steam"))]
    apps = tmp_path / "steamapps"
    (apps / "common" / "Crimson Desert").mkdir(parents=True)
    (apps / f"appmanifest_{pd.APP_ID}.acf").write_text('"AppState"\n{\n "buildid" "26949954"\n '
                                                      '"installdir" "Crimson Desert"\n}\n', encoding="utf-8")
    assert pd.install_dir(apps / f"appmanifest_{pd.APP_ID}.acf") == "Crimson Desert"
    assert pd.steam_build_id(apps / "common" / "Crimson Desert") == "26949954"


def test_exe_version_reads_the_fixed_file_info(tmp_path):
    info = struct.pack("<IIIIII", 0xFEEF04BD, 0x10000, (1 << 16) | 0, (0 << 16) | 3840, 0, 0)
    key = "VS_VERSION_INFO".encode("utf-16-le") + b"\0\0\0\0"
    # a stray copy of the signature bytes after the resource must not be taken (1.0.0.3840 has one)
    stray = struct.pack("<I", 0xFEEF04BD) + b"\xff" * 12
    (tmp_path / "a.exe").write_bytes(b"MZ" + b"\0" * 200 + key + info + b"\0" * 64 + stray)
    assert pd.exe_version(tmp_path / "a.exe") == "1.0.0.3840"
    (tmp_path / "b.exe").write_bytes(b"MZ" + b"\0" * 300)
    assert pd.exe_version(tmp_path / "b.exe") is None


def test_header_fingerprint_of_the_fixture(tmp_path):
    raw = fixture.build_image()
    (tmp_path / "f.exe").write_bytes(raw)
    loaded = pe.load_image(tmp_path / "f.exe")
    assert pd.file_fingerprint(tmp_path / "f.exe") == f"0x{loaded.timestamp:08X}/0x{loaded.size_of_image:X}"
    assert pd.header_fingerprint(b"not a PE") is None


def test_canaries_are_spread_over_executable_code():
    sections = [pe.Section(".text1", 0x1000, 0x100000, pe.IMAGE_SCN_MEM_EXECUTE),
                pe.Section(".rdata", 0x200000, 0x10000, 0)]
    rvas = list(range(0x1000, 0x100000, 0x100)) + [0x200100, 0x30]
    got = pd.pick_canaries(sections, rvas)
    assert len(got) == 10 and got == sorted(got)
    assert all(0x1000 <= r < 0x100000 for r in got)
    assert got[0] == 0x1000 and got[-1] >= 0xFF000
    assert pd.pick_canaries(sections, [0x2000, 0x200100]) == [0x2000]


# --- The mod journal ----------------------------------------------------------------------------------------

def test_mods_are_set_aside_with_a_journal_and_put_back(tmp_path):
    bin64 = tmp_path / "bin64"
    bin64.mkdir()
    for n in ("dinput8.dll", "dxgi.dll", "winmm.dll"):
        (bin64 / n).write_text(n)
    said = []
    moved = pd.disable_mods(bin64, said.append, is_microsoft=lambda p: p.name == "dxgi.dll")
    assert sorted(pd.Path(m["from"]).name for m in moved) == ["dinput8.dll", "winmm.dll"]
    assert (bin64 / pd.JOURNAL).exists() and (bin64 / "dxgi.dll").exists()
    assert not (bin64 / "dinput8.dll").exists() and (bin64 / pd.ASIDE / "dinput8.dll").exists()
    assert pd.restore_mods(bin64, said.append) == 2
    assert (bin64 / "dinput8.dll").read_text() == "dinput8.dll"
    assert not (bin64 / pd.JOURNAL).exists() and not (bin64 / pd.ASIDE).exists()


def test_restore_stops_when_both_copies_exist(tmp_path):
    bin64 = tmp_path / "bin64"
    (bin64 / pd.ASIDE).mkdir(parents=True)
    (bin64 / "dinput8.dll").write_text("new")
    (bin64 / pd.ASIDE / "dinput8.dll").write_text("old")
    (bin64 / pd.JOURNAL).write_text(json.dumps([{"from": str(bin64 / "dinput8.dll"),
                                                 "to": str(bin64 / pd.ASIDE / "dinput8.dll")}]), encoding="utf-8")
    with pytest.raises(pd.Failure, match="sort it out by hand"):
        pd.restore_mods(bin64)
    assert (bin64 / pd.JOURNAL).exists()


def test_the_powershell_journal_reads_back(tmp_path):
    """patch-day.ps1 wrote one object (not a list) for a single file, with a BOM."""
    bin64 = tmp_path / "bin64"
    (bin64 / pd.ASIDE).mkdir(parents=True)
    (bin64 / pd.ASIDE / "dinput8.dll").write_text("x")
    doc = json.dumps({"from": str(bin64 / "dinput8.dll"), "to": str(bin64 / pd.ASIDE / "dinput8.dll")})
    (bin64 / pd.JOURNAL).write_bytes(b"\xef\xbb\xbf" + doc.encode())
    assert pd.restore_mods(bin64, lambda s: None) == 1 and (bin64 / "dinput8.dll").exists()


# --- The hang watch -----------------------------------------------------------------------------------------

class FakeGame:
    def __init__(self, hung_for: int, exits_at: int | None = None):
        self.t, self.hung_for, self.exits_at, self.killed = 0, hung_for, exits_at, False

    def alive(self):
        return not self.killed and (self.exits_at is None or self.t < self.exits_at)

    def responding(self):
        return self.t >= self.hung_for

    def kill(self):
        self.killed = True


def _watch(game, until, **kw):
    said = []

    def sleep(s):
        game.t += s
    pd.watch_game(game, lambda: game.t >= until, said.append, clock=lambda: game.t, sleep=sleep, **kw)
    return said


def test_a_shader_rebuild_is_reported_and_waited_out():
    said = _watch(FakeGame(hung_for=200), until=300)
    assert any("rebuilds its shaders" in s for s in said)
    assert said[-1] == "The game responds again."


def test_a_hang_past_the_limit_closes_the_game():
    g = FakeGame(hung_for=10 ** 6)
    with pytest.raises(pd.Failure, match="didn't respond for 600 s"):
        _watch(g, until=10 ** 6)
    assert g.killed


def test_a_game_that_exits_stops_patch_day():
    with pytest.raises(pd.Failure, match="exited"):
        _watch(FakeGame(hung_for=0, exits_at=20), until=100)


# --- Wave 1: the merge gate and the bodies ------------------------------------------------------------------

def _analysis(**kw):
    audit = {"compared": True, "security_changes": [], "incomplete": [], "second_opinion": 4000}
    a = {"previous_build": "1.0.0.3732", "first_audit": dict(audit), "second_audit": dict(audit),
         "applied": [], "reverted": {}, "quarantined": {"5168": "flagged"},
         "queue": [{"id": 5168, "name": "A::B", "tier": 0, "users": ["BSX"], "nexus_mods": 0, "why": ["x"],
                    "suggestion": None}]}
    a.update(kw)
    return a


def test_quarantined_ids_do_not_block_wave_1():
    assert pd.wave1_blockers(_analysis(), 4899, 4100, verified=True, verify_failed=None, has_gh=True) == []


@pytest.mark.parametrize("change, expect", [
    (lambda a: a["first_audit"].update(security_changes=["CFG off"]), "security flags changed"),
    (lambda a: a["second_audit"].update(incomplete=["no numpy"]), "audit is incomplete"),
    (lambda a: a["first_audit"].update(compared=False), "couldn't compare"),
    (lambda a: a["first_audit"].update(second_opinion=None), "second opinion"),
    (lambda a: a.update(first_audit=None), "audit didn't run"),
])
def test_global_risks_block_wave_1(change, expect):
    a = _analysis()
    change(a)
    got = pd.wave1_blockers(a, 4899, 4100, verified=True, verify_failed=None, has_gh=True)
    assert any(expect in b for b in got), got


def test_too_few_values_or_no_in_memory_check_block():
    assert any("under 75 %" in b for b in pd.wave1_blockers(_analysis(), 4899, 3600, True, None, True))
    assert pd.wave1_blockers(_analysis(), 4899, 3675, True, None, True) == []
    assert any("wasn't checked" in b for b in pd.wave1_blockers(_analysis(), 4899, 4100, False, None, True))
    assert any("in-memory check failed" in b
               for b in pd.wave1_blockers(_analysis(), 4899, 4100, False, "3 unreadable pages", True))
    assert pd.wave1_blockers(None, 4899, 4100, True, None, True) == ["the patch analysis (audit and repairs) didn't run"]
    assert any("gh" in b for b in pd.wave1_blockers(_analysis(), 4899, 4100, True, None, False))


def test_a_long_report_is_cut_at_a_line_end():
    footer = "\nMade by patch-day.\n"
    assert pd.limit_body("# Report\n\nok\n", footer, "report-1.md") == "# Report\n\nok\n"
    long = "\n".join(f"- line {k} of a long resolve report with suggestions" for k in range(6000))
    cut = pd.limit_body(long, footer, "report-1.md")
    assert len(cut + footer) <= pd.BODY_MAX and "dumps\\report-1.md" in cut
    kept = cut[:cut.index("\n\n---")]
    assert long.startswith(kept) and long[len(kept):].startswith("\n")


def test_the_build_body_is_compact_tiered_and_closes_the_issue():
    queue = [{"id": k, "name": f"Class{k}::Func", "tier": k % 3, "users": ["BSX"] if k % 3 == 0 else [],
              "nexus_mods": 900 - k if k % 3 == 1 else 0, "why": ["broken: no signature matches " * 4],
              "suggestion": {"value": "0x1000", "confidence": "high", "status": "found"}} for k in range(900)]
    body = pd.wave1_body("1.0.0.3840", _analysis(queue=queue), 4100, 4899, "the exe on disk", "In-game check: ok.",
                         "Lua ok.", [], True, 63, "report-1.0.0.3840.md", steam_build="26949954")
    assert len(body) < 65536
    assert "against 1.0.0.3732. Steam build `26949954`." in body
    assert "Closes #63." in body and "merges itself once CI passes" in body
    assert "**300** for BSX and enrolled mods (tier 0)" in body
    assert "### Tier 1: used by scanned Nexus mods (most used first)" in body
    blocked = pd.wave1_body("1.0.0.3840", _analysis(), 4100, 4899, "the exe on disk", "", "", ["CI"], False, None,
                            "r.md")
    assert "`-AutoMerge` would not merge this:** CI." in blocked and "Closes" not in blocked and "Steam build" not in blocked


def test_the_repair_pull_request():
    q = [{"tier": 0}, {"tier": 1}, {"tier": 1}, {"tier": 2}]
    assert pd.wave2_title("1.0.0.3840", q) == \
        "Repair quarantined/missing IDs for 1.0.0.3840 (Tier 0: 1, Tier 1: 2, Tier 2: 1)"
    rows = [{"id": 1, "name": "A::B", "tier": 0, "users": ["BSX"], "nexus_mods": 0, "why": ["a|b"],
             "suggestion": None}]
    body = pd.wave2_body("1.0.0.3840", rows, "https://x/pull/1", "repair-queue-1.0.0.3840.json")
    assert "git switch repair/1.0.0.3840" in body and "a/b" in body and "diff-query" in body


# --- The files other tools read -----------------------------------------------------------------------------

def test_the_checklist_is_what_the_progress_window_reads(tmp_path):
    st = pd.Status(tmp_path)
    st.build = "1.0.0.3840"
    st.reset()
    st.plan("Resolve the exe on disk", "running", log=tmp_path / "resolve.log")
    st.plan("Resolve the exe on disk", "done", "4052 resolved")
    st.step("Validating")
    plan = json.loads((tmp_path / "patch-day-plan.json").read_text(encoding="utf-8"))
    titles = [i["title"] for i in plan["items"]]
    assert titles == list(pd.PLAN_STEPS)
    hit = plan["items"][1]
    assert (hit["state"], hit["detail"], hit["log"]) == ("done", "4052 resolved", str(tmp_path / "resolve.log"))
    assert "since" in hit and st.running is None
    step = json.loads((tmp_path / "patch-day-step.json").read_text(encoding="utf-8"))
    assert (step["step"], step["build"], step["state"]) == ("Validating", "1.0.0.3840", "running")


def test_the_result_file_has_every_field(tmp_path):
    doc = pd.write_result(tmp_path / "patch-day-result.json", state="pr-open", build="1.0.0.3840", resolved=4100,
                          quarantined=800, repaired=300, pr_url="https://x/1", exit_code=0)
    assert set(doc) >= {"state", "build", "resolved", "quarantined", "repaired", "pr_url", "repair_pr_url",
                        "detail", "exit_code"}
    assert json.loads((tmp_path / "patch-day-result.json").read_text(encoding="utf-8")) == doc


def test_the_auto_repair_hook_is_off_without_one(tmp_path, monkeypatch):
    monkeypatch.delenv("CDAL_AUTO_REPAIR_AI", raising=False)
    said = []
    assert pd.auto_repair_hook(tmp_path) is None
    assert not pd.start_auto_repair_hook(tmp_path, tmp_path / "q.json", "1.0.0.3840", "1.0.0.3732", "repair/x",
                                         None, tmp_path / "n.exe", tmp_path / "o.exe", tmp_path, said.append)
    assert "no hook" in said[0]
    (tmp_path / "auto-repair-ai.py").write_text("")
    assert pd.auto_repair_hook(tmp_path) == tmp_path / "auto-repair-ai.py"
    env = pd.hook_env(tmp_path / "q.json", "1.0.0.3840", "1.0.0.3732", "repair/1.0.0.3840", "https://x/2",
                      tmp_path / "n.exe", tmp_path / "o.exe", tmp_path)
    assert env["CDAL_REPAIR_BRANCH"] == "repair/1.0.0.3840" and "diff-query" in env["CDAL_DIFF_QUERY"]


def test_the_auto_repair_hook_lookup_order(tmp_path, monkeypatch):
    """CDAL_AUTO_REPAIR_AI, then a local override in %LOCALAPPDATA%\\CDAL, then the work repository's own runner."""
    state, repo = tmp_path / "state", tmp_path / "repo"
    (repo / "tools").mkdir(parents=True)
    state.mkdir()
    monkeypatch.delenv("CDAL_AUTO_REPAIR_AI", raising=False)
    assert pd.auto_repair_hook(state, repo=repo) is None          # the clean repository has no runner
    (repo / "tools" / "auto-repair-ai.ps1").write_text("")
    assert pd.auto_repair_hook(state, repo=repo) == repo / "tools" / "auto-repair-ai.ps1"
    assert pd.auto_repair_hook(state) is None                     # no repository given: no fallback
    (state / "auto-repair-ai.cmd").write_text("")
    assert pd.auto_repair_hook(state, repo=repo) == state / "auto-repair-ai.cmd"
    monkeypatch.setenv("CDAL_AUTO_REPAIR_AI", str(tmp_path / "mine.py"))
    assert pd.auto_repair_hook(state, repo=repo) == tmp_path / "mine.py"


def test_the_command_line_reaches_the_options(monkeypatch):
    seen = {}
    monkeypatch.setattr(pd.Run, "main", lambda self: seen.update(vars(self.o)) or 0)
    assert cli.main(["patch-day", "--rehearse", "--no-verify", "--auto-merge", "--check-timeout", "5",
                     "--no-auto-repair", "--auto-repair-ai", "--game-dir", "G",
                     "--defer-suggestions", "--research-during-ci"]) == 0
    assert seen["defer_suggestions"] and seen["research_during_ci"]
    assert (seen["rehearse"], seen["no_verify"], seen["auto_merge"], seen["check_timeout"], seen["no_auto_repair"],
            seen["auto_repair_ai"], seen["game_dir"], seen["check"]) == (True, True, True, 5, True, True, "G", False)


def test_patch_analyze_has_the_bsx_checks_option(capsys):
    with pytest.raises(SystemExit):
        cli.main(["patch-analyze", "--help"])
    assert "--write-bsx-checks" in capsys.readouterr().out


# --- Patch Day v2.1: enrolled mods hold Wave 1, Wave 2 shows in patch-day.json -----------------------------------

def _mods_db(tmp_path, prev_values, new_values):
    root = tmp_path / "db"
    for d in ("symbols", "builds", "mods"):
        (root / d).mkdir(parents=True)
    syms = [{"id": i, "name": f"T::F{i}", "kind": "function"} for i in (1, 2, 3)]
    (root / "symbols" / "t.json").write_text(json.dumps({"symbols": syms}), encoding="utf-8")
    (root / "ids.lock.json").write_text(json.dumps({"ids": {str(s["id"]): {"name": s["name"], "kind": "function"}
                                                            for s in syms}}), encoding="utf-8")
    for name, ts, vals in (("1.0.0.1", 1, prev_values), ("1.0.0.2", 2, new_values)):
        (root / "builds" / f"{name}.json").write_text(json.dumps(
            {"build": name, "pe_timestamp": f"0x{ts:X}", "size_of_image": "0x1000",
             "values": {str(i): {"value": "0x1000", "status": "resolved"} for i in vals}}), encoding="utf-8")
    for key, feats in (("core-mod", [{"name": "Main", "core": True, "ids": ["T::F1"]},
                                     {"name": "Extra", "ids": ["T::F2"]}]),
                       ("side-mod", [{"name": "A", "ids": ["T::F2"]}, {"name": "B", "ids": ["T::F3"]},
                                     {"name": "C", "ids": ["T::F3"]}])):
        (root / "mods" / f"{key}.json").write_text(json.dumps({"name": key.replace("-", " ").title(),
                                                               "author": "someone", "features": feats}))
    return root


def test_enrolled_breaks_are_reported_without_blocking_wave_1(tmp_path):
    # Core Mod loses its core feature's ID: ok -> broken. Side Mod goes ok -> partly (one of three off).
    root = _mods_db(tmp_path, [1, 2, 3], [2, 3])
    assert pd.enrolled_breaks(root, "1.0.0.1", "1.0.0.2") == ["Core Mod"]
    # Broken enrolled mods are reported in the PR and prioritized first in Wave 2 without holding back Wave 1.
    got = pd.wave1_blockers(_analysis(), 4899, 4100, True, None, True, enrolled_broken=["Core Mod"])
    assert got == []
    # a mod that was broken already doesn't appear in enrolled_breaks, and nothing broken means empty
    (tmp_path / "b").mkdir()
    assert pd.enrolled_breaks(_mods_db(tmp_path / "b", [2, 3], [3]), "1.0.0.1", "1.0.0.2") == []
    (tmp_path / "c").mkdir()
    assert pd.enrolled_breaks(_mods_db(tmp_path / "c", [1, 2, 3], [1, 2, 3]), "1.0.0.1", "1.0.0.2") == []
    # Side Mod partly (one of three off) -> broken (all off) is still detected by enrolled_breaks
    (tmp_path / "d").mkdir()
    assert pd.enrolled_breaks(_mods_db(tmp_path / "d", [1, 3], [1]), "1.0.0.1", "1.0.0.2") == ["Side Mod"]
    assert pd.enrolled_breaks(root, None, "1.0.0.2") == [] and pd.enrolled_breaks(root, "9.9", "1.0.0.2") == []
    assert pd.wave1_blockers(_analysis(), 4899, 4100, True, None, True) == []


def test_start_auto_repair_hook_passes_automation_flags_and_prefers_wmi_on_windows(tmp_path, monkeypatch):
    (tmp_path / "tools").mkdir()
    (tmp_path / "tools" / "auto-repair-ai.ps1").write_text("")
    monkeypatch.delenv("CDAL_AUTO_REPAIR_AI", raising=False)
    monkeypatch.setenv("CDAL_REPAIR_AUTO_MERGE", "1")
    monkeypatch.setenv("CDAL_REPAIR_ALL_TIERS", "1")
    args = (tmp_path, tmp_path / "q.json", "1.0.0.4084", "1.0.0.4014", "repair/1.0.0.4084",
            "https://x/728", tmp_path / "n.exe", tmp_path / "o.exe", tmp_path)
    # On Windows, WMI Win32_Process.Create is tried FIRST so nested Task Scheduler Job Objects cannot kill it (PF-165).
    wmi = []
    real_wmi = pd._launch_hook_via_wmi
    monkeypatch.setattr(pd.os, "name", "nt")
    monkeypatch.setattr(pd, "_launch_hook_via_wmi", lambda cmd, hv, log, repo, sd, b: wmi.append((hv, b)) or True)
    popen_calls = []
    monkeypatch.setattr(pd.subprocess, "Popen", lambda cmd, **kw: popen_calls.append(dict(kw["env"])))
    assert pd.start_auto_repair_hook(*args)
    assert len(wmi) == 1 and "CDAL_REPAIR_AUTO_MERGE" not in wmi[-1][0] and "CDAL_REPAIR_ALL_TIERS" not in wmi[-1][0]
    assert not popen_calls
    assert pd.start_auto_repair_hook(*args, auto_merge=True, all_tiers=True)
    assert len(wmi) == 2 and wmi[-1][0]["CDAL_REPAIR_AUTO_MERGE"] == "1" and wmi[-1][0]["CDAL_REPAIR_ALL_TIERS"] == "1"
    assert not popen_calls
    # If WMI fails, start_auto_repair_hook falls back to Popen (with env scrubbed cleanly).
    monkeypatch.setattr(pd, "_launch_hook_via_wmi", lambda *a: False)
    assert pd.start_auto_repair_hook(*args)
    assert len(popen_calls) == 1 and "CDAL_REPAIR_AUTO_MERGE" not in popen_calls[-1]
    assert pd.start_auto_repair_hook(*args, auto_merge=True, all_tiers=True)
    assert popen_calls[-1]["CDAL_REPAIR_AUTO_MERGE"] == "1" and popen_calls[-1]["CDAL_REPAIR_ALL_TIERS"] == "1"
    # _launch_hook_via_wmi writes its PowerShell wrapper redirection to a separate launch log and clears stale flags.
    monkeypatch.setattr(pd.subprocess, "run", lambda *a, **kw: type("R", (), {"returncode": 0})())
    assert real_wmi(["powershell.exe"], {"CDAL_BUILD": "1.0.0.4084"},
                    tmp_path / "auto-repair-ai-1.0.0.4084.log", tmp_path, tmp_path, "1.0.0.4084")
    ps_text = (tmp_path / "auto-repair-launch-1.0.0.4084.ps1").read_text(encoding="utf-8")
    assert "auto-repair-launch-1.0.0.4084.log" in ps_text and "auto-repair-ai-1.0.0.4084.log" not in ps_text
    assert "Remove-Item Env:CDAL_PREVIEW_DIR" in ps_text


def test_check_game_preserves_verify_log_and_tail_on_failure(tmp_path, monkeypatch):
    run = pd.Run(pd.Options(keep_mods=True, no_progress_window=True))
    run.build = "1.0.0.4090"
    run.state = tmp_path / "state"
    run.dumps = tmp_path / "dumps"
    run.logs = tmp_path / "wt" / "logs"
    run.wt = tmp_path / "wt"
    run.logs.mkdir(parents=True)
    run.dumps.mkdir(parents=True)
    exe = tmp_path / "CrimsonDesert.exe"
    exe.write_bytes(b"MZ")

    class FakeGame:
        pid = 1234
        def alive(self): return True
        def header(self): return True
        def close(self): pass

    class FakeProc:
        returncode = 1
        def poll(self): return 1
        def kill(self): pass

    monkeypatch.setattr(pd.os, "name", "nt")
    monkeypatch.setattr(pd.os, "startfile", lambda *a: None, raising=False)
    monkeypatch.setattr(pd.Game, "require_stopped", staticmethod(lambda: None))
    monkeypatch.setattr(pd.Game, "find", staticmethod(lambda: FakeGame()))
    monkeypatch.setattr(pd, "watch_game", lambda *a: None)
    monkeypatch.setattr(pd, "restore_mods", lambda *a: None)
    monkeypatch.setattr(run, "dumper", lambda: tmp_path / "cdal-dump.exe")

    def fake_popen(cmd, stdout=None, **kw):
        stdout.write("line 1\ncdal-dump: OpenProcess failed (Access is denied)\n")
        stdout.flush()
        return FakeProc()

    monkeypatch.setattr(pd.subprocess, "Popen", fake_popen)
    res = run.check_game(exe, tmp_path)
    kept = run.state / "verify-1.0.0.4090.log"
    assert kept.is_file()
    assert "OpenProcess failed (Access is denied)" in res["failed"]
    assert str(kept) in res["failed"]


def test_the_finished_detail_names_both_waves():
    queue = [{"tier": 0}] * 117 + [{"tier": 1}] * 600 + [{"tier": 2}] * 627
    d = pd.finished_detail(False, False, [], "https://x/pull/555", 3555, 4899, queue, "https://x/pull/556")
    assert d == ("Wave 1 open (3,555 / 4,899): https://x/pull/555. Merge it when you're happy with it. Wave 2 repairs "
                 "pending for 1,344 IDs (Tier 0: 117, Tier 1: 600): https://x/pull/556.")
    d = pd.finished_detail(True, True, [], "u", 3555, 4899, [], None)
    assert d.startswith("Wave 1 merged (3,555 / 4,899).") and "Wave 2" not in d
    d = pd.finished_detail(False, True, ["enrolled mod broken: Crimson FastLoad"], "u", 3555, 4899, [], None)
    assert "not merged by itself: enrolled mod broken: Crimson FastLoad" in d


def test_repairs_fields_are_added_only_while_wave_2_is_open():
    queue = [{"tier": 0}, {"tier": 1}, {"tier": 1}, {"tier": 2}]
    assert pd.repairs_fields(1344, queue, "https://x/pull/556") == {"repairs_open": True, "quarantined": 1344,
                                                                     "tier0": 1, "tier1": 2}
    assert pd.repairs_fields(0, queue, "https://x/pull/556") == {}
    assert pd.repairs_fields(12, queue, None) == {}
    # patch-day-result.json takes them as additive fields; its states are unchanged
    doc = pd.write_result(__import__("pathlib").Path(__import__("tempfile").mkdtemp()) / "r.json", state="pr-open",
                          **pd.repairs_fields(5, queue, "u"))
    assert doc["state"] == "pr-open" and doc["repairs_open"] is True and doc["tier0"] == 1


def test_publish_status_passes_the_repairs_fields(monkeypatch, tmp_path):
    (tmp_path / "tools").mkdir()
    (tmp_path / "tools" / "patch-status.ps1").write_text("")
    seen = {}
    monkeypatch.setattr(pd.os, "name", "nt")
    monkeypatch.setattr(pd.subprocess, "run", lambda cmd, **kw: seen.update(kw["env"]) or
                        type("R", (), {"stdout": "", "returncode": 0})())
    run = pd.Run.__new__(pd.Run)
    run.repo, run.build, run.steam_build = tmp_path, "1.0.0.3840", "1"
    run.publish_status("finished", "Wave 1 merged", {"repairs_open": True, "quarantined": 3, "tier0": 1, "tier1": 2})
    assert json.loads(seen["CDAL_REPAIRS"])["quarantined"] == 3 and seen["CDAL_STATE"] == "finished"
    run.publish_status("running")
    assert seen["CDAL_REPAIRS"] == "{}"
    text = (pd.REPO / "tools" / "patch-status.ps1").read_text(encoding="utf-8")
    assert "[string]$Repairs" in text and '$fields["repairs_open"] = $true' in text
    assert "[string]$Progress" in text and '$fields["progress"] = $progObj' in text
    # The watcher must not publish a second, possibly stale "finished" over this report.
    assert 'Publish-Status "finished"' not in (pd.REPO / "tools" / "patch-watch.ps1").read_text(encoding="utf-8")


def test_wave1_progress_and_retention_across_later_status(monkeypatch, tmp_path):
    root = _mods_db(tmp_path, [1, 2, 3], [2, 3])
    bpath = root / "builds" / "1.0.0.2.json"
    bdoc = json.loads(bpath.read_text(encoding="utf-8"))
    bdoc["quarantined"] = {"1": "no signature matches on this build"}
    bpath.write_text(json.dumps(bdoc), encoding="utf-8")
    prog = pd.wave1_progress(root, "1.0.0.2", "analyzed")
    assert prog == {"stage": "analyzed", "resolved": 2, "total": 3, "quarantined": 1,
                    "mods": {"core-mod": "broken", "side-mod": "ok"}}
    assert pd.wave1_progress(root, "1.0.0.2", "unknown") == {}
    # publish_progress stores _progress so a later failed/finished publish keeps the public Wave 1 snapshot.
    (tmp_path / "tools").mkdir()
    (tmp_path / "tools" / "patch-status.ps1").write_text("")
    seen = []
    monkeypatch.setattr(pd.os, "name", "nt")
    monkeypatch.setattr(pd.subprocess, "run", lambda cmd, **kw: seen.append(dict(kw["env"])) or
                        type("R", (), {"stdout": "", "returncode": 0})())
    run = pd.Run.__new__(pd.Run)
    run.repo, run.build, run.steam_build, run.result = tmp_path, "1.0.0.2", "1", {"published": True}
    run.publish_progress(root, "1.0.0.2", "analyzed")
    run.publish_status("failed", "private internal error")
    assert len(seen) == 2
    assert json.loads(seen[0]["CDAL_PROGRESS"]) == prog
    assert json.loads(seen[1]["CDAL_PROGRESS"]) == prog and seen[1]["CDAL_STATE"] == "failed"


def test_enrolled_missing_quick_scan_orders_broken_and_core_first(tmp_path):
    root = _mods_db(tmp_path, [1, 2, 3], [3])
    hits, total = pd.enrolled_missing(root, "1.0.0.2", "1.0.0.1")
    assert total == 2
    assert [h["name"] for h in hits] == ["Core Mod", "Side Mod"]
    assert hits[0]["status"] == "broken" and hits[0]["before"] == "ok"
    assert hits[0]["missing"] == [{"id": 1, "name": "T::F1", "core": True}, {"id": 2, "name": "T::F2", "core": False}]
    assert hits[1]["status"] == "partly" and hits[1]["missing"] == [{"id": 2, "name": "T::F2", "core": False}]
    lines = pd.format_enrolled_quick_scan(hits, total)
    assert lines[0].startswith("Quick scan: enrolled mods missing IDs before auto-repair")
    assert "Core Mod (broken, was ok): 1 T::F1 [core], 2 T::F2" in lines[1]
    assert "Side Mod (partly, was ok): 2 T::F2" in lines[2]

    (tmp_path / "clean").mkdir()
    clean = _mods_db(tmp_path / "clean", [1, 2, 3], [1, 2, 3])
    chits, ctotal = pd.enrolled_missing(clean, "1.0.0.2", "1.0.0.1")
    assert chits == [] and ctotal == 2
    assert pd.format_enrolled_quick_scan(chits, ctotal) == ["Quick scan: all enrolled mods resolved cleanly."]
    assert pd.format_enrolled_quick_scan([], 0) == []


def test_wave1_and_wave2_bodies_note_enrolled_first_tier0():
    queue = [
        {"id": 40, "name": "Mod::Core", "tier": 0, "users": ["enrolled: FastLoad"], "enrolled_mods": ["FastLoad"],
         "enrolled_core": True, "nexus_mods": 0, "why": ["broken"], "suggestion": None},
        {"id": 10, "name": "Bsx::Only", "tier": 0, "users": ["BSX"], "nexus_mods": 0, "why": ["broken"],
         "suggestion": None},
    ]
    b1 = pd.wave1_body("1.0.0.3850", _analysis(queue=queue), 4100, 4899, "the exe on disk", "ok", "ok",
                       [], False, None, "r.md")
    assert "Enrolled mods come first (1 IDs, core features first), before BSX-only IDs (1 IDs)." in b1
    b2 = pd.wave2_body("1.0.0.3850", queue, "https://x/pull/1", "repair-queue-1.0.0.3850.json")
    assert "Tier 0 starts with 1 enrolled-mod IDs (core features first), before 1 BSX-only IDs." in b2


# --- The Ghidra import (PF-100) ------------------------------------------------------------------------------

def _ghidra_run(tmp_path, monkeypatch, **opts):
    (tmp_path / "tools" / "ghidra").mkdir(parents=True)
    (tmp_path / "tools" / "ghidra" / "import-build.ps1").write_text("")
    (tmp_path / "dumps").mkdir()
    (tmp_path / "dumps" / "1.0.0.9.exe").write_bytes(b"MZ")
    r = pd.Run(pd.Options(repo=str(tmp_path), state_dir=tmp_path / "state", **opts))
    r.build = "1.0.0.9"
    started, said = [], []
    monkeypatch.setattr(pd.os, "name", "nt")
    monkeypatch.setattr(pd.subprocess, "run", lambda *a, **k: pytest.fail("the Ghidra launcher must not be waited on"))
    monkeypatch.setattr(pd.subprocess, "Popen", lambda a, **k: started.append((a, k)))
    monkeypatch.setattr(r, "say", said.append)
    r.start_ghidra("1.0.0.8")
    return started, said


def test_patch_day_starts_no_ghidra_import_by_default(tmp_path, monkeypatch):
    started, said = _ghidra_run(tmp_path, monkeypatch)
    assert not started and not said


def test_no_ghidra_wins_over_ghidra(tmp_path, monkeypatch):
    started, _ = _ghidra_run(tmp_path, monkeypatch, ghidra=True, no_ghidra=True)
    assert not started


def test_the_ghidra_launcher_is_detached_with_no_pipes(tmp_path, monkeypatch):
    """A captured pipe kept 1.0.0.3999's patch day waiting on the hidden import for hours (PF-100)."""
    started, said = _ghidra_run(tmp_path, monkeypatch, ghidra=True)
    (argv, kw), = started
    assert "-Background" in argv and argv[argv.index("-VersionTrackFrom") + 1] == "1.0.0.8"
    assert all(kw[k] is pd.subprocess.DEVNULL for k in ("stdin", "stdout", "stderr")) and kw["close_fds"]
    assert "import-1.0.0.9.log" in said[0]


def test_the_ghidra_switch_reaches_the_options(monkeypatch):
    seen = {}
    monkeypatch.setattr(pd.Run, "main", lambda self: seen.update(vars(self.o)) or 0)
    assert cli.main(["patch-day", "--ghidra"]) == 0
    assert (seen["ghidra"], seen["no_ghidra"]) == (True, False)


def test_preview_needs_opt_ins_and_the_builtin_worker(tmp_path, monkeypatch):
    from pathlib import Path
    from cdal_tools import patch_preview

    root = tmp_path / "repo"
    (root / "tools").mkdir(parents=True)
    for suffix in ("ps1", "py"):
        (root / "tools" / f"auto-repair-ai.{suffix}").touch()
    opts = pd.Options(repo=root, state_dir=tmp_path)
    run = pd.Run(opts)
    run.build = "b1"
    monkeypatch.setattr(run, "say", lambda msg: None)
    monkeypatch.delenv("CDAL_AUTO_REPAIR_AI", raising=False)
    launches = []
    monkeypatch.setattr(patch_preview.subprocess, "Popen", lambda *a, **k: launches.append((a, k)))
    queue = tmp_path / "queue.json"
    queue.write_text(json.dumps({"build": "b1", "previous_build": "b0", "queue": [{"tier": 0}]}))
    img = tmp_path / "new.exe"
    img.write_bytes(b"fixture")
    args = (run, "f" * 40, "build/b1", queue, "b0", img, img)
    for key in ("auto_merge", "auto_repair_ai", "research_during_ci"):
        assert patch_preview.start_preview(*args) is None
        setattr(opts, key, True)
    monkeypatch.setenv("CDAL_AUTO_REPAIR_AI", "custom")
    assert patch_preview.start_preview(*args) is None
    monkeypatch.delenv("CDAL_AUTO_REPAIR_AI")
    assert not launches
    token = patch_preview.start_preview(*args)
    assert token and len(launches) == 1
    assert "--preview-only" in launches[0][0][0] and token in launches[0][0][0]
    assert "--enrolled-only" not in launches[0][0][0]
    assert launches[0][1]["close_fds"]
    assert json.loads((Path(token) / "request.json").read_text())["inputs"]["new_image"] == patch_preview.digest(img)
    # When the tier 0 queue includes enrolled-mod IDs, CI research targets enrolled mods first.
    queue.write_text(json.dumps({"build": "b1", "previous_build": "b0",
                                 "queue": [{"tier": 0, "enrolled_mods": ["Core Mod"]}]}))
    token2 = patch_preview.start_preview(*args)
    assert token2 and len(launches) == 2
    assert "--enrolled-only" in launches[1][0][0]


@pytest.mark.parametrize("old_adapter,new_adapter,expected", [(True, False, ["Core Mod"]), (True, True, []),
                                                            (False, False, [])])
def test_fastload_adapter_regression_and_repair(tmp_path, old_adapter, new_adapter, expected):
    # #640 and #650. F1 is served by an adapter on the old build, then withheld until its target is repaired.
    root = _mods_db(tmp_path, [2, 3], [2, 3] if new_adapter else [2])
    (root / "mods/side-mod.json").unlink()  # isolate the adapted feature
    for name, enabled in (("1.0.0.1", old_adapter), ("1.0.0.2", new_adapter)):
        if enabled:
            path = root / "builds" / f"{name}.json"
            doc = json.loads(path.read_text())
            doc["adapters"] = {"1": {"target": 3, "kind": "return_address_map"}}
            path.write_text(json.dumps(doc))
    transitions = pd.enrolled_transitions(root, "1.0.0.1", "1.0.0.2")
    assert pd.newly_broken(transitions) == expected
    hits, _ = pd.enrolled_missing(root, "1.0.0.2", "1.0.0.1")
    if expected:
        assert hits[0]["before"] == "ok" and hits[0]["name"] == "Core Mod"
        body = pd.wave1_body("x", {}, 1, 2, "disk", "verified", "", [], False, None, "r.md", transitions)
        assert "Core Mod: ok -> broken" in body
    elif new_adapter:
        assert not hits


def test_replacement_group_requires_all_helpers(tmp_path, monkeypatch):
    from cdal_tools import sourcedb
    monkeypatch.setattr(sourcedb, "replaced_pairs", lambda db: {"T::F1": ("T::F2", "T::F3")})
    for vals, expected in (([2, 3], []), ([2], ["Core Mod"])):
        root = _mods_db(tmp_path / str(len(vals)), [1], vals)
        path = root / "mods/core-mod.json"
        doc = json.loads(path.read_text())
        doc["features"] = [{"name": "Load", "core": True, "ids": ["T::F1", "T::F2", "T::F3"]}]
        path.write_text(json.dumps(doc))
        assert pd.enrolled_breaks(root, "1.0.0.1", "1.0.0.2") == expected


def test_launch_progress_window_prefers_wmi_on_windows_and_falls_back(tmp_path, monkeypatch):
    app = tmp_path / "tools" / "patch-progress.pyw"
    app.parent.mkdir(parents=True)
    app.write_text("# stub\n", encoding="utf-8")
    calls = []

    def fake_popen(cmd, **kw):
        calls.append(("popen", cmd, kw.get("creationflags", 0)))
        if len(calls) == 1:
            raise PermissionError("job object refuses breakaway")

    wmi_calls = []

    def fake_wmi(exe, script, repo):
        wmi_calls.append((exe, script, repo))
        return len(wmi_calls) == 1

    monkeypatch.setattr(pd.subprocess, "Popen", fake_popen)
    monkeypatch.setattr(pd, "_launch_progress_via_wmi", fake_wmi)
    monkeypatch.setattr(pd.os, "name", "nt")
    # First attempt: WMI succeeds without calling Popen.
    assert pd.launch_progress_window(tmp_path, tmp_path / "python.exe", say=lambda *_: None) is True
    assert len(wmi_calls) == 1 and wmi_calls[0][1] == app and not calls
    # Second attempt: WMI returns False -> falls back to Popen breakaway, then plain Popen on PermissionError.
    assert pd.launch_progress_window(tmp_path, tmp_path / "python.exe", say=lambda *_: None) is True
    assert len(wmi_calls) == 2 and len(calls) == 2


def test_patch_watch_keeps_progress_window_on_noask():
    text = (pd.REPO / "tools" / "patch-watch.ps1").read_text(encoding="utf-8")
    assert "[switch]$NoProgressWindow" in text
    assert "if ($NoProgressWindow -or $resume)" in text
    assert "if ($NoAsk -or $resume) { $options += \" -NoProgressWindow\" }" not in text
