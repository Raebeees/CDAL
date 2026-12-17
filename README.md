# CDAL: Crimson Desert Address Library

CDAL gives Crimson Desert mods a permanent number, an **ID**, for every place in `CrimsonDesert.exe` they need: functions, hook sites, globals, vtables and struct offsets. A mod asks for `WorldSystem::sInstance` and gets the right address for whatever game build is running, so mods keep working across game updates from one shared database update. On top of CDAL sit **BSX**, a plugin loader with game events, and **BSX Lua**, which runs Lua scripts as mods.

> **Status: 0.9.2 is the current release (CDAL 0.9.2 & CDAL Studio 0.9.2 Public Beta, BSX & BSX Lua 0.7.2 Public Alpha, Experimental default-off BSX Overlay).** Browse the [CDAL & BSX Hub](https://cdal-dev.github.io/status/) for guides, Lua API docs, examples, game builds and enrolled mods, or join the [CDAL Discord](https://discord.gg/Ucyp39ayUX).
>
> **Development: CDAL 0.9.2 and BSX 0.7.2 on `main`.** Release history is in [CHANGELOG.md](CHANGELOG.md).

Browse the [docs index](docs/README.md), browse every ID in [docs/reference/ids.md](docs/reference/ids.md), or point an AI coding agent at [AGENTS.md](AGENTS.md).

## What is in this repository

| Piece | What it is | State |
|---|---|---|
| **CDAL** | Address library: header-only C++17 API, C ABI, and `cdal.dll` shared runtime (`db/` database + signature fallback). | Public Beta (0.9.2) |
| **Hook manager** | Part of `cdal.dll`. Function hooks stack in priority chains; mid hooks and byte patches report conflicts ([interop](docs/guides/INTEROP.md)). | Public Beta (hooks API 2) |
| **Database** | `db/`: IDs, signatures and per-build values ([builds list](docs/reference/ids.md#builds)). | Updated after each game patch |
| **Tools** | `cdal_tools` (Python) and `tools/` scripts for patch day, ID requests, site packs, bug reports and updates ([reference](docs/maintainers/MAINTAINING.md#command-and-script-reference)). | Released |
| **[BSX](bsx/README.md)** | BlackSpace Extender (`BSX.asi`): loads `BSX/plugins/*.dll`, checks required IDs first and delivers game events. | Public Alpha (0.7.2, plugin API 3) |
| **[BSX Lua](bsx/lua/README.md)** | BSX plugin (`BSX.Lua.dll`) running sandboxed Lua scripts, zero-code `tweaks.json` v6 packs and Visual Flow mods (`game.vfx` v2 is Experimental Test). | Public Alpha (0.7.2, Lua API 1-9). [API 10 development guide](docs/guides/BSX_ABILITIES.md) |
| **[BSX Overlay](bsx/overlay/README.md)** | Optional in-game F10 status window, Lua console and 2D/3D draw layer. Shipped in the BSX zip, off by default. | Experimental, off by default |
| **[CDAL Studio](docs/guides/STUDIO.md)** | Desktop app and `cdal-studio` CLI. Players install, update and check CDAL and BSX; authors port `.asi` mods, build BSX/Lua/Visual Flow mods, inspect live tables or enroll mods. | Public Beta (0.9.2) |

## Guides

### For players

Install CDAL once next to `CrimsonDesert.exe`, run `CDAL\Update CDAL.cmd` (or `CDAL\Keep CDAL updated.cmd`) after game patches, and use `CDAL\Collect report.cmd` if something breaks:

- [Install CDAL (Quickstart)](docs/guides/QUICKSTART.md#players)
- [After a game update](docs/guides/GAME_UPDATES.md)
- [Report a problem](docs/guides/REPORTING.md)

### For mod authors and agents

- **Porting & plugins:** [Porting guide](docs/guides/PORTING_GUIDE.md) | [Quickstart for plugin authors](docs/guides/QUICKSTART.md#plugin-authors) | [Mod authors guide](docs/guides/MOD_AUTHORS.md) | [CDAL Studio](docs/guides/STUDIO.md) | [examples/hello_cdal](examples/hello_cdal/hello_cdal.cpp) | [examples/shared_hooks](examples/shared_hooks/shared_hooks.cpp)
- **Interoperability, requests, packs & status:** [Interoperability](docs/guides/INTEROP.md) | [Request IDs](docs/guides/REQUEST_IDS.md) | [Site packs](docs/guides/PACKS.md) | [Enroll your mod](docs/guides/ENROLL.md) | [Enrolled mods](docs/reference/mods.md)
- **BSX & BSX Lua:** [BSX](bsx/README.md) ([integration](docs/guides/BSX_INTEGRATION.md), [first plugin](bsx/FIRST_PLUGIN.md), [hello_bsx.c](bsx/examples/hello_bsx.c)) | [BSX Lua](bsx/lua/README.md) ([first Lua mod](bsx/lua/FIRST_MOD.md), [examples](bsx/lua/examples)) | [BSX Overlay](bsx/overlay/README.md)
- **Reference & AI agents:** [AGENTS.md](AGENTS.md) | [ID catalog](docs/reference/ids.md) | [Research maps](docs/README.md#research-maps) | [ID finding](docs/agents/ID_FINDING.md)

### Guides in other languages

English is the reference ([TRANSLATING.md](docs/maintainers/TRANSLATING.md)). Translated player and author guides:

| Language | Player Quickstart | Game Updates | Porting Guide | Enroll | CDAL Studio |
|---|---|---|---|---|---|
| **Français** | [QUICKSTART](docs/guides/fr/QUICKSTART.md) | [GAME_UPDATES](docs/guides/fr/GAME_UPDATES.md) | [PORTING_GUIDE](docs/guides/fr/PORTING_GUIDE.md) | [ENROLL](docs/guides/fr/ENROLL.md) | [STUDIO](docs/guides/fr/STUDIO.md) |
| **Deutsch** | [QUICKSTART](docs/guides/de/QUICKSTART.md) | [GAME_UPDATES](docs/guides/de/GAME_UPDATES.md) | [PORTING_GUIDE](docs/guides/de/PORTING_GUIDE.md) | [ENROLL](docs/guides/de/ENROLL.md) | [STUDIO](docs/guides/de/STUDIO.md) |
| **Español** | [QUICKSTART](docs/guides/es/QUICKSTART.md) | [GAME_UPDATES](docs/guides/es/GAME_UPDATES.md) | [PORTING_GUIDE](docs/guides/es/PORTING_GUIDE.md) | [ENROLL](docs/guides/es/ENROLL.md) | [STUDIO](docs/guides/es/STUDIO.md) |
| **简体中文** | [QUICKSTART](docs/guides/zh-CN/QUICKSTART.md) | [GAME_UPDATES](docs/guides/zh-CN/GAME_UPDATES.md) | [PORTING_GUIDE](docs/guides/zh-CN/PORTING_GUIDE.md) | [ENROLL](docs/guides/zh-CN/ENROLL.md) | [STUDIO](docs/guides/zh-CN/STUDIO.md) |
| **日本語** | [QUICKSTART](docs/guides/ja/QUICKSTART.md) | [GAME_UPDATES](docs/guides/ja/GAME_UPDATES.md) | [PORTING_GUIDE](docs/guides/ja/PORTING_GUIDE.md) | [ENROLL](docs/guides/ja/ENROLL.md) | [STUDIO](docs/guides/ja/STUDIO.md) |
| **한국어** | [QUICKSTART](docs/guides/ko/QUICKSTART.md) | [GAME_UPDATES](docs/guides/ko/GAME_UPDATES.md) | [PORTING_GUIDE](docs/guides/ko/PORTING_GUIDE.md) | [ENROLL](docs/guides/ko/ENROLL.md) | [STUDIO](docs/guides/ko/STUDIO.md) |

### Maintainers and project

[MAINTAINING.md](docs/maintainers/MAINTAINING.md) (patch day, CLI & tool reference, releases, CI) | [STATUS_SITE.md](docs/maintainers/STATUS_SITE.md) | [FORMAT.md](docs/reference/FORMAT.md) | [Pitfalls register](docs/pitfalls/README.md) | [SECURITY.md](SECURITY.md) | [ROADMAP.md](ROADMAP.md) | [CHANGELOG.md](CHANGELOG.md)

## Layout

```
include/cdal/      C++17 header-only API (cdal.hpp), C ABI (cdal.h), hooks, generated IDs
src/               shared runtime (cdal.dll), including the hook manager
examples/          sample plugins (hello_cdal, shared_hooks)
bsx/               BSX loader (BSX.asi), BSX Lua (bsx/lua/), BSX Overlay (bsx/overlay/), examples
studio/            CDAL Studio: core/ (Rust shared crate), cli/ (cdal-studio), app/ (Tauri 2 + Svelte 5)
tools/             patch-day, request, pack, diagnostics, updater and packaging scripts
python/cdal_tools  resolver, validator, compiler, request/pack/port-scan, audit, repair and site tools
db/                symbols/, builds/, candidates/, ids.lock.json, mods/ (enrolled), compat/ (Nexus scans)
tests/             C++, C and Python tests on a synthetic PE image
docs/              all guides sorted by reader (docs/README.md is the index)
AGENTS.md          instructions for AI coding agents
CONTRIBUTING.md    contributor guide and fork workflow
```

## Building

```
cmake -S . -B build && cmake --build build && ctest --test-dir build
```

Needs Python 3 to generate the synthetic test image. The hook manager fetches SafetyHook 0.7.0 and Zydis at configure time and requires CMake 3.28 and C++23 `std::expected` (MSVC 2022, GCC 12+, or Clang 19+); pass `-DCDAL_BUILD_HOOKS=OFF` to build without it (`cdal.hpp` stays C++17 either way). `-DCDAL_BUILD_BSX_LUA=ON` adds BSX Lua and `-DCDAL_BUILD_BSX_OVERLAY=ON` adds BSX Overlay. Run Python tests with `cd python && python -m pytest`, and Studio tests with `cargo test --workspace` ([STUDIO.md](docs/guides/STUDIO.md#install)).

## Contributing

Anyone can open bug reports, request IDs, enroll mods and send pull requests from a fork; the maintainer reviews, approves, merges and publishes releases. See [CONTRIBUTING.md](CONTRIBUTING.md).

## Credits

The design follows meh321's Address Library for SKSE and CommonLibSSE's `REL::Relocation`. The hook manager is built on cursey's SafetyHook, which uses Zydis and Zycore, and optional components embed LuaJIT, Dear ImGui, ReShade and FidelityFX SDK headers ([THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)). Individual mod and signature credits are recorded in [docs/reference/credits.md](docs/reference/credits.md) and in each entry under `db/symbols/`.

## License

CDAL and BSX use [CDAL and BSX Source-Available License 1.0](LICENSE) (not OSI open source). Source is available for inspection, private builds and contributions, and mods/plugins/scripts/compatible tools may use the SDK, adapted examples and unmodified official databases under their own licence, provided required notices are kept ([What to ship](docs/guides/MOD_AUTHORS.md#what-to-ship)). Modified builds, fork releases, repackaged distributions and bundling the runtime into another product require written permission. Third-party notices are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
