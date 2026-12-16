// Generated from bsx/lua/types/bsx.lua by python -m cdal_tools.bsx_api_export
// Do not edit by hand.

export interface BsxApiParam {
  name: string;
  type: string;
  doc: string;
}

export interface BsxApiReturn {
  type: string;
  name: string;
  doc: string;
}

export interface BsxApiRequires {
  uses: string[];
  ini: string[];
  changes: boolean;
  native: boolean;
  minApi: number;
}

export type BsxVerifyStatus = "verified" | "preview" | "known_issue";

export interface BsxApiEntry {
  name: string;
  category: string;
  detail: string;
  doc: string;
  insert: string;
  tier: "safe" | "changes" | "native";
  luaApi: string;
  status: BsxVerifyStatus;
  statusNote: string;
  requires: BsxApiRequires;
  params: BsxApiParam[];
  returns: BsxApiReturn[];
}

export interface BsxEventEntry {
  name: string;
  payload: string;
  doc: string;
  status: BsxVerifyStatus;
  statusNote: string;
}

export interface BsxPropertyEntry {
  name: string;
  type: string;
  doc: string;
  category: string;
}

export interface BsxCapabilityEntry {
  name: string;
  doc: string;
}

export interface BsxClassField {
  name: string;
  type: string;
  doc: string;
}

export interface BsxClassEntry {
  base: string;
  doc: string;
  fields: BsxClassField[];
}

export interface BsxApiCatalog {
  categories: string[];
  events: BsxEventEntry[];
  panels: string[];
  capabilities: BsxCapabilityEntry[];
  properties: BsxPropertyEntry[];
  functions: BsxApiEntry[];
  classes: Record<string, BsxClassEntry>;
  aliases: Record<string, string>;
}

export const BSX_API_CATALOG: BsxApiCatalog = {
  "categories": [
    "rule",
    "pack",
    "config",
    "mem",
    "bsx.fs",
    "bsx.json",
    "bsx.save",
    "handle",
    "bsx.bus",
    "bsx.mods",
    "bsx.audio",
    "bsx.tween",
    "bsx.memory",
    "bsx.system",
    "bsx.i18n",
    "bsx.ui.panel",
    "bsx.ui",
    "bsx.draw",
    "bsx",
    "cdal",
    "game",
    "game.equipment",
    "game.items",
    "game.categories",
    "game.inventory",
    "game.world",
    "game.gameplay",
    "game.camera",
    "game.movement",
    "game.appearance",
    "game.ui",
    "game.stats",
    "game.weather",
    "game.request",
    "game_hook",
    "game.hooks",
    "game.tweaks",
    "game.input",
    "game.actors",
    "game.characters",
    "game.skills",
    "game.buffs",
    "game.quests",
    "game.stores",
    "game.craft_tools",
    "game.factions",
    "game.recipes",
    "game.fishing",
    "game.pets",
    "game.mounts",
    "game.minigames",
    "game.interaction",
    "vfx_handle",
    "game.vfx",
    "game.combat",
    "game.targeting",
    "game.abilities",
    "cast",
    "game.projectiles",
    "shot",
    "game.audio",
    "game.render",
    "game.blood",
    "game.physics",
    "game.photo"
  ],
  "events": [
    {
      "name": "plugins_loaded",
      "payload": "BsxEmptyEvent",
      "doc": "Payload BsxEmptyEvent: plugins_loaded or title_screen: no copied fields.",
      "status": "verified",
      "statusNote": ""
    },
    {
      "name": "frame",
      "payload": "BsxFrameEvent",
      "doc": "Payload BsxFrameEvent: { frame }",
      "status": "verified",
      "statusNote": ""
    },
    {
      "name": "save_load",
      "payload": "BsxSaveLoadEvent",
      "doc": "Payload BsxSaveLoadEvent: { key, argument, replayed }",
      "status": "verified",
      "statusNote": ""
    },
    {
      "name": "equip",
      "payload": "BsxEquipmentRequestEvent",
      "doc": "Payload BsxEquipmentRequestEvent (equip/unequip before the native call.): { bucket, index, tag }",
      "status": "known_issue",
      "statusNote": "May not fire for all manual inventory UI equip/unequip paths on every build; poll game.equipment_snapshot() when complete coverage is needed."
    },
    {
      "name": "unequip",
      "payload": "BsxEquipmentRequestEvent",
      "doc": "Payload BsxEquipmentRequestEvent (equip/unequip before the native call.): { bucket, index, tag }",
      "status": "known_issue",
      "statusNote": "May not fire for all manual inventory UI equip/unequip paths on every build; poll game.equipment_snapshot() when complete coverage is needed."
    },
    {
      "name": "save_loaded",
      "payload": "BsxSaveLoadedEvent",
      "doc": "Payload BsxSaveLoadedEvent: { key, generation, argument }",
      "status": "verified",
      "statusNote": ""
    },
    {
      "name": "equip_applied",
      "payload": "BsxEquipmentAppliedEvent",
      "doc": "Payload BsxEquipmentAppliedEvent: { generation, item_word0, count, tag, row, cause, controlled }",
      "status": "known_issue",
      "statusNote": "May not fire for all manual inventory UI equip/unequip paths on every build; poll game.equipment_snapshot() when complete coverage is needed."
    },
    {
      "name": "unequip_applied",
      "payload": "BsxEquipmentAppliedEvent",
      "doc": "Payload BsxEquipmentAppliedEvent: { generation, item_word0, count, tag, row, cause, controlled }",
      "status": "known_issue",
      "statusNote": "May not fire for all manual inventory UI equip/unequip paths on every build; poll game.equipment_snapshot() when complete coverage is needed."
    },
    {
      "name": "world_ready",
      "payload": "BsxWorldReadyEvent",
      "doc": "Payload BsxWorldReadyEvent: { generation, requested_stage, follows_save }",
      "status": "verified",
      "statusNote": ""
    },
    {
      "name": "title_screen",
      "payload": "BsxEmptyEvent",
      "doc": "Payload BsxEmptyEvent: plugins_loaded or title_screen: no copied fields.",
      "status": "known_issue",
      "statusNote": "Ticks only while the native title root is active; may not fire on fast-load startup paths."
    },
    {
      "name": "load_request",
      "payload": "BsxLoadRequestEvent",
      "doc": "Payload BsxLoadRequestEvent: { requested_stage, previous_stage }",
      "status": "verified",
      "statusNote": ""
    },
    {
      "name": "weapon_swap",
      "payload": "BsxWeaponSwapEvent",
      "doc": "Payload BsxWeaponSwapEvent: { slot, slot2 }",
      "status": "known_issue",
      "statusNote": "Hooks paired-slot swaps (ClientEquipment::Swap), not manual player weapon switching; use weapon_draw or offset IDs 3047/3048 instead."
    },
    {
      "name": "quick_slot_use",
      "payload": "BsxQuickSlotUseEvent",
      "doc": "Payload BsxQuickSlotUseEvent: { storage, index, use_parameter, amount }",
      "status": "verified",
      "statusNote": ""
    },
    {
      "name": "quick_slot_use_after",
      "payload": "BsxQuickSlotUseAfterEvent",
      "doc": "Payload BsxQuickSlotUseAfterEvent: { storage, index, use_parameter, amount, result }",
      "status": "verified",
      "statusNote": ""
    },
    {
      "name": "stat_change",
      "payload": "BsxStatChangeEvent",
      "doc": "Payload BsxStatChangeEvent: { stat_id, delta, source_kind }",
      "status": "known_issue",
      "statusNote": "Fires before the native call on background game threads; delta is the requested amount, not confirmed damage or healed HP."
    },
    {
      "name": "save_load_after",
      "payload": "BsxSaveLoadAfterEvent",
      "doc": "Payload BsxSaveLoadAfterEvent: { key, argument, result }",
      "status": "verified",
      "statusNote": ""
    },
    {
      "name": "equip_after",
      "payload": "BsxEquipmentAfterEvent",
      "doc": "Payload BsxEquipmentAfterEvent: { bucket, index, tag, result }",
      "status": "verified",
      "statusNote": ""
    },
    {
      "name": "unequip_after",
      "payload": "BsxEquipmentAfterEvent",
      "doc": "Payload BsxEquipmentAfterEvent: { bucket, index, tag, result }",
      "status": "verified",
      "statusNote": ""
    },
    {
      "name": "load_request_after",
      "payload": "BsxLoadRequestAfterEvent",
      "doc": "Payload BsxLoadRequestAfterEvent: { requested_stage, previous_stage, current_stage }",
      "status": "verified",
      "statusNote": ""
    },
    {
      "name": "weapon_swap_after",
      "payload": "BsxWeaponSwapAfterEvent",
      "doc": "Payload BsxWeaponSwapAfterEvent: { slot, slot2, result }",
      "status": "known_issue",
      "statusNote": "Hooks paired-slot swaps (ClientEquipment::Swap), not manual player weapon switching; use weapon_draw or offset IDs 3047/3048 instead."
    },
    {
      "name": "movie_after",
      "payload": "BsxMovieAfterEvent",
      "doc": "Payload BsxMovieAfterEvent: { path, path_truncated, opened }",
      "status": "verified",
      "statusNote": ""
    },
    {
      "name": "battle_state_after",
      "payload": "BsxBattleStateEvent",
      "doc": "Payload BsxBattleStateEvent: { in_battle }",
      "status": "preview",
      "statusNote": "Fires after the HUD battle-state setter returns; carries no native success result."
    },
    {
      "name": "movie",
      "payload": "BsxMovieEvent",
      "doc": "Payload BsxMovieEvent: { path, path_truncated }",
      "status": "verified",
      "statusNote": ""
    },
    {
      "name": "battle_state",
      "payload": "BsxBattleStateEvent",
      "doc": "Payload BsxBattleStateEvent: { in_battle }",
      "status": "verified",
      "statusNote": ""
    },
    {
      "name": "key",
      "payload": "BsxKeyEvent",
      "doc": "Payload BsxKeyEvent: { virtual_key, scan_code, modifiers, repeat_count, down, ['repeat'], extended, reset, ... }",
      "status": "verified",
      "statusNote": ""
    },
    {
      "name": "gamepad",
      "payload": "BsxGamepadEvent",
      "doc": "Payload BsxGamepadEvent: { button, name, virtual_key, pad_index, down, ['repeat'], reset }",
      "status": "preview",
      "statusNote": "Opt-in via [BSX] Gamepad=1 (default off); polls XInput buttons on FRAME without consuming game input."
    },
    {
      "name": "hit",
      "payload": "BsxHitEvent",
      "doc": "Payload BsxHitEvent: { target_key, attacker_key, skill_key, sequence, generation, producer_thread }",
      "status": "verified",
      "statusNote": ""
    },
    {
      "name": "death",
      "payload": "BsxDeathEvent",
      "doc": "Payload BsxDeathEvent: { actor_key, source_key, sequence, generation, producer_thread }",
      "status": "verified",
      "statusNote": ""
    },
    {
      "name": "revive",
      "payload": "BsxReviveEvent",
      "doc": "Payload BsxReviveEvent: { actor_key, sequence, generation, producer_thread }",
      "status": "verified",
      "statusNote": ""
    },
    {
      "name": "zone_changed",
      "payload": "BsxZoneChangedEvent",
      "doc": "Payload BsxZoneChangedEvent: { in_safe_zone, in_town, prev_in_safe_zone, prev_in_town }",
      "status": "preview",
      "statusNote": "Polled from the host snapshot provider ([Lua] SnapshotProvider=1)."
    },
    {
      "name": "weather_changed",
      "payload": "BsxWeatherChangedEvent",
      "doc": "Payload BsxWeatherChangedEvent: { weather_mask, prev_weather_mask, precipitation }",
      "status": "preview",
      "statusNote": "Polled from the host snapshot provider ([Lua] SnapshotProvider=1)."
    },
    {
      "name": "language_changed",
      "payload": "BsxLanguageChangedEvent",
      "doc": "Payload BsxLanguageChangedEvent: { language, previous, source, is_rtl, native_name }",
      "status": "verified",
      "statusNote": ""
    },
    {
      "name": "character_changed",
      "payload": "BsxCharacterChangedEvent",
      "doc": "Payload BsxCharacterChangedEvent (Confirmed focused-character switch delivered on FRAME (Lua API 4+; Safe tier; SnapshotProvider=1).): { previous, current, key, previous_key, character_row, previous_character_row, character_name, previous_character_name, ... }",
      "status": "preview",
      "statusNote": "Polled from the host snapshot provider ([Lua] SnapshotProvider=1)."
    },
    {
      "name": "fishing_result",
      "payload": "BsxFishingResultEvent",
      "doc": "Payload BsxFishingResultEvent: { matched, actor_key, category_key }",
      "status": "preview",
      "statusNote": "Public Alpha passive gameplay event (lua_api: 7+)."
    },
    {
      "name": "loot_pickup",
      "payload": "BsxLootPickupEvent",
      "doc": "Payload BsxLootPickupEvent: { kind, actor_key, interaction_key, target_key, result }",
      "status": "verified",
      "statusNote": ""
    },
    {
      "name": "skill_learned",
      "payload": "BsxSkillLearnedEvent",
      "doc": "Payload BsxSkillLearnedEvent: { skill_key, level, reason, result }",
      "status": "preview",
      "statusNote": "Public Alpha passive gameplay event (lua_api: 7+)."
    },
    {
      "name": "skill_reset",
      "payload": "BsxSkillResetEvent",
      "doc": "Payload BsxSkillResetEvent: { category, result }",
      "status": "preview",
      "statusNote": "Public Alpha passive gameplay event (lua_api: 7+)."
    },
    {
      "name": "pet_summoned",
      "payload": "BsxPetSummonedEvent",
      "doc": "Payload BsxPetSummonedEvent: { action, mercenary_no, actor_key, result }",
      "status": "preview",
      "statusNote": "Public Alpha passive gameplay event (lua_api: 7+)."
    },
    {
      "name": "quest_dialogue",
      "payload": "BsxQuestDialogueEvent",
      "doc": "Payload BsxQuestDialogueEvent: { actor_key, dialog_id, dialog_sub, speaking }",
      "status": "preview",
      "statusNote": "Public Alpha passive gameplay event (lua_api: 7+)."
    },
    {
      "name": "journal_unlocked",
      "payload": "BsxJournalUnlockedEvent",
      "doc": "Payload BsxJournalUnlockedEvent: { count, key, mode, category, clear }",
      "status": "preview",
      "statusNote": "Public Alpha passive gameplay event (lua_api: 7+)."
    },
    {
      "name": "minigame_record",
      "payload": "BsxMiniGameRecordEvent",
      "doc": "Payload BsxMiniGameRecordEvent: { key, value, updated }",
      "status": "preview",
      "statusNote": "Public Alpha passive gameplay event (lua_api: 7+)."
    },
    {
      "name": "boss_rush_event",
      "payload": "BsxBossRushEvent",
      "doc": "Payload BsxBossRushEvent: { phase, event_name, round, round_limit }",
      "status": "preview",
      "statusNote": "Public Alpha passive gameplay event (lua_api: 7+)."
    },
    {
      "name": "combat_damage",
      "payload": "BsxCombatDamageEvent",
      "doc": "Payload BsxCombatDamageEvent (Observed HP change delivered on FRAME (Lua API 7+; Safe tier).): { amount, raw_delta, is_ability, is_heal, target_key, attacker_key, is_player_target, is_player_attacker, ... }",
      "status": "preview",
      "statusNote": "Public Alpha passive gameplay event (lua_api: 7+)."
    },
    {
      "name": "weapon_draw",
      "payload": "BsxWeaponDrawEvent",
      "doc": "Payload BsxWeaponDrawEvent (Player weapon draw/sheathe transition delivered on FRAME (Lua API 7+; Safe tier; SnapshotProvider=1).): { drawn }",
      "status": "preview",
      "statusNote": "Public Alpha passive gameplay event (lua_api: 7+)."
    },
    {
      "name": "attack_hit",
      "payload": "BsxAttackHitEvent",
      "doc": "Payload BsxAttackHitEvent (Server-realm HP damage hit delivered on FRAME (Lua API 8+; Safe tier).): { amount, raw_delta, target_key, attacker_key, is_player_target, is_player_attacker, realm, flag }",
      "status": "preview",
      "statusNote": "Public Alpha reactive combat event (lua_api: 8); report trigger edge cases via the API issue reporter."
    },
    {
      "name": "kill",
      "payload": "BsxKillEvent",
      "doc": "Payload BsxKillEvent (Actor lethal HP transition delivered on FRAME (Lua API 8+; Safe tier).): { target_key, killer_key, is_player_target, is_player_killer, overkill, realm }",
      "status": "preview",
      "statusNote": "Public Alpha reactive combat event (lua_api: 8); report trigger edge cases via the API issue reporter."
    },
    {
      "name": "just_action",
      "payload": "BsxJustActionEvent",
      "doc": "Payload BsxJustActionEvent (Perfect guard / evade window pass delivered on FRAME (Lua API 8+; Safe tier).): { is_guard, kind, is_late, radius }",
      "status": "preview",
      "statusNote": "Public Alpha reactive combat event (lua_api: 8); report trigger edge cases via the API issue reporter."
    },
    {
      "name": "groggy_changed",
      "payload": "BsxGroggyChangedEvent",
      "doc": "Payload BsxGroggyChangedEvent (Groggy stack counter update delivered on FRAME (Lua API 8+; Safe tier).): { actor_key, groggy, added, selector, amount, stack_count }",
      "status": "verified",
      "statusNote": ""
    },
    {
      "name": "buff_applied",
      "payload": "BsxBuffEvent",
      "doc": "Payload BsxBuffEvent (Client buff apply/remove acknowledgement delivered on FRAME (Lua API 8+; Safe tier).): { actor_key, buff_key, skill_key, skill_level, buff_index, uid, caster_key, is_player }",
      "status": "verified",
      "statusNote": ""
    },
    {
      "name": "buff_removed",
      "payload": "BsxBuffEvent",
      "doc": "Payload BsxBuffEvent (Client buff apply/remove acknowledgement delivered on FRAME (Lua API 8+; Safe tier).): { actor_key, buff_key, skill_key, skill_level, buff_index, uid, caster_key, is_player }",
      "status": "preview",
      "statusNote": "Public Alpha reactive combat event (lua_api: 8); report trigger edge cases via the API issue reporter."
    },
    {
      "name": "interaction_request",
      "payload": "BsxInteractionRequestEvent",
      "doc": "Payload BsxInteractionRequestEvent (Passive client interaction-preemption packet observed on ClientRequest::SendPacket and delivered on FRAME (Lua API 8+; Safe tier).): { actor_key, target_key, interaction_key, route, tick_ms }",
      "status": "preview",
      "statusNote": "Public Alpha passive interaction pipeline observer (lua_api: 8, Safe tier)."
    },
    {
      "name": "interaction_received",
      "payload": "BsxInteractionReceivedEvent",
      "doc": "Payload BsxInteractionReceivedEvent (Passive server receipt of TrocTrInteractionPreemptionStepReq::Receive (ID 662) delivered on FRAME (Lua API 8+; Safe tier).): { actor_key, target_key, interaction_key, route, status, tick_ms }",
      "status": "preview",
      "statusNote": "Public Alpha passive interaction pipeline observer (lua_api: 8, Safe tier)."
    },
    {
      "name": "interaction_result",
      "payload": "BsxInteractionResultEvent",
      "doc": "Payload BsxInteractionResultEvent (Passive client receipt of server interaction Ack packets (IDs 6585-6588) delivered on FRAME (Lua API 8+; Safe tier).): { stage, accepted, actor_key, target_key, interaction_key, reason, status, tick_ms }",
      "status": "preview",
      "statusNote": "Public Alpha passive interaction pipeline observer (lua_api: 8, Safe tier)."
    }
  ],
  "panels": [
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
    "PetView"
  ],
  "capabilities": [
    {
      "name": "player",
      "doc": "Controlled player actor handle, stats, equipment slots, and actor state flags."
    },
    {
      "name": "snapshots",
      "doc": "Thread-safe actor snapshots (requires [Lua] SnapshotProvider=1)."
    },
    {
      "name": "positions",
      "doc": "Player position, nearby actor positions, yaw, camera pose, and raycast coordinates."
    },
    {
      "name": "inventory",
      "doc": "Controlled actor inventory listing, counts, add/remove, and equip/unequip requests."
    },
    {
      "name": "definitions",
      "doc": "Cached ItemInfo, StatusInfo, and CharacterInfo name/definition tables."
    },
    {
      "name": "world",
      "doc": "In-game clock, weather readouts, map marker, ground height, and time/weather controls."
    },
    {
      "name": "bus",
      "doc": "Cross-script event bus (bsx.bus.emit/on/provide/call)."
    },
    {
      "name": "ui",
      "doc": "Retained BSX Overlay panels, pinned HUDs, corner toasts, draw calls, and MCM settings."
    },
    {
      "name": "hud",
      "doc": "Native UI panel visibility, style classes, float properties, and letterbox controls (Lua API 9+)."
    },
    {
      "name": "blood",
      "doc": "Blood decal lifetime/fade, body decal cap, splatter scale/duration, ground pool scale/lifetime, and actor filters (Lua API 9+)."
    },
    {
      "name": "physics",
      "doc": "Havok destruction debris persistence/limits, NPC collision toggle, ragdoll tuning, and direct ragdoll presets (Lua API 9+)."
    },
    {
      "name": "combat",
      "doc": "Combat speed/damage/hitstop/groggy/buff/audio/render APIs (Lua API 8+)."
    },
    {
      "name": "camera",
      "doc": "Third-person camera rig distance, offsets, turn speed, damping, smoothing, sway, and toggles (Lua API 9+)."
    },
    {
      "name": "photo",
      "doc": "Photo Studio pose playback, facial expressions, look-at, character transform, 19-bone gizmo and IK, cloth/wind, local time scale, and studio lighting (Lua API 9+)."
    },
    {
      "name": "server_stats",
      "doc": "Server-thread stat deltas (requires changes=true and [Lua] ServerCommands=1)."
    },
    {
      "name": "server_commands",
      "doc": "Server-thread gameplay/movement/camera/world/UI commands (requires changes=true and [Lua] ServerCommands=1)."
    }
  ],
  "properties": [
    {
      "name": "game.equipment",
      "type": "BsxEquipment",
      "doc": "API 2 function; API 3 callable table with optional equip/unequip.",
      "category": "game"
    },
    {
      "name": "game.stats",
      "type": "BsxStats",
      "doc": "API 2 function; API 3 callable table with read and optional add/add_actor.",
      "category": "game"
    },
    {
      "name": "game.weather",
      "type": "BsxWeather",
      "doc": "Lua API 3 callable table with optional changes methods.",
      "category": "game"
    },
    {
      "name": "game.inventory",
      "type": "BsxInventory",
      "doc": "Lua API 3.",
      "category": "game"
    },
    {
      "name": "game.world",
      "type": "BsxWorld",
      "doc": "Lua API 3+, approved changes script only; requires ServerCommands=1.",
      "category": "game"
    },
    {
      "name": "game.gameplay",
      "type": "BsxGameplay",
      "doc": "Lua API 4+, host-owned safe modifiers (write methods require approved changes + ServerCommands=1).",
      "category": "game"
    },
    {
      "name": "game.movement",
      "type": "BsxMovement",
      "doc": "Lua API 4+, host-owned Free Fly, movement speed, and jump scale modifiers.",
      "category": "game"
    },
    {
      "name": "game.camera",
      "type": "BsxCamera",
      "doc": "Lua API 4+, host-owned camera pose, roll, Free Cam, DOF, FOV, and API 9+ rig/turn modifiers.",
      "category": "game"
    },
    {
      "name": "game.appearance",
      "type": "BsxAppearance",
      "doc": "Lua API 4+, player part visibility overrides and customization observer.",
      "category": "game"
    },
    {
      "name": "game.ui",
      "type": "BsxUiGame",
      "doc": "Lua API 4+, observed named UI panels, Quick Menu opener, and API 9+ HUD/letterbox controls.",
      "category": "game"
    },
    {
      "name": "game.hooks",
      "type": "BsxGameHooks",
      "doc": "Lua API 4+, composable priority-ordered gameplay modifier hooks.",
      "category": "game"
    },
    {
      "name": "game.tweaks",
      "type": "BsxGameTweaks",
      "doc": "Lua API 4+, reversible runtime ItemInfo/StoreInfo/BuffInfo/CraftToolInfo/RecipeInfo definition overrides.",
      "category": "game"
    },
    {
      "name": "game.input",
      "type": "BsxGameInput",
      "doc": "Lua API 5+, input block observer, capture gate, and API 9+ gamepad camera tuning.",
      "category": "game"
    },
    {
      "name": "game.items",
      "type": "BsxItems",
      "doc": "Lua API 3+ (`search` is Lua API 4+; `info` is Lua API 6+).",
      "category": "game"
    },
    {
      "name": "game.categories",
      "type": "BsxCategories",
      "doc": "Lua API 4+.",
      "category": "game"
    },
    {
      "name": "game.characters",
      "type": "BsxCharacters",
      "doc": "Lua API 6+.",
      "category": "game"
    },
    {
      "name": "game.skills",
      "type": "BsxSkills",
      "doc": "Lua API 6+.",
      "category": "game"
    },
    {
      "name": "game.buffs",
      "type": "BsxBuffs",
      "doc": "Lua API 6+.",
      "category": "game"
    },
    {
      "name": "game.quests",
      "type": "BsxQuests",
      "doc": "Lua API 6+.",
      "category": "game"
    },
    {
      "name": "game.stores",
      "type": "BsxStores",
      "doc": "Lua API 6+.",
      "category": "game"
    },
    {
      "name": "game.craft_tools",
      "type": "BsxCraftTools",
      "doc": "Lua API 6+.",
      "category": "game"
    },
    {
      "name": "game.recipes",
      "type": "BsxRecipes",
      "doc": "Lua API 7+.",
      "category": "game"
    },
    {
      "name": "game.factions",
      "type": "BsxFactions",
      "doc": "Lua API 6+.",
      "category": "game"
    },
    {
      "name": "game.fishing",
      "type": "BsxFishing",
      "doc": "Lua API 7+.",
      "category": "game"
    },
    {
      "name": "game.pets",
      "type": "BsxPets",
      "doc": "Lua API 7+.",
      "category": "game"
    },
    {
      "name": "game.mounts",
      "type": "BsxMounts",
      "doc": "Lua API 7+.",
      "category": "game"
    },
    {
      "name": "game.minigames",
      "type": "BsxMinigames",
      "doc": "Lua API 7+.",
      "category": "game"
    },
    {
      "name": "game.vfx",
      "type": "BsxVfx",
      "doc": "Lua API 7+, native engine .effect spawner, transform updater, and catalog.",
      "category": "game"
    },
    {
      "name": "game.interaction",
      "type": "BsxInteraction",
      "doc": "Lua API 7+.",
      "category": "game"
    },
    {
      "name": "game.combat",
      "type": "BsxCombat",
      "doc": "Lua API 8+, combat multipliers, hitstop, knockback, life steal, groggy, and stat bonuses.",
      "category": "game"
    },
    {
      "name": "game.audio",
      "type": "BsxAudioGame",
      "doc": "Lua API 8+, native Wwise AK::SoundEngine control and observed game objects.",
      "category": "game"
    },
    {
      "name": "game.render",
      "type": "BsxRender",
      "doc": "Lua API 8+, RenderDevice resolution scaling.",
      "category": "game"
    },
    {
      "name": "game.blood",
      "type": "BsxBlood",
      "doc": "Lua API 9+, blood decal/splatter/pool lifetimes, body decal cap, and actor filters.",
      "category": "game"
    },
    {
      "name": "game.physics",
      "type": "BsxPhysics",
      "doc": "Lua API 9+, destruction persistence/lifetime, NPC collision, and ragdoll controls.",
      "category": "game"
    },
    {
      "name": "game.targeting",
      "type": "BsxTargeting",
      "doc": "Safe, Lua API 10+",
      "category": "game"
    },
    {
      "name": "game.abilities",
      "type": "BsxAbilities",
      "doc": "Safe, Lua API 10+",
      "category": "game"
    },
    {
      "name": "game.projectiles",
      "type": "BsxProjectiles",
      "doc": "Changes approval, Lua API 10+",
      "category": "game"
    },
    {
      "name": "game.photo",
      "type": "BsxPhoto",
      "doc": "Lua API 9+, native Photo Studio posing, expressions, look-at, 19-bone gizmo/IK, cloth/wind, local time scale, and studio lights.",
      "category": "game"
    },
    {
      "name": "game.request",
      "type": "BsxRequest",
      "doc": "Lua API 3, approved changes script only; absent from console.",
      "category": "game"
    }
  ],
  "functions": [
    {
      "name": "rule:set",
      "category": "rule",
      "detail": "(index, value)",
      "doc": "Replace an operation's value (or a ret rule's return value). Native API 3.",
      "insert": "rule:set(",
      "tier": "native",
      "luaApi": "",
      "status": "preview",
      "statusNote": "Native tier (full trust): requires separate [Native] approval and exact byte checks where applicable.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": true,
        "minApi": 1
      },
      "params": [
        {
          "name": "index",
          "type": "integer",
          "doc": "One-based."
        },
        {
          "name": "value",
          "type": "BsxRuleValue",
          "doc": ""
        }
      ],
      "returns": []
    },
    {
      "name": "rule:when",
      "category": "rule",
      "detail": "(index, value)",
      "doc": "Replace a condition's comparison value. Native API 3.",
      "insert": "rule:when(",
      "tier": "native",
      "luaApi": "",
      "status": "preview",
      "statusNote": "Native tier (full trust): requires separate [Native] approval and exact byte checks where applicable.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": true,
        "minApi": 1
      },
      "params": [
        {
          "name": "index",
          "type": "integer",
          "doc": "One-based."
        },
        {
          "name": "value",
          "type": "BsxRuleValue",
          "doc": ""
        }
      ],
      "returns": []
    },
    {
      "name": "rule:enable",
      "category": "rule",
      "detail": "(enabled)",
      "doc": "Pause or resume this rule without removing its hook. Native API 3.",
      "insert": "rule:enable(",
      "tier": "native",
      "luaApi": "",
      "status": "preview",
      "statusNote": "Native tier (full trust): requires separate [Native] approval and exact byte checks where applicable.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": true,
        "minApi": 1
      },
      "params": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": []
    },
    {
      "name": "rule:hits",
      "category": "rule",
      "detail": "() -> number",
      "doc": "Count executions where all conditions held. Native API 3.",
      "insert": "rule:hits()",
      "tier": "native",
      "luaApi": "",
      "status": "preview",
      "statusNote": "Native tier (full trust): requires separate [Native] approval and exact byte checks where applicable.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": true,
        "minApi": 1
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "hits",
          "doc": ""
        }
      ]
    },
    {
      "name": "rule:active",
      "category": "rule",
      "detail": "() -> boolean",
      "doc": "Whether the rule is installed and enabled. Native API 3.",
      "insert": "rule:active()",
      "tier": "native",
      "luaApi": "",
      "status": "preview",
      "statusNote": "Native tier (full trust): requires separate [Native] approval and exact byte checks where applicable.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": true,
        "minApi": 1
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "active",
          "doc": ""
        }
      ]
    },
    {
      "name": "rule:remove",
      "category": "rule",
      "detail": "()",
      "doc": "Remove this rule's hook now. Native API 3.",
      "insert": "rule:remove()",
      "tier": "native",
      "luaApi": "",
      "status": "preview",
      "statusNote": "Native tier (full trust): requires separate [Native] approval and exact byte checks where applicable.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": true,
        "minApi": 1
      },
      "params": [],
      "returns": []
    },
    {
      "name": "pack:address",
      "category": "pack",
      "detail": "(site) -> BsxAddress?, string?",
      "doc": "Read a declared pack site's address, or nil and a reason. Safe, Lua API 1+.",
      "insert": "pack:address(\"",
      "tier": "safe",
      "luaApi": "Lua API 1+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 1
      },
      "params": [
        {
          "name": "site",
          "type": "string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxAddress?",
          "name": "address",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "pack:status",
      "category": "pack",
      "detail": "(site) -> string?, string?",
      "doc": "Read a declared pack site's status, or nil and a reason for an unknown site. Safe, Lua API 1+.",
      "insert": "pack:status(\"",
      "tier": "safe",
      "luaApi": "Lua API 1+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 1
      },
      "params": [
        {
          "name": "site",
          "type": "string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "string?",
          "name": "status",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "config.int",
      "category": "config",
      "detail": "(section, key, default?) -> integer",
      "doc": "Read a integer from the settings snapshot; missing or malformed values use the default. Safe, Lua API 1+.",
      "insert": "config.int(",
      "tier": "safe",
      "luaApi": "Lua API 1+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 1
      },
      "params": [
        {
          "name": "section",
          "type": "string",
          "doc": ""
        },
        {
          "name": "key",
          "type": "string",
          "doc": ""
        },
        {
          "name": "default?",
          "type": "integer",
          "doc": "Defaults to 0."
        }
      ],
      "returns": [
        {
          "type": "integer",
          "name": "value",
          "doc": ""
        }
      ]
    },
    {
      "name": "config.float",
      "category": "config",
      "detail": "(section, key, default?) -> number",
      "doc": "Read a finite number from the settings snapshot; missing or malformed values use the default. Safe, Lua API 1+.",
      "insert": "config.float(",
      "tier": "safe",
      "luaApi": "Lua API 1+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 1
      },
      "params": [
        {
          "name": "section",
          "type": "string",
          "doc": ""
        },
        {
          "name": "key",
          "type": "string",
          "doc": ""
        },
        {
          "name": "default?",
          "type": "number",
          "doc": "Defaults to 0."
        }
      ],
      "returns": [
        {
          "type": "number",
          "name": "value",
          "doc": ""
        }
      ]
    },
    {
      "name": "config.bool",
      "category": "config",
      "detail": "(section, key, default?) -> boolean",
      "doc": "Read a boolean from the settings snapshot; missing or malformed values use the default. Safe, Lua API 1+.",
      "insert": "config.bool(",
      "tier": "safe",
      "luaApi": "Lua API 1+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 1
      },
      "params": [
        {
          "name": "section",
          "type": "string",
          "doc": ""
        },
        {
          "name": "key",
          "type": "string",
          "doc": ""
        },
        {
          "name": "default?",
          "type": "boolean",
          "doc": "Defaults to false."
        }
      ],
      "returns": [
        {
          "type": "boolean",
          "name": "value",
          "doc": ""
        }
      ]
    },
    {
      "name": "config.string",
      "category": "config",
      "detail": "(section, key, default?) -> string",
      "doc": "Read a string from the settings snapshot; missing or malformed values use the default. Safe, Lua API 1+.",
      "insert": "config.string(",
      "tier": "safe",
      "luaApi": "Lua API 1+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 1
      },
      "params": [
        {
          "name": "section",
          "type": "string",
          "doc": ""
        },
        {
          "name": "key",
          "type": "string",
          "doc": ""
        },
        {
          "name": "default?",
          "type": "string",
          "doc": "Defaults to an empty string."
        }
      ],
      "returns": [
        {
          "type": "string",
          "name": "value",
          "doc": ""
        }
      ]
    },
    {
      "name": "config.set",
      "category": "config",
      "detail": "(section, key, value)",
      "doc": "Update an INI entry in the in-memory settings snapshot and persist buffer (`settings.ini` is written only when `config.save()` runs). Safe, Lua API 4+.",
      "insert": "config.set(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "section",
          "type": "string",
          "doc": "Nonempty section name or empty string for top-level keys; must not contain newlines, `[`, `]`, `=`, or control characters."
        },
        {
          "name": "key",
          "type": "string",
          "doc": "Nonempty key name without newlines, `[`, `]`, `=`, or control characters."
        },
        {
          "name": "value",
          "type": "string|number|boolean",
          "doc": "Stored as UTF-8 INI value without newlines or NULs."
        }
      ],
      "returns": []
    },
    {
      "name": "config.save",
      "category": "config",
      "detail": "() -> boolean?, string?",
      "doc": "Write buffered `config.set` changes losslessly to this script's `settings.ini` (preserving comments and unrelated keys, without triggering hot-reload). Safe, Lua API 4+; unavailable in the console.",
      "insert": "config.save()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "mem.read_u8",
      "category": "mem",
      "detail": "(address) -> integer?, string?",
      "doc": "Read a guarded unsigned 8-bit value, or nil and a reason. Safe, Lua API 1+.",
      "insert": "mem.read_u8(",
      "tier": "safe",
      "luaApi": "Lua API 1+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 1
      },
      "params": [
        {
          "name": "address",
          "type": "BsxAddress",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "integer?",
          "name": "value",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "mem.read_u32",
      "category": "mem",
      "detail": "(address) -> integer?, string?",
      "doc": "Read a guarded unsigned 32-bit value, or nil and a reason. Safe, Lua API 1+.",
      "insert": "mem.read_u32(",
      "tier": "safe",
      "luaApi": "Lua API 1+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 1
      },
      "params": [
        {
          "name": "address",
          "type": "BsxAddress",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "integer?",
          "name": "value",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "mem.read_u64",
      "category": "mem",
      "detail": "(address) -> string?, string?",
      "doc": "Read a guarded unsigned 64-bit value as exact decimal text, or nil and a reason. Safe, Lua API 1+.",
      "insert": "mem.read_u64(",
      "tier": "safe",
      "luaApi": "Lua API 1+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 1
      },
      "params": [
        {
          "name": "address",
          "type": "BsxAddress",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "string?",
          "name": "value",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "mem.read_f32",
      "category": "mem",
      "detail": "(address) -> number?, string?",
      "doc": "Read a guarded float, or nil and a reason. Safe, Lua API 1+.",
      "insert": "mem.read_f32(",
      "tier": "safe",
      "luaApi": "Lua API 1+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 1
      },
      "params": [
        {
          "name": "address",
          "type": "BsxAddress",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "number?",
          "name": "value",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "mem.read_ptr",
      "category": "mem",
      "detail": "(address) -> integer?, string?",
      "doc": "Read a guarded pointer as an exact number (zero for null), or nil and a reason. Safe, Lua API 1+.",
      "insert": "mem.read_ptr(",
      "tier": "safe",
      "luaApi": "Lua API 1+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 1
      },
      "params": [
        {
          "name": "address",
          "type": "BsxAddress",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "integer?",
          "name": "value",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "mem.write_u8",
      "category": "mem",
      "detail": "(address, value) -> boolean?, string?",
      "doc": "Write a unsigned 8-bit value to guarded writable non-executable memory. Native Lua API 3 only.",
      "insert": "mem.write_u8(",
      "tier": "native",
      "luaApi": "Lua API 3 only",
      "status": "preview",
      "statusNote": "Native tier (full trust): requires separate [Native] approval and exact byte checks where applicable.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": true,
        "minApi": 3
      },
      "params": [
        {
          "name": "address",
          "type": "BsxAddress",
          "doc": ""
        },
        {
          "name": "value",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": "True, or nil and a reason."
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "mem.write_u16",
      "category": "mem",
      "detail": "(address, value) -> boolean?, string?",
      "doc": "Write a unsigned 16-bit value to guarded writable non-executable memory. Native Lua API 3 only.",
      "insert": "mem.write_u16(",
      "tier": "native",
      "luaApi": "Lua API 3 only",
      "status": "preview",
      "statusNote": "Native tier (full trust): requires separate [Native] approval and exact byte checks where applicable.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": true,
        "minApi": 3
      },
      "params": [
        {
          "name": "address",
          "type": "BsxAddress",
          "doc": ""
        },
        {
          "name": "value",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": "True, or nil and a reason."
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "mem.write_u32",
      "category": "mem",
      "detail": "(address, value) -> boolean?, string?",
      "doc": "Write a unsigned 32-bit value to guarded writable non-executable memory. Native Lua API 3 only.",
      "insert": "mem.write_u32(",
      "tier": "native",
      "luaApi": "Lua API 3 only",
      "status": "preview",
      "statusNote": "Native tier (full trust): requires separate [Native] approval and exact byte checks where applicable.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": true,
        "minApi": 3
      },
      "params": [
        {
          "name": "address",
          "type": "BsxAddress",
          "doc": ""
        },
        {
          "name": "value",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": "True, or nil and a reason."
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "mem.write_u64",
      "category": "mem",
      "detail": "(address, value) -> boolean?, string?",
      "doc": "Write a unsigned 64-bit value (decimal text preserves all bits) to guarded writable non-executable memory. Native Lua API 3 only.",
      "insert": "mem.write_u64(",
      "tier": "native",
      "luaApi": "Lua API 3 only",
      "status": "preview",
      "statusNote": "Native tier (full trust): requires separate [Native] approval and exact byte checks where applicable.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": true,
        "minApi": 3
      },
      "params": [
        {
          "name": "address",
          "type": "BsxAddress",
          "doc": ""
        },
        {
          "name": "value",
          "type": "integer|string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": "True, or nil and a reason."
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "mem.cas_u32",
      "category": "mem",
      "detail": "(address, expected, new) -> boolean?, number|string?",
      "doc": "Compare-and-exchange on aligned writable non-executable memory: writes new only if the u32 still holds expected. Native Lua API 3 only.",
      "insert": "mem.cas_u32(",
      "tier": "native",
      "luaApi": "Lua API 3 only",
      "status": "preview",
      "statusNote": "Native tier (full trust): requires separate [Native] approval and exact byte checks where applicable.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": true,
        "minApi": 3
      },
      "params": [
        {
          "name": "address",
          "type": "BsxAddress",
          "doc": ""
        },
        {
          "name": "expected",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "new",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "swapped",
          "doc": "True; false and the value found; or nil and a reason."
        },
        {
          "type": "number|string?",
          "name": "found_or_reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "mem.cas_u64",
      "category": "mem",
      "detail": "(address, expected, new) -> boolean?, string?",
      "doc": "Compare-and-exchange on aligned writable non-executable memory: writes new only if the u64 still holds expected (decimal text keeps all bits). Native Lua API 3 only.",
      "insert": "mem.cas_u64(",
      "tier": "native",
      "luaApi": "Lua API 3 only",
      "status": "preview",
      "statusNote": "Native tier (full trust): requires separate [Native] approval and exact byte checks where applicable.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": true,
        "minApi": 3
      },
      "params": [
        {
          "name": "address",
          "type": "BsxAddress",
          "doc": ""
        },
        {
          "name": "expected",
          "type": "integer|string",
          "doc": ""
        },
        {
          "name": "new",
          "type": "integer|string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "swapped",
          "doc": "True; false and the value found as decimal text; or nil and a reason."
        },
        {
          "type": "string?",
          "name": "found_or_reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "mem.write_f32",
      "category": "mem",
      "detail": "(address, value) -> boolean?, string?",
      "doc": "Write a finite float to guarded writable non-executable memory. Native Lua API 3 only.",
      "insert": "mem.write_f32(",
      "tier": "native",
      "luaApi": "Lua API 3 only",
      "status": "preview",
      "statusNote": "Native tier (full trust): requires separate [Native] approval and exact byte checks where applicable.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": true,
        "minApi": 3
      },
      "params": [
        {
          "name": "address",
          "type": "BsxAddress",
          "doc": ""
        },
        {
          "name": "value",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": "True, or nil and a reason."
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "mem.write_ptr",
      "category": "mem",
      "detail": "(address, value) -> boolean?, string?",
      "doc": "Write a pointer as an exact number, decimal text or lightuserdata to guarded writable non-executable memory. Native Lua API 3 only.",
      "insert": "mem.write_ptr(",
      "tier": "native",
      "luaApi": "Lua API 3 only",
      "status": "preview",
      "statusNote": "Native tier (full trust): requires separate [Native] approval and exact byte checks where applicable.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": true,
        "minApi": 3
      },
      "params": [
        {
          "name": "address",
          "type": "BsxAddress",
          "doc": ""
        },
        {
          "name": "value",
          "type": "integer|string|lightuserdata",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": "True, or nil and a reason."
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.fs.read",
      "category": "bsx.fs",
      "detail": "(path) -> string",
      "doc": "Read a file inside this script's data folder; denied operations raise an error. Safe, Lua API 1+.",
      "insert": "bsx.fs.read(\"",
      "tier": "safe",
      "luaApi": "Lua API 1+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 1
      },
      "params": [
        {
          "name": "path",
          "type": "string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "string",
          "name": "contents",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.fs.write",
      "category": "bsx.fs",
      "detail": "(path, contents) -> boolean",
      "doc": "Write a file inside this script's data folder; denied operations raise an error. Safe, Lua API 1+.",
      "insert": "bsx.fs.write(",
      "tier": "safe",
      "luaApi": "Lua API 1+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 1
      },
      "params": [
        {
          "name": "path",
          "type": "string",
          "doc": ""
        },
        {
          "name": "contents",
          "type": "string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean",
          "name": "ok",
          "doc": "True on success."
        }
      ]
    },
    {
      "name": "bsx.fs.exists",
      "category": "bsx.fs",
      "detail": "(path) -> boolean",
      "doc": "Return whether a path exists inside this script's data folder (`data/...`). Safe, Lua API 4+.",
      "insert": "bsx.fs.exists(\"",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "path",
          "type": "string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean",
          "name": "exists",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.fs.list",
      "category": "bsx.fs",
      "detail": "(path?) -> string[]",
      "doc": "List filenames or child directories under a path in this script's data folder (`''` or `'subdir'`). Safe, Lua API 4+.",
      "insert": "bsx.fs.list(\"",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "path?",
          "type": "string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "string[]",
          "name": "entries",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.fs.delete",
      "category": "bsx.fs",
      "detail": "(path) -> boolean",
      "doc": "Delete a file or empty directory inside this script's data folder. Safe, Lua API 4+.",
      "insert": "bsx.fs.delete(\"",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "path",
          "type": "string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean",
          "name": "deleted",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.fs.mkdir",
      "category": "bsx.fs",
      "detail": "(path) -> boolean",
      "doc": "Create a directory inside this script's data folder. Safe, Lua API 4+.",
      "insert": "bsx.fs.mkdir(\"",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "path",
          "type": "string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean",
          "name": "created",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.json.encode",
      "category": "bsx.json",
      "detail": "(value, opts?) -> string?, string?",
      "doc": "Encode a plain-data Lua value (`nil`, boolean, finite number, string, array, or string-keyed table) to JSON; returns nil and a reason on cycles or unsupported types. Safe, Lua API 4+.",
      "insert": "bsx.json.encode(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "value",
          "type": "any",
          "doc": ""
        },
        {
          "name": "opts?",
          "type": "{ pretty?: boolean }",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "string?",
          "name": "json_text",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.json.decode",
      "category": "bsx.json",
      "detail": "(text) -> any, string?",
      "doc": "Decode a bounded JSON string (<= 256 KiB, depth <= 16) into Lua values; returns nil and a reason on malformed input. Safe, Lua API 4+.",
      "insert": "bsx.json.decode(\"",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "text",
          "type": "string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "any",
          "name": "value",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.save.get",
      "category": "bsx.save",
      "detail": "(key) -> string|number|nil, string?",
      "doc": "Read per-save data; nil alone means absent, nil and a reason means unavailable. Safe, Lua API 3; CoSave and WorldReady must be enabled.",
      "insert": "bsx.save.get(\"",
      "tier": "safe",
      "luaApi": "Lua API 3",
      "status": "preview",
      "statusNote": "Requires opt-in [BSX] CoSave=1 in BSX/bsx.ini (default off) and WORLD_READY.",
      "requires": {
        "uses": [],
        "ini": [
          "[BSX] CoSave=1",
          "[BSX] WorldReady=1"
        ],
        "changes": false,
        "native": false,
        "minApi": 3
      },
      "params": [
        {
          "name": "key",
          "type": "string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "string|number|nil",
          "name": "value",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.save.set",
      "category": "bsx.save",
      "detail": "(key, value) -> boolean?, string?",
      "doc": "Update per-save data in memory; this does not start or guarantee a game save. Safe, Lua API 3.",
      "insert": "bsx.save.set(",
      "tier": "safe",
      "luaApi": "Lua API 3",
      "status": "preview",
      "statusNote": "Requires opt-in [BSX] CoSave=1 in BSX/bsx.ini (default off) and WORLD_READY.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 3
      },
      "params": [
        {
          "name": "key",
          "type": "string",
          "doc": ""
        },
        {
          "name": "value",
          "type": "string|number",
          "doc": "Bounded string or finite number."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": "True, or nil and a reason."
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "handle:off",
      "category": "handle",
      "detail": "() -> boolean",
      "doc": "Cancel this callback, hotkey, timer, bus, audio voice, or tween handle (idempotent). Lua API 4+.",
      "insert": "handle:off()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "cancelled",
          "doc": "True if cancelled by this call; false if already inactive."
        }
      ]
    },
    {
      "name": "handle:stop",
      "category": "handle",
      "detail": "() -> boolean",
      "doc": "Alias for `handle:off()` (useful for `bsx.audio` voice and `bsx.tween` handles). Safe, Lua API 4+.",
      "insert": "handle:stop()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "cancelled",
          "doc": ""
        }
      ]
    },
    {
      "name": "handle:cancel",
      "category": "handle",
      "detail": "() -> boolean",
      "doc": "Alias for `handle:off()` (useful for `bsx.audio` voice and `bsx.tween` handles). Safe, Lua API 4+.",
      "insert": "handle:cancel()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "cancelled",
          "doc": ""
        }
      ]
    },
    {
      "name": "handle:active",
      "category": "handle",
      "detail": "() -> boolean",
      "doc": "Return whether this registration is still active. Lua API 4+.",
      "insert": "handle:active()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "active",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.bus.on",
      "category": "bsx.bus",
      "detail": "(topic, callback) -> BsxHandle",
      "doc": "Subscribe to plain-data messages emitted on topic; runs on FRAME. Lua API 4+.",
      "insert": "bsx.bus.on(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "bus"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "topic",
          "type": "string",
          "doc": "1..64 ASCII characters in A-Z, a-z, 0-9, ., _, :, -."
        },
        {
          "name": "callback",
          "type": "fun(payload: any, topic: string)",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxHandle",
          "name": "handle",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.bus.emit",
      "category": "bsx.bus",
      "detail": "(topic, payload?) -> integer?, string?",
      "doc": "Queue a plain-data message for FRAME delivery to all active subscribers of topic. Lua API 4+.",
      "insert": "bsx.bus.emit(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "bus"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "topic",
          "type": "string",
          "doc": ""
        },
        {
          "name": "payload?",
          "type": "any",
          "doc": "nil, boolean, finite number, string (<=4096B), or plain acyclic tables."
        }
      ],
      "returns": [
        {
          "type": "integer?",
          "name": "subscribers",
          "doc": "Current subscriber count when queued; nil and reason if queue full."
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.bus.provide",
      "category": "bsx.bus",
      "detail": "(name, handler) -> BsxHandle?, string?",
      "doc": "Register a named request provider callable by other scripts on FRAME (an uncaught error in `handler` disables the provider script until reload; use `pcall` inside `handler` for recoverable errors). Lua API 4+.",
      "insert": "bsx.bus.provide(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "bus"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "name",
          "type": "string",
          "doc": "1..64 ASCII characters in A-Z, a-z, 0-9, ., _, :, -."
        },
        {
          "name": "handler",
          "type": "fun(payload: any): any",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxHandle?",
          "name": "handle",
          "doc": "Handle on success; nil and reason on duplicate."
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.bus.call",
      "category": "bsx.bus",
      "detail": "(name, payload?) -> boolean, any",
      "doc": "Invoke a named provider synchronously on FRAME within both scripts' budgets and fault boundaries (`false, reason` if the provider throws, disabling that provider script until reload). Lua API 4+.",
      "insert": "bsx.bus.call(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "bus"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "name",
          "type": "string",
          "doc": ""
        },
        {
          "name": "payload?",
          "type": "any",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "any",
          "name": "result_or_reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.mods.list",
      "category": "bsx.mods",
      "detail": "() -> BsxModInfo[]",
      "doc": "List all currently running (`state == 'on'`) BSX Lua mods and their exported function names. Safe, Lua API 4+.",
      "insert": "bsx.mods.list()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "BsxModInfo[]",
          "name": "mods",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.mods.get",
      "category": "bsx.mods",
      "detail": "(folder) -> string?",
      "doc": "Return a read-only proxy table wrapping a running mod's `bsx.export` functions, or nil and a reason. Safe, Lua API 4+.",
      "insert": "bsx.mods.get(\"",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "folder",
          "type": "string",
          "doc": "Script folder name (e.g. a dependency in `script.json` `\"requires\"`)."
        }
      ],
      "returns": [
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.audio.play",
      "category": "bsx.audio",
      "detail": "(rel_path, opts?) -> BsxHandle?, string?",
      "doc": "Play a PCM WAV file relative to this script's `data/` folder. Returns a stoppable handle on success, or nil and reason. Safe, Lua API 4+.",
      "insert": "bsx.audio.play(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "rel_path",
          "type": "string",
          "doc": "Relative `.wav` path under this script's `data/` folder."
        },
        {
          "name": "opts?",
          "type": "BsxAudioOptions",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxHandle?",
          "name": "handle",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.audio.stop_all",
      "category": "bsx.audio",
      "detail": "() -> boolean",
      "doc": "Stop all active audio voices owned by this script. Safe, Lua API 4+.",
      "insert": "bsx.audio.stop_all()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "stopped",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.audio.master_volume",
      "category": "bsx.audio",
      "detail": "() -> number",
      "doc": "Read the BSX Lua audio master volume (`0.0..1.0`). Safe, Lua API 4+.",
      "insert": "bsx.audio.master_volume()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "volume",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.audio.set_master_volume",
      "category": "bsx.audio",
      "detail": "(volume) -> number",
      "doc": "Set the BSX Lua audio master volume clamped to `0.0..1.0`. Safe, Lua API 4+.",
      "insert": "bsx.audio.set_master_volume(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "volume",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "number",
          "name": "clamped",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.tween.to",
      "category": "bsx.tween",
      "detail": "(from, to, duration_sec, on_update_or_opts, on_done?) -> BsxHandle?, string?",
      "doc": "Animate a number or numeric-field table (`<= 32` keys) over `duration_sec` (`0..3600`). Returns a cancellable handle or nil and reason. Safe, Lua API 4+.",
      "insert": "bsx.tween.to(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "from",
          "type": "number|table",
          "doc": ""
        },
        {
          "name": "to",
          "type": "number|table",
          "doc": ""
        },
        {
          "name": "duration_sec",
          "type": "number",
          "doc": "Finite duration in `0..3600` seconds."
        },
        {
          "name": "on_update_or_opts",
          "type": "fun(value: number|table, progress: number)|BsxTweenOptions",
          "doc": ""
        },
        {
          "name": "on_done?",
          "type": "fun()",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxHandle?",
          "name": "handle",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.tween.cancel_all",
      "category": "bsx.tween",
      "detail": "() -> boolean",
      "doc": "Cancel all active tweens created by this script. Safe, Lua API 4+.",
      "insert": "bsx.tween.cancel_all()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "cleared",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.memory.info",
      "category": "bsx.memory",
      "detail": "() -> BsxMemoryInfo?, string?",
      "doc": "Query current process working set, private bytes, physical RAM availability, foreground focus, and trim cooldown/worker status. Safe, Lua API 7+.",
      "insert": "bsx.memory.info()",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "BsxMemoryInfo?",
          "name": "info",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.memory.trim",
      "category": "bsx.memory",
      "detail": "() -> BsxMemoryTrimResult?, string?",
      "doc": "Queue an asynchronous working-set trim (`SetProcessWorkingSetSize(-1, -1)`) on a host worker thread so `FRAME` never blocks or exceeds the callback time budget, enforcing a process-wide 30 s cooldown across all scripts. Poll `bsx.memory.info().last_trim_seq` / `trim_in_progress` for final after/freed MB. Safe, Lua API 7+.",
      "insert": "bsx.memory.trim()",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "BsxMemoryTrimResult?",
          "name": "result",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.system.info",
      "category": "bsx.system",
      "detail": "() -> BsxSystemInfo",
      "doc": "Query game viewport dimensions, FPS / 1% low / frame-time telemetry, uptime, focus, and display refresh rate. Safe, Lua API 7+.",
      "insert": "bsx.system.info()",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "BsxSystemInfo",
          "name": "info",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.system.copy_text",
      "category": "bsx.system",
      "detail": "(text) -> boolean?, string?",
      "doc": "Copy UTF-8 text (up to 64 KiB, NUL-free) to the Windows clipboard via CF_UNICODETEXT; returns true or nil and a reason. Safe, Lua API 7+.",
      "insert": "bsx.system.copy_text(\"",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "text",
          "type": "string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.system.paste_text",
      "category": "bsx.system",
      "detail": "() -> string?, string?",
      "doc": "Read UTF-8 text (up to 64 KiB) from the Windows clipboard via CF_UNICODETEXT; returns the string or nil and a reason. Safe, Lua API 7+.",
      "insert": "bsx.system.paste_text()",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "string?",
          "name": "text",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.i18n.language",
      "category": "bsx.i18n",
      "detail": "() -> string, BsxLocaleInfo",
      "doc": "Return the active canonical language code (\"ENG\"..\"ARA\") and metadata table. Safe, Lua API 4+.",
      "insert": "bsx.i18n.language()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "string",
          "name": "code",
          "doc": ""
        },
        {
          "type": "BsxLocaleInfo",
          "name": "info",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.i18n.is_rtl",
      "category": "bsx.i18n",
      "detail": "() -> boolean",
      "doc": "Return true when the active language is right-to-left (\"ARA\"). Safe, Lua API 4+.",
      "insert": "bsx.i18n.is_rtl()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "rtl",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.i18n.languages",
      "category": "bsx.i18n",
      "detail": "() -> BsxLanguageEntry[]",
      "doc": "Return all 15 supported Crimson Desert languages with canonical codes, native names, and RTL flags. Safe, Lua API 4+.",
      "insert": "bsx.i18n.languages()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "BsxLanguageEntry[]",
          "name": "languages",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.i18n.load",
      "category": "bsx.i18n",
      "detail": "(dir_or_table?, opts?) -> BsxI18nTranslator",
      "doc": "Load static read-only translation catalogs from `<script>/locales/<CODE>.json` (or an inline table `{ ENG = {...}, ... }`) and return a callable translator handle that auto-reloads on language changes. Safe, Lua API 4+.",
      "insert": "bsx.i18n.load(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "dir_or_table?",
          "type": "string|table<string, table<string, string>>|BsxI18nLoadOptions",
          "doc": ""
        },
        {
          "name": "opts?",
          "type": "BsxI18nLoadOptions",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxI18nTranslator",
          "name": "translator",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.i18n.t",
      "category": "bsx.i18n",
      "detail": "(key, vars_or_fallback?, fallback?) -> string",
      "doc": "Look up a key in this script's most recently loaded i18n catalog with `{name}` substitution and English/key fallback. Safe, Lua API 4+.",
      "insert": "bsx.i18n.t(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "key",
          "type": "string",
          "doc": ""
        },
        {
          "name": "vars_or_fallback?",
          "type": "table<string, string|number|boolean>|string",
          "doc": ""
        },
        {
          "name": "fallback?",
          "type": "string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "string",
          "name": "text",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.i18n.on_change",
      "category": "bsx.i18n",
      "detail": "(callback) -> BsxHandle",
      "doc": "Subscribe to live language changes (equivalent to `bsx.on(\"language_changed\", fn)`). Safe, Lua API 4+.",
      "insert": "bsx.i18n.on_change(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "callback",
          "type": "fun(e: BsxLanguageChangedEvent)",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxHandle",
          "name": "handle",
          "doc": ""
        }
      ]
    },
    {
      "name": ":text",
      "category": "bsx.ui.panel",
      "detail": "(text) -> integer",
      "doc": "Append a text line to the panel and return its widget ID.",
      "insert": ":text(\"text\")",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "text",
          "type": "string",
          "doc": "At most 512 UTF-8 bytes, NUL-free (overflows cleanly past 127 bytes in BSX.Lua.UI/5)."
        }
      ],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":separator",
      "category": "bsx.ui.panel",
      "detail": "() -> integer",
      "doc": "Append a horizontal separator and return its widget ID.",
      "insert": ":separator()",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":button",
      "category": "bsx.ui.panel",
      "detail": "(label, callback) -> integer",
      "doc": "Append a button and return its widget ID; callback runs on FRAME.",
      "insert": ":button(\"text\", function()\n  \nend)",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "label",
          "type": "string",
          "doc": "Nonempty UTF-8 label, at most 127 bytes."
        },
        {
          "name": "callback",
          "type": "fun()",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":checkbox",
      "category": "bsx.ui.panel",
      "detail": "(label, initial, callback) -> integer",
      "doc": "Append a checkbox and return its widget ID; callback receives the new boolean on FRAME.",
      "insert": ":checkbox(\"text\", initial, function()\n  \nend)",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "label",
          "type": "string",
          "doc": "Nonempty UTF-8 label, at most 127 bytes."
        },
        {
          "name": "initial",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "callback",
          "type": "fun(checked: boolean)",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":slider",
      "category": "bsx.ui.panel",
      "detail": "(label, min, max, initial, callback) -> integer",
      "doc": "Append a float slider and return its widget ID; callback receives the new value on FRAME.",
      "insert": ":slider(\"text\", min, max, initial, function()\n  \nend)",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "label",
          "type": "string",
          "doc": "Nonempty UTF-8 label, at most 127 bytes."
        },
        {
          "name": "min",
          "type": "number",
          "doc": ""
        },
        {
          "name": "max",
          "type": "number",
          "doc": "Finite, strictly greater than min."
        },
        {
          "name": "initial",
          "type": "number",
          "doc": ""
        },
        {
          "name": "callback",
          "type": "fun(value: number)",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":set_text",
      "category": "bsx.ui.panel",
      "detail": "(widget_id, text) -> boolean",
      "doc": "Update the label/text of an existing widget on this panel (or overlay text for progress).",
      "insert": ":set_text(widget_id, \"text\")",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "widget_id",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "text",
          "type": "string",
          "doc": "At most 127 UTF-8 bytes, NUL-free."
        }
      ],
      "returns": [
        {
          "type": "boolean",
          "name": "updated",
          "doc": ""
        }
      ]
    },
    {
      "name": ":set_value",
      "category": "bsx.ui.panel",
      "detail": "(widget_id, value) -> boolean",
      "doc": "Update the value of a checkbox (boolean), slider/progress/combo (number), or input_text (string) widget on this panel.",
      "insert": ":set_value(widget_id, value)",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "widget_id",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "value",
          "type": "boolean|number|string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean",
          "name": "updated",
          "doc": ""
        }
      ]
    },
    {
      "name": ":set_items",
      "category": "bsx.ui.panel",
      "detail": "(widget_id, items, selected_index?) -> boolean",
      "doc": "Replace the item list of an existing combo, listbox, or table header widget on this panel and optionally set its 1-based selected index (or 0 to clear listbox selection).",
      "insert": ":set_items(widget_id, items, selected_index)",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "widget_id",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "items",
          "type": "(string|BsxListboxItem)[]",
          "doc": "Combo: 1..64 labels (<= 2048 bytes total). Table: up to column count headers (<= 2048 bytes total). Listbox: 0..2048 labels or `{ label, category }` tables (<= 128 KiB)."
        },
        {
          "name": "selected_index?",
          "type": "integer",
          "doc": "Optional 1-based selected index (or 0 for listbox)."
        }
      ],
      "returns": [
        {
          "type": "boolean",
          "name": "updated",
          "doc": ""
        }
      ]
    },
    {
      "name": ":set_title",
      "category": "bsx.ui.panel",
      "detail": "(title) -> boolean",
      "doc": "Update this panel's displayed title in place without recreating it. Safe, Lua API 4+.",
      "insert": ":set_title(title)",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "title",
          "type": "string",
          "doc": "Nonempty UTF-8 title, at most 127 bytes."
        }
      ],
      "returns": [
        {
          "type": "boolean",
          "name": "updated",
          "doc": ""
        }
      ]
    },
    {
      "name": ":same_line",
      "category": "bsx.ui.panel",
      "detail": "() -> integer",
      "doc": "Keep the next widget on the same horizontal line as the previous widget.",
      "insert": ":same_line()",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":progress",
      "category": "bsx.ui.panel",
      "detail": "(fraction, overlay_text?) -> integer",
      "doc": "Append a progress bar (fraction in 0..1, optional overlay text) and return its widget ID.",
      "insert": ":progress(fraction, \"text\")",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "fraction",
          "type": "number",
          "doc": "Finite number clamped to 0..1."
        },
        {
          "name": "overlay_text?",
          "type": "string",
          "doc": "At most 127 UTF-8 bytes, NUL-free."
        }
      ],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":combo",
      "category": "bsx.ui.panel",
      "detail": "(label, items, initial_index, callback) -> integer",
      "doc": "Append a combo dropdown and return its widget ID; callback receives (index, item) on FRAME.",
      "insert": ":combo(\"text\", items, initial_index, function()\n  \nend)",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "label",
          "type": "string",
          "doc": "Nonempty UTF-8 label, at most 127 bytes."
        },
        {
          "name": "items",
          "type": "string[]",
          "doc": "Nonempty item labels (1..64), total serialized size <= 2048 bytes."
        },
        {
          "name": "initial_index",
          "type": "integer",
          "doc": "1-based selected index."
        },
        {
          "name": "callback",
          "type": "fun(index: integer, item: string)",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":input_text",
      "category": "bsx.ui.panel",
      "detail": "(label, initial_text, callback, opts?) -> integer",
      "doc": "Append a single-line text input submitted on Enter (or on every edit when `opts.live` is true on `BSX.Lua.UI/5+`); callback runs on FRAME.",
      "insert": ":input_text(\"text\", \"text\", opts, function()\n  \nend)",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "label",
          "type": "string",
          "doc": "Nonempty UTF-8 label, at most 127 bytes."
        },
        {
          "name": "initial_text",
          "type": "string",
          "doc": "Initial buffer text, at most 127 UTF-8 bytes, NUL-free."
        },
        {
          "name": "callback",
          "type": "fun(text: string)",
          "doc": ""
        },
        {
          "name": "opts?",
          "type": "boolean|{ live?: boolean }",
          "doc": "When true / `{ live = true }`, invoke callback on live text changes."
        }
      ],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":hotkey",
      "category": "bsx.ui.panel",
      "detail": "(label, current_key, callback?) -> integer",
      "doc": "Append a click-to-capture hotkey picker (`Esc` cancels, `Backspace` clears to `\"\"`) and return its widget ID; optional callback runs on FRAME when changed.",
      "insert": ":hotkey(\"text\", current_key, callback)",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "label",
          "type": "string",
          "doc": "Nonempty UTF-8 label, at most 127 bytes."
        },
        {
          "name": "current_key",
          "type": "string",
          "doc": "Current chord string (e.g. `\"f7\"`, `\"ctrl+shift+h\"`, `\"numpad9\"`, `\"mouse4\"`, `\"pad_a\"` with `Gamepad=1`), at most 63 bytes."
        },
        {
          "name": "callback?",
          "type": "fun(key: string)",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":section",
      "category": "bsx.ui.panel",
      "detail": "(label, default_open?) -> integer",
      "doc": "Start a collapsible section (paired with end_section) and return its widget ID.",
      "insert": ":section(\"text\", default_open)",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "label",
          "type": "string",
          "doc": "Nonempty UTF-8 header label, at most 127 bytes."
        },
        {
          "name": "default_open?",
          "type": "boolean",
          "doc": "Default true."
        }
      ],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":end_section",
      "category": "bsx.ui.panel",
      "detail": "() -> integer",
      "doc": "End the most recent collapsible section on this panel.",
      "insert": ":end_section()",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":color",
      "category": "bsx.ui.panel",
      "detail": "(label, default_color?, callback?) -> integer",
      "doc": "Add an ImGui RGBA color picker widget (`ColorEdit4`) to this panel (BSX.Lua.UI/3+).",
      "insert": ":color(\"text\", default_color, callback)",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "label",
          "type": "string",
          "doc": ""
        },
        {
          "name": "default_color?",
          "type": "BsxColor",
          "doc": ""
        },
        {
          "name": "callback?",
          "type": "fun(color: BsxColorRgba, hex: string)",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":begin_tab_bar",
      "category": "bsx.ui.panel",
      "detail": "(id_label) -> integer",
      "doc": "Begin a tab bar container on this panel (pair with `end_tab_bar`).",
      "insert": ":begin_tab_bar(\"text\")",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "id_label",
          "type": "string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":tab",
      "category": "bsx.ui.panel",
      "detail": "(label) -> integer",
      "doc": "Begin a tab item inside the active tab bar (pair with `end_tab`).",
      "insert": ":tab(\"text\")",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "label",
          "type": "string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":end_tab",
      "category": "bsx.ui.panel",
      "detail": "() -> integer",
      "doc": "End the current tab item.",
      "insert": ":end_tab()",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":end_tab_bar",
      "category": "bsx.ui.panel",
      "detail": "() -> integer",
      "doc": "End the current tab bar.",
      "insert": ":end_tab_bar()",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":begin_child",
      "category": "bsx.ui.panel",
      "detail": "(id_label, height?, border?) -> integer",
      "doc": "Begin a scrollable child region (`BSX.Lua.UI/4`; pair with `end_child`).",
      "insert": ":begin_child(\"text\", height, border)",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "id_label",
          "type": "string",
          "doc": "Nonempty UTF-8 child ID, at most 127 bytes."
        },
        {
          "name": "height?",
          "type": "number",
          "doc": "Height in `0..4096` pixels (0 = auto-fit)."
        },
        {
          "name": "border?",
          "type": "boolean",
          "doc": "Show border around child region (default true)."
        }
      ],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":end_child",
      "category": "bsx.ui.panel",
      "detail": "() -> integer",
      "doc": "End the current child region.",
      "insert": ":end_child()",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":begin_table",
      "category": "bsx.ui.panel",
      "detail": "(id_label, columns, headers?) -> integer",
      "doc": "Begin an ImGui table container with 1..8 columns (`BSX.Lua.UI/4`; pair with `end_table`).",
      "insert": ":begin_table(\"text\", columns, headers)",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "id_label",
          "type": "string",
          "doc": "Nonempty UTF-8 table ID, at most 127 bytes."
        },
        {
          "name": "columns",
          "type": "integer",
          "doc": "Column count `1..8`."
        },
        {
          "name": "headers?",
          "type": "string[]",
          "doc": "Optional column header strings."
        }
      ],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":table_row",
      "category": "bsx.ui.panel",
      "detail": "() -> integer",
      "doc": "Advance to the next row inside the active table (`BSX.Lua.UI/4`).",
      "insert": ":table_row()",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":table_cell",
      "category": "bsx.ui.panel",
      "detail": "(text?) -> integer",
      "doc": "Advance column and render cell text inside the active table (`BSX.Lua.UI/4`).",
      "insert": ":table_cell(\"text\")",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "text?",
          "type": "string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":end_table",
      "category": "bsx.ui.panel",
      "detail": "() -> integer",
      "doc": "End the current table container.",
      "insert": ":end_table()",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":tree",
      "category": "bsx.ui.panel",
      "detail": "(label, default_open?) -> integer",
      "doc": "Begin a collapsible tree node (`BSX.Lua.UI/4`; pair with `end_tree`).",
      "insert": ":tree(\"text\", default_open)",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "label",
          "type": "string",
          "doc": ""
        },
        {
          "name": "default_open?",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":end_tree",
      "category": "bsx.ui.panel",
      "detail": "() -> integer",
      "doc": "End the current tree node.",
      "insert": ":end_tree()",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":drag_float",
      "category": "bsx.ui.panel",
      "detail": "(label, initial, speed_or_cb?, min?, max?, callback?) -> integer",
      "doc": "Add a drag-float numeric widget (`BSX.Lua.UI/4`); callback receives updated float on FRAME.",
      "insert": ":drag_float(\"text\", initial, speed_or_cb, min, max, callback)",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "label",
          "type": "string",
          "doc": ""
        },
        {
          "name": "initial",
          "type": "number",
          "doc": ""
        },
        {
          "name": "speed_or_cb?",
          "type": "number|fun(value: number)",
          "doc": ""
        },
        {
          "name": "min?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "max?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "callback?",
          "type": "fun(value: number)",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":colored_text",
      "category": "bsx.ui.panel",
      "detail": "(text, r_or_color?, g?, b?, a?) -> integer",
      "doc": "Render colored text using RGBA floats/0..255 or a color table/hex (`BSX.Lua.UI/4`).",
      "insert": ":colored_text(\"text\", r_or_color, g, b, a)",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "text",
          "type": "string",
          "doc": ""
        },
        {
          "name": "r_or_color?",
          "type": "number|BsxColor",
          "doc": ""
        },
        {
          "name": "g?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "b?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "a?",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":multiline",
      "category": "bsx.ui.panel",
      "detail": "(label, initial_text, height_or_cb?, callback?) -> integer",
      "doc": "Add a multi-line editable text box (`BSX.Lua.UI/4`); callback receives edited text on FRAME.",
      "insert": ":multiline(\"text\", \"text\", height_or_cb, callback)",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "label",
          "type": "string",
          "doc": ""
        },
        {
          "name": "initial_text",
          "type": "string",
          "doc": ""
        },
        {
          "name": "height_or_cb?",
          "type": "number|fun(text: string)",
          "doc": ""
        },
        {
          "name": "callback?",
          "type": "fun(text: string)",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":tooltip",
      "category": "bsx.ui.panel",
      "detail": "(text) -> integer",
      "doc": "Attach a hover tooltip to the previous widget (`BSX.Lua.UI/4`).",
      "insert": ":tooltip(\"text\")",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "text",
          "type": "string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":listbox",
      "category": "bsx.ui.panel",
      "detail": "(label, items, opts_or_cb?, callback?) -> integer",
      "doc": "Add a high-capacity searchable, category-filtered listbox (`BSX.Lua.UI/5+`; up to 2048 items / 128 KiB); callback receives `(index, label, category)`.",
      "insert": ":listbox(\"text\", items, opts_or_cb, callback)",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "label",
          "type": "string",
          "doc": "Nonempty UTF-8 label, at most 127 bytes."
        },
        {
          "name": "items",
          "type": "(string|BsxListboxItem)[]",
          "doc": "Array of item strings or `{ label, category }` entries."
        },
        {
          "name": "opts_or_cb?",
          "type": "BsxListboxOptions|fun(index: integer, label: string, category?: string)",
          "doc": ""
        },
        {
          "name": "callback?",
          "type": "fun(index: integer, label: string, category?: string)",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":set_next_width",
      "category": "bsx.ui.panel",
      "detail": "(width) -> integer",
      "doc": "Set the ImGui item width for the next widget on this panel (`BSX.Lua.UI/5+`; `-1` fills remaining width).",
      "insert": ":set_next_width(width)",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "width",
          "type": "number",
          "doc": "Pixel width in `-1..2048`."
        }
      ],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":push_color",
      "category": "bsx.ui.panel",
      "detail": "(target, color) -> integer",
      "doc": "Push an ImGui style color override for subsequent widgets on this panel (`BSX.Lua.UI/5+`; auto-unwound at panel end).",
      "insert": ":push_color(target, color)",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "target",
          "type": "BsxUiColorTarget",
          "doc": ""
        },
        {
          "name": "color",
          "type": "BsxColor",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":pop_color",
      "category": "bsx.ui.panel",
      "detail": "(count?) -> integer",
      "doc": "Pop 1..16 pushed ImGui style colors on this panel (`BSX.Lua.UI/5+`).",
      "insert": ":pop_color(count)",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "count?",
          "type": "integer",
          "doc": "Count in `1..16`, default `1`."
        }
      ],
      "returns": [
        {
          "type": "integer",
          "name": "widget_id",
          "doc": ""
        }
      ]
    },
    {
      "name": ":set_theme",
      "category": "bsx.ui.panel",
      "detail": "(theme?) -> boolean",
      "doc": "Configure a per-panel color theme (`BSX.Lua.UI/5+`; nil clears theme; consumes 0 widget slots).",
      "insert": ":set_theme(theme)",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "theme?",
          "type": "BsxPanelTheme",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean",
          "name": "updated",
          "doc": ""
        }
      ]
    },
    {
      "name": ":clear",
      "category": "bsx.ui.panel",
      "detail": "() -> boolean",
      "doc": "Remove all widgets from this panel.",
      "insert": ":clear()",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "cleared",
          "doc": ""
        }
      ]
    },
    {
      "name": ":set_hud",
      "category": "bsx.ui.panel",
      "detail": "(pinned, alpha?, x?, y?) -> boolean",
      "doc": "Configure or toggle pinned mini HUD behavior for this panel (visible even when the main overlay menu is closed).",
      "insert": ":set_hud(pinned, alpha, x, y)",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "pinned",
          "type": "boolean",
          "doc": "True to show as an always-on HUD panel, false for normal menu-only panel."
        },
        {
          "name": "alpha?",
          "type": "number",
          "doc": "Optional background alpha in 0..1."
        },
        {
          "name": "x?",
          "type": "number",
          "doc": "Optional initial/updated screen X coordinate (-1..16384)."
        },
        {
          "name": "y?",
          "type": "number",
          "doc": "Optional initial/updated screen Y coordinate (-1..16384)."
        }
      ],
      "returns": [
        {
          "type": "boolean",
          "name": "updated",
          "doc": ""
        }
      ]
    },
    {
      "name": ":set_solo",
      "category": "bsx.ui.panel",
      "detail": "(solo) -> boolean",
      "doc": "Toggle solo HUD mode for this panel (when true, hides the main BSX overlay window while open so this floating panel has the screen). Promoting a docked panel with `set_solo(true)` also pops it out as a floating HUD panel.",
      "insert": ":set_solo(solo)",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "solo",
          "type": "boolean",
          "doc": "True to enable solo mode, false to show the main BSX window normally."
        }
      ],
      "returns": [
        {
          "type": "boolean",
          "name": "updated",
          "doc": ""
        }
      ]
    },
    {
      "name": ":remove",
      "category": "bsx.ui.panel",
      "detail": "() -> boolean",
      "doc": "Remove this panel from the overlay.",
      "insert": ":remove()",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "removed",
          "doc": ""
        }
      ]
    },
    {
      "name": ":active",
      "category": "bsx.ui.panel",
      "detail": "() -> boolean",
      "doc": "Report whether this panel is still active.",
      "insert": ":active()",
      "tier": "safe",
      "luaApi": "",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "active",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.ui.panel",
      "category": "bsx.ui",
      "detail": "(title) -> BsxUiPanel",
      "doc": "Create a retained script panel visible in the BSX Overlay; returns a panel handle. Lua API 4+.",
      "insert": "bsx.ui.panel(\"",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "title",
          "type": "string",
          "doc": "Nonempty UTF-8 title, at most 127 bytes."
        }
      ],
      "returns": [
        {
          "type": "BsxUiPanel",
          "name": "panel",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.ui.hud",
      "category": "bsx.ui",
      "detail": "(title, opts?) -> BsxUiPanel",
      "doc": "Create a retained HUD panel pinned on screen by default; returns a panel handle. Lua API 4+.",
      "insert": "bsx.ui.hud(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "title",
          "type": "string",
          "doc": "Nonempty UTF-8 title, at most 127 bytes."
        },
        {
          "name": "opts?",
          "type": "BsxHudOptions",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxUiPanel",
          "name": "panel",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.ui.toast",
      "category": "bsx.ui",
      "detail": "(message, opts?)",
      "doc": "Show a fading corner toast notification in BSX Overlay (`\"BSX.Lua.Toast/1\"`). Safe, Lua API 4+.",
      "insert": "bsx.ui.toast(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "message",
          "type": "string",
          "doc": "Nonempty UTF-8 toast text, up to 160 bytes."
        },
        {
          "name": "opts?",
          "type": "BsxToastOptions",
          "doc": ""
        }
      ],
      "returns": []
    },
    {
      "name": "bsx.ui.mouse",
      "category": "bsx.ui",
      "detail": "() -> BsxUiMouseState",
      "doc": "Read overlay-aware cursor coordinates, mouse buttons, modifier keys, hover, and external menu state. Safe, Lua API 4+.",
      "insert": "bsx.ui.mouse()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "BsxUiMouseState",
          "name": "state",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.ui.mcm",
      "category": "bsx.ui",
      "detail": "(title_or_opts, schema?) -> BsxMcmController",
      "doc": "Build a schema-driven Mod Configuration Menu backed by `settings.ini` with localized Reset Defaults / Save INI controls; accepts either `(title_or_opts, schema)` or a builder function `fun(): (string|BsxMcmOptions, BsxMcmItem[])` that auto-rebuilds on `language_changed`. Safe, Lua API 4+.",
      "insert": "bsx.ui.mcm(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "title_or_opts",
          "type": "string|BsxMcmOptions|fun(): (string|BsxMcmOptions, BsxMcmItem[]) Panel title, MCM options table, or live builder function.",
          "doc": ""
        },
        {
          "name": "schema?",
          "type": "BsxMcmItem[] Ordered list of section/control schema descriptors (omitted when passing a builder function).",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxMcmController",
          "name": "",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.draw.clear",
      "category": "bsx.draw",
      "detail": "() -> boolean",
      "doc": "Clear all 2D draw primitives previously submitted by this script; Safe, Lua API 4+.",
      "insert": "bsx.draw.clear()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "ok",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.draw.line",
      "category": "bsx.draw",
      "detail": "(x1, y1, x2, y2, color?, thickness?)",
      "doc": "Draw a 2D line on the foreground overlay canvas (even when the overlay window is closed); Safe, Lua API 4+.",
      "insert": "bsx.draw.line(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "x1",
          "type": "number Start X in viewport pixels.",
          "doc": ""
        },
        {
          "name": "y1",
          "type": "number Start Y in viewport pixels.",
          "doc": ""
        },
        {
          "name": "x2",
          "type": "number End X in viewport pixels.",
          "doc": ""
        },
        {
          "name": "y2",
          "type": "number End Y in viewport pixels.",
          "doc": ""
        },
        {
          "name": "color?",
          "type": "BsxColor `",
          "doc": "RRGGBB`, `#RRGGBBAA`, `{r,g,b,a}`, `{[1]..[4]}`, or packed ABGR uint32 (default white)."
        },
        {
          "name": "thickness?",
          "type": "number Line thickness in `(0, 32]` pixels (default 1).",
          "doc": ""
        }
      ],
      "returns": []
    },
    {
      "name": "bsx.draw.rect",
      "category": "bsx.draw",
      "detail": "(x, y, width, height, color?, filled?, thickness?) -> boolean",
      "doc": "Draw a 2D rectangle on the foreground overlay canvas; Safe, Lua API 4+.",
      "insert": "bsx.draw.rect(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "x",
          "type": "number Top-left X in viewport pixels.",
          "doc": ""
        },
        {
          "name": "y",
          "type": "number Top-left Y in viewport pixels.",
          "doc": ""
        },
        {
          "name": "width",
          "type": "number Width in pixels.",
          "doc": ""
        },
        {
          "name": "height",
          "type": "number Height in pixels.",
          "doc": ""
        },
        {
          "name": "color?",
          "type": "BsxColor `",
          "doc": "RRGGBB`, `#RRGGBBAA`, `{r,g,b,a}`, or packed ABGR uint32 (default white)."
        },
        {
          "name": "filled?",
          "type": "boolean Fill rectangle instead of drawing outline (default false).",
          "doc": ""
        },
        {
          "name": "thickness?",
          "type": "number Outline thickness in `(0, 32]` pixels when `filled` is false (default 1).",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean",
          "name": "queued",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.draw.circle",
      "category": "bsx.draw",
      "detail": "(x, y, radius, color?, filled?, thickness?) -> boolean",
      "doc": "Draw a 2D circle on the foreground overlay canvas; Safe, Lua API 4+.",
      "insert": "bsx.draw.circle(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "x",
          "type": "number Center X in viewport pixels.",
          "doc": ""
        },
        {
          "name": "y",
          "type": "number Center Y in viewport pixels.",
          "doc": ""
        },
        {
          "name": "radius",
          "type": "number Circle radius in `(0, 4096]` pixels.",
          "doc": ""
        },
        {
          "name": "color?",
          "type": "BsxColor `",
          "doc": "RRGGBB`, `#RRGGBBAA`, `{r,g,b,a}`, or packed ABGR uint32 (default white)."
        },
        {
          "name": "filled?",
          "type": "boolean Fill circle instead of drawing outline (default false).",
          "doc": ""
        },
        {
          "name": "thickness?",
          "type": "number Outline thickness in `(0, 32]` pixels when `filled` is false (default 1).",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean",
          "name": "queued",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.draw.text",
      "category": "bsx.draw",
      "detail": "(x, y, text, color?, font_scale?, font?, style?) -> boolean",
      "doc": "Draw 2D screen-space text on the foreground overlay canvas; Safe, Lua API 4+.",
      "insert": "bsx.draw.text(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "x",
          "type": "number Left X in viewport pixels.",
          "doc": ""
        },
        {
          "name": "y",
          "type": "number Top Y in viewport pixels.",
          "doc": ""
        },
        {
          "name": "text",
          "type": "string Text label (at most 127 UTF-8 bytes; control characters sanitized).",
          "doc": ""
        },
        {
          "name": "color?",
          "type": "BsxColor `",
          "doc": "RRGGBB`, `#RRGGBBAA`, `{r,g,b,a}`, or packed ABGR uint32 (default white)."
        },
        {
          "name": "font_scale?",
          "type": "number Optional font scale multiplier in `[0.5, 4.0]` (default 1.0, requires `BSX.Lua.Draw/2`).",
          "doc": ""
        },
        {
          "name": "font?",
          "type": "BsxDrawFont Optional font family (`\"default\"`, `\"sans\"`, `\"bold\"`, `\"impact\"`, `\"serif\"`, `\"mono\"`, `\"condensed\"`, `\"black\"`, `\"fantasy\"`, `\"cinematic\"`, `\"gothic\"`, `\"tactical\"`, `\"display\"`, `\"medieval\"`, `\"wide\"`, `\"clean\"`, `\"custom\"`, requires `BSX.Lua.Draw/4`).",
          "doc": ""
        },
        {
          "name": "style?",
          "type": "BsxDrawTextStyle Optional text outline style (`\"none\"`, `\"shadow\"`, `\"outline\"`, `\"heavy\"`, requires `BSX.Lua.Draw/4`).",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean",
          "name": "queued",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.draw.world_label",
      "category": "bsx.draw",
      "detail": "(x, y, z, text, color?, font_scale?, font?, style?) -> boolean",
      "doc": "Project a 3D world position via the active camera and draw a 2D label if visible and on screen; Safe, Lua API 4+.",
      "insert": "bsx.draw.world_label(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "x",
          "type": "number World X coordinate.",
          "doc": ""
        },
        {
          "name": "y",
          "type": "number World Y coordinate.",
          "doc": ""
        },
        {
          "name": "z",
          "type": "number World Z coordinate.",
          "doc": ""
        },
        {
          "name": "text",
          "type": "string Text label (at most 127 UTF-8 bytes).",
          "doc": ""
        },
        {
          "name": "color?",
          "type": "BsxColor `",
          "doc": "RRGGBB`, `#RRGGBBAA`, `{r,g,b,a}`, or packed ABGR uint32 (default white)."
        },
        {
          "name": "font_scale?",
          "type": "number Optional font scale multiplier in `[0.5, 4.0]` (default 1.0, requires `BSX.Lua.Draw/2`).",
          "doc": ""
        },
        {
          "name": "font?",
          "type": "BsxDrawFont Optional font family (`\"default\"`, `\"sans\"`, `\"bold\"`, `\"impact\"`, `\"serif\"`, `\"mono\"`, `\"condensed\"`, `\"black\"`, `\"fantasy\"`, `\"cinematic\"`, `\"gothic\"`, `\"tactical\"`, `\"display\"`, `\"medieval\"`, `\"wide\"`, `\"clean\"`, `\"custom\"`, requires `BSX.Lua.Draw/4`).",
          "doc": ""
        },
        {
          "name": "style?",
          "type": "BsxDrawTextStyle Optional text outline style (`\"none\"`, `\"shadow\"`, `\"outline\"`, `\"heavy\"`, requires `BSX.Lua.Draw/4`).",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean",
          "name": "drawn",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.draw.measure_text",
      "category": "bsx.draw",
      "detail": "(text, font_scale?, font?)",
      "doc": "Estimate screen-space pixel width and height of a label for a font slot and scale (`BSX.Lua.Draw/4`); Safe, Lua API 4+.",
      "insert": "bsx.draw.measure_text(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "text",
          "type": "string Text label (at most 127 UTF-8 bytes).",
          "doc": ""
        },
        {
          "name": "font_scale?",
          "type": "number Optional font scale multiplier in `[0.5, 4.0]` (default 1.0).",
          "doc": ""
        },
        {
          "name": "font?",
          "type": "BsxDrawFont Optional font family (`\"default\"`, `\"sans\"`, `\"bold\"`, `\"impact\"`, `\"serif\"`, `\"mono\"`, `\"condensed\"`, `\"black\"`, `\"fantasy\"`, `\"cinematic\"`, `\"gothic\"`, `\"tactical\"`, `\"display\"`, `\"medieval\"`, `\"wide\"`, `\"clean\"`, `\"custom\"`).",
          "doc": ""
        }
      ],
      "returns": []
    },
    {
      "name": "bsx.draw.world_line",
      "category": "bsx.draw",
      "detail": "(x1, y1, z1, x2, y2, z2, color?, thickness?) -> boolean",
      "doc": "Project a 3D world segment with near-plane clipping and draw a 2D foreground line; Safe, Lua API 4+.",
      "insert": "bsx.draw.world_line(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "x1",
          "type": "number Start world X.",
          "doc": ""
        },
        {
          "name": "y1",
          "type": "number Start world Y.",
          "doc": ""
        },
        {
          "name": "z1",
          "type": "number Start world Z.",
          "doc": ""
        },
        {
          "name": "x2",
          "type": "number End world X.",
          "doc": ""
        },
        {
          "name": "y2",
          "type": "number End world Y.",
          "doc": ""
        },
        {
          "name": "z2",
          "type": "number End world Z.",
          "doc": ""
        },
        {
          "name": "color?",
          "type": "BsxColor",
          "doc": ""
        },
        {
          "name": "thickness?",
          "type": "number Line thickness in `(0, 32]` pixels (default 1.5).",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean",
          "name": "drawn",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.draw.world_circle",
      "category": "bsx.draw",
      "detail": "(x, y, z, radius_m, color?, filled?, thickness?, segments?) -> boolean",
      "doc": "Project a horizontal XZ ring centered at `(x, y, z)` into 2D foreground line segments or a filled triangle fan; Safe, Lua API 4+.",
      "insert": "bsx.draw.world_circle(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "x",
          "type": "number Center world X.",
          "doc": ""
        },
        {
          "name": "y",
          "type": "number Center world Y.",
          "doc": ""
        },
        {
          "name": "z",
          "type": "number Center world Z.",
          "doc": ""
        },
        {
          "name": "radius_m",
          "type": "number World radius in `[0.05, 200.0]` meters.",
          "doc": ""
        },
        {
          "name": "color?",
          "type": "BsxColor",
          "doc": ""
        },
        {
          "name": "filled?",
          "type": "boolean Fill projected ring with triangles instead of outline lines (default false).",
          "doc": ""
        },
        {
          "name": "thickness?",
          "type": "number Outline line thickness in `(0, 32]` (default 1.5).",
          "doc": ""
        },
        {
          "name": "segments?",
          "type": "integer Segment count in `8..48` (default 24).",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean",
          "name": "drawn",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.draw.world_sphere",
      "category": "bsx.draw",
      "detail": "(x, y, z, radius_m, color?, filled?, glow?) -> boolean",
      "doc": "Project a 3D world sphere at `(x, y, z)` scaled by perspective depth with optional outer glow halos; Safe, Lua API 4+.",
      "insert": "bsx.draw.world_sphere(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "x",
          "type": "number Center world X.",
          "doc": ""
        },
        {
          "name": "y",
          "type": "number Center world Y.",
          "doc": ""
        },
        {
          "name": "z",
          "type": "number Center world Z.",
          "doc": ""
        },
        {
          "name": "radius_m",
          "type": "number Sphere radius in `[0.02, 100.0]` meters.",
          "doc": ""
        },
        {
          "name": "color?",
          "type": "BsxColor",
          "doc": ""
        },
        {
          "name": "filled?",
          "type": "boolean Fill core circle (default true).",
          "doc": ""
        },
        {
          "name": "glow?",
          "type": "boolean Emit concentric translucent halo rings and bright hot core (default false).",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean",
          "name": "drawn",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.draw.triangle",
      "category": "bsx.draw",
      "detail": "(x1, y1, x2, y2, x3, y3, color?, filled?, thickness?) -> boolean",
      "doc": "Draw a 2D triangle outline or filled triangle (`BSX.Lua.Draw/3`); Safe, Lua API 4+.",
      "insert": "bsx.draw.triangle(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "x1",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y1",
          "type": "number",
          "doc": ""
        },
        {
          "name": "x2",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y2",
          "type": "number",
          "doc": ""
        },
        {
          "name": "x3",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y3",
          "type": "number",
          "doc": ""
        },
        {
          "name": "color?",
          "type": "BsxColor",
          "doc": ""
        },
        {
          "name": "filled?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "thickness?",
          "type": "number",
          "doc": "Outline thickness in `(0, 32]`."
        }
      ],
      "returns": [
        {
          "type": "boolean",
          "name": "queued",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.draw.image",
      "category": "bsx.draw",
      "detail": "(rel_path, x, y, width, height, tint?) -> boolean, string?",
      "doc": "Draw an RGBA/PNG/JPEG texture loaded from this script's `data/` folder (`BSX.Lua.Draw/3` + `BSX.Lua.Textures/1`); Safe, Lua API 4+.",
      "insert": "bsx.draw.image(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "ui"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "rel_path",
          "type": "string",
          "doc": "Relative image path under this script's `data/` folder."
        },
        {
          "name": "x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "width",
          "type": "number",
          "doc": "Positive width in pixels."
        },
        {
          "name": "height",
          "type": "number",
          "doc": "Positive height in pixels."
        },
        {
          "name": "tint?",
          "type": "BsxColor",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean",
          "name": "queued",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.on",
      "category": "bsx",
      "detail": "(event, callback) -> BsxHandle?",
      "doc": "Subscribe to copied FRAME-delivered events; unknown or unavailable events raise an error. Safe, Lua API 1+. world_ready/key/combat need native BSX API 3 and host opt-ins; stat_change and the *_after events also need Lua API 3; combat_damage and weapon_draw need Lua API 7+ (weapon_draw also auto-subscribes SnapshotProvider=1). Returns a handle on Lua API 4+.",
      "insert": "bsx.on(\"world_ready\", function(e)\n  \nend)",
      "tier": "safe",
      "luaApi": "Lua API 1+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "snapshots"
        ],
        "ini": [
          "[Lua] SnapshotProvider=1"
        ],
        "changes": false,
        "native": false,
        "minApi": 1
      },
      "params": [
        {
          "name": "event",
          "type": "BsxEventName",
          "doc": ""
        },
        {
          "name": "callback",
          "type": "fun(e: any)",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxHandle?",
          "name": "handle",
          "doc": "Returned on Lua API 4+; nothing on API 1..3."
        }
      ]
    },
    {
      "name": "bsx.export",
      "category": "bsx",
      "detail": "(name, fn) -> BsxHandle?, string?",
      "doc": "Export a plain-data Lua function so other `bsx.mods.get(folder)` scripts can call it across states; automatically removed on stop/reload. Safe, Lua API 4+.",
      "insert": "bsx.export(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "name",
          "type": "string",
          "doc": "1..64 characters (`A-Z a-z 0-9 . _ : -`)."
        },
        {
          "name": "fn",
          "type": "function",
          "doc": "Invoked on game thread with up to 4 plain-data arguments; returns up to 4 plain-data values."
        }
      ],
      "returns": [
        {
          "type": "BsxHandle?",
          "name": "handle",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.hotkey",
      "category": "bsx",
      "detail": "(chord, callback) -> BsxHandle?",
      "doc": "Register an exact-modifier non-repeat shortcut; invalid or unavailable registrations raise an error. Safe, Lua API 1+, native BSX API 3 and Keys=1. Returns a handle on Lua API 4+.",
      "insert": "bsx.hotkey(\"ctrl+f6\", function()\n  \nend)",
      "tier": "safe",
      "luaApi": "Lua API 1+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [
          "[BSX] Keys=1"
        ],
        "changes": false,
        "native": false,
        "minApi": 1
      },
      "params": [
        {
          "name": "chord",
          "type": "string",
          "doc": "Case-insensitive chord: optional `ctrl`/`control`, `shift`, `alt`, `win` modifiers + `a..z`, `0..9`, `f1..f24`, `num0..num9`/`numpad0..numpad9`, `insert`/`ins`, `delete`/`del`, `home`, `end`, `pageup`/`pgup`, `pagedown`/`pgdn`, `enter`/`return`, `space`, `tab`, `backspace`, `esc`, `minus`, `equal`, `lbracket`, `rbracket`, `backslash`, `grave`/`tilde`, `divide`, `mouse3..mouse5`; or unmodified gamepad buttons `pad_a`/`pad_b`/`pad_x`/`pad_y`/`pad_lb`/`pad_rb`/`pad_lt`/`pad_rt`/`pad_view`/`pad_menu`/`pad_l3`/`pad_r3`/`pad_up`/`pad_down`/`pad_left`/`pad_right`/`pad_rstick_*` (requires `[BSX] Gamepad=1`)."
        },
        {
          "name": "callback",
          "type": "fun(e: BsxKeyEvent)",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxHandle?",
          "name": "handle",
          "doc": "Returned on Lua API 4+; nothing on API 1..3."
        }
      ]
    },
    {
      "name": "bsx.after",
      "category": "bsx",
      "detail": "(ms, callback) -> BsxHandle?",
      "doc": "Schedule a callback on a later FRAME, never earlier than the next FRAME after queuing. Safe, Lua API 1+. Returns a handle on Lua API 4+.",
      "insert": "bsx.after(1000, function()\n  \nend)",
      "tier": "safe",
      "luaApi": "Lua API 1+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 1
      },
      "params": [
        {
          "name": "ms",
          "type": "integer",
          "doc": "0..86400000."
        },
        {
          "name": "callback",
          "type": "fun()",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxHandle?",
          "name": "handle",
          "doc": "Returned on Lua API 4+; nothing on API 1..3."
        }
      ]
    },
    {
      "name": "bsx.every",
      "category": "bsx",
      "detail": "(ms, callback) -> BsxHandle",
      "doc": "Schedule a repeating callback every `ms` milliseconds (`16..86400000`) on `FRAME` until cancelled with `handle:off()` or script reload. Safe, Lua API 7+.",
      "insert": "bsx.every(1000, function()\n  \nend)",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "ms",
          "type": "integer",
          "doc": "Interval in `16..86400000` milliseconds."
        },
        {
          "name": "callback",
          "type": "fun()",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxHandle",
          "name": "handle",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.off",
      "category": "bsx",
      "detail": "(handle) -> boolean",
      "doc": "Cancel a callback, hotkey, timer, or bus registration handle (equivalent to handle:off()). Safe, Lua API 4+.",
      "insert": "bsx.off(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "handle",
          "type": "BsxHandle",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean",
          "name": "cancelled",
          "doc": ""
        }
      ]
    },
    {
      "name": "bsx.log",
      "category": "bsx",
      "detail": "(text) -> boolean",
      "doc": "Write a prefixed log line; excess messages return false. Safe, Lua API 1+.",
      "insert": "bsx.log(\"",
      "tier": "safe",
      "luaApi": "Lua API 1+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 1
      },
      "params": [
        {
          "name": "text",
          "type": "string",
          "doc": "At most 1024 bytes."
        }
      ],
      "returns": [
        {
          "type": "boolean",
          "name": "logged",
          "doc": ""
        }
      ]
    },
    {
      "name": "cdal.address",
      "category": "cdal",
      "detail": "(name) -> BsxAddress?, string?",
      "doc": "Look up an address declared in `needs_ids` (or expanded from manifest `\"uses\"` bundles), or nil and a reason. Safe, Lua API 1+; native returns lightuserdata.",
      "insert": "cdal.address(\"",
      "tier": "safe",
      "luaApi": "Lua API 1+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 1
      },
      "params": [
        {
          "name": "name",
          "type": "CdalIdName",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxAddress?",
          "name": "address",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "cdal.status",
      "category": "cdal",
      "detail": "(name) -> string?, string?",
      "doc": "Read the status of an ID in `needs_ids` (or expanded from manifest `\"uses\"` bundles), or nil and a reason if it was not declared. Safe, Lua API 1+.",
      "insert": "cdal.status(\"",
      "tier": "safe",
      "luaApi": "Lua API 1+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 1
      },
      "params": [
        {
          "name": "name",
          "type": "CdalIdName",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "string?",
          "name": "status",
          "doc": "Verified/resolved/scanned or an availability reason."
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "cdal.value",
      "category": "cdal",
      "detail": "(name) -> integer?, string?",
      "doc": "Read a declared offset ID's numeric value (`needs_ids` or `\"uses\"`), or nil and a reason. Safe, Lua API 2+.",
      "insert": "cdal.value(\"",
      "tier": "safe",
      "luaApi": "Lua API 2+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 2
      },
      "params": [
        {
          "name": "name",
          "type": "CdalIdName",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "integer?",
          "name": "value",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "cdal.pack",
      "category": "cdal",
      "detail": "(path) -> CdalPack?, string?",
      "doc": "Open the read-only snapshot of a manifest-declared site pack, or nil and a reason. Safe, Lua API 1+.",
      "insert": "cdal.pack(\"",
      "tier": "safe",
      "luaApi": "Lua API 1+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 1
      },
      "params": [
        {
          "name": "path",
          "type": "string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "CdalPack?",
          "name": "pack",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "cdal.patch",
      "category": "cdal",
      "detail": "(name, bytes) -> boolean?, string?",
      "doc": "Install a CDAL-managed byte patch at a declared ID, or nil and a reason. Native Lua API 3 only.",
      "insert": "cdal.patch(",
      "tier": "native",
      "luaApi": "Lua API 3 only",
      "status": "preview",
      "statusNote": "Native tier (full trust): requires separate [Native] approval and exact byte checks where applicable.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": true,
        "minApi": 3
      },
      "params": [
        {
          "name": "name",
          "type": "CdalIdName",
          "doc": ""
        },
        {
          "name": "bytes",
          "type": "string",
          "doc": "Binary string of 1..4096 bytes."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "cdal.rule",
      "category": "cdal",
      "detail": "(name, spec) -> CdalRule?, string?",
      "doc": "Install a declarative shared-hook rule at a declared ID, or nil and a reason. Native Lua API 3; at most 32 per script.",
      "insert": "cdal.rule(",
      "tier": "native",
      "luaApi": "Lua API 3",
      "status": "preview",
      "statusNote": "Native tier (full trust): requires separate [Native] approval and exact byte checks where applicable.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": true,
        "minApi": 3
      },
      "params": [
        {
          "name": "name",
          "type": "CdalIdName",
          "doc": ""
        },
        {
          "name": "spec",
          "type": "CdalRuleSpec",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "CdalRule?",
          "name": "rule",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "cdal.tick",
      "category": "cdal",
      "detail": "(unit?) -> number?, string?",
      "doc": "The rules' clock now: `tick` milliseconds, or `tick_us` microseconds with 'us'. Real time, also while cdal.clock_rate is changed. Native Lua API 3.",
      "insert": "cdal.tick(",
      "tier": "native",
      "luaApi": "Lua API 3",
      "status": "preview",
      "statusNote": "Native tier (full trust): requires separate [Native] approval and exact byte checks where applicable.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": true,
        "minApi": 3
      },
      "params": [
        {
          "name": "unit?",
          "type": "'ms'|'us'",
          "doc": "Default 'ms'."
        }
      ],
      "returns": [
        {
          "type": "number?",
          "name": "now",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "cdal.cell",
      "category": "cdal",
      "detail": "(index, type?) -> number?, string?",
      "doc": "Read one of the script's rule cells ($0..$15). Native Lua API 3.",
      "insert": "cdal.cell(",
      "tier": "native",
      "luaApi": "Lua API 3",
      "status": "preview",
      "statusNote": "Native tier (full trust): requires separate [Native] approval and exact byte checks where applicable.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": true,
        "minApi": 3
      },
      "params": [
        {
          "name": "index",
          "type": "integer",
          "doc": "0 to 15."
        },
        {
          "name": "type?",
          "type": "'i64'|'u64'|'i32'|'u32'|'i16'|'u16'|'i8'|'u8'|'f64'|'f32'",
          "doc": "Default i64."
        }
      ],
      "returns": [
        {
          "type": "number?",
          "name": "value",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "cdal.set_cell",
      "category": "cdal",
      "detail": "(index, value, type?) -> boolean?, string?",
      "doc": "Write one of the script's rule cells ($0..$15); rules see it on their next call. Native Lua API 3.",
      "insert": "cdal.set_cell(",
      "tier": "native",
      "luaApi": "Lua API 3",
      "status": "preview",
      "statusNote": "Native tier (full trust): requires separate [Native] approval and exact byte checks where applicable.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": true,
        "minApi": 3
      },
      "params": [
        {
          "name": "index",
          "type": "integer",
          "doc": "0 to 15."
        },
        {
          "name": "value",
          "type": "BsxRuleValue",
          "doc": ""
        },
        {
          "name": "type?",
          "type": "'i64'|'u64'|'i32'|'u32'|'i16'|'u16'|'i8'|'u8'|'f64'|'f32'",
          "doc": "Default i64."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "cdal.table_keep",
      "category": "cdal",
      "detail": "(t, keep) -> boolean?, string?",
      "doc": "Keep keyed table #t's rows: with keep = true a new key is refused when all 64 rows are taken, instead of replacing the least recently used row. Native Lua API 3.",
      "insert": "cdal.table_keep(",
      "tier": "native",
      "luaApi": "Lua API 3",
      "status": "preview",
      "statusNote": "Native tier (full trust): requires separate [Native] approval and exact byte checks where applicable.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": true,
        "minApi": 3
      },
      "params": [
        {
          "name": "t",
          "type": "integer",
          "doc": "0 to 3."
        },
        {
          "name": "keep",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "cdal.table_rows",
      "category": "cdal",
      "detail": "(t, n) -> boolean?, string?",
      "doc": "Use only n rows of keyed table #t (1 to 64), so it replaces its least recently used row once n keys are in it. Only before any rule has used the table. Native Lua API 3.",
      "insert": "cdal.table_rows(",
      "tier": "native",
      "luaApi": "Lua API 3",
      "status": "preview",
      "statusNote": "Native tier (full trust): requires separate [Native] approval and exact byte checks where applicable.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": true,
        "minApi": 3
      },
      "params": [
        {
          "name": "t",
          "type": "integer",
          "doc": "0 to 3."
        },
        {
          "name": "n",
          "type": "integer",
          "doc": "1 to 64."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "cdal.clock_rate",
      "category": "cdal",
      "detail": "(factor?) -> boolean|number?, string?",
      "doc": "Make the game's own clock reads (QueryPerformanceCounter, GetTickCount64, GetTickCount and timeGetTime called from CrimsonDesert.exe) run `factor` times as fast, rebased so they never jump. One script owns the rate at a time; it returns to 1 when that script stops. Without an argument, returns the factor in force. Native Lua API 3; not tested in game.",
      "insert": "cdal.clock_rate(",
      "tier": "native",
      "luaApi": "Lua API 3",
      "status": "preview",
      "statusNote": "Native tier (full trust): requires separate [Native] approval and exact byte checks where applicable.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": true,
        "minApi": 3
      },
      "params": [
        {
          "name": "factor?",
          "type": "number",
          "doc": "0.1 to 100."
        }
      ],
      "returns": [
        {
          "type": "boolean|number?",
          "name": "ok_or_factor",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.player",
      "category": "game",
      "detail": "() -> integer?, string?",
      "doc": "Read the controlled actor's numeric address, or nil and a reason. Safe, Lua API 2+.",
      "insert": "game.player()",
      "tier": "safe",
      "luaApi": "Lua API 2+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "player"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 2
      },
      "params": [],
      "returns": [
        {
          "type": "integer?",
          "name": "actor",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.equipment.equip",
      "category": "game.equipment",
      "detail": "(bucket, index, slot_tag?) -> boolean?, string?",
      "doc": "Queue equipping an inventory item on FieldTime::Tick via ActorEquipment::RequestEquipItem (`[Lua] ServerCommands=1`). Changes approval, Lua API 3+; absent from console.",
      "insert": "game.equipment.equip(",
      "tier": "changes",
      "luaApi": "Lua API 3+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "player",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 3
      },
      "params": [
        {
          "name": "bucket",
          "type": "integer",
          "doc": "External bucket tag 0..65534."
        },
        {
          "name": "index",
          "type": "integer",
          "doc": "Zero-based inventory index 0..32767."
        },
        {
          "name": "slot_tag?",
          "type": "integer",
          "doc": "Actor-relative slot tag 0..65534, or nil for automatic slot selection (`0xFFFF`)."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.equipment.unequip",
      "category": "game.equipment",
      "detail": "(slot_tag) -> boolean?, string?",
      "doc": "Queue unequipping a slot on FieldTime::Tick via ClientEquipment::Unequip (`[Lua] ServerCommands=1`). Changes approval, Lua API 3+; absent from console.",
      "insert": "game.equipment.unequip(",
      "tier": "changes",
      "luaApi": "Lua API 3+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "player",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 3
      },
      "params": [
        {
          "name": "slot_tag",
          "type": "integer",
          "doc": "Actor-relative slot tag 0..65534."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.actors",
      "category": "game",
      "detail": "(max?) -> BsxActorList?, string?",
      "doc": "Refuses by default; with [Lua] SnapshotProvider=1 and WORLD_READY, returns copied actor snapshots. Safe, Lua API 3+.",
      "insert": "game.actors(",
      "tier": "safe",
      "luaApi": "Lua API 3+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "snapshots"
        ],
        "ini": [
          "[Lua] SnapshotProvider=1"
        ],
        "changes": false,
        "native": false,
        "minApi": 3
      },
      "params": [
        {
          "name": "max?",
          "type": "integer",
          "doc": "Defaults to 64; 1..256 (host captures up to 128)."
        }
      ],
      "returns": [
        {
          "type": "BsxActorList?",
          "name": "actors",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.position",
      "category": "game",
      "detail": "(actor) -> BsxPosition?, string?",
      "doc": "Refuses by default; with [Lua] SnapshotProvider=1 and WORLD_READY, returns {x, y, z} for a captured actor. Safe, Lua API 3+.",
      "insert": "game.position(",
      "tier": "safe",
      "luaApi": "Lua API 3+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "snapshots",
          "positions"
        ],
        "ini": [
          "[Lua] SnapshotProvider=1"
        ],
        "changes": false,
        "native": false,
        "minApi": 3
      },
      "params": [
        {
          "name": "actor",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxPosition?",
          "name": "position",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.player_position",
      "category": "game",
      "detail": "() -> BsxPosition?, string?",
      "doc": "Copy the focused character's world XYZ with SnapshotProvider=1 after WORLD_READY, or nil and a reason. Safe, Lua API 3.",
      "insert": "game.player_position()",
      "tier": "safe",
      "luaApi": "Lua API 3",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "snapshots",
          "positions"
        ],
        "ini": [
          "[Lua] SnapshotProvider=1"
        ],
        "changes": false,
        "native": false,
        "minApi": 3
      },
      "params": [],
      "returns": [
        {
          "type": "BsxPosition?",
          "name": "position",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.camera_position",
      "category": "game",
      "detail": "() -> BsxPosition?, string?",
      "doc": "Copy the active camera's cached XYZ observation, or nil and a reason. Safe, Lua API 3.",
      "insert": "game.camera_position()",
      "tier": "safe",
      "luaApi": "Lua API 3",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "positions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 3
      },
      "params": [],
      "returns": [
        {
          "type": "BsxPosition?",
          "name": "position",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.player_state",
      "category": "game",
      "detail": "() -> BsxPlayerState?, string?",
      "doc": "With [Lua] SnapshotProvider=1 and WORLD_READY, returns verified state for the focused character. Safe, Lua API 3+.",
      "insert": "game.player_state()",
      "tier": "safe",
      "luaApi": "Lua API 3+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "snapshots",
          "world"
        ],
        "ini": [
          "[Lua] SnapshotProvider=1"
        ],
        "changes": false,
        "native": false,
        "minApi": 3
      },
      "params": [],
      "returns": [
        {
          "type": "BsxPlayerState?",
          "name": "state",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.focused_player",
      "category": "game",
      "detail": "() -> BsxFocusedPlayer?, string?",
      "doc": "With [Lua] SnapshotProvider=1 and WORLD_READY, returns one validated observation of the focused character currently controlled by the local user (transient key, character row, optional names, and world position), or nil and a reason. Safe, Lua API 3+.",
      "insert": "game.focused_player()",
      "tier": "safe",
      "luaApi": "Lua API 3+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "snapshots"
        ],
        "ini": [
          "[Lua] SnapshotProvider=1"
        ],
        "changes": false,
        "native": false,
        "minApi": 3
      },
      "params": [],
      "returns": [
        {
          "type": "BsxFocusedPlayer?",
          "name": "focused",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.item_name",
      "category": "game",
      "detail": "(row) -> string?, string?",
      "doc": "Copy an already cached item's internal name, or nil and a reason. Safe, Lua API 3.",
      "insert": "game.item_name(",
      "tier": "safe",
      "luaApi": "Lua API 3",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 3
      },
      "params": [
        {
          "name": "row",
          "type": "integer",
          "doc": "Cache ordinal 0..65534."
        }
      ],
      "returns": [
        {
          "type": "string?",
          "name": "name",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.item_display_name",
      "category": "game",
      "detail": "(row) -> string?, string?",
      "doc": "Copy an already cached item's localized display name (requires `ItemInfo::DisplayName` and `Localization::sTextPoolManager` in `needs_ids`), or nil and a reason. Safe, Lua API 3.",
      "insert": "game.item_display_name(",
      "tier": "safe",
      "luaApi": "Lua API 3",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 3
      },
      "params": [
        {
          "name": "row",
          "type": "integer",
          "doc": "Cache ordinal 0..65534."
        }
      ],
      "returns": [
        {
          "type": "string?",
          "name": "display_name",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.item_info",
      "category": "game",
      "detail": "(row) -> BsxItemInfo?, string?",
      "doc": "Copy an already cached item's definition fields (includes `display_name` when `ItemInfo::DisplayName` and `Localization::sTextPoolManager` are declared, plus `ItemInfo::MaxStackCount`, `ItemInfo::MaxDurability`, `ItemInfo::CategoryRow`, `ItemInfo::ItemType`), or nil and a reason. Safe, Lua API 3.",
      "insert": "game.item_info(",
      "tier": "safe",
      "luaApi": "Lua API 3",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 3
      },
      "params": [
        {
          "name": "row",
          "type": "integer",
          "doc": "Cache ordinal 0..65534."
        }
      ],
      "returns": [
        {
          "type": "BsxItemInfo?",
          "name": "item",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.items.find",
      "category": "game.items",
      "detail": "(substring, limit?, cursor?, ignore_case?) -> BsxDefinitionEntry[]?, integer|string|nil",
      "doc": "Page through cached item definitions whose internal or localized display name contains `substring`. Safe, Lua API 3. Each call inspects at most 8 cache slots within a cooperative time slice; loop on `next_cursor` or use `game.items.search` for full scans. Unloaded rows are not evidence that a definition is absent.",
      "insert": "game.items.find(",
      "tier": "safe",
      "luaApi": "Lua API 3",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 3
      },
      "params": [
        {
          "name": "substring",
          "type": "string",
          "doc": "Plain substring of the internal name, at most 256 bytes, no NUL."
        },
        {
          "name": "limit?",
          "type": "integer",
          "doc": "Matches to return, 1..8, default 8."
        },
        {
          "name": "cursor?",
          "type": "integer",
          "doc": "Row to start at, 0..65535, default 0."
        },
        {
          "name": "ignore_case?",
          "type": "boolean",
          "doc": "When true, match substring case-insensitively (ASCII); default false."
        }
      ],
      "returns": [
        {
          "type": "BsxDefinitionEntry[]?",
          "name": "page",
          "doc": "Copied records; nil on refusal."
        },
        {
          "type": "integer|string|nil",
          "name": "next",
          "doc": "Next cursor, nil at the end; the reason when page is nil."
        }
      ]
    },
    {
      "name": "game.items.search",
      "category": "game.items",
      "detail": "(query?, limit?, cursor?, opts?) -> table[]?, integer|string|nil",
      "doc": "Page through cached item definitions using the bounded fast `search_table` path (up to 100 hits/call) with optional category/type filtering. Safe, Lua API 4+.",
      "insert": "game.items.search(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "query?",
          "type": "string",
          "doc": "Substring / numeric row or key filter, default `\"\"`."
        },
        {
          "name": "limit?",
          "type": "integer",
          "doc": "Max hits `1..100`, default `50`."
        },
        {
          "name": "cursor?",
          "type": "integer",
          "doc": "Row to resume at `0..65535`, default `0`."
        },
        {
          "name": "opts?",
          "type": "BsxItemSearchOptions",
          "doc": "Optional `{ category_row, item_type }` filters."
        }
      ],
      "returns": [
        {
          "type": "table[]?",
          "name": "hits",
          "doc": "Rows with `row`, `key`, `name`, optional `display_name`, `category_row`, `item_type`, `max_stack`, `max_durability`, `dyeable`."
        },
        {
          "type": "integer|string|nil",
          "name": "next",
          "doc": "Next cursor or nil at end; reason on nil hits."
        }
      ]
    },
    {
      "name": "game.items.info",
      "category": "game.items",
      "detail": "(row) -> BsxItemInfo?, string?",
      "doc": "Alias of `game.item_info(row)` under `game.items`; includes `cooldown_ms`. Safe, Lua API 6+.",
      "insert": "game.items.info(",
      "tier": "safe",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 6
      },
      "params": [
        {
          "name": "row",
          "type": "integer",
          "doc": "Cache ordinal 0..65534."
        }
      ],
      "returns": [
        {
          "type": "BsxItemInfo?",
          "name": "item",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.categories.find",
      "category": "game.categories",
      "detail": "(query?, limit?, cursor?) -> table[]?, integer|string|nil",
      "doc": "Search loaded `CategoryInfo` rows by row/key/name. Safe, Lua API 4+.",
      "insert": "game.categories.find(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "query?",
          "type": "string",
          "doc": ""
        },
        {
          "name": "limit?",
          "type": "integer",
          "doc": "Max hits `1..100`, default `50`."
        },
        {
          "name": "cursor?",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "table[]?",
          "name": "rows",
          "doc": ""
        },
        {
          "type": "integer|string|nil",
          "name": "next_or_reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.categories.info",
      "category": "game.categories",
      "detail": "(row) -> table?, string?",
      "doc": "Read a loaded `CategoryInfo` row (`row`, `key`, `name`, optional `display_name`). Safe, Lua API 4+.",
      "insert": "game.categories.info(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "row",
          "type": "integer",
          "doc": "Category row ordinal `0..65534`."
        }
      ],
      "returns": [
        {
          "type": "table?",
          "name": "info",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.stat_name",
      "category": "game",
      "detail": "(id) -> string?, string?",
      "doc": "Copy an already cached stat's internal name, or nil and a reason. Safe, Lua API 3.",
      "insert": "game.stat_name(",
      "tier": "safe",
      "luaApi": "Lua API 3",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 3
      },
      "params": [
        {
          "name": "id",
          "type": "integer",
          "doc": "Compact ordinal 0..65534, not a serialized key."
        }
      ],
      "returns": [
        {
          "type": "string?",
          "name": "name",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.character_name",
      "category": "game",
      "detail": "(row) -> string?, string?",
      "doc": "Copy an already cached character definition's internal name, or nil and a reason. Safe, Lua API 3.",
      "insert": "game.character_name(",
      "tier": "safe",
      "luaApi": "Lua API 3",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 3
      },
      "params": [
        {
          "name": "row",
          "type": "integer",
          "doc": "Compact ordinal 0..65534, not a serialized key."
        }
      ],
      "returns": [
        {
          "type": "string?",
          "name": "name",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.character_display_name",
      "category": "game",
      "detail": "(row) -> string?, string?",
      "doc": "Resolve an already cached character definition's localized display name (requires `CharacterInfoManager::sInstance`, `pa::CharacterInfoManager::vftable`, `CharacterInfoManager::sEmptyRow`, `CharacterInfo::ReadBinary`, `Localization::sTextPoolManager` in `needs_ids`), or nil and a reason. Safe, Lua API 3+.",
      "insert": "game.character_display_name(",
      "tier": "safe",
      "luaApi": "Lua API 3+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 3
      },
      "params": [
        {
          "name": "row",
          "type": "integer",
          "doc": "Compact ordinal 0..65534, not a serialized key."
        }
      ],
      "returns": [
        {
          "type": "string?",
          "name": "display_name",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.time",
      "category": "game",
      "detail": "() -> BsxTime?, string?",
      "doc": "Copy raw client time, or nil and a reason. Safe, Lua API 3.",
      "insert": "game.time()",
      "tier": "safe",
      "luaApi": "Lua API 3",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 3
      },
      "params": [],
      "returns": [
        {
          "type": "BsxTime?",
          "name": "time",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.in_cutscene",
      "category": "game",
      "detail": "() -> boolean?, string?",
      "doc": "Refuses by default; with [Lua] SnapshotProvider=1 and WORLD_READY, returns cutscene state boolean. Safe, Lua API 3+.",
      "insert": "game.in_cutscene()",
      "tier": "safe",
      "luaApi": "Lua API 3+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "snapshots"
        ],
        "ini": [
          "[Lua] SnapshotProvider=1"
        ],
        "changes": false,
        "native": false,
        "minApi": 3
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "in_cutscene",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.equipment_snapshot",
      "category": "game",
      "detail": "() -> BsxEquipmentSnapshot?, string?",
      "doc": "Copy the controlled actor's equipment records (note: the game may reassign an item's `instance_id` across equip/unequip), or nil and a reason. Safe, Lua API 3; unavailable in the console.",
      "insert": "game.equipment_snapshot()",
      "tier": "safe",
      "luaApi": "Lua API 3",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "inventory"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 3
      },
      "params": [],
      "returns": [
        {
          "type": "BsxEquipmentSnapshot?",
          "name": "snapshot",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.inventory.count",
      "category": "game.inventory",
      "detail": "(item_id) -> string?, string?",
      "doc": "Count positive stacks of an exact row in the controlled actor's inventory. Safe, Lua API 3.",
      "insert": "game.inventory.count(",
      "tier": "safe",
      "luaApi": "Lua API 3",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "inventory"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 3
      },
      "params": [
        {
          "name": "item_id",
          "type": "integer",
          "doc": "Row ordinal 0..65534."
        }
      ],
      "returns": [
        {
          "type": "string?",
          "name": "count",
          "doc": "Exact decimal count, or nil and a reason."
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.inventory.list",
      "category": "game.inventory",
      "detail": "(limit?) -> BsxInventorySnapshot?, string?",
      "doc": "Copy bounded inventory records, or nil and a reason. Safe, Lua API 3; unavailable in the console.",
      "insert": "game.inventory.list(",
      "tier": "safe",
      "luaApi": "Lua API 3",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "inventory"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 3
      },
      "params": [
        {
          "name": "limit?",
          "type": "integer",
          "doc": "Defaults to 256; 1..4096."
        }
      ],
      "returns": [
        {
          "type": "BsxInventorySnapshot?",
          "name": "snapshot",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.inventory.add",
      "category": "game.inventory",
      "detail": "(row, count) -> boolean?, string?",
      "doc": "Queue adding items via server-thread InsertIntoHolder/ApplyPlannedItem (`[Lua] ServerCommands=1`). Changes approval, Lua API 3+.",
      "insert": "game.inventory.add(",
      "tier": "changes",
      "luaApi": "Lua API 3+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "inventory",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 3
      },
      "params": [
        {
          "name": "row",
          "type": "integer",
          "doc": "ItemInfo compact row ordinal 0..65534."
        },
        {
          "name": "count",
          "type": "integer",
          "doc": "1..10000000."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.inventory.remove",
      "category": "game.inventory",
      "detail": "(bucket, slot, count) -> boolean?, string?",
      "doc": "Queue removing items at bucket/slot via server-thread RemoveAtSlot (`[Lua] ServerCommands=1`). Changes approval, Lua API 3+.",
      "insert": "game.inventory.remove(",
      "tier": "changes",
      "luaApi": "Lua API 3+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "inventory",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 3
      },
      "params": [
        {
          "name": "bucket",
          "type": "integer",
          "doc": "0..65534."
        },
        {
          "name": "slot",
          "type": "integer",
          "doc": "0..32767."
        },
        {
          "name": "count",
          "type": "integer",
          "doc": "1..10000000."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.map_marker",
      "category": "game.world",
      "detail": "() -> BsxMapMarker?, string?",
      "doc": "Read the most recently observed map destination pin (`[Lua] SnapshotProvider=1`). Safe, Lua API 3+.",
      "insert": "game.world.map_marker()",
      "tier": "safe",
      "luaApi": "Lua API 3+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "snapshots",
          "world"
        ],
        "ini": [
          "[Lua] SnapshotProvider=1"
        ],
        "changes": false,
        "native": false,
        "minApi": 3
      },
      "params": [],
      "returns": [
        {
          "type": "BsxMapMarker?",
          "name": "marker",
          "doc": "Coordinates and sequence, or nil and a reason."
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.target",
      "category": "game.world",
      "detail": "() -> BsxTargetInfo?, string?",
      "doc": "Read the most recently observed lock-on / target actor (`[Lua] SnapshotProvider=1`). Safe, Lua API 3+.",
      "insert": "game.world.target()",
      "tier": "safe",
      "luaApi": "Lua API 3+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "snapshots",
          "world"
        ],
        "ini": [
          "[Lua] SnapshotProvider=1"
        ],
        "changes": false,
        "native": false,
        "minApi": 3
      },
      "params": [],
      "returns": [
        {
          "type": "BsxTargetInfo?",
          "name": "target",
          "doc": "Actor key (0 when none), sequence, age_ms, and optional captured actor details."
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.time_scale",
      "category": "game.world",
      "detail": "() -> number",
      "doc": "Return the active world time scale multiplier controlled by BSX (default 1.0). Safe, Lua API 3+.",
      "insert": "game.world.time_scale()",
      "tier": "safe",
      "luaApi": "Lua API 3+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 3
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.set_time",
      "category": "game.world",
      "detail": "(hour, minute, second?, same_day?) -> boolean?, string?",
      "doc": "Queue changing field time of day on FieldTime::Tick (`[Lua] ServerCommands=1`). Changes approval, Lua API 3+.",
      "insert": "game.world.set_time(",
      "tier": "changes",
      "luaApi": "Lua API 3+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 3
      },
      "params": [
        {
          "name": "hour",
          "type": "integer",
          "doc": "0..23."
        },
        {
          "name": "minute",
          "type": "integer",
          "doc": "0..59."
        },
        {
          "name": "second?",
          "type": "integer",
          "doc": "0..59, default 0."
        },
        {
          "name": "same_day?",
          "type": "boolean",
          "doc": "Default false."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.set_weather",
      "category": "game.world",
      "detail": "(options) -> boolean?, string?",
      "doc": "Queue a weather override on FieldTime::Tick (`[Lua] ServerCommands=1`). Changes approval, Lua API 3+.",
      "insert": "game.world.set_weather(",
      "tier": "changes",
      "luaApi": "Lua API 3+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 3
      },
      "params": [
        {
          "name": "options",
          "type": "BsxWeatherOverride",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.reset_weather",
      "category": "game.world",
      "detail": "() -> boolean?, string?",
      "doc": "Remove BSX's active weather override (`[Lua] ServerCommands=1`). Changes approval, Lua API 3+.",
      "insert": "game.world.reset_weather()",
      "tier": "changes",
      "luaApi": "Lua API 3+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 3
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.teleport",
      "category": "game.world",
      "detail": "(x, y, z, yaw_deg?, snap_to_ground?) -> boolean?, string?",
      "doc": "Queue a server-thread teleport of the controlled actor (`[Lua] ServerCommands=1`). Changes approval, Lua API 3+.",
      "insert": "game.world.teleport(",
      "tier": "changes",
      "luaApi": "Lua API 3+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 3
      },
      "params": [
        {
          "name": "x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "z",
          "type": "number",
          "doc": ""
        },
        {
          "name": "yaw_deg?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "snap_to_ground?",
          "type": "boolean",
          "doc": "Query loaded terrain height at (x, z) and watch up to 5s to land cleanly on surface."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.set_time_scale",
      "category": "game.world",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Set BSX's world time scale multiplier via FrameTimer::PrimaryScaleStore (`[Lua] ServerCommands=1`). Changes approval, Lua API 3+.",
      "insert": "game.world.set_time_scale(",
      "tier": "changes",
      "luaApi": "Lua API 3+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 3
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": "Finite 0.1..3.0 (1.0 restores normal speed)."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.interact_hold",
      "category": "game.gameplay",
      "detail": "() -> number?",
      "doc": "Read active interaction hold duration override in seconds, or nil when native default applies. Safe, Lua API 4+.",
      "insert": "game.gameplay.interact_hold()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "number?",
          "name": "seconds",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.set_interact_hold",
      "category": "game.gameplay",
      "detail": "(seconds?) -> boolean?, string?",
      "doc": "Override positive interaction key-hold duration in seconds (0.0 for instant, or nil to restore native). Changes approval, Lua API 4+.",
      "insert": "game.gameplay.set_interact_hold(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "seconds?",
          "type": "number",
          "doc": "Finite 0.0..5.0, or nil to disable override."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.durability_wear",
      "category": "game.gameplay",
      "detail": "() -> number",
      "doc": "Read current item durability wear multiplier (1.0 = normal wear, 0.0 = unbreakable). Safe, Lua API 4+.",
      "insert": "game.gameplay.durability_wear()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.set_durability_wear",
      "category": "game.gameplay",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale negative item durability deltas on equip/gear (0.0 = unbreakable, 1.0 = normal). Changes approval, Lua API 4+.",
      "insert": "game.gameplay.set_durability_wear(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": "Finite 0.0..1.0."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.gather_multiplier",
      "category": "game.gameplay",
      "detail": "() -> integer",
      "doc": "Read current gather/loot-catch quantity multiplier (1 = normal). Safe, Lua API 4+.",
      "insert": "game.gameplay.gather_multiplier()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "integer",
          "name": "multiplier",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.set_gather_multiplier",
      "category": "game.gameplay",
      "detail": "(mult) -> boolean?, string?",
      "doc": "Multiply gather/loot-catch item quantity (1..10). Changes approval, Lua API 4+.",
      "insert": "game.gameplay.set_gather_multiplier(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "mult",
          "type": "integer",
          "doc": "Integer 1..10."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.damage_dealt",
      "category": "game.gameplay",
      "detail": "() -> number",
      "doc": "Read active damage dealt multiplier for player-sourced hits (1.0 = normal). Safe, Lua API 4+.",
      "insert": "game.gameplay.damage_dealt()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.set_damage_dealt",
      "category": "game.gameplay",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale outgoing damage deltas dealt to non-player actors (0.0..20.0). Changes approval, Lua API 4+.",
      "insert": "game.gameplay.set_damage_dealt(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": "Finite 0.0..20.0 (1.0 restores normal damage)."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.damage_taken",
      "category": "game.gameplay",
      "detail": "() -> number",
      "doc": "Read active damage taken multiplier for the player actor (1.0 = normal, 0.0 = God Mode). Safe, Lua API 4+.",
      "insert": "game.gameplay.damage_taken()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.set_damage_taken",
      "category": "game.gameplay",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale incoming damage deltas taken by the player actor (0.0..5.0; 0.0 disables incoming damage). Changes approval, Lua API 4+.",
      "insert": "game.gameplay.set_damage_taken(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": "Finite 0.0..5.0 (1.0 restores normal damage)."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.skill_xp_multiplier",
      "category": "game.gameplay",
      "detail": "() -> number",
      "doc": "Read active sublevel skill XP multiplier (1.0 = normal). Safe, Lua API 4+.",
      "insert": "game.gameplay.skill_xp_multiplier()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "multiplier",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.set_skill_xp_multiplier",
      "category": "game.gameplay",
      "detail": "(mult) -> boolean?, string?",
      "doc": "Multiply sublevel skill experience gains (0.0..100.0; 1.0 = normal). Changes approval, Lua API 4+.",
      "insert": "game.gameplay.set_skill_xp_multiplier(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "mult",
          "type": "number",
          "doc": "Finite 0.0..100.0."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.ammo_saving",
      "category": "game.gameplay",
      "detail": "() -> boolean",
      "doc": "Read whether infinite ammo saving is active. Safe, Lua API 4+.",
      "insert": "game.gameplay.ammo_saving()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "enabled",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.set_ammo_saving",
      "category": "game.gameplay",
      "detail": "(enabled) -> boolean?, string?",
      "doc": "Toggle host-owned ammunition saving override (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.",
      "insert": "game.gameplay.set_ammo_saving(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.infinite_items",
      "category": "game.gameplay",
      "detail": "() -> integer",
      "doc": "Read current infinite items mode (0=off, 1=keep amounts > 1, 2=never consume). Safe, Lua API 4+.",
      "insert": "game.gameplay.infinite_items()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "integer",
          "name": "mode",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.set_infinite_items",
      "category": "game.gameplay",
      "detail": "(mode) -> boolean?, string?",
      "doc": "Set host-owned infinite items mode (0=off, 1=keep > 1, 2=never consume) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.",
      "insert": "game.gameplay.set_infinite_items(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "mode",
          "type": "integer",
          "doc": "0, 1, or 2."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.stamina_cost_scale",
      "category": "game.gameplay",
      "detail": "() -> number",
      "doc": "Read player stamina consumption multiplier (1.0 = normal, 0.0 = infinite stamina). Safe, Lua API 4+.",
      "insert": "game.gameplay.stamina_cost_scale()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.set_stamina_cost_scale",
      "category": "game.gameplay",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale player stamina consumption deltas (0.0..5.0; 0.0 = no stamina drain). Changes approval, Lua API 4+.",
      "insert": "game.gameplay.set_stamina_cost_scale(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": "Finite 0.0..5.0."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.mp_cost_scale",
      "category": "game.gameplay",
      "detail": "() -> number",
      "doc": "Read player MP consumption multiplier (1.0 = normal, 0.0 = infinite MP). Safe, Lua API 4+.",
      "insert": "game.gameplay.mp_cost_scale()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.set_mp_cost_scale",
      "category": "game.gameplay",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale player MP consumption deltas (0.0..5.0; 0.0 = no MP drain). Changes approval, Lua API 4+.",
      "insert": "game.gameplay.set_mp_cost_scale(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": "Finite 0.0..5.0."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.flight_freedom",
      "category": "game.gameplay",
      "detail": "() -> boolean",
      "doc": "Read whether flight freedom (no-fly/summon bypass) is active. Safe, Lua API 4+.",
      "insert": "game.gameplay.flight_freedom()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "enabled",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.set_flight_freedom",
      "category": "game.gameplay",
      "detail": "(enabled) -> boolean?, string?",
      "doc": "Toggle host-owned flight and mount-summon zone freedom (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.",
      "insert": "game.gameplay.set_flight_freedom(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.no_timewrap_cooldown",
      "category": "game.gameplay",
      "detail": "() -> boolean",
      "doc": "Read whether rest / time-wrap cooldown bypass is active. Safe, Lua API 4+.",
      "insert": "game.gameplay.no_timewrap_cooldown()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "enabled",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.set_no_timewrap_cooldown",
      "category": "game.gameplay",
      "detail": "(enabled) -> boolean?, string?",
      "doc": "Toggle host-owned time-wrap / rest cooldown bypass (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.",
      "insert": "game.gameplay.set_no_timewrap_cooldown(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.parry_window_scale",
      "category": "game.gameplay",
      "detail": "() -> number",
      "doc": "Read active parry / just-dodge window scale (1.0 = normal). Safe, Lua API 4+.",
      "insert": "game.gameplay.parry_window_scale()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.set_parry_window_scale",
      "category": "game.gameplay",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale parry / just-dodge distance window threshold (0.5..5.0; 1.0 = normal). Changes approval, Lua API 4+.",
      "insert": "game.gameplay.set_parry_window_scale(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": "Finite 0.5..5.0."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.menu_time_scale",
      "category": "game.gameplay",
      "detail": "() -> number?",
      "doc": "Read active slow-menu time scale override, or nil when native applies. Safe, Lua API 4+.",
      "insert": "game.gameplay.menu_time_scale()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "number?",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.set_menu_time_scale",
      "category": "game.gameplay",
      "detail": "(scale?) -> boolean?, string?",
      "doc": "Override slow-menu world time scale (0.0 = full pause in slow menus, or nil to restore native) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.",
      "insert": "game.gameplay.set_menu_time_scale(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "scale?",
          "type": "number",
          "doc": "Finite 0.0..1.0, or nil to disable override."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.camera.fov",
      "category": "game.camera",
      "detail": "() -> number?",
      "doc": "Read active camera FOV override in degrees, or nil when native applies. Safe, Lua API 4+.",
      "insert": "game.camera.fov()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "positions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "number?",
          "name": "degrees",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.camera.set_fov",
      "category": "game.camera",
      "detail": "(degrees?) -> boolean?, string?",
      "doc": "Override camera field of view in degrees (30.0..140.0, or nil to restore native FOV) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.",
      "insert": "game.camera.set_fov(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "positions",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "degrees?",
          "type": "number",
          "doc": "Finite 30.0..140.0, or nil to disable override."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.game_speed",
      "category": "game.world",
      "detail": "() -> number?",
      "doc": "Read active direct game speed override, or nil when native/relative time scale applies. Safe, Lua API 4+.",
      "insert": "game.world.game_speed()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "number?",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.set_game_speed",
      "category": "game.world",
      "detail": "(scale?) -> boolean?, string?",
      "doc": "Override global game speed directly (0.05..5.0, or nil to restore native) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.",
      "insert": "game.world.set_game_speed(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "scale?",
          "type": "number",
          "doc": "Finite 0.05..5.0, or nil to disable override."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.stealth",
      "category": "game.gameplay",
      "detail": "() -> boolean",
      "doc": "Read whether stealth / enemy awareness hide for the player is active. Safe, Lua API 4+.",
      "insert": "game.gameplay.stealth()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "enabled",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.set_stealth",
      "category": "game.gameplay",
      "detail": "(enabled) -> boolean?, string?",
      "doc": "Toggle host-owned stealth override hiding controlled player target evaluation (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.",
      "insert": "game.gameplay.set_stealth(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.no_wanted",
      "category": "game.gameplay",
      "detail": "() -> boolean",
      "doc": "Read whether no-wanted / no-crime bypass is active. Safe, Lua API 4+.",
      "insert": "game.gameplay.no_wanted()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "enabled",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.set_no_wanted",
      "category": "game.gameplay",
      "detail": "(enabled) -> boolean?, string?",
      "doc": "Toggle host-owned bounty and crime evaluation bypass (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.",
      "insert": "game.gameplay.set_no_wanted(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.shop_price_scale",
      "category": "game.gameplay",
      "detail": "() -> number",
      "doc": "Read active shop price multiplier (1.0 = normal). Safe, Lua API 4+.",
      "insert": "game.gameplay.shop_price_scale()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.set_shop_price_scale",
      "category": "game.gameplay",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale adjusted merchant quotes (0.0..5.0; 0.0 = free, 1.0 = normal) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.",
      "insert": "game.gameplay.set_shop_price_scale(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": "Finite 0.0..5.0."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.item_cooldown_scale",
      "category": "game.gameplay",
      "detail": "() -> number",
      "doc": "Read active consumable/item cooldown duration multiplier (1.0 = normal). Safe, Lua API 6+.",
      "insert": "game.gameplay.item_cooldown_scale()",
      "tier": "safe",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 6
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.set_item_cooldown_scale",
      "category": "game.gameplay",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale item cooldown durations via `ItemTiming::InitializeFromItem` (0.0..10.0; 0.0 = instant, 1.0 = normal) (`[Lua] ServerCommands=1`). Changes approval, Lua API 6+.",
      "insert": "game.gameplay.set_item_cooldown_scale(",
      "tier": "changes",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 6
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": "Finite 0.0..10.0."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.loot_drop_scale",
      "category": "game.gameplay",
      "detail": "() -> number",
      "doc": "Read active gathering/collect drop-rate multiplier (1.0 = normal). Safe, Lua API 6+.",
      "insert": "game.gameplay.loot_drop_scale()",
      "tier": "safe",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 6
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.set_loot_drop_scale",
      "category": "game.gameplay",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale additional collect drop rate via `GimmickEventHandlerData_SetAdditionalCollectDropRate::StoreRate` (0.0..20.0; 1.0 = normal) (`[Lua] ServerCommands=1`). Changes approval, Lua API 6+.",
      "insert": "game.gameplay.set_loot_drop_scale(",
      "tier": "changes",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 6
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": "Finite 0.0..20.0."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.movement.free_fly",
      "category": "game.movement",
      "detail": "() -> boolean",
      "doc": "Read whether Free Fly mode is active. Safe, Lua API 4+.",
      "insert": "game.movement.free_fly()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "enabled",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.movement.set_free_fly",
      "category": "game.movement",
      "detail": "(enabled) -> boolean?, string?",
      "doc": "Toggle host-owned camera-relative Free Fly mode (WASD, Space/Ctrl/C, Shift boost) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.",
      "insert": "game.movement.set_free_fly(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.movement.fly_speed",
      "category": "game.movement",
      "detail": "() -> number",
      "doc": "Read Free Fly speed in world units per second (default 25.0). Safe, Lua API 4+.",
      "insert": "game.movement.fly_speed()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "speed",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.movement.set_fly_speed",
      "category": "game.movement",
      "detail": "(speed) -> boolean?, string?",
      "doc": "Set Free Fly base speed in world units per second (5.0..200.0) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.",
      "insert": "game.movement.set_fly_speed(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "speed",
          "type": "number",
          "doc": "Finite 5.0..200.0."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.movement.speed",
      "category": "game.movement",
      "detail": "() -> number",
      "doc": "Read horizontal movement speed multiplier (1.0 = normal). Safe, Lua API 4+.",
      "insert": "game.movement.speed()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.movement.set_speed",
      "category": "game.movement",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale player horizontal movement speed (0.1..10.0; 1.0 = normal) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.",
      "insert": "game.movement.set_speed(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": "Finite 0.1..10.0."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.movement.jump_scale",
      "category": "game.movement",
      "detail": "() -> number",
      "doc": "Read upward jump / launch boost multiplier (1.0 = normal). Safe, Lua API 4+.",
      "insert": "game.movement.jump_scale()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.movement.set_jump_scale",
      "category": "game.movement",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale player upward jump impulse multiplier (0.1..5.0; 1.0 = normal) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.",
      "insert": "game.movement.set_jump_scale(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": "Finite 0.1..5.0."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.camera.pose",
      "category": "game.camera",
      "detail": "() -> BsxCameraPose?, string?",
      "doc": "Read live composed camera world pose, forward/right/up vectors, FOV, and roll angle. Safe, Lua API 4+.",
      "insert": "game.camera.pose()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "positions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "BsxCameraPose?",
          "name": "pose",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.camera.world_to_screen",
      "category": "game.camera",
      "detail": "(x, y, z) -> BsxScreenPos|nil, string?",
      "doc": "Project a 3D world coordinate into screen-space viewport coordinates using camera pose/FOV; Safe, Lua API 4+.",
      "insert": "game.camera.world_to_screen(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "positions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "x",
          "type": "number",
          "doc": "World X coordinate."
        },
        {
          "name": "y",
          "type": "number",
          "doc": "World Y coordinate."
        },
        {
          "name": "z",
          "type": "number",
          "doc": "World Z coordinate."
        }
      ],
      "returns": [
        {
          "type": "BsxScreenPos|nil",
          "name": "pos",
          "doc": "Projected position table, or nil when camera pose is unavailable."
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": "Failure reason when nil."
        }
      ]
    },
    {
      "name": "game.camera.roll",
      "category": "game.camera",
      "detail": "() -> number",
      "doc": "Read active camera roll tilt in degrees (-180.0..180.0; 0.0 = level). Safe, Lua API 4+.",
      "insert": "game.camera.roll()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "positions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "degrees",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.camera.set_roll",
      "category": "game.camera",
      "detail": "(degrees) -> boolean?, string?",
      "doc": "Set camera roll tilt around look direction in degrees (-180.0..180.0; 0.0 = level) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.",
      "insert": "game.camera.set_roll(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "positions",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "degrees",
          "type": "number",
          "doc": "Finite -180.0..180.0."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.camera.free_cam",
      "category": "game.camera",
      "detail": "() -> boolean",
      "doc": "Read whether Free Cam mode is active. Safe, Lua API 4+.",
      "insert": "game.camera.free_cam()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "positions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "enabled",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.camera.set_free_cam",
      "category": "game.camera",
      "detail": "(enabled) -> boolean?, string?",
      "doc": "Toggle host-owned Free Cam mode (detaches camera with WASD + E/Q/Space/Ctrl/C, Shift fast, Alt slow; locks player velocity) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.",
      "insert": "game.camera.set_free_cam(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "positions",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.camera.free_cam_speed",
      "category": "game.camera",
      "detail": "() -> number",
      "doc": "Read Free Cam speed in world units per second (default 20.0). Safe, Lua API 4+.",
      "insert": "game.camera.free_cam_speed()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "positions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "speed",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.camera.set_free_cam_speed",
      "category": "game.camera",
      "detail": "(speed) -> boolean?, string?",
      "doc": "Set Free Cam speed in world units per second (1.0..200.0) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.",
      "insert": "game.camera.set_free_cam_speed(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "positions",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "speed",
          "type": "number",
          "doc": "Finite 1.0..200.0."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.camera.set_free_cam_pos",
      "category": "game.camera",
      "detail": "(x, y, z, fwd_x?, fwd_y?, fwd_z?) -> boolean?, string?",
      "doc": "Set Free Cam world position directly (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+. API 9+ can restore the full forward vector from game.camera.pose() while Free Cam is enabled. Roll stays separate.",
      "insert": "game.camera.set_free_cam_pos(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "positions",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "z",
          "type": "number",
          "doc": ""
        },
        {
          "name": "fwd_x?",
          "type": "number",
          "doc": "Supply all three finite components of a nonzero vector, or omit all three."
        },
        {
          "name": "fwd_y?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "fwd_z?",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.camera.dof",
      "category": "game.camera",
      "detail": "() -> BsxCameraDof?, string?",
      "doc": "Read configured Depth of Field override and last live composed camera DOF values. Safe, Lua API 4+.",
      "insert": "game.camera.dof()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "positions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "BsxCameraDof?",
          "name": "dof",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.camera.set_dof",
      "category": "game.camera",
      "detail": "(options?) -> boolean?, string?",
      "doc": "Override camera Depth of Field settings (`{ enabled?, focus_distance?, focal_length?, aperture?, bokeh_size? }`), or nil to restore native DOF (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.",
      "insert": "game.camera.set_dof(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "positions",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "options?",
          "type": "BsxCameraDofOptions",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.ground_height",
      "category": "game.world",
      "detail": "(x, z) -> number?, string?",
      "doc": "Query terrain surface ground height Y at world coordinates `(x, z)`. Safe, Lua API 4+.",
      "insert": "game.world.ground_height(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "z",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "number?",
          "name": "y",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.raycast",
      "category": "game.world",
      "detail": "(max_distance?) -> BsxRaycastHit?, string?",
      "doc": "Cast along the live camera crosshair up to `max_distance` meters (2.0..1000.0, default 250.0) using 3D physics raycast when available on FRAME, falling back to terrain ground height. Safe, Lua API 4+.",
      "insert": "game.world.raycast(",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "max_distance?",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxRaycastHit?",
          "name": "hit",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.raycast_segment",
      "category": "game.world",
      "detail": "(x1, y1, z1, x2, y2, z2, layer?) -> BsxRaycastSegmentResult?, string?",
      "doc": "Cast a 3D physics segment raycast from `(x1, y1, z1)` to `(x2, y2, z2)` (segment > 1e-4m, clamped at 1000.0m; optional layer 0..511, 0 uses default 0x55). Safe, Lua API 7+ (SnapshotProvider=1).",
      "insert": "game.world.raycast_segment(",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "snapshots",
          "world"
        ],
        "ini": [
          "[Lua] SnapshotProvider=1"
        ],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "x1",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y1",
          "type": "number",
          "doc": ""
        },
        {
          "name": "z1",
          "type": "number",
          "doc": ""
        },
        {
          "name": "x2",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y2",
          "type": "number",
          "doc": ""
        },
        {
          "name": "z2",
          "type": "number",
          "doc": ""
        },
        {
          "name": "layer?",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxRaycastSegmentResult?",
          "name": "hit",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.raycast_dir",
      "category": "game.world",
      "detail": "(ox, oy, oz, dx, dy, dz, max_dist, layer?) -> BsxRaycastSegmentResult?, string?",
      "doc": "Cast a directed 3D physics raycast from `(ox, oy, oz)` along `(dx, dy, dz)` up to `max_dist` meters (1e-4 < max_dist <= 1000.0; optional layer 0..511, 0 uses default 0x55). Safe, Lua API 7+ (SnapshotProvider=1).",
      "insert": "game.world.raycast_dir(",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "snapshots",
          "world"
        ],
        "ini": [
          "[Lua] SnapshotProvider=1"
        ],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "ox",
          "type": "number",
          "doc": ""
        },
        {
          "name": "oy",
          "type": "number",
          "doc": ""
        },
        {
          "name": "oz",
          "type": "number",
          "doc": ""
        },
        {
          "name": "dx",
          "type": "number",
          "doc": ""
        },
        {
          "name": "dy",
          "type": "number",
          "doc": ""
        },
        {
          "name": "dz",
          "type": "number",
          "doc": ""
        },
        {
          "name": "max_dist",
          "type": "number",
          "doc": ""
        },
        {
          "name": "layer?",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxRaycastSegmentResult?",
          "name": "hit",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.map_zoom",
      "category": "game.world",
      "detail": "() -> number?, string?",
      "doc": "Read last observed World Map zoom level (open World Map once first). Safe, Lua API 4+.",
      "insert": "game.world.map_zoom()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "number?",
          "name": "zoom",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.map_zoom_scale",
      "category": "game.world",
      "detail": "() -> number",
      "doc": "Read active World Map zoom multiplier (1.0 = normal). Safe, Lua API 4+.",
      "insert": "game.world.map_zoom_scale()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.set_map_zoom_scale",
      "category": "game.world",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Set World Map zoom multiplier (0.2..4.0; 1.0 = normal) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.",
      "insert": "game.world.set_map_zoom_scale(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": "Finite 0.2..4.0."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.craft_cost_scale",
      "category": "game.gameplay",
      "detail": "() -> number",
      "doc": "Read active crafting material cost multiplier (0.0 = free crafting, 1.0 = normal). Safe, Lua API 4+.",
      "insert": "game.gameplay.craft_cost_scale()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.set_craft_cost_scale",
      "category": "game.gameplay",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Set crafting material cost scale (0.0..1.0; 0.0 = free crafting via material-save chance override, 1.0 = normal) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.",
      "insert": "game.gameplay.set_craft_cost_scale(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": "Finite 0.0..1.0."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.appearance.parts",
      "category": "game.appearance",
      "detail": "() -> BsxAppearancePart[]?, string?",
      "doc": "List observed player appearance part visibility keys, resolved names, native values, and overrides. Safe, Lua API 4+.",
      "insert": "game.appearance.parts()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 5
      },
      "params": [],
      "returns": [
        {
          "type": "BsxAppearancePart[]?",
          "name": "parts",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.appearance.set_part_visibility",
      "category": "game.appearance",
      "detail": "(key, mode) -> boolean?, string?",
      "doc": "Override visibility for a player appearance part key (`-1` = native, `0` = hide, `1` = show) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.",
      "insert": "game.appearance.set_part_visibility(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 5
      },
      "params": [
        {
          "name": "key",
          "type": "integer",
          "doc": "Nonzero IndexedStringA part key."
        },
        {
          "name": "mode",
          "type": "integer",
          "doc": "-1 = native, 0 = hide, 1 = show."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.appearance.clear_part_overrides",
      "category": "game.appearance",
      "detail": "() -> boolean?, string?",
      "doc": "Clear all script part visibility overrides back to native evaluation (`-1`) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.",
      "insert": "game.appearance.clear_part_overrides()",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 5
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.appearance.customization",
      "category": "game.appearance",
      "detail": "() -> BsxCustomizationState?, string?",
      "doc": "Read observed character customization mesh part and decoration edits captured during character creation. Safe, Lua API 4+.",
      "insert": "game.appearance.customization()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 5
      },
      "params": [],
      "returns": [
        {
          "type": "BsxCustomizationState?",
          "name": "state",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.ui.observed_panels",
      "category": "game.ui",
      "detail": "() -> string[]?, string?",
      "doc": "List valid UI panel names observed through UiPanelManager in the current session. Safe, Lua API 4+.",
      "insert": "game.ui.observed_panels()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "string[]?",
          "name": "panels",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.ui.state",
      "category": "game.ui",
      "detail": "() -> BsxUiState?, string?",
      "doc": "Read live UI screen state (World Map open, Main Menu open, active menu/pause scale) via UiControlManager::GetMenuTimeScale. Safe, Lua API 8+.",
      "insert": "game.ui.state()",
      "tier": "safe",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 8
      },
      "params": [],
      "returns": [
        {
          "type": "BsxUiState?",
          "name": "state",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.ui.open_panel",
      "category": "game.ui",
      "detail": "(panel_name) -> boolean?, string?",
      "doc": "Queue opening a known-safe or observed UI panel by name (`UiPanelManager` on the next field tick, or `UiCommandQueue::EnqueueNamedPanel` fallback) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.",
      "insert": "game.ui.open_panel(\"",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "panel_name",
          "type": "string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.stats.read",
      "category": "game.stats",
      "detail": "(actor, stat_id) -> BsxStatSnapshot?, string?",
      "doc": "Refuses by default; with [Lua] SnapshotProvider=1 and WORLD_READY, returns cached stat snapshot for a captured actor. Safe, Lua API 3+.",
      "insert": "game.stats.read(",
      "tier": "safe",
      "luaApi": "Lua API 3+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "snapshots"
        ],
        "ini": [
          "[Lua] SnapshotProvider=1"
        ],
        "changes": false,
        "native": false,
        "minApi": 3
      },
      "params": [
        {
          "name": "actor",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "stat_id",
          "type": "integer",
          "doc": "0..65534."
        }
      ],
      "returns": [
        {
          "type": "BsxStatSnapshot?",
          "name": "stat",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.stats.list",
      "category": "game.stats",
      "detail": "(limit?, cursor?) -> BsxDefinitionEntry[]?, integer|string|nil",
      "doc": "Page through cached stat definitions. Safe, Lua API 3. Each call inspects at most 8 cache slots; continue with the returned cursor on a later frame.",
      "insert": "game.stats.list(",
      "tier": "safe",
      "luaApi": "Lua API 3",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "player"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 3
      },
      "params": [
        {
          "name": "limit?",
          "type": "integer",
          "doc": "Records to return, 1..8, default 8."
        },
        {
          "name": "cursor?",
          "type": "integer",
          "doc": "Row to start at, 0..65535, default 0."
        }
      ],
      "returns": [
        {
          "type": "BsxDefinitionEntry[]?",
          "name": "page",
          "doc": "Copied records; nil on refusal."
        },
        {
          "type": "integer|string|nil",
          "name": "next",
          "doc": "Next cursor, nil at the end; the reason when page is nil."
        }
      ]
    },
    {
      "name": "game.stats.add",
      "category": "game.stats",
      "detail": "(stat_id, delta) -> boolean?, string?",
      "doc": "Refuses by default (`ServerCommands=0`); with `[Lua] ServerCommands=1`, exact build match, and WORLD_READY, queues a server-thread stat delta. Changes approval, Lua API 3+.",
      "insert": "game.stats.add(",
      "tier": "changes",
      "luaApi": "Lua API 3+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_stats"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 3
      },
      "params": [
        {
          "name": "stat_id",
          "type": "integer",
          "doc": "Stat row ordinal 0..65534 (e.g. 0=Hp, 25=Stamina, 26=Mp)."
        },
        {
          "name": "delta",
          "type": "integer",
          "doc": "Nonzero delta in -1000000..1000000."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": "True when queued, or nil and a reason."
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.stats.add_actor",
      "category": "game.stats",
      "detail": "(actor_key, stat_id, delta) -> boolean?, string?",
      "doc": "Queue a server-thread stat delta on a specific actor identified by its key (`[Lua] ServerCommands=1`). Changes approval, Lua API 3+.",
      "insert": "game.stats.add_actor(",
      "tier": "changes",
      "luaApi": "Lua API 3+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_stats"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 3
      },
      "params": [
        {
          "name": "actor_key",
          "type": "integer",
          "doc": "Nonzero unsigned 32-bit actor key from game.actors() or game.world.target()."
        },
        {
          "name": "stat_id",
          "type": "integer",
          "doc": "Stat row ordinal 0..65534 (e.g. 0=Hp)."
        },
        {
          "name": "delta",
          "type": "integer",
          "doc": "Nonzero delta in -100000000..100000000."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": "True when queued, or nil and a reason."
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.weather.scale_precipitation",
      "category": "game.weather",
      "detail": "(rain_factor, snow_factor) -> boolean?, string?",
      "doc": "Scale native rain and snow getters; separate precipitation opt-in is required. Changes approval, Lua API 3.",
      "insert": "game.weather.scale_precipitation(",
      "tier": "changes",
      "luaApi": "Lua API 3",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world"
        ],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 3
      },
      "params": [
        {
          "name": "rain_factor",
          "type": "number",
          "doc": "Finite 0..1."
        },
        {
          "name": "snow_factor",
          "type": "number",
          "doc": "Finite 0..1."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": "True, or nil and a reason."
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.weather.dust_base_unclamped",
      "category": "game.weather",
      "detail": "() -> number?, string?",
      "doc": "Unclamped sum of two climate terms: the first step of the native dust calculation, not the visible intensity. Safe, Lua API 3; declare the IDs listed in the guide, including 1330 and 1331.",
      "insert": "game.weather.dust_base_unclamped()",
      "tier": "safe",
      "luaApi": "Lua API 3",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 3
      },
      "params": [],
      "returns": [
        {
          "type": "number?",
          "name": "dust",
          "doc": "Or nil and a reason."
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.weather.reset_precipitation",
      "category": "game.weather",
      "detail": "() -> boolean?, string?",
      "doc": "Release this script's precipitation policy. Changes approval, Lua API 3.",
      "insert": "game.weather.reset_precipitation()",
      "tier": "changes",
      "luaApi": "Lua API 3",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world"
        ],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 3
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": "True, or nil and a reason."
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.request.equip",
      "category": "game.request",
      "detail": "(bucket, index, slot_tag) -> boolean?, string?",
      "doc": "Queue an equipment request; true means the expected packet was accepted, not applied. Changes approval, Lua API 3.",
      "insert": "game.request.equip(",
      "tier": "changes",
      "luaApi": "Lua API 3",
      "status": "known_issue",
      "statusNote": "Returns true when queued, not when applied; verify changes with equip_applied or game.equipment_snapshot().",
      "requires": {
        "uses": [
          "inventory"
        ],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 3
      },
      "params": [
        {
          "name": "bucket",
          "type": "integer",
          "doc": "External tag 0..65534."
        },
        {
          "name": "index",
          "type": "integer",
          "doc": "Inventory index 0..32767."
        },
        {
          "name": "slot_tag",
          "type": "integer",
          "doc": "Actor-relative tag 0..32767."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.request.unequip",
      "category": "game.request",
      "detail": "(slot_tag) -> boolean?, string?",
      "doc": "Queue an unequip request; true means the expected packet was accepted, not applied. Changes approval, Lua API 3.",
      "insert": "game.request.unequip(",
      "tier": "changes",
      "luaApi": "Lua API 3",
      "status": "known_issue",
      "statusNote": "Returns true when queued, not when applied; verify changes with equip_applied or game.equipment_snapshot().",
      "requires": {
        "uses": [
          "inventory"
        ],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 3
      },
      "params": [
        {
          "name": "slot_tag",
          "type": "integer",
          "doc": "Actor-relative tag 0..32767."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.request.use_item",
      "category": "game.request",
      "detail": "(bucket, index) -> boolean?, string?",
      "doc": "Queue one default use of an existing inventory item. Changes approval, Lua API 3.",
      "insert": "game.request.use_item(",
      "tier": "changes",
      "luaApi": "Lua API 3",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "inventory"
        ],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 3
      },
      "params": [
        {
          "name": "bucket",
          "type": "integer",
          "doc": "External tag 0..65534."
        },
        {
          "name": "index",
          "type": "integer",
          "doc": "Inventory index 0..32767."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": "Packet accepted, not proof of consumption."
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game_hook:set",
      "category": "game_hook",
      "detail": "(opts) -> boolean?, string?",
      "doc": "Update hook parameters (`priority`, `mult`, `add`, `enabled`, `target`) and recompute the composed multiplier. Changes approval, Lua API 4+.",
      "insert": "game_hook:set(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "opts",
          "type": "BsxGameHookOpts",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game_hook:enable",
      "category": "game_hook",
      "detail": "(enabled) -> boolean?, string?",
      "doc": "Enable or pause this hook handle without removing it, recomputing the composed multiplier. Changes approval, Lua API 4+.",
      "insert": "game_hook:enable(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game_hook:remove",
      "category": "game_hook",
      "detail": "() -> boolean, string?",
      "doc": "Remove this hook immediately and recompute the composed multiplier. Changes approval, Lua API 4+.",
      "insert": "game_hook:remove()",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "removed",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game_hook:active",
      "category": "game_hook",
      "detail": "() -> boolean",
      "doc": "Return whether this hook is registered, enabled and free of a setter failure. Safe, Lua API 4+.",
      "insert": "game_hook:active()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 4
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "active",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.hooks.add",
      "category": "game.hooks",
      "detail": "(channel, opts?) -> BsxGameHookHandle?, string?",
      "doc": "Register a composable priority-ordered gameplay multiplier hook (`on_damage`, `on_stamina_cost`, `on_mp_cost`, `on_shop_price`, `on_craft_cost`, `on_gather_mult`, `on_parry_window`, `on_move_speed`, `on_jump_scale`, `on_skill_xp`, `on_durability_wear`, `on_item_cooldown`, `on_loot_drop`, `on_catch_quantity`, `on_trap_chance`, `on_parry_range`, `on_wind`, `on_conquest_gauge`, `on_boss_rush_limit`, `on_camera_distance`, `on_camera_turn_speed`, `on_gamepad_sensitivity`, `on_blood_decal_lifetime`, `on_blood_splatter_scale`, `on_destruction_lifetime`) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+ (`on_item_cooldown`/`on_loot_drop` use API 6+; API 7 channels added in Lua API 7; camera/gamepad/blood/physics channels added in Lua API 9).",
      "insert": "game.hooks.add(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 5
      },
      "params": [
        {
          "name": "channel",
          "type": "'on_damage'|'on_stamina_cost'|'on_mp_cost'|'on_shop_price'|'on_craft_cost'|'on_gather_mult'|'on_parry_window'|'on_move_speed'|'on_jump_scale'|'on_skill_xp'|'on_durability_wear'|'on_item_cooldown'|'on_loot_drop'|'on_catch_quantity'|'on_trap_chance'|'on_parry_range'|'on_wind'|'on_conquest_gauge'|'on_boss_rush_limit'|'on_camera_distance'|'on_camera_turn_speed'|'on_gamepad_sensitivity'|'on_blood_decal_lifetime'|'on_blood_splatter_scale'|'on_destruction_lifetime'",
          "doc": ""
        },
        {
          "name": "opts?",
          "type": "BsxGameHookOpts",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxGameHookHandle?",
          "name": "handle",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.hooks.list",
      "category": "game.hooks",
      "detail": "(channel?) -> BsxGameHookInfo[]",
      "doc": "List active composable hooks across all scripts (optionally filtered by channel). Safe, Lua API 4+.",
      "insert": "game.hooks.list(\"",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 5
      },
      "params": [
        {
          "name": "channel?",
          "type": "string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxGameHookInfo[]",
          "name": "hooks",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.tweaks.set_item",
      "category": "game.tweaks",
      "detail": "(row, fields) -> boolean?, string?",
      "doc": "Non-destructively override loaded ItemInfo definition fields (`max_stack`, `max_durability`), automatically reverting on revert/stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.",
      "insert": "game.tweaks.set_item(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 5
      },
      "params": [
        {
          "name": "row",
          "type": "integer",
          "doc": "Item definition row ordinal `0..65535`."
        },
        {
          "name": "fields",
          "type": "BsxItemTweakFields",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.tweaks.revert_item",
      "category": "game.tweaks",
      "detail": "(row) -> boolean?, string?",
      "doc": "Revert this script's ItemInfo override for `row` (restoring original values if no other script overrides it). Changes approval, Lua API 4+.",
      "insert": "game.tweaks.revert_item(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 5
      },
      "params": [
        {
          "name": "row",
          "type": "integer",
          "doc": "Item definition row ordinal `0..65535`."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "reverted",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.tweaks.revert_all",
      "category": "game.tweaks",
      "detail": "() -> boolean?, string?",
      "doc": "Revert all ItemInfo and gameplay overrides created by this script. Changes approval, Lua API 4+.",
      "insert": "game.tweaks.revert_all()",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 5
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.tweaks.list",
      "category": "game.tweaks",
      "detail": "() -> BsxItemTweakEntry[]",
      "doc": "List all active runtime ItemInfo definition overrides and saved original values. Safe, Lua API 4+.",
      "insert": "game.tweaks.list()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 5
      },
      "params": [],
      "returns": [
        {
          "type": "BsxItemTweakEntry[]",
          "name": "entries",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.tweaks.set_gameplay",
      "category": "game.tweaks",
      "detail": "(key, value) -> boolean?, string?",
      "doc": "Override a named gameplay multiplier/toggle with automatic revert on revert/stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.",
      "insert": "game.tweaks.set_gameplay(",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 5
      },
      "params": [
        {
          "name": "key",
          "type": "string",
          "doc": "Gameplay key (e.g. `\"damage_dealt\"`, `\"stamina_cost_scale\"`, `\"gather_multiplier\"`, `\"parry_window_scale\"`, `\"ammo_saving\"`)."
        },
        {
          "name": "value",
          "type": "number|boolean",
          "doc": "Numeric scale/integer or boolean toggle."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.tweaks.revert_gameplay",
      "category": "game.tweaks",
      "detail": "(key) -> boolean?, string?",
      "doc": "Revert this script's gameplay override for `key`. Changes approval, Lua API 4+.",
      "insert": "game.tweaks.revert_gameplay(\"",
      "tier": "changes",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 5
      },
      "params": [
        {
          "name": "key",
          "type": "string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "reverted",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.tweaks.gameplay_list",
      "category": "game.tweaks",
      "detail": "() -> table[]",
      "doc": "List all active runtime gameplay overrides with originals and owning script folders. Safe, Lua API 4+.",
      "insert": "game.tweaks.gameplay_list()",
      "tier": "safe",
      "luaApi": "Lua API 4+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 5
      },
      "params": [],
      "returns": [
        {
          "type": "table[]",
          "name": "entries",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.tweaks.set_store",
      "category": "game.tweaks",
      "detail": "(row, fields) -> boolean?, string?",
      "doc": "Override StoreInfo definition fields (`sell_percents`, `sellable_stock_count`, `buyable_stock_count`, `is_blocked`, `fixed_price`, `reset_day`, `reset_hour`) (`[Lua] ServerCommands=1`). Changes approval, Lua API 6+.",
      "insert": "game.tweaks.set_store(",
      "tier": "changes",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 6
      },
      "params": [
        {
          "name": "row",
          "type": "integer",
          "doc": "Store definition row ordinal `0..65535`."
        },
        {
          "name": "fields",
          "type": "BsxStoreTweakFields",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.tweaks.revert_store",
      "category": "game.tweaks",
      "detail": "(row) -> boolean?, string?",
      "doc": "Revert this script's StoreInfo override for `row`. Changes approval, Lua API 6+.",
      "insert": "game.tweaks.revert_store(",
      "tier": "changes",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 6
      },
      "params": [
        {
          "name": "row",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "reverted",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.tweaks.store_list",
      "category": "game.tweaks",
      "detail": "() -> table[]",
      "doc": "List all active runtime StoreInfo overrides with owning script folders. Safe, Lua API 6+.",
      "insert": "game.tweaks.store_list()",
      "tier": "safe",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 6
      },
      "params": [],
      "returns": [
        {
          "type": "table[]",
          "name": "entries",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.tweaks.set_buff",
      "category": "game.tweaks",
      "detail": "(row, fields) -> boolean?, string?",
      "doc": "Override BuffInfo definition fields (`min_level`, `max_level`, `use_global_timer`) (`[Lua] ServerCommands=1`). Changes approval, Lua API 6+.",
      "insert": "game.tweaks.set_buff(",
      "tier": "changes",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 6
      },
      "params": [
        {
          "name": "row",
          "type": "integer",
          "doc": "Buff definition row ordinal `0..65535`."
        },
        {
          "name": "fields",
          "type": "BsxBuffTweakFields",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.tweaks.revert_buff",
      "category": "game.tweaks",
      "detail": "(row) -> boolean?, string?",
      "doc": "Revert this script's BuffInfo override for `row`. Changes approval, Lua API 6+.",
      "insert": "game.tweaks.revert_buff(",
      "tier": "changes",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 6
      },
      "params": [
        {
          "name": "row",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "reverted",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.tweaks.buff_list",
      "category": "game.tweaks",
      "detail": "() -> table[]",
      "doc": "List all active runtime BuffInfo overrides with owning script folders. Safe, Lua API 6+.",
      "insert": "game.tweaks.buff_list()",
      "tier": "safe",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 6
      },
      "params": [],
      "returns": [
        {
          "type": "table[]",
          "name": "entries",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.tweaks.set_craft_tool",
      "category": "game.tweaks",
      "detail": "(row, fields) -> boolean?, string?",
      "doc": "Override CraftToolInfo definition fields (`is_blocked`, `fail_item_row`) (`[Lua] ServerCommands=1`). Changes approval, Lua API 6+.",
      "insert": "game.tweaks.set_craft_tool(",
      "tier": "changes",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 6
      },
      "params": [
        {
          "name": "row",
          "type": "integer",
          "doc": "Craft tool definition row ordinal `0..65535`."
        },
        {
          "name": "fields",
          "type": "BsxCraftToolTweakFields",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.tweaks.revert_craft_tool",
      "category": "game.tweaks",
      "detail": "(row) -> boolean?, string?",
      "doc": "Revert this script's CraftToolInfo override for `row`. Changes approval, Lua API 6+.",
      "insert": "game.tweaks.revert_craft_tool(",
      "tier": "changes",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 6
      },
      "params": [
        {
          "name": "row",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "reverted",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.tweaks.craft_tool_list",
      "category": "game.tweaks",
      "detail": "() -> table[]",
      "doc": "List all active runtime CraftToolInfo overrides with owning script folders. Safe, Lua API 6+.",
      "insert": "game.tweaks.craft_tool_list()",
      "tier": "safe",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 6
      },
      "params": [],
      "returns": [
        {
          "type": "table[]",
          "name": "entries",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.input.block_flags",
      "category": "game.input",
      "detail": "() -> BsxInputBlockFlags?, string?",
      "doc": "Read native ClientInputActorComponent::BlockFlags and active Lua capture flags (`[Lua] ServerCommands=1` / `ControlGateBranch`). Safe, Lua API 5+.",
      "insert": "game.input.block_flags()",
      "tier": "changes",
      "luaApi": "Lua API 5+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 5
      },
      "params": [],
      "returns": [
        {
          "type": "BsxInputBlockFlags?",
          "name": "flags",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.input.set_capture",
      "category": "game.input",
      "detail": "(opts?) -> boolean?, string?",
      "doc": "Suppress game player movement/camera/mouse input (`nil` clears). Automatically releases on overlay open, pause, unload, reload, or error (`[Lua] ServerCommands=1`). Changes approval, Lua API 5+.",
      "insert": "game.input.set_capture(",
      "tier": "changes",
      "luaApi": "Lua API 5+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 5
      },
      "params": [
        {
          "name": "opts?",
          "type": "{ keyboard?: boolean, mouse?: boolean, camera?: boolean }",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.actors.nearby",
      "category": "game.actors",
      "detail": "(radius?, limit?) -> table[], string?",
      "doc": "Find nearby non-controlled actors sorted by 3D distance (`[Lua] SnapshotProvider=1`). Safe, Lua API 5+.",
      "insert": "game.actors.nearby(",
      "tier": "safe",
      "luaApi": "Lua API 5+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "snapshots",
          "positions"
        ],
        "ini": [
          "[Lua] SnapshotProvider=1"
        ],
        "changes": false,
        "native": false,
        "minApi": 5
      },
      "params": [
        {
          "name": "radius?",
          "type": "number",
          "doc": "Search radius in meters `0.5..500.0` (default `50.0`)."
        },
        {
          "name": "limit?",
          "type": "integer",
          "doc": "Maximum actors returned `1..64` (default `16`)."
        }
      ],
      "returns": [
        {
          "type": "table[]",
          "name": "actors",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.actors.screen_bounds",
      "category": "game.actors",
      "detail": "(actor_key, height_m?) -> table?, string?",
      "doc": "Compute 2D screen-space bounding box for an actor key using active camera pose. Safe, Lua API 5+.",
      "insert": "game.actors.screen_bounds(",
      "tier": "safe",
      "luaApi": "Lua API 5+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "positions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 5
      },
      "params": [
        {
          "name": "actor_key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "height_m?",
          "type": "number",
          "doc": "Approximate height in meters `0.2..10.0` (default `1.8`)."
        }
      ],
      "returns": [
        {
          "type": "table?",
          "name": "bounds",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.camera.unproject_ray",
      "category": "game.camera",
      "detail": "(sx, sy) -> table?, string?",
      "doc": "Invert screen pixel coordinates `(sx, sy)` into a world-space ray `{ ox, oy, oz, dx, dy, dz }` using the active camera pose. Safe, Lua API 5+.",
      "insert": "game.camera.unproject_ray(",
      "tier": "safe",
      "luaApi": "Lua API 5+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "positions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 5
      },
      "params": [
        {
          "name": "sx",
          "type": "number",
          "doc": ""
        },
        {
          "name": "sy",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "table?",
          "name": "ray",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.appearance.export_preset",
      "category": "game.appearance",
      "detail": "() -> table?, string?",
      "doc": "Export current appearance part visibility overrides and customization metadata as a serializable preset table. Safe, Lua API 5+.",
      "insert": "game.appearance.export_preset()",
      "tier": "safe",
      "luaApi": "Lua API 5+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 5
      },
      "params": [],
      "returns": [
        {
          "type": "table?",
          "name": "preset",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.appearance.apply_preset",
      "category": "game.appearance",
      "detail": "(preset) -> boolean?, string?",
      "doc": "Apply a serialized appearance preset table; part overrides revert automatically on unload/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 5+.",
      "insert": "game.appearance.apply_preset(",
      "tier": "changes",
      "luaApi": "Lua API 5+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 5
      },
      "params": [
        {
          "name": "preset",
          "type": "table",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.item_is_dyeable",
      "category": "game",
      "detail": "(row) -> boolean?, string?",
      "doc": "Check whether an ItemInfo definition row is flagged dyeable (`ItemInfo::IsDyeable`). Safe, Lua API 5+.",
      "insert": "game.item_is_dyeable(",
      "tier": "safe",
      "luaApi": "Lua API 5+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 5
      },
      "params": [
        {
          "name": "row",
          "type": "integer",
          "doc": "Item definition row ordinal `0..65534`."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "dyeable",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.characters.find",
      "category": "game.characters",
      "detail": "(query?, limit?, cursor?) -> table[]?, integer|string|nil",
      "doc": "Search loaded `CharacterInfo` rows by row/key/internal name/display name. Safe, Lua API 6+.",
      "insert": "game.characters.find(",
      "tier": "safe",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 6
      },
      "params": [
        {
          "name": "query?",
          "type": "string",
          "doc": "Optional substring or row/key number."
        },
        {
          "name": "limit?",
          "type": "integer",
          "doc": "Maximum matches `1..100` (default `50`)."
        },
        {
          "name": "cursor?",
          "type": "integer",
          "doc": "Row ordinal cursor to resume from (default `0`)."
        }
      ],
      "returns": [
        {
          "type": "table[]?",
          "name": "rows",
          "doc": ""
        },
        {
          "type": "integer|string|nil",
          "name": "next_or_reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.characters.info",
      "category": "game.characters",
      "detail": "(row) -> table?, string?",
      "doc": "Read a loaded `CharacterInfo` row (`row`, `key`, `name`, `display_name?`, `is_farm_animal`, `status_group_row`). Safe, Lua API 6+.",
      "insert": "game.characters.info(",
      "tier": "safe",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 6
      },
      "params": [
        {
          "name": "row",
          "type": "integer",
          "doc": "Character row ordinal `0..65534`."
        }
      ],
      "returns": [
        {
          "type": "table?",
          "name": "info",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.skills.find",
      "category": "game.skills",
      "detail": "(query?, limit?, cursor?) -> table[]?, integer|string|nil",
      "doc": "Search loaded `SkillInfo` rows by row/key/name. Safe, Lua API 6+.",
      "insert": "game.skills.find(",
      "tier": "safe",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 6
      },
      "params": [
        {
          "name": "query?",
          "type": "string",
          "doc": ""
        },
        {
          "name": "limit?",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "cursor?",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "table[]?",
          "name": "rows",
          "doc": ""
        },
        {
          "type": "integer|string|nil",
          "name": "next_or_reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.skills.info",
      "category": "game.skills",
      "detail": "(row) -> table?, string?",
      "doc": "Read a loaded `SkillInfo` row (`row`, `key`, `name`, `apply_type`). Safe, Lua API 6+.",
      "insert": "game.skills.info(",
      "tier": "safe",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 6
      },
      "params": [
        {
          "name": "row",
          "type": "integer",
          "doc": "Skill row ordinal `0..65534`."
        }
      ],
      "returns": [
        {
          "type": "table?",
          "name": "info",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.buffs.find",
      "category": "game.buffs",
      "detail": "(query?, limit?, cursor?) -> table[]?, integer|string|nil",
      "doc": "Search loaded `BuffInfo` rows by row/key/name. Safe, Lua API 6+.",
      "insert": "game.buffs.find(",
      "tier": "safe",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 6
      },
      "params": [
        {
          "name": "query?",
          "type": "string",
          "doc": ""
        },
        {
          "name": "limit?",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "cursor?",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "table[]?",
          "name": "rows",
          "doc": ""
        },
        {
          "type": "integer|string|nil",
          "name": "next_or_reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.buffs.info",
      "category": "game.buffs",
      "detail": "(row) -> table?, string?",
      "doc": "Read a loaded `BuffInfo` row (`row`, `key`, `name`, `min_level`, `max_level`, `use_global_timer`). Safe, Lua API 6+.",
      "insert": "game.buffs.info(",
      "tier": "safe",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 6
      },
      "params": [
        {
          "name": "row",
          "type": "integer",
          "doc": "Buff row ordinal `0..65534`."
        }
      ],
      "returns": [
        {
          "type": "table?",
          "name": "info",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.quests.find",
      "category": "game.quests",
      "detail": "(query?, limit?, cursor?) -> table[]?, integer|string|nil",
      "doc": "Search loaded `QuestInfo` rows by row/key/name. Safe, Lua API 6+.",
      "insert": "game.quests.find(",
      "tier": "safe",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 6
      },
      "params": [
        {
          "name": "query?",
          "type": "string",
          "doc": ""
        },
        {
          "name": "limit?",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "cursor?",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "table[]?",
          "name": "rows",
          "doc": ""
        },
        {
          "type": "integer|string|nil",
          "name": "next_or_reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.quests.info",
      "category": "game.quests",
      "detail": "(row) -> table?, string?",
      "doc": "Read a loaded `QuestInfo` row (`row`, `key`, `name`). Safe, Lua API 6+.",
      "insert": "game.quests.info(",
      "tier": "safe",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 6
      },
      "params": [
        {
          "name": "row",
          "type": "integer",
          "doc": "Quest row ordinal `0..65534`."
        }
      ],
      "returns": [
        {
          "type": "table?",
          "name": "info",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.stores.find",
      "category": "game.stores",
      "detail": "(query?, limit?, cursor?) -> table[]?, integer|string|nil",
      "doc": "Search loaded `StoreInfo` rows by row/key/name. Safe, Lua API 6+.",
      "insert": "game.stores.find(",
      "tier": "safe",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 6
      },
      "params": [
        {
          "name": "query?",
          "type": "string",
          "doc": ""
        },
        {
          "name": "limit?",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "cursor?",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "table[]?",
          "name": "rows",
          "doc": ""
        },
        {
          "type": "integer|string|nil",
          "name": "next_or_reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.stores.info",
      "category": "game.stores",
      "detail": "(row) -> table?, string?",
      "doc": "Read a loaded `StoreInfo` row (`row`, `key`, `name`, `sell_percents`, `sellable_stock_count`, `buyable_stock_count`, `is_blocked`, `fixed_price`, `store_type`, `reduce_price_by_looted_dead_body`, `reset_day`, `reset_hour`). Safe, Lua API 6+.",
      "insert": "game.stores.info(",
      "tier": "safe",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 6
      },
      "params": [
        {
          "name": "row",
          "type": "integer",
          "doc": "Store row ordinal `0..65534`."
        }
      ],
      "returns": [
        {
          "type": "table?",
          "name": "info",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.craft_tools.find",
      "category": "game.craft_tools",
      "detail": "(query?, limit?, cursor?) -> table[]?, integer|string|nil",
      "doc": "Search loaded `CraftToolInfo` rows by row/key/name. Safe, Lua API 6+.",
      "insert": "game.craft_tools.find(",
      "tier": "safe",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 6
      },
      "params": [
        {
          "name": "query?",
          "type": "string",
          "doc": ""
        },
        {
          "name": "limit?",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "cursor?",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "table[]?",
          "name": "rows",
          "doc": ""
        },
        {
          "type": "integer|string|nil",
          "name": "next_or_reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.craft_tools.info",
      "category": "game.craft_tools",
      "detail": "(row) -> table?, string?",
      "doc": "Read a loaded `CraftToolInfo` row (`row`, `key`, `name`, `is_blocked`, `craft_tool_group_row`, `fail_item_row`). Safe, Lua API 6+.",
      "insert": "game.craft_tools.info(",
      "tier": "safe",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 6
      },
      "params": [
        {
          "name": "row",
          "type": "integer",
          "doc": "Craft tool row ordinal `0..65534`."
        }
      ],
      "returns": [
        {
          "type": "table?",
          "name": "info",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.buffs.active",
      "category": "game.buffs",
      "detail": "(actor_key?) -> BsxActiveBuff[]?, string?",
      "doc": "Read active buffs and skill debuffs on an actor (`BuffState::Records`), defaulting to the controlled player when `actor_key` is omitted. Safe, Lua API 6+.",
      "insert": "game.buffs.active(",
      "tier": "safe",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 6
      },
      "params": [
        {
          "name": "actor_key?",
          "type": "integer Optional actor key (`1..4294967295`); omit for the controlled player.",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxActiveBuff[]?",
          "name": "buffs",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.quests.status",
      "category": "game.quests",
      "detail": "(id) -> BsxQuestStatus?, string?",
      "doc": "Read quest completion/started state for a quest key or ordinal row via passive `CommonQuestManager` observation. Safe, Lua API 6+.",
      "insert": "game.quests.status(",
      "tier": "safe",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 6
      },
      "params": [
        {
          "name": "id",
          "type": "integer",
          "doc": "Quest key or QuestInfo row ordinal `0..4294967295`."
        }
      ],
      "returns": [
        {
          "type": "BsxQuestStatus?",
          "name": "status",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.quests.active",
      "category": "game.quests",
      "detail": "(include_completed?) -> BsxQuestStatus[]?, string?",
      "doc": "List observed started/completed quest entries in `CommonQuestManager` (`include_completed` defaults to `true`; pass `false` for in-progress quests only). Safe, Lua API 6+.",
      "insert": "game.quests.active(",
      "tier": "safe",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 6
      },
      "params": [
        {
          "name": "include_completed?",
          "type": "boolean",
          "doc": "Default `true` (started + completed); pass `false` for started, unfinished quests only."
        }
      ],
      "returns": [
        {
          "type": "BsxQuestStatus[]?",
          "name": "quests",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.factions.agreement",
      "category": "game.factions",
      "detail": "(faction_a, faction_b) -> integer?, string?",
      "doc": "Query pairwise faction agreement between two faction IDs (`3` = allied/self, `4` = neutral/default, `5` = unknown/`0xFFFF`). Safe, Lua API 6+.",
      "insert": "game.factions.agreement(",
      "tier": "safe",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 6
      },
      "params": [
        {
          "name": "faction_a",
          "type": "integer",
          "doc": "Faction ID `0..65535`."
        },
        {
          "name": "faction_b",
          "type": "integer",
          "doc": "Faction ID `0..65535`."
        }
      ],
      "returns": [
        {
          "type": "integer?",
          "name": "agreement",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.skills.sublevel",
      "category": "game.skills",
      "detail": "(key) -> BsxSubLevel?, string?",
      "doc": "Read one skill sublevel entry for `key` on the controlled player actor, or `nil` when absent. Safe, Lua API 6+.",
      "insert": "game.skills.sublevel(",
      "tier": "safe",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 6
      },
      "params": [
        {
          "name": "key",
          "type": "integer",
          "doc": "SubLevel definition key `0..4294967295`."
        }
      ],
      "returns": [
        {
          "type": "BsxSubLevel?",
          "name": "sublevel",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.skills.sublevels",
      "category": "game.skills",
      "detail": "() -> BsxSubLevel[]?, string?",
      "doc": "List all active skill sublevel entries on the controlled player actor (`Actor::GetCurrentSubLevel`). Safe, Lua API 6+.",
      "insert": "game.skills.sublevels()",
      "tier": "safe",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 6
      },
      "params": [],
      "returns": [
        {
          "type": "BsxSubLevel[]?",
          "name": "sublevels",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.appearance.equipped_dyes",
      "category": "game.appearance",
      "detail": "() -> BsxEquippedItemDyes[]?, string?",
      "doc": "Read occupied equipment slots and their per-channel dye records on the controlled player actor. Safe, Lua API 6+.",
      "insert": "game.appearance.equipped_dyes()",
      "tier": "safe",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 6
      },
      "params": [],
      "returns": [
        {
          "type": "BsxEquippedItemDyes[]?",
          "name": "slots",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.appearance.visual_items",
      "category": "game.appearance",
      "detail": "() -> BsxVisualEquipSlot[]?, string?",
      "doc": "Read visual/transmog equipment slot overrides on the controlled player actor (`Appearance::VisualEquipSlotSearch`). Safe, Lua API 6+.",
      "insert": "game.appearance.visual_items()",
      "tier": "safe",
      "luaApi": "Lua API 6+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 6
      },
      "params": [],
      "returns": [
        {
          "type": "BsxVisualEquipSlot[]?",
          "name": "slots",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.recipes.find",
      "category": "game.recipes",
      "detail": "(query?, limit?, cursor?) -> table[]?, integer|string|nil",
      "doc": "Search loaded `RecipeInfo` rows by row/key/name. Safe, Lua API 7+.",
      "insert": "game.recipes.find(",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "query?",
          "type": "string",
          "doc": ""
        },
        {
          "name": "limit?",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "cursor?",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "table[]?",
          "name": "rows",
          "doc": ""
        },
        {
          "type": "integer|string|nil",
          "name": "next_or_reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.recipes.info",
      "category": "game.recipes",
      "detail": "(row) -> table?, string?",
      "doc": "Read a loaded `RecipeInfo` row (`row`, `key`, `name`, `craft_tool_row`, `required_knowledge_row`, `item_consume_type`, `apply_enchant_level`, `fixed_material_count`). Safe, Lua API 7+.",
      "insert": "game.recipes.info(",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "row",
          "type": "integer",
          "doc": "Recipe row ordinal `0..65534`."
        }
      ],
      "returns": [
        {
          "type": "table?",
          "name": "info",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.tweaks.set_recipe",
      "category": "game.tweaks",
      "detail": "(row, fields) -> boolean?, string?",
      "doc": "Override `RecipeInfo` definition fields (`craft_tool_row`, `required_knowledge_row`, `apply_enchant_level`, `material_count_scale`) (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.",
      "insert": "game.tweaks.set_recipe(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "row",
          "type": "integer",
          "doc": "Recipe definition row ordinal `0..65535`."
        },
        {
          "name": "fields",
          "type": "BsxRecipeTweakFields",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.tweaks.revert_recipe",
      "category": "game.tweaks",
      "detail": "(row) -> boolean?, string?",
      "doc": "Revert this script's `RecipeInfo` override for `row`. Changes approval, Lua API 7+.",
      "insert": "game.tweaks.revert_recipe(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "row",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "reverted",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.tweaks.recipe_list",
      "category": "game.tweaks",
      "detail": "() -> table[]",
      "doc": "List all active runtime `RecipeInfo` overrides with owning script folders. Safe, Lua API 7+.",
      "insert": "game.tweaks.recipe_list()",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "table[]",
          "name": "entries",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.actors.has_aggro",
      "category": "game.actors",
      "detail": "(actor, target?) -> boolean?, string?",
      "doc": "Check whether `actor` currently holds aggro (optionally against `target`). Safe, Lua API 7+ (`SnapshotProvider=1`).",
      "insert": "game.actors.has_aggro(",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "snapshots"
        ],
        "ini": [
          "[Lua] SnapshotProvider=1"
        ],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "actor",
          "type": "integer|table",
          "doc": "Actor key or actor snapshot table containing `.key`."
        },
        {
          "name": "target?",
          "type": "integer|table",
          "doc": "Optional target key or actor snapshot table containing `.key`."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "has_aggro",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.skills.max_level",
      "category": "game.skills",
      "detail": "(ordinal) -> integer?, string?",
      "doc": "Read skill sublevel max-level cap for sublevel ordinal `0..65534`. Safe, Lua API 7+.",
      "insert": "game.skills.max_level(",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "ordinal",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "integer?",
          "name": "cap",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.skills.set_max_level",
      "category": "game.skills",
      "detail": "(ordinal, cap) -> boolean?, string?",
      "doc": "Override skill sublevel max-level cap (`1..9999`) with revert on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.",
      "insert": "game.skills.set_max_level(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "ordinal",
          "type": "integer",
          "doc": "Sublevel ordinal `0..65534`."
        },
        {
          "name": "cap",
          "type": "integer",
          "doc": "Max level cap `1..9999`."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.skills.learn",
      "category": "game.skills",
      "detail": "(skill_key, level?, reason?) -> boolean?, string?",
      "doc": "Queue learning skill `skill_key` via `TrocTrLearnSkillReq::Execute` (`[Lua] ServerCommands=1`; requires live game request context and refuses on FRAME when inactive). Changes approval, Lua API 7+.",
      "insert": "game.skills.learn(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "known_issue",
      "statusNote": "Intentionally refused live on FRAME (requires native UI selection/controller context or server authority; mock-world only).",
      "requires": {
        "uses": [
          "definitions",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "skill_key",
          "type": "integer",
          "doc": "Non-zero uint32 skill key."
        },
        {
          "name": "level?",
          "type": "integer",
          "doc": "Target skill level `1..9999` (default `1`)."
        },
        {
          "name": "reason?",
          "type": "integer",
          "doc": "Reason code `0..255` (default `0`)."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason_or_err",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.skills.reset",
      "category": "game.skills",
      "detail": "(category?) -> boolean?, string?",
      "doc": "Queue resetting skills in `category` (`0..255`) via `TrocTrResetSkillsIfPossibleReq::Execute` (`[Lua] ServerCommands=1`; requires live game request context). Changes approval, Lua API 7+.",
      "insert": "game.skills.reset(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "known_issue",
      "statusNote": "Intentionally refused live on FRAME (requires native UI selection/controller context or server authority; mock-world only).",
      "requires": {
        "uses": [
          "definitions",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "category?",
          "type": "integer",
          "doc": "Skill tree category `0..255` (default `0`)."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.wind_scale",
      "category": "game.world",
      "detail": "() -> number?, string?",
      "doc": "Read the effective wind intensity scale (`0.0..5.0`). Safe, Lua API 7+.",
      "insert": "game.world.wind_scale()",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "number?",
          "name": "scale",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.set_wind_scale",
      "category": "game.world",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Set the tracked wind intensity scale (`0.0..5.0`), automatically reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.",
      "insert": "game.world.set_wind_scale(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.trails_enabled",
      "category": "game.world",
      "detail": "() -> boolean?, string?",
      "doc": "Read whether movement/ribbon trails are currently enabled. Safe, Lua API 7+.",
      "insert": "game.world.trails_enabled()",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "enabled",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.set_trails_enabled",
      "category": "game.world",
      "detail": "(enabled) -> boolean?, string?",
      "doc": "Enable or disable movement/ribbon trails with automatic revert on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.",
      "insert": "game.world.set_trails_enabled(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.parry_range_scale",
      "category": "game.gameplay",
      "detail": "() -> number?, string?",
      "doc": "Read the effective parry detection range scale (`0.25..5.0`). Safe, Lua API 7+.",
      "insert": "game.gameplay.parry_range_scale()",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "number?",
          "name": "scale",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.set_parry_range_scale",
      "category": "game.gameplay",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Set the parry detection range scale (`0.25..5.0`), automatically reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.",
      "insert": "game.gameplay.set_parry_range_scale(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.conquest_gauge_scale",
      "category": "game.gameplay",
      "detail": "() -> number?, string?",
      "doc": "Read the effective Conquest gauge scale (`0.0..5.0`). Safe, Lua API 7+.",
      "insert": "game.gameplay.conquest_gauge_scale()",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "number?",
          "name": "scale",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.set_conquest_gauge_scale",
      "category": "game.gameplay",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Set the Conquest gauge scale (`0.0..5.0`), automatically reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.",
      "insert": "game.gameplay.set_conquest_gauge_scale(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.ignore_wanted_surcharge",
      "category": "game.gameplay",
      "detail": "() -> boolean?, string?",
      "doc": "Read whether crime/wanted surcharge checks are bypassed. Safe, Lua API 7+.",
      "insert": "game.gameplay.ignore_wanted_surcharge()",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "ignored",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.set_ignore_wanted_surcharge",
      "category": "game.gameplay",
      "detail": "(ignored) -> boolean?, string?",
      "doc": "Bypass or restore crime/wanted surcharge checks with automatic revert on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.",
      "insert": "game.gameplay.set_ignore_wanted_surcharge(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "ignored",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.appearance.character_scale",
      "category": "game.appearance",
      "detail": "(row) -> number?, string?",
      "doc": "Read character appearance scale for `CharacterInfo` row ordinal `0..65534`. Safe, Lua API 7+.",
      "insert": "game.appearance.character_scale(",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "row",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "number?",
          "name": "scale",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.appearance.set_character_scale",
      "category": "game.appearance",
      "detail": "(row, scale) -> boolean?, string?",
      "doc": "Set character appearance scale (`0.25..4.0`) for `CharacterInfo` row ordinal `0..65534` (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.",
      "insert": "game.appearance.set_character_scale(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "row",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.appearance.dye_palettes",
      "category": "game.appearance",
      "detail": "(limit?) -> BsxDyePalettesResult?, string?",
      "doc": "Read loaded dye color groups and texture palettes (up to `limit` `1..256`). Safe, Lua API 7+.",
      "insert": "game.appearance.dye_palettes(",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "limit?",
          "type": "integer",
          "doc": "Default `64` (`1..256`)."
        }
      ],
      "returns": [
        {
          "type": "BsxDyePalettesResult?",
          "name": "palettes",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.appearance.set_decoration",
      "category": "game.appearance",
      "detail": "(index, value, flag?) -> boolean?, string?",
      "doc": "Set a customization decoration slot (`0..255`) on the player customization state (`[Lua] ServerCommands=1`; requires live actor context). Changes approval, Lua API 7+.",
      "insert": "game.appearance.set_decoration(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "known_issue",
      "statusNote": "Intentionally refused live on FRAME (requires native UI selection/controller context or server authority; mock-world only).",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "index",
          "type": "integer",
          "doc": "Slot/decoration index `0..255`."
        },
        {
          "name": "value",
          "type": "integer",
          "doc": "Value byte `0..255`."
        },
        {
          "name": "flag?",
          "type": "boolean|integer",
          "doc": "Enabled flag or byte `0..255` (default `true`)."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.appearance.rebuild",
      "category": "game.appearance",
      "detail": "() -> boolean?, string?",
      "doc": "Trigger player appearance mesh/material rebuild (`[Lua] ServerCommands=1`; requires live actor context). Changes approval, Lua API 7+.",
      "insert": "game.appearance.rebuild()",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "known_issue",
      "statusNote": "Intentionally refused live on FRAME (requires native UI selection/controller context or server authority; mock-world only).",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.ui.close_panel",
      "category": "game.ui",
      "detail": "(panel_name?) -> boolean?, string?",
      "doc": "Queue closing a safe in-game UI panel (or omit / pass `\"\"` to close the active panel) (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+ (API 8+ accepts omitted/empty `panel_name`).",
      "insert": "game.ui.close_panel(\"",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "Supports closing a named panel or omitting the argument on lua_api: 8 to close the active panel.",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "panel_name?",
          "type": "string",
          "doc": "Optional UI panel identifier (`\"\"` or omitted closes the active panel)."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.fishing.catch_multiplier",
      "category": "game.fishing",
      "detail": "() -> integer?, string?",
      "doc": "Read the effective fish catch quantity multiplier (`1..100`). Safe, Lua API 7+.",
      "insert": "game.fishing.catch_multiplier()",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "integer?",
          "name": "multiplier",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.fishing.set_catch_multiplier",
      "category": "game.fishing",
      "detail": "(multiplier) -> boolean?, string?",
      "doc": "Set the fish catch quantity multiplier (`1..100`) with automatic revert on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.",
      "insert": "game.fishing.set_catch_multiplier(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "multiplier",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.fishing.bug_catch_multiplier",
      "category": "game.fishing",
      "detail": "() -> integer?, string?",
      "doc": "Read the effective bug catch quantity multiplier (`1..100`). Safe, Lua API 7+.",
      "insert": "game.fishing.bug_catch_multiplier()",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "integer?",
          "name": "multiplier",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.fishing.set_bug_catch_multiplier",
      "category": "game.fishing",
      "detail": "(multiplier) -> boolean?, string?",
      "doc": "Set the bug catch quantity multiplier (`1..100`) with automatic revert on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.",
      "insert": "game.fishing.set_bug_catch_multiplier(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "multiplier",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.fishing.trap_chance_scale",
      "category": "game.fishing",
      "detail": "() -> number?, string?",
      "doc": "Read the effective fishing/trap chance scale (`0.0..10.0`). Safe, Lua API 7+.",
      "insert": "game.fishing.trap_chance_scale()",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "number?",
          "name": "scale",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.fishing.set_trap_chance_scale",
      "category": "game.fishing",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Set the fishing/trap chance scale (`0.0..10.0`) with automatic revert on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.",
      "insert": "game.fishing.set_trap_chance_scale(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.pets.observed",
      "category": "game.pets",
      "detail": "() -> BsxObservedPet[]?, string?",
      "doc": "List passively observed pet/mercenary summon records in the current session. Safe, Lua API 7+.",
      "insert": "game.pets.observed()",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "BsxObservedPet[]?",
          "name": "pets",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.pets.loose_loot_blocked",
      "category": "game.pets",
      "detail": "() -> boolean?, string?",
      "doc": "Read whether pet loose-item auto-loot is blocked. Safe, Lua API 7+.",
      "insert": "game.pets.loose_loot_blocked()",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "blocked",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.pets.set_loose_loot_blocked",
      "category": "game.pets",
      "detail": "(blocked) -> boolean?, string?",
      "doc": "Block or allow pet loose-item auto-loot with automatic revert on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.",
      "insert": "game.pets.set_loose_loot_blocked(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "blocked",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.pets.body_loot_blocked",
      "category": "game.pets",
      "detail": "() -> boolean?, string?",
      "doc": "Read whether pet dead-body auto-loot is blocked. Safe, Lua API 7+.",
      "insert": "game.pets.body_loot_blocked()",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "blocked",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.pets.set_body_loot_blocked",
      "category": "game.pets",
      "detail": "(blocked) -> boolean?, string?",
      "doc": "Block or allow pet dead-body auto-loot with automatic revert on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.",
      "insert": "game.pets.set_body_loot_blocked(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "blocked",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.pets.summon",
      "category": "game.pets",
      "detail": "(mercenary_no) -> boolean?, string?",
      "doc": "Request summoning a main pet by `mercenary_no` (`[Lua] ServerCommands=1`; requires live pet manager context). Changes approval, Lua API 7+.",
      "insert": "game.pets.summon(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "known_issue",
      "statusNote": "Intentionally refused live on FRAME (requires native UI selection/controller context or server authority; mock-world only).",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "mercenary_no",
          "type": "integer|string",
          "doc": "Non-zero uint64 mercenary number or decimal string."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.pets.dismiss",
      "category": "game.pets",
      "detail": "(mercenary_no) -> boolean?, string?",
      "doc": "Request dismissing the main pet (`[Lua] ServerCommands=1`; requires live pet manager context). Changes approval, Lua API 7+.",
      "insert": "game.pets.dismiss(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "known_issue",
      "statusNote": "Intentionally refused live on FRAME (requires native UI selection/controller context or server authority; mock-world only).",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "mercenary_no",
          "type": "integer|string",
          "doc": "Non-zero uint64 mercenary number or decimal string."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.mounts.dragon_anywhere",
      "category": "game.mounts",
      "detail": "() -> boolean?, string?",
      "doc": "Read whether dragon mount summoning anywhere is enabled. Safe, Lua API 7+.",
      "insert": "game.mounts.dragon_anywhere()",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "enabled",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.mounts.set_dragon_anywhere",
      "category": "game.mounts",
      "detail": "(enabled) -> boolean?, string?",
      "doc": "Enable or disable dragon mount summoning anywhere with automatic revert on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.",
      "insert": "game.mounts.set_dragon_anywhere(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.mounts.display_stamina_lock",
      "category": "game.mounts",
      "detail": "() -> boolean?, string?",
      "doc": "Read whether mount stamina UI lock is overridden. Safe, Lua API 7+.",
      "insert": "game.mounts.display_stamina_lock()",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "locked",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.mounts.set_display_stamina_lock",
      "category": "game.mounts",
      "detail": "(locked) -> boolean?, string?",
      "doc": "Override mount display stamina lock with automatic revert on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.",
      "insert": "game.mounts.set_display_stamina_lock(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "locked",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.minigames.ban_bypass",
      "category": "game.minigames",
      "detail": "() -> boolean?, string?",
      "doc": "Read whether minigame lockout bans are bypassed. Safe, Lua API 7+.",
      "insert": "game.minigames.ban_bypass()",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "bypass",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.minigames.set_ban_bypass",
      "category": "game.minigames",
      "detail": "(bypass) -> boolean?, string?",
      "doc": "Bypass or restore minigame lockout bans with automatic revert on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.",
      "insert": "game.minigames.set_ban_bypass(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "bypass",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.minigames.ban_duration_days",
      "category": "game.minigames",
      "detail": "() -> integer?, string?",
      "doc": "Read the minigame lockout duration in days. Safe, Lua API 7+.",
      "insert": "game.minigames.ban_duration_days()",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "integer?",
          "name": "days",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.minigames.set_ban_duration_days",
      "category": "game.minigames",
      "detail": "(days) -> boolean?, string?",
      "doc": "Override the minigame lockout duration in days (`0..36500`) (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.",
      "insert": "game.minigames.set_ban_duration_days(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "days",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.minigames.boss_rush_limit_scale",
      "category": "game.minigames",
      "detail": "() -> number?, string?",
      "doc": "Read the Boss Rush round/time limit scale (`0.25..10.0`). Safe, Lua API 7+.",
      "insert": "game.minigames.boss_rush_limit_scale()",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "number?",
          "name": "scale",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.minigames.set_boss_rush_limit_scale",
      "category": "game.minigames",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Set the Boss Rush round/time limit scale (`0.25..10.0`) with automatic revert on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.",
      "insert": "game.minigames.set_boss_rush_limit_scale(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.interaction.auto_pickup",
      "category": "game.interaction",
      "detail": "() -> boolean?, string?",
      "doc": "Invoke safe auto-pickup near the controlled player (`[Lua] ServerCommands=1`; requires live interaction context). Changes approval, Lua API 7+.",
      "insert": "game.interaction.auto_pickup()",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "known_issue",
      "statusNote": "Intentionally refused live on FRAME (requires native UI selection/controller context or server authority; mock-world only).",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "vfx_handle:id",
      "category": "vfx_handle",
      "detail": "() -> integer",
      "doc": "Return the numeric runtime ID of this spawned effect handle. Safe, Lua API 7+.",
      "insert": "vfx_handle:id()",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "preview",
      "statusNote": "Experimental Test (lua_api: 7+): socket alignment, drawn/sheathed transitions, and live effect overrides have known edge cases.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "integer",
          "name": "id",
          "doc": ""
        }
      ]
    },
    {
      "name": "vfx_handle:alive",
      "category": "vfx_handle",
      "detail": "() -> boolean",
      "doc": "Return whether this spawned effect still has an active scene node or pending queued spawn. Safe, Lua API 7+.",
      "insert": "vfx_handle:alive()",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "preview",
      "statusNote": "Experimental Test (lua_api: 7+): socket alignment, drawn/sheathed transitions, and live effect overrides have known edge cases.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "alive",
          "doc": ""
        }
      ]
    },
    {
      "name": "vfx_handle:info",
      "category": "vfx_handle",
      "detail": "() -> BsxVfxActiveInfo?",
      "doc": "Return live engine status and coordinates for this spawned effect handle, or `nil` if inactive. Safe, Lua API 7+.",
      "insert": "vfx_handle:info()",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "preview",
      "statusNote": "Experimental Test (lua_api: 7+): socket alignment, drawn/sheathed transitions, and live effect overrides have known edge cases.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "BsxVfxActiveInfo?",
          "name": "info",
          "doc": ""
        }
      ]
    },
    {
      "name": "vfx_handle:set_pos",
      "category": "vfx_handle",
      "detail": "(x, y, z) -> boolean?, string?",
      "doc": "Move an active unattached native effect to a world coordinate (`SnapshotProvider` not required). Changes approval, Lua API 7+.",
      "insert": "vfx_handle:set_pos(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "preview",
      "statusNote": "Experimental Test (lua_api: 7+): socket alignment, drawn/sheathed transitions, and live effect overrides have known edge cases.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "z",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "vfx_handle:set_transform",
      "category": "vfx_handle",
      "detail": "(opts) -> boolean?, string?",
      "doc": "Update position, Euler/quaternion rotation, and/or scale on an active native effect. Changes approval, Lua API 7+.",
      "insert": "vfx_handle:set_transform(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "preview",
      "statusNote": "Experimental Test (lua_api: 7+): socket alignment, drawn/sheathed transitions, and live effect overrides have known edge cases.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "opts",
          "type": "BsxVfxTransformOpts",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "vfx_handle:set_speed",
      "category": "vfx_handle",
      "detail": "(rate) -> boolean?, string?",
      "doc": "Set playback speed multiplier (`0.0..100.0`) on an active native effect (fails closed on pure-GPU effects). Changes approval, Lua API 7+.",
      "insert": "vfx_handle:set_speed(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "preview",
      "statusNote": "Experimental Test (lua_api: 7+): socket alignment, drawn/sheathed transitions, and live effect overrides have known edge cases.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "rate",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "vfx_handle:pause",
      "category": "vfx_handle",
      "detail": "() -> boolean?, string?",
      "doc": "Pause playback on an active native effect (fails closed on pure-GPU effects). Changes approval, Lua API 7+.",
      "insert": "vfx_handle:pause()",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "preview",
      "statusNote": "Experimental Test (lua_api: 7+): socket alignment, drawn/sheathed transitions, and live effect overrides have known edge cases.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "vfx_handle:resume",
      "category": "vfx_handle",
      "detail": "() -> boolean?, string?",
      "doc": "Resume playback on an active native effect (fails closed on pure-GPU effects). Changes approval, Lua API 7+.",
      "insert": "vfx_handle:resume()",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "preview",
      "statusNote": "Experimental Test (lua_api: 7+): socket alignment, drawn/sheathed transitions, and live effect overrides have known edge cases.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "vfx_handle:restart",
      "category": "vfx_handle",
      "detail": "() -> boolean?, string?",
      "doc": "Restart an active native effect from the beginning of its timeline. Changes approval, Lua API 7+.",
      "insert": "vfx_handle:restart()",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "preview",
      "statusNote": "Experimental Test (lua_api: 7+): socket alignment, drawn/sheathed transitions, and live effect overrides have known edge cases.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "vfx_handle:set_looping",
      "category": "vfx_handle",
      "detail": "(enabled) -> boolean?, string?",
      "doc": "Enable or disable looping on an active native effect (fails closed on pure-GPU effects). Changes approval, Lua API 7+.",
      "insert": "vfx_handle:set_looping(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "preview",
      "statusNote": "Experimental Test (lua_api: 7+): socket alignment, drawn/sheathed transitions, and live effect overrides have known edge cases.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "vfx_handle:stop",
      "category": "vfx_handle",
      "detail": "(fade_sec?) -> boolean?, string?",
      "doc": "Stop and release this native effect immediately or with a fade duration (`0..30s`). Changes approval, Lua API 7+.",
      "insert": "vfx_handle:stop(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "preview",
      "statusNote": "Experimental Test (lua_api: 7+): socket alignment, drawn/sheathed transitions, and live effect overrides have known edge cases.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "fade_sec?",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "stopped",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.vfx.available",
      "category": "game.vfx",
      "detail": "() -> BsxVfxAvailability",
      "doc": "Report whether native `.effect` spawning, moving, stopping, socket enumeration, and catalog browsing IDs resolved on this game build. Safe, Lua API 7+.",
      "insert": "game.vfx.available()",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "preview",
      "statusNote": "Experimental Test (lua_api: 7+): socket alignment, drawn/sheathed transitions, and live effect overrides have known edge cases.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "BsxVfxAvailability",
          "name": "status",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.vfx.catalog",
      "category": "game.vfx",
      "detail": "(filter?, limit?) -> BsxVfxCatalogList?, string?",
      "doc": "Search loaded native `.effect` asset paths (case-insensitive substring `filter`, `limit` `1..2000` defaulting to `100`). Safe, Lua API 7+.",
      "insert": "game.vfx.catalog(",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "preview",
      "statusNote": "Experimental Test (lua_api: 7+): socket alignment, drawn/sheathed transitions, and live effect overrides have known edge cases.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "filter?",
          "type": "string",
          "doc": ""
        },
        {
          "name": "limit?",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxVfxCatalogList?",
          "name": "entries",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.vfx.sockets",
      "category": "game.vfx",
      "detail": "(actor?) -> string[]?, string?",
      "doc": "List live socket/bone names registered on an actor (or the controlled player when `actor` is omitted or `0`). Safe, Lua API 7+.",
      "insert": "game.vfx.sockets(",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "preview",
      "statusNote": "Experimental Test (lua_api: 7+): socket alignment, drawn/sheathed transitions, and live effect overrides have known edge cases.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "actor?",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "string[]?",
          "name": "sockets",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.vfx.socket_transform",
      "category": "game.vfx",
      "detail": "(socket_name?, actor?) -> BsxVfxSocketTransform?, string?",
      "doc": "Read the live world transform (`x,y,z`, quaternion `qx..qw`, scale `sx..sz`) of an actor socket/bone on the frame thread, or the actor's root `SceneObject` world transform when `socket_name` is empty or omitted. Safe, Lua API 7+.",
      "insert": "game.vfx.socket_transform(",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "preview",
      "statusNote": "Experimental Test (lua_api: 7+): socket alignment, drawn/sheathed transitions, and live effect overrides have known edge cases.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "socket_name?",
          "type": "string",
          "doc": ""
        },
        {
          "name": "actor?",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxVfxSocketTransform?",
          "name": "transform",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.vfx.active",
      "category": "game.vfx",
      "detail": "() -> BsxVfxActiveInfo[]",
      "doc": "List currently active native `.effect` handles owned by this script. Safe, Lua API 7+.",
      "insert": "game.vfx.active()",
      "tier": "safe",
      "luaApi": "Lua API 7+",
      "status": "preview",
      "statusNote": "Experimental Test (lua_api: 7+): socket alignment, drawn/sheathed transitions, and live effect overrides have known edge cases.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 7
      },
      "params": [],
      "returns": [
        {
          "type": "BsxVfxActiveInfo[]",
          "name": "active",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.vfx.spawn",
      "category": "game.vfx",
      "detail": "(path_or_opts, opts?) -> BsxVfxHandle?, string?",
      "doc": "Spawn a real client-side visual `.effect` in world space or attached to an actor bone (`0..64` active per runtime; auto-stopped on stop/unload; requires `changes` approval + `WORLD_READY`, no `ServerCommands=1` needed). Changes approval, Lua API 7+.",
      "insert": "game.vfx.spawn(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "preview",
      "statusNote": "Experimental Test (lua_api: 7+): socket alignment, drawn/sheathed transitions, and live effect overrides have known edge cases.",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "path_or_opts",
          "type": "string|BsxVfxSpawnOpts",
          "doc": ""
        },
        {
          "name": "opts?",
          "type": "BsxVfxSpawnOpts",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxVfxHandle?",
          "name": "handle",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.vfx.stop_all",
      "category": "game.vfx",
      "detail": "(fade_sec?) -> integer",
      "doc": "Stop all native `.effect` handles owned by this script, returning how many were stopped. Changes approval, Lua API 7+.",
      "insert": "game.vfx.stop_all(",
      "tier": "changes",
      "luaApi": "Lua API 7+",
      "status": "preview",
      "statusNote": "Experimental Test (lua_api: 7+): socket alignment, drawn/sheathed transitions, and live effect overrides have known edge cases.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 7
      },
      "params": [
        {
          "name": "fade_sec?",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "integer",
          "name": "stopped_count",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.stats.find_by_name",
      "category": "game.stats",
      "detail": "(name) -> integer?, string?",
      "doc": "Look up a `StatusInfo` row ordinal (`0..cap-1`) and canonical internal name by case-insensitive exact or substring match. Safe, Lua API 8+.",
      "insert": "game.stats.find_by_name(\"",
      "tier": "safe",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "player"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "name",
          "type": "string",
          "doc": "Stat name or substring (e.g. `\"AttackSpeedRate\"`, `\"MoveSpeedRate\"`)."
        }
      ],
      "returns": [
        {
          "type": "integer?",
          "name": "stat_id",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "internal_name",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.combat.action",
      "category": "game.combat",
      "detail": "(layer?, include_windows?) -> BsxActionSample?, string?",
      "doc": "Read a controlled actor animation layer. Requires SnapshotProvider=1. Safe, Lua API 10+.",
      "insert": "game.combat.action(",
      "tier": "safe",
      "luaApi": "Lua API 10+",
      "status": "preview",
      "statusNote": "Experimental API 10. Animation tags cannot establish skill identity, release or hit success.",
      "requires": {
        "uses": [
          "snapshots"
        ],
        "ini": [
          "[Lua] SnapshotProvider=1"
        ],
        "changes": false,
        "native": false,
        "minApi": 10
      },
      "params": [
        {
          "name": "layer?",
          "type": "integer",
          "doc": "0 (default) or 1"
        },
        {
          "name": "include_windows?",
          "type": "boolean",
          "doc": "Include individual tag windows, default false"
        }
      ],
      "returns": [
        {
          "type": "BsxActionSample?",
          "name": "sample",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.combat.damage_actor",
      "category": "game.combat",
      "detail": "(actor_key, hp, source_key) -> integer?, string?",
      "doc": "Queue HP damage through a requested or periodic server status update. Check hostility and visibility first. Requires SnapshotProvider=1 and ServerCommands=1. Changes approval, Lua API 10+.",
      "insert": "game.combat.damage_actor(",
      "tier": "changes",
      "luaApi": "Lua API 10+",
      "status": "preview",
      "statusNote": "Experimental API 10. Check the ticket for a stored HP change and observe death separately.",
      "requires": {
        "uses": [
          "snapshots",
          "server_commands"
        ],
        "ini": [
          "[Lua] SnapshotProvider=1",
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 10
      },
      "params": [
        {
          "name": "actor_key",
          "type": "integer",
          "doc": "Target key, different from the controlled actor."
        },
        {
          "name": "hp",
          "type": "integer",
          "doc": "Whole HP, 1..100000."
        },
        {
          "name": "source_key",
          "type": "integer",
          "doc": "Must match the controlled actor."
        }
      ],
      "returns": [
        {
          "type": "integer?",
          "name": "ticket",
          "doc": "Accepted for processing. Read damage_result for the outcome."
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.combat.damage_result",
      "category": "game.combat",
      "detail": "(ticket) -> BsxDamageResult?, string?",
      "doc": "Read a recent damage ticket from this script load. Requires SnapshotProvider=1 and ServerCommands=1. Changes approval, Lua API 10+.",
      "insert": "game.combat.damage_result(",
      "tier": "changes",
      "luaApi": "Lua API 10+",
      "status": "preview",
      "statusNote": "Experimental API 10. Check the ticket for a stored HP change and observe death separately.",
      "requires": {
        "uses": [
          "snapshots",
          "server_commands"
        ],
        "ini": [
          "[Lua] SnapshotProvider=1",
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 10
      },
      "params": [
        {
          "name": "ticket",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxDamageResult?",
          "name": "result",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.combat.watch_actions",
      "category": "game.combat",
      "detail": "(layer, callback) -> BsxHandle?, string?",
      "doc": "Observe sampled transitions on FRAME. First sample establishes a baseline. Requires SnapshotProvider=1. Safe, Lua API 10+.",
      "insert": "game.combat.watch_actions(",
      "tier": "safe",
      "luaApi": "Lua API 10+",
      "status": "preview",
      "statusNote": "Experimental API 10. Animation tags cannot establish skill identity, release or hit success.",
      "requires": {
        "uses": [
          "snapshots"
        ],
        "ini": [
          "[Lua] SnapshotProvider=1"
        ],
        "changes": false,
        "native": false,
        "minApi": 10
      },
      "params": [
        {
          "name": "layer",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "callback",
          "type": "fun(phase:\"enter\"|\"restart\"|\"recovery\"|\"exit\", sample:BsxActionSample)",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxHandle?",
          "name": "subscription",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.equipment.has_item",
      "category": "game.equipment",
      "detail": "(item_key, slot_tag?) -> boolean?, string?",
      "doc": "Check a serialized item definition key in the equipped slots. Unreadable rows return nil. Safe, Lua API 10+.",
      "insert": "game.equipment.has_item(",
      "tier": "safe",
      "luaApi": "Lua API 10+",
      "status": "preview",
      "statusNote": "Experimental API 10. Check the returned value and reason before continuing a cast.",
      "requires": {
        "uses": [
          "inventory",
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 10
      },
      "params": [
        {
          "name": "item_key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "slot_tag?",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "equipped",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.targeting.acquire",
      "category": "game.targeting",
      "detail": "(opts?) -> BsxSelectedTarget?, string?",
      "doc": "Find the nearest eligible actor in a bounded snapshot. Requires SnapshotProvider=1. Safe, Lua API 10+.",
      "insert": "game.targeting.acquire(",
      "tier": "safe",
      "luaApi": "Lua API 10+",
      "status": "preview",
      "statusNote": "Experimental API 10. Check the returned value and reason before continuing a cast.",
      "requires": {
        "uses": [
          "snapshots"
        ],
        "ini": [
          "[Lua] SnapshotProvider=1"
        ],
        "changes": false,
        "native": false,
        "minApi": 10
      },
      "params": [
        {
          "name": "opts?",
          "type": "BsxTargetOptions",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxSelectedTarget?",
          "name": "target",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.abilities.new",
      "category": "game.abilities",
      "detail": "(opts?) -> BsxCast?, string?",
      "doc": "Create a script-local cast controller with monotonic timing. Safe, Lua API 10+.",
      "insert": "game.abilities.new(",
      "tier": "safe",
      "luaApi": "Lua API 10+",
      "status": "preview",
      "statusNote": "Experimental API 10. Check the returned value and reason before continuing a cast.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 10
      },
      "params": [
        {
          "name": "opts?",
          "type": "BsxAbilityOptions",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxCast?",
          "name": "cast",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "cast:begin",
      "category": "cast",
      "detail": "() -> boolean?, string?",
      "doc": "Start charging in a ready world. Safe, Lua API 10+.",
      "insert": "cast:begin()",
      "tier": "safe",
      "luaApi": "Lua API 10+",
      "status": "preview",
      "statusNote": "Experimental API 10. Check the returned value and reason before continuing a cast.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 10
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "started",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "cast:release",
      "category": "cast",
      "detail": "(request) -> boolean?, string?",
      "doc": "Try one release. Callback must return true on acceptance. Safe, Lua API 10+.",
      "insert": "cast:release(",
      "tier": "safe",
      "luaApi": "Lua API 10+",
      "status": "preview",
      "statusNote": "Experimental API 10. Check the returned value and reason before continuing a cast.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 10
      },
      "params": [
        {
          "name": "request",
          "type": "fun(elapsed:number):boolean?,string?",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "accepted",
          "doc": "false while waiting, nil on refusal"
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "cast:tick",
      "category": "cast",
      "detail": "(request) -> boolean?, string?",
      "doc": "Try one due channel tick without catching up missed intervals. Safe, Lua API 10+.",
      "insert": "cast:tick(",
      "tier": "safe",
      "luaApi": "Lua API 10+",
      "status": "preview",
      "statusNote": "Experimental API 10. Check the returned value and reason before continuing a cast.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 10
      },
      "params": [
        {
          "name": "request",
          "type": "fun(elapsed:number):boolean?,string?",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "accepted",
          "doc": "false while waiting, nil on refusal"
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "cast:cancel",
      "category": "cast",
      "detail": "() -> boolean?, string?",
      "doc": "End a cast and preserve any earned cooldown. Safe, Lua API 10+.",
      "insert": "cast:cancel()",
      "tier": "safe",
      "luaApi": "Lua API 10+",
      "status": "preview",
      "statusNote": "Experimental API 10. Check the returned value and reason before continuing a cast.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 10
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "stopped",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.projectiles.launch_vfx",
      "category": "game.projectiles",
      "detail": "(opts) -> BsxVisualShot?, string?",
      "doc": "Launch a client visual toward a visible hostile or optionally straight ahead. Requires SnapshotProvider=1 and a matched socket. Changes approval, Lua API 10+.",
      "insert": "game.projectiles.launch_vfx(",
      "tier": "changes",
      "luaApi": "Lua API 10+",
      "status": "preview",
      "statusNote": "Experimental API 10. Client VFX and segment contacts only. No native projectile or damage.",
      "requires": {
        "uses": [
          "snapshots"
        ],
        "ini": [
          "[Lua] SnapshotProvider=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 10
      },
      "params": [
        {
          "name": "opts",
          "type": "BsxVisualShotOptions",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxVisualShot?",
          "name": "shot",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "shot:step",
      "category": "shot",
      "detail": "() -> \"pending\"|\"flying\"|\"contact\"|\"proximity\"|\"miss\"|nil, BsxRaycastSegmentResult|BsxShotEndpoint|string|nil",
      "doc": "Advance one visual segment on FRAME. Contact is a physics observation. Proximity is an actor estimate. Changes approval, Lua API 10+.",
      "insert": "shot:step()",
      "tier": "changes",
      "luaApi": "Lua API 10+",
      "status": "preview",
      "statusNote": "Experimental API 10. Client VFX and segment contacts only. No native projectile or damage.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 10
      },
      "params": [],
      "returns": [
        {
          "type": "\"pending\"|\"flying\"|\"contact\"|\"proximity\"|\"miss\"|nil",
          "name": "state",
          "doc": ""
        },
        {
          "type": "BsxRaycastSegmentResult|BsxShotEndpoint|string|nil",
          "name": "contact_endpoint_or_reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "shot:cancel",
      "category": "shot",
      "detail": "() -> boolean?, string?",
      "doc": "Stop just this visual. Changes approval, Lua API 10+.",
      "insert": "shot:cancel()",
      "tier": "changes",
      "luaApi": "Lua API 10+",
      "status": "preview",
      "statusNote": "Experimental API 10. Client VFX and segment contacts only. No native projectile or damage.",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 10
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "stopped",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.combat.damage_dealt_scale",
      "category": "game.combat",
      "detail": "() -> number?, string?",
      "doc": "Read active combat damage dealt multiplier (`0.0..20.0`). Safe, Lua API 8+.",
      "insert": "game.combat.damage_dealt_scale()",
      "tier": "safe",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 8
      },
      "params": [],
      "returns": [
        {
          "type": "number?",
          "name": "scale",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.combat.set_damage_dealt_scale",
      "category": "game.combat",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Set combat damage dealt multiplier (`0.0..20.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.",
      "insert": "game.combat.set_damage_dealt_scale(",
      "tier": "changes",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.combat.damage_taken_scale",
      "category": "game.combat",
      "detail": "() -> number?, string?",
      "doc": "Read active combat damage taken multiplier (`0.0..5.0`). Safe, Lua API 8+.",
      "insert": "game.combat.damage_taken_scale()",
      "tier": "safe",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 8
      },
      "params": [],
      "returns": [
        {
          "type": "number?",
          "name": "scale",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.combat.set_damage_taken_scale",
      "category": "game.combat",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Set combat damage taken multiplier (`0.0..5.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.",
      "insert": "game.combat.set_damage_taken_scale(",
      "tier": "changes",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.combat.attack_speed_scale",
      "category": "game.combat",
      "detail": "() -> number?, string?",
      "doc": "Read active player attack speed stat scale (`0.1..5.0`). Safe, Lua API 8+.",
      "insert": "game.combat.attack_speed_scale()",
      "tier": "safe",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 8
      },
      "params": [],
      "returns": [
        {
          "type": "number?",
          "name": "scale",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.combat.set_attack_speed_scale",
      "category": "game.combat",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale player `AttackSpeedRate` (`0.1..5.0`) on server status container, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.",
      "insert": "game.combat.set_attack_speed_scale(",
      "tier": "changes",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.combat.move_speed_scale",
      "category": "game.combat",
      "detail": "() -> number?, string?",
      "doc": "Read active player movement speed stat scale (`0.1..5.0`). Safe, Lua API 8+.",
      "insert": "game.combat.move_speed_scale()",
      "tier": "safe",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 8
      },
      "params": [],
      "returns": [
        {
          "type": "number?",
          "name": "scale",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.combat.set_move_speed_scale",
      "category": "game.combat",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale player `MoveSpeedRate` (`0.1..5.0`) on server status container, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.",
      "insert": "game.combat.set_move_speed_scale(",
      "tier": "changes",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.combat.action_speed_scale",
      "category": "game.combat",
      "detail": "() -> number?, string?",
      "doc": "Read active player action/animation speed scale (`0.1..5.0`). Safe, Lua API 8+.",
      "insert": "game.combat.action_speed_scale()",
      "tier": "safe",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 8
      },
      "params": [],
      "returns": [
        {
          "type": "number?",
          "name": "scale",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.combat.set_action_speed_scale",
      "category": "game.combat",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Set player animation ease-speed multiplier (`0.1..5.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.",
      "insert": "game.combat.set_action_speed_scale(",
      "tier": "changes",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.combat.hitstop",
      "category": "game.combat",
      "detail": "(duration_ms, time_scale?) -> boolean?, string?",
      "doc": "Trigger temporary QPC-bounded hitstop via `FrameTimer::PrimaryScaleStore` (`10..2000` ms, `time_scale` `0.01..1.0` default `0.05`) (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.",
      "insert": "game.combat.hitstop(",
      "tier": "changes",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "duration_ms",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "time_scale?",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.combat.knockback_scale",
      "category": "game.combat",
      "detail": "() -> number?, string?",
      "doc": "Read active knockback impulse scale (`0.0..5.0`). Safe, Lua API 8+.",
      "insert": "game.combat.knockback_scale()",
      "tier": "safe",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 8
      },
      "params": [],
      "returns": [
        {
          "type": "number?",
          "name": "scale",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.combat.set_knockback_scale",
      "category": "game.combat",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale incoming `ClientPhysicsActorComponent::EnqueueImpulse` vectors (`0.0..5.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.",
      "insert": "game.combat.set_knockback_scale(",
      "tier": "changes",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.combat.life_steal",
      "category": "game.combat",
      "detail": "() -> number?, string?",
      "doc": "Read active life-steal ratio (`0.0..1.0`). Safe, Lua API 8+.",
      "insert": "game.combat.life_steal()",
      "tier": "safe",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 8
      },
      "params": [],
      "returns": [
        {
          "type": "number?",
          "name": "ratio",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.combat.set_life_steal",
      "category": "game.combat",
      "detail": "(ratio) -> boolean?, string?",
      "doc": "Heal player HP by `ratio` (`0.0..1.0`) of server damage dealt, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.",
      "insert": "game.combat.set_life_steal(",
      "tier": "changes",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "ratio",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.combat.groggy_scale",
      "category": "game.combat",
      "detail": "() -> number?, string?",
      "doc": "Read active stagger/groggy contribution multiplier (`0.0..10.0`). Safe, Lua API 8+.",
      "insert": "game.combat.groggy_scale()",
      "tier": "safe",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 8
      },
      "params": [],
      "returns": [
        {
          "type": "number?",
          "name": "scale",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.combat.set_groggy_scale",
      "category": "game.combat",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale stagger/groggy buildup (`0.0..10.0`) via `UpdateGroggyContribution`, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.",
      "insert": "game.combat.set_groggy_scale(",
      "tier": "changes",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.combat.set_stat_bonus",
      "category": "game.combat",
      "detail": "(stat, delta) -> boolean?, string?",
      "doc": "Set a differential flat maximum stat bonus (`StatusComponent::AddMaxFlat`) on an active stat entry present on the controlled player (`stat_id` or `StatusInfo` name, exact integer delta; use `set_attack_speed_scale`/`set_move_speed_scale` for speed rates), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.",
      "insert": "game.combat.set_stat_bonus(",
      "tier": "changes",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "stat",
          "type": "integer|string",
          "doc": ""
        },
        {
          "name": "delta",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.combat.clear_stat_bonuses",
      "category": "game.combat",
      "detail": "() -> boolean?, string?",
      "doc": "Revert all active differential stat bonuses set by `game.combat.set_stat_bonus` (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.",
      "insert": "game.combat.clear_stat_bonuses()",
      "tier": "changes",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 8
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.combat.stat_bonuses",
      "category": "game.combat",
      "detail": "() -> BsxCombatStatBonus[]",
      "doc": "List active tracked differential stat bonuses. Safe, Lua API 8+.",
      "insert": "game.combat.stat_bonuses()",
      "tier": "safe",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 8
      },
      "params": [],
      "returns": [
        {
          "type": "BsxCombatStatBonus[]",
          "name": "bonuses",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.buffs.has",
      "category": "game.buffs",
      "detail": "(buff, actor_key?) -> boolean?, BsxActiveBuff|string?",
      "doc": "Check whether a buff row or internal name is active on an actor (default controlled player); returns `true, buff` or `false`. Safe, Lua API 8+.",
      "insert": "game.buffs.has(",
      "tier": "safe",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "buff",
          "type": "integer|string",
          "doc": ""
        },
        {
          "name": "actor_key?",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "has_buff",
          "doc": ""
        },
        {
          "type": "BsxActiveBuff|string?",
          "name": "entry_or_reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.buffs.apply",
      "category": "game.buffs",
      "detail": "(buff, duration_ms?, actor_key?, opts?) -> boolean?, string?",
      "doc": "Queue applying a server buff (`buff_row` or `BuffInfo` name, optional `duration_ms` default `10000`, `actor_key` default player, optional opts) (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.",
      "insert": "game.buffs.apply(",
      "tier": "changes",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "buff",
          "type": "integer|string",
          "doc": ""
        },
        {
          "name": "duration_ms?",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "actor_key?",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "opts?",
          "type": "{ skill_row?: integer, skill_level?: integer, buff_index?: integer }",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.buffs.remove",
      "category": "game.buffs",
      "detail": "(uid, actor_key?) -> boolean?, string?",
      "doc": "Queue removing an active server buff by `uid` (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.",
      "insert": "game.buffs.remove(",
      "tier": "changes",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "uid",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "actor_key?",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.buffs.clear",
      "category": "game.buffs",
      "detail": "(actor_key?) -> boolean?, string?",
      "doc": "Queue clearing all active buffs on an actor (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.",
      "insert": "game.buffs.clear(",
      "tier": "changes",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "definitions",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "actor_key?",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.actors.is_groggy",
      "category": "game.actors",
      "detail": "(actor_key?) -> boolean?, string?",
      "doc": "Check whether an actor (default controlled player) is currently in a groggy/staggered state via `Actor::TestGroggy`. Safe, Lua API 8+.",
      "insert": "game.actors.is_groggy(",
      "tier": "safe",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "actor_key?",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "groggy",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.actors.add_groggy",
      "category": "game.actors",
      "detail": "(actor_or_amount, amount?, selector?) -> boolean?, string?",
      "doc": "Queue adding or removing groggy stacks on an actor (`amount` or `(actor_key, amount, selector)`) (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.",
      "insert": "game.actors.add_groggy(",
      "tier": "changes",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "actor_or_amount",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "amount?",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "selector?",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.actors.apply_impulse",
      "category": "game.actors",
      "detail": "(actor_or_dx, dx_or_dy, dy_or_dz, dz_or_scalar?, scalar_or_type?, impulse_type?) -> boolean?, string?",
      "doc": "Queue a physics impulse on an actor (or player when `actor` is omitted/`nil`) via `ClientPhysicsActorComponent::EnqueueImpulse` (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.",
      "insert": "game.actors.apply_impulse(",
      "tier": "changes",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "actor_or_dx",
          "type": "integer|table|number|nil",
          "doc": ""
        },
        {
          "name": "dx_or_dy",
          "type": "number",
          "doc": ""
        },
        {
          "name": "dy_or_dz",
          "type": "number",
          "doc": ""
        },
        {
          "name": "dz_or_scalar?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "scalar_or_type?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "impulse_type?",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.actors.stat",
      "category": "game.actors",
      "detail": "(actor_or_stat, stat?) -> BsxStatSnapshot?, string?",
      "doc": "Read a live `StatEntry` snapshot by `stat_id` or `StatusInfo` name on the player (1 arg) or `(actor, stat)` (2 args). Safe, Lua API 8+ (`SnapshotProvider=1`).",
      "insert": "game.actors.stat(",
      "tier": "safe",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "snapshots"
        ],
        "ini": [
          "[Lua] SnapshotProvider=1"
        ],
        "changes": false,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "actor_or_stat",
          "type": "integer|table|string",
          "doc": ""
        },
        {
          "name": "stat?",
          "type": "integer|string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxStatSnapshot?",
          "name": "snapshot",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.hp_regen_scale",
      "category": "game.gameplay",
      "detail": "() -> number?, string?",
      "doc": "Read active player HP regeneration scale (`0.0..10.0`). Safe, Lua API 8+.",
      "insert": "game.gameplay.hp_regen_scale()",
      "tier": "safe",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 8
      },
      "params": [],
      "returns": [
        {
          "type": "number?",
          "name": "scale",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.set_hp_regen_scale",
      "category": "game.gameplay",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale positive player HP regeneration (`0.0..10.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.",
      "insert": "game.gameplay.set_hp_regen_scale(",
      "tier": "changes",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.stamina_regen_scale",
      "category": "game.gameplay",
      "detail": "() -> number?, string?",
      "doc": "Read active player Stamina regeneration scale (`0.0..10.0`). Safe, Lua API 8+.",
      "insert": "game.gameplay.stamina_regen_scale()",
      "tier": "safe",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 8
      },
      "params": [],
      "returns": [
        {
          "type": "number?",
          "name": "scale",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.set_stamina_regen_scale",
      "category": "game.gameplay",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale positive player Stamina regeneration (`0.0..10.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.",
      "insert": "game.gameplay.set_stamina_regen_scale(",
      "tier": "changes",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.mp_regen_scale",
      "category": "game.gameplay",
      "detail": "() -> number?, string?",
      "doc": "Read active player MP regeneration scale (`0.0..10.0`). Safe, Lua API 8+.",
      "insert": "game.gameplay.mp_regen_scale()",
      "tier": "safe",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 8
      },
      "params": [],
      "returns": [
        {
          "type": "number?",
          "name": "scale",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.set_mp_regen_scale",
      "category": "game.gameplay",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale positive player MP regeneration (`0.0..10.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.",
      "insert": "game.gameplay.set_mp_regen_scale(",
      "tier": "changes",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.no_fall_damage",
      "category": "game.gameplay",
      "detail": "() -> boolean?, string?",
      "doc": "Read whether player fall damage is ignored via `FallDamageIgnoreState`. Safe, Lua API 8+.",
      "insert": "game.gameplay.no_fall_damage()",
      "tier": "safe",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 8
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "enabled",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.gameplay.set_no_fall_damage",
      "category": "game.gameplay",
      "detail": "(enabled) -> boolean?, string?",
      "doc": "Toggle ignoring player fall damage via `FallDamageIgnoreState`, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.",
      "insert": "game.gameplay.set_no_fall_damage(",
      "tier": "changes",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.audio.available",
      "category": "game.audio",
      "detail": "() -> BsxAudioAvailability",
      "doc": "Report Wwise `AK::SoundEngine` availability and observed object count. Safe, Lua API 8+.",
      "insert": "game.audio.available()",
      "tier": "safe",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 8
      },
      "params": [],
      "returns": [
        {
          "type": "BsxAudioAvailability",
          "name": "info",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.audio.event_id",
      "category": "game.audio",
      "detail": "(name) -> integer?, string?",
      "doc": "Resolve a Wwise string name to its FNV-1a ID via `AK::SoundEngine::GetIDFromString` (synthetic `Event_<id>` / `ID:<id>` names resolve directly to `<id>`). Safe, Lua API 8+.",
      "insert": "game.audio.event_id(\"",
      "tier": "safe",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "name",
          "type": "string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "integer?",
          "name": "id",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.audio.observed_objects",
      "category": "game.audio",
      "detail": "() -> integer[]",
      "doc": "List observed Wwise `AkGameObjectID` values seen at `PostEventSharedDispatch`. Safe, Lua API 8+.",
      "insert": "game.audio.observed_objects()",
      "tier": "safe",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 8
      },
      "params": [],
      "returns": [
        {
          "type": "integer[]",
          "name": "object_ids",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.audio.catalog",
      "category": "game.audio",
      "detail": "(filter?, limit?) -> BsxAudioCatalogEntry[]?, integer|string?",
      "doc": "Search loaded Wwise sound event definitions from `AudioEvent::sDefinitionRegistry` (entries without a resolved name map use `Event_<id>`). Safe, Lua API 8+.",
      "insert": "game.audio.catalog(",
      "tier": "safe",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "filter?",
          "type": "string",
          "doc": "Case-insensitive substring filter."
        },
        {
          "name": "limit?",
          "type": "integer",
          "doc": "Maximum entries to return (`1..2000`, default `200`)."
        }
      ],
      "returns": [
        {
          "type": "BsxAudioCatalogEntry[]?",
          "name": "entries",
          "doc": ""
        },
        {
          "type": "integer|string?",
          "name": "total_or_reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.audio.observed_events",
      "category": "game.audio",
      "detail": "() -> BsxAudioObservedEvent[]",
      "doc": "List live observed Wwise sound events seen at `PostEventByName` / `PostEventSharedDispatch`. Safe, Lua API 8+.",
      "insert": "game.audio.observed_events()",
      "tier": "safe",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 8
      },
      "params": [],
      "returns": [
        {
          "type": "BsxAudioObservedEvent[]",
          "name": "events",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.audio.post",
      "category": "game.audio",
      "detail": "(event, object_id?) -> integer?, string?",
      "doc": "Post a Wwise sound event by name or numeric ID (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.",
      "insert": "game.audio.post(",
      "tier": "changes",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "event",
          "type": "string|integer",
          "doc": ""
        },
        {
          "name": "object_id?",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "integer?",
          "name": "playing_id",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.audio.post_banked",
      "category": "game.audio",
      "detail": "(event, bank) -> integer?, string",
      "doc": "Post a game sound effect. If missing, request its file-backed bank and retry once. Requires ServerCommands=1. Changes approval, Lua API 10+.",
      "insert": "game.audio.post_banked(",
      "tier": "changes",
      "luaApi": "Lua API 10+",
      "status": "preview",
      "statusNote": "Experimental API 10. Requests a named game sound bank on demand. Check the playing ID and listen in game.",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 10
      },
      "params": [
        {
          "name": "event",
          "type": "string",
          "doc": "Lowercase sfx_ event name or env_oneshot_thunder_2d_common."
        },
        {
          "name": "bank",
          "type": "string",
          "doc": "Lowercase sfx_ bank name without path or extension, or env_oneshot_thunder_2d for that thunderclap."
        }
      ],
      "returns": [
        {
          "type": "integer?",
          "name": "playing_id",
          "doc": "Acceptance does not guarantee audible playback."
        },
        {
          "type": "string",
          "name": "detail",
          "doc": "Resident, bank status, or reason for failure."
        }
      ]
    },
    {
      "name": "game.audio.stop",
      "category": "game.audio",
      "detail": "(playing_id?) -> boolean?, string?",
      "doc": "Stop a specific playing ID or all sounds if omitted (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.",
      "insert": "game.audio.stop(",
      "tier": "changes",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "playing_id?",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.audio.set_rtpc",
      "category": "game.audio",
      "detail": "(rtpc, value, object_id?) -> boolean?, string?",
      "doc": "Set a Wwise RTPC value by name or numeric ID (`[Lua] ServerCommands=1`; `true` confirms Wwise queued the call, not that the name exists in a soundbank). Changes approval, Lua API 8+.",
      "insert": "game.audio.set_rtpc(",
      "tier": "changes",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "rtpc",
          "type": "string|integer",
          "doc": ""
        },
        {
          "name": "value",
          "type": "number",
          "doc": ""
        },
        {
          "name": "object_id?",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.audio.set_state",
      "category": "game.audio",
      "detail": "(group, state) -> boolean?, string?",
      "doc": "Set a Wwise State group/state pair (`[Lua] ServerCommands=1`; `true` confirms Wwise queued the call, not that the names exist in a soundbank). Changes approval, Lua API 8+.",
      "insert": "game.audio.set_state(",
      "tier": "changes",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "group",
          "type": "string",
          "doc": ""
        },
        {
          "name": "state",
          "type": "string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.audio.set_switch",
      "category": "game.audio",
      "detail": "(group, state, object_id?) -> boolean?, string?",
      "doc": "Set a Wwise Switch group/state pair (`[Lua] ServerCommands=1`; `true` confirms Wwise queued the call, not that the names exist in a soundbank). Changes approval, Lua API 8+.",
      "insert": "game.audio.set_switch(",
      "tier": "changes",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "group",
          "type": "string",
          "doc": ""
        },
        {
          "name": "state",
          "type": "string",
          "doc": ""
        },
        {
          "name": "object_id?",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.day_speed",
      "category": "game.world",
      "detail": "() -> number?, string?",
      "doc": "Read active time-of-day speed scale (`0.0..20.0`). Safe, Lua API 8+.",
      "insert": "game.world.day_speed()",
      "tier": "safe",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 8
      },
      "params": [],
      "returns": [
        {
          "type": "number?",
          "name": "scale",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.set_day_speed",
      "category": "game.world",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale time-of-day progression (`0.0..20.0`, `0` pauses), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.",
      "insert": "game.world.set_day_speed(",
      "tier": "changes",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.fast_travel_anywhere",
      "category": "game.world",
      "detail": "() -> boolean?, string?",
      "doc": "Read whether WorldMap fast-travel restrictions are bypassed. Safe, Lua API 8+.",
      "insert": "game.world.fast_travel_anywhere()",
      "tier": "safe",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 8
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "enabled",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.set_fast_travel_anywhere",
      "category": "game.world",
      "detail": "(enabled) -> boolean?, string?",
      "doc": "Bypass or restore WorldMap fast-travel restrictions, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.",
      "insert": "game.world.set_fast_travel_anywhere(",
      "tier": "changes",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.spawned_actors",
      "category": "game.world",
      "detail": "() -> BsxSpawnedActorEntry[]",
      "doc": "List actors currently spawned by `game.world.spawn_actor`. Safe, Lua API 9+.",
      "insert": "game.world.spawned_actors()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "BsxSpawnedActorEntry[]",
          "name": "items",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.pacify_enemies",
      "category": "game.world",
      "detail": "() -> boolean",
      "doc": "Return whether global enemy aggro suppression is enabled. Safe, Lua API 9+.",
      "insert": "game.world.pacify_enemies()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "enabled",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.spawn_actor",
      "category": "game.world",
      "detail": "(character_key, options?) -> boolean?, string?",
      "doc": "Queue spawning test actors on the server thread (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.world.spawn_actor(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "character_key",
          "type": "integer",
          "doc": "Nonzero character table key (e.g. 54104 for Bleed Bandit Sword, 1002198 for Training Dummy)."
        },
        {
          "name": "options?",
          "type": "BsxSpawnActorOptions",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.despawn_actor",
      "category": "game.world",
      "detail": "(actor_key) -> boolean?, string?",
      "doc": "Queue logging out / despawning a specific actor by actor_key (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.world.despawn_actor(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "actor_key",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.clear_spawned_actors",
      "category": "game.world",
      "detail": "() -> integer?, string?",
      "doc": "Queue logging out / despawning all actors created via `game.world.spawn_actor` (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.world.clear_spawned_actors()",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "integer?",
          "name": "cleared",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.set_actor_pacified",
      "category": "game.world",
      "detail": "(actor_key, enabled) -> boolean?, string?",
      "doc": "Enable or disable AI detection/targeting suppression for one actor key (reverted on pause/unload) (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.world.set_actor_pacified(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "actor_key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.set_pacify_enemies",
      "category": "game.world",
      "detail": "(enabled) -> boolean?, string?",
      "doc": "Enable or disable global AI detection/targeting suppression for nearby enemies (reverted on pause/unload) (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.world.set_pacify_enemies(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.spawn_prop",
      "category": "game.world",
      "detail": "(prefab_path_or_gimmick_key, options?) -> boolean?, string?",
      "doc": "Queue spawning destructible gimmick props on the server thread via `CreateServerActorDesc_InstantGimmick` (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.world.spawn_prop(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "prefab_path_or_gimmick_key",
          "type": "string|integer",
          "doc": "Printable `/object/...` prefab path (max 256 bytes, no `..`) or nonzero `GimmickInfo` key."
        },
        {
          "name": "options?",
          "type": "BsxSpawnPropOptions",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.despawn_prop",
      "category": "game.world",
      "detail": "(actor_key) -> boolean?, string?",
      "doc": "Queue logging out / despawning a specific spawned prop by `actor_key` (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.world.despawn_prop(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "actor_key",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.clear_spawned_props",
      "category": "game.world",
      "detail": "() -> integer?, string?",
      "doc": "Queue logging out / despawning all tracked props created via `game.world.spawn_prop` (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.world.clear_spawned_props()",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "integer?",
          "name": "cleared",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.spawned_props",
      "category": "game.world",
      "detail": "() -> BsxSpawnedPropEntry[]",
      "doc": "List tracked props currently spawned by `game.world.spawn_prop` (capped at 128). Safe, Lua API 9+.",
      "insert": "game.world.spawned_props()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "BsxSpawnedPropEntry[]",
          "name": "items",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.world.list_destructible_props",
      "category": "game.world",
      "detail": "(filter?, limit?) -> BsxDestructiblePropEntry[]?, integer|string",
      "doc": "List destructible gimmick prefabs from `GimmickInfoManager` (`breakable_id ~= 0xFFFF`, `break_level < 11`). Safe, Lua API 9+.",
      "insert": "game.world.list_destructible_props(",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "world"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "filter?",
          "type": "string",
          "doc": "Case-insensitive substring filter against prefab path or gimmick key (max 128 bytes)."
        },
        {
          "name": "limit?",
          "type": "integer",
          "doc": "Maximum entries returned (1..256, default 64)."
        }
      ],
      "returns": [
        {
          "type": "BsxDestructiblePropEntry[]?",
          "name": "entries",
          "doc": ""
        },
        {
          "type": "integer|string",
          "name": "total_or_reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.render.resolution_scale",
      "category": "game.render",
      "detail": "() -> number?, string?",
      "doc": "Read active `RenderDevice` resolution scale (`0.25..2.0`). Safe, Lua API 8+.",
      "insert": "game.render.resolution_scale()",
      "tier": "safe",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 8
      },
      "params": [],
      "returns": [
        {
          "type": "number?",
          "name": "scale",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.render.set_resolution_scale",
      "category": "game.render",
      "detail": "(scale?) -> boolean?, string?",
      "doc": "Set `RenderDevice` resolution scale (`0.25..2.0`, or `nil` to revert) (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.",
      "insert": "game.render.set_resolution_scale(",
      "tier": "changes",
      "luaApi": "Lua API 8+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 8
      },
      "params": [
        {
          "name": "scale?",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.camera.distance_scale",
      "category": "game.camera",
      "detail": "() -> number",
      "doc": "Read active third-person camera distance multiplier (`0.25..4.0`). Safe, Lua API 9+.",
      "insert": "game.camera.distance_scale()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "camera"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.camera.set_distance_scale",
      "category": "game.camera",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale third-person follow camera distance (`0.25..4.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.camera.set_distance_scale(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "camera",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.camera.offset",
      "category": "game.camera",
      "detail": "() -> BsxCameraOffset",
      "doc": "Read active third-person camera pivot offset overrides (`{ x, y, z }`). Safe, Lua API 9+.",
      "insert": "game.camera.offset()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "camera"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "BsxCameraOffset",
          "name": "offset",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.camera.set_offset",
      "category": "game.camera",
      "detail": "(x, y, z) -> boolean?, string?",
      "doc": "Override third-person camera pivot offsets in meters (`x` and `y` in `-3..3`, `z` in `-5..5`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.camera.set_offset(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "camera",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "z",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.camera.turn_speed",
      "category": "game.camera",
      "detail": "() -> BsxCameraTurnSpeed",
      "doc": "Read active third-person camera yaw and pitch rotation speed multipliers. Safe, Lua API 9+.",
      "insert": "game.camera.turn_speed()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "camera"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "BsxCameraTurnSpeed",
          "name": "speed",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.camera.set_turn_speed",
      "category": "game.camera",
      "detail": "(yaw, pitch?) -> boolean?, string?",
      "doc": "Scale third-person camera yaw and optional pitch turn speeds (`0.1..5.0`; omitting `pitch` matches `yaw`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.camera.set_turn_speed(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "camera",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "yaw",
          "type": "number",
          "doc": ""
        },
        {
          "name": "pitch?",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.camera.rig",
      "category": "game.camera",
      "detail": "() -> BsxCameraRig?, string?",
      "doc": "Read full third-person camera rig configuration (distance, offsets, turn speed, damping, smoothing, sway, pitch zoom, and camera shake). Safe, Lua API 9+.",
      "insert": "game.camera.rig()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "camera"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "BsxCameraRig?",
          "name": "rig",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.camera.set_rig",
      "category": "game.camera",
      "detail": "(options?) -> boolean?, string?",
      "doc": "Apply one or more third-person camera rig overrides (or `nil` to reset all rig fields), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.camera.set_rig(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "camera",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "options?",
          "type": "BsxCameraRigOpts",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.camera.reset_rig",
      "category": "game.camera",
      "detail": "() -> boolean?, string?",
      "doc": "Revert all third-person camera rig overrides owned by this script (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.camera.reset_rig()",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "camera",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.input.gamepad_camera",
      "category": "game.input",
      "detail": "() -> BsxGamepadCamera?, string?",
      "doc": "Read right-stick gamepad camera sensitivity, deadzone, and curve settings. Safe, Lua API 9+.",
      "insert": "game.input.gamepad_camera()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "BsxGamepadCamera?",
          "name": "config",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.input.set_gamepad_camera",
      "category": "game.input",
      "detail": "(options?) -> boolean?, string?",
      "doc": "Configure right-stick gamepad camera sensitivity, deadzones, and curve (or `nil` to reset), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.input.set_gamepad_camera(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "options?",
          "type": "BsxGamepadCameraOpts",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.input.reset_gamepad_camera",
      "category": "game.input",
      "detail": "() -> boolean?, string?",
      "doc": "Revert all gamepad camera overrides owned by this script (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.input.reset_gamepad_camera()",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.ui.letterbox",
      "category": "game.ui",
      "detail": "() -> BsxHudLetterbox",
      "doc": "Read active cinematic letterbox toggle and bar height scale. Safe, Lua API 9+.",
      "insert": "game.ui.letterbox()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "hud"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "BsxHudLetterbox",
          "name": "letterbox",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.ui.set_letterbox",
      "category": "game.ui",
      "detail": "(enabled_or_opts, scale?) -> boolean?, string?",
      "doc": "Toggle or scale cinematic letterbox bars via `(enabled, scale?)` or `{ enabled?, scale? }`, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.ui.set_letterbox(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "hud",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "enabled_or_opts",
          "type": "boolean|BsxHudLetterboxOpts",
          "doc": ""
        },
        {
          "name": "scale?",
          "type": "number",
          "doc": "Finite `0.0..4.0` when first argument is boolean."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.ui.hud_elements",
      "category": "game.ui",
      "detail": "() -> BsxHudElement[]?, string?",
      "doc": "List tracked native HUD panel elements and their resolved visibility/override state. Safe, Lua API 9+.",
      "insert": "game.ui.hud_elements()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "hud"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "BsxHudElement[]?",
          "name": "elements",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.ui.hud_element",
      "category": "game.ui",
      "detail": "(name) -> BsxHudElement?, string?",
      "doc": "Inspect a single native HUD panel element by name (`UiControl::FindByName`). Safe, Lua API 9+.",
      "insert": "game.ui.hud_element(\"",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "hud"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "name",
          "type": "string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "BsxHudElement?",
          "name": "element",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.ui.set_hud_element",
      "category": "game.ui",
      "detail": "(name, visible) -> boolean?, string?",
      "doc": "Show or hide a named native HUD panel element on the UI thread, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.ui.set_hud_element(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "hud",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "name",
          "type": "string",
          "doc": ""
        },
        {
          "name": "visible",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.ui.add_class",
      "category": "game.ui",
      "detail": "(name, class_name) -> boolean?, string?",
      "doc": "Add a UI style class to a named native HUD panel element on the UI thread, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.ui.add_class(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "hud",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "name",
          "type": "string",
          "doc": ""
        },
        {
          "name": "class_name",
          "type": "string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.ui.remove_class",
      "category": "game.ui",
      "detail": "(name, class_name) -> boolean?, string?",
      "doc": "Remove a UI style class from a named native HUD panel element on the UI thread, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.ui.remove_class(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "hud",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "name",
          "type": "string",
          "doc": ""
        },
        {
          "name": "class_name",
          "type": "string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.ui.set_float_property",
      "category": "game.ui",
      "detail": "(name, prop_id, value, flag?) -> boolean?, string?",
      "doc": "Set a float UI style property (`0..255`) on a named native HUD panel element on the UI thread (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.ui.set_float_property(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "hud",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "name",
          "type": "string",
          "doc": ""
        },
        {
          "name": "prop_id",
          "type": "integer",
          "doc": "`0..255`."
        },
        {
          "name": "value",
          "type": "number",
          "doc": ""
        },
        {
          "name": "flag?",
          "type": "integer",
          "doc": "`0..255` (default `1`)."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.ui.clear_hud_overrides",
      "category": "game.ui",
      "detail": "() -> boolean?, string?",
      "doc": "Revert all native HUD element visibility and style class overrides owned by this script (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.ui.clear_hud_overrides()",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "hud",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.settings",
      "category": "game.blood",
      "detail": "() -> BsxBloodSettings?, string?",
      "doc": "Read active blood decal, splatter, pool, body decal cap, filter, and wash-off availability settings. Safe, Lua API 9+.",
      "insert": "game.blood.settings()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "BsxBloodSettings?",
          "name": "settings",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.status",
      "category": "game.blood",
      "detail": "() -> BsxBloodStatus?, string?",
      "doc": "Read blood hook readiness and live body-decal, blood-effect, and ground-decal match counters. Safe, Lua API 9+.",
      "insert": "game.blood.status()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "BsxBloodStatus?",
          "name": "status",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.decal_lifetime_scale",
      "category": "game.blood",
      "detail": "() -> number",
      "doc": "Read active blood decal lifetime scale (`0.05..100.0`). Safe, Lua API 9+.",
      "insert": "game.blood.decal_lifetime_scale()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.splatter_scale",
      "category": "game.blood",
      "detail": "() -> number",
      "doc": "Read active blood splatter particle scale (`0.05..10.0`). Safe, Lua API 9+.",
      "insert": "game.blood.splatter_scale()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.get_droplet_count_scale",
      "category": "game.blood",
      "detail": "() -> number",
      "doc": "Read active blood droplet count multiplier (`0.05..20.0`). Safe, Lua API 9+.",
      "insert": "game.blood.get_droplet_count_scale()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.get_spray_velocity_scale",
      "category": "game.blood",
      "detail": "() -> number",
      "doc": "Read active blood spray velocity multiplier (`0.0..20.0`). Safe, Lua API 9+.",
      "insert": "game.blood.get_spray_velocity_scale()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.get_gravity_scale",
      "category": "game.blood",
      "detail": "() -> number",
      "doc": "Read active blood emitter gravity multiplier (`-5.0..10.0`). Safe, Lua API 9+.",
      "insert": "game.blood.get_gravity_scale()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.get_sim_speed_scale",
      "category": "game.blood",
      "detail": "() -> number",
      "doc": "Read active blood particle simulation speed multiplier (`0.05..10.0`). Safe, Lua API 9+.",
      "insert": "game.blood.get_sim_speed_scale()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.get_opacity_scale",
      "category": "game.blood",
      "detail": "() -> number",
      "doc": "Read active blood emitter opacity multiplier (`0.0..10.0`). Safe, Lua API 9+.",
      "insert": "game.blood.get_opacity_scale()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.get_decal_all_surfaces",
      "category": "game.blood",
      "detail": "() -> boolean",
      "doc": "Read whether ground blood decals project onto all surfaces (`+0x324` mask). Safe, Lua API 9+.",
      "insert": "game.blood.get_decal_all_surfaces()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "enabled",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.get_wetness_duration_scale",
      "category": "game.blood",
      "detail": "() -> number",
      "doc": "Read independent body blood wetness duration multiplier (`0.05..100.0`). Safe, Lua API 9+.",
      "insert": "game.blood.get_wetness_duration_scale()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.get_crisp_blood_decals",
      "category": "game.blood",
      "detail": "() -> boolean",
      "doc": "Read whether Variable Rate Shading blur is disabled on ground blood decals (`clone+0x3D0 = 0`, `clone+0x42E = 1`). Safe, Lua API 9+.",
      "insert": "game.blood.get_crisp_blood_decals()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "enabled",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.get_blood_tint_r",
      "category": "game.blood",
      "detail": "() -> number",
      "doc": "Read red blood tint multiplier (`-1.0` = native, or `0.05..2.0`). Safe, Lua API 9+.",
      "insert": "game.blood.get_blood_tint_r()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "value",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.get_blood_tint_g",
      "category": "game.blood",
      "detail": "() -> number",
      "doc": "Read green blood tint multiplier (`-1.0` = native, or `0.05..2.0`). Safe, Lua API 9+.",
      "insert": "game.blood.get_blood_tint_g()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "value",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.get_blood_tint_b",
      "category": "game.blood",
      "detail": "() -> number",
      "doc": "Read blue blood tint multiplier (`-1.0` = native, or `0.05..2.0`). Safe, Lua API 9+.",
      "insert": "game.blood.get_blood_tint_b()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "value",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.get_body_wet_gloss",
      "category": "game.blood",
      "detail": "() -> number",
      "doc": "Read body-blood wetness gloss floor (`-1.0` = native, or `0.0..1.0`). Safe, Lua API 9+.",
      "insert": "game.blood.get_body_wet_gloss()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "value",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.get_body_stain_opacity",
      "category": "game.blood",
      "detail": "() -> number",
      "doc": "Read body-blood stain opacity multiplier (`-1.0` = native, or `0.2..2.5`). Safe, Lua API 9+.",
      "insert": "game.blood.get_body_stain_opacity()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "value",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.get_body_slope_sharpness",
      "category": "game.blood",
      "detail": "() -> number",
      "doc": "Read body-blood normal/slope sharpness (`-1.0` = native, or `0.0..1.0`). Safe, Lua API 9+.",
      "insert": "game.blood.get_body_slope_sharpness()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "value",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.get_body_blood_scale",
      "category": "game.blood",
      "detail": "() -> number",
      "doc": "Read body-blood decal box scale (`0.25..3.0`, default `1.0`). Safe, Lua API 9+.",
      "insert": "game.blood.get_body_blood_scale()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.get_unlimited_blood_pools",
      "category": "game.blood",
      "detail": "() -> boolean",
      "doc": "Read whether the global 5-pool `EffectLimitManager` (`6279`) eviction limit is bypassed for blood effects. Safe, Lua API 9+.",
      "insert": "game.blood.get_unlimited_blood_pools()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "enabled",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.get_multi_hit_blood_count",
      "category": "game.blood",
      "detail": "() -> integer",
      "doc": "Read `SkinnedDecal::MultiHitBloodCount` (`1..5`, native default `3`). Safe, Lua API 9+.",
      "insert": "game.blood.get_multi_hit_blood_count()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "integer",
          "name": "count",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.get_weapon_blood_lifetime_scale",
      "category": "game.blood",
      "detail": "() -> number",
      "doc": "Read weapon blade blood stain and drip lifetime multiplier (`0.5..10.0`, default `1.0`). Safe, Lua API 9+.",
      "insert": "game.blood.get_weapon_blood_lifetime_scale()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.get_weapon_blood_opacity_scale",
      "category": "game.blood",
      "detail": "() -> number",
      "doc": "Read weapon blade blood stain opacity multiplier (`0.5..3.0`, default `1.0`). Safe, Lua API 9+.",
      "insert": "game.blood.get_weapon_blood_opacity_scale()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.get_player_attacker_spatter",
      "category": "game.blood",
      "detail": "() -> boolean",
      "doc": "Read whether melee hit blood spatter onto Kliff (`AddSkinnedDecal` `6280`) is enabled. Safe, Lua API 9+.",
      "insert": "game.blood.get_player_attacker_spatter()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "enabled",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.get_player_spatter_intensity",
      "category": "game.blood",
      "detail": "() -> number",
      "doc": "Read Kliff attacker blood spatter intensity multiplier (`0.2..3.0`, default `1.0`). Safe, Lua API 9+.",
      "insert": "game.blood.get_player_spatter_intensity()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.get_player_blood_duration_sec",
      "category": "game.blood",
      "detail": "() -> number",
      "doc": "Read Kliff attacker blood spatter fade duration in seconds (`15.0..300.0`, default `90.0`). Safe, Lua API 9+.",
      "insert": "game.blood.get_player_blood_duration_sec()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "seconds",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.get_spawn_hit_blood_pools",
      "category": "game.blood",
      "detail": "() -> boolean",
      "doc": "Read whether dedicated raycast hit floor and wall blood decals (`BloodVfxPool`) are enabled. Safe, Lua API 9+.",
      "insert": "game.blood.get_spawn_hit_blood_pools()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "enabled",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.get_corpse_bleed_pools",
      "category": "game.blood",
      "detail": "() -> boolean",
      "doc": "Read whether expanding blood pools under settled dead NPC corpses are enabled. Safe, Lua API 9+.",
      "insert": "game.blood.get_corpse_bleed_pools()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "enabled",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.get_arterial_spray_bursts",
      "category": "game.blood",
      "detail": "() -> boolean",
      "doc": "Read whether directional arterial spray bursts on hits and kills are enabled. Safe, Lua API 9+.",
      "insert": "game.blood.get_arterial_spray_bursts()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "enabled",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.get_bloody_footprints",
      "category": "game.blood",
      "detail": "() -> boolean",
      "doc": "Read whether bloody footprints when walking through fresh blood pools are enabled. Safe, Lua API 9+.",
      "insert": "game.blood.get_bloody_footprints()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "enabled",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.get_max_spawned_blood_pools",
      "category": "game.blood",
      "detail": "() -> integer",
      "doc": "Read the dedicated `BloodVfxPool` FIFO ring buffer capacity (`32..256`, default `128`). Safe, Lua API 9+.",
      "insert": "game.blood.get_max_spawned_blood_pools()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "integer",
          "name": "count",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.get_spawned_blood_scale",
      "category": "game.blood",
      "detail": "() -> number",
      "doc": "Read the `BloodVfxPool` spawned blood size multiplier (`0.15..2.5`, default `1.0`). Safe, Lua API 9+.",
      "insert": "game.blood.get_spawned_blood_scale()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_decal_lifetime_scale",
      "category": "game.blood",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale blood decal lifetime (`0.05..100.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_decal_lifetime_scale(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_decal_fade_scale",
      "category": "game.blood",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale blood decal fade duration (`0.05..20.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_decal_fade_scale(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_splatter_scale",
      "category": "game.blood",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale blood splatter burst size (`0.05..10.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_splatter_scale(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_splatter_lifetime_scale",
      "category": "game.blood",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale blood splatter effect duration (`0.05..100.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_splatter_lifetime_scale(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_pool_scale",
      "category": "game.blood",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale ground blood pool size (`0.05..10.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_pool_scale(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_pool_lifetime_scale",
      "category": "game.blood",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale ground blood pool and decal emitter lifetime (`0.1..30.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_pool_lifetime_scale(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_max_body_decals",
      "category": "game.blood",
      "detail": "(count) -> boolean?, string?",
      "doc": "Set per-actor maximum simultaneous character body blood decals (`6..32`, native default `6`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_max_body_decals(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "count",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_droplet_count_scale",
      "category": "game.blood",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale blood droplet spawn count and pool cap (`0.05..20.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_droplet_count_scale(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_spray_velocity_scale",
      "category": "game.blood",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale blood spray emission speed (`0.0..20.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_spray_velocity_scale(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_gravity_scale",
      "category": "game.blood",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale blood emitter gravity (`-5.0..10.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_gravity_scale(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_sim_speed_scale",
      "category": "game.blood",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale blood particle simulation speed (`0.05..10.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_sim_speed_scale(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_opacity_scale",
      "category": "game.blood",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale blood particle and decal opacity (`0.0..10.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_opacity_scale(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_decal_all_surfaces",
      "category": "game.blood",
      "detail": "(enabled) -> boolean?, string?",
      "doc": "Allow ground blood decals on all surface masks (`+0x324 |= 0xDF` and cull-mask clear), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_decal_all_surfaces(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_wetness_duration_scale",
      "category": "game.blood",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale body blood wetness duration (`0.05..100.0`) independently of stain lifetime, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_wetness_duration_scale(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_crisp_blood_decals",
      "category": "game.blood",
      "detail": "(enabled) -> boolean?, string?",
      "doc": "Disable Variable Rate Shading blur on ground blood decals (`clone+0x3D0 = 0`, `clone+0x42E = 1`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_crisp_blood_decals(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_blood_tint_r",
      "category": "game.blood",
      "detail": "(value) -> boolean?, string?",
      "doc": "Set red blood tint multiplier for ground and body blood (`-1.0` = native, or `0.05..2.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_blood_tint_r(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "value",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_blood_tint_g",
      "category": "game.blood",
      "detail": "(value) -> boolean?, string?",
      "doc": "Set green blood tint multiplier for ground and body blood (`-1.0` = native, or `0.05..2.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_blood_tint_g(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "value",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_blood_tint_b",
      "category": "game.blood",
      "detail": "(value) -> boolean?, string?",
      "doc": "Set blue blood tint multiplier for ground and body blood (`-1.0` = native, or `0.05..2.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_blood_tint_b(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "value",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_body_wet_gloss",
      "category": "game.blood",
      "detail": "(value) -> boolean?, string?",
      "doc": "Set minimum body-blood wetness gloss floor (`-1.0` = native, or `0.0..1.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_body_wet_gloss(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "value",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_body_stain_opacity",
      "category": "game.blood",
      "detail": "(value) -> boolean?, string?",
      "doc": "Set body-blood stain opacity multiplier (`-1.0` = native, or `0.2..2.5`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_body_stain_opacity(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "value",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_body_slope_sharpness",
      "category": "game.blood",
      "detail": "(value) -> boolean?, string?",
      "doc": "Set body-blood normal/slope sharpness (`-1.0` = native, or `0.0..1.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_body_slope_sharpness(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "value",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_body_blood_scale",
      "category": "game.blood",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale body-blood projection box XYZ size (`0.25..3.0`, default `1.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_body_blood_scale(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_unlimited_blood_pools",
      "category": "game.blood",
      "detail": "(enabled) -> boolean?, string?",
      "doc": "Bypass `EffectLimitManager::Register` (`6279`) 5-pool global eviction limit for blood effects, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_unlimited_blood_pools(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_multi_hit_blood_count",
      "category": "game.blood",
      "detail": "(count) -> boolean?, string?",
      "doc": "Set `SkinnedDecal::MultiHitBloodCount` (`1..5`, native default `3`, ID `6281`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_multi_hit_blood_count(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "count",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_weapon_blood_lifetime_scale",
      "category": "game.blood",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale weapon blade blood stain and drip duration (`0.5..10.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_weapon_blood_lifetime_scale(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_weapon_blood_opacity_scale",
      "category": "game.blood",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale weapon blade blood stain opacity (`0.5..3.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_weapon_blood_opacity_scale(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_player_attacker_spatter",
      "category": "game.blood",
      "detail": "(enabled) -> boolean?, string?",
      "doc": "Enable or disable projecting melee hit blood onto Kliff's body/armor via `AddSkinnedDecal` (`6280`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_player_attacker_spatter(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_player_spatter_intensity",
      "category": "game.blood",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Set Kliff attacker blood spatter size and opacity intensity (`0.2..3.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_player_spatter_intensity(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_player_blood_duration_sec",
      "category": "game.blood",
      "detail": "(seconds) -> boolean?, string?",
      "doc": "Set Kliff attacker blood spatter fade duration in seconds (`15.0..300.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_player_blood_duration_sec(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "seconds",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_spawn_hit_blood_pools",
      "category": "game.blood",
      "detail": "(enabled) -> boolean?, string?",
      "doc": "Enable or disable spawning dedicated raycast floor and wall blood decals on melee hits (`BloodVfxPool`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_spawn_hit_blood_pools(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_corpse_bleed_pools",
      "category": "game.blood",
      "detail": "(enabled) -> boolean?, string?",
      "doc": "Enable or disable spawning expanding blood pools under settled dead NPC corpses (`BloodVfxPool`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_corpse_bleed_pools(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_arterial_spray_bursts",
      "category": "game.blood",
      "detail": "(enabled) -> boolean?, string?",
      "doc": "Enable or disable spawning directional arterial spray bursts on hits and kills (`BloodVfxPool`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_arterial_spray_bursts(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_bloody_footprints",
      "category": "game.blood",
      "detail": "(enabled) -> boolean?, string?",
      "doc": "Enable or disable leaving fading bloody footprints when Kliff walks through fresh blood pools (`BloodVfxPool`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_bloody_footprints(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_max_spawned_blood_pools",
      "category": "game.blood",
      "detail": "(count) -> boolean?, string?",
      "doc": "Set dedicated `BloodVfxPool` FIFO ring buffer capacity (`32..256`, default `128`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_max_spawned_blood_pools(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "count",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_spawned_blood_scale",
      "category": "game.blood",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Set `BloodVfxPool` spawned blood size multiplier (`0.15..2.5`, default `1.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_spawned_blood_scale(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.clear_spawned_blood",
      "category": "game.blood",
      "detail": "() -> boolean?, string?",
      "doc": "Clear all active pools, sprays, and footprints spawned by the dedicated `BloodVfxPool` (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.clear_spawned_blood()",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.clean_player_blood",
      "category": "game.blood",
      "detail": "() -> boolean?, string?",
      "doc": "Rapidly wash off active attacker blood decals injected onto Kliff (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.clean_player_blood()",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.set_settings",
      "category": "game.blood",
      "detail": "(options?) -> boolean?, string?",
      "doc": "Apply one or more blood decal/splatter/visual/filter settings (or `nil` to reset), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.set_settings(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "Setting wash_off_enabled=true fails closed when swim wash-off actor water state is unavailable; tunes ground/body blood, unlimited blood pools (6279), multi-hit blood count (6281), weapon blood, Kliff attacker spatter (6280), and BloodVfxPool spawning.",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "options?",
          "type": "BsxBloodSettingsOpts",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.configure",
      "category": "game.blood",
      "detail": "(options?) -> boolean?, string?",
      "doc": "Alias for `game.blood.set_settings(options)`. Changes approval, Lua API 9+.",
      "insert": "game.blood.configure(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "Setting wash_off_enabled=true fails closed when swim wash-off actor water state is unavailable; tunes ground/body blood, unlimited blood pools (6279), multi-hit blood count (6281), weapon blood, Kliff attacker spatter (6280), and BloodVfxPool spawning.",
      "requires": {
        "uses": [
          "blood"
        ],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "options?",
          "type": "BsxBloodSettingsOpts",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.blood.reset",
      "category": "game.blood",
      "detail": "() -> boolean?, string?",
      "doc": "Revert all blood settings overrides owned by this script (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.blood.reset()",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "blood",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.destruction",
      "category": "game.physics",
      "detail": "() -> BsxDestructionSettings?, string?",
      "doc": "Read active destruction debris lifetime, max pieces, fade, distance, and persistence settings. Safe, Lua API 9+.",
      "insert": "game.physics.destruction()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "BsxDestructionSettings?",
          "name": "settings",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.npc_collision",
      "category": "game.physics",
      "detail": "() -> boolean",
      "doc": "Read whether NPC-vs-player collision push/overlap is enabled (`true` = normal native collision). Safe, Lua API 9+.",
      "insert": "game.physics.npc_collision()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "enabled",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.ragdoll_state",
      "category": "game.physics",
      "detail": "() -> BsxRagdollState?, string?",
      "doc": "Read observed native ragdoll preset IDs and availability. Safe, Lua API 9+.",
      "insert": "game.physics.ragdoll_state()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "BsxRagdollState?",
          "name": "state",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.set_destruction",
      "category": "game.physics",
      "detail": "(options?) -> boolean?, string?",
      "doc": "Configure Havok debris persistence, lifetime, max piece cap, fade, and draw distance (or `nil` to reset), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.set_destruction(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "options?",
          "type": "BsxDestructionOpts",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.reset_destruction",
      "category": "game.physics",
      "detail": "() -> boolean?, string?",
      "doc": "Revert all destruction overrides owned by this script (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.reset_destruction()",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.set_npc_collision",
      "category": "game.physics",
      "detail": "(enabled) -> boolean?, string?",
      "doc": "Toggle NPC-vs-player collision response (`false` disables pushback; dynamically resolved via `ClientActor`'s collision helper), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.set_npc_collision(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.trigger_ragdoll",
      "category": "game.physics",
      "detail": "(preset?, actor_key?, duration_sec?) -> boolean?, string?",
      "doc": "Trigger a native ragdoll preset (`0..6` legacy defaults, `7..16` `PARagdollState` values, enum state names such as `'upper_additive_pulse'` / `'upper_body_spring'` / `'limbs_spring'`, or any `ragdollpresets.xml` preset name, default `1` / `'dynamic'`) on the controlled player or target `actor_key` for an optional `duration_sec` (`0.1..600.0`; nil or `<= 0` stays active until `'off'`) (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.trigger_ragdoll(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "preview",
      "statusNote": "Supports presets 0..16, enum names, or ragdollpresets.xml names with optional actor_key and duration_sec; living actors still keep capsule collision until death (use trigger_fall for full-body tumbles).",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "preset?",
          "type": "integer|string",
          "doc": "Built-in `0..6`, `PARagdollState` `0..16`, enum name, or `ragdollpresets.xml` preset name (default `1` / `'dynamic'`)."
        },
        {
          "name": "actor_key?",
          "type": "integer",
          "doc": "Optional actor key (0 or nil = controlled player)."
        },
        {
          "name": "duration_sec?",
          "type": "number",
          "doc": "Optional auto-recovery duration in seconds (`0.1..600.0`; nil or `<= 0` stays active until `'off'`)."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.trigger_fall",
      "category": "game.physics",
      "detail": "(actor_key?, options?) -> boolean?, string?",
      "doc": "Trigger the engine's native living fall / tumble state (`ProcessFall` / `RequestFall` + AI stand-up recovery) on the controlled player (`actor_key` nil or `0`) or a living NPC (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.trigger_fall(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "actor_key?",
          "type": "integer",
          "doc": "Optional actor key (0 or nil = controlled player)."
        },
        {
          "name": "options?",
          "type": "BsxLivingFallOpts",
          "doc": "Optional directional push impulse and cliff-fall flag."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.ragdoll_tuning",
      "category": "game.physics",
      "detail": "() -> BsxRagdollTuning?, string?",
      "doc": "Read active ragdoll impulse, velocity, transition, free-fall, motor stiffness, and dead-body persistence tuning. Safe, Lua API 9+.",
      "insert": "game.physics.ragdoll_tuning()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "BsxRagdollTuning?",
          "name": "tuning",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.set_ragdoll_tuning",
      "category": "game.physics",
      "detail": "(options?) -> boolean?, string?",
      "doc": "Configure ragdoll impulse scaling, upward lift, inherited velocity, blend transition speed, instant free-fall, motor stiffness, and corpse persistence (or `nil` to reset), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.set_ragdoll_tuning(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "options?",
          "type": "BsxRagdollTuningOpts",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.reset_ragdoll_tuning",
      "category": "game.physics",
      "detail": "() -> boolean?, string?",
      "doc": "Revert all ragdoll and corpse persistence overrides owned by this script (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.reset_ragdoll_tuning()",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.get_ragdoll_never_freeze",
      "category": "game.physics",
      "detail": "() -> boolean",
      "doc": "Read whether ragdoll velocity stabilizer and sleep/freeze timers are disabled. Safe, Lua API 9+.",
      "insert": "game.physics.get_ragdoll_never_freeze()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "enabled",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.set_ragdoll_never_freeze",
      "category": "game.physics",
      "detail": "(enabled) -> boolean?, string?",
      "doc": "Toggle never-freeze ragdolls (`true` disables velocity stabilizer and sleep/freeze timers), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.set_ragdoll_never_freeze(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.get_ragdoll_unclamp_speed",
      "category": "game.physics",
      "detail": "() -> boolean",
      "doc": "Read whether ragdoll max linear/angular speed clamps are removed. Safe, Lua API 9+.",
      "insert": "game.physics.get_ragdoll_unclamp_speed()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "enabled",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.set_ragdoll_unclamp_speed",
      "category": "game.physics",
      "detail": "(enabled) -> boolean?, string?",
      "doc": "Toggle unclamp ragdoll speed limits (`true` disables speed clamps), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.set_ragdoll_unclamp_speed(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.get_ragdoll_death_launch_scale",
      "category": "game.physics",
      "detail": "() -> number",
      "doc": "Read active death hit-direction launch speed multiplier (`0.0..50.0`). Safe, Lua API 9+.",
      "insert": "game.physics.get_ragdoll_death_launch_scale()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.set_ragdoll_death_launch_scale",
      "category": "game.physics",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale death hit-direction launch speed (`0.0..50.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.set_ragdoll_death_launch_scale(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.get_ragdoll_gravity_factor",
      "category": "game.physics",
      "detail": "() -> number",
      "doc": "Read per-ragdoll Havok body gravity factor (`-5.0..10.0`). Safe, Lua API 9+.",
      "insert": "game.physics.get_ragdoll_gravity_factor()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "factor",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.set_ragdoll_gravity_factor",
      "category": "game.physics",
      "detail": "(factor) -> boolean?, string?",
      "doc": "Set per-ragdoll Havok body gravity factor (`-5.0..10.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.set_ragdoll_gravity_factor(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "factor",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.get_ragdoll_linear_damping",
      "category": "game.physics",
      "detail": "() -> number",
      "doc": "Read per-ragdoll Havok linear damping (`-1.0..50.0`; `< 0` keeps native). Safe, Lua API 9+.",
      "insert": "game.physics.get_ragdoll_linear_damping()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "damping",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.set_ragdoll_linear_damping",
      "category": "game.physics",
      "detail": "(damping) -> boolean?, string?",
      "doc": "Set per-ragdoll Havok linear damping (`-1.0..50.0`; `< 0` restores native), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.set_ragdoll_linear_damping(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "damping",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.get_ragdoll_angular_damping",
      "category": "game.physics",
      "detail": "() -> number",
      "doc": "Read per-ragdoll Havok angular damping (`-1.0..50.0`; `< 0` keeps native). Safe, Lua API 9+.",
      "insert": "game.physics.get_ragdoll_angular_damping()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "damping",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.set_ragdoll_angular_damping",
      "category": "game.physics",
      "detail": "(damping) -> boolean?, string?",
      "doc": "Set per-ragdoll Havok angular damping (`-1.0..50.0`; `< 0` restores native), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.set_ragdoll_angular_damping(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "damping",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.apply_ragdoll_impulse",
      "category": "game.physics",
      "detail": "(actor_key?, ix, iy, iz) -> boolean?, string?",
      "doc": "Queue a Havok linear impulse vector on every bone body of an active ragdoll controller (`(ix, iy, iz)` targets the controlled player, or `(actor_key, ix, iy, iz)` targets a specific actor) (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.apply_ragdoll_impulse(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "actor_key?",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "ix",
          "type": "number",
          "doc": ""
        },
        {
          "name": "iy",
          "type": "number",
          "doc": ""
        },
        {
          "name": "iz",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.blast_ragdolls",
      "category": "game.physics",
      "detail": "(cx, cy, cz, radius, strength, upward?) -> integer?, string?",
      "doc": "Blast active ragdoll controllers within `radius` meters of `(cx, cy, cz)` with radial `strength` and optional `upward` impulse (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.blast_ragdolls(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "cx",
          "type": "number",
          "doc": ""
        },
        {
          "name": "cy",
          "type": "number",
          "doc": ""
        },
        {
          "name": "cz",
          "type": "number",
          "doc": ""
        },
        {
          "name": "radius",
          "type": "number",
          "doc": "Positive finite meters."
        },
        {
          "name": "strength",
          "type": "number",
          "doc": ""
        },
        {
          "name": "upward?",
          "type": "number",
          "doc": "Optional vertical impulse (default `0.0`)."
        }
      ],
      "returns": [
        {
          "type": "integer?",
          "name": "applied_count",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.get_destruction_fragility",
      "category": "game.physics",
      "detail": "() -> integer",
      "doc": "Read destruction fragility boost (`0..10`). Safe, Lua API 9+.",
      "insert": "game.physics.get_destruction_fragility()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "integer",
          "name": "fragility",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.set_destruction_fragility",
      "category": "game.physics",
      "detail": "(fragility) -> boolean?, string?",
      "doc": "Set destruction fragility boost (`0..10`), reducing required break level on breakable objects (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.set_destruction_fragility(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "fragility",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.get_destruction_easy_shatter",
      "category": "game.physics",
      "detail": "() -> boolean",
      "doc": "Read whether easy-shatter breakables mode is active. Safe, Lua API 9+.",
      "insert": "game.physics.get_destruction_easy_shatter()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "enabled",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.set_destruction_easy_shatter",
      "category": "game.physics",
      "detail": "(enabled) -> boolean?, string?",
      "doc": "Toggle easy-shatter mode (lowers breakable required impulse levels to `1`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.set_destruction_easy_shatter(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.get_destruction_contact_break_scale",
      "category": "game.physics",
      "detail": "() -> number",
      "doc": "Read contact-impulse breaking sensitivity scale (`0.05..20.0`). Safe, Lua API 9+.",
      "insert": "game.physics.get_destruction_contact_break_scale()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.set_destruction_contact_break_scale",
      "category": "game.physics",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale contact-impulse threshold sensitivity when colliding props break (`0.05..20.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.set_destruction_contact_break_scale(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.get_destruction_debris_scatter_scale",
      "category": "game.physics",
      "detail": "() -> number",
      "doc": "Read broken debris scatter launch velocity scale (`0.0..10.0`). Safe, Lua API 9+.",
      "insert": "game.physics.get_destruction_debris_scatter_scale()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.set_destruction_debris_scatter_scale",
      "category": "game.physics",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale broken debris scatter launch velocity (`0.0..10.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.set_destruction_debris_scatter_scale(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.get_destruction_debris_gravity_factor",
      "category": "game.physics",
      "detail": "() -> number",
      "doc": "Read per-debris Havok body gravity factor (`-5.0..10.0`). Safe, Lua API 9+.",
      "insert": "game.physics.get_destruction_debris_gravity_factor()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "factor",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.set_destruction_debris_gravity_factor",
      "category": "game.physics",
      "detail": "(factor) -> boolean?, string?",
      "doc": "Set per-debris Havok body gravity factor (`-5.0..10.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.set_destruction_debris_gravity_factor(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "factor",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.get_destruction_debris_linear_damping",
      "category": "game.physics",
      "detail": "() -> number",
      "doc": "Read per-debris Havok linear damping (`-1.0..50.0`, `< 0` keeps native). Safe, Lua API 9+.",
      "insert": "game.physics.get_destruction_debris_linear_damping()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "damping",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.set_destruction_debris_linear_damping",
      "category": "game.physics",
      "detail": "(damping) -> boolean?, string?",
      "doc": "Set per-debris Havok linear damping (`-1.0..50.0`, `< 0` keeps native), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.set_destruction_debris_linear_damping(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "damping",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.get_destruction_debris_angular_damping",
      "category": "game.physics",
      "detail": "() -> number",
      "doc": "Read per-debris Havok angular damping (`-1.0..50.0`, `< 0` keeps native). Safe, Lua API 9+.",
      "insert": "game.physics.get_destruction_debris_angular_damping()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "damping",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.set_destruction_debris_angular_damping",
      "category": "game.physics",
      "detail": "(damping) -> boolean?, string?",
      "doc": "Set per-debris Havok angular damping (`-1.0..50.0`, `< 0` keeps native), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.set_destruction_debris_angular_damping(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "damping",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.get_destruction_debris_mass",
      "category": "game.physics",
      "detail": "() -> number",
      "doc": "Read per-debris Havok mass override in kg (`-1.0` keeps native, otherwise `0.5..500.0`). Safe, Lua API 9+.",
      "insert": "game.physics.get_destruction_debris_mass()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "mass",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.set_destruction_debris_mass",
      "category": "game.physics",
      "detail": "(mass) -> boolean?, string?",
      "doc": "Set per-debris Havok mass override in kg (`-1.0` keeps native, or `0.5..500.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.set_destruction_debris_mass(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "mass",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.wake_area",
      "category": "game.physics",
      "detail": "(x, y, z, radius?) -> boolean?, string?",
      "doc": "Wake sleeping Havok bodies inside a cubic region (`radius` meters around the player, or around `(x, y, z)`) (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.wake_area(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "z",
          "type": "number",
          "doc": ""
        },
        {
          "name": "radius?",
          "type": "number",
          "doc": "Optional half-extent in meters (`0.5..200.0`, default `12.0`)."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.get_world_gravity_scale",
      "category": "game.physics",
      "detail": "() -> number",
      "doc": "Read Havok world gravity multiplier (`0.0..5.0`). Safe, Lua API 9+.",
      "insert": "game.physics.get_world_gravity_scale()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.set_world_gravity_scale",
      "category": "game.physics",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale Havok world gravity vector `{0, -9.81 * scale, 0}` (`0.0..5.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.set_world_gravity_scale(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.get_destruction_damage_scale",
      "category": "game.physics",
      "detail": "() -> number",
      "doc": "Read destruction damage multiplier (`0.1..100.0`). Safe, Lua API 9+.",
      "insert": "game.physics.get_destruction_damage_scale()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.set_destruction_damage_scale",
      "category": "game.physics",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Set destruction damage multiplier (`0.1..100.0`), scaling prop durability and gimmick hit accumulation, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.set_destruction_damage_scale(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.get_destruction_one_hit_destroy",
      "category": "game.physics",
      "detail": "() -> boolean",
      "doc": "Read whether one-hit destruction mode is enabled. Safe, Lua API 9+.",
      "insert": "game.physics.get_destruction_one_hit_destroy()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "enabled",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.set_destruction_one_hit_destroy",
      "category": "game.physics",
      "detail": "(enabled) -> boolean?, string?",
      "doc": "Toggle one-hit destruction on breakable props and gimmicks while preserving static 0xB geometry, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.set_destruction_one_hit_destroy(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.get_destruction_chain_reaction_scale",
      "category": "game.physics",
      "detail": "() -> number",
      "doc": "Read chain-reaction fracture threshold multiplier (`0.1..20.0`). Safe, Lua API 9+.",
      "insert": "game.physics.get_destruction_chain_reaction_scale()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "scale",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.set_destruction_chain_reaction_scale",
      "category": "game.physics",
      "detail": "(scale) -> boolean?, string?",
      "doc": "Scale chain-reaction physics-break sensitivity (`0.1..20.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.set_destruction_chain_reaction_scale(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.get_destruction_debris_no_cull",
      "category": "game.physics",
      "detail": "() -> boolean",
      "doc": "Read whether small-debris probabilistic culling is disabled. Safe, Lua API 9+.",
      "insert": "game.physics.get_destruction_debris_no_cull()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "boolean",
          "name": "enabled",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.set_destruction_debris_no_cull",
      "category": "game.physics",
      "detail": "(enabled) -> boolean?, string?",
      "doc": "Toggle small-debris culling bypass (`ID 6021 + 0x38 = 1`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.set_destruction_debris_no_cull(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.get_destruction_debris_restitution",
      "category": "game.physics",
      "detail": "() -> number",
      "doc": "Read per-debris Havok restitution / bounciness (`-1.0` keeps native, otherwise `0.0..0.98`). Safe, Lua API 9+.",
      "insert": "game.physics.get_destruction_debris_restitution()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "restitution",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.set_destruction_debris_restitution",
      "category": "game.physics",
      "detail": "(restitution) -> boolean?, string?",
      "doc": "Set per-debris Havok restitution / bounciness (`-1.0` keeps native, or `0.0..0.98`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.set_destruction_debris_restitution(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "restitution",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.get_destruction_debris_friction",
      "category": "game.physics",
      "detail": "() -> number",
      "doc": "Read per-debris Havok friction (`-1.0` keeps native, otherwise `0.0..4.0`). Safe, Lua API 9+.",
      "insert": "game.physics.get_destruction_debris_friction()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "friction",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.set_destruction_debris_friction",
      "category": "game.physics",
      "detail": "(friction) -> boolean?, string?",
      "doc": "Set per-debris Havok friction (`-1.0` keeps native, or `0.0..4.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.set_destruction_debris_friction(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "friction",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.get_destruction_debris_max_linear_speed",
      "category": "game.physics",
      "detail": "() -> number",
      "doc": "Read per-debris Havok max linear speed clamp in m/s (`-1.0` keeps native, otherwise `1.0..500.0`). Safe, Lua API 9+.",
      "insert": "game.physics.get_destruction_debris_max_linear_speed()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "speed",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.set_destruction_debris_max_linear_speed",
      "category": "game.physics",
      "detail": "(speed) -> boolean?, string?",
      "doc": "Set per-debris Havok max linear speed clamp in m/s (`-1.0` keeps native, or `1.0..500.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.set_destruction_debris_max_linear_speed(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "speed",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.get_destruction_debris_max_angular_speed",
      "category": "game.physics",
      "detail": "() -> number",
      "doc": "Read per-debris Havok max angular speed clamp in rad/s (`-1.0` keeps native, otherwise `1.0..500.0`). Safe, Lua API 9+.",
      "insert": "game.physics.get_destruction_debris_max_angular_speed()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "speed",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.set_destruction_debris_max_angular_speed",
      "category": "game.physics",
      "detail": "(speed) -> boolean?, string?",
      "doc": "Set per-debris Havok max angular speed clamp in rad/s (`-1.0` keeps native, or `1.0..500.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.set_destruction_debris_max_angular_speed(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "speed",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.get_destruction_debris_density",
      "category": "game.physics",
      "detail": "() -> number",
      "doc": "Read per-debris Havok density override (`-1.0` keeps native, otherwise `0.01..100.0`). Safe, Lua API 9+.",
      "insert": "game.physics.get_destruction_debris_density()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "density",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.set_destruction_debris_density",
      "category": "game.physics",
      "detail": "(density) -> boolean?, string?",
      "doc": "Set per-debris Havok density override (`-1.0` keeps native, or `0.01..100.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.set_destruction_debris_density(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "density",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.get_destruction_unlock_disabled",
      "category": "game.physics",
      "detail": "() -> integer",
      "doc": "Read disabled-destructible unlock mode (`0` = off, `1` = safe_world_props, `2` = all_fractured_sandbox). Safe, Lua API 9+.",
      "insert": "game.physics.get_destruction_unlock_disabled()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "integer",
          "name": "mode",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.set_destruction_unlock_disabled",
      "category": "game.physics",
      "detail": "(mode) -> boolean?, string?",
      "doc": "Set disabled-destructible unlock mode (`0`/`'off'`, `1`/`'safe_world_props'`, `2`/`'all_fractured_sandbox'`), unlocking `level == 0xB` objects that have verified loaded fracture geometry while keeping cutscene locks and `forceUnbreak` intact, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.set_destruction_unlock_disabled(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "mode",
          "type": "integer|string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.get_air_density",
      "category": "game.physics",
      "detail": "() -> number",
      "doc": "Read live Havok world air drag density (`-1.0` keeps native, otherwise `0.0..20.0`). Safe, Lua API 9+.",
      "insert": "game.physics.get_air_density()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "number",
          "name": "density",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.set_air_density",
      "category": "game.physics",
      "detail": "(density) -> boolean?, string?",
      "doc": "Set live Havok world air drag density (`-1.0` restores native, or `0.0..20.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.set_air_density(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "density",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.break_radius",
      "category": "game.physics",
      "detail": "(x, y, z, radius?, attack_level?) -> boolean?, string?",
      "doc": "Queue a radial prop-destruction pulse (`radius` `0.5..50.0` m, `attack_level` `1..10`) centered on the player or `(x, y, z)`, preserving static 0xB geometry (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.break_radius(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "z",
          "type": "number",
          "doc": ""
        },
        {
          "name": "radius?",
          "type": "number",
          "doc": "Radius in meters (`0.5..50.0`, default `12.0`)."
        },
        {
          "name": "attack_level?",
          "type": "integer",
          "doc": "Break attack level (`1..10`, default `10`)."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.blast_bodies",
      "category": "game.physics",
      "detail": "(x, y, z, radius, strength, opts?) -> integer?, string?",
      "doc": "Blast dynamic Havok bodies (debris and/or ragdolls) within `radius` meters around the player or `(x, y, z)` (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.blast_bodies(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "z",
          "type": "number",
          "doc": ""
        },
        {
          "name": "radius",
          "type": "number",
          "doc": "Radius in meters (`0.5..100.0`, default `16.0`)."
        },
        {
          "name": "strength",
          "type": "number",
          "doc": "Radial impulse velocity (`0.0..200.0`, default `18.0`)."
        },
        {
          "name": "opts?",
          "type": "BsxBlastBodiesOpts",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "integer?",
          "name": "affected_count",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.vortex_step",
      "category": "game.physics",
      "detail": "(x, y, z, radius, pull, swirl, lift, opts?) -> integer?, string?",
      "doc": "Apply one swirling physics vortex step to dynamic Havok bodies within `radius` meters around the player or `(x, y, z)` (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.vortex_step(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "z",
          "type": "number",
          "doc": ""
        },
        {
          "name": "radius",
          "type": "number",
          "doc": "Radius in meters (`0.5..100.0`, default `16.0`)."
        },
        {
          "name": "pull",
          "type": "number",
          "doc": "Inward pull speed (default `14.0`)."
        },
        {
          "name": "swirl",
          "type": "number",
          "doc": "Tangential swirl speed (default `18.0`)."
        },
        {
          "name": "lift",
          "type": "number",
          "doc": "Upward lift speed (default `4.0`)."
        },
        {
          "name": "opts?",
          "type": "BsxVortexStepOpts",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "integer?",
          "name": "affected_count",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.antigrav_pulse",
      "category": "game.physics",
      "detail": "(x, y, z, radius, lift_vel?, duration_sec?, spin_vel?) -> integer?, string?",
      "doc": "Trigger a timed anti-gravity lift and spin pulse on dynamic Havok bodies within `radius` meters around the player or `(x, y, z)` (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.antigrav_pulse(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "z",
          "type": "number",
          "doc": ""
        },
        {
          "name": "radius",
          "type": "number",
          "doc": "Radius in meters (`0.5..100.0`, default `16.0`)."
        },
        {
          "name": "lift_vel?",
          "type": "number",
          "doc": "Upward lift velocity m/s (default `6.0`)."
        },
        {
          "name": "duration_sec?",
          "type": "number",
          "doc": "Zero-gravity duration in seconds (`0.1..60.0`, default `4.0`)."
        },
        {
          "name": "spin_vel?",
          "type": "number",
          "doc": "Angular spin speed rad/s (default `1.5`)."
        }
      ],
      "returns": [
        {
          "type": "integer?",
          "name": "affected_count",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.apply_bone_impulse",
      "category": "game.physics",
      "detail": "(actor_key?, bone_or_point, dx, dy, dz, mag, opts?) -> boolean?, string?",
      "doc": "Apply a localized impulse to a named bone or world-space hit point on an actor's ragdoll (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.apply_bone_impulse(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "actor_key?",
          "type": "integer",
          "doc": "Target actor key (nil or 0 = controlled player)."
        },
        {
          "name": "bone_or_point",
          "type": "string|number[]|{ x?: number, y?: number, z?: number }",
          "doc": "Bone name/region alias or world-space `{x, y, z}` / `{1, 2, 3}` point."
        },
        {
          "name": "dx",
          "type": "number",
          "doc": "Impulse direction X."
        },
        {
          "name": "dy",
          "type": "number",
          "doc": "Impulse direction Y."
        },
        {
          "name": "dz",
          "type": "number",
          "doc": "Impulse direction Z."
        },
        {
          "name": "mag",
          "type": "number",
          "doc": "Impulse magnitude (`0.0..500.0`)."
        },
        {
          "name": "opts?",
          "type": "BsxBoneImpulseOpts|boolean",
          "doc": "Optional `{ spinless = false }` table or boolean spinless flag."
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.physics.reset",
      "category": "game.physics",
      "detail": "() -> boolean?, string?",
      "doc": "Revert all destruction, NPC collision, and ragdoll overrides owned by this script (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.",
      "insert": "game.physics.reset()",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "physics",
          "server_commands"
        ],
        "ini": [
          "[Lua] ServerCommands=1"
        ],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.photo.availability",
      "category": "game.photo",
      "detail": "() -> BsxPhotoAvailability?, string?",
      "doc": "Read Photo Studio feature availability flags on the active game build. Safe-tier, Lua API 9+.",
      "insert": "game.photo.availability()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "photo"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "BsxPhotoAvailability?",
          "name": "avail",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.photo.status",
      "category": "game.photo",
      "detail": "() -> BsxPhotoStatus?, string?",
      "doc": "Read live Photo Studio pose, bone gizmo, cloth, time-scale, and light state. Safe-tier, Lua API 9+.",
      "insert": "game.photo.status()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "photo"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "BsxPhotoStatus?",
          "name": "status",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.photo.bones",
      "category": "game.photo",
      "detail": "() -> BsxPhotoBones?, string?",
      "doc": "Read resolved world-space bone positions and selected bone basis axes from `CharacterScene::LocalToModel`. Safe-tier, Lua API 9+.",
      "insert": "game.photo.bones()",
      "tier": "safe",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "photo"
        ],
        "ini": [],
        "changes": false,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "BsxPhotoBones?",
          "name": "bones",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.photo.play_pose",
      "category": "game.photo",
      "detail": "(clip_path, opts?) -> boolean?, string?",
      "doc": "Play an archive `.paa` pose clip on the controlled player (`character/motion/...`) and lock base animation layers (`uses: [\"photo\"]`). Changes approval, Lua API 9+.",
      "insert": "game.photo.play_pose(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "photo"
        ],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "clip_path",
          "type": "string",
          "doc": ""
        },
        {
          "name": "opts?",
          "type": "BsxPhotoPoseOpts",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.photo.stop_pose",
      "category": "game.photo",
      "detail": "() -> boolean?, string?",
      "doc": "Stop active Photo Studio pose playback and restore normal animation layers (`uses: [\"photo\"]`). Changes approval, Lua API 9+.",
      "insert": "game.photo.stop_pose()",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "photo"
        ],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.photo.set_pose_control",
      "category": "game.photo",
      "detail": "(opts) -> boolean?, string?",
      "doc": "Update pose pause state, playback speed multiplier (`0.0..2.0`), or normalized timeline scrub (`0.0..1.0`) (`uses: [\"photo\"]`). Changes approval, Lua API 9+.",
      "insert": "game.photo.set_pose_control(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "photo"
        ],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "opts",
          "type": "BsxPhotoPoseControlOpts",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.photo.set_expression",
      "category": "game.photo",
      "detail": "(expr) -> boolean?, string?",
      "doc": "Apply a facial expression by 0-based index (`0..22`) or emotion name string (`uses: [\"photo\"]`). Changes approval, Lua API 9+.",
      "insert": "game.photo.set_expression(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "photo"
        ],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "expr",
          "type": "integer|string",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.photo.set_look_at",
      "category": "game.photo",
      "detail": "(mode, strength?) -> boolean?, string?",
      "doc": "Set procedural camera Look-At mode (`0..3` or `\"off\"|\"eyes\"|\"head\"|\"all\"`) and blend strength (`0.0..1.0`) (`uses: [\"photo\"]`). Changes approval, Lua API 9+.",
      "insert": "game.photo.set_look_at(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "photo"
        ],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "mode",
          "type": "integer|string",
          "doc": ""
        },
        {
          "name": "strength?",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.photo.set_character_transform",
      "category": "game.photo",
      "detail": "(opts) -> boolean?, string?",
      "doc": "Adjust character relative facing yaw and XZ studio offsets, or reset transform (`uses: [\"photo\"]`). Changes approval, Lua API 9+.",
      "insert": "game.photo.set_character_transform(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "photo"
        ],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "opts",
          "type": "BsxPhotoTransformOpts",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.photo.set_idle_props",
      "category": "game.photo",
      "detail": "(opts) -> boolean?, string?",
      "doc": "Configure idle attachment prop suppression and optionally clear active idle props immediately (`uses: [\"photo\"]`). Changes approval, Lua API 9+.",
      "insert": "game.photo.set_idle_props(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "photo"
        ],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "opts",
          "type": "BsxPhotoIdlePropsOpts",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.photo.set_bone_gizmo",
      "category": "game.photo",
      "detail": "(opts) -> boolean?, string?",
      "doc": "Update 3D bone gizmo visibility, selected bone (`1..19`), anatomical clamping, single/bulk bone PYR angles, and root offsets (`uses: [\"photo\"]`). Changes approval, Lua API 9+.",
      "insert": "game.photo.set_bone_gizmo(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "photo"
        ],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "opts",
          "type": "BsxPhotoBoneGizmoOpts",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.photo.clear_bones",
      "category": "game.photo",
      "detail": "() -> boolean?, string?",
      "doc": "Clear all bone rotation and root offset overrides while leaving gizmo visibility unchanged (`uses: [\"photo\"]`). Changes approval, Lua API 9+.",
      "insert": "game.photo.clear_bones()",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "photo"
        ],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.photo.set_ik_target",
      "category": "game.photo",
      "detail": "(chain, x, y, z) -> boolean?, string?",
      "doc": "Pin a 2-bone Free-Hand IK chain (`1..5`: Head, L Hand, R Hand, L Foot, R Foot) to a world-space target (`uses: [\"photo\"]`). Changes approval, Lua API 9+.",
      "insert": "game.photo.set_ik_target(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "photo"
        ],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "chain",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "z",
          "type": "number",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.photo.clear_ik",
      "category": "game.photo",
      "detail": "(chain?) -> boolean?, string?",
      "doc": "Clear a single Free-Hand IK chain (`1..5`) or all chains when `chain` is `nil` (`uses: [\"photo\"]`). Changes approval, Lua API 9+.",
      "insert": "game.photo.clear_ik(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "photo"
        ],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "chain?",
          "type": "integer",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.photo.set_cloth",
      "category": "game.photo",
      "detail": "(opts) -> boolean?, string?",
      "doc": "Configure player cloth freeze, localized wind vector, gravity scale, or cloth reset pulse (`uses: [\"photo\"]`). Changes approval, Lua API 9+.",
      "insert": "game.photo.set_cloth(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "photo"
        ],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "opts",
          "type": "BsxPhotoClothOpts",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.photo.reset_cloth",
      "category": "game.photo",
      "detail": "() -> boolean?, string?",
      "doc": "Reset all cloth and wind overrides and pulse native cloth simulation recovery (`uses: [\"photo\"]`). Changes approval, Lua API 9+.",
      "insert": "game.photo.reset_cloth()",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "photo"
        ],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.photo.set_world_speed",
      "category": "game.photo",
      "detail": "(speed?, frozen?) -> boolean?, string?",
      "doc": "Set Photo Studio local world time-scale multiplier (`0.0..3.0`) and optional zero-dt freeze (`uses: [\"photo\"]`). Changes approval, Lua API 9+.",
      "insert": "game.photo.set_world_speed(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "photo"
        ],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "speed?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "frozen?",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.photo.set_light",
      "category": "game.photo",
      "detail": "(slot, opts) -> boolean?, string?",
      "doc": "Configure one of the 3 Photo Studio injected light rigs (`slot` `1..3`) (`uses: [\"photo\"]`). Changes approval, Lua API 9+.",
      "insert": "game.photo.set_light(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "photo"
        ],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "slot",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "opts",
          "type": "BsxPhotoLightOpts",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.photo.set_lantern_suppressed",
      "category": "game.photo",
      "detail": "(suppressed) -> boolean?, string?",
      "doc": "Enable or disable waist lantern light suppression near the controlled player (`uses: [\"photo\"]`). Changes approval, Lua API 9+.",
      "insert": "game.photo.set_lantern_suppressed(",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "photo"
        ],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [
        {
          "name": "suppressed",
          "type": "boolean",
          "doc": ""
        }
      ],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    },
    {
      "name": "game.photo.reset",
      "category": "game.photo",
      "detail": "() -> boolean?, string?",
      "doc": "Revert all native Photo Studio overrides owned by the active host (`uses: [\"photo\"]`). Changes approval, Lua API 9+.",
      "insert": "game.photo.reset()",
      "tier": "changes",
      "luaApi": "Lua API 9+",
      "status": "verified",
      "statusNote": "",
      "requires": {
        "uses": [
          "photo"
        ],
        "ini": [],
        "changes": true,
        "native": false,
        "minApi": 9
      },
      "params": [],
      "returns": [
        {
          "type": "boolean?",
          "name": "ok",
          "doc": ""
        },
        {
          "type": "string?",
          "name": "reason",
          "doc": ""
        }
      ]
    }
  ],
  "classes": {
    "BsxFrameEvent": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "frame",
          "type": "integer",
          "doc": "Lua number."
        }
      ]
    },
    "BsxSaveLoadEvent": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "key",
          "type": "string",
          "doc": "Exact decimal save key."
        },
        {
          "name": "argument",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "replayed",
          "type": "boolean",
          "doc": "True for the one replay of an earlier load."
        }
      ]
    },
    "BsxSaveLoadedEvent": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "key",
          "type": "string",
          "doc": "Exact decimal save key."
        },
        {
          "name": "generation",
          "type": "string",
          "doc": "Exact decimal generation."
        },
        {
          "name": "argument",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxEquipmentRequestEvent": {
      "base": "",
      "doc": "equip/unequip before the native call.",
      "fields": [
        {
          "name": "bucket",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "index",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "tag",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxEquipmentAppliedEvent": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "generation",
          "type": "string",
          "doc": ""
        },
        {
          "name": "item_word0",
          "type": "string",
          "doc": "Exact decimal item word; persistence is unproven."
        },
        {
          "name": "count",
          "type": "string",
          "doc": "Exact signed decimal count."
        },
        {
          "name": "tag",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "row",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "cause",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "controlled?",
          "type": "boolean",
          "doc": "Omitted when the controlled character is unknown."
        }
      ]
    },
    "BsxWorldReadyEvent": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "generation",
          "type": "string",
          "doc": ""
        },
        {
          "name": "requested_stage",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "follows_save",
          "type": "boolean",
          "doc": ""
        }
      ]
    },
    "BsxLoadRequestEvent": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "requested_stage",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "previous_stage",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxWeaponSwapEvent": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "slot",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "slot2",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxQuickSlotUseEvent": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "storage",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "index",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "use_parameter",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "amount",
          "type": "string",
          "doc": "Exact unsigned decimal amount."
        }
      ]
    },
    "BsxQuickSlotUseAfterEvent": {
      "base": "BsxQuickSlotUseEvent",
      "doc": "",
      "fields": [
        {
          "name": "result",
          "type": "integer",
          "doc": "Normal wrapper return, including failure; not proof of consumption."
        }
      ]
    },
    "BsxMovieEvent": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "path",
          "type": "string",
          "doc": "At most 259 bytes."
        },
        {
          "name": "path_truncated",
          "type": "boolean",
          "doc": ""
        }
      ]
    },
    "BsxStatChangeEvent": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "stat_id",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "delta",
          "type": "string",
          "doc": "Exact signed decimal delta the game was asked to apply, not the amount applied."
        },
        {
          "name": "source_kind",
          "type": "integer",
          "doc": "0 none, 1 an actor, 2 unknown."
        }
      ]
    },
    "BsxSaveLoadAfterEvent": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "key",
          "type": "string",
          "doc": "Exact decimal save key."
        },
        {
          "name": "argument",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "result",
          "type": "integer",
          "doc": "The game's raw return code; not proof the load finished."
        }
      ]
    },
    "BsxEquipmentAfterEvent": {
      "base": "BsxEquipmentRequestEvent",
      "doc": "",
      "fields": [
        {
          "name": "result",
          "type": "integer",
          "doc": "Zero is the game's success code, not proof the slot changed."
        }
      ]
    },
    "BsxLoadRequestAfterEvent": {
      "base": "BsxLoadRequestEvent",
      "doc": "",
      "fields": [
        {
          "name": "current_stage",
          "type": "integer",
          "doc": "The manager's selector after the call, not loading progress."
        }
      ]
    },
    "BsxWeaponSwapAfterEvent": {
      "base": "BsxWeaponSwapEvent",
      "doc": "",
      "fields": [
        {
          "name": "result",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxMovieAfterEvent": {
      "base": "BsxMovieEvent",
      "doc": "",
      "fields": [
        {
          "name": "opened",
          "type": "boolean",
          "doc": "The game's open call returned true; not playback."
        }
      ]
    },
    "BsxBattleStateEvent": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "in_battle",
          "type": "boolean",
          "doc": ""
        }
      ]
    },
    "BsxKeyEvent": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "virtual_key",
          "type": "integer",
          "doc": "Windows virtual key; zero marks a reset."
        },
        {
          "name": "scan_code",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "modifiers",
          "type": "integer",
          "doc": "Ctrl=1, Alt=2, Shift=4, Win=8."
        },
        {
          "name": "repeat_count",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "down",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "['repeat']",
          "type": "boolean",
          "doc": "Use e['repeat']; repeat is a Lua keyword."
        },
        {
          "name": "extended",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "reset",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "gamepad",
          "type": "boolean",
          "doc": "a controller button ([BSX] Gamepad=1); virtual_key is VK_GAMEPAD_*, scan_code the controller index"
        }
      ]
    },
    "BsxHitEvent": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "target_key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "attacker_key?",
          "type": "integer",
          "doc": "Omitted when unknown; not a proven killer."
        },
        {
          "name": "skill_key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "sequence",
          "type": "string",
          "doc": "Exact decimal sequence."
        },
        {
          "name": "generation",
          "type": "string",
          "doc": "Exact decimal generation."
        },
        {
          "name": "producer_thread",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxDeathEvent": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "actor_key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "source_key?",
          "type": "integer",
          "doc": "Omitted when unknown; not a proven killer."
        },
        {
          "name": "sequence",
          "type": "string",
          "doc": ""
        },
        {
          "name": "generation",
          "type": "string",
          "doc": ""
        },
        {
          "name": "producer_thread",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxReviveEvent": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "actor_key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "sequence",
          "type": "string",
          "doc": ""
        },
        {
          "name": "generation",
          "type": "string",
          "doc": ""
        },
        {
          "name": "producer_thread",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxZoneChangedEvent": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "in_safe_zone",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "in_town",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "prev_in_safe_zone",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "prev_in_town",
          "type": "boolean",
          "doc": ""
        }
      ]
    },
    "BsxWeatherChangedEvent": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "weather_mask",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "prev_weather_mask",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "precipitation",
          "type": "number",
          "doc": ""
        }
      ]
    },
    "BsxLanguageChangedEvent": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "language",
          "type": "string",
          "doc": "Canonical active code (\"ENG\"..\"ARA\")."
        },
        {
          "name": "previous",
          "type": "string",
          "doc": "Previous canonical code."
        },
        {
          "name": "source",
          "type": "'default'|'game'|'override'",
          "doc": "Source of the active language."
        },
        {
          "name": "is_rtl",
          "type": "boolean",
          "doc": "True for right-to-left languages (\"ARA\")."
        },
        {
          "name": "native_name",
          "type": "string",
          "doc": "UTF-8 native display name (e.g. \"Deutsch\")."
        }
      ]
    },
    "BsxCharacterIdentity": {
      "base": "",
      "doc": "Copied identity fields for one validated focused-character observation (no raw pointers).",
      "fields": [
        {
          "name": "key",
          "type": "integer",
          "doc": "Transient Actor::Key."
        },
        {
          "name": "character_row",
          "type": "integer",
          "doc": "CommonStatusActorComponent::CharacterInfoRow ordinal."
        },
        {
          "name": "character_name?",
          "type": "string",
          "doc": "Optional internal CharacterInfo name when loaded."
        },
        {
          "name": "display_name?",
          "type": "string",
          "doc": "Optional localized CharacterInfo display name when loaded."
        },
        {
          "name": "kind",
          "type": "'normal'|'child'|'other'",
          "doc": "Verified client actor class."
        },
        {
          "name": "split",
          "type": "boolean",
          "doc": "True when the focused actor differs from the primary local child actor."
        }
      ]
    },
    "BsxCharacterChangedEvent": {
      "base": "",
      "doc": "Confirmed focused-character switch delivered on FRAME (Lua API 4+; Safe tier; SnapshotProvider=1).",
      "fields": [
        {
          "name": "previous",
          "type": "BsxCharacterIdentity",
          "doc": "Previous confirmed character identity."
        },
        {
          "name": "current",
          "type": "BsxCharacterIdentity",
          "doc": "New confirmed character identity."
        },
        {
          "name": "key",
          "type": "integer",
          "doc": "Shorthand for current.key."
        },
        {
          "name": "previous_key",
          "type": "integer",
          "doc": "Shorthand for previous.key."
        },
        {
          "name": "character_row",
          "type": "integer",
          "doc": "Shorthand for current.character_row."
        },
        {
          "name": "previous_character_row",
          "type": "integer",
          "doc": "Shorthand for previous.character_row."
        },
        {
          "name": "character_name?",
          "type": "string",
          "doc": "Shorthand for current.character_name."
        },
        {
          "name": "previous_character_name?",
          "type": "string",
          "doc": "Shorthand for previous.character_name."
        },
        {
          "name": "display_name?",
          "type": "string",
          "doc": "Shorthand for current.display_name."
        },
        {
          "name": "previous_display_name?",
          "type": "string",
          "doc": "Shorthand for previous.display_name."
        },
        {
          "name": "follows_load",
          "type": "boolean",
          "doc": "True when confirmed after a non-save LOAD_REQUEST / WORLD_READY transition."
        },
        {
          "name": "sequence",
          "type": "integer",
          "doc": "Snapshot sequence that confirmed the new character."
        },
        {
          "name": "generation",
          "type": "string",
          "doc": "Active world generation (decimal string, matching world_ready.generation)."
        }
      ]
    },
    "BsxGamepadEvent": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "button",
          "type": "string",
          "doc": ""
        },
        {
          "name": "name",
          "type": "string",
          "doc": ""
        },
        {
          "name": "virtual_key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "pad_index",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "down",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "['repeat']",
          "type": "boolean",
          "doc": "Use e['repeat']; repeat is a Lua keyword."
        },
        {
          "name": "reset",
          "type": "boolean",
          "doc": ""
        }
      ]
    },
    "BsxFishingResultEvent": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "matched",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "actor_key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "category_key",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxLootPickupEvent": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "kind",
          "type": "string",
          "doc": ""
        },
        {
          "name": "actor_key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "interaction_key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "target_key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "result",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxSkillLearnedEvent": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "skill_key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "level",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "reason",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "result",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxSkillResetEvent": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "category",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "result",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxPetSummonedEvent": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "action",
          "type": "string",
          "doc": ""
        },
        {
          "name": "mercenary_no",
          "type": "string",
          "doc": "Exact decimal unsigned 64-bit mercenary ID."
        },
        {
          "name": "actor_key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "result",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxQuestDialogueEvent": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "actor_key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "dialog_id",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "dialog_sub",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "speaking",
          "type": "boolean",
          "doc": ""
        }
      ]
    },
    "BsxJournalUnlockedEvent": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "count",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "mode",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "category",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "clear",
          "type": "boolean",
          "doc": ""
        }
      ]
    },
    "BsxMiniGameRecordEvent": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "value",
          "type": "number",
          "doc": ""
        },
        {
          "name": "updated",
          "type": "boolean",
          "doc": ""
        }
      ]
    },
    "BsxBossRushEvent": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "phase",
          "type": "string",
          "doc": ""
        },
        {
          "name": "event_name",
          "type": "string",
          "doc": ""
        },
        {
          "name": "round",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "round_limit",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxCombatDamageEvent": {
      "base": "",
      "doc": "Observed HP change delivered on FRAME (Lua API 7+; Safe tier).",
      "fields": [
        {
          "name": "amount",
          "type": "integer",
          "doc": "Rounded display HP change magnitude (>= 1; scaled 1/1000 of raw stat units)."
        },
        {
          "name": "raw_delta",
          "type": "string",
          "doc": "Signed stat delta, or the observed HP change for ability damage, in thousandths."
        },
        {
          "name": "is_ability",
          "type": "boolean",
          "doc": "True for a confirmed damage_actor loss. Skip these when triggering abilities from damage."
        },
        {
          "name": "is_heal",
          "type": "boolean",
          "doc": "True when raw_delta > 0 (healing/restoration); false when damage."
        },
        {
          "name": "target_key",
          "type": "integer",
          "doc": "Target actor key (0 if unavailable)."
        },
        {
          "name": "attacker_key",
          "type": "integer",
          "doc": "Attacker/source actor key when known (0 when unknown or environmental)."
        },
        {
          "name": "is_player_target",
          "type": "boolean",
          "doc": "True when the controlled player took this damage/heal."
        },
        {
          "name": "is_player_attacker",
          "type": "boolean",
          "doc": "True when the controlled player is the attributed attacker."
        },
        {
          "name": "realm",
          "type": "'server'|'client'|'unknown'",
          "doc": "Simulation actor realm where ApplyStatDelta executed."
        },
        {
          "name": "flag",
          "type": "integer",
          "doc": "Opaque native flag byte from ApplyStatDelta."
        }
      ]
    },
    "BsxWeaponDrawEvent": {
      "base": "",
      "doc": "Player weapon draw/sheathe transition delivered on FRAME (Lua API 7+; Safe tier; SnapshotProvider=1).",
      "fields": [
        {
          "name": "drawn",
          "type": "boolean",
          "doc": "True when the player drew a weapon; false when sheathed."
        }
      ]
    },
    "BsxAttackHitEvent": {
      "base": "",
      "doc": "Server-realm HP damage hit delivered on FRAME (Lua API 8+; Safe tier).",
      "fields": [
        {
          "name": "amount",
          "type": "integer",
          "doc": "Rounded display HP damage magnitude (>= 1)."
        },
        {
          "name": "raw_delta",
          "type": "string",
          "doc": "Exact signed decimal HP delta applied by StatusComponent::ApplyStatDelta."
        },
        {
          "name": "target_key",
          "type": "integer",
          "doc": "Target actor key (0 if unavailable)."
        },
        {
          "name": "attacker_key",
          "type": "integer",
          "doc": "Attacker actor key when known (0 when unknown)."
        },
        {
          "name": "is_player_target",
          "type": "boolean",
          "doc": "True when the controlled player took the hit."
        },
        {
          "name": "is_player_attacker",
          "type": "boolean",
          "doc": "True when the controlled player dealt the hit."
        },
        {
          "name": "realm",
          "type": "'server'|'client'|'unknown'",
          "doc": "Simulation actor realm."
        },
        {
          "name": "flag",
          "type": "integer",
          "doc": "Opaque native flag byte."
        }
      ]
    },
    "BsxKillEvent": {
      "base": "",
      "doc": "Actor lethal HP transition delivered on FRAME (Lua API 8+; Safe tier).",
      "fields": [
        {
          "name": "target_key",
          "type": "integer",
          "doc": "Killed actor key."
        },
        {
          "name": "killer_key",
          "type": "integer",
          "doc": "Killer actor key when known (0 when unknown)."
        },
        {
          "name": "is_player_target",
          "type": "boolean",
          "doc": "True when the controlled player died."
        },
        {
          "name": "is_player_killer",
          "type": "boolean",
          "doc": "True when the controlled player scored the kill."
        },
        {
          "name": "overkill",
          "type": "string",
          "doc": "Non-negative exact decimal overkill HP amount."
        },
        {
          "name": "realm",
          "type": "'server'|'client'|'unknown'",
          "doc": "Simulation actor realm."
        }
      ]
    },
    "BsxJustActionEvent": {
      "base": "",
      "doc": "Perfect guard / evade window pass delivered on FRAME (Lua API 8+; Safe tier).",
      "fields": [
        {
          "name": "is_guard",
          "type": "boolean",
          "doc": "True for guard window evaluation, false for evade window."
        },
        {
          "name": "kind",
          "type": "'guard'|'evade'",
          "doc": "Action kind string."
        },
        {
          "name": "is_late",
          "type": "boolean",
          "doc": "True when the native late-window output boolean was set."
        },
        {
          "name": "radius",
          "type": "number",
          "doc": "Extra radius parameter passed to EvaluateJustWindow."
        }
      ]
    },
    "BsxGroggyChangedEvent": {
      "base": "",
      "doc": "Groggy stack counter update delivered on FRAME (Lua API 8+; Safe tier).",
      "fields": [
        {
          "name": "actor_key",
          "type": "integer",
          "doc": "Affected actor key."
        },
        {
          "name": "groggy",
          "type": "boolean",
          "doc": "True when resulting groggy stack counter is > 0."
        },
        {
          "name": "added",
          "type": "boolean",
          "doc": "True on groggy stack increment, false on decrement/clear."
        },
        {
          "name": "selector",
          "type": "integer",
          "doc": "Groggy contributor selector (0xFFFF when untagged)."
        },
        {
          "name": "amount",
          "type": "integer",
          "doc": "Groggy delta magnitude applied."
        },
        {
          "name": "stack_count",
          "type": "integer",
          "doc": "Current signed groggy stack counter (+0x340)."
        }
      ]
    },
    "BsxBuffEvent": {
      "base": "",
      "doc": "Client buff apply/remove acknowledgement delivered on FRAME (Lua API 8+; Safe tier).",
      "fields": [
        {
          "name": "actor_key",
          "type": "integer",
          "doc": "Target actor key."
        },
        {
          "name": "buff_key",
          "type": "integer",
          "doc": "Buff definition key from TrocBuffAckInfo (+0x04)."
        },
        {
          "name": "skill_key",
          "type": "integer",
          "doc": "Skill key from TrocBuffAckInfo (+0x00), or 0 when standalone."
        },
        {
          "name": "skill_level",
          "type": "integer",
          "doc": "Skill level (+0x08)."
        },
        {
          "name": "buff_index",
          "type": "integer",
          "doc": "Sub-index within the skill/buff (+0x0C)."
        },
        {
          "name": "uid",
          "type": "integer",
          "doc": "Unique server buff instance ID (+0x10)."
        },
        {
          "name": "caster_key",
          "type": "integer",
          "doc": "Caster actor key (+0x14)."
        },
        {
          "name": "is_player",
          "type": "boolean",
          "doc": "True when actor_key matches the controlled player."
        }
      ]
    },
    "BsxInteractionRequestEvent": {
      "base": "",
      "doc": "Passive client interaction-preemption packet observed on ClientRequest::SendPacket and delivered on FRAME (Lua API 8+; Safe tier).",
      "fields": [
        {
          "name": "actor_key",
          "type": "integer",
          "doc": "Requesting actor key (usually the controlled player)."
        },
        {
          "name": "target_key",
          "type": "integer",
          "doc": "Target NPC or interactable actor key."
        },
        {
          "name": "interaction_key",
          "type": "integer",
          "doc": "Interaction action key from the packet payload."
        },
        {
          "name": "route",
          "type": "integer",
          "doc": "Packet route byte."
        },
        {
          "name": "tick_ms",
          "type": "integer",
          "doc": "Monotonic GetTickCount64() millisecond timestamp when the outgoing packet was observed."
        }
      ]
    },
    "BsxInteractionReceivedEvent": {
      "base": "",
      "doc": "Passive server receipt of TrocTrInteractionPreemptionStepReq::Receive (ID 662) delivered on FRAME (Lua API 8+; Safe tier).",
      "fields": [
        {
          "name": "actor_key",
          "type": "integer",
          "doc": "Requesting actor key from payload +0x00."
        },
        {
          "name": "target_key",
          "type": "integer",
          "doc": "Target NPC or interactable actor key from payload +0x04."
        },
        {
          "name": "interaction_key",
          "type": "integer",
          "doc": "Interaction action key from payload +0x08."
        },
        {
          "name": "route",
          "type": "integer",
          "doc": "Packet route byte from header +0x02."
        },
        {
          "name": "status",
          "type": "integer",
          "doc": "Native receiver ErrorCode written to out_err (0 means parsed and dispatched, not gameplay acceptance)."
        },
        {
          "name": "tick_ms",
          "type": "integer",
          "doc": "Monotonic GetTickCount64() millisecond timestamp when the server receiver completed."
        }
      ]
    },
    "BsxInteractionResultEvent": {
      "base": "",
      "doc": "Passive client receipt of server interaction Ack packets (IDs 6585-6588) delivered on FRAME (Lua API 8+; Safe tier).",
      "fields": [
        {
          "name": "stage",
          "type": "'preemption'|'do_step'|'do_interaction'",
          "doc": "Interaction stage acknowledged by the server."
        },
        {
          "name": "accepted",
          "type": "boolean",
          "doc": "True for SuccessAck (6585, 6587, 6588); false for PreemptionStepFailAck (6586)."
        },
        {
          "name": "actor_key",
          "type": "integer",
          "doc": "Interacting actor key from the Ack payload."
        },
        {
          "name": "target_key",
          "type": "integer",
          "doc": "Target NPC or interactable actor key from the Ack payload."
        },
        {
          "name": "interaction_key",
          "type": "integer",
          "doc": "Interaction action key from the Ack payload."
        },
        {
          "name": "reason",
          "type": "integer",
          "doc": "Native failure ErrorCode from PreemptionStepFailAck payload +0x0C (0 on acceptance)."
        },
        {
          "name": "status",
          "type": "integer",
          "doc": "Native receiver ErrorCode written to out_err."
        },
        {
          "name": "tick_ms",
          "type": "integer",
          "doc": "Monotonic GetTickCount64() millisecond timestamp when the client Ack receiver completed."
        }
      ]
    },
    "BsxDefinitionEntry": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "row",
          "type": "integer",
          "doc": "Cache ordinal."
        },
        {
          "name": "key",
          "type": "integer",
          "doc": "Serialized key, distinct from row."
        },
        {
          "name": "name",
          "type": "string",
          "doc": "Cached internal name, not localized."
        },
        {
          "name": "display_name?",
          "type": "string",
          "doc": "Localized display name when ItemInfo::DisplayName and Localization::sTextPoolManager are declared and loaded."
        }
      ]
    },
    "BsxItemInfo": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "row",
          "type": "integer",
          "doc": "Cache ordinal."
        },
        {
          "name": "key",
          "type": "integer",
          "doc": "Serialized key, distinct from row."
        },
        {
          "name": "name",
          "type": "string",
          "doc": "Cached internal name, not localized."
        },
        {
          "name": "display_name?",
          "type": "string",
          "doc": "Localized display name when ItemInfo::DisplayName and Localization::sTextPoolManager are declared and loaded."
        },
        {
          "name": "max_stack",
          "type": "string",
          "doc": "Exact signed decimal value."
        },
        {
          "name": "max_durability",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "category_row",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "item_type",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "cooldown_ms?",
          "type": "integer",
          "doc": "Active difficulty cooldown duration in ms (`0` if item uses shared fallback storage); Lua API 6+."
        }
      ]
    },
    "BsxTime": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "day",
          "type": "integer",
          "doc": "Client day counter; epoch unknown."
        },
        {
          "name": "hour",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "minute",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "second",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "millisecond",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "day_mod_7",
          "type": "integer",
          "doc": "Stored day counter modulo seven, not a named weekday."
        },
        {
          "name": "progress_multiplier",
          "type": "integer",
          "doc": "Raw u16 that GetTime uses for progress extrapolation."
        }
      ]
    },
    "BsxWeatherSnapshot": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "rain_base",
          "type": "number",
          "doc": "Raw value before native attenuation."
        },
        {
          "name": "snow_base",
          "type": "number",
          "doc": ""
        },
        {
          "name": "override_count?",
          "type": "integer",
          "doc": "Active WeatherController override count when SnapshotProvider=1."
        },
        {
          "name": "precipitation?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "humidity?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "cloudiness?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "wind_direction?",
          "type": "number",
          "doc": "Degrees."
        },
        {
          "name": "wind_speed?",
          "type": "number",
          "doc": ""
        }
      ]
    },
    "BsxPosition": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "x",
          "type": "number",
          "doc": "Game units; scale and compass directions are unverified."
        },
        {
          "name": "y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "z",
          "type": "number",
          "doc": ""
        },
        {
          "name": "yaw_deg?",
          "type": "number",
          "doc": ""
        }
      ]
    },
    "BsxActorSnapshot": {
      "base": "",
      "doc": "Populated when [Lua] SnapshotProvider=1 and WORLD_READY.",
      "fields": [
        {
          "name": "actor",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "controlled",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "kind",
          "type": "'normal'|'child'|'other'",
          "doc": ""
        },
        {
          "name": "dead?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "x?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "z?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "distance?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "yaw_deg?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "character_row?",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "character_name?",
          "type": "string",
          "doc": ""
        },
        {
          "name": "display_name?",
          "type": "string",
          "doc": ""
        },
        {
          "name": "faction?",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxActorList": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "age_ms?",
          "type": "integer",
          "doc": "Snapshot age from game.actors() on Lua API 10+"
        },
        {
          "name": "total",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "truncated",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "sequence",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "[integer]",
          "type": "BsxActorSnapshot",
          "doc": ""
        }
      ]
    },
    "BsxStatSnapshot": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "stat_id",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "current",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "stored",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "max",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "base_max",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "override_max",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "remainder",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxActorScreenBounds": {
      "base": "",
      "doc": "2D projected screen bounds returned by game.actors.screen_bounds().",
      "fields": [
        {
          "name": "x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "w",
          "type": "number",
          "doc": ""
        },
        {
          "name": "h",
          "type": "number",
          "doc": ""
        },
        {
          "name": "cx",
          "type": "number",
          "doc": ""
        },
        {
          "name": "cy",
          "type": "number",
          "doc": ""
        },
        {
          "name": "feet_x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "feet_y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "head_y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "depth",
          "type": "number",
          "doc": ""
        },
        {
          "name": "on_screen",
          "type": "boolean",
          "doc": ""
        }
      ]
    },
    "BsxPlayerState": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "key?",
          "type": "integer",
          "doc": "Transient actor key for the controlled character."
        },
        {
          "name": "split?",
          "type": "boolean",
          "doc": "The focused character differs from the primary child."
        },
        {
          "name": "world_ready",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "in_movie",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "dead?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "in_cutscene?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "in_battle?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "character_row?",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "character_name?",
          "type": "string",
          "doc": ""
        },
        {
          "name": "display_name?",
          "type": "string",
          "doc": ""
        },
        {
          "name": "faction?",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "in_safe_zone?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "in_town?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "weather_mask?",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "active_slot_key?",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "active_slot_occurrence?",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "weapon_out?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "in_cc_state?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "weight_level?",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "wanted_level?",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "world_map_open?",
          "type": "boolean",
          "doc": "Lua API 8+, World Map screen state from UiControlManager observer."
        },
        {
          "name": "main_menu_open?",
          "type": "boolean",
          "doc": "Lua API 8+, Main Menu screen state from UiControlManager observer."
        },
        {
          "name": "menu_open?",
          "type": "boolean",
          "doc": "Lua API 8+, any menu/pause screen requesting reduced time scale or map/main menu."
        },
        {
          "name": "menu_time_scale?",
          "type": "number",
          "doc": "Lua API 8+, requested menu time scale (`< 1.0` when paused/menu active)."
        }
      ]
    },
    "BsxFocusedPlayer": {
      "base": "",
      "doc": "Validated read-only observation of the focused character controlled by the local user (`[Lua] SnapshotProvider=1` and WORLD_READY).",
      "fields": [
        {
          "name": "key",
          "type": "integer",
          "doc": "Transient Actor::Key of the focused character."
        },
        {
          "name": "character_row",
          "type": "integer",
          "doc": "CommonStatusActorComponent::CharacterInfoRow ordinal."
        },
        {
          "name": "character_name?",
          "type": "string",
          "doc": "Optional internal CharacterInfo name when loaded."
        },
        {
          "name": "display_name?",
          "type": "string",
          "doc": "Optional localized CharacterInfo display name when loaded."
        },
        {
          "name": "kind",
          "type": "'normal'|'child'",
          "doc": "Verified client actor class."
        },
        {
          "name": "split",
          "type": "boolean",
          "doc": "True when the focused actor differs from the primary local child actor (ClientActorManager+0x50)."
        },
        {
          "name": "sequence",
          "type": "integer",
          "doc": "Monotonic validated snapshot sequence."
        },
        {
          "name": "generation",
          "type": "string",
          "doc": "Active world generation (decimal string, matching world_ready.generation)."
        },
        {
          "name": "position",
          "type": "BsxPosition",
          "doc": "World XYZ (and optional yaw_deg) from the same validated observation."
        }
      ]
    },
    "BsxInventoryItem": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "bucket",
          "type": "integer",
          "doc": "External bucket tag."
        },
        {
          "name": "index",
          "type": "integer",
          "doc": "Zero-based index within the bucket."
        },
        {
          "name": "row",
          "type": "integer",
          "doc": "Definition ordinal, not an external item key."
        },
        {
          "name": "count",
          "type": "string",
          "doc": "Exact signed decimal count."
        },
        {
          "name": "instance_id?",
          "type": "string",
          "doc": "Decimal ItemNo; omitted when unassigned."
        }
      ]
    },
    "BsxEquipmentItem": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "slot_tag",
          "type": "integer",
          "doc": "Actor-relative tag."
        },
        {
          "name": "index",
          "type": "integer",
          "doc": "Equipment index, not an inventory index."
        },
        {
          "name": "row",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "count",
          "type": "string",
          "doc": ""
        },
        {
          "name": "instance_id?",
          "type": "string",
          "doc": ""
        }
      ]
    },
    "BsxInventorySnapshot": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "actor_key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "generation",
          "type": "string",
          "doc": "Script-local observation generation."
        },
        {
          "name": "truncated",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "[integer]",
          "type": "BsxInventoryItem",
          "doc": ""
        }
      ]
    },
    "BsxEquipmentSnapshot": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "actor_key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "generation",
          "type": "string",
          "doc": ""
        },
        {
          "name": "truncated",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "[integer]",
          "type": "BsxEquipmentItem",
          "doc": ""
        }
      ]
    },
    "CdalRuleSpec": {
      "base": "",
      "doc": "Native Lua API 3.",
      "fields": [
        {
          "name": "expect?",
          "type": "string",
          "doc": "Original bytes at the ID as hex pairs, ?? for any byte, up to 32; checked before hooking."
        },
        {
          "name": "enabled?",
          "type": "boolean",
          "doc": "false installs the rule paused until rule:enable(true); default true."
        },
        {
          "name": "after?",
          "type": "boolean",
          "doc": "func IDs: run when the function returns; rax/xmm0 are the result, other registers the entry arguments."
        },
        {
          "name": "context?",
          "type": "boolean",
          "doc": "With after = true: each call is followed from entry to return (or an exception); rules inside a marked call reach its temporaries as %%0..%%7 and `depth` counts marked calls. Inside an unmarked call (when false, before failed, paused) %%N, buf and depth fail. when is checked at entry."
        },
        {
          "name": "unwind?",
          "type": "boolean",
          "doc": "With after = true and before, context or an entry walk: the return phase also runs when an exception leaves a matched call (no result: rax/xmm0 refused there)."
        },
        {
          "name": "buffer?",
          "type": "boolean",
          "doc": "With context = true: each call gets a zeroed 2048-byte buffer, buf[OFF].type (OFF a constant, a slot, or slot+constant), and `buf` is its address for each."
        },
        {
          "name": "before?",
          "type": "BsxRuleSet[]",
          "doc": "With after = true: run at function entry (conditions checked then); may change rcx/rdx/r8/r9/xmm0-3, memory, cells, temporaries; `set` then runs at return of the same call, sharing %0..%7."
        },
        {
          "name": "stop_on_failure?",
          "type": "boolean",
          "doc": "A change that cannot be made (unreadable/unwritable address, division by zero) skips the later changes and the rule's jump/ret."
        },
        {
          "name": "when?",
          "type": "BsxRuleCondition[]",
          "doc": "Up to 32 {operand, comparison, value} conditions (absent/present take no value); all must hold."
        },
        {
          "name": "each?",
          "type": "CdalRuleEach",
          "doc": "Walk a bounded list before `set`: its own `set` runs once per element, with @ the element's address."
        },
        {
          "name": "set?",
          "type": "BsxRuleSet[]",
          "doc": "One to 32 {operand, operation, value} operations, in order; {operand, \"cas\", new, expected} swaps 4- or 8-byte memory only if it still holds expected."
        },
        {
          "name": "ret?",
          "type": "BsxRuleReturn",
          "doc": "{return operand, value} at a function entry; cannot be combined with set."
        },
        {
          "name": "jump?",
          "type": "integer",
          "doc": "Continue at the ID's address plus this many bytes after the operations; must land on an instruction; not with ret."
        }
      ]
    },
    "CdalRuleEach": {
      "base": "",
      "doc": "A bounded list walk in a rule. Give count or end, not both.",
      "fields": [
        {
          "name": "list",
          "type": "string",
          "doc": "Whole-number operand holding the first element's address, such as \"[rcx+0x48].u64\"."
        },
        {
          "name": "count?",
          "type": "string",
          "doc": "Whole-number operand holding the number of elements."
        },
        {
          "name": "[\"end\"]?",
          "type": "string",
          "doc": "Whole-number operand holding the address after the last element."
        },
        {
          "name": "stride",
          "type": "integer",
          "doc": "Bytes from one element to the next, 1 to 65536."
        },
        {
          "name": "max",
          "type": "integer",
          "doc": "At most this many elements are walked, 1 to 1024."
        },
        {
          "name": "entry?",
          "type": "boolean",
          "doc": "With after = true: walk when the function is entered, after before; set runs at return."
        },
        {
          "name": "set",
          "type": "BsxRuleSet[]",
          "doc": "Operations per element; @ is the element's address ([@+0x10].u32). A false check step skips to the next element; a failed change with stop_on_failure stops the walk, the rest of set and jump/ret. Shares the 32 operations with before and set."
        }
      ]
    },
    "BsxModInfo": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "folder",
          "type": "string",
          "doc": ""
        },
        {
          "name": "name",
          "type": "string",
          "doc": ""
        },
        {
          "name": "version",
          "type": "string",
          "doc": ""
        },
        {
          "name": "state",
          "type": "string",
          "doc": ""
        },
        {
          "name": "exports",
          "type": "string[]",
          "doc": ""
        }
      ]
    },
    "BsxAudioOptions": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "volume?",
          "type": "number",
          "doc": "Playback gain in `0.0..4.0` (default `1.0`)."
        },
        {
          "name": "pitch?",
          "type": "number",
          "doc": "Playback pitch ratio in `0.25..4.0` (default `1.0`)."
        },
        {
          "name": "loop?",
          "type": "boolean",
          "doc": "Loop playback until stopped or unloaded (default `false`)."
        }
      ]
    },
    "BsxTweenOptions": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "ease?",
          "type": "BsxTweenEase",
          "doc": "Easing curve name (default `'linear'`)."
        },
        {
          "name": "on_done?",
          "type": "fun()",
          "doc": ""
        }
      ]
    },
    "BsxMemoryInfo": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "working_set_mb",
          "type": "number",
          "doc": "Current process working set in MiB."
        },
        {
          "name": "peak_working_set_mb",
          "type": "number",
          "doc": "Peak process working set in MiB."
        },
        {
          "name": "private_mb",
          "type": "number",
          "doc": "Committed private bytes in MiB."
        },
        {
          "name": "system_total_mb",
          "type": "number",
          "doc": "Total physical system RAM in MiB."
        },
        {
          "name": "system_avail_mb",
          "type": "number",
          "doc": "Available physical system RAM in MiB."
        },
        {
          "name": "system_load_pct",
          "type": "integer",
          "doc": "Windows physical memory load percentage (`0..100`)."
        },
        {
          "name": "window_focused",
          "type": "boolean",
          "doc": "True when a window owned by this process is currently in the foreground."
        },
        {
          "name": "cooldown_remaining_sec",
          "type": "number",
          "doc": "Seconds remaining on the global 30 s trim cooldown (`0` when ready)."
        },
        {
          "name": "trim_in_progress",
          "type": "boolean",
          "doc": "True while the background working-set trim worker is running."
        },
        {
          "name": "last_trim_seq",
          "type": "integer",
          "doc": "Monotonic counter incremented each time an asynchronous trim completes."
        },
        {
          "name": "last_trim_before_mb",
          "type": "number",
          "doc": "Working set in MiB captured when the most recent completed trim started."
        },
        {
          "name": "last_trim_after_mb",
          "type": "number",
          "doc": "Working set in MiB captured immediately after the most recent completed trim finished."
        },
        {
          "name": "last_trim_freed_mb",
          "type": "number",
          "doc": "Working set reduction in MiB from the most recent completed trim."
        }
      ]
    },
    "BsxMemoryTrimResult": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "before_mb",
          "type": "number",
          "doc": "Process working set before trimming in MiB."
        },
        {
          "name": "after_mb",
          "type": "number",
          "doc": "Working set snapshot at queue time (`pending = true`) or final working set after completion."
        },
        {
          "name": "freed_mb",
          "type": "number",
          "doc": "Working set reduction in MiB (`0` while `pending = true`; read `info().last_trim_freed_mb` once done)."
        },
        {
          "name": "cooldown_sec",
          "type": "integer",
          "doc": "Host-enforced global cooldown in seconds (`30`)."
        },
        {
          "name": "pending",
          "type": "boolean",
          "doc": "True because trimming runs asynchronously off `FRAME`; poll `bsx.memory.info()` for `last_trim_seq` / `trim_in_progress`."
        }
      ]
    },
    "BsxSystemInfo": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "viewport_w",
          "type": "integer",
          "doc": "Game window client width in pixels (or primary screen width if headless)."
        },
        {
          "name": "viewport_h",
          "type": "integer",
          "doc": "Game window client height in pixels (or primary screen height if headless)."
        },
        {
          "name": "fps",
          "type": "number",
          "doc": "Smoothed frames per second measured across up to the last 120 `FRAME` boundaries."
        },
        {
          "name": "frame_ms",
          "type": "number",
          "doc": "Average frame interval in milliseconds across up to the last 120 frames."
        },
        {
          "name": "fps_1pct_low",
          "type": "number",
          "doc": "1% low FPS estimate (1000 / 99th-percentile frame time) over recent frames."
        },
        {
          "name": "uptime_sec",
          "type": "number",
          "doc": "Elapsed runtime seconds since BSX Lua started."
        },
        {
          "name": "frame_count",
          "type": "integer",
          "doc": "Total `FRAME` callbacks seen since startup."
        },
        {
          "name": "window_focused",
          "type": "boolean",
          "doc": "True when a window owned by this process is currently in the foreground."
        },
        {
          "name": "monitor_hz",
          "type": "integer",
          "doc": "Current display refresh rate in Hz (0 if unavailable)."
        }
      ]
    },
    "Bsx": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "api_version",
          "type": "integer",
          "doc": "Running native BSX interface version."
        }
      ]
    },
    "BsxLocaleInfo": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "code",
          "type": "string",
          "doc": "Canonical 15-language game code (\"ENG\", \"GER\", \"SPA-ES\", \"ARA\", etc.)."
        },
        {
          "name": "native_name",
          "type": "string",
          "doc": "UTF-8 native display name (e.g. \"Deutsch\")."
        },
        {
          "name": "source",
          "type": "'default'|'game'|'override'",
          "doc": "Active language source."
        },
        {
          "name": "is_rtl",
          "type": "boolean",
          "doc": "True for right-to-left languages (\"ARA\")."
        }
      ]
    },
    "BsxLanguageEntry": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "code",
          "type": "string",
          "doc": "Canonical game language code."
        },
        {
          "name": "native_name",
          "type": "string",
          "doc": "UTF-8 native display name."
        },
        {
          "name": "is_rtl",
          "type": "boolean",
          "doc": "True for right-to-left languages."
        }
      ]
    },
    "BsxI18nLoadOptions": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "dir?",
          "type": "string",
          "doc": "Static subfolder inside the script folder (default \"locales\")."
        }
      ]
    },
    "BsxColorRgba": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "r",
          "type": "number",
          "doc": "Red channel in 0..1."
        },
        {
          "name": "g",
          "type": "number",
          "doc": "Green channel in 0..1."
        },
        {
          "name": "b",
          "type": "number",
          "doc": "Blue channel in 0..1."
        },
        {
          "name": "a",
          "type": "number",
          "doc": "Alpha channel in 0..1."
        },
        {
          "name": "hex",
          "type": "string",
          "doc": "Uppercase #RRGGBBAA string."
        }
      ]
    },
    "BsxListboxItem": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "label",
          "type": "string",
          "doc": "Nonempty item label, at most 127 UTF-8 bytes."
        },
        {
          "name": "category?",
          "type": "string",
          "doc": "Optional category filter tag, at most 63 UTF-8 bytes."
        }
      ]
    },
    "BsxListboxOptions": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "selected?",
          "type": "integer",
          "doc": "Initial 1-based selected index (or 0 for none)."
        },
        {
          "name": "height?",
          "type": "number",
          "doc": "Scrollable child height in 80..800 pixels (default 220)."
        },
        {
          "name": "searchable?",
          "type": "boolean",
          "doc": "Show built-in live Search input and Category filter (default true)."
        }
      ]
    },
    "BsxPanelTheme": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "accent?",
          "type": "BsxColor",
          "doc": "Primary accent color (buttons/hovered states)."
        },
        {
          "name": "child_bg?",
          "type": "BsxColor",
          "doc": "Scrollable child background color."
        },
        {
          "name": "bg?",
          "type": "BsxColor",
          "doc": "Alias for `child_bg`."
        },
        {
          "name": "frame_bg?",
          "type": "BsxColor",
          "doc": "Input/combo/slider frame background color."
        },
        {
          "name": "text?",
          "type": "BsxColor",
          "doc": "Primary text color."
        },
        {
          "name": "border?",
          "type": "BsxColor",
          "doc": "Border color."
        },
        {
          "name": "header?",
          "type": "BsxColor",
          "doc": "Section/selectable header color."
        }
      ]
    },
    "BsxHudOptions": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "pinned?",
          "type": "boolean",
          "doc": "Default true for bsx.ui.hud."
        },
        {
          "name": "solo?",
          "type": "boolean",
          "doc": "When true, hides the main BSX overlay window while open (default false; defaults alpha to 0.94 when omitted)."
        },
        {
          "name": "hide_when_closed?",
          "type": "boolean",
          "doc": "When true, hides this HUD panel while the overlay is closed instead of pinning it over gameplay (default false)."
        },
        {
          "name": "alpha?",
          "type": "number",
          "doc": "Background opacity in 0..1 (defaults to 0.94 for solo panels, 0.45 otherwise)."
        },
        {
          "name": "x?",
          "type": "number",
          "doc": "Initial screen X position (-1..16384)."
        },
        {
          "name": "y?",
          "type": "number",
          "doc": "Initial screen Y position (-1..16384)."
        },
        {
          "name": "w?",
          "type": "number",
          "doc": "Optional initial window width in pixels (0 for auto-resize, or 120..4096 for a resizable floating window)."
        },
        {
          "name": "h?",
          "type": "number",
          "doc": "Optional initial window height in pixels (0 for auto-resize, or 80..4096 for a resizable floating window)."
        }
      ]
    },
    "BsxToastOptions": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "level?",
          "type": "'info'|'ok'|'warn'",
          "doc": "Visual accent level (default `'info'`)."
        },
        {
          "name": "duration_ms?",
          "type": "number",
          "doc": "Visibility duration in milliseconds (clamped `500..15000`, default `3500`)."
        }
      ]
    },
    "BsxUiMouseState": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "x",
          "type": "number",
          "doc": "Cursor client X coordinate in pixels."
        },
        {
          "name": "y",
          "type": "number",
          "doc": "Cursor client Y coordinate in pixels."
        },
        {
          "name": "left",
          "type": "boolean",
          "doc": "Left mouse button held while game window is focused."
        },
        {
          "name": "right",
          "type": "boolean",
          "doc": "Right mouse button held while game window is focused."
        },
        {
          "name": "middle",
          "type": "boolean",
          "doc": "Middle mouse button held while game window is focused."
        },
        {
          "name": "shift",
          "type": "boolean",
          "doc": "Shift modifier held while game window is focused."
        },
        {
          "name": "ctrl",
          "type": "boolean",
          "doc": "Ctrl modifier held while game window is focused."
        },
        {
          "name": "alt",
          "type": "boolean",
          "doc": "Alt modifier held while game window is focused."
        },
        {
          "name": "viewport_w",
          "type": "number",
          "doc": "Current overlay viewport width in pixels."
        },
        {
          "name": "viewport_h",
          "type": "number",
          "doc": "Current overlay viewport height in pixels."
        },
        {
          "name": "overlay_open",
          "type": "boolean",
          "doc": "Whether BSX Overlay is open (`BSX.Overlay.State/2` or `BSX.Overlay.State/1`)."
        },
        {
          "name": "external_menu_open",
          "type": "boolean",
          "doc": "Whether an external menu bridge reports open (`BSX.ExternalMenu.State/1`)."
        },
        {
          "name": "ui_hovered",
          "type": "boolean",
          "doc": "Whether an overlay window/widget currently hovers or captures the pointer."
        },
        {
          "name": "focused",
          "type": "boolean",
          "doc": "Whether the game window is currently focused in the foreground."
        }
      ]
    },
    "BsxWeatherOverride": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "precipitation?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "humidity?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "cloudiness?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "wind_direction?",
          "type": "number",
          "doc": "Degrees."
        },
        {
          "name": "wind_speed?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "rain?",
          "type": "number",
          "doc": "Rain base intensity override (0..10)."
        },
        {
          "name": "snow?",
          "type": "number",
          "doc": "Snow base intensity override (0..10)."
        },
        {
          "name": "fog?",
          "type": "number",
          "doc": "Optional height fog & mist density override (0..1)."
        },
        {
          "name": "cloud_density?",
          "type": "number",
          "doc": "Optional volumetric base cloud density override (0..1)."
        },
        {
          "name": "cloud_alpha?",
          "type": "number",
          "doc": "Optional volumetric cloud alpha/opacity override (0..1)."
        },
        {
          "name": "cloud_speed?",
          "type": "number",
          "doc": "Optional cloud drift speed multiplier (0..5)."
        },
        {
          "name": "cloud_thickness?",
          "type": "number",
          "doc": "Optional volumetric cloud thickness multiplier (0.1..4.0)."
        },
        {
          "name": "sun_brightness?",
          "type": "number",
          "doc": "Optional directional sun luminance multiplier (0.1..2.0)."
        },
        {
          "name": "wetness?",
          "type": "number",
          "doc": "Optional surface puddle & droplet wetness (0..1)."
        },
        {
          "name": "dust?",
          "type": "number",
          "doc": "Optional sandstorm/dust intensity term (0..10)."
        }
      ]
    },
    "BsxCameraPose": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "valid",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "z",
          "type": "number",
          "doc": ""
        },
        {
          "name": "fwd_x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "fwd_y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "fwd_z",
          "type": "number",
          "doc": ""
        },
        {
          "name": "right_x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "right_y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "right_z",
          "type": "number",
          "doc": ""
        },
        {
          "name": "up_x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "up_y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "up_z",
          "type": "number",
          "doc": ""
        },
        {
          "name": "fov",
          "type": "number",
          "doc": ""
        },
        {
          "name": "roll_deg",
          "type": "number",
          "doc": ""
        },
        {
          "name": "proj_x?",
          "type": "number",
          "doc": "Camera projection X diagonal (`mat2[0]`, when available from `ComposeCamera`)."
        },
        {
          "name": "proj_y?",
          "type": "number",
          "doc": "Camera projection Y diagonal (`mat2[5]`, when available from `ComposeCamera`)."
        }
      ]
    },
    "BsxCameraDof": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "override_active",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "focus_distance",
          "type": "number",
          "doc": ""
        },
        {
          "name": "focal_length",
          "type": "number",
          "doc": ""
        },
        {
          "name": "aperture",
          "type": "number",
          "doc": ""
        },
        {
          "name": "bokeh_size",
          "type": "number",
          "doc": ""
        },
        {
          "name": "live_valid",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "live_enabled",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "live_focus_distance",
          "type": "number",
          "doc": ""
        },
        {
          "name": "live_focal_length",
          "type": "number",
          "doc": ""
        },
        {
          "name": "live_aperture",
          "type": "number",
          "doc": ""
        },
        {
          "name": "live_bokeh_size",
          "type": "number",
          "doc": ""
        }
      ]
    },
    "BsxCameraDofOptions": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "enabled?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "focus_distance?",
          "type": "number",
          "doc": "0.1..5000.0"
        },
        {
          "name": "focal_length?",
          "type": "number",
          "doc": "1.0..500.0"
        },
        {
          "name": "aperture?",
          "type": "number",
          "doc": "0.5..64.0"
        },
        {
          "name": "bokeh_size?",
          "type": "number",
          "doc": "0.0..32.0"
        }
      ]
    },
    "BsxRaycastHit": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "hit",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "x?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "z?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "distance?",
          "type": "number",
          "doc": ""
        }
      ]
    },
    "BsxRaycastSegmentResult": {
      "base": "",
      "doc": "3D segment or directed physics raycast result (Lua API 7+; Safe tier; SnapshotProvider=1).",
      "fields": [
        {
          "name": "hit",
          "type": "boolean",
          "doc": "True when the segment hit terrain, geometry, or an actor collision volume."
        },
        {
          "name": "x",
          "type": "number",
          "doc": "Hit world X coordinate (or segment end X on miss)."
        },
        {
          "name": "y",
          "type": "number",
          "doc": "Hit world Y coordinate (or segment end Y on miss)."
        },
        {
          "name": "z",
          "type": "number",
          "doc": "Hit world Z coordinate (or segment end Z on miss)."
        },
        {
          "name": "nx",
          "type": "number",
          "doc": "Surface hit normal X (0 on miss)."
        },
        {
          "name": "ny",
          "type": "number",
          "doc": "Surface hit normal Y (0 on miss)."
        },
        {
          "name": "nz",
          "type": "number",
          "doc": "Surface hit normal Z (0 on miss)."
        },
        {
          "name": "distance",
          "type": "number",
          "doc": "Distance from origin to hit point in meters (or clamped segment length on miss)."
        },
        {
          "name": "fraction",
          "type": "number",
          "doc": "Normalized hit fraction in [0.0, 1.0] (1.0 on miss)."
        },
        {
          "name": "actor_key",
          "type": "integer",
          "doc": "Validated actor key if an actor volume was hit; 0 otherwise."
        }
      ]
    },
    "BsxAppearancePart": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "name?",
          "type": "string",
          "doc": ""
        },
        {
          "name": "override_mode",
          "type": "integer",
          "doc": "-1 = native, 0 = hide, 1 = show"
        },
        {
          "name": "last_native",
          "type": "number",
          "doc": ""
        }
      ]
    },
    "BsxCustomizationMeshPart": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "part",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "value",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxCustomizationDecoration": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "index",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "value",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxCustomizationState": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "valid",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "mesh_parts",
          "type": "BsxCustomizationMeshPart[]",
          "doc": ""
        },
        {
          "name": "decorations",
          "type": "BsxCustomizationDecoration[]",
          "doc": ""
        }
      ]
    },
    "BsxTargetActor": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "actor",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "dead?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "x?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "z?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "character_row?",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "character_name?",
          "type": "string",
          "doc": ""
        },
        {
          "name": "display_name?",
          "type": "string",
          "doc": ""
        }
      ]
    },
    "BsxTargetInfo": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "actor_key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "sequence",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "age_ms",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "actor?",
          "type": "BsxTargetActor",
          "doc": ""
        }
      ]
    },
    "BsxMapMarker": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "z",
          "type": "number",
          "doc": ""
        },
        {
          "name": "sequence",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "age_ms",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxItemSearchOptions": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "category_row?",
          "type": "integer",
          "doc": "Filter hits to exact ItemInfo category row (`0..65534`)."
        },
        {
          "name": "item_type?",
          "type": "integer",
          "doc": "Filter hits to exact ItemInfo item_type (`0..255`)."
        }
      ]
    },
    "BsxActiveBuff": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "buff_row?",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "skill_row?",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "sub_index",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "level",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "uid",
          "type": "integer",
          "doc": "Unique buff instance ID for `game.buffs.remove(uid)`."
        },
        {
          "name": "is_skill",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "name?",
          "type": "string",
          "doc": ""
        }
      ]
    },
    "BsxCombatStatBonus": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "stat_id",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "delta",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "name?",
          "type": "string",
          "doc": ""
        }
      ]
    },
    "BsxUiState": {
      "base": "",
      "doc": "Lua API 8+, Safe-tier native UiControlManager screen/menu state.",
      "fields": [
        {
          "name": "available",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "world_map_open",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "main_menu_open",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "menu_open",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "menu_time_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "active_control_count",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxAudioAvailability": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "available",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "initialized",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "has_post",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "has_stop",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "has_rtpc",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "has_state",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "has_switch",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "observed_count",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "has_catalog",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "catalog_count",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "observed_event_count",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxAudioCatalogEntry": {
      "base": "",
      "doc": "Lua API 8+, Wwise event entry from AudioEvent::sDefinitionRegistry.",
      "fields": [
        {
          "name": "id",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "name",
          "type": "string",
          "doc": ""
        }
      ]
    },
    "BsxAudioObservedEvent": {
      "base": "",
      "doc": "Lua API 8+, live observed Wwise PostEvent call.",
      "fields": [
        {
          "name": "id",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "name",
          "type": "string",
          "doc": ""
        },
        {
          "name": "object_id",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "count",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxQuestStatus": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "row?",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "state",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "started",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "completed",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "completion_seconds",
          "type": "number",
          "doc": ""
        },
        {
          "name": "name?",
          "type": "string",
          "doc": ""
        },
        {
          "name": "display_name?",
          "type": "string",
          "doc": ""
        }
      ]
    },
    "BsxSubLevel": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "level",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "min_level?",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "max_level?",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxEquippedDye": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "color_id",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "sub_index",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "channel",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "params",
          "type": "integer[]",
          "doc": ""
        }
      ]
    },
    "BsxEquippedItemDyes": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "slot_tag",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "item_row",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "dyes",
          "type": "BsxEquippedDye[]",
          "doc": ""
        }
      ]
    },
    "BsxVisualEquipItem": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "item_row",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "sub_slot",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxVisualEquipSlot": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "slot_tag",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "items",
          "type": "BsxVisualEquipItem[]",
          "doc": ""
        }
      ]
    },
    "BsxRecipeTweakFields": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "craft_tool_row?",
          "type": "integer",
          "doc": "CraftToolInfo ordinal (`0..65535`)."
        },
        {
          "name": "required_knowledge_row?",
          "type": "integer",
          "doc": "KnowledgeInfo ordinal (`0..65535`)."
        },
        {
          "name": "apply_enchant_level?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "material_count_scale?",
          "type": "number",
          "doc": "Material count scale multiplier (`0.0..10.0`)."
        }
      ]
    },
    "BsxDyeColorGroup": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "row",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "name",
          "type": "string",
          "doc": ""
        },
        {
          "name": "is_blocked",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "color_count",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxDyeTexturePalette": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "row",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "name",
          "type": "string",
          "doc": ""
        },
        {
          "name": "is_blocked",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "texture_set_index",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "texture_set_count",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxDyePalettesResult": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "color_groups",
          "type": "BsxDyeColorGroup[]",
          "doc": ""
        },
        {
          "name": "texture_palettes",
          "type": "BsxDyeTexturePalette[]",
          "doc": ""
        }
      ]
    },
    "BsxObservedPet": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "mercenary_no",
          "type": "string",
          "doc": "Exact decimal unsigned 64-bit mercenary ID."
        },
        {
          "name": "actor_key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "action",
          "type": "string",
          "doc": ""
        }
      ]
    },
    "BsxCameraOffset": {
      "base": "",
      "doc": "Lua API 9+, active third-person camera pivot offset overrides in meters.",
      "fields": [
        {
          "name": "x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "z",
          "type": "number",
          "doc": ""
        }
      ]
    },
    "BsxCameraTurnSpeed": {
      "base": "",
      "doc": "Lua API 9+, third-person camera yaw and pitch rotation speed scales.",
      "fields": [
        {
          "name": "yaw",
          "type": "number",
          "doc": ""
        },
        {
          "name": "pitch",
          "type": "number",
          "doc": ""
        }
      ]
    },
    "BsxCameraRig": {
      "base": "",
      "doc": "Lua API 9+, third-person camera rig, damping, smoothing, and toggle state.",
      "fields": [
        {
          "name": "distance_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "offset_x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "offset_y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "offset_z",
          "type": "number",
          "doc": ""
        },
        {
          "name": "yaw_speed",
          "type": "number",
          "doc": ""
        },
        {
          "name": "pitch_speed",
          "type": "number",
          "doc": ""
        },
        {
          "name": "has_input_damping",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "input_damping?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "has_pivot_smoothing",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "pivot_smoothing?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "sway_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "pitch_zoom",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "camera_shake",
          "type": "boolean",
          "doc": ""
        }
      ]
    },
    "BsxCameraRigOpts": {
      "base": "",
      "doc": "Lua API 9+, options for `game.camera.set_rig(options)`.",
      "fields": [
        {
          "name": "distance_scale?",
          "type": "number",
          "doc": "Finite `0.25..4.0`."
        },
        {
          "name": "offset_x?",
          "type": "number",
          "doc": "Finite `-3.0..3.0`."
        },
        {
          "name": "offset_y?",
          "type": "number",
          "doc": "Finite `-3.0..3.0`."
        },
        {
          "name": "offset_z?",
          "type": "number",
          "doc": "Finite `-5.0..5.0`."
        },
        {
          "name": "yaw_speed?",
          "type": "number",
          "doc": "Finite `0.1..5.0`."
        },
        {
          "name": "pitch_speed?",
          "type": "number",
          "doc": "Finite `0.1..5.0`."
        },
        {
          "name": "input_damping?",
          "type": "number|false",
          "doc": "Finite `0.0..1.0`, or `false` to restore native damping."
        },
        {
          "name": "pivot_smoothing?",
          "type": "number|false",
          "doc": "Finite `0.0..100.0`, or `false` to restore native pivot smoothing."
        },
        {
          "name": "sway_scale?",
          "type": "number",
          "doc": "Finite `0.0..3.0`."
        },
        {
          "name": "pitch_zoom?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "camera_shake?",
          "type": "boolean",
          "doc": ""
        }
      ]
    },
    "BsxGamepadCamera": {
      "base": "",
      "doc": "Lua API 9+, right-stick gamepad camera sensitivity, deadzone, and response curve state.",
      "fields": [
        {
          "name": "sensitivity_x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "sensitivity_y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "has_inner_deadzone",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "inner_deadzone",
          "type": "number",
          "doc": ""
        },
        {
          "name": "outer_deadzone",
          "type": "number",
          "doc": ""
        },
        {
          "name": "curve",
          "type": "number",
          "doc": ""
        },
        {
          "name": "native_deadzone_available",
          "type": "boolean",
          "doc": ""
        }
      ]
    },
    "BsxGamepadCameraOpts": {
      "base": "",
      "doc": "Lua API 9+, options for `game.input.set_gamepad_camera(options)`.",
      "fields": [
        {
          "name": "sensitivity?",
          "type": "number",
          "doc": "Uniform X/Y multiplier `0.1..5.0`."
        },
        {
          "name": "sensitivity_x?",
          "type": "number",
          "doc": "Horizontal multiplier `0.1..5.0`."
        },
        {
          "name": "sensitivity_y?",
          "type": "number",
          "doc": "Vertical multiplier `0.1..5.0`."
        },
        {
          "name": "inner_deadzone?",
          "type": "number|false",
          "doc": "Inner radial deadzone override `0.0..0.6`, or `false` to clear."
        },
        {
          "name": "outer_deadzone?",
          "type": "number",
          "doc": "Outer radial ceiling `0.0..0.5`."
        },
        {
          "name": "curve?",
          "type": "number",
          "doc": "Power response curve exponent `0.25..4.0`."
        }
      ]
    },
    "BsxHudLetterbox": {
      "base": "",
      "doc": "Lua API 9+, cinematic letterbox state.",
      "fields": [
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ]
    },
    "BsxHudLetterboxOpts": {
      "base": "",
      "doc": "Lua API 9+, options table for `game.ui.set_letterbox(opts)`.",
      "fields": [
        {
          "name": "enabled?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "scale?",
          "type": "number",
          "doc": "Finite `0.0..4.0`."
        }
      ]
    },
    "BsxHudElement": {
      "base": "",
      "doc": "Lua API 9+, resolved native UI panel visibility state.",
      "fields": [
        {
          "name": "name",
          "type": "string",
          "doc": ""
        },
        {
          "name": "found",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "has_override",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "visible",
          "type": "boolean",
          "doc": ""
        }
      ]
    },
    "BsxBloodStatus": {
      "base": "",
      "doc": "Lua API 9+, blood runtime hook readiness and live match counters.",
      "fields": [
        {
          "name": "hooks_ready",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "active_decals_observed",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "body_decals_created",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "blood_effects_matched",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "ground_decals_matched",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "decal_emitters_extended",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "body_blood_instances_tuned",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "spawned_blood_active",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "spawned_blood_total",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "player_spatters_applied",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "pool_evictions_blocked",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "popin_refreshes",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "footprints_spawned",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxBloodSettings": {
      "base": "",
      "doc": "Lua API 9+, active blood decal, splatter, pool, body decal cap, visual crispness/tint, weapon blood, player spatter, native spawner, and filter settings.",
      "fields": [
        {
          "name": "decal_lifetime_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "decal_fade_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "splatter_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "splatter_lifetime_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "pool_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "pool_lifetime_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "max_body_decals",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "droplet_count_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "spray_velocity_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "gravity_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "sim_speed_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "opacity_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "decal_all_surfaces",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "wetness_duration_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "crisp_blood_decals",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "blood_tint_r",
          "type": "number",
          "doc": ""
        },
        {
          "name": "blood_tint_g",
          "type": "number",
          "doc": ""
        },
        {
          "name": "blood_tint_b",
          "type": "number",
          "doc": ""
        },
        {
          "name": "body_wet_gloss",
          "type": "number",
          "doc": ""
        },
        {
          "name": "body_stain_opacity",
          "type": "number",
          "doc": ""
        },
        {
          "name": "body_slope_sharpness",
          "type": "number",
          "doc": ""
        },
        {
          "name": "body_blood_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "unlimited_blood_pools",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "multi_hit_blood_count",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "weapon_blood_lifetime_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "weapon_blood_opacity_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "player_attacker_spatter",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "player_spatter_intensity",
          "type": "number",
          "doc": ""
        },
        {
          "name": "player_blood_duration_sec",
          "type": "number",
          "doc": ""
        },
        {
          "name": "spawn_hit_blood_pools",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "corpse_bleed_pools",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "arterial_spray_bursts",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "bloody_footprints",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "max_spawned_blood_pools",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "spawned_blood_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "player_only",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "npc_only",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "wash_off_enabled",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "wash_off_available",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "active_decals_observed",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "body_decals_created",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "blood_effects_matched",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "ground_decals_matched",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "decal_emitters_extended",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "body_blood_instances_tuned",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "spawned_blood_active",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "spawned_blood_total",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "player_spatters_applied",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "pool_evictions_blocked",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "popin_refreshes",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "footprints_spawned",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxBloodSettingsOpts": {
      "base": "",
      "doc": "Lua API 9+, options for `game.blood.set_settings(options)` / `game.blood.configure(options)`.",
      "fields": [
        {
          "name": "decal_lifetime_scale?",
          "type": "number",
          "doc": "Finite `0.05..100.0`."
        },
        {
          "name": "decal_fade_scale?",
          "type": "number",
          "doc": "Finite `0.05..20.0`."
        },
        {
          "name": "splatter_scale?",
          "type": "number",
          "doc": "Finite `0.05..10.0`."
        },
        {
          "name": "splatter_lifetime_scale?",
          "type": "number",
          "doc": "Finite `0.05..100.0`."
        },
        {
          "name": "pool_scale?",
          "type": "number",
          "doc": "Finite `0.05..10.0`."
        },
        {
          "name": "pool_lifetime_scale?",
          "type": "number",
          "doc": "Finite `0.1..30.0`."
        },
        {
          "name": "pool_lifetime?",
          "type": "number",
          "doc": "Alias for `pool_lifetime_scale` (`0.1..30.0`)."
        },
        {
          "name": "max_body_decals?",
          "type": "integer",
          "doc": "Integer `6..32` (native default `6`)."
        },
        {
          "name": "droplet_count_scale?",
          "type": "number",
          "doc": "Finite `0.05..20.0`."
        },
        {
          "name": "spray_velocity_scale?",
          "type": "number",
          "doc": "Finite `0.0..20.0`."
        },
        {
          "name": "gravity_scale?",
          "type": "number",
          "doc": "Finite `-5.0..10.0`."
        },
        {
          "name": "sim_speed_scale?",
          "type": "number",
          "doc": "Finite `0.05..10.0`."
        },
        {
          "name": "opacity_scale?",
          "type": "number",
          "doc": "Finite `0.0..10.0`."
        },
        {
          "name": "decal_all_surfaces?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "wetness_duration_scale?",
          "type": "number",
          "doc": "Finite `0.05..100.0`."
        },
        {
          "name": "crisp_blood_decals?",
          "type": "boolean",
          "doc": "Disable Variable Rate Shading blur on ground blood decals (`clone+0x3D0 = 0`, `clone+0x42E = 1`)."
        },
        {
          "name": "blood_tint_r?",
          "type": "number",
          "doc": "Red blood tint multiplier (`-1.0` = native, or `0.05..2.0`)."
        },
        {
          "name": "blood_tint_g?",
          "type": "number",
          "doc": "Green blood tint multiplier (`-1.0` = native, or `0.05..2.0`)."
        },
        {
          "name": "blood_tint_b?",
          "type": "number",
          "doc": "Blue blood tint multiplier (`-1.0` = native, or `0.05..2.0`)."
        },
        {
          "name": "body_wet_gloss?",
          "type": "number",
          "doc": "Minimum body-blood wetness gloss floor (`-1.0` = native, or `0.0..1.0`)."
        },
        {
          "name": "body_stain_opacity?",
          "type": "number",
          "doc": "Body-blood stain opacity multiplier (`-1.0` = native, or `0.2..2.5`)."
        },
        {
          "name": "body_slope_sharpness?",
          "type": "number",
          "doc": "Body-blood normal/slope sharpness (`-1.0` = native, or `0.0..1.0`)."
        },
        {
          "name": "body_blood_scale?",
          "type": "number",
          "doc": "Body-blood projection box XYZ scale (`0.25..3.0`, default `1.0`)."
        },
        {
          "name": "unlimited_blood_pools?",
          "type": "boolean",
          "doc": "Bypass `EffectLimitManager` (`6279`) 5-pool global eviction limit for blood effects."
        },
        {
          "name": "multi_hit_blood_count?",
          "type": "integer",
          "doc": "Integer `1..5` (`SkinnedDecal::MultiHitBloodCount` `6281`, native default `3`)."
        },
        {
          "name": "weapon_blood_lifetime_scale?",
          "type": "number",
          "doc": "Finite `0.5..10.0` (blade blood stain and drip duration multiplier)."
        },
        {
          "name": "weapon_blood_opacity_scale?",
          "type": "number",
          "doc": "Finite `0.5..3.0` (blade blood stain opacity multiplier)."
        },
        {
          "name": "player_attacker_spatter?",
          "type": "boolean",
          "doc": "Project melee hit blood onto Kliff's body/armor via `AddSkinnedDecal` (`6280`)."
        },
        {
          "name": "player_spatter_intensity?",
          "type": "number",
          "doc": "Finite `0.2..3.0` (size and opacity scale for attacker blood spatter on Kliff)."
        },
        {
          "name": "player_blood_duration_sec?",
          "type": "number",
          "doc": "Finite `15.0..300.0` (fade duration in seconds for Kliff attacker blood spatter)."
        },
        {
          "name": "spawn_hit_blood_pools?",
          "type": "boolean",
          "doc": "Spawn dedicated raycast floor and wall blood decals on melee hits (`BloodVfxPool`)."
        },
        {
          "name": "corpse_bleed_pools?",
          "type": "boolean",
          "doc": "Spawn slowly expanding blood pools beneath settled dead NPC pelvises."
        },
        {
          "name": "arterial_spray_bursts?",
          "type": "boolean",
          "doc": "Spawn directional arterial droplet sprays on melee hits and kills."
        },
        {
          "name": "bloody_footprints?",
          "type": "boolean",
          "doc": "Leave fading bloody footprints when Kliff walks through fresh blood pools."
        },
        {
          "name": "max_spawned_blood_pools?",
          "type": "integer",
          "doc": "Integer `32..256` (dedicated `BloodVfxPool` FIFO ring buffer capacity, default `128`)."
        },
        {
          "name": "spawned_blood_scale?",
          "type": "number",
          "doc": "Finite `0.15..2.5` (size multiplier for `BloodVfxPool` hit splatters, corpse pools, and sprays, default `1.0`)."
        },
        {
          "name": "player_only?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "npc_only?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "wash_off_enabled?",
          "type": "boolean",
          "doc": "Fails closed when swim wash-off state is unavailable on this build."
        }
      ]
    },
    "BsxDestructionSettings": {
      "base": "",
      "doc": "Lua API 9+, active Havok debris and destruction settings.",
      "fields": [
        {
          "name": "persistent",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "full_physics_debris",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "lifetime_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "max_pieces",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "debris_fade_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "distance_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "fragility",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "easy_shatter",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "contact_break_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "debris_scatter_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "debris_gravity_factor",
          "type": "number",
          "doc": ""
        },
        {
          "name": "debris_linear_damping",
          "type": "number",
          "doc": ""
        },
        {
          "name": "debris_angular_damping",
          "type": "number",
          "doc": ""
        },
        {
          "name": "debris_mass",
          "type": "number",
          "doc": ""
        },
        {
          "name": "debris_bodies_tuned",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "world_gravity_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "breakable_checks_boosted",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "breaks_triggered",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "contact_breaks_triggered",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "destruction_damage_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "one_hit_destroy",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "chain_reaction_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "debris_no_cull",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "debris_restitution",
          "type": "number",
          "doc": ""
        },
        {
          "name": "debris_friction",
          "type": "number",
          "doc": ""
        },
        {
          "name": "debris_max_linear_speed",
          "type": "number",
          "doc": ""
        },
        {
          "name": "debris_max_angular_speed",
          "type": "number",
          "doc": ""
        },
        {
          "name": "debris_density",
          "type": "number",
          "doc": ""
        },
        {
          "name": "air_density",
          "type": "number",
          "doc": ""
        },
        {
          "name": "attack_impulses_boosted",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "radial_breaks_triggered",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "unlock_disabled_destructibles",
          "type": "integer",
          "doc": "`0` = off, `1` = safe_world_props, `2` = all_fractured_sandbox."
        },
        {
          "name": "disabled_destructibles_unlocked",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxDestructionOpts": {
      "base": "",
      "doc": "Lua API 9+, options for `game.physics.set_destruction(options)`.",
      "fields": [
        {
          "name": "persistent?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "full_physics_debris?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "lifetime_scale?",
          "type": "number",
          "doc": "Finite `0.05..100.0`."
        },
        {
          "name": "max_pieces?",
          "type": "integer",
          "doc": "Integer `100..10000000`."
        },
        {
          "name": "debris_fade_scale?",
          "type": "number",
          "doc": "Finite `0.05..100.0`."
        },
        {
          "name": "distance_scale?",
          "type": "number",
          "doc": "Finite `0.1..20.0`."
        },
        {
          "name": "fragility?",
          "type": "integer",
          "doc": "Integer `0..10` (boost reducing required break level on breakable objects)."
        },
        {
          "name": "easy_shatter?",
          "type": "boolean",
          "doc": "Lower all breakable objects to minimum required break level 1."
        },
        {
          "name": "contact_break_scale?",
          "type": "number",
          "doc": "Finite `0.05..20.0` (contact/impact breaking sensitivity)."
        },
        {
          "name": "debris_scatter_scale?",
          "type": "number",
          "doc": "Finite `0.0..10.0` (debris launch speed multiplier on break)."
        },
        {
          "name": "debris_gravity_factor?",
          "type": "number",
          "doc": "Finite `-5.0..10.0` per-debris Havok body gravity factor (`1.0` = native)."
        },
        {
          "name": "debris_linear_damping?",
          "type": "number",
          "doc": "Finite `-1.0..50.0` per-debris Havok linear damping (`< 0` = native)."
        },
        {
          "name": "debris_angular_damping?",
          "type": "number",
          "doc": "Finite `-1.0..50.0` per-debris Havok angular damping (`< 0` = native)."
        },
        {
          "name": "debris_mass?",
          "type": "number",
          "doc": "Per-debris Havok mass override in kg (`-1.0` = native, or `0.5..500.0`)."
        },
        {
          "name": "world_gravity_scale?",
          "type": "number",
          "doc": "Finite `0.0..5.0` (multiplies live Havok world gravity Y `-9.81`)."
        },
        {
          "name": "destruction_damage_scale?",
          "type": "number",
          "doc": "Finite `0.1..100.0` (scales prop durability damage and gimmick hit count)."
        },
        {
          "name": "one_hit_destroy?",
          "type": "boolean",
          "doc": "Break breakable props and gimmicks in one hit while preserving static 0xB geometry."
        },
        {
          "name": "chain_reaction_scale?",
          "type": "number",
          "doc": "Finite `0.1..20.0` (lowers debris/collapse fracture thresholds for chain reactions)."
        },
        {
          "name": "debris_no_cull?",
          "type": "boolean",
          "doc": "Disable small-debris probabilistic culling (`ID 6021 + 0x38 = 1`)."
        },
        {
          "name": "debris_restitution?",
          "type": "number",
          "doc": "Per-debris bounciness (`-1.0` = native, or `0.0..0.98`)."
        },
        {
          "name": "debris_friction?",
          "type": "number",
          "doc": "Per-debris friction (`-1.0` = native, or `0.0..4.0`)."
        },
        {
          "name": "debris_max_linear_speed?",
          "type": "number",
          "doc": "Per-debris max linear speed m/s (`-1.0` = native, or `1.0..500.0`)."
        },
        {
          "name": "debris_max_angular_speed?",
          "type": "number",
          "doc": "Per-debris max angular speed rad/s (`-1.0` = native, or `1.0..500.0`)."
        },
        {
          "name": "debris_density?",
          "type": "number",
          "doc": "Per-debris Havok density (`-1.0` = native, or `0.01..100.0`)."
        },
        {
          "name": "unlock_disabled_destructibles?",
          "type": "integer|string",
          "doc": "Unlock `level == 0xB` objects with verified loaded fracture geometry: `0`/`'off'`, `1`/`'safe_world_props'`, or `2`/`'all_fractured_sandbox'`."
        },
        {
          "name": "air_density?",
          "type": "number",
          "doc": "World Havok air drag density (`-1.0` = native, or `0.0..20.0`)."
        }
      ]
    },
    "BsxRagdollState": {
      "base": "",
      "doc": "Lua API 9+, observed native ragdoll preset availability and history.",
      "fields": [
        {
          "name": "available",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "last_preset",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "observed_presets",
          "type": "integer[]",
          "doc": ""
        }
      ]
    },
    "BsxRagdollTuning": {
      "base": "",
      "doc": "Lua API 9+, active ragdoll impulse, momentum, transition, free-fall, motor stiffness, and corpse GC settings.",
      "fields": [
        {
          "name": "available",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "impulse_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "horizontal_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "upward_lift",
          "type": "number",
          "doc": ""
        },
        {
          "name": "velocity_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "transition_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "corpse_lifetime_sec",
          "type": "number",
          "doc": ""
        },
        {
          "name": "max_dead_bodies",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "instant_free_fall",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "motor_stiffness",
          "type": "number",
          "doc": ""
        },
        {
          "name": "never_freeze",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "unclamp_speed",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "death_launch_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "gravity_factor",
          "type": "number",
          "doc": ""
        },
        {
          "name": "linear_damping",
          "type": "number",
          "doc": ""
        },
        {
          "name": "angular_damping",
          "type": "number",
          "doc": ""
        },
        {
          "name": "physics_world_ready",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "impulses_applied",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "observed_impulses",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "observed_ragdolls",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "frame0_death_ragdoll",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "no_kill_animations",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "bypass_fatal_bleedout",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "suppress_kill_slowmo",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "suppress_finisher_camera",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "hit_flinch_enabled",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "hit_flinch_preset",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "hit_flinch_duration",
          "type": "number",
          "doc": ""
        },
        {
          "name": "hit_flinch_stiffness",
          "type": "number",
          "doc": ""
        },
        {
          "name": "hit_flinch_impulse",
          "type": "number",
          "doc": ""
        },
        {
          "name": "hit_flinch_cooldown",
          "type": "number",
          "doc": ""
        },
        {
          "name": "heavy_hit_trips",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "heavy_hit_min_damage",
          "type": "number",
          "doc": ""
        },
        {
          "name": "heavy_hit_chance",
          "type": "number",
          "doc": ""
        },
        {
          "name": "heavy_hit_cooldown",
          "type": "number",
          "doc": ""
        },
        {
          "name": "heavy_hit_impulse",
          "type": "number",
          "doc": ""
        },
        {
          "name": "sprint_bump_trips",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "sprint_bump_target",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "sprint_bump_min_speed",
          "type": "number",
          "doc": ""
        },
        {
          "name": "sprint_bump_cooldown",
          "type": "number",
          "doc": ""
        },
        {
          "name": "sprint_bump_impulse",
          "type": "number",
          "doc": ""
        },
        {
          "name": "frame0_deaths_triggered",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "fatal_bypasses",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "slowmo_suppressed",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "camera_cuts_suppressed",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "hit_flinches_triggered",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "living_falls_triggered",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "corpses_protected",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "kill_anims_blocked",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "reduce_hit_reactions",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "hit_reactions_reduced",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "hit_reaction_duration_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "hit_pushback_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "disable_finisher_grabs",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "finisher_hp_threshold",
          "type": "number",
          "doc": ""
        },
        {
          "name": "player_hitstop_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "npc_hitstop_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "player_attack_anim_speed",
          "type": "number",
          "doc": ""
        },
        {
          "name": "player_recovery_speed",
          "type": "number",
          "doc": ""
        },
        {
          "name": "npc_hit_reaction_speed",
          "type": "number",
          "doc": ""
        },
        {
          "name": "attack_cancel_window_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "suppress_combat_camera_lock",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "suppress_forced_attack_rotation",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "motor_tau_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "motor_damping_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "motor_max_force_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "hierarchy_gain_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "impulse_mode",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "directional_falloff",
          "type": "number",
          "doc": ""
        },
        {
          "name": "point_falloff",
          "type": "number",
          "doc": ""
        },
        {
          "name": "corpse_piling",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "debris_hits_ragdolls",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "debris_hits_npcs",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "corpses_hit_npcs",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "bowling_trip_threshold",
          "type": "number",
          "doc": ""
        },
        {
          "name": "bodies_blasted",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "bowling_trips_triggered",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "bone_impulses_applied",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "server_reactions_stripped",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "reaction_anims_blocked",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "finisher_grabs_blocked",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "hitstops_scaled",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "camera_locks_suppressed",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "forced_rotations_suppressed",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxRagdollTuningOpts": {
      "base": "",
      "doc": "Lua API 9+, options for `game.physics.set_ragdoll_tuning(options)`.",
      "fields": [
        {
          "name": "impulse_scale?",
          "type": "number",
          "doc": "Finite `0.0..10.0`."
        },
        {
          "name": "horizontal_scale?",
          "type": "number",
          "doc": "Finite `0.0..10.0`."
        },
        {
          "name": "upward_lift?",
          "type": "number",
          "doc": "Finite `-20.0..25.0`."
        },
        {
          "name": "velocity_scale?",
          "type": "number",
          "doc": "Finite `0.0..5.0`."
        },
        {
          "name": "transition_scale?",
          "type": "number",
          "doc": "Finite `0.1..5.0`."
        },
        {
          "name": "corpse_lifetime_sec?",
          "type": "number",
          "doc": "Finite `1.0..3600.0`."
        },
        {
          "name": "max_dead_bodies?",
          "type": "integer",
          "doc": "Integer `5..500`."
        },
        {
          "name": "instant_free_fall?",
          "type": "boolean",
          "doc": "Force instant free-fall on death/ragdoll (`true` skips keyframed blend delay)."
        },
        {
          "name": "motor_stiffness?",
          "type": "number",
          "doc": "Ragdoll motor stiffness multiplier `0.0..1.0` (`0.0` = limp, `1.0` = native)."
        },
        {
          "name": "never_freeze?",
          "type": "boolean",
          "doc": "Disable velocity stabilizer and sleep/freeze timers on active ragdolls."
        },
        {
          "name": "unclamp_speed?",
          "type": "boolean",
          "doc": "Lift linear and angular speed clamps on active ragdolls."
        },
        {
          "name": "death_launch_scale?",
          "type": "number",
          "doc": "Finite `0.0..50.0` multiplier on death hit-direction launch speed."
        },
        {
          "name": "gravity_factor?",
          "type": "number",
          "doc": "Finite `-5.0..10.0` per-ragdoll Havok body gravity factor."
        },
        {
          "name": "linear_damping?",
          "type": "number",
          "doc": "Finite `-1.0..50.0` per-ragdoll Havok linear damping (`< 0` keeps native)."
        },
        {
          "name": "angular_damping?",
          "type": "number",
          "doc": "Finite `-1.0..50.0` per-ragdoll Havok angular damping (`< 0` keeps native)."
        },
        {
          "name": "frame0_death_ragdoll?",
          "type": "boolean",
          "doc": "Switch non-player NPC deaths directly to `\"die\"` ragdoll on frame 0 (default `false`)."
        },
        {
          "name": "no_kill_animations?",
          "type": "boolean",
          "doc": "Lock dead non-player NPCs into pure dynamic ragdoll and block death ActionChart animations/motors (default `false`)."
        },
        {
          "name": "bypass_fatal_bleedout?",
          "type": "boolean",
          "doc": "Skip non-boss NPC Fatal bleed-out knee state and die cleanly (default `false`)."
        },
        {
          "name": "suppress_kill_slowmo?",
          "type": "integer|'off'|'kills_only'|'all_combat'",
          "doc": "Suppress hitstop slow-mo frame events (`0`/`\"off\"`, `1`/`\"kills_only\"`, `2`/`\"all_combat\"`)."
        },
        {
          "name": "suppress_finisher_camera?",
          "type": "integer|'off'|'kills_only'|'all_combat'",
          "doc": "Suppress ActionChart finisher camera cuts (`0`/`\"off\"`, `1`/`\"kills_only\"`, `2`/`\"all_combat\"`)."
        },
        {
          "name": "reduce_hit_reactions?",
          "type": "integer|'off'|'reduce_pushback'|'suppress_all'|'full_strip'|'full_server_and_anim_strip'",
          "doc": "Mask canned hit reactions on living NPCs (`0`..`3`)."
        },
        {
          "name": "hit_flinch_enabled?",
          "type": "boolean",
          "doc": "Apply brief partial active-ragdoll flinches on non-lethal NPC hits (default `false`)."
        },
        {
          "name": "hit_flinch_preset?",
          "type": "integer|'keyframed_no_bodies'|'keyframed'|'pulse'|'spring'|'dynamic'|'die'|'freezing'|'upper_additive_pulse'|'upper_body_spring'|'lower_body_spring'|'limbs_spring'|'hold_pelvis_spring'|'hold_limbs_spring'|'hold_hands_spring'|'hold_left_hand_spring'|'hold_right_hand_spring'|'hold_rope_grip_dynamic'",
          "doc": "`PARagdollState` `0..16` (default `7` / `'upper_additive_pulse'`)."
        },
        {
          "name": "hit_flinch_duration?",
          "type": "number",
          "doc": "Flinch auto-recovery seconds `0.05..3.0` (default `0.28`)."
        },
        {
          "name": "hit_flinch_stiffness?",
          "type": "number",
          "doc": "Active-flinch motor stiffness `0.0..1.0` (default `0.45`)."
        },
        {
          "name": "hit_flinch_impulse?",
          "type": "number",
          "doc": "Directional hit-flinch impulse `0.0..25.0` (default `2.5`)."
        },
        {
          "name": "hit_flinch_cooldown?",
          "type": "number",
          "doc": "Per-actor flinch cooldown seconds `0.05..10.0` (default `0.35`)."
        },
        {
          "name": "heavy_hit_trips?",
          "type": "boolean",
          "doc": "Trigger living `ProcessFall` tumbles on high-damage non-lethal NPC hits (default `false`)."
        },
        {
          "name": "heavy_hit_min_damage?",
          "type": "number",
          "doc": "Minimum HP delta `1.0..100000.0` to roll a heavy-hit trip (default `120.0`)."
        },
        {
          "name": "heavy_hit_chance?",
          "type": "number",
          "doc": "Heavy-hit trip probability `0.0..1.0` (default `0.35`)."
        },
        {
          "name": "heavy_hit_cooldown?",
          "type": "number",
          "doc": "Per-actor heavy-hit trip cooldown seconds `0.2..30.0` (default `3.0`)."
        },
        {
          "name": "heavy_hit_impulse?",
          "type": "number",
          "doc": "Directional impulse added on heavy-hit trip `0.0..30.0` (default `4.5`)."
        },
        {
          "name": "sprint_bump_trips?",
          "type": "boolean",
          "doc": "Trigger living `ProcessFall` trips when player sprints into NPCs (default `false`)."
        },
        {
          "name": "sprint_bump_target?",
          "type": "integer|'enemies_only'|'all_npcs'",
          "doc": "Sprint-bump target filter (`0`/`\"enemies_only\"`, `1`/`\"all_npcs\"`)."
        },
        {
          "name": "sprint_bump_min_speed?",
          "type": "number",
          "doc": "Minimum horizontal player speed m/s `1.0..30.0` (default `5.2`)."
        },
        {
          "name": "sprint_bump_cooldown?",
          "type": "number",
          "doc": "Per-actor sprint-bump cooldown seconds `0.2..30.0` (default `3.0`)."
        },
        {
          "name": "sprint_bump_impulse?",
          "type": "number",
          "doc": "Directional push impulse added on sprint-bump trip `0.0..30.0` (default `5.0`)."
        },
        {
          "name": "hit_reaction_duration_scale?",
          "type": "number",
          "doc": "Finite `0.0..1.0` scale on NPC DamagedActionRestriction duration (default `1.0`)."
        },
        {
          "name": "hit_pushback_scale?",
          "type": "number",
          "doc": "Finite `0.0..2.0` scale on scripted CharCtrlSub48 hit pushback slide (default `1.0`)."
        },
        {
          "name": "disable_finisher_grabs?",
          "type": "integer|'off'|'fatal_groggy'|'lethal_assassination'",
          "doc": "Disable finisher grabs while preserving combat wrestling (`0`..`2`)."
        },
        {
          "name": "finisher_hp_threshold?",
          "type": "number",
          "doc": "Finite `0.0..0.5` target HP ratio cutoff for mode 2 finisher suppression (default `0.25`)."
        },
        {
          "name": "player_hitstop_scale?",
          "type": "number",
          "doc": "Finite `0.0..2.0` per-actor hitstop scale for player (default `1.0`)."
        },
        {
          "name": "npc_hitstop_scale?",
          "type": "number",
          "doc": "Finite `0.0..2.0` per-actor hitstop scale for NPCs (default `1.0`)."
        },
        {
          "name": "player_attack_anim_speed?",
          "type": "number",
          "doc": "Finite `0.5..3.0` synchronized client+server player attack anim speed (default `1.0`)."
        },
        {
          "name": "player_recovery_speed?",
          "type": "number",
          "doc": "Finite `1.0..3.0` player recovery/cancel tail anim speed (default `1.0`)."
        },
        {
          "name": "npc_hit_reaction_speed?",
          "type": "number",
          "doc": "Finite `1.0..4.0` NPC hit-reaction anim speed (default `1.0`)."
        },
        {
          "name": "attack_cancel_window_scale?",
          "type": "number",
          "doc": "Finite `0.0..1.0` attack cancel window scale (`1.0` = vanilla, `0.0` = up to 50% earlier cancel)."
        },
        {
          "name": "suppress_combat_camera_lock?",
          "type": "boolean",
          "doc": "Suppress lock-on/camera-rotate/input-block FrameEvents during combat (default `false`)."
        },
        {
          "name": "suppress_forced_attack_rotation?",
          "type": "boolean",
          "doc": "Suppress forced player attack auto-rotate FrameEvent in combat (default `false`)."
        },
        {
          "name": "motor_tau_scale?",
          "type": "number",
          "doc": "Finite `0.0..5.0` active ragdoll joint motor tau scale (default `1.0`)."
        },
        {
          "name": "motor_damping_scale?",
          "type": "number",
          "doc": "Finite `0.0..5.0` active ragdoll joint motor damping scale (default `1.0`)."
        },
        {
          "name": "motor_max_force_scale?",
          "type": "number",
          "doc": "Finite `0.0..5.0` active ragdoll joint motor max-force scale (default `1.0`)."
        },
        {
          "name": "hierarchy_gain_scale?",
          "type": "number",
          "doc": "Finite `0.0..5.0` active ragdoll keyframe hierarchy gain scale (default `1.0`)."
        },
        {
          "name": "impulse_mode?",
          "type": "integer|'directional'|'limb_whip'|'spinless'",
          "doc": "Ragdoll hit impulse mode (`0`..`2`)."
        },
        {
          "name": "directional_falloff?",
          "type": "number",
          "doc": "Directional bone-tree impulse falloff (`-1.0` = native, or `0.0..1.0`)."
        },
        {
          "name": "point_falloff?",
          "type": "number",
          "doc": "Localized point bone-tree impulse falloff (`-1.0` = native, or `0.0..1.0`)."
        },
        {
          "name": "corpse_piling?",
          "type": "boolean",
          "doc": "Enable ragdoll-vs-ragdoll collision layer bits so corpses stack (default `false`)."
        },
        {
          "name": "debris_hits_ragdolls?",
          "type": "boolean",
          "doc": "Enable debris-vs-ragdoll collision layer bits (default `false`)."
        },
        {
          "name": "debris_hits_npcs?",
          "type": "boolean",
          "doc": "Enable debris-vs-NPC collision layer bits (default `false`)."
        },
        {
          "name": "corpses_hit_npcs?",
          "type": "boolean",
          "doc": "Enable corpse-vs-NPC collision layer bits (default `false`)."
        },
        {
          "name": "bowling_trip_threshold?",
          "type": "number",
          "doc": "Finite `0.0..30.0` m/s impact speed threshold for human-bowling trips (`0.0` = off)."
        }
      ]
    },
    "BsxBlastBodiesOpts": {
      "base": "",
      "doc": "Lua API 9+, options for `game.physics.blast_bodies(...)`.",
      "fields": [
        {
          "name": "upward?",
          "type": "number",
          "doc": "Optional upward component ratio (default `0.35`)."
        },
        {
          "name": "max_vel?",
          "type": "number",
          "doc": "Optional speed clamp m/s (default `45.0`)."
        },
        {
          "name": "affect_debris?",
          "type": "boolean",
          "doc": "Include dynamic debris/prop bodies (default `true`)."
        },
        {
          "name": "affect_ragdolls?",
          "type": "boolean",
          "doc": "Include dynamic ragdoll bodies (default `true`)."
        }
      ]
    },
    "BsxVortexStepOpts": {
      "base": "",
      "doc": "Lua API 9+, options for `game.physics.vortex_step(...)`.",
      "fields": [
        {
          "name": "max_vel?",
          "type": "number",
          "doc": "Optional speed clamp m/s (default `40.0`)."
        }
      ]
    },
    "BsxBoneImpulseOpts": {
      "base": "",
      "doc": "Lua API 9+, options for `game.physics.apply_bone_impulse(...)`.",
      "fields": [
        {
          "name": "spinless?",
          "type": "boolean",
          "doc": "When `true`, suppresses rotational whip torque (default `false`)."
        }
      ]
    },
    "BsxLivingFallOpts": {
      "base": "",
      "doc": "Lua API 9+, options for `game.physics.trigger_fall(actor_key, options)`.",
      "fields": [
        {
          "name": "ix?",
          "type": "number",
          "doc": "Finite X impulse (`-5000.0..5000.0`)."
        },
        {
          "name": "iy?",
          "type": "number",
          "doc": "Finite Y impulse (`-5000.0..5000.0`)."
        },
        {
          "name": "iz?",
          "type": "number",
          "doc": "Finite Z impulse (`-5000.0..5000.0`)."
        },
        {
          "name": "cliff_fall?",
          "type": "boolean",
          "doc": "When `true`, triggers `CommonCliffFall` (flat-ground tumble + stand-up); default `true`. Set `false` for `CommonFalling`."
        }
      ]
    },
    "BsxPhotoAvailability": {
      "base": "",
      "doc": "Lua API 9+, feature readiness flags for Photo Studio native subsystems.",
      "fields": [
        {
          "name": "server_commands",
          "type": "boolean",
          "doc": "Whether [Lua] ServerCommands is enabled. Changes approval is separate."
        },
        {
          "name": "poses",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "expressions",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "look_at",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "transform",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "idle_props",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "bones",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "cloth",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "world_speed",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "lights",
          "type": "boolean",
          "doc": ""
        }
      ]
    },
    "BsxPhotoStatus": {
      "base": "",
      "doc": "Lua API 9+, live Photo Studio runtime state snapshot.",
      "fields": [
        {
          "name": "pose_active",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "pose_paused",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "pose_speed",
          "type": "number",
          "doc": ""
        },
        {
          "name": "pose_time_sec",
          "type": "number",
          "doc": ""
        },
        {
          "name": "pose_duration_sec",
          "type": "number",
          "doc": ""
        },
        {
          "name": "scrub_norm",
          "type": "number",
          "doc": ""
        },
        {
          "name": "clip_path",
          "type": "string",
          "doc": ""
        },
        {
          "name": "clip_status",
          "type": "string",
          "doc": ""
        },
        {
          "name": "clip_error",
          "type": "string",
          "doc": ""
        },
        {
          "name": "expression_idx",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "look_at_mode",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "look_at_strength",
          "type": "number",
          "doc": ""
        },
        {
          "name": "hide_idle_props",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "yaw_deg",
          "type": "number",
          "doc": ""
        },
        {
          "name": "offset_x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "offset_z",
          "type": "number",
          "doc": ""
        },
        {
          "name": "world_frozen",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "world_speed",
          "type": "number",
          "doc": ""
        },
        {
          "name": "cloth_freeze",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "cloth_wind_override",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "cloth_wind_dir_deg",
          "type": "number",
          "doc": ""
        },
        {
          "name": "cloth_wind_speed",
          "type": "number",
          "doc": ""
        },
        {
          "name": "cloth_wind_lift",
          "type": "number",
          "doc": ""
        },
        {
          "name": "cloth_gravity_override",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "cloth_gravity_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "gizmo_active",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "anatomical_limits",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "selected_bone",
          "type": "integer",
          "doc": "Active 1-based bone slot (`1..19`)."
        },
        {
          "name": "lantern_suppressed",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "light_enabled",
          "type": "boolean[]",
          "doc": "3-element array `[1..3]`."
        }
      ]
    },
    "BsxPhotoBones": {
      "base": "",
      "doc": "Lua API 9+, world-space bone positions and selected basis vectors from `CharacterScene::LocalToModel`.",
      "fields": [
        {
          "name": "valid",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "resolved_count",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "selected_slot",
          "type": "integer",
          "doc": "Active 1-based bone slot (`1..19`)."
        },
        {
          "name": "seq",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "positions",
          "type": "BsxVec3[]",
          "doc": "19-element array `[1..19]` of bone world positions."
        },
        {
          "name": "sel_x",
          "type": "BsxVec3",
          "doc": ""
        },
        {
          "name": "sel_y",
          "type": "BsxVec3",
          "doc": ""
        },
        {
          "name": "sel_z",
          "type": "BsxVec3",
          "doc": ""
        }
      ]
    },
    "BsxPhotoPoseOpts": {
      "base": "",
      "doc": "Lua API 9+, options for `game.photo.play_pose(...)`.",
      "fields": [
        {
          "name": "clip_path?",
          "type": "string",
          "doc": "Required when passing an options table directly."
        },
        {
          "name": "speed?",
          "type": "number",
          "doc": "Playback multiplier (`0.0..2.0`)."
        },
        {
          "name": "paused?",
          "type": "boolean",
          "doc": "When `true`, starts paused at frame 0."
        }
      ]
    },
    "BsxPhotoPoseControlOpts": {
      "base": "",
      "doc": "Lua API 9+, options for `game.photo.set_pose_control(opts)`.",
      "fields": [
        {
          "name": "paused?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "speed?",
          "type": "number",
          "doc": "Playback multiplier (`0.0..2.0`)."
        },
        {
          "name": "scrub?",
          "type": "number",
          "doc": "Normalized timeline position (`0.0..1.0`)."
        }
      ]
    },
    "BsxPhotoTransformOpts": {
      "base": "",
      "doc": "Lua API 9+, options for `game.photo.set_character_transform(opts)`.",
      "fields": [
        {
          "name": "yaw?",
          "type": "number",
          "doc": "Character facing yaw in degrees (`-180.0..180.0`)."
        },
        {
          "name": "offset_x?",
          "type": "number",
          "doc": "Local right offset in meters (`-4.0..4.0`)."
        },
        {
          "name": "offset_z?",
          "type": "number",
          "doc": "Local forward offset in meters (`-4.0..4.0`)."
        },
        {
          "name": "reset?",
          "type": "boolean",
          "doc": "When `true`, reverts yaw and XZ offsets."
        }
      ]
    },
    "BsxPhotoIdlePropsOpts": {
      "base": "",
      "doc": "Lua API 9+, options for `game.photo.set_idle_props(opts)`.",
      "fields": [
        {
          "name": "hide?",
          "type": "boolean",
          "doc": "Suppress idle attachment props on the controlled player."
        },
        {
          "name": "clear_now?",
          "type": "boolean",
          "doc": "Detach active idle props immediately."
        }
      ]
    },
    "BsxPhotoBoneGizmoOpts": {
      "base": "",
      "doc": "Lua API 9+, options for `game.photo.set_bone_gizmo(opts)`.",
      "fields": [
        {
          "name": "visible?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "selected_bone?",
          "type": "integer",
          "doc": "1-based bone slot (`1..19`)."
        },
        {
          "name": "anatomical_limits?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "bone?",
          "type": "integer",
          "doc": "Single-bone 1-based slot (`1..19`) paired with `pitch`/`yaw`/`roll`."
        },
        {
          "name": "pitch?",
          "type": "number",
          "doc": "Degrees (`-180.0..180.0`)."
        },
        {
          "name": "yaw?",
          "type": "number",
          "doc": "Degrees (`-180.0..180.0`)."
        },
        {
          "name": "roll?",
          "type": "number",
          "doc": "Degrees (`-180.0..180.0`)."
        },
        {
          "name": "bones?",
          "type": "number[][]",
          "doc": "Sparse or 19-entry map `{[1..19] = {pitch, yaw, roll}}`."
        },
        {
          "name": "root_x?",
          "type": "number",
          "doc": "Root X offset in meters (`-1.5..1.5`)."
        },
        {
          "name": "root_y?",
          "type": "number",
          "doc": "Root Y offset in meters (`-1.5..1.5`)."
        },
        {
          "name": "root_z?",
          "type": "number",
          "doc": "Root Z offset in meters (`-1.5..1.5`)."
        }
      ]
    },
    "BsxPhotoClothOpts": {
      "base": "",
      "doc": "Lua API 9+, options for `game.photo.set_cloth(opts)`.",
      "fields": [
        {
          "name": "freeze?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "wind_override?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "wind_dir_deg?",
          "type": "number",
          "doc": "Degrees (`-360.0..360.0`)."
        },
        {
          "name": "wind_speed?",
          "type": "number",
          "doc": "Speed (`0.0..50.0`)."
        },
        {
          "name": "wind_lift?",
          "type": "number",
          "doc": "Upward lift (`-20.0..20.0`)."
        },
        {
          "name": "gravity_override?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "gravity_scale?",
          "type": "number",
          "doc": "Multiplier (`-5.0..5.0`)."
        },
        {
          "name": "reset_cloth?",
          "type": "boolean",
          "doc": "Pulse cloth simulation reset frames."
        }
      ]
    },
    "BsxPhotoWorldSpeedOpts": {
      "base": "",
      "doc": "Lua API 9+, options for `game.photo.set_world_speed(opts)`.",
      "fields": [
        {
          "name": "active?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "speed?",
          "type": "number",
          "doc": "Local time scale multiplier (`0.0..3.0`)."
        },
        {
          "name": "frozen?",
          "type": "boolean",
          "doc": ""
        }
      ]
    },
    "BsxPhotoLightOpts": {
      "base": "",
      "doc": "Lua API 9+, options for `game.photo.set_light(slot, opts)`.",
      "fields": [
        {
          "name": "enabled?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "kind?",
          "type": "integer",
          "doc": "Emitter kind (`0..4`: 0 point, 1 rect, 2 disk, 3 tube, 4 sphere)."
        },
        {
          "name": "pos?",
          "type": "BsxVec3|number[]",
          "doc": "World position `{x, y, z}` or `{1, 2, 3}`."
        },
        {
          "name": "r?",
          "type": "integer",
          "doc": "Red channel (`0..255`)."
        },
        {
          "name": "g?",
          "type": "integer",
          "doc": "Green channel (`0..255`)."
        },
        {
          "name": "b?",
          "type": "integer",
          "doc": "Blue channel (`0..255`)."
        },
        {
          "name": "intensity?",
          "type": "number",
          "doc": "Luminous intensity (`0.0..150.0`)."
        },
        {
          "name": "range?",
          "type": "number",
          "doc": "Attenuation range in meters (`0.5..50.0`)."
        },
        {
          "name": "softness?",
          "type": "number",
          "doc": "Softness factor (`0.01..3.0`)."
        },
        {
          "name": "width?",
          "type": "number",
          "doc": "Area emitter width (`0.05..6.0`)."
        },
        {
          "name": "height?",
          "type": "number",
          "doc": "Area emitter height (`0.10..6.0`)."
        },
        {
          "name": "yaw?",
          "type": "number",
          "doc": "Aim yaw in degrees (`-180.0..180.0`)."
        },
        {
          "name": "pitch?",
          "type": "number",
          "doc": "Aim pitch in degrees (`-89.0..89.0`)."
        },
        {
          "name": "yaw_deg?",
          "type": "number",
          "doc": "Alias for `yaw`."
        },
        {
          "name": "pitch_deg?",
          "type": "number",
          "doc": "Alias for `pitch`."
        },
        {
          "name": "two_side?",
          "type": "boolean",
          "doc": "Double-sided area emission."
        }
      ]
    },
    "BsxGame": {
      "base": "",
      "doc": "Lua API 2+; helpers need the IDs documented in bsx/lua/README.md.",
      "fields": [
        {
          "name": "equipment",
          "type": "BsxEquipment",
          "doc": "API 2 function; API 3 callable table with optional equip/unequip."
        },
        {
          "name": "stats",
          "type": "BsxStats",
          "doc": "API 2 function; API 3 callable table with read and optional add/add_actor."
        },
        {
          "name": "weather",
          "type": "BsxWeather",
          "doc": "Lua API 3 callable table with optional changes methods."
        },
        {
          "name": "inventory",
          "type": "BsxInventory",
          "doc": "Lua API 3."
        },
        {
          "name": "world",
          "type": "BsxWorld",
          "doc": "Lua API 3+, approved changes script only; requires ServerCommands=1."
        },
        {
          "name": "gameplay",
          "type": "BsxGameplay",
          "doc": "Lua API 4+, host-owned safe modifiers (write methods require approved changes + ServerCommands=1)."
        },
        {
          "name": "movement",
          "type": "BsxMovement",
          "doc": "Lua API 4+, host-owned Free Fly, movement speed, and jump scale modifiers."
        },
        {
          "name": "camera",
          "type": "BsxCamera",
          "doc": "Lua API 4+, host-owned camera pose, roll, Free Cam, DOF, FOV, and API 9+ rig/turn modifiers."
        },
        {
          "name": "appearance",
          "type": "BsxAppearance",
          "doc": "Lua API 4+, player part visibility overrides and customization observer."
        },
        {
          "name": "ui",
          "type": "BsxUiGame",
          "doc": "Lua API 4+, observed named UI panels, Quick Menu opener, and API 9+ HUD/letterbox controls."
        },
        {
          "name": "hooks",
          "type": "BsxGameHooks",
          "doc": "Lua API 4+, composable priority-ordered gameplay modifier hooks."
        },
        {
          "name": "tweaks",
          "type": "BsxGameTweaks",
          "doc": "Lua API 4+, reversible runtime ItemInfo/StoreInfo/BuffInfo/CraftToolInfo/RecipeInfo definition overrides."
        },
        {
          "name": "input",
          "type": "BsxGameInput",
          "doc": "Lua API 5+, input block observer, capture gate, and API 9+ gamepad camera tuning."
        },
        {
          "name": "items",
          "type": "BsxItems",
          "doc": "Lua API 3+ (`search` is Lua API 4+; `info` is Lua API 6+)."
        },
        {
          "name": "categories",
          "type": "BsxCategories",
          "doc": "Lua API 4+."
        },
        {
          "name": "characters",
          "type": "BsxCharacters",
          "doc": "Lua API 6+."
        },
        {
          "name": "skills",
          "type": "BsxSkills",
          "doc": "Lua API 6+."
        },
        {
          "name": "buffs",
          "type": "BsxBuffs",
          "doc": "Lua API 6+."
        },
        {
          "name": "quests",
          "type": "BsxQuests",
          "doc": "Lua API 6+."
        },
        {
          "name": "stores",
          "type": "BsxStores",
          "doc": "Lua API 6+."
        },
        {
          "name": "craft_tools",
          "type": "BsxCraftTools",
          "doc": "Lua API 6+."
        },
        {
          "name": "recipes",
          "type": "BsxRecipes",
          "doc": "Lua API 7+."
        },
        {
          "name": "factions",
          "type": "BsxFactions",
          "doc": "Lua API 6+."
        },
        {
          "name": "fishing",
          "type": "BsxFishing",
          "doc": "Lua API 7+."
        },
        {
          "name": "pets",
          "type": "BsxPets",
          "doc": "Lua API 7+."
        },
        {
          "name": "mounts",
          "type": "BsxMounts",
          "doc": "Lua API 7+."
        },
        {
          "name": "minigames",
          "type": "BsxMinigames",
          "doc": "Lua API 7+."
        },
        {
          "name": "vfx",
          "type": "BsxVfx",
          "doc": "Lua API 7+, native engine .effect spawner, transform updater, and catalog."
        },
        {
          "name": "interaction",
          "type": "BsxInteraction",
          "doc": "Lua API 7+."
        },
        {
          "name": "combat",
          "type": "BsxCombat",
          "doc": "Lua API 8+, combat multipliers, hitstop, knockback, life steal, groggy, and stat bonuses."
        },
        {
          "name": "audio",
          "type": "BsxAudioGame",
          "doc": "Lua API 8+, native Wwise AK::SoundEngine control and observed game objects."
        },
        {
          "name": "render",
          "type": "BsxRender",
          "doc": "Lua API 8+, RenderDevice resolution scaling."
        },
        {
          "name": "blood",
          "type": "BsxBlood",
          "doc": "Lua API 9+, blood decal/splatter/pool lifetimes, body decal cap, and actor filters."
        },
        {
          "name": "physics",
          "type": "BsxPhysics",
          "doc": "Lua API 9+, destruction persistence/lifetime, NPC collision, and ragdoll controls."
        },
        {
          "name": "targeting",
          "type": "BsxTargeting",
          "doc": "Safe, Lua API 10+"
        },
        {
          "name": "abilities",
          "type": "BsxAbilities",
          "doc": "Safe, Lua API 10+"
        },
        {
          "name": "projectiles",
          "type": "BsxProjectiles",
          "doc": "Changes approval, Lua API 10+"
        },
        {
          "name": "photo",
          "type": "BsxPhoto",
          "doc": "Lua API 9+, native Photo Studio posing, expressions, look-at, 19-bone gizmo/IK, cloth/wind, local time scale, and studio lights."
        },
        {
          "name": "request",
          "type": "BsxRequest",
          "doc": "Lua API 3, approved changes script only; absent from console."
        }
      ]
    },
    "BsxGameHookOpts": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "priority?",
          "type": "integer",
          "doc": "Composition order (-1000..1000, default 0; ties break by folder, id)."
        },
        {
          "name": "mult?",
          "type": "number",
          "doc": "Multiplier term (0.0..100.0, default 1.0): `acc = acc * mult + add`."
        },
        {
          "name": "add?",
          "type": "number",
          "doc": "Additive term (-1000.0..1000.0, default 0.0)."
        },
        {
          "name": "enabled?",
          "type": "boolean",
          "doc": "Start active (default true)."
        },
        {
          "name": "target?",
          "type": "'dealt'|'taken'",
          "doc": "Applies to `on_damage` channel (default `'dealt'`)."
        }
      ]
    },
    "BsxGameHookInfo": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "folder",
          "type": "string",
          "doc": ""
        },
        {
          "name": "id",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "channel",
          "type": "string",
          "doc": ""
        },
        {
          "name": "target?",
          "type": "string",
          "doc": ""
        },
        {
          "name": "priority",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "mult",
          "type": "number",
          "doc": ""
        },
        {
          "name": "add",
          "type": "number",
          "doc": ""
        },
        {
          "name": "enabled",
          "type": "boolean",
          "doc": ""
        }
      ]
    },
    "BsxItemTweakFields": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "max_stack?",
          "type": "integer",
          "doc": "Positive max stack count override (`1..1000000000`)."
        },
        {
          "name": "max_durability?",
          "type": "integer",
          "doc": "16-bit max durability override (`0..65535`; `65535` disables base wear)."
        },
        {
          "name": "cooldown_ms?",
          "type": "integer",
          "doc": "Item cooldown override in ms (`0..3600000`), requires per-item CooldownTripletStorage; Lua API 6+."
        }
      ]
    },
    "BsxItemTweakEntry": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "row",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "orig_max_stack",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "orig_max_durability",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "orig_cooldown_ms?",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "max_stack",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "max_durability",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "cooldown_ms?",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "owners",
          "type": "string[]",
          "doc": ""
        }
      ]
    },
    "BsxStoreTweakFields": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "sell_percents?",
          "type": "integer",
          "doc": "Store price multiplier percentage (`0..10000`)."
        },
        {
          "name": "sellable_stock_count?",
          "type": "integer",
          "doc": "Sellable stock count (`-1..1000000`)."
        },
        {
          "name": "buyable_stock_count?",
          "type": "integer",
          "doc": "Buyable stock count (`-1..1000000`)."
        },
        {
          "name": "is_blocked?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "fixed_price?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "reset_day?",
          "type": "integer",
          "doc": "Restock interval days (`0..365`)."
        },
        {
          "name": "reset_hour?",
          "type": "integer",
          "doc": "Restock interval hours (`0..23`)."
        }
      ]
    },
    "BsxBuffTweakFields": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "min_level?",
          "type": "integer",
          "doc": "Minimum buff level (`0..1000`)."
        },
        {
          "name": "max_level?",
          "type": "integer",
          "doc": "Maximum buff level (`0..1000`)."
        },
        {
          "name": "use_global_timer?",
          "type": "boolean",
          "doc": ""
        }
      ]
    },
    "BsxCraftToolTweakFields": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "is_blocked?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "fail_item_row?",
          "type": "integer",
          "doc": "Output item row on craft failure (`0..65535`)."
        }
      ]
    },
    "BsxInputBlockFlags": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "valid",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "move_blocked",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "mode",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "expected_mode",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "capture_keyboard",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "capture_mouse",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "capture_camera",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "blocked",
          "type": "boolean",
          "doc": ""
        }
      ]
    },
    "BsxVfxAvailability": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "available",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "can_spawn",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "can_transform",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "can_stop",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "can_catalog",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "can_sockets",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "can_playback",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "can_restart",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "can_looping",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "can_tether",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "can_set_target",
          "type": "boolean",
          "doc": "Always false on 1.0.0.3732 (post-spawn EffectComponent::SetTargetRef is omitted)."
        },
        {
          "name": "can_gpu_sync",
          "type": "boolean",
          "doc": "Always false on 1.0.0.3732 (pure-GPU clock/looping overrides fail closed)."
        },
        {
          "name": "can_params",
          "type": "boolean",
          "doc": "True when spawn-time color, emissive, glow, opacity, spawn_count, particle_scale, and lifetime overrides (`EffectParameterMap::ApplyOverrides`, ID 695) are available."
        },
        {
          "name": "reason",
          "type": "string",
          "doc": ""
        },
        {
          "name": "last_error?",
          "type": "string",
          "doc": ""
        },
        {
          "name": "failed_spawns?",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxVfxCatalogEntry": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "row",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "path",
          "type": "string",
          "doc": ""
        },
        {
          "name": "kind",
          "type": "string",
          "doc": ""
        }
      ]
    },
    "BsxVfxCatalogList": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "[integer]",
          "type": "BsxVfxCatalogEntry",
          "doc": ""
        },
        {
          "name": "total",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxVfxSpawnOpts": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "path?",
          "type": "string",
          "doc": "Path to a native `.effect` asset (required if passing opts as the first argument)."
        },
        {
          "name": "pos?",
          "type": "BsxVfxVec3",
          "doc": "World position or local attach offset vector `{x,y,z}` / `{1,2,3}`."
        },
        {
          "name": "x?",
          "type": "number",
          "doc": "World X coordinate for unattached effects."
        },
        {
          "name": "y?",
          "type": "number",
          "doc": "World Y coordinate for unattached effects."
        },
        {
          "name": "z?",
          "type": "number",
          "doc": "World Z coordinate for unattached effects."
        },
        {
          "name": "rot?",
          "type": "BsxVfxEuler",
          "doc": "Rotation Euler vector in degrees (`{rx,ry,rz}` / `{x,y,z}` / `{1,2,3}`)."
        },
        {
          "name": "rx?",
          "type": "number",
          "doc": "Rotation pitch in degrees (ignored when `quat`/`qx..qw` are passed)."
        },
        {
          "name": "ry?",
          "type": "number",
          "doc": "Rotation yaw in degrees."
        },
        {
          "name": "rz?",
          "type": "number",
          "doc": "Rotation roll in degrees."
        },
        {
          "name": "quat?",
          "type": "BsxVfxQuat",
          "doc": "Rotation quaternion vector (`{qx,qy,qz,qw}` / `{x,y,z,w}` / `{1,2,3,4}`; takes precedence over `rot`/`rx..rz`)."
        },
        {
          "name": "qx?",
          "type": "number",
          "doc": "Rotation quaternion X."
        },
        {
          "name": "qy?",
          "type": "number",
          "doc": "Rotation quaternion Y."
        },
        {
          "name": "qz?",
          "type": "number",
          "doc": "Rotation quaternion Z."
        },
        {
          "name": "qw?",
          "type": "number",
          "doc": "Rotation quaternion W."
        },
        {
          "name": "scale?",
          "type": "number|BsxVfxScaleVec3",
          "doc": "Uniform scale (`0.01..50.0`) or per-axis scale vector."
        },
        {
          "name": "scale_x?",
          "type": "number",
          "doc": "Scale X (`0.01..50.0`)."
        },
        {
          "name": "scale_y?",
          "type": "number",
          "doc": "Scale Y (`0.01..50.0`)."
        },
        {
          "name": "scale_z?",
          "type": "number",
          "doc": "Scale Z (`0.01..50.0`)."
        },
        {
          "name": "attach_actor?",
          "type": "integer",
          "doc": "Actor handle from `game.actors()` to parent this effect onto."
        },
        {
          "name": "bone?",
          "type": "string",
          "doc": "Optional live character socket name from `game.vfx.sockets()` (<= 256 bytes, NUL-free)."
        },
        {
          "name": "socket?",
          "type": "string",
          "doc": "Alias for `bone` (rejects if both supplied and unequal)."
        },
        {
          "name": "offset?",
          "type": "BsxVfxVec3",
          "doc": "Local offset vector `{x,y,z}` / `{1,2,3}` when attached to an actor."
        },
        {
          "name": "offset_x?",
          "type": "number",
          "doc": "Local X offset when attached to an actor."
        },
        {
          "name": "offset_y?",
          "type": "number",
          "doc": "Local Y offset when attached to an actor."
        },
        {
          "name": "offset_z?",
          "type": "number",
          "doc": "Local Z offset when attached to an actor."
        },
        {
          "name": "target_actor?",
          "type": "integer",
          "doc": "Optional beam/tether target actor handle (`0..2^53-1`) linked at spawn time."
        },
        {
          "name": "target_bone?",
          "type": "string",
          "doc": "Optional target socket/bone name for spawn-time beam/tether linking (<= 256 bytes, NUL-free)."
        },
        {
          "name": "duration?",
          "type": "number",
          "doc": "Auto-stop duration in seconds (`0..3600`; `0` stays until stopped or finished)."
        },
        {
          "name": "speed?",
          "type": "number",
          "doc": "Playback rate (`0.0..100.0`; rejected on pure-GPU effects)."
        },
        {
          "name": "looping?",
          "type": "boolean",
          "doc": "Explicit looping override (rejected on pure-GPU effects)."
        },
        {
          "name": "paused?",
          "type": "boolean",
          "doc": "Spawn in paused state when `true` (rejected on pure-GPU effects)."
        },
        {
          "name": "color?",
          "type": "string|table",
          "doc": "Optional Color override (`#RRGGBB`, `#RRGGBBAA`, or `{r,g,b}` / `{1,2,3}` in `0..10`) via ID 695."
        },
        {
          "name": "emissive?",
          "type": "string|table",
          "doc": "Optional EmissiveColor override (`#RRGGBB`, `#RRGGBBAA`, or `{r,g,b}` / `{1,2,3}` in `0..50`) via ID 695."
        },
        {
          "name": "glow?",
          "type": "number",
          "doc": "Optional HDR emissive multiplier (`0.0..25.0`; multiplies `emissive` or `(color or {1,1,1}) * glow`)."
        },
        {
          "name": "opacity?",
          "type": "number",
          "doc": "Optional Opacity scalar (`0.0..5.0`) via ID 695."
        },
        {
          "name": "spawn_count?",
          "type": "integer",
          "doc": "Optional emitter SpawnCount / SpawnCountMax override (`1..1000`) via ID 695."
        },
        {
          "name": "particle_scale?",
          "type": "number",
          "doc": "Optional ParticleScaleMinRatio / ParticleScaleMaxRatio override (`0.05..10.0`) via ID 695."
        },
        {
          "name": "lifetime?",
          "type": "number",
          "doc": "Optional ParticleLifeTime / ParticleLifeTimeMax override (`0.05..120.0` seconds) via ID 695."
        }
      ]
    },
    "BsxVfxTransformOpts": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "pos?",
          "type": "BsxVfxVec3",
          "doc": ""
        },
        {
          "name": "x?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "z?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "rot?",
          "type": "BsxVfxEuler",
          "doc": ""
        },
        {
          "name": "rx?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "ry?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "rz?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "quat?",
          "type": "BsxVfxQuat",
          "doc": ""
        },
        {
          "name": "qx?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "qy?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "qz?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "qw?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "scale?",
          "type": "number|BsxVfxScaleVec3",
          "doc": ""
        },
        {
          "name": "scale_x?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "scale_y?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "scale_z?",
          "type": "number",
          "doc": ""
        }
      ]
    },
    "BsxVfxActiveInfo": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "id",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "path",
          "type": "string",
          "doc": ""
        },
        {
          "name": "alive",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "pending",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "prepared",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "attached",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "cpu_active",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "gpu_active",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "attach_actor",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "bone",
          "type": "string",
          "doc": ""
        },
        {
          "name": "x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "z",
          "type": "number",
          "doc": ""
        },
        {
          "name": "world_valid",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "qx",
          "type": "number",
          "doc": ""
        },
        {
          "name": "qy",
          "type": "number",
          "doc": ""
        },
        {
          "name": "qz",
          "type": "number",
          "doc": ""
        },
        {
          "name": "qw",
          "type": "number",
          "doc": ""
        },
        {
          "name": "local_x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "local_y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "local_z",
          "type": "number",
          "doc": ""
        },
        {
          "name": "parent_valid",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "parent_x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "parent_y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "parent_z",
          "type": "number",
          "doc": ""
        },
        {
          "name": "parent_qx",
          "type": "number",
          "doc": ""
        },
        {
          "name": "parent_qy",
          "type": "number",
          "doc": ""
        },
        {
          "name": "parent_qz",
          "type": "number",
          "doc": ""
        },
        {
          "name": "parent_qw",
          "type": "number",
          "doc": ""
        },
        {
          "name": "parent_sx",
          "type": "number",
          "doc": ""
        },
        {
          "name": "parent_sy",
          "type": "number",
          "doc": ""
        },
        {
          "name": "parent_sz",
          "type": "number",
          "doc": ""
        },
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "age",
          "type": "number",
          "doc": ""
        },
        {
          "name": "duration",
          "type": "number",
          "doc": ""
        },
        {
          "name": "rate",
          "type": "number",
          "doc": ""
        },
        {
          "name": "looping",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "paused",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "emitter_count",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "gpu_emitter_count",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "target_actor",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "target_bone",
          "type": "string",
          "doc": ""
        }
      ]
    },
    "BsxVfxSocketTransform": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "valid",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "matched",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "z",
          "type": "number",
          "doc": ""
        },
        {
          "name": "qx",
          "type": "number",
          "doc": ""
        },
        {
          "name": "qy",
          "type": "number",
          "doc": ""
        },
        {
          "name": "qz",
          "type": "number",
          "doc": ""
        },
        {
          "name": "qw",
          "type": "number",
          "doc": ""
        },
        {
          "name": "sx",
          "type": "number",
          "doc": ""
        },
        {
          "name": "sy",
          "type": "number",
          "doc": ""
        },
        {
          "name": "sz",
          "type": "number",
          "doc": ""
        }
      ]
    },
    "BsxActionWindow": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "tag",
          "type": "integer",
          "doc": "Raw tag byte"
        },
        {
          "name": "start_time",
          "type": "number",
          "doc": ""
        },
        {
          "name": "end_time",
          "type": "number",
          "doc": ""
        },
        {
          "name": "active",
          "type": "boolean",
          "doc": "Inside the window at sample time"
        }
      ]
    },
    "BsxActionSample": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "windows?",
          "type": "BsxActionWindow[]",
          "doc": "Up to 64 copied windows when requested"
        },
        {
          "name": "actor_key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "layer",
          "type": "integer",
          "doc": "0 or 1"
        },
        {
          "name": "elapsed",
          "type": "number",
          "doc": "Position in the sampled clip"
        },
        {
          "name": "duration",
          "type": "number",
          "doc": ""
        },
        {
          "name": "progress",
          "type": "number",
          "doc": "Normalized position 0..1"
        },
        {
          "name": "attack",
          "type": "boolean",
          "doc": "The clip has an attack tag"
        },
        {
          "name": "recovery",
          "type": "boolean",
          "doc": "An attack has a matching recovery window at the sampled position"
        }
      ]
    },
    "BsxDamageResult": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "actor_key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "state",
          "type": "\"pending\"|\"applied\"|\"rejected\"|\"stale\"|\"unavailable\"|\"fault\"|\"no_scope\"",
          "doc": ""
        },
        {
          "name": "before_hp?",
          "type": "number",
          "doc": "Stored server HP in displayed units, when readable."
        },
        {
          "name": "after_hp?",
          "type": "number",
          "doc": "Immediate stored server HP after the request, when readable."
        },
        {
          "name": "dead_flag?",
          "type": "boolean",
          "doc": "Sampled flag only. Observe death separately."
        },
        {
          "name": "fault_stage?",
          "type": "string",
          "doc": "Last operation on a native fault. The HP change may already have happened."
        },
        {
          "name": "wait_ms?",
          "type": "integer",
          "doc": "Time from queueing to the HP call for an applied or rejected request."
        },
        {
          "name": "pass?",
          "type": "'requested'|'periodic'",
          "doc": "Which server status pass handled the HP call."
        }
      ]
    },
    "BsxTargetOptions": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "actor_key?",
          "type": "integer",
          "doc": "Restrict to this key"
        },
        {
          "name": "require_lock?",
          "type": "boolean",
          "doc": "Require a recent matching target observation"
        },
        {
          "name": "max_distance?",
          "type": "number",
          "doc": "Metres, default 35"
        },
        {
          "name": "max_age_ms?",
          "type": "number",
          "doc": "Maximum age of both snapshots, default 250"
        },
        {
          "name": "hostile?",
          "type": "boolean",
          "doc": "Require hostility, default true"
        },
        {
          "name": "line_of_sight?",
          "type": "boolean",
          "doc": "Require a clear ray, default true"
        },
        {
          "name": "use_aggro?",
          "type": "boolean",
          "doc": "Allow positive aggro toward the player for neutral or unknown normal actors. Allies remain excluded."
        },
        {
          "name": "aim_angle?",
          "type": "number",
          "doc": "0..90 degrees around forward aim. Prefer alignment, then distance. Zero disables selection."
        }
      ]
    },
    "BsxSelectedTarget": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "source_key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "z",
          "type": "number",
          "doc": ""
        },
        {
          "name": "distance",
          "type": "number",
          "doc": ""
        },
        {
          "name": "age_ms",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "sequence",
          "type": "integer",
          "doc": ""
        }
      ]
    },
    "BsxAbilityOptions": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "cooldown?",
          "type": "number",
          "doc": "Seconds from the last accepted request"
        },
        {
          "name": "charge_time?",
          "type": "number",
          "doc": "Seconds before the first request"
        },
        {
          "name": "channel_interval?",
          "type": "number",
          "doc": "Set for a channel instead of a single release"
        },
        {
          "name": "max_duration?",
          "type": "number",
          "doc": "Maximum seconds from begin, default 30"
        }
      ]
    },
    "BsxVisualShotOptions": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "path",
          "type": "string",
          "doc": "Loaded effect path"
        },
        {
          "name": "socket",
          "type": "string",
          "doc": "Exact live socket name"
        },
        {
          "name": "speed?",
          "type": "number",
          "doc": "Metres per second, default 30"
        },
        {
          "name": "actor_key?",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "max_distance?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "max_age_ms?",
          "type": "number",
          "doc": ""
        },
        {
          "name": "require_lock?",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "fallback_forward?",
          "type": "boolean",
          "doc": "Use camera or actor heading on an empty search, leveling downward pitch. Off by default. Incompatible with actor_key or require_lock=true."
        },
        {
          "name": "use_aggro?",
          "type": "boolean",
          "doc": "Also check aggro for normal actors with neutral or unknown allegiance."
        },
        {
          "name": "aim_angle?",
          "type": "number",
          "doc": "Restrict automatic selection to 0..90 degrees off forward. Zero plus fallback_forward gives manual aim."
        },
        {
          "name": "hit_radius?",
          "type": "number",
          "doc": "Optional swept actor test in metres (0.05..2). A proximity result is an estimate."
        },
        {
          "name": "homing?",
          "type": "boolean",
          "doc": "Track only the launch target, within the travel budget. Enables a default 0.8 metre hit radius."
        }
      ]
    },
    "BsxVisualShot": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "source_key",
          "type": "integer",
          "doc": "Controlled actor at launch"
        },
        {
          "name": "target_key",
          "type": "integer",
          "doc": "Intended actor at launch, or zero for a forward visual. Contact is independent."
        },
        {
          "name": "fallback_reason?",
          "type": "string",
          "doc": "Reason no actor was selected for a forward visual"
        }
      ]
    },
    "BsxShotEndpoint": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "actor_key",
          "type": "integer",
          "doc": "Estimated actor for proximity, zero on a miss"
        },
        {
          "name": "x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "z",
          "type": "number",
          "doc": ""
        }
      ]
    },
    "BsxSpawnActorOptions": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "mode?",
          "type": "'passive'|'enemy'|'friendly'",
          "doc": "Spawn mode (default 'passive': hostile faction with AI aggro suppressed)."
        },
        {
          "name": "ally_group?",
          "type": "integer",
          "doc": "0 = friendly (summoner side), 1 = enemy (character side)."
        },
        {
          "name": "pacify?",
          "type": "boolean",
          "doc": "Suppress AI detection and targeting on spawned enemies."
        },
        {
          "name": "distance?",
          "type": "number",
          "doc": "Distance in meters ahead of the player (1.5..30.0, default 4.5)."
        },
        {
          "name": "count?",
          "type": "integer",
          "doc": "Number of actors to spawn side-by-side (1..4, default 1)."
        },
        {
          "name": "x?",
          "type": "number",
          "doc": "Explicit world X coordinate."
        },
        {
          "name": "y?",
          "type": "number",
          "doc": "Explicit world Y coordinate."
        },
        {
          "name": "z?",
          "type": "number",
          "doc": "Explicit world Z coordinate."
        },
        {
          "name": "yaw?",
          "type": "number",
          "doc": "Optional facing yaw in degrees."
        }
      ]
    },
    "BsxSpawnedActorEntry": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "actor_key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "summon_id",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "character_key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "mode",
          "type": "'passive'|'enemy'|'friendly'",
          "doc": ""
        },
        {
          "name": "ally_group",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "pacified",
          "type": "boolean",
          "doc": ""
        },
        {
          "name": "x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "z",
          "type": "number",
          "doc": ""
        }
      ]
    },
    "BsxSpawnPropOptions": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "x?",
          "type": "number",
          "doc": "Explicit world X coordinate in meters (provide x, y, and z together)."
        },
        {
          "name": "y?",
          "type": "number",
          "doc": "Explicit world Y coordinate in meters."
        },
        {
          "name": "z?",
          "type": "number",
          "doc": "Explicit world Z coordinate in meters."
        },
        {
          "name": "distance?",
          "type": "number",
          "doc": "Distance in meters in front of the player camera when x/y/z are omitted (1.5..30.0, default 5.0)."
        },
        {
          "name": "yaw_deg?",
          "type": "number",
          "doc": "Yaw rotation around Y in degrees (-3600..3600; alias `yaw` also accepted)."
        },
        {
          "name": "yaw?",
          "type": "number",
          "doc": "Alias for `yaw_deg`."
        },
        {
          "name": "scale?",
          "type": "number",
          "doc": "Uniform scale multiplier (0.25..3.0, default 1.0)."
        },
        {
          "name": "count?",
          "type": "integer",
          "doc": "Number of props to spawn in a row (1..16, default 1)."
        },
        {
          "name": "spacing?",
          "type": "number",
          "doc": "Spacing in meters between props when count > 1 (0.5..10.0, default 1.5)."
        }
      ]
    },
    "BsxSpawnedPropEntry": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "actor_key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "summon_id",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "gimmick_key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "prefab_path",
          "type": "string",
          "doc": ""
        },
        {
          "name": "x",
          "type": "number",
          "doc": ""
        },
        {
          "name": "y",
          "type": "number",
          "doc": ""
        },
        {
          "name": "z",
          "type": "number",
          "doc": ""
        },
        {
          "name": "yaw_deg",
          "type": "number",
          "doc": ""
        },
        {
          "name": "scale",
          "type": "number",
          "doc": ""
        }
      ]
    },
    "BsxDestructiblePropEntry": {
      "base": "",
      "doc": "",
      "fields": [
        {
          "name": "row",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "gimmick_key",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "breakable_id",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "break_level",
          "type": "integer",
          "doc": ""
        },
        {
          "name": "mass",
          "type": "number",
          "doc": ""
        },
        {
          "name": "init_scale",
          "type": "number",
          "doc": ""
        },
        {
          "name": "prefab_path",
          "type": "string",
          "doc": ""
        }
      ]
    }
  },
  "aliases": {
    "BsxAddress": "integer|lightuserdata # Exact numeric address, or native CDAL lightuserdata.",
    "BsxRuleValue": "number|string|lightuserdata # Decimal text preserves 64-bit integers; other text names an operand to read (\"xmm1.f32\", \"$0\", \"tick\").",
    "BsxRuleCompare": "'=='|'~='|'!='|'<'|'<='|'>'|'>='|'contains'|'excludes'|'absent'|'present'",
    "BsxRuleOperation": "'set'|'add'|'sub'|'mul'|'div'|'min'|'max'|'and'|'or'|'xor'|'sqrt'|'cas'|'copy16'|BsxRuleCompare # A comparison is a check step: the later operations run only while it holds.",
    "BsxRuleCondition": "[string, BsxRuleCompare, BsxRuleValue]|[string, 'absent'|'present'] # absent/present: whether a keyed table row exists",
    "BsxRuleSet": "[string, BsxRuleOperation, BsxRuleValue]|[string, 'cas', BsxRuleValue, BsxRuleValue]|[string, 'absent'|'present'|'remove'] # cas: {memory, \"cas\", new, expected}; remove: {\"#0[rcx].0\", \"remove\"} deletes a table row; copy16: {\"[rax+0x10]\", \"copy16\", \"buf[0x20]\"}",
    "BsxRuleReturn": "[string, BsxRuleValue]",
    "BsxEventName": "'plugins_loaded'|'frame'|'save_load'|'equip'|'unequip'|'save_loaded'|'equip_applied'|'unequip_applied'|'world_ready'|'title_screen'|'load_request'|'weapon_swap'|'quick_slot_use'|'quick_slot_use_after'|'stat_change'|'save_load_after'|'equip_after'|'unequip_after'|'load_request_after'|'weapon_swap_after'|'movie_after'|'battle_state_after'|'movie'|'battle_state'|'key'|'gamepad'|'hit'|'death'|'revive'|'zone_changed'|'weather_changed'|'language_changed'|'character_changed'|'fishing_result'|'loot_pickup'|'skill_learned'|'skill_reset'|'pet_summoned'|'quest_dialogue'|'journal_unlocked'|'minigame_record'|'boss_rush_event'|'combat_damage'|'weapon_draw'|'attack_hit'|'kill'|'just_action'|'groggy_changed'|'buff_applied'|'buff_removed'|'interaction_request'|'interaction_received'|'interaction_result'",
    "BsxTweenEase": "'linear'|'in_quad'|'out_quad'|'in_out_quad'|'in_cubic'|'out_cubic'|'in_out_cubic'|'smoothstep'",
    "BsxUiColorTarget": "'text'|'button'|'child_bg'|'frame_bg'|'header'|'text_disabled'|'button_hovered'|'button_active'|'header_hovered'|'header_active'|'border'",
    "BsxColor": "string|integer|{ [1]?: number, [2]?: number, [3]?: number, [4]?: number, r?: number, g?: number, b?: number, a?: number }",
    "BsxDrawFont": "'\"default\"'|'\"sans\"'|'\"bold\"'|'\"impact\"'|'\"serif\"'|'\"mono\"'|'\"condensed\"'|'\"black\"'|'\"fantasy\"'|'\"cinematic\"'|'\"gothic\"'|'\"tactical\"'|'\"display\"'|'\"medieval\"'|'\"wide\"'|'\"clean\"'|'\"custom\"'|0|1|2|3|4|5|6|7|8|9|10|11|12|13|14|15|16",
    "BsxDrawTextStyle": "'\"none\"'|'\"shadow\"'|'\"outline\"'|'\"heavy\"'|'\"heavy_outline\"'|0|1|2|3",
    "BsxVfxVec3": "{ x?: number, y?: number, z?: number, [1]?: number, [2]?: number, [3]?: number }",
    "BsxVfxEuler": "{ rx?: number, ry?: number, rz?: number, x?: number, y?: number, z?: number, [1]?: number, [2]?: number, [3]?: number }",
    "BsxVfxQuat": "{ qx?: number, qy?: number, qz?: number, qw?: number, x?: number, y?: number, z?: number, w?: number, [1]?: number, [2]?: number, [3]?: number, [4]?: number }",
    "BsxVfxScaleVec3": "{ x?: number, y?: number, z?: number, scale_x?: number, scale_y?: number, scale_z?: number, [1]?: number, [2]?: number, [3]?: number }"
  }
} as BsxApiCatalog;
