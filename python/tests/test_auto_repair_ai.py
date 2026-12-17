"""tools/auto-repair-ai.py, patch day's unattended AI repairs: the queue it keeps, its batches, and the gate that
checks each batch, with a fake `claude` and the pack fixture's two builds (no game exe, no network, no API)."""

import importlib.util
import json
import os
import re
import subprocess
import sys
import textwrap
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / "tools" / "auto-repair-ai.py"
if not SCRIPT.exists():
    pytest.skip("work repository only", allow_module_level=True)

from cdal_tools import fixture, sourcedb  # noqa: E402

OLD, NEW = "1.0.0.1", "1.0.0.2"


def load_runner():
    spec = importlib.util.spec_from_file_location("auto_repair_ai", SCRIPT)
    mod = importlib.util.module_from_spec(spec)
    sys.modules["auto_repair_ai"] = mod  # dataclasses look their module up
    spec.loader.exec_module(mod)
    return mod


ar = load_runner()


def test_wave_two_keeps_raw_slot_hits_only_as_evidence(tmp_path, fixture_exe):
    root = tmp_path / "db"
    fixture.write_source_db(root)
    report = ar.resolve_values(root, fixture_exe, None)
    assert report["meta"]["ids"]["24"]["values"] == {"0": "0x2548"}
    assert "24" not in report["values"]
    assert report["values"]["25"] == "0x1200"  # function, not a vtable


# --- Queue and batches (no images needed) -------------------------------------------------------------------

def mini_db(tmp_path, quarantined, values=None, prev_values=None, names=None):
    db = tmp_path / "db"
    (db / "symbols").mkdir(parents=True)
    (db / "builds").mkdir()
    names = names or {}
    syms = [{"id": i, "name": names.get(i, f"Class{i % 3}::Func{i}"), "kind": "function",
             "signatures": [{"pattern": "90 90", "ops": []}]} for i in range(1, 13)]
    syms[11]["retired"] = True
    (db / "symbols" / "a.json").write_text(json.dumps({"symbols": syms[:6]}))
    (db / "symbols" / "b.json").write_text(json.dumps({"symbols": syms[6:]}))
    for b, ts, vals, q in ((OLD, "0x10", prev_values or {}, {}), (NEW, "0x20", values or {}, quarantined)):
        (db / "builds" / f"{b}.json").write_text(json.dumps({
            "build": b, "pe_timestamp": ts, "size_of_image": "0x1000",
            "values": {str(k): {"value": hex(v)} for k, v in vals.items()}, "quarantined": q}))
    return sourcedb.load(db)


def test_queue_filtering(tmp_path):
    q = {"1": "no signature matches on this build", "2": "changed meaning on 1.0.0.2: gone",
         "3": "removed on 1.0.0.2: inlined", "4": "held until BSX is updated", "5": "flagged by the audit: x",
         "6": "no signature matches on this build"}
    db = mini_db(tmp_path, q, values={7: 0x100}, prev_values={7: 0x90, 8: 0x91, 12: 0x92})
    build = next(b for b in db.builds if b.build == NEW)
    queue = [{"id": i, "tier": t, "nexus_mods": n} for i, t, n in
             ((1, 0, 0), (2, 0, 0), (3, 1, 4), (4, 1, 2), (5, 1, 9), (6, 2, 0), (7, 1, 1), (8, 1, 3), (12, 0, 0))]
    said = []
    got = ar.eligible(queue, db, build, 1, said.append)
    assert [g["id"] for g in got] == [1, 5, 8]       # 2-4 classified, 6 tier 2, 7 has a value, 12 retired
    assert "3 classified (2, 3, 4)" in said[0] and "1 above tier 1" in said[0] and "1 has a value" in said[0]
    assert [g["id"] for g in ar.eligible(queue, db, build, 2, said.append)] == [1, 5, 6, 8]
    assert [g["id"] for g in ar.eligible(queue, db, build, 0, said.append)] == [1]
    assert got[0]["file"] == "a.json" and got[2]["file"] == "b.json"


def test_a_queue_is_built_from_the_build_file_when_there_is_none(tmp_path):
    q = {"1": "no signature matches on this build", "2": "changed meaning on 1.0.0.2: gone"}
    db = mini_db(tmp_path, q, values={7: 0x100}, prev_values={7: 0x90, 8: 0x91, 12: 0x92})
    b = {x.build: x for x in db.builds}
    said = []
    queue = ar.synthesize_queue(db, b[NEW], b[OLD], said.append)
    assert sorted(x["id"] for x in queue) == [1, 8]   # 8: a value on the previous build and none now; 12 retired
    assert "1 changed-meaning (2)" in said[0]
    assert {x["id"]: x["old_value"] for x in queue}[8] == "0x91"


def test_batches_follow_tiers_and_keep_classes_together():
    items = ([{"id": i, "name": f"Big::F{i}", "file": "x.json", "tier": 1, "nexus_mods": 1} for i in range(1, 8)]
             + [{"id": 20 + i, "name": f"Hot::F{i}", "file": "y.json", "tier": 1, "nexus_mods": 9} for i in range(3)]
             + [{"id": 40, "name": "Zero::F", "file": "z.json", "tier": 0, "nexus_mods": 0},
                {"id": 41, "name": "Two::F", "file": "z.json", "tier": 2, "nexus_mods": 0}])
    b = ar.plan_batches(items, 4)
    assert [(x["tier"], [q["id"] for q in x["items"]]) for x in b] == [
        (0, [40]), (1, [20, 21, 22]), (1, [1, 2, 3, 4]), (1, [5, 6, 7]), (2, [41])]
    assert [x["n"] for x in b] == [1, 2, 3, 4, 5]
    assert set(ar.manifest(b[1])[0]) == {"id", "name", "kind", "tier", "users", "nexus_mods", "file", "old_value",
                                         "why", "suggestion"}


def test_tier0_batches_put_enrolled_mods_before_bsx_only_without_mixing():
    items = [
        {"id": 10, "name": "A::Bsx1", "file": "a.json", "tier": 0, "users": ["BSX"], "nexus_mods": 0},
        {"id": 20, "name": "B::EnrolledSide", "file": "b.json", "tier": 0, "users": ["enrolled: Beta"],
         "enrolled_mods": ["Beta"], "nexus_mods": 0},
        {"id": 30, "name": "A::EnrolledCore", "file": "a.json", "tier": 0, "users": ["enrolled: Alpha", "BSX"],
         "enrolled_mods": ["Alpha"], "enrolled_core": True, "nexus_mods": 0},
        {"id": 40, "name": "C::Bsx2", "file": "c.json", "tier": 0, "users": ["BSX"], "nexus_mods": 0},
    ]
    b = ar.plan_batches(items, 4)
    # Enrolled IDs (core first: 30, then non-core: 20) pack into enrolled batches strictly ahead of BSX-only (10, 40)
    assert [(x["tier"], x["enrolled"], [q["id"] for q in x["items"]]) for x in b] == [
        (0, True, [30, 20]),
        (0, False, [10, 40]),
    ]
    b1 = ar.plan_batches(items, 1)
    assert [(x["tier"], x["enrolled"], [q["id"] for q in x["items"]]) for x in b1] == [
        (0, True, [30]),
        (0, True, [20]),
        (0, False, [10]),
        (0, False, [40]),
    ]


def test_enrolled_only_filters_and_promotes_enrolled_mods(tmp_path):
    db_root = tmp_path / "db"
    (db_root / "mods").mkdir(parents=True)
    db = mini_db(tmp_path, {str(i): "no signature matches on this build" for i in range(1, 6)})
    (db_root / "mods" / "m.json").write_text(json.dumps({
        "name": "Enrolled Mod", "author": "a", "features": [{"name": "Main", "core": True, "ids": ["Class2::Func2"]}]
    }), encoding="utf-8")
    db = sourcedb.load(db_root)
    build = next(b for b in db.builds if b.build == NEW)
    # ID 2 was in tier 1 in the saved queue, but db/mods now lists Class2::Func2: promoted to tier 0 enrolled
    queue = [
        {"id": 1, "tier": 0, "users": ["BSX"], "nexus_mods": 0},
        {"id": 2, "tier": 1, "users": [], "nexus_mods": 4},
        {"id": 3, "tier": 1, "users": [], "nexus_mods": 2},
    ]
    said = []
    got = ar.eligible(queue, db, build, 0, said.append)
    assert [(g["id"], g["tier"], g.get("enrolled_core", False)) for g in got] == [(1, 0, False), (2, 0, True)]
    assert got[1]["users"] == ["enrolled: Enrolled Mod"]
    only = ar.eligible(queue, db, build, 2, said.append, enrolled_only=True)
    assert [g["id"] for g in only] == [2]
    assert "2 not used by an enrolled mod" in said[-1]


def test_claude_output_is_read_for_limits():
    p = ar.Claude._parse
    ok = p(0, json.dumps({"type": "result", "subtype": "success", "result": "done", "session_id": "s1"}), "")
    assert ok.limit is None and ok.session == "s1"
    assert p(1, "", "Claude AI usage limit reached|1764270000").limit.startswith("usage or rate limit")
    assert p(0, json.dumps({"subtype": "success", "is_error": True, "result": "API Error: 429 rate_limit_error"}),
             "").limit.startswith("usage or rate limit")
    turns = p(1, json.dumps({"subtype": "error_max_turns", "is_error": True, "result": ""}), "")
    assert turns.limit is None                      # out of turns: the gate decides
    assert p(2, "", "something else broke").limit.startswith("claude failed")


def test_pushes_go_only_to_the_work_repository():
    assert ar.push_url_ok("https://github.com/cdal-dev/CDAL-dev")
    assert ar.push_url_ok("https://github.com/cdal-dev/CDAL-dev.git")
    assert not ar.push_url_ok("https://github.com/cdal-dev/CDAL")
    assert not ar.push_url_ok("https://github.com/someone/CDAL-dev")
    assert ar.push_url_ok("/tmp/remote.git")
    assert ar.gh_slug("https://github.com/cdal-dev/CDAL-dev.git") == "cdal-dev/CDAL-dev"


# --- The whole run, with the pack fixture's builds ----------------------------------------------------------

FAKE = textwrap.dedent('''
    import json, os, re, sys
    from pathlib import Path
    if "--help" in sys.argv:
        print("Usage: claude -p --output-format --permission-mode --add-dir --model --resume")
        sys.exit(0)
    prompt = sys.stdin.read()
    state = Path(os.environ["FAKE_STATE"])
    calls = json.loads(state.read_text()) if state.exists() else []
    calls.append({"argv": sys.argv[1:], "prompt": prompt[:200]})
    state.write_text(json.dumps(calls))
    mode = os.environ["FAKE_MODE"].split(",")[min(len(calls) - 1, len(os.environ["FAKE_MODE"].split(",")) - 1)]
    if mode == "limit":
        print("Claude AI usage limit reached|1764270000", file=sys.stderr)
        sys.exit(1)
    m = re.search(r"is (\\S+manifest\\.json)", prompt)
    if m:
        state.with_suffix(".manifest").write_text(m.group(1))
    man = json.loads(Path(state.with_suffix(".manifest").read_text()).read_text())
    db = Path("db")
    bf = db / "builds" / "1.0.0.2.json"
    doc = json.loads(bf.read_text())
    truth = json.loads(os.environ["FAKE_TRUTH"])
    def store(sid, v):
        doc["values"][str(sid)] = {"value": v, "status": "resolved"}
        doc["quarantined"].pop(str(sid), None)
    for q in man:
        sid = str(q["id"])
        if mode in ("good", "guard", "regress", "fixguard") and truth.get(sid):
            store(sid, truth[sid])
        elif mode == "wrong" and truth.get(sid):
            store(sid, "0x1234")
        elif mode in ("good", "guard", "fixguard") and sid in truth:
            doc["quarantined"][sid] = "removed on 1.0.0.2: the function is gone"
    bf.write_text(json.dumps(doc, indent=2))
    sf = db / "symbols" / "pack.json"
    syms = json.loads(sf.read_text())
    ids = {int(q["id"]) for q in man}
    for s in syms["symbols"]:
        if mode == "fixguard":
            s["signatures"] = [g for g in s["signatures"] if g.get("source") != "BADGUARD"]
        if mode == "guard" and s["id"] in ids:
            s["signatures"].append(dict(s["signatures"][0], source="BADGUARD"))
        if mode == "regress" and s["id"] == min(ids):
            # a second signature that finds another place on the previous build only
            s["signatures"].append({"pattern": "48 89 5C 24 ?? 57 48 83 EC ?? 8B F9", "ops": ["add 0xc"]})
    sf.write_text(json.dumps(syms, indent=2))
    if mode == "forbidden":
        Path("README.md").write_text("changed")
    print(json.dumps({"type": "result", "subtype": "success", "is_error": False, "result": "ok",
                      "session_id": "sess-%d" % len(calls),
                      "total_cost_usd": 0.01 * (2 if os.environ.get("FAKE_CUMULATIVE") and "--resume" in sys.argv else 1)}))
''')


def sh(cwd, *args):
    return subprocess.run(["git", "-C", str(cwd), *args], check=True, capture_output=True, text=True).stdout


@pytest.fixture
def repo(tmp_path, monkeypatch, pack_images):
    pytest.importorskip("capstone")
    pytest.importorskip("numpy")
    remote = tmp_path / "remote.git"
    sh(tmp_path, "init", "--quiet", "--bare", "-b", "main", str(remote))
    work = tmp_path / "work"
    sh(tmp_path, "clone", "--quiet", str(remote), str(work))
    for k, v in (("user.name", "Test"), ("user.email", "test@example.invalid"), ("commit.gpgsign", "false")):
        sh(work, "config", k, v)
    db = work / "db"
    (db / "symbols").mkdir(parents=True)
    (db / "builds").mkdir()
    syms = [{"id": i, "name": n, "kind": k, "signatures": [{"pattern": p, "ops": o}]}
            for i, n, k, p, o, *_ in fixture.PACK_SYMBOLS]
    (db / "symbols" / "pack.json").write_text(json.dumps({"symbols": syms}, indent=2))
    (db / "ids.lock.json").write_text(json.dumps({"ids": {str(i): {"name": n, "kind": k}
                                                          for i, n, k, *_ in fixture.PACK_SYMBOLS}}))
    old = {str(s[0]): {"value": hex(s[6]), "status": "resolved"} for s in fixture.PACK_SYMBOLS}
    new = {str(s[0]): {"value": hex(s[7]), "status": "resolved"} for s in fixture.PACK_SYMBOLS if s[7] is not None}
    quarantined = {}
    for sid in ("1", "2", "6"):               # broken on the new build, the signatures still find them
        del new[sid]
        quarantined[sid] = "no signature matches on this build"
    quarantined["5"] = "no signature matches on this build"       # Pack::Gone: really gone
    quarantined["4"] = "changed meaning on 1.0.0.2: the call moved"  # classified already: skipped
    for b, ts, vals, q in ((OLD, fixture.TIMESTAMP, old, None), (NEW, fixture.PACK_NEW_TIMESTAMP, new, quarantined)):
        doc = {"build": b, "pe_timestamp": f"0x{ts:08X}", "size_of_image": f"0x{fixture.SIZE_OF_IMAGE:X}",
               "values": vals}
        if q:
            doc["quarantined"] = q
        (db / "builds" / f"{b}.json").write_text(json.dumps(doc, indent=2))
    (work / "docs" / "pitfalls").mkdir(parents=True)
    (work / "docs" / "pitfalls" / "README.md").write_text("# Pitfalls\n")
    (work / "docs" / "reference").mkdir()
    (work / "docs" / "reference" / "ids.md").write_bytes(b"# IDs\n")   # a generated file, LF as in the repository
    (work / "README.md").write_text("readme\n")
    sh(work, "add", "-A")
    sh(work, "commit", "--quiet", "-m", "start")
    sh(work, "push", "--quiet", "origin", "main")
    old_image, new_image = pack_images
    (tmp_path / "claude.py").write_text(FAKE)
    truth = {str(s[0]): (hex(s[7]) if s[7] is not None else None) for s in fixture.PACK_SYMBOLS}
    monkeypatch.setenv("FAKE_TRUTH", json.dumps(truth))
    monkeypatch.setenv("FAKE_STATE", str(tmp_path / "calls.json"))
    monkeypatch.setenv("LOCALAPPDATA", str(tmp_path / "local"))
    monkeypatch.setenv("TEMP", str(tmp_path / "temp"))
    (tmp_path / "temp").mkdir()
    for k in ("CDAL_BUILD", "CDAL_REPAIR_QUEUE", "CDAL_PREVIOUS_BUILD", "CDAL_REPAIR_BRANCH", "CDAL_REPAIR_PR",
              "CDAL_NEW_IMAGE", "CDAL_PREVIOUS_IMAGE", "CDAL_REPO", "CDAL_NATIVE_RESOLVER", "CDAL_PREVIEW_DIR",
              "CDAL_REPAIR_ENGINE", "CDAL_REPAIR_MODEL", "CDAL_REPAIR_EFFORT", "CDAL_REPAIR_WORKERS",
              "CDAL_REPAIR_BATCH_SIZE", "CDAL_AGY_BIN", "CDAL_CLAUDE_BIN"):
        monkeypatch.delenv(k, raising=False)
    monkeypatch.setattr(ar, "CHECKS", [("tests", ["-c", GUARD], ".")])
    monkeypatch.setattr(ar, "native_resolver", lambda repo: None)
    return {"work": work, "remote": remote, "old_image": old_image, "new_image": new_image, "tmp": tmp_path}


# Stands in for gen/validate/pytest: fails like test_signature_guards.py would on a flagged signature.
GUARD = ("import pathlib, sys; t = ''.join(p.read_text() for p in pathlib.Path('db/symbols').glob('*.json')); "
         "sys.exit('signature guard: BADGUARD' if 'BADGUARD' in t else 0)")


def run(repo, mode, *extra):
    import os
    os.environ["FAKE_MODE"] = mode
    worker_args = () if ("--workers" in extra or "--preview-only" in extra) else ("--workers", "1")
    return ar.main(["--build", NEW, "--repo", str(repo["work"]), "--new-image", str(repo["new_image"]),
                    "--previous-image", str(repo["old_image"]), "--claude-bin", str(repo["tmp"] / "claude.py"),
                    "--max-tier", "2", *worker_args, *extra])


def remote_log(repo):
    r = subprocess.run(["git", "-C", str(repo["remote"]), "log", "--format=%s", "repair/1.0.0.2"],
                       capture_output=True, text=True)
    return [s for s in r.stdout.splitlines() if s != "start"] if r.returncode == 0 else []


def remote_build(repo):
    return json.loads(sh(repo["remote"], "show", "repair/1.0.0.2:db/builds/1.0.0.2.json"))


def calls(repo):
    p = repo["tmp"] / "calls.json"
    return json.loads(p.read_text()) if p.exists() else []


def test_dry_run_plans_without_claude_or_commits(repo, capsys):
    assert run(repo, "good", "--dry-run", "--batch-size", "2") == 0
    out = capsys.readouterr().out
    assert "4 IDs under review" in out and "in 2 batches of at most 2" in out   # 1, 2, 5, 6; 4 classified
    assert "already classified: 1 changed-meaning (4)" in out
    assert calls(repo) == [] and remote_log(repo) == []
    assert "cdal-auto-repair" not in sh(repo["work"], "worktree", "list")


def test_a_good_batch_is_committed_and_pushed(repo):
    assert run(repo, "good") == 0
    assert remote_log(repo)[0] == "Repair 1.0.0.2 Tier 2 batch 1 (+3 repaired, 1 classified)"
    doc = remote_build(repo)
    assert {k: doc["values"][k]["value"] for k in ("1", "2", "6")} == {"1": "0x1180", "2": "0x1240", "6": "0x2080"}
    # a label Claude is sure of is written; none of 5's signatures resolves, so the gate takes it
    assert doc["quarantined"] == {"4": "changed meaning on 1.0.0.2: the call moved",
                                  "5": "removed on 1.0.0.2: the function is gone"}
    c = calls(repo)
    assert len(c) == 1 and "--permission-mode" in c[0]["argv"] and "--max-turns" in c[0]["argv"]
    assert "Co-Authored-By" not in sh(repo["remote"], "log", "-1", "--format=%B", "repair/1.0.0.2")
    assert "cdal-auto-repair" not in sh(repo["work"], "worktree", "list")   # cleaned up
    assert sh(repo["work"], "status", "--porcelain") == ""                  # the checkout is untouched


def test_no_push_commits_nothing_remote(repo):
    assert run(repo, "good", "--no-push") == 0
    assert remote_log(repo) == []


def test_no_push_keeps_the_commits_on_a_local_branch(repo):
    assert run(repo, "good", "--no-push") == 0
    subject = sh(repo["work"], "log", "-1", "--format=%s", "repair/1.0.0.2").strip()   # a real branch, not detached
    assert subject == "Repair 1.0.0.2 Tier 2 batch 1 (+3 repaired, 1 classified)"
    assert sh(repo["work"], "branch", "--show-current").strip() == "main"             # the checkout is untouched
    assert sh(repo["work"], "status", "--porcelain") == ""
    assert "cdal-auto-repair" not in sh(repo["work"], "worktree", "list")
    text = log_text(repo)
    assert "kept on the local branch repair/1.0.0.2" in text
    assert "Nothing was pushed: the verified commits are on the local branch repair/1.0.0.2" in text
    assert "draft" not in text.split("Auto-Repair AI run on")[-1]                      # no draft-PR line
    assert "Co-Authored-By" not in sh(repo["work"], "log", "-1", "--format=%B", "repair/1.0.0.2")


def test_a_wrong_value_is_retried_once_then_reset(repo):
    assert run(repo, "wrong") == ar.EXIT_FAILED
    assert len(calls(repo)) == 2 and calls(repo)[1]["argv"][-2:] == ["--resume", "sess-1"]
    assert remote_log(repo) == []
    log = (repo["tmp"] / "local" / "CDAL" / "auto-repair-ai-1.0.0.2.log").read_text()
    assert "the gate failed again" in log and "stored 0x1234" in log
    assert f"exit {ar.EXIT_FAILED}: 1 batch(es) run, none committed" in log
    patch = repo["tmp"] / "local" / "CDAL" / "auto-repair-failed-1.0.0.2-batch1.patch"
    assert patch.exists() and '"value": "0x1234"' in patch.read_text()   # the edits are kept for a look


def test_a_retry_that_fixes_the_batch_is_kept(repo):
    assert run(repo, "wrong,good") == 0
    assert remote_log(repo)[0].startswith("Repair 1.0.0.2 Tier 2 batch 1 (+3 repaired")


def test_a_previous_build_regression_is_rejected(repo):
    assert run(repo, "regress") == ar.EXIT_FAILED
    assert remote_log(repo) == []
    log = (repo["tmp"] / "local" / "CDAL" / "auto-repair-ai-1.0.0.2.log").read_text()
    assert "a regression on the previous build" in log


def test_a_forbidden_file_is_rejected(repo):
    assert run(repo, "forbidden") == ar.EXIT_FAILED
    assert remote_log(repo) == []
    assert "changed README.md" in (repo["tmp"] / "local" / "CDAL" / "auto-repair-ai-1.0.0.2.log").read_text()


def test_a_failing_check_is_rejected(repo):
    assert run(repo, "guard") == ar.EXIT_FAILED
    assert remote_log(repo) == []
    assert "signature guard: BADGUARD" in (repo["tmp"] / "local" / "CDAL" / "auto-repair-ai-1.0.0.2.log").read_text()


def test_a_usage_limit_stops_and_keeps_earlier_batches(repo):
    assert run(repo, "good,limit", "--batch-size", "2") == 0
    assert len(remote_log(repo)) == 1 and remote_log(repo)[0].startswith("Repair 1.0.0.2 Tier 2 batch 1")
    assert len(calls(repo)) == 2
    log = (repo["tmp"] / "local" / "CDAL" / "auto-repair-ai-1.0.0.2.log").read_text()
    assert "stopped at batch 2: usage or rate limit" in log


def test_max_batches_caps_the_run(repo):
    assert run(repo, "good", "--batch-size", "2", "--max-batches", "1") == 0
    assert len(calls(repo)) == 1 and len(remote_log(repo)) == 1


def test_a_second_run_is_refused_while_one_holds_the_lock(repo):
    from cdal_tools.patch_day import Lock

    lock = Lock(repo["tmp"] / "local" / "CDAL" / "auto-repair-ai.lock")
    assert lock.acquire("another run")
    try:
        # an OS lock on another open of the file: refused here as it would be in another process
        assert run(repo, "good") == ar.EXIT_BUSY
    finally:
        lock.release()


def test_claude_is_found_where_the_desktop_app_keeps_it(tmp_path, monkeypatch):
    monkeypatch.delenv("CDAL_CLAUDE_BIN", raising=False)
    monkeypatch.setenv("APPDATA", str(tmp_path))
    assert ar.find_bundled_claude() is None
    for v in ("2.1.99", "2.1.325", "2.1.4"):
        d = tmp_path / "Claude" / "claude-code" / v / "abc123"
        d.mkdir(parents=True)
        (d / "claude.exe").write_text("")
    assert ar.find_bundled_claude() == str(tmp_path / "Claude" / "claude-code" / "2.1.325" / "abc123" / "claude.exe")
    monkeypatch.setenv("CDAL_CLAUDE_BIN", str(tmp_path / "Claude" / "claude-code" / "2.1.4" / "abc123" / "claude.exe"))
    assert ar.find_bundled_claude().endswith("2.1.4" + __import__("os").sep + "abc123" + __import__("os").sep + "claude.exe")


def log_text(repo):
    return (repo["tmp"] / "local" / "CDAL" / "auto-repair-ai-1.0.0.2.log").read_text()


def test_an_empty_queue_exits_ok(repo):
    q = repo["tmp"] / "queue.json"
    q.write_text(json.dumps({"queue": []}))
    assert run(repo, "good", "--queue", str(q)) == ar.EXIT_OK
    assert calls(repo) == [] and "nothing to repair" in log_text(repo)


@pytest.mark.parametrize("extra, monkey, says", [
    (("--pytest-python", "/no/such/python"), None, "no Python with pytest"),
    (("--claude-bin", "/no/such/claude"), None, "claude (/no/such/claude) doesn't run"),
    ((), ("PREFLIGHT_MODULES", ("no_such_module_cdal",)), "can't import no_such_module_cdal"),
])
def test_preflight_fails_before_anything_starts(repo, monkeypatch, extra, monkey, says):
    if monkey:
        monkeypatch.setattr(ar, *monkey)
    assert run(repo, "good", *extra) == ar.EXIT_FAILED   # a second --claude-bin overrides run()'s fake one
    log = log_text(repo)
    assert "pre-flight failed, nothing was started" in log and says in log
    assert calls(repo) == [] and "diff-query ready" not in log and "resolving both images" not in log
    assert "cdal-auto-repair" not in sh(repo["work"], "worktree", "list")


def test_an_environment_failure_is_not_retried(repo, monkeypatch):
    # Pre-flight's baseline check runs before any Claude call; simulate an environment failure during batch 1's gate.
    calls_file = str(repo["tmp"] / "calls.json")
    script = (f"import pathlib, sys; "
              f"sys.exit('ModuleNotFoundError: No module named pytest' if pathlib.Path({calls_file!r}).exists() else 0)")
    monkeypatch.setattr(ar, "CHECKS", [("tests", ["-c", script], ".")])
    assert run(repo, "good", "--batch-size", "2") == ar.EXIT_FAILED
    assert len(calls(repo)) == 1                       # no retry, and no second batch
    log = log_text(repo)
    assert "not retried" in log and "stopped at batch 1: the gate could not run here" in log
    assert (repo["tmp"] / "local" / "CDAL" / "auto-repair-failed-1.0.0.2-batch1.patch").exists()


def test_preflight_stops_when_baseline_gate_tests_already_fail(repo, monkeypatch):
    # Put repair/1.0.0.2 behind origin/main and fail the baseline gate check on the unmodified worktree.
    sh(repo["work"], "push", "--quiet", "origin", "HEAD:refs/heads/repair/1.0.0.2")
    (repo["work"] / "README.md").write_text("updated on main\n")
    sh(repo["work"], "add", "README.md")
    sh(repo["work"], "commit", "--quiet", "-m", "advance main")
    sh(repo["work"], "push", "--quiet", "origin", "main")
    monkeypatch.setattr(ar, "CHECKS", [("tests", ["-c", "import sys; sys.exit('FAILED test_build_gates')"], ".")])
    assert run(repo, "good") == ar.EXIT_FAILED
    log = log_text(repo)
    assert "pre-flight failed, nothing was started" in log
    assert "merge main into repair/1.0.0.2 first" in log
    assert "baseline gate tests failed on HEAD" in log and "FAILED test_build_gates" in log
    assert calls(repo) == [] and "diff-query ready" not in log and "resolving both images" not in log
    assert "cdal-auto-repair" not in sh(repo["work"], "worktree", "list")


def test_gen_output_never_counts_against_the_retry(repo, monkeypatch):
    # gen writes generated files (one tracked, rewritten with CRLF; one new); the retry's scope check must not
    # see them, and the passing batch commits them.
    gen = ("import pathlib; d = pathlib.Path('docs/reference'); d.mkdir(parents=True, exist_ok=True); "
           "(d / 'ids.md').write_bytes(b'# IDs\\r\\n'); (d / 'new.md').write_text('generated')")
    monkeypatch.setattr(ar, "CHECKS", [("gen", ["-c", gen], "."), ("tests", ["-c", GUARD], ".")])
    assert run(repo, "guard,fixguard") == ar.EXIT_OK
    assert len(calls(repo)) == 2
    assert "new file docs/reference" not in log_text(repo) and "changed docs/reference" not in log_text(repo)
    assert remote_log(repo)[0].startswith("Repair 1.0.0.2 Tier 2 batch 1 (+3 repaired")
    files = sh(repo["remote"], "show", "--name-only", "--format=", "repair/1.0.0.2").split()
    assert "docs/reference/new.md" in files and "docs/reference/ids.md" not in files   # CRLF only: no change


def test_line_endings_alone_are_not_a_change(tmp_path):
    sh(tmp_path, "init", "--quiet")
    (tmp_path / "a.json").write_bytes(b'{"x": 1}\n')
    (tmp_path / "b.json").write_bytes(b'{"y": 1}\n')
    sh(tmp_path, "add", "-A")
    sh(tmp_path, "-c", "user.name=t", "-c", "user.email=t@example.invalid", "commit", "--quiet", "-m", "i")
    (tmp_path / "a.json").write_bytes(b'{"x": 1}\r\n')
    (tmp_path / "b.json").write_bytes(b'{"y": 2}\n')
    (tmp_path / "c.txt").write_text("new")
    assert ar.changed_paths(tmp_path) == (["b.json"], ["c.txt"])
    assert ar.normalize_eol(tmp_path) == ["a.json"] and (tmp_path / "a.json").read_bytes() == b'{"x": 1}\n'


def test_the_gate_tests_run_in_a_python_with_pytest(monkeypatch):
    py, tried = ar.find_pytest_python(None)
    assert py == [sys.executable] and tried == [sys.executable]
    assert ar.find_pytest_python("/no/such/python") == (None, ["/no/such/python"])
    assert ar.is_env_failure("tests", 1, "E   assert 1 == 2") is False
    assert ar.is_env_failure("tests", 1, "No module named pytest") is True
    assert ar.is_env_failure("tests", 4, "usage error") is True
    assert ar.is_env_failure("validate", 1, "validate: ID 5 has no game_code") is False


# --- Defaults, the tier summary, --min-mods and the cost of a resumed call ---------------------------------

def test_defaults_are_tier_0_parallel_neon_and_overrideable(monkeypatch):
    for k in ("CDAL_REPAIR_ENGINE", "CDAL_REPAIR_MODEL", "CDAL_REPAIR_EFFORT",
              "CDAL_REPAIR_WORKERS", "CDAL_REPAIR_BATCH_SIZE"):
        monkeypatch.delenv(k, raising=False)
    a = ar.parse(["--build", NEW, "--repo", "/tmp"])
    assert (a.engine, a.max_tier, a.enrolled_only, a.workers, a.batch_size, a.min_mods, a.model) == (
        "agy", 0, False, 6, 6, 0, "gemini-4-neon-high")
    assert ar.parse(["--build", NEW, "--repo", "/tmp", "--enrolled-only"]).enrolled_only is True
    serial = ar.parse(["--build", NEW, "--repo", "/tmp", "--workers", "1"])
    assert (serial.engine, serial.workers, serial.model) == ("agy", 1, "gemini-4-neon-xhigh")
    prev = ar.parse(["--build", NEW, "--repo", "/tmp", "--preview-only", "/tmp/prev"])
    assert (prev.workers, prev.batch_size) == (1, 6)
    monkeypatch.setenv("CDAL_REPAIR_WORKERS", "4")
    monkeypatch.setenv("CDAL_REPAIR_BATCH_SIZE", "8")
    env_p = ar.parse(["--build", NEW, "--repo", "/tmp"])
    assert (env_p.workers, env_p.batch_size, env_p.model) == (4, 8, "gemini-4-neon-high")
    monkeypatch.delenv("CDAL_REPAIR_WORKERS")
    monkeypatch.delenv("CDAL_REPAIR_BATCH_SIZE")
    assert ar.parse(["--build", NEW, "--repo", "/tmp", "--workers", "3", "--model", "gemini-4-carbon-high"]).model == "gemini-4-carbon-high"
    c = ar.parse(["--build", NEW, "--repo", "/tmp", "--engine", "claude", "--workers", "1"])
    assert (c.engine, c.workers, c.model) == ("claude", 1, None)
    d = ar.parse(["--build", NEW, "--repo", "/tmp", "--engine", "claude"])
    assert (d.engine, d.workers, d.model) == ("claude", 6, "sonnet")
    assert ar.parse(["--build", NEW, "--repo", "/tmp", "--engine", "claude", "--workers", "3", "--model", "opus"]).model == "opus"
    # Passing --claude-bin explicitly selects claude when --engine and CDAL_REPAIR_ENGINE are unset.
    e = ar.parse(["--build", NEW, "--repo", "/tmp", "--claude-bin", "/tmp/claude.py", "--workers", "1"])
    assert (e.engine, e.model) == ("claude", None)
    monkeypatch.setenv("CDAL_REPAIR_ENGINE", "claude")
    assert ar.parse(["--build", NEW, "--repo", "/tmp"]).engine == "claude"
    with pytest.raises(SystemExit):
        ar.parse(["--build", NEW, "--repo", "/tmp", "--workers", "11"])
    with pytest.raises(SystemExit):
        ar.parse(["--build", NEW, "--repo", "/tmp", "--batch-size", "0"])
    assert "Bash(" + sys.executable + " *)" in ar.CLAUDE_TOOLS
    assert not {"Edit", "Write"} & set(ar.RESEARCH_TOOLS)


def test_agy_output_is_read_for_limits_and_tokens():
    p = ar.Agy._parse
    stream = "\n".join([
        json.dumps({"event": "init", "conversation_id": "conv-1", "init": {"cwd": "/tmp"}}),
        json.dumps({"event": "result", "result": {
            "conversation_id": "conv-1", "status": "SUCCESS", "response": "done",
            "usage": {"input_tokens": 100, "output_tokens": 20, "total_tokens": 120}}}),
    ])
    ok = p(0, stream, "")
    assert ok.limit is None and ok.session == "conv-1" and ok.tokens == 120 and ok.text == "done"
    err = json.dumps({"event": "result", "result": {
        "conversation_id": "conv-2", "status": "ERROR", "response": "", "error": "RESOURCE_EXHAUSTED: quota hit"}})
    assert p(1, err, "").limit.startswith("usage or rate limit")
    assert p(1, "", "429 too many requests").limit.startswith("usage or rate limit")
    assert p(2, "", "something else broke").limit.startswith("agy failed")


def test_agy_is_found_where_the_installer_keeps_it(tmp_path, monkeypatch):
    monkeypatch.delenv("CDAL_AGY_BIN", raising=False)
    monkeypatch.setenv("LOCALAPPDATA", str(tmp_path))
    monkeypatch.setattr(ar.Path, "home", classmethod(lambda cls: tmp_path / "home"))
    assert ar.find_bundled_agy() is None
    d = tmp_path / "agy" / "bin"
    d.mkdir(parents=True)
    exe = d / "agy.exe"
    exe.write_text("")
    assert ar.find_bundled_agy() == str(exe)
    custom = tmp_path / "custom-agy.exe"
    custom.write_text("")
    monkeypatch.setenv("CDAL_AGY_BIN", str(custom))
    assert ar.find_bundled_agy() == str(custom)


def test_min_mods_leaves_out_rarely_used_ids_but_never_tier_0(tmp_path):
    db = mini_db(tmp_path, {str(i): "no signature matches on this build" for i in range(1, 6)})
    build = next(b for b in db.builds if b.build == NEW)
    queue = [{"id": 1, "tier": 0, "nexus_mods": 0}, {"id": 2, "tier": 1, "nexus_mods": 4},
             {"id": 3, "tier": 1, "nexus_mods": 1}, {"id": 4, "tier": 2, "nexus_mods": 0},
             {"id": 5, "tier": 2, "nexus_mods": 9}]
    said = []
    assert [g["id"] for g in ar.eligible(queue, db, build, 2, said.append)] == [1, 2, 3, 4, 5]
    assert "fewer than" not in said[-1]
    assert [g["id"] for g in ar.eligible(queue, db, build, 2, said.append, min_mods=4)] == [1, 2, 5]
    assert "2 used by fewer than 4 mods" in said[-1]
    assert [g["id"] for g in ar.eligible(queue, db, build, 1, said.append, min_mods=2)] == [1, 2]
    # IDs another thread is repairing are left alone, tier 0 included
    assert [g["id"] for g in ar.eligible(queue, db, build, 2, said.append, exclude={1, 4})] == [2, 3, 5]
    assert "2 excluded" in said[-1]
    assert ar.parse(["--build", NEW, "--repo", "/tmp", "--exclude-ids", "74, 461,1255"]).exclude_ids == [74, 461, 1255]


def test_the_summary_breaks_still_under_review_down_by_tier(repo):
    run(repo, "limit")                    # the first call hits the usage limit: nothing is repaired
    text = log_text(repo)
    assert "- IDs still under review on 1.0.0.2: **4** (Tier 0: 0, Tier 1: 0, Tier 2: 4)" in text
    assert "- classified on 1.0.0.2 in all: 1 changed meaning, 0 removed, 0 held" in text
    m = re.search(r"IDs found on 1\.0\.0\.2: \*\*(\d+)\*\* of \*\*(\d+)\*\*", text)
    f, t = map(int, m.groups())
    assert t == len(fixture.PACK_SYMBOLS) and f + 5 <= t
    assert f"- IDs the game still uses (found plus still under review): **{f + 4}**" in text
    assert "**stopped early:**" in text


def test_a_resumed_call_counts_only_its_cost_above_the_first(repo, monkeypatch):
    monkeypatch.setenv("FAKE_CUMULATIVE", "1")      # the retry reports the session's cumulative $0.02
    assert run(repo, "wrong,good") == 0
    text = log_text(repo)
    assert "Claude cost reported: $0.02" in text    # not $0.03
    assert "per worker: batch 1 $0.02" in text


FAKE_RESEARCH = textwrap.dedent('''
    import json, os, re, sys, time
    from pathlib import Path
    if "--help" in sys.argv:
        print("Usage: claude -p --output-format --permission-mode --add-dir --model --resume")
        sys.exit(0)
    prompt = sys.stdin.read()
    t0 = time.time()
    m = re.search(r"is (\\S+manifest\\.json)", prompt)
    o = re.search(r"proposal file is (\\S+proposals\\.json)", prompt) or re.search(r"Write (\\S+proposals\\.json) again", prompt)
    resumed = "--resume" in sys.argv
    plan = {int(k): v for k, v in json.loads(os.environ["FAKE_PLAN"]).items()}
    if m:
        ids = [q["id"] for q in json.loads(Path(m.group(1)).read_text())]
        Path(o.group(1)).with_name("ids.json").write_text(json.dumps(ids))
    else:
        ids = json.loads(Path(o.group(1)).with_name("ids.json").read_text())
    time.sleep(float(os.environ.get("FAKE_SLEEP", "0")))
    if not (os.environ.get("FAKE_BAD_FIRST") and not resumed):
        rows = [dict(plan.get(i, {"action": "leave"}), id=i) for i in ids]
        Path(o.group(1)).write_text(json.dumps(rows))
    rec = {"argv": sys.argv[1:], "cwd": os.getcwd(), "t0": t0, "t1": time.time()}
    Path(os.environ["FAKE_STATE"]).with_name("research-%d-%d.json" % (os.getpid(), int(t0 * 1000))).write_text(json.dumps(rec))
    cost = 0.01 * (2 if os.environ.get("FAKE_CUMULATIVE") and resumed else 1)
    print(json.dumps({"type": "result", "subtype": "success", "is_error": False, "result": "ok",
                      "session_id": "sess-%d" % os.getpid(), "total_cost_usd": cost}))
''')


def research_calls(repo):
    # in call order: file names start with the fake's pid, which doesn't sort by time
    calls = [json.loads(p.read_text()) for p in repo["tmp"].glob("research-*.json")]
    return sorted(calls, key=lambda c: c["t0"])


def par_run(repo, monkeypatch, plan, *extra):
    (repo["tmp"] / "claude.py").write_text(FAKE_RESEARCH)
    monkeypatch.setenv("FAKE_PLAN", json.dumps(plan))
    return run(repo, "good", "--workers", "3", *extra)


def good_plan():
    t = json.loads(os.environ["FAKE_TRUTH"])
    return {1: {"action": "repair", "value": t["1"], "description_note": "Found again on 1.0.0.2."},
            2: {"action": "repair", "value": "0x1234"},          # wrong: the gate must drop only this one
            6: {"action": "repair", "value": t["6"]},
            5: {"action": "propose-classify", "proposed": "removed", "candidate": None,
                "evidence": "xrefs-both: no caller on 1.0.0.2"}}


def test_parallel_workers_accept_per_id_and_drop_only_the_bad_one(repo, monkeypatch):
    assert par_run(repo, monkeypatch, good_plan(), "--batch-size", "4") == 0
    doc = remote_build(repo)
    assert {k: doc["values"][k]["value"] for k in ("1", "6")} == {"1": "0x1180", "6": "0x2080"}
    assert "2" not in doc["values"]                                     # dropped, nothing else was
    assert doc["quarantined"]["2"] == "no signature matches on this build"
    assert doc["quarantined"]["5"] == "no signature matches on this build"   # only proposed: still under review
    assert doc["quarantined"]["4"] == "changed meaning on 1.0.0.2: the call moved"
    assert "1" not in doc["quarantined"] and "6" not in doc["quarantined"]
    assert remote_log(repo)[0] == "Repair 1.0.0.2 Tier 2 batch 1 (+2 repaired, 0 classified)"
    assert "| 5 | `Pack::Gone` | removed |  | xrefs-both: no caller on 1.0.0.2 |" in log_text(repo)
    msg = sh(repo["remote"], "log", "-1", "--format=%B", "repair/1.0.0.2")
    assert "Left as they were (the proposal failed the gate): 2" in msg
    assert "Co-Authored-By" not in msg and "Claude-Session" not in msg and "claude.ai" not in msg
    sym = json.loads(sh(repo["remote"], "show", "repair/1.0.0.2:db/symbols/pack.json"))["symbols"]
    assert "Found again on 1.0.0.2." in next(x for x in sym if x["id"] == 1)["description"]
    text = log_text(repo)
    assert "ID 2 dropped" in text and "stored 0x1234" in text
    assert "IDs whose proposal failed the gate and were left as they were: **1** (2)" in text
    c = research_calls(repo)
    assert len(c) == 1 and c[0]["argv"][c[0]["argv"].index("--model") + 1] == "sonnet"
    tools = c[0]["argv"][c[0]["argv"].index("--allowedTools") + 1].split(",")
    assert "Edit" not in tools and "Write" not in tools and "Read" in tools
    assert "acceptEdits" not in c[0]["argv"] and "research" in c[0]["cwd"]     # not the coordinator's worktree
    assert sh(repo["work"], "status", "--porcelain") == ""
    assert "cdal-auto-repair" not in sh(repo["work"], "worktree", "list")


def test_parallel_workers_run_at_the_same_time_and_every_good_batch_is_kept(repo, monkeypatch):
    monkeypatch.setenv("FAKE_SLEEP", "1.0")
    plan = good_plan()
    plan[5] = {"action": "removed", "reason": "the function is gone", "evidence": "xrefs-both: no caller"}  # sure
    assert par_run(repo, monkeypatch, plan, "--batch-size", "1") == 0
    c = research_calls(repo)
    assert len(c) == 4                                                  # one worker call per batch of one ID
    peak = max(sum(1 for y in c if y["t0"] <= x["t0"] < y["t1"]) for x in c)
    assert peak >= 2                                                    # researched in parallel
    doc = remote_build(repo)
    assert set(doc["values"]) >= {"1", "6"} and "2" not in doc["values"]
    assert doc["quarantined"]["5"] == "removed on 1.0.0.2: the function is gone"   # a sure label is written
    log = remote_log(repo)
    # ID 2's batch (a wrong value) commits nothing
    assert len(log) == 3 and all(s.startswith("Repair 1.0.0.2 Tier 2 batch") for s in log)
    assert re.search(r"per worker: batch 1 \$0\.01, batch 2 \$0\.01, batch 3 \$0\.01, batch 4 \$0\.01", log_text(repo))


def test_a_parallel_worker_that_wrote_no_file_is_asked_once_more_and_its_cost_is_a_delta(repo, monkeypatch):
    monkeypatch.setenv("FAKE_BAD_FIRST", "1")
    monkeypatch.setenv("FAKE_CUMULATIVE", "1")
    assert par_run(repo, monkeypatch, good_plan(), "--batch-size", "4") == 0
    c = research_calls(repo)
    assert len(c) == 2 and "--resume" in c[-1]["argv"] and "--resume" not in c[0]["argv"]
    assert "Claude cost reported: $0.02" in log_text(repo) and "no usable proposals" not in log_text(repo)
    assert "1" in remote_build(repo)["values"]


def test_every_id_refused_means_nothing_is_committed(repo, monkeypatch):
    plan = {1: {"action": "repair", "value": "0x1234"}, 2: {"action": "repair", "value": "0x1234"}}
    assert par_run(repo, monkeypatch, plan, "--batch-size", "4") == ar.EXIT_FAILED
    assert remote_log(repo) == [] and "nothing repaired" in log_text(repo)


# --- Applying proposals (no images needed) ------------------------------------------------------------------

def test_new_signatures_go_first_and_game_code_keeps_naming_its_signature():
    sym = {"id": 7, "name": "A::B", "kind": "function", "description": "Old.",
           "signatures": [{"pattern": "11 22", "ops": ["slot 5"], "source": "x"}, {"pattern": "33 44"}],
           "game_code": {"signature": 1, "how": "h"}}
    p = ar.normalize_proposal({"action": "repair", "value": "0x10", "description_note": "New note.",
                               "signatures": [{"pattern": "AA BB", "ops": ["add 4"]}, {"pattern": "33 44"}],
                               "slot_fixes": [{"index": 0, "before": "slot 5", "after": "slot 6"}]}, NEW)
    out = ar.apply_proposal(sym, p, NEW)
    assert [g["pattern"] for g in out["signatures"]] == ["AA BB", "11 22", "33 44"]   # "33 44" already there: not added
    assert out["signatures"][1]["ops"] == ["slot 6"] and "slot 5 -> slot 6" in out["signatures"][1]["source"]
    assert out["game_code"]["signature"] == 2 and out["signatures"][out["game_code"]["signature"]]["pattern"] == "33 44"
    assert out["description"] == "Old. New note." and sym["signatures"][0]["ops"] == ["slot 5"]   # input untouched
    with pytest.raises(ValueError):
        ar.apply_proposal(sym, dict(p, slot_fixes=[(0, "slot 9", "slot 6")]), NEW)


def test_structure_check_allows_a_declared_slot_fix_only():
    old = {"id": 7, "name": "A", "kind": "function", "signatures": [{"pattern": "11 22", "ops": ["slot 5"]}],
           "game_code": {"signature": 0}}
    p = ar.normalize_proposal({"action": "repair", "value": "0x10",
                               "slot_fixes": [[0, "slot 5", "slot 6"]]}, NEW)
    new = ar.apply_proposal(old, p, NEW)
    before = ar.Snapshot({7: old}, {7: "a.json"}, {"values": {}, "quarantined": {"7": "x"}})
    after = ar.Snapshot({7: new}, {7: "a.json"}, {"values": {"7": {"value": "0x10"}}, "quarantined": {}})
    assert any("changed or removed" in e for e in ar.check_structure(before, after, {7}, NEW))
    assert ar.check_structure(before, after, {7}, NEW, {7: {0}}) == []


def test_a_worker_labels_when_sure_and_proposes_otherwise():
    n = ar.normalize_proposal
    # an old-style label becomes a proposal, worded the way the database would read it, and is never applied
    p = n({"action": "changed-meaning", "reason": "the call moved", "evidence": "call 0x..."}, NEW)
    assert p["action"] == "changed-meaning" and p["evidence"] == "call 0x..."
    assert p["reason"] == "changed meaning on 1.0.0.2: the call moved"
    assert n({"action": "removed", "reason": "removed on 1.0.0.2: inlined"}, NEW)["reason"] == "removed on 1.0.0.2: inlined"
    assert n({"action": "held", "reason": "until BSX is updated"}, NEW)["reason"] == "held: until BSX is updated"
    p = n({"action": "propose-classify", "proposed": "needs in-game check", "candidate": "0xc2ec37",
           "evidence": "jmp 0x..."}, NEW)
    assert (p["proposed"], p["candidate"], "reason" in p) == ("needs-in-game-check", "0xC2EC37", False)
    with pytest.raises(ValueError):
        n({"action": "propose-classify", "proposed": "deleted"}, NEW)
    for bad in ({"action": "repair", "value": "zero"}, {"action": "repair", "value": "0x0"},
                {"action": "repair", "value": "0x1", "signatures": [{"ops": []}]}, {"action": "nope"}):
        with pytest.raises(ValueError):
            n(bad, NEW)


def test_gate_errors_are_blamed_on_the_id_they_name():
    by, rest = ar.blame(["ID 2: stored 0x1234, but its signatures give no value",
                         "ID 9 (not in this batch) no longer resolves to its stored 0x5 on the new image",
                         "ID 1: the previous build now gives 0x5 instead of 0x6 (a regression on the previous build)",
                         "db/builds/1.0.0.2.json: the value of 6 changed (only the batch's missing values may be added)",
                         "gen failed"], {1, 2, 6})
    assert sorted(by) == [1, 2, 6] and len(rest) == 2


def test_a_label_is_refused_while_a_signature_still_resolves():
    doc = {"quarantined": {"74": "changed meaning on 1.0.0.3840: goes through a tail-calling helper",
                           "75": "removed on 1.0.0.3840: inlined", "76": "held until BSX is updated",
                           "77": "no signature matches on this build"}}
    meta = {"ids": {"74": {"matched": [0], "values": {"0": "0xC2EC37"}}, "75": {"matched": [], "values": {}},
                    "76": {"matched": [0], "values": {"0": "0x10"}}, "77": {"matched": [0], "values": {"0": "0x20"}}}}
    found = ar.labelled_but_resolving(doc, meta)
    assert list(found) == [74] and "still resolves (to 0xC2EC37)" in found[74]


def test_the_proposed_table_lists_every_proposal():
    lines = ar.proposed_table({53: {"proposed": "held", "candidate": None, "evidence": "PF-006 | by value",
                                    "name": "ItemInfo::GetByRow"}})
    assert lines[0] == "### Proposed classifications (not sure enough to apply)"
    assert "| 53 | `ItemInfo::GetByRow` | held |  | PF-006 / by value |" in lines
    assert ar.proposed_table({}) == []


def test_adapter_proposals_validate_render_and_never_touch_build_adapters(tmp_path):
    valid = ar.propose_adapter_entry({
        "kind": "insert_arg", "target": 6322, "params": {"pos": 1, "old_arity": 2}, "evidence": "add out_ptr"})
    assert valid == {"kind": "insert_arg", "target": 6322, "params": {"pos": 1, "old_arity": 2},
                     "evidence": "add out_ptr"}
    for bad in ({}, {"kind": "magic", "params": {}}, {"kind": "reg_alias", "params": []},
                {"kind": "reg_alias", "params": {}, "target": True}, {"kind": "reg_alias", "params": {}, "target": 0}):
        with pytest.raises(ValueError):
            ar.propose_adapter_entry(bad)

    p = ar.normalize_proposal({
        "action": "changed-meaning", "reason": "inserted out_ptr", "evidence": "call site",
        "adapter": {"kind": "insert_arg", "target": 6322, "params": {"pos": 1, "old_arity": 2}, "evidence": "mov r8, rdx"}},
        NEW)
    assert p["adapter_proposal"]["kind"] == "insert_arg" and p["adapter_proposal"]["target"] == 6322
    p2 = ar.normalize_proposal({
        "action": "propose-classify", "proposed": "changed-meaning", "evidence": "rbx store",
        "adapter": {"kind": "reg_alias", "target": None, "params": {"aliases": [{"old": "rdi", "new": "rbx"}]}}}, NEW)
    assert p2["adapter_proposal"]["kind"] == "reg_alias" and p2["adapter_proposal"]["target"] is None

    lines = ar.proposed_adapters_table({39: {**valid, "name": "LoadingManager::QueueRequest"}})
    assert lines[0] == "### Proposed contract adapters (review before enabling)"
    assert any("| 39 | `LoadingManager::QueueRequest` | `insert_arg` | 6322 |" in line for line in lines)
    assert ar.proposed_adapters_table({}) == []

    # Direct edits to `adapters` in db/builds/<build>.json remain forbidden by check_structure.
    sym = {"id": 7, "name": "A", "kind": "function", "signatures": [{"pattern": "11 22", "ops": []}]}
    before = ar.Snapshot({7: sym}, {7: "a.json"}, {"values": {}, "quarantined": {"7": "x"}})
    after = ar.Snapshot({7: sym}, {7: "a.json"}, {
        "values": {}, "quarantined": {"7": "x"}, "adapters": {"7": {"target": 8}}})
    assert any("adapters changed" in e for e in ar.check_structure(before, after, {7}, NEW))

    # Adapted IDs count as having a value in eligible().
    db = mini_db(tmp_path, {}, values={2: 0x200}, prev_values={1: 0x100, 2: 0x190})
    b_new = next(b for b in db.builds if b.build == NEW)
    b_new.meta["adapters"] = {"1": {"target": 2, "kind": "insert_arg", "params": {"pos": 0, "old_arity": 1}}}
    said = []
    got = ar.eligible([{"id": 1, "tier": 0, "nexus_mods": 0}], db, b_new, 2, said.append)
    assert got == [] and "1 has a value" in said[0] and "0 classified" in said[0]



def preview_args(repo, monkeypatch):
    from cdal_tools import patch_preview

    folder = repo["tmp"] / "preview"
    folder.mkdir()
    queue = repo["tmp"] / "queue.json"
    queue.write_text(json.dumps({"build": NEW, "previous_build": OLD, "queue": [
        {"id": sid, "tier": tier, "users": ["BSX"] if tier == 0 else []}
        for sid, tier in ((1, 0), (2, 0), (6, 2))]}))
    head = sh(repo["work"], "rev-parse", "HEAD").strip()
    inputs = {k: patch_preview.digest(p) for k, p in
              (("queue", queue), ("new_image", repo["new_image"]), ("previous_image", repo["old_image"]))}
    (folder / "request.json").write_text(json.dumps({
        "build": NEW, "previous": OLD, "head": head, "inputs": inputs}))
    (repo["tmp"] / "claude.py").write_text(FAKE_RESEARCH)
    monkeypatch.setenv("FAKE_PLAN", json.dumps(good_plan()))
    return folder, ("--queue", str(queue), "--previous", OLD, "--max-tier", "0")


def test_ci_research_is_read_only_until_rechecked_on_merged_base(repo, monkeypatch):
    folder, args = preview_args(repo, monkeypatch)
    assert run(repo, "good", *args, "--preview-only", str(folder)) == 0
    assert not remote_log(repo)
    assert sh(repo["work"], "status", "--porcelain") == ""
    c = research_calls(repo)
    assert len(c) == 1 and "acceptEdits" not in c[0]["argv"]
    assert "Write" not in c[0]["argv"][c[0]["argv"].index("--allowedTools") + 1]
    result = json.loads((folder / "result.json").read_text())
    assert {q["id"] for q in result["batch"]} == {1, 2}
    sh(repo["work"], "push", "--quiet", "origin", f"HEAD:refs/heads/repair/{NEW}")
    monkeypatch.setenv("CDAL_PREVIEW_DIR", str(folder))
    assert run(repo, "good", *args) == 0
    assert len(research_calls(repo)) == 1
    assert remote_build(repo)["values"]["1"]["value"] == "0x1180"
    assert "2" not in remote_build(repo)["values"]  # never trust a worker's wrong value
    assert "6" not in remote_build(repo)["values"]  # tier 2 was left alone
    timings = [json.loads(line.split("] timing ", 1)[1]) for line in log_text(repo).splitlines()
               if "] timing " in line]
    assert [row["phase"] for row in timings] == ["ci_research", "merged_gate"]
    assert all(row["batch"] == 1 and row["tier"] == 0 and row["ids"] == 2 and row["seconds"] >= 0
               for row in timings)
    assert "ID 2 dropped" in log_text(repo)
    assert sh(repo["work"], "rev-parse", "origin/main") == sh(repo["work"], "rev-parse", "HEAD")


def test_ci_research_skips_paid_work_on_failed_baseline(repo, monkeypatch):
    folder, args = preview_args(repo, monkeypatch)
    monkeypatch.setattr(ar, "CHECKS", [("tests", ["-c", "raise SystemExit(1)"], ".")])
    assert run(repo, "good", *args, "--preview-only", str(folder)) == ar.EXIT_FAILED
    assert (folder / "failed").exists() and not (folder / "result.json").exists()
    assert not research_calls(repo) and not remote_log(repo)


def test_ci_research_rejects_stale_tree_or_data_and_cancellation(repo, monkeypatch):
    from cdal_tools import patch_preview

    folder, args = preview_args(repo, monkeypatch)
    request = json.loads((folder / "request.json").read_text())
    patch_preview.save_result(folder, request, "tree-a", [], [], 0.1)
    with pytest.raises(RuntimeError, match="merged tree"):
        patch_preview.load_result(folder, request, "tree-b", [], 1)
    with pytest.raises(RuntimeError, match="eligible batch"):
        patch_preview.load_result(folder, request, "tree-a", [{"id": 5}], 1)
    Path(args[1]).write_text("[]")
    assert run(repo, "good", *args, "--preview-only", str(folder)) == ar.EXIT_FAILED
    assert "queue changed" in log_text(repo)
    patch_preview.cancel_preview(str(folder))
    with pytest.raises(RuntimeError, match="cancelled"):
        patch_preview.load_result(folder, request, "tree-a", [], 1)
    assert not research_calls(repo) and not remote_log(repo)


FAKE_AGY = textwrap.dedent('''
    import json, os, re, sys
    from pathlib import Path
    if "--help" in sys.argv:
        print("Usage of agy.exe:\\n  --add-dir\\n  --conversation\\n  --disable-slash-commands\\n  --effort\\n"
              "  --input-format\\n  --model\\n  --output-format\\n  --print-timeout\\n  --settings\\n\\n"
              "Available subcommands:\\n  login   Sign in\\n")
        sys.exit(0)
    if sys.argv[1:3] == ["login", "--status"]:
        if os.environ.get("FAKE_AGY_LOGGED_OUT"):
            print("Not signed in.", file=sys.stderr)
            sys.exit(1)
        print("Signed in as test@example.invalid (Google OAuth).")
        sys.exit(0)
    raw = sys.stdin.read().strip()
    msg = json.loads(raw)
    assert msg["event"] == "user"
    prompt = msg["message"]["content"]
    settings = None
    if "--settings" in sys.argv:
        settings = json.loads(Path(sys.argv[sys.argv.index("--settings") + 1]).read_text(encoding="utf-8"))
    state = Path(os.environ["FAKE_STATE"])
    calls = json.loads(state.read_text()) if state.exists() else []
    calls.append({"argv": sys.argv[1:], "cwd": os.getcwd(), "settings": settings, "prompt": prompt[:200]})
    state.write_text(json.dumps(calls))
    mode = os.environ["FAKE_MODE"].split(",")[min(len(calls) - 1, len(os.environ["FAKE_MODE"].split(",")) - 1)]
    resumed = "--conversation" in sys.argv
    if mode == "research":
        m = re.search(r"is (\\S+manifest\\.json)", prompt)
        o = re.search(r"proposal file is (\\S+proposals\\.json)", prompt) or re.search(r"Write (\\S+proposals\\.json) again", prompt)
        plan = {int(k): v for k, v in json.loads(os.environ["FAKE_PLAN"]).items()}
        ids = [q["id"] for q in json.loads(Path(m.group(1)).read_text())] if m else []
        rows = [dict(plan.get(i, {"action": "leave"}), id=i) for i in ids]
        Path(o.group(1)).write_text(json.dumps(rows))
    else:
        m = re.search(r"is (\\S+manifest\\.json)", prompt)
        if m:
            state.with_suffix(".manifest").write_text(m.group(1))
        man = json.loads(Path(state.with_suffix(".manifest").read_text()).read_text())
        bf = Path("db") / "builds" / "1.0.0.2.json"
        doc = json.loads(bf.read_text())
        truth = json.loads(os.environ["FAKE_TRUTH"])
        for q in man:
            sid = str(q["id"])
            if mode == "good" and truth.get(sid):
                doc["values"][sid] = {"value": truth[sid], "status": "resolved"}
                doc["quarantined"].pop(sid, None)
            elif mode == "wrong" and truth.get(sid):
                doc["values"][sid] = {"value": "0x1234", "status": "resolved"}
                doc["quarantined"].pop(sid, None)
            elif mode == "good" and sid in truth:
                doc["quarantined"][sid] = "removed on 1.0.0.2: the function is gone"
        bf.write_text(json.dumps(doc, indent=2))
    conv = "conv-%d" % (1 if resumed else len(calls))
    tokens = 2000 if resumed else 1000
    print(json.dumps({"event": "init", "conversation_id": conv, "init": {"cwd": os.getcwd()}}))
    print(json.dumps({"event": "result", "result": {
        "conversation_id": conv, "status": "SUCCESS", "response": "ok",
        "usage": {"input_tokens": tokens - 100, "output_tokens": 100, "total_tokens": tokens}}}))
''')


def run_agy(repo, mode, *extra):
    os.environ["FAKE_MODE"] = mode
    (repo["tmp"] / "agy.py").write_text(FAKE_AGY)
    return ar.main(["--build", NEW, "--repo", str(repo["work"]), "--new-image", str(repo["new_image"]),
                    "--previous-image", str(repo["old_image"]), "--agy-bin", str(repo["tmp"] / "agy.py"),
                    "--max-tier", "2", *extra])


def test_agy_serial_batch_commits_and_retries_with_conversation(repo):
    assert run_agy(repo, "wrong,good", "--workers", "1") == 0
    assert remote_log(repo)[0] == "Repair 1.0.0.2 Tier 2 batch 1 (+3 repaired, 1 classified)"
    c = calls(repo)
    assert len(c) == 2
    assert "--input-format" in c[0]["argv"] and "--output-format" in c[0]["argv"]
    assert c[0]["argv"][c[0]["argv"].index("--model") + 1] == "gemini-4-neon-xhigh"
    assert "--conversation" not in c[0]["argv"]
    assert c[1]["argv"][c[1]["argv"].index("--conversation") + 1] == "conv-1"
    s0 = c[0]["settings"]
    assert s0["toolPermission"] == "always-proceed" and s0["enableTerminalSandbox"] is False
    assert r"command(regex:.*\bgit\b.*)" in s0["permissions"]["deny"]
    assert not any(rule.startswith("write_file(") for rule in s0["permissions"]["deny"])
    log = log_text(repo)
    assert "Tokens reported (agy): 2,000" in log    # cumulative 2000 - prior 1000 + first 1000 = 2000 (not 3000)
    assert "per worker: batch 1 2,000 tok" in log


def test_agy_parallel_workers_enforce_read_only_worktree_and_neon_high(repo, monkeypatch):
    monkeypatch.setenv("FAKE_PLAN", json.dumps(good_plan()))
    # Default workers (6) and batch size (6) run parallel read-only gemini-4-neon-high workers automatically.
    assert run_agy(repo, "research") == 0
    doc = remote_build(repo)
    assert {k: doc["values"][k]["value"] for k in ("1", "6")} == {"1": "0x1180", "6": "0x2080"}
    assert "2" not in doc["values"]
    c = calls(repo)
    assert len(c) == 1
    assert c[0]["argv"][c[0]["argv"].index("--model") + 1] == "gemini-4-neon-high"
    s0 = c[0]["settings"]
    assert any(rule.startswith("write_file(") and "research" in rule for rule in s0["permissions"]["deny"])
    assert any(rule.startswith("write_file(") for rule in s0["permissions"]["allow"])


def test_agy_preflight_checks_binary_and_login_status(repo, monkeypatch):
    assert run_agy(repo, "good", "--agy-bin", "/no/such/agy") == ar.EXIT_FAILED
    assert "agy (/no/such/agy) doesn't run" in log_text(repo)
    monkeypatch.setenv("FAKE_AGY_LOGGED_OUT", "1")
    assert run_agy(repo, "good") == ar.EXIT_FAILED
    assert "is not signed in" in log_text(repo) and calls(repo) == []


def test_auto_merge_flags_and_ci_gated_merge(repo, monkeypatch):
    monkeypatch.setenv("CDAL_REPAIR_AUTO_MERGE", "1")
    monkeypatch.setenv("CDAL_REPAIR_ALL_TIERS", "1")
    parsed = ar.parse(["--build", NEW, "--repo", str(repo["work"])])
    assert parsed.auto_merge is True and parsed.all_tiers is True
    monkeypatch.delenv("CDAL_REPAIR_AUTO_MERGE", raising=False)
    monkeypatch.delenv("CDAL_REPAIR_ALL_TIERS", raising=False)
    # Unit test Runner.auto_merge_pr: refuses without wrap_up_ok; marks ready, waits for CI, and squash-merges.
    a = ar.parse(["--build", NEW, "--repo", str(repo["work"]), "--auto-merge"])
    r = ar.Runner(a, ar.Log(ar.state_dir() / "am.log"))
    r.wt = repo["work"]
    r.t.committed = 1
    r._check_poll_seconds = 0
    assert r.auto_merge_pr("cdal-dev/CDAL-dev", "https://github.com/cdal-dev/CDAL-dev/pull/99") is False
    r.wrap_up_ok = True
    head = ar.git(repo["work"], "rev-parse", "HEAD", check=True).stdout.strip()
    gh_calls = []
    state = {"merged": False}

    def fake_gh(*args):
        gh_calls.append(args)
        if args[:2] == ("pr", "view"):
            if any("statusCheckRollup" in x for x in args):
                payload = {"state": "OPEN", "headRefOid": head,
                           "statusCheckRollup": [{"name": "Windows (maintainer's PC)", "status": "COMPLETED", "conclusion": "SUCCESS"}]}
            elif state["merged"]:
                payload = {"state": "MERGED"}
            else:
                payload = {"state": "OPEN", "isDraft": True, "baseRefName": "main", "headRefOid": head}
            return subprocess.CompletedProcess(["gh", *args], 0, json.dumps(payload), "")
        if args[:2] == ("pr", "merge"):
            assert "--match-head-commit" in args and head in args and "--delete-branch" in args
            state["merged"] = True
            return subprocess.CompletedProcess(["gh", *args], 0, "", "")
        return subprocess.CompletedProcess(["gh", *args], 0, "", "")

    monkeypatch.setattr(ar, "gh", fake_gh)
    monkeypatch.setattr(r, "sync_with_main", lambda: True)
    assert r.auto_merge_pr("cdal-dev/CDAL-dev", "https://github.com/cdal-dev/CDAL-dev/pull/99") is True
    assert r.merged is True
    assert any(c[:2] == ("pr", "ready") for c in gh_calls)
    assert any(c[:2] == ("pr", "merge") for c in gh_calls)


def test_all_tiers_runs_tier0_first_then_remaining_tiers(tmp_path, monkeypatch):
    monkeypatch.setenv("LOCALAPPDATA", str(tmp_path))
    monkeypatch.delenv("CDAL_REPAIR_AUTO_MERGE", raising=False)
    monkeypatch.delenv("CDAL_REPAIR_ALL_TIERS", raising=False)
    seen = []

    class FakeRunner:
        def __init__(self, a, log):
            self.a = a
            self.t = ar.Totals(batches_run=1, committed=1)
            self.merged = bool(a.auto_merge)

        def main(self):
            seen.append((self.a.max_tier, self.a.enrolled_only, self.a.pr))
            return ar.EXIT_OK

    monkeypatch.setattr(ar, "Runner", FakeRunner)
    rc = ar.main(["--build", NEW, "--repo", str(tmp_path), "--all-tiers", "--auto-merge", "--pr", "https://x/1"])
    assert rc == ar.EXIT_OK
    assert seen == [(0, True, "https://x/1"), (0, False, None), (2, False, None)]
    w2 = json.loads((tmp_path / "CDAL" / "wave2-status.json").read_text(encoding="utf-8"))
    assert w2["state"] == "done" and w2["build"] == NEW and w2["phases_total"] == 3
    step = json.loads((tmp_path / "CDAL" / "patch-day-step.json").read_text(encoding="utf-8"))
    assert step["wave"] == 2 and step["state"] == "done"


def test_colliding_old_signature_can_be_retired_for_latest_game():
    sig_old_bad = {"pattern": "AA BB CC DD", "ops": ["expect 0 48"]}
    sig_proof = {"pattern": "11 22 33 44", "ops": ["expect 0 40"]}
    sig_new = {"pattern": "55 66 77 88", "ops": ["expect 0 48"]}

    before = ar.Snapshot(
        symbols={65: {"id": 65, "kind": "function", "signatures": [sig_old_bad, sig_proof],
                      "game_code": {"signature": 1}}},
        files={65: "combat.json"},
        build_doc={"build": NEW, "values": {}, "quarantined": {"65": "signatures disagree"}},
    )
    after = ar.Snapshot(
        symbols={65: {"id": 65, "kind": "function", "signatures": [sig_new, sig_proof],
                      "game_code": {"signature": 1}}},
        files={65: "combat.json"},
        build_doc={"build": NEW, "values": {"65": {"value": "0x2000", "status": "resolved"}}, "quarantined": {}},
    )
    base_new_meta = {"ids": {"65": {"values": {"0": "0x9999"}}}}

    # Allowed: sig 0 collided on new (0x9999 != 0x2000) and is not game_code.signature.
    assert ar.check_structure(before, after, {65}, NEW, base_new_meta=base_new_meta) == []
    dropped = ar.dropped_colliding_ids(before, after, {65}, base_new_meta)
    assert dropped == {65}

    # Older build loses its match cleanly (no wrong hits) -> allowed because older builds store their own values.
    base = {"stored": [], "new": {"values": {}, "meta": base_new_meta},
            "previous": {"values": {65: 0x1000}, "meta": {"ids": {"65": {"values": {"0": "0x1000"}}}}}}
    now_clean = {"new": {"values": {65: 0x2000}, "meta": {"ids": {"65": {"values": {"0": "0x2000"}}}}},
                 "previous": {"values": {}, "meta": {"ids": {"65": {"values": {}}}}}}
    assert ar.check_values(after, {65}, base, now_clean, {65: "function"}, {65: 0x1000},
                           dropped_colliding=dropped) == []

    # Still rejected if any signature hits a WRONG address on previous.
    now_wrong_prev = {"new": now_clean["new"],
                      "previous": {"values": {65: 0xDEAD}, "meta": {"ids": {"65": {"values": {"0": "0xDEAD"}}}}}}
    assert ar.check_values(after, {65}, base, now_wrong_prev, {65: "function"}, {65: 0x1000},
                           dropped_colliding=dropped)

    # Still rejected if sig 0 did NOT collide on new.
    assert ar.check_structure(before, after, {65}, NEW, base_new_meta={"ids": {"65": {"values": {}}}})

    # Still rejected if dropping game_code.signature even when it collided.
    after_drop_proof = ar.Snapshot(
        symbols={65: {"id": 65, "kind": "function", "signatures": [sig_old_bad, sig_new],
                      "game_code": {"signature": 1}}},
        files={65: "combat.json"},
        build_doc=after.build_doc,
    )
    assert ar.check_structure(before, after_drop_proof, {65}, NEW,
                              base_new_meta={"ids": {"65": {"values": {"1": "0x9999"}}}})


def test_apply_proposal_supports_drop_signatures_and_protects_game_code():
    sym = {"id": 65, "signatures": [{"pattern": "AA", "ops": []}, {"pattern": "BB", "ops": []}, {"pattern": "CC", "ops": []}],
           "game_code": {"signature": 1}}
    prop = ar.normalize_proposal({"action": "repair", "value": "0x2000",
                                  "signatures": [{"pattern": "DD", "ops": []}],
                                  "drop_signatures": [0],
                                  "description_note": "obfuscated [0x11564152](0x5641D69B)\u2014ok"}, NEW)
    updated = ar.apply_proposal(sym, prop, NEW)
    assert "[0x11564152] (0x5641D69B) - ok" in updated["description"]
    assert "\u2014" not in updated["description"]
    assert [s["pattern"] for s in updated["signatures"]] == ["DD", "BB", "CC"]
    # sig 0 dropped (gc_idx 1 -> 0), then 1 new sig prepended (gc_idx 0 -> 1) -> still points at "BB".
    assert updated["game_code"]["signature"] == 1
    assert updated["signatures"][updated["game_code"]["signature"]]["pattern"] == "BB"

    bad = ar.normalize_proposal({"action": "repair", "value": "0x2000",
                                 "signatures": [{"pattern": "DD", "ops": []}],
                                 "drop_signatures": [1]}, NEW)
    with pytest.raises(ValueError, match="game_code.signature"):
        ar.apply_proposal(sym, bad, NEW)


def test_wave2_progress_updates_status_step_and_plan(tmp_path):
    plan_file = tmp_path / "patch-day-plan.json"
    plan_file.write_text(json.dumps({
        "build": NEW,
        "items": [{"title": "Merge", "state": "done", "detail": ""}],
    }), encoding="utf-8")
    log_path = tmp_path / f"auto-repair-ai-{NEW}.log"
    p = ar.Wave2Progress(tmp_path, NEW, log_path, engine="agy", model="gemini-4-neon-xhigh", enabled=True)
    p.start_phase(1, 2, "Tier 0 (enrolled first)", "Starting...")
    p.update("Batch 1/2 researching", batch=1, batches_total=2, eligible=21, totals=ar.Totals(repaired=[65, 203]))
    w2 = json.loads((tmp_path / "wave2-status.json").read_text(encoding="utf-8"))
    assert w2["state"] == "running" and w2["batch"] == 1 and w2["batches_total"] == 2 and w2["repaired"] == 2
    plan = json.loads(plan_file.read_text(encoding="utf-8"))
    titles = [i["title"] for i in plan["items"]]
    assert "Merge" in titles and "Auto-Repair AI (wave 2)" in titles
    w2_item = next(i for i in plan["items"] if i["title"] == "Auto-Repair AI (wave 2)")
    assert w2_item["log"] == str(log_path) and w2_item["state"] == "running"
    p.finish("done", "Finished (2 IDs repaired)")
    w2_done = json.loads((tmp_path / "wave2-status.json").read_text(encoding="utf-8"))
    assert w2_done["state"] == "done"


def test_agy_event_note_extracts_live_progress():
    note = ar.Agy._event_note
    assert note(json.dumps({"event": "init", "conversation_id": "abcdef123456"})) == "session abcdef12"
    assert note(json.dumps({"tool": "run_command", "summary": "Checking xrefs"})) == "run_command: Checking xrefs"
    assert note(json.dumps({"event": "result", "result": {"status": "SUCCESS", "usage": {"total_tokens": 1200}}})) == "result: success (1,200 tok)"
    assert note("not json") is None


def test_sync_with_main_auto_resolves_generated_file_conflicts(repo):
    # Push a conflicting edit to generated docs/reference/ids.md on both origin/main and repair branch.
    a = ar.parse(["--build", NEW, "--repo", str(repo["work"]), "--auto-merge"])
    r = ar.Runner(a, ar.Log(None))
    r.wt = repo["work"]
    (repo["work"] / "docs" / "reference" / "ids.md").write_bytes(b"# IDs from repair\n")
    ar.git(repo["work"], "add", "docs/reference/ids.md", check=True)
    ar.git(repo["work"], "commit", "--quiet", "-m", "repair edit", check=True)
    ar.git(repo["work"], "push", "--quiet", "origin", f"HEAD:refs/heads/{a.branch}", check=True)
    # Now advance origin/main with a conflicting edit to the same generated file.
    wt_main = repo["tmp"] / "main_advance"
    ar.git(repo["work"], "worktree", "add", "--quiet", "--detach", str(wt_main), "origin/main", check=True)
    (wt_main / "docs" / "reference" / "ids.md").write_bytes(b"# IDs from main\n")
    ar.git(wt_main, "add", "docs/reference/ids.md", check=True)
    ar.git(wt_main, "commit", "--quiet", "-m", "main edit", check=True)
    ar.git(wt_main, "push", "--quiet", "origin", "HEAD:refs/heads/main", check=True)
    ar.git(repo["work"], "worktree", "remove", "--force", str(wt_main), check=True)

    assert ar._is_generated_path("docs/reference/mods.md") is True
    assert ar._is_generated_path("docs/reference/FORMAT.md") is False
    assert ar._is_generated_path("db/symbols/combat.json") is False
    assert r.sync_with_main() is True
    assert (repo["work"] / "docs" / "reference" / "ids.md").read_bytes() == b"# IDs from main\n"

    # A non-generated conflict (README.md) must still abort cleanly and return False.
    (repo["work"] / "README.md").write_bytes(b"repair readme\n")
    ar.git(repo["work"], "add", "README.md", check=True)
    ar.git(repo["work"], "commit", "--quiet", "-m", "repair readme", check=True)
    wt_main2 = repo["tmp"] / "main_advance2"
    ar.git(repo["work"], "worktree", "add", "--quiet", "--detach", str(wt_main2), "origin/main", check=True)
    (wt_main2 / "README.md").write_bytes(b"main readme\n")
    ar.git(wt_main2, "add", "README.md", check=True)
    ar.git(wt_main2, "commit", "--quiet", "-m", "main readme", check=True)
    ar.git(wt_main2, "push", "--quiet", "origin", "HEAD:refs/heads/main", check=True)
    ar.git(repo["work"], "worktree", "remove", "--force", str(wt_main2), check=True)
    assert r.sync_with_main() is False
    assert ar.git(repo["work"], "status", "--porcelain", check=True).stdout == ""
