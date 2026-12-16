// BSX.asi: loaded by Ultimate ASI Loader, it starts CDAL once for every plugin and then loads
// the DLLs in BSX/plugins (see loader.hpp). Needs cdal.dll next to the game exe.
//
// BSX/bsx.ini, optional:
//   [BSX]
//   Delay=20   ; seconds to wait before loading plugins (let the game unpack); early plugins
//              ; load from InitializeASI instead, see BSX_PLUGIN_EARLY in bsx.h
//   CompletionTrace=0 ; 1 logs bounded change-driven completion diagnostics (debugging)
//   SplitActorWorldReady=0 ; 1 opt-in test gate: allow non-save WORLD_READY for verified split primary/focused actors
//   CoSaveTrace=0 ; 1 logs CoSave load/queue/key-match diagnostics without raw keys or account IDs
//   EarlySaveLoad=1 ; 1 hooks SaveGame::LoadSlot in the early phase, so a plugin that loads after
//              ; the first save load still gets it once, replayed (needs a plugin built for API 2)
//   EarlySaveLoaded=1 ; 1 also places the SAVE_LOADED observers in the early phase, so a save
//              ; queued before plugins load still completes as SAVE_LOADED (needs a plugin built
//              ; for API 2); 0 for Crimson FastLoad releases whose startup checks predate #18
//   StatChange=1 ; the before-call stat observation, installed only when a plugin subscribes; 0 keeps it off
//   StatChangePlayerOnly=0 ; 1 emits only for the controlled actor's stat container
//   WorldReady=1 ; the API-3 world readiness preview (no replay); 0 keeps it off
//   CoSave=0 ; per-save plugin/Lua data; also requires WorldReady=1
//   CombatEvents=1 ; queued API-3 hit/death/revive observations, installed only when a plugin
//              ; subscribes; 0 keeps them off
//   Keys=1 ; passive window key observer; starts when a plugin requests keys/hotkeys
//   UncheckedBuild=0 ; 1 turns game events on for a game build BSX was not checked on in game
//              ; (testing only; see bsx/README.md). Without it BSX keeps every game event off there.
//
// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cdal/cdal.h>
#include <cdal/ids.h>
#if defined(CDAL_HAS_HOOKS)
#include <cdal/hooks.h>
#endif

#include "loader.hpp"
#include "cdal_preflight.hpp"
#include "thunk.hpp"
#include "completion.hpp"
#include "event_sanity.hpp"
#include "game_events.hpp"
#include "after_events.hpp"
#include "cosave.hpp"
#include "cosave_native.hpp"
#include "combat_events.hpp"

#include <atomic>
#include <cstdio>
#include <filesystem>
#include <iterator>
#include <mutex>
#include <string>

namespace {

std::filesystem::path g_dir;  // <game exe dir>/BSX
std::mutex g_mutex;           // the phases run one at a time
std::wstring g_module_path;   // this BSX.asi
bool g_second_copy = false;   // not the game, or another BSX already runs in this process
std::atomic<bool> g_preflight_failed{false};
std::atomic<bsx::Loader*> g_loader{nullptr};
std::atomic<bool> g_public_services_ready{false};
bsx::GameEvents::StatChangeOptions g_stat_change; // set before any plugin can subscribe
bool g_combat_events = false;

LONG CALLBACK flush_on_exception(EXCEPTION_POINTERS* info) {
    if (!info || !info->ExceptionRecord) return EXCEPTION_CONTINUE_SEARCH;
    switch (info->ExceptionRecord->ExceptionCode) {
        case EXCEPTION_ACCESS_VIOLATION:
        case EXCEPTION_ILLEGAL_INSTRUCTION:
        case EXCEPTION_PRIV_INSTRUCTION:
        case EXCEPTION_INT_DIVIDE_BY_ZERO:
        case EXCEPTION_IN_PAGE_ERROR:
        case 0xC0000374u: // STATUS_HEAP_CORRUPTION
        case 0xC0000409u: // STATUS_STACK_BUFFER_OVERRUN
            if (auto* loader = g_loader.load()) loader->try_flush_log();
            break;
        default:
            break;
    }
    return EXCEPTION_CONTINUE_SEARCH; // observe only; the callback guard decides recovery
}

// Game events: each one observes a game function as it is called (see thunk.hpp). args are the
// argument registers at entry; args[9] is the fifth argument.
std::atomic<std::uint64_t> g_frames{0};

void on_frame(void*, const std::uint64_t*) {
    bsx_frame_event e{sizeof e, ++g_frames};
    if (auto* cosave = g_loader.load()->cosave()) cosave->bind_thread();
    bsx::completion_frame(e.frame);
    g_loader.load()->send(BSX_EVENT_FRAME, &e);
}

std::string enable_event(std::uint32_t event) {
    if (event >= BSX_EVENT_HIT && event <= BSX_EVENT_REVIVE) {
#if defined(CDAL_HAS_HOOKS)
        static auto* combat = new bsx::CombatEvents{*g_loader.load(), g_combat_events, enable_event};
        return combat->enable(event);
#else
        return "this BSX was built without CDAL's hook manager";
#endif
    }
    if (event == BSX_EVENT_KEY) return enable_event(BSX_EVENT_FRAME);
    if (event == BSX_EVENT_WORLD_READY) {
        // The completion adapter owns event 9, including its opt-in/build/ID gate.
        const auto error = bsx::enable_completion(event, *g_loader.load());
        return error.empty() ? enable_event(BSX_EVENT_FRAME) : error;
    }
    if (event >= BSX_EVENT_SAVE_LOAD_AFTER && event <= BSX_EVENT_BATTLE_STATE_AFTER)
        return bsx::enable_after_event(event, *g_loader.load());
    if (event >= BSX_EVENT_TITLE_SCREEN && event <= BSX_EVENT_BATTLE_STATE_AFTER) {
        static auto* additional = new bsx::GameEvents{*g_loader.load(),
            [](std::uint32_t id, void* detour, void** original) -> std::string {
#if defined(CDAL_HAS_HOOKS)
                const cdal_hook_options options{sizeof(cdal_hook_options), "BSX", 1000};
                cdal_hook_handle handle = 0;
                if (cdal_hook_function_id(id, detour, original, &options, &handle) != CDAL_OK)
                    return std::string(cdal_build_name()) + ": " + cdal_last_error();
                return {};
#else
                (void)id; (void)detour; (void)original;
                return "this BSX was built without CDAL's hook manager";
#endif
            }, {}, g_stat_change};
#if defined(CDAL_HAS_HOOKS)
        static const bool mid_set = [] {
            additional->set_mid_installer([](std::uint32_t id, cdal_mid_fn fn, void* user) -> std::string {
                const cdal_hook_options options{sizeof(cdal_hook_options), "BSX", 1000};
                cdal_hook_handle handle = 0;
                if (cdal_hook_mid_id(id, fn, user, &options, &handle) != CDAL_OK)
                    return std::string(cdal_build_name()) + ": " + cdal_last_error();
                return {};
            });
            return true;
        }();
        (void)mid_set;
#endif
        return additional->enable(event);
    }
#if defined(CDAL_HAS_HOOKS)
    struct GameEvent {
        std::uint32_t event, cdal_id;
        bsx::NotifyFn notify;
        void* original;
        bool tried = false;
        std::string error;
        bsx::EventContext context;
    };
    static GameEvent events[] = {
        {BSX_EVENT_FRAME, CDAL_ID_Game_Update, on_frame, nullptr},
        {BSX_EVENT_SAVE_LOAD, CDAL_ID_SaveGame_LoadSlot, bsx::on_save_load, nullptr},
        {BSX_EVENT_EQUIP, CDAL_ID_ClientEquipment_Equip, bsx::on_equip, nullptr},
        {BSX_EVENT_UNEQUIP, CDAL_ID_ClientEquipment_Unequip, bsx::on_unequip, nullptr},
    };
    if (event >= BSX_EVENT_SAVE_LOADED && event <= BSX_EVENT_UNEQUIP_APPLIED) {
        // Shared, idempotent installer, not Loader::subscribe (which holds events_mutex_).
        const auto error = enable_event(BSX_EVENT_FRAME);
        return error.empty() ? bsx::enable_completion(event, *g_loader.load()) : error;
    }
    for (auto& e : events) {
        if (e.event != event) continue;
        if (e.tried) return e.error;
        e.tried = true;
        const bool equipment = event == BSX_EVENT_EQUIP || event == BSX_EVENT_UNEQUIP;
        const std::uint32_t needs[]{e.cdal_id, CDAL_ID_pa_ClientEquipSlotActorComponent_vftable};
        char missing[1024]{};
        if (cdal_require(needs, equipment ? 2 : 1, missing, sizeof missing) != CDAL_OK)
            return e.error = std::string("CDAL: ") + missing;
        e.context.loader = g_loader.load();
        if (equipment) e.context.equipment_vtable = cdal_address(CDAL_ID_pa_ClientEquipSlotActorComponent_vftable);
        e.error = bsx::event_site_error(event, cdal_address(e.cdal_id), e.context.equipment_vtable);
        if (!e.error.empty()) return e.error;
        void* thunk = bsx::make_notify_thunk(e.notify, &e.context, &e.original);
        if (!thunk) return e.error = "could not allocate the hook code";
        // First in the chain, so the event fires even when a later hook skips the game function.
        const cdal_hook_options options{sizeof(cdal_hook_options), "BSX", 1000};
        cdal_hook_handle handle = 0;
        if (cdal_hook_function_id(e.cdal_id, thunk, &e.original, &options, &handle) != CDAL_OK)
            return e.error = std::string("CDAL: ") + cdal_last_error();
        return "";
    }
    return "unknown event";
#else
    (void)event;
    return "this BSX was built without CDAL's hook manager";
#endif
}

// The per-build gate: game events run only on a build whose CDAL database says BSX was checked
// in game there (`bsx_checked` in db/builds, the CDAL_BUILD_BSX_CHECKED flag), or with
// [BSX] UncheckedBuild=1 for a test session. Plugins still load; their subscriptions fail with this
// reason. Empty means open. Set once in loader(), before any plugin can subscribe.
std::string g_build_gate;
std::atomic<bool> g_unchecked_allowed{false};
std::string build_gate(bool cdal_ready, bool unchecked_allowed, bool& warn_unchecked) {
    warn_unchecked = false;
    if (!cdal_ready) return {};  // every event already fails with CDAL's own reason
    const std::string build = cdal_build_name();
    if (!cdal_build_matched())
        return "CDAL has no database for this game build yet (" + build + "), so BSX keeps its game events off; "
               "run Update CDAL.cmd";
    using Flags = uint32_t (*)(void);
    HMODULE cdal = ::GetModuleHandleW(L"cdal.dll");
    const auto flags = cdal ? reinterpret_cast<Flags>(::GetProcAddress(cdal, "cdal_build_flags")) : nullptr;
    if (!flags)
        return "cdal.dll is older than this BSX (no cdal_build_flags), so BSX keeps its game events off; "
               "install BSX and CDAL from the same release";
    if (flags() & CDAL_BUILD_BSX_CHECKED) return {};
    if (unchecked_allowed) { warn_unchecked = true; return {}; }
    return "BSX is not checked on game build " + build + " yet, so its game events stay off; "
           "[BSX] UncheckedBuild=1 turns them on for a test session";
}
std::string gated_enable_event(std::uint32_t event) {
    if (!g_build_gate.empty()) return g_build_gate;
    if (cdal_build_matched()) {
        bool unused = false;
        const std::string gate = build_gate(true, g_unchecked_allowed.load(std::memory_order_acquire), unused);
        if (!gate.empty()) return gate;
    }
    return enable_event(event);
}

// Under g_mutex. Verifies sibling cdal.dll before any delay-loaded cdal_* symbol is called.
bool ensure_cdal_preflight() {
    if (g_preflight_failed.load(std::memory_order_acquire)) return false;
    if (g_loader.load(std::memory_order_acquire)) return true;
    const auto res = bsx::preflight::check_cdal_at_path(g_dir.parent_path() / L"cdal.dll", BSX_VERSION_STRING);
    if (!res.ok) {
        bsx::preflight::write_preflight_log(g_dir, res.error);
        g_preflight_failed.store(true, std::memory_order_release);
        return false;
    }
    return true;
}

// Under g_mutex. Starts CDAL the first time a phase needs it.
const std::shared_ptr<const bsx::settings::Document>& settings() {
    static const auto snapshot = std::make_shared<const bsx::settings::Document>(
        bsx::settings::read(g_dir / L"bsx.ini"));
    return snapshot;
}
bsx::Loader& loader() {
    if (!g_loader.load()) {
        bsx::Config config;
        config.plugin_dir = g_dir / L"plugins";
        config.log_path = g_dir / L"bsx.log";
        const cdal_result r = cdal_init();
        config.cdal_ready = r == CDAL_OK;
        if (!config.cdal_ready) config.cdal_error = cdal_last_error();
        config.settings = settings();
        const auto& ini = *config.settings;
        bool warn_unchecked = false;
        const bool unchecked_allowed = ini.get("BSX", "UncheckedBuild", 0) == 1;
        g_unchecked_allowed.store(unchecked_allowed, std::memory_order_release);
        g_build_gate = build_gate(config.cdal_ready, unchecked_allowed, warn_unchecked);
        config.enable_event = gated_enable_event;
        config.keys = ini.get("BSX", "Keys", 1) == 1;
        config.gamepad = config.keys && ini.get("BSX", "Gamepad", 0) == 1;
        config.observe_window = true;
        g_stat_change.enabled = ini.get("BSX", "StatChange", 1) == 1;
        g_stat_change.player_only = ini.get("BSX", "StatChangePlayerOnly", 0) == 1;
        g_combat_events = ini.get("BSX", "CombatEvents", 1) == 1;
        const bool world_ready = ini.get("BSX", "WorldReady", 1) == 1;
        bsx::set_world_ready(world_ready);
        bsx::set_completion_trace(ini.get("BSX", "CompletionTrace", 0) == 1);
        bsx::set_split_actor_world_ready(ini.get("BSX", "SplitActorWorldReady", 0) == 1);
        if (ini.get("BSX", "EarlySaveLoad", 1) == 1)
            config.early_events.push_back(BSX_EVENT_SAVE_LOAD);
        // These observers hook LoadingManager and Game::Update before other mods' startup checks
        // run. A mod that checks the live bytes there (FastLoad before #18) switches itself off;
        // EarlySaveLoaded=0 is for that case.
        if (ini.get("BSX", "EarlySaveLoaded", 1) == 1)
            config.early_events.push_back(BSX_EVENT_SAVE_LOADED);
        if (world_ready) config.early_events.push_back(BSX_EVENT_WORLD_READY);
        g_loader = new bsx::Loader(config);  // plugins keep pointers into it for the life of the process
        if (!g_build_gate.empty())
            g_loader.load()->log(nullptr, BSX_LOG_WARN, g_build_gate + ". Plugins still load.");
        else if (warn_unchecked)
            g_loader.load()->log(nullptr, BSX_LOG_WARN, std::string("UncheckedBuild=1: game events are on although "
                "BSX is not checked on game build ") + cdal_build_name() + " yet (testing only)");
        if (ini.get("BSX", "CoSave", 0) == 1) {
            auto& host = *g_loader.load();
            std::string error = world_ready ? gated_enable_event(BSX_EVENT_WORLD_READY) : "requires [BSX] WorldReady=1";
            if (error.empty()) error = gated_enable_event(BSX_EVENT_TITLE_SCREEN);
            if (error.empty()) {
                bsx::CoSave::Options options;
                const bool cosave_trace = ini.get("BSX", "CoSaveTrace", 0) == 1;
                options.root = g_dir / L"cosave";
                options.log = [&host](const std::string& s) { host.log(nullptr, BSX_LOG_INFO, s); };
                options.owner = [&host](bsx_plugin* p) { return host.cosave_owner(p); };
                options.alive = [](bsx_plugin* p) { return p && p->ready.load() && !p->callbacks_off.load(); };
                options.loading = [](bsx_plugin* p) { return p && !p->ready.load() && !p->callbacks_off.load(); };
                options.invoke = [&host](bsx_plugin* p, void (*fn)(void*), void* u) { return host.call_cosave(p, fn, u); };
                options.trace = cosave_trace;
                host.set_cosave(std::make_unique<bsx::CoSave>(std::move(options)));
                error = bsx::enable_cosave(host, cosave_trace);
                if (!error.empty()) host.set_cosave(nullptr);
            }
            host.log(nullptr, error.empty() ? BSX_LOG_INFO : BSX_LOG_WARN,
                error.empty() ? "CoSave: preview enabled; in-game validation pending" : "CoSave: disabled: " + error);
        }
        ::AddVectoredExceptionHandler(0, flush_on_exception);
        g_public_services_ready.store(true, std::memory_order_release);
    }
    return *g_loader.load();
}

// Ultimate ASI Loader also injects every ASI into helper processes that load winmm.dll from bin64,
// such as crashpad_handler.exe. Only the game itself is worth touching.
bool in_game_process() {
    wchar_t buf[MAX_PATH * 4];
    const DWORD n = ::GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    const std::wstring name = std::filesystem::path(std::wstring(buf, n)).filename().wstring();
    return ::CompareStringOrdinal(name.c_str(), -1, L"CrimsonDesert.exe", -1, TRUE) == CSTR_EQUAL;
}

// A second copy of BSX (one ASI loader maps it again, or a copy sits in another folder) stays idle:
// two loaders would load every plugin twice and share one bsx.log.
void report_second_copy() {
    SYSTEMTIME t{};
    ::GetLocalTime(&t);
    char stamp[32];
    std::snprintf(stamp, sizeof stamp, "%02u:%02u:%02u.%03u", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    std::FILE* f = nullptr;
    if (::_wfopen_s(&f, (g_dir / L"bsx.log").c_str(), L"ab") != 0 || !f) return;
    char path[MAX_PATH * 4] = {};
    ::WideCharToMultiByte(CP_UTF8, 0, g_module_path.c_str(), -1, path, sizeof path - 1, nullptr, nullptr);
    std::fprintf(f, "%s warn  a second copy of BSX was loaded (%s); it stays idle\n", stamp, path);
    std::fclose(f);
}

DWORD WINAPI run(LPVOID) {
    if (g_second_copy) {
        ::Sleep(5000);  // after the first copy has started its log
        report_second_copy();
        return 0;
    }
    if (g_preflight_failed.load(std::memory_order_acquire)) return 0;
    const auto& ini = *settings();
    const int delay = ini.get("BSX", "Delay", 20);
    bsx::set_completion_trace(ini.get("BSX", "CompletionTrace", 0) == 1);
    // Never initialize CDAL or run plugin code in DllMain: the loader lock is held, and with
    // Denuvo the game code may not be unpacked yet.
    if (delay > 0) ::Sleep(static_cast<DWORD>(delay) * 1000);
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!ensure_cdal_preflight()) return 0;
    loader().load_rest();  // also loads the early plugins if InitializeASI never ran
    return 0;
}

}  // namespace

// Ultimate ASI Loader calls this after loading BSX.asi, on the game's first thread and outside the
// loader lock, before the game reads its archives: BSX's early phase (BSX_PLUGIN_EARLY).
extern "C" __declspec(dllexport) void InitializeASI() {
    if (g_second_copy || g_preflight_failed.load(std::memory_order_acquire)) return;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!ensure_cdal_preflight()) return;
    loader().load_early();
}

// Standalone .asi mods (not BSX plugins) can discover public BSX services via
// GetModuleHandleExA("BSX.asi") + GetProcAddress("bsx_get_service"). Never blocks,
// initializes CDAL, or exposes BSX-internal services.
extern "C" __declspec(dllexport) void* bsx_get_service(const char* name) {
    if (g_second_copy || !name || !*name) return nullptr;
    if (!g_public_services_ready.load(std::memory_order_acquire)) return nullptr;
    auto* host = g_loader.load(std::memory_order_acquire);
    return host ? host->get_public_service(name) : nullptr;
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_DETACH) {
        // No join/wait under the Windows loader lock; workers may already have stopped.
        if (auto* loader = g_loader.load()) loader->try_flush_log();
    }
    if (reason == DLL_PROCESS_ATTACH) {
        ::DisableThreadLibraryCalls(module);
        if (!in_game_process()) {
            g_second_copy = true;  // stays idle, and says nothing: the log belongs to the game's BSX
            return TRUE;
        }
        wchar_t buf[MAX_PATH * 4];
        const DWORD n = ::GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
        g_dir = std::filesystem::path(std::wstring(buf, n)).parent_path() / L"BSX";
        const DWORD m = ::GetModuleFileNameW(module, buf, static_cast<DWORD>(std::size(buf)));
        g_module_path.assign(buf, m);
        // One named object per process: a copy that finds it already there is the second one. The
        // handle stays open for the life of the process.
        const std::wstring name = L"Local\\BSX.instance." + std::to_wstring(::GetCurrentProcessId());
        ::CreateMutexW(nullptr, FALSE, name.c_str());
        g_second_copy = ::GetLastError() == ERROR_ALREADY_EXISTS;
        if (HANDLE t = ::CreateThread(nullptr, 0, run, nullptr, 0, nullptr)) ::CloseHandle(t);
    }
    return TRUE;
}
