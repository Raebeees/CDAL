"""Offline script scaffolding and checking; these tests never run Lua."""
import json
from pathlib import Path
from types import SimpleNamespace

import pytest

from cdal_tools import bsx_lua_tools as tools, cli, sourcedb


REPO = Path(__file__).resolve().parents[2]
DB = REPO / "db"
_REPO_DB: sourcedb.SourceDB | None = None


def repo_db() -> sourcedb.SourceDB:
    global _REPO_DB
    if _REPO_DB is None:
        _REPO_DB = sourcedb.load(DB)
    return _REPO_DB


def check_repo(folder: Path) -> dict:
    return tools.check(folder, DB, db=repo_db())


def write_script(folder, source='bsx.log("hello")', **extra):
    folder.mkdir(exist_ok=True)
    manifest = {"name": "Test", "version": "1", **extra}
    (folder / "script.json").write_text(json.dumps(manifest), encoding="utf-8")
    (folder / "main.lua").write_text(source, encoding="utf-8")
    return folder


def codes(report):
    return [issue["code"] for issue in report["issues"]]


@pytest.mark.parametrize("template", ["hello", "hotkey", "status", "native", "rule", "panel"])
def test_create_templates_pass_check_and_refuse_overwrite(tmp_path, monkeypatch, template):
    monkeypatch.setattr(tools.shutil, "which", lambda name: None)
    folder = tmp_path / template
    tools.create(folder, template, "My Mod")
    assert {p.name for p in folder.iterdir()} == {"script.json", "main.lua", "settings.ini", "data"}
    manifest = tools._load_manifest((folder / "script.json").read_bytes())
    assert manifest["name"] == "My Mod"
    report = check_repo(folder)
    assert report["ok"] and not report["issues"], report["issues"]
    before = (folder / "main.lua").read_bytes()
    with pytest.raises(FileExistsError):
        tools.create(folder, template, "other")
    assert (folder / "main.lua").read_bytes() == before
    assert bool(manifest.get("native")) == (template in ("native", "rule"))


@pytest.mark.parametrize("data, expected", [
    (b'{}', "name and version"),
    (b'{"name":"x","version":"1","name":"y"}', "duplicate"),
    (b'{"name":"x","version":"1","needs_id":[]}', "unknown"),
    (b'{"name":"x","version":"1","lua_api":true}', "lua_api"),
    (b'{"name":"x","version":"1","lua_api":1.0}', "lua_api"),
    (b'{"name":"x","version":"1","changes":"true"}', "boolean"),
    (b'{"name":"x","version":"1","changes":true}', "requires lua_api 3"),
    (b'{"name":"x","version":"1","native":true,"lua_api":2}', "requires lua_api 3"),
    (b'{"name":"x","version":"1","needs_ids":["a","a"]}', "unique"),
    (b'{"name":"x","version":"1","needs_plugins":[1]}', "unique"),
    (b'{"name":"x","version":"1","packs":["../x"]}', "safe relative"),
    (b'{"name":"x","version":"1","packs":["CON.txt"]}', "safe relative"),
    (b'{"name":"x","version":"1","author":"bad\\nname"}', "control"),
    (b'{"name":"x","version":"1","author":"\\ud800"}', "surrogates"),
    (b'{"name":"x","version":"1"} trailing', "Extra data"),
    (b' ' * 65537, "65536"),
], ids=lambda value: "oversized" if isinstance(value, bytes) and len(value) > 200 else None)
def test_manifest_rejected_with_fix(tmp_path, monkeypatch, data, expected):
    monkeypatch.setattr(tools.shutil, "which", lambda name: None)
    write_script(tmp_path / "test")
    (tmp_path / "test" / "script.json").write_bytes(data)
    report = check_repo(tmp_path / "test")
    issue = next(i for i in report["issues"] if i["code"] == "manifest")
    assert expected in issue["message"]
    assert issue["fix"]
    assert not report["ok"]


def test_manifest_limits_and_combined_tiers(tmp_path, monkeypatch):
    monkeypatch.setattr(tools.shutil, "which", lambda name: None)
    folder = write_script(tmp_path / "test", lua_api=3, changes=True, native=True)
    assert check_repo(folder)["ok"]
    doc = {"name": "x", "version": "1", "needs_plugins": [str(i) for i in range(129)]}
    (folder / "script.json").write_text(json.dumps(doc), encoding="utf-8")
    assert "manifest" in codes(check_repo(folder))
    doc = {"name": "a" * 257, "version": "1"}
    (folder / "script.json").write_text(json.dumps(doc), encoding="utf-8")
    assert "manifest" in codes(check_repo(folder))
    doc = {"name": "ä" * 129, "version": "1"}
    (folder / "script.json").write_text(json.dumps(doc), encoding="utf-8")
    assert "manifest" in codes(check_repo(folder))


def test_focused_character_api_levels(tmp_path, monkeypatch):
    monkeypatch.setattr(tools.shutil, "which", lambda name: None)
    read = "local fp = game.focused_player()\n"
    change = 'bsx.on("character_changed", function(e) end)\n'
    assert "lua_api" in codes(check_repo(write_script(tmp_path, read, lua_api=2)))
    assert check_repo(write_script(tmp_path, read, lua_api=3))["ok"]
    assert "lua_api" in codes(check_repo(write_script(tmp_path, change, lua_api=3)))
    assert check_repo(write_script(tmp_path, read + change, lua_api=4, uses=["snapshots"]))["ok"]


def test_api4_uses_satisfies_game_helpers_and_bus(tmp_path, monkeypatch):
    monkeypatch.setattr(tools.shutil, "which", lambda name: None)
    folder = write_script(
        tmp_path / "uses_ok",
        "local p = game.position()\nlocal pp = game.player_position()\nlocal h = bsx.bus.on('x', function() end)\nif h then h:off() end\n",
        lua_api=4,
    )
    doc = {"name": "UsesOk", "version": "1", "lua_api": 4, "uses": ["snapshots", "positions", "bus"]}
    (folder / "script.json").write_text(json.dumps(doc), encoding="utf-8")
    report = check_repo(folder)
    assert report["ok"], report["issues"]
    doc_old = {"name": "UsesOld", "version": "1", "lua_api": 3, "uses": ["positions"]}
    (folder / "script.json").write_text(json.dumps(doc_old), encoding="utf-8")
    assert "manifest" in codes(check_repo(folder))


def test_catalog_missing_unknown_suggested_and_retired(tmp_path, monkeypatch):
    monkeypatch.setattr(tools.shutil, "which", lambda name: None)
    retired = next(s.name for s in repo_db().symbols if s.retired)
    folder = write_script(tmp_path / "test", needs_ids=["WorldSystem::sInstanc", retired])
    report = check_repo(folder)
    assert {"unknown_id", "retired_id"} <= set(codes(report))
    assert "WorldSystem::sInstance" in next(i["message"] for i in report["issues"] if i["code"] == "unknown_id")
    assert "database" in codes(tools.check(folder, tmp_path / "missing"))


def test_direct_ids_helpers_and_tiers_are_checked(tmp_path, monkeypatch):
    monkeypatch.setattr(tools.shutil, "which", lambda name: None)
    source = '''
-- cdal.address("Ignored::Comment") and game.item_info(1)
local note = "game.request.equip(1,2,3)"
local x = cdal.address("WorldSystem::sInstance")
local y = cdal.value("Actor::Components")
local rule = cdal.rule("Game::Update", {set = {{"eax", "set", 1}}})
game.player()
game.request.use_item(1, 2)
game.weather.scale_precipitation(0.5, 0.5)
game.stats.add(0, 1)
mem.write_u32(1, 2)
bsx.save.get("key")
'''
    folder = write_script(tmp_path / "test", source, needs_ids=[])
    report = check_repo(folder)
    messages = "\n".join(i["message"] for i in report["issues"])
    assert {"undeclared_id", "lua_api", "tier"} <= set(codes(report))
    assert "WorldSystem::sInstance" in messages and "Actor::Components" in messages
    assert "ClientRequest::UseItemPacketKind" in messages and "Weather::GetRainIntensity" in messages
    assert "Ignored::Comment" not in messages and "game.item_info" not in messages
    assert any("game.stats.add" in i["message"] and "changes" in i["message"] for i in report["issues"])
    assert any("cdal.rule" in i["message"] and "native" in i["message"] for i in report["issues"])
    assert all(i["fix"] for i in report["issues"])


@pytest.mark.parametrize("helper", [name for name in tools.HELPERS if name.startswith("game.")])
def test_each_game_helper_reports_its_declared_requirements(tmp_path, monkeypatch, helper):
    monkeypatch.setattr(tools.shutil, "which", lambda name: None)
    min_api, _, required = tools.HELPERS[helper]
    folder = write_script(tmp_path / "test", helper + "()", lua_api=max(3, min_api), changes=True, native=True)
    report = check_repo(folder)
    missing = [i["message"].split(" needs ", 1)[1].split(", but", 1)[0]
               for i in report["issues"] if i["code"] == "undeclared_id"]
    assert set(missing) == set(required)
    assert all(i["code"] == "undeclared_id" for i in report["issues"])
    doc = json.loads((folder / "script.json").read_text(encoding="utf-8"))
    doc["needs_ids"] = list(dict.fromkeys(required))
    (folder / "script.json").write_text(json.dumps(doc), encoding="utf-8")
    assert check_repo(folder)["ok"]


def test_abilities_table_calls_check_snapshot_and_approval(tmp_path, monkeypatch):
    monkeypatch.setattr(tools.shutil, "which", lambda name: None)
    bad = write_script(tmp_path / "bad", "game.projectiles.launch_vfx{speed=20}", lua_api=9)
    assert {"lua_api", "tier", "undeclared_id"} <= set(codes(check_repo(bad)))
    damage = write_script(tmp_path / "damage", "game.combat.damage_actor(88, 25, 77)", lua_api=9)
    assert {"lua_api", "tier", "undeclared_id"} <= set(codes(check_repo(damage)))
    bank = write_script(tmp_path / "bank", "game.audio.post_banked('sfx_cast','sfx_magic')", lua_api=9)
    assert {"lua_api", "tier"} <= set(codes(check_repo(bank)))
    read = write_script(tmp_path / "read", "game.targeting.acquire{max_distance=30}", lua_api=10)
    assert "undeclared_id" in codes(check_repo(read))
    for example in ("action_inspector", "arc_beacon"):
        assert check_repo(REPO / "bsx/lua/examples" / example)["ok"]


def test_direct_unknown_retired_and_computed_ids(tmp_path, monkeypatch):
    monkeypatch.setattr(tools.shutil, "which", lambda name: None)
    retired = next(s.name for s in repo_db().symbols if s.retired)
    source = f'''cdal.address("WorldSystem::sInstanc")
cdal.status("{retired}")
cdal.address("WorldSystem::" .. suffix)
'''
    report = check_repo(write_script(tmp_path / "test", source))
    assert {"unknown_id", "retired_id", "dynamic_id"} <= set(codes(report))
    issue = next(i for i in report["issues"] if i["code"] == "unknown_id")
    assert "WorldSystem::sInstance" in issue["message"]
    assert not any('Add "WorldSystem::"' in i["fix"] for i in report["issues"])


def test_tiers_are_independent_and_pack_rule_is_not_an_id(tmp_path, monkeypatch):
    monkeypatch.setattr(tools.shutil, "which", lambda name: None)
    folder = write_script(tmp_path / "test", 'pack:rule("local-site", {})\ngame.stats.add(0, 1)', lua_api=3, native=True)
    report = check_repo(folder)
    assert not any("local-site" in i["message"] for i in report["issues"])
    assert any(i["code"] == "tier" and "changes" in i["message"] for i in report["issues"])
    folder = write_script(tmp_path / "test2", 'ffi.cast("void*", 0)', lua_api=3, changes=True)
    assert any(i["code"] == "tier" and "native" in i["message"] for i in check_repo(folder)["issues"])
    folder = write_script(tmp_path / "test3", 'local sites = cdal.pack("x.cdal")\nsites:rule("site", {})', lua_api=3)
    assert any(i["code"] == "tier" and "native" in i["message"] for i in check_repo(folder)["issues"])
    folder = write_script(tmp_path / "test4", 'board:rule("piece", {})', lua_api=3)
    assert check_repo(folder)["ok"]


def test_checking_helper_availability_does_not_require_ids_or_approval(tmp_path, monkeypatch):
    monkeypatch.setattr(tools.shutil, "which", lambda name: None)
    source = '''if game.stats and game.stats.add then bsx.log("available") end
if game.request and game.request.equip then bsx.log("available") end
'''
    assert check_repo(write_script(tmp_path / "test", source, lua_api=3))["ok"]
    source += '\npcall(game.request.equip, 1, 2, 3)\n'
    report = check_repo(write_script(tmp_path / "test2", source, lua_api=3))
    assert "tier" in codes(report) and "undeclared_id" in codes(report)


def test_hotkey_aliases_settings_and_dynamic_names(tmp_path, monkeypatch):
    monkeypatch.setattr(tools.shutil, "which", lambda name: None)
    source = '''local chord = config.string("Keys", "Chord", "ctrl+f4")
pcall(bsx.hotkey, chord, function() end)
bsx.hotkey("SHIFT + CONTROL + F11", function() end)
cdal.address(computed_id)
'''
    folder = write_script(tmp_path / "test", source, lua_api=3)
    (folder / "settings.ini").write_text("[Keys]\nChord = ctrl + f6\n", encoding="utf-8")
    report = check_repo(folder)
    assert report["ok"]  # Conflicts and computed names are warnings, not load errors.
    assert codes(report).count("hotkey_clash") == 2
    assert "dynamic_id" in codes(report)


def test_hotkey_reassignment_is_not_mistaken_for_old_literal(tmp_path, monkeypatch):
    monkeypatch.setattr(tools.shutil, "which", lambda name: None)
    source = '''local chord = "ctrl+f6"
chord = compute_chord()
bsx.hotkey(chord, function() end)
'''
    report = check_repo(write_script(tmp_path / "test", source))
    assert "dynamic_hotkey" in codes(report)
    assert "hotkey_clash" not in codes(report)


@pytest.mark.parametrize("source", ['local x = "unfinished', 'if true then\nbsx.log("hi")',
                                    'bsx.log({1, 2)', 'repeat\nbsx.log("x")\nend', 'local x ='])
def test_fallback_catches_incomplete_lua(tmp_path, monkeypatch, source):
    monkeypatch.setattr(tools.shutil, "which", lambda name: None)
    report = check_repo(write_script(tmp_path / "test", source))
    assert "syntax" in codes(report)
    assert "partial" in report["syntax"]


def test_fallback_ignores_long_comments_strings_and_handles_blocks(tmp_path, monkeypatch):
    monkeypatch.setattr(tools.shutil, "which", lambda name: None)
    source = '''--[=[ if then " ]=]
local s = [==[ end ( { ]==]
for i = 1, 2 do
    if i == 1 then bsx.log(s) elseif i == 2 then
        repeat i = i - 1 until i == 0
    else do bsx.log("done") end end
end
'''
    assert check_repo(write_script(tmp_path / "test", source))["ok"]


def test_luac_is_invoked_in_parse_only_mode(tmp_path, monkeypatch):
    calls = []
    monkeypatch.setattr(tools.shutil, "which", lambda name: "luac" if name == "luac" else None)
    def run(argv, **kwargs):
        calls.append((argv, kwargs))
        return SimpleNamespace(returncode=1, stdout="", stderr="bad syntax at line 1")
    monkeypatch.setattr(tools.subprocess, "run", run)
    folder = write_script(tmp_path / "test", "local x =")
    report = check_repo(folder)
    assert "syntax" in codes(report) and report["syntax"] == "luac -p"
    assert calls[0][0] == ["luac", "-p", str(folder / "main.lua")]
    assert not calls[0][1].get("shell", False)


def test_cli_json_db_placement_and_exit_code(tmp_path, monkeypatch, capsys):
    monkeypatch.setattr(tools.shutil, "which", lambda name: None)
    folder = tmp_path / "new_mod"
    assert cli.main(["lua-new", str(folder), "--template", "hello", "--name", "My Mod"]) == 0
    capsys.readouterr()
    assert cli.main(["lua-check", str(folder), "--db", str(DB), "--json"]) == 0
    assert json.loads(capsys.readouterr().out)["ok"]
    assert cli.main(["--db", str(tmp_path / "missing"), "lua-check", str(folder), "--json"]) == 1
    assert not json.loads(capsys.readouterr().out)["ok"]
    assert cli.main(["lua-new", str(folder)]) == 1


def test_missing_files_and_invalid_folder_name(tmp_path, monkeypatch):
    monkeypatch.setattr(tools.shutil, "which", lambda name: None)
    assert "folder" in codes(check_repo(tmp_path / "no-such-folder"))
    folder = write_script(tmp_path / "test")
    (folder / "main.lua").unlink()
    assert "source" in codes(check_repo(folder))
    with pytest.raises(ValueError):
        tools.create(tmp_path / "CON", "hello", None)


def test_reserved_hotkeys_come_from_the_guide_table(tmp_path):
    table = tools.reserved_hotkeys()
    assert table["ctrl+shift+f9"] == "inventory_dump"
    assert table["o"] == "arc_beacon"
    assert table["ctrl+shift+f8"] == "outfits" and table["ctrl+f11"] == "waypoints"
    assert table["f10"] == "BSX Overlay" and table["f12"] == "Steam screenshot"
    guide = tmp_path / "README.md"
    guide.write_text("### Example hotkeys\n\n| Example | Default chord | What |\n|---|---|---|\n"
                     "| new_one | Ctrl+Alt+F2 | x |\n\n## Next\n", encoding="utf-8")
    assert tools.reserved_hotkeys(guide)["ctrl+alt+f2"] == "new_one"
    assert tools.reserved_hotkeys(tmp_path / "missing.md") == tools.RESERVED_FALLBACK


def test_local_string_id_counts_as_literal(tmp_path):
    folder = write_script(tmp_path / "local_id", 'local SITE = "Nope::Missing"\ncdal.rule(SITE, {set = {{"eax", "set", 1}}})', lua_api=3, native=True)
    report = check_repo(folder)
    assert "unknown_id" in codes(report) and "dynamic_id" not in codes(report)


def test_string_dump_is_reported_and_patterns_are_not(tmp_path, monkeypatch):
    monkeypatch.setattr(tools.shutil, "which", lambda name: None)
    source = ('local a = string.dump(f)\nlocal b = obj:dump()\nlocal c = string.find("x", "x", 1, true)\n'
              'local d = string.match("x", "x")\nlocal e = ("y"):gsub("y", "z")\n')
    report = check_repo(write_script(tmp_path / "s", source))
    found = [(i["severity"], i["location"]) for i in report["issues"] if i["code"] == "string_function"]
    assert found == [("error", "main.lua:1"), ("warning", "main.lua:2")]
    assert not report["ok"]


def test_api3_events_need_lua_api_3(tmp_path, monkeypatch):
    monkeypatch.setattr(tools.shutil, "which", lambda name: None)
    source = "\n".join(f"bsx.on('{name}', function(e) end)" for name in sorted(tools._API3_EVENTS))
    report = check_repo(write_script(tmp_path / "old", source + "\nbsx.on('hit', function(e) end)", lua_api=2))
    flagged = {i["message"].split()[0] for i in report["issues"] if i["code"] == "lua_api"}
    assert flagged == set(tools._API3_EVENTS)
    report = check_repo(write_script(tmp_path / "new", source, lua_api=3))
    assert "lua_api" not in codes(report)


def test_missing_ids_accepts_the_205_row_ids_for_cached_rows():
    catalog = {n: SimpleNamespace(id=i) for i, n in enumerate(
        ["DefinitionTable::CachedRows", "DefinitionTable::RowEntries", "DefinitionEntry::Row",
         "DefinitionRow::InternalName", "DefinitionEntry::InternalName", "Other"])}
    names = ["DefinitionTable::CachedRows", "DefinitionRow::InternalName", "Other"]
    assert tools.missing_ids(names, catalog, {1, 2, 4, 5}) == []
    assert tools.missing_ids(names, catalog, {1, 4, 5}) == ["DefinitionTable::CachedRows"]
    assert tools.missing_ids(names, catalog, {1, 2, 5}) == ["DefinitionRow::InternalName"]
    assert tools.missing_ids(names, catalog, {0, 3}) == ["Other"]


def test_missing_ids_accepts_cutscene_owner_path():
    owner = ("ClientSequencerStageManager::GetCutsceneHandle", "ReadLockScope::Acquire",
             "Actor::CallTransformSyncSlot40", "ClientTransformSyncActorComponent::StageRef_Release")
    catalog = {n: SimpleNamespace(id=i) for i, n in enumerate(["ClientActor::GetCutsceneHandle", *owner, "Other"])}
    names = ["ClientActor::GetCutsceneHandle", "Other"]
    assert tools.missing_ids(names, catalog, {1, 2, 3, 4, 5}) == []
    for drop_id in (1, 2, 3, 4):
        assert tools.missing_ids(names, catalog, ({1, 2, 3, 4, 5} - {drop_id})) == ["ClientActor::GetCutsceneHandle"]


def test_fix_ids_adds_every_id_the_helpers_need(tmp_path, monkeypatch, capsys):
    monkeypatch.setattr(tools.shutil, "which", lambda name: None)
    source = 'bsx.on("save_loaded", function() local p = game.player() bsx.log(game.stats(p)) end)\n' \
             'bsx.log(cdal.value("Actor::Key"))\n'
    folder = write_script(tmp_path / "test", source, lua_api=2, author="Me", needs_ids=["Actor::Components"])
    report = check_repo(folder)
    assert not report["ok"] and "undeclared_id" in codes(report)
    args = SimpleNamespace(folder=str(folder), db=str(DB), json=False, fix_ids=True)
    assert tools.command_check(args) == 0
    manifest = json.loads((folder / "script.json").read_text(encoding="utf-8"))
    assert list(manifest) == ["name", "version", "lua_api", "author", "needs_ids"]  # order kept
    assert manifest["needs_ids"][0] == "Actor::Components"
    assert set(tools.PLAYER + tools.STATS + ("Actor::Key",)) == set(manifest["needs_ids"])
    assert len(manifest["needs_ids"]) == len(set(manifest["needs_ids"]))
    assert "Added" in capsys.readouterr().out
    assert check_repo(folder)["ok"]
    assert tools.command_check(args) == 0  # nothing left to add


def test_require_needs_a_module_file_and_ffi_needs_native(tmp_path, monkeypatch):
    monkeypatch.setattr(tools.shutil, "which", lambda name: None)
    source = "local u = require('util')\nlocal s = require('lib.Shapes')\nlocal m = require('missing')\n" \
             "local f = require('ffi')\nlocal d = require('data.x')\n"
    folder = write_script(tmp_path / "s", source)
    (folder / "util.lua").write_text("return {}\n", encoding="utf-8")
    (folder / "lib").mkdir()
    (folder / "lib" / "shapes.lua").write_text("return {}\n", encoding="utf-8")
    report = check_repo(folder)
    found = {(i["code"], i["location"]) for i in report["issues"]}
    assert found == {("module_missing", "main.lua:3"), ("tier", "main.lua:4"), ("module_name", "main.lua:5")}
    assert tools.require_path("lib.util") == "lib/util.lua" and tools.require_path("a.b.c.d") is None


def test_api9_helpers_and_examples_pass_check(tmp_path, monkeypatch):
    monkeypatch.setattr(tools.shutil, "which", lambda name: None)
    assert tools.HELPERS["game.blood.status"] == (9, None, ())
    assert tools.HELPERS["game.blood.set_pool_lifetime_scale"] == (9, "changes", ())
    assert tools.HELPERS["game.blood.set_max_body_decals"] == (9, "changes", ())
    for removed in (
        "game.ui.minimap_icon_scale",
        "game.ui.set_minimap_icon_scale",
        "game.ui.minimap_transition_time",
        "game.ui.set_minimap_transition_time",
    ):
        assert removed not in tools.HELPERS

    old = write_script(
        tmp_path / "old_api9",
        "game.blood.set_pool_lifetime_scale(6.0)\ngame.blood.set_max_body_decals(24)\ngame.physics.set_npc_collision(false)\n",
        lua_api=8,
        changes=False,
    )
    rep_old = check_repo(old)
    assert not rep_old["ok"]
    assert {"lua_api", "tier"} <= set(codes(rep_old))

    for name in (
        "camera_gamepad_studio",
        "zero_code_camera_pack",
        "adaptive_hud_demo",
        "zero_code_hud_pack",
        "havok_physics_ragdoll_blood",
        "zero_code_blood_physics_pack",
    ):
        rep = check_repo(REPO / "bsx" / "lua" / "examples" / name)
        assert rep["ok"], f"{name}: {rep['issues']}"


def test_callback_pitfall_warnings_for_i18n_load_and_heavy_frame_calls(tmp_path, monkeypatch):
    monkeypatch.setattr(tools.shutil, "which", lambda name: None)
    bad = write_script(
        tmp_path / "bad_callbacks",
        '''bsx.on("language_changed", function()
    local T = bsx.i18n.load()
end)
bsx.i18n.on_change(function()
    local T2 = bsx.i18n.load()
end)
bsx.on("frame", function()
    local s = bsx.system.info()
    local m = bsx.memory.info()
    config.save()
end)
''',
        lua_api=7,
    )
    rep_bad = check_repo(bad)
    assert rep_bad["ok"]  # static pitfall checks are warnings, not load errors
    bad_codes = codes(rep_bad)
    assert bad_codes.count("i18n_load_in_callback") == 2
    assert bad_codes.count("heavy_call_in_frame") == 3

    clean = write_script(
        tmp_path / "clean_callbacks",
        '''local T = bsx.i18n.load()
bsx.on("language_changed", function()
    bsx.log(T("hello"))
end)
bsx.on("frame", function()
    local now = os.clock()
end)
bsx.every(1000, function()
    local s = bsx.system.info()
    config.save()
end)
''',
        lua_api=7,
    )
    rep_clean = check_repo(clean)
    assert rep_clean["ok"]
    assert "i18n_load_in_callback" not in codes(rep_clean)
    assert "heavy_call_in_frame" not in codes(rep_clean)

    for folder_name in ("crimson_frame", "fastload_qol", "dps_meter"):
        rep = check_repo(REPO / "bsx" / "lua" / "cookbook" / folder_name)
        assert rep["ok"], f"{folder_name}: {rep['issues']}"
        assert "i18n_load_in_callback" not in codes(rep), f"{folder_name}: {rep['issues']}"
        assert "heavy_call_in_frame" not in codes(rep), f"{folder_name}: {rep['issues']}"

