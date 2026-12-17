# BSX Lua host (Public Alpha)

Use the [focused character observation](GAME_READS.md#focused-character-observation-gamefocused_player-and-character_changed) when a quest needs the controlled character and position together. Lua player state, position and the controlled actor in the list follow that same focus on this host.

This optional Windows x64 plugin (`BSX.Lua.dll`) runs Lua scripts as mods (`lua_api` 1-10, Public Alpha for mod authors and early testers; `game.vfx` v2 is Experimental Test) with memory and time limits: each folder in `BSX/scripts/` holds `script.json` plus `main.lua` or `data_only` `tweaks.json` ([INTEROP.md](../../docs/guides/INTEROP.md)).

After a program update, check the installed `BSX.Lua.dll` if a script reports a higher Lua API than the host supports. Older hosts can report only `expected integer 1..9`. Match the host and script versions. A database refresh cannot add Lua functions, and lowering `lua_api` can hide a missing dependency.

Layout-reading helpers require the updated CDAL runtime (C API 5), an exact CDAL database and all declared IDs stored as resolved or verified. On game builds without BSX gate approval in the CDAL database, BSX leaves game events off unless `[BSX] UncheckedBuild=1` is set in `BSX/bsx.ini`.

New to BSX Lua? Start with [Write your first Lua mod](FIRST_MOD.md): a step-by-step walkthrough from an empty folder to a script with a hotkey, settings and saved data.

A script runs in one of three tiers:

- **Safe (default):** events, timers, hotkeys, logging, files in its own folder, settings, declared CDAL addresses and site packs, guarded reads, read-only game helpers and [per-save data](#per-save-data-api-3). No raw writes, native calls or FFI.
- **Changes:** a script that declares `"changes": true` and that the player approves can send a few typed requests through the game's own paths ([Changing the game](#changing-the-game)).
- **Native:** a script that declares `"native": true`, with separate player approval for its exact files, gets FFI, data writes and CDAL-managed patches ([Native tier](#native-tier)). This is full trust, not a sandbox.

Lua API 3+ scripts also receive native BSX `STAT_CHANGE` (16) as `stat_change` and after-call events 17-24 as `save_load_after` ... `battle_state_after` ([stat and after-call events](#stat-and-after-call-events-lua-api-3)); after-event 22 (`quick_slot_use_after`) is described under [item-use requests](#item-use-requests-lua-api-3). What changed in each release is in [CHANGELOG.md](../../CHANGELOG.md).

## Per-save data (API 3)

Declare `"lua_api": 3`. The safe tier exposes `bsx.save.set(key, value)` and
`bsx.save.get(key)`; no `changes` or `native` approval is needed. The player must
enable `CoSave=1` under `[BSX]` in `BSX/bsx.ini` (and leave `WorldReady` on, the default); CoSave
defaults off ([storage and recovery](../COSAVE.md#storage-and-recovery)).

Keys are strings of 1..128 bytes. Values are strings of at most 32768 bytes
(embedded NULs are preserved) or finite Lua numbers. Tables, booleans, nil,
functions, NaN and infinity are refused. There are at most 256 keys and 65536
serialized bytes per script. Numbers retain their double representation;
integers beyond Lua's exact range are best stored as decimal strings.

`set` returns true for an accepted in-memory update; it does not trigger a game
save or promise persistence. `get` returns the value, or nil for an absent key.
Both return `nil, reason` while the service is off, before the loaded slot's
data arrives, during a slot switch, or in the console. A missing/mismatching
co-save initializes an empty map. Hot reload unregisters before destroying the
old script; the new instance loads the persisted matching state asynchronously.
Unsaved changes in the old script are discarded. Each script folder has its own
namespace regardless of display name; source edits do not change that namespace.

[World Controller](examples/world_controller/README.md) clears old waypoint slots
on a save change and waits for CoSave before accepting edits. [Resume Anywhere](cookbook/resume_anywhere/README.md)
also keeps a shared JSON file and reports which stores accepted each update.

For a save/quit/load test, put this in an API-3 script's `main.lua`:

```lua
local initialized = false
bsx.on('frame', function()
    if initialized then return end
    local previous, reason = bsx.save.get('visits')
    if reason then return end -- wait for this slot's matching data/defaults
    previous = previous or 0
    assert(bsx.save.set('visits', previous + 1))
    bsx.log('co-save visits loaded: ' .. previous)
    initialized = true
end)
bsx.on('save_load', function() initialized = false end)
```

Save through the game, wait for `CoSave: committed slot...`, quit, relaunch and
load the same slot. The log should show the incremented value. If a publication
refusal occurs or no commit line is logged, the save data was not written. The loader snapshots the
bounded map on the FRAME thread at native publication and writes on its worker;
it never calls Lua on the native I/O thread. No native save/write API is exposed.
Files live under `BSX/cosave`, separate from script `data/` and the game's saves.
Co-save files of removed scripts remain in each slot folder (one pair per script ever used) until deleted manually.
Back up that entire tree together with matching game saves while the game is
closed; see [layout and recovery](../COSAVE.md#storage-and-recovery).

## Building from source and running offline

Install Visual Studio 2022 C++ Build Tools, a Windows SDK, CMake and Git. From the repository root:

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DCDAL_BUILD_BSX_LUA=ON
cmake --build build --config Release -j 4
```

`CDAL_BUILD_BSX_LUA` defaults to **OFF**. With it on, configure fetches LuaJIT (`v2.1`, statically linked; see [THIRD_PARTY_NOTICES.md](../../THIRD_PARTY_NOTICES.md)). **No `lua51.dll` is used or shipped.** The `/MD` C runtime is shared, and only separately approved [native scripts](#native-tier) can reach FFI.

Outputs are `build/bsx/lua/Release/BSX.Lua.dll`, `bsx_lua_host.lib` and [`bsx-lua-run.exe`](#run-a-script-offline).

### Run a script offline

`bsx-lua-run.exe` (in the SDK's `bsx/bin`, built as `build/bsx/lua/Release/bsx-lua-run.exe`) runs scripts with the real host and a stand-in for BSX, with no game:

```text
bsx-lua-run <script folder | scripts folder> [--seconds N] [--no-save] [--mock-world] [--fast] [--weapon-draw] [--language CODE] [--set Section/Key=value]...
```

It copies the folder (or each script folder in a scripts folder) to a temporary per-process folder and runs the copy, so the originals and their `data/` stay as they are. It sends `PLUGINS_LOADED`, about 60 `FRAME` events a second for `--seconds` (default 3, at most 600), and a save load (`SAVE_LOAD`, then `SAVE_LOADED`) after one second unless `--no-save` is given (`--fast` skips the real-time frame sleeps). `--language CODE` (for example `--language GER`, `--language JPN`, `--language ARA`) injects a mock `"BSX.Locale/1"` provider so `bsx.i18n` and localized UI panels can be tested offline across all 15 Crimson Desert languages. `--set Lua/TimeBudgetMs=20` sets a `[Lua]` value from `bsx.ini` for the run (`TimeBudgetMs`, `MaxScriptMemoryMB`); hot reload is off. Every log line is printed as it happens, then each script's state, peak memory, last callback time and last error.

Without `--mock-world`, there is no game: every CDAL ID is unavailable, so a script whose `needs_ids` isn't empty ends `off: needs <name> (offline run: no game)`, game reads return their failure, and changes and native approval are refused. With `--mock-world`, `bsx-lua-run` wires simulated snapshot/gameplay/camera/appearance/UI providers, `BSX.Hotkeys/1` and `BSX.CoSave/1`, auto-approves `Changes` (never `Native`), emits `WORLD_READY`, and prints a summary of created UI panels and toasts. The exit code is 0 when every script ended `on` (with 0 script errors under `--mock-world`), 1 otherwise and 2 for a bad command line. Passing an offline or mock-world run doesn't show the script works in game; check there too.

## Script folders and requirements

The intended plugin location is `BSX/plugins/BSX.Lua.dll`. Its scripts root is the sibling `BSX/scripts/`. Each immediate script folder contains:

```text
BSX/scripts/hello/
  script.json
  main.lua
  util.lua           # optional modules: require('util')
  lib/shapes.lua     # require('lib.shapes')
  settings.ini       # optional per-script settings
  my-sites.cdal      # optional compiled site pack
  data/
```

```json
{
  "name": "Hello",
  "version": "1.0.0",
  "lua_api": 1,
  "native": false,
  "needs_ids": ["Game::Update"],
  "needs_plugins": [],
  "packs": []
}
```

`name` and `version` are required nonempty strings; `author` is optional. Omitted `lua_api` means 1 and omitted requirement lists are empty. This source accepts `lua_api` 1 through 10. API 3 adds the [approved change tier](#changing-the-game). Hosts through 0.7.2 refuse API 10. `"lua_api": 2` adds [`cdal.value` and the player/equipment/stats helpers](#lua-api-2-offset-values-and-game-helpers); `"lua_api": 3` adds [inventory counts](#lua-api-3-inventory-counts) and [read snapshots](#lua-api-3-read-snapshots); `"lua_api": 4` adds manifest `"uses"` capability bundles (`player`, `snapshots`, `positions`, `inventory`, `definitions`, `world`, `bus`, `ui`, `combat`, `server_stats`, `server_commands`, up to 32 entries; `"server_stats"` and `"server_commands"` require `"changes": true`), `bsx.json`, `bsx.i18n` (15-language catalog loading and live `language_changed` switching), extended sandboxed `bsx.fs` (`exists`, `list`, `delete`, `mkdir`), cancellable handles from `bsx.on`/`hotkey`/`after` (`:stop()`/`:cancel()` aliases), `bsx.bus`, `bsx.audio`, and `bsx.tween`; `"lua_api": 5` adds `game.input`, `game.actors.nearby`/`screen_bounds`, `game.camera.unproject_ray` (read-only camera pose observation in `game.camera.pose()`, `world_to_screen()`, and `screen_bounds()` works in Safe tier even when `[Lua] ServerCommands=0`), `game.appearance.export_preset`/`apply_preset`, `game.item_is_dyeable`, `game.items.find`, and `"data_only": true` `tweaks.json` v2 packs; `"lua_api": 6` adds `.find`/`.info` browsing across `characters`, `skills`, `buffs`, `quests`, `stores`, and `craft_tools`, live readers (`game.buffs.active`, `game.quests.status`/`active`, `game.factions.agreement`, `game.skills.sublevel`/`sublevels`, `game.appearance.equipped_dyes`/`visual_items`), `tweaks.json` v3 (`cooldown_ms`, `stores`, `buffs`, `craft_tools`), `item_cooldown_scale`/`loot_drop_scale`, and `on_item_cooldown`/`on_loot_drop` hooks; `"lua_api": 7` adds `recipes` table/tweaks (`tweaks.json` v4 with 14 domain defaults), 6 composable hook channels (`on_catch_quantity`, `on_trap_chance`, `on_parry_range`, `on_wind`, `on_conquest_gauge`, `on_boss_rush_limit`), 11 passive events (`fishing_result`, `loot_pickup`, `skill_learned`, `skill_reset`, `pet_summoned`, `quest_dialogue`, `journal_unlocked`, `minigame_record`, `boss_rush_event`, `combat_damage`, `weapon_draw`), `game.pets.observed()`, `game.vfx` v2 (native `.effect` spawning, transform/playback controls, spawn-time tethers), `game.world.raycast_segment`/`raycast_dir`, and domain helpers across `skills`, `world`, `gameplay`, `appearance`, `ui`, `fishing`, `pets`, `mounts`, `minigames`, and `interaction`; `"lua_api": 8` adds `game.combat` overhaul controls (attack/move/action speed, hitstop, knockback, life steal, groggy scaling, tracked stat bonuses), `game.stats.find_by_name`, `game.buffs.{has,apply,remove,clear}` (plus `uid` in `active()`), `game.actors.{is_groggy,add_groggy,apply_impulse,stat}`, `game.gameplay.{hp_regen_scale,stamina_regen_scale,mp_regen_scale,no_fall_damage}`, `game.world.{day_speed,fast_travel_anywhere}`, `game.render.resolution_scale`, `game.audio` Wwise helpers, omitted/empty `game.ui.close_panel()`, `tweaks.json` v5, and 9 reactive/passive events (`attack_hit`, `kill`, `just_action`, `groggy_changed`, `buff_applied`, `buff_removed`, `interaction_request`, `interaction_received`, `interaction_result`).

`"lua_api": 9` adds `"camera"`, `"hud"`, `"blood"`, `"physics"`, and `"photo"` capability bundles, `game.camera` rig controls (`distance_scale`, `offset`, `turn_speed`, `sway_scale`, `pitch_zoom`, `camera_shake`, `rig`, `set_rig`, `reset_rig`), `game.input` right-stick feel controls (`gamepad_camera`, `set_gamepad_camera`, `reset_gamepad_camera`), native HUD controls in `game.ui` (`letterbox`, `set_letterbox`, `hud_elements`, `hud_element`, `set_hud_element`, `add_class`, `remove_class`, `set_float_property`, `clear_hud_overrides`), `game.photo` Photo Mode pose/bones/IK/cloth/lighting controls (`availability`, `status`, `bones` Safe getters plus `play_pose`, `stop_pose`, `set_pose_control`, `set_expression`, `set_look_at`, `set_character_transform`, `set_idle_props`, `set_bone_gizmo`, `clear_bones`, `set_ik_target`, `clear_ik`, `set_cloth`, `reset_cloth`, `set_world_speed`, `set_light`, `set_lantern_suppressed`, `reset`; client-side `changes: true` mutators work with `[Lua] ServerCommands=0` and reset on pause, unload, or world leave).

In the same `"lua_api": 9` tier, `game.blood` adds body-decal, ground-pool, emitter physics, and splatter controls (`settings`, `set_settings`, `set_pool_lifetime_scale`, `set_max_body_decals`, `get/set_{droplet_count_scale,spray_velocity_scale,gravity_scale,sim_speed_scale,opacity_scale,decal_all_surfaces,wetness_duration_scale}`, `status`, `reset`), `game.physics` destruction, world gravity, air density, NPC-collision, Havok powers, combat/animation feel, and ragdoll controls (`trigger_ragdoll` with `0..16` `PARagdollState` and `ragdollpresets.xml` names, `trigger_fall`, `ragdoll_tuning` with `instant_free_fall`, `motor_stiffness`, `motor_tau_scale`, `motor_damping_scale`, `motor_max_force_scale`, `hierarchy_gain_scale`, `impulse_mode`, `directional_falloff`, `point_falloff`, `corpse_piling`, `debris_hits_ragdolls`, `debris_hits_npcs`, `corpses_hit_npcs`, `bowling_trip_threshold`, `never_freeze`, `unclamp_speed`, `death_launch_scale`, `gravity_factor`, `linear_damping`, `angular_damping`, `frame0_death_ragdoll`, `no_kill_animations`, `kill_anims_blocked`, `reduce_hit_reactions` `0..3`, `hit_reactions_reduced`, `hit_reaction_duration_scale`, `hit_pushback_scale`, `disable_finisher_grabs`, `finisher_hp_threshold`, `player_hitstop_scale`, `npc_hitstop_scale`, `player_attack_anim_speed`, `player_recovery_speed`, `npc_hit_reaction_speed`, `attack_cancel_window_scale`, `suppress_combat_camera_lock`, `suppress_forced_attack_rotation`, `bypass_fatal_bleedout`, `suppress_kill_slowmo`, `suppress_finisher_camera`, `hit_flinch_*`, `heavy_hit_*`, `sprint_bump_*`, `apply_ragdoll_impulse`, `apply_bone_impulse`, `blast_ragdolls`, `blast_bodies`, `vortex_step`, `antigrav_pulse`, `break_radius`, `wake_area`, `fragility`, `easy_shatter`, `one_hit_destroy`, `destruction_damage_scale`, `chain_reaction_scale`, `debris_no_cull`, `debris_restitution`, `debris_friction`, `debris_max_linear_speed`, `debris_max_angular_speed`, `debris_density`, `debris_mass`, `debris_gravity_factor`, `debris_linear_damping`, `debris_angular_damping`, `world_gravity_scale`, and `air_density`), 6 composable hook channels (`on_camera_distance`, `on_camera_turn_speed`, `on_gamepad_sensitivity`, `on_blood_decal_lifetime`, `on_blood_splatter_scale`, `on_destruction_lifetime`), and `tweaks.json` v6.

Older hosts refuse higher `lua_api` values before running the script, while scripts using `lua_api` 1-3 retain exact earlier behavior (`bsx.on`/`hotkey`/`after` return nothing, `bsx.off` and `bsx.bus` stay absent). These script API versions are separate from the native BSX API version required by this host. Unknown/duplicate fields, invalid types, duplicate requirements, unsafe pack paths and trailing JSON fail validation. Manifests are at most 64 KiB, strings at most 256 UTF-8 bytes, and each list at most 128 entries.

Plugin load only subscribes. At first FRAME the host binds to that thread, inspects up to 64 script folders in sorted order, checks manifests, then reads and runs each eligible `main.lua` (text, at most 64 KiB).

`require('name')` loads `name.lua` from the script's own folder, and `require('lib.name')` loads `lib/name.lua`: 1 to 3 parts of letters, digits and `_`, at most 64 bytes, matched without case. Each module runs once, with the same sandbox as `main.lua`, and `require` returns what it returned (`true` if nothing); later calls return the same value. A module that requires itself, directly or through another, fails with `requires itself (a loop)`. Each file is text and at most 64 KiB, and a script loads at most 64 modules. `main` and anything in `data/` can't be loaded. A script with changes or native approval loads only files from its approved snapshot, so the approval covers every module; in the native tier, `require('ffi')` and `require('bit')` still return those libraries. `lua-check` reports a module that isn't in the folder. The console has no folder, so it has no `require`. Source and manifest files must be regular files without links/reparse points. A missing requirement produces `off: needs X` in the status list and log. The DLL resolves requested names through `cdal_id_by_name` and one `cdal_require` for the script, including offset IDs. Plugin requirements use `bsx_interface.is_loaded`.

`packs` lists relative **compiled `.cdal` files** in this script folder, for example `"packs": ["my-sites.cdal"]`. Build them with the existing [site-pack tools](../../docs/guides/PACKS.md); source `pack.json` is not a runtime database. Ship a compiled file containing the pack's signatures and, if available, values for a reference build. CDAL uses those values on a matching build and scans its signatures otherwise. The adapter opens only the checked bytes through `cdal_pack_open`, copies the results, and closes the native handle. It never searches the game's installed packs directory. Across a script's packs the limits are 4 MiB of input and 4,096 sites. An unreadable/invalid pack leaves the script off; an unresolved individual site returns `nil, reason` when queried.

## Available Lua functions

[Experimental Lua API 10](../../docs/guides/BSX_ABILITIES.md) adds controlled action samples, targeting, item key checks, cast timing, guided visual shots, on-demand banked Wwise playback (`game.audio.post_banked`) and player-attributed server HP damage tickets (`game.combat.damage_actor` / `damage_result`). Confirmed ability HP losses feed `combat_damage` with `is_ability=true`; check `is_ability` before triggering another effect from `combat_damage`. [action_inspector](examples/action_inspector) and [arc_beacon](examples/arc_beacon) are minimal experimental API 10 reference examples for exercising these primitives (not finished showcase mods).

`bsx.on('hit'|'death'|'revive', fn)` also requires native BSX API 3, unless `[BSX] CombatEvents=0` switches them off (default on). These safe-tier callbacks carry copied actor keys on FRAME; see [combat observations](#combat-observations-native-bsx-api-3) for fields and coverage limits.

`bsx.on('key', fn)` and `bsx.hotkey('ctrl+f5', fn)` are now available in the safe
tier with **native BSX API 3** and `[BSX] Keys=1` (default). Scripts using these
functions should request `lua_api: 3` for current hosts; this host also exposes
them to Lua API 1/2 scripts when running on BSX API 3. They grant no raw input,
game write, native call or menu-capture permission. The shared observer copies
events into a bounded queue, and Lua calls run on its bound FRAME thread after
reload processing. The standalone and ReShade overlay toggles use the same
hotkey service. See [key events and hotkeys](#key-events-and-hotkeys).

```lua
bsx.on("frame", function(e)
    if e.frame == 1 then bsx.log("first frame") end
end)
bsx.after(100, function() bsx.log("at a frame after 100 ms") end)
bsx.fs.write("counter.txt", "1")
local text = bsx.fs.read("counter.txt")
```

- `bsx.on(event, fn)` accepts `plugins_loaded`, `frame`, `save_load`, `equip`, `unequip`, `save_loaded`, `equip_applied`, `unequip_applied`, and the request events `title_screen`, `load_request` (`requested_stage`, `previous_stage`), `weapon_swap` (`slot`, `slot2`; paired-slot `ClientEquipment::Swap` calls only, not manual player weapon switches -- use `weapon_draw` on `lua_api: 7+` or IDs `3047`/`3048` in `weapon_watch` for player weapon switches), `quick_slot_use` (`storage`, `index`, `use_parameter`, `amount` as a decimal string), `movie` (`path`, `path_truncated`; paths over 259 bytes are cut) and `battle_state` (`in_battle`). `equip_applied` and `unequip_applied` also carry `controlled` (true or false) when BSX could read the controlled character. `world_ready` requires native BSX API 3, `[BSX] WorldReady=1` and resolved native requirements including CDAL offset ID 395 (`LoadingManager::CompletionPropertyValue`); otherwise subscribing raises an error. It copies `generation` as a decimal string, `requested_stage` as a number and `follows_save` as a boolean; no actor pointer is exposed. It is available to Lua API 1-10 scripts on this host and is not replayed. Native save delivery is the first FRAME after SAVE_LOADED; Lua preserves that order through its usual frame queue. Other loads require the native field/UI/input/camera readiness witnesses; title never emits ([WORLD_READY](../EVENTS.md#world-readiness-api-3)). Request events happen before the game function runs, but a script gets them at the next frame, like every other event. No game pointer reaches Lua. Unknown/unavailable events raise errors. At most 128 active callbacks per script. On `lua_api: 4+`, `bsx.on`, `bsx.hotkey` and `bsx.after` return a handle with `handle:off()` and `handle:active()` (plus `bsx.off(handle)`, `:stop()` / `:cancel()` aliases); API 1-3 return nothing. Events are not replayed, with one exception: a script that subscribes to `save_load` after a save already loaded gets that load once, with `replayed = true` (live loads have `replayed = false`; see [the BSX replay](../EVENTS.md#a-save-load-no-plugin-misses-api-2)). `plugins_loaded` will normally have passed before script startup.
- `bsx.log(text)` accepts up to 1,024 bytes, prefixes the folder name, replaces control characters, and returns whether it logged. At most 10 messages per script per second (60 when `[Lua] DevMode=1` is enabled); excess returns false.
- `bsx.api_version` is the running BSX interface version; `bsx.lua_api` is this script's selected Lua API from its manifest. Both are numbers, added in **BSX Lua 0.3** for scripts using any supported Lua API. Older hosts do not expose these fields. On `lua_api: 4+`, `bsx.dev_mode` reports whether `[Lua] DevMode=1` is enabled. `_VERSION` describes the Lua language version, not the BSX interface.
- `bsx.bus` (`lua_api: 4+`, non-console scripts) provides bounded plain-data cross-script messaging (`nil`, booleans, numbers, strings up to 4 KiB, and plain acyclic tables up to depth 6 / 64 entries per table / 256 total nodes): `bsx.bus.on(topic, fn)` returns a cancellable handle and `bsx.bus.emit(topic, payload)` queues delivery before the next `FRAME` (up to 256 queued messages); `bsx.bus.provide(name, fn)` registers one provider globally (`nil, reason` if already registered) and `bsx.bus.call(name, payload)` runs synchronously on `FRAME` up to depth 4 while isolating faults on the caller side (`false, reason` if the provider throws or stops; an uncaught error disables the faulting provider script until reload, so use `pcall` inside a provider for recoverable errors). All topics and providers of a script are removed when it stops or reloads.
- Script dependencies, `require` libraries, and cross-mod exports (`lua_api: 4+`, non-console scripts): `script.json` accepts `"requires": ["<folder>"]` to topologically order discovery and reject missing/cyclic/failed dependencies; `require("lib.name")` loads `<script>/lib/name.lua` (hashed by approvals); `bsx.export(name, fn)` exposes plain-data functions across states while `bsx.mods.list()` and `bsx.mods.get(folder)` return running mod proxies (all exports removed when the exporting script stops or reloads).
- Composable gameplay hooks, world events, and reversible data tweaks (`lua_api: 4+`, non-console scripts): `bsx.on("zone_changed", fn)`, `bsx.on("weather_changed", fn)`, and `bsx.on("character_changed", fn)` emit state transitions polled from `[Lua] SnapshotProvider=1` (see [`game.focused_player()` and `character_changed`](GAME_READS.md#focused-character-observation-gamefocused_player-and-character_changed)). Approved `changes` scripts with `[Lua] ServerCommands=1` can stack priority-ordered multipliers via `game.hooks.add(channel, opts)` (`:set`, `:enable`, `:remove`, `:active`, and safe `game.hooks.list([channel])`), and apply non-destructive runtime `ItemInfo`/table overrides via `game.tweaks` and optional `tweaks.json` autoload (all automatically reverted on script stop or reload; integer gameplay keys such as `gather_multiplier` and `infinite_items` require integer values). Client-side visual effects (`game.vfx.spawn`) require `changes` approval and `WORLD_READY` without needing `[Lua] ServerCommands=1`.
- `bsx.ui.panel(title)` and `bsx.ui.hud(title[, opts])` (`lua_api: 4+`, non-console scripts) create bounded retained panels in the [BSX Overlay](../overlay/README.md) through `"BSX.Lua.UI/5"` (`UI/1`-`UI/4` kept for older consumers; up to 64 panels, 128 widgets per panel, single-line labels up to 127 UTF-8 bytes, overflow `tooltip`/`text`/`colored_text` up to 512 UTF-8 bytes, and `combo`/`begin_table` items up to 2048 UTF-8 bytes via `copy_list_items`; `opts` accepts `{ pinned, solo, hide_when_closed, alpha, x, y, w, h }`, where pinned HUD panels stay visible when the overlay menu is closed unless `hide_when_closed = true`, `solo = true` hides the main BSX window while open with a built-in **BSX Menu** escape hatch, and `w`/`h` create a resizable floating window instead of auto-resizing): `:set_title(title)`, `:text(str)`, `:separator()`, `:same_line()`, `:set_next_width(w)`, `:push_color(target, col)` / `:pop_color([count])`, `:progress(fraction, overlay_text)`, `:button(label, fn)`, `:checkbox(label, initial, fn)`, `:slider(label, min, max, initial, fn)`, `:combo(label, items, initial_index, fn)`, `:listbox(label, entries, opts, fn)`, `:input_text(label, initial_text, fn)`, `:hotkey(label, chord, fn)`, `:color(label, hex, fn)`, `:begin_tab_bar(id)` / `:tab(label)` / `:end_tab()` / `:end_tab_bar()`, `:begin_child(id, opts)` / `:end_child()`, `:begin_table(id, cols, opts)` / `:table_row()` / `:table_cell(...)` / `:end_table()`, `:tree(label, default_open)` / `:end_tree()`, `:drag_float(...)`, `:multiline(...)`, `:colored_text(...)`, `:tooltip(...)`, `:section(label, default_open)` / `:end_section()`, `:set_theme(opts)`, `:set_text(id, str)`, `:set_value(id, value)`, `:set_items(id, items[, selected_index])`, `:set_hud(pinned[, alpha, x, y])`, `:set_solo(solo)`, `:clear()`, `:remove()`, and `:active()`. `bsx.ui.mouse()` returns overlay-aware cursor coordinates, mouse buttons, modifier keys, `viewport_w`/`viewport_h`, `overlay_open`, `external_menu_open`, `ui_hovered`, and `focused` (`"BSX.Overlay.State/2"` and `"BSX.ExternalMenu.State/1"`). `bsx.ui.mcm(title_or_opts_or_fn[, schema])` builds a settings-backed Mod Configuration Menu (`Reset Defaults`, `Save INI`, localized in all 15 languages; pass a builder function `function() return opts, schema end` to auto-rebuild live on `language_changed`, or call `ctrl.rebuild(opts, schema)`). `bsx.i18n` provides Safe-tier 15-language catalog loading and live switching (see [Multi-language mods (`bsx.i18n`)](#multi-language-mods-bsxi18n)). `bsx.draw` (`clear()`, `line()`, `rect()`, `circle()`, `triangle()`, `image()`, `text()`, `measure_text()`, `world_label()`, `world_line()`, `world_circle()`, `world_sphere()`) publishes up to 4096 primitives over `"BSX.Lua.Draw/4"` (`Draw/1`-`Draw/3` kept) and decodes RGBA8 images over `"BSX.Lua.Textures/1"`. UI callbacks queue from the overlay and run fault-isolated on `FRAME`; `"BSX.Lua.Toast/1"` shows corner toasts, `"BSX.Lua.Settings/1"` exposes read/write `settings.ini` editing (**INI** + **Save & Reload**), `"BSX.Lua.Approval/2"` (`Approval/1` kept) lets players approve/reload `changes` scripts from the overlay **Mods** tab, `"BSX.Lua.Conflicts/1"` exposes hook overrides, and all panels/draw primitives of a script are removed when it stops or reloads.
- `bsx.after(ms, fn)` accepts integer delays from 0 through 86,400,000 milliseconds and at most 128 timers, including queued work. Once due, a timer is queued through BSX `defer`. It runs after events on a later FRAME, after reload checks, never earlier than the next FRAME after queuing. A timer scheduled by another timer also waits. Pausing the script keeps a queued timer pending. It can run once after resume unless cancelled, stopped or reloaded. A failed defer switches that script off.
- `bsx.fs.read(path)` and `write(path, text)` access only this script's `data/`, at most 64 KiB per operation and a 4 MiB total file quota. Write returns true; denied operations raise errors. Existing subdirectories work; on `lua_api: 1-3` there is no directory-creation, delete, or external-file API, while `lua_api: 4+` adds sandboxed `exists`, `list`, `delete`, and `mkdir` inside `data/`. Overwrites account for the replaced file. Writes are written atomically via temporary files inside `data/`.

FRAME remains on the first FRAME thread; frames on another thread are ignored. Other events are copied into a per-script 256-entry queue and delivered at the next FRAME (isolated per script so one noisy handler does not drop events for other scripts), even if originally received on the same thread. Excess events are dropped, logging a warning and counting drops on overflow. Host-owned native helper calls pause the 50 ms callback watchdog so first-time asset loads inside native helpers do not trip script timeouts. Payload tables omit all native pointers. `key`, `generation`, `item_word0` and signed `count` are decimal strings, preserving 64-bit precision; `frame` and small integer fields are numbers. This scheduling does not promise same-call observation of the game.

Lua API 3 additionally accepts `bsx.on('quick_slot_use_after', fn)` on native BSX API 3. It copies `storage`, `index`, `use_parameter`, decimal-string `amount` and signed numeric `result` after ID 126 returns normally, including failures and skipped sends. There is no actor identity or consumption-completion guarantee; see [item-use requests](#item-use-requests-lua-api-3).

#### Stat and after-call events (Lua API 3)

A Lua API 3 script on native BSX API 3 can also subscribe to these. Each one needs the native event to be available: `stat_change` is off when `[BSX] StatChange=0` is in `BSX/bsx.ini`, and every event needs its IDs checked for the running game build. Otherwise `bsx.on` raises an error with the BSX result, as for any unavailable event. A Lua API 1 or 2 script gets `requires Lua and BSX API 3`.

| Lua event | Native event | Fields |
|---|---|---|
| `stat_change` | `STAT_CHANGE` (16) | `stat_id`, `delta` (exact signed decimal string: what the game was asked to add, not what it applied), `source_kind` (0 none, 1 an actor, 2 unknown) |
| `save_load_after` | `SAVE_LOAD_AFTER` (17) | `key` (decimal string), `argument`, `result` (the game's raw return code) |
| `equip_after`, `unequip_after` | 18, 19 | `bucket`, `index`, `tag`, `result` (zero is the game's success code) |
| `load_request_after` | `LOAD_REQUEST_AFTER` (20) | `requested_stage`, `previous_stage`, `current_stage` (the manager's selector after the call, not loading progress) |
| `weapon_swap_after` | `WEAPON_SWAP_AFTER` (21) | `slot`, `slot2`, `result` |
| `movie_after` | `MOVIE_AFTER` (23) | `path`, `path_truncated`, `opened` (the open call returned true; not playback) |
| `battle_state_after` | `BATTLE_STATE_AFTER` (24) | `in_battle` |

What to know before you use them:

1. These are observations of a call, copied when the game function returns. They don't prove the change happened: an `equip_after` with `result == 0` is not proof the item is equipped (use `equip_applied` for that), and `save_load_after` is not proof the world is ready (use `save_loaded` or `world_ready`).
2. No game pointer reaches Lua: the stat container, the source actor, the equipment, the manager, the movie and the HUD stay native.
3. The native events arrive on the game function's own thread, and `stat_change` can fire frequently on a non-main thread. Lua copies each one into that script's 256-entry queue and delivers it on the next FRAME; when that script's queue is full, excess events are dropped and logged without evicting events queued for other scripts. Keep `stat_change` callbacks short and filter by `stat_id` first.
4. `save_load_after` and `load_request_after` invalidate the script's copied snapshots the same way `save_load` and `load_request` do.

### Multi-language mods (`bsx.i18n`)

`bsx.i18n` is available in the **Safe tier** on `lua_api: 4+` scripts (non-console) with zero extra `"uses"` bundles, approvals, or CDAL IDs. It reads the active language from `"BSX.Locale/1"` (falling back to `"ENG"` if the service is absent) across all 15 Crimson Desert languages (`ENG`, `GER`, `FRE`, `SPA-ES`, `SPA-MX`, `ITA`, `POL`, `POR-BR`, `RUS`, `TUR`, `JPN`, `KOR`, `ZHO-CN`, `ZHO-TW`, `ARA`).

- **Catalog files:** Put UTF-8 JSON dictionaries (at most 64 KiB each; UTF-8 BOM stripped automatically; metadata keys starting with `@` ignored) under `<script>/locales/<CODE>.json` (for example `locales/ENG.json`, `locales/GER.json`, `locales/JPN.json`). In approved `changes` and `native` scripts, `locales/*.json` files are read from the script's approved static snapshot rather than live disk.
- **Localized sidebar name (`"_mod_name"`):** Add an optional `"_mod_name"` key to `locales/<CODE>.json` to localize the mod's display name in BSX Overlay's **Mods** sidebar and `BSX.Lua.Status/1` without changing `script.json` or approval hashes. This also works for zero-code `"data_only": true` `tweaks.json` packs.
- **API:**
  - `bsx.i18n.language() -> code, { code, native_name, source, is_rtl }` (`source` is `"default"`, `"game"`, or `"override"`).
  - `bsx.i18n.is_rtl() -> boolean` (`true` for `"ARA"`).
  - `bsx.i18n.languages() -> { { code, native_name, is_rtl }, ... }` (all 15 canonical languages).
  - `bsx.i18n.load([dir_or_table [, opts]]) -> T`: loads catalogs from `<script>/locales` (or a custom static subfolder `dir`, or an inline table `{ ENG = {...}, ... }`) and returns a callable translator handle (`T(key [, vars_or_fallback [, fallback]])`, `T.t(...)`, `T.list(keys [, vars])`, `T.language()`, `T.is_rtl()`). Interpolation replaces `{name}` placeholders cleanly; missing keys fall back through the active fallback chain (default `SPA-MX -> SPA-ES -> ENG`, customizable via `opts.fallbacks`) then optional fallback string then `key`. Folder translators reload automatically before `language_changed` callbacks fire. Repeated folder loads for the same folder and fallback options reuse the existing catalog slot.
  - `bsx.i18n.t(key [, vars_or_fallback [, fallback]])`: looks up `key` in the script's most recently loaded translator.
  - `bsx.i18n.on_change(fn)` / `bsx.on("language_changed", fn)`: returns a cancellable handle; fires on `FRAME` (even before `world_ready`) whenever the active language changes, with `{ language, previous, source, is_rtl, native_name }`.
- **Live UI refresh:** Call `panel:set_title(T("panel.title"))` + `panel:clear()` and rebuild controls inside `bsx.i18n.on_change(...)` (or use `panel:set_text` / `panel:set_items`, including `BSX_LUA_UI_BEGIN_TABLE` headers). For `bsx.ui.mcm`, pass a builder function `bsx.ui.mcm(function() return opts, schema end)` so MCM auto-rebuilds in place on `language_changed` while keeping live values; `ctrl.rebuild(opts, schema)` triggers a manual rebuild. Built-in MCM controls (`Reset Defaults`, `Save INI`, status toasts) are localized automatically in all 15 languages. `bsx.draw.measure_text` accounts for wide CJK glyphs (`1.9 * adv`).

```lua
local T = bsx.i18n.load() -- reads <script>/locales/<CODE>.json
local panel = bsx.ui.panel(T("panel.title"))

local function build_ui()
    panel:set_title(T("panel.title"))
    panel:clear()
    panel:text(T("panel.greeting", { lang = T.language() }))
    panel:button(T("btn.apply"), function()
        bsx.ui.toast(T("toast.applied"), { level = "ok" })
    end)
end

build_ui()
bsx.i18n.on_change(build_ui)
```

- **Offline testing and validation:** Test any language without launching the game via `bsx-lua-run <mod_folder> --mock-world --language JPN`, and validate all 15 catalogs (UTF-8, 64 KiB cap, key parity, `{placeholder}` parity, em-dash bans, optional `@source` hashes, and `BSX.Lua.UI/5` byte budgets: 127 B single-line, 159 B toast, 63 B category, 512 B overflow `tooltip`/`text`/`colored_text`, 2048 B `combo`/`begin_table`) with:

```text
python -m cdal_tools.lua_locale_check <mod_folder>
```

### Declared addresses: `cdal.address` and `cdal.status`

`cdal.address(name)` returns an exact numeric address, or `nil, reason`. The name must be in `needs_ids` or expanded from manifest `"uses"` capability bundles; an unlisted name is refused **before** calling CDAL. The native adapter uses `cdal_id_by_name`, `cdal_address` and `cdal_lookup`, so no generated Lua ID table is used at runtime. Offset IDs can satisfy requirements but have no address. `cdal.status(name)` applies the same allowlist and returns `verified`, `resolved`, `scanned`, or the reason the address is unavailable. In the safe and changes tiers, no lookup makes a function callable from Lua. Approved native scripts receive lightuserdata pointers from `cdal.address` and `pack:address`, usable with `ffi.cast` and `mem`; the read-only `game` helpers retain numeric results.

```lua
-- script.json needs_ids includes "WorldSystem::sInstance".
local address, why = cdal.address("WorldSystem::sInstance")
if address then bsx.log(cdal.status("WorldSystem::sInstance"))
else bsx.log(why) end
```

### Declared site packs: `cdal.pack`

`cdal.pack(path)` returns a read-only query interface for that exact manifest path, or `nil, reason`. Use `pack:address(site)` and `pack:status(site)`; names are local to that pack. Results are snapshots refreshed on script reload. There are no open/write/report/native-handle functions exposed to scripts.

```lua
-- script.json packs includes "my-sites.cdal".
local pack = assert(cdal.pack("my-sites.cdal"))
local address, why = pack:address("World::sInstance")
bsx.log(address and pack:status("World::sInstance") or why)
```

### Script settings: `config` / `bsx.config`

Both names refer to the same table. `int(section, key, default)`, `float(...)`, `bool(...)` and `string(...)` read a snapshot of the script's optional `settings.ini`. Defaults are respectively `0`, `0`, `false` and `""`. Missing keys and malformed numeric/boolean values return the supplied default; defaults must have the requested type. Integers must fit Lua's exact range, floats must be finite, and booleans accept only `true`, `false`, `1`, `0`. Keys/sections are case sensitive; use `""` for keys before any section. Whitespace is trimmed, `;`/`#` start comment lines, duplicate keys use the last value, and quotes/inline comments are literal. Reload rereads the file. The limits are 64 KiB, 512 keys, 256 bytes per key/section and 4,096 bytes per value. Links and unreadable files are errors, not missing-file defaults.

The [overlay settings editor](../overlay/README.md#editing-a-script-in-mods) shows only entries that fit its smaller fields.

On Lua API 4+, `config.set(section, key, val)` updates the in-memory settings snapshot (`val` may be a string, finite number, or boolean; newlines, NULs, and `[`, `]`, `=` in section/key tokens are rejected) and `config.save()` losslessly flushes pending changes to that script's `settings.ini` while preserving existing comments, section structure, and untouched keys. Writes from `config.save()` suppress self-triggered `settings.ini` hot-reload for that save without changing external edit reload behavior or revoking script approvals. `config.save()` is refused in the interactive console.

```lua
local interval = config.int("Display", "IntervalMs", 1000)
local scale = config.float("Display", "Scale", 1.0)
local enabled = config.bool("Display", "Enabled", true)
local title = config.string("Display", "Title", "Status")
if enabled then bsx.after(interval, function() bsx.log(title .. " scale " .. scale) end) end
```

### Checked reads: `mem` / `bsx.mem`

`read_u8(address)`, `read_u32(address)`, `read_u64(address)`, `read_f32(address)` and `read_ptr(address)` return the value, or `nil, reason` on a bad/unreadable address. Inputs must be numeric nonnegative integers at most `2^53 - 1`; native scripts may also pass the lightuserdata pointers returned by CDAL. Every touched page is checked with `VirtualQuery`, then the actual copy runs under `__try`/`__except` to cover page-protection races. Safe and changes scripts have no raw write, allocation, native call or FFI binding. `read_u64` returns a **decimal string**, preserving every bit; the other functions return numbers. A null pointer stored in readable memory returns `0`; an unrepresentable pointer returns `nil, reason`.

```lua
local slot = cdal.address("WorldSystem::sInstance")
if slot then
    local world, why = mem.read_ptr(slot)
    if world == nil then bsx.log(why) end
end
```

### Lua API 2: offset values and game helpers

Set `"lua_api": 2` or higher in `script.json` to get these read-only helpers. API 3+ can separately opt into [Changing the game](#changing-the-game).

- `cdal.value(name)` returns an `offset` ID's value (a struct member offset or a constant) as a number, or `nil, reason` (`not an offset ID`, `unresolved`, or not listed in `needs_ids`). The allowlist is the same as `cdal.address`.
- `game.player()` returns the address of the actor of the character the player controls, or `nil, reason`. It reads `WorldSystem::sInstance` once, then the members `WorldSystem::ActorManager` and `ClientActorManager::ControlledActor`. Before a world has loaded the reason is `no world yet`.
- `game.equipment(actor)` returns the actor's equipment component (through `Actor::Components` and `ActorComponents::Equipment`), and refuses one whose vtable isn't `pa::ClientEquipSlotActorComponent::vftable`.
- `game.stats(actor)` returns the actor's stat container (through `Actor::Components`, `ActorComponents::Status` and `CommonStatusActorComponent::StatContainer`): the object the `StatusComponent` stat IDs take.
Every ID a helper walks must be in `needs_ids`, so a game build that lacks one shows `off: needs X` at start instead of failing later. A helper that meets an undeclared ID says `X not listed in script.json needs_ids`; a null or unreadable pointer on the way says which member it was. Every pointer is read with the same checks as `mem.read_ptr`. These read helpers return plain numeric addresses for `mem`; they do not write or call game code. The paths follow [Player, component and loading offsets](../../docs/guides/MOD_AUTHORS.md#player-component-and-loading-offsets); controlled-actor identity can change during character switches.

```lua
-- script.json: "lua_api": 2, "needs_ids": ["WorldSystem::sInstance", "WorldSystem::ActorManager",
--   "ClientActorManager::ControlledActor", "Actor::Components", "ActorComponents::Status",
--   "CommonStatusActorComponent::StatContainer"]
bsx.on("save_loaded", function()
    local actor, why = game.player()
    if not actor then return bsx.log(why) end
    local stats = game.stats(actor)
    bsx.log(stats and ("stat container at " .. stats) or "no stats yet")
end)
```

### Lua API 3: inventory counts

Set `"lua_api": 3` or higher in `script.json` and use BSX Lua 0.3 or newer. API 3+ includes all API-2 helpers; API 1–2 scripts do not see `game.inventory`.

- `game.inventory.count(item_id)` returns the sum of positive stack amounts whose **exact u16 row ID** matches `item_id`, across every bucket in the controlled actor's own inventory holder. The result is a decimal string, including `"0"` when absent, preserving signed 64-bit precision. Accepts integer numbers 0 through 65534; 65535 is the empty-row sentinel. It returns `nil, reason` for invalid arguments, missing IDs/player/holder, a wrong holder vtable, unreadable data, unsupported record stride, count overflow, or limits (256 buckets and 4,096 slots in total, including empty slots). Detected changes to array pointers/lengths also fail; this is a guarded observation, not an atomic game snapshot. Each bucket's item array is checked for readable memory once, then each record is copied under an exception guard, instead of querying memory once per slot.

Inventory counts require these twelve names in `needs_ids`: `WorldSystem::sInstance`, `WorldSystem::ActorManager`, `ClientActorManager::ControlledActor`, `Actor::Components`, `ActorComponents::Inventory`, `pa::ClientInventoryActorComponent::vftable`, `InventoryHolder::Buckets`, `InventoryHolder::BucketCount`, `InventoryBucket::SlotCount`, `InventoryItem::Stride`, `InventoryItem::Row`, `InventoryItem::Amount`. Scripts never call `Inventory::GetItemCount`. That native function can redirect to an owner's holder, select storage, group ItemInfo rows and exclude rows; the Lua helper deliberately reports physical stacks in the actor's own holder, so its result can differ from the HUD. For copied records, use the separately declared [inventory snapshot](#lua-api-3-inventory-and-equipment-snapshots); there is no `game.inventory` write API in API 3 (`game.inventory.add`/`.remove` require `lua_api: 4+`).

The inventory helper and the smoke script use only guarded reads. To try them, copy [examples/smoke](examples/smoke) to `BSX/scripts/smoke`; its messages appear as `[smoke] smoke: ...` in `BSX/bsx.log`, with one verdict 30 seconds after the deferred checks started by the first `SAVE_LOADED` finish. It needs completion-event support on the running build.

```lua
-- lua_api 3, with all twelve inventory requirements above in script.json.
local count, why = game.inventory.count(1980) -- arbitrary exact row, not a money identity
bsx.log(count and ("exact item row 1980: " .. count) or why)
```

### Lua API 3: host-owned policies

Approved Changes scripts can call `game.weather.scale_precipitation(rain_factor, snow_factor)` with two finite numeric factors in 0..1, or `game.weather.reset_precipitation()`. Enable `[Policies] precipitation=1` in `BSX/plugins/BSX.Lua.dll.ini` as a separate player opt-in; it defaults off. Declare `Weather::GetRainIntensity`, `Weather::GetSnowIntensity`, `WorldSystem::sInstance`, `WorldSystem::RenderManager` and `RenderManager::WeatherState`. Both calls return `true` or `nil, reason`; a conflicting folder receives `owned by <folder>` and cannot reset the owner. Publication runs on FRAME. Stop, error, reload and removal reset the value before Lua teardown.

`game.weather` is now a callable table in API 3; the existing `game.weather()` raw snapshot remains available to read-only scripts and the console, with its existing declarations. Only approved Changes scripts receive the policy methods; native approval alone and console Changes approval do not grant them. The host installs one lazy CDAL hook per getter and uses one immutable atomic rain/snow value. No Lua executes on the hooked thread. Unknown context and nonfinite native results pass through unchanged. No climate writes or native FRAME getter calls are added.

See [POLICIES.md](POLICIES.md) for setup, policy bounds and adding future policies. [weather_dial](examples/weather_dial) cycles 100% / 50% / 0% with **Ctrl+Shift+F5**, then logs raw rain/snow for comparison. Plain F10 remains the overlay shortcut.

### Lua API 3: inventory and equipment snapshots

See [Lua API 3: inventory and equipment snapshots](GAME_READS.md#lua-api-3-inventory-and-equipment-snapshots) in the game reading helpers.

### Lua API 3: read snapshots

See [Lua API 3: read snapshots](GAME_READS.md#lua-api-3-read-snapshots) in the game reading helpers.

### Controlled player state flags

See [Controlled player state flags](GAME_READS.md#controlled-player-state-flags) in the game reading helpers.

### Definition browsing

See [Definition browsing](GAME_READS.md#definition-browsing) in the game reading helpers.

### Player and camera positions

See [Player and camera positions](GAME_READS.md#player-and-camera-positions) in the game reading helpers.

### Guarded reads and the time limit

The default 50 ms callback budget (`TimeBudgetMs=50`) tracks Lua thread CPU time for raw `mem.read_*`, definition-walk guarded reads, and Lua loops, with a wall-clock preemption ceiling (`clamp(10x budget, 500 ms, 2000 ms)`) so OS scheduler preemption during heavy loading screens does not disable healthy scripts while runaway loops still terminate promptly. Host-side `game.player_position()`, `game.camera_position()`, snapshot readers, `bsx.system.*`, `bsx.memory.*`, `bsx.i18n.*`, `bsx.ui.mouse()`, and `game.*` readers and setters pause the watchdog during their native host, OS, service, and filesystem work. `VirtualQuery` can be expensive in a large game process. The host caches up to 64 validated memory regions (base, size and protection) for one protected Lua call, then discards them on success, error or timeout. Startup, events, deferred steps and native finalizers each start with an empty cache. Cache entries are thread-local metadata, never copied game values; every memory copy still has an SEH guard, including cache hits. Pages can change after validation, and readability does not establish object ownership or an atomic snapshot.

With a working set that fits the cache, queries scale with distinct regions touched, rather than fields, array slots or name characters. Inventory preflights each bucket's whole array; name reads preflight a region at a time and stop at NUL without touching the next region. Repeated `mem.read_*` calls over equipment or stat arrays share the same region checks. Crossing a region boundary needs another query; eviction needs a fresh check. Bounds, ID declarations, change detection and error results still apply. Write checks always query current protections separately.

Split larger diagnostics with `bsx.after(0, next_step)`, which runs on a later frame. The smoke example uses deferred helper groups and queues `smoke: step <group> elapsed_ms=<ms> frame=<n>` using sandbox `os.clock()`. It reacquires game pointers in each step and drains queued results under the ten-line/second log quota. `examples/where_am_i` reports availability and timing for `game.position(player)`, `game.actors`, `game.stats.read` and `game.in_cutscene`. A `false` cutscene result counts as a successful read.

### Avoiding callback timeouts and catalog limits

Follow these practices when writing new scripts so loading screens and language changes never trip host limits (`python -m cdal_tools lua-check` warns on violations before running the game):

- **Gate per-frame work on `world_ready`**: Inside `bsx.on("frame", ...)`, return early when game world state is not ready (`world_ready` tracked from `world_ready` / `title_screen` / `save_load` events, or throttled `game.player_state()` checks).
- **Keep `frame` callbacks lightweight**: Never call `bsx.system.info()`, `bsx.memory.info()`, `bsx.fs.*`, or `config.save()` directly on every frame. Use `os.clock()` for frame-to-frame deltas, throttle UI/status polling with `bsx.every(...)` or a frame counter, and debounce `config.save()` on sliders.
- **Load translations once at startup**: Call `local T = bsx.i18n.load()` at module top level, not inside `bsx.on("language_changed", ...)` or `frame` callbacks. Existing folder translators reload their strings automatically before `language_changed` fires, so callbacks only need to rebuild or refresh UI widget labels.

## Native tier

Lua API 3+ accepts `"native": true` only with **separate player approval**. It grants FFI, arbitrary native calls and raw data writes. Safe scripts and scripts that request only `changes: true` still have no FFI or raw writes. A native request requires `lua_api: 3` or higher; hosts predating this addition refuse it. Native approval does not grant the typed changes API, and changes approval does not grant native access.

1. Review the script folder. The author sets `"lua_api": 3, "native": true` in `script.json` and declares all CDAL names in `needs_ids`.
2. Start once without approval. The script does **not** execute. Find `[<folder>] native SHA-256: <digest>` in `BSX/bsx.log`; its status is `off: native tier not approved in BSX.Lua.dll.ini`.
3. After reviewing those files, add the folder name and logged digest to `BSX/plugins/BSX.Lua.dll.ini`:

   ```ini
   [Native]
   native_hello=1
   [Native.SHA256]
   native_hello=<64 lowercase hex characters copied from the log>
   ```

4. Restart: BSX snapshots the INI at plugin load. A running script logs `on (native: safety promises off)`; its status line and the aggregate status/service also carry `native: safety promises off`.
5. Review and approve again after static files change. Missing flags, missing/stale hashes and unreadable snapshots leave the script off with the same approval status. A native script never falls back to the safe tier.

The folder key, snapshot bounds, static-file selection and SHA-256 format are exactly those in [Changing the game](#changing-the-game), including the `BSX changes v1\n` hash prefix. The approval sections are separate. The executed source/config come from the hashed snapshot; pack bytes must match it. With hot reload enabled, a static-file notification stops the old native state before queued events/timers, restores its CDAL patches and skips `on_unload`. After debounce, the replacement needs matching approval. `data/` changes do not revoke approval. With `HotReload=0`, the loaded snapshot runs until restart; FFI-loaded external code and mutable data are outside that snapshot guarantee.

| Native-only API | Contract |
|---|---|
| `ffi`, `require("ffi")` | The LuaJIT FFI module: `cdef`, `cast`, `new`, native calls, `C` and `load`. See [upstream FFI semantics](https://luajit.org/ext_ffi_semantics.html). |
| `bit`, `require("bit")` | LuaJIT bit operations. Native `require` returns `ffi` and `bit`; any other name loads a module from the script's folder, as for every script. |
| `cdal.address(name)`, `pack:address(site)` | Lightuserdata pointers usable with `ffi.cast("const uint32_t*", address)` or a checked function prototype. Manifest allowlists still apply. Missing/unresolved values return `nil, reason`. |
| `mem.write_u8/u16/u32/u64/f32/ptr(address, value)` | `true` or `nil, reason`. The address is an exact nonnegative number up to `2^53-1`, or CDAL lightuserdata. Integer values must fit the destination; u64/ptr also accept unsigned decimal text, and ptr accepts CDAL lightuserdata. f32 requires a finite representable value. For a cdata pointer, use `tonumber(ffi.cast("uintptr_t", p))` only when exactly representable. |
| `cdal.patch(name, bytes)` | `true` or `nil, reason`. A named ID from `needs_ids`, plus a binary Lua string of 1–4,096 bytes (NUL bytes allowed). At most 128 patches per script. Uses CDAL's `Patch` with the manifest name as owner, priority 0; conflicts retain CDAL's error naming the other owner. Handles stay in the host and restore original bytes on stop, failure or reload. Requires a runtime built with hooks. To change a value, prefer `cdal.rule`: a patch conflicts with every other mod at the same bytes. |
| `cdal.rule(name, spec)` | A rule handle, or `nil, reason`. Declarative register edits run by the host inside one CDAL mid hook at a named ID; no Lua runs on the game thread. See [Hook rules](#hook-rules-native-tier). |

Each `mem.write_*` checks **every touched page before writing**: committed, writable, non-executable, no guard/no-access pages. It never changes protection. The copy is SEH-wrapped for races; a copy fault poisons the script. Protection rejection returns a reason and leaves it running. This cannot make a concurrent page-protection change atomic. Use `cdal.patch` for code patches; do not bypass the shared manager through FFI. Raw data writes and arbitrary native effects are not rolled back.

Native scripts use their own Lua state and **run in the interpreter**. On the pinned Windows LuaJIT build, a hardware fault in JIT-generated FFI code cannot reliably unwind to the host; interpreter execution keeps recoverable faults inside the outer SEH guard. Safe/changes scripts retain their existing JIT behavior. The Lua allocator cap and callback watchdog still apply, including `ffi.new` allocations. FFI finalizers registered with `ffi.gc` or `ffi.metatype(..., {__gc=...})` are queued during GC (at most 128), then run after the protected Lua call under the same deadline. New finalizers queued by those callbacks wait for another callback. Finalizers are skipped during state teardown, revocation or after a fault; release external resources explicitly during normal operation.

Recoverable hardware faults during startup, events, timers and finalizers log exception code, phase, module+RVA (absolute address when unmapped), memory access and thread. The host marks only that script off after unwinding across Lua, cancels its queued work, restores managed patches and closes its state. Lua `pcall`/coroutines cannot swallow those hardware faults. This is best-effort recovery, not isolation from arbitrary native code.

### Hook rules (native tier)

Most popular mods change one value at one place in the game's code. A **hook rule** does that without C++: you name a CDAL ID and list what to change in the CPU registers when the game reaches it. Rules need the native tier. The full reference, with every field, limit and example, is in [Hook rules](HOOK_RULES.md).

### Security notes

**Native: safety promises off.** Approve native scripts as you would approve DLL mods. [FFI can load native libraries and access process memory](https://luajit.org/ext_ffi_api.html); it can bypass the host's filesystem rules, declared-address checks and guarded-write checks. Folder approval is not a security boundary against a malicious approved script or a signature for external DLLs. Do not load executable content from mutable `data/` or unreviewed external paths.

A separate Lua state does not isolate native memory corruption. SEH cannot undo damage, recover every fault (including stack exhaustion/process termination), or safely interrupt a stalled native call. The deadline is checked when such a call returns; external native allocations and threads are outside the Lua memory/time caps. Native authors must establish the function ABI, thread, ownership and lifetime contract before calling a game function. Approval does not validate any game ABI or bypass `[Lua] ServerCommands=0` for `game.stats.add`.

The [native_hello example](examples/native_hello/main.lua) reads one declared pointer slot with FFI and writes nothing. Never introduce a deliberate fault in game to test the fault guard.

## Changing the game

**Default refusal vs opt-in `[Lua] ServerCommands=1`:** by default (`[Lua] ServerCommands=0`), server-simulation mutations refuse without touching game pointers: valid `game.stats.add` calls return `nil, "stat request semantics and FRAME calling context are not verified"` and inventory/world commands return `nil, "server commands are disabled in BSX.Lua.dll.ini ([Lua] ServerCommands=1)"` ([heal_hotkey](examples/heal_hotkey/main.lua) reports approval without submitting a request, even with server commands enabled). Enabling `[Lua] ServerCommands=1` alongside `changes` approval unlocks host-queued server commands on `FieldTime::Tick` and `ServerRequest::ExecuteQueuedEvent`.

The author must set `"lua_api": 3` (or higher) and `"changes": true` in `script.json`. `changes` is a strict boolean, defaults to false, and requires API 3+. Unknown fields remain errors. The player must separately approve the **folder and its files** in `bin64/BSX/plugins/BSX.Lua.dll.ini`:

```ini
[Changes]
heal_on_load=1
[Changes.SHA256]
heal_on_load=<64 lowercase hex characters copied from the log>
```

The player double-clicks `bin64/BSX/Approve BSX scripts.cmd` (from the BSX zip) or approves directly from the BSX Overlay **Mods** tab via the internal `BSX.Lua.Approval/2` service (which pins the digest shown in the overlay and fails if writing `BSX.Lua.dll.ini` or `BSX/bsx.ini` fails): it shows each script that needs approval, with its files and SHA-256, asks, and writes these lines. By hand: start once without approval and find `[heal_on_load] changes SHA-256: ...` in `bin64/BSX/bsx.log`. Review the folder before copying that digest. The plugin file `BSX.Lua.dll.ini` must be UTF-8. The approver converts a UTF-16 plugin file to UTF-8 and `bsx-doctor` flags one. Overlay approvals preserve the encoding of the separate core file `BSX/bsx.ini`, including BOM-marked UTF-16LE. Restart after editing the INI by hand: BSX snapshots plugin settings at plugin load. Keys are folder names, not manifest display names, and are case sensitive. The host never approves a script without explicit player action. Missing approval produces `on (read-only: changes not allowed in BSX.Lua.dll.ini)`; a stale digest produces `on (read-only: changes approval hash missing or mismatched)`. Events, logs and reads still run. Missing declared IDs still switch the script off as usual.

The hash covers every static regular file recursively, including source, manifest, packs and nested files. Two things are left out: the writable top-level `data/` folder, which is mutable input/output, and the top-level `settings.ini`, which holds the player's settings, so changing a hotkey or a value there doesn't revoke the approval. The script still decides what each setting may do; a `settings.ini` in a subfolder is hashed like any other file. So a script with changes or native approval can't run code from anywhere else: `load` and `loadstring` raise `load is off in scripts with changes or native approval` there. Read-only and unapproved scripts keep them. Empty directories and timestamps do not affect approval. The snapshot rejects links and unsafe paths, pins files while reading, and permits at most 1,024 entries, depth 8 and 8 MiB. SHA-256 input is `BSX changes v1\n`, followed by sorted ASCII relative paths with forward slashes; each path and file content has a little-endian u64 byte-length prefix. Source/config use those exact snapshot bytes; pack bytes must match. The hash is not a signature or a trust certification.

With hot reload, a static-file notification revokes old change calls immediately, then the replacement is checked after the existing debounce. Changed files require a new digest approval. With `HotReload=0`, the already loaded approved source/config/pack snapshot continues until restart; edited code cannot run under the old approval. `data/` writes do not revoke approval. Unload callbacks cannot change the game.

Approved scripts get callable `game.stats` and `game.equipment` tables: `game.stats(actor)` and `game.equipment(actor)` still read, while `.add` / `.add_actor` and `.equip` / `.unequip` are added (`game.inventory.add` / `.remove` and `game.world.set_time` / `.set_weather` / `.reset_weather` / `.teleport` also require `lua_api: 4+` with `"changes": true`). Unapproved scripts have callable `.read`, but no mutating helpers; API 1/2 are unchanged. By default (`[Lua] ServerCommands=0`), valid `game.stats.add` calls return `nil, "stat request semantics and FRAME calling context are not verified"` and the expanded inventory/world commands return `nil, "server commands are disabled in BSX.Lua.dll.ini ([Lua] ServerCommands=1)"`. With `[Lua] ServerCommands=1`, exact build match, and `WORLD_READY`:

- `game.stats.add(stat_id, delta)` and `game.stats.add_actor(actor_key, stat_id, delta)` accept stat ID `0..65534` and nonzero integer `delta` in `[-1,000,000, 1,000,000]` on `ServerRequest::ExecuteQueuedEvent` (341) -> `FindCharacterScope` (339) -> `ApplyStatDelta` (10). [Heal on load](examples/heal_on_load/main.lua) queues one request per save-related `world_ready` generation. A `true` result means the host accepted the request. Check HP separately to observe any change.
- `game.equipment.equip(bucket, index[, slot_tag])` (defaulting `slot_tag = 0xFFFF` auto-slot via `ActorEquipment::RequestEquipItem` `280` -> `ClientEquipment::Equip` `34`) and `game.equipment.unequip(slot_tag)` (`ClientEquipment::Unequip` `35`) queue equipment changes on `FieldTime::Tick` (158).
- `game.inventory.add(row, count)` and `game.inventory.remove(bucket, index, count)` plan/apply up to `10,000,000` per call on `ServerActor`, mirror onto `ClientActor` on `FieldTime::Tick` (158), and notify the client UI inventory dispatcher (`TrocTrEquipItemAck::Receive` `5760` -> `WorldSystem+0x80+0x340`). [Player Toolkit](examples/player_toolkit/README.md) and [Gameplay Tweaks](examples/gameplay_tweaks/README.md) recheck selected bag stacks against a fresh snapshot before slot actions. Compare `actor_key`, `generation`, row, bucket, index and the exact decimal `instance_id` string. Take the count from the same snapshot. The queue receives slot coordinates, so a later inventory change can still affect execution.
- `game.world.set_time(hour, minute, second[, same_day])` updates `FieldTime::sServerTime` (224), `FieldTime::sClientTime` (225), and local `FieldTime` state on `FieldTime::Tick` without triggering a stage reload.
- `game.world.set_weather(options)` / `reset_weather()` enqueue `WeatherController::SetTriggerOverride` (324) with a snapped interpolation weight on `FieldTime::Tick` and apply host-owned `Weather::Compose` (2245) + `Weather::GetWindPack` (144) overrides (supporting `rain`, `snow`, `humidity`, `temperature`, `wind`, and optional `fog`, `cloud_density`, `cloud_alpha`, `cloud_speed`, `cloud_thickness`, `sun_brightness`, `wetness`, `dust`).
- `game.world.teleport(x, y, z[, yaw_deg[, snap_to_ground]])` updates controlled `ClientTransformSyncActorComponent::RequestPackedPosition` (1664) on `FieldTime::Tick` (and routes `snap_to_ground = false` through server-side `ServerTransformSyncActorComponent::Teleport` `6222`-`6224` when available so streamed cells such as test levels load cleanly); when `snap_to_ground` is `true`, it queries loaded heightfield elevation via `pa::ClientProjectile_Shot::Slot2_GroundHeightQuery` (`5931`) with hover gravity-hold and 2-hit ground stability (rejecting `<= -400` / `0` voids) and keeps a 5 s `FieldTime::Tick` watch so distant destinations land on surface once streamed, alongside roof-aware summon handling (`29`).
- `game.world.set_time_scale(scale)` and `game.world.set_game_speed(scale)` apply host-owned speed overrides at `FrameTimer::PrimaryScaleStore` (1602), paired with read-only `game.world.time_scale()`, `game.world.game_speed()`, passive player-pin `game.world.map_marker()` (`pa::TrocTrCreateOrChangeSelfDestinationReq::Slot2_Callee_Check`, 3036), and passive lock-on/target observer `game.world.target()` (`CommonTargetActorComponent::UpdateTargetKey`, 1044). The host can reapply active overrides after a load. [FastLoad Companion](cookbook/fastload_qol/main.lua) releases its own Quick-Freeze with `game.world.set_game_speed(nil)` once the next world is ready.
- `game.movement.free_fly()` / `set_free_fly(enabled)`, `fly_speed()` / `set_fly_speed(speed)`, `speed()` / `set_speed(scale)`, and `jump_scale()` / `set_jump_scale(scale)` provide camera-relative Free Fly, movement speed, and jump boost via `PhysicsBody::IntegratePosition_Delta` (`24`) on the controlled player's physics body.
- `game.character_display_name(row)` (and optional `display_name` on `game.actors()` / `game.player_state()`) resolves cached `CharacterInfo` localized names via `CharacterInfo::ReadBinary` (`1107`) + `LocalizableString::ReadBinary` (`5694`) and `Localization::sTextPoolManager` (`1326`).
- `game.gameplay.interact_hold()` / `set_interact_hold(seconds_or_nil)` (IDs `610`/`611`), `durability_wear()` / `set_durability_wear(scale)` (ID `18`), `gather_multiplier()` / `set_gather_multiplier(mult)` (`Inventory::InsertIntoHolder`, ID `146`, plus `ItemValue::AdjustAmount`, ID `1103` with server-client ACK deduplication, scaling stackable non-money player drops while bypassing `game.inventory.add`), `damage_dealt()` / `set_damage_dealt(0.0..20.0)`, `damage_taken()` / `set_damage_taken(0.0..5.0)`, `stamina_cost_scale()` / `set_stamina_cost_scale(0.0..5.0)`, `mp_cost_scale()` / `set_mp_cost_scale(0.0..5.0)` (`StatEntry::EvaluatedRateCoefficient_Hook` `1564`, `StatEntry::ImmediateDelta_Hook` `1565`, `SkillResource::OneOffAmount_Hook` `1562` via `StatDefinitions::ClientRoot` `252` + `StaminaSelector` `1563`, alongside `StatusComponent::ApplyStatDelta` ID `10`), `skill_xp_multiplier()` / `set_skill_xp_multiplier(0.0..100.0)` (`CommonSubLevelActorComponent::ApplyExperienceDelta`, ID `740`), `ammo_saving()` / `set_ammo_saving(enabled)` (`AmmoSave::ChanceLookupReturn`, ID `1560`), `infinite_items()` / `set_infinite_items(0..2)` (`ItemValue::SubtractAmountChecked`, ID `1540`, bypassing `game.inventory.remove`), `flight_freedom()` / `set_flight_freedom(enabled)` (`IDs 1084, 1013, 1581, 1582, 30`), `no_timewrap_cooldown()` / `set_no_timewrap_cooldown(enabled)` (`TimeWrap::CooldownDecision`, ID `581`), `parry_window_scale()` / `set_parry_window_scale(0.5..5.0)` (`Combat::JustTimingCompare`, ID `591`, plus `ID 1682`), `menu_time_scale()` / `set_menu_time_scale(0.0..1.0_or_nil)` (`UiControlManager::MenuTimeScaleResult` `1600` + `RequestedTimeScale` `1601`), `stealth()` / `set_stealth(enabled)` (ID `721`), `no_wanted()` / `set_no_wanted(enabled)` (`Wanted::EvaluateState` ID `174` returning `7`, and ID `720`), `shop_price_scale()` / `set_shop_price_scale(scale)` (ID `3760`), `craft_cost_scale()` / `set_craft_cost_scale(0.0..1.0)` (`Crafting::MaterialReductionBuffGate` `3877` + `AmmoSave::ChanceLookup` `1561`, `0.0 = Free Crafting`), and `game.camera.fov()` / `set_fov(30..140_or_nil)` (`ViewRenderer::ComposeCamera_FovStore/FovBlendStore`, IDs `2242`/`2239`) apply bounded host-owned overrides for Lua API 4 `changes` scripts under `[Lua] ServerCommands=1` without executing Lua on hooked game threads; save/load and title transitions reset all overrides to native defaults. See [`gameplay_tweaks`](examples/gameplay_tweaks) for the three-panel Overlay showcase (**Gameplay**, **Combat & Exploration**, and **Movement & World**).
- `game.camera.pose()` (including `proj_x`/`proj_y` when available), `roll()` / `set_roll(-180..180)`, `free_cam()` / `set_free_cam(enabled)`, `free_cam_speed()` / `set_free_cam_speed(1..200)`, `set_free_cam_pos(x, y, z)`, and `dof()` / `set_dof(options_or_nil)` wrap `ViewRenderer::WriteCameraPose` (`701`) and `ViewRenderer::ComposeCamera` (`1209`) for detached Free Cam movement (WASD + E/Space up + Q/Ctrl/C down, Shift fast, Alt slow, freezing player delta while active), horizon roll tilt, and live Depth of Field overrides. For Lua API 9 with Free Cam enabled, pass the saved `fwd_x, fwd_y, fwd_z` from `game.camera.pose()` as three additional arguments to restore direction. Supply all three finite numbers with a nonzero vector. Invalid directions return `nil, reason`. Subsequent movement follows camera input. Set roll separately. The three-argument call still restores just the position. See [Crimson Frame](cookbook/crimson_frame/README.md).
- `game.photo.availability().server_commands` reports whether the host setting is enabled. Older hosts omit the field. Check Changes approval and each setter result independently. Input capture ends on a load request, save load or return to the title screen. Start a new drag to request it again.
- `game.world.ground_height(x, z)`, `raycast([max_distance])`, `map_zoom()`, and `map_zoom_scale()` / `set_map_zoom_scale(0.2..4.0)` combine terrain surface queries (`5931`) with the live camera ray for crosshair teleports and hook `WorldMap::SetZoom` (`1141`).
- `game.appearance.parts()`, `set_part_visibility(key, mode)`, `clear_part_overrides()`, and `customization()` filter `Appearance::EvaluatePartVisibility` (`600`) strictly to the controlled player via `PartVisibilityContext::CharacterControl` (`603`), resolve `pa::IndexedStringA::sTable` (`51`) part names, and passively observe `CharacterCustomizationController::SetMeshPart` (`1098`) and `SetDecoration` (`800`). See [`appearance_studio`](examples/appearance_studio).
- `game.ui.observed_panels()`, `open_panel(panel_name)`, and `close_panel([panel_name])` observe `UiPanelManager::OpenNamedPanel` (`1501`) and queue allowlisted Quick Menu panels or close active panels (`UiCommandQueue::EnqueueNamedPanel` `6138`, or empty/omitted name to close the current panel on `lua_api: 8`) on `FieldTime::Tick` (`158`).

Loading a save or leaving the world cancels pending server requests and resets time scale, gameplay overrides and cached map markers. At `world_ready` the host restores persistent tweaks, then reapplies active [gameplay hooks](../../docs/guides/INTEROP.md). Register each hook once and check the returned handle or error. The host discards session tweaks for `camera_roll`, `free_cam`, `free_cam_speed`, `free_fly`, `map_zoom_scale` and `craft_cost_scale`. Resuming a paused script cannot bring those settings back from a previous world.

`game.photo.reset()` clears the shared photo overrides for all scripts. Reset and world exit both clear the list of scripts using them. Pausing or stopping the last user restores the defaults.

The host checks the structure of the whole `tweaks.json` pack before any writes. For example, a non-array `hooks` section or a non-object item row rejects the pack and leaves a running Studio preview intact. Unsupported individual values still produce warnings so the other fields can apply.

```lua
if type(game.stats) == 'table' and game.stats.add then
    local result, why = game.stats.add(0, 5000)
    if not result then bsx.log(why) end -- refusal reason when ServerCommands=0 or not world_ready
end
```

Declared ID failures still switch the script off during load. Vtable equality and readable pointers do not establish server-side identity, object lifetime, native thread-local storage or a safe request route.

The native fault boundary captures recoverable SEH faults (clock/apply phase, exception code, module+RVA, access type/address, thread ID) in a POD record inside the filter, poisons the script even through `pcall`, and closes its state after the protected callback returns. There is no rollback, stack-exhaustion recovery or interruption of stalled native code.

<a id="client-requests-not-exposed"></a>

### Equipment requests (Lua API 3)

Only a Lua API-3+ script with `changes: true` and current folder/static-file SHA-256 approval gets `game.request`. Native approval alone does not grant it. It stays absent in API 1/2, unapproved scripts and the interactive console. Reads and `game.stats.add`'s existing refusal are unchanged. A CDAL build without hooks refuses requests with `sender observer requires CDAL hooks`.

| Call | Inputs | Result |
|---|---|---|
| `game.request.equip(bucket, index, slot_tag)` | External bucket tag 0..65534 (not the bucket-array ordinal), signed-slot index 0..32767, explicit actor-relative tag 0..32767. No strings, fractions or automatic 0xFFFF tag. | `true` only for exactly one expected packet accepted by the native sender; otherwise `nil, reason`. |
| `game.request.unequip(slot_tag)` | Explicit tag 0..32767, currently occupied in the controlled actor's equipment. | Same queue result contract. Native fallback equipment can produce a different packet; that returns `nil, reason`. |

Declare the IDs in [equip_toggle/script.json](examples/equip_toggle/script.json) (the example also uses `Actor::Key` for cancellation). Both helpers need the world/manager/actor type and equipment IDs, their actor builder and `ClientRequest::SendPacket`. Equip also declares `ClientRequest::EquipPacketKind` (765), unequip declares `ClientRequest::UnequipPacketKind` (766), and item use declares `ClientRequest::UseItemPacketKind` (767). These stored values replace build-selected packet constants; update existing script manifests when upgrading the host. Equip additionally requires the inventory layout, holder/item/bucket lookup and native construct/copy/destroy IDs. Unequip requires storage, record-stride/tag and item-row/amount IDs. These are ordinary `needs_ids` declarations: unresolved IDs switch that script off at load; an undeclared helper ID returns a reason.

Each call rechecks approval, unload/fault state and the bound FRAME thread before accessing game pointers. Guarded reads check the current client actor, vtables, component owner links and bounded live item/slot data. Equip compares native holder/item lookup and ID 459's derived bucket with those inputs. It uses the game's constructor/deep copy/destructor for a temporary 0xC8 item prefix, appends the checked inventory-index scalar at +0xCA, and calls 280 with an explicit tag; it never shallow-copies owned game records. Unequip calls the inventory UI's actor wrapper (458), preserving ID 35's validation/fallback path. All native work is inside the poisoning exception boundary; cleanup finishes before returning to Lua.

The first validated approved request installs one process-lifetime `FunctionHook` on sender 335, owner `BSX.Lua`, priority zero. It forwards all seven arguments and the native result unchanged. Its idle path checks one thread-local token. Only the builder call has an active token; protected packet/result reads record copied scalars, and every normal/exception exit clears the token. Nested helpers refuse. Skipped, refused, unexpected, multiple or unreadable sends return a reason. **A failure after a send can be an uncertain outcome; never automatically retry it.** No packet is fabricated and no server receiver is called.

**True means queued, not applied.** Confirm through `EQUIP_APPLIED`/`UNEQUIP_APPLIED` plus the controlled actor, generation, tag and copied item state. Events can also originate from restoration or unrelated requests. The sender does not supply a universal completion token. See [equip_toggle](examples/equip_toggle) and [outfits](examples/outfits) for complete examples. Item use has the separate contract below.

### Item-use requests (Lua API 3)

`game.request.use_item(bucket, index)` requests one default use of an existing item in the controlled player's own inventory (amount `1`, native default action selector `0xFFFF`). Its external bucket tag is 0..65534 and index is 0..32767; both must be numbers representing integers. Exactly two arguments are required. This is a native request, not an item-row lookup, item grant, arbitrary amount, or stat mutation. Use it only for an item whose default action you intend to trigger; see [quick_potion](examples/quick_potion).

Declare [quick_potion's IDs](examples/quick_potion/script.json) and obtain the same manifest `changes: true`, folder and static-file SHA-256 approval as equipment. The helper is absent for API 1/2, unapproved scripts, native approval alone and the console. It shares the equipment permission, unload/fault, FRAME, exact-build, controlled-player/vtable/owner, guarded inventory and native holder/item/bucket checks. It rereads the selected row, amount and opaque item word before dispatch. ID 126 receives inventory coordinates; no owned item copy, fabricated packet or server call is needed. Native faults poison the script through the existing boundary.

The existing lazy sender-335 hook and same-thread token return `true` only for exactly one UseItem packet with queue status zero. Otherwise the result is `nil, reason`, including skipped/refused/wrong/multiple sends. A request may already have been sent when a failure is reported: do not automatically retry. Native wrapper zero is not queue evidence.

Lua API 3 also accepts `bsx.on('quick_slot_use_after', fn)`, requiring native BSX API 3 and event 22 availability. It needs no Changes permission. The callback gets copied `storage`, `index`, `use_parameter`, signed `result`, and exact decimal-string `amount` on FRAME through the normal bounded event queue. No actor, holder, native result pointer or auxiliary pointer reaches Lua. Reload/unload cancels pending delivery. **Event 22 confirms only a normal wrapper return, including failure; no mapped item-consumption completion event exists.** It has no player filter or request identity, so matching coordinates alone cannot attribute it to your request. Check later controlled-player inventory and the actual effect separately.

## Example scripts

Every example script, its default hotkey and what it shows is listed in [Example scripts](EXAMPLES.md). `lua-check` warns when a new script's hotkey clashes with one of them.

## Host options, status and hot reload

<a id="diagnostics-and-single-script-reload"></a>

### Diagnostics and reload

1. Run `python -m cdal_tools bsx-doctor "<bin64>"` from the SDK's `python`
   folder. It checks layout, INI syntax/known keys, manifest types/bounds and
   requested approval hashes, without executing Lua or loading a DLL. Unknown
   manifest keys name the nearest valid key and still leave the script off.
   Fix the first manifest error and run the command again. Third-party plugin
   keys and script `settings.ini` keys have no declared schema; the doctor checks
   their syntax, not their application-specific names or ranges.
2. Read the startup summary in `BSX/bsx.log` after the first Lua FRAME. A missing
   native approval leaves the script off; missing changes approval leaves it
   read-only if its other requirements pass. The summary and doctor print the
   exact `[Native]`/`[Native.SHA256]` or `[Changes]`/`[Changes.SHA256]` lines.
   Review the static files before copying these lines. Approval INI edits take
   effect only after restarting, because BSX keeps a startup INI snapshot.
   Players double-click `BSX/Approve BSX scripts.cmd` on Windows (without Python) or run `BSX/Approve_BSX_scripts.sh` on Linux/Proton (standalone Python 3 helper `bsx-approve.py`). Or run `python -m cdal_tools bsx-approve "<bin64>" <folder>` (or `--all`): it
   shows each script's name, author, tier, files and SHA-256, asks before each
   one, and writes the lines into `BSX/plugins/BSX.Lua.dll.ini`, keeping the
   file's other lines. `--yes` skips the question, for automated test runs.
3. To reload `hello` and its dependents, submit **`:reload hello`** through
   `BSX.Lua.Console/1` (for example, the overlay console when already enabled).
   Use the folder name, not the manifest display name. The existing bounded
   console queue copies the request; the bound FRAME thread processes it before
   queued script callbacks/timers. An unknown folder is refused. Manual reload
   also works with `HotReload=0`, cancels old work and skips `on_unload`, then
   rereads the manifest/files and rechecks both approvals. It grants no new
   permission. Both manual and automatic reloads follow [declared dependencies](../../docs/guides/INTEROP.md),
   including scripts that depend on `hello` through another script.
4. For an ordinary Lua error, the log includes the folder, manifest name,
   file/line, up to 12 traceback frames and the outcome. Each script retains an
   error count and bounded last error across reloads for this host lifetime;
   removing/replacing a folder slot starts a new counter. Load/runtime/budget
   errors disable that script until reload. A native fault still poisons/closes
   the script only after the protected boundary. When no intact Lua stack is
   available (including native faults and some allocation/load failures), the
   diagnostic explicitly says `main.lua:0 (location unavailable)` and traceback
   unavailable; 0 is not a source-line claim. Normal interactive Lua errors
   fail the chunk and leave the console on; budget/native failures leave it off.
5. `BSX.Lua` sets phase-qualified `cdal_set_crash_context` labels around both
   host phases (`BSX.Lua:host (<phase>)`) and script callbacks
   (`BSX.Lua:<folder> (<phase>)`), and reports both internal host features and
   per-script states (`<ScriptName>` / `script:<folder>`) via
   `cdal_report_feature`. Pausing a script (`:pause <folder>`) suppresses its
   native `cdal.rule` hooks without altering per-rule `enabled` flags, reverts its
   script-owned native HUD visibility and class overrides back to native state
   (and restores them on `:resume`), and excludes it from `bsx.bus.emit`
   subscriber delivery counts; host native calls, `require` module reads and WIC
   image decodes run under `Watchdog::HostPause`.

`BSX.Status/1` appends script rows (`file="scripts/<folder>"`); `status` contains
`errors=N; last error: ...` and `reason` contains the current state or approval
instructions. Both strings can truncate to the existing fixed field sizes; the
log keeps the longer bounded error. `BSX.Lua.Console/1.scripts` includes the same
counts/error text. The provider is `BSX.Lua.Status/1` in
[`bsx/status.h`](../include/bsx/status.h); the frozen existing service layouts and
`bsx.h` are unchanged.

Put host options in `BSX/plugins/BSX.Lua.dll.ini`, using the BSX per-plugin settings API:

```ini
[Lua]
TimeBudgetMs=50
MaxScriptMemoryMB=64
HotReload=1
SnapshotProvider=1
ServerCommands=0
DevMode=0
```

Valid ranges are 1-2,000 ms, 1-64 MiB, `0`/`1` (`HotReload`), `0`/`1` (`SnapshotProvider`, default `1`), `0`/`1` (`ServerCommands`), and `0`/`1` (`DevMode`). Invalid values use the defaults shown. `SnapshotProvider=1` (default on) installs a host-owned mid hook on `ClientActorManager::ActorListRead` and unlocks read-only `game.actors` (enumerating active actors across `ClientActorRegistry` type arrays and hash buckets, returning `kind`, `distance`, `yaw_deg`, `character_row`, `character_name`, `faction`), `game.position` (`yaw_deg`), `game.stats.read`, `game.in_cutscene`, enriched `game.player_state` (`character_row`, `character_name`, `faction`, `in_safe_zone`, `in_town`, `weather_mask`, `active_slot_key`, `active_slot_occurrence`), `game.world.raycast_segment` / `game.world.raycast_dir`, and `bsx.on('weapon_draw', fn)` on `WORLD_READY` (set `SnapshotProvider=0` to turn them off). `game.player_position()` also includes `yaw_deg` from the controlled actor's world rotation quaternion (`Transform::Compose`). `game.vfx` v2 (`lua_api: 7+`) exposes Safe-tier `available()` (`14` fields), `catalog(filter?, limit?)` (`1..2000` with `kind`), `sockets(actor?)`, and `active()` (`39` fields), plus Changes-tier `spawn(path_or_opts, opts?)` (`BsxVfxHandle`: `:id()`, `:alive()`, `:info()`, `:set_pos()`, `:set_transform()`, `:set_speed()`, `:pause()`, `:resume()`, `:restart()`, `:set_looping()`, `:stop()`) and `stop_all(fade_sec?)` for native engine `.effect` spawning, movement, live socket attachment, spawn-time beam/tether linking, and automatic script/world cleanup. Setting `ServerCommands=1` installs the host-owned `ServerRequest::ExecuteQueuedEvent` and `FieldTime::Tick` queues plus `FrameTimer::PrimaryScaleStore` (1602) and unlocks `game.stats.add`, `game.inventory.add`/`.remove`, `game.world.set_time`, `set_weather`/`reset_weather`, `teleport`, and `set_time_scale` for approved `changes` scripts on `WORLD_READY`. Setting `DevMode=1` sets `bsx.dev_mode = true` (on `lua_api: 4+`), raises `bsx.log` to 60 messages/s, shortens hot-reload debounce from 300 ms to 50 ms, and logs per-script load durations. These are BSX startup snapshots; restart the host process to change them. They are distinct from each script's `settings.ini`.

With hot reload enabled, `ReadDirectoryChangesW` watches `BSX/scripts/`. Notifications are consumed on FRAME and each changed folder waits for **300 ms without another observed change** (or **50 ms** when `DevMode=1`). Panel setters are unavailable during `on_unload()`. Keep local cleanup separate from UI refresh. At the next eligible FRAME the host calls optional `on_unload()` under the usual budget, unsubscribes that script, cancels waiting and deferred timers and copied events, closes the state, rereads the manifest/settings/packs, and runs a fresh state. Added, renamed and removed folders are handled too. A syntax/requirement/runtime error leaves the script off until another edit. `data/` changes and timestamp-only notifications for the script directory are ignored. An OS notification overflow triggers a debounced rescan. If the scripts root does not yet exist, it is discovered when it appears on a later FRAME.

```lua
function on_unload()
    bsx.fs.write("last-stop.txt", "reloading")
end
```

Do not register callbacks or timers during `on_unload`; those operations are refused. Cleanup still happens if it fails or times out. On ordinary runtime failure the host closes the state without invoking more script code. Subscriptions use a distinct callback per script because BSX unsubscribe matches the callback function, not the user pointer. The host's own FRAME subscription remains to detect future scripts. Generation checks prevent work from an old state entering its replacement.

BSX `set_status` receives an aggregate summary, including the first off script/reason and on/off counts. Every script failure is logged with its folder name. Native plugins can get the process-lifetime, read-only `BSX.Lua/1` service described in [lua_service.h](../include/bsx/lua_service.h). Its thread-safe `status(out, capacity)` returns required UTF-8 bytes including NUL, supports `NULL, 0`, and terminates truncated output. It exposes neither Lua states nor script execution. Script-to-script messaging uses `bsx.bus` on `lua_api: 4+` (no arbitrary cross-script Lua state access is exposed), and native C/C++ plugins or `.asi` mods can bridge to `bsx.bus` thread-safely via `"BSX.Lua.Bus/1"` (`bsx_lua_bus_service_v1` in [lua_service.h](../include/bsx/lua_service.h)).

### Native VFX v2, 3D raycast, and safety omissions (Lua API 7+)

- **`game.vfx` v2 (`lua_api: 7+`, Experimental Test)**: `game.vfx` v2 (and the accompanying `spellcraft_enchants` cookbook mod) is an **Experimental Test** feature. While the core primitives (equipped `MeshSet` part discovery, `part:@MainWeapon` aliases, 3D socket gizmo transforms, and `EffectParameterMap::ApplyOverrides` spawning) are in place and promising, multiple things do not work as intended yet (alignment/rotation edge cases across weapons, sheathed/drawn state transitions, and live parameter/effect behavior). `game.vfx.available()` returns `14` fields (`available`, `can_spawn`, `can_transform`, `can_stop`, `can_catalog`, `can_sockets`, `can_playback`, `can_restart`, `can_looping`, `can_tether`, `can_set_target`, `can_gpu_sync`, `can_params`, `reason`). Safe-tier `game.vfx.socket_transform(socket_name?, actor?)` reads live socket/root world transforms (`{ valid, matched, x, y, z, qx, qy, qz, qw, sx, sy, sz }`) via `SceneObject::GetSocketWorldTransform` / `GetWorldTransform` on the `FRAME` thread. `game.vfx.sockets(actor?)` also lists equipped `MeshSet` weapon/armor part nodes as `part:<PartName>` plus live weapon aliases `part:@MainWeapon`, `part:@SubWeapon`, and `part:@RangedWeapon` (preferring primary melee weapons over daggers on ties and auto-rebound on weapon swap), which `socket_transform` and `spawn` (`socket` / `bone`) accept as `part:<name>` or `part:<name>/<SubSocket>`. `game.vfx.spawn(path_or_opts, opts?)` accepts vector `pos`, `offset`, `rot` (Euler degrees), `quat` (precedence over `rot`), scalar or per-axis table `scale`, `socket` (alias for `bone`, <= 256 bytes, NUL-free), spawn-time beam/tether `target_actor` / `target_bone` (via ID `5433`), `speed` (`0..100`), `looping`, `paused`, and native spawn-time style overrides via `EffectParameterMap::ApplyOverrides` (ID `695`): `color`, `emissive`, `glow` (`0..25`), `opacity` (`0..5`), `spawn_count` (`1..1000`), `particle_scale` (`0.05..10`), and `lifetime` (`0.05..120`). `vfx_handle:info()` and `game.vfx.active()` return `39` fields (including `world_valid`, world/local `x/y/z`/`local_*`, `qx..qw`, `parent_valid`/`parent_*` socket frame, `age`, `duration`, `rate`, `looping`, `paused`, `emitter_count`, `gpu_emitter_count`, `target_actor`, and `target_bone`). `vfx_handle` adds `:set_speed(rate)`, `:pause()`, `:resume()`, `:restart()`, and `:set_looping(enabled)` (`Changes` approval; does not require `[Lua] ServerCommands=1`).
  - The [VFX examples](EXAMPLES.md) for playback, beam tethers, socket layers, raycast projectiles and both Spellcraft scripts show a read-only message when Changes approval is missing or out of date. Approve the script and reload it before spawning effects.
- **3D raycast & `weapon_draw` (`Safe, Lua API 7+`)**: `game.world.raycast_segment(x1, y1, z1, x2, y2, z2[, layer])` and `game.world.raycast_dir(ox, oy, oz, dx, dy, dz, max_dist[, layer])` query `PhysicsQuery::CollectHitsByMode` (ID `5916`, `FRAME`-only when `world_ready`, `seg_len > 1e-4` clamped at `1000.0` m, `max_dist` in `(1e-4, 1000.0]`, optional `layer` `0..511` where `0` uses `0x55`) and return `10`-field `BsxRaycastSegmentResult` (`{ hit, x, y, z, nx, ny, nz, distance, fraction, actor_key }` validated via IDs `304`/`305`). `bsx.on("weapon_draw", fn)` delivers `{ drawn: boolean }` via `CommonEquipSlotActorComponent::IsWeaponOut` (ID `3245`) on `FRAME` and auto-subscribes `[Lua] SnapshotProvider=1`.
- **Definition & inventory layout compatibility**: BSX Lua supports both legacy (`CachedRows`) and row-entry (`DefinitionTable::RowEntries` + `DefinitionEntry::Row`, with `DefinitionEntry::InternalName` `6137` resolved automatically when `457` is listed in `needs_ids`) definition tables, shifted dye/palette rows, and table/bucket fallbacks across game updates.
- **Intentional omissions (`lua_api: 7+`)**:
  - **Post-spawn `vfx_handle:set_target` (`EffectComponent::SetTargetRef`)**: omitted (`can_set_target = false`; use spawn-time `target_actor`/`target_bone` instead).
  - **Pure-GPU clock control / hybrid GPU sync (`can_gpu_sync = false`)**: `:set_speed`, `:pause`, `:resume`, `:set_looping`, and spawn-time `speed != 1.0` / `paused` / `looping` overrides fail closed on pure-GPU `.system.effect`s.
  - **Combat overhaul, buffs, regen, UI/WorldMap state, Wwise sound catalog & reactive events (`lua_api: 8`)**: adds `game.combat` (`damage_dealt_scale`, `damage_taken_scale`, `attack_speed_scale`, `move_speed_scale`, `action_speed_scale`, `hitstop`, `knockback_scale`, `life_steal`, `groggy_scale`, `set_stat_bonus`, `clear_stat_bonuses`, `stat_bonuses`), `game.stats.find_by_name`, `game.buffs.{has,apply,remove,clear}` (+ `uid` in `active()`), `game.actors.{is_groggy,add_groggy,apply_impulse,stat}`, `game.gameplay.{hp_regen_scale,stamina_regen_scale,mp_regen_scale,no_fall_damage}`, `game.world.{day_speed,fast_travel_anywhere}`, `game.render.resolution_scale`, `game.ui.state()` (Safe-tier World Map / Main Menu / active-menu scale observer alongside optional API-8 `player_state()` UI flags), `game.audio.{available,event_id,observed_objects,catalog,observed_events,post,stop,set_rtpc,set_state,set_switch}` (Wwise SDK exports + `AudioEvent::sDefinitionRegistry` catalog), omitted/`""` `game.ui.close_panel()`, `tweaks.json` `schema_version` `5`, expanded `bsx.hotkey` support (`grave`/`minus`/`equal`/brackets/`backslash`/`semicolon`/`apostrophe`/`comma`/`period`/`slash`, `mouse3`/`mouse4`/`mouse5`, and `pad_*`), and 9 reactive/passive events (`attack_hit`, `kill`, `just_action`, `groggy_changed`, `buff_applied`, `buff_removed`, plus Safe-tier `interaction_request`, `interaction_received`, and `interaction_result` with `tick_ms` correlation timestamps) (see [combat_overhaul_kit](examples/combat_overhaul_kit/main.lua)).
  - **Camera rig, gamepad right-stick feel, native HUD control & blood/physics controls (`lua_api: 9`)**:
    - **TPS camera rig & gamepad feel (`"camera"`, `"changes": true`)**: `game.camera.{distance_scale,set_distance_scale,offset,set_offset,turn_speed,set_turn_speed,sway_scale,set_sway_scale,pitch_zoom,set_pitch_zoom,camera_shake,set_camera_shake,rig,set_rig,reset_rig}` (`distance_scale` `0.25..4.0`, XYZ shoulder/height/pivot offsets `-5..5`, `yaw`/`pitch` turn speed `0.1..10.0`, sway `0.0..5.0`) and `game.input.{gamepad_camera,set_gamepad_camera,reset_gamepad_camera}` (`sensitivity_x`/`sensitivity_y` `0.1..10.0`, `inner_deadzone` `0.0..0.9`, `outer_deadzone` `0.0..0.5`, response `curve` `0.2..4.0`, `invert_y`, `aim_assist_strength` `0.0..2.0`). The [camera_gamepad_studio](examples/camera_gamepad_studio/main.lua) self-test restores the previous settings and checks both readbacks. A failed restore gets one retry, then the panel reports the mismatch and shows available live values. See also [zero_code_camera_pack](examples/zero_code_camera_pack/tweaks.json).
    - **Native HUD control (`"hud"`, `"changes": true`)**: `game.ui.{letterbox,set_letterbox,hud_elements,hud_element,set_hud_element,add_class,remove_class,set_float_property,clear_hud_overrides}` discover live HUD controls, toggle letterbox bars and `letterbox_scale` (`0..2`), toggle named HUD elements visible/hidden, and queue CSS-class/float-property overrides onto the UI thread (`GetMenuTimeScale` `323`). Pausing (`:pause`, `:pause-all`, or Overlay toggle/All Off) or unloading a HUD script immediately reconciles and restores its hidden HUD elements and class overrides to native state (`set_float_property` has no native getter and remains one-shot). See [adaptive_hud_demo](examples/adaptive_hud_demo/main.lua) and [zero_code_hud_pack](examples/zero_code_hud_pack/tweaks.json).
    - **API 9 gameplay approval** - Enable Gameplay Changes (`[Lua] ServerCommands=1`) for blood, physics and world mutations. Check the return of each settings batch. Invalid input can reject the whole batch, while a runtime failure can leave other fields applied. See [Havok controls](examples/havok_physics_ragdoll_blood/README.md#how-the-controls-interact) for effect timers, filter limitations and combat overrides.
    - **Spawn ownership** - Each script load has its own actor and prop lists. Despawn accepts a tracked actor key or summon ID from that list. Clear returns the number tracked when queued and covers earlier pending spawns by the same owner. Pausing requests prop cleanup and keeps actors. Unloading or reloading requests cleanup of both. A full command queue still accepts these clears. A passive actor's setting ends when its record is removed, even if the actor already vanished or the game reused its ID. Check fresh world state after a queued action, including a teleport.
    - **Blood, decals, destruction, gravity, NPC collision & ragdoll controls (`"blood"` / `"physics"`, `"changes": true`)**: `game.blood.{settings,set_settings,configure,set_pool_lifetime_scale,set_max_body_decals,get_droplet_count_scale,set_droplet_count_scale,get_spray_velocity_scale,set_spray_velocity_scale,get_gravity_scale,set_gravity_scale,get_sim_speed_scale,set_sim_speed_scale,get_opacity_scale,set_opacity_scale,get_decal_all_surfaces,set_decal_all_surfaces,get_wetness_duration_scale,set_wetness_duration_scale,get_crisp_blood_decals,set_crisp_blood_decals,get_blood_tint_r,set_blood_tint_r,get_blood_tint_g,set_blood_tint_g,get_blood_tint_b,set_blood_tint_b,get_body_wet_gloss,set_body_wet_gloss,get_body_stain_opacity,set_body_stain_opacity,get_body_slope_sharpness,set_body_slope_sharpness,get_body_blood_scale,set_body_blood_scale,get_unlimited_blood_pools,set_unlimited_blood_pools,get_multi_hit_blood_count,set_multi_hit_blood_count,get_weapon_blood_lifetime_scale,set_weapon_blood_lifetime_scale,get_weapon_blood_opacity_scale,set_weapon_blood_opacity_scale,get_player_attacker_spatter,set_player_attacker_spatter,get_player_spatter_intensity,set_player_spatter_intensity,get_player_blood_duration_sec,set_player_blood_duration_sec,get_spawn_hit_blood_pools,set_spawn_hit_blood_pools,get_corpse_bleed_pools,set_corpse_bleed_pools,get_arterial_spray_bursts,set_arterial_spray_bursts,get_bloody_footprints,set_bloody_footprints,get_max_spawned_blood_pools,set_max_spawned_blood_pools,get_spawned_blood_scale,set_spawned_blood_scale,clear_spawned_blood,clean_player_blood,status,reset}` tunes character body blood decal lifetime (`0.05..100.0`), fade speed (`0.05..20.0`), independent body wetness duration (`wetness_duration_scale` `0.05..100.0`), body decal box scale (`body_blood_scale` `0.25..3.0`), max body decals (`6..32`, default `6`, auto-raised to `24` while body tuning is active via `692`/`693`/`694`), multi-hit body stamp cap (`multi_hit_blood_count` `1..5` via `6281`), body GPU instance tint/wetness/opacity/slope sharpness (`blood_tint_r/g/b`, `body_wet_gloss`, `body_stain_opacity`, `body_slope_sharpness`, counter `body_blood_instances_tuned` via `SkinnedDecalManager::BuildInstanceData` `6275` gated on bit `0x80` with 2.5 s streaming pop-in dirty refresh `popin_refreshes`), `player_only`/`npc_only` filters, unlimited blood pool eviction bypass (`unlimited_blood_pools` via `EffectLimitManager::Register` `6279`, counter `pool_evictions_blocked`), weapon blade blood duration and opacity (`weapon_blood_lifetime_scale` `0.5..10.0`, `weapon_blood_opacity_scale` `0.5..3.0`), Kliff attacker blood spatter (`player_attacker_spatter`, `player_spatter_intensity` `0.2..3.0`, `player_blood_duration_sec` `15..300`, `clean_player_blood()`, counter `player_spatters_applied` via `ClientEffectActorComponent::AddSkinnedDecal` `6280` + `1173`/`2761`), dedicated `BloodVfxPool` native spawning (`spawn_hit_blood_pools`, `corpse_bleed_pools`, `arterial_spray_bursts`, `bloody_footprints`, `max_spawned_blood_pools` `32..256`, `spawned_blood_scale` `0.15..2.5`, `clear_spawned_blood()`, counters `spawned_blood_active`/`spawned_blood_total` via `5433`/`3386`/`5981`/`5916`), ground blood pool scale (`0.05..10.0`) and lifetime (`0.1..30.0`), splatter scale (`0.05..10.0`) and lifetime (`0.05..100.0`), droplet count (`droplet_count_scale` `0.05..20.0`), spray velocity (`0.0..20.0`), blood gravity (`-5.0..10.0`), simulation speed (`0.05..10.0`), opacity (`0.0..10.0`), VRS crispness (`crisp_blood_decals`), ground blood RGB tint (`695` + `clone+0x348`), and surface projection mask (`decal_all_surfaces` `+0x324 |= 0x02F` with clamped `[0.18m, 0.28m]` Y depth, native slope blend preserved, and cull clear `+0x61 &= ~0x20`) via `EffectComponent::ApplySpawnParameters` (`6180`) and `EffectEmitterInstance::Init` (`6181`), with `status()` returning live hook diagnostics (`hooks_ready`, `body_decals_created`, `blood_effects_matched`, `ground_decals_matched`, `decal_emitters_extended`, `active_decals_observed`, `body_blood_instances_tuned`, `spawned_blood_active`, `spawned_blood_total`, `player_spatters_applied`, `pool_evictions_blocked`, `popin_refreshes`); `wash_off_enabled = true` fails closed until actor swim-water state carries a verified writable ID. `game.physics.{destruction,set_destruction,reset_destruction,npc_collision,set_npc_collision,ragdoll_state,trigger_ragdoll,trigger_fall,ragdoll_tuning,set_ragdoll_tuning,reset_ragdoll_tuning,get_ragdoll_never_freeze,set_ragdoll_never_freeze,get_ragdoll_unclamp_speed,set_ragdoll_unclamp_speed,get_ragdoll_death_launch_scale,set_ragdoll_death_launch_scale,get_ragdoll_gravity_factor,set_ragdoll_gravity_factor,get_ragdoll_linear_damping,set_ragdoll_linear_damping,get_ragdoll_angular_damping,set_ragdoll_angular_damping,apply_ragdoll_impulse,blast_ragdolls,get_destruction_fragility,set_destruction_fragility,get_destruction_easy_shatter,set_destruction_easy_shatter,get_destruction_contact_break_scale,set_destruction_contact_break_scale,get_destruction_debris_scatter_scale,set_destruction_debris_scatter_scale,get_destruction_debris_gravity_factor,set_destruction_debris_gravity_factor,get_destruction_debris_linear_damping,set_destruction_debris_linear_damping,get_destruction_debris_angular_damping,set_destruction_debris_angular_damping,get_destruction_debris_mass,set_destruction_debris_mass,get_destruction_unlock_disabled,set_destruction_unlock_disabled,wake_area,get_world_gravity_scale,set_world_gravity_scale,reset}` tunes persistent destruction / full-physics debris (`9F30FC2D`/`BD547646` stand-in optimization toggles) / non-tree debris lifetime (keeping tree-felling lifecycle timers untouched so felled trunks stay choppable for wood gathering, and clamping gimmick hit-count boosts in `6232` to `GimmickInfo`'s exact required count) / piece cap (`100..10,000,000`) / fade / distance scale, breakable fragility (`fragility` `0..10` and `easy_shatter` via `AttackImpulse::GetRequiredBreakLevel` `6200` and `AttackImpulse::IsLevelBreakable` `3280`), disabled-destructible unlocking (`unlock_disabled_destructibles` `0`/`"off"`, `1`/`"safe_world_props"`, `2`/`"all_fractured_sandbox"`, counter `disabled_destructibles_unlocked`, verifying loaded fracture geometry via `6273`/`6274`, preserving cutscene locks and `forceUnbreak`, filtering quest/boss/mechanism gimmicks in Mode 1 via `1900`/`6271`/`6272`, and null-guarding `TriggerBreak` `6226`), contact-impulse breaking sensitivity (`contact_break_scale` `0.05..20.0` via `Destruction::ContactImpulseBreaking_ThresholdCheck` `6227`), debris launch scatter velocity (`debris_scatter_scale` `0.0..10.0` via `Destruction::TriggerBreak` `6226`), per-debris Havok body gravity factor, linear/angular damping, and mass override (`debris_gravity_factor`, `debris_linear_damping`, `debris_angular_damping`, `debris_mass` in kg or `-1.0` for native, `debris_bodies_tuned` via `Destruction::RegisterDebrisBody` `6228`, plus `wake_area([radius])` / `wake_area(x, y, z[, radius])` via Havok `activateBodiesInAabb`), live Havok world gravity (`world_gravity_scale` `0.0..5.0` via `PhysicsWorld::Instance` `6198` and `PhysicsWorld::Manager` `6199`), toggles client NPC crowd collision, and tunes ragdoll physics (`impulse_scale`, `horizontal_scale`, `upward_lift`, `velocity_scale`, `transition_scale`, `corpse_lifetime_sec` via `6155`/`6225`, `max_dead_bodies` via `6156` plus dead-body exclusion protection on `6152`/`6153`, `instant_free_fall` via `6183`/`6184` to bypass baked death pose and transition blend, `motor_stiffness` `0.0..1.0` via `6188`/`6189`, `never_freeze` via `6190`-`6194`, `unclamp_speed` via `6190`/`6195`/`6196`, death hit-direction launch scaling via `6197` alongside `6186`/`6187`/`6146`, per-ragdoll Havok `gravity_factor` / `linear_damping` / `angular_damping`, and `apply_ragdoll_impulse` / `blast_ragdolls` queued on `5873` using `6198`/`6199`, plus default-off realistic death/flinch/trip options: `frame0_death_ragdoll` via `6201`/`6197`, `no_kill_animations` with initial angular spin zeroing (`6198`/`6199` `vt+0x0B0`) and dead-target reaction masking, `reduce_hit_reactions` (`0`/`"off"`, `1`/`"reduce_pushback"`, `2`/`"suppress_all"`, `hit_reactions_reduced`) via `381`, `bypass_fatal_bleedout` via `385`/`6207`, `suppress_kill_slowmo` and `suppress_finisher_camera` via `6202`–`6204`/`334`, `hit_flinch_*` via `381`/`6208`/`6209`, and automatic `heavy_hit_*` / `sprint_bump_*` living trips). `trigger_ragdoll(preset?, actor_key?, duration_sec?)` accepts built-in names (`"keyframed"`, `"dynamic"` default, `"pulse"`, `"spring"`, `"die"`, `"freezing"`, `"off"`), `0..6`, `7..16` `PARagdollState` values, enum state names (`"upper_additive_pulse"`, `"upper_body_spring"`, `"lower_body_spring"`, `"limbs_spring"`, and hold states), or `ragdollpresets.xml` names (`6208`/`6209`), optional `actor_key` (`nil`/`0` = player), and optional `duration_sec` (`0..600`, `nil`/`<= 0` = persistent until `"off"`), queued on `RagdollController::Tick` (`5873`) using `Ragdoll::GetDefaultPresetName` (`6182`) with `Ragdoll::EnablePenetrationCheck` (`6185`) bypassed across the transition. `trigger_fall([actor_key [, options]])` triggers native living `CommonFalling` / `CommonCliffFall` tumbles and AI stand-up recovery through `ServerTransformSyncActorComponent::ProcessFall` (`6211`) / `RequestFall` (`6210`, `6212`). Engine limit: manual `trigger_ragdoll` keeps the movement capsule upright on standing actors (`trigger_fall` drops the full character into physics tumble and stand-up). Also adds `tweaks.json` `schema_version` `6` (`blood.{pool_lifetime_scale,max_body_decals,droplet_count_scale,spray_velocity_scale,gravity_scale,sim_speed_scale,opacity_scale,decal_all_surfaces,wetness_duration_scale,crisp_blood_decals,blood_tint_r,blood_tint_g,blood_tint_b,body_wet_gloss,body_stain_opacity,body_slope_sharpness,body_blood_scale,unlimited_blood_pools,multi_hit_blood_count,weapon_blood_lifetime_scale,weapon_blood_opacity_scale,player_attacker_spatter,player_spatter_intensity,player_blood_duration_sec,spawn_hit_blood_pools,corpse_bleed_pools,arterial_spray_bursts,bloody_footprints,max_spawned_blood_pools,spawned_blood_scale}`, `physics.{destruction_fragility,destruction_easy_shatter,destruction_contact_break_scale,destruction_debris_scatter_scale,destruction_unlock_disabled,unlock_disabled_destructibles,world_gravity_scale,ragdoll_instant_free_fall,ragdoll_motor_stiffness,ragdoll_never_freeze,ragdoll_unclamp_speed,ragdoll_death_launch_scale,ragdoll_gravity_factor,ragdoll_linear_damping,ragdoll_angular_damping}` and nested `physics.ragdoll`) and 6 composable hook channels (`on_camera_distance`, `on_camera_turn_speed`, `on_gamepad_sensitivity`, `on_blood_decal_lifetime`, `on_blood_splatter_scale`, `on_destruction_lifetime`). See [havok_physics_ragdoll_blood](examples/havok_physics_ragdoll_blood/main.lua) and [zero_code_blood_physics_pack](examples/zero_code_blood_physics_pack/tweaks.json).
    - **Test-arena actor spawner & pacification (`"world"` / `"server_commands"`, `"changes": true`, `lua_api: 9`)**: `game.world.spawn_actor(character_key[, options])`, `game.world.despawn_actor(actor_key)`, `game.world.clear_spawned_actors()`, `game.world.spawned_actors()`, `game.world.set_actor_pacified(actor_key, enabled)`, `game.world.pacify_enemies()`, and `game.world.set_pacify_enemies(enabled)` spawn passive (`mode = "passive"`), hostile (`"enemy"`), or allied (`"friendly"`) actors near the player (`SpawnActorFromServerEvent` `5825`, `ServerActor::Logout` `6214`, `6215`-`6221`) and suppress AI detection/targeting (`721`, `1044`, `1069`). Pause and unload release explicit pacification requests. Actors spawned in passive mode stay passive across pause. Mutators require `[Lua] ServerCommands=1`.
    - **Destructible prop & structure spawner (`"world"` / `"server_commands"`, `"changes": true`, `lua_api: 9`)**: `game.world.spawn_prop(prefab_path_or_gimmick_key[, options])`, `game.world.despawn_prop(actor_key)`, `game.world.clear_spawned_props()`, `game.world.spawned_props()`, and `game.world.list_destructible_props([filter[, limit]])` spawn and track up to 128 breakable gimmick props via `CreateServerActorDesc_InstantGimmick` (`1159`, `6268`-`6272`, `1900`, `6214`, `6229`-`6230`) and clean up automatically on script unload. Mutators require `[Lua] ServerCommands=1`.

## Editor completion

VS Code (or any editor with the Lua language server) can suggest every BSX function, its arguments, event payload fields and CDAL ID names as you type, and underline a misspelt one.

1. Install the **Lua** extension (by sumneko) in VS Code.
2. Open your script folder as the workspace.
3. Create `.luarc.json` in that folder (or merge these lines into the one you have). Replace `C:/path/to/CDAL` with the folder that holds your copy of CDAL or of the SDK:

   ```json
   {
     "runtime.version": "LuaJIT",
     "workspace.library": [
       "C:/path/to/CDAL/bsx/lua/types/bsx.lua",
       "C:/path/to/CDAL/bsx/lua/ids.lua"
     ]
   }
   ```

4. Reopen `main.lua`. Typing `bsx.` or `cdal.rule(` now shows the choices and what each one does.

[types/bsx.lua](types/bsx.lua) describes all API versions and tiers together; each description says which one it needs, so a suggestion does not mean your script may use it. LuaLS may also suggest standard LuaJIT functions the sandbox does not expose (see [Sandbox policy](#sandbox-policy-and-resource-limits)). Neither file is loaded at run time: do not `require` them or ship them.

From the repository root run `python -B bsx/lua/generate_ids.py`. It regenerates [ids.lua](ids.lua) from `docs/reference/ids.json`, omits retired entries, and contains names plus the `CdalIdName` completion annotation. `--catalog` and `--output` select explicit paths. Point the editor at this file; do not `require` or ship it as a runtime dependency. The older `cdal compile` numeric ID table is unrelated to this editor file.

## Sandbox policy and resource limits

Safe and changes globals are explicitly whitelisted. In those tiers the host never opens `io`, `package`, `debug` or `ffi`, and it initializes JIT internally without exposing `jit`. LuaJIT itself loads its FFI module internally when a script uses a 64-bit literal such as `1LL`; safe/changes scripts cannot reach that module. Those tiers have no file loader other than the folder-only `require` above, no `module`, `print`, `newproxy`, `getfenv`, `setfenv`, `collectgarbage`, `gcinfo`, `string.dump`, raw write or arbitrary native-call API. Safe scripts have only the numeric addresses and checked reads above. Approved changes scripts additionally get the typed requests, policies, and (when `[Lua] ServerCommands=1`) host-queued commands described in [Changing the game](#changing-the-game). The separately approved [native tier](#native-tier) is outside this sandbox promise. `os` contains only `clock()` and argument-free `time()`. Basic Lua operations, `math` and `bit` remain available. `coroutine` has `create`, `resume`, `wrap`, `yield`, `status`, `running` and `isyieldable`. Each nested `resume` or `wrap` call uses native stack, so at most 64 can be nested in one script. Deeper nesting fails with `coroutine nesting limit` instead of overflowing the game's stack. Coroutines resumed one after another don't count against the limit.

`load` and `loadstring` take source text and an optional chunk name only (and raise an error in scripts holding changes or native approval, see [Changing the game](#changing-the-game)), always use `luaL_loadbufferx(..., "t")`, and reject reader functions, bytecode and mode/environment arguments. Loaded functions retain the safe globals. String method syntax uses the same restricted string table.

`string` contains `len`, bounded `byte`, `char`, `rep`, `sub`, `lower`, `upper`, `reverse`, `find`, `match`, `gmatch` and `gsub` with Lua patterns, and checked `format`. Linear inputs/outputs are capped at 64 KiB; `find` has a 4 KiB input cap and `byte`/`char` produce at most 1,024 values/bytes. `format` accepts a format of up to 4 KiB with the directives `d i o u x X c s q f F e E g G a A %`, width and precision of at most two digits, and only strings or numbers for `%s` and `%q` (no `__tostring`); its worst-case output must fit in 64 KiB. Patterns run in C, where the time limit can't stop them, so each pattern call is bounded instead: the subject is at most 4 KiB, the pattern at most 256 bytes, and a pattern with q repeated items (`*`, `+`, `-`, `?`, and back-references `%1` to `%9`) is refused with `pattern too slow for this subject` when (subject length + 1)^(q+1) is over 16,785,409 (4097 squared). One or no repeat works on any 4 KiB string; two work up to 255 bytes, three up to 63. `gsub`'s result must fit in 64 KiB, and its replacement is a string, number, table or function. `find` with `plain=true` has no pattern limit. `table` contains bounded `concat`, `insert`, `remove` and `sort`, with at most 4,096 elements for those operations and 64 KiB for concatenation. A `sort` comparator is Lua code, so the time limit covers it. `unpack` returns at most 1,024 results. Allocations from ordinary Lua operators also count toward the memory cap.

`pcall` remains available. The host's two-argument `xpcall` invokes its error handler **after unwinding**, in a separate protected call, and skips it once a resource limit fires. It does not preserve the original error stack. Upstream `xpcall` could otherwise run an endless handler while timeout-hook execution suppresses further hooks.

Each state has a 64 MiB custom-allocator cap. Allocation failure, any uncaught error, or a callback over the default **50 ms** switches that script off immediately and closes its state, callbacks and timers. Other scripts continue. This is stricter than the later plan's repeated-error/slow-callback grace periods. Startup has the same budget. Library initialization, source loading, event-table construction and callback execution are inside protected Lua calls.

JIT stays enabled for safe/changes scripts; native scripts use the interpreter as explained above. A watchdog arms a count-1 hook at the deadline; CHECKHOOK makes compiled traces leave for the interpreter. The hook stays active until control returns to the host. Watchdog/state lifetime is synchronized, and the watchdog makes no other Lua calls. JIT machine-code allocation is outside the Lua allocator and separately capped at 1 MiB per state (`maxmcode=1024`, `maxtrace=256`). Native stacks, host buffers and engine overhead are outside the 64 MiB number.

Paths reject absolute/UNC/device paths, `.`/`..` components, ADS colons, empty components, trailing dots/spaces, and reserved device names including extensions. Components permit only ASCII letters, digits, spaces, underscore, hyphen and dot, with 80 bytes per component, 240 per relative path and depth 8. Each operation opens without following reparse points, checks handles, rejects hard links, and holds ancestor directories without write/delete sharing until it finishes. This also covers creating `data/` and consuming a compiled pack. Handles are released between operations so editors can rename/remove script folders. Quota walks reject links, unsafe entries and more than 1,024 entries. A root with a reparse point anywhere in its ancestry is refused. Under Wine/Proton only, Wine's drive root and Linux host mount points (`IO_REPARSE_TAG_MOUNT_POINT` reported on the opened handle) are accepted as strict ancestors above the sandbox root; the sandbox root itself, every entry below it, and Unix directory symlinks keep the strict reparse-point and hard-link checks, and native Windows behavior is unchanged.

## Limits and extension points

`game.actors` and `game.position` remain off when `[Lua] SnapshotProvider=0` (on by default via the host-owned snapshot provider), and `game.world.teleport` requires both `"changes": true` and `[Lua] ServerCommands=1`. Only separately approved native scripts get raw writes, calls, and FFI.

This is an in-process defensive sandbox, **not an OS security boundary or a certification for hostile scripts**. The following are not proven sealed:

- LuaJIT/VM/JIT implementation defects and arbitrary native DLLs already in the process. Separately approved native scripts have unrestricted FFI access and are outside the safe-tier promise. Typed change approval does not enable them.
- Hard wall-clock interruption of native C calls, parsing, garbage collection, filesystem I/O or stalled storage. Caps and removed functions reduce that work; a Lua hook cannot safely preempt it.
- External processes concurrently changing metadata, hard links, volumes or contents. Handle checks and pinned directories address ordinary redirection, but there is no completed adversarial race/fault-injection audit. Quota scans are not transactions with other processes.
- Aggregate CPU/RSS pressure across callbacks or states, native stack exhaustion other than nested coroutines (capped above) and total game-frame latency. Per-call and allocator caps do not bound the whole process.

The DLL retains its host/service for process lifetime and performs no joining/Lua teardown in DLL detach. Individual scripts stop and reload cleanly through BSX API 2 unsubscribe. Native pack resolution/scanning runs outside the Lua callback budget and can add startup/reload latency.

## Overlay console service

The optional [BSX Overlay](../overlay/README.md) adds the status UI, dedicated
console, corner notifications, and retained script panels. The existing `BSX.Lua/1` summary service is
unchanged. `BSX.Lua.UI/5` (alongside `BSX.Lua.UI/1`–`BSX.Lua.UI/4` for older clients) in [lua_service.h](../include/bsx/lua_service.h) raises retained `lua_api: 4+` `bsx.ui.panel` caps to 64 panels / 128 widgets and adds per-panel `set_theme`, searchable categorized `listbox`, `set_next_width`, and `push_color`/`pop_color` alongside `begin_child`/`end_child`, `begin_table`/`table_row`/`table_cell`/`end_table`, `tree`/`end_tree`, `drag_float`, `colored_text`, `multiline`, `tooltip`, `color`, `begin_tab_bar`/`tab`/`end_tab`/`end_tab_bar`, and `panel:hotkey(label, current_key[, callback])` via `BSX_LUA_UI_HOTKEY`, queueing UI interactions onto the bound `FRAME` thread. `BSX.Lua.Draw/4` (`Draw/1`–`Draw/3` kept; double-buffered per `FRAME` for tear-free Present) raises foreground primitives to 4096 and adds `triangle`, `image` (paired with `BSX.Lua.Textures/1` decoding up to 512x512 RGBA8 images), `measure_text`, `world_line`, `world_circle`, `world_sphere`, font families (`default`, `sans`, `bold`, `impact`, `serif`, `mono`, `condensed`, `black`, `fantasy`, `cinematic`, `gothic`, `tactical`, `display`, `medieval`, `wide`, `clean`, `custom`), and native `shadow`/`outline`/`heavy` styles atop `font_scale` (`[0.5, 4.0]`); `"BSX.Lua.Approval/2"` (`Approval/1` kept) and `"BSX.Lua.Conflicts/1"` expose script approval and hook-override inspection; `game.buffs.active(actor_key?)` also accepts an optional target actor key, and `snapshot_provider` captures up to `256` nearest actors. `bsx.audio` (`play`, `stop_all`, `master_volume`, `set_master_volume`), `bsx.tween` (`to`, `cancel_all`), `gamepad` events, and `:stop()`/`:cancel()` handle aliases run on the bound `FRAME` thread; Safe-tier `lua_api: 7+` scripts (outside the console) also expose `bsx.every(ms, fn)` repeating timers, `bsx.system` (`info` for viewport/FPS/1% low/focus/Hz, `copy_text` / `paste_text` for clipboard), and `bsx.memory` (`info`, non-blocking `trim` enforcing a process-wide 30 s cooldown across all scripts). `BSX.Lua.Toast/1` exposes `bsx.ui.toast(message[, opts])` (`level` `'info'` / `'ok'` / `'warn'`, `duration_ms` clamped `500..15000`, FIFO cap of 8 active toasts) for non-blocking top-right corner notifications. The `BSX.Lua.Console/1` table in [lua_service.h](../include/bsx/lua_service.h) copies detailed script status
and console output, accepts control commands (`:reload <folder>`, `:reload-all`,
`:pause <folder>`, `:resume <folder>`, `:list`), and accepts up to eight queued text chunks of at most 4096
bytes. Pausing a script (`:pause`, `:pause-all`, or BSX Overlay **All Off**) suspends its callbacks, hotkeys, timers, bus subscribers, and UI actions while reverting all active gameplay, hook, table-tweak, native HUD visibility/class, VFX, audio, HUD draw, and policy overrides to vanilla without unloading state (`display_state` reports `[paused]`), and `:resume`/`:resume-all` re-applies them. Reacquire the service through `get_service` and check its size/version before each
use; no Lua DLL linkage is required. Calls are thread-safe, and submitting a
chunk never executes Lua on the caller. One chunk runs per bound FRAME.

Console globals persist separately from scripts. It has the same sandbox,
allocator/watchdog and native-fault poisoning, plus captured `print`/return
values and `bsx.log`. It declares no IDs/packs and refuses filesystem operations,
subscriptions and timers. Errors appear in a bounded 32 KiB output tail. Syntax
and ordinary Lua errors permit another chunk; timeout/memory/native failures
disable this console state until restart. Installed scripts remain isolated.

For explicit player approval of interactive text, add to **BSX.Lua.dll.ini**:

```ini
[Console]
Changes=1
```

Restart to apply. Missing/invalid values keep it read-only. This setting does
not approve script folders, relax manifest/hash approval or add any native API.
The default `game.stats.add` refusal stays active in the console unless `[Lua] ServerCommands=1` is also enabled.
The console has no native-tier opt-in: interactive text has no approved static
snapshot. `[Native]` / `[Native.SHA256]` folder approvals never apply to it, even
for a key named `<console>`, and `Changes=1` never exposes FFI, `require`, raw
writes or `cdal.patch`. Use a separately approved native script for native work.
API-3 read helpers, including the callable `game.stats` table and `.read`, retain
their normal declarations and scope refusals; the console declares no IDs/packs.

## Combat observations (native BSX API 3)

This host accepts `bsx.on('hit', fn)`, `bsx.on('death', fn)` and `bsx.on('revive', fn)` for Lua API 1-10 scripts. They require native BSX API 3, `[BSX] CombatEvents` left on (the default), an approved exact database and the [native requirements](../EVENTS.md#combat-events-api-3). An unavailable subscription raises an error; use `pcall` if your script can continue without it. No `needs_ids` declaration or changes/native approval is needed to receive these copied observations.

```lua
local ok, why = pcall(bsx.on, 'death', function(e)
    bsx.log('death actor key ' .. e.actor_key)
    -- e.source_key, when present, is a raw source key, not credited killer identity.
end)
if not ok then bsx.log(why) end
```

| Callback | Copied fields |
|---|---|
| `hit` | `attacker_key` (omitted when unknown), `target_key`, `skill_key` |
| `death` | `actor_key`, `source_key` (omitted when unknown) |
| `revive` | `actor_key` |

All three also carry `sequence` and `generation` as exact decimal strings, and `producer_thread` as a number. Actor/skill keys are exact uint32 numbers. No raw pointer reaches Lua. Delivery occurs on the bound FRAME thread after native scopes are released; reload/unsubscribe cancels the script's copied work. Keep callbacks short and do not treat keys as persistent identities.

`hit` observes target-result handling, including ignored reactions; it carries no damage, weapon or combat-flag field. `death` filters sampled dead-byte transitions and can miss deaths already marked by another native path. `revive` is not a full alive, respawn or world-readiness signal. On `lua_api: 1-7` no native `kill` event is exposed (`lua_api: 8` adds reactive `bsx.on('kill', fn)`).

## Key events and hotkeys

Both APIs below require native BSX API 3 and `[BSX] Keys=1` in `BSX/bsx.ini`
(default). They are safe-tier APIs: no changes/native approval, game IDs or
address declarations are needed. Keys=0, a missing service or unavailable FRAME
raises a Lua error; use `pcall` if a shortcut is optional. Window discovery is
asynchronous: a successful registration waits for an existing process window.

```lua
bsx.on('key', function(e)
    if e.virtual_key == 116 and e.down then -- Windows VK_F5
        bsx.log('F5, repeat=' .. tostring(e['repeat']))
    end
end)
bsx.hotkey('ctrl+f5', function(e)
    bsx.log('Ctrl+F5 pressed')
end)
```

`bsx.on('key', fn)` receives a fresh table with numeric `virtual_key`, `scan_code`,
`modifiers`, `repeat_count` and boolean `down`, `repeat`, `extended`, `reset`, `gamepad`.
Use `e['repeat']` because `repeat` is a Lua keyword. Modifiers are a bit mask:
Ctrl=1, Alt=2, Shift=4, Win=8, combining left/right variants. Virtual keys follow
Windows keyboard-layout semantics; scan codes are message scan codes. This is
not text input or a game action. With `[BSX] Gamepad=1` controller buttons arrive
too, with `gamepad=true`: `virtual_key` is a Windows `VK_GAMEPAD_*` code (`0xC3`
to `0xDA`), `scan_code` the controller index 0 to 3, and `modifiers` 0.

On focus loss/deactivation, window destruction or native queue loss, delivered
held keys receive synthetic ups (`reset=true`, zero modifiers/repeat count),
then a reset marker with `virtual_key=0`. Clear tracked held state on that
marker. The native queue has 256 slots; Lua also has a shared 256-observation
queue; if it fills, the host discards that batch's key/hotkey callbacks, logs the
loss, and emits a VK-0 reset marker to key listeners. Scripts must not assume
lossless physical input. No key observation
permits consuming input or bypassing existing mutation refusals.

`bsx.hotkey(chord, fn)` invokes `fn(e)` for a non-repeat down with **exact**
modifiers. Ctrl+Shift+F5 does not match Ctrl+F5. Holding F5 never repeatedly
fires a hotkey. `chord` is ASCII, case-insensitive, at most 64 bytes, with optional
spaces/tabs around `+`-separated tokens. Put zero or more distinct modifiers
first, followed by exactly one key. Duplicated modifiers, empty tokens, unknown
names, embedded NUL, non-ASCII and trailing `+` are rejected. Names:

| Kind | Accepted names |
|---|---|
| Modifiers | `ctrl` (alias `control`), `alt`, `shift`, `win` |
| Letters/digits | `a` through `z`, `0` through `9` |
| Function keys | `f1` through `f24` |
| Editing/navigation | `backspace`, `tab`, `enter`, `escape`, `space`, `insert`, `delete`, `home`, `end`, `pageup`, `pagedown`, `left`, `right`, `up`, `down` |
| Locks/system | `capslock`, `numlock`, `scrolllock`, `printscreen`, `pause` |
| Numeric keypad | `numpad0` through `numpad9`, `multiply`, `add`, `subtract`, `decimal`, `divide` |
| Controller (`[BSX] Gamepad=1`, no modifiers) | `pad_a`, `pad_b`, `pad_x`, `pad_y`, `pad_lb`, `pad_rb`, `pad_lt`, `pad_rt`, `pad_up`, `pad_down`, `pad_left`, `pad_right`, `pad_menu`, `pad_view`, `pad_ls`, `pad_rs` (stick clicks), `pad_lstick_up`/`down`/`left`/`right`, `pad_rstick_up`/`down`/`left`/`right` |

OS-reserved combinations and keys consumed by earlier window subclasses might
not arrive. No punctuation/OEM aliases or physical-layout promises are supplied.

Hotkeys register in `BSX.Hotkeys/1` with the script folder as label. Conflicts
with another script, native plugin or overlay toggle are logged; all matches
still fire. On `lua_api: 1–3` registration returns nothing to Lua and lasts until script stop,
error, removal or reload; on `lua_api: 4+` `bsx.hotkey` returns a cancellable handle (`handle:off()`, `handle:active()`, `bsx.off(handle)`). The host removes its native token before invalidating
queued work or closing the Lua state. New callbacks run only after reload
processing on the bound FRAME thread, under the normal time/memory/log limits.
There are 128 combined `on`/hotkey callbacks per script and 128 hotkey tokens
across the Lua plugin. Console subscriptions/hotkeys remain disabled.

Hotkeys also fire for observed keys while an overlay is open; avoid assigning
shortcuts that conflict with typing or normal game actions. The passive observer
does not swallow keys ([key events and hotkeys](../EVENTS.md#key-events-and-hotkeys-api-3)).

## Shared world service and console formatting

`BSX.Lua.dll` publishes `get_service("BSX.World/1")` ([`world.h`](../include/bsx/world.h)) for native C/C++ plugins alongside Lua's [sandboxed console](../overlay/README.md#console-boundary) bounded cycle-safe table `print` and `:reload` `world_ready` recovery via `game.player_state().world_ready`.

## Dev Bridge (live hot reload and Game Console)

Setting `[Lua] DevMode=1` in **BSX.Lua.dll.ini** (default `0`) starts a current-user-only named pipe at `\\.\pipe\BSX.Lua.DevBridge.v1` inside `BSX.Lua.dll`. All requests (`ping`, `status`, `reload`, `eval`, `inspect`, `item_search`, `table_search`, `event_spy`, `tweaks_preview`, `tweaks_revert`, `hooks_override`, and `approve_script`) execute safely on the `FRAME` thread using the sandboxed Lua runtime and reload pipeline (never touching Lua from pipe worker threads), so **CDAL Studio** can hot-reload scripts, evaluate REPL expressions, preview `tweaks.json` v6 packs (`"data_only": true`), resolve `game.hooks` conflicts (`BSX/lua_overrides.ini`, [INTEROP.md](../../docs/guides/INTEROP.md)), browse all 9 loaded definition tables (`items`, `categories`, `characters`, `skills`, `buffs`, `quests`, `stores`, `craft_tools`, `recipes`), stream **Event Spy**, and run the Live Game Inspector while playing. API 4-10 additions (`bsx.export`, `bsx.mods`, `bsx.bus`, `bsx.i18n`, `language_changed`, `bsx.audio`, `bsx.tween`, `bsx.json`, extended `bsx.fs`, `BSX.Lua.UI/5` `panel:set_title`/`panel:listbox`/`set_theme`/`push_color`/`pop_color`/`set_next_width`/live `input_text`/512 B and 2048 B overflow text and `bsx.ui.mcm` live builder extensions, `game.items.search`, `game.categories.{find,info}`, `game.tweaks`, `game.hooks`, `game.input`, `game.actors.{nearby,has_aggro,is_groggy,add_groggy,apply_impulse,stat}`, `game.combat.*`, `game.camera.*`, `game.photo.*`, `game.blood.*`, `game.physics.*`, `game.ui.*`, `game.stats.find_by_name`, `game.buffs.{has,apply,remove,clear}`, `game.gameplay.*_regen_scale`/`no_fall_damage`, `game.world.{day_speed,fast_travel_anywhere}`, `game.render.resolution_scale`, `game.audio.*`, omitted/`""` `game.ui.close_panel()`, `attack_hit`/`kill`/`just_action`/`groggy_changed`/`buff_applied`/`buff_removed`/`interaction_request`, `game.appearance.*`, `game.characters`/`skills`/`buffs`/`quests`/`stores`/`craft_tools`/`recipes`, `game.factions.agreement`, `game.item_is_dyeable`, `game.fishing`/`pets`/`mounts`/`minigames`/`interaction`, `game.vfx` v2, `game.world.raycast_segment`/`raycast_dir`, `bsx.on('weapon_draw', fn)`, `config.set`/`config.save`) are documented in [bsx.lua](types/bsx.lua) and [API.md](../../docs/agents/API.md#lua-api-410-bsx-services--devbridge-v1). `TrocTrSpawnCharacterCheatReq` and UI-thread `AlertSystem::Slot146` remain deliberately unexposed in Lua for safety.
