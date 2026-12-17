# Finding IDs from the game's code alone

For AI agents (Claude, Codex and others) and people who look for game addresses for CDAL: how to repair an ID a game patch broke, and how to find new IDs that no mod uses yet, with nothing but the game's own code. No other mod's patterns, no Cheat Engine table, no one at the PC.

Read [AGENTS.md](../../AGENTS.md) first. Everything here is read-only research until the last step; a value goes into `db/` only through the steps in [From a candidate to an ID](#from-a-candidate-to-an-id).

## The rules

1. **Search in Korean as well as English, in every encoding.** The game's developer messages, table-loader errors and editor descriptions are Korean. They name the system, the table and the field a function works on. They come as UTF-8 and UTF-16LE (the `L"..."` descriptions of condition functions and editor fields). Check CP949/EUC-KR too: `cdal strings` reports any encoding a build adds. Some words only exist in one encoding: 수배 (wanted) and 지도 (map) only in UTF-16.
2. **Count only text that code points at.** Bytes that decode to Hangul in UTF-16 or CP949 are everywhere in packed data. `cdal strings` and `cdal discover` keep a string only when a `lea r64, [rip+disp32]` points at its first byte, which is why the earlier "UTF-16 is only noise" finding was wrong.
3. **Prefer evidence that survives a recompile**: RTTI class names and vtable slots, strings, the call graph. Byte patterns of the function body are the last resort, and must not depend on rel32 displacements.
4. **Never guess a value.** A candidate needs a contract read from the code (what each register holds, what it returns, what each offset is), a signature that finds it on the two newest builds, and the in-game ID check. Until then it is a candidate in a report, not an ID.
5. **Batch work uses two independent answers.** When an agent repairs or researches IDs in bulk, run each ID twice independently (with report-only workers never writing directly to `db/`) and accept a value only when both runs give the same value with the same contract. Anything else goes to a second look or a person.

## The tools

All are `python -m cdal_tools <command>` from the repository's `python/` folder (or the SDK's), read-only, and need `numpy` and `capstone` (`pip install numpy capstone`). `<exe>` is a game exe or a `.cddump`; the database names its build by PE fingerprint.

| Command | What it gives you |
|---|---|
| `strings <exe> [words...]` | Every string the code uses that contains any of the words, case-insensitive, in ASCII, UTF-8, UTF-16LE and CP949. Type Korean as Korean. For each string: the instructions that use it, the function (from the exception table, else the int3 padding), the vtable slots that point at that function with their RTTI class, and the CDAL ID there or `no CDAL ID`. `--korean` keeps Korean strings only, `--encoding utf-16-le` one encoding, `--no-id` only strings no ID's function uses, `--json` everything. |
| `discover <exe> -o report.md --json report.json` | The coverage map: strings by encoding, the topics (type and member names) the Korean messages mention with how many of their functions have an ID, the game's named condition functions with their Evaluate and the game function each one calls, the classes and slots that have IDs, and a ranked list of candidate functions. About 20 seconds. |
| `rtti <exe>` | Every class with RTTI, its vtables and slot counts, its bases. |
| `disasm <exe> <rva> [--function] [-n N]` | Instructions at an address, naming every CDAL ID among the targets. |
| `xrefs <exe> <rva>` | Who calls, jumps to or reads an address, and the vtable slots and tables that point at it. |
| `suggest <new exe> --previous-image <old exe>` | Repairs for IDs a patch broke: the old bytes first, then the function matcher ([MAINTAINING.md](../maintainers/MAINTAINING.md#repair-suggestions)). |
| `audit <new exe> --previous-image <old exe>` | Checks every value of a new build, with the matcher as a second opinion. |
| `diff-query <old exe> <new exe> --old-build <old> --new-build <new>` | Both builds loaded once (about a minute), then JSON requests on stdin with `disasm-pair`, `vtable-diff`, `vtable-evidence`, `xrefs-both`, `strings-both`, `test-sig` (a candidate signature on both builds) ([MAINTAINING.md](../maintainers/MAINTAINING.md#both-builds-loaded-once-cdal-diff-query)). For repairing many IDs of one patch. |
| REA over MCP (`tools\ghidra\rea-mcp.json`) | For research agents on a PC with Ghidra set up ([GHIDRA.md](../maintainers/GHIDRA.md#3a-research-agents-rea-over-mcp)): REA's tools on the build's analysed Ghidra project, in one open session (decompile, callers, callees, references, types, value flow). The same rule as for query.ps1 below: a witness, and a value still needs two agreeing runs. |
| `tools\ghidra\query.ps1 <rva or ID>` | On a PC with Ghidra set up ([GHIDRA.md](../maintainers/GHIDRA.md)): Ghidra's decompiled C for the function, its callers and callees, the data it references and the references to the address, with CDAL IDs labelled. One more witness from the game's code: Ghidra's names, types and argument guesses are leads, so check registers and offsets with `disasm`, and a value still needs two agreeing runs. |
| `idcheck plan` / `tools\id-check.ps1` | Checks IDs in the running game, with no one at the PC ([MAINTAINING.md](../maintainers/MAINTAINING.md#checking-every-id-in-game)). |

### Korean words that find things

Sample string counts from a reference game build. The developers wrote most system names in English inside Korean sentences (`InventoryInfo의 _maxSlot를 읽어들이는데 실패했다`), so search the English identifier and the Korean word together: `strings <exe> Inventory 인벤토리`.

| English | Korean | Strings |
|---|---|---:|
| item | 아이템 | 150 |
| inventory | 인벤토리 | 18 |
| equip, equipment | 장착, 장비 | 30, 16 |
| riding, mount | 탑승 | 58 |
| battle, combat | 전투 | 11 |
| wanted (bounty) | 수배 | 6 (UTF-16 only) |
| crime | 범죄 | 7 |
| knowledge | 지식 | 27 |
| quest | 퀘스트 | 6 |
| time | 시간 | 61 |
| save | 저장, 세이브 | 36, 7 |
| load, loading | 로드, 로딩 | 234, 40 |
| move | 이동 | 52 |
| camera | 카메라 | 57 |
| skill | 스킬 | 52 |
| level | 레벨 | 41 |
| mercenary, companion | 용병 | 66 |
| looting | 루팅 | 9 |
| buff | 버프 | 29 |
| map | 지도 (UTF-16), 맵 (UTF-8) | 8, 8 |
| region | 지역 | 22 |
| gimmick (interactive object) | 기믹 | 102 |
| housing | 하우징 | 18 |
| recovery | 회복 | 8 |
| revive | 부활 | 4 |

Words with no Korean string hits (스태미나, 체력, 낚시, 요리, 은신): the code calls those systems by their English names (`Stamina`, `Hp`), so search English.

## Repairing an ID a patch broke

1. Run patch day; it resolves, audits, adds the safe repairs and quarantines the rest, and its draft repair pull request (`repair/<build>`) lists what is left, most needed first, with a suggestion for each ([MAINTAINING.md](../maintainers/MAINTAINING.md#after-a-game-patch-one-command)). Work on that branch, and take an ID out of the build's `quarantined` list once it has a value. Take every **high** confidence suggestion after a quick check; `diff-query`'s `test-sig` checks a candidate on both builds at once. Read the open entries of the [pitfalls register](../pitfalls/README.md) first: they name the kinds of change earlier patches made (layouts, calling conventions, renumbered constants) and the IDs still waiting for a check.
2. For each ID still broken, read its description in [docs/reference/ids.md](../reference/ids.md) and its old value on the previous build.
3. On the previous build, find what anchors it: `xrefs <old exe> <old value>` (its callers, its vtable slot), `disasm --function` (the strings and calls in it). Run `strings <old exe> --json` and look for strings its function uses.
4. Find the same anchors on the new build: the same RTTI class and slot (`rtti`), the same string (`strings <new exe> "<a few words of it>"`, Korean included), the same caller (already matched by `suggest`).
5. Read the candidate with `disasm` and compare it with the description: the same registers, the same offsets, the same return. If the code is there but does something else, the ID **changed meaning**: add it to the build's `unavailable` map and request a new ID ([MAINTAINING.md](../maintainers/MAINTAINING.md#when-a-signature-fails)). A call that now goes to a small helper is not that on its own: when the helper restores its frame and ends in `jmp` to the old target, the target still sees the same return address, so a return-address ID keeps its meaning ([PF-076](../pitfalls/README.md#pf-076-a-call-through-a-tail-jump-helper-was-marked-changed-meaning)).
6. Write a signature as in [From a candidate to an ID](#from-a-candidate-to-an-id).
7. Sign off what you checked: add a sentence naming the new build to the description of every ID you repaired or checked, including flagged ones you found right and the audit's **Layout to re-read** list ([The value audit](../maintainers/MAINTAINING.md#the-value-audit)). When the same change shows in one ID of a family, check the family. Log what the patch changed in the pitfalls register ([Logging the patch](../maintainers/MAINTAINING.md#logging-the-patch-in-the-pitfalls-register)).

## Finding new IDs no mod uses yet

1. Run `discover <newest exe> -o discover.md --json discover.json` and read it. The tables are the places to start:
   - **Named condition functions.** About 420 UTF-16 descriptions name a condition the game's scripts test: `CheckBattle` (in combat), `IsInSafeZone`, `WantedLevel`, `IsLootable`, `CheckEquipType`. Each is a `pa::ConditionData_*` class whose vtable slot 21 (+0xA8) is `Evaluate(condition, context)`: it reads the actor at `context+0x828` and returns 0 when the condition holds, 1 when it doesn't and 2 when it can't tell. "Own calls" are the game functions only that condition calls, usually the game's own test (CheckBattle calls the actor's in-battle test). Rows marked "protected" jump into the protector's code; read those in a `.cddump`.
   - **Evaluate candidates without RTTI.** When class names are stripped, `discover` also looks for a unique pointer to a leaf getter returning the UTF-16 description. It checks for executable pointers, a unique next target and matching inherited slots 3–12 in the following table exactly 22 slots away. A 21-slot table ends at the getter and its next pointer can be another class's destructor ([PF-129](../pitfalls/README.md#pf-129-a-condition-description-can-end-a-table)). Check the boundary and the code on both builds. In JSON, `id` belongs to the text user, `evaluate` comes from RTTI, `evaluate_candidate` is an unconfirmed lead and `evaluate_id` names an existing ID at either entry. A matching address alone cannot establish the contract.
   - **Topics.** Type and member names the Korean messages mention, with how many of their functions have no ID. A field name such as `_maxSlot` leads to the loader that reads it, and so to its struct offset.
   - **Candidates.** Functions with no ID whose messages name a topic, best first.
2. Pick candidates a mod could use: a game rule (a cost, a limit, a timer), a state test (in combat, in a safe zone, riding), a manager singleton, a request to the server. Leave engine internals (rendering, Havok, sound) alone unless a mod asks.
3. Search for the system by name in both languages: `strings <exe> Stamina 스태미나`, then follow the functions with `xrefs` and `disasm`.
4. Check that it isn't already an ID: `strings` and `disasm` name every ID they meet, and [ids.md](../reference/ids.md) lists them all.
5. Write the contract and the signature as below. Group a family (all condition Evaluates of one area) in one pull request with a research map in `docs/research/`.

## Recording who found an ID

CDAL credits other mods plainly. CDAL never uses or includes a mod's code: for a mod it only checks whether the mod hooks a place in the game, or whether its published pattern points at an address, yes or no. That is what the shared hook manager and patch-day checks need (mods hooking the same function without overwriting each other, and knowing which mods a game update affects). When an address was checked that way, the mod is named. A credit says only that; it never says CDAL took a mod's work. [docs/reference/credits.md](../reference/credits.md) lists every mod and project with the IDs checked with it, `ids.md` shows **Found by** or **Checked with** on each row, and `ids.json` has the same as `credit`. `cdal gen` writes all three from `db/`, and the status site's **Research references** page shows the totals and each mod with its number of IDs.

Each active ID is one of these:

- **Found by CDAL**: `"found_by": "cdal"` on the symbol. Set it by hand, and only when the address and its contract came from the game's own code alone: its strings, RTTI, vtables, call graph and disassembly. The description and the pull request say what in the code proves it. External contributors who find an ID from the game's own code alone also set `"found_by": "cdal"`, crediting themselves (name or handle) in `signatures[].source` rather than a Nexus mod title (so `validate` does not flag the entry under [PF-047](../pitfalls/README.md#pf-047-credit-history-that-the-records-dont-say-in-a-readable-form) if that mod is later indexed in `db/compat/`).
- **Checked with other mods**, read from the records, with the mods named:
  - **pattern**: a mod's or project's published byte pattern, source or notes find the same address. CDAL reads the name from `Used by <mod>, <mod> (byte pattern ...)` in the description, a signature source `<mod> (byte pattern, cdal request on ...)`, a GitHub reference `owner/repo@commit` in a source, or a note such as `Outfit Loadouts (lucsOli, Nexus 3767) named the site`.
  - **hook location**: CDAL saw a mod hook there in game: `Used by <mod> (in-game hook seen ...)` or `(hooked in game ...)`, or a source ending `(from an in-game hook site)`.
  - **mod scan**: CDAL found it while scanning which addresses Nexus mods use (a source with `Nexus mods'`); the credit names the scanned mods whose patterns use it now.
  - A source note that mentions a mod without a name CDAL can read shows as "a mod named in the description".
- **Unlisted**: opted-out authors who asked not to be listed in CDAL, successors of earlier mod-checked IDs, or earlier CDAL research whose records don't name a source. They are not listed as found by CDAL alone.

The rules:

1. **Always name the mod** whose pattern, source, notes or hook location you checked an address with, in one of the forms above. Use the mod's Nexus title, or `owner/repo@commit` for published code. `validate` refuses `owner/repo (MIT)` without the commit, because the credit isn't read then.
2. **Keep the wording plain.** Say the address was checked with the mod's pattern or hook location. Don't write that a mod "led to" or "gave" an address.
3. **Set `found_by: "cdal"` only for the game's code alone.** Leave it out in every other case. Don't mark older research IDs `cdal` without checking where they came from. Read the commit that added the ID, not only its sources: an ID added for a mod's port or recipe usually had its site named by that mod. `validate` refuses `cdal` on a record that names a mod from `db/compat` or a credited GitHub project in any words (a mention that only points at another ID, "ID 3123 (a site Outfit Manager uses)", is fine), and on the successor of an ID a mod helped find ([PF-047](../pitfalls/README.md#pf-047-credit-history-that-the-records-dont-say-in-a-readable-form)).
4. **A repair keeps the credit.** When you repair an ID after a patch, CDAL's new signature says in its `source` that CDAL wrote it, and the ID keeps its credit. `validate` refuses `found_by: "cdal"` on an ID whose records name a mod.
5. **The maintainer's own mods are not listed** (`OWN_REPOS` and `OWN_MODS` in `python/cdal_tools/sourcedb.py`).
6. **Briefs for research agents say so too.** Tell each worker to cite only what it read in the game's code, and to report an address that already has an ID as that ID, never as a new one.

## Proving an ID from game code

Who found an ID is history; whether the game's code alone finds it again is what makes a patch quick to solve. So, apart from its credit, an ID can carry a `game_code` record that says how CDAL re-finds it from the game's own code:

```json
"game_code": {"signature": 1, "how": "the only function that uses the string \"CharacterInfo의 _uiIconPath를 읽어들이는데 실패했다.\"; its third call", "checked_builds": ["<build1>", "<build2>"], "agreed_runs": 2, "tools": ["rea", "cdal disasm"]}
```

- `signature`: the index (from 0) of the ID's signature that finds it from a game-code anchor: an RTTI class and slot, a string the code uses, or a unique instruction. Its `source` says CDAL wrote it from the game's code; `validate` refuses one whose source names a mod.
- `how`: what in the code proves the address (the string, the class and slot, the caller and argument), in one or two sentences, so the proof can be done again on a new build.
- `checked_builds`: the builds whose stored value that signature found. Each must have a value for the ID.
- `agreed_runs`: how many independent runs found the same address from the game's code alone. Research batches need 2.
- `tools`: the research tools the runs used, such as `ida`, `ghidra`, `x64dbg`, `rea` (the REA MCP), or `cdal disasm`. From ID 5712 on it is required as a non-empty list of the tools used (`validate` refuses a missing or empty list). Maintainer AI research batches still use the REA MCP and list `rea` ([PF-050](../pitfalls/README.md#pf-050-an-id-run-used-plain-ghidra-instead-of-the-rea-mcp)), while external contributors can list their own tooling.

The rules:

1. **Every new ID has one.** `validate` refuses an ID numbered from `GAME_CODE_REQUIRED_FROM` (in `python/cdal_tools/sourcedb.py`) without a `game_code` record, whoever asked for it. An ID from a mod's request gets its game-code signature before it is merged.
2. **The credit stays.** A `game_code` record never changes `found_by` or the mods an ID was checked with.
3. **Two runs for research.** In a batch, a worker gets the ID's name, kind and contract, without its values, signatures or any note about mods, and finds it in both builds' code. The ID's stored value is one run (it came from the earlier, separate finding), so a blind run that gives exactly the stored address on both builds, with a signature that resolves to it alone on both, makes two. Without a stored value, two blind runs must agree. When a blind run finds another address than the stored one, nothing is recorded: check both in a disassembler and fix whichever is wrong. When one of the two addresses is a single `jmp` to the other (`cdal_tools.disasm.entry_jump`), it is the same function and its entry stub: record the stored address, and say in `how` where the jump goes ([PF-045](../pitfalls/README.md#pf-045-blind-runs-that-land-next-to-the-stored-address)).

   **Anchor runs** are the exception for an ID whose name and contract say too little to search by ("a function with no other ID"). Two runs get its stored address on one build and the contract, and find the same code on the other build themselves, without that value. The record counts only when both find exactly the stored address there and at least one gives a signature that resolves to it alone on both builds; `how` starts with "Anchor run". It is weaker than a blind run: the address was given, and most such signatures are byte sequences, so one can stop matching at a patch. An ID whose blind runs found another address ([PF-048](../pitfalls/README.md#pf-048-a-blind-run-disagreed-with-29-stored-values)) and whose contract is too thin to tell the place from its neighbours gets no anchor record.

   A script counts as a blind run when it takes the anchor from the ID's name alone and reads the code, never the stored value. Its `how` starts with "Scripted blind run from the name alone". The record counts only when the script's answer is exactly the stored address on both builds. Three such rules are in use:
   - `X::ReadBinary` is the one function that loads X's own field-read failure messages (`X의 _<field>를 읽어들이는데 실패했다.` and the like). The new signature is `str` on one of those messages, loaded by a single `lea` at the same distance from the function start on both builds, with an `expect` on its first bytes. When the distance differs, the record points at an existing CDAL signature instead.
   - `ConditionData_X::Evaluate` and `ConditionData_X::Parse` are slots 21 (+0xA8) and 14 (+0x70) of the RTTI vtable `.?AVConditionData_X@pa@@`, and `AICondition_X::Evaluate` is slot 1 (+0x8) of `.?AVAICondition_X@pa@@`. The slot must not hold the base class's own function, which would be the same for every class.
   - `Class::SlotN` is slot N of the class's RTTI vtable.

   For RTTI rules the record's signature is that slot (`rtti .?AVClass@pa@@` with `ptr <slot>` and an `expect` on the first bytes). Whichever rule or run found the address, `game_code.signature` must be the signature its `how` describes, so patch day re-finds the ID by that anchor and not by another of its signatures.
4. **Patch day re-runs it.** `resolve` tries every signature and lists missed proofs as `game_code_broken` in `--json-summary`. Compare both images with the [value audit](../maintainers/MAINTAINING.md#the-value-audit). Check `lost_proof` and `lost_backup` first. A proof must work on every build in its `checked_builds`. Keep earlier evidence when adding a new route. Repair the signature in the same patch-day pull request, or record what still needs checking.

ids.md shows the record as **Game code** on each row, ids.json has it as `game_code`, and the status page's references page counts the IDs that have one.

## From a candidate to an ID

For a registration, follow its name to the constructor. Confirm the type through another member or a matching RTTI specialization on an earlier image. Two patterns can share the same wrong owner offset ([PF-141](../pitfalls/README.md#pf-141-neighboring-registrations-gave-the-wrong-class)).

For an offset, identify the field independently of its position. For a base-only store, [decode the instruction](../reference/FORMAT.md#store-displacement) and leave its ModR/M byte open. Wildcard the bytes extracted by `read` in the pattern and in every `expect` or `find_in_func` covering them. Check adjacent fields too ([PF-133](../pitfalls/README.md#pf-133-two-inventory-flags-resolved-to-neighboring-fields)).

1. **The contract.** What the address is (function start, an instruction inside one, a global, a vtable, an offset), which registers hold what at that point, what it returns, which builds you read it on. Say what is not established (threads, lifetime, safe to call). This becomes the description.
2. **The signature**, in order of preference:
   - An RTTI signature for a vtable slot: `{"pattern": "rtti .?AVConditionData_CheckBattle@pa@@", "ops": ["ptr 0xA8"]}`. Class names survive patches. Add `expect <bytes>` after `ptr` when the slot's code must keep its shape.
   - A string signature, when the code loads a string of its own (a failure message, a log line, its own name): `{"pattern": "str ItemInfo의 _itemType를 읽어들이는데 실패했다.", "ops": ["add -0x19", "expect 48 8D 56", "read u8 3"]}` reads the field read just before the message. Messages keep their text across patches, so this finds the same field even after the fields around it move ([FORMAT.md](../reference/FORMAT.md#string-signatures)). Always put an `expect` of the instruction between the `add` and the `read`: without it a moved instruction gives garbage instead of no match (PF-075 in the [pitfalls register](../pitfalls/README.md), which `python/tests/test_signature_guards.py` checks). Wildcard (`??`) or stop `expect` before the byte(s) `read` extracts so a shifted offset does not break the string signature and fall back to another struct's reader (PF-092).
   - Through an anchor: the RTTI slot or a unique instruction, then `add`, `expect` and `rip` to the call or global you want ([FORMAT.md](../reference/FORMAT.md#rtti-signatures)).
   - Through the function around it, so code that moves inside the function doesn't break it: `func_start` instead of `add -N` from a string's lea back to the function's start (`{"pattern": "str <message>", "ops": ["func_start"]}`), and `find_in_func <bytes>` instead of `add N; expect <bytes>` from a slot's or a call's function start (`["ptr 0x188", "find_in_func 66 89 7B 58 48 8B 5C 24 ?? 48 8B 03"]`), when those bytes are in the function once ([FORMAT.md](../reference/FORMAT.md#function-ops-func_start-find_in_func)). They need CDAL 0.8: keep a byte signature without them as well, which `validate` checks.
   - Reverse pointer lookup when RTTI type names are stripped: `find_ptr` (CDAL 0.9, [FORMAT.md](../reference/FORMAT.md#pointer-lookup-op-find_ptr)) locates the one 8-aligned pointer in data sections pointing to a unique slot function (e.g. a leaf `wstr` getter with `["find_ptr", "ptr 8", "expect E9"]` or a slot `str`/`pattern` with `["func_start", "find_ptr", "add -N"]`). For a vtable, confirm the start with an independent RTTI or direct RIP signature. Use `vtable-evidence` to check a proposed start, even for slot zero. Keep a fallback signature for older builds.
   - A byte pattern of 16 to 32 bytes with every rel32, absolute address and moving stack offset wildcarded.
3. **Both builds.** Get the next free number with `python -m cdal_tools next-id` (and check `db/ids.lock.json`), add the symbol to `db/symbols/<area>.json`, run `resolve <exe> --build <version>` for the newest build and the one before it, and check each value is the one you read. Then `lock`, `gen`, `validate --check-generated` and `cd python && python -m pytest`.
4. **In game.** Run `tools\id-check.ps1` (or let patch day run it). `tools\id-check.ps1` is a maintainer-side script in the work repository; external pull requests submit offline-checked IDs as `resolved` (noting in the description that they have not been hooked in game yet) and the maintainer runs the in-game hook check. A function or code ID must be hooked and must not crash; whether it ran depends on what the check did in game.
5. **Who found it.** Add `"found_by": "cdal"` only when the game's code alone gave it ([Recording who found an ID](#recording-who-found-an-id)). Add the `game_code` record either way ([Proving an ID from game code](#proving-an-id-from-game-code)); `validate` refuses a new ID without one.
6. **The pull request** lists, per ID, the evidence (the string, the class and slot, the instructions) and the builds it was read on. Report-only workers report findings; a maintainer or primary review session makes the `db/` change.
