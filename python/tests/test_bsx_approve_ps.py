# SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
"""tools/bsx-approve.ps1 and tools/bsx-approve.py are the players' copies of `cdal_tools bsx-approve`.
This checks that both keep the same approval-hash rules, INI settings, and capability markers as the
Python tool and the host."""
import importlib.util
from pathlib import Path

from cdal_tools import bsx_doctor

ROOT = Path(__file__).resolve().parents[2]
PS = (ROOT / "tools" / "bsx-approve.ps1").read_text(encoding="utf-8")
PY = (ROOT / "tools" / "bsx-approve.py").read_text(encoding="utf-8")


def _load_standalone_py():
    spec = importlib.util.spec_from_file_location("standalone_bsx_approve", ROOT / "tools" / "bsx-approve.py")
    assert spec and spec.loader
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def test_same_hash_rules_as_the_host():
    host = (ROOT / "bsx" / "lua" / "filesystem.cpp").read_text(encoding="utf-8")
    assert 'append("BSX changes v1\\n")' in host
    assert '"BSX changes v1`n"' in PS
    assert 'b"BSX changes v1\\n"' in PY
    assert '_stricmp(name.c_str(), "settings.ini") == 0' in host and '-ine "settings.ini"' in PS and '"settings.ini"' in PY
    assert '_stricmp(relative.c_str(), "data") == 0' in host and '$child.Name -ieq "data"' in PS and '"data"' in PY
    assert "8 * 1024 * 1024" in host and "8MB" in PS and "8 * 1024 * 1024" in PY and "1024" in PS
    assert "ReparsePoint" in PS and "FILE_ATTRIBUTE_REPARSE_POINT" in host and "S_ISLNK" in PY
    # little-endian 64-bit lengths before each name and each file
    assert PS.count("[BitConverter]::GetBytes([uint64]") == 2
    assert PY.count('.to_bytes(8, "little")') == 2


def test_same_ini_and_tiers_as_python():
    doctor = (ROOT / "python" / "cdal_tools" / "bsx_doctor.py").read_text(encoding="utf-8")
    assert '"BSX.Lua.dll.ini"' in doctor and "plugins\\BSX.Lua.dll.ini" in PS and '"BSX.Lua.dll.ini"' in PY
    assert '(tier + ".SHA256", folder.name)' in doctor and 'section = "$tier.SHA256"' in PS and '(tier + ".SHA256", folder.name)' in PY
    assert '"Changes"' in PS and '"Native"' in PS and '"Changes"' in PY and '"Native"' in PY
    # all three save a UTF-16 BSX.Lua.dll.ini as UTF-8: BSX reads plugin INIs as UTF-8 only
    note = "was UTF-16, which BSX can't read: saved it as UTF-8."
    assert note in PS and note in doctor and note in PY
    assert "[Text.Encoding]::Unicode.GetBytes" not in PS


def test_the_bsx_zip_ships_it():
    release = (ROOT / ".github" / "workflows" / "release.yml").read_text(encoding="utf-8")
    assert 'Copy-Item "tools/Approve BSX scripts.cmd", tools/bsx-approve.ps1, tools/Approve_BSX_scripts.sh, tools/bsx-approve.py pkg/bsx/BSX/' in release
    cmd = (ROOT / "tools" / "Approve BSX scripts.cmd").read_bytes()
    assert b"\r\n" in cmd and b'"%~dp0bsx-approve.ps1"' in cmd
    sh = (ROOT / "tools" / "Approve_BSX_scripts.sh").read_bytes()
    assert sh.startswith(b"#!/usr/bin/env bash\n") and b"\r\n" not in sh and b'"${HERE}/bsx-approve.py"' in sh
    py_bytes = (ROOT / "tools" / "bsx-approve.py").read_bytes()
    assert py_bytes.startswith(b"#!/usr/bin/env python3\n") and b"\r\n" not in py_bytes


def test_ps1_capability_markers_match_python():
    doctor = (ROOT / "python" / "cdal_tools" / "bsx_doctor.py").read_text(encoding="utf-8")
    for key in ("Lua.ServerCommands", "Lua.SnapshotProvider", "Overlay.Enabled", "BSX.CoSave", "BSX.Gamepad"):
        assert key in doctor and key in PS and key in PY
    for leaf in ("BSX.Overlay.dll.ini", "bsx.ini"):
        assert leaf in doctor and leaf in PS and leaf in PY
    standalone = _load_standalone_py()
    assert set(standalone.FIELDS) == set(bsx_doctor.FIELDS)
    assert set(standalone.CAPABILITIES) == set(bsx_doctor.CAPABILITIES)
    assert tuple(standalone._SERVER_COMMAND_MARKERS) == tuple(bsx_doctor._SERVER_COMMAND_MARKERS)
    assert tuple(standalone._SNAPSHOT_MARKERS) == tuple(bsx_doctor._SNAPSHOT_MARKERS)


def test_standalone_py_approves_and_enables_caps(tmp_path):
    standalone = _load_standalone_py()
    bsx = tmp_path / "BSX"
    (bsx / "plugins").mkdir(parents=True)
    (bsx / "plugins" / "BSX.Lua.dll").write_bytes(b"")
    (bsx / "plugins" / "BSX.Overlay.dll").write_bytes(b"")
    # UTF-16 INI must be rewritten as UTF-8.
    (bsx / "plugins" / "BSX.Lua.dll.ini").write_bytes("[Lua]\r\nHotReload=1\r\n".encode("utf-16"))
    mod = bsx / "scripts" / "demo"
    mod.mkdir(parents=True)
    (mod / "script.json").write_text(
        '{"name":"Demo","version":"1.0","lua_api":9,"changes":true,"uses":["ui","server_commands"]}\n',
        encoding="utf-8",
    )
    (mod / "main.lua").write_text('bsx.ui.hud("Demo", { solo = true })\nbsx.save.write("k", "v")\n', encoding="utf-8")
    (mod / "settings.ini").write_text("[General]\nA=1\n", encoding="utf-8")
    (mod / "data").mkdir()
    (mod / "data" / "ignore.txt").write_text("ignored", encoding="utf-8")

    rc = standalone.main(["--bin64", str(tmp_path), "--yes"])
    assert rc == 0
    expected_digest = bsx_doctor.fingerprint(bsx_doctor.snapshot(mod))
    lua_ini = (bsx / "plugins" / "BSX.Lua.dll.ini").read_bytes()
    assert not lua_ini.startswith(b"\xff\xfe")
    lua_text = lua_ini.decode("utf-8")
    assert "demo=1" in lua_text and f"demo={expected_digest}" in lua_text and "ServerCommands=1" in lua_text
    assert "Enabled=1" in (bsx / "plugins" / "BSX.Overlay.dll.ini").read_text(encoding="utf-8")
    assert "CoSave=1" in (bsx / "bsx.ini").read_text(encoding="utf-8")
