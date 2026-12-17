"""Recover a completed patch analysis without running the game or repeating remote writes."""

from __future__ import annotations

import hashlib
import json
import re
import shutil
import time
from pathlib import Path

from . import patch_day as pd, patch_preview


def ticket(run) -> Path:
    return run.state / f"patch-pending-{run.build}.json"


def digest(path: Path) -> str:
    sha = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            sha.update(chunk)
    return sha.hexdigest()


def snapshot(folder: Path, image: Path) -> Path:
    """Pin the bytes used for analysis, even if Steam replaces the installed file during CI."""
    folder.mkdir(parents=True, exist_ok=True)
    target = folder / (digest(image) + image.suffix)
    if not target.exists():
        temp = target.with_suffix(".tmp")
        shutil.copyfile(image, temp)
        if digest(temp) != target.stem:
            raise pd.Failure(f"Image changed while copying {image}. Retry after the update settles.")
        temp.replace(target)
    elif digest(target) != target.stem:
        raise pd.Failure(f"Archived input changed: {target}")
    return target


def remote_head(run, branch):
    r = run.git("ls-remote", "--exit-code", "--heads", "origin", f"refs/heads/{branch}")
    if r.returncode == 2:
        return None
    if r.returncode or not re.fullmatch(r"[a-f0-9]{40}", r.stdout.split("\t")[0]):
        raise pd.Failure(f"Cannot check origin/{branch}. Retry when Git is available.")
    return r.stdout.split("\t")[0]


def begin(run, slug, title, body, previous_resolved, blockers, queue, image, prev_image, message=None):
    """Persist inputs, intended commits and both PR descriptions outside the disposable worktree."""
    head = run.git("rev-parse", "HEAD", cwd=run.wt, check=True).stdout.strip()
    data = {"schema": 1, "repo": slug, "build": run.build, "head": head, "title": title, "body": body,
            "result": dict(run.result), "previous_resolved": previous_resolved, "blockers": blockers,
            "queue": queue, "auto_merge": run.o.auto_merge, "auto_repair_ai": run.o.auto_repair_ai,
            "research_during_ci": run.o.research_during_ci,
            "image": str(image), "prev_image": str(prev_image)}
    if getattr(run, "_progress", None):
        data["progress"] = run._progress
    if message:
        # Record the proposed tree before committing. A crash after git commit is recoverable
        # only if the resulting single-parent commit contains exactly the staged changes.
        data["parent"] = data.pop("head")
        data["tree"] = run.git("write-tree", cwd=run.wt, check=True).stdout.strip()
        pd._write_json(ticket(run), data)
        run.git("commit", "--quiet", "-m", message, cwd=run.wt, check=True)
    else:
        pd._write_json(ticket(run), data)
    return deliver(run, slug, data)


def deliver(run, slug, data=None):
    """Only resume work for the same repository and build. Never turn a manual run into AutoMerge."""
    path = ticket(run)
    if data is None:
        if not path.is_file():
            raise pd.Failure(f"No pending delivery for {run.build}.")
        data = json.loads(path.read_text(encoding="utf-8"))
    if data.get("schema") != 1 or data.get("repo") != slug or data.get("build") != run.build:
        raise pd.Failure("Pending patch belongs to another repository/build.")
    if "head" not in data:
        ref = f"refs/heads/build/{run.build}"
        commit = run.git("log", "-1", "--format=%H %T %P", ref, check=True).stdout.strip().split()
        if commit[0] == data["parent"]:
            path.unlink()
            raise pd.Failure("Interrupted before commit. No PR was sent. Run patch day again.")
        if commit[1:] != [data["tree"], data["parent"]]:
            raise pd.Failure(f"Unexpected local commit on {ref}. Check it manually.")
        data["head"] = commit[0]
        pd._write_json(path, data)
    if not re.fullmatch(r"[0-9a-f]{40}", data["head"]):
        raise pd.Failure("Invalid pending commit.")
    run.result.update({**data["result"], "run_id": run.o.run_id, "pending": True})
    if data.get("progress") and not getattr(run, "_progress", None):
        run._progress = data["progress"]
    build = run.build
    branch = f"build/{build}"
    repair = f"repair/{build}"
    state = run.result
    queue = data["queue"]
    prev = state["previous_build"]
    saved = run.dumps / f"repair-queue-{build}.json"
    def restore_queue():
        pd._write_json(saved, {"build": build, "previous_build": prev, "queue": queue})

    if queue and (not saved.exists() or not data.get("repair_head")):
        restore_queue()

    def save():
        data["result"] = dict(state)
        pd._write_json(path, data)

    def cancel_research():
        token = data.pop("preview_dir", None)
        if token:
            state["preview"] = "discarded"
            try:
                patch_preview.cancel_preview(token)
            except OSError as exc:
                run.say(f"Cannot signal the worker ({exc}). Its proposals will not be used.")
            data["auto_repair_ai"] = False

    def manual(why):
        cancel_research()
        state.update(detail=why, manual_review=True, pending=True)
        data["auto_merge"] = False
        data["auto_repair_ai"] = False
        save()
        raise pd.Stop(why, state=state.get("wave1", "manual"))

    def ensure_pr(ref, base, title, body, head, key, draft=False, *, merged_base=False):
        # A committed branch alone is not evidence that the PR exists. Read before every retry.
        r = run.gh("pr", "list", "--repo", slug, "--head", ref, "--state", "all", "--limit", "100",
                   "--json", "url,state,headRefOid,baseRefName,isCrossRepository,isDraft")
        if r.returncode:
            raise pd.Failure(f"Could not reconcile {ref} with GitHub. Retry with -Resume.")
        prs = [p for p in json.loads(r.stdout) if not p["isCrossRepository"]]
        expected_url = state.get(key)
        if expected_url:
            prs = [p for p in prs if p["url"] == expected_url]
            if not prs:
                manual(f"The recorded PR for {ref} is no longer visible. Check {expected_url}.")
        if prs:
            pr = next((p for p in prs if p["state"] == "OPEN"), prs[0])
            # Once the draft was handed off, changes by its reviewers are expected. Never
            # start a worker on a changed head. A retarget to main after a merge is normal.
            handed_off = draft and expected_url and state.get("repair_hook") in {"started", "manual", "off"}
            base_ok = pr["baseRefName"] == base or (merged_base and pr["baseRefName"] == "main")
            if pr["state"] == "CLOSED" or not base_ok or (pr["headRefOid"] != head and not handed_off):
                manual(f"{ref} was closed or changed. Review {pr['url']} before continuing.")
            if pr["state"] == "OPEN" and bool(pr["isDraft"]) != draft and not handed_off:
                manual(f"Draft status changed on {pr['url']}. Review it manually.")
            url = pr["url"]
        else:
            remote = remote_head(run, ref)
            if merged_base and base != "main":
                if remote is not None:
                    manual(f"Wave 1 merged after pushing {ref}. Check the branch before opening a PR on main.")
                return None, False  # no draft or remote branch yet, rebuild on verified main
            if remote and remote != head:
                manual(f"Another commit owns origin/{ref}. Review the branch before continuing.")
            if remote is None:
                # An exact source SHA and a non-forced push avoid switching or resetting local branches.
                run.git("push", "--quiet", "origin", f"{head}:refs/heads/{ref}", check=True)
            body_file = run.state / f"patch-{build}-{key}.md"
            body_file.write_text(body, encoding="utf-8")
            r = run.gh("pr", "create", "--repo", slug, "--base", base, "--head", ref, "--title", title,
                       "--body-file", str(body_file), *(["--draft"] if draft else []))
            if r.returncode or not r.stdout.strip():
                raise pd.Failure(f"PR creation for {ref} unconfirmed. Retry with -Resume. Body: {body_file}")
            url = r.stdout.strip().splitlines()[-1]
            pr = {"state": "OPEN"}
        if not expected_url:
            state[key] = url
            state[key + "_at"] = pd.datetime.now().astimezone().isoformat(timespec="seconds")
            save()
            run.gh("pr", "edit", url, "--add-label", "game-update")
            run.say(f"Pull request: {url}")
        return url, pr["state"] == "MERGED"

    if state.get("preview") == "starting":
        state["preview"] = "manual"
        manual("CI research launch was interrupted. Check the worker log before retrying.")
    save()
    url, merged = ensure_pr(branch, "main", data["title"], data["body"], data["head"], "pr_url")
    state["wave1"] = "merged" if merged else "pr-open"
    run.status.plan("Commit and push build branch", "done", branch)
    run.status.plan("Pull request", "done", url)
    save()
    blockers = list(data["blockers"])
    auto = data["auto_merge"] and run.o.auto_merge
    image, prev_image = Path(data["image"]), Path(data["prev_image"])
    if not merged and auto and not blockers and not data.get("ci_checked"):
        run.status.plan("Merge", "running", "waiting for CI")
        state["ci_started_at"] = pd.datetime.now().astimezone().isoformat(timespec="seconds")
        if (queue and data.get("research_during_ci") and run.o.research_during_ci
                and data["auto_repair_ai"] and run.o.auto_repair_ai and not state.get("preview")):
            state["preview"] = "starting"
            save()
            restore_queue()
            if any(not p.is_file() or digest(p) != p.stem for p in (image, prev_image)):
                manual("A saved image changed before CI research. Review it manually.")
            data["preview_dir"] = patch_preview.start_preview(run, data["head"], branch, saved, prev,
                                                              image, prev_image)
            state["preview"] = "started" if data["preview_dir"] else "skipped"
            save()
        start = time.monotonic()
        try:
            passed = run.wait_checks(url, data["head"])
        except Exception:
            cancel_research()
            save()
            raise
        if not passed:
            cancel_research()
        state["ci_seconds"] = round(time.monotonic() - start, 2)
        state["ci_finished_at"] = pd.datetime.now().astimezone().isoformat(timespec="seconds")
        data["ci_checked"] = True
        data["blockers"] = ["check the merge outcome on GitHub"] if passed else ["CI failed or didn't finish"]
        save()  # an ambiguous merge is reconciled by reading the PR on the next pass
        def recheck():
            return ensure_pr(branch, "main", data["title"], data["body"], data["head"], "pr_url")[1]

        merged = recheck()
        if passed and not merged:
            r = run.gh("pr", "merge", url, "--squash", "--match-head-commit", data["head"])
            if r.returncode:
                cancel_research()
                save()
                raise pd.Failure(f"Merge unconfirmed for {url}. Retry with -Resume.")
            merged = recheck()
        if merged:
            state["wave1"] = "merged"
            data["blockers"] = []
        save()
        blockers = data["blockers"]
    run.status.plan("Merge", "done" if merged else "todo", "" if merged else "; ".join(blockers))
    repair_url = state.get("repair_pr_url")
    if not merged and data.get("ci_checked") and blockers == ["check the merge outcome on GitHub"]:
        state.update(state="pr-open", detail=f"Waiting for GitHub to confirm the merge of {url}.")
        save()
        run.say(state["detail"])
        return 0
    if data.get("preview_dir") and not (merged and run.o.research_during_ci and run.o.auto_repair_ai):
        cancel_research()
        save()
    if queue:
        state["wave2"] = "pending"
        save()
        run.status.plan("Repair queue (wave 2)", "running", f"{len(queue)} IDs")
        def draft_status():
            return ensure_pr(repair, data["repair_base"], pd.wave2_title(build, queue), data["repair_body"],
                             data["repair_head"], "repair_pr_url", draft=True, merged_base=merged)

        if data.get("repair_head"):
            repair_url, repaired = draft_status()
        if not repair_url:
            parent = data["head"]
            base = branch
            if merged:
                run.git("fetch", "--quiet", "origin", "main", check=True)
                parent = run.git("rev-parse", "origin/main", check=True).stdout.strip()
                base = "main"
                name = f"db/builds/{build}.json"
                run.git("cat-file", "-e", f"{parent}:{name}", check=True)
                if run.git("diff", "--quiet", parent, data["head"], "--", name).returncode:
                    manual(f"Build data changed on main. Review the saved repair queue for {build}.")
            tree = run.git("rev-parse", f"{parent}^{{tree}}", check=True).stdout.strip()
            data["repair_head"] = run.git("commit-tree", tree, "-p", parent, "-m",
                                          f"Start repairs for {build}", check=True).stdout.strip()
            from . import pitfalls

            data["repair_base"] = base
            ep = pitfalls.enrolled_pitfalls(run.wt / "db", run.wt / "docs" / "pitfalls" / "README.md") if run.wt else []
            data["repair_body"] = pd.wave2_body(build, queue, url, saved.name, ep)
            save()
            repair_url, repaired = draft_status()
        state["wave2"] = "merged" if repaired else "draft"
        save()
        run.status.plan("Repair queue (wave 2)", "done", repair_url)
        if state.get("repair_hook") == "starting":
            state["repair_hook"] = "manual"
            manual("Repair launch was interrupted. Check its log before starting a worker manually.")
        if not repaired and not state.get("repair_hook") and data["auto_repair_ai"] and run.o.auto_repair_ai:
            if merged and data["repair_base"] != "main":
                manual(f"Check the draft base and inputs after the merge before starting repairs on {repair_url}.")
            restore_queue()
            if any(not p.is_file() or digest(p) != p.stem for p in (image, prev_image)):
                manual("A saved image changed. Review the repair inputs manually.")
            state["repair_hook"] = "starting"
            save()  # never start a second paid job after an interrupted launch
            run.status.plan("Auto-Repair AI (wave 2)", "running", "starting...",
                            log=run.state / f"auto-repair-ai-{build}.log")
            launched = pd.start_auto_repair_hook(run.state, saved, build, prev, repair, repair_url, image, prev_image,
                                                 run.repo, run.say, preview_dir=data.get("preview_dir"),
                                                 auto_merge=bool(auto), all_tiers=bool(auto))
            state["repair_hook"] = "started" if launched else "manual"
            save()
            if not launched:
                run.status.plan("Auto-Repair AI (wave 2)", "failed", "repair hook did not start")
                manual("Repair hook did not start. Check its log and run the worker manually.")
        state.setdefault("repair_hook", "off")
        if repaired:
            repair_url = None
            for key in ("repairs_open", "tier0", "tier1"):
                state.pop(key, None)
    elif not queue:
        state["wave2"] = "unneeded"
        run.status.plan("Repair queue (wave 2)", "skipped", "nothing quarantined or broken")
    detail = pd.finished_detail(merged, auto, blockers, url, state["resolved"], data["previous_resolved"],
                                queue, repair_url)
    if state["wave2"] == "merged":
        detail += " Wave 2 merged."
    if state.get("preview") == "discarded":
        detail += " CI research discarded. Check the worker log before restarting manually."
    if state.get("repair_hook") == "manual":
        detail += " Check the repair worker log before starting it manually."
    extra = pd.repairs_fields(state.get("quarantined") or 0, queue, repair_url)
    state.update(extra)
    state.update(state=state["wave1"], detail=detail, pending=not merged)
    run.say(detail)
    # A previous poll may have published "failed" without changing this ticket.
    # patch-status.ps1 compares the last successful state, detail and repair fields.
    run.publish_status("finished", detail, extra)
    save()
    if merged:
        path.unlink()
    return 0
