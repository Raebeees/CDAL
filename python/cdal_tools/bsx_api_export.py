"""Parse bsx/lua/types/bsx.lua into structured API metadata and Studio TypeScript catalogs."""
from __future__ import annotations

import argparse
import json
import re
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_TYPES = ROOT / "bsx" / "lua" / "types" / "bsx.lua"
DEFAULT_TS = ROOT / "studio" / "app" / "src" / "lib" / "bsx_api_catalog.ts"
DEFAULT_MANIFEST_CPP = ROOT / "bsx" / "lua" / "manifest.cpp"
DEFAULT_ADAPTER_CPP = ROOT / "bsx" / "lua" / "cdal_adapter.cpp"

# Local helper tables in bsx.lua mapped to their public runtime namespace/method form.
LOCAL_PREFIX_MAP = {
    "ui_panel:": ":",
    "bus.": "bsx.bus.",
    "mods.": "bsx.mods.",
    "fs.": "bsx.fs.",
    "json.": "bsx.json.",
    "i18n.": "bsx.i18n.",
    "save.": "bsx.save.",
    "ui.": "bsx.ui.",
    "draw.": "bsx.draw.",
    "audio.": "bsx.audio.",
    "tween.": "bsx.tween.",
    "memory.": "bsx.memory.",
    "system.": "bsx.system.",
    "handle:": "handle:",
    "pack:": "pack:",
    "rule:": "rule:",
    "game_hook:": "game_hook:",
}

TIER_PATTERNS = [
    ("native", re.compile(r"\bNative\s+Lua\s+API|\bapproved\s+native\b", re.I)),
    ("changes", re.compile(r"\bChanges\s+approval|\bapproved\s+changes\b|ServerCommands=1", re.I)),
    ("safe", re.compile(r"\bSafe,\s*Lua\s+API|\bLua\s+API\s+\d+\+?\.?$", re.I)),
]

FALLBACK_PANELS = [
    "InventoryEquipmentPanel",
    "QuestMenuPanel",
    "QuestMenuPanel2",
    "SkillTreePanel",
    "KnowledgePanel2",
    "LogoutView",
    "WorldMapView",
    "ChallengeMenuPanel2",
    "FactionQuestMenuPanel",
    "PlayGuideView",
    "AlertHistoryView",
    "PetView",
]

CAPABILITY_DOCS = {
    "player": "Controlled player actor handle, stats, equipment slots, and actor state flags.",
    "snapshots": "Thread-safe actor snapshots (requires [Lua] SnapshotProvider=1).",
    "positions": "Player position, nearby actor positions, yaw, camera pose, and raycast coordinates.",
    "inventory": "Controlled actor inventory listing, counts, add/remove, and equip/unequip requests.",
    "definitions": "Cached ItemInfo, StatusInfo, and CharacterInfo name/definition tables.",
    "world": "In-game clock, weather readouts, map marker, ground height, and time/weather controls.",
    "bus": "Cross-script event bus (bsx.bus.emit/on/provide/call).",
    "ui": "Retained BSX Overlay panels, pinned HUDs, corner toasts, draw calls, and MCM settings.",
    "hud": "Native UI panel visibility, style classes, float properties, and letterbox controls (Lua API 9+).",
    "blood": "Blood decal lifetime/fade, body decal cap, splatter scale/duration, ground pool scale/lifetime, and actor filters (Lua API 9+).",
    "physics": "Havok destruction debris persistence/limits, NPC collision toggle, ragdoll tuning, and direct ragdoll presets (Lua API 9+).",
    "combat": "Combat speed/damage/hitstop/groggy/buff/audio/render APIs (Lua API 8+).",
    "camera": "Third-person camera rig distance, offsets, turn speed, damping, smoothing, sway, and toggles (Lua API 9+).",
    "photo": "Photo Studio pose playback, facial expressions, look-at, character transform, 19-bone gizmo and IK, cloth/wind, local time scale, and studio lighting (Lua API 9+).",
    "server_stats": "Server-thread stat deltas (requires changes=true and [Lua] ServerCommands=1).",
    "server_commands": "Server-thread gameplay/movement/camera/world/UI commands (requires changes=true and [Lua] ServerCommands=1).",
}


def _strip_doc_line(line: str) -> str:
    if line.startswith("---@"):
        return line[4:]
    if line.startswith("---"):
        return line[3:].lstrip()
    return line


def _normalize_name(raw_name: str) -> tuple[str, str]:
    for prefix, mapped in LOCAL_PREFIX_MAP.items():
        if raw_name.startswith(prefix):
            public_name = mapped + raw_name[len(prefix):]
            if prefix == "ui_panel:":
                return public_name, "bsx.ui.panel"
            if prefix in {"bus.", "mods.", "fs.", "json.", "i18n.", "save.", "ui.", "draw.", "audio.", "tween.", "memory.", "system."}:
                return public_name, "bsx." + prefix.rstrip(".")
            return public_name, prefix.rstrip(".:")
    if "." in raw_name:
        parts = raw_name.split(".")
        if parts[0] == "game" and len(parts) >= 3:
            return raw_name, ".".join(parts[:2])
        if parts[0] == "bsx" and len(parts) >= 3:
            return raw_name, ".".join(parts[:2])
        return raw_name, parts[0]
    if ":" in raw_name:
        return raw_name, raw_name.split(":", 1)[0]
    return raw_name, "global"


def _infer_tier(summary: str, name: str) -> str:
    for tier, pat in TIER_PATTERNS:
        if pat.search(summary):
            return tier
    if name.startswith(":") or name.startswith("bsx.ui") or name.startswith("bsx.draw") or name.startswith("bsx.bus") or name.startswith("bsx.mods") or name.startswith("bsx.i18n"):
        return "safe"
    if "cdal.patch" in name or "cdal.rule" in name or name.startswith("rule:"):
        return "native"
    if ".set_" in name or name.endswith(".add") or name.endswith(".remove") or name in {
        "game.world.teleport", "game.world.set_time", "game.world.set_weather",
        "game.world.reset_weather", "game.world.spawn_actor", "game.world.despawn_actor",
        "game.world.clear_spawned_actors", "game.ui.open_panel", "game.ui.close_panel",
        "game.appearance.set_part_visibility", "game.appearance.clear_part_overrides",
        "game.appearance.set_decoration", "game.appearance.rebuild",
        "game.pets.summon", "game.pets.dismiss", "game.skills.learn", "game.skills.reset",
        "game.interaction.auto_pickup", "game.vfx.spawn", "game.vfx.stop_all",
        "game.buffs.apply", "game.buffs.remove", "game.buffs.clear",
        "game.actors.add_groggy", "game.actors.apply_impulse",
        "game.combat.hitstop", "game.combat.set_stat_bonus", "game.combat.clear_stat_bonuses",
        "game.combat.damage_actor", "game.combat.damage_result",
        "game.audio.post", "game.audio.post_banked", "game.audio.stop",
        "game.camera.reset_rig", "game.input.reset_gamepad_camera",
        "game.ui.add_class", "game.ui.remove_class", "game.ui.clear_hud_overrides",
        "game.blood.reset", "game.physics.reset", "game.physics.reset_destruction",
        "game.physics.reset_ragdoll_tuning", "game.physics.trigger_ragdoll",
        "game.physics.trigger_fall",
        "game.physics.apply_ragdoll_impulse", "game.physics.blast_ragdolls", "game.physics.wake_area",
        "game.physics.break_radius", "game.physics.blast_bodies", "game.physics.vortex_step",
        "game.physics.antigrav_pulse", "game.physics.apply_bone_impulse",
        "game.photo.play_pose", "game.photo.stop_pose", "game.photo.set_pose_control",
        "game.photo.set_expression", "game.photo.set_look_at", "game.photo.set_character_transform",
        "game.photo.set_idle_props", "game.photo.set_bone_gizmo", "game.photo.clear_bones",
        "game.photo.set_ik_target", "game.photo.clear_ik", "game.photo.set_cloth",
        "game.photo.reset_cloth", "game.photo.set_world_speed", "game.photo.set_light",
        "game.photo.set_lantern_suppressed", "game.photo.reset",
        "vfx_handle:set_pos", "vfx_handle:set_transform", "vfx_handle:set_speed",
        "vfx_handle:pause", "vfx_handle:resume", "vfx_handle:restart",
        "vfx_handle:set_looping", "vfx_handle:stop",
        "config.set", "config.save",
    }:
        return "changes"
    return "safe"


def _extract_lua_api_note(summary: str) -> str:
    m = re.search(r"Lua\s+API\s+\d+\+?(?:\s+only)?", summary)
    return m.group(0) if m else ""


def _infer_requires(name: str, category: str, summary: str, tier: str, lua_api: str) -> dict[str, Any]:
    """Infer manifest `uses`, min Lua API, INI switches, and tier flags for Studio guidance."""
    m = re.search(r"(\d+)", lua_api)
    min_api = int(m.group(1)) if m else 1
    if category in {"game.blood", "game.physics", "game.photo"}:
        min_api = max(min_api, 9)
    elif category in {"game.combat", "game.audio", "game.render"}:
        min_api = max(min_api, 8)
    elif category in {"game.recipes", "game.fishing", "game.pets", "game.mounts", "game.minigames", "game.interaction", "game.vfx", "bsx.memory", "bsx.system"} or name == "bsx.every" or name.startswith("vfx_handle:"):
        min_api = max(min_api, 7)
    elif category in {"game.characters", "game.skills", "game.buffs", "game.quests", "game.stores", "game.craft_tools"}:
        min_api = max(min_api, 6)
    elif category in {"game.tweaks", "game.hooks", "game.input", "game.actors", "game.appearance"}:
        min_api = max(min_api, 5)
    elif category in {"bsx.bus", "bsx.mods", "bsx.json", "bsx.i18n", "bsx.ui", "bsx.ui.panel", "bsx.draw", "bsx.audio", "bsx.tween", "handle"} or name.startswith("game_hook:"):
        min_api = max(min_api, 4)

    ini: list[str] = []
    for needle, label in (
        ("SnapshotProvider=1", "[Lua] SnapshotProvider=1"),
        ("ServerCommands=1", "[Lua] ServerCommands=1"),
        ("CoSave", "[BSX] CoSave=1"),
        ("WorldReady", "[BSX] WorldReady=1"),
        ("Keys=1", "[BSX] Keys=1"),
        ("Gamepad=1", "[BSX] Gamepad=1"),
    ):
        if needle in summary and label not in ini:
            ini.append(label)

    uses: list[str] = []
    def add_use(u: str) -> None:
        if u not in uses:
            uses.append(u)

    if name == "game.equipment.has_item":
        add_use("inventory")
        add_use("definitions")
    if category == "bsx.bus":
        add_use("bus")
    if category in {"bsx.ui", "bsx.ui.panel", "bsx.draw"}:
        add_use("ui")
    if "[Lua] SnapshotProvider=1" in ini or name in {"game.actors", "game.position", "game.in_cutscene", "game.stats.read"}:
        add_use("snapshots")
    if category == "game.blood":
        add_use("blood")
    if category == "game.physics":
        add_use("physics")
    if category == "game.photo":
        add_use("photo")
    if name in {
        "game.ui.letterbox", "game.ui.set_letterbox", "game.ui.hud_elements",
        "game.ui.hud_element", "game.ui.set_hud_element", "game.ui.add_class",
        "game.ui.remove_class", "game.ui.set_float_property", "game.ui.clear_hud_overrides",
    }:
        add_use("hud")
    if name in {
        "game.camera.distance_scale", "game.camera.set_distance_scale", "game.camera.offset",
        "game.camera.set_offset", "game.camera.turn_speed", "game.camera.set_turn_speed",
        "game.camera.rig", "game.camera.set_rig", "game.camera.reset_rig",
    }:
        add_use("camera")
    elif category == "game.camera" or name in {"game.player_position", "game.camera_position", "game.position", "game.actors.nearby", "game.actors.screen_bounds"}:
        add_use("positions")
    if (name in {"game.player", "game.equipment", "game.stats"} or category in {"game.equipment", "game.stats"}) and name not in {"game.stats.read", "game.stats.add", "game.stats.add_actor", "game.equipment.has_item"}:
        add_use("player")
    if category == "game.inventory" or name in {"game.equipment_snapshot", "game.equip_request", "game.request.equip", "game.request.unequip", "game.request.use_item"}:
        add_use("inventory")
    if name in {"game.item_name", "game.item_display_name", "game.item_info", "game.item_is_dyeable", "game.stat_name", "game.character_name", "game.items.find", "game.items.search"} or category in {"game.categories", "game.characters", "game.skills", "game.buffs", "game.quests", "game.stores", "game.craft_tools", "game.recipes"}:
        add_use("definitions")
    if category in {"game.world", "game.weather"} or name in {"game.time", "game.player_state"}:
        add_use("world")
    if name in {"game.stats.add", "game.stats.add_actor"}:
        add_use("server_stats")
    if tier == "changes" and "server_stats" not in uses and "ServerCommands=1" in summary:
        add_use("server_commands")

    return {
        "uses": uses,
        "ini": ini,
        "changes": tier == "changes",
        "native": tier == "native",
        "minApi": min_api,
    }


def _infer_event_status(name: str) -> tuple[str, str]:
    """Classify runtime status and behavioral caveats for a BSX Lua event."""
    if name in {"weapon_swap", "weapon_swap_after"}:
        return (
            "known_issue",
            "Hooks paired-slot swaps (ClientEquipment::Swap), not manual player weapon switching; use weapon_draw or offset IDs 3047/3048 instead.",
        )
    if name == "title_screen":
        return (
            "known_issue",
            "Ticks only while the native title root is active; may not fire on fast-load startup paths.",
        )
    if name == "stat_change":
        return (
            "known_issue",
            "Fires before the native call on background game threads; delta is the requested amount, not confirmed damage or healed HP.",
        )
    if name == "gamepad":
        return (
            "preview",
            "Opt-in via [BSX] Gamepad=1 (default off); polls XInput buttons on FRAME without consuming game input.",
        )
    if name in {"equip", "unequip", "equip_applied", "unequip_applied"}:
        return (
            "known_issue",
            "May not fire for all manual inventory UI equip/unequip paths on every build; poll game.equipment_snapshot() when complete coverage is needed.",
        )
    if name in {"buff_applied", "groggy_changed", "loot_pickup"}:
        return ("verified", "")
    if name in {"attack_hit", "kill", "just_action", "buff_removed"}:
        return (
            "preview",
            "Public Alpha reactive combat event (lua_api: 8); report trigger edge cases via the API issue reporter.",
        )
    if name in {"interaction_request", "interaction_received", "interaction_result"}:
        return (
            "preview",
            "Public Alpha passive interaction pipeline observer (lua_api: 8, Safe tier).",
        )
    if name in {
        "fishing_result",
        "pet_summoned",
        "skill_learned",
        "skill_reset",
        "quest_dialogue",
        "journal_unlocked",
        "minigame_record",
        "boss_rush_event",
        "combat_damage",
        "weapon_draw",
    }:
        return (
            "preview",
            "Public Alpha passive gameplay event (lua_api: 7+).",
        )
    if name == "battle_state_after":
        return (
            "preview",
            "Fires after the HUD battle-state setter returns; carries no native success result.",
        )
    if name in {"zone_changed", "weather_changed", "character_changed"}:
        return (
            "preview",
            "Polled from the host snapshot provider ([Lua] SnapshotProvider=1).",
        )
    return ("verified", "")


def _infer_fn_status(name: str, category: str, tier: str) -> tuple[str, str]:
    """Classify runtime status and behavioral caveats for a BSX Lua helper."""
    if category in {"game.projectiles", "shot"}:
        return "preview", "Experimental API 10. Client VFX and segment contacts only. No native projectile or damage."
    if name in {"game.combat.action", "game.combat.watch_actions"}:
        return "preview", "Experimental API 10. Animation tags cannot establish skill identity, release or hit success."
    if name in {"game.combat.damage_actor", "game.combat.damage_result"}:
        return "preview", "Experimental API 10. Check the ticket for a stored HP change and observe death separately."
    if name == "game.audio.post_banked":
        return "preview", "Experimental API 10. Requests a named game sound bank on demand. Check the playing ID and listen in game."
    if category in {"game.targeting", "game.abilities", "cast"} or name == "game.equipment.has_item":
        return "preview", "Experimental API 10. Check the returned value and reason before continuing a cast."
    if name in {"game.request.equip", "game.request.unequip"}:
        return (
            "known_issue",
            "Returns true when queued, not when applied; verify changes with equip_applied or game.equipment_snapshot().",
        )
    if name == "game.ui.close_panel":
        return (
            "verified",
            "Supports closing a named panel or omitting the argument on lua_api: 8 to close the active panel.",
        )
    if name in {
        "game.pets.summon",
        "game.pets.dismiss",
        "game.skills.learn",
        "game.skills.reset",
        "game.appearance.set_decoration",
        "game.appearance.rebuild",
        "game.interaction.auto_pickup",
    }:
        return (
            "known_issue",
            "Intentionally refused live on FRAME (requires native UI selection/controller context or server authority; mock-world only).",
        )
    if name == "game.physics.trigger_ragdoll":
        return (
            "preview",
            "Supports presets 0..16, enum names, or ragdollpresets.xml names with optional actor_key and duration_sec; living actors still keep capsule collision until death (use trigger_fall for full-body tumbles).",
        )
    if name in ("game.blood.set_settings", "game.blood.configure"):
        return (
            "verified",
            "Setting wash_off_enabled=true fails closed when swim wash-off actor water state is unavailable; tunes ground/body blood, unlimited blood pools (6279), multi-hit blood count (6281), weapon blood, Kliff attacker spatter (6280), and BloodVfxPool spawning.",
        )
    if (
        category == "game.vfx"
        or name.startswith("game.vfx.")
        or category == "vfx_handle"
        or name.startswith("vfx_handle:")
    ):
        return (
            "preview",
            "Experimental Test (lua_api: 7+): socket alignment, drawn/sheathed transitions, and live effect overrides have known edge cases.",
        )
    if category == "bsx.save":
        return (
            "preview",
            "Requires opt-in [BSX] CoSave=1 in BSX/bsx.ini (default off) and WORLD_READY.",
        )
    if tier == "native":
        return (
            "preview",
            "Native tier (full trust): requires separate [Native] approval and exact byte checks where applicable.",
        )
    return ("verified", "")


def _parse_panels(adapter_path: Path) -> list[str]:
    if not adapter_path.is_file():
        return list(FALLBACK_PANELS)
    text = adapter_path.read_text(encoding="utf-8")
    m = re.search(r"kKnownSafePanels\[\]\s*=\s*\{(.*?)\};", text, re.S)
    if not m:
        return list(FALLBACK_PANELS)
    panels = re.findall(r'"([A-Za-z0-9_]+)"', m.group(1))
    return panels or list(FALLBACK_PANELS)


def _parse_capabilities(manifest_path: Path) -> list[dict[str, str]]:
    caps = list(CAPABILITY_DOCS.keys())
    if manifest_path.is_file():
        text = manifest_path.read_text(encoding="utf-8")
        # Extract canonical Cap table entries if present in manifest.cpp.
        found = re.findall(r'\{\s*"([a-z0-9_]+)"\s*,', text)
        for c in found:
            if c not in caps and c in CAPABILITY_DOCS:
                caps.append(c)
    return [{"name": c, "doc": CAPABILITY_DOCS.get(c, c)} for c in caps]


def parse_bsx_lua(
    types_path: Path = DEFAULT_TYPES,
    adapter_path: Path = DEFAULT_ADAPTER_CPP,
    manifest_path: Path = DEFAULT_MANIFEST_CPP,
) -> dict[str, Any]:
    lines = types_path.read_text(encoding="utf-8").splitlines()

    classes: list[dict[str, Any]] = []
    aliases: dict[str, str] = {}
    functions: list[dict[str, Any]] = []
    properties: list[dict[str, Any]] = []
    events: list[dict[str, str]] = []

    current_class: dict[str, Any] | None = None
    doc_block: list[str] = []

    fn_re = re.compile(r"^function\s+([A-Za-z_][\w.:]*)\s*\(([^)]*)\)\s*(?:end)?")
    class_re = re.compile(r"^---@class\s+([A-Za-z_]\w*)(?:\s*:\s*([A-Za-z_]\w*))?(?:\s*#\s*(.*))?$")
    field_re = re.compile(r"^---@field\s+([^\s]+)\s+([^\s#]+(?:\s*\|\s*[^\s#]+)*)(?:\s*#\s*(.*))?$")
    alias_re = re.compile(r"^---@alias\s+([A-Za-z_]\w*)\s*(.*)$")
    param_re = re.compile(r"^param\s+([A-Za-z0-9_?]+)\s+([^#]+?)(?:\s*#\s*(.*))?$")
    return_re = re.compile(r"^return\s+([^#\s]+(?:\s*\|\s*[^#\s]+)*)(?:\s+([A-Za-z0-9_]+))?(?:\s*#\s*(.*))?$")
    overload_event_re = re.compile(r"^overload\s+fun\(\s*event:\s*'([^']+)'\s*,\s*callback:\s*fun\(\s*e:\s*([A-Za-z0-9_]+)\s*\)\s*\)")

    def flush_class() -> None:
        nonlocal current_class
        if current_class is not None:
            classes.append(current_class)
            current_class = None

    for raw_line in lines:
        line = raw_line.strip()

        cm = class_re.match(line)
        if cm:
            flush_class()
            current_class = {
                "name": cm.group(1),
                "base": cm.group(2) or "",
                "doc": (cm.group(3) or "").strip(),
                "fields": [],
            }
            doc_block.clear()
            continue

        fm = field_re.match(line)
        if fm and current_class is not None:
            fname = fm.group(1).strip()
            ftype = fm.group(2).strip()
            fdoc = (fm.group(3) or "").strip()
            current_class["fields"].append({
                "name": fname,
                "type": ftype,
                "doc": fdoc,
            })
            continue

        am = alias_re.match(line)
        if am:
            flush_class()
            aliases[am.group(1)] = am.group(2).strip()
            continue

        if current_class is not None and (
            re.match(r"^(?:local\s+)?[A-Za-z_][\w.]*\s*=\s*\{\}\s*$", line)
            or line == ""
        ):
            table_m = re.match(r"^(?:local\s+)?([A-Za-z_][\w.]*)\s*=\s*\{\}\s*$", line)
            if table_m and table_m.group(1) in {"bsx", "cdal", "config", "mem", "game"}:
                prefix = table_m.group(1)
                for fld in current_class["fields"]:
                    properties.append({
                        "name": f"{prefix}.{fld['name']}",
                        "type": fld["type"],
                        "doc": fld["doc"] or f"{fld['type']} field on {prefix}.",
                        "category": prefix,
                    })
            if line == "" or table_m:
                flush_class()
            doc_block.clear()
            continue

        if line.startswith("---"):
            doc_block.append(line)
            continue

        fnm = fn_re.match(line)
        if fnm:
            flush_class()
            raw_name = fnm.group(1)
            raw_params = [p.strip() for p in fnm.group(2).split(",") if p.strip()]
            name, category = _normalize_name(raw_name)

            summary_parts: list[str] = []
            params: list[dict[str, str]] = []
            returns: list[dict[str, str]] = []
            overloads: list[str] = []

            for dline in doc_block:
                body = _strip_doc_line(dline)
                if dline.startswith("---@"):
                    om = overload_event_re.match(body)
                    if om:
                        ev_name = om.group(1)
                        ev_status, ev_note = _infer_event_status(ev_name)
                        events.append({
                            "name": ev_name,
                            "payload": om.group(2),
                            "doc": f"bsx.on('{ev_name}', function(e: {om.group(2)}) ... end)",
                            "status": ev_status,
                            "statusNote": ev_note,
                        })
                        overloads.append(body)
                        continue
                    if body.startswith("overload "):
                        overloads.append(body[len("overload "):].strip())
                        continue
                    pm = param_re.match(body)
                    if pm:
                        params.append({
                            "name": pm.group(1),
                            "type": pm.group(2).strip(),
                            "doc": (pm.group(3) or "").strip(),
                        })
                        continue
                    rm = return_re.match(body)
                    if rm:
                        returns.append({
                            "type": rm.group(1).strip(),
                            "name": (rm.group(2) or "").strip(),
                            "doc": (rm.group(3) or "").strip(),
                        })
                        continue
                else:
                    if body:
                        summary_parts.append(body)

            if not params and raw_params:
                for rp in raw_params:
                    params.append({"name": rp, "type": "any", "doc": ""})

            summary = " ".join(summary_parts).strip()
            sig_params = ", ".join(p["name"] for p in params)
            ret_sig = ", ".join(r["type"] for r in returns)
            detail = f"({sig_params}) -> {ret_sig}" if ret_sig else f"({sig_params})"

            # Build sensible default insert snippet
            if raw_name == "bsx.on":
                insert = 'bsx.on("world_ready", function(e)\n  \nend)'
            elif raw_name == "bsx.hotkey":
                insert = 'bsx.hotkey("ctrl+f6", function()\n  \nend)'
            elif raw_name == "bsx.after":
                insert = "bsx.after(1000, function()\n  \nend)"
            elif raw_name == "bsx.every":
                insert = "bsx.every(1000, function()\n  \nend)"
            elif name.startswith(":"):
                arg_str = ", ".join(
                    '"text"' if "text" in p["name"] or "label" in p["name"]
                    else p["name"].rstrip("?")
                    for p in params
                    if p["name"] != "callback"
                )
                if any(p["name"] == "callback" for p in params):
                    if arg_str:
                        insert = f"{name}({arg_str}, function()\n  \nend)"
                    else:
                        insert = f"{name}(function()\n  \nend)"
                else:
                    insert = f"{name}({arg_str})"
            elif len(params) == 0:
                insert = f"{name}()"
            elif len(params) == 1 and params[0]["type"] in {"CdalIdName", "string"}:
                insert = f'{name}("'
            else:
                insert = f"{name}("

            tier = _infer_tier(summary, name)
            lua_api = _extract_lua_api_note(summary)
            fn_status, fn_note = _infer_fn_status(name, category, tier)
            functions.append({
                "name": name,
                "raw_name": raw_name,
                "category": category,
                "signature": f"{name}({sig_params})",
                "detail": detail,
                "doc": summary,
                "insert": insert,
                "params": params,
                "returns": returns,
                "overloads": len(overloads),
                "tier": tier,
                "lua_api": lua_api,
                "status": fn_status,
                "status_note": fn_note,
                "requires": _infer_requires(name, category, summary, tier, lua_api),
            })
            doc_block.clear()
            continue

        if not line.startswith("---"):
            doc_block.clear()

    flush_class()

    # Fill payload doc summaries from parsed class definitions (including single inheritance).
    class_map = {c["name"]: c for c in classes}

    def collect_fields(cname: str, seen: set[str] | None = None) -> list[dict[str, str]]:
        seen = seen or set()
        if not cname or cname in seen or cname not in class_map:
            return []
        seen.add(cname)
        cls_obj = class_map[cname]
        inherited = collect_fields(cls_obj.get("base", ""), seen) if cls_obj.get("base") else []
        return inherited + list(cls_obj["fields"])

    for ev in events:
        cls = class_map.get(ev["payload"])
        if cls:
            all_fields = collect_fields(ev["payload"])
            field_names = ", ".join(f["name"].rstrip("?") for f in all_fields[:8])
            suffix = ", ..." if len(all_fields) > 8 else ""
            note = f" ({cls['doc']})" if cls.get("doc") else ""
            if field_names:
                ev["doc"] = f"Payload {ev['payload']}{note}: {{ {field_names}{suffix} }}"
            elif cls.get("doc"):
                ev["doc"] = f"Payload {ev['payload']}: {cls['doc']}"

    categories: list[str] = []
    seen_cats: set[str] = set()
    for fn in functions:
        c = fn["category"]
        if c not in seen_cats:
            seen_cats.add(c)
            categories.append(c)

    return {
        "source": "bsx/lua/types/bsx.lua",
        "counts": {
            "functions": len(functions),
            "events": len(events),
            "classes": len(classes),
            "properties": len(properties),
        },
        "categories": categories,
        "events": events,
        "panels": _parse_panels(adapter_path),
        "capabilities": _parse_capabilities(manifest_path),
        "properties": properties,
        "functions": functions,
        "classes": classes,
        "aliases": aliases,
    }


def render_ts(catalog: dict[str, Any]) -> str:
    payload = {
        "categories": catalog["categories"],
        "events": catalog["events"],
        "panels": catalog["panels"],
        "capabilities": catalog["capabilities"],
        "properties": catalog["properties"],
        "functions": [
            {
                "name": fn["name"],
                "category": fn["category"],
                "detail": fn["detail"],
                "doc": fn["doc"],
                "insert": fn["insert"],
                "tier": fn["tier"],
                "luaApi": fn["lua_api"],
                "status": fn["status"],
                "statusNote": fn["status_note"],
                "requires": fn["requires"],
                "params": fn["params"],
                "returns": fn["returns"],
            }
            for fn in catalog["functions"]
        ],
        "classes": {
            c["name"]: {
                "base": c["base"],
                "doc": c["doc"],
                "fields": c["fields"],
            }
            for c in catalog["classes"]
            if c["fields"]
        },
        "aliases": catalog["aliases"],
    }
    encoded = json.dumps(payload, indent=2, ensure_ascii=False)
    return (
        "// Generated from bsx/lua/types/bsx.lua by python -m cdal_tools.bsx_api_export\n"
        "// Do not edit by hand.\n\n"
        "export interface BsxApiParam {\n"
        "  name: string;\n"
        "  type: string;\n"
        "  doc: string;\n"
        "}\n\n"
        "export interface BsxApiReturn {\n"
        "  type: string;\n"
        "  name: string;\n"
        "  doc: string;\n"
        "}\n\n"
        "export interface BsxApiRequires {\n"
        "  uses: string[];\n"
        "  ini: string[];\n"
        "  changes: boolean;\n"
        "  native: boolean;\n"
        "  minApi: number;\n"
        "}\n\n"
        'export type BsxVerifyStatus = "verified" | "preview" | "known_issue";\n\n'
        "export interface BsxApiEntry {\n"
        "  name: string;\n"
        "  category: string;\n"
        "  detail: string;\n"
        "  doc: string;\n"
        "  insert: string;\n"
        '  tier: "safe" | "changes" | "native";\n'
        "  luaApi: string;\n"
        "  status: BsxVerifyStatus;\n"
        "  statusNote: string;\n"
        "  requires: BsxApiRequires;\n"
        "  params: BsxApiParam[];\n"
        "  returns: BsxApiReturn[];\n"
        "}\n\n"
        "export interface BsxEventEntry {\n"
        "  name: string;\n"
        "  payload: string;\n"
        "  doc: string;\n"
        "  status: BsxVerifyStatus;\n"
        "  statusNote: string;\n"
        "}\n\n"
        "export interface BsxPropertyEntry {\n"
        "  name: string;\n"
        "  type: string;\n"
        "  doc: string;\n"
        "  category: string;\n"
        "}\n\n"
        "export interface BsxCapabilityEntry {\n"
        "  name: string;\n"
        "  doc: string;\n"
        "}\n\n"
        "export interface BsxClassField {\n"
        "  name: string;\n"
        "  type: string;\n"
        "  doc: string;\n"
        "}\n\n"
        "export interface BsxClassEntry {\n"
        "  base: string;\n"
        "  doc: string;\n"
        "  fields: BsxClassField[];\n"
        "}\n\n"
        "export interface BsxApiCatalog {\n"
        "  categories: string[];\n"
        "  events: BsxEventEntry[];\n"
        "  panels: string[];\n"
        "  capabilities: BsxCapabilityEntry[];\n"
        "  properties: BsxPropertyEntry[];\n"
        "  functions: BsxApiEntry[];\n"
        "  classes: Record<string, BsxClassEntry>;\n"
        "  aliases: Record<string, string>;\n"
        "}\n\n"
        f"export const BSX_API_CATALOG: BsxApiCatalog = {encoded} as BsxApiCatalog;\n"
    )


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="Export BSX Lua EmmyLua declarations for Studio and docs.")
    ap.add_argument("--types", type=Path, default=DEFAULT_TYPES)
    ap.add_argument("--out-ts", type=Path, default=DEFAULT_TS)
    ap.add_argument("--out-json", type=Path, default=None)
    ap.add_argument("--check", action="store_true", help="Fail if generated TS differs from --out-ts.")
    args = ap.parse_args(argv)

    catalog = parse_bsx_lua(args.types)
    ts_text = render_ts(catalog)
    if args.check:
        existing = args.out_ts.read_text(encoding="utf-8") if args.out_ts.is_file() else ""
        if existing != ts_text:
            raise SystemExit(
                f"{args.out_ts} is out of date; run: python -m cdal_tools.bsx_api_export"
            )
        return 0

    args.out_ts.parent.mkdir(parents=True, exist_ok=True)
    args.out_ts.write_text(ts_text, encoding="utf-8", newline="\n")
    if args.out_json is not None:
        args.out_json.parent.mkdir(parents=True, exist_ok=True)
        args.out_json.write_text(json.dumps(catalog, indent=2, ensure_ascii=False) + "\n", encoding="utf-8", newline="\n")
    print(
        f"exported {catalog['counts']['functions']} functions, "
        f"{catalog['counts']['events']} events, "
        f"{catalog['counts']['classes']} classes -> {args.out_ts}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
