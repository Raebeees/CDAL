"""Stored BSX contracts, append-only database trailer, and checked operand extraction."""

import copy
import json
import struct
from pathlib import Path

import pytest

from cdal_tools import audit, binfmt, bsx_events, cli, fixture, layout, match, pe, sourcedb
from cdal_tools.pattern import PatternError, parse_ops, recipe_text, resolve_signature

REPO = Path(__file__).resolve().parents[2]


def test_checked_ids_roundtrip_and_legacy():
    legacy = fixture.exact_db()
    f = binfmt.read(legacy)
    assert f.checked_ids == [] and binfmt.write(f) == legacy
    f.checked_ids = [4, 2]
    data = binfmt.write(f)
    assert data[binfmt.HEADER.size:len(legacy)] == legacy[binfmt.HEADER.size:]
    assert binfmt.read(data).checked_ids == [2, 4]
    # Old readers ignore the appended data and the unknown flag.
    assert binfmt.HEADER.unpack_from(data)[1] == 1
    f.checked_ids = [6]  # missing, even though the ID exists
    with pytest.raises(ValueError, match="stored"):
        binfmt.write(f)
    f.checked_ids = [2, 2]
    with pytest.raises(ValueError, match="unique"):
        binfmt.write(f)
    f.checked_ids, f.flags = [2], 0
    with pytest.raises(ValueError, match="build database"):
        binfmt.write(f)


@pytest.mark.parametrize("bad", ["truncated", "version", "count", "duplicate", "missing", "unsorted", "scan"])
def test_checked_trailer_refuses_malformed_data(bad):
    f = binfmt.read(fixture.exact_db())
    f.checked_ids = [2, 4]
    data = bytearray(binfmt.write(f))
    at = len(data) - 20
    if bad == "truncated":
        del data[-1:]
    elif bad == "version":
        struct.pack_into("<I", data, at + 4, 2)
    elif bad == "count":
        struct.pack_into("<I", data, at + 8, 0xFFFFFFFF)
    elif bad == "duplicate":
        struct.pack_into("<II", data, at + 12, 2, 2)
    elif bad == "missing":
        struct.pack_into("<II", data, at + 12, 2, 6)
    elif bad == "unsorted":
        struct.pack_into("<II", data, at + 12, 4, 2)
    else:
        struct.pack_into("<H", data, 6, binfmt.FLAG_CHECKED_IDS)
    with pytest.raises(ValueError):
        binfmt.read(data)


@pytest.mark.parametrize("value,mask", [(0, 0x12345678), (0x92F, 0x288733), (0xFFFF, 0)])
def test_xor32_extracts_checked_instruction_operands(value, mask):
    data = bytearray(fixture.build_image())
    at, target = 0x1800, 0x2080
    data[at:at + 11] = b"\xB9" + struct.pack("<I", value ^ mask) + b"\x33\x0D" + struct.pack("<i", target - at - 11)
    struct.pack_into("<I", data, target, mask)
    pattern = "B9 ?? ?? ?? ?? 33 0D ?? ?? ?? ??"
    ops = parse_ops("read xor32 0")
    assert recipe_text(ops) == "read xor32 0x0"
    got = resolve_signature(pe.map_image(data), pattern, ops)
    assert got.ok and got.is_value and got.value == value
    # A different instruction and a RIP target outside the image fail closed.
    data[at + 6] = 0x15
    got = resolve_signature(pe.map_image(data), "B9 ?? ?? ?? ?? 33 ?? ?? ?? ?? ??", ops)
    assert not got.ok
    data[at + 6] = 0x0D
    struct.pack_into("<i", data, at + 7, 0x10000)
    assert not resolve_signature(pe.map_image(data), pattern, ops).ok
    with pytest.raises(PatternError):
        parse_ops("read xor32 0; add 1")


@pytest.mark.parametrize("value,imm", [(0, 0x12345678), (0xA05, 0x480822C0), (0xFFFF, 0)])
def test_sub32_extracts_checked_instruction_operands(value, imm):
    data = bytearray(fixture.build_image())
    at, target = 0x1800, 0x2080
    data[at:at + 12] = b"\x8B\x0D" + struct.pack("<i", target - at - 6) + b"\x81\xE9" + struct.pack("<I", imm)
    struct.pack_into("<I", data, target, (value + imm) & 0xFFFFFFFF)
    pattern = "8B 0D ?? ?? ?? ?? 81 E9 ?? ?? ?? ??"
    ops = parse_ops("read sub32 0")
    assert recipe_text(ops) == "read sub32 0x0"
    got = resolve_signature(pe.map_image(data), pattern, ops)
    assert got.ok and got.is_value and got.value == value
    # A different instruction and a RIP target outside the image fail closed.
    data[at + 7] = 0xE8
    got = resolve_signature(pe.map_image(data), "8B 0D ?? ?? ?? ?? 81 ?? ?? ?? ?? ??", ops)
    assert not got.ok
    data[at + 7] = 0xE9
    struct.pack_into("<i", data, at + 2, 0x10000)
    assert not resolve_signature(pe.map_image(data), pattern, ops).ok
    with pytest.raises(PatternError):
        parse_ops("read sub32 0; add 1")


def test_bsx_missing_inventory_covers_new_and_previously_missing_ids():
    db = sourcedb.load(REPO / "db")
    latest = max(db.builds, key=lambda b: b.pe_timestamp)
    # Only IDs accounted for on purpose may be missing: the maintainer's bsx_held list, IDs a patch day
    # quarantined (Wave 1 stores a build with them quarantined; BSX keeps their events off), or contract adapters.
    held = bsx_events.held_names(db, latest)
    assert set(held) <= bsx_events.required_names()
    accounted = set(latest.meta.get("bsx_held", [])) | _quarantined(latest) | set(sourcedb.adapters_of(latest))
    assert bsx_events.missing_required(db, set(latest.values) | accounted) == []
    values = dict(db.builds[-1].values)
    for sid in accounted:
        values[sid] = 0  # the checks below remove one ID at a time from a complete list
    # 760-774 replaced build-selected operands; 248/249 and 775-777 moved on 1.0.0.3663.
    for sid in (*range(760, 778), 248, 249):
        smaller = dict(values)
        del smaller[sid]
        assert db.by_id()[sid].name in bsx_events.missing_required(db, smaller)
        text = "\n".join(bsx_events.report_lines(db, smaller))
        assert "missing: " in text and db.by_id()[sid].name in text
    # Missing from every build is still a blocker; this is not only a lost-ID check.
    for b in db.builds:
        b.values.pop(760)
    assert "UIGamePlayControl::Phase" in bsx_events.missing_required(db, db.builds[-1].values)


def _quarantined(build) -> set[int]:
    return {int(k) for k in build.meta.get("quarantined", {})}


def test_quarantined_bsx_ids_pass_the_missing_invariant_but_other_missing_ids_fail():
    db = sourcedb.load(REPO / "db")
    latest = max(db.builds, key=lambda b: b.pe_timestamp)
    symbols = db.by_name()
    every = [n for n in bsx_events.required_names() if n in symbols and not symbols[n].retired]
    stand_ins = {bsx_events.DEFINITION_ROWS, *bsx_events.DEFINITION_ROWS_205,
                 bsx_events.DEFINITION_NAME, bsx_events.DEFINITION_NAME_206,
                 bsx_events.QUEUE_REQUEST, bsx_events.QUEUE_REQUEST_OUT,
                 bsx_events.CUTSCENE_HANDLE, *bsx_events.CUTSCENE_OWNER_PATH,
                 bsx_events.AFTER_COMPLETION_BROADCAST,
                 bsx_events.FINISH_AFTER_COMPLETION_BROADCAST}  # these can stand in for each other
    required = sorted(symbols[n].id for n in every if n not in stand_ins)
    complete = {**latest.values, **{symbols[n].id: 1 for n in every}}
    gone, other = required[0], required[1]
    without = {k: v for k, v in complete.items() if k not in (gone, other)}
    build = copy.deepcopy(latest)
    build.meta["quarantined"] = {str(gone): "no signature matches on this build"}
    build.meta.pop("bsx_held", None)
    accounted = set(build.meta.get("bsx_held", [])) | _quarantined(build)
    # The quarantined ID is accounted for; the other one is neither quarantined nor held, so it still fails.
    assert bsx_events.missing_required(db, set(without) | accounted) == [db.by_id()[other].name]
    build.meta["quarantined"][str(other)] = "flagged by the audit"
    assert bsx_events.missing_required(db, set(without) | _quarantined(build)) == []


def test_audit_checked_list_requires_previous_checked_contract_and_comparison():
    db = sourcedb.load(REPO / "db")
    previous = db.builds[-2]
    values = db.builds[-1].values
    result = audit.AuditResult(previous.build, True)
    # A Wave-1 build stores no value for quarantined IDs, so only the previous build's checked IDs that still
    # have a value carry over.
    expected = [sid for sid in previous.meta["checked_ids"] if sid in values]
    assert expected
    checked = bsx_events.checked_after_audit(db, values, previous, result)
    assert checked == expected
    complete = {**values, **{sid: 1 for sid in previous.meta["checked_ids"]}}
    assert bsx_events.checked_after_audit(db, complete, previous, result) == previous.meta["checked_ids"]
    assert bsx_events.checked_after_audit(db, values, None, result) == []
    result.compared = False
    assert bsx_events.checked_after_audit(db, values, previous, result) == []
    result.compared = True
    result.security, result.previous_security = {"CFG": True}, {"CFG": False}
    assert bsx_events.checked_after_audit(db, values, previous, result) == []
    result.security = {}
    # Any ID the previous build approved (which ones depends on the newest builds in db/).
    sid = checked[0]
    for field in ("findings", "changed_code", "relaxed"):
        finding = audit.Finding(sid, "checked", "function", 1, 2, [])
        setattr(result, field, [finding])
        assert sid not in bsx_events.checked_after_audit(db, values, previous, result)
        setattr(result, field, [])
    result.doubts = [match.Doubt(sid, "checked", "function", 1, 2, "medium", "possible move")]
    assert bsx_events.checked_after_audit(db, values, previous, result) == checked
    result.doubts[0].confidence = "high"
    assert bsx_events.checked_after_audit(db, values, previous, result) == checked[1:]
    result.doubts.clear()
    result.layout = [layout.Drift(sid, "checked", "function", [8], (1, 1), "field moved")]
    assert bsx_events.checked_after_audit(db, values, previous, result) == checked[1:]
    result.layout.clear()
    result.incomplete.append("comparison interrupted")
    assert bsx_events.checked_after_audit(db, values, previous, result) == []
    result.incomplete.clear()
    fewer = dict(values)
    del fewer[sid]
    assert sid not in bsx_events.checked_after_audit(db, fewer, previous, result)
    previous.meta["checked_ids"].remove(sid)
    assert sid not in bsx_events.checked_after_audit(db, values, previous, result)


def test_source_checked_ids_validation_and_compile(tmp_path):
    db = sourcedb.load(REPO / "db")
    build = db.builds[-1]
    original = copy.deepcopy(build.meta)
    for bad in ([34, 34], [35, 34], [999999], [True], "34"):
        build.meta["checked_ids"] = bad
        assert any("checked_ids" in e for e in sourcedb.validate(db))
    build.meta = original
    sourcedb.compile_all(db, tmp_path)
    compiled = binfmt.read((tmp_path / f"cdal-{build.build}.cdal").read_bytes())
    assert compiled.checked_ids == build.meta.get("checked_ids", [])
    assert binfmt.read((tmp_path / "cdal-signatures.cdal").read_bytes()).checked_ids == []


def test_patch_audit_writes_checked_data_and_resolve_invalidates_it(tmp_path, monkeypatch):
    pytest.importorskip("capstone")
    root = tmp_path / "db"
    (root / "symbols").mkdir(parents=True)
    (root / "builds").mkdir()
    (root / "symbols/test.json").write_text(json.dumps({"symbols": [{
        "id": 34, "name": "ClientEquipment::Equip", "kind": "function",
        "signatures": [{"pattern": "40 53 48 83 EC 20 8B D9", "ops": []}]}]}))
    for name, delta in (("old", 0), ("future-data", 1)):
        data = bytearray(fixture.build_image())
        struct.pack_into("<I", data, 0x88, fixture.TIMESTAMP + delta)
        (tmp_path / f"{name}.exe").write_bytes(data)
        (root / f"builds/{name}.json").write_text(json.dumps({
            "build": name, "pe_timestamp": hex(fixture.TIMESTAMP + delta), "size_of_image": hex(fixture.SIZE_OF_IMAGE),
            "checked_ids": [34], "values": {"34": {"value": "0x1300", "status": "verified"}}}))
    assert cli.main(["--db", str(root), "lock"]) == 0
    summary = tmp_path / "resolve.json"
    args = ["--db", str(root), "resolve", str(tmp_path / "future-data.exe"), "--build", "future-data",
            "--json", str(summary)]
    assert cli.main(args) == 0
    new_file = root / "builds/future-data.json"
    assert "checked_ids" not in json.loads(new_file.read_text())
    assert "UIGamePlayControl::Phase" in json.loads(summary.read_text())["bsx_missing"]
    report = tmp_path / "audit.json"
    args = ["--db", str(root), "audit", str(tmp_path / "future-data.exe"), "--build", "future-data",
            "--previous", "old", "--previous-image", str(tmp_path / "old.exe"),
            "--write-bsx-checks", "--json", str(report)]
    assert cli.main(args) == 0
    assert json.loads(new_file.read_text())["checked_ids"] == [34]
    assert json.loads(report.read_text())["bsx_checked_ids"] == [34]
    # A strict run writes the clean subset before returning failure. A blocked prototype must be gone.
    blocked = audit.AuditResult("old", True, layout=[
        layout.Drift(34, "ClientEquipment::Equip", "function", [8], (1, 1), "field moved")])
    with monkeypatch.context() as patch:
        patch.setattr(audit, "audit", lambda *a, **kw: blocked)
        assert cli.main(args + ["--strict"]) == 1
        assert json.loads(new_file.read_text())["checked_ids"] == []
        assert json.loads(report.read_text())["bsx_checked_ids"] == []
    before = new_file.read_bytes()
    stale = tmp_path / "stale.json"
    stale.write_text(json.dumps({"ids": {"34": {"signatures": 1, "recipes": "another recipe",
                                              "values": {"0": "0x1300"}}}}))
    with pytest.raises(SystemExit, match="stale signature results"):
        cli.main(args + ["--match-meta", str(stale)])
    assert new_file.read_bytes() == before
    args[3] = str(tmp_path / "old.exe")
    with pytest.raises(SystemExit, match="fingerprint mismatch"):
        cli.main(args)
    assert new_file.read_bytes() == before


def test_bsx_held_must_be_sorted_unique_and_without_values(tmp_path):
    import json
    import shutil
    root = tmp_path / "db"
    shutil.copytree(REPO / "db", root)
    path = max((root / "builds").glob("*.json"), key=lambda p: int(json.loads(p.read_text())["pe_timestamp"], 0))
    doc = json.loads(path.read_text())
    stored = min(int(k) for k in doc["values"])  # an ID the newest build has a value for
    for held, ok in (([], True), ([stored], False), ([3, 2], False), ([999999], False)):
        doc["bsx_held"] = held
        if held == [3, 2]:
            for sid in held:
                doc["values"].pop(str(sid), None)
        path.write_text(json.dumps(doc))
        errors = [e for e in sourcedb.validate(sourcedb.load(root)) if "bsx_held" in e]
        assert (not errors) == ok, (held, errors)


def test_resolve_drops_held_bsx_ids_that_now_have_values(tmp_path):
    root = tmp_path / "db"
    (root / "symbols").mkdir(parents=True)
    (root / "builds").mkdir()
    (root / "symbols/test.json").write_text(json.dumps({"symbols": [
        {"id": i, "name": f"Test::Offset{i}", "kind": "offset", "signatures": []} for i in (1, 2, 3)]}))
    (root / "builds/future-data.json").write_text(json.dumps({
        "build": "future-data", "pe_timestamp": hex(fixture.TIMESTAMP), "size_of_image": hex(fixture.SIZE_OF_IMAGE),
        "bsx_held": [2, 3], "values": {"1": {"value": "0x8", "status": "resolved"}}}))
    assert cli.main(["--db", str(root), "lock"]) == 0
    db = sourcedb.load(root)
    path = cli._write_build(db, "future-data", fixture.TIMESTAMP, fixture.SIZE_OF_IMAGE, {1: 8, 2: 0x10}, {})
    assert json.loads(path.read_text())["bsx_held"] == [3]
    path = cli._write_build(sourcedb.load(root), "future-data", fixture.TIMESTAMP, fixture.SIZE_OF_IMAGE, {3: 4}, {})
    assert "bsx_held" not in json.loads(path.read_text())


def test_resolve_keeps_held_bsx_ids_held_unless_released(tmp_path, fixture_exe):
    root = tmp_path / "db"
    (root / "symbols").mkdir(parents=True)
    (root / "builds").mkdir()
    (root / "symbols/test.json").write_text(json.dumps({"symbols": [{
        "id": 34, "name": "ClientEquipment::Equip", "kind": "function",
        "signatures": [{"pattern": "40 53 48 83 EC 20 8B D9", "ops": []}]}]}))
    build_file = root / "builds/held.json"
    build_file.write_text(json.dumps({
        "build": "held", "pe_timestamp": hex(fixture.TIMESTAMP), "size_of_image": hex(fixture.SIZE_OF_IMAGE),
        "bsx_held": [34], "values": {}}))
    assert cli.main(["--db", str(root), "lock"]) == 0
    resolve = ["--db", str(root), "resolve", str(fixture_exe), "--build", "held"]
    assert cli.main(resolve) == 0
    doc = json.loads(build_file.read_text())
    assert doc["bsx_held"] == [34] and "34" not in doc["values"]
    assert cli.main(resolve + ["--release-held", "34"]) == 0
    doc = json.loads(build_file.read_text())
    assert "bsx_held" not in doc and doc["values"]["34"]["value"] == "0x1300"


def test_validate_refuses_ids_that_collapse_onto_one_address(tmp_path, capsys):
    root = tmp_path / "db"
    (root / "symbols").mkdir(parents=True)
    (root / "builds").mkdir()
    (root / "symbols/test.json").write_text(json.dumps({"symbols": [
        {"id": i, "name": f"Test::Global{i}", "kind": "data", "signatures": []} for i in (1, 2)]
        + [{"id": i, "name": f"Test::Offset{i}", "kind": "offset", "signatures": []} for i in (3, 4)]}))
    for name, delta, values in (("old", 0, {"1": "0x1000", "2": "0x2000", "3": "0x8", "4": "0x10"}),
                                ("new", 1, {"1": "0x3000", "2": "0x3000", "3": "0x8", "4": "0x8"})):
        (root / f"builds/{name}.json").write_text(json.dumps({
            "build": name, "pe_timestamp": hex(fixture.TIMESTAMP + delta), "size_of_image": hex(fixture.SIZE_OF_IMAGE),
            "values": {k: {"value": v, "status": "resolved"} for k, v in values.items()}}))
    assert cli.main(["--db", str(root), "lock"]) == 0
    # Offsets may share a value; addresses that differed on the build before may not.
    found = sourcedb.collapsed_addresses(sourcedb.load(root))
    assert [(b.build, m.split(" all ")[0]) for b, m in found] == [("new", "ids 1, 2")]
    assert cli.main(["--db", str(root), "validate"]) == 1
    assert "ids 1, 2 all have 0x3000 here but had different values in old" in capsys.readouterr().err
    old = next(b for b in sourcedb.load(root).builds if b.build == "old")
    assert len(cli._collapsed(sourcedb.load(root), {1: 0x5000, 2: 0x5000, 3: 4, 4: 4}, old)) == 1
    assert cli._collapsed(sourcedb.load(root), {1: 0x5000, 2: 0x6000}, old) == []


def test_bsx_checked_flag_follows_the_build_file(tmp_path):
    db = sourcedb.load(REPO / "db")
    keep = {"1.0.0.3576", "1.0.0.3732"}
    db.builds = [b for b in db.builds if b.build in keep]
    unchecked = next(b for b in db.builds if b.build == "1.0.0.3732")
    assert unchecked.meta.get("bsx_checked")
    unchecked.meta.pop("bsx_checked", None)
    flags = {}
    for path in sourcedb.compile_all(db, tmp_path):
        f = binfmt.read(path.read_bytes())
        flags[f.build] = f.flags
    assert flags["1.0.0.3576"] & binfmt.FLAG_BSX_CHECKED
    assert not flags["1.0.0.3732"] & binfmt.FLAG_BSX_CHECKED
    assert all(flags[b] & binfmt.FLAG_HAS_VALUES for b in keep)


@pytest.mark.parametrize("bad", ["", "   ", 1, True])
def test_validate_refuses_an_unexplained_bsx_checked(bad):
    db = sourcedb.load(REPO / "db")
    b = next(b for b in db.builds if b.build == "1.0.0.3732")
    b.meta["bsx_checked"] = bad
    assert any("bsx_checked" in e for e in sourcedb.validate(db))


def test_205_row_ids_stand_in_for_cached_rows():
    db = sourcedb.load(REPO / "db")
    symbols = db.by_name()
    rows, entries, row, row_nm, entry_nm = (
        symbols[n].id for n in (
            bsx_events.DEFINITION_ROWS, *bsx_events.DEFINITION_ROWS_205,
            bsx_events.DEFINITION_NAME, bsx_events.DEFINITION_NAME_206))
    others = {symbols[n].id for n in bsx_events.required_names()
              if n not in (bsx_events.DEFINITION_ROWS, bsx_events.DEFINITION_NAME)}
    assert bsx_events.missing_required(db, others | {entries, row, entry_nm}) == []
    assert bsx_events.missing_required(db, others | {entries, entry_nm}) == [bsx_events.DEFINITION_ROWS]
    assert bsx_events.missing_required(db, others | {entries, row}) == [bsx_events.DEFINITION_NAME]
    assert bsx_events.missing_required(db, others | {rows, row_nm}) == []


def test_3999_cutscene_and_broadcast_stand_ins():
    db = sourcedb.load(REPO / "db")
    symbols = db.by_name()
    cutscene_id = symbols[bsx_events.CUTSCENE_HANDLE].id
    owner_ids = {n: symbols[n].id for n in bsx_events.CUTSCENE_OWNER_PATH}
    broadcast_id = symbols[bsx_events.AFTER_COMPLETION_BROADCAST].id
    finish_broadcast = symbols[bsx_events.FINISH_AFTER_COMPLETION_BROADCAST].id
    others = {symbols[n].id for n in bsx_events.required_names()
              if n not in (bsx_events.CUTSCENE_HANDLE, bsx_events.AFTER_COMPLETION_BROADCAST)}
    assert bsx_events.missing_required(db, others | set(owner_ids.values()) | {finish_broadcast}) == []
    for drop_name in ("ClientSequencerStageManager::GetCutsceneHandle", "Actor::CallTransformSyncSlot40",
                      "ClientTransformSyncActorComponent::StageRef_Release"):
        partial = others | {sid for name, sid in owner_ids.items() if name != drop_name} | {finish_broadcast}
        assert bsx_events.missing_required(db, partial) == [bsx_events.CUTSCENE_HANDLE]
    assert bsx_events.missing_required(db, others | set(owner_ids.values())) == [
        bsx_events.AFTER_COMPLETION_BROADCAST]
    assert bsx_events.missing_required(db, others | {cutscene_id, broadcast_id}) == []


def _carry_db(tmp_path, before_meta):
    """IDs 1-6 with a signature each, and the build "old" one second before the fixture's exe."""
    root = tmp_path / "db"
    (root / "symbols").mkdir(parents=True)
    (root / "builds").mkdir()
    (root / "symbols/test.json").write_text(json.dumps({"symbols": [
        {"id": i, "name": f"Test::Function{i}", "kind": "function",
         "signatures": [{"pattern": "40 53 48 83 EC 20 8B D9", "ops": []}]} for i in range(1, 7)]}))
    (root / "builds/old.json").write_text(json.dumps({
        "build": "old", "pe_timestamp": hex(fixture.TIMESTAMP - 1), "size_of_image": hex(fixture.SIZE_OF_IMAGE),
        "values": {"1": {"value": "0x1300", "status": "resolved"}}, **before_meta}))
    assert cli.main(["--db", str(root), "lock"]) == 0
    return root


def test_a_new_build_carries_unavailable_ids_forward_and_drops_one_that_resolves(tmp_path):
    root = _carry_db(tmp_path, {
        "unavailable": {"2": "changed-meaning", "3": "removed"},
        "quarantined": {"4": "changed meaning on old: the call now takes a fourth argument",
                        "5": "removed by the game on old: the only caller is gone",
                        "6": "no signature matches on this build"}})
    db = sourcedb.load(root)
    # 3 has a value on the new build: available again. 6 was only under review on old: not carried.
    path = cli._write_build(db, "new", fixture.TIMESTAMP, fixture.SIZE_OF_IMAGE, {1: 0x1300, 3: 0x1300}, {})
    doc = json.loads(path.read_text())
    assert doc["unavailable"] == {"2": "changed-meaning", "4": "changed-meaning", "5": "removed"}
    assert "quarantined" not in doc
    db = sourcedb.load(root)
    assert sourcedb.validate(db) == []
    new = next(b for b in db.builds if b.build == "new")
    assert {2, 4, 5} <= sourcedb.withheld(new) and 3 not in sourcedb.withheld(new)
    assert [sourcedb.missing_reason(new, i) for i in (2, 4, 5, 6)] == ["changed-meaning", "changed-meaning",
                                                                      "removed", "not-found"]
    # A later resolve that finds 2 drops it; the others stay carried.
    path = cli._write_build(db, "new", fixture.TIMESTAMP, fixture.SIZE_OF_IMAGE, {2: 0x1300}, {})
    assert json.loads(path.read_text())["unavailable"] == {"4": "changed-meaning", "5": "removed"}


def test_a_new_build_carries_a_held_quarantine_forward(tmp_path):
    # PF-084: 1.0.0.3840 held six GetByRow IDs for a maintainer's choice of shape; 1.0.0.3850 dropped the hold
    hold = "held: on old the lookup is a by-value worker; a maintainer must pick which shape this ID keeps"
    root = _carry_db(tmp_path, {"quarantined": {"2": hold, "3": hold, "4": "no signature matches on this build"}})
    db = sourcedb.load(root)
    # 3 has a value on the new build: the hold ends. 4 was only under review on old: not carried.
    path = cli._write_build(db, "new", fixture.TIMESTAMP, fixture.SIZE_OF_IMAGE, {1: 0x1300, 3: 0x1300}, {},
                            replace=True, quarantined={5: "no signature matches on this build"})
    doc = json.loads(path.read_text())
    assert doc["quarantined"] == {"2": hold, "5": "no signature matches on this build"}
    db = sourcedb.load(root)
    assert sourcedb.validate(db) == []
    new = next(b for b in db.builds if b.build == "new")
    assert sourcedb.missing_reason(new, 2) == "held" and 2 in sourcedb.withheld(new)


def test_validate_refuses_a_build_that_drops_a_maintainers_decision(tmp_path):
    root = _carry_db(tmp_path, {"unavailable": {"2": "removed"},
                                "quarantined": {"3": "held: a maintainer must pick a shape",
                                                "4": "changed meaning on old: takes a fourth argument",
                                                "5": "no signature matches on this build"}})
    (root / "builds/new.json").write_text(json.dumps({
        "build": "new", "pe_timestamp": hex(fixture.TIMESTAMP), "size_of_image": hex(fixture.SIZE_OF_IMAGE),
        "values": {"1": {"value": "0x1300", "status": "resolved"}}}))
    errors = sourcedb.validate(sourcedb.load(root))
    assert [e.split(":")[1].split()[0] for e in errors] == ["2", "3", "4"]  # 5 was only under review
    assert all(e.startswith("new.json: ") and "PF-084" in e for e in errors)


def test_carried_unavailable_ids_compile_without_signatures(tmp_path):
    root = _carry_db(tmp_path, {"unavailable": {"2": "changed-meaning"},
                                "quarantined": {"3": "removed by the game on old"}})
    cli._write_build(sourcedb.load(root), "new", fixture.TIMESTAMP, fixture.SIZE_OF_IMAGE, {1: 0x1300}, {})
    db = sourcedb.load(root)
    out = tmp_path / "out"
    sourcedb.compile_all(db, out)
    entries = {e.id: e for e in binfmt.read((out / "cdal-new.cdal").read_bytes()).entries}
    # cdal.dll fails closed: no value and no signature to scan with on this exact build
    assert entries[2].sigs == [] and entries[2].status not in ("resolved", "verified")
    assert entries[3].sigs == [] and entries[3].status not in ("resolved", "verified")
    assert entries[4].sigs  # not found, nothing recorded: the runtime may still scan for it
    # the build-independent file keeps every signature
    generic = {e.id: e for e in binfmt.read((out / "cdal-signatures.cdal").read_bytes()).entries}
    assert generic[2].sigs and generic[3].sigs


def test_the_new_builds_own_record_wins_over_a_carried_one(tmp_path):
    root = _carry_db(tmp_path, {"unavailable": {"2": "changed-meaning", "3": "changed-meaning",
                                                "4": "changed-meaning"}})
    (root / "builds/new.json").write_text(json.dumps({
        "build": "new", "pe_timestamp": hex(fixture.TIMESTAMP), "size_of_image": hex(fixture.SIZE_OF_IMAGE),
        "bsx_held": [2], "quarantined": {"3": "no signature matches on this build"}, "unavailable": {"4": "removed"},
        "values": {}}))
    path = cli._write_build(sourcedb.load(root), "new", fixture.TIMESTAMP, fixture.SIZE_OF_IMAGE, {1: 0x1300}, {})
    doc = json.loads(path.read_text())
    assert doc["bsx_held"] == [2] and doc["quarantined"] == {"3": "no signature matches on this build"}
    assert doc["unavailable"] == {"4": "removed"}
    assert sourcedb.validate(sourcedb.load(root)) == []


def test_an_older_build_takes_nothing_from_a_newer_one(tmp_path):
    root = _carry_db(tmp_path, {"unavailable": {"2": "changed-meaning"}})
    # re-resolving a build older than "old" must not inherit what "old" records
    path = cli._write_build(sourcedb.load(root), "older", fixture.TIMESTAMP - 2, fixture.SIZE_OF_IMAGE, {1: 0x1300},
                            {})
    assert "unavailable" not in json.loads(path.read_text())


def test_offline_bsx_checked_requires_clean_comparison_and_blocks_changes():
    db = sourcedb.load(REPO / "db")
    prev = next(b for b in db.builds if b.build == "1.0.0.4014")
    assert prev.meta.get("bsx_checked") and prev.meta.get("checked_ids")
    values = {sid: bv.value for sid, bv in prev.values.items()}
    res = audit.AuditResult(prev.build, True)
    checked = list(prev.meta["checked_ids"])

    # Clean minor patch with all BSX IDs, unchanged offsets/layouts/contracts -> auto-admitted
    reason, blockers = bsx_events.offline_bsx_checked(db, values, prev, res, checked_ids=checked)
    assert reason and reason.startswith(bsx_events.OFFLINE_BSX_CHECKED_PREFIX) and blockers == []

    # Pure vtable slots count delta on RTTI-stripped build does NOT block
    vtable_id = db.by_name()["pa::ItemInfoManager::vftable"].id
    res.findings = [audit.Finding(vtable_id, "pa::ItemInfoManager::vftable", "vtable", 1, 2, ["slots: 0x1E -> 0xF"])]
    reason_vt, blockers_vt = bsx_events.offline_bsx_checked(db, values, prev, res, checked_ids=checked)
    assert reason_vt and blockers_vt == []

    # Non-slots vtable finding DOES block
    res.findings = [audit.Finding(vtable_id, "pa::ItemInfoManager::vftable", "vtable", 1, 2, ["now in an executable section"])]
    reason_bad, blockers_bad = bsx_events.offline_bsx_checked(db, values, prev, res, checked_ids=checked)
    assert reason_bad is None and any("audit finding" in b for b in blockers_bad)
    res.findings = []

    # Any moved BSX offset DOES block
    off_id = db.by_name()["UIGamePlayControl::Phase"].id
    moved = {**values, off_id: values[off_id] + 8}
    reason_off, blockers_off = bsx_events.offline_bsx_checked(db, moved, prev, res, checked_ids=checked)
    assert reason_off is None and any("BSX offset" in b for b in blockers_off)

    # Missing BSX required ID DOES block
    miss_id = db.by_name()["Game::Update"].id
    missing_vals = {k: v for k, v in values.items() if k != miss_id}
    reason_miss, blockers_miss = bsx_events.offline_bsx_checked(db, missing_vals, prev, res, checked_ids=checked)
    assert reason_miss is None and any("missing" in b for b in blockers_miss)

    # Lost checked_id DOES block
    reason_drop, blockers_drop = bsx_events.offline_bsx_checked(db, values, prev, res, checked_ids=checked[1:])
    assert reason_drop is None and any("checked_ids lost" in b for b in blockers_drop)

    # Changed code or layout drift on a BSX ID DOES block
    fn_id = db.by_name()["Game::Update"].id
    res.changed_code = [audit.Finding(fn_id, "Game::Update", "function", 1, 2, ["body changed"])]
    reason_cc, blockers_cc = bsx_events.offline_bsx_checked(db, values, prev, res, checked_ids=checked)
    assert reason_cc is None and any("changed code" in b for b in blockers_cc)
    res.changed_code = []

    res.layout = [layout.Drift(fn_id, "Game::Update", "function", [8], (1, 1), "field moved")]
    reason_lay, blockers_lay = bsx_events.offline_bsx_checked(db, values, prev, res, checked_ids=checked)
    assert reason_lay is None and any("layout drift" in b for b in blockers_lay)
    res.layout = []

    # apply_offline_bsx_checked preserves manual/in-game bsx_checked and clears stale auto offline ones
    manual_doc = {"build": "x", "source": "cdal", "bsx_checked": "in game 2026-12-17", "values": {}}
    assert bsx_events.apply_offline_bsx_checked(manual_doc, None) is False
    assert manual_doc["bsx_checked"] == "in game 2026-12-17"
    auto_doc = {"build": "x", "source": "cdal", "values": {}}
    assert bsx_events.apply_offline_bsx_checked(auto_doc, reason) is True
    assert auto_doc["bsx_checked"] == reason
    assert bsx_events.apply_offline_bsx_checked(auto_doc, None) is False
    assert "bsx_checked" not in auto_doc
