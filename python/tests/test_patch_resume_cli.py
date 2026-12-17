"""Replay both sides of the watcher/CLI handoff without Steam, a live checkout or GitHub."""
import json
import subprocess
from functools import partial
from unittest.mock import Mock

import pytest

from cdal_tools import cli, patch_day as pd, patch_delivery as delivery
from test_patch_delivery import BRANCH, HEAD, Fake, SLUG
from test_patch_replay import NEW, replay


@pytest.fixture
def offline_cli(tmp_path, monkeypatch):
    monkeypatch.setenv("CDAL_GAME_SLOT_FILE", str(tmp_path / "slot.txt"))
    candidate, calls = replay(tmp_path, monkeypatch)
    remote = Fake(tmp_path)
    monkeypatch.setattr(pd, "Options", partial(pd.Options, repo=tmp_path, state_dir=candidate.state, temp=tmp_path))
    which = pd.shutil.which
    monkeypatch.setattr(pd.shutil, "which", lambda name: "fake-gh" if name == "gh" else which(name))

    def git(*args, **kwargs):
        parent, tree = "c" * 40, "d" * 40
        if args == ("remote", "get-url", "origin"):
            return subprocess.CompletedProcess(args, 0, f"https://github.com/{SLUG}.git\n", "")
        if args == ("rev-parse", "HEAD"):
            return subprocess.CompletedProcess(args, 0, parent, "")
        if args == ("write-tree",):
            return subprocess.CompletedProcess(args, 0, tree, "")
        if args == ("log", "-1", "--format=%H %T %P", f"refs/heads/{BRANCH}"):
            return subprocess.CompletedProcess(args, 0, f"{HEAD} {tree} {parent}\n", "")
        if args[0] == "commit":
            saved = json.loads(delivery.ticket(remote.run).read_text(encoding="utf-8"))
            assert (saved["parent"], saved["tree"]) == (parent, tree)
        return remote.git(*args, **kwargs)

    def checkout(run):
        run.wt, run.logs = candidate.wt, candidate.logs

    monkeypatch.setattr(pd.Run, "make_worktree", checkout)
    monkeypatch.setattr(pd.Run, "git", staticmethod(git))
    monkeypatch.setattr(pd.Run, "gh", staticmethod(remote.gh))
    monkeypatch.setattr(pd.Run, "cdal", staticmethod(candidate.cdal))
    monkeypatch.setattr(pd.Run, "candidate_tests", Mock())
    monkeypatch.setattr(pd.Run, "issue", Mock(return_value=None))
    for name in ("check_game", "publish_status", "dumper", "update_packs", "remove_worktree", "archive_worktree"):
        monkeypatch.setattr(pd.Run, name, getattr(candidate, name))

    def invoke(run_id, *flags):
        return cli.main(["patch-day", "--game-dir", str(tmp_path / "game"), "--no-progress-window",
                         "--run-id", run_id, *flags])

    return remote, candidate, calls, invoke


@pytest.mark.parametrize("busy", ["slot", "game"])
def test_busy_game_defers_before_publication_or_scans(offline_cli, tmp_path, monkeypatch, busy):
    remote, candidate, calls, invoke = offline_cli
    slot = tmp_path / "slot.txt"
    if busy == "slot":
        slot.write_text("manual test")
    else:
        monkeypatch.setattr(pd.Game, "find", staticmethod(lambda: pd.Game(123)))
    assert invoke("busy") == pd.EXIT_BUSY
    candidate.publish_status.assert_not_called()
    candidate.check_game.assert_not_called()
    assert not any(args[0] == "resolve" for args in calls)
    assert not remote.created
    if busy == "slot":
        assert slot.read_text() == "manual test"
    else:
        assert not slot.exists()


def test_launch_during_scan_ends_running_status_and_releases_slot(offline_cli, tmp_path):
    remote, candidate, calls, invoke = offline_cli
    slot = tmp_path / "slot.txt"

    def game_started(*args):
        assert slot.exists()
        raise pd.Stop("game started during scan", pd.EXIT_BUSY)

    candidate.check_game.side_effect = game_started
    assert invoke("late") == pd.EXIT_BUSY
    assert [c.args[0] for c in candidate.publish_status.call_args_list] == ["running", "running", "failed"]
    assert candidate.publish_status.call_args_list[1].kwargs["progress"]["stage"] == "initial"
    assert not slot.exists() and not remote.created


@pytest.mark.parametrize("flags,pr", [(("--resume",), "MERGED"), ((), "MERGED"), (("--resume",), "CLOSED")])
def test_next_cli_invocation_recovers_the_pending_ticket(offline_cli, monkeypatch, flags, pr):
    remote, candidate, calls, invoke = offline_cli
    ticket = candidate.state / f"patch-pending-{NEW}.json"
    result = candidate.state / "patch-day-result.json"
    assert invoke("first") == 0
    first = json.loads(result.read_text(encoding="utf-8"))
    assert first["run_id"] == "first" and first["pending"] and first["state"] == "pr-open"
    assert ticket.is_file() and any(args[0] == "patch-analyze" for args in calls)
    assert candidate.check_game.call_count == 1
    old_writes = (list(remote.pushes), list(remote.created))
    remote.prs[BRANCH]["state"] = pr
    for name in ("make_worktree", "check_game", "cdal", "wait_checks"):
        monkeypatch.setattr(pd.Run, name, Mock(side_effect=AssertionError(f"unexpected {name} during resume")))
    assert invoke("second", "--auto-merge", *flags) == 0
    second = json.loads(result.read_text(encoding="utf-8"))
    assert (second["run_id"], second["build"], second["exit_code"]) == ("second", NEW, 0)
    assert (remote.pushes, remote.created) == old_writes and remote.merges == 0
    if pr == "MERGED":
        assert second["state"] == "merged" and not second["pending"] and not ticket.exists()
    else:
        assert second["manual_review"] and second["pending"] and ticket.is_file()


def test_rehearsal_never_delivers_an_existing_ticket(offline_cli, monkeypatch):
    remote, candidate, calls, invoke = offline_cli
    assert remote.start() == 0
    ticket = delivery.ticket(remote.run)
    saved = ticket.read_bytes()
    deliver = Mock(side_effect=AssertionError("rehearsal must not reconcile with GitHub"))
    monkeypatch.setattr(delivery, "deliver", deliver)
    monkeypatch.setattr(pd.Run, "gh", Mock(side_effect=AssertionError("unexpected GitHub call")))
    assert invoke("practice", "--rehearse", "--auto-merge") == 0
    result = json.loads((candidate.state / "patch-day-result.json").read_text(encoding="utf-8"))
    assert result["state"] == "rehearsed" and result["run_id"] == "practice"
    assert any(args[0] == "patch-analyze" for args in calls)
    assert invoke("invalid", "--rehearse", "--resume") == 2
    assert ticket.read_bytes() == saved
    deliver.assert_not_called()
    candidate.check_game.assert_not_called()
    candidate.publish_status.assert_not_called()
