"""Faults at each boundary, with a fake origin and simulated GitHub. No external writes."""
import json
import subprocess
from unittest.mock import Mock

import pytest

from cdal_tools import patch_day as pd, patch_delivery as delivery, patch_preview

HEAD = "a" * 40
REPAIR = "b" * 40
SLUG = "owner/project"
BUILD = "1.0.0.2"
BRANCH = "build/" + BUILD
DRAFT = "repair/" + BUILD


class Fake:
    def __init__(self, tmp_path):
        self.run = pd.Run(pd.Options(repo=tmp_path, state_dir=tmp_path / "state"))
        self.run.build = BUILD
        self.run.result = dict(previous_build="1.0.0.1", resolved=500, quarantined=1, build=BUILD)
        self.run.git = self.git
        self.run.gh = self.gh
        self.run.publish_status = Mock()
        self.run.wait_checks = Mock(return_value=True)
        self.refs = {}
        self.prs = {}
        self.fail = ""
        self.pushes = []
        self.created = []
        self.merges = 0

    def git(self, *args, check=False, **kw):
        code, out = 0, HEAD
        if args[0] == "ls-remote":
            ref = args[-1].removeprefix("refs/heads/")
            code = 0 if ref in self.refs else 2
            out = self.refs.get(ref, "") + "\t" + args[-1]
        elif args[0] == "push":
            sha, ref = args[-1].split(":refs/heads/")
            self.pushes.append(ref)
            self.refs[ref] = sha
            if self.fail == ref + "-push":
                raise pd.Failure("connection lost after push")
        elif args[0] == "commit-tree":
            out = REPAIR
        elif args[0] == "fetch" and self.fail == "fetch":
            assert check
            raise pd.Failure("fetch failed")
        elif args[0] == "diff" and self.fail == "changed":
            code = 1
        return subprocess.CompletedProcess(args, code, out, "")

    def gh(self, *args):
        code, out = 0, ""
        if args[1] in ("list", "create"):
            ref = args[args.index("--head") + 1]
            if args[1] == "list":
                out = json.dumps([self.prs[ref]] if ref in self.prs else [])
            else:
                self.created.append(ref)
                if self.fail == ref + "-before":
                    return subprocess.CompletedProcess(args, 1, "", "disconnected")
                out = "https://example.test/" + ref
                self.prs[ref] = dict(state="OPEN", headRefOid=self.refs[ref], url=out, isCrossRepository=False,
                                     baseRefName=args[args.index("--base") + 1], isDraft="--draft" in args)
                if self.fail == ref + "-after":
                    code = 1
        elif args[1] == "merge":
            assert args[-2:] == ("--match-head-commit", HEAD)
            self.merges += 1
            if self.fail != "queued":
                self.prs[BRANCH]["state"] = "MERGED"
            if self.fail == "merge":
                code = 1
        return subprocess.CompletedProcess(args, code, out, "")

    def start(self, image="new", prev_image="old"):
        queue = [dict(tier=0, id=1, name="Test", users=[], nexus_mods=0, why=["missing"], suggestion=None)]
        return delivery.begin(self.run, SLUG, "title", "body", 501, [], queue, image, prev_image)

    def resume(self):
        self.fail = ""
        self.run.o.run_id = "next"
        self.run.result = {}
        return delivery.deliver(self.run, SLUG)


@pytest.mark.parametrize("fail", [BRANCH + "-push", BRANCH + "-before", BRANCH + "-after",
                                  DRAFT + "-push", DRAFT + "-before", DRAFT + "-after", "fetch", "merge"])
def test_resume_after_ambiguous_remote_write(tmp_path, fail):
    f = Fake(tmp_path)
    f.run.o.auto_merge = True
    f.fail = fail
    with pytest.raises(pd.Failure):
        f.start()
    assert delivery.ticket(f.run).exists()
    if fail.startswith(DRAFT) or fail == "fetch":
        assert f.run.result["wave1"] == "merged"
    assert f.resume() == 0
    assert f.pushes == [BRANCH, DRAFT]
    assert len(f.prs) == 2 and f.merges == 1
    assert f.created.count(BRANCH) == 1 + (fail == BRANCH + "-before")
    assert f.created.count(DRAFT) == 1 + (fail == DRAFT + "-before")
    assert f.run.result["run_id"] == "next" and f.run.result["wave2"] == "draft"
    assert not delivery.ticket(f.run).exists()


def test_manual_pr_stays_pending_and_cannot_gain_automerge(tmp_path):
    f = Fake(tmp_path)
    assert f.start() == 0 and f.run.result["pending"]
    f.run.o.auto_merge = True
    assert f.resume() == 0 and f.run.result["pending"]
    assert not f.run.wait_checks.called
    f.prs[BRANCH]["state"] = "MERGED"
    assert f.resume() == 0 and not f.run.result["pending"]
    assert f.created == [BRANCH, DRAFT] and f.merges == 0


def test_healthy_resume_restores_status_after_failed_poll(tmp_path):
    f = Fake(tmp_path)
    f.run.result["published"] = True
    assert f.start() == 0
    finished = f.run.publish_status.call_args
    assert finished.args[0] == "finished"
    # The PR, its detail and the ticket stay unchanged while GitHub is down.
    # Exercise the outer error handler that publishes a failure to the site.
    f.run._main = lambda result: delivery.deliver(f.run, SLUG)
    f.run.gh = Mock(return_value=subprocess.CompletedProcess([], 1, "", "offline"))
    assert f.run.main() == 1
    assert f.run.publish_status.call_args.args[0] == "failed"
    f.run.gh = f.gh
    assert f.resume() == 0
    assert f.run.publish_status.call_args == finished
    assert f.created == [BRANCH, DRAFT] and f.merges == 0


@pytest.mark.parametrize("change", [{"state": "CLOSED"}, {"headRefOid": "e" * 40}, {"baseRefName": "fork"}])
def test_changed_pr_needs_review(tmp_path, change):
    f = Fake(tmp_path)
    f.start()
    f.prs[BRANCH].update(change)
    with pytest.raises(pd.Stop, match="closed or changed"):
        f.resume()
    assert f.run.result["manual_review"] and f.run.result["pending"]
    assert f.created == [BRANCH, DRAFT] and not f.merges


def test_foreign_branch_is_not_overwritten(tmp_path):
    f = Fake(tmp_path)
    f.refs[BRANCH] = "c" * 40
    with pytest.raises(pd.Stop, match="Another commit"):
        f.start()
    assert not f.created and not f.pushes


def test_changed_main_stops_repairs(tmp_path):
    f = Fake(tmp_path)
    f.run.o.auto_merge = True
    f.fail = "changed"
    with pytest.raises(pd.Stop, match="Build data changed"):
        f.start()
    assert f.run.result["wave1"] == "merged" and f.created == [BRANCH]


def test_snapshot_is_immutable_and_checked(tmp_path):
    src = tmp_path / "game.exe"
    src.write_bytes(b"first")
    target = delivery.snapshot(tmp_path / "snapshot", src)
    src.write_bytes(b"second")
    assert delivery.snapshot(tmp_path / "snapshot", src) != target and target.read_bytes() == b"first"
    src.write_bytes(b"first")
    target.write_bytes(b"corrupt")
    with pytest.raises(pd.Failure):
        delivery.snapshot(tmp_path / "snapshot", src)


def test_timed_out_write_is_not_blindly_retried(monkeypatch):
    process = Mock(side_effect=subprocess.TimeoutExpired("git", 180))
    monkeypatch.setattr(subprocess, "run", process)
    monkeypatch.setattr(pd.time, "sleep", Mock())
    assert pd.Run.remote_call(["git", "push"]).returncode == 124
    assert process.call_count == 1
    assert pd.Run.remote_call(["git", "fetch"], retry_read=True).returncode == 124
    assert process.call_count == 3


def test_queued_is_not_merged(tmp_path):
    f = Fake(tmp_path)
    f.run.o.auto_merge = True
    f.fail = "queued"
    assert f.start() == 0 and f.run.result["pending"]
    assert f.created == [BRANCH] and f.run.result["wave1"] == "pr-open"
    f.prs[BRANCH]["state"] = "MERGED"
    assert f.resume() == 0 and f.prs[DRAFT]["baseRefName"] == "main"
    assert f.merges == 1


@pytest.mark.parametrize("passed", [False, True])
def test_changed_during_ci(tmp_path, passed):
    f = Fake(tmp_path)
    f.run.o.auto_merge = True
    f.run.wait_checks.side_effect = lambda *_: f.prs[BRANCH].update(headRefOid="c" * 40) or passed
    with pytest.raises(pd.Stop, match="closed or changed"):
        f.start()
    assert f.created == [BRANCH] and not f.merges


def test_new_base_after_interrupted_draft(tmp_path):
    f = Fake(tmp_path)
    f.fail = DRAFT + "-before"
    with pytest.raises(pd.Failure):
        f.start()
    f.prs[BRANCH]["state"] = "MERGED"
    with pytest.raises(pd.Stop, match="Check the branch"):
        f.resume()
    del f.refs[DRAFT]
    assert f.resume() == 0
    assert f.prs[DRAFT]["baseRefName"] == "main" and f.merges == 0


def test_merged_repair_does_not_stay_open(tmp_path):
    f = Fake(tmp_path)
    f.start()
    f.prs[BRANCH]["state"] = f.prs[DRAFT]["state"] = "MERGED"
    assert f.resume() == 0
    assert "repairs_open" not in f.run.result and "Wave 2 merged" in f.run.result["detail"]


def test_uncertain_launch_does_not_repeat(tmp_path, monkeypatch):
    f = Fake(tmp_path)
    f.run.o.auto_repair_ai = True
    monkeypatch.setattr(delivery, "digest", lambda path: path.stem)
    hook = Mock(side_effect=pd.Failure("interrupted"))
    monkeypatch.setattr(pd, "start_auto_repair_hook", hook)
    f.fail = DRAFT + "-before"
    with pytest.raises(pd.Failure):
        f.start()
    path = delivery.ticket(f.run)
    path.write_text(json.dumps({**json.loads(path.read_text()), "image": str(path), "prev_image": str(path)}))
    saved = f.run.dumps / f"repair-queue-{BUILD}.json"
    saved.write_text("changed")
    with pytest.raises(pd.Failure, match="interrupted"):
        f.resume()
    assert json.loads(saved.read_text())["queue"][0]["name"] == "Test"
    with pytest.raises(pd.Stop, match="interrupted"):
        f.resume()
    assert f.resume() == 0 and hook.call_count == 1
    assert "repair worker log" in f.run.result["detail"]


def test_previous_dump_after_mismatched_disk(tmp_path, monkeypatch):
    f = Fake(tmp_path)
    f.run.dumps.mkdir()
    disk = f.run.dumps / (BUILD + ".exe")
    dump = disk.with_suffix(".cddump")
    disk.touch()
    dump.touch()
    monkeypatch.setattr(pd, "known_image", lambda path, _: path == dump)
    assert f.run.previous_image(BUILD, set()) == dump
    monkeypatch.setattr(pd, "known_image", lambda *_: True)
    disk.with_suffix(".prefer-dump").touch()
    assert f.run.previous_image(BUILD, set()) == dump

@pytest.mark.parametrize("outcome", ["passed", "failed", "changed", "queued", "interrupted", "withheld"])
def test_preview_only_reaches_confirmed_merge(tmp_path, monkeypatch, outcome):
    f = Fake(tmp_path)
    f.run.o.auto_merge = f.run.o.auto_repair_ai = f.run.o.research_during_ci = True
    image = tmp_path / "source.exe"
    image.write_bytes(b"fixture")
    pinned = delivery.snapshot(tmp_path / "inputs", image)
    launched = Mock(return_value=str(tmp_path))
    hook = Mock(return_value=True)
    monkeypatch.setattr(patch_preview, "start_preview", launched)
    monkeypatch.setattr(pd, "start_auto_repair_hook", hook)

    def check(*args):
        assert launched.call_count == 1 and not hook.called
        if outcome == "changed":
            f.prs[BRANCH]["headRefOid"] = "d" * 40
        return outcome != "failed"

    f.run.wait_checks.side_effect = check
    if outcome == "changed":
        with pytest.raises(pd.Stop):
            f.start(pinned, pinned)
    elif outcome == "interrupted":
        f.fail = DRAFT + "-push"
        with pytest.raises(pd.Failure):
            f.start(pinned, pinned)
        assert f.resume() == 0
    elif outcome in ("queued", "withheld"):
        f.fail = "queued"
        assert f.start(pinned, pinned) == 0
        assert not hook.called
        f.prs[BRANCH]["state"] = "MERGED"
        f.run.o.research_during_ci = outcome == "queued"
        assert f.resume() == 0
    else:
        assert f.start(pinned, pinned) == 0
    assert launched.call_count == 1
    if outcome in ("failed", "changed", "withheld"):
        assert not hook.called and (tmp_path / "cancelled").exists()
    else:
        assert hook.call_count == 1 and hook.call_args.kwargs["preview_dir"] == str(tmp_path)
        assert f.prs[DRAFT]["baseRefName"] == "main"


def test_preview_directory_does_not_leak_into_normal_repairs(tmp_path, monkeypatch):
    (tmp_path / "tools").mkdir()
    (tmp_path / "tools" / "auto-repair-ai.ps1").touch()
    monkeypatch.setenv("CDAL_PREVIEW_DIR", "stale")
    monkeypatch.delenv("CDAL_AUTO_REPAIR_AI", raising=False)
    monkeypatch.setattr(pd, "_launch_hook_via_wmi", lambda *a: False)
    process = Mock()
    monkeypatch.setattr(pd.subprocess, "Popen", process)
    args = (tmp_path, tmp_path, BUILD, "old", DRAFT, "url", tmp_path, tmp_path, tmp_path)
    assert pd.start_auto_repair_hook(*args)
    assert "CDAL_PREVIEW_DIR" not in process.call_args.kwargs["env"]
    assert pd.start_auto_repair_hook(*args, preview_dir="confirmed")
    assert process.call_args.kwargs["env"]["CDAL_PREVIEW_DIR"] == "confirmed"
