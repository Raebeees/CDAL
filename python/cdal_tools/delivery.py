"""Verify downloaded data releases and project only public receipts into the Hub.

The work repository's data-delivery branch contains one JSON file. Its generation is the
last commit changing release inputs, so unrelated pushes leave receipts valid. The private
commit, logs, branch names and unmatched records must never be copied into Pages.
"""
from __future__ import annotations

from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
from urllib.request import Request, urlopen

BRANCH = "data-delivery"
BUILD = re.compile(r"[0-9]{1,5}(?:\.[0-9]{1,5}){3}")
SHA = re.compile(r"[0-9a-f]{40}")
DIGEST = re.compile(r"[0-9a-f]{64}")


def generation(root: Path) -> str:
    value = subprocess.check_output(
        ["git", "-C", str(root), "log", "-1", "--format=%H", "--", "db/builds/*.json", "db/symbols/*.json"],
        text=True).strip()
    if not SHA.fullmatch(value):
        raise ValueError("No data revision")
    return value


def receipt(build: str, record: dict | None) -> dict:
    """Strict field projection. Never serialize the raw ledger or unchecked GitHub data."""
    if not BUILD.fullmatch(build):
        raise ValueError("Invalid game build")
    result = {"build": build, "state": "unknown"}
    if not isinstance(record, dict) or record.get("build") != build:
        return result
    state = record.get("state")
    if state in ("checking", "publishing", "failed"):
        return {**result, "state": state}
    if state != "available" or not all(isinstance(record.get(k), str) and pattern.fullmatch(record[k])
                                       for k, pattern in (("revision", SHA), ("zip_sha256", DIGEST),
                                                          ("catalog_sha256", DIGEST))):
        return result
    return {**result, "state": "available", **{k: record[k] for k in ("revision", "zip_sha256", "catalog_sha256")}}


def read_ledger(root: Path, repository: str, token: str) -> dict:
    request = Request(f"https://api.github.com/repos/{repository}/contents/delivery.json?ref={BRANCH}",
                      headers={"Authorization": "Bearer " + token, "Accept": "application/vnd.github.raw+json"})
    with urlopen(request, timeout=30) as response:
        doc = json.loads(response.read(16384))
    if (isinstance(doc, dict) and doc.get("repository") == os.environ.get("PUBLIC_REPO", "")
            and doc.get("generation") == generation(root)
            and isinstance(doc.get("records"), dict)):
        return doc["records"]
    return {}


def project(data: dict, builds: list[str], records: dict) -> None:
    """Overlay delivery on the compatibility snapshot without changing the catalog or BSX gates."""
    game = data["latest_game"]
    latest = game["version"]
    visible = [receipt(b, records.get(b)) for b in builds if BUILD.fullmatch(b)]
    if not BUILD.fullmatch(latest):
        return
    if latest not in builds:
        state = "checking" if game.get("patch_day") in ("running", "failed", "finished") else "unknown"
        visible.insert(0, {"build": latest, "state": state})
    state = next(r["state"] for r in visible if r["build"] == latest)
    data["delivery"] = visible
    game["delivery"] = state
    if state != "available":
        game.update(cdal_update_pending=True, repairs_in_progress=False)


def still_published(record: dict) -> bool:
    """Check that the previously downloaded assets still exist on the public release."""
    build = record["build"]
    tag = f"data-{build}"
    request = Request(f"https://api.github.com/repos/cdal-dev/CDAL/releases/tags/{tag}",
                      headers={"Accept": "application/vnd.github+json"})
    with urlopen(request, timeout=15) as response:
        release = json.loads(response.read(1024 * 1024))
    if (not isinstance(release, dict) or release.get("tag_name") != tag or release.get("draft") is not False
            or not isinstance(release.get("assets"), list)):
        return False
    for name, key in ((f"CDAL-data-{build}.zip", "zip_sha256"), ("ids.json.gz", "catalog_sha256")):
        assets = [a for a in release["assets"] if isinstance(a, dict) and a.get("name") == name]
        if (len(assets) != 1 or assets[0].get("state") != "uploaded"
                or assets[0].get("digest") != "sha256:" + record[key]):
            return False
    return True


def apply_to_site(data: dict, builds: list[str], root: Path) -> None:
    try:
        # Never project a work-repository SHA, even if a private installation lacks a public mirror.
        records = (read_ledger(root, os.environ["GITHUB_REPOSITORY"], os.environ["GH_TOKEN"])
                   if os.environ.get("PUBLIC_REPO") == "cdal-dev/CDAL" else {})
    except (OSError, ValueError, subprocess.SubprocessError):
        print("::warning::Delivery state unreadable. Showing unknown until the next refresh.")
        records = {}
    for build in builds:
        if not BUILD.fullmatch(build):
            continue
        row = receipt(build, records.get(build))
        if row["state"] == "available":
            try:
                if still_published(row):
                    continue
            except (OSError, ValueError):
                pass
            print(f"::warning::Could not confirm public assets for {build}. Showing unknown.")
            records.pop(build, None)
    project(data, builds, records)


def _sha(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def verify(build: str, revision: str) -> dict:
    """Download both public assets afresh. A tag or a successful upload alone is insufficient."""
    if not BUILD.fullmatch(build) or not SHA.fullmatch(revision):
        raise ValueError("Invalid release identity")
    tag = f"data-{build}"
    archive = f"CDAL-data-{build}.zip"
    names = (archive, "ids.json.gz")
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run(["gh", "release", "download", tag, "--dir", tmp, "--pattern", archive, "--pattern",
                        names[1]], check=True, timeout=180)
        release = json.loads(subprocess.check_output(
            ["gh", "api", f"repos/{os.environ.get('GH_REPO') or os.environ['GITHUB_REPOSITORY']}/releases/tags/{tag}"],
            timeout=30))
        if release.get("tag_name") != tag or release.get("draft") is not False:
            raise ValueError(f"{tag} is not published")
        hashes = []
        for name in names:
            expected = _sha(Path(name))
            assets = [a for a in release["assets"] if a["name"] == name]
            if (len(assets) != 1 or assets[0].get("state") != "uploaded"
                    or assets[0].get("digest") != "sha256:" + expected or _sha(Path(tmp) / name) != expected):
                raise ValueError(f"{tag}: {name} has not been verified")
            hashes.append(expected)
    return receipt(build, {"build": build, "state": "available", "revision": revision,
                           "zip_sha256": hashes[0], "catalog_sha256": hashes[1]})


def _api(method: str, path: str, body: dict) -> dict:
    url = f"repos/{os.environ['GITHUB_REPOSITORY']}/git/{path}"
    return json.loads(subprocess.check_output(["gh", "api", "--method", method, url, "--input", "-"],
                                              input=json.dumps(body).encode(), timeout=45))


def save_ledger(doc: dict) -> None:
    """Publish a single-file, parentless tree. The data-release workflow serializes writers."""
    tree = _api("POST", "trees", {"tree": [{"path": "delivery.json", "mode": "100644", "type": "blob",
                                            "content": json.dumps(doc, sort_keys=True)}]})
    commit = _api("POST", "commits", {"message": "Data delivery status", "tree": tree["sha"], "parents": []})
    ref = f"heads/{BRANCH}"
    try:
        _api("PATCH", f"refs/{ref}", {"sha": commit["sha"], "force": True})
    except subprocess.CalledProcessError:
        # The first publication creates this branch. Failure on an existing branch must stop the job.
        _api("POST", "refs", {"ref": f"refs/{ref}", "sha": commit["sha"]})


def main(args: list[str]) -> None:
    step, *builds = args
    folder = Path(os.environ["RUNNER_TEMP"]) / "cdal-delivery"
    if step == "verify":
        build, revision = builds
        result = verify(build, revision)
        print(f"{datetime.now(timezone.utc).isoformat()} Verified both downloads for {build}.")
        (folder / f"{build}.json").write_text(json.dumps(result), encoding="utf-8")
        return
    if not builds or any(not BUILD.fullmatch(b) for b in builds):
        raise ValueError("Invalid data release selection")
    path = folder / "pending.json"
    if step == "begin":
        folder.mkdir()
        root = Path.cwd()
        try:
            records = read_ledger(root, os.environ["GITHUB_REPOSITORY"], os.environ["GH_TOKEN"])
        except OSError as exc:
            if getattr(exc, "code", None) != 404:
                raise
            records = {}
        for b in builds:
            records[b] = {"build": b, "state": "publishing"}
        doc = {"repository": os.environ.get("PUBLIC_REPO", ""), "generation": generation(root), "records": records}
        save_ledger(doc)
        path.write_text(json.dumps(doc), encoding="utf-8")
    elif step == "record":
        # Immediately publish a single verified build's receipt (newest build first) before older builds finish.
        if not path.is_file():
            return
        doc = json.loads(path.read_text(encoding="utf-8"))
        changed = False
        for b in builds:
            file = folder / f"{b}.json"
            if not file.is_file():
                continue
            result = receipt(b, json.loads(file.read_text(encoding="utf-8")))
            if result["state"] == "available":
                doc["records"][b] = result
                changed = True
        if changed:
            save_ledger(doc)
            path.write_text(json.dumps(doc), encoding="utf-8")
    elif step == "finish":
        doc = json.loads(path.read_text(encoding="utf-8"))
        failed = []
        for b in builds:
            file = folder / f"{b}.json"
            result = receipt(b, json.loads(file.read_text(encoding="utf-8")) if file.exists() else None)
            if result["state"] != "available":
                failed.append(b)
                result = {"build": b, "state": "failed"}
            doc["records"][b] = result
        save_ledger(doc)
        if failed:
            raise SystemExit("Delivery unverified for " + ", ".join(failed))
    else:
        raise ValueError("Unknown delivery step")


if __name__ == "__main__":
    main(sys.argv[1:])
