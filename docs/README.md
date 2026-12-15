# CDAL documentation

Start with the folder for what you want to do. Every guide is linked from this page.

| Folder | For | What is in it |
|---|---|---|
| [guides/](#players) | Players and mod authors | Installing, updating, reporting a problem, porting and publishing a mod |
| [reference/](#reference) | Anyone looking something up | Every ID, every enrolled mod, ID credits, file formats |
| [research/](#research-maps) | Mod authors working on a game system | Offline maps of game systems: which IDs belong together and what each one proves |
| [agents/](#ai-coding-agents) | AI coding agents | Porting recipes, the API reference and maintainer notes |
| [maintainers/](#maintainers) | The CDAL maintainer | Patch day, the status site, translations, Ghidra, and the two repositories |
| [pitfalls/](pitfalls/README.md) | Everyone handling a report or a game patch | Every problem found so far: what broke, why, the fix or workaround, and what is still open |
| [brand/](brand/README.md) | Anyone making CDAL visuals | Logos, icons, colours |

**In other languages** (translated automatically; English is the reference, [TRANSLATING.md](maintainers/TRANSLATING.md)): Français: [démarrage rapide pour les joueurs](guides/fr/QUICKSTART.md), [mises à jour du jeu](guides/fr/GAME_UPDATES.md), [porter un mod](guides/fr/PORTING_GUIDE.md), [inscrire un mod](guides/fr/ENROLL.md), [CDAL Studio : porter ou commencer un mod dans une seule fenêtre](guides/fr/STUDIO.md). Deutsch: [Schnellstart für Spieler](guides/de/QUICKSTART.md), [Spielupdates](guides/de/GAME_UPDATES.md), [eine Mod portieren](guides/de/PORTING_GUIDE.md), [eine Mod anmelden](guides/de/ENROLL.md), [CDAL Studio: einen Mod in einem Fenster portieren oder neu beginnen](guides/de/STUDIO.md). Español: [inicio rápido para jugadores](guides/es/QUICKSTART.md), [actualizaciones del juego](guides/es/GAME_UPDATES.md), [portar un mod](guides/es/PORTING_GUIDE.md), [inscribir un mod](guides/es/ENROLL.md), [CDAL Studio: porta o empieza un mod en una sola ventana](guides/es/STUDIO.md). 简体中文：[玩家快速入门](guides/zh-CN/QUICKSTART.md)、[游戏更新](guides/zh-CN/GAME_UPDATES.md)、[移植模组](guides/zh-CN/PORTING_GUIDE.md)、[登记模组](guides/zh-CN/ENROLL.md)、[CDAL Studio：在一个窗口里移植或新建模组](guides/zh-CN/STUDIO.md)。 日本語：[プレイヤー向けクイックスタート](guides/ja/QUICKSTART.md)、[ゲームのアップデート](guides/ja/GAME_UPDATES.md)、[MOD を移植する](guides/ja/PORTING_GUIDE.md)、[MOD を登録する](guides/ja/ENROLL.md)、[CDAL Studio：1 つのウィンドウで MOD を移植・作成する](guides/ja/STUDIO.md)。 한국어: [플레이어용 빠른 시작](guides/ko/QUICKSTART.md), [게임 업데이트](guides/ko/GAME_UPDATES.md), [모드 포팅하기](guides/ko/PORTING_GUIDE.md), [모드 등록하기](guides/ko/ENROLL.md), [CDAL Studio: 창 하나에서 모드 포팅하거나 시작하기](guides/ko/STUDIO.md).

## Players

1. [Install CDAL](guides/QUICKSTART.md#players): unzip it into the game's `bin64` folder.
2. [What happens when the game updates](guides/GAME_UPDATES.md): run `Update CDAL.cmd`.
3. [Report a problem](guides/REPORTING.md): `Collect report.cmd` gathers the logs and fills in the bug report.

## Mod authors

1. [Moving your .asi mod onto CDAL, step by step](guides/PORTING_GUIDE.md): port one mod with CDAL Studio, your AI coding agent or by hand, then test, publish and enroll it. Start here.
2. [Quickstart for plugin authors](guides/QUICKSTART.md#plugin-authors): write, build and test a first plugin.
3. [Using CDAL in a plugin](guides/MOD_AUTHORS.md): the rules every mod follows, hooking, what to ship, your Nexus page.
4. [CDAL Studio](guides/STUDIO.md): the desktop app that ports or starts a mod for you.
5. [Request IDs](guides/REQUEST_IDS.md): ask for addresses CDAL doesn't have yet.
6. [Site packs](guides/PACKS.md): keep addresses only your mod uses working after game updates.
7. [Enroll your mod](guides/ENROLL.md): show its status after every game patch.
8. [After a game update](guides/GAME_UPDATES.md#for-mod-authors): usually nothing to do.
9. [Interoperability and load order](guides/INTEROP.md): Lua exports, shared hook overrides, BSX services, and `.asi` hook chains.
10. [Integrating with BSX and BSX Lua](guides/BSX_INTEGRATION.md): choosing a mod layer, consuming or exposing BSX C ABI services, Lua interop, boundaries, and shipping.

BSX plugins and Lua scripts have their own guides: [BSX](../bsx/README.md), [your first BSX plugin](../bsx/FIRST_PLUGIN.md), [BSX Lua](../bsx/lua/README.md), [API 10 abilities](guides/BSX_ABILITIES.md) and [your first Lua mod](../bsx/lua/FIRST_MOD.md).

## AI coding agents

Point the agent at [AGENTS.md](../AGENTS.md). It reads, in order:

- [agents/PORTING.md](agents/PORTING.md): the porting procedure and a recipe for every kind of hook, patch and address.
- [agents/API.md](agents/API.md): every function, with its signature and failure behaviour.
- [agents/ID_FINDING.md](agents/ID_FINDING.md): finding IDs from the game's code alone, after a patch or for something no mod uses yet, with Korean string search in every encoding.
- [pitfalls/README.md](pitfalls/README.md): what has gone wrong before (addresses right with layouts moved, wrong matches, clashes), and how each was fixed. Agents working on CDAL add to it.
- [reference/ids.md](reference/ids.md): every ID.

[llms.txt](../llms.txt) lists every guide for agents that read that file first.

## Reference

These files are generated by `cdal gen`; never edit them by hand.

- [reference/ids.md](reference/ids.md): every ID, what it is and whether it has a value on each game build. The same data for scripts is [reference/ids.json](reference/ids.json).
- [reference/credits.md](reference/credits.md): who found each ID: CDAL from the game's own code, or checked with other mods' published patterns or hook locations, with every mod and project credited.
- [reference/mods.md](reference/mods.md): every enrolled mod and whether it keeps working on each build ([reference/mods.json](reference/mods.json) for scripts and the Discord bot).

Written by hand:

- [reference/FORMAT.md](reference/FORMAT.md): the database, `.cdal` and site-pack file formats.
- [reference/ENROLLMENT.md](reference/ENROLLMENT.md): the enrollment file's fields, writing it with Python, and enrolling a BSX Lua script.

## Research maps

Some areas of the game are mapped as a whole: which IDs belong together, how the native code calls them, and what each one does and does not prove. Each map was checked offline, and says on which builds. A map gives mods the addresses and their contracts; it does not mean BSX or BSX Lua has a helper for that area. Read the map before you use its IDs.

| Area | Map |
|---|---|
| Actors: the actor list, lookups, positions, factions | [research/ACTORS.md](research/ACTORS.md) |
| Items and equipment: equip requests, slots, item rows | [research/ITEMS_EQUIPMENT.md](research/ITEMS_EQUIPMENT.md) |
| Inventory definitions, bucket writes and dye | [research/INVENTORY_DYE.md](research/INVENTORY_DYE.md) |
| Item stack limits | [research/STACK_LIMITS.md](research/STACK_LIMITS.md) |
| Saves: writing, deleting and slot identity | [research/SAVES.md](research/SAVES.md) |
| World state: time, weather, pause and cutscenes | [research/WORLD_STATE.md](research/WORLD_STATE.md) |
| Time of day and calendar | [research/TIME_FLOW.md](research/TIME_FLOW.md) |
| Sleep restrictions | [research/SLEEP.md](research/SLEEP.md) |
| Client requests to the server (equip, use item, stats) | [research/REQUEST_PIPELINE.md](research/REQUEST_PIPELINE.md) |
| Stats: definitions, maximums, regeneration | [research/STAT_SYSTEM.md](research/STAT_SYSTEM.md) |
| Stamina costs and regeneration | [research/STAMINA.md](research/STAMINA.md) |
| Combat: hits, HP, death, revive, perfect guard | [research/COMBAT_MAPPING.md](research/COMBAT_MAPPING.md) |
| Damage numbers and target health | [research/DAMAGE_HEALTH.md](research/DAMAGE_HEALTH.md) |
| Keyboard, mouse and controller input | [research/INPUT_SYSTEM.md](research/INPUT_SYSTEM.md) |
| Interaction hold times | [research/INTERACTION.md](research/INTERACTION.md) |
| Looting and gathering | [research/LOOTING.md](research/LOOTING.md) |
| On-foot movement | [research/MOVEMENT_SCALE.md](research/MOVEMENT_SCALE.md) |
| Fast travel and teleport destinations | [research/TRAVEL.md](research/TRAVEL.md) |
| Camera zoom and free camera | [research/CAMERA.md](research/CAMERA.md) |
| Menu pause | [research/MENU_PAUSE.md](research/MENU_PAUSE.md) |
| Storage UI | [research/STORAGE_UI.md](research/STORAGE_UI.md) |
| Royal supply orders, deliveries and the trade exchange | [research/ROYAL_SUPPLY.md](research/ROYAL_SUPPLY.md) |
| Helmet and gear visibility | [research/APPEARANCE.md](research/APPEARANCE.md) |
| Character customization (barber) and appearance data | [research/CHARACTER_APPEARANCE.md](research/CHARACTER_APPEARANCE.md) |
| Theft, bounty and detection | [research/THEFT_DETECTION.md](research/THEFT_DETECTION.md) |
| Pets, mounts and trust | [research/PETS_MOUNTS.md](research/PETS_MOUNTS.md) |
| Skills and progression | [research/SKILL_PROGRESSION.md](research/SKILL_PROGRESSION.md) |
| Actor lifecycle, quests, transfers, knowledge, resources and audio | [research/SYSTEM_DEPTH.md](research/SYSTEM_DEPTH.md) |
| Condition functions: the game's named tests (in battle, in a safe zone) | [research/CONDITIONS.md](research/CONDITIONS.md) |
| Game rules and state tests: bounty, companions, mounts, inventory, autosave, stores, weather, drops, stats, gimmick events, quests, factions, crafting, fishing, equipment, AI, combat, camera, NPC schedules, minigames, regions | [research/GAME_RULES.md](research/GAME_RULES.md) |
| Addresses published mods use (port readiness) | [research/PORT_READINESS.md](research/PORT_READINESS.md) |
| Function prototypes reviewed from Nexus mods | [research/PROTOTYPE_REVIEW.md](research/PROTOTYPE_REVIEW.md) |
| Trinity equipment and friendship patterns | [research/TRINITY_PATTERN_REVIEW.md](research/TRINITY_PATTERN_REVIEW.md) |
| BSX gate contracts and older-build repairs, build by build | [research/BUILD_EVIDENCE.md](research/BUILD_EVIDENCE.md) |

Call research for features the top mods still need, none of it callable from Lua yet:

| Area | Research |
|---|---|
| Travel, catch release and routes | [research/calls/travel.md](research/calls/travel.md), with its [witness index](research/calls/travel-witnesses.md) |
| UI, menu time and startup movies | [research/calls/ui.md](research/calls/ui.md) |
| Counters, transitions and the calendar | [research/calls/time.md](research/calls/time.md), with its [call-site inventory](research/calls/time-sites.md) |
| Appearance and outfits | [research/calls/appearance.md](research/calls/appearance.md) |
| Audio and combat | [research/calls/audio-combat.md](research/calls/audio-combat.md) |

The `.tsv` files in [research/witnesses/](research/witnesses/) hold the instruction bytes behind the camera, combat, damage and pet maps; each map links its own.

## Maintainers

- [maintainers/MAINTAINING.md](maintainers/MAINTAINING.md): patch day, adding and fixing IDs, releases, CI and the workflows.
- [maintainers/CONTRACT_ADAPTERS.md](maintainers/CONTRACT_ADAPTERS.md): design for contract adapters that keep mods working when a game patch changes a function's arguments or register shape.
- [pitfalls/README.md](pitfalls/README.md): the pitfalls register. Read it when a report or a game patch comes in, and add to it every time.
- [maintainers/STATUS_SITE.md](maintainers/STATUS_SITE.md): build the static mod status page and set up its separate public Pages repository.
- [maintainers/TRANSLATING.md](maintainers/TRANSLATING.md): the languages, the catalogs, the stale-translation check and the glossary.
- [maintainers/GHIDRA.md](maintainers/GHIDRA.md): Ghidra and REA in WSL: one analysed project per game build, decompiled C and references for research agents, and Version Tracking after a patch.
- [agents/MAINTAINER_NOTES.md](agents/MAINTAINER_NOTES.md): the contracts each BSX, Lua and overlay area must keep.
- [CONTRIBUTING.md](../CONTRIBUTING.md): sending a change from a fork.

## Project

- [SECURITY.md](../SECURITY.md): vulnerability reporting and SHA-256 download verification.
- [ROADMAP.md](../ROADMAP.md): what each release brought and what comes next.
- [CHANGELOG.md](../CHANGELOG.md): every change, release by release.
