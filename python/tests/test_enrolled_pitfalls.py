"""Tests for bsx_plugin gating, Lua runtime enrollment coverage, site-pack Hub badges, and patch-day pitfall checks."""

from __future__ import annotations

import json
import re
from pathlib import Path

from cdal_tools import cli, mods, patch_day, pitfalls, site, site_hub, sourcedb

REPO = Path(__file__).resolve().parents[2]


def test_bsx_plugin_gating_auto_detect_and_code_roundtrip(tmp_path):
    db = sourcedb.load(REPO / "db")
    symbols = db.by_name()
    src = tmp_path / "plugin"
    src.mkdir()
    (src / "plugin.cpp").write_text(
        "#include <bsx/bsx.h>\n"
        "#include <cdal/cdal.hpp>\n"
        "extern \"C\" __declspec(dllexport) const bsx_plugin_info* bsx_plugin_query() { return nullptr; }\n"
        "// Mount spawner\n"
        "static bool init() { return cdal::require({cdal::ids::WorldSystem::sInstance}); }\n",
        encoding="utf-8",
    )
    assert mods.source_is_bsx_plugin(src) is True
    feats, uses_pack = mods.scan_source(db, src)
    assert not uses_pack and len(feats) == 1
    m = mods.Mod("my-bsx-plugin", "My BSX Plugin", "tester", features=feats, bsx_plugin=True)
    has_val = lambda sid: True
    unchecked = mods.status(m, has_val, symbols, bsx_checked=False)
    checked = mods.status(m, has_val, symbols, bsx_checked=True)
    assert unchecked["status"] == "ok" and unchecked.get("bsx_unchecked") is True
    assert checked["status"] == "ok" and "bsx_unchecked" not in checked
    code = mods.to_code(db, m)
    assert '"bsx_plugin":true' in code
    parsed, errors = mods.from_code(db, code)
    assert not errors and parsed is not None and parsed.bsx_plugin is True


def test_site_pack_mod_renders_pack_unchecked_badge_on_hub():
    tone, label, hover = site_hub._mod_build_label({"status": "ok"}, "ok", has_site_pack=True)
    assert tone == "warn"
    assert label == "IDs met (pack unchecked)"
    assert "site pack" in hover
    # Unchecked BSX and mod_update still take priority over the site-pack caveat.
    tone2, label2, _ = site_hub._mod_build_label({"status": "ok", "bsx_unchecked": True}, "ok", has_site_pack=True)
    assert tone2 == "warn" and label2 == "Awaiting BSX check"
    tone3, label3, _ = site_hub._mod_build_label({"status": "broken", "mod_update": True, "replaced": 1}, "broken", has_site_pack=True)
    assert tone3 == "fail" and label3 == "Needs a mod update"


def test_scan_lua_runtime_ids_and_repo_enrolled_lua_coverage(tmp_path):
    db = sourcedb.load(REPO / "db")
    symbols = db.by_name()
    script_dir = tmp_path / "demo_script"
    script_dir.mkdir()
    (script_dir / "main.lua").write_text(
        "local ui = game.ui.state()\n"
        "local tgt = game.world.target()\n"
        "game.input.set_capture({keyboard = true})\n"
        "game.hud.set_letterbox(0.0)\n",
        encoding="utf-8",
    )
    extra = mods.scan_lua_runtime_ids(script_dir, symbols)
    assert "UiControlManager::GetMenuTimeScale" in extra
    assert "CommonTargetActorComponent::UpdateTargetKey" in extra
    assert "PlatformInput::PollXInput" in extra
    assert "UiControlManager::FindByName" in extra

    # In-repo enrolled BSX Lua mods must declare every CDAL ID used by their backing C++ runtimes.
    enrolled = {m.key: set(m.ids()) for m in mods.load(db)}
    id_re = re.compile(r"cdal::ids::([A-Za-z0-9_:]+)")
    checks = {
        "crimson-frame": ("photo_pose_runtime.cpp", "camera_input_runtime.cpp", "hud_runtime.cpp"),
        "havok-physics-ragdoll-blood": ("blood_physics_runtime.cpp", "combat_anim_runtime.cpp", "havok_powers_runtime.cpp"),
    }
    for key, files in checks.items():
        used: set[str] = set()
        for fname in files:
            txt = (REPO / "bsx" / "lua" / fname).read_text(encoding="utf-8", errors="replace")
            used.update(id_re.findall(txt))
        missing = sorted(used - enrolled[key])
        assert not missing, f"db/mods/{key}.json misses BSX Lua runtime IDs: {missing}"


def test_enrolled_pitfalls_detected_and_surfaced_on_patch_day(capsys):
    active = pitfalls.enrolled_pitfalls(REPO / "db", REPO / "docs" / "pitfalls" / "README.md")
    codes = {item.entry.code: item for item in active}
    assert "PF-172" in codes
    assert "PF-173" in codes
    assert "PF-170" not in codes  # fixed entries stay out of active patch-day review by default
    assert "Player Status Modifier (Updated)" in codes["PF-172"].named_mods
    assert "KC - Live Character Editor (Chromatic Edition)" in codes["PF-172"].named_mods
    assert "Parley - NPC Dialogue Framework" in codes["PF-173"].named_mods

    all_items = pitfalls.enrolled_pitfalls(REPO / "db", REPO / "docs" / "pitfalls" / "README.md", include_fixed=True)
    assert any(item.entry.code == "PF-170" for item in all_items)

    w1 = patch_day.wave1_body(
        "1.0.0.9999", {"previous_build": "1.0.0.4014", "queue": []}, 5000, 5000,
        "exe on disk", "check ok", "lua ok", [], False, None, "report-1.0.0.9999.md",
        enrolled_pitfalls=active,
    )
    assert "### Enrolled-mod pitfalls to review" in w1
    assert "**PF-172**" in w1 and "**PF-173**" in w1
    w2 = patch_day.wave2_body("1.0.0.9999", [], None, "repair-queue-1.0.0.9999.json", enrolled_pitfalls=active)
    assert "### Enrolled-mod pitfalls to review" in w2 and "**PF-172**" in w2

    assert cli.main(["--db", str(REPO / "db"), "enrolled-pitfalls", "--json"]) == 0
    payload = json.loads(capsys.readouterr().out)
    assert any(row["code"] == "PF-172" for row in payload)
