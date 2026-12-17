"""Patch-day audit: checks a new build's values against the previous build's before anything publishes them.

A signature can match on a new build and still give the wrong address: a data ID that lands in code, a
function ID that lands inside another function, a code site whose function changed. Resolving alone can't
tell. The audit describes every value in both images (where it lands, the function around it, the masked
body of that function, the vtable's size and class) and reports each ID whose description changed, so a
person looks at it before it ships. It also reports changes to the exe's security flags (ASLR, DEP, CFG,
CET), which decide what hooks may do.

Two more lists come from docs/pitfalls/README.md (PF-001, PF-002): the struct offsets a description gives
that the new build's code no longer uses (`layout.py`), and which flagged IDs nobody has re-checked on the
new build yet. An ID counts as re-checked when its description, or the source of one of its signatures,
names the new build.

Three of those checks are listed only, not blocking, when the second opinion (match.py) backs the value up
(`corroborate()`, Patch Day v2.1): a vtable that changed size but kept its class and place, a slot signature whose
slot the class's aligned vtables keep in place, and an ID left with one signature that the function matcher puts at
the same place with strong evidence. So is a layout drift inside a function that no BSX or enrolled-mod user needs
and whose code the matcher matched with little change (`layout_warnings`).
"""

from __future__ import annotations

import bisect
import hashlib
import json
import struct
from dataclasses import dataclass, field

from . import pe, sourcedb
from .request import Functions, _insn_tokens

# OptionalHeader.DllCharacteristics bits, and the IMAGE_DLLCHARACTERISTICS_EX bits of the debug directory.
DLL_FLAGS = (("ASLR", 0x0040), ("high-entropy ASLR", 0x0020), ("DEP", 0x0100), ("CFG", 0x4000))
EX_FLAGS = (("CET", 0x01), ("CET strict mode", 0x02))
DEBUG_TYPE_EX_DLLCHARACTERISTICS = 20
MAX_SLOTS = 4096


def security_flags(img: pe.Image) -> dict[str, bool | None]:
    """The exe's exploit mitigations, from its PE headers. CET is None when the image has no debug entry
    for it (an exe built without /CETCOMPAT has none, so None reads as off)."""
    d = img.data
    lfanew = struct.unpack_from("<I", d, 0x3C)[0]
    opt = lfanew + 24
    chars = struct.unpack_from("<H", d, opt + 70)[0]
    out: dict[str, bool | None] = {name: bool(chars & bit) for name, bit in DLL_FLAGS}
    ex = None
    rva, size = struct.unpack_from("<II", d, opt + 112 + 6 * 8)  # data directory 6: debug
    if rva and img.contains(rva, size):
        for o in range(rva, rva + size - 27, 28):
            typ, n, at = struct.unpack_from("<III", d, o + 12)
            if typ == DEBUG_TYPE_EX_DLLCHARACTERISTICS and n >= 4 and img.contains(at, 4):
                ex = struct.unpack_from("<I", d, at)[0]
    for name, bit in EX_FLAGS:
        out[name] = None if ex is None else bool(ex & bit)
    return out


def _flag_text(v: bool | None) -> str:
    return "on" if v else "off"


def _section(img: pe.Image, rva: int) -> pe.Section | None:
    for s in img.sections:
        if s.rva <= rva < s.rva + s.size:
            return s
    return None


def misplaced(img: pe.Image, funcs: Functions, kind: str, value: int) -> str | None:
    """Why a value can't be right whatever the build: a function or code site outside the executable
    sections, or a global or vtable inside a function. None when neither. `resolve` refuses these."""
    if kind == "offset":
        return None
    s = _section(img, value)
    if kind in ("function", "code"):
        mask = img.scan_mask()
        if img.sections and not (s and (not mask or (s.characteristics & mask))):
            return f"lands outside the code sections ({s.name if s else 'no section'})"
        return None
    i = bisect.bisect_right(funcs.begins, value) - 1
    if i >= 0 and value < funcs.ends[i]:
        return f"a {kind} ID that lands in code, inside the function at 0x{funcs.primary[i]:X}"
    return None


@dataclass
class Finding:
    id: int
    name: str
    kind: str
    previous: int | None
    value: int
    why: list[str]                       # blocks auto-merge
    notes: list[str] = field(default_factory=list)  # listed only: the function around it changed
    rechecked: bool = False              # its description or a signature's source names the new build
    # The reasons in `why` that the second opinion backs up (corroborate()): when every reason is in here and the
    # matcher has no doubt about the ID, the finding is listed in `relaxed` instead of blocking.
    cleared: list[str] = field(default_factory=list)


@dataclass
class AuditResult:
    previous_build: str | None
    compared: bool                       # False: no previous image, so only where values land was checked
    checked: int = 0
    same: int = 0
    findings: list[Finding] = field(default_factory=list)
    changed_code: list[Finding] = field(default_factory=list)
    rewritten: list[Finding] = field(default_factory=list)  # changed only by protector noise (protector.py)
    inside_instruction: list[Finding] = field(default_factory=list)  # code IDs that land inside an instruction
    doubts: list = field(default_factory=list)  # match.Doubt: the function matcher puts a value elsewhere
    layout: list = field(default_factory=list)  # layout.Drift: struct offsets in a description the new code doesn't use
    # layout.Drift listed only: a function ID no BSX or enrolled-mod user needs, without contract offsets, whose code
    # the second opinion matched with little change (corroborate()).
    layout_warnings: list = field(default_factory=list)
    # Findings whose every reason the second opinion backs up (corroborate()): listed only, not blocking.
    relaxed: list[Finding] = field(default_factory=list)
    layout_checked: bool = False                # the layout check ran
    matched: bool = False                       # the second opinion ran
    security: dict[str, bool | None] = field(default_factory=dict)
    previous_security: dict[str, bool | None] | None = None
    note: str | None = None
    # Parts of the audit that were asked for and couldn't run (no numpy for the second opinion, no match
    # metadata for the signature checks). Each one blocks, so an audit that didn't finish can't pass.
    incomplete: list[str] = field(default_factory=list)
    signature_coverage: dict | None = None  # match data for stored IDs only, including offsets (PF-132)

    @property
    def security_changes(self) -> list[str]:
        if self.previous_security is None:
            return []
        return [f"{k}: {_flag_text(self.previous_security.get(k))} -> {_flag_text(v)}"
                for k, v in self.security.items() if bool(self.previous_security.get(k)) != bool(v)]

    @property
    def strong_doubts(self) -> list:
        """Doubts the matcher is sure of: they block auto-merge like a finding."""
        return [d for d in self.doubts if d.confidence == "high"]

    @property
    def blockers(self) -> int:
        return (len(self.findings) + len(self.security_changes) + (0 if self.compared else 1) + len(self.strong_doubts)
                + len(self.layout) + len(self.incomplete))

    @property
    def not_rechecked(self) -> list[Finding]:
        """Flagged IDs whose description and signatures don't name the new build: nobody has looked yet."""
        return [f for f in self.findings if not f.rechecked]

    def to_json(self) -> dict:
        return {"previous_build": self.previous_build, "compared": self.compared, "checked": self.checked,
                "same": self.same, "mismatches": len(self.findings), "security_changes": self.security_changes,
                "blockers": self.blockers, "note": self.note, "incomplete": self.incomplete, "security": self.security,
                "previous_security": self.previous_security, "signature_coverage": self.signature_coverage,
                "findings": [{"id": f.id, "name": f.name, "kind": f.kind,
                              "previous": None if f.previous is None else f"0x{f.previous:X}",
                              "value": f"0x{f.value:X}", "why": f.why, "notes": f.notes,
                              "rechecked": f.rechecked} for f in self.findings],
                "not_rechecked": [f.id for f in self.not_rechecked],
                "layout_checked": self.layout_checked,
                "layout": [{"id": d.id, "name": d.name, "kind": d.kind, "offsets": [f"0x{x:X}" for x in d.gone if x],
                            "evidence": d.evidence} for d in self.layout],
                "layout_warnings": [{"id": d.id, "name": d.name, "kind": d.kind,
                                     "offsets": [f"0x{x:X}" for x in d.gone if x], "evidence": d.evidence,
                                     "blocking": False} for d in self.layout_warnings],
                "relaxed": [{"id": f.id, "name": f.name, "kind": f.kind,
                             "previous": None if f.previous is None else f"0x{f.previous:X}",
                             "value": f"0x{f.value:X}", "why": f.why, "notes": f.notes} for f in self.relaxed],
                "changed_code": [{"id": f.id, "name": f.name, "kind": f.kind,
                                  "previous": None if f.previous is None else f"0x{f.previous:X}",
                                  "value": f"0x{f.value:X}", "notes": f.notes} for f in self.changed_code],
                "rewritten": [{"id": f.id, "name": f.name, "kind": f.kind,
                               "previous": None if f.previous is None else f"0x{f.previous:X}",
                               "value": f"0x{f.value:X}", "notes": f.notes} for f in self.rewritten],
                "inside_instruction": [f.id for f in self.inside_instruction],
                "second_opinion": self.matched,
                "doubts": [{"id": d.id, "name": d.name, "kind": d.kind, "value": f"0x{d.value:X}",
                            "matched": f"0x{d.matched:X}", "confidence": d.confidence, "evidence": d.evidence,
                            "blocks": d.confidence == "high"} for d in self.doubts]}


class _View:
    """One image, with what the audit needs to describe a value in it."""

    def __init__(self, img: pe.Image, md, funcs=None):
        from .pack import CodeMap

        self.img, self.md = img, md
        self.funcs = funcs if funcs is not None else CodeMap(img)
        # with a shared CodeMap (cdal patch-analyze), the masked bodies are kept on it for the second audit
        self.bodies: dict[int, tuple[int, str] | None] = self.funcs.__dict__.setdefault("audit_bodies", {})             if funcs is not None else {}

    def entry(self, start: int) -> int:
        """Where a function really starts: the target of its entry `jmp rel32` thunks (at most 4), else
        `start`. The protector moves many bodies behind such a thunk; the bytes after the thunk are noise."""
        for _ in range(4):
            d = self.img.data
            if not self.img.contains(start, 5) or d[start] != 0xE9:
                break
            target = start + 5 + struct.unpack_from("<i", d, start + 1)[0]
            if not self.img.contains(target, 1) or target == start:
                break
            start = target
        return start

    def range(self, start: int) -> tuple[int, int] | None:
        from .pack import _body

        return _body(self.funcs, self.img, start)

    def _pdata_start(self, rva: int) -> int | None:
        f = self.funcs
        i = bisect.bisect_right(f.begins, rva) - 1
        return f.begins[i] if i >= 0 and rva < f.ends[i] else None

    def body(self, start: int) -> tuple[int, str] | None:
        """(size, masked SHA-256) of the function that starts at `start`."""
        from .pack import _body, fingerprint

        if start not in self.bodies:
            b = _body(self.funcs, self.img, start)
            self.bodies[start] = (b[1] - b[0], fingerprint(self.md, self.img, *b)) if b else None
        return self.bodies[start]

    def instruction_at(self, start: int, at: int) -> tuple | None:
        """The masked bytes of the instruction that starts at `at`, decoding from the function start;
        None when no instruction starts there (`at` is inside one)."""
        b = self.body(start)
        end = start + (b[0] if b else 0)
        for insn in self.md.disasm(self.img.data[start:max(end, at + 15)], start):
            if insn.address == at:
                return tuple(_insn_tokens(insn))
            if insn.address > at:
                return None
        return None

    def slots(self, table: int) -> int:
        n = 0
        while n < MAX_SLOTS and self.funcs.is_code_pointer(table + 8 * n):
            n += 1
        return n

    def describe(self, kind: str, v: int) -> dict:
        """Facts about value `v` that stay the same when a patch only moved code and data around."""
        if kind == "offset":
            return {"value": f"0x{v:X}"}
        if not self.img.contains(v, 1):
            return {"place": "outside the image"}
        s = _section(self.img, v)
        facts: dict = {"section": s.name if s else None, "executable": bool(s and s.executable)}
        pstart = self._pdata_start(v)
        if kind in ("data", "vtable"):
            facts["in a function"] = pstart is not None
            if kind == "vtable":
                facts["slots"] = self.slots(v)
                facts["class"] = self.funcs.rtti_name(v)
            return facts
        if kind == "function":
            facts["function start"] = pstart is None or pstart == v
            b = self.body(self.entry(v))
            facts["body size"] = b[0] if b else None
            facts["body"] = b[1] if b else None
            # A tiny body (`mov al, 1; ret`, `ret 0`) that many vtable slots share: where a slot signature lands
            # when the vtable grew and the ID's function moved to another slot (PF-072, 5168 on 1.0.0.3840).
            facts["stub"] = bool(b) and b[0] <= STUB_BYTES
            return facts
        # code: a site inside a function
        start = self.funcs.containing(v)
        facts["offset in function"] = None if start is None else v - start
        if start is not None:
            b = self.body(start)
            facts["body size"] = b[0] if b else None
            facts["body"] = b[1] if b else None
            insn = self.instruction_at(start, v)
            facts["instruction"] = insn
        return facts


def _hex(x) -> str:
    return f"0x{x:X}" if isinstance(x, int) and not isinstance(x, bool) else str(x)


# Facts that change whenever the function around a value changed. On the protected game they change on
# every patch for a dozen functions whose code is rewritten each build, so they are listed, not blockers.
NOTE_KEYS = ("body", "body size", "offset in function")

# Where a value lands first, then the code around it. The section's name is only for messages: the game's
# protector gives its sections new names on every build (.text1, .impdata, .tls$ for the same code).
ORDER = ("place", "executable", "in a function", "function start", "stub", "offset in function", "instruction",
         "body", "body size", "slots", "class", "value")
STUB_BYTES = 8


def _differences(old: dict, new: dict, keys) -> list[str]:
    out = []
    for k in sorted(set(old) | set(new), key=lambda k: ORDER.index(k) if k in ORDER else len(ORDER)):
        a, b = old.get(k), new.get(k)
        if a == b or k == "section" or (k in NOTE_KEYS) != (keys is NOTE_KEYS):
            continue
        if k == "body":
            out.append("the function's code changed (masked body differs)")
        elif k == "instruction":
            out.append("no instruction starts here any more" if b is None else "the instruction here changed")
        elif k == "function start":
            out.append("no longer the start of a function" if not b else "now the start of a function")
        elif k == "in a function":
            out.append("now lands inside a function" if b else "no longer inside a function")
        elif k == "stub":
            if a is None or b is None:
                continue  # an older facts record without it
            out.append(f"now a stub of at most {STUB_BYTES} bytes (a moved vtable slot?)" if b
                       else "no longer a stub")
        elif k == "executable":
            out.append("now in an executable section" if b else "no longer in an executable section")
        elif k == "body size":
            out.append(f"function size {_hex(a)} -> {_hex(b)}")
        else:
            out.append(f"{k}: {_hex(a)} -> {_hex(b)}")
    return out


def _absolute(facts: dict, kind: str) -> list[str]:
    """What's wrong with a value that has no previous value to compare with."""
    out = []
    if facts.get("place"):
        out.append(facts["place"])
    if kind in ("data", "vtable"):
        if facts.get("executable"):
            out.append(f"a {kind} ID in an executable section ({facts.get('section')})")
        if facts.get("in a function"):
            out.append(f"a {kind} ID inside a function")
        if kind == "vtable" and not facts.get("slots"):
            out.append("its first slot is not a pointer to code")
    elif kind in ("function", "code"):
        if not facts.get("executable"):
            out.append(f"outside the code sections ({facts.get('section')})")
        if kind == "function" and not facts.get("function start"):
            out.append("not the start of a function")
        if kind == "code" and "instruction" in facts and facts["instruction"] is None:
            out.append("not the start of an instruction")
    return out


# A code ID whose description says this points into an instruction on purpose (a byte patch on an operand)
# and isn't listed as inside an instruction.
INSIDE_ON_PURPOSE = "inside an instruction on purpose"


def rechecked(sym, build: str) -> bool:
    """Someone re-read this ID on `build`: its `rechecked_builds` lists it, or else its description or the source of
    one of its signatures names it."""
    from .layout import names_build

    if build in (getattr(sym, "rechecked_builds", None) or []):
        return True
    return names_build(" ".join([sym.description or ""] + [g.source or "" for g in sym.signatures]), build)


def offset_collisions(ids, values, prev) -> dict[int, str]:
    """Two formerly distinct members of the same type now read the same offset (PF-133).
    Offset IDs also describe constants and unions, so preserve aliases that already existed."""
    groups = {}
    for sid, value in values.items():
        sym = ids.get(sid)
        if not sym or sym.kind != "offset" or sid not in prev.values:
            continue
        owner = sym.name.rpartition("::")[0]
        if owner:
            groups.setdefault((owner, value), []).append(sid)
    findings = {}
    for (owner, value), group in groups.items():
        if len({prev.values[i].value for i in group}) < 2:
            continue
        for sid in group:
            others = ", ".join(str(i) for i in sorted(group) if i != sid)
            findings[sid] = f"distinct {owner} offsets now coincide at {value:#x} (also ID {others})"
    return findings


def audit(db: sourcedb.SourceDB, values: dict[int, int], img: pe.Image, prev: sourcedb.Build | None,
          prev_img: pe.Image | None, log=print, second_opinion: bool = False, build: str | None = None,
          layout: bool = True, match_meta: dict | None = None, signature_checks: bool = False,
          prev_match_meta: dict | None = None, shared=None) -> AuditResult:
    """Compares each value in `values` (the new build) with the previous build's. Without `prev_img`
    only where each value lands is checked, and the result counts as a blocker. `build` is the new build's
    name, for the layout check and for telling re-checked findings apart; without it neither runs.

    `signature_checks` also looks at which signatures found each value (`match_meta`, from `cdal resolve
    --match-meta`): a slot signature in a vtable that changed size with nothing else agreeing, and an ID that
    rests on one unguarded signature where the previous build had several (signature_findings()). Asked for
    without `match_meta`, that is an incomplete audit and blocks.

    `shared` (match.Shared): both images already loaded, with their CodeMaps and the function matching, so
    `cdal patch-analyze` loads each once for the audit and the repair suggestions."""
    from .request import _disassembler

    # its own capstone even with `shared`: two runs of patch-analyze crashed (access violation in capstone, in
    # protector._tables) while the audit shared one handle with the matcher's cached instructions
    md = _disassembler()
    if md is None:
        raise SystemExit("error: the audit needs capstone: run `pip install capstone`")
    ids = db.by_id()
    res = AuditResult(prev.build if prev else None, compared=prev is not None and prev_img is not None,
                      security=security_flags(img),
                      previous_security=security_flags(prev_img) if prev_img is not None else None)
    if prev is None:
        res.note = "There is no previous build to compare with."
    elif prev_img is None:
        res.note = (f"No image of {prev.build} was given, so moved values weren't compared with it; only where "
                    "each value lands was checked.")
    new_view = _View(img, md, shared.new_codemap if shared is not None else None)
    old_view = _View(prev_img, md, shared.old_codemap if shared is not None else None) if prev_img is not None else None
    collisions = offset_collisions(ids, values, prev) if prev else {}
    log(f"values: each of {len(values)} against the previous build")
    for sid in sorted(values):
        sym = ids.get(sid)
        if sym is None:
            continue
        res.checked += 1
        v = values[sid]
        facts = new_view.describe(sym.kind, v)
        pv = prev.values[sid].value if prev and sid in prev.values else None
        if pv is not None and old_view is not None:
            old = old_view.describe(sym.kind, pv)
            why, notes = _differences(old, facts, ORDER), _differences(old, facts, NOTE_KEYS)
        else:
            why, notes = _absolute(facts, sym.kind), []
        if sid in collisions:
            why.append(collisions[sid])
        f = Finding(sid, sym.name, sym.kind, pv, v, why, notes, rechecked=bool(build) and rechecked(sym, build))
        if why and pv is not None and old_view is not None and sym.kind == "vtable" \
                and _vtable_only_resized(old, facts, why):
            f.cleared = list(why)  # listed only once the second opinion ran and has no doubt (corroborate())
        if (sym.kind == "code" and "instruction" in facts and facts["instruction"] is None and not why
                and INSIDE_ON_PURPOSE not in (sym.description or "").lower()):
            # Inside an instruction on both builds: nothing changed, so it is no finding, but a mid hook there
            # would cut an instruction in two (docs/pitfalls/README.md, PF-040).
            res.inside_instruction.append(f)
            log(f"  note  {sid:>6} {sym.name:<48} not the start of an instruction")
        rewrite = None
        if not why and notes and "body" in facts and old_view is not None:
            rewrite = _rewrite(sym.kind, old_view, pv, new_view, v)
        if why:
            res.findings.append(f)
            log(f"  CHECK {sid:>6} {sym.name:<48} " + "; ".join(why + notes))
        elif rewrite is not None:
            f.notes = notes + [rewrite]
            res.rewritten.append(f)
            log(f"  same  {sid:>6} {sym.name:<48} " + "; ".join(f.notes))
        elif notes:
            res.changed_code.append(f)
            log(f"  note  {sid:>6} {sym.name:<48} " + "; ".join(notes))
        else:
            res.same += 1
    if layout and build and prev is not None and old_view is not None:
        from . import layout as layout_check

        log("layout: struct offsets in the descriptions, against the code on both builds")
        res.layout = layout_check.check(db, values, prev, old_view, new_view, build,
                                        skip={f.id for f in res.findings}, log=log)
        res.layout_checked = True
    if prev is not None and old_view is not None:
        for f in arg_register_findings(db, values, prev, old_view, new_view, build, {f.id for f in res.findings}):
            res.findings.append(f)
            log(f"  CHECK {f.id:>6} {f.name:<48} " + "; ".join(f.why))
        for f in stack_slot_findings(db, values, prev, old_view, new_view, build, {f.id for f in res.findings}):
            res.findings.append(f)
            log(f"  CHECK {f.id:>6} {f.name:<48} " + "; ".join(f.why))
    if signature_checks and prev is not None and prev_img is not None:
        if match_meta is None:
            res.incomplete.append("no signature match data: run `cdal resolve --match-meta` and pass it to the audit")
        else:
            log("signatures: slot signatures in changed vtables, and IDs that lost their other signatures")
            res.signature_coverage = signature_coverage(ids, values, match_meta, prev, prev_match_meta)
            for key, reason in (("missing_metadata", "missing or stale signature results"),
                                ("conflicts", "signature results disagree with stored values")):
                affected = res.signature_coverage[key]
                if affected:
                    res.incomplete.append(f"{reason} for {len(affected)} IDs ({', '.join(map(str, affected[:10]))}). "
                                          "Run resolve --match-meta again with this database and image")
            flagged = {f.id for f in res.findings}
            for f in signature_findings(db, values, img, prev, prev_img, match_meta, build, prev_match_meta,
                                        views=(old_view, new_view), shared=shared):
                f.rechecked = bool(build) and rechecked(ids[f.id], build)
                if f.id in flagged:  # one finding per ID: add the reason to it
                    x = next(x for x in res.findings if x.id == f.id)
                    x.why.extend(f.why)
                    x.cleared.extend(f.cleared)
                else:
                    res.findings.append(f)
                log(f"  CHECK {f.id:>6} {f.name:<48} " + "; ".join(f.why))
    if second_opinion and prev is not None and prev_img is not None:
        from . import match
        try:
            import numpy  # noqa: F401
        except ImportError:
            # A second opinion that was asked for and couldn't run is an incomplete audit: it blocks.
            res.incomplete.append("no second opinion: Python has no numpy (`pip install numpy`)")
            res.note = (res.note + " " if res.note else "") + "No second opinion: Python has no numpy (`pip install numpy`)."
            return res
        log("second opinion: matching the functions of both builds")
        res.doubts = match.second_opinion(db, values, prev, prev_img, img, log=lambda s: log("  " + s), shared=shared)
        res.matched = True
        for d in res.doubts:
            log(f"  {'DOUBT' if d.confidence == 'high' else 'doubt'} {d.id:>6} {d.name:<48} matcher: 0x{d.matched:X} "
                f"({d.confidence}): {d.evidence}")
        corroborate(res, db, values, prev, old_view, new_view, shared=shared, log=log, match_meta=match_meta)
    return res


# --- What the second opinion backs up (Patch Day v2.1) ---------------------------------------------------------
#
# On 1.0.0.3732 -> 1.0.0.3840, 556 IDs that already had the right address were quarantined by three checks that
# can't tell a harmless change from a wrong place on their own. The function matcher can, when its evidence is
# strong: these are the thresholds repair.safe() takes an auto-repair with (SIMILAR, SIZE_RATIO, SIMILAR_CODE).

SIMILAR, SIZE_RATIO, SIMILAR_CODE = 0.90, 0.85, 0.85
# Patch Day v2.2, for IDs that are not tier 0 only: a layout drift in a function the matcher places at high or medium
# confidence, and a function that lost all but one signature.
LAYOUT_SIMILAR, LAYOUT_SIZE_RATIO = 0.80, 0.75
DROPPED_SIMILAR, DROPPED_SIZE_RATIO = 0.85, 0.80
_SIMILAR_MAX = 3000  # instructions of each function compared (suggest._SIMILAR_MAX)


@dataclass
class Likeness:
    """How alike a function on the old build and one on the new build are."""

    exact: bool = False          # the same masked code
    protector: bool = False      # differs only by the protector's per-build noise (protector.py)
    similar: float = 0.0         # masked instructions, 0..1 (difflib, as suggest's `similar`)
    size_ratio: float = 0.0      # the smaller function's size over the bigger one's

    def strong(self, similar: float = SIMILAR, size_ratio: float = SIZE_RATIO) -> bool:
        return self.exact or self.protector or (self.similar >= similar and self.size_ratio >= size_ratio)


def likeness(old: _View, a: int | None, new: _View, b: int | None) -> Likeness:
    """`Likeness` of the function starting at `a` (old build) and the one at `b` (new build)."""
    import difflib

    from . import match, protector

    if a is None or b is None:
        return Likeness()
    ra, rb = old.range(a), new.range(b)
    if ra is None or rb is None:
        return Likeness()
    out = Likeness()
    sa, sb = ra[1] - ra[0], rb[1] - rb[0]
    out.size_ratio = min(sa, sb) / max(sa, sb) if sa and sb else 0.0
    ba, bb = old.body(a), new.body(b)
    out.exact = ba is not None and ba == bb
    if out.exact:
        out.similar = 1.0
        return out
    out.protector = protector.compare(new.md, old.img, ra, new.img, rb).same
    if out.protector:  # strong already: skip disassembling both functions
        return out
    ta = [match._token(x) for x in old.md.disasm(old.img.data[ra[0]:ra[1]], ra[0])]
    tb = [match._token(x) for x in new.md.disasm(new.img.data[rb[0]:rb[1]], rb[0])]
    if ta and tb:
        out.similar = 1.0 if ta == tb else \
            difflib.SequenceMatcher(None, ta[:_SIMILAR_MAX], tb[:_SIMILAR_MAX], autojunk=False).ratio()
    return out


def _vtable_only_resized(old: dict, new: dict, why: list[str]) -> bool:
    """A vtable ID whose only change is its slot count: the same RTTI class on both builds (named on both), and it
    still lands where a vtable can be (a data section, outside any function, its first slot code)."""
    return (all(w.startswith("slots: ") for w in why) and old.get("class") is not None
            and old.get("class") == new.get("class") and not new.get("place") and not new.get("executable")
            and not new.get("in a function") and bool(new.get("slots")))


def slot_kept(shared, old: _View, new: _View, cls: str, k: int) -> bool:
    """Slot `k` of class `cls`'s vtable is slot `k` on the new build too (the aligned vtables say so), and the
    function in it has the same masked code, differs only by the protector, or is at least SIMILAR alike."""
    from . import match

    sm = match.primary_slot_map(shared.old_prog, shared.new_prog, cls, old.md).get(k)
    if sm is None or sm.new != k:
        return False
    if sm.how == "same code":
        return True
    return likeness(old, old.entry(sm.old_func), new, new.entry(sm.new_func)).strong(SIMILAR, 0.0)


def placed_by_matcher(shared, old: _View, new: _View, kind: str, pv: int, v: int,
                      references: dict[int, list] | None = None, confidences: tuple[str, ...] = ("high",),
                      similar: float = SIMILAR, size_ratio: float = SIZE_RATIO) -> bool:
    """The function matcher, on its own, puts the previous build's `pv` at `v` with strong evidence:

    - function: at `high` confidence, with code that is the same, a protector rewrite, or at least SIMILAR alike
      with sizes within SIZE_RATIO;
    - code: its function at `high` confidence, the same masked instruction at the site, and the function at least
      SIMILAR_CODE alike (or the same, or a protector rewrite);
    - data: at `high` confidence, which match.find_data gives only when two or more matched functions that use the
      global agree. `references` is pack.find_references' map for the old build, so that many data IDs share one
      scan of the executable (signature_findings passes it).

    `confidences`, `similar` and `size_ratio` loosen the function test for IDs that are not tier 0 (Patch Day
    v2.2): `("high", "medium")` with 0.80 and 0.75 for a layout drift, 0.85 and 0.80 for a dropped signature."""
    from . import match

    m = shared.matching
    if kind == "function":
        f = match.find_function(m, pv)
        return (f.value is not None and f.confidence in confidences and new.entry(f.value) == new.entry(v)
                and likeness(old, old.entry(pv), new, new.entry(v)).strong(similar, size_ratio))
    if kind == "code":
        of, nf = old.funcs.containing(pv), new.funcs.containing(v)
        p = m.pairs.get(of) if of is not None else None
        if p is None or nf is None or p.new != nf or match._pair_confidence(p) != "high":
            return False
        ia = next(old.md.disasm(old.img.data[pv:pv + 15], pv), None)
        ib = next(new.md.disasm(new.img.data[v:v + 15], v), None)
        if ia is None or ib is None or match._token(ia) != match._token(ib):
            return False
        return likeness(old, of, new, nf).strong(SIMILAR_CODE, 0.0)
    if kind == "data":
        f = match.find_data(old.md, m, pv, references)
        return f.value == v and f.confidence == "high"
    return False


def tier0_names(db: sourcedb.SourceDB) -> set[str]:
    """The IDs BSX or an enrolled mod uses (repair.queue's tier 0), by name. Without a database folder, only the
    names BSX requires."""
    from . import bsx_events

    if getattr(db, "root", None) is None:
        return set(bsx_events.required_names())
    from . import repair

    return repair.tier0_names(db)


def signature_digest(sym) -> str:
    """Indices in match metadata are meaningful only for this exact list of recipes in this order."""
    data = [(g.pattern, g.ops, g.index) for g in sym.signatures]
    return hashlib.sha256(json.dumps(data, separators=(",", ":")).encode()).hexdigest()


def match_entry(sym, results) -> dict:
    return {"signatures": len(results), "recipes": signature_digest(sym),
            "matched": [i for i, r in enumerate(results) if r.ok],
            "values": {str(i): f"0x{r.value:X}" for i, r in enumerate(results) if r.ok}}


def _current_recipes(sym, entry: dict) -> bool:
    return (entry.get("signatures", len(sym.signatures)) == len(sym.signatures)
            and ("recipes" not in entry or entry["recipes"] == signature_digest(sym)))


def _agreeing(sym, entry: dict, value: int) -> list[int]:
    matches = entry.get("values")
    if not isinstance(matches, dict):
        return []
    try:
        # Count a recipe only once, even if a report contains both "1" and "01".
        return [i for i in range(len(sym.signatures))
                if str(i) in matches and int(matches[str(i)], 0) == value]
    except (TypeError, ValueError):
        return []


def signature_coverage(ids, values, match_meta, prev, prev_match_meta) -> dict:
    """Track resolution depth independently of the placement checks. Compare only stored values,
    never a withheld ID or a match on a different value. A count is not proof of independence."""
    meta = match_meta.get("ids", match_meta)
    old = prev_match_meta.get("ids", prev_match_meta) if prev_match_meta is not None else None
    result = {k: [] for k in ("fallback", "single", "single_fallback", "unguarded_single_fallback",
                              "missing_metadata", "conflicts")}
    result["lost_backup"] = [] if old is not None else None
    result["lost_proof"] = [] if old is not None else None
    for sid, v in sorted(values.items()):
        sym = ids.get(sid)
        if not sym or sym.retired or not sym.signatures:
            continue
        m = meta.get(str(sid))
        if not m or not _current_recipes(sym, m):
            result["missing_metadata"].append(sid)
            continue
        agree = _agreeing(sym, m, v)
        if not agree or len(agree) != len(m["values"]):
            result["conflicts"].append(sid)
            continue
        proof = (sym.game_code or {}).get("signature")
        missed = proof is not None and proof not in agree
        if missed:
            result["fallback"].append(sid)
        if len(agree) == 1:
            result["single"].append(sid)
            if missed:
                result["single_fallback"].append(sid)
                if not _guarded(sym.signatures[agree[0]]):
                    result["unguarded_single_fallback"].append(sid)
        if old is not None and sid in prev.values and str(sid) in old:
            pm = old[str(sid)]
            before = _agreeing(sym, pm, prev.values[sid].value)
            if len(agree) == 1 and len(before) > 1:
                result["lost_backup"].append(sid)
            # Repairs can prepend signatures between the two audits, shifting the proof index.
            if missed and _current_recipes(sym, pm) and proof in before:
                result["lost_proof"].append(sid)
    return result


def _supplemental(g) -> bool:
    """A second code window or an editor getter can find a function without checking its layout.
    Preserve the stricter review when a patch leaves only this route (PF-132)."""
    return (g.source or "").startswith("CDAL secondary signature") or (
        g.pattern.startswith("wstr ") and "find_ptr" in g.ops)


def resolved_firmly(sym, value: int, match_meta: dict | None) -> bool:
    """Require two distinct patterns or a checked str/rtti anchor. Supplemental signatures
    do not establish the layout. All matches must agree with the stored value."""
    from .pattern import is_rtti, is_str

    if not match_meta:
        return False
    m = match_meta.get("ids", match_meta).get(str(sym.id))
    if not m or not _current_recipes(sym, m):
        return False
    agree = _agreeing(sym, m, value)
    if not agree or len(agree) != len(m["values"]):
        return False
    agree = [i for i in agree if not _supplemental(sym.signatures[i])]
    if sourcedb.vtable_scan_error(sym, agree):
        return False
    if len({sym.signatures[i].pattern for i in agree}) >= 2:
        return True
    for i in agree:
        g = sym.signatures[i]
        if (is_str(g.pattern) or is_rtti(g.pattern)) and any(
                str(o).split()[0] in ("find_in_func", "expect") for o in g.ops if str(o).split()):
            return True
    return False


def corroborate(res: AuditResult, db: sourcedb.SourceDB, values: dict[int, int], prev, old_view: _View | None,
                new_view: _View | None, shared=None, tier0: set[str] | None = None, log=print,
                match_meta: dict | None = None) -> None:
    """Moves what the second opinion backs up out of the blocking lists. Needs `res.matched` (the second opinion
    ran); never for an ID it has any doubt about, at any confidence:

    - a finding whose every reason is `cleared` (a resized vtable with the same class and place, a slot signature
      whose slot stayed put, a lone signature the matcher confirms) goes to `res.relaxed`;
    - with `shared`, a layout drift of a `function` ID that is not tier 0 (`tier0_names`: BSX, BSX's prototypes,
      enrolled mods) and has no `contract.offsets` goes to `res.layout_warnings` when either (Patch Day v2.2)
      (a) the matcher puts it at the same function at high or medium confidence, with code that is the same, a
          protector rewrite, or at least LAYOUT_SIMILAR alike with sizes within LAYOUT_SIZE_RATIO, or
      (b) its own signatures place it firmly (resolved_firmly, excluding supplemental matches):
          two distinct patterns agree or one is a `str`/`rtti` anchor checked by `find_in_func` or `expect`
          (resolved_firmly).

    Everything else stays blocking: every offset, code and data drift, every tier-0 one and every one with a
    contract."""
    from .layout import contract_offsets

    if not res.matched or old_view is None or new_view is None:
        return
    doubted = {d.id for d in res.doubts}
    keep = []
    for f in res.findings:
        if f.cleared and f.id not in doubted and all(w in f.cleared for w in f.why):
            res.relaxed.append(f)
            log(f"  info  {f.id:>6} {f.name:<48} " + "; ".join(f.why) + " (the second opinion backs it up)")
        else:
            keep.append(f)
    res.findings = keep
    if not res.layout or shared is None:
        return
    ids = db.by_id()
    names = tier0 if tier0 is not None else tier0_names(db)
    keep = []
    for d in res.layout:
        sym = ids.get(d.id)
        ok = (sym is not None and sym.kind == "function" and d.id not in doubted and sym.name not in names
              and not contract_offsets(sym) and d.id in values and d.id in prev.values)
        why = ""
        if ok and placed_by_matcher(shared, old_view, new_view, "function", prev.values[d.id].value, values[d.id],
                                    confidences=("high", "medium"), similar=LAYOUT_SIMILAR,
                                    size_ratio=LAYOUT_SIZE_RATIO):
            why = "matched code, no contract"
        elif ok and resolved_firmly(sym, values[d.id], match_meta):
            why = "its signatures agree, no contract"
        if why:
            res.layout_warnings.append(d)
            log(f"  info  {d.id:>6} {d.name:<48} layout: {d.evidence} (listed only: {why})")
        else:
            keep.append(d)
    res.layout = keep


def _rewrite(kind: str, old: _View, ov: int, new: _View, nv: int) -> str | None:
    """protector.compare's verdict text when the function around a value changed only by protector noise."""
    from . import protector

    def bounds(view: _View, v: int):
        start = view.entry(v) if kind == "function" else view.funcs.containing(v)
        return None if start is None else view.range(start)

    a, b = bounds(old, ov), bounds(new, nv)
    if a is None or b is None:
        return None
    r = protector.compare(new.md, old.img, a, new.img, b)
    return r.text() if r.same else None


from .pattern import GUARD_FIXED_BYTES, signature_guarded as _guarded


def _slot_signature(g) -> str | None:
    """The class name of an `rtti ... ptr` slot signature, None for any other signature."""
    from .pattern import is_rtti, rtti_name

    if is_rtti(g.pattern) and g.ops and str(g.ops[0]).startswith("ptr "):
        return rtti_name(g.pattern)
    return None


def _vtable_sizes(img: pe.Image) -> dict[str, int]:
    """Decorated class name -> slot count of its primary vtable, for every class in one pass (rtti.dump)."""
    from . import rtti

    out = {}
    for c in rtti.dump(img):
        p = c.primary
        if p is not None:
            out[c.type] = p.slots
    return out


def _code_changed(kind: str, old: _View, ov: int, new: _View, nv: int) -> bool:
    """The function at (function ID) or around (code ID) the value changed beyond the protector's per-build noise."""
    if kind == "function":
        a, b = old.entry(ov), new.entry(nv)
    else:
        a, b = old.funcs.containing(ov), new.funcs.containing(nv)
        if a is None or b is None:
            return True  # nothing to compare: assume it changed
    if old.body(a) == new.body(b):
        return False
    return _rewrite(kind, old, ov, new, nv) is None


def signature_findings(db: sourcedb.SourceDB, values: dict[int, int], img: pe.Image, prev: sourcedb.Build,
                       prev_img: pe.Image, match_meta: dict, build: str | None = None,
                       prev_match_meta: dict | None = None, views: tuple | None = None,
                       shared=None, tier0: set[str] | None = None) -> list[Finding]:
    """A value can be wrong although every check of where it lands passes (PF-012, PF-072, PF-168).
    A vtable confirmed only by slot positions needs review even when the slots agree. Other checks:

    1. Every signature that agrees on it is an `rtti ... ptr` slot signature, and that class's vtable changed size
       since the previous build: the slot may hold another function now (5168 on 1.0.0.3840 landed on a shared
       stub; 1015 on a near copy of itself one slot over). Checked whatever the code there looks like, since a
       near copy can look unchanged.
    2. It rests on one unguarded signature (_guarded()) where the previous build had two or more agreeing, and,
       for a function or code ID, the code changed beyond the protector's noise: the others broke and nothing
       confirms the one left. Data and vtable IDs have no code to compare, so for them the count alone decides.
       Losing all but a supplemental route always needs review, including for offsets (PF-132).
    A game-code proof must also work on each build it explicitly names. When paired reports
    lose a named proof, matching anonymous locations alone cannot confirm the type (PF-141).

    `match_meta` is `cdal resolve --match-meta`'s output for this image; `prev_match_meta` the same for the
    previous build's image, which saves re-resolving its signatures there.

    With `shared` (match.Shared), a reason the function matcher backs up is also put in the finding's `cleared`
    (corroborate() then lists the finding only, when the matcher has no doubt about the ID): for 1, every slot it
    rests on stayed the same slot with matching code (slot_kept); for 2, the matcher places the old value at the new
    one with strong evidence (placed_by_matcher). A shifted slot, or weaker evidence, keeps it blocking. For 2, a
    `function` ID that is not tier 0 (`tier0`, default tier0_names()) also clears at medium confidence with code at
    least DROPPED_SIMILAR alike and sizes within DROPPED_SIZE_RATIO (Patch Day v2.2); tier 0 keeps the strict test."""
    from .pattern import is_rtti, is_str, parse_ops, resolve_signature

    ids = db.by_id()
    meta = match_meta.get("ids", match_meta)
    prev_meta = (prev_match_meta or {}).get("ids", prev_match_meta) if prev_match_meta else None
    sizes: list[dict[str, int]] = []
    views: list[_View] = list(views) if views else []

    def slot_counts(name: str) -> tuple[int | None, int | None]:
        if not sizes:
            sizes.extend((_vtable_sizes(prev_img), _vtable_sizes(img)))
        return sizes[0].get(name), sizes[1].get(name)

    def changed(kind: str, ov: int, nv: int) -> bool:
        if not views:
            from .request import _disassembler

            md = _disassembler()
            views.extend((_View(prev_img, md), _View(img, md)))
        return _code_changed(kind, views[0], ov, views[1], nv)

    tier0_cache: list[set[str]] = [tier0] if tier0 is not None else []

    def tier0_set() -> set[str]:
        if not tier0_cache:
            tier0_cache.append(tier0_names(db))
        return tier0_cache[0]

    out: list[Finding] = []
    data_checks: list[tuple[Finding, str, int, int]] = []  # placed_by_matcher for data IDs, after one shared scan
    for sid in sorted(values):
        sym, m = ids.get(sid), meta.get(str(sid))
        if sym is None or m is None or not _current_recipes(sym, m):
            continue
        v = values[sid]
        agree = _agreeing(sym, m, v)
        error = sourcedb.vtable_scan_error(sym, agree)
        why = [error] if error else []
        proof = sym.game_code or {}
        if build in proof.get("checked_builds", []) and proof.get("signature") not in agree:
            pv = prev.values.get(sid)
            out.append(Finding(sid, sym.name, sym.kind, pv.value if pv else None, v,
                               why + [f"game_code.signature does not reproduce the value on its checked build {build}"]))
            continue
        # Two offsets into one registration loop can move together to a different
        # class. A previous named proof is stronger evidence than the count.
        index = proof.get("signature")
        if (agree and index is not None and index not in agree
                and is_str(sym.signatures[index].pattern) and prev_meta is not None
                and not any(is_str(sym.signatures[j].pattern) or is_rtti(sym.signatures[j].pattern) for j in agree)):
            pm, pv = prev_meta.get(str(sid)), prev.values.get(sid)
            if (pv is not None and pm is not None and _current_recipes(sym, pm)
                    and index in _agreeing(sym, pm, pv.value)):
                out.append(Finding(sid, sym.name, sym.kind, pv.value, v,
                                   why + ["lost the named game-code proof and only byte patterns agree"]))
                continue
        backup_only = len(agree) == 1 and _supplemental(sym.signatures[agree[0]])
        if not agree or (sym.kind == "offset" and not backup_only):
            continue
        cleared = []
        data_check = None
        # a slot signature that checks the slot function's own bytes (`expect` after its `ptr`) corroborates itself
        classes = {None if _guarded(sym.signatures[i]) else _slot_signature(sym.signatures[i]) for i in agree}
        if None not in classes:  # only slot signatures agree
            for name in sorted(classes):
                a, b = slot_counts(name)
                if a is not None and b is not None and a != b:
                    w = (f"the vtable of {name} {'grew' if b > a else 'shrank'} ({a} -> {b} slots) and no "
                         "non-RTTI signature corroborated this slot")
                    why.append(w)
                    if shared is not None and _slots_kept(shared, sym, agree, name, views):
                        cleared.append(w)
        pv = prev.values.get(sid)
        if len(agree) == 1 and pv is not None and len(sym.signatures) > 1 \
                and (backup_only or not _guarded(sym.signatures[agree[0]])) \
                and (backup_only or sym.kind not in ("function", "code") or changed(sym.kind, pv.value, v)):
            pm = prev_meta.get(str(sid)) if prev_meta is not None else None
            if pm is not None and _current_recipes(sym, pm):
                before = len(_agreeing(sym, pm, pv.value))
            else:
                before = sum(1 for g in sym.signatures
                             if (r := resolve_signature(prev_img, g.pattern, parse_ops(g.ops), g.index,
                                                        allow_hooked=False)).ok and r.value == pv.value)
            if before >= 2:
                label = "supplemental" if backup_only else "unguarded"
                w = f"signature count dropped from {before} to 1 {label} signature"
                why.append(w)
                if not backup_only and shared is not None and sym.kind in ("function", "code", "data"):
                    if not views:
                        _shared_views(shared, views)
                    if sym.kind == "data":
                        data_check = (w, pv.value, v)
                    elif placed_by_matcher(shared, views[0], views[1], sym.kind, pv.value, v):
                        cleared.append(w)
                    elif sym.kind == "function" and sym.name not in tier0_set() and placed_by_matcher(
                            shared, views[0], views[1], "function", pv.value, v, confidences=("high", "medium"),
                            similar=DROPPED_SIMILAR, size_ratio=DROPPED_SIZE_RATIO):
                        cleared.append(w)
        if why:
            out.append(f := Finding(sid, sym.name, sym.kind, pv.value if pv else None, v, why, cleared=cleared))
            if data_check is not None:
                data_checks.append((f, *data_check))
    if data_checks:
        from .pack import find_references

        # one scan of the old executable for every data ID's references, instead of one per ID
        refs = find_references(views[0].md, shared.old_img, {pv for _f, _w, pv, _v in data_checks})
        for f, w, pv, v in data_checks:
            if placed_by_matcher(shared, views[0], views[1], "data", pv, v, refs):
                f.cleared.append(w)
    return out


def _shared_views(shared, views: list) -> None:
    from .request import _disassembler

    md = _disassembler()
    views.extend((_View(shared.old_img, md, shared.old_codemap), _View(shared.new_img, md, shared.new_codemap)))


def _slots_kept(shared, sym, agree: list[int], cls: str, views: list) -> bool:
    """Every agreeing slot signature of class `cls` reads a slot that stayed the same slot (slot_kept)."""
    from .suggest import _slot_signature as slot_of

    if not views:
        _shared_views(shared, views)
    slots = [slot_of(sym.signatures[i]) for i in agree]
    return bool(slots) and all(s is not None and (s[0] != cls or slot_kept(shared, views[0], views[1], cls, s[1]))
                               for s in slots)


def _entry_block(md, img: pe.Image, start: int, limit: int = 64):
    """The instructions from a function's start to its first branch, call or return (inclusive)."""
    import capstone

    out = []
    for insn in md.disasm(img.data[start:start + 15 * limit], start):
        out.append(insn)
        if insn.group(capstone.CS_GRP_JUMP) or insn.group(capstone.CS_GRP_CALL) or insn.group(capstone.CS_GRP_RET) \
                or len(out) >= limit:
            break
    return out


def clobbered_arguments(md, img: pe.Image, start: int, regs: list[str]) -> list[str]:
    """The argument registers in `regs` that the function's entry block writes before it reads them: the function
    can't be taking them as arguments (PF-037: a lookup that took its ordinal by pointer again)."""
    from .layout import _family

    def fam(r: str) -> str:
        r = r.lower()
        return "xmm" + r[3:] if r[:3] in ("xmm", "ymm", "zmm") else _family(r)

    want = {fam(r) for r in regs}
    seen_read, out = set(), []
    for insn in _entry_block(md, img, start):
        try:
            read, written = insn.regs_access()
        except Exception:  # an instruction capstone has no details for: stop rather than guess
            break
        names_r = {fam(insn.reg_name(r)) for r in read}
        names_w = {fam(insn.reg_name(r)) for r in written}
        ops = insn.op_str.replace(" ", "").split(",")
        if insn.mnemonic in ("xor", "sub", "pxor", "xorps", "xorpd") and len(ops) == 2 and ops[0] == ops[1]:
            names_r -= {fam(ops[0])}  # `xor edx, edx` only writes EDX
        seen_read |= names_r & want
        for r in sorted((names_w & want) - seen_read):
            out.append(r)
            seen_read.add(r)  # report each once
    return out


def arg_register_findings(db: sourcedb.SourceDB, values: dict[int, int], prev: sourcedb.Build, old_view: _View,
                          new_view: _View, build: str | None, skip: set[int]) -> list[Finding]:
    """Function IDs with `contract.arg_regs` whose code changed: an argument register the new entry block writes
    before it reads it is a finding. A capstone with detail on is needed; without it nothing is checked."""
    from .request import _disassembler

    md = _disassembler()
    md.detail = True
    out = []
    for sid, sym in sorted(db.by_id().items()):
        regs = ((sym.contract or {}).get("arg_regs")) if sym.kind == "function" else None
        if not regs or sid not in values or sid in skip or sid not in prev.values:
            continue
        a, b = old_view.entry(prev.values[sid].value), new_view.entry(values[sid])
        if old_view.body(a) == new_view.body(b):
            continue  # the same code: nothing about its arguments changed
        bad = clobbered_arguments(md, new_view.img, b, regs)
        if bad:
            out.append(Finding(sid, sym.name, sym.kind, prev.values[sid].value, values[sid],
                               [f"declared argument register {', '.join(bad)} is written before it is read at the "
                                "function's entry"], rechecked=bool(build) and rechecked(sym, build)))
    return out


def _pdata_entry(img: pe.Image, start: int) -> tuple[int, int, int] | None:
    """Return `(begin, end, unwind_rva)` from `.pdata` for `start`, or None."""
    d = img.data
    if len(d) < 0x40:
        return None
    lfanew = struct.unpack_from("<I", d, 0x3C)[0]
    dir_off = lfanew + 24 + 112 + 3 * 8  # IMAGE_DIRECTORY_ENTRY_EXCEPTION
    if not img.contains(dir_off, 8):
        return None
    prva, psize = struct.unpack_from("<II", d, dir_off)
    if not prva or psize < 12 or not img.contains(prva, psize):
        return None
    n = psize // 12
    lo, hi = 0, n - 1
    while lo <= hi:
        mid = (lo + hi) // 2
        beg, end, unw = struct.unpack_from("<III", d, prva + mid * 12)
        if start < beg:
            hi = mid - 1
        elif start >= end:
            lo = mid + 1
        else:
            return beg, end, unw & ~1
    return None


def overrun_stack_slots(md, img: pe.Image, start: int, stack_arg_count: int) -> list[int]:
    """Return sorted entry-RSP stack offsets (>= 0x28 + 8 * stack_arg_count) touched in the body."""
    import capstone
    from capstone import x86

    entry = _pdata_entry(img, start)
    if entry is None:
        return []
    beg, end, unw = entry
    if beg != start or not img.contains(unw, 4) or not img.contains(beg, end - beg):
        return []
    prolog_size = img.data[unw + 1]
    body_start = min(end, beg + prolog_size)

    rsp_delta = 0
    rbp_delta: int | None = None
    rsp_unknown = False
    for insn in md.disasm(img.data[beg:body_start], beg):
        ops = insn.operands
        if insn.mnemonic == "push" and len(ops) == 1:
            rsp_delta -= 8
        elif insn.mnemonic in ("sub", "add") and len(ops) == 2 \
                and ops[0].type == x86.X86_OP_REG and ops[0].reg == x86.X86_REG_RSP \
                and ops[1].type == x86.X86_OP_IMM:
            rsp_delta += ops[1].imm if insn.mnemonic == "add" else -ops[1].imm
        elif insn.mnemonic == "mov" and len(ops) == 2 \
                and ops[0].type == x86.X86_OP_REG and ops[0].reg == x86.X86_REG_RBP \
                and ops[1].type == x86.X86_OP_REG and ops[1].reg == x86.X86_REG_RSP:
            rbp_delta = rsp_delta
        elif insn.mnemonic == "lea" and len(ops) == 2 \
                and ops[0].type == x86.X86_OP_REG and ops[0].reg == x86.X86_REG_RBP \
                and ops[1].type == x86.X86_OP_MEM and ops[1].mem.base == x86.X86_REG_RSP \
                and ops[1].mem.index == 0:
            rbp_delta = rsp_delta + ops[1].mem.disp
        elif len(ops) >= 1 and ops[0].type == x86.X86_OP_REG and ops[0].reg == x86.X86_REG_RSP:
            rsp_unknown = True

    threshold = 0x28 + 8 * max(stack_arg_count, 0)
    hits: set[int] = set()
    for insn in md.disasm(img.data[body_start:end], body_start):
        if any(op.type == x86.X86_OP_REG and op.reg == x86.X86_REG_RSP for op in insn.operands[:1]) \
                and insn.mnemonic not in ("cmp", "test"):
            if insn.mnemonic == "and":
                rsp_unknown = True
        for op in insn.operands:
            if op.type != x86.X86_OP_MEM or op.mem.index != 0:
                continue
            base = op.mem.base
            if base == x86.X86_REG_RBP and rbp_delta is not None:
                off = rbp_delta + op.mem.disp
            elif base == x86.X86_REG_RSP and not rsp_unknown:
                off = rsp_delta + op.mem.disp
            else:
                continue
            if threshold <= off < 0x200:
                hits.add(off)
    return sorted(hits)


def stack_slot_findings(db: sourcedb.SourceDB, values: dict[int, int], prev: sourcedb.Build, old_view: _View,
                        new_view: _View, build: str | None, skip: set[int]) -> list[Finding]:
    """Function IDs with `prototype.stack_argument_count` whose code changed and touch stack slots past it."""
    from .request import _disassembler

    md = _disassembler()
    md.detail = True
    out = []
    for sid, sym in sorted(db.by_id().items()):
        proto = sym.prototype if sym.kind == "function" else None
        if not proto or "stack_argument_count" not in proto or sid not in values or sid in skip or sid not in prev.values:
            continue
        a, b = old_view.entry(prev.values[sid].value), new_view.entry(values[sid])
        if old_view.body(a) == new_view.body(b):
            continue
        declared = proto["stack_argument_count"]
        bad = overrun_stack_slots(md, new_view.img, b, declared)
        if bad:
            slots = ", ".join(f"0x{x:X}" for x in bad)
            out.append(Finding(sid, sym.name, sym.kind, prev.values[sid].value, values[sid],
                               [f"accesses entry-RSP stack slot(s) {slots} beyond stack_argument_count ({declared})"],
                               rechecked=bool(build) and rechecked(sym, build)))
    return out


def coverage_lines(sc: dict | None) -> list[str]:
    if sc is None:
        return []
    out = [f"- {len(sc['fallback'])} IDs needed a fallback. {len(sc['single_fallback'])} of these "
           f"had one matching signature, {len(sc['unguarded_single_fallback'])} without a guard."]
    if sc["lost_backup"] is None:
        out.append("- Supply the previous match data to compare signature coverage.")
    else:
        for key, label in (("lost_backup", "Dropped to a single match"),
                           ("lost_proof", "Newly missed the game-code signature")):
            if sc[key]:
                out.append(f"- {label} ({len(sc[key])}) " + ", ".join(map(str, sc[key][:30]))
                           + (" … (full list in JSON)" if len(sc[key]) > 30 else ""))
    return out + [""]


def markdown(build: str, res: AuditResult) -> str:
    out = ["### Value audit", ""]
    if res.compared:
        out.append(f"Each value was compared with {res.previous_build}: where it lands, the function around it "
                   "(size and code with addresses masked), the instruction at a code site, and a vtable's slots "
                   "and class.")
    if res.note:
        out.append(res.note)
    if res.incomplete:
        out += ["", "**The audit is incomplete**, so it holds back the merge: " + "; ".join(res.incomplete) + "."]
    passed = "unchanged" if res.compared else "land in the right kind of place"
    out += ["", f"- {res.checked} checked, {res.same} {passed}, {len(res.findings)} to look at"
            + (f", {len(res.changed_code)} in changed code" if res.compared else "")
            + (f", {len(res.rewritten)} in code the protector only rewrote" if res.rewritten else "")
            + (f", {len(res.layout)} with a layout to re-read" if res.layout_checked else "")
            + (f", {len(res.relaxed) + len(res.layout_warnings)} listed only because the second opinion backs them up"
               if res.relaxed or res.layout_warnings else ""), ""]
    out += coverage_lines(res.signature_coverage)
    if res.findings:
        todo = res.not_rechecked
        out += ["These resolved, but something about them changed. Check each one in a disassembler before "
                "merging (docs/maintainers/MAINTAINING.md, \"When the audit flags a value\"); a wrong one gets its signature "
                "fixed on this branch. A checked one gets a sentence naming this build in its description (what "
                f"changed, or that it was checked and is unchanged), so it shows as re-checked. {len(todo)} of "
                f"{len(res.findings)} aren't re-checked yet; they come first.", "",
                f"| ID | Name | Kind | In {res.previous_build or 'previous'} | Now | What changed | Re-checked |",
                "|---:|---|---|---|---|---|---|"]
        for f in sorted(res.findings, key=lambda f: (f.rechecked, f.id)):
            pv = "" if f.previous is None else f"`0x{f.previous:X}`"
            out.append(f"| {f.id} | `{f.name}` | {f.kind} | {pv} | `0x{f.value:X}` | "
                       + "; ".join(f.why + f.notes).replace("|", "/") + f" | {'yes' if f.rechecked else '**no**'} |")
        out.append("")
    if res.layout:
        out += ["**Layout to re-read.** These IDs' descriptions give struct offsets that the code using them on "
                f"{res.previous_build} read and the code on this build doesn't (docs/pitfalls/README.md, PF-001). "
                "The address can be right while the fields behind it moved. Read the offsets again on this build "
                "and add what you find to the description, naming this build. This holds back the merge.", "",
                "| ID | Name | Kind | What the code shows |", "|---:|---|---|---|"]
        for d in res.layout:
            out.append(f"| {d.id} | `{d.name}` | {d.kind} | " + d.evidence.replace("|", "/") + " |")
        out.append("")
    if res.relaxed or res.layout_warnings:
        out += ["**Backed up by the second opinion (listed only).** One of the checks above would have held these "
                "back, but the function matcher, without using the signatures, puts each at the same place with "
                "strong evidence and has no doubt about it: a vtable that kept its class and place but changed size, "
                "a slot that stayed the same slot with matching code, a lone signature at the place the matcher "
                "finds with matching code, or struct offsets that moved inside a function no BSX or enrolled mod "
                "needs and that has no contract offsets (cdal_tools/audit.py, corroborate()). They don't hold back "
                "the merge. Worth a look when you next touch one of them.", "",
                "| ID | Name | Kind | Now | What changed |", "|---:|---|---|---|---|"]
        for f in res.relaxed:
            out.append(f"| {f.id} | `{f.name}` | {f.kind} | `0x{f.value:X}` | " + "; ".join(f.why).replace("|", "/") + " |")
        for d in res.layout_warnings:
            out.append(f"| {d.id} | `{d.name}` | {d.kind} | | layout: " + d.evidence.replace("|", "/") + " |")
        out.append("")
    if res.changed_code:
        out += ["The function around these changed, but where they land didn't. That is normal for functions the "
                "game's protector rewrites on every build; it doesn't hold back the merge. Worth a look if one of "
                "them is new on this list.", "",
                f"| ID | Name | Kind | In {res.previous_build} | Now | What changed |", "|---:|---|---|---|---|---|"]
        for f in res.changed_code:
            out.append(f"| {f.id} | `{f.name}` | {f.kind} | `0x{f.previous:X}` | `0x{f.value:X}` | "
                       + "; ".join(f.notes).replace("|", "/") + " |")
        out.append("")
    if res.rewritten:
        out += ["The function around these changed only by the protector's per-build noise: dead junk instructions "
                "and constants it hides behind a table load (`cdal_tools/protector.py`). Once that is taken out, "
                "the old and new code are the same, so they count as unchanged for BSX's checked contracts.", "",
                f"| ID | Name | Kind | In {res.previous_build} | Now | What changed |", "|---:|---|---|---|---|---|"]
        for f in res.rewritten:
            out.append(f"| {f.id} | `{f.name}` | {f.kind} | `0x{f.previous:X}` | `0x{f.value:X}` | "
                       + "; ".join(f.notes).replace("|", "/") + " |")
        out.append("")
    if res.inside_instruction:
        out += ["**Inside an instruction.** These code IDs land inside an instruction, on this build and the one "
                "before, so nothing changed, but a mid hook there would cut the instruction in two "
                "(docs/pitfalls/README.md, PF-040). Point each one at the instruction's start, or, when it is a byte "
                f"patch on an operand, say so in its description with the words \"{INSIDE_ON_PURPOSE}\". This "
                "doesn't hold back the merge.", "",
                "| ID | Name | Value |", "|---:|---|---|"]
        for f in res.inside_instruction:
            out.append(f"| {f.id} | `{f.name}` | `0x{f.value:X}` |")
        out.append("")
    if res.matched:
        out.append(f"**Second opinion:** the functions of {res.previous_build} and this build were matched by their "
                   "callers, callees, strings and vtable slots, without using the signatures (`cdal_tools/match.py`). "
                   + (f"It agrees with every function, code and data value but {len(res.doubts)}." if res.doubts
                      else "It agrees with every function, code and data value it could place."))
        out.append("")
        if res.doubts:
            out += ["A **high** confidence disagreement holds back the merge: the signature probably found the "
                    "wrong place (on 1.0.0.3663, 97 `EquipGroupInfoManager::sInstance` did). Check both addresses in "
                    "a disassembler. Medium and low are listed only.", "",
                    "| ID | Name | Kind | Signature found | Matcher says | Confidence | Why |", "|---:|---|---|---|---|---|---|"]
            for d in res.doubts:
                out.append(f"| {d.id} | `{d.name}` | {d.kind} | `0x{d.value:X}` | `0x{d.matched:X}` | {d.confidence} | "
                           + d.evidence.replace("|", "/") + " |")
            out.append("")
    flags = ", ".join(f"{k} {_flag_text(v)}" for k, v in res.security.items())
    out.append(f"Security flags of {build}: {flags}.")
    if res.security_changes:
        out += ["", "**The exe's security flags changed** since " + str(res.previous_build) + ": "
                + "; ".join(res.security_changes) + ". Check that hooks still work in game before merging."]
    elif res.previous_security is not None:
        out.append(f"Unchanged since {res.previous_build}.")
    out.append("")
    return "\n".join(out)
