"""Site packs: a mod's own list of game addresses, found again by CDAL after every game update.

A pack is a folder in the mod's own repository:

    pack.json                 the author's list (written by hand or generated), see docs/guides/PACKS.md
    db/symbols/pack.json      written by `cdal pack sign`: one symbol per site, with its signature
    db/builds/<build>.json    the values for each game build: the reference build, then each resolved one
    db/ids.lock.json          pack-local ids; a site keeps its id for as long as its name stays the same
    db/fingerprints.json      masked-body fingerprints for sites with "verify": "body"

`cdal pack compile` turns that into `<name>-signatures.cdal` and `<name>-<build>.cdal`, the same file
format as CDAL's own data, for the mod to load from `CDAL/packs/<name>/` with its own cdal::Library.

Only `sign` reads the game's code to write patterns, and it runs on the author's PC. The pack holds
patterns and addresses, the same kind of data CDAL itself publishes, never game files.
"""

from __future__ import annotations

import bisect
import hashlib
import json
import re
import struct
import time
from dataclasses import dataclass, field
from itertools import islice
from pathlib import Path

from . import binfmt, headergen, pe, sourcedb
from .pattern import Pattern, header_base, parse_ops, resolve_signature, run_ops, signature_text, uses_find_ptr
from .request import Functions, _disassembler, _insn_tokens, _wild_ranges, make_signature
from .rtti import _data_ranges, _read_name

PACK_FORMAT = 1
PACK_NAME_RE = re.compile(r"^[a-z0-9][a-z0-9_-]{0,31}$")
SITE_KINDS = ("function", "code", "data", "vtable")
VERIFY = ("none", "body")


class PackError(ValueError):
    pass


@dataclass
class Site:
    name: str
    rva: int
    kind: str
    verify: str = "none"
    ref: int | None = None     # data: an instruction that references the global RIP-relatively
    rtti: str = ""             # vtable: the class's decorated name, e.g. .?AVName@ns@@
    todo: str = ""             # set by `pack rebase` when the site wasn't found: sign skips it
    base: int | None = None    # data: the start of the bigger global (or vtable) it is a field of
    vtable: str = ""           # function or code: the vtable (or data) site whose slot `slot` points to its function
    slot: int = -1
    offset: int = 0            # with vtable: the site's distance from that function's start


@dataclass
class PackSpec:
    name: str
    build: str
    pe_timestamp: int
    size_of_image: int
    sites: list[Site]
    root: Path
    literals: list[str] = field(default_factory=list)  # entries marked "literal": constants, not addresses


def _int(v) -> int:
    return v if isinstance(v, int) else int(v, 0)


def load_spec(path: str | Path) -> PackSpec:
    path = Path(path)
    doc = json.loads(path.read_text(encoding="utf-8"))
    if doc.get("pack") != PACK_FORMAT:
        raise PackError(f"{path}: not a site pack (\"pack\": {PACK_FORMAT})")
    name = doc.get("name", "")
    if not PACK_NAME_RE.match(name):
        raise PackError(f"{path}: name must be 1-32 characters of a-z, 0-9, _ and -, starting with a letter or digit")
    ref = doc.get("reference") or {}
    for k in ("build", "pe_timestamp", "size_of_image"):
        if k not in ref:
            raise PackError(f"{path}: reference.{k} is missing")
    if not sourcedb.BUILD_RE.match(ref["build"]) or ref["build"] == sourcedb.SIGNATURES_BUILD:
        raise PackError(f"{path}: reference.build must be 1-23 characters of [0-9A-Za-z._-]")
    sites, seen, literals = [], set(), []
    for i, s in enumerate(doc.get("sites", [])):
        where = f"{path}: sites[{i}]"
        n = s.get("name", "")
        if not sourcedb.NAME_RE.match(n):
            raise PackError(f"{where}: name must look like Area::thing (letters, digits, _ and ::)")
        if n in seen:
            raise PackError(f"{where}: duplicate name {n}")
        seen.add(n)
        if "literal" in s:
            if s["literal"] is not True:
                raise PackError(f"{where}: \"literal\" is true or left out")
            literals.append(n)  # a constant from the mod's source kept in the list: no signature, no id
            continue
        kind = s.get("kind", "")
        if kind not in SITE_KINDS:
            raise PackError(f"{where}: kind must be one of {', '.join(SITE_KINDS)}")
        verify = s.get("verify", "none")
        if verify not in VERIFY or (verify == "body" and kind not in ("function", "code")):
            raise PackError(f"{where}: verify must be \"none\", or \"body\" for a function or code site")
        base = _int(s["base"]) if "base" in s else None
        if base is not None and (kind != "data" or "ref" in s or not 0 <= base < _int(s["rva"])):
            raise PackError(f"{where}: \"base\" is for a data site without \"ref\", and must be below its rva")
        vt, slot, off = s.get("vtable", ""), s.get("slot", -1), _int(s.get("offset", 0))
        if (vt or "slot" in s or "offset" in s) and (
                kind not in ("function", "code") or not vt or not isinstance(slot, int) or not 0 <= slot < 4096
                or off < 0 or (kind == "function" and off)):
            raise PackError(f"{where}: \"vtable\" and \"slot\" go together on a function or code site, with a slot "
                            "from 0, and \"offset\" only on a code site")
        sites.append(Site(n, _int(s["rva"]), kind, verify, _int(s["ref"]) if "ref" in s else None,
                          s.get("rtti", ""), s.get("todo", ""), base, vt, slot, off))
    if not sites:
        raise PackError(f"{path}: no sites" + (" (only literals)" if literals else ""))
    kinds = {x.name: x.kind for x in sites}
    for x in sites:
        if x.vtable and kinds.get(x.vtable) not in ("vtable", "data"):
            raise PackError(f"{path}: {x.name}: \"vtable\" must name a vtable or data site of this pack, not "
                            f"{x.vtable!r}")
    return PackSpec(name, ref["build"], _int(ref["pe_timestamp"]), _int(ref["size_of_image"]), sites, path.parent,
                    literals)


# --- Masked function bodies ---------------------------------------------------------------------------

def fingerprint(md, img: pe.Image, start: int, end: int) -> str:
    """SHA-256 of a function's instructions with call/jump targets, RIP-relative displacements and 64-bit
    constants masked: equal when a rebuild only moved code and data, different when the code changed."""
    h = hashlib.sha256()
    pos = start
    while pos < end:
        insn = next(md.disasm(img.data[pos : min(end, pos + 15)], pos), None)
        if insn is None:  # bytes capstone can't decode (data in code): hash them as they are
            h.update(b"\x01" + img.data[pos : pos + 1])
            pos += 1
            continue
        toks = _insn_tokens(insn)
        h.update(bytes([len(toks)]) + bytes(0xFF if t is None else t for t in toks)
                 + bytes(t is None for t in toks))
        pos += insn.size
    return h.hexdigest()


def fingerprint_parts(md, img: pe.Image, parts: list[tuple[int, int]]) -> str:
    """`fingerprint` of a function made of several ranges (see Functions.parts). For one range it is that
    range's fingerprint, so a function that isn't split has the same one as before parts were counted."""
    if len(parts) == 1:
        return fingerprint(md, img, *parts[0])
    return hashlib.sha256("|".join(fingerprint(md, img, b, e) for b, e in parts).encode()).hexdigest()


def body_entry(md, img: pe.Image, funcs: Functions, start: int, site: int, check: str = "body") -> dict | None:
    """The fingerprints.json entry for a site at `site` in the function that starts at `start`: every
    range of the function is hashed, and for a site in a chained part, which part and where in it, so a
    part that moved against the function's start counts as changed. None if the function has no body
    the tool can read. `check` is "body" ("verify": "body") or "slot" (see `resolve`)."""
    parts = _parts(funcs, img, start)
    if not parts:
        return None
    e = {"function_offset": site - start, "size": sum(b - a for a, b in parts),
         "masked_sha256": fingerprint_parts(md, img, parts), "parts": len(parts)}
    k = next((i for i, (a, b) in enumerate(parts) if a <= site < b), 0)
    if k:
        e["part"], e["part_offset"] = k, site - parts[k][0]
    if check != "body":
        e["check"] = check
    return e


def _rip_operand(md, img: pe.Image, at: int) -> tuple[int, int, int] | None:
    """(displacement offset, instruction length, target) of the RIP-relative operand at `at`."""
    from capstone import x86

    insn = next(md.disasm(img.data[at : at + 15], at), None)
    if insn is None or insn.disp_size != 4:
        return None
    if not any(o.type == x86.X86_OP_MEM and o.mem.base == x86.X86_REG_RIP for o in insn.operands):
        return None
    rel = struct.unpack_from("<i", insn.bytes, insn.disp_offset)[0]
    return insn.disp_offset, insn.size, insn.address + insn.size + rel


# --- sign ---------------------------------------------------------------------------------------------

@dataclass
class SignResult:
    symbols: list[dict] = field(default_factory=list)
    values: dict[int, int] = field(default_factory=dict)
    fingerprints: dict[int, dict] = field(default_factory=dict)
    failed: list[tuple[str, str]] = field(default_factory=list)


def _ids(spec: PackSpec, lock: dict[int, dict]) -> dict[str, int]:
    by_name = {v["name"]: k for k, v in lock.items()}
    nxt = max(lock, default=0) + 1
    out = {}
    for s in spec.sites:
        if s.name in by_name:
            was = lock[by_name[s.name]]["kind"]
            if was != s.kind:
                raise PackError(f"{s.name} was a {was} site and is now {s.kind}: an id never changes meaning, so give "
                                "the site a new name")
            out[s.name] = by_name[s.name]
        else:
            out[s.name] = nxt
            nxt += 1
    return out


def _load_lock(db_dir: Path) -> dict[int, dict]:
    p = db_dir / "ids.lock.json"
    if not p.exists():
        return {}
    return {int(k): v for k, v in json.loads(p.read_text(encoding="utf-8"))["ids"].items()}


def _numpy():
    try:
        import numpy as np
    except ImportError as e:
        raise PackError("finding sites through the code that uses them needs numpy: run `pip install numpy`") from e
    return np


def _rel32_hits(img: pe.Image, targets: set[int], window: int = 0) -> dict[int, list[tuple[int, int]]]:
    """Every place in the scanned sections that reads as a rel32 landing on a target, or up to `window`
    bytes before one: address it lands on -> [(rel32 position, bytes after it in the instruction)].
    One pass with numpy; most hits are not instructions, so check each with _ref_insn."""
    np = _numpy()
    want = np.array(sorted(targets), dtype=np.int64)
    lo, hi = int(want[0]) - window, int(want[-1])
    out: dict[int, list[tuple[int, int]]] = {}
    chunk = 1 << 24
    for start, end in img.scan_ranges():
        for c in range(start, end - 3, chunk):
            for r in range(4):  # the 4-byte values at c+r, c+r+4, ...
                n = (min(chunk, end - 3 - c) - r + 3) // 4
                if n <= 0:
                    continue
                v = np.frombuffer(img.data, dtype="<i4", count=n, offset=c + r).astype(np.int64)
                pos = np.arange(c + r, c + r + 4 * n, 4, dtype=np.int64)
                t = pos + 4 + v
                for k in (0, 1, 2, 4):  # an immediate of k bytes may follow the displacement
                    tk = t + k
                    idx = np.nonzero((tk >= lo) & (tk <= hi))[0]
                    if not len(idx):
                        continue
                    i = np.searchsorted(want, tk[idx])
                    gap = want[np.minimum(i, len(want) - 1)] - tk[idx]
                    for j in idx[(i < len(want)) & (gap >= 0) & (gap <= window)]:
                        out.setdefault(int(tk[j]), []).append((int(pos[j]), k))
    return out


def _ref_insn(md, img: pe.Image, p: int, k: int) -> tuple[int, int, int, bool] | None:
    """The instruction whose rel32 is at p, followed by k more bytes: (its rva, offset of the rel32 in it,
    length, is a call or jump), or None when no instruction has a rel32 there."""
    from capstone import x86

    for at in range(p - 1, max(p - 12, -1), -1):
        insn = next(md.disasm(img.data[at : at + 15], at), None)
        if insn is None or at + insn.size != p + 4 + k or (p - at, 4) not in _wild_ranges(insn, wild_rel8=False, wild_stack=False):
            continue
        return at, p - at, insn.size, bool(set(insn.groups) & {x86.X86_GRP_JUMP, x86.X86_GRP_CALL})
    return None


def find_references(md, img: pe.Image, targets: set[int]) -> dict[int, list[tuple[int, int, int, bool]]]:
    """The instructions in the scanned sections that reach each target through a rel32: calls, jumps and
    RIP-relative operands. target -> [(instruction rva, offset of the rel32 in it, length, is a branch)]."""
    out: dict[int, list[tuple[int, int, int, bool]]] = {t: [] for t in targets}
    if not targets:
        return out
    for target, hits in _rel32_hits(img, targets).items():
        for p, k in hits:
            r = _ref_insn(md, img, p, k)
            if r:
                out[target].append(r)
    return out


def nearest_used(md, img: pe.Image, targets: set[int], funcs: Functions, window: int = 0x1000,
                 real: "Boundaries | None" = None) -> dict[int, int]:
    """For each target, the nearest address at most `window` bytes before it that an instruction reaches
    through a rel32: for a variable no code uses directly, the start of the bigger global it may be in.
    The instruction has to be one the game's code really has (four bytes inside another instruction
    often read as one), so the hint names a global the game uses."""
    if not targets:
        return {}
    real = real or Boundaries(md, img, funcs)
    hits = _rel32_hits(img, targets, window)
    used = sorted(hits)
    out = {}
    for t in targets:
        i = bisect.bisect_left(used, t) - 1
        while i >= 0 and t - used[i] <= window:
            refs = (_ref_insn(md, img, p, k) for p, k in hits[used[i]])
            if any(r and real.instruction(r[0], r[0] + r[2]) for r in refs):
                out[t] = used[i]
                break
            i -= 1
    return out


class Boundaries:
    """Whether a run of bytes is an instruction the game's code really has. Four bytes inside another
    instruction often read as one with a rel32 (a jump, a call, a RIP-relative operand), and a signature
    anchored on such bytes matches junk: it holds on the build it was made on and gives a wrong address,
    or none, on the next. The code around the bytes is decoded from the start of the .pdata range or leaf
    function it is in, once per function. Bytes in neither are not counted: x64 code outside both is rare,
    and decoding it from a guessed start is how junk gets in."""

    def __init__(self, md, img: pe.Image, funcs: Functions):
        self.md, self.img, self.funcs = md, img, funcs
        self.blocks: dict[int, dict[int, int]] = {}  # block start -> {instruction end: its start}

    def _block(self, at: int) -> tuple[int, int] | None:
        f = self.funcs
        i = bisect.bisect_right(f.begins, at) - 1
        if i >= 0 and at < f.ends[i]:
            return f.begins[i], f.ends[i]  # the range itself, also for a chained part of a function
        leaf = f.containing(at)  # a CodeMap leaf function
        if leaf is None:
            return None
        nxt = f.begins[i + 1] if i + 1 < len(f.begins) else len(self.img.data)
        return leaf, min(nxt, leaf + LEAF_MAX + 16)

    def instruction(self, at: int, end: int) -> bool:
        """Whether an instruction of the game's code ends at `end` and starts at `at` or before it (a
        prefix such as REX)."""
        b = self._block(at)
        if b is None:
            return False
        start, stop = b
        ends = self.blocks.get(start)
        if ends is None or (ends and max(ends) < end and stop > max(ends)):
            ends = {}
            for insn in self.md.disasm(self.img.data[start:max(stop, end)], start):
                ends[insn.address + insn.size] = insn.address
            self.blocks[start] = ends
        return end in ends and ends[end] <= at

    def starts(self, at: int, end: int) -> bool:
        """Whether an instruction of the game's code runs from `at` to `end`, or starts before `at` with
        only prefixes (REX, operand size, rep) in between."""
        if not self.instruction(at, end):
            return False
        start = self.blocks[self._block(at)[0]][end]
        return all(0x40 <= b <= 0x4F or b in (0x66, 0x67, 0xF2, 0xF3) for b in self.img.data[start:at])


LEAF_MAX = 0x1000  # how far into a leaf function a site may be


class CodeMap(Functions):
    """The functions in .pdata, plus the leaf functions it leaves out (a function that needs no stack
    frame has no unwind data). The start of a leaf function is a call target, or code that a pointer in
    the data sections points to (a vtable slot, a table of callbacks), that isn't inside a .pdata function
    and comes right after padding, a ret or the end of a .pdata function. It ends at the padding
    (int3 int3) after it."""

    def __init__(self, img: pe.Image):
        super().__init__(img)
        self.img = img
        self.data = img.data
        self.leaves: list[int] = []
        self._held = self._held_at = None
        try:
            np = _numpy()
        except PackError:
            return
        d = np.frombuffer(img.data, dtype=np.uint8)
        begins, ends = np.array(self.begins, dtype=np.int64), np.array(self.ends, dtype=np.int64)
        code = img.scan_ranges()

        def outside_pdata(t):
            if len(begins):
                i = np.searchsorted(begins, t, side="right") - 1
                t = t[(i < 0) | (t >= ends[np.maximum(i, 0)])]
            return t

        found = set()
        for lo, hi in code:
            p = np.nonzero(d[lo : hi - 4] == 0xE8)[0].astype(np.int64) + lo
            rel = (d[p + 1].astype(np.int64) | d[p + 2].astype(np.int64) << 8 | d[p + 3].astype(np.int64) << 16
                   | d[p + 4].astype(np.int64) << 24)
            t = p + 5 + np.where(rel >= 1 << 31, rel - (1 << 32), rel)
            t = np.unique(t[(t > lo) & (t < hi)])
            t = t[np.isin(d[t - 1], (0xCC, 0xC3))]
            found.update(int(x) for x in outside_pdata(t))
        # Every 8-byte pointer to code in the data sections, sorted by what it points to.
        base = np.uint64(header_base(img))
        held, held_at = [], []
        for lo, hi in _data_ranges(img):
            lo8 = (lo + 7) // 8 * 8
            n = (min(hi, len(img.data)) - lo8) // 8
            if n <= 0:
                continue
            w = np.frombuffer(img.data, dtype="<u8", count=n, offset=lo8) - base  # wraps below the base
            ok = np.zeros(n, dtype=bool)
            for clo, chi in code:
                ok |= (w >= clo) & (w < chi)
            idx = np.nonzero(ok)[0]
            held.append(w[idx].astype(np.int64))
            held_at.append(idx.astype(np.int64) * 8 + lo8)
        if held:
            t, at = np.concatenate(held), np.concatenate(held_at)
            order = np.argsort(t, kind="stable")
            self._held, self._held_at = t[order], at[order]
            u = np.unique(self._held)
            u = u[u > 0]
            u = u[np.isin(d[u - 1], (0xCC, 0xC3)) | np.isin(u, ends)]
            found.update(int(x) for x in outside_pdata(u))
        self.leaves = sorted(found)

    def holders(self, rva: int) -> list[int]:
        """Where the data sections hold a pointer to `rva`."""
        if self._held is None:
            return []
        np = _numpy()
        i, j = np.searchsorted(self._held, rva, "left"), np.searchsorted(self._held, rva, "right")
        return [int(x) for x in self._held_at[i:j]]

    def is_code_pointer(self, at: int) -> bool:
        if not self.img.contains(at, 8):
            return False
        t = struct.unpack_from("<Q", self.data, at)[0] - header_base(self.img)
        return any(lo <= t < hi for lo, hi in self.img.scan_ranges())

    def table_start(self, at: int) -> int:
        """The start of the run of code pointers that holds the one at `at` (a vtable, a table of callbacks)."""
        q = at
        while q - at > -8 * 4096 and self.is_code_pointer(q - 8):
            q -= 8
        return q

    def rtti_name(self, table: int) -> str | None:
        """The decorated class name, when `table` is a class's primary vtable with RTTI (slot -1 holds its
        complete object locator)."""
        if not self.img.contains(table - 8, 8):
            return None
        col = struct.unpack_from("<Q", self.data, table - 8)[0] - header_base(self.img)
        if not self.img.contains(col, 24):
            return None
        sig, offset, _, td, _, self_rva = struct.unpack_from("<6I", self.data, col)
        if (sig, offset, self_rva) != (1, 0, col):
            return None
        return _read_name(self.data, td)

    def containing(self, rva: int) -> int | None:
        start = super().containing(rva)
        if start is not None:
            return start
        i = bisect.bisect_right(self.leaves, rva) - 1
        if i < 0 or rva - self.leaves[i] > LEAF_MAX:
            return None
        j = bisect.bisect_right(self.begins, rva) - 1
        if j >= 0 and self.begins[j] > self.leaves[i]:
            return None  # a .pdata function starts in between
        if b"\xCC\xCC" in self.data[self.leaves[i] : rva + 2]:
            return None  # past the function's end
        return self.leaves[i]


def sign(spec: PackSpec, img: pe.Image, log=print, md=None, funcs: "CodeMap | None" = None) -> SignResult:
    """Writes a signature for every site of the pack, from the reference build's image.

    A site gets the first of these that matches exactly once and leads back to it:
    - its own bytes (or an instruction up to 64 bytes before it in its function, plus an offset);
    - for a site inside a function: the function's signature plus the site's offset in it. Always so
      for "verify": "body", so the body check covers the place the site was found;
    - for a function or global whose own bytes aren't unique (a short function the game has several
      identical copies of, a variable): an instruction that calls, jumps to or reads it, plus the
      rel32 operand that leads from there to it;
    - for code that only a pointer in a table leads to (a virtual function, a callback): the table, by
      its class's RTTI name or through an instruction that uses it, then `ptr` to the pointer in it;
    - else an instruction that uses it, found through the function it is in (by that function's own
      bytes or its callers) plus its distance from the function's start, checked with `expect`.
    A function is one in .pdata, or a leaf function that has no entry there (see CodeMap). `md` and `funcs`
    (a CodeMap of `img`) can be passed in when the caller already has them (`cdal patch-analyze`).
    """
    if (img.timestamp, img.size_of_image) != (spec.pe_timestamp, spec.size_of_image):
        raise PackError(f"the image is not the pack's reference build {spec.build} (timestamp "
                        f"0x{img.timestamp:08X}, SizeOfImage 0x{img.size_of_image:X})")
    md = md or _disassembler()
    if md is None:
        raise PackError("capstone is not installed: run `pip install capstone`")
    funcs = funcs if funcs is not None else CodeMap(img)
    real = Boundaries(md, img, funcs)

    def users(rs, n: int):
        """The first n of these references that are instructions the game really has."""
        return list(islice((r for r in rs if real.instruction(r[0], r[0] + r[2])), n))
    db_dir = spec.root / "db"
    lock = _load_lock(db_dir)
    ids = _ids(spec, lock)
    res = SignResult()

    def leads_to(pattern: str, ops: list[str], target: int) -> bool:
        r = resolve_signature(img, pattern, parse_ops(ops))
        return r.ok and r.value == target

    # 1. What each site is anchored on: its own bytes where that's enough, else a target (a function
    #    start or a global) that has to be found first.
    plan: dict[str, tuple] = {}
    anchors: set[int] = set()
    code_anchors: set[int] = set()  # anchors that are code, so their own bytes may do
    for s in spec.sites:
        not_address = _not_an_address(md, img, real, s)
        if s.todo:
            plan[s.name] = ("fail", f"skipped until its \"todo\" is dealt with: {s.todo}")
        elif not img.contains(s.rva, 1):
            plan[s.name] = ("fail", "address outside the image" + LITERAL_HINT)
        elif not_address:
            plan[s.name] = ("fail", not_address + LITERAL_HINT)
        elif s.vtable:
            vt = next(x for x in spec.sites if x.name == s.vtable)
            at = vt.rva + 8 * s.slot
            held = struct.unpack_from("<Q", img.data, at)[0] - header_base(img) if img.contains(at, 8) else None
            if held is None or held + s.offset != s.rva:
                where = "the site" if not s.offset else f"0x{s.rva - s.offset:X}, the site minus its offset"
                plan[s.name] = ("fail", f"slot {s.slot} of {s.vtable} holds "
                                        f"{'nothing' if held is None else f'0x{held:X}'}, not {where}")
            elif s.verify == "body" and _body(funcs, img, held) is None:
                plan[s.name] = ("fail", "\"verify\": \"body\" needs a function in the exception table (.pdata), or a "
                                        "short one that ends at padding")
            else:
                plan[s.name] = ("slot", s.vtable)
        elif s.kind == "vtable":
            if not s.rtti:
                plan[s.name] = ("fail", "a vtable site needs \"rtti\", its class's decorated name")
            else:
                r = resolve_signature(img, "rtti " + s.rtti, [])
                plan[s.name] = (("sig", "rtti " + s.rtti, []) if r.ok and r.value == s.rva else
                                ("fail", f"rtti name leads to {('0x%X' % r.value) if r.ok else r.error}, not the site"))
        elif s.kind == "data" and s.base is not None:
            plan[s.name] = ("anchor", s.base, s.rva - s.base)  # the base, found like a global, plus the offset
            anchors.add(s.base)
        elif s.kind == "data":
            op = _rip_operand(md, img, s.ref) if s.ref is not None else None
            sig = make_signature(md, img, s.ref, funcs, struct_fallback=True) if op and op[2] == s.rva else None
            if sig:
                plan[s.name] = ("sig", sig.pattern, sig.ops + [f"rip {op[0]} {op[1]}"])
            else:
                plan[s.name] = ("anchor", s.rva, 0)  # found through an instruction that uses it
                anchors.add(s.rva)
        else:
            start = funcs.containing(s.rva)
            if s.verify == "body" and (start is None or _body(funcs, img, start) is None):
                plan[s.name] = ("fail", "\"verify\": \"body\" needs the site to be inside a function in the "
                                        "exception table (.pdata), or a short one that ends at padding")
                continue
            sig = None if s.verify == "body" else \
                make_signature(md, img, s.rva, funcs, struct_fallback=s.kind == "function")
            if sig:
                plan[s.name] = ("sig", sig.pattern, sig.ops)
            else:
                # Through the function it's in, else through a jump straight to it.
                t = s.rva if start is None else start
                plan[s.name] = ("anchor", t, s.rva - t)
                anchors.update((t, s.rva))
                code_anchors.update((t, s.rva))

    # 2. Find each anchor: by its own bytes, else through the code that uses it (one pass for all).
    found: dict[int, tuple[str, list[str]] | None] = {}
    rest = set()
    for t in sorted(anchors):
        sig = make_signature(md, img, t, None) if t in code_anchors else None
        found[t] = (sig.pattern, sig.ops) if sig else None
        if found[t] is None:
            rest.add(t)
    clock = time.monotonic()
    refs = find_references(md, img, rest) if rest else {}
    if rest:
        log(f"  Looked for the code that uses {len(rest)} sites in {time.monotonic() - clock:.0f} s")
    for t in sorted(rest):
        # Calls and jumps first: a function's callers rarely change. Then reads and writes.
        for at, off, size, _ in users(sorted(refs[t], key=lambda r: (not r[3], r[0])), 16):
            # an instruction that uses a global or calls a function: its own field displacements may go (the
            # site is the global or the function, not a field); a code site's anchor keeps them (PF-005)
            sig = make_signature(md, img, at, funcs, struct_fallback=t not in code_anchors)
            if sig and leads_to(sig.pattern, sig.ops + [f"rip {off} {size}"], t):
                found[t] = (sig.pattern, sig.ops + [f"rip {off} {size}"])
                break

    # Code that only a table of pointers leads to (a vtable, a table of callbacks): the table, found by its
    # class's RTTI name or through the code that uses it, then the pointer in it.
    rtti_cache: dict[str, object] = {}

    def through_rtti(name: str, ops: list[str], target: int) -> bool:
        if name not in rtti_cache:
            rtti_cache[name] = resolve_signature(img, "rtti " + name, [])
        r = rtti_cache[name]
        if not r.ok:
            return False
        r = run_ops(img, r.value, parse_ops(ops))
        return r.ok and r.value == target

    tables: dict[int, list[tuple[int, int]]] = {}  # anchor -> (table, where in it the pointer is)
    for t in sorted(x for x in rest if not found[x] and x in code_anchors):
        for at in funcs.holders(t)[:8]:
            q = funcs.table_start(at)
            name = funcs.rtti_name(q)
            if name and through_rtti(name, [f"ptr {at - q:#x}"], t):
                found[t] = ("rtti " + name, [f"ptr {at - q:#x}"])
                break
            tables.setdefault(t, []).extend([(q, at)] + ([(at, at)] if at != q else []))
    want = {q for t, cands in tables.items() if not found[t] for q, _ in cands}
    if want:
        clock = time.monotonic()
        trefs = find_references(md, img, want)
        log(f"  Looked for the code that uses {len(want)} tables of pointers in {time.monotonic() - clock:.0f} s")
        for t, cands in tables.items():
            for q, at in cands:
                if found[t]:
                    break
                for ref, off, size, _ in users(sorted(trefs[q], key=lambda r: r[0]), 16):
                    sig = make_signature(md, img, ref, funcs)
                    ops = sig.ops + [f"rip {off} {size}", f"ptr {at - q:#x}"] if sig else []
                    if sig and leads_to(sig.pattern, ops, t):
                        found[t] = (sig.pattern, ops)
                        break

    # Still not found: through the function that holds an instruction using it. That function is found by
    # its own bytes or through its callers, then the instruction by its distance from the function's start,
    # checked with `expect` so a function that changed gives no value instead of a wrong one.
    via: dict[int, list[tuple[int, int, int, int]]] = {}  # anchor -> (function, instruction, rel32 offset, length)
    for t in sorted(x for x in rest if not found[x]):
        for at, off, size, _ in users(sorted(refs[t], key=lambda r: (not r[3], r[0])), 8):
            f = funcs.containing(at)
            if f is not None and f != at:
                via.setdefault(t, []).append((f, at, off, size))
    fsig: dict[int, tuple[str, list[str]] | None] = {}

    def through_function(t: int) -> None:
        for f, at, off, size in via[t]:
            if f not in fsig:
                sig = make_signature(md, img, f, None)
                fsig[f] = (sig.pattern, sig.ops) if sig else None
            if fsig[f]:
                insn = next(md.disasm(img.data[at : at + 15], at))
                ops = fsig[f][1] + [f"add {at - f:#x}", f"expect {Pattern(tuple(_insn_tokens(insn)))}",
                                    f"rip {off} {size}"]
                if leads_to(fsig[f][0], ops, t):
                    found[t] = (fsig[f][0], ops)
                    return

    for t in via:
        through_function(t)
    # Functions without a unique start of their own: through their callers, in one pass.
    callers = {f for t, v in via.items() if not found[t] for f, *_ in v if fsig.get(f, 0) is None}
    if callers:
        clock = time.monotonic()
        crefs = find_references(md, img, callers)
        log(f"  Looked for the callers of {len(callers)} functions in {time.monotonic() - clock:.0f} s")
        for f in sorted(callers):
            for at, off, size, _ in users(sorted(crefs[f], key=lambda r: (not r[3], r[0])), 8):
                sig = make_signature(md, img, at, funcs)
                if sig and leads_to(sig.pattern, sig.ops + [f"rip {off} {size}"], f):
                    fsig[f] = (sig.pattern, sig.ops + [f"rip {off} {size}"])
                    break
        for t in via:
            if not found[t]:
                through_function(t)

    # Globals that no code uses directly: the nearest one before them that it does, for the message.
    unused = nearest_used(md, img, {t for t in rest if not found[t] and not users(refs[t], 1) and t not in code_anchors}, funcs, real=real)

    # 3. Each site's signature, checked to lead back to it.
    syms: dict[str, dict] = {}
    for s in spec.sites:
        sid = ids[s.name]
        step = plan[s.name]
        pattern, ops, why = None, [], ""
        if step[0] == "fail":
            why = step[1]
        elif step[0] == "slot":
            pass  # after its vtable, below
        elif step[0] == "sig":
            pattern, ops = step[1], step[2]
        else:
            _, t, add = step
            if not found.get(t) and s.kind != "data" and found.get(s.rva):
                t, add = s.rva, 0
            if found.get(t):
                pattern, ops = found[t][0], found[t][1] + ([f"add {add:#x}"] if add else [])
            else:
                why = _why_not_found(s, t, len(users(refs.get(t, ()), 1 << 30)), funcs, unused.get(t))
        if pattern and s.verify == "body":
            start = s.rva - (step[2] if step[0] == "anchor" else 0)
            e = body_entry(md, img, funcs, start, s.rva)
            if e is None:
                pattern, why = None, "the function's range isn't in the exception table, nor does it end at padding"
            else:
                res.fingerprints[sid] = e
        if pattern and not leads_to(pattern, ops, s.rva):
            pattern, why = None, "the written signature doesn't lead back to the site"
            res.fingerprints.pop(sid, None)
        if pattern and s.verify != "body" and any(o.startswith("ptr ") for o in ops):
            # Read from a table of pointers: check on each build that the slot still holds this function.
            _slot_check(res, sid, md, img, funcs, ops, s.rva)
        sym = {"id": sid, "name": s.name, "kind": s.kind, "signatures": []}
        syms[s.name] = sym
        if pattern:
            sym["signatures"].append({"pattern": pattern, "ops": ops, "source": f"cdal pack sign, {spec.build}"})
            res.values[sid] = s.rva
        elif step[0] != "slot":
            res.failed.append((s.name, why))
            log(f"  FAIL  {s.name}: {why}")
        res.symbols.append(sym)
    # Functions read from a vtable slot: the vtable's signature, then the pointer in the slot.
    for s in spec.sites:
        if plan[s.name][0] != "slot":
            continue
        sid = ids[s.name]
        vt = syms[s.vtable]["signatures"]
        ops = (vt[0]["ops"] + [f"ptr {8 * s.slot:#x}"] + ([f"add {s.offset:#x}"] if s.offset else [])) if vt else []
        if not vt or not leads_to(vt[0]["pattern"], ops, s.rva):
            why = (f"its vtable {s.vtable} has no signature" if not vt else
                   "the written signature doesn't lead back to the site")
            res.failed.append((s.name, why))
            log(f"  FAIL  {s.name}: {why}")
            continue
        syms[s.name]["signatures"].append({"pattern": vt[0]["pattern"], "ops": ops,
                                           "source": f"cdal pack sign, {spec.build}"})
        res.values[sid] = s.rva
        if s.verify == "body":
            res.fingerprints[sid] = body_entry(md, img, funcs, s.rva - s.offset, s.rva)
        else:
            _slot_check(res, sid, md, img, funcs, ops, s.rva)
    return res


def _slot_check(res: SignResult, sid: int, md, img: pe.Image, funcs: Functions, ops: list[str], site: int) -> None:
    """A "slot" entry for a site read from a table of pointers without "verify": "body": the function the
    slot holds on the reference build, so `resolve` can tell when the table moved its slots (the same
    pattern then reads a neighbour). Only for code, and only after the last `ptr` (plus an `add`)."""
    tail = ops[max(i for i, o in enumerate(ops) if o.startswith("ptr ")) + 1:]
    if any(not o.startswith("add ") for o in tail):
        return
    start = site - sum(int(o.split()[1], 0) for o in tail)
    if not any(lo <= start < hi for lo, hi in img.scan_ranges()):
        return  # a table of data, not of code
    e = body_entry(md, img, funcs, start, site, check="slot")
    if e is not None:
        res.fingerprints[sid] = e


LITERAL_HINT = (". If it is a constant from the mod's source (a key, a flag, an id), not an address, remove it "
                "or mark it \"literal\": true")


def _not_an_address(md, img: pe.Image, real: Boundaries, s: Site) -> str:
    """Why `s.rva` can't be the place its kind says, or "". A number from a mod's headers that is a key or
    a flag can still be inside the image, and a signature written for it finds some unrelated code: one
    that held on the reference build and gives a wrong address on the next."""
    if not img.contains(s.rva, 1):
        return ""
    sec = next((x for x in img.sections if x.rva <= s.rva < x.rva + x.size), None)
    if img.sections and sec is None:
        return f"0x{s.rva:X} is in no section of the exe (in its headers or a gap)"
    if s.kind in ("function", "code") and s.vtable == "":
        if not any(lo <= s.rva < hi for lo, hi in img.scan_ranges()):
            return f"0x{s.rva:X} is in {sec.name if sec else 'the image'}, which holds no code"
        insn = next(md.disasm(img.data[s.rva : s.rva + 15], s.rva), None)
        if real._block(s.rva) is not None and (insn is None or not real.starts(s.rva, s.rva + insn.size)):
            return f"0x{s.rva:X} is not the start of an instruction of the function it is in"
    return ""


def _why_not_found(s: Site, t: int, uses: int, funcs: CodeMap, near: int | None) -> str:
    """The FAIL message for a site whose anchor `t` wasn't found, with what the author can do."""
    if s.kind == "data":
        what = "it" if t == s.rva else f"its base 0x{t:X}"
        if uses:
            return f"none of the {uses} instructions that read or write {what} has a unique pattern"
        if near is not None:
            return (f"no instruction reads or writes {what} directly. Code uses 0x{near:X}, {t - near:#x} bytes "
                    f"before it: if it's a field of that global or vtable, add \"base\": \"0x{near:X}\" to the site")
        return f"no instruction reads or writes {what} directly, nor anything up to 4 KB before it"
    if t != s.rva:
        what = f"the function at 0x{t:X} it is in" + ("" if funcs.bounds(t) else " (a leaf function without .pdata)")
    elif funcs.containing(s.rva) is None:
        return ("no unique pattern within 64 bytes, and it is in no function the tool can find (not in .pdata, and "
                "no call leads to the code before it), so check the address" + ("" if not uses else
                f"; {uses} instructions jump to it, none with a unique pattern"))
    else:
        what = "the site"
    held = funcs.holders(t)
    if not uses and held:
        return (f"no unique pattern for {what}, and no instruction calls or uses it. Pointers to it are held at "
                + ", ".join(f"0x{h:X}" for h in held[:3]) + (", ..." if len(held) > 3 else "")
                + ", in tables that have no RTTI and no code with a unique pattern uses")
    if not uses:
        return f"no unique pattern for {what}, and no instruction calls or uses it (a virtual function?)"
    return f"no unique pattern for {what}, nor at any of the {uses} instructions that call or use it"


def write_signed(spec: PackSpec, res: SignResult) -> None:
    db_dir = spec.root / "db"
    (db_dir / "symbols").mkdir(parents=True, exist_ok=True)
    (db_dir / "builds").mkdir(parents=True, exist_ok=True)
    lock = _load_lock(db_dir)
    names = {s["name"] for s in res.symbols}
    symbols = list(res.symbols)
    # Sites that left the list keep their id, retired, so an id never changes meaning.
    for lid, info in sorted(lock.items()):
        if info["name"] not in names:
            symbols.append({"id": lid, "name": info["name"], "kind": info["kind"], "retired": True, "signatures": []})
    symbols.sort(key=lambda s: s["id"])
    for s in symbols:
        lock[s["id"]] = {"name": s["name"], "kind": s["kind"]}
    _write_json(db_dir / "symbols" / "pack.json", {"pack": spec.name, "symbols": symbols})
    _write_json(db_dir / "ids.lock.json", {"comment": "Every id this pack ever assigned. Maintained by `cdal pack sign`.",
                                           "ids": {str(k): lock[k] for k in sorted(lock)}})
    _write_json(db_dir / "fingerprints.json",
                {"reference": spec.build, "sites": {str(k): v for k, v in sorted(res.fingerprints.items())}})
    _write_build(db_dir, spec.build, spec.pe_timestamp, spec.size_of_image,
                 {sid: (v, "verified") for sid, v in res.values.items()}, {"source": "cdal pack sign"})


def _write_json(path: Path, doc: dict) -> None:
    path.write_text(json.dumps(doc, indent=2) + "\n", encoding="utf-8", newline="\n")


def _write_build(db_dir: Path, build: str, ts: int, size: int, values: dict[int, tuple[int, str]], meta: dict) -> Path:
    doc = {"build": build, "pe_timestamp": f"0x{ts:08X}", "size_of_image": f"0x{size:X}", **meta,
           "values": {str(k): {"value": f"0x{v:X}", "status": st} for k, (v, st) in sorted(values.items())}}
    p = db_dir / "builds" / f"{build}.json"
    _write_json(p, doc)
    return p


# --- resolve ------------------------------------------------------------------------------------------

@dataclass
class ResolveResult:
    verified: dict[int, int] = field(default_factory=dict)   # found, and the body matches the reference
    found: dict[int, int] = field(default_factory=dict)      # found; no body check was asked for
    changed: dict[int, int] = field(default_factory=dict)    # found, but the function's code changed
    failed: dict[int, str] = field(default_factory=dict)
    # Read from a table of pointers (a vtable slot) with no "verify": "body", and the function there isn't
    # the reference one: changed code, or another function in that slot. Published, but the author checks.
    unverified: dict[int, int] = field(default_factory=dict)


def resolve(db_dir: Path, img: pe.Image) -> ResolveResult:
    """Finds every site of a signed pack in another build. One scan per distinct pattern."""
    db = sourcedb.load(db_dir)
    fps = {}
    fp_path = db_dir / "fingerprints.json"
    if fp_path.exists():
        fps = {int(k): v for k, v in json.loads(fp_path.read_text(encoding="utf-8"))["sites"].items()}
    md = _disassembler() if fps else None
    if fps and md is None:
        raise PackError("this pack checks function bodies: run `pip install capstone`")
    funcs = Functions(img) if fps else None
    hits = {}  # pattern -> its Resolution without ops
    out = ResolveResult()
    bodies: dict[int, tuple[int, str] | None] = {}  # function start -> (size, masked hash) on this image
    for s in sorted(db.symbols, key=lambda s: s.id):
        if s.retired or not s.signatures:
            continue
        g = s.signatures[0]
        ops = parse_ops(g.ops)
        key = signature_text(g.pattern)
        if s.kind == "vtable" and any(uses_find_ptr(sig.ops) for sig in s.signatures):
            # A hand-written pack can supply several ways to find a table.
            # Check every one before recording a value for an exact-build file.
            results = [resolve_signature(img, sig.pattern, parse_ops(sig.ops), sig.index) for sig in s.signatures]
            r = sourcedb.scan_agreement(s, results)
            if r.ok:
                if funcs is None:
                    funcs = Functions(img)
                if funcs.containing(r.value) is not None:
                    out.failed[s.id] = "vtable lands inside a function"
                    continue
        elif key.startswith("rtti "):
            if key not in hits:
                hits[key] = resolve_signature(img, g.pattern, [])
            r = run_ops(img, hits[key].value, ops) if hits[key].ok else hits[key]
        elif g.index is not None:
            r = resolve_signature(img, g.pattern, ops, g.index)
        else:
            # Many sites share their function's pattern: scan for each pattern once.
            if key not in hits:
                hits[key] = resolve_signature(img, g.pattern, [])
            first = hits[key]
            if first.ok and not first.hooked:
                r = _apply(img, first.value, ops)
            elif first.ok:
                r = resolve_signature(img, g.pattern, ops)  # another mod's hook sits on it: full checks
            else:
                r = first
        if not r.ok:
            out.failed[s.id] = r.error
            continue
        fp = fps.get(s.id)
        if fp is None:
            out.found[s.id] = r.value
            continue

        def same_body(site: int) -> bool:
            """Whether the function `fp` describes, with the site at `site`, is the reference one."""
            start = site - fp["function_offset"]
            whole = "parts" in fp  # entries from before parts were counted hash the first range only
            if (start, whole) not in bodies:  # the body is shared; each site compares it with its own reference
                if whole:
                    parts = _parts(funcs, img, start)
                    bodies[start, whole] = (sum(b - a for a, b in parts), fingerprint_parts(md, img, parts),
                                            parts) if parts else None
                else:
                    b = _body(funcs, img, start)
                    bodies[start, whole] = (b[1] - b[0], fingerprint(md, img, *b), [b]) if b else None
            body = bodies[start, whole]
            if body is None or body[:2] != (fp["size"], fp["masked_sha256"]):
                return False
            # A site in a chained part: that part may have moved against the function's start.
            return "part" not in fp or (fp["part"] < len(body[2]) and body[2][fp["part"]][0] + fp["part_offset"] == site)

        if same_body(r.value):
            out.verified[s.id] = r.value
        elif fp.get("check") != "slot":
            out.changed[s.id] = r.value
        else:
            moved = _slot_moved(img, g, ops, hits, r.value, same_body)
            if moved:
                out.failed[s.id] = (f"the table moved its slots: the function this site had is {abs(moved)} slot"
                                    f"{'s' if abs(moved) > 1 else ''} {'later' if moved > 0 else 'earlier'} now, "
                                    "so the signature reads another one")
            else:
                out.unverified[s.id] = r.value
    return out


def _slot_moved(img: pe.Image, g, ops, hits: dict, value: int, same_body) -> int:
    """For a site read from a table of pointers whose function isn't the reference one: how many slots
    away the reference function is now (up to 4 either way), or 0 if it's in none of them."""
    i = max(k for k, op in enumerate(ops) if op.kind == "ptr")
    if g.index is not None:
        r = resolve_signature(img, g.pattern, ops[:i], g.index)
    else:
        first = hits.get(signature_text(g.pattern))
        if first is None or not first.ok:
            return 0
        r = run_ops(img, first.value, ops[:i])
    if not r.ok:
        return 0
    slot = r.value + ops[i].a
    shift = value - (struct.unpack_from("<Q", img.data, slot)[0] - header_base(img))  # the "add" after the ptr
    for d in (1, -1, 2, -2, 3, -3, 4, -4):
        at = slot + 8 * d
        if not img.contains(at, 8):
            continue
        t = struct.unpack_from("<Q", img.data, at)[0] - header_base(img)
        if 0 <= t < len(img.data) and same_body(t + shift):
            return d
    return 0


def _body(funcs: Functions, img: pe.Image, start: int) -> tuple[int, int] | None:
    """The first range of a function, for "verify": "body": its .pdata range, or for a function without
    one (a leaf function, or a jump thunk) the code up to the int3 padding after it, at most 4 KB."""
    b = funcs.bounds(start)
    if b is not None:
        return b
    end = img.data.find(b"\xCC\xCC", start, start + LEAF_MAX)
    return (start, end) if end > start else None


def _parts(funcs: Functions, img: pe.Image, start: int) -> list[tuple[int, int]]:
    """Every range of a function: its .pdata range and the parts chained to it, or a leaf function's body."""
    p = funcs.parts(start)
    if p:
        return p
    b = _body(funcs, img, start)
    return [b] if b else []


def _apply(img: pe.Image, at: int, ops):
    """Runs a recipe from a match already found (the pattern scan is shared between sites)."""
    from .pattern import _VALUE_OPS
    if any(op.kind in _VALUE_OPS for op in ops):
        from .pattern import Resolution
        return Resolution(False, error="packs have no read ops")
    return run_ops(img, at, ops)


def rebase(root: Path, img: pe.Image, build: str, res: ResolveResult, accept_changed: bool = False) -> tuple[Path, int]:
    """Moves pack.json to another build: each site's address becomes the one found there, so the author
    can fix the few that weren't found and sign on that build, instead of finding every address again.
    A site that wasn't found (or whose code changed, unless accept_changed) keeps its old address and
    gets a "todo" saying so; `sign` skips it until the author fixes the address and removes the todo.
    The old pack.json is kept as pack-<old build>.json. Returns (that path, number of todos)."""
    spec_path = root / "pack.json"
    doc = json.loads(spec_path.read_text(encoding="utf-8"))
    spec = load_spec(spec_path)
    db = sourcedb.load(root / "db")
    by_name = {s.name: s for s in db.symbols}
    found = {**res.verified, **res.found, **res.unverified, **(res.changed if accept_changed else {})}
    todos = 0
    for site, raw in zip(spec.sites, [r for r in doc["sites"] if not r.get("literal")]):
        sym = by_name.get(site.name)
        if sym is not None and sym.id in found:
            raw["rva"] = f"0x{found[sym.id]:X}"
            raw.pop("todo", None)
            if site.base is not None:
                raw["base"] = f"0x{found[sym.id] - (site.rva - site.base):X}"
            elif site.kind == "data" and sym.signatures:
                ops = list(sym.signatures[0].ops)
                r = resolve_signature(img, sym.signatures[0].pattern, parse_ops(ops[:-1]))  # the instruction itself
                if r.ok:
                    raw["ref"] = f"0x{r.value:X}"
            continue
        if raw.get("todo"):
            todos += 1
            continue
        why = ("its function's code changed" if sym is not None and sym.id in res.changed
               else "not found" if sym is not None and sym.signatures else "it had no signature")
        raw["todo"] = f"{why} in {build}; this is still its address in {spec.build}"
        todos += 1
    backup = root / f"pack-{spec.build}.json"
    backup.write_text(spec_path.read_text(encoding="utf-8"), encoding="utf-8", newline="\n")
    doc["reference"] = {"build": build, "pe_timestamp": f"0x{img.timestamp:08X}",
                        "size_of_image": f"0x{img.size_of_image:X}"}
    _write_json(spec_path, doc)
    return backup, todos


def build_name(db_dir: Path, img: pe.Image, wanted: str | None) -> str:
    """The name to file a resolved image under. An image the pack already has keeps its name, and the
    reference build is never overwritten: its values come from the author, not from a scan."""
    spec = load_spec(db_dir.parent / "pack.json")
    if (img.timestamp, img.size_of_image) == (spec.pe_timestamp, spec.size_of_image):
        raise PackError(f"this is the pack's reference build {spec.build}: its addresses come from pack.json")
    name = wanted or f"pe-{img.timestamp:08X}"
    builds = sourcedb.load(db_dir).builds
    for b in builds:  # before anything is renamed: a name another exe has is never taken over
        if b.build == name and (b.pe_timestamp, b.size_of_image) != (img.timestamp, img.size_of_image):
            raise PackError(f"build name {name!r} is already used for another exe (timestamp "
                            f"0x{b.pe_timestamp:08X}); pick another name")
    for b in builds:
        same = (b.pe_timestamp, b.size_of_image) == (img.timestamp, img.size_of_image)
        if same and b.meta.get("source") == "cdal pack sign":
            raise PackError(f"this was the pack's reference build {b.build} before a rebase: its addresses came "
                            f"from the author (pack-{b.build}.json) and are kept as they are")
        if same and b.build != name:
            if wanted:
                (db_dir / "builds" / b.file).unlink()  # renamed
            else:
                name = b.build
    if not sourcedb.BUILD_RE.match(name) or name == sourcedb.SIGNATURES_BUILD:
        raise PackError(f"build name {name!r}: use 1-23 characters of [0-9A-Za-z._-]")
    return name


def write_resolved(db_dir: Path, build: str, img: pe.Image, res: ResolveResult) -> Path:
    values = {sid: (v, "verified") for sid, v in res.verified.items()}
    values.update({sid: (v, "resolved") for sid, v in {**res.found, **res.unverified}.items()})
    return _write_build(db_dir, build, img.timestamp, img.size_of_image, values, {"source": "cdal pack resolve"})


def report(db_dir: Path, build: str, res: ResolveResult) -> str:
    """Markdown summary: what the mod can use on this build, and what its author has to look at."""
    names = {s.id: s.name for s in sourcedb.load(db_dir).symbols}
    total = len(res.verified) + len(res.found) + len(res.unverified) + len(res.changed) + len(res.failed)
    out = [f"## Site pack on game build {build}", "",
           f"- {len(res.verified) + len(res.found) + len(res.unverified)}/{total} found"
           f" ({len(res.verified)} with an unchanged function body)"]
    if res.unverified:
        out.append(f"- {len(res.unverified)} of them read from a table of pointers (a vtable slot), where the "
                   "function differs from the reference build: check each one")
    out += [f"- {len(res.changed)} found, but the function's code changed: the mod should keep these off",
            f"- {len(res.failed)} not found", ""]
    if res.unverified:
        out += ["### Read from a table, function changed", "", "These come from a slot of a vtable or another "
                "table of pointers. The function in that slot is not the same as on the reference build: either "
                "its code changed, or the table now has another function in that slot. Check that it is still "
                "the right function before the mod hooks it:", ""]
        out += [f"- `{names[i]}` at `0x{v:X}`" for i, v in sorted(res.unverified.items())] + [""]
    if res.changed:
        out += ["### Code changed", "", "These were found, but their function is different from the reference "
                "build, so code that depends on its exact instructions must not run:", ""]
        out += [f"- `{names[i]}` at `0x{v:X}`" for i, v in sorted(res.changed.items())] + [""]
    if res.failed:
        out += ["### Not found", ""] + [f"- `{names[i]}`: {why}" for i, why in sorted(res.failed.items())] + [""]
    return "\n".join(out)


# --- compile ------------------------------------------------------------------------------------------

def compile_pack(db_dir: Path, name: str, out_dir: Path) -> list[Path]:
    """`<name>-signatures.cdal` and one `<name>-<build>.cdal` per resolved build. In a build's file, a
    site whose function body is checked and didn't match (or wasn't found) has no value and no
    signature, so the runtime can't find it again by scanning and hand it to the mod unchecked."""
    db = sourcedb.load(db_dir)
    errors = sourcedb.validate(db, need_fallback=False)
    if errors:
        raise PackError("the pack's db/ has errors:\n  " + "\n  ".join(errors))
    fp_path = db_dir / "fingerprints.json"
    checked = set()
    if fp_path.exists():
        checked = {int(k) for k in json.loads(fp_path.read_text(encoding="utf-8"))["sites"]}
    out_dir.mkdir(parents=True, exist_ok=True)
    written = []
    files = [(f"{name}-signatures.cdal", binfmt.CdalFile(sourcedb.SIGNATURES_BUILD, 0, 0, 0, sourcedb._entries(db, None)))]
    for b in db.builds:
        entries = sourcedb._entries(db, b)
        for e in entries:
            if e.id in checked and e.status == "missing":
                e.sigs = []
        files.append((f"{name}-{b.build}.cdal", binfmt.CdalFile(b.build, b.pe_timestamp, b.size_of_image,
                                                                binfmt.FLAG_HAS_VALUES, entries)))
    for fname, f in files:
        p = out_dir / fname
        p.write_bytes(binfmt.write(f))
        written.append(p)
    return written


def header_namespace(name: str) -> str:
    ident = name.replace("-", "_")
    return "cdal::packs::" + ("pack_" + ident if ident[0].isdigit() else ident)


def write_header(root: Path, name: str) -> Path:
    """`<pack>/<name>-ids.hpp`: the pack's ids as constants, like CDAL's own ids.hpp."""
    p = root / f"{name}-ids.hpp"
    text = headergen.cpp_header(sourcedb.load(root / "db"), header_namespace(name),
                                "Generated by `cdal pack` from this pack's db/. Do not edit.")
    p.write_text(text, encoding="utf-8", newline="\n")
    return p
