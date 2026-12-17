"""Read-only comparison of a proposed vtable start with its neighbours.

The old start is supplied by the researcher. Never consult a new build's stored
values, infer a start by subtracting an old slot number or trust the length of
a run of pointers. Nothing here participates in scan or repair decisions.
"""

from __future__ import annotations

import re
import struct
from collections import defaultdict

from . import layout, match, pack, request

# Prefilter only. Re-decode from a function boundary before counting a store.
_LEA = re.compile(rb"[\x48\x4c]\x8d[\x05\x0d\x15\x1d\x25\x2d\x35\x3d]")
_RADIUS = 8
_LIMIT = 32


def _hex(rva):
    return f"0x{rva:X}"


def _store(md, funcs, at, target):
    """LEA of this address followed by a store of that register in straight-line code."""
    from capstone import CS_GRP_CALL, CS_GRP_INT, CS_GRP_IRET, CS_GRP_JUMP, CS_GRP_RET, CsError, x86

    block = pack.Boundaries(md, funcs.img, funcs)._block(at)
    if not block or at + 7 > block[1]:
        return None
    lo, hi = block
    data = funcs.img.data
    # disasm_lite rejects byte hits in the middle of another instruction.
    if not any(pc == at and size == 7 for pc, size, _, _ in md.disasm_lite(data[lo:at + 7], lo)):
        return None
    insns = md.disasm(data[at:min(hi, at + 8 * 15)], at, count=8)
    lea = next(insns, None)
    if not lea or lea.mnemonic != "lea" or match.rip_target(lea) != target:
        return None
    reg = lea.operands[0].reg
    name = lea.reg_name(reg)
    for ins in insns:
        if any(ins.group(g) for g in (CS_GRP_CALL, CS_GRP_INT, CS_GRP_IRET, CS_GRP_JUMP, CS_GRP_RET)):
            break
        if ins.mnemonic == "mov" and len(ins.operands) == 2:
            dst, src = ins.operands
            if (dst.type == x86.X86_OP_MEM and dst.size == 8 and not dst.mem.index
                    and dst.mem.base not in (0, reg, x86.X86_REG_RSP, x86.X86_REG_RIP)
                    and src.type == x86.X86_OP_REG and src.reg == reg):
                return ins.address
        try:
            if any(layout._family(ins.reg_name(r)) == name for r in ins.regs_access()[1]):
                break
        except CsError:
            break
    return None


class Index:
    """One lazy LEA index per image. Decode writers only near the requested tables."""

    def __init__(self, md, funcs):
        self.md, self.funcs = md, funcs
        self.img = funcs.img
        self.refs = defaultdict(list)
        self.writers = {}
        self.ranges = self.img.data_ranges()
        for lo, hi in self.img.scan_ranges():
            for hit in _LEA.finditer(self.img.data, lo, hi - 4):
                at = hit.start()
                target = at + 7 + struct.unpack_from("<i", self.img.data, at + 3)[0]
                if not target % 8 and self.slot(target) is not None:
                    self.refs[target].append(at)

    def slot(self, at):
        if not at % 8 and any(lo <= at and at + 8 <= hi for lo, hi in self.ranges):
            return request._code_pointer(self.img, at)
        return None

    def stores(self, target):
        if target not in self.writers:
            self.writers[target] = [(at, store) for at in self.refs.get(target, ())
                                    if (store := _store(self.md, self.funcs, at, target)) is not None]
        return self.writers[target]

    def prefix(self, start):
        # Even the end reported by RTTI can include an adjacent stripped table.
        out = []
        for i in range(_LIMIT):
            at = start + i * 8
            f = self.slot(at)
            if f is None or (i and (self.stores(at) or self.funcs.rtti_name(at))):
                break
            out.append(f)
        return out

    def shape(self, f):
        """Short normalized body prefix, including for leaf methods absent from .pdata."""
        tokens = []
        for ins in self.md.disasm(self.img.data[f:f + 120], f, count=8):
            if ins.mnemonic == "int3":
                break
            tokens.append(match._token(ins))
            if ins.mnemonic in ("ret", "jmp"):
                break
        return tuple(tokens)

    def describe(self, at):
        return {"rva": _hex(at), "rtti": self.funcs.rtti_name(at),
                "stores": [{"lea": _hex(a), "mov": _hex(b)} for a, b in self.stores(at)]}


def _paired(matching, old):
    pair = matching.pairs.get(old)
    # Equal-sized RTTI tables seed position-based pairs. Those would assume
    # the very property under examination, even after an insert and delete.
    if pair and match._pair_confidence(pair) == "high" and (
            pair.how == "calls" or "string" in pair.how.split("+")):
        return pair.new
    return None


def compare(before, after, matching, old, new):
    """Show nearby boundaries, matched writers and unique function holders. Review only."""
    if before.slot(old) is None or after.slot(new) is None:
        raise ValueError("old and new must be aligned pointers to code in data sections")
    source = before.describe(old)
    writers = {_paired(matching, before.funcs.containing(a)) for a, _ in before.stores(old)} - {None}
    anchors = []
    original = before.prefix(old)
    shapes = [before.shape(f) for f in original]
    for i, f in enumerate(original):
        g = _paired(matching, f)
        if g is None or before.funcs.holders(f) != [old + 8 * i]:
            continue
        hits = after.funcs.holders(g)
        if len(hits) == 1:
            anchors.append((i, hits[0]))

    candidates = []
    for at in range(new - 8 * _RADIUS, new + 8 * _RADIUS + 1, 8):
        if after.slot(at) is None:
            continue
        info = after.describe(at)
        if at != new and not info["rtti"] and not info["stores"]:
            continue
        paired = any(after.funcs.containing(a) in writers for a, _ in after.stores(at))
        prefix = after.prefix(at)
        end = at + 8 * len(prefix)
        common = 0
        for shape, f in zip(shapes, prefix):
            if not shape or shape != after.shape(f):
                break
            common += 1
        offsets = [(pos - at) // 8 for _, pos in anchors]
        conflict = (bool(info["rtti"] and source["rtti"] and info["rtti"] != source["rtti"])
                    or any(not at <= pos < end for _, pos in anchors)
                    or any(a >= b for a, b in zip(offsets, offsets[1:])))
        # Holder order alone says nothing about the first slot. Never turn
        # an observation, even a matched writer, into an automatic repair.
        same_rtti = bool(info["rtti"] and info["rtti"] == source["rtti"])
        distinct = len(set(shapes[:common]))
        support = (paired or same_rtti) and (distinct >= 2 or len(anchors) >= 2)
        info.update(matched_writer=paired, same_rtti=same_rtti, common_prefix=common,
                    distinct_prefix_bodies=distinct, conflict=conflict,
                    status="conflict" if conflict else "review" if support else "insufficient",
                    slots=[{"old": i, "new": j} for (i, _), j in zip(anchors, offsets)])
        candidates.append(info)
    return {"old": source, "proposed": _hex(new), "candidates": candidates}
