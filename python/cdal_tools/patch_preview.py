"""Opt-in first-batch research alongside Wave 1 checks.

The worker only produces a local proposal. The normal Wave 2 runner owns all
edits, verification and publication. A mismatch or cancellation discards it.
"""

from __future__ import annotations

import hashlib
import json
import os
import re
import shutil
import subprocess
import tempfile
import time
from pathlib import Path


def digest(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def start_preview(run, head, branch, queue_file, prev, image, prev_image) -> str | None:
    """Called only after Wave 1 blockers pass, before waiting for checks."""
    from .patch_day import auto_repair_hook

    o = run.o
    if not (o.auto_merge and o.auto_repair_ai and o.research_during_ci and prev and prev_image):
        return None
    if o.check or o.no_pull_request or o.rehearse or branch != f"build/{run.build}":
        return None
    script = run.repo / "tools" / "auto-repair-ai.py"
    if auto_repair_hook(run.state, run.repo) != script.with_suffix(".ps1") or not script.is_file():
        run.say("CI research skipped. It requires the work repository's built-in repair hook.")
        return None
    try:
        queue = json.loads(Path(queue_file).read_text(encoding="utf-8"))
        if not any(row["tier"] == 0 for row in queue["queue"]):
            return None
        if not re.fullmatch(r"[a-f0-9]{40,64}", head) or (queue["build"], queue["previous_build"]) != (run.build, prev):
            raise ValueError("unrecognized build, queue or head commit")
        folder = Path(tempfile.mkdtemp(prefix="patch-preview-", dir=run.state))
        files = {"queue": Path(queue_file), "new_image": Path(image), "previous_image": Path(prev_image)}
        request = {"build": run.build, "previous": prev, "head": head,
                   "inputs": {name: digest(path) for name, path in files.items()}}
        (folder / "request.json").write_text(json.dumps(request), encoding="utf-8")
        cmd = [run.py, "-u", str(script), "--preview-only", str(folder), "--repo", str(run.repo),
               "--build", run.build, "--previous", prev, "--queue", str(queue_file),
               "--new-image", str(image), "--previous-image", str(prev_image)]
        if any(row.get("tier") == 0 and row.get("enrolled_mods") for row in queue["queue"]):
            cmd.append("--enrolled-only")
        flags = getattr(subprocess, "DETACHED_PROCESS", 0) | getattr(subprocess, "CREATE_NEW_PROCESS_GROUP", 0)
        log = folder / "worker.log"
        with log.open("a", encoding="utf-8") as f:
            subprocess.Popen(cmd, cwd=run.repo, stdin=subprocess.DEVNULL, stdout=f, stderr=subprocess.STDOUT,
                             creationflags=flags, close_fds=True)
        run.say(f"Started read-only tier 0 research during CI. Log: {log}")
        return str(folder)
    except (OSError, KeyError, TypeError, ValueError) as e:
        run.say(f"CI research skipped: {e}")
        return None


def cancel_preview(token: str | None) -> None:
    if token:
        (Path(token) / "cancelled").touch()


def check_active(folder: Path) -> None:
    if (folder / "cancelled").exists():
        raise RuntimeError("CI research cancelled, discarding the proposals")


def snapshot(folder: Path, args, tmp: Path) -> dict:
    """Both the worker and the coordinator use private copies of the same three files."""
    check_active(folder)
    request = json.loads((folder / "request.json").read_text(encoding="utf-8"))
    if (request["build"], request["previous"]) != (args.build, args.previous):
        raise RuntimeError("CI research build changed")
    for key in ("queue", "new_image", "previous_image"):
        src = Path(getattr(args, key))
        path = tmp / (key + src.suffix)
        shutil.copyfile(src, path)
        setattr(args, key, str(path))
    check_inputs(folder, args, request)
    return request


def check_inputs(folder: Path, args, request: dict) -> None:
    check_active(folder)
    for key in ("queue", "new_image", "previous_image"):
        if digest(Path(getattr(args, key))) != request["inputs"][key]:
            raise RuntimeError(f"CI research {key} changed, discarding the proposals")


def save_result(folder: Path, request: dict, tree: str, batch: list, rows, cost: float) -> None:
    check_active(folder)
    doc = {"request": request, "tree": tree, "batch": batch, "proposals": rows, "cost": cost}
    part = folder / "result.part"
    part.write_text(json.dumps(doc), encoding="utf-8")
    part.replace(folder / "result.json")


def load_result(folder: Path, request: dict, tree: str, batch: list, timeout: float) -> dict:
    """Wait only in the detached repair hook. Never hold up Wave 1 or call the model a second time."""
    deadline = time.monotonic() + timeout
    result = folder / "result.json"
    while not result.exists():
        check_active(folder)
        if (folder / "failed").exists() or time.monotonic() >= deadline:
            raise RuntimeError(f"CI research unavailable. Check {folder / 'worker.log'} before retrying")
        time.sleep(1)
    check_active(folder)
    doc = json.loads(result.read_text(encoding="utf-8"))
    if doc["request"] != request or doc["tree"] != tree or doc["batch"] != batch:
        raise RuntimeError("CI research inputs, merged tree or eligible batch changed, discarding the proposals")
    return doc
