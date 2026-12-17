# Porting an ASI mod to CDAL, step by step

For AI coding agents and for people. Read [AGENTS.md](../../AGENTS.md) first: it has the rules this procedure follows. A port of a Lua script, a save, stat or inventory mod, or an item spawner also follows its [special case](#special-cases-lua-saves-stats-and-inventory) below. Every API used here is listed in [API.md](API.md), and every ID in [ids.md](../reference/ids.md).

The examples use C++17 and the shared runtime (`CDAL_SHARED`, linking `cdal.lib`), because hooks need it. For C, Rust or another language, see [recipe 11](#recipe-11-c-rust-and-other-languages).

The [licence](../../LICENSE) permits SDK integration and adapted examples in your mod, including header-only builds, without requiring publication of your source. Keep the applicable notices as described in [What to ship](../guides/MOD_AUTHORS.md#what-to-ship). Modified or repackaged CDAL/BSX distributions need written permission; private builds and contribution forks are permitted under the licence.

## Step 1. Scan the mod

```
cd <CDAL SDK or repository>/python
python -B -m cdal_tools port-scan <mod source folder> -o <mod source folder>/cdal-port-scan.md
```

The report lists:

- **Byte patterns** in the mod, each with the CDAL IDs whose signature has the same bytes, the ID's status on the current game build, and CDAL's own recipe (for example `add 12` means the ID points 12 bytes into the pattern). Compare that with the offset the mod adds to its match. When the two point at different instructions, read the ID's description and decide whether the mod should move to the ID's instruction or needs a new ID.
- **Hardcoded addresses**: hex numbers that equal a CDAL value on a build CDAL knows. A mod pinned to one game build often has these.
- **Hooks and patches**: each MinHook, SafetyHook, Detours, `VirtualProtect` or `WriteProcessMemory` call and the recipe below that replaces it (`MH_CreateHook` on a `GetProcAddress` target from a Windows/graphics system DLL, and `MH_CreateHook` or `VirtualProtect` helper wrappers whose every call site targets only system DLL exports or DirectX/DXGI COM vtables, count as non-game DLL export or DirectX hooks).
- **Start-up**: where `DllMain` is and whether the mod checks it runs in `CrimsonDesert.exe`.
- **Other programs and game-version checks**: an `.asi` or DLL the mod carries (also in `bin/`, `lib/` and the other folders the rest of the scan skips), one built into it (an `.rc` resource, ignoring media, font, shader, `.uibin`/`.uibinary`, text asset, and verified on-disk non-PE/non-archive data `RCDATA` lines; `#embed`; `incbin`; a byte array that starts with `0x4D, 0x5A`), one it loads (`LoadLibrary` of a name, constant array/variable, or `GetSystemDirectory` path buffer that isn't a Windows/graphics system DLL such as `mfreadwrite.dll`) or unpacks (`FindResource` for a non-standard resource next to a nearby non-asset file write), another mod's `.asi` named next to a memory write, and checks of the game exe's hash, version, timestamp or size. Each one is a to-do: [recipe 12](#recipe-12-a-mod-that-carries-or-loads-another-program).
- **Needs a decision or a request**: patterns with no ID, and IDs with no value on the current build.

This is a text scan: it recognizes quoted AOB strings of at least six bytes (four or five when they are exactly a CDAL signature, such as retired ID 21's; adjacent string literals on consecutive lines count as one pattern, as C and C++ join them) in supported files up to 4 MiB (C and C++ sources and headers including `.inc`, `.ixx` and `.tpp`, and C#, Rust, Lua, Python and config files), and a fixed list of hook calls. Bytes may be written with spaces (`48 8B 05 ?? ??`) or without (`488B05????`); hex without spaces counts only when it has a `??` wildcard or CDAL has those bytes, since hashes and keys look the same. It skips lines that are only a comment (`//`, a block comment line, `;` or `--`), so a commented-out example pattern or `// MH_Initialize()` doesn't count; `#define` lines are scanned. Text after code on the same line, and block comments whose lines don't start with `*`, are still scanned.

It reads the code the mod's CDAL build compiles. In C, C++, C# and `.rc` files it leaves out `#if 0` blocks and blocks a CDAL build switch leaves out: a macro named `CDAL` or ending in `_CDAL` (`KC_CDAL`, `USE_CDAL`, `WITH_CDAL`), or `CDAL_BUILD`, counts as defined, so `#ifndef KC_CDAL` code and the `#else` of `#ifdef USE_CDAL` don't count. Other macros (`_DEBUG`, CDAL's own `CDAL_SHARED`), `||` and comparisons can't be told, so those blocks are read. A file that is an exact copy of another (two copies of the source in one folder) is read once. The report lists both under **Code the scan left out**; check that list when a mod switches with a macro of another name. Review byte arrays, escaped-byte strings, macros and skipped files yourself. A detected process-check string is a hint, not proof that `DllMain` gates its work.

Bundled libraries and offline packaging scripts (`external/`, `minhook/`, `imgui/`, `packaging/` and similar folders) are skipped; `--all` includes them. So are files whose names start with `cdal-port-` or `cdal-agent-` (this report, CDAL Studio's plan and AI prompt): they name patterns but aren't the mod's code. `-B` keeps Python from writing `__pycache__` folders into the SDK. Don't commit the report: it is a plan, and it goes stale with the next CDAL update. Add `cdal-port-scan.md` to the mod's `.gitignore`, or write it outside the mod.

Then write the feature table for the author (AGENTS.md, "How to work", step 2) before changing code.

Check for retired or corrected identities even when an old scan lists a matching name. In particular, IDs 135 and 164 were withdrawn; follow the [migration steps](../guides/MOD_AUTHORS.md#retired-and-replaced-ids), and recheck the updated contracts of IDs 77, 79, 137, 144, 146, 158, 163 and 166 before forwarding arguments or allocating output storage.

## Step 2. Add the SDK to the build

Unzip `CDAL-SDK-<version>.zip` somewhere in or next to the mod, for example `third_party/cdal-sdk/`. With CMake:

```cmake
set(CDAL_SDK "${CMAKE_CURRENT_SOURCE_DIR}/third_party/cdal-sdk")
target_compile_features(MyMod PRIVATE cxx_std_17)
target_include_directories(MyMod PRIVATE "${CDAL_SDK}/include")
target_compile_definitions(MyMod PRIVATE CDAL_SHARED)          # lookups and hooks go through cdal.dll
target_link_libraries(MyMod PRIVATE "${CDAL_SDK}/lib/cdal.lib")
```

With a Visual Studio project: add `third_party\cdal-sdk\include` to Additional Include Directories, `CDAL_SHARED` to Preprocessor Definitions, and `third_party\cdal-sdk\lib\cdal.lib` to Additional Dependencies.

Then remove MinHook, SafetyHook or Detours from the build once no hook needs them any more (step 6). Don't copy `cdal.dll` into the mod's output or package.

If the mod only reads addresses and never hooks, it can skip `CDAL_SHARED` and `cdal.lib` (header-only mode). Use the shared mode anyway when in doubt; it is what BSX and other mods use.

## Step 3. Start-up

Replace the mod's `DllMain` and start-up code with this shape. `DllMain` checks the process, starts the thread and returns. Move everything else into `start()`, even when it worked before; don't keep it in `DllMain`:

- loading another file (`LoadLibrary`), and copying, moving, deleting, unpacking or opening files (`CopyFile`, `MoveFile`, `DeleteFile`, `CreateFile`, `FindResource`, `std::filesystem`, `fopen`, streams),
- reading the mod's INI (`GetPrivateProfile*`) and other config,
- waiting (`Sleep`, `WaitForSingleObject`), `VirtualProtect`, `cdal::init()`, `require()` and every hook install.

CDAL Studio's **Check** reads `DllMain` and the functions it calls in the same file, and marks the start-up line red when one of these is there.

```cpp
#define NOMINMAX  // keeps <windows.h>'s min/max macros out of std::min, which CDAL's headers use
#include <windows.h>
#include <filesystem>
#include <cdal/cdal.hpp>
#include <cdal/hooks.hpp>
#include <cdal/ids.hpp>
namespace ids = cdal::ids;

static HMODULE g_module = nullptr;

// Resolve .ini, .log and data files next to this .asi rather than the process working directory,
// so the mod keeps working when players install mods in subfolders (for example bin64\plugins\<Mod>\).
// Call only from start() or later, never inside DllMain.
static std::filesystem::path sibling_path(const wchar_t* name) {
    wchar_t path[MAX_PATH * 4];
    const DWORD n = GetModuleFileNameW(g_module, path, MAX_PATH * 4);
    if (!n || n >= MAX_PATH * 4) return name;
    return std::filesystem::path(std::wstring(path, n)).parent_path() / name;
}

// ASI loaders also load every .asi into crashpad_handler.exe. Run only in the game.
static bool in_game_process() {
    wchar_t path[MAX_PATH * 4];
    const DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH * 4);
    const wchar_t* name = path + n;
    while (name > path && name[-1] != L'\\' && name[-1] != L'/') --name;
    return CompareStringOrdinal(name, -1, L"CrimsonDesert.exe", -1, TRUE) == CSTR_EQUAL;
}

static DWORD WINAPI start(LPVOID) {
    Sleep(20000);  // let the game unpack and reach the menu; keep the mod's own delay if it had one
    if (!cdal::init()) {
        log("CDAL not available: %s", cdal::last_error().c_str());  // no usable CDAL database
        return 0;
    }
    log("CDAL %s", cdal::build().c_str());
    install_feature_a();  // each one does its own require(), see step 5
    install_feature_b();
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH && in_game_process()) {
        g_module = module;
        DisableThreadLibraryCalls(module);
        if (HANDLE t = CreateThread(nullptr, 0, start, nullptr, 0, nullptr)) CloseHandle(t);
    }
    return TRUE;
}
```

A plugin linked normally to `cdal.lib` cannot load at all when `cdal.dll` is missing, so it cannot log that failure from `start()`. To handle an absent DLL yourself, load it explicitly and resolve its functions with `GetProcAddress` (recipe 11).

Module-relative paths: keep `g_module = module;` in `DllMain` and build paths to the mod's own `.ini`, `.log` and data files with `GetModuleFileNameW(g_module, ...)` inside `start()` (or later), instead of opening relative names like `"MyMod.ini"` or `"MyMod.log"` against the working directory. That way the mod still finds its own files if the player puts it in a subfolder under `bin64\` or starts the game from another directory.

Timing:

- If the mod already waits before it touches the game (a fixed delay, a global becoming non-null, the first call of a hooked function), keep that wait and call `cdal::init()` after it. Use 20 seconds only when the mod had no wait.
- Features that don't touch the game's code (hotkeys, hooks on Windows or DirectX functions, recipe 8) keep running when `cdal::init()` fails: start them before the `init()` check, or don't return early for them.
- If the mod must hook during the game's start-up (before the menu), don't guess: tell the author. That case needs the BSX early phase (`BSX_PLUGIN_EARLY`, see [bsx/README.md](../../bsx/README.md)) or the mod's own `InitializeASI` export, and has to be tested in game.
- `cdal::init()` may be called again by another part of the mod; later calls return the first result.

## Step 4. Map every address to an ID

For each address in the scan report:

1. If the report names an ID with the same bytes, open that ID in [ids.md](../reference/ids.md) and read its description. Check that the kind fits the use (a function the mod calls or hooks: `function`; one instruction the mod hooks or patches: `code`; a global: `data`; a struct field offset: `offset`; a class's vtable: `vtable`).
2. If the report found nothing, search ids.md for words from what the mod's code does with the address (for example "durability", "equip", "save"), and for the class or function name the mod uses in comments or variable names.
3. Check the status column for the current build. **verified** and **found** have a value, and both are safe to call, hook and patch: a found value's signature matched exactly once on that build. **none** means there is no stored value on this build; still port it and let `require()` decide whether a scan can find it (rule 10).
4. If no ID fits, it is a [recipe 9](#recipe-9-an-address-cdal-doesnt-have) case: a site pack entry, or a request for a new ID.

## Step 5. One `require()` per feature

Group the IDs by the feature that uses them. Each feature is a `cdal::Feature` with the mod's name (the hook owner) and the feature's name, and checks all its IDs at once, then installs its hooks:

```cpp
static cdal::Feature g_stamina{"My Mod", "Infinite stamina"};

static void install_infinite_stamina() {
    std::string missing, err;
    if (!g_stamina.require({ids::StatusComponent::ApplyStatDelta, ids::StatEntry::Current}, &missing)) {
        log("infinite stamina off on CDAL %s: %s", cdal::build().c_str(), missing.c_str());
        return;
    }
    // ... hooks for this feature, recipes 1 to 3; when one fails:
    //     log("infinite stamina disabled: %s", err.c_str()); g_stamina.off(err); return;
}
```

`missing` reads like `StatEntry::Current: no value for this game build; ...`. `cdal::Feature` is `cdal::require()` plus a report to `cdal.dll`, which writes `feature off: My Mod / Infinite stamina (MyMod.asi): ...` to `CDAL/hooks.log` and lists the feature in `session.json` and crash notes. It finds that function at run time, so it works on every `cdal.dll` and doesn't raise the mod's "Requires CDAL" version; an older one just records nothing. Name each feature as players know it: enrollment takes the name from the declaration. Features that use no game IDs (such as a DirectX overlay or hotkey) can call `f.on()` / `f.off(reason)` directly (`cdal_require` on an empty list also returns `CDAL_OK`). If the mod has a settings file with on/off switches, check the switch first and skip `require()` for disabled features.

## Step 6. Replace each hook, patch and lookup

Use the recipes below. Each shows the old code and the CDAL code.

## Step 7. Remove what CDAL now does

- The mod's own pattern scanner, module/section walking and RIP-relative helpers, if nothing else uses them.
- `MH_Initialize`, `MH_EnableHook(MH_ALL_HOOKS)`, `MH_Uninitialize` and the MinHook dependency, if no Windows/DirectX hook still uses it (recipe 8).
- Address or pattern settings in the mod's `.ini` (users used to paste new patterns there after patches). Leave a comment in the ini that CDAL handles this now.
- Checks of the game exe's hash, version, timestamp or size, and private build-pinned PE timestamp tables (a mod pinned to one game build). CDAL says which build runs: `cdal::build()`, and `cdal::build_supports()` for one ID. A pinned mod stops on every game update. `port-scan`, `cdal-studio scan`, and `cdal-studio check` flag known game-build PE timestamps in code files as `pin` hits, and `enroll --source` marks hybrid mods that still carry active pins with `"pinned_addresses": true` ([PF-166](../pitfalls/README.md#pf-166-enrolled-hybrid-mod-showed-working-after-patch-while-non-cdal-pinned-features-went-off)).
- Tables of old addresses or patterns kept "for recognition" or as a fallback. They match nothing after the next update, and the scan can't tell them from live code.

## Step 8. Build and hand over

1. Build in Release, x64. Fix every warning about unused old helpers by deleting them.
2. Fill in the "Done means" checklist from AGENTS.md, and write it with the rest of the handover into `cdal-port-handover.md` in the mod's folder, with these headings: `## Verdict` (one line: **Fully ported** when every feature is ported in code and `cdal-studio check` reports no `FAIL` lines, even when in-game testing remains for the author, or **Partly ported** when a feature could not be ported), `## Works now`, `## Off until you do something` (one line per feature: the feature, the reason in one sentence, the one next step), `## I could not do` (only unfinished porting work such as a failed build, shown as non-blocking agent notes rather than disabled features; do not list routine author steps such as testing in game or enrolling), and `## Done means`. CDAL Studio's Check page reads this file and lists its "Off" lines under **What's left** and its "could not do" lines as notes. A feature that waits for an ID or a site pack is not done: it goes under "Off until you do something", never under "Works now". Do not gate ported features on exact `cdal_build_name() == "<build>"` string checks, hardcoded PE-timestamp RVA tables, or rigid compiled multi-build byte-witness tables that turn features off or silently revert offsets on the next patch ([PF-172](../pitfalls/README.md#pf-172-enrolled-asi-mods-hid-hardcoded-build-checks-and-rigid-witnesses-behind-passing-cdal-ids)); use CDAL offset IDs or targeted `cdal::hooks::read_original` instruction checks instead, and record any remaining build-specific limitation in the [pitfalls register](../pitfalls/README.md) when enrolling the mod so patch day reviews it automatically. Then run `cdal-studio check <mod folder>` if it is on the PC, and fix what it marks `FAIL`.
3. Give the author these in-game test steps. Check [download status](../guides/QUICKSTART.md#players) if a game patch just landed.
   1. Install the CDAL release into the game's `bin64` folder (`cdal.dll` and the `CDAL` folder next to `CrimsonDesert.exe`).
   2. Put the built `.asi` (and its `.ini`) in `bin64`, as before.
   3. Start the game from Steam and load a save. Wait the start-up delay.
   4. Open `bin64\CDAL\hooks.log`. Every hook of the mod is listed with the mod's name as owner. A message containing `refused` after its timestamp names a hook CDAL would not place, and why. A `feature off:` line names a feature the mod switched off and why; with a `cdal.dll` older than C API 6 there are none. A `warning: duplicate module ...` line (also copied into crash/hang notes) flags two loaded copies of the same module so its hooks do not run twice.
   5. Open the mod's own log. It shows `CDAL <build>` and no `off on CDAL` lines, except for features whose IDs are **none** on this build.
   6. Try each feature in game.
   7. If the game crashes, open the newest `bin64\CDAL\crash-*.txt`. Lines marked `<<` are the suspects: hooks whose code was on the crashed stack, or a patch at the crash address. The `Signature:` line summarizes `build=`, `cdal=`, `bsx=`, `exc=`, and `at=`, and any duplicate-module warning appears in the note too; mods using `cdal::ScopedCrashContext` (C API 8) also leave their active breadcrumb there.
   8. If something is wrong, double-click `bin64\CDAL\Collect report.cmd` ([REPORTING.md](../guides/REPORTING.md)) and attach the zip it makes to the bug report.
4. Tell the author how to publish it, from [On your Nexus Mods page](../guides/MOD_AUTHORS.md#on-your-nexus-mods-page): CDAL as a requirement of the new Nexus file with the minimum version from the table (an off-site requirement linking https://github.com/cdal-dev/CDAL/releases/latest until CDAL has its own Nexus page), "Requires CDAL <version>" in the description and readme, and the last file without CDAL moved to Old versions.
5. Give the author the command that enrolls the mod ([ENROLL.md](../guides/ENROLL.md)), with the mod's name, the author's Nexus name and the source folder filled in: either `cdal-studio enroll --name "<mod>" --author <name> --source <source folder> --code` (no Python needed), CDAL Studio's **Enroll** tab, or `python -m cdal_tools enroll --name "<mod>" --author <name> --source <source folder> --code`, whose one-line output the author pastes into **Enroll my mod** in #mod-status on the CDAL Discord (`--print` gives the file for the GitHub form instead). If the mod has a site pack, add `--pack <pack folder>` after the pack is signed, so the coverage table counts its addresses. Each distinct recognized ID set becomes one feature, named by its `cdal::Feature` declaration, or else after the comment above its first call. Use `--feature` when separate features use the same IDs.
6. Tell the author what happens after a game update, from [GAME_UPDATES.md](../guides/GAME_UPDATES.md): players run `Update CDAL.cmd`, and the author does nothing. If the mod has a site pack, give them its update command ([PACKS.md, step 6](../guides/PACKS.md#6-after-every-game-update)).

---

## Recipe 1. MinHook (or SafetyHook inline, or Detours) function hook

Check the function's optional [`prototype` in the catalog](../reference/FORMAT.md#function-prototypes) against the mod's detour signature, including stack arguments and the result register. It applies only to its `checked_builds`; absence is unknown. Read the prose contract too: pointer size, ownership and thread/lock requirements are not encoded by the scalar type names.

Before:

```cpp
using ApplyFn = uint64_t (*)(void*, uint16_t, uint64_t, int64_t, void*, uint8_t, uint8_t, uint8_t, uint8_t, uint8_t,
                             uint64_t*);
static ApplyFn g_orig = nullptr;

static uint64_t Hooked(void* s, uint16_t stat, uint64_t r8, int64_t delta, void* src, uint8_t a, uint8_t b, uint8_t c,
                       uint8_t d, uint8_t e, uint64_t* out) {
    if (stat == 0 && delta < 0) delta /= 2;
    return g_orig(s, stat, r8, delta, src, a, b, c, d, e, out);
}

uintptr_t target = ScanPattern("48 89 5C 24 ?? 48 89 6C 24 ?? 48 89 74 24 ?? 57 48 83 EC ?? 49 8B C1");
MH_Initialize();
MH_CreateHook((void*)target, (void*)&Hooked, (void**)&g_orig);
MH_EnableHook((void*)target);
```

After:

```cpp
using u8 = std::uint8_t;
using ApplyFn = std::uint64_t (*)(void*, std::uint16_t, std::uint64_t, std::int64_t, void*, u8, u8, u8, u8, u8,
                                  std::uint64_t*);
static cdal::hooks::FunctionHook<ApplyFn> g_apply;  // global or static: it must outlive the hook

static std::uint64_t Hooked(void* s, std::uint16_t stat, std::uint64_t r8, std::int64_t delta, void* src, u8 a, u8 b,
                            u8 c, u8 d, u8 e, std::uint64_t* out) {
    if (stat == 0 && delta < 0) delta /= 2;
    return g_apply.original()(s, stat, r8, delta, src, a, b, c, d, e, out);  // the next mod in the chain, then the game
}

// inside the feature's install function, after require():
std::string err;
if (!g_apply.install(ids::StatusComponent::ApplyStatDelta, &Hooked, {"Half Damage", 0}, &err))
    log("half damage off: %s", err.c_str());
```

- `install()` places and enables the hook in one call. There is no separate enable step.
- Check the detour's signature against the ID's description for the current build: every argument the description lists must be taken and passed on to `original()`. A detour with fewer arguments than the game's function hands the game garbage for the rest (`ApplyStatDelta` reads eleven and writes through the last one). If the old signature disagrees with the description, follow the description and tell the author (rule 12).
- To skip the game's function, return without calling `original()`. That also skips every mod after yours in the chain; only do it if the old code did.
- SafetyHook inline: `g_hook.call<R>(args...)` or `g_hook.original<Fn>()(args...)` becomes `g_apply.original()(args...)`.
- Detours: `DetourTransactionBegin/Attach/Commit` becomes the one `install()` call; the "real" pointer becomes `original()`.
- **Multi-hook rollback:** When one feature installs multiple hooks and a later `install()` fails, call `.reset()` on the hooks already installed for that feature and mark it off with `feature.off(err)`.
- **Gradual migration and prologue checks:** `install_at(target, ...)` joins the same shared chain as `install(id, ...)` when moving hooks over one by one (final ports still remove private scanners in step 7). Use `cdal::hooks::read_original(target, n, &changed, &err)` (CDAL 0.6) to inspect original bytes at a target another CDAL mod may have hooked. Never compute `module_base + info.value` or read/patch bytes inside an adapted ID: always call through `cdal::address(id)` (or `cdal_lookup.address`) and hook via `install(id, ...)` or `install_at(cdal::address(id), ...)`.

## Recipe 2. Mid-function hook (SafetyHook mid, or a hand-written jump stub)

Before:

```cpp
static SafetyHookMid g_wear;
uintptr_t site = ScanPattern("0F B7 C7 66 41 03 C4 66 89 46 ?? 79 ?? 33 C9") + 3;  // add ax,r12w
g_wear = safetyhook::create_mid(site, [](SafetyHookContext& ctx) {
    if (static_cast<int16_t>(ctx.r12) < 0) ctx.r12 = 0;
});
```

After:

```cpp
static cdal::hooks::MidHook g_wear;

std::string err;
g_wear = cdal::hooks::MidHook::create(ids::ItemDurability::ApplyDelta_Hook, [](cdal_context& ctx) {
    if (static_cast<std::int16_t>(ctx.r12) < 0) ctx.r12 = 0;  // r12w = signed delta, per the id's description
}, {"No Wear", 0}, &err);
if (!g_wear) log("no wear off: %s", err.c_str());
```

- `cdal_context` has SafetyHook's x64 layout and field names (`rax` to `r15`, `rflags`, `xmm0` to `xmm15`, `rsp` read-only, `rip`), so the callback body usually ports unchanged; only the parameter type changes.
- A `code` ID points at the exact instruction its description names. If the mod hooked a few bytes earlier or later, the registers may differ. Check the description's register list against what the callback reads.
- A hand-written stub (allocate near memory, write `jmp`, save registers, call C++) becomes the same `MidHook::create` call with the C++ part as the callback.
- Mid hooks are callbacks: there is no `original()` to call.
- **Adapted `code` IDs:** A `reg_alias` adapted ID returns `0` from `cdal::address` and works only through `MidHook::create` (which projects moved registers in `cdal_context`). A `return_address_map` adapted ID returns its target instruction address from `cdal::address` so return-address checks (`cdal::address(id) + insn_len`) and `MidHook::create` both keep working.

## Recipe 3. Byte patch (`VirtualProtect` + `memcpy`, or `WriteProcessMemory`)

Before:

```cpp
uint8_t* at = (uint8_t*)ScanPattern("84 C0 74 09 41 89 1C 24") + 2;
DWORD old; VirtualProtect(at, 1, PAGE_EXECUTE_READWRITE, &old);
at[0] = 0xEB;   // je -> jmp: always skip the village refusal
VirtualProtect(at, 1, old, &old);
```

After (the je is near, `0F 84`, on current builds, so the patch is `90 E9`; see the next point):

```cpp
static cdal::hooks::Patch g_jmp;

// after require({ids::DragonSummon::VillageRestrict_Branch}):
const auto* p = reinterpret_cast<const std::uint8_t*>(cdal::address(ids::DragonSummon::VillageRestrict_Branch));
std::vector<std::uint8_t> bytes;
if (p[0] == 0x74) bytes = {0xEB};                                     // short je -> jmp
else if (p[0] == 0x0F && p[1] == 0x84) bytes = {0x90, 0xE9};          // near je -> nop; jmp
else { log("dragon anywhere off: unexpected code at the village check"); return; }
std::string err;
g_jmp = cdal::hooks::Patch::create(ids::DragonSummon::VillageRestrict_Branch, /*offset*/ 0, bytes,
                                   {"Dragon Anywhere", 0}, &err);
if (!g_jmp) log("dragon anywhere off: %s", err.c_str());
```

- `Patch::create` refuses adapted IDs even with a nonzero offset. Never add an offset to a call thunk. The C patch and original-byte APIs refuse the thunk address itself (`CDAL_E_HOOK_FAILED`).

- The offset is counted from the ID's address. If the ID already points at the instruction the mod patched, it is 0; otherwise it is the difference, which you get from the ID's description and the scan report's recipe. Prefer an ID that points at the patched instruction itself: then `hooks.log` names the ID.
- **Check the bytes before you patch.** When the patch depends on the instruction's encoding (a short `74 xx` jz versus a near `0F 84 xx xx xx xx` one, which can differ between game builds), read the bytes at the patch address first and only patch the form you expect; otherwise switch the feature off with a log line. Reading the game's bytes at an ID's address is fine. Searching for them is not (rule 4).

```cpp
static cdal::hooks::Patch g_roof;

// after require({ids::DragonSummon::RoofRestrict_Test}):
const auto at = cdal::address(ids::DragonSummon::RoofRestrict_Test) + 2;  // the jz after test ebx,ebx
const auto* p = reinterpret_cast<const std::uint8_t*>(at);
std::vector<std::uint8_t> bytes;
if (p[0] == 0x74) bytes = {0xEB};                                     // short jz -> jmp
else if (p[0] == 0x0F && p[1] == 0x84) bytes = {0x90, 0xE9};          // near jz -> nop; jmp
else { log("roof dragon off: unexpected code at the roof check"); return; }
std::string err;
g_roof = cdal::hooks::Patch::create_at(at, bytes, {"Roof Dragon", 0}, &err);
```
- **When another mod may have hooked there first**, read the bytes with `cdal::hooks::read_original(at, n)` instead of through a pointer (CDAL 0.6). It returns the game's bytes even where a CDAL hook's jump or patch now sits, and `changed` says whether one does. The same goes for reading an instruction at the start of a function another mod hooks, such as the `rip` operand of a `mov`: through a pointer you would read the hook's jump.

```cpp
bool hooked = false;
const auto code = cdal::hooks::read_original(at, 2, &hooked, &err);  // empty on failure
if (code.size() != 2) { log("roof dragon off: %s", err.c_str()); return; }
// decide on code[0] and code[1] as above; if `hooked`, a patch there will still be refused
```
- `reset()` (or destroying the object) puts the original bytes back. Use it where the old code restored bytes on toggle.
- A patch that overlaps another mod's patch or hook is refused, and `err` names that mod.

## Recipe 4. A global pointer found with a RIP-relative pattern

Before:

```cpp
uint8_t* m = (uint8_t*)ScanPattern("48 8B 05 ?? ?? ?? ?? 48 85 C0 74 ?? 48 8B 48 20");
WorldSystem** g_world = (WorldSystem**)(m + 7 + *(int32_t*)(m + 3));
WorldSystem* world = *g_world;
```

After:

```cpp
// after require({ids::WorldSystem::sInstance}):
WorldSystem** g_world = cdal::ptr<WorldSystem**>(ids::WorldSystem::sInstance);
WorldSystem* world = *g_world;  // read it each time you need it: it is null until the world has loaded
```

A `data` ID is the address of the global itself. The description says "dereference once" when the global holds a pointer, which is the usual case.

## Recipe 5. A hardcoded struct offset

If an offset ID returns zero, use the lookup status to decide whether it resolved. When authoring a pack for a key stored at the row base, check the named loader, match through the `89` opcode and use [read store32](../reference/FORMAT.md#store-displacement) at that opcode. Keep a compatible signature for older scanners.

Before:

```cpp
float zoom = *(float*)((uint8_t*)camera + 0xD8);
```

After:

```cpp
// after require({ids::Camera::ZoomFov, ...}); read once and keep it:
static std::uint64_t kZoomFov = *cdal::value(ids::Camera::ZoomFov);
float zoom = *reinterpret_cast<float*>(reinterpret_cast<std::uint8_t*>(camera) + kZoomFov);
```

Only use an `offset` ID when one exists for that field. Offsets the ID descriptions mention in passing (for example "+0x68 source actor") are not looked up by CDAL: keep those as named constants in the mod (`constexpr std::ptrdiff_t kActorManager = 0x30;`), use the value the description gives for the current build when it names several, and list them for the author as candidates for new `offset` IDs (recipe 9a). This is the one kind of number the checklist allows to stay. A `data` ID whose address resolves on a new build can still describe a different layout there: read the whole description, because table managers such as `CharacterInfoManager::sInstance` (52) and `ItemInfoManager::sInstance` (92) have changed layouts across patches. Choose the constants by `cdal::build()` and switch the feature off on a build the description doesn't cover, or call the table's lookup function (`CharacterInfo::GetByRow`, 53; `ItemInfo::GetByRow`, 95) so the mod needs no layout at all. Before you rely on a layout from a description, look the ID up in the [pitfalls register](../pitfalls/README.md) ([PF-003](../pitfalls/README.md#pf-003-table-manager-descriptions-still-give-the-pre-205-layout)). Don't read a field a description marks "not re-checked": call the table's lookup function, or switch the feature off on that build.

## Recipe 6. Calling a game function

Before:

```cpp
using GetRowFn = void* (*)(const uint16_t*);
auto GetRow = (GetRowFn)ScanPattern("...");
void* row = GetRow(&key);
```

After:

```cpp
static const cdal::Relocation<void* (*)(const std::uint16_t*)> GetRow{ids::CharacterInfo::GetByRow};
// after require({ids::CharacterInfo::GetByRow}):
void* row = GetRow(&key);
```

`cdal::ptr<Fn>(id)` works too. Both give a null function when the ID is missing, which is why the `require()` comes first.

For equipment calls, follow the [checked equipment contracts](../research/ITEMS_EQUIPMENT.md#equipment-call-contracts-ids-280-285). `ClientEquipment::Equip` takes bucket, inventory index and a fifth stack argument for the slot tag. The actor wrapper (280) instead takes an existing item view with an index at `+0xCA`. Neither accepts a bare item-row ID. The insert/remove completion sites are internal owned-storage operations, not replacement request APIs. Resolve the instance, preserve the native game context and confirm completion separately before enabling a scripted change.

## Recipe 7. Checking an object's class or finding a vtable

Before: a hardcoded vtable address, or a vtable pattern.

After, when the class has an ID (search ids.md for `::vftable`):

```cpp
const std::uintptr_t user_vt = cdal::address(ids::pa::ClientUserActor::vftable);
bool is_user = user_vt && *reinterpret_cast<const std::uintptr_t*>(actor) == user_vt;
```

When it has none, by its RTTI name (call it from the worker thread, not from a hook; the first call per name scans the game once):

```cpp
const std::uintptr_t vt = cdal::find_vtable("pa::SomeClass");  // or ".?AVSomeClass@pa@@"; 0 if not found
```

`cdal::class_name(object)` returns the decorated class name of any game object, or null, and is safe on a bad pointer. Use it in logs.

## Recipe 8. Hooks on Windows, DirectX or other DLL functions

`QueryPerformanceCounter`, `XInputGetState`, `IDXGISwapChain::Present` and similar are not in `CrimsonDesert.exe` and have no CDAL ID. Leave them on MinHook as they are. If the author wants them listed in `CDAL/hooks.log` and chained with other CDAL mods, use the address forms:

```cpp
static cdal::hooks::FunctionHook<decltype(&QueryPerformanceCounter)> g_qpc;
g_qpc.install_at(reinterpret_cast<std::uintptr_t>(&QueryPerformanceCounter), &HookedQpc, {"My Mod", 0}, &err);
```

When using the C API (`cdal_hook_function`), pass the pointer slot that your detour reads directly as `original`: unlike `MH_CreateHook`, `cdal_hook_function` enables the hook immediately after writing `*original`, so copying from a local temporary afterward leaves a window where another thread enters the detour before `*original` is set.

## Recipe 9. An address CDAL doesn't have

Sort each address with the author first:

| The address is | Route | Who keeps it working after a game update |
|---|---|---|
| Something other mods could use too: a well-known function, a singleton, a struct field | **Request a CDAL ID** | CDAL's maintainers, for every mod |
| Something only this mod needs: a patch site, an instruction mid-function, a long list of addresses | **Site pack** | The author, with one command per game update |

A mod can use both, and can move an address from its pack to a CDAL ID later.

Before you request one, run `python -m cdal_tools strings <exe> <english word> <korean word>` to see which functions, classes and IDs use those strings. For condition tests, run `python -m cdal_tools discover <exe>` and check the ID at the Evaluate entry separately from the description getter. Treat a candidate without RTTI as a research lead only. [ID_FINDING.md](ID_FINDING.md#finding-new-ids-no-mod-uses-yet) explains how to check it.

When two fields use the same read instruction, match the field name and width before choosing an offset ID. An old displacement can now select a neighbor ([PF-133](../pitfalls/README.md#pf-133-two-inventory-flags-resolved-to-neighboring-fields)).

### 9a. Request a CDAL ID

1. Tell the author, per address: what the mod uses it for, the kind (function, instruction, global, offset), and the old pattern or RVA with the game version it was made for.
2. The author runs `tools/request-ids.ps1` from the SDK ([REQUEST_IDS.md](../guides/REQUEST_IDS.md)). It starts the game with the mod, finds every address the mod uses, says which CDAL already has, and files the request. Without the game at hand, the "Request an ID" form in [MOD_AUTHORS.md](../guides/MOD_AUTHORS.md#getting-a-new-id) works too.
3. Until the ID ships, that feature is off, with a log line such as `"<feature> off: waiting for a CDAL id for <what>"`; or the address goes into the site pack (9b) for now.
4. A [deferred suggestion](../maintainers/MAINTAINING.md#patch-analysis-in-one-process) or preliminary repair proposal gives a mod no usable value. When the ID ships, replace the pack entry or the placeholder with the ID and add it to the feature's `require()`.

### 9b. Site pack

The full guide, with the tool's output and what to do after an update, is [PACKS.md](../guides/PACKS.md). Needs CDAL 0.4 or later (0.5 for sites the tool found through a table or the function around them, see PACKS.md step 4). In short:

For a vtable use a [direct reference](../reference/FORMAT.md#pointer-lookup-op-find_ptr). A unique slot alone cannot identify its start.

1. Make `pack/pack.json` in the mod's source with one entry per address: `name` (`Class::member` style), `rva` on the reference build (the game version the mod's addresses are from), `kind` (`function`, `code`, `data`, `vtable`; a struct offset is a constant in the mod's code, not a site), plus `"verify": "body"` for addresses the mod patches and `rtti` for vtables. `ref` for `data` (an instruction that reads the global) is optional: the tool finds one itself. For a global that is a field of a bigger one (or a vtable slot), add `"base"` with the bigger one's start. A virtual function or callback that nothing calls directly needs nothing extra: the tool finds it through the vtable or table that holds it. Only if its `FAIL` says it can't, add `"vtable"` (the pack's vtable site for its class, or a data site at a vtable without RTTI) and `"slot"`, and for a code site inside one also `"offset"` from the function's start. A mod's old pattern gives the RVA: it is where the pattern plus the mod's offset lands on that build. If you can't work it out from the source, put `"rva": "0x0"` and a `"todo"` field that says what the address is and which old pattern found it; the tool skips such sites until the author fills in the RVA and deletes the `todo` line ([PACKS.md](../guides/PACKS.md#2-write-packjson), the `todo` row). Only put addresses in `pack.json`: a constant from the mod's headers (an action key, a flag, an item id) is not a site. If a script writes `pack.json` from a table that mixes both, mark each constant `"literal": true`; signing refuses an unmarked number that can't be the address its `kind` says (outside the exe's sections, in no code section, or not at the start of an instruction). When the tool prints a `FAIL` for a site, the table under step 3 of PACKS.md says what to change.
2. The author runs `tools\pack.ps1 -Pack <mod>\pack` on the reference build. It signs every entry and writes `db\`, `dist\<name>\` and `<name>-ids.hpp` (`namespace cdal::packs::<name>`, with `-` in the name turned into `_`). You can't run this step without the game; leave it to the author. Until it has run, the generated header doesn't exist, so guard the pack code:

```cpp
#if __has_include("pack/my-mod-ids.hpp")
#include "pack/my-mod-ids.hpp"
#define MY_MOD_HAS_PACK 1
#endif
```

   and compile the features that need the pack only `#ifdef MY_MOD_HAS_PACK`. In the `#else` branch, log that the feature is off and call `off()` with the reason, so `hooks.log` says it too, and list the feature in the handover (step 8) under "Off until you do something" with the next step: write `pack.json`, then sign it. Until then that feature is not ported. CDAL Studio's Check marks pack code without a `pack.json` red, and a `pack.json` that was never signed yellow.
3. In the code, open the pack once and use its IDs the same way as CDAL's, then hook through CDAL by address:

```cpp
#include "pack/my-mod-ids.hpp"
namespace pids = cdal::packs::my_mod;
static cdal::Pack g_pack;
static cdal::hooks::Patch g_nop;

// in start(), after cdal::init():
if (!g_pack.open("my-mod")) log("my-mod pack: %s", g_pack.last_error().c_str());

// in a feature's install function:
std::string missing;
if (!g_pack.require({pids::Player::UpdateStamina_drain}, &missing)) { log("stamina off: %s", missing.c_str()); return; }
if (g_pack.status(pids::Player::UpdateStamina_drain) != cdal::Status::Verified) {  // patching needs Verified
    log("stamina off: the game's code changed here");
    return;
}
std::string err;
g_nop = cdal::hooks::Patch::create_at(g_pack.address(pids::Player::UpdateStamina_drain), {0x90, 0x90},
                                      {"My Mod", 0}, &err);
```

4. Hooks use `FunctionHook::install_at`, `MidHook::create_at` and `Patch::create_at` with `g_pack.address(id)`, so they still chain with other mods and show in `CDAL/hooks.log`. Calling and hooking are fine on `Verified`, `Resolved` and `Scanned`; patching bytes only on `Verified`, which after a game update only sites marked `"verify": "body"` (and unchanged vtable or table slots) can reach, so mark every site the mod patches that way. After an update, read the pack report's **Read from a table, function changed** list with the author: those sites are published, but their slot may hold another function now. Keep `cdal::Pack` as a global or static: it can't be copied.
5. The mod ships `dist\<name>\` as `bin64\CDAL\packs\<name>\` next to its `.asi`.

## Recipe 10. Using BSX events instead of hooks

For hotkeys, first read the [native input map](../research/INPUT_SYSTEM.md). On BSX API 3, replace a plugin's passive polling/subclass with `BSX_EVENT_KEY` or [BSX.Hotkeys/1](../../bsx/EVENTS.md#key-events-and-hotkeys-api-3): declare minimum API 3, get/check the service, register the Windows virtual key and exact modifier bits, check the result, retain its token and remove it before freeing callback state. Both conflicting owners still fire and are named in the log. Lua scripts use `bsx.hotkey('ctrl+f5', fn)`; reload/failure removes their tokens. Keys=0 or an unavailable FRAME refuses the feature. Observe/reset held state on focus loss; input remains available to the game. The overlay already shares this observer, so do not add another WndProc hook. Do not replace Raw Input registration, invoke Lua from WndProc, or treat ControlGateBranch/MoveBlocked/AcceptEvents as a proven menu-capture switch.

`WORLD_READY` requires offset ID 395 (`LoadingManager::CompletionPropertyValue`). Resolve it through `cdal_value` when reading the ID-246 property object; do not copy a fixed offset into a plugin. Missing IDs leave the feature unavailable with a reason.

For a normal-return observation, API 3 adds `SAVE_LOAD_AFTER`, `EQUIP_AFTER`, `UNEQUIP_AFTER`, `LOAD_REQUEST_AFTER`, `WEAPON_SWAP_AFTER`, `QUICK_SLOT_USE_AFTER`, `MOVIE_AFTER` and `BATTLE_STATE_AFTER` (17-24). Declare minimum API 3, subscribe to the needed event and check the result. These use checked typed detours, forward every stack argument and return the chain's result unchanged. The separate payloads copy before-call inputs plus a native result or post-call selector; a void setter has no success code. They observe normal chain return on the caller's thread, including failure, without proving world readiness or applied equipment. An API-2 loader refuses minimum 3 before plugin load; older plugins still load on API 3. See [the after-event contracts](../../bsx/EVENTS.md#after-call-events-api-3) before replacing a hook.

API 2 also observes title ticks (37), loading requests (39), paired-slot swaps (101), item use (126), movie open (58) and the HUD battle setter (80). These are before-call events: don't replace a success or completion hook with them. Check each subscription result, and follow [the payload guide](../../bsx/EVENTS.md#additional-events-and-player-comparison-api-2). API 3 separately offers [WORLD_READY](../../bsx/EVENTS.md#world-readiness-api-3) behind `[BSX] WorldReady=1`. Require minimum API 3, check subscription failure, and preserve the mod's behavior when unavailable. It retries for an eligible FRAME within 120 frames after SAVE_LOADED for saves, logging expiry once, and fires after the readiness witnesses for other loads; no title event or replay.

API 3 adds the opt-in [STAT_CHANGE preview](../../bsx/EVENTS.md#stat-observations-api-3), event 16 on ID 10. It turns on when a plugin subscribes; `[BSX] StatChange=0` makes it return unavailable. Its signed delta is a request, not applied damage. The raw fifth argument is actor/null in checked paths: never decode an actor at `source+0x68`. Use `source_actor` only for `BSX_STAT_SOURCE_ACTOR`; other non-null pointers remain unknown. A mod needing post-call success or all native selectors must retain its own CDAL hook and forward all eleven arguments unchanged.

BSX catches access violations and similar faults in a plugin's callbacks on Windows MSVC builds and switches that plugin's events off; a plugin's own hooks and threads are not covered. Callbacks on different threads may run at the same time, so synchronize shared state, and never wait inside a callback for a thread that is unsubscribing the same plugin. See [recovery](../../bsx/README.md#recovering-from-a-plugin-problem) and [dispatch](../../bsx/README.md#dispatch-and-logging).
For Lua scripts, `python -m cdal_tools enroll --source <script folder>` reads `script.json` and tracks all `needs_ids` as one core feature. It records required plugins and packs without checking them; see [ENROLLMENT.md](../reference/ENROLLMENT.md#enroll-a-bsx-lua-script). The offline BSX table in resolve reports checks event ID availability only; keep checking runtime subscription results.

Only if the author wants a BSX plugin. BSX is a preview and its ABI can still change.

| Old hook on | BSX event |
|---|---|
| `Game::Update` (id 33), once per frame | `BSX_EVENT_FRAME` |
| `SaveGame::LoadSlot` (id 41) | `BSX_EVENT_SAVE_LOAD` |
| `ClientEquipment::Equip` (id 34) | `BSX_EVENT_EQUIP` |
| `ClientEquipment::Unequip` (id 35) | `BSX_EVENT_UNEQUIP` |

A BSX plugin is a DLL in `BSX/plugins` with two exports, `bsx_plugin_query` and `bsx_plugin_load`. It lists its CDAL IDs in `bsx_plugin_info.cdal_ids`, and BSX only loads it when they all resolve, so it has no `DllMain` thread, no process check and no `cdal::init()`. The events above fire before the game function runs and observe only: a plugin that changes arguments or skips the call still needs a hook (recipe 1). See [bsx/README.md](../../bsx/README.md) and [bsx/examples/hello_bsx.c](../../bsx/examples/hello_bsx.c).

For completed changes, declare BSX API 2 and subscribe separately to `BSX_EVENT_SAVE_LOADED`, `BSX_EVENT_EQUIP_APPLIED` or `BSX_EVENT_UNEQUIP_APPLIED`. Check each subscription result. These dispatch at the next FRAME boundary after native success and readiness checks, before FRAME subscribers. They preserve events 3–5 and their payloads. Equipment events describe controlled-character slot changes with unknown cause, not necessarily a button press; copy scalar data and do not retain borrowed actor/component pointers. Subscribe before starting the save load; there is no replay. See [completion events](../../bsx/EVENTS.md#completion-events-api-2).

For plugin plumbing, use the [API 2 helpers](../../bsx/README.md#api-helpers): unsubscribe, deferred calls on the next frame, per-plugin settings, status text and named services. Set `min_api_version = 2` when the plugin needs them.

For a Lua test arena, use [API 9 spawn and cleanup calls](../../bsx/lua/README.md). List and remove only this script's spawns. After a queued teleport, confirm arrival from a fresh position and invalidate retries on load or return to title.

## Recipe: actor enumeration and transform queries

For a mod that scans actor memory, use the [offline actor mapping](../research/ACTORS.md#offline-actor-mapping) and the [native argument table](API.md#offline-actor-native-contracts). This recipe is a proposed native integration path; it still needs gameplay validation.

1. Require the registry IDs, key, lookup/release and read-lock IDs together with every field/function the query reads. Never reuse an actor pointer captured on a previous frame.
2. Hook `ClientActorManager::ActorListRead` through CDAL. While the native manager read lock is held, copy only a bounded batch of full actor keys to preallocated storage. Return immediately; no Lua calls or nested manager lookup.
3. Outside that hook, obtain a fresh 0x20-byte `FindActorScope` for each key. Test validity, acquire the actor read lock with `ReadLockScope::Acquire`, read/copy plain values, release the lock, then release the actor scope on every path. Invalidate queued keys at world changes.
4. Use `GetPackedPosition` for position, or the full transform snapshot for `Transform::Get`. Do not treat `PhysicsBody::Position` as Actor+0x90, or a velocity write as a native teleport.
5. Leave teleport disabled until the server descriptor constructor, three flags, server/TLS scheduling and cleanup are proven. A unique ID 318 match does not establish that an arbitrary callback can call it.

## Recipe 11. C, Rust and other languages

Use the C ABI, [`cdal.h`](../../include/cdal/cdal.h) and [`hooks.h`](../../include/cdal/hooks.h), with `cdal/ids.h` for the `CDAL_ID_*` constants. Link `cdal.lib`, or load `cdal.dll` with `LoadLibraryW(L"cdal.dll")` + `GetProcAddress` and check `cdal_library_version()` is 0.2.1 or later before hooking.

```c
typedef uint64_t (*apply_fn)(void*, uint16_t, uint64_t, int64_t, void*, uint8_t, uint8_t, uint8_t, uint8_t, uint8_t,
                             uint64_t*);
static void* g_orig_apply;
static uint64_t hooked_apply(void* s, uint16_t stat, uint64_t r8, int64_t delta, void* src, uint8_t a, uint8_t b,
                             uint8_t c, uint8_t d, uint8_t e, uint64_t* out) {
    return ((apply_fn)g_orig_apply)(s, stat, r8, delta, src, a, b, c, d, e, out);
}

if (cdal_init() != CDAL_OK) { log("CDAL: %s", cdal_last_error()); return; }
const uint32_t need[] = {CDAL_ID_StatusComponent_ApplyStatDelta};
char missing[512];
if (cdal_require(need, 1, missing, sizeof missing) != CDAL_OK) { log("feature off: %s", missing); return; }
cdal_hook_options o = {sizeof o, "My Mod", 0};
cdal_hook_handle h;
if (cdal_hook_function_id(CDAL_ID_StatusComponent_ApplyStatDelta, (void*)&hooked_apply, &g_orig_apply, &o, &h) != CDAL_OK)
    log("feature off: %s", cdal_last_error());
```

Set every `struct_size` field; the ABI uses it to stay compatible.

## Recipe 12. A mod that carries or loads another program

Some mods are two mods: an outer one (a UI, a loader) that carries a prebuilt inner `.asi` or DLL, unpacks it from a resource, or loads it with `LoadLibrary`. Each part touches the game, so each part is ported from its own source. The scan lists them under **Other programs and game-version checks** (step 1).

1. List every program the mod builds, carries or loads before you edit: the scan's list, and anything else you find in the source or the build (a post-build copy step, a resource script, a file name in a string).
2. **With the inner part's source:** port it in the same job, as its own features with their own `require()`, following steps 2 to 8. Build it from that source and ship the new file instead of the old one. In CDAL Studio, Map asks where each part's source is (**Your mod has more than one part**); the folder you choose is copied into `parts/<name>` in the port's copy, its scan is written as `cdal-port-scan-<name>.md`, and the agent ports both. On the command line, `cdal-studio plan <mod> --part "<file>=<source folder>"` does the same.
3. **Without the source:** that part stays off. Leave the old file out of the build and the package, remove the code that loads or unpacks it, and list its features in the handover under "Off until you do something", with the next step (find the source, or ask its author). The verdict is **Partly ported**. Stop there for that part.
4. Never do any of these, even to keep a feature working:
   - Feed CDAL addresses into the unported part (through a file, an INI, shared memory or exported variables). It still runs on its old assumptions: its own patterns, hooks and struct offsets go stale on the next game update, and CDAL can't switch its features off.
   - Patch the inner part's exe-version or hash check so it runs on a new build. It then runs code written for another build.
   - Write into another mod's memory or hook its code. Its hooks don't go through CDAL's chain, so neither mod can see the other, and its next release moves everything.
5. Remove checks of the game exe's hash or version from both parts (step 7).

CDAL Studio's Check marks the line **No other program is carried or loaded unported** red while the mod still loads, unpacks or writes into another program, and yellow when the old file is only left in the folder. Its **What's left** list names each such part.

## Special cases: Lua, saves, stats and inventory

For character-specific triggers, use [`game.focused_player()`](../../bsx/lua/GAME_READS.md#focused-character-observation-gamefocused_player-and-character_changed) after `world_ready`. Retry unavailable reads on another frame. A save request alone cannot establish control or CoSave ownership.

For Lua coordinate/HUD or waypoint ports, use API-3 `game.player_position()` / `game.camera_position()` with every [declared requirement](../../bsx/lua/GAME_READS.md#lua-api-3-read-snapshots), and handle `nil, reason`. They observe copied world XYZ on exact checked builds without native scopes or locks; the player helper includes its inline relative frame. Arbitrary-actor `game.position(actor)` requires `[Lua] SnapshotProvider=1` (the default). Copy the safe [waypoints example](../../bsx/lua/examples/waypoints) for Ctrl+F11 save / Ctrl+Shift+F11 distance ([Player and camera positions](../../bsx/lua/GAME_READS.md#player-and-camera-positions)). Do not infer a teleport API, compass direction, metre scale or atomic ownership from these observations.

For a rain/snow result-scaling port to Lua, use the [host-owned precipitation policy](../../bsx/lua/POLICIES.md), declare its five IDs, request API-3 Changes approval and explain the separate `[Policies] precipitation=1` player opt-in. Call `game.weather.scale_precipitation(rain, snow)` on FRAME with factors 0..1 and handle `nil, reason`; `reset_precipitation()` relinquishes ownership. The host owns the native hooks and preserves the checked callers' extra registers. Do not port a raw hook callback into Lua or mutate climate resources. The `weather_dial` example uses Ctrl+Shift+F5.

For save observers, follow the [save writing and slot identity contracts](../research/SAVES.md#save-writing-and-slot-identity-ids-365-379). Require the complete feature ID set, preserve all five arguments of the numeric-slot writer (including the native options pointer), and hook through CDAL. Copy bounded Steam root/slot identity at native entry; correlate ID 379's publication attempt with that invocation and its final result. Never treat a no-op true return, per-file flush call, load request or cleanup result as proof of a new durable save pair.

For plugin per-save data, use the default-off [BSX.CoSave/1 service](../../bsx/COSAVE.md#c-service) rather than adding private save hooks: declare minimum API 3, tolerate an unavailable service, register a bounded blob callback pair, clear state when the reader reports no data, check `ready` for each handle after a slot change or hot reload, and unregister before freeing state. Lua API-3 scripts have `bsx.save.set/get`. Both CoSave and WorldReady opt-ins are required.

For stat ports, follow the [native stat-system contracts](../research/STAT_SYSTEM.md): select the definition ABI/layout for the build, validate returned row keys, and distinguish stored current from time-dependent current. IDs 293/295/296 take an i64 pointer in R9; ID 294 takes an i64 scalar. Forward the fifth preserveRatio argument for 293/294 and the required writable snapshot for existing ID 77. Do not turn the regeneration hold counter into an unbalanced Boolean setter or treat these native IDs as a direct Lua mutation API.

When porting a camera or posing script, use the [Crimson Frame example](../../bsx/lua/cookbook/crimson_frame/README.md) for approval, per-feature availability, optional Free Cam direction and cleanup when a save changes.

When porting a multiplier to [gameplay hooks](../guides/INTEROP.md), check the returned handle and log the reason on failure. Register it once per script. The host reapplies active hooks after a world change.

For a script that needs controlled attack timing, start with [Action Inspector](../../bsx/lua/examples/action_inspector) on a development host with [Lua API 10](../guides/BSX_ABILITIES.md). Keep a native observation point if the feature needs a verified release event. For attributed HP requests in the game, validate the target and poll the damage ticket as shown in the same guide. Allow either a requested or periodic status update and handle `no_scope` without retrying. Skip `is_ability` events if `combat_damage` triggers the spell. For a known one-shot effect and bank, try `game.audio.post_banked` and log the returned status.

For scripts, the optional [BSX Lua 0.7.2 host](../../bsx/lua/README.md) (`lua_api` 1-9, [10 in development builds](../guides/BSX_ABILITIES.md), and `data_only` `tweaks.json` packs) supports safe events, logs, timers, files, declared address/pack queries, typed settings and checked reads. Its safe tier cannot replace native hooks, raw writes or arbitrary native function calls. For a controlled-character HP request, the API 3 [typed change helper](../../bsx/lua/README.md#changing-the-game) needs `changes: true`, all sixteen declared IDs and player approval of the static-file hash. Use `game.stats.add(0, delta)` only when present, handle `nil, reason`, and retain read-only operation when approval is absent. By default (`[Lua] ServerCommands=0`), valid calls refuse with `stat request semantics and FRAME calling context are not verified` without touching game code (`[Lua] ServerCommands=1` enables queued stat requests from Lua API 3; see [API.md](API.md#lua-api-410-bsx-services--devbridge-v1)). Without `ServerCommands=1`, do not port a native heal to this interface expecting a change. It has no exact setter or inventory mutation API under the default path.

For an advanced Lua port requiring raw data or calls, the separately approved [native tier](../../bsx/lua/README.md#native-tier) is available; arbitrary Lua-callback hooks still need a DLL (compiled register/memory edits use `cdal.rule` in the native tier, and gameplay scalar hooks use `game.hooks` in API 4-10). Set `lua_api: 3, native: true`, declare every CDAL name, and have the player review/approve the folder's logged digest under `[Native]` and `[Native.SHA256]`. Use `ffi.cast` on `cdal.address(name)` only with a checked ABI and lifetime/thread contract. Use guarded `mem.write_*` for data and `cdal.patch(name, binary_bytes)` for code; patches are owned by the script and removed on stop/reload. An unapproved native script cannot start. Keep native scripts interpreted for SEH containment, and retain the `native: safety promises off` warning. No new game-call contract is established by this opt-in.

For Lua inventory observations, select `"lua_api": 3` or newer (`BSX Lua 0.3+`; current `0.7.2` supports up to `"lua_api": 9`), declare all twelve [inventory helper requirements](../../bsx/lua/README.md#lua-api-3-inventory-counts), and use `game.inventory.count(item_id)`. Check for `nil, reason` and keep the successful decimal string intact. It counts exact rows in the controlled actor's own holder; do not substitute it for the native HUD's grouping/storage semantics. The [smoke script](../../bsx/lua/examples/smoke/main.lua) supplies a complete read-only manifest and event trace.

For a read-only Lua port, list every CDAL name in `script.json` `needs_ids`, use `cdal.address(name)`, and pass successful results to `mem.read_ptr`/`read_u8`/`read_u32`/`read_u64`/`read_f32`. Refused or unreadable addresses return `nil, reason`; never assume a nonzero value. Declare compiled pack files relative to the script folder in `packs`, then query `cdal.pack(path):address(site)`. No numeric-ID table is loaded. Timers use milliseconds and defer to a later FRAME; hot reload cancels old subscriptions/events/timers and checks the manifest again. The [Lua module examples](../../bsx/lua/README.md#available-lua-functions) specify precision and lifetime details.

For item spawners and inventory editors, compare each call setup with the [item mapping contracts](../research/ITEMS_EQUIPMENT.md#item-mapping-contracts-ids-260-275). A mod's name such as "commit" or "free placements" is not an ABI witness. Keep all nine planner arguments, distinguish 0xC8 items from 0xE0 placements, and pair native-owned values with their matching destructor. Legacy IDs 147 and 161 are not the four-argument placement apply and 0xE0 heap-vector cleanup. Validate game-thread/realm ownership and paired inventory publication before enabling writes; do not port raw count or unique-ID writes into Lua.

## Windows/DX12 overlay hooks

Preserve the overlay's lifecycle boundaries:
never replace a native HRESULT with an overlay cleanup error, rewrite Present1
parameters, or retain swap chains/back buffers between Presents. Creation copies
method/address/HWND tokens for deferred queue inspection; same-HWND replacements
discard old readiness and GPU state. Input diagnosis uses the existing shared
observer's HWND/focus and pre-filter counters, not a second subclass or polling
fallback. This supersedes the older retained-creation-output rule below.

BSX Overlay is an experimental preview that can conflict with the Steam overlay
when FSR frame generation is active. Preserve the runtime default-off gate: only
`[Overlay] Enabled=1` in `BSX/plugins/BSX.Overlay.dll.ini` opts in. With no opt-in,
the entry point reads the existing host snapshot, logs off once and returns;
no worker/watchdog, subscriptions, input/ReShade registration or hooks may start.
The enabled-path rules below apply only after that read. Restart to change it.

The overlay keeps drawing when frame-generation providers are loaded. Optional shared ID-76/configure hooks and per-chain presents/FRAME observations select a warning when FG appears on; a successful incoming request is not proof of what a downstream hook forwards. No FFX descriptors are changed without a verified provider/composition contract. Preserve per-submission ImGui buffer fences and the window-to-FRAME input queue; WndProc must not wait on the renderer mutex. Use `[Overlay] Debug=1` and [frame generation and diagnostics](../../bsx/overlay/README.md#frame-generation-and-diagnostics) before claiming graphics/input compatibility. The software cursor does not authorize gameplay-context writes.

When porting pointer controls, use `BSX.Overlay.State/2` for hover, position and buttons on DX12 and ReShade. See the [service guide](../guides/INTEROP.md).

For an overlay on BSX, start with the optional
[BSX Overlay](../../bsx/overlay/README.md). Keep plugin load free of DXGI/D3D calls
and waits. Keep the [independent deadlines before and after the first FRAME](../../bsx/overlay/README.md#rendering-input-and-lifetime). Observe loaded DXGI
factory exports, then read factory/swap-chain/queue vtables returned by the game's
own calls. Do not create dummy graphics objects during startup. Use
`FunctionHook::install_at` with the plugin name and priority 0; these are not game
addresses and need no CDAL IDs. Check every hook
result. On successful creation, copy the swap-chain identity and method addresses.
Retain only the supplied queue object. Inspect it on the worker after a later
FRAME outside creation. Verify the exact direct creation queue
and require a successful Present on that same chain before readiness. Do not hook
ExecuteCommandLists or other D3D12Core methods; GPU setup waits for UI open.
Creation HRESULTs/output must
survive observation failures unchanged;
never select an arbitrary same-device queue. Retain call-through slots for
in-flight detours, fence GPU resources before resizing, and fail closed on
unsupported devices/queues. Build UI and queue console actions on FRAME. ReShade
integration must request its exact versioned ImGui table, with no layout casts.
A compatible table can return copied IO. Follow the [cursor fallback](../../bsx/overlay/README.md#reshade-and-widget-versioning) when a write does not persist.
Missed creation or a discovery timeout switches the overlay off; never wait for
discovery from FRAME or join a blocked graphics worker during shutdown.

## World-state ports

For clock, weather, pause or slow-motion mods, read [world-state IDs 320-334](../research/WORLD_STATE.md#world-state-ids-320-334) before reusing a saved structure layout. These contracts decode the inline snapshots behind IDs 224/225, preserve the native time request's stack arguments and distinguish the weather trigger controller from the intensity-getter object. Require every used ID; use the timer offset IDs instead of hardcoded struct offsets. Preserve native menu scaling and actor scopes. A client cutscene handle has different behavior from its server counterpart, and a menu speed of 1.0 is not an all-clear signal.

## When a mod changes state through native requests

For IDs 335-349, follow the [request pipeline contracts](../research/REQUEST_PIPELINE.md). This is an offline map of existing native paths, not a new calling recipe or a replacement for feature requirements and CDAL-owned hooks.

1. Identify the existing validated client action, such as item use 126 or equip wrapper 280. Preserve its full ABI and current owned item/session context; do not replace it with a fabricated raw packet.
2. Trace sender acceptance through native dispatch and the selected receiver. A zero result is not a completion event, and route mode does not guarantee one thread.
3. If reading a server character, copy the full client actor key under the client contract, then use 338/339 in a proven server context, take the actor read lock, copy POD values and release both scopes before returning to script code.
4. Leave a helper disabled when its thread, descriptor, permission, cancellation or acknowledgement contract is unresolved. No arbitrary callback-post API was established.

## Combat observation ports

For damage/death hooks, read the [combat contracts and probes](../research/COMBAT_MAPPING.md) before substituting IDs 380-394. First classify the original hook as a stat mutation, attack-result observation, death transition, attribution callback, revive completion or delayed loot timer. Preserve all native arguments and the exact build layout. Do not replace a landed-hit callback with raw STAT_CHANGE or label a reaction float as damage. The [API-3 opt-in adapter](../../bsx/EVENTS.md#combat-events-api-3) provides HIT 26, DEATH 27 and REVIVE 28 with FRAME-delivered scalar keys; check subscription availability and accept its documented sampling/coverage limits before substituting it. Damage and credited-killer fields are omitted; no KILL event. Do not invoke native packet handlers or death/revive functions from Lua. Existing BATTLE_STATE events remain unchanged.

### Updating a Lua read-helper manifest

For actor/position/stat-value/cutscene reads, declare all helper IDs from [GAME_READS.md](../../bsx/lua/GAME_READS.md#lua-api-3-read-snapshots) (or use `"uses"` bundles on `lua_api: 4+`) and handle `nil, reason` when `[Lua] SnapshotProvider=0`. See [examples/where_am_i](../../bsx/lua/examples/where_am_i/main.lua) for a read-only step diagnostic with no raw-read or FFI fallback.

1. For item/stat name or item-definition reads, add `DefinitionTable::Capacity`, `DefinitionTable::CachedRows` (or `RowEntries`/`Row`), `DefinitionRow::Key` and `DefinitionRow::InternalName` to `needs_ids` alongside the existing helper requirements. The name-member ID (457) is shared by item/stat definitions (even where `457` resolves to `0`, and BSX Lua automatically switches to `6137` on newer row-entry layouts). Weather also needs `WeatherState::Resource`, `WeatherResource::Climate`, `Climate::RainBase` and `Climate::SnowBase` (IDs 450-456).
2. Pass the compact ordinal to `game.stat_name`; its serialized `_key` is separate. An unloaded cache row remains unavailable; do not call a native loader from a safe script.
3. Use smoke's default `ItemId=-1` to search loaded definitions for `Money_Copper`, or set an explicit known row. Read the logged name/key before interpreting its count; no portable silver/gold money ordinals are assumed across builds.
4. Retest stat names, money lookup and `WORLD_READY` in game.

### Porting client requests to Lua

1. For Lua API 3+, declare `changes: true` and the [equipment request IDs](../../bsx/lua/examples/equip_toggle/script.json). Obtain the player's approval for the folder and static SHA-256; without it the script stays read-only and `game.request` is absent.
2. Call `game.request.equip(external_bucket, inventory_index, explicit_slot_tag)` or `game.request.unequip(slot_tag)` only from Lua callbacks. The host enforces FRAME identity, exact checked layouts, guarded player/component/item checks and native fault poisoning. Do not pass a row as an index, fabricate an owned item view or call server receivers.
3. Treat true as queued. The host lazily hooks sender 335 with owner `BSX.Lua`, forwards all arguments and native returns, and requires one expected packet with queue status zero. Nil can mean an uncertain outcome after a send; never retry automatically. Wrapper zero alone is insufficient.
4. Confirm the controlled actor, load generation, tag, APPLIED event and item readback. Copy the cancellation pattern from [equip_toggle](../../bsx/lua/examples/equip_toggle/main.lua). For item use, follow the separate recipe below.
5. ID 415 identifies an accumulated-input stat builder, whose client semantics keep `game.stats.add` refused under `[Lua] ServerCommands=0`; with `ServerCommands=1` on `lua_api: 3+`, `game.stats.add` queues onto the server simulation loop. Follow the [remaining native-action probes](../research/REQUEST_PIPELINE.md#lua-request-helper-investigation).

### Porting one-item use to approved Lua

1. Start with [quick_potion](../../bsx/lua/examples/quick_potion/script.json), retaining its `lua_api: 3`, `changes: true` and required IDs. Set a reviewed consumable row in its settings before obtaining the player's folder/static-hash approval. Row ordinals are not portable item keys.
2. Find the current external bucket and zero-based item index. Call `game.request.use_item(bucket, index)` from a Lua callback; the host preserves the native default-one action and equip's permission, FRAME, player, inventory, sender-token and fault guards. Do not pass a quantity, action selector, auxiliary pointer or owned item view.
3. Log true as queued; on nil report the reason and inspect state without retrying. Subscribe to Lua API-3 `quick_slot_use_after` (native event 22), then separately read the item count and inspect the intended effect. Event 22 only reports a normal wrapper return and has no actor/request identity. Cancel on load/player changes or timeout.

For stat ports, the [day-6 caller map](../research/STAT_SYSTEM.md#client-stat-request-follow-up) checks `NormalMovementMethod` and the direct receiver-348 route around ID 10. Do not copy the equip request recipe onto 415 or treat STAT_CHANGE as a universal acknowledgement. Use the [heal_hotkey approval probe](../../bsx/lua/examples/heal_hotkey/main.lua) for approval testing; retain the refusal when `[Lua] ServerCommands=0`.
