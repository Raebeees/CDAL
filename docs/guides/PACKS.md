# Keeping your mod's own addresses working after game updates (site packs)

This guide is for authors of ASI mods. It shows how to make every game address your mod uses keep working after a game update, including the ones CDAL has no ID for, with one command per update.

## Words used here

- **Address**: a place in the game's code or data that your mod uses, such as a function it hooks, an instruction it patches, or a global variable it reads. Here it's written as an **RVA**, its distance from the start of `CrimsonDesert.exe` in memory (the address in a disassembler minus `0x140000000`).
- **ID**: CDAL's permanent number for one address. CDAL's own IDs are shared by all mods (see [MOD_AUTHORS.md](MOD_AUTHORS.md)).
- **Site pack**, or just **pack**: your mod's own list of addresses, with IDs of its own. CDAL finds them again after every update, the same way it finds its own.
- **Reference build**: the game version your addresses are from, for example `1.0.0.3576`.
- **Signature**: a short byte pattern that matches the game's code in exactly one place, so the address can be found again when the code moves. You don't write these: the tool does.

## When to use a pack, and when to ask for IDs

- **Ask for CDAL IDs** ([REQUEST_IDS.md](REQUEST_IDS.md)) for addresses other mods could use too: well-known functions, singletons, struct offsets. CDAL's maintainers keep them working for everyone.
- **Use a pack** for everything else: the places only your mod patches, the instructions in the middle of a function you check or rewrite, and long lists of addresses (a pack can hold thousands). You keep a pack working yourself, with the tool below, usually in under a minute per update.

A mod can use both.

## How it works

1. You list your addresses once, in a file called `pack.json`.
2. On the reference build, the tool writes a signature for each address. For an address inside a function whose exact code your mod depends on, it also records a fingerprint of that function's code.
3. After a game update, the tool finds each address again and sorts them:
   - **verified**: found, and the function's code is the same as before. Only its position changed.
   - **found**: found. You didn't ask for a code check.
   - **code changed**: found, but the function's code is different now. Your mod should leave this one alone until you've looked at it.
   - **not found**: the code is gone or changed too much.
4. It writes the files your mod ships in `CDAL\packs\<your pack>\`. Your mod opens the pack with CDAL and asks for its addresses by ID.

If a player's game updates before you publish new files, CDAL still finds your addresses in the new game when your mod starts (one pass over the game's code, about a second). Those come back as **scanned**: found, but nothing checked the function's code. Your mod decides whether that's good enough for each address (step 6).

## What you need

- Crimson Desert from Steam, on the game version your addresses are from (only for step 3, once). If the game has already updated, see "My game has already updated" below.
- [Python](https://www.python.org/downloads/) 3.10 or newer. When you install it, tick **Add python.exe to PATH**.
- The CDAL SDK, `CDAL-SDK-<version>.zip` from the [releases](https://github.com/cdal-dev/CDAL/releases), the newest release. The tool is `tools\pack.ps1`.

## Steps

### 1. Make a folder for the pack

Make a folder in your mod's source, for example `MyMod\pack`. Everything the tool writes goes there. Keep it in git with the rest of your mod.

### 2. Write `pack.json`

Put a file called `pack.json` in that folder. Here is a complete example:

```json
{
  "pack": 1,
  "name": "my-mod",
  "reference": { "build": "1.0.0.3576", "pe_timestamp": "0x6AED2E85", "size_of_image": "0x13CC4000" },
  "sites": [
    { "name": "Player::UpdateStamina", "rva": "0x1A2B3C0", "kind": "function" },
    { "name": "Player::UpdateStamina_drain", "rva": "0x1A2B41D", "kind": "code", "verify": "body" },
    { "name": "World::sInstance", "rva": "0x5E21A88", "kind": "data" },
    { "name": "Inventory::vftable", "rva": "0x4C1F2B0", "kind": "vtable", "rtti": ".?AVInventory@pa@@" }
  ]
}
```

- `"pack": 1` stays as it is.
- `name` is your pack's name: 1 to 32 characters of `a`-`z`, `0`-`9`, `_` and `-`, starting with a letter or digit. It names the folder players get, `CDAL\packs\my-mod\`, so use your mod's name.
- `reference` is the game version your addresses are from. For game 2.04.08 copy the line above as it is. For another version, run `python -m cdal_tools fingerprint "<game>\bin64\CrimsonDesert.exe"` from the SDK's `python` folder: it prints the two numbers.
- `sites` is your list. One line per address:

| Field | What to put |
|---|---|
| `name` | A name for the address, like `Area::thing`: letters, digits and `_`, parts joined with `::`. It becomes the constant in your code, and its ID never changes while the name stays the same. |
| `rva` | The address, as an RVA in hex. |
| `kind` | `function` for the start of a function, `code` for an instruction inside one, `data` for a global variable, `vtable` for a class's virtual function table. |
| `verify` | Optional, for `function` and `code`: `"body"` if your mod depends on the function's exact instructions, for example because it patches bytes there or checks them first. Then a changed function counts as **code changed** instead of found. Leave it out when you only call or hook the function at its start. |
| `ref` | Optional, for `data`: the RVA of an instruction that reads or writes the variable, such as `mov rax, [rip+...]`, to write the signature for. Without it, the tool finds such an instruction itself. |
| `base` | Optional, for `data` without `ref`: when the variable is a field of a bigger global, or a slot of a vtable, that code only uses from its start, put that start here. The tool finds the start and adds the distance, so your mod still gets the field's own address. Only use it when the field sits at a fixed distance from the start, because the tool can't check that after an update. `-Rebase` moves it along with `rva`. |
| `vtable`, `slot` | Optional, for a `function` that nothing calls directly, only through its class's vtable (a virtual function). The tool usually finds these by itself (see "How the tool finds a pattern", item 4). Use these fields when it says it can't, or to choose the vtable yourself: the `name` of the pack's `vtable` site for that class (or of a `data` site at the vtable, for a vtable without RTTI), and the function's slot in it, counting from 0. The tool then reads the function's address from that slot in each game version. Add `"verify": "body"` as usual if your mod patches it; this also works for a short function the exception table doesn't list (a jump thunk or a leaf function), whose body the tool reads up to the `int3` padding after it. A `code` site inside such a function takes the same two fields plus `offset`, its distance from the function's start. |
| `rtti` | Needed for `vtable`: the class's decorated name, such as `.?AVInventory@pa@@`. `python -m cdal_tools rtti <exe> --grep Inventory` lists them. |
| `literal` | Optional: `true` for a number from your mod's source that is not an address, such as a key, a flag or an item id, when a script writes `pack.json` from a table that holds both. The tool leaves it out: no signature and no ID. Signing refuses such a number when it isn't marked (see "When something goes wrong"), because a pattern written for it would find some unrelated code. |
| `todo` | Optional: a note for an address you haven't found yet, with `"rva": "0x0"`. The tool skips that site (it prints a `FAIL` line with your note), but it still gets its ID, so your mod's code can use it already and gets `Missing` for it. When you have the address, put it in `rva`, delete the `todo` line and sign again. `-Rebase` writes these lines too (step 6). |

If your mod keeps its addresses in a table in its source, write a short script that prints this file from the table, so the two never drift apart.

### 3. Sign the pack (once)

1. Unzip the SDK anywhere, for example to `C:\CDAL-SDK`.
2. Open PowerShell in `C:\CDAL-SDK\tools`: in File Explorer, open that folder, click the address bar, type `powershell` and press Enter.
3. Run, with your pack folder:

   ```powershell
   powershell -ExecutionPolicy Bypass -File .\pack.ps1 -Pack C:\src\MyMod\pack
   ```

   The first run sets up Python and the disassembler in their own folder (once). Then it says "This is the pack's reference build" and writes a signature for each address.
4. Read the lines that start with `FAIL`. Each says why that address got no signature, for example "a vtable site needs rtti". Fix the line in `pack.json` and run step 3 again. The other addresses are kept either way.

How the tool finds a pattern for each address, so you know what a `FAIL` means:

1. **The address's own bytes**, or an instruction up to 64 bytes before it in the same function, plus the distance.
2. **The function it's in**: the function's own pattern plus the address's distance from the function's start. Sites with `"verify": "body"` always use this, so the code check covers them. The tool knows a function from the game's exception table (`.pdata`), and finds small "leaf" functions that aren't in it from the calls to them and from the pointers to them in vtables and tables of callbacks.
3. **The code that uses it**, for a function or global whose own bytes appear more than once in the game: an instruction that calls it, jumps to it or reads it, plus the step from that instruction to the address.
4. **The table that holds it**, for a function that nothing calls directly, only through a pointer: a virtual function in its class's vtable, or a callback in a table of them. The tool finds the table by its class's RTTI name, or through the code that uses the table, and then reads the pointer in it. Nothing needs adding to `pack.json`.
5. **The function around the code that uses it**, when that code is repeated elsewhere in the game (the compiler copied it into several functions): the function the instruction is in, found by its own bytes or through its callers, then the instruction's distance from the function's start. The tool checks the instruction's bytes there each time, so if the function changed, your mod gets `Missing` for the site rather than a wrong address.

Patterns leave rebuild-moved bytes open (`??`) but keep struct offsets ([details](../reference/FORMAT.md#site-packs)).

Before any of these, the tool checks that the address can be what its `kind` says: a `function` or `code` site must be in a code section and start an instruction of the function it is in, and any site must be in a section of the exe. A number that fails this is usually a constant from your mod's source, not an address.

Items 3 to 5 only use instructions the game's code really has: the tool decodes the code around each one from the start of its function, and doesn't use bytes that are in no function it knows. Four bytes inside a longer instruction can read like an instruction that uses the address, and a pattern on those bytes would match on this build but give a wrong address, or none, after an update.

A `FAIL` means none of the five matched exactly once. The message says which case it is:

| The `FAIL` says | What it means | What to do |
|---|---|---|
| "is in no section of the exe", "which holds no code" or "is not the start of an instruction" | The number can't be the address of that kind: most often it is a constant (a key, a flag, an id) that was copied into `pack.json` with the addresses. | If it's a constant, delete the line or add `"literal": true` to it. If it's a real address, check it and its `kind` in your disassembler: a `code` site must point at the first byte of an instruction. |
| "it is in no function the tool can find" | The address isn't inside any function: often padding (`int3`) between functions, or a number that isn't an address. | Check the address in your disassembler. |
| "no instruction reads or writes it directly. Code uses 0x..., 0x... bytes before it: ... add \"base\"" | The global is probably a field of a bigger global, or a slot of a vtable, that the game only uses from its start. | Add `"base"` with the address the message names to that site in `pack.json`, and sign again. |
| "no instruction calls or uses it (a virtual function?)" | Nothing calls the function and no table holds a pointer to it, and its code has identical copies. It may be reached through a vtable the game builds at run time, or the address may be wrong. | Check the address in your disassembler. If you know a vtable that holds it, add a `vtable` site for the class (with `rtti`) and give this site `"vtable"` and `"slot"` (step 2). |
| "Pointers to it are held at 0x..., in tables that have no RTTI and no code with a unique pattern uses" | Only a table of pointers leads to the function, and the tool can't find that table. | Find the code that uses the table in your disassembler. Add a `data` site for the table there (with `ref`, the instruction that loads it), and give this site `"vtable"` (that data site's name) and `"slot"`. |
| "none of the N instructions ... has a unique pattern" | The code that uses it is repeated too (for example inlined copies), and the functions around that code couldn't be found either. | Pick a nearby unique instruction in your disassembler and make that the site, or find the global through a bigger one with `"base"`. |

The tool wrote:

- `db\`: the signatures and the addresses for each game version. Commit it.
- `dist\my-mod\`: the files your mod ships (step 5).
- `my-mod-ids.hpp`: your pack's IDs as C++ constants, in `namespace cdal::packs::my_mod`.

### 4. Use the pack in your mod

C++, header-only or with `CDAL_SHARED` (then `cdal.dll` 0.4 or later):

```cpp
#include <cdal/cdal.hpp>
#include "pack/my-mod-ids.hpp"

namespace ids = cdal::packs::my_mod;
static cdal::Pack g_pack;

bool start() {
    if (!g_pack.open("my-mod")) {                 // reads <game>\bin64\CDAL\packs\my-mod\
        log("my-mod: %s", g_pack.last_error().c_str());
        return false;
    }
    std::string missing;
    if (!g_pack.require({ids::Player::UpdateStamina, ids::World::sInstance}, &missing)) {
        log("my-mod: not available on this game version: %s", missing.c_str());
        return false;                              // or switch off only the features that need them
    }
    hook(g_pack.address(ids::Player::UpdateStamina), &my_update_stamina);

    // Patching bytes needs the same code as on the reference build: ask for Verified.
    if (g_pack.status(ids::Player::UpdateStamina_drain) == cdal::Status::Verified)
        patch(g_pack.address(ids::Player::UpdateStamina_drain));
    else
        log("my-mod: the stamina drain code changed in this game version; that feature is off");
    return true;
}
```

`status()` gives:

| Status | Meaning | Safe for |
|---|---|---|
| `Verified` | Found, and the function's code is the same as on the reference build. Sites with `"verify": "body"`, and sites read from a vtable or another table of pointers, get this check. | Everything, including patching bytes. |
| `Resolved` | Found by the tool, with no code check asked for. | Calling and hooking. |
| `Scanned` | Found when your mod started, on a game version your pack has no file for yet. Nothing checked the code. | Calling and hooking. Not patching bytes. |
| `Missing` | Not available. `address()` returns 0. | Nothing: switch that feature off. |

From C, or any language that can call a DLL: `cdal_pack_open("my-mod", NULL, &pack)`, then `cdal_pack_lookup(pack, id, &info)` (its `info.status` and `info.address`), `cdal_pack_address`, `cdal_pack_require` and `cdal_pack_close`. See `include/cdal/cdal.h`.

For scanning, `ptr` or `expect` needs CDAL 0.5, `read sub32` 0.7, `func_start` or `find_in_func` 0.8, [`find_ptr`](../reference/FORMAT.md#pointer-lookup-op-find_ptr) 0.9 (vtable scans also need independent RTTI or a direct code reference) and [read store32](../reference/FORMAT.md#store-displacement) 0.9.2. List the requirement on your mod page (step 5).

Several packs can be open at once, next to CDAL's own database. Opening one costs nothing on a game version the pack has a file for, and one pass over the game's code (about a second) on a version it hasn't.

### 5. Ship it

Put the files from `dist\my-mod\` into your mod's download at `bin64\CDAL\packs\my-mod\`, next to your `.asi`. On your mod page, say which CDAL it needs: "requires CDAL 0.4" for a pack, or the higher version from the note at the end of step 4. [What to ship](MOD_AUTHORS.md#what-to-ship) has the full table. To test on your own PC, add `-Install` to the command in step 3: it copies the files into the game.

### 6. After every game update

1. Let Steam update the game.
2. Run the same command as in step 3. Now it finds every address in the new game version and prints a report:

   ```
   ## Site pack on game build 1.0.0.3600
   - 41/43 found (12 with an unchanged function body)
   - 1 found, but the function's code changed: the mod should keep these off
   - 1 not found
   ```

   The same report is saved in `reports\<version>.md` in your pack folder.

   The check of a function's code covers every part of it: the compiler sometimes splits rarely used code off into a separate range far away, and a site there is checked too, including that the part is still at the same distance from the function's start.

   A site read from a vtable or another table of pointers (its signature has a `ptr` step) is checked even without `"verify": "body"`: the function in that slot must be the one from the reference build. When the game adds a virtual function, the slots after it move, and the same signature would read the neighbour. If the reference function is up to 4 slots away now, the site is **not found** ("the table moved its slots") instead of given the wrong function. If the function in the slot is just different (its code changed, or it's another function and the old one is gone), the site is still found, and the report lists it under **Read from a table, function changed** for you to check.
3. Look at what's under **Read from a table, function changed**, **Code changed** and **Not found**. Check each table site in your disassembler: if the function in that slot isn't the one your mod expects, fix its slot (step 4) before players use it. You can leave them: your mod gets `Missing` for them on this version and switches those features off. To fix them, go on with step 4. Otherwise skip to step 5.
4. **Fixing addresses.** Run the command once more with `-Rebase` added:

   ```powershell
   powershell -ExecutionPolicy Bypass -File .\pack.ps1 -Pack C:\src\MyMod\pack -Rebase
   ```

   This makes the new game version your pack's reference build. `pack.json` gets every address that was found in the new version, and the old file is kept as `pack-<old version>.json`. Each address that wasn't found, or whose code changed, gets a line like `"todo": "not found in 1.0.0.3600; this is still its address in 1.0.0.3576"` and is left out until you fix it:
   1. Open `pack.json` and search for `todo`.
   2. Find that address in the new game version (in your disassembler) and put it in that line's `rva`. For a site whose code changed, check that your mod's code still fits the new code first.
   3. Delete the `"todo"` line.
   4. Run the command from step 3 again (without `-Rebase`). It signs the fixed sites on the new version.

   If you've checked every **Code changed** site already and they're all fine where they are, add `-AcceptChanged` next to `-Rebase`: they take their new address and no `todo`. IDs never change in all this, so your mod's code stays the same.
5. Ship the new files from `dist\my-mod\`. They hold every game version you've run the tool on, so players on an older version keep working too.

Players who update the game before you publish keep most of your mod working anyway: CDAL scans your addresses when the mod starts, and they come back as `Scanned`. `cdal.dll` remembers the results in `CDAL\packs\<pack>\cache` for that game exe and pack file, so only the first start scans; your new pack file starts a new cache. Only the features that need `Verified` wait for your update.

## Doing it automatically

If you also run CDAL's patch-day tool (`tools\patch-day.ps1`, for CDAL maintainers), add `-Register` once:

```powershell
powershell -ExecutionPolicy Bypass -File .\pack.ps1 -Pack C:\src\MyMod\pack -Register
```

From then on every patch-day run updates your pack from the same copy of the new game, right after CDAL's own update, and writes the report into your pack's `reports\` folder. A problem with a pack is reported and never stops CDAL's own update.

## Options

Add these to the command in step 3.

| Option | What it does |
|---|---|
| `-Install` | Copy the finished files into `bin64\CDAL\packs\<name>\` of your game, to test. |
| `-Register` | Update this pack on every patch-day run (see above). |
| `-Rebase` | Make the installed game version the pack's reference build (step 6.4). |
| `-AcceptChanged` | With `-Rebase`: also take the new address of sites whose function's code changed. |
| `-Build <name>` | The name for a new game version in the files and reports, for a dump whose file has no version. Default: the exe's file version, such as `1.0.0.3600`. |
| `-GameDir <folder>` | The game folder, if the tool can't find it through Steam. |
| `-Image <file>` | Use this `CrimsonDesert.exe` or `cdal-dump` file instead of the installed game. |

## When something goes wrong

- **"the pack has no signatures yet: run this once on its reference build first."** The game you pointed the tool at isn't the pack's reference build, and the pack was never signed. See the next point.
- **My game has already updated, and the pack was never signed.** Signing needs the exe of the reference build, once. Either point `-Image` at a copy you kept, or download the old version through Steam: press Win+R, run `steam://open/console`, and type `download_depot 3321460 <depot> <manifest>` (SteamDB lists the depot and manifest of each version). Or write `pack.json` with the current version's addresses and `reference` (step 2 says how to get it) and sign on that.
- **A site in a function shows "verify needs the site to be inside a function in the exception table".** That address isn't inside any function the game lists, so its code can't be checked. Remove `"verify": "body"` from that line.
- **Many sites are "not found" after an update.** The game's code changed a lot around them. Use `-Rebase` (step 6.4): it keeps every address it did find, so you only look up the rest.
- **"this was the pack's reference build before a rebase".** That game version's addresses came from you, so the tool keeps them as they are. Nothing to do.
- **"Python 3.10 or newer is needed."** Install Python as above, close PowerShell, open a new window and run the tool again.

## Without the script

The script runs these, which you can also run by hand from the SDK's `python` folder:

```powershell
python -m pip install capstone numpy                             # once
python -m cdal_tools pack update C:\src\MyMod\pack --image "<game>\bin64\CrimsonDesert.exe" --build 1.0.0.3600
```

`pack update` signs on the reference build and finds the addresses again on any other, then compiles. `--build` names the new build; a name the pack already uses for another exe (such as the reference build's) is refused, so pick another. The single steps are `pack sign`, `pack resolve` and `pack compile`; `python -m cdal_tools pack --help` lists them. The file format is in [FORMAT.md](../reference/FORMAT.md#site-packs).
