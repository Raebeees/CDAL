"""CDAL Studio's Rust port scan (`cdal-studio scan --json`) must report what `port-scan` reports.

Skipped when cdal-studio isn't built (`cargo build -p cdal-studio-cli` at the repository root)."""
from __future__ import annotations

import importlib.util
import json
import os
import subprocess
from pathlib import Path

import pytest

from cdal_tools import port_scan, sourcedb

ROOT = Path(__file__).resolve().parents[2]
EXE_NAME = "cdal-studio.exe" if os.name == "nt" else "cdal-studio"
EXE = next((p for p in (ROOT / "target" / "debug" / EXE_NAME, ROOT / "target" / "release" / EXE_NAME) if p.is_file()), None)

pytestmark = pytest.mark.skipif(EXE is None, reason="cdal-studio is not built")


def _norm():
    spec = importlib.util.spec_from_file_location("studio_parity", ROOT / "studio" / "tests" / "parity.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod.norm_py


def _fake_mod(tmp: Path) -> None:
    """A mod source with a CDAL signature, a hardcoded CDAL address, an unknown pattern and MinHook calls."""
    ids = json.loads((ROOT / "docs" / "reference" / "ids.json").read_text(encoding="utf-8"))
    rows = ids["ids"] if isinstance(ids, dict) else ids
    sig = next(r for r in rows if r.get("signatures") and not r.get("retired"))
    pattern = sig["signatures"][0]["pattern"]
    rva = next(v["value"] for r in rows for v in (r.get("builds") or {}).values()
               if isinstance(v, dict) and isinstance(v.get("value"), str) and r["kind"] != "offset")
    src = tmp / "src"
    src.mkdir()
    (src / "dllmain.cpp").write_text(
        "#include <windows.h>\n#include <MinHook.h>\n"
        f'static const char* kSig = "{pattern}";\n'
        'static const char* kOther = "48 8B 05 ?? ?? ?? ?? 48 85 C0 74 0A";\n'
        '// static const char* kOld = "48 8B 05 ?? ?? ?? ?? 48 85 C0 74 0B";  MH_Initialize();\n'
        '#define kDef "48 8B 05 ?? ?? ?? ?? 48 85 C0 74 0C"\n'
        f"static const uintptr_t kAddr = {rva};\n"
        "BOOL APIENTRY DllMain(HMODULE m, DWORD r, LPVOID) {\n"
        "  if (r == DLL_PROCESS_ATTACH) { MH_Initialize(); MH_CreateHook(nullptr, nullptr, nullptr); }\n"
        "  return TRUE;\n}\n",
        encoding="utf-8",
    )
    (tmp / "minhook").mkdir()
    (tmp / "minhook" / "hook.c").write_text("void MH_Initialize(void) {}\n", encoding="utf-8")
    from test_tools import _cdal_build_mod, _two_part_mod
    _two_part_mod(tmp / "parts")
    _cdal_build_mod(tmp / "both-builds")


@pytest.mark.parametrize("folder", ["fake", "examples", "bsx/examples"])
def test_scan_matches_python(folder, tmp_path):
    if folder == "fake":
        _fake_mod(tmp_path)
        path = tmp_path
    else:
        path = ROOT / folder
    norm = _norm()
    py = norm(json.loads(port_scan.to_json(port_scan.scan(sourcedb.load(ROOT / "db"), str(path)))))
    out = subprocess.run([str(EXE), "scan", str(path), "--json", "--catalog", str(ROOT / "docs" / "reference" / "ids.json")],
                         check=True, capture_output=True, text=True, encoding="utf-8").stdout
    rs = norm(json.loads(out))
    assert rs == py
    if folder == "fake":
        assert py["patterns"] and py["hooks"] and len(py["binaries"]) == 7
        assert len(py["left_out"]) == 4 and len(py["copies"]) == 1


def test_enrollment_code_matches_python(tmp_path, capsys):
    """`cdal-studio enroll --code` prints the same bytes as `cdal enroll --code`: the Discord form reads either."""
    from cdal_tools import cli

    src = tmp_path / "src"
    src.mkdir()
    (src / "mod.cpp").write_text(
        "#include <cdal/cdal.hpp>\n"
        "// Fast travel\n"
        "static bool a() { return cdal::require({cdal::ids::WorldSystem::sInstance, cdal::ids::Game::Update}); }\n"
        "// Équipement\n"
        "static bool b() { return cdal::require({cdal::ids::ClientEquipment::Equip}); }\n"
        "// not this comment: the declaration names it\n"
        "static bool c() { return g_hud.require({cdal::ids::StatEntry::Current}); }\n", encoding="utf-8")
    (src / "features.h").write_text("static cdal::Feature g_hud{kOwner, \"HUD\"};\n", encoding="utf-8")
    args = ["--name", "Parity \"Mod\"", "--author", "someone", "--nexus", "https://www.nexusmods.com/crimsondesert/mods/9"]
    assert cli.main(["--db", str(ROOT / "db"), "enroll", *args, "--source", str(src), "--code"]) == 0
    py = capsys.readouterr().out.strip()
    rs = subprocess.run([str(EXE), "enroll", str(src), *args, "--code",
                         "--catalog", str(ROOT / "docs" / "reference" / "ids.json")],
                        check=True, capture_output=True, text=True, encoding="utf-8").stdout.strip()
    assert rs == py and py.startswith("CDAL-ENROLL-1:")

    # --public-ids produces identical CDAL-ENROLL-1 output in Python and Rust.
    assert cli.main(["--db", str(ROOT / "db"), "enroll", *args, "--source", str(src), "--public-ids", "--code"]) == 0
    py_pub = capsys.readouterr().out.strip()
    rs_pub = subprocess.run([str(EXE), "enroll", str(src), *args, "--public-ids", "--code",
                             "--catalog", str(ROOT / "docs" / "reference" / "ids.json")],
                            check=True, capture_output=True, text=True, encoding="utf-8").stdout.strip()
    assert rs_pub == py_pub and '"public_ids":true' in py_pub

    # --bsx-plugin produces identical CDAL-ENROLL-1 output in Python and Rust.
    assert cli.main(["--db", str(ROOT / "db"), "enroll", *args, "--source", str(src), "--bsx-plugin", "--code"]) == 0
    py_bsx = capsys.readouterr().out.strip()
    rs_bsx = subprocess.run([str(EXE), "enroll", str(src), *args, "--bsx-plugin", "--code",
                             "--catalog", str(ROOT / "docs" / "reference" / "ids.json")],
                            check=True, capture_output=True, text=True, encoding="utf-8").stdout.strip()
    assert rs_bsx == py_bsx and '"bsx_plugin":true' in py_bsx


def test_dual_build_scan_parity(tmp_path):
    """Python port-scan and Rust cdal-studio scan agree on .rc preprocessing, .uibin, system-DLL arrays,
    skipped packaging folders, and GetProcAddress system-DLL MH_CreateHook calls."""
    from test_tools import _dual_build_fp_mod

    _dual_build_fp_mod(tmp_path)
    norm = _norm()
    py = norm(json.loads(port_scan.to_json(port_scan.scan(sourcedb.load(ROOT / "db"), str(tmp_path)))))
    out = subprocess.run([str(EXE), "scan", str(tmp_path), "--json", "--catalog", str(ROOT / "docs" / "reference" / "ids.json")],
                         check=True, capture_output=True, text=True, encoding="utf-8").stdout
    rs = norm(json.loads(out))
    assert rs == py
    assert py["patterns"] == []
    assert [h[1] for h in py["hooks"]] == [12, 13, 16, 19, 21]
    assert [h[2] for h in py["hooks"][:3]] == ["MinHook hook on a DLL export"] * 3


def test_pinned_addresses_code_and_scan_parity(tmp_path, capsys):
    """PF-166: Python and Rust agree on PE-timestamp pin detection in port-scan and pinned_addresses in enroll --code."""
    from cdal_tools import cli

    src = tmp_path / "hybrid"
    src.mkdir()
    (src / "mod.cpp").write_text(
        "#include <cdal/cdal.hpp>\n"
        "// Core\n"
        "static bool a() { return cdal::require({cdal::ids::WorldSystem::sInstance}); }\n",
        encoding="utf-8",
    )
    (src / "next_pins.hpp").write_text(
        "// 0x6B22B315 in comment\n"
        "static constexpr unsigned kPins[] = { 0x6B22B315u };\n",
        encoding="utf-8",
    )
    (src / "pack.json").write_text(
        '{"name":"demo","reference":{"build":"1.0.0.4084","pe_timestamp":"0x6B22B315","size_of_image":"0x1000"}}\n',
        encoding="utf-8",
    )

    norm = _norm()
    py_scan = norm(json.loads(port_scan.to_json(port_scan.scan(sourcedb.load(ROOT / "db"), str(src)))))
    rs_scan = norm(json.loads(subprocess.run(
        [str(EXE), "scan", str(src), "--json", "--catalog", str(ROOT / "docs" / "reference" / "ids.json")],
        check=True, capture_output=True, text=True, encoding="utf-8",
    ).stdout))
    assert rs_scan == py_scan
    assert [(b[0], b[1], b[2], b[3]) for b in py_scan["binaries"]] == [("next_pins.hpp", 2, "pin", "1.0.0.4084")]

    args = ["--name", "Hybrid Parity", "--author", "someone"]
    assert cli.main(["--db", str(ROOT / "db"), "enroll", *args, "--source", str(src), "--code"]) == 0
    py_code = capsys.readouterr().out.strip()
    rs_code = subprocess.run(
        [str(EXE), "enroll", str(src), *args, "--code", "--catalog", str(ROOT / "docs" / "reference" / "ids.json")],
        check=True, capture_output=True, text=True, encoding="utf-8",
    ).stdout.strip()
    assert rs_code == py_code and '"pinned_addresses":true' in py_code


def test_overlay_wrappers_rc_non_pe_and_sysdir_parity(tmp_path):
    """PF-169: Python port-scan and Rust cdal-studio scan agree on non-PE .rc data bins,
    GetSystemDirectory+append system DLL loads, and non-game hook/vtable wrappers."""
    from test_tools import _overlay_fp_mod

    _overlay_fp_mod(tmp_path)
    norm = _norm()
    py = norm(json.loads(port_scan.to_json(port_scan.scan(sourcedb.load(ROOT / "db"), str(tmp_path)))))
    rs = norm(json.loads(subprocess.run(
        [str(EXE), "scan", str(tmp_path), "--json", "--catalog", str(ROOT / "docs" / "reference" / "ids.json")],
        check=True, capture_output=True, text=True, encoding="utf-8",
    ).stdout))
    assert rs == py
    assert [b[1] for b in py["binaries"] if b[2] == "embed"] == [3, 4, 5, 6]
    assert [b[1] for b in py["binaries"] if b[2] == "load"] == [9, 11, 13]
