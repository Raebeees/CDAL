"""The repository holds only finished, current work: no draft markers, and no links to files that are gone.

Unfinished proposals and notes live outside the repository until they are decided.
"""
import re
import subprocess
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
TEXT = {".md", ".cpp", ".hpp", ".h", ".c", ".py", ".ps1", ".cmd", ".yml", ".yaml", ".txt", ".json", ".ini"}
HYGIENE_TEXT = TEXT | {".rs", ".ts", ".js", ".svelte", ".css", ".html", ".lua", ".inc"}
# Upper-case markers only: lower-case `todo` is a real field in site packs (docs/guides/PACKS.md).
MARKERS = re.compile(r"\b(TODO|FIXME|XXX|TBD|WIP)\b|open questions?|work in progress|not finished yet", re.IGNORECASE)
CASED = re.compile(r"\b(TODO|FIXME|XXX|TBD|WIP)\b")
LINK = re.compile(r"\]\(([^)\s]+)\)")
EM_DASH = re.compile("\u2014|&" "mdash;|&#" "8212;|&#x" "2014;", re.IGNORECASE)


def tracked(exts: set[str] = TEXT) -> list[Path]:
    out = subprocess.run(["git", "ls-files"], cwd=REPO, capture_output=True, text=True, check=True).stdout
    return [REPO / f for f in out.splitlines() if (REPO / f).suffix.lower() in exts and (REPO / f).is_file()]


def test_no_draft_markers():
    found = []
    for path in tracked():
        if path == Path(__file__).resolve():
            continue
        if path.relative_to(REPO).parts[:2] == ("db", "compat") or path.relative_to(REPO).parts[:3] == ("docs", "reference", "compat"):
            continue  # other authors' mod and file names, quoted as they are on Nexus
        for n, line in enumerate(path.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
            if path.suffix.lower() == ".md":
                line = re.sub(r"`[^`]*`", "", line)  # a marker named in `code` is documentation, not a marker
            m = MARKERS.search(line)
            if m and (not m.group(1) or CASED.search(line)):
                found.append(f"{path.relative_to(REPO)}:{n}: {line.strip()[:120]}")
    assert not found, "Finish these or move them out of the repository:\n" + "\n".join(found)


def _markdown_link_targets(text: str) -> list[str]:
    stripped = re.sub(r"```.*?```", "", text, flags=re.DOTALL)
    stripped = re.sub(r"(`+)[^\n]*?\1", "", stripped)
    return LINK.findall(stripped)


def test_markdown_links_point_to_files_that_exist():
    broken = []
    for path in tracked():
        if path.suffix.lower() != ".md":
            continue
        for target in _markdown_link_targets(path.read_text(encoding="utf-8")):
            if re.match(r"^[a-z][a-z0-9+.-]*:", target, re.IGNORECASE) or target.startswith("#"):
                continue
            file = target.split("#", 1)[0]
            if not (path.parent / file).exists():
                broken.append(f"{path.relative_to(REPO)}: {target}")
    assert not broken, "Links to files that don't exist:\n" + "\n".join(broken)


def test_markdown_link_scanner_ignores_inline_code_spans():
    assert _markdown_link_targets("Literal `[addr](val)` and `` `[addr](val)` `` inside backticks.") == []
    assert _markdown_link_targets("Real [link](docs/README.md) still checked.") == ["docs/README.md"]


def test_no_em_dashes():
    found = []
    for path in tracked(HYGIENE_TEXT):
        rel = path.relative_to(REPO)
        if rel.parts[:2] == ("db", "compat") or rel.parts[:3] == ("docs", "reference", "compat"):
            continue  # other authors' mod and file names, quoted as they are on Nexus
        for n, line in enumerate(path.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
            if EM_DASH.search(line):
                found.append(f"{rel}:{n}: {line.strip()[:120]}")
    assert not found, "Replace em-dashes with colons, parentheses, or hyphens:\n" + "\n".join(found)
