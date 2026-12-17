# BSX Overlay (Experimental, opt-in, default off)

**Experimental, disabled by default.** Can conflict with the Steam overlay when
FSR frame generation is active. Installing the DLL does not enable it. Only an
explicit `[Overlay] Enabled=1` in `BSX/plugins/BSX.Overlay.dll.ini` opts in;
this key does not belong in `bsx.ini`. Absent/0, invalid values or a missing
configuration API leave it inert: one off log, no worker/watchdog, no
subscriptions/hotkeys/WndProc, and no DXGI, FidelityFX or ID-76 hooks. This also
gates ReShade registration. Restart after changing it.

`BSX.Overlay.dll` is an optional status window, settings editor and sandboxed Lua console.
It shows the running BSX version/API, CDAL version/database build, each discovered
plugin's state/reason/`set_status` text, each Lua script's state/permission/reason,
and a bounded tail of `BSX/bsx.log`. The optional frame-generation observer uses
existing CDAL ID 76; no new ID or game signature is added. It subscribes to BSX's
existing FRAME event.

## Build and use

1. From `0.8.0` on, `CDAL-BSX-<version>.zip` ships default-off `BSX.Overlay.dll` alongside `BSX.Overlay.dll.ini` (`Enabled=0`) and `BSX/licenses/`. To build from source on Windows x64 with MSVC and CMake 3.28+, configure from the repository root:
   `cmake -S . -B build -DCDAL_BUILD_BSX_OVERLAY=ON -DCDAL_BUILD_BSX_LUA=ON`.
   Both optional switches default OFF. Lua is optional for the status window.
2. Build with `cmake --build build --config Release -j 4`.
   FetchContent pins ImGui 1.91.9b-docking (`52fe0a05a7b1aa180a202bb24f0f2a049a9c1b7d`)
   and ReShade 6.5.1 headers (`f1332dfe8fb1c61a726d53af069cc2a2fcacae7f`). It does
   not build or ship ReShade. FidelityFX API headers are pinned separately below;
   no AMD binaries are built or shipped. Include the root licence, legacy licence and
   third-party notices with any permitted distribution.
3. To test in game, put `BSX.Overlay.dll` (and `BSX.Overlay.dll.ini`, `BSX/licenses/`) in `BSX/plugins` beside
   the optional `BSX.Lua.dll`, with the matching updated BSX loader.
   The updated overlay requires BSX API 3 and `[BSX] Keys=1`
   (default) plus the explicit opt-in in step 4. Restart to read ini changes.
   After opting in, press F10 to toggle; the X closes
   the window. Focus/reset observations close it too. Click **Pin & Play** (or press `Shift+F10`)
   to keep the overlay visible on screen as a click-through window while mouse and keyboard return
   to the game (`F10` then switches between **Edit** and **Play**, and `Shift+F10` hides/shows it).
   Dragged Mini HUD window positions save automatically to `BSX/plugins/BSX.Overlay.hud.ini` on the
   game thread and restore on reload. Scripts can also create solo floating HUD panels via
   `bsx.ui.hud(title, { solo = true, hide_when_closed = true, w = 560, h = 840 })` or `panel:set_solo(true)`:
   while any non-paused solo panel is active and the overlay is open, the main BSX window stays hidden
   so the floating editor window has the screen (with a compact top-right **BSX Menu** / **X** bar to
   reopen the main overlay at any time, and a **Hide Menu** button in the top bar to return to solo mode);
   setting `w`/`h` makes the floating window resizable while interactive, and `hide_when_closed = true`
   hides it when the overlay closes (while keeping it visible in click-through Play-Through mode).
4. Only for an explicitly chosen experimental test, opt in with this in
   `BSX/plugins/BSX.Overlay.dll.ini` (remove `Enabled=1` to disable it next launch):

   ```ini
   [Overlay]
   Enabled=1
   ToggleKey=F10
   LogLines=200
   Debug=0
   StartOpen=0
   DefaultTab=Mods
   HdrPaperWhiteNits=200
   KeepVisible=0
   PinnedAlpha=78
   Language=auto
   ```

   `ToggleKey` accepts `Insert` or `F1` through `F12`, case-sensitive; invalid
   values fall back to F10. `LogLines` accepts 1-1000; invalid values fall back to
   200. `KeepVisible=1` (saved automatically by **Pin & Play**) keeps the overlay
   visible on screen while toggling between **Edit** and click-through **Play** on
   `ToggleKey` (`Shift+ToggleKey` hides/shows). `PinnedAlpha` accepts `20` to `100`
   (default `78`) for overlay window opacity during play-through mode. `HdrPaperWhiteNits` accepts 80-1000 (default `200`) and scales UI paper-white
   luminance when compositing onto HDR scRGB (`R16G16B16A16_FLOAT`) or HDR10 PQ
   (`R10G10B10A2_UNORM` + `RGB_FULL_G2084_NONE_P2020`) swap chains. `Language` defaults to `auto` and acts only as a startup compatibility fallback when `[BSX] Language` in `BSX/bsx.ini` is `auto`; selecting a language inside the overlay persists `[BSX] Language` through `BSX.Locale.Control/1` and resets any non-auto `[Overlay] Language` back to `auto` (see [Multi-language support, fonts and RTL](#multi-language-support-fonts-and-rtl)). Parsing uses the BSX startup ini snapshot, including its whitespace,
   duplicate-key and comment rules. The log reader reads at most 256 KiB and
   discards a partial leading line. A missing log is reported in the panel.
   Set `Debug=1` for the presentation/input counters described below, set
   `StartOpen=1` to open the overlay immediately once startup discovery succeeds
   (default `0`, useful for unattended verification without key injection), and
   use `DefaultTab` (`Mods`, `Status`, `Console`, `Log`, `All`, or `0` to `4`,
   default `Mods`) to choose which tab opens first; other
   values keep each flag off or default. Restart after changing these settings.
5. The F10 overlay opens a `1080x680` sidebar workspace split across **Mods** (Master-Detail script selector with per-mod ON/OFF checkboxes, **All On** / **All Off** bulk pause/resume, localized display names when a script ships `"_mod_name"` in `locales/<CODE>.json`, truncated labels with full-name hover tooltips, metadata/approval/settings actions, collapsible MCM sections, and auto-switched **Panel** / **Info** / **Settings** sub-tabs), **Status** (sub-tabs for **Scripts**, **Plugins**, **Conflicts & Load Order**, and **Overlay** including the **Language** selector and the **Overlay Toggle Key** rebind button persisting `[Overlay] ToggleKey` losslessly to `BSX.Overlay.dll.ini` with rollback-safe hotkey registration), **Console** (`Lua console` with 32-entry Up/Down command history, `bsx.log('hi')`, `return 2 + 2` -> `4`, persistent state separate from installed scripts, and view-local **Clear**), **Log** (`bsx.log` filters **All** / **Warn/Error** / **Lua** with **Clear**), and **All View** (also selectable via `DefaultTab`), plus a compact `[CODE]` language shortcut button in the top tab bar that jumps directly to **Status -> Overlay**. Retained `bsx.ui.panel` windows registered by `lua_api: 4+` scripts render through `get_service("BSX.Lua.UI/5")` (falling back to `UI/4`/`UI/3`/`UI/2`/`UI/1`, up to 64 panels / 128 widgets per panel with per-panel `set_theme`, searchable categorized `listbox` up to 2048 entries, `set_next_width`, auto-unwound `push_color`/`pop_color`, live `input_text`, `same_line`, `progress`, `combo`, `hotkey`, `color`, tabs, `begin_child`/`end_child`, `begin_table`/`table_row`/`table_cell`/`end_table`, `tree`/`end_tree`, `drag_float`, `multiline`, `colored_text`, `tooltip`, and `section`/`end_section` across both DX12 and ReShade; overflow strings for `tooltip`, `text`, and `colored_text` up to 512 UTF-8 bytes and `combo`/`begin_table` item lists up to 2048 UTF-8 bytes are fetched via `copy_list_items`; right-labeled controls such as `combo`, `listbox` `Search`/`Category`, `slider`, `drag_float`, `input_text`, `multiline`, and `color` automatically fit within the available panel width so labels stay visible at the right border). The **Mods** view provides **Reload All** plus per-script **Reload**, **Pause** / **Resume**, **Filter mods**, and 1-click `[Approve Changes & Reload]` banners via `get_service("BSX.Lua.Approval/2")` / `BSX.Lua.Approval/1` (native scripts still require manual INI SHA-256 approval), while `BSX.Overlay.UI/1` ([ui.h](../include/bsx/ui.h)) renders native C/C++ plugin panels, `get_service("BSX.Lua.Toast/1")` draws click-through fading corner toasts, `get_service("BSX.Lua.Draw/4")` (falling back to `Draw/3`/`Draw/2`/`Draw/1`, up to 4096 foreground primitives including `triangle`, `image`, `measure_text`, `world_line`, `world_circle`, `world_sphere`, Windows/custom TrueType font slots (`sans`/`bold`/`impact`/`serif`/`mono`/`condensed`/`black`/`fantasy`/`cinematic`/`gothic`/`tactical`/`display`/`medieval`/`wide`/`clean`/`custom` via `BSX/fonts/custom.ttf`, falling back automatically to the active UI font when a stylized font lacks a glyph), and native `shadow`/`outline`/`heavy` styles, refreshed per Present) renders 2D/3D primitives even when the menu is closed, and `get_service("BSX.Lua.Textures/1")` decodes up to 512x512 RGBA8 images.

### Editing a script in Mods

Select a script by its display name. **Pause**, **Resume** and **Reload** follow its reported
state even when its name contains a colon. In **INI Settings**, **Save & Reload** writes only
the entries you changed. Longer keys or values that exceed the [settings service limits](../../docs/guides/INTEROP.md)
stay in the file and can be edited directly in `settings.ini`.

Restart the game after approving a change to `CoSave` in `BSX/bsx.ini`.
In interactive mode, both DX12 and ReShade provide cursor position, buttons and hover
state to scripts through `bsx.ui.mouse()`.

## Multi-language support, fonts and RTL

`BSX.Overlay.dll` supports all 15 Crimson Desert text languages (`ENG`, `GER`, `FRE`, `SPA-ES`, `SPA-MX`, `ITA`, `POL`, `POR-BR`, `RUS`, `TUR`, `JPN`, `KOR`, `ZHO-CN`, `ZHO-TW`, `ARA`). By default it tracks the game's language live via `BSX.Locale/1` (see [Game language and `BSX.Locale/1`](../README.md#game-language-and-bsxlocale1)).

- **Switching languages in game:** Open **Status -> Overlay** (or click the `[CODE]` shortcut in the top tab bar) and choose either **Same as the game** (`auto`) or any of the 15 languages from the **Language** combo box. Changing the selection updates `BSX.Locale/1` live via `BSX.Locale.Control/1`, persists `[BSX] Language=...` atomically in `BSX/bsx.ini`, and resets any legacy non-auto `[Overlay] Language` in `BSX.Overlay.dll.ini` to `auto`. All 15 overlay catalogs live in `bsx/overlay/locales/*.json` and compile into the generated `bsx/overlay/locale_tables.inc` table (`python -m cdal_tools gen`, validated by `python -m cdal_tools validate --check-generated`).
- **DX12 5-profile font atlas and live rebuild:** The standalone DX12 renderer resolves installed Windows system fonts via `SHGetKnownFolderPath(FOLDERID_Fonts)` (`%WINDIR%\Fonts` fallback) across 5 atlas profiles: `Base` (`segoeui.ttf` -> `arial.ttf` -> `tahoma.ttf`, covering Latin-1, Latin Extended-A for `POL`/`TUR`, Cyrillic for `RUS`, and Arabic Base plus Presentation Forms A/B for `ARA`), plus on-demand CJK merge profiles `Jpn` (`YuGothM.ttc`/`YuGothR.ttc`/`meiryo.ttc`/`msgothic.ttc`), `Kor` (`malgun.ttf`), `ZhoCn` (`msyh.ttc`), and `ZhoTw` (`msjh.ttc`). Switching among all 11 non-CJK languages needs zero GPU atlas rebuild; switching into or between CJK profiles fences in-flight DX12 work (`idle(true)`, 500 ms bound), shuts down and reinitializes `ImGui_ImplDX12` cleanly between frames so no SRV descriptor leaks, builds only the active profile's glyph set, and releases CPU staging buffers after upload. When `bsx.draw.text` requests a stylized draw font that lacks a glyph in the active script, the renderer falls back to the active UI font automatically.
- **Arabic (`ARA`) shaping and RTL:** Arabic display text passes through a zero-dependency contextual shaper and visual RTL helper (`bsx/overlay/bidi_arabic.hpp`: U+0621..U+064A joining to Presentation Forms-B, 4 mandatory Lam-Alef ligatures, tashkeel stripping, simplified UAX #9 L2 visual run reversal, and bracket mirroring) at the ImGui draw boundary (`WidgetsV1`, panel titles, toasts, and foreground draw labels). Editable `InputText` buffers stay unshaped in logical order, ImGui `##`/`###` ID suffixes remain intact, and non-Arabic text takes a zero-allocation ASCII fast path.
- **ReShade font fallback:** Because ReShade owns its ImGui font atlas, the ReShade path probes `ImFont_FindGlyphNoFallback` on ReShade's active font for the active language's sample glyphs. When ReShade's font lacks those glyphs, the overlay falls back its own UI chrome to `ENG` (leaving `BSX.Locale/1` reporting the real language for mods), logs once to `BSX/bsx.log`, and displays a hint in **Status -> Overlay** pointing to `ReShade.ini` font settings.
- **Stable state across language switches:** ImGui `##` IDs, collapsible `ui.header` state, Lua tab/section IDs, and dragged Mini HUD window positions (`BSX.Overlay.hud.ini`, keyed by `panel_id`) stay stable when a panel or tab title changes language.

## Console boundary

The overlay uses `get_service("BSX.Lua.Console/1")`, declared in
[`../include/bsx/lua_service.h`](../include/bsx/lua_service.h). There is no link to BSX.Lua.dll and no Lua
execution in a render callback. Missing, older or disabled Lua hosts leave an
explicit unavailable message. The table is reacquired on each use.

The console retains the host's safe-tier whitelist, guarded memory APIs and
time/memory limits. It declares **no game IDs or site packs**: game helpers that
require them refuse. FFI, arbitrary native calls and raw writes stay absent.
Console filesystem operations, event subscriptions and timers are disabled.
`print` and returned primitive values are captured without invoking `__tostring`;
`bsx.log` also reaches `bsx.log` under `[<console>]` and retains its rate limit.
At most eight 4096-byte, NUL-free text chunks can wait; output retains at most
32 KiB. Ordinary syntax/runtime errors leave the console usable. Timeout, memory
exhaustion or a poisoned native state switches it off until restart and leaves
other scripts running. Native faults retain the existing host safeguards.

The default is read-only. The player can explicitly opt in by adding
`[Console]` and `Changes=1` to **BSX.Lua.dll.ini** (not the overlay ini), then
restarting. This is permission for interactively entered console text, not a
script-folder/hash approval and not a permission a service client can grant.
It exposes only the host's existing typed change helpers. Under default
`[Lua] ServerCommands=0`, `game.stats.add` still returns
`stat request semantics and FRAME calling context are not verified` without a
game pointer walk or native call. Console approval does not approve other scripts.

The console has no native-tier opt-in in this revision. Interactive text has no
static-file SHA-256 snapshot to approve: `[Native]` / `[Native.SHA256]` entries,
including an entry named `<console>`, never apply to it. `Changes=1` does not
expose `ffi`, `require`, `mem.write_*` or `cdal.patch`; use a separately reviewed
and approved native script for those operations. Native scripts retain their
`native: safety promises off` status in the overlay and are not labelled read-only.
Main's API-3 read helpers are available in the console, including callable
`game.stats` with `.read`, but their existing declared-ID and ownership checks
still apply. No console IDs/packs are declared automatically.

## Rendering, input and lifetime

`bsx_plugin_load` first reads `Enabled` from the host's existing per-plugin INI
snapshot. Without opt-in it logs the one off line and returns with no App or
workers. With opt-in it copies the BSX interface, registers available overlay
services and schedules discovery and an independent watchdog. The worker reads
the rendering settings, subscribes to `FRAME` and sets up ReShade or DXGI.
Plugin load makes no DXGI/D3D calls and never joins discovery. Discovery
creates no dummy window, factory, device, queue or swap chain.

The standalone worker waits for an already-loaded `dxgi.dll` and hooks its
`CreateDXGIFactory`, `CreateDXGIFactory1` and `CreateDXGIFactory2` exports. It does
not load DXGI itself. After the game's calls return, observers read those real
factories' vtables and install the four swap-chain creation hooks. A successful
creation callback copies the returned interface's address token, HWND and method
addresses into a bounded queue, retaining only the supplied queue object. It
does not AddRef the swap chain or call its methods. The worker waits for a later
FRAME, queries the direct queue and installs the copied Present/Resize hooks.
A live Present supplies additional interface method addresses for the worker;
ResizeBuffers1 must be hooked before readiness. No worker dereferences a stored
swap-chain address. **ExecuteCommandLists and D3D12Core are never hooked.**
Every DXGI detour forwards exactly once with unchanged caller arguments,
parameter/output pointers and native HRESULT. Observation/cleanup exceptions
cannot replace that result. In particular, Present1 no longer replaces dirty
rectangles or scrolling parameters; partial-presentation UI artifacts remain a
possible limitation. No game presentation request is expanded to hide them.
This FRAME milestone does not prove the game's private initialization finished;
discovery creates no GPU resources. All hooks use
CDAL `FunctionHook::install_at`, owner `BSX.Overlay`, priority 0. Original calls
run outside discovery locks. If the discovery lock is busy, the observer can
queue factory methods for the worker to hook later.
Nested Present/Present1 calls draw once.

The watchdog allows **120 seconds from plugin load** for the overlay to receive
its first BSX `FRAME`. From that callback, the overlay has **30 seconds** to
finish discovery. Later frames do not extend the deadline. If the first
`FRAME` arrives 40 seconds after load, discovery has until 70 seconds after
load. Neither limit is an INI setting.

On timeout, look for `off: overlay discovery timeout` in `BSX/bsx.log`. The
message says whether the first `FRAME` arrived and how far discovery got.
On standalone DX12, distinguish waiting for swap-chain creation, waiting for a
later `FRAME` after observing creation, and waiting for a successful outer,
non-test `Present` on that chain. For more detail, see
[diagnostics](#frame-generation-and-diagnostics).

The watchdog can switch the overlay off even if no frames arrive or a worker
blocks. It leaves in-flight calls and resources alone. Installed hooks stay
pinned and forward calls. Late results cannot re-enable the overlay. Restart
the game to retry. While discovery is pending or the renderer is busy, `FRAME`
skips UI work.

The early-plugin flag increases the chance of observing factory/swap-chain
creation, but asynchronous setup can miss it. Pre-existing factories/chains,
unobserved creation paths, missing FRAMEs or absent successful Presents therefore time out; there
is no fallback factory creation, swap-chain search or same-device queue guess.
Reaching the game with the overlay off is a valid refusal, not an overlay pass.

Creation supplies the exact direct command queue; a successful game Present must
then witness that same chain. No queue is inferred from another chain or a shared
device. GPU initialization waits until the player opens the UI (F10 by default),
after discovery is ready. One primary visible process-owned HWND is selected. UI/model
construction and console dispatch run on the bound FRAME thread. Present only
renders the resulting ImGui draw data under the same mutex. One ImGui context
and one DX12/Win32 backend belong to this plugin. Each submission slot has its own
command allocator/list and fence value. The slot sequence matches ImGui's upload
buffer ring, independently of the swap-chain index. Present obtains
`GetCurrentBackBufferIndex` immediately before recording, acquires only that
buffer with GetBuffer, transitions that buffer
from PRESENT to RENDER_TARGET and back, then submits on the exact witnessed queue.
It waits only when reusing a busy slot, for at most 500 ms; it no longer skips
draws merely because the previous submission is pending. Timeout disables the
overlay and retains its own in-flight GPU allocations. The borrowed swap-chain
interfaces and back buffer are released before the native Present call, including
on draw exceptions. No chain or back-buffer ComPtr persists between Presents.
Resize waits for submitted work before dropping overlay GPU state and rebuilding
lazily; even on timeout or cleanup failure it switches drawing off and **still
calls native ResizeBuffers/1 with the original arguments and returns its result**.
Only overlay-owned command/upload/font/descriptor allocations may be retained
when their fence cannot complete, never a game chain or buffer. This cannot
guarantee GPU recovery following an actual timeout. Nonblocking `DXGI_PRESENT_DO_NOT_WAIT` while drawing
refuses instead of intermittently omitting the UI. Device removal/reset disables
drawing, restores owned input interception and logs the reason. Restart to retry.

Creation inspection replaces the previous record for the same HWND (or reused
interface address), discards its readiness/queue association and retires its
GPU state. Rendering pauses while new creation metadata is pending. The new
chain needs its own successful Present before drawing; old identities are never
dereferenced or rendered from a background callback. A different HWND still
refuses input reassociation with a clear status. No swap-chain Release hook is
needed to clear references: none persist. The direct queue/device remain owned
while needed for submissions; native D3D12 queues/devices are parent objects,
not swap-chain/back-buffer owners. They are dropped on normal retirement.
D3D12 command lists do not AddRef
referenced resources ([Microsoft lifetime contract](https://learn.microsoft.com/en-us/windows/win32/direct3d12/recording-command-lists-and-bundles#reference-counting)).
This removes the overlay's contribution to the old-chain reference problem in
[CreateSwapChainForHwnd](https://learn.microsoft.com/en-us/windows/win32/api/dxgi1_2/nf-dxgi1_2-idxgifactory2-createswapchainforhwnd);
it is not proof that the reported crashes followed that chain of events.

The pinned DX12 backend is compiled through a local wrapper: backend assertions
throw caught exceptions and its otherwise infinite font-upload wait is bounded
to 500 ms. A failed/timed-out upload retains its temporary resources for process
lifetime. This trades a bounded initialization leak for avoiding unsafe GPU
cleanup. The wrapper also refuses the unused secondary-viewport factory call,
removing its eager DXGI import from the plugin. Only the existing game window is
supported. The fetched upstream sources and their licence headers stay untouched.

Single-sample RGBA8/BGRA8 SDR swap chains render ImGui directly onto the back buffer.
For HDR scRGB (`DXGI_FORMAT_R16G16B16A16_FLOAT`), HDR10 PQ (`DXGI_FORMAT_R10G10B10A2_UNORM`
with `DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020`), and 10-bit SDR (`DXGI_FORMAT_R10G10B10A2_UNORM`),
ImGui renders into an internal `R8G8B8A8_UNORM` target and composites onto the swap chain using
linear scRGB or BT.2020 PQ conversion scaled by `[Overlay] HdrPaperWhiteNits` (default `200`).
HDR compositing and frame-generation combinations (AMD FSR and NVIDIA
Streamline/DLSS Frame Generation) remain experimental. Any other unsupported
format or color space still refuses cleanly with a log line. ResizeBuffers1 presentation-queue
changes also disable drawing.
Proxy Present implementations use the same normal drawing fallback. When a
wrapper DLL such as NVIDIA Streamline (`sl.interposer.dll`, which the game loads
for DLSS) also implements a method the overlay already hooked in `dxgi.dll`,
the overlay keeps the `dxgi.dll` hook and logs the wrapper's name once. If no
swap-chain creation or successful Present reaches the hooks, discovery times out and
switches the overlay off. Any other second implementation refuses with
`off: multiple DXGI/DX12 method implementations (<first module> and <second module>)`.

## Frame generation and diagnostics

**Loaded frame-generation DLLs never disable rendering or trigger the warning.**
Crimson Desert can load its AMD provider with frame generation off. Module names
are diagnostic information only. The standalone renderer observes two signals:

- An optional shared observer uses existing ID 76 (`FrameGeneration::Configure_Call`)
  read-only to verify the six original `FF 15` call bytes and resolve the `ffxConfigure`
  import target, without placing any hook on ID 76 itself. A CDAL entry mid hook
  (owner `BSX.Overlay`, priority 0) at `ffxConfigure` checks the caller return address
  at `[rsp]` against `ID 76 + 6` to bind the game's FFX context, and a shared CDAL
  function hook at `ffxConfigure` (owner `BSX.Overlay`, priority `-1000`) observes
  successful enable **and disable** configure calls for that context while staying
  behind default priority-0 detours so other mods keep the game return address
  ([PF-167](../../docs/pitfalls/README.md#pf-167-midhook-on-a-call-site-and-earlier-chain-hooks-changed-callee-return-addresses)). Every configure call
  forwards unchanged, exactly once; failures preserve the previous state.
  The observer requires stored ID 76, an exact database match and the original `FF 15` call witness. The build label is not an allowlist. Missing IDs, a scan-only
  build, unreadable descriptors or hook conflicts leave normal rendering enabled.
  Installation runs after creation/FRAME/Present readiness on the discovery worker;
  its own setup faults leave the normal rendering fallback available.
- A sustained outer Present rate of at least `1.5x` per game FRAME over at least
  32 FRAMEs on the **selected chain** is additional evidence (avoiding false
  positives from minor asynchronous present/FRAME pacing jitter). Nested
  Present1/Present, test calls, occlusion, failed retries and other chains do not
  contribute. FRAME counts advance even when the renderer is busy and UI
  construction skips.

The state begins `unknown`, not `off`. A successful configure is a request seen
at our position in the shared chain, **not proof of the final provider state**:
another hook can pass a modified copy downstream. Diagnostics keep `ffx_request`
and `source` separate; `framegen_enabled` is inferred from these signals. A 1:1
application proxy can hide generated frames, and FRAME/Present scheduling can
affect the ratio. DLSS/XeSS currently have rate evidence only.

When evidence says on, the overlay **continues normal rendering** and displays
`frame generation is on: overlay may flicker; turn it off to use the overlay`
inline on the header bar (without shifting the tab bar or layout vertically).
This fallback may still appear only on real frames. Turning FG off should retain
normal rendering even while its DLL stays loaded. No game settings are changed.

**FFX UI composition is not enabled**, because replacing the provider's null
present callback without a verified composition/presentation queue contract would
interfere with the SDK's scene/UI composition ([AMD swap-chain integration](https://gpuopen.com/manuals/fsr_sdk/techniques/frame-interpolation-swap-chain/#ui-composition)).
See [third-party notices](../../THIRD_PARTY_NOTICES.md).

With `[Overlay] Debug=1`, `Overlay Debug: create forwarded` records a
swap-chain creation call returning through a hook. Check its `hr` for failure.
Look for `Overlay Debug: captured swap` after a later `FRAME` to confirm queue
inspection and `DX12 discovery complete` to confirm readiness. A wrapper name
such as `sl.interposer.dll` alone cannot establish that creation reached the hook.

Standalone capture logs identify the observed swap pointer, COM identity,
queue, HWND, Present address and implementation module.
They also record the queue's ExecuteCommandLists address and full module path,
as a read-only observation, to distinguish Agility from system D3D12Core.
While hooked Presents continue, once per second it logs the actual interval and:

- Per observed swap pointer: `presents`, `nested`, `accepted`,
  `presents_per_FRAME`, `drawn`, last `back_buffer`, and `gpu_waits`. `presents`
  includes test/nonblocking calls; `accepted` counts successful outer non-test
  calls. At most 16 pointers are retained. A zero FRAME denominator reports 0.000
  and cannot infer FG; check `game_frames` alongside the ratio.
- `framegen_enabled=unknown/off/on`, `source=none/configure-request/present-rate`
  (or both), `ffx_request`, `provider_loaded`, and
  `path=standalone/standalone-warning`. Loaded providers do not select the path.
- `game_frames` for the interval, `rate_presents`/`rate_frames` for the last
  completed selected-chain sample; cumulative `configure_calls`,
  `configure_failed` and `configure_rejected` (unrecognized descriptors).
- Global `input_received`, `input_forwarded` into ImGui, cumulative
  `input_overflows`, and `open`/`off`.
- `Overlay Debug input`: captured/selected swap HWND, attached/requested/pending
  observer HWND, foreground HWND, attached-thread and foreground-thread focus
  HWNDs, their thread IDs, cached focus flag and raw keyboard registration
  target/flags/count/error (at most 32 registrations inspected, never changed).
- `Overlay Debug keys`: cumulative messages, keys before focus filtering, keys
  sent to the shared observer, focus-dropped keys, raw/keyboard raw messages,
  focus changes and consumed messages. It includes last message/VK/modifiers,
  delivered KEY/reset counts and toggle matches/ignored matches. These counters
  start at the first diagnostic snapshot and work before the first UI open.
  Virtual key numbers are logged; text characters and console contents are not.
- `Overlay Debug lifetime`: creation/failure/replacement/resize/cleanup counts,
  last HRESULTs, selected identity, owned queue count and abandoned GPU state.
  Create and resize calls also log their native HRESULT/thread; creation logs
  HWND/output-slot and inspection logs the chain token/queue. The zero retained
  chain/buffer fields describe ownership between calls, not GPU completion.

The appended private window-input snapshot needs the matching updated BSX
loader. Older loaders keep the existing input-filter prefix working but log
`shared window snapshot unavailable`. F10 uses the shared hotkey service.

Per-swap counts and `input_received`/`input_forwarded` reset each interval; the
shared-input, KEY/hotkey and lifetime counters are cumulative. `back_buffer=-1` means no buffer was drawn for that
pointer; after refusal the last sampled index is retained. Counters continue
after a refusal if Present hooks were installed. They cannot enumerate unseen
proxy objects, count unhooked methods, or report during a stopped Present loop.
ReShade owns its presentation/input path and does not expose these standalone
counters, including any frame-generation interaction.

## Input routing

The toggle in both standalone and ReShade uses `BSX.Hotkeys/1` with no modifiers;
there is no separate toggle poll or overlay WndProc subclass. The shared
[window observer](../EVENTS.md#key-events-and-hotkeys-api-3) queues key callbacks
onto FRAME. Conflicts log both owners and both fire. While closed, F10 also
reaches the game. Keys=0 or a missing service leaves the overlay off with status
`shared hotkeys unavailable`. Other passive key subscribers still observe input
while the overlay is open, including typing.

While standalone UI is open and focused, its handler consumes keyboard/mouse
messages and raw-input dispatch, preserving foreground `DefWindowProc` cleanup
([Windows requirement](https://learn.microsoft.com/en-us/windows/win32/inputdev/wm-input)).
It copies keyboard/modifier state, UTF-16 `WM_CHAR`, Unicode messages, mouse
buttons/wheel and decoded raw mouse data into 512 fixed slots. Raw handles never
survive their message. FRAME drains the queue into ImGui; WndProc takes no renderer
mutex and does not call ImGui, Lua or GPU code. Overflow closes the UI and clears
queued/held input. Focus loss and close do the same. Lifecycle messages forward.

Raw relative/absolute mouse motion drives the visible ImGui software cursor,
bounded to the client area. Legacy cursor recentering is ignored after a raw
packet arrives. Legacy mouse buttons/wheel are used normally; raw edges are used
only when the existing registration specifies `RIDEV_NOLEGACY`, avoiding doubled
clicks/scrolling. There is no raw-input registration or raw-keyboard translation;
keyboard/text uses window messages. FRAME supplies current client dimensions,
positive elapsed time and queued input before each ImGui NewFrame. The initialized
Win32 backend retains platform/IME services with coordinated cursor ownership so no duplicate OS/software cursor appears while the overlay is open, leaving hardware/OS cursor position and clipping intact on close.

It does not block DirectInput, XInput, polling, already-held keys or the game's
own input layer. Release movement keys before toggling. It does not pause the
game. The [input ownership research](../../docs/research/INPUT_SYSTEM.md#passive-hotkeys-and-menu-capture)
does not establish a safe gameplay-context lease or cached-action reset, so this
fix does not write `AcceptEvents` or use movement gates as universal capture.
Already-held actions, polled keys/controller input and passive hotkey callbacks
can still leak while typing. If another subclass consumes a message first, neither shared keys
nor the overlay see it. The disabled handler is a passthrough; the shared subclass
forwards through `DefSubclassProc`. The DLL and hook slots have process lifetime; no hot
DLL unload or teardown under loader lock is supported.

## ReShade and widget versioning

On the discovery worker, exported ReShade add-on functions are discovered by module
enumeration, including renamed ReShade DLLs. When API 17 and its official ImGui
19191 function table are available, register the `reshade_overlay` callback and
place **no BSX DX12 hooks**. ReShade supplies its ImGui context, renderer and input
blocking. F10/Insert uses the shared BSX hotkey service. Its focus/input behavior
belongs to ReShade. If add-on registration or the exact table is unavailable,
log detection and attempt the standalone CDAL hooks. ReShade loaded later is not
dynamically adopted; restart with a consistent load order.

In Edit mode, BSX uses the Windows or ReShade pointer when one is already
visible. Some ReShade versions expose a copy of the mouse settings. If a
request to show the pointer does not stick, BSX draws an outlined arrow over
the menu and logs `ReShade cursor fallback active` once in `BSX/bsx.log`.
The arrow disappears in Play mode or when you close the menu. If the window
stays visible in Play, press F10 to edit it and click **Pinned** to unpin it.
The next F10 closes the window.

The complete ImGui table comes from the pinned upstream header and is selected
by `IMGUI_VERSION_NUM`; mismatched layouts are never cast to the known version.
The local frozen `WidgetsV1` vocabulary (text, separator, header, input, button)
serves both paths. On the FRAME thread it builds a bounded widget-command
snapshot for ReShade; the callback only replays that snapshot and records input
for a later FRAME. Standalone builds ImGui draw data directly on FRAME. These
are internal tables for the first window, not a public third-party panel ABI.
There is no second ImGui context when ReShade is the selected backend.
