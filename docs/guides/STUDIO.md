# CDAL Studio: port or start a mod in one window

CDAL Studio is a desktop app for players and mod authors. Players install, update and check CDAL in the [player view](#player-view). For authors it has a [basic mode](#basic-and-advanced-mode) with three choices: port your mod with your AI agent, ask the maintainer to port it, or enroll a mod already on CDAL. It does what [AGENTS.md](../../AGENTS.md), [PORTING.md](../agents/PORTING.md), [ENROLL.md](ENROLL.md) and the port scan do, in one place, without Python or a terminal.

It is Public Beta software. Nothing it does changes your mod's source: it reads the source and writes new files next to it, and only when you press a button.

There is also a command-line version, `cdal-studio`, with the same checks. AI coding agents and scripts can use it ([The command line](#the-command-line)).

## Install

1. Open the CDAL [releases](https://github.com/cdal-dev/CDAL/releases) page and download `CDAL-Studio-<version>-setup.exe` from the newest release. Releases from 0.7.1 on have it; for 0.7.0 and older, build Studio yourself as below.
2. Run it. It installs Studio for your Windows user only, so it needs no administrator rights, and adds it to the Start menu. Keep the folder it suggests: nothing of Studio goes into the game folder, and Set up warns when it is there.
3. The installer isn't signed yet, so Windows may say "Windows protected your PC". Click **More info**, then **Run anyway**. To check the file first, compare `Get-FileHash CDAL-Studio-<version>-setup.exe` in PowerShell with its line in the release's `SHA256SUMS.txt`.

Where each download goes:

| Download | Where | What it is |
|---|---|---|
| `CDAL-<version>.zip` | Unzip into the game's `bin64` | `cdal.dll` and the `CDAL` folder: what players install too |
| `CDAL-BSX-<version>.zip` | Unzip into the game's `bin64`, only for BSX plugins and Lua scripts | `BSX.asi` and the `BSX` folder |
| `CDAL-SDK-<version>.zip` | Unzip into a folder of its own **outside the game**, such as `C:\CDAL-SDK`, then choose that folder in Studio | Headers, `cdal.lib`, docs and tools for building mods |
| `CDAL-Studio-<version>-setup.exe` | Run it and keep its folder | The Studio app |

The SDK never goes into the game folder: its `lib\cdal.dll` would be a second `cdal.dll`, and its `bsx` folder mixes into the game's `BSX` folder. If that happened, see [The SDK unzipped into the game](#the-sdk-unzipped-into-the-game).

The SDK zip of the same release has Studio's command line, `tools\cdal-studio.exe` ([The command line](#the-command-line)). It is not the app: it has no window, and double-clicking it opens the installed app or, without one, says where to get it. `tools\README.txt` in the SDK says what each tool is.

To build Studio yourself on Windows 10 or 11:

1. Install [Rust](https://rustup.rs) and [Node.js 22](https://nodejs.org). The repository's `rust-toolchain.toml` picks the Rust version.
2. Install the [Tauri prerequisites](https://v2.tauri.app/start/prerequisites/): the Visual Studio 2022 C++ build tools. WebView2 is already part of Windows 10 and 11.
3. In a terminal, go to the repository's `studio/app` folder and run:
   ```
   npm ci
   npm run tauri build
   ```
4. The installers are in `target/release/bundle/` at the repository root (`nsis/` for the setup `.exe`, `msi/` for the `.msi`). The app on its own is `target/release/cdal-studio-app.exe`.

While working on Studio itself, `npm run tauri dev` starts it with live reload.

On a maintainer PC with the Command Center, the task **CDAL app update** rebuilds and installs Studio after every merge to `main` that changes it.

## Player view

A new install of Studio opens here. If you already worked on a mod in Studio, it opens in the author tools. **Mod author tools** and **Player view** in the sidebar switch between them, and Studio remembers your choice.

- **Home** finds the game through Steam and shows one thing to do next: **Install CDAL**, **Update**, or nothing. If the game has no ASI loader, it adds the official Ultimate ASI Loader; one you already have is never changed. When CDAL isn't ready for your game version yet, it says so in red.
- **Your mods on CDAL** lists the mods of yours that use CDAL, with the result from the [mod status website](https://cdal-dev.github.io/status/mods.html). **Working** means CDAL has the addresses the mod needs, not that the mod was tested in the game.
- **More** has the versions, automatic address updates, the BSX Overlay switch, **Repair** and **Uninstall**. You can remove only BSX and Lua, or CDAL too. Other mods and the ASI loader stay.
- **Diagnostics** shows what happened when you played: crashes, freezes, the mods that ran and features that were off. **Copy report** copies it for Discord.

Close the game before you install, update or uninstall.

## Basic and advanced mode

The author tools open in **basic mode**. It shows only what most authors need:

1. **Home** has three choices:
   - **Port it with my AI agent.** Choose your mod's source folder. Studio reads it, matches every address to CDAL, and on **Port** starts your AI agent in a copy of the mod ([Next: port it](#next-port-it)).
   - **Ask the CDAL maintainer to port it.** Opens the **Port my mod** form on GitHub ([We can port it for you](MOD_AUTHORS.md#we-can-port-it-for-you)).
   - **Enroll my mod.** For a mod already on CDAL: choose its folder and Studio opens **Enroll** ([5. Ship](#5-ship)).

   Smaller links under them port without AI, start a new mod, or read a built `.asi`. A problem on your PC, such as no CDAL in the game, shows at the top of Home with **Show me**, which opens Set up. One line under them says what happens after a game update, with a link to [GAME_UPDATES.md](GAME_UPDATES.md). Hover a choice for more detail.
2. **Port** is Map without the details: how many of the game addresses your mod uses are in CDAL, every address that is **gone from the game** or **not in CDAL yet** with its file and line, **Find and request IDs** for the ones not in CDAL yet, and **Next: port it**.
3. **Check** shows only the lines that need you; the passing ones fold into one line with **Show them**. Below them, **Build** and **Put it in the game** build the port and copy it into `bin64` ([Build it and put it in the game](#build-it-and-put-it-in-the-game)).
4. **Enroll** reads features from the `require()` calls in your source, named by any `cdal::Feature` (or from Port's plan before you port), shows status on your game build and **Copy the enrollment code and open Discord**: the one-line code goes on your clipboard for #mod-status. **use the GitHub form** is the other way ([ENROLL.md](ENROLL.md)). The optional Discord user ID is under **More options**; hover it for how to find yours.
5. **Lua scripter** (under Tools) opens the BSX Lua editor, Visual Flow builder, and Tweak pack editor in basic mode too. Generated hooks require Changes approval. Check the script log if a hook is unavailable. Recompile existing flows to pick up this check.
6. **Last game run** (under Tools) inspects the latest or archived CDAL session, crash or hang notes, off features, duplicate ASIs, foreign hooks, and log tails locally from `bin64` in basic mode too.

**Advanced mode** shows everything below: all five steps, the ID browser, Live log, Inspector, scan counts, feature cards with **Add ID**, plan, C++ per feature, scan report, **Save plan to the mod folder**, enrollment JSON and status on every game build. Turn it on with **Advanced mode** at the bottom of the sidebar or in Settings; Studio remembers the choice. Both modes scan identically.

## The five steps (advanced mode)

The left side of the window lists five steps. A dot shows each step's state: red means something needs fixing, green means done. You can go back to any step at any time.

### 1. Set up

Studio checks your computer without asking you anything:

- **The game.** It finds `CrimsonDesert.exe` through Steam and names the game build from the file itself, for example `1.0.0.3576`, and the folder it read. That is the build on your disk: while Steam hasn't installed a game update, it is the older one, and Studio names the newer build it knows. A build that came out after your Studio was made is named from the CDAL data in the game, which `Update CDAL.cmd` keeps current. When Steam has the game in more than one folder, Studio reads the first and lists them all; choose the `bin64` you play from.
- **CDAL.** It checks that `cdal.dll` is installed and that the `CDAL/` data covers this exact game build. It compares the `cdal.dll` version with the CDAL release Studio was made with: an older one gets a warning and the steps to update it (run `Update CDAL.cmd` in `bin64\CDAL` and answer `Y`, or unzip the newest `CDAL-<version>.zip` into `bin64` by hand, which the `Update CDAL.cmd` from 0.7.0 or older needs), and a newer one is noted.
- **The ASI loader and BSX.** Whether they are installed. The loader is recognised by the name inside its file, and Studio names the setting that keeps it from loading mods in `bin64` (BSX matters for BSX plugins and Lua scripts; warns if BSX has no plugins or the game build lacks checked BSX hooks). **BSX settings** on this page toggles `[BSX]` / `[Lua]` / `[Overlay]` INI options (including `Delay` 0-3600s, `Gamepad`, and `UncheckedBuild`, with tooltips; game restart needed for most changes).
- **The CDAL SDK.** The unzipped `CDAL-SDK-<version>.zip`. New C++ and BSX projects need it, for the headers and `cdal.lib`. Studio reads its version and warns when it is older than the CDAL Studio knows, or newer than the `cdal.dll` in your game (then you would build against features you can't test).
- **What is where.** A warning when files from the SDK are in `bin64`, when the SDK folder you chose is inside the game folder, or when Studio itself is installed there. Home shows these too, with **Show me**.
- **Studio's ID list.** Studio carries the list of CDAL IDs from when it was built, and gets the newest one from CDAL's data releases on GitHub by itself, once a day (**Settings > ID catalog > Update from GitHub** does it now; if GitHub rate-limits anonymous requests, Studio says why and you can sign in with the [GitHub CLI](https://cli.github.com)). When your CDAL data covers a game build the list doesn't know, Studio says so. Choosing the newest SDK also works: Studio uses the SDK's newer list by itself, with no restart.
- **Python and the GitHub CLI.** Optional. Only the request and site-pack tools need Python.

A failed check names the problem and has a button that fixes it or shows how: choose the game folder, open the CDAL releases page, choose the SDK folder. If Steam doesn't know the game (a copy outside Steam), choose its `bin64` folder by hand.

Fixed something outside Studio, such as unzipping CDAL into `bin64`? Switch back to the Studio window: it checks again by itself.

Below the checks, **.asi mods in bin64** lists every mod installed in the game. Mods that already go through CDAL are green. Click any mod to see what it uses ([Only have the .asi?](#only-have-the-asi)).

### 2. Start

There are two choices:

- **Port my existing mod.** Choose the folder with the mod's source code (C, C++, Rust, C# or Lua), or drag the folder onto the Studio window from any step. Studio remembers recent folders, and opens the last one again when it starts.
  - A download from GitHub or Nexus often unzips into a folder that only holds one more folder (`My-Mod@1a2b3c4\My-Mod\src\...`). Studio opens the inner folder, so paths read `src\...`.
  - Studio names the mod from the folder: `Owner__My-Mod@1a2b3c4` and `My-Mod-main` become `My-Mod`. Change the name on Map.
  - A recent folder that was moved or deleted is taken out of the list, with a message.
- **Only have the .asi?** See [below](#only-have-the-asi).
- **Make a new mod.** Pick a kind, type its name and press **Create project**:
  - **C++ mod (.asi):** CMake project with the process check, a worker thread, `cdal::init()`, one `require()` per feature and a hook owned by your mod. It links `cdal.lib` and doesn't ship `cdal.dll`.
  - **BSX plugin (C):** a BSX plugin that lists its IDs, so BSX checks them before loading it (also offers a **HUD** template using `BSX.Overlay.UI/1` and `BSX.World/1`).
  - **BSX Lua script:** a `script.json`, `main.lua` and `settings.ini` (`basic`, `panel`, `gameplay`, `tweak_pack` or `visual_flow` template). It needs no compiler.

  Each project also has a README and an AGENTS.md for your AI agent. Studio won't write into a folder that already has files in it.

#### Only have the .asi?

A built mod can't be ported: the port changes the source code, and an `.asi` has none. But Studio can say what the mod uses and get you to the source. Press **Only have the .asi?** on Start, drop the `.asi` onto the window, or click a mod on Set up. Studio reads the file (it never runs it) and shows:

- **Whether it already uses CDAL** (it loads `cdal.dll`). Then there is nothing to port.
- **Its byte patterns.** Many mods keep the patterns they search the game for as text, or as bytes with a mask, inside the `.asi`. Studio lists each one with the CDAL IDs it matches and their status on the current game build. A pattern whose IDs have no address on the current build probably fails in the mod too, so that feature is likely broken on this game version.
- **Its hook library** (MinHook, SafetyHook, Detours...), whether it checks for `CrimsonDesert.exe`, and the DLLs it loads.
- **Where its source may be.** GitHub and Nexus links written inside the file. With a GitHub link, **Get the source and port it** downloads the source into `Documents\CDAL Studio\sources` and opens it on Map. A second press opens the copy already there.

No link? The mod's Nexus page often links its source; otherwise ask the author. Without the source, the [ID request tool](REQUEST_IDS.md) records the game addresses the mod uses by running it in the game. Porting someone else's mod is fine for your own use; publishing the port needs the original author's permission.

### 3. Map (porting only)

Studio runs the port scan on your source, the same as `python -m cdal_tools port-scan`. Lines that are only a comment (`//`, a block comment line, `;` or `--`) don't count, so a pattern or a hook call you commented out won't show up; `#define` lines do. It reads what your CDAL build compiles, and copied files once ([PORTING.md](../agents/PORTING.md#step-1-scan-the-mod)). It then shows:

- **Each byte pattern** in your code, with the CDAL IDs that have the same bytes and their status on every game build.
- **Hardcoded addresses** that equal a CDAL address.
- **Hook and patch calls** through MinHook, SafetyHook, Detours or `VirtualProtect`, each with the CDAL recipe that replaces it.
- **The start-up checks**: whether `DllMain` checks the process and starts a thread.
- **Other programs**: an `.asi` or DLL the mod carries or loads, and checks of the game's file hash or version. For each program, **Your mod has more than one part** asks for its source: **Choose folder…** adds it to the copy under `parts/`, so the agent ports both in one job; **I don't have it** lists it as not ported ([PORTING.md, recipe 12](../agents/PORTING.md#recipe-12-a-mod-that-carries-or-loads-another-program)).

Studio groups the findings into **features**. It links each hook call to the pattern it gets its address from (a pattern in the same function, in a function it calls, such as `target = ScanForX(); SafetyHookMid::create(target, ...)`, or a pattern kept as a named constant or `#define` that the hook's function uses, such as `static const char* kApply = "48 8B ...";` in a header and `FindPattern(kApply)` at the hook), and puts the pattern in the hook's feature; everything else is grouped by source file. The link is a text match, so check it. Rename them, move IDs between them, or add an ID with the typeahead (Enter adds the first match). Each feature becomes one `require({...})` in the plan. Your cards stay as you left them while you visit other steps; **Scan again** asks before it starts them over.

**Include bundled libraries** also reads folders such as `minhook/`, `safetyhook/` and `third_party/`. Leave it off unless your own code lives there.

The output tabs show:

- **Plan:** the feature table and the steps, as in PORTING.md.
- **C++:** for each feature, the `require()` call and a `FunctionHook`, `MidHook` or data read for every ID, with your mod as the owner.
- **AI agent:** a prompt for any AI coding agent. It names the CDAL SDK folder you chose and tells the agent to follow AGENTS.md and the plan.
- **Scan report:** the full port-scan report.

**Save plan to the mod folder** writes `cdal-port-plan.md`, `cdal-port-features.cpp`, `cdal-port-ids.md` (what each ID is), `cdal-agent-prompt.txt` and `cdal-port-scan.md` there. It changes nothing else. The port scan (here and in `port-scan`) and Check skip files whose names start with `cdal-port-` or `cdal-agent-`, since they name patterns without being the mod's code.

A pattern written as several string literals on consecutive lines (`"48 8B 05 "` then `"?? ?? ?? ??"`) is read as one pattern, as the compiler joins them. When a pattern's bytes match both a retired code ID and a current struct offset read from the same instruction, Studio treats the code as gone (the offset can't stand for a hook site).

Patterns with no CDAL ID are listed in two boxes:

- **Gone from the game:** the bytes match a retired ID. The current game no longer has that code, so this part of the mod already doesn't work, ported or not. Don't port the pattern: move the part to what the retired ID's description names instead. After **Next: port it**, Check lists each one with the fix (below).
- **Not in CDAL yet:** the game still has the code but CDAL has no ID. Request an ID for an address other mods could use too ([REQUEST_IDS.md](REQUEST_IDS.md)): **Find and request IDs** starts the SDK's request tool (`tools\request-ids.ps1`) in a PowerShell window, where it asks its questions, records every address your installed mod uses in the game and fills in the request. It needs the SDK folder (Set up or Settings) and Python. Put an address only your mod needs in your site pack ([PACKS.md](PACKS.md)).

#### Next: port it

The box under the counts offers three ways. **Ask the maintainer** opens the **Port my mod** form with your mod's name filled in. The other two both make a copy of your mod next to it, `<folder>-cdal` (or `-cdal-2` and so on), without build output folders, and work there: your own folder never changes. Studio then opens the copy, so Map and Check follow it. Choose the CDAL SDK folder first (Set up or Settings): the prompt names it and the build needs it.

**With an AI agent.** Studio puts the plan, the per-feature C++, the prompt and the scan report in the copy, then starts the agent there. It shows a button for each agent it finds on your PC:

- **Claude Code** and **Codex CLI** start in a new window titled **CDAL port**, in the copy, already asked to read the prompt file and port the mod.
- **Cursor** and **VS Code** open the copy with the prompt on your clipboard: paste it into their AI chat in agent mode.
- **Another AI** makes the copy and copies the prompt, for any other tool that can edit files.

Studio's part ends when the agent has started. The port happens in the agent's window, which can take a while: answer its questions there (look for **CDAL port** on the taskbar if it opened behind Studio). Studio switches to Check, which only watches: it checks the copy again each time the agent saves a file. The agent ends by writing `cdal-port-handover.md`, which Check reads (below). When the agent is done, build and test the result.

![The Without one tab, listing what Studio sets up for you](img/porting/studio-port-without.png)

**Without one ① ("Set it up for me" ②).** Studio does the parts with one right answer, in the copy:

1. Adds `cdal_port.cpp` and `cdal_port.hpp` next to `DllMain`: the process check, `cdal::init()` the first time a feature asks (from your mod's own thread, never `DllMain`), `cdal_port::require(feature, {ids})` that logs why a feature is off, `cdal_port::owner()` for hook options, and a `<mod>.cdal.log` file next to the mod.
2. Makes `if (reason == DLL_PROCESS_ATTACH && !cdal_port::in_game_process()) return TRUE;` the first line of `DllMain`.
3. Adds CDAL to the build: `cdal_port.cpp`, `CDAL_SHARED`, the SDK's `include` folder and `cdal.lib`, in the first `CMakeLists.txt` that builds a DLL and in every Visual Studio project that does. Any other build system gets a to-do item.

Nothing else changes, so the copy still builds and runs like your mod. What is left is on **Check**, under **Left to port**: one item per hook, with the file and line, the pattern it uses, the CDAL ID that replaces it and the code to paste in place of the old call. The code names your own detour and the variable that held the original, also when the old call sits inside an `if` or passes them through casts such as `(void*)&MyDetour`. A set-up call such as `MH_Initialize` is its own item: delete it once the hooks are moved. Items that wait on a CDAL ID are listed apart from yours. The last item, taking the old hook library out of the build, ticks itself off once no hook call is left and Check finds no MinHook, SafetyHook or Detours in the build files.

The feature name in each `cdal_port::require("Feature", {...})` is what Check counts as one feature and what **Enroll** shows players, so give each its own name (the code Studio gives starts with the plan's feature name). [Moving your .asi mod onto CDAL](PORTING_GUIDE.md#way-a-with-cdal-studio) walks through this with screenshots.

![Gone from the game: the old hook, CDAL's note and the code for its replacement](img/porting/studio-check-gone.png)

Each part that uses code the game no longer has gets an item under **Gone from the game** ①, with CDAL's note on the retired ID ② (why it went, what to use now) and one of two fixes:

- **Use the replacement.** When the note names current IDs, the item names them and gives the code ③: a hook on the first one it can hook (a mid hook when it is an instruction inside a function), or, when the note says to read a global or a struct offset instead, a `require()` with the reads. The replacement is a different place in the game, so read its description and rewrite the callback for its registers and arguments.
- **Needs mapping again.** When no current ID covers the code yet, **Request a new place** ④ opens CDAL's **Request an ID** form on GitHub filled in: what the old code did, the mod's old patterns and the mod's name. Add what your mod does there and submit it. The maintainers find the place with the same effect on the current game and add an ID; with the next CDAL data, Check shows the item with that ID and its code. Until then keep the feature switched off with `require()` so the rest of the mod runs. An item ticks itself off when a fresh scan no longer finds its old call and patterns. The code assumes the install function returns `false` for "off"; change that to how your function says it, and read the ID's description first (registers, offset).

### 4. Check

Studio checks AGENTS.md's "Done means" list against your source when you open this step, and again by itself each time you save a file in the mod's folder. Keep the step open beside your editor while you port, and watch the red lines turn green. **Check again** runs it by hand. The list:

- `DllMain` only checks the process and starts a thread. Studio reads its CDAL build body and the functions it calls, and names each call that doesn't belong there.
- The thread calls `cdal::init()` and logs `cdal::last_error()`.
- Each feature has one `require()` with all its IDs.
- No retired IDs. IDs with no value on your game build are flagged.
- No game address, RVA or byte pattern is left.
- Every game hook and patch goes through `cdal::hooks` (Win32 and DirectX hooks may stay), and no MinHook, SafetyHook or Detours is left in the build.
- The build defines `CDAL_SHARED`, links `cdal.lib` and doesn't ship `cdal.dll`.
- No other program is left unported (verified non-PE `.rc` data assets and Windows/graphics DLL loads don't count), and no check of the game's file hash or version is left.

At the top, Check shows **Fully ported** or **Partly ported** with what's left (IDs waiting for a value with **Request it**, unported programs, site-pack work, disabled features) plus non-blocking `cdal-port-handover.md` agent notes. Red lines override a "fully ported" handover.

Red lines must be fixed before you publish. Yellow ones are worth a look. Each line names the file and line it found. The step also works out the **"Requires CDAL x.y"** line (e.g. `0.8` for `func_start` / `find_in_func`, `0.9` for `find_ptr`, `0.9.2` for `read store32`) for your mod page, and compares it with the `cdal.dll` in your game: if yours is older, it says so before you test. **Copy as a checklist** gives the list as Markdown.

Studio checks `script.json`, `uses`/`needs_ids` (including `"photo"`), `locales/*.json`, `game.photo.*` and missing/retired IDs. `game.focused_player()` and `character_changed` require `[Lua] SnapshotProvider=1`.

#### Build it and put it in the game

Under the checks, **Build it and put it in the game** does the two steps after a port:

1. **Build** builds the mod (Release, x64). A `CMakeLists.txt` at the mod's root is built with the CMake that Visual Studio installs (or one on `PATH`) into `build\cdal-studio` in the mod's folder; otherwise the first `.sln` (or `.vcxproj`) is built with MSBuild. It needs Visual Studio 2022 or its Build Tools with "Desktop development with C++" (and "C++ CMake tools for Windows" for CMake). Studio shows the file it built, or each error with its file and line; **Show the build output** has the rest.
2. **Put it in the game** copies `.asi` mods to `bin64\<name>.asi`, or BSX plugins (exporting `bsx_plugin_query`) to `bin64\BSX\plugins\<name>.dll`, backing up any existing file first. Close the game first; remove differently named old builds yourself.
3. **Open the Live log** follows `CDAL\hooks.log` while you test.

A mod built some other way (a script, another compiler) gets an error saying so: build it as you always do.

### 5. Ship

1. **The enrollment file**, filled from your source as in `cdal enroll --source` (from the Map plan while the source has no `require()` yet). Check the names, mark **Core** features and add your Nexus page; [ENROLL.md](ENROLL.md) says what enrolling gives you.
2. **Status on every game build.** "Keeps working", "some features off" or "broken", worked out the same way as the [mod status board](ENROLL.md#what-the-status-means).
3. **Send it**: **Copy enrollment code** for Discord, use **Enroll a mod**, or save `<key>.json`. File errors (like forbidden characters) block saving until fixed. A partly ported mod needs a confirmation tick first, with ready mod-page text whenever features are off.
4. **Test in game** (advanced mode only). The steps, with a button to the Live log.
5. **After a game update** (advanced mode only). What you and your players do then: you nothing, players `Update CDAL.cmd` ([GAME_UPDATES.md](GAME_UPDATES.md)).

## Tools

- **ID browser.** Search every CDAL ID by name, words from its description, or number: "apply stat delta" finds `StatusComponent::ApplyStatDelta` first. Filter by kind, area or "has a value on my game build". Each ID shows what it is, the registers or arguments, its checked prototype, its address and status on every build, and its signatures. Copy buttons give the C++ name, the C name, the `script.json` entry or the short `ids::` name.
- **Live log.** Follows `CDAL\hooks.log` while you play: every hook and patch, its owner and chain, refusals with their reason, and mods that hooked the same place without CDAL. **What went wrong** explains each refusal in plain words, for example a conflict with another mod's patch or an ID with no address on this build, and links to the ID in the ID browser. Hover a line for the same explanation. **Only my mod** and **Only problems** filter the list. When your mod writes its own log next to the game, Studio shows that too.
  - It reads only the lines added since the last look, so a long session costs nothing. A log over 2 MB opens at its last 2 MB.
  - When the game starts again, the log starts over: Studio notices, clears the list and counts the restart.
  - The list follows new lines while you're at the bottom. Scroll up to read, and **Jump to the newest lines** brings you back.
- **Lua scripter.** For hand-authored scripts, Studio checks [API 10 abilities](BSX_ABILITIES.md) and their approval requirements. Create mods from **Starter templates** (**Tweak pack (no code)**, **Visual Flow**, Lua), **Working examples** (including [Crimson Frame](../../bsx/lua/cookbook/crimson_frame/README.md)), **Custom features** (modular packs + **Helper Kit**), or **AI Assist**, edit `BSX/scripts/` in CodeMirror 6 (`Ctrl+S` saves in all modes, highlighting, autocomplete, hover, diagnostics), browse **Full API** (**In-game**, **Preview**, **Known issue** badges, `bsx.i18n`/interaction events), **Recipes**, and **Guide**, use `tweaks.json` v6 (**Tweaks** + **Live Preview**) or `flow.json` (**Visual Flow**, 2D HUD canvas, camera/HUD/blood/physics actions, live pickers -> `main.lua`, API 9; refuses to overwrite hand-authored `main.lua`), manage scripts (**Import .zip**, **Enable**/**Disable**, **Approve**/**Revoke**, **Launch Game**), **Hot Reload**, **Game Console** (`[Lua] DevMode=1`), **VS Code**, offline tests (`bsx-lua-run --mock-world`), and **Export .zip** (`bin64/BSX/scripts/…`, `INSTALL.txt`, Nexus text).
- **Inspector.** When `[Lua] DevMode=1` is active (1-click opt-in; `[Lua] SnapshotProvider=1` defaults on, and read-only over MCP `inspect_game` / `search_items`), view live player/world flags, **UI State** (`world_map_open`, `main_menu_open`, `menu_open`), XYZ coordinates, nearby actors (`SnapshotProvider=1`), live **Event Spy**, paginated searches across all live **Tables** (`items`, `recipes`, **Wwise Audio**, **Observed Audio**, etc., `-> Tweak` / `-> Flow`), shared `game.hooks` overrides (`BSX/lua_overrides.ini`), and C++ `.asi` overlaps (`CDAL/hooks.log`).
- **Last game run.** Reads `CDAL\session.json`, kept archives in `CDAL\runs\*`, crash/hang/exit notes (with copyable `Signature:` lines and suspect lists), features that are off (with structured `error_code` badges), hooked modules, duplicate ASIs, foreign hooks, archived binaries, and `hooks.log` / `bsx.log` tails locally from `bin64`, and copies a plain-text summary.
- **Settings.** Advanced mode, the language ([TRANSLATING.md](../maintainers/TRANSLATING.md)), game/SDK folders, author name, ID catalog, theme, **App size** (`75%–125%`), **Script font size**, **Copy MCP config**, and Studio log.

### Keyboard

| Keys | Goes to |
|---|---|
| Ctrl+1 to Ctrl+5 | The five steps (Ctrl+1 to Ctrl+3 in basic mode: Port, Check, Enroll) |
| Ctrl+K | ID browser, with the search box ready (advanced mode) |
| Ctrl+L | Live log (advanced mode) |
| `Ctrl+-` / `Ctrl+=` / `Ctrl+0` | Zoom UI out, in, or reset |

Studio remembers the window's size and place.

## When something goes wrong

Studio says what failed and what to do next, on the screen where it happened. Behind that:

- **A black window opens and closes at once.** You started `tools\cdal-studio.exe` from the SDK. That is Studio's [command line](#the-command-line), not the app. Install the app from `CDAL-Studio-<version>-setup.exe` ([Install](#install)) and start **CDAL Studio** from the Start menu. Since 0.7.5, double-clicking `cdal-studio.exe` opens the installed app, or explains this and waits for Enter.
- **The Studio log.** Studio writes everything it does, and every error with its reason, to `studio.log`. On Windows it is in `%LOCALAPPDATA%\dev.cdal.studio\logs\`. **Settings > Studio log** shows the end of it and has **Open folder**. If Studio itself crashes, the log has a `PANIC` line saying where.
- **Report a bug.** **Settings > Make a report for a bug**, then **Copy report**. The report has the Studio version, the game build, the catalog, the set-up checks and the end of the Studio log, with your user folder replaced by `%USERPROFILE%`. Paste it into a GitHub issue or the Discord server.
- **"Holds more than 60000 files and folders".** You chose a drive or your whole user folder. Choose the folder with the mod's own source.
- **No patterns found.** The scan found no byte patterns, addresses or hooks. Check you chose the source folder, not the folder with the built `.asi`. If you only have the `.asi`, the [ID request tool](REQUEST_IDS.md) finds the addresses it uses by running it in the game.
- **"Studio hit a bug here".** Something inside Studio failed. The window keeps working; the details are in the Studio log. Make a report for a bug (above) and send it.
- **"Studio's settings were damaged".** Studio couldn't read `settings.json`, kept it as `settings.json.bad` and started with defaults. Choose the game and SDK folders again on Set up if they aren't found.
- **Studio still looks busy after "Port it with my AI agent".** It isn't: the agent works in its own **CDAL port** window ([Next: port it](#next-port-it)).
- **Studio shows an older game build than you expect.** Steam hasn't installed the game update yet: let it finish, then switch back to Studio. If Set up names a folder you don't play from, choose your `bin64` with **Game folder…**.
- **Statuses look out of date after a CDAL update.** Press **Settings > ID catalog > Update from GitHub** ([Studio's ID list](#1-set-up)), or **Load from a folder** there for a new SDK or a repository checkout. If a catalog you loaded this way is later moved or damaged, Studio says so when it starts and uses its built-in one.

Your settings are in `%APPDATA%\dev.cdal.studio\settings.json`. Delete that file to start over.

### The SDK unzipped into the game

Set up warns **CDAL SDK files in the game** when `bin64` has the SDK's `include\cdal\cdal.hpp` or `lib\cdal.dll`. To fix it:

1. Close the game.
2. Unzip `CDAL-SDK-<version>.zip` again into a folder of its own, such as `C:\CDAL-SDK`, and choose it in Studio (**SDK folder…** on Set up, or Settings).
3. Delete from `bin64` what only the SDK has: the folders `include`, `lib`, `docs`, `python`, `db`, `tools` and `examples`, and the files `README.md`, `CHANGELOG.md`, `AGENTS.md`, `CLAUDE.md`, `CONTRIBUTING.md`, `llms.txt`, `LICENSE` and `THIRD_PARTY_NOTICES.md`. Keep `cdal.dll` and the `CDAL` folder, and the licence files inside `CDAL`.
4. If you use BSX: the SDK's `bsx` folder went into the game's `BSX` folder. Delete `bin64\BSX` and `bin64\BSX.asi`, then unzip `CDAL-BSX-<version>.zip` into `bin64` again. Your own BSX plugins and scripts are in `BSX\plugins` and `BSX\scripts`: copy them out first.
5. Studio installed into the game (**CDAL Studio in the game folder**): run `uninstall.exe` in that folder, then run the setup again and keep its folder.

## The command line

`cdal-studio` runs the same checks without the window. The SDK zip has it as `tools\cdal-studio.exe` (from 0.7.1). Or build it with `cargo build --release -p cdal-studio-cli` from the repository root; it is `target/release/cdal-studio.exe`.

Run it from a terminal: in File Explorer, open the SDK's `tools` folder, click the address bar, type `cmd` and press Enter, then type a command below. Double-clicking `cdal-studio.exe` runs no command: it opens the installed Studio app, or explains where to get it and waits for Enter. When you start it from Explorer with a command (a shortcut, or a folder dropped on it), it waits for Enter at the end so you can read the result. It never waits when its input or output is redirected, so scripts and AI agents are not held up.

```
cdal-studio doctor                         find the game and check CDAL, its data, the ASI loader and BSX
cdal-studio status                         what a player has, what is out, and the next thing to do
cdal-studio install --bsx --loader         install or update CDAL, BSX and an ASI loader (--bsx, --loader optional)
cdal-studio uninstall --yes                remove CDAL and BSX; scripts, settings, other mods and the loader stay
cdal-studio uninstall --bsx-only --yes     remove only BSX and Lua; CDAL stays
cdal-studio ids apply stat delta           search the IDs; an ID number shows that ID in full
cdal-studio scan <mod source> -o scan.md   the port scan (same report as port-scan)
cdal-studio plan <mod source> --name "My Mod" --sdk <SDK folder> -o <folder>   (--part core.asi=<its source>)
cdal-studio setup <mod source> --name "My Mod" --sdk <SDK folder>   "Set it up for me": the copy, set up, and what's left
cdal-studio todo <copy>                    what's left to port in that copy; exit 1 while items are open
cdal-studio check <mod source>             the "Done means" checks, the verdict and what's left; exit 1 on a failure
cdal-studio build <mod source> --install   build it (Release, x64) and copy the .asi into the game's bin64
cdal-studio new cpp --name "My Mod" --sdk <SDK folder>
cdal-studio enroll [--source] <mod source> --name "My Mod" --author me -o my-mod.json   (--code, --pinned-addresses, --bsx-plugin, --public-ids)
cdal-studio inspect MyMod.asi              a built mod: its patterns and their IDs, hook library, source links
cdal-studio fetch <GitHub link> --dir <folder>   download a mod's source; prints the folder to port
cdal-studio hooks --owner "My Mod"         read CDAL\hooks.log, with what to do under each refusal
cdal-studio last-run [--game <bin64>] [--run <id>]   read the latest or archived CDAL session, notes, off features and logs
cdal-studio bsx-config --set Lua.DevMode=1             read or update BSX, BSX Lua and Overlay INI switches
cdal-studio mcp [--game <bin64>] [--sdk <folder>] [--allow-deploy]   Model Context Protocol stdio server
```

Add `--json` to any command for JSON output, and `--catalog <folder>` to use a newer `docs/reference/ids.json`. An ID's JSON also gives `why_none` per build. `cdal-studio help` lists every option.

## For maintainers

- The Rust workspace is at the repository root ([studio/README.md](../../studio/README.md) lists its parts): `studio/core` (the checks, shared by the app and the command line), `studio/cli` and `studio/app/src-tauri`. The UI is Svelte 5 in `studio/app/src`.
- `studio/core` embeds `docs/reference/ids.json` when it is built. Rebuild Studio after `python -m cdal_tools gen` changes the catalog.
- The port scan copies `python/cdal_tools/port_scan.py`, and the enrollment rules copy `python/cdal_tools/mods.py`. When either Python file changes, change the Rust copy too, then run `cargo test --workspace` and `python -m pytest python/tests/test_studio_parity.py` (it compares both scans on the examples, and skips when `cdal-studio` isn't built).
- Before a pull request: `cargo test --workspace`, and in `studio/app`, `npm run check` and `npm run build`.
