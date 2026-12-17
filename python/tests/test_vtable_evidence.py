"""A new leading virtual can move all surviving pointers together (PF-168)."""

import struct

import pytest

from cdal_tools import audit, fixture, pack, pe, repair, sourcedb
from cdal_tools.request import Functions
from cdal_tools.sourcedb import Signature, Symbol

BASE = 0x2548
FIRST = Signature(fixture.SYMBOLS[0][3], ["find_ptr"])
SECOND = Signature(fixture.SYMBOLS[2][3], ["find_ptr", "add -8"])
RTTI = Signature("rtti .?AVBase@test@@")
WRITER = Signature("48 8D 05 ?? ?? ?? ?? 48 89 01", ["rip 3 7"])


def image(shift=False, writer=None):
    raw = bytearray(fixture.build_image())
    if shift:
        # Keep a real RTTI locator and move both unique old entries.
        raw[BASE + 8:BASE + 24] = raw[BASE:BASE + 16]
        struct.pack_into("<Q", raw, BASE, fixture.IMAGE_BASE + 0x1300)
    if writer is None:
        raw[0x1500] = 0xCC
    else:
        struct.pack_into("<i", raw, 0x1503, writer - 0x1507)
    return pe.map_image(bytes(raw))


def table(*sigs):
    return Symbol(1, "Test::Base", "vtable", signatures=list(sigs))


@pytest.mark.parametrize("slots", [[FIRST], [SECOND], [FIRST, SECOND], [FIRST, SECOND, WRITER]])
def test_slot_agreement_does_not_establish_a_start(slots):
    img = image(shift=True)
    sym = table(*slots)
    value, error, hits = repair.resolve_symbol(sym, img, Functions(img))
    assert {r.value for r in hits if r.ok} == {BASE + 8}
    assert value is None and "vtable find_ptr" in error
    meta = {"1": audit.match_entry(sym, hits)}
    assert not audit.resolved_firmly(sym, BASE + 8, meta)
    prev = sourcedb.Build("old", 0, 0, {1: sourcedb.BuildValue(BASE)}, {})
    db = sourcedb.SourceDB(None, [sym], [prev], {})
    findings = audit.signature_findings(db, {1: BASE + 8}, img, prev, image(), meta)
    assert findings[0].why == [error] and not findings[0].cleared


def test_slot_warning_does_not_replace_a_lost_proof():
    img = image()
    sym = table(FIRST, SECOND, WRITER)
    sym.game_code = {"signature": 2, "checked_builds": ["new"]}
    _, error, hits = repair.resolve_symbol(sym, img, Functions(img))
    prev = sourcedb.Build("old", 0, 0, {1: sourcedb.BuildValue(BASE)}, {})
    db = sourcedb.SourceDB(None, [sym], [prev], {})
    findings = audit.signature_findings(db, {1: BASE}, img, prev, img, {"1": audit.match_entry(sym, hits)}, "new")
    assert error in findings[0].why
    assert any("game_code.signature" in w for w in findings[0].why)


@pytest.mark.parametrize("direct", [RTTI, WRITER])
def test_direct_evidence_is_order_independent_and_conflicts_still_veto(direct):
    for sym in (table(FIRST, SECOND, direct), table(direct, SECOND, FIRST)):
        img = image(writer=BASE)
        assert repair.resolve_symbol(sym, img, Functions(img))[:2] == (BASE, "")
        img = image(shift=True, writer=BASE)
        value, error, _ = repair.resolve_symbol(sym, img, Functions(img))
        assert value is None and error.startswith("signatures disagree")


def test_only_independent_direct_hits_count():
    for other in (Signature("90", ["rip 3 7", "add -8"]), Signature("90", ["rip 3 7"], index=0),
                  Signature("90", ["find_ptr", "ptr 0", "rip 3 7"]), Signature("90", ["ptr 0"])):
        assert sourcedb.vtable_scan_error(table(FIRST, other), [0, 1])
    direct = Signature("90", ["rip 3 7", "expect 90"])
    assert not sourcedb.vtable_scan_error(table(FIRST, direct), [0, 1])
    assert not sourcedb.vtable_scan_error(Symbol(1, "F", "function", signatures=[FIRST]), [0])


def test_pack_checks_all_routes_before_recording_a_value(tmp_path, monkeypatch):
    db = sourcedb.SourceDB(tmp_path, [table(SECOND, FIRST, WRITER)], [], {})
    monkeypatch.setattr(sourcedb, "load", lambda _: db)
    for img in (image(shift=True), image(shift=True, writer=BASE)):
        result = pack.resolve(tmp_path, img)
        assert 1 in result.failed and not result.found
    assert pack.resolve(tmp_path, image(writer=BASE)).found == {1: BASE}


def adjacent(between=b""):
    raw = bytearray(fixture.build_image())
    # Append a stripped table directly after Base. Its writer is inside .pdata.
    struct.pack_into("<QQ", raw, BASE + 16, fixture.IMAGE_BASE + 0x1300, fixture.IMAGE_BASE + 0x1400)
    code = b"\x48\x8d\x05" + struct.pack("<i", BASE + 16 - 0x1307) + between + b"\x48\x89\x01"
    raw[0x1300:0x1300 + len(code)] = code
    return pe.map_image(bytes(raw))


@pytest.mark.parametrize("between", [b"\x31\xc0", b"\xb4\x01", b"\xeb\x00", b"\xc3", b"\xe8\0\0\0\0"])
def test_clobbers_and_control_flow_break_the_store(between):
    pytest.importorskip("capstone")
    pytest.importorskip("numpy")
    from cdal_tools import match, vtable_evidence as vt

    idx = vt.Index(match._disassembler(), pack.CodeMap(adjacent(between)))
    assert not idx.stores(BASE + 16)


def test_adjacent_stripped_table_is_visible_without_target_labels():
    pytest.importorskip("capstone")
    pytest.importorskip("numpy")
    from cdal_tools import diff_query, match

    img = adjacent()
    session = diff_query.Session(img, img, "old", "new")
    session.db = sourcedb.SourceDB(None, [table(FIRST)], [], {})
    session.values = {"old": {1: BASE + 16}, "new": {1: 0xDEAD}}
    session.shared.matching.pairs = {0x1300: match.Pair(0x1300, "string"), 0x1400: match.Pair(0x1400, "rtti")}
    assert session.shared.old_codemap.table_start(BASE + 16) == BASE
    assert not session.handle({"cmd": "vtable-evidence", "sym": 1})["ok"]
    assert not session.handle({"cmd": "vtable-evidence", "old": BASE, "new": BASE + 1})["ok"]
    result = session.handle({"cmd": "vtable-evidence", "sym": 1, "new": BASE + 24})["result"]
    assert result["proposed"] == f"0x{BASE + 24:X}"
    candidates = {int(c["rva"], 0): c for c in result["candidates"]}
    assert candidates[BASE + 16]["matched_writer"] and not candidates[BASE + 24]["stores"]
    assert candidates[BASE + 16]["slots"] == []  # repeated pointer and a position-only match
    assert session._vtable_indexes[0].prefix(BASE) == [0x1100, 0x1200]
    assert candidates[BASE + 24]["status"] == "insufficient"
    assert candidates[BASE + 16]["common_prefix"] == 2


def test_equal_length_is_not_evidence_and_holder_conflicts_veto():
    pytest.importorskip("capstone")
    pytest.importorskip("numpy")
    from cdal_tools import match, vtable_evidence as vt

    img = image()
    md = match._disassembler()
    ix = vt.Index(md, pack.CodeMap(img))
    m = match.Matching(None, None)
    match_info = vt.compare(ix, ix, m, BASE, BASE)["candidates"][0]
    assert match_info["same_rtti"] and match_info["status"] == "review"
    assert match_info["distinct_prefix_bodies"] == 2
    raw = bytearray(img.data)
    raw[BASE:BASE + 16] = raw[BASE + 8:BASE + 16] + raw[BASE:BASE + 8]
    altered = vt.Index(md, pack.CodeMap(pe.map_image(bytes(raw))))
    for f in (0x1100, 0x1200):
        m.add(f, f, "string")
    bad = vt.compare(ix, altered, m, BASE, BASE)["candidates"][0]
    assert bad["common_prefix"] == 0
    assert bad["slots"] == [{"old": 0, "new": 1}, {"old": 1, "new": 0}]
    assert bad["status"] == "conflict" and bad["conflict"]
