"""Offline release checks. No real repository, release or workflow is contacted."""
import hashlib
import io
import json
from pathlib import Path
import subprocess

import pytest

from cdal_tools import delivery, site_hub


BUILD = "1.0.0.4000"
OTHER = "1.0.0.3999"
REV = "a" * 40
OK = {"build": BUILD, "state": "available", "revision": REV,
      "zip_sha256": "1" * 64, "catalog_sha256": "2" * 64}


def test_project_only_verified_public_information():
    data = {"latest_game": {"version": BUILD, "cdal_update_pending": False, "repairs_in_progress": True}}
    delivery.project(data, [BUILD, OTHER], {BUILD: {**OK, "log": "private", "url": "private"}, OTHER: OK})
    assert data["delivery"] == [OK, {"build": OTHER, "state": "unknown"}]
    assert data["latest_game"]["delivery"] == "available"
    assert data["latest_game"]["repairs_in_progress"]
    assert "private" not in json.dumps(data)


@pytest.mark.parametrize("record", [None, "private", {"state": "available"}, {**OK, "revision": "private"},
                                    {**OK, "catalog_sha256": None}, {**OK, "zip_sha256": "1" * 63}])
def test_bad_proof_never_claims_availability(record):
    assert delivery.receipt(BUILD, record) == {"build": BUILD, "state": "unknown"}


def test_delayed_refresh_cannot_reuse_old_receipt(tmp_path, monkeypatch):
    doc = {"repository": "cdal-dev/CDAL", "generation": "9" * 40, "records": {BUILD: OK}}
    monkeypatch.setattr(delivery, "urlopen", lambda *a, **k: io.BytesIO(json.dumps(doc).encode()))
    monkeypatch.setattr(delivery, "generation", lambda root: "8" * 40)
    monkeypatch.setenv("GITHUB_REPOSITORY", "work/repo")
    monkeypatch.setenv("PUBLIC_REPO", "cdal-dev/CDAL")
    monkeypatch.setenv("GH_TOKEN", "test")
    data = {"latest_game": {"version": BUILD, "cdal_update_pending": False, "repairs_in_progress": True}}
    delivery.apply_to_site(data, [BUILD], tmp_path)
    assert data["latest_game"]["cdal_update_pending"]
    assert not data["latest_game"]["repairs_in_progress"]
    assert "Download status unknown" in site_hub._pending_notice(data["latest_game"])
    doc["generation"] = "8" * 40
    assert delivery.read_ledger(tmp_path, "work/repo", "test") == {BUILD: OK}


def test_error_and_private_only_publication_do_not_leak(monkeypatch, tmp_path):
    monkeypatch.setenv("PUBLIC_REPO", "")
    monkeypatch.setattr(delivery, "read_ledger", lambda *a: {BUILD: OK})
    data = {"latest_game": {"version": BUILD}}
    delivery.apply_to_site(data, [BUILD], tmp_path)
    assert data["delivery"] == [{"build": BUILD, "state": "unknown"}]
    monkeypatch.setenv("PUBLIC_REPO", "cdal-dev/CDAL")
    monkeypatch.setenv("GITHUB_REPOSITORY", "work/repo")
    monkeypatch.setenv("GH_TOKEN", "test")

    def fail(*args):
        raise OSError("private")
    monkeypatch.setattr(delivery, "read_ledger", fail)
    delivery.apply_to_site(data, [BUILD], tmp_path)
    assert data["delivery"] == [{"build": BUILD, "state": "unknown"}]
    assert "private" not in json.dumps(data)


@pytest.mark.parametrize("fault", ["", "missing_catalog", "old_zip", "draft", "bad_digest"])
def test_verify_requires_public_download_and_both_hashes(monkeypatch, tmp_path, fault):
    monkeypatch.chdir(tmp_path)
    monkeypatch.setenv("GH_REPO", "org/public")
    names = [f"CDAL-data-{BUILD}.zip", "ids.json.gz"]
    release = {"tag_name": f"data-{BUILD}", "draft": fault == "draft", "assets": []}
    for name in names:
        Path(name).write_bytes(name.encode())
        if name == names[1] and fault == "missing_catalog":
            continue
        digest = hashlib.sha256(name.encode()).hexdigest()
        release["assets"].append({"name": name, "digest": "sha256:" + digest, "state": "uploaded"})
    if fault == "bad_digest":
        release["assets"][0]["digest"] = "sha256:" + "f" * 64

    def fake_download(args, **kw):
        assert args[:4] == ["gh", "release", "download", "data-" + BUILD]
        for name in names:
            content = b"old" if name == names[0] and fault == "old_zip" else name.encode()
            (Path(args[args.index("--dir") + 1]) / name).write_bytes(content)

    def fake_api(args, **kw):
        assert args == ["gh", "api", f"repos/org/public/releases/tags/data-{BUILD}"]
        return json.dumps(release).encode()

    monkeypatch.setattr(subprocess, "run", fake_download)
    monkeypatch.setattr(subprocess, "check_output", fake_api)
    if fault:
        with pytest.raises(ValueError):
            delivery.verify(BUILD, REV)
    else:
        verified = delivery.verify(BUILD, REV)
        assert verified["revision"] == REV and verified["state"] == "available"
        assert verified["catalog_sha256"] == hashlib.sha256(names[1].encode()).hexdigest()


def test_failure_per_build_retry_retains_success(monkeypatch, tmp_path):
    monkeypatch.setenv("RUNNER_TEMP", str(tmp_path))
    monkeypatch.setenv("GITHUB_REPOSITORY", "work/repo")
    monkeypatch.setenv("GH_TOKEN", "test")
    monkeypatch.setattr(delivery, "generation", lambda root: "9" * 40)
    ledger = {}
    monkeypatch.setattr(delivery, "read_ledger", lambda *args: ledger.copy())
    monkeypatch.setattr(delivery, "save_ledger", lambda d: ledger.update(d["records"]))
    monkeypatch.setattr(delivery, "verify", lambda b, revision: {**OK, "build": b})
    delivery.main(["begin", BUILD, OTHER])
    assert ledger[BUILD]["state"] == ledger[OTHER]["state"] == "publishing"
    delivery.main(["verify", BUILD, REV])
    with pytest.raises(SystemExit, match=f"unverified for {OTHER}"):
        delivery.main(["finish", BUILD, OTHER])
    assert ledger[BUILD] == OK and ledger[OTHER] == {"build": OTHER, "state": "failed"}
    monkeypatch.setenv("RUNNER_TEMP", str(tmp_path / "retry"))
    (tmp_path / "retry").mkdir()
    delivery.main(["begin", OTHER])
    delivery.main(["verify", OTHER, REV])
    delivery.main(["finish", OTHER])
    assert ledger[BUILD] == OK and ledger[OTHER] == {**OK, "build": OTHER}


def test_record_publishes_verified_build_immediately_before_older_builds_finish(monkeypatch, tmp_path):
    monkeypatch.setenv("RUNNER_TEMP", str(tmp_path))
    monkeypatch.setenv("GITHUB_REPOSITORY", "work/repo")
    monkeypatch.setenv("GH_TOKEN", "test")
    monkeypatch.setattr(delivery, "generation", lambda root: "9" * 40)
    snapshots = []
    ledger = {}

    def fake_save(doc):
        ledger.update(doc["records"])
        snapshots.append(dict(doc["records"]))

    monkeypatch.setattr(delivery, "read_ledger", lambda *args: ledger.copy())
    monkeypatch.setattr(delivery, "save_ledger", fake_save)
    monkeypatch.setattr(delivery, "verify", lambda b, revision: {**OK, "build": b})
    delivery.main(["begin", BUILD, OTHER])
    delivery.main(["verify", BUILD, REV])
    delivery.main(["record", BUILD])
    # Latest build is already published as available while older build is still publishing.
    assert snapshots[-1][BUILD] == OK
    assert snapshots[-1][OTHER]["state"] == "publishing"
    delivery.main(["verify", OTHER, REV])
    delivery.main(["finish", BUILD, OTHER])
    assert snapshots[-1][BUILD] == OK and snapshots[-1][OTHER] == {**OK, "build": OTHER}


def test_single_file_branch_publication(monkeypatch):
    calls = []

    def mock_api(method, path, body):
        calls.append((method, path, body))
        if method == "PATCH":
            raise subprocess.CalledProcessError(1, ["gh"])
        return {"sha": "1" * 40}
    monkeypatch.setattr(delivery, "_api", mock_api)
    delivery.save_ledger({"records": {BUILD: OK}})
    assert [c[1] for c in calls] == ["trees", "commits", "refs/heads/data-delivery", "refs"]
    assert calls[0][2]["tree"][0]["path"] == "delivery.json"
    assert calls[1][2]["parents"] == []
    assert calls[3][2]["ref"] == "refs/heads/data-delivery"


@pytest.mark.parametrize("change", ["none", "removed", "draft", "replaced", "unreadable"])
def test_hub_rechecks_published_receipts(tmp_path, monkeypatch, change):
    monkeypatch.setenv("GITHUB_REPOSITORY", "work/repo")
    monkeypatch.setenv("PUBLIC_REPO", "cdal-dev/CDAL")
    monkeypatch.setenv("GH_TOKEN", "test")
    monkeypatch.setattr(delivery, "read_ledger", lambda *a: {BUILD: OK, OTHER: {"build": OTHER, "state": "failed"}})
    assets = [{"name": f"CDAL-data-{BUILD}.zip", "state": "uploaded", "digest": "sha256:" + OK["zip_sha256"]},
              {"name": "ids.json.gz", "state": "uploaded", "digest": "sha256:" + OK["catalog_sha256"]}]
    if change == "removed":
        assets.pop()
    elif change == "replaced":
        assets[1]["digest"] = "sha256:" + "f" * 64

    def metadata(request, timeout):
        assert request.full_url.endswith(f"/cdal-dev/CDAL/releases/tags/data-{BUILD}")
        assert not request.has_header("Authorization")
        if change == "unreadable":
            raise OSError("timeout")
        return io.BytesIO(json.dumps({"tag_name": "data-" + BUILD, "draft": change == "draft",
                                      "assets": assets}).encode())

    monkeypatch.setattr(delivery, "urlopen", metadata)
    data = {"latest_game": {"version": BUILD, "repairs_in_progress": True}}
    delivery.apply_to_site(data, [BUILD, OTHER], tmp_path)
    assert data["latest_game"]["delivery"] == ("available" if change == "none" else "unknown")
    assert data["latest_game"]["repairs_in_progress"] == (change == "none")
    assert data["delivery"][1] == {"build": OTHER, "state": "failed"}


@pytest.mark.parametrize("patch_day", ["running", "failed", "finished"])
def test_unmerged_patch_day_never_reports_unknown_or_failure_on_hub(patch_day):
    nxt = "1.0.0.4084"
    data = {"latest_game": {"version": nxt, "cdal_update_pending": True, "patch_day": patch_day, "repairs_in_progress": False}}
    delivery.project(data, [BUILD], {BUILD: OK})
    assert data["delivery"][0] == {"build": nxt, "state": "checking"}
    assert data["latest_game"]["delivery"] == "checking"
    html = site_hub._pending_notice(data["latest_game"])
    assert "Download status unknown" not in html
    assert "Data under review" not in html
    assert "Download verification failed" not in html
    if patch_day == "finished":
        assert "Ready to Merge" in html
    else:
        assert "Updating Now" in html
        assert f"CDAL update in progress for game version <strong>{nxt}</strong>." in html
