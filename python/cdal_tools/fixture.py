"""Synthetic PE32+ image with known code, for tests that run without the game."""

from __future__ import annotations

import struct

from . import binfmt
from .pattern import parse_ops, recipe_text, signature_text

TEXT_RVA, DATA_RVA, SIZE_OF_IMAGE = 0x1000, 0x2000, 0x3000
TIMESTAMP = 0x6A1B2C3D
IMAGE_BASE = 0x140000000
STR_TEXT = "Fixture의 _field를 읽어들이는데 실패했다."  # the kind of failure message the game's readers log
WSTR_TEXT = "Wide 메시지"


def _rel32(insn_rva: int, insn_len: int, target: int) -> bytes:
    return struct.pack("<i", target - (insn_rva + insn_len))


def _headers(timestamp: int) -> tuple[bytearray, int]:
    """An empty image with PE headers, .text and .data; returns it and the optional header's offset."""
    img = bytearray(SIZE_OF_IMAGE)
    img[0:2] = b"MZ"
    struct.pack_into("<I", img, 0x3C, 0x80)
    pe = 0x80
    img[pe : pe + 4] = b"PE\0\0"
    struct.pack_into("<HHIIIHH", img, pe + 4, 0x8664, 2, timestamp, 0, 0, 0xF0, 0x22)
    opt = pe + 24
    struct.pack_into("<H", img, opt, 0x20B)
    struct.pack_into("<I", img, opt + 16, TEXT_RVA)            # AddressOfEntryPoint
    struct.pack_into("<Q", img, opt + 24, IMAGE_BASE)          # ImageBase
    struct.pack_into("<II", img, opt + 32, 0x1000, 0x1000)     # SectionAlignment, FileAlignment
    struct.pack_into("<II", img, opt + 56, SIZE_OF_IMAGE, 0x1000)
    struct.pack_into("<I", img, opt + 108, 16)                 # NumberOfRvaAndSizes
    sh = opt + 0xF0
    for i, (name, rva, ch) in enumerate([(b".text", TEXT_RVA, 0x60000020), (b".data", DATA_RVA, 0xC0000040)]):
        o = sh + i * 40
        img[o : o + 8] = name.ljust(8, b"\0")
        struct.pack_into("<IIII", img, o + 8, 0x1000, rva, 0x1000, rva)
        struct.pack_into("<I", img, o + 36, ch)
    img[TEXT_RVA : TEXT_RVA + 0x1000] = b"\xCC" * 0x1000
    return img, opt


def build_image() -> bytes:
    """File layout == loaded layout (FileAlignment == SectionAlignment), like a cdal-dump image."""
    img, opt = _headers(TIMESTAMP)

    def put(rva: int, code: bytes) -> None:
        img[rva : rva + len(code)] = code

    # mov rax, [rip+sGlobal]; mov rcx, [rax+0x30]; ret
    put(0x1100, b"\x48\x8B\x05" + _rel32(0x1100, 7, 0x2040) + b"\x48\x8B\x48\x30\xC3")
    # push rbp; push r14; call Direct; pop r14; pop rbp; ret
    put(0x1200, b"\x55\x41\x56\xE8" + _rel32(0x1203, 5, 0x1300) + b"\x41\x5E\x5D\xC3")
    # Direct: push rbx; sub rsp, 20h; ...
    put(0x1300, b"\x40\x53\x48\x83\xEC\x20\x8B\xD9\x33\xC0\x48\x83\xC4\x20\x5B\xC3")
    # Two copies of the same bytes, for index-based signatures.
    put(0x1400, b"\xDE\xAD\xBE\xEF\x11\x22")
    put(0x1410, b"\xDE\xAD\xBE\xEF\x11\x22")
    # lea rax, [rip+vtable]; mov [rcx], rax
    put(0x1500, b"\x48\x8D\x05" + _rel32(0x1500, 7, 0x2100) + b"\x48\x89\x01")
    # mov eax, [rcx+1A8h] (disp32 field offset)
    put(0x1600, b"\x8B\x81\xA8\x01\x00\x00\x48\x8B\xF1")
    # A field read, then the lea of the message the code logs when it fails: what str signatures anchor on.
    # mov eax, [rcx+1B0h]; lea rcx, [rip+STR_TEXT]
    put(0x1700, b"\x8B\x81\xB0\x01\x00\x00\x48\x8D\x0D" + _rel32(0x1706, 7, 0x2800))
    put(0x2800, STR_TEXT.encode("utf-8") + b"\0")
    # lea rdx, [rip+WSTR_TEXT] (UTF-16LE), twice, for a wstr signature with an index.
    put(0x1720, b"\x48\x8D\x15" + _rel32(0x1720, 7, 0x2880) + b"\x48\x8D\x15" + _rel32(0x1727, 7, 0x2880))
    # Stores through RSI/RDI with implicit zero, disp8, disp32, negative disp8 and a different source register.
    put(0x17A0, bytes.fromhex("8B 03 89 06 89 47 7F 89 86 56 34 12 00 89 47 80 89 0E C3"))
    # A truncated disp32 at the image boundary. Its last two bytes are also a complete zero-offset store.
    put(SIZE_OF_IMAGE - 4, bytes.fromhex("89 87 89 07"))
    put(0x2880, WSTR_TEXT.encode("utf-16-le") + b"\0\0")
    # The tail of another string ("xx" + STR_TEXT): not the whole string, so not a second copy.
    put(0x28C0, b"xx" + STR_TEXT.encode("utf-8") + b"\0")
    # MSVC x64 RTTI for class test::Fixture : test::Base, test::Other: TypeDescriptor, then complete
    # object locators for offset 0 (primary) and offset 8 (the Other subobject), each followed by
    # the vtable that points to it.
    put(0x2200, struct.pack("<QQ", 0, 0) + b".?AVFixture@test@@\0")
    for col, offset, vtable in ((0x2300, 0, 0x2348), (0x2320, 8, 0x2368)):
        put(col, struct.pack("<6I", 1, offset, 0, 0x2200, 0x2280, col))
        put(vtable - 8, struct.pack("<QQ", IMAGE_BASE + col, IMAGE_BASE + 0x1300))
    # Its class hierarchy (multiple inheritance): the class itself, then each base with its offset.
    put(0x2280, struct.pack("<4I", 0, 1, 3, 0x2290) + struct.pack("<3I", 0x2400, 0x2420, 0x2440))
    for bcd, td, contained, mdisp, chd in ((0x2400, 0x2200, 2, 0, 0x2280), (0x2420, 0x2480, 0, 0, 0x2520),
                                           (0x2440, 0x24C0, 0, 8, 0)):
        put(bcd, struct.pack("<IIiiiII", td, contained, mdisp, -1, 0, 0x40, chd))
    put(0x2480, struct.pack("<QQ", 0, 0) + b".?AVBase@test@@\0")
    put(0x24C0, struct.pack("<QQ", 0, 0) + b".?AUOther@test@@\0")  # a base without a vtable of its own
    # test::Base has its own vtable with two slots.
    put(0x2500, struct.pack("<6I", 1, 0, 0, 0x2480, 0x2520, 0x2500))
    put(0x2520, struct.pack("<4I", 0, 0, 1, 0x2530) + struct.pack("<I", 0x2420))
    put(0x2540, struct.pack("<QQQ", IMAGE_BASE + 0x2500, IMAGE_BASE + 0x1100, IMAGE_BASE + 0x1200))
    # A class local to a function, whose decorated name doesn't end in "@@", with no hierarchy descriptor.
    put(0x2600, struct.pack("<QQ", 0, 0) + b".?AVLocal@?1??run@test@@YAXXZ@\0")
    put(0x2640, struct.pack("<6I", 1, 0, 0, 0x2600, 0, 0x2640))
    put(0x2660, struct.pack("<QQ", IMAGE_BASE + 0x2640, IMAGE_BASE + 0x1300))
    # Exception directory (.pdata): three functions, 0x1600 as a fragment chained to Direct (0x1300), and 0x1700
    # (the str lea) as a fragment chained to 0x1600, so two links lead from it to Direct. 0x1720 is in no function.
    put(0x2780, bytes([1, 0, 0, 0]))                                     # UNWIND_INFO, no codes
    put(0x2790, bytes([1 | 4 << 3, 0, 0, 0]) + struct.pack("<III", 0x1300, 0x1310, 0x2780))  # chained
    put(0x27A0, bytes([1 | 4 << 3, 0, 0, 0]) + struct.pack("<III", 0x1600, 0x1609, 0x2790))  # chained to a fragment
    put(0x2700, struct.pack("<15I", 0x1100, 0x110D, 0x2780, 0x1200, 0x120D, 0x2780,
                            0x1300, 0x1310, 0x2780, 0x1600, 0x1609, 0x2790, 0x1700, 0x1710, 0x27A0))
    struct.pack_into("<II", img, opt + 112 + 3 * 8, 0x2700, 60)
    return bytes(img)


# id, name, kind, pattern, ops, index, expected value (None = must fail)
SYMBOLS = [
    (1, "Test::sGlobal", "data", "48 8B 05 ?? ?? ?? ?? 48 8B 48 30 C3", ["rip 3 7"], None, 0x2040),
    (2, "Test::Global_Field", "offset", "48 8B 05 ?? ?? ?? ?? 48 8B 48 30 C3", ["read u8 10"], None, 0x30),
    (3, "Test::Direct_ViaCall", "function", "55 41 56 E8 ?? ?? ?? ?? 41 5E 5D", ["add 3", "call"], None, 0x1300),
    (4, "Test::Direct", "function", "40 53 48 83 EC 20 8B D9", [], None, 0x1300),
    (5, "Test::Second", "function", "DE AD BE EF 11 22", [], 1, 0x1410),
    (6, "Test::Missing", "function", "0F 0B 0F 0B 0F 0B", [], None, None),
    (7, "Test::vtable", "vtable", "48 8D 05 ?? ?? ?? ?? 48 89 01", ["rip 3 7"], None, 0x2100),
    (8, "Test::Ambiguous", "function", "DE AD BE EF", [], None, None),
    (9, "Test::Field1A8", "offset", "8B 81 ?? ?? ?? ?? 48 8B F1", ["read u32 2"], None, 0x1A8),
    (10, "Test::Global_FieldLoad", "code", "48 8B 05 ?? ?? ?? ?? 48 8B 48 30 C3", ["add 7"], None, 0x1107),
    (11, "Test::Fixture::vftable", "vtable", "rtti .?AVFixture@test@@", [], None, 0x2348),
    (12, "Test::NoClass::vftable", "vtable", "rtti .?AVNoClass@test@@", [], None, None),
    (13, "Test::StrField", "offset", "str " + STR_TEXT, ["add -0x6", "expect 8B 81", "read u32 2"], None, 0x1B0),
    (14, "Test::NoString", "code", "str no such message", [], None, None),
    (15, "Test::WideSecondUse", "code", "wstr " + WSTR_TEXT, [], 1, 0x1727),
    (16, "Test::WideNotUnique", "code", "wstr " + WSTR_TEXT, [], None, None),
]

# New recipe ops: the same columns as SYMBOLS. Kept apart so the
# tests that count SYMBOLS don't change; write_source_db has both, for the parity of the two scanners.
STORE_PATTERN = "8B 03 89 ?? 89 ?? ?? 89 ?? ?? ?? ?? ??"
FUNC_SYMBOLS = [
    (17, "Test::Direct_FuncStart", "function", "8B D9 33 C0", ["func_start"], None, 0x1300),
    (18, "Test::Direct_Epilogue", "code", "40 53 48 83 EC 20 8B D9", ["find_in_func 48 83 C4 20"], None, 0x130A),
    (19, "Test::Direct_ChainedField", "code", "40 53 48 83 EC 20 8B D9", ["find_in_func 8B 81 A8 01"], None, 0x1600),
    (20, "Test::FindInFuncMissing", "code", "40 53 48 83 EC 20 8B D9", ["find_in_func 0F 0B 0F 0B"], None, None),
    (21, "Test::FindInFuncTwice", "code", "40 53 48 83 EC 20 8B D9", ["find_in_func 8B 81 ?? 01 00 00"], None, None),
    (22, "Test::StrFuncStart", "function", "str " + STR_TEXT, ["func_start"], None, 0x1300),
    (23, "Test::FuncStartOutside", "function", "wstr " + WSTR_TEXT, ["func_start"], 1, None),
    (24, "Test::Base_VtableViaFindPtr", "vtable", "55 41 56 E8 ?? ?? ?? ?? 41 5E 5D", ["find_ptr", "add -8"], None, 0x2548),
    (25, "Test::Base_Slot1ViaFindPtr", "function", "48 8B 05 ?? ?? ?? ?? 48 8B 48 30 C3", ["find_ptr", "ptr 8"], None, 0x1200),
    (26, "Test::FindPtrMissing", "vtable", "DE AD BE EF 11 22", ["find_ptr"], 0, None),
    (27, "Test::FindPtrNotUnique", "vtable", "40 53 48 83 EC 20 8B D9", ["find_ptr"], None, None),
    (28, "Test::StoreImplicit", "offset", STORE_PATTERN, ["read store32 2"], None, 0),
    (29, "Test::StoreByte", "offset", STORE_PATTERN, ["read store32 4"], None, 0x7F),
    (30, "Test::StoreDword", "offset", STORE_PATTERN, ["read store32 7"], None, 0x123456),
    (31, "Test::StoreNegative", "offset", STORE_PATTERN, ["read store32 13"], None, None),
    (32, "Test::StoreWrongRegister", "offset", STORE_PATTERN, ["read store32 16"], None, None),
    (33, "Test::StoreTruncated", "offset", STORE_PATTERN, ["read store32 0x185C"], None, None),
    (34, "Test::StoreAtEnd", "offset", STORE_PATTERN, ["read store32 0x185E"], None, 0),
]


def entries(with_values: bool) -> list[binfmt.Entry]:
    out = []
    for eid, name, kind, pat, ops, index, expected in SYMBOLS:
        sig = binfmt.Sig(signature_text(pat), recipe_text(parse_ops(ops)), -1 if index is None else index)
        e = binfmt.Entry(eid, name, kind, sigs=[sig])
        if with_values and expected is not None:
            e.status, e.value = "resolved", expected
        out.append(e)
    return out


def write_source_db(root) -> None:
    """A source database (the db/ layout) with the fixture's symbols and two with several signatures, one whose
    signatures agree and one whose signatures disagree. tests/cpp/test_resolve.cpp resolves it with cdal-resolve
    and with the Python scanner and compares the two."""
    import json
    from pathlib import Path

    root = Path(root)
    (root / "symbols").mkdir(parents=True, exist_ok=True)
    (root / "builds").mkdir(exist_ok=True)
    syms = [{"id": eid, "name": name, "kind": kind,
             "signatures": [{"pattern": pat, "ops": ops, **({"index": idx} if idx is not None else {})}]}
            for eid, name, kind, pat, ops, idx, _ in SYMBOLS + FUNC_SYMBOLS]
    for s in syms[len(SYMBOLS):]:  # the fallback validate asks for: a signature that never matches
        s["signatures"].append({"pattern": "0F 0B 0F 0B 0F 0B", "ops": ["read u8 0"] if s["kind"] == "offset" else []})
    by_id = {s[0]: s for s in SYMBOLS}
    sig = lambda eid: {"pattern": by_id[eid][3], "ops": by_id[eid][4],
                       **({"index": by_id[eid][5]} if by_id[eid][5] is not None else {})}
    syms.append({"id": 100, "name": "Test::DirectTwice", "kind": "function", "signatures": [sig(4), sig(3)]})
    syms.append({"id": 101, "name": "Test::Disagree", "kind": "function", "signatures": [sig(4), sig(5), sig(6)]})
    (root / "symbols" / "test.json").write_text(json.dumps({"symbols": syms}), encoding="utf-8")
    lock = {str(s["id"]): {"name": s["name"], "kind": s["kind"]} for s in syms}
    (root / "ids.lock.json").write_text(json.dumps({"ids": lock}), encoding="utf-8")


def signatures_db() -> bytes:
    return binfmt.write(binfmt.CdalFile("signatures", 0, 0, 0, entries(False)))


def exact_db() -> bytes:
    return binfmt.write(binfmt.CdalFile("fixture-1.0", TIMESTAMP, SIZE_OF_IMAGE, binfmt.FLAG_HAS_VALUES,
                                        entries(True)))


def checks_dbs() -> tuple[bytes, bytes]:
    """Two databases for the runtime's safety checks: signatures that agree or disagree, and stored
    values inside or outside the image."""
    direct = binfmt.Sig(signature_text("40 53 48 83 EC 20 8B D9"), recipe_text(parse_ops([])), -1)  # 0x1300
    second = binfmt.Sig(signature_text("DE AD BE EF 11 22"), recipe_text(parse_ops([])), 1)         # 0x1410
    to_global = binfmt.Sig(signature_text("48 8B 05 ?? ?? ?? ?? 48 8B 48 30 C3"),
                           recipe_text(parse_ops(["rip 3 7"])), -1)                      # 0x2040, in .data
    slot0 = binfmt.Sig(to_global.pattern, "find_ptr", -1)
    slot1 = binfmt.Sig("55 41 56 E8 ?? ?? ?? ?? 41 5E 5D", "find_ptr; add -8", -1)
    base = binfmt.Sig("rtti .?AVBase@test@@", "", -1)
    writer = binfmt.Sig("48 8D 05 ?? ?? ?? ?? 48 89 01", "rip 3 7", -1)
    scan = [binfmt.Entry(1, "Check::Disagree", "function", sigs=[direct, second]),
            binfmt.Entry(2, "Check::Agree", "function", sigs=[direct, direct]),
            binfmt.Entry(3, "Check::DataInCode", "data", sigs=[direct]),
            binfmt.Entry(4, "Check::FunctionInData", "function", sigs=[to_global]),
            binfmt.Entry(5, "Check::DataInData", "data", sigs=[to_global]),
            binfmt.Entry(6, "Check::Withheld", "function", sigs=[direct]),
            binfmt.Entry(7, "Check::SlotsOnly", "vtable", sigs=[slot0, slot1]),
            binfmt.Entry(8, "Check::WithRTTI", "vtable", sigs=[slot1, base]),
            binfmt.Entry(9, "Check::WithWriter", "vtable", sigs=[writer, slot1])]
    exact = [binfmt.Entry(1, "Check::Outside", "function", sigs=[], status="resolved", value=SIZE_OF_IMAGE),
             binfmt.Entry(2, "Check::BigOffset", "offset", sigs=[], status="resolved", value=SIZE_OF_IMAGE + 5),
             binfmt.Entry(3, "Check::Inside", "function", sigs=[], status="resolved", value=0x1300),
             binfmt.Entry(4, "Check::ZeroOffset", "offset", status="verified", value=0),
             binfmt.Entry(5, "Check::ScanFallback", "function", sigs=[direct]),
             # Withheld on this build (quarantined, held or unavailable): sourcedb._entries writes no signatures,
             # so cdal.dll fails closed even with scanning allowed, while cdal-signatures still scans for it.
             binfmt.Entry(6, "Check::Withheld", "function", sigs=[]),
             binfmt.Entry(7, "Check::Stored", "vtable", sigs=[slot0, slot1], status="resolved", value=0x2548),
             binfmt.Entry(8, "Check::Missing", "vtable", sigs=[slot1])]
    return (binfmt.write(binfmt.CdalFile("signatures", 0, 0, 0, scan)),
            binfmt.write(binfmt.CdalFile("future-data", TIMESTAMP, SIZE_OF_IMAGE, binfmt.FLAG_HAS_VALUES, exact,
                                       checked_ids=[2, 3, 4])))


def expected_text() -> str:
    lines = []
    for eid, _, _, _, _, _, expected in SYMBOLS:
        lines.append(f"{eid} {'-' if expected is None else hex(expected)}")
    return "\n".join(lines) + "\n"


# --- Site packs: a reference build and a later one where the code moved -------------------------------

PACK_NEW_TIMESTAMP = 0x6A2C0000
# name -> (reference address, address in the new build or None if it's gone)
PACK_FUNCTIONS = {
    "LoadGlobal": (0x1100, 0x1180),
    "Direct": (0x1200, 0x1240),
    "CallsDirect": (0x1300, 0x1380),
    "Changed": (0x1400, 0x1480),
    "Gone": (0x1500, None),
    "CallsDup": (0x1600, 0x1680),
    "Dup1": (0x1700, 0x1780),
    "Dup2": (0x1720, 0x17A0),
    "CallsLeaf": (0x1800, 0x1880),
    "Leaf1": (0x1900, 0x1980),
    "Leaf2": (0x1920, 0x19A0),
    "Virt1": (0x1A00, 0x1A80),
    "Virt2": (0x1A20, 0x1AA0),
    "MakeVirt": (0x1B00, 0x1B80),
    "Cb1": (0x1C00, 0x1C80),
    "Cb2": (0x1C20, 0x1CA0),
    "UsesTable": (0x1D00, 0x1D80),
    "Inl1": (0x1E40, 0x1EC0),
    "Inl2": (0x1F00, 0x1F80),
    "Decoy": (0x1FA0, 0x1FE0),
}
PACK_LEAVES = {"Leaf1", "Leaf2", "Cb1", "Cb2"}  # leaf functions: no .pdata entry
PACK_GLOBAL = (0x2040, 0x2080)
PACK_COUNTER = (0x2050, 0x2090)  # a global no site says how to reach
PACK_VTABLE = (0x2348, 0x2368)   # test::Virt's vtable: [Virt1, Virt2, Leaf2], the only way to reach the Virts
PACK_TABLE = (0x2390, 0x23B0)    # a table of callbacks without RTTI: [Cb1, Cb2], the only way to reach them
PACK_INLINED = (0x2060, 0x20A0)  # a global that only two copies of the same inlined code read


def build_pack_image(new: bool) -> bytes:
    """The reference build (new=False), or a later build: every function and the global moved, `Changed`
    has different code after its first 12 bytes, and `Gone` was removed."""
    img, opt = _headers(PACK_NEW_TIMESTAMP if new else TIMESTAMP)
    at = {k: v[new] for k, v in PACK_FUNCTIONS.items()}
    g, counter = PACK_GLOBAL[new], PACK_COUNTER[new]
    code = {
        # mov rax, [rip+global]; mov rcx, [rax+30h]; call Direct; ret
        "LoadGlobal": lambda a: b"\x48\x8B\x05" + _rel32(a, 7, g) + b"\x48\x8B\x48\x30\xE8"
        + _rel32(a + 11, 5, at["Direct"]) + b"\xC3",
        "Direct": lambda a: b"\x40\x53\x48\x83\xEC\x20\x8B\xD9\x33\xC0\x48\x83\xC4\x20\x5B\xC3",
        # push rbp; push r14; sub rsp, 20h; call Direct; add rsp, 20h; pop r14; pop rbp; ret
        "CallsDirect": lambda a: b"\x55\x41\x56\x48\x83\xEC\x20\xE8" + _rel32(a + 7, 5, at["Direct"])
        + b"\x48\x83\xC4\x20\x41\x5E\x5D\xC3",
        # mov [rsp+8], rbx; push rdi; sub rsp, 20h; mov edi, ecx; call Direct; mov eax, edi (new: lea eax,
        # [rdi+1]); add rsp, 20h; pop rdi; ret
        "Changed": lambda a: b"\x48\x89\x5C\x24\x08\x57\x48\x83\xEC\x20\x8B\xF9\xE8"
        + _rel32(a + 12, 5, at["Direct"]) + (b"\x8D\x47\x01" if new else b"\x8B\xC7") + b"\x48\x83\xC4\x20\x5F\xC3",
        # nop dword [rax+rax]; mov rax, rcx; add rax, 8; ret
        "Gone": lambda a: b"\x0F\x1F\x44\x00\x00\x48\x8B\xC1\x48\x83\xC0\x08\xC3",
        # sub rsp, 28h; call Dup1; mov [rsp+20h], eax; call Dup2; mov [rip+counter], eax; add rsp, 28h; ret
        "CallsDup": lambda a: b"\x48\x83\xEC\x28\xE8" + _rel32(a + 4, 5, at["Dup1"]) + b"\x89\x44\x24\x20\xE8"
        + _rel32(a + 13, 5, at["Dup2"]) + b"\x89\x05" + _rel32(a + 18, 6, counter) + b"\x48\x83\xC4\x28\xC3",
        # Two identical short functions: mov eax, ecx; add eax, edx; ret. Only their callers tell them apart.
        "Dup1": lambda a: b"\x8B\xC1\x03\xC2\xC3",
        "Dup2": lambda a: b"\x8B\xC1\x03\xC2\xC3",
        # sub rsp, 28h; call Leaf1; mov rcx, rax; call Leaf2; add rsp, 28h; ret
        "CallsLeaf": lambda a: b"\x48\x83\xEC\x28\xE8" + _rel32(a + 4, 5, at["Leaf1"]) + b"\x48\x8B\xC8\xE8"
        + _rel32(a + 12, 5, at["Leaf2"]) + b"\x48\x83\xC4\x28\xC3",
        # Two identical leaf functions: mov rax, rcx; shl rax, 4; ret.
        "Leaf1": lambda a: b"\x48\x8B\xC1\x48\xC1\xE0\x04\xC3",
        "Leaf2": lambda a: b"\x48\x8B\xC1\x48\xC1\xE0\x04\xC3",
        # Two identical virtual functions that nothing calls directly: lea eax, [rcx+rdx]; ret.
        "Virt1": lambda a: b"\x8D\x04\x11\xC3",
        "Virt2": lambda a: b"\x8D\x04\x11\xC3",
        # lea rax, [rip+vtable]; mov [rcx], rax; mov rax, rcx; ret: the constructor, the only code that
        # uses the vtable.
        "MakeVirt": lambda a: b"\x48\x8D\x05" + _rel32(a, 7, PACK_VTABLE[new]) + b"\x48\x89\x01\x48\x8B\xC1\xC3",
        # Two identical leaf callbacks that nothing calls directly: lea rax, [rcx+10h]; ret.
        "Cb1": lambda a: b"\x48\x8D\x41\x10\xC3",
        "Cb2": lambda a: b"\x48\x8D\x41\x10\xC3",
        # sub rsp, 28h; lea rax, [rip+table]; call [rax+8]; add rsp, 28h; ret: the only code that uses the table.
        "UsesTable": lambda a: b"\x48\x83\xEC\x28\x48\x8D\x05" + _rel32(a + 4, 7, PACK_TABLE[new])
        + b"\xFF\x50\x08\x48\x83\xC4\x28\xC3",
        # Two functions with their own first instructions, then the same inlined code: 18 times add rax, 1;
        # mov eax, [rip+global]; add rsp, 20h; ret. Only the function around it tells the two reads apart.
        "Inl1": lambda a: b"\x48\x89\x5C\x24\x08\x48\x83\xEC\x20" + b"\x48\x83\xC0\x01" * 18 + b"\x8B\x05"
        + _rel32(a + 81, 6, PACK_INLINED[new]) + b"\x48\x83\xC4\x20\xC3",
        "Inl2": lambda a: b"\x48\x89\x74\x24\x10\x48\x83\xEC\x20" + b"\x48\x83\xC0\x01" * 18 + b"\x8B\x05"
        + _rel32(a + 81, 6, PACK_INLINED[new]) + b"\x48\x83\xC4\x20\xC3",
        # mov rax, imm64; ret, where the immediate's bytes read as mov eax, [rip+x] with x 5 bytes into the
        # global: not an instruction the function has, so not a hint for a field of the global.
        "Decoy": lambda a: b"\x48\xB8\x8B\x05" + _rel32(a + 2, 6, g + 5) + b"\x90\x90\xC3",
    }
    pdata = []
    for name, a in at.items():
        if a is None:
            continue
        body = code[name](a)
        img[a : a + len(body)] = body
        if name not in PACK_LEAVES:
            pdata.append((a, a + len(body)))
    # MSVC x64 RTTI for test::Virt: its TypeDescriptor, and a complete object locator before the vtable.
    vt = PACK_VTABLE[new]
    img[0x2200:0x2220] = struct.pack("<QQ", 0, 0) + b".?AVVirt@test@@\0"
    struct.pack_into("<6I", img, vt - 0x48, 1, 0, 0, 0x2200, 0, vt - 0x48)
    struct.pack_into("<QQQQ", img, vt - 8, IMAGE_BASE + vt - 0x48, IMAGE_BASE + at["Virt1"], IMAGE_BASE + at["Virt2"],
                     IMAGE_BASE + at["Leaf2"])
    struct.pack_into("<QQ", img, PACK_TABLE[new], IMAGE_BASE + at["Cb1"], IMAGE_BASE + at["Cb2"])
    img[0x27F0:0x27F4] = bytes([1, 0, 0, 0])
    for i, (b, e) in enumerate(sorted(pdata)):
        struct.pack_into("<III", img, 0x2700 + 12 * i, b, e, 0x27F0)
    struct.pack_into("<II", img, opt + 112 + 3 * 8, 0x2700, 12 * len(pdata))
    return bytes(img)


def pack_spec() -> dict:
    """The pack.json an author would write for the reference build."""
    f = {k: v[0] for k, v in PACK_FUNCTIONS.items()}
    return {
        "pack": 1,
        "name": "test-pack",
        "reference": {"build": "fixture-1.0", "pe_timestamp": f"0x{TIMESTAMP:08X}",
                      "size_of_image": f"0x{SIZE_OF_IMAGE:X}"},
        "sites": [
            {"name": "Pack::LoadGlobal", "rva": hex(f["LoadGlobal"]), "kind": "function", "verify": "body"},
            {"name": "Pack::Direct", "rva": hex(f["Direct"]), "kind": "function"},
            {"name": "Pack::CallsDirect_call", "rva": hex(f["CallsDirect"] + 7), "kind": "code", "verify": "body"},
            {"name": "Pack::Changed_call", "rva": hex(f["Changed"] + 12), "kind": "code", "verify": "body"},
            {"name": "Pack::Gone", "rva": hex(f["Gone"]), "kind": "function"},
            {"name": "Pack::sGlobal", "rva": hex(PACK_GLOBAL[0]), "kind": "data", "ref": hex(f["LoadGlobal"])},
            {"name": "Pack::Dup1", "rva": hex(f["Dup1"]), "kind": "function"},
            {"name": "Pack::Dup2", "rva": hex(f["Dup2"]), "kind": "function", "verify": "body"},
            {"name": "Pack::Dup1_add", "rva": hex(f["Dup1"] + 2), "kind": "code"},
            {"name": "Pack::sCounter", "rva": hex(PACK_COUNTER[0]), "kind": "data"},
            {"name": "Pack::Virt2", "rva": hex(f["Virt2"]), "kind": "function"},
            {"name": "Pack::Cb2", "rva": hex(f["Cb2"]), "kind": "function"},
        ],
    }


# What `cdal pack sign` writes for pack_spec() (a test checks it), so the C++ tests get a compiled pack
# without needing capstone: id, name, kind, pattern, ops, body checked, reference value, new value.
PACK_SYMBOLS = [
    (1, "Pack::LoadGlobal", "function", "48 8B 05 ?? ?? ?? ?? 48 8B 48 30 E8", [], True, 0x1100, 0x1180),
    (2, "Pack::Direct", "function", "40 53 48 83 EC ?? 8B D9 33 C0 48 83 C4", [], False, 0x1200, 0x1240),
    (3, "Pack::CallsDirect_call", "code", "55 41 56 48 83 EC ?? E8 ?? ?? ?? ?? 48 83 C4", ["add 0x7"], True, 0x1307, 0x1387),
    (4, "Pack::Changed_call", "code", "48 89 5C 24 ?? 57 48 83 EC ?? 8B F9", ["add 0xc"], True, 0x140C, None),
    (5, "Pack::Gone", "function", "0F 1F 44 00 00 48 8B C1 48 83 C0 08", [], False, 0x1500, None),
    (6, "Pack::sGlobal", "data", "48 8B 05 ?? ?? ?? ?? 48 8B 48 30 E8", ["rip 3 7"], False, 0x2040, 0x2080),
    # Found through their callers and the instruction that writes the global.
    (7, "Pack::Dup1", "function", "E8 ?? ?? ?? ?? 89 44 24 ?? E8 ?? ?? ?? ?? 89 05 ?? ?? ?? ?? 48 83 C4", ["rip 1 5"], False, 0x1700, 0x1780),
    (8, "Pack::Dup2", "function", "89 44 24 ?? E8 ?? ?? ?? ?? 89 05 ?? ?? ?? ?? 48 83 C4", ["add 0x4", "rip 1 5"], True, 0x1720, 0x17A0),
    (9, "Pack::Dup1_add", "code", "E8 ?? ?? ?? ?? 89 44 24 ?? E8 ?? ?? ?? ?? 89 05 ?? ?? ?? ?? 48 83 C4", ["rip 1 5", "add 0x2"], False,
     0x1702, 0x1782),
    (10, "Pack::sCounter", "data", "89 44 24 ?? E8 ?? ?? ?? ?? 89 05 ?? ?? ?? ?? 48 83 C4", ["add 0x9", "rip 2 6"], False,
     0x2050, 0x2090),
    # Only a vtable and a table of callbacks hold these: the table, then the pointer in it.
    (11, "Pack::Virt2", "function", "rtti .?AVVirt@test@@", ["ptr 0x8"], False, 0x1A20, 0x1AA0),
    (12, "Pack::Cb2", "function", "8D 05 ?? ?? ?? ?? FF 50 08 48 83 C4", ["rip 2 6", "ptr 0x8"], False,
     0x1C20, 0x1CA0),
]


def write_pack(out) -> None:
    """A compiled pack: `exact/` with the reference and the new build's files, `scan/` with signatures only."""
    import json
    import tempfile
    from pathlib import Path

    from . import pack

    with tempfile.TemporaryDirectory() as tmp:
        db = Path(tmp) / "db"
        (db / "symbols").mkdir(parents=True)
        (db / "builds").mkdir()
        syms = [{"id": i, "name": n, "kind": k, "signatures": [{"pattern": p, "ops": o}]}
                for i, n, k, p, o, _, _, _ in PACK_SYMBOLS]
        (db / "symbols" / "pack.json").write_text(json.dumps({"symbols": syms}))
        (db / "ids.lock.json").write_text(json.dumps({"ids": {str(i): {"name": n, "kind": k}
                                                              for i, n, k, *_ in PACK_SYMBOLS}}))
        (db / "fingerprints.json").write_text(json.dumps({"sites": {str(s[0]): {} for s in PACK_SYMBOLS if s[5]}}))
        for build, ts, col, status in (("fixture-1.0", TIMESTAMP, 6, None), ("fixture-2.0", PACK_NEW_TIMESTAMP, 7, 1)):
            values = {str(s[0]): {"value": hex(s[col]), "status": "verified" if s[5] or not status else "resolved"}
                      for s in PACK_SYMBOLS if s[col] is not None}
            (db / "builds" / f"{build}.json").write_text(json.dumps(
                {"build": build, "pe_timestamp": hex(ts), "size_of_image": hex(SIZE_OF_IMAGE), "values": values}))
        files = pack.compile_pack(db, "test-pack", Path(out) / "exact")
        (Path(out) / "scan").mkdir(parents=True, exist_ok=True)
        (Path(out) / "scan" / files[0].name).write_bytes(files[0].read_bytes())


# --- Function matching: a later build where the compiler rewrote every function ----------------------

MATCH_NEW_TIMESTAMP = 0x6A3D0000
# name -> (reference address, address in the new build)
MATCH_FUNCTIONS = {
    "Root": (0x1100, 0x1300),
    "Small": (0x1200, 0x1100),
    "Big": (0x1300, 0x1180),
    "Inner": (0x1400, 0x1500),
}
MATCH_GLOBAL = (0x2040, 0x2088)
MATCH_STRING = (0x2400, 0x2480)
MATCH_KOREAN = "아이템 정보를 찾을 수 없다"  # "item info not found": the kind of message the game logs


def build_match_image(new: bool) -> bytes:
    """Four functions that do the same on both builds, with every function moved and its code rewritten
    (other registers, other stack offsets), so no byte signature of the reference build matches. Only the
    strings Root uses, and who calls whom, stay the same."""
    img, opt = _headers(MATCH_NEW_TIMESTAMP if new else TIMESTAMP)
    at = {k: v[new] for k, v in MATCH_FUNCTIONS.items()}
    g, s = MATCH_GLOBAL[new], MATCH_STRING[new]
    text = b"match: root " + MATCH_KOREAN.encode("utf-8") + b"\0"
    img[s : s + len(text)] = text
    code = {
        # sub rsp, 28h (new: 38h); lea rcx, [rip+string]; call Small; call Big; add rsp; ret
        "Root": lambda a: b"\x48\x83\xEC" + (b"\x38" if new else b"\x28") + b"\x48\x8D\x0D" + _rel32(a + 4, 7, s)
        + b"\xE8" + _rel32(a + 11, 5, at["Small"]) + b"\xE8" + _rel32(a + 16, 5, at["Big"])
        + b"\x48\x83\xC4" + (b"\x38" if new else b"\x28") + b"\xC3",
        # mov rax, [rip+global]; mov rcx, [rax+30h] (new: mov rdx, [rax+38h]); ret
        "Small": lambda a: (b"\x48\x8B\x05" + _rel32(a, 7, g) + (b"\x48\x8B\x50\x38" if new else b"\x48\x8B\x48\x30"))
        + b"\xC3",
        # push rbx; sub rsp, 20h; mov ebx, ecx (new: mov ebx, edx); nop; nop; call Inner; mov eax, ebx; add rsp, 20h;
        # pop rbx; ret
        "Big": lambda a: b"\x53\x48\x83\xEC\x20" + (b"\x8B\xDA" if new else b"\x8B\xD9") + b"\x90\x90\xE8"
        + _rel32(a + 9, 5, at["Inner"]) + b"\x8B\xC3\x48\x83\xC4\x20\x5B\xC3",
        # xor eax, eax (new: mov eax, 0); ret
        "Inner": lambda a: (b"\xB8\x00\x00\x00\x00" if new else b"\x33\xC0") + b"\xC3",
    }
    pdata = []
    for name, a in at.items():
        body = code[name](a)
        img[a : a + len(body)] = body
        pdata.append((a, a + len(body)))
    img[0x27F0:0x27F4] = bytes([1, 0, 0, 0])
    for i, (b, e) in enumerate(sorted(pdata)):
        struct.pack_into("<III", img, 0x2700 + 12 * i, b, e, 0x27F0)
    struct.pack_into("<II", img, opt + 112 + 3 * 8, 0x2700, 12 * len(pdata))
    return bytes(img)
