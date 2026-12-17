# Reporting a problem with the report tool

Something went wrong in the game with CDAL installed? The **report tool** gathers everything we need to find the cause into one zip file and fills in most of the bug report for you. It takes about a minute.

## Before you start

- You need a GitHub account to file the report on [github.com/cdal-dev/CDAL](https://github.com/cdal-dev/CDAL), or you can report on [Discord](https://discord.gg/Ucyp39ayUX) instead (step 6 explains how).
- The game can be running or closed. If it crashed, just run the tool afterwards: there is no need to start the game again first.

## Steps

1. **Open the game's `bin64` folder.**
   In Steam, right-click **Crimson Desert** → **Manage** → **Browse local files**. A folder opens. Double-click **bin64**.

2. **Open the `CDAL` folder** inside `bin64`.
   (If there is no `CDAL` folder, or no `Collect report.cmd` in it, CDAL isn't installed. You can still run the tool: download `CDAL-Report-Tool-<version>.zip` from the [releases page](https://github.com/cdal-dev/CDAL/releases), unzip it anywhere, for example on your Desktop, and continue with step 3 in that folder.)

3. **Double-click `Collect report.cmd`.**
   A black window opens and shows each step as it works, for example `[1/7] Finding Crimson Desert`. Hashing the game and reading the mod files takes a few seconds each; the window shows plain lines of text, no progress bar. At step 4 it lists your mods and says how many of the other `.asi`/`.dll` files in `bin64` belong to the game or CDAL. At the end, **Things the tool noticed** lists anything that looks wrong, such as a hook CDAL refused, or a crash note with the hooks and patches it marks as suspects.
   - If Windows shows **"Windows protected your PC"**, click **More info**, then **Run anyway**. Windows shows this for any script downloaded from the internet.
   - If it shows **"Do you want to run this file?"**, click **Run**.
   - If it can't find the game by itself, a folder picker opens. Choose the **Crimson Desert** folder, the one that has `bin64` inside, and click **OK**.

4. **Answer the questions** in the window. There are at most four, and pressing **Enter** always picks the safe answer:
   - *"Which run is the report about?"* only appears when CDAL kept more than one game run. CDAL keeps your last few game runs in `CDAL\runs`, so a crash is still there after you started the game again. The window lists them, newest first, and marks the ones that went wrong (a crash, a freeze, or the game closing by itself) with `!`. Pressing Enter picks the newest one with a crash, a freeze or a CDAL note (else the newest that went wrong), which is usually the one you want. To pick another, type its number and press Enter.
   - *"Add the crash dumps to the report?"* only appears if the game crashed in the last 7 days. A crash dump shows exactly where the game crashed, which helps a lot with crashes. It is a snapshot of the game's memory, though, so it can contain things such as your character name or chat text. Type `y` and Enter to add them, or just press Enter to leave them out.
   - *"What went wrong?"* Type one or two sentences, for example `Game froze when I fast travelled on horseback`, and press Enter. You can also leave it empty and write it on the website.
   - *"Open the report form in your browser now?"* Press Enter.

5. **Send the report on GitHub.** Your browser opens the **Bug report** form with the game version, the CDAL version and your mod list already filled in, and a File Explorer window shows the new zip on your Desktop (`CDAL-report-<date>-<time>.zip`).
   1. Drag the zip from the Explorer window into the **Logs** box of the form.
   2. Check **What happened** and add anything that helps: what you did just before, whether it happens every time, and the time of a crash.
   3. Click **Create**.

6. **Reporting on Discord instead?** The tool also copies a short summary to your clipboard. In Discord, press **Ctrl+V** to paste it, attach the zip, and send.

When the window says **Done**, press Enter to close it. If it says **The report tool stopped**, take a screenshot of the window and send it to the CDAL maintainer.

## Reporting an issue with a specific BSX Lua API or event

If a specific BSX Lua function, event, payload struct, or type alias behaves unexpectedly (or returns a missing/wrong value) without needing a full crash zip first:

- Open the **Lua API** tab on the Hub and click **Report issue** on that function, event, class, or alias card, or go directly to [report-api.html](https://cdal-dev.github.io/status/report-api.html).
- You can open a pre-filled GitHub **Lua API / Event issue** form or copy a formatted summary for Discord; if the issue involves a crash or hook conflict, attach a zip from `Collect report.cmd` as well.

## What the zip contains

| File | What it is |
|---|---|
| `summary.md` | A one-page overview: versions, problems the tool noticed, your mods, recent crashes (including `crashpad_handler.exe` crashes caused by a mod missing a process check). `cdal.dll` and `BSX.asi` carry their version in the file itself, so the summary names it even without `CDAL\release.txt`, and flags mismatched releases or disabled note switches (`crash-notes.off`, `hang-notes.off`, `frame-signal.off`). When `CDAL\session.json` is missing, it checks `CDAL\hooks.log` for `cdal_init` errors or warns if no ASI loader is installed. For the chosen game run it lists the hook problems in three kinds: **missing IDs** (CDAL has no address for something a mod asked for on this game version), **refused hooks** (another mod already hooks that place, which it names, or the place can't be hooked) and **outside hooks** (another mod hooked the game without CDAL; Windows' own DLLs never count as mods). It also lists the features that were off, the CDAL notes of that run with their suspects and copyable crash `Signature:` line (for a hang note, the mods on the stuck thread), the code it ran and what changed since, and every run CDAL kept. (CDAL Studio's **Last game run** view reads the same local session, notes, off features, and logs inside Studio without creating a bundle.) |
| `run\<run>\...` | The chosen game run's own files, which everything `summary.md` says about the run comes from: its `session.json`, its notes, its part of `hooks.log`, its `bsx.log` (plus `bsx.old.log` and `loading-plugin.txt` if present), and for a run from `CDAL\runs` also `binaries.json` (the versions and hashes of the code it ran) and `run.json`. The run in progress, or the last one if you haven't started the game since, is called `current`. |
| `diagnostics.json` | The same in detail, for the developers. |
| `bin64-files.csv` | Every `.asi` and `.dll` file in `bin64` with its size, date, version, signature and SHA-256 hash, so we can tell exactly which build of each mod you have. |
| `bin64\...` | Copies of the text files in `bin64` and its subfolders: logs and settings of CDAL (`CDAL\cdal-report.json`, and when the report is about the `current` run also `CDAL\hooks.log`, the notes `CDAL\crash-*.txt`, `hang-*.txt` and `exit-*.txt` and `CDAL\session.json` and `session-prev.json`), BSX (`BSX\bsx.ini`, and `BSX\bsx.log`, `BSX\bsx.old.log` and `BSX\loading-plugin.txt` with the `current` run) and your mods (`.log`, `.ini`, `.json`, `.txt` and similar). For mods that write a new log every run, the 8 newest. Not `CDAL\runs`, of which only the chosen run goes into `run\`, and not `CDAL\backup`, where the updater keeps the CDAL release you had before: the summary lists it as a backup, not as mods. |
| `game-logs\...` | The game's own logs from its 3 most recent starts (`Launcher_<date>.log` in `%LOCALAPPDATA%\Pearl Abyss\log`): game version, graphics driver, loading progress. |
| `crash-dumps\...` | Only if you said yes: the game's crash dumps (`.dmp` files) from the last 7 days, from Windows' `CrashDumps` folder and the game's crash reporter folder `%LOCALAPPDATA%\Pearl Abyss\DumpCache`. |

It also reads, without copying any files:

- the game's version and fingerprint from `CrimsonDesert.exe`, and the Steam build number;
- the names of the folders in the game folder and the size and date of `meta\0.papgt`, which show whether a mod manager such as DMM has mods mounted;
- crash and freeze entries for `CrimsonDesert.exe` and the game's `crashpad_handler.exe` from the last 14 days in the Windows event log;
- your Windows version, CPU, graphics card and driver, and amount of memory.

## What it never does

- It never copies saves, game archives or other game data. Outside the game folder it reads the game's log folder, the crash dump folders and the Windows event log. It also reads Steam registry and library settings and account-directory names to find the game and redact account IDs; it does not copy those account directories.
- It sends nothing anywhere. The zip stays on your Desktop until you attach it yourself.
- Before anything is written to the zip, your Windows user name, PC name, Steam account ids and e-mail addresses are replaced with placeholders such as `<user>`, `<pc>` and `<steamid>`, and the game folder's location becomes `<game>`. (A PC name that is an ordinary word, such as HOME, is only replaced in network paths, so a mod setting like "Home key" stays readable.) Passwords, tokens and keys are replaced with `<secret>` too, including in other mods' settings files: any value after a setting whose name says password, secret, token, API key, access key, cookie, credential, private key or webhook, and anything shaped like a GitHub, Discord webhook, OpenAI, Slack or AWS key or a `Bearer` header. Still look through the zip before you share it if a mod of yours keeps a password under another name. Crash dumps can't be cleaned this way, which is why they are only added when you agree.

You can open the zip and read every file before you send it.

## For advanced users

The tool is a PowerShell script, `cdal-diagnostics.ps1`, next to `Collect report.cmd`. You can run it from a PowerShell window with these options:

| Option | What it does |
|---|---|
| `-GameDir "<folder>"` | Use this game folder instead of finding it. |
| `-OutDir "<folder>"` | Save the zip there instead of on the Desktop. |
| `-Run <run>` | Make the report about that game run: a folder name in `CDAL\runs` such as `20261117-140309-4242`, or `current`. Without it the tool picks the newest run with a crash, a hang or a note, else the newest that went wrong (and asks, unless `-NoPrompt`). |
| `-IncludeDumps` / `-NoDumps` | Add the crash dumps without asking, or never add them. |
| `-NoPrompt` | Ask nothing (no description, no crash dumps unless `-IncludeDumps`), and leave the clipboard alone. |
| `-NoBrowser` | Don't open the form or Explorer. |

For example: `powershell -ExecutionPolicy Bypass -File .\cdal-diagnostics.ps1 -NoPrompt -NoBrowser`.
