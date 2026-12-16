#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
"""Standalone Linux/Proton BSX Lua script approver.

Matches `python -m cdal_tools bsx-approve` and `tools/bsx-approve.ps1`:
SHA-256 follows the BSX Lua host ("BSX changes v1", every file except top-level
data/ and settings.ini), and enables required INI capabilities in one step.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import stat
import sys
from pathlib import Path

FIELDS = (
    "name", "version", "author", "needs_ids", "needs_plugins", "packs",
    "lua_api", "uses", "requires", "changes", "native", "data_only",
)
CAPABILITIES = {
    "player", "snapshots", "positions", "inventory", "definitions", "world",
    "bus", "ui", "hud", "blood", "physics", "combat", "camera", "photo",
    "server_stats", "server_commands",
}
_SERVER_COMMAND_MARKERS = (
    "game.stats.add", "game.equipment.", "game.world.set_", "game.world.reset_",
    "game.world.teleport", "game.world.snap_to_ground", "game.gameplay.set_",
    "game.movement.set_", "game.camera.set_", "game.camera.reset",
    "game.appearance.set_", "game.appearance.clear_", "game.appearance.apply_preset",
    "game.hooks.add", "game.tweaks.", "game.input.set_capture",
    "game.ui.open_panel", "game.ui.close_panel", "game.ui.set_",
    "game.audio.play", "game.audio.stop", "game.render.set_", "game.render.reset_",
    "game.vfx.", "game.combat.set_", "game.combat.hitstop", "game.combat.clear_",
    "game.buffs.apply", "game.buffs.remove", "game.buffs.clear",
    "game.pet.", "game.vehicle.", "game.inventory.add", "game.inventory.remove",
    "game.actors.add_groggy", "game.actors.apply_impulse",
)
_SNAPSHOT_MARKERS = (
    "game.actors", "game.position", "game.stats.read", "game.in_cutscene",
    "game.player_state", "game.focused_player", "game.player_position", "character_changed",
    "game.world.raycast_", "game.world.map_marker",
    "game.world.target",
)


def nearest(key: str, names) -> str:
    def distance(name):
        row = list(range(len(name) + 1))
        for i, a in enumerate(key.lower()):
            previous, row[0] = row[0], i + 1
            for j, b in enumerate(name.lower()):
                previous, row[j + 1] = row[j + 1], min(row[j] + 1, row[j + 1] + 1, previous + (a != b))
        return row[-1]
    return min(names, key=distance, default="(no declared keys)")


def safe_relative(name: str) -> bool:
    if not name or len(name) > 240:
        return False
    parts = re.split(r"[/\\]", name)
    return len(parts) <= 8 and all(
        0 < len(p) <= 80 and p not in (".", "..") and p[-1] not in ". "
        and re.fullmatch(r"[A-Za-z0-9_. -]+", p)
        and not re.fullmatch(r"CON|PRN|AUX|NUL|COM[0-9]|LPT[0-9]", p.split(".")[0].rstrip().upper())
        for p in parts)


def checked_stat(path: Path):
    s = path.lstat()
    if stat.S_ISLNK(s.st_mode) or getattr(s, "st_file_attributes", 0) & 0x400:
        raise ValueError(f"{path.name}: links/reparse points are refused")
    if not stat.S_ISDIR(s.st_mode) and (not stat.S_ISREG(s.st_mode) or s.st_nlink != 1):
        raise ValueError(f"{path.name}: expected a regular file with one hard link")
    return s


def read_file(path: Path, limit: int) -> bytes:
    before = checked_stat(path)
    if not stat.S_ISREG(before.st_mode) or before.st_size > limit:
        raise ValueError(f"{path.name}: expected a regular file of at most {limit} bytes")
    with path.open("rb") as f:
        data = f.read(limit + 1)
    after = checked_stat(path)
    if len(data) != before.st_size or (before.st_ino, before.st_mtime_ns, before.st_size) != (
            after.st_ino, after.st_mtime_ns, after.st_size):
        raise ValueError(f"{path.name}: changed while reading; retry with editing stopped")
    return data


def snapshot(folder: Path) -> dict[str, bytes]:
    files: dict[str, bytes] = {}
    total = entries = 0
    for parent in reversed((folder, *folder.parents)):
        checked_stat(parent)

    def walk(path: Path, depth: int):
        nonlocal total, entries
        for child in path.iterdir():
            if depth == 0 and child.name.lower() == "data":
                continue
            entries += 1
            relative = child.relative_to(folder).as_posix()
            if entries > 1024 or depth >= 8 or not safe_relative(relative):
                raise ValueError("static snapshot exceeds path/entry limits (1024 entries, 8 levels)")
            s = checked_stat(child)
            if stat.S_ISDIR(s.st_mode):
                walk(child, depth + 1)
            else:
                files[relative] = read_file(child, 8 * 1024 * 1024 - total)
                total += len(files[relative])

    walk(folder, 0)
    return files


def fingerprint(files: dict[str, bytes]) -> str:
    digest = hashlib.sha256(b"BSX changes v1\n")
    for name in sorted(n for n in files if n.lower() != "settings.ini"):
        encoded, data = name.encode("utf-8"), files[name]
        digest.update(len(encoded).to_bytes(8, "little"))
        digest.update(encoded)
        digest.update(len(data).to_bytes(8, "little"))
        digest.update(data)
    return digest.hexdigest()


def manifest(data: bytes) -> dict:
    def pairs(items):
        result = {}
        for key, value in items:
            if key in result:
                raise ValueError(f"duplicate manifest key '{key}'")
            result[key] = value
        return result

    if len(data) > 65536:
        raise ValueError("script.json: expected at most 65536 bytes")
    obj = json.loads(data.decode("utf-8"), object_pairs_hook=pairs)
    if not isinstance(obj, dict):
        raise ValueError("script.json: expected an object")

    def string(value):
        return isinstance(value, str) and 0 < len(value.encode("utf-8")) <= 256 and all(32 <= ord(c) != 127 for c in value)

    for key, value in obj.items():
        if key not in FIELDS:
            raise ValueError(f"unknown manifest key '{key}'; nearest valid key is '{nearest(key, FIELDS)}'")
        if key in ("name", "version", "author") and not string(value):
            raise ValueError(f"{key}: expected a nonempty UTF-8 string, at most 256 bytes, no controls")
        if key in ("changes", "native", "data_only") and type(value) is not bool:
            raise ValueError(f"{key}: expected boolean true or false")
        if key == "lua_api" and (type(value) is not int or value not in range(1, 11)):
            raise ValueError("lua_api: expected integer 1..10")
        if key in ("needs_ids", "needs_plugins", "packs", "uses", "requires"):
            if (not isinstance(value, list) or len(value) > 128 or not all(string(v) for v in value)
                    or len(set(value)) != len(value)):
                raise ValueError(f"{key}: expected at most 128 unique nonempty strings (256 bytes each)")
            if key == "packs" and not all(safe_relative(v) for v in value):
                raise ValueError("packs: expected safe relative paths inside the script folder")
            if key == "requires" and not all("/" not in v and "\\" not in v and safe_relative(v) for v in value):
                raise ValueError("requires: expected script folder names without slashes")
    if not all(key in obj for key in ("name", "version")):
        raise ValueError("name and version are required nonempty strings")
    api = obj.get("lua_api", 1)
    if (obj.get("changes") or obj.get("native")) and api < 3:
        raise ValueError("changes/native requires lua_api 3+")
    uses = obj.get("uses") or []
    if uses and api < 4:
        raise ValueError("uses requires lua_api 4")
    if obj.get("requires") and api < 4:
        raise ValueError("requires requires lua_api 4")
    if obj.get("data_only") and (api < 4 or not obj.get("changes", False)):
        raise ValueError("data_only requires lua_api 4+ and changes: true")
    if len(uses) > 32:
        raise ValueError("uses: allows at most 32 capabilities")
    for cap in uses:
        if cap not in CAPABILITIES:
            raise ValueError(f"unknown uses capability '{cap}'; nearest valid capability is '{nearest(cap, tuple(CAPABILITIES))}'")
        if cap in ("server_stats", "server_commands") and not obj.get("changes", False):
            raise ValueError(f"uses '{cap}' requires changes: true")
    return obj


def detect_script_capabilities(obj: dict, files: dict[str, bytes]) -> set[str]:
    caps: set[str] = set()
    uses = set(obj.get("uses", []) or [])
    has_tweaks = any(name.lower() == "tweaks.json" for name in files)
    lua_text = "\n".join(
        data.decode("utf-8", errors="replace")
        for name, data in files.items()
        if name.lower().endswith(".lua")
    )
    if (obj.get("data_only") or has_tweaks
            or bool(uses & {"server_commands", "server_stats", "combat"})
            or any(m in lua_text for m in _SERVER_COMMAND_MARKERS)):
        caps.add("Lua.ServerCommands")
    if bool(uses & {"snapshots", "positions", "player"}) or any(m in lua_text for m in _SNAPSHOT_MARKERS):
        caps.add("Lua.SnapshotProvider")
    if "ui" in uses or "bsx.ui" in lua_text or "bsx.draw" in lua_text:
        caps.add("Overlay.Enabled")
    if "bsx.save" in lua_text:
        caps.add("BSX.CoSave")
    if "gamepad" in uses or 'bsx.on("gamepad"' in lua_text or "bsx.on('gamepad'" in lua_text:
        caps.add("BSX.Gamepad")
    return caps


def _read_ini_text(path: Path) -> tuple[str, bool]:
    if not path.exists():
        return "", False
    raw = path.read_bytes()
    if raw.startswith(b"\xff\xfe"):
        return raw.decode("utf-16"), True
    return raw.decode("utf-8-sig", errors="replace"), False


def _get_ini_value(text: str, section: str, key: str, *, case_insensitive_key: bool = False) -> str | None:
    current = None
    val = None
    for line in text.splitlines():
        t = line.strip()
        if t.startswith("[") and t.endswith("]"):
            current = t[1:-1].strip()
            continue
        if current is None or current.lower() != section.lower() or "=" not in t:
            continue
        k, _, rest = t.partition("=")
        k_clean = k.strip()
        if case_insensitive_key:
            if k_clean.lower() == key.lower() and val is None:
                val = rest.split(";", 1)[0].split("#", 1)[0].strip()
        elif k_clean == key:
            val = rest.strip()
    return val


def set_ini_values(text: str, values: dict[tuple[str, str], str], *, case_insensitive_keys: bool = False) -> str:
    lines = text.splitlines()
    pending = dict(values)
    section, last_line = "", {}
    out: list[str] = []
    for line in lines:
        stripped = line.strip(" \t")
        if stripped.startswith("[") and stripped.endswith("]"):
            section = stripped[1:-1].strip(" \t")
            last_line[section.lower()] = len(out)
            out.append(line)
            continue
        key, sep, _ = stripped.partition("=")
        k_clean = key.strip(" \t")
        match = next((
            p for p in pending
            if sep and stripped[:1] not in ";#"
            and p[0].lower() == section.lower()
            and (p[1].lower() == k_clean.lower() if case_insensitive_keys else p[1] == k_clean)
        ), None)
        if match:
            out.append(k_clean + "=" + pending.pop(match))
        else:
            out.append(line)
        if stripped and stripped[0] not in ";#":
            last_line[section.lower()] = len(out) - 1
    for (sec, key), value in pending.items():
        at = last_line.get(sec.lower())
        if at is None:
            if out and out[-1].strip():
                out.append("")
            out.append(f"[{sec}]")
            last_line[sec.lower()] = len(out) - 1
            at = len(out) - 1
        out.insert(at + 1, f"{key}={value}")
        last_line = {s: (i + 1 if i > at else i) for s, i in last_line.items()}
        last_line[sec.lower()] = at + 1
    return "\n".join(out) + "\n"


def _write_ini_utf8(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_name(path.name + ".tmp")
    tmp.write_bytes(text.encode("utf-8"))
    tmp.replace(path)


def ask_yes(prompt: str) -> bool:
    try:
        return input(prompt).strip().lower() in ("y", "yes")
    except (EOFError, KeyboardInterrupt):
        print()
        return False


def approve(bin64: Path, names: list[str], ask=None, log=print) -> int:
    bsx = bin64 / "BSX"
    scripts = bsx / "scripts"
    folders = sorted(p for p in scripts.iterdir() if p.is_dir()) if scripts.is_dir() else []
    wanted = {n.lower() for n in names}
    chosen = [p for p in folders if "*" in wanted or p.name.lower() in wanted]
    for n in wanted - {"*"} - {p.name.lower() for p in chosen}:
        log(f"No script folder named {n} in {scripts}.")

    lua_ini_path = bsx / "plugins" / "BSX.Lua.dll.ini"
    lua_text, lua_utf16 = _read_ini_text(lua_ini_path)
    overlay_dll_exists = (bsx / "plugins" / "BSX.Overlay.dll").is_file()
    overlay_ini_path = bsx / "plugins" / "BSX.Overlay.dll.ini"
    overlay_text, overlay_utf16 = _read_ini_text(overlay_ini_path)
    core_ini_path = bsx / "bsx.ini"
    core_text, _ = _read_ini_text(core_ini_path)

    values: dict[tuple[str, str], str] = {}
    approved = 0
    cap_requesters: dict[str, list[str]] = {}
    for folder in chosen:
        try:
            if not safe_relative(folder.name):
                raise ValueError("unsafe script folder name")
            files = snapshot(folder)
            obj = manifest(next((d for n, d in files.items() if n.lower() == "script.json"), b""))
        except (OSError, ValueError, UnicodeError, RecursionError) as error:
            log(f"{folder.name}: not approved: {error}")
            continue
        tiers = [t for f, t in (("changes", "Changes"), ("native", "Native")) if obj.get(f)]
        digest = fingerprint(files)
        script_active = not tiers
        if tiers:
            already = not lua_utf16 and all(
                _get_ini_value(lua_text, tier, folder.name) == "1"
                and _get_ini_value(lua_text, tier + ".SHA256", folder.name) == digest
                for tier in tiers
            )
            if already and "*" in wanted:
                script_active = True
            else:
                log(f"{folder.name}: {obj['name']} {obj['version']}" + (f" by {obj['author']}" if obj.get("author") else ""))
                if "Native" in tiers:
                    log("  Native tier: the script runs with full access, like a DLL mod. Approve it only if you trust its author.")
                else:
                    log("  Changes tier: the script may change the game through BSX Lua's checked helpers.")
                for name in sorted(files):
                    if name.lower() != "settings.ini":
                        log(f"  {name} ({len(files[name])} bytes)")
                log(f"  SHA-256 {digest}")
                if ask is not None and not ask(f"Approve {folder.name}? [y/N] "):
                    log(f"{folder.name}: not approved.")
                else:
                    for tier in tiers:
                        values[(tier, folder.name)] = "1"
                        values[(tier + ".SHA256", folder.name)] = digest
                    approved += 1
                    script_active = True
        elif "*" not in wanted:
            log(f"{folder.name}: needs no approval (it only reads the game).")

        if script_active:
            for cap in sorted(detect_script_capabilities(obj, files)):
                cap_requesters.setdefault(cap, []).append(folder.name)

    cap_specs = (
        ("Lua.ServerCommands", lua_ini_path, "Lua", "ServerCommands",
         _get_ini_value(lua_text, "Lua", "ServerCommands") == "1",
         "gameplay, world, combat, and tweaks.json changes ([Lua] ServerCommands=1)"),
        ("Lua.SnapshotProvider", lua_ini_path, "Lua", "SnapshotProvider",
         _get_ini_value(lua_text, "Lua", "SnapshotProvider") != "0",
         "read-only actor, position, and raycast snapshots ([Lua] SnapshotProvider=1)"),
        ("Overlay.Enabled", overlay_ini_path, "Overlay", "Enabled",
         (not overlay_dll_exists) or (_get_ini_value(overlay_text, "Overlay", "Enabled") == "1"),
         "in-game F10 overlay, HUDs, and mod UIs ([Overlay] Enabled=1, Experimental preview)"),
        ("BSX.CoSave", core_ini_path, "BSX", "CoSave",
         _get_ini_value(core_text, "BSX", "CoSave", case_insensitive_key=True) == "1",
         "per-save slot storage for bsx.save ([BSX] CoSave=1)"),
        ("BSX.Gamepad", core_ini_path, "BSX", "Gamepad",
         _get_ini_value(core_text, "BSX", "Gamepad", case_insensitive_key=True) == "1",
         "controller button hotkeys ([BSX] Gamepad=1)"),
    )
    overlay_values: dict[tuple[str, str], str] = {}
    core_values: dict[tuple[str, str], str] = {}
    for cap_key, target_path, sec, ini_key, is_ok, desc in cap_specs:
        reqs = cap_requesters.get(cap_key, [])
        if not reqs or is_ok:
            continue
        req_str = ", ".join(reqs)
        log(f"Capability {sec}.{ini_key}=1 needed by {req_str}: enables {desc}.")
        if ask is not None and not ask(f"Enable {ini_key}=1 in {target_path.name}? [y/N] "):
            log(f"  {sec}.{ini_key} left unchanged.")
            continue
        if target_path == lua_ini_path:
            values[(sec, ini_key)] = "1"
        elif target_path == overlay_ini_path:
            overlay_values[(sec, ini_key)] = "1"
        else:
            core_values[(sec, ini_key)] = "1"

    wrote_any = False
    if values or lua_utf16:
        new_lua = set_ini_values(lua_text, values) if values else lua_text
        _write_ini_utf8(lua_ini_path, new_lua)
        wrote_any = True
        if lua_utf16:
            log("BSX.Lua.dll.ini was UTF-16, which BSX can't read: saved it as UTF-8.")
    if overlay_values or overlay_utf16:
        new_ov = set_ini_values(overlay_text, overlay_values) if overlay_values else overlay_text
        _write_ini_utf8(overlay_ini_path, new_ov)
        wrote_any = True
        if overlay_utf16:
            log("BSX.Overlay.dll.ini was UTF-16, which BSX can't read: saved it as UTF-8.")
    if core_values:
        new_core = set_ini_values(core_text, core_values, case_insensitive_keys=True)
        _write_ini_utf8(core_ini_path, new_core)
        wrote_any = True

    if values or wrote_any:
        log(f"Wrote {approved} script approval(s) and updated BSX settings. Restart the game to load them. "
            "A change to a script's files (other than settings.ini and data/) needs a new approval.")
    else:
        log("Everything installed is already approved and configured.")
    return approved


def default_bin64() -> Path | None:
    here = Path(os.path.abspath(__file__)).parent
    if here.name.lower() == "bsx":
        return here.parent
    if (here / "BSX" / "plugins" / "BSX.Lua.dll").is_file():
        return here
    cwd = Path(os.path.abspath(os.getcwd()))
    if (cwd / "BSX" / "plugins" / "BSX.Lua.dll").is_file():
        return cwd
    return None


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(
        description="Approve BSX Lua scripts and enable the INI capabilities they need.")
    parser.add_argument("--bin64", type=Path, help="Crimson Desert bin64 folder (default: script folder / current directory)")
    parser.add_argument("--script", action="append", default=[], metavar="FOLDER", help="only this script folder (repeatable)")
    parser.add_argument("--all", action="store_true", help="approve every script folder")
    parser.add_argument("--yes", action="store_true", help="skip questions (automated runs only)")
    parser.add_argument("scripts", nargs="*", metavar="FOLDER", help="script folder name(s); with none, all are inspected")
    args = parser.parse_args(argv)

    if args.all and (args.script or args.scripts):
        parser.error("--all cannot be combined with script folder names")
    names = args.script + args.scripts
    if args.all or not names:
        names = ["*"]
    bin64 = args.bin64 if args.bin64 is not None else default_bin64()
    if bin64 is None:
        print("Cannot find the game bin64 folder. Pass --bin64 <folder> (the folder containing BSX).", file=sys.stderr)
        return 3
    bin64 = Path(os.path.abspath(bin64.expanduser()))
    bsx = bin64 / "BSX"
    if not (bsx / "plugins" / "BSX.Lua.dll").is_file():
        print(f"BSX Lua is not installed in {bsx} (no plugins/BSX.Lua.dll). Install the BSX zip first.", file=sys.stderr)
        return 3
    if not (bsx / "scripts").is_dir():
        print(f"No scripts folder in {bsx}: there is nothing to approve.", file=sys.stderr)
        return 3
    ask = None if args.yes else ask_yes
    approve(bin64, names, ask)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
