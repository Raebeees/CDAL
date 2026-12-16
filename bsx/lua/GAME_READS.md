# BSX Lua game reading helpers (Lua API 3)

The Lua API 3 helpers that read the game: inventory and equipment snapshots, item and stat names, the world readings, player state flags, definition browsing and positions. Each section lists the IDs a script declares in `needs_ids` (`lua-check --fix-ids` adds them) and every reason a call can return instead of a value. The [BSX Lua guide](README.md#available-lua-functions) has the other functions.

## Lua API 3: inventory and equipment snapshots

API 3 adds `game.inventory.list(limit)` and `game.equipment_snapshot()`. Both work without Changes approval, on the bound FRAME thread, in scripts with the declared IDs below. They return a copied Lua array or `nil, reason`; they expose no game pointers and make no native calls. The interactive console refuses these helpers because it has no script manifest or lifecycle subscriptions.

| Call | Copied fields in each occupied record | Bounds |
|---|---|---|
| `game.inventory.list(limit)` | `bucket` (external tag), `index` (zero-based slot within that bucket), `row`, `count`, optional `instance_id` | Default limit 256; integer 1-4096. Traverses at most 256 buckets and 4096 total slots, including empty slots. |
| `game.equipment_snapshot()` | `slot_tag` (actor-relative), `index` (zero-based equipment-array index), `row`, `count`, optional `instance_id` | At most 256 records, capacity at most 4096; duplicate occupied tags refuse. |

`row` is the u16 definition ordinal, not an external ItemKey. Empty rows (`65535`) and nonpositive amounts are omitted. `count` is an exact signed-64-bit decimal string. `instance_id` copies the native unsigned-64-bit **ItemNo** as a decimal string; the constructor's unassigned `UINT64_MAX` value omits the field. Do not identify an item by row alone, and note that persistence of `ItemNo` across save/load is not guaranteed. There is no inferred inventory origin for equipped items: equipment records have no `bucket`, and their `index` is not an equip-request inventory index.

The array also has `actor_key`, `generation` (an opaque decimal string) and `truncated`. The generation belongs to this script's observations, changes on detected player/root replacement and receipt of save/load/title lifecycle events, and is **not** the BSX APPLIED event's generation or an inventory content version. Compare both generation and item contents before using old selections. Retaining/editing a returned table cannot mutate the game. Reload discards the script's observations.

The helpers reuse the equipment request's checked player/type/vtable/component-owner path, then copy the full bounded arrays twice and recheck the roots. Changed scalars, pointers, lengths, tags or generations refuse without retry. Array readability is preflighted once per span, with an exception guard on every copy and the existing per-callback region cache. This detects witnessed changes; it is not an atomic snapshot or a native ownership lease and cannot rule out an unobserved change-and-revert. Only the controlled actor's own inventory is read, with no storage selection, lazy loading or native item copying. Required SAVE_LOAD, SAVE_LOADED, LOAD_REQUEST and TITLE_SCREEN subscriptions are installed on first use; unavailable lifecycle events refuse.

Declare these common names in `needs_ids`: `WorldSystem::sInstance`, `WorldSystem::ActorManager`, `ClientActorManager::ControlledActor`, `pa::ClientActorManager::vftable`, `pa::ClientNormalInGameActor::vftable`, `pa::ClientChildOnlyInGameActor::vftable`, `Actor::Key`, `Actor::Components`, `ActorComponents::Equipment`, `pa::ClientEquipSlotActorComponent::vftable`, `InventoryItem::Row`, `InventoryItem::Amount`, `InventoryItem::ItemNo`.

- Inventory additionally requires `ActorComponents::Inventory`, `pa::ClientInventoryActorComponent::vftable`, `InventoryHolder::Buckets`, `InventoryHolder::BucketCount`, `InventoryBucket::SlotCount`, `InventoryItem::Stride`, `InventoryBucket::Tag`. The read-only [inventory_dump manifest](examples/inventory_dump/script.json) is a complete list.
- Equipment additionally requires `CommonEquipSlotActorComponent::StorageOffset`, `EquipmentSlotRecord::Stride`, `EquipmentSlotRecord::SlotTag`. The [outfits manifest](examples/outfits/script.json) declares both snapshots and the unchanged request dependencies.

Missing declarations return a reason; unresolved declared IDs prevent script loading.

## Lua API 3: read snapshots

BSX Lua also exposes the following read helpers. Select `"lua_api": 3` (or higher) and declare the names in the table in `needs_ids` (note that `DefinitionRow::InternalName` stays in `needs_ids` even on builds where its valid value is 0). No change approval is needed. All failures return `nil, reason`; missing declared IDs disable the script at load, while an undeclared ID names itself when the helper is called. API 1/2 retain their previous surface. In API 3+, `game.stats` is always a callable table: `game.stats(actor)` still works, `.read` is present, and `.add` exists only with Changes approval.

| Call | Result and limits | `needs_ids` |
|---|---|---|
| `game.item_name(row)` | Copied internal narrow name, such as `Money_Copper`, from an already cached row. Integer row ordinal 0..65534; at most 256 bytes. No localization or lazy load. | `ItemInfoManager::sInstance`, `pa::ItemInfoManager::vftable`, `ItemInfoManager::sEmptyRow`, `DefinitionTable::Capacity`, `DefinitionTable::CachedRows`, `DefinitionRow::Key`, `DefinitionRow::InternalName` |
| `game.item_display_name(row)` | Copied localized UTF-8 display name (such as `Copper`) resolved from the cached `LocalizationStringBase*` provider at `ItemInfo::DisplayName` (+0x00 -> +0x18 pool offset) in `Localization::sTextPoolManager`. Returns `nil, reason` if empty/unloaded. | The seven item-name IDs plus `ItemInfo::DisplayName`, `Localization::sTextPoolManager` |
| `game.item_info(row)` | `{row, key, name, max_stack, max_durability, category_row, item_type[, display_name]}`. `key` is the serialized numeric key, distinct from the input row ordinal. `max_stack` is a signed decimal string; the other numeric fields are exact numbers. `display_name` is included when loaded and `ItemInfo::DisplayName` + `Localization::sTextPoolManager` are declared. | The seven item-name IDs plus `ItemInfo::MaxStackCount`, `ItemInfo::MaxDurability`, `ItemInfo::CategoryRow`, `ItemInfo::ItemType` (optional `ItemInfo::DisplayName`, `Localization::sTextPoolManager`) |
| `game.character_name(row)` | Copied internal narrow character name (such as `Kliff`) from an already cached `CharacterInfo` row. Integer row ordinal 0..65534; at most 256 bytes. | `CharacterInfoManager::sInstance`, `pa::CharacterInfoManager::vftable`, `CharacterInfoManager::sEmptyRow`, `DefinitionTable::Capacity`, `DefinitionTable::CachedRows`, `DefinitionRow::Key`, `DefinitionRow::InternalName` |
| `game.stat_name(id)` | Copied internal name from the already cached StatusInfo row; integer compact ordinal 0..65534, independent of the serialized row key; the same 256-byte string limit applies. A null cache slot means unloaded, not nonexistent. | `StatusInfo::sTable`, `DefinitionTable::Capacity`, `DefinitionTable::CachedRows`, `DefinitionRow::Key`, `DefinitionRow::InternalName` |
| `game.time()` | `{day, hour, minute, second, millisecond, day_mod_7, progress_multiplier}` from the inline **client** FieldTime snapshot. Day is an unsigned counter with an unknown epoch. Calendar fields are already decoded; no native conversion or clock is called. Hour/minute/second/millisecond and day-modulo-seven must be normalized. | `FieldTime::sClientTime` |
| `game.items.find(substring, limit, cursor[, ignore_case])` | A page of cached item `{row, key, name[, display_name]}` records and the next cursor, or `nil, reason`. Matches either `name` or localized `display_name` (when declared/loaded). Optional 4th boolean `ignore_case` switches to ASCII case-insensitive matching; no lazy load. | The seven item-name IDs above (optional `ItemInfo::DisplayName`, `Localization::sTextPoolManager`) |
| `game.stats.list(limit, cursor)` | A page of cached stat `{row, key, name}` records and the next cursor, or `nil, reason`. `row` is the compact ordinal, not the serialized `key`. | The five stat-name IDs above |
| `game.weather()` | `{rain_base, snow_base}` (finite raw climate floats before native attenuation), plus live `WeatherController` fields (`override_count`, `precipitation`, `humidity`, `cloudiness`, `wind_direction`, `wind_speed`) when `[Lua] SnapshotProvider=1` is active. | `WorldSystem::sInstance`, `WorldSystem::RenderManager`, `RenderManager::WeatherState`, `WeatherState::Resource`, `WeatherResource::Climate`, `Climate::RainBase`, `Climate::SnowBase` (optional `UiPhaseManager::OwnerRoot`) |
| `game.weather.dust_base_unclamped()` | A finite float32 sum of the two climate terms used at the start of the native dust getter. This is **before** its clamp and optional state-dependent maximum, so it may be negative or exceed 60; it is not final dust intensity. | `WorldSystem::sInstance`, `WorldSystem::RenderManager`, `RenderManager::WeatherState`, `WeatherState::Resource`, `WeatherResource::Climate`, `Climate::DustTermA`, `Climate::DustTermB` |
| `game.actors(max)` | **Enabled by default (`SnapshotProvider=1`; refuses when `SnapshotProvider=0`).** On `WORLD_READY`: returns a 1-based array of `{actor, key, controlled, kind, dead?, x?, y?, z?, distance?, yaw_deg?, character_row?, character_name?, faction?}` (controlled actor first, up to 256 captured) with `total`, `truncated`, `sequence`. Accepts integer `max` 1..256 (default 64). | `ClientActorManager::FindActorScope`, `ClientActorScope::Release`, `ReadLockScope::Acquire` |
| `game.focused_player()` | **Enabled by default (`SnapshotProvider=1`; refuses when `SnapshotProvider=0`).** On `WORLD_READY` and the game thread: returns one double-checked copied observation `{key, character_row, character_name?, display_name?, kind, split, sequence, generation, position = {x, y, z, yaw_deg?}}` for the character currently focused by `ClientUserActor` (for example Kliff, Damiane, or Oongka), or `nil, reason`. No raw pointers are exposed. | Host snapshot provider (`SnapshotProvider=1`; no extra `needs_ids`) |
| `game.world.map_marker()` | Copied last observed player custom waypoint pin `{x, y, z, marker_type, has_altitude}` captured passively via `pa::TrocTrCreateOrChangeSelfDestinationReq::Slot2_Callee_Check` (3036), or `nil, reason` until a pin is set (`"no map marker set yet"`). Clears when the player removes the pin or on save/load/title. | Host observer (`pa::TrocTrCreateOrChangeSelfDestinationReq::Slot2_Callee_Check`) |
| `game.world.time_scale()` | Current host-driven world speed multiplier (defaults to `1.0`) when `game.world.set_time_scale` (`FrameTimer::PrimaryScaleStore`, 1602) is installed. | Host scale hook (`FrameTimer::PrimaryScaleStore`) |
| `game.position(actor)` | **Enabled by default (`SnapshotProvider=1`; refuses when `SnapshotProvider=0`).** On `WORLD_READY`: returns `{x, y, z, yaw_deg?}` for any captured actor in the host snapshot, or `nil, reason`. Actor must be an exact positive numeric address. | The three actor-scope IDs above |
| `game.stats.read(actor, stat_id)` | **Enabled by default (`SnapshotProvider=1`; refuses when `SnapshotProvider=0`).** On `WORLD_READY`: returns `{stat_id, current, stored, max, base_max, override_max, remainder}` using a non-loading `StatusInfo` cache pre-check and non-blocking read lock under SEH. | The three actor-scope IDs above |
| `game.in_cutscene()` | **Enabled by default (`SnapshotProvider=1`; refuses when `SnapshotProvider=0`).** On `WORLD_READY`: returns `boolean` combining `GetCutsceneHandle` and `MOVIE`/`MOVIE_AFTER` depth, or `nil, reason`. | `ClientActor::GetCutsceneHandle` (on builds where it has no value, BSX reads through the stage reference, `Actor::CallTransformSyncSlot40`, `ClientSequencerStageManager::GetCutsceneHandle` and `ReadLockScope::Acquire` instead; the script still lists 334) |
| `game.player_position()` | Requires `SnapshotProvider=1` and `WORLD_READY`. Copied `{x, y, z, yaw_deg?}` world coordinates and yaw (degrees, from normalized `q_rel * q_loc`) of the controlled actor, including its inline relative frame and signed X/Z sectors, in game world units. | Focus checks as for `game.focused_player()`, `WorldSystem::sInstance`, `WorldSystem::ActorManager`, `ClientActorManager::ControlledActor`, `pa::ClientActorManager::vftable`, `pa::ClientChildOnlyInGameActor::vftable`, `Actor::Components`, `ActorComponents::TransformSync`, `pa::ClientTransformSyncActorComponent::vftable`, `CommonTransformSyncActorComponent::TransformSnapshot`, `ClientTransformSyncActorComponent::Owner`, `TransformSnapshot::RelativeFrame` |
| `game.camera_position()` | Copied `{x, y, z}` from the renderer's active-camera world-position cache. Requires a controlled player and non-null active camera; may lag the displayed frame or camera selection. | `WorldSystem::sInstance`, `WorldSystem::ActorManager`, `ClientActorManager::ControlledActor`, `pa::ClientActorManager::vftable`, `pa::ClientChildOnlyInGameActor::vftable`, `ViewRenderer::sInstance`, `ViewRenderer::CameraPosition`, `ViewRenderer::ActiveCameraReference` |

Definition, time and weather helpers require an exact CDAL database for the running executable with their IDs stored (when a build's definition table uses `DefinitionTable::RowEntries` and `DefinitionEntry::Row` instead of `DefinitionTable::CachedRows`, scripts can keep listing the manifest names below and BSX Lua resolves the updated entry layout automatically). Unknown builds and scan-only matches fail closed before layout reads. Definition capacities are bounded to 65,535; selected row pointers, keys, string storage and table roots are guarded and checked again. Time copies the 32 bytes twice and rejects detected changes. Weather rechecks its owner chain. These checks catch some concurrent changes; **they do not acquire ownership or make an atomic snapshot**. Use observations on the host's game-thread callbacks, copy results, and handle unavailable data during startup, loading and teardown. Raw client time can lag or differ from `FieldTime::GetTime`, which selects a TLS realm, applies field overrides and extrapolates; this helper does none of those operations.

### Additional world readings

1. Set `lua_api` to 3 and declare `FieldTime::sClientTime` for `game.time()`. Its `day_mod_7` is the stored day counter modulo seven, **not** a named weekday. `progress_multiplier` is the stored unsigned 16-bit multiplier used by the native getter to advance its progress counter; zero is valid. It is not the frame-timer scale or a universal displayed clock speed: nighttime and daytime use different progress conversions. The snapshot can be stale or replaced by a field override.
2. For dust, declare the seven names in its table row, including `Climate::DustTermA` (1330) and `Climate::DustTermB` (1331), and call `game.weather.dust_base_unclamped()`. Its declarations are independent of `game.weather()` so existing rain/snow scripts keep working. It checks all requirements before following a pointer, copies both terms twice, checks they and their sum are finite, and rechecks the world-to-climate pointer chain. A missing declaration, scan-only value, null/unreadable pointer, changed copy or nonfinite result returns `nil, reason`. No getter is called.
3. Treat either result as an observation. There is no lock or ownership lease; equal copies cannot detect every race or stale object. Wind, fog, cloud, temperature and a controlled-player region key/name are not exposed because their live scalar identity or ownership path is not established. No setter, native call or write is added.

```lua
local t, time_why = game.time()
if t then bsx.log('day modulo seven: ' .. t.day_mod_7 .. ', progress multiplier: ' .. t.progress_multiplier)
else bsx.log(time_why) end
local dust, dust_why = game.weather.dust_base_unclamped()
if dust then bsx.log('unclamped dust base: ' .. dust) else bsx.log(dust_why) end
```

When `[Lua] SnapshotProvider=0` is set explicitly, the four scope-dependent queries refuse intentionally (`[Lua] SnapshotProvider=1`, the default, prechecks lock flags before acquiring read scopes on `FRAME`). The [actor contract](../../docs/research/ACTORS.md#offline-actor-mapping) requires a locked key walk, reference-owning scopes and actor locks, then release before Lua callbacks; a script-side guarded read cannot supply those scopes or bound spin-lock acquisition, which the Lua watchdog cannot interrupt. Scope function IDs above are checked for declaration/resolution and never called directly by scripts, and even a readable actor pointer cannot bypass `SnapshotProvider=0`. Native approval preserves these read-helper contracts and does not grant `.add` (which requires Changes approval).

When `SnapshotProvider=0`, `game.stats.read` returns neither stored nor time-dependent values (with default `SnapshotProvider=1`, it evaluates live stats through `GetStatEntry`/`GetValueAt` under nonblocking read-lock prechecks; see the [stat system notes](../../docs/research/STAT_SYSTEM.md#getstatentry-and-the-entry-structure)). Always handle `nil, reason` returns when stats or scopes are temporarily unavailable during loading or transitions.

## Controlled player state flags

API 3+ provides `game.player_state()` via the host snapshot provider (`[Lua] SnapshotProvider=1`, default `1`; setting `SnapshotProvider=0` returns `nil, "player state flags are not established for lock-free snapshots"`). Call without arguments; passing any argument returns `nil, "player_state takes no arguments"`.

With `[Lua] SnapshotProvider=1` on an exact build and after `WORLD_READY`, `game.player_state()` returns a table of verified snapshot and lifecycle fields only: `world_ready` (boolean), `in_movie` (boolean from `MOVIE`/`MOVIE_AFTER`), optional `dead` (boolean when the controlled actor status component is captured), optional `in_cutscene` (boolean from `GetCutsceneHandle`), optional `in_battle` (boolean only after `BATTLE_STATE`/`BATTLE_STATE_AFTER` has been observed), and optional world/actor metadata (`character_row`, `character_name`, `faction`, `in_safe_zone`, `in_town`, `weather_mask`, `active_slot_key`, `active_slot_occurrence`). Other state flags (mounted, gliding, swimming, climbing, menu) are not exposed.

## Focused character observation (`game.focused_player` and `character_changed`)

On saves where the player controls Damiane or Oongka, `ClientActorManager::ControlledActor` (`+0x50`, ID `194`) can continue pointing to the primary child actor (Kliff) while `ClientUserActor` (`+0x58`, ID `62`) focuses the active character actor at `ClientUserActor::ControlledActorOffset` (`+0xD8`, ID `191`). On this host, `game.player_state()` includes the transient `key` and a `split` flag. Its character row and names, `game.player_position()` and the first controlled record in `game.actors(1)` follow the verified local user's focus. These reads require a fresh snapshot after `WORLD_READY` and return `nil, reason` during an uncertain handoff. Retry on a later frame. Primary-only flags may be absent while split. Separate calls can observe different frames. Use `game.focused_player()` for identity and position together. The low-level `game.player()` pointer, `BSX.World/1`, command targets and save ownership retain their existing contracts.

On hosts with focused character support, Lua API 3+ adds `game.focused_player()` and API 4+ adds the opt-in `bsx.on("character_changed", fn)` event. Both describe the live character. A successful switch does not establish which character a save will load.

For compatibility with other hosts, check `type(game.focused_player) == "function"` and use `pcall(bsx.on, "character_changed", handler)` for the optional subscription. A missing helper or event means the corresponding observation is unavailable. Never infer focus from the primary actor.

- **`game.focused_player()` (Lua API 3+, `[Lua] SnapshotProvider=1`):** takes zero arguments and runs on the bound game thread after `WORLD_READY` on an exact CDAL database match. It returns one consistent, copied table `{ key, character_row, character_name?, display_name?, kind, split, sequence, generation, position = { x, y, z, yaw_deg? } }`, or `nil, reason`. `key` is the transient 32-bit actor key, `character_row` is the `CharacterInfo` row, `kind` is `"child"` or `"normal"`, `split` is `true` when the focused actor differs from the primary child actor, `sequence` is the snapshot capture counter, and `generation` is the current `WORLD_READY` generation as a decimal string. No raw actor, manager, or user pointer is returned.
- **Fail-closed refusals:** returns `nil, reason` whenever `SnapshotProvider=0`, off the game thread, before `WORLD_READY`, during `LOAD_REQUEST`/`SAVE_LOAD`/`TITLE_SCREEN`, when the snapshot is stale, when ownership or equipment/transform validation fails (including temporary mount or non-character possession), or when the live focused actor changes between capture and the game-thread recheck. Never mixes Kliff coordinates with Damiane identity.
- **`character_changed` (Lua API 4+, non-console, `[Lua] SnapshotProvider=1`):** delivered on `FRAME` only after `world_ready`, once a new focused `character_row` has been confirmed across two distinct `FRAME` ticks and two distinct `ActorListRead` snapshot sequences (preventing spurious events from cached snapshots or one-frame flickers). Same-character actor key replacements (such as fast travel with the same `character_row`) do not emit `character_changed`; reused actor keys with a different `character_row` do. Temporary visibility loss or a non-save `LOAD_REQUEST` preserves the baseline; `SAVE_LOAD`, `TITLE_SCREEN`, `WORLD_READY(follows_save=1)`, and script reload reset the baseline without a spurious initial event.
- **Event payload:** copied fields `key`, `character_row`, optional `character_name` / `display_name`, `kind`, `split`, `previous_key`, `previous_character_row`, optional `previous_character_name` / `previous_display_name`, nested `previous` and `current` identity tables, `follows_load` (`true` when a non-save `LOAD_REQUEST` preceded the confirmed switch), `sequence`, and `generation` (decimal string).

```lua
-- lua_api 4+ with "uses": ["snapshots"]
local function inspect_focused()
    local fp, why = game.focused_player()
    if not fp then return bsx.log("focused character unavailable: " .. tostring(why)) end
    bsx.log(string.format("focused row=%d key=%d split=%s at %.1f, %.1f, %.1f",
        fp.character_row, fp.key, tostring(fp.split),
        fp.position.x, fp.position.y, fp.position.z))
end

bsx.on("world_ready", inspect_focused)
bsx.on("character_changed", function(e)
    bsx.log(string.format("character changed %d -> %d (follows_load=%s)",
        e.previous_character_row, e.character_row, tostring(e.follows_load)))
    inspect_focused()
end)
```

## Definition browsing

Use API 3 and declare the same IDs as `game.item_name` for `game.items.find`, or `game.stat_name` for `game.stats.list`. They need no Changes or Native approval. Each returns `page, next_cursor`; `next_cursor` is nil at the current table capacity. On failure the first result is nil and the second is a reason. Each page is an array of copied `{row, key, name}` records. The ordinal and serialized key are different values; pass the ordinal to `game.item_info(row)` to obtain the existing raw category, type, maximum stack and durability fields.

`substring` is a case-sensitive byte string of at most 256 bytes, without NUL; the empty string matches every loaded name. `limit` defaults to 8 and must be an integer from 1 through 8. `cursor` defaults to 0 and is an integer from 0 through the currently observed capacity, up to 65535. Each call inspects at most eight slots, **including** unloaded or fallback slots, and returns at most `limit` matches. It stops starting new slots after a 2 ms cooperative target, but always advances at least one slot when one exists. Windows memory queries, a name copy and the required rechecks cannot be preempted: this target is not a hard wall-clock deadline. A smaller configured callback budget can still be exceeded.

1. Start with cursor 0. Process the copied page, then schedule the next call with `bsx.after(0, ...)` if a cursor was returned.
2. On `nil, reason`, stop or retry later from a fresh cursor after the table is available. A non-null row with an unreadable, empty or overlong name refuses the page; a null cache slot or item fallback is skipped.
3. Treat the results as observations of **currently cached** rows. An empty page or reaching the end does not prove a definition is absent. Tables can change between pages; restart the browse after loading or if a complete fresh observation matters. The cursor carries no game pointer or generation, and two pages do not form an atomic snapshot.

```lua
-- Declare the game.item_name IDs in script.json.
local cursor, matches = 0, 0
local function next_page()
    local page, next_or_reason = game.items.find("Money_", 8, cursor)
    if not page then return bsx.log("definition browse unavailable: " .. next_or_reason) end
    matches = matches + #page
    if next_or_reason then
        cursor = next_or_reason
        bsx.after(0, next_page)
    else
        bsx.log("cached matching item rows: " .. matches)
    end
end
bsx.after(0, next_page)
```

The host copies and checks each name, then rechecks the table, visited slots, keys and names. Guarded reads do not acquire ownership or establish snapshot atomicity; an unobserved change-and-revert can pass. There is no grade, final price, weight or universal equip-slot field in this API.

## Player and camera positions

The two no-argument position helpers use only guarded copies with an exact database and stored required IDs. Declare every name in their table rows. No native scope, lock, getter or mutation function is called. `game.position(actor)` refuses for arbitrary actors unless `[Lua] SnapshotProvider=1` is enabled.

Player reads check the manager, actor and transform vtables, the component's actor back-pointer and the full pointer path twice. Two 0x78-byte transform copies must match. The local and relative packed records each carry signed X/Z sectors of 1000 game units; the helper applies the relative scale, quaternion and origin to the copied local position, rejecting non-finite coordinates, invalid relative scales/quaternions, sector overflow and detected changes. `game.player_position()` includes `yaw_deg` computed from the normalized `q_rel * q_loc` world rotation quaternion (`Transform::Compose`).

Camera reads check the controlled-player path, then copy the renderer's world XYZ twice and recheck its global pointer, nonzero/stable vptr and active-camera reference. That reference is an identity token only; the helper never follows it or retains a game object. The cache writer already receives world coordinates: do not add player sectors or another origin. An unchanged old cache can pass; this does not establish camera readiness or the currently displayed frame.

These checks catch some concurrent changes; **they do not acquire ownership or make an atomic snapshot**. Use observations on the host's game-thread callbacks, copy results, and handle unavailable data during startup, loading and teardown. A successful result is an observation, not permission to teleport, write transforms or call a game function.

```lua
-- lua_api 3; declare the complete helper requirements above.
local p, why = game.player_position()
if p then bsx.log(string.format("player XYZ: %.3f %.3f %.3f", p.x, p.y, p.z))
else bsx.log("player position unavailable: " .. why) end
```

The read-only [waypoints example](examples/waypoints) needs no changes/native approval. Copy its folder into `BSX/scripts/waypoints` with the updated Lua host and database. **Ctrl+F11** saves a generated name, Unix timestamp and XYZ to that script's `data/last-waypoint.txt`, replacing its last waypoint. **Ctrl+Shift+F11** logs the distance in game units and normalized signed XYZ direction from the current player to that waypoint. It restores the last valid record after reload; failed reads leave the previous waypoint intact. It does not teleport or modify game data.
