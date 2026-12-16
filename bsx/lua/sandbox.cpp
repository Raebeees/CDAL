// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "host_internal.hpp"
#include "hotkey.hpp"
#include "abilities_embedded.hpp"
#include <chrono>
#include "json_module.hpp"
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

namespace bsx::lua {
namespace {
Script& self(lua_State* L) {
    void* ud = nullptr;
    lua_getallocf(L, &ud);
    return *static_cast<Script*>(ud);
}
// Only the embedded ability helpers receive this closure. Epochs invalidate
// an in-flight cast even when no Lua callback ran during a pause or world change.
int ability_session(lua_State* L) {
    auto& s = self(L);
    if (s.stopping || s.paused || !s.owner.world_ready || std::this_thread::get_id() != s.owner.game_thread)
        return 0;
    lua_pushnumber(L, static_cast<double>(s.owner.world_epoch.load()));
    lua_pushnumber(L, static_cast<double>(s.ability_epoch.load()));
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    lua_pushnumber(L, std::chrono::duration<double>(now).count());
    return 3;
}
const char* text(lua_State* L, int at, std::size_t& len, std::size_t cap = string_limit) {
    luaL_checktype(L, at, LUA_TSTRING);
    const char* s = lua_tolstring(L, at, &len);
    if (len > cap) luaL_error(L, "string size limit");
    return s;
}
double integer(lua_State* L, int at, double fallback, double lo, double hi) {
    if (lua_isnoneornil(L, at)) return fallback;
    const double v = luaL_checknumber(L, at);
    if (!std::isfinite(v) || v != std::floor(v) || v < lo || v > hi) luaL_error(L, "integer size limit");
    return v;
}
enum Guard { linear, rep, byte, character, find, concat, insert, remove, unpack, tonumber_, time_, format, sort,
             match, gmatch, gsub };
// Lua patterns backtrack: a pattern with q repeated items can take about n^(q+1) steps on an n-byte
// subject, all inside one C call the time limit can't interrupt. The safe tier allows a pattern only
// when that bound stays under pattern_budget, so one call takes milliseconds at most.
constexpr double pattern_budget = 4097.0 * 4097.0; // one repeat on a whole 4 KiB subject
constexpr std::size_t pattern_limit = 256, subject_limit = 4096;
// How many items in a Lua pattern repeat (*, +, - or ?), counting back-references %0-%9 as one too.
// Escapes, sets, %b and %f count as one item.
int repeats(const char* p, const char* end) {
    int q = 0;
    const auto skip_set = [&] {
        ++p; // '['
        if (p < end && *p == '^') ++p;
        if (p < end) {
            if (*p == '%' && p + 1 < end) p += 2; // escaped char before ']' check
            else ++p; // a leading ']' is literal
        }
        while (p < end && *p != ']') {
            if (*p == '%' && p + 1 < end) p += 2;
            else ++p;
        }
        if (p < end) ++p;
    };
    if (p < end && *p == '^') ++p;                                            // anchor
    while (p < end) {
        if (*p == '%') {
            if (p + 1 < end && p[1] == 'b') { p = (p + 3 < end) ? p + 4 : end; continue; } // %bxy
            if (p + 1 < end && p[1] == 'f') {                                   // %f[set]
                p += 2;
                if (p < end && *p == '[') skip_set();
                continue;
            }
            if (p + 1 < end && p[1] >= '0' && p[1] <= '9') ++q;               // a back-reference scans like a repeat
            p = (p + 1 < end) ? p + 2 : end;
        } else if (*p == '[') {
            skip_set();
        } else if (*p == '(' || *p == ')') { ++p; continue; }                 // captures don't repeat
        else ++p;
        if (p < end && *p != '\0' && std::strchr("*+-?", *p)) { ++q; ++p; }
    }
    return q;
}
void check_pattern(lua_State* L, std::size_t subject, const char* pattern, std::size_t length) {
    const double cost = std::pow(double(subject) + 1, repeats(pattern, pattern + length) + 1);
    if (cost > pattern_budget)
        luaL_error(L, "pattern too slow for this subject: use fewer repeated items (*, +, -, ?) or a shorter string");
}
// A format directive the safe tier accepts: flags, width and precision of at most two digits,
// and one of these conversions. Returns the directive's length, or 0.
std::size_t directive(const char* p, const char* end, char& conversion) {
    const char* q = p + 1;
    while (q < end && *q != '\0' && std::strchr("-+ #0", *q)) ++q;
    for (int digits = 0; q < end && *q >= '0' && *q <= '9'; ++q) if (++digits > 2) return 0;
    if (q < end && *q == '.') {
        ++q;
        for (int digits = 0; q < end && *q >= '0' && *q <= '9'; ++q) if (++digits > 2) return 0;
    }
    if (q >= end || *q == '\0' || !std::strchr("diouxXcsqfFeEgGaA%", *q)) return 0;
    conversion = *q;
    return static_cast<std::size_t>(q - p + 1);
}
int bounded(lua_State* L) {
    const auto guard = static_cast<Guard>(lua_tointeger(L, lua_upvalueindex(2)));
    const auto argc = lua_gettop(L);
    std::size_t n = 0;
    switch (guard) {
    case linear:
        text(L, 1, n);
        if (argc >= 2) integer(L, 2, 1, -1e8, 1e8);
        if (argc >= 3) integer(L, 3, -1, -1e8, 1e8);
        break;
    case rep: {
        text(L, 1, n);
        const auto count = static_cast<std::size_t>(integer(L, 2, 0, 0, string_limit));
        std::size_t separator = 0;
        if (!lua_isnoneornil(L, 3)) text(L, 3, separator);
        if ((count && n > string_limit / count) || (count > 1 && separator > (string_limit - n * count) / (count - 1)))
            return luaL_error(L, "string.rep size limit");
        break;
    }
    case byte: {
        text(L, 1, n);
        const auto first = integer(L, 2, 1, -1e8, 1e8);
        const auto last = integer(L, 3, first, -1e8, 1e8);
        const auto a = first < 0 ? double(n) + first + 1 : first;
        const auto b = last < 0 ? double(n) + last + 1 : last;
        if (b - a >= 1024) return luaL_error(L, "string.byte result limit");
        break;
    }
    case character:
        if (argc > 1024) return luaL_error(L, "string.char size limit");
        for (int i = 1; i <= argc; ++i) integer(L, i, 0, 0, 255);
        break;
    case find: case match: case gmatch: {
        text(L, 1, n, subject_limit);
        std::size_t length = 0;
        const char* pattern = text(L, 2, length, guard == find ? subject_limit : pattern_limit);
        if (guard != gmatch) integer(L, 3, 1, -1e8, 1e8);
        if (guard != find || !lua_toboolean(L, 4)) {
            if (length > pattern_limit) return luaL_error(L, "pattern size limit");
            check_pattern(L, n, pattern, length);
        }
        break;
    }
    case gsub: {
        text(L, 1, n, subject_limit);
        std::size_t length = 0;
        const char* pattern = text(L, 2, length, pattern_limit);
        check_pattern(L, n, pattern, length);
        const int kind = lua_type(L, 3);
        if (kind == LUA_TSTRING) {
            text(L, 3, length, subject_limit);
        } else if (kind != LUA_TNUMBER && kind != LUA_TTABLE && kind != LUA_TFUNCTION) {
            return luaL_error(L, "string.gsub: replacement must be a string, table or function");
        }
        integer(L, 4, double(n + 1), 0, double(subject_limit + 1));
        break;
    }
    case concat: {
        luaL_checktype(L, 1, LUA_TTABLE);
        const auto length = lua_objlen(L, 1);
        if (length > 4096) return luaL_error(L, "table size limit");
        std::size_t sep = 0;
        if (!lua_isnoneornil(L, 2)) text(L, 2, sep);
        const auto first = static_cast<int>(integer(L, 3, 1, 1, 4096));
        const auto last = static_cast<int>(integer(L, 4, double(length), 0, 4096));
        std::size_t total = 0;
        for (int i = first; i <= last; ++i) {
            lua_rawgeti(L, 1, i);
            if (!lua_isstring(L, -1)) return luaL_error(L, "table.concat expects strings or numbers");
            lua_tolstring(L, -1, &n);
            const auto extra = n + (i == first ? 0 : sep);
            if (extra > string_limit - total) return luaL_error(L, "table.concat size limit");
            total += extra;
            lua_pop(L, 1);
        }
        break;
    }
    case insert: case remove:
        luaL_checktype(L, 1, LUA_TTABLE);
        if (lua_objlen(L, 1) >= 4096) return luaL_error(L, "table size limit");
        if (guard == remove || argc > 2) integer(L, 2, 1, 1, 4096);
        break;
    case unpack: {
        luaL_checktype(L, 1, LUA_TTABLE);
        const auto a = integer(L, 2, 1, 1, 4096);
        const auto b = integer(L, 3, double(lua_objlen(L, 1)), 0, 4096);
        if (b - a >= 1024) return luaL_error(L, "unpack result limit");
        break;
    }
    case tonumber_:
        if (lua_type(L, 1) == LUA_TSTRING) text(L, 1, n);
        break;
    case time_:
        if (argc) return luaL_error(L, "os.time accepts no arguments in the safe tier");
        break;
    case format: {
        // Linear and bounded: every directive is checked, %s/%q take only strings or numbers (no
        // __tostring), and the worst-case output must fit the string limit.
        std::size_t spec_len = 0;
        const char* spec = text(L, 1, spec_len, 4096);
        const char* end = spec + spec_len;
        std::size_t total = spec_len;
        int arg = 2;
        for (const char* p = spec; p < end; ++p) {
            if (*p != '%') continue;
            char conversion = 0;
            const auto length = directive(p, end, conversion);
            if (!length) return luaL_error(L, "string.format: unsupported or too wide directive");
            p += length - 1;
            if (conversion == '%') continue;
            if (arg > argc) return luaL_error(L, "string.format: missing argument #%d", arg);
            if (conversion == 's' || conversion == 'q') {
                const int type = lua_type(L, arg);
                if (type != LUA_TSTRING && type != LUA_TNUMBER)
                    return luaL_error(L, "string.format: %%%c takes a string or a number", conversion);
                lua_tolstring(L, arg, &n);
                if (n > string_limit) return luaL_error(L, "string size limit");
                total += (conversion == 'q' ? 2 * n + 2 : n) + 99;
            } else {
                luaL_checknumber(L, arg);
                total += 128; // a double printed with %f is at most ~310 digits, but precision is capped at 99
                if (conversion == 'f' || conversion == 'F') total += 320;
            }
            if (total > string_limit) return luaL_error(L, "string.format size limit");
            ++arg;
        }
        break;
    }
    case sort: {
        luaL_checktype(L, 1, LUA_TTABLE);
        if (lua_objlen(L, 1) > 4096) return luaL_error(L, "table size limit");
        if (!lua_isnoneornil(L, 2)) luaL_checktype(L, 2, LUA_TFUNCTION);
        break;
    }
    }
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_insert(L, 1);
    lua_call(L, argc, LUA_MULTRET);
    // gsub's output is only known afterwards; the script's memory limit bounds the work before this.
    if (guard == gsub && lua_type(L, 1) == LUA_TSTRING && lua_objlen(L, 1) > string_limit)
        return luaL_error(L, "string.gsub size limit");
    return lua_gettop(L);
}
void guard(lua_State* L, const char* name, Guard kind) {
    lua_getfield(L, -1, name);
    lua_pushinteger(L, kind);
    lua_pushcclosure(L, bounded, 2);
    lua_setfield(L, -2, name);
}
// coroutine.resume/wrap nest the native stack once per level. A script that resumes
// coroutines inside coroutines without end would overflow the game thread's stack before
// the time limit could stop it, so the nesting depth per script is capped.
constexpr unsigned resume_depth_limit = 64;
int counted_resume(lua_State* L) { // upvalue 1: the engine's coroutine.resume
    auto& s = self(L);
    if (s.resume_depth >= resume_depth_limit) {
        lua_pushboolean(L, 0);
        lua_pushliteral(L, "coroutine nesting limit");
        return 2;
    }
    const int argc = lua_gettop(L);
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_insert(L, 1);
    ++s.resume_depth;
    const int status = lua_pcall(L, argc, LUA_MULTRET, 0);
    --s.resume_depth;
    if (status) return lua_error(L); // memory or time limit: never swallowed here
    return lua_gettop(L);
}
int wrapped_call(lua_State* L) { // upvalues: counted resume, coroutine
    const int argc = lua_gettop(L);
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_pushvalue(L, lua_upvalueindex(2));
    lua_insert(L, 1);
    lua_insert(L, 1);
    lua_call(L, argc + 1, LUA_MULTRET);
    if (!lua_toboolean(L, 1)) {
        lua_settop(L, 2);
        return lua_error(L); // like coroutine.wrap: the coroutine's error propagates
    }
    return lua_gettop(L) - 1;
}
int counted_wrap(lua_State* L) { // upvalues: create, counted resume
    luaL_checktype(L, 1, LUA_TFUNCTION);
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_pushvalue(L, 1);
    lua_call(L, 1, 1);
    lua_pushvalue(L, lua_upvalueindex(2));
    lua_insert(L, -2);
    lua_pushcclosure(L, wrapped_call, 2);
    return 1;
}

int load_text(lua_State* L) {
    // Approval covers the folder's static files only. A script holding changes or native approval could
    // otherwise run code it reads from its data folder, its saves or settings it builds, which nobody approved.
    if (const auto& s = self(L); s.changes_allowed || s.native_allowed)
        return luaL_error(L, "load is off in scripts with changes or native approval: all the code they run "
                             "must be in their approved files");
    std::size_t n = 0, name_len = 0;
    const char* source = text(L, 1, n);
    const char* name = lua_isnoneornil(L, 2) ? "=(script)" : text(L, 2, name_len, 128);
    if (lua_gettop(L) > 2) return luaL_error(L, "load accepts only source text and an optional name");
    if (luaL_loadbufferx(L, source, n, name, "t")) { lua_pushnil(L); lua_insert(L, -2); return 2; }
    return 1;
}
int safe_xpcall(lua_State* L) {
    luaL_checktype(L, 1, LUA_TFUNCTION);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    lua_settop(L, 2);
    lua_pushvalue(L, 1);
    const int status = lua_pcall(L, 0, LUA_MULTRET, 0);
    auto& s = self(L);
    if (s.expired || s.memory_failed) return luaL_error(L, "script resource limit exceeded");
    if (status) {
        // Run the handler AFTER unwinding, as an ordinary protected call. A Lua
        // error handler invoked by a timeout hook can run with hooks suppressed.
        lua_pushvalue(L, 2); lua_insert(L, -2);
        lua_pcall(L, 1, 1, 0);
        if (s.expired || s.memory_failed) return luaL_error(L, "script resource limit exceeded");
    }
    lua_remove(L, 1); lua_remove(L, 1);
    lua_pushboolean(L, status == 0); lua_insert(L, 1);
    return lua_gettop(L);
}
constexpr const char* events[] = {"", "plugins_loaded", "frame", "save_load", "equip", "unequip", "save_loaded",
    "equip_applied", "unequip_applied", "world_ready", "title_screen", "load_request", "weapon_swap",
    "quick_slot_use", "movie", "battle_state", "stat_change",
    "save_load_after", "equip_after", "unequip_after", "load_request_after", "weapon_swap_after",
    "quick_slot_use_after", "movie_after", "battle_state_after",
    "key", "hit", "death", "revive",
    "zone_changed", "weather_changed", "gamepad",
    "fishing_result", "loot_pickup", "skill_learned", "skill_reset",
    "pet_summoned", "quest_dialogue", "journal_unlocked", "minigame_record",
    "boss_rush_event", "combat_damage", "weapon_draw",
    "attack_hit", "kill", "just_action", "groggy_changed", "buff_applied", "buff_removed",
    "interaction_request", "interaction_received", "interaction_result", "language_changed", "character_changed"};
static_assert(std::size(events) == BSX_EVENT_CHARACTER_CHANGED + 1);
int on_event_by_id(lua_State* L, uint32_t event, int fn_idx) {
    if (self(L).console) return luaL_error(L, "console subscriptions are disabled");
    luaL_checktype(L, fn_idx, LUA_TFUNCTION);
    auto& s = self(L);
    if (s.active_callbacks() >= callback_limit) return luaL_error(L, "subscription limit");
    if ((event == BSX_EVENT_ZONE_CHANGED || event == BSX_EVENT_WEATHER_CHANGED ||
         event == BSX_EVENT_GAMEPAD || event == BSX_EVENT_LANGUAGE_CHANGED ||
         event == BSX_EVENT_CHARACTER_CHANGED) && s.manifest.lua_api < 4)
        return luaL_error(L, "%s requires Lua API 4", events[event]);
    if (((event >= BSX_EVENT_WAVE21_FIRST && event <= BSX_EVENT_WAVE21_LAST) ||
         event == BSX_EVENT_WEAPON_DRAW) && s.manifest.lua_api < 7)
        return luaL_error(L, "%s requires Lua API 7", events[event]);
    if (event >= BSX_EVENT_API8_FIRST && event <= BSX_EVENT_API8_LAST && s.manifest.lua_api < 8)
        return luaL_error(L, "%s requires Lua API 8", events[event]);
    if (event == BSX_EVENT_WORLD_READY && s.owner.api.api_version < 3)
        return luaL_error(L, "world_ready requires BSX API 3");
    if (event >= BSX_EVENT_HIT && event <= BSX_EVENT_REVIVE && s.owner.api.api_version < 3)
        return luaL_error(L, "combat events require BSX API 3");
    if ((event == BSX_EVENT_KEY || event == BSX_EVENT_GAMEPAD) && s.owner.api.api_version < 3)
        return luaL_error(L, "%s requires BSX API 3", events[event]);
    if (event >= BSX_EVENT_STAT_CHANGE && event <= BSX_EVENT_BATTLE_STATE_AFTER &&
        (s.owner.api.api_version < 3 || s.manifest.lua_api < 3))
        return luaL_error(L, "%s requires Lua and BSX API 3", events[event]);
    bsx_result result = BSX_E_UNAVAILABLE;
    try { result = s.subscribe(event); } catch (...) {}
    if (result != BSX_OK) return luaL_error(L, "BSX event unavailable (%d)", int(result));
    lua_pushvalue(L, fn_idx);
    const int ref = luaL_ref(L, LUA_REGISTRYINDEX);
    const uint64_t id = s.next_handle_id++;
    bool reused = false;
    if (s.emit_depth == 0) {
        for (auto& cb : s.callbacks) {
            if (!cb.active && cb.ref == LUA_NOREF) {
                cb = {id, event, ref, true};
                reused = true;
                break;
            }
        }
    }
    if (!reused) {
        if (s.callbacks.size() >= s.callbacks.capacity()) {
            luaL_unref(L, LUA_REGISTRYINDEX, ref);
            return luaL_error(L, "subscription limit");
        }
        s.callbacks.push_back({id, event, ref, true});
    }
    if (s.manifest.lua_api >= 4) { push_lua_handle(L, s, HandleRef::cb_event, id); return 1; }
    return 0;
}
int on(lua_State* L) {
    if (self(L).console) return luaL_error(L, "console subscriptions are disabled");
    std::size_t n;
    const char* name = text(L, 1, n, 32);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    uint32_t event = 0;
    for (uint32_t i = 1; i < std::size(events); ++i)
        if (events[i] && std::string_view(name, n) == events[i]) event = i;
    if (!event) return luaL_error(L, "unknown BSX event");
    return on_event_by_id(L, event, 2);
}
int hotkey(lua_State* L) {
    auto& s = self(L);
    if (s.console) return luaL_error(L, "console hotkeys are disabled");
    if (s.stopping) return luaL_error(L, "script is stopping");
    std::size_t n = 0;
    const auto* name = text(L, 1, n, 64);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    KeyChord chord;
    if (!parse_hotkey({name, n}, chord)) return luaL_error(L, "invalid hotkey; use modifiers+key, e.g. ctrl+f5");
    if (s.active_callbacks() >= callback_limit) return luaL_error(L, "subscription limit");
    if (s.owner.api.api_version < 3 || !s.owner.api.get_service) return luaL_error(L, "hotkeys require BSX API 3");
    const bsx_hotkeys_service_v1* service = nullptr;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        service = static_cast<const bsx_hotkeys_service_v1*>(s.owner.api.get_service(BSX_HOTKEYS_SERVICE));
    }
    if (!service || service->struct_size < sizeof(*service) || service->api_version != 1 || !service->register_key || !service->remove)
        return luaL_error(L, "BSX.Hotkeys/1 unavailable");
    Script::Hotkey* slot = nullptr;
    for (auto& hk : s.hotkeys) {
        if (!hk.active && hk.ref == LUA_NOREF && !hk.token) { slot = &hk; break; }
    }
    if (!slot) {
        if (s.hotkeys.size() >= s.hotkeys.capacity()) return luaL_error(L, "subscription limit");
        s.hotkeys.push_back({});
        slot = &s.hotkeys.back();
    }
    lua_pushvalue(L, 2);
    const int ref = luaL_ref(L, LUA_REGISTRYINDEX);
    const uint64_t id = s.next_handle_id++;
    s.hotkey_service = service;
    *slot = {&s, id, ref, 0, true};
    bsx_result result = BSX_E_UNAVAILABLE;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        try {
            result = service->register_key(s.owner.api.self, chord.key, chord.modifiers,
                Runtime::hotkey_receive, slot, s.folder.c_str(), &slot->token);
        } catch (...) {}
    }
    if (result != BSX_OK) {
        *slot = {};
        luaL_unref(L, LUA_REGISTRYINDEX, ref);
        return luaL_error(L, "BSX hotkey unavailable (%d)", int(result));
    }
    if (s.manifest.lua_api >= 4) { push_lua_handle(L, s, HandleRef::cb_hotkey, id); return 1; }
    return 0;
}
int after(lua_State* L) {
    if (self(L).console) return luaL_error(L, "console timers are disabled");
    const auto ms = static_cast<int64_t>(integer(L, 1, 0, 0, 86400000));
    luaL_checktype(L, 2, LUA_TFUNCTION);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    if (s.timers.size() + s.queued_timers >= callback_limit) return luaL_error(L, "timer limit");
    lua_pushvalue(L, 2);
    const int ref = luaL_ref(L, LUA_REGISTRYINDEX);
    const uint64_t id = s.next_handle_id++;
    s.timers.push_back({id, Clock::now() + std::chrono::milliseconds(ms), ref, 0});
    if (s.manifest.lua_api >= 4) { push_lua_handle(L, s, HandleRef::cb_timer, id); return 1; }
    return 0;
}
int every(lua_State* L) {
    if (self(L).console) return luaL_error(L, "console timers are disabled");
    const auto ms = static_cast<int64_t>(integer(L, 1, 16, 16, 86400000));
    luaL_checktype(L, 2, LUA_TFUNCTION);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    if (s.timers.size() + s.queued_timers >= callback_limit) return luaL_error(L, "timer limit");
    lua_pushvalue(L, 2);
    const int ref = luaL_ref(L, LUA_REGISTRYINDEX);
    const uint64_t id = s.next_handle_id++;
    s.timers.push_back({id, Clock::now() + std::chrono::milliseconds(ms), ref, ms});
    push_lua_handle(L, s, HandleRef::cb_timer, id);
    return 1;
}
int log(lua_State* L) {
    std::size_t n;
    const char* message = text(L, 1, n, 1024);
    auto& s = self(L);
    const auto now = Clock::now();
    if (now - s.log_window >= std::chrono::seconds(1)) { s.log_window = now; s.log_count = 0; }
    const unsigned rate_cap = s.owner.limits.dev_mode ? 60u : 10u;
    if (s.log_count >= rate_cap) { lua_pushboolean(L, false); return 1; }
    ++s.log_count;
    bool ok = false;
    try {
        s.scratch = "[" + s.folder + "] ";
        for (std::size_t i = 0; i < n; ++i) s.scratch += static_cast<unsigned char>(message[i]) < 32 ? ' ' : message[i];
        s.owner.log(BSX_LOG_INFO, s.scratch);
        if (s.console) s.owner.console_line(s.scratch);
        ok = true;
    } catch (...) {}
    lua_pushboolean(L, ok);
    return 1;
}
bool io(Script& s, std::string_view path, std::string_view bytes, bool write) noexcept {
    try {
        if (!s.data) throw std::runtime_error("console filesystem is disabled");
        Watchdog::HostPause pause(s.owner.watchdog);
        if (write) s.data->write(path, bytes, s.owner.limits.disk_bytes);
        else { s.data->usage(s.owner.limits.disk_bytes); s.scratch = s.data->read(path, string_limit); }
        return true;
    } catch (const std::exception& e) {
        try { s.error = e.what(); } catch (...) {}
    } catch (...) {
        try { s.error = "file operation failed"; } catch (...) {}
    }
    return false;
}
int read(lua_State* L) {
    std::size_t n;
    const char* path = text(L, 1, n, 240);
    auto& s = self(L);
    if (!io(s, {path, n}, {}, false)) return luaL_error(L, "%s", s.error.c_str());
    lua_pushlstring(L, s.scratch.data(), s.scratch.size());
    return 1;
}
int write(lua_State* L) {
    std::size_t n, m;
    const char* path = text(L, 1, n, 240);
    const char* bytes = text(L, 2, m);
    auto& s = self(L);
    if (!io(s, {path, n}, {bytes, m}, true)) return luaL_error(L, "%s", s.error.c_str());
    lua_pushboolean(L, true);
    return 1;
}
int fs_exists(lua_State* L) {
    std::size_t n = 0;
    const char* path = text(L, 1, n, 240);
    auto& s = self(L);
    bool exists = false, ok = false;
    try {
        if (!s.data) throw std::runtime_error("console filesystem is disabled");
        Watchdog::HostPause pause(s.owner.watchdog);
        exists = s.data->exists({path, n});
        ok = true;
    } catch (const std::exception& e) {
        try { s.error = e.what(); } catch (...) {}
    } catch (...) {
        try { s.error = "file exists failed"; } catch (...) {}
    }
    if (!ok) return luaL_error(L, "%s", s.error.c_str());
    lua_pushboolean(L, exists ? 1 : 0);
    return 1;
}
int fs_list(lua_State* L) {
    std::string_view sub;
    std::size_t n = 0;
    if (!lua_isnoneornil(L, 1)) {
        const char* p = text(L, 1, n, 240);
        sub = {p, n};
    }
    auto& s = self(L);
    std::vector<std::string> items;
    bool ok = false;
    try {
        if (!s.data) throw std::runtime_error("console filesystem is disabled");
        Watchdog::HostPause pause(s.owner.watchdog);
        items = s.data->list(sub, 256);
        ok = true;
    } catch (const std::exception& e) {
        try { s.error = e.what(); } catch (...) {}
    } catch (...) {
        try { s.error = "file list failed"; } catch (...) {}
    }
    if (!ok) return luaL_error(L, "%s", s.error.c_str());
    lua_createtable(L, static_cast<int>(items.size()), 0);
    for (std::size_t i = 0; i < items.size(); ++i) {
        lua_pushlstring(L, items[i].data(), items[i].size());
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    return 1;
}
int fs_delete(lua_State* L) {
    std::size_t n = 0;
    const char* path = text(L, 1, n, 240);
    auto& s = self(L);
    bool removed = false, ok = false;
    try {
        if (!s.data) throw std::runtime_error("console filesystem is disabled");
        Watchdog::HostPause pause(s.owner.watchdog);
        removed = s.data->remove({path, n});
        ok = true;
    } catch (const std::exception& e) {
        try { s.error = e.what(); } catch (...) {}
    } catch (...) {
        try { s.error = "file delete failed"; } catch (...) {}
    }
    if (!ok) return luaL_error(L, "%s", s.error.c_str());
    lua_pushboolean(L, removed ? 1 : 0);
    return 1;
}
int fs_mkdir(lua_State* L) {
    std::size_t n = 0;
    const char* subdir = text(L, 1, n, 240);
    auto& s = self(L);
    bool created = false, ok = false;
    try {
        if (!s.data) throw std::runtime_error("console filesystem is disabled");
        Watchdog::HostPause pause(s.owner.watchdog);
        created = s.data->mkdir({subdir, n});
        ok = true;
    } catch (const std::exception& e) {
        try { s.error = e.what(); } catch (...) {}
    } catch (...) {
        try { s.error = "directory create failed"; } catch (...) {}
    }
    if (!ok) return luaL_error(L, "%s", s.error.c_str());
    lua_pushboolean(L, created ? 1 : 0);
    return 1;
}
void function(lua_State* L, const char* name, lua_CFunction f) { lua_pushcfunction(L, f); lua_setfield(L, -2, name); }
void copy_fields(lua_State* L, int from, const char* const* names) {
    for (auto p = names; *p; ++p) { lua_getfield(L, from, *p); lua_setfield(L, -2, *p); }
}
void library(lua_State* L, lua_CFunction open) { lua_pushcfunction(L, open); lua_call(L, 0, 0); }
void number(lua_State* L, const char* name, double value) { lua_pushnumber(L, value); lua_setfield(L, -2, name); }
void uint64(lua_State* L, const char* name, uint64_t value) {
    char buffer[32]; std::snprintf(buffer, sizeof buffer, "%llu", static_cast<unsigned long long>(value));
    lua_pushstring(L, buffer); lua_setfield(L, -2, name);
}
// require("name") or require("folder.name") loads name.lua or folder/name.lua from the script's own
// folder, once, and returns what it returned (true if nothing). Names are 1 to 3 parts of letters,
// digits and _, at most 64 bytes; data/ and main.lua are refused. An approved script loads the files
// its approval covers; others read the folder when require is called.
constexpr int module_limit = 64;
int load_module(lua_State* L, int loaded) {
    std::size_t n = 0;
    const char* raw = text(L, 1, n, 64);
    const std::string name(raw, n);
    std::string path;
    int parts = 1;
    for (const char c : name) {
        if (c == '.') { ++parts; path += '/'; }
        else if (std::isalnum(static_cast<unsigned char>(c)) || c == '_')
            path += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        else return luaL_error(L, "require: '%s' is not a module name (letters, digits, _ and dots)", raw);
    }
    if (name.empty() || name.front() == '.' || name.back() == '.' || name.find("..") != std::string::npos || parts > 3)
        return luaL_error(L, "require: '%s' is not a module name", raw);
    if (path == "main" || path.rfind("data/", 0) == 0 || path == "data")
        return luaL_error(L, "require: '%s' can't be loaded as a module", raw);
    const std::string key = path; // the same module whatever case the name uses
    path += ".lua";
    lua_pushlstring(L, key.data(), key.size());
    lua_rawget(L, loaded);
    if (lua_islightuserdata(L, -1)) return luaL_error(L, "require: '%s' requires itself (a loop)", raw);
    if (!lua_isnil(L, -1)) return 1;
    lua_pop(L, 1);
    auto& s = self(L);
    bool found = false, too_many = false, too_big = false;
    {
        std::string source;
        if (s.module_snapshot) {
            const auto it = s.modules.find(path);
            if (it != s.modules.end()) { source = it->second; found = true; }
        } else {
            lua_pushnil(L);
            int count = 0;
            while (lua_next(L, loaded)) { ++count; lua_pop(L, 1); }
            too_many = count >= module_limit;
            if (!too_many && s.directory) {
                try {
                    Watchdog::HostPause pause(s.owner.watchdog);
                    source = s.directory->read(path, string_limit, true);
                    found = !source.empty();
                } catch (const std::exception&) { found = false; }
            }
        }
        too_big = found && source.size() > string_limit;
        if (found && !too_many && !too_big) {
            s.scratch = "@" + path;
            lua_pushlstring(L, key.data(), key.size());
            lua_pushlightuserdata(L, &s); // loading: a second require of the same name is a loop
            lua_rawset(L, loaded);
            if (luaL_loadbufferx(L, source.data(), source.size(), s.scratch.c_str(), "t")) {
                lua_pushlstring(L, key.data(), key.size());
                lua_pushnil(L);
                lua_rawset(L, loaded);
                source = {};
                path = {};
                std::string{}.swap(source);
                std::string{}.swap(path);
                return lua_error(L);
            }
        }
    }
    if (too_many) return luaL_error(L, "require: module limit (%d)", module_limit);
    if (!found) {
        std::string p_err;
        for (const char c : name) p_err += (c == '.') ? '/' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        p_err += ".lua";
        char msg[256]{};
        std::snprintf(msg, sizeof msg, "require: no %s in the script folder%s", p_err.c_str(),
                      s.module_snapshot ? " (or it isn't part of the approved files)" : "");
        return luaL_error(L, "%s", msg);
    }
    if (too_big) return luaL_error(L, "require: module is larger than 64 KiB");
    lua_pushvalue(L, 1);
    if (lua_pcall(L, 1, 1, 0)) {
        lua_pushlstring(L, key.data(), key.size());
        lua_pushnil(L);
        lua_rawset(L, loaded);
        return lua_error(L);
    }
    if (lua_isnil(L, -1)) { lua_pop(L, 1); lua_pushboolean(L, 1); }
    lua_pushlstring(L, key.data(), key.size()); lua_pushvalue(L, -2); lua_rawset(L, loaded);
    return 1;
}
int folder_require(lua_State* L) { // upvalue 1: loaded modules
    lua_settop(L, 1);
    return load_module(L, lua_upvalueindex(1));
}
int native_require(lua_State* L) { // upvalues: ffi, bit, loaded modules
    lua_settop(L, 1);
    std::size_t n = 0; const char* name = text(L, 1, n, 64);
    if (std::string_view(name, n) == "ffi") { lua_pushvalue(L, lua_upvalueindex(1)); return 1; }
    if (std::string_view(name, n) == "bit") { lua_pushvalue(L, lua_upvalueindex(2)); return 1; }
    return load_module(L, lua_upvalueindex(3));
}
int run_finalizer(lua_State* L) {
    lua_pushvalue(L, lua_upvalueindex(1)); lua_pushvalue(L, lua_upvalueindex(2)); lua_call(L, 1, 0);
    return 0;
}
int native_finalizer(lua_State* L) {
    auto& s = self(L);
    // lua_close runs finalizers with hooks suppressed. Never run script code
    // there, or after a fault/revocation. Queue ordinary GC callbacks for the
    // host's protected boundary where the watchdog can interrupt them.
    if (s.stopping || !s.native_allowed || !s.native_failure.empty() || s.expired || s.memory_failed) return 0;
    if (s.finalizers.size() >= callback_limit) return luaL_error(L, "finalizer limit");
    lua_pushvalue(L, lua_upvalueindex(1)); lua_pushvalue(L, 1); lua_pushcclosure(L, run_finalizer, 2);
    s.finalizers.push_back(luaL_ref(L, LUA_REGISTRYINDEX));
    return 0;
}
int native_gc(lua_State* L) {
    lua_settop(L, 2);
    if (!lua_isnil(L, 2)) {
        lua_pushvalue(L, 2); lua_pushcclosure(L, native_finalizer, 1); lua_replace(L, 2);
    }
    lua_pushvalue(L, lua_upvalueindex(1)); lua_insert(L, 1); lua_call(L, 2, 1);
    return 1;
}
int native_metatype(lua_State* L) {
    luaL_checktype(L, 2, LUA_TTABLE);
    lua_settop(L, 2);
    // Copy the metatable so a later edit cannot replace our __gc guard.
    lua_newtable(L);
    lua_pushnil(L);
    while (lua_next(L, 2)) {
        lua_pushvalue(L, -2); lua_pushvalue(L, -2); lua_rawset(L, 3); lua_pop(L, 1);
    }
    lua_pushliteral(L, "__gc"); lua_rawget(L, 3);
    if (!lua_isnil(L, -1)) { lua_pushcclosure(L, native_finalizer, 1); lua_setfield(L, 3, "__gc"); }
    else lua_pop(L, 1);
    lua_replace(L, 2);
    lua_pushvalue(L, lua_upvalueindex(1)); lua_insert(L, 1); lua_call(L, 2, 1);
    return 1;
}
int handle_method_off(lua_State* L) {
    auto* h = static_cast<HandleRef*>(luaL_checkudata(L, 1, "bsx.handle"));
    auto& s = self(L);
    if (!h || h->script != &s || h->generation != s.generation) {
        lua_pushboolean(L, 0);
        return 1;
    }
    lua_pushboolean(L, s.cancel_handle(h->kind, h->id) ? 1 : 0);
    return 1;
}
int handle_method_active(lua_State* L) {
    const auto* h = static_cast<const HandleRef*>(luaL_checkudata(L, 1, "bsx.handle"));
    const auto& s = self(L);
    const bool active = h && h->script == &s && h->generation == s.generation && s.is_handle_active(h->kind, h->id);
    lua_pushboolean(L, active ? 1 : 0);
    return 1;
}
int off_handle(lua_State* L) {
    return handle_method_off(L);
}
void register_handle_type(lua_State* L) {
    if (luaL_newmetatable(L, "bsx.handle")) {
        lua_newtable(L);
        lua_pushcfunction(L, handle_method_off); lua_setfield(L, -2, "off");
        lua_pushcfunction(L, handle_method_off); lua_setfield(L, -2, "stop");
        lua_pushcfunction(L, handle_method_off); lua_setfield(L, -2, "cancel");
        lua_pushcfunction(L, handle_method_active); lua_setfield(L, -2, "active");
        lua_setfield(L, -2, "__index");
        lua_pushboolean(L, 0); lua_setfield(L, -2, "__metatable");
    }
    lua_pop(L, 1);
}
void push_character_identity(lua_State* L, uint32_t key, uint16_t char_row,
                             const char* char_name, const char* disp_name,
                             uint8_t kind, bool split) {
    lua_createtable(L, 0, 6);
    number(L, "key", double(key));
    number(L, "character_row", double(char_row));
    if (char_name && char_name[0]) {
        lua_pushstring(L, char_name);
        lua_setfield(L, -2, "character_name");
    }
    if (disp_name && disp_name[0]) {
        lua_pushstring(L, disp_name);
        lua_setfield(L, -2, "display_name");
    }
    lua_pushstring(L, kind == 1 ? "normal" : (kind == 2 ? "child" : "other"));
    lua_setfield(L, -2, "kind");
    lua_pushboolean(L, split ? 1 : 0);
    lua_setfield(L, -2, "split");
}
}

void push_lua_handle(lua_State* L, Script& s, HandleRef::Kind kind, uint64_t id) {
    auto* ud = static_cast<HandleRef*>(lua_newuserdata(L, sizeof(HandleRef)));
    ud->script = &s;
    ud->generation = s.generation;
    ud->id = id;
    ud->kind = kind;
    luaL_getmetatable(L, "bsx.handle");
    lua_setmetatable(L, -2);
}

int setup_sandbox(lua_State* L) {
    // Called only inside lua_cpcall, including all library opens and allocations.
    lua_settop(L, 0);
    register_handle_type(L);
    library(L, luaopen_base); library(L, luaopen_string); library(L, luaopen_table);
    library(L, luaopen_math); library(L, luaopen_bit); library(L, luaopen_os);
    library(L, luaopen_jit); // initializes CPU/optimizer state; never exposed below
    lua_getglobal(L, "jit"); lua_getfield(L, -1, "opt"); lua_getfield(L, -1, "start");
    lua_pushliteral(L, "maxmcode=1024"); lua_pushliteral(L, "maxtrace=256"); lua_call(L, 2, 0);
    lua_settop(L, 0);
    // Compiled FFI faults have no Windows unwind metadata. Keep native scripts
    // in the interpreter so SEH reaches the host boundary. Safe-tier JIT is unchanged.
    luaJIT_setmode(L, 0, LUAJIT_MODE_ENGINE |
        (self(L).owner.limits.enable_jit && !self(L).native_allowed ? LUAJIT_MODE_ON : LUAJIT_MODE_OFF));
    lua_pushvalue(L, LUA_GLOBALSINDEX); // 1: original globals (never exposed)
    lua_newtable(L);                 // 2: whitelist globals
    const char* base[] = {"assert", "error", "ipairs", "next", "pairs", "pcall", "select", "tonumber", "tostring", "type", "unpack", "xpcall", "rawequal", "rawget", "rawset", "getmetatable", "setmetatable", "_VERSION", "math", "bit", nullptr};
    copy_fields(L, 1, base);
    if (self(L).native_allowed) {
        lua_pushcfunction(L, luaopen_ffi); lua_call(L, 0, 1);
        lua_getfield(L, -1, "gc"); lua_pushcclosure(L, native_gc, 1); lua_setfield(L, -2, "gc");
        lua_getfield(L, -1, "metatype"); lua_pushcclosure(L, native_metatype, 1); lua_setfield(L, -2, "metatype");
        lua_pushvalue(L, -1); lua_setfield(L, 2, "ffi");
        lua_getfield(L, 2, "bit"); lua_newtable(L); lua_pushcclosure(L, native_require, 3); lua_setfield(L, 2, "require");
    } else if (!self(L).console) { // the console has no folder to load modules from
        lua_newtable(L); lua_pushcclosure(L, folder_require, 1); lua_setfield(L, 2, "require");
    }
    lua_getfield(L, 1, "coroutine"); // 3: the engine's coroutine library
    lua_newtable(L);                 // 4: the safe one
    const char* coroutines[] = {"create", "running", "status", "yield", "isyieldable", nullptr};
    copy_fields(L, 3, coroutines);
    lua_getfield(L, 3, "resume"); lua_pushcclosure(L, counted_resume, 1); // 5
    lua_pushvalue(L, 5); lua_setfield(L, 4, "resume");
    lua_getfield(L, 3, "create"); lua_pushvalue(L, 5); lua_pushcclosure(L, counted_wrap, 2);
    lua_setfield(L, 4, "wrap");
    lua_pop(L, 1);
    lua_setfield(L, 2, "coroutine"); lua_pop(L, 1);
    guard(L, "unpack", Guard::unpack); guard(L, "tonumber", tonumber_);
    function(L, "load", load_text); function(L, "loadstring", load_text);
    function(L, "xpcall", safe_xpcall);
    lua_pushvalue(L, 2); lua_setfield(L, 2, "_G");

    lua_getfield(L, 1, "string"); // 3: original string library
    lua_newtable(L);             // 4: safe library
    const char* strings[] = {"byte", "char", "find", "format", "gmatch", "gsub", "len", "lower", "match", "rep",
                             "reverse", "sub", "upper", nullptr};
    copy_fields(L, 3, strings);
    guard(L, "byte", byte); guard(L, "char", character); guard(L, "find", find); guard(L, "format", format);
    guard(L, "match", match); guard(L, "gmatch", gmatch); guard(L, "gsub", gsub);
    guard(L, "rep", rep); guard(L, "lower", linear); guard(L, "upper", linear);
    guard(L, "reverse", linear); guard(L, "sub", linear);
    // String method syntax must see the same whitelist, including no dump.
    lua_pushliteral(L, ""); lua_getmetatable(L, -1);
    lua_pushvalue(L, 4); lua_setfield(L, -2, "__index"); lua_pop(L, 2);
    lua_setfield(L, 2, "string"); lua_pop(L, 1);

    lua_getfield(L, 1, "table"); lua_newtable(L);
    const char* tables[] = {"concat", "insert", "remove", "sort", nullptr};
    copy_fields(L, 3, tables);
    guard(L, "concat", concat); guard(L, "insert", insert); guard(L, "remove", remove); guard(L, "sort", sort);
    lua_setfield(L, 2, "table"); lua_pop(L, 1);

    lua_getfield(L, 1, "os"); lua_newtable(L);
    const char* os[] = {"clock", "time", nullptr};
    copy_fields(L, 3, os); guard(L, "time", time_);
    lua_setfield(L, 2, "os"); lua_pop(L, 1);

    lua_newtable(L);
    function(L, "on", on); function(L, "hotkey", hotkey); function(L, "after", after); function(L, "log", log);
    if (self(L).manifest.lua_api >= 4) {
        function(L, "off", off_handle);
        setup_json_module(L);
    }
    if (self(L).manifest.lua_api >= 7) {
        function(L, "every", every);
    }
    lua_newtable(L);
    function(L, "read", read); function(L, "write", write);
    if (self(L).manifest.lua_api >= 4) {
        function(L, "exists", fs_exists);
        function(L, "list", fs_list);
        function(L, "delete", fs_delete);
        function(L, "mkdir", fs_mkdir);
    }
    lua_setfield(L, -2, "fs"); lua_setfield(L, 2, "bsx");
    setup_modules(L, 2);
    lua_pushvalue(L, 2); lua_replace(L, LUA_GLOBALSINDEX);
    if (self(L).manifest.lua_api >= 10 && !self(L).console) {
        if (luaL_loadbufferx(L, bsx_abilities_source, sizeof bsx_abilities_source - 1, "@bsx/abilities.lua", "t"))
            return lua_error(L);
        lua_pushcfunction(L, ability_session);
        lua_call(L, 1, 0);
    }
    if (self(L).console) setup_console(L);
    lua_settop(L, 0);
    return 0;
}
void push_event(lua_State* L, const Event& e) {
    lua_newtable(L);
    switch (e.type) {
    case BSX_EVENT_KEY: {
        const auto& k = e.keyboard;
        number(L, "virtual_key", k.virtual_key); number(L, "scan_code", k.scan_code);
        number(L, "modifiers", k.modifiers); number(L, "repeat_count", k.repeat_count);
        lua_pushboolean(L, k.down); lua_setfield(L, -2, "down");
        lua_pushboolean(L, k.repeat); lua_setfield(L, -2, "repeat");
        lua_pushboolean(L, k.flags & BSX_KEY_EXTENDED); lua_setfield(L, -2, "extended");
        lua_pushboolean(L, k.flags & BSX_KEY_RESET); lua_setfield(L, -2, "reset");
        lua_pushboolean(L, k.flags & BSX_KEY_GAMEPAD); lua_setfield(L, -2, "gamepad");
        break;
    }
    case BSX_EVENT_GAMEPAD: {
        static constexpr const char* pad_names[] = {
            "pad_a", "pad_b", "pad_x", "pad_y", "pad_rb", "pad_lb", "pad_lt", "pad_rt",
            "pad_up", "pad_down", "pad_left", "pad_right", "pad_menu", "pad_view", "pad_ls", "pad_rs",
            "pad_lstick_up", "pad_lstick_down", "pad_lstick_right", "pad_lstick_left",
            "pad_rstick_up", "pad_rstick_down", "pad_rstick_right", "pad_rstick_left"
        };
        const auto& k = e.keyboard;
        const char* btn = "";
        if (k.virtual_key >= 0xc3 && k.virtual_key <= 0xda) {
            btn = pad_names[k.virtual_key - 0xc3];
        }
        lua_pushstring(L, btn); lua_setfield(L, -2, "button");
        lua_pushstring(L, btn); lua_setfield(L, -2, "name");
        number(L, "virtual_key", k.virtual_key);
        number(L, "pad_index", k.scan_code);
        lua_pushboolean(L, k.down != 0); lua_setfield(L, -2, "down");
        lua_pushboolean(L, k.repeat != 0); lua_setfield(L, -2, "repeat");
        lua_pushboolean(L, (k.flags & BSX_KEY_RESET) != 0); lua_setfield(L, -2, "reset");
        break;
    }
    case BSX_EVENT_FRAME: number(L, "frame", double(e.frame)); break;
    case BSX_EVENT_SAVE_LOAD:
        uint64(L, "key", e.key); number(L, "argument", e.argument);
        lua_pushboolean(L, e.replayed); lua_setfield(L, -2, "replayed"); break;
    case BSX_EVENT_EQUIP: case BSX_EVENT_UNEQUIP:
        number(L, "bucket", e.bucket); number(L, "index", e.index); number(L, "tag", e.tag); break;
    case BSX_EVENT_SAVE_LOADED:
        uint64(L, "key", e.key); uint64(L, "generation", e.generation); number(L, "argument", e.argument); break;
    case BSX_EVENT_EQUIP_APPLIED: case BSX_EVENT_UNEQUIP_APPLIED: {
        uint64(L, "generation", e.generation); uint64(L, "item_word0", e.item_word0);
        char buffer[32]; std::snprintf(buffer, sizeof buffer, "%lld", static_cast<long long>(e.count));
        lua_pushstring(L, buffer); lua_setfield(L, -2, "count");
        number(L, "tag", e.tag); number(L, "row", e.row); number(L, "cause", e.cause);
        if (e.player_flags & BSX_PLAYER_KNOWN) {
            lua_pushboolean(L, (e.player_flags & BSX_PLAYER_CONTROLLED) != 0); lua_setfield(L, -2, "controlled");
        }
        break;
    }
    case BSX_EVENT_LOAD_REQUEST:
        number(L, "requested_stage", e.stage); number(L, "previous_stage", e.previous_stage); break;
    case BSX_EVENT_WORLD_READY:
        uint64(L, "generation", e.generation); number(L, "requested_stage", e.stage);
        lua_pushboolean(L, e.follows_save); lua_setfield(L, -2, "follows_save"); break;
    case BSX_EVENT_WEAPON_SWAP:
        number(L, "slot", e.bucket); number(L, "slot2", e.index); break;
    case BSX_EVENT_QUICK_SLOT_USE_AFTER:
        number(L, "result", e.request_result);
        [[fallthrough]];
    case BSX_EVENT_QUICK_SLOT_USE:
        number(L, "storage", e.bucket); number(L, "index", e.index); number(L, "use_parameter", e.tag);
        uint64(L, "amount", e.key); break;
    case BSX_EVENT_MOVIE:
        lua_pushstring(L, e.path.data()); lua_setfield(L, -2, "path");
        lua_pushboolean(L, e.path_truncated); lua_setfield(L, -2, "path_truncated"); break;
    case BSX_EVENT_BATTLE_STATE: case BSX_EVENT_BATTLE_STATE_AFTER:
        lua_pushboolean(L, e.stage != 0); lua_setfield(L, -2, "in_battle"); break;
    case BSX_EVENT_STAT_CHANGE: {
        number(L, "stat_id", e.tag); number(L, "source_kind", e.cause);
        char buffer[32]; std::snprintf(buffer, sizeof buffer, "%lld", static_cast<long long>(e.count));
        lua_pushstring(L, buffer); lua_setfield(L, -2, "delta"); break;
    }
    case BSX_EVENT_SAVE_LOAD_AFTER:
        uint64(L, "key", e.key); number(L, "argument", e.argument); number(L, "result", double(e.after_result)); break;
    case BSX_EVENT_EQUIP_AFTER: case BSX_EVENT_UNEQUIP_AFTER:
        number(L, "bucket", e.bucket); number(L, "index", e.index); number(L, "tag", e.tag);
        number(L, "result", double(e.after_result)); break;
    case BSX_EVENT_LOAD_REQUEST_AFTER:
        number(L, "requested_stage", e.stage); number(L, "previous_stage", e.previous_stage);
        number(L, "current_stage", e.current_stage); break;
    case BSX_EVENT_WEAPON_SWAP_AFTER:
        number(L, "slot", e.bucket); number(L, "slot2", e.index); number(L, "result", double(e.after_result)); break;
    case BSX_EVENT_MOVIE_AFTER:
        lua_pushstring(L, e.path.data()); lua_setfield(L, -2, "path");
        lua_pushboolean(L, e.path_truncated); lua_setfield(L, -2, "path_truncated");
        lua_pushboolean(L, e.after_result != 0); lua_setfield(L, -2, "opened"); break;
    case BSX_EVENT_HIT: case BSX_EVENT_DEATH: case BSX_EVENT_REVIVE:
        number(L, e.type == BSX_EVENT_HIT ? "target_key" : "actor_key", e.actor_key);
        if (e.other_key) number(L, e.type == BSX_EVENT_HIT ? "attacker_key" : "source_key", e.other_key);
        if (e.type == BSX_EVENT_HIT) number(L, "skill_key", e.skill_key);
        uint64(L, "sequence", e.combat_sequence); uint64(L, "generation", e.generation);
        number(L, "producer_thread", e.producer_thread); break;
    case BSX_EVENT_ZONE_CHANGED:
        lua_pushboolean(L, e.cur_bool0 ? 1 : 0); lua_setfield(L, -2, "in_safe_zone");
        lua_pushboolean(L, e.cur_bool1 ? 1 : 0); lua_setfield(L, -2, "in_town");
        lua_pushboolean(L, e.prev_bool0 ? 1 : 0); lua_setfield(L, -2, "prev_in_safe_zone");
        lua_pushboolean(L, e.prev_bool1 ? 1 : 0); lua_setfield(L, -2, "prev_in_town");
        break;
    case BSX_EVENT_WEATHER_CHANGED:
        number(L, "weather_mask", double(e.argument));
        number(L, "prev_weather_mask", double(e.prev_mask));
        number(L, "precipitation", double(e.precipitation));
        break;
    case BSX_EVENT_FISHING_RESULT:
        lua_pushboolean(L, e.cur_bool0 ? 1 : 0); lua_setfield(L, -2, "matched");
        number(L, "actor_key", e.actor_key);
        number(L, "category_key", e.other_key);
        break;
    case BSX_EVENT_LOOT_PICKUP:
        lua_pushstring(L, e.tag_text.data()); lua_setfield(L, -2, "kind");
        number(L, "actor_key", e.actor_key);
        number(L, "interaction_key", e.other_key);
        number(L, "target_key", e.skill_key);
        number(L, "result", e.request_result);
        break;
    case BSX_EVENT_SKILL_LEARNED:
        number(L, "skill_key", e.skill_key);
        number(L, "level", double(e.count));
        number(L, "reason", e.stage);
        number(L, "result", e.request_result);
        break;
    case BSX_EVENT_SKILL_RESET:
        number(L, "category", e.stage);
        number(L, "result", e.request_result);
        break;
    case BSX_EVENT_PET_SUMMONED:
        lua_pushstring(L, e.tag_text.data()); lua_setfield(L, -2, "action");
        uint64(L, "mercenary_no", e.key);
        number(L, "actor_key", e.actor_key);
        number(L, "result", e.request_result);
        break;
    case BSX_EVENT_QUEST_DIALOGUE:
        number(L, "actor_key", e.actor_key);
        number(L, "dialog_id", double(e.signed_a));
        number(L, "dialog_sub", double(e.signed_b));
        lua_pushboolean(L, e.cur_bool0 ? 1 : 0); lua_setfield(L, -2, "speaking");
        break;
    case BSX_EVENT_JOURNAL_UNLOCKED:
        number(L, "count", double(e.count));
        number(L, "key", double(e.key));
        number(L, "mode", e.stage);
        number(L, "category", double(e.argument));
        lua_pushboolean(L, e.cur_bool0 ? 1 : 0); lua_setfield(L, -2, "clear");
        break;
    case BSX_EVENT_MINIGAME_RECORD:
        number(L, "key", double(e.key));
        number(L, "value", double(e.precipitation));
        lua_pushboolean(L, e.cur_bool0 ? 1 : 0); lua_setfield(L, -2, "updated");
        break;
    case BSX_EVENT_BOSS_RUSH_EVENT:
        lua_pushstring(L, e.tag_text.data()); lua_setfield(L, -2, "phase");
        lua_pushstring(L, e.sub_text.data()); lua_setfield(L, -2, "event_name");
        number(L, "round", double(e.argument));
        number(L, "round_limit", double(e.cause));
        break;
    case BSX_EVENT_COMBAT_DAMAGE: {
        number(L, "amount", e.request_result);
        lua_pushboolean(L, (e.argument & ability_damage_flag) != 0); lua_setfield(L, -2, "is_ability");
        char buffer[32];
        std::snprintf(buffer, sizeof buffer, "%lld", static_cast<long long>(e.count));
        lua_pushstring(L, buffer); lua_setfield(L, -2, "raw_delta");
        lua_pushboolean(L, (e.argument & 4u) != 0); lua_setfield(L, -2, "is_heal");
        number(L, "target_key", e.actor_key);
        number(L, "attacker_key", e.other_key);
        lua_pushboolean(L, (e.argument & 1u) != 0); lua_setfield(L, -2, "is_player_target");
        lua_pushboolean(L, (e.argument & 2u) != 0); lua_setfield(L, -2, "is_player_attacker");
        const char* rlm = (e.argument & 8u) != 0 ? "server" : ((e.argument & 16u) != 0 ? "client" : "unknown");
        lua_pushstring(L, rlm); lua_setfield(L, -2, "realm");
        number(L, "flag", e.stage);
        break;
    }
    case BSX_EVENT_WEAPON_DRAW:
        lua_pushboolean(L, e.cur_bool0 ? 1 : 0); lua_setfield(L, -2, "drawn");
        break;
    case BSX_EVENT_ATTACK_HIT: {
        number(L, "amount", e.request_result);
        char buffer[32];
        std::snprintf(buffer, sizeof buffer, "%lld", static_cast<long long>(e.count));
        lua_pushstring(L, buffer); lua_setfield(L, -2, "raw_delta");
        number(L, "target_key", e.actor_key);
        number(L, "attacker_key", e.other_key);
        lua_pushboolean(L, (e.argument & 1u) != 0); lua_setfield(L, -2, "is_player_target");
        lua_pushboolean(L, (e.argument & 2u) != 0); lua_setfield(L, -2, "is_player_attacker");
        const char* rlm = (e.argument & 8u) != 0 ? "server" : ((e.argument & 16u) != 0 ? "client" : "unknown");
        lua_pushstring(L, rlm); lua_setfield(L, -2, "realm");
        number(L, "flag", e.stage);
        break;
    }
    case BSX_EVENT_KILL: {
        number(L, "target_key", e.actor_key);
        number(L, "killer_key", e.other_key);
        lua_pushboolean(L, (e.argument & 1u) != 0); lua_setfield(L, -2, "is_player_target");
        lua_pushboolean(L, (e.argument & 2u) != 0); lua_setfield(L, -2, "is_player_killer");
        char buffer[32];
        std::snprintf(buffer, sizeof buffer, "%lld", static_cast<long long>(e.count));
        lua_pushstring(L, buffer); lua_setfield(L, -2, "overkill");
        const char* rlm = (e.argument & 8u) != 0 ? "server" : ((e.argument & 16u) != 0 ? "client" : "unknown");
        lua_pushstring(L, rlm); lua_setfield(L, -2, "realm");
        break;
    }
    case BSX_EVENT_JUST_ACTION:
        lua_pushboolean(L, e.cur_bool0 ? 1 : 0); lua_setfield(L, -2, "is_guard");
        lua_pushstring(L, e.cur_bool0 ? "guard" : "evade"); lua_setfield(L, -2, "kind");
        lua_pushboolean(L, e.cur_bool1 ? 1 : 0); lua_setfield(L, -2, "is_late");
        number(L, "radius", double(e.precipitation));
        break;
    case BSX_EVENT_GROGGY_CHANGED:
        number(L, "actor_key", e.actor_key);
        lua_pushboolean(L, e.cur_bool0 ? 1 : 0); lua_setfield(L, -2, "groggy");
        lua_pushboolean(L, e.cur_bool1 ? 1 : 0); lua_setfield(L, -2, "added");
        number(L, "selector", double(e.argument));
        number(L, "amount", double(e.signed_a));
        number(L, "stack_count", double(e.signed_b));
        break;
    case BSX_EVENT_BUFF_APPLIED:
    case BSX_EVENT_BUFF_REMOVED:
        number(L, "actor_key", e.actor_key);
        number(L, "buff_key", double(e.argument));
        number(L, "skill_key", double(e.skill_key));
        number(L, "skill_level", double(e.signed_a));
        number(L, "buff_index", double(e.signed_b));
        number(L, "uid", double(static_cast<uint32_t>(e.key >> 32)));
        number(L, "caster_key", double(static_cast<uint32_t>(e.key & 0xFFFFFFFFu)));
        lua_pushboolean(L, e.cur_bool0 ? 1 : 0); lua_setfield(L, -2, "is_player");
        break;
    case BSX_EVENT_INTERACTION_REQUEST:
        number(L, "actor_key", e.actor_key);
        number(L, "target_key", e.other_key);
        number(L, "interaction_key", e.skill_key);
        number(L, "route", e.stage);
        number(L, "tick_ms", double(e.key));
        break;
    case BSX_EVENT_INTERACTION_RECEIVED:
        number(L, "actor_key", e.actor_key);
        number(L, "target_key", e.other_key);
        number(L, "interaction_key", e.skill_key);
        number(L, "route", e.stage);
        number(L, "status", double(e.request_result));
        number(L, "tick_ms", double(e.key));
        break;
    case BSX_EVENT_INTERACTION_RESULT:
        lua_pushstring(L, e.tag_text.data()); lua_setfield(L, -2, "stage");
        lua_pushboolean(L, e.cur_bool0 ? 1 : 0); lua_setfield(L, -2, "accepted");
        number(L, "actor_key", e.actor_key);
        number(L, "target_key", e.other_key);
        number(L, "interaction_key", e.skill_key);
        number(L, "reason", double(e.cause));
        number(L, "status", double(e.request_result));
        number(L, "tick_ms", double(e.key));
        break;
    case BSX_EVENT_LANGUAGE_CHANGED: {
        lua_pushstring(L, e.tag_text.data()); lua_setfield(L, -2, "language");
        lua_pushstring(L, e.sub_text.data()); lua_setfield(L, -2, "previous");
        const char* src = e.stage == 1 ? "game" : (e.stage == 2 ? "override" : "default");
        lua_pushstring(L, src); lua_setfield(L, -2, "source");
        lua_pushboolean(L, e.cur_bool0 ? 1 : 0); lua_setfield(L, -2, "is_rtl");
        lua_pushstring(L, e.path.data()); lua_setfield(L, -2, "native_name");
        break;
    }
    case BSX_EVENT_CHARACTER_CHANGED: {
        push_character_identity(L, e.other_key, e.row, e.sub_text.data(), e.prev_display_text.data(),
                                e.previous_stage, e.prev_bool0);
        lua_setfield(L, -2, "previous");
        push_character_identity(L, e.actor_key, e.tag, e.tag_text.data(), e.cur_display_text.data(),
                                e.stage, e.cur_bool0);
        lua_setfield(L, -2, "current");
        number(L, "key", double(e.actor_key));
        number(L, "previous_key", double(e.other_key));
        number(L, "character_row", double(e.tag));
        number(L, "previous_character_row", double(e.row));
        if (e.tag_text[0]) { lua_pushstring(L, e.tag_text.data()); lua_setfield(L, -2, "character_name"); }
        if (e.sub_text[0]) { lua_pushstring(L, e.sub_text.data()); lua_setfield(L, -2, "previous_character_name"); }
        if (e.cur_display_text[0]) { lua_pushstring(L, e.cur_display_text.data()); lua_setfield(L, -2, "display_name"); }
        if (e.prev_display_text[0]) { lua_pushstring(L, e.prev_display_text.data()); lua_setfield(L, -2, "previous_display_name"); }
        lua_pushboolean(L, e.cur_bool1 ? 1 : 0); lua_setfield(L, -2, "follows_load");
        number(L, "sequence", double(e.combat_sequence));
        uint64(L, "generation", e.generation);
        break;
    }
    default: break;
    }
}

int register_event_callback(lua_State* L, uint32_t event, int fn_idx) {
    return on_event_by_id(L, event, fn_idx);
}
} // namespace bsx::lua
