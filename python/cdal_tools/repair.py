"""Patch day in one process: `cdal patch-analyze`.

On a new game build, `cdal resolve`, `cdal audit` and `cdal suggest` each loaded both executables, indexed
their functions and matched them again. `analyze` does it once (match.Shared) and runs the steps in order:

1. resolve every ID on the new build (the values and which signatures matched);
2. audit them against the previous build (PR 1's checks included: shifted vtable slots, dropped signatures);
3. suggest repairs for broken or flagged IDs (optionally just tier 0, deferring the others to the queue);
4. with `apply_safe`, add the suggestions that are safe (`safe()`) as each ID's first signature, resolve those
   IDs again, check that no two IDs share an address, and audit everything again: every auto-repaired ID that
   the second audit has anything against (a finding, a doubt of any confidence, a layout drift, a collision,
   or a signature that now disagrees) is reverted and quarantined. What the audit lists only because the second
   opinion backs it up (audit.corroborate(): `relaxed` findings and `layout_warnings`) is neither reverted nor
   quarantined;
5. with `quarantine`, every ID still broken or flagged goes into the build's `quarantined` list (no value, so
   the runtime reports it unavailable until a maintainer checks it);
6. a repair queue for the rest, by who is waiting for each ID: BSX and enrolled mods first (tier 0), then the
   IDs scanned Nexus mods use, most mods first (tier 1), then the rest (tier 2, research only).

The queue's tier 1 reads only the local `db/compat` records, and writes only how many mods use each ID.
"""

from __future__ import annotations

import copy
import json
import re
from dataclasses import asdict, dataclass, field
from pathlib import Path

from . import audit, pe, sourcedb
from .pattern import parse_ops, resolve_signature

AUTO_SOURCE = "cdal auto-repair, {build}"


def _quiet(_msg: str) -> None:
    pass


# --- Resolving -------------------------------------------------------------------------------------------

def resolve_symbol(sym: sourcedb.Symbol, img: pe.Image, funcs, allow_hooked: bool = True, results=None):
    """(value or None, why it failed, per-signature results), as `cdal resolve` decides: every signature that
    matches must agree, and the value must be in the right kind of place. `results`: the signatures already
    resolved (by scan.signature_results)."""
    if results is None:
        results = [resolve_signature(img, g.pattern, parse_ops(g.ops), g.index, allow_hooked=allow_hooked)
                   for g in sym.signatures]
    good = [r for r in results if r.ok]
    agree = len({r.value for r in good}) <= 1
    misplaced = audit.misplaced(img, funcs, sym.kind, good[0].value) if good and agree else None
    if good and agree and not misplaced:
        return good[0].value, "", results
    why = f"0x{good[0].value:X} {misplaced}" if misplaced else \
        "signatures disagree: " + ", ".join(f"0x{r.value:X}" for r in good) if good else \
        "; ".join(f"sig {i}: {r.error} ({r.matches} matches)" for i, r in enumerate(results)) or "no signatures"
    return None, why, results


def resolve_all(db: sourcedb.SourceDB, img: pe.Image, ids=None, allow_hooked: bool = True, funcs=None,
                native=None, log=_quiet):
    """values, failures (ID -> why) and `--match-meta` data for the active IDs with signatures (or `ids`).

    The signatures are scanned by cdal-resolve when it is built and the image was loaded from a file (native.py;
    `native` False or CDAL_PYTHON_ONLY=1 forces the Python scanner), else by scan.py in Python. Both give the
    same results."""
    from . import scan
    from .request import Functions

    funcs = funcs or Functions(img)
    values, failed, meta = {}, {}, {}
    syms = [s for s in sorted(db.symbols, key=lambda s: s.id)
            if not s.retired and s.signatures and (ids is None or s.id in ids)]
    by_id = scan.signature_results(db, img, img.path or None, syms, allow_hooked=allow_hooked, native=native,
                                   log=log)
    for s in syms:
        v, why, results = resolve_symbol(s, img, funcs, allow_hooked, results=by_id[s.id])
        meta[str(s.id)] = audit.match_entry(s, results)
        if v is None:
            failed[s.id] = why
        else:
            values[s.id] = v
    return values, failed, {"ids": meta}


def collapsed_ids(db: sourcedb.SourceDB, values: dict[int, int], prev: sourcedb.Build | None) -> dict[int, list[int]]:
    """Address IDs that resolved to one value although they differed on the previous build: ID -> the others."""
    if prev is None:
        return {}
    kinds = {s.id: s.kind for s in db.symbols}
    by_value: dict[int, list[int]] = {}
    for sid, v in values.items():
        if kinds.get(sid, "offset") != "offset":
            by_value.setdefault(v, []).append(sid)
    out = {}
    for group in by_value.values():
        if len({prev.values[i].value for i in group if i in prev.values}) > 1:
            for i in group:
                out[i] = [j for j in group if j != i]
    return out


# --- Which suggestions are safe ------------------------------------------------------------------------------

def pins_offset(pattern: str, ops: list[str]) -> bool:
    """Track fixed bytes at the cursor. A recipe that already fixes the value its own read
    extracts cannot detect a moved field, even when the fixed bytes come from a later check."""
    from .pattern import Pattern, is_rtti, is_str

    fixed = set()
    if not (is_rtti(pattern) or is_str(pattern)):
        fixed.update(i for i, t in enumerate(Pattern.parse(pattern).tokens) if t is not None)
    pos = 0
    for op in parse_ops(ops):
        if op.kind == "add":
            pos += op.a
        elif op.kind == "read":
            start = pos + op.a
            return all(i in fixed for i in range(start, start + op.width))
        elif op.kind == "readstore32":
            # The ModR/M byte selects no displacement, disp8 or disp32. Pinning
            # it prevents a base-only store from following a field that moves.
            return pos + op.a + 1 in fixed
        else:
            if op.kind != "expect":
                fixed.clear()
                pos = 0
            if op.kind in ("find_in_func", "expect"):
                fixed.update(pos + i for i, t in enumerate(op.tokens) if t is not None)
    return False


def safe(s) -> str | None:
    """Why suggestion `s` (suggest.Suggestion) may be added without a person looking first, or None.

    Only with a signature written and checked on the new build, and no collision (another ID has the value, or
    another suggestion gives it), and one of:
    - "same code": its bytes were found unchanged (`same-code`: the function's masked code is the same);
    - "exact body" / "protector rewrite": placed through its string's one use or its class's aligned vtable
      slot, and the function around it has the same masked code, or differs only by the protector's noise;
    - "high confidence": placed by the function matcher, a string or a vtable slot with high confidence, and,
      for a function, its old and new code at least 90% alike with sizes within 15% (a code site: the same
      instruction there, in a function at least 85% alike);
    - "sibling string" (Patch Day v2.2): its own string is gone, and another string only its function used, unique
      on both builds, placed it at high confidence in a function that is the same, a protector rewrite, or at
      least SIBLING_SIMILAR alike with sizes within SIBLING_SIZE_RATIO (a code site: the same instruction too);
    - "masked site" (Patch Day v2.2): a code site inside a high-confidence function pair, found exactly once with
      the displacements around it masked, in a function at least MASKED_SIMILAR alike with sizes within
      MASKED_SIZE_RATIO.
    Medium and low matches never are: on 1.0.0.3840 they held all 286 suggestions a person had to reject."""
    if not s.pattern or s.value is None or s.collision:
        return None
    if s.kind == "offset":
        if pins_offset(s.pattern, s.ops) or (getattr(s, "func_pattern", "") and pins_offset(s.func_pattern, s.func_ops)):
            return None  # PF-133: can silently match a different field now occupying the old position
    if s.status == "same-code":
        return "same code"
    if s.status != "matched":
        return None
    if s.how == "str-sibling":
        if s.confidence != "high" or not (s.exact_body or s.protector_same
                                          or (s.similar >= SIBLING_SIMILAR and s.size_ratio >= SIBLING_SIZE_RATIO)):
            return None
        if s.kind == "code" and not s.site_same:
            return None
        return "sibling string"
    if s.how == "masked":
        if s.kind != "code" or s.confidence != "high" or not s.site_same:
            return None
        if not (s.exact_body or s.protector_same or (s.similar >= MASKED_SIMILAR and s.size_ratio >= MASKED_SIZE_RATIO)):
            return None
        return "masked site"
    if s.how in ("str", "rtti") and s.exact_body:
        return "exact body"
    if s.how in ("str", "rtti") and s.protector_same:
        return "protector rewrite"
    if s.confidence != "high":
        return None
    if s.kind == "function" and not (s.exact_body or s.protector_same
                                     or (s.similar >= SIMILAR and s.size_ratio >= SIZE_RATIO)):
        return None  # sure of the place, but the function changed too much to take without a look
    if s.kind == "code" and not (s.site_same and (s.exact_body or s.protector_same or s.similar >= SIMILAR_CODE)):
        return None
    return "high confidence"


# How alike a high-confidence match's old and new function must be (masked instructions, sizes): the test the
# manual repair of 1.0.0.3840 used to keep 124 of 410 medium and low suggestions.
SIMILAR, SIZE_RATIO, SIMILAR_CODE = 0.90, 0.85, 0.85
# Patch Day v2.2: a sibling string is an anchor of its own, so a function that changed more is still taken; a
# masked site needs its function pair at high confidence and the function mostly the same.
SIBLING_SIMILAR, SIBLING_SIZE_RATIO = 0.75, 0.65
MASKED_SIMILAR, MASKED_SIZE_RATIO = 0.85, 0.80


# --- Editing db/symbols ------------------------------------------------------------------------------------

@dataclass
class Edit:
    """One auto-repaired ID: the signature put first, and old slot signatures moved to the aligned slot."""

    id: int
    name: str
    file: str
    value: int
    why: str                                   # safe()'s reason
    signature: dict
    slot_fixes: list[tuple[int, str, str]] = field(default_factory=list)  # (signature index, old op, new op)
    game_code_shifted: bool = False
    func_signature: dict | None = None         # suggest's second signature (func_start, find_in_func), put after it


def slot_fixes(sym: sourcedb.Symbol, value: int, img: pe.Image, shared) -> list[tuple[int, str, str]]:
    """The ID's own `rtti ... ptr` signatures that lead elsewhere on the new build, and that lead to `value` when
    their slot is the one the class's aligned vtables put it at (a mechanical fix, like moving 5168 from slot
    245 to 249 on 1.0.0.3840). Without one of these, a slot signature that kept pointing at the old slot would
    make the ID's signatures disagree."""
    from . import match
    from .suggest import _slot_signature, slot_value

    out = []
    for i, g in enumerate(sym.signatures):
        slot = _slot_signature(g)
        if slot is None or shared is None:
            continue
        cls, k, tail = slot
        if slot_value(shared.new_prog, cls, [str(o) for o in g.ops]) == value:
            continue
        sm = match.primary_slot_map(shared.old_prog, shared.new_prog, cls, shared.md).get(k)
        if sm is None or not sm.confident or sm.new == k:
            continue
        op = f"ptr {8 * sm.new:#x}"
        if slot_value(shared.new_prog, cls, [op] + tail) == value:
            out.append((i, str(g.ops[0]), op))
    return out


def guard(md, img: pe.Image, sig: dict, kind: str, value: int) -> dict:
    """`sig` with an `expect` of the first masked bytes at `value` added, when it reaches a function or code site
    through a call, a RIP operand or a vtable slot without checking what is there (audit._guarded). The audit's
    signature checks (PR 1) otherwise count such a lone signature as unchecked, and on 1.0.0.3840 they flagged
    most repairs found through a caller or a slot. Unchanged when it can't be checked."""
    from .pattern import Pattern
    from .request import _insn_tokens

    g = sourcedb.Signature(sig["pattern"], list(sig.get("ops", [])))
    if md is None or img is None or kind not in ("function", "code") or audit._guarded(g):
        return sig
    toks: list = []
    for insn in md.disasm(img.data[value:value + 64], value):
        toks += _insn_tokens(insn)
        if sum(x is not None for x in toks) >= audit.GUARD_FIXED_BYTES or insn.mnemonic in ("ret", "int3", "jmp"):
            break
    while toks and toks[-1] is None:
        toks.pop()
    if sum(x is not None for x in toks) < audit.GUARD_FIXED_BYTES or toks[0] is None:
        return sig
    ops = list(sig.get("ops", [])) + [f"expect {Pattern(tuple(toks))}"]
    r = resolve_signature(img, sig["pattern"], parse_ops(ops))
    return {**sig, "ops": ops} if r.ok and r.value == value else sig


def _edited(sym_doc: dict, e: Edit, build: str) -> dict:
    d = copy.deepcopy(sym_doc)
    sigs = d.setdefault("signatures", [])
    for i, before, after in e.slot_fixes:
        g = sigs[i]
        g["ops"] = [after] + list(g.get("ops", []))[1:]
        g["source"] = (g.get("source", "") + f"; slot moved by cdal auto-repair on {build} ({before} -> {after})").lstrip("; ")
    added = [e.signature] + ([e.func_signature] if e.func_signature else [])
    sigs[0:0] = added
    gc = d.get("game_code")
    if isinstance(gc, dict) and isinstance(gc.get("signature"), int):
        # the game-code record names its signature by index: keep it on the same one
        gc["signature"] += len(added)
        e.game_code_shifted = True
    return d


def _symbol_text(sym: dict, indent: str) -> str:
    """One symbol as the database files write it: indent 2, a `game_code` record on one line."""
    text = json.dumps(sym, indent=2, ensure_ascii=False)
    gc = sym.get("game_code")
    if isinstance(gc, dict):
        lines = text.split("\n")
        start = next(i for i, x in enumerate(lines) if x.startswith('  "game_code": {'))
        end = next(i for i in range(start, len(lines)) if lines[i] in ("  }", "  },"))
        tail = "," if lines[end].endswith(",") else ""
        lines[start:end + 1] = ['  "game_code": ' + json.dumps(gc, ensure_ascii=False) + tail]
        text = "\n".join(lines)
    return "\n".join(indent + x if x else x for x in text.split("\n"))


def _replace_symbol(text: str, sid: int, sym: dict) -> str:
    """`text` (a db/symbols file) with symbol `sid` written anew and every other line as it was."""
    orig = json.loads(text)
    expected = [sym if s.get("id") == sid else s for s in orig["symbols"]]
    lines = text.split("\n")
    at = next((i for i, x in enumerate(lines) if re.fullmatch(rf'\s*"id": {sid},', x)), None)
    if at is not None:
        indent = re.match(r"\s*", lines[at]).group()[:-2]
        open_ = next((i for i in range(at - 1, -1, -1) if lines[i].strip() == "{"), None)
        close = next((i for i in range(at, len(lines)) if lines[i] in (indent + "}", indent + "},")), None)
        if open_ is not None and close is not None:
            tail = "," if lines[close].endswith(",") else ""
            new = lines[:open_] + (_symbol_text(sym, indent) + tail).split("\n") + lines[close + 1:]
            out = "\n".join(new)
            try:
                doc = json.loads(out)
            except json.JSONDecodeError:
                doc = None
            if doc == {**orig, "symbols": expected}:
                return out
    # A layout this can't edit line by line: the whole file as json.dumps writes it.
    orig["symbols"] = expected
    return json.dumps(orig, indent=2, ensure_ascii=False) + "\n"


def write_edits(db_root: Path, originals: dict[str, str], edits: list[Edit], build: str) -> None:
    """Writes each db/symbols file of `originals` (file name -> its text before any edit) with `edits` applied,
    so reverting an edit is writing the files again without it."""
    by_file: dict[str, list[Edit]] = {}
    for e in edits:
        by_file.setdefault(e.file, []).append(e)
    for name, text in originals.items():
        doc = json.loads(text)
        syms = {s["id"]: s for s in doc["symbols"]}
        for e in by_file.get(name, []):
            text = _replace_symbol(text, e.id, _edited(syms[e.id], e, build))
        (db_root / "symbols" / name).write_text(text, encoding="utf-8", newline="\n")


def apply_safe_repairs(db: sourcedb.SourceDB, items: list, new_build: str, new_img: pe.Image, shared=None,
                       originals: dict[str, str] | None = None, write: bool = True) -> tuple[list[Edit], dict[str, str]]:
    """Puts the signature of every safe suggestion (`safe()`) first in its ID's `signatures`, with the source
    "cdal auto-repair, <build>" (with suggest's second signature, for cdal.dll 0.8, after it), and moves the ID's
    slot signatures that now point at another slot (`slot_fixes`). A `game_code.signature` index is raised by the
    number of signatures put first, so it keeps naming the same signature;
    nothing else of the game-code record changes (its runs and tools are about that signature, not this one).
    Returns the edits and the files' texts before them (to revert with `write_edits`)."""
    by_id = db.by_id()
    files = {s.id: s.file for s in db.symbols}
    edits = []
    for s in items:
        why = safe(s)
        if why is None:
            continue
        sym = by_id[s.id]
        sig = guard(shared.md if shared is not None else None, new_img,
                    {"pattern": s.pattern, "ops": list(s.ops), "source": AUTO_SOURCE.format(build=new_build)},
                    s.kind, s.value)
        func_sig = ({"pattern": s.func_pattern, "ops": list(s.func_ops), "source": AUTO_SOURCE.format(build=new_build)}
                    if getattr(s, "func_pattern", "") else None)
        edits.append(Edit(s.id, s.name, files[s.id], s.value, why, sig, slot_fixes(sym, s.value, new_img, shared),
                          func_signature=func_sig))
    if originals is None:
        originals = {}
        for e in edits:
            if e.file not in originals:
                originals[e.file] = (db.root / "symbols" / e.file).read_text(encoding="utf-8")
    if write and edits:
        write_edits(db.root, originals, edits, new_build)
    return edits, originals


def labels_that_resolve(db: sourcedb.SourceDB, build: sourcedb.Build, img: pe.Image) -> dict[int, str]:
    """IDs `build` labels "changed meaning" or "removed" (sourcedb.quarantine_reason) while one of their signatures
    still resolves on `img`, that build's exe or dump, with why. Such a label is refused (`cdal validate --image`,
    the Auto-Repair AI's gate): on 1.0.0.3840, 74 Travel::QueueCall6 was labelled changed meaning while its old
    signature still found it through a tail jump."""
    by_id = db.by_id()
    out = {}
    for k, why in sorted((build.meta.get("quarantined") or {}).items(), key=lambda kv: int(kv[0])):
        label = sourcedb.quarantine_reason(why)
        sym = by_id.get(int(k))
        if label not in ("changed-meaning", "removed") or sym is None or sym.retired:
            continue
        for i, g in enumerate(sym.signatures):
            try:
                r = resolve_signature(img, g.pattern, parse_ops(g.ops), g.index, allow_hooked=False)
            except Exception:  # noqa: BLE001  (a signature that can't run says nothing)
                continue
            if r.ok:
                out[sym.id] = (f"ID {sym.id} is labelled {label.replace('-', ' ')}, but its signature {i} still "
                               f"resolves to 0x{r.value:X}: the label is refused")
                break
    return out


# --- The repair queue -------------------------------------------------------------------------------------

def bsx_names(db: sourcedb.SourceDB) -> set[str]:
    """IDs BSX needs (bsx_events.required_names) or its C++ and Lua sources name."""
    from . import bsx_events
    from .headergen import c_name, cpp_name

    names = set(bsx_events.required_names())
    bsx = Path(db.root).parent / "bsx"
    text = ""
    if bsx.is_dir():
        for p in bsx.rglob("*"):
            if p.suffix in (".cpp", ".hpp", ".h", ".c", ".inc", ".lua") and p.name != "ids.lua":
                try:
                    text += p.read_text(encoding="utf-8", errors="replace") + "\n"
                except OSError:
                    pass
    if text:
        used = set(re.findall(r"ids::([A-Za-z0-9_:]+)", text)) | set(re.findall(r"\b(CDAL_ID_[A-Za-z0-9_]+)", text))
        for s in db.symbols:
            if cpp_name(s.name) in used or c_name(s.name) in used:
                names.add(s.name)
    return names


def mod_counts(db: sourcedb.SourceDB) -> dict[str, int]:
    """How many scanned Nexus mods (db/compat, the ones that didn't opt out) use each ID, by name."""
    from . import compat

    out: dict[str, int] = {}
    outs = compat.opt_outs(db)
    for m in compat.load(db):
        if compat.opted_out(m, outs):
            continue
        for n in {i["name"] for i in compat._mod_ids(m) if isinstance(i, dict) and i.get("name")}:
            out[n] = out.get(n, 0) + 1
    return out


def enrolled_names(db: sourcedb.SourceDB) -> dict[str, list[str]]:
    """ID name -> the enrolled mods (db/mods) that use it."""
    from . import mods

    if db.root is None or not (Path(db.root) / "mods").is_dir():
        return {}
    out: dict[str, list[str]] = {}
    for m in mods.load(db):
        for n in m.ids():
            out.setdefault(n, []).append(m.name)
    return out


def enrolled_core_names(db: sourcedb.SourceDB) -> set[str]:
    """ID names used by core features of enrolled mods (db/mods)."""
    from . import mods

    if db.root is None or not (Path(db.root) / "mods").is_dir():
        return set()
    out: set[str] = set()
    for m in mods.load(db):
        for f in m.features:
            if f.core:
                out.update(f.ids)
    return out


def is_enrolled_entry(entry: dict) -> bool:
    """True when a repair queue entry is used by at least one enrolled mod."""
    if entry.get("enrolled_mods"):
        return True
    return any(isinstance(u, str) and u.startswith("enrolled:") for u in (entry.get("users") or ()))


def tier0_names(db: sourcedb.SourceDB) -> set[str]:
    """The IDs of `queue`'s tier 0, by name: what BSX needs (bsx_names, its PROTOTYPE_IDS included) and what an
    enrolled mod uses."""
    return bsx_names(db) | set(enrolled_names(db))


def queue(db: sourcedb.SourceDB, entries: dict[int, dict]) -> list[dict]:
    """`entries` (ID -> what is wrong) in the order to repair them, each with its `tier`. Inside tier 0,
    enrolled-mod IDs come first (core features first, then by enrolled mod count), ahead of BSX-only IDs."""
    by_id = db.by_id()
    bsx = bsx_names(db)
    enrolled = enrolled_names(db)
    core = enrolled_core_names(db)
    counts = mod_counts(db)
    out = []
    for sid, e in entries.items():
        name = by_id[sid].name
        emods = enrolled.get(name, [])
        users = [f"enrolled: {m}" for m in emods]
        if name in bsx:
            users.append("BSX")
        n = counts.get(name, 0)
        tier = 0 if users else 1 if n else 2
        row = {"id": sid, "name": name, "kind": by_id[sid].kind, "tier": tier, "users": users,
               "nexus_mods": n, **e}
        if emods:
            row["enrolled_mods"] = list(emods)
            if name in core:
                row["enrolled_core"] = True
        out.append(row)

    def _key(x: dict) -> tuple:
        tier = x["tier"]
        if tier == 0:
            rank = 0 if x.get("enrolled_core") else 1 if x.get("enrolled_mods") else 2
            return (0, rank, -len(x.get("enrolled_mods") or ()), x["id"])
        if tier == 1:
            return (1, 0, -x["nexus_mods"], x["id"])
        return (tier, 0, 0, x["id"])

    out.sort(key=_key)
    return out


# --- The whole run ------------------------------------------------------------------------------------------

@dataclass
class Analysis:
    build: str
    previous: str
    resolved: int = 0
    broken: list[int] = field(default_factory=list)          # had a value on the previous build, none now
    flagged: dict[int, list[str]] = field(default_factory=dict)  # the first audit's reasons
    deferred: list[int] = field(default_factory=list)  # tier 1/2 suggestions left to Wave 2
    audit_reused: bool = False
    suggestions: list = field(default_factory=list)          # suggest.Suggestion
    applied: list[Edit] = field(default_factory=list)        # kept after the second audit
    reverted: dict[int, str] = field(default_factory=dict)   # auto-repaired, then taken back: why
    quarantined: dict[int, str] = field(default_factory=dict)
    queue: list[dict] = field(default_factory=list)
    values: dict[int, int] = field(default_factory=dict)     # what the build file holds at the end
    first_audit: object = None
    second_audit: object = None
    wrote_build: bool = False
    bsx_checked: list[int] | None = None                     # with write_bsx_checks: what the build file got
    bsx_unchecked: list[str] | None = None
    bsx_checked_reason: str | None = None                    # auto-set offline bsx_checked when clean
    bsx_checked_blockers: list[str] = field(default_factory=list)
    carried: dict[int, str] = field(default_factory=dict)    # unavailable on the previous build, still no value
    adapters: dict[int, dict] = field(default_factory=dict)  # carried-forward contract adapters
    dropped_adapters: dict[int, str] = field(default_factory=dict)
    timings: list[dict] = field(default_factory=list, compare=False)

    def to_json(self) -> dict:
        def sug(s):
            d = asdict(s)
            d["safe"] = safe(s)
            for k in ("old_value", "value"):
                if d.get(k) is not None:
                    d[k] = f"0x{d[k]:X}"
            return d
        return {"build": self.build, "previous_build": self.previous, "resolved": self.resolved,
                "broken": self.broken, "flagged": {str(k): v for k, v in sorted(self.flagged.items())},
                "deferred_suggestions": self.deferred, "audit_reused": self.audit_reused,
                "timings": self.timings,
                "suggestions": [sug(s) for s in self.suggestions],
                "applied": [{"id": e.id, "name": e.name, "value": f"0x{e.value:X}", "why": e.why,
                             "signature": e.signature, "slot_fixes": e.slot_fixes,
                             "game_code_shifted": e.game_code_shifted} for e in self.applied],
                "reverted": {str(k): v for k, v in sorted(self.reverted.items())},
                "quarantined": {str(k): v for k, v in sorted(self.quarantined.items())},
                "carried_unavailable": {str(k): v for k, v in sorted(self.carried.items())},
                "adapters": {str(k): v for k, v in sorted(self.adapters.items())},
                "dropped_adapters": {str(k): v for k, v in sorted(self.dropped_adapters.items())},
                "queue": self.queue, "wrote_build": self.wrote_build,
                "bsx_checked_ids": self.bsx_checked, "bsx_unchecked": self.bsx_unchecked,
                "bsx_checked_reason": self.bsx_checked_reason, "bsx_checked_blockers": self.bsx_checked_blockers,
                "first_audit": self.first_audit.to_json() if self.first_audit else None,
                "second_audit": self.second_audit.to_json() if self.second_audit else None}


def _flags(res, collapsed: dict[int, list[int]]) -> dict[int, list[str]]:
    """Every ID an audit has anything against, and why, in words."""
    out: dict[int, list[str]] = {}
    for f in res.findings:
        out.setdefault(f.id, []).extend(f.why)
    for d in res.doubts:
        out.setdefault(d.id, []).append(f"the function matcher puts it at 0x{d.matched:X} ({d.confidence} confidence)")
    for d in res.layout:
        out.setdefault(d.id, []).append("its layout changed: " + d.evidence)
    for sid, others in collapsed.items():
        out.setdefault(sid, []).append(f"resolved to the same address as ID {', '.join(map(str, others))}")
    return out


def _blocking(res, collapsed: dict[int, list[int]]) -> set[int]:
    """The flagged IDs that block a build on their own: findings, high-confidence doubts, layout drift and
    shared addresses (a low or medium doubt is listed only)."""
    return ({f.id for f in res.findings} | {d.id for d in res.strong_doubts} | {d.id for d in res.layout}
            | set(collapsed))


INDEX_MIN = 64  # this many IDs to repair or more: index both builds' code and RTTI first, as `cdal suggest` does


def index_images(*imgs, log=print) -> bool:
    """Indexes each image's code (byteindex, with `index_gaps`) and RTTI (pattern.RttiIndex), so the many signatures that
    `suggest`, `apply_safe_repairs` and `guard` write and check, and the re-resolve of edited IDs, look up their
    rarest bytes instead of scanning the whole exe each time. Needs numpy; without it nothing changes. The
    results are the same either way (tests/test_scan.py); `unindex_images` frees them."""
    from . import byteindex
    from .pattern import use_rtti_index

    if byteindex.np is None:
        return False
    log("indexing both builds' code, the code outside .pdata's functions and RTTI")
    for img in imgs:
        ix = byteindex.use(img)
        if ix is not None:
            ix.index_gaps()  # each new signature is checked unique there too (about 750 MB per build)
        use_rtti_index(img)
    return True


def unindex_images(*imgs) -> None:
    from . import byteindex

    byteindex.clear()  # the indexes hold a GB or more
    for img in imgs:
        img.__dict__.pop("rtti_index", None)


def analyze(db_root: Path, new_img: pe.Image, old_img: pe.Image, build: str, previous: str | None = None,
            apply_safe: bool = False, quarantine: bool = False, allow_hooked: bool = True, log=print,
            shared=None, match_meta: dict | None = None, prev_match_meta: dict | None = None,
            write_bsx_checks: bool = False, defer_suggestions: bool = False) -> Analysis:
    """See `_analyze`. The indexes it builds before the repair suggestions stay until the end of the run and are
    always dropped here."""
    try:
        return _analyze(db_root, new_img, old_img, build, previous, apply_safe, quarantine, allow_hooked, log,
                        shared, match_meta, prev_match_meta, write_bsx_checks, defer_suggestions)
    finally:
        unindex_images(new_img, old_img)


def _analyze(db_root: Path, new_img: pe.Image, old_img: pe.Image, build: str, previous: str | None = None,
             apply_safe: bool = False, quarantine: bool = False, allow_hooked: bool = True, log=print,
             shared=None, match_meta: dict | None = None, prev_match_meta: dict | None = None,
             write_bsx_checks: bool = False, defer_suggestions: bool = False) -> Analysis:
    """The whole run (the module's docstring). With `match_meta` (`cdal resolve --match-meta`'s output for this
    image) and a build file for `build`, the build file's values and that file are used instead of resolving
    every ID again; patch day has just resolved them. `prev_match_meta`, the same for the previous build's image,
    saves the audit re-resolving signatures there. Each step's log line starts with the seconds since the start.
    After `apply_safe`, only the IDs whose signatures were edited are resolved again. With `write_bsx_checks`
    (patch day), the build file it writes also gets the BSX checked IDs the last audit allows, as `cdal audit
    --write-bsx-checks` would write them; writing the build file drops that list otherwise."""
    import time

    from . import match, suggest

    t0 = time.monotonic()
    plain = log
    log = lambda s: plain(f"[{time.monotonic() - t0:6.0f} s] {s}")
    phases = lambda s: log("  " + s) if not s.startswith("  ") else None  # an audit's steps, not its per-ID lines

    db = sourcedb.load(db_root)
    builds = {b.build: b for b in db.builds}
    prev = builds.get(previous) if previous else max((b for b in db.builds if b.build != build),
                                                     key=lambda b: b.pe_timestamp, default=None)
    if prev is None:
        raise SystemExit(f"error: no previous build {previous or ''} in the database".replace("  ", " "))
    if (old_img.timestamp, old_img.size_of_image) != (prev.pe_timestamp, prev.size_of_image):
        raise SystemExit(f"error: the previous image is not build {prev.build}")
    current = builds.get(build)
    if current is not None and (current.pe_timestamp, current.size_of_image) != (new_img.timestamp, new_img.size_of_image):
        raise SystemExit(f"error: db/builds/{build}.json belongs to a different executable (fingerprint mismatch)")
    held = set(current.meta.get("bsx_held", [])) if current else set()
    prev_adapters = sourcedb.carried_adapters(prev)
    unavailable = {int(k) for k in (current.meta.get("unavailable", {}) if current else {})}
    # What the game changed or removed on the build before stays so on this one (_write_build carries it over)
    # unless it resolves and passes the audits here.
    unavailable |= set(sourcedb.carried_unavailable(prev)) - held
    out = Analysis(build, prev.build)

    log(f"loading {prev.build} and {build}, and matching their functions")
    shared = shared or match.Shared.build(old_img, new_img, log=lambda s: log("  " + s))
    if match_meta is not None and current is not None:
        log(f"taking the values of db/builds/{current.file} and the given match data")
        values = {sid: v.value for sid, v in current.values.items()}
        meta = {"ids": dict(match_meta.get("ids", match_meta))}
    else:
        log(f"resolving every ID on {build}")
        values, failed, meta = resolve_all(db, new_img, allow_hooked=allow_hooked, funcs=shared.new_codemap,
                                           log=lambda s: log("  " + s))
    values = {k: v for k, v in values.items() if k not in held}
    out.resolved = len(values)
    live = {s.id for s in db.symbols if not s.retired and s.signatures}
    # an ID held for BSX, recorded as unavailable, or served by a previous adapter has no value on purpose
    out.broken = sorted(sid for sid in prev.values if sid in live and sid not in values and sid not in held
                        and sid not in unavailable and sid not in prev_adapters)
    log(f"{len(values)} resolved, {len(out.broken)} that {prev.build} had are broken")

    # The images are immutable bytes in this process. Keep a snapshot of the other audit inputs
    # (including the tier membership used by corroborate), so only unchanged evidence is reusable.
    def evidence():
        return (values.copy(), copy.deepcopy(meta), copy.deepcopy(prev_match_meta), tier0_names(db),
                *[(img.data, img.timestamp, img.size_of_image, copy.deepcopy(img.sections))
                  for img in (new_img, old_img)])

    def have_recipes(report):
        # Older reports omit digests, and a partial previous scan can still yield empty loss lists.
        # Neither is enough to reuse an audit, even when the new-image coverage check passed.
        entries = report.get("ids", report)
        return all(entries.get(str(s.id), {}).get("recipes") == audit.signature_digest(s)
                   for s in db.symbols if s.signatures and not s.retired)

    before = evidence() if apply_safe and prev_match_meta is not None else None
    def record(phase: str, started: float | None, status: str = "ran") -> None:
        timing = {"phase": phase, "status": status,
                  "seconds": round(time.monotonic() - started, 6) if started is not None else 0.0}
        out.timings.append(timing)
        log("timing " + json.dumps(timing))

    log("audit 1: the values against the previous build")
    started = time.monotonic()
    res1 = audit.audit(db, values, new_img, prev, old_img, log=phases, second_opinion=True, build=build,
                       match_meta=meta, signature_checks=True, shared=shared, prev_match_meta=prev_match_meta)
    record("first_audit", started)
    out.first_audit = res1
    if res1.incomplete and (apply_safe or quarantine):
        raise SystemExit("error: incomplete audit before repairs, nothing written: " + "; ".join(res1.incomplete))
    collapsed = collapsed_ids(db, values, prev)
    out.flagged = _flags(res1, collapsed)
    suspect = {sid for sid in _blocking(res1, collapsed) if sid in prev.values}
    log(f"audit 1 done: {len(out.flagged)} IDs flagged, {len(suspect)} of them blocking")

    enrolled = enrolled_names(db)
    core = enrolled_core_names(db)
    by_id = db.by_id()

    def _target_key(sid: int) -> tuple:
        name = by_id[sid].name
        emods = enrolled.get(name, [])
        rank = 0 if name in core else 1 if emods else 2
        return (rank, -len(emods), sid)

    targets = sorted(set(out.broken) | suspect, key=_target_key)
    enrolled_targets = [sid for sid in targets if by_id[sid].name in enrolled]
    if enrolled_targets:
        shown = ", ".join(
            f"{sid} {by_id[sid].name}" + (" [core]" if by_id[sid].name in core else "")
            for sid in enrolled_targets[:10]
        )
        more = f" (+{len(enrolled_targets) - 10} more)" if len(enrolled_targets) > 10 else ""
        log(f"enrolled-mod IDs broken or flagged ({len(enrolled_targets)}, prioritized first): {shown}{more}")
    trusted = {k: v for k, v in values.items() if k not in suspect}
    if defer_suggestions:
        top = tier0_names(db)
        out.deferred = [sid for sid in targets if by_id[sid].name not in top]
        targets = [sid for sid in targets if by_id[sid].name in top]
        log(f"deferring {len(out.deferred)} lower-tier suggestions to wave 2, keeping {len(targets)} tier 0 targets")
    # Preserve the cross-tier collision veto even when a lower-tier signature is deferred.
    # No checks against other proposals are needed when there is no address to auto-apply.
    collisions = ()
    if apply_safe and out.deferred and any(by_id[i].kind != "offset" for i in targets):
        collisions = tuple(i for i in out.deferred if by_id[i].kind != "offset")
    started = time.monotonic() if targets else None
    if len(targets) + len(collisions) >= INDEX_MIN:
        # On 1.0.0.3840 (1,428 targets) the unindexed writing and checking of signatures took most of an hour.
        index_images(new_img, old_img, log=log)
    out.suggestions = suggest.suggest(db, prev, old_img, new_img, build, targets, new_values=trusted,
                                      progress=lambda s: log("  " + s), shared=shared,
                                      collision_ids=collisions) if targets else []
    record("suggestions", started, "ran" if targets else "skipped")
    log(f"{sum(1 for s in out.suggestions if s.pattern)}/{len(targets)} with a suggested signature, "
        f"{sum(1 for s in out.suggestions if safe(s))} safe")

    final = dict(values)
    blocking_after = _blocking(res1, collapsed)
    if apply_safe:
        edits, originals = apply_safe_repairs(db, out.suggestions, build, new_img, shared)
        log(f"applied {len(edits)} safe repairs; resolving those {len(edits)} IDs again (only their signatures changed)")
        db2 = sourcedb.load(db_root)
        by_id2 = db2.by_id()
        reverted: dict[int, str] = {}
        for e in edits:
            v, why, results = resolve_symbol(by_id2[e.id], new_img, shared.new_codemap, allow_hooked)
            meta["ids"][str(e.id)] = audit.match_entry(by_id2[e.id], results)
            if v is None:
                reverted[e.id] = f"after the repair it doesn't resolve ({why})"
            elif v != e.value:
                reverted[e.id] = f"after the repair it resolves to 0x{v:X}, not the suggested 0x{e.value:X}"
            else:
                final[e.id] = v
        for sid in reverted:
            final.pop(sid, None)
        collapsed2 = collapsed_ids(db2, final, prev)
        coverage = res1.signature_coverage or {}
        if (not edits and before is not None and res1.compared and res1.matched and res1.layout_checked
                and res1.checked == len(final) and coverage.get("lost_backup") is not None
                and coverage.get("lost_proof") is not None and db2 == db and before == evidence()
                and have_recipes(meta) and have_recipes(prev_match_meta)):
            log("audit 2 skipped: no edits and all evidence unchanged, using the complete first audit")
            res2 = res1
            out.audit_reused = True
            record("second_audit", None, "reused")
        else:
            log("audit 2: everything again, with the repairs")
            started = time.monotonic()
            res2 = audit.audit(db2, final, new_img, prev, old_img, log=phases, second_opinion=True, build=build,
                               match_meta=meta, signature_checks=True, shared=shared, prev_match_meta=prev_match_meta)
            record("second_audit", started)
            out.second_audit = res2
        if res2.incomplete:
            write_edits(db_root, originals, [], build)
            raise SystemExit("error: incomplete audit after repairs, edits reverted: " + "; ".join(res2.incomplete))
        flags2 = _flags(res2, collapsed2)
        for e in edits:
            if e.id not in reverted and e.id in flags2:
                reverted[e.id] = "the audit after the repair: " + "; ".join(flags2[e.id])
        kept = [e for e in edits if e.id not in reverted]
        if reverted:
            write_edits(db_root, originals, kept, build)
            for sid in reverted:
                final.pop(sid, None)
        out.applied, out.reverted = kept, reverted
        out.flagged = {k: v for k, v in flags2.items() if k not in reverted}
        blocking_after = _blocking(res2, collapsed2) - set(reverted)
        if not out.audit_reused:
            log(f"audit 2 done: kept {len(kept)}, reverted {len(reverted)}")
        out.quarantined.update({sid: "auto-repair reverted: " + why for sid, why in reverted.items()})
    else:
        record("second_audit", None, "skipped")
    if quarantine:
        for sid in out.broken:
            if sid not in final and sid not in out.quarantined:
                out.quarantined[sid] = "no signature matches on this build"
        for sid in sorted(blocking_after):
            if sid not in out.quarantined and sid in final:
                out.quarantined[sid] = "flagged by the audit: " + "; ".join(out.flagged.get(sid, ["blocking"]))
    for sid in out.quarantined:
        final.pop(sid, None)
    # Wave 1 contract-adapter carry-forward: only when the target ID resolved cleanly with zero audit findings.
    carried_ad: dict[int, dict] = {}
    for sid, spec in prev_adapters.items():
        s = by_id.get(sid)
        if s is None or s.retired or sid in final or sid in held or sid in unavailable or sid in out.quarantined:
            continue
        tid = spec["target"]
        if tid in final and tid not in out.flagged and tid not in out.quarantined and tid not in blocking_after:
            carried_ad[sid] = {**spec, "checked": False}
        else:
            why = f"adapter target {tid} needs review on {build}"
            out.dropped_adapters[sid] = why
            out.quarantined[sid] = why
    out.adapters = carried_ad
    out.quarantined = {k: v for k, v in sorted(out.quarantined.items()) if k not in held and k not in unavailable}
    out.values = final
    out.carried = {k: v for k, v in sourcedb.carried_unavailable(prev).items() if k not in final and k not in held}
    if enrolled_targets:
        repaired_e = sum(1 for sid in enrolled_targets if sid in final and sid not in out.flagged)
        left_e = len(enrolled_targets) - repaired_e
        log(f"enrolled-mod IDs after auto-repair: {repaired_e} repaired/clear, {left_e} still quarantined or flagged")
    if apply_safe or quarantine:
        from .cli import _write_build

        if write_bsx_checks:
            from . import bsx_events

            last = out.second_audit or out.first_audit
            out.bsx_checked = bsx_events.checked_after_audit(db, final, prev, last)
            names = db.by_name()
            out.bsx_unchecked = [n for n in bsx_events.PROTOTYPE_IDS
                                 if n not in names or names[n].id not in out.bsx_checked]
            checked_set = set(out.bsx_checked)
            for sid, spec in carried_ad.items():
                if prev_adapters[sid].get("checked") and spec["target"] in checked_set:
                    spec["checked"] = True
            out.bsx_checked_reason, out.bsx_checked_blockers = bsx_events.offline_bsx_checked(
                db, final, prev, last, checked_ids=out.bsx_checked, held=held
            )
        path = _write_build(db, build, new_img.timestamp, new_img.size_of_image, final,
                            {"source": "cdal patch-analyze"}, replace=True, quarantined=out.quarantined,
                            previous=prev, adapters=carried_ad)
        out.wrote_build = True
        if write_bsx_checks:
            doc = json.loads(path.read_text(encoding="utf-8"))
            doc["checked_ids"] = out.bsx_checked
            wrote_auto_bsx = bsx_events.apply_offline_bsx_checked(doc, out.bsx_checked_reason)
            path.write_text(json.dumps(doc, indent=2) + "\n", encoding="utf-8")
            log(f"wrote {len(out.bsx_checked)} BSX checked IDs; {len(out.bsx_unchecked)} contracts held for review")
            if wrote_auto_bsx:
                log(f"set bsx_checked automatically: {out.bsx_checked_reason}")
            elif out.bsx_checked_blockers:
                log("bsx_checked left unset (in-game check needed): " + "; ".join(out.bsx_checked_blockers))

    # what still needs a person
    sug = {s.id: s for s in out.suggestions}
    need: dict[int, dict] = {}
    for sid in sorted(set(out.broken) | set(out.flagged) | set(out.quarantined)):
        if sid in final and sid not in out.flagged:
            continue  # repaired
        s = sug.get(sid)
        need[sid] = {"why": (["broken: no signature matches"] if sid in out.broken and sid not in final else [])
                     + out.flagged.get(sid, [])
                     # a reverted repair has no finding left, only its quarantine reason
                     or ([out.quarantined[sid]] if sid in out.quarantined else []),
                     "quarantined": sid in out.quarantined,
                     "old_value": f"0x{prev.values[sid].value:X}" if sid in prev.values else None,
                     "suggestion": None if s is None or s.value is None else
                     {"value": f"0x{s.value:X}", "status": s.status, "confidence": s.confidence, "how": s.how,
                      "pattern": s.pattern, "ops": s.ops, "collision": s.collision, "note": s.note}}
    for sid in out.deferred:
        if sid in need:
            need[sid]["suggestion_deferred"] = True
    out.queue = queue(db, need)
    return out


def markdown(a: Analysis) -> str:
    tiers = [sum(1 for q in a.queue if q["tier"] == t) for t in range(3)]
    last = a.second_audit or a.first_audit
    listed = (list(getattr(last, "relaxed", [])), list(getattr(last, "layout_warnings", []))) if last else ([], [])
    kept = len(listed[0]) + len(listed[1])
    out = [f"## Patch analysis: {a.previous} -> {a.build}", "",
           f"- {a.resolved} IDs resolved, {len(a.broken)} that {a.previous} had are broken",
           f"- {len(a.flagged)} flagged by the audit, {sum(1 for s in a.suggestions if s.pattern)} of "
           f"{len(a.suggestions)} repair suggestions with a signature, {sum(1 for s in a.suggestions if safe(s))} safe",
           f"- {len(a.applied)} auto-repaired and kept, {len(a.reverted)} reverted, {len(a.quarantined)} quarantined"
           + (f", {kept} kept because the second opinion backs them up" if kept else ""),
           f"- {len(a.carried)} still unavailable as on {a.previous} (changed meaning or removed there, no value here)"]
    if a.audit_reused:
        out.append("- Reused the complete first audit because no repairs changed its inputs.")
    if a.deferred:
        out.append(f"- Deferred {len(a.deferred)} tier 1 and 2 suggestions to Wave 2. All values were audited.")
    if a.adapters or a.dropped_adapters:
        out.append(f"- {len(a.adapters)} contract adapters carried forward, "
                   f"{len(a.dropped_adapters)} dropped to quarantined")
    out += [f"- repair queue: {tiers[0]} for BSX and enrolled mods (tier 0), {tiers[1]} used by scanned Nexus mods "
            f"(tier 1), {tiers[2]} research only (tier 2)", ""]
    out += audit.coverage_lines(getattr(last, "signature_coverage", None))
    if a.applied:
        out += ["### Auto-repaired", "", "| ID | Name | Value | Why it was safe |", "|---:|---|---|---|"]
        out += [f"| {e.id} | `{e.name}` | `0x{e.value:X}` | {e.why}"
                + (f"; slot signature moved ({', '.join(f'{b} -> {c}' for _, b, c in e.slot_fixes)})" if e.slot_fixes else "")
                + " |" for e in a.applied]
        out.append("")
    if a.reverted:
        out += ["### Reverted and quarantined", ""] + [f"- **{k}**: {v}" for k, v in sorted(a.reverted.items())] + [""]
    if a.dropped_adapters:
        out += ["### Dropped contract adapters", ""] + [
            f"- **{k}**: {v}" for k, v in sorted(a.dropped_adapters.items())] + [""]
    if kept:
        out += ["### Kept, backed up by the second opinion", "",
                f"{kept} IDs keep their value although one check would have quarantined "
                "them: the function matcher puts each at the same place with strong evidence and has no doubt "
                "(audit.corroborate()). Listed only.", "", "| ID | Name | Kind | What changed |", "|---:|---|---|---|"]
        out += [f"| {f.id} | `{f.name}` | {f.kind} | " + "; ".join(f.why).replace("|", "/") + " |" for f in listed[0]]
        out += [f"| {d.id} | `{d.name}` | {d.kind} | layout: " + d.evidence.replace("|", "/") + " |" for d in listed[1]]
        out.append("")
    if a.queue:
        out += ["### Repair queue", ""]
        tier0 = [q for q in a.queue if q["tier"] == 0]
        enrolled_t0 = sum(1 for q in tier0 if is_enrolled_entry(q))
        if enrolled_t0:
            out += [f"Tier 0 lists enrolled-mod IDs first ({enrolled_t0}, core features first), before BSX-only IDs "
                    f"({len(tier0) - enrolled_t0}).", ""]
        out += ["| Tier | ID | Name | Users | Nexus mods | Why | Suggestion |",
                "|---:|---:|---|---|---:|---|---|"]
        for q in a.queue:
            s = q["suggestion"]
            sug = f"`{s['value']}` {s['confidence'] or s['status']} ({s['how']})" if s else ("deferred" if q.get("suggestion_deferred") else "")
            why = "; ".join(q["why"]).replace("|", "/")
            out.append(f"| {q['tier']} | {q['id']} | `{q['name']}` | {', '.join(q['users'])} | {q['nexus_mods']} | "
                       f"{why} | {sug} |")
        out.append("")
    return "\n".join(out)
