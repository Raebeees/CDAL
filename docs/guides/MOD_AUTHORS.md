# Using CDAL in a plugin

## Using an AI coding agent

You can have Claude Code, Codex, Cursor, Copilot or another coding agent port your mod to CDAL, or write a new one. CDAL ships instructions written for them: [AGENTS.md](../../AGENTS.md), [agents/PORTING.md](../agents/PORTING.md) and [agents/API.md](../agents/API.md).

AI-assisted inspection and development follow the same [licence](../../LICENSE) permissions as work done manually. Using an agent does not grant additional rights to copy, adapt or redistribute CDAL/BSX, or waive the written-permission requirements for modified or repackaged distributions. The SDK integration and example-code permissions still apply to your mods.

1. Download `CDAL-SDK-<version>.zip` from the [releases](https://github.com/cdal-dev/CDAL/releases) page.
2. Unzip it into your mod's folder as `third_party/cdal-sdk/`. The agent reads the instructions from there, and your build uses its headers and `cdal.lib`.
3. Open your mod's folder in the agent and give it this request (change the mod name):

   > Port this mod to CDAL. Read third_party/cdal-sdk/AGENTS.md first and follow it, including docs/agents/PORTING.md step by step. Start by running the port scan it describes and show me the table of features, addresses and CDAL IDs before you change any code. List any address CDAL doesn't have instead of keeping its pattern. The mod's name for hook owners is "My Mod".

4. Read the table it shows you. Check that each feature maps to the IDs you expect, and decide what to do with addresses CDAL doesn't have (see [Getting a new ID](#getting-a-new-id)).
5. Let it make the changes. At the end it gives you the "Done means" checklist from AGENTS.md and test steps for the game.
6. Build, then test in game with the steps it gave you. `CDAL/hooks.log` must list your mod's hooks with your mod's name.

To make every later session in your mod's repository follow the same rules, add one line to your own `AGENTS.md` or `CLAUDE.md`: `This mod uses CDAL. Follow third_party/cdal-sdk/AGENTS.md for anything that touches game addresses or hooks.`

The scan also works on its own, without an agent: `python -m cdal_tools port-scan <your mod's source>` (from the SDK's `python` folder) lists your mod's byte patterns with the CDAL IDs that have the same bytes, your hooks and patches, and what to change for each.

## We can port it for you

If you'd rather not do the port yourself, the CDAL maintainer can do it for you.

1. Ask, either way:
   - On GitHub: Issues, New issue, **Port my mod**.
   - On the [CDAL Discord server](https://discord.gg/Ucyp39ayUX).
2. Share your mod's source. A private link is fine.
3. The maintainer runs the port scan, adds the addresses CDAL doesn't have yet as new IDs or puts them in your mod's own site pack, ports the code, builds it and tests it in game.
4. You get it back as a pull request to your repository or as a zip, with the test results and the CDAL version it needs.
5. When you release it, update your Nexus page so players know it needs CDAL: [On your Nexus Mods page](#on-your-nexus-mods-page).

You stay the author, and nothing is published without your OK. A mod whose source isn't available can only be ported by its author; run `cdal-studio inspect <file.asi>` (or `port-scan` on the source) to see how many of its patterns match CDAL IDs.

## Pick IDs

Before you use an ID in a system the game guards closely (actors, items and equipment, saves, stats, combat, input, world state and the rest), read its research map in [the docs index](../README.md#research-maps). Each map says which arguments, threads and lifetimes are checked, and what is still unknown.

Every symbol in `db/symbols/*.json` has a permanent numeric ID and a name. The generated `include/cdal/ids.hpp` exposes them as `cdal::ids::<Class>::<member>`, with the kind and a description in a comment. [ids.md](../reference/ids.md) lists them all in one table, with whether each has a value on each game version. Kinds:

| Kind | Meaning | Read it with |
|---|---|---|
| `function` | A function entry point | `cdal::address`, `cdal::ptr<Fn>`, `cdal::Relocation<Fn>` |
| `code` | An instruction inside a function, for a mid-function hook | `cdal::address` |
| `data` | A global variable (often a singleton pointer: dereference once) | `cdal::ptr<T**>` |
| `vtable` | A virtual function table, usually found by its class's RTTI name | `cdal::address` |
| `offset` | A plain value, usually a struct member offset | `cdal::value` |

If what you need is missing, get it added as below. Don't keep a private signature in your mod: an ID in CDAL gets fixed for everyone when a patch breaks it, and yours would not.

Addresses only your mod uses (the instructions it patches, long lists of hook sites) go in a **site pack** instead: your mod's own list with IDs of its own, opened with `cdal::Pack` and kept working after each update by one command. See [PACKS.md](PACKS.md).

## Retired and replaced IDs

Many mods on Nexus were first written for game build 1.0.0.2976, before the DLC. If a mod you port, or a port scan you saved, uses one of the IDs below, move that feature to the replacement. A replacement is a different place in the game, not a new name for the old one: read its description in [ids.md](../reference/ids.md) and check every register and argument before you move a hook. None of the old IDs has a value on the current game, so `require()` switches off any feature that still asks for one.

| Old ID | What happened | Use instead |
|---|---|---|
| `TodEngine::sInstance` (135) | Misidentified: the address is an inline lock object | `Engine::sInstance` (178). Dereference it once and check for null; drop the old slot-8 and `+0x2F8` assumptions |
| `Appearance::BatchEquip` (164) | Misidentified: the address is a straight-path helper | `Appearance::ApplyEquipmentBatch` (179). Check and forward its arguments before you change a hook |
| IDs 6048 and 6049 | Misidentified functions. CDAL withdrew both stored values and signatures. | [Request the intended site](REQUEST_IDS.md) |
| `StatusComponent::GetStatEntry_Access` (139) | Same computation since the DLC, but the index is in rcx, not rdx | `StatusComponent::GetStatEntry_IndexAccess` (750), or `StatusComponent::GetStatEntry_Hook` (11) for the entry address |
| `ConditionInfo::GetByRow` (115) | The lookup takes the row by value in edx, with no pointer wrapper | `ConditionInfo::GetByRowValue` (751) |
| `Friendly::SetNpcRecord` (170), `Friendly::SetPetRecord` (171) | The writers copy 0x78-byte records with the key at +0x60; the pet writer takes its key in dx and the record in r8 | `Friendly::SetNpcRecord78` (752), `Friendly::SetPetRecord78` (753). Where trust sits inside the record is not established yet |
| `Inventory::AddItemCount_Hook` (21) | Moved into the protector's virtualized code | `Inventory::InsertIntoHolder` (146) and `Inventory::GetItemCount` (168) |
| `AffinityRecord::PrepareCommit_Hook` (22), `AffinityRecord::WriteCurrent_Hook` (23) | Not in ordinary code, likely virtualized | None found |
| IDs described as "withdrawn" | Their only evidence was withdrawn at its authors' request | [Request a new ID](REQUEST_IDS.md) |
| `Camera::WriteZoomFov` (26), `Camera::ZoomFov` (27) | No camera store to that offset is left | `PlayerCameraComponent::AfterApply` (186), the `PlayerCameraComponentScript` IDs (201, 202), the `ViewRenderer` camera offsets (513, 514) |
| `ClientActor::PlayerCapture_Hook` (7) | The site is gone | The BSX FRAME event with `WorldSystem::sInstance` (1) and `ClientActorManager::ControlledActor` (194) |
| `DragonMount::ForcedDismount_Write` (28) | The store pair is gone | The related no-fly checks `DragonSummon::RoofRestrict_Test` (29) and `DragonSummon::VillageRestrict_Branch` (30) |

Some descriptions were corrected too. Check your detour's arguments, buffer sizes and ownership against the current description if your mod uses one of these:

- IDs 77, 79, 137, 144, 146, 158, 163 and 166. In particular, ID 77 takes five arguments, ID 146 at least nine, and ID 144 needs the output buffer size its description gives.
- `Combat::EvaluateJustWindow` (156). RCX is the nearby **attacker's** combat object, not the defender's. The defender comes from the caller, `ClientTargetActorComponent::UpdateJustCandidates` (590), through `ClientTargetActorComponent::Owner` (593). AL (attack eligibility) and the `[rsp+0x28]` bool-out (timing window open) are separate results; neither alone proves a perfect guard or evade happened. Re-check a hook that treated RCX as the player, or forced either result to true. See [the perfect guard and evade contract](../research/COMBAT_MAPPING.md#perfect-guard-and-evade-window).
- Trinity's equipment-effect refresh pattern matches two unrelated functions (IDs 1336 and 1337); ID 1338 is the equipment-component method it probably means; verify in game before shipping. See the [pattern review](../research/TRINITY_PATTERN_REVIEW.md).

## Getting a new ID

1. **Check it isn't there already.** Search [ids.md](../reference/ids.md) (or `include/cdal/ids.hpp`) for the class or function name, and for words from what it does: descriptions say what each ID is. If you find one, read its description to make sure it's the same place, then use it.
2. **Ask for it.** Pick one way:
   - **The request tool (easiest).** It finds every game address your mod uses, says which ones CDAL already has, writes a checked signature for each new one, and files the request for you. One command from the SDK: `powershell -ExecutionPolicy Bypass -File .\request-ids.ps1`. The step-by-step guide is [REQUEST_IDS.md](REQUEST_IDS.md).
   - **Request form by hand.** On GitHub, go to Issues, then New issue, then **Request an ID**. Describe what the address is and what your mod does with it. Give the game version, and either the byte pattern your mod scans for or the address as an offset from the start of `CrimsonDesert.exe`. That is enough: the maintainers write and test the signature.
   - **Pull request.** If you can write the signature yourself, follow [Adding a symbol](../maintainers/MAINTAINING.md#adding-a-symbol) and send it from your fork as [CONTRIBUTING.md](../../CONTRIBUTING.md#send-a-change-with-a-pull-request) shows. CI checks the ID, the name and the signature format once the maintainer starts it.
3. **What happens next.**
   1. A maintainer gives the address a permanent ID number.
   2. They check its signature on a memory dump of the current game, where it must match exactly once, and add its value for that game version.
   3. They merge it.
   4. Within minutes, the `CDAL-data-<build>.zip` on the [releases](https://github.com/cdal-dev/CDAL/releases) page is rebuilt with it. The next library release carries it too.
4. **Use it in your mod.**
   1. Take the new `include/cdal/ids.hpp` from the repository (or from the next SDK).
   2. Add the ID to the `require()` list of the feature that needs it.
   3. Players who haven't updated their `CDAL/` folder yet get "missing" for that ID, and that feature switches off cleanly. On your mod page, say which CDAL data it needs, e.g. "run `bin64\CDAL\Update CDAL.cmd` to get the latest CDAL data".

## Enroll your mod

Once your mod is on CDAL, enroll it in CDAL Studio, so the mod status board shows whether it keeps working after each game patch: [ENROLL.md](ENROLL.md).

## Classes without an ID

Most game classes have MSVC RTTI, so CDAL can find a class's vtable by its name, and name the class of an object, with no ID at all:

```cpp
// Is this actor the local user's? Compare its vtable pointer with the class's.
const std::uintptr_t user_vt = cdal::find_vtable("pa::ClientUserActor");  // or ".?AVClientUserActor@pa@@"
if (user_vt && *reinterpret_cast<std::uintptr_t*>(actor) == user_vt) { /* ... */ }

// What is this object? Useful while reversing, and in logs.
if (const char* type = cdal::class_name(object))
    log("%p is a %s", object, cdal::demangle_rtti(type).c_str());  // "pa::ClientUserActor"
```

`find_vtable` returns 0 when the class has no RTTI or no unique primary vtable, and `class_name` returns null for anything that isn't an object with a vtable in the game, so both are safe to call on a guess. The first `find_vtable` for a name scans the module once (well under a second), so call it from your worker thread, not from a hook. A vtable that has an ID is faster still: its address comes from the database. To list every class, run `python -m cdal_tools rtti` on a `cdal-dump` (see [FORMAT.md](../reference/FORMAT.md#classes-cdal_tools-rtti-find_vtable-class_name)). From C, use `cdal_vtable_by_type`, `cdal_class_name` and `cdal_demangle`.

## Initialise, then require

```cpp
#include <cdal/cdal.hpp>
#include <cdal/ids.hpp>
namespace ids = cdal::ids;

DWORD WINAPI start(LPVOID) {
    Sleep(20000);  // see "Timing" below
    if (!cdal::init()) { log(cdal::last_error()); return 0; }

    static cdal::Feature stamina{"My Mod", "Infinite stamina"};
    std::string missing;
    if (!stamina.require({ids::StatEntry::SetCurrent, ids::StatEntry::Current}, &missing)) {
        log("infinite stamina disabled on CDAL " + cdal::build() + ": " + missing);
        return 0;
    }
    install_hooks();
    return 0;
}
```

`require` is the one rule: check everything a feature needs, together, before hooking anything. If one ID is missing on this game build, switch that feature off and log the reason. Nothing in CDAL throws or crashes: unknown or unresolved IDs give `address() == 0`, `value() == std::nullopt`, and a reason in `require(..., &missing)`. In header-only mode `last_error()` reports initialization errors; lookup failures do not update it. In shared mode it reports the last runtime error on the calling thread.

`cdal::Feature` also tells `cdal.dll` whether the feature is on, for `CDAL/hooks.log` and crash notes ([API.md](../agents/API.md#feature-states-cdalfeature-c-api-6)).

## Timing

Ultimate ASI Loader injects every ASI in `bin64` into every process that loads its `winmm.dll` from there, and that includes the game's `crashpad_handler.exe`. In there your plugin finds no game code: lookups fail, and a plugin that logs or writes files would overwrite the game's copy. So the first thing `DllMain` does is check the process:

```cpp
static bool in_game_process() {
    wchar_t path[MAX_PATH * 4];
    const DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH * 4);
    const wchar_t* name = path + n;
    while (name > path && name[-1] != L'\\' && name[-1] != L'/') --name;
    return CompareStringOrdinal(name, -1, L"CrimsonDesert.exe", -1, TRUE) == CSTR_EQUAL;
}

BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH && in_game_process())
        CloseHandle(CreateThread(nullptr, 0, start, nullptr, 0, nullptr));
    return TRUE;
}
```

BSX plugins don't need this: BSX only runs inside the game.

Don't call `cdal::init()` or resolve IDs inside `DllMain`. The loader lock is held, and with Denuvo the game code may not be fully unpacked that early. Use a worker thread, or resolve from the first hook that fires. When the database matches the build, lookups are a binary search. On an unknown build, the first lookup of each ID scans the module once, which takes a few to a few tens of milliseconds per ID. In shared mode, `cdal.dll` writes each result to `CDAL\cache\scan-<pe timestamp>-<size of image>-<database hash>.txt` and reads it back on the next start with the same game exe and the same database, so the game only pays for those scans on the first start after a patch. A new database (from `Update CDAL.cmd`) starts a new file and deletes the old one. Results remembered there come back as `Scanned`, exactly as a fresh scan would, and a failure says `remembered from an earlier start`. To make CDAL scan again, delete the `CDAL\cache` folder. A static (header-only) build turns this on with `Options::scan_cache = true`.

## Hooking

Hook through CDAL's hook manager (`cdal/hooks.hpp`, part of `cdal.dll`) rather than calling MinHook or SafetyHook yourself. Mods that hook the same function on their own can race each other while writing, overwrite each other's bytes, or run in whatever order they happened to load. Through CDAL, they share one hook and run as a chain in a defined order.

Measured in the game with two test mods on one function: when both hooked it themselves, only one kept working and the other stopped without an error. Through CDAL both kept working, each with every call. The runs are in [Testing the hook manager against mods' own hooks](../maintainers/MAINTAINING.md#testing-the-hook-manager-against-mods-own-hooks).

```cpp
#include <cdal/hooks.hpp>

// Take and pass on every argument the ID's description lists: the game reads all eleven.
using u8 = std::uint8_t;
using ApplyFn = std::uint64_t (*)(void* stats, std::uint16_t stat, std::uint64_t r8, std::int64_t delta, void* src,
                                  u8 a, u8 b, u8 c, u8 d, u8 e, std::uint64_t* out);
static cdal::hooks::FunctionHook<ApplyFn> g_apply;

std::uint64_t on_apply(void* stats, std::uint16_t stat, std::uint64_t r8, std::int64_t delta, void* src,
                       u8 a, u8 b, u8 c, u8 d, u8 e, std::uint64_t* out) {
    if (stat == 0 && delta < 0) delta /= 2;  // stat 0 is HP
    return g_apply.original()(stats, stat, r8, delta, src, a, b, c, d, e, out);  // the rest of the chain, then the game
}

// After cdal::init() and cdal::require(), from your worker thread:
// install() works in place, so on_apply can call original() as soon as the game reaches it.
std::string err;
if (!g_apply.install(ids::StatusComponent::ApplyStatDelta, &on_apply, {"HalfDamage", 0}, &err))
    log("half damage disabled: " + err);
```

`code` IDs point at the exact instruction the description names, with the registers it lists. A mid hook gets those registers and can change them:

```cpp
static cdal::hooks::MidHook g_no_wear;
g_no_wear = cdal::hooks::MidHook::create(ids::ItemDurability::ApplyDelta_Hook, [](cdal_context& ctx) {
    auto item = reinterpret_cast<std::uint8_t*>(ctx.rsi);  // per the description
    if (static_cast<std::int16_t>(ctx.r12) < 0) ctx.r12 = 0;  // r12w = signed delta; negative is wear
}, {"NoWear", 0}, &err);
```

Byte patches go through CDAL too, so they can't silently land on top of another mod's hook:

```cpp
static cdal::hooks::Patch g_nop;
g_nop = cdal::hooks::Patch::create(ids::Some::Site, /*offset*/ 0, {0x90, 0x90}, {"MyMod", 0}, &err);
```

The rules:

- **Owner.** Give every hook your mod's name. It appears in `CDAL/hooks.log` and in conflict messages, so players can tell who to report to.
- **Priority.** Higher runs first, and ties run in the order they were added. Leave it at 0 unless you need an order. Higher priority enters earlier; lower priority enters later. Inspect a result after calling `original()`, but remember that earlier hooks can still change it after your detour returns.
- **Call `original()`** unless you mean to block the call. Blocking also skips every mod after you in the chain. `original()` is fixed when you hook and stays valid while other mods hook and unhook, so it is safe to store it and to call it from any thread.
- **Function and mid hooks on one address** work together, in either order: the mid hooks run first, with the registers the game called the function with, then the function hooks. A mid hook inside the bytes a function hook moved (a few bytes after its start) is refused.
- **Return addresses across chains and mid hooks.** Earlier function hooks or a `MidHook` on a `call` instruction change `_ReturnAddress()` inside the callee. Capture call-site identity via an entry `MidHook` reading `*(uintptr_t*)ctx.rsp` instead ([PF-167](../pitfalls/README.md#pf-167-midhook-on-a-call-site-and-earlier-chain-hooks-changed-callee-return-addresses)).
- **Code that can't be moved is refused.** A hook moves the first 5 bytes at its address elsewhere. When those bytes hold a branch back into themselves (a tight loop), or one forward across another short branch, SafetyHook would move it wrong, so CDAL refuses the hook with an error that names the instruction. Pick an address a few instructions later.
- **Conflicts fail cleanly.** A patch that overlaps another mod's patch or hook, or a hook that would overwrite someone's patch, is refused. `err` names the other mod, and nothing is written. Treat it like a missing ID: switch the feature off and log the reason.
- **Unhooking.** `reset()` or destroying the object removes your hook from the chain, and the others keep running. A detour or callback that a game thread is running at that moment finishes normally: `original()` then skips every hook that was removed, and a `MidHook` callback is never freed, so it stays safe to run. Unhook before your DLL unloads. `cdal.dll` itself stays loaded from the first hook or patch on, even if every mod that uses it unloads, because the game's code still jumps through it. At game exit you don't need to: CDAL ignores unhooks once the process is shutting down.
- **Crash notes.** Once any mod initialises CDAL in the game, or hooks or patches through it, a crash writes `CDAL/crash-<date>-<time>-<pid>.txt`: the crash address, the modules on the crashed thread's stack, every hook and patch with its owner and the module its code is in, and the last lines of `hooks.log`. Hooks whose code is on the crashed stack, and patches at the crash address, are marked `<<`. Players' bug reports include it, so a clear owner name is what makes it useful. The game's own crash handler still runs after it, and so does every other crash logger, including ones installed after CDAL. A crash inside a `MidHook` callback is caught too: Windows can't walk the stack back through a mid hook's stub, so without CDAL such a crash closes the game with no crash handler at all; CDAL's mid hook dispatcher calls the handlers itself. That protection is in the MSVC build of `cdal.dll` (the one players install); a MinGW build doesn't have it. Each note starts with a copyable `Signature:`, flags duplicate modules, and includes context set via `cdal::ScopedCrashContext` (C API 8).
- **Reading code another mod hooked.** `cdal::hooks::read_original(address, n)` (CDAL 0.6) returns the game's bytes even where a CDAL hook's jump or patch now sits. Use it, not a raw pointer, to check an instruction before you patch it or to read an operand at a hooked function's start. `cdal.dll`'s own signature scan does the same, so a hook placed through CDAL never stops another mod's IDs from being found on a build CDAL has no stored values for.
- **Mods that don't use CDAL** can still hook the same functions. CDAL chains on top of a hook that is already there, and `hooks.log` names the module that placed it. A mod that hooks later with MinHook or SafetyHook usually stacks on top of CDAL's hook, because those libraries relocate the jump they find. CDAL can't protect against two hook libraries writing at the same moment, or against raw byte writes over a hooked function. Those are the cases the shared manager removes, so ask those authors to switch.

The C API is `cdal/hooks.h`. It has the same functions for C, Rust or any other language. `cdal::hooks::list()` (or `cdal_hook_count` / `cdal_hook_at`) returns every active hook and patch registered through CDAL with its owner, priority and chain position, for an in-game mod menu. A complete plugin is in [examples/shared_hooks](../../examples/shared_hooks/shared_hooks.cpp).

Prefer `offset` IDs over literal struct offsets. Layouts move between patches too, and CDAL reads them out of the game's own instructions. Where there is no `offset` ID and you read a table or manager through a `data` ID, take the field offsets from that ID's description for the build that is running. An ID's address can still be right on a new build while the layout behind it moved: for example, table managers such as `CharacterInfoManager::sInstance` (52) and `ItemInfoManager::sInstance` (92) have moved their row count and row-entry layout across game patches, so a mod that reads old hardcoded offsets gets the wrong count and fails to find the row. Updating CDAL doesn't change offsets written into your mod. Where CDAL has a lookup function for the table, such as `CharacterInfo::GetByRow` (53) or `ItemInfo::GetByRow` (95), call it instead of reading the table yourself. Where a description says a field is "not re-checked" on the build that is running, don't read that field. The [pitfalls register](../pitfalls/README.md) lists layout changes found so far ([PF-003](../pitfalls/README.md#pf-003-table-manager-descriptions-still-give-the-pre-205-layout)).

Always hook by CDAL ID (`FunctionHook::install`, `MidHook::create`, `cdal_hook_function_id`, `cdal_hook_mid_id`), call functions through `cdal::address` / `cdal_address` or `info.address` rather than adding `info.value` to the executable base as an RVA, and rely on CDAL's signatures and `offset` IDs instead of private byte witnesses inside game functions or hardcoded offsets. That lets CDAL keep your mod working across future updates, including mechanical contract adapters, without a mod release. (Adapted `reg_alias` IDs work only with `MidHook` / `cdal_hook_mid_id`, and `Patch::create` refuses adapted IDs at any offset. Never patch or read original bytes from an adapter.)

### Migrating gradually from MinHook

You can move an existing MinHook plugin onto CDAL's shared hook chain one hook at a time:

- **Gradual migration with `install_at`:** Every hook and patch API has both an ID form (`FunctionHook::install`, `MidHook::create`, `Patch::create`; C: `cdal_hook_function_id`) and a raw-address form (`install_at`, `create_at`; C: `cdal_hook_function`). Hooks placed by address join the exact same shared chain, priority order, `CDAL/hooks.log`, and crash notes as ID-based hooks. Switch MinHook calls to `install_at` first, then move targets to shared CDAL IDs or a [site pack](PACKS.md) one by one.
- **Validating original bytes behind existing hooks:** Use `cdal::hooks::read_original(target, size, &changed, &err)` (C: `cdal_read_original`, CDAL 0.6) instead of raw pointer reads to check prologues or operands. It returns the game's original bytes even where another CDAL hook or patch sits, and `changed` reports whether CDAL currently modifies that range. If a non-CDAL mod hooked `target` before CDAL saw it, `read_original` returns the bytes that mod left, and `HookInfo::foreign` names that module.
- **Multi-hook rollback:** If a feature installs several hooks and a later one fails, call `.reset()` (C: `cdal_unhook`) on the earlier hooks in that group and mark the feature off with `feature.off(err)`.

```cpp
static cdal::hooks::FunctionHook<FnA> g_hook_a;
static cdal::hooks::FunctionHook<FnB> g_hook_b;
static cdal::Feature g_feature{"My Mod", "Feature"};

bool install_group(std::uintptr_t resolved_b) {
    std::string err;
    const cdal::hooks::Options opts{"My Mod", /*priority=*/0};  // higher runs first

    bool cdal_hooked = false;
    auto bytes = cdal::hooks::read_original(resolved_b, 4, &cdal_hooked, &err);
    if (bytes.size() != 4 || bytes[0] != 0x48) { g_feature.off("unexpected bytes"); return false; }

    if (!g_hook_a.install(ids::StatusComponent::ApplyStatDelta, &detour_a, opts, &err)) {
        g_feature.off(err);
        return false;
    }
    if (!g_hook_b.install_at(resolved_b, &detour_b, opts, &err)) {
        g_hook_a.reset();  // roll back earlier hooks in this group
        g_feature.off(err);
        return false;
    }
    return true;
}
```

See [PORTING.md Recipe 1](../agents/PORTING.md#recipe-1-minhook-or-safetyhook-inline-or-detours-function-hook) for the full MinHook before/after steps.

### Player, component and loading offsets

Each ID's description in [ids.md](../reference/ids.md) gives the exact registers and build values. Require every ID a feature uses, obtain member offsets with `cdal::value`, and check each pointer before following the next member. These are borrowed pointers; reading them does not acquire the game's lifetime protection.

1. Dereference `WorldSystem::sInstance` once to get the world. Read its `WorldSystem::ActorManager` pointer, then the manager's `ClientActorManager::ControlledActor` pointer. The latter is the actor read by the native `ScopeAttacher<ClientActor>` getter, which also checks validity. The manager is `pa::ClientActorManager`: its `+0x28` is an embedded `pa::WindowsConditionVariable`, not the player; read the actor member through `ClientActorManager::ControlledActor`. Note that controlled-actor identity can change during possession or character switches.
2. Read `Actor::Components` once. From that table, read `ActorComponents::Equipment` for equipment, or `ActorComponents::Status` followed by `CommonStatusActorComponent::StatContainer` for stats. The stat container is the object the existing `StatusComponent` stat-function IDs take; the status actor component is a separate object. The checked stat-delta caller passes its source actor directly. There is no checked source-context-to-actor `+0x68` field: `Actor::Components` owns that offset.
3. Read `LoadingRequest::Stage` and `LoadingManager::Stage` as bytes, without another pointer dereference. The former is the requested selector, the latter the manager's selector, which can change during `LoadingManager::QueueRequest`. Neither byte by itself proves that a world is playable; keep the existing BSX completion-event conditions.

Before hooking or calling `UsableItem::Use` (126) or `Movie::Open` (58), read their full [catalog descriptions](../reference/ids.md). Item use takes eight arguments and returns its 32-bit result pointer; movie open takes a state pointer and a narrow path and returns a bool. The extra u16 parameter and auxiliary-result layout are not fully mapped; preserve those native arguments when hooking, and do not treat these functions as a standalone safe mutation API.

## Linking modes

- **Header-only** (default): include `cdal.hpp`. Each plugin loads the database itself. That costs a few KB and nothing to install beyond the `CDAL/` folder.
- **Shared runtime**: `#define CDAL_SHARED` before including `cdal.hpp` and link `cdal.lib`. All plugins share one `cdal.dll`, one database and one scan. The hook manager lives in `cdal.dll`, so plugins that hook link `cdal.lib` and should use this mode too. BSX plugins always use it: BSX has already started `cdal.dll` when it loads them.
- **C ABI**: `cdal.h` from any language. Option and result structs carry `struct_size`, so the ABI can grow without breaking old callers. `cdal_init()` is idempotent.

## What to ship

Just your plugin. A header-only plugin can also carry its own database, so it works when players haven't installed CDAL. Compile one with `cdal compile`, embed the `.cdal` bytes (an RCDATA resource, for example) and pass them as `Options::embedded_data` and `Options::embedded_size`. A database in `CDAL/` for the exact game build still wins, and so does a newer one, so players who update CDAL after a patch get the fix without a new release of your plugin.

The [licence](../../LICENSE), section 2, expressly permits this SDK integration, unmodified SDK headers and import libraries as build dependencies, adapted examples, and embedded unmodified official databases (including ones you compile from unmodified official sources). Your own mods, plugins, scripts, tools and independently authored site packs keep their own licence; you do not have to publish your source. Include `LICENSE` and the applicable third-party notices with copied or compiled CDAL/BSX material. You can place them in your mod's licences folder.

Inspecting the source, private modifications and contribution forks are allowed. Distributing modified CDAL/BSX implementations, independent fork releases or repackaged runtimes requires written permission. Complete official archives may be shared unchanged as standalone downloads, and mod managers may download and install them.

For `data-*` downloads, use the licence inside the particular archive; the game-version tag can receive updated archives. Versions from before this repository started are covered by the [licence](../../LICENSE), section 6.

### License & continuity FAQ

- **Can I publish, monetize, or choose my own license for my mod?** Yes. `.asi` plugins, BSX plugins, BSX Lua scripts, `tweaks.json` packs, and independently authored site packs belong to you. You can license them as MIT, GPL, proprietary, or anything else, and keep donations/Patreon as you see fit, as long as you keep the required `LICENSE` and `THIRD_PARTY_NOTICES.md` notices when distributing compiled SDK/example material.
- **Why isn't CDAL/BSX itself MIT?** A source-available core prevents fragmented forks of `cdal.dll` or `BSX.asi` from overwriting shared hook chains, signature databases, or player updater paths. Authors and players can inspect every line, build privately for themselves, and submit pull requests, while keeping one compatible runtime on Nexus Mods and GitHub.
- **What happens if maintainers step back or a patch breaks something?** Everyone already has the full C++/Rust/Python source code, the database schemas (`db/symbols/`, `db/builds/`), the local patch-day tooling (`tools/patch-day.ps1`), and the right to inspect and privately build it. Any long-term transfer or re-licensing of upstream stewardship would happen explicitly under [LICENSE](../../LICENSE).

Players install CDAL once: the `CDAL/` folder, plus `cdal.dll` if any plugin uses the shared runtime or the hook manager. Say on your mod page which CDAL it needs, the highest that applies:

| Your mod uses | Say |
|---|---|
| a site pack recipe with [read store32](../reference/FORMAT.md#store-displacement) | requires CDAL 0.9.2 |
| a site pack recipe with `find_ptr` ([vtable restrictions](../reference/FORMAT.md#pointer-lookup-op-find_ptr)) | requires CDAL 0.9 |
| direct C calls to `cdal_build_flags` or `cdal_set_crash_context`, or a pack recipe with `func_start` or `find_in_func` ([FORMAT.md](../reference/FORMAT.md#function-ops-func_start-find_in_func)) | requires CDAL 0.8 |
| `cdal_build_supports` / `cdal::Library::build_supports`, or a site pack recipe with `read sub32` ([FORMAT.md](../reference/FORMAT.md)) | requires CDAL 0.7 |
| `cdal::hooks::read_original` / `cdal_read_original` | requires CDAL 0.6 |
| a function hook and a mid hook on the same address (yours or another mod's), or a site pack with sites found through a table or the function around them ([PACKS.md](PACKS.md#4-use-the-pack-in-your-mod)) | requires CDAL 0.5 |
| a site pack through `cdal.dll` | requires CDAL 0.4 |
| `find_vtable` or `class_name` through `cdal.dll` | requires CDAL 0.3 |
| the hook manager | requires CDAL 0.2 |
| only header-only lookups | requires CDAL |

### On your Nexus Mods page

When you upload the first version of your mod that uses CDAL, tell players they need it, in two places:

1. **Requirements.** In your mod's **Files** tab, open the new file's menu, choose **Set file requirements**, then **Add additional requirement**, pick CDAL and set **Min. version** to the version from the table above. Click **Save requirements**. Mod managers and the Nexus download page then show players that the file needs CDAL. Add CDAL under your mod's requirements on Nexus Mods (or as an **off-site requirement** linking CDAL's releases page).
2. **Description and changelog.** Add the line from the table (for example "Requires CDAL 0.7"), say that players install CDAL once for all their mods and that your mod doesn't ship `cdal.dll`, and link CDAL's releases page.
3. **Older files.** Move the last file that doesn't use CDAL to the **Old versions** category, so players can tell the two apart.
4. **Enroll the mod** ([Enroll your mod](#enroll-your-mod)), so its status after each game patch shows in [mods.md](../reference/mods.md) and on the Discord server.

Do steps 1 and 2 for every later file too, raising the minimum version when your mod starts needing a newer CDAL.

A plugin that links `cdal.lib` won't load against an older `cdal.dll` that lacks a function it uses; one that loads `cdal.dll` with `GetProcAddress` can check `cdal_api_version()` first. Never ship your own copy of `cdal.dll`. One copy per game folder is what lets mods see each other's hooks.

## Checking a BSX plugin or Lua script

Writing your first BSX plugin? Start with [Write your first BSX plugin](../../bsx/FIRST_PLUGIN.md).

1. Before you start the game, run `python -m cdal_tools bsx-doctor "<bin64>"` from the SDK's `python` folder. It checks the BSX install, its INI files, Lua manifests and approvals, and changes nothing ([startup diagnostics](../../bsx/README.md#startup-diagnostics-and-offline-doctor)).
2. After a start, read the `Startup summary:` in `BSX/bsx.log`. It lists each plugin and script as loaded or off, with the reason.
3. Lua tracks each script's error count and last error. `:reload <folder>` reloads it and its dependents ([diagnostics and reload](../../bsx/lua/README.md#diagnostics-and-reload)).

The [BSX Overlay](../../bsx/overlay/README.md) shows the same status in game, with a Lua console. It is experimental and off by default; read its guide before you switch it on.
