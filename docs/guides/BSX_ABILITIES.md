# BSX Lua action timing and visual abilities

This experimental Lua API 10 feature requires a host built with API 10 support. The published BSX Lua 0.7.2 package accepts manifests through API 9. Existing scripts keep their behavior until they opt in. The two bundled scripts ([Action Inspector](../../bsx/lua/examples/action_inspector) and [Arc Beacon](../../bsx/lua/examples/arc_beacon)) are experimental API 10 reference testbeds for verifying these host primitives, not finished showcase mods.

## Reference examples (experimental)

1. Enable Live Game Reads (`[Lua] SnapshotProvider=1`). Copy [Action Inspector](../../bsx/lua/examples/action_inspector) into `BSX/scripts/` and enter a world. Compare the two layers in `BSX/bsx.log` while starting, chaining and interrupting an attack. Skill keys appear on a separate line only for attributed hit observations with a known skill. Hit observations need CombatEvents. This script needs no Changes approval.
2. Copy the full [Arc Beacon](../../bsx/lua/examples/arc_beacon) folder including `impact.lua`. Enable Keys and approve Changes. Face open space and tap **O**. After a quarter second, listen for a launch sound and look for a bolt leaving the right hand. It bursts on contact or at the range limit. Try again with a hostile moving in front of you within 24 metres. Tap again during charge or flight to cancel. A successful launch starts a 1.5 second cooldown.

To change the button, set `Hotkey` in [Arc Beacon's settings.ini](../../bsx/lua/examples/arc_beacon/settings.ini) to a free button such as `mouse4`, `mouse5` or `mouse3` (scroll-wheel click) and reload the script. Changing this setting keeps the script approval. BSX observes input, so the game can also act on a bound button.

Arc Beacon uses the game's loaded lightning particles for the hand, flight and impact. Availability varies with the scene. The overlay supplies controls and messages. No custom particles or sound files are required.

### Arc Beacon testbed controls

Open **BSX Overlay → Mods → Arc Beacon**. Changes apply on the next cast. Use **Save INI** to keep them.

- **Damage and knockback** is off by default. Set either damage slider to zero to disable that part. A zero radius disables splash.
- **Direct hit recoil** (`Knockback`) controls the brief upper-body reaction at contact. **Finishing push** (`FinishingPush`, default 65) requests a dynamic ragdoll and a shove at the chest when the matching server result shows HP fell to zero. Set either slider to zero to disable that reaction. The two impulses together are capped at 100. Splash finishes push outward from the burst at 55% strength.
- **Game sound effects** plays an electric shot and requests the game's thunder explosion (`sfx_expl_thunder`) at the burst. A new accepted impact stops the previous one from this script. If needed, BSX requests the game sound bank. Arc Beacon tries two other thunder impacts on failure. **Alternate lightning effects** prefers a second projectile and burst when available. Gameplay Changes (`[Lua] ServerCommands=1`) is required for game audio and combat changes. No Native approval is required.
- **Flight** controls speed, range, aim assist, tracking and actor contact radius. Set aim assist to zero for manual shots. Homing follows one eligible actor. If the actor is lost, the flight stops. Manual shots can still meet an enemy along the way.
- A burst can affect the direct actor once and up to eight other eligible enemies within the radius, including at the range limit. Each is checked again for hostility, distance and line of sight. A cancelled or interrupted flight has no burst. The player and known allies are excluded.

HP and impulse requests can affect a save. Test a moving enemy and then two enemies close together. Watch for steering, an impact burst, HP change and a reaction. For a final hit, use a fresh enemy. Compare the health bar and the death event. Enemies already stuck at zero server HP from an earlier test may still appear alive. Each observation can also reflect other combat.

Check `BSX/bsx.log` for `Visual requested`, `Native flight sample`, `Game sound` and `Native burst`. The resource paths and sound names help identify what actually loaded. A Wwise playing ID cannot establish audibility. If the shot flies straight, check faction, aggro, aim and range.

Compare `Server direct` or `Server splash` with `Finishing push`, `Observed HP` and `Death event`. Check `pass=requested` for a status update requested when the server takes the command or `pass=periodic` for the timer fallback. `wait_ms` measures the time from queuing damage to calling the HP routine. The time after `at` includes the wait for Lua to read the result. A fall request lasts up to six seconds to cover a delayed death animation. The game still decides when and whether the enemy dies. Arc Beacon checks for a death event for up to eight seconds after a hit that depleted HP. It never uses that event to push the same body again. Direct hits also sample client HP after about 0.22 and 1 second.

For offline testing, run `bsx-lua-run examples/action_inspector --mock-world --fast --seconds 1` from `bsx/lua/`. The runner simulates transitions on two layers. In-game timing, actual hand alignment, effect availability and collision coverage still need checking.

## Play a game sound

For a one-shot effect with a known bank, enable Changes and ServerCommands. During gameplay, call `local id, detail = game.audio.post_banked("sfx_expl_thunder", "sfx_expl_thunder")`. Use lowercase `sfx_` names of up to 127 letters, digits and underscores. For a delayed weather thunderclap, use `game.audio.post_banked("env_oneshot_thunder_2d_common", "env_oneshot_thunder_2d")`. This does not change the weather. Omit the file extension. Leave the bank in the game installation.

BSX tries the resident event first. If Wwise returns zero and the event appears absent, BSX requests the bank and retries once. The first request may take longer. A playing ID means Wwise accepted the event. On failure check `detail` for the bank status or reason. BSX keeps up to eight bank slots across scripts per world, delays failed loads for 15 seconds and releases its own references on reset. Use `game.audio.stop(id)` only for your own valid playing IDs.

## Request player damage

Use the `snapshots`, `combat` and `server_commands` bundles on an approved Changes script with Live Game Reads and Gameplay Changes enabled. Use a fresh hostile target with clear sight. Repeat those checks for each splash target. Submit one request per eligible actor.

- `game.combat.damage_actor(actor_key, hp, source_key)` takes a distinct target, a positive whole number of HP up to 100000 and the controlled actor key (for example `shot.source_key`). Success returns a ticket for this script load. On refusal it returns `nil, reason`. The queue checks both actors again, caps the request at remaining stored HP and leaves the outcome to the game.
- `game.combat.damage_result(ticket)` returns a table with `actor_key` and `state`. Poll `pending` on later frames. BSX first requests a status update for this target without advancing the regeneration clock. If that path is unavailable or cannot claim a record, the next periodic update can take the request. If no eligible update arrives within 1.5 seconds, `no_scope` means the request expired without touching HP. `applied` means stored HP decreased. `rejected` means it did not decrease. `stale`, `unavailable` and `fault` do not establish the outcome. Log `fault_stage` when available. HP may already have changed. Read `before_hp`, `after_hp` in displayed HP and `dead_flag` when present. A missing or expired ticket returns `nil, reason`. Never automatically retry a fault or timeout.
- To display outgoing damage, use `bsx.on("combat_damage", fn)` as in [Combat Meter](../../bsx/lua/cookbook/dps_meter). Each confirmed direct or splash loss that rounds to at least 1 HP can produce one event. `amount` is the rounded loss, so a 25 HP spell against an enemy with 5 HP left reports 5. `raw_delta` is the measured change in thousandths. When triggering spells from damage, return early for `e.is_ability` to avoid a loop. A receipt can still arrive if the event queue dropped a notification.
- This call supplies an attacker for the HP change. It cannot guarantee a native skill hit, death, loot, or kill credit. Observe `death` separately. Existing `game.stats.add_actor` calls retain their generic stat behavior.

## Choose a trigger

Declare `"lua_api": 10` and `"uses": ["snapshots"]` for actions, targeting and visual shots. Call these helpers from game-thread callbacks in a ready world. A refused read returns `nil, reason`.

- `game.combat.action(layer)` reads layer 0 by default or layer 1. It copies `actor_key`, `layer`, `elapsed`, `duration`, `progress` (0 to 1), `attack` and `recovery`. Attack means the clip contains an attack tag. Recovery indicates a matching tag window at this sample. The layer numbers have no guaranteed body-part mapping.
- `game.combat.action(0, true)` also returns `windows`, up to 64 copied records with `tag`, `start_time`, `end_time` and `active`. Compare these values to `elapsed` on the same layer. The existing animation classifier groups `0x0C`, `0x0D`, `0x13` and `0x14` as attack tags. Its recovery test uses `0x0A`, `0x0C`, `0x0D`, `0x0F` and `0x10`. Treat raw tags as experimental observations.
- `game.combat.watch_actions(layer, fn)` calls `fn(phase, sample)` on observed transitions. `enter` and `exit` follow the attack flag, `restart` indicates time moved backwards during an attack and `recovery` means the window opened. Each frame emits at most one phase in that order. The first valid sample after a gap, actor change, script pause or world change establishes a baseline. Use the returned handle's `:off()` to unsubscribe. Registration follows `bsx.on` limits.
- A sample can miss short windows. It cannot identify a skill, an exact release, a successful cancel or a landed hit. Keep `hit`, `attack_hit` and `combat_damage` separate and check each event's own attribution.
- Add `"inventory"` and `"definitions"` to `uses` for `game.equipment.has_item(item_key, slot_tag)`. Pass the positive serialized definition key from `game.item_info(row).key`. Omit the slot tag to check all equipped slots. A completed check returns true or false. A required row that has not loaded returns nil and a reason. Check for explicit true before starting or releasing an equipment-bound ability.

## Select a target

```lua
local target, reason = game.targeting.acquire{
    max_distance=24, max_age_ms=150, require_lock=true
}
if not target then bsx.log(reason) return end
bsx.log("Selected actor "..target.key)
```

By default the helper skips same-faction actors and normal actors without a usable faction before checking the nearest 16 candidates from `game.actors(256)`, breaking distance ties by key. It requires a living player and another living normal or child actor with finite positions. The default range is 35 metres (0.01 to 500). Both the actor snapshot and any required target observation must be at most 250 ms old by default (0 to 500). API 10 adds `age_ms` to `game.actors()`.

- Set `actor_key` to restrict the search to one actor. `require_lock=true` requires a recent matching `game.world.target()` observation. The engine can change targets between samples. A failed restriction ends the search.
- With `hostile=true` (default), a shared known faction is excluded. Normal actors require agreement 0, 1 or 2. Set `use_aggro=true` to also consider a neutral or unknown normal actor with positive aggro toward the player. Known allies remain excluded. Child actors require observed aggro towards the player.
- Set `aim_angle` to a half-angle from 0 to 90 degrees around forward aim to rank the candidates by alignment, then distance. Zero disables automatic selection. An omitted angle keeps nearest-first selection.
- With `line_of_sight=true` (default), a segment one metre above both positions must be clear or hit the candidate. A refused ray ends the query. Disable these filters only for uses that allow friendly or obscured targets.
- Results contain `key`, `source_key`, `x,y,z`, `distance`, `sequence` and `age_ms`. Reacquire by key before applying any separate effect. Never substitute player coordinates for a missing target.

## Charge, release or channel

```lua
local cast = assert(game.abilities.new{charge_time=0.25, cooldown=1.5})
-- Call cast:begin() once from your trigger. While charging, call this on FRAME.
local function try_release()
    local accepted, why = cast:release(function(elapsed)
        local target, reason = game.targeting.acquire{max_distance=24}
        if not target then return nil, reason end
        bsx.log("Ready for actor "..target.key)
        return true
    end)
    if accepted == nil then bsx.log(why) end
    return accepted  -- false while waiting, true once accepted, nil on refusal
end
```

Timing uses monotonic real seconds. Set `max_duration` (0.01 to 300, default 30) above `charge_time` (default 0). A channel uses `channel_interval` (at least 0.016, at most the duration) and `:tick(request)` instead of `:release(request)`. Each poll performs at most one request. A channel never catches up missed ticks. Call `:cancel()` when the trigger ends.

Only a callback returning **true** starts or extends the cooldown (0 to 3600, default 0). Exceptions and refusals terminate the cast. Check both the protected call and the actual result if using `pcall`. A queued change may still fail later. The controller never spends resources or rolls back a callback's side effects. Cancellation and script pause invalidate an active cast and keep earned cooldowns. Changing worlds clears both. Track player identity and equipment in your own request if the ability depends on them.

## Move a visual

`game.projectiles.launch_vfx{path=path, socket=name, speed=30}` requires Changes approval. It supports the same `actor_key`, `require_lock`, `max_distance` and `max_age_ms` restrictions. Actor selection always requires hostility and visibility. The socket must match. Speed is 1 to 250 metres per second. The straight path to the sampled position plus one metre must fit the range and take at most ten seconds.

By default an empty search refuses the launch. Set `fallback_forward=true` to send a visual from the socket along the camera heading for up to `max_distance` instead. A downward camera angle gives level flight at socket height. Upward aim is preserved. If the camera provides no usable direction, the helper uses the controlled actor's heading. This requires a fresh snapshot and a living player. A failed visibility query, missing direction, `actor_key` or `require_lock=true` prevents fallback. A forward visual has `shot.target_key == 0` and `shot.fallback_reason` explains the empty search. It follows the same collision and lifetime checks.

Pass `use_aggro` and `aim_angle` as for selection. Set `hit_radius` (0.05 to 2 metres) to test the travelled segment against spheres centred a metre above living hostile actor positions. The native ray takes priority. Set `homing=true` to follow the original actor, using a default radius of 0.8 metres. The travel budget is then the full range at the chosen speed, limited to ten seconds. These options require fresh actor snapshots and the same `shot.source_key`. Actor spheres approximate contact and cannot establish the game's hitboxes.

Poll `shot:step()` every FRAME. Pending preparation has a 250 ms limit. Once flying, each step checks the travelled segment. A gap over 250 ms, effect loss, a refused operation or a changed session closes the shot with `nil, reason`. A native lifetime limit also bounds abandoned visuals. Call `shot:cancel()` to stop only this effect.

| Result | Meaning |
|---|---|
| `"pending"`, `"flying"` | Poll again next frame. |
| `"contact", hit` | Read the segment's actual `hit.actor_key` and coordinates. Zero means no identified actor. The intended `shot.target_key` can differ. |
| `"proximity", point` | The segment crossed an estimated actor sphere. Recheck `point.actor_key` before applying any changes. |
| `"miss", point` | The endpoint was reached without a collision. Use `point.x,y,z` for a burst. The key is zero. |

This helper moves a client effect. It creates no native projectile, authorizes no damage and does not guarantee visibility on screen. See the [API types](../../bsx/lua/types/bsx.lua) and [combat research](../research/COMBAT_MAPPING.md) for the observation limits.
