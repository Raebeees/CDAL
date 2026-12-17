# Requesting IDs for your mod, step by step

This guide is for authors of ASI mods. It shows how to find every game address your mod uses and ask for CDAL IDs for the ones CDAL doesn't have yet. One command does almost all of it.

**What's an ID?** CDAL gives every place in the game's code or data that mods use a permanent number, its ID. Your mod asks CDAL for "ID 10" instead of keeping its own address or byte pattern. When the game patches, CDAL is updated once and every mod that uses ID 10 keeps working.

**What the tool does.** It looks at your mod in two ways:

- **Your mod's file.** Its byte patterns are found in the game: as text (`48 8B 05 ?? ??`, or `488B05????` without spaces), backslash-x escapes, or a byte array with a mask (text or numbers).
- **Your mod in the game.** It starts the game with your mod and a small recording mod, `CDAL.Collector.asi`. Every few seconds the collector compares the game's code in memory with `CrimsonDesert.exe` on disk. Everywhere your mod hooked or patched the game shows up as a difference, and the collector follows the hook's jump to find which mod placed it. It also compares the game's vtables and tables of callbacks: a mod that hooks a virtual function by swapping the pointer in its class's vtable, instead of changing code, shows up as a slot that pointed into the game on disk and now points into your mod. The request then names the class and the slot, and proposes the class's vtable plus the slot as the signature. It only reads; it changes nothing. The game's copy protection also rewrites some of its own code while it runs. The request leaves those changes out: a change no mod claims, in the protector's section (the code section that is also writable) and outside every game function, is the protector's.

Then it checks each address against CDAL (a pattern whose matches all load one address counts). It names the ID CDAL has; for new ones it tries to write a byte pattern that matches exactly once, and fills in the request. A `NEW` line marked `(no signature)` still needs a maintainer to write one.

**What it sends.** Nothing, until you look at the issue and submit it yourself. The issue holds addresses, short byte patterns and your mod's file names. Never game files, saves, or anything else from your PC.

## What you need

- Crimson Desert from Steam, with Ultimate ASI Loader in `bin64` (the `winmm.dll` most ASI mods ask for).
- Your mod's `.asi` or `.dll` file.
- [Python](https://www.python.org/downloads/) 3.10 or newer. When you install it, tick **Add python.exe to PATH**.
- The CDAL SDK: `CDAL-SDK-<version>.zip` from the [releases](https://github.com/cdal-dev/CDAL/releases). It has the tool in `tools\` and its Python part in `python\`.
- A GitHub account to file the issue on [github.com/cdal-dev/CDAL](https://github.com/cdal-dev/CDAL) ([CONTRIBUTING.md](../../CONTRIBUTING.md)).
- Optional: the [GitHub CLI](https://cli.github.com/) (`gh`), logged in with `gh auth login`. With it, the tool files the request for you. Without it, your browser opens the request form already filled in.

## Steps

1. **Unzip the SDK** anywhere, for example to `C:\CDAL-SDK`.
2. **Install your mod** into `bin64` as players do, if it isn't there already. (Or skip this and pass its path in step 4.)
3. **Open PowerShell** in the SDK folder: in File Explorer, open `C:\CDAL-SDK\tools`, click the address bar, type `powershell` and press Enter.
4. **Run the tool:**

   ```powershell
   powershell -ExecutionPolicy Bypass -File .\request-ids.ps1
   ```

   (`-ExecutionPolicy Bypass` lets Windows run a script you downloaded, for this one command only.)

5. **Answer its questions.** It lists the `.asi` and `.dll` files in `bin64`. Type the number of your mod's file (several numbers if your mod has several files), then your mod's name and, if you like, your name for the credit.
6. **Play when it says so.** The tool sets your other `.asi` mods aside, adds the collector and starts the game through Steam. A mod passed from another folder comes with its settings and data files named like it (`MyMod.ini`, `MyMod_names.tsv`, `MyMod.config.json`). When your mod comes from another folder and a file of the same name is already in `bin64` (an installed copy of it, or a game DLL it replaces), that file is set aside too. Everything set aside is put back when the game closes, or on the next run if interrupted (kept if moved outside `bin64`). Then:
   1. Load a save and get into the world.
   2. Use every feature of your mod at least once. Some mods place a hook only the first time a feature is used, so this is how the tool sees them all. The window shows how many places it has found so far.
   3. Close the game the normal way, or press Enter in the PowerShell window. After Enter the tool asks the game to close and says whether it did; a game that hasn't closed after 30 s is stopped.

   Afterwards it puts your other mods back, removes the collector, and moves any new folders your mod created in `bin64` into the output folder (`bin64-created\`), even if something went wrong (if the PC crashed, the next run puts set-aside files back first).
7. **Read the result.** It prints one line per address: `have` with the ID that covers it, or `NEW` for one CDAL doesn't have yet.
8. **Describe the new addresses.** For each `NEW` line it asks what the game does there and what your mod does with it, in a few words, for example "applies fall damage; I scale it". Press Enter to skip one.
9. **File the request.**
   - With `gh`: answer `Y` and it files the issue, then prints its link.
   - Without `gh`: your browser opens the **Request an ID** form with everything filled in except the last box. Click into **Output of the ID request tool**, press **Ctrl+V** (the tool put it on your clipboard), check the text, and press **Submit new issue**.

That's all. A maintainer adds the IDs, usually without needing to ask you anything, and they reach players in the next data release. Once your IDs are in, switch your mod to them as shown in [MOD_AUTHORS.md](MOD_AUTHORS.md).

Your mod is credited for them: [credits.md](../reference/credits.md) lists every mod and project an ID was checked with (its pattern or hook location), with the IDs, and each of those IDs in [ids.md](../reference/ids.md) says **Checked with** and your mod's name.

Everything the tool wrote stays in `Documents\CDAL requests\<your mod>-<date>\`: `request.md` (the readable result), `request.json` (the same for the maintainers' tools), and the collector's recording.

## Options

Add these to the command in step 4.

| Option | What it does |
|---|---|
| `-Mod MyMod.asi` | Your mod's file, by name in `bin64` or by path anywhere. For several files, separate them with commas: `-Mod MyMod.asi,MyModHelper.dll`. For a long list, put one file per line in a text file and pass `-Mod "@list.txt"`. Skips the question in step 5. A Cheat Engine table (`.ct`) works too, with `-NoGame`: its `aobscan` patterns are read. |
| `-Name "My Mod"` | Your mod's name. |
| `-NoGame` | Don't start the game: use only the patterns written in your mod's file. Quick, but misses everything your mod finds without a text pattern. |
| `-KeepOtherMods` | Leave your other `.asi` mods in place during the run. The tool still tells your mod's hooks from theirs. |
| `-Minutes 5` | Close the game after five minutes instead of waiting for you. |
| `-Collect <file>` | Use a recording from an earlier run (`hooks-*.json`) instead of starting the game again. |
| `-GameDir <folder>` | The game folder, if the tool can't find it through Steam. |
| `-NoIssue` | Stop after writing the files. Send `request.md` to the CDAL maintainers yourself. |

## When something goes wrong

- **"Python 3.10 or newer is needed."** Install Python as above, close PowerShell, open a new window and run the tool again.
- **"No ASI loader in bin64."** Install Ultimate ASI Loader (`winmm.dll`) into `bin64`, or use `-NoGame`.
- **"CDAL doesn't know this game version yet."** The game patched and CDAL's database hasn't caught up. The tool still works: the addresses are for your exact game version, and the maintainers handle the rest.
- **It found nothing from your mod.** Your mod may place its hooks only when a feature is used, so play longer in step 6. If your mod finds addresses another way (fixed addresses, or patterns it builds while running), the file scan can't read them, but the in-game recording still sees every hook and patch.
- **GitHub shows a 404 or rate-limit error.** Check your internet connection or try again later, or send `request.md` from the output folder to the CDAL maintainers.
- **Anything else.** Open the collector's log, `bin64\CDAL\collect\collect.log`, and include it when you ask for help.

## Without the script

The script runs these, which you can also run by hand from the SDK's `python` folder:

```powershell
python -m pip install capstone                     # optional: writes byte patterns from disassembly
# Copy tools\CDAL.Collector.asi into bin64, play, close the game, then delete it again.
python -m cdal_tools request --image "<game>\bin64\CrimsonDesert.exe" --mod "<game>\bin64\MyMod.asi" `
    --collect "<game>\bin64\CDAL\collect\hooks-<date>-<time>.json" --name "My Mod" -o my-request
```

`my-request\issue.md` is the issue text, and `issue-fields.json` the values for the form's boxes.

## For maintainers: accepting a request

The issue's last section holds `request.json` in a collapsed block. Save it to a file, then from the repository:

```powershell
python -m cdal_tools request-import request.json --name 0x2C7DC00=Appearance::Something --into requests.json
```

It adds each new entry to `db/symbols/<file>` with the next free IDs, adds their addresses to an existing build file when the request names that build, updates `ids.lock.json` and the headers, and validates. If the request names a build the database has, but was made on an exe with another PE timestamp or size, it stops before writing anything: the addresses would be filed under the wrong build. Give every entry a real name with `--name RVA=Class::member` (or rename the `Unnamed::` ones by hand afterwards, then run `cdal gen`), move them into the right `db/symbols` file, check the descriptions, and open a pull request as usual. Names are permanent once released.

A request made on an executable CDAL does not know has `"build": null`. Importing it adds the symbols but does not create a build file. Add or resolve that game build separately, then check the new IDs on it.
