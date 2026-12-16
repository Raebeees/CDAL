-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Editor metadata only: never require this file at runtime. Include ../ids.lua too.
-- These definitions show all tiers; they do not grant permissions or enable features.
-- LuaJIT standard-library completion comes from LuaLS. The host exposes only its
-- documented whitelist: safe/changes scripts have no require, ffi, io, package,
-- debug, jit or print. Native require accepts only ffi and bit; the console has print.
-- The string, table, os and coroutine libraries are restricted; see the Lua README.
-- Scripts may define on_unload() for ordinary hot reload; it is skipped after errors.
---@meta

---@alias BsxAddress integer|lightuserdata # Exact numeric address, or native CDAL lightuserdata.
---@alias BsxRuleValue number|string|lightuserdata # Decimal text preserves 64-bit integers; other text names an operand to read ("xmm1.f32", "$0", "tick").
---@alias BsxRuleCompare '=='|'~='|'!='|'<'|'<='|'>'|'>='|'contains'|'excludes'|'absent'|'present'
---@alias BsxRuleOperation 'set'|'add'|'sub'|'mul'|'div'|'min'|'max'|'and'|'or'|'xor'|'sqrt'|'cas'|'copy16'|BsxRuleCompare # A comparison is a check step: the later operations run only while it holds.
---@alias BsxRuleCondition [string, BsxRuleCompare, BsxRuleValue]|[string, 'absent'|'present'] # absent/present: whether a keyed table row exists
---@alias BsxRuleSet [string, BsxRuleOperation, BsxRuleValue]|[string, 'cas', BsxRuleValue, BsxRuleValue]|[string, 'absent'|'present'|'remove'] # cas: {memory, "cas", new, expected}; remove: {"#0[rcx].0", "remove"} deletes a table row; copy16: {"[rax+0x10]", "copy16", "buf[0x20]"}
---@alias BsxRuleReturn [string, BsxRuleValue]

---@class BsxEmptyEvent # plugins_loaded or title_screen: no copied fields.

---@class BsxFrameEvent
---@field frame integer # Lua number.

---@class BsxSaveLoadEvent
---@field key string # Exact decimal save key.
---@field argument integer
---@field replayed boolean # True for the one replay of an earlier load.

---@class BsxSaveLoadedEvent
---@field key string # Exact decimal save key.
---@field generation string # Exact decimal generation.
---@field argument integer

---@class BsxEquipmentRequestEvent # equip/unequip before the native call.
---@field bucket integer
---@field index integer
---@field tag integer

---@class BsxEquipmentAppliedEvent
---@field generation string
---@field item_word0 string # Exact decimal item word; persistence is unproven.
---@field count string # Exact signed decimal count.
---@field tag integer
---@field row integer
---@field cause integer
---@field controlled? boolean # Omitted when the controlled character is unknown.

---@class BsxWorldReadyEvent
---@field generation string
---@field requested_stage integer
---@field follows_save boolean

---@class BsxLoadRequestEvent
---@field requested_stage integer
---@field previous_stage integer

---@class BsxWeaponSwapEvent
---@field slot integer
---@field slot2 integer

---@class BsxQuickSlotUseEvent
---@field storage integer
---@field index integer
---@field use_parameter integer
---@field amount string # Exact unsigned decimal amount.

---@class BsxQuickSlotUseAfterEvent: BsxQuickSlotUseEvent
---@field result integer # Normal wrapper return, including failure; not proof of consumption.

---@class BsxMovieEvent
---@field path string # At most 259 bytes.
---@field path_truncated boolean

---@class BsxStatChangeEvent
---@field stat_id integer
---@field delta string # Exact signed decimal delta the game was asked to apply, not the amount applied.
---@field source_kind integer # 0 none, 1 an actor, 2 unknown.

---@class BsxSaveLoadAfterEvent
---@field key string # Exact decimal save key.
---@field argument integer
---@field result integer # The game's raw return code; not proof the load finished.

---@class BsxEquipmentAfterEvent: BsxEquipmentRequestEvent
---@field result integer # Zero is the game's success code, not proof the slot changed.

---@class BsxLoadRequestAfterEvent: BsxLoadRequestEvent
---@field current_stage integer # The manager's selector after the call, not loading progress.

---@class BsxWeaponSwapAfterEvent: BsxWeaponSwapEvent
---@field result integer

---@class BsxMovieAfterEvent: BsxMovieEvent
---@field opened boolean # The game's open call returned true; not playback.

---@class BsxBattleStateEvent
---@field in_battle boolean

---@class BsxKeyEvent
---@field virtual_key integer # Windows virtual key; zero marks a reset.
---@field scan_code integer
---@field modifiers integer # Ctrl=1, Alt=2, Shift=4, Win=8.
---@field repeat_count integer
---@field down boolean
---@field ['repeat'] boolean # Use e['repeat']; repeat is a Lua keyword.
---@field extended boolean
---@field reset boolean
---@field gamepad boolean # a controller button ([BSX] Gamepad=1); virtual_key is VK_GAMEPAD_*, scan_code the controller index

---@class BsxHitEvent
---@field target_key integer
---@field attacker_key? integer # Omitted when unknown; not a proven killer.
---@field skill_key integer
---@field sequence string # Exact decimal sequence.
---@field generation string # Exact decimal generation.
---@field producer_thread integer

---@class BsxDeathEvent
---@field actor_key integer
---@field source_key? integer # Omitted when unknown; not a proven killer.
---@field sequence string
---@field generation string
---@field producer_thread integer

---@class BsxReviveEvent
---@field actor_key integer
---@field sequence string
---@field generation string
---@field producer_thread integer

---@class BsxZoneChangedEvent
---@field in_safe_zone boolean
---@field in_town boolean
---@field prev_in_safe_zone boolean
---@field prev_in_town boolean

---@class BsxWeatherChangedEvent
---@field weather_mask integer
---@field prev_weather_mask integer
---@field precipitation number

---@class BsxLanguageChangedEvent
---@field language string # Canonical active code ("ENG".."ARA").
---@field previous string # Previous canonical code.
---@field source 'default'|'game'|'override' # Source of the active language.
---@field is_rtl boolean # True for right-to-left languages ("ARA").
---@field native_name string # UTF-8 native display name (e.g. "Deutsch").

---@class BsxCharacterIdentity # Copied identity fields for one validated focused-character observation (no raw pointers).
---@field key integer # Transient Actor::Key.
---@field character_row integer # CommonStatusActorComponent::CharacterInfoRow ordinal.
---@field character_name? string # Optional internal CharacterInfo name when loaded.
---@field display_name? string # Optional localized CharacterInfo display name when loaded.
---@field kind 'normal'|'child'|'other' # Verified client actor class.
---@field split boolean # True when the focused actor differs from the primary local child actor.

---@class BsxCharacterChangedEvent # Confirmed focused-character switch delivered on FRAME (Lua API 4+; Safe tier; SnapshotProvider=1).
---@field previous BsxCharacterIdentity # Previous confirmed character identity.
---@field current BsxCharacterIdentity # New confirmed character identity.
---@field key integer # Shorthand for current.key.
---@field previous_key integer # Shorthand for previous.key.
---@field character_row integer # Shorthand for current.character_row.
---@field previous_character_row integer # Shorthand for previous.character_row.
---@field character_name? string # Shorthand for current.character_name.
---@field previous_character_name? string # Shorthand for previous.character_name.
---@field display_name? string # Shorthand for current.display_name.
---@field previous_display_name? string # Shorthand for previous.display_name.
---@field follows_load boolean # True when confirmed after a non-save LOAD_REQUEST / WORLD_READY transition.
---@field sequence integer # Snapshot sequence that confirmed the new character.
---@field generation string # Active world generation (decimal string, matching world_ready.generation).

---@class BsxGamepadEvent
---@field button string
---@field name string
---@field virtual_key integer
---@field pad_index integer
---@field down boolean
---@field ['repeat'] boolean # Use e['repeat']; repeat is a Lua keyword.
---@field reset boolean

---@class BsxFishingResultEvent
---@field matched boolean
---@field actor_key integer
---@field category_key integer

---@class BsxLootPickupEvent
---@field kind string
---@field actor_key integer
---@field interaction_key integer
---@field target_key integer
---@field result integer

---@class BsxSkillLearnedEvent
---@field skill_key integer
---@field level integer
---@field reason integer
---@field result integer

---@class BsxSkillResetEvent
---@field category integer
---@field result integer

---@class BsxPetSummonedEvent
---@field action string
---@field mercenary_no string # Exact decimal unsigned 64-bit mercenary ID.
---@field actor_key integer
---@field result integer

---@class BsxQuestDialogueEvent
---@field actor_key integer
---@field dialog_id integer
---@field dialog_sub integer
---@field speaking boolean

---@class BsxJournalUnlockedEvent
---@field count integer
---@field key integer
---@field mode integer
---@field category integer
---@field clear boolean

---@class BsxMiniGameRecordEvent
---@field key integer
---@field value number
---@field updated boolean

---@class BsxBossRushEvent
---@field phase string
---@field event_name string
---@field round integer
---@field round_limit integer

---@class BsxCombatDamageEvent # Observed HP change delivered on FRAME (Lua API 7+; Safe tier).
---@field amount integer # Rounded display HP change magnitude (>= 1; scaled 1/1000 of raw stat units).
---@field raw_delta string # Signed stat delta, or the observed HP change for ability damage, in thousandths.
---@field is_ability boolean # True for a confirmed damage_actor loss. Skip these when triggering abilities from damage.
---@field is_heal boolean # True when raw_delta > 0 (healing/restoration); false when damage.
---@field target_key integer # Target actor key (0 if unavailable).
---@field attacker_key integer # Attacker/source actor key when known (0 when unknown or environmental).
---@field is_player_target boolean # True when the controlled player took this damage/heal.
---@field is_player_attacker boolean # True when the controlled player is the attributed attacker.
---@field realm 'server'|'client'|'unknown' # Simulation actor realm where ApplyStatDelta executed.
---@field flag integer # Opaque native flag byte from ApplyStatDelta.

---@class BsxWeaponDrawEvent # Player weapon draw/sheathe transition delivered on FRAME (Lua API 7+; Safe tier; SnapshotProvider=1).
---@field drawn boolean # True when the player drew a weapon; false when sheathed.

---@class BsxAttackHitEvent # Server-realm HP damage hit delivered on FRAME (Lua API 8+; Safe tier).
---@field amount integer # Rounded display HP damage magnitude (>= 1).
---@field raw_delta string # Exact signed decimal HP delta applied by StatusComponent::ApplyStatDelta.
---@field target_key integer # Target actor key (0 if unavailable).
---@field attacker_key integer # Attacker actor key when known (0 when unknown).
---@field is_player_target boolean # True when the controlled player took the hit.
---@field is_player_attacker boolean # True when the controlled player dealt the hit.
---@field realm 'server'|'client'|'unknown' # Simulation actor realm.
---@field flag integer # Opaque native flag byte.

---@class BsxKillEvent # Actor lethal HP transition delivered on FRAME (Lua API 8+; Safe tier).
---@field target_key integer # Killed actor key.
---@field killer_key integer # Killer actor key when known (0 when unknown).
---@field is_player_target boolean # True when the controlled player died.
---@field is_player_killer boolean # True when the controlled player scored the kill.
---@field overkill string # Non-negative exact decimal overkill HP amount.
---@field realm 'server'|'client'|'unknown' # Simulation actor realm.

---@class BsxJustActionEvent # Perfect guard / evade window pass delivered on FRAME (Lua API 8+; Safe tier).
---@field is_guard boolean # True for guard window evaluation, false for evade window.
---@field kind 'guard'|'evade' # Action kind string.
---@field is_late boolean # True when the native late-window output boolean was set.
---@field radius number # Extra radius parameter passed to EvaluateJustWindow.

---@class BsxGroggyChangedEvent # Groggy stack counter update delivered on FRAME (Lua API 8+; Safe tier).
---@field actor_key integer # Affected actor key.
---@field groggy boolean # True when resulting groggy stack counter is > 0.
---@field added boolean # True on groggy stack increment, false on decrement/clear.
---@field selector integer # Groggy contributor selector (0xFFFF when untagged).
---@field amount integer # Groggy delta magnitude applied.
---@field stack_count integer # Current signed groggy stack counter (+0x340).

---@class BsxBuffEvent # Client buff apply/remove acknowledgement delivered on FRAME (Lua API 8+; Safe tier).
---@field actor_key integer # Target actor key.
---@field buff_key integer # Buff definition key from TrocBuffAckInfo (+0x04).
---@field skill_key integer # Skill key from TrocBuffAckInfo (+0x00), or 0 when standalone.
---@field skill_level integer # Skill level (+0x08).
---@field buff_index integer # Sub-index within the skill/buff (+0x0C).
---@field uid integer # Unique server buff instance ID (+0x10).
---@field caster_key integer # Caster actor key (+0x14).
---@field is_player boolean # True when actor_key matches the controlled player.

---@class BsxInteractionRequestEvent # Passive client interaction-preemption packet observed on ClientRequest::SendPacket and delivered on FRAME (Lua API 8+; Safe tier).
---@field actor_key integer # Requesting actor key (usually the controlled player).
---@field target_key integer # Target NPC or interactable actor key.
---@field interaction_key integer # Interaction action key from the packet payload.
---@field route integer # Packet route byte.
---@field tick_ms integer # Monotonic GetTickCount64() millisecond timestamp when the outgoing packet was observed.

---@class BsxInteractionReceivedEvent # Passive server receipt of TrocTrInteractionPreemptionStepReq::Receive (ID 662) delivered on FRAME (Lua API 8+; Safe tier).
---@field actor_key integer # Requesting actor key from payload +0x00.
---@field target_key integer # Target NPC or interactable actor key from payload +0x04.
---@field interaction_key integer # Interaction action key from payload +0x08.
---@field route integer # Packet route byte from header +0x02.
---@field status integer # Native receiver ErrorCode written to out_err (0 means parsed and dispatched, not gameplay acceptance).
---@field tick_ms integer # Monotonic GetTickCount64() millisecond timestamp when the server receiver completed.

---@class BsxInteractionResultEvent # Passive client receipt of server interaction Ack packets (IDs 6585-6588) delivered on FRAME (Lua API 8+; Safe tier).
---@field stage 'preemption'|'do_step'|'do_interaction' # Interaction stage acknowledged by the server.
---@field accepted boolean # True for SuccessAck (6585, 6587, 6588); false for PreemptionStepFailAck (6586).
---@field actor_key integer # Interacting actor key from the Ack payload.
---@field target_key integer # Target NPC or interactable actor key from the Ack payload.
---@field interaction_key integer # Interaction action key from the Ack payload.
---@field reason integer # Native failure ErrorCode from PreemptionStepFailAck payload +0x0C (0 on acceptance).
---@field status integer # Native receiver ErrorCode written to out_err.
---@field tick_ms integer # Monotonic GetTickCount64() millisecond timestamp when the client Ack receiver completed.

---@class BsxDefinitionEntry
---@field row integer # Cache ordinal.
---@field key integer # Serialized key, distinct from row.
---@field name string # Cached internal name, not localized.
---@field display_name? string # Localized display name when ItemInfo::DisplayName and Localization::sTextPoolManager are declared and loaded.

---@class BsxItemInfo
---@field row integer # Cache ordinal.
---@field key integer # Serialized key, distinct from row.
---@field name string # Cached internal name, not localized.
---@field display_name? string # Localized display name when ItemInfo::DisplayName and Localization::sTextPoolManager are declared and loaded.
---@field max_stack string # Exact signed decimal value.
---@field max_durability integer
---@field category_row integer
---@field item_type integer
---@field cooldown_ms? integer # Active difficulty cooldown duration in ms (`0` if item uses shared fallback storage); Lua API 6+.

---@class BsxTime
---@field day integer # Client day counter; epoch unknown.
---@field hour integer
---@field minute integer
---@field second integer
---@field millisecond integer
---@field day_mod_7 integer # Stored day counter modulo seven, not a named weekday.
---@field progress_multiplier integer # Raw u16 that GetTime uses for progress extrapolation.

---@class BsxWeatherSnapshot
---@field rain_base number # Raw value before native attenuation.
---@field snow_base number
---@field override_count? integer # Active WeatherController override count when SnapshotProvider=1.
---@field precipitation? number
---@field humidity? number
---@field cloudiness? number
---@field wind_direction? number # Degrees.
---@field wind_speed? number

---@class BsxPosition
---@field x number # Game units; scale and compass directions are unverified.
---@field y number
---@field z number
---@field yaw_deg? number

---@class BsxActorSnapshot # Populated when [Lua] SnapshotProvider=1 and WORLD_READY.
---@field actor integer
---@field key integer
---@field controlled boolean
---@field kind 'normal'|'child'|'other'
---@field dead? boolean
---@field x? number
---@field y? number
---@field z? number
---@field distance? number
---@field yaw_deg? number
---@field character_row? integer
---@field character_name? string
---@field display_name? string
---@field faction? integer

---@class BsxActorList
---@field age_ms? integer # Snapshot age from game.actors() on Lua API 10+
---@field total integer
---@field truncated boolean
---@field sequence integer
---@field [integer] BsxActorSnapshot

---@class BsxStatSnapshot
---@field stat_id integer
---@field current integer
---@field stored integer
---@field max integer
---@field base_max integer
---@field override_max integer
---@field remainder integer

---@class BsxActorScreenBounds # 2D projected screen bounds returned by game.actors.screen_bounds().
---@field x number
---@field y number
---@field w number
---@field h number
---@field cx number
---@field cy number
---@field feet_x number
---@field feet_y number
---@field head_y number
---@field depth number
---@field on_screen boolean

---@class BsxPlayerState
---@field key? integer # Transient actor key for the controlled character.
---@field split? boolean # The focused character differs from the primary child.
---@field world_ready boolean
---@field in_movie boolean
---@field dead? boolean
---@field in_cutscene? boolean
---@field in_battle? boolean
---@field character_row? integer
---@field character_name? string
---@field display_name? string
---@field faction? integer
---@field in_safe_zone? boolean
---@field in_town? boolean
---@field weather_mask? integer
---@field active_slot_key? integer
---@field active_slot_occurrence? integer
---@field weapon_out? boolean
---@field in_cc_state? boolean
---@field weight_level? integer
---@field wanted_level? integer
---@field world_map_open? boolean # Lua API 8+, World Map screen state from UiControlManager observer.
---@field main_menu_open? boolean # Lua API 8+, Main Menu screen state from UiControlManager observer.
---@field menu_open? boolean # Lua API 8+, any menu/pause screen requesting reduced time scale or map/main menu.
---@field menu_time_scale? number # Lua API 8+, requested menu time scale (`< 1.0` when paused/menu active).

---@class BsxFocusedPlayer # Validated read-only observation of the focused character controlled by the local user (`[Lua] SnapshotProvider=1` and WORLD_READY).
---@field key integer # Transient Actor::Key of the focused character.
---@field character_row integer # CommonStatusActorComponent::CharacterInfoRow ordinal.
---@field character_name? string # Optional internal CharacterInfo name when loaded.
---@field display_name? string # Optional localized CharacterInfo display name when loaded.
---@field kind 'normal'|'child' # Verified client actor class.
---@field split boolean # True when the focused actor differs from the primary local child actor (ClientActorManager+0x50).
---@field sequence integer # Monotonic validated snapshot sequence.
---@field generation string # Active world generation (decimal string, matching world_ready.generation).
---@field position BsxPosition # World XYZ (and optional yaw_deg) from the same validated observation.

---@class BsxInventoryItem
---@field bucket integer # External bucket tag.
---@field index integer # Zero-based index within the bucket.
---@field row integer # Definition ordinal, not an external item key.
---@field count string # Exact signed decimal count.
---@field instance_id? string # Decimal ItemNo; omitted when unassigned.

---@class BsxEquipmentItem
---@field slot_tag integer # Actor-relative tag.
---@field index integer # Equipment index, not an inventory index.
---@field row integer
---@field count string
---@field instance_id? string

---@class BsxInventorySnapshot
---@field actor_key integer
---@field generation string # Script-local observation generation.
---@field truncated boolean
---@field [integer] BsxInventoryItem

---@class BsxEquipmentSnapshot
---@field actor_key integer
---@field generation string
---@field truncated boolean
---@field [integer] BsxEquipmentItem

---Rules run compiled register operations on the game thread; no Lua runs there.
---Operands: registers (edx, xmm0.f32, packed lanes xmm0.f32[2]), memory ([rcx+0x40].u32, chains like [[rcx+0x68]+0x40].f32),
---the script's cells $0..$15 (optionally typed, $3.f32), per-thread cells ^0..^7, keyed tables (#0[rcx].1.f32), per-call temporaries %0..%7 and read-only tick (milliseconds) and tick_us (microseconds).
---rsp, tick and rip cannot be written. Conditions all hold; integer arithmetic saturates.
---See bsx/lua/HOOK_RULES.md.
---@class CdalRuleSpec # Native Lua API 3.
---@field expect? string # Original bytes at the ID as hex pairs, ?? for any byte, up to 32; checked before hooking.
---@field enabled? boolean # false installs the rule paused until rule:enable(true); default true.
---@field after? boolean # func IDs: run when the function returns; rax/xmm0 are the result, other registers the entry arguments.
---@field context? boolean # With after = true: each call is followed from entry to return (or an exception); rules inside a marked call reach its temporaries as %%0..%%7 and `depth` counts marked calls. Inside an unmarked call (when false, before failed, paused) %%N, buf and depth fail. when is checked at entry.
---@field unwind? boolean # With after = true and before, context or an entry walk: the return phase also runs when an exception leaves a matched call (no result: rax/xmm0 refused there).
---@field buffer? boolean # With context = true: each call gets a zeroed 2048-byte buffer, buf[OFF].type (OFF a constant, a slot, or slot+constant), and `buf` is its address for each.
---@field before? BsxRuleSet[] # With after = true: run at function entry (conditions checked then); may change rcx/rdx/r8/r9/xmm0-3, memory, cells, temporaries; `set` then runs at return of the same call, sharing %0..%7.
---@field stop_on_failure? boolean # A change that cannot be made (unreadable/unwritable address, division by zero) skips the later changes and the rule's jump/ret.
---@field when? BsxRuleCondition[] # Up to 32 {operand, comparison, value} conditions (absent/present take no value); all must hold.
---@field each? CdalRuleEach # Walk a bounded list before `set`: its own `set` runs once per element, with @ the element's address.
---@field set? BsxRuleSet[] # One to 32 {operand, operation, value} operations, in order; {operand, "cas", new, expected} swaps 4- or 8-byte memory only if it still holds expected.
---@field ret? BsxRuleReturn # {return operand, value} at a function entry; cannot be combined with set.
---@field jump? integer # Continue at the ID's address plus this many bytes after the operations; must land on an instruction; not with ret.

---@class CdalRuleEach # A bounded list walk in a rule. Give count or end, not both.
---@field list string # Whole-number operand holding the first element's address, such as "[rcx+0x48].u64".
---@field count? string # Whole-number operand holding the number of elements.
---@field ["end"]? string # Whole-number operand holding the address after the last element.
---@field stride integer # Bytes from one element to the next, 1 to 65536.
---@field max integer # At most this many elements are walked, 1 to 1024.
---@field entry? boolean # With after = true: walk when the function is entered, after before; set runs at return.
---@field set BsxRuleSet[] # Operations per element; @ is the element's address ([@+0x10].u32). A false check step skips to the next element; a failed change with stop_on_failure stops the walk, the rest of set and jump/ret. Shares the 32 operations with before and set.

---@alias BsxEventName 'plugins_loaded'|'frame'|'save_load'|'equip'|'unequip'|'save_loaded'|'equip_applied'|'unequip_applied'|'world_ready'|'title_screen'|'load_request'|'weapon_swap'|'quick_slot_use'|'quick_slot_use_after'|'stat_change'|'save_load_after'|'equip_after'|'unequip_after'|'load_request_after'|'weapon_swap_after'|'movie_after'|'battle_state_after'|'movie'|'battle_state'|'key'|'gamepad'|'hit'|'death'|'revive'|'zone_changed'|'weather_changed'|'language_changed'|'character_changed'|'fishing_result'|'loot_pickup'|'skill_learned'|'skill_reset'|'pet_summoned'|'quest_dialogue'|'journal_unlocked'|'minigame_record'|'boss_rush_event'|'combat_damage'|'weapon_draw'|'attack_hit'|'kill'|'just_action'|'groggy_changed'|'buff_applied'|'buff_removed'|'interaction_request'|'interaction_received'|'interaction_result'

---@class CdalRule # Native Lua API 3; removed on stop, error or reload. Methods return true or nil and a reason.
local rule = {}

---Replace an operation's value (or a ret rule's return value). Native API 3.
---@param index integer # One-based.
---@param value BsxRuleValue
function rule:set(index, value) end

---Replace a condition's comparison value. Native API 3.
---@param index integer # One-based.
---@param value BsxRuleValue
function rule:when(index, value) end

---Pause or resume this rule without removing its hook. Native API 3.
---@param enabled boolean
function rule:enable(enabled) end

---Count executions where all conditions held. Native API 3.
---@return number hits
function rule:hits() end

---Whether the rule is installed and enabled. Native API 3.
---@return boolean active
function rule:active() end

---Remove this rule's hook now. Native API 3.
function rule:remove() end

---@class CdalPack # Safe Lua API 1+; native scripts receive lightuserdata addresses.
local pack = {}

---Read a declared pack site's address, or nil and a reason. Safe, Lua API 1+.
---@param site string
---@return BsxAddress? address
---@return string? reason
function pack:address(site) end

---Read a declared pack site's status, or nil and a reason for an unknown site. Safe, Lua API 1+.
---@param site string
---@return string? status
---@return string? reason
function pack:status(site) end

---@class BsxConfig
config = {}

---Read a integer from the settings snapshot; missing or malformed values use the default. Safe, Lua API 1+.
---@param section string
---@param key string
---@param default? integer # Defaults to 0.
---@return integer value
function config.int(section, key, default) end

---Read a finite number from the settings snapshot; missing or malformed values use the default. Safe, Lua API 1+.
---@param section string
---@param key string
---@param default? number # Defaults to 0.
---@return number value
function config.float(section, key, default) end

---Read a boolean from the settings snapshot; missing or malformed values use the default. Safe, Lua API 1+.
---@param section string
---@param key string
---@param default? boolean # Defaults to false.
---@return boolean value
function config.bool(section, key, default) end

---Read a string from the settings snapshot; missing or malformed values use the default. Safe, Lua API 1+.
---@param section string
---@param key string
---@param default? string # Defaults to an empty string.
---@return string value
function config.string(section, key, default) end

---Update an INI entry in the in-memory settings snapshot and persist buffer (`settings.ini` is written only when `config.save()` runs). Safe, Lua API 4+.
---@param section string # Nonempty section name or empty string for top-level keys; must not contain newlines, `[`, `]`, `=`, or control characters.
---@param key string # Nonempty key name without newlines, `[`, `]`, `=`, or control characters.
---@param value string|number|boolean # Stored as UTF-8 INI value without newlines or NULs.
function config.set(section, key, value) end

---Write buffered `config.set` changes losslessly to this script's `settings.ini` (preserving comments and unrelated keys, without triggering hot-reload). Safe, Lua API 4+; unavailable in the console.
---@return boolean? ok
---@return string? reason
function config.save() end

---@class BsxMemory
mem = {}

---Read a guarded unsigned 8-bit value, or nil and a reason. Safe, Lua API 1+.
---@param address BsxAddress
---@return integer? value
---@return string? reason
function mem.read_u8(address) end

---Read a guarded unsigned 32-bit value, or nil and a reason. Safe, Lua API 1+.
---@param address BsxAddress
---@return integer? value
---@return string? reason
function mem.read_u32(address) end

---Read a guarded unsigned 64-bit value as exact decimal text, or nil and a reason. Safe, Lua API 1+.
---@param address BsxAddress
---@return string? value
---@return string? reason
function mem.read_u64(address) end

---Read a guarded float, or nil and a reason. Safe, Lua API 1+.
---@param address BsxAddress
---@return number? value
---@return string? reason
function mem.read_f32(address) end

---Read a guarded pointer as an exact number (zero for null), or nil and a reason. Safe, Lua API 1+.
---@param address BsxAddress
---@return integer? value
---@return string? reason
function mem.read_ptr(address) end

---Write a unsigned 8-bit value to guarded writable non-executable memory. Native Lua API 3 only.
---@param address BsxAddress
---@param value integer
---@return boolean? ok # True, or nil and a reason.
---@return string? reason
function mem.write_u8(address, value) end

---Write a unsigned 16-bit value to guarded writable non-executable memory. Native Lua API 3 only.
---@param address BsxAddress
---@param value integer
---@return boolean? ok # True, or nil and a reason.
---@return string? reason
function mem.write_u16(address, value) end

---Write a unsigned 32-bit value to guarded writable non-executable memory. Native Lua API 3 only.
---@param address BsxAddress
---@param value integer
---@return boolean? ok # True, or nil and a reason.
---@return string? reason
function mem.write_u32(address, value) end

---Write a unsigned 64-bit value (decimal text preserves all bits) to guarded writable non-executable memory. Native Lua API 3 only.
---@param address BsxAddress
---@param value integer|string
---@return boolean? ok # True, or nil and a reason.
---@return string? reason
function mem.write_u64(address, value) end

---Compare-and-exchange on aligned writable non-executable memory: writes new only if the u32 still holds expected. Native Lua API 3 only.
---@param address BsxAddress
---@param expected integer
---@param new integer
---@return boolean? swapped # True; false and the value found; or nil and a reason.
---@return number|string? found_or_reason
function mem.cas_u32(address, expected, new) end

---Compare-and-exchange on aligned writable non-executable memory: writes new only if the u64 still holds expected (decimal text keeps all bits). Native Lua API 3 only.
---@param address BsxAddress
---@param expected integer|string
---@param new integer|string
---@return boolean? swapped # True; false and the value found as decimal text; or nil and a reason.
---@return string? found_or_reason
function mem.cas_u64(address, expected, new) end

---Write a finite float to guarded writable non-executable memory. Native Lua API 3 only.
---@param address BsxAddress
---@param value number
---@return boolean? ok # True, or nil and a reason.
---@return string? reason
function mem.write_f32(address, value) end

---Write a pointer as an exact number, decimal text or lightuserdata to guarded writable non-executable memory. Native Lua API 3 only.
---@param address BsxAddress
---@param value integer|string|lightuserdata
---@return boolean? ok # True, or nil and a reason.
---@return string? reason
function mem.write_ptr(address, value) end

---@class BsxFs
local fs = {}

---Read a file inside this script's data folder; denied operations raise an error. Safe, Lua API 1+.
---@param path string
---@return string contents
function fs.read(path) end

---Write a file inside this script's data folder; denied operations raise an error. Safe, Lua API 1+.
---@param path string
---@param contents string
---@return boolean ok # True on success.
function fs.write(path, contents) end

---Return whether a path exists inside this script's data folder (`data/...`). Safe, Lua API 4+.
---@param path string
---@return boolean exists
function fs.exists(path) end

---List filenames or child directories under a path in this script's data folder (`''` or `'subdir'`). Safe, Lua API 4+.
---@param path? string
---@return string[] entries
function fs.list(path) end

---Delete a file or empty directory inside this script's data folder. Safe, Lua API 4+.
---@param path string
---@return boolean deleted
function fs.delete(path) end

---Create a directory inside this script's data folder. Safe, Lua API 4+.
---@param path string
---@return boolean created
function fs.mkdir(path) end

---@class BsxJson
local json = {}

---Encode a plain-data Lua value (`nil`, boolean, finite number, string, array, or string-keyed table) to JSON; returns nil and a reason on cycles or unsupported types. Safe, Lua API 4+.
---@param value any
---@param opts? { pretty?: boolean }
---@return string? json_text
---@return string? reason
function json.encode(value, opts) end

---Decode a bounded JSON string (<= 256 KiB, depth <= 16) into Lua values; returns nil and a reason on malformed input. Safe, Lua API 4+.
---@param text string
---@return any value
---@return string? reason
function json.decode(text) end

---@class BsxSave
local save = {}

---Read per-save data; nil alone means absent, nil and a reason means unavailable. Safe, Lua API 3; CoSave and WorldReady must be enabled.
---@param key string
---@return string|number|nil value
---@return string? reason
function save.get(key) end

---Update per-save data in memory; this does not start or guarantee a game save. Safe, Lua API 3.
---@param key string
---@param value string|number # Bounded string or finite number.
---@return boolean? ok # True, or nil and a reason.
---@return string? reason
function save.set(key, value) end

---@class BsxHandle # Returned by subscription and bus helpers on Lua API 4+.
local handle = {}

---Cancel this callback, hotkey, timer, bus, audio voice, or tween handle (idempotent). Lua API 4+.
---@return boolean cancelled # True if cancelled by this call; false if already inactive.
function handle:off() end

---Alias for `handle:off()` (useful for `bsx.audio` voice and `bsx.tween` handles). Safe, Lua API 4+.
---@return boolean cancelled
function handle:stop() end

---Alias for `handle:off()` (useful for `bsx.audio` voice and `bsx.tween` handles). Safe, Lua API 4+.
---@return boolean cancelled
function handle:cancel() end

---Return whether this registration is still active. Lua API 4+.
---@return boolean active
function handle:active() end

---@class BsxBus # Cross-script plain-data bus on FRAME (Lua API 4+; absent from console).
local bus = {}

---Subscribe to plain-data messages emitted on topic; runs on FRAME. Lua API 4+.
---@param topic string # 1..64 ASCII characters in A-Z, a-z, 0-9, ., _, :, -.
---@param callback fun(payload: any, topic: string)
---@return BsxHandle handle
function bus.on(topic, callback) end

---Queue a plain-data message for FRAME delivery to all active subscribers of topic. Lua API 4+.
---@param topic string
---@param payload? any # nil, boolean, finite number, string (<=4096B), or plain acyclic tables.
---@return integer? subscribers # Current subscriber count when queued; nil and reason if queue full.
---@return string? reason
function bus.emit(topic, payload) end

---Register a named request provider callable by other scripts on FRAME (an uncaught error in `handler` disables the provider script until reload; use `pcall` inside `handler` for recoverable errors). Lua API 4+.
---@param name string # 1..64 ASCII characters in A-Z, a-z, 0-9, ., _, :, -.
---@param handler fun(payload: any): any
---@return BsxHandle? handle # Handle on success; nil and reason on duplicate.
---@return string? reason
function bus.provide(name, handler) end

---Invoke a named provider synchronously on FRAME within both scripts' budgets and fault boundaries (`false, reason` if the provider throws, disabling that provider script until reload). Lua API 4+.
---@param name string
---@param payload? any
---@return boolean ok
---@return any result_or_reason
function bus.call(name, payload) end

---@class BsxModInfo
---@field folder string
---@field name string
---@field version string
---@field state string
---@field exports string[]

---@class BsxMods # Lua API 4+ active-mod discovery & exported function proxies.
local mods = {}

---List all currently running (`state == 'on'`) BSX Lua mods and their exported function names. Safe, Lua API 4+.
---@return BsxModInfo[] mods
function mods.list() end

---Return a read-only proxy table wrapping a running mod's `bsx.export` functions, or nil and a reason. Safe, Lua API 4+.
---@param folder string # Script folder name (e.g. a dependency in `script.json` `"requires"`).
---@return table<string, fun(...): any>? proxy
---@return string? reason
function mods.get(folder) end

---@class BsxAudioOptions
---@field volume? number # Playback gain in `0.0..4.0` (default `1.0`).
---@field pitch? number # Playback pitch ratio in `0.25..4.0` (default `1.0`).
---@field loop? boolean # Loop playback until stopped or unloaded (default `false`).

---@class BsxAudio # Script-local WAV audio playback helpers (Lua API 4+; absent from console).
local audio = {}

---Play a PCM WAV file relative to this script's `data/` folder. Returns a stoppable handle on success, or nil and reason. Safe, Lua API 4+.
---@param rel_path string # Relative `.wav` path under this script's `data/` folder.
---@param opts? BsxAudioOptions
---@return BsxHandle? handle
---@return string? reason
function audio.play(rel_path, opts) end

---Stop all active audio voices owned by this script. Safe, Lua API 4+.
---@return boolean stopped
function audio.stop_all() end

---Read the BSX Lua audio master volume (`0.0..1.0`). Safe, Lua API 4+.
---@return number volume
function audio.master_volume() end

---Set the BSX Lua audio master volume clamped to `0.0..1.0`. Safe, Lua API 4+.
---@param volume number
---@return number clamped
function audio.set_master_volume(volume) end

---@alias BsxTweenEase 'linear'|'in_quad'|'out_quad'|'in_out_quad'|'in_cubic'|'out_cubic'|'in_out_cubic'|'smoothstep'

---@class BsxTweenOptions
---@field ease? BsxTweenEase # Easing curve name (default `'linear'`).
---@field on_update fun(value: number|table, progress: number)
---@field on_done? fun()

---@class BsxTween # Bounded frame-stepped scalar and table interpolators (Lua API 4+; absent from console).
local tween = {}

---Animate a number or numeric-field table (`<= 32` keys) over `duration_sec` (`0..3600`). Returns a cancellable handle or nil and reason. Safe, Lua API 4+.
---@param from number|table
---@param to number|table
---@param duration_sec number # Finite duration in `0..3600` seconds.
---@param on_update_or_opts fun(value: number|table, progress: number)|BsxTweenOptions
---@param on_done? fun()
---@return BsxHandle? handle
---@return string? reason
function tween.to(from, to, duration_sec, on_update_or_opts, on_done) end

---Cancel all active tweens created by this script. Safe, Lua API 4+.
---@return boolean cleared
function tween.cancel_all() end

---@class BsxMemoryInfo
---@field working_set_mb number # Current process working set in MiB.
---@field peak_working_set_mb number # Peak process working set in MiB.
---@field private_mb number # Committed private bytes in MiB.
---@field system_total_mb number # Total physical system RAM in MiB.
---@field system_avail_mb number # Available physical system RAM in MiB.
---@field system_load_pct integer # Windows physical memory load percentage (`0..100`).
---@field window_focused boolean # True when a window owned by this process is currently in the foreground.
---@field cooldown_remaining_sec number # Seconds remaining on the global 30 s trim cooldown (`0` when ready).
---@field trim_in_progress boolean # True while the background working-set trim worker is running.
---@field last_trim_seq integer # Monotonic counter incremented each time an asynchronous trim completes.
---@field last_trim_before_mb number # Working set in MiB captured when the most recent completed trim started.
---@field last_trim_after_mb number # Working set in MiB captured immediately after the most recent completed trim finished.
---@field last_trim_freed_mb number # Working set reduction in MiB from the most recent completed trim.

---@class BsxMemoryTrimResult
---@field before_mb number # Process working set before trimming in MiB.
---@field after_mb number # Working set snapshot at queue time (`pending = true`) or final working set after completion.
---@field freed_mb number # Working set reduction in MiB (`0` while `pending = true`; read `info().last_trim_freed_mb` once done).
---@field cooldown_sec integer # Host-enforced global cooldown in seconds (`30`).
---@field pending boolean # True because trimming runs asynchronously off `FRAME`; poll `bsx.memory.info()` for `last_trim_seq` / `trim_in_progress`.

---@class BsxProcessMemory # Safe-tier process working-set inspection and cooldown-guarded trim (Lua API 7+; absent from console).
local memory = {}

---Query current process working set, private bytes, physical RAM availability, foreground focus, and trim cooldown/worker status. Safe, Lua API 7+.
---@return BsxMemoryInfo? info
---@return string? reason
function memory.info() end

---Queue an asynchronous working-set trim (`SetProcessWorkingSetSize(-1, -1)`) on a host worker thread so `FRAME` never blocks or exceeds the callback time budget, enforcing a process-wide 30 s cooldown across all scripts. Poll `bsx.memory.info().last_trim_seq` / `trim_in_progress` for final after/freed MB. Safe, Lua API 7+.
---@return BsxMemoryTrimResult? result
---@return string? reason
function memory.trim() end

---@class BsxSystemInfo
---@field viewport_w integer # Game window client width in pixels (or primary screen width if headless).
---@field viewport_h integer # Game window client height in pixels (or primary screen height if headless).
---@field fps number # Smoothed frames per second measured across up to the last 120 `FRAME` boundaries.
---@field frame_ms number # Average frame interval in milliseconds across up to the last 120 frames.
---@field fps_1pct_low number # 1% low FPS estimate (1000 / 99th-percentile frame time) over recent frames.
---@field uptime_sec number # Elapsed runtime seconds since BSX Lua started.
---@field frame_count integer # Total `FRAME` callbacks seen since startup.
---@field window_focused boolean # True when a window owned by this process is currently in the foreground.
---@field monitor_hz integer # Current display refresh rate in Hz (0 if unavailable).

---@class BsxSystem # Safe-tier viewport, frame-pacing telemetry, and clipboard helpers (Lua API 7+; absent from console).
local system = {}

---Query game viewport dimensions, FPS / 1% low / frame-time telemetry, uptime, focus, and display refresh rate. Safe, Lua API 7+.
---@return BsxSystemInfo info
function system.info() end

---Copy UTF-8 text (up to 64 KiB, NUL-free) to the Windows clipboard via CF_UNICODETEXT; returns true or nil and a reason. Safe, Lua API 7+.
---@param text string
---@return boolean? ok
---@return string? reason
function system.copy_text(text) end

---Read UTF-8 text (up to 64 KiB) from the Windows clipboard via CF_UNICODETEXT; returns the string or nil and a reason. Safe, Lua API 7+.
---@return string? text
---@return string? reason
function system.paste_text() end

---@class Bsx
---@field api_version integer # Running native BSX interface version.
---@class BsxLocaleInfo
---@field code string # Canonical 15-language game code ("ENG", "GER", "SPA-ES", "ARA", etc.).
---@field native_name string # UTF-8 native display name (e.g. "Deutsch").
---@field source 'default'|'game'|'override' # Active language source.
---@field is_rtl boolean # True for right-to-left languages ("ARA").

---@class BsxLanguageEntry
---@field code string # Canonical game language code.
---@field native_name string # UTF-8 native display name.
---@field is_rtl boolean # True for right-to-left languages.

---@class BsxI18nLoadOptions
---@field dir? string # Static subfolder inside the script folder (default "locales").
---@field fallbacks? table<string, string|string[]> # Optional per-code fallback chain before "ENG".

---@class BsxI18nTranslator
---@field t fun(key: string, vars_or_fallback?: table<string, string|number|boolean>|string, fallback?: string): string
---@field list fun(keys: string[], vars?: table<string, string|number|boolean>): string[]
---@field language fun(): string, BsxLocaleInfo
---@field is_rtl fun(): boolean
---@overload fun(key: string, vars_or_fallback?: table<string, string|number|boolean>|string, fallback?: string): string

---@class BsxI18n
local i18n = {}

---Return the active canonical language code ("ENG".."ARA") and metadata table. Safe, Lua API 4+.
---@return string code
---@return BsxLocaleInfo info
function i18n.language() end

---Return true when the active language is right-to-left ("ARA"). Safe, Lua API 4+.
---@return boolean rtl
function i18n.is_rtl() end

---Return all 15 supported Crimson Desert languages with canonical codes, native names, and RTL flags. Safe, Lua API 4+.
---@return BsxLanguageEntry[] languages
function i18n.languages() end

---Load static read-only translation catalogs from `<script>/locales/<CODE>.json` (or an inline table `{ ENG = {...}, ... }`) and return a callable translator handle that auto-reloads on language changes. Safe, Lua API 4+.
---@param dir_or_table? string|table<string, table<string, string>>|BsxI18nLoadOptions
---@param opts? BsxI18nLoadOptions
---@return BsxI18nTranslator translator
function i18n.load(dir_or_table, opts) end

---Look up a key in this script's most recently loaded i18n catalog with `{name}` substitution and English/key fallback. Safe, Lua API 4+.
---@param key string
---@param vars_or_fallback? table<string, string|number|boolean>|string
---@param fallback? string
---@return string text
function i18n.t(key, vars_or_fallback, fallback) end

---Subscribe to live language changes (equivalent to `bsx.on("language_changed", fn)`). Safe, Lua API 4+.
---@param callback fun(e: BsxLanguageChangedEvent)
---@return BsxHandle handle
function i18n.on_change(callback) end

---@field lua_api integer # This script's selected Lua API.
---@field dev_mode boolean # True when [Lua] DevMode=1 (Lua API 4+).
---@field fs BsxFs
---@field json BsxJson # Deterministic JSON encoder/decoder (Lua API 4+).
---@field i18n BsxI18n # Multi-language localization helpers (Lua API 4+; Safe tier).
---@field save BsxSave # Lua API 3; calls can refuse until the service is ready.
---@field bus BsxBus # Lua API 4+; absent from console.
---@field mods BsxMods # Lua API 4+; absent from console.
---@field ui BsxUi # Lua API 4+; absent from console.
---@field draw BsxDraw # Lua API 4+; absent from console.
---@field audio BsxAudio # Lua API 4+; absent from console.
---@field tween BsxTween # Lua API 4+; absent from console.
---@field memory BsxProcessMemory # Lua API 7+; absent from console.
---@field system BsxSystem # Lua API 7+; absent from console.
---@field config BsxConfig # Same table as global config.
---@field mem BsxMemory # Same table as global mem.
bsx = {}
---@type BsxI18n
bsx.i18n = {}
---@type BsxBus
bsx.bus = {}
---@type BsxAudio
bsx.audio = {}
---@type BsxTween
bsx.tween = {}
---@type BsxProcessMemory
bsx.memory = {}
---@type BsxSystem
bsx.system = {}

---@class BsxUiPanel # Retained overlay panel handle (Lua API 4+; up to 4 per script, 32 widgets).
local ui_panel = {}

---Append a text line to the panel and return its widget ID.
---@param text string # At most 512 UTF-8 bytes, NUL-free (overflows cleanly past 127 bytes in BSX.Lua.UI/5).
---@return integer widget_id
function ui_panel:text(text) end

---Append a horizontal separator and return its widget ID.
---@return integer widget_id
function ui_panel:separator() end

---Append a button and return its widget ID; callback runs on FRAME.
---@param label string # Nonempty UTF-8 label, at most 127 bytes.
---@param callback fun()
---@return integer widget_id
function ui_panel:button(label, callback) end

---Append a checkbox and return its widget ID; callback receives the new boolean on FRAME.
---@param label string # Nonempty UTF-8 label, at most 127 bytes.
---@param initial boolean
---@param callback fun(checked: boolean)
---@return integer widget_id
function ui_panel:checkbox(label, initial, callback) end

---Append a float slider and return its widget ID; callback receives the new value on FRAME.
---@param label string # Nonempty UTF-8 label, at most 127 bytes.
---@param min number
---@param max number # Finite, strictly greater than min.
---@param initial number
---@param callback fun(value: number)
---@return integer widget_id
function ui_panel:slider(label, min, max, initial, callback) end

---Update the label/text of an existing widget on this panel (or overlay text for progress).
---@param widget_id integer
---@param text string # At most 127 UTF-8 bytes, NUL-free.
---@return boolean updated
function ui_panel:set_text(widget_id, text) end

---Update the value of a checkbox (boolean), slider/progress/combo (number), or input_text (string) widget on this panel.
---@param widget_id integer
---@param value boolean|number|string
---@return boolean updated
function ui_panel:set_value(widget_id, value) end

---Replace the item list of an existing combo, listbox, or table header widget on this panel and optionally set its 1-based selected index (or 0 to clear listbox selection).
---@param widget_id integer
---@param items (string|BsxListboxItem)[] # Combo: 1..64 labels (<= 2048 bytes total). Table: up to column count headers (<= 2048 bytes total). Listbox: 0..2048 labels or `{ label, category }` tables (<= 128 KiB).
---@param selected_index? integer # Optional 1-based selected index (or 0 for listbox).
---@return boolean updated
function ui_panel:set_items(widget_id, items, selected_index) end

---Update this panel's displayed title in place without recreating it. Safe, Lua API 4+.
---@param title string # Nonempty UTF-8 title, at most 127 bytes.
---@return boolean updated
function ui_panel:set_title(title) end

---Keep the next widget on the same horizontal line as the previous widget.
---@return integer widget_id
function ui_panel:same_line() end

---Append a progress bar (fraction in 0..1, optional overlay text) and return its widget ID.
---@param fraction number # Finite number clamped to 0..1.
---@param overlay_text? string # At most 127 UTF-8 bytes, NUL-free.
---@return integer widget_id
function ui_panel:progress(fraction, overlay_text) end

---Append a combo dropdown and return its widget ID; callback receives (index, item) on FRAME.
---@param label string # Nonempty UTF-8 label, at most 127 bytes.
---@param items string[] # Nonempty item labels (1..64), total serialized size <= 2048 bytes.
---@param initial_index integer # 1-based selected index.
---@param callback fun(index: integer, item: string)
---@return integer widget_id
function ui_panel:combo(label, items, initial_index, callback) end

---Append a single-line text input submitted on Enter (or on every edit when `opts.live` is true on `BSX.Lua.UI/5+`); callback runs on FRAME.
---@param label string # Nonempty UTF-8 label, at most 127 bytes.
---@param initial_text string # Initial buffer text, at most 127 UTF-8 bytes, NUL-free.
---@param callback fun(text: string)
---@param opts? boolean|{ live?: boolean } # When true / `{ live = true }`, invoke callback on live text changes.
---@return integer widget_id
function ui_panel:input_text(label, initial_text, callback, opts) end

---Append a click-to-capture hotkey picker (`Esc` cancels, `Backspace` clears to `""`) and return its widget ID; optional callback runs on FRAME when changed.
---@param label string # Nonempty UTF-8 label, at most 127 bytes.
---@param current_key string # Current chord string (e.g. `"f7"`, `"ctrl+shift+h"`, `"numpad9"`, `"mouse4"`, `"pad_a"` with `Gamepad=1`), at most 63 bytes.
---@param callback? fun(key: string)
---@return integer widget_id
function ui_panel:hotkey(label, current_key, callback) end

---Start a collapsible section (paired with end_section) and return its widget ID.
---@param label string # Nonempty UTF-8 header label, at most 127 bytes.
---@param default_open? boolean # Default true.
---@return integer widget_id
function ui_panel:section(label, default_open) end

---End the most recent collapsible section on this panel.
---@return integer widget_id
function ui_panel:end_section() end

---@class BsxColorRgba
---@field r number # Red channel in 0..1.
---@field g number # Green channel in 0..1.
---@field b number # Blue channel in 0..1.
---@field a number # Alpha channel in 0..1.
---@field hex string # Uppercase #RRGGBBAA string.

---Add an ImGui RGBA color picker widget (`ColorEdit4`) to this panel (BSX.Lua.UI/3+).
---@param label string
---@param default_color? BsxColor
---@param callback? fun(color: BsxColorRgba, hex: string)
---@return integer widget_id
function ui_panel:color(label, default_color, callback) end

---Begin a tab bar container on this panel (pair with `end_tab_bar`).
---@param id_label string
---@return integer widget_id
function ui_panel:begin_tab_bar(id_label) end

---Begin a tab item inside the active tab bar (pair with `end_tab`).
---@param label string
---@return integer widget_id
function ui_panel:tab(label) end

---End the current tab item.
---@return integer widget_id
function ui_panel:end_tab() end

---End the current tab bar.
---@return integer widget_id
function ui_panel:end_tab_bar() end

---Begin a scrollable child region (`BSX.Lua.UI/4`; pair with `end_child`).
---@param id_label string # Nonempty UTF-8 child ID, at most 127 bytes.
---@param height? number # Height in `0..4096` pixels (0 = auto-fit).
---@param border? boolean # Show border around child region (default true).
---@return integer widget_id
function ui_panel:begin_child(id_label, height, border) end

---End the current child region.
---@return integer widget_id
function ui_panel:end_child() end

---Begin an ImGui table container with 1..8 columns (`BSX.Lua.UI/4`; pair with `end_table`).
---@param id_label string # Nonempty UTF-8 table ID, at most 127 bytes.
---@param columns integer # Column count `1..8`.
---@param headers? string[] # Optional column header strings.
---@return integer widget_id
function ui_panel:begin_table(id_label, columns, headers) end

---Advance to the next row inside the active table (`BSX.Lua.UI/4`).
---@return integer widget_id
function ui_panel:table_row() end

---Advance column and render cell text inside the active table (`BSX.Lua.UI/4`).
---@param text? string
---@return integer widget_id
function ui_panel:table_cell(text) end

---End the current table container.
---@return integer widget_id
function ui_panel:end_table() end

---Begin a collapsible tree node (`BSX.Lua.UI/4`; pair with `end_tree`).
---@param label string
---@param default_open? boolean
---@return integer widget_id
function ui_panel:tree(label, default_open) end

---End the current tree node.
---@return integer widget_id
function ui_panel:end_tree() end

---Add a drag-float numeric widget (`BSX.Lua.UI/4`); callback receives updated float on FRAME.
---@param label string
---@param initial number
---@param speed_or_cb? number|fun(value: number)
---@param min? number
---@param max? number
---@param callback? fun(value: number)
---@return integer widget_id
function ui_panel:drag_float(label, initial, speed_or_cb, min, max, callback) end

---Render colored text using RGBA floats/0..255 or a color table/hex (`BSX.Lua.UI/4`).
---@param text string
---@param r_or_color? number|BsxColor
---@param g? number
---@param b? number
---@param a? number
---@return integer widget_id
function ui_panel:colored_text(text, r_or_color, g, b, a) end

---Add a multi-line editable text box (`BSX.Lua.UI/4`); callback receives edited text on FRAME.
---@param label string
---@param initial_text string
---@param height_or_cb? number|fun(text: string)
---@param callback? fun(text: string)
---@return integer widget_id
function ui_panel:multiline(label, initial_text, height_or_cb, callback) end

---Attach a hover tooltip to the previous widget (`BSX.Lua.UI/4`).
---@param text string
---@return integer widget_id
function ui_panel:tooltip(text) end

---@class BsxListboxItem
---@field label string # Nonempty item label, at most 127 UTF-8 bytes.
---@field category? string # Optional category filter tag, at most 63 UTF-8 bytes.

---@class BsxListboxOptions
---@field selected? integer # Initial 1-based selected index (or 0 for none).
---@field height? number # Scrollable child height in 80..800 pixels (default 220).
---@field searchable? boolean # Show built-in live Search input and Category filter (default true).

---Add a high-capacity searchable, category-filtered listbox (`BSX.Lua.UI/5+`; up to 2048 items / 128 KiB); callback receives `(index, label, category)`.
---@param label string # Nonempty UTF-8 label, at most 127 bytes.
---@param items (string|BsxListboxItem)[] # Array of item strings or `{ label, category }` entries.
---@param opts_or_cb? BsxListboxOptions|fun(index: integer, label: string, category?: string)
---@param callback? fun(index: integer, label: string, category?: string)
---@return integer widget_id
function ui_panel:listbox(label, items, opts_or_cb, callback) end

---Set the ImGui item width for the next widget on this panel (`BSX.Lua.UI/5+`; `-1` fills remaining width).
---@param width number # Pixel width in `-1..2048`.
---@return integer widget_id
function ui_panel:set_next_width(width) end

---@alias BsxUiColorTarget 'text'|'button'|'child_bg'|'frame_bg'|'header'|'text_disabled'|'button_hovered'|'button_active'|'header_hovered'|'header_active'|'border'

---Push an ImGui style color override for subsequent widgets on this panel (`BSX.Lua.UI/5+`; auto-unwound at panel end).
---@param target BsxUiColorTarget
---@param color BsxColor
---@return integer widget_id
function ui_panel:push_color(target, color) end

---Pop 1..16 pushed ImGui style colors on this panel (`BSX.Lua.UI/5+`).
---@param count? integer # Count in `1..16`, default `1`.
---@return integer widget_id
function ui_panel:pop_color(count) end

---@class BsxPanelTheme
---@field accent? BsxColor # Primary accent color (buttons/hovered states).
---@field child_bg? BsxColor # Scrollable child background color.
---@field bg? BsxColor # Alias for `child_bg`.
---@field frame_bg? BsxColor # Input/combo/slider frame background color.
---@field text? BsxColor # Primary text color.
---@field border? BsxColor # Border color.
---@field header? BsxColor # Section/selectable header color.

---Configure a per-panel color theme (`BSX.Lua.UI/5+`; nil clears theme; consumes 0 widget slots).
---@param theme? BsxPanelTheme
---@return boolean updated
function ui_panel:set_theme(theme) end

---Remove all widgets from this panel.
---@return boolean cleared
function ui_panel:clear() end

---Configure or toggle pinned mini HUD behavior for this panel (visible even when the main overlay menu is closed).
---@param pinned boolean # True to show as an always-on HUD panel, false for normal menu-only panel.
---@param alpha? number # Optional background alpha in 0..1.
---@param x? number # Optional initial/updated screen X coordinate (-1..16384).
---@param y? number # Optional initial/updated screen Y coordinate (-1..16384).
---@return boolean updated
function ui_panel:set_hud(pinned, alpha, x, y) end

---Toggle solo HUD mode for this panel (when true, hides the main BSX overlay window while open so this floating panel has the screen). Promoting a docked panel with `set_solo(true)` also pops it out as a floating HUD panel.
---@param solo boolean # True to enable solo mode, false to show the main BSX window normally.
---@return boolean updated
function ui_panel:set_solo(solo) end

---Remove this panel from the overlay.
---@return boolean removed
function ui_panel:remove() end

---Report whether this panel is still active.
---@return boolean active
function ui_panel:active() end

---@class BsxHudOptions
---@field pinned? boolean # Default true for bsx.ui.hud.
---@field solo? boolean # When true, hides the main BSX overlay window while open (default false; defaults alpha to 0.94 when omitted).
---@field hide_when_closed? boolean # When true, hides this HUD panel while the overlay is closed instead of pinning it over gameplay (default false).
---@field alpha? number # Background opacity in 0..1 (defaults to 0.94 for solo panels, 0.45 otherwise).
---@field x? number # Initial screen X position (-1..16384).
---@field y? number # Initial screen Y position (-1..16384).
---@field w? number # Optional initial window width in pixels (0 for auto-resize, or 120..4096 for a resizable floating window).
---@field h? number # Optional initial window height in pixels (0 for auto-resize, or 80..4096 for a resizable floating window).

---@class BsxUi # Bounded retained overlay panels for scripts (Lua API 4+; absent from console).
local ui = {}

---Create a retained script panel visible in the BSX Overlay; returns a panel handle. Lua API 4+.
---@param title string # Nonempty UTF-8 title, at most 127 bytes.
---@return BsxUiPanel panel
function ui.panel(title) end

---@class BsxToastOptions
---@field level? 'info'|'ok'|'warn' # Visual accent level (default `'info'`).
---@field duration_ms? number # Visibility duration in milliseconds (clamped `500..15000`, default `3500`).

---Create a retained HUD panel pinned on screen by default; returns a panel handle. Lua API 4+.
---@param title string # Nonempty UTF-8 title, at most 127 bytes.
---@param opts? BsxHudOptions
---@return BsxUiPanel panel
function ui.hud(title, opts) end

---@class BsxUiMouseState
---@field x number # Cursor client X coordinate in pixels.
---@field y number # Cursor client Y coordinate in pixels.
---@field left boolean # Left mouse button held while game window is focused.
---@field right boolean # Right mouse button held while game window is focused.
---@field middle boolean # Middle mouse button held while game window is focused.
---@field shift boolean # Shift modifier held while game window is focused.
---@field ctrl boolean # Ctrl modifier held while game window is focused.
---@field alt boolean # Alt modifier held while game window is focused.
---@field viewport_w number # Current overlay viewport width in pixels.
---@field viewport_h number # Current overlay viewport height in pixels.
---@field overlay_open boolean # Whether BSX Overlay is open (`BSX.Overlay.State/2` or `BSX.Overlay.State/1`).
---@field external_menu_open boolean # Whether an external menu bridge reports open (`BSX.ExternalMenu.State/1`).
---@field ui_hovered boolean # Whether an overlay window/widget currently hovers or captures the pointer.
---@field focused boolean # Whether the game window is currently focused in the foreground.

---Show a fading corner toast notification in BSX Overlay (`"BSX.Lua.Toast/1"`). Safe, Lua API 4+.
---@param message string # Nonempty UTF-8 toast text, up to 160 bytes.
---@param opts? BsxToastOptions
function ui.toast(message, opts) end

---Read overlay-aware cursor coordinates, mouse buttons, modifier keys, hover, and external menu state. Safe, Lua API 4+.
---@return BsxUiMouseState state
function ui.mouse() end

---@class BsxMcmOptions
---@field title string Panel window or HUD title (required, 1..63 UTF-8 bytes).
---@field section? string Default settings.ini section name when items omit `section` (default `'Main'`).
---@field hud? boolean When true, create a pinned `bsx.ui.hud` instead of a panel in the Mods tab.
---@field pinned? boolean Pin HUD when `hud = true`.
---@field alpha? number HUD background alpha `0.0..1.0` when `hud = true`.
---@field x? number Initial HUD X position in pixels when `hud = true`.
---@field y? number Initial HUD Y position in pixels when `hud = true`.
---@field theme? BsxPanelTheme Optional per-panel theme applied via `panel:set_theme` (`BSX.Lua.UI/5+`).

---@class BsxMcmItem
---@field type 'section'|'separator'|'text'|'button'|'checkbox'|'slider'|'combo'|'listbox'|'hotkey'|'input_text'|'color' Widget type.
---@field label? string Display label (defaults to `key` or option index).
---@field key? string `settings.ini` key name for stateful controls and controller access.
---@field section? string Override INI section for this item (defaults to `opts.section` or `'Main'`).
---@field default? boolean|number|string|BsxColor Initial/reset default value when not present in `settings.ini`.
---@field open? boolean Initial section open state for `type = 'section'` (default true).
---@field min? number Minimum value for `type = 'slider'` (default 0).
---@field max? number Maximum value for `type = 'slider'` (default 10).
---@field items? (string|BsxListboxItem)[] Option labels for `type = 'combo'` or `type = 'listbox'` (1-based index).
---@field width? number Optional width hint (`set_next_width`, `-1..2048`) applied before creating this item (`BSX.Lua.UI/5+`).
---@field live? boolean For `type = 'input_text'`, emit `on_change` on every keystroke (`BSX.Lua.UI/5+`).
---@field height? number Height for `type = 'listbox'` (`80..800`, default `200`).
---@field searchable? boolean Show search filter inside `type = 'listbox'` (default `true`).
---@field on_click? fun() Callback for `type = 'button'`.
---@field on_change? fun(value: any, extra?: any, category?: string) Callback invoked when value changes or is reset.

---@class BsxMcmController
---@field panel bsx_ui_panel Underlying `bsx.ui.panel` or `bsx.ui.hud` handle.
---@field get fun(key: string): any Read the current cached value for a schema item key.
---@field set fun(key: string, value: any): boolean Update widget + `settings.ini` cache + invoke `on_change`.
---@field reset fun() Restore all schema items to their configured `default` values.
---@field save fun(): boolean|nil, string? Persist `settings.ini` to disk (`config.save()`).
---@field rebuild fun(next_title_or_opts?: string|BsxMcmOptions, next_schema?: BsxMcmItem[]): boolean Rebuild widgets and title in place while preserving live values.
---@field language_handle? BsxHandle Event subscription handle when built via a builder function.

---Build a schema-driven Mod Configuration Menu backed by `settings.ini` with localized Reset Defaults / Save INI controls; accepts either `(title_or_opts, schema)` or a builder function `fun(): (string|BsxMcmOptions, BsxMcmItem[])` that auto-rebuilds on `language_changed`. Safe, Lua API 4+.
---@param title_or_opts string|BsxMcmOptions|fun(): (string|BsxMcmOptions, BsxMcmItem[]) Panel title, MCM options table, or live builder function.
---@param schema? BsxMcmItem[] Ordered list of section/control schema descriptors (omitted when passing a builder function).
---@return BsxMcmController
function ui.mcm(title_or_opts, schema) end

---@type BsxUi
bsx.ui = {}

---@alias BsxColor string|integer|{ [1]?: number, [2]?: number, [3]?: number, [4]?: number, r?: number, g?: number, b?: number, a?: number }

---@class BsxDraw
local draw = {}

---Clear all 2D draw primitives previously submitted by this script; Safe, Lua API 4+.
---@return boolean ok
function draw.clear() end

---Draw a 2D line on the foreground overlay canvas (even when the overlay window is closed); Safe, Lua API 4+.
---@param x1 number Start X in viewport pixels.
---@param y1 number Start Y in viewport pixels.
---@param x2 number End X in viewport pixels.
---@param y2 number End Y in viewport pixels.
---@param color? BsxColor `#RRGGBB`, `#RRGGBBAA`, `{r,g,b,a}`, `{[1]..[4]}`, or packed ABGR uint32 (default white).
---@param thickness? number Line thickness in `(0, 32]` pixels (default 1).
---@return boolean queued True while below per-script/global draw limits.
function draw.line(x1, y1, x2, y2, color, thickness) end

---Draw a 2D rectangle on the foreground overlay canvas; Safe, Lua API 4+.
---@param x number Top-left X in viewport pixels.
---@param y number Top-left Y in viewport pixels.
---@param width number Width in pixels.
---@param height number Height in pixels.
---@param color? BsxColor `#RRGGBB`, `#RRGGBBAA`, `{r,g,b,a}`, or packed ABGR uint32 (default white).
---@param filled? boolean Fill rectangle instead of drawing outline (default false).
---@param thickness? number Outline thickness in `(0, 32]` pixels when `filled` is false (default 1).
---@return boolean queued
function draw.rect(x, y, width, height, color, filled, thickness) end

---Draw a 2D circle on the foreground overlay canvas; Safe, Lua API 4+.
---@param x number Center X in viewport pixels.
---@param y number Center Y in viewport pixels.
---@param radius number Circle radius in `(0, 4096]` pixels.
---@param color? BsxColor `#RRGGBB`, `#RRGGBBAA`, `{r,g,b,a}`, or packed ABGR uint32 (default white).
---@param filled? boolean Fill circle instead of drawing outline (default false).
---@param thickness? number Outline thickness in `(0, 32]` pixels when `filled` is false (default 1).
---@return boolean queued
function draw.circle(x, y, radius, color, filled, thickness) end

---@alias BsxDrawFont '"default"'|'"sans"'|'"bold"'|'"impact"'|'"serif"'|'"mono"'|'"condensed"'|'"black"'|'"fantasy"'|'"cinematic"'|'"gothic"'|'"tactical"'|'"display"'|'"medieval"'|'"wide"'|'"clean"'|'"custom"'|0|1|2|3|4|5|6|7|8|9|10|11|12|13|14|15|16
---@alias BsxDrawTextStyle '"none"'|'"shadow"'|'"outline"'|'"heavy"'|'"heavy_outline"'|0|1|2|3

---@class BsxTextMetrics
---@field w number Estimated text width in pixels.
---@field h number Estimated text height in pixels.

---Draw 2D screen-space text on the foreground overlay canvas; Safe, Lua API 4+.
---@param x number Left X in viewport pixels.
---@param y number Top Y in viewport pixels.
---@param text string Text label (at most 127 UTF-8 bytes; control characters sanitized).
---@param color? BsxColor `#RRGGBB`, `#RRGGBBAA`, `{r,g,b,a}`, or packed ABGR uint32 (default white).
---@param font_scale? number Optional font scale multiplier in `[0.5, 4.0]` (default 1.0, requires `BSX.Lua.Draw/2`).
---@param font? BsxDrawFont Optional font family (`"default"`, `"sans"`, `"bold"`, `"impact"`, `"serif"`, `"mono"`, `"condensed"`, `"black"`, `"fantasy"`, `"cinematic"`, `"gothic"`, `"tactical"`, `"display"`, `"medieval"`, `"wide"`, `"clean"`, `"custom"`, requires `BSX.Lua.Draw/4`).
---@param style? BsxDrawTextStyle Optional text outline style (`"none"`, `"shadow"`, `"outline"`, `"heavy"`, requires `BSX.Lua.Draw/4`).
---@return boolean queued
function draw.text(x, y, text, color, font_scale, font, style) end

---Project a 3D world position via the active camera and draw a 2D label if visible and on screen; Safe, Lua API 4+.
---@param x number World X coordinate.
---@param y number World Y coordinate.
---@param z number World Z coordinate.
---@param text string Text label (at most 127 UTF-8 bytes).
---@param color? BsxColor `#RRGGBB`, `#RRGGBBAA`, `{r,g,b,a}`, or packed ABGR uint32 (default white).
---@param font_scale? number Optional font scale multiplier in `[0.5, 4.0]` (default 1.0, requires `BSX.Lua.Draw/2`).
---@param font? BsxDrawFont Optional font family (`"default"`, `"sans"`, `"bold"`, `"impact"`, `"serif"`, `"mono"`, `"condensed"`, `"black"`, `"fantasy"`, `"cinematic"`, `"gothic"`, `"tactical"`, `"display"`, `"medieval"`, `"wide"`, `"clean"`, `"custom"`, requires `BSX.Lua.Draw/4`).
---@param style? BsxDrawTextStyle Optional text outline style (`"none"`, `"shadow"`, `"outline"`, `"heavy"`, requires `BSX.Lua.Draw/4`).
---@return boolean drawn
---@return string? reason Error reason when camera projection is unavailable.
function draw.world_label(x, y, z, text, color, font_scale, font, style) end

---Estimate screen-space pixel width and height of a label for a font slot and scale (`BSX.Lua.Draw/4`); Safe, Lua API 4+.
---@param text string Text label (at most 127 UTF-8 bytes).
---@param font_scale? number Optional font scale multiplier in `[0.5, 4.0]` (default 1.0).
---@param font? BsxDrawFont Optional font family (`"default"`, `"sans"`, `"bold"`, `"impact"`, `"serif"`, `"mono"`, `"condensed"`, `"black"`, `"fantasy"`, `"cinematic"`, `"gothic"`, `"tactical"`, `"display"`, `"medieval"`, `"wide"`, `"clean"`, `"custom"`).
---@return BsxTextMetrics size Estimated `{ w, h }` in pixels.
function draw.measure_text(text, font_scale, font) end

---Project a 3D world segment with near-plane clipping and draw a 2D foreground line; Safe, Lua API 4+.
---@param x1 number Start world X.
---@param y1 number Start world Y.
---@param z1 number Start world Z.
---@param x2 number End world X.
---@param y2 number End world Y.
---@param z2 number End world Z.
---@param color? BsxColor
---@param thickness? number Line thickness in `(0, 32]` pixels (default 1.5).
---@return boolean drawn
---@return string? reason Error reason when camera projection is unavailable.
function draw.world_line(x1, y1, z1, x2, y2, z2, color, thickness) end

---Project a horizontal XZ ring centered at `(x, y, z)` into 2D foreground line segments or a filled triangle fan; Safe, Lua API 4+.
---@param x number Center world X.
---@param y number Center world Y.
---@param z number Center world Z.
---@param radius_m number World radius in `[0.05, 200.0]` meters.
---@param color? BsxColor
---@param filled? boolean Fill projected ring with triangles instead of outline lines (default false).
---@param thickness? number Outline line thickness in `(0, 32]` (default 1.5).
---@param segments? integer Segment count in `8..48` (default 24).
---@return boolean drawn
---@return string? reason Error reason when camera projection is unavailable.
function draw.world_circle(x, y, z, radius_m, color, filled, thickness, segments) end

---Project a 3D world sphere at `(x, y, z)` scaled by perspective depth with optional outer glow halos; Safe, Lua API 4+.
---@param x number Center world X.
---@param y number Center world Y.
---@param z number Center world Z.
---@param radius_m number Sphere radius in `[0.02, 100.0]` meters.
---@param color? BsxColor
---@param filled? boolean Fill core circle (default true).
---@param glow? boolean Emit concentric translucent halo rings and bright hot core (default false).
---@return boolean drawn
---@return string? reason Error reason when camera projection is unavailable.
function draw.world_sphere(x, y, z, radius_m, color, filled, glow) end

---Draw a 2D triangle outline or filled triangle (`BSX.Lua.Draw/3`); Safe, Lua API 4+.
---@param x1 number
---@param y1 number
---@param x2 number
---@param y2 number
---@param x3 number
---@param y3 number
---@param color? BsxColor
---@param filled? boolean
---@param thickness? number # Outline thickness in `(0, 32]`.
---@return boolean queued
function draw.triangle(x1, y1, x2, y2, x3, y3, color, filled, thickness) end

---Draw an RGBA/PNG/JPEG texture loaded from this script's `data/` folder (`BSX.Lua.Draw/3` + `BSX.Lua.Textures/1`); Safe, Lua API 4+.
---@param rel_path string # Relative image path under this script's `data/` folder.
---@param x number
---@param y number
---@param width number # Positive width in pixels.
---@param height number # Positive height in pixels.
---@param tint? BsxColor
---@return boolean queued
---@return string? reason
function draw.image(rel_path, x, y, width, height, tint) end

---@type BsxDraw
bsx.draw = {}

---Subscribe to copied FRAME-delivered events; unknown or unavailable events raise an error. Safe, Lua API 1+. world_ready/key/combat need native BSX API 3 and host opt-ins; stat_change and the *_after events also need Lua API 3; combat_damage and weapon_draw need Lua API 7+ (weapon_draw also auto-subscribes SnapshotProvider=1). Returns a handle on Lua API 4+.
---@overload fun(event: 'plugins_loaded', callback: fun(e: BsxEmptyEvent)): BsxHandle?
---@overload fun(event: 'frame', callback: fun(e: BsxFrameEvent)): BsxHandle?
---@overload fun(event: 'save_load', callback: fun(e: BsxSaveLoadEvent)): BsxHandle?
---@overload fun(event: 'equip', callback: fun(e: BsxEquipmentRequestEvent)): BsxHandle?
---@overload fun(event: 'unequip', callback: fun(e: BsxEquipmentRequestEvent)): BsxHandle?
---@overload fun(event: 'save_loaded', callback: fun(e: BsxSaveLoadedEvent)): BsxHandle?
---@overload fun(event: 'equip_applied', callback: fun(e: BsxEquipmentAppliedEvent)): BsxHandle?
---@overload fun(event: 'unequip_applied', callback: fun(e: BsxEquipmentAppliedEvent)): BsxHandle?
---@overload fun(event: 'world_ready', callback: fun(e: BsxWorldReadyEvent)): BsxHandle?
---@overload fun(event: 'title_screen', callback: fun(e: BsxEmptyEvent)): BsxHandle?
---@overload fun(event: 'load_request', callback: fun(e: BsxLoadRequestEvent)): BsxHandle?
---@overload fun(event: 'weapon_swap', callback: fun(e: BsxWeaponSwapEvent)): BsxHandle?
---@overload fun(event: 'quick_slot_use', callback: fun(e: BsxQuickSlotUseEvent)): BsxHandle?
---@overload fun(event: 'quick_slot_use_after', callback: fun(e: BsxQuickSlotUseAfterEvent)): BsxHandle?
---@overload fun(event: 'stat_change', callback: fun(e: BsxStatChangeEvent)): BsxHandle?
---@overload fun(event: 'save_load_after', callback: fun(e: BsxSaveLoadAfterEvent)): BsxHandle?
---@overload fun(event: 'equip_after', callback: fun(e: BsxEquipmentAfterEvent)): BsxHandle?
---@overload fun(event: 'unequip_after', callback: fun(e: BsxEquipmentAfterEvent)): BsxHandle?
---@overload fun(event: 'load_request_after', callback: fun(e: BsxLoadRequestAfterEvent)): BsxHandle?
---@overload fun(event: 'weapon_swap_after', callback: fun(e: BsxWeaponSwapAfterEvent)): BsxHandle?
---@overload fun(event: 'movie_after', callback: fun(e: BsxMovieAfterEvent)): BsxHandle?
---@overload fun(event: 'battle_state_after', callback: fun(e: BsxBattleStateEvent)): BsxHandle?
---@overload fun(event: 'movie', callback: fun(e: BsxMovieEvent)): BsxHandle?
---@overload fun(event: 'battle_state', callback: fun(e: BsxBattleStateEvent)): BsxHandle?
---@overload fun(event: 'key', callback: fun(e: BsxKeyEvent)): BsxHandle?
---@overload fun(event: 'gamepad', callback: fun(e: BsxGamepadEvent)): BsxHandle?
---@overload fun(event: 'hit', callback: fun(e: BsxHitEvent)): BsxHandle?
---@overload fun(event: 'death', callback: fun(e: BsxDeathEvent)): BsxHandle?
---@overload fun(event: 'revive', callback: fun(e: BsxReviveEvent)): BsxHandle?
---@overload fun(event: 'zone_changed', callback: fun(e: BsxZoneChangedEvent)): BsxHandle?
---@overload fun(event: 'weather_changed', callback: fun(e: BsxWeatherChangedEvent)): BsxHandle?
---@overload fun(event: 'language_changed', callback: fun(e: BsxLanguageChangedEvent)): BsxHandle?
---@overload fun(event: 'character_changed', callback: fun(e: BsxCharacterChangedEvent)): BsxHandle?
---@overload fun(event: 'fishing_result', callback: fun(e: BsxFishingResultEvent)): BsxHandle?
---@overload fun(event: 'loot_pickup', callback: fun(e: BsxLootPickupEvent)): BsxHandle?
---@overload fun(event: 'skill_learned', callback: fun(e: BsxSkillLearnedEvent)): BsxHandle?
---@overload fun(event: 'skill_reset', callback: fun(e: BsxSkillResetEvent)): BsxHandle?
---@overload fun(event: 'pet_summoned', callback: fun(e: BsxPetSummonedEvent)): BsxHandle?
---@overload fun(event: 'quest_dialogue', callback: fun(e: BsxQuestDialogueEvent)): BsxHandle?
---@overload fun(event: 'journal_unlocked', callback: fun(e: BsxJournalUnlockedEvent)): BsxHandle?
---@overload fun(event: 'minigame_record', callback: fun(e: BsxMiniGameRecordEvent)): BsxHandle?
---@overload fun(event: 'boss_rush_event', callback: fun(e: BsxBossRushEvent)): BsxHandle?
---@overload fun(event: 'combat_damage', callback: fun(e: BsxCombatDamageEvent)): BsxHandle?
---@overload fun(event: 'weapon_draw', callback: fun(e: BsxWeaponDrawEvent)): BsxHandle?
---@overload fun(event: 'attack_hit', callback: fun(e: BsxAttackHitEvent)): BsxHandle?
---@overload fun(event: 'kill', callback: fun(e: BsxKillEvent)): BsxHandle?
---@overload fun(event: 'just_action', callback: fun(e: BsxJustActionEvent)): BsxHandle?
---@overload fun(event: 'groggy_changed', callback: fun(e: BsxGroggyChangedEvent)): BsxHandle?
---@overload fun(event: 'buff_applied', callback: fun(e: BsxBuffEvent)): BsxHandle?
---@overload fun(event: 'buff_removed', callback: fun(e: BsxBuffEvent)): BsxHandle?
---@overload fun(event: 'interaction_request', callback: fun(e: BsxInteractionRequestEvent)): BsxHandle?
---@overload fun(event: 'interaction_received', callback: fun(e: BsxInteractionReceivedEvent)): BsxHandle?
---@overload fun(event: 'interaction_result', callback: fun(e: BsxInteractionResultEvent)): BsxHandle?
---@param event BsxEventName
---@param callback fun(e: any)
---@return BsxHandle? handle # Returned on Lua API 4+; nothing on API 1..3.
function bsx.on(event, callback) end

---Export a plain-data Lua function so other `bsx.mods.get(folder)` scripts can call it across states; automatically removed on stop/reload. Safe, Lua API 4+.
---@param name string # 1..64 characters (`A-Z a-z 0-9 . _ : -`).
---@param fn function # Invoked on game thread with up to 4 plain-data arguments; returns up to 4 plain-data values.
---@return BsxHandle? handle
---@return string? reason
function bsx.export(name, fn) end

---@type BsxMods
bsx.mods = {}

---Register an exact-modifier non-repeat shortcut; invalid or unavailable registrations raise an error. Safe, Lua API 1+, native BSX API 3 and Keys=1. Returns a handle on Lua API 4+.
---@param chord string # Case-insensitive chord: optional `ctrl`/`control`, `shift`, `alt`, `win` modifiers + `a..z`, `0..9`, `f1..f24`, `num0..num9`/`numpad0..numpad9`, `insert`/`ins`, `delete`/`del`, `home`, `end`, `pageup`/`pgup`, `pagedown`/`pgdn`, `enter`/`return`, `space`, `tab`, `backspace`, `esc`, `minus`, `equal`, `lbracket`, `rbracket`, `backslash`, `grave`/`tilde`, `divide`, `mouse3..mouse5`; or unmodified gamepad buttons `pad_a`/`pad_b`/`pad_x`/`pad_y`/`pad_lb`/`pad_rb`/`pad_lt`/`pad_rt`/`pad_view`/`pad_menu`/`pad_l3`/`pad_r3`/`pad_up`/`pad_down`/`pad_left`/`pad_right`/`pad_rstick_*` (requires `[BSX] Gamepad=1`).
---@param callback fun(e: BsxKeyEvent)
---@return BsxHandle? handle # Returned on Lua API 4+; nothing on API 1..3.
function bsx.hotkey(chord, callback) end

---Schedule a callback on a later FRAME, never earlier than the next FRAME after queuing. Safe, Lua API 1+. Returns a handle on Lua API 4+.
---@param ms integer # 0..86400000.
---@param callback fun()
---@return BsxHandle? handle # Returned on Lua API 4+; nothing on API 1..3.
function bsx.after(ms, callback) end

---Schedule a repeating callback every `ms` milliseconds (`16..86400000`) on `FRAME` until cancelled with `handle:off()` or script reload. Safe, Lua API 7+.
---@param ms integer # Interval in `16..86400000` milliseconds.
---@param callback fun()
---@return BsxHandle handle
function bsx.every(ms, callback) end

---Cancel a callback, hotkey, timer, or bus registration handle (equivalent to handle:off()). Safe, Lua API 4+.
---@param handle BsxHandle
---@return boolean cancelled
function bsx.off(handle) end

---Write a prefixed log line; excess messages return false. Safe, Lua API 1+.
---@param text string # At most 1024 bytes.
---@return boolean logged
function bsx.log(text) end

---@class Cdal
cdal = {}

---Look up an address declared in `needs_ids` (or expanded from manifest `"uses"` bundles), or nil and a reason. Safe, Lua API 1+; native returns lightuserdata.
---@param name CdalIdName
---@return BsxAddress? address
---@return string? reason
function cdal.address(name) end

---Read the status of an ID in `needs_ids` (or expanded from manifest `"uses"` bundles), or nil and a reason if it was not declared. Safe, Lua API 1+.
---@param name CdalIdName
---@return string? status # Verified/resolved/scanned or an availability reason.
---@return string? reason
function cdal.status(name) end

---Read a declared offset ID's numeric value (`needs_ids` or `"uses"`), or nil and a reason. Safe, Lua API 2+.
---@param name CdalIdName
---@return integer? value
---@return string? reason
function cdal.value(name) end

---Open the read-only snapshot of a manifest-declared site pack, or nil and a reason. Safe, Lua API 1+.
---@param path string
---@return CdalPack? pack
---@return string? reason
function cdal.pack(path) end

---Install a CDAL-managed byte patch at a declared ID, or nil and a reason. Native Lua API 3 only.
---@param name CdalIdName
---@param bytes string # Binary string of 1..4096 bytes.
---@return boolean? ok
---@return string? reason
function cdal.patch(name, bytes) end

---Install a declarative shared-hook rule at a declared ID, or nil and a reason. Native Lua API 3; at most 32 per script.
---@param name CdalIdName
---@param spec CdalRuleSpec
---@return CdalRule? rule
---@return string? reason
function cdal.rule(name, spec) end

---The rules' clock now: `tick` milliseconds, or `tick_us` microseconds with 'us'. Real time, also while cdal.clock_rate is changed. Native Lua API 3.
---@param unit? 'ms'|'us' # Default 'ms'.
---@return number? now
---@return string? reason
function cdal.tick(unit) end

---Read one of the script's rule cells ($0..$15). Native Lua API 3.
---@param index integer # 0 to 15.
---@param type? 'i64'|'u64'|'i32'|'u32'|'i16'|'u16'|'i8'|'u8'|'f64'|'f32' # Default i64.
---@return number? value
---@return string? reason
function cdal.cell(index, type) end

---Write one of the script's rule cells ($0..$15); rules see it on their next call. Native Lua API 3.
---@param index integer # 0 to 15.
---@param value BsxRuleValue
---@param type? 'i64'|'u64'|'i32'|'u32'|'i16'|'u16'|'i8'|'u8'|'f64'|'f32' # Default i64.
---@return boolean? ok
---@return string? reason
function cdal.set_cell(index, value, type) end

---Keep keyed table #t's rows: with keep = true a new key is refused when all 64 rows are taken, instead of replacing the least recently used row. Native Lua API 3.
---@param t integer # 0 to 3.
---@param keep boolean
---@return boolean? ok
---@return string? reason
function cdal.table_keep(t, keep) end

---Use only n rows of keyed table #t (1 to 64), so it replaces its least recently used row once n keys are in it. Only before any rule has used the table. Native Lua API 3.
---@param t integer # 0 to 3.
---@param n integer # 1 to 64.
---@return boolean? ok
---@return string? reason
function cdal.table_rows(t, n) end

---Make the game's own clock reads (QueryPerformanceCounter, GetTickCount64, GetTickCount and timeGetTime
---called from CrimsonDesert.exe) run `factor` times as fast, rebased so they never jump. One script owns the
---rate at a time; it returns to 1 when that script stops. Without an argument, returns the factor in force.
---Native Lua API 3; not tested in game.
---@param factor? number # 0.1 to 100.
---@return boolean|number? ok_or_factor
---@return string? reason
function cdal.clock_rate(factor) end

---@class BsxEquipment
---@operator call(integer): integer? # API 2 function / API 3 callable table: component address, or nil and a reason.

---@class BsxStats
---@operator call(integer): integer? # API 2 function / API 3 callable table: container address, or nil and a reason.

---@class BsxWeather
---@operator call: BsxWeatherSnapshot? # Raw weather snapshot, or nil and a reason.

---@class BsxInventory

---@class BsxWeatherOverride
---@field precipitation? number
---@field humidity? number
---@field cloudiness? number
---@field wind_direction? number # Degrees.
---@field wind_speed? number
---@field rain? number # Rain base intensity override (0..10).
---@field snow? number # Snow base intensity override (0..10).
---@field fog? number # Optional height fog & mist density override (0..1).
---@field cloud_density? number # Optional volumetric base cloud density override (0..1).
---@field cloud_alpha? number # Optional volumetric cloud alpha/opacity override (0..1).
---@field cloud_speed? number # Optional cloud drift speed multiplier (0..5).
---@field cloud_thickness? number # Optional volumetric cloud thickness multiplier (0.1..4.0).
---@field sun_brightness? number # Optional directional sun luminance multiplier (0.1..2.0).
---@field wetness? number # Optional surface puddle & droplet wetness (0..1).
---@field dust? number # Optional sandstorm/dust intensity term (0..10).

---@class BsxWorld

---@class BsxGameplay

---@class BsxMovement

---@class BsxCamera

---@class BsxCameraPose
---@field valid boolean
---@field x number
---@field y number
---@field z number
---@field fwd_x number
---@field fwd_y number
---@field fwd_z number
---@field right_x number
---@field right_y number
---@field right_z number
---@field up_x number
---@field up_y number
---@field up_z number
---@field fov number
---@field roll_deg number
---@field proj_x? number # Camera projection X diagonal (`mat2[0]`, when available from `ComposeCamera`).
---@field proj_y? number # Camera projection Y diagonal (`mat2[5]`, when available from `ComposeCamera`).

---@class BsxCameraDof
---@field override_active boolean
---@field enabled boolean
---@field focus_distance number
---@field focal_length number
---@field aperture number
---@field bokeh_size number
---@field live_valid boolean
---@field live_enabled boolean
---@field live_focus_distance number
---@field live_focal_length number
---@field live_aperture number
---@field live_bokeh_size number

---@class BsxCameraDofOptions
---@field enabled? boolean
---@field focus_distance? number # 0.1..5000.0
---@field focal_length? number # 1.0..500.0
---@field aperture? number # 0.5..64.0
---@field bokeh_size? number # 0.0..32.0

---@class BsxRaycastHit
---@field hit boolean
---@field x? number
---@field y? number
---@field z? number
---@field distance? number

---@class BsxRaycastSegmentResult # 3D segment or directed physics raycast result (Lua API 7+; Safe tier; SnapshotProvider=1).
---@field hit boolean # True when the segment hit terrain, geometry, or an actor collision volume.
---@field x number # Hit world X coordinate (or segment end X on miss).
---@field y number # Hit world Y coordinate (or segment end Y on miss).
---@field z number # Hit world Z coordinate (or segment end Z on miss).
---@field nx number # Surface hit normal X (0 on miss).
---@field ny number # Surface hit normal Y (0 on miss).
---@field nz number # Surface hit normal Z (0 on miss).
---@field distance number # Distance from origin to hit point in meters (or clamped segment length on miss).
---@field fraction number # Normalized hit fraction in [0.0, 1.0] (1.0 on miss).
---@field actor_key integer # Validated actor key if an actor volume was hit; 0 otherwise.

---@class BsxAppearancePart
---@field key integer
---@field name? string
---@field override_mode integer # -1 = native, 0 = hide, 1 = show
---@field last_native number

---@class BsxCustomizationMeshPart
---@field part integer
---@field value integer

---@class BsxCustomizationDecoration
---@field index integer
---@field value integer

---@class BsxCustomizationState
---@field valid boolean
---@field mesh_parts BsxCustomizationMeshPart[]
---@field decorations BsxCustomizationDecoration[]

---@class BsxAppearance

---@class BsxUiGame

---@class BsxTargetActor
---@field actor integer
---@field key integer
---@field dead? boolean
---@field x? number
---@field y? number
---@field z? number
---@field character_row? integer
---@field character_name? string
---@field display_name? string

---@class BsxTargetInfo
---@field actor_key integer
---@field sequence integer
---@field age_ms integer
---@field actor? BsxTargetActor

---@class BsxMapMarker
---@field x number
---@field y number
---@field z number
---@field sequence integer
---@field age_ms integer

---@class BsxItems

---@class BsxCategories # Lua API 4+.

---@class BsxItemSearchOptions
---@field category_row? integer # Filter hits to exact ItemInfo category row (`0..65534`).
---@field item_type? integer # Filter hits to exact ItemInfo item_type (`0..255`).

---@class BsxCharacters

---@class BsxSkills

---@class BsxBuffs

---@class BsxQuests

---@class BsxStores

---@class BsxCraftTools

---@class BsxFactions

---@class BsxActiveBuff
---@field buff_row? integer
---@field skill_row? integer
---@field sub_index integer
---@field level integer
---@field uid integer # Unique buff instance ID for `game.buffs.remove(uid)`.
---@field is_skill boolean
---@field name? string

---@class BsxCombatStatBonus
---@field stat_id integer
---@field delta integer
---@field name? string

---@class BsxCombat # Lua API 8+, combat multipliers, hitstop, knockback, life steal, groggy, and stat bonuses.

---@class BsxUiState # Lua API 8+, Safe-tier native UiControlManager screen/menu state.
---@field available boolean
---@field world_map_open boolean
---@field main_menu_open boolean
---@field menu_open boolean
---@field menu_time_scale number
---@field active_control_count integer

---@class BsxAudioAvailability
---@field available boolean
---@field initialized boolean
---@field has_post boolean
---@field has_stop boolean
---@field has_rtpc boolean
---@field has_state boolean
---@field has_switch boolean
---@field observed_count integer
---@field has_catalog boolean
---@field catalog_count integer
---@field observed_event_count integer

---@class BsxAudioCatalogEntry # Lua API 8+, Wwise event entry from AudioEvent::sDefinitionRegistry.
---@field id integer
---@field name string

---@class BsxAudioObservedEvent # Lua API 8+, live observed Wwise PostEvent call.
---@field id integer
---@field name string
---@field object_id integer
---@field count integer

---@class BsxAudioGame # Lua API 8+, direct Wwise AK::SoundEngine wrapper and object observer.

---@class BsxRender # Lua API 8+, RenderDevice resolution scaling.

---@class BsxQuestStatus
---@field key integer
---@field row? integer
---@field state integer
---@field started boolean
---@field completed boolean
---@field completion_seconds number
---@field name? string
---@field display_name? string

---@class BsxSubLevel
---@field key integer
---@field level integer
---@field min_level? integer
---@field max_level? integer

---@class BsxEquippedDye
---@field color_id integer
---@field sub_index integer
---@field channel integer
---@field params integer[]

---@class BsxEquippedItemDyes
---@field slot_tag integer
---@field item_row integer
---@field dyes BsxEquippedDye[]

---@class BsxVisualEquipItem
---@field item_row integer
---@field sub_slot integer

---@class BsxVisualEquipSlot
---@field slot_tag integer
---@field items BsxVisualEquipItem[]

---@class BsxRecipes # Lua API 7+.
---@class BsxFishing # Lua API 7+.
---@class BsxPets # Lua API 7+.
---@class BsxMounts # Lua API 7+.
---@class BsxMinigames # Lua API 7+.
---@class BsxInteraction # Lua API 7+.

---@class BsxRecipeTweakFields
---@field craft_tool_row? integer # CraftToolInfo ordinal (`0..65535`).
---@field required_knowledge_row? integer # KnowledgeInfo ordinal (`0..65535`).
---@field apply_enchant_level? boolean
---@field material_count_scale? number # Material count scale multiplier (`0.0..10.0`).

---@class BsxDyeColorGroup
---@field row integer
---@field key integer
---@field name string
---@field is_blocked boolean
---@field color_count integer

---@class BsxDyeTexturePalette
---@field row integer
---@field key integer
---@field name string
---@field is_blocked boolean
---@field texture_set_index integer
---@field texture_set_count integer

---@class BsxDyePalettesResult
---@field color_groups BsxDyeColorGroup[]
---@field texture_palettes BsxDyeTexturePalette[]

---@class BsxObservedPet
---@field mercenary_no string # Exact decimal unsigned 64-bit mercenary ID.
---@field actor_key integer
---@field action string

---@class BsxCameraOffset # Lua API 9+, active third-person camera pivot offset overrides in meters.
---@field x number
---@field y number
---@field z number

---@class BsxCameraTurnSpeed # Lua API 9+, third-person camera yaw and pitch rotation speed scales.
---@field yaw number
---@field pitch number

---@class BsxCameraRig # Lua API 9+, third-person camera rig, damping, smoothing, and toggle state.
---@field distance_scale number
---@field offset_x number
---@field offset_y number
---@field offset_z number
---@field yaw_speed number
---@field pitch_speed number
---@field has_input_damping boolean
---@field input_damping? number
---@field has_pivot_smoothing boolean
---@field pivot_smoothing? number
---@field sway_scale number
---@field pitch_zoom boolean
---@field camera_shake boolean

---@class BsxCameraRigOpts # Lua API 9+, options for `game.camera.set_rig(options)`.
---@field distance_scale? number # Finite `0.25..4.0`.
---@field offset_x? number # Finite `-3.0..3.0`.
---@field offset_y? number # Finite `-3.0..3.0`.
---@field offset_z? number # Finite `-5.0..5.0`.
---@field yaw_speed? number # Finite `0.1..5.0`.
---@field pitch_speed? number # Finite `0.1..5.0`.
---@field input_damping? number|false # Finite `0.0..1.0`, or `false` to restore native damping.
---@field pivot_smoothing? number|false # Finite `0.0..100.0`, or `false` to restore native pivot smoothing.
---@field sway_scale? number # Finite `0.0..3.0`.
---@field pitch_zoom? boolean
---@field camera_shake? boolean

---@class BsxGamepadCamera # Lua API 9+, right-stick gamepad camera sensitivity, deadzone, and response curve state.
---@field sensitivity_x number
---@field sensitivity_y number
---@field has_inner_deadzone boolean
---@field inner_deadzone number
---@field outer_deadzone number
---@field curve number
---@field native_deadzone_available boolean

---@class BsxGamepadCameraOpts # Lua API 9+, options for `game.input.set_gamepad_camera(options)`.
---@field sensitivity? number # Uniform X/Y multiplier `0.1..5.0`.
---@field sensitivity_x? number # Horizontal multiplier `0.1..5.0`.
---@field sensitivity_y? number # Vertical multiplier `0.1..5.0`.
---@field inner_deadzone? number|false # Inner radial deadzone override `0.0..0.6`, or `false` to clear.
---@field outer_deadzone? number # Outer radial ceiling `0.0..0.5`.
---@field curve? number # Power response curve exponent `0.25..4.0`.

---@class BsxHudLetterbox # Lua API 9+, cinematic letterbox state.
---@field enabled boolean
---@field scale number

---@class BsxHudLetterboxOpts # Lua API 9+, options table for `game.ui.set_letterbox(opts)`.
---@field enabled? boolean
---@field scale? number # Finite `0.0..4.0`.

---@class BsxHudElement # Lua API 9+, resolved native UI panel visibility state.
---@field name string
---@field found boolean
---@field has_override boolean
---@field visible boolean

---@class BsxBlood # Lua API 9+, blood decal, splatter, pool, body decal cap, and actor-filter controls.

---@class BsxBloodStatus # Lua API 9+, blood runtime hook readiness and live match counters.
---@field hooks_ready boolean
---@field active_decals_observed integer
---@field body_decals_created integer
---@field blood_effects_matched integer
---@field ground_decals_matched integer
---@field decal_emitters_extended integer
---@field body_blood_instances_tuned integer
---@field spawned_blood_active integer
---@field spawned_blood_total integer
---@field player_spatters_applied integer
---@field pool_evictions_blocked integer
---@field popin_refreshes integer
---@field footprints_spawned integer

---@class BsxBloodSettings # Lua API 9+, active blood decal, splatter, pool, body decal cap, visual crispness/tint, weapon blood, player spatter, native spawner, and filter settings.
---@field decal_lifetime_scale number
---@field decal_fade_scale number
---@field splatter_scale number
---@field splatter_lifetime_scale number
---@field pool_scale number
---@field pool_lifetime_scale number
---@field max_body_decals integer
---@field droplet_count_scale number
---@field spray_velocity_scale number
---@field gravity_scale number
---@field sim_speed_scale number
---@field opacity_scale number
---@field decal_all_surfaces boolean
---@field wetness_duration_scale number
---@field crisp_blood_decals boolean
---@field blood_tint_r number
---@field blood_tint_g number
---@field blood_tint_b number
---@field body_wet_gloss number
---@field body_stain_opacity number
---@field body_slope_sharpness number
---@field body_blood_scale number
---@field unlimited_blood_pools boolean
---@field multi_hit_blood_count integer
---@field weapon_blood_lifetime_scale number
---@field weapon_blood_opacity_scale number
---@field player_attacker_spatter boolean
---@field player_spatter_intensity number
---@field player_blood_duration_sec number
---@field spawn_hit_blood_pools boolean
---@field corpse_bleed_pools boolean
---@field arterial_spray_bursts boolean
---@field bloody_footprints boolean
---@field max_spawned_blood_pools integer
---@field spawned_blood_scale number
---@field player_only boolean
---@field npc_only boolean
---@field wash_off_enabled boolean
---@field wash_off_available boolean
---@field active_decals_observed integer
---@field body_decals_created integer
---@field blood_effects_matched integer
---@field ground_decals_matched integer
---@field decal_emitters_extended integer
---@field body_blood_instances_tuned integer
---@field spawned_blood_active integer
---@field spawned_blood_total integer
---@field player_spatters_applied integer
---@field pool_evictions_blocked integer
---@field popin_refreshes integer
---@field footprints_spawned integer

---@class BsxBloodSettingsOpts # Lua API 9+, options for `game.blood.set_settings(options)` / `game.blood.configure(options)`.
---@field decal_lifetime_scale? number # Finite `0.05..100.0`.
---@field decal_fade_scale? number # Finite `0.05..20.0`.
---@field splatter_scale? number # Finite `0.05..10.0`.
---@field splatter_lifetime_scale? number # Finite `0.05..100.0`.
---@field pool_scale? number # Finite `0.05..10.0`.
---@field pool_lifetime_scale? number # Finite `0.1..30.0`.
---@field pool_lifetime? number # Alias for `pool_lifetime_scale` (`0.1..30.0`).
---@field max_body_decals? integer # Integer `6..32` (native default `6`).
---@field droplet_count_scale? number # Finite `0.05..20.0`.
---@field spray_velocity_scale? number # Finite `0.0..20.0`.
---@field gravity_scale? number # Finite `-5.0..10.0`.
---@field sim_speed_scale? number # Finite `0.05..10.0`.
---@field opacity_scale? number # Finite `0.0..10.0`.
---@field decal_all_surfaces? boolean
---@field wetness_duration_scale? number # Finite `0.05..100.0`.
---@field crisp_blood_decals? boolean # Disable Variable Rate Shading blur on ground blood decals (`clone+0x3D0 = 0`, `clone+0x42E = 1`).
---@field blood_tint_r? number # Red blood tint multiplier (`-1.0` = native, or `0.05..2.0`).
---@field blood_tint_g? number # Green blood tint multiplier (`-1.0` = native, or `0.05..2.0`).
---@field blood_tint_b? number # Blue blood tint multiplier (`-1.0` = native, or `0.05..2.0`).
---@field body_wet_gloss? number # Minimum body-blood wetness gloss floor (`-1.0` = native, or `0.0..1.0`).
---@field body_stain_opacity? number # Body-blood stain opacity multiplier (`-1.0` = native, or `0.2..2.5`).
---@field body_slope_sharpness? number # Body-blood normal/slope sharpness (`-1.0` = native, or `0.0..1.0`).
---@field body_blood_scale? number # Body-blood projection box XYZ scale (`0.25..3.0`, default `1.0`).
---@field unlimited_blood_pools? boolean # Bypass `EffectLimitManager` (`6279`) 5-pool global eviction limit for blood effects.
---@field multi_hit_blood_count? integer # Integer `1..5` (`SkinnedDecal::MultiHitBloodCount` `6281`, native default `3`).
---@field weapon_blood_lifetime_scale? number # Finite `0.5..10.0` (blade blood stain and drip duration multiplier).
---@field weapon_blood_opacity_scale? number # Finite `0.5..3.0` (blade blood stain opacity multiplier).
---@field player_attacker_spatter? boolean # Project melee hit blood onto Kliff's body/armor via `AddSkinnedDecal` (`6280`).
---@field player_spatter_intensity? number # Finite `0.2..3.0` (size and opacity scale for attacker blood spatter on Kliff).
---@field player_blood_duration_sec? number # Finite `15.0..300.0` (fade duration in seconds for Kliff attacker blood spatter).
---@field spawn_hit_blood_pools? boolean # Spawn dedicated raycast floor and wall blood decals on melee hits (`BloodVfxPool`).
---@field corpse_bleed_pools? boolean # Spawn slowly expanding blood pools beneath settled dead NPC pelvises.
---@field arterial_spray_bursts? boolean # Spawn directional arterial droplet sprays on melee hits and kills.
---@field bloody_footprints? boolean # Leave fading bloody footprints when Kliff walks through fresh blood pools.
---@field max_spawned_blood_pools? integer # Integer `32..256` (dedicated `BloodVfxPool` FIFO ring buffer capacity, default `128`).
---@field spawned_blood_scale? number # Finite `0.15..2.5` (size multiplier for `BloodVfxPool` hit splatters, corpse pools, and sprays, default `1.0`).
---@field player_only? boolean
---@field npc_only? boolean
---@field wash_off_enabled? boolean # Fails closed when swim wash-off state is unavailable on this build.

---@class BsxPhysics # Lua API 9+, persistent destruction, NPC collision, and ragdoll controls.

---@class BsxDestructionSettings # Lua API 9+, active Havok debris and destruction settings.
---@field persistent boolean
---@field full_physics_debris boolean
---@field lifetime_scale number
---@field max_pieces integer
---@field debris_fade_scale number
---@field distance_scale number
---@field fragility integer
---@field easy_shatter boolean
---@field contact_break_scale number
---@field debris_scatter_scale number
---@field debris_gravity_factor number
---@field debris_linear_damping number
---@field debris_angular_damping number
---@field debris_mass number
---@field debris_bodies_tuned integer
---@field world_gravity_scale number
---@field breakable_checks_boosted integer
---@field breaks_triggered integer
---@field contact_breaks_triggered integer
---@field destruction_damage_scale number
---@field one_hit_destroy boolean
---@field chain_reaction_scale number
---@field debris_no_cull boolean
---@field debris_restitution number
---@field debris_friction number
---@field debris_max_linear_speed number
---@field debris_max_angular_speed number
---@field debris_density number
---@field air_density number
---@field attack_impulses_boosted integer
---@field radial_breaks_triggered integer
---@field unlock_disabled_destructibles integer # `0` = off, `1` = safe_world_props, `2` = all_fractured_sandbox.
---@field disabled_destructibles_unlocked integer

---@class BsxDestructionOpts # Lua API 9+, options for `game.physics.set_destruction(options)`.
---@field persistent? boolean
---@field full_physics_debris? boolean
---@field lifetime_scale? number # Finite `0.05..100.0`.
---@field max_pieces? integer # Integer `100..10000000`.
---@field debris_fade_scale? number # Finite `0.05..100.0`.
---@field distance_scale? number # Finite `0.1..20.0`.
---@field fragility? integer # Integer `0..10` (boost reducing required break level on breakable objects).
---@field easy_shatter? boolean # Lower all breakable objects to minimum required break level 1.
---@field contact_break_scale? number # Finite `0.05..20.0` (contact/impact breaking sensitivity).
---@field debris_scatter_scale? number # Finite `0.0..10.0` (debris launch speed multiplier on break).
---@field debris_gravity_factor? number # Finite `-5.0..10.0` per-debris Havok body gravity factor (`1.0` = native).
---@field debris_linear_damping? number # Finite `-1.0..50.0` per-debris Havok linear damping (`< 0` = native).
---@field debris_angular_damping? number # Finite `-1.0..50.0` per-debris Havok angular damping (`< 0` = native).
---@field debris_mass? number # Per-debris Havok mass override in kg (`-1.0` = native, or `0.5..500.0`).
---@field world_gravity_scale? number # Finite `0.0..5.0` (multiplies live Havok world gravity Y `-9.81`).
---@field destruction_damage_scale? number # Finite `0.1..100.0` (scales prop durability damage and gimmick hit count).
---@field one_hit_destroy? boolean # Break breakable props and gimmicks in one hit while preserving static 0xB geometry.
---@field chain_reaction_scale? number # Finite `0.1..20.0` (lowers debris/collapse fracture thresholds for chain reactions).
---@field debris_no_cull? boolean # Disable small-debris probabilistic culling (`ID 6021 + 0x38 = 1`).
---@field debris_restitution? number # Per-debris bounciness (`-1.0` = native, or `0.0..0.98`).
---@field debris_friction? number # Per-debris friction (`-1.0` = native, or `0.0..4.0`).
---@field debris_max_linear_speed? number # Per-debris max linear speed m/s (`-1.0` = native, or `1.0..500.0`).
---@field debris_max_angular_speed? number # Per-debris max angular speed rad/s (`-1.0` = native, or `1.0..500.0`).
---@field debris_density? number # Per-debris Havok density (`-1.0` = native, or `0.01..100.0`).
---@field unlock_disabled_destructibles? integer|string # Unlock `level == 0xB` objects with verified loaded fracture geometry: `0`/`'off'`, `1`/`'safe_world_props'`, or `2`/`'all_fractured_sandbox'`.
---@field air_density? number # World Havok air drag density (`-1.0` = native, or `0.0..20.0`).

---@class BsxRagdollState # Lua API 9+, observed native ragdoll preset availability and history.
---@field available boolean
---@field last_preset integer
---@field observed_presets integer[]

---@class BsxRagdollTuning # Lua API 9+, active ragdoll impulse, momentum, transition, free-fall, motor stiffness, and corpse GC settings.
---@field available boolean
---@field impulse_scale number
---@field horizontal_scale number
---@field upward_lift number
---@field velocity_scale number
---@field transition_scale number
---@field corpse_lifetime_sec number
---@field max_dead_bodies integer
---@field instant_free_fall boolean
---@field motor_stiffness number
---@field never_freeze boolean
---@field unclamp_speed boolean
---@field death_launch_scale number
---@field gravity_factor number
---@field linear_damping number
---@field angular_damping number
---@field physics_world_ready boolean
---@field impulses_applied integer
---@field observed_impulses integer
---@field observed_ragdolls integer
---@field frame0_death_ragdoll boolean
---@field no_kill_animations boolean
---@field bypass_fatal_bleedout boolean
---@field suppress_kill_slowmo integer
---@field suppress_finisher_camera integer
---@field hit_flinch_enabled boolean
---@field hit_flinch_preset integer
---@field hit_flinch_duration number
---@field hit_flinch_stiffness number
---@field hit_flinch_impulse number
---@field hit_flinch_cooldown number
---@field heavy_hit_trips boolean
---@field heavy_hit_min_damage number
---@field heavy_hit_chance number
---@field heavy_hit_cooldown number
---@field heavy_hit_impulse number
---@field sprint_bump_trips boolean
---@field sprint_bump_target integer
---@field sprint_bump_min_speed number
---@field sprint_bump_cooldown number
---@field sprint_bump_impulse number
---@field frame0_deaths_triggered integer
---@field fatal_bypasses integer
---@field slowmo_suppressed integer
---@field camera_cuts_suppressed integer
---@field hit_flinches_triggered integer
---@field living_falls_triggered integer
---@field corpses_protected integer
---@field kill_anims_blocked integer
---@field reduce_hit_reactions integer
---@field hit_reactions_reduced integer
---@field hit_reaction_duration_scale number
---@field hit_pushback_scale number
---@field disable_finisher_grabs integer
---@field finisher_hp_threshold number
---@field player_hitstop_scale number
---@field npc_hitstop_scale number
---@field player_attack_anim_speed number
---@field player_recovery_speed number
---@field npc_hit_reaction_speed number
---@field attack_cancel_window_scale number
---@field suppress_combat_camera_lock boolean
---@field suppress_forced_attack_rotation boolean
---@field motor_tau_scale number
---@field motor_damping_scale number
---@field motor_max_force_scale number
---@field hierarchy_gain_scale number
---@field impulse_mode integer
---@field directional_falloff number
---@field point_falloff number
---@field corpse_piling boolean
---@field debris_hits_ragdolls boolean
---@field debris_hits_npcs boolean
---@field corpses_hit_npcs boolean
---@field bowling_trip_threshold number
---@field bodies_blasted integer
---@field bowling_trips_triggered integer
---@field bone_impulses_applied integer
---@field server_reactions_stripped integer
---@field reaction_anims_blocked integer
---@field finisher_grabs_blocked integer
---@field hitstops_scaled integer
---@field camera_locks_suppressed integer
---@field forced_rotations_suppressed integer

---@class BsxRagdollTuningOpts # Lua API 9+, options for `game.physics.set_ragdoll_tuning(options)`.
---@field impulse_scale? number # Finite `0.0..10.0`.
---@field horizontal_scale? number # Finite `0.0..10.0`.
---@field upward_lift? number # Finite `-20.0..25.0`.
---@field velocity_scale? number # Finite `0.0..5.0`.
---@field transition_scale? number # Finite `0.1..5.0`.
---@field corpse_lifetime_sec? number # Finite `1.0..3600.0`.
---@field max_dead_bodies? integer # Integer `5..500`.
---@field instant_free_fall? boolean # Force instant free-fall on death/ragdoll (`true` skips keyframed blend delay).
---@field motor_stiffness? number # Ragdoll motor stiffness multiplier `0.0..1.0` (`0.0` = limp, `1.0` = native).
---@field never_freeze? boolean # Disable velocity stabilizer and sleep/freeze timers on active ragdolls.
---@field unclamp_speed? boolean # Lift linear and angular speed clamps on active ragdolls.
---@field death_launch_scale? number # Finite `0.0..50.0` multiplier on death hit-direction launch speed.
---@field gravity_factor? number # Finite `-5.0..10.0` per-ragdoll Havok body gravity factor.
---@field linear_damping? number # Finite `-1.0..50.0` per-ragdoll Havok linear damping (`< 0` keeps native).
---@field angular_damping? number # Finite `-1.0..50.0` per-ragdoll Havok angular damping (`< 0` keeps native).
---@field frame0_death_ragdoll? boolean # Switch non-player NPC deaths directly to `"die"` ragdoll on frame 0 (default `false`).
---@field no_kill_animations? boolean # Lock dead non-player NPCs into pure dynamic ragdoll and block death ActionChart animations/motors (default `false`).
---@field bypass_fatal_bleedout? boolean # Skip non-boss NPC Fatal bleed-out knee state and die cleanly (default `false`).
---@field suppress_kill_slowmo? integer|'off'|'kills_only'|'all_combat' # Suppress hitstop slow-mo frame events (`0`/`"off"`, `1`/`"kills_only"`, `2`/`"all_combat"`).
---@field suppress_finisher_camera? integer|'off'|'kills_only'|'all_combat' # Suppress ActionChart finisher camera cuts (`0`/`"off"`, `1`/`"kills_only"`, `2`/`"all_combat"`).
---@field reduce_hit_reactions? integer|'off'|'reduce_pushback'|'suppress_all'|'full_strip'|'full_server_and_anim_strip' # Mask canned hit reactions on living NPCs (`0`..`3`).
---@field hit_flinch_enabled? boolean # Apply brief partial active-ragdoll flinches on non-lethal NPC hits (default `false`).
---@field hit_flinch_preset? integer|'keyframed_no_bodies'|'keyframed'|'pulse'|'spring'|'dynamic'|'die'|'freezing'|'upper_additive_pulse'|'upper_body_spring'|'lower_body_spring'|'limbs_spring'|'hold_pelvis_spring'|'hold_limbs_spring'|'hold_hands_spring'|'hold_left_hand_spring'|'hold_right_hand_spring'|'hold_rope_grip_dynamic' # `PARagdollState` `0..16` (default `7` / `'upper_additive_pulse'`).
---@field hit_flinch_duration? number # Flinch auto-recovery seconds `0.05..3.0` (default `0.28`).
---@field hit_flinch_stiffness? number # Active-flinch motor stiffness `0.0..1.0` (default `0.45`).
---@field hit_flinch_impulse? number # Directional hit-flinch impulse `0.0..25.0` (default `2.5`).
---@field hit_flinch_cooldown? number # Per-actor flinch cooldown seconds `0.05..10.0` (default `0.35`).
---@field heavy_hit_trips? boolean # Trigger living `ProcessFall` tumbles on high-damage non-lethal NPC hits (default `false`).
---@field heavy_hit_min_damage? number # Minimum HP delta `1.0..100000.0` to roll a heavy-hit trip (default `120.0`).
---@field heavy_hit_chance? number # Heavy-hit trip probability `0.0..1.0` (default `0.35`).
---@field heavy_hit_cooldown? number # Per-actor heavy-hit trip cooldown seconds `0.2..30.0` (default `3.0`).
---@field heavy_hit_impulse? number # Directional impulse added on heavy-hit trip `0.0..30.0` (default `4.5`).
---@field sprint_bump_trips? boolean # Trigger living `ProcessFall` trips when player sprints into NPCs (default `false`).
---@field sprint_bump_target? integer|'enemies_only'|'all_npcs' # Sprint-bump target filter (`0`/`"enemies_only"`, `1`/`"all_npcs"`).
---@field sprint_bump_min_speed? number # Minimum horizontal player speed m/s `1.0..30.0` (default `5.2`).
---@field sprint_bump_cooldown? number # Per-actor sprint-bump cooldown seconds `0.2..30.0` (default `3.0`).
---@field sprint_bump_impulse? number # Directional push impulse added on sprint-bump trip `0.0..30.0` (default `5.0`).
---@field hit_reaction_duration_scale? number # Finite `0.0..1.0` scale on NPC DamagedActionRestriction duration (default `1.0`).
---@field hit_pushback_scale? number # Finite `0.0..2.0` scale on scripted CharCtrlSub48 hit pushback slide (default `1.0`).
---@field disable_finisher_grabs? integer|'off'|'fatal_groggy'|'lethal_assassination' # Disable finisher grabs while preserving combat wrestling (`0`..`2`).
---@field finisher_hp_threshold? number # Finite `0.0..0.5` target HP ratio cutoff for mode 2 finisher suppression (default `0.25`).
---@field player_hitstop_scale? number # Finite `0.0..2.0` per-actor hitstop scale for player (default `1.0`).
---@field npc_hitstop_scale? number # Finite `0.0..2.0` per-actor hitstop scale for NPCs (default `1.0`).
---@field player_attack_anim_speed? number # Finite `0.5..3.0` synchronized client+server player attack anim speed (default `1.0`).
---@field player_recovery_speed? number # Finite `1.0..3.0` player recovery/cancel tail anim speed (default `1.0`).
---@field npc_hit_reaction_speed? number # Finite `1.0..4.0` NPC hit-reaction anim speed (default `1.0`).
---@field attack_cancel_window_scale? number # Finite `0.0..1.0` attack cancel window scale (`1.0` = vanilla, `0.0` = up to 50% earlier cancel).
---@field suppress_combat_camera_lock? boolean # Suppress lock-on/camera-rotate/input-block FrameEvents during combat (default `false`).
---@field suppress_forced_attack_rotation? boolean # Suppress forced player attack auto-rotate FrameEvent in combat (default `false`).
---@field motor_tau_scale? number # Finite `0.0..5.0` active ragdoll joint motor tau scale (default `1.0`).
---@field motor_damping_scale? number # Finite `0.0..5.0` active ragdoll joint motor damping scale (default `1.0`).
---@field motor_max_force_scale? number # Finite `0.0..5.0` active ragdoll joint motor max-force scale (default `1.0`).
---@field hierarchy_gain_scale? number # Finite `0.0..5.0` active ragdoll keyframe hierarchy gain scale (default `1.0`).
---@field impulse_mode? integer|'directional'|'limb_whip'|'spinless' # Ragdoll hit impulse mode (`0`..`2`).
---@field directional_falloff? number # Directional bone-tree impulse falloff (`-1.0` = native, or `0.0..1.0`).
---@field point_falloff? number # Localized point bone-tree impulse falloff (`-1.0` = native, or `0.0..1.0`).
---@field corpse_piling? boolean # Enable ragdoll-vs-ragdoll collision layer bits so corpses stack (default `false`).
---@field debris_hits_ragdolls? boolean # Enable debris-vs-ragdoll collision layer bits (default `false`).
---@field debris_hits_npcs? boolean # Enable debris-vs-NPC collision layer bits (default `false`).
---@field corpses_hit_npcs? boolean # Enable corpse-vs-NPC collision layer bits (default `false`).
---@field bowling_trip_threshold? number # Finite `0.0..30.0` m/s impact speed threshold for human-bowling trips (`0.0` = off).

---@class BsxBlastBodiesOpts # Lua API 9+, options for `game.physics.blast_bodies(...)`.
---@field upward? number # Optional upward component ratio (default `0.35`).
---@field max_vel? number # Optional speed clamp m/s (default `45.0`).
---@field affect_debris? boolean # Include dynamic debris/prop bodies (default `true`).
---@field affect_ragdolls? boolean # Include dynamic ragdoll bodies (default `true`).

---@class BsxVortexStepOpts # Lua API 9+, options for `game.physics.vortex_step(...)`.
---@field max_vel? number # Optional speed clamp m/s (default `40.0`).

---@class BsxBoneImpulseOpts # Lua API 9+, options for `game.physics.apply_bone_impulse(...)`.
---@field spinless? boolean # When `true`, suppresses rotational whip torque (default `false`).

---@class BsxLivingFallOpts # Lua API 9+, options for `game.physics.trigger_fall(actor_key, options)`.
---@field ix? number # Finite X impulse (`-5000.0..5000.0`).
---@field iy? number # Finite Y impulse (`-5000.0..5000.0`).
---@field iz? number # Finite Z impulse (`-5000.0..5000.0`).
---@field impulse? number[]|{ x?: number, y?: number, z?: number } # Optional `{x, y, z}` or `{1, 2, 3}` vector shorthand.
---@field cliff_fall? boolean # When `true`, triggers `CommonCliffFall` (flat-ground tumble + stand-up); default `true`. Set `false` for `CommonFalling`.

---@class BsxPhotoAvailability # Lua API 9+, feature readiness flags for Photo Studio native subsystems.
---@field server_commands boolean # Whether [Lua] ServerCommands is enabled. Changes approval is separate.
---@field poses boolean
---@field expressions boolean
---@field look_at boolean
---@field transform boolean
---@field idle_props boolean
---@field bones boolean
---@field cloth boolean
---@field world_speed boolean
---@field lights boolean

---@class BsxPhotoStatus # Lua API 9+, live Photo Studio runtime state snapshot.
---@field pose_active boolean
---@field pose_paused boolean
---@field pose_speed number
---@field pose_time_sec number
---@field pose_duration_sec number
---@field scrub_norm number
---@field clip_path string
---@field clip_status string
---@field clip_error string
---@field expression_idx integer
---@field look_at_mode integer
---@field look_at_strength number
---@field hide_idle_props boolean
---@field yaw_deg number
---@field offset_x number
---@field offset_z number
---@field world_frozen boolean
---@field world_speed number
---@field cloth_freeze boolean
---@field cloth_wind_override boolean
---@field cloth_wind_dir_deg number
---@field cloth_wind_speed number
---@field cloth_wind_lift number
---@field cloth_gravity_override boolean
---@field cloth_gravity_scale number
---@field gizmo_active boolean
---@field anatomical_limits boolean
---@field selected_bone integer # Active 1-based bone slot (`1..19`).
---@field lantern_suppressed boolean
---@field light_enabled boolean[] # 3-element array `[1..3]`.

---@class BsxPhotoBones # Lua API 9+, world-space bone positions and selected basis vectors from `CharacterScene::LocalToModel`.
---@field valid boolean
---@field resolved_count integer
---@field selected_slot integer # Active 1-based bone slot (`1..19`).
---@field seq integer
---@field positions BsxVec3[] # 19-element array `[1..19]` of bone world positions.
---@field sel_x BsxVec3
---@field sel_y BsxVec3
---@field sel_z BsxVec3

---@class BsxPhotoPoseOpts # Lua API 9+, options for `game.photo.play_pose(...)`.
---@field clip_path? string # Required when passing an options table directly.
---@field speed? number # Playback multiplier (`0.0..2.0`).
---@field paused? boolean # When `true`, starts paused at frame 0.

---@class BsxPhotoPoseControlOpts # Lua API 9+, options for `game.photo.set_pose_control(opts)`.
---@field paused? boolean
---@field speed? number # Playback multiplier (`0.0..2.0`).
---@field scrub? number # Normalized timeline position (`0.0..1.0`).

---@class BsxPhotoTransformOpts # Lua API 9+, options for `game.photo.set_character_transform(opts)`.
---@field yaw? number # Character facing yaw in degrees (`-180.0..180.0`).
---@field offset_x? number # Local right offset in meters (`-4.0..4.0`).
---@field offset_z? number # Local forward offset in meters (`-4.0..4.0`).
---@field reset? boolean # When `true`, reverts yaw and XZ offsets.

---@class BsxPhotoIdlePropsOpts # Lua API 9+, options for `game.photo.set_idle_props(opts)`.
---@field hide? boolean # Suppress idle attachment props on the controlled player.
---@field clear_now? boolean # Detach active idle props immediately.

---@class BsxPhotoBoneGizmoOpts # Lua API 9+, options for `game.photo.set_bone_gizmo(opts)`.
---@field visible? boolean
---@field selected_bone? integer # 1-based bone slot (`1..19`).
---@field anatomical_limits? boolean
---@field bone? integer # Single-bone 1-based slot (`1..19`) paired with `pitch`/`yaw`/`roll`.
---@field pitch? number # Degrees (`-180.0..180.0`).
---@field yaw? number # Degrees (`-180.0..180.0`).
---@field roll? number # Degrees (`-180.0..180.0`).
---@field bones? number[][] # Sparse or 19-entry map `{[1..19] = {pitch, yaw, roll}}`.
---@field root_x? number # Root X offset in meters (`-1.5..1.5`).
---@field root_y? number # Root Y offset in meters (`-1.5..1.5`).
---@field root_z? number # Root Z offset in meters (`-1.5..1.5`).

---@class BsxPhotoClothOpts # Lua API 9+, options for `game.photo.set_cloth(opts)`.
---@field freeze? boolean
---@field wind_override? boolean
---@field wind_dir_deg? number # Degrees (`-360.0..360.0`).
---@field wind_speed? number # Speed (`0.0..50.0`).
---@field wind_lift? number # Upward lift (`-20.0..20.0`).
---@field gravity_override? boolean
---@field gravity_scale? number # Multiplier (`-5.0..5.0`).
---@field reset_cloth? boolean # Pulse cloth simulation reset frames.

---@class BsxPhotoWorldSpeedOpts # Lua API 9+, options for `game.photo.set_world_speed(opts)`.
---@field active? boolean
---@field speed? number # Local time scale multiplier (`0.0..3.0`).
---@field frozen? boolean

---@class BsxPhotoLightOpts # Lua API 9+, options for `game.photo.set_light(slot, opts)`.
---@field enabled? boolean
---@field kind? integer # Emitter kind (`0..4`: 0 point, 1 rect, 2 disk, 3 tube, 4 sphere).
---@field pos? BsxVec3|number[] # World position `{x, y, z}` or `{1, 2, 3}`.
---@field r? integer # Red channel (`0..255`).
---@field g? integer # Green channel (`0..255`).
---@field b? integer # Blue channel (`0..255`).
---@field intensity? number # Luminous intensity (`0.0..150.0`).
---@field range? number # Attenuation range in meters (`0.5..50.0`).
---@field softness? number # Softness factor (`0.01..3.0`).
---@field width? number # Area emitter width (`0.05..6.0`).
---@field height? number # Area emitter height (`0.10..6.0`).
---@field yaw? number # Aim yaw in degrees (`-180.0..180.0`).
---@field pitch? number # Aim pitch in degrees (`-89.0..89.0`).
---@field yaw_deg? number # Alias for `yaw`.
---@field pitch_deg? number # Alias for `pitch`.
---@field two_side? boolean # Double-sided area emission.

---@class BsxPhoto # Lua API 9+, native Photo Studio posing, bone gizmo/IK, cloth/wind, local time scale, and lighting (`uses: ["photo"]`).

---@class BsxGame # Lua API 2+; helpers need the IDs documented in bsx/lua/README.md.
---@field equipment BsxEquipment # API 2 function; API 3 callable table with optional equip/unequip.
---@field stats BsxStats # API 2 function; API 3 callable table with read and optional add/add_actor.
---@field weather BsxWeather # Lua API 3 callable table with optional changes methods.
---@field inventory BsxInventory # Lua API 3.
---@field world BsxWorld # Lua API 3+, approved changes script only; requires ServerCommands=1.
---@field gameplay BsxGameplay # Lua API 4+, host-owned safe modifiers (write methods require approved changes + ServerCommands=1).
---@field movement BsxMovement # Lua API 4+, host-owned Free Fly, movement speed, and jump scale modifiers.
---@field camera BsxCamera # Lua API 4+, host-owned camera pose, roll, Free Cam, DOF, FOV, and API 9+ rig/turn modifiers.
---@field appearance BsxAppearance # Lua API 4+, player part visibility overrides and customization observer.
---@field ui BsxUiGame # Lua API 4+, observed named UI panels, Quick Menu opener, and API 9+ HUD/letterbox controls.
---@field hooks BsxGameHooks # Lua API 4+, composable priority-ordered gameplay modifier hooks.
---@field tweaks BsxGameTweaks # Lua API 4+, reversible runtime ItemInfo/StoreInfo/BuffInfo/CraftToolInfo/RecipeInfo definition overrides.
---@field input BsxGameInput # Lua API 5+, input block observer, capture gate, and API 9+ gamepad camera tuning.
---@field items BsxItems # Lua API 3+ (`search` is Lua API 4+; `info` is Lua API 6+).
---@field categories BsxCategories # Lua API 4+.
---@field characters BsxCharacters # Lua API 6+.
---@field skills BsxSkills # Lua API 6+.
---@field buffs BsxBuffs # Lua API 6+.
---@field quests BsxQuests # Lua API 6+.
---@field stores BsxStores # Lua API 6+.
---@field craft_tools BsxCraftTools # Lua API 6+.
---@field recipes BsxRecipes # Lua API 7+.
---@field factions BsxFactions # Lua API 6+.
---@field fishing BsxFishing # Lua API 7+.
---@field pets BsxPets # Lua API 7+.
---@field mounts BsxMounts # Lua API 7+.
---@field minigames BsxMinigames # Lua API 7+.
---@field vfx BsxVfx # Lua API 7+, native engine .effect spawner, transform updater, and catalog.
---@field interaction BsxInteraction # Lua API 7+.
---@field combat BsxCombat # Lua API 8+, combat multipliers, hitstop, knockback, life steal, groggy, and stat bonuses.
---@field audio BsxAudioGame # Lua API 8+, native Wwise AK::SoundEngine control and observed game objects.
---@field render BsxRender # Lua API 8+, RenderDevice resolution scaling.
---@field blood BsxBlood # Lua API 9+, blood decal/splatter/pool lifetimes, body decal cap, and actor filters.
---@field physics BsxPhysics # Lua API 9+, destruction persistence/lifetime, NPC collision, and ragdoll controls.
---@field targeting BsxTargeting # Safe, Lua API 10+
---@field abilities BsxAbilities # Safe, Lua API 10+
---@field projectiles BsxProjectiles # Changes approval, Lua API 10+
---@field photo BsxPhoto # Lua API 9+, native Photo Studio posing, expressions, look-at, 19-bone gizmo/IK, cloth/wind, local time scale, and studio lights.
---@field request BsxRequest # Lua API 3, approved changes script only; absent from console.
game = {}
---@type BsxEquipment
---@overload fun(actor: integer): integer?, string?
game.equipment = {}
---@type BsxStats
---@overload fun(actor: integer): integer?, string?
game.stats = {}
---@type BsxWeather
---@overload fun(): BsxWeatherSnapshot?, string?
game.weather = {}
---@type BsxInventory
game.inventory = {}
---@type BsxWorld
game.world = {}
---@type BsxGameplay
game.gameplay = {}
---@type BsxMovement
game.movement = {}
---@type BsxCamera
game.camera = {}
---@type BsxAppearance
game.appearance = {}
---@type BsxUiGame
game.ui = {}
---@type BsxItems
game.items = {}
---@type BsxCategories
game.categories = {}
---@type BsxCharacters
game.characters = {}
---@type BsxSkills
game.skills = {}
---@type BsxBuffs
game.buffs = {}
---@type BsxQuests
game.quests = {}
---@type BsxStores
game.stores = {}
---@type BsxCraftTools
game.craft_tools = {}
---@type BsxRecipes
game.recipes = {}
---@type BsxFactions
game.factions = {}
---@type BsxFishing
game.fishing = {}
---@type BsxPets
game.pets = {}
---@type BsxMounts
game.mounts = {}
---@type BsxMinigames
game.minigames = {}
---@type BsxVfx
game.vfx = {}
---@type BsxInteraction
game.interaction = {}
---@type BsxCombat
game.combat = {}
---@type BsxAudioGame
game.audio = {}
---@type BsxRender
game.render = {}
---@type BsxBlood
game.blood = {}
---@type BsxPhysics
game.physics = {}
---@type BsxPhoto
game.photo = {}
---@type BsxRequest
game.request = {}

---Native Lua API 3 only; LuaJIT FFI is absent from safe and changes scripts.
---@module 'ffi'
ffi = nil

---Read the controlled actor's numeric address, or nil and a reason. Safe, Lua API 2+.
---@return integer? actor
---@return string? reason
function game.player() end

---Queue equipping an inventory item on FieldTime::Tick via ActorEquipment::RequestEquipItem (`[Lua] ServerCommands=1`). Changes approval, Lua API 3+; absent from console.
---@param bucket integer # External bucket tag 0..65534.
---@param index integer # Zero-based inventory index 0..32767.
---@param slot_tag? integer # Actor-relative slot tag 0..65534, or nil for automatic slot selection (`0xFFFF`).
---@return boolean? ok
---@return string? reason
function game.equipment.equip(bucket, index, slot_tag) end

---Queue unequipping a slot on FieldTime::Tick via ClientEquipment::Unequip (`[Lua] ServerCommands=1`). Changes approval, Lua API 3+; absent from console.
---@param slot_tag integer # Actor-relative slot tag 0..65534.
---@return boolean? ok
---@return string? reason
function game.equipment.unequip(slot_tag) end

---Refuses by default; with [Lua] SnapshotProvider=1 and WORLD_READY, returns copied actor snapshots. Safe, Lua API 3+.
---@param max? integer # Defaults to 64; 1..256 (host captures up to 128).
---@return BsxActorList? actors
---@return string? reason
function game.actors(max) end

---Refuses by default; with [Lua] SnapshotProvider=1 and WORLD_READY, returns {x, y, z} for a captured actor. Safe, Lua API 3+.
---@param actor integer
---@return BsxPosition? position
---@return string? reason
function game.position(actor) end

---Copy the focused character's world XYZ with SnapshotProvider=1 after WORLD_READY, or nil and a reason. Safe, Lua API 3.
---@return BsxPosition? position
---@return string? reason
function game.player_position() end

---Copy the active camera's cached XYZ observation, or nil and a reason. Safe, Lua API 3.
---@return BsxPosition? position
---@return string? reason
function game.camera_position() end

---With [Lua] SnapshotProvider=1 and WORLD_READY, returns verified state for the focused character. Safe, Lua API 3+.
---@return BsxPlayerState? state
---@return string? reason
function game.player_state() end

---With [Lua] SnapshotProvider=1 and WORLD_READY, returns one validated observation of the focused character currently controlled by the local user (transient key, character row, optional names, and world position), or nil and a reason. Safe, Lua API 3+.
---@return BsxFocusedPlayer? focused
---@return string? reason
function game.focused_player() end

---Copy an already cached item's internal name, or nil and a reason. Safe, Lua API 3.
---@param row integer # Cache ordinal 0..65534.
---@return string? name
---@return string? reason
function game.item_name(row) end

---Copy an already cached item's localized display name (requires `ItemInfo::DisplayName` and `Localization::sTextPoolManager` in `needs_ids`), or nil and a reason. Safe, Lua API 3.
---@param row integer # Cache ordinal 0..65534.
---@return string? display_name
---@return string? reason
function game.item_display_name(row) end

---Copy an already cached item's definition fields (includes `display_name` when `ItemInfo::DisplayName` and `Localization::sTextPoolManager` are declared, plus `ItemInfo::MaxStackCount`, `ItemInfo::MaxDurability`, `ItemInfo::CategoryRow`, `ItemInfo::ItemType`), or nil and a reason. Safe, Lua API 3.
---@param row integer # Cache ordinal 0..65534.
---@return BsxItemInfo? item
---@return string? reason
function game.item_info(row) end

---Page through cached item definitions whose internal or localized display name contains `substring`. Safe, Lua API 3.
---Each call inspects at most 8 cache slots within a cooperative time slice; loop on `next_cursor` or use `game.items.search` for full scans.
---Unloaded rows are not evidence that a definition is absent.
---@param substring string # Plain substring of the internal name, at most 256 bytes, no NUL.
---@param limit? integer # Matches to return, 1..8, default 8.
---@param cursor? integer # Row to start at, 0..65535, default 0.
---@param ignore_case? boolean # When true, match substring case-insensitively (ASCII); default false.
---@return BsxDefinitionEntry[]? page # Copied records; nil on refusal.
---@return integer|string|nil next # Next cursor, nil at the end; the reason when page is nil.
function game.items.find(substring, limit, cursor, ignore_case) end

---Page through cached item definitions using the bounded fast `search_table` path (up to 100 hits/call) with optional category/type filtering. Safe, Lua API 4+.
---@param query? string # Substring / numeric row or key filter, default `""`.
---@param limit? integer # Max hits `1..100`, default `50`.
---@param cursor? integer # Row to resume at `0..65535`, default `0`.
---@param opts? BsxItemSearchOptions # Optional `{ category_row, item_type }` filters.
---@return table[]? hits # Rows with `row`, `key`, `name`, optional `display_name`, `category_row`, `item_type`, `max_stack`, `max_durability`, `dyeable`.
---@return integer|string|nil next # Next cursor or nil at end; reason on nil hits.
function game.items.search(query, limit, cursor, opts) end

---Alias of `game.item_info(row)` under `game.items`; includes `cooldown_ms`. Safe, Lua API 6+.
---@param row integer # Cache ordinal 0..65534.
---@return BsxItemInfo? item
---@return string? reason
function game.items.info(row) end

---Search loaded `CategoryInfo` rows by row/key/name. Safe, Lua API 4+.
---@param query? string
---@param limit? integer # Max hits `1..100`, default `50`.
---@param cursor? integer
---@return table[]? rows
---@return integer|string|nil next_or_reason
function game.categories.find(query, limit, cursor) end

---Read a loaded `CategoryInfo` row (`row`, `key`, `name`, optional `display_name`). Safe, Lua API 4+.
---@param row integer # Category row ordinal `0..65534`.
---@return table? info
---@return string? reason
function game.categories.info(row) end

---Copy an already cached stat's internal name, or nil and a reason. Safe, Lua API 3.
---@param id integer # Compact ordinal 0..65534, not a serialized key.
---@return string? name
---@return string? reason
function game.stat_name(id) end

---Copy an already cached character definition's internal name, or nil and a reason. Safe, Lua API 3.
---@param row integer # Compact ordinal 0..65534, not a serialized key.
---@return string? name
---@return string? reason
function game.character_name(row) end

---Resolve an already cached character definition's localized display name (requires `CharacterInfoManager::sInstance`, `pa::CharacterInfoManager::vftable`, `CharacterInfoManager::sEmptyRow`, `CharacterInfo::ReadBinary`, `Localization::sTextPoolManager` in `needs_ids`), or nil and a reason. Safe, Lua API 3+.
---@param row integer # Compact ordinal 0..65534, not a serialized key.
---@return string? display_name
---@return string? reason
function game.character_display_name(row) end

---Copy raw client time, or nil and a reason. Safe, Lua API 3.
---@return BsxTime? time
---@return string? reason
function game.time() end

---Refuses by default; with [Lua] SnapshotProvider=1 and WORLD_READY, returns cutscene state boolean. Safe, Lua API 3+.
---@return boolean? in_cutscene
---@return string? reason
function game.in_cutscene() end

---Copy the controlled actor's equipment records (note: the game may reassign an item's `instance_id` across equip/unequip), or nil and a reason. Safe, Lua API 3; unavailable in the console.
---@return BsxEquipmentSnapshot? snapshot
---@return string? reason
function game.equipment_snapshot() end

---Count positive stacks of an exact row in the controlled actor's inventory. Safe, Lua API 3.
---@param item_id integer # Row ordinal 0..65534.
---@return string? count # Exact decimal count, or nil and a reason.
---@return string? reason
function game.inventory.count(item_id) end

---Copy bounded inventory records, or nil and a reason. Safe, Lua API 3; unavailable in the console.
---@param limit? integer # Defaults to 256; 1..4096.
---@return BsxInventorySnapshot? snapshot
---@return string? reason
function game.inventory.list(limit) end

---Queue adding items via server-thread InsertIntoHolder/ApplyPlannedItem (`[Lua] ServerCommands=1`). Changes approval, Lua API 3+.
---@param row integer # ItemInfo compact row ordinal 0..65534.
---@param count integer # 1..10000000.
---@return boolean? ok
---@return string? reason
function game.inventory.add(row, count) end

---Queue removing items at bucket/slot via server-thread RemoveAtSlot (`[Lua] ServerCommands=1`). Changes approval, Lua API 3+.
---@param bucket integer # 0..65534.
---@param slot integer # 0..32767.
---@param count integer # 1..10000000.
---@return boolean? ok
---@return string? reason
function game.inventory.remove(bucket, slot, count) end

---Read the most recently observed map destination pin (`[Lua] SnapshotProvider=1`). Safe, Lua API 3+.
---@return BsxMapMarker? marker # Coordinates and sequence, or nil and a reason.
---@return string? reason
function game.world.map_marker() end

---Read the most recently observed lock-on / target actor (`[Lua] SnapshotProvider=1`). Safe, Lua API 3+.
---@return BsxTargetInfo? target # Actor key (0 when none), sequence, age_ms, and optional captured actor details.
---@return string? reason
function game.world.target() end

---Return the active world time scale multiplier controlled by BSX (default 1.0). Safe, Lua API 3+.
---@return number scale
function game.world.time_scale() end

---Queue changing field time of day on FieldTime::Tick (`[Lua] ServerCommands=1`). Changes approval, Lua API 3+.
---@param hour integer # 0..23.
---@param minute integer # 0..59.
---@param second? integer # 0..59, default 0.
---@param same_day? boolean # Default false.
---@return boolean? ok
---@return string? reason
function game.world.set_time(hour, minute, second, same_day) end

---Queue a weather override on FieldTime::Tick (`[Lua] ServerCommands=1`). Changes approval, Lua API 3+.
---@param options BsxWeatherOverride
---@return boolean? ok
---@return string? reason
function game.world.set_weather(options) end

---Remove BSX's active weather override (`[Lua] ServerCommands=1`). Changes approval, Lua API 3+.
---@return boolean? ok
---@return string? reason
function game.world.reset_weather() end

---Queue a server-thread teleport of the controlled actor (`[Lua] ServerCommands=1`). Changes approval, Lua API 3+.
---@param x number
---@param y number
---@param z number
---@param yaw_deg? number
---@param snap_to_ground? boolean # Query loaded terrain height at (x, z) and watch up to 5s to land cleanly on surface.
---@return boolean? ok
---@return string? reason
function game.world.teleport(x, y, z, yaw_deg, snap_to_ground) end

---Set BSX's world time scale multiplier via FrameTimer::PrimaryScaleStore (`[Lua] ServerCommands=1`). Changes approval, Lua API 3+.
---@param scale number # Finite 0.1..3.0 (1.0 restores normal speed).
---@return boolean? ok
---@return string? reason
function game.world.set_time_scale(scale) end

---Read active interaction hold duration override in seconds, or nil when native default applies. Safe, Lua API 4+.
---@return number? seconds
function game.gameplay.interact_hold() end

---Override positive interaction key-hold duration in seconds (0.0 for instant, or nil to restore native). Changes approval, Lua API 4+.
---@param seconds? number # Finite 0.0..5.0, or nil to disable override.
---@return boolean? ok
---@return string? reason
function game.gameplay.set_interact_hold(seconds) end

---Read current item durability wear multiplier (1.0 = normal wear, 0.0 = unbreakable). Safe, Lua API 4+.
---@return number scale
function game.gameplay.durability_wear() end

---Scale negative item durability deltas on equip/gear (0.0 = unbreakable, 1.0 = normal). Changes approval, Lua API 4+.
---@param scale number # Finite 0.0..1.0.
---@return boolean? ok
---@return string? reason
function game.gameplay.set_durability_wear(scale) end

---Read current gather/loot-catch quantity multiplier (1 = normal). Safe, Lua API 4+.
---@return integer multiplier
function game.gameplay.gather_multiplier() end

---Multiply gather/loot-catch item quantity (1..10). Changes approval, Lua API 4+.
---@param mult integer # Integer 1..10.
---@return boolean? ok
---@return string? reason
function game.gameplay.set_gather_multiplier(mult) end

---Read active damage dealt multiplier for player-sourced hits (1.0 = normal). Safe, Lua API 4+.
---@return number scale
function game.gameplay.damage_dealt() end

---Scale outgoing damage deltas dealt to non-player actors (0.0..20.0). Changes approval, Lua API 4+.
---@param scale number # Finite 0.0..20.0 (1.0 restores normal damage).
---@return boolean? ok
---@return string? reason
function game.gameplay.set_damage_dealt(scale) end

---Read active damage taken multiplier for the player actor (1.0 = normal, 0.0 = God Mode). Safe, Lua API 4+.
---@return number scale
function game.gameplay.damage_taken() end

---Scale incoming damage deltas taken by the player actor (0.0..5.0; 0.0 disables incoming damage). Changes approval, Lua API 4+.
---@param scale number # Finite 0.0..5.0 (1.0 restores normal damage).
---@return boolean? ok
---@return string? reason
function game.gameplay.set_damage_taken(scale) end

---Read active sublevel skill XP multiplier (1.0 = normal). Safe, Lua API 4+.
---@return number multiplier
function game.gameplay.skill_xp_multiplier() end

---Multiply sublevel skill experience gains (0.0..100.0; 1.0 = normal). Changes approval, Lua API 4+.
---@param mult number # Finite 0.0..100.0.
---@return boolean? ok
---@return string? reason
function game.gameplay.set_skill_xp_multiplier(mult) end

---Read whether infinite ammo saving is active. Safe, Lua API 4+.
---@return boolean enabled
function game.gameplay.ammo_saving() end

---Toggle host-owned ammunition saving override (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.
---@param enabled boolean
---@return boolean? ok
---@return string? reason
function game.gameplay.set_ammo_saving(enabled) end

---Read current infinite items mode (0=off, 1=keep amounts > 1, 2=never consume). Safe, Lua API 4+.
---@return integer mode
function game.gameplay.infinite_items() end

---Set host-owned infinite items mode (0=off, 1=keep > 1, 2=never consume) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.
---@param mode integer # 0, 1, or 2.
---@return boolean? ok
---@return string? reason
function game.gameplay.set_infinite_items(mode) end

---Read player stamina consumption multiplier (1.0 = normal, 0.0 = infinite stamina). Safe, Lua API 4+.
---@return number scale
function game.gameplay.stamina_cost_scale() end

---Scale player stamina consumption deltas (0.0..5.0; 0.0 = no stamina drain). Changes approval, Lua API 4+.
---@param scale number # Finite 0.0..5.0.
---@return boolean? ok
---@return string? reason
function game.gameplay.set_stamina_cost_scale(scale) end

---Read player MP consumption multiplier (1.0 = normal, 0.0 = infinite MP). Safe, Lua API 4+.
---@return number scale
function game.gameplay.mp_cost_scale() end

---Scale player MP consumption deltas (0.0..5.0; 0.0 = no MP drain). Changes approval, Lua API 4+.
---@param scale number # Finite 0.0..5.0.
---@return boolean? ok
---@return string? reason
function game.gameplay.set_mp_cost_scale(scale) end

---Read whether flight freedom (no-fly/summon bypass) is active. Safe, Lua API 4+.
---@return boolean enabled
function game.gameplay.flight_freedom() end

---Toggle host-owned flight and mount-summon zone freedom (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.
---@param enabled boolean
---@return boolean? ok
---@return string? reason
function game.gameplay.set_flight_freedom(enabled) end

---Read whether rest / time-wrap cooldown bypass is active. Safe, Lua API 4+.
---@return boolean enabled
function game.gameplay.no_timewrap_cooldown() end

---Toggle host-owned time-wrap / rest cooldown bypass (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.
---@param enabled boolean
---@return boolean? ok
---@return string? reason
function game.gameplay.set_no_timewrap_cooldown(enabled) end

---Read active parry / just-dodge window scale (1.0 = normal). Safe, Lua API 4+.
---@return number scale
function game.gameplay.parry_window_scale() end

---Scale parry / just-dodge distance window threshold (0.5..5.0; 1.0 = normal). Changes approval, Lua API 4+.
---@param scale number # Finite 0.5..5.0.
---@return boolean? ok
---@return string? reason
function game.gameplay.set_parry_window_scale(scale) end

---Read active slow-menu time scale override, or nil when native applies. Safe, Lua API 4+.
---@return number? scale
function game.gameplay.menu_time_scale() end

---Override slow-menu world time scale (0.0 = full pause in slow menus, or nil to restore native) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.
---@param scale? number # Finite 0.0..1.0, or nil to disable override.
---@return boolean? ok
---@return string? reason
function game.gameplay.set_menu_time_scale(scale) end

---Read active camera FOV override in degrees, or nil when native applies. Safe, Lua API 4+.
---@return number? degrees
function game.camera.fov() end

---Override camera field of view in degrees (30.0..140.0, or nil to restore native FOV) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.
---@param degrees? number # Finite 30.0..140.0, or nil to disable override.
---@return boolean? ok
---@return string? reason
function game.camera.set_fov(degrees) end

---Read active direct game speed override, or nil when native/relative time scale applies. Safe, Lua API 4+.
---@return number? scale
function game.world.game_speed() end

---Override global game speed directly (0.05..5.0, or nil to restore native) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.
---@param scale? number # Finite 0.05..5.0, or nil to disable override.
---@return boolean? ok
---@return string? reason
function game.world.set_game_speed(scale) end

---Read whether stealth / enemy awareness hide for the player is active. Safe, Lua API 4+.
---@return boolean enabled
function game.gameplay.stealth() end

---Toggle host-owned stealth override hiding controlled player target evaluation (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.
---@param enabled boolean
---@return boolean? ok
---@return string? reason
function game.gameplay.set_stealth(enabled) end

---Read whether no-wanted / no-crime bypass is active. Safe, Lua API 4+.
---@return boolean enabled
function game.gameplay.no_wanted() end

---Toggle host-owned bounty and crime evaluation bypass (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.
---@param enabled boolean
---@return boolean? ok
---@return string? reason
function game.gameplay.set_no_wanted(enabled) end

---Read active shop price multiplier (1.0 = normal). Safe, Lua API 4+.
---@return number scale
function game.gameplay.shop_price_scale() end

---Scale adjusted merchant quotes (0.0..5.0; 0.0 = free, 1.0 = normal) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.
---@param scale number # Finite 0.0..5.0.
---@return boolean? ok
---@return string? reason
function game.gameplay.set_shop_price_scale(scale) end

---Read active consumable/item cooldown duration multiplier (1.0 = normal). Safe, Lua API 6+.
---@return number scale
function game.gameplay.item_cooldown_scale() end

---Scale item cooldown durations via `ItemTiming::InitializeFromItem` (0.0..10.0; 0.0 = instant, 1.0 = normal) (`[Lua] ServerCommands=1`). Changes approval, Lua API 6+.
---@param scale number # Finite 0.0..10.0.
---@return boolean? ok
---@return string? reason
function game.gameplay.set_item_cooldown_scale(scale) end

---Read active gathering/collect drop-rate multiplier (1.0 = normal). Safe, Lua API 6+.
---@return number scale
function game.gameplay.loot_drop_scale() end

---Scale additional collect drop rate via `GimmickEventHandlerData_SetAdditionalCollectDropRate::StoreRate` (0.0..20.0; 1.0 = normal) (`[Lua] ServerCommands=1`). Changes approval, Lua API 6+.
---@param scale number # Finite 0.0..20.0.
---@return boolean? ok
---@return string? reason
function game.gameplay.set_loot_drop_scale(scale) end

---Read whether Free Fly mode is active. Safe, Lua API 4+.
---@return boolean enabled
function game.movement.free_fly() end

---Toggle host-owned camera-relative Free Fly mode (WASD, Space/Ctrl/C, Shift boost) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.
---@param enabled boolean
---@return boolean? ok
---@return string? reason
function game.movement.set_free_fly(enabled) end

---Read Free Fly speed in world units per second (default 25.0). Safe, Lua API 4+.
---@return number speed
function game.movement.fly_speed() end

---Set Free Fly base speed in world units per second (5.0..200.0) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.
---@param speed number # Finite 5.0..200.0.
---@return boolean? ok
---@return string? reason
function game.movement.set_fly_speed(speed) end

---Read horizontal movement speed multiplier (1.0 = normal). Safe, Lua API 4+.
---@return number scale
function game.movement.speed() end

---Scale player horizontal movement speed (0.1..10.0; 1.0 = normal) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.
---@param scale number # Finite 0.1..10.0.
---@return boolean? ok
---@return string? reason
function game.movement.set_speed(scale) end

---Read upward jump / launch boost multiplier (1.0 = normal). Safe, Lua API 4+.
---@return number scale
function game.movement.jump_scale() end

---Scale player upward jump impulse multiplier (0.1..5.0; 1.0 = normal) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.
---@param scale number # Finite 0.1..5.0.
---@return boolean? ok
---@return string? reason
function game.movement.set_jump_scale(scale) end

---Read live composed camera world pose, forward/right/up vectors, FOV, and roll angle. Safe, Lua API 4+.
---@return BsxCameraPose? pose
---@return string? reason
function game.camera.pose() end

---@class BsxScreenPos
---@field x number Projected screen X in viewport pixels.
---@field y number Projected screen Y in viewport pixels.
---@field depth number Forward distance along the camera axis (positive is in front of camera).
---@field visible boolean True when `depth > 0.01`.
---@field on_screen boolean True when visible and within current viewport bounds.

---Project a 3D world coordinate into screen-space viewport coordinates using camera pose/FOV; Safe, Lua API 4+.
---@param x number # World X coordinate.
---@param y number # World Y coordinate.
---@param z number # World Z coordinate.
---@return BsxScreenPos|nil pos # Projected position table, or nil when camera pose is unavailable.
---@return string? reason # Failure reason when nil.
function game.camera.world_to_screen(x, y, z) end

---Read active camera roll tilt in degrees (-180.0..180.0; 0.0 = level). Safe, Lua API 4+.
---@return number degrees
function game.camera.roll() end

---Set camera roll tilt around look direction in degrees (-180.0..180.0; 0.0 = level) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.
---@param degrees number # Finite -180.0..180.0.
---@return boolean? ok
---@return string? reason
function game.camera.set_roll(degrees) end

---Read whether Free Cam mode is active. Safe, Lua API 4+.
---@return boolean enabled
function game.camera.free_cam() end

---Toggle host-owned Free Cam mode (detaches camera with WASD + E/Q/Space/Ctrl/C, Shift fast, Alt slow; locks player velocity) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.
---@param enabled boolean
---@return boolean? ok
---@return string? reason
function game.camera.set_free_cam(enabled) end

---Read Free Cam speed in world units per second (default 20.0). Safe, Lua API 4+.
---@return number speed
function game.camera.free_cam_speed() end

---Set Free Cam speed in world units per second (1.0..200.0) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.
---@param speed number # Finite 1.0..200.0.
---@return boolean? ok
---@return string? reason
function game.camera.set_free_cam_speed(speed) end

---Set Free Cam world position directly (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.
---API 9+ can restore the full forward vector from game.camera.pose() while Free Cam is enabled. Roll stays separate.
---@param x number
---@param y number
---@param z number
---@param fwd_x? number # Supply all three finite components of a nonzero vector, or omit all three.
---@param fwd_y? number
---@param fwd_z? number
---@return boolean? ok
---@return string? reason
function game.camera.set_free_cam_pos(x, y, z, fwd_x, fwd_y, fwd_z) end

---Read configured Depth of Field override and last live composed camera DOF values. Safe, Lua API 4+.
---@return BsxCameraDof? dof
---@return string? reason
function game.camera.dof() end

---Override camera Depth of Field settings (`{ enabled?, focus_distance?, focal_length?, aperture?, bokeh_size? }`), or nil to restore native DOF (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.
---@param options? BsxCameraDofOptions
---@return boolean? ok
---@return string? reason
function game.camera.set_dof(options) end

---Query terrain surface ground height Y at world coordinates `(x, z)`. Safe, Lua API 4+.
---@param x number
---@param z number
---@return number? y
---@return string? reason
function game.world.ground_height(x, z) end

---Cast along the live camera crosshair up to `max_distance` meters (2.0..1000.0, default 250.0) using 3D physics raycast when available on FRAME, falling back to terrain ground height. Safe, Lua API 4+.
---@param max_distance? number
---@return BsxRaycastHit? hit
---@return string? reason
function game.world.raycast(max_distance) end

---Cast a 3D physics segment raycast from `(x1, y1, z1)` to `(x2, y2, z2)` (segment > 1e-4m, clamped at 1000.0m; optional layer 0..511, 0 uses default 0x55). Safe, Lua API 7+ (SnapshotProvider=1).
---@param x1 number
---@param y1 number
---@param z1 number
---@param x2 number
---@param y2 number
---@param z2 number
---@param layer? integer
---@return BsxRaycastSegmentResult? hit
---@return string? reason
function game.world.raycast_segment(x1, y1, z1, x2, y2, z2, layer) end

---Cast a directed 3D physics raycast from `(ox, oy, oz)` along `(dx, dy, dz)` up to `max_dist` meters (1e-4 < max_dist <= 1000.0; optional layer 0..511, 0 uses default 0x55). Safe, Lua API 7+ (SnapshotProvider=1).
---@param ox number
---@param oy number
---@param oz number
---@param dx number
---@param dy number
---@param dz number
---@param max_dist number
---@param layer? integer
---@return BsxRaycastSegmentResult? hit
---@return string? reason
function game.world.raycast_dir(ox, oy, oz, dx, dy, dz, max_dist, layer) end

---Read last observed World Map zoom level (open World Map once first). Safe, Lua API 4+.
---@return number? zoom
---@return string? reason
function game.world.map_zoom() end

---Read active World Map zoom multiplier (1.0 = normal). Safe, Lua API 4+.
---@return number scale
function game.world.map_zoom_scale() end

---Set World Map zoom multiplier (0.2..4.0; 1.0 = normal) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.
---@param scale number # Finite 0.2..4.0.
---@return boolean? ok
---@return string? reason
function game.world.set_map_zoom_scale(scale) end

---Read active crafting material cost multiplier (0.0 = free crafting, 1.0 = normal). Safe, Lua API 4+.
---@return number scale
function game.gameplay.craft_cost_scale() end

---Set crafting material cost scale (0.0..1.0; 0.0 = free crafting via material-save chance override, 1.0 = normal) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.
---@param scale number # Finite 0.0..1.0.
---@return boolean? ok
---@return string? reason
function game.gameplay.set_craft_cost_scale(scale) end

---List observed player appearance part visibility keys, resolved names, native values, and overrides. Safe, Lua API 4+.
---@return BsxAppearancePart[]? parts
---@return string? reason
function game.appearance.parts() end

---Override visibility for a player appearance part key (`-1` = native, `0` = hide, `1` = show) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.
---@param key integer # Nonzero IndexedStringA part key.
---@param mode integer # -1 = native, 0 = hide, 1 = show.
---@return boolean? ok
---@return string? reason
function game.appearance.set_part_visibility(key, mode) end

---Clear all script part visibility overrides back to native evaluation (`-1`) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.
---@return boolean? ok
---@return string? reason
function game.appearance.clear_part_overrides() end

---Read observed character customization mesh part and decoration edits captured during character creation. Safe, Lua API 4+.
---@return BsxCustomizationState? state
---@return string? reason
function game.appearance.customization() end

---List valid UI panel names observed through UiPanelManager in the current session. Safe, Lua API 4+.
---@return string[]? panels
---@return string? reason
function game.ui.observed_panels() end

---Read live UI screen state (World Map open, Main Menu open, active menu/pause scale) via UiControlManager::GetMenuTimeScale. Safe, Lua API 8+.
---@return BsxUiState? state
---@return string? reason
function game.ui.state() end

---Queue opening a known-safe or observed UI panel by name (`UiPanelManager` on the next field tick, or `UiCommandQueue::EnqueueNamedPanel` fallback) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.
---@param panel_name string
---@return boolean? ok
---@return string? reason
function game.ui.open_panel(panel_name) end

---Refuses by default; with [Lua] SnapshotProvider=1 and WORLD_READY, returns cached stat snapshot for a captured actor. Safe, Lua API 3+.
---@param actor integer
---@param stat_id integer # 0..65534.
---@return BsxStatSnapshot? stat
---@return string? reason
function game.stats.read(actor, stat_id) end

---Page through cached stat definitions. Safe, Lua API 3.
---Each call inspects at most 8 cache slots; continue with the returned cursor on a later frame.
---@param limit? integer # Records to return, 1..8, default 8.
---@param cursor? integer # Row to start at, 0..65535, default 0.
---@return BsxDefinitionEntry[]? page # Copied records; nil on refusal.
---@return integer|string|nil next # Next cursor, nil at the end; the reason when page is nil.
function game.stats.list(limit, cursor) end

---Refuses by default (`ServerCommands=0`); with `[Lua] ServerCommands=1`, exact build match, and WORLD_READY, queues a server-thread stat delta. Changes approval, Lua API 3+.
---@param stat_id integer # Stat row ordinal 0..65534 (e.g. 0=Hp, 25=Stamina, 26=Mp).
---@param delta integer # Nonzero delta in -1000000..1000000.
---@return boolean? ok # True when queued, or nil and a reason.
---@return string? reason
function game.stats.add(stat_id, delta) end

---Queue a server-thread stat delta on a specific actor identified by its key (`[Lua] ServerCommands=1`). Changes approval, Lua API 3+.
---@param actor_key integer # Nonzero unsigned 32-bit actor key from game.actors() or game.world.target().
---@param stat_id integer # Stat row ordinal 0..65534 (e.g. 0=Hp).
---@param delta integer # Nonzero delta in -100000000..100000000.
---@return boolean? ok # True when queued, or nil and a reason.
---@return string? reason
function game.stats.add_actor(actor_key, stat_id, delta) end

---Scale native rain and snow getters; separate precipitation opt-in is required. Changes approval, Lua API 3.
---@param rain_factor number # Finite 0..1.
---@param snow_factor number # Finite 0..1.
---@return boolean? ok # True, or nil and a reason.
---@return string? reason
function game.weather.scale_precipitation(rain_factor, snow_factor) end

---Unclamped sum of two climate terms: the first step of the native dust calculation, not the visible
---intensity. Safe, Lua API 3; declare the IDs listed in the guide, including 1330 and 1331.
---@return number? dust # Or nil and a reason.
---@return string? reason
function game.weather.dust_base_unclamped() end

---Release this script's precipitation policy. Changes approval, Lua API 3.
---@return boolean? ok # True, or nil and a reason.
---@return string? reason
function game.weather.reset_precipitation() end

---Queue an equipment request; true means the expected packet was accepted, not applied. Changes approval, Lua API 3.
---@param bucket integer # External tag 0..65534.
---@param index integer # Inventory index 0..32767.
---@param slot_tag integer # Actor-relative tag 0..32767.
---@return boolean? ok
---@return string? reason
function game.request.equip(bucket, index, slot_tag) end

---Queue an unequip request; true means the expected packet was accepted, not applied. Changes approval, Lua API 3.
---@param slot_tag integer # Actor-relative tag 0..32767.
---@return boolean? ok
---@return string? reason
function game.request.unequip(slot_tag) end

---Queue one default use of an existing inventory item. Changes approval, Lua API 3.
---@param bucket integer # External tag 0..65534.
---@param index integer # Inventory index 0..32767.
---@return boolean? ok # Packet accepted, not proof of consumption.
---@return string? reason
function game.request.use_item(bucket, index) end

---@class BsxGameHookOpts
---@field priority? integer # Composition order (-1000..1000, default 0; ties break by folder, id).
---@field mult? number # Multiplier term (0.0..100.0, default 1.0): `acc = acc * mult + add`.
---@field add? number # Additive term (-1000.0..1000.0, default 0.0).
---@field enabled? boolean # Start active (default true).
---@field target? 'dealt'|'taken' # Applies to `on_damage` channel (default `'dealt'`).

---@class BsxGameHookInfo
---@field folder string
---@field id integer
---@field channel string
---@field target? string
---@field priority integer
---@field mult number
---@field add number
---@field enabled boolean

---@class BsxGameHookHandle # Returned by `game.hooks.add`; auto-removed on stop/reload.
local game_hook = {}

---Update hook parameters (`priority`, `mult`, `add`, `enabled`, `target`) and recompute the composed multiplier. Changes approval, Lua API 4+.
---@param opts BsxGameHookOpts
---@return boolean? ok
---@return string? reason
function game_hook:set(opts) end

---Enable or pause this hook handle without removing it, recomputing the composed multiplier. Changes approval, Lua API 4+.
---@param enabled boolean
---@return boolean? ok
---@return string? reason
function game_hook:enable(enabled) end

---Remove this hook immediately and recompute the composed multiplier. Changes approval, Lua API 4+.
---@return boolean removed
---@return string? reason
function game_hook:remove() end

---Return whether this hook is registered, enabled and free of a setter failure. Safe, Lua API 4+.
---@return boolean active
function game_hook:active() end

---@class BsxGameHooks
game.hooks = {}

---Register a composable priority-ordered gameplay multiplier hook (`on_damage`, `on_stamina_cost`, `on_mp_cost`, `on_shop_price`, `on_craft_cost`, `on_gather_mult`, `on_parry_window`, `on_move_speed`, `on_jump_scale`, `on_skill_xp`, `on_durability_wear`, `on_item_cooldown`, `on_loot_drop`, `on_catch_quantity`, `on_trap_chance`, `on_parry_range`, `on_wind`, `on_conquest_gauge`, `on_boss_rush_limit`, `on_camera_distance`, `on_camera_turn_speed`, `on_gamepad_sensitivity`, `on_blood_decal_lifetime`, `on_blood_splatter_scale`, `on_destruction_lifetime`) (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+ (`on_item_cooldown`/`on_loot_drop` use API 6+; API 7 channels added in Lua API 7; camera/gamepad/blood/physics channels added in Lua API 9).
---@param channel 'on_damage'|'on_stamina_cost'|'on_mp_cost'|'on_shop_price'|'on_craft_cost'|'on_gather_mult'|'on_parry_window'|'on_move_speed'|'on_jump_scale'|'on_skill_xp'|'on_durability_wear'|'on_item_cooldown'|'on_loot_drop'|'on_catch_quantity'|'on_trap_chance'|'on_parry_range'|'on_wind'|'on_conquest_gauge'|'on_boss_rush_limit'|'on_camera_distance'|'on_camera_turn_speed'|'on_gamepad_sensitivity'|'on_blood_decal_lifetime'|'on_blood_splatter_scale'|'on_destruction_lifetime'
---@param opts? BsxGameHookOpts
---@return BsxGameHookHandle? handle
---@return string? reason
function game.hooks.add(channel, opts) end

---List active composable hooks across all scripts (optionally filtered by channel). Safe, Lua API 4+.
---@param channel? string
---@return BsxGameHookInfo[] hooks
function game.hooks.list(channel) end

---@class BsxItemTweakFields
---@field max_stack? integer # Positive max stack count override (`1..1000000000`).
---@field max_durability? integer # 16-bit max durability override (`0..65535`; `65535` disables base wear).
---@field cooldown_ms? integer # Item cooldown override in ms (`0..3600000`), requires per-item CooldownTripletStorage; Lua API 6+.

---@class BsxItemTweakEntry
---@field row integer
---@field orig_max_stack integer
---@field orig_max_durability integer
---@field orig_cooldown_ms? integer
---@field max_stack integer
---@field max_durability integer
---@field cooldown_ms? integer
---@field owners string[]

---@class BsxStoreTweakFields
---@field sell_percents? integer # Store price multiplier percentage (`0..10000`).
---@field sellable_stock_count? integer # Sellable stock count (`-1..1000000`).
---@field buyable_stock_count? integer # Buyable stock count (`-1..1000000`).
---@field is_blocked? boolean
---@field fixed_price? boolean
---@field reset_day? integer # Restock interval days (`0..365`).
---@field reset_hour? integer # Restock interval hours (`0..23`).

---@class BsxBuffTweakFields
---@field min_level? integer # Minimum buff level (`0..1000`).
---@field max_level? integer # Maximum buff level (`0..1000`).
---@field use_global_timer? boolean

---@class BsxCraftToolTweakFields
---@field is_blocked? boolean
---@field fail_item_row? integer # Output item row on craft failure (`0..65535`).

---@class BsxGameTweaks
game.tweaks = {}

---Non-destructively override loaded ItemInfo definition fields (`max_stack`, `max_durability`), automatically reverting on revert/stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.
---@param row integer # Item definition row ordinal `0..65535`.
---@param fields BsxItemTweakFields
---@return boolean? ok
---@return string? reason
function game.tweaks.set_item(row, fields) end

---Revert this script's ItemInfo override for `row` (restoring original values if no other script overrides it). Changes approval, Lua API 4+.
---@param row integer # Item definition row ordinal `0..65535`.
---@return boolean? reverted
---@return string? reason
function game.tweaks.revert_item(row) end

---Revert all ItemInfo and gameplay overrides created by this script. Changes approval, Lua API 4+.
---@return boolean? ok
---@return string? reason
function game.tweaks.revert_all() end

---List all active runtime ItemInfo definition overrides and saved original values. Safe, Lua API 4+.
---@return BsxItemTweakEntry[] entries
function game.tweaks.list() end

---Override a named gameplay multiplier/toggle with automatic revert on revert/stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 4+.
---@param key string # Gameplay key (e.g. `"damage_dealt"`, `"stamina_cost_scale"`, `"gather_multiplier"`, `"parry_window_scale"`, `"ammo_saving"`).
---@param value number|boolean # Numeric scale/integer or boolean toggle.
---@return boolean? ok
---@return string? reason
function game.tweaks.set_gameplay(key, value) end

---Revert this script's gameplay override for `key`. Changes approval, Lua API 4+.
---@param key string
---@return boolean? reverted
---@return string? reason
function game.tweaks.revert_gameplay(key) end

---List all active runtime gameplay overrides with originals and owning script folders. Safe, Lua API 4+.
---@return table[] entries
function game.tweaks.gameplay_list() end

---Override StoreInfo definition fields (`sell_percents`, `sellable_stock_count`, `buyable_stock_count`, `is_blocked`, `fixed_price`, `reset_day`, `reset_hour`) (`[Lua] ServerCommands=1`). Changes approval, Lua API 6+.
---@param row integer # Store definition row ordinal `0..65535`.
---@param fields BsxStoreTweakFields
---@return boolean? ok
---@return string? reason
function game.tweaks.set_store(row, fields) end

---Revert this script's StoreInfo override for `row`. Changes approval, Lua API 6+.
---@param row integer
---@return boolean? reverted
---@return string? reason
function game.tweaks.revert_store(row) end

---List all active runtime StoreInfo overrides with owning script folders. Safe, Lua API 6+.
---@return table[] entries
function game.tweaks.store_list() end

---Override BuffInfo definition fields (`min_level`, `max_level`, `use_global_timer`) (`[Lua] ServerCommands=1`). Changes approval, Lua API 6+.
---@param row integer # Buff definition row ordinal `0..65535`.
---@param fields BsxBuffTweakFields
---@return boolean? ok
---@return string? reason
function game.tweaks.set_buff(row, fields) end

---Revert this script's BuffInfo override for `row`. Changes approval, Lua API 6+.
---@param row integer
---@return boolean? reverted
---@return string? reason
function game.tweaks.revert_buff(row) end

---List all active runtime BuffInfo overrides with owning script folders. Safe, Lua API 6+.
---@return table[] entries
function game.tweaks.buff_list() end

---Override CraftToolInfo definition fields (`is_blocked`, `fail_item_row`) (`[Lua] ServerCommands=1`). Changes approval, Lua API 6+.
---@param row integer # Craft tool definition row ordinal `0..65535`.
---@param fields BsxCraftToolTweakFields
---@return boolean? ok
---@return string? reason
function game.tweaks.set_craft_tool(row, fields) end

---Revert this script's CraftToolInfo override for `row`. Changes approval, Lua API 6+.
---@param row integer
---@return boolean? reverted
---@return string? reason
function game.tweaks.revert_craft_tool(row) end

---List all active runtime CraftToolInfo overrides with owning script folders. Safe, Lua API 6+.
---@return table[] entries
function game.tweaks.craft_tool_list() end

---Lua API 5+: input, actor proximity, camera unprojection, appearance presets, dyeability.
---@class BsxInputBlockFlags
---@field valid boolean
---@field move_blocked integer
---@field mode integer
---@field expected_mode integer
---@field capture_keyboard boolean
---@field capture_mouse boolean
---@field capture_camera boolean
---@field blocked boolean

---@class BsxGameInput # Lua API 5+, input block observer and auto-reverting capture gate.
game.input = {}

---Read native ClientInputActorComponent::BlockFlags and active Lua capture flags (`[Lua] ServerCommands=1` / `ControlGateBranch`). Safe, Lua API 5+.
---@return BsxInputBlockFlags? flags
---@return string? reason
function game.input.block_flags() end

---Suppress game player movement/camera/mouse input (`nil` clears). Automatically releases on overlay open, pause, unload, reload, or error (`[Lua] ServerCommands=1`). Changes approval, Lua API 5+.
---@param opts? { keyboard?: boolean, mouse?: boolean, camera?: boolean }
---@return boolean? ok
---@return string? reason
function game.input.set_capture(opts) end

---Find nearby non-controlled actors sorted by 3D distance (`[Lua] SnapshotProvider=1`). Safe, Lua API 5+.
---@param radius? number # Search radius in meters `0.5..500.0` (default `50.0`).
---@param limit? integer # Maximum actors returned `1..64` (default `16`).
---@return table[] actors
---@return string? reason
function game.actors.nearby(radius, limit) end

---Compute 2D screen-space bounding box for an actor key using active camera pose. Safe, Lua API 5+.
---@param actor_key integer
---@param height_m? number # Approximate height in meters `0.2..10.0` (default `1.8`).
---@return table? bounds
---@return string? reason
function game.actors.screen_bounds(actor_key, height_m) end

---Invert screen pixel coordinates `(sx, sy)` into a world-space ray `{ ox, oy, oz, dx, dy, dz }` using the active camera pose. Safe, Lua API 5+.
---@param sx number
---@param sy number
---@return table? ray
---@return string? reason
function game.camera.unproject_ray(sx, sy) end

---Export current appearance part visibility overrides and customization metadata as a serializable preset table. Safe, Lua API 5+.
---@return table? preset
---@return string? reason
function game.appearance.export_preset() end

---Apply a serialized appearance preset table; part overrides revert automatically on unload/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 5+.
---@param preset table
---@return boolean? ok
---@return string? reason
function game.appearance.apply_preset(preset) end

---Check whether an ItemInfo definition row is flagged dyeable (`ItemInfo::IsDyeable`). Safe, Lua API 5+.
---@param row integer # Item definition row ordinal `0..65534`.
---@return boolean? dyeable
---@return string? reason
function game.item_is_dyeable(row) end

---Search loaded `CharacterInfo` rows by row/key/internal name/display name. Safe, Lua API 6+.
---@param query? string # Optional substring or row/key number.
---@param limit? integer # Maximum matches `1..100` (default `50`).
---@param cursor? integer # Row ordinal cursor to resume from (default `0`).
---@return table[]? rows
---@return integer|string|nil next_or_reason
function game.characters.find(query, limit, cursor) end

---Read a loaded `CharacterInfo` row (`row`, `key`, `name`, `display_name?`, `is_farm_animal`, `status_group_row`). Safe, Lua API 6+.
---@param row integer # Character row ordinal `0..65534`.
---@return table? info
---@return string? reason
function game.characters.info(row) end

---Search loaded `SkillInfo` rows by row/key/name. Safe, Lua API 6+.
---@param query? string
---@param limit? integer
---@param cursor? integer
---@return table[]? rows
---@return integer|string|nil next_or_reason
function game.skills.find(query, limit, cursor) end

---Read a loaded `SkillInfo` row (`row`, `key`, `name`, `apply_type`). Safe, Lua API 6+.
---@param row integer # Skill row ordinal `0..65534`.
---@return table? info
---@return string? reason
function game.skills.info(row) end

---Search loaded `BuffInfo` rows by row/key/name. Safe, Lua API 6+.
---@param query? string
---@param limit? integer
---@param cursor? integer
---@return table[]? rows
---@return integer|string|nil next_or_reason
function game.buffs.find(query, limit, cursor) end

---Read a loaded `BuffInfo` row (`row`, `key`, `name`, `min_level`, `max_level`, `use_global_timer`). Safe, Lua API 6+.
---@param row integer # Buff row ordinal `0..65534`.
---@return table? info
---@return string? reason
function game.buffs.info(row) end

---Search loaded `QuestInfo` rows by row/key/name. Safe, Lua API 6+.
---@param query? string
---@param limit? integer
---@param cursor? integer
---@return table[]? rows
---@return integer|string|nil next_or_reason
function game.quests.find(query, limit, cursor) end

---Read a loaded `QuestInfo` row (`row`, `key`, `name`). Safe, Lua API 6+.
---@param row integer # Quest row ordinal `0..65534`.
---@return table? info
---@return string? reason
function game.quests.info(row) end

---Search loaded `StoreInfo` rows by row/key/name. Safe, Lua API 6+.
---@param query? string
---@param limit? integer
---@param cursor? integer
---@return table[]? rows
---@return integer|string|nil next_or_reason
function game.stores.find(query, limit, cursor) end

---Read a loaded `StoreInfo` row (`row`, `key`, `name`, `sell_percents`, `sellable_stock_count`, `buyable_stock_count`, `is_blocked`, `fixed_price`, `store_type`, `reduce_price_by_looted_dead_body`, `reset_day`, `reset_hour`). Safe, Lua API 6+.
---@param row integer # Store row ordinal `0..65534`.
---@return table? info
---@return string? reason
function game.stores.info(row) end

---Search loaded `CraftToolInfo` rows by row/key/name. Safe, Lua API 6+.
---@param query? string
---@param limit? integer
---@param cursor? integer
---@return table[]? rows
---@return integer|string|nil next_or_reason
function game.craft_tools.find(query, limit, cursor) end

---Read a loaded `CraftToolInfo` row (`row`, `key`, `name`, `is_blocked`, `craft_tool_group_row`, `fail_item_row`). Safe, Lua API 6+.
---@param row integer # Craft tool row ordinal `0..65534`.
---@return table? info
---@return string? reason
function game.craft_tools.info(row) end

---Read active buffs and skill debuffs on an actor (`BuffState::Records`), defaulting to the controlled player when `actor_key` is omitted. Safe, Lua API 6+.
---@param actor_key? integer Optional actor key (`1..4294967295`); omit for the controlled player.
---@return BsxActiveBuff[]? buffs
---@return string? reason
function game.buffs.active(actor_key) end

---Read quest completion/started state for a quest key or ordinal row via passive `CommonQuestManager` observation. Safe, Lua API 6+.
---@param id integer # Quest key or QuestInfo row ordinal `0..4294967295`.
---@return BsxQuestStatus? status
---@return string? reason
function game.quests.status(id) end

---List observed started/completed quest entries in `CommonQuestManager` (`include_completed` defaults to `true`; pass `false` for in-progress quests only). Safe, Lua API 6+.
---@param include_completed? boolean # Default `true` (started + completed); pass `false` for started, unfinished quests only.
---@return BsxQuestStatus[]? quests
---@return string? reason
function game.quests.active(include_completed) end

---Query pairwise faction agreement between two faction IDs (`3` = allied/self, `4` = neutral/default, `5` = unknown/`0xFFFF`). Safe, Lua API 6+.
---@param faction_a integer # Faction ID `0..65535`.
---@param faction_b integer # Faction ID `0..65535`.
---@return integer? agreement
---@return string? reason
function game.factions.agreement(faction_a, faction_b) end

---Read one skill sublevel entry for `key` on the controlled player actor, or `nil` when absent. Safe, Lua API 6+.
---@param key integer # SubLevel definition key `0..4294967295`.
---@return BsxSubLevel? sublevel
---@return string? reason
function game.skills.sublevel(key) end

---List all active skill sublevel entries on the controlled player actor (`Actor::GetCurrentSubLevel`). Safe, Lua API 6+.
---@return BsxSubLevel[]? sublevels
---@return string? reason
function game.skills.sublevels() end

---Read occupied equipment slots and their per-channel dye records on the controlled player actor. Safe, Lua API 6+.
---@return BsxEquippedItemDyes[]? slots
---@return string? reason
function game.appearance.equipped_dyes() end

---Read visual/transmog equipment slot overrides on the controlled player actor (`Appearance::VisualEquipSlotSearch`). Safe, Lua API 6+.
---@return BsxVisualEquipSlot[]? slots
---@return string? reason
function game.appearance.visual_items() end

---Search loaded `RecipeInfo` rows by row/key/name. Safe, Lua API 7+.
---@param query? string
---@param limit? integer
---@param cursor? integer
---@return table[]? rows
---@return integer|string|nil next_or_reason
function game.recipes.find(query, limit, cursor) end

---Read a loaded `RecipeInfo` row (`row`, `key`, `name`, `craft_tool_row`, `required_knowledge_row`, `item_consume_type`, `apply_enchant_level`, `fixed_material_count`). Safe, Lua API 7+.
---@param row integer # Recipe row ordinal `0..65534`.
---@return table? info
---@return string? reason
function game.recipes.info(row) end

---Override `RecipeInfo` definition fields (`craft_tool_row`, `required_knowledge_row`, `apply_enchant_level`, `material_count_scale`) (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.
---@param row integer # Recipe definition row ordinal `0..65535`.
---@param fields BsxRecipeTweakFields
---@return boolean? ok
---@return string? reason
function game.tweaks.set_recipe(row, fields) end

---Revert this script's `RecipeInfo` override for `row`. Changes approval, Lua API 7+.
---@param row integer
---@return boolean? reverted
---@return string? reason
function game.tweaks.revert_recipe(row) end

---List all active runtime `RecipeInfo` overrides with owning script folders. Safe, Lua API 7+.
---@return table[] entries
function game.tweaks.recipe_list() end

---Check whether `actor` currently holds aggro (optionally against `target`). Safe, Lua API 7+ (`SnapshotProvider=1`).
---@param actor integer|table # Actor key or actor snapshot table containing `.key`.
---@param target? integer|table # Optional target key or actor snapshot table containing `.key`.
---@return boolean? has_aggro
---@return string? reason
function game.actors.has_aggro(actor, target) end

---Read skill sublevel max-level cap for sublevel ordinal `0..65534`. Safe, Lua API 7+.
---@param ordinal integer
---@return integer? cap
---@return string? reason
function game.skills.max_level(ordinal) end

---Override skill sublevel max-level cap (`1..9999`) with revert on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.
---@param ordinal integer # Sublevel ordinal `0..65534`.
---@param cap integer # Max level cap `1..9999`.
---@return boolean? ok
---@return string? reason
function game.skills.set_max_level(ordinal, cap) end

---Queue learning skill `skill_key` via `TrocTrLearnSkillReq::Execute` (`[Lua] ServerCommands=1`; requires live game request context and refuses on FRAME when inactive). Changes approval, Lua API 7+.
---@param skill_key integer # Non-zero uint32 skill key.
---@param level? integer # Target skill level `1..9999` (default `1`).
---@param reason? integer # Reason code `0..255` (default `0`).
---@return boolean? ok
---@return string? reason_or_err
function game.skills.learn(skill_key, level, reason) end

---Queue resetting skills in `category` (`0..255`) via `TrocTrResetSkillsIfPossibleReq::Execute` (`[Lua] ServerCommands=1`; requires live game request context). Changes approval, Lua API 7+.
---@param category? integer # Skill tree category `0..255` (default `0`).
---@return boolean? ok
---@return string? reason
function game.skills.reset(category) end

---Read the effective wind intensity scale (`0.0..5.0`). Safe, Lua API 7+.
---@return number? scale
---@return string? reason
function game.world.wind_scale() end

---Set the tracked wind intensity scale (`0.0..5.0`), automatically reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.world.set_wind_scale(scale) end

---Read whether movement/ribbon trails are currently enabled. Safe, Lua API 7+.
---@return boolean? enabled
---@return string? reason
function game.world.trails_enabled() end

---Enable or disable movement/ribbon trails with automatic revert on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.
---@param enabled boolean
---@return boolean? ok
---@return string? reason
function game.world.set_trails_enabled(enabled) end

---Read the effective parry detection range scale (`0.25..5.0`). Safe, Lua API 7+.
---@return number? scale
---@return string? reason
function game.gameplay.parry_range_scale() end

---Set the parry detection range scale (`0.25..5.0`), automatically reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.gameplay.set_parry_range_scale(scale) end

---Read the effective Conquest gauge scale (`0.0..5.0`). Safe, Lua API 7+.
---@return number? scale
---@return string? reason
function game.gameplay.conquest_gauge_scale() end

---Set the Conquest gauge scale (`0.0..5.0`), automatically reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.gameplay.set_conquest_gauge_scale(scale) end

---Read whether crime/wanted surcharge checks are bypassed. Safe, Lua API 7+.
---@return boolean? ignored
---@return string? reason
function game.gameplay.ignore_wanted_surcharge() end

---Bypass or restore crime/wanted surcharge checks with automatic revert on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.
---@param ignored boolean
---@return boolean? ok
---@return string? reason
function game.gameplay.set_ignore_wanted_surcharge(ignored) end

---Read character appearance scale for `CharacterInfo` row ordinal `0..65534`. Safe, Lua API 7+.
---@param row integer
---@return number? scale
---@return string? reason
function game.appearance.character_scale(row) end

---Set character appearance scale (`0.25..4.0`) for `CharacterInfo` row ordinal `0..65534` (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.
---@param row integer
---@param scale number
---@return boolean? ok
---@return string? reason
function game.appearance.set_character_scale(row, scale) end

---Read loaded dye color groups and texture palettes (up to `limit` `1..256`). Safe, Lua API 7+.
---@param limit? integer # Default `64` (`1..256`).
---@return BsxDyePalettesResult? palettes
---@return string? reason
function game.appearance.dye_palettes(limit) end

---Set a customization decoration slot (`0..255`) on the player customization state (`[Lua] ServerCommands=1`; requires live actor context). Changes approval, Lua API 7+.
---@param index integer # Slot/decoration index `0..255`.
---@param value integer # Value byte `0..255`.
---@param flag? boolean|integer # Enabled flag or byte `0..255` (default `true`).
---@return boolean? ok
---@return string? reason
function game.appearance.set_decoration(index, value, flag) end

---Trigger player appearance mesh/material rebuild (`[Lua] ServerCommands=1`; requires live actor context). Changes approval, Lua API 7+.
---@return boolean? ok
---@return string? reason
function game.appearance.rebuild() end

---Queue closing a safe in-game UI panel (or omit / pass `""` to close the active panel) (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+ (API 8+ accepts omitted/empty `panel_name`).
---@param panel_name? string # Optional UI panel identifier (`""` or omitted closes the active panel).
---@return boolean? ok
---@return string? reason
function game.ui.close_panel(panel_name) end

---Read the effective fish catch quantity multiplier (`1..100`). Safe, Lua API 7+.
---@return integer? multiplier
---@return string? reason
function game.fishing.catch_multiplier() end

---Set the fish catch quantity multiplier (`1..100`) with automatic revert on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.
---@param multiplier integer
---@return boolean? ok
---@return string? reason
function game.fishing.set_catch_multiplier(multiplier) end

---Read the effective bug catch quantity multiplier (`1..100`). Safe, Lua API 7+.
---@return integer? multiplier
---@return string? reason
function game.fishing.bug_catch_multiplier() end

---Set the bug catch quantity multiplier (`1..100`) with automatic revert on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.
---@param multiplier integer
---@return boolean? ok
---@return string? reason
function game.fishing.set_bug_catch_multiplier(multiplier) end

---Read the effective fishing/trap chance scale (`0.0..10.0`). Safe, Lua API 7+.
---@return number? scale
---@return string? reason
function game.fishing.trap_chance_scale() end

---Set the fishing/trap chance scale (`0.0..10.0`) with automatic revert on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.fishing.set_trap_chance_scale(scale) end

---List passively observed pet/mercenary summon records in the current session. Safe, Lua API 7+.
---@return BsxObservedPet[]? pets
---@return string? reason
function game.pets.observed() end

---Read whether pet loose-item auto-loot is blocked. Safe, Lua API 7+.
---@return boolean? blocked
---@return string? reason
function game.pets.loose_loot_blocked() end

---Block or allow pet loose-item auto-loot with automatic revert on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.
---@param blocked boolean
---@return boolean? ok
---@return string? reason
function game.pets.set_loose_loot_blocked(blocked) end

---Read whether pet dead-body auto-loot is blocked. Safe, Lua API 7+.
---@return boolean? blocked
---@return string? reason
function game.pets.body_loot_blocked() end

---Block or allow pet dead-body auto-loot with automatic revert on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.
---@param blocked boolean
---@return boolean? ok
---@return string? reason
function game.pets.set_body_loot_blocked(blocked) end

---Request summoning a main pet by `mercenary_no` (`[Lua] ServerCommands=1`; requires live pet manager context). Changes approval, Lua API 7+.
---@param mercenary_no integer|string # Non-zero uint64 mercenary number or decimal string.
---@return boolean? ok
---@return string? reason
function game.pets.summon(mercenary_no) end

---Request dismissing the main pet (`[Lua] ServerCommands=1`; requires live pet manager context). Changes approval, Lua API 7+.
---@param mercenary_no integer|string # Non-zero uint64 mercenary number or decimal string.
---@return boolean? ok
---@return string? reason
function game.pets.dismiss(mercenary_no) end

---Read whether dragon mount summoning anywhere is enabled. Safe, Lua API 7+.
---@return boolean? enabled
---@return string? reason
function game.mounts.dragon_anywhere() end

---Enable or disable dragon mount summoning anywhere with automatic revert on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.
---@param enabled boolean
---@return boolean? ok
---@return string? reason
function game.mounts.set_dragon_anywhere(enabled) end

---Read whether mount stamina UI lock is overridden. Safe, Lua API 7+.
---@return boolean? locked
---@return string? reason
function game.mounts.display_stamina_lock() end

---Override mount display stamina lock with automatic revert on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.
---@param locked boolean
---@return boolean? ok
---@return string? reason
function game.mounts.set_display_stamina_lock(locked) end

---Read whether minigame lockout bans are bypassed. Safe, Lua API 7+.
---@return boolean? bypass
---@return string? reason
function game.minigames.ban_bypass() end

---Bypass or restore minigame lockout bans with automatic revert on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.
---@param bypass boolean
---@return boolean? ok
---@return string? reason
function game.minigames.set_ban_bypass(bypass) end

---Read the minigame lockout duration in days. Safe, Lua API 7+.
---@return integer? days
---@return string? reason
function game.minigames.ban_duration_days() end

---Override the minigame lockout duration in days (`0..36500`) (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.
---@param days integer
---@return boolean? ok
---@return string? reason
function game.minigames.set_ban_duration_days(days) end

---Read the Boss Rush round/time limit scale (`0.25..10.0`). Safe, Lua API 7+.
---@return number? scale
---@return string? reason
function game.minigames.boss_rush_limit_scale() end

---Set the Boss Rush round/time limit scale (`0.25..10.0`) with automatic revert on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 7+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.minigames.set_boss_rush_limit_scale(scale) end

---Invoke safe auto-pickup near the controlled player (`[Lua] ServerCommands=1`; requires live interaction context). Changes approval, Lua API 7+.
---@return boolean? ok
---@return string? reason
function game.interaction.auto_pickup() end

---@alias BsxVfxVec3 { x?: number, y?: number, z?: number, [1]?: number, [2]?: number, [3]?: number }
---@alias BsxVfxEuler { rx?: number, ry?: number, rz?: number, x?: number, y?: number, z?: number, [1]?: number, [2]?: number, [3]?: number }
---@alias BsxVfxQuat { qx?: number, qy?: number, qz?: number, qw?: number, x?: number, y?: number, z?: number, w?: number, [1]?: number, [2]?: number, [3]?: number, [4]?: number }
---@alias BsxVfxScaleVec3 { x?: number, y?: number, z?: number, scale_x?: number, scale_y?: number, scale_z?: number, [1]?: number, [2]?: number, [3]?: number }

---@class BsxVfxAvailability
---@field available boolean
---@field can_spawn boolean
---@field can_transform boolean
---@field can_stop boolean
---@field can_catalog boolean
---@field can_sockets boolean
---@field can_playback boolean
---@field can_restart boolean
---@field can_looping boolean
---@field can_tether boolean
---@field can_set_target boolean # Always false on 1.0.0.3732 (post-spawn EffectComponent::SetTargetRef is omitted).
---@field can_gpu_sync boolean # Always false on 1.0.0.3732 (pure-GPU clock/looping overrides fail closed).
---@field can_params boolean # True when spawn-time color, emissive, glow, opacity, spawn_count, particle_scale, and lifetime overrides (`EffectParameterMap::ApplyOverrides`, ID 695) are available.
---@field reason string
---@field last_error? string
---@field failed_spawns? integer

---@class BsxVfxCatalogEntry
---@field row integer
---@field path string
---@field kind string

---@class BsxVfxCatalogList
---@field [integer] BsxVfxCatalogEntry
---@field total integer

---@class BsxVfxSpawnOpts
---@field path? string # Path to a native `.effect` asset (required if passing opts as the first argument).
---@field pos? BsxVfxVec3 # World position or local attach offset vector `{x,y,z}` / `{1,2,3}`.
---@field x? number # World X coordinate for unattached effects.
---@field y? number # World Y coordinate for unattached effects.
---@field z? number # World Z coordinate for unattached effects.
---@field rot? BsxVfxEuler # Rotation Euler vector in degrees (`{rx,ry,rz}` / `{x,y,z}` / `{1,2,3}`).
---@field rx? number # Rotation pitch in degrees (ignored when `quat`/`qx..qw` are passed).
---@field ry? number # Rotation yaw in degrees.
---@field rz? number # Rotation roll in degrees.
---@field quat? BsxVfxQuat # Rotation quaternion vector (`{qx,qy,qz,qw}` / `{x,y,z,w}` / `{1,2,3,4}`; takes precedence over `rot`/`rx..rz`).
---@field qx? number # Rotation quaternion X.
---@field qy? number # Rotation quaternion Y.
---@field qz? number # Rotation quaternion Z.
---@field qw? number # Rotation quaternion W.
---@field scale? number|BsxVfxScaleVec3 # Uniform scale (`0.01..50.0`) or per-axis scale vector.
---@field scale_x? number # Scale X (`0.01..50.0`).
---@field scale_y? number # Scale Y (`0.01..50.0`).
---@field scale_z? number # Scale Z (`0.01..50.0`).
---@field attach_actor? integer # Actor handle from `game.actors()` to parent this effect onto.
---@field bone? string # Optional live character socket name from `game.vfx.sockets()` (<= 256 bytes, NUL-free).
---@field socket? string # Alias for `bone` (rejects if both supplied and unequal).
---@field offset? BsxVfxVec3 # Local offset vector `{x,y,z}` / `{1,2,3}` when attached to an actor.
---@field offset_x? number # Local X offset when attached to an actor.
---@field offset_y? number # Local Y offset when attached to an actor.
---@field offset_z? number # Local Z offset when attached to an actor.
---@field target_actor? integer # Optional beam/tether target actor handle (`0..2^53-1`) linked at spawn time.
---@field target_bone? string # Optional target socket/bone name for spawn-time beam/tether linking (<= 256 bytes, NUL-free).
---@field duration? number # Auto-stop duration in seconds (`0..3600`; `0` stays until stopped or finished).
---@field speed? number # Playback rate (`0.0..100.0`; rejected on pure-GPU effects).
---@field looping? boolean # Explicit looping override (rejected on pure-GPU effects).
---@field paused? boolean # Spawn in paused state when `true` (rejected on pure-GPU effects).
---@field color? string|table # Optional Color override (`#RRGGBB`, `#RRGGBBAA`, or `{r,g,b}` / `{1,2,3}` in `0..10`) via ID 695.
---@field emissive? string|table # Optional EmissiveColor override (`#RRGGBB`, `#RRGGBBAA`, or `{r,g,b}` / `{1,2,3}` in `0..50`) via ID 695.
---@field glow? number # Optional HDR emissive multiplier (`0.0..25.0`; multiplies `emissive` or `(color or {1,1,1}) * glow`).
---@field opacity? number # Optional Opacity scalar (`0.0..5.0`) via ID 695.
---@field spawn_count? integer # Optional emitter SpawnCount / SpawnCountMax override (`1..1000`) via ID 695.
---@field particle_scale? number # Optional ParticleScaleMinRatio / ParticleScaleMaxRatio override (`0.05..10.0`) via ID 695.
---@field lifetime? number # Optional ParticleLifeTime / ParticleLifeTimeMax override (`0.05..120.0` seconds) via ID 695.

---@class BsxVfxTransformOpts
---@field pos? BsxVfxVec3
---@field x? number
---@field y? number
---@field z? number
---@field rot? BsxVfxEuler
---@field rx? number
---@field ry? number
---@field rz? number
---@field quat? BsxVfxQuat
---@field qx? number
---@field qy? number
---@field qz? number
---@field qw? number
---@field scale? number|BsxVfxScaleVec3
---@field scale_x? number
---@field scale_y? number
---@field scale_z? number

---@class BsxVfxActiveInfo
---@field id integer
---@field path string
---@field alive boolean
---@field pending boolean
---@field prepared boolean
---@field attached boolean
---@field cpu_active boolean
---@field gpu_active boolean
---@field attach_actor integer
---@field bone string
---@field x number
---@field y number
---@field z number
---@field world_valid boolean
---@field qx number
---@field qy number
---@field qz number
---@field qw number
---@field local_x number
---@field local_y number
---@field local_z number
---@field parent_valid boolean
---@field parent_x number
---@field parent_y number
---@field parent_z number
---@field parent_qx number
---@field parent_qy number
---@field parent_qz number
---@field parent_qw number
---@field parent_sx number
---@field parent_sy number
---@field parent_sz number
---@field scale number
---@field age number
---@field duration number
---@field rate number
---@field looping boolean
---@field paused boolean
---@field emitter_count integer
---@field gpu_emitter_count integer
---@field target_actor integer
---@field target_bone string

---@class BsxVfxSocketTransform
---@field valid boolean
---@field matched boolean
---@field x number
---@field y number
---@field z number
---@field qx number
---@field qy number
---@field qz number
---@field qw number
---@field sx number
---@field sy number
---@field sz number

---@class BsxVfxHandle # Returned by `game.vfx.spawn`; auto-stopped on script stop/reload or world unload.
local vfx_handle = {}

---Return the numeric runtime ID of this spawned effect handle. Safe, Lua API 7+.
---@return integer id
function vfx_handle:id() end

---Return whether this spawned effect still has an active scene node or pending queued spawn. Safe, Lua API 7+.
---@return boolean alive
function vfx_handle:alive() end

---Return live engine status and coordinates for this spawned effect handle, or `nil` if inactive. Safe, Lua API 7+.
---@return BsxVfxActiveInfo? info
function vfx_handle:info() end

---Move an active unattached native effect to a world coordinate (`SnapshotProvider` not required). Changes approval, Lua API 7+.
---@param x number
---@param y number
---@param z number
---@return boolean? ok
---@return string? reason
function vfx_handle:set_pos(x, y, z) end

---Update position, Euler/quaternion rotation, and/or scale on an active native effect. Changes approval, Lua API 7+.
---@param opts BsxVfxTransformOpts
---@return boolean? ok
---@return string? reason
function vfx_handle:set_transform(opts) end

---Set playback speed multiplier (`0.0..100.0`) on an active native effect (fails closed on pure-GPU effects). Changes approval, Lua API 7+.
---@param rate number
---@return boolean? ok
---@return string? reason
function vfx_handle:set_speed(rate) end

---Pause playback on an active native effect (fails closed on pure-GPU effects). Changes approval, Lua API 7+.
---@return boolean? ok
---@return string? reason
function vfx_handle:pause() end

---Resume playback on an active native effect (fails closed on pure-GPU effects). Changes approval, Lua API 7+.
---@return boolean? ok
---@return string? reason
function vfx_handle:resume() end

---Restart an active native effect from the beginning of its timeline. Changes approval, Lua API 7+.
---@return boolean? ok
---@return string? reason
function vfx_handle:restart() end

---Enable or disable looping on an active native effect (fails closed on pure-GPU effects). Changes approval, Lua API 7+.
---@param enabled boolean
---@return boolean? ok
---@return string? reason
function vfx_handle:set_looping(enabled) end

---Stop and release this native effect immediately or with a fade duration (`0..30s`). Changes approval, Lua API 7+.
---@param fade_sec? number
---@return boolean? stopped
---@return string? reason
function vfx_handle:stop(fade_sec) end

---@class BsxVfx # Native engine `.effect` spawner, transform updater, and catalog browser; Lua API 7+.
game.vfx = {}

---Report whether native `.effect` spawning, moving, stopping, socket enumeration, and catalog browsing IDs resolved on this game build. Safe, Lua API 7+.
---@return BsxVfxAvailability status
function game.vfx.available() end

---Search loaded native `.effect` asset paths (case-insensitive substring `filter`, `limit` `1..2000` defaulting to `100`). Safe, Lua API 7+.
---@param filter? string
---@param limit? integer
---@return BsxVfxCatalogList? entries
---@return string? reason
function game.vfx.catalog(filter, limit) end

---List live socket/bone names registered on an actor (or the controlled player when `actor` is omitted or `0`). Safe, Lua API 7+.
---@param actor? integer
---@return string[]? sockets
---@return string? reason
function game.vfx.sockets(actor) end

---Read the live world transform (`x,y,z`, quaternion `qx..qw`, scale `sx..sz`) of an actor socket/bone on the frame thread, or the actor's root `SceneObject` world transform when `socket_name` is empty or omitted. Safe, Lua API 7+.
---@param socket_name? string
---@param actor? integer
---@return BsxVfxSocketTransform? transform
---@return string? reason
function game.vfx.socket_transform(socket_name, actor) end

---List currently active native `.effect` handles owned by this script. Safe, Lua API 7+.
---@return BsxVfxActiveInfo[] active
function game.vfx.active() end

---Spawn a real client-side visual `.effect` in world space or attached to an actor bone (`0..64` active per runtime; auto-stopped on stop/unload; requires `changes` approval + `WORLD_READY`, no `ServerCommands=1` needed). Changes approval, Lua API 7+.
---@param path_or_opts string|BsxVfxSpawnOpts
---@param opts? BsxVfxSpawnOpts
---@return BsxVfxHandle? handle
---@return string? reason
function game.vfx.spawn(path_or_opts, opts) end

---Stop all native `.effect` handles owned by this script, returning how many were stopped. Changes approval, Lua API 7+.
---@param fade_sec? number
---@return integer stopped_count
function game.vfx.stop_all(fade_sec) end

---Look up a `StatusInfo` row ordinal (`0..cap-1`) and canonical internal name by case-insensitive exact or substring match. Safe, Lua API 8+.
---@param name string # Stat name or substring (e.g. `"AttackSpeedRate"`, `"MoveSpeedRate"`).
---@return integer? stat_id
---@return string? internal_name
function game.stats.find_by_name(name) end

---@class BsxActionWindow
---@field tag integer # Raw tag byte
---@field start_time number
---@field end_time number
---@field active boolean # Inside the window at sample time

---@class BsxActionSample
---@field windows? BsxActionWindow[] # Up to 64 copied windows when requested
---@field actor_key integer
---@field layer integer # 0 or 1
---@field elapsed number # Position in the sampled clip
---@field duration number
---@field progress number # Normalized position 0..1
---@field attack boolean # The clip has an attack tag
---@field recovery boolean # An attack has a matching recovery window at the sampled position

---Read a controlled actor animation layer. Requires SnapshotProvider=1. Safe, Lua API 10+.
---@param layer? integer # 0 (default) or 1
---@param include_windows? boolean # Include individual tag windows, default false
---@return BsxActionSample? sample
---@return string? reason
function game.combat.action(layer, include_windows) end

---@class BsxDamageResult
---@field actor_key integer
---@field state "pending"|"applied"|"rejected"|"stale"|"unavailable"|"fault"|"no_scope"
---@field before_hp? number # Stored server HP in displayed units, when readable.
---@field after_hp? number # Immediate stored server HP after the request, when readable.
---@field dead_flag? boolean # Sampled flag only. Observe death separately.
---@field fault_stage? string # Last operation on a native fault. The HP change may already have happened.
---@field wait_ms? integer # Time from queueing to the HP call for an applied or rejected request.
---@field pass? 'requested'|'periodic' # Which server status pass handled the HP call.

---Queue HP damage through a requested or periodic server status update. Check hostility and visibility first. Requires SnapshotProvider=1 and ServerCommands=1. Changes approval, Lua API 10+.
---@param actor_key integer # Target key, different from the controlled actor.
---@param hp integer # Whole HP, 1..100000.
---@param source_key integer # Must match the controlled actor.
---@return integer? ticket # Accepted for processing. Read damage_result for the outcome.
---@return string? reason
function game.combat.damage_actor(actor_key, hp, source_key) end

---Read a recent damage ticket from this script load. Requires SnapshotProvider=1 and ServerCommands=1. Changes approval, Lua API 10+.
---@param ticket integer
---@return BsxDamageResult? result
---@return string? reason
function game.combat.damage_result(ticket) end

---Observe sampled transitions on FRAME. First sample establishes a baseline. Requires SnapshotProvider=1. Safe, Lua API 10+.
---@param layer integer
---@param callback fun(phase:"enter"|"restart"|"recovery"|"exit", sample:BsxActionSample)
---@return BsxHandle? subscription
---@return string? reason
function game.combat.watch_actions(layer, callback) end

---Check a serialized item definition key in the equipped slots. Unreadable rows return nil. Safe, Lua API 10+.
---@param item_key integer
---@param slot_tag? integer
---@return boolean? equipped
---@return string? reason
function game.equipment.has_item(item_key, slot_tag) end

---@class BsxTargetOptions
---@field actor_key? integer # Restrict to this key
---@field require_lock? boolean # Require a recent matching target observation
---@field max_distance? number # Metres, default 35
---@field max_age_ms? number # Maximum age of both snapshots, default 250
---@field hostile? boolean # Require hostility, default true
---@field line_of_sight? boolean # Require a clear ray, default true
---@field use_aggro? boolean # Allow positive aggro toward the player for neutral or unknown normal actors. Allies remain excluded.
---@field aim_angle? number # 0..90 degrees around forward aim. Prefer alignment, then distance. Zero disables selection.

---@class BsxSelectedTarget
---@field key integer
---@field source_key integer
---@field x number
---@field y number
---@field z number
---@field distance number
---@field age_ms integer
---@field sequence integer

---@class BsxTargeting
game.targeting = {}

---Find the nearest eligible actor in a bounded snapshot. Requires SnapshotProvider=1. Safe, Lua API 10+.
---@param opts? BsxTargetOptions
---@return BsxSelectedTarget? target
---@return string? reason
function game.targeting.acquire(opts) end

---@class BsxAbilityOptions
---@field cooldown? number # Seconds from the last accepted request
---@field charge_time? number # Seconds before the first request
---@field channel_interval? number # Set for a channel instead of a single release
---@field max_duration? number # Maximum seconds from begin, default 30

---@class BsxAbilities
game.abilities = {}

---Create a script-local cast controller with monotonic timing. Safe, Lua API 10+.
---@param opts? BsxAbilityOptions
---@return BsxCast? cast
---@return string? reason
function game.abilities.new(opts) end

---@class BsxCast
local cast = {}

---Start charging in a ready world. Safe, Lua API 10+.
---@return boolean? started
---@return string? reason
function cast:begin() end

---Try one release. Callback must return true on acceptance. Safe, Lua API 10+.
---@param request fun(elapsed:number):boolean?,string?
---@return boolean? accepted # false while waiting, nil on refusal
---@return string? reason
function cast:release(request) end

---Try one due channel tick without catching up missed intervals. Safe, Lua API 10+.
---@param request fun(elapsed:number):boolean?,string?
---@return boolean? accepted # false while waiting, nil on refusal
---@return string? reason
function cast:tick(request) end

---End a cast and preserve any earned cooldown. Safe, Lua API 10+.
---@return boolean? stopped
---@return string? reason
function cast:cancel() end

---@class BsxVisualShotOptions
---@field path string # Loaded effect path
---@field socket string # Exact live socket name
---@field speed? number # Metres per second, default 30
---@field actor_key? integer
---@field max_distance? number
---@field max_age_ms? number
---@field require_lock? boolean
---@field fallback_forward? boolean # Use camera or actor heading on an empty search, leveling downward pitch. Off by default. Incompatible with actor_key or require_lock=true.
---@field use_aggro? boolean # Also check aggro for normal actors with neutral or unknown allegiance.
---@field aim_angle? number # Restrict automatic selection to 0..90 degrees off forward. Zero plus fallback_forward gives manual aim.
---@field hit_radius? number # Optional swept actor test in metres (0.05..2). A proximity result is an estimate.
---@field homing? boolean # Track only the launch target, within the travel budget. Enables a default 0.8 metre hit radius.

---@class BsxProjectiles
game.projectiles = {}

---Launch a client visual toward a visible hostile or optionally straight ahead. Requires SnapshotProvider=1 and a matched socket. Changes approval, Lua API 10+.
---@param opts BsxVisualShotOptions
---@return BsxVisualShot? shot
---@return string? reason
function game.projectiles.launch_vfx(opts) end

---@class BsxVisualShot
---@field source_key integer # Controlled actor at launch
---@field target_key integer # Intended actor at launch, or zero for a forward visual. Contact is independent.
---@field fallback_reason? string # Reason no actor was selected for a forward visual
local shot = {}

---@class BsxShotEndpoint
---@field actor_key integer # Estimated actor for proximity, zero on a miss
---@field x number
---@field y number
---@field z number

---Advance one visual segment on FRAME. Contact is a physics observation. Proximity is an actor estimate. Changes approval, Lua API 10+.
---@return "pending"|"flying"|"contact"|"proximity"|"miss"|nil state
---@return BsxRaycastSegmentResult|BsxShotEndpoint|string|nil contact_endpoint_or_reason
function shot:step() end

---Stop just this visual. Changes approval, Lua API 10+.
---@return boolean? stopped
---@return string? reason
function shot:cancel() end

---Read active combat damage dealt multiplier (`0.0..20.0`). Safe, Lua API 8+.
---@return number? scale
---@return string? reason
function game.combat.damage_dealt_scale() end

---Set combat damage dealt multiplier (`0.0..20.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.combat.set_damage_dealt_scale(scale) end

---Read active combat damage taken multiplier (`0.0..5.0`). Safe, Lua API 8+.
---@return number? scale
---@return string? reason
function game.combat.damage_taken_scale() end

---Set combat damage taken multiplier (`0.0..5.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.combat.set_damage_taken_scale(scale) end

---Read active player attack speed stat scale (`0.1..5.0`). Safe, Lua API 8+.
---@return number? scale
---@return string? reason
function game.combat.attack_speed_scale() end

---Scale player `AttackSpeedRate` (`0.1..5.0`) on server status container, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.combat.set_attack_speed_scale(scale) end

---Read active player movement speed stat scale (`0.1..5.0`). Safe, Lua API 8+.
---@return number? scale
---@return string? reason
function game.combat.move_speed_scale() end

---Scale player `MoveSpeedRate` (`0.1..5.0`) on server status container, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.combat.set_move_speed_scale(scale) end

---Read active player action/animation speed scale (`0.1..5.0`). Safe, Lua API 8+.
---@return number? scale
---@return string? reason
function game.combat.action_speed_scale() end

---Set player animation ease-speed multiplier (`0.1..5.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.combat.set_action_speed_scale(scale) end

---Trigger temporary QPC-bounded hitstop via `FrameTimer::PrimaryScaleStore` (`10..2000` ms, `time_scale` `0.01..1.0` default `0.05`) (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.
---@param duration_ms integer
---@param time_scale? number
---@return boolean? ok
---@return string? reason
function game.combat.hitstop(duration_ms, time_scale) end

---Read active knockback impulse scale (`0.0..5.0`). Safe, Lua API 8+.
---@return number? scale
---@return string? reason
function game.combat.knockback_scale() end

---Scale incoming `ClientPhysicsActorComponent::EnqueueImpulse` vectors (`0.0..5.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.combat.set_knockback_scale(scale) end

---Read active life-steal ratio (`0.0..1.0`). Safe, Lua API 8+.
---@return number? ratio
---@return string? reason
function game.combat.life_steal() end

---Heal player HP by `ratio` (`0.0..1.0`) of server damage dealt, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.
---@param ratio number
---@return boolean? ok
---@return string? reason
function game.combat.set_life_steal(ratio) end

---Read active stagger/groggy contribution multiplier (`0.0..10.0`). Safe, Lua API 8+.
---@return number? scale
---@return string? reason
function game.combat.groggy_scale() end

---Scale stagger/groggy buildup (`0.0..10.0`) via `UpdateGroggyContribution`, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.combat.set_groggy_scale(scale) end

---Set a differential flat maximum stat bonus (`StatusComponent::AddMaxFlat`) on an active stat entry present on the controlled player (`stat_id` or `StatusInfo` name, exact integer delta; use `set_attack_speed_scale`/`set_move_speed_scale` for speed rates), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.
---@param stat integer|string
---@param delta integer
---@return boolean? ok
---@return string? reason
function game.combat.set_stat_bonus(stat, delta) end

---Revert all active differential stat bonuses set by `game.combat.set_stat_bonus` (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.
---@return boolean? ok
---@return string? reason
function game.combat.clear_stat_bonuses() end

---List active tracked differential stat bonuses. Safe, Lua API 8+.
---@return BsxCombatStatBonus[] bonuses
function game.combat.stat_bonuses() end

---Check whether a buff row or internal name is active on an actor (default controlled player); returns `true, buff` or `false`. Safe, Lua API 8+.
---@param buff integer|string
---@param actor_key? integer
---@return boolean? has_buff
---@return BsxActiveBuff|string? entry_or_reason
function game.buffs.has(buff, actor_key) end

---Queue applying a server buff (`buff_row` or `BuffInfo` name, optional `duration_ms` default `10000`, `actor_key` default player, optional opts) (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.
---@param buff integer|string
---@param duration_ms? integer
---@param actor_key? integer
---@param opts? { skill_row?: integer, skill_level?: integer, buff_index?: integer }
---@return boolean? ok
---@return string? reason
function game.buffs.apply(buff, duration_ms, actor_key, opts) end

---Queue removing an active server buff by `uid` (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.
---@param uid integer
---@param actor_key? integer
---@return boolean? ok
---@return string? reason
function game.buffs.remove(uid, actor_key) end

---Queue clearing all active buffs on an actor (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.
---@param actor_key? integer
---@return boolean? ok
---@return string? reason
function game.buffs.clear(actor_key) end

---Check whether an actor (default controlled player) is currently in a groggy/staggered state via `Actor::TestGroggy`. Safe, Lua API 8+.
---@param actor_key? integer
---@return boolean? groggy
---@return string? reason
function game.actors.is_groggy(actor_key) end

---Queue adding or removing groggy stacks on an actor (`amount` or `(actor_key, amount, selector)`) (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.
---@param actor_or_amount integer
---@param amount? integer
---@param selector? integer
---@return boolean? ok
---@return string? reason
function game.actors.add_groggy(actor_or_amount, amount, selector) end

---Queue a physics impulse on an actor (or player when `actor` is omitted/`nil`) via `ClientPhysicsActorComponent::EnqueueImpulse` (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.
---@param actor_or_dx integer|table|number|nil
---@param dx_or_dy number
---@param dy_or_dz number
---@param dz_or_scalar? number
---@param scalar_or_type? number
---@param impulse_type? integer
---@return boolean? ok
---@return string? reason
function game.actors.apply_impulse(actor_or_dx, dx_or_dy, dy_or_dz, dz_or_scalar, scalar_or_type, impulse_type) end

---Read a live `StatEntry` snapshot by `stat_id` or `StatusInfo` name on the player (1 arg) or `(actor, stat)` (2 args). Safe, Lua API 8+ (`SnapshotProvider=1`).
---@param actor_or_stat integer|table|string
---@param stat? integer|string
---@return BsxStatSnapshot? snapshot
---@return string? reason
function game.actors.stat(actor_or_stat, stat) end

---Read active player HP regeneration scale (`0.0..10.0`). Safe, Lua API 8+.
---@return number? scale
---@return string? reason
function game.gameplay.hp_regen_scale() end

---Scale positive player HP regeneration (`0.0..10.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.gameplay.set_hp_regen_scale(scale) end

---Read active player Stamina regeneration scale (`0.0..10.0`). Safe, Lua API 8+.
---@return number? scale
---@return string? reason
function game.gameplay.stamina_regen_scale() end

---Scale positive player Stamina regeneration (`0.0..10.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.gameplay.set_stamina_regen_scale(scale) end

---Read active player MP regeneration scale (`0.0..10.0`). Safe, Lua API 8+.
---@return number? scale
---@return string? reason
function game.gameplay.mp_regen_scale() end

---Scale positive player MP regeneration (`0.0..10.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.gameplay.set_mp_regen_scale(scale) end

---Read whether player fall damage is ignored via `FallDamageIgnoreState`. Safe, Lua API 8+.
---@return boolean? enabled
---@return string? reason
function game.gameplay.no_fall_damage() end

---Toggle ignoring player fall damage via `FallDamageIgnoreState`, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.
---@param enabled boolean
---@return boolean? ok
---@return string? reason
function game.gameplay.set_no_fall_damage(enabled) end

---Report Wwise `AK::SoundEngine` availability and observed object count. Safe, Lua API 8+.
---@return BsxAudioAvailability info
function game.audio.available() end

---Resolve a Wwise string name to its FNV-1a ID via `AK::SoundEngine::GetIDFromString` (synthetic `Event_<id>` / `ID:<id>` names resolve directly to `<id>`). Safe, Lua API 8+.
---@param name string
---@return integer? id
---@return string? reason
function game.audio.event_id(name) end

---List observed Wwise `AkGameObjectID` values seen at `PostEventSharedDispatch`. Safe, Lua API 8+.
---@return integer[] object_ids
function game.audio.observed_objects() end

---Search loaded Wwise sound event definitions from `AudioEvent::sDefinitionRegistry` (entries without a resolved name map use `Event_<id>`). Safe, Lua API 8+.
---@param filter? string # Case-insensitive substring filter.
---@param limit? integer # Maximum entries to return (`1..2000`, default `200`).
---@return BsxAudioCatalogEntry[]? entries
---@return integer|string? total_or_reason
function game.audio.catalog(filter, limit) end

---List live observed Wwise sound events seen at `PostEventByName` / `PostEventSharedDispatch`. Safe, Lua API 8+.
---@return BsxAudioObservedEvent[] events
function game.audio.observed_events() end

---Post a Wwise sound event by name or numeric ID (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.
---@param event string|integer
---@param object_id? integer
---@return integer? playing_id
---@return string? reason
function game.audio.post(event, object_id) end

---Post a game sound effect. If missing, request its file-backed bank and retry once. Requires ServerCommands=1. Changes approval, Lua API 10+.
---@param event string # Lowercase sfx_ event name or env_oneshot_thunder_2d_common.
---@param bank string # Lowercase sfx_ bank name without path or extension, or env_oneshot_thunder_2d for that thunderclap.
---@return integer? playing_id # Acceptance does not guarantee audible playback.
---@return string detail # Resident, bank status, or reason for failure.
function game.audio.post_banked(event, bank) end

---Stop a specific playing ID or all sounds if omitted (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.
---@param playing_id? integer
---@return boolean? ok
---@return string? reason
function game.audio.stop(playing_id) end

---Set a Wwise RTPC value by name or numeric ID (`[Lua] ServerCommands=1`; `true` confirms Wwise queued the call, not that the name exists in a soundbank). Changes approval, Lua API 8+.
---@param rtpc string|integer
---@param value number
---@param object_id? integer
---@return boolean? ok
---@return string? reason
function game.audio.set_rtpc(rtpc, value, object_id) end

---Set a Wwise State group/state pair (`[Lua] ServerCommands=1`; `true` confirms Wwise queued the call, not that the names exist in a soundbank). Changes approval, Lua API 8+.
---@param group string
---@param state string
---@return boolean? ok
---@return string? reason
function game.audio.set_state(group, state) end

---Set a Wwise Switch group/state pair (`[Lua] ServerCommands=1`; `true` confirms Wwise queued the call, not that the names exist in a soundbank). Changes approval, Lua API 8+.
---@param group string
---@param state string
---@param object_id? integer
---@return boolean? ok
---@return string? reason
function game.audio.set_switch(group, state, object_id) end

---Read active time-of-day speed scale (`0.0..20.0`). Safe, Lua API 8+.
---@return number? scale
---@return string? reason
function game.world.day_speed() end

---Scale time-of-day progression (`0.0..20.0`, `0` pauses), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.world.set_day_speed(scale) end

---Read whether WorldMap fast-travel restrictions are bypassed. Safe, Lua API 8+.
---@return boolean? enabled
---@return string? reason
function game.world.fast_travel_anywhere() end

---Bypass or restore WorldMap fast-travel restrictions, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.
---@param enabled boolean
---@return boolean? ok
---@return string? reason
function game.world.set_fast_travel_anywhere(enabled) end

---@class BsxSpawnActorOptions
---@field mode? 'passive'|'enemy'|'friendly' # Spawn mode (default 'passive': hostile faction with AI aggro suppressed).
---@field ally_group? integer # 0 = friendly (summoner side), 1 = enemy (character side).
---@field pacify? boolean # Suppress AI detection and targeting on spawned enemies.
---@field distance? number # Distance in meters ahead of the player (1.5..30.0, default 4.5).
---@field count? integer # Number of actors to spawn side-by-side (1..4, default 1).
---@field x? number # Explicit world X coordinate.
---@field y? number # Explicit world Y coordinate.
---@field z? number # Explicit world Z coordinate.
---@field yaw? number # Optional facing yaw in degrees.

---@class BsxSpawnedActorEntry
---@field actor_key integer
---@field summon_id integer
---@field character_key integer
---@field mode 'passive'|'enemy'|'friendly'
---@field ally_group integer
---@field pacified boolean
---@field x number
---@field y number
---@field z number

---List actors currently spawned by `game.world.spawn_actor`. Safe, Lua API 9+.
---@return BsxSpawnedActorEntry[] items
function game.world.spawned_actors() end

---Return whether global enemy aggro suppression is enabled. Safe, Lua API 9+.
---@return boolean enabled
function game.world.pacify_enemies() end

---Queue spawning test actors on the server thread (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param character_key integer # Nonzero character table key (e.g. 54104 for Bleed Bandit Sword, 1002198 for Training Dummy).
---@param options? BsxSpawnActorOptions
---@return boolean? ok
---@return string? reason
function game.world.spawn_actor(character_key, options) end

---Queue logging out / despawning a specific actor by actor_key (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param actor_key integer
---@return boolean? ok
---@return string? reason
function game.world.despawn_actor(actor_key) end

---Queue logging out / despawning all actors created via `game.world.spawn_actor` (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@return integer? cleared
---@return string? reason
function game.world.clear_spawned_actors() end

---Enable or disable AI detection/targeting suppression for one actor key (reverted on pause/unload) (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param actor_key integer
---@param enabled boolean
---@return boolean? ok
---@return string? reason
function game.world.set_actor_pacified(actor_key, enabled) end

---Enable or disable global AI detection/targeting suppression for nearby enemies (reverted on pause/unload) (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param enabled boolean
---@return boolean? ok
---@return string? reason
function game.world.set_pacify_enemies(enabled) end

---@class BsxSpawnPropOptions
---@field x? number # Explicit world X coordinate in meters (provide x, y, and z together).
---@field y? number # Explicit world Y coordinate in meters.
---@field z? number # Explicit world Z coordinate in meters.
---@field distance? number # Distance in meters in front of the player camera when x/y/z are omitted (1.5..30.0, default 5.0).
---@field yaw_deg? number # Yaw rotation around Y in degrees (-3600..3600; alias `yaw` also accepted).
---@field yaw? number # Alias for `yaw_deg`.
---@field scale? number # Uniform scale multiplier (0.25..3.0, default 1.0).
---@field count? integer # Number of props to spawn in a row (1..16, default 1).
---@field spacing? number # Spacing in meters between props when count > 1 (0.5..10.0, default 1.5).

---@class BsxSpawnedPropEntry
---@field actor_key integer
---@field summon_id integer
---@field gimmick_key integer
---@field prefab_path string
---@field x number
---@field y number
---@field z number
---@field yaw_deg number
---@field scale number

---@class BsxDestructiblePropEntry
---@field row integer
---@field gimmick_key integer
---@field breakable_id integer
---@field break_level integer
---@field mass number
---@field init_scale number
---@field prefab_path string

---Queue spawning destructible gimmick props on the server thread via `CreateServerActorDesc_InstantGimmick` (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param prefab_path_or_gimmick_key string|integer # Printable `/object/...` prefab path (max 256 bytes, no `..`) or nonzero `GimmickInfo` key.
---@param options? BsxSpawnPropOptions
---@return boolean? ok
---@return string? reason
function game.world.spawn_prop(prefab_path_or_gimmick_key, options) end

---Queue logging out / despawning a specific spawned prop by `actor_key` (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param actor_key integer
---@return boolean? ok
---@return string? reason
function game.world.despawn_prop(actor_key) end

---Queue logging out / despawning all tracked props created via `game.world.spawn_prop` (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@return integer? cleared
---@return string? reason
function game.world.clear_spawned_props() end

---List tracked props currently spawned by `game.world.spawn_prop` (capped at 128). Safe, Lua API 9+.
---@return BsxSpawnedPropEntry[] items
function game.world.spawned_props() end

---List destructible gimmick prefabs from `GimmickInfoManager` (`breakable_id ~= 0xFFFF`, `break_level < 11`). Safe, Lua API 9+.
---@param filter? string # Case-insensitive substring filter against prefab path or gimmick key (max 128 bytes).
---@param limit? integer # Maximum entries returned (1..256, default 64).
---@return BsxDestructiblePropEntry[]? entries
---@return integer|string total_or_reason
function game.world.list_destructible_props(filter, limit) end

---Read active `RenderDevice` resolution scale (`0.25..2.0`). Safe, Lua API 8+.
---@return number? scale
---@return string? reason
function game.render.resolution_scale() end

---Set `RenderDevice` resolution scale (`0.25..2.0`, or `nil` to revert) (`[Lua] ServerCommands=1`). Changes approval, Lua API 8+.
---@param scale? number
---@return boolean? ok
---@return string? reason
function game.render.set_resolution_scale(scale) end

---Read active third-person camera distance multiplier (`0.25..4.0`). Safe, Lua API 9+.
---@return number scale
function game.camera.distance_scale() end

---Scale third-person follow camera distance (`0.25..4.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.camera.set_distance_scale(scale) end

---Read active third-person camera pivot offset overrides (`{ x, y, z }`). Safe, Lua API 9+.
---@return BsxCameraOffset offset
function game.camera.offset() end

---Override third-person camera pivot offsets in meters (`x` and `y` in `-3..3`, `z` in `-5..5`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param x number
---@param y number
---@param z number
---@return boolean? ok
---@return string? reason
function game.camera.set_offset(x, y, z) end

---Read active third-person camera yaw and pitch rotation speed multipliers. Safe, Lua API 9+.
---@return BsxCameraTurnSpeed speed
function game.camera.turn_speed() end

---Scale third-person camera yaw and optional pitch turn speeds (`0.1..5.0`; omitting `pitch` matches `yaw`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param yaw number
---@param pitch? number
---@return boolean? ok
---@return string? reason
function game.camera.set_turn_speed(yaw, pitch) end

---Read full third-person camera rig configuration (distance, offsets, turn speed, damping, smoothing, sway, pitch zoom, and camera shake). Safe, Lua API 9+.
---@return BsxCameraRig? rig
---@return string? reason
function game.camera.rig() end

---Apply one or more third-person camera rig overrides (or `nil` to reset all rig fields), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param options? BsxCameraRigOpts
---@return boolean? ok
---@return string? reason
function game.camera.set_rig(options) end

---Revert all third-person camera rig overrides owned by this script (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@return boolean? ok
---@return string? reason
function game.camera.reset_rig() end

---Read right-stick gamepad camera sensitivity, deadzone, and curve settings. Safe, Lua API 9+.
---@return BsxGamepadCamera? config
---@return string? reason
function game.input.gamepad_camera() end

---Configure right-stick gamepad camera sensitivity, deadzones, and curve (or `nil` to reset), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param options? BsxGamepadCameraOpts
---@return boolean? ok
---@return string? reason
function game.input.set_gamepad_camera(options) end

---Revert all gamepad camera overrides owned by this script (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@return boolean? ok
---@return string? reason
function game.input.reset_gamepad_camera() end

---Read active cinematic letterbox toggle and bar height scale. Safe, Lua API 9+.
---@return BsxHudLetterbox letterbox
function game.ui.letterbox() end

---Toggle or scale cinematic letterbox bars via `(enabled, scale?)` or `{ enabled?, scale? }`, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param enabled_or_opts boolean|BsxHudLetterboxOpts
---@param scale? number # Finite `0.0..4.0` when first argument is boolean.
---@return boolean? ok
---@return string? reason
function game.ui.set_letterbox(enabled_or_opts, scale) end

---List tracked native HUD panel elements and their resolved visibility/override state. Safe, Lua API 9+.
---@return BsxHudElement[]? elements
---@return string? reason
function game.ui.hud_elements() end

---Inspect a single native HUD panel element by name (`UiControl::FindByName`). Safe, Lua API 9+.
---@param name string
---@return BsxHudElement? element
---@return string? reason
function game.ui.hud_element(name) end

---Show or hide a named native HUD panel element on the UI thread, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param name string
---@param visible boolean
---@return boolean? ok
---@return string? reason
function game.ui.set_hud_element(name, visible) end

---Add a UI style class to a named native HUD panel element on the UI thread, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param name string
---@param class_name string
---@return boolean? ok
---@return string? reason
function game.ui.add_class(name, class_name) end

---Remove a UI style class from a named native HUD panel element on the UI thread, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param name string
---@param class_name string
---@return boolean? ok
---@return string? reason
function game.ui.remove_class(name, class_name) end

---Set a float UI style property (`0..255`) on a named native HUD panel element on the UI thread (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param name string
---@param prop_id integer # `0..255`.
---@param value number
---@param flag? integer # `0..255` (default `1`).
---@return boolean? ok
---@return string? reason
function game.ui.set_float_property(name, prop_id, value, flag) end

---Revert all native HUD element visibility and style class overrides owned by this script (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@return boolean? ok
---@return string? reason
function game.ui.clear_hud_overrides() end

---Read active blood decal, splatter, pool, body decal cap, filter, and wash-off availability settings. Safe, Lua API 9+.
---@return BsxBloodSettings? settings
---@return string? reason
function game.blood.settings() end

---Read blood hook readiness and live body-decal, blood-effect, and ground-decal match counters. Safe, Lua API 9+.
---@return BsxBloodStatus? status
---@return string? reason
function game.blood.status() end

---Read active blood decal lifetime scale (`0.05..100.0`). Safe, Lua API 9+.
---@return number scale
function game.blood.decal_lifetime_scale() end

---Read active blood splatter particle scale (`0.05..10.0`). Safe, Lua API 9+.
---@return number scale
function game.blood.splatter_scale() end

---Read active blood droplet count multiplier (`0.05..20.0`). Safe, Lua API 9+.
---@return number scale
function game.blood.get_droplet_count_scale() end

---Read active blood spray velocity multiplier (`0.0..20.0`). Safe, Lua API 9+.
---@return number scale
function game.blood.get_spray_velocity_scale() end

---Read active blood emitter gravity multiplier (`-5.0..10.0`). Safe, Lua API 9+.
---@return number scale
function game.blood.get_gravity_scale() end

---Read active blood particle simulation speed multiplier (`0.05..10.0`). Safe, Lua API 9+.
---@return number scale
function game.blood.get_sim_speed_scale() end

---Read active blood emitter opacity multiplier (`0.0..10.0`). Safe, Lua API 9+.
---@return number scale
function game.blood.get_opacity_scale() end

---Read whether ground blood decals project onto all surfaces (`+0x324` mask). Safe, Lua API 9+.
---@return boolean enabled
function game.blood.get_decal_all_surfaces() end

---Read independent body blood wetness duration multiplier (`0.05..100.0`). Safe, Lua API 9+.
---@return number scale
function game.blood.get_wetness_duration_scale() end

---Read whether Variable Rate Shading blur is disabled on ground blood decals (`clone+0x3D0 = 0`, `clone+0x42E = 1`). Safe, Lua API 9+.
---@return boolean enabled
function game.blood.get_crisp_blood_decals() end

---Read red blood tint multiplier (`-1.0` = native, or `0.05..2.0`). Safe, Lua API 9+.
---@return number value
function game.blood.get_blood_tint_r() end

---Read green blood tint multiplier (`-1.0` = native, or `0.05..2.0`). Safe, Lua API 9+.
---@return number value
function game.blood.get_blood_tint_g() end

---Read blue blood tint multiplier (`-1.0` = native, or `0.05..2.0`). Safe, Lua API 9+.
---@return number value
function game.blood.get_blood_tint_b() end

---Read body-blood wetness gloss floor (`-1.0` = native, or `0.0..1.0`). Safe, Lua API 9+.
---@return number value
function game.blood.get_body_wet_gloss() end

---Read body-blood stain opacity multiplier (`-1.0` = native, or `0.2..2.5`). Safe, Lua API 9+.
---@return number value
function game.blood.get_body_stain_opacity() end

---Read body-blood normal/slope sharpness (`-1.0` = native, or `0.0..1.0`). Safe, Lua API 9+.
---@return number value
function game.blood.get_body_slope_sharpness() end

---Read body-blood decal box scale (`0.25..3.0`, default `1.0`). Safe, Lua API 9+.
---@return number scale
function game.blood.get_body_blood_scale() end

---Read whether the global 5-pool `EffectLimitManager` (`6279`) eviction limit is bypassed for blood effects. Safe, Lua API 9+.
---@return boolean enabled
function game.blood.get_unlimited_blood_pools() end

---Read `SkinnedDecal::MultiHitBloodCount` (`1..5`, native default `3`). Safe, Lua API 9+.
---@return integer count
function game.blood.get_multi_hit_blood_count() end

---Read weapon blade blood stain and drip lifetime multiplier (`0.5..10.0`, default `1.0`). Safe, Lua API 9+.
---@return number scale
function game.blood.get_weapon_blood_lifetime_scale() end

---Read weapon blade blood stain opacity multiplier (`0.5..3.0`, default `1.0`). Safe, Lua API 9+.
---@return number scale
function game.blood.get_weapon_blood_opacity_scale() end

---Read whether melee hit blood spatter onto Kliff (`AddSkinnedDecal` `6280`) is enabled. Safe, Lua API 9+.
---@return boolean enabled
function game.blood.get_player_attacker_spatter() end

---Read Kliff attacker blood spatter intensity multiplier (`0.2..3.0`, default `1.0`). Safe, Lua API 9+.
---@return number scale
function game.blood.get_player_spatter_intensity() end

---Read Kliff attacker blood spatter fade duration in seconds (`15.0..300.0`, default `90.0`). Safe, Lua API 9+.
---@return number seconds
function game.blood.get_player_blood_duration_sec() end

---Read whether dedicated raycast hit floor and wall blood decals (`BloodVfxPool`) are enabled. Safe, Lua API 9+.
---@return boolean enabled
function game.blood.get_spawn_hit_blood_pools() end

---Read whether expanding blood pools under settled dead NPC corpses are enabled. Safe, Lua API 9+.
---@return boolean enabled
function game.blood.get_corpse_bleed_pools() end

---Read whether directional arterial spray bursts on hits and kills are enabled. Safe, Lua API 9+.
---@return boolean enabled
function game.blood.get_arterial_spray_bursts() end

---Read whether bloody footprints when walking through fresh blood pools are enabled. Safe, Lua API 9+.
---@return boolean enabled
function game.blood.get_bloody_footprints() end

---Read the dedicated `BloodVfxPool` FIFO ring buffer capacity (`32..256`, default `128`). Safe, Lua API 9+.
---@return integer count
function game.blood.get_max_spawned_blood_pools() end

---Read the `BloodVfxPool` spawned blood size multiplier (`0.15..2.5`, default `1.0`). Safe, Lua API 9+.
---@return number scale
function game.blood.get_spawned_blood_scale() end

---Scale blood decal lifetime (`0.05..100.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.blood.set_decal_lifetime_scale(scale) end

---Scale blood decal fade duration (`0.05..20.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.blood.set_decal_fade_scale(scale) end

---Scale blood splatter burst size (`0.05..10.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.blood.set_splatter_scale(scale) end

---Scale blood splatter effect duration (`0.05..100.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.blood.set_splatter_lifetime_scale(scale) end

---Scale ground blood pool size (`0.05..10.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.blood.set_pool_scale(scale) end

---Scale ground blood pool and decal emitter lifetime (`0.1..30.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.blood.set_pool_lifetime_scale(scale) end

---Set per-actor maximum simultaneous character body blood decals (`6..32`, native default `6`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param count integer
---@return boolean? ok
---@return string? reason
function game.blood.set_max_body_decals(count) end

---Scale blood droplet spawn count and pool cap (`0.05..20.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.blood.set_droplet_count_scale(scale) end

---Scale blood spray emission speed (`0.0..20.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.blood.set_spray_velocity_scale(scale) end

---Scale blood emitter gravity (`-5.0..10.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.blood.set_gravity_scale(scale) end

---Scale blood particle simulation speed (`0.05..10.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.blood.set_sim_speed_scale(scale) end

---Scale blood particle and decal opacity (`0.0..10.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.blood.set_opacity_scale(scale) end

---Allow ground blood decals on all surface masks (`+0x324 |= 0xDF` and cull-mask clear), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param enabled boolean
---@return boolean? ok
---@return string? reason
function game.blood.set_decal_all_surfaces(enabled) end

---Scale body blood wetness duration (`0.05..100.0`) independently of stain lifetime, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.blood.set_wetness_duration_scale(scale) end

---Disable Variable Rate Shading blur on ground blood decals (`clone+0x3D0 = 0`, `clone+0x42E = 1`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param enabled boolean
---@return boolean? ok
---@return string? reason
function game.blood.set_crisp_blood_decals(enabled) end

---Set red blood tint multiplier for ground and body blood (`-1.0` = native, or `0.05..2.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param value number
---@return boolean? ok
---@return string? reason
function game.blood.set_blood_tint_r(value) end

---Set green blood tint multiplier for ground and body blood (`-1.0` = native, or `0.05..2.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param value number
---@return boolean? ok
---@return string? reason
function game.blood.set_blood_tint_g(value) end

---Set blue blood tint multiplier for ground and body blood (`-1.0` = native, or `0.05..2.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param value number
---@return boolean? ok
---@return string? reason
function game.blood.set_blood_tint_b(value) end

---Set minimum body-blood wetness gloss floor (`-1.0` = native, or `0.0..1.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param value number
---@return boolean? ok
---@return string? reason
function game.blood.set_body_wet_gloss(value) end

---Set body-blood stain opacity multiplier (`-1.0` = native, or `0.2..2.5`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param value number
---@return boolean? ok
---@return string? reason
function game.blood.set_body_stain_opacity(value) end

---Set body-blood normal/slope sharpness (`-1.0` = native, or `0.0..1.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param value number
---@return boolean? ok
---@return string? reason
function game.blood.set_body_slope_sharpness(value) end

---Scale body-blood projection box XYZ size (`0.25..3.0`, default `1.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.blood.set_body_blood_scale(scale) end

---Bypass `EffectLimitManager::Register` (`6279`) 5-pool global eviction limit for blood effects, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param enabled boolean
---@return boolean? ok
---@return string? reason
function game.blood.set_unlimited_blood_pools(enabled) end

---Set `SkinnedDecal::MultiHitBloodCount` (`1..5`, native default `3`, ID `6281`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param count integer
---@return boolean? ok
---@return string? reason
function game.blood.set_multi_hit_blood_count(count) end

---Scale weapon blade blood stain and drip duration (`0.5..10.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.blood.set_weapon_blood_lifetime_scale(scale) end

---Scale weapon blade blood stain opacity (`0.5..3.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.blood.set_weapon_blood_opacity_scale(scale) end

---Enable or disable projecting melee hit blood onto Kliff's body/armor via `AddSkinnedDecal` (`6280`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param enabled boolean
---@return boolean? ok
---@return string? reason
function game.blood.set_player_attacker_spatter(enabled) end

---Set Kliff attacker blood spatter size and opacity intensity (`0.2..3.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.blood.set_player_spatter_intensity(scale) end

---Set Kliff attacker blood spatter fade duration in seconds (`15.0..300.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param seconds number
---@return boolean? ok
---@return string? reason
function game.blood.set_player_blood_duration_sec(seconds) end

---Enable or disable spawning dedicated raycast floor and wall blood decals on melee hits (`BloodVfxPool`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param enabled boolean
---@return boolean? ok
---@return string? reason
function game.blood.set_spawn_hit_blood_pools(enabled) end

---Enable or disable spawning expanding blood pools under settled dead NPC corpses (`BloodVfxPool`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param enabled boolean
---@return boolean? ok
---@return string? reason
function game.blood.set_corpse_bleed_pools(enabled) end

---Enable or disable spawning directional arterial spray bursts on hits and kills (`BloodVfxPool`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param enabled boolean
---@return boolean? ok
---@return string? reason
function game.blood.set_arterial_spray_bursts(enabled) end

---Enable or disable leaving fading bloody footprints when Kliff walks through fresh blood pools (`BloodVfxPool`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param enabled boolean
---@return boolean? ok
---@return string? reason
function game.blood.set_bloody_footprints(enabled) end

---Set dedicated `BloodVfxPool` FIFO ring buffer capacity (`32..256`, default `128`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param count integer
---@return boolean? ok
---@return string? reason
function game.blood.set_max_spawned_blood_pools(count) end

---Set `BloodVfxPool` spawned blood size multiplier (`0.15..2.5`, default `1.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.blood.set_spawned_blood_scale(scale) end

---Clear all active pools, sprays, and footprints spawned by the dedicated `BloodVfxPool` (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@return boolean? ok
---@return string? reason
function game.blood.clear_spawned_blood() end

---Rapidly wash off active attacker blood decals injected onto Kliff (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@return boolean? ok
---@return string? reason
function game.blood.clean_player_blood() end

---Apply one or more blood decal/splatter/visual/filter settings (or `nil` to reset), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param options? BsxBloodSettingsOpts
---@return boolean? ok
---@return string? reason
function game.blood.set_settings(options) end

---Alias for `game.blood.set_settings(options)`. Changes approval, Lua API 9+.
---@param options? BsxBloodSettingsOpts
---@return boolean? ok
---@return string? reason
function game.blood.configure(options) end

---Revert all blood settings overrides owned by this script (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@return boolean? ok
---@return string? reason
function game.blood.reset() end

---Read active destruction debris lifetime, max pieces, fade, distance, and persistence settings. Safe, Lua API 9+.
---@return BsxDestructionSettings? settings
---@return string? reason
function game.physics.destruction() end

---Read whether NPC-vs-player collision push/overlap is enabled (`true` = normal native collision). Safe, Lua API 9+.
---@return boolean enabled
function game.physics.npc_collision() end

---Read observed native ragdoll preset IDs and availability. Safe, Lua API 9+.
---@return BsxRagdollState? state
---@return string? reason
function game.physics.ragdoll_state() end

---Configure Havok debris persistence, lifetime, max piece cap, fade, and draw distance (or `nil` to reset), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param options? BsxDestructionOpts
---@return boolean? ok
---@return string? reason
function game.physics.set_destruction(options) end

---Revert all destruction overrides owned by this script (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@return boolean? ok
---@return string? reason
function game.physics.reset_destruction() end

---Toggle NPC-vs-player collision response (`false` disables pushback; dynamically resolved via `ClientActor`'s collision helper), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param enabled boolean
---@return boolean? ok
---@return string? reason
function game.physics.set_npc_collision(enabled) end

---Trigger a native ragdoll preset (`0..6` legacy defaults, `7..16` `PARagdollState` values, enum state names such as `'upper_additive_pulse'` / `'upper_body_spring'` / `'limbs_spring'`, or any `ragdollpresets.xml` preset name, default `1` / `'dynamic'`) on the controlled player or target `actor_key` for an optional `duration_sec` (`0.1..600.0`; nil or `<= 0` stays active until `'off'`) (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param preset? integer|string # Built-in `0..6`, `PARagdollState` `0..16`, enum name, or `ragdollpresets.xml` preset name (default `1` / `'dynamic'`).
---@param actor_key? integer # Optional actor key (0 or nil = controlled player).
---@param duration_sec? number # Optional auto-recovery duration in seconds (`0.1..600.0`; nil or `<= 0` stays active until `'off'`).
---@return boolean? ok
---@return string? reason
function game.physics.trigger_ragdoll(preset, actor_key, duration_sec) end

---Trigger the engine's native living fall / tumble state (`ProcessFall` / `RequestFall` + AI stand-up recovery) on the controlled player (`actor_key` nil or `0`) or a living NPC (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@overload fun(options?: BsxLivingFallOpts): boolean?, string?
---@param actor_key? integer # Optional actor key (0 or nil = controlled player).
---@param options? BsxLivingFallOpts # Optional directional push impulse and cliff-fall flag.
---@return boolean? ok
---@return string? reason
function game.physics.trigger_fall(actor_key, options) end

---Read active ragdoll impulse, velocity, transition, free-fall, motor stiffness, and dead-body persistence tuning. Safe, Lua API 9+.
---@return BsxRagdollTuning? tuning
---@return string? reason
function game.physics.ragdoll_tuning() end

---Configure ragdoll impulse scaling, upward lift, inherited velocity, blend transition speed, instant free-fall, motor stiffness, and corpse persistence (or `nil` to reset), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param options? BsxRagdollTuningOpts
---@return boolean? ok
---@return string? reason
function game.physics.set_ragdoll_tuning(options) end

---Revert all ragdoll and corpse persistence overrides owned by this script (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@return boolean? ok
---@return string? reason
function game.physics.reset_ragdoll_tuning() end

---Read whether ragdoll velocity stabilizer and sleep/freeze timers are disabled. Safe, Lua API 9+.
---@return boolean enabled
function game.physics.get_ragdoll_never_freeze() end

---Toggle never-freeze ragdolls (`true` disables velocity stabilizer and sleep/freeze timers), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param enabled boolean
---@return boolean? ok
---@return string? reason
function game.physics.set_ragdoll_never_freeze(enabled) end

---Read whether ragdoll max linear/angular speed clamps are removed. Safe, Lua API 9+.
---@return boolean enabled
function game.physics.get_ragdoll_unclamp_speed() end

---Toggle unclamp ragdoll speed limits (`true` disables speed clamps), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param enabled boolean
---@return boolean? ok
---@return string? reason
function game.physics.set_ragdoll_unclamp_speed(enabled) end

---Read active death hit-direction launch speed multiplier (`0.0..50.0`). Safe, Lua API 9+.
---@return number scale
function game.physics.get_ragdoll_death_launch_scale() end

---Scale death hit-direction launch speed (`0.0..50.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.physics.set_ragdoll_death_launch_scale(scale) end

---Read per-ragdoll Havok body gravity factor (`-5.0..10.0`). Safe, Lua API 9+.
---@return number factor
function game.physics.get_ragdoll_gravity_factor() end

---Set per-ragdoll Havok body gravity factor (`-5.0..10.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param factor number
---@return boolean? ok
---@return string? reason
function game.physics.set_ragdoll_gravity_factor(factor) end

---Read per-ragdoll Havok linear damping (`-1.0..50.0`; `< 0` keeps native). Safe, Lua API 9+.
---@return number damping
function game.physics.get_ragdoll_linear_damping() end

---Set per-ragdoll Havok linear damping (`-1.0..50.0`; `< 0` restores native), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param damping number
---@return boolean? ok
---@return string? reason
function game.physics.set_ragdoll_linear_damping(damping) end

---Read per-ragdoll Havok angular damping (`-1.0..50.0`; `< 0` keeps native). Safe, Lua API 9+.
---@return number damping
function game.physics.get_ragdoll_angular_damping() end

---Set per-ragdoll Havok angular damping (`-1.0..50.0`; `< 0` restores native), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param damping number
---@return boolean? ok
---@return string? reason
function game.physics.set_ragdoll_angular_damping(damping) end

---Queue a Havok linear impulse vector on every bone body of an active ragdoll controller (`(ix, iy, iz)` targets the controlled player, or `(actor_key, ix, iy, iz)` targets a specific actor) (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@overload fun(ix: number, iy: number, iz: number): boolean?, string?
---@param actor_key? integer
---@param ix number
---@param iy number
---@param iz number
---@return boolean? ok
---@return string? reason
function game.physics.apply_ragdoll_impulse(actor_key, ix, iy, iz) end

---Blast active ragdoll controllers within `radius` meters of `(cx, cy, cz)` with radial `strength` and optional `upward` impulse (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param cx number
---@param cy number
---@param cz number
---@param radius number # Positive finite meters.
---@param strength number
---@param upward? number # Optional vertical impulse (default `0.0`).
---@return integer? applied_count
---@return string? reason
function game.physics.blast_ragdolls(cx, cy, cz, radius, strength, upward) end

---Read destruction fragility boost (`0..10`). Safe, Lua API 9+.
---@return integer fragility
function game.physics.get_destruction_fragility() end

---Set destruction fragility boost (`0..10`), reducing required break level on breakable objects (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param fragility integer
---@return boolean? ok
---@return string? reason
function game.physics.set_destruction_fragility(fragility) end

---Read whether easy-shatter breakables mode is active. Safe, Lua API 9+.
---@return boolean enabled
function game.physics.get_destruction_easy_shatter() end

---Toggle easy-shatter mode (lowers breakable required impulse levels to `1`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param enabled boolean
---@return boolean? ok
---@return string? reason
function game.physics.set_destruction_easy_shatter(enabled) end

---Read contact-impulse breaking sensitivity scale (`0.05..20.0`). Safe, Lua API 9+.
---@return number scale
function game.physics.get_destruction_contact_break_scale() end

---Scale contact-impulse threshold sensitivity when colliding props break (`0.05..20.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.physics.set_destruction_contact_break_scale(scale) end

---Read broken debris scatter launch velocity scale (`0.0..10.0`). Safe, Lua API 9+.
---@return number scale
function game.physics.get_destruction_debris_scatter_scale() end

---Scale broken debris scatter launch velocity (`0.0..10.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.physics.set_destruction_debris_scatter_scale(scale) end

---Read per-debris Havok body gravity factor (`-5.0..10.0`). Safe, Lua API 9+.
---@return number factor
function game.physics.get_destruction_debris_gravity_factor() end

---Set per-debris Havok body gravity factor (`-5.0..10.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param factor number
---@return boolean? ok
---@return string? reason
function game.physics.set_destruction_debris_gravity_factor(factor) end

---Read per-debris Havok linear damping (`-1.0..50.0`, `< 0` keeps native). Safe, Lua API 9+.
---@return number damping
function game.physics.get_destruction_debris_linear_damping() end

---Set per-debris Havok linear damping (`-1.0..50.0`, `< 0` keeps native), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param damping number
---@return boolean? ok
---@return string? reason
function game.physics.set_destruction_debris_linear_damping(damping) end

---Read per-debris Havok angular damping (`-1.0..50.0`, `< 0` keeps native). Safe, Lua API 9+.
---@return number damping
function game.physics.get_destruction_debris_angular_damping() end

---Set per-debris Havok angular damping (`-1.0..50.0`, `< 0` keeps native), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param damping number
---@return boolean? ok
---@return string? reason
function game.physics.set_destruction_debris_angular_damping(damping) end

---Read per-debris Havok mass override in kg (`-1.0` keeps native, otherwise `0.5..500.0`). Safe, Lua API 9+.
---@return number mass
function game.physics.get_destruction_debris_mass() end

---Set per-debris Havok mass override in kg (`-1.0` keeps native, or `0.5..500.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param mass number
---@return boolean? ok
---@return string? reason
function game.physics.set_destruction_debris_mass(mass) end

---Wake sleeping Havok bodies inside a cubic region (`radius` meters around the player, or around `(x, y, z)`) (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@overload fun(radius?: number): boolean?, string?
---@param x number
---@param y number
---@param z number
---@param radius? number # Optional half-extent in meters (`0.5..200.0`, default `12.0`).
---@return boolean? ok
---@return string? reason
function game.physics.wake_area(x, y, z, radius) end

---Read Havok world gravity multiplier (`0.0..5.0`). Safe, Lua API 9+.
---@return number scale
function game.physics.get_world_gravity_scale() end

---Scale Havok world gravity vector `{0, -9.81 * scale, 0}` (`0.0..5.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.physics.set_world_gravity_scale(scale) end

---Read destruction damage multiplier (`0.1..100.0`). Safe, Lua API 9+.
---@return number scale
function game.physics.get_destruction_damage_scale() end

---Set destruction damage multiplier (`0.1..100.0`), scaling prop durability and gimmick hit accumulation, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.physics.set_destruction_damage_scale(scale) end

---Read whether one-hit destruction mode is enabled. Safe, Lua API 9+.
---@return boolean enabled
function game.physics.get_destruction_one_hit_destroy() end

---Toggle one-hit destruction on breakable props and gimmicks while preserving static 0xB geometry, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param enabled boolean
---@return boolean? ok
---@return string? reason
function game.physics.set_destruction_one_hit_destroy(enabled) end

---Read chain-reaction fracture threshold multiplier (`0.1..20.0`). Safe, Lua API 9+.
---@return number scale
function game.physics.get_destruction_chain_reaction_scale() end

---Scale chain-reaction physics-break sensitivity (`0.1..20.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param scale number
---@return boolean? ok
---@return string? reason
function game.physics.set_destruction_chain_reaction_scale(scale) end

---Read whether small-debris probabilistic culling is disabled. Safe, Lua API 9+.
---@return boolean enabled
function game.physics.get_destruction_debris_no_cull() end

---Toggle small-debris culling bypass (`ID 6021 + 0x38 = 1`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param enabled boolean
---@return boolean? ok
---@return string? reason
function game.physics.set_destruction_debris_no_cull(enabled) end

---Read per-debris Havok restitution / bounciness (`-1.0` keeps native, otherwise `0.0..0.98`). Safe, Lua API 9+.
---@return number restitution
function game.physics.get_destruction_debris_restitution() end

---Set per-debris Havok restitution / bounciness (`-1.0` keeps native, or `0.0..0.98`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param restitution number
---@return boolean? ok
---@return string? reason
function game.physics.set_destruction_debris_restitution(restitution) end

---Read per-debris Havok friction (`-1.0` keeps native, otherwise `0.0..4.0`). Safe, Lua API 9+.
---@return number friction
function game.physics.get_destruction_debris_friction() end

---Set per-debris Havok friction (`-1.0` keeps native, or `0.0..4.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param friction number
---@return boolean? ok
---@return string? reason
function game.physics.set_destruction_debris_friction(friction) end

---Read per-debris Havok max linear speed clamp in m/s (`-1.0` keeps native, otherwise `1.0..500.0`). Safe, Lua API 9+.
---@return number speed
function game.physics.get_destruction_debris_max_linear_speed() end

---Set per-debris Havok max linear speed clamp in m/s (`-1.0` keeps native, or `1.0..500.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param speed number
---@return boolean? ok
---@return string? reason
function game.physics.set_destruction_debris_max_linear_speed(speed) end

---Read per-debris Havok max angular speed clamp in rad/s (`-1.0` keeps native, otherwise `1.0..500.0`). Safe, Lua API 9+.
---@return number speed
function game.physics.get_destruction_debris_max_angular_speed() end

---Set per-debris Havok max angular speed clamp in rad/s (`-1.0` keeps native, or `1.0..500.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param speed number
---@return boolean? ok
---@return string? reason
function game.physics.set_destruction_debris_max_angular_speed(speed) end

---Read per-debris Havok density override (`-1.0` keeps native, otherwise `0.01..100.0`). Safe, Lua API 9+.
---@return number density
function game.physics.get_destruction_debris_density() end

---Set per-debris Havok density override (`-1.0` keeps native, or `0.01..100.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param density number
---@return boolean? ok
---@return string? reason
function game.physics.set_destruction_debris_density(density) end

---Read disabled-destructible unlock mode (`0` = off, `1` = safe_world_props, `2` = all_fractured_sandbox). Safe, Lua API 9+.
---@return integer mode
function game.physics.get_destruction_unlock_disabled() end

---Set disabled-destructible unlock mode (`0`/`'off'`, `1`/`'safe_world_props'`, `2`/`'all_fractured_sandbox'`), unlocking `level == 0xB` objects that have verified loaded fracture geometry while keeping cutscene locks and `forceUnbreak` intact, reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param mode integer|string
---@return boolean? ok
---@return string? reason
function game.physics.set_destruction_unlock_disabled(mode) end

---Read live Havok world air drag density (`-1.0` keeps native, otherwise `0.0..20.0`). Safe, Lua API 9+.
---@return number density
function game.physics.get_air_density() end

---Set live Havok world air drag density (`-1.0` restores native, or `0.0..20.0`), reverted on stop/reload (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param density number
---@return boolean? ok
---@return string? reason
function game.physics.set_air_density(density) end

---Queue a radial prop-destruction pulse (`radius` `0.5..50.0` m, `attack_level` `1..10`) centered on the player or `(x, y, z)`, preserving static 0xB geometry (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@overload fun(radius?: number, attack_level?: integer): boolean?, string?
---@param x number
---@param y number
---@param z number
---@param radius? number # Radius in meters (`0.5..50.0`, default `12.0`).
---@param attack_level? integer # Break attack level (`1..10`, default `10`).
---@return boolean? ok
---@return string? reason
function game.physics.break_radius(x, y, z, radius, attack_level) end

---Blast dynamic Havok bodies (debris and/or ragdolls) within `radius` meters around the player or `(x, y, z)` (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@overload fun(radius?: number, strength?: number, opts?: BsxBlastBodiesOpts): integer?, string?
---@param x number
---@param y number
---@param z number
---@param radius number # Radius in meters (`0.5..100.0`, default `16.0`).
---@param strength number # Radial impulse velocity (`0.0..200.0`, default `18.0`).
---@param opts? BsxBlastBodiesOpts
---@return integer? affected_count
---@return string? reason
function game.physics.blast_bodies(x, y, z, radius, strength, opts) end

---Apply one swirling physics vortex step to dynamic Havok bodies within `radius` meters around the player or `(x, y, z)` (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@overload fun(radius?: number, pull?: number, swirl?: number, lift?: number, opts?: BsxVortexStepOpts): integer?, string?
---@param x number
---@param y number
---@param z number
---@param radius number # Radius in meters (`0.5..100.0`, default `16.0`).
---@param pull number # Inward pull speed (default `14.0`).
---@param swirl number # Tangential swirl speed (default `18.0`).
---@param lift number # Upward lift speed (default `4.0`).
---@param opts? BsxVortexStepOpts
---@return integer? affected_count
---@return string? reason
function game.physics.vortex_step(x, y, z, radius, pull, swirl, lift, opts) end

---Trigger a timed anti-gravity lift and spin pulse on dynamic Havok bodies within `radius` meters around the player or `(x, y, z)` (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@overload fun(radius?: number, lift_vel?: number, duration_sec?: number, spin_vel?: number): integer?, string?
---@param x number
---@param y number
---@param z number
---@param radius number # Radius in meters (`0.5..100.0`, default `16.0`).
---@param lift_vel? number # Upward lift velocity m/s (default `6.0`).
---@param duration_sec? number # Zero-gravity duration in seconds (`0.1..60.0`, default `4.0`).
---@param spin_vel? number # Angular spin speed rad/s (default `1.5`).
---@return integer? affected_count
---@return string? reason
function game.physics.antigrav_pulse(x, y, z, radius, lift_vel, duration_sec, spin_vel) end

---Apply a localized impulse to a named bone or world-space hit point on an actor's ragdoll (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@param actor_key? integer # Target actor key (nil or 0 = controlled player).
---@param bone_or_point string|number[]|{ x?: number, y?: number, z?: number } # Bone name/region alias or world-space `{x, y, z}` / `{1, 2, 3}` point.
---@param dx number # Impulse direction X.
---@param dy number # Impulse direction Y.
---@param dz number # Impulse direction Z.
---@param mag number # Impulse magnitude (`0.0..500.0`).
---@param opts? BsxBoneImpulseOpts|boolean # Optional `{ spinless = false }` table or boolean spinless flag.
---@return boolean? ok
---@return string? reason
function game.physics.apply_bone_impulse(actor_key, bone_or_point, dx, dy, dz, mag, opts) end

---Revert all destruction, NPC collision, and ragdoll overrides owned by this script (`[Lua] ServerCommands=1`). Changes approval, Lua API 9+.
---@return boolean? ok
---@return string? reason
function game.physics.reset() end

---Read Photo Studio feature availability flags on the active game build. Safe-tier, Lua API 9+.
---@return BsxPhotoAvailability? avail
---@return string? reason
function game.photo.availability() end

---Read live Photo Studio pose, bone gizmo, cloth, time-scale, and light state. Safe-tier, Lua API 9+.
---@return BsxPhotoStatus? status
---@return string? reason
function game.photo.status() end

---Read resolved world-space bone positions and selected bone basis axes from `CharacterScene::LocalToModel`. Safe-tier, Lua API 9+.
---@return BsxPhotoBones? bones
---@return string? reason
function game.photo.bones() end

---Play an archive `.paa` pose clip on the controlled player (`character/motion/...`) and lock base animation layers (`uses: ["photo"]`). Changes approval, Lua API 9+.
---@overload fun(opts: BsxPhotoPoseOpts): boolean?, string?
---@param clip_path string
---@param opts? BsxPhotoPoseOpts
---@return boolean? ok
---@return string? reason
function game.photo.play_pose(clip_path, opts) end

---Stop active Photo Studio pose playback and restore normal animation layers (`uses: ["photo"]`). Changes approval, Lua API 9+.
---@return boolean? ok
---@return string? reason
function game.photo.stop_pose() end

---Update pose pause state, playback speed multiplier (`0.0..2.0`), or normalized timeline scrub (`0.0..1.0`) (`uses: ["photo"]`). Changes approval, Lua API 9+.
---@param opts BsxPhotoPoseControlOpts
---@return boolean? ok
---@return string? reason
function game.photo.set_pose_control(opts) end

---Apply a facial expression by 0-based index (`0..22`) or emotion name string (`uses: ["photo"]`). Changes approval, Lua API 9+.
---@param expr integer|string
---@return boolean? ok
---@return string? reason
function game.photo.set_expression(expr) end

---Set procedural camera Look-At mode (`0..3` or `"off"|"eyes"|"head"|"all"`) and blend strength (`0.0..1.0`) (`uses: ["photo"]`). Changes approval, Lua API 9+.
---@overload fun(opts: { mode: integer|string, strength?: number }): boolean?, string?
---@param mode integer|string
---@param strength? number
---@return boolean? ok
---@return string? reason
function game.photo.set_look_at(mode, strength) end

---Adjust character relative facing yaw and XZ studio offsets, or reset transform (`uses: ["photo"]`). Changes approval, Lua API 9+.
---@param opts BsxPhotoTransformOpts
---@return boolean? ok
---@return string? reason
function game.photo.set_character_transform(opts) end

---Configure idle attachment prop suppression and optionally clear active idle props immediately (`uses: ["photo"]`). Changes approval, Lua API 9+.
---@param opts BsxPhotoIdlePropsOpts
---@return boolean? ok
---@return string? reason
function game.photo.set_idle_props(opts) end

---Update 3D bone gizmo visibility, selected bone (`1..19`), anatomical clamping, single/bulk bone PYR angles, and root offsets (`uses: ["photo"]`). Changes approval, Lua API 9+.
---@param opts BsxPhotoBoneGizmoOpts
---@return boolean? ok
---@return string? reason
function game.photo.set_bone_gizmo(opts) end

---Clear all bone rotation and root offset overrides while leaving gizmo visibility unchanged (`uses: ["photo"]`). Changes approval, Lua API 9+.
---@return boolean? ok
---@return string? reason
function game.photo.clear_bones() end

---Pin a 2-bone Free-Hand IK chain (`1..5`: Head, L Hand, R Hand, L Foot, R Foot) to a world-space target (`uses: ["photo"]`). Changes approval, Lua API 9+.
---@overload fun(chain: integer, target: BsxVec3|number[]): boolean?, string?
---@param chain integer
---@param x number
---@param y number
---@param z number
---@return boolean? ok
---@return string? reason
function game.photo.set_ik_target(chain, x, y, z) end

---Clear a single Free-Hand IK chain (`1..5`) or all chains when `chain` is `nil` (`uses: ["photo"]`). Changes approval, Lua API 9+.
---@param chain? integer
---@return boolean? ok
---@return string? reason
function game.photo.clear_ik(chain) end

---Configure player cloth freeze, localized wind vector, gravity scale, or cloth reset pulse (`uses: ["photo"]`). Changes approval, Lua API 9+.
---@param opts BsxPhotoClothOpts
---@return boolean? ok
---@return string? reason
function game.photo.set_cloth(opts) end

---Reset all cloth and wind overrides and pulse native cloth simulation recovery (`uses: ["photo"]`). Changes approval, Lua API 9+.
---@return boolean? ok
---@return string? reason
function game.photo.reset_cloth() end

---Set Photo Studio local world time-scale multiplier (`0.0..3.0`) and optional zero-dt freeze (`uses: ["photo"]`). Changes approval, Lua API 9+.
---@overload fun(opts?: BsxPhotoWorldSpeedOpts): boolean?, string?
---@param speed? number
---@param frozen? boolean
---@return boolean? ok
---@return string? reason
function game.photo.set_world_speed(speed, frozen) end

---Configure one of the 3 Photo Studio injected light rigs (`slot` `1..3`) (`uses: ["photo"]`). Changes approval, Lua API 9+.
---@param slot integer
---@param opts BsxPhotoLightOpts
---@return boolean? ok
---@return string? reason
function game.photo.set_light(slot, opts) end

---Enable or disable waist lantern light suppression near the controlled player (`uses: ["photo"]`). Changes approval, Lua API 9+.
---@param suppressed boolean
---@return boolean? ok
---@return string? reason
function game.photo.set_lantern_suppressed(suppressed) end

---Revert all native Photo Studio overrides owned by the active host (`uses: ["photo"]`). Changes approval, Lua API 9+.
---@return boolean? ok
---@return string? reason
function game.photo.reset() end



