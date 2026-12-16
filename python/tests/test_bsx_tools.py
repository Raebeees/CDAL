"""Offline report and script enrollment contracts; no native code or game process runs."""

import json
import re
import struct
from pathlib import Path

import pytest

from cdal_tools import bsx_events, catalog, cli, fixture, mods, pe, sourcedb
from cdal_tools.pattern import Pattern, parse_ops, resolve_signature

REPO = Path(__file__).resolve().parents[2]


def test_bsx_event_requirements_match_native():
    """Fail when the public events, native requirements or shared FRAME dependency drift."""
    header = (REPO / "bsx/include/bsx/bsx.h").read_text(encoding="utf-8")
    asi = (REPO / "bsx/src/bsx_asi.cpp").read_text(encoding="utf-8")
    completion = (REPO / "bsx/src/completion.cpp").read_text(encoding="utf-8")
    loader = (REPO / "bsx/src/loader.cpp").read_text(encoding="utf-8")
    requests = (REPO / "bsx/src/game_events.cpp").read_text(encoding="utf-8")
    after = (REPO / "bsx/src/after_events.cpp").read_text(encoding="utf-8")
    combat = (REPO / "bsx/src/combat_events.cpp").read_text(encoding="utf-8")
    events = re.findall(r"BSX_EVENT_(\w+)\s*=\s*\d+", header)
    assert events == list(bsx_events.EVENT_IDS)
    assert [int(n) for n in re.findall(r"BSX_EVENT_\w+\s*=\s*(\d+)", header)] == list(range(1, 29))
    assert "if (event != BSX_EVENT_PLUGINS_LOADED)" in loader
    db = sourcedb.load(REPO / "db")
    c_names = {catalog.c_name(s): s.name for s in db.symbols if not s.retired}
    native = {"PLUGINS_LOADED": ()}
    table = re.search(r"static GameEvent events\[\] = \{(.*?)\n    \};", asi, re.S).group(1)
    for event, c_id in re.findall(r"\{BSX_EVENT_(\w+),\s*(CDAL_ID_\w+),", table):
        native[event] = (c_names[c_id],)
    # EQUIP and UNEQUIP also require the equipment vtable they check receivers against.
    assert "const bool equipment = event == BSX_EVENT_EQUIP || event == BSX_EVENT_UNEQUIP;" in asi
    vtable = re.search(r"needs\[\]\{e\.cdal_id, (CDAL_ID_\w+)\}", asi).group(1)
    for event in ("EQUIP", "UNEQUIP"):
        native[event] += (c_names[vtable],)
    # The request events install from one table in game_events.cpp, in enum order from TITLE_SCREEN.
    rows = re.search(r"needed\[\]\[5\] = \{(.*?)\n    \};", requests, re.S).group(1)
    request_events = events[events.index("TITLE_SCREEN"):events.index("STAT_CHANGE") + 1]
    groups = re.findall(r"\{([^{}]*)\}", rows)
    assert len(groups) == len(request_events)
    for event, group in zip(request_events, groups):
        native[event] = tuple(c_names[c] for c in re.findall(r"CDAL_ID_\w+", group))
    after_events = events[events.index("SAVE_LOAD_AFTER"):events.index("BATTLE_STATE_AFTER") + 1]
    after_rows = re.search(r"needed\[\]\[3\] = \{(.*?)\n    \};", after, re.S).group(1)
    after_groups = re.findall(r"\{([^{}]*)\}", after_rows)
    assert len(after_groups) == len(after_events) == 8
    for event, group in zip(after_events, after_groups):
        native[event] = tuple(c_names[c] for c in re.findall(r"CDAL_ID_\w+", group))
    world_bridge = re.search(r"if \(event == BSX_EVENT_WORLD_READY\) \{(.*?)\n    \}", asi, re.S).group(1)
    assert "bsx::enable_completion(event," in world_bridge and "enable_event(BSX_EVENT_FRAME)" in world_bridge
    assert 'ini.get("BSX", "WorldReady", 1) == 1' in asi
    assert 'event == BSX_EVENT_WORLD_READY && !world_requested' in completion
    bridge = re.search(r"if \(event >= BSX_EVENT_SAVE_LOADED.*?\n    \}", asi, re.S).group(0)
    assert "event <= BSX_EVENT_UNEQUIP_APPLIED" in bridge
    assert "enable_event(BSX_EVENT_FRAME)" in bridge and "bsx::enable_completion(event," in bridge
    arrays = re.findall(r"const std::uint32_t needed\[\] = \{(.*?)\};", completion, re.S)
    core = native["FRAME"] + tuple(re.findall(r"ids::([\w:]+)", arrays[0]))
    for event in ("SAVE_LOADED", "EQUIP_APPLIED", "UNEQUIP_APPLIED"):
        native[event] = core
    extra = re.findall(r"if \(event == BSX_EVENT_(\w+) && !h\.\w+\) \{\s*"
                       r"const std::uint32_t needed\[\] = \{(.*?)\};", completion, re.S)
    opt_ack = re.findall(r"if \(\(event == BSX_EVENT_EQUIP_APPLIED \|\| event == BSX_EVENT_UNEQUIP_APPLIED\).*?cdal_build_supports.*?\{\s*"
                         r"const std::uint32_t needed\[\] = \{(.*?)\};", completion, re.S)
    native["WORLD_READY"] = core + tuple(re.findall(r"ids::([\w:]+)", arrays[1]))
    assert len(arrays) == 2 + len(extra) + len(opt_ack)
    for event, needed in extra:
        native[event] += tuple(re.findall(r"ids::([\w:]+)", needed))
    optional_completion_ids = {name for chunk in opt_ack for name in re.findall(r"ids::([\w:]+)", chunk)}
    # 1.0.0.3999+ replaces LoadingManager::QueueRequest (39) with 3-arg QueueRequestOut (6322).
    assert "ids::LoadingManager::QueueRequestOut" in completion
    assert "CDAL_ID_LoadingManager_QueueRequestOut" in requests
    assert "CDAL_ID_LoadingManager_QueueRequestOut" in after
    assert "CDAL_ID_LoadingManager_QueueRequestOut" in combat
    optional_completion_ids.add("LoadingManager::QueueRequestOut")
    # Split ownership and diagnostic reads must remain optional for ordinary readiness.
    focus_ids = {
        "pa::ClientActorManager::vftable", "pa::ClientChildOnlyInGameActor::vftable",
        "pa::ClientNormalInGameActor::vftable", "WorldSystem::ActorManager",
        "ClientActorManager::ControlledActor", "Actor::ControlToken", "Actor::Key",
        "ActorComponents::Status", "CommonStatusActorComponent::CharacterInfoRow",
        "ActorComponents::TransformSync", "pa::ClientTransformSyncActorComponent::vftable",
        "ClientTransformSyncActorComponent::Owner", "CommonTransformSyncActorComponent::TransformSnapshot",
        "TransformSnapshot::RelativeFrame",
    }
    assert set(re.findall(r"opt_(?:addr|off)\(ids::([\w:]+)", completion)) == focus_ids
    optional_completion_ids.update(focus_ids)
    combat_needs = re.search(r"const std::uint32_t needs\[\]\{source,(.*?)\};", combat, re.S).group(1)
    shared = tuple(c_names[c] for c in re.findall(r"CDAL_ID_\w+", combat_needs))
    native["HIT"] = ("ClientAttackActorComponent::HandleTargetResult",) + shared[:8]
    native["DEATH"] = native["REVIVE"] = ("ClientStatusActorComponent::HandleDeadNotification",) + shared
    assert 'ini.get("BSX", "CombatEvents", 1) == 1' in asi
    assert "if (event == BSX_EVENT_KEY) return enable_event(BSX_EVENT_FRAME);" in asi
    assert 'ini.get("BSX", "Keys", 1) == 1' in asi
    native["KEY"] = native["FRAME"]
    assert native == bsx_events.EVENT_IDS
    player = re.search(r"const std::uint32_t player_ids\[\]\{(.*?)\};", requests, re.S).group(1)
    assert tuple(c_names[c] for c in re.findall(r"CDAL_ID_\w+", player)) == bsx_events.STAT_PLAYER_IDS
    assert 'ini.get("BSX", "StatChange", 1) == 1' in asi
    assert 'ini.get("BSX", "StatChangePlayerOnly", 0) == 1' in asi
    # New address uses outside a needed[] array must not silently escape this check.
    required = {name for ids in native.values() for name in ids}
    assert set(re.findall(r"ids::([\w:]+)", completion)) <= (required | optional_completion_ids)
    assert (required | optional_completion_ids) <= {s.name for s in db.symbols if not s.retired}


def test_after_event_numbers_and_independent_requirements(event_db):
    header = (REPO / "bsx/include/bsx/bsx.h").read_text(encoding="utf-8")
    assert "#define BSX_API_VERSION 3u" in header
    numbers = dict((name, int(value)) for name, value in
                   re.findall(r"BSX_EVENT_(\w+_AFTER)\s*=\s*(\d+)", header))
    assert list(numbers.values()) == list(range(17, 25))
    values = dict(event_db.builds[0].values)
    del values[event_db.by_name()["UsableItem::Use"].id]
    text = "\n".join(bsx_events.report_lines(event_db, values))
    assert _row(text, "QUICK_SLOT_USE_AFTER").endswith("| event off: needs `UsableItem::Use` |")
    assert _row(text, "MOVIE_AFTER").endswith("| event on |")
    assert "resolved IDs alone do not enable them" in text
    assert "`checked_ids` audit list" in text


@pytest.fixture
def event_db(tmp_path):
    names = dict.fromkeys(n for ids in bsx_events.EVENT_IDS.values() for n in ids)
    symbols = [sourcedb.Symbol(i, n, "offset" if n.endswith("Offset") else "function")
               for i, n in enumerate(names, 1)]
    # Include a zero offset: availability is membership, not truthiness of the value.
    values = {s.id: sourcedb.BuildValue(0 if s.kind == "offset" else 0x1000) for s in symbols}
    old = sourcedb.Build("old", 1, 0x3000, values, {})
    return sourcedb.SourceDB(tmp_path / "db", symbols, [old], {})


def _row(text, event):
    return next(line for line in text.splitlines() if line.startswith(f"| `{event}` |"))


def test_bsx_report_all_ids_and_zero_offset(event_db):
    values = {k: v.value for k, v in event_db.builds[0].values.items()}
    text = cli.resolve_report(event_db, "new", 2, 0x3000, values, {}, event_db.builds[0], None)
    assert "### BSX events (offline IDs)" in text
    assert "does not test hook installation or event timing" in text
    assert "scan-only layout stays unavailable" in text
    assert text.count("| event on") == len(bsx_events.EVENT_IDS) - len(bsx_events.RESERVED)
    assert _row(text, "WORLD_READY").endswith("| event on; runtime switch: WorldReady (default on) |")
    for event, ids in bsx_events.EVENT_IDS.items():
        assert all(f"`{name}`" in _row(text, event) for name in ids)
    assert "| `PLUGINS_LOADED` | none | event on |" in text
    assert _row(text, "STAT_CHANGE").endswith("| event on; runtime switch: StatChange (default on) |")
    assert _row(text, "KEY").endswith("| event on; runtime gate: Keys=1 (default on) and window attachment required |")


def test_stat_change_report_never_confuses_ids_with_runtime_opt_in(event_db):
    values = dict(event_db.builds[0].values)
    del values[event_db.by_name()["StatusComponent::ApplyStatDelta"].id]
    text = "\n".join(bsx_events.report_lines(event_db, values))
    assert _row(text, "STAT_CHANGE").endswith(
        "| event off: needs `StatusComponent::ApplyStatDelta`; runtime switch: StatChange (default on) |")
    assert all(f"`{name}`" in text for name in bsx_events.STAT_PLAYER_IDS)


def test_bsx_report_missing_shared_and_event_specific_ids(event_db):
    symbols = event_db.by_name()
    missing = ("Game::Update", "CommonEquipSlotActorComponent::InsertSlot")
    values = {k: v.value for k, v in event_db.builds[0].values.items()
              if k not in {symbols[n].id for n in missing}}
    text = cli.resolve_report(event_db, "new", 2, 0x3000, values,
                              {symbols[n].id: "no match" for n in missing}, event_db.builds[0], None)
    assert _row(text, "EQUIP_APPLIED").endswith(
        "| event off: needs `Game::Update`, `CommonEquipSlotActorComponent::InsertSlot` |")
    for event in ("FRAME", "SAVE_LOADED", "UNEQUIP_APPLIED"):
        assert _row(text, event).endswith("| event off: needs `Game::Update` |")
    for event in ("PLUGINS_LOADED", "SAVE_LOAD", "EQUIP", "UNEQUIP"):
        assert _row(text, event).endswith("| event on |")


def test_bsx_report_unknown_and_retired_ids(event_db):
    values = event_db.builds[0].values
    event_db.by_name()["SaveGame::LoadSlot"].retired = True
    event_db.symbols = [s for s in event_db.symbols if s.name != "ClientEquipment::Equip"]
    text = "\n".join(bsx_events.report_lines(event_db, values))
    assert _row(text, "SAVE_LOAD").endswith("| event off: needs `SaveGame::LoadSlot` |")
    assert _row(text, "EQUIP").endswith("| event off: needs `ClientEquipment::Equip` |")


def test_world_ready_report_missing_property_offset(event_db):
    values = dict(event_db.builds[0].values)
    del values[event_db.by_name()["LoadingManager::CompletionPropertyValue"].id]
    text = "\n".join(bsx_events.report_lines(event_db, values))
    assert _row(text, "WORLD_READY").endswith(
        "| event off: needs `LoadingManager::CompletionPropertyValue`; "
        "runtime switch: WorldReady (default on) |")
    for event in ("SAVE_LOADED", "EQUIP_APPLIED", "UNEQUIP_APPLIED"):
        assert _row(text, event).endswith("| event on |")


def test_queue_request_out_stand_in(event_db):
    next_id = max(s.id for s in event_db.symbols) + 1
    out_sym = sourcedb.Symbol(next_id, bsx_events.QUEUE_REQUEST_OUT, "function")
    event_db.symbols.append(out_sym)
    values = dict(event_db.builds[0].values)
    old_id = event_db.by_name()[bsx_events.QUEUE_REQUEST].id
    del values[old_id]
    values[out_sym.id] = sourcedb.BuildValue(0x2000)
    text = "\n".join(bsx_events.report_lines(event_db, values))
    assert _row(text, "LOAD_REQUEST").endswith("| event on |")
    assert _row(text, "SAVE_LOADED").endswith("| event on |")
    assert _row(text, "HIT").endswith("| event on; runtime switch: CombatEvents (default on) |")
    del values[out_sym.id]
    text_missing = "\n".join(bsx_events.report_lines(event_db, values))
    assert _row(text_missing, "LOAD_REQUEST").endswith("| event off: needs `LoadingManager::QueueRequest` |")


@pytest.mark.parametrize("offset", [0x38, 0x47])
def test_completion_property_value_recipe_reads_checked_operand(offset):
    symbol = sourcedb.load(REPO / "db").by_name()["LoadingManager::CompletionPropertyValue"]
    assert symbol.kind == "offset"
    sig = symbol.signatures[0]
    data = bytearray(fixture.build_image())
    anchor, vtable, reader = 0x1A00, 0x2400, 0x1B00
    code = bytes(0 if b is None else b for b in Pattern.parse(sig.pattern).tokens)
    data[anchor:anchor + len(code)] = code
    struct.pack_into("<i", data, anchor + 22, vtable - (anchor + 26))
    struct.pack_into("<Q", data, vtable + 0x2A8, fixture.IMAGE_BASE + reader)
    data[reader:reader + 11] = bytes.fromhex("0F B6 41 39 38 41 00 0F 94 C0 C3")
    data[reader + 6] = offset
    result = resolve_signature(pe.map_image(bytes(data)), sig.pattern, parse_ops(sig.ops))
    assert result.ok and result.is_value and result.matches == 1 and result.value == offset
    data[reader + 4] = 0x88  # A write instead of the checked comparison must fail closed.
    result = resolve_signature(pe.map_image(bytes(data)), sig.pattern, parse_ops(sig.ops))
    assert not result.ok and result.error == "expect: the bytes there differ"


@pytest.fixture
def enroll_db(tmp_path):
    root = tmp_path / "db"
    (root / "symbols").mkdir(parents=True)
    (root / "builds").mkdir()
    (tmp_path / "docs").mkdir()
    symbols = [{"id": sid, "name": name, "kind": kind,
                "signatures": [{"pattern": pat, "ops": ops, **({"index": idx} if idx is not None else {})}]}
               for sid, name, kind, pat, ops, idx, _ in fixture.SYMBOLS]
    symbols.append({"id": 999, "name": "Test::Retired", "kind": "function", "retired": True})
    (root / "symbols/test.json").write_text(json.dumps({"symbols": symbols}), encoding="utf-8")
    values = {str(sid): {"value": "0x1000", "status": "resolved"}
              for sid, *_, value in fixture.SYMBOLS if value is not None}
    for name, ts, drop in (("1.0", 1, None), ("2.0", 2, "5")):
        (root / f"builds/{name}.json").write_text(json.dumps({
            "build": name, "pe_timestamp": ts, "size_of_image": "0x3000",
            "bsx_checked": "synthetic checked build",
            "values": {k: v for k, v in values.items() if k != drop},
        }), encoding="utf-8")
    assert cli.main(["--db", str(root), "lock"]) == 0
    return root


@pytest.fixture
def script_folder(tmp_path):
    folder = tmp_path / "BSX/scripts/hello"
    folder.mkdir(parents=True)
    doc = {"name": "Hello", "author": "Ratty123", "version": "1.0.0", "lua_api": 1,
           "needs_ids": ["Test::Direct", "Test::Second", "Test::Direct"],
           "needs_plugins": ["Example.Plugin"], "packs": ["hello-pack"], "native": False}
    (folder / "script.json").write_text(json.dumps(doc), encoding="utf-8")
    return folder


def test_enroll_script_writes_existing_board_contract(enroll_db, script_folder, capsys):
    assert cli.main(["--db", str(enroll_db), "enroll", "--source", str(script_folder)]) == 0
    doc = json.loads((enroll_db / "mods/hello.json").read_text(encoding="utf-8"))
    assert doc == {"name": "Hello", "author": "Ratty123", "site_pack": True,
                   "script": {"version": "1.0.0", "needs_plugins": ["Example.Plugin"], "packs": ["hello-pack"]},
                   "features": [{"name": "Script", "core": True, "ids": ["Test::Direct", "Test::Second"]}]}
    docs = enroll_db.parent / "docs" / "reference"
    board = json.loads((docs / "mods.json").read_text(encoding="utf-8"))["mods"][0]
    assert board["key"] == "hello" and board["script"] == doc["script"]
    assert board["builds"] == {"1.0": {"status": "ok", "off": []}, "2.0": {
        "status": "broken", "off": [{"feature": "Script", "missing": ["Test::Second"]}]}}
    md = (docs / "mods.md").read_text(encoding="utf-8")
    assert "| Hello 📦 | Ratty123 | 1 | ✅ | ❌ |" in md
    assert "| Hello | `1.0.0` | `Example.Plugin` | `hello-pack` |" in md
    assert "| Hello | 2 | yes | ? | ? | ? |" in md
    assert "are not checked here" in md
    assert cli.main(["--db", str(enroll_db), "gen", "--include", str(enroll_db.parent / "include")]) == 0
    assert cli.main(["--db", str(enroll_db), "validate", "--check-generated",
                     "--include", str(enroll_db.parent / "include")]) == 0
    db = sourcedb.load(enroll_db)
    report = "\n".join(mods.report_lines(db, "new", {db.by_name()["Test::Direct"].id}))
    assert "Hello: Script (no value for `Test::Second`)" in report


def test_enroll_script_print_and_overrides(enroll_db, script_folder, capsys):
    capsys.readouterr()
    assert cli.main(["--db", str(enroll_db), "enroll", "--source", str(script_folder / "script.json"),
                     "--name", "Renamed", "--author", "Ratty123", "--print"]) == 0
    doc = json.loads(capsys.readouterr().out)
    assert doc["name"] == "Renamed" and doc["features"][0]["core"] is True
    assert not (enroll_db / "mods").exists()
    assert not list((enroll_db.parent / "docs").iterdir())


def test_enroll_script_refresh_and_no_ids(enroll_db, script_folder):
    args = ["--db", str(enroll_db), "enroll", "--source", str(script_folder)]
    assert cli.main(args) == 0
    path = enroll_db / "mods/hello.json"
    old = json.loads(path.read_text(encoding="utf-8"))
    old["features"][0].update(name="Custom name", core=False)
    path.write_text(json.dumps(old), encoding="utf-8")
    assert cli.main(args) == 0
    refreshed = json.loads(path.read_text(encoding="utf-8"))
    assert refreshed["features"][0]["name"] == "Custom name"
    assert refreshed["features"][0]["core"] is True
    manifest = script_folder / "script.json"
    doc = json.loads(manifest.read_text(encoding="utf-8"))
    doc.update(version="2.0.0", needs_ids=[], needs_plugins=[], packs=[])
    manifest.write_text(json.dumps(doc), encoding="utf-8")
    assert cli.main(args) == 0
    refreshed = json.loads(path.read_text(encoding="utf-8"))
    assert "site_pack" not in refreshed and "pack" not in refreshed
    assert refreshed["script"] == {"version": "2.0.0", "needs_plugins": [], "packs": []}
    assert refreshed["features"] == [{"name": "Script", "core": True, "ids": []}]
    board = json.loads((enroll_db.parent / "docs/reference/mods.json").read_text(encoding="utf-8"))["mods"][0]
    assert all(st == {"status": "ok", "off": []} for st in board["builds"].values())


@pytest.mark.parametrize("key,value,error", [
    ("needs_ids", ["Test::Unknown"], "no ID is called"),
    ("needs_ids", ["Test::Retired"], "is retired"),
    ("needs_ids", [1], "list of CDAL ID names"),
    ("needs_ids", "Test::Direct", "list of CDAL ID names"),
    ("needs_ids", None, "list of CDAL ID names"),
    ("name", None, "name must be a string"),
    ("version", "", "script.version"),
    ("needs_plugins", "Plugin", "script.needs_plugins"),
    ("packs", [{}], "script.packs"),
    ("packs", ["bad|cell"], "script.packs"),
])
def test_enroll_script_rejects_invalid_manifest(enroll_db, script_folder, capsys, key, value, error):
    path = script_folder / "script.json"
    doc = json.loads(path.read_text(encoding="utf-8"))
    doc[key] = value
    path.write_text(json.dumps(doc), encoding="utf-8")
    assert cli.main(["--db", str(enroll_db), "enroll", "--source", str(script_folder)]) == 1
    assert error in capsys.readouterr().err
    assert not (enroll_db / "mods").exists()


@pytest.mark.parametrize("text", ["{", "[]"])
def test_enroll_script_rejects_bad_json(enroll_db, script_folder, capsys, text):
    (script_folder / "script.json").write_text(text, encoding="utf-8")
    assert cli.main(["--db", str(enroll_db), "enroll", "--source", str(script_folder)]) == 1
    assert "error:" in capsys.readouterr().err
    assert not (enroll_db / "mods").exists()


def test_enroll_script_cannot_replace_manifest_ids(enroll_db, script_folder, capsys):
    assert cli.main(["--db", str(enroll_db), "enroll", "--source", str(script_folder),
                     "--feature", "Script=Test::Direct"]) == 1
    assert "edit needs_ids" in capsys.readouterr().err
    assert not (enroll_db / "mods").exists()


def test_script_metadata_validation_and_legacy_roundtrip(enroll_db, script_folder, capsys):
    legacy = {"name": "Legacy", "author": "Ratty123", "features": [{"name": "Main", "ids": ["Test::Direct"]}]}
    assert mods.to_doc(mods.from_doc("legacy", legacy)) == legacy
    assert cli.main(["--db", str(enroll_db), "enroll", "--source", str(script_folder)]) == 0
    path = enroll_db / "mods/hello.json"
    doc = json.loads(path.read_text(encoding="utf-8"))
    doc["script"] = {"unexpected": "value"}
    path.write_text(json.dumps(doc), encoding="utf-8")
    assert cli.main(["--db", str(enroll_db), "validate"]) == 1
    assert "script must contain version, needs_plugins and packs" in capsys.readouterr().err
