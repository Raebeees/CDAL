# Quickstart

CDAL is a shared address library for Crimson Desert mods. Mods need to know where things are inside `CrimsonDesert.exe`: a function to hook, a global to read. CDAL gives each such place a permanent number, its **ID**. A mod asks CDAL for an ID and gets the address for whatever game version is running, so a game patch needs one CDAL data update instead of a new release of every mod.

Jump to your part: [Players](#players) or [Plugin authors](#plugin-authors).

## Players

### Before you start

You need:

1. **Ultimate ASI Loader** in the game's `bin64` folder (its `winmm.dll`), the same loader most `.asi` mods ask for. An `.asi` file is a mod in DLL form that this loader starts with the game.
2. **A mod that uses CDAL.** On its own CDAL does nothing.

### Install CDAL

1. Download `CDAL-<version>.zip` from the [releases](https://github.com/cdal-dev/CDAL/releases) page (or from Nexus Mods).
2. Unzip it into the folder that holds `CrimsonDesert.exe`. On Steam that is `steamapps/common/Crimson Desert/bin64`. You get `cdal.dll` and a `CDAL/` folder beside the executable.
3. That's all. Mods that use CDAL find it on their own, and mods that don't are unaffected.

Install CDAL by hand, once for all your mods. Never install a second `cdal.dll` from a mod's own zip; there must be one per game folder.

To check it is working, start the game with a mod that hooks through CDAL (a **hook** redirects a game function to the mod's code). `bin64\CDAL\hooks.log` lists every hook placed through CDAL, which mod owns it, and any other hook found at the same address.

To remove CDAL and BSX, close the game, open `bin64`, type `powershell` in the address bar, press Enter and run `& '.\CDAL\Update CDAL.cmd' -UninstallCdal`. Mods that need them then stop loading. The ASI loader, other mods and your BSX scripts and settings stay; add `-DeleteUserFiles` to delete those scripts and settings too. To remove only BSX and keep CDAL, use `-UninstallBsx` instead. [CDAL Studio](STUDIO.md#player-view) does both with buttons. Don't delete the folders by hand: other mods can keep files in them.

### After a game patch

Short version: you run one tool, and mods on CDAL need no update. [What happens when the game updates](GAME_UPDATES.md) explains both what players do and what mod authors do.

Mods that use CDAL keep running, with at most single features switched off until the new addresses are out. To get them:

1. Close the game.
2. Double-click `Update CDAL.cmd` in `bin64\CDAL`. If Windows says "Windows protected your PC", click **More info**, then **Run anyway**.
3. It finds the game, downloads the CDAL data for your game version (`CDAL-data-<build>.zip` from the [releases](https://github.com/cdal-dev/CDAL/releases) page), checks it, and puts it into `bin64\CDAL`. It changes nothing else.
4. If a newer CDAL release is out, it asks `Install CDAL v<version> now?`. Type `Y` and press Enter to install it, or just press Enter to skip it.

Run it again whenever a mod's page asks for newer CDAL data: the same zip is refreshed when mods get new IDs.

#### Installing a newer CDAL release

`Update CDAL.cmd` compares the version of your `cdal.dll` with the newest release (with no `cdal.dll` at all, it offers to install the newest release). When yours is the newest, it says `CDAL v<version> is installed, the newest release.`, and offers to update a BSX that isn't from that release. When you answer `Y` to a newer one, it:

1. downloads that release's `CDAL-<version>.zip`, and `CDAL-BSX-<version>.zip` too if you have BSX (`cdal.dll` and `BSX.asi` must come from the same release), and checks both against their SHA-256 on GitHub;
2. copies your old `cdal.dll`, `BSX.asi`, `BSX.Lua.dll` and `BSX.Overlay.dll` to `bin64\CDAL\backup\<old version>`, so you can go back by copying them back;
3. installs the new files. It keeps your `BSX\bsx.ini`, `BSX\plugins\BSX.Overlay.dll.ini`, and the CDAL data this tool installed, which is at least as new as the release's.

You need a newer release only when a mod's page asks for one, for example "Requires CDAL 0.7". Skipping it is fine. Automatic updates never install a release: they only show a notification that one is out.

The `Update CDAL.cmd` that came with CDAL 0.7.0 or older can't install a release: it only says that one is out. To get from 0.7.0 to a newer release, install that release by hand once (unzip its `CDAL-<version>.zip`, and `CDAL-BSX-<version>.zip` if you have BSX, into `bin64`, replacing the old files). From then on, `Update CDAL.cmd` asks and installs releases itself.

#### When there's no data for your game version yet

After a patch, `Update CDAL.cmd` checks delivery on the [Hub](https://cdal-dev.github.io/status/).

| It says | What it means |
|---|---|
| "CDAL data is being checked ..." | CDAL is checking the new data. |
| "CDAL data is being published ..." | The ZIP and catalog are being published. |
| "CDAL download verification failed ..." | A download failed verification. Try again later. |
| "CDAL download status unknown ..." | The updater cannot confirm delivery. Try again later. |

Your mods can keep running with some features switched off. Discord’s `#updates` links to the GitHub release. If `Update CDAL.cmd` cannot verify the download, try again later.

#### Automatic updates

To skip running `Update CDAL.cmd` yourself, turn on automatic updates once:

1. Double-click `Keep CDAL updated.cmd` in `bin64\CDAL`. It needs no administrator rights.
2. From then on, every two hours while you're signed in to Windows, CDAL checks for new data for your game version and installs it. It never updates while the game is running, and never changes `cdal.dll`.
3. You get a Windows notification when it installed new data, and once per game version when there's no data for it yet. It doesn't promise when the data will be out. Its log is `bin64\CDAL\auto-update.log`.
4. To turn it off, double-click `Keep CDAL updated.cmd` again and type `Y`. Or delete the task **CDAL data update** in Windows Task Scheduler.

### BSX (Public Alpha)

BSX (`0.7.2`, Public Alpha) is an optional plugin loader and Lua scripting runtime built on CDAL. Install it only when a mod or script asks for it. (`BSX.Overlay.dll` is Experimental and off by default.)

1. Open the **same release** your `cdal.dll` came from, and download `CDAL-BSX-<version>.zip` from it. The `<version>` must match your `CDAL-<version>.zip`.
2. Unzip it into `bin64`. You get `BSX.asi` and a `BSX/` folder (`BSX.Overlay.dll` is included and disabled by default in `BSX/plugins/BSX.Overlay.dll.ini`).
3. Put BSX plugins in `BSX/plugins` and BSX Lua scripts in `BSX/scripts`, as each mod's page says.
4. Start the game once and open `bin64\BSX\bsx.log`. It shows BSX starting and each plugin it loaded or switched off, with the reason.

Install `cdal.dll` and `BSX.asi` from the same release. If `cdal.dll` is missing or too old for `BSX.asi`, BSX logs the mismatch to `bin64\BSX\bsx.log` and stays idle. No `bsx.log` at all means the ASI loader did not load `BSX.asi`. More in the [BSX guide](../../bsx/README.md#installing) and [BSX Lua guide](../../bsx/lua/README.md).

### Something wrong?

Double-click `Collect report.cmd` in `bin64\CDAL`. It zips the logs that are needed and opens the bug report form with most of it filled in. The steps are in [REPORTING.md](REPORTING.md).

If the game crashed while CDAL was active in it, CDAL left a crash note in `bin64\CDAL`, named `crash-<date>-<time>-<number>.txt`. It says where the game crashed, which mods were on the code path that crashed, and lists every hook and patch with the likely suspects marked `<<`. It can point at suspects, not prove who caused the crash. The report tool includes it. CDAL keeps the 5 newest notes. To stop them, create an empty file named `crash-notes.off` in `bin64\CDAL`.

### If your antivirus flags CDAL

`cdal.dll` and `BSX.asi` load into the game and change its code in memory, as every hooking mod does. Some antivirus programs flag any file that does that, so a warning about them is usually a false alarm. Check the file before you trust it:

1. Open `bin64` in File Explorer, type `powershell` in the address bar and press Enter.
2. Run `Get-FileHash cdal.dll` (or `Get-FileHash BSX.asi`).
3. Open the release you installed on the [releases](https://github.com/cdal-dev/CDAL/releases) page. Its notes end with a **SHA-256** list (also in `SHA256SUMS.txt` there). Compare the `Hash` PowerShell printed with the line for that file. Upper or lower case doesn't matter.
4. **They match:** the file is the one CDAL published. Restore it and allow only that file: in Windows Security, **Virus & threat protection**, **Protection history**, open the entry, **Actions**, **Restore**. Other antivirus programs have the same under quarantine. Don't turn the antivirus off, and don't exclude the whole game folder.
5. **They don't match:** delete the file and download CDAL again, only from the releases page.

Either way, tell us which antivirus flagged which file (the Bug report form or Discord), so it can be reported to that vendor as a false positive. Microsoft takes such reports at [microsoft.com/wdsi/filesubmission](https://www.microsoft.com/wdsi/filesubmission).

## Plugin authors

### What you need

1. `CDAL-SDK-<version>.zip` from the [releases](https://github.com/cdal-dev/CDAL/releases). It has the headers (`include/`), `lib/cdal.lib`, the docs and the tools.
2. A C++17 compiler for Windows x64, such as Visual Studio's MSVC, with CMake or a Visual Studio project.
3. A game folder with CDAL and Ultimate ASI Loader installed, for testing.

No compiler? Skip to [step 5](#5-no-compiler-write-a-lua-script). Porting an existing mod with an AI coding agent? Follow [Using an AI coding agent](MOD_AUTHORS.md#using-an-ai-coding-agent).

### 1. Write the plugin

Save this as `MyMod.cpp`. It is a complete plugin: it waits for the game, starts CDAL, reads one global and hooks one function, and writes what happened to `MyMod.log`. It works the same way as [examples/hello_cdal](../../examples/hello_cdal/hello_cdal.cpp).

```cpp
// MyMod.cpp. CDAL_SHARED comes from the build settings (step 2), not from a #define here.
#include <windows.h>

#include <cdal/cdal.hpp>
#include <cdal/hooks.hpp>
#include <cdal/ids.hpp>

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

namespace {
namespace ids = cdal::ids;
HMODULE g_module = nullptr;

std::filesystem::path sibling_path(const wchar_t* name) {
    wchar_t path[MAX_PATH * 4];
    const DWORD n = ::GetModuleFileNameW(g_module, path, MAX_PATH * 4);
    if (!n || n >= MAX_PATH * 4) return name;
    return std::filesystem::path(std::wstring(path, n)).parent_path() / name;
}

void log(const char* fmt, ...) {
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    const int n = std::vsnprintf(buf, sizeof buf, fmt, args);
    va_end(args);
    if (n < 0) return;
    if (std::ofstream out{sibling_path(L"MyMod.log"), std::ios::app}) out << buf << '\n';
}

// Feature 1: read a global.
void read_world() {
    static cdal::Feature feature{"My Mod", "World reader"};
    std::string missing;
    if (!feature.require({ids::WorldSystem::sInstance}, &missing)) {
        log("world reader off on CDAL %s: %s", cdal::build().c_str(), missing.c_str());
        return;  // switch this feature off, keep the others
    }
    void* world = *cdal::ptr<void**>(ids::WorldSystem::sInstance);  // the ID's description: dereference once
    log("WorldSystem at %p", world);
}

// Feature 2: hook a function. The detour takes and passes on every argument
// the ID's description lists (eleven for this function).
using u8 = std::uint8_t;
using ApplyFn = std::uint64_t (*)(void*, std::uint16_t, std::uint64_t, std::int64_t, void*, u8, u8, u8, u8, u8,
                                  std::uint64_t*);
cdal::hooks::FunctionHook<ApplyFn> g_apply;

std::uint64_t on_apply(void* stats, std::uint16_t stat, std::uint64_t time, std::int64_t delta, void* src, u8 a,
                       u8 b, u8 c, u8 d, u8 e, std::uint64_t* out) {
    return g_apply.original()(stats, stat, time, delta, src, a, b, c, d, e, out);  // other mods' hooks, then the game
}

void install_stat_hook() {
    static cdal::Feature feature{"My Mod", "Stat hook"};
    std::string missing;
    if (!feature.require({ids::StatusComponent::ApplyStatDelta}, &missing)) {
        log("stat hook off on CDAL %s: %s", cdal::build().c_str(), missing.c_str());
        return;
    }
    std::string err;
    if (!g_apply.install(ids::StatusComponent::ApplyStatDelta, &on_apply, {"My Mod", 0}, &err)) {
        feature.off(err);
        log("stat hook off: %s", err.c_str());  // names the other mod on a conflict
        return;
    }
    log("stat hook on");
}

DWORD WINAPI run(LPVOID) {
    ::Sleep(20000);  // let the game unpack and reach the menu; never start CDAL inside DllMain
    if (!cdal::init()) {
        log("CDAL unavailable: %s", cdal::last_error().c_str());
        return 0;
    }
    log("CDAL %s", cdal::build().c_str());
    read_world();
    install_stat_hook();
    return 0;
}

// ASI loaders also load every .asi into the game's crashpad_handler.exe: only start in the game.
bool in_game_process() {
    wchar_t path[MAX_PATH * 4];
    const DWORD n = ::GetModuleFileNameW(nullptr, path, MAX_PATH * 4);
    const wchar_t* name = path + n;
    while (name > path && name[-1] != L'\\' && name[-1] != L'/') --name;
    return ::CompareStringOrdinal(name, -1, L"CrimsonDesert.exe", -1, TRUE) == CSTR_EQUAL;
}

}  // namespace

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH && in_game_process()) {
        g_module = module;
        ::DisableThreadLibraryCalls(module);
        if (HANDLE t = ::CreateThread(nullptr, 0, run, nullptr, 0, nullptr)) ::CloseHandle(t);
    }
    return TRUE;
}
```

The rules this follows, in short:

- `DllMain` only checks the process and starts a thread. Everything else happens in that thread.
- Keep `g_module = module;` in `DllMain` and build paths to your own `.ini` and `.log` files next to your `.asi` with `GetModuleFileNameW` (in the worker thread, not `DllMain`), not from the working directory, so your plugin still works in a subfolder.
- Each feature calls `cdal::require()` once, with every ID it uses, before it touches the game. If an ID has no address on this game version, `require()` says why in `missing`, and only that feature switches off. Nothing crashes.
- Every hook goes through `cdal/hooks.hpp`, with your mod's name as owner and priority 0. Mods that hook the same function through CDAL then share one chain instead of overwriting each other. A failed `install()` is treated like a missing ID: log `err`, switch the feature off.
- Names, not numbers: write `ids::StatusComponent::ApplyStatDelta`, never an address or byte pattern.

The full reasons are in [MOD_AUTHORS.md](MOD_AUTHORS.md#initialise-then-require).

### 2. Build it

These are the build settings from [PORTING.md step 2](../agents/PORTING.md#step-2-add-the-sdk-to-the-build).

1. Unzip the SDK next to your source, for example as `third_party/cdal-sdk/`.
2. Add the settings to your project.
   - **CMake:**
     ```cmake
     add_library(MyMod SHARED MyMod.cpp)
     set(CDAL_SDK "${CMAKE_CURRENT_SOURCE_DIR}/third_party/cdal-sdk")
     target_compile_features(MyMod PRIVATE cxx_std_17)
     target_include_directories(MyMod PRIVATE "${CDAL_SDK}/include")
     target_compile_definitions(MyMod PRIVATE CDAL_SHARED)          # lookups and hooks go through cdal.dll
     target_link_libraries(MyMod PRIVATE "${CDAL_SDK}/lib/cdal.lib")
     set_target_properties(MyMod PROPERTIES PREFIX "" SUFFIX ".asi")  # output MyMod.asi
     ```
   - **Visual Studio project** (a Dynamic Library (.dll) project): add `third_party\cdal-sdk\include` to Additional Include Directories, `CDAL_SHARED` to Preprocessor Definitions, and `third_party\cdal-sdk\lib\cdal.lib` to Additional Dependencies.
3. Build the **Release** configuration for **x64**. With CMake: `cmake -S . -B build -A x64`, then `cmake --build build --config Release`.
4. The output must be named `MyMod.asi`. The CMake lines above do that; with a Visual Studio project, set **Configuration Properties > Advanced > Target File Extension** to `.asi`, or rename the built `MyMod.dll` to `MyMod.asi`.

Don't copy `cdal.dll` from the SDK's `lib/` into your output: players install CDAL themselves.

### 3. Test it in the game

1. Copy `MyMod.asi` into `bin64`, next to Ultimate ASI Loader's `winmm.dll`, with CDAL installed there.
2. Start the game and wait at least 20 seconds (the plugin's start-up delay).
3. Open `MyMod.log` next to `MyMod.asi`. It shows `CDAL <build>`, the WorldSystem address and `stat hook on`. A line with `off` names a feature that switched off, and why.
4. Open `bin64\CDAL\hooks.log`. Your hook is listed with `My Mod` as owner. A message containing `refused` names a hook CDAL would not place, and why.

### 4. Pick IDs for your own features

[ids.md](../reference/ids.md) lists every ID with its kind, a description and whether it has a value on each game version; `include/cdal/ids.hpp` has the same descriptions as comments. Read an ID's description before you use it: it says which arguments a function takes, which register holds what, and how many times to dereference a global.

If you need an address CDAL doesn't have, don't keep a private byte pattern: run the request tool from the SDK ([REQUEST_IDS.md](REQUEST_IDS.md)). It finds every address your mod uses and files the request for the new ones. An address only your mod needs goes into your mod's own [site pack](PACKS.md) instead. [MOD_AUTHORS.md](MOD_AUTHORS.md) covers mid hooks, byte patches, struct offsets and embedding a database in your plugin.

More complete plugins: [examples/hello_cdal](../../examples/hello_cdal/hello_cdal.cpp) and [examples/shared_hooks](../../examples/shared_hooks/shared_hooks.cpp). A plugin for another language, or one that loads `cdal.dll` itself instead of linking `cdal.lib`, follows [recipe 11](../agents/PORTING.md#recipe-11-c-rust-and-other-languages).

### 5. No compiler? Write a Lua script

BSX Lua runs mods written in Lua, a small scripting language: a script is a folder with a `script.json` and a `main.lua`, and needs no compiler. [Write your first Lua mod](../../bsx/lua/FIRST_MOD.md) takes you from an empty folder to a script that reacts to a hotkey and reads the player.

BSX Lua is Public Alpha (released through API 9, [API 10 in development](BSX_ABILITIES.md), `game.vfx` v2 is Experimental Test); players need BSX installed to run your script ([BSX](#bsx-public-alpha) above).

### 6. Or write a BSX plugin in C or C++

BSX (Public Alpha) loads plugins from `BSX/plugins` and does the start-up work of step 1 for you: it starts CDAL once, runs only in the game, checks the IDs a plugin lists before loading it, orders plugins by their dependencies, and logs every decision to `BSX/bsx.log`. A plugin is a DLL with two C exports, and it can subscribe to game events (frame, save load, equip, key, combat, and more) instead of hooking those functions itself. See [bsx/README.md](../../bsx/README.md) and [bsx/examples/hello_bsx.c](../../bsx/examples/hello_bsx.c). The BSX plugin interface can still change before BSX 1.0.

### 7. Publish it

1. Ship only your `.asi` (and its settings file). Never ship `cdal.dll`: players install CDAL once for all their mods.
2. Say on your mod page which CDAL it needs. A plugin that hooks through CDAL, like the one above, needs at least CDAL 0.2; the table in [What to ship](MOD_AUTHORS.md#what-to-ship) lists what raises that, and [On your Nexus Mods page](MOD_AUTHORS.md#on-your-nexus-mods-page) shows where to set it.
3. Enroll the mod ([ENROLL.md](ENROLL.md)), so its status after each game patch is tracked.
