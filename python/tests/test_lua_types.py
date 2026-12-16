"""Keep the LuaLS surface in sync with the host's registered Lua API.

This is deliberately source based: a new C++ registration or payload field must
be classified here and described in bsx.lua. The LuaJIT standard library itself
is provided by LuaLS; its host whitelist is checked separately below.
"""
import re
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
LUA = ROOT / "bsx" / "lua"
META = LUA / "types" / "bsx.lua"


def source(name):
    return (LUA / name).read_text(encoding="utf-8")


def section(text, start, end):
    return text.split(start, 1)[1].split(end, 1)[0]


def literal_fields(text):
    """Collect literal table keys assigned directly or by host field helpers."""
    return set(re.findall(
        r'\b(?:number|uint64|number_field|decimal_field)\(\s*L\s*,\s*"([A-Za-z_][\w]*)"',
        text,
    )) | set(re.findall(
        r'lua_setfield\(\s*L\s*,\s*[^,]+,\s*"([A-Za-z_][\w]*)"\s*\)', text
    ))


def registrations(text):
    return literal_fields(text) | set(re.findall(
        r'\b(?:closure|function)\(\s*L\s*,\s*"([A-Za-z_][\w]*)"', text
    ))


def registration_counts(text):
    # Count repeated names too: a new table may register a name that another
    # table already has. A set comparison alone would silently miss that.
    from collections import Counter

    keys = re.findall(
        r'lua_setfield\(\s*L\s*,\s*[^,]+,\s*"([A-Za-z_][\w]*)"\s*\)', text
    )
    keys += re.findall(
        r'\b(?:closure|function|guard)\(\s*L\s*,\s*"([A-Za-z_][\w]*)"', text
    )
    return Counter(keys)


def assert_registration_coverage(actual, expected, meta):
    assert actual == set(expected), {
        "unclassified source registrations": sorted(actual - set(expected)),
        "stale classifications": sorted(set(expected) - actual),
    }
    for name, markers in expected.items():
        for marker in markers:
            assert marker in meta, f"{name}: missing {marker}"


# Values are actual declarations, not loose name searches. Classifying every
# registration also makes the test fail for a newly added field, even if a
# different table already contains a field with the same name.
MODULE_FIELDS = {
    "address": ["function cdal.address("],
    "status": ["function cdal.status(", "function game.quests.status(", "function game.blood.status(", "function game.photo.status("],
    "pack": ["function cdal.pack("],
    "patch": ["function cdal.patch("],
    "rule": ["function cdal.rule("],
    "cell": ["function cdal.cell("],
    "set_cell": ["function cdal.set_cell("],
    "table_keep": ["function cdal.table_keep("],
    "table_rows": ["function cdal.table_rows("],
    "clock_rate": ["function cdal.clock_rate("],
    "tick": ["function cdal.tick("],
    "value": ["function cdal.value("],
    "cdal": ["cdal = {}"],
    "player": ["function game.player("],
    "equipment": ["---@field equipment BsxEquipment", "game.equipment = {}"],
    "read": ["function game.stats.read("],
    "add": ["function game.stats.add(", "function game.inventory.add("],
    "add_actor": ["function game.stats.add_actor("],
    "remove": ["function game.inventory.remove("],
    "stats": ["---@field stats BsxStats", "game.stats = {}"],
    "__call": ["---@operator call(integer)", "---@operator call:"],
    "__metatable": [],
    "actors": ["function game.actors("],
    "position": ["function game.position("],
    "player_position": ["function game.player_position("],
    "camera_position": ["function game.camera_position("],
    "player_state": ["function game.player_state("],
    "focused_player": ["function game.focused_player("],
    "item_name": ["function game.item_name("],
    "item_display_name": ["function game.item_display_name("],
    "item_info": ["function game.item_info("],
    "stat_name": ["function game.stat_name("],
    "character_name": ["function game.character_name("],
    "character_display_name": ["function game.character_display_name("],
    "time": ["function game.time("],
    "weather": ["---@field weather BsxWeather", "game.weather = {}"],
    "world": ["---@field world BsxWorld", "game.world = {}"],
    "map_marker": ["function game.world.map_marker("],
    "target": ["function game.world.target("],
    "time_scale": ["function game.world.time_scale("],
    "set_time": ["function game.world.set_time("],
    "set_weather": ["function game.world.set_weather("],
    "reset_weather": ["function game.world.reset_weather("],
    "teleport": ["function game.world.teleport("],
    "set_time_scale": ["function game.world.set_time_scale("],
    "game_speed": ["function game.world.game_speed("],
    "set_game_speed": ["function game.world.set_game_speed("],
    "ground_height": ["function game.world.ground_height("],
    "raycast": ["function game.world.raycast("],
    "raycast_segment": ["function game.world.raycast_segment("],
    "raycast_dir": ["function game.world.raycast_dir("],
    "map_zoom": ["function game.world.map_zoom("],
    "map_zoom_scale": ["function game.world.map_zoom_scale("],
    "set_map_zoom_scale": ["function game.world.set_map_zoom_scale("],
    "gameplay": ["---@field gameplay BsxGameplay", "game.gameplay = {}"],
    "interact_hold": ["function game.gameplay.interact_hold("],
    "set_interact_hold": ["function game.gameplay.set_interact_hold("],
    "durability_wear": ["function game.gameplay.durability_wear("],
    "set_durability_wear": ["function game.gameplay.set_durability_wear("],
    "gather_multiplier": ["function game.gameplay.gather_multiplier("],
    "set_gather_multiplier": ["function game.gameplay.set_gather_multiplier("],
    "damage_dealt": ["function game.gameplay.damage_dealt("],
    "set_damage_dealt": ["function game.gameplay.set_damage_dealt("],
    "damage_taken": ["function game.gameplay.damage_taken("],
    "set_damage_taken": ["function game.gameplay.set_damage_taken("],
    "skill_xp_multiplier": ["function game.gameplay.skill_xp_multiplier("],
    "set_skill_xp_multiplier": ["function game.gameplay.set_skill_xp_multiplier("],
    "ammo_saving": ["function game.gameplay.ammo_saving("],
    "set_ammo_saving": ["function game.gameplay.set_ammo_saving("],
    "infinite_items": ["function game.gameplay.infinite_items("],
    "set_infinite_items": ["function game.gameplay.set_infinite_items("],
    "stamina_cost_scale": ["function game.gameplay.stamina_cost_scale("],
    "set_stamina_cost_scale": ["function game.gameplay.set_stamina_cost_scale("],
    "mp_cost_scale": ["function game.gameplay.mp_cost_scale("],
    "set_mp_cost_scale": ["function game.gameplay.set_mp_cost_scale("],
    "flight_freedom": ["function game.gameplay.flight_freedom("],
    "set_flight_freedom": ["function game.gameplay.set_flight_freedom("],
    "no_timewrap_cooldown": ["function game.gameplay.no_timewrap_cooldown("],
    "set_no_timewrap_cooldown": ["function game.gameplay.set_no_timewrap_cooldown("],
    "parry_window_scale": ["function game.gameplay.parry_window_scale("],
    "set_parry_window_scale": ["function game.gameplay.set_parry_window_scale("],
    "menu_time_scale": ["function game.gameplay.menu_time_scale("],
    "set_menu_time_scale": ["function game.gameplay.set_menu_time_scale("],
    "stealth": ["function game.gameplay.stealth("],
    "set_stealth": ["function game.gameplay.set_stealth("],
    "no_wanted": ["function game.gameplay.no_wanted("],
    "set_no_wanted": ["function game.gameplay.set_no_wanted("],
    "shop_price_scale": ["function game.gameplay.shop_price_scale("],
    "set_shop_price_scale": ["function game.gameplay.set_shop_price_scale("],
    "craft_cost_scale": ["function game.gameplay.craft_cost_scale("],
    "set_craft_cost_scale": ["function game.gameplay.set_craft_cost_scale("],
    "movement": ["---@field movement BsxMovement", "game.movement = {}"],
    "free_fly": ["function game.movement.free_fly("],
    "set_free_fly": ["function game.movement.set_free_fly("],
    "fly_speed": ["function game.movement.fly_speed("],
    "set_fly_speed": ["function game.movement.set_fly_speed("],
    "speed": ["function game.movement.speed("],
    "set_speed": ["function game.movement.set_speed("],
    "jump_scale": ["function game.movement.jump_scale("],
    "set_jump_scale": ["function game.movement.set_jump_scale("],
    "camera": ["---@field camera BsxCamera", "game.camera = {}"],
    "fov": ["function game.camera.fov("],
    "set_fov": ["function game.camera.set_fov("],
    "pose": ["function game.camera.pose("],
    "roll": ["function game.camera.roll("],
    "set_roll": ["function game.camera.set_roll("],
    "free_cam": ["function game.camera.free_cam("],
    "set_free_cam": ["function game.camera.set_free_cam("],
    "free_cam_speed": ["function game.camera.free_cam_speed("],
    "set_free_cam_speed": ["function game.camera.set_free_cam_speed("],
    "set_free_cam_pos": ["function game.camera.set_free_cam_pos("],
    "dof": ["function game.camera.dof("],
    "set_dof": ["function game.camera.set_dof("],
    "appearance": ["---@field appearance BsxAppearance", "game.appearance = {}"],
    "parts": ["function game.appearance.parts("],
    "set_part_visibility": ["function game.appearance.set_part_visibility("],
    "clear_part_overrides": ["function game.appearance.clear_part_overrides("],
    "customization": ["function game.appearance.customization("],
    "ui": ["---@field ui BsxUiGame", "game.ui = {}"],
    "observed_panels": ["function game.ui.observed_panels("],
    "open_panel": ["function game.ui.open_panel("],
    "in_cutscene": ["function game.in_cutscene("],
    "equipment_snapshot": ["function game.equipment_snapshot("],
    "action": ["function game.combat.action("],
    "damage_actor": ["function game.combat.damage_actor("],
    "damage_result": ["function game.combat.damage_result("],
    "has_item": ["function game.equipment.has_item("],
    "count": ["function game.inventory.count("],
    "list": ["function game.inventory.list(", "function game.stats.list("],
    "find": [
        "function game.items.find(",
        "function game.categories.find(",
        "function game.characters.find(",
        "function game.skills.find(",
        "function game.buffs.find(",
        "function game.quests.find(",
        "function game.stores.find(",
        "function game.craft_tools.find(",
        "function game.recipes.find(",
    ],
    "search": ["function game.items.search("],
    "info": [
        "function game.items.info(",
        "function game.categories.info(",
        "function game.characters.info(",
        "function game.skills.info(",
        "function game.buffs.info(",
        "function game.quests.info(",
        "function game.stores.info(",
        "function game.craft_tools.info(",
        "function game.recipes.info(",
    ],
    "items": ["---@field items BsxItems", "game.items = {}"],
    "categories": ["---@field categories BsxCategories", "game.categories = {}"],
    "characters": ["---@field characters BsxCharacters", "game.characters = {}"],
    "skills": ["---@field skills BsxSkills", "game.skills = {}"],
    "buffs": ["---@field buffs BsxBuffs", "game.buffs = {}"],
    "quests": ["---@field quests BsxQuests", "game.quests = {}"],
    "stores": ["---@field stores BsxStores", "game.stores = {}"],
    "craft_tools": ["---@field craft_tools BsxCraftTools", "game.craft_tools = {}"],
    "recipes": ["---@field recipes BsxRecipes", "game.recipes = {}"],
    "factions": ["---@field factions BsxFactions", "game.factions = {}"],
    "fishing": ["---@field fishing BsxFishing", "game.fishing = {}"],
    "pets": ["---@field pets BsxPets", "game.pets = {}"],
    "mounts": ["---@field mounts BsxMounts", "game.mounts = {}"],
    "minigames": ["---@field minigames BsxMinigames", "game.minigames = {}"],
    "interaction": ["---@field interaction BsxInteraction", "game.interaction = {}"],
    "sublevel": ["function game.skills.sublevel("],
    "sublevels": ["function game.skills.sublevels("],
    "active": ["function game.buffs.active(", "function game.quests.active(", "function game.vfx.active("],
    "agreement": ["function game.factions.agreement("],
    "equipped_dyes": ["function game.appearance.equipped_dyes("],
    "visual_items": ["function game.appearance.visual_items("],
    "item_cooldown_scale": ["function game.gameplay.item_cooldown_scale("],
    "set_item_cooldown_scale": ["function game.gameplay.set_item_cooldown_scale("],
    "loot_drop_scale": ["function game.gameplay.loot_drop_scale("],
    "set_loot_drop_scale": ["function game.gameplay.set_loot_drop_scale("],
    "inventory": ["---@field inventory BsxInventory", "game.inventory = {}"],
    "equip": ["function game.request.equip(", "function game.equipment.equip("],
    "unequip": ["function game.request.unequip(", "function game.equipment.unequip("],
    "use_item": ["function game.request.use_item("],
    "request": ["---@field request BsxRequest", "game.request = {}"],
    "game": ["game = {}"],
    "read_u8": ["function mem.read_u8("],
    "read_u32": ["function mem.read_u32("],
    "read_u64": ["function mem.read_u64("],
    "read_f32": ["function mem.read_f32("],
    "read_ptr": ["function mem.read_ptr("],
    "write_u8": ["function mem.write_u8("],
    "write_u16": ["function mem.write_u16("],
    "write_u32": ["function mem.write_u32("],
    "write_u64": ["function mem.write_u64("],
    "cas_u32": ["function mem.cas_u32("],
    "cas_u64": ["function mem.cas_u64("],
    "write_f32": ["function mem.write_f32("],
    "write_ptr": ["function mem.write_ptr("],
    "mem": ["mem = {}", "---@field mem BsxMemory"],
    "int": ["function config.int("],
    "float": ["function config.float("],
    "bool": ["function config.bool("],
    "string": ["function config.string("],
    "set": ["function config.set("],
    "save": ["function config.save("],
    "config": ["config = {}", "---@field config BsxConfig"],
    "api_version": ["---@field api_version integer"],
    "lua_api": ["---@field lua_api integer"],
    "dev_mode": ["---@field dev_mode boolean"],
    "world_to_screen": ["function game.camera.world_to_screen("],
    "hooks": ["---@field hooks BsxGameHooks", "game.hooks = {}"],
    "tweaks": ["---@field tweaks BsxGameTweaks", "game.tweaks = {}"],
    "set_item": ["function game.tweaks.set_item("],
    "revert_item": ["function game.tweaks.revert_item("],
    "revert_all": ["function game.tweaks.revert_all("],
    "set_gameplay": ["function game.tweaks.set_gameplay("],
    "revert_gameplay": ["function game.tweaks.revert_gameplay("],
    "gameplay_list": ["function game.tweaks.gameplay_list("],
    "set_store": ["function game.tweaks.set_store("],
    "revert_store": ["function game.tweaks.revert_store("],
    "store_list": ["function game.tweaks.store_list("],
    "set_buff": ["function game.tweaks.set_buff("],
    "revert_buff": ["function game.tweaks.revert_buff("],
    "buff_list": ["function game.tweaks.buff_list("],
    "set_craft_tool": ["function game.tweaks.set_craft_tool("],
    "revert_craft_tool": ["function game.tweaks.revert_craft_tool("],
    "craft_tool_list": ["function game.tweaks.craft_tool_list("],
    "input": ["---@field input BsxGameInput", "game.input = {}"],
    "block_flags": ["function game.input.block_flags("],
    "set_capture": ["function game.input.set_capture("],
    "nearby": ["function game.actors.nearby("],
    "screen_bounds": ["function game.actors.screen_bounds("],
    "unproject_ray": ["function game.camera.unproject_ray("],
    "export_preset": ["function game.appearance.export_preset("],
    "apply_preset": ["function game.appearance.apply_preset("],
    "item_is_dyeable": ["function game.item_is_dyeable("],
    "set_recipe": ["function game.tweaks.set_recipe("],
    "revert_recipe": ["function game.tweaks.revert_recipe("],
    "recipe_list": ["function game.tweaks.recipe_list("],
    "has_aggro": ["function game.actors.has_aggro("],
    "max_level": ["function game.skills.max_level("],
    "set_max_level": ["function game.skills.set_max_level("],
    "learn": ["function game.skills.learn("],
    "reset": [
        "function game.skills.reset(",
        "function game.blood.reset(",
        "function game.physics.reset(",
        "function game.photo.reset(",
    ],
    "wind_scale": ["function game.world.wind_scale("],
    "spawn_actor": ["function game.world.spawn_actor("],
    "despawn_actor": ["function game.world.despawn_actor("],
    "clear_spawned_actors": ["function game.world.clear_spawned_actors("],
    "spawned_actors": ["function game.world.spawned_actors("],
    "set_actor_pacified": ["function game.world.set_actor_pacified("],
    "pacify_enemies": ["function game.world.pacify_enemies("],
    "set_pacify_enemies": ["function game.world.set_pacify_enemies("],
    "set_wind_scale": ["function game.world.set_wind_scale("],
    "trails_enabled": ["function game.world.trails_enabled("],
    "set_trails_enabled": ["function game.world.set_trails_enabled("],
    "parry_range_scale": ["function game.gameplay.parry_range_scale("],
    "set_parry_range_scale": ["function game.gameplay.set_parry_range_scale("],
    "conquest_gauge_scale": ["function game.gameplay.conquest_gauge_scale("],
    "set_conquest_gauge_scale": ["function game.gameplay.set_conquest_gauge_scale("],
    "ignore_wanted_surcharge": ["function game.gameplay.ignore_wanted_surcharge("],
    "set_ignore_wanted_surcharge": ["function game.gameplay.set_ignore_wanted_surcharge("],
    "character_scale": ["function game.appearance.character_scale("],
    "set_character_scale": ["function game.appearance.set_character_scale("],
    "dye_palettes": ["function game.appearance.dye_palettes("],
    "set_decoration": ["function game.appearance.set_decoration("],
    "rebuild": ["function game.appearance.rebuild("],
    "close_panel": ["function game.ui.close_panel("],
    "catch_multiplier": ["function game.fishing.catch_multiplier("],
    "set_catch_multiplier": ["function game.fishing.set_catch_multiplier("],
    "bug_catch_multiplier": ["function game.fishing.bug_catch_multiplier("],
    "set_bug_catch_multiplier": ["function game.fishing.set_bug_catch_multiplier("],
    "trap_chance_scale": ["function game.fishing.trap_chance_scale("],
    "set_trap_chance_scale": ["function game.fishing.set_trap_chance_scale("],
    "observed": ["function game.pets.observed("],
    "loose_loot_blocked": ["function game.pets.loose_loot_blocked("],
    "set_loose_loot_blocked": ["function game.pets.set_loose_loot_blocked("],
    "body_loot_blocked": ["function game.pets.body_loot_blocked("],
    "set_body_loot_blocked": ["function game.pets.set_body_loot_blocked("],
    "summon": ["function game.pets.summon("],
    "dismiss": ["function game.pets.dismiss("],
    "dragon_anywhere": ["function game.mounts.dragon_anywhere("],
    "set_dragon_anywhere": ["function game.mounts.set_dragon_anywhere("],
    "display_stamina_lock": ["function game.mounts.display_stamina_lock("],
    "set_display_stamina_lock": ["function game.mounts.set_display_stamina_lock("],
    "ban_bypass": ["function game.minigames.ban_bypass("],
    "set_ban_bypass": ["function game.minigames.set_ban_bypass("],
    "ban_duration_days": ["function game.minigames.ban_duration_days("],
    "set_ban_duration_days": ["function game.minigames.set_ban_duration_days("],
    "boss_rush_limit_scale": ["function game.minigames.boss_rush_limit_scale("],
    "set_boss_rush_limit_scale": ["function game.minigames.set_boss_rush_limit_scale("],
    "auto_pickup": ["function game.interaction.auto_pickup("],
    "vfx": ["---@field vfx BsxVfx", "game.vfx = {}"],
    "available": ["function game.vfx.available(", "function game.audio.available("],
    "catalog": ["function game.vfx.catalog(", "function game.audio.catalog("],
    "sockets": ["function game.vfx.sockets("],
    "socket_transform": ["function game.vfx.socket_transform("],
    "spawn": ["function game.vfx.spawn("],
    "stop_all": ["function game.vfx.stop_all("],
    "combat": ["---@field combat BsxCombat", "game.combat = {}"],
    "audio": ["---@field audio BsxAudioGame", "game.audio = {}"],
    "render": ["---@field render BsxRender", "game.render = {}"],
    "find_by_name": ["function game.stats.find_by_name("],
    "is_groggy": ["function game.actors.is_groggy("],
    "add_groggy": ["function game.actors.add_groggy("],
    "apply_impulse": ["function game.actors.apply_impulse("],
    "stat": ["function game.actors.stat("],
    "has": ["function game.buffs.has("],
    "apply": ["function game.buffs.apply("],
    "remove": ["function game.inventory.remove(", "function game.buffs.remove("],
    "clear": ["function game.buffs.clear("],
    "damage_dealt_scale": ["function game.combat.damage_dealt_scale("],
    "set_damage_dealt_scale": ["function game.combat.set_damage_dealt_scale("],
    "damage_taken_scale": ["function game.combat.damage_taken_scale("],
    "set_damage_taken_scale": ["function game.combat.set_damage_taken_scale("],
    "attack_speed_scale": ["function game.combat.attack_speed_scale("],
    "set_attack_speed_scale": ["function game.combat.set_attack_speed_scale("],
    "move_speed_scale": ["function game.combat.move_speed_scale("],
    "set_move_speed_scale": ["function game.combat.set_move_speed_scale("],
    "action_speed_scale": ["function game.combat.action_speed_scale("],
    "set_action_speed_scale": ["function game.combat.set_action_speed_scale("],
    "hitstop": ["function game.combat.hitstop("],
    "knockback_scale": ["function game.combat.knockback_scale("],
    "set_knockback_scale": ["function game.combat.set_knockback_scale("],
    "life_steal": ["function game.combat.life_steal("],
    "set_life_steal": ["function game.combat.set_life_steal("],
    "groggy_scale": ["function game.combat.groggy_scale("],
    "set_groggy_scale": ["function game.combat.set_groggy_scale("],
    "set_stat_bonus": ["function game.combat.set_stat_bonus("],
    "clear_stat_bonuses": ["function game.combat.clear_stat_bonuses("],
    "stat_bonuses": ["function game.combat.stat_bonuses("],
    "hp_regen_scale": ["function game.gameplay.hp_regen_scale("],
    "set_hp_regen_scale": ["function game.gameplay.set_hp_regen_scale("],
    "stamina_regen_scale": ["function game.gameplay.stamina_regen_scale("],
    "set_stamina_regen_scale": ["function game.gameplay.set_stamina_regen_scale("],
    "mp_regen_scale": ["function game.gameplay.mp_regen_scale("],
    "set_mp_regen_scale": ["function game.gameplay.set_mp_regen_scale("],
    "no_fall_damage": ["function game.gameplay.no_fall_damage("],
    "set_no_fall_damage": ["function game.gameplay.set_no_fall_damage("],
    "day_speed": ["function game.world.day_speed("],
    "set_day_speed": ["function game.world.set_day_speed("],
    "fast_travel_anywhere": ["function game.world.fast_travel_anywhere("],
    "set_fast_travel_anywhere": ["function game.world.set_fast_travel_anywhere("],
    "resolution_scale": ["function game.render.resolution_scale("],
    "set_resolution_scale": ["function game.render.set_resolution_scale("],
    "event_id": ["function game.audio.event_id("],
    "observed_objects": ["function game.audio.observed_objects("],
    "observed_events": ["function game.audio.observed_events("],
    "post": ["function game.audio.post("],
    "post_banked": ["function game.audio.post_banked("],
    "stop": ["function game.audio.stop("],
    "set_rtpc": ["function game.audio.set_rtpc("],
    "set_state": ["function game.audio.set_state("],
    "set_switch": ["function game.audio.set_switch("],
    "state": ["function game.ui.state("],
    "blood": ["---@field blood BsxBlood", "game.blood = {}"],
    "physics": ["---@field physics BsxPhysics", "game.physics = {}"],
    "distance_scale": ["function game.camera.distance_scale("],
    "set_distance_scale": ["function game.camera.set_distance_scale("],
    "offset": ["function game.camera.offset("],
    "set_offset": ["function game.camera.set_offset("],
    "turn_speed": ["function game.camera.turn_speed("],
    "set_turn_speed": ["function game.camera.set_turn_speed("],
    "rig": ["function game.camera.rig("],
    "set_rig": ["function game.camera.set_rig("],
    "reset_rig": ["function game.camera.reset_rig("],
    "gamepad_camera": ["function game.input.gamepad_camera("],
    "set_gamepad_camera": ["function game.input.set_gamepad_camera("],
    "reset_gamepad_camera": ["function game.input.reset_gamepad_camera("],
    "letterbox": ["function game.ui.letterbox("],
    "set_letterbox": ["function game.ui.set_letterbox("],
    "hud_elements": ["function game.ui.hud_elements("],
    "hud_element": ["function game.ui.hud_element("],
    "set_hud_element": ["function game.ui.set_hud_element("],
    "add_class": ["function game.ui.add_class("],
    "remove_class": ["function game.ui.remove_class("],
    "set_float_property": ["function game.ui.set_float_property("],
    "clear_hud_overrides": ["function game.ui.clear_hud_overrides("],
    "settings": ["function game.blood.settings("],
    "decal_lifetime_scale": ["function game.blood.decal_lifetime_scale("],
    "splatter_scale": ["function game.blood.splatter_scale("],
    "set_decal_lifetime_scale": ["function game.blood.set_decal_lifetime_scale("],
    "set_decal_fade_scale": ["function game.blood.set_decal_fade_scale("],
    "set_splatter_scale": ["function game.blood.set_splatter_scale("],
    "set_splatter_lifetime_scale": ["function game.blood.set_splatter_lifetime_scale("],
    "set_pool_scale": ["function game.blood.set_pool_scale("],
    "set_pool_lifetime_scale": ["function game.blood.set_pool_lifetime_scale("],
    "set_max_body_decals": ["function game.blood.set_max_body_decals("],
    "get_droplet_count_scale": ["function game.blood.get_droplet_count_scale("],
    "get_spray_velocity_scale": ["function game.blood.get_spray_velocity_scale("],
    "get_gravity_scale": ["function game.blood.get_gravity_scale("],
    "get_sim_speed_scale": ["function game.blood.get_sim_speed_scale("],
    "get_opacity_scale": ["function game.blood.get_opacity_scale("],
    "get_decal_all_surfaces": ["function game.blood.get_decal_all_surfaces("],
    "get_wetness_duration_scale": ["function game.blood.get_wetness_duration_scale("],
    "set_droplet_count_scale": ["function game.blood.set_droplet_count_scale("],
    "set_spray_velocity_scale": ["function game.blood.set_spray_velocity_scale("],
    "set_gravity_scale": ["function game.blood.set_gravity_scale("],
    "set_sim_speed_scale": ["function game.blood.set_sim_speed_scale("],
    "set_opacity_scale": ["function game.blood.set_opacity_scale("],
    "set_decal_all_surfaces": ["function game.blood.set_decal_all_surfaces("],
    "set_wetness_duration_scale": ["function game.blood.set_wetness_duration_scale("],
    "get_crisp_blood_decals": ["function game.blood.get_crisp_blood_decals("],
    "get_blood_tint_r": ["function game.blood.get_blood_tint_r("],
    "get_blood_tint_g": ["function game.blood.get_blood_tint_g("],
    "get_blood_tint_b": ["function game.blood.get_blood_tint_b("],
    "get_body_wet_gloss": ["function game.blood.get_body_wet_gloss("],
    "get_body_stain_opacity": ["function game.blood.get_body_stain_opacity("],
    "get_body_slope_sharpness": ["function game.blood.get_body_slope_sharpness("],
    "get_body_blood_scale": ["function game.blood.get_body_blood_scale("],
    "get_unlimited_blood_pools": ["function game.blood.get_unlimited_blood_pools("],
    "get_multi_hit_blood_count": ["function game.blood.get_multi_hit_blood_count("],
    "get_weapon_blood_lifetime_scale": ["function game.blood.get_weapon_blood_lifetime_scale("],
    "get_weapon_blood_opacity_scale": ["function game.blood.get_weapon_blood_opacity_scale("],
    "get_player_attacker_spatter": ["function game.blood.get_player_attacker_spatter("],
    "get_player_spatter_intensity": ["function game.blood.get_player_spatter_intensity("],
    "get_player_blood_duration_sec": ["function game.blood.get_player_blood_duration_sec("],
    "get_spawn_hit_blood_pools": ["function game.blood.get_spawn_hit_blood_pools("],
    "get_corpse_bleed_pools": ["function game.blood.get_corpse_bleed_pools("],
    "get_arterial_spray_bursts": ["function game.blood.get_arterial_spray_bursts("],
    "get_bloody_footprints": ["function game.blood.get_bloody_footprints("],
    "get_max_spawned_blood_pools": ["function game.blood.get_max_spawned_blood_pools("],
    "get_spawned_blood_scale": ["function game.blood.get_spawned_blood_scale("],
    "set_crisp_blood_decals": ["function game.blood.set_crisp_blood_decals("],
    "set_blood_tint_r": ["function game.blood.set_blood_tint_r("],
    "set_blood_tint_g": ["function game.blood.set_blood_tint_g("],
    "set_blood_tint_b": ["function game.blood.set_blood_tint_b("],
    "set_body_wet_gloss": ["function game.blood.set_body_wet_gloss("],
    "set_body_stain_opacity": ["function game.blood.set_body_stain_opacity("],
    "set_body_slope_sharpness": ["function game.blood.set_body_slope_sharpness("],
    "set_body_blood_scale": ["function game.blood.set_body_blood_scale("],
    "set_unlimited_blood_pools": ["function game.blood.set_unlimited_blood_pools("],
    "set_multi_hit_blood_count": ["function game.blood.set_multi_hit_blood_count("],
    "set_weapon_blood_lifetime_scale": ["function game.blood.set_weapon_blood_lifetime_scale("],
    "set_weapon_blood_opacity_scale": ["function game.blood.set_weapon_blood_opacity_scale("],
    "set_player_attacker_spatter": ["function game.blood.set_player_attacker_spatter("],
    "set_player_spatter_intensity": ["function game.blood.set_player_spatter_intensity("],
    "set_player_blood_duration_sec": ["function game.blood.set_player_blood_duration_sec("],
    "set_spawn_hit_blood_pools": ["function game.blood.set_spawn_hit_blood_pools("],
    "set_corpse_bleed_pools": ["function game.blood.set_corpse_bleed_pools("],
    "set_arterial_spray_bursts": ["function game.blood.set_arterial_spray_bursts("],
    "set_bloody_footprints": ["function game.blood.set_bloody_footprints("],
    "set_max_spawned_blood_pools": ["function game.blood.set_max_spawned_blood_pools("],
    "set_spawned_blood_scale": ["function game.blood.set_spawned_blood_scale("],
    "clear_spawned_blood": ["function game.blood.clear_spawned_blood("],
    "clean_player_blood": ["function game.blood.clean_player_blood("],
    "set_settings": ["function game.blood.set_settings("],
    "configure": ["function game.blood.configure("],
    "spawn_prop": ["function game.world.spawn_prop("],
    "despawn_prop": ["function game.world.despawn_prop("],
    "clear_spawned_props": ["function game.world.clear_spawned_props("],
    "spawned_props": ["function game.world.spawned_props("],
    "list_destructible_props": ["function game.world.list_destructible_props("],
    "destruction": ["function game.physics.destruction("],
    "npc_collision": ["function game.physics.npc_collision("],
    "ragdoll_state": ["function game.physics.ragdoll_state("],
    "ragdoll_tuning": ["function game.physics.ragdoll_tuning("],
    "get_ragdoll_never_freeze": ["function game.physics.get_ragdoll_never_freeze("],
    "get_ragdoll_unclamp_speed": ["function game.physics.get_ragdoll_unclamp_speed("],
    "get_ragdoll_death_launch_scale": ["function game.physics.get_ragdoll_death_launch_scale("],
    "get_ragdoll_gravity_factor": ["function game.physics.get_ragdoll_gravity_factor("],
    "get_ragdoll_linear_damping": ["function game.physics.get_ragdoll_linear_damping("],
    "get_ragdoll_angular_damping": ["function game.physics.get_ragdoll_angular_damping("],
    "get_destruction_fragility": ["function game.physics.get_destruction_fragility("],
    "get_destruction_easy_shatter": ["function game.physics.get_destruction_easy_shatter("],
    "get_destruction_contact_break_scale": ["function game.physics.get_destruction_contact_break_scale("],
    "get_destruction_debris_scatter_scale": ["function game.physics.get_destruction_debris_scatter_scale("],
    "get_destruction_debris_gravity_factor": ["function game.physics.get_destruction_debris_gravity_factor("],
    "get_destruction_debris_linear_damping": ["function game.physics.get_destruction_debris_linear_damping("],
    "get_destruction_debris_angular_damping": ["function game.physics.get_destruction_debris_angular_damping("],
    "get_destruction_debris_mass": ["function game.physics.get_destruction_debris_mass("],
    "get_world_gravity_scale": ["function game.physics.get_world_gravity_scale("],
    "get_destruction_damage_scale": ["function game.physics.get_destruction_damage_scale("],
    "get_destruction_one_hit_destroy": ["function game.physics.get_destruction_one_hit_destroy("],
    "get_destruction_chain_reaction_scale": ["function game.physics.get_destruction_chain_reaction_scale("],
    "get_destruction_debris_no_cull": ["function game.physics.get_destruction_debris_no_cull("],
    "get_destruction_debris_restitution": ["function game.physics.get_destruction_debris_restitution("],
    "get_destruction_debris_friction": ["function game.physics.get_destruction_debris_friction("],
    "get_destruction_debris_max_linear_speed": ["function game.physics.get_destruction_debris_max_linear_speed("],
    "get_destruction_debris_max_angular_speed": ["function game.physics.get_destruction_debris_max_angular_speed("],
    "get_destruction_debris_density": ["function game.physics.get_destruction_debris_density("],
    "get_destruction_unlock_disabled": ["function game.physics.get_destruction_unlock_disabled("],
    "get_air_density": ["function game.physics.get_air_density("],
    "set_destruction": ["function game.physics.set_destruction("],
    "reset_destruction": ["function game.physics.reset_destruction("],
    "set_npc_collision": ["function game.physics.set_npc_collision("],
    "trigger_ragdoll": ["function game.physics.trigger_ragdoll("],
    "trigger_fall": ["function game.physics.trigger_fall("],
    "set_ragdoll_tuning": ["function game.physics.set_ragdoll_tuning("],
    "reset_ragdoll_tuning": ["function game.physics.reset_ragdoll_tuning("],
    "set_ragdoll_never_freeze": ["function game.physics.set_ragdoll_never_freeze("],
    "set_ragdoll_unclamp_speed": ["function game.physics.set_ragdoll_unclamp_speed("],
    "set_ragdoll_death_launch_scale": ["function game.physics.set_ragdoll_death_launch_scale("],
    "set_ragdoll_gravity_factor": ["function game.physics.set_ragdoll_gravity_factor("],
    "set_ragdoll_linear_damping": ["function game.physics.set_ragdoll_linear_damping("],
    "set_ragdoll_angular_damping": ["function game.physics.set_ragdoll_angular_damping("],
    "apply_ragdoll_impulse": ["function game.physics.apply_ragdoll_impulse("],
    "blast_ragdolls": ["function game.physics.blast_ragdolls("],
    "set_destruction_fragility": ["function game.physics.set_destruction_fragility("],
    "set_destruction_easy_shatter": ["function game.physics.set_destruction_easy_shatter("],
    "set_destruction_contact_break_scale": ["function game.physics.set_destruction_contact_break_scale("],
    "set_destruction_debris_scatter_scale": ["function game.physics.set_destruction_debris_scatter_scale("],
    "set_destruction_debris_gravity_factor": ["function game.physics.set_destruction_debris_gravity_factor("],
    "set_destruction_debris_linear_damping": ["function game.physics.set_destruction_debris_linear_damping("],
    "set_destruction_debris_angular_damping": ["function game.physics.set_destruction_debris_angular_damping("],
    "set_destruction_debris_mass": ["function game.physics.set_destruction_debris_mass("],
    "wake_area": ["function game.physics.wake_area("],
    "set_world_gravity_scale": ["function game.physics.set_world_gravity_scale("],
    "set_destruction_damage_scale": ["function game.physics.set_destruction_damage_scale("],
    "set_destruction_one_hit_destroy": ["function game.physics.set_destruction_one_hit_destroy("],
    "set_destruction_chain_reaction_scale": ["function game.physics.set_destruction_chain_reaction_scale("],
    "set_destruction_debris_no_cull": ["function game.physics.set_destruction_debris_no_cull("],
    "set_destruction_debris_restitution": ["function game.physics.set_destruction_debris_restitution("],
    "set_destruction_debris_friction": ["function game.physics.set_destruction_debris_friction("],
    "set_destruction_debris_max_linear_speed": ["function game.physics.set_destruction_debris_max_linear_speed("],
    "set_destruction_debris_max_angular_speed": ["function game.physics.set_destruction_debris_max_angular_speed("],
    "set_destruction_debris_density": ["function game.physics.set_destruction_debris_density("],
    "set_destruction_unlock_disabled": ["function game.physics.set_destruction_unlock_disabled("],
    "set_air_density": ["function game.physics.set_air_density("],
    "break_radius": ["function game.physics.break_radius("],
    "blast_bodies": ["function game.physics.blast_bodies("],
    "vortex_step": ["function game.physics.vortex_step("],
    "antigrav_pulse": ["function game.physics.antigrav_pulse("],
    "apply_bone_impulse": ["function game.physics.apply_bone_impulse("],
    "photo": ["---@field photo BsxPhoto", "game.photo = {}"],
    "availability": ["function game.photo.availability("],
    "bones": ["function game.photo.bones("],
    "play_pose": ["function game.photo.play_pose("],
    "stop_pose": ["function game.photo.stop_pose("],
    "set_pose_control": ["function game.photo.set_pose_control("],
    "set_expression": ["function game.photo.set_expression("],
    "set_look_at": ["function game.photo.set_look_at("],
    "set_character_transform": ["function game.photo.set_character_transform("],
    "set_idle_props": ["function game.photo.set_idle_props("],
    "set_bone_gizmo": ["function game.photo.set_bone_gizmo("],
    "clear_bones": ["function game.photo.clear_bones("],
    "set_ik_target": ["function game.photo.set_ik_target("],
    "clear_ik": ["function game.photo.clear_ik("],
    "set_cloth": ["function game.photo.set_cloth("],
    "reset_cloth": ["function game.photo.reset_cloth("],
    "set_world_speed": ["function game.photo.set_world_speed("],
    "set_light": ["function game.photo.set_light("],
    "set_lantern_suppressed": ["function game.photo.set_lantern_suppressed("],
}

SANDBOX_FIELDS = {
    # LuaLS supplies these LuaJIT globals; the sandbox narrows them.
    "ffi": ["ffi = nil"], "gc": [], "metatype": [], "require": [],
    "resume": [], "wrap": [], "coroutine": [], "unpack": [], "tonumber": [],
    "load": [], "loadstring": [], "xpcall": [], "_G": [], "__index": [],
    "byte": [], "char": [], "find": [], "format": [], "rep": [], "match": [], "gmatch": [], "gsub": [],
    "lower": [], "upper": [], "reverse": [], "sub": [], "string": [],
    "concat": [], "insert": [], "remove": [], "sort": [], "table": [],
    "time": [], "os": [],
    "on": ["function bsx.on("], "off": ["function bsx.off("], "hotkey": ["function bsx.hotkey("],
    "after": ["function bsx.after("], "every": ["function bsx.every("], "log": ["function bsx.log("],
    "read": ["function fs.read("], "write": ["function fs.write("],
    "exists": ["function fs.exists("], "list": ["function fs.list("],
    "delete": ["function fs.delete("], "mkdir": ["function fs.mkdir("],
    "fs": ["---@field fs BsxFs"], "bsx": ["bsx = {}"],
}
JSON_FIELDS = {
    "encode": ["function json.encode("],
    "decode": ["function json.decode("],
    "json": ["---@field json BsxJson"],
}

SAVE_FIELDS = {
    "get": ["function save.get("], "set": ["function save.set("],
    "save": ["---@field save BsxSave"],
}
BUS_FIELDS = {
    "on": ["function bus.on("], "emit": ["function bus.emit("],
    "provide": ["function bus.provide("], "call": ["function bus.call("],
    "bus": ["---@field bus BsxBus", "bsx.bus = {}"],
    "export": ["function bsx.export("],
    "mods": ["---@field mods BsxMods", "bsx.mods = {}"],
    "list": ["function mods.list("],
    "get": ["function mods.get("],
}
UI_FIELDS = {
    "panel": ["function ui.panel("],
    "hud": ["function ui.hud("],
    "toast": ["function ui.toast("],
    "mcm": ["function ui.mcm("],
    "mouse": ["function ui.mouse("],
    "ui": ["---@field ui BsxUi", "bsx.ui = {}"],
    "clear": ["function draw.clear("],
    "line": ["function draw.line("],
    "rect": ["function draw.rect("],
    "circle": ["function draw.circle("],
    "text": ["function draw.text("],
    "world_label": ["function draw.world_label("],
    "triangle": ["function draw.triangle("],
    "image": ["function draw.image("],
    "measure_text": ["function draw.measure_text("],
    "world_line": ["function draw.world_line("],
    "world_circle": ["function draw.world_circle("],
    "world_sphere": ["function draw.world_sphere("],
    "draw": ["---@field draw BsxDraw", "bsx.draw = {}"],
}
AUDIO_FIELDS = {
    "play": ["function audio.play("],
    "stop_all": ["function audio.stop_all("],
    "master_volume": ["function audio.master_volume("],
    "set_master_volume": ["function audio.set_master_volume("],
    "audio": ["---@field audio BsxAudio", "bsx.audio = {}"],
}
TWEEN_FIELDS = {
    "to": ["function tween.to("],
    "cancel_all": ["function tween.cancel_all("],
    "tween": ["---@field tween BsxTween", "bsx.tween = {}"],
}
MEMORY_FIELDS = {
    "info": ["function memory.info("],
    "trim": ["function memory.trim("],
    "memory": ["---@field memory BsxProcessMemory", "bsx.memory = {}"],
}
SYSTEM_FIELDS = {
    "info": ["function system.info("],
    "copy_text": ["function system.copy_text("],
    "paste_text": ["function system.paste_text("],
    "system": ["---@field system BsxSystem", "bsx.system = {}"],
}
POLICY_FIELDS = {
    "scale_precipitation": ["function game.weather.scale_precipitation("],
    "reset_precipitation": ["function game.weather.reset_precipitation("],
    "dust_base_unclamped": ["function game.weather.dust_base_unclamped("],
    "__call": ["---@operator call:"], "__metatable": [],
}


def test_registered_tables_and_functions_are_typed():
    meta = META.read_text(encoding="utf-8")
    modules = section(source("modules.cpp"), "void setup_modules(", "\n}\n}")
    sandbox = section(source("sandbox.cpp"), "int setup_sandbox(", "\nvoid push_event(")
    save = section(source("cosave.cpp"), "void setup_save_module(", "\nvoid register_save(")
    bus = section(source("bus.cpp"), "void setup_bus_module(", "\n}")
    ui = section(source("ui.cpp"), "void setup_ui_module(", "\n}")
    audio = section(source("audio_module.cpp"), "void setup_audio_module(", "\n}")
    tween = section(source("modules.cpp"), "void setup_tween_module(", "\n}")
    memory_mod = section(source("modules.cpp"), "void setup_memory_module(", "\n}")
    system_mod = section(source("modules.cpp"), "void setup_system_module(", "\n}")
    json_mod = section(source("json_module.cpp"), "void setup_json_module(", "\n}")
    policy = section(source("policy_helpers.inc"), "void setup_weather_policy(", "\n}")
    # guard() registers wrappers for restricted standard-library functions.
    sandbox_names = registrations(sandbox) | set(re.findall(
        r'\bguard\(\s*L\s*,\s*"([A-Za-z_][\w]*)"', sandbox
    ))
    # Do not silently ignore dynamically named registrations. The pack's
    # intentional conditional is checked separately below.
    for text in (modules, sandbox, save, bus, ui, audio, tween, memory_mod, system_mod, json_mod, policy):
        for argument in re.findall(r'lua_setfield\(\s*L\s*,\s*[^,]+,\s*([^)]*)\)', text):
            assert re.fullmatch(r'\s*"[^"]+"\s*', argument), argument
        for argument in re.findall(r'\b(?:closure|function|guard)\(\s*L\s*,\s*([^,]+)', text):
            assert re.fullmatch(r'\s*"[^"]+"\s*', argument), argument
    for text, expected in [(modules, MODULE_FIELDS), (save, SAVE_FIELDS),
                           (bus, BUS_FIELDS), (ui, UI_FIELDS), (audio, AUDIO_FIELDS),
                           (tween, TWEEN_FIELDS), (memory_mod, MEMORY_FIELDS),
                           (system_mod, SYSTEM_FIELDS), (json_mod, JSON_FIELDS), (policy, POLICY_FIELDS)]:
        assert_registration_coverage(registrations(text), expected, meta)
    assert_registration_coverage(sandbox_names, SANDBOX_FIELDS, meta)
    for text, expected, repeated in [
        (modules, MODULE_FIELDS, {"mem": 2, "config": 2, "list": 4, "add": 3, "equip": 2, "unequip": 2, "find": 9, "info": 9, "status": 4, "active": 3, "remove": 2, "available": 2, "catalog": 2, "reset": 4, "__call": 3, "__metatable": 3}),
        (sandbox, SANDBOX_FIELDS, {"require": 2}), (save, SAVE_FIELDS, {}),  # native or folder require
        (bus, BUS_FIELDS, {}),
        (ui, UI_FIELDS, {}),
        (audio, AUDIO_FIELDS, {}),
        (tween, TWEEN_FIELDS, {}),
        (memory_mod, MEMORY_FIELDS, {}),
        (system_mod, SYSTEM_FIELDS, {}),
        (json_mod, JSON_FIELDS, {}),
        (policy, POLICY_FIELDS, {}),
    ]:
        expected_counts = {name: repeated.get(name, 1) for name in expected}
        assert registration_counts(text) == expected_counts

    for method in ("off", "stop", "cancel", "active"):
        assert f"function handle:{method}(" in meta, method

    # pack() registers two methods by a conditional rather than literal setfield.
    pack = section(source("modules.cpp"), "int pack(lua_State* L)", "\n// Lua API 2.")
    assert re.search(r'status\s*\?\s*"status"\s*:\s*"address"', pack)
    assert "function pack:address(" in meta and "function pack:status(" in meta
    # Console print is an additional standard global, not a BSX module method.
    assert re.search(r'lua_setglobal\(\s*L\s*,\s*"print"\s*\)', source("console.cpp"))
    assert "the console has print" in meta


def test_luajit_whitelist_is_reviewed_when_it_changes():
    sandbox = section(source("sandbox.cpp"), "int setup_sandbox(", "\nvoid push_event(")
    expected = {
        "base": {"assert", "error", "ipairs", "next", "pairs", "pcall", "select",
                 "tonumber", "tostring", "type", "unpack", "xpcall", "rawequal",
                 "rawget", "rawset", "getmetatable", "setmetatable", "_VERSION",
                 "math", "bit"},
        "coroutines": {"create", "running", "status", "yield", "isyieldable"},
        "strings": {"byte", "char", "find", "format", "gmatch", "gsub", "len", "lower", "match", "rep",
                    "reverse", "sub", "upper"},
        "tables": {"concat", "insert", "remove", "sort"},
        "os": {"clock", "time"},
    }
    for name, fields in expected.items():
        match = re.search(r'const char\*\s+' + name + r'\[\]\s*=\s*\{([^}]*)\}', sandbox)
        assert match, name
        assert set(re.findall(r'"([^"]+)"', match.group(1))) == fields, name


def test_included_helper_sources_are_classified():
    includes = set(re.findall(r'^#include "([^"]+\.inc)"', source("modules.cpp"), re.MULTILINE))
    assert includes == {"request_helpers.inc", "read_helpers.inc", "position_helpers.inc",
                        "policy_helpers.inc", "inventory_snapshots.inc", "rule_helpers.inc", "ability_helpers.inc"}
    rule_helpers = source("rule_helpers.inc")
    # Rule handles are built from a method table, not lua_setfield registrations on modules.
    methods = set(re.findall(r'\{"(\w+)", rule_\w+\}', rule_helpers))
    assert methods == {"set", "when", "enable", "hits", "active", "remove"}
    meta = META.read_text(encoding="utf-8")
    for method in methods:
        assert f"function rule:{method}(" in meta, method
    ui_methods = set(re.findall(r'\{"(\w+)", panel_\w+\}', source("ui.cpp")))
    assert ui_methods == {
        "text", "separator", "button", "checkbox", "slider",
        "same_line", "progress", "combo", "input_text", "hotkey", "section", "end_section",
        "color", "begin_tab_bar", "tab", "end_tab", "end_tab_bar",
        "begin_child", "end_child", "begin_table", "table_row", "table_cell", "end_table",
        "tree", "end_tree", "drag_float", "colored_text", "multiline", "tooltip",
        "listbox", "set_next_width", "push_color", "pop_color", "set_theme",
        "set_text", "set_value", "set_items", "set_title", "set_hud", "set_solo", "clear", "remove", "active",
    }
    for method in ui_methods:
        assert f"function ui_panel:{method}(" in meta, method
    keys = set(re.findall(r'key != "(\w+)"', rule_helpers))
    assert class_fields(meta, "CdalRuleSpec") == keys == {"expect", "enabled", "after", "context", "buffer", "unwind", "before", "when", "each", "set", "ret", "jump", "stop_on_failure"}
    request = source("request_helpers.inc")
    assert not re.search(r'\b(?:lua_setfield|lua_setglobal|number_field|decimal_field)\s*\(', request)
    policy = source("policy_helpers.inc")
    setup = section(policy, "void setup_weather_policy(", "\n}")
    assert registration_counts(policy) == registration_counts(setup)


def class_fields(meta, name):
    match = re.search(r'^---@class\s+' + re.escape(name) +
                      r'(?:\s*:\s*(\w+))?[^\n]*\n((?:---@field[^\n]*\n)*)',
                      meta, re.MULTILINE)
    assert match, f"missing class {name}"
    fields = set()
    for value in re.findall(r"^---@field\s+(\['[^']+'\]|\[[^]]+\]|\w+\??)",
                            match.group(2), re.MULTILINE):
        fields.add(value[2:-2] if value.startswith("['") else value.rstrip("?"))
    return fields | (class_fields(meta, match.group(1)) if match.group(1) else set())


EVENT_CLASSES = {
    "plugins_loaded": "BsxEmptyEvent", "frame": "BsxFrameEvent",
    "save_load": "BsxSaveLoadEvent", "equip": "BsxEquipmentRequestEvent",
    "unequip": "BsxEquipmentRequestEvent", "save_loaded": "BsxSaveLoadedEvent",
    "equip_applied": "BsxEquipmentAppliedEvent", "unequip_applied": "BsxEquipmentAppliedEvent",
    "world_ready": "BsxWorldReadyEvent", "title_screen": "BsxEmptyEvent",
    "load_request": "BsxLoadRequestEvent", "weapon_swap": "BsxWeaponSwapEvent",
    "quick_slot_use": "BsxQuickSlotUseEvent", "quick_slot_use_after": "BsxQuickSlotUseAfterEvent",
    "movie": "BsxMovieEvent", "battle_state": "BsxBattleStateEvent", "key": "BsxKeyEvent", "gamepad": "BsxGamepadEvent",
    "stat_change": "BsxStatChangeEvent", "save_load_after": "BsxSaveLoadAfterEvent",
    "equip_after": "BsxEquipmentAfterEvent", "unequip_after": "BsxEquipmentAfterEvent",
    "load_request_after": "BsxLoadRequestAfterEvent", "weapon_swap_after": "BsxWeaponSwapAfterEvent",
    "movie_after": "BsxMovieAfterEvent", "battle_state_after": "BsxBattleStateEvent",
    "hit": "BsxHitEvent", "death": "BsxDeathEvent", "revive": "BsxReviveEvent",
    "zone_changed": "BsxZoneChangedEvent", "weather_changed": "BsxWeatherChangedEvent",
    "character_changed": "BsxCharacterChangedEvent",
    "fishing_result": "BsxFishingResultEvent", "loot_pickup": "BsxLootPickupEvent",
    "skill_learned": "BsxSkillLearnedEvent", "skill_reset": "BsxSkillResetEvent",
    "pet_summoned": "BsxPetSummonedEvent", "quest_dialogue": "BsxQuestDialogueEvent",
    "journal_unlocked": "BsxJournalUnlockedEvent", "minigame_record": "BsxMiniGameRecordEvent",
    "boss_rush_event": "BsxBossRushEvent", "combat_damage": "BsxCombatDamageEvent",
    "weapon_draw": "BsxWeaponDrawEvent",
    "attack_hit": "BsxAttackHitEvent", "kill": "BsxKillEvent",
    "just_action": "BsxJustActionEvent", "groggy_changed": "BsxGroggyChangedEvent",
    "buff_applied": "BsxBuffEvent", "buff_removed": "BsxBuffEvent",
    "interaction_request": "BsxInteractionRequestEvent",
    "interaction_received": "BsxInteractionReceivedEvent",
    "interaction_result": "BsxInteractionResultEvent",
    "language_changed": "BsxLanguageChangedEvent",
}


def event_payloads(sandbox, host):
    body = sandbox.split("void push_event(", 1)[1]
    payloads = {"plugins_loaded": set(), "title_screen": set()}
    for block in body.split("break;"):
        cases = re.findall(r'case\s+BSX_EVENT_([A-Z_]+)\s*:', block)
        if not cases:
            continue
        fields = literal_fields(block)
        if "HIT" in cases:
            # These names are selected conditionally, rather than literal
            # helper arguments. Check the selection before classifying them.
            assert re.search(r'e\.type\s*==\s*BSX_EVENT_HIT\s*\?\s*"target_key"\s*:\s*"actor_key"', block)
            assert re.search(r'e\.type\s*==\s*BSX_EVENT_HIT\s*\?\s*"attacker_key"\s*:\s*"source_key"', block)
            common = fields - {"skill_key"}
            payloads["hit"] = common | {"target_key", "attacker_key", "skill_key"}
            payloads["death"] = common | {"actor_key", "source_key"}
            # copy_event leaves other_key zero for revive, so no source_key is emitted.
            revive = section(host, "case BSX_EVENT_REVIVE:", "break;")
            assert "e.other_key" not in revive
            payloads["revive"] = common | {"actor_key"}
        else:
            for case in cases:
                payloads[case.lower()] = fields - ({"result"} if case == "QUICK_SLOT_USE" else set())
    return payloads


def assert_event_coverage(sandbox, host, meta):
    names = section(sandbox, "constexpr const char* events[] = {", "};")
    registered = {name for name in re.findall(r'"([^"]*)"', names) if name}
    assert registered == set(EVENT_CLASSES), {
        "unclassified events": sorted(registered - set(EVENT_CLASSES)),
        "stale events": sorted(set(EVENT_CLASSES) - registered),
    }
    payloads = event_payloads(sandbox, host)
    assert set(payloads) == registered
    for event, cls in EVENT_CLASSES.items():
        assert f"fun(event: '{event}', callback: fun(e: {cls}))" in meta
        assert class_fields(meta, cls) == payloads[event], (event, payloads[event], class_fields(meta, cls))


def test_event_names_and_payload_classes_match_source():
    assert_event_coverage(source("sandbox.cpp"), source("host.cpp"), META.read_text(encoding="utf-8"))


def test_snapshot_fields_match_source():
    meta = META.read_text(encoding="utf-8")
    reads = source("read_helpers.inc")
    # Every literal output registration in these helper files must belong to
    # one of the reviewed result builders, including repeated field names.
    def payload_counts(text):
        from collections import Counter
        names = re.findall(r'\b(?:number_field|decimal_field)\(\s*L\s*,\s*"([A-Za-z_][\w]*)"', text)
        names += re.findall(r'lua_setfield\(\s*L\s*,\s*[^,]+,\s*"([A-Za-z_][\w]*)"\s*\)', text)
        return Counter(names)

    read_sections = [
        section(reads, "int definition_name(", "\nint item_name("),
        section(reads, "int definition_page(", "\nint items_find("),
        section(reads, "int game_time(", "\nint game_weather("),
        section(reads, "int game_weather(", "\n// The unclamped sum"),
        section(reads, "int game_actors(", "\nint actors_screen_bounds("),
        section(reads, "int actors_screen_bounds(", "\nint game_position("),
        section(reads, "int game_position(", "\nint stats_read("),
        section(reads, "int stats_read(", "\nint game_in_cutscene("),
        section(reads, "int game_player_state(", "\n    return 1;\n}"),
        section(reads, "int game_focused_player(", "\n    return 1;\n}"),
    ]
    assert payload_counts(reads) == sum((payload_counts(part) for part in read_sections), start=payload_counts(""))
    for cls, start, end in [
        ("BsxItemInfo", "int definition_name(", "\nint item_name("),
        ("BsxDefinitionEntry", "int definition_page(", "\nint items_find("),
        ("BsxTime", "int game_time(", "\nint game_weather("),
        ("BsxWeatherSnapshot", "int game_weather(", "\n// The unclamped sum"),
        ("BsxActorScreenBounds", "int actors_screen_bounds(", "\nint game_position("),
        ("BsxPosition", "int game_position(", "\nint stats_read("),
        ("BsxStatSnapshot", "int stats_read(", "\nint game_in_cutscene("),
        ("BsxPlayerState", "int game_player_state(", "\n    return 1;\n}"),
    ]:
        assert class_fields(meta, cls) == literal_fields(section(reads, start, end))
    actors_fields = class_fields(meta, "BsxActorSnapshot") | (class_fields(meta, "BsxActorList") - {"[integer]"})
    assert actors_fields == literal_fields(section(reads, "int game_actors(", "\nint actors_screen_bounds("))
    focused = section(reads, "int game_focused_player(", "\n    return 1;\n}")
    outer, position_builder = focused.split("lua_createtable(L, 0, (fp.has_yaw")
    nested, position_key = position_builder.split('lua_setfield(L, -2, "position");')
    assert class_fields(meta, "BsxPosition") == literal_fields(nested)
    assert class_fields(meta, "BsxFocusedPlayer") == literal_fields(outer + position_key) | {"position"}
    position = section(source("position_helpers.inc"), "int position_result(", "\nint game_player_position(")
    assert class_fields(meta, "BsxPosition") == literal_fields(position)
    assert payload_counts(source("position_helpers.inc")) == payload_counts(position)

    snapshot = section(source("inventory_snapshots.inc"), "int item_snapshot(", "\nint inventory_list(")
    assert payload_counts(source("inventory_snapshots.inc")) == payload_counts(snapshot)
    assert re.search(r'equipment\s*\?\s*"slot_tag"\s*:\s*"bucket"', snapshot)
    source_fields = literal_fields(snapshot) | {"slot_tag", "bucket"}
    for cls in ("BsxInventorySnapshot", "BsxEquipmentSnapshot"):
        declaration = section(meta, "---@class " + cls + "\n", "\n\n")
        assert declaration.rstrip().splitlines()[-1].startswith("---@field [integer] ")
    wrapper = class_fields(meta, "BsxInventorySnapshot") - {"[integer]"}
    assert wrapper == class_fields(meta, "BsxEquipmentSnapshot") - {"[integer]"}
    inv = class_fields(meta, "BsxInventoryItem")
    equip = class_fields(meta, "BsxEquipmentItem")
    assert inv - {"bucket"} == equip - {"slot_tag"}
    assert source_fields == wrapper | inv | equip


def test_rule_and_id_name_annotations_are_present():
    meta = META.read_text(encoding="utf-8")
    assert class_fields(meta, "CdalRuleSpec") == {"expect", "enabled", "after", "context", "buffer", "unwind", "before", "when", "each", "set", "ret", "jump", "stop_on_failure"}
    for method in ("set", "when", "enable", "hits", "active", "remove"):
        assert f"function rule:{method}(" in meta
    for method in (
        "id", "alive", "info", "set_pos", "set_transform",
        "set_speed", "pause", "resume", "restart", "set_looping", "stop",
    ):
        assert f"function vfx_handle:{method}(" in meta
    assert "function vfx_handle:set_target(" not in meta
    assert len(class_fields(meta, "BsxVfxAvailability")) == 16
    assert {"can_playback", "can_restart", "can_looping", "can_tether", "can_set_target", "can_gpu_sync", "can_params", "last_error", "failed_spawns"} <= class_fields(meta, "BsxVfxAvailability")
    assert len(class_fields(meta, "BsxVfxActiveInfo")) == 42
    assert {"age", "duration", "rate", "looping", "paused", "emitter_count", "gpu_emitter_count", "target_actor", "target_bone", "world_valid", "parent_valid"} <= class_fields(meta, "BsxVfxActiveInfo")
    assert len(class_fields(meta, "BsxVfxSocketTransform")) == 12
    assert len(class_fields(meta, "BsxRaycastSegmentResult")) == 10
    assert {"hit", "x", "y", "z", "nx", "ny", "nz", "distance", "fraction", "actor_key"} == class_fields(meta, "BsxRaycastSegmentResult")
    assert {"pos", "offset", "rot", "quat", "scale", "socket", "target_actor", "target_bone", "speed", "looping", "paused"} <= class_fields(meta, "BsxVfxSpawnOpts")
    assert "auto_follow" not in class_fields(meta, "BsxCameraRig")
    assert "auto_follow" not in class_fields(meta, "BsxCameraRigOpts")
    assert "on_minimap_icon_scale" not in meta
    assert len(class_fields(meta, "BsxBloodStatus")) == 13
    assert {"hooks_ready", "active_decals_observed", "body_decals_created", "blood_effects_matched", "ground_decals_matched", "decal_emitters_extended", "body_blood_instances_tuned", "spawned_blood_active", "spawned_blood_total", "player_spatters_applied", "pool_evictions_blocked", "popin_refreshes", "footprints_spawned"} == class_fields(meta, "BsxBloodStatus")
    assert len(class_fields(meta, "BsxBloodSettings")) == 51
    assert {"pool_lifetime_scale", "max_body_decals", "body_decals_created", "blood_effects_matched", "ground_decals_matched", "decal_emitters_extended", "body_blood_instances_tuned", "droplet_count_scale", "spray_velocity_scale", "gravity_scale", "sim_speed_scale", "opacity_scale", "decal_all_surfaces", "wetness_duration_scale", "crisp_blood_decals", "blood_tint_r", "blood_tint_g", "blood_tint_b", "body_wet_gloss", "body_stain_opacity", "body_slope_sharpness", "body_blood_scale", "unlimited_blood_pools", "multi_hit_blood_count", "weapon_blood_lifetime_scale", "weapon_blood_opacity_scale", "player_attacker_spatter", "player_spatter_intensity", "player_blood_duration_sec", "spawn_hit_blood_pools", "corpse_bleed_pools", "arterial_spray_bursts", "bloody_footprints", "max_spawned_blood_pools", "spawned_blood_scale", "spawned_blood_active", "spawned_blood_total", "player_spatters_applied", "pool_evictions_blocked", "popin_refreshes", "footprints_spawned"} <= class_fields(meta, "BsxBloodSettings")
    assert {"pool_lifetime_scale", "pool_lifetime", "max_body_decals", "droplet_count_scale", "decal_all_surfaces", "wetness_duration_scale", "crisp_blood_decals", "body_blood_scale", "unlimited_blood_pools", "multi_hit_blood_count", "weapon_blood_lifetime_scale", "weapon_blood_opacity_scale", "player_attacker_spatter", "player_spatter_intensity", "player_blood_duration_sec", "spawn_hit_blood_pools", "corpse_bleed_pools", "arterial_spray_bursts", "bloody_footprints", "max_spawned_blood_pools", "spawned_blood_scale"} <= class_fields(meta, "BsxBloodSettingsOpts")
    assert len(class_fields(meta, "BsxDestructionSettings")) == 33
    assert {"fragility", "easy_shatter", "contact_break_scale", "debris_scatter_scale", "debris_gravity_factor", "debris_linear_damping", "debris_angular_damping", "debris_mass", "debris_bodies_tuned", "world_gravity_scale", "breakable_checks_boosted", "breaks_triggered", "contact_breaks_triggered", "destruction_damage_scale", "one_hit_destroy", "chain_reaction_scale", "debris_no_cull", "debris_restitution", "debris_friction", "debris_max_linear_speed", "debris_max_angular_speed", "debris_density", "air_density", "attack_impulses_boosted", "radial_breaks_triggered", "unlock_disabled_destructibles", "disabled_destructibles_unlocked"} <= class_fields(meta, "BsxDestructionSettings")
    assert len(class_fields(meta, "BsxDestructionOpts")) == 26
    assert {"fragility", "easy_shatter", "contact_break_scale", "debris_scatter_scale", "debris_gravity_factor", "debris_linear_damping", "debris_angular_damping", "debris_mass", "world_gravity_scale", "destruction_damage_scale", "one_hit_destroy", "chain_reaction_scale", "debris_no_cull", "debris_restitution", "debris_friction", "debris_max_linear_speed", "debris_max_angular_speed", "debris_density", "air_density"} <= class_fields(meta, "BsxDestructionOpts")
    assert len(class_fields(meta, "BsxRagdollTuning")) == 84
    assert {"instant_free_fall", "motor_stiffness", "never_freeze", "unclamp_speed", "death_launch_scale", "gravity_factor", "linear_damping", "angular_damping", "physics_world_ready", "impulses_applied", "frame0_death_ragdoll", "no_kill_animations", "reduce_hit_reactions", "bypass_fatal_bleedout", "suppress_kill_slowmo", "suppress_finisher_camera", "hit_flinch_enabled", "hit_flinch_preset", "hit_flinch_duration", "hit_flinch_stiffness", "hit_flinch_impulse", "hit_flinch_cooldown", "heavy_hit_trips", "heavy_hit_min_damage", "heavy_hit_chance", "heavy_hit_cooldown", "heavy_hit_impulse", "sprint_bump_trips", "sprint_bump_target", "sprint_bump_min_speed", "sprint_bump_cooldown", "sprint_bump_impulse", "frame0_deaths_triggered", "fatal_bypasses", "slowmo_suppressed", "camera_cuts_suppressed", "hit_flinches_triggered", "living_falls_triggered", "corpses_protected", "kill_anims_blocked", "hit_reactions_reduced", "hit_reaction_duration_scale", "hit_pushback_scale", "disable_finisher_grabs", "finisher_hp_threshold", "player_hitstop_scale", "npc_hitstop_scale", "player_attack_anim_speed", "player_recovery_speed", "npc_hit_reaction_speed", "attack_cancel_window_scale", "suppress_combat_camera_lock", "suppress_forced_attack_rotation", "motor_tau_scale", "motor_damping_scale", "motor_max_force_scale", "hierarchy_gain_scale", "impulse_mode", "directional_falloff", "point_falloff", "corpse_piling", "debris_hits_ragdolls", "debris_hits_npcs", "corpses_hit_npcs", "bowling_trip_threshold", "bodies_blasted", "bowling_trips_triggered", "bone_impulses_applied", "server_reactions_stripped", "reaction_anims_blocked", "finisher_grabs_blocked", "hitstops_scaled", "camera_locks_suppressed", "forced_rotations_suppressed"} <= class_fields(meta, "BsxRagdollTuning")
    assert len(class_fields(meta, "BsxRagdollTuningOpts")) == 61
    assert {"instant_free_fall", "motor_stiffness", "never_freeze", "unclamp_speed", "death_launch_scale", "gravity_factor", "linear_damping", "angular_damping", "frame0_death_ragdoll", "no_kill_animations", "reduce_hit_reactions", "bypass_fatal_bleedout", "suppress_kill_slowmo", "suppress_finisher_camera", "hit_flinch_enabled", "hit_flinch_preset", "hit_flinch_duration", "hit_flinch_stiffness", "hit_flinch_impulse", "hit_flinch_cooldown", "heavy_hit_trips", "heavy_hit_min_damage", "heavy_hit_chance", "heavy_hit_cooldown", "heavy_hit_impulse", "sprint_bump_trips", "sprint_bump_target", "sprint_bump_min_speed", "sprint_bump_cooldown", "sprint_bump_impulse", "hit_reaction_duration_scale", "hit_pushback_scale", "disable_finisher_grabs", "finisher_hp_threshold", "player_hitstop_scale", "npc_hitstop_scale", "player_attack_anim_speed", "player_recovery_speed", "npc_hit_reaction_speed", "attack_cancel_window_scale", "suppress_combat_camera_lock", "suppress_forced_attack_rotation", "motor_tau_scale", "motor_damping_scale", "motor_max_force_scale", "hierarchy_gain_scale", "impulse_mode", "directional_falloff", "point_falloff", "corpse_piling", "debris_hits_ragdolls", "debris_hits_npcs", "corpses_hit_npcs", "bowling_trip_threshold"} <= class_fields(meta, "BsxRagdollTuningOpts")
    assert {"upward", "max_vel", "affect_debris", "affect_ragdolls"} == class_fields(meta, "BsxBlastBodiesOpts")
    assert {"max_vel"} == class_fields(meta, "BsxVortexStepOpts")
    assert {"spinless"} == class_fields(meta, "BsxBoneImpulseOpts")
    assert {"ix", "iy", "iz", "impulse", "cliff_fall"} == class_fields(meta, "BsxLivingFallOpts")
    assert "function game.physics.trigger_ragdoll(preset, actor_key, duration_sec)" in meta
    assert "function game.physics.trigger_fall(actor_key, options)" in meta
    assert "function game.physics.break_radius(x, y, z, radius, attack_level)" in meta
    assert "function game.physics.blast_bodies(x, y, z, radius, strength, opts)" in meta
    assert "function game.physics.vortex_step(x, y, z, radius, pull, swirl, lift, opts)" in meta
    assert "function game.physics.antigrav_pulse(x, y, z, radius, lift_vel, duration_sec, spin_vel)" in meta
    assert "function game.physics.apply_bone_impulse(actor_key, bone_or_point, dx, dy, dz, mag, opts)" in meta
    assert "function pack:rule(" not in meta and "function cdal.rule(" in meta
    assert "---@overload fun(actor: integer): integer?, string?" in meta
    assert "---@overload fun(): BsxWeatherSnapshot?, string?" in meta
    assert "---@alias BsxRuleCondition [string, BsxRuleCompare, BsxRuleValue]|[string, 'absent'|'present']" in meta
    assert "---@alias BsxRuleSet [string, BsxRuleOperation, BsxRuleValue]|[string, 'cas', BsxRuleValue, BsxRuleValue]|[string, 'absent'|'present'|'remove']" in meta
    assert "---@module 'ffi'\nffi = nil" in meta
    assert "---@alias BsxAddress integer|lightuserdata" in meta
    for method in ("address", "status", "value", "patch", "rule"):
        pattern = r'---@param name CdalIdName\n(?:---@[^\n]*\n)*function cdal\.' + method + r'\('
        # Other params and return annotations may appear between name and function.
        assert re.search(pattern, meta), method
    assert "---@alias CdalIdName" in source("ids.lua")


def test_coverage_checks_detect_missing_and_new_names():
    meta = META.read_text(encoding="utf-8")
    sandbox = source("sandbox.cpp")
    with pytest.raises(AssertionError, match="missing function cdal.value"):
        assert_registration_coverage(set(MODULE_FIELDS), MODULE_FIELDS,
                                     meta.replace("function cdal.value(", "function removed.value("))
    with pytest.raises(AssertionError, match="unclassified"):
        assert_registration_coverage(set(MODULE_FIELDS) | {"new_helper"}, MODULE_FIELDS, meta)
    repeated = registration_counts('lua_setfield(L, -2, "read"); lua_setfield(L, -2, "read");')
    assert repeated["read"] == 2
    with pytest.raises(AssertionError):
        assert_event_coverage(sandbox, source("host.cpp"),
                              meta.replace("---@field replayed boolean", "---@field removed boolean"))


def test_embedded_ability_signatures_and_tiers():
    from cdal_tools.bsx_api_export import parse_bsx_lua

    embedded = set(re.findall(r"^function (game\.\w+\.\w+)\(", source("abilities.lua"), re.MULTILINE))
    embedded.update(re.findall(r"^    function ((?:cast|shot):\w+)\(", source("abilities.lua"), re.MULTILINE))
    assert embedded == {"game.combat.watch_actions", "game.targeting.acquire", "game.abilities.new",
                        "game.projectiles.launch_vfx", "cast:begin", "cast:release", "cast:tick",
                        "cast:cancel", "shot:step", "shot:cancel"}
    functions = {f["name"]: f for f in parse_bsx_lua(META)["functions"]}
    requirements = {name: fn["requires"] for name, fn in functions.items()}
    for name in embedded | {"game.combat.action", "game.equipment.has_item"}:
        entry = requirements[name]
        assert functions[name]["status"] == "preview"
        assert entry["minApi"] == 10 and not entry["native"]
        assert entry["changes"] == name.startswith(("game.projectiles.", "shot:"))
        assert "server_commands" not in entry["uses"]
        if name.startswith(("game.combat.", "game.targeting.", "game.projectiles.")):
            assert entry["uses"] == ["snapshots"] and entry["ini"] == ["[Lua] SnapshotProvider=1"]
    assert requirements["game.equipment.has_item"]["uses"] == ["inventory", "definitions"]


def test_bsx_api_export_matches_studio_catalog():
    from cdal_tools.bsx_api_export import DEFAULT_TS, parse_bsx_lua, render_ts

    catalog = parse_bsx_lua(META)
    assert catalog["counts"]["functions"] >= 180
    assert catalog["counts"]["events"] >= 28
    assert "bsx.ui.panel" in catalog["categories"]
    assert "game.gameplay" in catalog["categories"]
    expected_ts = render_ts(catalog)
    actual_ts = DEFAULT_TS.read_text(encoding="utf-8")
    assert actual_ts == expected_ts, "Run: python -m cdal_tools.bsx_api_export"


