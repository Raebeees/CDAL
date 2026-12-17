"""A `read` that walks a byte distance into code must check the instruction it reads (PF-075).

On 1.0.0.3840 two offset signatures read a byte at a fixed distance with no `expect` in between, and the code
there had moved: 3871 CraftToolInfo::CraftToolGroupRow read 0xB0 and 1627 SubLevelDefinition::MaximumLevel read
0x48, both garbage that disagreed with the ID's other signatures. (Two function signatures, 740 and 1046, walked
a fixed distance without a check in the same way; this test covers reads only.) A signature whose last move
before `read` is an `add`, `call` or
`func_start` needs an `expect` or a `find_in_func` after that move. A read after `rip` or `ptr` reads data, which
no `expect` can check, so those are left alone.

The signatures that already did this before 2026-11-27 are listed below and may only leave the list (fix one by
adding an `expect` that holds on every build where it matched, checked against every dump)."""

import hashlib
import json
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]


def test_slot_based_vtables_have_a_direct_route():
    """A slot-only signature set cannot confirm the vtable's start on any build (PF-168)."""
    from cdal_tools import sourcedb

    for sym in sourcedb.load(REPO / "db").symbols:
        if not sym.retired and sym.kind == "vtable":
            error = sourcedb.vtable_scan_error(sym, list(range(len(sym.signatures))))
            assert not error, f"{sym.id} {sym.name}: {error}"


def test_auto_repaired_offsets_leave_the_field_free_to_move():
    """PF-133 also applies to direct byte patterns, including the optional second recipe."""
    from cdal_tools import repair, sourcedb

    fields = {"ActorComponents::Ai", "StatusComponent::ComboDamageBonus", "StatDefinitions::HpSelector"}
    for sym in sourcedb.load(REPO / "db").symbols:
        if sym.retired or sym.kind != "offset":
            continue
        for g in sym.signatures:
            if sym.name in fields or "auto-repair" in (g.source or "").lower():
                assert not repair.pins_offset(g.pattern, g.ops), (sym.name, g.pattern)


def test_named_registrations_select_the_correct_classes():
    """PF-141: neighboring constructors share instruction sequences and can shift together."""
    from cdal_tools import sourcedb

    db = sourcedb.load(REPO / "db")
    syms = db.by_id()
    builds = {b.build: b for b in db.builds}
    checks = {
        1921: ("GetDifficultyOption()", 0x5F18AD0, 0x5F18AD0),
        2012: ("UpdateMissionGauge", 0x93E7B0, 0x93E7B0),
        5104: ("UIGamePlayControlRootNpcSellStore", 0x1158030, 0x1158100),
        5469: ("HideDialog", 0x953760, 0x953760),
        5470: ("ShowDialog", 0x953780, 0x953780),
        5782: ("ArmWrestling_ChangeStatePlay", 0x9293E0, 0x9293E0),
    }
    for sid, (label, old, new) in checks.items():
        sym = syms[sid]
        proof = sym.signatures[sym.game_code["signature"]]
        assert proof.pattern.startswith(("str ", "wstr ")) and label in proof.pattern
        assert builds["1.0.0.3999"].values[sid].value == old
        assert builds["1.0.0.4014"].values[sid].value == new
    assert builds["1.0.0.2976"].values[2012].value == 0x7D71A0


def test_character_manager_constructor_checks_the_store():
    """PF-126, PF-168: two constructors share their prefix. Only one initializes the final members."""
    import struct

    from cdal_tools import fixture, pattern, pe, sourcedb

    sym = sourcedb.load(REPO / "db").by_id()[65]
    sig = sym.signatures[sym.game_code["signature"]]
    ops = pattern.parse_ops(sig.ops)
    raw = bytearray(fixture.build_image())
    # Extend the fixture's first two .pdata entries to cover both synthetic constructors.
    for i, (start, target) in enumerate(((0x1100, 0x2100), (0x1200, 0x2548))):
        struct.pack_into("<I", raw, 0x2704 + i * 12, start + 0xF0)
        lea = start + 0x13
        prefix = b"\x48\x8d\x05" + struct.pack("<i", target - lea - 7) + bytes.fromhex(
            "48 89 03 31 C9 48 89 8B 80 00 00 00 89 8B 88 00 00 00")
        raw[lea:lea + len(prefix)] = prefix
    tail = bytes.fromhex(sig.pattern)
    raw[0x12B0:0x12B0 + len(tail)] = tail

    def scan():
        return pattern.resolve_signature(pe.map_image(bytes(raw)), sig.pattern, ops, allow_hooked=False)

    hit = scan()
    assert hit.ok and hit.matches == 1 and hit.value == 0x2548
    raw[0x1213 + 9] = 0x01  # mov [rcx], rax instead of mov [rbx], rax
    assert not scan().ok


def test_row_key_has_separate_loaders_and_an_older_runtime_route():
    from cdal_tools import pattern, sourcedb

    key = sourcedb.load(REPO / "db").by_id()[452]
    loaders = {s.pattern.split("의")[0] for s in key.signatures if pattern.uses_store32(s.ops)}
    assert {"str ItemInfo", "str StatusInfo"} <= loaders
    assert any("expect 89 06 " in " ".join(s.ops) and not pattern.uses_store32(s.ops)
               for s in key.signatures)


def test_store32_keeps_the_addressing_mode_free_to_change():
    """Fixing the ModR/M byte would pin the implicit zero even without a displacement byte."""
    from cdal_tools import pattern, repair, sourcedb

    assert repair.pins_offset("8B 03 89 06", ["read store32 2"])
    assert repair.pins_offset("str Key", ["add -8", "expect 8B 03 89 47 ??", "read store32 2"])
    assert repair.pins_offset("E8 ?? ?? ?? ??", ["call", "find_in_func 8B 03 89 87", "add 2", "read store32 0"])
    assert not repair.pins_offset("str Key", ["add -8", "expect 8B 03 89 ??", "read store32 2"])
    for sym in sourcedb.load(REPO / "db").symbols:
        if sym.retired:
            continue
        for g in sym.signatures:
            if pattern.uses_store32(g.ops):
                assert pattern.signature_guarded(g), (sym.name, g.pattern)
                assert not repair.pins_offset(g.pattern, g.ops), (sym.name, g.pattern)


def test_inventory_flags_use_distinct_named_byte_reads():
    """PF-133: a pinned read silently followed the wrong member after the row shrank."""
    from cdal_tools import pattern, sourcedb

    db = sourcedb.load(REPO / "db")
    by_name = db.by_name()
    members = ("IsBlocked", "IsPushableItemOnlyOne", "IsMoveableInventory", "NeedSaveSlotCount", "PushableCheckType")
    fields = [by_name["InventoryInfo::" + name] for name in members]
    for member, sym in zip(members, fields):
        proof = sourcedb.game_code_signature(sym)
        assert proof.pattern.startswith("str InventoryInfo의 _" + member[0].lower() + member[1:])
        assert proof.ops[-1] == "read u8 3" and proof.ops[-2].startswith("expect 48 8D 57 ?? 48 8B 03 41 B8 01")
        assert pattern.signature_guarded(proof)
    for build in db.builds:
        stored = [build.values[s.id].value for s in fields if s.id in build.values]
        assert len(stored) == len(set(stored)), build.build
        if build.build in ("1.0.0.3576", "1.0.0.3999", "1.0.0.4014"):
            start = 10 if build.build == "1.0.0.3576" else 8
            assert stored == list(range(start, start + 5))


MOVES = ("add", "ptr", "rip", "call", "func_start", "find_ptr")
PINNED_MOVES = (*MOVES, "find_in_func")
CHECKS = ("expect", "find_in_func")
READ_SIZES = {"u8": 1, "i8": 1, "u16": 2, "i16": 2, "u32": 4, "i32": 4}

# (id, signature fingerprint) of the unguarded reads written before PF-075; shrink only. A fingerprint names the
# signature by its pattern and ops, not its position, so putting a new signature first (patch day and the Auto-Repair
# AI do) doesn't move it (PF-119). `fingerprint()` below gives the value for a signature.
KNOWN = {
    (198, "0714f779c9"), (205, "26adb2660b"), (206, "7619204377"), (207, "14958b93ab"), (208, "cc16d1a974"),
    (208, "d03c0d46d1"), (209, "4bd87807d6"), (249, "fc8fb7ba2e"), (266, "0e94c69d7a"), (266, "0fa4d833ff"),
    (266, "dbe3789284"), (267, "ae5a9d6f9f"), (268, "5fecb80e7f"), (269, "5b27b93718"), (269, "6ce23ecb38"),
    (270, "431bc86eb1"), (270, "997b12ea36"), (270, "ff6a103a5b"), (271, "2956075bcb"), (272, "2cfa8dfcea"),
    (274, "4f96179bd9"), (540, "71f7d69e84"), (627, "aaa72d790f"), (760, "41d679fb81"), (1330, "12faef8c30"),
    (1331, "dfecdf594f"), (1544, "97d03487b9"), (1627, "442b477a11"), (3532, "4f4cd1fbe3"), (3533, "ea3131d030"),
    (3534, "1cc538c2a9"), (3535, "f5e3e640f0"), (3536, "902f6109c1"), (3537, "c92dfde622"), (3559, "7db33c69e4"),
    (3560, "046d2c6e9c"), (3561, "6ea8a1ed4d"), (3567, "e39b196b2c"), (3568, "dca1e92ff1"), (3719, "cb894b5d90"),
    (3721, "b754cad77d"), (3722, "08d863db02"), (3724, "f6f274c0ea"), (3725, "b0132e8bb5"), (3726, "cc61eb67d9"),
    (3762, "fb200bee25"), (3764, "66dfaec8ef"), (3765, "7288ee969b"), (3825, "cf48f02af7"), (3826, "1512afc439"),
    (3870, "b74a6de2af"), (3872, "ba354cf434"), (3873, "fe4a5019c7"), (3874, "9a4b4df961"),
}

# (id, signature index) whose `expect` pins every byte extracted by `read` (written before PF-092); shrink only.
# 450: patch day 1.0.0.3999 put a new unpinned signature first, so its two old pinned ones are now 1 and 2.
KNOWN_PINNED = {
    (450, "572bc1eaf5"), (450, "acb832be0e"), (452, "edcd26b8ef"), (457, "47d6cda0e3"), (457, "809e1d07b6"),
    (541, "d2c2f3a897"), (593, "4d90673b89"), (593, "f8d6158c77"), (673, "a05f51d5e6"), (674, "5fd7adaf81"),
    (675, "496d51323c"), (675, "9415528e55"), (675, "ca9cc6f696"), (700, "cf02ca2cce"), (722, "b14b4f0b30"),
    (723, "46964d031e"), (3700, "df8d4c33cf"), (3701, "a3815e627d"), (3702, "27774da287"),
    (3703, "4373fff1d2"), (3704, "a3c2fa5617"), (3705, "05396bc5ab"), (3706, "00f8a635e4"), (3854, "c1ac534069"),
    (3967, "c05baac3d2"), (3980, "1ac615c765"), (4028, "bb78818042"), (4029, "b38770f052"), (4030, "b19b1efd3e"),
    (4040, "ab6cf44ba8"), (4042, "c0edea6e90"),
}


def fingerprint(sig: dict) -> str:
    """The first 10 hex digits of the SHA-1 of [pattern, stripped ops]: stable while the signature itself is."""
    ops = [str(o).strip() for o in sig.get("ops", [])]
    return hashlib.sha1(json.dumps([sig.get("pattern", ""), ops]).encode()).hexdigest()[:10]


def unguarded_reads() -> set[tuple[int, str]]:
    out = set()
    for f in sorted((REPO / "db" / "symbols").glob("*.json")):
        for s in json.loads(f.read_text(encoding="utf-8"))["symbols"]:
            for n, g in enumerate(s.get("signatures", [])):
                ops = [str(o).strip() for o in g.get("ops", [])]
                reads = [i for i, o in enumerate(ops) if o.startswith("read")]
                if not reads:
                    continue
                before = ops[:reads[0]]
                moves = [i for i, o in enumerate(before) if o.split()[0] in MOVES]
                if not moves or before[moves[-1]].split()[0] in ("rip", "ptr", "find_ptr"):
                    continue
                if not any(o.split()[0] in CHECKS for o in before[moves[-1] + 1:]):
                    out.add((s["id"], fingerprint(g)))
    return out


def pinned_reads() -> set[tuple[int, str]]:
    """Signatures whose `expect` at the read cursor fixes every byte extracted by `read` (PF-092)."""
    out = set()
    for f in sorted((REPO / "db" / "symbols").glob("*.json")):
        for s in json.loads(f.read_text(encoding="utf-8"))["symbols"]:
            for n, g in enumerate(s.get("signatures", [])):
                ops = [str(o).strip() for o in g.get("ops", [])]
                reads = [i for i, o in enumerate(ops) if o.startswith("read ")]
                if not reads:
                    continue
                rk = reads[0]
                parts = ops[rk].split()
                kind = parts[1]
                if kind not in READ_SIZES:
                    continue
                size = READ_SIZES[kind]
                off = int(parts[2], 0) if len(parts) > 2 else 0
                before = ops[:rk]
                moves = [i for i, o in enumerate(before) if o.split()[0] in PINNED_MOVES]
                start = moves[-1] + 1 if moves else 0
                for op in before[start:]:
                    if op.startswith("expect "):
                        toks = op.split()[1:]
                        if off + size <= len(toks) and all(toks[off + j] != "??" for j in range(size)):
                            out.add((s["id"], fingerprint(g)))
                            break
    return out


def test_no_new_unguarded_reads():
    new = sorted(unguarded_reads() - KNOWN)
    assert not new, (f"signatures that read at a byte distance without checking the instruction (PF-075): {new}; "
                     "add an `expect` of the instruction's first bytes before the `read`")


def test_known_list_only_shrinks():
    gone = sorted(KNOWN - unguarded_reads())
    assert not gone, f"these are guarded now or no longer exist; take them off KNOWN: {gone}"


def test_no_new_pinned_reads():
    new = sorted(pinned_reads() - KNOWN_PINNED)
    assert not new, (f"signatures whose `expect` pins every byte extracted by `read` (PF-092): {new}; "
                     "wildcard (`??`) or stop `expect` before the bytes `read` extracts")


def test_known_pinned_only_shrinks():
    gone = sorted(KNOWN_PINNED - pinned_reads())
    assert not gone, f"these no longer pin the read bytes or no longer exist; take them off KNOWN_PINNED: {gone}"


# Intentional mid-instruction code IDs kept for legacy byte patches (PF-040).
KNOWN_MID_INSTRUCTION = {
    2135, 2196, 2259, 2297, 2411, 2412, 2433, 2562, 2563, 2578,
    2720, 2726, 2751, 2759, 2777, 2778, 2782, 5098, 5612,
}


def test_mid_instruction_code_ids_document_purpose():
    by_id = {}
    for path in sorted((REPO / "db" / "symbols").glob("*.json")):
        for sym in json.loads(path.read_text(encoding="utf-8"))["symbols"]:
            by_id[sym["id"]] = sym
    for sid in sorted(KNOWN_MID_INSTRUCTION):
        sym = by_id[sid]
        assert sym["kind"] == "code", f"ID {sid} is not code"
        assert "inside an instruction on purpose" in sym["description"].lower(), (
            f"ID {sid} ({sym['name']}) missing PF-040 'inside an instruction on purpose' notice"
        )


def test_no_unguarded_rtti_slot_signatures():
    """Every active RTTI slot signature (`ptr`) must check bytes with `expect` or `find_in_func` (PF-072)."""
    unguarded = []
    for path in sorted((REPO / "db" / "symbols").glob("*.json")):
        for sym in json.loads(path.read_text(encoding="utf-8"))["symbols"]:
            if sym.get("retired"):
                continue
            for idx, sig in enumerate(sym.get("signatures", [])):
                ops = sig.get("ops", [])
                if sig.get("pattern", "").startswith("rtti ") and len(ops) == 1 and ops[0].startswith("ptr "):
                    unguarded.append((sym["id"], idx, sym["name"]))
    assert not unguarded, (
        f"unguarded RTTI slot signatures without `expect` or `find_in_func` (PF-072): {unguarded}"
    )
