"""`cdal` command line: validate, compile, resolve, import reports, diff and inspect."""

from __future__ import annotations

import argparse
import dataclasses
import json
import os
import re
import sys
from datetime import datetime, timezone
from pathlib import Path

from . import (__version__, audit, binfmt, bsx_events, catalog, compat, docs_check, fixture, headergen, mod_review,
               mods, nexus, overlay_i18n, pack, pe, pitfalls, port_scan, publish, request, rtti, site, sourcedb)
from .pattern import parse_ops, resolve_signature

REPO = Path(__file__).resolve().parents[2]


def _db(args) -> sourcedb.SourceDB:
    return sourcedb.load(args.db)


def _fail_on_errors(db: sourcedb.SourceDB) -> bool:
    errors = sourcedb.validate(db)
    for e in errors:
        print(f"error: {e}", file=sys.stderr)
    return bool(errors)


def _fail_on_mod_errors(db: sourcedb.SourceDB) -> bool:
    errors = mods.validate(db) + compat.validate(db)
    for e in errors:
        print(f"error: {e}", file=sys.stderr)
    return bool(errors)


def _fail_on_overlay_i18n_errors(db: sourcedb.SourceDB) -> bool:
    locales_dir = Path(db.root).resolve().parent / "bsx" / "overlay" / "locales"
    if not (locales_dir / "ENG.json").is_file():
        return False
    errors = overlay_i18n.problems(locales_dir)
    for e in errors:
        print(f"error: overlay i18n: {e}", file=sys.stderr)
    return bool(errors)


def cmd_validate(args) -> int:
    db = _db(args)
    collapsed = [f"{b.file}: {msg}" for b, msg in sourcedb.collapsed_addresses(db)]
    for e in collapsed:
        print(f"error: {e}", file=sys.stderr)
    if _fail_on_errors(db) | _fail_on_mod_errors(db) | _fail_on_overlay_i18n_errors(db) | bool(collapsed):
        return 1
    stale = [p for p, text in _generated(db, args).items() if not p.exists() or p.read_text(encoding="utf-8") != text]
    if args.check_generated and stale:
        for p in stale:
            print(f"error: {p} is out of date; run `cdal gen`", file=sys.stderr)
        return 1
    if getattr(args, "image", None):
        from . import pe, repair

        img = pe.load_image(args.image)
        b = next((x for x in db.builds if x.build == args.build) if args.build else
                 (x for x in db.builds if (x.pe_timestamp, x.size_of_image) == (img.timestamp, img.size_of_image)), None)
        if b is None:
            print(f"error: no build in db/builds matches {args.image}" + (f" ({args.build})" if args.build else ""),
                  file=sys.stderr)
            return 1
        bad = repair.labels_that_resolve(db, b, img)
        for sid, why in sorted(bad.items()):
            print(f"error: {b.file}: {why}", file=sys.stderr)
        if bad:
            return 1
        print(f"ok: no ID labelled changed meaning or removed on {b.build} still resolves on {args.image}")
    print(f"ok: {len(db.symbols)} symbols, {len(db.builds)} builds, {len(mods.load(db))} enrolled mods")
    return 0


def _generated(db: sourcedb.SourceDB, args) -> dict[Path, str]:
    inc = Path(args.include)
    out = {inc / "ids.hpp": headergen.cpp_header(db), inc / "ids.h": headergen.c_header(db), **catalog.generated(db)}
    lua_dir = Path(db.root).resolve().parent / "bsx" / "lua"
    if lua_dir.is_dir():
        out[lua_dir / "ids.lua"] = headergen.lua_editor_ids(db)
    overlay_dir = Path(db.root).resolve().parent / "bsx" / "overlay"
    if (overlay_dir / "locales" / "ENG.json").is_file():
        out[overlay_dir / "locale_tables.inc"] = overlay_i18n.render_inc(overlay_dir / "locales")
    return out


def cmd_gen(args) -> int:
    db = _db(args)
    if _fail_on_errors(db) | _fail_on_mod_errors(db) | _fail_on_overlay_i18n_errors(db):
        return 1
    for p, text in _generated(db, args).items():
        data = text.encode("utf-8")
        if p.exists() and p.read_bytes() == data:
            continue
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(data)
        print(f"wrote {p}")
    return 0


def cmd_site_flips(args) -> int:
    """Compares the records in --db (after an export) with a copy of the published ones; exit 3 when it must wait."""
    try:
        res = site.status_flips(site.build_data(sourcedb.load(args.before)), site.build_data(_db(args)))
    except (OSError, ValueError) as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    for f in res["flips"]:
        print(f"{f['name']} ({f['key']}): {f['was']} -> {f['now']}" + (", ran to the world in the lab" if f["lab_world"] else ""))
    print(f"{len(res['flips'])} mods flipped on {res['build']}; " + ("hold for a person" if res["hold"] else "ok"))
    return 3 if res["hold"] else 0


def cmd_site(args) -> int:
    try:
        patch_day = None
        if args.patch_day:
            if not args.latest_game_version:
                raise ValueError("--patch-day needs --latest-game-version")
            patch_day = site.patch_day_status({"cdal_patch_status": 1, "exe": args.latest_game_version,
                                               "state": args.patch_day})
            if patch_day is None:
                raise ValueError("--patch-day needs a four-part numeric --latest-game-version")
        data = site.write(_db(args), args.out, latest_game_version=args.latest_game_version, patch_day=patch_day,
                          repairs_open=getattr(args, "repairs_open", False))
    except (OSError, ValueError) as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    enrolled_count = sum(1 for m in data["mods"] if m.get("group") == "enrolled")
    names = ", ".join(sorted(site.output_files()))
    print(f"wrote {names} to {args.out} ({enrolled_count} enrolled mods)")
    return 0


def cmd_lock(args) -> int:
    db = _db(args)
    try:
        lock = sourcedb.write_lock(db)
    except ValueError as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    print(f"ids.lock.json: {len(lock)} ids")
    return 0


def cmd_next_id(args) -> int:
    print(_db(args).next_id())
    return 0


def cmd_compile(args) -> int:
    db = _db(args)
    if _fail_on_errors(db):
        return 1
    out = Path(args.out)
    if args.latest is not None and args.latest < 1:
        print("error: --latest needs 1 or more", file=sys.stderr)
        return 2
    for p in sourcedb.compile_all(db, out, args.latest):
        print(f"wrote {p} ({p.stat().st_size} bytes)")
    (out / "ids.lua").write_text(headergen.lua_table(db), encoding="utf-8", newline="\n")
    print(f"wrote {out / 'ids.lua'}")
    return 0


def cmd_shipped_builds(args) -> int:
    for b in sourcedb.newest_builds(_db(args), sourcedb.SHIPPED_BUILDS):
        print(b.build)
    return 0


def cmd_fingerprint(args) -> int:
    print(json.dumps(pe.fingerprint(args.image), indent=2))
    return 0


def _previous_build(db: sourcedb.SourceDB, exclude: str) -> sourcedb.Build | None:
    olds = [b for b in db.builds if b.build != exclude]
    return max(olds, key=lambda b: b.pe_timestamp, default=None)


def _build_before(db: sourcedb.SourceDB, name: str, img_ts: int) -> sourcedb.Build | None:
    """The build just before an exe with PE timestamp `img_ts`: the one with the highest older timestamp."""
    olds = [b for b in db.builds if b.build != name and b.pe_timestamp < img_ts]
    return max(olds, key=lambda b: b.pe_timestamp, default=None)


def _write_build(db: sourcedb.SourceDB, name: str, img_ts: int, img_size: int, values: dict[int, int],
                 meta: dict, replace: bool = False, quarantined: dict[int, str] | None = None,
                 previous: sourcedb.Build | None = None, adapters: dict[int, dict] | None = None) -> Path:
    """Writes `values` into db/builds/<name>.json. A re-resolve keeps the stored values of IDs that failed now;
    `replace` (cdal patch-analyze) stores exactly `values`, and `quarantined` (ID -> why) replaces the build's
    quarantined list. IDs the build before it (`previous`, else the one with the highest older PE timestamp)
    records as changed meaning or removed carry over into `unavailable` (sourcedb.carried_unavailable), its
    quarantines labelled held carry over into `quarantined` (sourcedb.carried_held), and when `adapters` is
    not supplied its contract adapters (sourcedb.carried_adapters) are provisionally quarantined for review
    until `patch-analyze` audits their targets and carries or drops them."""
    path = db.root / "builds" / f"{name}.json"
    existing = {}
    if path.exists():
        existing = json.loads(path.read_text(encoding="utf-8"))
        if int(existing["pe_timestamp"], 0) != img_ts or int(existing["size_of_image"], 0) != img_size:
            raise SystemExit(f"error: {path} belongs to a different executable (fingerprint mismatch)")
    doc = {"build": name, "pe_timestamp": f"0x{img_ts:08X}", "size_of_image": f"0x{img_size:X}"}
    for k, v in existing.items():
        if k not in doc and k != "values":
            doc[k] = v
    # A build's `source` says where its values came from; re-resolving it to add values keeps that text.
    # A recorded game version stays as it is too (a hand-set one can name two versions, "2.03.01 and 2.03.02").
    keep = ("source", "game_version", "game_version_from") if existing.get("game_version") else ("source",)
    doc.update({k: v for k, v in meta.items() if v is not None and not (k in keep and existing.get(k))})
    old_values = existing.get("values", {})
    new_values = {}
    for sid in sorted(set(int(k) for k in old_values) | set(values)):
        if replace and sid not in values:
            continue
        if sid in values:
            prev = old_values.get(str(sid))
            # A value someone verified by hand keeps its status if the pipeline agrees with it.
            status = "verified" if prev and prev.get("status") == "verified" and int(prev["value"], 0) == values[sid] \
                else "resolved"
            new_values[str(sid)] = {"value": f"0x{values[sid]:X}", "status": status}
        else:
            new_values[str(sid)] = old_values[str(sid)]
    doc["values"] = new_values
    # A fresh resolve/import is not a native-contract review. Invalidate earlier
    # admission even when re-resolving the same fingerprint; audit may restore it.
    doc.pop("checked_ids", None)
    if isinstance(doc.get("bsx_checked"), str) and doc["bsx_checked"].startswith(
        bsx_events.OFFLINE_BSX_CHECKED_PREFIX
    ):
        doc.pop("bsx_checked", None)
    # Contract adapters: explicit dict replaces; otherwise preserve valid existing ones with checked=False.
    raw_adapters = doc.pop("adapters", {})
    source_adapters = adapters if adapters is not None else {
        int(k): {**v, "checked": False} for k, v in raw_adapters.items()
        if str(k).isdigit() and isinstance(v, dict)
    }
    by_id = db.by_id()
    # BSX IDs held off by hand on this build: one that now has a value is no longer held.
    held = [i for i in doc.pop("bsx_held", []) if str(i) not in new_values]
    if held:
        doc["bsx_held"] = held
    # A quarantined ID (a patch day is still checking it) that a resolve stored a value for is released.
    if quarantined is not None:
        doc.pop("quarantined", None)
        q = {str(k): v for k, v in sorted(quarantined.items()) if str(k) not in new_values}
    else:
        q = {k: v for k, v in doc.pop("quarantined", {}).items() if k not in new_values}
    # An ID recorded as unavailable (changed meaning, removed) that now has a value is available again. The
    # build before this one passes its record on: what the game changed or removed there stays so here until
    # an ID has a value again. This build's own record (unavailable, quarantined, bsx_held) wins.
    unavailable = doc.pop("unavailable", {})
    before = previous if previous is not None else _build_before(db, name, img_ts)
    kept_adapters = {}
    for sid, spec in sorted(source_adapters.items()):
        s = by_id.get(sid)
        tid = spec.get("target")
        if (s is None or s.retired or str(sid) in new_values or sid in held
                or str(sid) in unavailable or str(sid) in q or str(tid) not in new_values):
            continue
        kept_adapters[str(sid)] = spec
    # A maintainer's hold on the build before (a quarantine labelled held) stays while the ID has no value here.
    for sid, why in sourcedb.carried_held(before).items():
        s = by_id.get(sid)
        if s is not None and not s.retired and str(sid) not in new_values and str(sid) not in unavailable \
                and sid not in held and str(sid) not in kept_adapters:
            q.setdefault(str(sid), why)
    # An ID adapted on the build before cannot become plain "not-found" on a fresh resolve or report import
    # (dropped_decisions): provisionally quarantine it for review until patch-analyze audits its target and
    # either carries the adapter forward or keeps it quarantined.
    if before is not None and adapters is None:
        for sid, spec in sourcedb.carried_adapters(before).items():
            s = by_id.get(sid)
            if s is not None and not s.retired and str(sid) not in new_values and str(sid) not in unavailable \
                    and sid not in held and str(sid) not in kept_adapters:
                q.setdefault(str(sid), f"adapter target {spec.get('target')} awaiting audit on {name}")
    q = dict(sorted(q.items(), key=lambda kv: int(kv[0])))
    for sid, why in sourcedb.carried_unavailable(before).items():
        s = by_id.get(sid)
        if s is not None and not s.retired and str(sid) not in q and sid not in held and str(sid) not in kept_adapters:
            unavailable.setdefault(str(sid), why)
    unavailable = {k: v for k, v in sorted(unavailable.items(), key=lambda kv: int(kv[0]))
                   if k not in new_values}
    if unavailable:
        doc["unavailable"] = unavailable
    if q:
        doc["quarantined"] = q
    if kept_adapters:
        doc["adapters"] = kept_adapters
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(doc, indent=2) + "\n", encoding="utf-8", newline="\n")
    for p in catalog.write(sourcedb.load(db.root)):  # the catalog lists every build's values
        print(f"wrote {p}")
    return path


def cmd_resolve(args) -> int:
    db = _db(args)
    if _fail_on_errors(db):
        return 1
    img = pe.load_image(args.image)
    print(f"image: timestamp 0x{img.timestamp:08X}, SizeOfImage 0x{img.size_of_image:X}, "
          f"{len(img.sections)} sections ({sum(s.executable for s in img.sections)} executable)")
    prev = _previous_build(db, args.build or "")
    funcs = request.Functions(img)
    values: dict[int, int] = {}
    failed: dict[int, str] = {}
    game_code_broken: list[int] = []
    meta_out: dict[str, dict] = {}
    failures = 0
    import time

    from . import native, repair, scan

    syms = [s for s in sorted(db.symbols, key=lambda s: s.id) if not s.retired]
    # Every signature on its own: with cdal-resolve when it is built (native.py), else the Python scanner.
    # --native-resolver wins over CDAL_PYTHON_ONLY; --python-only over both.
    python_only = args.python_only or (native.python_only() and not args.native_resolver)
    resolver = False if python_only else native.find_resolver(args.native_resolver)
    progress = scan.Progress(sum(1 for s in syms if s.signatures), file=args.progress_file, image=str(args.image))
    t0 = time.monotonic()
    by_id = scan.signature_results(db, img, args.image, syms, allow_hooked=not args.no_hooked, native=resolver,
                                   workers=args.jobs, progress=progress)
    print(f"scanned in {time.monotonic() - t0:.1f} s", flush=True)
    for s in syms:
        if not s.signatures:
            # Nothing can find it on a new build: a value the previous build had is lost.
            if prev and s.id in prev.values:
                failures += 1
                failed[s.id] = "no signatures"
                print(f"  FAIL  {s.id:>6} {s.name:<48} no signatures")
            continue
        value, why, results = repair.resolve_symbol(s, img, funcs, results=by_id[s.id])
        if args.match_meta:
            meta_out[str(s.id)] = audit.match_entry(s, results)
        if value is not None:
            values[s.id] = value
            note = "  (behind another mod's hook)" if any(r.ok and r.hooked for r in results) else ""
            if prev and s.id in prev.values and prev.values[s.id].value != value:
                note += f"  (was 0x{prev.values[s.id].value:X} in {prev.build})"
            if s.game_code and isinstance(s.game_code.get("signature"), int) \
                    and s.game_code["signature"] < len(results) and not results[s.game_code["signature"]].ok:
                # Found through another signature, but the one that finds it from the game's code alone broke.
                game_code_broken.append(s.id)
                note += "  (game-code signature broke)"
            print(f"  ok    {s.id:>6} {s.name:<48} 0x{value:X}{note}")
            progress.note(s.id, s.name, True, f"0x{value:X}{note}")
        else:
            failures += 1
            print(f"  FAIL  {s.id:>6} {s.name:<48} {why}")
            progress.note(s.id, s.name, False, why)
            failed[s.id] = why
    progress.finish()
    total = len(values) + failures
    print(f"{len(values)}/{total} resolved, {failures} failed")
    if game_code_broken:
        print(f"  WARN  {len(game_code_broken)} IDs resolved, but their game-code signature broke and needs a "
              "repair (docs/agents/ID_FINDING.md#proving-an-id-from-game-code): "
              + ", ".join(map(str, game_code_broken)))
    for msg in _collapsed(db, values, prev):
        print(f"  WARN  {msg}")
    if args.build:
        meta = {"steam_build_id": args.steam_build_id, "resolved_at": datetime.now(timezone.utc).strftime("%Y-%m-%d"),
                "source": "cdal resolve"}
        # The exe's SHA-256, size and game version for the build table, from --exe or the image when it is an exe.
        exe = args.exe or (args.image if str(args.image).lower().endswith(".exe") else None)
        if exe:
            from .exeinfo import exe_info

            info = exe_info(exe, img.timestamp, img.size_of_image)
            if not info:
                print(f"note: {exe} is another build than the image; its hash and game version are not recorded")
            meta |= info
        # BSX IDs held off on this build stay without a value even when their signatures match, so a
        # re-resolve can't switch BSX on unchecked; --release-held stores them (and takes them off the list).
        held = next((set(b.meta.get("bsx_held", [])) for b in db.builds if b.build == args.build), set())
        release = held if args.release_held == "all" else \
            {int(x, 0) for x in (args.release_held or "").split(",") if x.strip()}
        kept = sorted(held - release & values.keys())
        if kept:
            print(f"held  {len(kept)} BSX IDs matched but stay without a value (bsx_held): "
                  + ", ".join(map(str, kept)) + "; --release-held stores them")
        path = _write_build(db, args.build, img.timestamp, img.size_of_image,
                            {k: v for k, v in values.items() if k not in kept}, meta)
        print(f"wrote {path}")
    if args.report:
        text = resolve_report(db, args.build or "this build", img.timestamp, img.size_of_image, values, failed, prev,
                              args.steam_build_id)
        Path(args.report).write_text(text, encoding="utf-8", newline="\n")
        print(f"wrote {args.report}")
    if args.json_summary:
        lost = [sid for sid in failed if prev and sid in prev.values]
        summary = {"resolved": len(values), "failed": failures, "lost": len(lost),
                   "bsx_missing": bsx_events.missing_required(db, values),
                   "previous_build": prev.build if prev else None,
                   "previous_resolved": len(prev.values) if prev else 0,
                   "game_code_broken": game_code_broken}
        Path(args.json_summary).write_text(json.dumps(summary) + "\n", encoding="utf-8")
    if args.match_meta:
        # Which signatures of each ID matched, and where: `cdal audit --match-meta` uses it to see an ID that rests
        # on fewer signatures than on the previous build (docs/maintainers/MAINTAINING.md#the-value-audit).
        doc = {"image": str(args.image), "build": args.build, "hooked_search": not args.no_hooked, "ids": meta_out}
        Path(args.match_meta).write_text(json.dumps(doc, indent=1) + "\n", encoding="utf-8")
    return 1 if failures and args.strict else 0


def _collapsed(db: sourcedb.SourceDB, values: dict[int, int], prev: sourcedb.Build | None) -> list[str]:
    """Address IDs that resolved to one value although they differed on the previous build."""
    if prev is None:
        return []
    kinds = {s.id: s.kind for s in db.symbols}
    by_value: dict[int, list[int]] = {}
    for sid, v in values.items():
        if kinds.get(sid, "offset") != "offset":
            by_value.setdefault(v, []).append(sid)
    return [f"ids {', '.join(map(str, sorted(ids)))} all resolved to 0x{v:X} but differ in {prev.build}: "
            "at least one signature found the wrong place"
            for v, ids in sorted(by_value.items())
            if len({prev.values[i].value for i in ids if i in prev.values}) > 1]


def resolve_report(db: sourcedb.SourceDB, build: str, img_ts: int, img_size: int, values: dict[int, int],
                   failed: dict[int, str], prev: sourcedb.Build | None, steam_build_id: str | None) -> str:
    """Markdown summary of a resolve run against the previous build, for the pull request that adds the build."""
    ids = db.by_id()
    pname = prev.build if prev else None
    lost = sorted(sid for sid in failed if prev and sid in prev.values)
    still = sorted(sid for sid in failed if sid not in lost)
    gained = sorted(sid for sid in values if prev and sid not in prev.values)
    moved = sorted(sid for sid in values if prev and sid in prev.values and prev.values[sid].value != values[sid])
    same = sorted(sid for sid in values if prev and sid in prev.values and prev.values[sid].value == values[sid])
    out = [f"## Game build {build}", "",
           f"Executable: PE timestamp `0x{img_ts:08X}`, SizeOfImage `0x{img_size:X}`"
           + (f", Steam build `{steam_build_id}`" if steam_build_id else "") + ".", ""]
    total = len(values) + len(failed)
    if lost:
        verdict = (f"**{len(lost)} {'ID' if len(lost) == 1 else 'IDs'} broke**: "
                   f"{'it' if len(lost) == 1 else 'they'} had a value in {pname} and no signature matches now.")
    elif failed:
        verdict = "Nothing broke. The IDs that failed had no value in the previous build either."
    else:
        verdict = "Nothing broke. Every signature matched."
    out += [verdict, "",
            f"- {len(values)}/{total} resolved, {len(failed)} failed",
            f"- compared with {pname}: {len(moved)} moved, {len(same)} at the same address, "
            f"{len(gained)} new, {len(lost)} lost" if prev else "- no previous build to compare with", ""]
    if lost:
        out += ["### Broken", "",
                "Plugins that use these IDs get \"unavailable\" on this build until the signature is fixed in "
                "`db/symbols` (docs/maintainers/MAINTAINING.md, \"When a signature fails\"). **Verified** means a released mod "
                "uses the ID.", "",
                f"| ID | Name | In {pname} | Why |", "|---:|---|---|---|"]
        for sid in lost:
            pv = prev.values[sid]
            tag = " **verified**" if pv.status == "verified" else ""
            out.append(f"| {sid} | `{ids[sid].name}` | `0x{pv.value:X}`{tag} | {failed[sid].replace('|', '/')} |")
        out.append("")
    collapsed = _collapsed(db, values, prev)
    if collapsed:
        out += ["### Same address", "", "These IDs resolved to one value although they differ in "
                f"{pname}. At least one signature found the wrong place: fix it on this branch before merging "
                "(`cdal validate` refuses the build until then).", ""] + [f"- {m}" for m in collapsed] + [""]
    if still:
        out += ["### Still missing", "", "No value in the previous build either: "
                + ", ".join(f"{sid} `{ids[sid].name}`" for sid in still) + ".", ""]
    if gained:
        out += ["### New values", "", ", ".join(f"{sid} `{ids[sid].name}`" for sid in gained) + ".", ""]
    out += bsx_events.report_lines(db, values)
    out += mods.report_lines(db, build, values)
    return "\n".join(out)


def cmd_lookup(args) -> int:
    """Exit 0 and print the build name when the database has this executable, else exit 3 (argparse errors exit 2)."""
    fp = pe.fingerprint(args.image)
    ts, size = int(fp["pe_timestamp"], 0), int(fp["size_of_image"], 0)
    for b in _db(args).builds:
        if b.pe_timestamp == ts and b.size_of_image == size:
            print(b.build)
            return 0
    print(f"unknown build: PE timestamp 0x{ts:08X}, SizeOfImage 0x{size:X}", file=sys.stderr)
    return 3


def cmd_disasm(args) -> int:
    """Print the instructions at an RVA of an exe or dump, with CDAL ID names for the targets. Read-only."""
    from . import disasm

    try:
        rva = int(args.rva, 0)
        print(disasm.run(Path(args.image), rva, args.count, args.function, _db(args)))
    except ImportError:
        print("error: needs capstone: python -m pip install capstone", file=sys.stderr)
        return 1
    except (OSError, ValueError, pe.PEError) as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    return 0


def cmd_xrefs(args) -> int:
    """Print the instructions that reach an RVA through a rel32 (calls, jumps, RIP-relative). Read-only."""
    from . import disasm

    try:
        img = pe.load_image(args.image)
        print(disasm.xrefs(img, int(args.rva, 0), args.limit, _db(args)))
    except ImportError as e:
        print(f"error: needs capstone and numpy: python -m pip install capstone numpy ({e})", file=sys.stderr)
        return 1
    except (OSError, ValueError, pe.PEError) as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    return 0


def cmd_strings(args) -> int:
    """Search the strings the game's code uses, in ASCII, UTF-8, UTF-16LE and CP949 (Korean included). Read-only."""
    from . import gamestrings

    try:
        img = pe.load_image(args.image)
        strings = gamestrings.scan(img)
        encodings = tuple(args.encoding) if args.encoding else None
        found = gamestrings.search(strings, args.text, korean_only=args.korean, encodings=encodings)
        owners = gamestrings.Owners(img, _db(args))
        if args.no_id:
            found = [s for s in found if not any(owners.describe(a)["id"] for a in s.refs)]
        rows = gamestrings.as_rows(found, owners, args.limit)
        if args.json:
            Path(args.json).write_text(json.dumps({"build": owners.build, "total": len(found), "strings": rows},
                                                  ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
        if not args.quiet:
            counts = gamestrings.counts(strings)
            print("; strings code uses: " + ", ".join(f"{e} {c['all']} ({c['korean']} Korean)" for e, c in counts.items()))
            sys.stdout.write(gamestrings.render(rows, len(found)))
    except ImportError as e:
        print(f"error: needs numpy: python -m pip install numpy ({e})", file=sys.stderr)
        return 1
    except (OSError, ValueError, pe.PEError) as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    return 0


def cmd_discover(args) -> int:
    """What the game has that CDAL has no ID for: topics, condition functions, classes, candidates. Read-only."""
    from . import discover

    try:
        img = pe.load_image(args.image)
        r = discover.run(img, _db(args), top=args.top)
    except ImportError as e:
        print(f"error: needs numpy: python -m pip install numpy ({e})", file=sys.stderr)
        return 1
    except (OSError, ValueError, pe.PEError) as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    md = discover.markdown(r)
    if args.out:
        Path(args.out).write_text(md, encoding="utf-8")
        print(f"wrote {args.out}")
    else:
        sys.stdout.write(md)
    if args.json:
        Path(args.json).write_text(json.dumps(discover.to_json(r), ensure_ascii=False, indent=1) + "\n",
                                   encoding="utf-8")
        print(f"wrote {args.json}")
    return 0


def cmd_migrate_signatures(args) -> int:
    from . import migrate

    db = _db(args)
    if _fail_on_errors(db):
        return 1
    ids = {int(x) for x in args.ids.split(",")} if args.ids else None
    report = migrate.migrate(db, Path(args.dumps), args.write, ids=ids)
    if args.report:
        Path(args.report).write_text(json.dumps(report, indent=1, ensure_ascii=False), encoding="utf-8")
    s = report["summary"]
    print(f"{s['migrated']} of {s['candidates']} signatures moved ({s['ids']} IDs), {s['kept']} kept, "
          f"{s['no_fallback']} IDs left as they were for want of a fallback byte signature, "
          f"{s['fallbacks_written']} fallbacks written" + ("" if args.write else "; nothing written (no --write)"))
    return 0


def cmd_suggest(args) -> int:
    """Repair suggestions for the IDs that broke on a new build (the previous build's value, no match now)."""
    from . import suggest

    db = _db(args)
    new_img = pe.load_image(args.image)
    builds = {b.build: b for b in db.builds}
    new = next((b for b in db.builds if (b.pe_timestamp, b.size_of_image) == (new_img.timestamp, new_img.size_of_image)),
               None)
    name = args.build or (new.build if new else None)
    if not name:
        raise SystemExit("error: the database has no build for this image; pass --build or run resolve first")
    if args.previous:
        old = builds.get(args.previous)
        if old is None:
            raise SystemExit(f"error: no db/builds/{args.previous}.json")
    else:
        old = _previous_build(db, name)
        if old is None:
            raise SystemExit("error: the database has no previous build to compare with")
    old_img = pe.load_image(args.previous_image)
    values = new.values if new else {}
    if args.ids:
        ids = [int(x) for x in args.ids.split(",")]
    else:
        live = {s.id for s in db.symbols if not s.retired and s.signatures}
        ids = sorted(sid for sid in old.values if sid in live and sid not in values)
    bad = [sid for sid in ids if sid not in old.values]
    if bad:
        raise SystemExit(f"error: {old.build} has no value for {', '.join(map(str, bad))}")
    if not ids:
        print(f"Nothing to suggest: every ID {old.build} had has a value in {name}.")
        text = ""
    else:
        print(f"Looking for {len(ids)} IDs from {old.build} in {name}...", flush=True)
        from . import byteindex
        from .pattern import use_rtti_index

        try:
            if len(ids) >= 64 and byteindex.np is not None:
                # Every candidate signature is checked against the new build: index its code once (scan.py).
                # Both builds: the old bytes around each ID are signed (checked unique) on the old build first.
                print("indexing both builds' code", flush=True)
                for img in (new_img, old_img):
                    byteindex.use(img)
                    use_rtti_index(img)
            items = suggest.suggest(db, old, old_img, new_img, name, ids,
                                    log=print if args.verbose else suggest._quiet,
                                    new_values={sid: v.value for sid, v in values.items()},
                                    functions=not args.no_functions, progress=print)
        finally:
            byteindex.clear()  # the indexes hold a GB or more
            for img in (new_img, old_img):
                img.__dict__.pop("rtti_index", None)
        for s in items:
            print(f"  {(s.status + (' ' + s.confidence if s.confidence else '')):<19} {s.id:>6} {s.name}" + (f"  0x{s.value:X}" if s.value is not None else "")
                  + (f"  {s.note}" if s.note else ""))
        print(f"{sum(1 for s in items if s.pattern)}/{len(items)} with a suggested signature")
        text = suggest.markdown(old.build, name, items)
        if args.json:
            Path(args.json).write_text(json.dumps([dataclasses.asdict(s) for s in items], indent=2) + "\n",
                                       encoding="utf-8")
    if args.out:
        Path(args.out).write_text(text, encoding="utf-8", newline="\n")
        print(f"wrote {args.out}")
    return 0


def cmd_patch_analyze(args) -> int:
    """Patch day in one process (repair.py): resolve, audit, suggest, optionally add the safe repairs and audit
    again, optionally quarantine what is still broken or flagged, and write the repair queue."""
    from . import repair

    db = _db(args)
    if _fail_on_errors(db):
        return 1
    new_img = pe.load_image(args.image)
    old_img = pe.load_image(args.previous_image)
    a = repair.analyze(db.root, new_img, old_img, args.build, previous=args.previous, apply_safe=args.apply_safe,
                       quarantine=args.quarantine, allow_hooked=not args.no_hooked, log=print,
                       match_meta=json.loads(Path(args.match_meta).read_text(encoding="utf-8")) if args.match_meta else None,
                       prev_match_meta=json.loads(Path(args.previous_match_meta).read_text(encoding="utf-8"))
                       if args.previous_match_meta else None, write_bsx_checks=args.write_bsx_checks,
                       defer_suggestions=args.defer_suggestions)
    tiers = [sum(1 for q in a.queue if q["tier"] == t) for t in range(3)]
    print(f"{a.resolved} resolved, {len(a.broken)} broken, {len(a.flagged)} flagged; "
          f"{len(a.applied)} auto-repaired, {len(a.reverted)} reverted, {len(a.quarantined)} quarantined; "
          f"queue: tier 0 {tiers[0]}, tier 1 {tiers[1]}, tier 2 {tiers[2]}")
    if a.wrote_build:
        print(f"wrote {db.root / 'builds' / (args.build + '.json')}")
    if args.queue_out:
        Path(args.queue_out).write_text(json.dumps({"build": a.build, "previous_build": a.previous,
                                                    "queue": a.queue}, indent=1) + "\n", encoding="utf-8")
        print(f"wrote {args.queue_out}")
    if args.report_out:
        Path(args.report_out).write_text(repair.markdown(a), encoding="utf-8", newline="\n")
        print(f"wrote {args.report_out}")
    if args.json:
        Path(args.json).write_text(json.dumps(a.to_json(), indent=1) + "\n", encoding="utf-8")
        print(f"wrote {args.json}")
    return 0


def cmd_audit(args) -> int:
    """Checks a build's values against the previous build's (where each lands, the code around it, the
    exe's security flags) before they are published. Exit 1 with --strict when anything needs a look."""
    db = _db(args)
    img = pe.load_image(args.image)
    builds = {b.build: b for b in db.builds}
    new = builds.get(args.build) if args.build else \
        next((b for b in db.builds if (b.pe_timestamp, b.size_of_image) == (img.timestamp, img.size_of_image)), None)
    if new is None:
        raise SystemExit("error: the database has no build for this image; pass --build or run resolve first")
    if args.previous:
        prev = builds.get(args.previous)
        if prev is None:
            raise SystemExit(f"error: no db/builds/{args.previous}.json")
    else:
        prev = _previous_build(db, new.build)
    prev_img = pe.load_image(args.previous_image) if args.previous_image else None
    write_checked = getattr(args, "write_bsx_checks", False)
    if write_checked and ((new.pe_timestamp, new.size_of_image) != (img.timestamp, img.size_of_image) or
                          (prev_img is not None and (prev is None or
                           (prev.pe_timestamp, prev.size_of_image) != (prev_img.timestamp, prev_img.size_of_image)))):
        raise SystemExit("error: BSX checked-ID audit image fingerprint mismatch; nothing written")
    values = {sid: v.value for sid, v in new.values.items()}
    print(f"Auditing {len(values)} values of {new.build}" + (f" against {prev.build}" if prev else "") + "...")
    match_meta = json.loads(Path(args.match_meta).read_text(encoding="utf-8")) if args.match_meta else None
    if write_checked and match_meta is None and not args.no_signature_checks:
        from .repair import resolve_all

        _, _, match_meta = resolve_all(db, img, ids=set(values), allow_hooked=False)
    res = audit.audit(db, values, img, prev, prev_img, second_opinion=not args.no_second_opinion, build=new.build,
                      layout=not args.no_layout, match_meta=match_meta,
                      signature_checks=not args.no_signature_checks,
                      prev_match_meta=json.loads(Path(args.previous_match_meta).read_text(encoding="utf-8"))
                      if args.previous_match_meta else None)
    for why in res.incomplete:
        print(f"  INCOMPLETE  {why}")
    if write_checked and res.incomplete:
        raise SystemExit("error: incomplete BSX checked-ID audit, nothing written: " + "; ".join(res.incomplete))
    for line in audit.coverage_lines(res.signature_coverage):
        if line:
            print(line)
    checked_ids = bsx_events.checked_after_audit(db, values, prev, res)
    unchecked = [n for n in bsx_events.PROTOTYPE_IDS if n not in db.by_name() or db.by_name()[n].id not in checked_ids]
    bsx_reason, bsx_blockers = bsx_events.offline_bsx_checked(
        db, values, prev, res, checked_ids=checked_ids, held=set(new.meta.get("bsx_held", []))
    )
    bsx_checked_val = new.meta.get("bsx_checked")
    if write_checked:
        path = db.root / "builds" / new.file
        doc = json.loads(path.read_text(encoding="utf-8"))
        doc["checked_ids"] = checked_ids
        wrote_auto_bsx = bsx_events.apply_offline_bsx_checked(doc, bsx_reason)
        bsx_checked_val = doc.get("bsx_checked")
        path.write_text(json.dumps(doc, indent=2) + "\n", encoding="utf-8")
        print(f"wrote {len(checked_ids)} BSX checked IDs to {path}; {len(unchecked)} contracts held for review")
        if wrote_auto_bsx:
            print(f"set bsx_checked automatically: {bsx_reason}")
        elif bsx_checked_val:
            print(f"kept existing bsx_checked: {bsx_checked_val}")
        elif bsx_blockers:
            print("bsx_checked left unset (in-game check needed): " + "; ".join(bsx_blockers))
    for c in res.security_changes:
        print(f"  security flag changed: {c}")
    print(f"{res.checked} checked, {res.same} {'unchanged' if res.compared else 'in the right kind of place'}, "
          f"{len(res.findings)} to look at ({len(res.not_rechecked)} not re-checked on {new.build}), "
          f"{len(res.changed_code)} in changed code"
          + (f", {len(res.layout)} with a layout to re-read" if res.layout else "")
          + (f", {len(res.rewritten)} only rewritten by the protector" if res.rewritten else "")
          + (f", {len(res.security_changes)} security flag changes" if res.security_changes else "")
          + (f", the function matcher disagrees on {len(res.doubts)} ({len(res.strong_doubts)} high confidence)"
             if res.doubts else "")
          + ("" if res.compared else " (not compared with the previous build: no image of it)"))
    if args.out:
        Path(args.out).write_text(audit.markdown(new.build, res) + "\n" +
                                 "\n".join(bsx_events.audit_lines(db, checked_ids)), encoding="utf-8", newline="\n")
        print(f"wrote {args.out}")
    if args.json:
        Path(args.json).write_text(json.dumps({**res.to_json(), "bsx_checked_ids": checked_ids,
                                               "bsx_unchecked": unchecked, "bsx_checked": bsx_checked_val,
                                               "bsx_checked_blockers": bsx_blockers}, indent=2) + "\n", encoding="utf-8")
    return 1 if res.blockers and args.strict else 0


def cmd_idcheck_plan(args) -> int:
    """Writes plan.json and one probe-<n>.txt per game run: what checks a build's IDs in the running game."""
    from . import idcheck
    db = _db(args)
    img = pe.load_image(args.image)
    ids = {int(x) for x in args.ids.split(",") if x.strip()} if args.ids else None
    try:
        p = idcheck.plan(db, img, ids=ids, limit=args.limit, per_run=args.per_run)
    except ValueError as e:
        raise SystemExit(f"error: {e}")
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    for old in out.glob("probe-*.txt"):
        old.unlink()
    for run in range(1, p.runs + 1):
        (out / f"probe-{run}.txt").write_text(
            idcheck.probe_txt(p, run, delay=args.delay, batch=args.batch, every=args.every),
            encoding="utf-8", newline="\n")
    idcheck.save_plan(p, out / "plan.json")
    print(f"wrote {out / 'plan.json'} and probe-1.txt to probe-{p.runs}.txt (one per game run)")
    return 0


def cmd_idcheck_report(args) -> int:
    """Reads CDAL.Probe's logs (probe-<n>.log, one per game run) back against the plan."""
    from . import idcheck
    folder = Path(args.folder)
    p = idcheck.load_plan(folder / "plan.json")
    logs = []
    for run in range(1, p.runs + 1):
        f = folder / f"probe-{run}.log"
        logs.append(f.read_text(encoding="utf-8", errors="replace") if f.exists() else "")
    results, other = idcheck.report(p, logs)
    doc = idcheck.report_json(p, results, other)
    c = doc["counts"]
    print(f"{p.build}: {c['ok']} as described, {c['problem']} problems, {c['unknown']} couldn't tell, "
          f"{c['not checked']} not checked in game")
    bad = [r for r in results if r.status == "problem"]
    for r in bad[:50]:
        print(f"  problem: {r.item.id} {r.item.name} (0x{r.item.value:X}): {r.says}")
    if len(bad) > 50:
        print(f"  and {len(bad) - 50} more (see the report)")
    md = Path(args.out) if args.out else folder / "report.md"
    js = Path(args.json) if args.json else folder / "report.json"
    md.write_text(idcheck.markdown(p, results, other), encoding="utf-8", newline="\n")
    js.write_text(json.dumps(doc, indent=1) + "\n", encoding="utf-8")
    print(f"wrote {md} and {js}")
    return 1 if args.strict and c["problem"] else 0


def _report_values(db: sourcedb.SourceDB, rep: dict, where: str) -> dict[int, int] | None:
    """The values one report holds, or None (after an error line) when it is not a usable CDAL report."""
    if rep.get("cdal_report") != 1:
        print(f"error: {where} is not a CDAL report", file=sys.stderr)
        return None
    ids = db.by_id()
    values: dict[int, int] = {}
    for e in rep["entries"]:
        sym = ids.get(e["id"])
        if not e.get("ok") or not sym or sym.name != e["name"]:
            continue
        if e.get("kind") != sym.kind:
            print(f"error: {where}: report id {sym.id} ({sym.name}) has kind {e.get('kind')!r}; "
                  f"expected {sym.kind!r}; nothing imported", file=sys.stderr)
            return None
        field = "value" if sym.kind == "offset" else "rva"
        if field not in e:
            print(f"error: {where}: report id {sym.id} ({sym.name}) needs {field!r}; nothing imported", file=sys.stderr)
            return None
        values[e["id"]] = int(e[field], 0)
    return values


def cmd_import_report(args) -> int:
    """Imports in-game reports into a build. With several reports (from different players), a value goes in only
    when every report has it and they all agree: one report alone can't put an address into the database that
    no other player's game found."""
    db = _db(args)
    reports = [json.loads(Path(r).read_text(encoding="utf-8")) for r in args.report]
    fingerprints = {(str(r.get("pe_timestamp")).lower(), str(r.get("size_of_image")).lower()) for r in reports}
    if len(fingerprints) > 1:
        print("error: the reports are from different executables (pe_timestamp/size_of_image); nothing imported",
              file=sys.stderr)
        return 1
    each = []
    for path, rep in zip(args.report, reports):
        v = _report_values(db, rep, Path(path).name)
        if v is None:
            return 1
        each.append(v)
    values: dict[int, int] = {}
    disagree, partial = [], []
    for sid in sorted(set().union(*each)):
        seen = {v[sid] for v in each if sid in v}
        if len(seen) > 1:
            disagree.append(sid)
        elif sum(sid in v for v in each) < len(each):
            partial.append(sid)
        else:
            values[sid] = seen.pop()
    names = {s.id: s.name for s in db.symbols}
    for sid in disagree:
        got = ", ".join(sorted({f"0x{v[sid]:X}" for v in each if sid in v}))
        print(f"  left out {sid} {names.get(sid, '?')}: the reports disagree ({got})")
    if partial:
        print(f"  left out {len(partial)} IDs that not every report has: "
              + ", ".join(str(i) for i in partial[:20]) + (" ..." if len(partial) > 20 else ""))
    rep = reports[0]
    n = len(reports)
    source = f"in-game report (library {rep.get('library')})" if n == 1 else \
        f"{n} in-game reports that agree (library {', '.join(sorted({str(r.get('library')) for r in reports}))})"
    meta = {"steam_build_id": args.steam_build_id, "source": source,
            "resolved_at": datetime.now(timezone.utc).strftime("%Y-%m-%d")}
    path = _write_build(db, args.build, int(rep["pe_timestamp"], 0), int(rep["size_of_image"], 0), values, meta)
    print(f"imported {len(values)} values into {path}" + ("" if n > 1 else
          " from ONE report: nothing else confirms them. Check them against the exe (cdal audit) or a second "
          "player's report before you publish them."))
    return 0


def cmd_diff(args) -> int:
    db = _db(args)
    builds = {b.build: b for b in db.builds}
    a, b = builds.get(args.a), builds.get(args.b)
    if not a or not b:
        print("error: unknown build", file=sys.stderr)
        return 1
    names = {s.id: s.name for s in db.symbols}
    for sid in sorted(set(a.values) | set(b.values)):
        va, vb = a.values.get(sid), b.values.get(sid)
        fa = f"0x{va.value:X}" if va else "-"
        fb = f"0x{vb.value:X}" if vb else "-"
        mark = "=" if va and vb and va.value == vb.value else ("+" if not va else "-" if not vb else "~")
        print(f"{mark} {sid:>6} {names.get(sid, '?'):<48} {fa:>12} -> {fb}")
    return 0


def cmd_inspect(args) -> int:
    f = binfmt.read(Path(args.file).read_bytes())
    print(f"build {f.build!r}  timestamp 0x{f.pe_timestamp:08X}  SizeOfImage 0x{f.size_of_image:X}  "
          f"flags 0x{f.flags:X}  {len(f.entries)} entries")
    for e in f.entries:
        v = f"0x{e.value:X}" if e.status != "missing" else "-"
        print(f"  {e.id:>6} {e.kind:<8} {e.status:<8} {v:>12}  {e.name}  [{len(e.sigs)} sig]")
    return 0


def cmd_docs_check(args) -> int:
    body = args.body if args.body is not None else os.environ.get("PR_BODY", "")
    author = args.author if args.author is not None else os.environ.get("PR_AUTHOR", "")
    return docs_check.run(args.base, args.head, body, author)


def cmd_fixture(args) -> int:
    out = Path(args.out)
    (out / "scan").mkdir(parents=True, exist_ok=True)
    (out / "exact").mkdir(parents=True, exist_ok=True)
    (out / "fixture.exe").write_bytes(fixture.build_image())
    (out / "scan" / "cdal-signatures.cdal").write_bytes(fixture.signatures_db())
    (out / "exact" / "cdal-signatures.cdal").write_bytes(fixture.signatures_db())
    (out / "exact" / "cdal-fixture-1.0.cdal").write_bytes(fixture.exact_db())
    (out / "expected.txt").write_text(fixture.expected_text(), encoding="utf-8", newline="\n")
    scan, exact = fixture.checks_dbs()
    for name, data in (("scan", scan), ("exact", exact)):
        (out / "checks" / name).mkdir(parents=True, exist_ok=True)
        (out / "checks" / name / ("cdal-signatures.cdal" if name == "scan" else "cdal-fixture-1.0.cdal")).write_bytes(data)
    (out / "pack-new.exe").write_bytes(fixture.build_pack_image(True))
    fixture.write_pack(out / "pack")
    print(f"wrote fixture to {out}")
    return 0


def cmd_rtti(args) -> int:
    img = pe.load_image(args.image)
    classes = rtti.dump(img)
    if args.grep:
        want = args.grep.lower()
        classes = [c for c in classes if want in c.name.lower() or want in c.type.lower()]
    if args.json:
        Path(args.json).write_text(json.dumps(rtti.to_json(img, classes), indent=1) + "\n", encoding="utf-8")
    if args.symbols:
        return _rtti_symbols(_db(args), classes)
    if not args.json:
        for c in classes:
            p = c.primary
            where = f"0x{p.rva:08X} {p.slots:>4}" if p else f"{'-':>10} {'-':>4}"
            bases = ", ".join(b.name for b in c.bases if b.direct)
            print(f"{where}  {c.name}{' : ' + bases if bases else ''}")
    n = sum(len(c.vtables) for c in classes)
    print(f"{len(classes)} classes, {n} vtables", file=sys.stderr)
    return 0


def _rtti_symbols(db: sourcedb.SourceDB, classes: list[rtti.Class]) -> int:
    """Symbol entries with rtti signatures, ready to paste into db/symbols, numbered from the next free id."""
    taken = {s.name for s in db.symbols} | {
        sig.pattern for s in db.symbols for sig in s.signatures if sig.pattern.startswith("rtti ")}
    next_id, out = db.next_id(), []
    for c in classes:
        name = f"{c.name}::vftable"
        if not c.primary or not sourcedb.NAME_RE.match(name):
            print(f"skipped {c.type}: {'no unique offset-0 vtable' if not c.primary else 'no plain name'}",
                  file=sys.stderr)
            continue
        if name in taken or f"rtti {c.type}" in taken:
            print(f"skipped {c.type}: already in the database", file=sys.stderr)
            continue
        out.append({"id": next_id, "name": name, "kind": "vtable",
                    "description": f"vtable of {c.name} ({c.primary.slots} slots). RTTI {c.type}.",
                    "signatures": [{"pattern": f"rtti {c.type}", "source": "CDAL: the class's RTTI type name"}]})
        next_id += 1
    print(json.dumps(out, indent=2))
    return 0


def cmd_request(args) -> int:
    if args.render:
        req = json.loads(Path(args.render).read_text(encoding="utf-8-sig"))
    else:
        if not args.image:
            print("error: --image is required (the game's bin64/CrimsonDesert.exe)", file=sys.stderr)
            return 1
        mods = [Path(m) for m in args.mod]
        for m in mods:
            if not m.is_file():
                print(f"error: {m} not found", file=sys.stderr)
                return 1
        try:
            req = request.build_request(_db(args), Path(args.image), mods, [Path(c) for c in args.collect],
                                        args.name or (mods[0].stem if mods else "mod"), args.author or "",
                                        args.all_owners)
        except (ValueError, pe.PEError) as e:
            print(f"error: {e}", file=sys.stderr)
            return 1
    if args.describe:
        notes = json.loads(Path(args.describe).read_text(encoding="utf-8-sig"))
        for s in req["sites"]:
            n = notes.get(s["rva"])
            if s["proposal"] and n:
                s["proposal"]["description"] = n.get("description", "")
                if n.get("name"):
                    s["proposal"]["name"] = n["name"]
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    (out / "request.json").write_text(json.dumps(req, indent=1) + "\n", encoding="utf-8", newline="\n")
    (out / "request.md").write_text(request.markdown(req), encoding="utf-8", newline="\n")
    fields = {"title": request.issue_title(req), **request.issue_fields(req)}
    (out / "issue-fields.json").write_text(json.dumps(fields, indent=1) + "\n", encoding="utf-8", newline="\n")
    (out / "issue.md").write_text(request.issue_body(req), encoding="utf-8", newline="\n")
    new = [s for s in req["sites"] if s["proposal"]]
    covered = [s for s in req["sites"] if s["covered"]]
    if not req["disassembler"]:
        print("note: capstone is not installed (pip install capstone), so new sites get no signature; "
              "a maintainer will write them", file=sys.stderr)
    if not req["build"]:
        print("note: CDAL does not know this CrimsonDesert.exe yet; update CDAL, or the request still works "
              "with addresses for this exe", file=sys.stderr)
    for s in covered:
        print(f"  have  {s['rva']:>11}  {s['how']:<7} " + ", ".join(f"{c['id']} {c['name']}" for c in s["covered"]))
    for s in new:
        p = s["proposal"]
        print(f"  NEW   {s['rva']:>11}  {s['how']:<7} {p['kind']:<8} {s['detail'][:70]}"
              + ("" if p["signatures"] else "  (no signature)"))
    print(f"{len(covered)} already in CDAL, {len(new)} new, {len(req['unmatched_patterns'])} patterns without "
          f"one address")
    print(f"wrote {out / 'request.json'}, {out / 'request.md'}, {out / 'issue.md'}, {out / 'issue-fields.json'}")
    return 0


def _nexus_client(args):
    key, where = nexus.read_key()
    if not key:
        print("error: no Nexus Mods API key; store yours with `cdal nexus key` (docs/maintainers/NEXUS.md, step 2)",
              file=sys.stderr)
        return None
    return nexus.Client(key, interval=args.interval)


def cmd_nexus_key(args) -> int:
    if args.remove:
        print("removed the key from Windows Credential Manager" if nexus.delete_key() else "no key was stored")
        return 0
    if args.check:
        key, where = nexus.read_key()
        if not key:
            print("no key stored")
            return 1
    else:
        import getpass
        key = getpass.getpass("Paste your Nexus Mods personal API key (it is not shown) and press Enter: ").strip()
        where = ""
        if not key:
            print("error: nothing was pasted", file=sys.stderr)
            return 1
    try:
        who = nexus.validate(nexus.Client(key))
    except nexus.NexusError as e:
        print(f"error: Nexus refused the key: {e}", file=sys.stderr)
        return 1
    if not args.check:
        try:
            nexus.save_key(key)
        except OSError as e:
            print(f"error: {e}", file=sys.stderr)
            return 1
        where = "Windows Credential Manager"
    print(f"ok: key for {who['name']} ({'Premium' if who['premium'] else 'not Premium: downloads will fail'}), "
          f"stored in {where}")
    return 0


def cmd_nexus_export(args) -> int:
    lib = nexus.Library.open(Path(args.library))
    db = _db(args)
    written, removed = compat.export(lib, db, nexus.current_files)
    db = _db(args)  # with the new files
    errors = compat.validate(db)
    for e in errors:
        print(f"error: {e}", file=sys.stderr)
    if errors:
        return 1
    pages = catalog.write(db)
    print(f"wrote {written} files in {compat.compat_dir(db)} (removed {removed}), and {len(pages)} generated files; "
          "commit db/compat and docs/reference")
    return 0


def cmd_nexus_sync(args) -> int:
    # One sync per library at a time: the scheduled mod watch and a Scan started from the Command Center
    # (or by hand) would otherwise each save their own index.json and lose the other's downloads.
    try:
        with nexus.library_lock(Path(args.library), wait_s=args.wait_min * 60):
            return _nexus_sync(args)
    except nexus.LibraryBusy as e:
        print(f"error: {e}", file=sys.stderr)
        return 1


def _nexus_sync(args) -> int:
    lib = nexus.Library.open(Path(args.library))
    db = _db(args)
    lib.excluded = compat.excluded_authors(db)  # never downloaded or scanned; prune() deletes what is there
    run = nexus.Run()
    if args.lean or args.no_lean:
        lib.data["lean"] = bool(args.lean)  # remembered by the library
        lib.save()
    if args.skip_author or args.no_skip_author:
        drop = {a.casefold() for a in args.no_skip_author}
        skip = [a for a in lib.data.get("skip_authors") or [] if a.casefold() not in drop]
        skip += [a for a in args.skip_author if a.casefold() not in {x.casefold() for x in skip}]
        lib.data["skip_authors"] = skip  # remembered by the library
        lib.save()
    client = None
    if not args.offline:
        client = _nexus_client(args)
        if not client:
            return 1
        if not args.no_download:
            who = nexus.validate(client)
            if not who["premium"]:
                print(f"error: {who['name']} is not a Premium account; Nexus gives download links to Premium "
                      f"members only. Run with --no-download to only list the mods.", file=sys.stderr)
                return 1
        nexus.sync(client, lib, run, full=args.full, only=args.mod or None, download=not args.no_download,
                   max_mods=args.max_mods, keep_archives=args.keep_archives, authors=args.author or None,
                   max_size=int(args.max_size_mb * 1024 * 1024) if args.max_size_mb else None, top=args.top)
    redone = nexus.tidy(lib, args.keep_archives)
    if redone:
        print(f"Tidied {redone} files already in the library (unpacked again after a layout change, or "
              f"left over from a mod without code).")
    pruned = nexus.prune(lib)
    if pruned:
        print(f"Deleted {pruned} files the library no longer keeps (old versions, Cheat Engine tables, skipped authors).")
    if args.image:
        print("Scanning downloaded files against CDAL...")
        n = nexus.scan_library(lib, db, Path(args.db), Path(args.image), run,
                               force=args.rescan, only=args.mod or None, top=args.top)
        print(f"  {n} scanned")
    lib.save(must=True)
    report = nexus.write_reports(lib, db, run, client)
    print(nexus.run_markdown(run, client))
    print(f"wrote {lib.root / 'INDEX.md'}, {lib.root / 'COVERAGE.md'}, {lib.root / 'AUTHORS.md'}, "
          f"{lib.root / 'INVENTORY.md'}, {lib.root / 'inventory.json'}, {report}")
    return 0


def cmd_nexus_settings(args) -> int:
    """Shows or changes the mod watch settings (docs/maintainers/NEXUS.md, "Mod watch settings")."""
    path = Path(args.file) if args.file else mod_review.settings_path()
    if args.reset:
        mod_review.save(mod_review.defaults(), path, args.by or "")
    if args.set_file or args.set:
        current, errors, _ = mod_review.load(path)
        if errors and not args.set_file:
            for e in errors:
                print(f"error: {path}: {e}", file=sys.stderr)
            return 1
        raw = current
        if args.set_file:
            try:
                raw = json.loads(Path(args.set_file).read_text(encoding="utf-8-sig"))
            except (OSError, ValueError) as e:
                print(f"error: {args.set_file}: {e}", file=sys.stderr)
                return 1
            raw = raw.get("settings", raw) if isinstance(raw, dict) else raw
        raw = json.loads(json.dumps(raw))
        for item in args.set:
            key, _, value = item.partition("=")
            section, _, name = key.partition(".")
            if not name or not _:
                print(f"error: --set {item}: use section.key=value", file=sys.stderr)
                return 1
            try:
                v = json.loads(value)
            except ValueError:
                v = value
            raw.setdefault(section, {})[name] = v
        settings, errors = mod_review.validate(raw)
        if errors:
            for e in errors:
                print(f"error: {e}", file=sys.stderr)
            if args.json:
                print(json.dumps({**mod_review.describe(path), "errors": errors, "saved": False}, indent=1))
            return 1
        mod_review.save(settings, path, args.by or "")
    doc = mod_review.describe(path)
    if args.json:
        print(json.dumps({**doc, "saved": bool(args.set_file or args.set or args.reset)}, indent=1))
        return 1 if doc["errors"] else 0
    print(f"{doc['file']}{'' if doc['exists'] else ' (not written yet: the defaults)'}")
    for sec in mod_review.SCHEMA:
        print(f"[{sec['section']}]")
        for f in sec["fields"]:
            print(f"  {f['key']} = {json.dumps(doc['settings'][sec['section']][f['key']])}")
    for e in doc["errors"]:
        print(f"error: {e}", file=sys.stderr)
    return 1 if doc["errors"] else 0


def cmd_nexus_code_reviews(args) -> int:
    """Reviews the code of mods with no game address found (cdal_tools.code_reviews, docs/maintainers/NEXUS.md)."""
    from . import code_reviews
    library = Path(args.library) if args.library else mod_review.default_library()
    if not library or not (library / "index.json").is_file():
        print("error: no Nexus library: pass it, or run nexus-mods.ps1 -Library <folder> once", file=sys.stderr)
        return 1
    db_root = Path(args.db)
    if args.list:
        for c in code_reviews.candidates(db_root, library):
            print(f"{c['name']} (Nexus {c['nexus_id']}), file uploaded {c['uploaded']}")
        return 0
    settings, errors, _ = mod_review.load(Path(args.settings) if args.settings else None)
    if errors:
        for e in errors:
            print(f"error: settings: {e}", file=sys.stderr)
        return 1
    if settings["scan"]["method"] != "static+ai":
        print("The AI review is off (scan.method is static): no code reviews.")
        return 0
    limit = args.max if args.max is not None else settings["scan"]["per_run"]
    written = code_reviews.review(db_root, library, settings, limit)
    print(f"{len(written)} code reviews written to {db_root / 'compat-code-reviews.json'}")
    return 0


def cmd_nexus_review(args) -> int:
    """Queues newly downloaded mods and runs the AI review on the next few (docs/maintainers/NEXUS.md)."""
    library = Path(args.library) if args.library else mod_review.default_library()
    if args.list:
        doc = mod_review.listing(library, args.limit)
        if args.json:
            print(json.dumps(doc, indent=1))
        else:
            if doc.get("error"):
                print(doc["error"])
            for v in doc["items"]:
                print(f"{v.get('status', ''):<8} {v['name']} {v.get('version', '')} (mod {v['mod']}, file {v['file']}): "
                      f"{v.get('result') or v.get('error') or ''}")
        return 0
    if not library or not (library / "index.json").is_file():
        print("error: no Nexus library: pass it, or run nexus-mods.ps1 -Library <folder> once", file=sys.stderr)
        return 1
    settings, errors, _ = mod_review.load(Path(args.settings) if args.settings else None)
    if errors:
        for e in errors:
            print(f"error: settings: {e}", file=sys.stderr)
        return 1
    if settings["scan"]["method"] != "static+ai" and not args.mod:
        print("The AI review is off (scan.method is static): nothing to do. To turn it on, in the Command Center "
              "open Mods > Settings and AI review and press \"Turn on the AI review\" (or set Scan method, in the "
              "Scanning card, to \"Static scan, then an AI review of the gaps\" and press Save). In a terminal: "
              "`python -m cdal_tools nexus settings --set scan.method=static+ai`.")
        return 0
    missing = [] if args.queue_only else mod_review.missing_programs(settings)
    if missing:
        for m in missing:
            print(f"error: {m}", file=sys.stderr)
        print("Nothing was reviewed and the queue is unchanged.", file=sys.stderr)
        return 1
    db = _db(args)
    out = compat.opt_outs(db)
    opted = lambda c: compat.opted_out({"nexus_id": c["mod"], "author": c.get("author"),  # noqa: E731
                                        "uploader": c.get("uploader")}, out)
    repo = Path(args.repo) if args.repo else REPO
    done = mod_review.run_reviews(library, repo, Path(args.image) if args.image else None, settings, args.github_repo,
                                  only=args.mod or None, limit=args.max, push=not args.no_push,
                                  queue_only=args.queue_only, opt_out=opted, retry_failed=args.retry_failed,
                                  excluded=lambda c: nexus.by_author(c, compat.excluded_authors(db)))
    failed = [d for d in done if d["status"] == "failed"]
    print(f"reviewed {len(done)}, {len(failed)} failed; reports in {library / 'reviews'}")
    return 1 if failed else 0


def cmd_nexus_patch_report(args) -> int:
    try:
        before, after = (json.loads(Path(p).read_text(encoding="utf-8")) for p in (args.before, args.after))
    except (OSError, ValueError) as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    rep = nexus.patch_report(before, after, args.top)
    text = nexus.patch_report_markdown(rep)
    if args.out:
        Path(args.out).write_text(text, encoding="utf-8", newline="\n")
    if args.json:
        Path(args.json).write_text(json.dumps(rep, indent=1) + "\n", encoding="utf-8", newline="\n")
    if args.public:
        doc = compat.public_patch(rep, _db(args))
        (Path(args.db) / compat.PATCH_FILE).write_text(json.dumps(doc, indent=1, ensure_ascii=False) + "\n",
                                                       encoding="utf-8", newline="\n")
    print(text)
    return 0


def cmd_request_import(args) -> int:
    db = _db(args)
    if args.request.endswith(".md"):
        print("error: pass request.json (copy it out of the issue's request.json block)", file=sys.stderr)
        return 1
    req = json.loads(Path(args.request).read_text(encoding="utf-8-sig"))
    names = dict(n.split("=", 1) for n in args.name)
    try:
        written = request.import_request(db, req, args.into, names)
    except ValueError as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    for w in written:
        print(f"  added {w['id']:>6} {w['name']:<48} {w['kind']:<8} {w['rva']}")
    sourcedb.write_lock(_db(args))
    db = _db(args)
    if _fail_on_errors(db):
        return 1
    for p, text in _generated(db, args).items():
        p.write_text(text, encoding="utf-8", newline="\n")
    unnamed = [w for w in written if w["name"].startswith("Unnamed::")]
    print(f"added {len(written)} ids to db/symbols/{args.into}; ids.lock.json and headers updated")
    if unnamed:
        print("next: rename the Unnamed:: entries and fill in their descriptions before merging "
              "(names are permanent once released), then run `cdal gen`")
    return 0


def _slug(name: str) -> str:
    return mods.slug(name)


def _read_text_arg(value: str) -> str:
    """--from-code and --from-issue take the text, a file holding it, or - for standard input."""
    if value == "-":
        return sys.stdin.read(mods.INPUT_LIMIT + 1)
    path = Path(value)
    if len(value) < 260 and path.is_file():
        with path.open(encoding="utf-8-sig", errors="replace") as f:
            return f.read(mods.INPUT_LIMIT + 1)
    return value


def _enroll_report(args, db, mod, errors) -> None:
    """--report: what the intake workflow needs, as JSON: the key, the errors in plain words, and the status
    on every build."""
    if not args.report:
        return
    statuses = []
    if mod and not errors:
        symbols = db.by_name()
        for b in sorted(db.builds, key=lambda b: b.pe_timestamp):
            st = mods.status(mod, b.values.__contains__, symbols)
            statuses.append({"build": b.build, "game_version": b.meta.get("game_version", ""), **st})
    doc = {"ok": bool(mod) and not errors, "key": mod.key if mod else "", "name": mod.name if mod else "",
           "author": mod.author if mod else "", "errors": errors, "statuses": statuses}
    Path(args.report).write_text(json.dumps(doc, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")


def cmd_enroll(args) -> int:
    """Enroll C/C++ source, a Lua script.json, or explicit features, and show status per build."""
    db = _db(args)
    if args.from_code is not None or args.from_issue is not None:
        text = _read_text_arg(args.from_code if args.from_code is not None else args.from_issue)
        mod, errors = (mods.from_code if args.from_code is not None else mods.from_issue)(db, text)
        if mod and not errors and not mods.KEY_RE.match(mod.key):
            errors = ["the key must be 1-40 characters of a-z, 0-9 and -"]
        _enroll_report(args, db, mod, errors)
        for e in errors:
            print(f"error: {e}", file=sys.stderr)
        if errors:
            print("Nothing was written.", file=sys.stderr)
            return 1
        return _enroll_write(args, db, mod, mods.mods_dir(db) / f"{mod.key}.json")
    script = None
    if args.source:
        source = Path(args.source)
        manifest = source if source.name == "script.json" else source / "script.json"
        if manifest.is_file() or source.name == "script.json":
            try:
                script = mods.read_script(manifest)
            except (OSError, ValueError) as e:
                print(f"error: {manifest}: {e}", file=sys.stderr)
                return 1
            if args.feature:
                print("error: script.json supplies the required feature; edit needs_ids instead of using --feature",
                      file=sys.stderr)
                return 1
    name = args.name if args.name is not None else script["name"] if script else None
    key = args.key or _slug(name or "")
    path = mods.mods_dir(db) / f"{key}.json"
    old = mods.from_doc(key, json.loads(path.read_text(encoding="utf-8")), path.name) if path.exists() else None
    if not old and not name:
        print(f"error: {path} doesn't exist yet; give the mod's --name (and --author)", file=sys.stderr)
        return 2
    mod = old or mods.Mod(key, name, file=path.name)
    if script:
        mod.name = name
        if "author" in script:
            mod.author = script["author"]
        previous_packs = mod.script.get("packs") if isinstance(mod.script, dict) else None
        if previous_packs != script["packs"]:
            mod.pack = None  # old coverage counts no longer describe this dependency list
        mod.script = {k: script[k] for k in ("version", "needs_plugins", "packs")}
        # Refresh manifest dependencies, including a removed pack; explicit --pack still wins below.
        mod.site_pack = bool(script["packs"]) or mod.pack is not None
    for attr in ("name", "author", "nexus", "discord"):
        if getattr(args, attr) is not None:
            setattr(mod, attr, getattr(args, attr).strip())
    if args.site_pack:
        mod.site_pack = True
    if args.bsx_plugin is not None:
        mod.bsx_plugin = args.bsx_plugin
    if args.public_ids is not None:
        mod.public_ids = args.public_ids
    if args.pack:
        try:
            mod.pack = mods.pack_numbers(args.pack)
        except (pack.PackError, OSError, ValueError) as e:
            print(f"error: --pack: {e}", file=sys.stderr)
            return 1
        mod.site_pack = True
    if args.source:
        if script:
            lua_extra = mods.scan_lua_runtime_ids(args.source, db.by_name())
            ids_merged = list(dict.fromkeys([*script["needs_ids"], *lua_extra]))
            found, uses_pack, uses_pins = [mods.Feature("Script", ids_merged, core=True)], bool(script["packs"]), False
        else:
            found, uses_pack = mods.scan_source(db, args.source)
            uses_pins = mods.has_pinned_addresses(db, args.source)
            if args.bsx_plugin is None and mods.source_is_bsx_plugin(args.source):
                mod.bsx_plugin = True
        if not found:
            print(f"error: found no cdal::require({{...}}) call or CDAL_ID_ array in {args.source}; "
                  "list the features with --feature instead", file=sys.stderr)
            return 1
        # Keep names and core flags given earlier to a feature with the same IDs.
        before = {tuple(sorted(f.ids)): f for f in mod.features}
        for f in found:
            prev = before.get(tuple(sorted(f.ids)))
            if prev:
                f.name, f.core = prev.name, f.core or prev.core
        mod.features = found
        mod.site_pack |= uses_pack
        mod.pinned_addresses |= uses_pins
    if args.pinned_addresses is not None:
        mod.pinned_addresses = args.pinned_addresses
    for spec in args.feature or []:
        name, _, ids = spec.partition("=")
        feat = mods.Feature(name.strip(), [i.strip() for i in ids.split(",") if i.strip()])
        mod.features = [f for f in mod.features if f.name != feat.name] + [feat]
    for name in args.core or []:
        match = [f for f in mod.features if f.name == name]
        if not match:
            print(f"error: --core {name!r}: the mod has no feature with that name", file=sys.stderr)
            return 1
        match[0].core = True
    return _enroll_write(args, db, mod, path)


def _enroll_write(args, db, mod, path) -> int:
    """Check the mod, then print it (--print, --code) or write db/mods/<key>.json and regenerate mods.*."""
    text = json.dumps(mods.to_doc(mod), indent=2, ensure_ascii=False) + "\n"
    errors = mods.validate(db, [mod])
    for e in errors:
        print(f"error: {e}", file=sys.stderr)
    if args.print:
        sys.stdout.write(text)
        return 1 if errors else 0
    if args.code:
        if errors:
            return 1
        code = mods.to_code(db, mod)
        if len(code) > mods.CODE_LIMIT:
            print(f"error: the enrollment code is {len(code)} characters, more than the {mods.CODE_LIMIT} the Discord "
                  "form takes. Use --print and paste the file into the Enroll a mod form on GitHub instead.",
                  file=sys.stderr)
            return 1
        print(code)
        return 0
    if errors:
        print("Nothing was written. Fix the above and run it again.", file=sys.stderr)
        return 1
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8", newline="\n")
    print(f"wrote {path}")
    db = sourcedb.load(db.root)
    for p in catalog.write(db):
        print(f"wrote {p}")
    symbols = db.by_name()
    for f in mod.features:
        print(f"  feature {f.name!r}{' (core)' if f.core else ''}: {len(f.ids)} IDs")
    if mod.pack:
        print(f"  site pack: {mod.pack['sites']} addresses, {mod.pack['signed']} with a pattern")
    for b in sorted(db.builds, key=lambda b: b.pe_timestamp):
        st = mods.status(mod, b.values.__contains__, symbols)
        line = f"  {b.build}: {mods.STATUS_WORDS[st['status']]}"
        if st["off"]:
            line += " (" + "; ".join(f"{o['feature']} misses {', '.join(o['missing'])}" for o in st["off"]) + ")"
        print(line)
    return 0


def cmd_enrolled_pitfalls(args) -> int:
    """List pitfalls register entries tied to enrolled mods (docs/pitfalls/README.md)."""
    reg = Path(args.register) if args.register else None
    items = pitfalls.enrolled_pitfalls(Path(args.db), reg, include_fixed=args.include_fixed)
    if args.json:
        print(json.dumps(pitfalls.to_json_list(items), indent=2, ensure_ascii=False))
        return 0
    if not items:
        scope = "matching" if args.include_fixed else "active"
        print(f"No {scope} pitfalls tied to enrolled mods.")
        return 0
    print("\n".join(pitfalls.summary_lines(items, limit=len(items))).rstrip())
    return 0


def cmd_translations(args) -> int:
    """Check translation catalogs, or record that texts were translated again (docs/maintainers/TRANSLATING.md)."""
    from . import i18n
    if args.guide:
        path = Path(args.guide)
        text = path.read_text(encoding="utf-8")
        m = i18n.MD_HEADER.match(text)
        if not m:
            print(f"error: {path} must start with <!-- translated from <file> @ <hash> -->", file=sys.stderr)
            return 1
        english = i18n.markdown_source(path.parent.parent / m.group(1), m.group(2))
        ref = m.group(1) + (f"#{m.group(2)}" if m.group(2) else "")
        if english is None:
            print(f"error: {path} is translated from {ref}, which doesn't exist", file=sys.stderr)
            return 1
        stamped = f"<!-- translated from {ref} @ {i18n.source_hash(english)} -->\n"
        path.write_text(stamped + text[m.end():], encoding="utf-8", newline="\n")
        print(f"stamped {path}")
        return 0
    if not args.folder:
        print("error: give the catalog folder, or --guide <translated guide>", file=sys.stderr)
        return 2
    folder = Path(args.folder)
    if args.stamp:
        lang, *keys = args.stamp
        en = i18n.texts(i18n.read(folder / f"{i18n.SOURCE}.json"))
        path = folder / f"{lang}.json"
        doc = i18n.read(path)
        unknown = [k for k in keys if k not in en or k not in doc]
        if unknown or not keys:
            print(f"error: {lang}.json and {i18n.SOURCE}.json don't both have: {', '.join(unknown) or '(no keys given)'}",
                  file=sys.stderr)
            return 1
        meta = dict(doc.get(i18n.META, {}))
        meta.update({k: i18n.source_hash(en[k]) for k in keys})
        doc[i18n.META] = {k: meta[k] for k in en if k in meta}
        path.write_text(json.dumps(doc, ensure_ascii=False, indent=2) + "\n", encoding="utf-8", newline="\n")
        print(f"stamped {len(keys)} keys in {path}")
        return 0
    problems = i18n.problems(folder)
    for p in problems:
        print(p)
    if not problems:
        print(f"{folder}: {len(i18n.languages(folder))} languages, every text current")
    return 1 if problems else 0


def cmd_port_scan(args) -> int:
    db = _db(args)
    try:
        rep = port_scan.scan(db, args.source, vendor=args.all)
    except port_scan.EmptyDatabase as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    text = port_scan.to_markdown(rep, db)
    if args.out:
        Path(args.out).write_text(text, encoding="utf-8", newline="\n")
        print(f"wrote {args.out}")
    else:
        sys.stdout.write(text)
    if args.json:
        Path(args.json).write_text(port_scan.to_json(rep), encoding="utf-8", newline="\n")
        print(f"wrote {args.json}")
    return 0


RELEASE_LINK = re.compile(r"\]\((?![a-zA-Z][a-zA-Z0-9+.-]*:|#)([^)\s]+)\)")


def release_notes(changelog: str, version: str, repo_url: str | None = None) -> str:
    """The CHANGELOG.md section for `version` (a leading "v" is ignored), without its heading and without its
    "### For maintainers" part.

    With `repo_url`, relative links become links to the files at the release tag, because a release
    page on GitHub doesn't resolve paths relative to the repository."""
    want = version.removeprefix("v")
    lines, out, inside = changelog.splitlines(), [], False
    for line in lines:
        if line.startswith("## "):
            if inside:
                break
            inside = line[3:].split()[0].strip("[]") == want
            continue
        if inside:
            out.append(line)
    # Release pages are for players and authors: the maintainer's own notes stay in the work repository.
    text = publish.strip_maintainer_notes("\n".join(out) + "\n").strip()
    if not text:
        raise ValueError(f"CHANGELOG.md has no section for {want}")
    if repo_url:
        text = RELEASE_LINK.sub(lambda m: f"]({repo_url.rstrip('/')}/blob/v{want}/{m.group(1)})", text)
    return text + "\n"


def cmd_publish(args) -> int:
    token = os.environ.get(args.token_env) if args.token_env else None
    words = publish.private_words(os.environ.get(args.words_env)) if args.words_env else []
    try:
        if args.sha_for:
            print(publish.sha_for(Path(args.repo), args.to, args.sha_for, token=token))
            return 0
        if not words:
            print("note: no private word list given (--words-env), so that check is skipped", file=sys.stderr)
        if args.start:
            res = publish.start(Path(args.repo), args.to, source=args.source, version=__version__, words=words,
                                token=token, dry_run=args.dry_run)
        else:
            res = publish.sync(Path(args.repo), args.to, source=args.source, words=words, token=token,
                               dry_run=args.dry_run)
    except publish.PublishError as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    if res.copied:
        print(f"{len(res.copied)} commit(s) " + ("copied" if res.pushed else "would be copied (dry run)"))
    return 0


def cmd_take_pr(args) -> int:
    try:
        res = publish.take_pr(Path(args.repo), args.number, from_repo=args.from_repo, base=args.base,
                              branch=args.branch)
    except publish.PublishError as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    print(f"PR #{res.number}: {res.title}")
    print(f"Branch: {res.branch} ({res.commits} commit(s))")
    print(f"Primary author: {res.primary_author[0]} <{res.primary_author[1]}>")
    print("Co-authored-by trailers (keep when adding your own commits before squash-merge):")
    print(f"  Co-authored-by: {res.primary_author[0]} <{res.primary_author[1]}>")
    for name, email in res.coauthors:
        print(f"  Co-authored-by: {name} <{email}>")
    print("Next:")
    print(f"  git push -u origin {res.branch}")
    print("  gh pr create --base main --fill")
    print(f"  # After squash-merge + publish, close {args.from_repo}#{res.number} with the clean commit link,")
    print("  # and assign the Contributor role in Discord if you want to promote them.")
    return 0


def cmd_notes(args) -> int:
    tag = args.version.removeprefix("v")
    if tag != __version__:
        print(f"error: tag {args.version} does not match the tools version {__version__}", file=sys.stderr)
        return 1
    try:
        notes = release_notes(Path(args.changelog).read_text(encoding="utf-8"), tag, args.repo_url)
    except ValueError as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    if args.out:
        # A file, not a pipe: Windows consoles and PowerShell pipes don't carry UTF-8 (✅ in the changelog).
        Path(args.out).write_text(notes, encoding="utf-8")
    else:
        sys.stdout.reconfigure(encoding="utf-8")
        sys.stdout.write(notes)
    return 0


def cmd_pack_sign(args) -> int:
    try:
        spec = pack.load_spec(args.pack)
        img = pe.load_image(args.image)
        print(f"signing {len(spec.sites)} sites of pack {spec.name} on {spec.build}"
              + (f" ({len(spec.literals)} literals left out)" if spec.literals else ""))
        res = pack.sign(spec, img)
    except (pack.PackError, OSError) as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    pack.write_signed(spec, res)
    print(f"{len(res.values)}/{len(spec.sites)} signed, {len(res.failed)} failed; wrote {spec.root / 'db'}")
    return 1 if res.failed else 0


def cmd_pack_resolve(args) -> int:
    db_dir = Path(args.pack) / "db"
    try:
        img = pe.load_image(args.image)
        build = pack.build_name(db_dir, img, args.build)
        res = pack.resolve(db_dir, img)
    except (pack.PackError, OSError) as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    path = pack.write_resolved(db_dir, build, img, res)
    text = pack.report(db_dir, build, res)
    print(text)
    print(f"wrote {path}")
    if args.report:
        Path(args.report).write_text(text, encoding="utf-8", newline="\n")
        print(f"wrote {args.report}")
    lost = len(res.changed) + len(res.failed)
    return 1 if lost and args.strict else 0


def cmd_pack_update(args) -> int:
    """What tools/pack.ps1 runs: sign on the reference build, resolve on any other, then compile."""
    root = Path(args.pack)
    code = 0
    try:
        spec = pack.load_spec(root / "pack.json")
        img = pe.load_image(args.image)
        if (img.timestamp, img.size_of_image) == (spec.pe_timestamp, spec.size_of_image):
            print(f"This is the pack's reference build {spec.build}: writing a signature for each of its "
                  f"{len(spec.sites)} sites.")
            res = pack.sign(spec, img)
            pack.write_signed(spec, res)
            print(f"{len(res.values)}/{len(spec.sites)} signed, {len(res.failed)} failed")
            code = 1 if res.failed else 0
        else:
            db_dir = root / "db"
            if not (db_dir / "symbols" / "pack.json").exists():
                raise pack.PackError(f"the pack has no signatures yet: run this once on its reference build "
                                     f"{spec.build} first")
            build = pack.build_name(db_dir, img, args.build)
            res = pack.resolve(db_dir, img)
            pack.write_resolved(db_dir, build, img, res)
            text = pack.report(db_dir, build, res)
            print(text)
            reports = root / "reports"
            reports.mkdir(exist_ok=True)
            (reports / f"{build}.md").write_text(text, encoding="utf-8", newline="\n")
            print(f"wrote {reports / f'{build}.md'}")
            if args.rebase:
                backup, todos = pack.rebase(root, img, build, res, args.accept_changed)
                print(f"pack.json now has {build} as its reference build (the old one is {backup.name}).")
                if todos:
                    print(f"{todos} sites have a \"todo\": put their address in {build} as \"rva\", remove the "
                          "\"todo\" line, and run this again to sign them.")
                spec = pack.load_spec(root / "pack.json")
                res2 = pack.sign(spec, img)
                pack.write_signed(spec, res2)
                print(f"signed on {build}: {len(res2.values)}/{len(spec.sites)}")
                code = 1 if todos or len(res2.failed) > todos else 0
        out = Path(args.out) if args.out else root / "dist" / spec.name
        for p in pack.compile_pack(root / "db", spec.name, out):
            print(f"wrote {p}")
        print(f"wrote {pack.write_header(root, spec.name)}")
    except (pack.PackError, OSError) as e:
        print(f"error: {e}", file=sys.stderr)
        return 2
    return code


def cmd_pack_compile(args) -> int:
    root = Path(args.pack)
    try:
        name = pack.load_spec(root / "pack.json").name
        out = Path(args.out) if args.out else root / "dist" / name
        for p in pack.compile_pack(root / "db", name, out):
            print(f"wrote {p}")
        print(f"wrote {pack.write_header(root, name)}")
    except (pack.PackError, OSError) as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    return 0


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(prog="cdal", description="Crimson Desert Address Library tooling",
                                 fromfile_prefix_chars="@")  # "@file": one argument per line, for long mod lists
    ap.add_argument("--version", action="version", version=__version__)
    ap.add_argument("--db", default=str(REPO / "db"), help="source database folder (default: repo db/)")
    sub = ap.add_subparsers(dest="cmd", required=True)

    from .bsx_doctor import command as bsx_doctor
    p = sub.add_parser("bsx-doctor", help="check a BSX install, configuration and Lua approval hashes without running the game")
    p.add_argument("bin64", help="game bin64 folder (read-only)")
    p.set_defaults(fn=bsx_doctor)

    from .bsx_lab import command as bsx_lab_report
    p = sub.add_parser("bsx-lab-report", help="judge one automated BSX lab run (tools/bsx-lab.ps1) from the logs it collected")
    p.add_argument("run", help="the run folder bsx-lab.ps1 wrote")
    p.add_argument("--event", action="append", default=[], help="a game event that must be on (default: the run's own list)")
    p.set_defaults(fn=bsx_lab_report)

    from .bsx_doctor import command_approve as bsx_approve
    p = sub.add_parser("bsx-approve", help="show BSX Lua scripts that need approval and, after a yes, write their approval lines")
    p.add_argument("bin64", help="game bin64 folder")
    p.add_argument("scripts", nargs="*", help="script folder names under BSX/scripts")
    p.add_argument("--all", action="store_true", help="every script that needs approval")
    p.add_argument("--yes", action="store_true", help="approve without asking (automated test runs)")
    p.set_defaults(fn=bsx_approve)

    from .bsx_lua_tools import command_bytes as lua_bytes, command_check as lua_check, command_new as lua_new
    p = sub.add_parser("lua-new", help="create a BSX Lua script folder")
    p.add_argument("folder", help="new script folder; existing folders are never overwritten")
    p.add_argument("--template", choices=("hello", "hotkey", "status", "native", "rule", "panel"), default="hello")
    p.add_argument("--name", help="script display name")
    p.set_defaults(fn=lua_new)

    p = sub.add_parser("lua-check", help="check a BSX Lua script offline without running it")
    p.add_argument("folder", help="script folder")
    p.add_argument("--db", default=argparse.SUPPRESS, help="source database folder (default: repo db/)")
    p.add_argument("--json", action="store_true", help="print a machine-readable report")
    p.add_argument("--fix-ids", action="store_true",
                   help="add every ID the script's helper and cdal calls need to needs_ids in script.json")
    p.set_defaults(fn=lua_check)

    p = sub.add_parser("lua-bytes", help="compare the game bytes BSX Lua scripts expect (rule `expect` values) with a game exe or dump")
    p.add_argument("image", help="the game's exe or cdal-dump (read-only)")
    p.add_argument("folders", nargs="*", help="script folders (default: every bsx/lua/examples script)")
    p.add_argument("--build", help="the image's database build (default: found by PE timestamp and size)")
    p.add_argument("--previous-image", help="the previous build's exe or dump, to tell a break from an older build's alternative")
    p.add_argument("--db", default=argparse.SUPPRESS, help="source database folder (default: repo db/)")
    p.set_defaults(fn=lua_bytes)

    p = sub.add_parser("validate", help="check symbols, builds and the id lock")
    p.add_argument("--check-generated", action="store_true", help="also fail if generated headers are stale")
    p.add_argument("--include", default=str(REPO / "include" / "cdal"))
    p.add_argument("--image", help="an exe or dump of a build: fail if an ID labelled changed meaning or removed "
                                   "on it still has a signature that resolves there")
    p.add_argument("--build", help="with --image: the build it is (default: the one whose PE header matches)")
    p.set_defaults(fn=cmd_validate)

    p = sub.add_parser("gen", help="regenerate include/cdal/ids.hpp, ids.h and the docs/reference/ids.md catalog")
    p.add_argument("--include", default=str(REPO / "include" / "cdal"))
    p.set_defaults(fn=cmd_gen)

    p = sub.add_parser("site", help="write the static mod status page and status.json (no network access)")
    p.add_argument("-o", "--out", default=str(REPO / "build" / "site"), help="output folder (default: build/site/)")
    p.add_argument("--latest-game-version", help="known game version; newer than published CDAL data shows an update notice")
    p.add_argument("--patch-day", choices=site.PATCH_DAY_STATES,
                   help="with --latest-game-version: where patch day is for it, shown in the update notice")
    p.add_argument("--repairs-open", action="store_true",
                   help="preview a Wave 2 repair pull request open for the newest build (the repairs banner)")
    p.set_defaults(fn=cmd_site)

    p = sub.add_parser("site-flips", help="before publishing an export: which mods it turns broken, not updated or "
                                          "places not found on the same game build (exit 3: hold it for a person)")
    p.add_argument("before", help="the db folder of a checkout of the published records, with its docs/reference beside it")
    p.set_defaults(fn=cmd_site_flips)

    sub.add_parser("lock", help="record new ids in db/ids.lock.json").set_defaults(fn=cmd_lock)
    sub.add_parser("next-id", help="print the next free id").set_defaults(fn=cmd_next_id)

    p = sub.add_parser("compile", help="build runtime .cdal files")
    p.add_argument("-o", "--out", default=str(REPO / "dist" / "CDAL"))
    p.add_argument("--latest", type=int, metavar="N", help="only the N newest builds' files; default: all")
    p.add_argument("--shipped", action="store_const", dest="latest", const=sourcedb.SHIPPED_BUILDS,
                   help=f"only the builds the player packages carry (the {sourcedb.SHIPPED_BUILDS} newest)")
    p.set_defaults(fn=cmd_compile)

    p = sub.add_parser("shipped-builds", help="print the builds the player packages carry, newest first")
    p.set_defaults(fn=cmd_shipped_builds)

    p = sub.add_parser("fingerprint", help="print the PE fingerprint of an exe or dump")
    p.add_argument("image")
    p.set_defaults(fn=cmd_fingerprint)

    p = sub.add_parser("resolve", help="resolve every signature against an exe or cdal-dump image")
    p.add_argument("image")
    p.add_argument("--build", help="write db/builds/<BUILD>.json (e.g. 2.03.0)")
    p.add_argument("--steam-build-id")
    p.add_argument("--exe", help="the game's CrimsonDesert.exe on disk, when IMAGE is a dump: --build records its "
                                 "SHA-256, size and the game version from <game>/meta/0.paver (default: IMAGE when "
                                 "it is an .exe)")
    p.add_argument("--strict", action="store_true", help="exit 1 if any signature fails")
    p.add_argument("--report", help="write a Markdown summary against the previous build to this file")
    p.add_argument("--json-summary", help="write resolved/failed/lost counts as JSON to this file")
    p.add_argument("--release-held", metavar="IDS",
                   help="store values for these bsx_held IDs (comma-separated, or 'all') and take them off the list; "
                        "without it, held IDs keep no value")
    p.add_argument("--no-hooked", action="store_true",
                   help="don't look past another mod's hook jump: for a clean image (the exe on disk, a dump without "
                        "mods), where such a match could only be the wrong place; patch day passes it")
    p.add_argument("--match-meta", metavar="FILE",
                   help="write, for each ID, which signatures matched and where, as JSON (for cdal audit --match-meta)")
    p.add_argument("--python-only", action="store_true",
                   help="scan with the Python scanner even when cdal-resolve is built (or set CDAL_PYTHON_ONLY=1)")
    p.add_argument("--native-resolver", metavar="EXE",
                   help="the cdal-resolve to run (default: build/Release/cdal-resolve.exe, build/cdal-resolve or "
                        "tools/cdal-resolve.exe in the repository, whichever is there)")
    p.add_argument("--jobs", type=int, default=0,
                   help="Python scanner only: worker processes (default: 1, with an index of the code, when numpy is "
                        "installed; otherwise one per CPU core, less one)")
    p.add_argument("--progress-file", help="keep a JSON status of the resolve in this file (phase, counts, failures)")
    p.set_defaults(fn=cmd_resolve)

    p = sub.add_parser("suggest", help="suggest new signatures for IDs that broke on a new build")
    p.add_argument("image", help="the new build's exe or cdal-dump")
    p.add_argument("--previous-image", required=True, help="the previous build's exe or cdal-dump")
    p.add_argument("--build", help="the new build's name (default: the database's build for IMAGE)")
    p.add_argument("--previous", help="the previous build's name (default: the newest other build)")
    p.add_argument("--ids", help="comma-separated IDs (default: every ID the previous build had and this one hasn't)")
    p.add_argument("-o", "--out", help="write the Markdown section for the pull request to this file")
    p.add_argument("--json", help="write the suggestions as JSON to this file")
    p.add_argument("--no-functions", action="store_true",
                   help="only look for the old bytes, don't match functions between the builds")
    p.add_argument("-v", "--verbose", action="store_true")
    p.set_defaults(fn=cmd_suggest)

    p = sub.add_parser("migrate-signatures", help="move fragile str/rtti signatures to func_start and find_in_func, "
                       "checked on every dump (docs/maintainers/MAINTAINING.md)")
    p.add_argument("--dumps", default=str(REPO / "dumps"), help="folder with <build>.exe or <build>.cddump files")
    p.add_argument("--ids", help="comma-separated IDs (default: every candidate)")
    p.add_argument("--write", action="store_true", help="write the moved signatures to db/symbols")
    p.add_argument("--report", help="write what was moved, kept and why as JSON to this file")
    p.set_defaults(fn=cmd_migrate_signatures)

    p = sub.add_parser("patch-analyze", help="patch day in one process: resolve, audit, suggest repairs, add the safe ones "
                       "(--apply-safe), quarantine the rest (--quarantine) and write a tiered repair queue")
    p.add_argument("image", help="the new build's exe or cdal-dump")
    p.add_argument("--previous-image", required=True, help="the previous build's exe or cdal-dump")
    p.add_argument("--build", required=True, help="the new build's name, e.g. 1.0.0.3840")
    p.add_argument("--previous", help="the previous build's name (default: the newest other build)")
    p.add_argument("--apply-safe", action="store_true", help="add the safe suggestions to db/symbols, audit again and "
                   "revert (and quarantine) every one the audit has anything against; writes the build file")
    p.add_argument("--quarantine", action="store_true", help="move every ID still broken or flagged into the build's "
                   "quarantined list; writes the build file")
    p.add_argument("--defer-suggestions", action="store_true", help="suggest only for tier 0 and queue lower tiers "
                   "for Wave 2 without suggestions (all values are still audited)")
    p.add_argument("--queue-out", help="write the repair queue (repair-queue.json)")
    p.add_argument("--report-out", help="write a Markdown report")
    p.add_argument("--json", help="write everything (suggestions, audits, edits, queue) as JSON")
    p.add_argument("--no-hooked", action="store_true", help="don't look behind other mods' hooks")
    p.add_argument("--match-meta", help="`cdal resolve --match-meta` output for this image: take the build file's "
                   "values and this file instead of resolving every ID again")
    p.add_argument("--previous-match-meta", help="the same for the previous build's image, so the audit doesn't "
                   "re-resolve signatures there")
    p.add_argument("--write-bsx-checks", action="store_true", help="with --apply-safe or --quarantine: also write the "
                   "BSX checked IDs the last audit allows into the build file, as `cdal audit --write-bsx-checks`")
    p.set_defaults(fn=cmd_patch_analyze)

    from . import diff_query, patch_day
    patch_day.add_parser(sub)
    diff_query.add_parser(sub)

    p = sub.add_parser("audit", help="check a new build's values against the previous build's before publishing")
    p.add_argument("image", help="the new build's exe or cdal-dump")
    p.add_argument("--previous-image", help="the previous build's exe or cdal-dump (without it, only where each "
                                            "value lands is checked)")
    p.add_argument("--build", help="the new build's name (default: the database's build for IMAGE)")
    p.add_argument("--previous", help="the previous build's name (default: the newest other build)")
    p.add_argument("-o", "--out", help="write the Markdown section for the pull request to this file")
    p.add_argument("--json", help="write the result as JSON to this file")
    p.add_argument("--strict", action="store_true", help="exit 1 when anything needs a look")
    p.add_argument("--no-second-opinion", action="store_true",
                   help="don't check the values against matching the two builds' functions (needs numpy)")
    p.add_argument("--write-bsx-checks", action="store_true", help="write the compared, clean BSX contract IDs into the build data")
    p.add_argument("--no-layout", action="store_true",
                   help="don't check the struct offsets the descriptions give against the code on both builds")
    p.add_argument("--match-meta", metavar="FILE",
                   help="`cdal resolve --match-meta` output for IMAGE: which signatures found each value, for the "
                        "checks of slot signatures in changed vtables and of IDs that lost signatures")
    p.add_argument("--previous-match-meta", metavar="FILE",
                   help="the same for the previous build's image, so its signatures aren't resolved again")
    p.add_argument("--no-signature-checks", action="store_true",
                   help="skip those checks; without --match-meta they otherwise count as an incomplete audit")
    p.set_defaults(fn=cmd_audit)

    p = sub.add_parser("idcheck", help="check a build's IDs in the running game with CDAL.Probe "
                                       "(tools/id-check.ps1 runs it all)")
    isub = p.add_subparsers(dest="idcheck_cmd", required=True)
    q = isub.add_parser("plan", help="write plan.json and one probe-<n>.txt per game run, which hook each function "
                                     "and code ID and read each data ID, after checking offline that every hook is "
                                     "safe (needs capstone)")
    q.add_argument("image", help="the build's exe or cdal-dump (the database must have its values)")
    q.add_argument("-o", "--out", required=True, help="the folder to write them to")
    q.add_argument("--ids", help="only these IDs (comma-separated)")
    q.add_argument("--limit", type=int, default=2000, help="at most this many IDs (those repaired on this build go "
                                                          "first; default 2000)")
    q.add_argument("--per-run", type=int, default=450, help="hooks per game run (cdal.dll has 512 mid hook sites "
                                                           "per process; default 450)")
    q.add_argument("--delay", type=int, default=20, help="seconds the probe waits before hooking (default 20)")
    q.add_argument("--batch", type=int, default=50, help="hooks placed at a time (default 50)")
    q.add_argument("--every", type=int, default=5, help="seconds between readings of the data IDs (default 5)")
    q.set_defaults(fn=cmd_idcheck_plan)
    q = isub.add_parser("report", help="say for each ID what the game showed, from the probe's logs")
    q.add_argument("folder", help="the folder with plan.json and the runs' probe-<n>.log")
    q.add_argument("-o", "--out", help="the Markdown report (default: <folder>/report.md)")
    q.add_argument("--json", help="the JSON result (default: <folder>/report.json)")
    q.add_argument("--strict", action="store_true", help="exit 1 when any ID has a problem")
    q.set_defaults(fn=cmd_idcheck_report)

    p = sub.add_parser("disasm", help="print the instructions at an RVA of an exe or dump, naming CDAL IDs "
                                      "among the targets (read-only; needs capstone)")
    p.add_argument("image")
    p.add_argument("rva", help="the address as an RVA, e.g. 0x1A2B3C")
    p.add_argument("-n", "--count", type=int, default=40, help="instructions to print (default 40)")
    p.add_argument("--function", action="store_true",
                   help="start at the function around the RVA (from the exception table, else after the int3 padding before it)")
    p.set_defaults(fn=cmd_disasm)
    p = sub.add_parser("xrefs", help="print the code that calls, jumps to or reads/writes an RVA of an exe or "
                                     "dump, with the function each is in, and the vtable slots and other pointers to it "
                                     "(read-only; needs capstone and numpy)")
    p.add_argument("image")
    p.add_argument("rva", help="the address as an RVA, e.g. 0x1A2B3C")
    p.add_argument("--limit", type=int, default=200, help="print at most this many (default 200)")
    p.set_defaults(fn=cmd_xrefs)
    p = sub.add_parser("strings", help="search the strings the game's code uses, in ASCII, UTF-8, UTF-16LE and "
                                       "CP949 (Korean too), with the function, class and CDAL ID that use each "
                                       "(read-only; needs numpy)")
    p.add_argument("image")
    p.add_argument("text", nargs="*", help="words to look for, case-insensitive; Korean works as typed "
                                           "(none: every string)")
    p.add_argument("--korean", action="store_true", help="only strings with Korean text")
    p.add_argument("--encoding", action="append", choices=["ascii", "utf-8", "utf-16-le", "cp949"],
                   help="only this encoding (repeatable)")
    p.add_argument("--no-id", action="store_true", help="only strings no CDAL ID's function uses")
    p.add_argument("--limit", type=int, default=100, help="print at most this many (default 100)")
    p.add_argument("--json", help="also write every match as JSON to this file")
    p.add_argument("-q", "--quiet", action="store_true", help="print nothing (with --json)")
    p.set_defaults(fn=cmd_strings)
    p = sub.add_parser("discover", help="list what the game has that CDAL has no ID for, from the game's code "
                                        "alone: topics of its messages, named condition functions, classes, "
                                        "candidates (read-only; needs numpy)")
    p.add_argument("image")
    p.add_argument("-o", "--out", help="write the Markdown report to this file (default: print it)")
    p.add_argument("--json", help="also write the full result as JSON to this file")
    p.add_argument("--top", type=int, default=200, help="candidates to list (default 200)")
    p.set_defaults(fn=cmd_discover)
    p = sub.add_parser("lookup", help="print the database build for an exe or dump; exit 3 if it has none")
    p.add_argument("image")
    p.set_defaults(fn=cmd_lookup)

    p = sub.add_parser("import-report", help="import CDAL.Resolver in-game reports (several: only values they all agree on)")
    p.add_argument("report", nargs="+", help="report-<timestamp>-<size>.json; give reports from different players "
                                             "to import only the values every one of them found")
    p.add_argument("--build", required=True)
    p.add_argument("--steam-build-id")
    p.set_defaults(fn=cmd_import_report)

    p = sub.add_parser("diff", help="compare two builds")
    p.add_argument("a")
    p.add_argument("b")
    p.set_defaults(fn=cmd_diff)

    p = sub.add_parser("inspect", help="print a compiled .cdal file")
    p.add_argument("file")
    p.set_defaults(fn=cmd_inspect)

    p = sub.add_parser("publish", help="copy the new commits on main to the clean repository")
    p.add_argument("--to", required=True, help="the clean repository: owner/name, a URL or a path")
    p.add_argument("--repo", default=str(REPO), help="the work clone (default: this repository)")
    p.add_argument("--source", default="origin/main", help="the branch to copy (default origin/main)")
    p.add_argument("--start", action="store_true", help="make the clean repository's first commit (it must be empty)")
    p.add_argument("--dry-run", action="store_true", help="check and list the commits, push nothing")
    p.add_argument("--sha-for", metavar="REV", help="print the clean commit that holds the files of this work commit")
    p.add_argument("--token-env", metavar="NAME", help="environment variable that holds the token for the clean repository")
    p.add_argument("--words-env", metavar="NAME", help="environment variable that holds the private word list (comma separated)")
    p.set_defaults(fn=cmd_publish)

    p = sub.add_parser("take-pr", help="apply an external pull request from the clean repository onto a branch with "
                                       "GitHub noreply authors")
    p.add_argument("number", type=int, help="pull request number on --from-repo")
    p.add_argument("--from-repo", default="cdal-dev/CDAL", help="public repository holding the pull request")
    p.add_argument("--repo", default=str(REPO), help="work repository clone (default: this repository)")
    p.add_argument("--base", default="origin/main", help="base ref for the new branch (default: origin/main)")
    p.add_argument("--branch", help="branch name (default: take-<number>)")
    p.set_defaults(fn=cmd_take_pr)

    p = sub.add_parser("notes", help="print the CHANGELOG.md section for a release tag")
    p.add_argument("version", help="the tag, e.g. v0.2.1; must match the tools version")
    p.add_argument("--changelog", default=str(REPO / "CHANGELOG.md"))
    p.add_argument("--repo-url", help="turn relative links into links to the files at the tag in this repository")
    p.add_argument("-o", "--out", help="write the notes to this file as UTF-8 instead of printing them")
    p.set_defaults(fn=cmd_notes)

    p = sub.add_parser("rtti", help="list every class with RTTI in an exe or cdal-dump image")
    p.add_argument("image")
    p.add_argument("--grep", help="only classes whose name contains this text (case-insensitive)")
    p.add_argument("--json", help="write the classes, vtables and bases to this JSON file")
    p.add_argument("--symbols", action="store_true",
                   help="print db/symbols entries with rtti signatures for the listed classes")
    p.set_defaults(fn=cmd_rtti)

    p = sub.add_parser("request", help="find the game addresses a mod uses and write a request for new ids")
    p.add_argument("--image", help="the game's bin64/CrimsonDesert.exe (or a cdal-dump)")
    p.add_argument("--mod", action="append", default=[], help="the mod's .asi/.dll; repeat for several files")
    p.add_argument("--collect", action="append", default=[], help="hooks-*.json from CDAL.Collector.asi; repeatable")
    p.add_argument("--name", help="the mod's name, as players know it")
    p.add_argument("--author", help="your name or GitHub login")
    p.add_argument("--describe", help="JSON {rva: {name, description}} to fill in the proposed entries")
    p.add_argument("--all-owners", action="store_true", help="keep every collected change, whoever made it")
    p.add_argument("--render", metavar="REQUEST_JSON",
                   help="skip the analysis: rewrite the outputs from this (edited) request.json")
    p.add_argument("-o", "--out", default="cdal-request", help="output folder (default: cdal-request)")
    p.set_defaults(fn=cmd_request)

    p = sub.add_parser("request-import", help="add the entries of an id request (request.json) to db/symbols")
    p.add_argument("request")
    p.add_argument("--into", default="requests.json", help="db/symbols file to add them to (default: requests.json)")
    p.add_argument("--name", action="append", default=[], metavar="RVA=Class::member",
                   help="name for the entry at RVA; repeatable")
    p.add_argument("--include", default=str(REPO / "include" / "cdal"))
    p.set_defaults(fn=cmd_request_import)

    p = sub.add_parser("pack", help="site packs: a mod's own game addresses, kept working across updates "
                                    "(docs/guides/PACKS.md)")
    psub = p.add_subparsers(dest="pack_cmd", required=True)
    q = psub.add_parser("sign", help="write a signature for every site in pack.json, from the reference build")
    q.add_argument("pack", help="the pack's pack.json")
    q.add_argument("--image", required=True, help="the game's CrimsonDesert.exe for the pack's reference build")
    q.set_defaults(fn=cmd_pack_sign)
    q = psub.add_parser("resolve", help="find every site of a signed pack in another game build")
    q.add_argument("pack", help="the pack's folder (the one with pack.json and db/)")
    q.add_argument("--image", required=True, help="the new game's CrimsonDesert.exe (or a cdal-dump)")
    q.add_argument("--build", help="name for the build, e.g. 2.04.0 (default: pe-<timestamp>)")
    q.add_argument("--report", help="also write the Markdown summary to this file")
    q.add_argument("--strict", action="store_true", help="exit 1 if any site was not found or changed")
    q.set_defaults(fn=cmd_pack_resolve)
    q = psub.add_parser("update", help="sign (on the reference build) or resolve (on any other), then compile")
    q.add_argument("pack", help="the pack's folder (the one with pack.json)")
    q.add_argument("--image", required=True, help="the game's CrimsonDesert.exe (or a cdal-dump)")
    q.add_argument("--build", help="name for a new build, e.g. 1.0.0.2990 (default: pe-<timestamp>)")
    q.add_argument("-o", "--out", help="output folder for the .cdal files (default: <pack>/dist/<name>)")
    q.add_argument("--rebase", action="store_true",
                   help="then make this build the pack's reference: pack.json gets the addresses found here, and "
                        "the ones not found get a \"todo\" to fix")
    q.add_argument("--accept-changed", action="store_true",
                   help="with --rebase: also take the address of sites whose function's code changed")
    q.set_defaults(fn=cmd_pack_update)
    q = psub.add_parser("compile", help="build the pack's .cdal files for the mod to ship")
    q.add_argument("pack", help="the pack's folder")
    q.add_argument("-o", "--out", help="output folder (default: <pack>/dist/<name>)")
    q.set_defaults(fn=cmd_pack_compile)

    p = sub.add_parser("port-scan", help="list what porting a mod's source to CDAL involves (no game files needed)")
    p.add_argument("source", help="the mod's source folder or one file")
    p.add_argument("-o", "--out", help="write the markdown report here instead of printing it")
    p.add_argument("--json", help="also write the findings as JSON")
    p.add_argument("--all", action="store_true", help="also scan bundled libraries (external/, minhook/, ...)")
    p.set_defaults(fn=cmd_port_scan)

    p = sub.add_parser("nexus", help="every Crimson Desert mod with an .asi or .dll on Nexus Mods, downloaded and "
                                     "scanned against CDAL (docs/maintainers/NEXUS.md)")
    nsub = p.add_subparsers(dest="nexus_cmd", required=True)
    q = nsub.add_parser("key", help="store your Nexus Mods API key in Windows Credential Manager")
    q.add_argument("--check", action="store_true", help="only check the stored key and print the account")
    q.add_argument("--remove", action="store_true", help="remove the stored key")
    q.set_defaults(fn=cmd_nexus_key)
    q = nsub.add_parser("sync", help="find new mods and files, download the ones with code, scan, write reports")
    q.add_argument("library", help="the folder that holds the mods, e.g. D:\\CDAL\\asi-mods")
    q.add_argument("--image", help="the game's bin64/CrimsonDesert.exe to scan against (no scan without it)")
    q.add_argument("--full", action="store_true", help="read every mod's file list again, not only changed mods")
    q.add_argument("--mod", type=int, action="append", default=[], help="only this mod id; repeatable")
    q.add_argument("--no-download", action="store_true", help="only list mods and what their files hold")
    q.add_argument("--offline", action="store_true", help="no Nexus at all: only scan and rewrite the reports")
    q.add_argument("--rescan", action="store_true", help="scan every file again, even unchanged ones")
    q.add_argument("--max-mods", type=int, help="check at most this many mods this run (for a first try); the "
                                                  "most-downloaded are checked first")
    q.add_argument("--top", type=int, help="download and scan only the N most-downloaded mods with game code or a "
                                           "Cheat Engine table (every mod is still listed)")
    q.add_argument("--author", action="append", default=[],
                   help="download only this author's mods (Nexus uploader or author name); repeatable. "
                        "Every mod's file list is still read, so AUTHORS.md stays complete")
    q.add_argument("--max-size-mb", type=float,
                   help="leave files bigger than this for a later run (they stay listed as wanted)")
    q.add_argument("--keep-archives", action="store_true",
                   help="keep each downloaded archive and everything in it (default: only code and small text files)")
    q.add_argument("--interval", type=float, default=1.0, help="seconds between API requests (default 1)")
    q.add_argument("--lean", action="store_true",
                   help="from now on keep only each mod's current files, and only .asi or loader-named DLL code (no "
                        "Cheat Engine tables); deletes the rest. Remembered by the library")
    q.add_argument("--no-lean", action="store_true", help="keep every version and Cheat Engine tables again")
    q.add_argument("--skip-author", action="append", default=[],
                   help="never download this author's mods (uploader or author name), such as your own; deletes what "
                        "is there. Repeatable, remembered by the library")
    q.add_argument("--no-skip-author", action="append", default=[], help="download this author's mods again")
    q.add_argument("--wait-min", type=float, default=60,
                   help="when another sync uses this library, wait this many minutes for it to end (default 60)")
    q.set_defaults(fn=cmd_nexus_sync)
    q = nsub.add_parser("export", help="write what each scanned mod uses into db/compat, for the repository "
                                       "(addresses and results only, never the mods)")
    q.add_argument("library", help="the folder that holds the mods, e.g. D:\\CDAL\\asi-mods")
    q.set_defaults(fn=cmd_nexus_export)
    q = nsub.add_parser("settings", help="show or change the mod watch settings (download, scan, AI review, "
                                         "findings); the Command Center edits the same file")
    q.add_argument("--file", help="the settings file (default: %%LOCALAPPDATA%%\\CDAL\\mod-watch-settings.json)")
    q.add_argument("--set", action="append", default=[], metavar="SECTION.KEY=VALUE",
                   help="change one setting, e.g. scan.method=static+ai; repeatable")
    q.add_argument("--set-file", help="replace the settings with this JSON file's (checked first)")
    q.add_argument("--reset", action="store_true", help="write the defaults")
    q.add_argument("--by", help="who changed them, kept in the file")
    q.add_argument("--json", action="store_true", help="print the settings, their schema and any errors as JSON")
    q.set_defaults(fn=cmd_nexus_settings)
    q = nsub.add_parser("review", help="queue newly downloaded mods and let an AI review the addresses they use that "
                                       "CDAL has no ID for (the mod watch runs it when scan.method is static+ai)")
    q.add_argument("library", nargs="?", help="the library folder (default: the one nexus-mods.ps1 remembers)")
    q.add_argument("--repo", help="the CDAL clone to make worktrees from (default: this checkout)")
    q.add_argument("--image", help="the game's bin64/CrimsonDesert.exe, for the agents' read-only checks")
    q.add_argument("--settings", help="the settings file (default: %%LOCALAPPDATA%%\\CDAL\\mod-watch-settings.json)")
    q.add_argument("--mod", type=int, action="append", default=[],
                   help="review this mod's current files now, even when they were reviewed or the review is off")
    q.add_argument("--max", type=int, help="review at most this many this run (default: scan.per_run)")
    q.add_argument("--queue-only", action="store_true", help="only add new files to the queue")
    q.add_argument("--retry-failed", action="store_true", help="queue the failed reviews again before this run")
    q.add_argument("--no-push", action="store_true", help="open no issue or pull request; keep a draft branch local")
    q.add_argument("--github-repo", help="where issues and draft pull requests go (default: the origin of --repo)")
    q.add_argument("--list", action="store_true", help="print the queue and the latest reviews")
    q.add_argument("--limit", type=int, default=50, help="with --list: at most this many")
    q.add_argument("--json", action="store_true", help="with --list: as JSON")
    q.set_defaults(fn=cmd_nexus_review)
    q = nsub.add_parser("code-reviews", help="let the AI review the code of mods with no game address found whose "
                                             "newest file has no review yet, into db/compat-code-reviews.json "
                                             "(the mod watch runs it before each Nexus mod list update)")
    q.add_argument("library", nargs="?", help="the library folder (default: the one nexus-mods.ps1 remembers)")
    q.add_argument("--settings", help="the settings file (default: %%LOCALAPPDATA%%\\CDAL\\mod-watch-settings.json)")
    q.add_argument("--max", type=int, help="review at most this many mods this run (default: scan.per_run)")
    q.add_argument("--list", action="store_true", help="only list the mods that wait for a review")
    q.set_defaults(fn=cmd_nexus_code_reviews)
    q = nsub.add_parser("patch-report", help="what a game patch did to the mods: compare the library's inventory.json "
                                             "from before the patch with the one after the rescan")
    q.add_argument("before", help="inventory.json kept from before the rescan")
    q.add_argument("after", help="inventory.json after the rescan")
    q.add_argument("--top", type=int, help="only the N most-downloaded mods with code")
    q.add_argument("-o", "--out", help="also write the Markdown report here")
    q.add_argument("--json", help="also write the report as JSON here")
    q.add_argument("--public", action="store_true",
                   help="also write db/nexus-patch.json: totals and the mods that got worse, by name and Nexus link, "
                        "without mods whose author opted out; the Discord bot reads its totals for #mod-status once merged")
    q.set_defaults(fn=cmd_nexus_patch_report)

    p = sub.add_parser("enroll", help="add a mod to the enrolled mods (db/mods/<key>.json) that the Discord "
                                      "status board tracks (docs/guides/ENROLL.md)")
    p.add_argument("--name", help="the mod's name as players know it")
    p.add_argument("--author", help="the author's name or handle, as on Nexus Mods")
    p.add_argument("--key", help="file name in db/mods without .json (default: from --name)")
    p.add_argument("--nexus", help="the mod's Nexus Mods page")
    p.add_argument("--discord", help="the author's Discord user ID, to be pinged when the mod's status changes")
    p.add_argument("--source", help="C/C++ source (each cdal::require({...}) is a feature), or a BSX Lua script "
                                   "folder containing script.json (all needs_ids form one core feature)")
    p.add_argument("--feature", action="append", metavar="NAME=ID,ID",
                   help="a feature and the IDs it needs, e.g. \"Fast travel=Travel::QueueCall1,SaveGame::LoadSlot\"")
    p.add_argument("--core", action="append", metavar="NAME",
                   help="a feature without which the mod is useless: when it is off, the mod counts as broken")
    p.add_argument("--site-pack", action="store_true", help="the mod also uses its own site pack (docs/guides/PACKS.md)")
    p.add_argument("--pinned-addresses", action=argparse.BooleanOptionalAction, default=None,
                   help="mark a hybrid mod that also keeps private build-pinned addresses outside CDAL and site packs")
    p.add_argument("--bsx-plugin", action=argparse.BooleanOptionalAction, default=None,
                   help="mark this mod as a native BSX plugin gated by bsx_checked on new game builds")
    p.add_argument("--public-ids", action=argparse.BooleanOptionalAction, default=None,
                   help="opt in to show this mod's name next to its declared IDs on the public ID Explorer (game-builds.html)")
    p.add_argument("--pack", metavar="FOLDER", help="the mod's signed site pack folder: adds how many addresses it "
                                                     "has and how many have a pattern to the coverage table")
    p.add_argument("--print", action="store_true", help="print the file instead of writing it")
    p.add_argument("--code", action="store_true",
                   help="print the one-line enrollment code for the Discord \"Enroll my mod\" form instead of writing")
    p.add_argument("--from-code", metavar="CODE", help="write db/mods/<key>.json from an enrollment code (the code, "
                                                       "a file holding it, or - for standard input)")
    p.add_argument("--from-issue", metavar="FILE", help="write db/mods/<key>.json from an Enroll a mod issue body "
                                                        "(an enrollment code or the file as JSON); - reads stdin")
    p.add_argument("--report", metavar="FILE", help="with --from-code or --from-issue: also write the result as "
                                                    "JSON (key, errors in plain words, status per build)")
    p.set_defaults(fn=cmd_enroll)

    p = sub.add_parser("enrolled-pitfalls", help="list pitfalls register entries tied to enrolled mods "
                                                 "(docs/pitfalls/README.md)")
    p.add_argument("--register", metavar="FILE", help="pitfalls register markdown file (default: docs/pitfalls/README.md)")
    p.add_argument("--include-fixed", action="store_true", help="include fixed entries in addition to active ones")
    p.add_argument("--json", action="store_true", help="print matching pitfalls as JSON")
    p.set_defaults(fn=cmd_enrolled_pitfalls)

    p = sub.add_parser("translations", help="check translation catalogs, or record re-translated texts "
                                            "(docs/maintainers/TRANSLATING.md)")
    p.add_argument("folder", nargs="?", help="a catalog folder, e.g. python/cdal_tools/site_locales")
    p.add_argument("--stamp", nargs="+", metavar="LANG KEY", help="record that LANG's KEYs are translated from "
                                                                  "today's English")
    p.add_argument("--guide", metavar="FILE", help="update the hash in a translated guide's first line")
    p.set_defaults(fn=cmd_translations)

    p = sub.add_parser("docs-check", help="fail when a pull request changes code without CHANGELOG.md and the "
                                          "guides that describe it (CONTRIBUTING.md)")
    p.add_argument("--base", default="origin/main", help="the branch or commit the pull request goes into")
    p.add_argument("--head", default="HEAD", help="the pull request's last commit")
    p.add_argument("--body", help="the pull request's description (default: the PR_BODY environment variable)")
    p.add_argument("--author", help="the pull request's author login (default: the PR_AUTHOR environment variable)")
    p.set_defaults(fn=cmd_docs_check)

    p = sub.add_parser("fixture", help="write the synthetic test image and databases")
    p.add_argument("out")
    p.set_defaults(fn=cmd_fixture)

    args = ap.parse_args(argv)
    return args.fn(args)
