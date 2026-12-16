// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "host_internal.hpp"
#include "../src/core_ini.hpp"
#include "audio_module.hpp"
#include "dev_bridge.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace bsx::lua {
namespace {
void reconcile_gameplay_keys_logged(Runtime& r, const std::set<std::string>& keys, const char* reason);
void reconcile_all_active_gameplay_tweaks(Runtime& r, const char* reason);
bool is_transient_save_load_tweak(std::string_view key) noexcept;
void cleanup_script_blood_and_physics_runtime(Script& s, const std::set<std::string>& released_keys,
                                              bool clear_props, const char* reason);
struct WeaponDrawEdgeState {
    bool has_obs = false;
    bool last_drawn = false;
};
std::mutex g_weapon_draw_mutex;
std::unordered_map<const Runtime*, WeaponDrawEdgeState> g_weapon_draw_states;

struct PendingWorldReady {
    uint64_t generation = 0;
    Event event{};
};
struct RuntimeLifecycleState {
    bool gameplay_tweaks_reapply_pending = false;
    std::unordered_map<const Script*, PendingWorldReady> paused_world_ready;
};
std::mutex g_lifecycle_mutex;
std::unordered_map<const Runtime*, RuntimeLifecycleState> g_lifecycle_states;

struct Invocation { Script* script; int ref; const Event* event; lua_CFunction body = nullptr; void* user = nullptr; bool keep_ref = false; };
int invoke_body(lua_State* L) {
    const auto& c = *static_cast<Invocation*>(lua_touserdata(L, 1));
    lua_settop(L, 0);
    if (c.body) {
        lua_pushlightuserdata(L, c.user);
        return c.body(L);
    }
    if (c.ref == LUA_NOREF) {
        lua_pushlightuserdata(L, c.script);
        setup_sandbox(L);
        lua_settop(L, 0);
        if (luaL_loadbufferx(L, c.script->source.data(), c.script->source.size(), "@main.lua", "t"))
            return lua_error(L);
    } else if (c.ref == console_chunk_ref) {
        if (luaL_loadbufferx(L, c.script->source.data(), c.script->source.size(), "@console", "t"))
            return lua_error(L);
    } else if (c.ref == LUA_REFNIL) {
        lua_getglobal(L, "on_unload");
        if (lua_isnil(L, -1)) return 0;
    } else {
        lua_rawgeti(L, LUA_REGISTRYINDEX, c.ref);
        if (!c.event && !c.keep_ref) luaL_unref(L, LUA_REGISTRYINDEX, c.ref); // one-shot timer, inside protection
    }
    if (c.event) push_event(L, *c.event);
    lua_call(L, c.event ? 1 : 0, c.ref == console_chunk_ref ? LUA_MULTRET : 0);
    if (c.ref == console_chunk_ref && lua_gettop(L)) {
        lua_getglobal(L, "print"); lua_insert(L, 1);
        lua_call(L, lua_gettop(L) - 1, 0);
    }
    return 0;
}
// Runs before Lua unwinds its stack. No debug library or script error handler
// is exposed, and fixed storage also works when the script allocator is full.
int traceback(lua_State* L) {
    void* user = nullptr; lua_getallocf(L, &user);
    auto& s = *static_cast<Script*>(user);
    std::size_t used = 0;
    const auto append = [&](const char* text) {
        const auto n = (std::min)(std::strlen(text), s.traceback.size() - used - 1);
        std::memcpy(s.traceback.data() + used, text, n); used += n; s.traceback[used] = 0;
    };
    append("stack traceback:");
    lua_Debug frame{};
    for (int depth = 1; depth <= 12 && lua_getstack(L, depth, &frame); ++depth) {
        if (!lua_getinfo(L, "Sln", &frame)) break;
        char line[256];
        std::snprintf(line, sizeof line, "\n  %.120s:%d in %.80s", frame.short_src,
            frame.currentline, frame.name ? frame.name : "<chunk>");
        append(line);
    }
    lua_settop(L, 1); return 1;
}
int invoke(lua_State* L) {
    lua_pushcfunction(L, traceback);
    lua_pushcfunction(L, invoke_body);
    lua_pushvalue(L, 1);
    if (lua_pcall(L, 1, 0, 2)) return lua_error(L);
    return 0;
}
bool copy_event(uint32_t type, const void* data, Event& e) {
    e.type = type;
    if (type == BSX_EVENT_PLUGINS_LOADED) return true;
    if (!data) return false;
    const auto bytes = *static_cast<const uint32_t*>(data);
    switch (type) {
    case BSX_EVENT_KEY:
        if (bytes < sizeof(bsx_key_event)) return false;
        e.keyboard = *static_cast<const bsx_key_event*>(data);
        break;
    case BSX_EVENT_FRAME: {
        if (bytes < sizeof(bsx_frame_event)) return false;
        e.frame = static_cast<const bsx_frame_event*>(data)->frame;
        break;
    }
    case BSX_EVENT_SAVE_LOAD: {
        if (bytes < sizeof(bsx_save_load_event)) return false;
        const auto& s = *static_cast<const bsx_save_load_event*>(data);
        e.key = s.key; e.argument = s.argument;
        e.replayed = (s.flags & BSX_EVENT_FLAG_REPLAYED) != 0;
        break;
    }
    case BSX_EVENT_EQUIP: case BSX_EVENT_UNEQUIP: {
        if (bytes < sizeof(bsx_equip_event)) return false;
        const auto& s = *static_cast<const bsx_equip_event*>(data);
        e.bucket = s.bucket; e.index = s.index; e.tag = s.tag;
        break;
    }
    case BSX_EVENT_SAVE_LOADED: {
        if (bytes < sizeof(bsx_save_loaded_event)) return false;
        const auto& s = *static_cast<const bsx_save_loaded_event*>(data);
        e.key = s.key; e.generation = s.generation; e.argument = s.argument;
        break;
    }
    case BSX_EVENT_EQUIP_APPLIED: case BSX_EVENT_UNEQUIP_APPLIED: {
        if (bytes < offsetof(bsx_equipment_applied_event, player_flags)) return false;
        const auto& s = *static_cast<const bsx_equipment_applied_event*>(data);
        e.generation = s.generation; e.item_word0 = s.item_word0; e.count = s.count;
        e.tag = s.tag; e.row = s.row; e.cause = s.cause;
        if (bytes >= sizeof(bsx_equipment_applied_event)) e.player_flags = s.player_flags;
        break;
    }
    case BSX_EVENT_WORLD_READY: {
        if (bytes < sizeof(bsx_world_ready_event)) return false;
        const auto& s = *static_cast<const bsx_world_ready_event*>(data);
        if (s.requested_stage > 255 || s.follows_save > 1) return false;
        e.generation = s.generation; e.stage = static_cast<uint8_t>(s.requested_stage);
        e.follows_save = s.follows_save != 0;
        break;
    }
    case BSX_EVENT_TITLE_SCREEN:
        return bytes >= sizeof(bsx_title_screen_event);
    case BSX_EVENT_LOAD_REQUEST: {
        if (bytes < sizeof(bsx_load_request_event)) return false;
        const auto& s = *static_cast<const bsx_load_request_event*>(data);
        e.stage = s.requested_stage; e.previous_stage = s.previous_stage;
        break;
    }
    case BSX_EVENT_WEAPON_SWAP: {
        if (bytes < sizeof(bsx_weapon_swap_event)) return false;
        const auto& s = *static_cast<const bsx_weapon_swap_event*>(data);
        e.bucket = s.slot; e.index = s.slot2;
        break;
    }
    case BSX_EVENT_QUICK_SLOT_USE: {
        if (bytes < sizeof(bsx_quick_slot_use_event)) return false;
        const auto& s = *static_cast<const bsx_quick_slot_use_event*>(data);
        e.bucket = s.storage; e.index = s.index; e.tag = s.use_parameter; e.key = s.amount;
        break;
    }
    case BSX_EVENT_QUICK_SLOT_USE_AFTER: {
        if (bytes < sizeof(bsx_quick_slot_use_after_event)) return false;
        const auto& s = *static_cast<const bsx_quick_slot_use_after_event*>(data);
        e.bucket = s.storage; e.index = s.index; e.tag = s.use_parameter; e.key = s.amount;
        e.request_result = s.result;
        break;
    }
    case BSX_EVENT_MOVIE: {
        if (bytes < sizeof(bsx_movie_event)) return false;
        const auto& s = *static_cast<const bsx_movie_event*>(data);
        std::size_t n = 0;
        while (n + 1 < e.path.size() && n < sizeof s.path && s.path[n]) { e.path[n] = s.path[n]; ++n; }
        e.path[n] = 0;
        e.path_truncated = s.path_truncated || (n < sizeof s.path && s.path[n]);
        break;
    }
    case BSX_EVENT_BATTLE_STATE: {
        if (bytes < sizeof(bsx_battle_state_event)) return false;
        e.stage = static_cast<const bsx_battle_state_event*>(data)->in_battle;
        break;
    }
    case BSX_EVENT_STAT_CHANGE: {
        if (bytes < sizeof(bsx_stat_change_event)) return false;
        const auto& s = *static_cast<const bsx_stat_change_event*>(data);
        e.tag = s.stat_id; e.count = s.delta; e.cause = s.source_kind; // the pointers stay native
        break;
    }
    case BSX_EVENT_SAVE_LOAD_AFTER: {
        if (bytes < sizeof(bsx_save_load_after_event)) return false;
        const auto& s = *static_cast<const bsx_save_load_after_event*>(data);
        e.key = s.key; e.argument = s.argument; e.after_result = s.result;
        break;
    }
    case BSX_EVENT_EQUIP_AFTER: {
        if (bytes < sizeof(bsx_equip_after_event)) return false;
        const auto& s = *static_cast<const bsx_equip_after_event*>(data);
        e.bucket = s.bucket; e.index = s.index; e.tag = s.tag; e.after_result = s.result;
        break;
    }
    case BSX_EVENT_UNEQUIP_AFTER: {
        if (bytes < sizeof(bsx_unequip_after_event)) return false;
        const auto& s = *static_cast<const bsx_unequip_after_event*>(data);
        e.bucket = s.bucket; e.index = s.index; e.tag = s.tag; e.after_result = s.result;
        break;
    }
    case BSX_EVENT_LOAD_REQUEST_AFTER: {
        if (bytes < sizeof(bsx_load_request_after_event)) return false;
        const auto& s = *static_cast<const bsx_load_request_after_event*>(data);
        e.stage = s.requested_stage; e.previous_stage = s.previous_stage; e.current_stage = s.current_stage;
        break;
    }
    case BSX_EVENT_WEAPON_SWAP_AFTER: {
        if (bytes < sizeof(bsx_weapon_swap_after_event)) return false;
        const auto& s = *static_cast<const bsx_weapon_swap_after_event*>(data);
        e.bucket = s.slot; e.index = s.slot2; e.after_result = s.result;
        break;
    }
    case BSX_EVENT_MOVIE_AFTER: {
        if (bytes < sizeof(bsx_movie_after_event)) return false;
        const auto& s = *static_cast<const bsx_movie_after_event*>(data);
        std::size_t n = 0;
        while (n + 1 < e.path.size() && n < sizeof s.path && s.path[n]) { e.path[n] = s.path[n]; ++n; }
        e.path[n] = 0;
        e.path_truncated = s.path_truncated || (n < sizeof s.path && s.path[n]);
        e.after_result = s.result;
        break;
    }
    case BSX_EVENT_BATTLE_STATE_AFTER: {
        if (bytes < sizeof(bsx_battle_state_after_event)) return false;
        e.stage = static_cast<const bsx_battle_state_after_event*>(data)->in_battle;
        break;
    }
    case BSX_EVENT_HIT: {
        if (bytes < sizeof(bsx_hit_event)) return false;
        const auto& s = *static_cast<const bsx_hit_event*>(data);
        e.actor_key = s.target_key; e.other_key = s.attacker_key; e.skill_key = s.skill_key;
        e.combat_sequence = s.sequence; e.generation = s.generation; e.producer_thread = s.producer_thread;
        break;
    }
    case BSX_EVENT_DEATH: {
        if (bytes < sizeof(bsx_death_event)) return false;
        const auto& s = *static_cast<const bsx_death_event*>(data);
        e.actor_key = s.actor_key; e.other_key = s.source_key;
        e.combat_sequence = s.sequence; e.generation = s.generation; e.producer_thread = s.producer_thread;
        break;
    }
    case BSX_EVENT_REVIVE: {
        if (bytes < sizeof(bsx_revive_event)) return false;
        const auto& s = *static_cast<const bsx_revive_event*>(data);
        e.actor_key = s.actor_key;
        e.combat_sequence = s.sequence; e.generation = s.generation; e.producer_thread = s.producer_thread;
        break;
    }
    default: return false;
    }
    return true;
}
}

static uint64_t query_thread_cpu_ns(void* raw_handle) noexcept {
#ifdef _WIN32
    if (!raw_handle) return 0;
    FILETIME c{}, e{}, k{}, u{};
    if (!GetThreadTimes(static_cast<HANDLE>(raw_handle), &c, &e, &k, &u)) return 0;
    const uint64_t kt = (static_cast<uint64_t>(k.dwHighDateTime) << 32) | k.dwLowDateTime;
    const uint64_t ut = (static_cast<uint64_t>(u.dwHighDateTime) << 32) | u.dwLowDateTime;
    return (kt + ut) * 100ULL;
#else
    (void)raw_handle;
    return 0;
#endif
}

static std::chrono::milliseconds preemption_wall_cap(std::chrono::milliseconds budget) noexcept {
    const auto scaled = budget * 10;
    const auto capped = (std::max)(std::chrono::milliseconds(500),
                                   (std::min)(std::chrono::milliseconds(2000), scaled));
    return (std::max)(budget, capped);
}

void Watchdog::bind_current_thread_locked() noexcept {
#ifdef _WIN32
    const DWORD tid = GetCurrentThreadId();
    if (tid != lua_tid_ || !lua_thread_) {
        if (lua_thread_) {
            CloseHandle(static_cast<HANDLE>(lua_thread_));
            lua_thread_ = nullptr;
        }
        lua_tid_ = static_cast<uint32_t>(tid);
        lua_thread_ = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, tid);
    }
#endif
}

Watchdog::Watchdog() : thread_([this] { run(); }) {}
Watchdog::~Watchdog() {
    { std::lock_guard<std::mutex> lock(mutex_); stopping_ = true; cv_.notify_one(); }
    thread_.join();
#ifdef _WIN32
    if (lua_thread_) {
        CloseHandle(static_cast<HANDLE>(lua_thread_));
        lua_thread_ = nullptr;
    }
#endif
}
void Watchdog::stop_hook(lua_State* L, lua_Debug*) {
    // Leave the hook armed. pcall/xpcall/coroutine.resume must not swallow a
    // timeout and continue: the next instruction raises again, in the caller.
    luaL_error(L, "callback time limit exceeded");
}
void Watchdog::arm(Script& s, std::chrono::milliseconds duration) {
    std::lock_guard<std::mutex> lock(mutex_);
    bind_current_thread_locked();
    const auto now = Clock::now();
    s.expired = false;
    active_ = &s;
    budget_ = duration;
    pause_depth_ = 0;
    pause_start_ = {};
    pause_cpu_start_ns_ = 0;
    host_cpu_ns_ = 0;
    start_cpu_ns_ = query_thread_cpu_ns(lua_thread_);
    deadline_ = now + duration;
    hard_deadline_ = now + preemption_wall_cap(duration);
    cv_.notify_one();
}
void Watchdog::disarm() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (active_) lua_sethook(active_->L, nullptr, 0, 0);
    active_ = nullptr;
    pause_depth_ = 0;
    pause_start_ = {};
    pause_cpu_start_ns_ = 0;
    host_cpu_ns_ = 0;
    cv_.notify_one();
}
Watchdog::Saved Watchdog::swap(Script& next, std::chrono::milliseconds duration) {
    std::lock_guard<std::mutex> lock(mutex_);
    bind_current_thread_locked();
    Saved prev{active_, budget_, deadline_, hard_deadline_, start_cpu_ns_, host_cpu_ns_,
               pause_depth_, pause_start_, pause_cpu_start_ns_};
    if (active_) lua_sethook(active_->L, nullptr, 0, 0);
    const auto now = Clock::now();
    next.expired = false;
    active_ = &next;
    budget_ = duration;
    pause_depth_ = 0;
    pause_start_ = {};
    pause_cpu_start_ns_ = 0;
    host_cpu_ns_ = 0;
    start_cpu_ns_ = query_thread_cpu_ns(lua_thread_);
    deadline_ = now + duration;
    hard_deadline_ = now + preemption_wall_cap(duration);
    cv_.notify_one();
    return prev;
}
void Watchdog::restore(const Saved& prev) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (active_) lua_sethook(active_->L, nullptr, 0, 0);
    active_ = prev.script;
    budget_ = prev.budget;
    deadline_ = prev.deadline;
    hard_deadline_ = prev.hard_deadline;
    start_cpu_ns_ = prev.start_cpu_ns;
    host_cpu_ns_ = prev.host_cpu_ns;
    pause_depth_ = prev.pause_depth;
    pause_start_ = prev.pause_start;
    pause_cpu_start_ns_ = prev.pause_cpu_start_ns;
    if (active_ && pause_depth_ == 0) {
        const auto now = Clock::now();
        if (now >= hard_deadline_) {
            active_->expired = true;
            lua_sethook(active_->L, stop_hook, LUA_MASKCALL | LUA_MASKRET | LUA_MASKCOUNT, 1);
        } else if (now >= deadline_) {
            const uint64_t budget_ns = static_cast<uint64_t>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(budget_).count());
            const uint64_t cur_cpu = query_thread_cpu_ns(lua_thread_);
            const uint64_t base_cpu = start_cpu_ns_ + host_cpu_ns_;
            const uint64_t cpu_used = (!lua_thread_ || cur_cpu <= base_cpu)
                ? (lua_thread_ ? 0ULL : budget_ns)
                : (cur_cpu - base_cpu);
            if (cpu_used >= budget_ns) {
                active_->expired = true;
                lua_sethook(active_->L, stop_hook, LUA_MASKCALL | LUA_MASKRET | LUA_MASKCOUNT, 1);
            } else {
                const uint64_t rem_ns = budget_ns - cpu_used;
                const auto rem = (std::max)(
                    std::chrono::milliseconds(5),
                    std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::nanoseconds(rem_ns) + std::chrono::nanoseconds(999999)));
                deadline_ = (std::min)(now + rem, hard_deadline_);
            }
        }
    }
    cv_.notify_one();
}
void Watchdog::pause_host_call() noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    if (pause_depth_++ == 0) {
        pause_start_ = Clock::now();
        pause_cpu_start_ns_ = query_thread_cpu_ns(lua_thread_);
        cv_.notify_one();
    }
}
void Watchdog::resume_host_call() noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    if (pause_depth_ == 0) return;
    if (--pause_depth_ == 0) {
        const auto now = Clock::now();
        const uint64_t now_cpu = query_thread_cpu_ns(lua_thread_);
        if (active_ && pause_start_ != Clock::time_point{}) {
            const auto delta = now - pause_start_;
            if (delta > Clock::duration::zero()) {
                deadline_ += delta;
                hard_deadline_ += delta;
                active_->host_call_elapsed += std::chrono::duration_cast<std::chrono::nanoseconds>(delta);
            }
            const uint64_t cpu_delta = (now_cpu > pause_cpu_start_ns_) ? (now_cpu - pause_cpu_start_ns_) : 0ULL;
            if (cpu_delta > 0) {
                host_cpu_ns_ += cpu_delta;
                active_->host_call_cpu_ns += cpu_delta;
            }
        }
        pause_start_ = {};
        pause_cpu_start_ns_ = 0;
        cv_.notify_one();
    }
}
void Watchdog::run() {
    std::unique_lock<std::mutex> lock(mutex_);
    while (!stopping_) {
        if (!active_ || active_->expired || pause_depth_ > 0) {
            cv_.wait(lock);
            continue;
        }
        if (cv_.wait_until(lock, deadline_) == std::cv_status::timeout &&
            active_ && pause_depth_ == 0) {
            const auto now = Clock::now();
            if (now < deadline_) continue;
            const uint64_t budget_ns = static_cast<uint64_t>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(budget_).count());
            const uint64_t cur_cpu = query_thread_cpu_ns(lua_thread_);
            const uint64_t base_cpu = start_cpu_ns_ + host_cpu_ns_;
            const uint64_t cpu_used = (!lua_thread_ || cur_cpu <= base_cpu)
                ? (lua_thread_ ? 0ULL : budget_ns)
                : (cur_cpu - base_cpu);
            if (now >= hard_deadline_ || cpu_used >= budget_ns) {
                active_->expired = true;
                // This is the ONLY Lua operation on this thread. Upstream documents
                // it as asynchronous; CHECKHOOK causes compiled loops to exit too.
                // Holding mutex_ prevents disarm/close from racing this operation.
                lua_sethook(active_->L, stop_hook, LUA_MASKCALL | LUA_MASKRET | LUA_MASKCOUNT, 1);
            } else {
                const uint64_t rem_ns = budget_ns - cpu_used;
                const auto rem = (std::max)(
                    std::chrono::milliseconds(5),
                    std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::nanoseconds(rem_ns) + std::chrono::nanoseconds(999999)));
                deadline_ = (std::min)(now + rem, hard_deadline_);
            }
        }
    }
}

void* Script::allocate(void* ud, void* ptr, std::size_t old_size, std::size_t new_size) {
    auto& s = *static_cast<Script*>(ud);
    if (!ptr) old_size = 0; // Lua may use osize as a type tag on a new allocation.
    if (!new_size) { std::free(ptr); s.memory -= old_size; return nullptr; }
    const auto retained = s.memory - old_size;
    if (new_size > s.owner.limits.memory_bytes - retained) { s.memory_failed = true; return nullptr; }
    void* result = std::realloc(ptr, new_size);
    if (!result) { s.memory_failed = true; return nullptr; }
    s.memory = retained + new_size;
    s.peak = (std::max)(s.peak, s.memory);
    return result;
}
namespace {
void report_script_feature(const Script& s, bool on, const std::string& reason) noexcept;
} // namespace
Script::~Script() { stop(false); }
void Script::stop(bool unload) {
    if (stopping) return;
    stopping = true;
    owner.policies->release(this); // revoke before on_unload, queued work or Lua teardown
    if (cosave && cosave_handle) cosave->unregister_data(owner.api.self, cosave_handle);
    cosave_handle = 0; cosave = nullptr; save_values.clear();
    if (unload && L && state == "on") call(LUA_REFNIL);
    for (const auto& key : hotkeys) if (key.token && hotkey_service)
        hotkey_service->remove(owner.api.self, key.token);
    hotkeys.clear(); hotkey_service = nullptr;
    for (uint32_t type = 1; type < subscriptions.size(); ++type) {
        if (subscriptions[type]) owner.api.unsubscribe(owner.api.self, type, receiver);
        subscriptions[type] = false;
    }
    // Unsubscribe is also the cross-thread barrier during Host destruction.
    // Event receivers must finish reading the generation before it changes.
    ++generation;
    ++snapshot_generation;
    snapshot_identity = {};
    {
        std::lock_guard<std::mutex> lock(owner.queue_mutex);
        auto& queue = owner.queue;
        queue.erase(std::remove_if(queue.begin(), queue.end(), [&](const auto& p) { return p.script == this; }), queue.end());
        queued_events = 0;
        keys_lost = false;
    }
    auto& work = owner.work;
    work.erase(std::remove_if(work.begin(), work.end(), [&](const auto& w) { return w.script == this; }), work.end());
    for (auto& w : owner.ready_work) if (w.script == this) w.handle_id = 0;
    callbacks.clear(); timers.clear(); queued_timers = 0;
    finalizers.clear();
    for (auto& r : rules) r.hook.reset();  // unhook first; blocks stay with CDAL's retained callbacks
    if (owner.clock_owner == this) {  // the game's clocks return to their real rate (no jump)
        std::string why;
        if (owner.requirements.clock_rate && !owner.requirements.clock_rate(owner.requirements.user, 1.0, why))
            owner.log(BSX_LOG_WARN, "[" + folder + "] clock rate reset failed: " + why);
        owner.clock_owner = nullptr; owner.clock_factor = 1.0;
        owner.clock_paused = false; owner.clock_paused_factor = 1.0;
    }
    cleanup_bus(*this);
    cleanup_ui(*this);
    cleanup_audio(*this);
    cleanup_tweens(*this);
    cleanup_gameplay_tweaks(*this);
    cleanup_stat_bonuses(*this);
    cleanup_game_hooks(*this);
    cleanup_item_tweaks(*this);
    cleanup_store_tweaks(*this);
    cleanup_buff_tweaks(*this);
    cleanup_craft_tool_tweaks(*this);
    cleanup_recipe_tweaks(*this);
    cleanup_sublevel_cap_tweaks(*this);
    cleanup_char_scale_tweaks(*this);
    cleanup_minigame_ban_days_tweaks(*this);
    cleanup_weather_tweaks(*this);
    cleanup_dof_tweaks(*this);
    cleanup_part_vis_tweaks(*this);
    cleanup_input_capture(*this);
    cleanup_appearance_preset(*this);
    cleanup_script_hud_overrides(*this);
    cleanup_script_pacified_actors(*this);
    cleanup_script_spawns(*this, true);
    cleanup_script_photo(*this);
    cleanup_i18n(*this);
    if (!vfx_handles.empty() && owner.requirements.vfx_stop_handles) {
        std::vector<uint64_t> ids(vfx_handles.begin(), vfx_handles.end());
        owner.requirements.vfx_stop_handles(owner.requirements.user, ids, 0.0f);
    }
    vfx_handles.clear();
    owner.bus_queue.erase(std::remove_if(owner.bus_queue.begin(), owner.bus_queue.end(),
        [&](const auto& m) { return m.sender == this; }), owner.bus_queue.end());
    if (L) { close_lua(*this); L = nullptr; }
    rules.clear();
    cells.reset();
    patches.clear();
    native_allowed = false;
    directory.reset(); data.reset(); packs.clear(); config.clear(); config_dirty.clear();
    has_tweaks_json_snapshot = false; tweaks_json_snapshot.clear();
    locale_files.clear(); locale_snapshot = false; localized_name.clear();
    last_required_ids.clear();
    {
        std::lock_guard<std::mutex> lock(g_lifecycle_mutex);
        auto it = g_lifecycle_states.find(&owner);
        if (it != g_lifecycle_states.end()) it->second.paused_world_ready.erase(this);
    }
    paused.store(false, std::memory_order_relaxed);
    stopping = false;
}
void Script::off(std::string why) {
    set_state("off: " + why);
    if (why.find("native tier not approved") == std::string::npos)
        record_error(why, "disabled until reload");
    else owner.log(BSX_LOG_WARN, "[" + folder + "] " + state);
    report_script_feature(*this, false, why);
    stop(false);
}
void Script::record_error(const std::string& why, const char* outcome) {
    if (error_count != UINT64_MAX) ++error_count;
    last_error = why.substr(0, 768);
    last_error += "\n";
    last_error += traceback[0] ? traceback.data() :
        "main.lua:0 (location unavailable); stack traceback: unavailable at load/native boundary";
    last_error.resize((std::min)(last_error.size(), std::size_t(1700)));
    const bool disabled = std::strcmp(outcome, "disabled until reload") == 0;
    owner.log(why.find("unknown key") == std::string::npos ? BSX_LOG_ERROR : BSX_LOG_WARN,
        "[" + folder + "] " + manifest.name + ": " + outcome + "; " + (disabled ? "off: " : "") + last_error);
}
bsx_result Script::subscribe(uint32_t type) {
    if (stopping) return BSX_E_ARGS;
    if (type == BSX_EVENT_ZONE_CHANGED || type == BSX_EVENT_WEATHER_CHANGED ||
        type == BSX_EVENT_WEAPON_DRAW || type == BSX_EVENT_LANGUAGE_CHANGED ||
        type == BSX_EVENT_CHARACTER_CHANGED)
        return BSX_OK;
    if (type >= BSX_EVENT_WAVE21_FIRST && type <= BSX_EVENT_WAVE21_LAST) {
        if (owner.requirements.enable_wave21_event) {
            const auto kind = static_cast<Wave21EventKind>(type - BSX_EVENT_WAVE21_FIRST + 1);
            std::string err;
            if (!owner.requirements.enable_wave21_event(owner.requirements.user, kind, err) && !err.empty()) {
                owner.log(BSX_LOG_WARN, std::string("Wave 21 observer notice: ") + err);
            }
        }
        return BSX_OK;
    }
    if (type >= BSX_EVENT_API8_FIRST && type <= BSX_EVENT_API8_LAST) {
        if (owner.requirements.enable_wave21_event) {
            const auto kind = static_cast<Wave21EventKind>(11u + (type - BSX_EVENT_API8_FIRST));
            std::string err;
            if (!owner.requirements.enable_wave21_event(owner.requirements.user, kind, err) && !err.empty()) {
                owner.log(BSX_LOG_WARN, std::string("API 8 observer notice: ") + err);
            }
        }
        return BSX_OK;
    }
    if (type == BSX_EVENT_GAMEPAD) {
        if (subscriptions[BSX_EVENT_KEY]) return BSX_OK;
        const auto result = owner.api.subscribe(owner.api.self, BSX_EVENT_KEY, receiver, this);
        if (result == BSX_OK) subscriptions[BSX_EVENT_KEY] = true;
        return result;
    }
    if (type >= subscriptions.size()) return BSX_E_ARGS;
    if (type == BSX_EVENT_FRAME || subscriptions[type]) return BSX_OK;
    const auto result = owner.api.subscribe(owner.api.self, type, receiver, this);
    if (result == BSX_OK) subscriptions[type] = true;
    return result;
}
std::size_t Script::active_callbacks() const noexcept {
    std::size_t total = 0;
    for (const auto& cb : callbacks) if (cb.active) ++total;
    for (const auto& hk : hotkeys) if (hk.active) ++total;
    return total;
}
bool Script::is_handle_active(HandleRef::Kind kind, uint64_t id) const noexcept {
    if (stopping) return false;
    switch (kind) {
    case HandleRef::cb_event:
        for (const auto& cb : callbacks) if (cb.active && cb.id == id) return true;
        return false;
    case HandleRef::cb_hotkey:
        for (const auto& hk : hotkeys) if (hk.active && hk.id == id) return true;
        return false;
    case HandleRef::cb_timer:
        if (running_timer_id == id && !running_timer_cancelled) return true;
        for (const auto& t : timers) if (t.id == id) return true;
        for (const auto& w : owner.work) if (w.script == this && w.generation == generation && w.handle_id == id) return true;
        for (const auto& w : owner.ready_work) if (w.script == this && w.generation == generation && w.handle_id == id) return true;
        return false;
    case HandleRef::cb_bus_sub:
    case HandleRef::cb_bus_provider:
    case HandleRef::cb_mod_export:
        return is_bus_handle_active(*this, kind, id);
    case HandleRef::cb_tween:
        return is_tween_handle_active(*this, id);
    case HandleRef::cb_audio:
        return is_audio_handle_active(*this, id);
    }
    return false;
}
bool Script::cancel_handle(HandleRef::Kind kind, uint64_t id) {
    if (stopping) return false;
    switch (kind) {
    case HandleRef::cb_event:
        for (auto& cb : callbacks) {
            if (cb.active && cb.id == id) {
                cb.active = false;
                if (L && cb.ref != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, cb.ref);
                cb.ref = LUA_NOREF;
                if (emit_depth == 0) {
                    callbacks.erase(std::remove_if(callbacks.begin(), callbacks.end(),
                        [](const Callback& c) { return !c.active; }), callbacks.end());
                }
                return true;
            }
        }
        return false;
    case HandleRef::cb_hotkey:
        for (auto& hk : hotkeys) {
            if (hk.active && hk.id == id) {
                hk.active = false;
                if (hk.token && hotkey_service) hotkey_service->remove(owner.api.self, hk.token);
                hk.token = 0;
                if (L && hk.ref != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, hk.ref);
                hk.ref = LUA_NOREF;
                {
                    std::lock_guard<std::mutex> lock(owner.queue_mutex);
                    owner.queue.erase(std::remove_if(owner.queue.begin(), owner.queue.end(),
                        [&](const auto& p) { return p.script == this && p.handle_id == id; }), owner.queue.end());
                }
                return true;
            }
        }
        return false;
    case HandleRef::cb_timer:
        if (running_timer_id == id) {
            running_timer_cancelled = true;
            return true;
        }
        for (auto it = timers.begin(); it != timers.end(); ++it) {
            if (it->id == id) {
                if (L && it->ref != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, it->ref);
                timers.erase(it);
                return true;
            }
        }
        for (auto it = owner.work.begin(); it != owner.work.end(); ++it) {
            if (it->script == this && it->generation == generation && it->handle_id == id) {
                if (L && it->ref != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, it->ref);
                if (queued_timers > 0) --queued_timers;
                owner.work.erase(it);
                return true;
            }
        }
        for (auto& w : owner.ready_work) {
            if (w.script == this && w.generation == generation && w.handle_id == id) {
                w.handle_id = 0;
                if (L && w.ref != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, w.ref);
                if (queued_timers > 0) --queued_timers;
                return true;
            }
        }
        return false;
    case HandleRef::cb_bus_sub:
    case HandleRef::cb_bus_provider:
    case HandleRef::cb_mod_export:
        return cancel_bus_handle(*this, kind, id);
    case HandleRef::cb_tween:
        return cancel_tween_handle(*this, id);
    case HandleRef::cb_audio:
        return cancel_audio_handle(*this, id);
    }
    return false;
}
namespace {
struct ThreadCrashStack {
    char frames[16][192]{};
    std::size_t depth = 0;
};
thread_local ThreadCrashStack g_lua_crash_stack{};
struct CrashGuard {
    void (*fn)(const char*) noexcept;
    bool pushed = false;
    CrashGuard(void (*f)(const char*) noexcept, const char* subject, const char* phase = nullptr) noexcept : fn(f) {
        if (fn && g_lua_crash_stack.depth < std::size(g_lua_crash_stack.frames)) {
            char* dst = g_lua_crash_stack.frames[g_lua_crash_stack.depth++];
            if (phase && *phase)
                std::snprintf(dst, 192, "BSX.Lua:%s (%s)", subject ? subject : "", phase);
            else
                std::snprintf(dst, 192, "BSX.Lua:%s", subject ? subject : "");
            pushed = true;
            fn(dst);
        }
    }
    ~CrashGuard() {
        if (fn && pushed && g_lua_crash_stack.depth > 0) {
            --g_lua_crash_stack.depth;
            fn(g_lua_crash_stack.depth > 0 ? g_lua_crash_stack.frames[g_lua_crash_stack.depth - 1] : nullptr);
        }
    }
    CrashGuard(const CrashGuard&) = delete;
    CrashGuard& operator=(const CrashGuard&) = delete;
};
const char* lua_event_phase(uint32_t type) noexcept {
    switch (type) {
    case BSX_EVENT_PLUGINS_LOADED: return "plugins_loaded";
    case BSX_EVENT_FRAME: return "frame";
    case BSX_EVENT_SAVE_LOAD: return "save_load";
    case BSX_EVENT_EQUIP: return "equip";
    case BSX_EVENT_UNEQUIP: return "unequip";
    case BSX_EVENT_SAVE_LOADED: return "save_loaded";
    case BSX_EVENT_EQUIP_APPLIED: return "equip_applied";
    case BSX_EVENT_UNEQUIP_APPLIED: return "unequip_applied";
    case BSX_EVENT_WORLD_READY: return "world_ready";
    case BSX_EVENT_TITLE_SCREEN: return "title_screen";
    case BSX_EVENT_LOAD_REQUEST: return "load_request";
    case BSX_EVENT_WEAPON_SWAP: return "weapon_swap";
    case BSX_EVENT_QUICK_SLOT_USE: return "quick_slot_use";
    case BSX_EVENT_MOVIE: return "movie";
    case BSX_EVENT_BATTLE_STATE: return "battle_state";
    case BSX_EVENT_STAT_CHANGE: return "stat_change";
    case BSX_EVENT_KEY: return "key";
    case BSX_EVENT_HIT: return "hit";
    case BSX_EVENT_DEATH: return "death";
    case BSX_EVENT_REVIVE: return "revive";
    case BSX_EVENT_ZONE_CHANGED: return "zone_changed";
    case BSX_EVENT_WEATHER_CHANGED: return "weather_changed";
    case BSX_EVENT_WEAPON_DRAW: return "weapon_draw";
    case BSX_EVENT_COMBAT_DAMAGE: return "combat_damage";
    case BSX_EVENT_ATTACK_HIT: return "attack_hit";
    case BSX_EVENT_KILL: return "kill";
    case BSX_EVENT_JUST_ACTION: return "just_action";
    case BSX_EVENT_GROGGY_CHANGED: return "groggy_changed";
    case BSX_EVENT_BUFF_APPLIED: return "buff_applied";
    case BSX_EVENT_BUFF_REMOVED: return "buff_removed";
    case BSX_EVENT_INTERACTION_REQUEST: return "interaction_request";
    case BSX_EVENT_INTERACTION_RECEIVED: return "interaction_received";
    case BSX_EVENT_INTERACTION_RESULT: return "interaction_result";
    case BSX_EVENT_LANGUAGE_CHANGED: return "language_changed";
    case BSX_EVENT_CHARACTER_CHANGED: return "character_changed";
    default: return "event";
    }
}
void report_script_feature(const Script& s, bool on, const std::string& reason) noexcept {
    if (!s.owner.requirements.report_feature || s.console || s.folder == "__studio_preview__") return;
    try {
        const std::string owner = s.manifest.name.empty() ? s.folder : s.manifest.name;
        const std::string feature = "script:" + s.folder;
        const std::vector<std::string>* ids = !s.last_required_ids.empty()
            ? &s.last_required_ids
            : (!s.manifest.ids.empty() ? &s.manifest.ids : nullptr);
        s.owner.requirements.report_feature(
            s.owner.requirements.user, owner.c_str(), feature.c_str(),
            on, on ? nullptr : reason.c_str(), ids);
    } catch (...) {}
}
} // namespace
bool Script::call(int ref, const Event* event, bool keep_ref) {
    traceback[0] = 0;
    const char* phase = event ? lua_event_phase(event->type)
                              : (ref == LUA_REFNIL ? "on_unload"
                                 : (ref == LUA_NOREF ? "load"
                                    : (console && ref == console_chunk_ref ? "console" : "callback")));
    CrashGuard crash_guard(owner.requirements.set_crash_context, folder.c_str(), phase);
    struct ActiveGuard { bool& f; bool prev; ActiveGuard(bool& v) : f(v), prev(v) { f = true; } ~ActiveGuard() { f = prev; } } active_guard(call_active);
    struct ElapsedGuard {
        std::chrono::nanoseconds& cur;
        std::chrono::nanoseconds prev;
        uint64_t& cpu_cur;
        uint64_t cpu_prev;
        ElapsedGuard(std::chrono::nanoseconds& e, uint64_t& c) noexcept
            : cur(e), prev(e), cpu_cur(c), cpu_prev(c) { cur = {}; cpu_cur = 0; }
        ~ElapsedGuard() { cur = prev; cpu_cur = cpu_prev; }
    } elapsed_guard(host_call_elapsed, host_call_cpu_ns);
    Invocation invocation{this, ref, event, nullptr, nullptr, keep_ref};
#ifdef _WIN32
    const uint64_t before_cpu = query_thread_cpu_ns(GetCurrentThread());
#else
    const uint64_t before_cpu = 0;
#endif
    const auto before = Clock::now();
    const auto saved = owner.watchdog.swap(*this, owner.limits.callback_time);
    int result = 0;
    {
        ReadScope reads(owner.read_query);
        result = native_allowed ? protected_lua_call(*this, invoke, &invocation)
                                : lua_cpcall(L, invoke, &invocation);
    }
    // LuaJIT suppresses hooks during GC. Native finalizers are queued there and
    // run here with the same callback deadline, after the collector has returned.
    const auto count = finalizers.size();
    for (std::size_t i = 0; i < count && !result && native_failure.empty() && !expired && !memory_failed; ++i) {
        Invocation finalizer{this, finalizers.front(), nullptr};
        finalizers.erase(finalizers.begin());
        ReadScope reads(owner.read_query);
        result = protected_lua_call(*this, invoke, &finalizer);
    }
    owner.watchdog.restore(saved);
#ifdef _WIN32
    const uint64_t after_cpu = query_thread_cpu_ns(GetCurrentThread());
#else
    const uint64_t after_cpu = 0;
#endif
    const auto wall = Clock::now() - before;
    const auto host_ns = std::chrono::duration_cast<Clock::duration>(host_call_elapsed);
    const auto script_time = wall > host_ns ? (wall - host_ns) : Clock::duration::zero();
    const uint64_t base_cpu = before_cpu + host_call_cpu_ns;
    const uint64_t script_cpu_ns = after_cpu > base_cpu ? (after_cpu - base_cpu) : 0ULL;
    const uint64_t budget_ns = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(owner.limits.callback_time).count());
    const auto wall_cap = preemption_wall_cap(owner.limits.callback_time);
    const bool timed_out = expired || script_time > wall_cap ||
                           (script_time > owner.limits.callback_time && script_cpu_ns >= budget_ns);
    last_ms = std::chrono::duration<double, std::milli>(wall).count();
    // A script cannot swallow a native fault with pcall/coroutine.resume. Close
    // only here, after returning across the LuaJIT boundary, never inside a binding.
    if (!native_failure.empty()) { off(native_failure); return false; }
    if (timed_out) {
        const double host_ms = std::chrono::duration<double, std::milli>(host_ns).count();
        const double script_ms = std::chrono::duration<double, std::milli>(script_time).count();
        const double cpu_ms = static_cast<double>(script_cpu_ns) / 1000000.0;
        owner.log(BSX_LOG_WARN,
                  "[" + folder + "] callback time limit exceeded (wall=" + std::to_string(last_ms) +
                  "ms script=" + std::to_string(script_ms) + "ms cpu=" + std::to_string(cpu_ms) +
                  "ms host_paused=" + std::to_string(host_ms) +
                  "ms budget=" + std::to_string(owner.limits.callback_time.count()) +
                  "ms cap=" + std::to_string(wall_cap.count()) + "ms expired=" +
                  std::string(expired ? "1" : "0") + ")");
        off("callback time limit exceeded"); return false;
    }
    if (memory_failed || result == LUA_ERRMEM) { off("memory cap reached"); return false; }
    if (result) {
        std::size_t length = 0;
        const char* msg = lua_type(L, -1) == LUA_TSTRING ? lua_tolstring(L, -1, &length) : nullptr;
        const auto message = msg ? std::string(msg, (std::min)(length, std::size_t(1024))) : "Lua error (non-string value)";
        if (console && ref == console_chunk_ref) {
            record_error(message, "chunk failed; console remains on");
            owner.console_line(last_error); lua_settop(L, 0); return false;
        }
        off(message);
        return false;
    }
    lua_settop(L, 0);
    return true;
}
bool Script::run_protected(lua_CFunction body, void* user, std::string* error_out) {
    traceback[0] = 0;
    CrashGuard crash_guard(owner.requirements.set_crash_context, folder.c_str(), "protected");
    struct ActiveGuard { bool& f; bool prev; ActiveGuard(bool& v) : f(v), prev(v) { f = true; } ~ActiveGuard() { f = prev; } } active_guard(call_active);
    struct ElapsedGuard {
        std::chrono::nanoseconds& cur;
        std::chrono::nanoseconds prev;
        uint64_t& cpu_cur;
        uint64_t cpu_prev;
        ElapsedGuard(std::chrono::nanoseconds& e, uint64_t& c) noexcept
            : cur(e), prev(e), cpu_cur(c), cpu_prev(c) { cur = {}; cpu_cur = 0; }
        ~ElapsedGuard() { cur = prev; cpu_cur = cpu_prev; }
    } elapsed_guard(host_call_elapsed, host_call_cpu_ns);
    Invocation invocation{this, LUA_NOREF, nullptr, body, user};
#ifdef _WIN32
    const uint64_t before_cpu = query_thread_cpu_ns(GetCurrentThread());
#else
    const uint64_t before_cpu = 0;
#endif
    const auto before = Clock::now();
    const auto saved = owner.watchdog.swap(*this, owner.limits.callback_time);
    int result = 0;
    {
        ReadScope reads(owner.read_query);
        result = native_allowed ? protected_lua_call(*this, invoke, &invocation)
                                : lua_cpcall(L, invoke, &invocation);
    }
    const auto count = finalizers.size();
    for (std::size_t i = 0; i < count && !result && native_failure.empty() && !expired && !memory_failed; ++i) {
        Invocation finalizer{this, finalizers.front(), nullptr};
        finalizers.erase(finalizers.begin());
        ReadScope reads(owner.read_query);
        result = protected_lua_call(*this, invoke, &finalizer);
    }
    owner.watchdog.restore(saved);
#ifdef _WIN32
    const uint64_t after_cpu = query_thread_cpu_ns(GetCurrentThread());
#else
    const uint64_t after_cpu = 0;
#endif
    const auto wall = Clock::now() - before;
    const auto host_ns = std::chrono::duration_cast<Clock::duration>(host_call_elapsed);
    const auto script_time = wall > host_ns ? (wall - host_ns) : Clock::duration::zero();
    const uint64_t base_cpu = before_cpu + host_call_cpu_ns;
    const uint64_t script_cpu_ns = after_cpu > base_cpu ? (after_cpu - base_cpu) : 0ULL;
    const uint64_t budget_ns = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(owner.limits.callback_time).count());
    const auto wall_cap = preemption_wall_cap(owner.limits.callback_time);
    const bool timed_out = expired || script_time > wall_cap ||
                           (script_time > owner.limits.callback_time && script_cpu_ns >= budget_ns);
    last_ms = std::chrono::duration<double, std::milli>(wall).count();
    const auto fail = [&](const std::string& msg) {
        if (error_out) *error_out = msg;
        off(msg);
        return false;
    };
    if (!native_failure.empty()) return fail(native_failure);
    if (timed_out) {
        const double host_ms = std::chrono::duration<double, std::milli>(host_ns).count();
        const double script_ms = std::chrono::duration<double, std::milli>(script_time).count();
        const double cpu_ms = static_cast<double>(script_cpu_ns) / 1000000.0;
        owner.log(BSX_LOG_WARN,
                  "[" + folder + "] callback time limit exceeded (wall=" + std::to_string(last_ms) +
                  "ms script=" + std::to_string(script_ms) + "ms cpu=" + std::to_string(cpu_ms) +
                  "ms host_paused=" + std::to_string(host_ms) +
                  "ms budget=" + std::to_string(owner.limits.callback_time.count()) +
                  "ms cap=" + std::to_string(wall_cap.count()) + "ms expired=" +
                  std::string(expired ? "1" : "0") + ")");
        return fail("callback time limit exceeded");
    }
    if (memory_failed || result == LUA_ERRMEM) return fail("memory cap reached");
    if (result) {
        std::size_t length = 0;
        const char* msg = lua_type(L, -1) == LUA_TSTRING ? lua_tolstring(L, -1, &length) : nullptr;
        const auto message = msg ? std::string(msg, (std::min)(length, std::size_t(1024))) : "Lua error (non-string value)";
        return fail(message);
    }
    lua_settop(L, 0);
    return true;
}

Limits configured_limits(const bsx_interface& api) {
    Limits limits;
    if (!api.config_int) return limits;
    const auto ms = api.config_int(api.self, "Lua", "TimeBudgetMs", 50);
    const auto mb = api.config_int(api.self, "Lua", "MaxScriptMemoryMB", 64);
    const auto reload = api.config_int(api.self, "Lua", "HotReload", 1);
    const auto snap = api.config_int(api.self, "Lua", "SnapshotProvider", 1);
    const auto server_cmd = api.config_int(api.self, "Lua", "ServerCommands", 0);
    const auto dev = api.config_int(api.self, "Lua", "DevMode", 0);
    if (ms >= 1 && ms <= 2000) limits.callback_time = std::chrono::milliseconds(ms);
    if (mb >= 1 && mb <= 64) limits.memory_bytes = static_cast<std::size_t>(mb) * 1024 * 1024;
    if (reload == 0 || reload == 1) limits.hot_reload = reload != 0;
    if (snap == 0 || snap == 1) limits.snapshot_provider = snap != 0;
    if (server_cmd == 0 || server_cmd == 1) limits.server_commands = server_cmd != 0;
    if (dev == 0 || dev == 1) limits.dev_mode = dev != 0;
    return limits;
}
namespace {
constexpr std::array<uint32_t, 8> snapshot_state_events = {
    BSX_EVENT_WORLD_READY, BSX_EVENT_SAVE_LOAD, BSX_EVENT_TITLE_SCREEN, BSX_EVENT_LOAD_REQUEST,
    BSX_EVENT_MOVIE, BSX_EVENT_MOVIE_AFTER, BSX_EVENT_BATTLE_STATE, BSX_EVENT_BATTLE_STATE_AFTER};
constexpr std::array<uint32_t, 13> spy_extra_events = {
    BSX_EVENT_PLUGINS_LOADED, BSX_EVENT_SAVE_LOADED, BSX_EVENT_EQUIP, BSX_EVENT_UNEQUIP,
    BSX_EVENT_EQUIP_APPLIED, BSX_EVENT_UNEQUIP_APPLIED, BSX_EVENT_WEAPON_SWAP, BSX_EVENT_QUICK_SLOT_USE,
    BSX_EVENT_STAT_CHANGE, BSX_EVENT_KEY, BSX_EVENT_HIT, BSX_EVENT_DEATH, BSX_EVENT_REVIVE};

const char* spy_event_name(uint32_t type) noexcept {
    switch (type) {
    case BSX_EVENT_PLUGINS_LOADED: return "plugins_loaded";
    case BSX_EVENT_FRAME: return "frame";
    case BSX_EVENT_SAVE_LOAD: return "save_load";
    case BSX_EVENT_EQUIP: return "equip";
    case BSX_EVENT_UNEQUIP: return "unequip";
    case BSX_EVENT_SAVE_LOADED: return "save_loaded";
    case BSX_EVENT_EQUIP_APPLIED: return "equip_applied";
    case BSX_EVENT_UNEQUIP_APPLIED: return "unequip_applied";
    case BSX_EVENT_WORLD_READY: return "world_ready";
    case BSX_EVENT_TITLE_SCREEN: return "title_screen";
    case BSX_EVENT_LOAD_REQUEST: return "load_request";
    case BSX_EVENT_WEAPON_SWAP: return "weapon_swap";
    case BSX_EVENT_QUICK_SLOT_USE: return "quick_slot_use";
    case BSX_EVENT_MOVIE: return "movie";
    case BSX_EVENT_BATTLE_STATE: return "battle_state";
    case BSX_EVENT_STAT_CHANGE: return "stat_change";
    case BSX_EVENT_SAVE_LOAD_AFTER: return "save_load_after";
    case BSX_EVENT_EQUIP_AFTER: return "equip_after";
    case BSX_EVENT_UNEQUIP_AFTER: return "unequip_after";
    case BSX_EVENT_LOAD_REQUEST_AFTER: return "load_request_after";
    case BSX_EVENT_WEAPON_SWAP_AFTER: return "weapon_swap_after";
    case BSX_EVENT_QUICK_SLOT_USE_AFTER: return "quick_slot_use_after";
    case BSX_EVENT_MOVIE_AFTER: return "movie_after";
    case BSX_EVENT_BATTLE_STATE_AFTER: return "battle_state_after";
    case BSX_EVENT_KEY: return "key";
    case BSX_EVENT_GAMEPAD: return "gamepad";
    case BSX_EVENT_HIT: return "hit";
    case BSX_EVENT_DEATH: return "death";
    case BSX_EVENT_REVIVE: return "revive";
    case BSX_EVENT_ZONE_CHANGED: return "zone_changed";
    case BSX_EVENT_WEATHER_CHANGED: return "weather_changed";
    case BSX_EVENT_FISHING_RESULT: return "fishing_result";
    case BSX_EVENT_LOOT_PICKUP: return "loot_pickup";
    case BSX_EVENT_SKILL_LEARNED: return "skill_learned";
    case BSX_EVENT_SKILL_RESET: return "skill_reset";
    case BSX_EVENT_PET_SUMMONED: return "pet_summoned";
    case BSX_EVENT_QUEST_DIALOGUE: return "quest_dialogue";
    case BSX_EVENT_JOURNAL_UNLOCKED: return "journal_unlocked";
    case BSX_EVENT_MINIGAME_RECORD: return "minigame_record";
    case BSX_EVENT_BOSS_RUSH_EVENT: return "boss_rush_event";
    case BSX_EVENT_COMBAT_DAMAGE: return "combat_damage";
    case BSX_EVENT_WEAPON_DRAW: return "weapon_draw";
    case BSX_EVENT_ATTACK_HIT: return "attack_hit";
    case BSX_EVENT_KILL: return "kill";
    case BSX_EVENT_JUST_ACTION: return "just_action";
    case BSX_EVENT_GROGGY_CHANGED: return "groggy_changed";
    case BSX_EVENT_BUFF_APPLIED: return "buff_applied";
    case BSX_EVENT_BUFF_REMOVED: return "buff_removed";
    case BSX_EVENT_INTERACTION_REQUEST: return "interaction_request";
    case BSX_EVENT_INTERACTION_RECEIVED: return "interaction_received";
    case BSX_EVENT_INTERACTION_RESULT: return "interaction_result";
    case BSX_EVENT_LANGUAGE_CHANGED: return "language_changed";
    case BSX_EVENT_CHARACTER_CHANGED: return "character_changed";
    default: return nullptr;
    }
}

std::string format_event_spy_summary(const Event& ev) {
    char buf[192]{};
    switch (ev.type) {
    case BSX_EVENT_WORLD_READY:
        std::snprintf(buf, sizeof buf, "follows_save=%s", ev.follows_save ? "true" : "false");
        return buf;
    case BSX_EVENT_SAVE_LOAD:
    case BSX_EVENT_SAVE_LOADED:
    case BSX_EVENT_LOAD_REQUEST:
    case BSX_EVENT_SAVE_LOAD_AFTER:
    case BSX_EVENT_LOAD_REQUEST_AFTER:
        std::snprintf(buf, sizeof buf, "arg=%u stage=%u", ev.argument, unsigned(ev.stage));
        return buf;
    case BSX_EVENT_BATTLE_STATE:
    case BSX_EVENT_BATTLE_STATE_AFTER:
        std::snprintf(buf, sizeof buf, "in_battle=%s", ev.stage ? "true" : "false");
        return buf;
    case BSX_EVENT_EQUIP:
    case BSX_EVENT_UNEQUIP:
    case BSX_EVENT_EQUIP_AFTER:
    case BSX_EVENT_UNEQUIP_AFTER:
        std::snprintf(buf, sizeof buf, "bucket=%u idx=%u tag=%u", unsigned(ev.bucket), unsigned(ev.index),
                      unsigned(ev.tag));
        return buf;
    case BSX_EVENT_EQUIP_APPLIED:
    case BSX_EVENT_UNEQUIP_APPLIED:
        std::snprintf(buf, sizeof buf, "row=%u tag=%u count=%lld", unsigned(ev.row), unsigned(ev.tag),
                      static_cast<long long>(ev.count));
        return buf;
    case BSX_EVENT_WEAPON_SWAP:
    case BSX_EVENT_WEAPON_SWAP_AFTER:
        std::snprintf(buf, sizeof buf, "slot1=%u slot2=%u", unsigned(ev.bucket), unsigned(ev.index));
        return buf;
    case BSX_EVENT_QUICK_SLOT_USE:
    case BSX_EVENT_QUICK_SLOT_USE_AFTER:
        std::snprintf(buf, sizeof buf, "storage=%u idx=%u key=%llu", unsigned(ev.bucket), unsigned(ev.index),
                      static_cast<unsigned long long>(ev.key));
        return buf;
    case BSX_EVENT_STAT_CHANGE:
        std::snprintf(buf, sizeof buf, "stat_id=%u delta=%lld src=%u", unsigned(ev.tag),
                      static_cast<long long>(ev.count), ev.cause);
        return buf;
    case BSX_EVENT_HIT:
    case BSX_EVENT_DEATH:
    case BSX_EVENT_REVIVE:
        std::snprintf(buf, sizeof buf, "actor=%u other=%u skill=%u delta=%lld", ev.actor_key, ev.other_key,
                      ev.skill_key, static_cast<long long>(ev.count));
        return buf;
    case BSX_EVENT_KEY:
        std::snprintf(buf, sizeof buf, "vk=%u down=%s", ev.keyboard.virtual_key,
                      ev.keyboard.down ? "true" : "false");
        return buf;
    case BSX_EVENT_GAMEPAD:
        std::snprintf(buf, sizeof buf, "vk=%u pad=%u down=%s", ev.keyboard.virtual_key,
                      ev.keyboard.scan_code, ev.keyboard.down ? "true" : "false");
        return buf;
    case BSX_EVENT_ZONE_CHANGED:
        std::snprintf(buf, sizeof buf, "safe=%s town=%s", ev.cur_bool0 ? "true" : "false",
                      ev.cur_bool1 ? "true" : "false");
        return buf;
    case BSX_EVENT_LANGUAGE_CHANGED:
        std::snprintf(buf, sizeof buf, "%s -> %s", ev.sub_text.data(), ev.tag_text.data());
        return buf;
    case BSX_EVENT_CHARACTER_CHANGED:
        std::snprintf(buf, sizeof buf, "row=%u(key=%u) -> row=%u(key=%u) load=%s",
                      unsigned(ev.row), ev.other_key, unsigned(ev.tag), ev.actor_key,
                      ev.cur_bool1 ? "true" : "false");
        return buf;
    case BSX_EVENT_WEATHER_CHANGED:
        std::snprintf(buf, sizeof buf, "mask=0x%X precip=%.2f", ev.argument, ev.precipitation);
        return buf;
    case BSX_EVENT_FISHING_RESULT:
        std::snprintf(buf, sizeof buf, "matched=%s actor=%u cat=%u", ev.cur_bool0 ? "true" : "false",
                      ev.actor_key, ev.other_key);
        return buf;
    case BSX_EVENT_LOOT_PICKUP:
        std::snprintf(buf, sizeof buf, "kind=%s actor=%u inter=%u res=%d",
                      ev.tag_text.data(), ev.actor_key, ev.other_key, ev.request_result);
        return buf;
    case BSX_EVENT_SKILL_LEARNED:
        std::snprintf(buf, sizeof buf, "skill=%u lvl=%lld rsn=%u res=%d",
                      ev.skill_key, static_cast<long long>(ev.count), unsigned(ev.stage), ev.request_result);
        return buf;
    case BSX_EVENT_SKILL_RESET:
        std::snprintf(buf, sizeof buf, "cat=%u res=%d", unsigned(ev.stage), ev.request_result);
        return buf;
    case BSX_EVENT_PET_SUMMONED:
        std::snprintf(buf, sizeof buf, "action=%s merc=%llu actor=%u",
                      ev.tag_text.data(), static_cast<unsigned long long>(ev.key), ev.actor_key);
        return buf;
    case BSX_EVENT_QUEST_DIALOGUE:
        std::snprintf(buf, sizeof buf, "actor=%u dlg=%d/%d speaking=%s",
                      ev.actor_key, ev.signed_a, ev.signed_b, ev.cur_bool0 ? "true" : "false");
        return buf;
    case BSX_EVENT_JOURNAL_UNLOCKED:
        std::snprintf(buf, sizeof buf, "cnt=%lld key=%llu mode=%u clear=%s",
                      static_cast<long long>(ev.count), static_cast<unsigned long long>(ev.key),
                      unsigned(ev.stage), ev.cur_bool0 ? "true" : "false");
        return buf;
    case BSX_EVENT_MINIGAME_RECORD:
        std::snprintf(buf, sizeof buf, "key=%llu val=%.2f upd=%s",
                      static_cast<unsigned long long>(ev.key), ev.precipitation,
                      ev.cur_bool0 ? "true" : "false");
        return buf;
    case BSX_EVENT_BOSS_RUSH_EVENT:
        std::snprintf(buf, sizeof buf, "%s:%s r=%u/%u",
                      ev.tag_text.data(), ev.sub_text.data(), ev.argument, ev.cause);
        return buf;
    case BSX_EVENT_COMBAT_DAMAGE: {
        const char* rlm = (ev.argument & 8u) != 0 ? "srv" : ((ev.argument & 16u) != 0 ? "cli" : "unk");
        std::snprintf(buf, sizeof buf, "%s=%d tgt=%u src=%u (%s)",
                      (ev.argument & 4u) != 0 ? "heal" : "dmg",
                      ev.request_result, ev.actor_key, ev.other_key, rlm);
        return buf;
    }
    case BSX_EVENT_WEAPON_DRAW:
        std::snprintf(buf, sizeof buf, "drawn=%s", ev.cur_bool0 ? "true" : "false");
        return buf;
    case BSX_EVENT_ATTACK_HIT: {
        const char* rlm = (ev.argument & 8u) != 0 ? "srv" : ((ev.argument & 16u) != 0 ? "cli" : "unk");
        std::snprintf(buf, sizeof buf, "hit=%d tgt=%u atk=%u (%s)",
                      ev.request_result, ev.actor_key, ev.other_key, rlm);
        return buf;
    }
    case BSX_EVENT_KILL: {
        const char* rlm = (ev.argument & 8u) != 0 ? "srv" : ((ev.argument & 16u) != 0 ? "cli" : "unk");
        std::snprintf(buf, sizeof buf, "tgt=%u killer=%u overkill=%lld (%s)",
                      ev.actor_key, ev.other_key, static_cast<long long>(ev.count), rlm);
        return buf;
    }
    case BSX_EVENT_JUST_ACTION:
        std::snprintf(buf, sizeof buf, "%s late=%s r=%.2f",
                      ev.cur_bool0 ? "guard" : "evade", ev.cur_bool1 ? "true" : "false", ev.precipitation);
        return buf;
    case BSX_EVENT_GROGGY_CHANGED:
        std::snprintf(buf, sizeof buf, "actor=%u groggy=%s stack=%d amt=%d",
                      ev.actor_key, ev.cur_bool0 ? "true" : "false", ev.signed_b, ev.signed_a);
        return buf;
    case BSX_EVENT_BUFF_APPLIED:
    case BSX_EVENT_BUFF_REMOVED:
        std::snprintf(buf, sizeof buf, "actor=%u buff=%u skill=%u uid=%llu",
                      ev.actor_key, ev.argument, ev.skill_key, static_cast<unsigned long long>(ev.key >> 32));
        return buf;
    case BSX_EVENT_INTERACTION_REQUEST:
        std::snprintf(buf, sizeof buf, "actor=%u target=%u inter=%u route=%u",
                      ev.actor_key, ev.other_key, ev.skill_key, unsigned(ev.stage));
        return buf;
    case BSX_EVENT_INTERACTION_RECEIVED:
        std::snprintf(buf, sizeof buf, "actor=%u target=%u inter=%u route=%u status=%d",
                      ev.actor_key, ev.other_key, ev.skill_key, unsigned(ev.stage), ev.request_result);
        return buf;
    case BSX_EVENT_INTERACTION_RESULT:
        std::snprintf(buf, sizeof buf, "%s accepted=%s actor=%u target=%u inter=%u reason=%u status=%d",
                      ev.tag_text.data(), ev.cur_bool0 ? "true" : "false",
                      ev.actor_key, ev.other_key, ev.skill_key, ev.cause, ev.request_result);
        return buf;
    case BSX_EVENT_MOVIE:
    case BSX_EVENT_MOVIE_AFTER:
        return ev.path[0] ? std::string(ev.path.data()) : std::string("movie");
    default:
        return {};
    }
}
}
void DeferredSignal::receive(void* user) noexcept {
    auto& signal = *static_cast<DeferredSignal*>(user);
    // Retain through mutex destruction, even if the Host has already gone away.
    std::shared_ptr<DeferredSignal> keep;
    {
        std::lock_guard<std::mutex> lock(signal.mutex);
        keep = std::move(signal.pending);
        signal.ready = true;
    }
}
Runtime::Runtime(const bsx_interface& a, std::filesystem::path p, Requirements r, Limits l)
    : api(a), root(std::move(p)), requirements(r), limits(l) {
    queue.reserve(256);
    scripts.reserve(64);
    work.reserve(64 * callback_limit);
    audio = std::make_unique<AudioRuntime>();
    init_console_service();
    init_ui_service();
    init_approval_service();
    load_hook_overrides(*this);
    init_conflicts_service();
    init_bus_service();
    refresh_conflicts_snapshot(*this);
    init_settings_service();
    init_world_service();
    if (limits.memory_bytes < 1024 * 1024 || limits.memory_bytes > 64 * 1024 * 1024 ||
        limits.callback_time.count() <= 0 || limits.callback_time > std::chrono::seconds(2) ||
        limits.disk_bytes > 4 * 1024 * 1024) throw std::invalid_argument("invalid Lua host limits");
}
Runtime::~Runtime() {
    if (dev_bridge) {
        dev_bridge->stop();
        dev_bridge.reset();
    }
    revert_tweaks_preview(*this);
    if (limits.server_commands && requirements.reset_server_queue)
        requirements.reset_server_queue(requirements.user);
    if (requirements.reset_world_observers)
        requirements.reset_world_observers(requirements.user);
    if (started) {
        for (std::size_t i = 0; i < spy_extra_events.size(); ++i)
            if (spy_subscriptions[i]) api.unsubscribe(api.self, spy_extra_events[i], spy_receive);
        for (std::size_t i = 0; i < snapshot_state_events.size(); ++i)
            if (state_subscriptions[i]) api.unsubscribe(api.self, snapshot_state_events[i], state_receive);
        api.unsubscribe(api.self, BSX_EVENT_FRAME, receive);
    }
    {
        std::lock_guard<std::mutex> lock(g_weapon_draw_mutex);
        g_weapon_draw_states.erase(this);
    }
    {
        std::lock_guard<std::mutex> lock(g_lifecycle_mutex);
        g_lifecycle_states.erase(this);
    }
    watchdog.disarm(); stop_memory_trim_worker(*this); console.reset();
    // Script::stop consults other owners of shared photo and input state.
    // Remove each script before its destructor walks the remaining live ones.
    while (!scripts.empty()) {
        auto retiring = std::move(scripts.back());
        scripts.pop_back();
    }
    if (requirements.photo_shutdown) requirements.photo_shutdown(requirements.user);
}
void Runtime::log(bsx_log_level level, const std::string& msg) noexcept {
    try { if (api.log) api.log(api.self, level, msg.c_str()); } catch (...) {}
}
void Runtime::ensure_state_subscriptions() {
    if (!started || !api.subscribe) return;
    for (std::size_t i = 0; i < snapshot_state_events.size(); ++i) {
        if (!state_subscriptions[i] &&
            api.subscribe(api.self, snapshot_state_events[i], state_receive, this) == BSX_OK) {
            state_subscriptions[i] = true;
        }
    }
}
bool Runtime::start() {
    if (started) return true;
    if (api.api_version < 2 || api.struct_size < sizeof(bsx_interface) ||
        !api.subscribe || !api.log || !api.unsubscribe || !api.defer || !api.set_status) return false;
    started = api.subscribe(api.self, BSX_EVENT_FRAME, receive, this) == BSX_OK;
    if (started && (limits.snapshot_provider || limits.server_commands || limits.dev_mode)) {
        ensure_state_subscriptions();
    }
    if (started && limits.dev_mode) {
        for (std::size_t i = 0; i < spy_extra_events.size(); ++i) {
            if (!spy_subscriptions[i] && api.subscribe(api.self, spy_extra_events[i], spy_receive, this) == BSX_OK)
                spy_subscriptions[i] = true;
        }
        if (requirements.enable_wave21_event) {
            for (uint32_t k = 1; k <= 10; ++k) {
                std::string ignored;
                requirements.enable_wave21_event(requirements.user, static_cast<Wave21EventKind>(k), ignored);
            }
        }
    }
    if (started && limits.dev_mode && !dev_bridge) dev_bridge = start_dev_bridge(*this);
    return started;
}
void Runtime::record_event_spy(const Event& ev) noexcept {
    if (!limits.dev_mode || ev.type == BSX_EVENT_FRAME) return;
    const char* ename = spy_event_name(ev.type);
    if (!ename) return;
    try {
        EventSpyEntry entry;
        entry.event_type = ev.type;
        entry.name = ename;
        entry.summary = format_event_spy_summary(ev);
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - spy_epoch).count();
        entry.ts_ms = ms > 0 ? static_cast<uint64_t>(ms) : 0ULL;
        std::lock_guard<std::mutex> lock(event_spy_mutex);
        entry.seq = next_event_spy_seq++;
        if (event_spy_ring.size() >= event_spy_capacity) event_spy_ring.pop_front();
        event_spy_ring.push_back(std::move(entry));
    } catch (...) {}
}
void Runtime::spy_receive(uint32_t type, const void* data, void* user) noexcept {
    auto& r = *static_cast<Runtime*>(user);
    if (!r.limits.dev_mode || type == BSX_EVENT_FRAME) return;
    Event e;
    if (copy_event(type, data, e)) r.record_event_spy(e);
}
void Runtime::state_receive(uint32_t type, const void* data, void* user) noexcept {
    auto& r = *static_cast<Runtime*>(user);
    if (r.limits.dev_mode) {
        Event spy_ev;
        if (copy_event(type, data, spy_ev)) r.record_event_spy(spy_ev);
    }
    switch (type) {
    case BSX_EVENT_WORLD_READY:
        if (data) {
            const auto& w = *static_cast<const bsx_world_ready_event*>(data);
            if (w.struct_size >= sizeof(bsx_world_ready_event)) {
                r.world_generation.store(w.generation, std::memory_order_release);
                if (w.follows_save) r.reset_focused_character_baseline();
            }
        }
        r.world_ready.store(true, std::memory_order_release);
        break;
    case BSX_EVENT_SAVE_LOAD:
    case BSX_EVENT_TITLE_SCREEN:
    case BSX_EVENT_LOAD_REQUEST:
        r.world_ready.store(false, std::memory_order_release);
        r.world_generation.store(0, std::memory_order_release);
        if (type == BSX_EVENT_LOAD_REQUEST) {
            r.note_focused_character_load_request();
        } else {
            r.reset_focused_character_baseline();
        }
        ++r.world_epoch;
        {
            std::lock_guard<std::mutex> lock(r.ui_mutex);
            for (const auto& d : r.ui_draws) {
                if (d.script) d.script->draw_count = 0;
            }
            r.ui_draws.clear();
            r.ui_draws_published.clear();
        }
        r.tweaks_need_reapply.store(true, std::memory_order_release);
        r.vfx_world_left.store(true, std::memory_order_release);
        r.has_zone_obs = false;
        r.has_weather_obs = false;
        {
            std::lock_guard<std::mutex> lock(g_weapon_draw_mutex);
            auto& ws = g_weapon_draw_states[&r];
            ws.has_obs = false;
            ws.last_drawn = false;
        }
        {
            std::lock_guard<std::mutex> lock(g_lifecycle_mutex);
            auto it = g_lifecycle_states.find(&r);
            if (it != g_lifecycle_states.end()) it->second.paused_world_ready.clear();
        }
        r.movie_depth.store(0, std::memory_order_relaxed);
        r.has_battle.store(false, std::memory_order_relaxed);
        r.in_battle.store(false, std::memory_order_relaxed);
        if (r.limits.snapshot_provider && r.requirements.reset_map_marker)
            r.requirements.reset_map_marker(r.requirements.user);
        if (r.limits.server_commands && r.requirements.reset_server_queue)
            r.requirements.reset_server_queue(r.requirements.user);
        if (r.requirements.reset_world_observers)
            r.requirements.reset_world_observers(r.requirements.user);
        break;
    case BSX_EVENT_MOVIE:
        r.movie_depth.fetch_add(1, std::memory_order_relaxed);
        break;
    case BSX_EVENT_MOVIE_AFTER: {
        uint32_t cur = r.movie_depth.load(std::memory_order_relaxed);
        while (cur > 0 && !r.movie_depth.compare_exchange_weak(cur, cur - 1, std::memory_order_relaxed)) {}
        break;
    }
    case BSX_EVENT_BATTLE_STATE:
        if (data) {
            const auto& s = *static_cast<const bsx_battle_state_event*>(data);
            if (s.struct_size >= sizeof(bsx_battle_state_event)) {
                r.in_battle.store(s.in_battle != 0, std::memory_order_relaxed);
                r.has_battle.store(true, std::memory_order_relaxed);
            }
        }
        break;
    case BSX_EVENT_BATTLE_STATE_AFTER:
        if (data) {
            const auto& s = *static_cast<const bsx_battle_state_after_event*>(data);
            if (s.struct_size >= sizeof(bsx_battle_state_after_event)) {
                r.in_battle.store(s.in_battle != 0, std::memory_order_relaxed);
                r.has_battle.store(true, std::memory_order_relaxed);
            }
        }
        break;
    default: break;
    }
}
template<std::size_t Slot>
void Runtime::script_receive(uint32_t type, const void* data, void* user) noexcept {
    auto& s = *static_cast<Script*>(user);
    // Distinct machine functions are required: BSX unsubscribe matches fn, not user.
    if (s.slot != Slot) return;
    try {
        Event e;
        if (!copy_event(type, data, e)) return;
        if (type == BSX_EVENT_SAVE_LOAD || type == BSX_EVENT_SAVE_LOADED ||
            type == BSX_EVENT_LOAD_REQUEST || type == BSX_EVENT_TITLE_SCREEN ||
            type == BSX_EVENT_SAVE_LOAD_AFTER || type == BSX_EVENT_LOAD_REQUEST_AFTER)
            ++s.snapshot_generation;
        std::lock_guard<std::mutex> lock(s.owner.queue_mutex);
        if (s.queued_events < 256 && s.owner.queue.size() < s.owner.queue_global_cap) {
            s.owner.queue.push_back({&s, s.generation.load(std::memory_order_acquire), e});
            ++s.queued_events;
        } else if (type == BSX_EVENT_KEY) {
            if (s.owner.queue.size() >= s.owner.queue_global_cap) {
                s.owner.keys_lost = true;
            } else {
                s.keys_lost = true;
            }
        } else {
            ++s.dropped_events;
            ++s.owner.dropped_events_total;
            s.queue_overflow_warn = true;
        }
    } catch (...) { s.owner.log(BSX_LOG_ERROR, "Lua event copy failed"); }
}
void Runtime::receive(uint32_t type, const void* data, void* user) noexcept {
    auto& r = *static_cast<Runtime*>(user);
    try {
        Event e;
        if (!copy_event(type, data, e)) return;
        if (type != BSX_EVENT_FRAME) return;
        if (r.dispatching.test_and_set()) return;
        struct Clear { std::atomic_flag& flag; ~Clear() { flag.clear(); } } clear{r.dispatching};
        if (r.game_thread == std::thread::id{}) {
            r.game_thread = std::this_thread::get_id();
            r.game_thread_id.store(GetCurrentThreadId(), std::memory_order_release);
        }
        if (r.game_thread != std::this_thread::get_id()) return;
        r.frame(e);
    } catch (const std::exception& e) {
        r.log(BSX_LOG_ERROR, std::string("Lua host: ") + e.what());
        r.api.set_status(r.api.self, e.what());
    }
    catch (...) { r.log(BSX_LOG_ERROR, "Lua host: native failure"); }
}
void Runtime::hotkey_receive(uint32_t type, const void* data, void* user) noexcept {
    auto& key = *static_cast<Script::Hotkey*>(user);
    if (!key.active) return;
    auto& s = *key.script;
    try {
        Event e;
        if (type != BSX_EVENT_KEY || !copy_event(type, data, e)) return;
        std::lock_guard<std::mutex> lock(s.owner.queue_mutex);
        if (s.queued_events < 256 && s.owner.queue.size() < s.owner.queue_global_cap) {
            s.owner.queue.push_back({&s, s.generation.load(std::memory_order_acquire), e, key.ref, key.id});
            ++s.queued_events;
        } else if (s.owner.queue.size() >= s.owner.queue_global_cap) {
            s.owner.keys_lost = true;
        } else {
            s.keys_lost = true;
        }
    } catch (...) { s.owner.log(BSX_LOG_ERROR, "Lua hotkey copy failed"); }
}
namespace {
template<std::size_t... Slots>
auto receivers(std::index_sequence<Slots...>) {
    return std::array<bsx_event_fn, sizeof...(Slots)>{Runtime::script_receive<Slots>...};
}
const auto script_receivers = receivers(std::make_index_sequence<64>{});
}
static std::vector<std::pair<std::string, std::string>> script_load_order(
    std::vector<std::filesystem::path> folders) {
    std::sort(folders.begin(), folders.end());

    struct Node {
        std::filesystem::path path;
        std::string folder;
        std::vector<std::string> requires;
        std::string dep_error;
        bool added = false;
    };
    std::vector<Node> nodes;
    nodes.reserve(folders.size());
    std::map<std::string, std::size_t> by_folder;
    for (std::size_t i = 0; i < folders.size(); ++i) {
        Node n;
        n.path = folders[i];
        n.folder = folders[i].filename().u8string();
        try {
            if (safe_relative_path(n.folder)) {
                const Directory d(n.path);
                n.requires = parse_manifest(d.read("script.json", 65536)).requires;
            }
        } catch (...) {}
        by_folder.emplace(n.folder, i);
        nodes.push_back(std::move(n));
    }
    std::vector<int> indegree(nodes.size(), 0);
    std::vector<std::vector<std::size_t>> dependents(nodes.size());
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        for (const auto& dep : nodes[i].requires) {
            if (dep == nodes[i].folder) {
                if (nodes[i].dep_error.empty()) nodes[i].dep_error = "requires itself (" + dep + ")";
                continue;
            }
            const auto it = by_folder.find(dep);
            // Providers outside a reload batch may already be live. load()
            // checks every declared dependency against the complete registry.
            if (it == by_folder.end()) continue;
            dependents[it->second].push_back(i);
            ++indegree[i];
        }
    }
    std::vector<std::size_t> order;
    order.reserve(nodes.size());
    while (order.size() < nodes.size()) {
        std::size_t picked = nodes.size();
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            if (!nodes[i].added && indegree[i] == 0) { picked = i; break; }
        }
        if (picked == nodes.size()) break;
        nodes[picked].added = true;
        order.push_back(picked);
        for (const auto dep_idx : dependents[picked]) --indegree[dep_idx];
    }
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        if (!nodes[i].added) {
            if (nodes[i].dep_error.empty()) {
                nodes[i].dep_error = "dependency cycle in requires";
                if (!nodes[i].requires.empty()) nodes[i].dep_error += " involving '" + nodes[i].requires.front() + "'";
            }
            order.push_back(i);
        }
    }
    std::vector<std::pair<std::string, std::string>> result;
    for (const auto idx : order) result.emplace_back(nodes[idx].folder, nodes[idx].dep_error);
    return result;
}

void Runtime::discover() {
    CrashGuard host_ctx(requirements.set_crash_context, "host", "discover");
    discovered = true;
    sync_initial_locale(*this);
    if (!std::filesystem::exists(root)) return;
    Directory checked_root(root);
    std::vector<std::filesystem::path> folders;
    for (const auto& entry : std::filesystem::directory_iterator(root)) {
        if (folders.size() == 64) { log(BSX_LOG_WARN, "Lua script folder limit (64)"); break; }
        if (entry.is_directory()) folders.push_back(entry.path());
    }
    for (const auto& [folder, dep_error] : script_load_order(std::move(folders))) {
        auto next = std::make_unique<Script>(*this);
        next->slot = scripts.size(); next->receiver = script_receivers[next->slot];
        next->folder = folder;
        next->dep_error = dep_error;
        scripts.push_back(std::move(next));
        load(*scripts.back());
    }
    {
        std::lock_guard<std::mutex> lock(queue_mutex);
        queue_global_cap = (std::min)((std::max)(scripts.size(), std::size_t{1}) * std::size_t{256}, std::size_t{4096});
    }
}
void Runtime::load(Script& s) {
    CrashGuard host_ctx(requirements.set_crash_context, s.folder.c_str(), "load");
    try {
        if (s.L || !s.callbacks.empty() || !s.timers.empty() ||
            !s.hud_element_overrides.empty() || !s.hud_class_overrides.empty()) s.stop(false);
        static std::atomic<uint64_t> next_spawn_owner{1};
        s.spawn_owner = next_spawn_owner.fetch_add(1, std::memory_order_relaxed);
        s.spawned_actors = s.spawned_props = false;
        const auto folder = root / std::filesystem::u8path(s.folder);
        s.manifest = {}; s.set_state("pending"); s.paused.store(false, std::memory_order_relaxed); s.memory_failed = false; s.peak = 0;
        s.last_ms = 0; s.log_count = 0;
        s.changes_allowed = false; s.changes_note.clear(); s.native_failure.clear();
        s.pending_changes_sha256.clear();
        s.native_allowed = false;
        s.tweaks_json_attempted = false;
        s.has_tweaks_json_snapshot = false;
        s.tweaks_json_snapshot.clear();
        s.last_required_ids.clear();
        s.approval_lines.clear(); s.traceback[0] = 0;
        if (!safe_relative_path(s.folder)) throw std::runtime_error("unsafe script folder name");
        s.directory = std::make_unique<Directory>(folder);
        s.manifest = parse_manifest(s.directory->read("script.json", 65536));
        s.required_caps_mask = 0;
        s.missing_caps_mask = 0;
        s.caps_summary.clear();
        if (!s.dep_error.empty()) throw std::runtime_error(s.dep_error);
        for (const auto& dep : s.manifest.requires) {
            if (dep == s.folder) throw std::runtime_error("requires itself (" + dep + ")");
            const auto it = std::find_if(scripts.begin(), scripts.end(),
                [&](const auto& other) { return other && other->folder == dep; });
            if (it == scripts.end()) throw std::runtime_error("requires missing script '" + dep + "'");
            if ((*it)->state != "on") throw std::runtime_error("requires '" + dep + "' (" + (*it)->state + ")");
        }
        ScriptFiles files;
        bool snapshot = false;
        const auto file_bytes = [&](std::string name, bool optional = false) -> const std::string& {
            // Match the Windows file API's case-insensitive lookup while keeping
            // original spelling in the fingerprint (renames still change it).
            std::replace(name.begin(), name.end(), '\\', '/');
            for (const auto& [path, bytes] : files) if (_stricmp(path.c_str(), name.c_str()) == 0) return bytes;
            static const std::string empty;
            if (optional) return empty;
            throw std::runtime_error("missing static script file: " + name);
        };
        if (s.manifest.changes || s.manifest.native) {
            try {
                files = s.directory->changes_snapshot();
                snapshot = true;
            } catch (const std::exception&) {
                if (s.manifest.native) throw std::runtime_error("native tier not approved in BSX.Lua.dll.ini");
                s.changes_note = "cannot fingerprint static script files";
            }
        }
        // Manifest validation is not an optional approval check. Malformed or
        // unknown fields in the executed snapshot must still switch it off.
        if (snapshot) s.manifest = parse_manifest(file_bytes("script.json"));
        s.modules.clear();
        s.module_snapshot = snapshot;
        s.locale_files.clear();
        s.locale_snapshot = snapshot;
        s.localized_name.clear();
        if (snapshot)
            for (const auto& [path, bytes] : files) {
                std::string lower = path;
                for (auto& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                if (lower.size() > 4 && lower.compare(lower.size() - 4, 4, ".lua") == 0 && lower != "main.lua")
                    s.modules.emplace(std::move(lower), bytes);
                else if (lower.size() > 5 && lower.compare(lower.size() - 5, 5, ".json") == 0 &&
                         lower != "script.json" && lower != "tweaks.json" && bytes.size() <= string_limit)
                    s.locale_files.emplace(std::move(lower), bytes);
            }
        refresh_script_localized_name(s);
        if (snapshot && s.manifest.native) {
            const auto digest = changes_fingerprint(files);
            log(BSX_LOG_INFO, "[" + s.folder + "] native SHA-256: " + digest);
            char approved[65]{};
            const auto bytes = api.config_string ? api.config_string(api.self, "Native.SHA256", s.folder.c_str(),
                "", approved, sizeof approved) : 0;
            if (!api.config_int || api.config_int(api.self, "Native", s.folder.c_str(), 0) != 1 ||
                bytes != sizeof approved || digest != approved) {
                s.approval_lines = "waiting for approval; BSX/plugins/BSX.Lua.dll.ini:\n[Native]\n" +
                    s.folder + "=1\n[Native.SHA256]\n" + s.folder + "=" + digest;
            } else s.native_allowed = true;
        }
        if (snapshot && s.manifest.changes) {
            try {
                const auto digest = changes_fingerprint(files);
                log(BSX_LOG_INFO, "[" + s.folder + "] changes SHA-256: " + digest);
                bool session_approved = false;
                {
                    std::lock_guard<std::mutex> lock(approval_mutex);
                    const auto it = approved_changes_sha.find(s.folder);
                    session_approved = (it != approved_changes_sha.end() && it->second == digest);
                }
                char approved[65]{};
                const auto bytes = api.config_string ? api.config_string(api.self, "Changes.SHA256", s.folder.c_str(),
                    "", approved, sizeof approved) : 0;
                if (session_approved) {
                    s.changes_allowed = true;
                } else if (!api.config_int || api.config_int(api.self, "Changes", s.folder.c_str(), 0) != 1) {
                    s.changes_note = "changes not allowed in BSX.Lua.dll.ini";
                } else if (bytes != sizeof approved || digest != approved) {
                    s.changes_note = "changes approval hash missing or mismatched";
                } else {
                    s.changes_allowed = true;
                }
                if (!s.changes_allowed) {
                    s.pending_changes_sha256 = digest;
                    s.approval_lines +=
                        std::string(s.approval_lines.empty() ? "" : "\n") +
                        "waiting for changes approval (read-only if otherwise eligible); BSX/plugins/BSX.Lua.dll.ini:\n[Changes]\n" +
                        s.folder + "=1\n[Changes.SHA256]\n" + s.folder + "=" + digest;
                }
            } catch (const std::exception&) {
                s.changes_note = "cannot fingerprint static script files";
                s.changes_allowed = false;
            }
        }
        if (s.manifest.native && !s.native_allowed)
            throw std::runtime_error("native tier not approved in BSX.Lua.dll.ini");
        if (!s.manifest.ids.empty()) {
            // DefinitionTable::CachedRows stands for the definition reader in either table shape
            // (read_helpers.inc, RowShape): on game 2.05 and later it is RowEntries and Row instead.
            auto needed = s.manifest.ids;
            const auto rows = std::find(needed.begin(), needed.end(), "DefinitionTable::CachedRows");
            if (rows != needed.end() && requirements.value) {
                // Swap only when the 2.05 pair is there: otherwise keep CachedRows, so the script reports
                // that ID the way it always did.
                const auto has = [&](std::string_view name) {
                    try { return requirements.value(requirements.user, name).ok; } catch (...) { return false; }
                };
                if (!has("DefinitionTable::CachedRows") && has("DefinitionTable::RowEntries") && has("DefinitionEntry::Row")) {
                    *rows = "DefinitionTable::RowEntries";
                    needed.push_back("DefinitionEntry::Row");
                }
            }
            const auto row_name = std::find(needed.begin(), needed.end(), "DefinitionRow::InternalName");
            if (row_name != needed.end() && requirements.value) {
                const auto has = [&](std::string_view name) {
                    try { return requirements.value(requirements.user, name).ok; } catch (...) { return false; }
                };
                if (!has("DefinitionRow::InternalName") && has("DefinitionEntry::InternalName")) {
                    *row_name = "DefinitionEntry::InternalName";
                }
            }
            // ClientActor::GetCutsceneHandle (334) stands for the cutscene-handle reader
            // (cutscene_handle.hpp): from game build 1.0.0.3999 on it is the stage-reference path,
            // ending in ClientSequencerStageManager::GetCutsceneHandle (6324) under ReadLockScope::Acquire.
            const auto cut = std::find(needed.begin(), needed.end(), "ClientActor::GetCutsceneHandle");
            if (cut != needed.end() && requirements.address) {
                const auto has = [&](std::string_view name) {
                    try {
                        const auto a = requirements.address(requirements.user, name);
                        return a.value != 0 && (a.status == "resolved" || a.status == "verified");
                    } catch (...) { return false; }
                };
                // Swap only when the owner path is there, so a build with neither reports 334 as before.
                static constexpr const char* kOwnerPath[] = {
                    "ClientSequencerStageManager::GetCutsceneHandle", "ReadLockScope::Acquire",
                    "Actor::CallTransformSyncSlot40", "ClientTransformSyncActorComponent::StageRef_Release"};
                if (!has("ClientActor::GetCutsceneHandle") &&
                    std::all_of(std::begin(kOwnerPath), std::end(kOwnerPath), has)) {
                    *cut = kOwnerPath[0];
                    for (const char* name : kOwnerPath)
                        if (std::find(needed.begin(), needed.end(), name) == needed.end()) needed.push_back(name);
                }
            }
            s.last_required_ids = needed;
            auto missing = requirements.require_ids ? requirements.require_ids(requirements.user, needed) : needed.front();
            if (!missing.empty()) throw std::runtime_error("needs " + missing);
        }
        for (const auto& name : s.manifest.plugins)
            if (!api.is_loaded || !api.is_loaded(name.c_str())) throw std::runtime_error("needs plugin " + name);
        std::size_t pack_bytes = 0, pack_sites = 0;
        for (const auto& pack : s.manifest.packs) {
            try {
                if (!requirements.load_pack) throw std::runtime_error("pack adapter unavailable");
                s.directory->consume(pack, 4 * 1024 * 1024 - pack_bytes, [&](auto bytes, const auto& path) {
                    if (s.changes_allowed || s.native_allowed) {
                        bool matches = false;
                        try { matches = file_bytes(pack) == bytes; } catch (const std::exception&) {}
                        if (!matches) {
                            if (s.native_allowed) throw std::runtime_error("site pack differs from approved static files");
                            s.changes_allowed = false;
                            s.changes_note = "site pack differs from approved static files";
                        }
                    }
                    pack_bytes += bytes.size();
                    auto results = requirements.load_pack(requirements.user, bytes, path);
                    pack_sites += results.size();
                    if (pack_sites > 4096) throw std::runtime_error("site pack entry limit");
                    s.packs.emplace(pack, std::move(results));
                });
            } catch (const std::exception& e) { throw std::runtime_error("needs site pack " + pack + ": " + e.what()); }
        }
        load_config(s, snapshot ? file_bytes("settings.ini", true)
                                : s.directory->read("settings.ini", string_limit, true));
        if (snapshot) {
            s.tweaks_json_snapshot = file_bytes("tweaks.json", true);
            s.has_tweaks_json_snapshot = true;
        }
        if (s.manifest.data_only) {
            s.source = snapshot ? file_bytes("main.lua", true)
                                : s.directory->read("main.lua", string_limit, true);
            if (s.source.empty()) {
                const auto& tj = snapshot ? s.tweaks_json_snapshot
                                          : s.directory->read("tweaks.json", string_limit, true);
                if (tj.empty()) throw std::runtime_error("data_only script requires main.lua or tweaks.json");
                s.source = "-- data_only\n";
            }
        } else {
            s.source = snapshot ? file_bytes("main.lua") : s.directory->read("main.lua", string_limit);
        }
        if (s.source.size() > string_limit) throw std::runtime_error("file size limit");
        {
            std::string all_lua = s.source;
            for (const auto& [mod_name, mod_src] : s.modules) {
                (void)mod_name;
                if (all_lua.size() < 262144) { all_lua += '\n'; all_lua += mod_src; }
            }
            uint32_t req_mask = 0;
            if (s.manifest.changes) {
                for (const auto& u : s.manifest.uses) {
                    if (u == "server_commands" || u == "server_stats") req_mask |= BSX_LUA_CAP_SERVER_COMMANDS;
                    else if (u == "snapshots") req_mask |= BSX_LUA_CAP_SNAPSHOT_PROVIDER;
                }
                const auto has_pat = [&](std::string_view p) { return all_lua.find(p) != std::string::npos; };
                if (has_pat("game.gameplay.set_") || has_pat("game.movement.set_") ||
                    has_pat("game.camera.set_") || has_pat("game.world.set_") ||
                    has_pat("game.world.reset_") || has_pat("game.world.teleport") ||
                    has_pat("game.stats.add") || has_pat("game.inventory.add") ||
                    has_pat("game.inventory.remove") || has_pat("game.equipment.equip") ||
                    has_pat("game.equipment.unequip") ||
                    has_pat("game.hooks.add") || has_pat("game.tweaks.set_") ||
                    has_pat("game.appearance.set_") || has_pat("game.appearance.clear_") ||
                    has_pat("game.appearance.apply_preset") || has_pat("game.ui.open_panel") ||
                    has_pat("game.ui.close_panel") || has_pat("game.input.set_capture") ||
                    has_pat("game.fishing.set_") || has_pat("game.pets.set_") ||
                    has_pat("game.pets.summon") || has_pat("game.pets.dismiss") ||
                    has_pat("game.mounts.set_") || has_pat("game.skills.set_max_level") ||
                    has_pat("game.skills.learn") || has_pat("game.skills.reset") ||
                    has_pat("game.interaction.auto_pickup") ||
                    has_pat("game.appearance.rebuild") ||
                    has_pat("game.minigames.set_") ||
                    has_pat("game.combat.set_") || has_pat("game.combat.hitstop") ||
                    has_pat("game.combat.damage_actor") || has_pat("game.combat.damage_result") ||
                    has_pat("game.combat.clear_stat_bonuses") ||
                    has_pat("game.buffs.apply") || has_pat("game.buffs.remove") ||
                    has_pat("game.buffs.clear") ||
                    has_pat("game.actors.add_groggy") || has_pat("game.actors.apply_impulse") ||
                    has_pat("game.render.set_") ||
                    has_pat("game.audio.post") || has_pat("game.audio.stop") ||
                    has_pat("game.audio.set_") ||
                    has_pat("game.camera.reset_rig") ||
                    has_pat("game.input.set_gamepad_camera") ||
                    has_pat("game.input.reset_gamepad_camera") ||
                    has_pat("game.ui.set_") || has_pat("game.ui.add_class") ||
                    has_pat("game.ui.remove_class") || has_pat("game.ui.clear_hud_overrides") ||
                    has_pat("game.blood.set_") || has_pat("game.blood.configure") || has_pat("game.blood.reset") ||
                    has_pat("game.blood.clear_spawned_blood") || has_pat("game.blood.clean_player_blood") ||
                    has_pat("game.physics.set_") || has_pat("game.physics.reset") ||
                    has_pat("game.physics.trigger_ragdoll") ||
                    has_pat("game.physics.trigger_fall") ||
                    has_pat("game.physics.apply_ragdoll_impulse") ||
                    has_pat("game.physics.blast_ragdolls") ||
                    has_pat("game.physics.wake_area") ||
                    has_pat("game.physics.break_radius") ||
                    has_pat("game.physics.blast_bodies") ||
                    has_pat("game.physics.vortex_step") ||
                    has_pat("game.physics.antigrav_pulse") ||
                    has_pat("game.physics.apply_bone_impulse") ||
                    has_pat("game.world.spawn_actor") || has_pat("game.world.despawn_actor") ||
                    has_pat("game.world.clear_spawned_actors") ||
                    has_pat("game.world.set_actor_pacified") ||
                    has_pat("game.world.set_pacify_enemies") ||
                    has_pat("game.world.spawn_prop") || has_pat("game.world.despawn_prop") ||
                    has_pat("game.world.clear_spawned_props") ||
                    !file_bytes("tweaks.json", true).empty()) {
                    req_mask |= BSX_LUA_CAP_SERVER_COMMANDS;
                }
            }
            const auto has_read = [&](std::string_view p) { return all_lua.find(p) != std::string::npos; };
            for (const auto& u : s.manifest.uses) {
                if (u == "snapshots") req_mask |= BSX_LUA_CAP_SNAPSHOT_PROVIDER;
            }
            if (has_read("game.stats.read") || has_read("game.actors") || has_read("game.player_state") ||
                has_read("game.focused_player") || has_read("character_changed") ||
                has_read("game.position") || has_read("game.player_position") ||
                has_read("game.world.target") || has_read("game.world.map_marker") ||
                has_read("game.world.ground_height") || has_read("game.world.raycast") ||
                has_read("game.world.map_zoom") || has_read("game.camera.pose") ||
                has_read("game.camera.dof") || has_read("game.appearance.parts") ||
                has_read("game.appearance.customization") || has_read("game.ui.observed_panels") ||
                has_read("game.combat.action(") || has_read("game.combat.watch_actions") ||
                has_read("game.combat.damage_actor") || has_read("game.combat.damage_result") ||
                has_read("game.targeting.acquire") || has_read("game.projectiles.launch_vfx") ||
                has_read("weapon_draw")) {
                req_mask |= BSX_LUA_CAP_SNAPSHOT_PROVIDER;
            }
            if (has_read("bsx.save")) {
                req_mask |= BSX_LUA_CAP_COSAVE;
            }
            s.required_caps_mask = req_mask;
            uint32_t miss = 0;
            if ((req_mask & BSX_LUA_CAP_SERVER_COMMANDS) && !limits.server_commands)
                miss |= BSX_LUA_CAP_SERVER_COMMANDS;
            if ((req_mask & BSX_LUA_CAP_SNAPSHOT_PROVIDER) && !limits.snapshot_provider)
                miss |= BSX_LUA_CAP_SNAPSHOT_PROVIDER;
            if ((req_mask & BSX_LUA_CAP_COSAVE) && api.plugin_dir_utf8 && api.plugin_dir_utf8[0]) {
                const bool live_cosave = api.get_service && api.get_service(BSX_COSAVE_SERVICE) != nullptr;
                const bool bsx_ini_cosave = settings::read(
                    std::filesystem::u8path(api.plugin_dir_utf8).parent_path() / "bsx.ini").get("BSX", "CoSave", 0) == 1;
                const bool api_ini_cosave = api.config_int && api.config_int(api.self, "BSX", "CoSave", 0) == 1;
                if (!live_cosave && !bsx_ini_cosave && !api_ini_cosave) {
                    miss |= BSX_LUA_CAP_COSAVE;
                }
            }
            s.missing_caps_mask = miss;
            std::string sum;
            auto add_sum = [&](std::string_view part) {
                if (!sum.empty()) sum += ", ";
                sum += part;
            };
            if (!s.pending_changes_sha256.empty()) add_sum("Approve script hash");
            if (miss & BSX_LUA_CAP_SERVER_COMMANDS) add_sum("Gameplay & World Changes");
            if (miss & BSX_LUA_CAP_SNAPSHOT_PROVIDER) add_sum("Live Game Reads");
            if (miss & BSX_LUA_CAP_COSAVE) add_sum("Save File Storage");
            s.caps_summary = std::move(sum);
        }
        if (s.manifest.lua_api >= 4) ensure_state_subscriptions();
        s.directory->create_child("data");
        s.data = std::make_unique<Directory>(folder / "data");
        s.data->usage(limits.disk_bytes);
        const auto load_t0 = Clock::now();
        s.callbacks.reserve(2 * callback_limit);
        s.hotkeys.reserve(callback_limit);
        s.timers.reserve(callback_limit);
        s.patches.reserve(callback_limit);
        s.rules.reserve(rules::max_rules_per_script);
        s.cells = std::make_shared<rules::Cells>();
        s.finalizers.reserve(callback_limit);
        s.scratch.reserve(string_limit);
        s.next_handle_id = 1;
        s.emit_depth = 0;
        s.L = lua_newstate(Script::allocate, &s);
        if (!s.L) throw std::runtime_error("cannot allocate Lua state");
        if (s.call(LUA_NOREF)) { s.set_state("on"); register_save(s); }
        s.source.clear();
        if (s.state == "on") {
            report_script_feature(s, true, "");
            std::string extra;
            if (limits.dev_mode) {
                char buf[48];
                const double ms = std::chrono::duration<double, std::milli>(Clock::now() - load_t0).count();
                std::snprintf(buf, sizeof buf, " [DevMode %.2f ms]", ms);
                extra = buf;
            }
            log(BSX_LOG_INFO, "[" + s.folder + "] " + s.display_state() + extra);
        }
    } catch (const std::exception& e) { s.off(e.what()); }
}
void Runtime::emit(Script& s, const Event& event) {
    if (s.state != "on") return;
    if (s.paused.load(std::memory_order_relaxed)) {
        if (event.type == BSX_EVENT_WORLD_READY) {
            std::lock_guard<std::mutex> lock(g_lifecycle_mutex);
            g_lifecycle_states[&s.owner].paused_world_ready[&s] = {
                s.generation.load(std::memory_order_acquire), event
            };
        }
        return;
    }
    ++s.emit_depth;
    const auto count = s.callbacks.size();
    // Registrations during a callback start with the next event. Capacity is
    // fixed, and do not retain references across a call that can switch off.
    for (std::size_t i = 0; i < count && s.state == "on" && !s.paused.load(std::memory_order_relaxed); ++i) {
        const auto cb = s.callbacks[i];
        if (cb.active && cb.event == event.type) s.call(cb.ref, &event);
    }
    if (--s.emit_depth == 0) {
        s.callbacks.erase(std::remove_if(s.callbacks.begin(), s.callbacks.end(),
            [](const Script::Callback& c) { return !c.active; }), s.callbacks.end());
    }
}
std::size_t Runtime::reload_scripts(std::set<std::string> folders, bool unload) {
    // Find every consumer from the old manifests, including consumers of a
    // removed provider whose slot may already have a different folder name.
    std::size_t before;
    do {
        before = folders.size();
        for (const auto& s : scripts) {
            for (const auto& dependency : s->manifest.requires) {
                if (folders.count(dependency)) { folders.insert(s->folder); break; }
            }
        }
    } while (folders.size() != before);

    std::map<std::string, Script*> batch;
    std::vector<std::filesystem::path> paths;
    for (auto& s : scripts) {
        if (!folders.count(s->folder)) continue;
        const auto path = root / std::filesystem::u8path(s->folder);
        if (s->state == "off: folder removed" && !std::filesystem::is_directory(path)) continue;
        changed.erase(s->folder);
        s->stop(unload);
        s->set_state("pending");
        batch.emplace(s->folder, s.get());
        paths.push_back(path);
    }
    // Stop the complete batch first, then rebuild in dependency order using
    // fresh manifests. This also handles a cycle being introduced or repaired.
    for (const auto& [folder, dep_error] : script_load_order(std::move(paths))) {
        auto& s = *batch.at(folder);
        s.dep_error = dep_error;
        if (limits.dev_mode) log(BSX_LOG_INFO, "[" + folder + "] DevMode reloading");
        load(s);
    }
    return batch.size();
}

void Runtime::reload_changes() {
    if (!limits.hot_reload) return;
    CrashGuard host_ctx(requirements.set_crash_context, "host", "reload");
    const auto now = Clock::now();
    const auto debounce = std::chrono::milliseconds(limits.dev_mode ? 50 : 300);
    if (!watcher && std::filesystem::exists(root)) {
        try {
            watcher = std::make_unique<Watcher>(root);
            if (discovered) changed["*"] = now;
        } catch (const std::exception& e) {
            log(BSX_LOG_WARN, std::string("Hot reload watcher unavailable: ") + e.what());
            watcher.reset();
        } catch (...) {
            log(BSX_LOG_WARN, "Hot reload watcher unavailable");
            watcher.reset();
        }
    }
    if (watcher) {
        std::vector<WatchEvent> polled;
        try {
            polled = watcher->poll();
        } catch (const std::exception& e) {
            log(BSX_LOG_WARN, std::string("Hot reload watcher stopped: ") + e.what());
            watcher.reset();
        } catch (...) {
            log(BSX_LOG_WARN, "Hot reload watcher stopped");
            watcher.reset();
        }
        for (const auto& ev : polled) {
        if (ev.settings_only && !changed.count(ev.folder)) {
            const auto existing = std::find_if(scripts.begin(), scripts.end(),
                [&](const auto& s) { return s->folder == ev.folder; });
            if (existing != scripts.end() && now < (*existing)->suppress_settings_reload_until) {
                continue;
            }
        }
        for (auto& s : scripts) if (ev.folder == "*" || s->folder == ev.folder) {
            // FFI references cannot be revoked in a live state. Stop it before
            // any queued event or timer, without calling on_unload on old code.
            if (s->native_allowed) s->off("native tier not approved in BSX.Lua.dll.ini");
            if (s->changes_allowed) {
                policies->release(s.get()); // revoke before the reload debounce window
                s->changes_allowed = false;
                s->changes_note = "static files changed; waiting for approval check";
            }
        }
        if (changed.size() >= 1024) { changed.clear(); changed["*"] = now; }
        changed[ev.folder] = now;
        }
    }
    if (changed.erase("*")) {
        for (const auto& s : scripts) changed[s->folder] = now;
        if (std::filesystem::exists(root)) {
            Directory checked(root);
            std::size_t count = 0;
            for (const auto& entry : std::filesystem::directory_iterator(root)) {
                if (++count > 1024) break;
                if (entry.is_directory()) changed[entry.path().filename().u8string()] = now;
            }
        }
    }
    std::set<std::string> reload;
    // Retire removed folders first, so a rename can reuse its slot even when
    // 64 scripts are loaded and the new name sorts before the old one.
    for (const auto& s : scripts) {
        const auto change = changed.find(s->folder);
        if (change == changed.end() || now - change->second < debounce ||
            std::filesystem::is_directory(root / std::filesystem::u8path(s->folder))) continue;
        changed.erase(change);
        reload.insert(s->folder);
        report_script_feature(*s, false, "folder removed");
        s->stop(true); s->set_state("off: folder removed");
        log(BSX_LOG_INFO, "[" + s->folder + "] " + s->state);
    }
    for (auto it = changed.begin(); it != changed.end();) {
        if (now - it->second < debounce) { ++it; continue; }
        const auto folder = it->first;
        it = changed.erase(it);
        if (!safe_relative_path(folder)) continue;
        auto found = std::find_if(scripts.begin(), scripts.end(), [&](const auto& s) { return s->folder == folder; });
        const bool exists = std::filesystem::is_directory(root / std::filesystem::u8path(folder));
        if (found == scripts.end() && exists) {
            found = std::find_if(scripts.begin(), scripts.end(), [](const auto& s) { return s->state == "off: folder removed"; });
            if (found == scripts.end()) {
                if (scripts.size() == 64) { log(BSX_LOG_WARN, "Lua script folder limit (64)"); continue; }
                auto next = std::make_unique<Script>(*this);
                next->slot = scripts.size(); next->receiver = script_receivers[next->slot];
                scripts.push_back(std::move(next)); found = scripts.end() - 1;
            }
            (*found)->folder = folder;
            (*found)->error_count = 0; (*found)->last_error.clear();
        }
        if (found == scripts.end()) continue;
        // Reserve a reused slot until the batch starts.
        if ((*found)->state == "off: folder removed") (*found)->set_state("pending");
        reload.insert(folder);
    }
    if (!reload.empty()) reload_scripts(std::move(reload), true);
    {
        std::lock_guard<std::mutex> lock(queue_mutex);
        queue_global_cap = (std::min)((std::max)(scripts.size(), std::size_t{1}) * std::size_t{256}, std::size_t{4096});
    }
}
namespace {
template<std::size_t N>
void copy_setting_str(char (&dst)[N], std::string_view src) noexcept {
    const auto n = (std::min)(src.size(), N - 1);
    if (n) std::memcpy(dst, src.data(), n);
    dst[n] = 0;
}
}
void Runtime::publish_status() {
    std::size_t active = 0, failed = 0, native = 0;
    std::string first, read_only;
    for (const auto& s : scripts) {
        if (s->state == "on") {
            ++active;
            if (s->native_allowed) ++native;
            if (!s->changes_note.empty() && read_only.empty()) read_only = "[" + s->folder + "] " + s->display_state();
        }
        else { ++failed; if (first.empty()) first = "[" + s->folder + "] " + s->state; }
    }
    auto status = failed ? first + " (" + std::to_string(failed) + " off, " + std::to_string(active) + " on)"
                               : read_only.empty() ? "on: " + std::to_string(active) + " script(s)" : read_only;
    if (native) status += "; native: safety promises off (" + std::to_string(native) + ")";
    bool publish = false;
    std::string details;
    std::vector<bsx_status_row_v1> rows;
    const auto append = [&](const Script& s) {
        auto display = s.display_state();
        if (s.state == "on" && !s.changes_allowed && !s.native_allowed && s.changes_note.empty()) display += " (read-only)";
        details += "[" + s.folder + "] " + s.manifest.name + ": " + display;
        const auto diagnostics = "errors=" + std::to_string(s.error_count) +
            (s.last_error.empty() ? "" : "; last error: " + s.last_error);
        details += "; " + diagnostics + '\n';
        bsx_status_row_v1 row{};
        const auto copy = [](auto& dest, const std::string& source) {
            const auto n = (std::min)(sizeof dest - 1, source.size());
            std::memcpy(dest, source.data(), n); dest[n] = 0;
        };
        const std::string& row_name = !s.localized_name.empty()
            ? s.localized_name
            : (s.manifest.name.empty() ? s.folder : s.manifest.name);
        copy(row.file, "scripts/" + s.folder); copy(row.name, row_name);
        copy(row.version, s.manifest.version);
        row.state = s.state == "on" ? BSX_PLUGIN_LOADED : BSX_PLUGIN_DISABLED;
        copy(row.reason, s.approval_lines.empty() ? s.display_state() : s.approval_lines);
        // Keep the state (including [paused]) visible even with a long traceback.
        const auto room = sizeof(row.status) - 1;
        const auto prefix = s.state == "on" && room > display.size() + 2 ? room - display.size() - 2 : room;
        copy(row.status, diagnostics.substr(0, prefix) + "; " + display);
        rows.push_back(row);
    };
    for (const auto& s : scripts) append(*s);
    if (console) append(*console);
    std::vector<bsx_lua_pending_approval_v1> pending_approvals;
    std::vector<bsx_lua_pending_approval_v2> pending_approvals_v2;
    std::map<std::string, std::string> expected_sha;
    for (const auto& s : scripts) {
        if (!s->pending_changes_sha256.empty()) {
            expected_sha[s->folder] = s->pending_changes_sha256;
        }
        if (!s->pending_changes_sha256.empty() || (s->manifest.native && !s->native_allowed)) {
            bsx_lua_pending_approval_v1 pa{};
            copy_setting_str(pa.folder, s->folder);
            copy_setting_str(pa.name, s->manifest.name.empty() ? s->folder : s->manifest.name);
            copy_setting_str(pa.sha256, s->pending_changes_sha256);
            pa.changes = s->manifest.changes ? 1 : 0;
            pa.native = s->manifest.native ? 1 : 0;
            pending_approvals.push_back(pa);
        }
        uint32_t cur_missing = 0;
        if ((s->required_caps_mask & BSX_LUA_CAP_SERVER_COMMANDS) && !limits.server_commands)
            cur_missing |= BSX_LUA_CAP_SERVER_COMMANDS;
        if ((s->required_caps_mask & BSX_LUA_CAP_SNAPSHOT_PROVIDER) && !limits.snapshot_provider)
            cur_missing |= BSX_LUA_CAP_SNAPSHOT_PROVIDER;
        if ((s->missing_caps_mask & BSX_LUA_CAP_COSAVE) && !(session_enabled_caps & BSX_LUA_CAP_COSAVE))
            cur_missing |= BSX_LUA_CAP_COSAVE;
        if (!s->pending_changes_sha256.empty() || (s->manifest.native && !s->native_allowed) ||
            (!s->manifest.native && s->manifest.changes && cur_missing != 0)) {
            bsx_lua_pending_approval_v2 pa2{};
            copy_setting_str(pa2.folder, s->folder);
            copy_setting_str(pa2.name, s->manifest.name.empty() ? s->folder : s->manifest.name);
            copy_setting_str(pa2.sha256, s->pending_changes_sha256);
            pa2.changes = s->manifest.changes ? 1 : 0;
            pa2.native = s->manifest.native ? 1 : 0;
            pa2.approved_hash = s->pending_changes_sha256.empty() ? 1 : 0;
            pa2.missing_caps_mask = cur_missing;
            copy_setting_str(pa2.summary, s->caps_summary);
            pending_approvals_v2.push_back(pa2);
        }
    }
    {
        std::lock_guard<std::mutex> lock(approval_mutex);
        pending_approvals_snapshot = std::move(pending_approvals);
        pending_approvals_v2_snapshot = std::move(pending_approvals_v2);
        expected_pending_sha = std::move(expected_sha);
    }
    {
        std::lock_guard<std::mutex> lock(status_mutex);
        published_scripts = std::move(details);
        published_rows = std::move(rows);
        if (!reported || published_status != status) {
            published_status = status; reported = true; publish = true;
        }
    }
    if (publish) api.set_status(api.self, status.c_str());
}
void Runtime::rebase_clock() {
    constexpr auto clock_rebase_interval = std::chrono::minutes(10);
    if (!clock_used || clock_paused || !requirements.clock_rate) return;
    const auto now = std::chrono::steady_clock::now();
    if (now - clock_rebased < clock_rebase_interval) return;
    clock_rebased = now;
    std::string why;
    if (!requirements.clock_rate(requirements.user, clock_factor, why))
        log(BSX_LOG_WARN, "clock rate rebase failed: " + why);
}
void Runtime::frame(const Event& event) {
    CrashGuard host_ctx(requirements.set_crash_context, "host", "frame");
    struct FrameDrawPublishGuard {
        Runtime& r;
        explicit FrameDrawPublishGuard(Runtime& rt) noexcept : r(rt) {
            std::lock_guard<std::mutex> lock(r.ui_mutex);
            r.in_frame_dispatch = true;
        }
        ~FrameDrawPublishGuard() {
            try {
                std::lock_guard<std::mutex> lock(r.ui_mutex);
                r.in_frame_dispatch = false;
                r.ui_draws_published = r.ui_draws;
            } catch (...) {}
        }
    };
    const auto frame_now = Clock::now();
    ++total_frames;
    if (requirements.on_physics_frame) {
        requirements.on_physics_frame(requirements.user);
    }
    float frame_dt_sec = 1.0f / 60.0f;
    if (has_last_frame_ts) {
        const double raw_dt = std::chrono::duration<double, std::milli>(frame_now - last_frame_ts).count();
        const double clamped_dt = std::clamp(raw_dt, 0.1, 1000.0);
        frame_dt_sec = static_cast<float>(clamped_dt / 1000.0);
        frame_dt_ms[frame_dt_next] = clamped_dt;
        frame_dt_next = (frame_dt_next + 1) % frame_dt_ms.size();
        frame_dt_count = (std::min)(frame_dt_count + 1, frame_dt_ms.size());
    }
    last_frame_ts = frame_now;
    has_last_frame_ts = true;
    if (vfx_world_left.exchange(false, std::memory_order_acq_rel)) {
        // The native reset already dropped these values. Remove the records and
        // their baselines on FRAME before reload, pause or resume can replay them.
        gameplay_tweaks.erase(std::remove_if(gameplay_tweaks.begin(), gameplay_tweaks.end(),
            [](const auto& ov) { return is_transient_save_load_tweak(ov.key); }), gameplay_tweaks.end());
        for (auto it = gameplay_tweak_originals.begin(); it != gameplay_tweak_originals.end();) {
            if (is_transient_save_load_tweak(it->first)) it = gameplay_tweak_originals.erase(it);
            else ++it;
        }
        std::vector<uint64_t> stale_ids;
        for (auto& s : scripts) {
            if (!s) continue;
            s->used_photo = false;
            // SAVE_LOAD, LOAD_REQUEST and TITLE_SCREEN invalidate drag capture.
            // Clear all requests on FRAME before sync_input_capture unions them.
            // Scripts cannot release while the world-ready gate is closed.
            s->capture_kb = s->capture_mouse = s->capture_camera = false;
            stale_ids.insert(stale_ids.end(), s->vfx_handles.begin(), s->vfx_handles.end());
            s->vfx_handles.clear();
        }
        if (requirements.vfx_stop_handles)
            requirements.vfx_stop_handles(requirements.user, stale_ids, -1.0f);
    }
    FrameDrawPublishGuard draw_publish_guard(*this);
    // Process notifications BEFORE any queued event/timer can enter a replaced state.
    reload_changes();
    std::vector<std::string> approved_reloads;
    std::vector<PendingApprovalRequest> cap_requests;
    {
        std::lock_guard<std::mutex> lock(approval_mutex);
        approved_reloads.swap(pending_approval_reloads);
        cap_requests.swap(pending_approval_requests);
    }
    uint32_t newly_enabled_caps = 0;
    for (const auto& req : cap_requests) {
        if ((req.enable_caps_mask & BSX_LUA_CAP_SERVER_COMMANDS) && !limits.server_commands) {
            limits.server_commands = true;
            server_queue_attempted = false;
            newly_enabled_caps |= BSX_LUA_CAP_SERVER_COMMANDS;
        }
        if ((req.enable_caps_mask & BSX_LUA_CAP_SNAPSHOT_PROVIDER) && !limits.snapshot_provider) {
            limits.snapshot_provider = true;
            snapshot_hook_attempted = false;
            newly_enabled_caps |= BSX_LUA_CAP_SNAPSHOT_PROVIDER;
        }
        if (std::find(approved_reloads.begin(), approved_reloads.end(), req.folder) == approved_reloads.end())
            approved_reloads.push_back(req.folder);
    }
    if (newly_enabled_caps != 0) {
        ensure_state_subscriptions();
        for (const auto& s : scripts) {
            if (s && (s->missing_caps_mask & newly_enabled_caps) != 0 &&
                std::find(approved_reloads.begin(), approved_reloads.end(), s->folder) == approved_reloads.end()) {
                approved_reloads.push_back(s->folder);
            }
        }
    }
    if (limits.snapshot_provider && requirements.install_snapshot && !snapshot_hook_attempted) {
        snapshot_hook_attempted = true;
        snapshot_hook_ready = requirements.install_snapshot(requirements.user, snapshot_hook_error);
        if (!snapshot_hook_ready)
            log(BSX_LOG_WARN, "Lua snapshot provider disabled: " + snapshot_hook_error);
    }
    if (limits.server_commands && requirements.install_server_queue && !server_queue_attempted) {
        server_queue_attempted = true;
        server_queue_ready = requirements.install_server_queue(requirements.user, server_queue_error);
        if (!server_queue_ready)
            log(BSX_LOG_WARN, "Lua server commands disabled: " + server_queue_error);
        else if (limits.dev_mode && requirements.server_diagnostics) {
            const auto diag = requirements.server_diagnostics(requirements.user);
            if (!diag.empty()) log(BSX_LOG_INFO, "Lua server adapter: " + diag);
        }
    }
    if (!approved_reloads.empty()) {
        std::set<std::string> approved(approved_reloads.begin(), approved_reloads.end());
        for (auto& s : scripts) if (approved.count(s->folder)) {
            s->error_count = 0;
            s->last_error.clear();
        }
        if (reload_scripts(std::move(approved), false)) publish_status();
    }
    if (!api.config_int || api.config_int(api.self, "Policies", precipitation_policy_name, 0) != 1)
        policies->precipitation.clear();
    std::vector<Pending> pending;
    bool reset_all_keys = false;
    std::vector<Script*> reset_script_keys;
    std::vector<std::pair<std::string, uint64_t>> queue_warnings;
    {
        std::lock_guard<std::mutex> lock(queue_mutex);
        pending.swap(queue); reset_all_keys = keys_lost; keys_lost = false;
        for (const auto& s : scripts) {
            if (!s) continue;
            s->queued_events = 0;
            if (s->keys_lost) {
                s->keys_lost = false;
                reset_script_keys.push_back(s.get());
            }
            if (s->queue_overflow_warn) {
                s->queue_overflow_warn = false;
                queue_warnings.emplace_back(s->folder, s->dropped_events);
            }
        }
    }
    for (const auto& [wfolder, wdropped] : queue_warnings) {
        log(BSX_LOG_WARN, "[" + wfolder + "] Lua event queue overflow: dropped " + std::to_string(wdropped) + " event(s)");
    }
    if (!discovered) discover();
    if (conflicts_dirty.exchange(false, std::memory_order_acq_rel)) {
        recompute_game_hooks(*this);
    }
    run_console();
    if (dev_bridge) dev_bridge->drain(*this);
    rebase_clock();
    {
        std::string ignored;
        (void)sync_input_capture(*this, ignored);
    }
    if (tweaks_need_reapply.exchange(false, std::memory_order_acq_rel)) {
        for (auto& s : scripts) {
            if (s) s->tweaks_json_attempted = false;
        }
        std::lock_guard<std::mutex> lock(g_lifecycle_mutex);
        g_lifecycle_states[this].gameplay_tweaks_reapply_pending = true;
    }
    if (world_ready.load(std::memory_order_acquire)) {
        for (auto& s : scripts) {
            if (s && s->state == "on" && !s->paused.load(std::memory_order_relaxed) && !s->tweaks_json_attempted) {
                apply_autoload_tweaks(*s);
            }
        }
        bool do_reapply = false;
        {
            std::lock_guard<std::mutex> lock(g_lifecycle_mutex);
            auto it = g_lifecycle_states.find(this);
            if (it != g_lifecycle_states.end() && it->second.gameplay_tweaks_reapply_pending) {
                it->second.gameplay_tweaks_reapply_pending = false;
                do_reapply = true;
            }
        }
        if (do_reapply) {
            reconcile_all_active_gameplay_tweaks(*this, "world_ready");
            if (!game_hooks.empty()) recompute_game_hooks(*this);
        }
    }
    if (reset_all_keys || !reset_script_keys.empty()) {
        Event reset; reset.type = BSX_EVENT_KEY;
        reset.keyboard = {sizeof(bsx_key_event), 0, 0, 0, 0, 0, 0, BSX_KEY_RESET};
        Event pad_reset = reset;
        pad_reset.type = BSX_EVENT_GAMEPAD;
        if (reset_all_keys) {
            log(BSX_LOG_WARN, "Lua key queue overflow: discarded key observations and reset held state");
            for (auto& s : scripts) {
                emit(*s, reset);
                emit(*s, pad_reset);
            }
        } else {
            for (Script* rs : reset_script_keys) {
                log(BSX_LOG_WARN, "[" + rs->folder + "] Lua key queue overflow: discarded key observations and reset held state");
                emit(*rs, reset);
                emit(*rs, pad_reset);
            }
        }
    }
    for (const auto& p : pending) if (p.script->generation == p.generation) {
        if (p.event.type == BSX_EVENT_KEY &&
            (reset_all_keys || std::find(reset_script_keys.begin(), reset_script_keys.end(), p.script) != reset_script_keys.end())) {
            continue;
        }
        if (p.ref == LUA_NOREF) {
            emit(*p.script, p.event);
            if (p.event.type == BSX_EVENT_KEY &&
                ((p.event.keyboard.flags & BSX_KEY_GAMEPAD) != 0 || (p.event.keyboard.flags & BSX_KEY_RESET) != 0)) {
                Event pad = p.event;
                pad.type = BSX_EVENT_GAMEPAD;
                emit(*p.script, pad);
            }
        } else if (p.script->state == "on" && !p.script->paused.load(std::memory_order_relaxed)) {
            bool active = (p.handle_id == 0);
            if (!active) {
                for (const auto& hk : p.script->hotkeys) {
                    if (hk.active && hk.id == p.handle_id) { active = true; break; }
                }
            }
            if (active) p.script->call(p.ref, &p.event);
        }
    }
    if (world_ready.load(std::memory_order_acquire) &&
        (limits.snapshot_provider || limits.server_commands || limits.dev_mode)) {
        poll_env_events(*this, event.frame);
    }
    poll_locale_events(*this);
    deliver_bus_events(*this);
    deliver_ui_actions(*this);
    tick_audio(*this);
    tick_tweens(*this);
    if (requirements.vfx_tick) requirements.vfx_tick(requirements.user, frame_dt_sec);
    if (requirements.photo_tick) requirements.photo_tick(requirements.user);
    if (requirements.vfx_take_errors) {
        std::vector<std::string> vfx_errs;
        requirements.vfx_take_errors(requirements.user, vfx_errs);
        for (const auto& msg : vfx_errs) {
            log(BSX_LOG_WARN, "[vfx] spawn failed: " + msg);
        }
    }
    for (auto& s : scripts) emit(*s, event);
    ready_work.clear();
    {
        std::lock_guard<std::mutex> lock(deferred->mutex);
        if (deferred->ready) { ready_work.swap(work); deferred->ready = false; }
    }
    for (std::size_t i = 0; i < ready_work.size(); ++i) {
        const auto w = ready_work[i];
        if (w.handle_id == 0 || w.script->generation != w.generation || w.script->state != "on") continue;
        ready_work[i].handle_id = 0;
        --w.script->queued_timers;
        if (w.repeat_ms > 0) {
            w.script->running_timer_id = w.handle_id;
            w.script->running_timer_cancelled = false;
            if (!w.script->paused.load(std::memory_order_relaxed)) {
                w.script->call(w.ref, nullptr, true);
            }
            const bool cancelled = w.script->running_timer_cancelled;
            w.script->running_timer_id = 0;
            w.script->running_timer_cancelled = false;
            if (!cancelled && w.script->generation == w.generation && w.script->state == "on" &&
                !w.script->stopping && w.script->L) {
                w.script->timers.push_back({
                    w.handle_id, Clock::now() + std::chrono::milliseconds(w.repeat_ms), w.ref, w.repeat_ms});
            } else if (w.script->L && w.ref != LUA_NOREF) {
                luaL_unref(w.script->L, LUA_REGISTRYINDEX, w.ref);
            }
        } else {
            if (!w.script->paused.load(std::memory_order_relaxed)) w.script->call(w.ref);
            else w.script->timers.push_back({w.handle_id, Clock::now(), w.ref, 0});
        }
    }
    ready_work.clear();
    const auto now = Clock::now();
    for (auto& s : scripts) {
        if (s->state != "on" || s->paused.load(std::memory_order_relaxed)) continue;
        // Snapshot the original timer count. A zero-delay timer that schedules
        // itself cannot monopolize this frame.
        const auto count = s->timers.size();
        std::size_t at = 0;
        for (std::size_t i = 0; i < count && s->state == "on" && !s->paused.load(std::memory_order_relaxed); ++i) {
            const auto timer = s->timers[at];
            if (timer.due > now) { ++at; continue; }
            s->timers.erase(s->timers.begin() + static_cast<std::ptrdiff_t>(at));
            ++s->queued_timers;
            work.push_back({s.get(), s->generation, timer.ref, timer.id, timer.repeat_ms});
        }
    }
    bool submit = false;
    {
        std::lock_guard<std::mutex> lock(deferred->mutex);
        if (!work.empty() && !deferred->pending) { deferred->pending = deferred; submit = true; }
    }
    bsx_result deferred_result = BSX_OK;
    if (submit) {
        try { deferred_result = api.defer(api.self, DeferredSignal::receive, deferred.get()); }
        catch (...) { deferred_result = BSX_E_UNAVAILABLE; }
    }
    if (deferred_result != BSX_OK) {
        { std::lock_guard<std::mutex> lock(deferred->mutex); deferred->pending.reset(); }
        auto rejected = std::move(work); work.clear();
        for (const auto& w : rejected)
            if (w.script->generation == w.generation) w.script->off("BSX defer unavailable");
    }
    publish_status();
}
static std::string trim_ini_ws(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return std::string(s);
}
namespace {
bool valid_script_folder_name(std::string_view folder) noexcept {
    return !folder.empty() && folder.find('/') == folder.npos &&
           folder.find('\\') == folder.npos && safe_relative_path(folder);
}
std::vector<std::tuple<std::string, std::string, std::string>> parse_ini_entries(std::string_view bytes) {
    std::vector<std::tuple<std::string, std::string, std::string>> rows;
    std::map<std::pair<std::string, std::string>, std::size_t> indices;
    if (bytes.substr(0, 3) == "\xEF\xBB\xBF") bytes.remove_prefix(3);
    std::string section;
    while (!bytes.empty()) {
        const auto nl = bytes.find('\n');
        const auto line = trim_ini_ws(bytes.substr(0, nl));
        bytes = nl == bytes.npos ? std::string_view{} : bytes.substr(nl + 1);
        if (line.empty() || line.front() == ';' || line.front() == '#') continue;
        if (line.front() == '[') {
            if (line.back() == ']') section = trim_ini_ws(line.substr(1, line.size() - 2));
            continue;
        }
        const auto eq = line.find('=');
        if (eq == line.npos) continue;
        const auto key = trim_ini_ws(line.substr(0, eq));
        const auto val = trim_ini_ws(line.substr(eq + 1));
        if (!valid_ini_token(section, true, 63, false, true) ||
            !valid_ini_token(key, false, 63, true, false)) continue;
        const auto [it, added] = indices.emplace(std::make_pair(section, key), rows.size());
        if (added) rows.emplace_back(section, key, val);
        else std::get<2>(rows[it->second]) = val;
    }
    // Match the last occurrence before checking the value. A long final value
    // must not expose an older, short duplicate as an editable setting.
    rows.erase(std::remove_if(rows.begin(), rows.end(), [](const auto& row) {
        return !valid_ini_token(std::get<2>(row), true, 191, false, false);
    }), rows.end());
    if (rows.size() > BSX_LUA_SETTINGS_MAX_ENTRIES) rows.resize(BSX_LUA_SETTINGS_MAX_ENTRIES);
    return rows;
}
} // namespace

bool valid_ini_token(std::string_view s, bool allow_empty, std::size_t max_len, bool is_key, bool is_section) noexcept {
    if ((!allow_empty && s.empty()) || s.size() > max_len) return false;
    for (unsigned char c : s) {
        if (c < 32 || c == 127) return false;
        if (is_key && c == '=') return false;
        if (is_section && (c == '[' || c == ']')) return false;
    }
    if (is_key && !s.empty() && (s.front() == ';' || s.front() == '#')) return false;
    return true;
}

std::string update_ini_entry(std::string_view bytes, std::string_view target_section,
                             std::string_view target_key, std::string_view target_value) {
    const bool bom = bytes.substr(0, 3) == "\xEF\xBB\xBF";
    if (bom) bytes.remove_prefix(3);
    const std::string nl = bytes.find("\r\n") != bytes.npos ? "\r\n" : "\n";
    struct Line { std::string raw; std::string trimmed; };
    std::vector<Line> lines;
    std::size_t pos = 0;
    while (pos < bytes.size()) {
        const auto e = bytes.find('\n', pos);
        std::string_view raw_line = e == bytes.npos ? bytes.substr(pos) : bytes.substr(pos, e - pos);
        if (!raw_line.empty() && raw_line.back() == '\r') raw_line.remove_suffix(1);
        lines.push_back({std::string(raw_line), trim_ini_ws(raw_line)});
        if (e == bytes.npos) break;
        pos = e + 1;
    }
    std::string cur_section;
    int match_idx = -1;
    int section_end_idx = -1;
    bool seen_section = target_section.empty();
    for (int i = 0; i < static_cast<int>(lines.size()); ++i) {
        const auto& t = lines[static_cast<std::size_t>(i)].trimmed;
        if (t.empty() || t.front() == ';' || t.front() == '#') {
            if (cur_section == target_section && !target_section.empty()) section_end_idx = i + 1;
            continue;
        }
        if (t.front() == '[' && t.back() == ']') {
            cur_section = trim_ini_ws(t.substr(1, t.size() - 2));
            if (cur_section == target_section) { seen_section = true; section_end_idx = i + 1; }
            continue;
        }
        const auto eq = t.find('=');
        if (eq != t.npos) {
            const auto k = trim_ini_ws(t.substr(0, eq));
            if (cur_section == target_section) {
                section_end_idx = i + 1;
                if (k == target_key) match_idx = i;
            }
        }
    }
    const std::string entry_line = std::string(target_key) + "=" + std::string(target_value);
    if (match_idx >= 0) {
        lines[static_cast<std::size_t>(match_idx)].raw = entry_line;
    } else if (seen_section) {
        if (section_end_idx >= 0 && section_end_idx <= static_cast<int>(lines.size())) {
            lines.insert(lines.begin() + section_end_idx, {entry_line, entry_line});
        } else {
            lines.push_back({entry_line, entry_line});
        }
    } else {
        if (!lines.empty() && !lines.back().raw.empty()) lines.push_back({"", ""});
        const std::string sec_line = "[" + std::string(target_section) + "]";
        lines.push_back({sec_line, sec_line});
        lines.push_back({entry_line, entry_line});
    }
    std::string out = bom ? "\xEF\xBB\xBF" : "";
    for (std::size_t i = 0; i < lines.size(); ++i) {
        out += lines[i].raw;
        out += nl;
    }
    return out;
}

void Runtime::init_settings_service() {
    settings_api = {
        sizeof(settings_api), BSX_LUA_SETTINGS_VERSION, this,
        [](void* context, const char* folder, bsx_lua_setting_entry_v1* out, uint32_t capacity) -> uint32_t {
            try {
                if (!context || !folder) return 0;
                const std::string_view folder_sv(folder, strnlen(folder, 128));
                if (folder_sv.size() >= 128 || !valid_script_folder_name(folder_sv)) return 0;
                auto& r = *static_cast<Runtime*>(context);
                std::lock_guard<std::mutex> lock(r.settings_mutex);
                const Directory dir(r.root / std::filesystem::u8path(folder_sv));
                const auto bytes = dir.read("settings.ini", string_limit, true);
                const auto entries = parse_ini_entries(bytes);
                if (out && capacity) {
                    const uint32_t n = (std::min)(capacity, static_cast<uint32_t>(entries.size()));
                    for (uint32_t i = 0; i < n; ++i) {
                        std::memset(&out[i], 0, sizeof(out[i]));
                        copy_setting_str(out[i].section, std::get<0>(entries[i]));
                        copy_setting_str(out[i].key, std::get<1>(entries[i]));
                        copy_setting_str(out[i].value, std::get<2>(entries[i]));
                    }
                }
                return static_cast<uint32_t>(entries.size());
            } catch (...) { return 0; }
        },
        [](void* context, const char* folder, const char* section, const char* key, const char* value) -> int32_t {
            try {
                if (!context || !folder || !section || !key || !value) return BSX_E_ARGS;
                const std::string_view folder_sv(folder, strnlen(folder, 128));
                const std::string sec_sv = trim_ini_ws(std::string_view(section, strnlen(section, 64)));
                const std::string key_sv = trim_ini_ws(std::string_view(key, strnlen(key, 64)));
                const std::string val_sv = trim_ini_ws(std::string_view(value, strnlen(value, 192)));
                if (folder_sv.size() >= 128 || !valid_script_folder_name(folder_sv)) return BSX_E_ARGS;
                if (!valid_ini_token(sec_sv, true, 63, false, true) ||
                    !valid_ini_token(key_sv, false, 63, true, false) ||
                    !valid_ini_token(val_sv, true, 191, false, false))
                    return BSX_E_ARGS;
                auto& r = *static_cast<Runtime*>(context);
                std::lock_guard<std::mutex> lock(r.settings_mutex);
                const Directory dir(r.root / std::filesystem::u8path(folder_sv));
                const auto cur = dir.read("settings.ini", string_limit, true);
                const auto next = update_ini_entry(cur, sec_sv, key_sv, val_sv);
                if (next.size() > string_limit) return BSX_E_ARGS;
                dir.write_settings(next);
                return BSX_OK;
            } catch (...) { return BSX_E_UNAVAILABLE; }
        }
    };
}

namespace {
bool update_ini_file_entries(std::mutex& ini_mtx, const std::filesystem::path& ini_path,
                           const std::vector<std::tuple<std::string_view, std::string_view, std::string_view>>& entries) {
    std::lock_guard<std::mutex> ini_lock(ini_mtx);
    std::string existing;
    std::error_code sz_ec;
    if (std::filesystem::is_regular_file(ini_path, sz_ec)) {
        const auto sz = std::filesystem::file_size(ini_path, sz_ec);
        if (!sz_ec && sz <= 512 * 1024) {
            FILE* fp = nullptr;
            if (_wfopen_s(&fp, ini_path.c_str(), L"rb") == 0 && fp) {
                existing.resize(static_cast<std::size_t>(sz));
                const auto got = std::fread(existing.data(), 1, existing.size(), fp);
                existing.resize(got);
                std::fclose(fp);
            }
        }
    }
    std::string updated = existing;
    for (const auto& [sec, key, val] : entries) {
        updated = update_ini_entry(updated, sec, key, val);
    }
    std::filesystem::path tmp = ini_path;
    tmp += L".tmp";
    std::error_code dir_ec;
    std::filesystem::create_directories(ini_path.parent_path(), dir_ec);
    FILE* out_fp = nullptr;
    if (_wfopen_s(&out_fp, tmp.c_str(), L"wb") != 0 || !out_fp) return false;
    const auto wrote = std::fwrite(updated.data(), 1, updated.size(), out_fp);
    const bool flushed = std::fflush(out_fp) == 0;
    const bool closed = std::fclose(out_fp) == 0;
    if (wrote != updated.size() || !flushed || !closed) {
        std::error_code rm_ec;
        std::filesystem::remove(tmp, rm_ec);
        return false;
    }
#ifdef _WIN32
    if (!MoveFileExW(tmp.c_str(), ini_path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        std::error_code rm_ec;
        std::filesystem::remove(tmp, rm_ec);
        return false;
    }
    return true;
#else
    std::error_code ec;
    std::filesystem::rename(tmp, ini_path, ec);
    if (ec) {
        std::error_code rm_ec;
        std::filesystem::remove(tmp, rm_ec);
        return false;
    }
    return true;
#endif
}
std::string snapshot_manifest_bytes(const ScriptFiles& files) {
    for (const auto& [path, bytes] : files) {
        if (_stricmp(path.c_str(), "script.json") == 0) return bytes;
    }
    throw std::runtime_error("missing static script file: script.json");
}
} // namespace

void Runtime::init_approval_service() {
    approval_api = {
        sizeof(approval_api), BSX_LUA_APPROVAL_VERSION, this,
        [](void* context, bsx_lua_pending_approval_v1* out, size_t capacity) -> size_t {
            try {
                if (!context) return 0;
                auto& r = *static_cast<Runtime*>(context);
                std::lock_guard<std::mutex> lock(r.approval_mutex);
                if (out && capacity) {
                    const auto n = (std::min)(capacity, r.pending_approvals_snapshot.size());
                    for (std::size_t i = 0; i < n; ++i) out[i] = r.pending_approvals_snapshot[i];
                }
                return r.pending_approvals_snapshot.size();
            } catch (...) { return 0; }
        },
        [](void* context, const char* folder_raw, char* err_out, size_t err_cap) -> int32_t {
            auto set_err = [&](std::string_view msg) {
                if (err_out && err_cap) {
                    const auto n = (std::min)(msg.size(), err_cap - 1);
                    if (n) std::memcpy(err_out, msg.data(), n);
                    err_out[n] = 0;
                }
            };
            try {
                if (!context || !folder_raw) { set_err("invalid arguments"); return BSX_E_ARGS; }
                const std::string_view folder_sv(folder_raw, strnlen(folder_raw, 128));
                if (folder_sv.size() >= 128 || !valid_script_folder_name(folder_sv)) {
                    set_err("invalid script folder name"); return BSX_E_ARGS;
                }
                auto& r = *static_cast<Runtime*>(context);
                const std::filesystem::path script_path = r.root / std::filesystem::u8path(folder_sv);
                const Directory dir(script_path);
                const auto files = dir.changes_snapshot();
                const auto manifest = parse_manifest(snapshot_manifest_bytes(files));
                if (manifest.native) {
                    set_err("native tier scripts must be approved manually in BSX.Lua.dll.ini");
                    return BSX_E_UNAVAILABLE;
                }
                if (!manifest.changes) {
                    set_err("script does not declare changes=true");
                    return BSX_E_ARGS;
                }
                const auto digest = changes_fingerprint(files);
                {
                    std::lock_guard<std::mutex> lock(r.approval_mutex);
                    const auto exp_it = r.expected_pending_sha.find(std::string(folder_sv));
                    if (exp_it != r.expected_pending_sha.end() && exp_it->second != digest) {
                        set_err("script files changed since load; reload before approving");
                        return BSX_E_UNAVAILABLE;
                    }
                }
                if (r.api.plugin_dir_utf8 && r.api.plugin_dir_utf8[0]) {
                    const auto ini_path = std::filesystem::u8path(r.api.plugin_dir_utf8) / "BSX.Lua.dll.ini";
                    if (!update_ini_file_entries(r.ini_mutex, ini_path, {
                        {"Changes", folder_sv, "1"},
                        {"Changes.SHA256", folder_sv, digest}
                    })) {
                        set_err("failed writing BSX.Lua.dll.ini approval entry");
                        return BSX_E_UNAVAILABLE;
                    }
                }
                {
                    std::lock_guard<std::mutex> lock(r.approval_mutex);
                    r.approved_changes_sha[std::string(folder_sv)] = digest;
                    if (std::find(r.pending_approval_reloads.begin(), r.pending_approval_reloads.end(),
                                  std::string(folder_sv)) == r.pending_approval_reloads.end()) {
                        r.pending_approval_reloads.push_back(std::string(folder_sv));
                    }
                }
                r.log(BSX_LOG_INFO, "[" + std::string(folder_sv) + "] approved changes SHA-256 via overlay: " + digest);
                return BSX_OK;
            } catch (const std::exception& e) {
                set_err(e.what());
                return BSX_E_UNAVAILABLE;
            } catch (...) {
                set_err("approval failed");
                return BSX_E_UNAVAILABLE;
            }
        }
    };
    approval_v2_api = {
        sizeof(approval_v2_api), BSX_LUA_APPROVAL_V2_VERSION, this,
        [](void* context, bsx_lua_pending_approval_v2* out, size_t capacity) -> size_t {
            try {
                if (!context) return 0;
                auto& r = *static_cast<Runtime*>(context);
                std::lock_guard<std::mutex> lock(r.approval_mutex);
                if (out && capacity) {
                    const auto n = (std::min)(capacity, r.pending_approvals_v2_snapshot.size());
                    for (std::size_t i = 0; i < n; ++i) out[i] = r.pending_approvals_v2_snapshot[i];
                }
                return r.pending_approvals_v2_snapshot.size();
            } catch (...) { return 0; }
        },
        [](void* context, const char* folder_raw, uint32_t enable_caps_mask,
           uint8_t* out_restart_required, char* err_out, size_t err_cap) -> int32_t {
            if (out_restart_required) *out_restart_required = 0;
            auto set_err = [&](std::string_view msg) {
                if (err_out && err_cap) {
                    const auto n = (std::min)(msg.size(), err_cap - 1);
                    if (n) std::memcpy(err_out, msg.data(), n);
                    err_out[n] = 0;
                }
            };
            try {
                if (!context || !folder_raw) { set_err("invalid arguments"); return BSX_E_ARGS; }
                const std::string_view folder_sv(folder_raw, strnlen(folder_raw, 128));
                if (folder_sv.size() >= 128 || !valid_script_folder_name(folder_sv)) {
                    set_err("invalid script folder name"); return BSX_E_ARGS;
                }
                auto& r = *static_cast<Runtime*>(context);
                const std::filesystem::path script_path = r.root / std::filesystem::u8path(folder_sv);
                const Directory dir(script_path);
                ScriptFiles files;
                Manifest manifest;
                std::string digest;
                files = dir.changes_snapshot();
                manifest = parse_manifest(snapshot_manifest_bytes(files));
                if (manifest.native) {
                    set_err("native tier scripts must be approved manually in BSX.Lua.dll.ini");
                    return BSX_E_UNAVAILABLE;
                }
                if (!manifest.changes && enable_caps_mask == 0) {
                    set_err("nothing to approve for this script");
                    return BSX_E_ARGS;
                }
                if (manifest.changes) {
                    digest = changes_fingerprint(files);
                    std::lock_guard<std::mutex> lock(r.approval_mutex);
                    const auto exp_it = r.expected_pending_sha.find(std::string(folder_sv));
                    if (exp_it != r.expected_pending_sha.end() && exp_it->second != digest) {
                        set_err("script files changed since load; reload before approving");
                        return BSX_E_UNAVAILABLE;
                    }
                }
                std::vector<std::tuple<std::string_view, std::string_view, std::string_view>> lua_entries;
                if (manifest.changes) {
                    lua_entries.emplace_back("Changes", folder_sv, "1");
                    lua_entries.emplace_back("Changes.SHA256", folder_sv, digest);
                }
                if (enable_caps_mask & BSX_LUA_CAP_SERVER_COMMANDS) {
                    lua_entries.emplace_back("Lua", "ServerCommands", "1");
                }
                if (enable_caps_mask & BSX_LUA_CAP_SNAPSHOT_PROVIDER) {
                    lua_entries.emplace_back("Lua", "SnapshotProvider", "1");
                }
                bool restart_needed = false;
                if (r.api.plugin_dir_utf8 && r.api.plugin_dir_utf8[0]) {
                    const auto plugin_dir = std::filesystem::u8path(r.api.plugin_dir_utf8);
                    if (!lua_entries.empty() &&
                        !update_ini_file_entries(r.ini_mutex, plugin_dir / "BSX.Lua.dll.ini", lua_entries)) {
                        set_err("failed writing BSX.Lua.dll.ini approval entry");
                        return BSX_E_UNAVAILABLE;
                    }
                    std::vector<std::pair<std::string, std::string>> bsx_entries;
                    if (enable_caps_mask & BSX_LUA_CAP_COSAVE) bsx_entries.emplace_back("CoSave", "1");
                    if (enable_caps_mask & BSX_LUA_CAP_UNCHECKED_BUILD) bsx_entries.emplace_back("UncheckedBuild", "1");
                    if (!bsx_entries.empty()) {
                        std::lock_guard<std::mutex> ini_lock(r.ini_mutex);
                        std::string err;
                        if (!core_ini::save(plugin_dir.parent_path() / "bsx.ini", bsx_entries, err)) {
                            set_err(err);
                            return BSX_E_UNAVAILABLE;
                        }
                        restart_needed = true;
                    }
                } else {
                    if (enable_caps_mask & (BSX_LUA_CAP_COSAVE | BSX_LUA_CAP_UNCHECKED_BUILD)) {
                        restart_needed = true;
                    }
                }
                if (out_restart_required) *out_restart_required = restart_needed ? 1 : 0;
                {
                    std::lock_guard<std::mutex> lock(r.approval_mutex);
                    if (manifest.changes) r.approved_changes_sha[std::string(folder_sv)] = digest;
                    r.session_enabled_caps |= enable_caps_mask;
                    r.pending_approval_requests.push_back({std::string(folder_sv), enable_caps_mask});
                }
                r.log(BSX_LOG_INFO, "[" + std::string(folder_sv) + "] approved changes + enabled requested capabilities (mask=" +
                      std::to_string(enable_caps_mask) + ")");
                return BSX_OK;
            } catch (const std::exception& e) {
                set_err(e.what());
                return BSX_E_UNAVAILABLE;
            } catch (...) {
                set_err("approval failed");
                return BSX_E_UNAVAILABLE;
            }
        }
    };
}

void Runtime::init_conflicts_service() {
    conflicts_api = {
        sizeof(conflicts_api), BSX_LUA_CONFLICTS_V1_VERSION, this,
        [](void* context, char* out_utf8, size_t capacity) -> size_t {
            try {
                if (!context) {
                    if (out_utf8 && capacity) out_utf8[0] = 0;
                    return 1;
                }
                auto& r = *static_cast<Runtime*>(context);
                const std::string json = conflicts_snapshot_json(r);
                if (out_utf8 && capacity) {
                    const auto n = (std::min)(json.size(), capacity - 1);
                    if (n) std::memcpy(out_utf8, json.data(), n);
                    out_utf8[n] = 0;
                }
                return json.size() + 1;
            } catch (...) {
                if (out_utf8 && capacity) out_utf8[0] = 0;
                return 1;
            }
        },
        [](void* context, const char* channel_raw, const char* script_id_raw,
           uint8_t has_priority, int32_t priority, uint8_t has_muted, uint8_t muted,
           char* error_utf8, size_t error_capacity) -> int32_t {
            auto set_err = [&](std::string_view msg) {
                if (error_utf8 && error_capacity) {
                    const auto n = (std::min)(msg.size(), error_capacity - 1);
                    if (n) std::memcpy(error_utf8, msg.data(), n);
                    error_utf8[n] = 0;
                }
            };
            try {
                if (!context || !channel_raw || !script_id_raw) {
                    set_err("invalid arguments");
                    return BSX_E_ARGS;
                }
                auto& r = *static_cast<Runtime*>(context);
                std::string err;
                if (!set_hook_override_entry(r, channel_raw, script_id_raw,
                                             has_priority != 0, priority,
                                             has_muted != 0, muted != 0, err)) {
                    set_err(err);
                    return BSX_E_ARGS;
                }
                r.conflicts_dirty.store(true, std::memory_order_release);
                return BSX_OK;
            } catch (const std::exception& e) {
                set_err(e.what());
                return BSX_E_UNAVAILABLE;
            } catch (...) {
                set_err("failed updating hook override");
                return BSX_E_UNAVAILABLE;
            }
        },
        [](void* context, char* error_utf8, size_t error_capacity) -> int32_t {
            auto set_err = [&](std::string_view msg) {
                if (error_utf8 && error_capacity) {
                    const auto n = (std::min)(msg.size(), error_capacity - 1);
                    if (n) std::memcpy(error_utf8, msg.data(), n);
                    error_utf8[n] = 0;
                }
            };
            try {
                if (!context) {
                    set_err("invalid arguments");
                    return BSX_E_ARGS;
                }
                auto& r = *static_cast<Runtime*>(context);
                std::string err;
                if (!clear_hook_overrides(r, err)) {
                    set_err(err);
                    return BSX_E_UNAVAILABLE;
                }
                r.conflicts_dirty.store(true, std::memory_order_release);
                return BSX_OK;
            } catch (const std::exception& e) {
                set_err(e.what());
                return BSX_E_UNAVAILABLE;
            } catch (...) {
                set_err("failed clearing hook overrides");
                return BSX_E_UNAVAILABLE;
            }
        }
    };
}

namespace {
struct ChannelSpec {
    const char* key;
    const char* channel;
    const char* target;
    double lo;
    double hi;
    bool integer;
};
constexpr ChannelSpec kHookChannels[] = {
    {"on_damage:dealt", "on_damage", "dealt", 0.0, 20.0, false},
    {"on_damage:taken", "on_damage", "taken", 0.0, 5.0, false},
    {"on_stamina_cost", "on_stamina_cost", "", 0.0, 5.0, false},
    {"on_mp_cost", "on_mp_cost", "", 0.0, 5.0, false},
    {"on_shop_price", "on_shop_price", "", 0.0, 5.0, false},
    {"on_craft_cost", "on_craft_cost", "", 0.0, 1.0, false},
    {"on_gather_mult", "on_gather_mult", "", 1.0, 10.0, true},
    {"on_parry_window", "on_parry_window", "", 0.5, 5.0, false},
    {"on_move_speed", "on_move_speed", "", 0.1, 10.0, false},
    {"on_jump_scale", "on_jump_scale", "", 0.1, 5.0, false},
    {"on_skill_xp", "on_skill_xp", "", 0.0, 100.0, false},
    {"on_durability_wear", "on_durability_wear", "", 0.0, 1.0, false},
    {"on_item_cooldown", "on_item_cooldown", "", 0.0, 10.0, false},
    {"on_loot_drop", "on_loot_drop", "", 0.0, 20.0, false},
    {"on_catch_quantity", "on_catch_quantity", "", 1.0, 100.0, true},
    {"on_trap_chance", "on_trap_chance", "", 0.0, 10.0, false},
    {"on_parry_range", "on_parry_range", "", 0.25, 5.0, false},
    {"on_wind", "on_wind", "", 0.0, 5.0, false},
    {"on_conquest_gauge", "on_conquest_gauge", "", 0.0, 5.0, false},
    {"on_boss_rush_limit", "on_boss_rush_limit", "", 0.25, 10.0, false},
    {"on_camera_distance", "on_camera_distance", "", 0.25, 4.0, false},
    {"on_camera_turn_speed", "on_camera_turn_speed", "", 0.1, 5.0, false},
    {"on_gamepad_sensitivity", "on_gamepad_sensitivity", "", 0.1, 5.0, false},
    {"on_blood_decal_lifetime", "on_blood_decal_lifetime", "", 0.05, 100.0, false},
    {"on_blood_splatter_scale", "on_blood_splatter_scale", "", 0.05, 10.0, false},
    {"on_destruction_lifetime", "on_destruction_lifetime", "", 0.05, 100.0, false},
};

std::string channel_key(const std::string& ch, const std::string& target) {
    return ch == "on_damage" ? (ch + ":" + (target.empty() ? std::string("dealt") : target)) : ch;
}

bool push_hook_value(Runtime& r, const ChannelSpec& spec, double val, std::string& error) {
    void* u = r.requirements.user;
    if (std::strcmp(spec.key, "on_damage:dealt") == 0 && r.requirements.set_damage_dealt)
        return r.requirements.set_damage_dealt(u, static_cast<float>(val), error);
    else if (std::strcmp(spec.key, "on_damage:taken") == 0 && r.requirements.set_damage_taken)
        return r.requirements.set_damage_taken(u, static_cast<float>(val), error);
    else if (std::strcmp(spec.key, "on_stamina_cost") == 0 && r.requirements.set_stamina_cost_scale)
        return r.requirements.set_stamina_cost_scale(u, static_cast<float>(val), error);
    else if (std::strcmp(spec.key, "on_mp_cost") == 0 && r.requirements.set_mp_cost_scale)
        return r.requirements.set_mp_cost_scale(u, static_cast<float>(val), error);
    else if (std::strcmp(spec.key, "on_shop_price") == 0 && r.requirements.set_shop_price_scale)
        return r.requirements.set_shop_price_scale(u, static_cast<float>(val), error);
    else if (std::strcmp(spec.key, "on_craft_cost") == 0 && r.requirements.set_craft_cost_scale)
        return r.requirements.set_craft_cost_scale(u, static_cast<float>(val), error);
    else if (std::strcmp(spec.key, "on_gather_mult") == 0 && r.requirements.set_gather_multiplier)
        return r.requirements.set_gather_multiplier(u, static_cast<int32_t>(std::lround(val)), error);
    else if (std::strcmp(spec.key, "on_parry_window") == 0 && r.requirements.set_parry_window_scale)
        return r.requirements.set_parry_window_scale(u, static_cast<float>(val), error);
    else if (std::strcmp(spec.key, "on_move_speed") == 0 && r.requirements.set_move_speed)
        return r.requirements.set_move_speed(u, static_cast<float>(val), error);
    else if (std::strcmp(spec.key, "on_jump_scale") == 0 && r.requirements.set_jump_scale)
        return r.requirements.set_jump_scale(u, static_cast<float>(val), error);
    else if (std::strcmp(spec.key, "on_skill_xp") == 0 && r.requirements.set_skill_xp_multiplier)
        return r.requirements.set_skill_xp_multiplier(u, static_cast<float>(val), error);
    else if (std::strcmp(spec.key, "on_durability_wear") == 0 && r.requirements.set_durability_wear)
        return r.requirements.set_durability_wear(u, static_cast<float>(val), error);
    else if (std::strcmp(spec.key, "on_item_cooldown") == 0 && r.requirements.set_item_cooldown_scale)
        return r.requirements.set_item_cooldown_scale(u, static_cast<float>(val), error);
    else if (std::strcmp(spec.key, "on_loot_drop") == 0 && r.requirements.set_loot_drop_scale)
        return r.requirements.set_loot_drop_scale(u, static_cast<float>(val), error);
    else if (std::strcmp(spec.key, "on_catch_quantity") == 0 && r.requirements.set_catch_quantity_scale)
        return r.requirements.set_catch_quantity_scale(u, static_cast<int32_t>(std::lround(val)), error);
    else if (std::strcmp(spec.key, "on_trap_chance") == 0 && r.requirements.set_trap_chance_scale)
        return r.requirements.set_trap_chance_scale(u, static_cast<float>(val), error);
    else if (std::strcmp(spec.key, "on_parry_range") == 0 && r.requirements.set_parry_range_scale)
        return r.requirements.set_parry_range_scale(u, static_cast<float>(val), error);
    else if (std::strcmp(spec.key, "on_wind") == 0 && r.requirements.set_wind_scale)
        return r.requirements.set_wind_scale(u, static_cast<float>(val), error);
    else if (std::strcmp(spec.key, "on_conquest_gauge") == 0 && r.requirements.set_conquest_gauge_scale)
        return r.requirements.set_conquest_gauge_scale(u, static_cast<float>(val), error);
    else if (std::strcmp(spec.key, "on_boss_rush_limit") == 0 && r.requirements.set_boss_rush_limit_scale)
        return r.requirements.set_boss_rush_limit_scale(u, static_cast<float>(val), error);
    else if (std::strcmp(spec.key, "on_camera_distance") == 0 && r.requirements.set_camera_distance_hook_scale)
        return r.requirements.set_camera_distance_hook_scale(u, static_cast<float>(val), error);
    else if (std::strcmp(spec.key, "on_camera_turn_speed") == 0 && r.requirements.set_camera_turn_speed_hook_scale)
        return r.requirements.set_camera_turn_speed_hook_scale(u, static_cast<float>(val), error);
    else if (std::strcmp(spec.key, "on_gamepad_sensitivity") == 0 && r.requirements.set_gamepad_sens_hook_scale)
        return r.requirements.set_gamepad_sens_hook_scale(u, static_cast<float>(val), error);
    else if (std::strcmp(spec.key, "on_blood_decal_lifetime") == 0 && r.requirements.set_blood_decal_lifetime_hook_scale)
        return r.requirements.set_blood_decal_lifetime_hook_scale(u, static_cast<float>(val), error);
    else if (std::strcmp(spec.key, "on_blood_splatter_scale") == 0 && r.requirements.set_blood_splatter_hook_scale)
        return r.requirements.set_blood_splatter_hook_scale(u, static_cast<float>(val), error);
    else if (std::strcmp(spec.key, "on_destruction_lifetime") == 0 && r.requirements.set_destruction_lifetime_hook_scale)
        return r.requirements.set_destruction_lifetime_hook_scale(u, static_cast<float>(val), error);
    error = "channel setter unavailable";
    return false;
}

struct GameplaySpec {
    const char* key;
    enum Kind { Float, Int, Bool, OptionalFloat } kind;
    double lo;
    double hi;
    double default_val;
    bool default_bool;
};

constexpr GameplaySpec kGameplaySpecs[] = {
    {"damage_dealt",        GameplaySpec::Float,         0.0,   20.0,  1.0,  false},
    {"damage_taken",        GameplaySpec::Float,         0.0,    5.0,  1.0,  false},
    {"stamina_cost_scale",  GameplaySpec::Float,         0.0,    5.0,  1.0,  false},
    {"mp_cost_scale",       GameplaySpec::Float,         0.0,    5.0,  1.0,  false},
    {"shop_price_scale",    GameplaySpec::Float,         0.0,    5.0,  1.0,  false},
    {"craft_cost_scale",    GameplaySpec::Float,         0.0,    1.0,  1.0,  false},
    {"gather_multiplier",   GameplaySpec::Int,           1.0,   10.0,  1.0,  false},
    {"skill_xp_multiplier", GameplaySpec::Float,         0.0,  100.0,  1.0,  false},
    {"durability_wear",     GameplaySpec::Float,         0.0,    1.0,  1.0,  false},
    {"interact_hold",       GameplaySpec::OptionalFloat, 0.0,    5.0,  0.0,  false},
    {"parry_window_scale",  GameplaySpec::Float,         0.5,    5.0,  1.0,  false},
    {"move_speed",          GameplaySpec::Float,         0.1,   10.0,  1.0,  false},
    {"jump_scale",          GameplaySpec::Float,         0.1,    5.0,  1.0,  false},
    {"fly_speed",           GameplaySpec::Float,         5.0,  200.0, 25.0,  false},
    {"menu_time_scale",     GameplaySpec::OptionalFloat, 0.0,    1.0,  1.0,  false},
    {"game_speed",          GameplaySpec::OptionalFloat, 0.05,   5.0,  1.0,  false},
    {"infinite_items",      GameplaySpec::Int,           0.0,    2.0,  0.0,  false},
    {"ammo_saving",         GameplaySpec::Bool,          0.0,    1.0,  0.0,  false},
    {"flight_freedom",      GameplaySpec::Bool,          0.0,    1.0,  0.0,  false},
    {"no_timewrap_cooldown",GameplaySpec::Bool,          0.0,    1.0,  0.0,  false},
    {"stealth",             GameplaySpec::Bool,          0.0,    1.0,  0.0,  false},
    {"no_wanted",           GameplaySpec::Bool,          0.0,    1.0,  0.0,  false},
    {"item_cooldown_scale", GameplaySpec::Float,         0.0,   10.0,  1.0,  false},
    {"loot_drop_scale",     GameplaySpec::Float,         0.0,   20.0,  1.0,  false},
    {"parry_range_scale",         GameplaySpec::Float, 0.25,  5.0, 1.0, false},
    {"wind_scale",                GameplaySpec::Float, 0.0,   5.0, 1.0, false},
    {"conquest_gauge_scale",      GameplaySpec::Float, 0.0,   5.0, 1.0, false},
    {"trap_chance_scale",         GameplaySpec::Float, 0.0,  10.0, 1.0, false},
    {"boss_rush_limit_scale",     GameplaySpec::Float, 0.25, 10.0, 1.0, false},
    {"ignore_wanted_surcharge",   GameplaySpec::Bool,  0.0,   1.0, 0.0, false},
    {"trails_enabled",            GameplaySpec::Bool,  0.0,   1.0, 1.0, true},
    {"pet_loose_loot_blocked",    GameplaySpec::Bool,  0.0,   1.0, 0.0, false},
    {"pet_body_loot_blocked",     GameplaySpec::Bool,  0.0,   1.0, 0.0, false},
    {"minigame_ban_bypass",       GameplaySpec::Bool,  0.0,   1.0, 0.0, false},
    {"dragon_anywhere",           GameplaySpec::Bool,  0.0,   1.0, 0.0, false},
    {"mount_display_stamina_lock",GameplaySpec::Bool,  0.0,   1.0, 0.0, false},
    {"fish_catch_multiplier",     GameplaySpec::Int,   1.0, 100.0, 1.0, false},
    {"bug_catch_multiplier",      GameplaySpec::Int,   1.0, 100.0, 1.0, false},
    {"attack_speed_scale",        GameplaySpec::Float, 0.1,   5.0, 1.0, false},
    {"move_speed_stat_scale",     GameplaySpec::Float, 0.1,   5.0, 1.0, false},
    {"action_speed_scale",        GameplaySpec::Float, 0.1,   5.0, 1.0, false},
    {"knockback_scale",           GameplaySpec::Float, 0.0,   5.0, 1.0, false},
    {"life_steal",                GameplaySpec::Float, 0.0,   1.0, 0.0, false},
    {"groggy_scale",              GameplaySpec::Float, 0.0,  10.0, 1.0, false},
    {"hp_regen_scale",            GameplaySpec::Float, 0.0,  10.0, 1.0, false},
    {"stamina_regen_scale",       GameplaySpec::Float, 0.0,  10.0, 1.0, false},
    {"mp_regen_scale",            GameplaySpec::Float, 0.0,  10.0, 1.0, false},
    {"no_fall_damage",            GameplaySpec::Bool,  0.0,   1.0, 0.0, false},
    {"day_speed",                 GameplaySpec::Float, 0.0,  20.0, 1.0, false},
    {"fast_travel_anywhere",      GameplaySpec::Bool,  0.0,   1.0, 0.0, false},
    {"resolution_scale",          GameplaySpec::OptionalFloat, 0.25, 2.0, 1.0, false},
    {"time_scale",                GameplaySpec::Float, 0.1,   3.0, 1.0, false},
    {"camera_fov",                GameplaySpec::OptionalFloat, 30.0, 140.0, 60.0, false},
    {"camera_roll",               GameplaySpec::Float, -180.0, 180.0, 0.0, false},
    {"free_cam",                  GameplaySpec::Bool,  0.0,   1.0, 0.0, false},
    {"free_cam_speed",            GameplaySpec::Float, 1.0, 200.0, 20.0, false},
    {"free_fly",                  GameplaySpec::Bool,  0.0,   1.0, 0.0, false},
    {"map_zoom_scale",            GameplaySpec::Float, 0.2,   4.0, 1.0, false},
    {"camera_distance_scale",     GameplaySpec::Float, 0.25,  4.0, 1.0, false},
    {"camera_offset_x",           GameplaySpec::Float, -3.0,  3.0, 0.0, false},
    {"camera_offset_y",           GameplaySpec::Float, -3.0,  3.0, 0.0, false},
    {"camera_offset_z",           GameplaySpec::Float, -5.0,  5.0, 0.0, false},
    {"camera_yaw_speed",          GameplaySpec::Float, 0.1,   5.0, 1.0, false},
    {"camera_pitch_speed",        GameplaySpec::Float, 0.1,   5.0, 1.0, false},
    {"camera_input_damping",      GameplaySpec::OptionalFloat, 0.0,   1.0, 0.0, false},
    {"camera_pivot_smoothing",    GameplaySpec::OptionalFloat, 0.0, 100.0, 0.0, false},
    {"camera_sway_scale",         GameplaySpec::Float, 0.0,   3.0, 1.0, false},
    {"camera_pitch_zoom",         GameplaySpec::Bool,  0.0,   1.0, 1.0, true},
    {"camera_shake",              GameplaySpec::Bool,  0.0,   1.0, 1.0, true},
    {"gamepad_sensitivity_x",     GameplaySpec::Float, 0.1,   5.0, 1.0, false},
    {"gamepad_sensitivity_y",     GameplaySpec::Float, 0.1,   5.0, 1.0, false},
    {"gamepad_inner_deadzone",    GameplaySpec::OptionalFloat, 0.0, 0.6, 0.15, false},
    {"gamepad_outer_deadzone",    GameplaySpec::Float, 0.0,   0.5, 0.0, false},
    {"gamepad_curve",             GameplaySpec::Float, 0.25,  4.0, 1.0, false},
    {"hud_letterbox",             GameplaySpec::Bool,  0.0,   1.0, 1.0, true},
    {"hud_letterbox_scale",       GameplaySpec::Float, 0.0,   4.0, 1.0, false},
    {"blood_decal_lifetime_scale",    GameplaySpec::Float, 0.05, 100.0, 1.0, false},
    {"blood_decal_fade_scale",        GameplaySpec::Float, 0.05,  20.0, 1.0, false},
    {"blood_splatter_scale",          GameplaySpec::Float, 0.05,  10.0, 1.0, false},
    {"blood_splatter_lifetime_scale", GameplaySpec::Float, 0.05, 100.0, 1.0, false},
    {"blood_pool_scale",              GameplaySpec::Float, 0.05,  10.0, 1.0, false},
    {"blood_pool_lifetime_scale",     GameplaySpec::Float, 0.1,   30.0, 1.0, false},
    {"blood_max_body_decals",         GameplaySpec::Int,   6.0,   32.0, 6.0, false},
    {"blood_player_only",             GameplaySpec::Bool,  0.0,    1.0, 0.0, false},
    {"blood_npc_only",                GameplaySpec::Bool,  0.0,    1.0, 0.0, false},
    {"blood_droplet_count_scale",     GameplaySpec::Float, 0.05,  20.0, 1.0, false},
    {"blood_spray_velocity_scale",    GameplaySpec::Float, 0.0,   20.0, 1.0, false},
    {"blood_gravity_scale",           GameplaySpec::Float, -5.0,  10.0, 1.0, false},
    {"blood_sim_speed_scale",         GameplaySpec::Float, 0.05,  10.0, 1.0, false},
    {"blood_opacity_scale",           GameplaySpec::Float, 0.0,   10.0, 1.0, false},
    {"blood_decal_all_surfaces",      GameplaySpec::Bool,  0.0,    1.0, 0.0, false},
    {"blood_wetness_duration_scale",  GameplaySpec::Float, 0.05, 100.0, 1.0, false},
    {"blood_crisp_decals",            GameplaySpec::Bool,  0.0,    1.0, 0.0, false},
    {"blood_tint_r",                  GameplaySpec::Float, -1.0,   2.0,-1.0, false},
    {"blood_tint_g",                  GameplaySpec::Float, -1.0,   2.0,-1.0, false},
    {"blood_tint_b",                  GameplaySpec::Float, -1.0,   2.0,-1.0, false},
    {"blood_body_wet_gloss",          GameplaySpec::Float, -1.0,   1.0,-1.0, false},
    {"blood_body_stain_opacity",      GameplaySpec::Float, -1.0,   2.5,-1.0, false},
    {"blood_body_slope_sharpness",    GameplaySpec::Float, -1.0,   1.0,-1.0, false},
    {"blood_body_scale",              GameplaySpec::Float, 0.25,   3.0, 1.0, false},
    {"blood_unlimited_pools",         GameplaySpec::Bool,  0.0,    1.0, 0.0, false},
    {"blood_multi_hit_count",         GameplaySpec::Int,   1.0,    5.0, 3.0, false},
    {"blood_weapon_lifetime_scale",   GameplaySpec::Float, 0.5,   10.0, 1.0, false},
    {"blood_weapon_opacity_scale",    GameplaySpec::Float, 0.5,    3.0, 1.0, false},
    {"blood_player_attacker_spatter", GameplaySpec::Bool,  0.0,    1.0, 0.0, false},
    {"blood_player_spatter_intensity",GameplaySpec::Float, 0.2,    3.0, 1.0, false},
    {"blood_player_duration_sec",     GameplaySpec::Float, 15.0, 300.0,90.0, false},
    {"blood_spawn_hit_pools",         GameplaySpec::Bool,  0.0,    1.0, 0.0, false},
    {"blood_corpse_bleed_pools",      GameplaySpec::Bool,  0.0,    1.0, 0.0, false},
    {"blood_arterial_spray_bursts",   GameplaySpec::Bool,  0.0,    1.0, 0.0, false},
    {"blood_footprints",              GameplaySpec::Bool,  0.0,    1.0, 0.0, false},
    {"blood_max_spawned_pools",       GameplaySpec::Int,  32.0,  256.0,128.0, false},
    {"blood_spawned_scale",           GameplaySpec::Float, 0.15,   2.5,  1.0, false},
    {"physics_destruction_lifetime_scale", GameplaySpec::Float, 0.05, 100.0, 1.0, false},
    {"physics_destruction_distance_scale", GameplaySpec::Float, 0.1,   20.0, 1.0, false},
    {"physics_destruction_max_pieces",     GameplaySpec::Int, 100.0, 10000000.0, 100000.0, false},
    {"physics_debris_fade_scale",          GameplaySpec::Float, 0.05, 100.0, 1.0, false},
    {"physics_destruction_persistent",     GameplaySpec::Bool,  0.0,    1.0, 0.0, false},
    {"physics_destruction_full_physics",   GameplaySpec::Bool,  0.0,    1.0, 0.0, false},
    {"physics_destruction_fragility",      GameplaySpec::Int,   0.0,   10.0, 0.0, false},
    {"physics_destruction_easy_shatter",   GameplaySpec::Bool,  0.0,    1.0, 0.0, false},
    {"physics_destruction_contact_scale",  GameplaySpec::Float, 0.05,  20.0, 1.0, false},
    {"physics_destruction_scatter_scale",  GameplaySpec::Float, 0.0,   10.0, 1.0, false},
    {"physics_destruction_debris_gravity", GameplaySpec::Float, -5.0,  10.0, 1.0, false},
    {"physics_destruction_debris_lin_damp",GameplaySpec::Float, -1.0,  50.0,-1.0, false},
    {"physics_destruction_debris_ang_damp",GameplaySpec::Float, -1.0,  50.0,-1.0, false},
    {"physics_destruction_debris_mass",    GameplaySpec::Float, -1.0, 500.0,-1.0, false},
    {"physics_destruction_damage_scale",   GameplaySpec::Float,  0.1, 100.0, 1.0, false},
    {"physics_destruction_one_hit",        GameplaySpec::Bool,   0.0,   1.0, 0.0, false},
    {"physics_destruction_chain_scale",    GameplaySpec::Float,  0.1,  20.0, 1.0, false},
    {"physics_destruction_debris_no_cull", GameplaySpec::Bool,   0.0,   1.0, 0.0, false},
    {"physics_destruction_debris_restit",  GameplaySpec::Float, -1.0,  0.98,-1.0, false},
    {"physics_destruction_debris_friction",GameplaySpec::Float, -1.0,   4.0,-1.0, false},
    {"physics_destruction_debris_max_lin", GameplaySpec::Float, -1.0, 500.0,-1.0, false},
    {"physics_destruction_debris_max_ang", GameplaySpec::Float, -1.0, 500.0,-1.0, false},
    {"physics_destruction_debris_density", GameplaySpec::Float, -1.0, 100.0,-1.0, false},
    {"physics_destruction_unlock_disabled",GameplaySpec::Int,    0.0,   2.0, 0.0, false},
    {"physics_air_density",                GameplaySpec::Float, -1.0,  20.0,-1.0, false},
    {"physics_world_gravity_scale",        GameplaySpec::Float, 0.0,    5.0, 1.0, false},
    {"physics_npc_collision",              GameplaySpec::Bool,  0.0,    1.0, 1.0, true},
    {"physics_ragdoll_impulse_scale",      GameplaySpec::Float, 0.0,   10.0, 1.0, false},
    {"physics_ragdoll_horizontal_scale",   GameplaySpec::Float, 0.0,   10.0, 1.0, false},
    {"physics_ragdoll_upward_lift",        GameplaySpec::Float, -20.0, 25.0, 0.0, false},
    {"physics_ragdoll_velocity_scale",     GameplaySpec::Float, 0.0,    5.0, 1.0, false},
    {"physics_ragdoll_transition_scale",   GameplaySpec::Float, 0.1,    5.0, 1.0, false},
    {"physics_corpse_lifetime_sec",        GameplaySpec::Float, 1.0, 3600.0, 10.0, false},
    {"physics_max_dead_bodies",            GameplaySpec::Int,   5.0,  500.0, 30.0, false},
    {"physics_ragdoll_instant_free_fall",  GameplaySpec::Bool,  0.0,    1.0, 0.0, false},
    {"physics_ragdoll_motor_stiffness",    GameplaySpec::Float, 0.0,    1.0, 1.0, false},
    {"physics_ragdoll_never_freeze",       GameplaySpec::Bool,  0.0,    1.0, 0.0, false},
    {"physics_ragdoll_unclamp_speed",      GameplaySpec::Bool,  0.0,    1.0, 0.0, false},
    {"physics_ragdoll_death_launch_scale", GameplaySpec::Float, 0.0,   50.0, 1.0, false},
    {"physics_ragdoll_gravity_factor",     GameplaySpec::Float, -5.0,  10.0, 1.0, false},
    {"physics_ragdoll_linear_damping",     GameplaySpec::Float, -1.0,  50.0, -1.0, false},
    {"physics_ragdoll_angular_damping",    GameplaySpec::Float, -1.0,  50.0, -1.0, false},
    {"physics_ragdoll_frame0_death",             GameplaySpec::Bool,  0.0,     1.0,   0.0, false},
    {"physics_ragdoll_no_kill_animations",     GameplaySpec::Bool,  0.0,     1.0,   0.0, false},
    {"physics_ragdoll_bypass_fatal",             GameplaySpec::Bool,  0.0,     1.0,   0.0, false},
    {"physics_ragdoll_suppress_kill_slowmo",     GameplaySpec::Int,   0.0,     2.0,   0.0, false},
    {"physics_ragdoll_suppress_finisher_camera", GameplaySpec::Int,   0.0,     2.0,   0.0, false},
    {"physics_ragdoll_reduce_hit_reactions",     GameplaySpec::Int,   0.0,     3.0,   0.0, false},
    {"physics_ragdoll_hit_flinch_enabled",       GameplaySpec::Bool,  0.0,     1.0,   0.0, false},
    {"physics_ragdoll_hit_flinch_preset",        GameplaySpec::Int,   0.0,    16.0,   7.0, false},
    {"physics_ragdoll_hit_flinch_duration",      GameplaySpec::Float, 0.05,    3.0,  0.28, false},
    {"physics_ragdoll_hit_flinch_stiffness",     GameplaySpec::Float, 0.0,     1.0,  0.45, false},
    {"physics_ragdoll_hit_flinch_impulse",       GameplaySpec::Float, 0.0,    25.0,   2.5, false},
    {"physics_ragdoll_hit_flinch_cooldown",      GameplaySpec::Float, 0.05,   10.0,  0.35, false},
    {"physics_ragdoll_heavy_hit_trips",          GameplaySpec::Bool,  0.0,     1.0,   0.0, false},
    {"physics_ragdoll_heavy_hit_min_damage",     GameplaySpec::Float, 1.0, 100000.0,  40.0, false},
    {"physics_ragdoll_heavy_hit_chance",         GameplaySpec::Float, 0.0,     1.0,  0.35, false},
    {"physics_ragdoll_heavy_hit_cooldown",       GameplaySpec::Float, 0.2,    30.0,   3.0, false},
    {"physics_ragdoll_heavy_hit_impulse",        GameplaySpec::Float, 0.0,    30.0,   4.5, false},
    {"physics_ragdoll_sprint_bump_trips",        GameplaySpec::Bool,  0.0,     1.0,   0.0, false},
    {"physics_ragdoll_sprint_bump_target",       GameplaySpec::Int,   0.0,     1.0,   0.0, false},
    {"physics_ragdoll_sprint_bump_min_speed",    GameplaySpec::Float, 1.0,    30.0,   5.2, false},
    {"physics_ragdoll_sprint_bump_cooldown",     GameplaySpec::Float, 0.2,    30.0,   3.0, false},
    {"physics_ragdoll_sprint_bump_impulse",      GameplaySpec::Float, 0.0,    30.0,   5.0, false},
    {"physics_ragdoll_hit_react_dur",            GameplaySpec::Float, 0.0,     1.0,   1.0, false},
    {"physics_ragdoll_hit_pushback",             GameplaySpec::Float, 0.0,     2.0,   1.0, false},
    {"physics_ragdoll_disable_finishers",        GameplaySpec::Int,   0.0,     2.0,   0.0, false},
    {"physics_ragdoll_finisher_hp_thresh",       GameplaySpec::Float, 0.0,     0.5,  0.25, false},
    {"physics_ragdoll_player_hitstop",           GameplaySpec::Float, 0.0,     2.0,   1.0, false},
    {"physics_ragdoll_npc_hitstop",              GameplaySpec::Float, 0.0,     2.0,   1.0, false},
    {"physics_ragdoll_player_atk_speed",         GameplaySpec::Float, 0.5,     3.0,   1.0, false},
    {"physics_ragdoll_player_rec_speed",         GameplaySpec::Float, 1.0,     3.0,   1.0, false},
    {"physics_ragdoll_npc_react_speed",          GameplaySpec::Float, 1.0,     4.0,   1.0, false},
    {"physics_ragdoll_cancel_window",            GameplaySpec::Float, 0.0,     1.0,   1.0, false},
    {"physics_ragdoll_suppress_cam_lock",        GameplaySpec::Bool,  0.0,     1.0,   0.0, false},
    {"physics_ragdoll_suppress_atk_rot",         GameplaySpec::Bool,  0.0,     1.0,   0.0, false},
    {"physics_ragdoll_motor_tau",                GameplaySpec::Float, 0.0,     5.0,   1.0, false},
    {"physics_ragdoll_motor_damping",            GameplaySpec::Float, 0.0,     5.0,   1.0, false},
    {"physics_ragdoll_motor_max_force",          GameplaySpec::Float, 0.0,     5.0,   1.0, false},
    {"physics_ragdoll_hierarchy_gain",           GameplaySpec::Float, 0.0,     5.0,   1.0, false},
    {"physics_ragdoll_impulse_mode",             GameplaySpec::Int,   0.0,     2.0,   0.0, false},
    {"physics_ragdoll_dir_falloff",              GameplaySpec::Float,-1.0,     1.0,  -1.0, false},
    {"physics_ragdoll_point_falloff",            GameplaySpec::Float,-1.0,     1.0,  -1.0, false},
    {"physics_ragdoll_corpse_piling",            GameplaySpec::Bool,  0.0,     1.0,   0.0, false},
    {"physics_ragdoll_debris_ragdolls",          GameplaySpec::Bool,  0.0,     1.0,   0.0, false},
    {"physics_ragdoll_debris_npcs",              GameplaySpec::Bool,  0.0,     1.0,   0.0, false},
    {"physics_ragdoll_corpses_npcs",             GameplaySpec::Bool,  0.0,     1.0,   0.0, false},
    {"physics_ragdoll_bowling_thresh",           GameplaySpec::Float, 0.0,    30.0,   0.0, false},
    {"world_pacify_enemies",                     GameplaySpec::Bool,  0.0,     1.0,   0.0, false},
};

const GameplaySpec* find_gameplay_spec(std::string_view key) noexcept {
    for (const auto& sp : kGameplaySpecs) {
        if (key == sp.key) return &sp;
    }
    return nullptr;
}

Runtime::GameplayTweakOriginal read_gameplay_original(Runtime& r, const GameplaySpec& sp) {
    Watchdog::HostPause pause(r.watchdog);
    Runtime::GameplayTweakOriginal out{};
    out.is_bool = (sp.kind == GameplaySpec::Bool);
    out.orig_bool = sp.default_bool;
    out.orig_num = sp.default_val;
    void* u = r.requirements.user;
    float f = static_cast<float>(sp.default_val);
    if (std::strcmp(sp.key, "damage_dealt") == 0 && r.requirements.get_damage_dealt)
        out.orig_num = r.requirements.get_damage_dealt(u);
    else if (std::strcmp(sp.key, "damage_taken") == 0 && r.requirements.get_damage_taken)
        out.orig_num = r.requirements.get_damage_taken(u);
    else if (std::strcmp(sp.key, "stamina_cost_scale") == 0 && r.requirements.get_stamina_cost_scale)
        out.orig_num = r.requirements.get_stamina_cost_scale(u);
    else if (std::strcmp(sp.key, "mp_cost_scale") == 0 && r.requirements.get_mp_cost_scale)
        out.orig_num = r.requirements.get_mp_cost_scale(u);
    else if (std::strcmp(sp.key, "shop_price_scale") == 0 && r.requirements.get_shop_price_scale)
        out.orig_num = r.requirements.get_shop_price_scale(u);
    else if (std::strcmp(sp.key, "craft_cost_scale") == 0 && r.requirements.get_craft_cost_scale)
        out.orig_num = r.requirements.get_craft_cost_scale(u);
    else if (std::strcmp(sp.key, "gather_multiplier") == 0 && r.requirements.get_gather_multiplier)
        out.orig_num = static_cast<double>(r.requirements.get_gather_multiplier(u));
    else if (std::strcmp(sp.key, "skill_xp_multiplier") == 0 && r.requirements.get_skill_xp_multiplier)
        out.orig_num = r.requirements.get_skill_xp_multiplier(u);
    else if (std::strcmp(sp.key, "durability_wear") == 0 && r.requirements.get_durability_wear)
        out.orig_num = r.requirements.get_durability_wear(u);
    else if (std::strcmp(sp.key, "interact_hold") == 0 && r.requirements.get_interact_hold) {
        out.active = r.requirements.get_interact_hold(u, f);
        out.orig_num = f;
    } else if (std::strcmp(sp.key, "parry_window_scale") == 0 && r.requirements.get_parry_window_scale)
        out.orig_num = r.requirements.get_parry_window_scale(u);
    else if (std::strcmp(sp.key, "move_speed") == 0 && r.requirements.get_move_speed)
        out.orig_num = r.requirements.get_move_speed(u);
    else if (std::strcmp(sp.key, "jump_scale") == 0 && r.requirements.get_jump_scale)
        out.orig_num = r.requirements.get_jump_scale(u);
    else if (std::strcmp(sp.key, "fly_speed") == 0 && r.requirements.get_fly_speed)
        out.orig_num = r.requirements.get_fly_speed(u);
    else if (std::strcmp(sp.key, "menu_time_scale") == 0 && r.requirements.get_menu_time_scale) {
        out.active = r.requirements.get_menu_time_scale(u, f);
        out.orig_num = f;
    } else if (std::strcmp(sp.key, "game_speed") == 0 && r.requirements.get_game_speed) {
        out.active = r.requirements.get_game_speed(u, f);
        out.orig_num = f;
    } else if (std::strcmp(sp.key, "infinite_items") == 0 && r.requirements.get_infinite_items)
        out.orig_num = static_cast<double>(r.requirements.get_infinite_items(u));
    else if (std::strcmp(sp.key, "ammo_saving") == 0 && r.requirements.get_ammo_saving)
        out.orig_bool = r.requirements.get_ammo_saving(u);
    else if (std::strcmp(sp.key, "flight_freedom") == 0 && r.requirements.get_flight_freedom)
        out.orig_bool = r.requirements.get_flight_freedom(u);
    else if (std::strcmp(sp.key, "no_timewrap_cooldown") == 0 && r.requirements.get_no_timewrap_cooldown)
        out.orig_bool = r.requirements.get_no_timewrap_cooldown(u);
    else if (std::strcmp(sp.key, "stealth") == 0 && r.requirements.get_stealth)
        out.orig_bool = r.requirements.get_stealth(u);
    else if (std::strcmp(sp.key, "no_wanted") == 0 && r.requirements.get_no_wanted)
        out.orig_bool = r.requirements.get_no_wanted(u);
    else if (std::strcmp(sp.key, "item_cooldown_scale") == 0 && r.requirements.get_item_cooldown_scale)
        out.orig_num = r.requirements.get_item_cooldown_scale(u);
    else if (std::strcmp(sp.key, "loot_drop_scale") == 0 && r.requirements.get_loot_drop_scale)
        out.orig_num = r.requirements.get_loot_drop_scale(u);
    else if (std::strcmp(sp.key, "parry_range_scale") == 0 && r.requirements.get_parry_range_scale)
        out.orig_num = r.requirements.get_parry_range_scale(u);
    else if (std::strcmp(sp.key, "wind_scale") == 0 && r.requirements.get_wind_scale)
        out.orig_num = r.requirements.get_wind_scale(u);
    else if (std::strcmp(sp.key, "conquest_gauge_scale") == 0 && r.requirements.get_conquest_gauge_scale)
        out.orig_num = r.requirements.get_conquest_gauge_scale(u);
    else if (std::strcmp(sp.key, "trap_chance_scale") == 0 && r.requirements.get_trap_chance_scale)
        out.orig_num = r.requirements.get_trap_chance_scale(u);
    else if (std::strcmp(sp.key, "boss_rush_limit_scale") == 0 && r.requirements.get_boss_rush_limit_scale)
        out.orig_num = r.requirements.get_boss_rush_limit_scale(u);
    else if (std::strcmp(sp.key, "ignore_wanted_surcharge") == 0 && r.requirements.get_ignore_wanted_surcharge)
        out.orig_bool = r.requirements.get_ignore_wanted_surcharge(u);
    else if (std::strcmp(sp.key, "trails_enabled") == 0 && r.requirements.get_trails_enabled)
        out.orig_bool = r.requirements.get_trails_enabled(u);
    else if (std::strcmp(sp.key, "pet_loose_loot_blocked") == 0 && r.requirements.get_pet_loose_loot_blocked)
        out.orig_bool = r.requirements.get_pet_loose_loot_blocked(u);
    else if (std::strcmp(sp.key, "pet_body_loot_blocked") == 0 && r.requirements.get_pet_body_loot_blocked)
        out.orig_bool = r.requirements.get_pet_body_loot_blocked(u);
    else if (std::strcmp(sp.key, "minigame_ban_bypass") == 0 && r.requirements.get_minigame_ban_bypass)
        out.orig_bool = r.requirements.get_minigame_ban_bypass(u);
    else if (std::strcmp(sp.key, "dragon_anywhere") == 0 && r.requirements.get_dragon_anywhere)
        out.orig_bool = r.requirements.get_dragon_anywhere(u);
    else if (std::strcmp(sp.key, "mount_display_stamina_lock") == 0 && r.requirements.get_mount_display_stamina_lock)
        out.orig_bool = r.requirements.get_mount_display_stamina_lock(u);
    else if (std::strcmp(sp.key, "fish_catch_multiplier") == 0 && r.requirements.get_fish_catch_multiplier)
        out.orig_num = static_cast<double>(r.requirements.get_fish_catch_multiplier(u));
    else if (std::strcmp(sp.key, "bug_catch_multiplier") == 0 && r.requirements.get_bug_catch_multiplier)
        out.orig_num = static_cast<double>(r.requirements.get_bug_catch_multiplier(u));
    else if (std::strcmp(sp.key, "attack_speed_scale") == 0 && r.requirements.get_attack_speed_scale)
        out.orig_num = r.requirements.get_attack_speed_scale(u);
    else if (std::strcmp(sp.key, "move_speed_stat_scale") == 0 && r.requirements.get_move_speed_stat_scale)
        out.orig_num = r.requirements.get_move_speed_stat_scale(u);
    else if (std::strcmp(sp.key, "action_speed_scale") == 0 && r.requirements.get_action_speed_scale)
        out.orig_num = r.requirements.get_action_speed_scale(u);
    else if (std::strcmp(sp.key, "knockback_scale") == 0 && r.requirements.get_knockback_scale)
        out.orig_num = r.requirements.get_knockback_scale(u);
    else if (std::strcmp(sp.key, "life_steal") == 0 && r.requirements.get_life_steal)
        out.orig_num = r.requirements.get_life_steal(u);
    else if (std::strcmp(sp.key, "groggy_scale") == 0 && r.requirements.get_groggy_scale)
        out.orig_num = r.requirements.get_groggy_scale(u);
    else if (std::strcmp(sp.key, "hp_regen_scale") == 0 && r.requirements.get_hp_regen_scale)
        out.orig_num = r.requirements.get_hp_regen_scale(u);
    else if (std::strcmp(sp.key, "stamina_regen_scale") == 0 && r.requirements.get_stamina_regen_scale)
        out.orig_num = r.requirements.get_stamina_regen_scale(u);
    else if (std::strcmp(sp.key, "mp_regen_scale") == 0 && r.requirements.get_mp_regen_scale)
        out.orig_num = r.requirements.get_mp_regen_scale(u);
    else if (std::strcmp(sp.key, "no_fall_damage") == 0 && r.requirements.get_no_fall_damage)
        out.orig_bool = r.requirements.get_no_fall_damage(u);
    else if (std::strcmp(sp.key, "day_speed") == 0 && r.requirements.get_day_speed)
        out.orig_num = r.requirements.get_day_speed(u);
    else if (std::strcmp(sp.key, "fast_travel_anywhere") == 0 && r.requirements.get_fast_travel_anywhere)
        out.orig_bool = r.requirements.get_fast_travel_anywhere(u);
    else if (std::strcmp(sp.key, "resolution_scale") == 0 && r.requirements.get_resolution_scale) {
        out.active = r.requirements.get_resolution_scale(u, f);
        out.orig_num = f;
    } else if (std::strcmp(sp.key, "time_scale") == 0 && r.requirements.get_time_scale)
        out.orig_num = r.requirements.get_time_scale(u);
    else if (std::strcmp(sp.key, "camera_fov") == 0 && r.requirements.get_camera_fov) {
        out.active = r.requirements.get_camera_fov(u, f);
        out.orig_num = f;
    } else if (std::strcmp(sp.key, "camera_roll") == 0 && r.requirements.get_camera_roll)
        out.orig_num = r.requirements.get_camera_roll(u);
    else if (std::strcmp(sp.key, "free_cam") == 0 && r.requirements.get_free_cam)
        out.orig_bool = r.requirements.get_free_cam(u);
    else if (std::strcmp(sp.key, "free_cam_speed") == 0 && r.requirements.get_free_cam_speed)
        out.orig_num = r.requirements.get_free_cam_speed(u);
    else if (std::strcmp(sp.key, "free_fly") == 0 && r.requirements.get_free_fly)
        out.orig_bool = r.requirements.get_free_fly(u);
    else if (std::strcmp(sp.key, "map_zoom_scale") == 0 && r.requirements.get_map_zoom_scale)
        out.orig_num = r.requirements.get_map_zoom_scale(u);
    else if (std::strcmp(sp.key, "camera_distance_scale") == 0 && r.requirements.get_camera_distance_scale)
        out.orig_num = r.requirements.get_camera_distance_scale(u);
    else if (std::strcmp(sp.key, "camera_offset_x") == 0 && r.requirements.get_camera_offset_x)
        out.orig_num = r.requirements.get_camera_offset_x(u);
    else if (std::strcmp(sp.key, "camera_offset_y") == 0 && r.requirements.get_camera_offset_y)
        out.orig_num = r.requirements.get_camera_offset_y(u);
    else if (std::strcmp(sp.key, "camera_offset_z") == 0 && r.requirements.get_camera_offset_z)
        out.orig_num = r.requirements.get_camera_offset_z(u);
    else if (std::strcmp(sp.key, "camera_yaw_speed") == 0 && r.requirements.get_camera_yaw_speed)
        out.orig_num = r.requirements.get_camera_yaw_speed(u);
    else if (std::strcmp(sp.key, "camera_pitch_speed") == 0 && r.requirements.get_camera_pitch_speed)
        out.orig_num = r.requirements.get_camera_pitch_speed(u);
    else if (std::strcmp(sp.key, "camera_input_damping") == 0 && r.requirements.get_camera_input_damping) {
        out.active = r.requirements.get_camera_input_damping(u, f);
        out.orig_num = f;
    } else if (std::strcmp(sp.key, "camera_pivot_smoothing") == 0 && r.requirements.get_camera_pivot_smoothing) {
        out.active = r.requirements.get_camera_pivot_smoothing(u, f);
        out.orig_num = f;
    } else if (std::strcmp(sp.key, "camera_sway_scale") == 0 && r.requirements.get_camera_sway_scale)
        out.orig_num = r.requirements.get_camera_sway_scale(u);
    else if (std::strcmp(sp.key, "camera_pitch_zoom") == 0 && r.requirements.get_camera_pitch_zoom)
        out.orig_bool = r.requirements.get_camera_pitch_zoom(u);
    else if (std::strcmp(sp.key, "camera_shake") == 0 && r.requirements.get_camera_shake)
        out.orig_bool = r.requirements.get_camera_shake(u);
    else if (std::strcmp(sp.key, "gamepad_sensitivity_x") == 0 && r.requirements.get_gamepad_sensitivity_x)
        out.orig_num = r.requirements.get_gamepad_sensitivity_x(u);
    else if (std::strcmp(sp.key, "gamepad_sensitivity_y") == 0 && r.requirements.get_gamepad_sensitivity_y)
        out.orig_num = r.requirements.get_gamepad_sensitivity_y(u);
    else if (std::strcmp(sp.key, "gamepad_inner_deadzone") == 0 && r.requirements.get_gamepad_inner_deadzone) {
        out.active = r.requirements.get_gamepad_inner_deadzone(u, f);
        out.orig_num = f;
    } else if (std::strcmp(sp.key, "gamepad_outer_deadzone") == 0 && r.requirements.get_gamepad_outer_deadzone)
        out.orig_num = r.requirements.get_gamepad_outer_deadzone(u);
    else if (std::strcmp(sp.key, "gamepad_curve") == 0 && r.requirements.get_gamepad_curve)
        out.orig_num = r.requirements.get_gamepad_curve(u);
    else if (std::strcmp(sp.key, "hud_letterbox") == 0 && r.requirements.get_hud_letterbox)
        out.orig_bool = r.requirements.get_hud_letterbox(u);
    else if (std::strcmp(sp.key, "hud_letterbox_scale") == 0 && r.requirements.get_hud_letterbox_scale)
        out.orig_num = r.requirements.get_hud_letterbox_scale(u);
    else if (std::strcmp(sp.key, "blood_decal_lifetime_scale") == 0 && r.requirements.get_blood_decal_lifetime_scale)
        out.orig_num = r.requirements.get_blood_decal_lifetime_scale(u);
    else if (std::strcmp(sp.key, "blood_decal_fade_scale") == 0 && r.requirements.get_blood_decal_fade_scale)
        out.orig_num = r.requirements.get_blood_decal_fade_scale(u);
    else if (std::strcmp(sp.key, "blood_splatter_scale") == 0 && r.requirements.get_blood_splatter_scale)
        out.orig_num = r.requirements.get_blood_splatter_scale(u);
    else if (std::strcmp(sp.key, "blood_splatter_lifetime_scale") == 0 && r.requirements.get_blood_splatter_lifetime_scale)
        out.orig_num = r.requirements.get_blood_splatter_lifetime_scale(u);
    else if (std::strcmp(sp.key, "blood_pool_scale") == 0 && r.requirements.get_blood_pool_scale)
        out.orig_num = r.requirements.get_blood_pool_scale(u);
    else if (std::strcmp(sp.key, "blood_pool_lifetime_scale") == 0 && r.requirements.get_blood_pool_lifetime_scale)
        out.orig_num = r.requirements.get_blood_pool_lifetime_scale(u);
    else if (std::strcmp(sp.key, "blood_max_body_decals") == 0 && r.requirements.get_blood_max_body_decals)
        out.orig_num = static_cast<double>(r.requirements.get_blood_max_body_decals(u));
    else if (std::strcmp(sp.key, "blood_player_only") == 0 && r.requirements.get_blood_player_only)
        out.orig_bool = r.requirements.get_blood_player_only(u);
    else if (std::strcmp(sp.key, "blood_npc_only") == 0 && r.requirements.get_blood_npc_only)
        out.orig_bool = r.requirements.get_blood_npc_only(u);
    else if (std::strcmp(sp.key, "blood_droplet_count_scale") == 0 && r.requirements.get_blood_droplet_count_scale)
        out.orig_num = r.requirements.get_blood_droplet_count_scale(u);
    else if (std::strcmp(sp.key, "blood_spray_velocity_scale") == 0 && r.requirements.get_blood_spray_velocity_scale)
        out.orig_num = r.requirements.get_blood_spray_velocity_scale(u);
    else if (std::strcmp(sp.key, "blood_gravity_scale") == 0 && r.requirements.get_blood_gravity_scale)
        out.orig_num = r.requirements.get_blood_gravity_scale(u);
    else if (std::strcmp(sp.key, "blood_sim_speed_scale") == 0 && r.requirements.get_blood_sim_speed_scale)
        out.orig_num = r.requirements.get_blood_sim_speed_scale(u);
    else if (std::strcmp(sp.key, "blood_opacity_scale") == 0 && r.requirements.get_blood_opacity_scale)
        out.orig_num = r.requirements.get_blood_opacity_scale(u);
    else if (std::strcmp(sp.key, "blood_decal_all_surfaces") == 0 && r.requirements.get_blood_decal_all_surfaces)
        out.orig_bool = r.requirements.get_blood_decal_all_surfaces(u);
    else if (std::strcmp(sp.key, "blood_wetness_duration_scale") == 0 && r.requirements.get_blood_wetness_duration_scale)
        out.orig_num = r.requirements.get_blood_wetness_duration_scale(u);
    else if (std::strcmp(sp.key, "blood_crisp_decals") == 0 && r.requirements.get_blood_crisp_decals)
        out.orig_bool = r.requirements.get_blood_crisp_decals(u);
    else if (std::strcmp(sp.key, "blood_tint_r") == 0 && r.requirements.get_blood_tint_r)
        out.orig_num = r.requirements.get_blood_tint_r(u);
    else if (std::strcmp(sp.key, "blood_tint_g") == 0 && r.requirements.get_blood_tint_g)
        out.orig_num = r.requirements.get_blood_tint_g(u);
    else if (std::strcmp(sp.key, "blood_tint_b") == 0 && r.requirements.get_blood_tint_b)
        out.orig_num = r.requirements.get_blood_tint_b(u);
    else if (std::strcmp(sp.key, "blood_body_wet_gloss") == 0 && r.requirements.get_blood_body_wet_gloss)
        out.orig_num = r.requirements.get_blood_body_wet_gloss(u);
    else if (std::strcmp(sp.key, "blood_body_stain_opacity") == 0 && r.requirements.get_blood_body_stain_opacity)
        out.orig_num = r.requirements.get_blood_body_stain_opacity(u);
    else if (std::strcmp(sp.key, "blood_body_slope_sharpness") == 0 && r.requirements.get_blood_body_slope_sharpness)
        out.orig_num = r.requirements.get_blood_body_slope_sharpness(u);
    else if (std::strcmp(sp.key, "blood_body_scale") == 0 && r.requirements.get_blood_body_scale)
        out.orig_num = r.requirements.get_blood_body_scale(u);
    else if (std::strcmp(sp.key, "blood_unlimited_pools") == 0 && r.requirements.get_blood_unlimited_pools)
        out.orig_bool = r.requirements.get_blood_unlimited_pools(u);
    else if (std::strcmp(sp.key, "blood_multi_hit_count") == 0 && r.requirements.get_blood_multi_hit_count)
        out.orig_num = static_cast<double>(r.requirements.get_blood_multi_hit_count(u));
    else if (std::strcmp(sp.key, "blood_weapon_lifetime_scale") == 0 && r.requirements.get_blood_weapon_lifetime_scale)
        out.orig_num = r.requirements.get_blood_weapon_lifetime_scale(u);
    else if (std::strcmp(sp.key, "blood_weapon_opacity_scale") == 0 && r.requirements.get_blood_weapon_opacity_scale)
        out.orig_num = r.requirements.get_blood_weapon_opacity_scale(u);
    else if (std::strcmp(sp.key, "blood_player_attacker_spatter") == 0 && r.requirements.get_blood_player_attacker_spatter)
        out.orig_bool = r.requirements.get_blood_player_attacker_spatter(u);
    else if (std::strcmp(sp.key, "blood_player_spatter_intensity") == 0 && r.requirements.get_blood_player_spatter_intensity)
        out.orig_num = r.requirements.get_blood_player_spatter_intensity(u);
    else if (std::strcmp(sp.key, "blood_player_duration_sec") == 0 && r.requirements.get_blood_player_duration_sec)
        out.orig_num = r.requirements.get_blood_player_duration_sec(u);
    else if (std::strcmp(sp.key, "blood_spawn_hit_pools") == 0 && r.requirements.get_blood_spawn_hit_pools)
        out.orig_bool = r.requirements.get_blood_spawn_hit_pools(u);
    else if (std::strcmp(sp.key, "blood_corpse_bleed_pools") == 0 && r.requirements.get_blood_corpse_bleed_pools)
        out.orig_bool = r.requirements.get_blood_corpse_bleed_pools(u);
    else if (std::strcmp(sp.key, "blood_arterial_spray_bursts") == 0 && r.requirements.get_blood_arterial_spray_bursts)
        out.orig_bool = r.requirements.get_blood_arterial_spray_bursts(u);
    else if (std::strcmp(sp.key, "blood_footprints") == 0 && r.requirements.get_blood_footprints)
        out.orig_bool = r.requirements.get_blood_footprints(u);
    else if (std::strcmp(sp.key, "blood_max_spawned_pools") == 0 && r.requirements.get_blood_max_spawned_pools)
        out.orig_num = static_cast<double>(r.requirements.get_blood_max_spawned_pools(u));
    else if (std::strcmp(sp.key, "blood_spawned_scale") == 0 && r.requirements.get_blood_spawned_scale)
        out.orig_num = r.requirements.get_blood_spawned_scale(u);
    auto set_physics_orig = [&]() -> bool {
        if (std::strcmp(sp.key, "physics_destruction_lifetime_scale") == 0 && r.requirements.get_destruction_lifetime_scale) {
            out.orig_num = r.requirements.get_destruction_lifetime_scale(u); return true;
        }
        if (std::strcmp(sp.key, "physics_destruction_distance_scale") == 0 && r.requirements.get_destruction_distance_scale) {
            out.orig_num = r.requirements.get_destruction_distance_scale(u); return true;
        }
        if (std::strcmp(sp.key, "physics_destruction_max_pieces") == 0 && r.requirements.get_destruction_max_pieces) {
            out.orig_num = static_cast<double>(r.requirements.get_destruction_max_pieces(u)); return true;
        }
        if (std::strcmp(sp.key, "physics_debris_fade_scale") == 0 && r.requirements.get_destruction_debris_fade_scale) {
            out.orig_num = r.requirements.get_destruction_debris_fade_scale(u); return true;
        }
        if (std::strcmp(sp.key, "physics_destruction_persistent") == 0 && r.requirements.get_destruction_persistent) {
            out.orig_bool = r.requirements.get_destruction_persistent(u); return true;
        }
        if (std::strcmp(sp.key, "physics_destruction_full_physics") == 0 && r.requirements.get_destruction_full_physics_debris) {
            out.orig_bool = r.requirements.get_destruction_full_physics_debris(u); return true;
        }
        if (std::strcmp(sp.key, "physics_npc_collision") == 0 && r.requirements.get_npc_collision) {
            out.orig_bool = r.requirements.get_npc_collision(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_impulse_scale") == 0 && r.requirements.get_ragdoll_impulse_scale) {
            out.orig_num = r.requirements.get_ragdoll_impulse_scale(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_horizontal_scale") == 0 && r.requirements.get_ragdoll_horizontal_scale) {
            out.orig_num = r.requirements.get_ragdoll_horizontal_scale(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_upward_lift") == 0 && r.requirements.get_ragdoll_upward_lift) {
            out.orig_num = r.requirements.get_ragdoll_upward_lift(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_velocity_scale") == 0 && r.requirements.get_ragdoll_velocity_scale) {
            out.orig_num = r.requirements.get_ragdoll_velocity_scale(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_transition_scale") == 0 && r.requirements.get_ragdoll_transition_scale) {
            out.orig_num = r.requirements.get_ragdoll_transition_scale(u); return true;
        }
        if (std::strcmp(sp.key, "physics_corpse_lifetime_sec") == 0 && r.requirements.get_corpse_lifetime_sec) {
            out.orig_num = r.requirements.get_corpse_lifetime_sec(u); return true;
        }
        if (std::strcmp(sp.key, "physics_max_dead_bodies") == 0 && r.requirements.get_max_dead_bodies) {
            out.orig_num = static_cast<double>(r.requirements.get_max_dead_bodies(u)); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_instant_free_fall") == 0 && r.requirements.get_ragdoll_instant_free_fall) {
            out.orig_bool = r.requirements.get_ragdoll_instant_free_fall(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_motor_stiffness") == 0 && r.requirements.get_ragdoll_motor_stiffness) {
            out.orig_num = r.requirements.get_ragdoll_motor_stiffness(u); return true;
        }
        if (std::strcmp(sp.key, "physics_destruction_fragility") == 0 && r.requirements.get_destruction_fragility) {
            out.orig_num = static_cast<double>(r.requirements.get_destruction_fragility(u)); return true;
        }
        if (std::strcmp(sp.key, "physics_destruction_easy_shatter") == 0 && r.requirements.get_destruction_easy_shatter) {
            out.orig_bool = r.requirements.get_destruction_easy_shatter(u); return true;
        }
        if (std::strcmp(sp.key, "physics_destruction_contact_scale") == 0 && r.requirements.get_destruction_contact_break_scale) {
            out.orig_num = r.requirements.get_destruction_contact_break_scale(u); return true;
        }
        if (std::strcmp(sp.key, "physics_destruction_scatter_scale") == 0 && r.requirements.get_destruction_debris_scatter_scale) {
            out.orig_num = r.requirements.get_destruction_debris_scatter_scale(u); return true;
        }
        if (std::strcmp(sp.key, "physics_destruction_debris_gravity") == 0 && r.requirements.get_destruction_debris_gravity_factor) {
            out.orig_num = r.requirements.get_destruction_debris_gravity_factor(u); return true;
        }
        if (std::strcmp(sp.key, "physics_destruction_debris_lin_damp") == 0 && r.requirements.get_destruction_debris_linear_damping) {
            out.orig_num = r.requirements.get_destruction_debris_linear_damping(u); return true;
        }
        if (std::strcmp(sp.key, "physics_destruction_debris_ang_damp") == 0 && r.requirements.get_destruction_debris_angular_damping) {
            out.orig_num = r.requirements.get_destruction_debris_angular_damping(u); return true;
        }
        if (std::strcmp(sp.key, "physics_destruction_debris_mass") == 0 && r.requirements.get_destruction_debris_mass) {
            out.orig_num = r.requirements.get_destruction_debris_mass(u); return true;
        }
        if (std::strcmp(sp.key, "physics_world_gravity_scale") == 0 && r.requirements.get_world_gravity_scale) {
            out.orig_num = r.requirements.get_world_gravity_scale(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_never_freeze") == 0 && r.requirements.get_ragdoll_never_freeze) {
            out.orig_bool = r.requirements.get_ragdoll_never_freeze(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_unclamp_speed") == 0 && r.requirements.get_ragdoll_unclamp_speed) {
            out.orig_bool = r.requirements.get_ragdoll_unclamp_speed(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_death_launch_scale") == 0 && r.requirements.get_ragdoll_death_launch_scale) {
            out.orig_num = r.requirements.get_ragdoll_death_launch_scale(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_gravity_factor") == 0 && r.requirements.get_ragdoll_gravity_factor) {
            out.orig_num = r.requirements.get_ragdoll_gravity_factor(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_linear_damping") == 0 && r.requirements.get_ragdoll_linear_damping) {
            out.orig_num = r.requirements.get_ragdoll_linear_damping(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_angular_damping") == 0 && r.requirements.get_ragdoll_angular_damping) {
            out.orig_num = r.requirements.get_ragdoll_angular_damping(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_frame0_death") == 0 && r.requirements.get_ragdoll_frame0_death) {
            out.orig_bool = r.requirements.get_ragdoll_frame0_death(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_no_kill_animations") == 0 && r.requirements.get_ragdoll_no_kill_animations) {
            out.orig_bool = r.requirements.get_ragdoll_no_kill_animations(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_bypass_fatal") == 0 && r.requirements.get_ragdoll_bypass_fatal) {
            out.orig_bool = r.requirements.get_ragdoll_bypass_fatal(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_suppress_kill_slowmo") == 0 && r.requirements.get_ragdoll_suppress_kill_slowmo) {
            out.orig_num = static_cast<double>(r.requirements.get_ragdoll_suppress_kill_slowmo(u)); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_suppress_finisher_camera") == 0 && r.requirements.get_ragdoll_suppress_finisher_camera) {
            out.orig_num = static_cast<double>(r.requirements.get_ragdoll_suppress_finisher_camera(u)); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_reduce_hit_reactions") == 0 && r.requirements.get_ragdoll_reduce_hit_reactions) {
            out.orig_num = static_cast<double>(r.requirements.get_ragdoll_reduce_hit_reactions(u)); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_hit_flinch_enabled") == 0 && r.requirements.get_ragdoll_hit_flinch_enabled) {
            out.orig_bool = r.requirements.get_ragdoll_hit_flinch_enabled(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_hit_flinch_preset") == 0 && r.requirements.get_ragdoll_hit_flinch_preset) {
            out.orig_num = static_cast<double>(r.requirements.get_ragdoll_hit_flinch_preset(u)); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_hit_flinch_duration") == 0 && r.requirements.get_ragdoll_hit_flinch_duration) {
            out.orig_num = r.requirements.get_ragdoll_hit_flinch_duration(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_hit_flinch_stiffness") == 0 && r.requirements.get_ragdoll_hit_flinch_stiffness) {
            out.orig_num = r.requirements.get_ragdoll_hit_flinch_stiffness(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_hit_flinch_impulse") == 0 && r.requirements.get_ragdoll_hit_flinch_impulse) {
            out.orig_num = r.requirements.get_ragdoll_hit_flinch_impulse(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_hit_flinch_cooldown") == 0 && r.requirements.get_ragdoll_hit_flinch_cooldown) {
            out.orig_num = r.requirements.get_ragdoll_hit_flinch_cooldown(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_heavy_hit_trips") == 0 && r.requirements.get_ragdoll_heavy_hit_trips) {
            out.orig_bool = r.requirements.get_ragdoll_heavy_hit_trips(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_heavy_hit_min_damage") == 0 && r.requirements.get_ragdoll_heavy_hit_min_damage) {
            out.orig_num = r.requirements.get_ragdoll_heavy_hit_min_damage(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_heavy_hit_chance") == 0 && r.requirements.get_ragdoll_heavy_hit_chance) {
            out.orig_num = r.requirements.get_ragdoll_heavy_hit_chance(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_heavy_hit_cooldown") == 0 && r.requirements.get_ragdoll_heavy_hit_cooldown) {
            out.orig_num = r.requirements.get_ragdoll_heavy_hit_cooldown(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_heavy_hit_impulse") == 0 && r.requirements.get_ragdoll_heavy_hit_impulse) {
            out.orig_num = r.requirements.get_ragdoll_heavy_hit_impulse(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_sprint_bump_trips") == 0 && r.requirements.get_ragdoll_sprint_bump_trips) {
            out.orig_bool = r.requirements.get_ragdoll_sprint_bump_trips(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_sprint_bump_target") == 0 && r.requirements.get_ragdoll_sprint_bump_target) {
            out.orig_num = static_cast<double>(r.requirements.get_ragdoll_sprint_bump_target(u)); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_sprint_bump_min_speed") == 0 && r.requirements.get_ragdoll_sprint_bump_min_speed) {
            out.orig_num = r.requirements.get_ragdoll_sprint_bump_min_speed(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_sprint_bump_cooldown") == 0 && r.requirements.get_ragdoll_sprint_bump_cooldown) {
            out.orig_num = r.requirements.get_ragdoll_sprint_bump_cooldown(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_sprint_bump_impulse") == 0 && r.requirements.get_ragdoll_sprint_bump_impulse) {
            out.orig_num = r.requirements.get_ragdoll_sprint_bump_impulse(u); return true;
        }
        if (std::strcmp(sp.key, "physics_destruction_damage_scale") == 0 && r.requirements.get_destruction_damage_scale) {
            out.orig_num = r.requirements.get_destruction_damage_scale(u); return true;
        }
        if (std::strcmp(sp.key, "physics_destruction_one_hit") == 0 && r.requirements.get_destruction_one_hit_destroy) {
            out.orig_bool = r.requirements.get_destruction_one_hit_destroy(u); return true;
        }
        if (std::strcmp(sp.key, "physics_destruction_chain_scale") == 0 && r.requirements.get_destruction_chain_reaction_scale) {
            out.orig_num = r.requirements.get_destruction_chain_reaction_scale(u); return true;
        }
        if (std::strcmp(sp.key, "physics_destruction_debris_no_cull") == 0 && r.requirements.get_destruction_debris_no_cull) {
            out.orig_bool = r.requirements.get_destruction_debris_no_cull(u); return true;
        }
        if (std::strcmp(sp.key, "physics_destruction_debris_restit") == 0 && r.requirements.get_destruction_debris_restitution) {
            out.orig_num = r.requirements.get_destruction_debris_restitution(u); return true;
        }
        if (std::strcmp(sp.key, "physics_destruction_debris_friction") == 0 && r.requirements.get_destruction_debris_friction) {
            out.orig_num = r.requirements.get_destruction_debris_friction(u); return true;
        }
        if (std::strcmp(sp.key, "physics_destruction_debris_max_lin") == 0 && r.requirements.get_destruction_debris_max_linear_speed) {
            out.orig_num = r.requirements.get_destruction_debris_max_linear_speed(u); return true;
        }
        if (std::strcmp(sp.key, "physics_destruction_debris_max_ang") == 0 && r.requirements.get_destruction_debris_max_angular_speed) {
            out.orig_num = r.requirements.get_destruction_debris_max_angular_speed(u); return true;
        }
        if (std::strcmp(sp.key, "physics_destruction_debris_density") == 0 && r.requirements.get_destruction_debris_density) {
            out.orig_num = r.requirements.get_destruction_debris_density(u); return true;
        }
        if (std::strcmp(sp.key, "physics_destruction_unlock_disabled") == 0 && r.requirements.get_destruction_unlock_disabled) {
            out.orig_num = static_cast<double>(r.requirements.get_destruction_unlock_disabled(u)); return true;
        }
        if (std::strcmp(sp.key, "physics_air_density") == 0 && r.requirements.get_air_density) {
            out.orig_num = r.requirements.get_air_density(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_hit_react_dur") == 0 && r.requirements.get_ragdoll_hit_reaction_duration_scale) {
            out.orig_num = r.requirements.get_ragdoll_hit_reaction_duration_scale(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_hit_pushback") == 0 && r.requirements.get_ragdoll_hit_pushback_scale) {
            out.orig_num = r.requirements.get_ragdoll_hit_pushback_scale(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_disable_finishers") == 0 && r.requirements.get_ragdoll_disable_finisher_grabs) {
            out.orig_num = static_cast<double>(r.requirements.get_ragdoll_disable_finisher_grabs(u)); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_finisher_hp_thresh") == 0 && r.requirements.get_ragdoll_finisher_hp_threshold) {
            out.orig_num = r.requirements.get_ragdoll_finisher_hp_threshold(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_player_hitstop") == 0 && r.requirements.get_ragdoll_player_hitstop_scale) {
            out.orig_num = r.requirements.get_ragdoll_player_hitstop_scale(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_npc_hitstop") == 0 && r.requirements.get_ragdoll_npc_hitstop_scale) {
            out.orig_num = r.requirements.get_ragdoll_npc_hitstop_scale(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_player_atk_speed") == 0 && r.requirements.get_ragdoll_player_attack_anim_speed) {
            out.orig_num = r.requirements.get_ragdoll_player_attack_anim_speed(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_player_rec_speed") == 0 && r.requirements.get_ragdoll_player_recovery_speed) {
            out.orig_num = r.requirements.get_ragdoll_player_recovery_speed(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_npc_react_speed") == 0 && r.requirements.get_ragdoll_npc_hit_reaction_speed) {
            out.orig_num = r.requirements.get_ragdoll_npc_hit_reaction_speed(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_cancel_window") == 0 && r.requirements.get_ragdoll_attack_cancel_window_scale) {
            out.orig_num = r.requirements.get_ragdoll_attack_cancel_window_scale(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_suppress_cam_lock") == 0 && r.requirements.get_ragdoll_suppress_combat_camera_lock) {
            out.orig_bool = r.requirements.get_ragdoll_suppress_combat_camera_lock(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_suppress_atk_rot") == 0 && r.requirements.get_ragdoll_suppress_forced_attack_rotation) {
            out.orig_bool = r.requirements.get_ragdoll_suppress_forced_attack_rotation(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_motor_tau") == 0 && r.requirements.get_ragdoll_motor_tau_scale) {
            out.orig_num = r.requirements.get_ragdoll_motor_tau_scale(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_motor_damping") == 0 && r.requirements.get_ragdoll_motor_damping_scale) {
            out.orig_num = r.requirements.get_ragdoll_motor_damping_scale(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_motor_max_force") == 0 && r.requirements.get_ragdoll_motor_max_force_scale) {
            out.orig_num = r.requirements.get_ragdoll_motor_max_force_scale(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_hierarchy_gain") == 0 && r.requirements.get_ragdoll_hierarchy_gain_scale) {
            out.orig_num = r.requirements.get_ragdoll_hierarchy_gain_scale(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_impulse_mode") == 0 && r.requirements.get_ragdoll_impulse_mode) {
            out.orig_num = static_cast<double>(r.requirements.get_ragdoll_impulse_mode(u)); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_dir_falloff") == 0 && r.requirements.get_ragdoll_directional_falloff) {
            out.orig_num = r.requirements.get_ragdoll_directional_falloff(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_point_falloff") == 0 && r.requirements.get_ragdoll_point_falloff) {
            out.orig_num = r.requirements.get_ragdoll_point_falloff(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_corpse_piling") == 0 && r.requirements.get_ragdoll_corpse_piling) {
            out.orig_bool = r.requirements.get_ragdoll_corpse_piling(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_debris_ragdolls") == 0 && r.requirements.get_ragdoll_debris_hits_ragdolls) {
            out.orig_bool = r.requirements.get_ragdoll_debris_hits_ragdolls(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_debris_npcs") == 0 && r.requirements.get_ragdoll_debris_hits_npcs) {
            out.orig_bool = r.requirements.get_ragdoll_debris_hits_npcs(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_corpses_npcs") == 0 && r.requirements.get_ragdoll_corpses_hit_npcs) {
            out.orig_bool = r.requirements.get_ragdoll_corpses_hit_npcs(u); return true;
        }
        if (std::strcmp(sp.key, "physics_ragdoll_bowling_thresh") == 0 && r.requirements.get_ragdoll_bowling_trip_threshold) {
            out.orig_num = r.requirements.get_ragdoll_bowling_trip_threshold(u); return true;
        }
        return false;
    };
    if (std::strncmp(sp.key, "physics_", 8) == 0) {
        (void)set_physics_orig();
    } else if (std::strcmp(sp.key, "world_pacify_enemies") == 0 && r.requirements.get_pacify_enemies) {
        out.orig_bool = r.requirements.get_pacify_enemies(u);
    }
    return out;
}

bool push_gameplay_value(Runtime& r, const GameplaySpec& sp, bool active, bool bool_val, double num_val, std::string& error) {
    Watchdog::HostPause pause(r.watchdog);
    void* u = r.requirements.user;
    if (std::strcmp(sp.key, "damage_dealt") == 0)
        return r.requirements.set_damage_dealt ? r.requirements.set_damage_dealt(u, static_cast<float>(num_val), error)
                                               : (error = "damage dealt control unavailable", false);
    if (std::strcmp(sp.key, "damage_taken") == 0)
        return r.requirements.set_damage_taken ? r.requirements.set_damage_taken(u, static_cast<float>(num_val), error)
                                               : (error = "damage taken control unavailable", false);
    if (std::strcmp(sp.key, "stamina_cost_scale") == 0)
        return r.requirements.set_stamina_cost_scale ? r.requirements.set_stamina_cost_scale(u, static_cast<float>(num_val), error)
                                                     : (error = "stamina cost control unavailable", false);
    if (std::strcmp(sp.key, "mp_cost_scale") == 0)
        return r.requirements.set_mp_cost_scale ? r.requirements.set_mp_cost_scale(u, static_cast<float>(num_val), error)
                                                : (error = "MP cost control unavailable", false);
    if (std::strcmp(sp.key, "shop_price_scale") == 0)
        return r.requirements.set_shop_price_scale ? r.requirements.set_shop_price_scale(u, static_cast<float>(num_val), error)
                                                   : (error = "shop price control unavailable", false);
    if (std::strcmp(sp.key, "craft_cost_scale") == 0)
        return r.requirements.set_craft_cost_scale ? r.requirements.set_craft_cost_scale(u, static_cast<float>(num_val), error)
                                                   : (error = "craft cost control unavailable", false);
    if (std::strcmp(sp.key, "gather_multiplier") == 0)
        return r.requirements.set_gather_multiplier ? r.requirements.set_gather_multiplier(u, static_cast<int32_t>(std::lround(num_val)), error)
                                                    : (error = "gather multiplier control unavailable", false);
    if (std::strcmp(sp.key, "skill_xp_multiplier") == 0)
        return r.requirements.set_skill_xp_multiplier ? r.requirements.set_skill_xp_multiplier(u, static_cast<float>(num_val), error)
                                                      : (error = "skill XP multiplier unavailable", false);
    if (std::strcmp(sp.key, "durability_wear") == 0)
        return r.requirements.set_durability_wear ? r.requirements.set_durability_wear(u, static_cast<float>(num_val), error)
                                                  : (error = "durability wear control unavailable", false);
    if (std::strcmp(sp.key, "interact_hold") == 0)
        return r.requirements.set_interact_hold ? r.requirements.set_interact_hold(u, active, static_cast<float>(num_val), error)
                                                : (error = "interaction hold control unavailable", false);
    if (std::strcmp(sp.key, "parry_window_scale") == 0)
        return r.requirements.set_parry_window_scale ? r.requirements.set_parry_window_scale(u, static_cast<float>(num_val), error)
                                                     : (error = "parry window control unavailable", false);
    if (std::strcmp(sp.key, "move_speed") == 0)
        return r.requirements.set_move_speed ? r.requirements.set_move_speed(u, static_cast<float>(num_val), error)
                                             : (error = "movement speed control unavailable", false);
    if (std::strcmp(sp.key, "jump_scale") == 0)
        return r.requirements.set_jump_scale ? r.requirements.set_jump_scale(u, static_cast<float>(num_val), error)
                                             : (error = "jump scale control unavailable", false);
    if (std::strcmp(sp.key, "fly_speed") == 0)
        return r.requirements.set_fly_speed ? r.requirements.set_fly_speed(u, static_cast<float>(num_val), error)
                                            : (error = "fly speed control unavailable", false);
    if (std::strcmp(sp.key, "menu_time_scale") == 0)
        return r.requirements.set_menu_time_scale ? r.requirements.set_menu_time_scale(u, active, static_cast<float>(num_val), error)
                                                  : (error = "menu time scale control unavailable", false);
    if (std::strcmp(sp.key, "game_speed") == 0)
        return r.requirements.set_game_speed ? r.requirements.set_game_speed(u, active, static_cast<float>(num_val), error)
                                             : (error = "game speed control unavailable", false);
    if (std::strcmp(sp.key, "infinite_items") == 0)
        return r.requirements.set_infinite_items ? r.requirements.set_infinite_items(u, static_cast<int32_t>(std::lround(num_val)), error)
                                                 : (error = "infinite items control unavailable", false);
    if (std::strcmp(sp.key, "ammo_saving") == 0)
        return r.requirements.set_ammo_saving ? r.requirements.set_ammo_saving(u, bool_val, error)
                                              : (error = "ammo saving control unavailable", false);
    if (std::strcmp(sp.key, "flight_freedom") == 0)
        return r.requirements.set_flight_freedom ? r.requirements.set_flight_freedom(u, bool_val, error)
                                                 : (error = "flight freedom control unavailable", false);
    if (std::strcmp(sp.key, "no_timewrap_cooldown") == 0)
        return r.requirements.set_no_timewrap_cooldown ? r.requirements.set_no_timewrap_cooldown(u, bool_val, error)
                                                       : (error = "time-wrap cooldown control unavailable", false);
    if (std::strcmp(sp.key, "stealth") == 0)
        return r.requirements.set_stealth ? r.requirements.set_stealth(u, bool_val, error)
                                          : (error = "stealth control unavailable", false);
    if (std::strcmp(sp.key, "no_wanted") == 0)
        return r.requirements.set_no_wanted ? r.requirements.set_no_wanted(u, bool_val, error)
                                            : (error = "wanted bypass control unavailable", false);
    if (std::strcmp(sp.key, "item_cooldown_scale") == 0)
        return r.requirements.set_item_cooldown_scale ? r.requirements.set_item_cooldown_scale(u, static_cast<float>(num_val), error)
                                                      : (error = "item cooldown scale control unavailable", false);
    if (std::strcmp(sp.key, "loot_drop_scale") == 0)
        return r.requirements.set_loot_drop_scale ? r.requirements.set_loot_drop_scale(u, static_cast<float>(num_val), error)
                                                  : (error = "loot drop scale control unavailable", false);
    if (std::strcmp(sp.key, "parry_range_scale") == 0)
        return r.requirements.set_parry_range_scale ? r.requirements.set_parry_range_scale(u, static_cast<float>(num_val), error)
                                                    : (error = "parry range control unavailable", false);
    if (std::strcmp(sp.key, "wind_scale") == 0)
        return r.requirements.set_wind_scale ? r.requirements.set_wind_scale(u, static_cast<float>(num_val), error)
                                             : (error = "wind scale control unavailable", false);
    if (std::strcmp(sp.key, "conquest_gauge_scale") == 0)
        return r.requirements.set_conquest_gauge_scale ? r.requirements.set_conquest_gauge_scale(u, static_cast<float>(num_val), error)
                                                       : (error = "conquest gauge control unavailable", false);
    if (std::strcmp(sp.key, "trap_chance_scale") == 0)
        return r.requirements.set_trap_chance_scale ? r.requirements.set_trap_chance_scale(u, static_cast<float>(num_val), error)
                                                    : (error = "trap chance control unavailable", false);
    if (std::strcmp(sp.key, "boss_rush_limit_scale") == 0)
        return r.requirements.set_boss_rush_limit_scale ? r.requirements.set_boss_rush_limit_scale(u, static_cast<float>(num_val), error)
                                                        : (error = "boss rush limit control unavailable", false);
    if (std::strcmp(sp.key, "ignore_wanted_surcharge") == 0)
        return r.requirements.set_ignore_wanted_surcharge ? r.requirements.set_ignore_wanted_surcharge(u, bool_val, error)
                                                          : (error = "wanted surcharge bypass unavailable", false);
    if (std::strcmp(sp.key, "trails_enabled") == 0)
        return r.requirements.set_trails_enabled ? r.requirements.set_trails_enabled(u, bool_val, error)
                                                 : (error = "spline trails control unavailable", false);
    if (std::strcmp(sp.key, "pet_loose_loot_blocked") == 0)
        return r.requirements.set_pet_loose_loot_blocked ? r.requirements.set_pet_loose_loot_blocked(u, bool_val, error)
                                                         : (error = "pet loose loot control unavailable", false);
    if (std::strcmp(sp.key, "pet_body_loot_blocked") == 0)
        return r.requirements.set_pet_body_loot_blocked ? r.requirements.set_pet_body_loot_blocked(u, bool_val, error)
                                                        : (error = "pet body loot control unavailable", false);
    if (std::strcmp(sp.key, "minigame_ban_bypass") == 0)
        return r.requirements.set_minigame_ban_bypass ? r.requirements.set_minigame_ban_bypass(u, bool_val, error)
                                                      : (error = "minigame ban bypass unavailable", false);
    if (std::strcmp(sp.key, "dragon_anywhere") == 0)
        return r.requirements.set_dragon_anywhere ? r.requirements.set_dragon_anywhere(u, bool_val, error)
                                                  : (error = "dragon summon control unavailable", false);
    if (std::strcmp(sp.key, "mount_display_stamina_lock") == 0)
        return r.requirements.set_mount_display_stamina_lock ? r.requirements.set_mount_display_stamina_lock(u, bool_val, error)
                                                             : (error = "mount display stamina lock unavailable", false);
    if (std::strcmp(sp.key, "fish_catch_multiplier") == 0)
        return r.requirements.set_fish_catch_multiplier ? r.requirements.set_fish_catch_multiplier(u, static_cast<int32_t>(std::lround(num_val)), error)
                                                        : (error = "fish catch multiplier unavailable", false);
    if (std::strcmp(sp.key, "bug_catch_multiplier") == 0)
        return r.requirements.set_bug_catch_multiplier ? r.requirements.set_bug_catch_multiplier(u, static_cast<int32_t>(std::lround(num_val)), error)
                                                       : (error = "bug catch multiplier unavailable", false);
    if (std::strcmp(sp.key, "attack_speed_scale") == 0)
        return r.requirements.set_attack_speed_scale ? r.requirements.set_attack_speed_scale(u, static_cast<float>(num_val), error)
                                                     : (error = "attack speed scale unavailable", false);
    if (std::strcmp(sp.key, "move_speed_stat_scale") == 0)
        return r.requirements.set_move_speed_stat_scale ? r.requirements.set_move_speed_stat_scale(u, static_cast<float>(num_val), error)
                                                        : (error = "move speed stat scale unavailable", false);
    if (std::strcmp(sp.key, "action_speed_scale") == 0)
        return r.requirements.set_action_speed_scale ? r.requirements.set_action_speed_scale(u, static_cast<float>(num_val), error)
                                                     : (error = "action speed scale unavailable", false);
    if (std::strcmp(sp.key, "knockback_scale") == 0)
        return r.requirements.set_knockback_scale ? r.requirements.set_knockback_scale(u, static_cast<float>(num_val), error)
                                                  : (error = "knockback scale unavailable", false);
    if (std::strcmp(sp.key, "life_steal") == 0)
        return r.requirements.set_life_steal ? r.requirements.set_life_steal(u, static_cast<float>(num_val), error)
                                           : (error = "life steal control unavailable", false);
    if (std::strcmp(sp.key, "groggy_scale") == 0)
        return r.requirements.set_groggy_scale ? r.requirements.set_groggy_scale(u, static_cast<float>(num_val), error)
                                               : (error = "groggy scale unavailable", false);
    if (std::strcmp(sp.key, "hp_regen_scale") == 0)
        return r.requirements.set_hp_regen_scale ? r.requirements.set_hp_regen_scale(u, static_cast<float>(num_val), error)
                                                 : (error = "HP regen scale unavailable", false);
    if (std::strcmp(sp.key, "stamina_regen_scale") == 0)
        return r.requirements.set_stamina_regen_scale ? r.requirements.set_stamina_regen_scale(u, static_cast<float>(num_val), error)
                                                      : (error = "stamina regen scale unavailable", false);
    if (std::strcmp(sp.key, "mp_regen_scale") == 0)
        return r.requirements.set_mp_regen_scale ? r.requirements.set_mp_regen_scale(u, static_cast<float>(num_val), error)
                                                 : (error = "MP regen scale unavailable", false);
    if (std::strcmp(sp.key, "no_fall_damage") == 0)
        return r.requirements.set_no_fall_damage ? r.requirements.set_no_fall_damage(u, bool_val, error)
                                                 : (error = "no fall damage control unavailable", false);
    if (std::strcmp(sp.key, "day_speed") == 0)
        return r.requirements.set_day_speed ? r.requirements.set_day_speed(u, static_cast<float>(num_val), error)
                                            : (error = "day speed control unavailable", false);
    if (std::strcmp(sp.key, "fast_travel_anywhere") == 0)
        return r.requirements.set_fast_travel_anywhere ? r.requirements.set_fast_travel_anywhere(u, bool_val, error)
                                                       : (error = "fast travel unlock unavailable", false);
    if (std::strcmp(sp.key, "resolution_scale") == 0)
        return r.requirements.set_resolution_scale ? r.requirements.set_resolution_scale(u, active, static_cast<float>(num_val), error)
                                                   : (error = "resolution scale control unavailable", false);
    if (std::strcmp(sp.key, "time_scale") == 0)
        return r.requirements.set_time_scale ? r.requirements.set_time_scale(u, static_cast<float>(num_val), error)
                                             : (error = "world time scale control unavailable", false);
    if (std::strcmp(sp.key, "camera_fov") == 0)
        return r.requirements.set_camera_fov ? r.requirements.set_camera_fov(u, active, static_cast<float>(num_val), error)
                                             : (error = "camera FOV control unavailable", false);
    if (std::strcmp(sp.key, "camera_roll") == 0)
        return r.requirements.set_camera_roll ? r.requirements.set_camera_roll(u, static_cast<float>(num_val), error)
                                              : (error = "camera roll control unavailable", false);
    if (std::strcmp(sp.key, "free_cam") == 0)
        return r.requirements.set_free_cam ? r.requirements.set_free_cam(u, bool_val, error)
                                           : (error = "free cam control unavailable", false);
    if (std::strcmp(sp.key, "free_cam_speed") == 0)
        return r.requirements.set_free_cam_speed ? r.requirements.set_free_cam_speed(u, static_cast<float>(num_val), error)
                                                 : (error = "free cam speed control unavailable", false);
    if (std::strcmp(sp.key, "free_fly") == 0)
        return r.requirements.set_free_fly ? r.requirements.set_free_fly(u, bool_val, error)
                                           : (error = "free fly control unavailable", false);
    if (std::strcmp(sp.key, "map_zoom_scale") == 0)
        return r.requirements.set_map_zoom_scale ? r.requirements.set_map_zoom_scale(u, static_cast<float>(num_val), error)
                                                 : (error = "map zoom control unavailable", false);
    if (std::strcmp(sp.key, "camera_distance_scale") == 0)
        return r.requirements.set_camera_distance_scale ? r.requirements.set_camera_distance_scale(u, static_cast<float>(num_val), error)
                                                        : (error = "camera distance control unavailable", false);
    if (std::strcmp(sp.key, "camera_offset_x") == 0)
        return r.requirements.set_camera_offset_x ? r.requirements.set_camera_offset_x(u, static_cast<float>(num_val), error)
                                                  : (error = "camera offset X control unavailable", false);
    if (std::strcmp(sp.key, "camera_offset_y") == 0)
        return r.requirements.set_camera_offset_y ? r.requirements.set_camera_offset_y(u, static_cast<float>(num_val), error)
                                                  : (error = "camera offset Y control unavailable", false);
    if (std::strcmp(sp.key, "camera_offset_z") == 0)
        return r.requirements.set_camera_offset_z ? r.requirements.set_camera_offset_z(u, static_cast<float>(num_val), error)
                                                  : (error = "camera offset Z control unavailable", false);
    if (std::strcmp(sp.key, "camera_yaw_speed") == 0)
        return r.requirements.set_camera_yaw_speed ? r.requirements.set_camera_yaw_speed(u, static_cast<float>(num_val), error)
                                                   : (error = "camera yaw speed control unavailable", false);
    if (std::strcmp(sp.key, "camera_pitch_speed") == 0)
        return r.requirements.set_camera_pitch_speed ? r.requirements.set_camera_pitch_speed(u, static_cast<float>(num_val), error)
                                                     : (error = "camera pitch speed control unavailable", false);
    if (std::strcmp(sp.key, "camera_input_damping") == 0)
        return r.requirements.set_camera_input_damping ? r.requirements.set_camera_input_damping(u, active, static_cast<float>(num_val), error)
                                                       : (error = "camera input damping control unavailable", false);
    if (std::strcmp(sp.key, "camera_pivot_smoothing") == 0)
        return r.requirements.set_camera_pivot_smoothing ? r.requirements.set_camera_pivot_smoothing(u, active, static_cast<float>(num_val), error)
                                                         : (error = "camera pivot smoothing control unavailable", false);
    if (std::strcmp(sp.key, "camera_sway_scale") == 0)
        return r.requirements.set_camera_sway_scale ? r.requirements.set_camera_sway_scale(u, static_cast<float>(num_val), error)
                                                    : (error = "camera sway control unavailable", false);
    if (std::strcmp(sp.key, "camera_pitch_zoom") == 0)
        return r.requirements.set_camera_pitch_zoom ? r.requirements.set_camera_pitch_zoom(u, bool_val, error)
                                                    : (error = "camera pitch zoom control unavailable", false);
    if (std::strcmp(sp.key, "camera_shake") == 0)
        return r.requirements.set_camera_shake ? r.requirements.set_camera_shake(u, bool_val, error)
                                               : (error = "camera shake control unavailable", false);
    if (std::strcmp(sp.key, "gamepad_sensitivity_x") == 0)
        return r.requirements.set_gamepad_sensitivity_x ? r.requirements.set_gamepad_sensitivity_x(u, static_cast<float>(num_val), error)
                                                        : (error = "gamepad sensitivity X control unavailable", false);
    if (std::strcmp(sp.key, "gamepad_sensitivity_y") == 0)
        return r.requirements.set_gamepad_sensitivity_y ? r.requirements.set_gamepad_sensitivity_y(u, static_cast<float>(num_val), error)
                                                        : (error = "gamepad sensitivity Y control unavailable", false);
    if (std::strcmp(sp.key, "gamepad_inner_deadzone") == 0)
        return r.requirements.set_gamepad_inner_deadzone ? r.requirements.set_gamepad_inner_deadzone(u, active, static_cast<float>(num_val), error)
                                                         : (error = "gamepad inner deadzone control unavailable", false);
    if (std::strcmp(sp.key, "gamepad_outer_deadzone") == 0)
        return r.requirements.set_gamepad_outer_deadzone ? r.requirements.set_gamepad_outer_deadzone(u, static_cast<float>(num_val), error)
                                                         : (error = "gamepad outer deadzone control unavailable", false);
    if (std::strcmp(sp.key, "gamepad_curve") == 0)
        return r.requirements.set_gamepad_curve ? r.requirements.set_gamepad_curve(u, static_cast<float>(num_val), error)
                                                : (error = "gamepad curve control unavailable", false);
    if (std::strcmp(sp.key, "hud_letterbox") == 0)
        return r.requirements.set_hud_letterbox ? r.requirements.set_hud_letterbox(u, bool_val, error)
                                                : (error = "hud letterbox control unavailable", false);
    if (std::strcmp(sp.key, "hud_letterbox_scale") == 0)
        return r.requirements.set_hud_letterbox_scale ? r.requirements.set_hud_letterbox_scale(u, static_cast<float>(num_val), error)
                                                      : (error = "hud letterbox scale control unavailable", false);
    if (std::strcmp(sp.key, "blood_decal_lifetime_scale") == 0)
        return r.requirements.set_blood_decal_lifetime_scale ? r.requirements.set_blood_decal_lifetime_scale(u, static_cast<float>(num_val), error)
                                                             : (error = "blood decal lifetime control unavailable", false);
    if (std::strcmp(sp.key, "blood_decal_fade_scale") == 0)
        return r.requirements.set_blood_decal_fade_scale ? r.requirements.set_blood_decal_fade_scale(u, static_cast<float>(num_val), error)
                                                         : (error = "blood decal fade control unavailable", false);
    if (std::strcmp(sp.key, "blood_splatter_scale") == 0)
        return r.requirements.set_blood_splatter_scale ? r.requirements.set_blood_splatter_scale(u, static_cast<float>(num_val), error)
                                                       : (error = "blood splatter scale control unavailable", false);
    if (std::strcmp(sp.key, "blood_splatter_lifetime_scale") == 0)
        return r.requirements.set_blood_splatter_lifetime_scale ? r.requirements.set_blood_splatter_lifetime_scale(u, static_cast<float>(num_val), error)
                                                                : (error = "blood splatter lifetime control unavailable", false);
    if (std::strcmp(sp.key, "blood_pool_scale") == 0)
        return r.requirements.set_blood_pool_scale ? r.requirements.set_blood_pool_scale(u, static_cast<float>(num_val), error)
                                                   : (error = "blood pool scale control unavailable", false);
    if (std::strcmp(sp.key, "blood_pool_lifetime_scale") == 0)
        return r.requirements.set_blood_pool_lifetime_scale ? r.requirements.set_blood_pool_lifetime_scale(u, static_cast<float>(num_val), error)
                                                            : (error = "blood pool lifetime control unavailable", false);
    if (std::strcmp(sp.key, "blood_max_body_decals") == 0)
        return r.requirements.set_blood_max_body_decals ? r.requirements.set_blood_max_body_decals(u, static_cast<int32_t>(std::lround(num_val)), error)
                                                        : (error = "blood max body decals control unavailable", false);
    if (std::strcmp(sp.key, "blood_player_only") == 0)
        return r.requirements.set_blood_player_only ? r.requirements.set_blood_player_only(u, bool_val, error)
                                                    : (error = "blood player filter unavailable", false);
    if (std::strcmp(sp.key, "blood_npc_only") == 0)
        return r.requirements.set_blood_npc_only ? r.requirements.set_blood_npc_only(u, bool_val, error)
                                                 : (error = "blood NPC filter unavailable", false);
    if (std::strcmp(sp.key, "blood_droplet_count_scale") == 0)
        return r.requirements.set_blood_droplet_count_scale ? r.requirements.set_blood_droplet_count_scale(u, static_cast<float>(num_val), error)
                                                            : (error = "blood droplet count control unavailable", false);
    if (std::strcmp(sp.key, "blood_spray_velocity_scale") == 0)
        return r.requirements.set_blood_spray_velocity_scale ? r.requirements.set_blood_spray_velocity_scale(u, static_cast<float>(num_val), error)
                                                             : (error = "blood spray velocity control unavailable", false);
    if (std::strcmp(sp.key, "blood_gravity_scale") == 0)
        return r.requirements.set_blood_gravity_scale ? r.requirements.set_blood_gravity_scale(u, static_cast<float>(num_val), error)
                                                      : (error = "blood gravity control unavailable", false);
    if (std::strcmp(sp.key, "blood_sim_speed_scale") == 0)
        return r.requirements.set_blood_sim_speed_scale ? r.requirements.set_blood_sim_speed_scale(u, static_cast<float>(num_val), error)
                                                        : (error = "blood sim speed control unavailable", false);
    if (std::strcmp(sp.key, "blood_opacity_scale") == 0)
        return r.requirements.set_blood_opacity_scale ? r.requirements.set_blood_opacity_scale(u, static_cast<float>(num_val), error)
                                                      : (error = "blood opacity control unavailable", false);
    if (std::strcmp(sp.key, "blood_decal_all_surfaces") == 0)
        return r.requirements.set_blood_decal_all_surfaces ? r.requirements.set_blood_decal_all_surfaces(u, bool_val, error)
                                                           : (error = "blood decal_all_surfaces control unavailable", false);
    if (std::strcmp(sp.key, "blood_wetness_duration_scale") == 0)
        return r.requirements.set_blood_wetness_duration_scale ? r.requirements.set_blood_wetness_duration_scale(u, static_cast<float>(num_val), error)
                                                               : (error = "blood wetness duration control unavailable", false);
    if (std::strcmp(sp.key, "blood_crisp_decals") == 0)
        return r.requirements.set_blood_crisp_decals ? r.requirements.set_blood_crisp_decals(u, bool_val, error)
                                                     : (error = "crisp blood decals control unavailable", false);
    if (std::strcmp(sp.key, "blood_tint_r") == 0)
        return r.requirements.set_blood_tint_r ? r.requirements.set_blood_tint_r(u, static_cast<float>(num_val), error)
                                               : (error = "blood tint R control unavailable", false);
    if (std::strcmp(sp.key, "blood_tint_g") == 0)
        return r.requirements.set_blood_tint_g ? r.requirements.set_blood_tint_g(u, static_cast<float>(num_val), error)
                                               : (error = "blood tint G control unavailable", false);
    if (std::strcmp(sp.key, "blood_tint_b") == 0)
        return r.requirements.set_blood_tint_b ? r.requirements.set_blood_tint_b(u, static_cast<float>(num_val), error)
                                               : (error = "blood tint B control unavailable", false);
    if (std::strcmp(sp.key, "blood_body_wet_gloss") == 0)
        return r.requirements.set_blood_body_wet_gloss ? r.requirements.set_blood_body_wet_gloss(u, static_cast<float>(num_val), error)
                                                       : (error = "body blood wet gloss control unavailable", false);
    if (std::strcmp(sp.key, "blood_body_stain_opacity") == 0)
        return r.requirements.set_blood_body_stain_opacity ? r.requirements.set_blood_body_stain_opacity(u, static_cast<float>(num_val), error)
                                                           : (error = "body blood stain opacity control unavailable", false);
    if (std::strcmp(sp.key, "blood_body_slope_sharpness") == 0)
        return r.requirements.set_blood_body_slope_sharpness ? r.requirements.set_blood_body_slope_sharpness(u, static_cast<float>(num_val), error)
                                                             : (error = "body blood slope sharpness control unavailable", false);
    if (std::strcmp(sp.key, "blood_body_scale") == 0)
        return r.requirements.set_blood_body_scale ? r.requirements.set_blood_body_scale(u, static_cast<float>(num_val), error)
                                                   : (error = "body blood scale control unavailable", false);
    if (std::strcmp(sp.key, "blood_unlimited_pools") == 0)
        return r.requirements.set_blood_unlimited_pools ? r.requirements.set_blood_unlimited_pools(u, bool_val, error)
                                                        : (error = "unlimited blood pools control unavailable", false);
    if (std::strcmp(sp.key, "blood_multi_hit_count") == 0)
        return r.requirements.set_blood_multi_hit_count ? r.requirements.set_blood_multi_hit_count(u, static_cast<int32_t>(std::lround(num_val)), error)
                                                        : (error = "multi-hit blood count control unavailable", false);
    if (std::strcmp(sp.key, "blood_weapon_lifetime_scale") == 0)
        return r.requirements.set_blood_weapon_lifetime_scale ? r.requirements.set_blood_weapon_lifetime_scale(u, static_cast<float>(num_val), error)
                                                              : (error = "weapon blood lifetime control unavailable", false);
    if (std::strcmp(sp.key, "blood_weapon_opacity_scale") == 0)
        return r.requirements.set_blood_weapon_opacity_scale ? r.requirements.set_blood_weapon_opacity_scale(u, static_cast<float>(num_val), error)
                                                             : (error = "weapon blood opacity control unavailable", false);
    if (std::strcmp(sp.key, "blood_player_attacker_spatter") == 0)
        return r.requirements.set_blood_player_attacker_spatter ? r.requirements.set_blood_player_attacker_spatter(u, bool_val, error)
                                                                : (error = "player attacker spatter control unavailable", false);
    if (std::strcmp(sp.key, "blood_player_spatter_intensity") == 0)
        return r.requirements.set_blood_player_spatter_intensity ? r.requirements.set_blood_player_spatter_intensity(u, static_cast<float>(num_val), error)
                                                                 : (error = "player spatter intensity control unavailable", false);
    if (std::strcmp(sp.key, "blood_player_duration_sec") == 0)
        return r.requirements.set_blood_player_duration_sec ? r.requirements.set_blood_player_duration_sec(u, static_cast<float>(num_val), error)
                                                            : (error = "player blood duration control unavailable", false);
    if (std::strcmp(sp.key, "blood_spawn_hit_pools") == 0)
        return r.requirements.set_blood_spawn_hit_pools ? r.requirements.set_blood_spawn_hit_pools(u, bool_val, error)
                                                        : (error = "spawn hit blood pools control unavailable", false);
    if (std::strcmp(sp.key, "blood_corpse_bleed_pools") == 0)
        return r.requirements.set_blood_corpse_bleed_pools ? r.requirements.set_blood_corpse_bleed_pools(u, bool_val, error)
                                                           : (error = "corpse bleed pools control unavailable", false);
    if (std::strcmp(sp.key, "blood_arterial_spray_bursts") == 0)
        return r.requirements.set_blood_arterial_spray_bursts ? r.requirements.set_blood_arterial_spray_bursts(u, bool_val, error)
                                                              : (error = "arterial spray bursts control unavailable", false);
    if (std::strcmp(sp.key, "blood_footprints") == 0)
        return r.requirements.set_blood_footprints ? r.requirements.set_blood_footprints(u, bool_val, error)
                                                   : (error = "bloody footprints control unavailable", false);
    if (std::strcmp(sp.key, "blood_max_spawned_pools") == 0)
        return r.requirements.set_blood_max_spawned_pools ? r.requirements.set_blood_max_spawned_pools(u, static_cast<int32_t>(std::lround(num_val)), error)
                                                          : (error = "max spawned blood pools control unavailable", false);
    if (std::strcmp(sp.key, "blood_spawned_scale") == 0)
        return r.requirements.set_blood_spawned_scale ? r.requirements.set_blood_spawned_scale(u, static_cast<float>(num_val), error)
                                                      : (error = "spawned blood scale control unavailable", false);
    if (std::strcmp(sp.key, "physics_destruction_lifetime_scale") == 0)
        return r.requirements.set_destruction_lifetime_scale ? r.requirements.set_destruction_lifetime_scale(u, static_cast<float>(num_val), error)
                                                             : (error = "destruction lifetime control unavailable", false);
    if (std::strcmp(sp.key, "physics_destruction_distance_scale") == 0)
        return r.requirements.set_destruction_distance_scale ? r.requirements.set_destruction_distance_scale(u, static_cast<float>(num_val), error)
                                                             : (error = "destruction distance control unavailable", false);
    if (std::strcmp(sp.key, "physics_destruction_max_pieces") == 0)
        return r.requirements.set_destruction_max_pieces ? r.requirements.set_destruction_max_pieces(u, static_cast<int32_t>(std::lround(num_val)), error)
                                                         : (error = "destruction max pieces control unavailable", false);
    if (std::strcmp(sp.key, "physics_debris_fade_scale") == 0)
        return r.requirements.set_destruction_debris_fade_scale ? r.requirements.set_destruction_debris_fade_scale(u, static_cast<float>(num_val), error)
                                                                : (error = "destruction debris fade control unavailable", false);
    if (std::strcmp(sp.key, "physics_destruction_persistent") == 0)
        return r.requirements.set_destruction_persistent ? r.requirements.set_destruction_persistent(u, bool_val, error)
                                                         : (error = "persistent destruction control unavailable", false);
    if (std::strcmp(sp.key, "physics_destruction_full_physics") == 0)
        return r.requirements.set_destruction_full_physics_debris ? r.requirements.set_destruction_full_physics_debris(u, bool_val, error)
                                                                   : (error = "full-physics debris control unavailable", false);
    if (std::strcmp(sp.key, "physics_npc_collision") == 0)
        return r.requirements.set_npc_collision ? r.requirements.set_npc_collision(u, bool_val, error)
                                                : (error = "NPC collision control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_impulse_scale") == 0)
        return r.requirements.set_ragdoll_impulse_scale ? r.requirements.set_ragdoll_impulse_scale(u, static_cast<float>(num_val), error)
                                                        : (error = "ragdoll impulse scale unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_horizontal_scale") == 0)
        return r.requirements.set_ragdoll_horizontal_scale ? r.requirements.set_ragdoll_horizontal_scale(u, static_cast<float>(num_val), error)
                                                           : (error = "ragdoll horizontal scale unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_upward_lift") == 0)
        return r.requirements.set_ragdoll_upward_lift ? r.requirements.set_ragdoll_upward_lift(u, static_cast<float>(num_val), error)
                                                      : (error = "ragdoll upward lift unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_velocity_scale") == 0)
        return r.requirements.set_ragdoll_velocity_scale ? r.requirements.set_ragdoll_velocity_scale(u, static_cast<float>(num_val), error)
                                                         : (error = "ragdoll velocity scale unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_transition_scale") == 0)
        return r.requirements.set_ragdoll_transition_scale ? r.requirements.set_ragdoll_transition_scale(u, static_cast<float>(num_val), error)
                                                           : (error = "ragdoll transition scale unavailable", false);
    if (std::strcmp(sp.key, "physics_corpse_lifetime_sec") == 0)
        return r.requirements.set_corpse_lifetime_sec ? r.requirements.set_corpse_lifetime_sec(u, static_cast<float>(num_val), error)
                                                      : (error = "corpse lifetime control unavailable", false);
    if (std::strcmp(sp.key, "physics_max_dead_bodies") == 0)
        return r.requirements.set_max_dead_bodies ? r.requirements.set_max_dead_bodies(u, static_cast<int32_t>(std::lround(num_val)), error)
                                                  : (error = "max dead bodies control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_instant_free_fall") == 0)
        return r.requirements.set_ragdoll_instant_free_fall ? r.requirements.set_ragdoll_instant_free_fall(u, bool_val, error)
                                                            : (error = "ragdoll instant free-fall control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_motor_stiffness") == 0)
        return r.requirements.set_ragdoll_motor_stiffness ? r.requirements.set_ragdoll_motor_stiffness(u, static_cast<float>(num_val), error)
                                                          : (error = "ragdoll motor stiffness control unavailable", false);
    if (std::strcmp(sp.key, "physics_destruction_fragility") == 0)
        return r.requirements.set_destruction_fragility ? r.requirements.set_destruction_fragility(u, static_cast<int32_t>(std::lround(num_val)), error)
                                                        : (error = "destruction fragility control unavailable", false);
    if (std::strcmp(sp.key, "physics_destruction_easy_shatter") == 0)
        return r.requirements.set_destruction_easy_shatter ? r.requirements.set_destruction_easy_shatter(u, bool_val, error)
                                                           : (error = "destruction easy-shatter control unavailable", false);
    if (std::strcmp(sp.key, "physics_destruction_contact_scale") == 0)
        return r.requirements.set_destruction_contact_break_scale ? r.requirements.set_destruction_contact_break_scale(u, static_cast<float>(num_val), error)
                                                                  : (error = "destruction contact-break scale unavailable", false);
    if (std::strcmp(sp.key, "physics_destruction_scatter_scale") == 0)
        return r.requirements.set_destruction_debris_scatter_scale ? r.requirements.set_destruction_debris_scatter_scale(u, static_cast<float>(num_val), error)
                                                                   : (error = "destruction debris-scatter scale unavailable", false);
    if (std::strcmp(sp.key, "physics_destruction_debris_gravity") == 0)
        return r.requirements.set_destruction_debris_gravity_factor ? r.requirements.set_destruction_debris_gravity_factor(u, static_cast<float>(num_val), error)
                                                                    : (error = "destruction debris gravity factor unavailable", false);
    if (std::strcmp(sp.key, "physics_destruction_debris_lin_damp") == 0)
        return r.requirements.set_destruction_debris_linear_damping ? r.requirements.set_destruction_debris_linear_damping(u, static_cast<float>(num_val), error)
                                                                    : (error = "destruction debris linear damping unavailable", false);
    if (std::strcmp(sp.key, "physics_destruction_debris_ang_damp") == 0)
        return r.requirements.set_destruction_debris_angular_damping ? r.requirements.set_destruction_debris_angular_damping(u, static_cast<float>(num_val), error)
                                                                     : (error = "destruction debris angular damping unavailable", false);
    if (std::strcmp(sp.key, "physics_destruction_debris_mass") == 0)
        return r.requirements.set_destruction_debris_mass ? r.requirements.set_destruction_debris_mass(u, static_cast<float>(num_val), error)
                                                          : (error = "destruction debris mass unavailable", false);
    if (std::strcmp(sp.key, "physics_world_gravity_scale") == 0)
        return r.requirements.set_world_gravity_scale ? r.requirements.set_world_gravity_scale(u, static_cast<float>(num_val), error)
                                                      : (error = "world gravity scale control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_never_freeze") == 0)
        return r.requirements.set_ragdoll_never_freeze ? r.requirements.set_ragdoll_never_freeze(u, bool_val, error)
                                                       : (error = "ragdoll never-freeze control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_unclamp_speed") == 0)
        return r.requirements.set_ragdoll_unclamp_speed ? r.requirements.set_ragdoll_unclamp_speed(u, bool_val, error)
                                                        : (error = "ragdoll unclamp-speed control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_death_launch_scale") == 0)
        return r.requirements.set_ragdoll_death_launch_scale ? r.requirements.set_ragdoll_death_launch_scale(u, static_cast<float>(num_val), error)
                                                             : (error = "ragdoll death launch scale control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_gravity_factor") == 0)
        return r.requirements.set_ragdoll_gravity_factor ? r.requirements.set_ragdoll_gravity_factor(u, static_cast<float>(num_val), error)
                                                         : (error = "ragdoll gravity factor control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_linear_damping") == 0)
        return r.requirements.set_ragdoll_linear_damping ? r.requirements.set_ragdoll_linear_damping(u, static_cast<float>(num_val), error)
                                                         : (error = "ragdoll linear damping control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_angular_damping") == 0)
        return r.requirements.set_ragdoll_angular_damping ? r.requirements.set_ragdoll_angular_damping(u, static_cast<float>(num_val), error)
                                                          : (error = "ragdoll angular damping control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_frame0_death") == 0)
        return r.requirements.set_ragdoll_frame0_death ? r.requirements.set_ragdoll_frame0_death(u, bool_val, error)
                                                       : (error = "frame-0 death ragdoll control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_no_kill_animations") == 0)
        return r.requirements.set_ragdoll_no_kill_animations ? r.requirements.set_ragdoll_no_kill_animations(u, bool_val, error)
                                                             : (error = "kill animation removal control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_bypass_fatal") == 0)
        return r.requirements.set_ragdoll_bypass_fatal ? r.requirements.set_ragdoll_bypass_fatal(u, bool_val, error)
                                                       : (error = "fatal bleed-out bypass control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_suppress_kill_slowmo") == 0)
        return r.requirements.set_ragdoll_suppress_kill_slowmo ? r.requirements.set_ragdoll_suppress_kill_slowmo(u, static_cast<int32_t>(std::lround(num_val)), error)
                                                               : (error = "kill slow-mo suppression control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_suppress_finisher_camera") == 0)
        return r.requirements.set_ragdoll_suppress_finisher_camera ? r.requirements.set_ragdoll_suppress_finisher_camera(u, static_cast<int32_t>(std::lround(num_val)), error)
                                                                   : (error = "finisher camera suppression control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_reduce_hit_reactions") == 0)
        return r.requirements.set_ragdoll_reduce_hit_reactions ? r.requirements.set_ragdoll_reduce_hit_reactions(u, static_cast<int32_t>(std::lround(num_val)), error)
                                                               : (error = "hit reaction reduction control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_hit_flinch_enabled") == 0)
        return r.requirements.set_ragdoll_hit_flinch_enabled ? r.requirements.set_ragdoll_hit_flinch_enabled(u, bool_val, error)
                                                             : (error = "hit flinch control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_hit_flinch_preset") == 0)
        return r.requirements.set_ragdoll_hit_flinch_preset ? r.requirements.set_ragdoll_hit_flinch_preset(u, static_cast<int32_t>(std::lround(num_val)), error)
                                                            : (error = "hit flinch preset control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_hit_flinch_duration") == 0)
        return r.requirements.set_ragdoll_hit_flinch_duration ? r.requirements.set_ragdoll_hit_flinch_duration(u, static_cast<float>(num_val), error)
                                                              : (error = "hit flinch duration control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_hit_flinch_stiffness") == 0)
        return r.requirements.set_ragdoll_hit_flinch_stiffness ? r.requirements.set_ragdoll_hit_flinch_stiffness(u, static_cast<float>(num_val), error)
                                                               : (error = "hit flinch stiffness control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_hit_flinch_impulse") == 0)
        return r.requirements.set_ragdoll_hit_flinch_impulse ? r.requirements.set_ragdoll_hit_flinch_impulse(u, static_cast<float>(num_val), error)
                                                             : (error = "hit flinch impulse control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_hit_flinch_cooldown") == 0)
        return r.requirements.set_ragdoll_hit_flinch_cooldown ? r.requirements.set_ragdoll_hit_flinch_cooldown(u, static_cast<float>(num_val), error)
                                                              : (error = "hit flinch cooldown control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_heavy_hit_trips") == 0)
        return r.requirements.set_ragdoll_heavy_hit_trips ? r.requirements.set_ragdoll_heavy_hit_trips(u, bool_val, error)
                                                          : (error = "heavy-hit trip control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_heavy_hit_min_damage") == 0)
        return r.requirements.set_ragdoll_heavy_hit_min_damage ? r.requirements.set_ragdoll_heavy_hit_min_damage(u, static_cast<float>(num_val), error)
                                                               : (error = "heavy-hit min damage control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_heavy_hit_chance") == 0)
        return r.requirements.set_ragdoll_heavy_hit_chance ? r.requirements.set_ragdoll_heavy_hit_chance(u, static_cast<float>(num_val), error)
                                                           : (error = "heavy-hit chance control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_heavy_hit_cooldown") == 0)
        return r.requirements.set_ragdoll_heavy_hit_cooldown ? r.requirements.set_ragdoll_heavy_hit_cooldown(u, static_cast<float>(num_val), error)
                                                             : (error = "heavy-hit cooldown control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_heavy_hit_impulse") == 0)
        return r.requirements.set_ragdoll_heavy_hit_impulse ? r.requirements.set_ragdoll_heavy_hit_impulse(u, static_cast<float>(num_val), error)
                                                            : (error = "heavy-hit impulse control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_sprint_bump_trips") == 0)
        return r.requirements.set_ragdoll_sprint_bump_trips ? r.requirements.set_ragdoll_sprint_bump_trips(u, bool_val, error)
                                                            : (error = "sprint-bump trip control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_sprint_bump_target") == 0)
        return r.requirements.set_ragdoll_sprint_bump_target ? r.requirements.set_ragdoll_sprint_bump_target(u, static_cast<int32_t>(std::lround(num_val)), error)
                                                             : (error = "sprint-bump target control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_sprint_bump_min_speed") == 0)
        return r.requirements.set_ragdoll_sprint_bump_min_speed ? r.requirements.set_ragdoll_sprint_bump_min_speed(u, static_cast<float>(num_val), error)
                                                                : (error = "sprint-bump speed control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_sprint_bump_cooldown") == 0)
        return r.requirements.set_ragdoll_sprint_bump_cooldown ? r.requirements.set_ragdoll_sprint_bump_cooldown(u, static_cast<float>(num_val), error)
                                                               : (error = "sprint-bump cooldown control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_sprint_bump_impulse") == 0)
        return r.requirements.set_ragdoll_sprint_bump_impulse ? r.requirements.set_ragdoll_sprint_bump_impulse(u, static_cast<float>(num_val), error)
                                                              : (error = "sprint-bump impulse control unavailable", false);
    if (std::strcmp(sp.key, "physics_destruction_damage_scale") == 0)
        return r.requirements.set_destruction_damage_scale ? r.requirements.set_destruction_damage_scale(u, static_cast<float>(num_val), error)
                                                           : (error = "destruction damage scale control unavailable", false);
    if (std::strcmp(sp.key, "physics_destruction_one_hit") == 0)
        return r.requirements.set_destruction_one_hit_destroy ? r.requirements.set_destruction_one_hit_destroy(u, bool_val, error)
                                                              : (error = "destruction one-hit control unavailable", false);
    if (std::strcmp(sp.key, "physics_destruction_chain_scale") == 0)
        return r.requirements.set_destruction_chain_reaction_scale ? r.requirements.set_destruction_chain_reaction_scale(u, static_cast<float>(num_val), error)
                                                                   : (error = "destruction chain-reaction scale unavailable", false);
    if (std::strcmp(sp.key, "physics_destruction_debris_no_cull") == 0)
        return r.requirements.set_destruction_debris_no_cull ? r.requirements.set_destruction_debris_no_cull(u, bool_val, error)
                                                             : (error = "destruction debris no-cull control unavailable", false);
    if (std::strcmp(sp.key, "physics_destruction_debris_restit") == 0)
        return r.requirements.set_destruction_debris_restitution ? r.requirements.set_destruction_debris_restitution(u, static_cast<float>(num_val), error)
                                                                 : (error = "destruction debris restitution unavailable", false);
    if (std::strcmp(sp.key, "physics_destruction_debris_friction") == 0)
        return r.requirements.set_destruction_debris_friction ? r.requirements.set_destruction_debris_friction(u, static_cast<float>(num_val), error)
                                                              : (error = "destruction debris friction unavailable", false);
    if (std::strcmp(sp.key, "physics_destruction_debris_max_lin") == 0)
        return r.requirements.set_destruction_debris_max_linear_speed ? r.requirements.set_destruction_debris_max_linear_speed(u, static_cast<float>(num_val), error)
                                                                      : (error = "destruction debris max linear speed unavailable", false);
    if (std::strcmp(sp.key, "physics_destruction_debris_max_ang") == 0)
        return r.requirements.set_destruction_debris_max_angular_speed ? r.requirements.set_destruction_debris_max_angular_speed(u, static_cast<float>(num_val), error)
                                                                       : (error = "destruction debris max angular speed unavailable", false);
    if (std::strcmp(sp.key, "physics_destruction_debris_density") == 0)
        return r.requirements.set_destruction_debris_density ? r.requirements.set_destruction_debris_density(u, static_cast<float>(num_val), error)
                                                             : (error = "destruction debris density unavailable", false);
    if (std::strcmp(sp.key, "physics_destruction_unlock_disabled") == 0)
        return r.requirements.set_destruction_unlock_disabled ? r.requirements.set_destruction_unlock_disabled(u, static_cast<int32_t>(std::lround(num_val)), error)
                                                              : (error = "disabled destructible unlock control unavailable", false);
    if (std::strcmp(sp.key, "physics_air_density") == 0)
        return r.requirements.set_air_density ? r.requirements.set_air_density(u, static_cast<float>(num_val), error)
                                              : (error = "air density control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_hit_react_dur") == 0)
        return r.requirements.set_ragdoll_hit_reaction_duration_scale ? r.requirements.set_ragdoll_hit_reaction_duration_scale(u, static_cast<float>(num_val), error)
                                                                      : (error = "hit reaction duration scale unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_hit_pushback") == 0)
        return r.requirements.set_ragdoll_hit_pushback_scale ? r.requirements.set_ragdoll_hit_pushback_scale(u, static_cast<float>(num_val), error)
                                                             : (error = "hit pushback scale unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_disable_finishers") == 0)
        return r.requirements.set_ragdoll_disable_finisher_grabs ? r.requirements.set_ragdoll_disable_finisher_grabs(u, static_cast<int32_t>(std::lround(num_val)), error)
                                                                 : (error = "finisher grab disable control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_finisher_hp_thresh") == 0)
        return r.requirements.set_ragdoll_finisher_hp_threshold ? r.requirements.set_ragdoll_finisher_hp_threshold(u, static_cast<float>(num_val), error)
                                                                : (error = "finisher HP threshold control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_player_hitstop") == 0)
        return r.requirements.set_ragdoll_player_hitstop_scale ? r.requirements.set_ragdoll_player_hitstop_scale(u, static_cast<float>(num_val), error)
                                                               : (error = "player hitstop scale control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_npc_hitstop") == 0)
        return r.requirements.set_ragdoll_npc_hitstop_scale ? r.requirements.set_ragdoll_npc_hitstop_scale(u, static_cast<float>(num_val), error)
                                                            : (error = "NPC hitstop scale control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_player_atk_speed") == 0)
        return r.requirements.set_ragdoll_player_attack_anim_speed ? r.requirements.set_ragdoll_player_attack_anim_speed(u, static_cast<float>(num_val), error)
                                                                   : (error = "player attack anim speed control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_player_rec_speed") == 0)
        return r.requirements.set_ragdoll_player_recovery_speed ? r.requirements.set_ragdoll_player_recovery_speed(u, static_cast<float>(num_val), error)
                                                                : (error = "player recovery speed control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_npc_react_speed") == 0)
        return r.requirements.set_ragdoll_npc_hit_reaction_speed ? r.requirements.set_ragdoll_npc_hit_reaction_speed(u, static_cast<float>(num_val), error)
                                                                 : (error = "NPC hit reaction speed control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_cancel_window") == 0)
        return r.requirements.set_ragdoll_attack_cancel_window_scale ? r.requirements.set_ragdoll_attack_cancel_window_scale(u, static_cast<float>(num_val), error)
                                                                     : (error = "attack cancel window scale control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_suppress_cam_lock") == 0)
        return r.requirements.set_ragdoll_suppress_combat_camera_lock ? r.requirements.set_ragdoll_suppress_combat_camera_lock(u, bool_val, error)
                                                                      : (error = "combat camera lock suppression unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_suppress_atk_rot") == 0)
        return r.requirements.set_ragdoll_suppress_forced_attack_rotation ? r.requirements.set_ragdoll_suppress_forced_attack_rotation(u, bool_val, error)
                                                                          : (error = "forced attack rotation suppression unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_motor_tau") == 0)
        return r.requirements.set_ragdoll_motor_tau_scale ? r.requirements.set_ragdoll_motor_tau_scale(u, static_cast<float>(num_val), error)
                                                          : (error = "ragdoll motor tau scale unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_motor_damping") == 0)
        return r.requirements.set_ragdoll_motor_damping_scale ? r.requirements.set_ragdoll_motor_damping_scale(u, static_cast<float>(num_val), error)
                                                              : (error = "ragdoll motor damping scale unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_motor_max_force") == 0)
        return r.requirements.set_ragdoll_motor_max_force_scale ? r.requirements.set_ragdoll_motor_max_force_scale(u, static_cast<float>(num_val), error)
                                                                : (error = "ragdoll motor max force scale unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_hierarchy_gain") == 0)
        return r.requirements.set_ragdoll_hierarchy_gain_scale ? r.requirements.set_ragdoll_hierarchy_gain_scale(u, static_cast<float>(num_val), error)
                                                               : (error = "ragdoll hierarchy gain scale unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_impulse_mode") == 0)
        return r.requirements.set_ragdoll_impulse_mode ? r.requirements.set_ragdoll_impulse_mode(u, static_cast<int32_t>(std::lround(num_val)), error)
                                                       : (error = "ragdoll impulse mode control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_dir_falloff") == 0)
        return r.requirements.set_ragdoll_directional_falloff ? r.requirements.set_ragdoll_directional_falloff(u, static_cast<float>(num_val), error)
                                                              : (error = "ragdoll directional falloff control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_point_falloff") == 0)
        return r.requirements.set_ragdoll_point_falloff ? r.requirements.set_ragdoll_point_falloff(u, static_cast<float>(num_val), error)
                                                        : (error = "ragdoll point falloff control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_corpse_piling") == 0)
        return r.requirements.set_ragdoll_corpse_piling ? r.requirements.set_ragdoll_corpse_piling(u, bool_val, error)
                                                        : (error = "ragdoll corpse piling control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_debris_ragdolls") == 0)
        return r.requirements.set_ragdoll_debris_hits_ragdolls ? r.requirements.set_ragdoll_debris_hits_ragdolls(u, bool_val, error)
                                                               : (error = "debris-ragdoll collision control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_debris_npcs") == 0)
        return r.requirements.set_ragdoll_debris_hits_npcs ? r.requirements.set_ragdoll_debris_hits_npcs(u, bool_val, error)
                                                           : (error = "debris-NPC collision control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_corpses_npcs") == 0)
        return r.requirements.set_ragdoll_corpses_hit_npcs ? r.requirements.set_ragdoll_corpses_hit_npcs(u, bool_val, error)
                                                           : (error = "corpse-NPC collision control unavailable", false);
    if (std::strcmp(sp.key, "physics_ragdoll_bowling_thresh") == 0)
        return r.requirements.set_ragdoll_bowling_trip_threshold ? r.requirements.set_ragdoll_bowling_trip_threshold(u, static_cast<float>(num_val), error)
                                                                 : (error = "human bowling trip threshold unavailable", false);
    if (std::strcmp(sp.key, "world_pacify_enemies") == 0)
        return r.requirements.set_pacify_enemies ? r.requirements.set_pacify_enemies(u, bool_val, error)
                                                 : (error = "enemy pacification control unavailable", false);
    error = "unknown gameplay key";
    return false;
}

static bool is_active_script_override(const Script* sc) noexcept {
    return sc && !sc->stopping && !sc->paused.load(std::memory_order_relaxed);
}

bool reconcile_gameplay_tweak(Runtime& r, const std::string& key, std::string& error) {
    const auto* sp = find_gameplay_spec(key);
    const auto orig_it = r.gameplay_tweak_originals.find(key);
    if (!sp || orig_it == r.gameplay_tweak_originals.end()) return true;
    bool any_recorded = false;
    const Runtime::GameplayTweakOverride* winner = nullptr;
    for (const auto& ov : r.gameplay_tweaks) {
        if (ov.key != key) continue;
        any_recorded = true;
        if (is_active_script_override(ov.script)) winner = &ov;
    }
    if (!winner) {
        const bool ok = push_gameplay_value(r, *sp, orig_it->second.active, orig_it->second.orig_bool, orig_it->second.orig_num, error);
        if (ok && !any_recorded) r.gameplay_tweak_originals.erase(orig_it);
        return ok;
    }
    return push_gameplay_value(r, *sp, true, winner->bool_val, winner->num_val, error);
}

void reconcile_gameplay_keys_logged(Runtime& r, const std::set<std::string>& keys, const char* reason) {
    if (keys.empty()) return;
    auto is_turning_off_bool = [&](const std::string& key) -> bool {
        const auto orig_it = r.gameplay_tweak_originals.find(key);
        if (orig_it == r.gameplay_tweak_originals.end() || !orig_it->second.is_bool) return false;
        const Runtime::GameplayTweakOverride* winner = nullptr;
        for (const auto& ov : r.gameplay_tweaks) {
            if (ov.key == key && is_active_script_override(ov.script)) winner = &ov;
        }
        if (!winner) return !orig_it->second.orig_bool;
        return !winner->bool_val;
    };
    std::vector<std::string> first_pass, second_pass;
    first_pass.reserve(keys.size());
    second_pass.reserve(keys.size());
    for (const auto& key : keys) {
        if (is_turning_off_bool(key)) first_pass.push_back(key);
        else second_pass.push_back(key);
    }
    auto apply_pass = [&](const std::vector<std::string>& pass) {
        for (const auto& key : pass) {
            std::string err;
            if (!reconcile_gameplay_tweak(r, key, err)) {
                r.log(BSX_LOG_WARN, std::string("[gameplay_tweaks] ") + reason +
                      " failed for '" + key + "': " + (err.empty() ? "unknown error" : err));
            }
        }
    };
    apply_pass(first_pass);
    apply_pass(second_pass);
}

bool is_transient_save_load_tweak(std::string_view key) noexcept {
    return key == "camera_roll" || key == "free_cam" || key == "free_cam_speed" ||
           key == "free_fly" || key == "map_zoom_scale" || key == "craft_cost_scale";
}

void reconcile_all_active_gameplay_tweaks(Runtime& r, const char* reason) {
    if (r.gameplay_tweaks.empty()) return;
    std::set<std::string> active_keys;
    for (const auto& ov : r.gameplay_tweaks) {
        if (!is_active_script_override(ov.script)) continue;
        if (std::strcmp(reason, "world_ready") == 0 && is_transient_save_load_tweak(ov.key)) continue;
        active_keys.insert(ov.key);
    }
    reconcile_gameplay_keys_logged(r, active_keys, reason);
}

void cleanup_script_blood_and_physics_runtime(Script& s, const std::set<std::string>& released_keys,
                                              bool clear_props, const char* reason) {
    auto& r = s.owner;
    auto starts_with = [](std::string_view sv, std::string_view prefix) noexcept {
        return sv.size() >= prefix.size() && sv.compare(0, prefix.size(), prefix) == 0;
    };
    bool had_blood = false;
    bool had_ragdoll = false;
    bool had_physics = false;
    for (const auto& k : released_keys) {
        if (starts_with(k, "blood_")) had_blood = true;
        if (starts_with(k, "physics_ragdoll_")) had_ragdoll = true;
        if (starts_with(k, "physics_") || starts_with(k, "destruction_")) had_physics = true;
    }
    bool other_blood = false;
    bool other_ragdoll = false;
    bool other_physics = false;
    for (const auto& ov : r.gameplay_tweaks) {
        if (ov.script == &s || !is_active_script_override(ov.script)) continue;
        if (starts_with(ov.key, "blood_")) other_blood = true;
        if (starts_with(ov.key, "physics_ragdoll_")) other_ragdoll = true;
        if (starts_with(ov.key, "physics_") || starts_with(ov.key, "destruction_")) other_physics = true;
    }
    if (had_blood && !other_blood) {
        std::string err;
        if (r.requirements.clear_spawned_blood &&
            !r.requirements.clear_spawned_blood(r.requirements.user, err)) {
            r.log(BSX_LOG_WARN, "[" + s.folder + "] " + reason + " clear_spawned_blood failed: " + err);
        }
        err.clear();
        if (r.requirements.clean_player_blood &&
            !r.requirements.clean_player_blood(r.requirements.user, err)) {
            r.log(BSX_LOG_WARN, "[" + s.folder + "] " + reason + " clean_player_blood failed: " + err);
        }
    }
    if (clear_props) cleanup_script_spawns(s, false);
    if ((had_physics || had_blood) && !other_physics && !other_blood) {
        if (r.requirements.reset_physics_runtime) {
            r.requirements.reset_physics_runtime(r.requirements.user);
        }
        if (r.requirements.reset_ragdoll_runtime) {
            r.requirements.reset_ragdoll_runtime(r.requirements.user);
        }
    } else if (had_ragdoll && !other_ragdoll) {
        if (r.requirements.reset_ragdoll_runtime) {
            r.requirements.reset_ragdoll_runtime(r.requirements.user);
        }
    }
}

struct JsonDom {
    enum Kind { Null, Bool, Num, Str, Arr, Obj } kind = Null;
    bool b = false;
    double n = 0.0;
    std::string s;
    std::vector<JsonDom> arr;
    std::vector<std::pair<std::string, JsonDom>> obj;
    const JsonDom* get(std::string_view key) const noexcept {
        if (kind != Obj) return nullptr;
        for (const auto& [k, v] : obj) if (k == key) return &v;
        return nullptr;
    }
};

void skip_json_ws(std::string_view& sv) noexcept {
    while (!sv.empty() && (sv[0] == ' ' || sv[0] == '\t' || sv[0] == '\n' || sv[0] == '\r')) sv.remove_prefix(1);
}

bool parse_json_string_val(std::string_view& sv, std::string& out) {
    skip_json_ws(sv);
    if (sv.empty() || sv[0] != '"') return false;
    sv.remove_prefix(1);
    out.clear();
    while (!sv.empty()) {
        const char ch = sv[0];
        sv.remove_prefix(1);
        if (ch == '"') return true;
        if (static_cast<unsigned char>(ch) < 32) return false;
        if (ch == '\\') {
            if (sv.empty()) return false;
            const char esc = sv[0];
            sv.remove_prefix(1);
            switch (esc) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                default: return false;
            }
        } else {
            out += ch;
        }
        if (out.size() > 4096) return false;
    }
    return false;
}

bool parse_json_dom(std::string_view& sv, JsonDom& out, int depth = 0) {
    if (depth > 8) return false;
    skip_json_ws(sv);
    if (sv.empty()) return false;
    if (sv[0] == '{') {
        sv.remove_prefix(1);
        out = {};
        out.kind = JsonDom::Obj;
        skip_json_ws(sv);
        if (!sv.empty() && sv[0] == '}') { sv.remove_prefix(1); return true; }
        while (true) {
            if (out.obj.size() >= 512) return false;
            std::string key;
            if (!parse_json_string_val(sv, key)) return false;
            skip_json_ws(sv);
            if (sv.empty() || sv[0] != ':') return false;
            sv.remove_prefix(1);
            JsonDom val;
            if (!parse_json_dom(sv, val, depth + 1)) return false;
            out.obj.emplace_back(std::move(key), std::move(val));
            skip_json_ws(sv);
            if (sv.empty()) return false;
            if (sv[0] == ',') { sv.remove_prefix(1); continue; }
            if (sv[0] == '}') { sv.remove_prefix(1); return true; }
            return false;
        }
    }
    if (sv[0] == '[') {
        sv.remove_prefix(1);
        out = {};
        out.kind = JsonDom::Arr;
        skip_json_ws(sv);
        if (!sv.empty() && sv[0] == ']') { sv.remove_prefix(1); return true; }
        while (true) {
            if (out.arr.size() >= 512) return false;
            JsonDom val;
            if (!parse_json_dom(sv, val, depth + 1)) return false;
            out.arr.push_back(std::move(val));
            skip_json_ws(sv);
            if (sv.empty()) return false;
            if (sv[0] == ',') { sv.remove_prefix(1); continue; }
            if (sv[0] == ']') { sv.remove_prefix(1); return true; }
            return false;
        }
    }
    if (sv[0] == '"') {
        out = {};
        out.kind = JsonDom::Str;
        return parse_json_string_val(sv, out.s);
    }
    if (sv.substr(0, 4) == "true") {
        sv.remove_prefix(4);
        out = {}; out.kind = JsonDom::Bool; out.b = true;
        return true;
    }
    if (sv.substr(0, 5) == "false") {
        sv.remove_prefix(5);
        out = {}; out.kind = JsonDom::Bool; out.b = false;
        return true;
    }
    if (sv.substr(0, 4) == "null") {
        sv.remove_prefix(4);
        out = {}; out.kind = JsonDom::Null;
        return true;
    }
    std::size_t n = 0;
    if (sv[n] == '-') ++n;
    if (n >= sv.size() || sv[n] < '0' || sv[n] > '9') return false;
    while (n < sv.size() && sv[n] >= '0' && sv[n] <= '9') ++n;
    if (n < sv.size() && sv[n] == '.') {
        ++n;
        if (n >= sv.size() || sv[n] < '0' || sv[n] > '9') return false;
        while (n < sv.size() && sv[n] >= '0' && sv[n] <= '9') ++n;
    }
    if (n < sv.size() && (sv[n] == 'e' || sv[n] == 'E')) {
        ++n;
        if (n < sv.size() && (sv[n] == '+' || sv[n] == '-')) ++n;
        if (n >= sv.size() || sv[n] < '0' || sv[n] > '9') return false;
        while (n < sv.size() && sv[n] >= '0' && sv[n] <= '9') ++n;
    }
    if (n > 64) return false;
    char buf[72]{};
    std::memcpy(buf, sv.data(), n);
    char* endp = nullptr;
    const double val = std::strtod(buf, &endp);
    if (!endp || endp != buf + n || !std::isfinite(val)) return false;
    sv.remove_prefix(n);
    out = {};
    out.kind = JsonDom::Num;
    out.n = val;
    return true;
}
} // namespace

bool valid_hook_channel_name(std::string_view ch) noexcept {
    for (const auto& spec : kHookChannels) {
        if (ch == spec.channel) return true;
    }
    return false;
}

bool apply_gameplay_tweak_num(Script& s, std::string_view key, double value, std::string& error) {
    const auto* sp = find_gameplay_spec(key);
    if (!sp) { error = "unknown gameplay key"; return false; }
    if (sp->kind == GameplaySpec::Bool) { error = "gameplay key requires boolean true/false"; return false; }
    if (!std::isfinite(value) || value < sp->lo || value > sp->hi) {
        error = "value out of range for gameplay key";
        return false;
    }
    if (sp->kind == GameplaySpec::Int && value != std::floor(value)) {
        error = "gameplay key requires an integer";
        return false;
    }
    auto& r = s.owner;
    const std::string key_str(sp->key);
    if (r.gameplay_tweaks.size() >= 512) {
        error = "active gameplay tweak limit (512)";
        return false;
    }
    if (r.gameplay_tweak_originals.find(key_str) == r.gameplay_tweak_originals.end()) {
        r.gameplay_tweak_originals.emplace(key_str, read_gameplay_original(r, *sp));
    }
    if (!push_gameplay_value(r, *sp, true, false, value, error)) {
        if (std::none_of(r.gameplay_tweaks.begin(), r.gameplay_tweaks.end(),
                         [&](const auto& o) { return o.key == key_str; }))
            r.gameplay_tweak_originals.erase(key_str);
        return false;
    }
    for (auto& ov : r.gameplay_tweaks) {
        if (ov.script == &s && ov.generation == s.generation && ov.key == key_str) {
            ov.num_val = value;
            return true;
        }
    }
    r.gameplay_tweaks.push_back({&s, s.generation, key_str, false, false, value});
    return true;
}

bool apply_gameplay_tweak_bool(Script& s, std::string_view key, bool value, std::string& error) {
    const auto* sp = find_gameplay_spec(key);
    if (!sp) { error = "unknown gameplay key"; return false; }
    if (sp->kind != GameplaySpec::Bool) { error = "gameplay key requires a numeric value"; return false; }
    auto& r = s.owner;
    const std::string key_str(sp->key);
    if (r.gameplay_tweaks.size() >= 512) {
        error = "active gameplay tweak limit (512)";
        return false;
    }
    if (r.gameplay_tweak_originals.find(key_str) == r.gameplay_tweak_originals.end()) {
        r.gameplay_tweak_originals.emplace(key_str, read_gameplay_original(r, *sp));
    }
    if (!push_gameplay_value(r, *sp, true, value, 0.0, error)) {
        if (std::none_of(r.gameplay_tweaks.begin(), r.gameplay_tweaks.end(),
                         [&](const auto& o) { return o.key == key_str; }))
            r.gameplay_tweak_originals.erase(key_str);
        return false;
    }
    for (auto& ov : r.gameplay_tweaks) {
        if (ov.script == &s && ov.generation == s.generation && ov.key == key_str) {
            ov.bool_val = value;
            return true;
        }
    }
    r.gameplay_tweaks.push_back({&s, s.generation, key_str, true, value, 0.0});
    return true;
}

bool revert_gameplay_tweak(Script& s, std::string_view key, std::string& error) {
    auto& ovs = s.owner.gameplay_tweaks;
    const auto prev = ovs.size();
    ovs.erase(std::remove_if(ovs.begin(), ovs.end(),
        [&](const auto& ov) { return ov.script == &s && ov.key == key; }), ovs.end());
    if (ovs.size() == prev) return false;
    return reconcile_gameplay_tweak(s.owner, std::string(key), error);
}

bool apply_gameplay_tweak_optional_num(Script& s, std::string_view key, bool active, double value, std::string& error) {
    if (active) return apply_gameplay_tweak_num(s, key, value, error);
    const auto* sp = find_gameplay_spec(key);
    if (!sp) { error = "unknown gameplay key"; return false; }
    auto& r = s.owner;
    const std::string key_str(sp->key);
    if (r.gameplay_tweak_originals.find(key_str) != r.gameplay_tweak_originals.end()) {
        auto& ovs = r.gameplay_tweaks;
        ovs.erase(std::remove_if(ovs.begin(), ovs.end(),
            [&](const auto& ov) { return ov.script == &s && ov.key == key_str; }), ovs.end());
        return reconcile_gameplay_tweak(r, key_str, error);
    }
    return push_gameplay_value(r, *sp, false, false, sp->default_val, error);
}

void cleanup_gameplay_tweaks(Script& s) {
    auto& ovs = s.owner.gameplay_tweaks;
    std::set<std::string> affected;
    for (const auto& ov : ovs) {
        if (ov.script == &s) affected.insert(ov.key);
    }
    if (affected.empty()) return;
    ovs.erase(std::remove_if(ovs.begin(), ovs.end(),
        [&](const auto& ov) { return ov.script == &s; }), ovs.end());
    reconcile_gameplay_keys_logged(s.owner, affected, "cleanup");
    cleanup_script_blood_and_physics_runtime(s, affected, false, "cleanup");
}

static bool reconcile_hud_element_visibility(Runtime& r, const std::string& elem, std::string& error) {
    bool found_override = false;
    bool desired_visible = true;
    for (const auto& sc : r.scripts) {
        if (!sc || !is_active_script_override(sc.get())) continue;
        const auto it = sc->hud_element_overrides.find(elem);
        if (it != sc->hud_element_overrides.end()) {
            found_override = true;
            desired_visible = it->second;
        }
    }
    if (r.preview_script && is_active_script_override(r.preview_script.get())) {
        const auto it = r.preview_script->hud_element_overrides.find(elem);
        if (it != r.preview_script->hud_element_overrides.end()) {
            found_override = true;
            desired_visible = it->second;
        }
    }
    void* u = r.requirements.user;
    if (found_override) {
        return r.requirements.hud_set_element
            ? r.requirements.hud_set_element(u, elem.c_str(), desired_visible, error)
            : (error = "hud element control unavailable", false);
    }
    return r.requirements.hud_clear_element
        ? r.requirements.hud_clear_element(u, elem.c_str(), error)
        : true;
}

bool tracked_hud_set_element(Script& s, std::string_view name, bool visible, std::string& error) {
    if (name.empty()) {
        error = "hud element name must not be empty";
        return false;
    }
    auto& r = s.owner;
    if (!r.requirements.hud_set_element) {
        error = "hud element control unavailable";
        return false;
    }
    std::string key(name);
    const auto prev_it = s.hud_element_overrides.find(key);
    const bool had_prev = (prev_it != s.hud_element_overrides.end());
    const bool prev_val = had_prev ? prev_it->second : true;
    s.hud_element_overrides[key] = visible;
    if (!reconcile_hud_element_visibility(r, key, error)) {
        if (had_prev) s.hud_element_overrides[key] = prev_val;
        else s.hud_element_overrides.erase(key);
        return false;
    }
    return true;
}

bool tracked_hud_add_class(Script& s, std::string_view name, std::string_view class_name, std::string& error) {
    if (name.empty() || class_name.empty()) {
        error = "element and class_name must not be empty";
        return false;
    }
    auto& r = s.owner;
    if (!r.requirements.hud_add_class) {
        error = "hud class control unavailable";
        return false;
    }
    std::string elem(name), cls(class_name);
    if (!r.requirements.hud_add_class(r.requirements.user, elem.c_str(), cls.c_str(), error)) return false;
    s.hud_class_overrides.push_back({std::move(elem), std::move(cls), true});
    return true;
}

bool tracked_hud_remove_class(Script& s, std::string_view name, std::string_view class_name, std::string& error) {
    if (name.empty() || class_name.empty()) {
        error = "element and class_name must not be empty";
        return false;
    }
    auto& r = s.owner;
    if (!r.requirements.hud_remove_class) {
        error = "hud class control unavailable";
        return false;
    }
    std::string elem(name), cls(class_name);
    if (!r.requirements.hud_remove_class(r.requirements.user, elem.c_str(), cls.c_str(), error)) return false;
    s.hud_class_overrides.push_back({std::move(elem), std::move(cls), false});
    return true;
}

bool tracked_hud_clear_overrides(Script& s, std::string& error) {
    bool ok = true;
    std::string first_err;
    auto& r = s.owner;
    void* u = r.requirements.user;
    if (!s.hud_element_overrides.empty()) {
        std::vector<std::string> elems;
        elems.reserve(s.hud_element_overrides.size());
        for (const auto& [k, v] : s.hud_element_overrides) {
            (void)v;
            elems.push_back(k);
        }
        s.hud_element_overrides.clear();
        for (const auto& e : elems) {
            std::string err;
            if (!reconcile_hud_element_visibility(r, e, err) && ok) {
                ok = false;
                first_err = std::move(err);
            }
        }
    }
    if (!s.hud_classes_suspended) {
        for (auto it = s.hud_class_overrides.rbegin(); it != s.hud_class_overrides.rend(); ++it) {
            std::string err;
            if (it->added) {
                if (r.requirements.hud_remove_class &&
                    !r.requirements.hud_remove_class(u, it->element.c_str(), it->class_name.c_str(), err) && ok) {
                    ok = false;
                    first_err = std::move(err);
                }
            } else {
                if (r.requirements.hud_add_class &&
                    !r.requirements.hud_add_class(u, it->element.c_str(), it->class_name.c_str(), err) && ok) {
                    ok = false;
                    first_err = std::move(err);
                }
            }
        }
    }
    s.hud_class_overrides.clear();
    s.hud_classes_suspended = false;
    if (!ok) error = first_err;
    return ok;
}

void cleanup_script_hud_overrides(Script& s) {
    std::string ignored;
    (void)tracked_hud_clear_overrides(s, ignored);
}

void cleanup_script_pacified_actors(Script& s) {
    if (s.pacified_actor_keys.empty()) return;
    if (s.owner.requirements.set_actor_pacified) {
        std::string ignored;
        for (const uint32_t k : s.pacified_actor_keys) {
            bool still_claimed = false;
            for (const auto& other : s.owner.scripts) {
                if (other && other.get() != &s && !other->stopping &&
                    !other->paused.load(std::memory_order_relaxed) &&
                    other->pacified_actor_keys.count(k) != 0u) {
                    still_claimed = true;
                    break;
                }
            }
            if (!still_claimed) {
                (void)s.owner.requirements.set_actor_pacified(s.owner.requirements.user, k, false, ignored);
            }
        }
    }
    s.pacified_actor_keys.clear();
}

void cleanup_script_spawns(Script& s, bool include_actors) {
    auto& req = s.owner.requirements;
    auto clear = [&](bool& used, auto callback, const char* name) {
        if (!used || !callback) return;
        uint32_t cleared = 0;
        std::string err;
        if (!callback(req.user, s.spawn_owner, cleared, err)) {
            s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] " + name + " failed: " + err);
        } else {
            used = false;
        }
    };
    clear(s.spawned_props, req.clear_owned_props, "clear_spawned_props");
    // Actors remain available across pause/resume, but cannot outlive their script load.
    if (include_actors) clear(s.spawned_actors, req.clear_owned_actors, "clear_spawned_actors");
}

void cleanup_script_photo(Script& s) {
    if (!s.used_photo) return;
    s.used_photo = false;
    if (!s.owner.requirements.photo_reset_overrides) return;
    for (const auto& other : s.owner.scripts) {
        if (other && other.get() != &s && !other->stopping &&
            !other->paused.load(std::memory_order_relaxed) && other->used_photo) {
            return;
        }
    }
    s.owner.requirements.photo_reset_overrides(
        s.owner.requirements.user, s.owner.world_ready.load(std::memory_order_acquire));
}

bool sync_input_capture(Runtime& r, std::string& error) {
    if (!r.requirements.set_input_capture) return true;
    bool want_kb = false, want_mouse = false, want_cam = false;
    for (const auto& s : r.scripts) {
        if (!s || s->state != "on" || s->stopping || s->paused.load(std::memory_order_relaxed)) continue;
        if (s->capture_kb) want_kb = true;
        if (s->capture_mouse) want_mouse = true;
        if (s->capture_camera) want_cam = true;
    }
    if ((want_kb || want_mouse || want_cam) && r.api.get_service) {
        auto service_open = [&](const char* name) {
            const auto* srv = static_cast<const bsx_overlay_state_service_v1*>(r.api.get_service(name));
            return srv && srv->struct_size >= sizeof(bsx_overlay_state_service_v1) &&
                   srv->api_version >= BSX_OVERLAY_STATE_VERSION && srv->is_open &&
                   srv->is_open(srv->context) != 0;
        };
        if (service_open(BSX_OVERLAY_STATE_SERVICE_V1) || service_open(BSX_EXTERNAL_MENU_STATE_SERVICE_V1)) {
            want_kb = false;
            want_mouse = false;
            want_cam = false;
        }
    }
    if (want_kb == r.last_input_kb && want_mouse == r.last_input_mouse && want_cam == r.last_input_cam)
        return true;
    if (!r.requirements.set_input_capture(r.requirements.user, want_kb, want_mouse, want_cam, error))
        return false;
    r.last_input_kb = want_kb;
    r.last_input_mouse = want_mouse;
    r.last_input_cam = want_cam;
    return true;
}

void cleanup_input_capture(Script& s) {
    const bool had = s.capture_kb || s.capture_mouse || s.capture_camera;
    s.capture_kb = false;
    s.capture_mouse = false;
    s.capture_camera = false;
    if (had) {
        std::string ignored;
        (void)sync_input_capture(s.owner, ignored);
    }
}

void cleanup_appearance_preset(Script& s) {
    if (s.preset_part_keys.empty()) return;
    if (s.owner.requirements.set_part_visibility) {
        std::string ignored;
        for (const uint32_t k : s.preset_part_keys) {
            (void)s.owner.requirements.set_part_visibility(s.owner.requirements.user, k, -1, ignored);
        }
    }
    s.preset_part_keys.clear();
}

static std::filesystem::path overrides_ini_path(const Runtime& r) {
    if (r.root.empty()) return {};
    if (r.root.filename() == "scripts" && r.root.has_parent_path())
        return r.root.parent_path() / "lua_overrides.ini";
    return r.root / "lua_overrides.ini";
}

static std::string json_esc(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char buf[8];
                std::snprintf(buf, sizeof buf, "\\u%04x", static_cast<unsigned>(c));
                out += buf;
            } else {
                out.push_back(static_cast<char>(c));
            }
        }
    }
    return out;
}

static std::string format_json_double(double v) {
    if (!std::isfinite(v)) return "1.0";
    char buf[48];
    std::snprintf(buf, sizeof buf, "%.4f", v);
    std::string s(buf);
    while (s.size() > 3 && s.back() == '0' && s[s.size() - 2] != '.') s.pop_back();
    return s;
}

static bool valid_override_channel_key(std::string_view key) noexcept {
    for (const auto& spec : kHookChannels) {
        if (key == spec.key) return true;
    }
    return false;
}

void load_hook_overrides(Runtime& r) {
    const auto path = overrides_ini_path(r);
    if (path.empty()) return;
    std::ifstream in(path, std::ios::binary);
    if (!in) return;
    std::map<std::pair<std::string, std::string>, Runtime::HookOverride> loaded;
    std::string line, section;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto start = line.find_first_not_of(" \t");
        if (start == std::string::npos) continue;
        line = line.substr(start);
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line.front() == '[' && line.back() == ']') {
            section = line.substr(1, line.size() - 2);
            continue;
        }
        if (section != "HookOverrides") continue;
        const auto eq = line.find('=');
        if (eq == std::string::npos || eq == 0) continue;
        const auto lhs = line.substr(0, eq);
        const auto rhs = line.substr(eq + 1);
        const auto bar = lhs.find('|');
        if (bar == std::string::npos || bar == 0 || bar + 1 >= lhs.size()) continue;
        const std::string ch = lhs.substr(0, bar);
        const std::string script_id = lhs.substr(bar + 1);
        if (!valid_override_channel_key(ch) ||
            (!valid_script_folder_name(script_id) && script_id != "__studio_preview__"))
            continue;
        Runtime::HookOverride ov;
        std::size_t pos = 0;
        while (pos < rhs.size()) {
            const auto comma = rhs.find(',', pos);
            const auto tok = rhs.substr(pos, comma == std::string::npos ? rhs.size() - pos : comma - pos);
            if (tok.rfind("prio=", 0) == 0) {
                try {
                    const int p = std::stoi(tok.substr(5));
                    if (p >= -1000 && p <= 1000) { ov.has_priority = true; ov.priority = p; }
                } catch (...) {}
            } else if (tok.rfind("muted=", 0) == 0) {
                const auto v = tok.substr(6);
                if (v == "1" || v == "true") ov.muted = true;
            }
            if (comma == std::string::npos) break;
            pos = comma + 1;
        }
        if (ov.has_priority || ov.muted) {
            loaded.emplace(std::make_pair(ch, script_id), ov);
        }
    }
    std::lock_guard<std::mutex> lock(r.conflicts_mutex);
    r.hook_overrides = std::move(loaded);
}

bool save_hook_overrides(const Runtime& r, std::string& error) {
    const auto path = overrides_ini_path(r);
    if (path.empty()) { error = "no overrides path"; return false; }
    std::error_code ec;
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
    std::string body = "[HookOverrides]\n";
    for (const auto& [k, ov] : r.hook_overrides) {
        if (!ov.has_priority && !ov.muted) continue;
        body += k.first + "|" + k.second + "=";
        bool need_comma = false;
        if (ov.has_priority) {
            body += "prio=" + std::to_string(ov.priority);
            need_comma = true;
        }
        if (ov.muted) {
            if (need_comma) body += ",";
            body += "muted=1";
        }
        body += "\n";
    }
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) { error = "cannot open lua_overrides.ini for writing"; return false; }
    out.write(body.data(), static_cast<std::streamsize>(body.size()));
    out.flush();
    if (!out) { error = "failed writing lua_overrides.ini"; return false; }
    return true;
}

static bool live_hook_owner(const Script& script) {
    // main.lua may install a hook during a reload in an already live world.
    return !script.stopping && (script.state == "on" || (script.state == "pending" && script.call_active));
}

void refresh_conflicts_snapshot(Runtime& r) {
    std::lock_guard<std::mutex> lock(r.conflicts_mutex);
    std::string json = "{\"channels\":[";
    bool first_ch = true;
    for (const auto& spec : kHookChannels) {
        struct EntryView {
            const Runtime::GameHookEntry* h;
            int eff_prio;
            bool muted;
            bool has_ov;
        };
        std::vector<EntryView> items;
        for (const auto& h : r.game_hooks) {
            if (!h.script || h.script->generation != h.generation ||
                !live_hook_owner(*h.script) ||
                channel_key(h.channel, h.target) != spec.key) {
                continue;
            }
            const auto it = r.hook_overrides.find({std::string(spec.key), h.folder});
            const bool has_ov = it != r.hook_overrides.end();
            const int eff = (has_ov && it->second.has_priority) ? it->second.priority : h.priority;
            const bool muted = has_ov && it->second.muted;
            items.push_back({&h, eff, muted, has_ov});
        }
        if (items.empty()) continue;
        std::sort(items.begin(), items.end(), [](const EntryView& a, const EntryView& b) {
            if (a.muted != b.muted) return !a.muted;
            if (a.eff_prio != b.eff_prio) return a.eff_prio < b.eff_prio;
            if (a.h->folder != b.h->folder) return a.h->folder < b.h->folder;
            return a.h->id < b.h->id;
        });
        std::set<std::string> distinct_scripts;
        for (const auto& iv : items) {
            if (iv.h->enabled && !iv.h->apply_failed && !iv.muted) distinct_scripts.insert(iv.h->folder);
        }
        const auto eff_it = r.hook_channel_effective.find(spec.key);
        const double eff_val = eff_it != r.hook_channel_effective.end() ? eff_it->second : 1.0;
        const auto win_it = r.hook_channel_winner.find(spec.key);
        const std::string winner = win_it != r.hook_channel_winner.end() ? win_it->second : std::string{};
        if (!first_ch) json += ',';
        first_ch = false;
        json += "{\"channel\":\"" + json_esc(spec.key) +
                "\",\"base_channel\":\"" + json_esc(spec.channel) +
                "\",\"target\":\"" + json_esc(spec.target) +
                "\",\"effective_value\":" + format_json_double(eff_val) +
                ",\"winner\":\"" + json_esc(winner) +
                "\",\"conflict\":" + (distinct_scripts.size() > 1 ? "true" : "false") +
                ",\"entries\":[";
        for (std::size_t idx = 0; idx < items.size(); ++idx) {
            const auto& iv = items[idx];
            if (idx > 0) json += ',';
            json += "{\"script_id\":\"" + json_esc(iv.h->folder) +
                    "\",\"priority\":" + std::to_string(iv.h->priority) +
                    ",\"effective_priority\":" + std::to_string(iv.eff_prio) +
                    ",\"muted\":" + (iv.muted ? "true" : "false") +
                    ",\"enabled\":" + (iv.h->enabled && !iv.h->apply_failed ? "true" : "false") +
                    ",\"mult\":" + format_json_double(iv.h->mult) +
                    ",\"add\":" + format_json_double(iv.h->add) +
                    ",\"has_override\":" + (iv.has_ov ? "true" : "false") + "}";
        }
        json += "]}";
    }
    json += "],\"overrides\":[";
    bool first_ov = true;
    for (const auto& [k, ov] : r.hook_overrides) {
        if (!first_ov) json += ',';
        first_ov = false;
        json += "{\"channel\":\"" + json_esc(k.first) +
                "\",\"script_id\":\"" + json_esc(k.second) +
                "\",\"has_priority\":" + (ov.has_priority ? "true" : "false") +
                ",\"priority\":" + std::to_string(ov.priority) +
                ",\"muted\":" + (ov.muted ? "true" : "false") + "}";
    }
    json += "]}";
    r.conflicts_snapshot_cache = std::move(json);
}

std::string conflicts_snapshot_json(Runtime& r) {
    std::lock_guard<std::mutex> lock(r.conflicts_mutex);
    return r.conflicts_snapshot_cache;
}

bool set_hook_override_entry(Runtime& r, std::string_view channel, std::string_view script_id,
                             bool has_priority, int priority, bool has_muted, bool muted,
                             std::string& error) {
    if (!valid_override_channel_key(channel)) {
        error = "unknown hook channel";
        return false;
    }
    if (!valid_script_folder_name(script_id) && script_id != "__studio_preview__") {
        error = "invalid script_id";
        return false;
    }
    if (has_priority && (priority < -1000 || priority > 1000)) {
        error = "priority must be in range -1000..1000";
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(r.conflicts_mutex);
        auto key = std::make_pair(std::string(channel), std::string(script_id));
        auto ov = r.hook_overrides[key];
        if (has_priority) { ov.has_priority = true; ov.priority = priority; }
        if (has_muted) ov.muted = muted;
        if (!ov.has_priority && !ov.muted) r.hook_overrides.erase(key);
        else r.hook_overrides[key] = ov;
        if (!save_hook_overrides(r, error)) return false;
    }
    return true;
}

bool clear_hook_overrides(Runtime& r, std::string& error) {
    {
        std::lock_guard<std::mutex> lock(r.conflicts_mutex);
        r.hook_overrides.clear();
        if (!save_hook_overrides(r, error)) return false;
    }
    return true;
}

static const char* gameplay_key_for_hook_channel(std::string_view key) noexcept {
    if (key == "on_damage:dealt") return "damage_dealt";
    if (key == "on_damage:taken") return "damage_taken";
    if (key == "on_stamina_cost") return "stamina_cost_scale";
    if (key == "on_mp_cost") return "mp_cost_scale";
    if (key == "on_shop_price") return "shop_price_scale";
    if (key == "on_craft_cost") return "craft_cost_scale";
    if (key == "on_gather_mult") return "gather_multiplier";
    if (key == "on_parry_window") return "parry_window_scale";
    if (key == "on_move_speed") return "move_speed";
    if (key == "on_jump_scale") return "jump_scale";
    if (key == "on_skill_xp") return "skill_xp_multiplier";
    if (key == "on_durability_wear") return "durability_wear";
    if (key == "on_item_cooldown") return "item_cooldown_scale";
    if (key == "on_loot_drop") return "loot_drop_scale";
    if (key == "on_trap_chance") return "trap_chance_scale";
    if (key == "on_parry_range") return "parry_range_scale";
    if (key == "on_wind") return "wind_scale";
    if (key == "on_conquest_gauge") return "conquest_gauge_scale";
    if (key == "on_boss_rush_limit") return "boss_rush_limit_scale";
    return nullptr;
}

bool recompute_game_hooks(Runtime& r, const Runtime::GameHookEntry* changed,
                          const Runtime::GameHookEntry* previous, std::string* error) {
    bool ok = true;
    std::map<std::pair<std::string, std::string>, Runtime::HookOverride> overrides;
    {
        std::lock_guard<std::mutex> lock(r.conflicts_mutex);
        overrides = r.hook_overrides;
    }
    for (const auto& spec : kHookChannels) {
        // A Lua edit affects only its own channel and, for retargeted damage,
        // its previous channel. An unrelated adapter refusal cannot veto it.
        if (changed && channel_key(changed->channel, changed->target) != spec.key &&
            (!previous || channel_key(previous->channel, previous->target) != spec.key)) continue;
        std::string reason;
        auto refused = [&] {
            const auto message = std::string(spec.key) + ": " +
                                 (reason.empty() ? "setter refused" : reason);
            if (error && ok) *error = message;
            ok = false;
            r.log(BSX_LOG_WARN, "[game.hooks] " + message);
        };
        struct RankedHook {
            Runtime::GameHookEntry* h;
            int eff_prio;
        };
        std::vector<RankedHook> active;
        for (auto& h : r.game_hooks) {
            if (h.enabled && h.script && h.script->generation == h.generation &&
                live_hook_owner(*h.script) &&
                !h.script->paused.load(std::memory_order_relaxed) &&
                channel_key(h.channel, h.target) == spec.key) {
                const auto ov_it = overrides.find({std::string(spec.key), h.folder});
                if (ov_it != overrides.end() && ov_it->second.muted) continue;
                const int eff_prio = (ov_it != overrides.end() && ov_it->second.has_priority)
                    ? ov_it->second.priority : h.priority;
                active.push_back({&h, eff_prio});
            }
        }
        if (active.empty()) {
            if (r.game_hooks_owned_channels.count(spec.key)) {
                const char* gk = gameplay_key_for_hook_channel(spec.key);
                const bool restored = gk && r.gameplay_tweak_originals.count(gk)
                    ? reconcile_gameplay_tweak(r, gk, reason)
                    : push_hook_value(r, spec, 1.0, reason);
                if (!restored) { refused(); continue; }
                r.game_hooks_owned_channels.erase(spec.key);
            }
            r.hook_channel_effective.erase(spec.key);
            r.hook_channel_winner.erase(spec.key);
            continue;
        }
        std::sort(active.begin(), active.end(), [](const RankedHook& a, const RankedHook& b) {
            if (a.eff_prio != b.eff_prio) return a.eff_prio < b.eff_prio;
            if (a.h->folder != b.h->folder) return a.h->folder < b.h->folder;
            return a.h->id < b.h->id;
        });
        double acc = 1.0;
        for (const auto& rh : active) {
            acc = acc * rh.h->mult + rh.h->add;
        }
        if (!std::isfinite(acc)) acc = 1.0;
        acc = (std::max)(spec.lo, (std::min)(spec.hi, acc));
        if (spec.integer) acc = static_cast<double>(std::lround(acc));
        const bool applied = push_hook_value(r, spec, acc, reason);
        for (auto& item : active) item.h->apply_failed = !applied;
        if (!applied) {
            r.hook_channel_effective.erase(spec.key);
            r.hook_channel_winner.erase(spec.key);
            refused();
            continue;
        }
        r.game_hooks_owned_channels.insert(spec.key);
        r.hook_channel_effective[spec.key] = acc;
        r.hook_channel_winner[spec.key] = active.back().h->folder;
    }
    if (ok || !error) refresh_conflicts_snapshot(r);
    return ok;
}

void cleanup_game_hooks(Script& s) {
    auto& hooks = s.owner.game_hooks;
    const auto prev = hooks.size();
    hooks.erase(std::remove_if(hooks.begin(), hooks.end(),
        [&](const auto& h) { return h.script == &s; }), hooks.end());
    if (hooks.size() != prev) recompute_game_hooks(s.owner);
}

static bool reconcile_item_row(Runtime& r, uint16_t row, std::string& error) {
    const auto orig_it = r.item_tweak_originals.find(row);
    if (orig_it == r.item_tweak_originals.end()) return true;
    bool set_stack = false, set_dur = false, set_cool = false;
    int64_t stack_val = orig_it->second.orig_stack;
    uint16_t dur_val = orig_it->second.orig_dur;
    int64_t cool_val = orig_it->second.orig_cooldown[0];
    bool any_recorded = false;
    bool any_active = false;
    for (const auto& ov : r.item_tweaks) {
        if (ov.row != row) continue;
        any_recorded = true;
        if (!is_active_script_override(ov.script)) continue;
        any_active = true;
        if (ov.has_stack) { set_stack = true; stack_val = ov.max_stack; }
        if (ov.has_dur) { set_dur = true; dur_val = ov.max_dur; }
        if (ov.has_cooldown) { set_cool = true; cool_val = ov.cooldown_ms; }
    }
    bool ok = true;
    if (!any_active) {
        if ((orig_it->second.has_orig_stack || orig_it->second.has_orig_dur) && r.requirements.write_item_tweak) {
            ok = r.requirements.write_item_tweak(
                r.requirements.user, row, orig_it->second.has_orig_stack, orig_it->second.orig_stack,
                orig_it->second.has_orig_dur, orig_it->second.orig_dur, error) && ok;
        }
        if (orig_it->second.has_orig_cooldown && r.requirements.write_item_cooldown) {
            ok = r.requirements.write_item_cooldown(
                r.requirements.user, row, orig_it->second.orig_cooldown, error) && ok;
        }
        if (!any_recorded && ok) r.item_tweak_originals.erase(orig_it);
        return ok;
    }
    if ((set_stack || set_dur || orig_it->second.has_orig_stack || orig_it->second.has_orig_dur) &&
        r.requirements.write_item_tweak) {
        const bool apply_stack = set_stack || orig_it->second.has_orig_stack;
        const bool apply_dur = set_dur || orig_it->second.has_orig_dur;
        ok = r.requirements.write_item_tweak(
            r.requirements.user, row, apply_stack, stack_val, apply_dur, dur_val, error) && ok;
    }
    if (orig_it->second.has_orig_cooldown && r.requirements.write_item_cooldown) {
        if (set_cool) {
            const int64_t t[3]{cool_val, cool_val, cool_val};
            ok = r.requirements.write_item_cooldown(r.requirements.user, row, t, error) && ok;
        } else {
            ok = r.requirements.write_item_cooldown(r.requirements.user, row, orig_it->second.orig_cooldown, error) && ok;
        }
    }
    return ok;
}

bool apply_item_tweak(Script& s, uint16_t row, bool set_stack, int64_t max_stack,
                      bool set_dur, uint16_t max_dur, bool set_cooldown, int64_t cooldown_ms,
                      std::string& error) {
    auto& r = s.owner;
    if ((set_stack || set_dur) && (!r.requirements.read_item_tweak || !r.requirements.write_item_tweak)) {
        error = "ItemInfo tweak adapter unavailable";
        return false;
    }
    if (set_cooldown && (!r.requirements.read_item_cooldown || !r.requirements.write_item_cooldown)) {
        error = "ItemInfo cooldown adapter unavailable";
        return false;
    }
    if (r.item_tweaks.size() >= 512) {
        error = "active item tweak limit (512)";
        return false;
    }
    auto orig_it = r.item_tweak_originals.find(row);
    if (orig_it == r.item_tweak_originals.end()) {
        Runtime::ItemTweakOriginal orig{};
        orig.row = row;
        if (set_stack || set_dur) {
            int64_t orig_stack = 0;
            uint16_t orig_dur = 0;
            if (!r.requirements.read_item_tweak(r.requirements.user, row, orig_stack, orig_dur, error))
                return false;
            orig.has_orig_stack = orig_stack > 0;
            orig.orig_stack = orig_stack;
            orig.has_orig_dur = true;
            orig.orig_dur = orig_dur;
        }
        if (set_cooldown) {
            int64_t active_ms = 0;
            if (!r.requirements.read_item_cooldown(r.requirements.user, row, orig.orig_cooldown, active_ms, error))
                return false;
            orig.has_orig_cooldown = true;
        }
        orig_it = r.item_tweak_originals.emplace(row, orig).first;
    } else {
        if ((set_stack || set_dur) && !orig_it->second.has_orig_stack && !orig_it->second.has_orig_dur) {
            int64_t orig_stack = 0;
            uint16_t orig_dur = 0;
            if (!r.requirements.read_item_tweak(r.requirements.user, row, orig_stack, orig_dur, error))
                return false;
            orig_it->second.has_orig_stack = orig_stack > 0;
            orig_it->second.orig_stack = orig_stack;
            orig_it->second.has_orig_dur = true;
            orig_it->second.orig_dur = orig_dur;
        }
        if (set_cooldown && !orig_it->second.has_orig_cooldown) {
            int64_t active_ms = 0;
            if (!r.requirements.read_item_cooldown(r.requirements.user, row, orig_it->second.orig_cooldown, active_ms, error))
                return false;
            orig_it->second.has_orig_cooldown = true;
        }
    }
    const auto record_partial = [&](bool did_stack, bool did_dur, bool did_cooldown) {
        for (auto& ov : r.item_tweaks) {
            if (ov.script == &s && ov.generation == s.generation.load(std::memory_order_acquire) && ov.row == row) {
                if (did_stack) { ov.has_stack = true; ov.max_stack = max_stack; }
                if (did_dur) { ov.has_dur = true; ov.max_dur = max_dur; }
                if (did_cooldown) { ov.has_cooldown = true; ov.cooldown_ms = cooldown_ms; }
                return;
            }
        }
        r.item_tweaks.push_back({&s, s.generation.load(std::memory_order_acquire), row,
                                 did_stack, max_stack, did_dur, max_dur, did_cooldown, cooldown_ms});
    };
    if ((set_stack || set_dur) &&
        !r.requirements.write_item_tweak(r.requirements.user, row, set_stack, max_stack, set_dur, max_dur, error)) {
        return false;
    }
    if (set_cooldown) {
        const int64_t triplet[3]{cooldown_ms, cooldown_ms, cooldown_ms};
        if (!r.requirements.write_item_cooldown(r.requirements.user, row, triplet, error)) {
            if (set_stack || set_dur) record_partial(set_stack, set_dur, false);
            return false;
        }
    }
    record_partial(set_stack, set_dur, set_cooldown);
    return true;
}

bool revert_item_tweak(Script& s, uint16_t row, std::string& error) {
    auto& ovs = s.owner.item_tweaks;
    const auto prev = ovs.size();
    ovs.erase(std::remove_if(ovs.begin(), ovs.end(),
        [&](const auto& ov) { return ov.script == &s && ov.row == row; }), ovs.end());
    if (ovs.size() == prev) return false;
    return reconcile_item_row(s.owner, row, error);
}

void cleanup_item_tweaks(Script& s) {
    auto& ovs = s.owner.item_tweaks;
    std::set<uint16_t> affected;
    for (const auto& ov : ovs) {
        if (ov.script == &s) affected.insert(ov.row);
    }
    if (affected.empty()) return;
    ovs.erase(std::remove_if(ovs.begin(), ovs.end(),
        [&](const auto& ov) { return ov.script == &s; }), ovs.end());
    std::string ignored;
    for (const auto row : affected) (void)reconcile_item_row(s.owner, row, ignored);
}

static bool reconcile_store_row(Runtime& r, uint16_t row, std::string& error) {
    const auto orig_it = r.store_tweak_originals.find(row);
    if (orig_it == r.store_tweak_originals.end() || !r.requirements.write_store_tweak) return true;
    StoreTweakFields desired = orig_it->second.orig;
    bool any_recorded = false;
    StoreTweakFields active_mask{};
    for (const auto& ov : r.store_tweaks) {
        if (ov.row != row) continue;
        any_recorded = true;
        if (!is_active_script_override(ov.script)) continue;
        if (ov.fields.set_sell_percents) { active_mask.set_sell_percents = true; desired.sell_percents = ov.fields.sell_percents; }
        if (ov.fields.set_sellable_stock_count) { active_mask.set_sellable_stock_count = true; desired.sellable_stock_count = ov.fields.sellable_stock_count; }
        if (ov.fields.set_buyable_stock_count) { active_mask.set_buyable_stock_count = true; desired.buyable_stock_count = ov.fields.buyable_stock_count; }
        if (ov.fields.set_is_blocked) { active_mask.set_is_blocked = true; desired.is_blocked = ov.fields.is_blocked; }
        if (ov.fields.set_fixed_price) { active_mask.set_fixed_price = true; desired.fixed_price = ov.fields.fixed_price; }
        if (ov.fields.set_reset_day) { active_mask.set_reset_day = true; desired.reset_day = ov.fields.reset_day; }
        if (ov.fields.set_reset_hour) { active_mask.set_reset_hour = true; desired.reset_hour = ov.fields.reset_hour; }
    }
    desired.set_sell_percents = orig_it->second.orig.set_sell_percents;
    desired.set_sellable_stock_count = orig_it->second.orig.set_sellable_stock_count;
    desired.set_buyable_stock_count = orig_it->second.orig.set_buyable_stock_count;
    desired.set_is_blocked = orig_it->second.orig.set_is_blocked;
    desired.set_fixed_price = orig_it->second.orig.set_fixed_price;
    desired.set_reset_day = orig_it->second.orig.set_reset_day;
    desired.set_reset_hour = orig_it->second.orig.set_reset_hour;
    const bool ok = r.requirements.write_store_tweak(r.requirements.user, row, desired, error);
    if (!any_recorded && ok) r.store_tweak_originals.erase(orig_it);
    return ok;
}

bool apply_store_tweak(Script& s, uint16_t row, const StoreTweakFields& in, std::string& error) {
    auto& r = s.owner;
    if (!r.requirements.read_store_tweak || !r.requirements.write_store_tweak) {
        error = "StoreInfo tweak adapter unavailable";
        return false;
    }
    if (r.store_tweaks.size() >= 512) {
        error = "active store tweak limit (512)";
        return false;
    }
    if (r.store_tweak_originals.find(row) == r.store_tweak_originals.end()) {
        StoreTweakFields orig{};
        if (!r.requirements.read_store_tweak(r.requirements.user, row, orig, error)) return false;
        r.store_tweak_originals.emplace(row, Runtime::StoreTweakOriginal{row, orig});
    }
    if (!r.requirements.write_store_tweak(r.requirements.user, row, in, error)) return false;
    for (auto& ov : r.store_tweaks) {
        if (ov.script == &s && ov.generation == s.generation && ov.row == row) {
            if (in.set_sell_percents) { ov.fields.set_sell_percents = true; ov.fields.sell_percents = in.sell_percents; }
            if (in.set_sellable_stock_count) { ov.fields.set_sellable_stock_count = true; ov.fields.sellable_stock_count = in.sellable_stock_count; }
            if (in.set_buyable_stock_count) { ov.fields.set_buyable_stock_count = true; ov.fields.buyable_stock_count = in.buyable_stock_count; }
            if (in.set_is_blocked) { ov.fields.set_is_blocked = true; ov.fields.is_blocked = in.is_blocked; }
            if (in.set_fixed_price) { ov.fields.set_fixed_price = true; ov.fields.fixed_price = in.fixed_price; }
            if (in.set_reset_day) { ov.fields.set_reset_day = true; ov.fields.reset_day = in.reset_day; }
            if (in.set_reset_hour) { ov.fields.set_reset_hour = true; ov.fields.reset_hour = in.reset_hour; }
            return true;
        }
    }
    r.store_tweaks.push_back({&s, s.generation, row, in});
    return true;
}

bool revert_store_tweak(Script& s, uint16_t row, std::string& error) {
    auto& ovs = s.owner.store_tweaks;
    const auto prev = ovs.size();
    ovs.erase(std::remove_if(ovs.begin(), ovs.end(),
        [&](const auto& ov) { return ov.script == &s && ov.row == row; }), ovs.end());
    if (ovs.size() == prev) return false;
    return reconcile_store_row(s.owner, row, error);
}

void cleanup_store_tweaks(Script& s) {
    auto& ovs = s.owner.store_tweaks;
    std::set<uint16_t> affected;
    for (const auto& ov : ovs) if (ov.script == &s) affected.insert(ov.row);
    if (affected.empty()) return;
    ovs.erase(std::remove_if(ovs.begin(), ovs.end(),
        [&](const auto& ov) { return ov.script == &s; }), ovs.end());
    std::string ignored;
    for (const auto row : affected) (void)reconcile_store_row(s.owner, row, ignored);
}

static bool reconcile_buff_row(Runtime& r, uint16_t row, std::string& error) {
    const auto orig_it = r.buff_tweak_originals.find(row);
    if (orig_it == r.buff_tweak_originals.end() || !r.requirements.write_buff_tweak) return true;
    BuffTweakFields desired = orig_it->second.orig;
    bool any_recorded = false;
    for (const auto& ov : r.buff_tweaks) {
        if (ov.row != row) continue;
        any_recorded = true;
        if (!is_active_script_override(ov.script)) continue;
        if (ov.fields.set_min_level) desired.min_level = ov.fields.min_level;
        if (ov.fields.set_max_level) desired.max_level = ov.fields.max_level;
        if (ov.fields.set_use_global_timer) desired.use_global_timer = ov.fields.use_global_timer;
    }
    desired.set_min_level = orig_it->second.orig.set_min_level;
    desired.set_max_level = orig_it->second.orig.set_max_level;
    desired.set_use_global_timer = orig_it->second.orig.set_use_global_timer;
    const bool ok = r.requirements.write_buff_tweak(r.requirements.user, row, desired, error);
    if (!any_recorded && ok) r.buff_tweak_originals.erase(orig_it);
    return ok;
}

bool apply_buff_tweak(Script& s, uint16_t row, const BuffTweakFields& in, std::string& error) {
    auto& r = s.owner;
    if (!r.requirements.read_buff_tweak || !r.requirements.write_buff_tweak) {
        error = "BuffInfo tweak adapter unavailable";
        return false;
    }
    if (r.buff_tweaks.size() >= 512) {
        error = "active buff tweak limit (512)";
        return false;
    }
    if (r.buff_tweak_originals.find(row) == r.buff_tweak_originals.end()) {
        BuffTweakFields orig{};
        if (!r.requirements.read_buff_tweak(r.requirements.user, row, orig, error)) return false;
        r.buff_tweak_originals.emplace(row, Runtime::BuffTweakOriginal{row, orig});
    }
    if (!r.requirements.write_buff_tweak(r.requirements.user, row, in, error)) return false;
    for (auto& ov : r.buff_tweaks) {
        if (ov.script == &s && ov.generation == s.generation && ov.row == row) {
            if (in.set_min_level) { ov.fields.set_min_level = true; ov.fields.min_level = in.min_level; }
            if (in.set_max_level) { ov.fields.set_max_level = true; ov.fields.max_level = in.max_level; }
            if (in.set_use_global_timer) { ov.fields.set_use_global_timer = true; ov.fields.use_global_timer = in.use_global_timer; }
            return true;
        }
    }
    r.buff_tweaks.push_back({&s, s.generation, row, in});
    return true;
}

bool revert_buff_tweak(Script& s, uint16_t row, std::string& error) {
    auto& ovs = s.owner.buff_tweaks;
    const auto prev = ovs.size();
    ovs.erase(std::remove_if(ovs.begin(), ovs.end(),
        [&](const auto& ov) { return ov.script == &s && ov.row == row; }), ovs.end());
    if (ovs.size() == prev) return false;
    return reconcile_buff_row(s.owner, row, error);
}

void cleanup_buff_tweaks(Script& s) {
    auto& ovs = s.owner.buff_tweaks;
    std::set<uint16_t> affected;
    for (const auto& ov : ovs) if (ov.script == &s) affected.insert(ov.row);
    if (affected.empty()) return;
    ovs.erase(std::remove_if(ovs.begin(), ovs.end(),
        [&](const auto& ov) { return ov.script == &s; }), ovs.end());
    std::string ignored;
    for (const auto row : affected) (void)reconcile_buff_row(s.owner, row, ignored);
}

static bool reconcile_craft_tool_row(Runtime& r, uint16_t row, std::string& error) {
    const auto orig_it = r.craft_tool_tweak_originals.find(row);
    if (orig_it == r.craft_tool_tweak_originals.end() || !r.requirements.write_craft_tool_tweak) return true;
    CraftToolTweakFields desired = orig_it->second.orig;
    bool any_recorded = false;
    for (const auto& ov : r.craft_tool_tweaks) {
        if (ov.row != row) continue;
        any_recorded = true;
        if (!is_active_script_override(ov.script)) continue;
        if (ov.fields.set_is_blocked) desired.is_blocked = ov.fields.is_blocked;
        if (ov.fields.set_fail_item_row) desired.fail_item_row = ov.fields.fail_item_row;
    }
    desired.set_is_blocked = orig_it->second.orig.set_is_blocked;
    desired.set_fail_item_row = orig_it->second.orig.set_fail_item_row;
    const bool ok = r.requirements.write_craft_tool_tweak(r.requirements.user, row, desired, error);
    if (!any_recorded && ok) r.craft_tool_tweak_originals.erase(orig_it);
    return ok;
}

bool apply_craft_tool_tweak(Script& s, uint16_t row, const CraftToolTweakFields& in, std::string& error) {
    auto& r = s.owner;
    if (!r.requirements.read_craft_tool_tweak || !r.requirements.write_craft_tool_tweak) {
        error = "CraftToolInfo tweak adapter unavailable";
        return false;
    }
    if (r.craft_tool_tweaks.size() >= 512) {
        error = "active craft tool tweak limit (512)";
        return false;
    }
    if (r.craft_tool_tweak_originals.find(row) == r.craft_tool_tweak_originals.end()) {
        CraftToolTweakFields orig{};
        if (!r.requirements.read_craft_tool_tweak(r.requirements.user, row, orig, error)) return false;
        r.craft_tool_tweak_originals.emplace(row, Runtime::CraftToolTweakOriginal{row, orig});
    }
    if (!r.requirements.write_craft_tool_tweak(r.requirements.user, row, in, error)) return false;
    for (auto& ov : r.craft_tool_tweaks) {
        if (ov.script == &s && ov.generation == s.generation && ov.row == row) {
            if (in.set_is_blocked) { ov.fields.set_is_blocked = true; ov.fields.is_blocked = in.is_blocked; }
            if (in.set_fail_item_row) { ov.fields.set_fail_item_row = true; ov.fields.fail_item_row = in.fail_item_row; }
            return true;
        }
    }
    r.craft_tool_tweaks.push_back({&s, s.generation, row, in});
    return true;
}

bool revert_craft_tool_tweak(Script& s, uint16_t row, std::string& error) {
    auto& ovs = s.owner.craft_tool_tweaks;
    const auto prev = ovs.size();
    ovs.erase(std::remove_if(ovs.begin(), ovs.end(),
        [&](const auto& ov) { return ov.script == &s && ov.row == row; }), ovs.end());
    if (ovs.size() == prev) return false;
    return reconcile_craft_tool_row(s.owner, row, error);
}

void cleanup_craft_tool_tweaks(Script& s) {
    auto& ovs = s.owner.craft_tool_tweaks;
    std::set<uint16_t> affected;
    for (const auto& ov : ovs) if (ov.script == &s) affected.insert(ov.row);
    if (affected.empty()) return;
    ovs.erase(std::remove_if(ovs.begin(), ovs.end(),
        [&](const auto& ov) { return ov.script == &s; }), ovs.end());
    std::string ignored;
    for (const auto row : affected) (void)reconcile_craft_tool_row(s.owner, row, ignored);
}

static bool reconcile_recipe_row(Runtime& r, uint16_t row, std::string& error) {
    const auto orig_it = r.recipe_tweak_originals.find(row);
    if (orig_it == r.recipe_tweak_originals.end()) return true;
    if (!r.requirements.write_recipe_tweak) return false;
    RecipeTweakFields desired = orig_it->second.orig;
    desired.set_material_count_scale = false;
    desired.material_count_scale = 1.0f;
    bool any_recorded = false;
    bool need_orig_counts = !orig_it->second.orig.material_counts.empty();
    for (const auto& ov : r.recipe_tweaks) {
        if (ov.row != row) continue;
        any_recorded = true;
        if (!is_active_script_override(ov.script)) continue;
        if (ov.fields.set_craft_tool_row) desired.craft_tool_row = ov.fields.craft_tool_row;
        if (ov.fields.set_required_knowledge_row) desired.required_knowledge_row = ov.fields.required_knowledge_row;
        if (ov.fields.set_apply_enchant_level) desired.apply_enchant_level = ov.fields.apply_enchant_level;
        if (ov.fields.set_material_count_scale) {
            desired.set_material_count_scale = true;
            desired.material_count_scale = ov.fields.material_count_scale;
        }
    }
    desired.set_craft_tool_row = orig_it->second.orig.set_craft_tool_row;
    desired.set_required_knowledge_row = orig_it->second.orig.set_required_knowledge_row;
    desired.set_apply_enchant_level = orig_it->second.orig.set_apply_enchant_level;
    const auto* orig_counts = need_orig_counts ? &orig_it->second.orig.material_counts : nullptr;
    if (need_orig_counts && !desired.set_material_count_scale) {
        desired.set_material_count_scale = true;
        desired.material_count_scale = 1.0f;
    }
    const bool ok = r.requirements.write_recipe_tweak(r.requirements.user, row, desired, orig_counts, error);
    if (!any_recorded && ok) r.recipe_tweak_originals.erase(orig_it);
    return ok;
}

bool apply_recipe_tweak(Script& s, uint16_t row, const RecipeTweakFields& in, std::string& error) {
    auto& r = s.owner;
    if (!r.requirements.read_recipe_tweak || !r.requirements.write_recipe_tweak) {
        error = "MultiChangeInfo recipe tweak adapter unavailable";
        return false;
    }
    if (r.recipe_tweaks.size() >= 512) {
        error = "active recipe tweak limit (512)";
        return false;
    }
    if (r.recipe_tweak_originals.find(row) == r.recipe_tweak_originals.end()) {
        RecipeTweakFields orig{};
        if (!r.requirements.read_recipe_tweak(r.requirements.user, row, orig, error)) return false;
        r.recipe_tweak_originals.emplace(row, Runtime::RecipeTweakOriginal{row, std::move(orig)});
    }
    const auto& orig_rec = r.recipe_tweak_originals.at(row).orig;
    const auto* orig_counts = orig_rec.material_counts.empty() ? nullptr : &orig_rec.material_counts;
    if (!r.requirements.write_recipe_tweak(r.requirements.user, row, in, orig_counts, error)) return false;
    for (auto& ov : r.recipe_tweaks) {
        if (ov.script == &s && ov.generation == s.generation && ov.row == row) {
            if (in.set_craft_tool_row) { ov.fields.set_craft_tool_row = true; ov.fields.craft_tool_row = in.craft_tool_row; }
            if (in.set_required_knowledge_row) { ov.fields.set_required_knowledge_row = true; ov.fields.required_knowledge_row = in.required_knowledge_row; }
            if (in.set_apply_enchant_level) { ov.fields.set_apply_enchant_level = true; ov.fields.apply_enchant_level = in.apply_enchant_level; }
            if (in.set_material_count_scale) { ov.fields.set_material_count_scale = true; ov.fields.material_count_scale = in.material_count_scale; }
            return true;
        }
    }
    r.recipe_tweaks.push_back({&s, s.generation, row, in});
    return true;
}

bool revert_recipe_tweak(Script& s, uint16_t row, std::string& error) {
    auto& ovs = s.owner.recipe_tweaks;
    const auto prev = ovs.size();
    ovs.erase(std::remove_if(ovs.begin(), ovs.end(),
        [&](const auto& ov) { return ov.script == &s && ov.row == row; }), ovs.end());
    if (ovs.size() == prev) return false;
    return reconcile_recipe_row(s.owner, row, error);
}

void cleanup_recipe_tweaks(Script& s) {
    auto& ovs = s.owner.recipe_tweaks;
    std::set<uint16_t> affected;
    for (const auto& ov : ovs) if (ov.script == &s) affected.insert(ov.row);
    if (affected.empty()) return;
    ovs.erase(std::remove_if(ovs.begin(), ovs.end(),
        [&](const auto& ov) { return ov.script == &s; }), ovs.end());
    std::string ignored;
    for (const auto row : affected) (void)reconcile_recipe_row(s.owner, row, ignored);
}

static bool reconcile_sublevel_cap(Runtime& r, uint16_t ordinal, std::string& error) {
    const auto it = r.sublevel_cap_originals.find(ordinal);
    if (it == r.sublevel_cap_originals.end() || !r.requirements.write_sublevel_max_level) return true;
    int32_t target = it->second;
    bool any_recorded = false;
    for (const auto& ov : r.sublevel_cap_tweaks) {
        if (ov.ordinal != ordinal) continue;
        any_recorded = true;
        if (is_active_script_override(ov.script)) target = ov.cap;
    }
    const bool ok = r.requirements.write_sublevel_max_level(r.requirements.user, ordinal, target, error);
    if (!any_recorded && ok) r.sublevel_cap_originals.erase(it);
    return ok;
}

bool apply_sublevel_cap_tweak(Script& s, uint16_t ordinal, int32_t cap, std::string& error) {
    auto& r = s.owner;
    if (!r.requirements.read_sublevel_max_level || !r.requirements.write_sublevel_max_level) {
        error = "SubLevel max_level adapter unavailable";
        return false;
    }
    if (r.sublevel_cap_tweaks.size() >= 256) { error = "active sublevel cap tweak limit (256)"; return false; }
    if (r.sublevel_cap_originals.find(ordinal) == r.sublevel_cap_originals.end()) {
        int32_t orig = 0;
        if (!r.requirements.read_sublevel_max_level(r.requirements.user, ordinal, orig, error)) return false;
        r.sublevel_cap_originals.emplace(ordinal, orig);
    }
    if (!r.requirements.write_sublevel_max_level(r.requirements.user, ordinal, cap, error)) return false;
    for (auto& ov : r.sublevel_cap_tweaks) {
        if (ov.script == &s && ov.generation == s.generation && ov.ordinal == ordinal) {
            ov.cap = cap;
            return true;
        }
    }
    r.sublevel_cap_tweaks.push_back({&s, s.generation, ordinal, cap});
    return true;
}

bool revert_sublevel_cap_tweak(Script& s, uint16_t ordinal, std::string& error) {
    auto& ovs = s.owner.sublevel_cap_tweaks;
    const auto prev = ovs.size();
    ovs.erase(std::remove_if(ovs.begin(), ovs.end(),
        [&](const auto& ov) { return ov.script == &s && ov.ordinal == ordinal; }), ovs.end());
    if (ovs.size() == prev) return false;
    return reconcile_sublevel_cap(s.owner, ordinal, error);
}

void cleanup_sublevel_cap_tweaks(Script& s) {
    auto& ovs = s.owner.sublevel_cap_tweaks;
    std::set<uint16_t> affected;
    for (const auto& ov : ovs) if (ov.script == &s) affected.insert(ov.ordinal);
    if (affected.empty()) return;
    ovs.erase(std::remove_if(ovs.begin(), ovs.end(),
        [&](const auto& ov) { return ov.script == &s; }), ovs.end());
    std::string ignored;
    for (const auto ord : affected) (void)reconcile_sublevel_cap(s.owner, ord, ignored);
}

static bool reconcile_char_scale(Runtime& r, uint16_t row, std::string& error) {
    const auto it = r.char_scale_originals.find(row);
    if (it == r.char_scale_originals.end() || !r.requirements.write_character_scale) return true;
    float target = it->second;
    bool any_recorded = false;
    for (const auto& ov : r.char_scale_tweaks) {
        if (ov.row != row) continue;
        any_recorded = true;
        if (is_active_script_override(ov.script)) target = ov.scale;
    }
    const bool ok = r.requirements.write_character_scale(r.requirements.user, row, target, error);
    if (!any_recorded && ok) r.char_scale_originals.erase(it);
    return ok;
}

bool apply_char_scale_tweak(Script& s, uint16_t row, float scale, std::string& error) {
    auto& r = s.owner;
    if (!r.requirements.read_character_scale || !r.requirements.write_character_scale) {
        error = "CharacterAppearanceIndexInfo scale adapter unavailable";
        return false;
    }
    if (r.char_scale_tweaks.size() >= 256) { error = "active character scale tweak limit (256)"; return false; }
    if (r.char_scale_originals.find(row) == r.char_scale_originals.end()) {
        float orig = 1.0f;
        if (!r.requirements.read_character_scale(r.requirements.user, row, orig, error)) return false;
        r.char_scale_originals.emplace(row, orig);
    }
    if (!r.requirements.write_character_scale(r.requirements.user, row, scale, error)) return false;
    for (auto& ov : r.char_scale_tweaks) {
        if (ov.script == &s && ov.generation == s.generation && ov.row == row) {
            ov.scale = scale;
            return true;
        }
    }
    r.char_scale_tweaks.push_back({&s, s.generation, row, scale});
    return true;
}

bool revert_char_scale_tweak(Script& s, uint16_t row, std::string& error) {
    auto& ovs = s.owner.char_scale_tweaks;
    const auto prev = ovs.size();
    ovs.erase(std::remove_if(ovs.begin(), ovs.end(),
        [&](const auto& ov) { return ov.script == &s && ov.row == row; }), ovs.end());
    if (ovs.size() == prev) return false;
    return reconcile_char_scale(s.owner, row, error);
}

void cleanup_char_scale_tweaks(Script& s) {
    auto& ovs = s.owner.char_scale_tweaks;
    std::set<uint16_t> affected;
    for (const auto& ov : ovs) if (ov.script == &s) affected.insert(ov.row);
    if (affected.empty()) return;
    ovs.erase(std::remove_if(ovs.begin(), ovs.end(),
        [&](const auto& ov) { return ov.script == &s; }), ovs.end());
    std::string ignored;
    for (const auto row : affected) (void)reconcile_char_scale(s.owner, row, ignored);
}

static bool reconcile_ban_days(Runtime& r, std::string& error) {
    if (!r.has_minigame_ban_days_orig || !r.requirements.write_minigame_ban_days) return true;
    uint32_t target = r.minigame_ban_days_orig;
    for (const auto& ov : r.minigame_ban_days_tweaks) {
        if (is_active_script_override(ov.script)) target = ov.days;
    }
    const bool ok = r.requirements.write_minigame_ban_days(r.requirements.user, target, error);
    if (r.minigame_ban_days_tweaks.empty() && ok) r.has_minigame_ban_days_orig = false;
    return ok;
}

bool apply_minigame_ban_days_tweak(Script& s, uint32_t days, std::string& error) {
    auto& r = s.owner;
    if (!r.requirements.read_minigame_ban_days || !r.requirements.write_minigame_ban_days) {
        error = "MiniGameBan duration adapter unavailable";
        return false;
    }
    if (!r.has_minigame_ban_days_orig) {
        uint32_t orig = 1;
        if (!r.requirements.read_minigame_ban_days(r.requirements.user, orig, error)) return false;
        r.minigame_ban_days_orig = orig;
        r.has_minigame_ban_days_orig = true;
    }
    if (!r.requirements.write_minigame_ban_days(r.requirements.user, days, error)) return false;
    for (auto& ov : r.minigame_ban_days_tweaks) {
        if (ov.script == &s && ov.generation == s.generation) { ov.days = days; return true; }
    }
    r.minigame_ban_days_tweaks.push_back({&s, s.generation, days});
    return true;
}

void cleanup_minigame_ban_days_tweaks(Script& s) {
    auto& ovs = s.owner.minigame_ban_days_tweaks;
    const auto prev = ovs.size();
    ovs.erase(std::remove_if(ovs.begin(), ovs.end(),
        [&](const auto& ov) { return ov.script == &s; }), ovs.end());
    if (ovs.size() != prev) {
        std::string ignored;
        (void)reconcile_ban_days(s.owner, ignored);
    }
}

// Validate all fatal structural errors before any setter or preview cleanup.
// Individual unsupported values still warn and leave the other fields usable.
static bool parse_tweaks_json(std::string_view sv, JsonDom& root, std::string& error) {
    error.clear();
    if (!parse_json_dom(sv, root) || (skip_json_ws(sv), !sv.empty()) || root.kind != JsonDom::Obj) {
        error = "malformed tweaks.json: expected JSON object";
        return false;
    }
    if (const auto* ver = root.get("schema_version")) {
        if (ver->kind != JsonDom::Num ||
            (ver->n != 1.0 && ver->n != 2.0 && ver->n != 3.0 && ver->n != 4.0 && ver->n != 5.0 && ver->n != 6.0)) {
            error = "unsupported schema_version in tweaks.json (expected 1, 2, 3, 4, 5, or 6)";
            return false;
        }
    }
    for (const auto& [tk, tv] : root.obj) {
        if (tk == "schema_version" || tk == "description") continue;
        if (tk == "hooks") {
            if (tv.kind != JsonDom::Arr) { error = "tweaks.json 'hooks' must be an array"; return false; }
            if (tv.arr.size() > 32) { error = "tweaks.json 'hooks' allows at most 32 entries"; return false; }
            continue;
        }
        const bool rows = tk == "items" || tk == "stores" || tk == "buffs" ||
                          tk == "craft_tools" || tk == "recipes";
        if (!rows && tk != "gameplay" && tk != "camera" && tk != "gamepad" &&
            tk != "hud" && tk != "blood" && tk != "physics") {
            error = "unknown key '" + tk + "' in tweaks.json";
            return false;
        }
        if (tv.kind != JsonDom::Obj) {
            error = "tweaks.json '" + tk + "' must be an object";
            return false;
        }
        if (rows && tv.obj.size() > 256) {
            error = "tweaks.json '" + tk + "' exceeds 256 entries";
            return false;
        }
        for (const auto& [name, value] : tv.obj) {
            if (rows && value.kind != JsonDom::Obj) {
                error = "tweaks.json " + tk.substr(0, tk.size() - 1) + " row " + name + " must be an object";
                return false;
            }
            if (tk == "physics" && name == "ragdoll" && value.kind != JsonDom::Obj) {
                error = "tweaks.json 'physics.ragdoll' must be an object";
                return false;
            }
        }
    }
    return true;
}

static void apply_validated_tweaks(Script& s, const JsonDom& root, std::size_t& applied_out) {
    auto parse_u16_row = [](std::string_view rsv, uint16_t& out_row) -> bool {
        if (rsv.empty()) return false;
        uint64_t v = 0;
        for (char c : rsv) {
            if (c < '0' || c > '9') return false;
            v = v * 10 + static_cast<uint64_t>(c - '0');
            if (v > 65535) return false;
        }
        out_row = static_cast<uint16_t>(v);
        return true;
    };

    if (const auto* items = root.get("items")) {
        for (const auto& [row_str, row_val] : items->obj) {
            uint16_t row_u16 = 0;
            if (!parse_u16_row(row_str, row_u16)) {
                s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] tweaks.json invalid row key '" + row_str + "'");
                continue;
            }
            bool set_stack = false, set_dur = false, set_cool = false, bad_field = false;
            int64_t stack_v = 0, cool_v = 0;
            uint16_t dur_v = 0;
            for (const auto& [fk, fv] : row_val.obj) {
                if (fk == "name" || fk == "note") continue;
                if (fk == "max_stack") {
                    if (fv.kind != JsonDom::Num || fv.n != std::floor(fv.n) || fv.n < 1.0 || fv.n > 1000000000.0) {
                        bad_field = true; break;
                    }
                    set_stack = true;
                    stack_v = static_cast<int64_t>(fv.n);
                } else if (fk == "max_durability") {
                    if (fv.kind != JsonDom::Num || fv.n != std::floor(fv.n) || fv.n < 0.0 || fv.n > 65535.0) {
                        bad_field = true; break;
                    }
                    set_dur = true;
                    dur_v = static_cast<uint16_t>(fv.n);
                } else if (fk == "cooldown_ms") {
                    if (fv.kind != JsonDom::Num || fv.n != std::floor(fv.n) || fv.n < 0.0 || fv.n > 3600000.0) {
                        bad_field = true; break;
                    }
                    set_cool = true;
                    cool_v = static_cast<int64_t>(fv.n);
                } else {
                    bad_field = true; break;
                }
            }
            if (bad_field) {
                s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] tweaks.json invalid field/range for row " + row_str);
                continue;
            }
            if (set_stack || set_dur || set_cool) {
                std::string err;
                if (apply_item_tweak(s, row_u16, set_stack, stack_v, set_dur, dur_v, set_cool, cool_v, err)) {
                    ++applied_out;
                } else {
                    s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] tweaks.json row " + row_str + ": " + err);
                }
            }
        }
    }

    if (const auto* stores = root.get("stores")) {
        for (const auto& [row_str, row_val] : stores->obj) {
            uint16_t row_u16 = 0;
            if (!parse_u16_row(row_str, row_u16)) {
                s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] tweaks.json invalid store row key '" + row_str + "'");
                continue;
            }
            StoreTweakFields f{};
            bool any = false, bad_field = false;
            auto int_range = [](const JsonDom& v, double lo, double hi) {
                return v.kind == JsonDom::Num && v.n == std::floor(v.n) && v.n >= lo && v.n <= hi;
            };
            for (const auto& [fk, fv] : row_val.obj) {
                if (fk == "name" || fk == "note") continue;
                if (fk == "sell_percents") {
                    if (!int_range(fv, 0.0, 10000.0)) { bad_field = true; break; }
                    f.set_sell_percents = any = true; f.sell_percents = static_cast<int64_t>(fv.n);
                } else if (fk == "sellable_stock_count") {
                    if (!int_range(fv, -1.0, 1000000.0)) { bad_field = true; break; }
                    f.set_sellable_stock_count = any = true; f.sellable_stock_count = static_cast<int32_t>(fv.n);
                } else if (fk == "buyable_stock_count") {
                    if (!int_range(fv, -1.0, 1000000.0)) { bad_field = true; break; }
                    f.set_buyable_stock_count = any = true; f.buyable_stock_count = static_cast<int32_t>(fv.n);
                } else if (fk == "is_blocked") {
                    if (fv.kind != JsonDom::Bool) { bad_field = true; break; }
                    f.set_is_blocked = any = true; f.is_blocked = fv.b;
                } else if (fk == "fixed_price") {
                    if (fv.kind != JsonDom::Bool) { bad_field = true; break; }
                    f.set_fixed_price = any = true; f.fixed_price = fv.b;
                } else if (fk == "reset_day") {
                    if (!int_range(fv, 0.0, 365.0)) { bad_field = true; break; }
                    f.set_reset_day = any = true; f.reset_day = static_cast<int32_t>(fv.n);
                } else if (fk == "reset_hour") {
                    if (!int_range(fv, 0.0, 23.0)) { bad_field = true; break; }
                    f.set_reset_hour = any = true; f.reset_hour = static_cast<int32_t>(fv.n);
                } else {
                    bad_field = true; break;
                }
            }
            if (bad_field) {
                s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] tweaks.json invalid field/range for store row " + row_str);
                continue;
            }
            if (any) {
                std::string err;
                if (apply_store_tweak(s, row_u16, f, err)) ++applied_out;
                else s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] tweaks.json store row " + row_str + ": " + err);
            }
        }
    }

    if (const auto* buffs = root.get("buffs")) {
        for (const auto& [row_str, row_val] : buffs->obj) {
            uint16_t row_u16 = 0;
            if (!parse_u16_row(row_str, row_u16)) {
                s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] tweaks.json invalid buff row key '" + row_str + "'");
                continue;
            }
            BuffTweakFields f{};
            bool any = false, bad_field = false;
            auto int_range = [](const JsonDom& v, double lo, double hi) {
                return v.kind == JsonDom::Num && v.n == std::floor(v.n) && v.n >= lo && v.n <= hi;
            };
            for (const auto& [fk, fv] : row_val.obj) {
                if (fk == "name" || fk == "note") continue;
                if (fk == "min_level") {
                    if (!int_range(fv, 0.0, 1000.0)) { bad_field = true; break; }
                    f.set_min_level = any = true; f.min_level = static_cast<int32_t>(fv.n);
                } else if (fk == "max_level") {
                    if (!int_range(fv, 0.0, 1000.0)) { bad_field = true; break; }
                    f.set_max_level = any = true; f.max_level = static_cast<int32_t>(fv.n);
                } else if (fk == "use_global_timer") {
                    if (fv.kind != JsonDom::Bool) { bad_field = true; break; }
                    f.set_use_global_timer = any = true; f.use_global_timer = fv.b;
                } else {
                    bad_field = true; break;
                }
            }
            if (bad_field) {
                s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] tweaks.json invalid field/range for buff row " + row_str);
                continue;
            }
            if (any) {
                std::string err;
                if (apply_buff_tweak(s, row_u16, f, err)) ++applied_out;
                else s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] tweaks.json buff row " + row_str + ": " + err);
            }
        }
    }

    if (const auto* tools = root.get("craft_tools")) {
        for (const auto& [row_str, row_val] : tools->obj) {
            uint16_t row_u16 = 0;
            if (!parse_u16_row(row_str, row_u16)) {
                s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] tweaks.json invalid craft_tool row key '" + row_str + "'");
                continue;
            }
            CraftToolTweakFields f{};
            bool any = false, bad_field = false;
            auto int_range = [](const JsonDom& v, double lo, double hi) {
                return v.kind == JsonDom::Num && v.n == std::floor(v.n) && v.n >= lo && v.n <= hi;
            };
            for (const auto& [fk, fv] : row_val.obj) {
                if (fk == "name" || fk == "note") continue;
                if (fk == "is_blocked") {
                    if (fv.kind != JsonDom::Bool) { bad_field = true; break; }
                    f.set_is_blocked = any = true; f.is_blocked = fv.b;
                } else if (fk == "fail_item_row") {
                    if (!int_range(fv, 0.0, 65535.0)) { bad_field = true; break; }
                    f.set_fail_item_row = any = true; f.fail_item_row = static_cast<uint16_t>(fv.n);
                } else {
                    bad_field = true; break;
                }
            }
            if (bad_field) {
                s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] tweaks.json invalid field/range for craft_tool row " + row_str);
                continue;
            }
            if (any) {
                std::string err;
                if (apply_craft_tool_tweak(s, row_u16, f, err)) ++applied_out;
                else s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] tweaks.json craft_tool row " + row_str + ": " + err);
            }
        }
    }

    if (const auto* recipes = root.get("recipes")) {
        for (const auto& [row_str, row_val] : recipes->obj) {
            uint16_t row_u16 = 0;
            if (!parse_u16_row(row_str, row_u16)) {
                s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] tweaks.json invalid recipe row key '" + row_str + "'");
                continue;
            }
            RecipeTweakFields f{};
            bool any = false, bad_field = false;
            auto int_range = [](const JsonDom& v, double lo, double hi) {
                return v.kind == JsonDom::Num && v.n == std::floor(v.n) && v.n >= lo && v.n <= hi;
            };
            for (const auto& [fk, fv] : row_val.obj) {
                if (fk == "name" || fk == "note") continue;
                if (fk == "craft_tool_row") {
                    if (!int_range(fv, 0.0, 65535.0)) { bad_field = true; break; }
                    f.set_craft_tool_row = any = true; f.craft_tool_row = static_cast<uint16_t>(fv.n);
                } else if (fk == "required_knowledge_row") {
                    if (!int_range(fv, 0.0, 65535.0)) { bad_field = true; break; }
                    f.set_required_knowledge_row = any = true; f.required_knowledge_row = static_cast<uint16_t>(fv.n);
                } else if (fk == "apply_enchant_level") {
                    if (fv.kind != JsonDom::Bool) { bad_field = true; break; }
                    f.set_apply_enchant_level = any = true; f.apply_enchant_level = fv.b;
                } else if (fk == "material_count_scale") {
                    if (fv.kind != JsonDom::Num || !std::isfinite(fv.n) || fv.n < 0.0 || fv.n > 10.0) { bad_field = true; break; }
                    f.set_material_count_scale = any = true; f.material_count_scale = static_cast<float>(fv.n);
                } else {
                    bad_field = true; break;
                }
            }
            if (bad_field) {
                s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] tweaks.json invalid field/range for recipe row " + row_str);
                continue;
            }
            if (any) {
                std::string err;
                if (apply_recipe_tweak(s, row_u16, f, err)) ++applied_out;
                else s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] tweaks.json recipe row " + row_str + ": " + err);
            }
        }
    }

    if (const auto* gp = root.get("gameplay")) {
        for (const auto& [gk, gv] : gp->obj) {
            if (gk == "note") continue;
            std::string err;
            bool ok = false;
            if (gv.kind == JsonDom::Bool) {
                ok = apply_gameplay_tweak_bool(s, gk, gv.b, err);
            } else if (gv.kind == JsonDom::Num) {
                ok = apply_gameplay_tweak_num(s, gk, gv.n, err);
            } else {
                err = "expected number or boolean";
            }
            if (ok) {
                ++applied_out;
            } else {
                s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] tweaks.json gameplay '" + gk + "': " + err);
            }
        }
    }

    auto apply_mapped_tweak_entry = [&](const char* block_name, std::string_view gk, const JsonDom& gv) {
        std::string err;
        bool ok = false;
        if (gv.kind == JsonDom::Bool) ok = apply_gameplay_tweak_bool(s, gk, gv.b, err);
        else if (gv.kind == JsonDom::Num) ok = apply_gameplay_tweak_num(s, gk, gv.n, err);
        else err = "expected number or boolean";
        if (ok) ++applied_out;
        else s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] tweaks.json " + std::string(block_name) + " '" + std::string(gk) + "': " + err);
    };

    if (const auto* cam = root.get("camera")) {
        for (const auto& [ck, cv] : cam->obj) {
            if (ck == "note") continue;
            if (ck == "distance_scale") apply_mapped_tweak_entry("camera", "camera_distance_scale", cv);
            else if (ck == "offset_x") apply_mapped_tweak_entry("camera", "camera_offset_x", cv);
            else if (ck == "offset_y") apply_mapped_tweak_entry("camera", "camera_offset_y", cv);
            else if (ck == "offset_z") apply_mapped_tweak_entry("camera", "camera_offset_z", cv);
            else if (ck == "yaw_speed") apply_mapped_tweak_entry("camera", "camera_yaw_speed", cv);
            else if (ck == "pitch_speed") apply_mapped_tweak_entry("camera", "camera_pitch_speed", cv);
            else if (ck == "turn_speed" && cv.kind == JsonDom::Num) {
                apply_mapped_tweak_entry("camera", "camera_yaw_speed", cv);
                apply_mapped_tweak_entry("camera", "camera_pitch_speed", cv);
            }
            else if (ck == "input_damping") apply_mapped_tweak_entry("camera", "camera_input_damping", cv);
            else if (ck == "pivot_smoothing") apply_mapped_tweak_entry("camera", "camera_pivot_smoothing", cv);
            else if (ck == "sway_scale") apply_mapped_tweak_entry("camera", "camera_sway_scale", cv);
            else if (ck == "pitch_zoom") apply_mapped_tweak_entry("camera", "camera_pitch_zoom", cv);
            else if (ck == "camera_shake") apply_mapped_tweak_entry("camera", "camera_shake", cv);
            else if (ck == "fov") apply_mapped_tweak_entry("camera", "camera_fov", cv);
            else if (ck == "roll") apply_mapped_tweak_entry("camera", "camera_roll", cv);
            else s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] tweaks.json camera unknown key '" + ck + "'");
        }
    }

    if (const auto* gp_pad = root.get("gamepad")) {
        for (const auto& [pk, pv] : gp_pad->obj) {
            if (pk == "note") continue;
            if (pk == "sensitivity" && pv.kind == JsonDom::Num) {
                apply_mapped_tweak_entry("gamepad", "gamepad_sensitivity_x", pv);
                apply_mapped_tweak_entry("gamepad", "gamepad_sensitivity_y", pv);
            }
            else if (pk == "sensitivity_x") apply_mapped_tweak_entry("gamepad", "gamepad_sensitivity_x", pv);
            else if (pk == "sensitivity_y") apply_mapped_tweak_entry("gamepad", "gamepad_sensitivity_y", pv);
            else if (pk == "inner_deadzone") apply_mapped_tweak_entry("gamepad", "gamepad_inner_deadzone", pv);
            else if (pk == "outer_deadzone") apply_mapped_tweak_entry("gamepad", "gamepad_outer_deadzone", pv);
            else if (pk == "curve") apply_mapped_tweak_entry("gamepad", "gamepad_curve", pv);
            else s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] tweaks.json gamepad unknown key '" + pk + "'");
        }
    }

    cleanup_script_hud_overrides(s);
    if (const auto* hud_obj = root.get("hud")) {
        for (const auto& [hk, hv] : hud_obj->obj) {
            if (hk == "note") continue;
            if (hk == "letterbox") apply_mapped_tweak_entry("hud", "hud_letterbox", hv);
            else if (hk == "letterbox_scale") apply_mapped_tweak_entry("hud", "hud_letterbox_scale", hv);
            else if (hk == "hide_elements" || hk == "show_elements") {
                if (hv.kind != JsonDom::Arr) {
                    s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] tweaks.json hud." + hk + ": expected array of element names");
                    continue;
                }
                const bool vis = (hk == "show_elements");
                for (const auto& el : hv.arr) {
                    if (el.kind != JsonDom::Str || el.s.empty()) continue;
                    std::string err;
                    if (!tracked_hud_set_element(s, el.s, vis, err)) {
                        s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] tweaks.json hud." + hk + " '" + el.s + "': " + err);
                    } else {
                        ++applied_out;
                    }
                }
            } else {
                s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] tweaks.json hud unknown key '" + hk + "'");
            }
        }
    }

    if (const auto* blood_obj = root.get("blood")) {
        for (const auto& [bk, bv] : blood_obj->obj) {
            if (bk == "note") continue;
            if (bk == "decal_lifetime_scale") apply_mapped_tweak_entry("blood", "blood_decal_lifetime_scale", bv);
            else if (bk == "decal_fade_scale") apply_mapped_tweak_entry("blood", "blood_decal_fade_scale", bv);
            else if (bk == "splatter_scale") apply_mapped_tweak_entry("blood", "blood_splatter_scale", bv);
            else if (bk == "splatter_lifetime_scale") apply_mapped_tweak_entry("blood", "blood_splatter_lifetime_scale", bv);
            else if (bk == "pool_scale") apply_mapped_tweak_entry("blood", "blood_pool_scale", bv);
            else if (bk == "pool_lifetime_scale" || bk == "pool_lifetime") apply_mapped_tweak_entry("blood", "blood_pool_lifetime_scale", bv);
            else if (bk == "max_body_decals") apply_mapped_tweak_entry("blood", "blood_max_body_decals", bv);
            else if (bk == "player_only") apply_mapped_tweak_entry("blood", "blood_player_only", bv);
            else if (bk == "npc_only") apply_mapped_tweak_entry("blood", "blood_npc_only", bv);
            else if (bk == "droplet_count_scale") apply_mapped_tweak_entry("blood", "blood_droplet_count_scale", bv);
            else if (bk == "spray_velocity_scale") apply_mapped_tweak_entry("blood", "blood_spray_velocity_scale", bv);
            else if (bk == "gravity_scale") apply_mapped_tweak_entry("blood", "blood_gravity_scale", bv);
            else if (bk == "sim_speed_scale") apply_mapped_tweak_entry("blood", "blood_sim_speed_scale", bv);
            else if (bk == "opacity_scale") apply_mapped_tweak_entry("blood", "blood_opacity_scale", bv);
            else if (bk == "decal_all_surfaces") apply_mapped_tweak_entry("blood", "blood_decal_all_surfaces", bv);
            else if (bk == "wetness_duration_scale") apply_mapped_tweak_entry("blood", "blood_wetness_duration_scale", bv);
            else if (bk == "crisp_blood_decals") apply_mapped_tweak_entry("blood", "blood_crisp_decals", bv);
            else if (bk == "blood_tint_r") apply_mapped_tweak_entry("blood", "blood_tint_r", bv);
            else if (bk == "blood_tint_g") apply_mapped_tweak_entry("blood", "blood_tint_g", bv);
            else if (bk == "blood_tint_b") apply_mapped_tweak_entry("blood", "blood_tint_b", bv);
            else if (bk == "body_wet_gloss") apply_mapped_tweak_entry("blood", "blood_body_wet_gloss", bv);
            else if (bk == "body_stain_opacity") apply_mapped_tweak_entry("blood", "blood_body_stain_opacity", bv);
            else if (bk == "body_slope_sharpness") apply_mapped_tweak_entry("blood", "blood_body_slope_sharpness", bv);
            else if (bk == "body_blood_scale") apply_mapped_tweak_entry("blood", "blood_body_scale", bv);
            else if (bk == "unlimited_blood_pools") apply_mapped_tweak_entry("blood", "blood_unlimited_pools", bv);
            else if (bk == "multi_hit_blood_count") apply_mapped_tweak_entry("blood", "blood_multi_hit_count", bv);
            else if (bk == "weapon_blood_lifetime_scale") apply_mapped_tweak_entry("blood", "blood_weapon_lifetime_scale", bv);
            else if (bk == "weapon_blood_opacity_scale") apply_mapped_tweak_entry("blood", "blood_weapon_opacity_scale", bv);
            else if (bk == "player_attacker_spatter") apply_mapped_tweak_entry("blood", "blood_player_attacker_spatter", bv);
            else if (bk == "player_spatter_intensity") apply_mapped_tweak_entry("blood", "blood_player_spatter_intensity", bv);
            else if (bk == "player_blood_duration_sec") apply_mapped_tweak_entry("blood", "blood_player_duration_sec", bv);
            else if (bk == "spawn_hit_blood_pools") apply_mapped_tweak_entry("blood", "blood_spawn_hit_pools", bv);
            else if (bk == "corpse_bleed_pools") apply_mapped_tweak_entry("blood", "blood_corpse_bleed_pools", bv);
            else if (bk == "arterial_spray_bursts") apply_mapped_tweak_entry("blood", "blood_arterial_spray_bursts", bv);
            else if (bk == "bloody_footprints") apply_mapped_tweak_entry("blood", "blood_footprints", bv);
            else if (bk == "max_spawned_blood_pools") apply_mapped_tweak_entry("blood", "blood_max_spawned_pools", bv);
            else if (bk == "spawned_blood_scale") apply_mapped_tweak_entry("blood", "blood_spawned_scale", bv);
            else s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] tweaks.json blood unknown key '" + bk + "'");
        }
    }

    if (const auto* phys_obj = root.get("physics")) {
        for (const auto& [pk, pv] : phys_obj->obj) {
            if (pk == "note") continue;
            if (pk == "destruction_lifetime_scale") apply_mapped_tweak_entry("physics", "physics_destruction_lifetime_scale", pv);
            else if (pk == "destruction_distance_scale") apply_mapped_tweak_entry("physics", "physics_destruction_distance_scale", pv);
            else if (pk == "destruction_max_pieces") apply_mapped_tweak_entry("physics", "physics_destruction_max_pieces", pv);
            else if (pk == "debris_fade_scale") apply_mapped_tweak_entry("physics", "physics_debris_fade_scale", pv);
            else if (pk == "destruction_persistent") apply_mapped_tweak_entry("physics", "physics_destruction_persistent", pv);
            else if (pk == "destruction_full_physics_debris") apply_mapped_tweak_entry("physics", "physics_destruction_full_physics", pv);
            else if (pk == "destruction_fragility") apply_mapped_tweak_entry("physics", "physics_destruction_fragility", pv);
            else if (pk == "destruction_easy_shatter") apply_mapped_tweak_entry("physics", "physics_destruction_easy_shatter", pv);
            else if (pk == "destruction_contact_break_scale") apply_mapped_tweak_entry("physics", "physics_destruction_contact_scale", pv);
            else if (pk == "destruction_debris_scatter_scale") apply_mapped_tweak_entry("physics", "physics_destruction_scatter_scale", pv);
            else if (pk == "destruction_debris_gravity_factor") apply_mapped_tweak_entry("physics", "physics_destruction_debris_gravity", pv);
            else if (pk == "destruction_debris_linear_damping") apply_mapped_tweak_entry("physics", "physics_destruction_debris_lin_damp", pv);
            else if (pk == "destruction_debris_angular_damping") apply_mapped_tweak_entry("physics", "physics_destruction_debris_ang_damp", pv);
            else if (pk == "destruction_debris_mass") apply_mapped_tweak_entry("physics", "physics_destruction_debris_mass", pv);
            else if (pk == "destruction_damage_scale") apply_mapped_tweak_entry("physics", "physics_destruction_damage_scale", pv);
            else if (pk == "destruction_one_hit_destroy") apply_mapped_tweak_entry("physics", "physics_destruction_one_hit", pv);
            else if (pk == "destruction_chain_reaction_scale") apply_mapped_tweak_entry("physics", "physics_destruction_chain_scale", pv);
            else if (pk == "destruction_debris_no_cull") apply_mapped_tweak_entry("physics", "physics_destruction_debris_no_cull", pv);
            else if (pk == "destruction_debris_restitution") apply_mapped_tweak_entry("physics", "physics_destruction_debris_restit", pv);
            else if (pk == "destruction_debris_friction") apply_mapped_tweak_entry("physics", "physics_destruction_debris_friction", pv);
            else if (pk == "destruction_debris_max_linear_speed") apply_mapped_tweak_entry("physics", "physics_destruction_debris_max_lin", pv);
            else if (pk == "destruction_debris_max_angular_speed") apply_mapped_tweak_entry("physics", "physics_destruction_debris_max_ang", pv);
            else if (pk == "destruction_debris_density") apply_mapped_tweak_entry("physics", "physics_destruction_debris_density", pv);
            else if (pk == "unlock_disabled_destructibles" || pk == "destruction_unlock_disabled") {
                if (pv.kind == JsonDom::Str) {
                    JsonDom mapped; mapped.kind = JsonDom::Num;
                    if (pv.s == "off") mapped.n = 0.0;
                    else if (pv.s == "safe_world_props" || pv.s == "safe") mapped.n = 1.0;
                    else if (pv.s == "all_fractured_sandbox" || pv.s == "all" || pv.s == "sandbox") mapped.n = 2.0;
                    else mapped.n = -1.0;
                    apply_mapped_tweak_entry("physics", "physics_destruction_unlock_disabled", mapped);
                } else {
                    apply_mapped_tweak_entry("physics", "physics_destruction_unlock_disabled", pv);
                }
            }
            else if (pk == "air_density") apply_mapped_tweak_entry("physics", "physics_air_density", pv);
            else if (pk == "world_gravity_scale") apply_mapped_tweak_entry("physics", "physics_world_gravity_scale", pv);
            else if (pk == "npc_collision") apply_mapped_tweak_entry("physics", "physics_npc_collision", pv);
            else if (pk == "ragdoll_impulse_scale") apply_mapped_tweak_entry("physics", "physics_ragdoll_impulse_scale", pv);
            else if (pk == "ragdoll_horizontal_scale") apply_mapped_tweak_entry("physics", "physics_ragdoll_horizontal_scale", pv);
            else if (pk == "ragdoll_upward_lift") apply_mapped_tweak_entry("physics", "physics_ragdoll_upward_lift", pv);
            else if (pk == "ragdoll_velocity_scale") apply_mapped_tweak_entry("physics", "physics_ragdoll_velocity_scale", pv);
            else if (pk == "ragdoll_transition_scale") apply_mapped_tweak_entry("physics", "physics_ragdoll_transition_scale", pv);
            else if (pk == "corpse_lifetime_sec") apply_mapped_tweak_entry("physics", "physics_corpse_lifetime_sec", pv);
            else if (pk == "max_dead_bodies") apply_mapped_tweak_entry("physics", "physics_max_dead_bodies", pv);
            else if (pk == "ragdoll_instant_free_fall") apply_mapped_tweak_entry("physics", "physics_ragdoll_instant_free_fall", pv);
            else if (pk == "ragdoll_motor_stiffness") apply_mapped_tweak_entry("physics", "physics_ragdoll_motor_stiffness", pv);
            else if (pk == "ragdoll_never_freeze") apply_mapped_tweak_entry("physics", "physics_ragdoll_never_freeze", pv);
            else if (pk == "ragdoll_unclamp_speed") apply_mapped_tweak_entry("physics", "physics_ragdoll_unclamp_speed", pv);
            else if (pk == "ragdoll_death_launch_scale") apply_mapped_tweak_entry("physics", "physics_ragdoll_death_launch_scale", pv);
            else if (pk == "ragdoll_gravity_factor") apply_mapped_tweak_entry("physics", "physics_ragdoll_gravity_factor", pv);
            else if (pk == "ragdoll_linear_damping") apply_mapped_tweak_entry("physics", "physics_ragdoll_linear_damping", pv);
            else if (pk == "ragdoll_angular_damping") apply_mapped_tweak_entry("physics", "physics_ragdoll_angular_damping", pv);
            else if (pk == "ragdoll") {
                for (const auto& [rk, rv] : pv.obj) {
                    if (rk == "note") continue;
                    if (rk == "impulse_scale") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_impulse_scale", rv);
                    else if (rk == "horizontal_scale") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_horizontal_scale", rv);
                    else if (rk == "upward_lift") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_upward_lift", rv);
                    else if (rk == "velocity_scale") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_velocity_scale", rv);
                    else if (rk == "transition_scale") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_transition_scale", rv);
                    else if (rk == "corpse_lifetime_sec") apply_mapped_tweak_entry("physics.ragdoll", "physics_corpse_lifetime_sec", rv);
                    else if (rk == "max_dead_bodies") apply_mapped_tweak_entry("physics.ragdoll", "physics_max_dead_bodies", rv);
                    else if (rk == "instant_free_fall") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_instant_free_fall", rv);
                    else if (rk == "motor_stiffness") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_motor_stiffness", rv);
                    else if (rk == "never_freeze") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_never_freeze", rv);
                    else if (rk == "unclamp_speed") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_unclamp_speed", rv);
                    else if (rk == "death_launch_scale") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_death_launch_scale", rv);
                    else if (rk == "gravity_factor") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_gravity_factor", rv);
                    else if (rk == "linear_damping") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_linear_damping", rv);
                    else if (rk == "angular_damping") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_angular_damping", rv);
                    else if (rk == "frame0_death_ragdoll") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_frame0_death", rv);
                    else if (rk == "no_kill_animations") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_no_kill_animations", rv);
                    else if (rk == "bypass_fatal_bleedout") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_bypass_fatal", rv);
                    else if (rk == "suppress_kill_slowmo") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_suppress_kill_slowmo", rv);
                    else if (rk == "suppress_finisher_camera") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_suppress_finisher_camera", rv);
                    else if (rk == "reduce_hit_reactions") {
                        if (rv.kind == JsonDom::Str) {
                            JsonDom mapped; mapped.kind = JsonDom::Num;
                            if (rv.s == "off") mapped.n = 0.0;
                            else if (rv.s == "reduce_pushback" || rv.s == "pushback") mapped.n = 1.0;
                            else if (rv.s == "suppress_all" || rv.s == "suppress") mapped.n = 2.0;
                            else if (rv.s == "full_strip" || rv.s == "full_server_and_anim_strip") mapped.n = 3.0;
                            else mapped.n = -1.0;
                            apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_reduce_hit_reactions", mapped);
                        } else {
                            apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_reduce_hit_reactions", rv);
                        }
                    }
                    else if (rk == "hit_flinch_enabled") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_hit_flinch_enabled", rv);
                    else if (rk == "hit_flinch_preset") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_hit_flinch_preset", rv);
                    else if (rk == "hit_flinch_duration") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_hit_flinch_duration", rv);
                    else if (rk == "hit_flinch_stiffness") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_hit_flinch_stiffness", rv);
                    else if (rk == "hit_flinch_impulse") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_hit_flinch_impulse", rv);
                    else if (rk == "hit_flinch_cooldown") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_hit_flinch_cooldown", rv);
                    else if (rk == "heavy_hit_trips") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_heavy_hit_trips", rv);
                    else if (rk == "heavy_hit_min_damage") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_heavy_hit_min_damage", rv);
                    else if (rk == "heavy_hit_chance") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_heavy_hit_chance", rv);
                    else if (rk == "heavy_hit_cooldown") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_heavy_hit_cooldown", rv);
                    else if (rk == "heavy_hit_impulse") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_heavy_hit_impulse", rv);
                    else if (rk == "sprint_bump_trips") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_sprint_bump_trips", rv);
                    else if (rk == "sprint_bump_target") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_sprint_bump_target", rv);
                    else if (rk == "sprint_bump_min_speed") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_sprint_bump_min_speed", rv);
                    else if (rk == "sprint_bump_cooldown") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_sprint_bump_cooldown", rv);
                    else if (rk == "sprint_bump_impulse") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_sprint_bump_impulse", rv);
                    else if (rk == "hit_reaction_duration_scale") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_hit_react_dur", rv);
                    else if (rk == "hit_pushback_scale") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_hit_pushback", rv);
                    else if (rk == "disable_finisher_grabs") {
                        if (rv.kind == JsonDom::Str) {
                            JsonDom mapped; mapped.kind = JsonDom::Num;
                            if (rv.s == "off") mapped.n = 0.0;
                            else if (rv.s == "fatal_groggy") mapped.n = 1.0;
                            else if (rv.s == "lethal_assassination") mapped.n = 2.0;
                            else mapped.n = -1.0;
                            apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_disable_finishers", mapped);
                        } else {
                            apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_disable_finishers", rv);
                        }
                    }
                    else if (rk == "finisher_hp_threshold") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_finisher_hp_thresh", rv);
                    else if (rk == "player_hitstop_scale") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_player_hitstop", rv);
                    else if (rk == "npc_hitstop_scale") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_npc_hitstop", rv);
                    else if (rk == "player_attack_anim_speed") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_player_atk_speed", rv);
                    else if (rk == "player_recovery_speed") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_player_rec_speed", rv);
                    else if (rk == "npc_hit_reaction_speed") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_npc_react_speed", rv);
                    else if (rk == "attack_cancel_window_scale") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_cancel_window", rv);
                    else if (rk == "suppress_combat_camera_lock") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_suppress_cam_lock", rv);
                    else if (rk == "suppress_forced_attack_rotation") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_suppress_atk_rot", rv);
                    else if (rk == "motor_tau_scale") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_motor_tau", rv);
                    else if (rk == "motor_damping_scale") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_motor_damping", rv);
                    else if (rk == "motor_max_force_scale") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_motor_max_force", rv);
                    else if (rk == "hierarchy_gain_scale") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_hierarchy_gain", rv);
                    else if (rk == "impulse_mode") {
                        if (rv.kind == JsonDom::Str) {
                            JsonDom mapped; mapped.kind = JsonDom::Num;
                            if (rv.s == "directional") mapped.n = 0.0;
                            else if (rv.s == "limb_whip") mapped.n = 1.0;
                            else if (rv.s == "spinless") mapped.n = 2.0;
                            else mapped.n = -1.0;
                            apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_impulse_mode", mapped);
                        } else {
                            apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_impulse_mode", rv);
                        }
                    }
                    else if (rk == "directional_falloff") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_dir_falloff", rv);
                    else if (rk == "point_falloff") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_point_falloff", rv);
                    else if (rk == "corpse_piling") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_corpse_piling", rv);
                    else if (rk == "debris_hits_ragdolls") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_debris_ragdolls", rv);
                    else if (rk == "debris_hits_npcs") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_debris_npcs", rv);
                    else if (rk == "corpses_hit_npcs") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_corpses_npcs", rv);
                    else if (rk == "bowling_trip_threshold") apply_mapped_tweak_entry("physics.ragdoll", "physics_ragdoll_bowling_thresh", rv);
                    else s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] tweaks.json physics.ragdoll unknown key '" + rk + "'");
                }
            } else {
                s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] tweaks.json physics unknown key '" + pk + "'");
            }
        }
    }

    {
        const auto prev_hooks = s.owner.game_hooks.size();
        s.owner.game_hooks.erase(std::remove_if(s.owner.game_hooks.begin(), s.owner.game_hooks.end(),
            [&](const auto& h) { return h.script == &s && h.from_tweaks_json; }), s.owner.game_hooks.end());
        if (s.owner.game_hooks.size() != prev_hooks && !root.get("hooks")) {
            recompute_game_hooks(s.owner);
        }
    }

    if (const auto* hooks = root.get("hooks")) {
        const auto first_hook = s.owner.game_hooks.size();
        for (std::size_t hi = 0; hi < hooks->arr.size(); ++hi) {
            const auto& hobj = hooks->arr[hi];
            if (hobj.kind != JsonDom::Obj) continue;
            const auto* ch_v = hobj.get("channel");
            if (!ch_v || ch_v->kind != JsonDom::Str || !valid_hook_channel_name(ch_v->s)) {
                s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] tweaks.json hook[" + std::to_string(hi) + "]: unknown channel");
                continue;
            }
            const auto mine = std::count_if(s.owner.game_hooks.begin(), s.owner.game_hooks.end(),
                [&](const auto& h) { return h.script == &s; });
            if (mine >= 64 || s.owner.game_hooks.size() >= 256) {
                s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] tweaks.json hook limit reached");
                break;
            }
            Runtime::GameHookEntry entry;
            entry.script = &s;
            entry.generation = s.generation;
            entry.id = s.next_handle_id++;
            entry.folder = s.folder;
            entry.channel = ch_v->s;
            entry.from_tweaks_json = true;
            if (entry.channel == "on_damage") entry.target = "dealt";
            if (const auto* tgt = hobj.get("target")) {
                if (entry.channel != "on_damage" || tgt->kind != JsonDom::Str ||
                    (tgt->s != "dealt" && tgt->s != "taken")) {
                    s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] tweaks.json hook[" + std::to_string(hi) + "]: invalid target");
                    continue;
                }
                entry.target = tgt->s;
            }
            bool bad_opt = false;
            if (const auto* pr = hobj.get("priority")) {
                if (pr->kind != JsonDom::Num || pr->n != std::floor(pr->n) || pr->n < -1000.0 || pr->n > 1000.0) bad_opt = true;
                else entry.priority = static_cast<int>(pr->n);
            }
            if (!bad_opt) if (const auto* mu = hobj.get("mult")) {
                if (mu->kind != JsonDom::Num || mu->n < 0.0 || mu->n > 100.0) bad_opt = true;
                else entry.mult = mu->n;
            }
            if (!bad_opt) if (const auto* ad = hobj.get("add")) {
                if (ad->kind != JsonDom::Num || ad->n < -1000.0 || ad->n > 1000.0) bad_opt = true;
                else entry.add = ad->n;
            }
            if (!bad_opt) if (const auto* en = hobj.get("enabled")) {
                if (en->kind != JsonDom::Bool) bad_opt = true;
                else entry.enabled = en->b;
            }
            if (bad_opt) {
                s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] tweaks.json hook[" + std::to_string(hi) + "]: invalid option range");
                continue;
            }
            s.owner.game_hooks.push_back(std::move(entry));
        }
        if (s.owner.game_hooks.size() != first_hook) {
            recompute_game_hooks(s.owner);
            for (std::size_t i = first_hook; i < s.owner.game_hooks.size(); ++i)
                if (!s.owner.game_hooks[i].apply_failed) ++applied_out;
        }
    }
}

bool apply_tweaks_json(Script& s, std::string_view json_text, std::size_t& applied_out, std::string& error) {
    applied_out = 0;
    JsonDom root;
    if (!parse_tweaks_json(json_text, root, error)) return false;
    apply_validated_tweaks(s, root, applied_out);
    return true;
}

void apply_autoload_tweaks(Script& s) {
    s.tweaks_json_attempted = true;
    if (!s.directory || !s.changes_allowed || !s.owner.limits.server_commands ||
        s.manifest.lua_api < 4 || s.console)
        return;
    std::string json_text;
    if (s.has_tweaks_json_snapshot) {
        json_text = s.tweaks_json_snapshot;
    } else {
        try {
            json_text = s.directory->read("tweaks.json", 65536, true);
        } catch (const std::exception& e) {
            s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] failed reading tweaks.json: " + e.what());
            return;
        }
    }
    if (json_text.empty()) return;
    std::size_t applied = 0;
    std::string err;
    if (!apply_tweaks_json(s, json_text, applied, err)) {
        s.owner.log(BSX_LOG_WARN, "[" + s.folder + "] " + err + " (ignored cleanly)");
        return;
    }
    if (applied > 0)
        s.owner.log(BSX_LOG_INFO, "[" + s.folder + "] applied " + std::to_string(applied) + " tweaks.json override(s)");
}

bool reconcile_stat_bonus(Runtime& r, uint32_t stat_id, std::string& error) {
    if (!r.requirements.set_stat_bonus) {
        error = "stat bonus control unavailable";
        return false;
    }
    int64_t next_delta = 0;
    for (auto it = r.stat_bonus_tweaks.rbegin(); it != r.stat_bonus_tweaks.rend(); ++it) {
        if (it->stat_id == stat_id && is_active_script_override(it->script)) {
            next_delta = it->delta;
            break;
        }
    }
    return r.requirements.set_stat_bonus(r.requirements.user, stat_id, next_delta, error);
}

void cleanup_stat_bonuses(Script& s) {
    auto& ovs = s.owner.stat_bonus_tweaks;
    std::vector<uint32_t> affected;
    for (const auto& ov : ovs) {
        if (ov.script == &s && std::find(affected.begin(), affected.end(), ov.stat_id) == affected.end())
            affected.push_back(ov.stat_id);
    }
    if (affected.empty()) return;
    ovs.erase(std::remove_if(ovs.begin(), ovs.end(),
        [&](const auto& ov) { return ov.script == &s; }), ovs.end());
    std::string err;
    for (uint32_t stat_id : affected) (void)reconcile_stat_bonus(s.owner, stat_id, err);
}

static bool dispatch_set_weather(Runtime& r, float precip, float humidity, float cloud,
                                 float wind_dir, float wind_speed, float rain, float snow,
                                 const WeatherAtmosphereOpts& ex, std::string& error) {
    if (r.requirements.queue_set_weather_ex) {
        return r.requirements.queue_set_weather_ex(
            r.requirements.user, precip, humidity, cloud, wind_dir, wind_speed, rain, snow, ex, error);
    }
    if (!r.requirements.queue_set_weather) {
        error = "server weather command unavailable";
        return false;
    }
    return r.requirements.queue_set_weather(
        r.requirements.user, precip, humidity, cloud, wind_dir, wind_speed, rain, snow, error);
}

static bool reconcile_weather(Runtime& r, std::string& error) {
    for (auto it = r.weather_tweaks.rbegin(); it != r.weather_tweaks.rend(); ++it) {
        if (is_active_script_override(it->script)) {
            return dispatch_set_weather(
                r, it->precip, it->humidity, it->cloud,
                it->wind_dir, it->wind_speed, it->rain, it->snow, it->ex, error);
        }
    }
    if (!r.requirements.queue_reset_weather) return true;
    return r.requirements.queue_reset_weather(r.requirements.user, error);
}

bool apply_weather_tweak(Script& s, float precip, float humidity, float cloud,
                         float wind_dir, float wind_speed, float rain, float snow,
                         const WeatherAtmosphereOpts& ex, std::string& error) {
    auto& r = s.owner;
    if (!dispatch_set_weather(r, precip, humidity, cloud, wind_dir, wind_speed, rain, snow, ex, error))
        return false;
    const uint64_t gen = s.generation.load(std::memory_order_acquire);
    for (auto& ov : r.weather_tweaks) {
        if (ov.script == &s && ov.generation == gen) {
            ov.precip = precip; ov.humidity = humidity; ov.cloud = cloud;
            ov.wind_dir = wind_dir; ov.wind_speed = wind_speed; ov.rain = rain; ov.snow = snow;
            ov.ex = ex;
            return true;
        }
    }
    r.weather_tweaks.push_back({&s, gen, precip, humidity, cloud, wind_dir, wind_speed, rain, snow, ex});
    return true;
}

bool apply_weather_tweak(Script& s, float precip, float humidity, float cloud,
                         float wind_dir, float wind_speed, float rain, float snow,
                         std::string& error) {
    return apply_weather_tweak(s, precip, humidity, cloud, wind_dir, wind_speed, rain, snow, WeatherAtmosphereOpts{}, error);
}

bool clear_weather_tweak(Script& s, std::string& error) {
    auto& r = s.owner;
    if (!r.requirements.queue_reset_weather) {
        error = "server weather command unavailable";
        return false;
    }
    auto& ovs = r.weather_tweaks;
    const auto prev = ovs.size();
    ovs.erase(std::remove_if(ovs.begin(), ovs.end(),
        [&](const auto& ov) { return ov.script == &s; }), ovs.end());
    if (ovs.size() != prev) return reconcile_weather(r, error);
    return r.requirements.queue_reset_weather(r.requirements.user, error);
}

void cleanup_weather_tweaks(Script& s) {
    auto& ovs = s.owner.weather_tweaks;
    const auto prev = ovs.size();
    ovs.erase(std::remove_if(ovs.begin(), ovs.end(),
        [&](const auto& ov) { return ov.script == &s; }), ovs.end());
    if (ovs.size() != prev) {
        std::string ignored;
        (void)reconcile_weather(s.owner, ignored);
    }
}

static bool reconcile_dof(Runtime& r, std::string& error) {
    if (!r.requirements.set_camera_dof) {
        error = "camera DOF control unavailable";
        return false;
    }
    for (auto it = r.dof_tweaks.rbegin(); it != r.dof_tweaks.rend(); ++it) {
        if (is_active_script_override(it->script)) {
            return r.requirements.set_camera_dof(
                r.requirements.user, true, it->enabled,
                it->focus_dist, it->focal_len, it->aperture, it->bokeh_size, error);
        }
    }
    return r.requirements.set_camera_dof(r.requirements.user, false, false, 5.0f, 35.0f, 2.8f, 4.0f, error);
}

bool apply_dof_tweak(Script& s, bool active, bool enabled, float focus_dist,
                     float focal_len, float aperture, float bokeh_size,
                     std::string& error) {
    auto& r = s.owner;
    if (!r.requirements.set_camera_dof) {
        error = "camera DOF control unavailable";
        return false;
    }
    if (!active) {
        auto& ovs = r.dof_tweaks;
        const auto prev = ovs.size();
        ovs.erase(std::remove_if(ovs.begin(), ovs.end(),
            [&](const auto& ov) { return ov.script == &s; }), ovs.end());
        if (ovs.size() != prev) return reconcile_dof(r, error);
        return r.requirements.set_camera_dof(r.requirements.user, false, false, 5.0f, 35.0f, 2.8f, 4.0f, error);
    }
    if (!r.requirements.set_camera_dof(
            r.requirements.user, true, enabled, focus_dist, focal_len, aperture, bokeh_size, error))
        return false;
    const uint64_t gen = s.generation.load(std::memory_order_acquire);
    for (auto& ov : r.dof_tweaks) {
        if (ov.script == &s && ov.generation == gen) {
            ov.enabled = enabled; ov.focus_dist = focus_dist; ov.focal_len = focal_len;
            ov.aperture = aperture; ov.bokeh_size = bokeh_size;
            return true;
        }
    }
    r.dof_tweaks.push_back({&s, gen, enabled, focus_dist, focal_len, aperture, bokeh_size});
    return true;
}

void cleanup_dof_tweaks(Script& s) {
    auto& ovs = s.owner.dof_tweaks;
    const auto prev = ovs.size();
    ovs.erase(std::remove_if(ovs.begin(), ovs.end(),
        [&](const auto& ov) { return ov.script == &s; }), ovs.end());
    if (ovs.size() != prev) {
        std::string ignored;
        (void)reconcile_dof(s.owner, ignored);
    }
}

static bool reconcile_part_vis(Runtime& r, uint32_t part_key, std::string& error) {
    if (!r.requirements.set_part_visibility) {
        error = "appearance part control unavailable";
        return false;
    }
    int8_t mode = -1;
    for (auto it = r.part_vis_tweaks.rbegin(); it != r.part_vis_tweaks.rend(); ++it) {
        if (it->part_key == part_key && is_active_script_override(it->script)) {
            mode = it->mode;
            break;
        }
    }
    return r.requirements.set_part_visibility(r.requirements.user, part_key, mode, error);
}

bool apply_part_vis_tweak(Script& s, uint32_t part_key, int8_t mode, std::string& error) {
    auto& r = s.owner;
    if (!r.requirements.set_part_visibility) {
        error = "appearance part control unavailable";
        return false;
    }
    auto& ovs = r.part_vis_tweaks;
    const uint64_t gen = s.generation.load(std::memory_order_acquire);
    if (mode == -1) {
        const auto prev = ovs.size();
        ovs.erase(std::remove_if(ovs.begin(), ovs.end(),
            [&](const auto& ov) { return ov.script == &s && ov.part_key == part_key; }), ovs.end());
        if (ovs.size() != prev) return reconcile_part_vis(r, part_key, error);
        return r.requirements.set_part_visibility(r.requirements.user, part_key, -1, error);
    }
    if (ovs.size() >= 512) {
        error = "active part visibility override limit (512)";
        return false;
    }
    if (!r.requirements.set_part_visibility(r.requirements.user, part_key, mode, error))
        return false;
    for (auto& ov : ovs) {
        if (ov.script == &s && ov.generation == gen && ov.part_key == part_key) {
            ov.mode = mode;
            return true;
        }
    }
    ovs.push_back({&s, gen, part_key, mode});
    return true;
}

bool clear_part_vis_tweaks(Script& s, std::string& error) {
    auto& r = s.owner;
    if (!r.requirements.clear_part_overrides) {
        error = "appearance part control unavailable";
        return false;
    }
    if (!r.requirements.clear_part_overrides(r.requirements.user, error))
        return false;
    r.part_vis_tweaks.clear();
    for (auto& sp : r.scripts) {
        if (sp) sp->preset_part_keys.clear();
    }
    return true;
}

void cleanup_part_vis_tweaks(Script& s) {
    auto& ovs = s.owner.part_vis_tweaks;
    std::vector<uint32_t> affected;
    for (const auto& ov : ovs) {
        if (ov.script == &s && std::find(affected.begin(), affected.end(), ov.part_key) == affected.end())
            affected.push_back(ov.part_key);
    }
    if (affected.empty()) return;
    ovs.erase(std::remove_if(ovs.begin(), ovs.end(),
        [&](const auto& ov) { return ov.script == &s; }), ovs.end());
    std::string ignored;
    for (const uint32_t k : affected) (void)reconcile_part_vis(s.owner, k, ignored);
}

void Runtime::set_script_paused(Script& s, bool pause) {
    const bool prev = s.paused.exchange(pause, std::memory_order_acq_rel);
    if (prev == pause) return;
    ++s.ability_epoch;
    for (auto& slot : s.rules) {
        if (slot.rule) slot.rule->host_paused.store(pause, std::memory_order_release);
    }
    std::string ignored;
    if (pause) {
        policies->suspend(&s);
        if (clock_owner == &s && !clock_paused) {
            clock_paused_factor = clock_factor;
            clock_paused = true;
            clock_factor = 1.0;
            if (requirements.clock_rate) (void)requirements.clock_rate(requirements.user, 1.0, ignored);
        }
        if (!s.vfx_handles.empty() && requirements.vfx_stop_handles) {
            std::vector<uint64_t> ids(s.vfx_handles.begin(), s.vfx_handles.end());
            requirements.vfx_stop_handles(requirements.user, ids, 0.0f);
        }
        s.vfx_handles.clear();
        cleanup_audio(s);
        cleanup_script_photo(s);
        {
            std::lock_guard<std::mutex> lock(ui_mutex);
            ui_draws.erase(std::remove_if(ui_draws.begin(), ui_draws.end(),
                [&](const auto& d) { return d.script == &s; }), ui_draws.end());
            ui_draws_published.erase(std::remove_if(ui_draws_published.begin(), ui_draws_published.end(),
                [&](const auto& d) { return d.script == &s; }), ui_draws_published.end());
            s.draw_count = 0;
        }
    } else {
        policies->resume(&s);
        if (clock_owner == &s && clock_paused) {
            clock_factor = clock_paused_factor;
            clock_paused = false;
            clock_rebased = std::chrono::steady_clock::now();
            if (requirements.clock_rate) (void)requirements.clock_rate(requirements.user, clock_factor, ignored);
        }
    }

    recompute_game_hooks(*this);

    {
        std::set<std::string> affected_keys;
        for (const auto& ov : gameplay_tweaks) {
            if (ov.script == &s) affected_keys.insert(ov.key);
        }
        reconcile_gameplay_keys_logged(*this, affected_keys, pause ? "pause" : "resume");
        if (pause) {
            cleanup_script_blood_and_physics_runtime(s, affected_keys, true, "pause");
        }
    }
    {
        std::vector<uint32_t> affected_stats;
        for (const auto& ov : stat_bonus_tweaks) {
            if (ov.script == &s && std::find(affected_stats.begin(), affected_stats.end(), ov.stat_id) == affected_stats.end())
                affected_stats.push_back(ov.stat_id);
        }
        for (const uint32_t sid : affected_stats) (void)reconcile_stat_bonus(*this, sid, ignored);
    }
    {
        std::set<uint16_t> rows;
        for (const auto& ov : item_tweaks) if (ov.script == &s) rows.insert(ov.row);
        for (const auto row : rows) (void)reconcile_item_row(*this, row, ignored);
    }
    {
        std::set<uint16_t> rows;
        for (const auto& ov : store_tweaks) if (ov.script == &s) rows.insert(ov.row);
        for (const auto row : rows) (void)reconcile_store_row(*this, row, ignored);
    }
    {
        std::set<uint16_t> rows;
        for (const auto& ov : buff_tweaks) if (ov.script == &s) rows.insert(ov.row);
        for (const auto row : rows) (void)reconcile_buff_row(*this, row, ignored);
    }
    {
        std::set<uint16_t> rows;
        for (const auto& ov : craft_tool_tweaks) if (ov.script == &s) rows.insert(ov.row);
        for (const auto row : rows) (void)reconcile_craft_tool_row(*this, row, ignored);
    }
    {
        std::set<uint16_t> rows;
        for (const auto& ov : recipe_tweaks) if (ov.script == &s) rows.insert(ov.row);
        for (const auto row : rows) (void)reconcile_recipe_row(*this, row, ignored);
    }
    {
        std::set<uint16_t> ords;
        for (const auto& ov : sublevel_cap_tweaks) if (ov.script == &s) ords.insert(ov.ordinal);
        for (const auto ord : ords) (void)reconcile_sublevel_cap(*this, ord, ignored);
    }
    {
        std::set<uint16_t> rows;
        for (const auto& ov : char_scale_tweaks) if (ov.script == &s) rows.insert(ov.row);
        for (const auto row : rows) (void)reconcile_char_scale(*this, row, ignored);
    }
    if (std::any_of(minigame_ban_days_tweaks.begin(), minigame_ban_days_tweaks.end(),
                    [&](const auto& ov) { return ov.script == &s; })) {
        (void)reconcile_ban_days(*this, ignored);
    }
    if (std::any_of(weather_tweaks.begin(), weather_tweaks.end(),
                    [&](const auto& ov) { return ov.script == &s; })) {
        (void)reconcile_weather(*this, ignored);
    }
    if (std::any_of(dof_tweaks.begin(), dof_tweaks.end(),
                    [&](const auto& ov) { return ov.script == &s; })) {
        (void)reconcile_dof(*this, ignored);
    }
    {
        std::vector<uint32_t> part_keys;
        for (const auto& ov : part_vis_tweaks) {
            if (ov.script == &s && std::find(part_keys.begin(), part_keys.end(), ov.part_key) == part_keys.end())
                part_keys.push_back(ov.part_key);
        }
        for (const uint32_t pk : part_keys) (void)reconcile_part_vis(*this, pk, ignored);
    }
    if (!s.hud_element_overrides.empty()) {
        for (const auto& [elem, vis] : s.hud_element_overrides) {
            (void)vis;
            (void)reconcile_hud_element_visibility(*this, elem, ignored);
        }
    }
    if (!s.hud_class_overrides.empty()) {
        void* u = requirements.user;
        if (pause && !s.hud_classes_suspended) {
            for (auto it = s.hud_class_overrides.rbegin(); it != s.hud_class_overrides.rend(); ++it) {
                if (it->added) {
                    if (requirements.hud_remove_class)
                        (void)requirements.hud_remove_class(u, it->element.c_str(), it->class_name.c_str(), ignored);
                } else {
                    if (requirements.hud_add_class)
                        (void)requirements.hud_add_class(u, it->element.c_str(), it->class_name.c_str(), ignored);
                }
            }
            s.hud_classes_suspended = true;
        } else if (!pause && s.hud_classes_suspended) {
            for (const auto& op : s.hud_class_overrides) {
                if (op.added) {
                    if (requirements.hud_add_class)
                        (void)requirements.hud_add_class(u, op.element.c_str(), op.class_name.c_str(), ignored);
                } else {
                    if (requirements.hud_remove_class)
                        (void)requirements.hud_remove_class(u, op.element.c_str(), op.class_name.c_str(), ignored);
                }
            }
            s.hud_classes_suspended = false;
        }
    }
    (void)sync_input_capture(*this, ignored);
    if (!s.pacified_actor_keys.empty() && requirements.set_actor_pacified) {
        for (const uint32_t k : s.pacified_actor_keys) {
            if (pause) {
                bool still_claimed = false;
                for (const auto& other : scripts) {
                    if (other && other.get() != &s && !other->stopping &&
                        !other->paused.load(std::memory_order_relaxed) &&
                        other->pacified_actor_keys.count(k) != 0u) {
                        still_claimed = true;
                        break;
                    }
                }
                if (!still_claimed) {
                    (void)requirements.set_actor_pacified(requirements.user, k, false, ignored);
                }
            } else {
                (void)requirements.set_actor_pacified(requirements.user, k, true, ignored);
            }
        }
    }

    if (!pause && world_ready.load(std::memory_order_acquire) && s.state == "on") {
        if (!s.tweaks_json_attempted) {
            apply_autoload_tweaks(s);
        }
        PendingWorldReady pending_wr{};
        bool has_pending_wr = false;
        {
            std::lock_guard<std::mutex> lock(g_lifecycle_mutex);
            auto it = g_lifecycle_states.find(this);
            if (it != g_lifecycle_states.end()) {
                auto sit = it->second.paused_world_ready.find(&s);
                if (sit != it->second.paused_world_ready.end()) {
                    pending_wr = sit->second;
                    it->second.paused_world_ready.erase(sit);
                    has_pending_wr = true;
                }
            }
        }
        if (has_pending_wr && pending_wr.generation == s.generation.load(std::memory_order_acquire)) {
            emit(s, pending_wr.event);
        }
    }
    if (s.state == "on") {
        report_script_feature(s, !pause, pause ? "paused" : "");
    }
}

void revert_tweaks_preview(Runtime& r) {
    if (!r.preview_script) return;
    auto prev = std::move(r.preview_script);
    cleanup_gameplay_tweaks(*prev);
    cleanup_game_hooks(*prev);
    cleanup_item_tweaks(*prev);
    cleanup_store_tweaks(*prev);
    cleanup_buff_tweaks(*prev);
    cleanup_craft_tool_tweaks(*prev);
    cleanup_recipe_tweaks(*prev);
    cleanup_sublevel_cap_tweaks(*prev);
    cleanup_char_scale_tweaks(*prev);
    cleanup_minigame_ban_days_tweaks(*prev);
    cleanup_script_hud_overrides(*prev);
}

bool apply_tweaks_preview(Runtime& r, std::string_view json_text, std::size_t& applied_out, std::string& error) {
    applied_out = 0;
    if (!r.limits.server_commands) {
        error = "Live Preview requires Gameplay Changes ([Lua] ServerCommands=1). Enable it via 1-click consent in Overlay or Settings.";
        return false;
    }
    JsonDom root;
    if (!parse_tweaks_json(json_text, root, error)) return false;
    revert_tweaks_preview(r);
    Manifest mf;
    mf.name = "Studio Live Preview";
    mf.version = "1";
    mf.lua_api = 9;
    mf.changes = true;
    auto prev = std::make_unique<Script>(r);
    prev->folder = "__studio_preview__";
    prev->manifest = std::move(mf);
    prev->set_state("on");
    prev->changes_allowed = true;
    prev->generation = 1;
    r.preview_script = std::move(prev);
    apply_validated_tweaks(*r.preview_script, root, applied_out);
    return true;
}

void poll_env_events(Runtime& r, uint64_t frame_num) {
    bool want_zone = false, want_weather = false, want_wave21 = false, want_weapon_draw = false, want_character = false;
    for (const auto& s : r.scripts) {
        if (!s || s->state != "on" || s->paused.load(std::memory_order_relaxed)) continue;
        for (const auto& cb : s->callbacks) {
            if (!cb.active) continue;
            if (cb.event == BSX_EVENT_ZONE_CHANGED) want_zone = true;
            if (cb.event == BSX_EVENT_WEATHER_CHANGED) want_weather = true;
            if ((cb.event >= BSX_EVENT_WAVE21_FIRST && cb.event <= BSX_EVENT_WAVE21_LAST) ||
                (cb.event >= BSX_EVENT_API8_FIRST && cb.event <= BSX_EVENT_API8_LAST)) want_wave21 = true;
            if (cb.event == BSX_EVENT_WEAPON_DRAW) want_weapon_draw = true;
            if (cb.event == BSX_EVENT_CHARACTER_CHANGED) want_character = true;
        }
    }
    if ((want_wave21 || r.limits.dev_mode) && r.requirements.drain_wave21_events) {
        Wave21EventRecord recs[64]{};
        std::size_t got = 0;
        r.requirements.drain_wave21_events(r.requirements.user, recs, 64, got);
        const auto copy_text = [](std::array<char, 64>& dst, const char (&src)[64]) {
            std::size_t n = 0;
            while (n + 1 < dst.size() && src[n]) { dst[n] = src[n]; ++n; }
            dst[n] = 0;
        };
        for (std::size_t i = 0; i < got; ++i) {
            const auto& rec = recs[i];
            const auto kind_idx = static_cast<uint32_t>(rec.kind);
            if (kind_idx < 1 || kind_idx > 19) continue;
            Event ev{};
            ev.type = (kind_idx <= 10u)
                ? (BSX_EVENT_WAVE21_FIRST + (kind_idx - 1u))
                : (BSX_EVENT_API8_FIRST + (kind_idx - 11u));
            switch (rec.kind) {
            case Wave21EventKind::FishingResult:
                ev.actor_key = rec.u32_a;
                ev.other_key = rec.u32_b;
                ev.cur_bool0 = rec.b0 != 0;
                break;
            case Wave21EventKind::LootPickup:
                copy_text(ev.tag_text, rec.text0);
                ev.actor_key = rec.u32_a;
                ev.other_key = rec.u32_b;
                ev.skill_key = rec.u32_c;
                ev.request_result = rec.i32_a;
                break;
            case Wave21EventKind::SkillLearned:
                ev.skill_key = rec.u32_a;
                ev.count = rec.i32_a;
                ev.stage = rec.b0;
                ev.request_result = rec.i32_b;
                break;
            case Wave21EventKind::SkillReset:
                ev.stage = rec.b0;
                ev.request_result = rec.i32_a;
                break;
            case Wave21EventKind::PetSummoned:
                copy_text(ev.tag_text, rec.text0);
                ev.key = rec.u64_a;
                ev.actor_key = rec.u32_a;
                ev.request_result = rec.i32_a;
                break;
            case Wave21EventKind::QuestDialogue:
                ev.actor_key = rec.u32_a;
                ev.signed_a = rec.i32_a;
                ev.signed_b = rec.i32_b;
                ev.cur_bool0 = rec.b0 != 0;
                break;
            case Wave21EventKind::JournalUnlocked:
                ev.count = rec.u32_a;
                ev.key = rec.u32_b;
                ev.stage = rec.b0;
                ev.argument = static_cast<uint32_t>(rec.i32_a);
                ev.cur_bool0 = rec.b1 != 0;
                break;
            case Wave21EventKind::MinigameRecord:
                ev.key = rec.u32_a;
                ev.precipitation = rec.f32_a;
                ev.cur_bool0 = rec.b0 != 0;
                break;
            case Wave21EventKind::BossRushEvent:
                copy_text(ev.tag_text, rec.text0);
                copy_text(ev.sub_text, rec.text1);
                ev.argument = rec.u32_a;
                ev.cause = rec.u32_b;
                break;
            case Wave21EventKind::CombatDamage:
                ev.actor_key = rec.u32_a;
                ev.other_key = rec.u32_b;
                ev.argument = rec.u32_c;
                ev.request_result = rec.i32_a;
                ev.count = static_cast<int64_t>(rec.u64_a);
                ev.stage = rec.b1;
                break;
            case Wave21EventKind::AttackHit:
                ev.actor_key = rec.u32_a;
                ev.other_key = rec.u32_b;
                ev.argument = rec.u32_c;
                ev.request_result = rec.i32_a;
                ev.count = static_cast<int64_t>(rec.u64_a);
                ev.stage = rec.b1;
                break;
            case Wave21EventKind::Kill:
                ev.actor_key = rec.u32_a;
                ev.other_key = rec.u32_b;
                ev.argument = rec.u32_c;
                ev.count = static_cast<int64_t>(rec.u64_a);
                break;
            case Wave21EventKind::JustAction:
                ev.cur_bool0 = rec.b0 != 0;
                ev.cur_bool1 = rec.b1 != 0;
                ev.precipitation = rec.f32_a;
                break;
            case Wave21EventKind::GroggyChanged:
                ev.actor_key = rec.u32_a;
                ev.argument = rec.u32_b;
                ev.signed_a = rec.i32_a;
                ev.signed_b = rec.i32_b;
                ev.cur_bool0 = rec.b0 != 0;
                ev.cur_bool1 = rec.b1 != 0;
                break;
            case Wave21EventKind::BuffApplied:
            case Wave21EventKind::BuffRemoved:
                ev.actor_key = rec.u32_a;
                ev.argument = rec.u32_b;
                ev.skill_key = rec.u32_c;
                ev.signed_a = rec.i32_a;
                ev.signed_b = rec.i32_b;
                ev.key = rec.u64_a;
                ev.cur_bool0 = rec.b0 != 0;
                break;
            case Wave21EventKind::InteractionRequest:
                ev.actor_key = rec.u32_a;
                ev.other_key = rec.u32_b;
                ev.skill_key = rec.u32_c;
                ev.stage = rec.b0;
                ev.key = rec.u64_a;
                break;
            case Wave21EventKind::InteractionReceived:
                ev.actor_key = rec.u32_a;
                ev.other_key = rec.u32_b;
                ev.skill_key = rec.u32_c;
                ev.stage = rec.b0;
                ev.request_result = rec.i32_a;
                ev.key = rec.u64_a;
                break;
            case Wave21EventKind::InteractionResult:
                copy_text(ev.tag_text, rec.text0);
                ev.actor_key = rec.u32_a;
                ev.other_key = rec.u32_b;
                ev.skill_key = rec.u32_c;
                ev.cur_bool0 = rec.b0 != 0;
                ev.request_result = rec.i32_a;
                ev.cause = static_cast<uint32_t>(rec.i32_b);
                ev.key = rec.u64_a;
                break;
            }
            r.record_event_spy(ev);
            for (auto& s : r.scripts) r.emit(*s, ev);
        }
    }
    want_zone = want_zone || r.limits.dev_mode;
    want_weather = want_weather || r.limits.dev_mode;
    want_weapon_draw = want_weapon_draw || r.limits.dev_mode;
    const bool track_character = want_character || r.limits.dev_mode;
    if (!track_character) {
        r.reset_focused_character_baseline();
    } else if (r.limits.snapshot_provider && r.requirements.snapshot_focused_player &&
               (!r.requirements.install_snapshot || r.snapshot_hook_ready) &&
               (!r.requirements.exact_build || r.requirements.exact_build(r.requirements.user) != 0)) {
        FocusedPlayerSnapshot fp{};
        std::string fp_err;
        if (!r.requirements.snapshot_focused_player(r.requirements.user, fp, fp_err) ||
            !fp.key || fp.key == UINT32_MAX || (fp.kind != 1 && fp.kind != 2) ||
            !std::isfinite(fp.position[0]) || !std::isfinite(fp.position[1]) || !std::isfinite(fp.position[2])) {
            // Temporary loss of visibility cancels any unconfirmed candidate without losing the baseline.
            std::lock_guard<std::mutex> lock(r.focused_char_mutex);
            r.focused_char.candidate = {};
            r.focused_char.candidate_confirm_count = 0;
        } else {
            bool emit_change = false;
            Runtime::FocusedIdentity prev_id{};
            Runtime::FocusedIdentity cur_id{};
            bool follows_load = false;
            uint64_t confirmed_seq = fp.sequence;
            {
                std::lock_guard<std::mutex> lock(r.focused_char_mutex);
                auto& fc = r.focused_char;
                const bool fresh_obs = (fp.sequence != 0) &&
                    (!fc.has_seen_obs ||
                     (fp.sequence != fc.last_seen_seq && frame_num != fc.last_seen_frame));
                if (fresh_obs) {
                    fc.has_seen_obs = true;
                    fc.last_seen_seq = fp.sequence;
                    fc.last_seen_frame = frame_num;
                    cur_id.valid = true;
                    cur_id.key = fp.key;
                    cur_id.character_row = fp.character_row;
                    if (fp.has_character_name) cur_id.character_name = fp.character_name;
                    if (fp.has_display_name) cur_id.display_name = fp.display_name;
                    cur_id.kind = fp.kind;
                    cur_id.split = fp.split;
                    if (fc.reset_baseline_on_next_stable || !fc.baseline.valid) {
                        if (fc.candidate.valid &&
                            fc.candidate.character_row == cur_id.character_row &&
                            fc.candidate.key == cur_id.key) {
                            ++fc.candidate_confirm_count;
                            fc.candidate = cur_id;
                        } else {
                            fc.candidate = cur_id;
                            fc.candidate_confirm_count = 1;
                        }
                        if (fc.candidate_confirm_count >= 2) {
                            fc.baseline = cur_id;
                            fc.reset_baseline_on_next_stable = false;
                            fc.pending_non_save_load = false;
                            fc.candidate = {};
                            fc.candidate_confirm_count = 0;
                        }
                    } else if (cur_id.character_row == fc.baseline.character_row) {
                        // Same character identity (including respawn/actor replacement): update baseline silently.
                        fc.baseline = cur_id;
                        fc.pending_non_save_load = false;
                        fc.candidate = {};
                        fc.candidate_confirm_count = 0;
                    } else {
                        if (fc.candidate.valid && fc.candidate.character_row == cur_id.character_row) {
                            ++fc.candidate_confirm_count;
                            fc.candidate = cur_id;
                        } else {
                            fc.candidate = cur_id;
                            fc.candidate_confirm_count = 1;
                        }
                        if (fc.candidate_confirm_count >= 2) {
                            prev_id = fc.baseline;
                            follows_load = fc.pending_non_save_load;
                            fc.baseline = cur_id;
                            fc.pending_non_save_load = false;
                            fc.candidate = {};
                            fc.candidate_confirm_count = 0;
                            emit_change = true;
                        }
                    }
                }
            }
            if (emit_change && r.world_ready.load(std::memory_order_acquire)) {
                const auto copy_str = [](std::array<char, 64>& dst, const std::string& src) {
                    const std::size_t n = (std::min)(src.size(), dst.size() - 1);
                    if (n) std::memcpy(dst.data(), src.data(), n);
                    dst[n] = '\0';
                };
                Event ev{};
                ev.type = BSX_EVENT_CHARACTER_CHANGED;
                ev.actor_key = cur_id.key;
                ev.other_key = prev_id.key;
                ev.tag = cur_id.character_row;
                ev.row = prev_id.character_row;
                ev.stage = cur_id.kind;
                ev.previous_stage = prev_id.kind;
                ev.cur_bool0 = cur_id.split;
                ev.prev_bool0 = prev_id.split;
                ev.cur_bool1 = follows_load;
                ev.combat_sequence = confirmed_seq;
                ev.generation = r.world_generation.load(std::memory_order_acquire);
                copy_str(ev.tag_text, cur_id.character_name);
                copy_str(ev.sub_text, prev_id.character_name);
                copy_str(ev.cur_display_text, cur_id.display_name);
                copy_str(ev.prev_display_text, prev_id.display_name);
                r.record_event_spy(ev);
                for (auto& s : r.scripts) {
                    if (!r.world_ready.load(std::memory_order_acquire)) break;
                    r.emit(*s, ev);
                }
            }
        }
    }
    if (!want_zone && !want_weather && !want_weapon_draw) return;

    WorldSnapshot snap;
    bool has_snap = false;
    if (r.requirements.snapshot_world &&
        (want_zone || want_weather || !r.requirements.read_player_state)) {
        std::string err;
        has_snap = r.requirements.snapshot_world(r.requirements.user, 1, snap, err);
    }
    if (has_snap && want_zone && (snap.has_in_safe_zone || snap.has_in_town)) {
        const bool cur_safe = snap.has_in_safe_zone && snap.in_safe_zone;
        const bool cur_town = snap.has_in_town && snap.in_town;
        if (!r.has_zone_obs) {
            r.has_zone_obs = true;
            r.last_in_safe_zone = cur_safe;
            r.last_in_town = cur_town;
        } else if (cur_safe != r.last_in_safe_zone || cur_town != r.last_in_town) {
            Event ev{};
            ev.type = BSX_EVENT_ZONE_CHANGED;
            ev.cur_bool0 = cur_safe;
            ev.cur_bool1 = cur_town;
            ev.prev_bool0 = r.last_in_safe_zone;
            ev.prev_bool1 = r.last_in_town;
            r.last_in_safe_zone = cur_safe;
            r.last_in_town = cur_town;
            r.record_event_spy(ev);
            for (auto& s : r.scripts) r.emit(*s, ev);
        }
    }
    if (has_snap && want_weather && snap.has_weather_mask) {
        const uint32_t cur_mask = snap.weather_mask;
        if (!r.has_weather_obs) {
            r.has_weather_obs = true;
            r.last_weather_mask = cur_mask;
        } else if (cur_mask != r.last_weather_mask) {
            Event ev{};
            ev.type = BSX_EVENT_WEATHER_CHANGED;
            ev.argument = cur_mask;
            ev.prev_mask = r.last_weather_mask;
            ev.precipitation = snap.weather_precipitation;
            r.last_weather_mask = cur_mask;
            r.record_event_spy(ev);
            for (auto& s : r.scripts) r.emit(*s, ev);
        }
    }
    if (want_weapon_draw) {
        bool got_weapon_out = false;
        bool cur_drawn = false;
        if (has_snap && snap.has_weapon_out) {
            got_weapon_out = true;
            cur_drawn = snap.weapon_out;
        } else if (r.requirements.read_player_state) {
            PlayerStateSnapshot ps{};
            std::string ps_err;
            if (r.requirements.read_player_state(r.requirements.user, ps, ps_err) && ps.has_weapon_out) {
                got_weapon_out = true;
                cur_drawn = ps.weapon_out;
            }
        }
        if (got_weapon_out) {
            bool emit_edge = false;
            bool prev_drawn = false;
            {
                std::lock_guard<std::mutex> lock(g_weapon_draw_mutex);
                auto& ws = g_weapon_draw_states[&r];
                if (!ws.has_obs) {
                    ws.has_obs = true;
                    ws.last_drawn = cur_drawn;
                } else if (cur_drawn != ws.last_drawn) {
                    prev_drawn = ws.last_drawn;
                    ws.last_drawn = cur_drawn;
                    emit_edge = true;
                }
            }
            if (emit_edge) {
                Event ev{};
                ev.type = BSX_EVENT_WEAPON_DRAW;
                ev.cur_bool0 = cur_drawn;
                ev.prev_bool0 = prev_drawn;
                r.record_event_spy(ev);
                for (auto& s : r.scripts) r.emit(*s, ev);
            }
        }
    }
}

Host::Host(const bsx_interface& a, std::filesystem::path p, Requirements r, Limits l)
    : impl_(std::make_unique<Impl>(a, std::move(p), r, l)) {}
Host::~Host() = default;
bsx_lua_console_service_v1* Host::console_service() { return &impl_->console_api; }
bsx_script_status_service_v1* Host::script_status_service() { return &impl_->script_status_api; }
bsx_lua_ui_service_v1* Host::ui_service() { return &impl_->ui_api; }
bsx_lua_ui_service_v2* Host::ui_v2_service() { return &impl_->ui_v2_api; }
bsx_lua_ui_service_v3* Host::ui_v3_service() { return &impl_->ui_v3_api; }
bsx_lua_ui_service_v4* Host::ui_v4_service() { return &impl_->ui_v4_api; }
bsx_lua_ui_service_v5* Host::ui_v5_service() { return &impl_->ui_v5_api; }
bsx_lua_toast_service_v1* Host::toast_service() { return &impl_->toast_api; }
bsx_lua_draw_service_v1* Host::draw_service() { return &impl_->draw_api; }
bsx_lua_draw_service_v2* Host::draw_v2_service() { return &impl_->draw_v2_api; }
bsx_lua_draw_service_v3* Host::draw_v3_service() { return &impl_->draw_v3_api; }
bsx_lua_draw_service_v4* Host::draw_v4_service() { return &impl_->draw_v4_api; }
bsx_lua_textures_service_v1* Host::textures_service() { return &impl_->textures_api; }
bsx_lua_approval_service_v1* Host::approval_service() { return &impl_->approval_api; }
bsx_lua_approval_service_v2* Host::approval_v2_service() { return &impl_->approval_v2_api; }
bsx_lua_conflicts_service_v1* Host::conflicts_service() { return &impl_->conflicts_api; }
bsx_lua_bus_service_v1* Host::bus_service() { return &impl_->bus_api; }
bsx_lua_settings_service_v1* Host::settings_service() { return &impl_->settings_api; }
bsx_world_service_v1* Host::world_service() { return &impl_->world_api; }
bool Host::start() { return impl_->start(); }
std::string Host::summary() const {
    std::lock_guard<std::mutex> lock(impl_->status_mutex);
    return impl_->reported ? impl_->published_status : "pending: first FRAME";
}
std::vector<Status> Host::status() const {
    std::vector<Status> out;
    for (const auto& s : impl_->scripts) out.push_back({s->folder, s->manifest.name, s->display_state(),
        s->peak, s->last_ms, s->error_count, s->last_error});
    return out;
}
} // namespace bsx::lua
