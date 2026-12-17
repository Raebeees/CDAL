import dataclasses
import os
import re
import time
import urllib.parse
import json
import shutil
import struct
from pathlib import Path

import pytest

from cdal_tools import binfmt, cli, fixture, pe, request, rtti, sourcedb
from cdal_tools.pattern import Pattern, PatternError, parse_ops, recipe_text, resolve, resolve_signature, signature_text

REPO = Path(__file__).resolve().parents[2]


@pytest.fixture(scope="module")
def image():
    return pe.map_image(fixture.build_image())


def test_pattern_parse_roundtrip():
    p = Pattern.parse("48 8b 05 ? ?? 00")
    assert str(p) == "48 8B 05 ?? ?? 00"
    with pytest.raises(PatternError):
        Pattern.parse("?? ??")
    with pytest.raises(PatternError):
        Pattern.parse("4")
    with pytest.raises(PatternError):
        Pattern.parse("")


def test_ops_parse():
    assert recipe_text(parse_ops(["add 3", "call"])) == "add 0x3; call"
    assert recipe_text(parse_ops("rip 3 7;read u8 0x2")) == "rip 3 7; read u8 0x2"
    with pytest.raises(PatternError):
        parse_ops(["read u8 1", "add 1"])
    with pytest.raises(PatternError):
        parse_ops(["jump 3"])


def test_image_mapping(image):
    assert image.timestamp == fixture.TIMESTAMP
    assert image.size_of_image == fixture.SIZE_OF_IMAGE
    assert [s.name for s in image.sections] == [".text", ".data"]
    assert image.scan_ranges() == [(0x1000, 0x2000)]


@pytest.mark.parametrize("length", [0x110A, 0x2000, fixture.SIZE_OF_IMAGE - 1])
def test_image_rejects_missing_declared_raw_bytes(length):
    # At 0x110A the old mapper invented the operand of `read u8 10` as zero.
    with pytest.raises(pe.PEError, match="truncated raw data"):
        pe.map_image(fixture.build_image()[:length])


def test_image_keeps_legitimate_virtual_zero_tail():
    raw = bytearray(fixture.build_image())
    sh = 0x80 + 24 + 0xF0
    struct.pack_into("<I", raw, sh + 16, 0x10A)  # .text raw data ends before the operand
    image = pe.map_image(raw)
    result = resolve_signature(image, "48 8B 05 ?? ?? ?? ?? 48 8B 48", parse_ops(["read u8 10"]))
    assert result.ok and result.value == 0 and result.matches == 1
    assert image.data[0x110A:0x2000] == bytes(0xEF6)


def test_image_maps_disk_section_offsets():
    mapped = fixture.build_image()
    raw = bytearray(mapped[:0x200] + mapped[0x1000:])
    sh = 0x80 + 24 + 0xF0
    struct.pack_into("<I", raw, 0x80 + 24 + 60, 0x200)
    for i, offset in enumerate((0x200, 0x1200)):
        struct.pack_into("<I", raw, sh + i * 40 + 20, offset)
    assert pe.map_image(raw).data[0x1000:] == mapped[0x1000:]


@pytest.mark.parametrize("sym", fixture.SYMBOLS, ids=[s[1] for s in fixture.SYMBOLS])
def test_fixture_symbols(image, sym):
    _, _, kind, pat, ops, index, expected = sym
    r = resolve_signature(image, pat, parse_ops(ops), index)
    if expected is None:
        assert not r.ok
    else:
        assert r.ok, r.error
        assert r.value == expected
        assert r.is_value == (kind == "offset")


# Same cases as test_hooked_start in tests/cpp/test_core.cpp.
_BODY = bytes.fromhex("48895C2408 4889742410 57 4883EC30 488BF9 488BF2 33DB 488B0D11223344 4885C9 741E 8B4118 3B4720"
                      " 0F8DA0000000")
_HOOKED_PAT = Pattern.parse("48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 30 48 8B F9 48 8B F2 33 DB 48 8B 0D ?? ?? ?? ?? "
                            "48 85 C9 74 1E 8B 41 18 3B 47 20 0F 8D A0 00 00 00")
_AT = 0x1800
_E9 = bytes([0xE9, 0x10, 0x20, 0x30, 0x40])


def _hooked(image, writes, ops="", index=None, twice=False, pat=_HOOKED_PAT):
    data = bytearray(image.data)
    for base in (_AT, _AT + 0x100)[: 2 if twice else 1]:
        data[base : base + len(_BODY)] = _BODY
        for off, b in writes:
            data[base + off : base + off + len(b)] = b
    return resolve(dataclasses.replace(image, data=bytes(data)), pat, parse_ops(ops), index)


@pytest.mark.parametrize("writes", [
    [(0, _E9)],
    [(0, bytes.fromhex("FF2500000000 0102030405060000")), (14, b"\x90")],
    [(0, bytes.fromhex("48B80102030405060708 FFE0")), (12, b"\xCC" * 3)],
    [(0, bytes.fromhex("FF2510203040")), (6, b"\x90" * 4)],
    [(-5, _E9), (0, b"\xEB\xF9")],
], ids=["jmp-rel32", "jmp-rip0-abs64", "mov-rax-jmp-rax", "jmp-rip-disp32", "hot-patch"])
def test_hooked_start_found(image, writes):
    assert _hooked(image, []).ok and not _hooked(image, []).hooked
    r = _hooked(image, writes)
    assert r.ok, r.error
    assert (r.value, r.hooked, r.matches) == (_AT, True, 1)


def test_hooked_start_limits(image):
    r = _hooked(image, [(0, _E9)], "read u8 34")
    assert r.ok and r.is_value and r.value == 0x1E
    r = _hooked(image, [(0, _E9)], "read u8 3")
    assert not r.ok and r.hooked and "hooked" in r.error
    r = _hooked(image, [(0, _E9)], index=0)
    assert not r.ok and not r.hooked and r.error == "pattern not found"
    r = _hooked(image, [(0, _E9)], twice=True)
    assert not r.ok and r.hooked and r.matches == 2 and r.error == "pattern is not unique"
    assert not _hooked(image, [(0, b"\x50")]).ok
    assert not _hooked(image, [(0, _E9), (7, b"\x00")]).ok
    assert not _hooked(image, [(0, _E9), (38, b"\x3C")]).ok
    short = Pattern.parse("48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 30 48 8B F9 48 8B F2")
    assert not _hooked(image, [(0, _E9)], pat=short).ok


def test_binfmt_roundtrip():
    data = fixture.exact_db()
    f = binfmt.read(data)
    assert f.build == "fixture-1.0"
    assert f.flags & binfmt.FLAG_HAS_VALUES
    assert [e.id for e in f.entries] == [s[0] for s in fixture.SYMBOLS]
    assert binfmt.write(f) == data
    e5 = f.entries[4]
    assert (e5.name, e5.value, e5.sigs[0].index) == ("Test::Second", 0x1410, 1)


def _tmp_db(tmp_path: Path) -> Path:
    root = tmp_path / "db"
    (root / "symbols").mkdir(parents=True)
    (root / "builds").mkdir()
    syms = [{"id": eid, "name": name, "kind": kind,
             "signatures": [{"pattern": pat, "ops": ops, **({"index": idx} if idx is not None else {})}]}
            for eid, name, kind, pat, ops, idx, _ in fixture.SYMBOLS]
    (root / "symbols" / "test.json").write_text(json.dumps({"symbols": syms}))
    return root


def test_source_db_pipeline(tmp_path, fixture_exe):
    root = _tmp_db(tmp_path)
    db = sourcedb.load(root)
    assert any("ids.lock.json" in e for e in sourcedb.validate(db))
    assert cli.main(["--db", str(root), "lock"]) == 0
    assert cli.main(["--db", str(root), "validate"]) == 0
    assert cli.main(["--db", str(root), "next-id"]) == 0

    img = fixture_exe
    assert cli.main(["--db", str(root), "resolve", str(img), "--build", "fixture-1.0", "--strict"]) == 1
    doc = json.loads((root / "builds" / "fixture-1.0.json").read_text())
    expected = {str(s[0]): s[6] for s in fixture.SYMBOLS if s[6] is not None}
    assert {k: int(v["value"], 16) for k, v in doc["values"].items()} == expected

    out = tmp_path / "dist"
    assert cli.main(["--db", str(root), "compile", "-o", str(out)]) == 0
    exact = binfmt.read((out / "cdal-fixture-1.0.cdal").read_bytes())
    assert exact.pe_timestamp == fixture.TIMESTAMP
    assert {e.id: e.value for e in exact.entries if e.status != "missing"} == {int(k): v for k, v in expected.items()}
    sigs = binfmt.read((out / "cdal-signatures.cdal").read_bytes())
    assert sigs.flags == 0 and all(e.status == "missing" for e in sigs.entries)


def test_compile_latest_keeps_the_newest_builds(tmp_path):
    db = sourcedb.load(REPO / "db")
    newest = sourcedb.newest_builds(db, sourcedb.SHIPPED_BUILDS)
    assert len(newest) == min(sourcedb.SHIPPED_BUILDS, len(db.builds))
    assert [b.pe_timestamp for b in newest] == sorted((b.pe_timestamp for b in db.builds), reverse=True)[:len(newest)]
    out = tmp_path / "shipped"
    assert cli.main(["compile", "--shipped", "-o", str(out)]) == 0
    names = sorted(p.name for p in out.glob("cdal-*.cdal"))
    assert names == sorted(["cdal-signatures.cdal"] + [f"cdal-{b.build}.cdal" for b in newest])
    assert cli.main(["compile", "--latest", "0", "-o", str(tmp_path / "none")]) == 2


def test_validate_rejects_bad_input(tmp_path):
    root = _tmp_db(tmp_path)
    cli.main(["--db", str(root), "lock"])
    doc = json.loads((root / "symbols" / "test.json").read_text())
    doc["symbols"][1]["kind"] = "function"          # offset -> function: kind change + read op misuse
    doc["symbols"][2]["name"] = "Test::sGlobal"     # duplicate name
    doc["symbols"].pop(3)                           # removed id
    doc["symbols"].append({"id": 50, "name": "Test", "kind": "data"})  # name clashes with namespace
    (root / "symbols" / "test.json").write_text(json.dumps(doc))
    errors = "\n".join(sourcedb.validate(sourcedb.load(root)))
    assert "kind changed" in errors
    assert "only offset entries may use 'read'" in errors
    assert "duplicate name" in errors
    assert "was removed" in errors
    assert "both a symbol and a namespace" in errors
    assert "not in ids.lock.json" in errors
    lock = (root / "ids.lock.json").read_text()
    assert cli.main(["--db", str(root), "lock"]) == 1  # a changed kind is never written to the lock
    assert (root / "ids.lock.json").read_text() == lock


def test_validate_rejects_numbers_cdal_cannot_take(tmp_path):
    with pytest.raises(PatternError):
        parse_ops(["add 0x10000000000000000"])
    with pytest.raises(PatternError):
        parse_ops(["expect " + " ".join(["90"] * 256)])
    assert len(parse_ops(["expect " + " ".join(["90"] * 255)])[0].tokens) == 255
    root = _tmp_db(tmp_path)
    doc = json.loads((root / "symbols" / "test.json").read_text())
    doc["symbols"][0]["signatures"][0]["index"] = 1 << 31
    # Different names that the headers would spell the same way
    doc["symbols"] += [{"id": 60, "name": "Clash::class", "kind": "data"}, {"id": 61, "name": "Clash::class_", "kind": "data"},
                       {"id": 62, "name": "Clash::A_B", "kind": "data"}, {"id": 63, "name": "Clash_A::B", "kind": "data"}]
    (root / "symbols" / "test.json").write_text(json.dumps(doc))
    cli.main(["--db", str(root), "lock"])
    errors = "\n".join(sourcedb.validate(sourcedb.load(root)))
    assert "index must be an integer from 0 to 2147483647" in errors
    assert "Clash::class_: becomes Clash::class_ in ids.hpp, the same as Clash::class" in errors
    assert "becomes CDAL_ID_Clash_A_B in ids.h" in errors


def test_binfmt_rejects_entries_outside_the_signature_table():
    data = bytearray(fixture.exact_db())
    eoff = binfmt.HEADER.unpack_from(data)[6]
    eid, kind, status, count, name, first, value = binfmt.ENTRY.unpack_from(data, eoff)
    binfmt.ENTRY.pack_into(data, eoff, eid, kind, status, count + 1000, name, first, value)
    with pytest.raises(ValueError, match="outside the table"):
        binfmt.read(bytes(data))


def test_validate_rejects_addresses_outside_the_image(tmp_path, fixture_exe):
    root = _tmp_db(tmp_path)
    cli.main(["--db", str(root), "lock"])
    img = fixture_exe
    cli.main(["--db", str(root), "resolve", str(img), "--build", "fixture-1.0"])
    path = root / "builds" / "fixture-1.0.json"
    doc = json.loads(path.read_text())
    doc["values"]["1"]["value"] = doc["size_of_image"]  # one past the end
    doc["values"]["2"]["value"] = hex(int(doc["size_of_image"], 16) + 5)  # an offset may be any number
    path.write_text(json.dumps(doc))
    errors = sourcedb.validate(sourcedb.load(root))
    assert any("id 1: address" in e and "outside the image" in e for e in errors)
    assert not any("id 2:" in e for e in errors)


def test_import_report(tmp_path):
    root = _tmp_db(tmp_path)
    cli.main(["--db", str(root), "lock"])
    report = {"cdal_report": 1, "library": "0.1.0", "pe_timestamp": "0x11112222", "size_of_image": "0x5000",
              "entries": [{"id": 1, "name": "Test::sGlobal", "kind": "data", "ok": True, "rva": "0x2040"},
                          {"id": 2, "name": "Test::Global_Field", "kind": "offset", "ok": True, "value": "0x30"},
                          {"id": 3, "name": "Test::Direct_ViaCall", "kind": "function", "ok": True, "rva": "0x1300"},
                          {"id": 6, "name": "Test::Missing", "kind": "function", "ok": False, "error": "x"},
                          {"id": 4, "name": "Renamed", "kind": "function", "ok": True, "rva": "0x9"}]}
    rp = tmp_path / "report.json"
    rp.write_text(json.dumps(report))
    assert cli.main(["--db", str(root), "import-report", str(rp), "--build", "9.9.9"]) == 0
    doc = json.loads((root / "builds" / "9.9.9.json").read_text())
    assert doc["values"] == {"1": {"value": "0x2040", "status": "resolved"},
                             "2": {"value": "0x30", "status": "resolved"},
                             "3": {"value": "0x1300", "status": "resolved"}}
    assert cli.main(["--db", str(root), "validate"]) == 0


@pytest.mark.parametrize("sid,name,kind,field", [
    (4, "Test::Direct", "offset", "value"),
    (4, "Test::Direct", "data", "rva"),
    (2, "Test::Global_Field", "function", "rva"),
    (4, "Test::Direct", None, "rva"),
    (4, "Test::Direct", "function", "value"),
    (2, "Test::Global_Field", "offset", "rva"),
])
def test_import_report_refuses_kind_or_value_field_mismatch(tmp_path, capsys, sid, name, kind, field):
    root = _tmp_db(tmp_path)
    report = {"cdal_report": 1, "pe_timestamp": "0x11112222", "size_of_image": "0x5000", "entries": [
        {"id": 1, "name": "Test::sGlobal", "kind": "data", "ok": True, "rva": "0x2040"},
        {"id": sid, "name": name, "kind": kind, "ok": True, field: "0x30"},
    ]}
    rp = tmp_path / "report.json"
    rp.write_text(json.dumps(report))
    assert cli.main(["--db", str(root), "import-report", str(rp), "--build", "9.9.9"]) == 1
    assert "nothing imported" in capsys.readouterr().err
    assert not list((root / "builds").iterdir())


def test_repo_database_is_valid():
    db = sourcedb.load(REPO / "db")
    assert sourcedb.validate(db) == []


def test_catalog_replacement_names_match_their_numbers():
    db = sourcedb.load(REPO / "db")
    by_id = db.by_id()
    # Author-facing "use Class::Member (id)" text also drives automatic mod migration advice.
    for symbol in db.symbols:
        if not symbol.retired:
            for name, number in sourcedb._SUCCESSOR.findall(symbol.description):
                if "::" in name:
                    assert by_id[int(number)].name == name, symbol.name
    old, new = by_id[457], by_id[6137]
    assert sourcedb.replaced_pairs(db)[old.name] == (new.name,)
    for build in db.builds:
        if sourcedb.missing_reason(build, old.id) == "changed-meaning" and new.id in build.values:
            assert sourcedb.replacement(build, old, by_id) is new


def test_misidentified_ids_cannot_resolve_from_compiled_database(tmp_path):
    db = sourcedb.load(REPO / "db")
    # Retirement alone is catalog metadata: stored values and fallback recipes
    # must also be absent from both known-build and signatures-only runtime files.
    withdrawn = (135, 164, 6048, 6049)  # Misidentified objects and misread sites (PF-067).
    for sid in withdrawn:
        assert db.by_id()[sid].retired
    for path in sourcedb.compile_all(db, tmp_path):
        entries = {e.id: e for e in binfmt.read(path.read_bytes()).entries}
        for sid in withdrawn:
            assert entries[sid].value == 0
            assert entries[sid].status == "missing"
            assert entries[sid].sigs == []
        for name in ("Engine::sInstance", "Appearance::ApplyEquipmentBatch"):
            replacement = next(e for e in entries.values() if e.name == name)
            assert replacement.id not in withdrawn
            assert replacement.sigs
            if path.name in {f"cdal-1.0.0.{build}.cdal" for build in (2976, 3392, 3424)}:
                assert replacement.value != 0
                assert replacement.status == "resolved"


def test_rtti_signatures(image):
    assert signature_text("rtti  .?AVFixture@test@@ ") == "rtti .?AVFixture@test@@"
    for bad in ("rtti Fixture", "rtti .?AVFixture@test", "rtti .?AV Fix@@"):
        with pytest.raises(PatternError):
            signature_text(bad)
    r = resolve_signature(image, "rtti .?AVFixture@test@@", [])
    assert r.ok and r.value == 0x2348 and r.matches == 1  # the offset-8 locator's vtable is not the primary one
    assert resolve_signature(image, "rtti .?AVNoClass@test@@", []).error == "RTTI type name not found"
    data = bytearray(image.data)
    data[0x2390:0x2398] = (fixture.IMAGE_BASE + 0x2300).to_bytes(8, "little")
    r = resolve_signature(dataclasses.replace(image, data=bytes(data)), "rtti .?AVFixture@test@@", [])
    assert not r.ok and r.error == "RTTI vtable is not unique" and r.matches == 2
    data[0x2210] = ord("!")
    r = resolve_signature(dataclasses.replace(image, data=bytes(data)), "rtti .?AVFixture@test@@", [])
    assert r.error == "RTTI type name not found"


def test_rtti_signature_rules(tmp_path):
    root = _tmp_db(tmp_path)
    doc = json.loads((root / "symbols" / "test.json").read_text())
    for s in doc["symbols"]:
        if s["id"] == 11:
            s["signatures"][0]["ops"] = ["add 8"]
        if s["id"] == 12:
            s["kind"] = "function"
    (root / "symbols" / "test.json").write_text(json.dumps(doc))
    errors = sourcedb.validate(sourcedb.load(root))
    assert sum("an rtti signature needs kind vtable and no ops, or ops that start with 'ptr'; and no index" in e for e in errors) == 2


def test_release_notes():
    changelog = "# Changelog\n\n## 0.3.0\n\nLater.\n\n## [0.2.1] - 2026-10-27\n\nFirst release.\n\n### Library\n\n- Fix.\n\n## 0.2.0\n\nOld.\n"
    assert cli.release_notes(changelog, "v0.2.1") == "First release.\n\n### Library\n\n- Fix.\n"
    assert cli.release_notes(changelog, "0.3.0") == "Later.\n"
    with pytest.raises(ValueError):
        cli.release_notes(changelog, "v9.9.9")
    linked = "# Changelog\n\n## 0.4.0\n\nSee [guide](docs/A.md#x), [web](https://x.org/a) and [here](#top).\n"
    assert cli.release_notes(linked, "v0.4.0", "https://github.com/o/r/") == (
        "See [guide](https://github.com/o/r/blob/v0.4.0/docs/A.md#x), [web](https://x.org/a) and [here](#top).\n")


def test_repo_release_notes_respect_unreleased_versions(capsys):
    changelog = (REPO / "CHANGELOG.md").read_text(encoding="utf-8")
    has_section = re.search(rf"^## {re.escape(cli.__version__)}\s*$", changelog, re.MULTILINE)
    result = cli.main(["notes", "v" + cli.__version__])
    captured = capsys.readouterr()
    if has_section:
        assert result == 0 and captured.out.strip()
    else:
        unreleased = changelog.split("## Unreleased\n", 1)[1].split("\n## ", 1)[0]
        assert f"Planned release: CDAL {cli.__version__} " in unreleased
        assert result == 1
        assert f"CHANGELOG.md has no section for {cli.__version__}" in captured.err
        assert not captured.out.strip()
    assert cli.main(["notes", "v0.0.1"]) == 1


def test_release_notes_out_file_is_utf8(tmp_path):
    changelog = tmp_path / "CHANGELOG.md"
    changelog.write_text(f"# Changelog\n\n## {cli.__version__}\n\n- Runs: \u2705 \u26a0\ufe0f\n", encoding="utf-8")
    out = tmp_path / "notes.md"
    assert cli.main(["notes", "v" + cli.__version__, "--changelog", str(changelog), "--out", str(out)]) == 0
    assert out.read_text(encoding="utf-8") == "- Runs: \u2705 \u26a0\ufe0f\n"


def test_rtti_dump(image):
    classes = {c.name: c for c in rtti.dump(image)}
    # test::Other has no vtable of its own; a function-local class keeps its decorated name.
    assert sorted(classes) == [".?AVLocal@?1??run@test@@YAXXZ@", "test::Base", "test::Fixture"]
    local = classes[".?AVLocal@?1??run@test@@YAXXZ@"]
    assert [(v.rva, v.slots) for v in local.vtables] == [(0x2668, 1)] and local.bases == []
    fx = classes["test::Fixture"]
    assert fx.type == ".?AVFixture@test@@" and fx.descriptor == 0x2200 and not fx.is_struct
    assert [(v.rva, v.offset, v.slots) for v in fx.vtables] == [(0x2348, 0, 1), (0x2368, 8, 1)]
    assert fx.primary.rva == resolve_signature(image, "rtti .?AVFixture@test@@", []).value
    assert [(b.name, b.offset, b.direct, b.virtual) for b in fx.bases] == [
        ("test::Base", 0, True, False), ("test::Other", 8, True, False)]
    base = classes["test::Base"]
    assert [(v.rva, v.slots) for v in base.vtables] == [(0x2548, 2)] and base.bases == []
    doc = rtti.to_json(image, list(classes.values()))
    assert doc["classes"][2]["bases"][1] == {"name": "test::Other", "type": ".?AUOther@test@@", "offset": 8,
                                             "direct": True, "virtual": False}


def test_rtti_names():
    assert rtti.demangle(".?AVFixture@test@@") == "test::Fixture"
    assert rtti.demangle(".?AUPlain@@") == "Plain"
    assert rtti.demangle('.?AV?$vector@HV?$allocator@H@std@@@std@@') == 'std::vector<int,std::allocator<int>>'
    assert rtti.demangle('.?AV?$VectorReflectPropertyBind@VSceneObject@pa@@PEAVReflectObject@2@$01@pa@@') == 'pa::VectorReflectPropertyBind<pa::SceneObject,pa::ReflectObject*,2>'
    assert rtti.demangle('.?AV?$SimpleReflectPropertyBind@VCustomAttributeColor@pa@@VColor@2@AEBV32@AEBV32@@pa@@') == 'pa::SimpleReflectPropertyBind<pa::CustomAttributeColor,pa::Color,const pa::Color&,const pa::Color&>'
    assert rtti.demangle('.?AV?$Num@$0A@$0?0$0BA@_N_KPEBD@@') == 'Num<0,-1,16,bool,unsigned __int64,const char*>'
    assert rtti.demangle('.?AV?$Pack@$$V@std@@') == 'std::Pack<>'
    assert rtti.demangle('.?AVA@?A0x5b3c@@') == "`anonymous namespace'::A"
    for raw in (".?AVLocal@?1??run@test@@YAXXZ@", ".?AV?$F@P6AXXZ@@", ".?AV?$Bad@H", ".?AVX@9@@", "ns::Foo"):
        assert rtti.demangle(raw) == raw  # function-local, function pointer, truncated, bad back-reference
    assert rtti.decorate("ns::Foo") == [".?AVFoo@ns@@", ".?AUFoo@ns@@"]
    assert rtti.decorate(".?AVFoo@ns@@") == [".?AVFoo@ns@@"]
    assert rtti.decorate("std::vector<int>") == [] and rtti.decorate("a::::b") == []


def test_rtti_command(tmp_path, fixture_exe, capsys):
    root = _tmp_db(tmp_path)
    img = fixture_exe
    assert cli.main(["--db", str(root), "rtti", str(img)]) == 0
    out = capsys.readouterr()
    assert out.out.splitlines() == ["0x00002668    1  .?AVLocal@?1??run@test@@YAXXZ@", "0x00002548    2  test::Base",
                                    "0x00002348    1  test::Fixture : test::Base, test::Other"]
    assert "3 classes, 4 vtables" in out.err
    js = tmp_path / "classes.json"
    assert cli.main(["--db", str(root), "rtti", str(img), "--grep", "BASE", "--json", str(js)]) == 0
    assert [c["name"] for c in json.loads(js.read_text())["classes"]] == ["test::Base"]
    capsys.readouterr()
    assert cli.main(["--db", str(root), "rtti", str(img), "--symbols"]) == 0
    out = capsys.readouterr()
    syms = json.loads(out.out)
    assert [(s["name"], s["signatures"][0]["pattern"]) for s in syms] == [("test::Base::vftable", "rtti .?AVBase@test@@")]
    assert "skipped .?AVFixture@test@@: already in the database" in out.err
    assert "skipped .?AVLocal@?1??run@test@@YAXXZ@: no plain name" in out.err


def test_resolve_report_and_lookup(tmp_path, fixture_exe, capsys):
    root = _tmp_db(tmp_path)
    cli.main(["--db", str(root), "lock"])
    img = fixture_exe
    assert cli.main(["--db", str(root), "lookup", str(img)]) == 3
    # An older build that had a value for the id that fails on the fixture, and a different address for another.
    expected = {s[0]: s[6] for s in fixture.SYMBOLS if s[6] is not None}
    missing = next(s[0] for s in fixture.SYMBOLS if s[6] is None)
    moved = next(iter(expected))
    old = {"build": "0.9", "pe_timestamp": "0x00000001", "size_of_image": "0x3000",
           "values": {str(missing): {"value": "0x1234", "status": "verified"},
                      str(moved): {"value": f"0x{expected[moved] + 0x10:X}", "status": "resolved"}}}
    (root / "builds" / "0.9.json").write_text(json.dumps(old))
    report, summary = tmp_path / "report.md", tmp_path / "summary.json"
    assert cli.main(["--db", str(root), "resolve", str(img), "--build", "1.0", "--steam-build-id", "42",
                     "--report", str(report), "--json-summary", str(summary)]) == 0
    text = report.read_text()
    assert "## Game build 1.0" in text and "Steam build `42`" in text
    assert "**1 ID broke**: it had" in text and "| `0x1234` **verified** |" in text
    assert "1 moved" in text
    assert json.loads(summary.read_text())["lost"] == 1
    capsys.readouterr()
    assert cli.main(["--db", str(root), "lookup", str(img)]) == 0
    assert capsys.readouterr().out.strip() == "1.0"
    # Resolving the build again (to add new IDs) keeps the text that says where its values came from.
    b = root / "builds" / "1.0.json"
    b.write_text(json.dumps({**json.loads(b.read_text()), "source": "dumped in game, checked by hand"}))
    assert cli.main(["--db", str(root), "resolve", str(img), "--build", "1.0"]) == 0
    assert json.loads(b.read_text())["source"] == "dumped in game, checked by hand"


def test_resolve_counts_an_id_without_signatures_as_lost(tmp_path, fixture_exe):
    root = _tmp_db(tmp_path)
    doc = json.loads((root / "symbols" / "test.json").read_text())
    doc["symbols"].append({"id": 70, "name": "Test::NoSignatures", "kind": "function"})
    (root / "symbols" / "test.json").write_text(json.dumps(doc))
    cli.main(["--db", str(root), "lock"])
    old = {"build": "0.9", "pe_timestamp": "0x00000001", "size_of_image": "0x1000",
           "values": {"70": {"value": "0x234", "status": "verified"}}}
    (root / "builds" / "0.9.json").write_text(json.dumps(old))
    img, summary = fixture_exe, tmp_path / "summary.json"
    cli.main(["--db", str(root), "resolve", str(img), "--build", "1.0", "--json-summary", str(summary)])
    s = json.loads(summary.read_text())
    assert s["lost"] == 1, s


def test_request_finds_patterns_in_a_binary():
    blob = (b"\0junk 12 34\0" + b"40 53 48 83 EC 20 8B D9\0" + b"48 8B ? ? ?? 11 22 33\0"
            + "8B 81 A8 01 00 00 48 8B F1".encode("utf-16-le") + b"\0\0" + b"?? ?? ?? ?? ?? 90\0")
    assert request.find_patterns(blob) == ["40 53 48 83 EC 20 8B D9", "48 8B ?? ?? ?? 11 22 33",
                                           "8B 81 A8 01 00 00 48 8B F1"]


def test_request_function_table(image):
    funcs = request.Functions(image)
    assert len(funcs) == 5
    assert funcs.containing(0x1105) == 0x1100
    assert funcs.containing(0x1604) == 0x1300  # a fragment chained to its function
    assert funcs.containing(0x1706) == 0x1300  # a fragment chained to that fragment
    assert funcs.containing(0x1720) is None


def test_request_signature(image):
    pytest.importorskip("capstone")
    md = request._disassembler()
    sig = request.make_signature(md, image, 0x1300, request.Functions(image))
    assert sig.ops == []
    assert resolve_signature(image, sig.pattern, []).value == 0x1300
    # The call's rel32 is wildcarded, so the signature survives the callee moving.
    sig = request.make_signature(md, image, 0x1200, request.Functions(image))
    assert "E8 ?? ?? ?? ??" in sig.pattern
    assert resolve_signature(image, sig.pattern, []).value == 0x1200


def test_request_skips_the_protector_rewriting_itself():
    # Names are scrambled per build: the protector's section is found by being writable code, and its
    # changes by lying in no function. A mod's patch to a game function in that section is still kept.
    img = pe.Image(data=bytes(0x4000), timestamp=0, size_of_image=0x4000, sections=[
        pe.Section(".tls$", 0x1000, 0x1000, 0x60000020), pe.Section(".debug", 0x2000, 0x1000, 0xE0000020)])

    class Funcs:
        def containing(self, rva):
            return 0x2800 if 0x2800 <= rva < 0x2900 else None

    test = request.protector_code(img, Funcs())
    assert test(0x2100) and not test(0x2810) and not test(0x1100)
    sites, skipped = request.collect_sites([
        {"rva": "0x2100", "section": ".debug", "owner": None},
        {"rva": "0x2200", "jump_at": "0x2200", "section": ".debug", "owner": None, "jump": "jmp rel32"},
        {"rva": "0x2810", "section": ".debug", "owner": None},
        {"rva": "0x1100", "section": ".tls$", "owner": None},
    ], ["MyMod.asi"], False, test)
    assert [hex(s.rva) for s in sites] == ["0x2810", "0x1100"]
    assert skipped["protector"] == 2


def test_request_end_to_end(tmp_path, fixture_exe, capsys):
    root = _tmp_db(tmp_path)
    cli.main(["--db", str(root), "lock"])
    img = fixture_exe
    cli.main(["--db", str(root), "resolve", str(img), "--build", "fixture-1.0"])
    mod = tmp_path / "MyMod.asi"
    mod.write_bytes(b"MZ\0\0" + b"40 53 48 83 EC 20 8B D9\0" + b"8B 81 A8 01 00 00 48 8B F1\0" + b"DE AD BE EF 11 22\0")
    collect = {"cdal_collect": 1, "pe_timestamp": f"0x{fixture.TIMESTAMP:08X}",
               "size_of_image": f"0x{fixture.SIZE_OF_IMAGE:X}", "seconds": 60, "modules": [],
               "sites": [
                   {"rva": "0x1200", "jump_at": "0x1200", "section": ".text", "jump": "jmp rel32",
                    "owner": "MyMod.asi", "owner_offset": "0x1234"},
                   {"rva": "0x1100", "section": ".text", "jump": "jmp rel32", "owner": "Other.asi"},
                   {"rva": "0x1500", "section": ".text", "owner": None, "early": True},
                   {"rva": "0x1400", "section": ".xtls", "owner": None},
                   {"rva": "0x1410", "section": ".text", "owner": None, "clean": "DE AD"},
               ]}
    cj = tmp_path / "hooks-1.json"
    cj.write_text(json.dumps(collect))
    out = tmp_path / "req"
    assert cli.main(["--db", str(root), "request", "--image", str(img), "--mod", str(mod), "--collect", str(cj),
                     "--name", "My Mod", "-o", str(out)]) == 0
    req = json.loads((out / "request.json").read_text())
    by = {s["rva"]: s for s in req["sites"]}
    assert set(by) == {"0x1200", "0x1300", "0x1410", "0x1600"}
    assert by["0x1300"]["covered"][0]["id"] == 3 and by["0x1300"]["proposal"] is None
    assert by["0x1200"]["proposal"]["kind"] == "function" and "MyMod.asi+0x1234" in by["0x1200"]["detail"]
    assert by["0x1600"]["proposal"]["kind"] == "code" and by["0x1600"]["inside"]["id"] in (3, 4)
    assert by["0x1410"]["how"] == "patch" and by["0x1410"]["covered"][0]["id"] == 5
    assert req["collector"]["skipped"] == {"other_mods": 1, "protector": 1, "early": 1}
    assert [u["result"] for u in req["unmatched_patterns"]] == ["pattern is not unique"]
    md = (out / "request.md").read_text()
    assert "**2 new** IDs needed" in md and "Test::Direct" in md
    assert json.loads((out / "issue-fields.json").read_text())["mod"] == "My Mod"

    (tmp_path / "inc").mkdir()
    # A request made on another exe is never filed under this build's name.
    other = tmp_path / "other.json"
    other.write_text(json.dumps({**req, "pe_timestamp": "0x00000001"}))
    capsys.readouterr()
    assert cli.main(["--db", str(root), "request-import", str(other), "--include", str(tmp_path / "inc")]) == 1
    assert "is not that build's" in capsys.readouterr().err
    assert not any(s.file == "requests.json" for s in sourcedb.load(root).symbols)
    assert cli.main(["--db", str(root), "request-import", str(out / "request.json"),
                     "--name", "0x1200=Test::Caller", "--include", str(tmp_path / "inc")]) == 0
    db = sourcedb.load(root)
    assert sourcedb.validate(db) == []
    added = {s.name: s for s in db.symbols if s.file == "requests.json"}
    assert "Test::Caller" in added and len(added) == 2
    build = next(b for b in db.builds if b.build == "fixture-1.0")
    assert build.values[added["Test::Caller"].id].value == 0x1200


def test_request_accepts_utf8_bom_json(tmp_path, fixture_exe):
    root = _tmp_db(tmp_path)
    cli.main(["--db", str(root), "lock"])
    img = fixture_exe
    cli.main(["--db", str(root), "resolve", str(img), "--build", "fixture-1.0"])
    mod = tmp_path / "MyMod.asi"
    mod.write_bytes(b"MZ\0\0")
    collect = {"cdal_collect": 1, "pe_timestamp": f"0x{fixture.TIMESTAMP:08X}",
               "size_of_image": f"0x{fixture.SIZE_OF_IMAGE:X}", "seconds": 60, "modules": [],
               "sites": [{"rva": "0x1200", "jump_at": "0x1200", "section": ".text", "jump": "jmp rel32",
                          "owner": "MyMod.asi", "owner_offset": "0x1234"}]}
    cj = tmp_path / "hooks-1.json"
    cj.write_text(json.dumps(collect), encoding="utf-8-sig")
    out = tmp_path / "req"
    assert cli.main(["--db", str(root), "request", "--image", str(img), "--mod", str(mod), "--collect", str(cj),
                     "--name", "My Mod", "-o", str(out)]) == 0

    bom_req = tmp_path / "bom-request.json"
    bom_req.write_text((out / "request.json").read_text(encoding="utf-8"), encoding="utf-8-sig")
    desc = tmp_path / "descriptions.json"
    desc.write_text(json.dumps({"0x1200": {"name": "Test::Caller", "description": "applies fall damage"}}),
                    encoding="utf-8-sig")
    assert cli.main(["--db", str(root), "request", "--render", str(bom_req), "--describe", str(desc),
                     "-o", str(out)]) == 0
    updated = json.loads((out / "request.json").read_text(encoding="utf-8"))
    site = next(s for s in updated["sites"] if s["rva"] == "0x1200")
    assert site["proposal"]["name"] == "Test::Caller"
    assert site["proposal"]["description"] == "applies fall damage"
    assert "applies fall damage" in (out / "request.md").read_text(encoding="utf-8")

    (tmp_path / "inc").mkdir()
    bom_import = tmp_path / "bom-import.json"
    bom_import.write_text((out / "request.json").read_text(encoding="utf-8"), encoding="utf-8-sig")
    assert cli.main(["--db", str(root), "request-import", str(bom_import), "--include", str(tmp_path / "inc")]) == 0


def test_request_ids_ps1_writes_descriptions_without_bom():
    ps = (REPO / "tools" / "request-ids.ps1").read_text(encoding="utf-8")
    assert "Set-Content $describe -Encoding UTF8" not in ps
    assert "[IO.File]::WriteAllText($describe," in ps
    assert "New-Object Text.UTF8Encoding $false" in ps


def test_request_vtable_slot_hooks(tmp_path, pack_images):
    """A mod that hooks by swapping a vtable slot: the collector records the slot and the function it held."""
    pytest.importorskip("capstone")
    from cdal_tools import request
    root = _tmp_db(tmp_path)
    img = pack_images[0]
    f = {k: v[0] for k, v in fixture.PACK_FUNCTIONS.items()}
    mod = tmp_path / "Loadouts.asi"
    mod.write_bytes(b"MZ\0\0")
    collect = {"cdal_collect": 1, "pe_timestamp": f"0x{fixture.TIMESTAMP:08X}",
               "size_of_image": f"0x{fixture.SIZE_OF_IMAGE:X}", "seconds": 60, "modules": [],
               "sites": [
                   {"rva": hex(fixture.PACK_VTABLE[0] + 8), "jump_at": hex(fixture.PACK_VTABLE[0] + 8),
                    "section": ".data", "jump": "vtable slot", "slot": True, "target": hex(f["Virt2"]),
                    "owner": "Loadouts.asi", "owner_offset": "0x2000"},
                   {"rva": hex(fixture.PACK_TABLE[0] + 8), "jump_at": hex(fixture.PACK_TABLE[0] + 8),
                    "section": ".data", "jump": "vtable slot", "slot": True, "target": hex(f["Cb2"]),
                    "owner": "Loadouts.asi"},
                   {"rva": hex(fixture.PACK_TABLE[0]), "jump_at": hex(fixture.PACK_TABLE[0]), "section": ".data",
                    "jump": "vtable slot", "slot": True, "target": hex(f["Cb1"]), "owner": "Other.asi"},
               ]}
    cj = tmp_path / "hooks-1.json"
    cj.write_text(json.dumps(collect))
    req = request.build_request(sourcedb.load(root), img, [mod], [cj], "Loadouts")
    by = {int(s["rva"], 16): s for s in req["sites"]}
    assert set(by) == {f["Virt2"], f["Cb2"]} and req["collector"]["skipped"]["other_mods"] == 1
    v = by[f["Virt2"]]
    assert v["how"] == "slot" and v["slot"] == f"0x{fixture.PACK_VTABLE[0] + 8:X}"
    assert "slot 1 of the vtable of .?AVVirt@test@@" in v["detail"] and "Loadouts.asi+0x2000" in v["detail"]
    p = v["proposal"]
    assert (p["name"], p["kind"]) == ("Unnamed::Virt_Slot1", "function")
    assert (p["signatures"][0]["pattern"], p["signatures"][0]["ops"]) == ("rtti .?AVVirt@test@@", ["ptr 0x8"])
    c = by[f["Cb2"]]
    assert f"slot 1 of the table at 0x{fixture.PACK_TABLE[0]:X}" in c["detail"]
    assert c["proposal"]["name"] == f"Unnamed::Sub_{f['Cb2']:X}" and c["proposal"]["kind"] == "function"
    # Matched again against the database without the collector file, the slot is kept.
    again = request.recover(sourcedb.load(root), pe.load_image(img), json.loads(json.dumps(req)))
    assert again["sites"] == req["sites"]


# --- Site packs ---------------------------------------------------------------------------------------

def _pack(tmp_path, spec=None, images=None):
    root = tmp_path / "test-pack"
    root.mkdir(exist_ok=True)
    (root / "pack.json").write_text(json.dumps(spec or fixture.pack_spec()))
    if images is not None:
        return root, images[0], images[1]
    ref, new = tmp_path / "ref.exe", tmp_path / "new.exe"
    ref.write_bytes(fixture.build_pack_image(False))
    new.write_bytes(fixture.build_pack_image(True))
    return root, ref, new


def test_pack_sign_resolve_compile(tmp_path, pack_images, capsys):
    pytest.importorskip("capstone")
    root, ref, new = _pack(tmp_path, images=pack_images)
    assert cli.main(["pack", "sign", str(root / "pack.json"), "--image", str(ref)]) == 0
    db = sourcedb.load(root / "db")
    assert sourcedb.validate(db) == []
    sym = db.by_name()
    # A site inside a function that must match is its function's signature plus the offset.
    assert sym["Pack::CallsDirect_call"].signatures[0].ops == ["add 0x7"]
    assert sym["Pack::sGlobal"].signatures[0].ops[-1] == "rip 3 7"

    assert cli.main(["pack", "resolve", str(root), "--image", str(new), "--build", "fixture-2.0",
                     "--report", str(tmp_path / "report.md")]) == 0
    db = sourcedb.load(root / "db")
    got = {db.by_id()[k].name: (v.value, v.status) for k, v in
           next(b for b in db.builds if b.build == "fixture-2.0").values.items()}
    moved = {k: v[1] for k, v in fixture.PACK_FUNCTIONS.items()}
    assert got == {
        "Pack::LoadGlobal": (moved["LoadGlobal"], "verified"),
        "Pack::Direct": (moved["Direct"], "resolved"),
        "Pack::CallsDirect_call": (moved["CallsDirect"] + 7, "verified"),
        "Pack::sGlobal": (fixture.PACK_GLOBAL[1], "resolved"),
        "Pack::Dup1": (moved["Dup1"], "resolved"),
        "Pack::Dup2": (moved["Dup2"], "verified"),
        "Pack::Dup1_add": (moved["Dup1"] + 2, "resolved"),
        "Pack::sCounter": (fixture.PACK_COUNTER[1], "resolved"),
        # Read from a vtable and a table of callbacks: the slot still holds the same function.
        "Pack::Virt2": (moved["Virt2"], "verified"),
        "Pack::Cb2": (moved["Cb2"], "verified"),
    }  # Changed_call was found but its function changed, and Gone was removed: neither gets a value.
    report = (tmp_path / "report.md").read_text()
    assert "`Pack::Changed_call` at `0x148C`" in report and "`Pack::Gone`: pattern not found" in report
    assert cli.main(["pack", "resolve", str(root), "--image", str(new), "--strict"]) == 1  # keeps its name
    assert sorted(b.build for b in sourcedb.load(root / "db").builds) == ["fixture-1.0", "fixture-2.0"]
    assert cli.main(["pack", "resolve", str(root), "--image", str(ref)]) == 1  # the reference stays the author's

    out = tmp_path / "dist"
    assert cli.main(["pack", "compile", str(root), "-o", str(out)]) == 0
    assert sorted(p.name for p in out.iterdir()) == ["test-pack-fixture-1.0.cdal", "test-pack-fixture-2.0.cdal",
                                                    "test-pack-signatures.cdal"]
    f = binfmt.read((out / "test-pack-fixture-2.0.cdal").read_bytes())
    assert (f.pe_timestamp, f.flags) == (fixture.PACK_NEW_TIMESTAMP, binfmt.FLAG_HAS_VALUES)
    by = {e.name: e for e in f.entries}
    assert by["Pack::CallsDirect_call"].status == "verified" and by["Pack::Changed_call"].status == "missing"
    # The signatures file finds the sites again on a build nobody resolved yet.
    img = pe.map_image(fixture.build_pack_image(True))
    for e in binfmt.read((out / "test-pack-signatures.cdal").read_bytes()).entries:
        r = resolve_signature(img, e.sigs[0].pattern, parse_ops(e.sigs[0].recipe))
        assert r.ok == (e.name != "Pack::Gone")


def test_pack_ids_are_stable(tmp_path, pack_images):
    pytest.importorskip("capstone")
    spec = fixture.pack_spec()
    root, ref, _ = _pack(tmp_path, spec, images=pack_images)
    assert cli.main(["pack", "sign", str(root / "pack.json"), "--image", str(ref)]) == 0
    first = {s.name: s.id for s in sourcedb.load(root / "db").symbols}
    # Drop a site and add one: the others keep their ids, the dropped one is retired, the new one is next.
    spec["sites"] = [s for s in spec["sites"] if s["name"] != "Pack::Direct"]
    spec["sites"].insert(0, {"name": "Pack::Extra", "rva": "0x1300", "kind": "function"})
    (root / "pack.json").write_text(json.dumps(spec))
    assert cli.main(["pack", "sign", str(root / "pack.json"), "--image", str(ref)]) == 0
    db = sourcedb.load(root / "db")
    assert sourcedb.validate(db) == []
    now = {s.name: s for s in db.symbols}
    assert {n: s.id for n, s in now.items()} == {**first, "Pack::Extra": max(first.values()) + 1}
    assert now["Pack::Direct"].retired and not now["Pack::Extra"].retired
    spec["sites"][0]["kind"] = "code"
    (root / "pack.json").write_text(json.dumps(spec))
    assert cli.main(["pack", "sign", str(root / "pack.json"), "--image", str(ref)]) == 1


def test_pack_sign_refuses_bad_sites(tmp_path, pack_images, capsys):
    pytest.importorskip("capstone")
    spec = fixture.pack_spec()
    spec["sites"] += [
        {"name": "Bad::NotAFunction", "rva": "0x1050", "kind": "code", "verify": "body"},
        {"name": "Bad::WrongRef", "rva": "0x2040", "kind": "data", "ref": "0x1200"},
        {"name": "Bad::NoRtti", "rva": "0x2100", "kind": "vtable"},
    ]
    root, ref, new = _pack(tmp_path, spec, images=pack_images)
    assert cli.main(["pack", "sign", str(root / "pack.json"), "--image", str(ref)]) == 1
    out = capsys.readouterr().out
    assert "FAIL  Bad::NotAFunction: \"verify\": \"body\" needs" in out
    assert "WrongRef" not in out  # a ref that doesn't lead to the global: found through its other uses
    assert "FAIL  Bad::NoRtti: a vtable site needs \"rtti\"" in out
    assert "13/15 signed, 2 failed" in out
    # The good sites are still written, and the wrong image is refused.
    assert len([s for s in sourcedb.load(root / "db").symbols if s.signatures]) == 13
    assert cli.main(["pack", "sign", str(root / "pack.json"), "--image", str(new)]) == 1
    assert "is not the pack's reference build" in capsys.readouterr().err
    for bad in ({"name": "Bad Name"}, {"pack": 2}, {"sites": []}):
        (root / "pack.json").write_text(json.dumps({**fixture.pack_spec(), **bad}))
        assert cli.main(["pack", "sign", str(root / "pack.json"), "--image", str(ref)]) == 1


def test_pack_sign_refuses_constants(tmp_path, pack_images, capsys):
    """Numbers from a mod's headers (keys, flags) that a pack extractor took for addresses."""
    pytest.importorskip("capstone")
    d = fixture.PACK_FUNCTIONS["Direct"][0]
    spec = fixture.pack_spec()
    spec["sites"] += [
        {"name": "Const::Flags", "rva": "0x7F0", "kind": "data"},          # in the headers
        {"name": "Const::Key", "rva": "0x2010", "kind": "code"},           # in .data, no code there
        {"name": "Const::Mid", "rva": hex(d + 4), "kind": "code"},         # inside sub rsp, 20h of Direct
        {"name": "Const::Kept", "rva": "0x007FFF00", "kind": "code", "literal": True},
    ]
    root, ref, new = _pack(tmp_path, spec, images=pack_images)
    assert cli.main(["pack", "sign", str(root / "pack.json"), "--image", str(ref)]) == 1
    out = capsys.readouterr().out
    assert "(1 literals left out)" in out and "Kept" not in out.replace("literals left out", "")
    assert "FAIL  Const::Flags: 0x7F0 is in no section of the exe" in out
    assert "FAIL  Const::Key: 0x2010 is in .data, which holds no code" in out
    assert f"FAIL  Const::Mid: 0x{d + 4:X} is not the start of an instruction" in out
    assert out.count('mark it "literal": true') == 3 and "12/15 signed, 3 failed" in out
    assert "Const::Kept" not in {s.name for s in sourcedb.load(root / "db").symbols}  # no id either
    for bad in ("yes", False):
        spec["sites"][-1]["literal"] = bad
        (root / "pack.json").write_text(json.dumps(spec))
        assert cli.main(["pack", "sign", str(root / "pack.json"), "--image", str(ref)]) == 1
        assert '"literal" is true or left out' in capsys.readouterr().err


def test_pack_sign_leaf_functions_and_hints(tmp_path, pack_images, capsys):
    pytest.importorskip("capstone")
    pytest.importorskip("numpy")
    f = {k: v[0] for k, v in fixture.PACK_FUNCTIONS.items()}
    spec = fixture.pack_spec()
    spec["sites"] += [
        # Identical leaf functions with no .pdata entry: found through their caller.
        {"name": "Leaf::Leaf2", "rva": hex(f["Leaf2"]), "kind": "function"},
        {"name": "Leaf::Leaf1_shl", "rva": hex(f["Leaf1"] + 3), "kind": "code"},
        # A field of sGlobal that no instruction uses directly, and code in no function at all.
        {"name": "Hint::sGlobal_field", "rva": hex(fixture.PACK_GLOBAL[0] + 8), "kind": "data"},
        {"name": "Hint::Padding", "rva": "0x1E00", "kind": "code"},
        # A field that only bytes inside another instruction (Decoy's immediate) seem to read: no signature.
        {"name": "Hint::sGlobal_decoy", "rva": hex(fixture.PACK_GLOBAL[0] + 5), "kind": "data"},
    ]
    root, ref, new = _pack(tmp_path, spec, images=pack_images)
    assert cli.main(["pack", "sign", str(root / "pack.json"), "--image", str(ref)]) == 1
    out = capsys.readouterr().out
    assert "Looked for the code that uses" in out
    assert ("FAIL  Hint::sGlobal_field: no instruction reads or writes it directly. Code uses 0x2040, 0x8 bytes "
            "before it: if it's a field of that global or vtable, add \"base\": \"0x2040\" to the site") in out
    assert "FAIL  Hint::Padding: no unique pattern within 64 bytes, and it is in no function the tool can find" in out
    assert ("FAIL  Hint::sGlobal_decoy: no instruction reads or writes it directly. Code uses 0x2040, 0x5 bytes "
            "before it") in out
    assert "14/17 signed, 3 failed" in out
    sym = sourcedb.load(root / "db").by_name()
    assert sym["Leaf::Leaf2"].signatures[0].ops[-1] == "rip 1 5"
    assert sym["Leaf::Leaf1_shl"].signatures[0].ops[-2:] == ["rip 1 5", "add 0x3"]
    assert cli.main(["pack", "resolve", str(root), "--image", str(new), "--build", "fixture-2.0"]) == 0
    db = sourcedb.load(root / "db")
    values = next(b for b in db.builds if b.build == "fixture-2.0").values
    moved = {k: v[1] for k, v in fixture.PACK_FUNCTIONS.items()}
    assert values[sym["Leaf::Leaf2"].id].value == moved["Leaf2"]
    assert values[sym["Leaf::Leaf1_shl"].id].value == moved["Leaf1"] + 3


def test_pack_base_field(tmp_path, pack_images, capsys):
    pytest.importorskip("capstone")
    pytest.importorskip("numpy")
    g = fixture.PACK_GLOBAL
    spec = fixture.pack_spec()
    spec["sites"].append({"name": "Pack::sGlobal_field", "rva": hex(g[0] + 8), "kind": "data", "base": hex(g[0])})
    root, ref, new = _pack(tmp_path, spec, images=pack_images)
    assert cli.main(["pack", "sign", str(root / "pack.json"), "--image", str(ref)]) == 0
    sym = sourcedb.load(root / "db").by_name()["Pack::sGlobal_field"]
    assert sym.signatures[0].ops[-1] == "add 0x8"
    assert cli.main(["pack", "update", str(root), "--image", str(new), "--build", "fixture-2.0", "--rebase"]) == 1
    db = sourcedb.load(root / "db")
    assert next(b for b in db.builds if b.build == "fixture-2.0").values[sym.id].value == g[1] + 8
    site = next(s for s in json.loads((root / "pack.json").read_text())["sites"] if s["name"] == "Pack::sGlobal_field")
    assert (site["rva"], site["base"], "ref" in site) == (f"0x{g[1] + 8:X}", f"0x{g[1]:X}", False)
    capsys.readouterr()
    for bad in ({"base": hex(g[0] + 16)}, {"base": hex(g[0]), "ref": "0x1100"}, {"base": "0x1100", "kind": "code"}):
        spec["sites"][-1] = {"name": "Pack::sGlobal_field", "rva": hex(g[0] + 8), "kind": "data", **bad}
        (root / "pack.json").write_text(json.dumps(spec))
        assert cli.main(["pack", "sign", str(root / "pack.json"), "--image", str(ref)]) == 1
        assert '"base" is for a data site without "ref"' in capsys.readouterr().err


def test_pack_vtable_slot(tmp_path, pack_images, capsys):
    pytest.importorskip("capstone")
    pytest.importorskip("numpy")
    f = {k: v for k, v in fixture.PACK_FUNCTIONS.items()}
    spec = fixture.pack_spec()
    spec["sites"] += [
        {"name": "Virt::vftable", "rva": hex(fixture.PACK_VTABLE[0]), "kind": "vtable", "rtti": ".?AVVirt@test@@"},
        # Identical to Virt1 and called by nothing: only the vtable tells it apart.
        {"name": "Virt::Virt2", "rva": hex(f["Virt2"][0]), "kind": "function", "verify": "body",
         "vtable": "Virt::vftable", "slot": 1},
        {"name": "Virt::Virt2_ret", "rva": hex(f["Virt2"][0] + 3), "kind": "code", "verify": "body",
         "vtable": "Virt::vftable", "slot": 1, "offset": 3},
        # A vtable without RTTI, found as a global through the code that uses it.
        {"name": "Virt::vftable_data", "rva": hex(fixture.PACK_VTABLE[0]), "kind": "data"},
        {"name": "Virt::Virt1", "rva": hex(f["Virt1"][0]), "kind": "function", "verify": "body",
         "vtable": "Virt::vftable_data", "slot": 0},
        # A leaf function without .pdata: its body runs to the padding after it.
        {"name": "Virt::Leaf2", "rva": hex(f["Leaf2"][0]), "kind": "function", "verify": "body",
         "vtable": "Virt::vftable", "slot": 2},
    ]
    root, ref, new = _pack(tmp_path, spec, images=pack_images)
    assert cli.main(["pack", "sign", str(root / "pack.json"), "--image", str(ref)]) == 0
    by = sourcedb.load(root / "db").by_name()
    sym = by["Virt::Virt2"]
    assert (sym.signatures[0].pattern, sym.signatures[0].ops) == ("rtti .?AVVirt@test@@", ["ptr 0x8"])
    assert by["Virt::Virt2_ret"].signatures[0].ops == ["ptr 0x8", "add 0x3"]
    assert by["Virt::Virt1"].signatures[0].ops[-2].startswith("rip ") and by["Virt::Virt1"].signatures[0].ops[-1] == "ptr 0x0"
    assert str(sym.id) in json.loads((root / "db" / "fingerprints.json").read_text())["sites"]
    assert cli.main(["pack", "resolve", str(root), "--image", str(new), "--build", "fixture-2.0"]) == 0
    db = sourcedb.load(root / "db")
    v = next(b for b in db.builds if b.build == "fixture-2.0").values[sym.id]
    assert (v.value, v.status) == (f["Virt2"][1], "verified")
    v = next(b for b in db.builds if b.build == "fixture-2.0").values[db.by_name()["Virt::Virt2_ret"].id]
    assert (v.value, v.status) == (f["Virt2"][1] + 3, "verified")
    v = next(b for b in db.builds if b.build == "fixture-2.0").values[db.by_name()["Virt::Virt1"].id]
    assert (v.value, v.status) == (f["Virt1"][1], "verified")
    v = next(b for b in db.builds if b.build == "fixture-2.0").values[db.by_name()["Virt::Leaf2"].id]
    assert (v.value, v.status) == (f["Leaf2"][1], "verified")
    out = tmp_path / "dist"
    assert cli.main(["pack", "compile", str(root), "-o", str(out)]) == 0
    by = {e.name: e for e in binfmt.read((out / "test-pack-fixture-2.0.cdal").read_bytes()).entries}
    assert by["Virt::Virt2"].status == "verified"
    capsys.readouterr()
    # The wrong slot, and a vtable that isn't a vtable site, are refused.
    spec["sites"] = spec["sites"][:-3]
    spec["sites"][-2]["slot"] = 0
    spec["sites"][-1]["slot"] = 0
    (root / "pack.json").write_text(json.dumps(spec))
    assert cli.main(["pack", "sign", str(root / "pack.json"), "--image", str(ref)]) == 1
    printed = capsys.readouterr().out
    assert f"FAIL  Virt::Virt2: slot 0 of Virt::vftable holds 0x{f['Virt1'][0]:X}, not the site" in printed
    assert (f"FAIL  Virt::Virt2_ret: slot 0 of Virt::vftable holds 0x{f['Virt1'][0]:X}, not "
            f"0x{f['Virt2'][0]:X}, the site minus its offset") in printed
    for bad in ({"vtable": "Pack::Direct"}, {"offset": 3}):
        spec["sites"][-2] = {"name": "Virt::Virt2", "rva": hex(f["Virt2"][0]), "kind": "function",
                             "vtable": "Virt::vftable", "slot": 1, **bad}
        (root / "pack.json").write_text(json.dumps(spec))
        assert cli.main(["pack", "sign", str(root / "pack.json"), "--image", str(ref)]) == 1
        assert '"vtable"' in capsys.readouterr().err


def test_pack_pointer_tables(tmp_path, pack_images, capsys):
    """Code that only a vtable or a table of callbacks leads to signs without any extra fields."""
    pytest.importorskip("capstone")
    pytest.importorskip("numpy")
    f = {k: v for k, v in fixture.PACK_FUNCTIONS.items()}
    spec = fixture.pack_spec()
    spec["sites"] += [
        {"name": "Auto::Virt2", "rva": hex(f["Virt2"][0]), "kind": "function", "verify": "body"},
        {"name": "Auto::Virt1_ret", "rva": hex(f["Virt1"][0] + 3), "kind": "code"},
        {"name": "Auto::Cb2", "rva": hex(f["Cb2"][0]), "kind": "function", "verify": "body"},
        {"name": "Auto::Cb1_ret", "rva": hex(f["Cb1"][0] + 4), "kind": "code"},
    ]
    root, ref, new = _pack(tmp_path, spec, images=pack_images)
    assert cli.main(["pack", "sign", str(root / "pack.json"), "--image", str(ref)]) == 0
    assert "tables of pointers" in capsys.readouterr().out
    by = sourcedb.load(root / "db").by_name()
    assert (by["Auto::Virt2"].signatures[0].pattern, by["Auto::Virt2"].signatures[0].ops) == \
        ("rtti .?AVVirt@test@@", ["ptr 0x8"])
    assert by["Auto::Virt1_ret"].signatures[0].ops == ["ptr 0x0", "add 0x3"]
    assert by["Auto::Cb2"].signatures[0].ops[-2].startswith("rip ") and by["Auto::Cb2"].signatures[0].ops[-1] == "ptr 0x8"
    assert by["Auto::Cb1_ret"].signatures[0].ops[-2:] == ["ptr 0x0", "add 0x4"]
    assert cli.main(["pack", "resolve", str(root), "--image", str(new), "--build", "fixture-2.0"]) == 0
    db = sourcedb.load(root / "db")
    values = next(b for b in db.builds if b.build == "fixture-2.0").values
    assert (values[by["Auto::Virt2"].id].value, values[by["Auto::Virt2"].id].status) == (f["Virt2"][1], "verified")
    assert (values[by["Auto::Cb2"].id].value, values[by["Auto::Cb2"].id].status) == (f["Cb2"][1], "verified")
    assert values[by["Auto::Virt1_ret"].id].value == f["Virt1"][1] + 3
    assert values[by["Auto::Cb1_ret"].id].value == f["Cb1"][1] + 4


def _vtable_slots(path: Path, new_slots: list[int]) -> None:
    """Rewrites test::Virt's vtable in the later build's image: slot i holds new_slots[i]."""
    img = bytearray(path.read_bytes())
    for i, t in enumerate(new_slots):
        struct.pack_into("<Q", img, fixture.PACK_VTABLE[1] + 8 * i, fixture.IMAGE_BASE + t)
    path.write_bytes(bytes(img))


def test_pack_slot_sites_are_checked(tmp_path, capsys):
    """A site read from a vtable slot without "verify": "body" still gets a check: when the table moved its
    slots, the same signature reads the neighbour, and that is caught instead of handed to the mod."""
    pytest.importorskip("capstone")
    pytest.importorskip("numpy")
    from cdal_tools import pack
    f = {k: v[1] for k, v in fixture.PACK_FUNCTIONS.items()}
    root, ref, new = _pack(tmp_path)
    assert cli.main(["pack", "sign", str(root / "pack.json"), "--image", str(ref)]) == 0
    sid = sourcedb.load(root / "db").by_name()["Pack::Virt2"].id
    # A slot added before Virt2: slot 1 now holds Leaf2, Virt2 moved to slot 2.
    _vtable_slots(new, [f["Virt1"], f["Leaf2"], f["Virt2"]])
    res = pack.resolve(root / "db", pe.load_image(new))
    assert sid in res.failed and "1 slot later" in res.failed[sid]
    assert sid not in res.found and sid not in res.verified
    # The function in the slot changed, and no neighbour is the old one: found, but reported to check.
    _, _, new = _pack(tmp_path)
    img = bytearray(new.read_bytes())
    for name in ("Virt1", "Virt2"):
        img[f[name] : f[name] + 4] = b"\x8D\x04\x0A\xC3"  # lea eax, [rdx+rcx]
    new.write_bytes(bytes(img))
    assert cli.main(["pack", "resolve", str(root), "--image", str(new), "--build", "fixture-2.0",
                     "--report", str(tmp_path / "r.md")]) == 0
    v = next(b for b in sourcedb.load(root / "db").builds if b.build == "fixture-2.0").values[sid]
    assert (v.value, v.status) == (f["Virt2"], "resolved")
    report = (tmp_path / "r.md").read_text()
    assert "1 of them read from a table of pointers" in report and f"`Pack::Virt2` at `0x{f['Virt2']:X}`" in report


def _chain(path: Path, fragment: int, code: bytes, primary: int) -> None:
    """Adds a part of the function at `primary` that the compiler split off: `code` at `fragment`, with a
    .pdata entry whose unwind info chains it to the function."""
    img = bytearray(path.read_bytes())
    img[fragment : fragment + len(code)] = code
    opt = 0x80 + 24
    rva, size = struct.unpack_from("<II", img, opt + 112 + 3 * 8)
    entries = [struct.unpack_from("<III", img, rva + o) for o in range(0, size, 12)]
    own = next(e for e in entries if e[0] == primary)
    img[0x27F8 : 0x27FC] = bytes([1 | 4 << 3, 0, 0, 0])
    struct.pack_into("<III", img, 0x27FC, *own)
    entries = sorted(entries + [(fragment, fragment + len(code), 0x27F8)])
    for i, e in enumerate(entries):
        struct.pack_into("<III", img, rva + 12 * i, *e)
    struct.pack_into("<II", img, opt + 112 + 3 * 8, rva, 12 * len(entries))
    path.write_bytes(bytes(img))


def test_pack_body_covers_every_part_of_a_function(tmp_path, capsys):
    """A function split into chained .pdata ranges: the body check covers the part the site is in."""
    pytest.importorskip("capstone")
    from cdal_tools import pack
    d = fixture.PACK_FUNCTIONS["Direct"]
    spec = fixture.pack_spec()
    spec["sites"].append({"name": "Pack::Direct_cold", "rva": hex(d[0] + 0xB60), "kind": "code", "verify": "body"})
    root, ref, new = _pack(tmp_path, spec)
    cold = b"\xB8\x01\x00\x00\x00\xC3"  # mov eax, 1; ret
    _chain(ref, d[0] + 0xB60, cold, d[0])
    assert cli.main(["pack", "sign", str(root / "pack.json"), "--image", str(ref)]) == 0
    sid = sourcedb.load(root / "db").by_name()["Pack::Direct_cold"].id
    fp = json.loads((root / "db" / "fingerprints.json").read_text())["sites"][str(sid)]
    assert (fp["parts"], fp["part"], fp["part_offset"], fp["function_offset"]) == (2, 1, 0, 0xB60)
    # Moved with its function, same code: verified.
    _chain(new, d[1] + 0xB60, cold, d[1])
    assert sid in pack.resolve(root / "db", pe.load_image(new)).verified
    # Only the split-off part changed: before, only the first range was hashed and this counted as verified.
    _, _, new = _pack(tmp_path, spec)
    _chain(new, d[1] + 0xB60, b"\xB8\x02\x00\x00\x00\xC3", d[1])
    res = pack.resolve(root / "db", pe.load_image(new))
    assert sid in res.changed
    # The part moved against the function's start: the site's offset now points elsewhere.
    _, _, new = _pack(tmp_path, spec)
    _chain(new, d[1] + 0xB80, cold, d[1])
    assert sid in pack.resolve(root / "db", pe.load_image(new)).changed


def test_pack_through_the_function(tmp_path, pack_images, capsys):
    """A global that only repeated (inlined) code reads: found through the function around one read."""
    pytest.importorskip("capstone")
    pytest.importorskip("numpy")
    g = fixture.PACK_INLINED
    spec = fixture.pack_spec()
    spec["sites"].append({"name": "Inl::sValue", "rva": hex(g[0]), "kind": "data"})
    root, ref, new = _pack(tmp_path, spec, images=pack_images)
    assert cli.main(["pack", "sign", str(root / "pack.json"), "--image", str(ref)]) == 0
    sig = sourcedb.load(root / "db").by_name()["Inl::sValue"].signatures[0]
    assert sig.ops[-3:] == ["add 0x51", "expect 8B 05 ?? ?? ?? ??", "rip 2 6"]
    assert cli.main(["pack", "resolve", str(root), "--image", str(new), "--build", "fixture-2.0"]) == 0
    db = sourcedb.load(root / "db")
    v = next(b for b in db.builds if b.build == "fixture-2.0").values[db.by_name()["Inl::sValue"].id]
    assert v.value == g[1]
    # If the function changed so that something else sits at that distance, there is no value, not a wrong one.
    img = bytearray(new.read_bytes())
    at = fixture.PACK_FUNCTIONS["Inl1" if "48 89 5C" in sig.pattern else "Inl2"][1] + 0x51
    img[at] = 0x8D
    r = resolve_signature(pe.map_image(bytes(img)), sig.pattern, parse_ops(sig.ops))
    assert not r.ok and r.error == "expect: the bytes there differ"


def test_pack_fixture_matches_sign(tmp_path, pack_images):
    pytest.importorskip("capstone")
    root, ref, _ = _pack(tmp_path, images=pack_images)
    assert cli.main(["pack", "sign", str(root / "pack.json"), "--image", str(ref)]) == 0
    signed = {s.id: (s.name, s.kind, s.signatures[0].pattern, s.signatures[0].ops) for s in
              sourcedb.load(root / "db").symbols}
    assert signed == {i: (n, k, p, o) for i, n, k, p, o, *_ in fixture.PACK_SYMBOLS}
    fps = json.loads((root / "db" / "fingerprints.json").read_text())["sites"]
    assert {int(k) for k, v in fps.items() if "check" not in v} == {s[0] for s in fixture.PACK_SYMBOLS if s[5]}
    # Sites read from a table of pointers get a slot check instead.
    assert {int(k) for k, v in fps.items() if v.get("check") == "slot"} == {11, 12}


def test_pack_fixture_files(tmp_path):
    fixture.write_pack(tmp_path)
    exact = {p.name: binfmt.read(p.read_bytes()) for p in (tmp_path / "exact").iterdir()}
    assert sorted(exact) == ["test-pack-fixture-1.0.cdal", "test-pack-fixture-2.0.cdal", "test-pack-signatures.cdal"]
    new = {e.name: e for e in exact["test-pack-fixture-2.0.cdal"].entries}
    # A checked site that changed has no value and no signature; an unchecked one that's gone keeps its signature.
    assert new["Pack::Changed_call"].status == "missing" and new["Pack::Changed_call"].sigs == []
    assert new["Pack::Gone"].status == "missing" and new["Pack::Gone"].sigs
    assert [p.name for p in (tmp_path / "scan").iterdir()] == ["test-pack-signatures.cdal"]


def test_pack_sites_in_one_function_each_check_their_own_reference(tmp_path, pack_images):
    pytest.importorskip("capstone")
    from cdal_tools import pack
    root, ref, new = _pack(tmp_path, images=pack_images)
    assert cli.main(["pack", "sign", str(root / "pack.json"), "--image", str(ref)]) == 0
    db = root / "db"
    ids = {s.name: s.id for s in sourcedb.load(db).symbols}
    img = pe.map_image(new.read_bytes())
    start = fixture.PACK_FUNCTIONS["Dup1"][1]
    b = pack._body(pack.Functions(img), img, start)
    real = {"function_offset": 0, "size": b[1] - b[0], "masked_sha256": pack.fingerprint(pack._disassembler(), img, *b)}
    fps = json.loads((db / "fingerprints.json").read_text())
    fps["sites"][str(ids["Pack::Dup1"])] = real
    fps["sites"][str(ids["Pack::Dup1_add"])] = {**real, "function_offset": 2, "masked_sha256": "0" * 64}
    (db / "fingerprints.json").write_text(json.dumps(fps))
    res = pack.resolve(db, img)
    assert ids["Pack::Dup1"] in res.verified and ids["Pack::Dup1_add"] in res.changed


def test_pack_resolve_never_takes_another_builds_name(tmp_path, pack_images, capsys):
    pytest.importorskip("capstone")
    root, ref, new = _pack(tmp_path, images=pack_images)
    assert cli.main(["pack", "sign", str(root / "pack.json"), "--image", str(ref)]) == 0
    ref_build = (root / "db" / "builds" / "fixture-1.0.json").read_text()
    capsys.readouterr()
    assert cli.main(["pack", "resolve", str(root), "--image", str(new), "--build", "fixture-1.0"]) != 0
    assert "already used for another exe" in capsys.readouterr().err
    assert (root / "db" / "builds" / "fixture-1.0.json").read_text() == ref_build


def test_pack_update(tmp_path, pack_images, capsys):
    pytest.importorskip("capstone")
    root, ref, new = _pack(tmp_path, images=pack_images)
    assert cli.main(["pack", "update", str(root), "--image", str(new)]) == 2  # nothing signed yet
    assert "run this once on its reference build fixture-1.0" in capsys.readouterr().err
    assert cli.main(["pack", "update", str(root), "--image", str(ref)]) == 0
    assert "reference build fixture-1.0" in capsys.readouterr().out
    assert cli.main(["pack", "update", str(root), "--image", str(new), "--build", "fixture-2.0"]) == 0
    assert "1 not found" in (root / "reports" / "fixture-2.0.md").read_text()
    assert sorted(p.name for p in (root / "dist" / "test-pack").iterdir()) == [
        "test-pack-fixture-1.0.cdal", "test-pack-fixture-2.0.cdal", "test-pack-signatures.cdal"]
    hpp = (root / "test-pack-ids.hpp").read_text()
    assert "namespace cdal::packs::test_pack {" in hpp and "inline constexpr std::uint32_t Changed_call = 4;" in hpp


def test_pack_rebase(tmp_path, pack_images, capsys):
    pytest.importorskip("capstone")
    root, ref, new = _pack(tmp_path, images=pack_images)
    assert cli.main(["pack", "update", str(root), "--image", str(ref)]) == 0
    ids = {s.name: s.id for s in sourcedb.load(root / "db").symbols}
    assert cli.main(["pack", "update", str(root), "--image", str(new), "--build", "fixture-2.0", "--rebase"]) == 1
    out = capsys.readouterr().out
    assert "2 sites have a \"todo\"" in out and "signed on fixture-2.0: 10/12" in out
    spec = json.loads((root / "pack.json").read_text())
    assert spec["reference"]["build"] == "fixture-2.0"
    by = {s["name"]: s for s in spec["sites"]}
    assert by["Pack::LoadGlobal"]["rva"] == "0x1180" and "todo" not in by["Pack::LoadGlobal"]
    assert by["Pack::sGlobal"]["rva"] == "0x2080" and by["Pack::sGlobal"]["ref"] == "0x1180"
    assert by["Pack::Changed_call"]["todo"].startswith("its function's code changed in fixture-2.0")
    assert by["Pack::Gone"]["todo"].startswith("not found in fixture-2.0")
    assert json.loads((root / "pack-fixture-1.0.json").read_text())["reference"]["build"] == "fixture-1.0"
    db = sourcedb.load(root / "db")
    assert {s.name: s.id for s in db.symbols} == ids  # same ids
    assert sorted(b.build for b in db.builds) == ["fixture-1.0", "fixture-2.0"]
    # The author checks the changed function, accepts its new address, and signs again.
    by["Pack::Changed_call"]["rva"] = "0x148C"
    del by["Pack::Changed_call"]["todo"]
    (root / "pack.json").write_text(json.dumps(spec))
    assert cli.main(["pack", "update", str(root), "--image", str(new)]) == 1  # Gone still has its todo
    db = sourcedb.load(root / "db")
    new_build = next(b for b in db.builds if b.build == "fixture-2.0")
    assert new_build.values[ids["Pack::Changed_call"]].value == 0x148C
    # The old reference build keeps the author's values.
    assert cli.main(["pack", "update", str(root), "--image", str(ref), "--build", "fixture-1.0"]) == 2
    assert "reference build fixture-1.0 before a rebase" in capsys.readouterr().err


def test_catalog_is_generated_and_refreshed(tmp_path):
    (tmp_path / "docs").mkdir()
    root = _tmp_db(tmp_path)
    cli.main(["--db", str(root), "lock"])
    inc = tmp_path / "include"
    inc.mkdir()
    assert cli.main(["--db", str(root), "gen", "--include", str(inc)]) == 0
    doc = json.loads((tmp_path / "docs" / "reference" / "ids.json").read_text(encoding="utf-8"))
    first = doc["ids"][0]
    assert first["cpp"].startswith("cdal::ids::") and first["c"].startswith("CDAL_ID_")
    assert all(e["builds"] == {} for e in doc["ids"])
    assert all(isinstance(e["signatures"], list) for e in doc["ids"])
    assert cli.main(["--db", str(root), "validate", "--check-generated", "--include", str(inc)]) == 0

    img = tmp_path / "fixture.exe"
    img.write_bytes(fixture.build_image())
    cli.main(["--db", str(root), "resolve", str(img), "--build", "fixture-1.0"])
    doc = json.loads((tmp_path / "docs" / "reference" / "ids.json").read_text(encoding="utf-8"))
    values = {e["id"]: e["builds"]["fixture-1.0"] for e in doc["ids"]}
    expected = {s[0]: s[6] for s in fixture.SYMBOLS if s[6] is not None}
    assert {k: int(v["value"], 16) for k, v in values.items() if v} == expected
    assert "`fixture-1.0`" in (tmp_path / "docs" / "reference" / "ids.md").read_text(encoding="utf-8")
    assert cli.main(["--db", str(root), "validate", "--check-generated", "--include", str(inc)]) == 0


def _two_part_mod(root):
    """A made-up mod that carries, embeds and loads another program and pins the game exe (PORTING.md recipe 12)."""
    (root / "src").mkdir(parents=True)
    (root / "bin").mkdir()
    (root / "build").mkdir()
    (root / "src" / "main.cpp").write_text(
        "#include <windows.h>\n"
        "static bool exe_ok() { wchar_t p[260]; GetModuleFileNameW(nullptr, p, 260); return sha256_file(p) == kPin; }\n"
        "BOOL APIENTRY DllMain(HMODULE m, DWORD r, LPVOID) {\n"
        "  // LoadLibraryW(L\"commented.asi\");\n"
        "  HRSRC h = FindResourceW(m, MAKEINTRESOURCEW(101), RT_RCDATA);\n"
        "  HANDLE f = CreateFileW(L\"core.asi\", GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);\n"
        "  LoadLibraryW(L\"plugins\\\\Tiny Core.asi\");\n"
        "  LoadLibraryA(\"user32.dll\");\n"
        "  return TRUE;\n}\n"
        "void patch() { DWORD o; VirtualProtect(p, 8, PAGE_READWRITE, &o);\n  auto m = GetModuleHandleA(\"Other Mod.asi\"); }\n"
        "bool same(IMAGE_NT_HEADERS* h) { return h->FileHeader.TimeDateStamp == 0x1234; }\n",
        encoding="utf-8")
    (root / "src" / "res.rc").write_text('101 RCDATA "..\\\\bin\\\\tiny-core.asi"\n', encoding="utf-8")
    for f in ("bin/tiny-core.asi", "bin/cdal.dll", "bin/dinput8.dll", "build/mymod.asi"):
        (root / f).write_bytes(b"MZ")


def test_port_scan_finds_other_programs_and_exe_pins(tmp_path):
    from cdal_tools import port_scan

    _two_part_mod(tmp_path)
    db = sourcedb.load(REPO / "db")
    rep = port_scan.scan(db, tmp_path)
    got = sorted((b.kind, b.name, b.line) for b in rep.binaries)
    assert got == sorted([
        ("load", "Tiny Core.asi", 7), ("extract", "", 5), ("pin", "", 2), ("pin", "", 13),
        ("other_mod", "Other Mod.asi", 12), ("embed", "tiny-core.asi", 1), ("file", "tiny-core.asi", 0),
    ]), got
    md = port_scan.to_markdown(rep, db)
    assert "## Other programs and game-version checks" in md
    # One to-do per program, whichever ways the scan saw it.
    assert sum("`tiny-core.asi` (" in line for line in md.splitlines() if line.startswith("- the mod uses")) == 1
    assert "remove the game-version check" in md


def _cdal_build_mod(root: Path) -> None:
    """A mod shaped like KC - UI EDITION (checked 2026-11-24): one source tree builds with and without CDAL
    (`/DKC_CDAL`), its newest patterns are in .inc files and written without spaces, and the folder holds a second
    copy of part of the source. Studio's parity test scans it too."""
    sig381 = "48895C241048896C24185657415441564157" "4881EC60020000488BDA488BF9488B7108448B02488D542450488B0D????????"
    (root / "src").mkdir(parents=True)
    (root / "src" / "dmgdir.inc").write_text(
        f'static uintptr_t g_hit = find("{sig381}");\n'
        'static const char* kSha = "d41d8cd98f00b204e9800998ecf8427e";\n'
        'static const char* kWord = "deadbeefcafe";\n', encoding="utf-8")
    (root / "src" / "tracker.inc").write_text(
        'auto cam = trk_find("488983E000000048891D????????483B1F740B");\n'
        'auto pro = trk_find("48 8B C4 48 89 58 08"\n'
        '                    "4C8B05????????");\n', encoding="utf-8")
    (root / "src" / "Minimap.cpp").write_text(
        "#ifndef KC_CDAL\n"
        'static const char* kOld = "48 8B 05 ?? ?? ?? ?? 48 85 C0 74 0A";\n'
        "MH_CreateHook(a, b, c);\n"
        "#else\n"
        "cdal::hooks::FunctionHook::install(id, det, {kOwner, 0});\n"
        "#endif\n"
        "#ifdef KC_CDAL // CDAL build\n"
        "int on = 1;\n"
        "#elif defined(OTHER)\n"
        "MH_CreateHook(d, e, f);\n"
        "#else\n"
        "MH_CreateHook(g, h, i);\n"
        "#endif\n"
        "#if 0\n"
        '  auto x = "48 8B 05 ?? ?? ?? ?? 48 85 C0 74 0B";\n'
        "#endif\n"
        "#ifndef KC_CDAL_HPP\n"
        "#define KC_CDAL_HPP\n"
        "#endif\n"
        "#ifndef USE_CDAL\n"
        "#define USE_CDAL\n"
        "MH_Initialize();\n"
        "#endif\n"
        "#if !defined(KC_CDAL) && defined(_DEBUG)\n"
        "MH_CreateHook(j, k, l);\n"
        "#endif\n"
        "#if defined(FOO)\n"
        "MH_CreateHook(m, n, o);\n"
        "#endif\n", encoding="utf-8")
    (root / "src-copy").mkdir()
    (root / "src-copy" / "dmgdir.inc").write_text((root / "src" / "dmgdir.inc").read_text(encoding="utf-8")
                                                  .replace("\n", "\r\n"), encoding="utf-8", newline="")
    (root / "src" / "empty.h").write_text("\n", encoding="utf-8")
    (root / "src-copy" / "empty.h").write_text("\n", encoding="utf-8")


def test_port_scan_reads_the_cdal_build(tmp_path):
    """.inc files and patterns without spaces are read; #if blocks a CDAL build leaves out and copies of a file are
    not counted, and the report lists both (the KC - UI EDITION check, 2026-11-24)."""
    from cdal_tools import port_scan

    _cdal_build_mod(tmp_path)
    db = sourcedb.load(REPO / "db")
    rep = port_scan.scan(db, tmp_path)
    pats = {(p.file.replace("\\", "/"), p.line): p for p in rep.patterns}
    assert sorted(pats) == [("src/dmgdir.inc", 1), ("src/tracker.inc", 1), ("src/tracker.inc", 2)], sorted(pats)
    hit = pats[("src/dmgdir.inc", 1)]
    assert hit.pattern.startswith("48 89 5C 24 10 48 89 6C") and hit.pattern.endswith("48 8B 0D ?? ?? ?? ??")
    assert any(m.id == 381 and m.how == "mod inside sig" and m.offset == 0 for m in hit.matches), hit.matches
    assert pats[("src/tracker.inc", 1)].pattern == "48 89 83 E0 00 00 00 48 89 1D ?? ?? ?? ?? 48 3B 1F 74 0B"
    assert any(m.id == 6068 and m.how == "same" for m in pats[("src/tracker.inc", 1)].matches)
    # A spaced literal joined with an unspaced one is one pattern.
    assert pats[("src/tracker.inc", 2)].pattern == "48 8B C4 48 89 58 08 4C 8B 05 ?? ?? ?? ??"
    assert sorted(h.line for h in rep.hooks) == [22, 28], [(h.line, h.text) for h in rep.hooks]
    assert [(b.file.replace("\\", "/"), b.line, b.end, b.why) for b in rep.left_out] == [
        ("src/Minimap.cpp", 1, 4, "#ifndef KC_CDAL"), ("src/Minimap.cpp", 9, 13, "#ifdef KC_CDAL // CDAL build"),
        ("src/Minimap.cpp", 14, 16, "#if 0"), ("src/Minimap.cpp", 24, 26, "#if !defined(KC_CDAL) && defined(_DEBUG)")]
    assert [(c.file.replace("\\", "/"), c.same_as.replace("\\", "/")) for c in rep.copies] == [
        ("src-copy/dmgdir.inc", "src/dmgdir.inc")]
    assert rep.files == 5
    md = port_scan.to_markdown(rep, db).replace("\\", "/")  # the report writes paths the OS's way
    assert "## Code the scan left out" in md and "(`#ifndef KC_CDAL`)" in md and "(same as `src/dmgdir.inc`)" in md


@pytest.mark.parametrize("kind,rest,want", [
    ("ifdef", "KC_CDAL", True), ("ifndef", "KC_CDAL", False), ("ifdef", "USE_CDAL  // on", True),
    ("ifdef", "CDAL_BUILD", True), ("ifndef", "NO_CDAL", None), ("ifdef", "MYCDAL", None),
    ("ifndef", "CDAL_PORT_HPP", None), ("ifdef", "_DEBUG", None), ("if", "0", False), ("if", "1", True),
    ("ifdef", "CDAL_HAS_HOOKS", None), ("ifndef", "CDAL_SHARED", None), ("ifndef", "FASTLOAD_CDAL_SCAN_TEST", None),
    ("ifdef", "CDAL", True), ("ifndef", "DISABLE_CDAL", None), ("ifdef", "kc_cdal", True),
    ("if", "defined(KC_CDAL)", True), ("if", "!defined KC_CDAL", False), ("if", "!KC_CDAL", False),
    ("if", "(defined(KC_CDAL))", True), ("if", "defined(KC_CDAL) && defined(_DEBUG)", None),
    ("if", "defined(KC_CDAL) || defined(_DEBUG)", None), ("if", "KC_CDAL_VERSION >= 2", None),
    ("if", "!defined(KC_CDAL) && X > 1", False),
])
def test_port_scan_condition(kind, rest, want):
    from cdal_tools import port_scan

    assert port_scan.condition(kind, rest) is want


def test_port_scan_short_patterns(tmp_path):
    """4- or 5-byte strings count only when they are exactly a CDAL signature (retired ID 21's is 5 bytes)."""
    from cdal_tools import port_scan

    mod = tmp_path / "mod"
    mod.mkdir()
    (mod / "a.cpp").write_text('auto a = "49 01 4C 38 10";\nauto b = "49 01 4C 38 11";\n'
                               'auto c = "49 01 ?? 38 10";\nauto d = "01 02 03";\n')
    rep = port_scan.scan(sourcedb.load(REPO / "db"), mod)
    assert [(p.line, [(m.id, m.how, m.retired) for m in p.matches]) for p in rep.patterns] == [(1, [(21, "same", True)])]


def test_port_scan_skips_comment_lines(tmp_path):
    """Commented-out example patterns and hook calls don't count (Trinity's scanner.h has both); a #define pattern
    and code after a closed block comment do. Same rule as Studio's scan.rs."""
    from cdal_tools import port_scan

    mod = tmp_path / "mod"
    mod.mkdir()
    (mod / "a.h").write_text('// auto old = "48 8B 05 ?? ?? ?? ?? 48 85 C0 74 0A";\n'
                             "// MH_Initialize();\n"
                             "/* MH_CreateHook(a, b, c); */\n"
                             ' * "48 8B 05 ?? ?? ?? ?? 48 85 C0 74 0B"\n'
                             '#define kSig "48 8B 05 ?? ?? ?? ?? 48 85 C0 74 0C"\n'
                             "/* setup */ MH_CreateHook(a, b, c);\n")
    rep = port_scan.scan(sourcedb.load(REPO / "db"), mod)
    assert [p.line for p in rep.patterns] == [5]
    assert [h.line for h in rep.hooks] == [6]


def test_port_scan_joins_adjacent_literals(tmp_path):
    """A pattern split over several string literals, one per line, is one pattern (C and C++ join them)."""
    from cdal_tools import port_scan

    db = sourcedb.load(REPO / "db")
    sig = next(g.pattern for s in db.symbols if s.id == 1 for g in s.signatures)
    toks = sig.split()
    half = len(toks) // 2
    mod = tmp_path / "mod"
    mod.mkdir()
    (mod / "a.h").write_text(f'auto p =\n    "{" ".join(toks[:half])} "\n    "{" ".join(toks[half:])}";\n'
                             'auto q = "DE AD BE EF 01 02";\n')
    rep = port_scan.scan(db, mod)
    assert [(p.line, p.pattern) for p in rep.patterns] == [(2, sig), (4, "DE AD BE EF 01 02")]
    assert any(m.id == 1 and m.how == "same" for m in rep.patterns[0].matches)


def test_port_scan(tmp_path, capsys):
    from cdal_tools import port_scan

    mod = tmp_path / "mod"
    (mod / "src").mkdir(parents=True)
    (mod / "external" / "minhook").mkdir(parents=True)
    (mod / "external" / "minhook" / "hook.c").write_text("MH_CreateHook(a, b, c);\n")
    (mod / "src" / "main.cpp").write_text(
        'auto t = Scan("48 89 5C 24 ?? 48 89 6C 24 ?? 48 89 74 24 ?? 57 48 83 EC ?? 49 8B C1 49 8B E8");\n'
        'auto u = Scan("DE AD BE EF 01 02 03 04");\n'
        "MH_CreateHook((void*)t, &Hooked, (void**)&g_orig);\n"
        "uintptr_t world = base + 0x6D69190;\n"
        "BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) { return TRUE; }\n")
    db = sourcedb.load(REPO / "db")
    rep = port_scan.scan(db, mod)
    # IDs inside ID 10 (252 and 253 read a global, 2228 is its +5 entry) share its prologue
    # signature, so they match too; the function itself comes first.
    ids = [m.id for m in rep.patterns[0].matches]
    assert ids[0] == 10 and set(ids) <= {10, 252, 253, 2228}
    assert rep.patterns[0].matches[0].how == "mod inside sig"
    assert rep.patterns[1].matches == []
    assert [h.file for h in rep.hooks] == [str(Path("src/main.cpp"))]  # external/ is skipped
    assert [v.id for v in rep.values] == [1]
    assert rep.dllmain and not rep.game_check
    assert cli.main(["port-scan", str(mod)]) == 0
    text = capsys.readouterr().out
    assert "cdal::ids::StatusComponent::ApplyStatDelta" in text
    assert "No CDAL id has these bytes" in text
    assert "No CrimsonDesert.exe check found" in text

    (mod / "src" / "scan.h").write_text("// Scans CrimsonDesert.exe's code sections\n")  # a comment is no check
    assert not port_scan.scan(db, mod).game_check
    (mod / "src" / "start.cpp").write_text('if (!in_game_process()) return TRUE;\n')
    assert port_scan.scan(db, mod).game_check
    empty = tmp_path / "empty-db"
    (empty / "symbols").mkdir(parents=True)
    with pytest.raises(port_scan.EmptyDatabase):
        port_scan.scan(sourcedb.load(empty), mod)
    assert cli.main(["--db", str(empty), "port-scan", str(mod)]) == 1


def test_pattern_overlap():
    from cdal_tools.port_scan import overlap, parse_pattern

    sig = parse_pattern("48 8B 05 ?? ?? ?? ?? 48 85 C0 74 ?? 48 8B 48 20")
    assert overlap(parse_pattern("48 8B 05 ?? ?? ?? ?? 48 85 C0 74 ?? 48 8B 48 20"), sig) == ("same", 0)
    assert overlap(parse_pattern("48 85 C0 74 ?? 48 8B 48 20"), sig) == ("mod inside sig", 7)
    assert overlap(parse_pattern("90 90 48 8B 05 11 22 33 44 48 85 C0 74 05 48 8B 48 20"), sig) == ("sig inside mod", 2)
    assert overlap(parse_pattern("48 85 C0 74 ?? 48"), sig) is None  # 5 fixed bytes are too few
    prologue = parse_pattern("48 89 5C 24 10 48 89 74 24 18 48 89 7C 24 20 41 56 48 83 EC 20")
    get_val = parse_pattern("48 89 5C 24 10 48 89 74 24 18 48 89 7C 24 20 41 56 48 83 EC 20 48 8B FA 4D 8B F1")
    assert overlap(prologue, get_val) is None
    assert overlap(prologue, prologue) == ("same", 0)


def test_port_scan_skips_system_dlls_and_rc_assets(tmp_path):
    from cdal_tools import port_scan

    (tmp_path / "src").mkdir()
    (tmp_path / "res").mkdir()
    (tmp_path / "src" / "video.cpp").write_text(
        '#include <windows.h>\n'
        'void init() { LoadLibraryA("mfreadwrite.dll"); LoadLibraryW(L"d2d1.dll"); LoadLibraryW(TEXT("mfplat.dll")); LoadLibraryW(L"windowscodecs.dll"); }\n'
        'void custom() { LoadLibraryA("custom_helper.dll"); LoadLibrary(_T("custom2.dll")); }\n'
        'void res_icon(HMODULE m) { FindResourceW(m, L"A", RT_FONT); }\n'
        'void write_log() { std::ofstream f("mod.log"); }\n'
        'void write_video_multiline(HMODULE m, const std::wstring& dir) {\n'
        '  HRSRC h = FindResourceW(m, MAKEINTRESOURCEW(101), RT_RCDATA);\n'
        '  std::wstring p = dir + L"\\\\intro.mp4";\n'
        '  HANDLE f = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);\n'
        '  DWORD w; WriteFile(f, h, 4, &w, nullptr);\n'
        '}\n',
        encoding="utf-8",
    )
    (tmp_path / "res" / "assets.rc").write_text(
        '101 RCDATA "videos\\\\intro.mp4"\n'
        '102 RCDATA "fonts/ui.ttf"\n'
        '103 RCDATA "images/bg.png"\n'
        '104 RCDATA "shaders/menu.hlsl"\n'
        '105 RCDATA "config/menu.json"\n'
        '106 RCDATA "payload.bin"\n'
        '107 RCDATA "bin\\\\helper.dll"\n'
        '108 RCDATA "bin\\\\core.asi"\n'
        '109 RCDATA "bin\\\\tool.exe"\n',
        encoding="utf-8",
    )
    db = sourcedb.load(REPO / "db")
    rep = port_scan.scan(db, tmp_path)
    loads = [b.name for b in rep.binaries if b.kind == "load"]
    assert loads == ["custom_helper.dll", "custom2.dll"]
    assert not any(b.kind == "extract" for b in rep.binaries)
    embeds = [b.line for b in rep.binaries if b.kind == "embed"]
    assert embeds == [6, 7, 8, 9], embeds
    for sample in [
        [
            "void f(HMODULE m) {",
            "  HRSRC h = FindResourceW(m, MAKEINTRESOURCEW(1), RT_RCDATA);",
            '  HANDLE f = CreateFileW(L"core.asi", GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);',
            "}",
        ],
        [
            "void f(HMODULE m, const std::wstring& dir) {",
            "  HRSRC h = FindResourceW(m, MAKEINTRESOURCEW(1), RT_RCDATA);",
            '  std::wstring p = dir + L"\\\\core.asi";',
            "  HANDLE f = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);",
            "  DWORD w; WriteFile(f, h, 4, &w, nullptr);",
            "}",
        ],
        [
            "void f(HMODULE m, const wchar_t* path) {",
            "  HRSRC h = FindResourceW(m, MAKEINTRESOURCEW(1), RT_RCDATA);",
            "  HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);",
            "}",
        ],
    ]:
        hits = port_scan.binary_hits("extract.cpp", sample)
        assert any(h.kind == "extract" for h in hits), sample


def _dual_build_fp_mod(root: Path) -> None:
    (root / "src").mkdir(parents=True)
    (root / "res").mkdir()
    (root / "packaging" / "game_builds").mkdir(parents=True)
    (root / "res" / "mod.rc").write_text(
        "#ifndef KC_CDAL\n"
        '5000 RCDATA "gc_core.bin"\n'
        "#endif\n"
        '6001 RCDATA "gc_bar.uibin"\n'
        '6002 RCDATA "kc_hud.uibinary"\n'
        '6003 RCDATA "payload.bin"\n'
        '6004 RCDATA "extra.asi"\n',
        encoding="utf-8",
    )
    (root / "src" / "hooks.cpp").write_text(
        "#include <windows.h>\n"
        'const wchar_t* kXiDlls[3] = { L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll" };\n'
        'const wchar_t* kMixed[2] = { L"xinput1_4.dll", L"core.asi" };\n'
        "void load_pads(int i, const wchar_t* path) {\n"
        "  HMODULE m = LoadLibraryW(kXiDlls[i]);\n"
        "  HMODULE bad1 = LoadLibraryW(kMixed[i]);\n"
        "  HMODULE bad2 = LoadLibraryW(path);\n"
        "}\n"
        "void hook_win32() {\n"
        '  HMODULE k = GetModuleHandleW(L"kernel32.dll");\n'
        '  void* cf = k ? (void*)GetProcAddress(k, "CreateFileW") : nullptr; '
        'void* ga = k ? (void*)GetProcAddress(k, "GetFileAttributesExW") : nullptr;\n'
        "  MH_CreateHook(cf, nullptr, nullptr);\n"
        "  MH_CreateHook(ga, nullptr, nullptr);\n"
        '  HMODULE nt = GetModuleHandleW(L"ntdll.dll");\n'
        '  void* f = (void*)GetProcAddress(nt, "NtCreateFile");\n'
        "  MH_CreateHook(f, nullptr, nullptr);\n"
        '  HMODULE other = GetModuleHandleW(L"OtherMod.asi");\n'
        '  void* op = (void*)GetProcAddress(other, "Init");\n'
        "  MH_CreateHook(op, nullptr, nullptr);\n"
        "  void* gameFn = (void*)(base + 0x1234);\n"
        "  MH_CreateHook(gameFn, nullptr, nullptr);\n"
        "}\n",
        encoding="utf-8",
    )
    (root / "packaging" / "game_builds" / "harness.cpp").write_text(
        'const char* p = "48 8B 05 ?? ?? ?? ?? 48 85 C0 74 0A";\n',
        encoding="utf-8",
    )
    (root / "packaging" / "game_builds" / "vt2.py").write_text("x = 0x5a0fd98\n", encoding="utf-8")
    (root / "packaging" / "extra.asi").write_bytes(b"MZ")


def test_port_scan_dual_build_rc_arrays_packaging_and_proc_hooks(tmp_path):
    from cdal_tools import port_scan

    _dual_build_fp_mod(tmp_path)
    db = sourcedb.load(REPO / "db")
    rep = port_scan.scan(db, tmp_path)

    assert any(
        l.file.replace("\\", "/") == "res/mod.rc" and l.line == 1 and l.end == 3 for l in rep.left_out
    ), rep.left_out
    embeds = [b.line for b in rep.binaries if b.kind == "embed"]
    assert embeds == [6, 7], rep.binaries

    assert rep.patterns == [], rep.patterns
    assert any(b.kind == "file" and b.name == "extra.asi" for b in rep.binaries), rep.binaries

    load_lines = [b.line for b in rep.binaries if b.kind == "load"]
    assert load_lines == [6, 7], rep.binaries

    hooks = [(h.line, h.what) for h in rep.hooks]
    assert hooks == [
        (12, "MinHook hook on a DLL export"),
        (13, "MinHook hook on a DLL export"),
        (16, "MinHook hook on a DLL export"),
        (19, "MinHook function hook"),
        (21, "MinHook function hook"),
    ], hooks


def _overlay_fp_mod(root: Path) -> None:
    (root / "res").mkdir(parents=True)
    (root / "data").mkdir(parents=True)
    (root / "src" / "core").mkdir(parents=True)
    (root / "src" / "overlay").mkdir(parents=True)
    (root / "data" / "pictures.bin").write_bytes(b"KCBP\x2c\x02\x00\x00data")
    (root / "data" / "allkeys.bin").write_bytes(b"\xd2\x1d\x00\x00\x01\x00\x00\x00")
    (root / "data" / "hidden_pe.bin").write_bytes(b"MZ\x90\x00\x03\x00\x00\x00")
    (root / "data" / "packed.bin").write_bytes(b"PK\x03\x04\x14\x00\x00\x00")
    (root / "data" / "helper.asi").write_bytes(b"DATA1234")
    (root / "res" / "mod.rc").write_text(
        '1001 RCDATA "../data/pictures.bin"\n'
        '1002 RCDATA "../data/allkeys.bin"\n'
        '1003 RCDATA "../data/missing.bin"\n'
        '1004 RCDATA "../data/hidden_pe.bin"\n'
        '1005 RCDATA "../data/packed.bin"\n'
        '1006 RCDATA "../data/helper.asi"\n',
        encoding="utf-8",
    )
    (root / "src" / "core" / "OwnedHookInstall.h").write_text(
        "#pragma once\n"
        "namespace dl_owned_hook {\n"
        "struct Slot { void* target = nullptr; };\n"
        "inline bool Arm(Slot& s, void* target, void* detour, void** orig) {\n"
        "  if (MH_CreateHook(target, detour, orig) != MH_OK) return false;\n"
        "  return true;\n"
        "}\n"
        "inline bool ArmGame(Slot& s, void* target, void* detour, void** orig) {\n"
        "  if (MH_CreateHook(target, detour, orig) != MH_OK) return false;\n"
        "  return true;\n"
        "}\n"
        "inline bool UnusedArm(void* target) {\n"
        "  return MH_CreateHook(target, nullptr, nullptr) == MH_OK;\n"
        "}\n"
        "}\n",
        encoding="utf-8",
    )
    (root / "src" / "overlay" / "DlOverlay.cpp").write_text(
        "#include <windows.h>\n"
        'const wchar_t* kXiDlls[3] = { L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll" };\n'
        "void load_sys() {\n"
        "  wchar_t sys[MAX_PATH]; const UINT n = GetSystemDirectoryW(sys, MAX_PATH);\n"
        '  if (n) { wcscat_s(sys, L"\\\\dxgi.dll"); LoadLibraryW(sys); }\n'
        "  wchar_t sys3[MAX_PATH]; GetSystemDirectoryW(sys3, MAX_PATH);\n"
        '  wcscat_s(sys3, MAX_PATH, L"\\\\d3d12.dll"); LoadLibraryW(sys3);\n'
        "  wchar_t bad1[MAX_PATH]; GetSystemDirectoryW(bad1, MAX_PATH);\n"
        '  wcscat_s(bad1, L"\\\\custom_mod.dll"); LoadLibraryW(bad1);\n'
        "  wchar_t bad2[MAX_PATH]; GetSystemDirectoryW(bad2, MAX_PATH);\n"
        "  wcscat_s(bad2, other_var); LoadLibraryW(bad2);\n"
        "  wchar_t bad3[MAX_PATH]; GetSystemDirectoryW(bad3, MAX_PATH);\n"
        '  wcscat_s(bad3, L"\\\\dxgi.dll"); wcscpy_s(bad3, evil); LoadLibraryW(bad3);\n'
        "}\n"
        "static bool PatchVtableSlotUnlocked(void** vt, int index, void* fn, void** orig) {\n"
        "  DWORD old = 0;\n"
        "  if (!VirtualProtect(&vt[index], sizeof(void*), PAGE_READWRITE, &old)) return false;\n"
        "  VirtualProtect(&vt[index], sizeof(void*), old, &old);\n"
        "  return true;\n"
        "}\n"
        "bool PatchVtableSlot(void** vt, int index, void* fn, void** orig) {\n"
        "  return PatchVtableSlotUnlocked(vt, index, fn, orig);\n"
        "}\n"
        "bool PatchFactoryVtable(IDXGIFactory2* factory) {\n"
        "  IDXGIFactory2* v2 = factory;\n"
        "  void** vt = *reinterpret_cast<void***>(v2);\n"
        "  return PatchVtableSlot(vt, 15, nullptr, nullptr);\n"
        "}\n"
        "static bool PatchGameVtable(void** vt, int index, void* fn) {\n"
        "  DWORD old = 0;\n"
        "  return VirtualProtect(&vt[index], sizeof(void*), PAGE_READWRITE, &old) != 0;\n"
        "}\n"
        "void patch_actor(void* actor) {\n"
        "  void** vt = *reinterpret_cast<void***>(actor);\n"
        "  PatchGameVtable(vt, 3, nullptr);\n"
        "}\n"
        "bool HookOneExport(HMODULE m, const char* api) {\n"
        "  void* p = reinterpret_cast<void*>(GetProcAddress(m, api));\n"
        "  return dl_owned_hook::Arm(g_slot, p, nullptr, nullptr);\n"
        "}\n"
        'bool HookFactoryExportsFor(HMODULE m) { return HookOneExport(m, "CreateDXGIFactory2"); }\n'
        "void InstallFactoryHooks() {\n"
        '  if (HMODULE m = GetModuleHandleW(L"dxgi.dll")) HookFactoryExportsFor(m);\n'
        '  if (HMODULE m = GetModuleHandleW(L"sl.interposer.dll")) HookFactoryExportsFor(m);\n'
        "}\n"
        "bool ArmProbeHook(int slot, void* target) {\n"
        "  return dl_owned_hook::Arm(g_slot, target, nullptr, nullptr);\n"
        "}\n"
        "void HookPresentClass(IDXGISwapChain* sc) {\n"
        "  void** vt = *reinterpret_cast<void***>(sc);\n"
        "  IDXGISwapChain1* sc1 = nullptr;\n"
        "  void* pP = vt[8];\n"
        "  void* pP1 = sc1 ? (*reinterpret_cast<void***>(sc1))[22] : nullptr;\n"
        "  ArmProbeHook(0, pP);\n"
        "  ArmProbeHook(1, pP1);\n"
        "}\n"
        "void InstallInputHooks() {\n"
        "  for (int i = 0; i < 3; ++i) {\n"
        "    HMODULE m = GetModuleHandleW(kXiDlls[i]);\n"
        '    FARPROC p = GetProcAddress(m, "XInputGetState");\n'
        "    dl_owned_hook::Arm(g_slot, reinterpret_cast<void*>(p), nullptr, nullptr);\n"
        "  }\n"
        "  auto armInput = [](void* target) { return dl_owned_hook::Arm(g_slot, target, nullptr, nullptr); };\n"
        '  if (HMODULE u32 = GetModuleHandleW(L"user32.dll")) {\n'
        '    if (void* p = reinterpret_cast<void*>(GetProcAddress(u32, "GetAsyncKeyState"))) armInput(p);\n'
        "  }\n"
        "  dl_owned_hook::ArmGame(g_slot, (void*)(base + 0x1234), nullptr, nullptr);\n"
        "}\n",
        encoding="utf-8",
    )


def test_port_scan_rc_non_pe_bin_sysdir_load_and_overlay_wrappers(tmp_path):
    from cdal_tools import port_scan

    _overlay_fp_mod(tmp_path)
    db = sourcedb.load(REPO / "db")
    rep = port_scan.scan(db, tmp_path)

    embeds = [b.line for b in rep.binaries if b.kind == "embed"]
    assert embeds == [3, 4, 5, 6], rep.binaries

    loads = [b.line for b in rep.binaries if b.kind == "load"]
    assert loads == [9, 11, 13], rep.binaries

    owned = [(h.line, h.what) for h in rep.hooks if h.file.replace("\\", "/").endswith("OwnedHookInstall.h")]
    assert owned == [
        (5, "DirectX Present / swap chain hook"),
        (9, "MinHook function hook"),
        (13, "MinHook function hook"),
    ], owned

    vps = [
        (h.line, h.what) for h in rep.hooks
        if h.file.replace("\\", "/").endswith("DlOverlay.cpp") and h.line in (17, 18, 31)
    ]
    assert vps == [
        (17, "DirectX Present / swap chain hook"),
        (18, "DirectX Present / swap chain hook"),
        (31, "VirtualProtect (usually a byte patch)"),
    ], vps


# --- Nexus Mods library -------------------------------------------------------------------------------

class _FakeNexus:
    """api.nexusmods.com, its file previews and CDN, as dicts. Records every request."""

    def __init__(self, mod_zip: bytes):
        from cdal_tools import nexus
        self.nexus = nexus
        self.seen = []
        self.hourly = 500
        self.updated = {"10": "2026-10-01T00:00:00Z", "11": "2026-10-02T00:00:00Z", "12": "2026-10-03T00:00:00Z"}
        self.statuses = {}  # mod id -> Nexus status of a mod the listing leaves out (hidden, removed, ...)
        self.short = 0      # mods the listing's totalCount claims beyond the nodes it returns
        self.files = {10: [self._file(100, "My Mod", "1.0", "MAIN", "mymod-1.0.zip")],
                      11: [self._file(110, "Textures", "1.0", "MAIN", "tex.zip")]}
        self.trees = {"mymod-1.0.zip": ["MyMod/MyMod.asi", "MyMod/MyMod.ini"], "tex.zip": ["textures/a.dds"],
                      "mymod-1.1.zip": ["MyMod/MyMod.asi"]}
        self.blobs = {"mymod-1.0.zip": mod_zip, "mymod-1.1.zip": mod_zip}

    @staticmethod
    def _file(fid, name, ver, cat, fname):
        return {"file_id": fid, "name": name, "version": ver, "category_name": cat, "file_name": fname,
                "size_in_bytes": 100, "uploaded_timestamp": 1790000000 + fid,
                "content_preview_link": f"https://file-metadata.nexusmods.com/file/{name} {fname}.json"}

    def __call__(self, req):
        R = self.nexus.Response
        url, headers = req.full_url, {k.lower(): v for k, v in req.header_items()}
        self.seen.append((url, headers))
        if url.endswith("/v2/graphql"):
            assert "apikey" not in headers
            body = json.loads(req.data)
            v = body["variables"]
            if "game(domainName" in body["query"]:
                return R(200, {}, json.dumps({"data": {"game": {"id": 8969}}}).encode())
            if "legacyMods" in body["query"]:
                assert all(i["gameId"] == 8969 for i in v["ids"])
                found = [{"modId": i["modId"], "status": self.statuses[i["modId"]]}
                         for i in v["ids"] if i["modId"] in self.statuses]
                return R(200, {}, json.dumps({"data": {"legacyMods": {"nodes": found}}}).encode())
            nodes = [{"modId": int(k), "name": {"10": "My Mod", "11": "Textures", "12": "Hidden"}[k],
                      "version": "1", "author": "Someone", "uploader": {"name": "someone"}, "updatedAt": u,
                      "category": "Utilities"} for k, u in sorted(self.updated.items())]
            page = nodes[v["offset"]:v["offset"] + v["count"]]
            return R(200, {}, json.dumps({"data": {"mods": {"totalCount": len(nodes) + self.short,
                                                            "nodes": page}}}).encode())
        assert " " not in url  # http.client refuses raw spaces; Nexus's preview links have them
        if "file-metadata" in url or "nexus-cdn" in url:
            assert "apikey" not in headers  # the key goes to the API only
            name = urllib.parse.unquote(url.rsplit("/", 1)[1]).split(" ")[-1]
            if name.endswith(".json"):
                tree = {"children": [{"type": "file", "name": p.rsplit("/", 1)[-1], "path": p}
                                     for p in self.trees[name[:-5]]]}
                return R(200, {}, json.dumps(tree).encode())
            return R(200, {}, self.blobs[name])
        assert headers["apikey"] == "secret" and headers["application-name"] == "CDAL"
        rl = {"x-rl-hourly-remaining": str(self.hourly), "x-rl-daily-remaining": "20000"}
        if getattr(self, "reset", None):
            rl["x-rl-hourly-reset"] = self.reset
        self.hourly -= 1
        path = url.split("api.nexusmods.com", 1)[1]
        if path == "/v1/users/validate.json":
            return R(200, rl, json.dumps({"name": "maintainer", "is_premium": True}).encode())
        m = re.match(r"/v1/games/crimsondesert/mods/(\d+)/files.json", path)
        if m:
            files = self.files.get(int(m.group(1)))
            if files is None:
                return R(404, rl, b'{"message":"not found"}')
            return R(200, rl, json.dumps({"files": files}).encode())
        m = re.match(r"/v1/games/crimsondesert/mods/(\d+)/files/(\d+)/download_link.json", path)
        if m:
            f = next(f for f in self.files[int(m.group(1))] if f["file_id"] == int(m.group(2)))
            return R(200, rl, json.dumps([{"name": "CDN", "URI": f"https://cf-files.nexus-cdn.com/{f['file_name']}"}]
                                         ).encode())
        return R(404, rl, b"{}")


def _mod_zip() -> bytes:
    import io
    import zipfile
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w") as z:
        z.writestr("MyMod/MyMod.asi", b"MZ\0\0" + b"40 53 48 83 EC 20 8B D9\0" + b"DE AD BE EF 11 22\0")
        z.writestr("MyMod/MyMod.ini", b"[x]\n")
    return buf.getvalue()


def _held(*_):
    raise PermissionError(13, "Access is denied")


def test_safefile_retries_while_another_program_holds_the_file(tmp_path):
    from cdal_tools import safefile
    p = tmp_path / "index.json"
    p.write_text("old")
    waits, tries = [], []

    def flaky(src, dst):  # OneDrive lets go on the third try
        tries.append(1)
        if len(tries) < 3:
            _held()
        os.replace(src, dst)
    safefile.write_text(p, "new\n", sleep=waits.append, replace=flaky)
    assert p.read_text() == "new\n" and not (tmp_path / "index.json.tmp").exists()
    assert len(waits) == 2 and len(tries) == 3

    # Never let go of being replaced, but writable: written in place.
    safefile.write_text(p, "newer\n", sleep=waits.append, replace=_held)
    assert p.read_text() == "newer\n" and not (tmp_path / "index.json.tmp").exists()

    # Not even writable: FileHeld, and the new text is kept in the .tmp file.
    real_open = open

    def no_write(path, mode="r", *a, **k):
        if Path(path) == p and "w" in mode:
            _held()
        return real_open(path, mode, *a, **k)
    import builtins
    builtins.open = no_write
    try:
        with pytest.raises(safefile.FileHeld) as err:
            safefile.write_text(p, "newest\n", sleep=waits.append, replace=_held)
    finally:
        builtins.open = real_open
    assert err.value.pending == tmp_path / "index.json.tmp" and err.value.pending.read_text() == "newest\n"
    assert p.read_text() == "newer\n"

    # Any other error is not waited for.
    with pytest.raises(FileNotFoundError):
        safefile.write_text(tmp_path / "missing" / "x.json", "x", sleep=lambda s: pytest.fail("waited"))


def test_nexus_index_save_survives_a_held_index(tmp_path, monkeypatch, capsys):
    from cdal_tools import nexus, safefile
    lib = nexus.Library.open(tmp_path / "lib")
    lib.mod(1)["name"] = "One"
    assert lib.save()
    real = safefile.write_text
    calls = []

    def held_index(path, text, **k):
        calls.append(k.get("delays"))
        tmp = Path(path).with_name(Path(path).name + ".tmp")
        tmp.write_text(text)
        raise safefile.FileHeld(Path(path), PermissionError(13, "Access is denied"), tmp)
    monkeypatch.setattr(safefile, "write_text", held_index)
    lib.mod(2)["name"] = "Two"
    assert lib.save() is False and lib.save() is False  # a run goes on
    assert calls == [safefile.RETRY_DELAYS, ()]  # after one held save, the next don't wait
    assert capsys.readouterr().out.count("warning:") == 1
    with pytest.raises(safefile.FileHeld):
        lib.save(must=True)  # the last save of a run
    assert calls[-1] == safefile.RETRY_DELAYS
    # The next run reads the index that couldn't be put in place.
    tmp = lib.root / "index.json.tmp"
    os.utime(tmp, (time.time() + 5, time.time() + 5))
    assert set(nexus.Library.open(lib.root).mods) == {"1", "2"}
    tmp.write_text('{"cdal_nexus": 1, "mods": {')  # cut off: ignored
    os.utime(tmp, (time.time() + 5, time.time() + 5))
    assert set(nexus.Library.open(lib.root).mods) == {"1"}
    # index.json cut off while it was written in place: the whole .tmp is read, whatever its age.
    tmp.write_text(json.dumps(lib.data))
    os.utime(tmp, (time.time() - 60, time.time() - 60))
    kept = (lib.root / "index.json").read_text()
    (lib.root / "index.json").write_text(kept[:40])
    assert set(nexus.Library.open(lib.root).mods) == {"1", "2"}
    tmp.unlink()
    with pytest.raises(ValueError):
        nexus.Library.open(lib.root)
    (lib.root / "index.json").write_text(kept)
    tmp.write_text(json.dumps(lib.data))
    monkeypatch.setattr(safefile, "write_text", real)
    lib.checkpoint(every=0)
    assert not tmp.exists() and set(nexus.Library.open(lib.root).mods) == {"1", "2"}


def test_nexus_library(tmp_path, fixture_exe, capsys):
    from cdal_tools import nexus
    root = _tmp_db(tmp_path)
    cli.main(["--db", str(root), "lock"])
    img = fixture_exe
    cli.main(["--db", str(root), "resolve", str(img), "--build", "fixture-1.0"])
    db = sourcedb.load(root)
    fake = _FakeNexus(_mod_zip())
    client = nexus.Client("secret", send=fake, interval=0, sleep=lambda s: None)
    lib = nexus.Library.open(tmp_path / "lib")

    run = nexus.Run()
    nexus.sync(client, lib, run)
    m10, m11, m12 = (lib.mods[k] for k in ("10", "11", "12"))
    f = m10["files"]["100"]
    assert f["status"] == "downloaded" and f["contents"] == ["MyMod/MyMod.asi"] and f["listed"] == 2
    assert [Path(c["path"]).name for c in f["code"]] == ["MyMod.asi"]
    assert "archive" not in f and f["md5"] and (lib.root / f["code"][0]["path"]).is_file()  # lean by default
    assert (lib.root / f["code"][0]["path"]).with_name("MyMod.ini").is_file()  # the mod's settings stay
    assert m10["name"] == "My Mod" and m10["author"] == "Someone"
    assert m11["files"]["110"]["status"] == "no_code" and "archive" not in m11["files"]["110"]
    assert m12["state"] == "gone"
    assert run.new_mods == ["My Mod by Someone (10)"] and len(run.downloaded) == 1

    assert nexus.scan_library(lib, db, root, img, run) == 1
    scan = f["scan"]
    assert scan["build"] == "fixture-1.0" and scan["ids"] == [3, 4] and scan["unmatched"] == 1
    assert nexus.scan_library(lib, db, root, img, run) == 0  # nothing changed, nothing scanned
    # Only CDAL's database changed: the found addresses are matched against it, not scanned again.
    from cdal_tools import request as request_mod
    real_build = request_mod.build_request
    request_mod.build_request = lambda *a, **k: (_ for _ in ()).throw(AssertionError("scanned again"))
    try:
        bfile = next((root / "builds").glob("*.json"))
        kept_build = bfile.read_text()
        doc = json.loads(kept_build)
        doc["values"] = {k: v for k, v in doc["values"].items() if k not in ("3", "4")}
        bfile.write_text(json.dumps(doc))
        assert nexus.scan_library(lib, sourcedb.load(root), root, img, run) == 1
        assert f["scan"]["ids"] == [] and len(f["scan"]["new"]) == 1  # the place lost its ids: a proposal again
        bfile.write_text(kept_build)
        assert nexus.scan_library(lib, sourcedb.load(root), root, img, run) == 1
        assert f["scan"]["ids"] == [3, 4] and f["scan"]["new"] == [] and f["scan"]["unmatched"] == 1
        # A scan written before scans kept their patterns, with the database in its key, is matched too.
        sf = lib.root / f["scan"]["file"]
        req = json.loads(sf.read_text())
        for site in req["sites"]:
            site.pop("pattern"), site.pop("refs")
        sf.write_text(json.dumps(req))
        f["scan"]["key"] = nexus._scan_key([c for c in f["code"] if not c["loader"]], "fixture-1.0", "olddb")
        f["scan"]["db"] = "olddb"
        assert nexus.scan_library(lib, db, root, img, run) == 1 and f["scan"]["ids"] == [3, 4]
    finally:
        request_mod.build_request = real_build
    assert nexus.scan_library(lib, db, root, img, run, force=True) == 1  # --rescan scans again
    assert "rescan" not in lib.data  # finished: the next --rescan scans everything again
    # A --rescan that stopped part way goes on where it stopped: files it already scanned are skipped.
    stopped = f["scan"]["rescan"]
    lib.data["rescan"] = {"build": "fixture-1.0", "db": nexus.db_fingerprint(root), "since": stopped}
    assert nexus.scan_library(lib, db, root, img, run, force=True) == 0 and "rescan" not in lib.data
    lib.data["rescan"] = {"build": "fixture-1.0", "db": "otherdb", "since": stopped}
    assert nexus.scan_library(lib, db, root, img, run, force=True) == 1  # another database: all again
    # Two rescans in the same tick of the clock are still two rescans (PF-057).
    class Stopped(nexus.datetime):
        @classmethod
        def now(cls, tz=None):
            return cls(2026, 11, 23, tzinfo=tz)
    real_datetime, nexus.datetime = nexus.datetime, Stopped
    try:
        assert [nexus.scan_library(lib, db, root, img, run, force=True) for _ in range(2)] == [1, 1]
    finally:
        nexus.datetime = real_datetime
    # A file gone from this PC says nothing about the mod: a rescan keeps its scan, and the next one scans it (PF-063).
    asi, kept = lib.root / f["code"][0]["path"], json.loads(json.dumps(f["scan"]))
    asi.rename(asi.with_suffix(".gone"))
    assert nexus.scan_library(lib, db, root, img, run, force=True) == 0 and f["scan"] == kept and run.problems
    asi.with_suffix(".gone").rename(asi)
    run.problems.clear()
    assert nexus.scan_library(lib, db, root, img, run, force=True) == 1 and f["scan"]["ids"] == [3, 4]
    # The per-mod files for the repository: addresses and results, never the mod's files.
    lib.save()
    (tmp_path / "docs").mkdir()
    assert cli.main(["--db", str(root), "nexus", "export", str(lib.root)]) == 0
    from cdal_tools import compat
    # The full record stays in the library; the repository gets the public one, without addresses or patterns.
    full = json.loads((lib.root / "compat" / "10-My-Mod.json").read_text())
    assert full["nexus_id"] == 10 and full["files"][0]["code"] == ["MyMod.asi"]
    assert any(i["name"] == "Test::Direct" for st in full["sites"] for i in st["ids"])
    doc = json.loads((root / "compat" / "10-My-Mod.json").read_text())
    assert doc["cdal_compat"] == 2 and doc["nexus_id"] == 10 and {"name": "Test::Direct", "kind": "function"} in doc["ids"]
    assert not set(compat.PRIVATE_FIELDS) & set(doc) and doc["addresses"]["total"] == len(full["sites"])
    assert "0x" not in json.dumps(doc) and "MyMod.asi" not in json.dumps(doc)
    assert not (tmp_path / "docs" / "reference" / "compat").exists()
    inc = ["--include", str(tmp_path / "inc")]
    (tmp_path / "inc").mkdir()
    assert cli.main(["--db", str(root), "gen", *inc]) == 0
    assert cli.main(["--db", str(root), "validate", "--check-generated", *inc]) == 0
    assert not (tmp_path / "docs" / "reference" / "compat").exists()
    # An author who asks to be left out: the export drops the mod's file, validate catches leftovers.
    kept = (root / "compat" / "10-My-Mod.json").read_text()
    (root / "compat-opt-out.json").write_text(json.dumps(
        {"cdal_compat_opt_out": 1, "mods": [], "authors": [{"name": "someone", "asked": "2026-10-28"}]}))
    assert cli.main(["--db", str(root), "validate", *inc]) == 1  # the file is still there
    assert cli.main(["--db", str(root), "nexus", "export", str(lib.root)]) == 0
    assert not (root / "compat" / "10-My-Mod.json").exists()
    assert not (tmp_path / "docs" / "reference" / "compat").exists()
    assert not (lib.root / "compat" / "10-My-Mod.json").exists()
    (root / "compat-opt-out.json").write_text(json.dumps({"cdal_compat_opt_out": 1, "mods": [{"nexus_id": 10}]}))
    assert cli.main(["--db", str(root), "validate", *inc]) == 1  # no 'asked' date
    (root / "compat-opt-out.json").unlink()
    (root / "compat" / "10-My-Mod.json").write_text(kept)
    assert cli.main(["--db", str(root), "gen", *inc]) == 0
    assert cli.main(["--db", str(root), "validate", "--check-generated", *inc]) == 0
    assert not (tmp_path / "docs" / "reference" / "compat").exists()
    nexus.write_reports(lib, db, run, client)
    assert "[My Mod](https://www.nexusmods.com/crimsondesert/mods/10)" in (lib.root / "INDEX.md").read_text()
    cov = (lib.root / "COVERAGE.md").read_text()
    assert "| 4 | `Test::Direct` | 1: My Mod (10) |" in cov and "1 of 2" in cov
    lib.save()

    # Unchanged mods aren't read again; an update is, and its new file is downloaded next to the old one.
    fake.seen.clear()
    nexus.sync(client, nexus.Library.open(tmp_path / "lib"), nexus.Run())
    assert not any("files.json" in u for u, _ in fake.seen)
    fake.updated["10"] = "2026-10-20T00:00:00Z"
    fake.files[10][0]["category_name"] = "OLD_VERSION"
    fake.files[10].append(fake._file(101, "My Mod", "1.1", "MAIN", "mymod-1.1.zip"))
    lib = nexus.Library.open(tmp_path / "lib")
    run = nexus.Run()
    nexus.sync(client, lib, run)
    files = lib.mods["10"]["files"]
    assert files["100"]["category"] == "OLD_VERSION" and files["101"]["status"] == "downloaded"
    assert run.new_files == ["My Mod: My Mod 1.1 (MAIN)"] and run.new_mods == []
    assert [e for _, e in nexus.current_files(lib.mods["10"])] == [files["101"]]


def test_nexus_cheat_engine_tables(tmp_path):
    from cdal_tools import nexus
    # aobscan patterns, spaced or not, with * and ? wildcards
    ct = ("<CheatTable><CheatEntries><AssemblerScript>[ENABLE]\n"
          "aobscanmodule(INJECT,CrimsonDesert.exe,48 8B 05 * * * * 48 85 C0)\n"
          "aobscan(SECOND,8BD9??4883EC20DEAD)\naobscanregion(r,0,1,4? 11 22 33 44)\n</AssemblerScript>")
    assert request.ct_patterns(ct) == ["48 8B 05 ?? ?? ?? ?? 48 85 C0", "8B D9 ?? 48 83 EC 20 DE AD",
                                       "?? 11 22 33 44"]
    # A library read before tables counted as code: files with a content list are read again on the next
    # sync, and a bare table (no list, once taken for an installer) is fetched.
    root = tmp_path / "lib"
    root.mkdir()
    (root / "index.json").write_text(json.dumps({"cdal_nexus": 1, "mods": {
        "10": {"checked": "2026-10-27", "updated": "2026-10-01T00:00:00Z", "files": {
            "100": {"listed": 2, "contents": ["MyMod/MyMod.asi"], "status": "downloaded", "layout": 3,
                    "code": [{"path": "mods/10/MyMod.asi", "loader": False, "sha256": "x", "size": 1}],
                    "file_name": "mymod-1.0.zip", "name": "My Mod", "version": "1.0"}}},
        "11": {"checked": "2026-10-27", "updated": "2026-10-02T00:00:00Z", "files": {
            "110": {"listed": 1, "contents": [], "status": "no_code", "file_name": "tex.zip",
                    "name": "Textures", "version": "1.0"},
            "111": {"status": "installer", "file_name": "Game.CT", "name": "Table", "version": "1"}}}}}))
    lib = nexus.Library.open(root)
    assert lib.mods["11"]["files"]["111"]["status"] == "wanted"
    assert lib.mods["11"]["files"]["110"]["recheck"] and "checked" not in lib.mods["11"]
    fake = _FakeNexus(_mod_zip())
    fake.trees["tex.zip"] = ["textures/a.dds", "Tables/Crimson.CT"]  # the table the old rules skipped
    client = nexus.Client("secret", send=fake, interval=0, sleep=lambda s: None)
    nexus.sync(client, lib, nexus.Run(), download=False)
    f110 = lib.mods["11"]["files"]["110"]
    assert f110["status"] == "wanted" and f110["contents"] == ["Tables/Crimson.CT"] and "recheck" not in f110
    assert lib.mods["10"]["files"]["100"]["status"] == "downloaded"  # no table: stays as it was
    assert nexus.Library.open(root).mods["11"]["files"]["110"]["status"] == "wanted"  # and stays wanted


def test_nexus_keeps_data_files_and_fetches_mods_that_lost_them(tmp_path):
    from cdal_tools import nexus
    import io
    import zipfile
    # A mod's data file beside its DLL (Live Transmog's display names) is kept when the archive is unpacked.
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w") as z:
        z.writestr("MyMod/MyMod.asi", b"MZ\0\0" + b"40 53 48 83 EC 20 8B D9\0")
        z.writestr("MyMod/MyMod_names.tsv", b"id\tname\n")
        z.writestr("MyMod/big.bin", b"\0" * 64)
    fake = _FakeNexus(buf.getvalue())
    fake.trees["mymod-1.0.zip"] = ["MyMod/MyMod.asi", "MyMod/MyMod_names.tsv", "MyMod/big.bin"]
    client = nexus.Client("secret", send=fake, interval=0, sleep=lambda s: None)
    lib = nexus.Library.open(tmp_path / "lib")
    nexus.sync(client, lib, nexus.Run())
    e = lib.mods["10"]["files"]["100"]
    folder = lib.root / Path(e["code"][0]["path"]).parent
    assert (folder / "MyMod_names.tsv").is_file() and not (folder / "big.bin").exists()
    # Files unpacked before data files were kept are fetched again when Nexus lists one in them.
    e["layout"], e["kinds"] = 3, 2
    lib.mods["10"].pop("checked", None)
    lib.save()
    lib = nexus.Library.open(tmp_path / "lib")
    nexus.sync(client, lib, nexus.Run(), download=False)
    e = lib.mods["10"]["files"]["100"]
    assert e["status"] == "downloaded" and e["refetch"]  # stays on its page until it is fetched again
    nexus.sync(client, lib, nexus.Run())
    assert "refetch" not in e and e["layout"] == nexus.LAYOUT
    # Without a content list, a file that lost files when it was unpacked is fetched again.
    e.update(layout=3, kinds=3, listed=0, dropped={"files": 1, "bytes": 64})
    lib.save()
    e = nexus.Library.open(tmp_path / "lib").mods["10"]["files"]["100"]
    assert e["status"] == "downloaded" and e["refetch"]


def test_nexus_mods_skipped_by_a_short_run_are_read_later(tmp_path):
    from cdal_tools import nexus
    fake = _FakeNexus(_mod_zip())
    client = nexus.Client("secret", send=fake, interval=0, sleep=lambda s: None)
    lib = nexus.Library.open(tmp_path / "lib")
    nexus.sync(client, lib, nexus.Run(), max_mods=1, download=False)   # reads mod 10 only
    nexus.sync(client, lib, nexus.Run(), only=[10], download=False)    # lists all, reads 10 again
    run = nexus.Run()
    nexus.sync(client, lib, run, download=False)
    assert run.checked == 2 and lib.mods["11"]["files"]["110"]["status"] == "no_code"


def test_nexus_mods_hidden_or_removed_on_nexus_get_their_status(tmp_path):
    from cdal_tools import nexus
    fake = _FakeNexus(_mod_zip())
    client = nexus.Client("secret", send=fake, interval=0, sleep=lambda s: None)
    lib = nexus.Library.open(tmp_path / "lib")
    nexus.sync(client, lib, nexus.Run(), download=False)
    assert {lib.mods[k]["nexus_status"] for k in ("10", "11", "12")} == {"published"}
    assert not any("legacyMods" in json.dumps(u) for u, _ in fake.seen)
    # Nexus leaves hidden and deleted mods out of its list; their status is asked for, without a key.
    del fake.updated["11"], fake.updated["12"]
    fake.statuses = {11: "hidden"}
    run = nexus.Run()
    nexus.sync(client, lib, run, download=False)
    assert lib.mods["11"]["nexus_status"] == "hidden" and lib.mods["12"]["nexus_status"] == nexus.NOT_FOUND
    assert any("hidden on Nexus" in c for c in run.scan_changes) and lib.mods["11"]["files"]  # records stay
    # A short list (fewer mods than Nexus's own total) is never read as mods having gone.
    fake.updated["12"] = "2026-10-03T00:00:00Z"
    fake.short = 5
    del fake.updated["10"]
    nexus.sync(client, lib, nexus.Run(), download=False)
    assert lib.mods["10"]["nexus_status"] == "published" and lib.mods["12"]["nexus_status"] == nexus.NOT_FOUND
    # Back on Nexus: published again.
    fake.short = 0
    fake.updated.update({"10": "2026-10-01T00:00:00Z", "11": "2026-10-02T00:00:00Z"})
    nexus.sync(client, lib, nexus.Run(), download=False)
    assert {lib.mods[k]["nexus_status"] for k in ("10", "11", "12")} == {"published"}
    # A failed status question keeps what the library had and is reported.
    del fake.updated["11"]
    fake.statuses = {}
    lib.mods["11"]["nexus_status"] = "hidden"
    real = client.graphql
    client.graphql = lambda q, v=None: (_ for _ in ()).throw(nexus.NexusError("down")) if "legacyMods" in q \
        else real(q, v)
    run = nexus.Run()
    nexus.sync(client, lib, run, download=False)
    assert lib.mods["11"]["nexus_status"] == "hidden" and any("unlisted" in p for p in run.problems)


def test_compat_export_marks_mods_nexus_no_longer_shows(tmp_path):
    from cdal_tools import compat, nexus
    db = sourcedb.load(_enroll_db(tmp_path))
    lib = nexus.Library.open(tmp_path / "lib")
    m = lib.mod(10)
    m.update(name="Hidden example", nexus_status="hidden")
    (lib.root / "scan.json").write_text(json.dumps({"sites": []}), encoding="utf-8")
    m["files"] = {"1": {"name": "First", "version": "1", "status": "downloaded", "category": "MAIN",
                        "uploaded": "2026-10-01T00:00:00Z", "contents": ["a.asi"],
                        "scan": {"file": "scan.json", "build": "2.0"}}}
    assert compat.export(lib, db, nexus.current_files) == (1, 0)
    path = next((db.root / "compat").glob("*.json"))
    assert json.loads(path.read_text(encoding="utf-8"))["nexus_status"] == "hidden"
    assert compat.validate(db) == []
    # A library that hasn't read the status yet keeps the record's mark; a published mod loses it.
    m.pop("nexus_status")
    compat.export(lib, db, nexus.current_files)
    assert json.loads(path.read_text(encoding="utf-8"))["nexus_status"] == "hidden"
    m["nexus_status"] = "published"
    compat.export(lib, db, nexus.current_files)
    assert "nexus_status" not in json.loads(path.read_text(encoding="utf-8"))
    for bad in ("published", "Hidden", ""):
        path.write_text(json.dumps({**json.loads(path.read_text(encoding="utf-8")), "nexus_status": bad}),
                        encoding="utf-8")
        assert any("nexus_status" in e for e in compat.validate(db)), bad


def test_nexus_authors_and_size_limit(tmp_path):
    from cdal_tools import nexus
    import io
    import zipfile
    buf = io.BytesIO(_mod_zip())
    with zipfile.ZipFile(buf, "a") as z:
        z.comment = b"x" * 30000  # a bigger file
    fake = _FakeNexus(buf.getvalue())
    size = fake.files[10][0]["size_in_bytes"] = len(buf.getvalue())
    client = nexus.Client("secret", send=fake, interval=0, sleep=lambda s: None)
    lib = nexus.Library.open(tmp_path / "lib")
    run = nexus.Run()
    nexus.sync(client, lib, run, authors=["Nobody"])
    assert run.downloaded == [] and lib.mods["10"]["files"]["100"]["status"] == "wanted"
    run = nexus.Run()
    nexus.sync(client, lib, run, authors=["SOMEONE"], max_size=size - 1)
    assert run.downloaded == [] and run.skipped_big == 1
    run = nexus.Run()
    nexus.sync(client, lib, run, authors=["someone"], max_size=size)
    assert run.downloaded == ["My Mod: My Mod 1.0"]
    text = nexus.authors_markdown(lib)
    assert "| someone | 0 | 1 | 1 | My Mod (10) |" in text and "Textures" not in text


def test_nexus_stops_inside_the_allowance(tmp_path):
    from cdal_tools import nexus
    fake = _FakeNexus(_mod_zip())
    fake.hourly = 3
    client = nexus.Client("secret", send=fake, interval=0, sleep=lambda s: None, reserve_hourly=2, reserve_daily=200)
    lib = nexus.Library.open(tmp_path / "lib")
    run = nexus.Run()
    nexus.sync(client, lib, run)
    assert run.stopped and lib.mods["12"].get("pending") and not run.downloaded  # stopped before mod 12
    assert json.loads((tmp_path / "lib" / "index.json").read_text())["mods"]["12"]["pending"]
    fake.hourly = 500
    client = nexus.Client("secret", send=fake, interval=0, sleep=lambda s: None)
    run = nexus.Run()
    nexus.sync(client, nexus.Library.open(tmp_path / "lib"), run)
    assert not run.stopped and run.downloaded == ["My Mod: My Mod 1.0"]


def test_nexus_preview_and_unpack(tmp_path):
    from cdal_tools import nexus
    tree = {"children": [{"type": "directory", "name": "bin64", "path": "bin64",
                          "children": [{"type": "file", "name": "A.asi", "path": "bin64/A.asi"},
                                       {"type": "file", "name": "winmm.dll", "path": "bin64/winmm.dll"}]},
                         {"type": "file", "name": "readme.txt", "path": "readme.txt"}]}
    names = nexus.preview_names(tree)
    assert names == ["bin64/A.asi", "bin64/winmm.dll", "readme.txt"]
    assert nexus.code_names(names) == ["bin64/A.asi", "bin64/winmm.dll"]
    import zipfile
    bad = tmp_path / "bad.zip"
    with zipfile.ZipFile(bad, "w") as z:
        z.writestr("../evil.asi", b"x")
    with pytest.raises(nexus.NexusError):
        nexus.unpack(bad, tmp_path / "out")
    with pytest.raises(nexus.NexusError):
        nexus.Client("k").fetch("https://example.com/file.zip")
    for url in ("https://evilnexusmods.com/file.zip", "https://nexusmods.com.example.com/f.zip",
                "http://www.nexusmods.com/file.zip"):  # only Nexus's own domains, over https
        with pytest.raises(nexus.NexusError):
            nexus.Client("k", send=lambda r: pytest.fail(f"fetched {r.full_url}")).fetch(url)


def test_nexus_library_inside_a_checkout_is_excluded(tmp_path):
    import subprocess
    from cdal_tools import nexus
    if not shutil.which("git"):
        pytest.skip("git not installed")
    repo = tmp_path / "clone"
    repo.mkdir()
    subprocess.run(["git", "init", "-q"], cwd=repo, check=True)
    nexus.Library.open(repo / "asi-mods")
    (repo / "asi-mods" / "x.asi").write_bytes(b"MZ")
    status = subprocess.run(["git", "status", "--porcelain", "--untracked-files=all"], cwd=repo,
                            capture_output=True, text=True, check=True).stdout
    assert status == ""  # nothing in the library shows up for a commit
    assert "/asi-mods/" in (repo / ".git" / "info" / "exclude").read_text()
    assert not (repo / ".gitignore").exists()  # nothing tracked or pushed names the folder
    nexus.Library.open(repo / "asi-mods")
    assert (repo / ".git" / "info" / "exclude").read_text().count("/asi-mods/") == 1


def test_nexus_archive_processing(tmp_path):
    import io
    import zipfile
    from cdal_tools import nexus
    lib = nexus.Library.open(tmp_path / "lib")
    inner = io.BytesIO()
    with zipfile.ZipFile(inner, "w") as z:
        z.writestr("Real.asi", b"MZ inner")
    folder = tmp_path / "lib" / "mods" / "5-x" / "50-1"
    folder.mkdir(parents=True)
    with zipfile.ZipFile(folder / "outer.zip", "w") as z:
        z.writestr("Install me/inner.zip", inner.getvalue())
        z.writestr("nvngx_dlss.dll", b"MZ redist")
        z.writestr("big.dds", b"x" * 100)
        z.writestr("Odd name. /Mod.ini ", b"[a]")  # trailing dots and spaces Windows refuses
    lib.mods["5"] = {"id": 5, "name": "X", "files": {"50": {"version": "1", "name": "x", "archive":
                                                            "mods/5-x/50-1/outer.zip", "status": "wanted"}}}
    nexus.process_archive(lib, 5, "50")
    e = lib.mods["5"]["files"]["50"]
    assert e["status"] == "downloaded" and [Path(c["path"]).name for c in e["code"]] == ["Real.asi"]
    assert [r["name"] for r in e["redist"]] == ["nvngx_dlss.dll"] and e["dropped"]["files"] == 2
    assert not (folder / "outer.zip").exists() and not list(folder.rglob("*.dds"))
    assert (folder / "files" / "Odd name" / "Mod.ini").is_file()

    (folder / "setup.exe").write_bytes(b"MZ not an archive")
    lib.mods["5"]["files"]["51"] = {"version": "2", "name": "y", "archive": "mods/5-x/50-1/setup.exe",
                                    "status": "wanted"}
    try:
        nexus.process_archive(lib, 5, "51")
    except nexus.NexusError:
        pass  # without 7-Zip and tar the exe can't even be tried
    else:
        assert lib.mods["5"]["files"]["51"]["status"] == "installer"

    # A data-only mod (JSON patches) leaves nothing behind, not even its text files.
    data = tmp_path / "lib" / "mods" / "6-y" / "60-1"
    data.mkdir(parents=True)
    with zipfile.ZipFile(data / "patch.zip", "w") as z:
        z.writestr("Fat Stacks/stacks.json", b"{}")
    lib.mods["6"] = {"id": 6, "name": "Y", "files": {"60": {"version": "1", "name": "y", "archive":
                                                            "mods/6-y/60-1/patch.zip", "status": "wanted"}}}
    nexus.process_archive(lib, 6, "60")
    assert lib.mods["6"]["files"]["60"]["status"] == "no_code" and not (tmp_path / "lib" / "mods" / "6-y").exists()
    # ... and tidy removes what an older version of the tool kept of one.
    data = nexus._file_folder(lib, 6, "60")
    (data / "files").mkdir(parents=True)
    (data / "files" / "stacks.json").write_text("{}")
    assert nexus.tidy(lib) == 1 and not data.parent.exists()


def test_nexus_download_again_clears_a_read_only_files_folder(tmp_path, monkeypatch):
    """A file downloaded again replaces its old files folder through _rmtree, which clears OneDrive's
    read-only flag; a plain shutil.rmtree failed there with [WinError 5] Access is denied."""
    import zipfile
    from cdal_tools import nexus
    lib = nexus.Library.open(tmp_path / "lib")
    folder = tmp_path / "lib" / "mods" / "5-x" / "50-1"
    (folder / "files").mkdir(parents=True)
    (folder / "files" / "Old.asi").write_bytes(b"MZ old")
    with zipfile.ZipFile(folder / "new.zip", "w") as z:
        z.writestr("New.asi", b"MZ new")
    lib.mods["5"] = {"id": 5, "name": "X", "files": {"50": {"version": "1", "name": "x", "archive":
                                                            "mods/5-x/50-1/new.zip", "status": "wanted"}}}
    removed = []
    real = nexus._rmtree
    monkeypatch.setattr(nexus, "_rmtree", lambda f: (removed.append(Path(f).name), real(f)))
    nexus.process_archive(lib, 5, "50")
    assert removed[:1] == ["files"]
    assert [Path(c["path"]).name for c in lib.mods["5"]["files"]["50"]["code"]] == ["New.asi"]
    assert not (folder / "files" / "Old.asi").exists()


def test_nexus_sync_holds_the_library(tmp_path, monkeypatch):
    """Two syncs of one library (the mod watch and a Scan from the Command Center) take turns: the second waits,
    then gives up with LibraryBusy, and the lock lives outside the library (not in OneDrive)."""
    from cdal_tools import nexus
    monkeypatch.setenv("LOCALAPPDATA", str(tmp_path / "local"))
    lib = tmp_path / "lib"
    lib.mkdir()
    now = [0.0]
    waits = []

    def sleep(s):
        waits.append(s)
        now[0] += s

    with nexus.library_lock(lib) as held:
        assert str(held.path).startswith(str(tmp_path / "local")) and not list(lib.iterdir())
        with pytest.raises(nexus.LibraryBusy, match="another nexus sync"):
            with nexus.library_lock(lib, wait_s=30, sleep=sleep, clock=lambda: now[0]):
                pass
        assert waits == [10, 10, 10]
        with nexus.library_lock(tmp_path / "other", wait_s=0):  # another library isn't held
            pass
    with nexus.library_lock(lib, wait_s=0):  # free again
        pass


def test_nexus_keeps_only_mods_the_game_loads(tmp_path):
    import zipfile
    from cdal_tools import nexus
    assert nexus.game_loads(["a/Mod.asi"]) and nexus.game_loads(["dxgi.dll", "Helper.dll"])
    assert nexus.game_loads(["Table.CT"]) and not nexus.game_loads(["Tool.dll", "Shader.addon64"])
    assert not nexus.game_loads(["dxgi.dll", "ShaderToggler.addon64"])  # ReShade with an add-on
    lib = nexus.Library.open(tmp_path / "lib")
    # A desktop tool: its DLLs are code, but the game never loads them, so nothing of it is kept
    folder = tmp_path / "lib" / "mods" / "7-tool" / "70-1"
    folder.mkdir(parents=True)
    with zipfile.ZipFile(folder / "tool.zip", "w") as z:
        z.writestr("Tool/Tool.dll", b"MZ tool")
        z.writestr("Tool/Tool.Core.dll", b"MZ core")
    lib.mods["7"] = {"id": 7, "name": "Tool", "files": {"70": {"version": "1", "name": "t", "archive":
                                                               "mods/7-tool/70-1/tool.zip", "status": "wanted"}}}
    nexus.process_archive(lib, 7, "70")
    assert lib.mods["7"]["files"]["70"]["status"] == "not_game" and not (tmp_path / "lib" / "mods" / "7-tool").exists()
    assert nexus.current_files(lib.mods["7"]) == []  # so it gets no compat page and no lab run
    # A ReShade preset: its dxgi.dll is ReShade itself, found by the version resource
    folder = tmp_path / "lib" / "mods" / "9-preset" / "90-1"
    folder.mkdir(parents=True)
    with zipfile.ZipFile(folder / "preset.zip", "w") as z:
        z.writestr("dxgi.dll", b"MZ" + "crosire's ReShade post-processing injector".encode("utf-16-le"))
    lib.mods["9"] = {"id": 9, "name": "Preset", "files": {"90": {"version": "1", "name": "p", "archive":
                                                                 "mods/9-preset/90-1/preset.zip", "status": "wanted"}}}
    nexus.process_archive(lib, 9, "90")
    assert lib.mods["9"]["files"]["90"]["status"] == "not_game"
    # One an older version kept as "downloaded": tidy drops it and its files
    lib.mods["8"] = {"id": 8, "name": "Look", "files": {"80": {"version": "1", "name": "l", "status": "downloaded",
                     "code": [{"path": "mods/8/80/files/Look.addon64", "loader": False}], "scan": {"file": "x"}}}}
    old = nexus._file_folder(lib, 8, "80")
    (old / "files").mkdir(parents=True)
    (old / "files" / "Look.addon64").write_bytes(b"MZ")
    assert nexus.tidy(lib) == 1 and not old.exists()
    e = lib.mods["8"]["files"]["80"]
    assert e["status"] == "not_game" and "code" not in e and "scan" not in e and nexus.current_files(lib.mods["8"]) == []


def test_nexus_current_files_and_empty_previews(tmp_path):
    from cdal_tools import nexus
    m = {"files": {"1": {"status": "downloaded", "category": "ARCHIVED", "uploaded": "2026-01-01"},
                   "2": {"status": "downloaded", "category": "ARCHIVED", "uploaded": "2026-02-01"}}}
    assert [fid for fid, _ in nexus.current_files(m)] == ["2"]  # every file archived: the newest counts
    m["files"]["3"] = {"status": "downloaded", "category": "MAIN", "uploaded": "2025-01-01"}
    assert [fid for fid, _ in nexus.current_files(m)] == ["3"]
    # An empty content list was once read as "no code"; opening the library fixes that.
    root = tmp_path / "lib"
    root.mkdir()
    (root / "index.json").write_text(json.dumps({"cdal_nexus": 1, "mods": {"7": {"files": {
        "70": {"contents": [], "status": "no_code", "size": 1000},
        "71": {"contents": ["a.dds", "b.dds", "x/Mod.asi"], "status": "wanted", "size": 1000},
        "72": {"contents": ["a.dds"], "status": "no_code", "size": 1000},
        "73": {"contents": [], "status": "no_code", "size": 1000, "code": [], "layout": 3},
        "74": {"contents": [], "status": "wanted", "size": 1000, "code": [], "layout": 3}}}}}))
    files = nexus.Library.open(root).mods["7"]["files"]
    assert files["70"]["status"] == "wanted"
    # Full listings were once kept for every file; only the code names stay, and the count.
    assert files["71"]["contents"] == ["x/Mod.asi"] and files["71"]["listed"] == 3
    assert files["72"]["contents"] == [] and files["72"]["status"] == "no_code"
    # Downloaded and found empty: never fetched again.
    assert files["73"]["status"] == "no_code" and files["74"]["status"] == "no_code"


def test_nexus_a_corrupt_archive_does_not_stop_the_run(tmp_path):
    from cdal_tools import nexus
    good = _mod_zip()
    bad = bytearray(good)
    bad[good.index(b"40 53")] ^= 0xFF  # the .asi's bytes no longer match the zip's CRC
    fake = _FakeNexus(bytes(bad))
    fake.files[11] = [fake._file(111, "Other", "1.0", "MAIN", "mymod-1.1.zip")]
    fake.blobs["mymod-1.1.zip"] = good
    client = nexus.Client("secret", send=fake, interval=0, sleep=lambda s: None)
    lib = nexus.Library.open(tmp_path / "lib")
    run = nexus.Run()
    nexus.sync(client, lib, run)
    e = lib.mods["10"]["files"]["100"]
    assert e["status"] == "failed" and e["tries"] == 1 and "BadZipFile" in e["error"]
    assert "archive" not in e and not (tmp_path / "lib" / "mods" / "10-My-Mod").exists()
    assert lib.mods["11"]["files"]["111"]["status"] == "downloaded"  # the run went on
    assert any("BadZipFile" in p for p in run.problems)


def test_nexus_waits_for_the_next_hour(tmp_path):
    from datetime import datetime, timedelta, timezone
    from cdal_tools import nexus
    fake = _FakeNexus(_mod_zip())
    fake.hourly = 3
    fake.reset = (datetime.now(timezone.utc) + timedelta(minutes=20)).isoformat()
    waits = []

    def sleep(s):
        waits.append(s)
        fake.hourly = 500  # the hour turned over

    client = nexus.Client("secret", send=fake, interval=0, sleep=sleep, reserve_hourly=2)
    run = nexus.Run()
    nexus.sync(client, nexus.Library.open(tmp_path / "lib"), run)
    assert not run.stopped and run.downloaded == ["My Mod: My Mod 1.0"]
    assert len(waits) == 1 and 1100 < waits[0] < 1300

def _enroll_db(tmp_path: Path) -> Path:
    root = _tmp_db(tmp_path)
    (tmp_path / "docs").mkdir()  # catalog.write and mods.generated need docs/ beside db/
    cli.main(["--db", str(root), "lock"])
    # Build 1.0 has every value; 2.0 lost Test::Second.
    vals = {str(s[0]): {"value": "0x1000", "status": "resolved"} for s in fixture.SYMBOLS if s[6] is not None}
    for name, ts, drop in (("1.0", 1, None), ("2.0", 2, "5")):
        (root / "builds" / f"{name}.json").write_text(json.dumps(
            {"build": name, "pe_timestamp": f"0x{ts:08X}", "size_of_image": "0x3000",
             "values": {k: v for k, v in vals.items() if k != drop}}))
    return root


def test_enrolled_mod_status(tmp_path, capsys):
    from cdal_tools import mods
    root = _enroll_db(tmp_path)
    assert cli.main(["--db", str(root), "enroll", "--name", "Two Features", "--author", "someone",
                     "--feature", "Main=Test::Direct,Test::sGlobal", "--feature", "Extra=Test::Second"]) == 0
    assert cli.main(["--db", str(root), "enroll", "--name", "Needs Second", "--author", "someone",
                     "--feature", "Main=Test::Second", "--feature", "Other=Test::Direct",
                     "--feature", "Third=Test::vtable", "--core", "Main"]) == 0
    out = capsys.readouterr().out
    assert "1.0: keeps working" in out and "2.0: broken (Main misses Test::Second)" in out
    doc = json.loads((tmp_path / "docs" / "reference" / "mods.json").read_text(encoding="utf-8"))
    assert [b["build"] for b in doc["builds"]] == ["1.0", "2.0"]
    by = {m["key"]: m for m in doc["mods"]}
    assert by["two-features"]["builds"]["1.0"] == {"status": "ok", "off": []}
    # One of two features off is "partly"; a core feature off is "broken".
    assert by["two-features"]["builds"]["2.0"] == {"status": "partly",
                                                   "off": [{"feature": "Extra", "missing": ["Test::Second"]}]}
    assert by["needs-second"]["builds"]["2.0"]["status"] == "broken"
    md = (tmp_path / "docs" / "reference" / "mods.md").read_text(encoding="utf-8")
    assert "| Two Features | someone | 2 | ✅ | ⚠️ |" in md and "## Off on `2.0`" in md
    assert cli.main(["--db", str(root), "validate", "--check-generated", "--include", str(tmp_path)]) in (0, 1)
    db = sourcedb.load(root)
    lines = mods.report_lines(db, "2.0", set(db.builds[1].values))
    assert "On 2.0: 0 keep working, 1 partly (some features off), 1 broken." in lines[2]


def test_enrolled_mod_needs_a_mod_update_when_its_ids_changed_meaning(tmp_path):
    """A feature off only because the game changed what its IDs' code does, with new IDs that have values, comes back
    only with a mod update; mods.json, mods.md and the site say so and name the new IDs."""
    from cdal_tools import mods, site_hub
    root = _enroll_db(tmp_path)
    b2 = root / "builds" / "2.0.json"
    doc = json.loads(b2.read_text(encoding="utf-8"))
    doc["quarantined"] = {"5": "changed meaning on 2.0: now takes three arguments. Use Test::Direct_ViaCall (3)"}
    b2.write_text(json.dumps(doc))
    assert cli.main(["--db", str(root), "enroll", "--name", "Needs Second", "--author", "someone",
                     "--feature", "Main=Test::Second", "--feature", "Other=Test::Direct", "--core", "Main"]) == 0
    db = sourcedb.load(root)
    by_id = db.by_id()
    new = sourcedb.replacement(db.builds[1], by_id[5], by_id)
    assert new is not None and new.id == 3
    assert sourcedb.replacement(db.builds[0], by_id[5], by_id) is None  # it has a value there
    out = json.loads((tmp_path / "docs" / "reference" / "mods.json").read_text(encoding="utf-8"))
    st = {m["key"]: m for m in out["mods"]}["needs-second"]["builds"]["2.0"]
    assert st == {"status": "broken", "mod_update": True,
                  "off": [{"feature": "Main", "missing": ["Test::Second"],
                           "replaced_by": {"Test::Second": "Test::Direct_ViaCall"}}]}
    md = (tmp_path / "docs" / "reference" / "mods.md").read_text(encoding="utf-8")
    assert "| Needs Second | someone | 2 | ✅ | ❌ 🔧 |" in md
    assert "the mod must use `Test::Direct_ViaCall`" in md and "**Needs a mod update**" in md
    tone, label, hover = site_hub._mod_build_label({**st, "replaced": 1}, st["status"])
    assert (tone, label) == ("fail", "Needs a mod update")
    assert "behind 1 CDAL ID this mod needs" in hover and chr(0x2014) not in hover
    # Without a value for the new ID, a mod update alone can't help: no mark.
    del doc["values"]["3"]
    b2.write_text(json.dumps(doc))
    db = sourcedb.load(root)
    m = mods.load(db)[0]
    st = mods.status(m, db.builds[1].values.__contains__, db.by_name(), mods.replaced_on(db, db.builds[1]))
    assert "mod_update" not in st and "replaced_by" not in st["off"][0]


def test_enrolled_bsx_script_marks_unchecked_builds_in_mods_catalog(tmp_path):
    """BSX Lua scripts mark builds lacking bsx_checked with bsx_unchecked in mods.json and ⏳ in mods.md, while
    non-script ASI mods and builds carrying bsx_checked stay clear."""
    root = _enroll_db(tmp_path)
    b1_path = root / "builds" / "1.0.json"
    b1_doc = json.loads(b1_path.read_text(encoding="utf-8"))
    b1_doc["bsx_checked"] = "synthetic session"
    b1_path.write_text(json.dumps(b1_doc), encoding="utf-8")
    script_dir = tmp_path / "lua_mod"
    script_dir.mkdir()
    (script_dir / "script.json").write_text(json.dumps({
        "name": "Lua Script", "version": "1.0.0", "author": "someone",
        "lua_api": 1, "needs_ids": ["Test::Direct"], "needs_plugins": [], "packs": []
    }), encoding="utf-8")
    assert cli.main(["--db", str(root), "enroll", "--source", str(script_dir)]) == 0
    assert cli.main(["--db", str(root), "enroll", "--name", "ASI Mod", "--author", "someone",
                     "--feature", "Main=Test::Direct", "--core", "Main"]) == 0
    doc = json.loads((tmp_path / "docs" / "reference" / "mods.json").read_text(encoding="utf-8"))
    builds = {b["build"]: b for b in doc["builds"]}
    assert builds["1.0"]["bsx_checked"] is True and builds["2.0"]["bsx_checked"] is False
    by = {m["key"]: m for m in doc["mods"]}
    assert "bsx_unchecked" not in by["lua-script"]["builds"]["1.0"]
    assert by["lua-script"]["builds"]["2.0"] == {"status": "ok", "off": [], "bsx_unchecked": True}
    assert "bsx_unchecked" not in by["asi-mod"]["builds"]["1.0"]
    assert "bsx_unchecked" not in by["asi-mod"]["builds"]["2.0"]
    md = (tmp_path / "docs" / "reference" / "mods.md").read_text(encoding="utf-8")
    assert "| Lua Script | someone | 1 | ✅ | ✅ ⏳ |" in md
    assert "| ASI Mod | someone | 1 | ✅ | ✅ |" in md


def test_a_feature_listing_an_old_id_and_its_replacement_needs_either(tmp_path):
    """A mod that looks up both the old ID and the one that took over from it (as Crimson FastLoad does for 39/6322)
    works on the builds before the change and after it."""
    from cdal_tools import mods
    root = _enroll_db(tmp_path)
    b2 = root / "builds" / "2.0.json"
    doc = json.loads(b2.read_text(encoding="utf-8"))
    doc["quarantined"] = {"5": "changed meaning on 2.0: Use Test::Missing (6)"}
    doc["values"]["6"] = {"value": "0x1000", "status": "resolved"}
    b2.write_text(json.dumps(doc))
    assert cli.main(["--db", str(root), "enroll", "--name", "Both", "--author", "someone",
                     "--feature", "Main=Test::Second,Test::Missing,Test::Direct", "--core", "Main"]) == 0
    db = sourcedb.load(root)
    assert sourcedb.replaced_pairs(db) == {"Test::Second": ("Test::Missing",)}
    out = json.loads((tmp_path / "docs" / "reference" / "mods.json").read_text(encoding="utf-8"))
    builds = {m["key"]: m for m in out["mods"]}["both"]["builds"]
    assert builds["1.0"] == {"status": "ok", "off": []}  # 1.0 has Test::Second, not Test::Missing
    assert builds["2.0"] == {"status": "ok", "off": []}  # 2.0 has Test::Missing, not Test::Second
    # Without the pair, each build misses one of them.
    m = mods.load(db)[0]
    assert mods.status(m, db.builds[1].values.__contains__, db.by_name())["status"] == "broken"
    # Neither has a value: both are missing.
    del doc["values"]["6"]
    b2.write_text(json.dumps(doc))
    db = sourcedb.load(root)
    st = mods.status(m, db.builds[1].values.__contains__, db.by_name(), pairs=sourcedb.replaced_pairs(db))
    assert st["off"][0]["missing"] == ["Test::Second", "Test::Missing"]


def test_a_replacement_group_counts_only_when_all_of_it_is_listed_and_found(tmp_path):
    """334's replacement is 6324 used with 319, 5714 and 6326 ("Use X (id) with A (id), B (id) and C (id)"): a feature
    that lists 334 and the whole group works on builds with either side, and a group member missing on an old build
    is fine while the old ID has a value there."""
    from cdal_tools import mods
    root = _enroll_db(tmp_path)
    b2 = root / "builds" / "2.0.json"
    doc = json.loads(b2.read_text(encoding="utf-8"))
    doc["quarantined"] = {"5": "changed meaning on 2.0: Use Test::Missing (6) with Test::Ambiguous (8) and Test::sGlobal (1)"}
    doc["values"].update({"6": {"value": "0x1000", "status": "resolved"}, "8": {"value": "0x1000", "status": "resolved"}})
    b2.write_text(json.dumps(doc))
    db = sourcedb.load(root)
    pairs = sourcedb.replaced_pairs(db)
    assert pairs == {"Test::Second": ("Test::Missing", "Test::Ambiguous", "Test::sGlobal")}
    feat = [mods.Feature("Main", ["Test::Second", "Test::Missing", "Test::Ambiguous", "Test::sGlobal"], core=True)]
    m = mods.Mod("g", "Group", features=feat)
    for b in db.builds:  # 1.0 has 5 and 1, not 6 or 8; 2.0 has 6, 8 and 1, not 5
        assert mods.status(m, b.values.__contains__, db.by_name(), pairs=pairs)["status"] == "ok", b.build
    # Only part of the group listed: the old ID stays missing on 2.0.
    part = mods.Mod("p", "Part", features=[mods.Feature("Main", ["Test::Second", "Test::Missing"], core=True)])
    assert mods.status(part, db.builds[1].values.__contains__, db.by_name(), pairs=pairs)["off"][0]["missing"] == [
        "Test::Second"]
    # The new ID's reason-parsing still names only the main replacement.
    assert sourcedb.replacement(db.builds[1], db.by_id()[5], db.by_id()).name == "Test::Missing"


def test_scripts_get_the_cutscene_owner_path_for_334():
    """BSX Lua swaps a script's ClientActor::GetCutsceneHandle for the stage-reference path (bsx/lua/host.cpp), so the
    status counts 334 as there when all four IDs of that path are."""
    from cdal_tools import mods
    names = ["ClientActor::GetCutsceneHandle", *mods._CUTSCENE_OWNER_PATH]
    symbols = {n: sourcedb.Symbol(i + 1, n, "function", "f", False) for i, n in enumerate(names)}
    feats = [mods.Feature("Script", ["ClientActor::GetCutsceneHandle"], core=True)]
    script = mods.Mod("s", "S", script={"version": "1.0.0", "needs_plugins": [], "packs": []}, features=feats)
    asi = mods.Mod("a", "A", features=feats)
    path = {2, 3, 4, 5}
    assert mods.status(script, path.__contains__, symbols)["status"] == "ok"
    assert mods.status(asi, path.__contains__, symbols)["status"] == "broken"
    assert mods.status(script, {2, 3, 4}.__contains__, symbols)["status"] == "broken"
    host = (Path(__file__).resolve().parents[2] / "bsx" / "lua" / "host.cpp").read_text(encoding="utf-8")
    assert all(f'"{n}"' in host for n in mods._CUTSCENE_OWNER_PATH)  # the same list as kOwnerPath


def test_site_pack_note_says_the_status_counts_only_cdal_ids():
    from cdal_tools import site_hub
    assert site_hub._site_pack_note({"site_pack": None}) == ""
    note = site_hub._site_pack_note({"site_pack": {"sites": 6, "signed": 6}})
    assert "Also uses 6 addresses from its own site pack" in note and "counts only CDAL IDs" in note
    assert "addresses from its own site pack" in site_hub._site_pack_note({"site_pack": {"sites": None}})


def test_script_uses_definition_table_fallback_on_newer_builds():
    from cdal_tools import mods
    symbols = {
        "DefinitionTable::CachedRows": sourcedb.Symbol(1, "DefinitionTable::CachedRows", "offset", "o", False),
        "DefinitionRow::InternalName": sourcedb.Symbol(2, "DefinitionRow::InternalName", "offset", "o", False),
        "DefinitionTable::RowEntries": sourcedb.Symbol(3, "DefinitionTable::RowEntries", "offset", "o", False),
        "DefinitionEntry::Row": sourcedb.Symbol(4, "DefinitionEntry::Row", "offset", "o", False),
        "DefinitionEntry::InternalName": sourcedb.Symbol(5, "DefinitionEntry::InternalName", "offset", "o", False),
    }
    feats = [mods.Feature("Script", ["DefinitionTable::CachedRows", "DefinitionRow::InternalName"], core=True)]
    asi = mods.Mod("asi-def", "ASI Def", features=feats)
    script = mods.Mod("lua-def", "Lua Def", script={"version": "1.0.0", "needs_plugins": [], "packs": []}, features=feats)
    present_new = {3, 4, 5}.__contains__
    assert mods.status(asi, present_new, symbols)["status"] == "broken"
    assert mods.status(script, present_new, symbols)["status"] == "ok"


def test_enrolled_mods_skip_compat_pages_and_catalog_write_skips_unchanged(tmp_path):
    """Even when a db/compat record matches an enrolled mod, cdal gen and catalog.write() do not emit
    docs/reference/compat/ pages or compat links in docs/reference/mods.*, and catalog.write() skips unchanged files."""
    from cdal_tools import catalog, compat

    root = _enroll_db(tmp_path)
    assert cli.main(["--db", str(root), "enroll", "--name", "Two Features", "--author", "someone", "--nexus",
                     "https://www.nexusmods.com/crimsondesert/mods/77",
                     "--feature", "Main=Test::Direct,Test::sGlobal", "--feature", "Extra=Test::Second"]) == 0
    site = lambda rva, *ids: {"rva": rva, "how": "hook", "function": rva, "inside": None, "proposal": None,
                              "ids": [{"name": n, "kind": "function"} for n in ids]}
    (root / "compat").mkdir()
    (root / "compat" / "77-Two-Features.json").write_text(json.dumps(compat.public({
        "cdal_compat": 1, "nexus_id": 77, "name": "Two Features", "author": "someone", "downloads": 3,
        "nexus": "https://www.nexusmods.com/crimsondesert/mods/77", "files": [], "sites": [],
        "in_game": [{"build": "2.0", "date": "2026-10-28", "with": "Other Mod", "reached": "world",
                     "result": "kept running", "cdal": "abcdef012345",
                     "sites": [site("0x20", "Test::Direct"), site("0x30", "Test::vtable"), site("0x40")]}]})))
    assert cli.main(["--db", str(root), "gen", "--include", str(tmp_path)]) == 0
    docs = tmp_path / "docs" / "reference"
    assert not (docs / "compat").exists()
    m = json.loads((docs / "mods.json").read_text(encoding="utf-8"))["mods"][0]
    assert "page" not in m and "tested" not in m and "unlisted_ids" not in m
    md = (docs / "mods.md").read_text(encoding="utf-8")
    assert "compat/" not in md
    assert "| In game |" not in md and "## IDs an enrollment doesn't list" not in md
    db = sourcedb.load(root)
    assert catalog.write(db) == []
    assert not (docs / "compat").exists()
    assert cli.main(["--db", str(root), "validate", "--check-generated", "--include", str(tmp_path)]) == 0
    assert compat.reached({"result": "kept running for 3 minutes (main menu, no save loaded)"}) == "menu"
    assert compat.reached({"result": "the run failed"}) == ""


def test_mods_json_keeps_the_fields_the_discord_bot_reads(tmp_path):
    """docs/reference/mods.json is read by the Discord bot's mod status board (crimson-discord). New fields are fine;
    renaming or removing one of these needs the same change in the bot (docs/maintainers/MAINTAINING.md, Handling an enrollment)."""
    root = _enroll_db(tmp_path)
    assert cli.main(["--db", str(root), "enroll", "--name", "Bot Fields", "--author", "a", "--discord",
                     "123456789012345678", "--nexus", "https://www.nexusmods.com/crimsondesert/mods/5",
                     "--feature", "Main=Test::Second", "--core", "Main"]) == 0
    doc = json.loads((tmp_path / "docs" / "reference" / "mods.json").read_text(encoding="utf-8"))
    assert {"comment", "builds", "mods"} <= set(doc)
    assert {"build", "game_version", "steam_build_id", "pe_timestamp", "ids"} <= set(doc["builds"][0])
    assert {"found", "total", "lost"} <= set(doc["builds"][0]["ids"])
    m = doc["mods"][0]
    assert {"key", "name", "author", "nexus", "discord", "features", "builds"} <= set(m)
    assert {"name", "core", "ids"} <= set(m["features"][0])
    st = m["builds"]["2.0"]
    assert st["status"] in ("ok", "partly", "broken") and {"feature", "missing"} <= set(st["off"][0])


def test_mods_json_counts_ids_per_build(tmp_path):
    """Each build in mods.json says how many live IDs have a value, and how many the build before had that it lost."""
    root = _enroll_db(tmp_path)  # 1.0 has every value; 2.0 lost Test::Second
    assert cli.main(["--db", str(root), "enroll", "--name", "Counts", "--author", "a",
                     "--feature", "Main=Test::Second", "--core", "Main"]) == 0
    doc = json.loads((tmp_path / "docs" / "reference" / "mods.json").read_text(encoding="utf-8"))
    total = sum(1 for s in fixture.SYMBOLS)
    with_value = sum(1 for s in fixture.SYMBOLS if s[6] is not None)
    none = {"held": 0, "quarantined": 0, "changed_meaning": 0, "removed": 0, "not_found": 0}
    assert [(b["build"], b["ids"]) for b in doc["builds"]] == [
        ("1.0", {"found": with_value, "total": total, "gone": 0, "held": 0, "lost": 0, "lost_why": none}),
        ("2.0", {"found": with_value - 1, "total": total, "gone": 0, "held": 0, "lost": 1,
                 "lost_why": {**none, "not_found": 1}}),
    ]
    # A build file can record why: here Test::Second changed meaning on 2.0, so mods need a new ID.
    second = next(s[0] for s in fixture.SYMBOLS if s[1] == "Test::Second")
    path = root / "builds" / "2.0.json"
    build = json.loads(path.read_text(encoding="utf-8"))
    build["unavailable"] = {str(second): "changed-meaning"}
    path.write_text(json.dumps(build), encoding="utf-8")
    assert cli.main(["--db", str(root), "gen", "--include", str(tmp_path / "include")]) == 0
    doc = json.loads((tmp_path / "docs" / "reference" / "mods.json").read_text(encoding="utf-8"))
    assert doc["builds"][1]["ids"]["lost_why"] == {**none, "changed_meaning": 1}
    # A recorded reason takes the ID out of that build's own total, and only there.
    assert [(b["ids"]["total"], b["ids"]["gone"]) for b in doc["builds"]] == [(total, 0), (total - 1, 1)]
    ids = json.loads((tmp_path / "docs" / "reference" / "ids.json").read_text(encoding="utf-8"))
    assert next(i for i in ids["ids"] if i["id"] == second)["why_none"] == {"2.0": "changed-meaning"}
    assert "none: changed meaning" in (tmp_path / "docs" / "reference" / "ids.md").read_text(encoding="utf-8")
    # Only an active ID without a value can be listed, with a known reason.
    build["unavailable"] = {str(second): "lost"}
    path.write_text(json.dumps(build), encoding="utf-8")
    assert any("reason must be one of" in e for e in sourcedb.validate(sourcedb.load(root)))


def test_enroll_pack_coverage(tmp_path, pack_images, capsys):
    """--pack adds the site pack's numbers, and docs/reference/mods.md shows the share kept after an update."""
    pytest.importorskip("capstone")
    root = _enroll_db(tmp_path)
    spec = fixture.pack_spec()
    spec["sites"].append({"name": "Hint::Padding", "rva": "0x1E00", "kind": "code"})  # gets no pattern
    pack_root, ref, _ = _pack(tmp_path, spec, images=pack_images)
    assert cli.main(["--db", str(root), "enroll", "--name", "Packed", "--author", "a", "--feature",
                     "Main=Test::Direct", "--pack", str(pack_root)]) == 1
    assert "not signed yet" in capsys.readouterr().err
    assert cli.main(["pack", "sign", str(pack_root / "pack.json"), "--image", str(ref)]) == 1
    n = len(spec["sites"])
    assert cli.main(["--db", str(root), "enroll", "--name", "Packed", "--author", "a", "--feature",
                     "Main=Test::Direct,Test::sGlobal", "--pack", str(pack_root)]) == 0
    assert f"site pack: {n} addresses, {n - 1} with a pattern" in capsys.readouterr().out
    doc = json.loads((root / "mods" / "packed.json").read_text(encoding="utf-8"))
    assert doc["site_pack"] is True and doc["pack"] == {"sites": n, "signed": n - 1}
    assert cli.main(["--db", str(root), "enroll", "--name", "Plain", "--author", "a",
                     "--feature", "Main=Test::Direct", "--site-pack"]) == 0
    md = (tmp_path / "docs" / "reference" / "mods.md").read_text(encoding="utf-8")
    kept = 100 * (2 + n - 1) // (2 + n)
    assert f"| Packed | 2 | {n} | {n - 1} | 1 | {kept}% |" in md
    assert "| Plain | 1 | yes | ? | ? | ? |" in md
    doc["pack"]["signed"] = n + 1
    (root / "mods" / "packed.json").write_text(json.dumps(doc))
    assert cli.main(["--db", str(root), "validate"]) == 1
    assert "pack must be" in capsys.readouterr().err


def test_enroll_rejects_bad_input(tmp_path, capsys):
    root = _enroll_db(tmp_path)
    assert cli.main(["--db", str(root), "enroll", "--name", "Bad *Name*", "--author", "a",
                     "--feature", "X=Test::Nope", "--discord", "someone#1234"]) == 1
    err = capsys.readouterr().err
    assert "name has" in err and "no ID is called 'Test::Nope'" in err and "Discord user ID" in err
    assert not (root / "mods").exists()
    (root / "mods").mkdir()
    (root / "mods" / "x.json").write_text(json.dumps({"name": "X", "author": "a", "pings": 1,
                                                      "features": [{"name": "F", "ids": ["Test::Direct"]}]}))
    assert cli.main(["--db", str(root), "validate"]) == 1
    assert "unknown field pings" in capsys.readouterr().err


def test_enroll_reads_require_calls(tmp_path, capsys):
    root = _enroll_db(tmp_path)
    src = tmp_path / "mod" / "src"
    src.mkdir(parents=True)
    (src / "main.cpp").write_text(
        "namespace ids = cdal::ids;\n"
        "void a() {\n    // Stat tweaks\n    if (!cdal::require({ids::Test::Direct, cdal::ids::Test::sGlobal}, &m)) return;\n}\n"
        "void b() {\n    if (!cdal::require({ids::Test::Second}, &m)) return;\n"
        "    pack.require({cdal::packs::my_mod::Test::Direct}, &m);\n}\n"
        "static cdal::Pack pack{\"my-mod\"};\n")
    (src / "plugin.c").write_text("static const uint32_t ids[] = { CDAL_ID_Test_vtable, CDAL_ID_Test_Direct };\n")
    vendor = tmp_path / "mod" / "vendor"
    vendor.mkdir()
    (vendor / "lib.cpp").write_text("cdal::require({ids::Test::Global_Field});\n")
    capsys.readouterr()
    assert cli.main(["--db", str(root), "enroll", "--name", "Scanned", "--author", "a",
                     "--source", str(tmp_path / "mod"), "--print"]) == 0
    doc = json.loads(capsys.readouterr().out)
    assert doc["site_pack"] is True
    assert [(f["name"], f["ids"]) for f in doc["features"]] == [
        ("Stat tweaks", ["Test::Direct", "Test::sGlobal"]),
        ("src/main.cpp:7", ["Test::Second"]),
        ("src/plugin.c:1", ["Test::vtable", "Test::Direct"]),
    ]


def test_enroll_reads_studio_port_requires_and_skips_its_files(tmp_path, capsys):
    # A mod set up by CDAL Studio's "Set it up for me" names each feature in cdal_port::require("Name", {...}),
    # and Studio's own plan files next to it name IDs without being the mod's code.
    root = _enroll_db(tmp_path)
    mod = tmp_path / "mod"
    (mod / "src").mkdir(parents=True)
    (mod / "src" / "features.cpp").write_text(
        "void a() {\n    if (!cdal_port::require(\"Half damage\", {ids::Test::Direct})) return;\n}\n"
        "void b() {\n    if (!cdal_port::require(\"Follow\",\n        {ids::Test::Second, ids::Test::sGlobal})) return;\n}\n")
    (mod / "cdal-port-features.cpp").write_text("cdal::require({ids::Test::vtable}, &m);\n")
    capsys.readouterr()
    assert cli.main(["--db", str(root), "enroll", "--name", "Ported", "--author", "a",
                     "--source", str(mod), "--print"]) == 0
    doc = json.loads(capsys.readouterr().out)
    assert [(f["name"], f["ids"]) for f in doc["features"]] == [
        ("Half damage", ["Test::Direct"]),
        ("Follow", ["Test::Second", "Test::sGlobal"]),
    ]


def test_enroll_names_features_by_their_cdal_feature_declaration(tmp_path, capsys):
    # cdal::Feature x{owner, "Name"} names the feature whose x.require({...}) it calls, even from another file,
    # and wins over a comment above the call.
    root = _enroll_db(tmp_path)
    mod = tmp_path / "mod"
    mod.mkdir()
    (mod / "features.h").write_text("static cdal::Feature g_travel{kOwner, \"Fast travel\"};\n")
    (mod / "main.cpp").write_text(
        "void a() {\n    // not this comment\n    if (!g_travel.require({ids::Test::Direct})) return;\n}\n"
        "void b() {\n    cdal::Feature hud(\"My Mod\", \"HUD\");\n    hud.require({ids::Test::Second});\n}\n")
    capsys.readouterr()
    assert cli.main(["--db", str(root), "enroll", "--name", "Featured", "--author", "a",
                     "--source", str(mod), "--print"]) == 0
    doc = json.loads(capsys.readouterr().out)
    assert [(f["name"], f["ids"]) for f in doc["features"]] == [("Fast travel", ["Test::Direct"]), ("HUD", ["Test::Second"])]


def test_resolve_report_lists_enrolled_mods(tmp_path, fixture_exe):
    root = _enroll_db(tmp_path)
    cli.main(["--db", str(root), "enroll", "--name", "Uses Missing", "--author", "a", "--feature", "F=Test::Missing"])
    report = tmp_path / "report.md"
    assert cli.main(["--db", str(root), "resolve", str(fixture_exe), "--build", "3.0", "--report", str(report)]) == 0
    text = report.read_text(encoding="utf-8")
    assert "### Enrolled mods" in text and "On 3.0: 0 keep working, 0 partly (some features off), 1 broken." in text
    assert "- ❌ Uses Missing: F (no value for `Test::Missing`)" in text
    doc = json.loads((tmp_path / "docs" / "reference" / "mods.json").read_text(encoding="utf-8"))
    assert doc["mods"][0]["builds"]["3.0"]["status"] == "broken"


def test_nexus_a_locked_folder_does_not_stop_the_run(tmp_path, monkeypatch):
    import shutil
    from cdal_tools import nexus
    folder = tmp_path / "mods" / "1-x" / "10-1"
    (folder / "files").mkdir(parents=True)
    (folder / "files" / "a.json").write_text("{}")
    real, calls = shutil.rmtree, []

    def locked_once(path, *a, **k):
        calls.append(path)
        if len(calls) == 1:
            raise PermissionError(5, "Access is denied")
        real(path, *a, **k)
    monkeypatch.setattr(shutil, "rmtree", locked_once)
    assert nexus._remove_folder(folder, sleep=lambda s: None) and not folder.parent.exists() and len(calls) == 2
    # Still locked after every try: left for a later tidy(), no error.
    (folder / "files").mkdir(parents=True)
    monkeypatch.setattr(shutil, "rmtree", lambda *a, **k: (_ for _ in ()).throw(PermissionError(5, "denied")))
    assert not nexus._remove_folder(folder, sleep=lambda s: None) and folder.exists()

def test_suggest_repairs_broken_ids(tmp_path, pack_images, capsys):
    pytest.importorskip("capstone")
    old_img = fixture.build_pack_image(False)
    ref, new = pack_images

    def hexs(b):
        return " ".join(f"{x:02X}" for x in b)

    # Signatures written too tightly: rel32 operands that move are kept, so they only match the old build.
    load_global = hexs(old_img[0x1100:0x1110])
    syms = [
        (1, "Repair::LoadGlobal", "function", load_global, []),
        (2, "Repair::sGlobal", "data", "48 8B 05 ?? ?? ?? ?? " + load_global[21:], ["rip 3 7"]),
        (3, "Repair::Changed_call", "code", hexs(old_img[0x1400:0x1411]), ["add 0xc"]),
        (4, "Repair::Gone", "function", hexs(old_img[0x1500:0x150D]), []),
        (5, "Repair::Field30", "offset", "48 8B 05 ?? ?? ?? ?? " + load_global[21:], ["read u8 10"]),
        (6, "Repair::Direct", "function", "40 53 48 83 EC 20 8B D9", []),
        (7, "Repair::Virt::vftable", "vtable", hexs(old_img[0x1B00:0x1B0A]), ["rip 3 7"]),
    ]
    db = tmp_path / "db"
    (db / "symbols").mkdir(parents=True)
    (db / "builds").mkdir()
    (db / "symbols" / "repair.json").write_text(json.dumps({"symbols": [
        {"id": i, "name": n, "kind": k, "signatures": [{"pattern": p, "ops": o}]} for i, n, k, p, o in syms]}))
    (db / "ids.lock.json").write_text(json.dumps({"ids": {str(i): {"name": n, "kind": k} for i, n, k, *_ in syms}}))
    old_values = {1: 0x1100, 2: 0x2040, 3: 0x140C, 4: 0x1500, 5: 0x30, 6: 0x1200, 7: fixture.PACK_VTABLE[0]}
    for build, ts, values in (("fixture-1.0", fixture.TIMESTAMP, old_values),
                              ("fixture-2.0", fixture.PACK_NEW_TIMESTAMP, {6: 0x1240})):
        (db / "builds" / f"{build}.json").write_text(json.dumps({
            "build": build, "pe_timestamp": hex(ts), "size_of_image": hex(fixture.SIZE_OF_IMAGE),
            "values": {str(k): {"value": hex(v), "status": "resolved"} for k, v in values.items()}}))

    out, js = tmp_path / "suggest.md", tmp_path / "suggest.json"
    assert cli.main(["--db", str(db), "suggest", str(new), "--previous-image", str(ref), "-o", str(out),
                     "--json", str(js)]) == 0
    assert "5/6 with a suggested signature" in capsys.readouterr().out
    got = {s["id"]: s for s in json.loads(js.read_text())}
    assert sorted(got) == [1, 2, 3, 4, 5, 7]  # 6 still resolves, so it isn't broken
    assert (got[1]["status"], got[1]["value"]) == ("same-code", 0x1180)
    assert (got[2]["status"], got[2]["value"]) == ("found", 0x2080)
    assert (got[3]["status"], got[3]["value"]) == ("code-changed", 0x148C)
    assert (got[4]["status"], got[4]["value"], got[4]["pattern"]) == ("not-found", None, "")
    assert (got[5]["status"], got[5]["value"]) == ("same-code", 0x30)
    # the vtable of the same class (RTTI), by the function matcher before the bytes
    assert (got[7]["status"], got[7]["value"], got[7]["how"]) == ("matched", fixture.PACK_VTABLE[1], "match")
    img = pe.load_image(new)
    for sid in (1, 2, 3, 5, 7):
        r = resolve_signature(img, got[sid]["pattern"], parse_ops(got[sid]["ops"]))
        assert r.ok and r.value == got[sid]["value"]
    text = out.read_text()
    assert text.startswith("### Repair suggestions") and "**4** `Repair::Gone` (function, `0x1500` in fixture-1.0): not found." in text
    assert '"source": "cdal suggest, fixture-2.0"' in text


def test_compat_shared_functions_and_lab_runs(tmp_path):
    from cdal_tools import compat
    site = lambda rva, fn=None, ids=(): {"rva": rva, "how": "pattern", "function": fn, "inside": None,
                                         "ids": [{"name": n, "kind": "function"} for n in ids], "proposal": None}
    a = {"key": "1-A", "name": "A", "downloads": 5, "sites": [site("0x10", ids=["Stats::Apply"]), site("0x99", "0x90")],
         "in_game": []}
    b = {"key": "2-B", "name": "B", "downloads": 9, "sites": [site("0x10", ids=["Stats::Apply"])],
         "in_game": [{"sites": [site("0x95", "0x90")]}]}  # found only in game, same function as A's 0x99
    c = {"key": "3-C", "name": "C", "downloads": 1, "sites": [site("0x500", "0x500")], "in_game": []}
    shared = compat.shared_functions([a, b, c])
    assert [m["key"] for m in shared["Stats::Apply"]] == ["1-A", "2-B"] and len(shared) == 1
    # The same from the public records, which no longer hold addresses
    assert {k: [m["key"] for m in v] for k, v in compat.shared_functions([dict(compat.public(x), key=x["key"])
                                                                         for x in (a, b, c)]).items()} == \
        {"Stats::Apply": ["1-A", "2-B"]}
    # A lab run: run.json from the harness, request.json from the collector beside it.
    run = tmp_path / "lab" / "1-100" / "run.json"
    run.parent.mkdir(parents=True)
    run.write_text(json.dumps({"build": "b1", "date": "2026-10-28", "result": "reached the main menu"}))
    (run.parent / "request.json").write_text(json.dumps({"sites": [
        {"rva": "0x20", "how": "hook", "covered": [], "inside": None, "function": "0x20", "proposal": None},
        {"rva": "0x30", "how": "pattern", "covered": [], "inside": None, "function": None, "proposal": None}]}))
    r = compat.lab_run(run)
    assert r["result"] == "reached the main menu" and [s["rva"] for s in r["sites"]] == ["0x20"]
    # In a group run, a mod gets only the hooks that lead into its own files.
    group = tmp_path / "lab" / "1-100-with-2" / "run.json"
    group.parent.mkdir(parents=True)
    group.write_text("\ufeff" + json.dumps({"build": "b1", "result": "kept running", "with": "B", "files": ["A.asi"]}), encoding="utf-8")
    (group.parent / "request.json").write_text(json.dumps({"sites": [
        {"rva": "0x20", "how": "hook", "mod": "A.asi", "covered": [], "inside": None, "function": None, "proposal": None},
        {"rva": "0x40", "how": "hook", "mod": "B.asi", "covered": [], "inside": None, "function": None, "proposal": None}]}))
    r = compat.lab_run(group)
    assert r["with"] == "B" and [s["rva"] for s in r["sites"]] == ["0x20"]
    # A mod's message box, answered by the lab: on the page under the run, and the run counts as partly
    box = tmp_path / "lab" / "3-300" / "run.json"
    box.parent.mkdir(parents=True)
    box.write_text(json.dumps({"build": "b1", "date": "2026-10-28", "result": "kept running: 30 s in the world",
                               "dialogs": [{"title": "Patch Status", "text": "Axiom: Patch failed.", "at": "x"}]}))
    r = compat.lab_run(box)
    assert compat.outcome(r) == "partly" and r["dialogs"][0]["title"] == "Patch Status"
    page = compat.mod_md({"key": "3-C", "name": "C", "author": "c", "nexus": "u", "files": [], "sites": [],
                          "in_game": [r]}, {})
    assert "showed a message box: **Patch Status**: Axiom: Patch failed." in page


def test_compat_public_pattern_counts_and_validation(tmp_path):
    from cdal_tools import compat
    root = _enroll_db(tmp_path)
    db = sourcedb.load(root)
    doc = {"nexus_id": 99, "name": "Patterns", "author": "Author", "sites": [], "in_game": [],
           "scan": {"build": "2.0", "patterns": 30, "not_found": 26, "private": "not exported"}}
    record = compat.public(doc)
    assert record["pattern_counts"] == {"total": 30, "not_found": 26}
    assert "scan" not in record
    path = root / "compat" / "99-Patterns.json"
    path.parent.mkdir(exist_ok=True)
    for counts in ({"total": 30, "not_found": -1}, {"total": 30, "not_found": 31},
                   {"total": True, "not_found": 0}, {"total": 30}, "unknown"):
        record["pattern_counts"] = counts
        path.write_text(json.dumps(record))
        assert any("pattern_counts" in error for error in compat.validate(db))
    del doc["scan"]["not_found"]
    assert "pattern_counts" not in compat.public(doc)
    record.pop("pattern_counts")
    path.write_text(json.dumps(record))
    assert not compat.validate(db)  # Older public records remain valid, but cannot turn green.
    record.update(key="99-Patterns", addresses={"total": 1, "with_id": 0},
                  pattern_counts={"total": 1, "not_found": 0})
    page = compat.mod_md(record, {})
    assert "Byte patterns found on 2.0: 1 of 1" in page
    assert "The scan found no game addresses" not in page


def test_compat_pattern_history_requires_every_current_file_on_that_build(tmp_path, monkeypatch):
    from types import SimpleNamespace
    from cdal_tools import compat
    monkeypatch.setattr(compat, "_texts", lambda *args: {})
    db = sourcedb.load(_enroll_db(tmp_path / "source"))
    (tmp_path / "request.json").write_text(json.dumps({"sites": []}))
    files = {str(fid): {"status": "downloaded", "category": "MAIN", "name": "A", "version": "1",
                       "scan": {"build": "2.0", "file": "request.json", "patterns": 2, "unmatched": 0}}
             for fid in (1, 2)}
    previous = tmp_path / "scans" / "1.0"
    previous.mkdir(parents=True)
    request = {"build": "1.0", "sites": [{"detail": "private byte pattern"}], "unmatched_patterns": []}
    first, second = previous / "99-1.json", previous / "99-2.json"
    first.write_text(json.dumps(request))
    def exported():
        return compat.public(compat.from_library(SimpleNamespace(root=tmp_path), "99", {"files": files},
                                                list(files.items()), db))
    assert "pattern_history" not in exported()  # Only one of the two current files has an older scan.
    second.write_text(json.dumps(request | {"unmatched_patterns": [{"detail": "private byte pattern"}]}))
    record = exported()
    assert record["pattern_history"] == {"1.0": {"total": 3, "not_found": 1}}
    assert "private byte pattern" not in json.dumps(record)
    record["key"] = "99-Patterns"
    assert "same current files on 1.0: 2 of 3" in compat.mod_md(record, {})
    second.write_text(json.dumps(request | {"build": "2.0"}))
    assert "pattern_history" not in exported()  # A folder name cannot substitute for the scan's build.
    second.write_text(json.dumps({"build": "1.0", "sites": []}))
    assert "pattern_history" not in exported()  # Missing unmatched counts cannot imply zero misses.
    second.write_text("{broken")
    assert "pattern_history" not in exported()
    second.write_text(json.dumps(request))
    files["3"] = {"status": "wanted", "category": "MAIN"}
    record = compat.public(compat.from_library(SimpleNamespace(root=tmp_path), "99", {"files": files},
                                              list(files.items())[:2], db))
    assert "pattern_history" not in record  # Do not revive history while the current files are incomplete.
    path = db.root / "compat" / "99-Patterns.json"
    path.parent.mkdir(exist_ok=True)
    for invalid in ([], {"1.0": {"total": 2}}, {"1.0": {"total": 2, "not_found": 3}}):
        path.write_text(json.dumps(record | {"pattern_history": invalid}))
        assert any("pattern_history" in error for error in compat.validate(db))


def test_compat_pattern_counts_require_complete_same_build_files(tmp_path, monkeypatch):
    from types import SimpleNamespace
    from cdal_tools import compat
    monkeypatch.setattr(compat, "_texts", lambda *args: {})
    (tmp_path / "request.json").write_text(json.dumps({"sites": []}))
    def entry(build):
        return {"status": "downloaded", "category": "MAIN", "name": "A", "version": "1",
                "scan": {"build": build, "file": "request.json", "patterns": 2, "unmatched": 0}}
    files = {"1": entry("2.0"), "2": entry("2.0")}
    def exported():
        return compat.public(compat.from_library(SimpleNamespace(root=tmp_path), "99", {"files": files},
                                                [(fid, e) for fid, e in files.items() if e["status"] == "downloaded"]))
    assert exported()["pattern_counts"] == {"total": 4, "not_found": 0}
    files["2"]["scan"]["build"] = "1.0"
    assert exported()["scan_build"] is None and "pattern_counts" not in exported()
    files["2"] = entry("2.0")
    del files["2"]["scan"]
    assert "pattern_counts" not in exported()
    files["2"]["status"] = "wanted"
    assert "pattern_counts" not in exported()


def test_compat_marks_mods_not_updated_for_the_build():
    from cdal_tools import compat
    box = {"title": "OpenStorageAnywhere - unsupported game version", "text": "It could not start. The addresses no longer match."}
    said = {"scan": {"build": "b2", "patterns": 4, "not_found": 1},
            "in_game": [{"build": "b2", "result": "kept running", "dialogs": [box]}]}
    o = compat.outdated(said)
    assert o["build"] == "b2" and "unsupported game version: It could not start." in o["why"]
    missing = {"scan": {"build": "b2", "patterns": 3, "not_found": 3}, "in_game": []}
    assert compat.outdated(missing) == {"build": "b2", "why": "none of its 3 byte patterns finds its place in b2, and no run saw it hook the game"}
    assert compat.outdated({"scan": {"build": "b2", "patterns": 3, "not_found": 1}, "in_game": []}) is None
    hooked = {"scan": {"build": "b2", "patterns": 3, "not_found": 3}, "in_game": [{"sites": [{"rva": "0x10"}]}]}
    assert compat.outdated(hooked) is None  # its patterns miss, but in game it placed its hooks
    # What happened on an older build says nothing about this one
    old = {"scan": {"build": "b2", "patterns": 3, "not_found": 3},
           "in_game": [{"build": "b1", "sites": [{"rva": "0x10"}]}]}
    assert compat.outdated(old)["build"] == "b2"
    old_box = {"scan": {"build": "b2", "patterns": 4, "not_found": 1}, "in_game": [{"build": "b1", "dialogs": [box]}]}
    assert compat.outdated(old_box) is None
    # In a run of several mods, a box counts only for the mod it names
    run = {"with": "Other", "dialogs": [box]}
    compat._own_dialogs(run, {"some other mod"})
    assert "dialogs" not in run
    run = {"with": "Other", "dialogs": [box]}
    compat._own_dialogs(run, {"openstorageanywhere"})
    assert run["dialogs"] == [box]
    # On the overview: ⏸ in the matrix, counted apart, neither a problem nor a pass
    m = {"key": "9-X", "name": "X", "author": "x", "nexus": "u", "downloads": 1, "files": [], "sites": [],
         "in_game": [{"build": "b2", "date": "2026-10-28", "result": "the game crashed", "with": ""}],
         "outdated": {"build": "b2", "why": "none of its 3 byte patterns finds its place in b2"}}
    page = compat.overview_md([m], {})
    assert "| [X](9-X.md) | ⏸ not updated |" in page and "**1** aren't updated" in page and "**0** went wrong" in page
    assert "**Not updated for b2:** none of its 3 byte patterns" in compat.mod_md(m, {})


def test_compat_group_failures_count_only_against_the_mod_they_name():
    from cdal_tools import compat
    solo = {"date": "2026-10-28", "started": "1", "with": "Crimson FastLoad (installed, x)", "result": "kept running: 30 s"}
    big = {"date": "2026-10-28", "started": "2", "with": "B, C, Crimson FastLoad (installed, x)", "group": [1, 2, 3],
           "result": "never reached the world: FastLoad switched itself off", "files": ["A.asi"]}
    m = {"in_game": [solo, big]}
    t = compat.tested(m)
    assert t["outcome"] == "ok" and t["result"] == "kept running: 30 s"  # the group failure isn't A's
    assert compat.tested({"in_game": [big]})["outcome"] == "none"    # only failed groups: no verdict
    named = dict(big, result="crashed: A.asi", started="3")
    assert compat.tested({"in_game": [solo, named]})["outcome"] == "problem"  # a crash in its own file is its own
    boxed = dict(big, result="kept running", dialogs=[{"title": "A", "text": "Patch failed."}], started="4")
    assert compat.tested({"in_game": [solo, boxed]})["outcome"] == "partly"
    aborted = dict(solo, result="the lab failed: FastLoad not loaded", started="5")
    assert compat.tested({"in_game": [solo, aborted]})["outcome"] == "ok"  # the lab's own failure is no one's


def test_compat_overview_sums_up_testing(tmp_path):
    """The overview starts with what has been tested, and lists each run of several mods once."""
    from cdal_tools import compat
    run = lambda **kw: {"build": "b1", "date": "2026-10-28", "sites": [], **kw}
    a = {"key": "1-A", "name": "A", "author": "x", "nexus_id": 1, "downloads": 9, "sites": [], "in_game": [
        run(result="kept running for 3 minutes (main menu, no save loaded)", started="2026-10-28T08:00:00"),
        run(result="kept running for 3 minutes in the world (save loaded), but 6 features switched themselves off",
            reached="world", **{"with": "B"}, group=[1, 2], started="2026-10-28T10:00:00", cdal="abc"),
        run(result="kept running in the world", reached="world", **{"with": "B, without cdal.dll"}, group=[1, 2],
            started="2026-10-28T11:00:00")]}
    b = {"key": "2-B", "name": "B", "author": "x", "nexus_id": 2, "downloads": 5, "sites": [], "in_game": [
        run(result="kept running for 3 minutes in the world (save loaded): works", reached="world",
            **{"with": "A"}, group=[1, 2], started="2026-10-28T10:00:00", cdal="abc")]}
    c = {"key": "3-C", "name": "C", "author": "x", "nexus_id": 3, "downloads": 1, "sites": [], "in_game": []}
    assert compat.tested(a)["outcome"] == "ok" and compat.tested(a)["reached"] == "world"  # newest run, by time
    assert compat.outcome({"result": "crashed: A.asi"}) == "problem"
    assert compat.outcome({"result": "test crash, expected (CDAL.CrashTest.asi)"}) == "ok"
    assert compat.outcome({"result": "kept running", "froze": True}) == "problem"
    # Hang and exit notes (cdal.dll's watchdog and exit notes) name a mod the way a crash note does
    for text in ("hung: A.asi on the stuck thread (waiting)", "closed by: A.asi (it called ExitProcess)"):
        assert compat.outcome({"result": text}) == "problem"
        assert compat.counts_against({"result": text, "group": [1, 2], "files": ["A.asi"]})
        assert not compat.counts_against({"result": text, "group": [1, 2], "files": ["B.asi"]})
    md = compat.overview_md([a, b, c], {}, 0)
    assert "- **2 of 3** mods have run in the game; **1** haven't yet." in md and "- **2** reached the world" in md
    assert "- **2** runs put mods" in md and "1 of them with cdal.dll set aside" in md
    assert "- **0** went wrong on their last run" in md
    matrix = md.split("## Tested mods")[1].split("\n## ")[0]
    assert "| [A](1-A.md) | ✅ | ✅ | – | 2 | ✅ |" in matrix and "| [C](3-C.md) | – | | | | |" in matrix
    groups = md.split("## Mods run together")[1].split("\n## ")[0]
    # Two runs of A and B: with cdal.dll (recorded on both pages, listed once) and with it set aside.
    assert groups.count("[A](1-A.md)") == 2 and groups.count("| installed (abc) |") == 1
    assert groups.count("| set aside |") == 1
    assert "A: kept running for 3 minutes in the world (save loaded), but 6 features" in groups
    # The group comes from the lab folder's name.
    p = tmp_path / "lab" / "1-100-with-2-3" / "run.json"
    p.parent.mkdir(parents=True)
    p.write_text(json.dumps({"result": "ok", "with": "B, C", "started": "2026-10-28T10:00:00"}))
    assert compat.lab_run(p)["group"] == [1, 2, 3] and compat.lab_run(p)["started"] == "2026-10-28T10:00:00"


def test_compat_comparison_runs_never_decide_the_mark(tmp_path):
    """A run with cdal.dll or FastLoad set aside (mod-lab -NoCdal / -NoFastLoad writes "counts": false) shows on the
    mod's page but leaves its last-run mark to the mod's normal runs, even when it is the newest."""
    from cdal_tools import compat
    lab = tmp_path / "lab"
    normal = lab / "1-100" / "run.json"
    control = lab / "1-100-nofastload-nocdal" / "run.json"
    for p in (normal, control):
        p.parent.mkdir(parents=True)
    normal.write_text(json.dumps({"build": "b", "date": "2026-11-08", "started": "2026-11-08T04:00:00", "files": ["A.asi"],
                                  "with": "Crimson FastLoad (installed, x)", "reached": "menu",
                                  "result": "never reached the world in 5 minutes: the save hadn't loaded"}))
    control.write_text(json.dumps({"build": "b", "date": "2026-11-08", "started": "2026-11-08T05:00:00", "files": ["A.asi"],
                                   "with": "without cdal.dll", "reached": "menu", "counts": False,
                                   "result": "kept running, but the world wasn't confirmed (main menu only)"}))
    runs = [compat.lab_run(normal), compat.lab_run(control)]
    assert "counts" not in runs[0] and runs[1]["counts"] is False
    t = compat.tested({"in_game": runs})
    assert t["outcome"] == "problem" and t["result"].startswith("never reached the world in 5 minutes") and t["runs"] == 2
    published = compat.public({"nexus_id": 1, "name": "A", "author": "x", "nexus": "", "in_game": runs})
    assert [r["counts"] for r in published["in_game"]] == [True, False]
    # A run of the mod alone with neither FastLoad nor cdal.dll is no run of mods together.
    assert compat._alone(runs[1]) and compat._alone(runs[0]) and not compat._alone({"with": "B, without cdal.dll"})
    m = {"key": "1-A", "name": "A", "author": "x", "nexus_id": 1, "downloads": 1, "sites": [], "in_game": runs}
    assert compat._groups([m]) == []


def test_compat_hotkeys():
    from cdal_tools import compat
    keys = compat.hotkeys({
        "MyMod.ini": "[Keys]\nToggleMenuKey = F7\nHotkey=Ctrl+Shift+K\nOverlayVK=0x2D\nApiKey=abc\nKeepFrames=F1\n",
        "Readme.txt": "Press INSERT to open the menu. Hold E to interact. Default: Ctrl+F2.\nUse F to sprint.",
        "cfg.json": '{"menu_hotkey": "F10", "keys": {"toggle": "Num 5"}}'})
    assert [(h["key"], h["setting"]) for h in keys] == [
        ("F7", "ToggleMenuKey"), ("CTRL+SHIFT+K", "Hotkey"), ("INSERT", "OverlayVK"), ("CTRL+F2", ""),
        ("F10", "menu_hotkey"), ("NUMPAD5", "toggle")]
    a = {"key": "1-A", "name": "A", "downloads": 5, "hotkeys": [{"key": "F7", "setting": "", "file": "x"}]}
    b = {"key": "2-B", "name": "B", "downloads": 9, "hotkeys": [{"key": "F7", "setting": "Menu", "file": "y"}]}
    page = compat.mod_md({**a, "author": "x", "nexus": "u", "files": [], "sites": [],
                          "in_game": [{"build": "b", "reached": "world", "result": "kept running",
                                       "menus": [{"mod": "A", "key": "F7", "shown": True}]}]}, {})
    assert "| the world |" in page and "menu on `F7` shown" in page and "## Hotkeys" not in page


def test_nexus_a_file_nexus_holds_only_part_of_is_not_retried(tmp_path):
    from cdal_tools import nexus
    fake = _FakeNexus(_mod_zip())
    fake.files[10][0]["size_in_bytes"] = len(_mod_zip()) + 5 * 1024 * 1024  # the server lost a 5 MiB block
    client = nexus.Client("secret", send=fake, interval=0, sleep=lambda s: None)
    lib = nexus.Library.open(tmp_path / "lib")
    run = nexus.Run()
    nexus.sync(client, lib, run)
    e = lib.mods["10"]["files"]["100"]
    assert e["status"] == "unavailable" and "incomplete on Nexus" in e["error"] and "archive" not in e
    assert any("incomplete on Nexus" in p for p in run.problems)


def _audit_db(tmp_path, syms, old_values, new_values):
    db = tmp_path / "db"
    (db / "symbols").mkdir(parents=True)
    (db / "builds").mkdir()
    (db / "symbols" / "audit.json").write_text(json.dumps({"symbols": [
        {"id": i, "name": n, "kind": k, "signatures": [{"pattern": "0F 0B 0F 0B 0F 0B"}]} for i, n, k in syms]}))
    (db / "ids.lock.json").write_text(json.dumps({"ids": {str(i): {"name": n, "kind": k} for i, n, k in syms}}))
    for build, ts, values in (("fixture-1.0", fixture.TIMESTAMP, old_values),
                              ("fixture-2.0", fixture.PACK_NEW_TIMESTAMP, new_values)):
        (db / "builds" / f"{build}.json").write_text(json.dumps({
            "build": build, "pe_timestamp": hex(ts), "size_of_image": hex(fixture.SIZE_OF_IMAGE),
            "values": {str(k): {"value": hex(v), "status": "resolved"} for k, v in values.items()}}))
    return db


def _with_security(raw: bytes, dll_chars: int, cet: int | None) -> bytes:
    img = bytearray(raw)
    opt = struct.unpack_from("<I", img, 0x3C)[0] + 24
    struct.pack_into("<H", img, opt + 70, dll_chars)
    if cet is not None:
        # One IMAGE_DEBUG_DIRECTORY of type 20 (EX_DLLCHARACTERISTICS) whose data is the flags.
        struct.pack_into("<IIHHIIII", img, 0x2F00, 0, 0, 0, 0, 20, 4, 0x2F40, 0x2F40)
        struct.pack_into("<I", img, 0x2F40, cet)
        struct.pack_into("<II", img, opt + 112 + 6 * 8, 0x2F00, 28)
    return bytes(img)


def test_audit_compares_moved_values_with_the_previous_build(tmp_path, capsys):
    pytest.importorskip("capstone")
    from cdal_tools import audit
    f = {k: v for k, v in fixture.PACK_FUNCTIONS.items()}
    syms = [(1, "Audit::LoadGlobal", "function"), (2, "Audit::Changed_call", "code"), (3, "Audit::sGlobal", "data"),
            (4, "Audit::Virt::vftable", "vtable"), (5, "Audit::Field30", "offset"), (6, "Audit::Field_Moved", "offset"),
            (7, "Audit::sEmptyRow", "data"), (8, "Audit::Direct", "function"), (9, "Audit::sNew", "data"),
            (10, "Audit::CallsDirect_call", "code"), (11, "Audit::CallsDirect_inside", "code")]
    old_values = {1: f["LoadGlobal"][0], 2: f["Changed"][0] + 12, 3: fixture.PACK_GLOBAL[0],
                  4: fixture.PACK_VTABLE[0], 5: 0x30, 6: 0x30, 7: fixture.PACK_COUNTER[0], 8: f["Direct"][0],
                  10: f["CallsDirect"][0] + 7, 11: f["CallsDirect"][0] + 8}
    new_values = {1: f["LoadGlobal"][1], 2: f["Changed"][1] + 12, 3: fixture.PACK_GLOBAL[1],
                  4: fixture.PACK_VTABLE[1], 5: 0x30, 6: 0x38,
                  7: f["LoadGlobal"][1] + 4,          # a data ID that resolved into code, like 96 on 1.0.0.3424
                  8: f["Direct"][1] + 6,              # inside the function, not its start
                  9: f["CallsDirect"][1] + 2,         # a new data ID, in code
                  10: f["CallsDirect"][1] + 8,        # inside the call instruction
                  11: f["CallsDirect"][1] + 8}        # inside it on both builds: listed, not a finding
    db = _audit_db(tmp_path, syms, old_values, new_values)
    ref, new = tmp_path / "ref.exe", tmp_path / "new.exe"
    ref.write_bytes(_with_security(fixture.build_pack_image(False), 0x0160, 0x1))
    new.write_bytes(_with_security(fixture.build_pack_image(True), 0x4160, None))
    out, js = tmp_path / "audit.md", tmp_path / "audit.json"
    args = ["--db", str(db), "audit", str(new), "--previous-image", str(ref), "-o", str(out), "--json", str(js),
            "--no-signature-checks"]
    assert cli.main(args) == 0
    assert cli.main(args + ["--strict"]) == 1
    res = json.loads(js.read_text())
    why = {x["id"]: x["why"] for x in res["findings"]}
    assert sorted(why) == [6, 7, 8, 9, 10]
    # A changed function around a value that still lands in the same kind of place is listed, not a blocker.
    assert [(x["id"], x["notes"]) for x in res["changed_code"]] == [
        (2, ["the function's code changed (masked body differs)", "function size 0x19 -> 0x1A"])]
    assert why[6] == ["value: 0x30 -> 0x38"]
    assert why[7] == ["now in an executable section", "now lands inside a function"]
    assert why[8] == ["no longer the start of a function"]
    assert why[9] == ["a data ID in an executable section (.text)", "a data ID inside a function"]
    assert why[10] == ["no instruction starts here any more"]
    assert (res["checked"], res["same"], res["compared"]) == (11, 5, True)
    assert res["inside_instruction"] == [11]
    assert res["security_changes"] == ["CFG: off -> on", "CET: on -> off"]
    assert res["blockers"] == 7
    text = out.read_text()
    assert text.startswith("### Value audit") and "| 7 | `Audit::sEmptyRow` | data |" in text
    assert "**Inside an instruction.**" in text and "| 11 | `Audit::CallsDirect_inside` |" in text
    # PF-040. A sentence-initial notice covers stable operand sites only. Moving into an
    # instruction on the new build must still produce a finding even with that notice.
    marked = sourcedb.load(db)
    for sid in (10, 11):
        marked.by_id()[sid].description = "Inside an instruction on purpose: operand byte."
    checked = audit.audit(marked, {i: new_values[i] for i in (10, 11)}, pe.load_image(new),
                          marked.builds[0], pe.load_image(ref), log=lambda _: None)
    assert checked.inside_instruction == []
    assert [f.id for f in checked.findings] == [10]
    assert "**The exe's security flags changed** since fixture-1.0: CFG: off -> on; CET: on -> off." in text

    # The protector renames sections on every build: a new name alone is no finding.
    renamed = bytearray(new.read_bytes())
    sh = struct.unpack_from("<I", renamed, 0x3C)[0] + 24 + 0xF0
    renamed[sh : sh + 8] = b".impdata"
    new.write_bytes(bytes(renamed))
    assert cli.main(args) == 0
    assert sorted(x["id"] for x in json.loads(js.read_text())["findings"]) == [6, 7, 8, 9, 10]

    # Without the previous build's image only where values land is checked, and that alone blocks.
    res = audit.audit(sourcedb.load(db), {3: fixture.PACK_GLOBAL[1], 7: f["LoadGlobal"][1] + 4},
                      pe.load_image(new), sourcedb.load(db).builds[0], None, log=lambda _: None)
    assert (res.compared, [x.id for x in res.findings], res.blockers) == (False, [7], 2)


def test_audit_security_flags():
    from cdal_tools import audit
    img = pe.map_image(_with_security(fixture.build_image(), 0x4160, 0x3))
    assert audit.security_flags(img) == {"ASLR": True, "high-entropy ASLR": True, "DEP": True, "CFG": True,
                                         "CET": True, "CET strict mode": True}
    assert audit.security_flags(pe.map_image(fixture.build_image()))["CET"] is None


def test_resolve_refuses_values_in_the_wrong_kind_of_place(tmp_path, fixture_exe, capsys):
    db = _tmp_db(tmp_path)
    extra = {"symbols": [
        # The bytes of Test::sGlobal's loader: a data ID that resolves to them lands in code.
        {"id": 20, "name": "Test::InCode", "kind": "data", "signatures": [{"pattern": "48 8B 05 ?? ?? ?? ?? 48 8B 48 30 C3"}]},
        # Test::sGlobal's own signature: a function ID that resolves to it lands in the data section.
        {"id": 21, "name": "Test::InData", "kind": "function",
         "signatures": [{"pattern": "48 8B 05 ?? ?? ?? ?? 48 8B 48 30 C3", "ops": ["rip 3 7"]}]},
    ]}
    (db / "symbols" / "extra.json").write_text(json.dumps(extra))
    cli.main(["--db", str(db), "lock"])
    img = fixture_exe
    assert cli.main(["--db", str(db), "resolve", str(img), "--build", "fixture-1.0"]) == 0
    out = capsys.readouterr().out
    assert "0x1100 a data ID that lands in code, inside the function at 0x1100" in out
    assert "0x2040 lands outside the code sections (.data)" in out
    values = json.loads((db / "builds" / "fixture-1.0.json").read_text())["values"]
    assert "20" not in values and "21" not in values


def test_nexus_inventory_kinds_popularity_and_top(tmp_path, fixture_exe):
    from cdal_tools import nexus
    root = _tmp_db(tmp_path)
    cli.main(["--db", str(root), "lock"])
    img = fixture_exe
    cli.main(["--db", str(root), "resolve", str(img), "--build", "fixture-1.0"])
    db = sourcedb.load(root)
    lib = nexus.Library.open(tmp_path / "lib")

    def mod(mid, downloads, files, **kw):
        m = lib.mod(mid)
        m.update(name=f"Mod {mid}", author="A", downloads=downloads, endorsements=downloads // 10,
                 updated="2026-10-30T00:00:00Z", url=f"https://www.nexusmods.com/crimsondesert/mods/{mid}", **kw)
        m["files"] = {str(i): {"name": f"File {i}", "version": "1", **e} for i, e in enumerate(files)}

    asi = {"status": "downloaded", "code": [{"path": "x/Mod.asi", "loader": False}], "category": "MAIN",
           "uploaded": "2099-01-01T00:00:00Z", "version": "2",
           "scan": {"build": "fixture-1.0", "file": "scans/x.json", "patterns": 4, "unmatched": 1, "ids": [3], "new": []}}
    old = {"status": "downloaded", "code": [{"path": "x/Old.asi", "loader": False}], "category": "OLD_VERSION",
           "uploaded": "2000-01-01T00:00:00Z", "version": "1"}
    mod(1, 50, [asi, old])
    mod(2, 900, [{"status": "downloaded", "code": [{"path": "dinput8.dll", "loader": True}], "category": "MAIN",
                  "uploaded": "2000-01-01T00:00:00Z"}])
    mod(3, 5000, [{"status": "not_game", "contents": ["dxgi.dll", "ReShade.ini"], "category": "MAIN"}])
    mod(4, 7000, [{"status": "not_game", "code": [{"path": "dxgi.dll", "loader": True}], "injector": "optiscaler"}])
    mod(5, 10, [{"status": "no_code", "contents": [], "listed": 3}])
    mod(6, 20, [{"status": "wanted", "file_name": "table.CT", "contents": []}])
    mod(7, 30, [{"status": "not_game", "contents": ["Tool/ModManager.dll", "Tool/ModManager.exe"]}])
    mod(8, 40, [{"status": "not_game", "contents": ["shader.addon64"]}])
    lib.data["scanned_build"] = "fixture-1.0"

    kinds = {r["id"]: r["kind"] for r in nexus.inventory(lib, db)}
    assert kinds == {1: "asi", 2: "loader_dll", 3: "reshade", 4: "optiscaler", 5: "data_only", 6: "cheat_table",
                     7: "other_dll", 8: "reshade_addon"}
    rows = nexus.inventory(lib, db)
    assert [r["id"] for r in rows] == [4, 3, 2, 1, 8, 7, 6, 5]  # most-downloaded first
    one = next(r for r in rows if r["id"] == 1)
    assert one["game_loads"] and one["newest_code_upload"].startswith("2099") and one["after_build"] == "fixture-1.0"
    assert one["current_versions"] == ["2"]  # the old version isn't a current file
    assert one["scan"]["result"] == "partly" and one["scan"]["found"] == 3 and one["scan"]["ids"] == [3]
    assert next(r for r in rows if r["id"] == 2)["after_build"] == ""  # uploaded before every known build
    assert nexus.top_mods(lib, 2) == {"2", "1"}  # game code and tables only, by downloads
    assert nexus.scan_result({"patterns": 2, "unmatched": 2}) == "broken"
    assert nexus.scan_result({"patterns": 0}) == "no patterns"

    nexus.write_reports(lib, db, nexus.Run(), None)
    text = (lib.root / "INVENTORY.md").read_text()
    assert text.index("[Mod 2]") < text.index("[Mod 1]") and "| 1 | [Mod 2]" in text
    assert "| [Mod 4](https://www.nexusmods.com/crimsondesert/mods/4) | A | optiscaler | 7,000 |" in text
    data = json.loads((lib.root / "inventory.json").read_text())
    assert data["kinds"]["asi"] == 1 and data["mods"][0]["id"] == 4 and data["builds"][0]["build"] == "fixture-1.0"


def test_nexus_kind_with_unread_files_and_own_loader_dlls(tmp_path):
    from cdal_tools import nexus
    m = {"files": {"1": {"status": "downloaded", "code": [{"path": "a/x.addon64", "loader": False}]},
                   "2": {"status": "unlisted", "contents": [], "file_name": "big.zip"}}}
    assert nexus.mod_kind(m) == "reshade_addon"  # the unread file doesn't hide the known code
    m["files"]["1"] = {"status": "no_code", "contents": [], "listed": 4}
    assert nexus.mod_kind(m) == "unknown"  # ... but it may hold code a data-only file doesn't

    root = tmp_path / "lib"
    (root / "m").mkdir(parents=True)
    (root / "m" / "dinput8.dll").write_bytes(b"MZ" + "Ultimate ASI Loader".encode("utf-16-le"))
    (root / "m" / "version.dll").write_bytes(b"MZ own code 48 8B 05")
    (root / "m" / "dxgi.dll").write_bytes(b"MZ" + "crosire's ReShade".encode("utf-16-le"))
    ual, own, reshade = ({"path": f"m/{n}", "loader": True} for n in ("dinput8.dll", "version.dll", "dxgi.dll"))
    assert not nexus.own_loader_code(root, ual) and nexus.own_loader_code(root, own)
    assert not nexus.own_loader_code(root, reshade)
    assert own["own"] is True and ual["own"] is False  # remembered in the index entry
    assert nexus.own_loader_code(root, {"path": "m/x.asi", "loader": False})
    assert not nexus.own_loader_code(root, {"path": "m/missing.dll", "loader": True})


def test_nexus_patch_report_compares_inventories(tmp_path, capsys):
    from cdal_tools import nexus

    def row(mid, downloads, build, result, patterns=4, found=4, kind="asi", ids=()):
        return {"id": mid, "name": f"Mod {mid}", "url": f"https://www.nexusmods.com/crimsondesert/mods/{mid}",
                "kind": kind, "downloads": downloads,
                "scan": {"build": build, "result": result, "patterns": patterns, "found": found, "ids": list(ids)}}
    before = {"scanned_build": "1.0.0.3460", "mods": [
        row(1, 900, "1.0.0.3460", "works", ids=[10, 11]), row(2, 800, "1.0.0.3460", "partly", found=2),
        row(3, 700, "1.0.0.3460", "broken", found=0), row(4, 600, "1.0.0.3460", "works")]}
    after = {"scanned_build": "1.0.0.3462", "mods": [
        row(1, 900, "1.0.0.3462", "broken", found=0, ids=[10, 11]), row(2, 800, "1.0.0.3462", "partly", found=2),
        row(3, 700, "1.0.0.3462", "works"), row(4, 600, "1.0.0.3460", "works"),  # not rescanned yet
        row(5, 500, "1.0.0.3462", "works"), row(6, 400, "1.0.0.3462", "works", kind="reshade_addon"),
        row(7, 300, "1.0.0.3462", "no patterns")]}
    rep = nexus.patch_report(before, after)
    assert [m["id"] for m in rep["mods"]] == [1, 2, 3, 5]
    assert [m["change"] for m in rep["mods"]] == ["worse", "same", "better", "new"]
    assert rep["totals"] == {"checked": 4, "works": 2, "partly": 1, "broken": 1, "worse": 1, "better": 1}
    assert rep["mods"][0]["found_before"] == "4/4" and rep["mods"][0]["found_after"] == "0/4"
    assert nexus.patch_report(before, after, top=2)["totals"]["checked"] == 2

    text = nexus.patch_report_markdown(rep)
    worse = text.split("### Got worse with this patch")[1].split("###")[0]
    assert "[Mod 1](https://www.nexusmods.com/crimsondesert/mods/1) | 900 | works (4/4) | broken | 0/4 | 2 |" in worse
    assert "Mod 2" in text.split("### Still broken or partly on 1.0.0.3462")[1].split("###")[0]
    assert "Mod 3" in text.split("### Got better")[1]
    assert "**1 got worse**" in text

    (tmp_path / "before.json").write_text(json.dumps(before), encoding="utf-8")
    (tmp_path / "after.json").write_text(json.dumps(after), encoding="utf-8")
    assert cli.main(["nexus", "patch-report", str(tmp_path / "before.json"), str(tmp_path / "after.json"),
                     "-o", str(tmp_path / "r.md"), "--json", str(tmp_path / "r.json")]) == 0
    assert json.loads((tmp_path / "r.json").read_text(encoding="utf-8"))["totals"]["worse"] == 1
    assert (tmp_path / "r.md").read_text(encoding="utf-8") == text
    assert nexus.patch_report_markdown(nexus.patch_report(before, {"scanned_build": "x", "mods": []})).endswith(
        "No mod with code was scanned on x yet.\n")

    # The public part for the Discord bot: totals and the mods that got worse, without opted-out mods.
    from cdal_tools import compat
    db = tmp_path / "db"
    db.mkdir()
    (db / compat.OPT_OUT_FILE).write_text(json.dumps({"mods": [], "authors": []}), encoding="utf-8")
    pub = compat.public_patch(rep, type("DB", (), {"root": str(db)})())
    assert pub == {"cdal_nexus_patch": 1, "build": "1.0.0.3462", "before": "1.0.0.3460",
                   "totals": {"checked": 4, "works": 2, "partly": 1, "broken": 1, "worse": 1, "better": 1},
                   "worse": [{"id": 1, "name": "Mod 1", "url": "https://www.nexusmods.com/crimsondesert/mods/1",
                              "before": "works", "after": "broken"}]}
    (db / compat.OPT_OUT_FILE).write_text(json.dumps({"mods": [{"nexus_id": 1}], "authors": []}), encoding="utf-8")
    pub = compat.public_patch(rep, type("DB", (), {"root": str(db)})())
    assert pub["worse"] == [] and pub["totals"]["checked"] == 3, "an opted-out mod is left out entirely"


def test_nexus_lean_library_keeps_only_current_game_code(tmp_path):
    from cdal_tools import nexus
    lib = nexus.Library.open(tmp_path / "lib")
    m = lib.mod(5)
    m["name"] = "Some Mod"

    def add(fid, version, category, names, uploaded, status="downloaded"):
        e = m["files"][fid] = {"file_id": int(fid), "name": "f", "version": version, "category": category,
                               "uploaded": uploaded, "status": status, "contents": names}
        if status == "downloaded":
            folder = nexus._file_folder(lib, 5, fid)
            folder.mkdir(parents=True)
            for n in names:
                (folder / n).write_bytes(b"x")
            e["code"] = [{"path": (folder / n).relative_to(lib.root).as_posix(), "sha256": "0"} for n in names]
        return e
    add("1", "1.0", "OLD_VERSION", ["Mod.asi"], "2026-01-01T00:00:00Z")
    add("2", "2.0", "MAIN", ["Mod.asi"], "2026-02-01T00:00:00Z", status="wanted")
    add("3", "2.0", "OPTIONAL", ["Mod.CT"], "2026-02-01T00:00:00Z")
    add("4", "2.0", "OPTIONAL", ["dinput8.dll"], "2026-02-01T00:00:00Z", status="wanted")
    add("5", "", "MAIN", [], "2026-02-02T00:00:00Z", status="wanted")  # contents unknown: looked inside first
    assert nexus.lean_files(m) == {"2", "4", "5"}

    assert nexus.prune(lib) == 0, "only a lean library prunes"
    lib.data["lean"] = True
    assert nexus.prune(lib) == 1, "the table goes; the old .asi stays until a current one is downloaded"
    assert m["files"]["3"]["status"] == "pruned" and not nexus._file_folder(lib, 5, "3").exists()
    assert m["files"]["1"]["status"] == "downloaded"
    m["files"]["2"]["status"] = "downloaded"
    m["files"]["2"]["code"] = []
    assert nexus.prune(lib) == 1
    assert m["files"]["1"]["status"] == "pruned" and "code" not in m["files"]["1"]
    assert not nexus._file_folder(lib, 5, "1").exists()

    archived = {"files": {"7": {"category": "ARCHIVED", "uploaded": "2026-01-01", "contents": ["a.asi"]},
                          "8": {"category": "ARCHIVED", "uploaded": "2026-03-01", "contents": ["a.asi"]}}}
    assert nexus.lean_files(archived) == {"8"}, "all archived: the newest counts as current"

    # A skipped author's mods (the maintainer's own) go entirely, current files included.
    m["author"] = "SomeAuthor"
    assert m["files"]["2"]["status"] == "downloaded"
    lib.data["skip_authors"] = ["someauthor"]
    assert nexus.prune(lib) == 1
    assert m["files"]["2"]["status"] == "pruned"
    assert nexus.by_author(m, lib.data["skip_authors"])


def test_excluded_authors_are_scrubbed_from_other_records(tmp_path):
    from cdal_tools import compat
    names = {compat._norm("Gone Mega Menu Enhanced"), compat._norm("Quiet Helper")}
    run = {"build": "1", "group": [1, 4, 7, 9, 3768], "with": "Gone Mega Menu, Kept Mod, Quiet Helper, Crimson FastLoad",
           "menus": [{"mod": "Gone Mega Menu", "key": "F7"}, {"mod": "Kept Mod", "key": "F8"}],
           "dialogs": [{"title": "Quiet Helper", "text": "hi"}],
           "notes": "with FastLoad abc (its hooks aren't this mod's) Gone Mega Menu: menu key F7 is shared with "
                    "another loaded mod, not pressed Kept Mod: menu key F8 is shared with another loaded mod, not "
                    "pressed the mod showed: Quiet Helper by GoneAuthor: started the mod showed: Kept: fine"}
    clash = {"build": "1", "group": [1, 7, 3768], "with": "Gone Mega Menu", "notes": "Gone Mega Menu hooks it first"}
    rec = compat.scrub_record({"nexus_id": 1, "author": "Kept - GoneAuthor", "in_game": [run, clash]},
                              names, {7, 9}, ["GoneAuthor"])
    assert rec["author"] == "Kept" and len(rec["in_game"]) == 1, "a clash test with an excluded mod goes"
    r = rec["in_game"][0]
    assert r["group"] == [1, 4, 3768] and r["with"] == "Kept Mod, Crimson FastLoad"
    assert r["menus"] == [{"mod": "Kept Mod", "key": "F8"}] and "dialogs" not in r
    assert "Gone" not in r["notes"] and "Quiet" not in r["notes"] and "Kept Mod: menu key F8" in r["notes"]
    assert r["notes"].startswith("with FastLoad abc") and "the mod showed: Kept: fine" in r["notes"]
    assert compat.strip_credit("Someone - GoneAuthor", ["goneauthor"]) == "Someone"
    assert compat.strip_credit("Someone", ["goneauthor"]) == "Someone"


def test_excluded_author_is_pruned_and_never_scanned(tmp_path):
    from cdal_tools import compat, nexus
    from cdal_tools.sourcedb import load as load_db
    root = tmp_path / "db"
    (root / "symbols").mkdir(parents=True)
    (root / "compat").mkdir()
    (root / "compat-opt-out.json").write_text(json.dumps({"cdal_compat_opt_out": 1, "mods": [], "authors": [
        {"name": "GoneAuthor", "asked": "2026-11-19", "scrub": True}, {"name": "PagesOnly", "asked": "2026-11-19"}]}))
    assert compat.excluded_authors(root) == ["GoneAuthor"]
    lib = nexus.Library.open(tmp_path / "lib")
    lib.excluded = compat.excluded_authors(root)
    m = lib.mod(5)
    m.update({"name": "Gone", "uploader": "goneauthor", "files": {"1": {"status": "downloaded", "code": [], "version": "1",
                                                                         "scan": {"build": "x"}}}})
    for rel in ("lab/5-1-with-6/run.json", "compat/5-Gone.json", "scans/b/5-1.json", "lab/6-1/run.json"):
        (lib.root / rel).parent.mkdir(parents=True, exist_ok=True)
        (lib.root / rel).write_text("{}")
    nexus._file_folder(lib, 5, "1").mkdir(parents=True)
    assert nexus.prune(lib) >= 3
    assert m["files"]["1"]["status"] == "pruned" and "scan" not in m["files"]["1"]
    assert not (lib.root / "lab" / "5-1-with-6").exists() and not (lib.root / "compat" / "5-Gone.json").exists()
    assert not (lib.root / "scans" / "b" / "5-1.json").exists() and (lib.root / "lab" / "6-1" / "run.json").exists()
    assert "excluded" not in json.loads((lib.root / "index.json").read_text()), "never saved in the library"
    # Nothing in db/compat or db/symbols may name them.
    (root / "symbols" / "a.json").write_text(json.dumps({"symbols": [{"id": 1, "name": "Unclassified::GoneAuthorSiteA", "kind": "code"}]}))
    errors = compat._validate_excluded(load_db(root))
    assert len(errors) == 1 and "excluded by request" in errors[0]


def test_nexus_desktop_programs_are_desktop_tools(tmp_path):
    from cdal_tools import nexus

    class Client:
        def get(self, path, missing_ok=False):
            return {"files": [{"file_id": 7, "name": "Manager", "file_name": "Manager-1.zip", "version": "9.9",
                               "category_name": "MAIN", "uploaded_timestamp": 1777000000, "size_in_bytes": 1000,
                               "content_preview_link": "https://preview/7"}]}

        def fetch(self, link):
            return json.dumps({"children": [{"type": "directory", "name": "CD Mod Manager", "children": [
                {"type": "file", "name": "CD Mod Manager.exe", "path": "CD Mod Manager/CD Mod Manager.exe"}]}]})
    lib = nexus.Library.open(tmp_path / "lib")
    nexus.check_mod(Client(), lib, 113, nexus.Run())
    e = lib.mods["113"]["files"]["7"]
    assert e["status"] == "no_code" and e["programs"] == ["CD Mod Manager/CD Mod Manager.exe"]
    lib.mods["113"]["files"]["8"] = {"status": "no_code", "listed": 2, "contents": [], "programs": [], "kinds": nexus.KINDS,
                                     "category": "MISCELLANEOUS"}
    assert nexus.file_kind(e) == "desktop_tool" and nexus.file_kind(lib.mods["113"]["files"]["8"]) == "data_only"
    assert nexus.mod_kind(lib.mods["113"]) == "desktop_tool", "a program wins over guides without code"

    # A library from before: short current listings filed as data only are read again once.
    e.pop("programs")
    lib.mods["113"]["files"]["9"] = {"status": "no_code", "listed": 40, "contents": [], "category": "MAIN",
                                     "kinds": nexus.KINDS}
    lib.save()
    again = nexus.Library.open(tmp_path / "lib")
    files = again.mods["113"]["files"]
    assert files["7"].get("recheck") is True and "checked" not in again.mods["113"]
    assert not files["9"].get("recheck"), "a big listing is a data mod: not read again"
    assert not files["8"].get("recheck"), "already looked at"


def test_compat_export_keeps_records_a_smaller_library_cannot_rebuild(tmp_path):
    from cdal_tools import compat, nexus
    db = tmp_path / "db"
    (db / "compat").mkdir(parents=True)
    (db / compat.OPT_OUT_FILE).write_text(json.dumps({"mods": [{"nexus_id": 4}], "authors": []}), encoding="utf-8")
    run = {"build": "1.0.0.2976", "date": "2026-10-28", "started": "10:00", "reached": "world", "result": "works"}
    for mid, name in ((1, "Table-Only"), (2, "Pruned"), (3, "Gone-From-Nexus"), (4, "Opted-Out")):
        (db / "compat" / f"{mid}-{name}.json").write_text(json.dumps({"cdal_compat": 2, "nexus_id": mid, "name": name,
                                                                      "in_game": [run]}), encoding="utf-8")
    lib = nexus.Library.open(tmp_path / "lib")
    for mid in ("1", "2", "4"):
        lib.mod(int(mid))["name"] = f"mod {mid}"
    lib.mods["2"]["files"]["9"] = {"status": "pruned", "category": "OLD_VERSION"}
    written, removed = compat.export(lib, type("DB", (), {"root": str(db)})(), nexus.current_files)
    left = sorted(p.name for p in (db / "compat").glob("*.json"))
    assert left == ["1-Table-Only.json", "2-Pruned.json", "3-Gone-From-Nexus.json"], left
    assert (written, removed) == (3, 1), "only the opt-out goes"
    assert json.loads((db / "compat" / "2-Pruned.json").read_text(encoding="utf-8"))["in_game"] == [run]


def test_compat_export_nexus_dates_without_changing_scan_or_lab(tmp_path):
    from cdal_tools import compat, nexus
    db = sourcedb.load(_enroll_db(tmp_path))
    lib = nexus.Library.open(tmp_path / "lib")
    m = lib.mod(10)
    m.update(name="Date example", updated="2026-11-01T14:00:00+02:00", checked="2026-11-02T00:00:00Z",
             main_file_uploaded="2026-10-01T00:00:00Z")
    m["pending"] = {"updated": "2026-11-30T00:00:00Z"}  # Not committed by the collector yet.
    scan = lib.root / "scan.json"
    scan.write_text(json.dumps({"sites": []}), encoding="utf-8")
    m["files"] = {
        "1": {"name": "First", "version": "1", "status": "downloaded", "category": "MAIN",
              "uploaded": "2026-10-01T00:00:00Z", "contents": ["private.asi"],
              "scan": {"file": "scan.json", "build": "2.0"}},
        "2": {"status": "wanted", "contents": ["new-private.asi"], "uploaded": "2026-10-31T00:00:00Z"},
        "3": {"status": "no_code", "uploaded": "2026-11-01T00:00:00Z"},
        "4": {"contents": ["invalid.asi"], "uploaded": "not a date <script>"},
        "5": {"contents": ["unknown.asi"], "uploaded": "1970-01-01T00:00:00Z"},
    }
    assert compat.export(lib, db, nexus.current_files) == (1, 0)
    path = next((db.root / "compat").glob("*.json"))
    record = json.loads(path.read_text(encoding="utf-8"))
    dates = {"nexus_updated": "2026-11-01T12:00:00Z", "newest_code_upload": "2026-10-31T00:00:00Z",
             "newest_main_file_upload": "2026-10-01T00:00:00Z",
             "nexus_checked": "2026-11-02T00:00:00Z"}
    assert {k: record[k] for k in dates} == dates
    assert record["ids"] == [] and "private.asi" not in json.dumps(record)
    assert "<script>" not in json.dumps(record) and "pending" not in record
    full = json.loads(next((lib.root / "compat").glob("*.json")).read_text(encoding="utf-8"))
    assert {k: full[k] for k in dates} == dates
    # A smaller or older library can still rebuild the scan, but must not erase or roll dates back.
    m["files"] = {"1": m["files"]["1"]}
    m.update(updated="2026-10-01T00:00:00Z", checked="")
    assert compat.export(lib, db, nexus.current_files) == (1, 0)
    assert json.loads(path.read_text(encoding="utf-8")) == record
    # A lean library without a current scan can refresh metadata while preserving all scan/lab fields.
    m["files"]["1"].pop("scan")
    m["updated"] = "2026-11-04T00:00:00Z"
    record["in_game"] = [{"build": "2.0", "date": "2026-11-03", "result": "works"}]
    path.write_text(json.dumps(record), encoding="utf-8")
    assert compat.export(lib, db, nexus.current_files) == (1, 0)
    assert json.loads(path.read_text(encoding="utf-8")) == {**record, "nexus_updated": m["updated"]}
    # Current Main files can move back to an older upload, or disappear. Use the newer check,
    # not the maximum upload across archived/optional files or the previous snapshot.
    m.update(main_file_uploaded="2026-09-01T00:00:00Z", checked="2026-11-05T00:00:00Z")
    compat.export(lib, db, nexus.current_files)
    fresh = json.loads(path.read_text(encoding="utf-8"))
    assert fresh["newest_main_file_upload"] == "2026-09-01T00:00:00Z"
    m.update(main_file_uploaded="2026-10-01T00:00:00Z", checked="2026-11-01T00:00:00Z")
    compat.export(lib, db, nexus.current_files)
    assert json.loads(path.read_text(encoding="utf-8")) == fresh
    m.update(main_file_uploaded="", checked="2026-11-06T00:00:00Z")
    compat.export(lib, db, nexus.current_files)
    assert not json.loads(path.read_text(encoding="utf-8")).get("newest_main_file_upload")
    (db.root / compat.OPT_OUT_FILE).write_text(json.dumps({"mods": [{"nexus_id": 10}]}), encoding="utf-8")
    assert compat.export(lib, db, nexus.current_files) == (0, 1) and not path.exists()


def test_compat_public_dates_reject_unknown_and_invalid_values():
    from cdal_tools import compat
    for invalid in (None, 123, "", "1970-01-01T00:00:00Z", "0001-01-01", "2026-02-30", "2026-11-01<script>"):
        assert compat.public_date(invalid) == ""
        assert "nexus_updated" not in compat.public({"nexus_updated": invalid})
    assert compat.public_date("2026-11-01") == "2026-11-01"
    assert compat.public_date("2026-11-01T23:00:00.123-02:00") == "2026-11-02T01:00:00Z"


def test_nexus_main_file_upload_ignores_optional_archived_and_invalid_dates():
    from cdal_tools import nexus
    files = {"files": [
        {"category_name": "MAIN", "uploaded_timestamp": 1794435329},
        {"category_name": "MAIN", "uploaded_timestamp": 1794348929},
        {"category_name": "OPTIONAL", "uploaded_timestamp": 1894435329},
        {"category_name": "OLD_VERSION", "uploaded_timestamp": 1894435329},
        {"category_name": "ARCHIVED", "uploaded_timestamp": 1894435329},
        *({"category_name": "MAIN", "uploaded_timestamp": value}
          for value in (None, 0, -1, True, "invalid", float("inf"), float("nan"))),
    ]}
    assert nexus.main_file_uploaded(files) == "2026-11-11T22:15:29Z"
    assert nexus.main_file_uploaded({"files": files["files"][2:]}) == ""


def test_fix_page_links_follows_a_mod_renamed_on_nexus(tmp_path):
    from cdal_tools import compat
    pages = tmp_path / "docs" / "reference" / "compat"
    pages.mkdir(parents=True)
    for name in ("3398-Bullet-time-mod.md", "5-Kept.md", "7-Twin-A.md", "7-Twin-B.md"):
        (pages / name).write_text("page\n", encoding="utf-8")
    recipes = tmp_path / "bsx" / "lua" / "recipes"
    recipes.mkdir(parents=True)
    text = ("| [Renamed](../../../docs/reference/compat/3398-Bullet-time-mod-BETA.md) |\r\n"
            "[kept](../../../docs/reference/compat/5-Kept.md) [ambiguous](../../../docs/reference/compat/7-Old.md)\r\n"
            "[unknown](../../../docs/reference/compat/9-Gone.md#top)\r\n")
    (recipes / "r6.md").write_bytes(text.encode("utf-8"))
    (pages / "README.md").write_text("[self](3398-Bullet-time-mod-BETA.md)\n", encoding="utf-8")
    assert compat.fix_page_links(tmp_path) == [recipes / "r6.md"]
    fixed = (recipes / "r6.md").read_bytes().decode("utf-8")
    assert fixed == text.replace("3398-Bullet-time-mod-BETA.md", "3398-Bullet-time-mod.md"), fixed
    assert "\r\n" in fixed, "line endings are kept"
    assert compat.fix_page_links(tmp_path) == [], "a second run changes nothing"


def test_compat_refresh_ids_counts_ids_added_after_the_scan():
    from cdal_tools import compat, sourcedb
    sym = lambda i, n, k="code", **kw: sourcedb.Symbol(id=i, name=n, kind=k, **kw)
    db = sourcedb.SourceDB(root=Path("db"), symbols=[sym(1, "A::Old", retired=True), sym(2, "A::New"),
                                                    sym(3, "A::Global", "data"), sym(4, "A::Kept", "function")],
                           builds=[sourcedb.Build("1.0.0.3576", 0, 0, {2: sourcedb.BuildValue(0x100),
                                                                      3: sourcedb.BuildValue(0x900)}, {}),
                                   sourcedb.Build("1.0.0.2976", 0, 0, {2: sourcedb.BuildValue(0x200)}, {})],
                           lock={})
    doc = {"scan": {"build": "1.0.0.3576"},
           "sites": [{"rva": "0x100", "ids": [{"name": "A::Old", "kind": "code"}]},
                     {"rva": "0x300", "refs": ["0x900"], "ids": [{"name": "A::Kept", "kind": "function"}]},
                     {"rva": "0x200", "ids": []}],
           "in_game": [{"build": "1.0.0.2976", "sites": [{"rva": "0x200", "ids": []}]}]}
    compat.refresh_ids(doc, db)
    assert [[i["name"] for i in s["ids"]] for s in doc["sites"]] == [["A::New"], ["A::Kept", "A::Global"], []], \
        "a retired name goes, an ID at the address or at a global the site reads counts, on the scan's build only"
    assert doc["in_game"][0]["sites"][0]["ids"] == [{"name": "A::New", "kind": "code"}], "a run matches on its own build"
    rec = compat.public(doc)
    assert rec["addresses"] == {"total": 3, "with_id": 2, "groups": [{"ids": ["A::Global", "A::Kept"], "n": 1},
                                                                     {"ids": ["A::New"], "n": 1}]}
    assert compat.valid_address_groups(rec["addresses"]), "names and counts only, adding up to with_id"
    assert "0x" not in json.dumps(rec["addresses"])


def test_compat_site_reviews_name_or_drop_a_hook_record(tmp_path):
    """db/compat-site-reviews.json (PF-046): a reviewed hook record counts as the IDs it names, or, when it is no
    place in the game, leaves the mod's address count; validate refuses unknown IDs and empty reasons."""
    from cdal_tools import compat, sourcedb
    db = sourcedb.SourceDB(root=tmp_path, symbols=[sourcedb.Symbol(1, "A::Lock", "function")],
                           builds=[sourcedb.Build("1.0.0.3576", 0, 0, {1: sourcedb.BuildValue(0x500)}, {})], lock={})
    reviews = {"reviews": [
        {"nexus_id": 7, "site": compat.site_key(7, 0x100), "builds": ["1.0.0.3576"], "ids": ["A::Lock"]},
        {"nexus_id": 7, "site": compat.site_key(7, 0x200), "builds": ["1.0.0.3576"], "not_a_game_place": "A code cave."}]}
    (tmp_path / compat.SITE_REVIEWS).write_text(json.dumps(reviews), encoding="utf-8")
    run = {"build": "1.0.0.3576", "sites": [{"rva": "0x100", "ids": []}, {"rva": "0x200", "ids": []},
                                            {"rva": "0x300", "ids": []}]}
    doc = {"nexus_id": 7, "scan": {"build": "1.0.0.3576"}, "sites": [], "in_game": [run]}
    compat.refresh_ids(doc, db)
    assert run["sites"][0]["ids"] == [{"name": "A::Lock", "kind": "function"}], "the reviewed hook means that ID"
    assert run["sites"][1]["not_a_game_place"] == "A code cave."
    assert compat.public(doc)["addresses"]["total"] == 2 and compat.public(doc)["addresses"]["with_id"] == 1,         "the code cave is left out of the count"
    other = {"nexus_id": 8, "scan": {}, "sites": [], "in_game": [{"build": "1.0.0.3576", "sites": [{"rva": "0x200", "ids": []}]}]}
    compat.refresh_ids(other, db)
    assert compat.public(other)["addresses"]["total"] == 1, "a review is for one mod only"
    assert compat._validate_site_reviews(db) == []
    assert "0x" not in (tmp_path / compat.SITE_REVIEWS).read_text(encoding="utf-8"), "no address in the file"
    reviews["reviews"] += [{"nexus_id": 7, "site": compat.site_key(7, 0x400), "builds": ["1.0.0.3576"], "ids": ["A::Gone"]},
                           {"nexus_id": 7, "site": "0x500", "builds": ["1.0.0.3576"], "not_a_game_place": " "}]
    (tmp_path / compat.SITE_REVIEWS).write_text(json.dumps(reviews), encoding="utf-8")
    errors = compat._validate_site_reviews(db)
    assert len(errors) == 3 and "active CDAL IDs" in errors[0] and "never the address" in errors[1] and "one sentence" in errors[2], errors


def test_compat_validate_refuses_names_the_database_no_longer_has(tmp_path):
    from cdal_tools import compat, sourcedb
    (tmp_path / "compat").mkdir()
    rec = {"cdal_compat": compat.COMPAT_FORMAT, "nexus_id": 5, "name": "M", "author": "a", "nexus": "n",
           "ids": [{"name": "A::Live", "kind": "code"}, {"name": "A::Gone", "kind": "code"}],
           "addresses": {"total": 2, "with_id": 2}, "in_game": [{"build": "1.0.0.3576", "ids": ["A::Retired"]}]}
    (tmp_path / "compat" / "5-M.json").write_text(json.dumps(rec), encoding="utf-8")
    db = sourcedb.SourceDB(root=tmp_path, symbols=[sourcedb.Symbol(1, "A::Live", "code"),
                                                   sourcedb.Symbol(2, "A::Retired", "code", retired=True)],
                           builds=[], lock={})
    errors = compat.validate(db)
    assert len(errors) == 1 and "A::Gone, A::Retired" in errors[0] and "run the export again" in errors[0], errors


def test_nexus_prune_handles_read_only_and_locked_folders(tmp_path, monkeypatch):
    import os
    import stat

    from cdal_tools import nexus
    # rmtree's handler clears the read-only flag (OneDrive sets it on folders) and retries the step.
    calls = []
    monkeypatch.setattr(os, "chmod", lambda p, mode: calls.append((p, mode)))
    nexus._writable_retry(lambda p: calls.append(("again", p)), "x", None)
    assert calls[0][0] == "x" and calls[0][1] & stat.S_IWRITE and calls[1] == ("again", "x")
    monkeypatch.undo()

    lib = nexus.Library.open(tmp_path / "lib")
    lib.data["lean"] = True
    m = lib.mod(5)
    for fid, cat in (("1", "OLD_VERSION"), ("2", "MAIN")):
        e = m["files"][fid] = {"file_id": int(fid), "name": "f", "version": fid, "category": cat,
                               "uploaded": f"2026-0{fid}-01", "status": "downloaded"}
        folder = nexus._file_folder(lib, 5, fid)
        folder.mkdir(parents=True)
        (folder / "Mod.asi").write_bytes(b"x")
        e["code"] = [{"path": (folder / "Mod.asi").relative_to(lib.root).as_posix(), "sha256": "0"}]
    # The old version's folder stays (locked), but its .asi went: it is pruned, so scans stop opening it.
    (nexus._file_folder(lib, 5, "1") / "Mod.asi").unlink()
    monkeypatch.setattr(nexus, "_remove_folder", lambda folder, *a, **k: False)
    assert nexus.prune(lib) == 1 and m["files"]["1"]["status"] == "pruned"
    assert m["files"]["2"]["status"] == "downloaded"


def test_import_report_keeps_only_values_every_report_agrees_on(tmp_path, capsys):
    root = _tmp_db(tmp_path)
    base = {"cdal_report": 1, "library": "0.7.1", "pe_timestamp": "0x11112222", "size_of_image": "0x5000"}
    a = {**base, "entries": [{"id": 1, "name": "Test::sGlobal", "kind": "data", "ok": True, "rva": "0x2040"},
                             {"id": 2, "name": "Test::Global_Field", "kind": "offset", "ok": True, "value": "0x30"},
                             {"id": 3, "name": "Test::Direct_ViaCall", "kind": "function", "ok": True, "rva": "0x1300"}]}
    b = {**base, "entries": [{"id": 1, "name": "Test::sGlobal", "kind": "data", "ok": True, "rva": "0x2040"},
                             {"id": 2, "name": "Test::Global_Field", "kind": "offset", "ok": True, "value": "0x38"}]}
    pa, pb = tmp_path / "a.json", tmp_path / "b.json"
    pa.write_text(json.dumps(a))
    pb.write_text(json.dumps(b))
    assert cli.main(["--db", str(root), "import-report", str(pa), str(pb), "--build", "9.9.9"]) == 0
    out = capsys.readouterr().out
    doc = json.loads((root / "builds" / "9.9.9.json").read_text())
    assert doc["values"] == {"1": {"value": "0x2040", "status": "resolved"}}
    assert "the reports disagree (0x30, 0x38)" in out and "not every report has: 3" in out
    assert doc["source"].startswith("2 in-game reports that agree")


def test_import_report_refuses_reports_of_different_executables(tmp_path, capsys):
    root = _tmp_db(tmp_path)
    a = {"cdal_report": 1, "pe_timestamp": "0x11112222", "size_of_image": "0x5000", "entries": []}
    b = {**a, "pe_timestamp": "0x11112223"}
    pa, pb = tmp_path / "a.json", tmp_path / "b.json"
    pa.write_text(json.dumps(a))
    pb.write_text(json.dumps(b))
    assert cli.main(["--db", str(root), "import-report", str(pa), str(pb), "--build", "9.9.9"]) == 1
    assert "different executables" in capsys.readouterr().err


def test_compat_misplaced_patterns_find_another_place_than_their_cdal_id(tmp_path, monkeypatch):
    from types import SimpleNamespace
    from cdal_tools import compat
    monkeypatch.setattr(compat, "_texts", lambda *args: {})
    root = _enroll_db(tmp_path / "source")
    # Test::Direct moved from 0x2000 to 0x2400; Test::Second (0x3000) has no address on 2.0.
    for name, values in (("1.0", {"4": "0x2000", "5": "0x3000"}), ("2.0", {"4": "0x2400"})):
        path = root / "builds" / f"{name}.json"
        doc = json.loads(path.read_text())
        doc["values"] = {k: v for k, v in doc["values"].items() if k not in ("4", "5")}
        doc["values"].update({k: {"value": v, "status": "resolved"} for k, v in values.items()})
        path.write_text(json.dumps(doc))
    db = sourcedb.load(root)
    files = {"1": {"status": "downloaded", "category": "MAIN", "name": "A", "version": "1",
                   "scan": {"build": "2.0", "file": "scans/2.0/99-1.json", "patterns": 6, "unmatched": 1}}}
    now, before = tmp_path / "scans" / "2.0" / "99-1.json", tmp_path / "scans" / "1.0" / "99-1.json"
    now.parent.mkdir(parents=True)
    before.parent.mkdir(parents=True)
    site = {"how": "pattern", "mod": "a.asi", "refs": [], "proposal": None, "covered": [], "function": None}
    before.write_text(json.dumps({"build": "1.0", "unmatched_patterns": [], "sites": [
        site | {"rva": "0x2000", "pattern": "AA BB", "detail": "AA BB", "function": "0x2000"},
        site | {"rva": "0x2010", "pattern": "CC DD", "detail": "CC DD", "function": "0x2000"},
        site | {"rva": "0x3000", "pattern": "EE FF", "detail": "EE FF", "function": "0x3000"},
        site | {"rva": "0x2008", "pattern": "11 22", "detail": "11 22", "function": "0x2000"}]}))
    now.write_text(json.dumps({"build": "2.0", "unmatched_patterns": [{"pattern": "99 99"}], "sites": [
        site | {"rva": "0x5000", "pattern": "AA BB", "detail": "AA BB"},   # moved away from Test::Direct
        site | {"rva": "0x2410", "pattern": "CC DD", "detail": "CC DD"},   # Test::Direct +0x10, where it should be
        site | {"rva": "0x6000", "pattern": "EE FF", "detail": "EE FF"},   # Test::Second has no address to compare
        # A second pattern that found the same place is in the site's detail.
        site | {"rva": "0x7000", "pattern": "33 44", "detail": "33 44; pattern: 11 22"}]}))

    def full():
        return compat.from_library(SimpleNamespace(root=tmp_path), "99", {"files": files}, list(files.items()), db)
    doc = full()
    first = {"pattern": 1, "last": "1.0", "was": "0x2000", "now": "0x5000",
             "ids": [{"name": "Test::Direct", "offset": "0x0", "value": "0x2400"}]}
    inside = {"pattern": 5, "last": "1.0", "was": "0x2008", "now": "0x7000",
              "ids": [{"name": "Test::Direct", "offset": "0x8", "value": "0x2400"}]}
    assert doc["misplaced_patterns"] == {"build": "2.0", "patterns": [first | {"text": "AA BB"},
                                                                     inside | {"text": "11 22"}]}
    assert doc["lost_patterns"]["patterns"] == []  # "99 99" never found a place: not broken either
    record = compat.public(doc)
    pub = [{"pattern": 1, "last": "1.0", "ids": ["Test::Direct"]}, {"pattern": 5, "last": "1.0", "ids": ["Test::Direct"]}]
    assert record["misplaced_patterns"] == {"build": "2.0", "patterns": pub}
    # The public record names the CDAL IDs only: no byte pattern and no game address.
    assert not any(p in json.dumps(record) for p in ("AA BB", "11 22", "a.asi", "0x2000", "0x5000", "0x2400"))
    path = db.root / "compat" / "99-Patterns.json"
    path.parent.mkdir(exist_ok=True)
    path.write_text(json.dumps(record | {"cdal_compat": compat.COMPAT_FORMAT}))
    assert not compat.validate(db)
    for invalid in ({"build": "2.0"}, {"build": "2.0", "patterns": [pub[0] | {"ids": []}]},
                    {"build": "2.0", "patterns": [first]},  # addresses must not be published
                    {"build": "2.0", "patterns": [pub[0] | {"ids": ["Test::Gone"]}]}):
        path.write_text(json.dumps(record | {"cdal_compat": compat.COMPAT_FORMAT, "misplaced_patterns": invalid}))
        assert compat.validate(db)
    page = compat.mod_md(record | {"key": "99-Patterns"}, {})
    assert "## Byte patterns that now find another place" in page
    assert "| 1 | 1.0 | `Test::Direct` |" in page
    assert "AA BB" not in page and "0x2000" not in page
    # Written for an older build than the scan's: the page says nothing about it.
    assert "another place" not in compat.mod_md(record | {"key": "99-Patterns", "scan_build": "1.0"}, {})
    # Exactly where the ID is now: nothing moved.
    now.write_text(now.read_text().replace('"0x5000"', '"0x2400"').replace('"0x7000"', '"0x2408"'))
    assert full()["misplaced_patterns"] == {"build": "2.0", "patterns": []}


def test_nexus_download_and_unpack_limits(tmp_path, monkeypatch):
    from cdal_tools import nexus
    import io
    import zipfile
    # An archive that unpacks past the limit is refused before anything is written; so is one with too many files.
    big = tmp_path / "big.zip"
    with zipfile.ZipFile(big, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("bin64/A.asi", b"\0" * 5000)
    with pytest.raises(nexus.TooBig, match="unpacks to 5,000 bytes"):
        nexus.unpack(big, tmp_path / "out", limit=4000)
    assert not (tmp_path / "out").exists()
    many = tmp_path / "many.zip"
    with zipfile.ZipFile(many, "w") as z:
        for i in range(5):
            z.writestr(f"f{i}.txt", b"x")
    with pytest.raises(nexus.TooBig, match="5 files"):
        nexus.unpack(many, tmp_path / "out2", max_files=4)
    nexus.unpack(many, tmp_path / "out3")
    assert len(list((tmp_path / "out3").iterdir())) == 5

    # A download larger than the limit is refused, by its Content-Length or by what arrives.
    class Answer(io.BytesIO):
        status = 200

        def __init__(self, data, length=None):
            super().__init__(data)
            self.headers = {"Content-Length": str(length if length is not None else len(data))}

        def __enter__(self):
            return self

        def __exit__(self, *a):
            return False

    req = nexus.urllib.request.Request("https://www.nexusmods.com/x")
    monkeypatch.setattr(nexus.urllib.request, "urlopen", lambda r, timeout=0: Answer(b"x" * 10))
    with pytest.raises(nexus.NexusError, match="refusing a download of 10 bytes"):
        nexus._urlopen(req, limit=8)
    monkeypatch.setattr(nexus.urllib.request, "urlopen", lambda r, timeout=0: Answer(b"x" * 10, length=0))
    with pytest.raises(nexus.NexusError, match="larger than 8 bytes"):
        nexus._urlopen(req, limit=8)
    assert nexus._urlopen(req, limit=10).body == b"x" * 10


def test_nexus_text_stays_plain_text_in_markdown():
    from cdal_tools import mdsafe
    name = "Cool Mod](https://evil.example/x) <img src=x> | ![a](b) #1 `x`\nline two"
    t = mdsafe.text(name)
    unescaped = lambda pat: re.search(r"(?<!\\)" + pat, t)
    assert "\n" not in t and not unescaped(r"\]\(") and not unescaped("<img") and not unescaped(r"\|")
    assert not unescaped(r"!\[") and not unescaped("`")
    assert "https://" not in t  # no bare link GitHub would turn into one
    assert t.startswith("Cool Mod\\]")
    assert mdsafe.code("Ctrl+`F5`|x") == "Ctrl+'F5'\\|x"
    assert mdsafe.nexus_url("https://www.nexusmods.com/crimsondesert/mods/1") == \
        "https://www.nexusmods.com/crimsondesert/mods/1"
    for bad in ("http://www.nexusmods.com/x", "https://evil.example/x", "javascript:alert(1)",
                "https://nexusmods.com.evil.example/x", "https://www.nexusmods.com/x) [y](z"):
        assert mdsafe.nexus_url(bad) == ""


def test_compat_lost_patterns_say_which_broken_patterns_cdal_has_ids_for(tmp_path, monkeypatch):
    from types import SimpleNamespace
    from cdal_tools import compat
    monkeypatch.setattr(compat, "_texts", lambda *args: {})
    db = sourcedb.load(_enroll_db(tmp_path / "source"))
    files = {"1": {"status": "downloaded", "category": "MAIN", "name": "A", "version": "1",
                   "scan": {"build": "2.0", "file": "scans/2.0/99-1.json", "patterns": 4, "unmatched": 4}}}
    now, before = tmp_path / "scans" / "2.0" / "99-1.json", tmp_path / "scans" / "1.0" / "99-1.json"
    now.parent.mkdir(parents=True)
    before.parent.mkdir(parents=True)
    now.write_text(json.dumps({"build": "2.0", "sites": [], "unmatched_patterns": [
        {"pattern": p, "result": "pattern not found"} for p in ("AA BB", "CC DD", "EE FF", "11 22")]}))
    site = {"how": "pattern", "mod": "a.asi", "refs": [], "proposal": None}
    before.write_text(json.dumps({"build": "1.0", "unmatched_patterns": [], "sites": [
        site | {"rva": "0x2000", "pattern": "AA BB", "detail": "AA BB",
                "covered": [{"id": 1, "name": "Test::Direct", "kind": "function"}]},
        # A second pattern that found the same place is in the site's detail.
        site | {"rva": "0x2010", "pattern": "99 99", "detail": "99 99; pattern: CC DD",
                "covered": [{"id": 5, "name": "Test::Second", "kind": "function"}]},
        site | {"rva": "0x2020", "pattern": "EE FF", "detail": "EE FF", "covered": []}]}))

    def exported():
        return compat.public(compat.from_library(SimpleNamespace(root=tmp_path), "99", {"files": files},
                                                list(files.items()), db))
    record = exported()
    # "11 22" never found a place in any saved scan: a fallback, not broken by the update.
    assert record["lost_patterns"] == {"build": "2.0", "unknown": 0, "patterns": [
        {"last": "1.0", "ids": ["Test::Direct"]}, {"last": "1.0", "ids": ["Test::Second"]},
        {"last": "1.0", "ids": []}]}
    assert not any(p in json.dumps(record) for p in ("AA BB", "CC DD", "0x2000"))
    path = db.root / "compat" / "99-Patterns.json"
    path.parent.mkdir(exist_ok=True)
    path.write_text(json.dumps(record | {"cdal_compat": compat.COMPAT_FORMAT}))
    assert not compat.validate(db)
    for invalid in ({"build": "2.0", "patterns": []}, {"build": "2.0", "unknown": 0, "patterns": [{"ids": []}]},
                    {"build": "2.0", "unknown": 0, "patterns": [{"last": "1.0", "ids": ["Test::Gone"]}]}):
        path.write_text(json.dumps(record | {"cdal_compat": compat.COMPAT_FORMAT, "lost_patterns": invalid}))
        assert compat.validate(db)
    before.unlink()  # Nothing older to compare with: the misses are unknown, not broken.
    assert exported()["lost_patterns"] == {"build": "2.0", "unknown": 4, "patterns": []}


def test_resolve_records_the_exe_hash_size_and_game_version(tmp_path, fixture_exe):
    """--exe (or an IMAGE ending in .exe) records the exe's SHA-256, size and <game>/meta/0.paver's game version for
    the Game builds tab; a hand-set game version stays, and an exe of another build records nothing."""
    import hashlib
    import struct

    root = _tmp_db(tmp_path)
    cli.main(["--db", str(root), "lock"])
    exe = tmp_path / "game" / "bin64" / "CrimsonDesert.exe"
    exe.parent.mkdir(parents=True)
    exe.write_bytes(fixture.build_image())
    (tmp_path / "game" / "meta").mkdir()
    (tmp_path / "game" / "meta" / "0.paver").write_bytes(struct.pack("<3H", 2, 5, 1))
    assert cli.main(["--db", str(root), "resolve", str(exe), "--build", "1.0"]) == 0
    doc = json.loads((root / "builds" / "1.0.json").read_text())
    assert doc["exe_sha256"] == hashlib.sha256(exe.read_bytes()).hexdigest() and doc["exe_size"] == exe.stat().st_size
    assert doc["game_version"] == "2.05.01" and doc["game_version_from"] == "game files"
    b = root / "builds" / "1.0.json"
    b.write_text(json.dumps({**doc, "game_version": "2.05.01 and 2.05.02", "game_version_from": "hand"}))
    assert cli.main(["--db", str(root), "resolve", str(fixture_exe), "--build", "1.0", "--exe", str(exe)]) == 0
    assert json.loads(b.read_text())["game_version"] == "2.05.01 and 2.05.02"


def test_compat_public_sanitizes_local_paths():
    from cdal_tools import compat

    pub = compat.public({
        "nexus_id": 9999,
        "name": "Example",
        "author": "nobody",
        "nexus": "https://www.nexusmods.com/crimsondesert/mods/9999",
        "in_game": [{
            "build": "1.0.0.3576",
            "date": "2026-11-12",
            "result": r"the run failed: Cannot find C:\Users\jdoe\OneDrive\Backups\CDAL\asi-mods\mods\9999\Mod.asi (looked as given and in bin64).",
            "notes": r"log under D:\CLAUDETEST\CDAL\.work\run; example C:\Users\<name>\bin64",
        }],
    })
    run = pub["in_game"][0]
    assert "jdoe" not in run["result"] and "OneDrive" not in run["result"]
    assert run["result"] == "the run failed: Cannot find <local-path> (looked as given and in bin64)."
    assert "CLAUDETEST" not in run["notes"] and r"C:\Users\<name>\bin64" in run["notes"]


def test_request_without_capstone():
    img = pe.map_image(fixture.build_image())
    funcs = request.Functions(img)
    assert request.function_pattern(None, img, 0x130A) is None
    assert request.make_signature(None, img, 0x130A, funcs, func_ops=True) is None
    assert request.func_signature(None, img, 0x130A, funcs) is None


def test_audit_misplaced_uses_scan_mask():
    from cdal_tools import audit

    img = pe.Image(
        data=b"\0" * 0x4000,
        timestamp=1,
        size_of_image=0x4000,
        sections=[
            pe.Section(".text", 0x1000, 0x1000, pe.IMAGE_SCN_MEM_EXECUTE | pe.IMAGE_SCN_CNT_CODE),
            pe.Section(".fake", 0x2000, 0x1000, pe.IMAGE_SCN_CNT_CODE),
        ],
    )
    funcs = request.Functions(img)
    assert audit.misplaced(img, funcs, "code", 0x1100) is None
    assert audit.misplaced(img, funcs, "code", 0x2100) == "lands outside the code sections (.fake)"


def test_cmd_gen_is_idempotent(tmp_path, capsys):
    root = _tmp_db(tmp_path)
    inc = tmp_path / "include" / "cdal"
    assert cli.main(["--db", str(root), "lock"]) == 0
    capsys.readouterr()

    assert cli.main(["--db", str(root), "gen", "--include", str(inc)]) == 0
    first_out = capsys.readouterr().out
    assert "wrote " in first_out
    mtime_h = (inc / "ids.h").stat().st_mtime_ns
    mtime_hpp = (inc / "ids.hpp").stat().st_mtime_ns

    time.sleep(0.02)
    assert cli.main(["--db", str(root), "gen", "--include", str(inc)]) == 0
    second_out = capsys.readouterr().out
    assert "wrote " not in second_out
    assert (inc / "ids.h").stat().st_mtime_ns == mtime_h
    assert (inc / "ids.hpp").stat().st_mtime_ns == mtime_hpp


def test_cmd_gen_and_validate_cover_bsx_lua_ids(tmp_path):
    root = _tmp_db(tmp_path)
    inc = tmp_path / "include" / "cdal"
    lua_ids = tmp_path / "bsx" / "lua" / "ids.lua"
    lua_ids.parent.mkdir(parents=True)
    assert cli.main(["--db", str(root), "lock"]) == 0

    assert cli.main(["--db", str(root), "validate", "--check-generated", "--include", str(inc)]) == 1
    assert cli.main(["--db", str(root), "gen", "--include", str(inc)]) == 0
    assert lua_ids.is_file()
    text = lua_ids.read_text(encoding="utf-8")
    first_id, first_name = fixture.SYMBOLS[0][0], fixture.SYMBOLS[0][1]
    assert f'["{first_name}"] = "{first_name}"' in text
    assert f" {first_id}" not in text
    assert cli.main(["--db", str(root), "validate", "--check-generated", "--include", str(inc)]) == 0

    lua_ids.write_text("-- stale\n", encoding="utf-8")
    assert cli.main(["--db", str(root), "validate", "--check-generated", "--include", str(inc)]) == 1
    assert cli.main(["--db", str(root), "gen", "--include", str(inc)]) == 0
    assert cli.main(["--db", str(root), "validate", "--check-generated", "--include", str(inc)]) == 0
    mtime_lua = lua_ids.stat().st_mtime_ns
    time.sleep(0.02)
    assert cli.main(["--db", str(root), "gen", "--include", str(inc)]) == 0
    assert lua_ids.stat().st_mtime_ns == mtime_lua


def test_pe_timestamp_pin_table_detected_in_code_not_pack_json(tmp_path):
    """PF-166: port-scan flags known game-build PE timestamps in active code files as pin hits,
    while ignoring comments, #if 0 / non-CDAL branches, and pack.json metadata."""
    from cdal_tools import port_scan
    root = _enroll_db(tmp_path)
    b2_path = root / "builds" / "2.0.json"
    b2 = json.loads(b2_path.read_text(encoding="utf-8"))
    b2["pe_timestamp"] = "0x6B22B315"
    b2_path.write_text(json.dumps(b2, indent=2) + "\n", encoding="utf-8")
    db = sourcedb.load(root)

    mod = tmp_path / "mod"
    mod.mkdir()
    (mod / "next_pins.hpp").write_text(
        "// 0x6B22B315 in a comment does not count\n"
        "#ifndef USE_CDAL\n"
        "static constexpr unsigned kLegacy = 0x6B22B315u;\n"
        "#endif\n"
        "static constexpr unsigned kActive = 0x6B22B315u;\n",
        encoding="utf-8",
    )
    (mod / "pack.json").write_text(
        '{"name": "demo", "reference": {"build": "2.0", "pe_timestamp": "0x6B22B315", "size_of_image": "0x20000"}}\n',
        encoding="utf-8",
    )
    rep = port_scan.scan(db, mod)
    pins = [b for b in rep.binaries if b.kind == "pin"]
    assert [(b.file, b.line, b.name) for b in pins] == [("next_pins.hpp", 5, "2.0")]
    assert "build-pinned game PE timestamp for `2.0`" in port_scan.binary_line(pins[0])
    assert len(port_scan.binary_asks(pins)) == 1

