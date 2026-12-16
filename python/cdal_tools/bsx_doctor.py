# SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
"""Read-only BSX installation checks. Never imports/loads a DLL or runs Lua."""
from __future__ import annotations

import hashlib
import json
import re
import stat
from pathlib import Path


LANGUAGES = (
    "ENG", "GER", "FRE", "SPA-ES", "SPA-MX", "ITA", "POL", "POR-BR",
    "RUS", "TUR", "JPN", "KOR", "ZHO-CN", "ZHO-TW", "ARA",
)
CORE = {"Delay": (0, 3600), "SafeMode": (0, 1), "Keys": (0, 1), "Gamepad": (0, 1),
        "EarlySaveLoad": (0, 1), "EarlySaveLoaded": (0, 1), "CompletionTrace": (0, 1),
        "StatChange": (0, 1), "StatChangePlayerOnly": (0, 1), "CombatEvents": (0, 1),
        "WorldReady": (0, 1), "SplitActorWorldReady": (0, 1),
        "CoSave": (0, 1), "CoSaveTrace": (0, 1), "UncheckedBuild": (0, 1),
        "Language": "language"}
LUA = {"Lua": {"TimeBudgetMs": (1, 2000), "MaxScriptMemoryMB": (1, 64), "HotReload": (0, 1), "SnapshotProvider": (0, 1), "ServerCommands": (0, 1), "DevMode": (0, 1)},
       "Console": {"Changes": (0, 1)}}
OVERLAY = {"Overlay": {"Enabled": (0, 1), "Debug": (0, 1), "StartOpen": (0, 1), "DefaultTab": "tab", "LogLines": (1, 1000), "HdrPaperWhiteNits": (80, 1000), "KeepVisible": (0, 1), "PinnedAlpha": (20, 100), "ToggleKey": "key", "Language": "language"}}
FIELDS = ("name", "version", "author", "needs_ids", "needs_plugins", "packs", "lua_api", "uses", "requires", "changes", "native", "data_only")
CAPABILITIES = {
    "player": (
        "WorldSystem::sInstance", "WorldSystem::ActorManager", "ClientActorManager::ControlledActor",
        "Actor::Components", "ActorComponents::Status", "CommonStatusActorComponent::StatContainer",
        "ActorComponents::Equipment", "pa::ClientEquipSlotActorComponent::vftable",
    ),
    "snapshots": (
        "ClientActorManager::FindActorScope", "ClientActorScope::Release",
        "ReadLockScope::Acquire", "ClientActor::GetCutsceneHandle",
    ),
    "positions": (
        "WorldSystem::sInstance", "WorldSystem::ActorManager", "ClientActorManager::ControlledActor",
        "pa::ClientActorManager::vftable", "pa::ClientChildOnlyInGameActor::vftable",
        "Actor::Components", "ActorComponents::TransformSync",
        "pa::ClientTransformSyncActorComponent::vftable",
        "CommonTransformSyncActorComponent::TransformSnapshot",
        "ClientTransformSyncActorComponent::Owner", "TransformSnapshot::RelativeFrame",
        "ViewRenderer::sInstance", "ViewRenderer::CameraPosition", "ViewRenderer::ActiveCameraReference",
    ),
    "inventory": (
        "WorldSystem::sInstance", "WorldSystem::ActorManager", "ClientActorManager::ControlledActor",
        "pa::ClientActorManager::vftable", "pa::ClientNormalInGameActor::vftable",
        "pa::ClientChildOnlyInGameActor::vftable", "Actor::Key",
        "Actor::Components", "ActorComponents::Equipment", "pa::ClientEquipSlotActorComponent::vftable",
        "CommonEquipSlotActorComponent::StorageOffset", "EquipmentSlotRecord::Stride",
        "EquipmentSlotRecord::SlotTag",
        "ActorComponents::Inventory", "pa::ClientInventoryActorComponent::vftable",
        "InventoryHolder::Buckets", "InventoryHolder::BucketCount", "InventoryBucket::SlotCount",
        "InventoryBucket::Tag", "InventoryItem::Stride", "InventoryItem::Row",
        "InventoryItem::Amount", "InventoryItem::ItemNo",
        "Inventory::GetHolder", "Inventory::GetItem", "Inventory::GetBucketForItemRow",
        "ClientRequest::SendPacket", "ClientRequest::UseItemPacketKind",
        "UsableItem::Construct", "UsableItem::Copy", "UsableItem::Destroy", "UsableItem::Use",
    ),
    "definitions": (
        "ItemInfoManager::sInstance", "pa::ItemInfoManager::vftable", "ItemInfoManager::sEmptyRow",
        "StatusInfo::sTable", "DefinitionTable::Capacity", "DefinitionTable::CachedRows",
        "DefinitionRow::Key", "DefinitionRow::InternalName",
        "Localization::sTextPoolManager",
        "ItemInfo::MaxStackCount", "ItemInfo::MaxDurability",
        "ItemInfo::CategoryRow", "ItemInfo::DisplayName", "ItemInfo::ItemType",
    ),
    "world": (
        "FieldTime::sClientTime", "WorldSystem::sInstance", "WorldSystem::RenderManager",
        "RenderManager::WeatherState", "WeatherState::Resource", "WeatherResource::Climate",
        "Climate::RainBase", "Climate::SnowBase",
        "Climate::DustTermA", "Climate::DustTermB",
        "Weather::GetRainIntensity", "Weather::GetSnowIntensity",
    ),
    "bus": (),
    "ui": (),
    "hud": (),
    "blood": (),
    "physics": (),
    "combat": (),
    "camera": (),
    "photo": (),
    "server_stats": (),
    "server_commands": (),
}


def integer(text: str):
    if not re.fullmatch(r"[+-]?[0-9]+", text):
        return None
    digits = text.lstrip("+-").lstrip("0") or "0"
    if len(digits) > 10:
        return None
    value = int(digits) * (-1 if text.startswith("-") else 1)
    return value if -2147483648 <= value <= 2147483647 else None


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
    files = {}
    total = entries = 0
    # Inspect all parents too, matching the host's refusal of junction ancestors.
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
    # The script's top-level settings.ini is the player's data, like data/, and not part of the approval.
    for name in sorted(n for n in files if n.lower() != "settings.ini"):
        encoded, data = name.encode("utf-8"), files[name]
        digest.update(len(encoded).to_bytes(8, "little")); digest.update(encoded)
        digest.update(len(data).to_bytes(8, "little")); digest.update(data)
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


def expanded_needs_ids(obj: dict) -> list[str]:
    out = list(obj.get("needs_ids", []))
    seen = set(out)
    for cap in obj.get("uses", []):
        for name in CAPABILITIES.get(cap, ()):
            if name not in seen:
                seen.add(name)
                out.append(name)
    return out


class Report:
    def __init__(self):
        self.lines: list[str] = []
        self.problems = 0

    def problem(self, message):
        self.problems += 1
        self.lines.append("WARN " + str(message).replace("\n", " "))

    def note(self, message):
        self.lines.append(str(message))


def ini(path: Path, report: Report, schema=None, *, core=False) -> dict:
    if not path.exists():
        return {}
    try:
        data = read_file(path, 65536)
        if not core and data.startswith(b"\xff\xfe"):
            report.problem(f"{path.name}: UTF-16, but BSX reads plugin INIs as UTF-8 only, so the game ignores this file; "
                           "save it as UTF-8 (bsx-approve converts it)")
            return {}
        text = data.decode("utf-16" if core and data.startswith(b"\xff\xfe") else "utf-8-sig")
    except (OSError, ValueError) as error:
        report.problem(f"{path.name}: {error}"); return {}
    result, section, warned = {}, "", set()
    rules = {(s, k): v for s, keys in (schema or {}).items() for k, v in keys.items()}
    for number, line in enumerate(text.splitlines(), 1):
        line = line.strip(" \t\r\n")
        if not line or line[0] in ";#":
            continue
        if line[0] == "[":
            if not line.endswith("]") or not 3 <= len(line) <= 258:
                report.problem(f"{path.name}:{number}: expected [section]; following keys ignored")
                section = "<invalid>"
            else:
                section = line[1:-1].strip(" \t")
            continue
        key, sep, value = line.partition("=")
        key, value = key.strip(" \t"), value.strip(" \t")
        if core:
            value = value.split(";", 1)[0].split("#", 1)[0].strip(" \t")
        if not sep or not key or len(key.encode("utf-8")) > 256 or "\0" in line:
            report.problem(f"{path.name}:{number}: expected key=value (key at most 256 bytes)"); continue
        pair = (section, key)
        def warn(message):
            if pair not in warned:
                report.problem(f"{path.name}:{number}: [{section}] {key}: {message}")
                warned.add(pair)
        canonical = next((r for r in rules if tuple(v.lower() for v in r) == tuple(v.lower() for v in pair)), pair) if core else pair
        if rules and canonical not in rules:
            names = [f"[{s}] {k}" for s, k in rules]
            warn(f"unknown key; nearest valid key is {nearest(f'[{section}] {key}', names)}"); continue
        duplicate = canonical in result
        result.pop(canonical, None)
        rule = rules.get(canonical)
        expected = ""
        if isinstance(rule, tuple):
            parsed = integer(value)
            if parsed is None or not rule[0] <= parsed <= rule[1]:
                expected = f"integer {rule[0]}..{rule[1]}"
        elif rule == "hash" and not re.fullmatch(r"[0-9a-f]{64}", value):
            expected = "64 lowercase hexadecimal SHA-256 characters"
        elif rule == "key" and not re.fullmatch(r"F(?:[1-9]|1[0-2])|Insert", value):
            expected = "F1..F12 or Insert"
        elif rule == "tab" and value.lower() not in ("all", "mods", "status", "console", "log", "0", "1", "2", "3", "4"):
            expected = "Mods, Status, Console, Log, All, or 0..4"
        elif rule == "language" and value.lower() != "auto" and value.upper() not in LANGUAGES:
            expected = "auto or a game language code (" + ", ".join(LANGUAGES) + ")"
        if expected:
            warn(f"expected {expected}; default used"); continue
        if duplicate:
            warn("duplicate key; last value wins")
        result[canonical] = value
    return result


def diagnose(bin64: Path) -> Report:
    report = Report()
    report.note("BSX doctor (read-only; no DLLs or scripts executed)")
    try:
        for parent in reversed((bin64, *bin64.parents)):
            checked_stat(parent)
        for relative, directory in (("BSX.asi", False), ("cdal.dll", False), ("BSX", True), ("BSX/plugins", True)):
            path = bin64 / relative
            try:
                s = checked_stat(path)
                if stat.S_ISDIR(s.st_mode) != directory or (not directory and s.st_size == 0):
                    raise ValueError("expected a folder" if directory else "expected a nonempty file")
                report.note(f"OK {relative}")
            except (OSError, ValueError) as error:
                report.problem(f"{relative}: missing or unusable ({error})")
        bsx = bin64 / "BSX"
        if not bsx.is_dir():
            return report
        checked_stat(bsx)
        ini(bsx / "bsx.ini", report, {"BSX": CORE}, core=True)
        if (bsx / "loading-plugin.txt").exists():
            report.problem("BSX/loading-plugin.txt is present: loader will use SafeMode; inspect it before retrying")
        plugins = bsx / "plugins"
        checked_stat(plugins)
        plugin_files = sorted(p for p in plugins.iterdir() if p.suffix.lower() == ".dll")
        if not plugin_files:
            report.note("No plugin DLLs installed")
        scripts = bsx / "scripts"
        folders = []
        if scripts.exists():
            checked_stat(scripts)
            folders = sorted(p for p in scripts.iterdir() if p.is_dir())
        elif any(p.name.lower() == "bsx.lua.dll" for p in plugin_files):
            report.problem("BSX/scripts is missing; create it and put each script in its own folder")
        if len(folders) > 64:
            report.problem("More than 64 script folders; runtime only discovers 64")
        lua_schema = {section: dict(keys) for section, keys in LUA.items()}
        for tier in ("Changes", "Native"):
            lua_schema[tier] = {p.name: (0, 1) for p in folders}
            lua_schema[tier + ".SHA256"] = {p.name: "hash" for p in folders}
        approvals = {}
        for path in sorted(plugins.iterdir()):
            if path.suffix.lower() != ".ini":
                continue
            if path.name.lower() == "bsx.lua.dll.ini":
                approvals = ini(path, report, lua_schema)
            elif path.name.lower() == "bsx.overlay.dll.ini":
                ini(path, report, OVERLAY)
            else:
                ini(path, report)
                report.note(f"{path.name}: syntax checked; third-party keys/ranges need the plugin's schema")
        for path in plugin_files:
            try:
                checked_stat(path)
                if not path.is_file() or path.stat().st_size == 0:
                    raise ValueError("expected a nonempty DLL file")
                report.note(f"Plugin {path.name}: present; exports, dependencies and load result require runtime")
            except (OSError, ValueError) as error:
                report.problem(f"Plugin {path.name}: {error}")
        if folders and not any(p.name.lower() == "bsx.lua.dll" for p in plugin_files):
            report.problem("Scripts are installed but BSX/plugins/BSX.Lua.dll is missing")
        for folder in folders[:64]:
            try:
                if not safe_relative(folder.name):
                    raise ValueError("unsafe script folder name")
                checked_stat(folder)
                obj = manifest(read_file(folder / "script.json", 65536))
                tweaks_path = folder / "tweaks.json"
                if obj.get("data_only"):
                    tweaks_bytes = read_file(tweaks_path, 65536)
                    if (folder / "main.lua").exists():
                        read_file(folder / "main.lua", 65536)
                else:
                    read_file(folder / "main.lua", 65536)
                    tweaks_bytes = read_file(tweaks_path, 65536) if tweaks_path.exists() else None
                if tweaks_bytes is not None:
                    try:
                        tw = json.loads(tweaks_bytes.decode("utf-8-sig"))
                    except (UnicodeDecodeError, ValueError) as exc:
                        raise ValueError(f"invalid tweaks.json: {exc}") from exc
                    if not isinstance(tw, dict):
                        raise ValueError("tweaks.json must be a JSON object")
                    gameplay = tw.get("gameplay")
                    if isinstance(gameplay, dict):
                        for gkey, gval in gameplay.items():
                            if gkey in ("gather_multiplier", "infinite_items", "fish_catch_multiplier", "bug_catch_multiplier"):
                                if isinstance(gval, bool) or not isinstance(gval, (int, float)) or isinstance(gval, float) and not gval.is_integer():
                                    report.problem(f"{folder.name}: tweaks.json gameplay '{gkey}' requires an integer")
                ini(folder / "settings.ini", report)
                pack_bytes = 0
                for pack in obj.get("packs", []):
                    pack_bytes += len(read_file(folder / Path(pack.replace("\\", "/")), 4 * 1024 * 1024 - pack_bytes))
                report.note(f"Script {folder.name} ({obj['name']}): manifest/files checked; Lua syntax and required IDs/plugins need runtime")
                if not (obj.get("changes") or obj.get("native")):
                    continue
                files = snapshot(folder)
                # Validate the same bytes being hashed; refuse edits racing the first read.
                snapshot_manifest = next((data for name, data in files.items() if name.lower() == "script.json"), b"")
                if manifest(snapshot_manifest) != obj:
                    raise ValueError("manifest changed during check; retry")
                digest = fingerprint(files)
                report.note(f"{folder.name} static SHA-256: {digest}")
                for field, tier in (("changes", "Changes"), ("native", "Native")):
                    if not obj.get(field):
                        continue
                    if integer(approvals.get((tier, folder.name), "")) == 1 and approvals.get((tier + ".SHA256", folder.name)) == digest:
                        report.note(f"{folder.name}: {tier} approval matches")
                    else:
                        state = "off" if field == "native" else "loaded read-only if other requirements pass"
                        report.problem(f"{folder.name}: waiting for {tier} approval ({state})")
                        report.note("After reviewing the script, add to BSX/plugins/BSX.Lua.dll.ini and restart:\n"
                                    f"[{tier}]\n{folder.name}=1\n[{tier}.SHA256]\n{folder.name}={digest}")
            except (OSError, ValueError, UnicodeError, RecursionError) as error:
                report.problem(f"Script {folder.name}: off: {error}")
    except (OSError, ValueError) as error:
        report.problem(f"Cannot inspect install: {error}")
    return report


def command(args) -> int:
    report = diagnose(Path(args.bin64).absolute())
    for line in report.lines:
        print(line)
    print(f"BSX doctor: {report.problems} problem(s). No files changed.")
    return 1 if report.problems else 0


def set_ini_values(text: str, values: dict[tuple[str, str], str], *, case_insensitive_keys: bool = False) -> str:
    """`text` with each (section, key) set to its value: an existing key is replaced in place (sections
    ignore case; keys ignore case for core bsx.ini and stay exact for plugin INIs), a missing key goes at
    the end of its section, and a missing section is added at the end. Comments and every other line stay as they were."""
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
        match = next(
            (
                p for p in pending
                if sep and stripped[:1] not in ";#"
                and p[0].lower() == section.lower()
                and (p[1].lower() == k_clean.lower() if case_insensitive_keys else p[1] == k_clean)
            ),
            None,
        )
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


_SERVER_COMMAND_MARKERS = (
    "game.stats.add",
    "game.equipment.",
    "game.world.set_",
    "game.world.reset_",
    "game.world.teleport",
    "game.world.snap_to_ground",
    "game.gameplay.set_",
    "game.movement.set_",
    "game.camera.set_",
    "game.camera.reset",
    "game.appearance.set_",
    "game.appearance.clear_",
    "game.appearance.apply_preset",
    "game.hooks.add",
    "game.tweaks.",
    "game.input.set_capture",
    "game.ui.open_panel",
    "game.ui.close_panel",
    "game.ui.set_",
    "game.audio.play",
    "game.audio.stop",
    "game.render.set_",
    "game.render.reset_",
    "game.vfx.",
    "game.combat.set_",
    "game.combat.hitstop",
    "game.combat.clear_",
    "game.buffs.apply",
    "game.buffs.remove",
    "game.buffs.clear",
    "game.pet.",
    "game.vehicle.",
    "game.inventory.add",
    "game.inventory.remove",
    "game.actors.add_groggy",
    "game.actors.apply_impulse",
)
_SNAPSHOT_MARKERS = (
    "game.actors",
    "game.position",
    "game.stats.read",
    "game.in_cutscene",
    "game.player_state",
    "game.focused_player",
    "game.player_position",
    "character_changed",
    "game.world.raycast_",
    "game.world.map_marker",
    "game.world.target",
)


def detect_script_capabilities(obj: dict, files: dict[str, bytes]) -> set[str]:
    """Return required INI capability keys ('Lua.ServerCommands', 'Lua.SnapshotProvider',
    'Overlay.Enabled', 'BSX.CoSave', 'BSX.Gamepad') inferred from script manifest and files."""
    caps: set[str] = set()
    uses = set(obj.get("uses", []) or [])
    has_tweaks = any(name.lower() == "tweaks.json" for name in files)
    lua_text = "\n".join(
        data.decode("utf-8", errors="replace")
        for name, data in files.items()
        if name.lower().endswith(".lua")
    )
    if (
        obj.get("data_only")
        or has_tweaks
        or bool(uses & {"server_commands", "server_stats", "combat"})
        or any(m in lua_text for m in _SERVER_COMMAND_MARKERS)
    ):
        caps.add("Lua.ServerCommands")
    if (
        bool(uses & {"snapshots", "positions", "player"})
        or any(m in lua_text for m in _SNAPSHOT_MARKERS)
    ):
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


def _write_ini_utf8(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_name(path.name + ".tmp")
    tmp.write_bytes(text.encode("utf-8"))
    tmp.replace(path)


def approve(bin64: Path, names: list[str], ask=None, log=print) -> int:
    """Approves BSX Lua scripts that need the changes or native tier and offers 1-step setup for any
    required INI capabilities (ServerCommands, Overlay, CoSave, Gamepad, or explicit-off SnapshotProvider).
    Returns how many scripts were newly approved."""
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
        # BSX reads plugin INIs as UTF-8 only (bsx.ini alone may be UTF-16), so a UTF-16 file is rewritten as UTF-8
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
    return approved


def command_approve(args) -> int:
    ask = None if args.yes else (lambda q: input(q).strip().lower() in ("y", "yes"))
    names = ["*"] if args.all else args.scripts
    if not names:
        print("Name the script folders to approve, or pass --all.")
        return 2
    approve(Path(args.bin64).absolute(), names, ask)
    return 0
