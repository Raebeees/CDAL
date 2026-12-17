"""Run the workflow's Bash with synthetic build files and mocked publication."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import textwrap

import pytest


_WORKFLOW = Path(__file__).resolve().parents[2] / ".github/workflows/data-release.yml"
if not _WORKFLOW.is_file():
    # Left out of the clean repository (cdal_tools.publish.EXCLUDE): it runs only in the work repository.
    pytest.skip("data-release.yml is only in the work repository", allow_module_level=True)
WORKFLOW = _WORKFLOW.read_text(encoding="utf-8")


def _script(step):
    block = WORKFLOW.split(f"      - name: {step}\n", 1)[1].split("      - name:", 1)[0]
    return textwrap.dedent(block.split("        run: |\n", 1)[1])


@pytest.fixture
def bash():
    # On Windows, System32/bash.exe can be an unconfigured WSL launcher.
    git_bash = Path(os.environ.get("ProgramFiles", "C:/Program Files")) / "Git/bin/bash.exe"
    shell = str(git_bash) if os.name == "nt" and git_bash.is_file() else shutil.which("bash")
    if not shell:
        pytest.skip("Bash is required for the data-release workflow tests")
    return shell


def _run(bash, script, tmp_path, **env):
    return subprocess.run([bash, "-c", script], cwd=tmp_path, env={**os.environ, **env},
                          text=True, capture_output=True, timeout=30)


# `cdal shipped-builds` stands in for the real database here: the newest three of four builds.
SHIPPED = "python() { printf '1.0.0.3424\\n1.0.0.3392\\n1.0.0.3000\\n'; }\n"


def _builds(tmp_path):
    builds = tmp_path / "db/builds"
    builds.mkdir(parents=True)
    for build in ("1.0.0.2976", "1.0.0.3000", "1.0.0.3392", "1.0.0.3424"):
        (builds / f"{build}.json").write_text("{}")


@pytest.mark.parametrize("requested,expected", [
    ("", {"1.0.0.3000", "1.0.0.3392", "1.0.0.3424"}),
    ("1.0.0.3392", {"1.0.0.3392"}),
])
def test_publish_selection_is_the_shipped_builds(bash, tmp_path, requested, expected):
    _builds(tmp_path)
    output = tmp_path / "output"
    result = _run(bash, SHIPPED + _script("Builds to publish"), tmp_path, BUILD=requested,
                  GITHUB_OUTPUT=output.as_posix())
    assert result.returncode == 0, result.stderr
    assert set(output.read_text().removeprefix("list=").split()) == expected


def test_unknown_dispatch_build_is_refused(bash, tmp_path):
    result = _run(bash, SHIPPED + _script("Builds to publish"), tmp_path, BUILD="absent", GITHUB_OUTPUT="output")
    assert result.returncode != 0 and "Unknown build" in result.stderr


def test_dispatch_of_an_older_build_is_refused(bash, tmp_path):
    # Its release keeps the zip it was last published with (which holds its own database).
    _builds(tmp_path)
    result = _run(bash, SHIPPED + _script("Builds to publish"), tmp_path, BUILD="1.0.0.2976", GITHUB_OUTPUT="output")
    assert result.returncode != 0 and "older than the shipped builds" in result.stderr


def test_publications_are_serialized_and_checkout_current_main():
    assert re.search(r"(?m)^concurrency:\n  group: data-release\n  cancel-in-progress: false$", WORKFLOW)
    checkout = WORKFLOW.split("uses: actions/checkout@v4", 1)[1].split("      - uses:", 1)[0]
    assert "ref: main" in checkout


@pytest.mark.parametrize("existing", [True, False])
def test_publish_uses_checked_out_revision_not_trigger_revision(bash, tmp_path, existing):
    # An old run may start after a newer one. It must publish the checkout's
    # current revision for all selected builds, never the event's old SHA.
    notices = ("LICENSE", "THIRD_PARTY_NOTICES.md")
    for name in notices:
        (tmp_path / name).write_text(f"Notice: {name}\n", encoding="utf-8")
    (tmp_path / "docs/reference").mkdir(parents=True)
    (tmp_path / "docs/reference/ids.json").write_text('{"builds": [1], "ids": [1]}', encoding="utf-8")
    calls = tmp_path / "calls"
    current = "1234567" + "a" * 33
    mocks = '''
git() { printf '%s\\n' "$CURRENT_SHA"; }
python() { if [ "$1" = "-" ]; then echo 'mock release notes'; fi; return 0; }
zip() { return 0; }
gh() {
  printf '%s\\n' "$*" >> "$CALLS"
  if [ "$1 $2" = 'release view' ]; then return "$VIEW_STATUS"; fi
  return 0
}
'''
    result = _run(bash, mocks + _script("Compile and publish"), tmp_path,
                  BUILDS="1.0.0.2976 1.0.0.3424", CURRENT_SHA=current, GITHUB_SHA="b" * 40,
                  CALLS=calls.as_posix(), VIEW_STATUS="0" if existing else "1")
    assert result.returncode == 0, result.stderr
    commands = calls.read_text()
    for name in notices:
        assert (tmp_path / "pkg/CDAL" / name).read_bytes() == (tmp_path / name).read_bytes()
    for build in ("1.0.0.2976", "1.0.0.3424"):
        if existing:
            assert f"release upload data-{build} CDAL-data-{build}.zip ids.json.gz --clobber" in commands
            assert "commit 1234567" in (tmp_path / "notes.md").read_text()
        else:
            assert f"release create data-{build} CDAL-data-{build}.zip ids.json.gz --target {current}" in commands
    assert "b" * 40 not in commands
    # CDAL Studio's ID list rides along: this repository's ids.json, gzipped.
    import gzip
    assert gzip.decompress((tmp_path / "ids.json.gz").read_bytes()) == (tmp_path / "docs/reference/ids.json").read_bytes()


def test_with_a_clean_repository_the_release_goes_there_on_its_own_commit(bash, tmp_path):
    # PUBLIC_REPO set: main is copied first, and the release is created in that repository on the copy of
    # this commit, never on this repository's own SHA (the clean repository doesn't have it).
    for name in ("LICENSE", "THIRD_PARTY_NOTICES.md"):
        (tmp_path / name).write_text("x\n", encoding="utf-8")
    calls = tmp_path / "calls"
    work, clean = "1234567" + "a" * 33, "7654321" + "c" * 33
    mocks = '''
git() { printf '%s\\n' "$WORK_SHA"; }
python() {
  if [ "$1" = "-" ]; then echo 'mock release notes'; return 0; fi
  printf 'python %s\\n' "$*" >> "$CALLS"
  case "$*" in *--sha-for*) printf '%s\\n' "$CLEAN_SHA";; esac
  return 0
}
zip() { return 0; }
gh() { printf 'gh[%s] %s\\n' "${GH_REPO:-}" "$*" >> "$CALLS"; if [ "$1 $2" = 'release view' ]; then return 1; fi; return 0; }
'''
    result = _run(bash, mocks + _script("Compile and publish"), tmp_path, BUILDS="1.0.0.3424",
                  WORK_SHA=work, CLEAN_SHA=clean, CALLS=calls.as_posix(), PUBLIC_REPO="cdal-dev/CDAL")
    assert result.returncode == 0, result.stderr
    commands = calls.read_text().splitlines()
    copy = [i for i, c in enumerate(commands) if "publish --to cdal-dev/CDAL --source HEAD" in c and "--words-env" in c]
    find = [i for i, c in enumerate(commands) if "publish --to cdal-dev/CDAL --sha-for HEAD" in c]
    assert copy and find and copy[0] < find[0]
    assert f"gh[cdal-dev/CDAL] release create data-1.0.0.3424 CDAL-data-1.0.0.3424.zip ids.json.gz --target {clean}" in "\n".join(commands)
    # Studio's ID list comes from the clean repository's copy of this commit, not from this checkout.
    assert any(f"repos/cdal-dev/CDAL/contents/docs/reference/ids.json?ref={clean}" in c for c in commands)
    assert work not in "\n".join(commands)


def test_upload_failure_retries_without_certifying_that_tag_and_continues(bash, tmp_path):
    for name in ("LICENSE", "THIRD_PARTY_NOTICES.md"):
        (tmp_path / name).write_text("x")
    (tmp_path / "docs/reference").mkdir(parents=True)
    (tmp_path / "docs/reference/ids.json").write_text("{}")
    mocks = """
git() { printf '%s\\n' aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa; }
python() { printf 'python %s\\n' "$*" >> calls; }
zip() { return 0; }
sleep() { return 0; }
gh() {
  printf 'gh %s\\n' "$*" >> calls
  if [ "$1 $2 $3" = "release upload data-1.0.0.3424" ]; then return 1; fi
  return 0
}
"""
    result = _run(bash, mocks + _script("Compile and publish"), tmp_path, PUBLIC_REPO="",
                  BUILDS="1.0.0.3424 1.0.0.3392")
    calls = (tmp_path / "calls").read_text()
    assert result.returncode == 1
    assert calls.count("release upload data-1.0.0.3424") == 2
    assert "delivery verify 1.0.0.3424" not in calls
    assert "delivery verify 1.0.0.3392" in calls
    assert "::error::Failed to upload data-1.0.0.3424" in result.stdout
    assert "always() && steps.pending.outcome == 'success'" in WORKFLOW
    assert "python -m cdal_tools.delivery finish" in WORKFLOW
    site = _WORKFLOW.with_name("site.yml").read_text(encoding="utf-8")
    assert 'workflows: ["Data release"]' in site and "types: [completed]" in site


def test_newest_build_is_recorded_immediately_before_older_builds_upload(bash, tmp_path):
    for name in ("LICENSE", "THIRD_PARTY_NOTICES.md"):
        (tmp_path / name).write_text("x")
    (tmp_path / "docs/reference").mkdir(parents=True)
    (tmp_path / "docs/reference/ids.json").write_text("{}")
    runner_temp = tmp_path / "rtemp"
    (runner_temp / "cdal-delivery").mkdir(parents=True)
    (runner_temp / "cdal-delivery/pending.json").write_text("{}")
    mocks = """
git() { printf '%s\\n' aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa; }
python() { printf 'python %s\\n' "$*" >> calls; }
zip() { return 0; }
gh() { printf 'gh %s\\n' "$*" >> calls; return 0; }
"""
    result = _run(bash, mocks + _script("Compile and publish"), tmp_path, PUBLIC_REPO="",
                  BUILDS="1.0.0.3424 1.0.0.3392", RUNNER_TEMP=runner_temp.as_posix())
    assert result.returncode == 0, result.stderr
    lines = (tmp_path / "calls").read_text().splitlines()
    rec_new = next(i for i, line in enumerate(lines) if "delivery record 1.0.0.3424" in line)
    up_old = next(i for i, line in enumerate(lines) if "release upload data-1.0.0.3392" in line)
    assert rec_new < up_old
