# BSX game events reference

What each BSX game event proves, when it arrives and the IDs it needs. The [BSX guide](README.md#game-events) has the event table and how to subscribe.

## A save load no plugin misses (API 2)

Normal plugins load `Delay` seconds after the game starts (20 by default). A startup mod such as Crimson FastLoad can load the save before that, so a plugin that subscribes to `BSX_EVENT_SAVE_LOAD` in `bsx_plugin_load` used to miss the first load. BSX handles this in two steps:

1. **Early hook.** In the early phase (from `InitializeASI`, before the game reads its archives), BSX hooks `SaveGame::LoadSlot` (ID 41) and remembers the slot key and argument of every save load, even with no subscriber yet. It does this only when at least one plugin in `BSX/plugins` is built for API 2 or later. `bsx.log` says `event 3 goes on before plugins load`. To turn it off, put `EarlySaveLoad=0` under `[BSX]` in `BSX/bsx.ini`; then the hook is placed on the first subscription.
2. **Replay.** When a plugin built for API 2 or later subscribes to `BSX_EVENT_SAVE_LOAD` after a save has loaded, it gets the most recent load once more: on the game thread, at a later `FRAME`, after its `bsx_plugin_load` has returned. That copy has `BSX_EVENT_FLAG_REPLAYED` set in `bsx_save_load_event.flags`. A live load is never flagged.

What to rely on:

- Each subscription gets at most one replay, and only of a load it has not already received live. If a new load reaches it first, the replay is dropped.
- Unsubscribing, or the plugin being switched off, before that frame cancels the replay. Plugins built for API 1 never get one.
- The replay needs `FRAME`. If BSX can't hook `Game::Update`, the subscription still works, the replay is skipped and `bsx.log` says `the last save load is not replayed: no FRAME event`.
- Read `flags` only when `bsx->api_version` is 2 or later. An older BSX leaves that field unset.
- A replay is a late observation of a load that already started, not a new load. The game may already be in the world. Use `BSX_EVENT_SAVE_LOADED` to learn when the world is ready.
- **`SAVE_LOADED` and a save queued before plugins load.** `SAVE_LOADED` is not replayed, so its completion observers must already be in place when a startup mod queues the save. With `EarlySaveLoaded=1` (the default) under `[BSX]` in `BSX/bsx.ini`, BSX places those observers in the early phase when an API-2-or-newer plugin is present (`bsx.log` says `event 6 goes on before plugins load`). With `EarlySaveLoaded=0`, they go on at the first `SAVE_LOADED` subscription and miss a save that was queued earlier. Those observers hook `LoadingManager::QueueRequest`, `LoadingManager::Update` and `Game::Update` before other mods start: an older Crimson FastLoad release whose startup checks read the live bytes directly (before FastLoad #18, which reads them through `cdal_read_original`) logs `loading queue instruction check failed` and never loads the save. **With such an older FastLoad, set `EarlySaveLoaded=0`**, or update FastLoad.

## World readiness (API 3)

`WORLD_READY` (9) is a **preview**. It turns on when a plugin or script subscribes to it;
`WorldReady=0` under `[BSX]` in `BSX/bsx.ini` keeps it off, and subscribing then returns
`BSX_E_UNAVAILABLE` with the reason in `bsx.log`. A native plugin requiring
this event sets `min_api_version = 3`. API 3 was released with BSX 0.3.0 and
includes this addition. API-1/2 plugin layouts and events 6-8 stay unchanged.

1. Subscribe before the load completes. There is no replay. Opt-in installs the
   observers during BSX's early phase when an API-2-or-newer plugin is present,
   even with `EarlySaveLoaded=0`; use a FastLoad version compatible with early
   hooks. A late subscription only observes future deliveries.
2. By default, save loads emit once at the **first eligible FRAME after SAVE_LOADED was dispatched**
   for that generation, before FRAME subscribers. The existing save/follow-up
   request correlation is reused. An intermediate save request does not emit
   WORLD_READY before SAVE_LOADED. Retry readiness for at most 120 following
   FRAME boundaries (about two seconds at 60 FPS; this is a frame limit, not a
   wall-clock timer). The actor must still match the saved identity. A replacement
   request cancels the pending event. If no eligible frame occurred, the next
   boundary drops it and logs `WORLD_READY gave up: readiness was not established
   within 120 frames after SAVE_LOADED` once. Later readiness cannot revive it.
3. Other loads emit once per observed request at the first eligible FRAME after
   a post-Update terminal edge: progress at its terminal value (ID 775), no
   blocking actors, and native completion property true. They additionally require
   successful field entry for the current controlled/local actor, closed observed
   loading roots, no loading-control reasons, and input and camera witnesses from
   this request in the current or preceding frame. Stale or mismatched witnesses
   do not count. Title requests (such as selector 2), unknown request selectors,
   and attachment to an already loaded world never emit it. No native finish or
   selector alone establishes playability.
   With `[BSX] SplitActorWorldReady=1` (default off), the primary actor may
   differ from the controlled actor. BSX must verify local ownership twice
   and observe field entry for one of the two actors. Fresh input and camera
   must still belong to the controlled actor. Use `CompletionTrace=1` to
   inspect the witnesses and reason for a delay.
4. Check `struct_size` and copy scalars during the callback. The API-2 reserved
   prefix stays at its original offsets; API 3 appends the last two fields:

   | Field | Meaning |
   |---|---|
   | `generation` (`uint64_t`) | Same request counter as SAVE_LOADED; skipped/cancelled requests can leave gaps. |
   | `actor` (`void*`) | Controlled actor, borrowed identity only. |
   | `requested_stage` (`uint32_t`) | Copied selector of the final request, not progress or the manager's possibly rewritten selector. |
   | `follows_save` (`uint32_t`) | 1 after SAVE_LOADED, 0 for a non-save request. |

Runtime acceptance requires an exact CDAL database match, stored required IDs
and original-instruction witnesses. Along with the completion IDs, `WORLD_READY`
requires `LoadingRequest::Stage` (199), `LoadingManager::CompletionProperty`
(246) and `LoadingManager::CompletionPropertyValue` (395), resolving the property
byte through CDAL rather than hardcoding an offset. A missing ID disables
`WORLD_READY` with the named requirement in its reason while completion events
6-8 stay independent. Lua accepts `bsx.on('world_ready', fn)` with copied
`generation`, `requested_stage` and `follows_save` fields; see
[Lua events](lua/README.md#available-lua-functions).

### Experimental character recovery

A saved character can briefly gain control before the loader restores Kliff.
`SAVE_LOADED` still reports the native save completion. The following
experiment changes when subscribers first receive `WORLD_READY`.

1. For a test build, enable `CDAL_BUILD_BSX_FOCUS_RECOVERY=ON` with MSVC
   x64, CDAL hooks, tools and BSX. The default build omits the plugin.
   The `FocusLoadTrace` target defines `CDAL_SHARED` so its startup checks
   use the game’s initialized `cdal.dll`. Recovery also needs an exact database
   match and a reviewed transfer call and actor layout. If startup reports
   `unverified transfer ABI or layout`, leave recovery off. A working
   character switcher and a ready CoSave cannot establish those checks.
2. With the game closed, use the matching `BSX.asi` and place just
   `FocusLoadTrace.dll` in `BSX/plugins`. Enable `WorldReady=1` and
   `SplitActorWorldReady=1` in `[BSX]`. Use a spare save. To disable
   recovery, set `Enabled=0` under `[Recovery]` in `FocusLoadTrace.dll.ini`.
3. Before testing a manual title load, check the Focus Load Trace startup
   line for `Automatic=1`, `ManualTitle=1` and `FirstReady=1`. Only a witnessed reset
   can hold the initial notification. The plugin checks three fresh frames
   before requesting a single native transfer. A transfer may move the
   character. It cannot guarantee the original saved coordinates.
4. The initial hold lasts at most two seconds within the original 120-frame
   retry window. A matching transfer must then pass normal non-save readiness
   checks. Its public notification carries the actual actor, final request
   selector, original save generation and `follows_save=1`. The internal
   request counter still advances. Another load cancels the association.
   If a transfer cannot be requested, the game may stay on Kliff.

## Additional events and player comparison (API 2)

1. Declare `min_api_version = 2` when relying on these additions. API-1 plugins remain supported. Check every subscription result independently: missing IDs, non-executable sites or a failed hook return `BSX_E_UNAVAILABLE` with a reason diagnostic. An unreadable receiver or payload, or a battle value that is not 0 or 1, logs once, switches off only that event and refuses later subscriptions. A swap receiver of another class is only skipped (32 in a row switch the event off). The native call always runs.
2. Events 10-15 run **before** the native function on its calling thread. They do not promise success or a particular game-thread identity. The title event repeats every title tick. Item-use events are not exclusive to the quick-slot UI; the 64-bit amount is copied unchanged and `use_parameter` remains opaque. Neither output pointer is read. A movie payload copies at most 511 narrow path bytes plus NUL, with `path_truncated` when longer; the encoding is passed through as the game's raw narrow string. Copy data during the callback and keep callbacks short.
3. For `EQUIP_APPLIED` and `UNEQUIP_APPLIED`, check `struct_size >= offsetof(bsx_equipment_applied_event, player_flags) + sizeof(e->player_flags)` before reading `player_flags`. `BSX_PLAYER_KNOWN | BSX_PLAYER_CONTROLLED` means the payload actor matched the borrowed actor read at dispatch; `BSX_PLAYER_KNOWN` alone means a different actor; zero means unknown. The helper reads `WorldSystem::sInstance` once, then the pointer members named by IDs 193 and 194, with fault and overflow guards. Null/unreadable data can recover on later events. Missing IDs log once and leave the comparison unknown. The API-2 capture/filtering, hook placement and delivery rules are unchanged. The helper stays internal: the existing services API requires a successfully loaded plugin owner.
4. `LOAD_REQUEST.requested_stage` comes from the request via ID 199; `previous_stage` comes from the manager via ID 200 **before** the native call. Treat both as raw selectors. `QueueRequest` copies the request selector into the manager and separately initializes loading progress (ID 248), while `Update` reaches the terminal progress value (ID 775) separately. A requested selector is not proof of a playable world. **WORLD_READY has a separate API-3 opt-in producer**, combining the post-Update terminal edge with readiness witnesses; see [world readiness](#world-readiness-api-3). The separately gated STAT_CHANGE preview is described below.

A readable borrowed actor is not a lifetime guarantee or a readiness witness, and before-call request observations do not prove visible UI state, thread identity or a completed action.

## After-call events (API 3)

1. Build against the API-3 header. Set `bsx_plugin_info.api_version = BSX_API_VERSION` and `min_api_version = 3` (zero also requires the declared version). An API-2 loader rejects this plugin before `bsx_plugin_load`, with the required/current versions in its log. An API-2 plugin loads unchanged on API 3. No interface fields or existing event layouts changed. If a plugin deliberately declares minimum 2 for optional support, check `bsx->api_version >= 3` before subscribing to an after event; older loaders report `BSX_E_UNKNOWN_EVENT` for those numbers. Do not treat an API-2 loader as an after-event provider.
2. Subscribe normally, for example `bsx->subscribe(bsx->self, BSX_EVENT_EQUIP_AFTER, on_event, user)`, and check the result. Missing IDs, a non-executable site, an invalid equipment vtable or an unchecked executable returns `BSX_E_UNAVAILABLE` for that event. The database must match the executable exactly, every required ID must have a stored value, and the typed entry must occur in that build's `checked_ids` list.
3. Each event installs its own typed `cdal::hooks::FunctionHook` on first subscription, through the resolved CDAL ID address, owned by `BSX` at priority 1000. Like the request hooks, it stays installed after unsubscribe; dispatch then has no subscribers. No return address is replaced and no notify thunk implements an after event. All parameters, including the fifth equip parameter and four item-use stack parameters, are forwarded exactly. Ordinary capture/dispatch uses stack payloads and the existing allocation-free, lock-free subscriber snapshot; diagnostic/fault recovery is exceptional work.
4. The callback runs on the native caller's thread after the next hook/original returns normally, before this detour returns its unchanged result. It includes failure results. A lower hook may substitute a result or skip native work, so this describes the returned chain call. A higher hook may skip BSX entirely. Native exceptions unwind normally and send no after event; plugin callback exceptions use the existing fault guard and stop that plugin while the native result still returns. Concurrent and recursive calls are possible. Unsubscribe cancels pending delivery and drains active callbacks under the existing rules.
5. Scalar inputs and the bounded movie path are copied **before** calling the chain. `result` is copied from the actual returned pointer afterward (or from AL for the movie bool); `native_result` is a borrowed identity, never a pointer to retain or modify. The item-use auxiliary pointer is forwarded without reading its unknown layout. The loading event copies the manager selector after return. The void battle setter has no success code. Unreadable capture/result memory switches off only that after event, and equipment receivers use the existing skip/32-mismatches rule. These guards leave the original call running.
6. No after event is replayed, deferred to FRAME, filtered to the controlled player or deduplicated. Save/equipment request success does not certify world readiness or a completed slot change. Movie-open success is not playback completion. Keep using completion events 6-8 for their separate contracts; their hooks and timing are unchanged.

Lua API 3 also binds events 16-24 (`stat_change`, `save_load_after` ... `battle_state_after`), copying scalars only through the Lua host's bounded FRAME queue ([Lua table](lua/README.md#stat-and-after-call-events-lua-api-3)). Event 22 (`quick_slot_use_after`) confirms normal return including failure paths, with no actor identity or consumption guarantee; approved scripts can also call [game.request.use_item](lua/README.md#item-use-requests-lua-api-3).

Native signatures (`p` is pointer, `u16`/`u32`/`u64` integer width, `i32*` returned result pointer; stack offsets in hex relative to native entry; `FRAME_AFTER` and `TITLE_SCREEN_AFTER` are omitted):

| ID / event suffix | Native signature, including all parameters |
|---|---|
| 41 / SAVE_LOAD_AFTER | `u32* (p, u32*, const u64*, u32)`; 4 register args |
| 34 / EQUIP_AFTER | `i32* (p, i32*, u16, u16, u16)`; arg 5 at entry RSP+28 |
| 35 / UNEQUIP_AFTER | `i32* (p, i32*, u16)`; 3 register args |
| 39 / LOAD_REQUEST_AFTER | `void (p, const void*)`; 2 register args |
| 101 / WEAPON_SWAP_AFTER | `i32* (p, i32*, u16, u16)`; 4 register args |
| 126 / QUICK_SLOT_USE_AFTER | `i32* (p, i32*, p, u16, u16, u64, u16, p)`; args 5-8 at entry RSP+28/+30/+38/+40 |
| 58 / MOVIE_AFTER | `bool (p, const char*)`; 2 register args, AL result |
| 80 / BATTLE_STATE_AFTER | `void (p, u8)`; 2 register args, DL bool bits |

## Stat observations (API 3)

Accumulated-input receiver ID 348 bypasses the ID-10 entry hook, so a missing `STAT_CHANGE` is not evidence that a stat change did not occur, and any `STAT_CHANGE` callback is before-call evidence rather than application completion. Lua `game.stats.add` refuses by default (`[Lua] ServerCommands=0`; see [Changing the game](lua/README.md#changing-the-game)).

`STAT_CHANGE` (16) is a **preview** that can run on a background game thread. It turns on when a plugin or script subscribes to it. `[BSX] StatChange=0` in `BSX/bsx.ini` keeps it off: subscription then returns `BSX_E_UNAVAILABLE` and logs `switched off in bsx.ini ([BSX] StatChange=0)`, and no ID lookup or hook is installed for this event. Until something subscribes, nothing is installed either. Missing IDs or hook conflicts also return unavailable with their own reason.

The 48-byte x64 payload contains `struct_size`, `source_kind`, `stat_container`, `uint16_t stat_id`, `int64_t delta`, `source_raw` and `source_actor`. It is a synchronous **before-call** observation on the native caller's thread, including zero-delta requests. Native delta units do not establish damage actually inflicted, success or the output pointer's value. Keep callbacks short and safe for concurrent calls; pointers are borrowed for the callback only.

ID 10 callers pass an actor identity or null, not a context whose `+0x68` is an actor (common actor `+0x68` leads to components, ID 195). The decoder only reads the source's primary vptr: exact matches to IDs 6/62/83/203 yield `BSX_STAT_SOURCE_ACTOR` (1) and `source_actor == source_raw`; null yields `BSX_STAT_SOURCE_NULL` (0); other non-null/unreadable pointers yield `BSX_STAT_SOURCE_UNKNOWN` (2) and a null decoded actor. Unknown can be a legitimate actor subclass. Never follow `source+0x68` or call game code to decode an owner.

`StatChangePlayerOnly=1` additionally requires IDs 1/193/194/195/197/198, walks the controlled-character stat-container chain with guarded reads, and sends only matching **target** containers. It does not filter by attacker/source. An unavailable/changing player chain suppresses the observation while forwarding the native call. `StatChange` defaults to 1 (on when a plugin subscribes) and `StatChangePlayerOnly` defaults to 0. Normal host dispatch allocates nothing and takes no locks; plugin callbacks and the diagnostic logger can add their own cost. All eleven native arguments, native return and output writes pass through unchanged.

## Completion events (API 2)

1. Rebuild with the current `bsx.h` and declare `BSX_API_VERSION` in `bsx_plugin_info`. API-1 plugins still load with unchanged event numbers, payloads and interface layout. A plugin requiring API 2 is refused by an API-1 loader.
2. Subscribe to the completion events you need and check each result. They share readiness observers and one FRAME hook; insertion and removal hooks are installed independently. A partial common-hook installation is rolled back. Their owner is `BSX`, priority 1000, just like the existing hooks.
3. Keep callbacks short and copy any needed scalar fields. Notifications are dispatched on the next FRAME boundary, before FRAME subscribers, after the native call returned. A new loading request invalidates old captures and queued notifications. Actor and component pointers are borrowed identities, not objects to retain and dereference later.
4. Use `examples/hello_bsx.c` to trace them: it logs `save loaded: generation ...`, `equip applied: generation ...` and `unequip applied: generation ...` to `BSX/bsx.log`.
5. If an event never fires, put `CompletionTrace=1` under `[BSX]` in `BSX/bsx.ini` and run again. Every 300 frames, and at each new load, `bsx.log` gets a `completion trace` line. It gives each observer's `calls/kept` and `drop` (the reason code of the last call it ignored) and the save-loaded state: the generation, whether loading is finished, the pending save, the field-entry actor, open loading screens, and the last input and camera frames. Set it back to `0` afterwards.

`SAVE_LOADED` requires the exact save-specific queue invocation, successful field entry for the loading manager's local actor, a returned loading update at terminal state with its loading-block list empty, no loading control reason on the controlled actor, all observed loading roots closed, and fresh input and camera-output witnesses for that controlled actor. The save load's one follow-up loading request on the same manager belongs to the save, so the pending save carries over to it; any later request starts a new load. The input witness is the native input gate reading player movement with the input block flag clear. It fires once per observed save generation. Fast travel alone does not identify a save, and subscribing after a load does not replay it. Subscribe before starting the load to observe it.

Equipment notifications require a zero native result, the same controlled actor/component/storage before and after the call, and a real slot change (optionally observed alongside `ClientEquipSlotActorComponent::EquipAck`, ID `6139`). Removal copies the old record before native array compaction. Ordinary inventory-menu input blocking does not erase already established world readiness. These are per-slot changes, so one action may yield several events. `cause` is always `BSX_EQUIPMENT_CAUSE_UNKNOWN`: these events do not prove physical player input or exclude every later resynchronization. `item_word0` is an opaque copied word, not a confirmed stable item ID.

Completion events require an exact CDAL database for the running executable with their required IDs stored; they return unavailable elsewhere even if signatures resolve (`completion layouts not checked for this executable`). A UI control whose callback list or script chain BSX can't read is skipped as not a loading screen, with one warning in `bsx.log` (the first one only). A full observation buffer stops completion notifications and logs one error; legacy events continue. The combined witnesses do not establish that a rendered frame has already appeared on screen.

## Request-event sanity checks

The existing event table uses generated `cdal/ids.h` names. Before installing a legacy hook, BSX requires its IDs and checks that its resolved site is executable. `EQUIP` and `UNEQUIP` also require `CDAL_ID_pa_ClientEquipSlotActorComponent_vftable` and a readable vtable with an executable first entry (plus optional `EquipAck` `6139` for completion tracking). Each request then checks the receiver's first pointer against that vtable (`WEAPON_SWAP` does the same). A call with an unreadable receiver or another vtable is skipped: plugins don't get it, the game's function still runs, and `bsx.log` says so once. Only 32 such calls in a row, with no expected receiver in between, switch that event off for the session; later subscriptions then return `BSX_E_UNAVAILABLE`. SAVE_LOAD similarly rejects an unreadable key instead of publishing a fabricated zero. These checks do not change completion-event hooks or add events.

## Key events and hotkeys (API 3)

`BSX_EVENT_KEY` (25) delivers `bsx_key_event` before FRAME subscribers on the
first FRAME thread. Require `min_api_version = 3` and check subscription results.
`[BSX] Keys=1` in `BSX/bsx.ini` defaults on because observation forwards every
message unchanged and never registers Raw Input or reserves a system hotkey.
Set `Keys=0` to refuse KEY/hotkey requests with `BSX_E_UNAVAILABLE`. The shared
observer starts only when requested. With no requests, no window hook is installed;
once attached, it remains a forwarding observer until window destruction.

Installation waits for one visible, unowned, non-tool process window with a
client area of at least 320 by 240, or the overlay's exact swap-chain HWND.
Ambiguous windows leave it waiting. A temporary thread-specific `WH_GETMESSAGE`
hook schedules `SetWindowSubclass` on the window's own thread, then is removed
on FRAME. It never sends a blocking message, waits for the window, creates a
dummy window, or touches game input memory. The subclass forwards via
`DefSubclassProc` and is removed on destruction; discovery can attach a replacement.
A successful subscription can precede attachment. Check `bsx.log` for
`keys: passive window observer attached hwnd=... on thread ...; delivery on FRAME` and
`keys: callbacks bound to FRAME thread ...`. No key data is logged automatically.

The payload consists of u32 fields: `struct_size`, `virtual_key` (Windows VK),
`scan_code` (message bits 16-23), `down`, `repeat` (bit 30 on downs), `modifiers`,
`repeat_count` (bits 0-15), and `flags`. Modifier bits are `BSX_KEY_MOD_CTRL=1`,
`ALT=2`, `SHIFT=4`, `WIN=8`, sampled with `GetKeyState` on the window thread after
the transition; left/right variants are combined. `BSX_KEY_EXTENDED=1` marks bit
24. This is a keyboard observation, not text, an action binding or a physical
device identity. Another subclass may consume a message before it reaches BSX.
There is no Raw Input keyboard polling or replay.

**Controller buttons** (`[BSX] Gamepad=1`, default 0, needs `Keys=1`): BSX reads up to
four controllers with `XInputGetState` (from `xinput1_4.dll`, else `xinput1_3.dll` or
`xinput9_1_0.dll`) once per FRAME, only while a plugin wants keys and only while the
game window is in front. Each change arrives as a KEY event with `BSX_KEY_GAMEPAD` in
`flags`, `virtual_key` a Windows `VK_GAMEPAD_*` code (`0xC3` A to `0xDA` right stick
left), `scan_code` the controller index 0..3, `modifiers` 0 and no repeats. Triggers
count past 30 of 255, stick directions past half deflection. A hotkey with that VK and
no modifiers fires on the press. Focus loss and a disconnected controller release its
held buttons; a missing controller is asked again after 120 frames, because reading a
missing one is slow. `bsx.log` says `gamepad: XInput buttons are KEY events...` or
`gamepad: off: <why>`. Reading controllers this way does not take input from the game,
and BSX cannot tell what the game itself does with the button.

The producer queues up to 256 scalar records without allocating or waiting for
the consumer. Focus loss, deactivation and window destruction discard pending
keys. Overflow/contention also discards pending records and logs at FRAME.
Keys are observed only while the game window has focus. If BSX attaches while
another window is in front and the game later comes to the front without an
activation message, the first key that arrives while the game window is the
foreground window restores focus, so keys (F10 included) are no longer dropped
until the next alt-tab.
At the next drain, previously delivered held keys receive synthetic ups with
`BSX_KEY_RESET=2`, zero modifiers/repeat counts, followed by a RESET marker with
VK 0. Clear any held-key state on that marker. A reset also invalidates an older
drain snapshot. No callbacks run at the window, and reentrant/wrong-thread FRAME
calls cannot drain keys. Input may wait while FRAME is paused.

For a shortcut, include `bsx/hotkeys.h` and get `BSX.Hotkeys/1`:

```c
const bsx_hotkeys_service_v1* keys =
    (const bsx_hotkeys_service_v1*)bsx->get_service(BSX_HOTKEYS_SERVICE);
uint64_t token = 0;
if (!keys || keys->struct_size < sizeof(*keys) || keys->api_version != 1 ||
    !keys->register_key || !keys->remove) return 0;
bsx_result result = keys->register_key(bsx->self, 0x74 /* VK_F5 */,
    BSX_KEY_MOD_CTRL, on_key, user, "my shortcut", &token);
/* Check result. on_key is a bsx_event_fn receiving KEY / bsx_key_event.
   Before freeing user state: keys->remove(bsx->self, token). */
```

Matching requires exact modifiers and a non-repeat down; holding the key does
not retrigger it. Conflicts return OK, log both owners/labels, and both callbacks
still fire. Registration order determines callback order. The optional label is
copied (at most 128 bytes); each native plugin may have 128 hotkeys. `remove`
cancels pending snapshots and waits for this plugin's other-thread callbacks,
like `unsubscribe`. A worker removing a hotkey waits even for callbacks that
are themselves removing a subscription. Same-thread removal is supported.
It returns NOT_FOUND for
an absent/foreign token, ARGS for invalid arguments. Raw `unsubscribe(KEY, fn)`
does not remove hotkey registrations. Load failure or callback shutdown removes
all of the plugin's registrations. Callback code still needs to return quickly.

The overlay now requires API 3 and uses this service for its toggle in both DX12
and ReShade paths. Standalone ImGui input handling uses the same subclass and
retains its existing keyboard/mouse blocking while open. Passive key callbacks
still see observed input while the overlay is open; authors must avoid unwanted
shortcuts during typing. With the overlay closed, its toggle key also reaches
the game. Keys=0 leaves the overlay off with an explanatory status.

## Combat events (API 3)

API 3 adds `BSX_EVENT_HIT=26`, `BSX_EVENT_DEATH=27` and `BSX_EVENT_REVIVE=28`. KEY uses event 25. Set `min_api_version = 3` in native plugins and check each subscription result. Existing API-1/2 event numbers, structs and interface fields retain their positions.

1. Nothing to switch on: the events turn on when a plugin subscribes. `CombatEvents=0` under `[BSX]` in `BSX/bsx.ini` keeps them off; subscription then returns `BSX_E_UNAVAILABLE` with a reason in `bsx.log`, without combat ID lookups or hooks.
2. Subscribe to the events you need. An exact database match, stored required IDs, checked-ID approval for the combat entry/read-scope/revive contracts, FRAME/lifecycle observers and CDAL hook installation must all succeed. Missing requirements fail closed. No game addresses are supplied by plugins.
3. Copy the payload during the callback. Keys are transient 32-bit identities, not pointers or persistent save identities. Do not resolve them later without the native ownership contract.

| Event / payload | Client observation | Fields beyond `struct_size` |
|---|---|---|
| HIT / `bsx_hit_event` | ID 381 after normal chain return; a target-result observation, including paths that skip reaction | `attacker_key` (0 unknown), `target_key`, `skill_key` (definition, not weapon), `sequence`, `generation`, `producer_thread` |
| DEATH / `bsx_death_event` | ID 387 after zero native result and a sampled not-dead to dead transition | `actor_key`, `source_key` (raw notification key; 0 unknown), shared sequence/generation/thread fields |
| REVIVE / `bsx_revive_event` | ID 391 after zero native result and a sampled dead to not-dead transition | `actor_key`, shared sequence/generation/thread fields |

Typed CDAL detours forward all arguments and return values, including death's three stack arguments. Captures hold a native read scope only while copying the borrowed actor's key/dead byte; no scope survives into the original chain or callbacks. The queue contains no pointers and allocates nothing on the producer path; see [combat mapping](../docs/research/COMBAT_MAPPING.md#implemented-opt-in-subset-api-3) for background on the hooked sites.

**Delivery:** client realm does not establish the producer's OS thread. Every observation is queued to a later FRAME before FRAME subscribers, including native subscribers; Lua runs on its bound FRAME thread. `producer_thread` identifies the original caller. `sequence` orders accepted enqueue attempts across the three event types. `generation` is a local cancellation epoch, not WORLD_READY's generation. Save/load-request entries and title ticks cancel pending and in-flight old-epoch captures; save replays do not reset it. A callback already admitted may finish. No synthetic replay is sent to late subscribers.

Storage is bounded to 256 queued records and 1024 tracked actor keys per epoch. Contention, capacity or unreadable captures drop observations and log the loss on FRAME. Tracking never evicts an actor to invent another transition. Death and revive require both native sites so either can rearm tracking even when only one event is subscribed. Repeated notifications and already-dead first sightings are suppressed. This can miss deaths marked earlier by HP handling, transitions whose sampling failed, or reused keys within an epoch.

Cleared dead state does not prove full alive state, relocation or regained control. Damage, weapon, critical/block/parry flags and credited-killer identity are omitted. `source_key` is not killer credit; no native BSX C `KILL` or `RESPAWN` event is implemented (BSX Lua API 8 adds a Lua-level `kill` event). BATTLE_STATE, STAT_CHANGE, after events, WORLD_READY and stat-mutation permissions keep their separate contracts.

Approved Lua API 3 scripts also get `game.request.equip` and `game.request.unequip` ([equipment requests](lua/README.md#equipment-requests-lua-api-3)), which call the client builders on the main thread and confirm queuing through a same-thread observer on the shared sender (ID 335). Native queue acceptance and `EQUIP_APPLIED`/`UNEQUIP_APPLIED` remain separate observations, and completion events can also reflect restoration or other requests.
