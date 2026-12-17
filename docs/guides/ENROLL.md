# Enrolling a mod: its status after every game patch

Enrolling tells CDAL which IDs each feature of your mod needs. After every game patch, CDAL then works out whether your mod keeps working, loses some features or breaks, and shows it in #mod-status on the CDAL Discord server, on [CDAL & BSX Hub](https://cdal-dev.github.io/status/) and in [mods.md](../reference/mods.md). Enrolling doesn't change how your mod runs, and after a game update a mod on CDAL needs nothing from you ([GAME_UPDATES.md](GAME_UPDATES.md)).

## Enroll your mod

1. Open your port in CDAL Studio and click **Enroll**. Studio reads each `require()` call in your source as one feature.
2. Check the mod name and your name as players know them. Give each feature a name players know ("Half damage", not `InstallHalfDamage`), and tick **Core** for a feature without which the mod is pointless.
3. Click **Copy the enrollment code and open Discord**. In #mod-status, click **Enroll my mod**, paste the code, and send. No GitHub account, Python or user ID needed: the bot fills in your Discord ID if you want a message when your mod's status changes.

Staff pass it on, and you hear back when your mod is added. Studio's **use the GitHub form** link is the other way.

**Without Studio**, run this from the SDK's folder and paste what it prints into the same Discord form:

```
tools\cdal-studio.exe enroll <your mod's source> --name "My Mod" --author myname --code
```

Enroll again when a feature starts using other IDs. Every field of the file, the Python command, BSX Lua scripts and the optional Discord mention are in [the enrollment reference](../reference/ENROLLMENT.md).

## What the status means

| | Status | Means |
|---|---|---|
| ✅ | keeps working | Every feature is on. |
| ⚠️ | partly | Some features are off. The rest of the mod works. |
| ❌ | broken | A **core** feature is off, or more than half of the features are. |
| ⏳ | awaiting BSX check | BSX plugin or Lua script whose CDAL IDs resolved, waiting for an in-game `bsx_checked` sign-off on that build. |
| ❔ | no result | CDAL has no data for that game build yet. |

The status counts only CDAL IDs, from CDAL's own check of the game. Addresses in your own [site pack](PACKS.md), changed game data files and struct layouts are yours to check after a patch.
