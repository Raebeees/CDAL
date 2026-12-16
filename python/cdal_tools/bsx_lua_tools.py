# SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
"""Create and statically check BSX Lua scripts without running them.

Requirements are taken from bsx/lua/README.md and the host's helper code.  This
is deliberately a static check: computed names, aliases and runtime approval
cannot be established without running the host.
"""
from __future__ import annotations

import difflib
import json
import re
import shutil
import subprocess
from dataclasses import dataclass
from pathlib import Path

from . import bsx_doctor, sourcedb
from .bsx_events import (CUTSCENE_HANDLE, CUTSCENE_OWNER_PATH, DEFINITION_NAME, DEFINITION_NAME_206,
                         DEFINITION_ROWS, DEFINITION_ROWS_205)


def _ids(text: str) -> tuple[str, ...]:
    return tuple(text.split())


PLAYER = _ids("WorldSystem::sInstance WorldSystem::ActorManager ClientActorManager::ControlledActor")
EQUIPMENT = _ids("Actor::Components ActorComponents::Equipment pa::ClientEquipSlotActorComponent::vftable")
STATS = _ids("Actor::Components ActorComponents::Status CommonStatusActorComponent::StatContainer")
INVENTORY = PLAYER + _ids("""Actor::Components ActorComponents::Inventory
    pa::ClientInventoryActorComponent::vftable InventoryHolder::Buckets InventoryHolder::BucketCount
    InventoryBucket::SlotCount InventoryItem::Stride InventoryItem::Row InventoryItem::Amount""")
CHECKED_PLAYER = PLAYER + _ids("""pa::ClientActorManager::vftable pa::ClientNormalInGameActor::vftable
    pa::ClientChildOnlyInGameActor::vftable""") + EQUIPMENT
ITEM_LAYOUT = _ids("InventoryItem::Row InventoryItem::Amount")
INVENTORY_LAYOUT = _ids("""ActorComponents::Inventory pa::ClientInventoryActorComponent::vftable
    InventoryHolder::Buckets InventoryHolder::BucketCount InventoryBucket::SlotCount InventoryItem::Stride""") + ITEM_LAYOUT
SLOT_LAYOUT = _ids("CommonEquipSlotActorComponent::StorageOffset EquipmentSlotRecord::Stride EquipmentSlotRecord::SlotTag") + ITEM_LAYOUT
ITEM_DEFINITION = _ids("""ItemInfoManager::sInstance pa::ItemInfoManager::vftable ItemInfoManager::sEmptyRow
    DefinitionTable::Capacity DefinitionTable::CachedRows DefinitionRow::Key DefinitionRow::InternalName""")
SCOPES = _ids("ClientActorManager::FindActorScope ClientActorScope::Release ReadLockScope::Acquire")
POLICY = _ids("Weather::GetRainIntensity Weather::GetSnowIntensity WorldSystem::sInstance WorldSystem::RenderManager RenderManager::WeatherState")
LOOKUP = _ids("Inventory::GetHolder Inventory::GetItem Inventory::GetBucketForItemRow ClientRequest::SendPacket")

# Each entry is (minimum Lua API, extra approval, declared IDs).  A changes
# approval and a native approval are independent, including when both are set.
HELPERS = {
    "game.player": (2, None, PLAYER),
    "game.equipment": (2, None, EQUIPMENT),
    "game.stats": (2, None, STATS),
    "game.inventory.count": (3, None, INVENTORY),
    "game.inventory.list": (3, None, CHECKED_PLAYER + INVENTORY_LAYOUT + _ids("Actor::Key InventoryBucket::Tag InventoryItem::ItemNo")),
    "game.equipment_snapshot": (3, None, CHECKED_PLAYER + SLOT_LAYOUT + _ids("Actor::Key InventoryItem::ItemNo")),
    "game.item_name": (3, None, ITEM_DEFINITION),
    "game.item_display_name": (3, None, ITEM_DEFINITION + _ids("ItemInfo::DisplayName Localization::sTextPoolManager")),
    "game.item_info": (3, None, ITEM_DEFINITION + _ids("ItemInfo::MaxStackCount ItemInfo::MaxDurability ItemInfo::CategoryRow ItemInfo::ItemType")),
    "game.stat_name": (3, None, _ids("StatusInfo::sTable DefinitionTable::Capacity DefinitionTable::CachedRows DefinitionRow::Key DefinitionRow::InternalName")),
    "game.character_name": (3, None, _ids("CharacterInfoManager::sInstance pa::CharacterInfoManager::vftable CharacterInfoManager::sEmptyRow DefinitionTable::Capacity DefinitionTable::CachedRows DefinitionRow::Key DefinitionRow::InternalName")),
    "game.character_display_name": (3, None, _ids("CharacterInfoManager::sInstance pa::CharacterInfoManager::vftable CharacterInfoManager::sEmptyRow DefinitionTable::Capacity DefinitionTable::CachedRows DefinitionRow::Key DefinitionRow::InternalName Localization::sTextPoolManager")),
    "game.time": (3, None, _ids("FieldTime::sClientTime")),
    "game.weather": (3, None, _ids("WorldSystem::sInstance WorldSystem::RenderManager RenderManager::WeatherState WeatherState::Resource WeatherResource::Climate Climate::RainBase Climate::SnowBase")),
    "game.actors": (3, None, SCOPES),
    "game.focused_player": (3, None, ()),
    "game.position": (3, None, SCOPES),
    "game.stats.read": (3, None, SCOPES),
    "game.in_cutscene": (3, None, _ids("ClientActor::GetCutsceneHandle")),
    "game.player_position": (3, None, PLAYER + _ids("""pa::ClientActorManager::vftable
        pa::ClientChildOnlyInGameActor::vftable Actor::Components ActorComponents::TransformSync
        pa::ClientTransformSyncActorComponent::vftable CommonTransformSyncActorComponent::TransformSnapshot
        ClientTransformSyncActorComponent::Owner TransformSnapshot::RelativeFrame""")),
    "game.camera_position": (3, None, PLAYER + _ids("""pa::ClientActorManager::vftable
        pa::ClientChildOnlyInGameActor::vftable ViewRenderer::sInstance ViewRenderer::CameraPosition
        ViewRenderer::ActiveCameraReference""")),
    "game.request.equip": (3, "changes", CHECKED_PLAYER + INVENTORY_LAYOUT + LOOKUP + _ids("ActorEquipment::RequestEquipItem ClientRequest::EquipPacketKind UsableItem::Construct UsableItem::Copy UsableItem::Destroy")),
    "game.request.unequip": (3, "changes", CHECKED_PLAYER + SLOT_LAYOUT + _ids("ClientRequest::SendPacket ActorEquipment::RequestUnequipItem ClientRequest::UnequipPacketKind")),
    "game.request.use_item": (3, "changes", CHECKED_PLAYER + INVENTORY_LAYOUT + LOOKUP + _ids("UsableItem::Use ClientRequest::UseItemPacketKind")),
    "game.equipment.equip": (3, "changes", ()),
    "game.equipment.unequip": (3, "changes", ()),
    "game.stats.add": (3, "changes", ()),
    "game.stats.add_actor": (3, "changes", ()),
    "game.inventory.add": (3, "changes", ()),
    "game.inventory.remove": (3, "changes", ()),
    "game.world.set_time": (3, "changes", ()),
    "game.world.set_weather": (3, "changes", ()),
    "game.world.reset_weather": (3, "changes", ()),
    "game.world.teleport": (3, "changes", ()),
    "game.world.map_marker": (3, None, ()),
    "game.world.target": (3, None, ()),
    "game.world.time_scale": (3, None, ()),
    "game.world.set_time_scale": (3, "changes", ()),
    "game.world.game_speed": (4, None, ()),
    "game.world.set_game_speed": (4, "changes", ()),
    "game.world.ground_height": (4, None, ()),
    "game.world.raycast": (4, None, ()),
    "game.world.map_zoom": (4, None, ()),
    "game.world.map_zoom_scale": (4, None, ()),
    "game.world.set_map_zoom_scale": (4, "changes", ()),
    "game.gameplay.craft_cost_scale": (4, None, ()),
    "game.gameplay.set_craft_cost_scale": (4, "changes", ()),
    "game.gameplay.interact_hold": (4, None, ()),
    "game.gameplay.set_interact_hold": (4, "changes", ()),
    "game.gameplay.durability_wear": (4, None, ()),
    "game.gameplay.set_durability_wear": (4, "changes", ()),
    "game.gameplay.gather_multiplier": (4, None, ()),
    "game.gameplay.set_gather_multiplier": (4, "changes", ()),
    "game.gameplay.damage_dealt": (4, None, ()),
    "game.gameplay.set_damage_dealt": (4, "changes", ()),
    "game.gameplay.damage_taken": (4, None, ()),
    "game.gameplay.set_damage_taken": (4, "changes", ()),
    "game.gameplay.skill_xp_multiplier": (4, None, ()),
    "game.gameplay.set_skill_xp_multiplier": (4, "changes", ()),
    "game.gameplay.ammo_saving": (4, None, ()),
    "game.gameplay.set_ammo_saving": (4, "changes", ()),
    "game.gameplay.infinite_items": (4, None, ()),
    "game.gameplay.set_infinite_items": (4, "changes", ()),
    "game.gameplay.stamina_cost_scale": (4, None, ()),
    "game.gameplay.set_stamina_cost_scale": (4, "changes", ()),
    "game.gameplay.mp_cost_scale": (4, None, ()),
    "game.gameplay.set_mp_cost_scale": (4, "changes", ()),
    "game.gameplay.flight_freedom": (4, None, ()),
    "game.gameplay.set_flight_freedom": (4, "changes", ()),
    "game.gameplay.no_timewrap_cooldown": (4, None, ()),
    "game.gameplay.set_no_timewrap_cooldown": (4, "changes", ()),
    "game.gameplay.parry_window_scale": (4, None, ()),
    "game.gameplay.set_parry_window_scale": (4, "changes", ()),
    "game.gameplay.menu_time_scale": (4, None, ()),
    "game.gameplay.set_menu_time_scale": (4, "changes", ()),
    "game.gameplay.stealth": (4, None, ()),
    "game.gameplay.set_stealth": (4, "changes", ()),
    "game.gameplay.no_wanted": (4, None, ()),
    "game.gameplay.set_no_wanted": (4, "changes", ()),
    "game.gameplay.shop_price_scale": (4, None, ()),
    "game.gameplay.set_shop_price_scale": (4, "changes", ()),
    "game.movement.free_fly": (4, None, ()),
    "game.movement.set_free_fly": (4, "changes", ()),
    "game.movement.fly_speed": (4, None, ()),
    "game.movement.set_fly_speed": (4, "changes", ()),
    "game.movement.speed": (4, None, ()),
    "game.movement.set_speed": (4, "changes", ()),
    "game.movement.jump_scale": (4, None, ()),
    "game.movement.set_jump_scale": (4, "changes", ()),
    "game.camera.fov": (4, None, ()),
    "game.camera.set_fov": (4, "changes", ()),
    "game.camera.pose": (4, None, ()),
    "game.camera.roll": (4, None, ()),
    "game.camera.set_roll": (4, "changes", ()),
    "game.camera.free_cam": (4, None, ()),
    "game.camera.set_free_cam": (4, "changes", ()),
    "game.camera.free_cam_speed": (4, None, ()),
    "game.camera.set_free_cam_speed": (4, "changes", ()),
    "game.camera.set_free_cam_pos": (4, "changes", ()),
    "game.camera.dof": (4, None, ()),
    "game.camera.set_dof": (4, "changes", ()),
    "game.appearance.parts": (4, None, ()),
    "game.appearance.set_part_visibility": (4, "changes", ()),
    "game.appearance.clear_part_overrides": (4, "changes", ()),
    "game.appearance.customization": (4, None, ()),
    "game.appearance.equipped_dyes": (6, None, ()),
    "game.appearance.visual_items": (6, None, ()),
    "game.ui.observed_panels": (4, None, ()),
    "game.ui.state": (8, None, ()),
    "game.gameplay.item_cooldown_scale": (6, None, ()),
    "game.gameplay.set_item_cooldown_scale": (6, "changes", ()),
    "game.gameplay.loot_drop_scale": (6, None, ()),
    "game.gameplay.set_loot_drop_scale": (6, "changes", ()),
    "game.buffs.active": (6, None, ()),
    "game.quests.status": (6, None, ()),
    "game.quests.active": (6, None, ()),
    "game.factions.agreement": (6, None, ()),
    "game.skills.sublevel": (6, None, ()),
    "game.skills.sublevels": (6, None, ()),
    "game.ui.open_panel": (4, "changes", ()),
    "game.weather.scale_precipitation": (3, "changes", POLICY),
    "game.weather.reset_precipitation": (3, "changes", POLICY),
    "cdal.value": (2, None, ()),
    "cdal.patch": (3, "native", ()),
    "cdal.rule": (3, "native", ()),
    "cdal.cell": (3, "native", ()),
    "cdal.set_cell": (3, "native", ()),
    "cdal.clock_rate": (3, "native", ()),
    "cdal.tick": (3, "native", ()),
    "bsx.save.get": (3, None, ()),
    "bsx.save.set": (3, None, ()),
    "bsx.off": (4, None, ()),
    "bsx.i18n.language": (4, None, ()),
    "bsx.i18n.is_rtl": (4, None, ()),
    "bsx.i18n.languages": (4, None, ()),
    "bsx.i18n.load": (4, None, ()),
    "bsx.i18n.t": (4, None, ()),
    "bsx.i18n.on_change": (4, None, ()),
    "bsx.bus.on": (4, None, ()),
    "bsx.bus.emit": (4, None, ()),
    "bsx.bus.provide": (4, None, ()),
    "bsx.bus.call": (4, None, ()),
    "config.set": (4, None, ()),
    "config.save": (4, None, ()),
    "bsx.config.set": (4, None, ()),
    "bsx.config.save": (4, None, ()),
    "bsx.ui.panel": (4, None, ()),
    "bsx.ui.hud": (4, None, ()),
    "bsx.ui.toast": (4, None, ()),
    "bsx.draw.clear": (4, None, ()),
    "bsx.draw.line": (4, None, ()),
    "bsx.draw.rect": (4, None, ()),
    "bsx.draw.circle": (4, None, ()),
    "bsx.draw.text": (4, None, ()),
    "bsx.draw.world_label": (4, None, ()),
    "bsx.draw.triangle": (4, None, ()),
    "bsx.draw.image": (4, None, ()),
    "bsx.audio.play": (4, None, ()),
    "bsx.audio.stop_all": (4, None, ()),
    "bsx.audio.master_volume": (4, None, ()),
    "bsx.audio.set_master_volume": (4, None, ()),
    "bsx.tween.to": (4, None, ()),
    "bsx.tween.cancel_all": (4, None, ()),
    "game.recipes.find": (7, None, ()),
    "game.recipes.info": (7, None, ()),
    "game.tweaks.set_recipe": (7, "changes", ()),
    "game.tweaks.revert_recipe": (7, "changes", ()),
    "game.tweaks.recipe_list": (7, None, ()),
    "game.actors.has_aggro": (7, None, ()),
    "game.skills.max_level": (7, None, ()),
    "game.skills.set_max_level": (7, "changes", ()),
    "game.skills.learn": (7, "changes", ()),
    "game.skills.reset": (7, "changes", ()),
    "game.world.wind_scale": (7, None, ()),
    "game.world.set_wind_scale": (7, "changes", ()),
    "game.world.trails_enabled": (7, None, ()),
    "game.world.set_trails_enabled": (7, "changes", ()),
    "game.gameplay.parry_range_scale": (7, None, ()),
    "game.gameplay.set_parry_range_scale": (7, "changes", ()),
    "game.gameplay.conquest_gauge_scale": (7, None, ()),
    "game.gameplay.set_conquest_gauge_scale": (7, "changes", ()),
    "game.gameplay.ignore_wanted_surcharge": (7, None, ()),
    "game.gameplay.set_ignore_wanted_surcharge": (7, "changes", ()),
    "game.appearance.character_scale": (7, None, ()),
    "game.appearance.set_character_scale": (7, "changes", ()),
    "game.appearance.dye_palettes": (7, None, ()),
    "game.appearance.set_decoration": (7, "changes", ()),
    "game.appearance.rebuild": (7, "changes", ()),
    "game.ui.close_panel": (7, "changes", ()),
    "game.fishing.catch_multiplier": (7, None, ()),
    "game.fishing.set_catch_multiplier": (7, "changes", ()),
    "game.fishing.bug_catch_multiplier": (7, None, ()),
    "game.fishing.set_bug_catch_multiplier": (7, "changes", ()),
    "game.fishing.trap_chance_scale": (7, None, ()),
    "game.fishing.set_trap_chance_scale": (7, "changes", ()),
    "game.pets.observed": (7, None, ()),
    "game.pets.loose_loot_blocked": (7, None, ()),
    "game.pets.set_loose_loot_blocked": (7, "changes", ()),
    "game.pets.body_loot_blocked": (7, None, ()),
    "game.pets.set_body_loot_blocked": (7, "changes", ()),
    "game.pets.summon": (7, "changes", ()),
    "game.pets.dismiss": (7, "changes", ()),
    "game.mounts.dragon_anywhere": (7, None, ()),
    "game.mounts.set_dragon_anywhere": (7, "changes", ()),
    "game.mounts.display_stamina_lock": (7, None, ()),
    "game.mounts.set_display_stamina_lock": (7, "changes", ()),
    "game.minigames.ban_bypass": (7, None, ()),
    "game.minigames.set_ban_bypass": (7, "changes", ()),
    "game.minigames.ban_duration_days": (7, None, ()),
    "game.minigames.set_ban_duration_days": (7, "changes", ()),
    "game.minigames.boss_rush_limit_scale": (7, None, ()),
    "game.minigames.set_boss_rush_limit_scale": (7, "changes", ()),
    "game.interaction.auto_pickup": (7, "changes", ()),
    "game.world.raycast_segment": (7, None, ()),
    "game.world.raycast_dir": (7, None, ()),
    "game.vfx.available": (7, None, ()),
    "game.vfx.catalog": (7, None, ()),
    "game.vfx.sockets": (7, None, ()),
    "game.vfx.active": (7, None, ()),
    "game.vfx.spawn": (7, "changes", ()),
    "game.vfx.stop_all": (7, "changes", ()),
    "game.stats.find_by_name": (8, None, ()),
    "game.combat.action": (10, None, SCOPES),
    "game.combat.watch_actions": (10, None, SCOPES),
    "game.combat.damage_actor": (10, "changes", SCOPES),
    "game.combat.damage_result": (10, "changes", SCOPES),
    "game.targeting.acquire": (10, None, SCOPES),
    "game.equipment.has_item": (10, None, CHECKED_PLAYER + SLOT_LAYOUT + _ids("Actor::Key InventoryItem::ItemNo") + ITEM_DEFINITION),
    "game.abilities.new": (10, None, ()),
    "game.projectiles.launch_vfx": (10, "changes", SCOPES),
    "game.combat.damage_dealt_scale": (8, None, ()),
    "game.combat.set_damage_dealt_scale": (8, "changes", ()),
    "game.combat.damage_taken_scale": (8, None, ()),
    "game.combat.set_damage_taken_scale": (8, "changes", ()),
    "game.combat.attack_speed_scale": (8, None, ()),
    "game.combat.set_attack_speed_scale": (8, "changes", ()),
    "game.combat.move_speed_scale": (8, None, ()),
    "game.combat.set_move_speed_scale": (8, "changes", ()),
    "game.combat.action_speed_scale": (8, None, ()),
    "game.combat.set_action_speed_scale": (8, "changes", ()),
    "game.combat.hitstop": (8, "changes", ()),
    "game.combat.knockback_scale": (8, None, ()),
    "game.combat.set_knockback_scale": (8, "changes", ()),
    "game.combat.life_steal": (8, None, ()),
    "game.combat.set_life_steal": (8, "changes", ()),
    "game.combat.groggy_scale": (8, None, ()),
    "game.combat.set_groggy_scale": (8, "changes", ()),
    "game.combat.set_stat_bonus": (8, "changes", ()),
    "game.combat.clear_stat_bonuses": (8, "changes", ()),
    "game.combat.stat_bonuses": (8, None, ()),
    "game.buffs.has": (8, None, ()),
    "game.buffs.apply": (8, "changes", ()),
    "game.buffs.remove": (8, "changes", ()),
    "game.buffs.clear": (8, "changes", ()),
    "game.actors.is_groggy": (8, None, ()),
    "game.actors.add_groggy": (8, "changes", ()),
    "game.actors.apply_impulse": (8, "changes", ()),
    "game.actors.stat": (8, None, ()),
    "game.gameplay.hp_regen_scale": (8, None, ()),
    "game.gameplay.set_hp_regen_scale": (8, "changes", ()),
    "game.gameplay.stamina_regen_scale": (8, None, ()),
    "game.gameplay.set_stamina_regen_scale": (8, "changes", ()),
    "game.gameplay.mp_regen_scale": (8, None, ()),
    "game.gameplay.set_mp_regen_scale": (8, "changes", ()),
    "game.gameplay.no_fall_damage": (8, None, ()),
    "game.gameplay.set_no_fall_damage": (8, "changes", ()),
    "game.audio.available": (8, None, ()),
    "game.audio.event_id": (8, None, ()),
    "game.audio.observed_objects": (8, None, ()),
    "game.audio.catalog": (8, None, ()),
    "game.audio.observed_events": (8, None, ()),
    "game.audio.post": (8, "changes", ()),
    "game.audio.post_banked": (10, "changes", ()),
    "game.audio.stop": (8, "changes", ()),
    "game.audio.set_rtpc": (8, "changes", ()),
    "game.audio.set_state": (8, "changes", ()),
    "game.audio.set_switch": (8, "changes", ()),
    "game.world.day_speed": (8, None, ()),
    "game.world.set_day_speed": (8, "changes", ()),
    "game.world.fast_travel_anywhere": (8, None, ()),
    "game.world.set_fast_travel_anywhere": (8, "changes", ()),
    "game.render.resolution_scale": (8, None, ()),
    "game.render.set_resolution_scale": (8, "changes", ()),
    "game.camera.distance_scale": (9, None, ()),
    "game.camera.set_distance_scale": (9, "changes", ()),
    "game.camera.offset": (9, None, ()),
    "game.camera.set_offset": (9, "changes", ()),
    "game.camera.turn_speed": (9, None, ()),
    "game.camera.set_turn_speed": (9, "changes", ()),
    "game.camera.rig": (9, None, ()),
    "game.camera.set_rig": (9, "changes", ()),
    "game.camera.reset_rig": (9, "changes", ()),
    "game.input.gamepad_camera": (9, None, ()),
    "game.input.set_gamepad_camera": (9, "changes", ()),
    "game.input.reset_gamepad_camera": (9, "changes", ()),
    "game.ui.letterbox": (9, None, ()),
    "game.ui.set_letterbox": (9, "changes", ()),
    "game.ui.hud_elements": (9, None, ()),
    "game.ui.hud_element": (9, None, ()),
    "game.ui.set_hud_element": (9, "changes", ()),
    "game.ui.add_class": (9, "changes", ()),
    "game.ui.remove_class": (9, "changes", ()),
    "game.ui.set_float_property": (9, "changes", ()),
    "game.ui.clear_hud_overrides": (9, "changes", ()),
    "game.blood.settings": (9, None, ()),
    "game.blood.status": (9, None, ()),
    "game.blood.decal_lifetime_scale": (9, None, ()),
    "game.blood.splatter_scale": (9, None, ()),
    "game.blood.get_droplet_count_scale": (9, None, ()),
    "game.blood.get_spray_velocity_scale": (9, None, ()),
    "game.blood.get_gravity_scale": (9, None, ()),
    "game.blood.get_sim_speed_scale": (9, None, ()),
    "game.blood.get_opacity_scale": (9, None, ()),
    "game.blood.get_decal_all_surfaces": (9, None, ()),
    "game.blood.get_wetness_duration_scale": (9, None, ()),
    "game.blood.get_crisp_blood_decals": (9, None, ()),
    "game.blood.get_blood_tint_r": (9, None, ()),
    "game.blood.get_blood_tint_g": (9, None, ()),
    "game.blood.get_blood_tint_b": (9, None, ()),
    "game.blood.get_body_wet_gloss": (9, None, ()),
    "game.blood.get_body_stain_opacity": (9, None, ()),
    "game.blood.get_body_slope_sharpness": (9, None, ()),
    "game.blood.get_body_blood_scale": (9, None, ()),
    "game.blood.get_unlimited_blood_pools": (9, None, ()),
    "game.blood.get_multi_hit_blood_count": (9, None, ()),
    "game.blood.get_weapon_blood_lifetime_scale": (9, None, ()),
    "game.blood.get_weapon_blood_opacity_scale": (9, None, ()),
    "game.blood.get_player_attacker_spatter": (9, None, ()),
    "game.blood.get_player_spatter_intensity": (9, None, ()),
    "game.blood.get_player_blood_duration_sec": (9, None, ()),
    "game.blood.get_spawn_hit_blood_pools": (9, None, ()),
    "game.blood.get_corpse_bleed_pools": (9, None, ()),
    "game.blood.get_arterial_spray_bursts": (9, None, ()),
    "game.blood.get_bloody_footprints": (9, None, ()),
    "game.blood.get_max_spawned_blood_pools": (9, None, ()),
    "game.blood.get_spawned_blood_scale": (9, None, ()),
    "game.blood.set_decal_lifetime_scale": (9, "changes", ()),
    "game.blood.set_decal_fade_scale": (9, "changes", ()),
    "game.blood.set_splatter_scale": (9, "changes", ()),
    "game.blood.set_splatter_lifetime_scale": (9, "changes", ()),
    "game.blood.set_pool_scale": (9, "changes", ()),
    "game.blood.set_pool_lifetime_scale": (9, "changes", ()),
    "game.blood.set_max_body_decals": (9, "changes", ()),
    "game.blood.set_droplet_count_scale": (9, "changes", ()),
    "game.blood.set_spray_velocity_scale": (9, "changes", ()),
    "game.blood.set_gravity_scale": (9, "changes", ()),
    "game.blood.set_sim_speed_scale": (9, "changes", ()),
    "game.blood.set_opacity_scale": (9, "changes", ()),
    "game.blood.set_decal_all_surfaces": (9, "changes", ()),
    "game.blood.set_wetness_duration_scale": (9, "changes", ()),
    "game.blood.set_crisp_blood_decals": (9, "changes", ()),
    "game.blood.set_blood_tint_r": (9, "changes", ()),
    "game.blood.set_blood_tint_g": (9, "changes", ()),
    "game.blood.set_blood_tint_b": (9, "changes", ()),
    "game.blood.set_body_wet_gloss": (9, "changes", ()),
    "game.blood.set_body_stain_opacity": (9, "changes", ()),
    "game.blood.set_body_slope_sharpness": (9, "changes", ()),
    "game.blood.set_body_blood_scale": (9, "changes", ()),
    "game.blood.set_unlimited_blood_pools": (9, "changes", ()),
    "game.blood.set_multi_hit_blood_count": (9, "changes", ()),
    "game.blood.set_weapon_blood_lifetime_scale": (9, "changes", ()),
    "game.blood.set_weapon_blood_opacity_scale": (9, "changes", ()),
    "game.blood.set_player_attacker_spatter": (9, "changes", ()),
    "game.blood.set_player_spatter_intensity": (9, "changes", ()),
    "game.blood.set_player_blood_duration_sec": (9, "changes", ()),
    "game.blood.set_spawn_hit_blood_pools": (9, "changes", ()),
    "game.blood.set_corpse_bleed_pools": (9, "changes", ()),
    "game.blood.set_arterial_spray_bursts": (9, "changes", ()),
    "game.blood.set_bloody_footprints": (9, "changes", ()),
    "game.blood.set_max_spawned_blood_pools": (9, "changes", ()),
    "game.blood.set_spawned_blood_scale": (9, "changes", ()),
    "game.blood.clear_spawned_blood": (9, "changes", ()),
    "game.blood.clean_player_blood": (9, "changes", ()),
    "game.blood.set_settings": (9, "changes", ()),
    "game.blood.configure": (9, "changes", ()),
    "game.blood.reset": (9, "changes", ()),
    "game.physics.destruction": (9, None, ()),
    "game.physics.npc_collision": (9, None, ()),
    "game.physics.ragdoll_state": (9, None, ()),
    "game.physics.ragdoll_tuning": (9, None, ()),
    "game.physics.get_ragdoll_never_freeze": (9, None, ()),
    "game.physics.get_ragdoll_unclamp_speed": (9, None, ()),
    "game.physics.get_ragdoll_death_launch_scale": (9, None, ()),
    "game.physics.get_ragdoll_gravity_factor": (9, None, ()),
    "game.physics.get_ragdoll_linear_damping": (9, None, ()),
    "game.physics.get_ragdoll_angular_damping": (9, None, ()),
    "game.physics.get_destruction_fragility": (9, None, ()),
    "game.physics.get_destruction_easy_shatter": (9, None, ()),
    "game.physics.get_destruction_contact_break_scale": (9, None, ()),
    "game.physics.get_destruction_debris_scatter_scale": (9, None, ()),
    "game.physics.get_destruction_debris_gravity_factor": (9, None, ()),
    "game.physics.get_destruction_debris_linear_damping": (9, None, ()),
    "game.physics.get_destruction_debris_angular_damping": (9, None, ()),
    "game.physics.get_destruction_debris_mass": (9, None, ()),
    "game.physics.get_world_gravity_scale": (9, None, ()),
    "game.physics.get_destruction_damage_scale": (9, None, ()),
    "game.physics.get_destruction_one_hit_destroy": (9, None, ()),
    "game.physics.get_destruction_chain_reaction_scale": (9, None, ()),
    "game.physics.get_destruction_debris_no_cull": (9, None, ()),
    "game.physics.get_destruction_debris_restitution": (9, None, ()),
    "game.physics.get_destruction_debris_friction": (9, None, ()),
    "game.physics.get_destruction_debris_max_linear_speed": (9, None, ()),
    "game.physics.get_destruction_debris_max_angular_speed": (9, None, ()),
    "game.physics.get_destruction_debris_density": (9, None, ()),
    "game.physics.get_destruction_unlock_disabled": (9, None, ()),
    "game.physics.get_air_density": (9, None, ()),
    "game.physics.set_destruction": (9, "changes", ()),
    "game.physics.reset_destruction": (9, "changes", ()),
    "game.physics.set_npc_collision": (9, "changes", ()),
    "game.physics.trigger_ragdoll": (9, "changes", ()),
    "game.physics.trigger_fall": (9, "changes", ()),
    "game.physics.set_ragdoll_tuning": (9, "changes", ()),
    "game.physics.reset_ragdoll_tuning": (9, "changes", ()),
    "game.physics.set_ragdoll_never_freeze": (9, "changes", ()),
    "game.physics.set_ragdoll_unclamp_speed": (9, "changes", ()),
    "game.physics.set_ragdoll_death_launch_scale": (9, "changes", ()),
    "game.physics.set_ragdoll_gravity_factor": (9, "changes", ()),
    "game.physics.set_ragdoll_linear_damping": (9, "changes", ()),
    "game.physics.set_ragdoll_angular_damping": (9, "changes", ()),
    "game.physics.apply_ragdoll_impulse": (9, "changes", ()),
    "game.physics.blast_ragdolls": (9, "changes", ()),
    "game.physics.set_destruction_fragility": (9, "changes", ()),
    "game.physics.set_destruction_easy_shatter": (9, "changes", ()),
    "game.physics.set_destruction_contact_break_scale": (9, "changes", ()),
    "game.physics.set_destruction_debris_scatter_scale": (9, "changes", ()),
    "game.physics.set_destruction_debris_gravity_factor": (9, "changes", ()),
    "game.physics.set_destruction_debris_linear_damping": (9, "changes", ()),
    "game.physics.set_destruction_debris_angular_damping": (9, "changes", ()),
    "game.physics.set_destruction_debris_mass": (9, "changes", ()),
    "game.physics.wake_area": (9, "changes", ()),
    "game.physics.set_world_gravity_scale": (9, "changes", ()),
    "game.physics.set_destruction_damage_scale": (9, "changes", ()),
    "game.physics.set_destruction_one_hit_destroy": (9, "changes", ()),
    "game.physics.set_destruction_chain_reaction_scale": (9, "changes", ()),
    "game.physics.set_destruction_debris_no_cull": (9, "changes", ()),
    "game.physics.set_destruction_debris_restitution": (9, "changes", ()),
    "game.physics.set_destruction_debris_friction": (9, "changes", ()),
    "game.physics.set_destruction_debris_max_linear_speed": (9, "changes", ()),
    "game.physics.set_destruction_debris_max_angular_speed": (9, "changes", ()),
    "game.physics.set_destruction_debris_density": (9, "changes", ()),
    "game.physics.set_destruction_unlock_disabled": (9, "changes", ()),
    "game.physics.set_air_density": (9, "changes", ()),
    "game.physics.break_radius": (9, "changes", ()),
    "game.physics.blast_bodies": (9, "changes", ()),
    "game.physics.vortex_step": (9, "changes", ()),
    "game.physics.antigrav_pulse": (9, "changes", ()),
    "game.physics.apply_bone_impulse": (9, "changes", ()),
    "game.physics.reset": (9, "changes", ()),
    "game.photo.availability": (9, None, ()),
    "game.photo.status": (9, None, ()),
    "game.photo.bones": (9, None, ()),
    "game.photo.play_pose": (9, "changes", ()),
    "game.photo.stop_pose": (9, "changes", ()),
    "game.photo.set_pose_control": (9, "changes", ()),
    "game.photo.set_expression": (9, "changes", ()),
    "game.photo.set_look_at": (9, "changes", ()),
    "game.photo.set_character_transform": (9, "changes", ()),
    "game.photo.set_idle_props": (9, "changes", ()),
    "game.photo.set_bone_gizmo": (9, "changes", ()),
    "game.photo.clear_bones": (9, "changes", ()),
    "game.photo.set_ik_target": (9, "changes", ()),
    "game.photo.clear_ik": (9, "changes", ()),
    "game.photo.set_cloth": (9, "changes", ()),
    "game.photo.reset_cloth": (9, "changes", ()),
    "game.photo.set_world_speed": (9, "changes", ()),
    "game.photo.set_light": (9, "changes", ()),
    "game.photo.set_lantern_suppressed": (9, "changes", ()),
    "game.photo.reset": (9, "changes", ()),
}

# Fallback when the guide is not next to this tool; the guide's table wins.
RESERVED_FALLBACK = {
    "ctrl+shift+f1": "gear_report", "ctrl+shift+f2": "travel_journal",
    "ctrl+f6": "first_mod", "ctrl+f7": "clock_log", "ctrl+shift+f6": "quick_potion",
    "ctrl+f8": "heal_hotkey", "ctrl+f9": "where_am_i", "ctrl+shift+f7": "outfits",
    "ctrl+shift+f8": "outfits", "ctrl+shift+f9": "inventory_dump", "ctrl+f11": "waypoints",
    "ctrl+shift+f11": "waypoints", "ctrl+shift+f5": "weather_dial",
    "o": "arc_beacon", "f10": "BSX Overlay", "f12": "Steam screenshot",
}


GUIDE = Path(__file__).resolve().parents[2] / "bsx" / "lua" / "EXAMPLES.md"


def reserved_hotkeys(guide: Path = GUIDE) -> dict[str, str]:
    """Example chords from the guide's "Example hotkeys" table, so new examples count at once."""
    try:
        text = guide.read_text(encoding="utf-8")
    except OSError:
        return dict(RESERVED_FALLBACK)
    section = re.search(r"^### Example hotkeys\n(.*?)(?=^#)", text, re.MULTILINE | re.DOTALL)
    if not section:
        return dict(RESERVED_FALLBACK)
    found: dict[str, str] = {}
    for row in re.findall(r"^\|([^|\n]+)\|([^|\n]+)\|", section.group(1), re.MULTILINE):
        example, chords = row[0].strip(), row[1]
        letter = re.fullmatch(r"([A-Z])(?: \(configurable\))?", chords.strip())
        if letter:
            found.setdefault(_chord(letter[1]), example)
        for chord in re.findall(r"(?:(?:Ctrl|Shift|Alt|Win)\+)+F\d{1,2}\b|\bF\d{1,2}\b", chords):
            found.setdefault(_chord(chord), example)
    if not found:
        return dict(RESERVED_FALLBACK)
    for chord in ("f10", "f12"):
        found.setdefault(chord, RESERVED_FALLBACK[chord])
    return found


def _manifest_fix(message: str) -> str:
    if "duplicate manifest key" in message:
        return "Remove the repeated field; each field can appear only once."
    if "unknown manifest key" in message:
        return "Rename or remove that field; use the suggested spelling if intended."
    if "uses requires" in message:
        return 'Set "lua_api" to 4, or remove "uses".'
    if "server_stats" in message or "server_commands" in message:
        return 'Set "changes": true in script.json when using server_stats or server_commands.'
    if "changes/native requires" in message:
        return 'Set "lua_api" to 3 or higher, or turn off the approval you do not need.'
    if "name and version" in message:
        return 'Add nonempty "name" and "version" strings.'
    if "packs:" in message:
        return "Use unique safe relative pack paths inside the script folder."
    if "lua_api:" in message:
        return 'Set "lua_api" to an integer 1..10.'
    if "boolean" in message:
        return "Use the JSON boolean true or false, without quotes."
    if "unique nonempty strings" in message:
        return "Use an array of at most 128 different nonempty strings, each at most 256 UTF-8 bytes."
    if "nonempty UTF-8 string" in message:
        return "Use a nonempty string of at most 256 UTF-8 bytes, without control characters."
    if "65536" in message:
        return "Make script.json no larger than 65,536 bytes."
    return "Correct script.json as a single JSON object using the fields shown in FIRST_MOD.md."


def _load_manifest(data: bytes) -> dict:
    # The doctor already mirrors the host's schema and safe pack paths.  It
    # checks decoded strings, which also rejects the host's forbidden escapes.
    return bsx_doctor.manifest(data)


@dataclass(frozen=True)
class Token:
    kind: str
    value: str
    line: int


class LuaSyntaxError(ValueError):
    pass


def tokenize(source: str) -> list[Token]:
    """Tokenize enough Lua for static calls and a bounded fallback check."""
    out: list[Token] = []
    i = 0
    line = 1
    n = len(source)
    while i < n:
        c = source[i]
        if c.isspace():
            line += c == "\n"
            i += 1
            continue
        start, start_line = i, line
        comment = source.startswith("--", i)
        if comment:
            i += 2
        match = re.match(r"\[(=*)\[", source[i:]) if i < n and source[i] == "[" else None
        if match:
            i += len(match.group())
            end = source.find("]" + match.group(1) + "]", i)
            if end < 0:
                raise LuaSyntaxError(f"line {start_line}: unfinished long {'comment' if comment else 'string'}")
            value = source[i:end]
            if value.startswith("\n"):
                value = value[1:]
            i = end + len(match.group(1)) + 2
            line += source[start:i].count("\n")
            if not comment:
                out.append(Token("string", value, start_line))
            continue
        if comment:
            end = source.find("\n", i)
            i = n if end < 0 else end
            continue
        if c in "\"'":
            quote = c
            i += 1
            value = []
            while i < n and source[i] != quote:
                if source[i] in "\r\n":
                    raise LuaSyntaxError(f"line {start_line}: unfinished quoted string")
                if source[i] == "\\":
                    i += 1
                    if i == n:
                        break
                    if source[i] in "\r\n":
                        if source[i:i + 2] == "\r\n":
                            i += 1
                        line += 1
                        value.append("\n")
                    elif source[i].isdigit():
                        m = re.match(r"\d{1,3}", source[i:])
                        number = int(m.group())
                        if number > 255:
                            raise LuaSyntaxError(f"line {start_line}: string escape exceeds 255")
                        value.append(chr(number))
                        i += len(m.group()) - 1
                    else:
                        value.append({"a": "\a", "b": "\b", "f": "\f", "n": "\n", "r": "\r", "t": "\t", "v": "\v"}.get(source[i], source[i]))
                else:
                    value.append(source[i])
                i += 1
            if i == n:
                raise LuaSyntaxError(f"line {start_line}: unfinished quoted string")
            i += 1
            out.append(Token("string", "".join(value), start_line))
            continue
        match = re.match(r"[A-Za-z_][A-Za-z_0-9]*", source[i:])
        if match:
            i += len(match.group())
            out.append(Token("word", match.group(), start_line))
        else:
            i += 1
            out.append(Token("symbol", c, start_line))
    return out


def fallback_syntax(tokens: list[Token]) -> None:
    """Catch unfinished strings, delimiters and Lua blocks, not all grammar."""
    delimiters: list[Token] = []
    blocks: list[Token] = []
    pairs = {")": "(", "]": "[", "}": "{"}
    for t in tokens:
        if t.kind == "string":
            continue
        if t.value in "([{":
            delimiters.append(t)
        elif t.value in pairs:
            if not delimiters or delimiters[-1].value != pairs[t.value]:
                raise LuaSyntaxError(f"line {t.line}: unexpected {t.value}")
            delimiters.pop()
        elif t.kind == "word":
            if t.value in ("function", "if", "for", "while", "repeat"):
                blocks.append(t)
            elif t.value == "do":
                if blocks and blocks[-1].value in ("for", "while"):
                    blocks[-1] = Token("word", "loop", blocks[-1].line)
                else:
                    blocks.append(t)
            elif t.value == "end":
                if not blocks or blocks[-1].value == "repeat":
                    raise LuaSyntaxError(f"line {t.line}: unexpected end")
                blocks.pop()
            elif t.value == "until":
                if not blocks or blocks[-1].value != "repeat":
                    raise LuaSyntaxError(f"line {t.line}: unexpected until")
                blocks.pop()
            elif t.value in ("else", "elseif") and (not blocks or blocks[-1].value != "if"):
                raise LuaSyntaxError(f"line {t.line}: unexpected {t.value}")
    if delimiters:
        raise LuaSyntaxError(f"line {delimiters[-1].line}: unclosed {delimiters[-1].value}")
    if blocks:
        expected = "until" if blocks[-1].value == "repeat" else "end"
        raise LuaSyntaxError(f"line {blocks[-1].line}: {blocks[-1].value} needs {expected}")
    if tokens and tokens[-1].value in ("=", ".", ","):
        raise LuaSyntaxError(f"line {tokens[-1].line}: unfinished expression")


def _chain(tokens: list[Token], start: int) -> tuple[str, int]:
    """Return a dotted name, also recognizing constant bracket keys."""
    parts = [tokens[start].value]
    i = start + 1
    while i < len(tokens):
        if i + 1 < len(tokens) and tokens[i].value in (".", ":") and tokens[i + 1].kind == "word":
            parts.append(tokens[i + 1].value)
            i += 2
        elif i + 2 < len(tokens) and tokens[i].value == "[" and tokens[i + 1].kind == "string" and tokens[i + 2].value == "]":
            parts.append(tokens[i + 1].value)
            i += 3
        else:
            break
    return ".".join(parts), i


def _argument(tokens: list[Token], end: int, from_pcall: bool) -> Token | None:
    if end < len(tokens) and tokens[end].value == "(":
        end += 1
    elif from_pcall and end < len(tokens) and tokens[end].value == ",":
        end += 1
    return tokens[end] if end < len(tokens) else None


def _chord(value: str) -> str:
    parts = [x.strip().lower() for x in value.split("+")]
    if not parts or any(not p for p in parts):
        return ""
    modifiers = {"control": "ctrl", "ctrl": "ctrl", "shift": "shift", "alt": "alt", "win": "win"}
    mods = [modifiers.get(p, p) for p in parts[:-1]]
    if any(p not in ("ctrl", "shift", "alt", "win") for p in mods) or len(set(mods)) != len(mods):
        return ""
    return "+".join([p for p in ("ctrl", "shift", "alt", "win") if p in mods] + [parts[-1]])


def _settings(path: Path) -> dict[tuple[str, str], str]:
    result: dict[tuple[str, str], str] = {}
    section = ""
    if not path.is_file():
        return result
    for line in path.read_text(encoding="utf-8-sig").splitlines():
        line = line.strip()
        if not line or line[0] in ";#":
            continue
        if line.startswith("[") and line.endswith("]"):
            section = line[1:-1].strip()
        elif "=" in line:
            key, value = line.split("=", 1)
            result[section, key.strip()] = value.strip()
    return result


def _simple_strings(tokens: list[Token], settings: dict[tuple[str, str], str]) -> dict[str, str]:
    """Resolve simple local literals and config.string defaults for hotkeys."""
    result: dict[str, str] = {}
    for i, t in enumerate(tokens):
        if t.kind != "word" or i + 2 >= len(tokens) or tokens[i + 1].value != "=":
            continue
        result.pop(t.value, None)
        value = tokens[i + 2]
        if value.kind == "string" and not (i + 3 < len(tokens) and tokens[i + 3].value in (".", "+", "-", "*", "/")):
            result[t.value] = value.value
        elif value.value in ("config", "bsx"):
            chain, end = _chain(tokens, i + 2)
            if chain not in ("config.string", "bsx.config.string"):
                continue
            args = tokens[end:end + 7]
            if (len(args) == 7 and [x.value for x in args[::2]] == ["(", ",", ",", ")"]
                    and all(args[j].kind == "string" for j in (1, 3, 5))):
                result[t.value] = settings.get((args[1].value, args[3].value), args[5].value)
    return result


UNAVAILABLE_STRING = frozenset({"dump"})


_HEAVY_FRAME_CALLS = frozenset({
    "bsx.system.info", "bsx.memory.info", "bsx.fs.read", "bsx.fs.write", "bsx.fs.list", "config.save",
})
_I18N_CALLBACK_SCOPES = frozenset({"language_changed", "i18n.on_change", "frame", "every"})


def _balanced_block_end(tokens: list[Token], func_idx: int) -> int:
    """Return index of matching `end` for a Lua `function ... end` starting at func_idx."""
    blocks = ["function"]
    j = func_idx + 1
    while j < len(tokens):
        t = tokens[j]
        if t.kind == "word":
            if t.value in ("function", "if", "for", "while", "repeat"):
                blocks.append(t.value)
            elif t.value == "do":
                if blocks and blocks[-1] in ("for", "while"):
                    blocks[-1] = "loop"
                else:
                    blocks.append("do")
            elif t.value == "until":
                if blocks and blocks[-1] == "repeat":
                    blocks.pop()
            elif t.value == "end":
                if blocks:
                    blocks.pop()
                if not blocks:
                    return j
        j += 1
    return len(tokens) - 1


def _scan_callback_pitfalls(tokens: list[Token], location: str, issues: list[dict]) -> None:
    """Warn on common callback mistakes (bsx.i18n.load in callbacks, heavy OS/FS calls per frame)."""
    scopes: list[tuple[str, int, int]] = []
    n = len(tokens)
    for i, token in enumerate(tokens):
        if token.kind != "word" or (i and tokens[i - 1].value in (".", ":")):
            continue
        chain, end = _chain(tokens, i)
        from_pcall = i >= 2 and tokens[i - 2].value == "pcall" and tokens[i - 1].value == "("
        arg = _argument(tokens, end, from_pcall)
        scope_name: str | None = None
        func_search_start = -1
        if chain == "bsx.on" and arg and arg.kind == "string" and arg.value in ("frame", "language_changed"):
            scope_name = arg.value
            arg_idx = tokens.index(arg, end)
            if arg_idx + 2 < n and tokens[arg_idx + 1].value == ",":
                func_search_start = arg_idx + 2
        elif chain == "bsx.i18n.on_change" and arg and arg.kind == "word" and arg.value == "function":
            scope_name = "i18n.on_change"
            func_search_start = tokens.index(arg, end)
        elif chain == "bsx.every" and end < n:
            k = end + 1 if tokens[end].value == "(" else (end + 1 if from_pcall and tokens[end].value == "," else -1)
            depth = 0
            while k != -1 and k < n:
                v = tokens[k].value
                if v in ("(", "[", "{"):
                    depth += 1
                elif v in (")", "]", "}"):
                    if depth == 0:
                        break
                    depth -= 1
                elif v == "," and depth == 0:
                    scope_name = "every"
                    func_search_start = k + 1
                    break
                k += 1
        if scope_name and 0 <= func_search_start < n:
            if tokens[func_search_start].kind == "word" and tokens[func_search_start].value == "function":
                scopes.append((scope_name, func_search_start, _balanced_block_end(tokens, func_search_start)))

    for scope_name, start_idx, end_idx in scopes:
        for k in range(start_idx + 1, end_idx):
            tok = tokens[k]
            if tok.kind != "word" or (k and tokens[k - 1].value in (".", ":")):
                continue
            chain, c_end = _chain(tokens, k)
            from_pcall = k >= 2 and tokens[k - 2].value == "pcall" and tokens[k - 1].value == "("
            called = from_pcall or (c_end < len(tokens) and (tokens[c_end].value in ("(", "{") or tokens[c_end].kind == "string"))
            if not called:
                continue
            at = f"{location}:{tok.line}"
            if chain == "bsx.i18n.load" and scope_name in _I18N_CALLBACK_SCOPES:
                _add(
                    issues,
                    "warning",
                    "i18n_load_in_callback",
                    f"{chain} is called inside `{scope_name}` callback; repeated calls exhaust the 16-catalog limit.",
                    "Call bsx.i18n.load() once at top level; rebuild only UI widgets inside language_changed.",
                    at,
                )
            elif scope_name == "frame" and chain in _HEAVY_FRAME_CALLS:
                _add(
                    issues,
                    "warning",
                    "heavy_call_in_frame",
                    f"{chain} runs inside `bsx.on(\"frame\", ...)`, risking loading stalls or 50 ms watchdog timeouts.",
                    "Gate frame work on world_ready, throttle via bsx.every() or frame counters, or use os.clock() for timings.",
                    at,
                )


def _add(issues: list[dict], severity: str, code: str, message: str, fix: str, location: str = "") -> None:
    issues.append({"severity": severity, "code": code, "location": location, "message": message, "fix": fix})


# bsx.on events that need Lua API 3 and BSX API 3 (BSX events 16-24).
_API3_EVENTS = frozenset({"stat_change", "save_load_after", "equip_after", "unequip_after", "load_request_after",
                          "weapon_swap_after", "quick_slot_use_after", "movie_after", "battle_state_after"})
_API4_EVENTS = frozenset({"zone_changed", "weather_changed", "gamepad", "language_changed", "character_changed"})
_API7_EVENTS = frozenset({
    "fishing_result", "loot_pickup", "skill_learned", "skill_reset",
    "pet_summoned", "quest_dialogue", "journal_unlocked", "minigame_record", "boss_rush_event",
    "combat_damage", "weapon_draw",
})
_API8_EVENTS = frozenset({
    "attack_hit", "kill", "just_action", "groggy_changed", "buff_applied", "buff_removed",
    "interaction_request", "interaction_received", "interaction_result",
})


def require_path(name: str) -> str | None:
    """The file require(name) loads, as the host maps it (sandbox.cpp load_module), or None if it refuses the name."""
    parts = name.split(".")
    if not 0 < len(name) <= 64 or len(parts) > 3 or not all(re.fullmatch(r"[A-Za-z0-9_]+", p) for p in parts):
        return None
    path = "/".join(parts).lower()
    if path in ("main", "data") or path.startswith("data/"):
        return None
    return path + ".lua"


def check(folder: Path, db_path: Path, *, db: sourcedb.SourceDB | None = None) -> dict:
    issues: list[dict] = []
    reserved = reserved_hotkeys()
    syntax = "not checked"
    if not folder.is_dir():
        _add(issues, "error", "folder", f"Script folder not found: {folder}", "Give the path to a script folder.")
        return {"ok": False, "issues": issues, "syntax": syntax}
    if not bsx_doctor.safe_relative(folder.name):
        _add(issues, "error", "folder_name", "The script folder name is not accepted by the host.", "Use a short ASCII folder name containing letters, numbers, underscores or hyphens.")
    try:
        with (folder / "script.json").open("rb") as source_file:
            manifest = _load_manifest(source_file.read(65537))
    except (OSError, ValueError, UnicodeError, RecursionError) as e:
        _add(issues, "error", "manifest", f"script.json: {e}", _manifest_fix(str(e)))
        manifest = None
    try:
        loaded = db if db is not None else sourcedb.load(db_path)
        if not loaded.symbols:
            raise ValueError("no symbols found")
        catalog = loaded.by_name()
    except (OSError, ValueError, KeyError, TypeError) as e:
        _add(issues, "error", "database", f"Cannot read the ID catalog in {db_path}: {e}", "Give --db the CDAL source database folder containing symbols/.")
        catalog = {}
    if manifest is not None and catalog:
        for name in manifest.get("needs_ids", []):
            symbol = catalog.get(name)
            if symbol is None:
                matches = difflib.get_close_matches(name, [n for n, s in catalog.items() if not s.retired], n=3, cutoff=0.55)
                suggestion = (" Did you mean " + ", ".join(matches) + "?") if matches else ""
                _add(issues, "error", "unknown_id", f"ID {name!r} does not exist.{suggestion}", "Use an exact current CDAL ID name, or remove the entry.", "script.json")
            elif symbol.retired:
                _add(issues, "error", "retired_id", f"ID {name!r} is retired.", "Remove it or use the replacement described in docs/reference/ids.md.", "script.json")
    try:
        settings = _settings(folder / "settings.ini")
    except (OSError, UnicodeError) as e:
        _add(issues, "error", "settings", f"Cannot read settings.ini: {e}", "Save settings.ini as UTF-8 text.")
        settings = {}
    main = folder / "main.lua"
    if not main.is_file():
        if manifest is not None and manifest.get("data_only"):
            tweaks = folder / "tweaks.json"
            if not tweaks.is_file():
                _add(issues, "error", "source", "data_only script requires tweaks.json.", "Add tweaks.json to the data_only pack.", "tweaks.json")
                return {"ok": False, "issues": issues, "syntax": "data_only (tweaks.json missing)"}
            try:
                parsed_tweaks = json.loads(tweaks.read_text(encoding="utf-8"))
                if not isinstance(parsed_tweaks, dict):
                    _add(issues, "error", "source", "tweaks.json must be a JSON object.", "Wrap tweaks entries in a top-level JSON object.", "tweaks.json")
            except (OSError, UnicodeError, json.JSONDecodeError) as e:
                _add(issues, "error", "source", f"Cannot read tweaks.json: {e}", "Fix JSON syntax and UTF-8 encoding in tweaks.json.", "tweaks.json")
            return {"ok": not any(i["severity"] == "error" for i in issues), "issues": issues, "syntax": "data_only (tweaks.json)"}
        _add(issues, "error", "source", "main.lua is missing.", "Add main.lua to the script folder.")
        return {"ok": False, "issues": issues, "syntax": syntax}
    paths = [main] + sorted(p for p in folder.rglob("*.lua") if p != main and "data" not in (x.lower() for x in p.relative_to(folder).parts[:-1]))
    luac = shutil.which("luac")
    syntax = "luac -p" if luac else "built-in tokenizer (partial syntax check; install luac for a parser)"
    declared = set(bsx_doctor.expanded_needs_ids(manifest)) if manifest else set()
    api = manifest.get("lua_api", 1) if manifest else 1
    for path in paths:
        location = path.relative_to(folder).as_posix()
        try:
            raw = path.read_bytes()
            if path == main and len(raw) > 65536:
                _add(issues, "error", "source_size", "main.lua exceeds the host's 65,536-byte limit.", "Make main.lua smaller than 65,537 bytes.", location)
            source = raw.decode("utf-8")
            tokens = tokenize(source)
            if luac:
                result = subprocess.run([luac, "-p", str(path)], capture_output=True, text=True, errors="replace", timeout=30, check=False)
                if result.returncode:
                    _add(issues, "error", "syntax", (result.stderr or result.stdout or "luac could not parse the file").strip(), "Fix the Lua syntax at the reported location.", location)
            else:
                fallback_syntax(tokens)
        except (OSError, UnicodeError, LuaSyntaxError, subprocess.TimeoutExpired) as e:
            _add(issues, "error", "syntax", str(e), "Fix the reported Lua text or save it as UTF-8; install luac for a full parser check.", location)
            continue
        strings = _simple_strings(tokens, settings)
        pack_names = {"pack"}
        for index, item in enumerate(tokens[:-2]):
            if item.kind == "word" and tokens[index + 1].value == "=":
                assigned, _ = _chain(tokens, index + 2)
                if assigned == "cdal.pack":
                    pack_names.add(item.value)
        for i, token in enumerate(tokens):
            # The sandbox's string library has no dump, also through method syntax ("text:dump()").
            # Pattern functions are there, bounded by subject length (bsx/lua/README.md).
            if (token.kind == "word" and token.value in UNAVAILABLE_STRING and i
                    and i + 1 < len(tokens) and (tokens[i + 1].value == "(" or tokens[i + 1].kind == "string")):
                direct = tokens[i - 1].value == "." and i >= 2 and tokens[i - 2].value == "string"
                if direct or tokens[i - 1].value == ":":
                    # A method call may be the script's own object, so only warn.
                    _add(issues, "error" if direct else "warning", "string_function",
                         f"string.{token.value} is not available to scripts.",
                         "Scripts can't turn functions into bytecode; keep the source in the script folder.", f"{location}:{token.line}")
        for i, token in enumerate(tokens):
            if token.kind != "word" or (i and tokens[i - 1].value in (".", ":")):
                continue
            chain, end = _chain(tokens, i)
            at = f"{location}:{token.line}"
            if manifest is None:
                continue
            from_pcall = i >= 2 and tokens[i - 2].value == "pcall" and tokens[i - 1].value == "("
            called = from_pcall or (end < len(tokens) and (tokens[end].value in ("(", "{") or tokens[end].kind == "string"))
            requirement = HELPERS.get(chain)
            if requirement and chain.startswith("game.") and not called:
                # Reading a field to see whether it exists does not call the
                # helper, consume its IDs, or require its change approval.
                requirement = (requirement[0], None, ())
            if chain.startswith(("mem.write_", "bsx.mem.write_")) or chain == "ffi" or chain.startswith("ffi."):
                requirement = (3, "native", ())
            if (chain.endswith(".rule") and chain.split(".")[0] in pack_names
                    and i + 1 < len(tokens) and tokens[i + 1].value == ":"):
                # Pack rule sites have their own names, not catalog IDs.
                requirement = (3, "native", ())
            if requirement:
                minimum, tier, needed = requirement
                if api < minimum:
                    _add(issues, "error", "lua_api", f"{chain} needs Lua API {minimum}; this script selects {api}.", f'Set "lua_api" to {minimum} or higher in script.json.', at)
                if tier and not manifest.get(tier, False):
                    _add(issues, "error", "tier", f"{chain} needs {tier} approval.", f'Set "{tier}": true in script.json and follow the separate player approval steps in the BSX Lua guide.', at)
                for name in dict.fromkeys(needed):
                    if name not in declared:
                        _add(issues, "error", "undeclared_id", f"{chain} needs {name}, but it is not declared.", f'Add "{name}" to needs_ids in script.json.', at)
            arg = _argument(tokens, end, from_pcall)
            if chain in ("cdal.address", "cdal.status", "cdal.value", "cdal.patch", "cdal.rule") and arg:
                arg_index = tokens.index(arg, end)
                computed = arg_index + 1 < len(tokens) and tokens[arg_index + 1].value in (".", "+", "-", "*", "/")
                literal = arg.kind == "string" or (arg.kind == "word" and arg.value in strings)
                if literal and not computed:
                    # A local set once to a quoted name counts like the quoted name.
                    name = arg.value if arg.kind == "string" else strings[arg.value]
                    symbol = catalog.get(name)
                    if name not in declared and catalog and symbol is None:
                        matches = difflib.get_close_matches(name, [n for n, s in catalog.items() if not s.retired], n=3, cutoff=0.55)
                        suggestion = (" Did you mean " + ", ".join(matches) + "?") if matches else ""
                        _add(issues, "error", "unknown_id", f"{chain} uses unknown ID {name!r}.{suggestion}", "Use an exact current CDAL ID name before adding it to needs_ids.", at)
                    elif name not in declared and symbol is not None and symbol.retired:
                        _add(issues, "error", "retired_id", f"{chain} uses retired ID {name!r}.", "Use the replacement described in docs/reference/ids.md.", at)
                    elif name not in declared:
                        _add(issues, "error", "undeclared_id", f"{chain} uses {name}, but it is not declared.", f'Add "{name}" to needs_ids in script.json.', at)
                else:
                    _add(issues, "warning", "dynamic_id", f"Cannot determine the ID passed to {chain} from this expression.", "Check that every possible ID is listed in needs_ids.", at)
            if chain == "require":
                name = arg.value if arg and arg.kind == "string" else strings.get(arg.value, "") if arg and arg.kind == "word" else ""
                if name in ("ffi", "bit") or not name:
                    # require('ffi') and require('bit') are the native tier's; a computed name may be either.
                    if not manifest.get("native", False) and name:
                        _add(issues, "error", "tier", f"require('{name}') needs native approval.", 'Set "native": true in script.json and follow the separate player approval steps in the BSX Lua guide.', at)
                    elif not name:
                        _add(issues, "warning", "dynamic_require", "Cannot determine the module passed to require.", "Pass a quoted module name, such as require('util') for util.lua.", at)
                else:
                    module = require_path(name)
                    if module is None:
                        _add(issues, "error", "module_name", f"require('{name}') is not a module name the host accepts.", "Use 1 to 3 parts of letters, digits and _, separated by dots, such as 'util' or 'lib.util'; not main or data.", at)
                    elif not any(p.relative_to(folder).as_posix().lower() == module for p in paths):
                        _add(issues, "error", "module_missing", f"require('{name}') needs {module} in the script folder.", f"Add {module} next to main.lua, or fix the name.", at)
            if chain == "bsx.on" and arg and arg.kind == "string":
                if arg.value in _API8_EVENTS and api < 8:
                    _add(issues, "error", "lua_api", f"{arg.value} needs Lua API 8.", 'Set "lua_api" to 8 in script.json.', at)
                elif arg.value in _API7_EVENTS and api < 7:
                    _add(issues, "error", "lua_api", f"{arg.value} needs Lua API 7.", 'Set "lua_api" to 7 in script.json.', at)
                elif arg.value in _API4_EVENTS and api < 4:
                    _add(issues, "error", "lua_api", f"{arg.value} needs Lua API 4 and BSX API 3.", 'Set "lua_api" to 4 or higher and use a BSX API-3 loader.', at)
                elif arg.value in _API3_EVENTS and api < 3:
                    _add(issues, "error", "lua_api", f"{arg.value} needs Lua API 3 and BSX API 3.", 'Set "lua_api" to 3 and use a BSX API-3 loader.', at)
            if chain == "bsx.hotkey" and arg:
                chord = arg.value if arg.kind == "string" else strings.get(arg.value, "")
                canonical = _chord(chord)
                if canonical in reserved and reserved[canonical] != folder.name:
                    _add(issues, "warning", "hotkey_clash", f"{chord} is also used by {reserved[canonical]}.", "Choose another chord or expect both handlers to run.", at)
                elif not chord:
                    _add(issues, "warning", "dynamic_hotkey", "Cannot determine this hotkey from the source and settings.", "Compare the chosen chord with the example hotkey table in the BSX Lua guide.", at)
        _scan_callback_pitfalls(tokens, location, issues)
    return {"ok": not any(i["severity"] == "error" for i in issues), "issues": issues, "syntax": syntax}


HELLO = '''-- This script logs a message when BSX starts it.
-- The folder name appears in BSX/bsx.log before each message.
bsx.log("Hello from my Lua mod")

-- BSX calls this function after a save finishes loading.
-- Keep event callbacks short so the game can keep running.
bsx.on("save_loaded", function()
    bsx.log("A save finished loading")
end)
'''
HOTKEY = '''-- settings.ini lets the player change the key without editing Lua.
-- The last value is the default when the setting is absent.
local chord = config.string("Hotkey", "Chord", "ctrl+numpad9")

-- Hotkeys need BSX API 3 and [BSX] Keys=1. They observe keys; they
-- do not stop the game from receiving them. pcall handles unavailable keys.
local ok, why = pcall(bsx.hotkey, chord, function()
    bsx.log("The hotkey was pressed")
end)
if not ok then bsx.log("Hotkey unavailable: " .. tostring(why)) end
'''
STATUS = '''-- game.player reads the controlled actor after the world is available.
-- Its required CDAL names are listed in script.json.
local function show_status()
    local actor, why = game.player()
    if not actor then
        bsx.log("Player unavailable: " .. tostring(why))
        return
    end
    -- game.stats reads the actor's stat container; it does not change it.
    local stats, reason = game.stats(actor)
    bsx.log(stats and ("Stat container: " .. tostring(stats))
        or ("Stats unavailable: " .. tostring(reason)))
end

-- Before a world loads, the player may be unavailable. Try after a save.
bsx.on("save_loaded", show_status)
'''
NATIVE = '''-- Native scripts need separate player approval for this exact folder and files.
-- Follow the Native tier section of the BSX Lua guide before installing.
-- Native access is full process trust. This starter only reads a pointer.
local address, why = cdal.address("WorldSystem::sInstance")
if not address then
    bsx.log("World address unavailable: " .. tostring(why))
    return
end
-- The declared address is a pointer slot. A missing world is normal at startup.
local world, reason = mem.read_ptr(address)
if world == nil then bsx.log("World pointer unavailable: " .. tostring(reason))
else bsx.log("World pointer: " .. tostring(world)) end
'''


RULE = '''-- A hook rule changes registers when the game reaches one CDAL ID.
-- Native scripts need separate player approval for this exact folder and files.
-- Steps: bsx/lua/HOOK_RULES.md. This starter sets the
-- hold time of interaction buttons; replace the ID, expect and set lines with yours.
local SITE = "KeyGuideButton::InteractionHoldStore"  -- also list it in needs_ids
local seconds = config.float("Rule", "Seconds", 0.0)

local rule, why = cdal.rule(SITE, {
    -- The instruction you read in docs/reference/ids.md; ?? where builds differ.
    expect = "C5 FA 11 83 ?? 01 00 00",
    set = { {"xmm0.f32", "set", seconds} },
})
if not rule then
    bsx.log("off: " .. tostring(why))
    return
end
bsx.log("on: hold time " .. seconds .. " s; Ctrl+F4 toggles")

-- pcall: if hotkeys are unavailable the rule keeps working without a toggle.
pcall(bsx.hotkey, "ctrl+numpad9", function()
    rule:enable(not rule:active())
    bsx.log(rule:active() and "on" or "off")
end)

-- hits() counts how often the game ran the rule: 0 means it never got there.
bsx.after(10000, function() bsx.log("hits so far: " .. rule:hits()) end)
'''

PANEL = '''-- Lua API 4 starter with uses bundles, cancellable handles, bsx.bus, and bsx.ui.
local panel = bsx.ui.panel("My Script")
local status_id = panel:text("Waiting for world_ready...")
panel:separator()

local auto_log = config.bool("Panel", "AutoLog", false)
local scale = 1.0

panel:button("Snapshot", function()
    local actors, why = game.actors(32)
    local msg = actors and ("actors=" .. tostring(actors.total or #actors)) or ("unavailable: " .. tostring(why))
    panel:set_text(status_id, msg)
    bsx.bus.emit("my_script.snapshot", { scale = scale, ok = actors ~= nil })
    if auto_log then bsx.log("snapshot: " .. msg) end
end)

panel:checkbox("Auto log", auto_log, function(checked)
    auto_log = checked
end)

panel:slider("Scale", 0.5, 2.0, scale, function(value)
    scale = value
end)

local wr_handle
wr_handle = bsx.on("world_ready", function()
    panel:set_text(status_id, "World ready")
    if wr_handle then wr_handle:off() end
end)
'''


def create(folder: Path, template: str, name: str | None) -> None:
    if not bsx_doctor.safe_relative(folder.name) or any(c in folder.name for c in "/\\"):
        raise ValueError("Use a short ASCII script folder name with letters, numbers, underscores or hyphens.")
    manifest: dict = {"name": name if name is not None else folder.name.replace("_", " "), "version": "1.0.0",
                      "lua_api": 4 if template == "panel" else 3,
                      "needs_ids": [], "needs_plugins": [], "packs": []}
    if template == "panel":
        manifest["uses"] = ["snapshots", "bus", "ui"]
    if template == "status":
        manifest["needs_ids"] = list(PLAYER + STATS)
    if template == "native":
        manifest["native"] = True
        manifest["needs_ids"] = ["WorldSystem::sInstance"]
    if template == "rule":
        manifest["native"] = True
        manifest["needs_ids"] = ["KeyGuideButton::InteractionHoldStore"]
    data = (json.dumps(manifest, ensure_ascii=False, indent=2) + "\n").encode("utf-8")
    try:
        _load_manifest(data)
    except (ValueError, UnicodeError) as e:
        raise ValueError(f"Invalid script name: {e}") from e
    source = {"hello": HELLO, "hotkey": HOTKEY, "status": STATUS, "native": NATIVE, "rule": RULE, "panel": PANEL}[template]
    folder.mkdir(parents=True, exist_ok=False)
    (folder / "script.json").write_bytes(data)
    (folder / "main.lua").write_text(source, encoding="utf-8", newline="\n")
    settings = {"hotkey": "[Hotkey]\n; Change this chord to another available key.\nChord=ctrl+numpad9\n",
                "rule": "[Rule]\n; Hold time in seconds; 0 is instant.\nSeconds=0.0\n",
                "panel": "[Panel]\n; Log snapshot button clicks to bsx.log.\nAutoLog=0\n"}.get(template, "; Add player settings here.\n")
    (folder / "settings.ini").write_text(settings, encoding="utf-8", newline="\n")
    (folder / "data").mkdir()


def command_new(args) -> int:
    try:
        create(Path(args.folder), args.template, args.name)
    except (OSError, ValueError, UnicodeError) as e:
        print(f"Could not create script: {e}. Choose a new folder and a valid name.")
        return 1
    print(f"Created {args.folder}. Run python -m cdal_tools lua-check \"{args.folder}\" before installing it.")
    if args.template in ("native", "rule"):
        print("This native script needs the player's separate approval for its exact files.")
    return 0


_UNDECLARED = re.compile(r" (?:needs|uses) (\S+), but it is not declared\.$")


def undeclared_ids(report: dict) -> list[str]:
    """The ID names lua-check found the script uses but script.json doesn't list, in the order it found them."""
    names = [m[1] for i in report["issues"] if i["code"] == "undeclared_id" and (m := _UNDECLARED.search(i["message"]))]
    return list(dict.fromkeys(names))


def fix_ids(folder: Path, names: list[str]) -> bool:
    """Adds names to script.json's needs_ids, keeping its other keys and their order. False when nothing changed."""
    path = next((p for p in folder.iterdir() if p.name.lower() == "script.json"), folder / "script.json")
    manifest = json.loads(path.read_text(encoding="utf-8-sig"))
    have = manifest.setdefault("needs_ids", [])
    new = [n for n in names if n not in have]
    if not new:
        return False
    have.extend(new)
    tmp = path.with_name(path.name + ".tmp")
    tmp.write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    tmp.replace(path)
    return True


def command_check(args) -> int:
    report = check(Path(args.folder), Path(args.db))
    if getattr(args, "fix_ids", False):
        names = undeclared_ids(report)
        if names and fix_ids(Path(args.folder), names):
            print(f"Added {len(names)} ID(s) to needs_ids in script.json: " + ", ".join(names))
            report = check(Path(args.folder), Path(args.db))
    if args.json:
        print(json.dumps(report, ensure_ascii=False, indent=2))
    else:
        for issue in report["issues"]:
            location = f" {issue['location']}:" if issue["location"] else ":"
            print(f"{issue['severity'].upper()}{location} {issue['message']}\n  Fix: {issue['fix']}")
        print(f"{'OK' if report['ok'] else 'Check failed'}: {len(report['issues'])} issue(s). Syntax: {report['syntax']}.")
        print("Static check only: computed names, aliases, player approval and in-game behavior need separate checks.")
        if report["syntax"] == "luac -p":
            print("luac may use a different Lua version from the host's LuaJIT.")
    return 0 if report["ok"] else 1


# --- lua-bytes: compare the game bytes a script expects with a game image -------------------------------

_BYTES = re.compile(r'"((?:[0-9A-Fa-f?]{2} )+[0-9A-Fa-f?]{2})"')
_ID_NAME = re.compile(r'"([A-Za-z_][A-Za-z0-9_]*::[A-Za-z0-9_:]+)"')
EXAMPLES = Path(__file__).resolve().parents[2] / "bsx" / "lua" / "examples"


def _bytes_match(data: bytes, at: int, pattern: str) -> bool:
    tokens = pattern.split()
    if at < 0 or at + len(tokens) > len(data):
        return False
    return all(t == "??" or data[at + k] == int(t, 16) for k, t in enumerate(tokens))


def script_bytes(folder: Path, catalog: dict) -> tuple[list[str], list[str]]:
    """(ID names, byte patterns) a script names: script.json needs_ids, every string literal that is a
    catalog name, and every string literal of hex byte pairs (an `expect` value or an alternative)."""
    try:
        manifest = json.loads((folder / "script.json").read_text(encoding="utf-8"))
    except (OSError, ValueError):
        manifest = {}
    text = "".join(p.read_text(encoding="utf-8", errors="replace") for p in sorted(folder.glob("*.lua")))
    names = set(bsx_doctor.expanded_needs_ids(manifest)) | {m for m in _ID_NAME.findall(text) if m in catalog}
    return sorted(n for n in names if n in catalog), sorted(set(_BYTES.findall(text)))


def missing_ids(names: list[str], catalog: dict, values) -> list[str]:
    """The script's IDs without a value on a build, as the BSX Lua host checks them at start."""
    missing = [n for n in names if catalog[n].id not in values]
    if DEFINITION_ROWS in missing and all(n in catalog and catalog[n].id in values for n in DEFINITION_ROWS_205):
        missing.remove(DEFINITION_ROWS)
    if DEFINITION_NAME in missing and DEFINITION_NAME_206 in catalog and catalog[DEFINITION_NAME_206].id in values:
        missing.remove(DEFINITION_NAME)
    if CUTSCENE_HANDLE in missing and all(n in catalog and catalog[n].id in values for n in CUTSCENE_OWNER_PATH):
        missing.remove(CUTSCENE_HANDLE)
    return missing


def bytes_report(folders: list[Path], catalog: dict, data: bytes, values: dict[int, int],
                 previous: tuple[bytes, dict[int, int]] | None = None) -> list[dict]:
    """For each script folder: which of its byte patterns sit at the start of one of its IDs in this image.
    With `previous` (the previous build's image and values), a pattern that matched there and matches
    nowhere here is a regression; without it, a pattern that matches nowhere is listed for a look (it may
    be an older build's alternative)."""
    out = []
    for folder in folders:
        names, patterns = script_bytes(folder, catalog)
        missing = missing_ids(names, catalog, values)
        rows = []
        for p in patterns:
            here = [n for n in names if catalog[n].id in values and _bytes_match(data, values[catalog[n].id], p)]
            before = None
            if previous is not None:
                pdata, pvalues = previous
                before = [n for n in names if catalog[n].id in pvalues and _bytes_match(pdata, pvalues[catalog[n].id], p)]
            rows.append({"bytes": p, "matches": here, "previous_matches": before})
        # A pattern that matched the previous build and matches nothing here is broken, unless another of the
        # script's patterns (a newer build's alternative) now matches at the same ID.
        here_ids = {n for r in rows for n in r["matches"]}
        broken = [r["bytes"] for r in rows if not r["matches"] and
                  (not set(r["previous_matches"]) & here_ids if previous else True)
                  and (r["previous_matches"] if previous else True)]
        out.append({"script": folder.name, "ids": names, "missing_ids": missing, "patterns": rows,
                    "broken": broken if previous else [], "unmatched": [r["bytes"] for r in rows if not r["matches"]]})
    return out


def command_bytes(args) -> int:
    from . import pe

    db = sourcedb.load(Path(args.db))
    catalog = db.by_name()
    img = pe.load_image(args.image)
    builds = {b.build: b for b in db.builds}
    build = builds.get(args.build) if args.build else next(
        (b for b in db.builds if (b.pe_timestamp, b.size_of_image) == (img.timestamp, img.size_of_image)), None)
    if build is None:
        print("The database has no build for this image. Pass --build, or resolve the image first.")
        return 2
    previous = None
    if args.previous_image:
        pimg = pe.load_image(args.previous_image)
        pbuild = next((b for b in db.builds if (b.pe_timestamp, b.size_of_image) == (pimg.timestamp, pimg.size_of_image)), None)
        if pbuild is None:
            print("The database has no build for the previous image.")
            return 2
        previous = (pimg.data, {sid: v.value for sid, v in pbuild.values.items()})
    folders = [Path(f) for f in args.folders] or sorted(p for p in EXAMPLES.iterdir() if (p / "script.json").is_file())
    report = bytes_report(folders, catalog, img.data, {sid: v.value for sid, v in build.values.items()}, previous)
    failed = 0
    for r in report:
        if not r["patterns"] and not r["missing_ids"]:
            continue
        failed += bool(r["broken"])
        state = "FAIL" if r["broken"] else ("look" if (previous is None and r["unmatched"]) or r["missing_ids"] else "ok")
        print(f"{state:4} {r['script']}: {len(r['patterns']) - len(r['unmatched'])}/{len(r['patterns'])} byte patterns match")
        for p in r["unmatched"]:
            note = (" (it matched the previous build)" if p in r["broken"] else
                    " (it didn't match the previous build either: an older build's alternative)" if previous else "")
            print(f"       no ID here starts with {p}{note}")
        if r["missing_ids"]:
            print(f"       no value on {build.build}: {', '.join(r['missing_ids'])}")
    print(f"{build.build}: {len(report)} script(s), {failed} with a byte pattern that matched the previous build and no longer does."
          if previous else f"{build.build}: {len(report)} script(s) checked. Pass --previous-image to tell old alternatives from breaks.")
    return 1 if failed else 0
