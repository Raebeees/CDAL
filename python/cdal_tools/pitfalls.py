"""Pitfalls register parser and enrolled-mod matcher (`docs/pitfalls/README.md`).

Used by `cdal patch-day` (`patch_day.py`) and `cdal enrolled-pitfalls` (`cli.py`) so open, investigating,
workaround, and not-fixable-yet pitfalls affecting enrolled mods are surfaced automatically on every game patch
instead of hiding behind a passing CDAL ID check.
"""

from __future__ import annotations

import re
from dataclasses import dataclass
from pathlib import Path

from . import mods, sourcedb

HEADING_RE = re.compile(r"^### (PF-(\d{3})): (.+)$", re.MULTILINE)
FIELD_RE = re.compile(r"^- \*\*([^*]+):\*\* (.+)$", re.MULTILINE)
ACTIVE_STATUSES = frozenset({"open", "investigating", "workaround", "not fixable yet"})


@dataclass(frozen=True)
class Entry:
    code: str
    number: int
    title: str
    status: str
    kind: str
    reported: str
    builds: str
    ids: tuple[int, ...]
    what_broke: str
    root_cause: str
    fix: str
    check: str
    lessons: str

    @property
    def searchable_text(self) -> str:
        return "\n".join((self.title, self.what_broke, self.root_cause, self.fix, self.check, self.lessons))


@dataclass(frozen=True)
class EnrolledPitfall:
    entry: Entry
    mods: tuple[str, ...]
    named_mods: tuple[str, ...]
    shared_ids: dict[str, tuple[int, ...]]


def default_register(repo_root: Path | None = None) -> Path:
    root = repo_root if repo_root is not None else Path(__file__).resolve().parents[2]
    return root / "docs" / "pitfalls" / "README.md"


def _parse_ids(raw: str) -> tuple[int, ...]:
    text = raw.strip()
    if not text or text.lower() == "none":
        return ()
    out: list[int] = []
    for part in text.split(","):
        token = part.strip()
        if token.isdigit():
            out.append(int(token))
    return tuple(out)


def load(path: Path | None = None) -> list[Entry]:
    """Parse every `PF-NNN` entry from the pitfalls register."""
    reg = path if path is not None else default_register()
    if not reg.is_file():
        return []
    text = reg.read_text(encoding="utf-8")
    heads = list(HEADING_RE.finditer(text))
    entries: list[Entry] = []
    for i, m in enumerate(heads):
        end = heads[i + 1].start() if i + 1 < len(heads) else len(text)
        body = text[m.end():end]
        fields = dict(FIELD_RE.findall(body))
        entries.append(Entry(
            code=m.group(1),
            number=int(m.group(2)),
            title=m.group(3).strip(),
            status=fields.get("Status", "").strip(),
            kind=fields.get("Kind", "").strip(),
            reported=fields.get("Reported", "").strip(),
            builds=fields.get("Builds", "").strip(),
            ids=_parse_ids(fields.get("IDs", "")),
            what_broke=fields.get("What broke", "").strip(),
            root_cause=fields.get("Root cause", "").strip(),
            fix=fields.get("Fix or workaround", "").strip(),
            check=fields.get("Check that catches it now", "").strip(),
            lessons=fields.get("Lessons", "").strip(),
        ))
    return entries


def _mod_aliases(m: mods.Mod) -> list[str]:
    """Distinct names by which a pitfall entry may refer to enrolled mod `m`."""
    raw: list[str] = [m.name, m.key]
    no_parens = re.sub(r"\s*\([^)]*\)\s*", " ", m.name).strip()
    if len(no_parens) >= 6:
        raw.append(no_parens)
    if " - " in m.name:
        lead = m.name.split(" - ", 1)[0].strip()
        if len(lead) >= 6:
            raw.append(lead)
    seen: set[str] = set()
    out: list[str] = []
    for item in raw:
        key = item.casefold()
        if item and key not in seen:
            seen.add(key)
            out.append(item)
    return out


def _mentions_mod(text: str, aliases: list[str]) -> bool:
    for alias in aliases:
        if re.search(rf"(?<![A-Za-z0-9]){re.escape(alias)}(?![A-Za-z0-9])", text, re.IGNORECASE):
            return True
    return False


def enrolled_pitfalls(
    db_root: Path,
    register_path: Path | None = None,
    *,
    include_fixed: bool = False,
) -> list[EnrolledPitfall]:
    """Pitfall entries matching any enrolled mod by name/key or overlapping CDAL IDs.

    By default returns active entries (`open`, `investigating`, `workaround`, `not fixable yet`), newest first
    for patch-day visibility.
    """
    reg = register_path if register_path is not None else default_register(Path(db_root).resolve().parent)
    entries = load(reg)
    if not entries:
        return []
    db = sourcedb.load(db_root)
    if not mods.mods_dir(db).is_dir():
        return []
    enrolled = mods.load(db)
    if not enrolled:
        return []
    by_name = db.by_name()
    mod_meta = [
        (m, _mod_aliases(m), {by_name[n].id for n in m.ids() if n in by_name})
        for m in enrolled
    ]
    out: list[EnrolledPitfall] = []
    for entry in entries:
        if not include_fixed and entry.status not in ACTIVE_STATUSES:
            continue
        blob = entry.searchable_text
        entry_id_set = set(entry.ids)
        named: list[str] = []
        shared: dict[str, tuple[int, ...]] = {}
        matched: set[str] = set()
        for m, aliases, mod_ids in mod_meta:
            hit_name = _mentions_mod(blob, aliases)
            overlap = sorted(entry_id_set & mod_ids)
            if hit_name:
                named.append(m.name)
                matched.add(m.name)
            if overlap:
                shared[m.name] = tuple(overlap)
                matched.add(m.name)
        if matched:
            out.append(EnrolledPitfall(
                entry=entry,
                mods=tuple(sorted(matched, key=str.casefold)),
                named_mods=tuple(sorted(named, key=str.casefold)),
                shared_ids=shared,
            ))
    return sorted(out, key=lambda item: -item.entry.number)


def summary_lines(items: list[EnrolledPitfall], *, limit: int = 25) -> list[str]:
    """Markdown section for patch-day reports and pull request descriptions."""
    if not items:
        return []
    out = [
        "### Enrolled-mod pitfalls to review",
        "",
        "Active entries in `docs/pitfalls/README.md` tied to enrolled mods (verify each on this build before "
        "treating passing CDAL IDs as proof the mod works):",
        "",
    ]
    for item in items[:limit]:
        e = item.entry
        reasons: list[str] = []
        if item.named_mods:
            reasons.append("named: " + ", ".join(item.named_mods))
        id_only = [m for m in item.mods if m not in item.named_mods]
        if id_only:
            reasons.append("shared IDs: " + ", ".join(id_only))
        elif item.shared_ids and not item.named_mods:
            reasons.append("shared IDs: " + ", ".join(sorted(item.shared_ids)))
        note = e.fix or e.what_broke
        if len(note) > 220:
            note = note[:217].rstrip() + "..."
        out.append(f"- **{e.code}** (`{e.status}`, `{e.kind}`): {e.title}")
        if reasons:
            out.append(f"  - Enrolled mods: {'; '.join(reasons)}")
        if note:
            out.append(f"  - Review: {note}")
    if len(items) > limit:
        out.append(f"- ...and {len(items) - limit} more active enrolled-mod pitfall(s) (`cdal enrolled-pitfalls`).")
    out.append("")
    return out


def to_json_list(items: list[EnrolledPitfall]) -> list[dict]:
    return [
        {
            "code": item.entry.code,
            "title": item.entry.title,
            "status": item.entry.status,
            "kind": item.entry.kind,
            "builds": item.entry.builds,
            "ids": list(item.entry.ids),
            "mods": list(item.mods),
            "named_mods": list(item.named_mods),
            "shared_ids": {k: list(v) for k, v in item.shared_ids.items()},
            "fix": item.entry.fix,
        }
        for item in items
    ]
