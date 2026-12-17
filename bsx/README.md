# BSX: BlackSpace Extender (Public Alpha)

BSX is the plugin loader from the [roadmap](../ROADMAP.md#bsx-blackspace-extender). It loads through Ultimate ASI Loader as `BSX.asi`, starts CDAL once for the whole process, and then loads the plugins in `BSX/plugins` itself, in a defined order, and only when what they need is there.

BSX uses the [CDAL and BSX Source-Available License](../LICENSE). You may inspect and privately build the source, use the SDK headers and adapt the examples to make and distribute your own plugins under your chosen licence. Include the applicable notices when copying or compiling SDK code. Modified loaders, independent fork releases and repackaged distributions require written permission; contribution forks and unchanged official release archives are permitted as described in the licence. Third-party licences remain valid.

Development version: 0.7.2 (Public Alpha for mod authors and early testers), with plugin API 3 and BSX Lua 0.7.2 (Lua API 1 to 9). BSX 0.2.0 (with CDAL 0.6.0) was the first versioned BSX release under the new licence, with API 2. From 0.2.0, `BSX.asi` has a Windows version resource with this version (Explorer's **Details** tab, or `(Get-Item BSX.asi).VersionInfo` in PowerShell); CMake reads it from `BSX_VERSION_STRING` in `bsx/src/loader.hpp`.

Plugin API: **3**, released with BSX 0.3.0. It adds [WORLD_READY](#world-readiness-api-3) (9), [STAT_CHANGE](#stat-observations-api-3) (16), [typed after-call events](#after-call-events-api-3) (17-24), [KEY and BSX.Hotkeys/1](#key-events-and-hotkeys-api-3) (25), [combat events](#combat-events-api-3) (26-28) and the [co-save service](#co-save-preview-api-3); all but KEY are off unless the player switches them on. API-1/2 plugins and existing layouts remain compatible; the header requires an API increment when adding events. The BSX 0.2.0 package in `v0.6.0` has API 2. What changed in each release is in [CHANGELOG.md](../CHANGELOG.md).

Current release: 0.7.2, shipped with CDAL 0.9.2 as `CDAL-BSX-v0.9.2.zip`, with `BSX.Lua.dll` (**Crimson Frame**, 6-arg Free Cam aim restore, `EffectSpawnDesc` layout decoding, dependency-ordered reloads, paused timers, and Havok/Photo fixes) and default-off `BSX.Overlay.dll` (slow-launch discovery deadlines, `bsx.ini` approval preservation, selective **Save & Reload**, ReShade pointer/hover, 15-language UI, Arabic RTL, Pin & Play). BSX 0.7.1 shipped with CDAL 0.9.1, BSX 0.7.0 shipped with CDAL 0.9.0, BSX 0.6.0 shipped with CDAL 0.8.3, BSX 0.5.0 shipped with CDAL 0.8.2, and BSX 0.4.0 shipped with CDAL 0.8.0 and 0.8.1. Earlier zips remain in their releases. It reads the loading layout per game build from CDAL IDs so completion events and host snapshots track updates cleanly across builds. BSX 0.3.2 shipped with CDAL 0.7.5 to 0.7.8, and BSX 0.3.0 (CDAL 0.7.0) added plugin API 3. BSX 0.2.0 (CDAL 0.6.0) added plugin API 2: the completion events `SAVE_LOADED`, `EQUIP_APPLIED` and `UNEQUIP_APPLIED`, six request events, helpers, callback fault recovery and a save load no plugin misses. The preview 0.1.0 was first released with CDAL 0.3.0; every CDAL release ships BSX as `CDAL-BSX-<version>.zip`. It builds on Windows (MSVC and MinGW) and chains its hooks cleanly alongside Crimson FastLoad and Crimson Live Edit. The ABI in `bsx.h` can still change until BSX 1.0. It lives in the CDAL repository so that it builds and tests against the CDAL runtime in one CI.

## Files

The optional [BSX Lua host](lua/README.md) (`BSX.Lua.dll`, built with `CDAL_BUILD_BSX_LUA=ON`, default OFF) runs Lua scripts as BSX plugins. Its guide covers the safe tier, the approved changes and native tiers, [experimental API 10](../docs/guides/BSX_ABILITIES.md) in development builds, and Lua API 1-9 (including `"uses"` capability bundles, `"requires"` dependency ordering, `bsx.export`/`bsx.mods`, cancellable event/hotkey/timer handles including OEM punctuation, `mouse3`/`mouse4`/`mouse5` side buttons, and `pad_*` capture, `bsx.audio`, `bsx.tween`, `bsx.i18n`, `BSX.Lua.UI/5`, `BSX.Lua.Draw/4`, `BSX.Lua.Textures/1`, cross-script `bsx.bus` and native `"BSX.Lua.Bus/1"`, composable `game.hooks`, reversible `game.tweaks` v6, combat overhaul primitives in `game.combat`/`game.buffs`/`game.audio`/`game.render`/`game.ui.state`, TPS camera/gamepad controls in `game.camera`/`game.input`, native HUD control in `game.ui`, Photo Studio pose/bones/cloth/lighting controls in `game.photo`, blood/physics/destruction/ragdoll controls in `game.blood`/`game.physics` preserving tree-felling wood-gathering timers and exact gimmick hit-count caps, reactive/passive events `attack_hit`/`kill`/`just_action`/`groggy_changed`/`buff_applied`/`buff_removed`/`interaction_request`/`interaction_received`/`interaction_result`, `game.vfx` v2 native `.effect` spawning/playback/tethers, `game.world.raycast_segment`/`raycast_dir`, `weapon_draw`, and `[Lua] DevMode=1`), every Lua function and the example scripts (including [combat_overhaul_kit](lua/examples/combat_overhaul_kit), [camera_gamepad_studio](lua/examples/camera_gamepad_studio), [adaptive_hud_demo](lua/examples/adaptive_hud_demo), and [havok_physics_ragdoll_blood](lua/examples/havok_physics_ragdoll_blood)). When Lua API 4+ scripts load, `BSX.Lua.dll` subscribes to `WORLD_READY` and `SAVE_LOAD` automatically so world-transition cleanup runs even with default INI flags, clears published `bsx.draw` primitives automatically on `LOAD_REQUEST`, `SAVE_LOAD`, and `TITLE_SCREEN` transitions, `Event Spy` includes `gamepad` events, and blocking native queries (such as `game.vfx`, `game.audio`, `game.player_position`/`camera_position`, world/player snapshots, and `game.blood`/`game.physics` getters and setters) pause the Lua callback watchdog so first-use host resolution does not trip `TimeBudgetMs`. A script holding changes or native approval runs only the code in its approved files: `load` and `loadstring` raise an error there. By default `[Lua] SnapshotProvider=1` enables the read-only host-owned native snapshot provider (`game.actors`, `game.position`, `game.stats.read`, `game.in_cutscene`, [`game.player_state()`](lua/GAME_READS.md#controlled-player-state-flags); set `SnapshotProvider=0` in `BSX/plugins/BSX.Lua.dll.ini` to opt out). `game.in_cutscene` and the native runtimes read the cutscene handle through `bsx/lua/cutscene_handle.hpp`, which follows the game's own reader on builds without `ClientActor::GetCutsceneHandle` ([GAME_READS.md](lua/GAME_READS.md)); scripts keep listing that ID in `needs_ids`. Enabling `[Lua] ServerCommands=1` alongside `changes` approval unlocks server-simulation mutations such as `game.stats.add(0, delta)`. For the Havok example (`1.2.0`), enable Gameplay Changes and check [how the controls interact](lua/examples/havok_physics_ragdoll_blood/README.md#how-the-controls-interact). Native C/C++ BSX plugins enrolled in CDAL carry `"bsx_plugin": true` (auto-detected from `bsx_plugin_query`/`bsx_plugin_load`) so builds without `bsx_checked` mark them `Awaiting BSX check`.

Lua API 3 `game.time()` also returns the day counter modulo seven and the raw progress multiplier, and `game.weather.dust_base_unclamped()` returns the first step of the native dust calculation; see [additional world readings](lua/GAME_READS.md#additional-world-readings). Both are observations, not setters.

Lua API 3 can [browse cached item and stat definitions](lua/GAME_READS.md#definition-browsing) in small copied pages. Continue with the returned cursor on a later frame; unloaded rows are not evidence that a definition is absent.

| Path | What |
|---|---|
| `include/bsx/bsx.h` | The C ABI between BSX and plugins. |
| `include/bsx/ui.h` | Opt-in `"BSX.Overlay.UI/1"` retained panel/widget C ABI exposed by `BSX.Overlay.dll`. |
| `include/bsx/world.h` | Opt-in `"BSX.World/1"` snapshot and server-command C ABI exposed by `BSX.Lua.dll`. |
| `include/bsx/lua_service.h` | Public `BSX.Lua.*` and `BSX.Overlay.State/1..2` / `BSX.ExternalMenu.State/1` C ABI (`lua/service.h` forwards to it). |
| `include/bsx/external_menu.h` | Built-in `"BSX.ExternalMenu.Host/1"` C ABI for drainable `"BSX.ExternalMenu.State/1"` registration. |
| `include/bsx/locale.h` | Built-in `"BSX.Locale/1"` (public read-only) and `"BSX.Locale.Control/1"` (BSX-plugin-only) C ABI for game language detection and override. |
| `src/loader.cpp` | Finds, orders, checks and loads plugins. It doesn't depend on the game, so the tests run it with plugins built as `.so` files. |
| `src/thunk.cpp` | Generates the small piece of code that lets one CDAL function hook observe a game function of any prototype. |
| `src/bsx_asi.cpp` | `BSX.asi`: starts CDAL and runs the loader's early phase from `InitializeASI`, and the normal phase after a delay. It hooks the game functions behind the game events. |
| `src/completion.cpp`, `src/completion_state.hpp` | Native completion observers and their tested load-generation, readiness and copied-payload state. |
| `examples/hello_bsx.c` | The smallest plugin, in C. |
| `examples/world_hud` | Native C++ HUD plugin consuming `"BSX.Overlay.UI/1"`, `"BSX.World/1"`, and `"BSX.Locale/1"` (all 15 languages with live rebuild). Unavailable HP clears the progress bar. The result of the last heal request has its own line. |
| `tests/` | The loader test and one test plugin source built 16 ways. |

## Installing

Install `cdal.dll` and `BSX.asi` from the same release. On MSVC builds `BSX.asi` delay-loads `cdal.dll` and checks all required exports (CDAL C API 5+ `cdal_build_supports` and C API 7+ `cdal_build_flags`) before touching them: if `cdal.dll` is missing or older than BSX needs, BSX writes an error line into `BSX/bsx.log` and stays safely idle instead of failing silently, while a `cdal.dll` lacking `cdal_build_flags` keeps game events off.

```
bin64/
  cdal.dll              CDAL runtime (BSX links it)
  CDAL/                 CDAL databases
  BSX.asi
  BSX/
    bsx.ini             optional: [BSX] Delay=20
                        CompletionTrace=1 logs readiness witnesses and blockers (default 0)
                        EarlySaveLoad=0 turns off the early save-load hook
                        EarlySaveLoaded=0 watches SAVE_LOADED only from the first subscription
                        StatChange=0 keeps the stat preview off (default 1: on when a plugin asks)
                        StatChangePlayerOnly=1 filters it to the controlled target (default 0)
                        Keys=0 disables passive keys/hotkeys and the overlay toggle (default 1)
                        Gamepad=1 adds controller buttons as KEY events (default 0)
                        CombatEvents=0 keeps hit/death/revive off (default 1: on when a plugin asks)
                        WorldReady=0 keeps WORLD_READY off (default 1: on when a plugin asks)
                        SplitActorWorldReady=1 allows verified split control after switches (default 0)
                        CoSaveTrace=1 logs load and queue checks when CoSave is enabled (default 0)
                        Language=auto follows the game's language, or set one of the 15 codes (ENG..ARA)
    bsx.log             written by BSX
    bsx.old.log         previous session's bsx.log, saved on startup
    Approve BSX scripts.cmd  double-click on Windows to approve BSX Lua scripts that change the game
    bsx-approve.ps1     what Approve BSX scripts.cmd runs
    Approve_BSX_scripts.sh   Linux/Proton launcher to approve BSX Lua scripts
    bsx-approve.py      standalone Python 3 helper run by Approve_BSX_scripts.sh
    plugins/
      BSX.Lua.dll       BSX Lua (preview), in the BSX zip from 0.7.0 on
      BSX.Overlay.dll   optional F10 status overlay (preview), off by default
      BSX.Overlay.dll.ini  ships with Enabled=0; set Enabled=1 to opt in
      hello_bsx.dll     an example plugin from the SDK, not needed to play
    licenses/           third-party notices for BSX Overlay (ImGui, ReShade, FidelityFX)
    scripts/            BSX Lua script folders, one per script (bsx/lua/FIRST_MOD.md)
```

From 0.8.0 on, `CDAL-BSX-<version>.zip` holds `BSX.asi`, `BSX/bsx.ini`, `BSX/plugins/BSX.Lua.dll`, default-off `BSX/plugins/BSX.Overlay.dll` (+ `BSX.Overlay.dll.ini` and `BSX/licenses/`), and an empty `BSX/scripts/` folder; unzip it into `bin64` next to `cdal.dll`. Releases up to 0.6.0 had no `BSX.Lua.dll`: build it from source with `-DCDAL_BUILD_BSX_LUA=ON` ([the host guide](lua/README.md)).

## Recovering from a plugin problem

### Startup diagnostics and offline doctor

Run `python -m cdal_tools bsx-doctor "<bin64>"` from the SDK's `python` folder
before starting the game. It reads the install layout, INIs and script manifests,
and prints the static SHA-256 and exact approval lines for requested Lua tiers.
It never loads DLLs, runs Lua, edits files or approves scripts. Exit 0 means no
problems found; exit 1 means read the warnings. DLL exports/dependencies, Lua
execution and game compatibility still require runtime checks.

Look for the single `Startup summary:` block in `BSX/bsx.log`. It includes BSX
and CDAL versions, the exact matched game build (or explicitly unknown), plugin
and script states/reasons, and enabled BSX switches and plugin opt-in flags.
With Lua installed, it waits for the first completed Lua FRAME snapshot. If
FRAME never arrives, the earlier load/status lines remain the diagnostic record.
SafeMode lists discovered DLLs as off without loading or querying them.

`bsx.ini`, `BSX.Lua.dll.ini` and `BSX.Overlay.dll.ini` warn once per bad key per
snapshot, naming the nearest known key or expected type/range. `Delay` accepts
0..3600 seconds; `[BSX] Language` accepts `auto` or any of the 15 canonical Crimson Desert language codes (case-insensitive); other BSX switches accept only 0 or 1. Invalid values use documented
defaults. Core BSX keys are case insensitive; plugin keys are case sensitive.
INI files are UTF-8 (optional BOM), at most 64 KiB; core `bsx.ini` also retains
BOM-marked UTF-16LE support. Use `;`/`#` comment lines.
Language changes and overlay approvals for `CoSave` or `UncheckedBuild` preserve
the encoding and update the first matching key in `bsx.ini` regardless of case.
Malformed lines are warned. In `bsx.ini`, as with the Windows INI reader BSX used
before, a value ends at the first `;` or `#` (so `Keys=0;off` means 0), and the
first occurrence of a key wins, also across repeated `[BSX]` sections; a duplicate
is warned. In plugin INIs, duplicate keys use the last value, inline comments and
quotes are literal, and a malformed final opt-in value cannot retain an earlier 1.
Third-party plugin keys and application-specific ranges have no declared schema:
only syntax and signed 32-bit integer reads can be checked for those plugins.

`BSX.Status/1` now includes copied Lua script rows after the DLL rows. Existing
fields carry `errors=N`, the last error and state/approval information; its ABI
layout and `bsx_interface.plugin_count/at` remain unchanged. See
[Lua diagnostics and reload](lua/README.md#diagnostics-and-reload)
for tracebacks and `:reload <folder>`. This console command reloads the
named script and all scripts that depend on it, directly or indirectly.

Look in `bin64/BSX/bsx.log` first. `disabled ... needs ...` means a required plugin or CDAL address is unavailable; update the named dependency and retry. Other plugins can still load.

On Windows MSVC builds, a callback access violation or similar recoverable processor fault logs the plugin name, exception code and instruction address. BSX also scopes `cdal_set_crash_context` (`BSX:<plugin> (<phase>)`) across plugin query, load, deferred callbacks, event subscriptions and CoSave handlers, and reports each plugin's load/fault state and required CDAL IDs to `cdal.dll` via `cdal_report_feature` (claiming failed `cdal_require` rows). BSX cancels a faulted plugin's events, deferred work and services for this session; other plugins continue. The DLL stays resident because it may own hooks. Remove or update the named plugin and restart. This cannot repair memory corruption or catch faults in a plugin's own threads/hooks, fail-fast termination or stack exhaustion. Other compiler builds retain C++ exception handling only.

To start with no plugins, put `SafeMode=1` under `[BSX]` in `BSX/bsx.ini`. This also suppresses early plugins and DLL queries. Set it back to `0` after troubleshooting.

BSX writes `BSX/loading-plugin.txt` before each DLL/query and plugin load and removes it when that operation returns. If the process dies during loading, the next start enters SafeMode, loads no plugins and names the last plugin/phase in the log. The marker identifies what was running, not proof of the crash's cause. Remove or update that plugin, then delete the marker to retry. The marker remains during SafeMode, so repeated starts stay safe. If BSX cannot write the marker, it refuses to load the affected plugin (and cleans up any partial marker, retrying transient removal errors and logging a warning if removal still fails).

`event ... switched off: sanity check failed` means BSX rejected an event's payload. That event stays off until restart; other events and the original game function continue. Update CDAL/BSX and keep the log for the mod author.

## Writing a plugin

New to BSX plugins? [Write your first BSX plugin](FIRST_PLUGIN.md) builds the sample plugin [Fight Tally](examples/fight_tally) from the SDK, step by step, and shows how to make it your own.

A plugin is a DLL with two exports. It can be written in any language that can export C functions.

```c
#include <bsx/bsx.h>
#include <cdal/ids.h>

static const uint32_t needs[] = {CDAL_ID_WorldSystem_sInstance};
static const char* const after[] = {"Crimson FastLoad", NULL};

static const bsx_plugin_info info = {
    sizeof(bsx_plugin_info), BSX_API_VERSION,
    "My Plugin", "1.0.0", "me",
    needs, 1,        /* CDAL ids this plugin can't run without */
    NULL,            /* plugins it requires */
    after,           /* plugins to load first if they are installed */
    0,               /* flags: BSX_PLUGIN_EARLY to load before the game starts */
};

BSX_EXPORT const bsx_plugin_info* bsx_plugin_query(void) { return &info; }

BSX_EXPORT int bsx_plugin_load(const bsx_interface* bsx) {
    bsx->log(bsx->self, BSX_LOG_INFO, "hello");
    return 1;
}
```

Plugins take addresses from CDAL in `CDAL_SHARED` mode, or through `cdal.h`, and hook through CDAL's hook manager (`hooks.h`). BSX has already called `cdal_init`, so every plugin sees the same database and the same hook chains, and so do standalone ASI mods that use `cdal.dll`.

A plugin's own DLLs load from next to it in `BSX/plugins`, from `bin64` or from System32, never from the current folder or `PATH`.

## How BSX decides

Input research is documented in the [native input guide](../docs/research/INPUT_SYSTEM.md). The separate [KEY/hotkey implementation](#key-events-and-hotkeys-api-3) uses Windows messages and the existing FRAME event. Do not use the completion input gate as a general menu block; capture needs separate context, release, focus and cursor validation.

1. **Find.** Every `.dll` in `BSX/plugins`, in case-insensitive file name order.
2. **Query.** BSX calls `bsx_plugin_query` and reads only as much of `bsx_plugin_info` as the plugin's `struct_size` covers, so a plugin built against an older `bsx.h` keeps working. It disables a plugin when:
   - the file has no BSX exports, or the query returns NULL;
   - the plugin needs a newer BSX API (see `min_api_version` under API helpers);
   - another plugin already has the same name (the first file wins; one requiring a newer API doesn't count, so a plugin that requires that name finds the one BSX can load).
   - `bsx_plugin_query` throws a C++ exception (the plugin is marked failed and stays in memory).
3. **Phases.** Plugins with `BSX_PLUGIN_EARLY` load in the early phase. That runs from the `InitializeASI` export, which Ultimate ASI Loader calls on the game's first thread before the game reads its archives, so startup mods such as Crimson FastLoad can hook in time. An early plugin can only require other early plugins. Everything else loads in the normal phase, `Delay` seconds later (`BSX/bsx.ini`, default 20). Without an ASI loader that calls `InitializeASI`, both phases run then.
4. **Order.** Within each phase, plugins load after the ones they require or list in `load_after`; otherwise file order decides. A name in the other phase doesn't order anything, since the early phase always comes first. Plugins in a cycle are disabled with the names they wait for.
5. **Check and load.** Just before loading a plugin, BSX checks that each required plugin is loaded and that every CDAL id the plugin listed resolves (`cdal_require`). A plugin that fails a check is disabled with the reason, for example `needs Map::ApplyWaypoint_Write: no value for this game build`, instead of crashing the game. A plugin whose `bsx_plugin_load` returns 0, or throws a C++ exception, is marked failed. It stays in memory, because it may already have hooked something, but it gets no events.
6. **Report.** `BSX/bsx.log` lists every decision. `plugin_count` and `plugin_at` give the same list to plugins, for a future in-game menu.
7. **Plugins loaded.** BSX sends `BSX_EVENT_PLUGINS_LOADED` to every subscriber, in subscription order.

## Game events

**Unchecked game builds.** BSX turns on game events only on a game build that CDAL's data marks as checked for BSX (the build file's `bsx_checked`, read with `cdal_build_flags`). On any other build `bsx.log` says `BSX is not checked on game build ... yet, so its game events stay off`, plugins still load, and `subscribe` to a game event returns unavailable with that reason; only `PLUGINS_LOADED` still arrives. `KEY` needs `FRAME`, so it stays off too. The same happens when CDAL has no database for the build, or `cdal.dll` is too old to say (C API 7). `[BSX] UncheckedBuild=1` in `bsx.ini` turns the events on anyway for a test session, with a warning in the log; leave it at 0 for play.

A plugin subscribes with `bsx->subscribe(bsx->self, event, callback, user)`. BSX hooks a game function the first time any plugin subscribes to its event, so a game with no subscribers runs unhooked. Subscribing from `bsx_plugin_load` is the usual place, but the callbacks only start once `bsx_plugin_load` has returned nonzero: an event the game sends while the plugin is still loading doesn't reach it. A plugin whose load failed gets no events, and a later `subscribe` from it returns `BSX_E_ARGS`.

| Event | Data | Sent when | CDAL id |
|---|---|---|---|
| `BSX_EVENT_PLUGINS_LOADED` | none | after the normal phase | |
| `BSX_EVENT_FRAME` | `bsx_frame_event` (frame counter, from 1) | each game update | 33 `Game::Update` |
| `BSX_EVENT_SAVE_LOAD` | `bsx_save_load_event` (key, argument: the slot; the key is the same for every local load) | a save slot starts loading | 41 `SaveGame::LoadSlot` |
| `BSX_EVENT_EQUIP` | `bsx_equip_event` (equipment component, bucket, index, tag) | entry to the equip request function | 34 `ClientEquipment::Equip` |
| `BSX_EVENT_UNEQUIP` | `bsx_equip_event` (bucket and index are `0xFFFF`) | entry to the unequip request function | 35 `ClientEquipment::Unequip` |
| `BSX_EVENT_SAVE_LOADED` (API 2) | `bsx_save_loaded_event` (generation, key, effective argument, actor) | a witnessed save load reaches the readiness checks below | `LoadingManager::Update` plus the save, field, UI, input and camera witnesses |
| `BSX_EVENT_EQUIP_APPLIED` (API 2) | `bsx_equipment_applied_event` (generation, actor, component, tag, copied item fields) | a controlled-character slot insertion succeeds and changes a valid record | `CommonEquipSlotActorComponent::InsertSlot` (plus optional `ClientEquipSlotActorComponent::EquipAck` `6139`) |
| `BSX_EVENT_UNEQUIP_APPLIED` (API 2) | same, with the removed item's copied fields | a controlled-character removal succeeds and the tag is absent afterward | `ClientEquipSlotActorComponent::RemoveSlot` (plus optional `ClientEquipSlotActorComponent::EquipAck` `6139`) |
| `BSX_EVENT_WORLD_READY` (9, API 3) | `bsx_world_ready_event` | world readiness; once per observed load, never title | FRAME, after SAVE_LOADED for saves |
| `BSX_EVENT_TITLE_SCREEN` (10, API 2) | `bsx_title_screen_event` (root) | each title tick entry, not one title transition | 37 `RootTitle::Tick` |
| `BSX_EVENT_LOAD_REQUEST` (11, API 2) | `bsx_load_request_event` (manager, requested/previous selector) | before queueing a loading request | 39 or `QueueRequestOut` (6322), plus offset IDs 199/200 |
| `BSX_EVENT_WEAPON_SWAP` (12, API 2) | `bsx_weapon_swap_event` (equipment, slot, slot2) | **Not manual player switching:** fires only before a paired-slot swap (`ClientEquipment::Swap`), such as mod-driven swaps; for player weapon draws/switches use Lua `weapon_draw` (`lua_api: 7+`) or poll IDs `3047`/`3048` (example `weapon_watch`) | 101 `ClientEquipment::Swap`, vtable ID 61 |
| `BSX_EVENT_QUICK_SLOT_USE` (13, API 2) | `bsx_quick_slot_use_event` (holder, actor, storage, index, amount, opaque use parameter) | before item use, including inventory callers | 126 `UsableItem::Use` |
| `BSX_EVENT_MOVIE` (14, API 2) | `bsx_movie_event` (state, copied path, truncation flag) | before movie open, not playback completion | 58 `Movie::Open` |
| `BSX_EVENT_BATTLE_STATE` (15, API 2) | `bsx_battle_state_event` (HUD, bool) | before the HUD battle-style setter, including repeated equal values | 80 `Hud::SetBattleStateClass` |
| `BSX_EVENT_STAT_CHANGE` (16, API 3) | `bsx_stat_change_event` (container, stat, signed delta, raw source, decoded actor, source kind) | before ID 10, unless `StatChange=0` | 10 and actor vtables 6/62/83/203; optional target filter adds 1/193/194/195/197/198 |
| `BSX_EVENT_SAVE_LOAD_AFTER` (17, API 3) | `bsx_save_load_after_event` (key, requested argument, zero flags, returned pointer, copied u32 result) | save request function returns | 41 |
| `BSX_EVENT_EQUIP_AFTER` (18, API 3) | `bsx_equip_after_event` (equipment, bucket, index, tag, returned pointer, copied i32 result) | equip request returns | 34/61 |
| `BSX_EVENT_UNEQUIP_AFTER` (19, API 3) | `bsx_unequip_after_event` (equipment, sentinel bucket/index, tag, returned pointer, copied i32 result) | unequip request returns | 35/61 |
| `BSX_EVENT_LOAD_REQUEST_AFTER` (20, API 3) | `bsx_load_request_after_event` (manager, requested/previous/current selector) | queue function returns | 39 or 6322, plus 199/200 |
| `BSX_EVENT_WEAPON_SWAP_AFTER` (21, API 3) | `bsx_weapon_swap_after_event` (equipment, slot, slot2, returned pointer, copied i32 result) | paired-slot swap request returns | 101/61 |
| `BSX_EVENT_QUICK_SLOT_USE_AFTER` (22, API 3) | `bsx_quick_slot_use_after_event` (holder, actor, storage, index, parameter, amount, returned pointer, copied i32 result) | item-use function returns | 126 |
| `BSX_EVENT_MOVIE_AFTER` (23, API 3) | `bsx_movie_after_event` (movie, copied path/truncation, bool result) | movie open returns | 58 |
| `BSX_EVENT_BATTLE_STATE_AFTER` (24, API 3) | `bsx_battle_state_after_event` (HUD, requested bool) | void HUD setter returns | 80 |
| `BSX_EVENT_KEY` (25, API 3) | `bsx_key_event` (virtual key, scan code, transition, repeat, modifiers, flags) | passive window observation, queued before FRAME subscribers; `Keys=1` (default) | 33 plus process-window attachment |
| `BSX_EVENT_HIT` (26, API 3) | `bsx_hit_event` (attacker/target/skill keys, sequence, epoch, producer thread) | client target-result return, queued to FRAME; off with `CombatEvents=0` | 381/306/319 plus FRAME/lifecycle requirements |
| `BSX_EVENT_DEATH` (27, API 3) | `bsx_death_event` (actor/raw source keys, sequence, epoch, producer thread) | sampled death transition, queued to FRAME; off with `CombatEvents=0` | 387/391/306/317/319 plus FRAME/lifecycle requirements |
| `BSX_EVENT_REVIVE` (28, API 3) | `bsx_revive_event` (actor key, sequence, epoch, producer thread) | sampled revive transition, queued to FRAME; off with `CombatEvents=0` | same paired transition requirements |

- Events 2–5 fire **before** the game function runs, on the game's thread. The request events keep their original meaning; they do not promise success. Keep callbacks short.
- Event data is only valid during the callback. Copy what you need.
- A callback that throws a C++ exception is caught and switched off. Windows MSVC builds also guard recoverable hardware faults in event/deferred callbacks; see [plugin recovery](#recovering-from-a-plugin-problem) for the boundary and recovery steps.
- BSX hooks at priority 1000 through CDAL's hook manager, ahead of the usual priority-0 hooks. A hook with a higher priority, or an earlier hook at priority 1000, can still prevent the event by skipping the original.
- `LoadingManager::QueueRequest` (ID 39) or `LoadingManager::QueueRequestOut` (ID 6322, reading the request from `R8` when `QueueRequestOut` is supported) is the exception: `LOAD_REQUEST` and the completion events' queue observer read it through CDAL **mid hooks** at its first instruction, not function hooks. Mid hooks run before the whole function chain with the caller's registers, so they still fire when a hook skips the game function, and another mod's function hook there still sees the game's own return address (Crimson FastLoad checks that its caller is the save loader). `LOAD_REQUEST_AFTER` (20) needs a function hook and still puts BSX first in the chain, so subscribe to it only when you need it.
- When the hook can't be made, for example because the id has no value for this game build, `subscribe` returns `BSX_E_UNAVAILABLE` and `bsx.log` says why. The plugin can carry on without the event.

### A save load no plugin misses (API 2)

See [A save load no plugin misses (API 2)](EVENTS.md#a-save-load-no-plugin-misses-api-2) in the events reference.

### World readiness (API 3)

A save can complete while the game still controls the primary character. For quests, check [focused Lua reads](lua/GAME_READS.md#focused-character-observation-gamefocused_player-and-character_changed) at readiness. The [optional recovery plugin](EVENTS.md#experimental-character-recovery) requires a separate build. If it reports an unverified layout, check [the recovery requirements](EVENTS.md#experimental-character-recovery) before testing. If its startup log says `CDAL not initialized`, rebuild `FocusLoadTrace` with `CDAL_SHARED` before testing a save.

[World Controller](lua/examples/world_controller) clears waypoint slots when leaving a save. [FastLoad Companion](lua/cookbook/fastload_qol) releases its own Quick Freeze override when the next world is ready.

See [World readiness (API 3)](EVENTS.md#world-readiness-api-3) in the events reference.

### Additional events and player comparison (API 2)

See [Additional events and player comparison (API 2)](EVENTS.md#additional-events-and-player-comparison-api-2) in the events reference.

### After-call events (API 3)

See [After-call events (API 3)](EVENTS.md#after-call-events-api-3) in the events reference.

### Stat observations (API 3)

[Heal Hotkey](lua/examples/heal_hotkey) only reports approval. [Heal on Load](lua/examples/heal_on_load) reports a queued request separately from observed HP.

See [Stat observations (API 3)](EVENTS.md#stat-observations-api-3) in the events reference.

### Completion events (API 2)

See [Completion events (API 2)](EVENTS.md#completion-events-api-2) in the events reference.

### Request-event sanity checks

See [Request-event sanity checks](EVENTS.md#request-event-sanity-checks) in the events reference.

## API helpers

### Key events and hotkeys (API 3)

[HUD Overlay](lua/examples/hud_overlay) replaces its hotkey when the player edits the binding.

See [Key events and hotkeys (API 3)](EVENTS.md#key-events-and-hotkeys-api-3) in the events reference.

### Other API helpers

These helpers are appended to `bsx_interface` in **API 2**, released with BSX 0.2.0. API-1 fields, event numbers and payloads keep their positions. Use the interface passed to `bsx_plugin_load` and its `self` handle; all helpers can be called from any thread.

1. **Declare the minimum API.** Append `min_api_version` to your `bsx_plugin_info` initializer: use `2` when these helpers are required, or `0` to require the API in `api_version`. A plugin built with newer headers can declare a supported minimum; check the running interface's version and size before using optional newer fields. BSX refuses an unsupported minimum before calling the plugin's load function and logs both versions. The loader reads the new field only when `api_version >= 2` and `struct_size` covers it: API 1 may have padding at that offset. A frozen API-1 struct still loads. An older API-1 loader does not understand the minimum and still refuses a newer declared `api_version`.
2. **Remove callbacks with `unsubscribe(self, event, callback)`.** This removes every matching registration, including different `user` pointers. It cancels pending dispatch snapshots and waits for callbacks on other threads before returning. Callbacks already active on the calling thread may finish, including recursive callbacks; release their data only after those calls finish. Dispatch no longer serializes different threads: protect shared plugin data. Self-unsubscribe is supported, but callbacks must not form mutual unsubscribe waits or wait for a worker unsubscribing the same plugin; defer that teardown instead. A later subscription is a new registration. Results are `BSX_OK`, `BSX_E_NOT_FOUND` when no registration matched, `BSX_E_ARGS` for NULL plugin/callback, or `BSX_E_UNKNOWN_EVENT`.
3. **Queue game-thread work with `defer(self, fn, user)`.** BSX calls `fn(user)` once at the next FRAME, before FRAME subscribers, in the order accepted by the queue. It enables the existing FRAME hook even without a subscriber; check for `BSX_E_UNAVAILABLE`. Work submitted during a drain or by a FRAME subscriber waits for a later FRAME. Work submitted during load waits for successful load, holding later queued work in order. A failed load or a callback exception drops that plugin's queued work with a log line; already extracted work is checked again before execution. A C++ exception in deferred work stops the plugin's callbacks and services, just like an event exception. NULL plugin/function or a switched-off plugin returns `BSX_E_ARGS`. Keep `user` alive until execution or plugin shutdown; BSX does not free it. Without another FRAME, work remains queued.
4. **Read per-plugin settings.** Put `Example.dll.ini` beside `Example.dll`. BSX reads a UTF-8 snapshot before calling `bsx_plugin_load`; restart to pick up edits. Files are optional. Sections and keys are case-sensitive, leading/trailing whitespace is trimmed, duplicate keys use the last value, and `;` or `#` start comment lines. Values are literal (no quote removal, escapes or inline comments). A NULL or empty section reads keys before the first section. Missing files or keys use your default.

   ```ini
   [General]
   Enabled=1
   Label=Ready
   ```

   ```c
   int32_t enabled = bsx->config_int(bsx->self, "General", "Enabled", 1);
   char label[64];
   size_t needed = bsx->config_string(bsx->self, "General", "Label", "Ready", label, sizeof label);
   ```

   Integers are signed decimal; malformed or out-of-range values use the default. `config_string` returns the required byte count **including NUL**, even if the buffer is too short. It always terminates a nonempty output buffer; pass NULL/0 to query the required size. A NULL string default means an empty string. The plugin owns its buffer and has nothing from BSX to free.
5. **Report status with `set_status(self, text)`.** BSX copies up to `BSX_STATUS_MAX_LENGTH` (255) bytes, replaces CR/LF with spaces, logs the result, and retains it for a future status window. NULL clears it. The current `plugin_at` layout is unchanged; no status window is added here.
6. **Share a service with `register_service(self, name, ptr)` and `get_service(name)`.** Names are case-sensitive; include a version, for example `Example/1`, in the name if consumers need one. A provider may replace its own pointer; an existing name owned by another plugin returns `BSX_E_ARGS`. NULL/empty names, NULL pointers/handles and switched-off providers also return `BSX_E_ARGS`. Lookups return NULL until the provider loads successfully and after it is switched off. Failed loads and callback exceptions remove its services. The pointer is borrowed, with no allocation or ownership transfer; keep published pointers valid for the process lifetime because previously returned pointers cannot be revoked. Use `requires_plugins` or `load_after` when a consumer needs the provider to load first.

Deferred callbacks run in queue order before FRAME subscribers. A plugin still
loading holds up later entries, even from other plugins. A failed load releases
those entries on the next FRAME. Deferred work cannot guarantee gameplay timing.

## Dispatch and logging

Subscriber dispatch reads an immutable snapshot with lock-free atomics, without taking a mutex or allocating. Subscription changes publish a new snapshot; cancelled entries in older snapshots cannot start callbacks. Old snapshots are reclaimed on mutation or a background maintenance tick once readers finish. Fault handling and plugin helper calls are separate, slower paths. Deferred nodes are allocated by `defer`, then drained in FIFO order without allocating at FRAME. KEY draining copies its bounded queue under a short mutex before calling subscribers; the window producer uses try-lock and never waits on that mutex.

`bsx.log` uses a 256 KiB buffer and a background flush every 250 ms; on startup BSX rotates any existing `bsx.log` to `bsx.old.log`. Plugin messages are limited to 100 lines per second per plugin and 2,048 message bytes per line; suppression/overflow counts are logged. One noisy plugin does not consume another's rate allowance. BSX's callback fault diagnostic bypasses that allowance and immediately flushes the buffer. Loader shutdown also flushes. Process detach and hardware exceptions attempt a nonblocking flush: forced termination, disk errors, or a writer stopped while holding the log mutex can still lose buffered lines. The recovery marker is written and synced separately before plugin loading.

## Known limits

- The normal phase starts 20 seconds after the game starts (`Delay` in `bsx.ini`); a save load before the normal phase reaches API 2 plugins as a replay ([details](#a-save-load-no-plugin-misses-api-2)).
- [CoSave](COSAVE.md) is **off by default** (`[BSX] CoSave=1`) and [BSX Overlay](overlay/README.md) is **Experimental, off by default** (`[Overlay] Enabled=1`). HDR compositing, ReShade paths, and presentation-queue switches remain experimental limitations; further input integration is tracked in the [roadmap](../ROADMAP.md#bsx-blackspace-extender).

## Co-save preview (API 3)

`get_service("BSX.CoSave/1")` provides per-plugin save/load callbacks on Windows.
It requires `[BSX] CoSave=1` in `BSX/bsx.ini`, and `WorldReady` left on; otherwise it
returns NULL. CoSave defaults off. Register a stable name, save one blob of
at most 64 KiB, reset state on a no-data load, and unregister before freeing user
data. Snapshots run at a successful publication on the observed FRAME thread;
workers write/flush/replace. Loads activate at or after the matching WORLD_READY,
after SAVE_LOADED. Each registration resets independently. If you reload a plugin
after saving over the active slot, BSX checks its data against the new committed
fingerprint. Wrong-thread/ambiguous transactions refuse.

Data lives at `bin64/BSX/cosave/<account>/slotN/<owner>--<name>.bin`, with `.prev`
and temporary generations. The game save directory is read only. Back up the
whole co-save tree **and matching game saves with the game closed**. See the
[service example, file format/recovery and limits](COSAVE.md).

## Optional status overlay and Lua console

For a complete overlay mod, follow [Crimson Frame](lua/cookbook/crimson_frame/README.md) to enable the overlay, approve Changes and pose Kliff. Client-side posing works with ServerCommands disabled.

`BSX.Overlay.dll` is **Experimental and off by default**: the installed DLL remains inert unless `[Overlay] Enabled=1` is set in `BSX/plugins/BSX.Overlay.dll.ini` (not `bsx.ini`). It has crashed when combined with the Steam overlay and FSR frame generation. Default/0/invalid values log one off line and start no worker/watchdog, subscription, hotkey, WndProc, ReShade registration or graphics/frame-generation hook. Restart to change the opt-in.

`BSX.Overlay.dll` ships default-off in `CDAL-BSX-<version>.zip` from `0.8.0` on (or build from source with `CDAL_BUILD_BSX_OVERLAY=ON` on Windows
x64/MSVC). The [overlay guide](overlay/README.md) covers installation, ini keys,
services and rendering behavior. The [Havok panels](lua/examples/havok_physics_ragdoll_blood/README.md) and [Adaptive HUD](lua/examples/adaptive_hud_demo) use the overlay toggle.
Press F10 by default (`Insert` or F1-F12 can be
configured in `BSX.Overlay.dll.ini`) or set `[Overlay] StartOpen=1`. The window
lists BSX/CDAL versions, database build, loaded/disabled plugins and their reasons
and `set_status` text, Lua script states, and the last configured lines of `bsx.log`.

Load schedules DXGI discovery without blocking game startup. If the overlay
times out, check `bsx.log` for the last step reached and whether the first `FRAME`
arrived. See the [discovery deadlines](overlay/README.md#rendering-input-and-lifetime).
F10 uses the shared `BSX.Hotkeys/1` service, and `[Overlay] Debug=1`
adds attached/foreground/focus HWNDs, input counters and create/resize lifetime
diagnostics to `bsx.log`. Standalone rendering submits through CDAL hooks with
owner `BSX.Overlay`, observes frame-generation requests at `ffxConfigure` (matching
the ID 76 return address without hooking ID 76 itself) without
disabling normal rendering, and warns on screen when FSR frame generation is active
because FidelityFX UI composition is not wired up. ReShade API 17 / ImGui 19191
uses its own overlay callback. See the [ReShade cursor fallback](overlay/README.md#reshade-and-widget-versioning)
if the menu responds to clicks but the pointer disappears.

The loader reserves `get_service("BSX.Status/1")` for the fixed copied-row
table in `include/bsx/status.h`. It needs no new BSX ABI field or API-version bump;
an older loader returns null and the overlay reports details unavailable. Other
plugins cannot replace this reserved service. Copying rows under the loader lock
avoids retaining mutable status/reason strings.

With BSX Lua installed, the console sends bounded chunks through
`BSX.Lua.Console/1` ([`include/bsx/lua_service.h`](include/bsx/lua_service.h)); the Lua host executes them in a dedicated safe-tier state on
FRAME, while `"BSX.Lua.UI/5"` (`UI/1`-`UI/4` kept) snapshots retained `lua_api: 4+` `bsx.ui.panel`/`hud`/`mcm`
controls and queues widget actions back to `FRAME`, `"BSX.Lua.Draw/4"` (`Draw/1`-`Draw/3` kept) renders `bsx.draw.*` primitives over the foreground draw list, `"BSX.Lua.Textures/1"` decodes RGBA8 textures, `"BSX.Lua.Toast/1"` shows corner toasts, `"BSX.Lua.Settings/1"` edits `settings.ini`, `"BSX.Lua.Conflicts/1"` reports hook overrides, `"BSX.Lua.Bus/1"` bridges native C/C++ plugins and `.asi` mods onto `bsx.bus` via thread-safe JSON messages, `"BSX.Overlay.State/2"` (`State/1` kept) and `"BSX.ExternalMenu.State/1"` (registered by external menu bridge plugins via the built-in `"BSX.ExternalMenu.Host/1"` service in [`include/bsx/external_menu.h`](include/bsx/external_menu.h), with raw `register_service` kept as a fallback) expose open/UI-hover/mouse state to `game.input.set_capture` and `bsx.ui.mouse()`, and `"BSX.Lua.Approval/2"` (`Approval/1` kept) approves and reloads `changes` scripts from the overlay. The console default is read-only. `[Console] Changes=1` in BSX.Lua.dll.ini opts
interactive console text into existing typed helpers, retaining their safety
refusals. No raw writes or arbitrary native calls are introduced.
Native folder/hash approvals never grant console access; there is no native
console opt-in. Use separately approved native scripts for FFI, writes or patches.

The [overlay guide](overlay/README.md) also documents `get_service("BSX.Overlay.UI/1")` ([`include/bsx/ui.h`](include/bsx/ui.h)), allowing native C/C++ plugins to register retained overlay panels whose UI events defer onto `FRAME`. Likewise, `BSX.Lua.dll` publishes `get_service("BSX.World/1")` ([`include/bsx/world.h`](include/bsx/world.h)) so native C/C++ plugins can read `SnapshotProvider` actor/stat snapshots and enqueue guarded `[Lua] ServerCommands=1` actions onto the server simulation queue cleanly. Standalone `.asi` mods outside `BSX/plugins` can discover public BSX services safely from any thread via `BSX.asi`'s read-only `bsx_get_service(const char* name)` export (`bsx_get_service_fn` in [`include/bsx/bsx.h`](include/bsx/bsx.h)); publishing `"BSX.ExternalMenu.State/1"` requires a BSX plugin calling `"BSX.ExternalMenu.Host/1"` (or raw `register_service`; see [INTEROP.md](../docs/guides/INTEROP.md#building-an-external-menu-bridge)).

## Game language and `BSX.Locale/1`

`BSX.asi` tracks the active Crimson Desert text language directly, with zero CDAL IDs and zero game hooks, so BSX plugins, BSX Lua scripts, BSX Overlay, and standalone `.asi` mods all share one language state even when `BSX.Overlay.dll` is disabled or absent.

- **Supported canonical codes (15):** `ENG` (English), `GER` (Deutsch), `FRE` (Français), `SPA-ES` (Español (España)), `SPA-MX` (Español (México)), `ITA` (Italiano), `POL` (Polski), `POR-BR` (Português (Brasil)), `RUS` (Русский), `TUR` (Türkçe), `JPN` (日本語), `KOR` (한국어), `ZHO-CN` (简体中文), `ZHO-TW` (繁體中文), and `ARA` (العربية, RTL).
- **Auto-detection and live updates:** When `[BSX] Language=auto` (the default in `BSX/bsx.ini`), BSX reads `<OptionStringVector Name="_textLanguage" _value="..."/>` from `%LOCALAPPDATA%\Pearl Abyss\CD\save\user_engine_option_save.xml`. Only complete XML files containing `</EngineOptionSave>` are parsed (locked or mid-write files preserve the previous state; a complete XML omitting `_textLanguage` resets cleanly to `ENG`). File mtime and size are polled lazily at most once per 1000 ms on `FRAME`, `revision()`, and `snapshot()`, and `refresh()` forces an immediate check.
- **Manual override:** Set `[BSX] Language=<CODE>` in `BSX/bsx.ini` (or pick a language in BSX Overlay's **Status -> Overlay** tab). Invalid values warn once in `bsx.log` and fall back to `auto`. `python -m cdal_tools bsx-doctor "<bin64>"` validates `[BSX] Language` (and `[Overlay] Language` in `BSX.Overlay.dll.ini`).
- **Services ([`include/bsx/locale.h`](include/bsx/locale.h)):**
  - `"BSX.Locale/1"` (`bsx_locale_service_v1`): public, thread-safe, read-only service available through both `bsx->get_service` and `BSX.asi`'s `bsx_get_service` export (`revision`, `snapshot`, `refresh`, `language_count`, `language_at`). See [world_hud.cpp](examples/world_hud/world_hud.cpp) for a full 15-language native C++ consumer and [INTEROP.md](../docs/guides/INTEROP.md#3-c--asi-plugins-calling-bsx-services) for standalone `.asi` usage.
  - `"BSX.Locale.Control/1"` (`bsx_locale_control_service_v1`): internal BSX-plugin-only control service (hidden from standalone `bsx_get_service` lookups) providing `set_override(context, self, code_or_auto, persist, err_out, err_cap)` to switch language live and atomically persist `[BSX] Language=...` to `BSX/bsx.ini` while preserving comments and UTF-8/UTF-16LE BOM.

## Native request research

The [offline request map](../docs/research/REQUEST_PIPELINE.md) covers client senders, server queues/receivers and scoped actor lookup. It adds no BSX event or service. Native queue acceptance is not action completion, and native routing can execute immediately. BSX `defer` remains a FRAME facility; a plugin-safe server callback scheduler has not been established.

## Combat events (API 3)

[Spellcraft Enchants](lua/cookbook/spellcraft_enchants) uses the Lua `attack_hit` callback for one roll per eligible layer. Listening for both damage and hit events can give the same attack two chances.

See [Combat events (API 3)](EVENTS.md#combat-events-api-3) in the events reference.
