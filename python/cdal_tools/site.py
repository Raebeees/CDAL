"""Static mod status from public catalogs, database records and an optional known game version."""

from __future__ import annotations

import json
import os
import re
import subprocess
from datetime import datetime, timezone
from html import escape
from pathlib import Path
from urllib.parse import urlsplit

from . import bsx_api_export, catalog, compat, i18n, mods, site_cookbook, site_docs, site_hub
from .site_references import REFERENCES
from .sourcedb import (
    _SUCCESSOR,
    SourceDB,
    adapters_of,
    found_by,
    missing_reason,
    proven_by_game_code,
    replacement,
    successor,
)

SITE_URL = "https://cdal-dev.github.io/status/"
DISCORD_URL = "https://discord.gg/Ucyp39ayUX"
# The maintainer's Ko-fi page: one small link at the right end of the tab row, and in the references page's footer.
SUPPORT_URL = "https://ko-fi.com/ratrider"


def _nexus(url: str) -> str:
    """Data may link only to the exact HTTPS Nexus host, without credentials."""
    try:
        parts = urlsplit(url)
        if (parts.scheme == "https" and parts.netloc == "www.nexusmods.com"
                and url.startswith("https://www.nexusmods.com/")
                and not any(c.isspace() or c in '<>"\\' for c in url)):
            return url
    except ValueError:
        pass
    return ""


def _version_key(version: str) -> tuple[int, ...]:
    if not re.fullmatch(r"[0-9]{1,5}(?:\.[0-9]{1,5}){0,3}", version):
        raise ValueError("latest game version must contain only numeric version components")
    parts = tuple(int(p) for p in version.split("."))
    return parts + (0,) * (4 - len(parts))


def latest_patch_version(pulls: list[dict], repository: str) -> str | None:
    """Only version numbers from the owning repository's patch PRs may leave GitHub."""
    versions = []
    for pull in pulls:
        head, base = pull.get("head") or {}, pull.get("base") or {}
        if (pull.get("state") not in ("open", "closed") or base.get("ref") != "main"
                or (head.get("repo") or {}).get("full_name", "").casefold() != repository.casefold()
                or (base.get("repo") or {}).get("full_name", "").casefold() != repository.casefold()):
            continue
        match = re.fullmatch(r"build/([0-9]{1,5}(?:\.[0-9]{1,5}){3})", head.get("ref", ""))
        if match:
            versions.append(match[1])
    return max(versions, key=_version_key) if versions else None


def repair_in_progress(pulls: list[dict], repository: str, build: str) -> bool:
    """Whether a Wave 2 repair pull request for `build` is open: an open pull request in `repository` (not a fork)
    into `main` from the branch `repair/<build>`. Only this boolean may leave GitHub: never a pull request's number,
    title, URL or the IDs it names."""
    if not isinstance(build, str) or not re.fullmatch(r"[0-9]{1,5}(?:\.[0-9]{1,5}){3}", build):
        return False
    for pull in pulls:
        head, base = pull.get("head") or {}, pull.get("base") or {}
        if (pull.get("state") == "open" and base.get("ref") == "main" and head.get("ref") == f"repair/{build}"
                and (head.get("repo") or {}).get("full_name", "").casefold() == repository.casefold()
                and (base.get("repo") or {}).get("full_name", "").casefold() == repository.casefold()):
            return True
    return False


# Where patch day is (tools/patch-status.ps1 writes patch-day.json on the work repository's patch-day-status branch).
PATCH_DAY_STATES = ("running", "failed", "finished")
PATCH_DAY_PROGRESS_STAGES = ("initial", "analyzed")
PATCH_DAY_MOD_STATUSES = ("ok", "partly", "broken")
_PATCH_DAY_MOD_KEY = re.compile(r"[a-z0-9][a-z0-9._-]{0,63}")


def _patch_day_progress(raw) -> dict | None:
    """Strictly project public Wave 1 progress: stage, integer ID counts, and enrolled mod ok/partly/broken states."""
    if not isinstance(raw, dict):
        return None
    stage = raw.get("stage")
    if stage not in PATCH_DAY_PROGRESS_STAGES:
        return None
    counts = {}
    for k in ("resolved", "total", "quarantined"):
        v = raw.get(k)
        if not isinstance(v, int) or isinstance(v, bool) or v < 0:
            return None
        counts[k] = v
    out: dict = {"stage": stage, **counts}
    raw_mods = raw.get("mods")
    if isinstance(raw_mods, dict):
        mod_map = {k: v for k, v in sorted(raw_mods.items())
                   if isinstance(k, str) and _PATCH_DAY_MOD_KEY.fullmatch(k) and v in PATCH_DAY_MOD_STATUSES}
        if mod_map:
            out["mods"] = mod_map
    return out


def patch_day_status(doc) -> dict | None:
    """Only the exe version, the state, whether Wave 2 repairs are open (`repairs_open`, a boolean) and optional
    sanitized Wave 1 `progress` (counts + enrolled mod statuses) of patch-day.json may leave GitHub: never its
    detail, error text, Steam build or time.

    None for anything that isn't a version-1 status with a numeric four-part version and a known state."""
    if not isinstance(doc, dict) or doc.get("cdal_patch_status") != 1:
        return None
    version, state = doc.get("exe"), doc.get("state")
    if (not isinstance(version, str) or not re.fullmatch(r"[0-9]{1,5}(?:\.[0-9]{1,5}){3}", version)
            or state not in PATCH_DAY_STATES):
        return None
    out: dict = {"version": version, "state": state, "repairs_open": doc.get("repairs_open") is True}
    progress = _patch_day_progress(doc.get("progress"))
    if progress is not None:
        out["progress"] = progress
    return out


STATUSES = ("ok", "partly", "broken", "unchecked", "nopatterns", "none", "outdated")
# Statuses with no byte pattern to predict from: same_places turns them into "ok" when CDAL's data says so.
NO_FORECAST = ("nopatterns", "none")
_STATUS_LABELS = {
    "scanned": {"ok": "Scan passed", "partly": "Scan warning", "broken": "Major scan warning"},
    "enrolled": {"ok": "Requirements met", "partly": "Some requirements missing",
                 "broken": "Major requirement gaps"},
}


def scanned_status(ids: int, lost: int, patterns: dict | None, scan_build: str | None, build: str) -> tuple[str, str]:
    """The forecast for a scanned mod on one build, and why: (status, check).

    A scanned mod is not built on CDAL: it finds the game with its own byte patterns. CDAL IDs only cover the
    patterns that matched when its files were scanned, so "every matching ID found" says nothing about the
    patterns that didn't match. Green therefore needs all three: every matching ID has a value on the build,
    the scan was of this very build, and every byte pattern in its files found its place there.

    check: "scanned" (patterns checked on this build), "not_scanned" (another or unknown build),
    "no_counts" (no usable pattern counts), "no_patterns" (this build's scan found no byte patterns in the mod's
    files: nothing to check, whether or not CDAL IDs match its hooks) or "none" (no CDAL IDs, no forecast).
    These are static scan results, not proof that any particular feature works in game."""
    if scan_build == build and compat.valid_pattern_counts(patterns) and patterns["total"] == 0:
        return "nopatterns", "no_patterns"
    if not ids:
        return "none", "none"
    if scan_build != build:
        return "unchecked", "not_scanned"
    if not compat.valid_pattern_counts(patterns):
        return "unchecked", "no_counts"
    if lost == ids or 2 * patterns["not_found"] > patterns["total"]:
        return "broken", "scanned"
    if lost or patterns["not_found"]:
        return "partly", "scanned"
    return "ok", "scanned"


# tools/mod-lab.ps1's Test-Failed: the results the lab itself counts as a start that went wrong.
LAB_WENT_WRONG = re.compile(r"^(crashed|hung|closed by|the run failed|the game closed by itself"
                            r"|the game stopped responding|never reached|the collector wrote nothing)", re.IGNORECASE)
# A start the lab itself couldn't make (Steam didn't start the game, a mod file was replaced, FastLoad not loaded):
# it says nothing about the mod, so the status page skips it.
LAB_FAILED = re.compile(r"^(the run failed|the lab failed)", re.IGNORECASE)
_CDAL_VERSION = re.compile(r"[0-9]{1,4}(?:\.[0-9]{1,5}){1,3}")


def _named_in(with_text, name: str) -> bool:
    """Whether a lab run's `with` list names this mod as one whole item: its name, ignoring case and a parenthesised
    suffix such as " (installed, 437b00ff534e)"."""
    name = (name or "").strip()
    return bool(name) and re.search(r"(?:^|, )" + re.escape(name) + r"(?: \([^()]*\))?(?=, |$)",
                                    str(with_text or ""), re.IGNORECASE) is not None


def companion_runs(records: list[dict], build: str) -> list[dict]:
    """Every lab run on `build`, once (runs of several mods are in each member's record), for the mods the lab loads
    in every start without testing them, such as Crimson FastLoad: they are named in `with`, never in `group`.
    A run counts when any member's copy counts."""
    runs: dict[tuple, dict] = {}
    for m in records:
        for r in m.get("in_game") or []:
            if not isinstance(r, dict) or r.get("build") != build:
                continue
            key = (r.get("date"), r.get("started"), r.get("build"))
            # A run of one mod may record no group: that mod is its member.
            group = r["group"] if isinstance(r.get("group"), list) else [m.get("nexus_id")]
            seen = runs.setdefault(key, {**r, "counts": False, "group": group})
            seen["counts"] = seen["counts"] or r.get("counts", True) is not False
    return list(runs.values())


def lab_runs(own, companions: list[dict], names: list[str], nexus_id) -> list:
    """A mod's own lab runs, and the runs that name it in `with` while it isn't a member of their group."""
    own = [r for r in own if isinstance(r, dict)] if isinstance(own, list) else []
    mine = {(r.get("date"), r.get("started"), r.get("build")) for r in own}
    return own + [r for r in companions
                  if (r.get("date"), r.get("started"), r.get("build")) not in mine
                  and nexus_id not in (r.get("group") if isinstance(r.get("group"), list) else [])
                  and any(_named_in(r.get("with"), n) for n in names)]


_KEPT_RUNNING = re.compile(r"^kept running: (\d+) s in the world")


def lab_ran_any(runs) -> bool:
    """Whether the mod lab has a result for the mod on any build (a run where the lab itself failed doesn't count)."""
    return any(isinstance(r, dict) and r.get("counts", True) is not False
               and not LAB_FAILED.match(str(r.get("result") or "")) for r in runs or [])


def same_places(runs, build: str, review, addresses, has_value, pinned=None) -> dict | None:
    """Works on for a mod with no byte pattern to check, from CDAL's data alone: {"check", "places"?} for "ok", or None.

    - "no_code": a review of its code (compat.code_review) says it uses no game code and no game data
      (compat.USES_GAME_DATA), and no game address was found in it, so a game update moves nothing it needs.
    - "same_places": the newest lab record on `build` of the game places the mod used (counted runs; a run that
      recorded none says nothing) has every place at a CDAL ID with an address on `build` (has_value(name)), and none
      without one. The mod uses the same places as CDAL's data for this build. Whether that start went well doesn't
      matter: the places are data, not a test of the mod.
    - "searches": no counted lab record on `build` names its places, a review says the mod finds its places itself
      while it runs (compat.SEARCHES_PLACES, not fixed addresses), and every place it was seen using (addresses
      groups) has a CDAL ID with an address on `build`. A place that moved in the update is found again by the mod.
    - "pinned": a review says the mod holds fixed addresses (how "fixed"), and those numbers in its files are the
      addresses of CDAL IDs on `build` itself (the record's `pinned`, compat.pinned_sites): it was written for this
      game version. A mod pinned to an older version stays unknown."""
    if (isinstance(review, dict) and compat.CODE_HOW.get(review.get("how")) is False
            and review.get("how") not in compat.USES_GAME_DATA and not _count_pair(addresses, "total", "with_id")["total"]):
        return {"check": "no_code"}
    seen = [r for r in runs if isinstance(runs, list) and isinstance(r, dict) and r.get("build") == build
            and r.get("counts", True) is not False and not LAB_FAILED.match(str(r.get("result") or ""))
            and isinstance(r.get("ids"), list) and (r["ids"] or r.get("other_hooks"))]
    if not seen:
        if (isinstance(review, dict) and review.get("how") == "fixed" and isinstance(pinned, dict)
                and pinned.get("build") == build and type(pinned.get("places")) is int and pinned["places"] > 0):
            return {"check": "pinned", "places": pinned["places"]}
        return _searches(review, addresses, has_value)
    r = sorted(seen, key=compat._when)[-1]
    if r.get("other_hooks") or not r["ids"] or not all(isinstance(n, str) and has_value(n) for n in r["ids"]):
        return None
    return {"check": "same_places", "places": len(set(r["ids"]))}


def _searches(review, addresses, has_value) -> dict | None:
    """same_places' "searches" case: every address group has an ID with a value, and the review says it searches."""
    if not isinstance(review, dict) or review.get("how") not in compat.SEARCHES_PLACES:
        return None
    groups = addresses.get("groups") if isinstance(addresses, dict) else None
    total = _count_pair(addresses, "total", "with_id")["total"]
    if not total or not isinstance(groups, list) or sum(g.get("n", 0) for g in groups if isinstance(g, dict)) != total:
        return None
    if not all(isinstance(g, dict) and any(isinstance(n, str) and has_value(n) for n in g.get("ids") or [])
               for g in groups):
        return None
    return {"check": "searches", "places": total}


def in_game_summary(runs, build: str, nexus_id: int | None = None) -> dict:
    """One summary of the mod lab's runs for Supported by CDAL (supported_summary): did the lab run this mod in the
    game, with CDAL loaded, on the newest published build? Nothing else from the lab leaves the source records.

    Only the newest run on `build` decides, of the runs that count against the mod (`counts`, missing = true) and
    had a CDAL version loaded (not a comparison run with cdal.dll set aside). Runs where the lab itself failed
    (LAB_FAILED: "the run failed", "the lab failed") are skipped, so an older run on the build decides, or none
    does. "ran": the game reached the world
    and kept running; "problem": the result is one the lab counts as gone wrong (LAB_WENT_WRONG), the game froze, or
    it got no further than the menu; "untested": no such run on this build. Older builds never count.
    `others` (how many other mods were in the same start) is for the tooltip; data_json leaves it out."""
    counted = []
    for r in runs if isinstance(runs, list) else []:
        if (not isinstance(r, dict) or r.get("build") != build or r.get("counts", True) is False
                or LAB_FAILED.match(str(r.get("result") or ""))):
            continue
        version = str(r.get("cdal") or "").split(" ", 1)[0]
        if not _CDAL_VERSION.fullmatch(version) or compat.without_cdal(r):
            continue
        counted.append((compat._when(r), r, version))
    if not counted:
        return {"verdict": "untested"}
    _, r, version = sorted(counted, key=lambda c: c[0])[-1]
    result = str(r.get("result") or "")
    ran = not LAB_WENT_WRONG.match(result) and not r.get("froze") and compat.reached(r) == "world"
    group = r.get("group")
    if isinstance(group, list):
        others = len({g for g in group if g != nexus_id})  # a companion isn't in the group: every member counts
    else:
        others = 0 if not compat._together(r) else None  # other mods, number not recorded
    return {"verdict": "ran" if ran else "problem", "cdal": version, "build": build,
            "date": compat.public_date(r.get("date"))[:10], "alone": others == 0, "others": others}


# Supported by CDAL verdicts, in the order the legend lists them.
SUPPORTED = ("supported", "partly", "unsupported", "runs", "problem", "unchecked")


def _count_pair(value, a: str, b: str) -> dict:
    """{a, b} as non-negative integers with b <= a, or zeros for a missing or broken record."""
    ok = (isinstance(value, dict) and type(value.get(a)) is int and type(value.get(b)) is int
          and 0 <= value[b] <= value[a])
    return {a: value[a], b: value[b]} if ok else {a: 0, b: 0}


def supported_summary(lab: dict, addresses, ids, features=None) -> dict:
    """Supported by CDAL, from the lab summary (in_game_summary) and the mod's coverage, all from the source records.

    addresses: the record's {total, with_id}: every game place the mod uses, from its byte-pattern scan and from
    the hooks the lab's collector saw, and how many of them have a CDAL ID. ids: the newest build's {found, total}
    of the CDAL IDs the mod matches (the build column's count). "supported": it ran in the lab, uses game addresses,
    CDAL has an ID for each and every one of those IDs has an address on the build; "partly": it ran, but some
    address has no ID or some ID no address; "unsupported": it ran, but none of the game addresses it uses has a CDAL
    ID yet; "runs": it ran and uses no game address CDAL could provide;
    "problem": the lab's start went wrong; "unchecked": no counted lab run on the build, whatever the coverage.

    features: for an enrolled mod, the newest build's {available, total} features with every CDAL ID they need.
    Its enrollment says what it needs, so it is "supported" when every feature has its IDs and "partly" otherwise;
    addresses and ids don't count for it."""
    if lab.get("verdict") not in ("ran", "problem"):
        return {"verdict": "unchecked"}
    tested = {k: lab[k] for k in ("cdal", "build", "date", "alone", "others")}
    if lab["verdict"] == "problem":
        return {"verdict": "problem", **tested}
    if features is not None:
        features = _count_pair(features, "total", "available")
        verdict = "supported" if features["total"] and features["available"] == features["total"] else "partly"
        return {"verdict": verdict, **tested, "features": features}
    addresses = _count_pair(addresses, "total", "with_id")
    ids = _count_pair(ids, "total", "found")
    if not addresses["total"]:
        verdict = "runs"
    elif not addresses["with_id"]:
        verdict = "unsupported"
    elif addresses["with_id"] == addresses["total"] and ids["total"] and ids["found"] == ids["total"]:
        verdict = "supported"
    else:
        verdict = "partly"
    return {"verdict": verdict, **tested, "addresses": addresses, "ids": ids}


# CDAL ID coverage levels and what CDAL can do for a mod, in the order the legend lists them.
COVERAGE = ("full", "some", "none", "unfound", "unseen", "data", "nocode", "nothing", "unrun")
USES = ("everything", "ids_pack", "pack", "hooks", "unknown")
_USE_OF = {"full": "everything", "some": "ids_pack", "none": "pack", "nothing": "unknown", "unfound": "unknown",
           "unrun": "unknown", "unseen": "unknown", "data": "unknown", "nocode": "hooks"}


def coverage_summary(addresses, ids, features=None, ready=None, changed=0, ran=True, unfound=0,
                     review=None) -> dict:
    """CDAL ID coverage and what CDAL can do for a mod, from the source records, on the newest build.

    For a mod not built on CDAL: of the game addresses it uses (addresses {total, with_id}, from its byte-pattern scan
    and the lab's collector), how many have a CDAL ID, and of those IDs (ids {found, total}) how many have an address
    on the build. "full": every address has an ID and every ID an address; "some": some do; "none": none has an ID;
    "nothing": no game address was found and nobody has read its code yet (use "unknown", shown as Not checked yet).
    It says what CDAL could give the mod, not what the mod uses today.
    For a mod built on CDAL (features {available, total}): how many of its features have every ID they need.

    use: "everything" (all its addresses from CDAL), "ids_pack" (CDAL IDs plus its own site pack for the rest),
    "pack" (its own site pack for every address), "hooks" (no address CDAL could give: the hook manager and the
    crash and hang notes only). Every mod can use the hook manager and the notes.

    ready: of those addresses with an ID, how many have an ID with an address on the build (from the record's
    addresses.groups). With it, the count is what CDAL can give on the build: have = ready, and waiting = with_id -
    ready addresses wait for a CDAL data update. Without it (records from before addresses.groups), have = with_id.

    changed: of those waiting addresses, how many have no address on the build because the game changed what the
    code there does, while the ID that took over from it has one ("changed"). They don't wait for an update: CDAL can
    give the mod the new ID, so they count as covered (have), and "changed" says how many of them the mod still has
    to switch to the new ID. Only when there are some.

    ran: whether the mod lab has a result for the mod on any build (lab_ran_any). A mod with no game address found
    that the lab never ran is "unrun" (use "unknown"), not "nothing": nobody has looked at what it uses in game.

    unfound: how many of its byte patterns find no place on the build. A mod with no game address found whose
    patterns all miss is "unfound" (use "unknown"), not "nothing": it does use the game's code, only its places
    weren't found, so "no game addresses" would be wrong.

    review: the mod's compat.code_review, when someone read its code. A mod with no game address found ("nothing" or
    "unrun") is then "unseen" (use "unknown") when the code uses the game's code, "data" (use "unknown") when it
    reads or changes game values in memory instead (compat.USES_GAME_DATA: their place can move in a game update), or
    "nocode" (use "hooks") when it uses neither, with "how" and "checked" from the review for the hover. A found
    address always wins over a review."""
    if features is not None:
        f = _count_pair(features, "total", "available")
        have, total, missing = f["available"], f["total"], 0
    else:
        a, i = _count_pair(addresses, "total", "with_id"), _count_pair(ids, "total", "found")
        have, total, missing = a["with_id"], a["total"], i["total"] - i["found"]
        if type(ready) is int and 0 <= ready <= have:
            changed = changed if type(changed) is int and 0 <= changed <= have - ready else 0
            have, waiting = ready + changed, have - ready - changed
            level = "nothing" if not total else "none" if not a["with_id"] else "full" if have == total else "some"
            level = "unfound" if level == "nothing" and unfound else "unrun" if level == "nothing" and not ran else level
            out = {"level": level, "use": _USE_OF[level], "have": have, "total": total, "missing": missing,
                   "waiting": waiting}
            if changed:
                out["changed"] = changed
            return _reviewed(out, review)
    level = ("nothing" if not total else "none" if not have
             else "full" if have == total and not missing else "some")
    if level == "nothing" and features is None:
        level = "unfound" if unfound else "unrun" if not ran else level
    out = {"level": level, "use": _USE_OF[level], "have": have, "total": total, "missing": missing}
    if features is not None:
        out["features"] = True
    return _reviewed(out, review)


def _reviewed(out: dict, review) -> dict:
    """coverage_summary's level after a review of the mod's code (compat.code_review), for a mod with no address."""
    if out["level"] in ("nothing", "unrun") and isinstance(review, dict) and review.get("how") in compat.CODE_HOW:
        out["level"] = ("unseen" if compat.CODE_HOW[review["how"]] else "data"
                        if review["how"] in compat.USES_GAME_DATA else "nocode")
        out.update(use=_USE_OF[out["level"]], how=review["how"], checked=review.get("checked", ""))
    return out


# Why a game update broke a scanned mod, in the order the legend lists them.
RESCUE = ("fixable", "needs_ids", "other")


def update_summary(lost, check: str, patterns, lab_now: dict, lab_before: dict, build: str, has_value,
                   moved=None) -> dict | None:
    """Why the game updates broke a scanned mod, on the newest published build, and whether CDAL could have kept it
    working: is it broken only by addresses CDAL can provide? All from the source records.

    lost: the record's `lost_patterns` (compat.lost_patterns): each byte pattern that found its place on an older
    build and none on `build`, with the CDAL IDs at that place. `has_value(name)` says whether an ID has an address
    on `build`, so new data counts as soon as it is published. moved: the record's `misplaced_patterns`
    (compat.misplaced_patterns): each byte pattern that still finds one place on `build`, but another one than the
    address there of a CDAL ID at its old place. One counts (misplaced) while one of its IDs has an address on `build`.

    - "fixable": at least one pattern broke or moved, and CDAL has an address on `build` for the place of every
      broken one. A mod that asked CDAL for those IDs instead of using its own patterns would not have needed an
      update for this.
    - "needs_ids": at least one pattern broke and some of their places have no CDAL ID yet (no_id), or have one
      without an address on `build` yet (no_address). Moved patterns are counted too, but don't change that.
    - "other": no pattern broke, but the lab ran it on the build before (lab_before "ran") and its start went wrong on
      `build` (lab_now "problem"): the cause is something CDAL's IDs don't cover. Needs proof that no pattern broke:
      a scan of `build` with every pattern found or compared with an older scan, or no byte patterns at all.
    - None: nothing broke, or the records can't tell."""
    have = compat.valid_lost_patterns(lost) and lost["build"] == build
    moved = moved["patterns"] if compat.valid_misplaced_patterns(moved) and moved["build"] == build else []
    misplaced = sum(any(has_value(n) for n in p["ids"]) for p in moved)
    broken = lost["patterns"] if have else []
    if broken or misplaced:
        fixable = sum(any(has_value(n) for n in p["ids"]) for p in broken)
        no_id = sum(not p["ids"] for p in broken)
        no_address = len(broken) - fixable - no_id
        return {"verdict": "fixable" if fixable == len(broken) else "needs_ids", "lost": len(broken),
                "fixable": fixable, "no_address": no_address, "no_id": no_id, "misplaced": misplaced}
    if moved:
        return None  # a pattern moved, but CDAL has no address to tell where to: not proof of another cause
    if lab_before.get("verdict") != "ran" or lab_now.get("verdict") != "problem":
        return None
    if check == "no_patterns":
        return {"verdict": "other", "patterns": False, "before": lab_before["build"]}
    if check == "scanned" and ((have and not lost["unknown"])
                               or (compat.valid_pattern_counts(patterns) and not patterns["not_found"])):
        return {"verdict": "other", "patterns": True, "before": lab_before["build"]}
    return None


def _exclusions(db: SourceDB) -> tuple[set[int], set[str]]:
    """Status-page exclusions, without deleting the underlying compatibility records."""
    path = db.root / "status-exclusions.json"
    if not path.is_file():
        return set(), set()
    doc = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(doc, dict):
        raise ValueError(f"{path.name}: expected an object")
    ids, authors = doc.get("mods", []), doc.get("authors", [])
    if not isinstance(ids, list) or any(type(i) is not int or i <= 0 for i in ids):
        raise ValueError(f"{path.name}: mods must list positive Nexus mod IDs")
    if not isinstance(authors, list) or any(not isinstance(a, str) or not a.strip() for a in authors):
        raise ValueError(f"{path.name}: authors must list nonempty author names")
    names = {a.strip().casefold() for a in authors}
    if len(set(ids)) != len(ids) or len(names) != len(authors):
        raise ValueError(f"{path.name}: each mod ID and author name must appear only once")
    return set(ids), names


def data_dates(db: SourceDB) -> dict[str, str]:
    """The UTC date of the last commit that changed each build's db/builds file.

    A build file keeps the date patch day first resolved it (resolved_at), but later pull requests add and repair
    IDs in it, and every such merge sends players new data. The status page says when the data last changed, so it
    reads that date from Git. Without Git, or in a shallow clone (where every file looks changed by its one
    commit), it returns {} and the page falls back to resolved_at."""
    repo = db.root.parent
    env = {**os.environ, "TZ": "UTC"}

    def git(*a: str) -> str | None:
        try:
            r = subprocess.run(["git", "-C", str(repo), *a], capture_output=True, text=True, env=env, timeout=60)
        except (OSError, subprocess.SubprocessError):
            return None
        return r.stdout.strip() if r.returncode == 0 else None

    if git("rev-parse", "--is-shallow-repository") != "false":
        return {}
    out = {}
    for b in db.builds:
        day = git("log", "-1", "--format=%cd", "--date=format-local:%Y-%m-%d", "--",
                  f"{db.root.name}/builds/{b.build}.json")
        if day and re.fullmatch(r"\d{4}-\d{2}-\d{2}", day):
            out[b.build] = day
    return out


def _tier0_under_review(db: SourceDB, builds: list) -> int:
    """How many of the newest build's under-review IDs (lost since the build before, with the reason `quarantined`,
    as in mods.id_counts) are in Tier 0: the IDs BSX and enrolled mods use (repair.tier0_names)."""
    if len(builds) < 2:
        return 0
    from . import repair

    newest, before = builds[0], builds[1]
    live = {s.id: s.name for s in db.symbols if not s.retired}
    lost = (set(live) & set(before.values)) - set(newest.values)
    names = {live[i] for i in lost if missing_reason(newest, i) == "quarantined"}
    return len(names & repair.tier0_names(db))


def build_data(db: SourceDB, *, latest_game_version: str | None = None,
               dates: dict[str, str] | None = None, patch_day: dict | None = None,
               repairs_open: bool = False) -> dict:
    """Public status summaries only; names of functions and analysis records stay in the source catalogs.

    dates: the last day each build's data changed (data_dates); a build's date is the later of that and resolved_at.
    patch_day: patch_day_status() of patch day's status file. Its version counts as known as soon as patch day
    has read the exe, before its pull request opens; its state shows only while that version has no published data.
    repairs_open: repair_in_progress() for the published build (a Wave 2 pull request is open). With it, quarantined
    IDs of Tier 0 on the published build (lost_why "quarantined") or patch day's `repairs_open` for that build, the newest
    data shows as live with repairs still in progress (`latest_game.repairs_in_progress`). Quarantined IDs trigger
    that only while some are Tier 0 (`patch.tier0_under_review`); the others are `patch.background_under_review`."""
    def updated(b) -> str:
        return max(b.meta.get("resolved_at", "") or "", (dates or {}).get(b.build, ""))

    builds = list(reversed(mods._builds(db)))[:2]
    published = builds[0].build if builds else ""
    latest = published
    known = [v for v in (latest_game_version, (patch_day or {}).get("version")) if v is not None]
    if known:
        newest_known = max(known, key=_version_key)
        if not published or _version_key(newest_known) > _version_key(published):
            latest = newest_known
    symbols = db.by_name()
    enrolled = json.loads((catalog.docs_dir(db) / "mods.json").read_text(encoding="utf-8"))["mods"]
    scanned = compat.load(db)
    out = compat.opt_outs(db)
    excluded_mods, excluded_authors = _exclusions(db)

    def identity(m):
        page = m.get("nexus", "").split("?", 1)[0].split("#", 1)[0].rstrip("/")
        return {**m, "nexus_id": m.get("nexus_id") or compat.nexus_id(page) or -1}

    def excluded_record(m):
        i = identity(m)
        return (compat.opted_out(i, out) or i["nexus_id"] in excluded_mods or compat.unpublished(m)
                or (m.get("author") or "").strip().casefold() in excluded_authors)

    excluded = [m for m in scanned + enrolled if excluded_record(m)]
    excluded_ids = {identity(m)["nexus_id"] for m in excluded} - {-1}

    def allowed(m):
        i = identity(m)
        return not excluded_record(m) and i["nexus_id"] not in excluded_ids

    scanned = [m for m in scanned if allowed(m)]
    enrolled = [m for m in enrolled if allowed(m)]
    by_nexus = {m["nexus_id"]: m for m in scanned}

    def id_counts(names, build):
        selected = [symbols.get(name) for name in set(names)]
        # This is the has_value callback used by mods.build_statuses; zero is valid.
        found = sum(bool(s and not s.retired and s.id in build.values) for s in selected)
        return {"found": found, "total": len(selected)}

    by_id = db.by_id()

    def has_value(name, build):
        return bool((s := symbols.get(name)) and not s.retired and s.id in build.values)

    def taken_over(name, build):
        """The game changed what the code of ID `name` does on build, and the ID that took over has an address."""
        s = symbols.get(name)
        if not s or s.retired or missing_reason(build, s.id) != "changed-meaning":
            return False
        new = successor(s, by_id)
        return bool(new and new.id in build.values)

    def ready_addresses(addresses, build):
        """(ready, changed): how many of the addresses with a CDAL ID have one with an address on build, and how many
        of the others have an ID the game changed whose new ID has one; (None, 0) without groups."""
        if build is None or not compat.valid_address_groups(addresses):
            return None, 0
        ready = changed = 0
        for g in addresses["groups"]:
            if any(has_value(n, build) for n in g["ids"]):
                ready += g["n"]
            elif any(taken_over(n, build) for n in g["ids"]):
                changed += g["n"]
        return ready, changed

    code_reviews = compat.code_reviews(db)

    def ready_and_changed(addresses):
        ready, changed = ready_addresses(addresses, builds[0] if builds else None)
        return {"ready": ready, "changed": changed}

    companions = companion_runs(scanned, published)
    rows = []
    for m in enrolled:
        scan = by_nexus.get(identity(m)["nexus_id"])
        features = m.get("features", [])
        names = {name for feature in features for name in feature["ids"]}
        per_build = {}
        for b in builds:
            st = m.get("builds", {}).get(b.build)
            if st is None:
                raise ValueError(f"mods.json has no enrolled status for {b.build}; run cdal gen first")
            coverage = st.get("ids")
            if coverage is None:
                coverage = id_counts(names, b)
            per_build[b.build] = {"status": st["status"],
                                  "features": {"available": len(features) - len(st.get("off", [])),
                                               "total": len(features)},
                                  "ids": {k: coverage[k] for k in ("found", "total")}}
            replaced = {old: new for o in st.get("off", []) for old, new in (o.get("replaced_by") or {}).items()}
            if replaced:
                # How many IDs the game changed the meaning of, which the mod must swap for new ones (mods.status).
                # Only the count: the public files never name the IDs or features a mod uses.
                per_build[b.build]["replaced"] = len(replaced)
            if st.get("mod_update"):
                per_build[b.build]["mod_update"] = True
            if st.get("adapted"):
                per_build[b.build]["adapted"] = len(st["adapted"])
            if st.get("bsx_unchecked"):
                per_build[b.build]["bsx_unchecked"] = True
            if st.get("pinned_addresses") or m.get("pinned_addresses"):
                per_build[b.build]["pinned_addresses"] = True
        lab_now = in_game_summary(lab_runs((scan or {}).get("in_game"), companions,
                                           [m["name"], (scan or {}).get("name", "")], identity(m)["nexus_id"]),
                                  published, identity(m)["nexus_id"])
        features_now = per_build.get(published, {}).get("features") or {"available": 0, "total": 0}
        pack = m.get("pack") if isinstance(m.get("pack"), dict) else None
        rows.append({"key": m["key"], "group": "enrolled", "name": m["name"], "author": m.get("author", ""),
                     "nexus": _nexus(m.get("nexus", "")), "builds": per_build, "lab": lab_now,
                     # Its own site pack: addresses the status above doesn't count (ENROLL.md); sites is None
                     # when the author hasn't given the pack's numbers.
                     "site_pack": ({"sites": pack.get("sites"), "signed": pack.get("signed")} if pack
                                   else {"sites": None, "signed": None} if m.get("site_pack") else None),
                     **({"pinned_addresses": True} if m.get("pinned_addresses") else {}),
                     "coverage": coverage_summary(None, None, features_now),
                     "supported": supported_summary(lab_now, (scan or {}).get("addresses"),
                                                    per_build.get(published, {}).get("ids"), features_now),
                     **{k: compat.public_date((scan or {}).get(k)) for k in compat.NEXUS_DATE_FIELDS}})

    enrolled_ids = {identity(m)["nexus_id"] for m in enrolled} - {-1}
    for m in scanned:
        if m["nexus_id"] in enrolled_ids:
            continue  # One row per mod; enrollment takes precedence over its scan forecast.
        names = {i["name"] for i in m.get("ids", [])}
        outdated = m.get("outdated")
        patterns = m.get("pattern_counts")
        history = m.get("pattern_history")
        history = history if isinstance(history, dict) else {}
        per_build = {}
        for b in builds:
            coverage = id_counts(names, b)
            # An outdated mark describes its recorded build, not every older build.
            stale = outdated and outdated.get("build") == b.build
            counts = patterns if b.build == m.get("scan_build") else history.get(b.build)
            scan_build = b.build if compat.valid_pattern_counts(counts) else m.get("scan_build")
            status, check = scanned_status(coverage["total"], coverage["total"] - coverage["found"],
                                           counts, scan_build, b.build)
            per_build[b.build] = {"status": "outdated" if stale else status, "check": check,
                                  "pattern_counts": ({k: counts[k] for k in ("total", "not_found")}
                                                     if compat.valid_pattern_counts(counts) else None),
                                  "ids": coverage}
            if stale:
                # Which reason compat.outdated gave, so the hover names that one; its text stays private.
                per_build[b.build]["outdated"] = ("said" if str(outdated.get("why", "")).startswith("in game it said")
                                                  else "fixed" if outdated.get("fixed") else "patterns")
                if outdated.get("fixed"):
                    per_build[b.build]["outdated_for"] = outdated["fixed"]  # the version its fixed addresses are for
        runs = lab_runs(m.get("in_game"), companions, [m["name"]], m["nexus_id"])
        lab_now = in_game_summary(runs, published, m["nexus_id"])
        review = compat.code_review(code_reviews, m)
        for b in builds:
            # No byte pattern to predict from: CDAL's data decides (same_places), never whether a start went well.
            # A pattern scan that found none or less than half of a mod's patterns is a weaker witness than a reading that followed the
            # places on this very build: the scan may have seen one stale fallback of many patterns (PF-062).
            counted = per_build[b.build].get("pattern_counts") or {}
            few_found = bool(counted.get("total")) and 2 * counted["not_found"] > counted["total"]
            # So is a scan that has no complete counts ("unchecked").
            unchecked = per_build[b.build]["status"] == "unchecked"
            read = compat.places_on(review, b.build) if few_found or unchecked else None
            if read and not read.get("only"):
                per_build[b.build].pop("outdated", None)
                per_build[b.build].pop("outdated_for", None)
                per_build[b.build].update(status=read["status"], check="reviewed", places=read["places"], missing=read["missing"])
                if read["status"] == "outdated":
                    per_build[b.build]["outdated"] = "places"
            elif per_build[b.build]["status"] in NO_FORECAST:
                # Its own runs only: a run that names it in `with` records the places of that run's mod (PF-060).
                same = same_places(m.get("in_game") or [], b.build, review, m.get("addresses"),
                                   lambda name, build=b: has_value(name, build), m.get("pinned"))
                said = compat.places_on(review, b.build)
                # "searches" only infers that the mod finds its places again; a reading that followed them knows.
                if same and not (said and same["check"] == "searches"):
                    per_build[b.build].update(status="ok", **same)
                elif said:
                    # Two readings of its code agreed which places it uses (compat.review_places).
                    per_build[b.build].update(status=said["status"], check="reviewed", places=said["places"],
                                              missing=said["missing"])
                    if said["status"] == "outdated":
                        per_build[b.build]["outdated"] = "only" if said.get("only") else "places"
                        if said.get("only"):
                            per_build[b.build]["outdated_for"] = said["only"]
        row = {"key": m["key"], "group": "scanned", "name": m["name"], "author": m.get("author", ""),
               "nexus": _nexus(m.get("nexus", "")), "builds": per_build, "lab": lab_now,
               "coverage": coverage_summary(m.get("addresses"), per_build.get(published, {}).get("ids"),
                                            **ready_and_changed(m.get("addresses")), ran=lab_ran_any(runs),
                                            unfound=((per_build.get(published, {}).get("pattern_counts") or {})
                                                     .get("not_found") or 0),
                                            review=compat.code_review(code_reviews, m)),
               "supported": supported_summary(lab_now, m.get("addresses"), per_build.get(published, {}).get("ids")),
               "_lab_any": lab_ran_any(runs),  # for the hovers only; data_json leaves "_" keys out
               **{k: compat.public_date(m.get(k)) for k in compat.NEXUS_DATE_FIELDS}}
        if builds:
            newest_status = per_build[published]
            previous = builds[1].build if len(builds) > 1 else ""
            update = update_summary(
                m.get("lost_patterns"), newest_status["check"], newest_status["pattern_counts"], lab_now,
                in_game_summary(runs, previous, m["nexus_id"]) if previous else {"verdict": "untested"}, published,
                lambda name: bool((s := symbols.get(name)) and not s.retired and s.id in builds[0].values),
                m.get("misplaced_patterns"))
            if update:
                row["update"] = update
        rows.append(row)
    rows.sort(key=lambda m: (m["group"] != "enrolled", m["name"].casefold(), m["key"]))
    summary = {g: {s: sum(m["group"] == g and m["builds"][builds[0].build]["status"] == s for m in rows)
                   if builds else 0 for s in STATUSES}
               for g in ("enrolled", "scanned")}
    patch = None
    counts = {b.build: ids for b, ids in mods.id_counts(db)}
    if builds:
        newest = builds[0]
        ids = counts[newest.build]
        patch = {"build": newest.build, "game_version": newest.meta.get("game_version") or "",
                 "previous": builds[1].build if len(builds) > 1 else "",
                 "previous_game_version": builds[1].meta.get("game_version") or "" if len(builds) > 1 else "",
                 "date": updated(newest),
                 "ids": {k: ids[k] for k in ("found", "total", "gone", "held", "lost")}, "lost_why": dict(ids["lost_why"]),
                 "rescue": {v: sum((m.get("update") or {}).get("verdict") == v for m in rows) for v in RESCUE}}
    pending = latest != published
    matches_latest = bool(pending and patch_day and patch_day.get("version") == latest)
    state = patch_day["state"] if matches_latest else None
    if state not in PATCH_DAY_STATES:
        state = None
    progress = None
    if matches_latest and (raw_prog := _patch_day_progress(patch_day.get("progress"))):
        progress = {k: v for k, v in raw_prog.items() if k != "mods"}
        public_keys = {m["key"] for m in rows if m["group"] == "enrolled"}
        if raw_prog.get("mods"):
            filtered = {k: v for k, v in raw_prog["mods"].items() if k in public_keys}
            if filtered:
                progress["mods"] = filtered
    # Wave 1 is live, Wave 2 isn't done: IDs on the published build are still under review (quarantined, not
    # changed meaning, removed or held), or a repair/<build> pull request is open.
    under_review = int(patch["lost_why"].get("quarantined", 0)) if patch else 0
    # Tier 0 (what BSX and enrolled mods use, repair.tier0_names) decides the banner; the rest is background work
    # that keeps its exact count in about_lost_quarantined. Only the two integers are public, never the names.
    tier0_under_review = _tier0_under_review(db, builds) if patch else 0
    open_ = bool(repairs_open) or bool(under_review > 0 and patch_day and patch_day.get("version") == published
                                       and patch_day.get("repairs_open") is True)
    if patch:
        patch["repairs_open"] = open_
        patch["under_review"] = under_review
        patch["tier0_under_review"] = tier0_under_review
        patch["background_under_review"] = max(0, under_review - tier0_under_review)
    repairing = bool(published) and not pending and (open_ or tier0_under_review > 0)
    latest_game = {"version": latest, "cdal_update_pending": pending, "patch_day": state,
                   "repairs_in_progress": repairing}
    if progress is not None:
        latest_game["progress"] = progress
    return {"latest_game": latest_game, "patch": patch,
            "builds": [{"build": b.build, "date": updated(b)} for b in builds],
            "mods": rows, "summary": summary, "credits": credit_data(db),
            "pattern_mods": {"total": sum(m["group"] == "scanned" for m in rows),
                             "with": sum(m["group"] == "scanned" and builds
                                         and ((m["builds"][builds[0].build].get("pattern_counts") or {}).get("total") or 0) > 0
                                         for m in rows)},
            "game_builds": game_builds_data(db, enrolled)}


def _replacement_info(b, s, by_id, ads: dict[int, dict]) -> dict | None:
    """Return replacement target metadata for a changed-meaning ID on build `b`, or None."""
    if missing_reason(b, s.id) != "changed-meaning":
        return None
    rep = replacement(b, s, by_id)
    if rep is not None:
        return {"target": rep.id, "name": rep.name, "available": True}
    target = None
    for name, num in _SUCCESSOR.findall(str(b.meta.get("quarantined", {}).get(str(s.id), ""))):
        cand = by_id.get(int(num))
        if cand is not None and cand.name == name and not cand.retired and cand.id != s.id:
            target = cand
    target = target or successor(s, by_id)
    if target is None:
        return None
    return {"target": target.id, "name": target.name, "available": (target.id in b.values) or (target.id in ads)}


def game_builds_data(db: SourceDB, enrolled: list[dict] | None = None) -> dict:
    """The Game builds tab: every build, newest first, with what identifies its exe (game version, Steam build,
    PE fingerprint, SHA-256 and size where recorded) and every live ID's address on it. Comes from db/builds and
    db/symbols on every site build, so patch day's new build shows up by itself. Also exports opt-in public_mods
    for enrolled mods with public_ids: true."""
    from .catalog import STATUS_WORDS

    live = sorted((s for s in db.symbols if not s.retired), key=lambda s: s.id)
    by_id = db.by_id()
    builds = []
    for b, ids in reversed(mods.id_counts(db)):
        ads = adapters_of(b)
        build_adapters: dict[str, dict] = {}
        build_replacements: dict[str, dict] = {}
        values = []
        for s in live:
            v = b.values.get(s.id)
            if v:
                values.append(["%X" % v.value, STATUS_WORDS.get(v.status, v.status)])
            elif s.id in ads:
                values.append([None, "adapted"])
                spec = ads[s.id]
                tid = spec.get("target")
                target_sym = by_id.get(tid) if isinstance(tid, int) else None
                if target_sym is not None and not target_sym.retired:
                    build_adapters[str(s.id)] = {
                        "target": target_sym.id,
                        "name": target_sym.name,
                        "kind": str(spec.get("kind") or ""),
                        "reason": str(spec.get("reason") or ""),
                    }
            else:
                reason = missing_reason(b, s.id) or "not-found"
                values.append([None, reason])
                if reason == "changed-meaning":
                    rinfo = _replacement_info(b, s, by_id, ads)
                    if rinfo is not None:
                        build_replacements[str(s.id)] = rinfo
        m = b.meta
        bdoc = {"build": b.build, "game_version": m.get("game_version") or "",
                "game_version_from": m.get("game_version_from") or "",
                "steam_build_id": m.get("steam_build_id") or "", "added": m.get("resolved_at") or "",
                "pe_timestamp": f"0x{b.pe_timestamp:08X}", "size_of_image": f"0x{b.size_of_image:X}",
                "exe_sha256": m.get("exe_sha256") or "", "exe_size": m.get("exe_size"),
                "bsx_checked": bool(m.get("bsx_checked")),
                "ids": {k: ids[k] for k in ("found", "total", "gone", "held")}, "values": values}
        if build_adapters:
            bdoc["adapters"] = build_adapters
        if build_replacements:
            bdoc["replacements"] = build_replacements
        builds.append(bdoc)

    symbols = db.by_name()
    public_mods = []
    for m in enrolled or []:
        if m.get("public_ids") is not True:
            continue
        live_ids = sorted({
            s.id
            for f in m.get("features") or []
            for name in f.get("ids") or []
            if (s := symbols.get(name)) and not s.retired
        })
        if not live_ids:
            continue
        public_mods.append({
            "key": str(m.get("key") or ""),
            "name": str(m.get("name") or ""),
            "author": str(m.get("author") or ""),
            "nexus": _nexus(str(m.get("nexus") or "")),
            "ids": live_ids,
        })
    public_mods.sort(key=lambda item: (item["name"].casefold(), item["key"]))
    return {"ids": [[s.id, s.name, s.kind] for s in live], "builds": builds, "public_mods": public_mods}


def _search_example(doc: dict) -> dict | None:
    """A real ID for the Game builds search box's example: the lowest-numbered one with an address on the newest
    build, so the example always finds something."""
    ids, builds = doc.get("ids") or [], doc.get("builds") or []
    if builds:
        for (num, name, _kind), (value, _status) in zip(ids, builds[0]["values"]):
            if value:
                return {"name": name.split("::", 1)[0], "id": num, "address": f"0x{value}"}
    return None


def game_builds_js(data: dict) -> str:
    """game-builds.js: the Game builds tab's data for every language's page, one file so it isn't copied seven
    times. A script, not JSON, so the page also works opened from disk."""
    doc = site_hub.strip_em_dash(data.get("game_builds") or {"ids": [], "builds": []})
    body = json.dumps(doc, ensure_ascii=False, separators=(",", ":"), sort_keys=True).replace("<", "\\u003c")
    return f"window.CDAL_GAME_BUILDS={body};\n"


def data_json(data: dict) -> str:
    """status.json: opt-in enrolled mod status and public build/database summaries.
    Third-party scanned mods, reference credits, and private lab fields are omitted."""
    out = {k: v for k, v in data.items() if k not in ("credits", "pattern_mods")}
    if "game_builds" in out:
        # The per-build summaries only; every ID's address, adapter, and replacement data live in game-builds.js.
        out["game_builds"] = [
            {k: v for k, v in b.items() if k not in ("values", "adapters", "replacements")}
            for b in out["game_builds"]["builds"]
        ]
    # Export only author opt-in enrolled mods; strip private "_" keys and co-running mod lists.
    out["mods"] = [
        {**{k: v for k, v in m.items() if not k.startswith("_")},
         **{k: {x: v for x, v in m[k].items() if x != "others"} for k in ("supported", "lab") if k in m}}
        for m in out.get("mods", []) if m.get("group") == "enrolled"
    ]
    if "summary" in out and isinstance(out["summary"], dict):
        out["summary"] = {"enrolled": dict(out["summary"].get("enrolled") or {})}
    return json.dumps(out, ensure_ascii=False, indent=2, sort_keys=True) + "\n"


UNAVAILABLE_ON_NEXUS = re.compile(r"\b403\b.*\bnot available\b", re.IGNORECASE)


def refresh_nexus_dates(data: dict, client, previous: dict | None = None, *,
                        force: bool = False, now: datetime | None = None) -> dict:
    """Refresh only public date fields; never download a mod or change its compatibility."""
    from . import nexus
    fields = ("newest_main_file_upload", "nexus_updated", "nexus_checked")
    cached = {compat.nexus_id(m.get("nexus", "")): m for m in (previous or {}).get("mods", [])
              if _nexus(m.get("nexus", ""))}
    current = now or datetime.now(timezone.utc)
    counts = {"refreshed": 0, "cached": 0, "unavailable": 0}

    def checked(row):
        value = compat.public_date(row.get("nexus_checked"))
        return datetime.fromisoformat(value.replace("Z", "+00:00")).replace(tzinfo=timezone.utc) if value else None

    for row in data["mods"]:
        mid = compat.nexus_id(row["nexus"])
        if mid is None:
            continue
        old = cached.get(mid, {})
        old_check, row_check = checked(old), checked(row)
        if (old_check and old_check <= current and (not row_check or old_check > row_check)
                and "newest_main_file_upload" in old):
            row.update({key: compat.public_date(old.get(key)) for key in fields})
            row_check = old_check
        if (not force and row_check and row.get("newest_main_file_upload")
                and 0 <= (current - row_check).total_seconds() < 5 * 3600):
            counts["cached"] += 1
            continue
        try:
            files = client.get(f"/v1/games/crimsondesert/mods/{mid}/files.json", missing_ok=True)
            mod = client.get(f"/v1/games/crimsondesert/mods/{mid}.json", missing_ok=True)
        except nexus.NexusError as exc:
            # Nexus answers 403 "Mod not available" for a hidden or removed mod and "File currently not
            # available" for one under moderation: no dates, the rest of the site still builds.
            if not UNAVAILABLE_ON_NEXUS.search(str(exc)):
                raise  # Keep the published site and its last successful check on transient/auth failures.
            files = mod = None
        if files is None or mod is None:
            row["newest_main_file_upload"] = ""
            counts["unavailable"] += 1
            continue
        row.update(newest_main_file_upload=nexus.main_file_uploaded(files),
                   nexus_updated=compat.public_date(mod.get("updated_time")),
                   nexus_checked=(now or datetime.now(timezone.utc)).strftime("%Y-%m-%dT%H:%M:%SZ"))
        counts["refreshed"] += 1
    return counts


CSS = """
:root { color-scheme: light dark; --bg:#fff; --surface:#f3f4f6; --line:#e3e5e9;
  --text:#0d1015; --muted:#5f6672; --accent:#d7263d; --ok:#1f7a3d; --warn:#9a6700; --fail:#c42b1c; --runs:#5a7d68; }
@media (prefers-color-scheme:dark) {
  :root { --bg:#0d1015; --surface:#171b22; --line:#2f3540; --text:#e8eaed;
    --muted:#a0a7b2; --accent:#f04b60; --ok:#6cc08a; --warn:#d9a92b; --fail:#f07a6a; --runs:#93b3a0; }
}
* { box-sizing:border-box; }
body { margin:0; background:var(--bg); color:var(--text); font:14px/1.5 system-ui,"Segoe UI","Yu Gothic UI","Meiryo",
  "Microsoft YaHei UI","PingFang SC","Malgun Gothic","Apple SD Gothic Neo","Noto Sans CJK SC",sans-serif; }
.langs { display:flex; flex-wrap:wrap; gap:4px 12px; font-size:12px; color:var(--muted); margin-bottom:10px; }
.langs a[aria-current] { color:var(--text); font-weight:600; text-decoration:none; }
.machine-note { border-left:3px solid var(--line); padding:6px 12px; color:var(--muted); font-size:12px; }
main { max-width:1320px; margin:auto; padding:32px 28px; }
h1 { margin:0; font-size:24px; font-weight:650; letter-spacing:-.6px; }
h2,h3 { font-size:14px; margin:20px 0 8px; }
p { margin:8px 0; }
a { color:inherit; text-decoration-color:var(--muted); text-underline-offset:3px; }
a:hover { text-decoration-color:var(--accent); }
:focus-visible { outline:2px solid var(--accent); outline-offset:3px; }
header { margin-bottom:20px; }
.heading { display:flex; align-items:baseline; flex-wrap:wrap; gap:8px 20px; }
.game-version { font-size:16px; }
.update-note { border-left:3px solid var(--warn); background:var(--surface); padding:10px 14px; }
.about-body { border-left:3px solid var(--accent); background:var(--surface); padding:14px 18px; margin:10px 0 16px; }
.about-head { font-size:15px; margin:0 0 12px; }
.about-pending { border-left:3px solid var(--warn); padding:4px 12px; margin:0 0 12px; }
.about-grid { display:grid; grid-template-columns:repeat(auto-fit,minmax(260px,1fr)); gap:12px; }
.about-card { background:var(--bg); border:1px solid var(--line); border-radius:6px; padding:14px 16px; min-width:0; }
.about-card h3 { margin:0 0 8px; font-size:13px; text-transform:uppercase; letter-spacing:.04em; color:var(--muted); }
.about-card h4 { margin:14px 0 4px; font-size:13px; font-weight:600; }
.about-card p { margin:0; }
.about-big { font-size:26px; font-weight:650; letter-spacing:-.5px; font-variant-numeric:tabular-nums; }
.about-big span { font-size:14px; font-weight:400; color:var(--muted); letter-spacing:0; }
.about-counts { margin:0; }
.about-counts>div { display:flex; justify-content:space-between; gap:12px; padding:3px 0; border-bottom:1px solid var(--line); }
.about-counts>div:last-child { border-bottom:0; }
.about-counts dt { display:flex; align-items:center; gap:7px; min-width:0; }
.about-counts dd { margin:0; font-variant-numeric:tabular-nums; font-weight:600; }
.about-counts .rescue { width:10px; height:10px; padding:0; margin:0 3px; }
.about-notes { margin-top:14px; color:var(--muted); font-size:13px; }
.about-notes h3 { margin:0 0 4px; font-size:13px; color:var(--text); }
.about-notes ul { margin:0; padding-left:18px; } .about-notes li { margin:3px 0; }
.about-notes strong { color:var(--text); }
.muted,.column-label { color:var(--muted); }
.filters { display:flex; flex-wrap:wrap; align-items:center; gap:12px 18px; }
.search { flex:1 1 190px; max-width:300px; }
input[type=search] { width:100%; }
input,button,select { font:inherit; color:inherit; }
input[type=search],input[type=date],select,button { border:1px solid var(--line); border-radius:4px; background:var(--bg); padding:7px 10px; }
fieldset { border:0; margin:0; padding:0; display:flex; gap:4px; }
button { cursor:pointer; }
button[aria-pressed=true] { border-color:var(--accent); box-shadow:inset 0 -2px var(--accent); }
input[type=checkbox] { accent-color:var(--accent); }
.sort { white-space:nowrap; }
.watchlist-note { flex-basis:100%; margin:0; font-size:12px; }
.no-id-option { display:block; margin:0 0 12px; color:var(--muted); font-size:12px; }
main:not(:has(#include-no-ids:checked)) tr[data-opt-in=true] { display:none; }
/* Labels at the top of each filter, controls at its bottom: a label that wraps to two lines (de, es, fr) never
   pushes its control below the others. Every control has the same height, so their tops line up too. */
.column-filters { display:grid; grid-template-columns:20% 7% 13% 18% 12% 10% 12% 8%; align-items:stretch;
  border-top:1px solid var(--line); padding:12px 0 14px; }
.column-filters>div { padding:0 6px 0 12px; min-width:0; display:flex; flex-direction:column; }
.column-filters label { display:block; font-size:12px; color:var(--muted); margin-bottom:4px; }
.column-filters input,.column-filters select { width:100%; padding:6px 8px; }
.column-filters>div:not(.date-range)>input,.column-filters>div:not(.date-range)>select,.filter-actions button {
  margin-top:auto; height:2.25rem; }
.column-filters>.date-range { grid-column:6/-1; display:flex; flex-direction:row; flex-wrap:wrap; align-items:center; gap:6px 10px; padding-top:10px; }
.column-filters .date-range label { display:inline; margin:0; }
.column-filters .date-range input { width:auto; }
.filters-toggle { display:none; }
.filter-actions { display:flex; flex-direction:column; align-items:flex-start; gap:6px; font-size:12px; color:var(--muted); }
.filter-actions button { padding:6px 10px; }
th:has(>.col-sort) { padding:0; }
.col-sort { display:flex; align-items:flex-end; gap:6px; width:100%; min-height:24px; padding:10px 12px; border:0;
  border-radius:0; background:none; color:inherit; font-weight:500; text-align:left; }
.col-sort:hover,th[aria-sort] .col-sort { color:var(--text); }
th[aria-sort=ascending] .col-sort::after { content:"↑"; content:"↑" / ""; }
th[aria-sort=descending] .col-sort::after { content:"↓"; content:"↓" / ""; }
table { width:100%; border-collapse:collapse; table-layout:fixed; text-align:left; }
thead { color:var(--muted); font-size:12px; }
th { font-weight:500; padding:10px 12px; border-block:1px solid var(--line); vertical-align:bottom; }
th:first-child { width:20%; } th:nth-child(2) { width:7%; } th:nth-child(3) { width:13%; } th:nth-child(4) { width:18%; }
th:nth-child(5) { width:12%; } th:nth-child(6) { width:10%; } th:nth-child(7) { width:12%; } th:last-child { width:8%; }
td { padding:0; border-bottom:1px solid var(--line); }
.mod-row { display:grid; grid-template-columns:20% 7% 13% 18% 12% 10% 12% 8%; align-items:center;
  min-height:44px; }
.mod-row>span { padding:7px 12px; min-width:0; white-space:nowrap; }
.mod-name,.mod-author { display:block; overflow:hidden; text-overflow:ellipsis; }
.mod-row>span:first-child { display:flex; align-items:center; gap:4px; }
.mod-row>span:first-child>.mod-name { min-width:0; }
.cov { display:inline-flex; align-items:center; gap:7px; max-width:100%; }
.cov-bar { flex:0 0 44px; height:6px; border-radius:3px; background:var(--line); overflow:hidden; }
.cov-bar>span { display:block; height:100%; background:var(--warn); }
.cov.none .cov-text { color:var(--warn); } .cov.nothing .cov-text,.cov.nocode .cov-text { color:var(--muted); }
.cov-text { font-variant-numeric:tabular-nums; overflow:hidden; text-overflow:ellipsis; }
.cov { flex-wrap:wrap; row-gap:0; }
.cov-missing { flex-basis:100%; color:var(--warn); font-size:11px; line-height:14px; white-space:normal; }
.built { display:inline-flex; align-items:center; gap:5px; } .built.no { color:var(--muted); }
.built .mark svg { width:15px; height:15px; }
.tip-pop { position:absolute; z-index:10; max-width:min(340px,calc(100vw - 32px)); padding:8px 10px; font-size:13px;
  line-height:1.4; white-space:normal; color:var(--text); background:var(--surface); border:1px solid var(--line);
  border-radius:4px; box-shadow:0 4px 14px rgb(0 0 0 / .25); }
#mods [title]:not(a):not(button) { cursor:help; }
.cov-all { color:var(--ok); font-weight:600; padding:0 6px; border:1px solid currentColor; border-radius:3px; font-size:12px; }
.cov-dot { width:10px; height:10px; border-radius:50%; margin:0 3px; background:var(--line); }
.cov-dot.full { background:var(--ok); } .cov-dot.some { background:var(--warn); }
.cov-dot.none { background:transparent; border:1.5px solid var(--warn); }
@media (min-width:700px) and (max-width:1099px) { .cov-bar { display:none; } }
.use { display:block; overflow:hidden; text-overflow:ellipsis; }
.use.everything { color:var(--ok); } .use.hooks { color:var(--muted); }
.mod-name { font-weight:600; }
.track { display:inline-flex; align-items:center; gap:4px; flex-shrink:0;
  padding:4px 6px; font-size:12px; color:var(--muted); }
.track svg { width:14px; height:14px; }
.track[aria-pressed=true] { color:var(--accent); }
.track[aria-pressed=true] svg { fill:currentColor; }
.mark { display:inline-flex; vertical-align:middle; align-items:center; }
.mark svg { display:block; width:17px; height:17px; }
.ok { color:var(--ok); } .partly { color:var(--warn); } .broken,.problem { color:var(--fail); }
.none,.outdated,.unchecked,.nopatterns { color:var(--muted); } .runs { color:var(--runs); } .unsupported { color:var(--warn); }
.rescue { display:inline-block; max-width:calc(100% - 24px); overflow:hidden; text-overflow:ellipsis; vertical-align:middle;
  margin-left:4px; padding:0 5px; border:1px solid currentColor; border-radius:3px; font-size:11px; line-height:16px; }
.rescue.fixable { color:var(--ok); } .rescue.needs-ids { color:var(--warn); } .rescue.other { color:var(--muted); }
.exact-date { font-weight:400; color:var(--muted); }
.age:not([hidden])+.exact-date { display:none; }
time[data-age-band=recent] .age { color:var(--ok); }
time[data-age-band=aging] .age { color:var(--warn); }
time[data-age-band=old] .age { color:var(--fail); }
.column-label { display:none; }
.legend { border-bottom:1px solid var(--line); padding:24px 0; }
.legend>summary { margin:0; font-size:20px; font-weight:600; cursor:pointer; }
.legend[open]>summary { margin-bottom:16px; }
.about { margin:8px 0 14px; }
.about>summary { cursor:pointer; color:var(--muted); }
.authors-note { margin-top:2px; }
.legend-grid { display:grid; grid-template-columns:repeat(2,minmax(0,1fr)); gap:16px; }
.legend-block { border:1px solid var(--line); border-radius:6px; padding:18px; background:var(--surface); }
.legend-columns { grid-column:1/-1; }
.column-key { display:grid; grid-template-columns:max-content minmax(0,1fr); gap:6px 16px; margin:0; }
.column-key dt { font-weight:600; } .column-key dd { margin:0; color:var(--muted); }
.legend-block h3 { margin:0 0 10px; font-size:15px; }
.legend-block h3:not(:first-child) { margin-top:22px; }
.legend-block p { margin:8px 0 0; color:var(--muted); }
.legend-items { list-style:none; padding:0; margin:0; }
.legend-items li { display:grid; grid-template-columns:20px minmax(0,1fr); gap:10px; margin:14px 0; }
.legend-items li:last-child { margin-bottom:0; }
.legend-items .mark { align-self:start; margin-top:3px; }
.legend-items p { margin:3px 0 0; }
.age-key { display:flex; flex-wrap:wrap; gap:8px 20px; list-style:none; padding:0; margin:12px 0; }
.tabs { display:flex; flex-wrap:wrap; align-items:baseline; gap:0 20px; border-bottom:1px solid var(--line); margin:14px 0 18px; font-size:14px; }
.tabs a { padding:8px 0; text-decoration:none; color:var(--muted); }
.tabs a[aria-current] { color:var(--text); font-weight:600; box-shadow:inset 0 -2px var(--accent); }
.tabs .support { margin-left:auto; font-size:13px; }
.tabs .support span { color:var(--accent); }
.tabs .support:hover { color:var(--text); }
footer { display:flex; flex-wrap:wrap; gap:8px 24px; padding-top:18px; font-size:12px; color:var(--muted); }
.sr-only { position:absolute; width:1px; height:1px; padding:0; margin:-1px; overflow:hidden; clip-path:inset(50%); white-space:nowrap; border:0; }
[hidden] { display:none!important; }
@media (max-width:699px) {
  main { padding:22px 16px; }
  h1 { font-size:22px; }
  .heading { gap:4px; } .heading>.muted { width:100%; font-size:12px; }
  .about-grid { grid-template-columns:1fr; } .about-body { padding:12px; }
  .filters { gap:10px; } .search { flex-basis:100%; max-width:none; }
  fieldset { flex-wrap:wrap; } button { min-height:40px; }
  input,select { font-size:max(1rem,1em); }
  .column-filters { grid-template-columns:minmax(0,1fr) minmax(0,1fr); gap:12px 0; }
  .column-filters>div:first-child,.column-filters>.filter-actions,.column-filters>.date-range { grid-column:1/-1; }
  .column-filters:not(.open) { display:none; }
  .column-filters>div:not(.date-range)>input,.column-filters>div:not(.date-range)>select,.filter-actions button {
    height:auto; min-height:40px; }
  .filters-toggle { display:inline-flex; margin:4px 0 12px; }
  .filter-actions { flex-direction:row; align-items:center; justify-content:space-between; }
  thead.sortable { position:static; width:auto; height:auto; overflow:visible; clip-path:none; display:block; }
  thead.sortable tr { display:flex; flex-wrap:wrap; align-items:center; gap:6px; margin:0 0 4px; border:0; }
  thead.sortable tr::before { content:"Sort by"; width:100%; }
  thead.sortable th { display:block; width:auto; padding:0; border:0; }
  thead.sortable th:not([data-sort]) { display:none; }
  thead.sortable .col-sort { border:1px solid var(--line); border-radius:4px; padding:6px 10px; min-height:40px; }
  thead { position:absolute; width:1px; height:1px; overflow:hidden; clip-path:inset(50%); }
  table,tbody,tr,td { display:block; width:100%; }
  tr { margin:12px 0; border:1px solid var(--line); border-radius:4px; }
  td { border:0; }
  .mod-row { grid-template-columns:minmax(0,1fr) minmax(0,1fr) auto; padding:6px 4px; gap:2px 0; }
  .mod-row>span { padding:4px 10px; }
  .mod-row>span:first-child { grid-column:1/3; grid-row:1; }
  .mod-row>span:nth-child(n+2):nth-child(-n+5) { grid-column:1/-1; display:flex; align-items:center; gap:6px; }
  .mod-row>span:nth-child(2) { grid-row:3; } .mod-row>span:nth-child(3) { grid-row:4; }
  .mod-row>span:nth-child(4) { grid-row:5; } .mod-row>span:nth-child(5) { grid-row:6; }
  .mod-row>span:nth-child(6) { grid-column:3; grid-row:2; font-size:12px; }
  .mod-row>span:nth-child(7) { grid-column:1/3; grid-row:2; color:var(--muted); font-size:12px; }
  .mod-row>span:last-child { grid-column:3; grid-row:1; }
  .mod-name { white-space:normal; overflow-wrap:anywhere; }
  .mod-row>span:nth-child(6)>time { display:block; }
  .column-label { display:block; font-size:11px; margin-bottom:3px; font-weight:400; }
  .mod-row>span:first-child>.column-label,.mod-row>span:nth-child(n+6)>.column-label { display:none; }
  .mod-row>span:nth-child(n+2):nth-child(-n+5)>.column-label { margin:0; white-space:normal; }
  .mod-row>span:first-child { align-items:flex-start; }
  .legend { font-size:13px; }
  .legend-grid { grid-template-columns:1fr; }
  .column-key { grid-template-columns:1fr; } .column-key dd { margin-bottom:6px; }
  .legend-block { padding:16px; }
}
"""

# The only script: progressively enhance the already complete HTML; no requests or HTML injection.
AGE_RECENT_DAYS, AGE_AGING_DAYS = 7, 30  # the date colours; the page script and the legend both use them

SCRIPT = """
(() => {
  const controls = document.getElementById('filters');
  const body = document.getElementById('mods');
  const rows = Array.from(body.children);
  const field = id => document.getElementById(id);
  const [search, problems, includeNoIds, empty, note, columns] =
    ['search', 'problems', 'include-no-ids', 'empty', 'watchlist-note', 'column-filters'].map(field);
  const [fName, fEnrolled, fCoverage, fUse, fLatest, fUpdated, fFrom, fTo, fAuthor] =
    ['f-name', 'f-enrolled', 'f-coverage', 'f-use', 'f-latest', 'f-updated', 'f-from', 'f-to', 'f-author'].map(field);
  const toggle = field('filters-toggle');
  const mine = controls.querySelector('button[value="mine"]');
  const storageKey = 'cdal-status-my-mods-v1';
  // The page's language: texts from the l10n block, "3 days ago" and plurals from the browser's Intl.
  const L = JSON.parse(field('l10n').textContent), lang = document.documentElement.lang;
  const plural = new Intl.PluralRules(lang), ago = new Intl.RelativeTimeFormat(lang, { numeric: 'auto' });
  const say = (key, values = {}) => L[key].replace(/[{]([a-z_]+)[}]/g, (_, k) => values[k]);
  const many = (key, n) => say(`${key}_${plural.select(n)}` in L ? `${key}_${plural.select(n)}` : `${key}_other`, { n });
  const savedNote = L.saved;
  const dates = document.querySelectorAll('time[data-relative]');
  const daysSince = iso => Math.floor((Date.now() - Date.parse(iso)) / 86400000);
  function updateAges() {
    for (const time of dates) {
      const days = daysSince(time.dateTime);
      const age = time.querySelector('.age');
      age.textContent = ago.format(-days, 'day');
      age.hidden = days < 0;
      time.dataset.ageBand = days <= AGE_RECENT_DAYS ? 'recent' : days <= AGE_AGING_DAYS ? 'aging' : 'old';
    }
  }
  updateAges();
  window.setInterval(updateAges, 3600000);
  document.addEventListener('visibilitychange', () => { if (!document.hidden) updateAges(); });
  let tracked = new Set();
  let group = 'all', status = 'all', sort = null, sorted = '';
  const collator = new Intl.Collator(undefined, { numeric: true, sensitivity: 'base' });
  const severity = { broken: 0, partly: 1, outdated: 2, unchecked: 3, nopatterns: 4, none: 4, ok: 5 };
  const uses = { everything: 0, ids_pack: 1, pack: 2, hooks: 3, unknown: 4 };
  const lower = value => value.trim().toLocaleLowerCase();
  const info = new Map(rows.map(row => [row, { name: lower(row.dataset.name), author: lower(row.dataset.author),
    enrolled: row.dataset.group === 'enrolled', coverage: row.dataset.coverage, cov: Number(row.dataset.cov),
    use: row.dataset.use, latest: row.dataset.status, updated: row.dataset.updated, rescue: row.dataset.rescue,
    order: Number(row.dataset.order) }]));
  function compare(a, b) {
    const x = info.get(a), y = info.get(b);
    if (!sort) return x.order - y.order;
    const key = sort.key;
    if (key === 'updated' && (!x.updated || !y.updated)) return !x.updated - !y.updated || x.order - y.order;
    const result = key === 'enrolled' ? y.enrolled - x.enrolled
      : key === 'coverage' ? y.cov - x.cov
      : key === 'use' ? uses[x.use] - uses[y.use]
      : key === 'latest' ? severity[x.latest] - severity[y.latest]
      : key === 'updated' ? (x.updated < y.updated ? -1 : x.updated > y.updated ? 1 : 0)
      : collator.compare(a.dataset[key], b.dataset[key]);
    return (sort.dir === 'ascending' ? result : -result) || x.order - y.order;
  }
  const move = Object.hasOwn(Element.prototype, 'moveBefore')
    ? row => body.moveBefore(row, null) : row => body.append(row);
  const statusMatch = (select, value, rescue) => select.value === 'all'
    || (select.value.startsWith('rescue-') ? `rescue-${rescue}` === select.value
      : select.value === 'warnings' ? value === 'partly' || value === 'broken' : value === select.value);
  function dateMatch(updated) {
    const choice = fUpdated.value;
    if (choice === 'any') return true;
    if (choice === 'none' || !updated) return choice === 'none' && !updated;
    if (choice === 'range') {
      const day = updated.slice(0, 10);
      return (!fFrom.value || day >= fFrom.value) && (!fTo.value || day <= fTo.value);
    }
    const [within, days] = choice.split('-');
    return within === 'within' ? daysSince(updated) <= Number(days) : daysSince(updated) > Number(days);
  }
  function load() {
    try {
      const saved = JSON.parse(localStorage.getItem(storageKey) || '[]');
      tracked = new Set(Array.isArray(saved) ? saved.filter(id => typeof id === 'string') : []);
      note.textContent = savedNote;
    } catch {
      note.textContent = L.load_failed;
    }
  }
  function save() {
    try {
      localStorage.setItem(storageKey, JSON.stringify(Array.from(tracked).sort()));
      note.textContent = savedNote;
    } catch {
      note.textContent = L.save_failed;
    }
  }
  const heads = Array.from(document.querySelectorAll('th[data-sort]'));
  function update(message) {
    const query = lower(search.value), name = lower(fName.value), author = lower(fAuthor.value);
    field('date-range').hidden = fUpdated.value !== 'range';
    const order = sort ? `${sort.key} ${sort.dir}` : '';
    if (order !== sorted) {
      rows.slice().sort(compare).forEach(move);
      sorted = order;
    }
    let count = 0;
    for (const row of rows) {
      const selected = tracked.has(row.dataset.watchId);
      const track = row.querySelector('.track');
      const i = info.get(row);
      track.setAttribute('aria-pressed', String(selected));
      track.setAttribute('aria-label', selected ? say('stop_tracking', { name: track.dataset.name }) : track.dataset.label);
      track.title = selected ? L.remove : L.add;
      track.querySelector('.track-label').textContent = selected ? L.tracking : track.dataset.track;
      const show = (!query || row.dataset.search.includes(query))
        && (includeNoIds.checked || row.dataset.optIn !== 'true')
        && (group === 'all' || (group === 'mine' ? selected : row.dataset.group === group))
        && (status === 'all' || (status === 'problems' ? row.dataset.problem === 'true'
          : row.dataset.status === status))
        && (!name || i.name.includes(name)) && (!author || i.author.includes(author))
        && (fEnrolled.value === 'all' || (fEnrolled.value === 'yes') === i.enrolled)
        && (fCoverage.value === 'all' || fCoverage.value === i.coverage)
        && (fUse.value === 'all' || fUse.value === i.use)
        && statusMatch(fLatest, i.latest, i.rescue) && dateMatch(i.updated);
      row.hidden = !show;
      if (show) count++;
    }
    const trackedCount = rows.filter(row => tracked.has(row.dataset.watchId)).length;
    mine.textContent = say('my_mods', { n: trackedCount });
    empty.textContent = group === 'mine' && trackedCount === 0 ? L.empty_mine : empty.dataset.none;
    empty.hidden = count !== 0;
    controls.querySelectorAll('button[data-filter]').forEach(button => {
      button.setAttribute('aria-pressed', String(button.value === (button.dataset.filter === 'group' ? group : status)));
    });
    for (const th of heads) {
      if (sort && th.dataset.sort === sort.key) th.setAttribute('aria-sort', sort.dir);
      else th.removeAttribute('aria-sort');
    }
    problems.checked = Boolean(sort && sort.key === 'latest' && sort.dir === 'ascending');
    const active = [fName.value.trim(), fAuthor.value.trim(), fEnrolled.value !== 'all', fCoverage.value !== 'all',
      fUse.value !== 'all', fLatest.value !== 'all', fUpdated.value !== 'any'].filter(Boolean).length;
    toggle.textContent = active ? say('filters_on', { n: active }) : toggle.dataset.label;
    field('shown').textContent = many('shown', count);
    field('count').textContent = `${message ? message + ' ' : ''}${many('shown', count)}`;
  }
  for (const th of heads) {
    const button = document.createElement('button');
    button.type = 'button';
    button.className = 'col-sort';
    button.textContent = th.textContent;
    th.replaceChildren(button);
    button.addEventListener('click', () => {
      const dir = sort && sort.key === th.dataset.sort && sort.dir === 'ascending' ? 'descending' : 'ascending';
      sort = { key: th.dataset.sort, dir };
      update(say(`sorted_${dir}`, { column: button.textContent }));
    });
  }
  body.closest('table').tHead.classList.add('sortable');
  controls.querySelectorAll('button').forEach(button => {
    button.addEventListener('click', () => {
      const field = button.dataset.filter;
      if (field === 'group') {
        group = button.value;
        if (group === 'mine' && rows.some(row => tracked.has(row.dataset.watchId) && row.dataset.optIn === 'true')) includeNoIds.checked = true;
      }
      else status = button.value;
      update();
    });
  });
  rows.forEach(row => {
    const button = row.querySelector('.track');
    button.hidden = false;
    button.addEventListener('click', event => {
      event.stopPropagation();
      const id = row.dataset.watchId;
      if (tracked.has(id)) tracked.delete(id);
      else tracked.add(id);
      save(), update();
    });
  });
  window.addEventListener('storage', event => {
    if (event.key === storageKey || event.key === null) { load(); update(); }
  });
  search.addEventListener('input', () => update());
  problems.addEventListener('change', () => {
    sort = problems.checked ? { key: 'latest', dir: 'ascending' } : null;
    update(problems.checked ? L.warnings_first : L.default_order);
  });
  includeNoIds.addEventListener('change', () => update());
  columns.addEventListener('input', () => update());
  toggle.addEventListener('click', () => {
    toggle.setAttribute('aria-expanded', String(columns.classList.toggle('open')));
  });
  field('clear-filters').addEventListener('click', () => {
    for (const input of [search, fName, fAuthor, fFrom, fTo]) input.value = '';
    fEnrolled.value = fCoverage.value = fUse.value = fLatest.value = 'all';
    fUpdated.value = 'any';
    status = 'all', sort = null;
    update(L.cleared);
  });
  // Tap (or click) anything in a row that has a tooltip to read it: phones have no hover. textContent only.
  const pop = Object.assign(document.createElement('div'), { className: 'tip-pop', role: 'tooltip', hidden: true });
  let tipFor = null;
  const hideTip = () => { pop.hidden = true; tipFor = null; };
  body.addEventListener('click', event => {
    const target = event.target.closest('[title]');
    if (!target || !body.contains(target) || target.closest('a,button')) return;
    if (tipFor === target) return hideTip();
    event.stopPropagation();
    tipFor = target, pop.textContent = target.title, pop.hidden = false;
    const box = target.getBoundingClientRect(), room = document.documentElement.clientWidth - pop.offsetWidth - 16;
    Object.assign(pop.style, { left: `${Math.max(16, Math.min(box.left, room)) + scrollX}px`, top: `${box.bottom + scrollY + 6}px` });
  });
  document.body.append(pop);
  document.addEventListener('click', event => { if (!pop.contains(event.target)) hideTip(); });
  document.addEventListener('keydown', event => { if (event.key === 'Escape') hideTip(); });
  load();
  if (rows.some(row => tracked.has(row.dataset.watchId))) group = 'mine';
  if (group === 'mine' && rows.some(row => tracked.has(row.dataset.watchId) && row.dataset.optIn === 'true')) includeNoIds.checked = true;
  controls.hidden = columns.hidden = toggle.hidden = false;
  update();
})();
"""


def _e(value) -> str:
    return escape(str(value), quote=True)


# ---------------------------------------------------------------- languages

LOCALES = Path(__file__).resolve().parent / "site_locales"
# English at the root, every other language in /<lang>/ (docs/maintainers/TRANSLATING.md). Adding one is a new
# site_locales/<lang>.json; the published files follow from this list.
LANGUAGES: tuple[str, ...] = tuple(i18n.languages(LOCALES))
# Thousands separators: digits stay Latin everywhere.
_GROUP = {"fr": " ", "de": ".", "es": "."}


class _Text:
    """One language's texts for the page: escaped, with `{name}` filled by values that are already HTML."""

    def __init__(self, lang: str):
        self.lang = lang
        self.texts = i18n.load(LOCALES, lang)

    def __call__(self, key: str, **html) -> str:
        return i18n.fill(_e(self.texts[key]), **html)

    def raw(self, key: str) -> str:
        return self.texts[key]

    def num(self, n: int) -> str:
        return f"{n:,}".replace(",", _GROUP.get(self.lang, ","))


def _lang_dir(lang: str) -> str:
    return "" if lang == i18n.SOURCE else f"{lang}/"


def output_files(languages: tuple[str, ...] = LANGUAGES) -> set[str]:
    """Every file `cdal site` writes, relative to its folder: the exact set site.yml publishes."""
    return {
        "index.html",
        "docs.html",
        "lua-api.html",
        "report-api.html",
        "examples.html",
        "game-builds.html",
        "mods.html",
        "requests.html",
        SITE_CSS,
        COMMON_JS,
        DOCS_JS,
        GAME_BUILDS_JS,
        LUA_API_JS,
        EXAMPLES_JS,
        REQUESTS_JS,
        "status.json",
        "delivery.json",
        ".nojekyll",
    }


def _head(T: _Text, title: str, page: str, extra_css: str = "") -> list[str]:
    """<html lang>, the hreflang links for every language, and the language switcher (plain links, no redirect)."""
    alternates = "".join(f'<link rel="alternate" hreflang="{_e(lang)}" href="{_e(SITE_URL + _lang_dir(lang) + page)}">'
                         for lang in LANGUAGES)
    alternates += f'<link rel="alternate" hreflang="x-default" href="{_e(SITE_URL + page)}">'
    return [f'<!doctype html><html lang="{_e(T.lang)}"><head><meta charset="utf-8">',
            '<meta name="viewport" content="width=device-width,initial-scale=1">',
            f'<meta name="robots" content="noindex,nofollow"><title>{title}</title>{alternates}',
            f'<style>{CSS}{extra_css}</style></head>']


def _switcher(T: _Text, page: str) -> str:
    if len(LANGUAGES) < 2:
        return ""
    up = "../" if T.lang != i18n.SOURCE else ""
    links = []
    for lang in LANGUAGES:
        name = _e(i18n.load(LOCALES, lang)["lang_name"])
        if lang == T.lang:
            links.append(f'<a aria-current="page" lang="{_e(lang)}">{name}</a>')
        else:
            links.append(f'<a href="{up}{_lang_dir(lang)}{page}" hreflang="{_e(lang)}" lang="{_e(lang)}">{name}</a>')
    return f'<nav class="langs" aria-label="{T("languages")}">{" ".join(links)}</nav>'


def _machine_note(T: _Text, page: str) -> str:
    """Every translated page says so, that English is the reference, and where to report a mistake."""
    if T.lang == i18n.SOURCE:
        return ""
    english = '<a href="../' + page + '" hreflang="en">' + T("english_page") + '</a>'
    note = T("machine_note", english=english, discord=_link(DISCORD_URL, T.raw("discord")))
    return f'<p class="machine-note" role="note">{note}</p>'


def _mark(status: str, label: str) -> str:
    cross = '<circle cx="10" cy="10" r="7.5"/><path d="m7.5 7.5 5 5m0-5-5 5"/>'
    shape = {
        "ok": '<circle cx="10" cy="10" r="7.5"/><path d="m6.5 10 2.3 2.3 4.7-4.7"/>',
        "partly": '<path d="M10 2.5 18 17H2Z M10 7.5v4.5m0 2.5v.2"/>',
        "broken": cross, "problem": cross,
        "runs": '<circle cx="10" cy="10" r="7.5" stroke-dasharray="3 2.2"/><path d="m6.5 10 2.3 2.3 4.7-4.7"/>',
        "unsupported": '<circle cx="10" cy="10" r="7.5"/><path d="m4.7 15.3 10.6-10.6"/>',
        "none": '<path d="M5 10h10"/>',
        "unchecked": '<circle cx="10" cy="10" r="7.5"/><path d="M7.8 7.5a2.2 2.2 0 1 1 3.3 1.9c-1.1.6-1.1 1.1-1.1 2m0 2v.1"/>',
        "outdated": '<circle cx="10" cy="10" r="7.5"/><path d="M7.5 7v6m5-6v6"/>',
        "nopatterns": '<circle cx="10" cy="10" r="7.5"/>',
    }
    shape = shape[status]
    return (f'<span class="mark {_e(status)}" title="{_e(label)}" role="img" aria-label="{_e(label)}">'
            '<svg viewBox="0 0 20 20" fill="none" stroke="currentColor" stroke-width="1.6" '
            f'stroke-linecap="round" stroke-linejoin="round" aria-hidden="true" focusable="false">{shape}</svg></span>')


def _link(url: str, text: str) -> str:
    return f'<a href="{_e(url)}">{_e(text)}</a>' if url else _e(text)


def _status_label(T: _Text, group: str, status: str) -> str:
    return T.raw(f"{group}_{status}")


def _build_mark(T: _Text, m: dict, build: str) -> str:
    st = m["builds"][build]
    raw = lambda key, **kw: i18n.fill(T.raw(key), **kw)  # noqa: E731  (escaped once, by _mark)
    if m["group"] == "enrolled":
        counts = st["features"]
        label = raw("mark_features", available=counts["available"], total=counts["total"])
        if st["status"] in ("ok", "partly", "broken"):
            label = T.raw(f"enrolled_{st['status']}") + ". " + label
    else:
        ids = raw("mark_ids", found=st["ids"]["found"], total=st["ids"]["total"])
        pc = st.get("pattern_counts")
        if st["check"] == "same_places":
            label = raw("mark_same_places_one" if st.get("places") == 1 else "mark_same_places",
                        n=st.get("places", 0), build=build)
        elif st["check"] == "pinned":
            label = raw("mark_pinned_one" if st.get("places") == 1 else "mark_pinned", n=st.get("places", 0),
                        build=build)
        elif st["check"] == "searches":
            label = raw("mark_searches_one" if st.get("places") == 1 else "mark_searches",
                        n=st.get("places", 0), build=build)
        elif st["check"] == "reviewed":
            label = raw("mark_reviewed_ok" if st["status"] == "ok" else "mark_reviewed_partly", n=st.get("places", 0),
                        total=st.get("places", 0) + st.get("missing", 0), build=build)
        elif st["check"] == "no_code":
            label = T.raw("mark_no_code")
        elif st["check"] == "scanned":
            name = T.raw(f"scanned_{st['status']}") if st["status"] in ("ok", "partly", "broken") else T.raw("mark_scan_result")
            label = raw("mark_scanned", status=name, found=pc["total"] - pc["not_found"], total=pc["total"], ids=ids)
        else:
            reason = T.raw("reason_no_counts" if st["check"] == "no_counts" else "reason_no_scan")
            label = raw("mark_unchecked", reason=reason, ids=ids)
    if st["status"] == "outdated":
        # The reason compat.outdated recorded: the mod said so itself in a run, or no pattern finds its place.
        if st.get("outdated") == "only":
            label = raw("mark_outdated_only", version=st.get("outdated_for", ""))
        elif st.get("outdated") == "places":
            label = raw("mark_outdated_places", n=st.get("missing", 0))
        elif st.get("outdated") == "fixed":
            label = raw("mark_outdated_fixed", version=st.get("outdated_for", ""))
        else:
            label = T.raw("mark_outdated_said" if st.get("outdated") == "said" else "mark_outdated")
    elif st["status"] == "nopatterns":
        # No byte pattern was read from its files, but the lab may have seen it use the game's code anyway.
        used = (m.get("coverage") or {}).get("total") or 0
        if used:
            label = raw("mark_nopatterns_used_one" if used == 1 else "mark_nopatterns_used", n=used)
        else:
            label = T.raw("mark_nopatterns" if m.get("_lab_any", True) else "mark_nopatterns_unrun")
    elif st["status"] == "none":
        label = T.raw("mark_none")
    return _mark(st["status"], label)


def _rescue_chip(T: _Text, m: dict) -> str:
    """The short label after the Game update check mark for a scanned mod a game update broke: whether CDAL has
    the addresses it lost (update_summary). Its tooltip has the counts only."""
    u = m.get("update") or {}
    v = u.get("verdict")
    if v not in RESCUE:
        return ""
    raw = lambda key, **kw: i18n.fill(T.raw(key), **kw)  # noqa: E731  (escaped once, below)
    if v == "other":
        tip = raw("rescue_tip_other" if u.get("patterns") else "rescue_tip_other_nopatterns", before=u["before"])
    else:
        parts = []
        if u["lost"]:
            parts.append(raw("rescue_tip_lost_one" if u["lost"] == 1 else "rescue_tip_lost", n=u["lost"]))
            if v == "fixable":
                parts.append(T.raw("rescue_tip_fixable"))
            else:
                # One sentence per kind of place, and none for a kind with no places (a "0 have ..." reads as noise).
                parts += [raw(key, n=u[field]) for key, field in (("rescue_tip_have", "fixable"),
                                                                  ("rescue_tip_no_address", "no_address"),
                                                                  ("rescue_tip_no_id", "no_id")) if u[field]]
        if u.get("misplaced"):
            parts.append(T.raw("rescue_tip_misplaced_one") if u["misplaced"] == 1
                         else raw("rescue_tip_misplaced", n=u["misplaced"]))
        parts.append(T.raw("rescue_tip_static"))
        tip = " ".join(parts)
    return f' <span class="rescue {_e(v.replace("_", "-"))}" title="{_e(tip)}">{T("rescue_" + v)}</span>'


def _could(T: _Text, m: dict) -> str:
    """The sentence every coverage and use tooltip of a mod not built on CDAL ends with."""
    return "" if m["group"] == "enrolled" else " " + T.raw("tip_could")


def _coverage_cell(T: _Text, m: dict, build: str) -> str:
    """CDAL ID coverage: "9 of 11" with a small bar, a green "All IDs" at full coverage, or "No game addresses"."""
    c = m.get("coverage") or {"level": "nothing", "have": 0, "total": 0, "missing": 0}
    raw = lambda key, **kw: i18n.fill(T.raw(key), **kw)  # noqa: E731
    if c.get("features"):
        tip = raw("mark_partly_features", available=c["have"], total=c["total"], build=build)
    elif c["level"] == "nothing":
        tip = T.raw("cov_tip_nothing")
    elif c["level"] == "unrun":
        tip = T.raw("cov_tip_nothing_unrun")
    elif c["level"] == "unfound":
        tip = T.raw("cov_tip_unfound")
    elif c["level"] in ("unseen", "data", "nocode"):
        tip = " ".join((raw("cov_tip_" + c["level"], date=c.get("checked") or T.raw("not_recorded")),
                        T.raw("how_" + c["how"])))
    elif "waiting" in c:
        tip = raw("cov_tip_ready", ready=c["have"], total=c["total"], build=build)
        if c["waiting"]:
            tip += " " + raw("cov_tip_waiting_one" if c["waiting"] == 1 else "cov_tip_waiting", n=c["waiting"])
        if c.get("changed"):
            tip += " " + raw("cov_tip_changed_one" if c["changed"] == 1 else "cov_tip_changed", n=c["changed"])
    else:
        tip = raw("cov_tip_addresses", with_id=c["have"], total=c["total"])
        if c["missing"]:
            tip += " " + raw("mark_partly_id" if c["missing"] == 1 else "mark_partly_ids", n=c["missing"], build=build)
    tip += _could(T, m)
    if c["level"] in ("nothing", "unfound", "unrun", "unseen", "data", "nocode"):
        body = f'<span class="cov-text">{T("cov_" + c["level"])}</span>'
    elif c["level"] == "full":
        body = f'<span class="cov-all">{T("cov_all")}</span>'
    else:
        pct = round(100 * c["have"] / c["total"]) if c["total"] else 0
        body = (f'<span class="cov-bar" aria-hidden="true"><span style="width:{pct}%"></span></span>'
                f'<span class="cov-text">{T("cov_count", n=T.num(c["have"]), total=T.num(c["total"]))}</span>')
    # The count stays "addresses with an ID"; IDs without an address on the build are said under it, not only in the
    # tooltip, so a full bar never stands alone next to a warning, and phones (no hover) see it too.
    if c.get("changed"):
        body += ('<span class="cov-missing">'
                 + T("cov_changed_one" if c["changed"] == 1 else "cov_changed", n=T.num(c["changed"])) + '</span>')
    if c.get("waiting"):
        body += ('<span class="cov-missing">'
                 + T("cov_waiting_one" if c["waiting"] == 1 else "cov_waiting", n=T.num(c["waiting"])) + '</span>')
    elif c["missing"] and not c.get("features") and "waiting" not in c:
        body += ('<span class="cov-missing">'
                 + T("cov_missing_id" if c["missing"] == 1 else "cov_missing_ids", n=T.num(c["missing"])) + '</span>')
    return f'<span class="cov {c["level"]}" title="{_e(tip)}">{body}</span>'


def _use_cell(T: _Text, m: dict) -> str:
    use = (m.get("coverage") or {}).get("use", "hooks")
    tip = T.raw("use_tip_" + use) + _could(T, m)
    return f'<span class="use {use.replace("_", "-")}" title="{_e(tip)}">{T("use_" + use)}</span>'


def _opt_in(m: dict) -> bool:
    """Rows shown only with Show mods that don't use the game's code: a review of the mod's code says it uses neither
    the game's code nor its data (coverage "nocode"), so CDAL has nothing to give it but the hook manager and the
    notes. Every other mod shows by default, CDAL IDs or not: CDAL can help a mod without IDs too (a site pack, IDs to
    request), and one nobody has judged yet stays in sight until a review or a found address says what it uses."""
    return (m.get("coverage") or {}).get("level") == "nocode"


def _date_age(T: _Text, value) -> str:
    date = compat.public_date(value)
    return (f'<time datetime="{_e(date)}" title="{_e(date)} (UTC)" data-relative>'
            f'<span class="age" hidden></span><span class="exact-date">{_e(date[:10])}</span></time>'
            if date else T("not_recorded"))


LOST_WORDS = ("held", "quarantined", "changed_meaning", "removed", "not_found")


def _count_rows(T: _Text, rows) -> str:
    """Rows of (mark html, label html, count): the label on the left, the count lined up on the right."""
    return '<dl class="about-counts">' + "".join(
        f'<div><dt>{mark}<span>{label}</span></dt><dd>{T.num(n)}</dd></div>' for mark, label, n in rows) + '</dl>'


def _about(T: _Text, data: dict) -> str:
    """The closed box above the table: the newest game update's heading, then three cards (CDAL IDs, Game update
    check, Supported by CDAL) of label-and-count rows, then what the numbers mean. Each number appears once."""
    p, s = data.get("patch"), data["summary"]
    out = [f'<details class="about"><summary>{T("about_summary")}</summary><div class="about-body">']

    def name(build, game):
        return T("game_exe", game=_e(game), build=_e(build)) if game else T("exe_only", build=_e(build))

    def count(rows):
        return _count_rows(T, rows)

    if p:
        title = (T("patch_title_date", game=name(p["build"], p["game_version"]), date=_date_age(T, p["date"]))
                 if p["date"] else T("patch_title", game=name(p["build"], p["game_version"])))
        out.append(f'<h2 class="about-head">{title}</h2>')
    if data["latest_game"]["cdal_update_pending"]:
        out.append(f'<p class="about-pending"><strong>{T("patch_pending", version=_e(data["latest_game"]["version"]))}'
                   f'</strong> {T("patch_pending_more")}</p>')
    out.append('<div class="about-grid">')
    if p:
        ids = p["ids"]
        card = [f'<section class="about-card"><h3>{T("about_ids")}</h3>',
                f'<p class="about-big">{T.num(ids["found"])} <span>{T("about_of", total=T.num(ids["total"]))}</span></p>',
                f'<p class="muted">{T("about_ids_on", build=_e(p["build"]))}</p>']
        if p["previous"]:
            previous = name(p["previous"], p["previous_game_version"])
            card.append(f'<h4>{T("about_lost", previous=previous)}</h4>')
            if ids["lost"]:
                card.append(count((("", T("about_lost_" + k), p["lost_why"].get(k, 0))
                                         for k in LOST_WORDS if p["lost_why"].get(k, 0))))
            else:
                card.append(f'<p class="muted">{T("about_lost_none")}</p>')
        out.append("".join(card) + '</section>')
    check = [f'<section class="about-card"><h3>{T("f_latest")}</h3>', f'<h4>{T("enrolled")}</h4>',
             count((_mark(st, _status_label(T, "enrolled", st)), _e(_status_label(T, "enrolled", st)),
                          s["enrolled"][st]) for st in ("ok", "partly", "broken")),
             f'<h4>{T("scanned")}</h4>',
             count((_mark(st, T.raw(label)), T(label), s["scanned"][st]) for st, label in (
                 ("ok", "scanned_ok"), ("partly", "scanned_partly"), ("broken", "scanned_broken"),
                 ("unchecked", "unchecked"), ("nopatterns", "opt_nopatterns"), ("none", "legend_none_label"),
                 ("outdated", "not_updated")))]
    out.append("".join(check) + '</section>')
    rows = data["mods"]
    level = {v: sum((m.get("coverage") or {}).get("level") == v for m in rows) for v in COVERAGE}
    use = {v: sum((m.get("coverage") or {}).get("use") == v for m in rows) for v in USES}
    card = [f'<section class="about-card"><h3>{T("f_coverage")}</h3>',
            count((f'<span class="cov-dot {v}" aria-hidden="true"></span>', T("cov_opt_" + v), level[v])
                  for v in COVERAGE),
            f'<h4>{T("f_use")}</h4>', count(("", T("use_" + v), use[v]) for v in USES)]
    rescue = (p or {}).get("rescue") or {}
    if any(rescue.get(v) for v in RESCUE):
        card += [f'<h4>{T("about_rescue")}</h4>',
                 count((f'<span class="rescue {v.replace("_", "-")}" aria-hidden="true"></span>',
                              T("rescue_" + v), rescue.get(v, 0)) for v in RESCUE)]
    out.append("".join(card) + '</section></div>')
    out.append(f'<div class="about-notes"><h3>{T("about_notes")}</h3><ul>'
               f'<li><strong>{T("scan_note_title")}</strong> {T("scan_note_body")}</li>'
               f'<li>{T("patch_footnote", command="<code>Update CDAL.cmd</code>")}</li></ul></div>')
    return "".join(out) + '</div></details>'


# data-sort keys of the table's columns, in order; the Track column has no sort.
SORT_KEYS = ("name", "enrolled", "coverage", "use", "latest", "updated", "author", "")
# Each column's header tooltip, which the legend's first section repeats.
HEADER_TIPS = ("th_mod", "th_enrolled", "th_coverage", "th_use", "th_check", "th_updated", "th_author", "th_track")
_STATUS_FILTER = ("all", "ok", "warnings", "partly", "broken", "unchecked", "nopatterns", "none", "outdated",
                  "rescue-fixable", "rescue-needs-ids", "rescue-other")
_ENROLLED_FILTER = ("all", "yes", "no")
_COVERAGE_FILTER = ("all",) + COVERAGE
_USE_FILTER = ("all",) + USES
_DATE_FILTER = ("any", "within-7", "within-30", "within-90", "over-30", "over-90", "none", "range")


def _column_filters(T: _Text, data: dict) -> str:
    """One filter per table column, laid out under the column it filters. Hidden until the script runs."""
    def options(values, prefix):
        return "".join(f'<option value="{v}">{T("opt_any" if v == "all" else prefix + v.replace("-", "_"))}</option>'
                       for v in values)

    def select(fid, label, values, prefix):
        return (f'<div><label for="{fid}">{T(label)}</label>'
                f'<select id="{fid}">{options(values, prefix)}</select></div>')

    text = ' autocomplete="off" autocorrect="off" autocapitalize="none" spellcheck="false"'
    authors = sorted({m["author"] for m in data["mods"] if m["author"]}, key=lambda a: (a.casefold(), a))
    return ''.join((
        '<button type="button" class="filters-toggle" id="filters-toggle" aria-expanded="false" '
        f'aria-controls="column-filters" data-label="{T("column_filters")}" hidden>{T("column_filters")}</button>',
        f'<search class="column-filters" id="column-filters" aria-label="{T("column_filters")}" hidden>',
        f'<div><label for="f-name">{T("f_name")}</label><input id="f-name" type="search"{text}></div>',
        select("f-enrolled", "f_enrolled", _ENROLLED_FILTER, "opt_"),
        select("f-coverage", "f_coverage", _COVERAGE_FILTER, "cov_opt_"),
        select("f-use", "f_use", _USE_FILTER, "use_"),
        select("f-latest", "f_latest", _STATUS_FILTER, "opt_"),
        f'<div><label for="f-updated">{T("f_updated")}</label>',
        f'<select id="f-updated">{options(_DATE_FILTER, "date_")}</select></div>',
        f'<div><label for="f-author">{T("f_author")}</label><input id="f-author" type="search" list="authors"{text}>',
        '<datalist id="authors">', *(f'<option value="{_e(a)}"></option>' for a in authors), '</datalist></div>',
        '<div class="filter-actions"><span id="shown"></span>',
        f'<button type="button" id="clear-filters">{T("clear_filters")}</button></div>',
        f'<div class="date-range" id="date-range" hidden><label for="f-from">{T("updated_from")}</label>',
        f'<input id="f-from" type="date"><label for="f-to">{T("updated_to")}</label><input id="f-to" type="date"></div></search>'))


def _script_texts(T: _Text) -> str:
    """The texts the script shows, as JSON in the page (no fetch): `<` is escaped so it can't end the script."""
    texts = {k[3:]: v for k, v in T.texts.items() if k.startswith("js_")}
    return json.dumps(texts, ensure_ascii=False, sort_keys=True).replace("<", "\\u003c")


def _of_total(T: _Text, ids: dict) -> str:
    """" / 4,760 (55 replaced or removed)", after a build's found count in the Game builds tab."""
    return f' <span class="muted">/ {T.num(ids["total"])}{_gone(T, ids)}</span>'


def _gone(T: _Text, ids: dict) -> str:
    """Show any IDs excluded from a build's coverage total (mods.id_counts)."""
    return "".join(" " + T(key, n=T.num(ids[k])) for k, key in (("gone", "ids_gone"), ("held", "ids_held"))
                   if ids.get(k))


def ids_breakdown(T: _Text, ids: dict, version: str) -> str:
    """Explain exclusions from the build's coverage total, including all holds. The cataloged count
    (every live ID) is total + gone + held. `version` is already HTML."""
    parts = [T(key, n=T.num(ids[k])) for k, key in (("gone", "ids_part_gone"), ("held", "ids_part_held"))
             if ids.get(k)]
    if not parts:
        return ""
    cataloged = ids["total"] + int(ids.get("gone") or 0) + int(ids.get("held") or 0)
    return T("ids_breakdown", parts=" · ".join(parts), version=version, cataloged=T.num(cataloged))


def repairs_note(T: _Text, patch: dict) -> str:
    """The banner while a build's first data is live and its repairs are not done (latest_game.repairs_in_progress):
    how many IDs are ready, and how many are still being checked (without "0 IDs" when none are)."""
    ids, n = patch["ids"], int(patch.get("tier0_under_review") or 0)
    version = _e(patch["build"])
    body = (T("repairs_body", found=T.num(ids["found"]), total=T.num(ids["total"]), under_review=T.num(n)) if n else
            T("repairs_body_open", found=T.num(ids["found"]), total=T.num(ids["total"])))
    return (f'<p class="update-note repairs-note"><strong>{T("repairs_title", version=version)}</strong><br>'
            f'{body}</p>')


def background_note(T: _Text, patch: dict) -> str:
    """The quiet line under the header while IDs outside Tier 0 are still under review on the newest build
    (patch.background_under_review), or nothing. Unlike the banner it never says a mod is affected."""
    n = int(patch.get("background_under_review") or 0)
    return f'<p class="muted background-note">{T("background_note", n=T.num(n))}</p>' if n > 0 else ""


def render(data: dict, lang: str = i18n.SOURCE) -> str:
    T = _Text(lang)
    builds = data["builds"]
    newest = builds[0] if builds else None
    game = data["latest_game"]
    ids = data["patch"]["ids"] if data.get("patch") else None
    if not newest:
        title_detail = T("no_build_data")
    elif ids:
        title_detail = T("status_line_ids", build=f'<strong>{_e(newest["build"])}</strong>', date=_date_age(T, newest["date"]),
                         found=T.num(ids["found"]), total=T.num(ids["total"]))
        breakdown = ids_breakdown(T, ids, _e(data["patch"].get("game_version") or data["patch"]["build"]))
        if breakdown:
            title_detail += f'<br><span class="ids-breakdown">{breakdown}</span>'
    else:
        title_detail = T("status_line", build=f'<strong>{_e(newest["build"])}</strong>', date=_date_age(T, newest["date"]))
    version = f'<strong>{_e(game["version"]) if game["version"] else T("not_recorded")}</strong>'
    out = _head(T, T("page_title"), "")
    out += [f'<body><main><header>{_switcher(T, "")}<div class="heading"><h1>{T("page_title")}</h1>',
            f'<span class="game-version">{T("latest_game_version", version=version)}</span></div>'
            + _tabs(T, "index.html") +
            f'<p class="muted">{title_detail}</p>',
            _machine_note(T, ""),
            # The one line for mod authors: neutral, and the same for every mod.
            f'<p class="muted authors-note">{T("authors_note", discord=_link(DISCORD_URL, T.raw("discord")))}</p>']
    if game["cdal_update_pending"]:
        step = f' {T("patch_day_" + game["patch_day"])}' if game.get("patch_day") in PATCH_DAY_STATES else ""
        out.append(f'<p class="update-note"><strong>{T("update_title")}</strong><br>'
                   f'{T("update_body", version=_e(game["version"]))}{step}</p>')
    elif game.get("repairs_in_progress") and data.get("patch"):
        out.append(repairs_note(T, data["patch"]))
    if not game["cdal_update_pending"] and data.get("patch"):
        out.append(background_note(T, data["patch"]))
    # The latest game update, the totals and what a scan means stay one click away.
    out.append(_about(T, data))
    no_ids = sum(_opt_in(m) for m in data["mods"])
    out.append('<label class="no-id-option"><input type="checkbox" id="include-no-ids"> '
               f'{T("show_no_code", n=no_ids)}</label><div class="filters" id="filters" hidden>'
               f'<label class="search"><span class="sr-only">{T("search")}</span>'
               f'<input id="search" type="search" placeholder="{T("search")}" autocomplete="off"></label>')
    for field, options in (("group", ("all", "enrolled", "scanned", "mine")),
                           ("status", ("all", "problems", "unchecked", "outdated"))):
        out.append(f'<fieldset><legend class="sr-only">{T(field)}</legend>')
        words = {"all": "all", "enrolled": "enrolled", "scanned": "scanned", "mine": "my_mods", "problems": "warnings",
                 "unchecked": "unchecked", "outdated": "not_updated"}
        for value in options:
            # The group buttons say whom they show; the status buttons keep their short names.
            tip = f' title="{T("group_tip_" + value)}"' if field == "group" else ""
            out.append(f'<button type="button" data-filter="{field}" value="{value}"{tip} '
                       f'aria-pressed="{"true" if value == "all" else "false"}">{T(words[value])}</button>')
        out.append('</fieldset>')
    out.append(f'<label class="sort"><input type="checkbox" id="problems"> {T("warnings_first")}</label>'
               '<span id="count" class="sr-only" role="status" aria-live="polite"></span>'
               '<p id="watchlist-note" class="muted watchlist-note" role="status"></p></div></header>')
    out.append(_column_filters(T, data))
    out.append(f'<table><caption class="sr-only">{T("table_caption")}</caption><thead><tr>')
    game_version = (data.get("patch") or {}).get("game_version") or (newest or {}).get("build", "")
    check = T("col_latest", build=_e(game_version)) if newest else T("f_latest")
    labels = [T("col_mod"), T("col_enrolled"), T("col_coverage"), T("col_use"), check, T("col_updated"),
              T("col_author"), T("col_track")]
    # One build column: the newest published build. status.json keeps both builds for scripts and the patch report.
    out.extend(f'<th scope="col"{sort} title="{T(tip)}">{label}</th>'
               for sort, label, tip in zip((f' data-sort="{k}"' if k else "" for k in SORT_KEYS), labels, HEADER_TIPS))
    out.append('</tr></thead><tbody id="mods">')
    for order, m in enumerate(data["mods"]):
        status = m["builds"][newest["build"]]["status"] if newest else "none"
        problem = status in ("broken", "partly")  # build status only; the lab verdict never changes it
        cov = m.get("coverage") or {"level": "nothing", "use": "hooks", "have": 0, "total": 0, "missing": 0}
        # Coverage sorts by share of addresses with an ID: all first, none and no addresses last.
        rank = (2 if cov["level"] == "full" else -1 if cov["level"] in ("nothing", "nocode")
                else -1.25 if cov["level"] in ("unseen", "data") else -1.5 if cov["level"] == "unfound"
                else -2 if cov["level"] == "unrun"
                else cov["have"] / cov["total"] - (0.001 if cov["missing"] else 0))
        nexus_id = compat.nexus_id(urlsplit(m["nexus"]).path.rstrip("/"))
        watch_id = f"nexus:{nexus_id}" if nexus_id is not None else f'{m["group"]}:{m["key"]}'
        out.append(f'<tr data-group="{_e(m["group"])}" data-status="{_e(status)}" data-order="{order}" '
                   f'data-watch-id="{_e(watch_id)}" data-opt-in="{str(_opt_in(m)).lower()}" '
                   f'data-problem="{str(problem).lower()}" data-coverage="{_e(cov["level"])}" data-cov="{rank:.4f}" '
                   f'data-use="{_e(cov["use"])}" '
                   f'data-rescue="{_e(((m.get("update") or {}).get("verdict") or "").replace("_", "-"))}" '
                   f'data-name="{_e(m["name"])}" data-author="{_e(m["author"])}" '
                   f'data-updated="{_e(compat.public_date(m.get("newest_main_file_upload")))}" '
                   f'data-search="{_e((m["name"] + " " + m["author"]).lower())}"><td colspan="8"><div class="mod-row">')
        track = (f'<button type="button" class="track" data-name="{_e(m["name"])}" '
                 f'aria-label="{T("track_name", name=_e(m["name"]))}" data-label="{T("track_name", name=_e(m["name"]))}" '
                 f'data-track="{T("track")}" aria-pressed="false" hidden>'
                 '<svg viewBox="0 0 20 20" fill="none" stroke="currentColor" stroke-width="1.6" '
                 'stroke-linejoin="round" aria-hidden="true" focusable="false">'
                 f'<path d="M5 3h10v14l-5-3-5 3Z"/></svg><span class="track-label">{T("track")}</span></button>')
        cells = [f'<span class="mod-name" title="{_e(m["name"])}">{_link(m["nexus"], m["name"])}</span>']
        # A visible Yes/No next to the mark: the dash alone was easy to miss, and the coverage and use columns of a
        # mod not built on CDAL show what CDAL could give it, not what it uses.
        cells.append(f'<span class="built yes">{_mark("ok", T.raw("mark_enrolled"))}{T("opt_yes")}</span>'
                     if m["group"] == "enrolled" else
                     f'<span class="built no">{_mark("none", T.raw("mark_not_enrolled"))}{T("opt_no")}</span>')
        cells.append(_coverage_cell(T, m, newest["build"] if newest else ""))
        cells.append(_use_cell(T, m))
        cells.append(_build_mark(T, m, newest["build"]) + _rescue_chip(T, m) if newest
                     else _mark("none", T.raw("mark_no_build_data")))
        cells.extend((_date_age(T, m.get("newest_main_file_upload")),
                      f'<span class="mod-author" title="{_e(m["author"])}">{_e(m["author"])}</span>', track))
        out.extend(f'<span><span class="column-label" title="{T(tip)}">{label}</span>{cell}</span>'
                   for label, cell, tip in zip(labels, cells, HEADER_TIPS))
        out.append('</div></td></tr>')
    out.append(f'</tbody></table><p id="empty" data-none="{T("empty")}" hidden>{T("empty")}</p>')
    if not data["mods"]:
        out.append(f'<p>{T("no_mods")}</p>')
    out.append(f'<details class="legend"><summary>{T("legend")}</summary>'
               f'<div class="legend-grid"><section class="legend-block legend-columns"><h3>{T("legend_columns")}</h3>'
               '<dl class="column-key">'
               + "".join(f'<dt>{label}</dt><dd>{T(tip)}</dd>' for label, tip in zip(labels, HEADER_TIPS))
               + '</dl></section>'
               f'<section class="legend-block"><h3>{T("legend_scanned")}</h3>'
               f'<p>{T("legend_scanned_intro")}</p><ul class="legend-items">')
    for status, label, explanation in (
            ("ok", "scanned_ok", "legend_ok"),
            ("partly", "scanned_partly", "legend_partly"),
            ("broken", "scanned_broken", "legend_broken"), ("unchecked", "unchecked", "legend_unchecked"),
            ("nopatterns", "opt_nopatterns", "legend_nopatterns"), ("none", "legend_none_label", "legend_none"),
            ("outdated", "not_updated", "legend_outdated")):
        out.append(f'<li>{_mark(status, T.raw(label))}<div><strong>{T(label)}</strong><p>{T(explanation)}</p></div></li>')
    out.append(f'</ul><h3>{T("legend_rescue")}</h3><p>{T("legend_rescue_intro")}</p><dl class="column-key">'
               + "".join(f'<dt><span class="rescue {v.replace("_", "-")}">{T("rescue_" + v)}</span></dt>'
                         f'<dd>{T("legend_rescue_" + v)}</dd>' for v in RESCUE) + '</dl>')
    out.append(f'</section><section class="legend-block"><h3>{T("legend_pattern")}</h3>'
               f'<p>{T("legend_pattern_1")}</p><p>{T("legend_pattern_2")}</p>'
               f'<p><strong>{T("legend_pattern_3")}</strong></p>'
               f'<h3>{T("legend_enrolled")}</h3><ul class="legend-items">'
               f'<li>{_mark("ok", T.raw("mark_enrolled"))}<div><strong>{T("mark_enrolled")}</strong><p>{T("legend_enrolled_yes")}</p></div></li>'
               f'<li>{_mark("none", T.raw("mark_not_enrolled"))}<div><strong>{T("mark_not_enrolled")}</strong>'
               f'<p>{T("legend_enrolled_no", **{k: T.num(v) for k, v in (data.get("pattern_mods") or {"with": 0, "total": 0}).items()})}</p></div></li></ul>'
               f'<h3>{T("legend_enrolled_mods")}</h3><p>{T("legend_enrolled_mods_intro")}</p>'
               '<ul class="legend-items">')
    for status in ("ok", "partly", "broken"):
        label = _status_label(T, "enrolled", status)
        out.append(f'<li>{_mark(status, label)}<div><strong>{_e(label)}</strong><p>{T("legend_en_" + status)}</p></div></li>')
    out.append(f'</ul></section><section class="legend-block"><h3>{T("col_coverage")}</h3>'
               f'<p>{T("legend_cov_intro")}</p><dl class="column-key">'
               + "".join(f'<dt>{T("cov_opt_" + v)}</dt><dd>{T("legend_cov_" + v)}</dd>' for v in COVERAGE) + '</dl>'
               f'<h3>{T("col_use")}</h3><p>{T("legend_use_intro")}</p><dl class="column-key">'
               + "".join(f'<dt>{T("use_" + v)}</dt><dd>{T("use_tip_" + v)}</dd>' for v in USES) + '</dl>'
               f'<p>{T("tip_could")}</p><p>{T("legend_supported_needs")}</p>')
    out.append(f'</section><section class="legend-block"><h3>{T("legend_dates")}</h3>'
               f'<p>{T("legend_dates_intro")}</p><ul class="age-key">'
               + "".join("<li>" + T("legend_age_" + band, color='<span class="' + cls + '">' + T("legend_" + color) + "</span>",
                                 recent=T.num(AGE_RECENT_DAYS), after=T.num(AGE_RECENT_DAYS + 1),
                                 aging=T.num(AGE_AGING_DAYS))
                         + "</li>" for band, cls, color in (("recent", "ok", "green"), ("aging", "partly", "amber"),
                                                            ("old", "broken", "red")))
               + '</ul>'
               f'<p>{T("legend_dates_hover")}</p>'
               f'</section><section class="legend-block"><h3>{T("legend_using")}</h3>'
               f'<p>{T("legend_using_1")}</p><p>{T("legend_using_2")}</p>'
               f'</section></div></details>')
    out.append(f'<footer><span>{T("footer_questions")}</span>')
    out.append(_link(DISCORD_URL, T.raw("discord")))
    out.append(f'<a href="research-references.html">{T("research_link")}</a>')
    out.append(f'</footer></main><script type="application/json" id="l10n">{_script_texts(T)}</script>'
               f'<script>const AGE_RECENT_DAYS = {AGE_RECENT_DAYS}, AGE_AGING_DAYS = {AGE_AGING_DAYS};{SCRIPT}</script>'
               '</body></html>\n')
    return "\n".join(out)


_GITHUB_LINK = re.compile(r"https://github\.com/[\w.-]+/[\w.-]+")


def _credit_role(patterns: int, hooks: int, scan: int) -> str:
    if hooks and (patterns or scan):
        return "Pattern and hook location checked"
    return "Hook location checked" if hooks else "Pattern checked"


def credit_data(db: SourceDB) -> dict:
    """Who found CDAL's IDs, for the references page: totals, and per mod or project its author, page, a short role
    and how many IDs were checked with it. Reviewed REFERENCES entries keep their wording; mods the records credit
    that the reviewed list lacks are added. No ID numbers, names or addresses."""
    from . import compat
    from .credits import Credits

    cr = Credits(db)
    c = cr.counts()
    _, out_authors = compat.opt_outs(db)
    entries: list[dict] = []
    used: set[str] = set()
    who = list(cr.who.values())
    for author, title, url, role in REFERENCES:
        match = [w for w in who if w.name.strip().lower() == title.strip().lower() or (w.link and w.link == url)]
        n = len({i for w in match for i in w.research + w.hooks + w.review})
        used.update(w.name.lower() for w in match)
        entries.append({"author": author, "title": title, "url": url, "role": role, "ids": n})
    words = lambda t: frozenset(re.findall(r"[a-z]+", t.lower()))  # noqa: E731
    for w in sorted(who, key=lambda w: w.name.casefold()):
        if w.name.lower() in used or (w.author or "").strip().lower() in out_authors:
            continue
        # A name the records hold without an author is often another spelling or version of a listed mod
        # ("Camp Happens Enhanced 0.9.9" beside "... 0.9.10"): list it once.
        if not w.author and any(words(w.name) <= words(e["title"]) or words(e["title"]) <= words(w.name)
                                for e in entries):
            continue
        url = _nexus(w.link) or (w.link if _GITHUB_LINK.fullmatch(w.link or "") else "")
        title = w.name if w.name.lower() != (w.author or "").lower() else "Published mod patterns"
        if (title == "Published mod patterns" or title.lower() == f"{w.author} mods".lower()) and any(
                e["author"].lower() == w.author.lower() for e in entries):
            continue  # the author is already credited by name
        entries.append({"author": w.author or "", "title": title, "url": url,
                        "role": _credit_role(len(w.research), len(w.hooks), len(w.review)),
                        "ids": len(set(w.research + w.hooks + w.review))})
    proven = sum(proven_by_game_code(s) for s in db.symbols)
    # IDs a mod helped find first that CDAL has since found on its own, from the game's code.
    helped_proven = sum(proven_by_game_code(s) and found_by(s) == "mod" for s in db.symbols if not s.retired)
    # The newest build's count, from where the first page's status line takes it, so both show the same number.
    newest, ids = (lambda all_: all_[-1] if all_ else (None, {}))(mods.id_counts(db))
    return {"summary": {"total": len(cr.per_id), "cdal": c["cdal"], "helped": c["mod"], "unrecorded": c[""],
                        "game_code": proven, "helped_game_code": helped_proven,
                        "build": newest.build if newest else "", "with_address": ids.get("found", 0), "exist": ids.get("total", 0),
                        "gone": ids.get("gone", 0), "held": ids.get("held", 0),
                        "game_code_here": sum(proven_by_game_code(s) and s.id in newest.values
                                              for s in db.symbols) if newest else proven},
            "references": entries}


def render_references(credit: dict | None = None, lang: str = i18n.SOURCE) -> str:
    """Render the credits page: one plain list of the mods and projects CDAL's addresses were checked with
    (reviewed REFERENCES plus the credits CDAL's records hold), independent of status rows and exclusions."""
    T = _Text(lang)
    entries = (credit or {}).get("references") or [
        {"author": a, "title": t, "url": u, "role": r, "ids": 0} for a, t, u, r in REFERENCES]
    seen: set[tuple[str, str]] = set()
    items = []
    for e in sorted(entries, key=lambda e: (e["title"].casefold(), e["author"].casefold())):
        key = (e["title"].casefold(), e["author"].casefold())
        if key in seen:
            continue
        seen.add(key)
        by = f' <span class="muted">{T("ref_by", author=_e(e["author"]))}</span>' if e["author"] else ""
        items.append(f'<li>{_link(e["url"], e["title"])}{by}</li>')
    page = "research-references.html"
    out = _head(T, T("ref_page_title"), page, extra_css=(
        '\n.research { max-width:820px; }\n'
        '.research header p { max-width:76ch; }\n'
        '.credit-list { margin:0; padding-left:20px; columns:2; column-gap:32px; overflow-wrap:anywhere; }\n'
        '.credit-list li { break-inside:avoid; margin:0 0 6px; }\n'
        '@media (max-width:699px) { .credit-list { columns:1; } }\n'))
    out += [f'<body><main class="research"><header>{_switcher(T, page)}',
            f'<a href="index.html"><span aria-hidden="true">← </span>{T("ref_back")}</a><h1>{T("ref_title")}</h1>',
            _machine_note(T, page),
            f'<p>{T("ref_intro_1")}</p>',
            f'<p>{T("ref_intro_2")}</p>']
    sm = (credit or {}).get("summary")
    if sm:
        # One question per line, each with its own verb: how many there are, which have an address (the first page's
        # number), which are found again without mods, and who found each first.
        lines = [T("ref_total", total=T.num(sm["total"]))]
        here = sm.get("exist", sm["total"])  # the IDs that exist on the newest build (mods.id_counts)
        if sm.get("build"):
            lines.append(T("ref_address", found=T.num(sm["with_address"]), total=T.num(here), build=_e(sm["build"])))
            if sm.get("gone"):
                lines.append(T("ref_gone", gone=T.num(sm["gone"]), build=_e(sm["build"])))
        if "game_code" in sm:
            lines.append(T("ref_game_code", total=T.num(here), proven=T.num(sm.get("game_code_here", sm["game_code"]))))
        lines.append(T("ref_summary", cdal=T.num(sm["cdal"]), helped=T.num(sm["helped"]),
                       unrecorded=T.num(sm["unrecorded"])))
        out += [f'<p><strong>{T("ref_numbers")}</strong></p>', '<ul class="muted">', *(f'<li>{x}</li>' for x in lines), '</ul>']
    out += [f'<p class="muted">{T("ref_disclaimer")}</p></header>',
            f'<h2>{T("ref_credits")}</h2>', '<ul class="credit-list">', *items, '</ul>',
            f'<footer><a href="index.html">{T("ref_back")}</a>'
            f'<span>{T("ref_corrections")}</span>' + _link(DISCORD_URL, T.raw("discord")) +
            f'<a href="{_e(SUPPORT_URL)}" rel="noopener">{T("support_link")}</a>' +
            '</footer></main></body></html>\n']
    return "\n".join(out)


# ---------------------------------------------------------------- Game builds tab

SITE_CSS = "site.css"
COMMON_JS = "common.js"
DOCS_JS = "docs.js"
GAME_BUILDS_JS = "game-builds.js"
LUA_API_JS = "lua-api.js"
EXAMPLES_JS = "examples.js"
REQUESTS_JS = "requests.js"
# The Builds table shows the newest few; the rest are one click away so the table doesn't grow with every patch.
SHOWN_BUILDS = 5
# Only the newest builds' counts stand against a total: nobody looked the IDs found later up on the older ones, so
# a total there would read as if they were missing.
OF_TOTAL_BUILDS = 2
TABS = (("index.html", "tab_mods"), ("game-builds.html", "tab_builds"), ("lua-api.html", "tab_lua_api"))


def _tabs(T: _Text, page: str) -> str:
    """The Mods and Game builds tabs under the title. Research references stays a footer link."""
    links = [f'<a aria-current="page">{T(key)}</a>' if target == page else f'<a href="{target}">{T(key)}</a>'
             for target, key in TABS]
    support = (f'<a class="support" href="{_e(SUPPORT_URL)}" rel="noopener">'
               f'<span aria-hidden="true">♥ </span>{T("support_link")}</a>')
    return f'<nav class="tabs" aria-label="{T("tabs_label")}">{"".join(links)}{support}</nav>'


BUILDS_PAGE_CSS = """
.gb-wrap { overflow-x:auto; }
table.gb { display:table; width:100%; table-layout:auto; border-collapse:collapse; font-variant-numeric:tabular-nums; }
table.gb thead { display:table-header-group; position:static; width:auto; height:auto; clip-path:none; }
table.gb tbody { display:table-row-group; } table.gb tr { display:table-row; border:0; padding:0; }
table.gb th, table.gb td { display:table-cell; width:auto; padding:6px 10px; text-align:left; vertical-align:top;
  border:0; border-bottom:1px solid var(--line); white-space:normal; }
table.gb th { font-weight:600; color:var(--muted); font-size:12px; }
table.gb .num { text-align:right; }
table.gb td.nm code { word-break:break-all; }
table.gb code { font:12.5px/1.4 ui-monospace,"Cascadia Mono",Consolas,monospace; }
.gb-controls { display:flex; flex-wrap:wrap; gap:10px 14px; align-items:end; margin:10px 0 12px; }
.gb-controls label { display:flex; flex-direction:column; gap:4px; font-size:12px; color:var(--muted); }
.gb-controls .gb-search { flex:1 1 260px; max-width:420px; }
.gb-controls .gb-check { flex-direction:row; align-items:center; gap:6px; padding-bottom:8px; }
.gb-count { font-size:12px; color:var(--muted); margin:0 0 6px; }
.gb-none { color:var(--muted); } .gb-verified { color:var(--ok); }
#gb-more { margin-top:10px; }
table.gb tr[hidden] { display:none; }
#gb-all-builds { margin:8px 0 0; }
.gb-export { display:flex; gap:6px; padding-bottom:1px; }
@media (max-width:720px) { table.gb .wide { display:none; } table.gb th, table.gb td { padding:6px; } }
"""

BUILDS_SCRIPT = """
(() => {
  const D = window.CDAL_GAME_BUILDS, L = JSON.parse(document.getElementById('gb-l10n').textContent);
  const $ = id => document.getElementById(id);
  if (!D || !D.builds.length) return;
  const fill = (t, v) => t.replace(/\\{(\\w+)\\}/g, (_, k) => v[k]);
  const esc = s => String(s).replace(/[&<>"]/g, c => ({'&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;'})[c]);
  const fmt = n => n.toLocaleString(document.documentElement.lang);
  const sel = $('gb-build');
  D.builds.forEach((b, i) => sel.add(new Option((b.game_version ? b.game_version + ' · ' : '') + b.build, i)));
  [...new Set(D.ids.map(x => x[2]))].sort().forEach(k => $('gb-kind').add(new Option(k, k)));
  let limit = 200, matched = [], current = null;
  // Builds: the newest few, the rest behind one button.
  const older = [...document.querySelectorAll('tr.gb-older')], more = $('gb-all-builds');
  if (more) more.addEventListener('click', () => {
    const show = older[0].hidden;
    older.forEach(r => { r.hidden = !show; });
    more.textContent = show ? L.fewer_builds : fill(L.all_builds, {n: fmt(D.builds.length)});
    more.setAttribute('aria-expanded', String(show));
  });
  // Export: every ID the filters match on the chosen build, not only the rows shown.
  function save(text, type, ext) {
    const a = document.createElement('a');
    a.href = URL.createObjectURL(new Blob([text], {type}));
    a.download = 'cdal-ids-' + current.build + ext;
    document.body.append(a); a.click(); a.remove();
    setTimeout(() => URL.revokeObjectURL(a.href), 1000);
  }
  const row = ([id, name, k, v, st]) => ({id, name, kind: k, address: v ? '0x' + v : null, status: st});
  const csvCell = x => x == null ? '' : /[",\\n]/.test(String(x)) ? '"' + String(x).replace(/"/g, '""') + '"' : String(x);
  $('gb-csv').addEventListener('click', () => save(
    ['id,name,kind,address,status,build,game_version'].concat(matched.map(m => { const r = row(m);
      return [r.id, r.name, r.kind, r.address, r.status, current.build, current.game_version].map(csvCell).join(','); }))
      .join('\\r\\n') + '\\r\\n', 'text/csv', '.csv'));
  $('gb-json').addEventListener('click', () => save(JSON.stringify({
    build: current.build, game_version: current.game_version, pe_timestamp: current.pe_timestamp,
    size_of_image: current.size_of_image, exe_sha256: current.exe_sha256, ids: matched.map(row)}, null, 1) + '\\n',
    'application/json', '.json'));
  function render() {
    const b = D.builds[sel.value], kind = $('gb-kind').value, only = $('gb-missing').checked;
    const q = $('gb-q').value.trim().toLowerCase(), hex = q.replace(/^0x/, '');
    const isHex = /^[0-9a-f]{4,}$/.test(hex);
    const rows = [];
    let n = 0;
    current = b; matched = [];
    D.ids.forEach(([id, name, k], i) => {
      const [v, st] = b.values[i];
      if ((kind && k !== kind) || (only && (v || st === 'adapted'))) return;
      if (q && !(String(id) === q || name.toLowerCase().includes(q) || (v && isHex && v.toLowerCase() === hex))) return;
      n++;
      matched.push([id, name, k, v, st]);
      if (rows.length >= limit) return;
      const status = v ? (st === 'verified' ? '<span class="gb-verified">' + esc(L.verified) + '</span>' : esc(L.found))
                       : (st === 'adapted' ? '<span class="gb-verified">adapted</span>'
                          : '<span class="gb-none">' + esc(L['why_' + st.replace(/-/g, '_')] || L.why_not_found) + '</span>');
      rows.push('<tr><td class="num">' + id + '</td><td class="nm"><code>' + esc(name) + '</code></td><td class="wide">' +
                esc(k) + '</td><td>' + (v ? '<code>0x' + v + '</code>' : '<span class="gb-none">' + esc(L.none) + '</span>') +
                '</td><td class="wide">' + status + '</td></tr>');
    });
    $('gb-rows').innerHTML = rows.join('');
    $('gb-count').textContent = n > rows.length ? fill(L.showing, {n: fmt(n), shown: fmt(rows.length)}) : fill(L.count, {n: fmt(n)});
    $('gb-more').hidden = n <= rows.length;
    $('gb-csv').disabled = $('gb-json').disabled = !n;
  }
  ['gb-q', 'gb-build', 'gb-kind', 'gb-missing'].forEach(id => $(id).addEventListener('input', () => { limit = 200; render(); }));
  $('gb-more').addEventListener('click', () => { limit += 500; render(); });
  $('gb-ids').hidden = false;
  render();
})();
"""


def render_builds(data: dict, lang: str = i18n.SOURCE) -> str:
    """The Game builds tab: one row per exe build CDAL knows (game_builds_data), and a search over every ID's
    address on a chosen build. The ID data is the shared game-builds.js."""
    T = _Text(lang)
    page = "game-builds.html"
    up = "../" if lang != i18n.SOURCE else ""
    rows = []
    builds = (data.get("game_builds") or {}).get("builds", [])
    for i, b in enumerate(builds):
        version = _e(b["game_version"]) if b["game_version"] else '<span class="muted">–</span>'
        if b["game_version_from"] == "patch notes date":
            version = f'<span title="{T("gb_version_by_date")}">{version}*</span>'
        sha = (f'<code title="{_e(b["exe_sha256"])}">{_e(b["exe_sha256"][:12])}…</code>' if b["exe_sha256"]
               else f'<span class="muted">{T("not_recorded")}</span>')
        older = ' class="gb-older" hidden' if i >= SHOWN_BUILDS else ""
        rows.append(f'<tr{older}><td>{version}</td><td><code>{_e(b["build"])}</code></td>'
                    f'<td class="num wide">{_e(b["steam_build_id"]) or "–"}</td>'
                    f'<td class="wide">{_e(b["added"]) or "–"}</td>'
                    f'<td class="wide"><code>{_e(b["pe_timestamp"])}</code> <code>{_e(b["size_of_image"])}</code></td>'
                    f'<td class="wide">{sha}</td>'
                    f'<td class="num">{T.num(b["ids"]["found"])}{_of_total(T, b["ids"]) if i < OF_TOTAL_BUILDS else ""}'
                    '</td></tr>')
    texts = {k[6:]: v for k, v in T.texts.items() if k.startswith("gb_js_")}
    texts["fewer_builds"] = i18n.fill(texts["fewer_builds"], n=T.num(SHOWN_BUILDS))
    l10n = json.dumps(texts, ensure_ascii=False, sort_keys=True).replace("<", "\\u003c")
    out = _head(T, T("gb_page_title"), page, extra_css=BUILDS_PAGE_CSS)
    out += [f'<body><main><header>{_switcher(T, page)}<div class="heading"><h1>{T("page_title")}</h1></div>',
            _tabs(T, page), _machine_note(T, page), f'<p class="muted">{T("gb_intro")}</p></header>',
            f'<h2>{T("gb_builds")}</h2>',
            '<div class="gb-wrap"><table class="gb"><thead><tr>'
            f'<th>{T("gb_col_version")}</th><th>{T("gb_col_exe")}</th><th class="num wide">{T("gb_col_steam")}</th>'
            f'<th class="wide">{T("gb_col_added")}</th><th class="wide">{T("gb_col_fingerprint")}</th>'
            f'<th class="wide">{T("gb_col_sha")}</th><th class="num">{T("gb_col_ids")}</th></tr></thead>'
            f'<tbody>{"".join(rows)}</tbody></table></div>'
            + (f'<button type="button" id="gb-all-builds" aria-expanded="false">'
               f'{T("gb_js_all_builds", n=T.num(len(builds)))}</button>' if len(builds) > SHOWN_BUILDS else ""),
            (f'<p class="muted">{T("gb_older_note")}</p>' if len(builds) > OF_TOTAL_BUILDS else ""),
            # Only while a build's game version comes from the patch notes' date, as the * beside it says.
            (f'<p class="muted">{T("gb_version_note")}</p>'
             if any(b["game_version_from"] == "patch notes date" for b in builds) else ""),
            f'<h2>{T("gb_ids")}</h2>',
            f'<noscript><p class="muted">{T("gb_noscript")}</p></noscript>',
            '<div id="gb-ids" hidden><div class="gb-controls">'
            f'<label class="gb-search">{T("gb_search")}<input type="search" id="gb-q" autocomplete="off" '
            f'placeholder="{T("gb_search_hint", **ex) if (ex := _search_example(data.get("game_builds") or {})) else T("gb_search_hint_plain")}"></label>'
            f'<label>{T("gb_build")}<select id="gb-build"></select></label>'
            f'<label>{T("gb_kind")}<select id="gb-kind"><option value="">{T("gb_all")}</option></select></label>'
            f'<label class="gb-check"><input type="checkbox" id="gb-missing"> {T("gb_missing_only")}</label>'
            f'<span class="gb-export" title="{T("gb_export_hint")}"><button type="button" id="gb-csv">{T("gb_export_csv")}</button>'
            f'<button type="button" id="gb-json">{T("gb_export_json")}</button></span></div>'
            '<p class="gb-count" id="gb-count" aria-live="polite"></p>'
            '<div class="gb-wrap"><table class="gb"><thead><tr>'
            f'<th class="num">{T("gb_col_id")}</th><th>{T("gb_col_name")}</th><th class="wide">{T("gb_col_kind")}</th>'
            f'<th>{T("gb_col_address")}</th><th class="wide">{T("gb_col_status")}</th></tr></thead>'
            f'<tbody id="gb-rows"></tbody></table></div><button type="button" id="gb-more" hidden>{T("gb_more")}</button></div>',
            f'<footer><span>{T("footer_questions")}</span>' + _link(DISCORD_URL, T.raw("discord"))
            + f'<a href="research-references.html">{T("research_link")}</a></footer></main>',
            f'<script type="application/json" id="gb-l10n">{l10n}</script>',
            f'<script src="{up}{GAME_BUILDS_JS}"></script><script>{BUILDS_SCRIPT}</script></body></html>\n']
    return "\n".join(out)


def lua_api_data() -> dict:
    """Public BSX Lua API documentation parsed from bsx/lua/types/bsx.lua, with empty fallback when absent."""
    root = Path(__file__).resolve().parents[2]
    types_path = root / "bsx" / "lua" / "types" / "bsx.lua"
    adapter_path = root / "bsx" / "lua" / "cdal_adapter.cpp"
    manifest_path = root / "bsx" / "lua" / "manifest.cpp"
    if not types_path.exists():
        return {"counts": {"functions": 0, "events": 0, "classes": 0, "properties": 0},
                "categories": [], "functions": [], "events": [], "classes": [], "aliases": {}}
    doc = bsx_api_export.parse_bsx_lua(
        types_path,
        adapter_path if adapter_path.exists() else None,
        manifest_path if manifest_path.exists() else None,
    )
    return {
        "counts": doc.get("counts") or {},
        "categories": doc.get("categories") or [],
        "functions": doc.get("functions") or [],
        "events": doc.get("events") or [],
        "classes": doc.get("classes") or [],
        "aliases": doc.get("aliases") or {},
    }


def lua_api_js(doc: dict) -> str:
    """lua-api.js: shared BSX Lua API catalog for lua-api.html (works opened from disk)."""
    clean = site_hub.strip_em_dash(doc)
    body = json.dumps(clean, ensure_ascii=False, separators=(",", ":"), sort_keys=True).replace("<", "\\u003c")
    return f"window.CDAL_LUA_API={body};\n"


LUA_API_CSS = """
.la-controls { display:flex; flex-wrap:wrap; gap:10px 14px; align-items:end; margin:10px 0 12px; }
.la-controls label { display:flex; flex-direction:column; gap:4px; font-size:12px; color:var(--muted); }
.la-controls .la-search { flex:1 1 260px; max-width:440px; }
.la-count { font-size:12px; color:var(--muted); margin:0 0 10px; }
.la-grid { display:grid; grid-template-columns:repeat(auto-fill, minmax(320px, 1fr)); gap:10px; }
.la-card { border:1px solid var(--line); border-radius:6px; padding:10px 12px; background:var(--surface, transparent); }
.la-head { display:flex; align-items:baseline; justify-content:space-between; gap:8px; margin-bottom:4px; }
.la-name { font:600 13px/1.35 ui-monospace,"Cascadia Mono",Consolas,monospace; word-break:break-word; }
.la-badge { font-size:11px; color:var(--muted); border:1px solid var(--line); border-radius:4px; padding:1px 6px; white-space:nowrap; }
.la-sig { display:block; font:12px/1.4 ui-monospace,"Cascadia Mono",Consolas,monospace; color:var(--muted); margin:0 0 6px; word-break:break-word; }
.la-doc { margin:0 0 6px; font-size:13px; line-height:1.45; }
.la-meta { margin:0; font-size:12px; color:var(--muted); line-height:1.4; }
.la-meta code { font:11.5px/1.35 ui-monospace,"Cascadia Mono",Consolas,monospace; }
"""

LUA_API_SCRIPT = """
(() => {
  const D = window.CDAL_LUA_API, L = JSON.parse(document.getElementById('la-l10n').textContent);
  const $ = id => document.getElementById(id);
  if (!D) return;
  const fill = (t, v) => t.replace(/\\{(\\w+)\\}/g, (_, k) => v[k]);
  const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({'&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;'})[c]);
  const fmt = n => n.toLocaleString(document.documentElement.lang);
  const catSel = $('la-cat');
  (D.categories || []).forEach(c => catSel.add(new Option(c, c)));
  function render() {
    const q = $('la-q').value.trim().toLowerCase();
    const sec = $('la-section').value;
    const cat = catSel.value;
    const cards = [];
    if (sec === 'all' || sec === 'functions') {
      (D.functions || []).forEach(f => {
        if (cat && f.category !== cat) return;
        const pText = (f.params || []).map(p => (p.name || '') + ' ' + (p.type || '')).join(' ');
        const hay = ((f.name || '') + ' ' + (f.signature || '') + ' ' + (f.doc || '') + ' ' + pText).toLowerCase();
        if (q && !hay.includes(q)) return;
        const params = (f.params || []).map(p => '<code>' + esc(p.name) + ': ' + esc(p.type) + '<' + '/code>').join(', ');
        cards.push(
          '<article class="la-card">' +
          '<div class="la-head"><span class="la-name">' + esc(f.name) + '<' + '/span>' +
          '<span class="la-badge">' + esc(f.category || L.functions) + '<' + '/span><' + '/div>' +
          (f.signature ? '<code class="la-sig">' + esc(f.signature) + '<' + '/code>' : '') +
          (f.doc ? '<p class="la-doc">' + esc(f.doc) + '<' + '/p>' : '') +
          (params ? '<p class="la-meta">' + esc(L.params) + ': ' + params + '<' + '/p>' : '') +
          (f.returns ? '<p class="la-meta">' + esc(L.returns) + ': <code>' + esc(f.returns) + '<' + '/code><' + '/p>' : '') +
          '<' + '/article>'
        );
      });
    }
    if (!cat && (sec === 'all' || sec === 'events')) {
      (D.events || []).forEach(ev => {
        const hay = ((ev.name || '') + ' ' + (ev.payload || '') + ' ' + (ev.doc || '')).toLowerCase();
        if (q && !hay.includes(q)) return;
        cards.push(
          '<article class="la-card">' +
          '<div class="la-head"><span class="la-name">' + esc(ev.name) + '<' + '/span>' +
          '<span class="la-badge">' + esc(L.events) + '<' + '/span><' + '/div>' +
          (ev.payload ? '<p class="la-meta">' + esc(L.payload) + ': <code>' + esc(ev.payload) + '<' + '/code><' + '/p>' : '') +
          (ev.doc ? '<p class="la-doc">' + esc(ev.doc) + '<' + '/p>' : '') +
          '<' + '/article>'
        );
      });
    }
    if (!cat && (sec === 'all' || sec === 'classes')) {
      (D.classes || []).forEach(cl => {
        const fText = (cl.fields || []).map(x => (x.name || '') + ' ' + (x.type || '') + ' ' + (x.doc || '')).join(' ');
        const hay = ((cl.name || '') + ' ' + (cl.doc || '') + ' ' + fText).toLowerCase();
        if (q && !hay.includes(q)) return;
        const fields = (cl.fields || []).slice(0, 8).map(x => '<code>' + esc(x.name) + ': ' + esc(x.type) + '<' + '/code>').join(', ');
        cards.push(
          '<article class="la-card">' +
          '<div class="la-head"><span class="la-name">' + esc(cl.name) + '<' + '/span>' +
          '<span class="la-badge">' + esc(L.classes) + '<' + '/span><' + '/div>' +
          (cl.doc ? '<p class="la-doc">' + esc(cl.doc) + '<' + '/p>' : '') +
          (fields ? '<p class="la-meta">' + esc(L.fields) + ': ' + fields + '<' + '/p>' : '') +
          '<' + '/article>'
        );
      });
    }
    $('la-list').innerHTML = cards.length ? cards.join('') : '<p class="muted">' + esc(L.empty) + '<' + '/p>';
    $('la-count').textContent = fill(L.count, {n: fmt(cards.length)});
  }
  ['la-q', 'la-section', 'la-cat'].forEach(id => $(id).addEventListener('input', render));
  $('la-app').hidden = false;
  render();
})();
"""


def render_lua_api(doc: dict, lang: str = i18n.SOURCE) -> str:
    """The BSX Lua API tab: searchable catalog of functions, events and classes from bsx/lua/types/bsx.lua."""
    T = _Text(lang)
    page = "lua-api.html"
    up = "../" if lang != i18n.SOURCE else ""
    texts = {
        "functions": T.raw("la_functions"),
        "events": T.raw("la_events"),
        "classes": T.raw("la_classes"),
        "params": T.raw("la_js_params"),
        "returns": T.raw("la_js_returns"),
        "payload": T.raw("la_js_payload"),
        "fields": T.raw("la_js_fields"),
        "count": T.raw("la_js_count"),
        "empty": T.raw("la_js_empty"),
    }
    l10n = json.dumps(texts, ensure_ascii=False, sort_keys=True).replace("<", "\\u003c")
    counts = doc.get("counts") or {}
    intro = T("la_intro", fns=T.num(int(counts.get("functions", 0))),
              events=T.num(int(counts.get("events", 0))),
              classes=T.num(int(counts.get("classes", 0))))
    out = _head(T, T("la_page_title"), page, extra_css=LUA_API_CSS)
    out += [
        f'<body><main><header>{_switcher(T, page)}<div class="heading"><h1>{T("page_title")}</h1></div>',
        _tabs(T, page), _machine_note(T, page), f'<p class="muted">{intro}</p></header>',
        f'<noscript><p class="muted">{T("la_noscript")}</p></noscript>',
        '<div id="la-app" hidden><div class="la-controls">',
        f'<label class="la-search">{T("la_search")}<input type="search" id="la-q" autocomplete="off" placeholder="{T("la_search_hint")}"></label>',
        f'<label>{T("la_section")}<select id="la-section"><option value="all">{T("la_all_sections")}</option>'
        f'<option value="functions">{T("la_functions")}</option><option value="events">{T("la_events")}</option>'
        f'<option value="classes">{T("la_classes")}</option></select></label>',
        f'<label>{T("la_category")}<select id="la-cat"><option value="">{T("la_all")}</option></select></label>',
        '</div><p class="la-count" id="la-count" aria-live="polite"></p><div class="la-grid" id="la-list"></div></div>',
        f'<footer><span>{T("footer_questions")}</span>' + _link(DISCORD_URL, T.raw("discord"))
        + f'<a href="research-references.html">{T("research_link")}</a></footer></main>',
        f'<script type="application/json" id="la-l10n">{l10n}</script>',
        f'<script src="{up}{LUA_API_JS}"></script><script>{LUA_API_SCRIPT}</script></body></html>\n',
    ]
    return "\n".join(out)


def write(db: SourceDB, folder: str | Path, *, latest_game_version: str | None = None,
          patch_day: dict | None = None, repairs_open: bool = False) -> dict:
    return write_data(build_data(db, latest_game_version=latest_game_version, dates=data_dates(db),
                                 patch_day=patch_day, repairs_open=repairs_open), folder)


def write_data(data: dict, folder: str | Path) -> dict:
    """Write the unified CDAL & BSX Hub (`output_files()`). Refuse unrelated contents rather than erase a caller's folder."""
    folder = Path(folder)
    expected = output_files()
    legacy_pages = ("index.html", "research-references.html", "game-builds.html", "lua-api.html")
    legacy_files = {
        f"{_lang_dir(lang)}{p}" for lang in LANGUAGES if lang != i18n.SOURCE for p in legacy_pages
    } | {"research-references.html"}
    allowed_files = expected | legacy_files
    legacy_dirs = {name.split("/")[0] for name in legacy_files if "/" in name}
    if folder.is_symlink() or (folder.exists() and any(
            p.is_symlink()
            or (p.is_dir() and p.relative_to(folder).as_posix() not in legacy_dirs)
            or (p.is_file() and p.relative_to(folder).as_posix() not in allowed_files)
            for p in folder.rglob("*"))):
        raise ValueError("site output must be empty or contain only the generated site files")

    root = Path(__file__).resolve().parents[2]
    lua_api = site_hub.strip_em_dash(lua_api_data())
    examples = site_cookbook.collect_examples(root)
    docs = site_docs.collect_docs(root)
    gb_js = game_builds_js(data)
    la_js = lua_api_js(lua_api)
    hub_files, _ = site_hub.build_site_files(
        data,
        lua_api,
        examples,
        root=root,
        docs=docs,
        discord_url=DISCORD_URL,
        support_url=SUPPORT_URL,
        asset_versions={
            GAME_BUILDS_JS: site_hub._asset_v(gb_js),
            LUA_API_JS: site_hub._asset_v(la_js),
        },
    )
    files = {
        **hub_files,
        GAME_BUILDS_JS: gb_js,
        LUA_API_JS: la_js,
        "status.json": data_json(data),
        "delivery.json": json.dumps(data.get("delivery", []), sort_keys=True) + "\n",
        ".nojekyll": "",
    }
    for stale in sorted(legacy_files - expected):
        p = folder / stale
        if p.is_file():
            p.unlink()
    for d in sorted(legacy_dirs):
        dp = folder / d
        if dp.is_dir() and not any(dp.iterdir()):
            dp.rmdir()
    for name, text in sorted(files.items()):
        path = folder / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8", newline="\n")
    return data


# --- A guard before the mod watch publishes a new export (PF-054) ----------------------------------------------

FLIP_STATUSES = ("broken", "outdated")  # Works on marks a reader takes as "this mod stopped working"
FLIP_LIMIT = 3  # mods that may flip to one of them without a new game build before a person has to look


def status_flips(before: dict, after: dict) -> dict:
    """Which mods an export turns broken, not updated or "places not found" on the same newest game build
    (build_data() of the published records, then of the new ones). With no new game build such a flip comes from a
    changed scan or export, not from the game, so many at once, or any mod the lab ran to the world on that build,
    must wait for a person: {"build", "flips": [{"key", "name", "was", "now", "lab_world"}], "hold": bool}.
    A new game build since the published records gives no flips: there, broken mods are expected."""
    build = (after.get("latest_game") or {}).get("version")
    if not build or build != (before.get("latest_game") or {}).get("version"):
        return {"build": build, "flips": [], "hold": False}
    old = {m["key"]: m for m in before.get("mods", []) if m.get("group") == "scanned"}
    flips = []
    for m in after.get("mods", []):
        o = old.get(m["key"])
        if m.get("group") != "scanned" or o is None:
            continue
        def mark(x):
            s = (x.get("builds") or {}).get(build, {}).get("status")
            return s if s in FLIP_STATUSES else "unfound" if (x.get("coverage") or {}).get("level") == "unfound" else None
        was, now = mark(o), mark(m)
        if now and now != was and was not in FLIP_STATUSES:
            lab = m.get("lab") or {}
            flips.append({"key": m["key"], "name": m.get("name", ""), "was": (o.get("builds") or {}).get(build, {}).get("status"),
                          "now": now, "lab_world": lab.get("build") == build and lab.get("verdict") == "ran"})
    return {"build": build, "flips": flips, "hold": len(flips) > FLIP_LIMIT or any(f["lab_world"] for f in flips)}
