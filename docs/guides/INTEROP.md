# Interoperability and Load Order

Mods written in Lua and C++ (`.asi` plugins) can share functions, hook channels, and game-overlay state without overwriting each other. This guide covers each layer.

## 1. Lua-to-Lua exports and load order

Any BSX Lua script (`"lua_api": 4` or higher) can publish helper functions for other scripts to consume:

```lua
-- Producer script: BSX/scripts/my_library/main.lua
local handle = bsx.export("get_profile", function(key)
    return { tier = key or "default" }
end)
```

In the consumer's `script.json`, list `"my_library"` in `"requires"`:

```json
{
  "name": "Consumer Mod",
  "version": "1.0.0",
  "lua_api": 5,
  "requires": ["my_library"]
}
```

- **Topological startup**: `BSX.Lua` loads every dependency in `"requires"` before starting the consumer. Missing dependencies or cycles disable the consumer with a clear message and never crash the host.
- **Reload** stops the changed script and all scripts that require it, directly or indirectly. The host reads their manifests again and starts providers first. If a provider disappears or fails to start, its consumers stay off. Restoring and reloading the provider restarts the affected chain.
- **Consumer lookup**:
  ```lua
  local lib = bsx.mods.get("my_library")
  if lib then
      local profile = lib.get_profile("custom")
  end
  ```
- **Event bus**: For loose publish/subscribe messaging between unrelated scripts, use `bsx.bus.on(topic, fn)` and `bsx.bus.emit(topic, payload)` (no `"requires"` dependency needed).

## 2. Shared Lua gameplay hooks and `BSX/lua_overrides.ini`

When two scripts tweak the same mechanic (for example, `on_move_speed` or `on_damage` with `target = "dealt"`), `game.hooks.add(...)` and `tweaks.json` compose sequentially instead of racing:

```
acc = 1.0
for entry in active_entries_sorted_by(effective_priority, script_id):
    acc = acc * entry.mult + entry.add
```

- **Higher priority runs last** (`priority` in `-1000..1000`), so a higher-priority `add` or scaling factor dominates the final value pushed to the game.
- **Check each edit.** If the game rejects a value, `game.hooks.add`, `:set` and `:enable` return `nil, reason`. A rejected `:remove` returns `false, reason`. The previous registration stays in place. The host logs a failed write and reports the hook inactive if the value cannot be applied.
- **Register once.** At `world_ready` the host restores persistent tweaks, then reapplies active hooks. Adding a second copy on each load would multiply the effect again.
- **Resolving conflicts without editing mods**:
  - In-game via the BSX Overlay (`Status -> Conflicts & Load Order`), press `-`/`+` to nudge a script's priority or `Mute`/`Unmute` to silence one mod on that channel.
  - From CDAL Studio (`Inspector -> Hooks & Conflicts`), view shared channels and override priorities/mutes live over DevBridge.
  - Persistent overrides are saved to `bin64/BSX/lua_overrides.ini` under `[HookOverrides]`:
    ```ini
    [HookOverrides]
    on_move_speed|mod_a=prio=10,muted=0
    ```

## 3. C++ / `.asi` plugins calling BSX services

Lua [focused reads](../../bsx/lua/GAME_READS.md#focused-character-observation-gamefocused_player-and-character_changed) may differ from the primary actor in `BSX.World/1`. Native command targets keep their existing meaning. Do not mix the two positions for a quest trigger.

BSX plugins (`api->get_service(...)`, defined in [bsx/include/bsx/lua_service.h](../../bsx/include/bsx/lua_service.h); `bsx/lua/service.h` forwards to it) and standalone `.asi` mods can cooperate cleanly with BSX Lua and the overlay without touching Lua states directly:

- **`"BSX.Lua.UI/5"`** (`bsx_lua_ui_service_v5`): Thread-safe `snapshot()` of active `bsx.ui.mcm` / `bsx.ui.panel` widgets plus `submit_action()` to queue player edits back onto `BSX.Lua`'s `FRAME` thread.
- **`"BSX.Lua.Settings/1"`** (`bsx_lua_settings_service_v1`): Thread-safe `list_entries()` and atomic `set_entry()` for each script's `settings.ini`. The service lists up to 64 editable entries. It skips sections and keys over 63 bytes and values over 191 bytes. Submit only changed fields so an older snapshot cannot overwrite newer values.
- **`"BSX.Lua.Conflicts/1"`** (`bsx_lua_conflicts_service_v1`): Read-only JSON snapshot (`snapshot_json`) of shared hook channels and overrides, plus `set_hook_override` / `clear_overrides` to adjust priorities/mutes programmatically.
- **`"BSX.Lua.Bus/1"`** (`bsx_lua_bus_service_v1`): Thread-safe bidirectional JSON bridge (`emit_json`, `subscribe` on exact topics or `<prefix>.*`, `poll`, `unsubscribe`) between native C/C++ plugins or `.asi` mods and Lua `bsx.bus` without polling disk files.
- **`"BSX.World/1"`** (`bsx_world_service_v1`, defined in [bsx/include/bsx/world.h](../../bsx/include/bsx/world.h)): `FRAME` and `WORLD_READY`-gated actor/player snapshots (`SnapshotProvider=1`) and queued server actions (`ServerCommands=1`).
- **`"BSX.Overlay.State/2"` and `"BSX.Overlay.State/1"`** (`bsx_overlay_state_service_v2`, `bsx_overlay_state_service_v1`): Provided by `BSX.Overlay.dll` so Safe-tier scripts and `bsx.ui.mouse()` know whether the BSX Overlay is open (`overlay_open`), hovered (`ui_hovered`), and where the overlay cursor/buttons are (`mouse_state`), while `game.input.set_capture` auto-releases. Both DX12 and ReShade report the interactive pointer through `State/2`.
- **`"BSX.ExternalMenu.State/1"`** (`bsx_overlay_state_service_v1`): Registered by an external mod-menu bridge plugin in `BSX/plugins` via the built-in `"BSX.ExternalMenu.Host/1"` service (`register_external_menu` / `unregister_external_menu` in [bsx/include/bsx/external_menu.h](../../bsx/include/bsx/external_menu.h)) for a loader-owned, SEH-guarded, drainable proxy (raw `bsx->register_service(bsx->self, BSX_EXTERNAL_MENU_STATE_SERVICE_V1, &svc)` remains supported as a fallback). `BSX.Lua` re-queries `is_open()` dynamically so `game.input.set_capture` auto-releases and `bsx.ui.mouse().external_menu_open` reports when the external menu is open (kept separate from `overlay_open`).
- **`"BSX.Status/1"`** (`bsx_status_service_v1`, defined in [bsx/include/bsx/status.h](../../bsx/include/bsx/status.h)): Read-only copied status rows for loaded BSX plugins and scripts (script rows use `file = "scripts/<folder>"`).
- **`"BSX.Locale/1"`** (`bsx_locale_service_v1`, defined in [bsx/include/bsx/locale.h](../../bsx/include/bsx/locale.h)): Thread-safe, read-only active Crimson Desert text language across all 15 canonical codes (`ENG`..`ARA`), auto-detected from `user_engine_option_save.xml` or overridden via `[BSX] Language` / BSX Overlay (zero game hooks; available even when `BSX.Overlay.dll` is disabled). Poll `revision()` cheaply and call `snapshot()` when it advances (see [world_hud.cpp](../../bsx/examples/world_hud/world_hud.cpp)). Internal BSX-plugin-only **`"BSX.Locale.Control/1"`** (`bsx_locale_control_service_v1`) lets `BSX.Overlay` or an external menu bridge plugin update and persist `[BSX] Language`.

Standalone `.asi` mods (such as an external mod menu) that are not BSX plugins can look up public BSX services through `BSX.asi`'s read-only `bsx_get_service` export (`bsx_get_service_fn` in [bsx/include/bsx/bsx.h](../../bsx/include/bsx/bsx.h)):

```c
#include <bsx/bsx.h>
#include <bsx/locale.h>
#include <bsx/lua_service.h>

HMODULE bsx = NULL;
if (GetModuleHandleExA(0, "BSX.asi", &bsx) && bsx) {
    bsx_get_service_fn get_svc = (bsx_get_service_fn)GetProcAddress(bsx, "bsx_get_service");
    if (get_svc) {
        const bsx_lua_ui_service_v5* ui =
            (const bsx_lua_ui_service_v5*)get_svc(BSX_LUA_UI_SERVICE_V5);
        // Check ui != NULL && ui->struct_size >= sizeof(*ui) && ui->api_version >= BSX_LUA_UI_V5_VERSION

        const bsx_locale_service_v1* loc =
            (const bsx_locale_service_v1*)get_svc(BSX_LOCALE_SERVICE_V1);
        if (loc && loc->struct_size >= sizeof(*loc) && loc->api_version >= BSX_LOCALE_VERSION) {
            bsx_locale_snapshot_v1 snap = { sizeof(snap) };
            if (loc->snapshot(loc->context, &snap) == BSX_OK) {
                // snap.code is "ENG".."ARA", (snap.flags & BSX_LOCALE_FLAG_RTL) for Arabic
            }
        }
    }
    FreeLibrary(bsx);
}
```

`bsx_get_service` is a read-only lookup and returns `NULL` before BSX finishes initializing, when a service is unavailable, or for internal services (`BSX.WindowInput/1`, `BSX.ExternalMenu.Host/1`, `BSX.Locale.Control/1`, `BSX.Lua.Approval/1`, `BSX.Lua.Approval/2`, `BSX.Lua.Console/1`). It does not register services back into BSX; publishing `"BSX.ExternalMenu.State/1"`, setting `[BSX] Language` through `"BSX.Locale.Control/1"`, or accessing internal services requires a BSX plugin using `bsx->get_service` / `bsx->register_service`. External mod menus and native plugins should bridge Safe-tier BSX Lua mods through `"BSX.Lua.UI/5"`, `"BSX.Lua.Settings/1"`, and `"BSX.Lua.Bus/1"` instead of passing Lua FFI callbacks into native render or host threads.

### Building an external menu bridge

- **Ship the bridge as a BSX plugin in `BSX/plugins`**: A BSX plugin gets `BSX_EVENT_PLUGINS_LOADED` for service discovery, clean `bsx_plugin_unload` teardown before `BSX.Lua.dll` unloads, `"BSX.ExternalMenu.Host/1"` (or raw `bsx->register_service`) to publish `"BSX.ExternalMenu.State/1"`, and access to `BSX.Lua.Console/1` (`:reload <folder>`) if a player disabled `HotReload`.
- **Discover scripts and map UI snapshots**: Query `BSX.Status/1` to find loaded `settings.ini`-only scripts (`file` starts with `"scripts/"`) that have no panel. On `BSX.Lua.UI/5` snapshots, `panel.owner` is the script folder name (capped at 63 bytes) to pass to `BSX.Lua.Settings/1`; `set_entry` updates `settings.ini` atomically and relies on default `HotReload=1` for automatic reload.
- **Filter HUDs and manage snapshot memory**: Pinned `bsx.ui.hud` panels contain a `BSX_LUA_UI_HUD_CONFIG` widget so a settings menu bridge can skip HUD-only panels. Fetch listbox items via `copy_list_items`, and allocate `bsx_lua_ui_panel_v5` buffers on the heap (each panel struct is about 72 KB, ~4.6 MB at the 64-panel cap).

## 4. C++ `.asi` hook chains and `CDAL/hooks.log`

All C++ `.asi` mods should hook through `cdal::hooks` (`FunctionHook`, `MidHook`, `Patch`) with their mod name as owner:

```cpp
static cdal::hooks::FunctionHook<MyFn> g_hook;
std::string err;
if (!g_hook.install(cdal::ids::..., &my_detour, {"My ASI Mod", 0}, &err)) { /* disable feature */ }
```

- **Shared chains**: When two `.asi` mods hook the same ID through CDAL, CDAL chains both hooks cleanly in registration/priority order.
- **Diagnosing overlaps**: CDAL writes every hook, chain change, foreign patch, and refusal to `bin64/CDAL/hooks.log`. Open **CDAL Studio -> Inspector -> Hooks & Conflicts** (`C++ / .asi Hook Overlaps`) or **Live log** to see multi-owner hook chains, foreign (non-CDAL) patches, and refused byte overlaps.
