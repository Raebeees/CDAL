#include "host_internal.hpp"
#include "focus_view.hpp"
#include "adapter_decode.hpp"
#include "action_reader.hpp"
#include "audio_banks.hpp"
#include "combat_anim_runtime.hpp"
#include "request_observer.hpp"
#include "server_commands.hpp"
#include "clock_rate.hpp"
#include <bsx/locale.h>
#include <windows.h>
#include <winioctl.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <thread>
#include <tuple>
#include <map>

using namespace bsx::lua;
namespace fs = std::filesystem;
#define CHECK(condition) do { if (!(condition)) throw std::runtime_error(std::string("CHECK failed: ") + #condition + " line " + std::to_string(__LINE__)); } while (false)

namespace bsx::lua {
struct HostTestAccess {
    static Runtime& runtime(Host& host) { return *host.impl_; }
    static bool policy_refused(Host& host, const char* reason, bool wrong_thread = false, bool revoke = false, bool stopping = false) {
        auto& s = *host.impl_->scripts.front();
        const auto permission = s.changes_allowed;
        if (revoke) s.changes_allowed = false;
        s.stopping = stopping;
        struct Probe { const char* reason; bool ok = false; } probe{reason};
        auto run = [&] {
            const auto fn = [](lua_State* L) -> int {
                auto* p = static_cast<Probe*>(lua_touserdata(L, 1)); lua_settop(L, 0);
                lua_getglobal(L, "saved_policy");
                lua_pushnumber(L, 0.5); lua_pushnumber(L, 0.5); lua_call(L, 2, 2);
                p->ok = lua_isnil(L, -2) && lua_isstring(L, -1) && std::string(lua_tostring(L, -1)).find(p->reason) != std::string::npos;
                return 0;
            };
            if (lua_cpcall(s.L, fn, &probe) != 0) probe.ok = false;
            lua_settop(s.L, 0);
        };
        if (wrong_thread) { std::thread t(run); t.join(); } else run();
        s.changes_allowed = permission; s.stopping = false;
        return probe.ok;
    }
    static bool request_refused(Host& host, const char* reason, bool wrong_thread = false, bool revoke = false, bool stopping = false) {
        auto& s = *host.impl_->scripts.front();
        const auto permission = s.changes_allowed;
        if (revoke) s.changes_allowed = false;
        s.stopping = stopping;
        struct Probe { const char* reason; bool ok = false; } probe{reason};
        auto run = [&] {
            const auto fn = [](lua_State* L) -> int {
                auto* p = static_cast<Probe*>(lua_touserdata(L, 1)); lua_settop(L, 0);
                lua_getglobal(L, "saved_request");
                lua_pushinteger(L, 7); lua_pushinteger(L, 0); lua_pushinteger(L, 3); lua_call(L, 3, 2);
                p->ok = lua_isnil(L, -2) && lua_isstring(L, -1) && std::string(lua_tostring(L, -1)).find(p->reason) != std::string::npos;
                return 0;
            };
            if (lua_cpcall(s.L, fn, &probe) != 0) probe.ok = false;
            lua_settop(s.L, 0);
        };
        if (wrong_thread) { std::thread t(run); t.join(); } else run();
        s.changes_allowed = permission; s.stopping = false;
        return probe.ok;
    }
    static void read_query(Host& host, ReadQuery query) { host.impl_->read_query = query; }
    static void install_gc_probe(Host& host) {
        auto* L = host.impl_->scripts.front()->L;
        lua_pushcfunction(L, [](lua_State* state) -> int { lua_gc(state, LUA_GCCOLLECT, 0); return 0; });
        lua_setglobal(L, "collect_for_test");
    }
    static void set_wall_time(Host& host, double seconds) {
        auto* L = host.impl_->scripts.front()->L;
        lua_getglobal(L, "os");
        lua_pushnumber(L, seconds);
        lua_pushcclosure(L, [](lua_State* state) -> int {
            lua_pushvalue(state, lua_upvalueindex(1)); return 1;
        }, 1);
        lua_setfield(L, -2, "time"); lua_pop(L, 1);
    }
    static void install_native_probe(Host& host, StatChange& call) {
        auto& s = *host.impl_->scripts.front();
        lua_pushlightuserdata(s.L, &s);
        lua_pushlightuserdata(s.L, &call);
        lua_pushcclosure(s.L, [](lua_State* L) -> int {
            auto& state = *static_cast<Script*>(lua_touserdata(L, lua_upvalueindex(1)));
            auto& request = *static_cast<StatChange*>(lua_touserdata(L, lua_upvalueindex(2)));
            if (!invoke_stat_change(state, request)) {
                lua_pushnil(L); lua_pushstring(L, state.native_failure.c_str()); return 2;
            }
            lua_pushboolean(L, true); return 1;
        }, 2);
        // Test-only injection. Production Lua never receives this binding.
        lua_setglobal(s.L, "native_probe");
    }
    static bool wrong_change_thread(Host& host) {
        auto* L = host.impl_->scripts.front()->L;
        bool refused = false;
        std::thread worker([&] {
            const auto probe = [](lua_State* state) -> int {
                auto* result = static_cast<bool*>(lua_touserdata(state, 1));
                lua_settop(state, 0);
                lua_getglobal(state, "game"); lua_getfield(state, -1, "stats"); lua_getfield(state, -1, "add");
                lua_pushinteger(state, 0); lua_pushinteger(state, 1000); lua_call(state, 2, 2);
                *result = lua_isnil(state, -2) && std::string(lua_tostring(state, -1)) == "changes require the game thread";
                return 0;
            };
            if (lua_cpcall(L, probe, &refused) != 0) refused = false;
            lua_settop(L, 0);
        });
        worker.join(); return refused;
    }
    static bool wrong_focused_thread(Host& host) {
        auto* L = host.impl_->scripts.front()->L;
        bool refused = false;
        std::thread worker([&] {
            const auto probe = [](lua_State* state) -> int {
                auto* result = static_cast<bool*>(lua_touserdata(state, 1));
                lua_settop(state, 0);
                lua_getglobal(state, "game"); lua_getfield(state, -1, "focused_player");
                lua_call(state, 0, 2);
                *result = lua_isnil(state, -2) && std::string(lua_tostring(state, -1)) == "snapshot reads require the game thread";
                return 0;
            };
            if (lua_cpcall(L, probe, &refused) != 0) refused = false;
            lua_settop(L, 0);
        });
        worker.join(); return refused;
    }
    static bool wrong_snapshot_thread(Host& host) {
        auto* L = host.impl_->scripts.front()->L;
        bool refused = false;
        std::thread worker([&] {
            const auto probe = [](lua_State* state) -> int {
                auto* result = static_cast<bool*>(lua_touserdata(state, 1));
                lua_settop(state, 0);
                lua_getglobal(state, "game"); lua_getfield(state, -1, "actors");
                lua_pushinteger(state, 4); lua_call(state, 1, 2);
                *result = lua_isnil(state, -2) && std::string(lua_tostring(state, -1)) == "snapshot reads require the game thread";
                return 0;
            };
            if (lua_cpcall(L, probe, &refused) != 0) refused = false;
            lua_settop(L, 0);
        });
        worker.join(); return refused;
    }
    static void flush_watcher(Host& host) {
        // Let overlapped notifications arrive before advancing the test's
        // debounce deadline. This is not a synchronous filesystem watcher.
        if (host.impl_->watcher) for (int i = 0; i < 4; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            host.impl_->watcher->poll();
        }
    }
    static void settle(Host& host, const std::string& folder) {
        flush_watcher(host);
        host.impl_->changed[folder] = Clock::now() - std::chrono::milliseconds(301);
    }
    static std::size_t timers(Host& host) {
        std::size_t count = 0;
        for (const auto& s : host.impl_->scripts) count += s->timers.size() + s->queued_timers;
        return count;
    }
    static bool timer_between(Host& host, const std::string& folder, int low_ms, int high_ms) {
        for (const auto& s : host.impl_->scripts) if (s->folder == folder && s->timers.size() == 1) {
            const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(s->timers[0].due - Clock::now()).count();
            return remaining >= low_ms && remaining <= high_ms;
        }
        return false;
    }
    static void reset_log_window(Host& host) {
        for (auto& s : host.impl_->scripts) s->log_window = Clock::now() - std::chrono::seconds(2);
    }
    static void expire_timers(Host& host, const std::string& folder) {
        for (auto& s : host.impl_->scripts) if (s->folder == folder) {
            for (auto& timer : s->timers) timer.due = Clock::now() - std::chrono::milliseconds(1);
            s->log_window = Clock::now() - std::chrono::seconds(2);
        }
    }
    static int probe(lua_State* L) {
        auto* found = static_cast<bool*>(lua_touserdata(L, 1));
        lua_settop(L, 0);
        // A trusted C++ diagnostic only: no function is added to script globals.
        lua_getfield(L, LUA_REGISTRYINDEX, "_PRELOAD");
        lua_getfield(L, -1, "jit.util"); lua_call(L, 0, 1);
        lua_getfield(L, -1, "traceinfo"); lua_pushinteger(L, 1); lua_call(L, 1, 1);
        *found = lua_istable(L, -1) != 0;
        return 0;
    }
    static bool compiled(Host& host) {
        CHECK(host.impl_->scripts.size() == 1);
        auto* L = host.impl_->scripts.front()->L;
        CHECK(L);
        bool found = false;
        CHECK(lua_cpcall(L, probe, &found) == 0);
        lua_settop(L, 0);
        return found;
    }
    static bool watchdog_host_pause_ok(Host& host) {
        for (const auto& s : host.impl_->scripts) {
            if (s->folder != "clean" || !s->L) continue;
            if (lua_gethook(s->L) != nullptr) return false;
            host.impl_->watchdog.arm(*s, std::chrono::milliseconds(50));
            {
                Watchdog::HostPause hp(host.impl_->watchdog);
                std::this_thread::sleep_for(std::chrono::milliseconds(90));
            }
            const bool clean_hook = (lua_gethook(s->L) == nullptr);
            host.impl_->watchdog.disarm();
            return clean_hook;
        }
        return false;
    }
    static bool watchdog_preemption_tolerance_ok(Host& host) {
        for (const auto& s : host.impl_->scripts) {
            if (s->folder != "clean" || !s->L) continue;
            if (lua_gethook(s->L) != nullptr || s->expired) return false;
            host.impl_->watchdog.arm(*s, std::chrono::milliseconds(50));
            std::this_thread::sleep_for(std::chrono::milliseconds(85));
            const bool survived_short_stall = !s->expired && (lua_gethook(s->L) == nullptr);
            std::this_thread::sleep_for(std::chrono::milliseconds(480));
            const bool tripped_hard_cap = s->expired && (lua_gethook(s->L) != nullptr);
            host.impl_->watchdog.disarm();
            s->expired = false;
            return survived_short_stall && tripped_hard_cap;
        }
        return false;
    }
    static bool set_paused(Host& host, std::string_view folder, bool pause) {
        for (const auto& s : host.impl_->scripts) {
            if (s && s->folder == folder) {
                host.impl_->set_script_paused(*s, pause);
                return true;
            }
        }
        return false;
    }
};
}
struct Fake {
    struct Subscription { uint32_t event; bsx_event_fn fn; void* user; bool active = true; };
    struct Deferred { void (*fn)(void*); void* user; };
    std::vector<std::shared_ptr<Subscription>> subscriptions;
    std::vector<Deferred> deferred;
    std::recursive_mutex gate;
    std::vector<std::string> logs;
    std::vector<std::string> statuses;
    std::map<std::string, int32_t> settings;
    std::map<std::string, std::string> strings;
    std::map<std::string, void*> services;
    unsigned unsubscribe_calls = 0, defer_calls = 0;
    bool fail_defer = false;
    static Fake* current;
    uint32_t unavailable = 0;
    bool fire_on_subscribe = false;
    bsx_interface api{sizeof(bsx_interface), BSX_API_VERSION, "fake", reinterpret_cast<bsx_plugin*>(this), "unused",
        [](bsx_plugin* p, bsx_log_level, const char* s) { reinterpret_cast<Fake*>(p)->logs.emplace_back(s); },
        [](bsx_plugin* p, uint32_t event, bsx_event_fn fn, void* user) {
            auto& fake = *reinterpret_cast<Fake*>(p);
            if (event == fake.unavailable) return BSX_E_UNAVAILABLE;
            fake.subscriptions.push_back(std::make_shared<Subscription>(Subscription{event, fn, user}));
            if (fake.fire_on_subscribe && event == BSX_EVENT_EQUIP) {
                bsx_equip_event e{sizeof(e), nullptr, 1, 2, 7}; fn(event, &e, user);
            }
            return BSX_OK;
        }, nullptr, nullptr, [](const char* name) { return std::string(name) == "Present" ? 1 : 0; },
        [](bsx_plugin* p, uint32_t event, bsx_event_fn fn) {
            auto& f = *reinterpret_cast<Fake*>(p);
            std::lock_guard<std::recursive_mutex> lock(f.gate);
            ++f.unsubscribe_calls;
            const auto before = f.subscriptions.size();
            f.subscriptions.erase(std::remove_if(f.subscriptions.begin(), f.subscriptions.end(), [&](const auto& s) {
                if (s->event != event || s->fn != fn) return false;
                s->active = false; return true;
            }), f.subscriptions.end());
            return before == f.subscriptions.size() ? BSX_E_NOT_FOUND : BSX_OK;
        },
        [](bsx_plugin* p, void (*fn)(void*), void* user) {
            auto& f = *reinterpret_cast<Fake*>(p); ++f.defer_calls;
            if (f.fail_defer) return BSX_E_UNAVAILABLE;
            f.deferred.push_back({fn, user}); return BSX_OK;
        },
        [](bsx_plugin* p, const char* section, const char* key, int32_t fallback) {
            auto& f = *reinterpret_cast<Fake*>(p);
            const auto lookup = std::string(section) == "Lua" ? std::string(key) : std::string(section) + "/" + key;
            const auto found = f.settings.find(lookup); return found == f.settings.end() ? fallback : found->second;
        }, [](bsx_plugin* p, const char* section, const char* key, const char* fallback, char* out, size_t capacity) {
            const auto& config_strings = reinterpret_cast<Fake*>(p)->strings;
            const auto found = config_strings.find(std::string(section) + "/" + key);
            const auto text = found == config_strings.end() ? (fallback ? fallback : "") : found->second.c_str();
            const auto length = std::strlen(text);
            if (out && capacity) {
                const auto copied = (std::min)(length, capacity - 1);
                if (copied) std::memcpy(out, text, copied);
                out[copied] = 0;
            }
            return length + 1;
        },
        [](bsx_plugin* p, const char* text) { reinterpret_cast<Fake*>(p)->statuses.emplace_back(text); },
        [](bsx_plugin* p, const char* name, void* value) {
            reinterpret_cast<Fake*>(p)->services[name] = value; return BSX_OK;
        },
        [](const char* name) -> void* { const auto it = current->services.find(name); return it == current->services.end() ? nullptr : it->second; }};
    Fake() { current = this; }
    ~Fake() { current = nullptr; }
    void send(uint32_t event, const void* data = nullptr) {
        std::lock_guard<std::recursive_mutex> lock(gate);
        const auto snapshot = subscriptions;
        if (event == BSX_EVENT_FRAME) {
            auto work = std::move(deferred); deferred.clear();
            for (const auto& w : work) w.fn(w.user);
        }
        for (const auto& s : snapshot) if (s->active && s->event == event) s->fn(event, data, s->user);
    }
    void frame(uint64_t number = 1) { bsx_frame_event e{sizeof(e), number}; send(BSX_EVENT_FRAME, &e); }
    bool logged(const std::string& needle) const {
        return std::any_of(logs.begin(), logs.end(), [&](const auto& s) { return s.find(needle) != std::string::npos; });
    }
};
Fake* Fake::current = nullptr;
void put(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary); out << text; CHECK(bool(out));
}
const std::string manifest = R"({"name":"Test","version":"1.0.0","lua_api":1,"native":false})";
void script(const fs::path& root, const std::string& name, const std::string& source, const std::string& json = manifest) {
    put(root / name / "script.json", json); put(root / name / "main.lua", source);
}
void on(const Host& host, std::size_t count = 1) {
    const auto statuses = host.status(); CHECK(statuses.size() == count);
    for (const auto& s : statuses) {
        if (s.state != "on") std::cerr << s.folder << ": " << s.state << '\n';
        CHECK(s.state == "on");
    }
}
void off(const Host& host, const std::string& reason) {
    const auto statuses = host.status(); CHECK(statuses.size() == 1);
    std::cout << statuses[0].folder << ": " << statuses[0].state << ", " << statuses[0].last_callback_ms
        << " ms, peak " << statuses[0].peak_memory << " bytes\n";
    CHECK(statuses[0].state.find("off: ") == 0);
    CHECK(statuses[0].state.find(reason) != std::string::npos);
}
void sandbox(const fs::path& root) {
    script(root, "safe", R"lua(
        for _, name in ipairs({'io','debug','ffi','jit','package','dofile','loadfile',
            'getfenv','setfenv','collectgarbage','gcinfo','newproxy','module','print'}) do
            assert(_G[name] == nil, name)
        end
        for _, name in ipairs({'execute','remove','rename','getenv','setlocale','tmpname','exit','date','difftime'}) do
            assert(os[name] == nil, 'os.' .. name)
        end
        assert(type(os.clock()) == 'number' and type(os.time()) == 'number')
        assert(not pcall(os.time, {}))
        assert(string.dump == nil and getmetatable('').__index.dump == nil)
        assert(string.gsub ~= nil and string.gmatch ~= nil and string.match ~= nil and string.format ~= nil)
        -- Patterns are bounded by subject length and repeated items, so no call runs long.
        assert(string.match('key = value', '^(%w+)%s*=%s*(.-)$') == 'key')
        assert(select(2, string.match('key = value', '^(%w+)%s*=%s*(.-)$')) == 'value')
        assert(('a,b,,c'):gsub(',', ';') == 'a;b;;c')
        local parts = {} for w in ('one two  three'):gmatch('%S+') do parts[#parts + 1] = w end
        assert(#parts == 3 and parts[3] == 'three')
        assert(string.gsub('abc', '%w', {a = 'A'}) == 'Abc')
        assert(string.gsub('abc', '%w', function(c) return c:upper() end) == 'ABC')
        assert(string.find('x=1', '=%d') == 2)
        assert(not pcall(string.match, string.rep('a', 300), 'a*a*a*b'))
        assert(not pcall(string.gsub, string.rep('a', 4097), 'a', 'b'))
        assert(not pcall(string.match, 'abc', string.rep('a', 257)))
        assert(not pcall(string.gsub, string.rep('a', 4000), '.', string.rep('%0', 1000)))
        assert(not pcall(string.gsub, 'abc', '%w', true))
        assert(not pcall(string.match, string.rep('ab', 1000), '(a)(b)%1%2.*%1'))
        assert(table.sort ~= nil and table.maxn == nil and table.foreach == nil)
        assert(load('return io, package, debug, ffi')() == nil)
        assert(load('return 6*7')() == 42 and loadstring('return 9')() == 9)
        assert(load('\27LJ\2\0') == nil and loadstring('\27Lua') == nil)
        local binary = bsx.fs.read('real.ljbc')
        assert(load(binary) == nil and loadstring(binary) == nil)
        assert(not pcall(load, function() return 'return 1' end))
        assert(not pcall(load, '\27LJ', 'bytecode', 'b'))
        assert(not pcall(string.rep, 'x', 65537))
        assert(not pcall(string.rep, '', 1e300))
        assert(not pcall(string.rep, 'a', 32769, ':'))
        assert(not pcall(function() return ('x'):rep(65537) end))
        assert(string.find('aaaa', 'a*a*a*b') == nil)       -- short: allowed
        assert(not pcall(string.find, string.rep('a', 300), 'a*a*a*b'))
        assert(not pcall(string.find, string.rep('a', 300), '[%][]*[%][]*[%][]*b'))
        assert(not pcall(string.find, string.rep('a', 300), '%f[%][]a*a*a*b'))
        assert(not pcall(string.find, string.rep('x', 4097), 'x', 1, true))
        assert(string.find('abc','b',1,true) == 2)
        assert(not pcall(string.byte, string.rep('x', 2000), 1, 2000))
        assert(not pcall(table.concat, {string.rep('x', 40000), string.rep('x', 40000)}))
        assert(not pcall(unpack, {}, 1, 1e9))
        assert(not pcall(table.insert, {}, 1e9, 1))
        assert(string.rep('a', 3, '-') == 'a-a-a')
        assert(table.concat({'a','b'}, ':') == 'a:b')
        local ok, why = xpcall(function() error('ordinary') end, function(e) return 'handled' end)
        assert(not ok and why == 'handled')
        local ok, a, b = xpcall(function() return 1, 2 end, function() error('unexpected') end)
        assert(ok and a == 1 and b == 2)
        local ok = coroutine.resume(coroutine.create(function() assert(io == nil); return 42 end))
        assert(ok)
        -- require loads modules from the script's own folder, once.
        local util = require('util')
        assert(util.twice(21) == 42 and require('util') == util and require('lib.Shapes').name == 'shapes')
        assert(require('empty') == true)
        assert(not pcall(require, 'missing') and not pcall(require, '../x') and not pcall(require, 'a/b'))
        assert(not pcall(require, 'main') and not pcall(require, 'data.code') and not pcall(require, 'ffi'))
        assert(not pcall(require, 'loop') and not pcall(require, 'broken'))
        assert(io == nil and util.sees_io == false)
        bsx.log('sandbox passed')
    )lua");
    put(root / "safe/util.lua", "local M = {sees_io = io ~= nil}\nfunction M.twice(x) return 2 * x end\nreturn M\n");
    put(root / "safe/lib/shapes.lua", "return {name = 'shapes'}\n");
    put(root / "safe/empty.lua", "local x = 1\n");
    put(root / "safe/loop.lua", "return require('loop')\n");
    put(root / "safe/broken.lua", "return (\n");
    put(root / "safe/data/code.lua", "return 1\n");
    // A real bytecode chunk, produced with this engine in a separate trusted state.
    auto* trusted = luaL_newstate(); CHECK(trusted);
    CHECK(luaL_loadstring(trusted, "return 42") == 0);
    std::string bytecode;
    CHECK(lua_dump(trusted, [](lua_State*, const void* p, size_t n, void* out) {
        static_cast<std::string*>(out)->append(static_cast<const char*>(p), n); return 0;
    }, &bytecode) == 0);
    lua_close(trusted);
    put(root / "safe/data/real.ljbc", bytecode);
    // The script's start reads seven files and runs every refused pattern in one callback. On a busy runner that
    // can pass the default 50 ms ("callback time limit exceeded", CI on main 2026-11-21); this test is about
    // the sandbox, not the time limit (timeout_* test that).
    Limits limits; limits.callback_time = std::chrono::seconds(2);
    Fake fake; Host host(fake.api, root, {}, limits); CHECK(host.start()); fake.frame(); on(host);
    CHECK(fake.logged("sandbox passed"));
    const auto binary_root = root / "binary-case";
    script(binary_root, "binary", bytecode);
    Fake f2; Host h2(f2.api, binary_root); CHECK(h2.start()); f2.frame(); off(h2, "wrong mode");
}
// Create a directory junction without requiring the symlink privilege.
void junction(const fs::path& path, const fs::path& target) {
    fs::create_directory(path);
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    CHECK(h != INVALID_HANDLE_VALUE);
    struct MountPoint {
        DWORD tag; WORD bytes, reserved, substitute_offset, substitute_bytes, print_offset, print_bytes;
        wchar_t names[2048];
    } buffer{};
    const std::wstring substitute = L"\\??\\" + fs::absolute(target).wstring();
    const std::wstring print = fs::absolute(target).wstring();
    buffer.tag = IO_REPARSE_TAG_MOUNT_POINT;
    buffer.substitute_bytes = static_cast<WORD>(substitute.size() * 2);
    buffer.print_offset = static_cast<WORD>((substitute.size() + 1) * 2);
    buffer.print_bytes = static_cast<WORD>(print.size() * 2);
    std::copy(substitute.begin(), substitute.end(), buffer.names);
    std::copy(print.begin(), print.end(), buffer.names + substitute.size() + 1);
    buffer.bytes = static_cast<WORD>(8 + buffer.print_offset + buffer.print_bytes + 2);
    DWORD returned;
    const bool ok = DeviceIoControl(h, FSCTL_SET_REPARSE_POINT, &buffer, buffer.bytes + 8,
        nullptr, 0, &returned, nullptr) != 0;
    CloseHandle(h); CHECK(ok);
}
void filesystem(const fs::path& root) {
    script(root, "files", R"lua(
        for _, path in ipairs({'../secret', 'a/../../secret', '/absolute', '\\absolute', 'C:/file',
            'C:file', 'file:ads', 'NUL', 'nul.txt', 'NUL .txt', 'CON', 'CONIN$', 'AUX.log', 'COM1', 'lPt9.txt',
            [[\\?\C:\file]], 'trailing.', 'trailing ', 'a//b', './a', 'a/./b', 'a\\..\\b',
            'a\0b', 'COM\194\185'}) do
            assert(not pcall(bsx.fs.read, path), path)
            assert(not pcall(bsx.fs.write, path, 'escape'), path)
        end
        assert(bsx.fs.write('ok.txt', string.rep('a', 128)))
        assert(#bsx.fs.read('ok.txt') == 128)
        assert(bsx.fs.write('ok.txt', 'short'))
        assert(bsx.fs.read('ok.txt') == 'short')
        assert(bsx.fs.write('nested/ok.txt', string.rep('b', 200)))
        assert(not pcall(bsx.fs.write, 'excess.txt', string.rep('c', 100)))
        assert(bsx.fs.read('nested/ok.txt') == string.rep('b', 200))
        bsx.on('frame', function(e)
            if e.frame == 2 then
                for _, path in ipairs({'link/secret', 'hard.txt'}) do
                    assert(not pcall(bsx.fs.read, path))
                    assert(not pcall(bsx.fs.write, path, 'changed'))
                end
            end
        end)
    )lua");
    // Clean store tests, then inject hostile entries after startup (they must fail closed).
    fs::create_directories(root / "files/data/nested");
    // The script's start does ~50 refused and 6 real file calls in one callback. Real-time antivirus scans each
    // new file, so on a busy runner (or a fresh runner account) that can pass the default 50 ms; this test is
    // about the path rules, not the time limit (timeout_* test that).
    Limits limits; limits.disk_bytes = 256; limits.callback_time = std::chrono::seconds(2);
    Fake fake; Host host(fake.api, root, {}, limits); CHECK(host.start()); fake.frame(); on(host);
    const auto outside = root / "outside";
    put(outside / "secret", "untouched");
    junction(root / "files/data/link", outside);
    CHECK(CreateHardLinkW((root / "files/data/hard.txt").c_str(), (outside / "secret").c_str(), nullptr));
    fake.frame(2); on(host);
    bool rejected = false;
    try { Directory data(root / "files/data"); data.read("link/secret", 1024); } catch (...) { rejected = true; }
    CHECK(rejected);
    // Remove only the junction itself, never walk through it.
    CHECK(RemoveDirectoryW((root / "files/data/link").c_str()));
    rejected = false;
    try { Directory data(root / "files/data"); data.write("hard.txt", "changed", 256); } catch (...) { rejected = true; }
    CHECK(rejected);
    CHECK(DeleteFileW((root / "files/data/hard.txt").c_str()));
    CHECK(Directory(outside).read("secret", 1024) == "untouched");
    junction(root / "junction-script", root / "files");
    Fake f2; Host h2(f2.api, root, {}, limits); CHECK(h2.start()); f2.frame();
    const auto status = h2.status();
    CHECK(std::any_of(status.begin(), status.end(), [](const auto& s) { return s.folder == "junction-script" && s.state.find("off: ") == 0; }));
    CHECK(RemoveDirectoryW((root / "junction-script").c_str()));
    // Native Windows must keep rejecting IO_REPARSE_TAG_MOUNT_POINT ancestors above
    // the sandbox root (with or without a trailing separator); only Wine allows them.
    const auto mount_target = root / "mount-target";
    put(mount_target / "nested/note.txt", "ok");
    junction(root / "mount-ancestor", mount_target);
    rejected = false;
    try { Directory via_mount(root / "mount-ancestor/nested"); } catch (...) { rejected = true; }
    CHECK(rejected);
    rejected = false;
    try { Directory via_mount_slash(fs::path((root / "mount-ancestor/nested").wstring() + L"\\")); }
    catch (...) { rejected = true; }
    CHECK(rejected);
    CHECK(RemoveDirectoryW((root / "mount-ancestor").c_str()));
    // A normal directory with a trailing separator still validates cleanly.
    CHECK(Directory(fs::path((mount_target / "nested").wstring() + L"\\")).read("note.txt", 64) == "ok");
}
void memory(const fs::path& root) {
    script(root, "memory", R"lua(local t = {}; for i=1,100000 do t[i] = string.rep('x',4096)..i end)lua");
    Limits limits; limits.callback_time = std::chrono::seconds(2);
    Fake fake; Host host(fake.api, root, {}, limits); CHECK(host.start()); fake.frame(); off(host, "memory cap");
    CHECK(host.status()[0].peak_memory <= 64 * 1024 * 1024);
    CHECK(host.status()[0].peak_memory > 60 * 1024 * 1024);
    CHECK(host.status()[0].error_count == 1 && host.status()[0].last_error.find("memory cap") != std::string::npos);
}
void timeout(const fs::path& root, bool jit) {
    script(root, "loop", R"lua(
        local function hot(n) local sum=0; for i=1,n do sum=sum+i end; return sum end
        assert(hot(10000) > 0)
        bsx.on('frame', function(e) if e.frame == 2 then hot(1e300) end end)
    )lua");
    Limits limits; limits.enable_jit = jit; limits.callback_time = std::chrono::milliseconds(50);
    Fake fake; Host host(fake.api, root, {}, limits); CHECK(host.start()); fake.frame(); on(host);
    const auto compiled = HostTestAccess::compiled(host);
    std::cout << "JIT enabled=" << jit << ", compiled trace before loop=" << compiled << '\n';
    CHECK(compiled == jit);
    const auto start = Clock::now(); fake.frame(2);
    const auto elapsed = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    off(host, "time limit"); CHECK(elapsed >= 40 && elapsed < 1000);
    CHECK(host.status()[0].error_count == 1 && fake.logged("disabled until reload"));
    // Persistent hook: protected calls and coroutine resumes cannot swallow it.
    for (const auto& [name, source] : std::vector<std::pair<std::string, std::string>>{
        {"pcall", "while true do pcall(function() while true do end end) end"},
        {"xpcall", "xpcall(function() while true do end end, function() while true do end end)"},
        {"handler", "xpcall(function() error('normal') end, function() while true do end end)"},
        {"coroutine", "coroutine.wrap(function() while true do end end)()"}}) {
        const auto sub = root / ("case-" + name);
        script(sub, name, source);
        Fake f; Host h(f.api, sub, {}, limits); CHECK(h.start()); f.frame(); off(h, "time limit");
    }
    // Watchdog::HostPause prevents slow host calls from tripping the Lua callback timeout,
    // and queued events remain isolated per script up to the per-script 256-entry cap.
    {
        const auto pause_dir = root / "host-pause";
        script(pause_dir, "spam", "bsx.on('save_loaded', function() end)");
        script(pause_dir, "clean", "bsx.on('save_loaded', function() bsx.log('clean_event_ran') end)");
        Fake f; Limits pause_limits; pause_limits.callback_time = std::chrono::milliseconds(50);
        Host h(f.api, pause_dir, {}, pause_limits); CHECK(h.start()); f.frame(); on(h, 2);
        CHECK(HostTestAccess::watchdog_host_pause_ok(h));
        CHECK(HostTestAccess::watchdog_preemption_tolerance_ok(h));
        bsx_save_loaded_event ev{sizeof(ev), 1, 0, 0, nullptr};
        for (int i = 0; i < 300; ++i) f.send(BSX_EVENT_SAVE_LOADED, &ev);
        f.frame(2);
        CHECK(f.logged("clean_event_ran"));
    }
}
void isolation(const fs::path& root) {
    script(root, "bad", "bsx.after(0,function() bsx.log('must not run') end); bsx.on('frame',function() error('broken') end)");
    script(root, "good", "assert(secret == nil); bsx.on('frame',function() bsx.log('healthy') end)");
    script(root, "syntax", "this is not Lua!");
    Fake fake; Host host(fake.api, root); CHECK(host.start()); fake.frame(); fake.frame(2);
    CHECK(host.status().size() == 3);
    CHECK(host.status()[0].state.find("broken") != std::string::npos);
    CHECK(host.status()[1].state == "on"); CHECK(host.status()[2].state.find("off: ") == 0);
    CHECK(fake.logged("healthy")); CHECK(!fake.logged("must not run"));
}
void manifests(const fs::path& root) {
    const auto callback = +[](void*, const std::vector<std::string>& ids) {
        for (const auto& name : ids) if (name != "Game::Update") return name;
        return std::string{};
    };
    script(root, "missing", "bsx.log('must not run')", R"({"name":"Missing","version":"1","needs_ids":["Missing::ID"]})");
    script(root, "plugin", "bsx.log('must not run')", R"({"name":"Missing","version":"1","needs_plugins":["Absent"]})");
    script(root, "pack", "bsx.log('must not run')", R"({"name":"Pack","version":"1","packs":["pack.json"]})");
    put(root / "pack/pack.json", "{}");
    script(root, "pack_missing", "bsx.log('must not run')", R"({"name":"Pack","version":"1","packs":["missing.pack"]})");
    script(root, "pack_ok", "bsx.log('pack requirement met')", R"({"name":"Pack","version":"1","packs":["ok.pack"]})");
    put(root / "pack_ok/ok.pack", "{}");
    script(root, "present", "bsx.log('requirements met')", R"({"name":"Present","version":"1","needs_ids":["Game::Update"],"needs_plugins":["Present"]})");
    script(root, "native", "bsx.log('must not run')", R"({"name":"Native","version":"1","native":true})");
    script(root, "duplicate", "bsx.log('must not run')", R"({"name":"Dup","version":"1","needs_ids":[],"needs_ids":["Missing::ID"]})");
    script(root, "future", "bsx.log('must not run')", R"({"name":"Future","version":"1","lua_api":11})");
    script(root, "escape", "bsx.log('must not run')", R"({"name":"Escape","version":"1","packs":["../pack.json"]})");
    auto load_pack = +[](void*, std::string_view, const fs::path& path) -> PackResults {
        if (path.filename() != "ok.pack") throw std::runtime_error("bad pack");
        return {};
    };
    Fake fake; Host host(fake.api, root, {nullptr, callback, nullptr, load_pack}); CHECK(host.start());
    CHECK(host.status().empty()); CHECK(fake.logs.empty()); fake.frame();
    CHECK(host.status().size() == 10); CHECK(!fake.logged("must not run"));
    CHECK(fake.logged("off: needs Missing::ID")); CHECK(fake.logged("off: needs plugin Absent"));
    CHECK(fake.logged("off: needs site pack pack.json")); CHECK(fake.logged("requirements met"));
    CHECK(fake.logged("off: needs site pack missing.pack")); CHECK(fake.logged("pack requirement met"));
    for (const auto& bad : {R"({"name":"x","version":"1"} trailing)", R"({"name":"x","version":"1","needs_ids":"x"})",
        R"({"name":"x","version":"1","native":null})", R"({"name":"x","version":"1","unknown":[]})"}) {
        bool rejected = false; try { parse_manifest(bad); } catch (...) { rejected = true; } CHECK(rejected);
    }
}
void diagnostics(const fs::path& root) {
    CHECK(changes_fingerprint({{"main.lua", "return 1\r\n"}, {"script.json", "{}"}}) ==
        "a9577186dcf30c26ab82676777e24b512a6c3d6a5a21b014bd8c51ffbd92964b");
    // A top-level settings.ini is the player's data and leaves the approval hash unchanged.
    CHECK(changes_fingerprint({{"main.lua", "return 1\r\n"}, {"script.json", "{}"}, {"Settings.ini", "[x]\ny=1\n"}}) ==
        "a9577186dcf30c26ab82676777e24b512a6c3d6a5a21b014bd8c51ffbd92964b");
    CHECK(changes_fingerprint({{"main.lua", "return 1\r\n"}, {"script.json", "{}"}, {"sub/settings.ini", "x"}}) !=
        "a9577186dcf30c26ab82676777e24b512a6c3d6a5a21b014bd8c51ffbd92964b");
    script(root, "broken", "local function inner() error('test failure') end\nlocal function outer() inner() end\nbsx.on('frame', outer)");
    script(root, "good", "bsx.on('frame', function() bsx.log('still on') end)");
    Fake fake; Limits limits; limits.hot_reload = false;
    Host host(fake.api, root, {}, limits); CHECK(host.start());
    auto* service = host.script_status_service(); uint32_t count = 99;
    CHECK(service->count(service->context, &count) == BSX_E_UNAVAILABLE && count == 0);
    fake.frame();
    CHECK(host.status()[0].error_count == 1);
    CHECK(host.status()[0].last_error.find("main.lua:1") != std::string::npos);
    CHECK(host.status()[0].last_error.find("stack traceback:") != std::string::npos);
    CHECK(fake.logged("disabled until reload")); CHECK(fake.logged("still on"));
    CHECK(service->count(service->context, &count) == BSX_OK && count == 2);
    bsx_status_row_v1 row{}; CHECK(service->at(service->context, 0, &row) == BSX_OK);
    CHECK(std::string(row.file) == "scripts/broken");
    CHECK(std::string(row.status).find("errors=1; last error:") == 0);
    put(root / "broken/main.lua", "bsx.log('reloaded exactly one')");
    auto* console = host.console_service();
    const std::string request = ":reload broken";
    CHECK(console->submit(console->context, request.data(), request.size()) == 1);
    fake.frame(); on(host, 2); CHECK(fake.logged("reloaded exactly one"));
    CHECK(host.status()[0].error_count == 1); // survives a successful reload
    CHECK(host.status()[1].error_count == 0);
    put(root / "broken/main.lua", "not valid Lua !");
    CHECK(console->submit(console->context, request.data(), request.size()) == 1);
    fake.frame(); CHECK(host.status()[0].error_count == 2);
    CHECK(host.status()[0].last_error.find("main.lua:1") != std::string::npos);
    try { parse_manifest(R"({"name":"x","version":"1","need_ids":[]})"); CHECK(false); }
    catch (const std::exception& e) { CHECK(std::string(e.what()).find("nearest valid key is 'needs_ids'") != std::string::npos); }
    try { parse_manifest(R"({"name":"x","version":"1","changes":1})"); CHECK(false); }
    catch (const std::exception& e) { CHECK(std::string(e.what()).find("expected boolean true or false") != std::string::npos); }
    for (const std::string tier : {"Native", "Changes"}) {
        const auto sub = root / tier;
        const auto key = tier == "Native" ? "native" : "changes";
        script(sub, "approved", "bsx.log('original snapshot')", "{\"name\":\"Approved\",\"version\":\"1\",\"lua_api\":3,\"" +
            std::string(key) + "\":true}");
        Fake f;
        f.settings[tier + "/approved"] = 1;
        f.strings[tier + ".SHA256/approved"] = changes_fingerprint(Directory(sub / "approved").changes_snapshot());
        Host h(f.api, sub, {}, limits); CHECK(h.start()); f.frame();
        CHECK(h.status()[0].state.find("on") == 0);
        put(sub / "approved/main.lua", "bsx.log('replacement snapshot')");
        auto* c = h.console_service(); const std::string reload = ":reload approved";
        CHECK(c->submit(c->context, reload.data(), reload.size()) == 1);
        f.frame();
        if (tier == "Native") {
            off(h, "native tier not approved"); CHECK(!f.logged("replacement snapshot"));
        } else {
            CHECK(h.status()[0].state.find("on (read-only:") == 0);
            CHECK(f.logged("replacement snapshot"));
        }
        CHECK(h.status()[0].error_count == 0);
    }
    const auto both = root / "both";
    script(both, "waiting", "error('must not execute')",
        R"({"name":"Waiting","version":"1","lua_api":3,"native":true,"changes":true})");
    Fake waiting; Host pending(waiting.api, both, {}, limits); CHECK(pending.start()); waiting.frame();
    auto* pending_service = pending.script_status_service();
    CHECK(pending_service->at(pending_service->context, 0, &row) == BSX_OK);
    CHECK(std::string(row.reason).find("[Native]\nwaiting=1\n[Native.SHA256]") != std::string::npos);
    CHECK(std::string(row.reason).find("[Changes]\nwaiting=1\n[Changes.SHA256]") != std::string::npos);
    CHECK(pending.status()[0].error_count == 0);
}
void lifecycle(const fs::path& root) {
    script(root, "events", R"lua(
        local count, equips=0, 0
        bsx.on('equip',function(e) equips=equips+1; assert(e.equipment==nil and e.actor==nil); assert(e.tag==7); bsx.log('copied equip') end)
        bsx.on('save_loaded',function(e) assert(e.actor==nil and e.key=='18446744073709551615'); bsx.log('copied save') end)
        local function tick() count=count+1; bsx.log('timer '..count); bsx.after(0,tick) end
        bsx.after(0,tick)
        for i=1,100 do bsx.log('rate-limited') end
        bsx.on('frame',function(e)
            assert(e.frame>0)
            if e.frame==1 then assert(equips==0) elseif e.frame==2 then assert(equips==2) end
        end)
    )lua");
    Fake fake; fake.fire_on_subscribe = true;
    Host host(fake.api, root); CHECK(host.start()); CHECK(host.status().empty());
    fake.frame(); on(host);
    CHECK(std::count_if(fake.logs.begin(), fake.logs.end(), [](const auto& s) { return s.find("rate-limited") != std::string::npos; }) == 10);
    std::this_thread::sleep_for(std::chrono::milliseconds(1050)); // exercise rate-window reset
    std::thread worker([&] {
        bsx_equip_event e{sizeof(e), reinterpret_cast<void*>(0x1234), 1, 2, 7}; fake.send(BSX_EVENT_EQUIP, &e); e.tag = 99;
        bsx_save_loaded_event s{sizeof(s), 0, 1, UINT64_MAX, reinterpret_cast<void*>(0x1234)}; fake.send(BSX_EVENT_SAVE_LOADED, &s);
        fake.frame(999); // wrong thread must not run Lua or drain the queue
    }); worker.join();
    CHECK(!fake.logged("copied equip")); fake.frame(2); on(host);
    CHECK(fake.logged("copied equip") && fake.logged("copied save"));
    CHECK(fake.logged("timer 1") && !fake.logged("timer 2"));
    fake.frame(3); CHECK(fake.logged("timer 2"));
    // The timer is already in BSX's deferred batch when the pause begins.
    CHECK(HostTestAccess::set_paused(host, "events", true));
    fake.frame(4); fake.frame(5);
    CHECK(!fake.logged("timer 3") && HostTestAccess::timers(host) == 1);
    CHECK(HostTestAccess::set_paused(host, "events", false));
    fake.frame(6); fake.frame(7);
    CHECK(fake.logged("timer 3") && !fake.logged("timer 4"));
    const auto failroot = root / "failcase";
    script(failroot, "unavailable", "bsx.on('equip',function() end)");
    Fake failed; failed.unavailable = BSX_EVENT_EQUIP;
    Host h2(failed.api, failroot); CHECK(h2.start()); failed.frame(); off(h2, "unavailable");
    Fake old; old.api.unsubscribe = nullptr;
    Host unsupported(old.api, failroot); CHECK(!unsupported.start() && old.subscriptions.empty());
}
void modules(const fs::path& root) {
    uint8_t byte = 231;
    uint32_t word = UINT32_MAX;
    uint64_t wide = UINT64_MAX;
    float real = 1.25f;
    auto pointer = reinterpret_cast<std::uintptr_t>(&byte);
    struct Data { std::map<std::string, Address, std::less<>> entries; unsigned calls = 0; } data{
        {{"Test::Byte", {reinterpret_cast<std::uintptr_t>(&byte), "verified"}},
         {"Test::Word", {reinterpret_cast<std::uintptr_t>(&word), "resolved"}},
         {"Test::Wide", {reinterpret_cast<std::uintptr_t>(&wide), "scanned"}},
         {"Test::Float", {reinterpret_cast<std::uintptr_t>(&real), "verified"}},
         {"Test::Pointer", {reinterpret_cast<std::uintptr_t>(&pointer), "verified"}},
         {"Test::Lost", {0, "unresolved"}}}};
    Requirements requirements{&data,
        [](void*, const auto&) { return std::string{}; },
        [](void* user, std::string_view name) {
            auto& d = *static_cast<Data*>(user); ++d.calls;
            const auto it = d.entries.find(name); CHECK(it != d.entries.end()); return it->second;
        },
        [](void* user, std::string_view bytes, const fs::path& path) -> PackResults {
            CHECK(bytes == "checked pack bytes" && path.filename() == "demo.cdal");
            // File cannot be replaced between the checked read and adapter use.
            CHECK(!DeleteFileW(path.c_str()));
            return {{"Demo::Byte", static_cast<Data*>(user)->entries.at("Test::Byte")}, {"Demo::Missing", {0, "unresolved"}}};
        }};
    script(root, "modules", R"lua(
        assert(mem == bsx.mem and config == bsx.config)
        local missing, why = cdal.address('Unlisted::ID')
        assert(missing == nil and string.find(why, 'not listed', 1, true))
        assert(cdal.status('Unlisted::ID') == nil)
        assert(not pcall(cdal.address, 'Test::Byte\0suffix'))
        assert(cdal.status('Test::Byte') == 'verified')
        assert(cdal.address('Test::Lost') == nil)
        assert(mem.read_u8(cdal.address('Test::Byte')) == 231)
        assert(mem.read_u32(cdal.address('Test::Word')) == 4294967295)
        assert(mem.read_u64(cdal.address('Test::Wide')) == '18446744073709551615')
        assert(mem.read_f32(cdal.address('Test::Float')) == 1.25)
        assert(mem.read_ptr(cdal.address('Test::Pointer')) == cdal.address('Test::Byte'))
        for _, name in ipairs({'read_u8','read_u32','read_u64','read_f32','read_ptr'}) do
            assert(mem[name](1) == nil)
            assert(mem[name](0) == nil)
            assert(mem[name](-1) == nil)
            assert(mem[name](1.5) == nil)
            assert(mem[name](1e100) == nil)
            assert(mem[name]('123') == nil)
        end
        assert(mem.write == nil and mem.write_u32 == nil and ffi == nil and type(require) == 'function')
        assert(cdal.pack('not-declared.cdal') == nil)
        local pack = assert(cdal.pack('demo.cdal'))
        assert(mem.read_u8(pack:address('Demo::Byte')) == 231)
        assert(pack:status('Demo::Byte') == 'verified')
        assert(pack:address('Demo::Missing') == nil and pack:status('Demo::Missing') == 'unresolved')
        assert(pack:address('Not::Here') == nil and pack.write == nil)
        bsx.log('modules passed')
    )lua", R"({"name":"Modules","version":"1","needs_ids":["Test::Byte","Test::Word","Test::Wide","Test::Float","Test::Pointer","Test::Lost"],"packs":["demo.cdal"]})");
    put(root / "modules/demo.cdal", "checked pack bytes");
    Fake fake; Host host(fake.api, root, requirements); CHECK(host.start()); fake.frame(); on(host);
    CHECK(fake.logged("modules passed") && data.calls == 8);
    SYSTEM_INFO system{}; GetSystemInfo(&system);
    auto* pages = static_cast<unsigned char*>(VirtualAlloc(nullptr, system.dwPageSize * 2, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    CHECK(pages);
    DWORD old = 0; CHECK(VirtualProtect(pages + system.dwPageSize, system.dwPageSize, PAGE_NOACCESS, &old));
    uint64_t result = 0;
    CHECK(guarded_read(reinterpret_cast<std::uintptr_t>(pages), &result, sizeof result));
    CHECK(!guarded_read(reinterpret_cast<std::uintptr_t>(pages + system.dwPageSize - 4), &result, sizeof result));
    CHECK(VirtualProtect(pages, system.dwPageSize, PAGE_READWRITE | PAGE_GUARD, &old));
    CHECK(!guarded_read(reinterpret_cast<std::uintptr_t>(pages), &result, 1));
    CHECK(!guarded_read(UINTPTR_MAX - 3, &result, sizeof result));
    CHECK(VirtualFree(pages, 0, MEM_RELEASE));
}
// Lua API 2: cdal.value and the game helpers walk declared IDs over fake objects.
void game(const fs::path& root) {
    std::uintptr_t vtable[1] = {0x1234}, other_vtable[1] = {0x5678};
    std::uintptr_t container[4] = {}, equipment[4] = {}, status[8] = {}, table[16] = {}, actor[16] = {};
    std::uintptr_t manager[16] = {}, world[8] = {}, global = 0, wrong_actor[16] = {}, wrong_table[16] = {};
    std::uintptr_t blank[16] = {};  // an object whose Actor::Components member is null
    auto at = [](const void* p) { return reinterpret_cast<std::uintptr_t>(p); };
    equipment[0] = at(vtable);
    status[3] = at(container);                      // StatContainer 0x18
    table[0x38 / 8] = at(equipment); table[0x20 / 8] = at(status);
    actor[0x68 / 8] = at(table);
    manager[0x50 / 8] = at(actor);
    world[0x30 / 8] = at(manager);
    wrong_table[0x38 / 8] = at(other_vtable);       // its "component" starts with the wrong vtable
    wrong_actor[0x68 / 8] = at(wrong_table);
    struct Data { std::map<std::string, Address, std::less<>> addresses; std::map<std::string, Value, std::less<>> values; } data{
        {{"WorldSystem::sInstance", {at(&global), "verified"}},
         {"pa::ClientEquipSlotActorComponent::vftable", {at(vtable), "resolved"}}},
        {{"WorldSystem::ActorManager", {true, 0x30, "resolved"}},
         {"ClientActorManager::ControlledActor", {true, 0x50, "resolved"}},
         {"Actor::Components", {true, 0x68, "resolved"}},
         {"ActorComponents::Equipment", {true, 0x38, "resolved"}},
         {"ActorComponents::Status", {true, 0x20, "resolved"}},
         {"CommonStatusActorComponent::StatContainer", {true, 0x18, "resolved"}},
         {"Test::Lost", {false, 0, "unresolved"}}}};
    Requirements requirements{&data,
        [](void*, const auto&) { return std::string{}; },
        [](void* user, std::string_view name) {
            auto& d = *static_cast<Data*>(user);
            const auto it = d.addresses.find(name); return it == d.addresses.end() ? Address{0, "not an address"} : it->second;
        },
        nullptr,
        [](void* user, std::string_view name) {
            auto& d = *static_cast<Data*>(user);
            const auto it = d.values.find(name); return it == d.values.end() ? Value{false, 0, "not an offset ID"} : it->second;
        }};
    requirements.exact_build = [](void*) { return 9999u; };
    const std::string ids = R"("WorldSystem::sInstance","WorldSystem::ActorManager","ClientActorManager::ControlledActor",)"
        R"("Actor::Components","ActorComponents::Equipment","ActorComponents::Status",)"
        R"("CommonStatusActorComponent::StatContainer","pa::ClientEquipSlotActorComponent::vftable","Test::Lost")";
    script(root, "game", R"lua(
        assert(bsx.api_version >= 2 and bsx.lua_api == 2)
        assert(game.request == nil)
        assert(game.inventory == nil)
        local expected, count = {player=true, equipment=true, stats=true}, 0
        for name, fn in pairs(game) do assert(expected[name] and type(fn) == 'function'); count = count + 1 end
        assert(count == 3)
        assert(cdal.value('Actor::Components') == 0x68)
        local none, why = cdal.value('Test::Lost')
        assert(none == nil and why == 'unresolved')
        none, why = cdal.value('WorldSystem::sInstance')
        assert(none == nil and why == 'not an offset ID')
        none, why = cdal.value('Unlisted::ID')
        assert(none == nil and string.find(why, 'not listed', 1, true))
        local p, why2 = game.player()
        assert(p == nil and why2 == 'no world yet')
        bsx.log('first ok')
        bsx.on('frame', function(e)
            if e.frame ~= 2 then return end
            local actor = assert(game.player())
            assert(actor == tonumber(bsx.config.string('t', 'actor')))
            assert(game.equipment(actor) == tonumber(bsx.config.string('t', 'equipment')))
            assert(game.stats(actor) == tonumber(bsx.config.string('t', 'container')))
            local e2, w2 = game.equipment(tonumber(bsx.config.string('t', 'wrong')))
            assert(e2 == nil and string.find(w2, 'not an equipment component', 1, true))
            assert(game.equipment(1.5) == nil and game.equipment(-1) == nil and game.stats('x') == nil)
            local s3, w3 = game.stats(tonumber(bsx.config.string('t', 'blank')))  -- not an actor
            assert(s3 == nil and string.find(w3, 'no pointer at Actor::Components', 1, true))
            assert(game.set == nil and game.write == nil)
            bsx.log('game passed')
        end)
    )lua", R"({"name":"Game","version":"1","lua_api":2,"needs_ids":[)" + ids + "]}");
    put(root / "game/settings.ini", "[t]\nactor=" + std::to_string(at(actor)) + "\nequipment=" + std::to_string(at(equipment)) +
        "\ncontainer=" + std::to_string(at(container)) + "\nwrong=" + std::to_string(at(wrong_actor)) +
        "\nblank=" + std::to_string(at(blank)) + "\n");
    // A script without lua_api 2 has neither, and an undeclared ID names itself.
    script(root, "api1", R"lua(
        assert(cdal.value == nil and game == nil)
        assert(bsx.api_version >= 2 and bsx.lua_api == 1)
        bsx.log('api1 passed')
    )lua", R"({"name":"Api1","version":"1","needs_ids":[]})");
    script(root, "undeclared", R"lua(
        local p, why = game.player()
        assert(p == nil and why == 'WorldSystem::sInstance not listed in script.json needs_ids')
        bsx.log('undeclared passed')
    )lua", R"({"name":"Undeclared","version":"1","lua_api":2,"needs_ids":[]})");
    Fake fake; Host host(fake.api, root, requirements); CHECK(host.start());
    fake.frame(1); CHECK(fake.logged("first ok") && fake.logged("api1 passed") && fake.logged("undeclared passed"));
    global = at(world);
    fake.frame(2); CHECK(fake.logged("game passed"));
    on(host, 3);
    CHECK(parse_manifest(R"({"name":"a","version":"1","lua_api":2})").lua_api == 2);
    CHECK(parse_manifest(R"({"name":"a","version":"1","lua_api":3})").lua_api == 3);
    CHECK(parse_manifest(R"({"name":"a","version":"1","lua_api":4})").lua_api == 4);
    CHECK(parse_manifest(R"({"name":"a","version":"1","lua_api":5})").lua_api == 5);
    CHECK(parse_manifest(R"({"name":"a","version":"1","lua_api":6})").lua_api == 6);
    CHECK(parse_manifest(R"({"name":"a","version":"1","lua_api":7})").lua_api == 7);
    CHECK(parse_manifest(R"({"name":"a","version":"1","lua_api":8})").lua_api == 8);
    CHECK(parse_manifest(R"({"name":"a","version":"1","lua_api":9})").lua_api == 9);
    CHECK(parse_manifest(R"({"name":"a","version":"1","lua_api":10})").lua_api == 10);
    for (const char* value : {"11", "100", "0", "01", "-1", "+1", "1.0", "11e0", "11x", "\"10\"", "2147483648"}) {
        const auto json = std::string("{\n\"name\":\"a\",\"version\":\"1\",\"lua_api\":") + value + " }";
        std::string error;
        try { parse_manifest(json); } catch (const std::runtime_error& e) { error = e.what(); }
        CHECK(error.find("script.json:2 key 'lua_api'") != std::string::npos);
        if (std::string_view(value) == "11" || std::string_view(value) == "100") {
            CHECK(error.find(std::string("script needs Lua API ") + value + ",") != std::string::npos);
            CHECK(error.find("BSX.Lua.dll supports 1..10") != std::string::npos);
        } else {
            CHECK(error.find("expected integer 1..10") != std::string::npos);
        }
    }
}
// Synthetic objects with the checked inventory/equipment layouts. No game files.
struct InventoryFixture {
    uint32_t build = 3460;
    std::uintptr_t inventory_vtable[1] = {0x1234}, equipment_vtable[1] = {0x5678}, global = 0;
    unsigned char actor[0xA0]{}, table[0xC0]{}, holder[0x28]{}, manager[0x58]{}, world[0x38]{};
    unsigned char buckets[2 * 8]{}, bucket0[0x30]{}, bucket1[0x30]{}, slots0[4 * 0xC8]{}, slots1[0xC8]{};
    unsigned char equipment[0xA8]{}, storage[0x18]{}, equipped[2 * 0xD0]{}, status[0x20]{}, stats[0x60]{}, hp[0x90]{};
    std::map<std::string, Address, std::less<>> addresses;
    std::map<std::string, Value, std::less<>> values;
    static std::uintptr_t at(const void* p) { return reinterpret_cast<std::uintptr_t>(p); }
    template<class T> static void set(unsigned char* p, std::size_t offset, T value) { std::memcpy(p + offset, &value, sizeof value); }
    InventoryFixture() {
        global = at(world);
        set(world, 0x30, at(manager)); set(manager, 0x50, at(actor)); set(actor, 0x68, at(table));
        set(table, 0xB8, at(holder)); set(holder, 0, at(inventory_vtable));
        set(holder, 0x18, at(buckets)); set(holder, 0x20, uint32_t(2));
        set(buckets, 0, at(bucket0)); set(buckets, 8, at(bucket1));
        set(bucket0, 0, at(slots0)); set(bucket0, 8, int16_t(4));
        set(bucket1, 0, at(slots1)); set(bucket1, 8, int16_t(1));
        set(slots0, 8, uint16_t(1980)); set(slots0, 0x10, int64_t(3));
        set(slots0, 0xC8 + 8, uint16_t(1980)); set(slots0, 0xC8 + 0x10, int64_t(-9));
        set(slots0, 2 * 0xC8 + 8, uint16_t(0xFFFF)); set(slots0, 2 * 0xC8 + 0x10, int64_t(999));
        set(slots1, 8, uint16_t(1980)); set(slots1, 0x10, int64_t(4));
        set(table, 0x38, at(equipment)); set(equipment, 0, at(equipment_vtable));
        set(equipment, 0xA0, at(storage)); set(storage, 8, at(equipped)); set(storage, 0x10, uint32_t(2));
        set(equipped, 8, uint16_t(42)); set(equipped, 0x10, int64_t(1)); set(equipped, 0xC8, uint16_t(3));
        set(equipped, 0xD0 + 8, uint16_t(43)); set(equipped, 0xD0 + 0x10, int64_t(1)); set(equipped, 0xD0 + 0xC8, uint16_t(4));
        set(table, 0x20, at(status)); set(status, 0x18, at(stats)); set(stats, 0x58, at(hp));
        set(hp, 0, uint16_t(0)); set(hp, 8, int64_t(125000));
        addresses = {{"Game::Update", {0x1000, "resolved"}}, {"WorldSystem::sInstance", {at(&global), "resolved"}},
            {"pa::ClientInventoryActorComponent::vftable", {at(inventory_vtable), "resolved"}},
            {"pa::ClientEquipSlotActorComponent::vftable", {at(equipment_vtable), "resolved"}}};
        for (const auto& [name, offset] : std::map<std::string, uint64_t>{
            {"WorldSystem::ActorManager", 0x30}, {"ClientActorManager::ControlledActor", 0x50},
            {"Actor::Components", 0x68}, {"ActorComponents::Inventory", 0xB8},
            {"InventoryHolder::Buckets", 0x18}, {"InventoryHolder::BucketCount", 0x20},
            {"InventoryBucket::SlotCount", 8}, {"InventoryItem::Stride", 0xC8},
            {"InventoryItem::Row", 8}, {"InventoryItem::Amount", 0x10},
            {"ActorComponents::Equipment", 0x38}, {"CommonEquipSlotActorComponent::StorageOffset", 0xA0},
            {"ActorComponents::Status", 0x20}, {"CommonStatusActorComponent::StatContainer", 0x18},
            {"StatusComponent::StatEntries", 0x58}, {"StatEntry::Current", 8}}) values[name] = {true, offset, "resolved"};
    }
    Requirements requirements() {
        return {this, [](void* p, const auto& names) {
            auto& f = *static_cast<InventoryFixture*>(p);
            for (const auto& name : names) if (!f.addresses.count(name) && !f.values.count(name)) return name;
            return std::string{};
        }, [](void* p, std::string_view name) {
            auto& a = static_cast<InventoryFixture*>(p)->addresses;
            const auto i = a.find(name); return i == a.end() ? Address{0, "unresolved"} : i->second;
        }, nullptr, [](void* p, std::string_view name) {
            auto& f = *static_cast<InventoryFixture*>(p);
            auto& v = f.values;
            if (v.count(std::string(name)) && v.at(std::string(name)).ok) {
                if (name == "ClientRequest::EquipPacketKind") return Value{true, f.build == 2976 ? 0x86Du : 0x87Bu, v.at(std::string(name)).status};
                if (name == "ClientRequest::UnequipPacketKind") return Value{true, f.build == 2976 ? 0x848u : 0x92Fu, v.at(std::string(name)).status};
                if (name == "ClientRequest::UseItemPacketKind") return Value{true, f.build == 2976 ? 0xB27u : 0xBF4u, v.at(std::string(name)).status};
            }
            const auto i = v.find(name); return i == v.end() ? Value{false, 0, "unresolved"} : i->second;
        }, [](void* p) { return static_cast<InventoryFixture*>(p)->build; }};
    }
};
const std::string inventory_manifest = R"({"name":"Inventory","version":"1","lua_api":3,"needs_ids":[
    "WorldSystem::sInstance","WorldSystem::ActorManager","ClientActorManager::ControlledActor","Actor::Components",
    "ActorComponents::Inventory","pa::ClientInventoryActorComponent::vftable","InventoryHolder::Buckets",
    "InventoryHolder::BucketCount","InventoryBucket::SlotCount","InventoryItem::Stride","InventoryItem::Row","InventoryItem::Amount"]})";
#include "changes_tests.inc"
#include "request_tests.inc"
#include "use_item_tests.inc"
#include "read_helpers_tests.inc"
#include "world_reads_tests.inc"
#include "position_tests.inc"
#include "read_perf_tests.inc"
#include "definition_browse_tests.inc"
#include "scope_reads_tests.inc"
#include "snapshot_provider_tests.inc"
#include "server_commands_tests.inc"
#include "world_service_tests.inc"
#include "api4_tests.inc"
#include "ui_tests.inc"
#include "stat_request_tests.inc"
#include "examples_more_tests.inc"
#include "policy_tests.inc"
#include "inventory_snapshots_tests.inc"
#include "outfits_tests.inc"
#include "d9_demos_tests.inc"
void inventory(const fs::path& root) {
    InventoryFixture data;
    script(root, "inventory", R"lua(
        assert(bsx.api_version >= 2 and bsx.lua_api == 3)
        bsx.on('frame', function(e)
            local count, why = game.inventory.count(1980)
            if e.frame == 1 then
                assert(count == '7', why)
                assert(game.inventory.count(123) == '0')
                for _, bad in ipairs({-1, 65535, 65536, 1.5, '1980', math.huge, 0/0}) do
                    local n, reason = game.inventory.count(bad)
                    assert(n == nil and string.find(reason, 'item_id', 1, true))
                end
                assert(game.inventory.count(nil) == nil)
            elseif e.frame == 2 then assert(count == nil and why == 'no world yet')
            elseif e.frame == 3 then assert(count == nil and string.find(why, 'ActorComponents::Inventory', 1, true))
            elseif e.frame == 4 then assert(count == nil and string.find(why, 'vtable differs', 1, true))
            elseif e.frame == 5 then assert(count == nil and string.find(why, 'unreadable: inventory item', 1, true))
            elseif e.frame == 6 then assert(count == nil and why == 'inventory bucket limit')
            elseif e.frame == 7 then assert(count == nil and why == 'inventory slot limit')
            elseif e.frame == 8 then assert(count == nil and why == 'inventory count overflow')
            elseif e.frame == 9 then assert(count == '9007199254740997')
            elseif e.frame == 10 then assert(count == '0')
            elseif e.frame == 11 then assert(count == '4')
            elseif e.frame == 12 then assert(count == nil and why == 'unsupported inventory item stride')
            elseif e.frame == 13 then assert(count == '4') -- relocated offsets must be consumed
            elseif e.frame == 14 or e.frame == 15 then assert(count == nil and why == 'invalid inventory row/amount offsets')
            end
        end)
    )lua", inventory_manifest);
    Fake fake; Host host(fake.api, root, data.requirements()); CHECK(host.start());
    auto frame = [&](uint64_t n) { fake.frame(n); on(host); };
    frame(1);
    data.global = 0; frame(2); data.global = data.at(data.world);
    data.set(data.table, 0xB8, std::uintptr_t(0)); frame(3); data.set(data.table, 0xB8, data.at(data.holder));
    data.set(data.holder, 0, data.at(data.equipment_vtable)); frame(4); data.set(data.holder, 0, data.at(data.inventory_vtable));
    // An actual protection boundary: the 24-byte item prefix straddles readable/no-access pages.
    SYSTEM_INFO system{}; GetSystemInfo(&system);
    auto* pages = static_cast<unsigned char*>(VirtualAlloc(nullptr, 2 * system.dwPageSize, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    CHECK(pages); DWORD old = 0; CHECK(VirtualProtect(pages + system.dwPageSize, system.dwPageSize, PAGE_NOACCESS, &old));
    data.set(data.bucket0, 0, data.at(pages + system.dwPageSize - 8)); frame(5);
    data.set(data.bucket0, 0, data.at(data.slots0)); CHECK(VirtualFree(pages, 0, MEM_RELEASE));
    data.set(data.holder, 0x20, uint32_t(257)); frame(6); data.set(data.holder, 0x20, uint32_t(2));
    data.set(data.bucket0, 8, int16_t(-1)); frame(7); data.set(data.bucket0, 8, int16_t(4));
    data.set(data.slots0, 0x10, INT64_MAX); frame(8);
    data.set(data.slots0, 0x10, int64_t(9007199254740993LL)); frame(9);
    data.set(data.holder, 0x20, uint32_t(0)); data.set(data.holder, 0x18, std::uintptr_t(0)); frame(10);
    data.set(data.holder, 0x20, uint32_t(2)); data.set(data.holder, 0x18, data.at(data.buckets));
    data.set(data.bucket0, 8, int16_t(0)); data.set(data.bucket0, 0, std::uintptr_t(0)); frame(11);
    data.values["InventoryItem::Stride"].value = 0xD0; frame(12);
    data.values["InventoryItem::Stride"].value = 0xC8;
    data.values["InventoryItem::Row"].value = 0x20; data.values["InventoryItem::Amount"].value = 0x30;
    data.set(data.slots1, 0x20, uint16_t(1980)); data.set(data.slots1, 0x30, int64_t(4)); frame(13);
    data.values["InventoryItem::Row"].value = 0xC8; frame(14);
    data.values["InventoryItem::Row"].value = 0x32; frame(15);
    // Missing declared IDs are rejected at startup, before main.lua runs.
    const auto missing_root = root / "missing-case";
    script(missing_root, "missing", "error('main must not run')", inventory_manifest);
    data.values.erase("ActorComponents::Inventory");
    { Host missing(fake.api, missing_root, data.requirements()); CHECK(missing.start()); fake.frame(20); off(missing, "needs ActorComponents::Inventory"); }
    const auto unlisted_root = root / "unlisted-case";
    script(unlisted_root, "unlisted", "local n,w=game.inventory.count(1); assert(n==nil and string.find(w,'not listed',1,true))",
        R"({"name":"Undeclared","version":"1","lua_api":3})");
    { Host unlisted(fake.api, unlisted_root, data.requirements()); CHECK(unlisted.start()); fake.frame(21); on(unlisted); }
}
void smoke_examples(const fs::path& root) {
    for (const auto* mode : {"pass", "missing-equip", "unavailable", "bad-hp"}) {
        const auto dir = root / mode;
        fs::create_directories(dir);
        fs::copy(fs::u8path(BSX_LUA_EXAMPLES_DIR) / "smoke", dir / "smoke", fs::copy_options::recursive);
        put(dir / "smoke/settings.ini", "[Smoke]\nItemId=1980\n");
        ReadFixture data;
        if (std::string(mode) == "bad-hp") data.set(data.hp, 0, uint16_t(9));
        Fake fake;
        if (std::string(mode) == "unavailable") fake.unavailable = BSX_EVENT_SAVE_LOADED;
        Host host(fake.api, dir, data.requirements()); CHECK(host.start()); fake.frame(); on(host);
        CHECK(fake.logged("smoke: start BSX_API=" + std::to_string(BSX_API_VERSION) + " LUA_API=3 VM=Lua 5.1"));
        CHECK(fake.logged("smoke: config ItemId=1980"));
        if (fake.unavailable) {
            CHECK(fake.logged("smoke: FAIL subscribe:save_loaded"));
            CHECK(HostTestAccess::timers(host) == 0); continue;
        }
        bsx_save_load_event load{sizeof load, 5, 108, 0};
        bsx_save_loaded_event loaded{sizeof loaded, 108, 1, 5, nullptr};
        fake.send(BSX_EVENT_SAVE_LOAD, &load); fake.send(BSX_EVENT_SAVE_LOADED, &loaded); fake.frame(2); on(host);
        CHECK(fake.logged("smoke: SAVE_LOAD key=5 replayed=false"));
        CHECK(fake.logged("smoke: SAVE_LOADED generation=1 key=5"));
        CHECK(!fake.logged("smoke: player present")); // SAVE_LOADED only schedules work.
        const char* steps[] = {"player_hp", "equipment", "inventory", "item_definitions", "stat_name", "world", "scope_refusals"};
        for (std::size_t i = 0; i < std::size(steps); ++i) {
            // The FRAME handler drains last frame's queued observations before
            // the next deferred group runs. There must be one group per frame.
            HostTestAccess::reset_log_window(host); fake.frame(3 + i); on(host);
            if (i) CHECK(fake.logged(std::string("smoke: step ") + steps[i - 1] + " elapsed_ms="));
            CHECK(!fake.logged(std::string("smoke: step ") + steps[i] + " elapsed_ms="));
            CHECK(HostTestAccess::timers(host) == 1);
        }
        HostTestAccess::reset_log_window(host); fake.frame(10); on(host);
        CHECK(fake.logged("smoke: step scope_refusals elapsed_ms="));
        CHECK(fake.logged("smoke: player present"));
        CHECK(fake.logged(std::string(mode) == "bad-hp" ? "smoke: hp unavailable" : "smoke: hp stored_x1000=125000"));
        CHECK(fake.logged("smoke: equipment slots=2 tag:item=3:42,4:43"));
        CHECK(fake.logged("smoke: inventory item=1980 count=7"));
        CHECK(fake.logged("smoke: item_name=Money_Copper"));
        CHECK(fake.logged("smoke: item_info row=1980 key=90001"));
        CHECK(fake.logged("smoke: stat_name=Hp"));
        CHECK(fake.logged("smoke: time day=8 hour=12 minute=34"));
        CHECK(fake.logged("smoke: weather rain_base=0.25 snow_base=0.5"));
        for (const char* name : {"actors", "position", "stats.read", "in_cutscene"})
            CHECK(fake.logged(std::string("smoke: ") + name + " refused ("));
        CHECK(HostTestAccess::timers(host) == 1);
        bsx_equipment_applied_event equip{}; equip.struct_size = sizeof equip;
        equip.generation = 1; equip.row = 42; equip.tag = 3; equip.count = 1;
        equip.player_flags = BSX_PLAYER_KNOWN;
        // An event for another actor does not satisfy controlled equipment checks.
        fake.send(BSX_EVENT_EQUIP_APPLIED, &equip); fake.frame(3);
        CHECK(!fake.logged("smoke: EQUIP_APPLIED"));
        if (std::string(mode) != "missing-equip") {
            equip.player_flags |= BSX_PLAYER_CONTROLLED;
            fake.send(BSX_EVENT_EQUIP_APPLIED, &equip); fake.send(BSX_EVENT_UNEQUIP_APPLIED, &equip); fake.frame(4);
            CHECK(fake.logged("smoke: EQUIP_APPLIED tag=3 item=42 controlled=true"));
            CHECK(fake.logged("smoke: UNEQUIP_APPLIED tag=3 item=42 controlled=true"));
        }
        fake.send(BSX_EVENT_SAVE_LOADED, &loaded); fake.frame(5);
        CHECK(HostTestAccess::timers(host) == 1 && !fake.logged("smoke: PASS"));
        HostTestAccess::expire_timers(host, "smoke"); fake.frame(6);
        CHECK(!fake.logged("smoke: PASS")); // due timer is still awaiting the next BSX defer/frame
        fake.frame(7); on(host);
        const char* expected = std::string(mode) == "pass" ? "smoke: PASS 12 checks" :
            std::string(mode) == "bad-hp" ? "smoke: FAIL hp" : "smoke: FAIL equip_applied,unequip_applied";
        CHECK(fake.logged(expected)); CHECK(HostTestAccess::timers(host) == 0);
        const auto lines = fake.logs.size(); fake.send(BSX_EVENT_SAVE_LOADED, &loaded); fake.frame(8);
        CHECK(fake.logs.size() == lines); // one terminal line, no second timer or snapshot
    }
    for (bool found : {true, false}) {
        const auto dir = root / (found ? "money-by-name" : "money-unloaded");
        fs::create_directories(dir);
        fs::copy(fs::u8path(BSX_LUA_EXAMPLES_DIR) / "smoke", dir / "smoke", fs::copy_options::recursive);
        ReadFixture data;
        unsigned char decoy[sizeof data.item_row]{};
        std::memcpy(decoy, data.item_row, sizeof decoy);
        const char puzzle[] = "Item_gimmick_puzzle_antumbra_tokamak_03_parts04_index04";
        const auto puzzle_text = data.at(puzzle);
        data.set(decoy, 0, data.at(&puzzle_text));
        data.item_rows[0] = data.item_rows[1980] = data.at(decoy);
        data.item_rows[37] = found ? data.at(data.item_row) : 0;
        data.set(data.item_table, 8, uint32_t(64));
        data.set(data.slots0, 8, uint16_t(37)); data.set(data.slots0, 0xC8 + 8, uint16_t(37));
        data.set(data.slots1, 8, uint16_t(37));
        Fake fake; Host host(fake.api,dir,data.requirements()); CHECK(host.start()); fake.frame(); on(host);
        CHECK(fake.logged("smoke: config ItemId=-1"));
        bsx_save_loaded_event loaded{sizeof loaded, 108, 1, 5, nullptr};
        fake.send(BSX_EVENT_SAVE_LOADED,&loaded); fake.frame(2);
        for (int frame = 3; frame <= 15; ++frame) {
            HostTestAccess::reset_log_window(host); fake.frame(frame); on(host);
            if (frame == 3) CHECK(!fake.logged("smoke: player present")); // 32-row batch, then defer
        }
        if (found) {
            CHECK(fake.logged("smoke: money name=Money_Copper row=37 key=90001"));
            CHECK(fake.logged("smoke: inventory item=37 count=7"));
            CHECK(fake.logged("smoke: item_info row=37 key=90001 name=Money_Copper"));
        } else {
            CHECK(fake.logged("smoke: money lookup stopped (row outside definition capacity)"));
            CHECK(fake.logged("smoke: inventory unavailable"));
            CHECK(!fake.logged("smoke: inventory item="));
        }
        CHECK(!fake.logged("smoke: inventory item=1980"));
        CHECK(HostTestAccess::timers(host) == 1);
    }
}
// The shipped examples (bsx/lua/examples) run unchanged against the fake host.
void examples(const fs::path& root) {
    std::uintptr_t vtable[1] = {0x1234}, container[4] = {}, equipment[4] = {}, status[8] = {}, table[16] = {};
    std::uintptr_t actor[16] = {}, manager[16] = {}, world[8] = {}, global = 0;
    auto at = [](const void* p) { return reinterpret_cast<std::uintptr_t>(p); };
    equipment[0] = at(vtable); status[3] = at(container);
    table[0x38 / 8] = at(equipment); table[0x20 / 8] = at(status);
    actor[0x68 / 8] = at(table); manager[0x50 / 8] = at(actor); world[0x30 / 8] = at(manager);
    struct Data { std::map<std::string, Address, std::less<>> addresses; std::map<std::string, Value, std::less<>> values; } data{
        {{"Game::Update", {0x1000, "verified"}}, {"WorldSystem::sInstance", {at(&global), "verified"}},
         {"pa::ClientEquipSlotActorComponent::vftable", {at(vtable), "resolved"}}},
        {{"WorldSystem::ActorManager", {true, 0x30, "resolved"}},
         {"ClientActorManager::ControlledActor", {true, 0x50, "resolved"}},
         {"Actor::Components", {true, 0x68, "resolved"}},
         {"ActorComponents::Equipment", {true, 0x38, "resolved"}},
         {"ActorComponents::Status", {true, 0x20, "resolved"}},
         {"CommonStatusActorComponent::StatContainer", {true, 0x18, "resolved"}},
         {"CommonEquipSlotActorComponent::ActiveSlotNameKey", {true, 0xB0, "resolved"}},
         {"CommonEquipSlotActorComponent::ActiveSlotOccurrence", {true, 0xB8, "resolved"}}}};
    Requirements requirements{&data,
        [](void*, const auto&) { return std::string{}; },
        [](void* user, std::string_view name) {
            auto& d = *static_cast<Data*>(user);
            const auto it = d.addresses.find(name); return it == d.addresses.end() ? Address{0, "not an address"} : it->second;
        },
        nullptr,
        [](void* user, std::string_view name) {
            auto& d = *static_cast<Data*>(user);
            const auto it = d.values.find(name); return it == d.values.end() ? Value{false, 0, "not an offset ID"} : it->second;
        }};
    requirements.exact_build = [](void*) { return 9999u; };
    auto hex = [](std::uintptr_t v) { char b[32]; std::snprintf(b, sizeof b, "0x%llX", static_cast<unsigned long long>(v)); return std::string(b); };
    for (const bool completion : {true, false}) {
        const auto dir = root / (completion ? "with" : "without");
        fs::create_directories(dir);  // fs::copy creates the last folder only
        for (const char* name : {"hello", "player_status"})
            fs::copy(fs::u8path(BSX_LUA_EXAMPLES_DIR) / name, dir / name, fs::copy_options::recursive);
        global = 0;
        Fake fake; if (!completion) fake.unavailable = BSX_EVENT_SAVE_LOADED;
        Host host(fake.api, dir, requirements); CHECK(host.start());
        fake.frame(1); on(host, 2);
        CHECK(fake.logged("frame 1") && fake.logged("at start: no player (no world yet)"));
        // A save load BSX replays to a script that started after it.
        bsx_save_load_event load{sizeof load, 5, 108, BSX_EVENT_FLAG_REPLAYED};
        fake.send(BSX_EVENT_SAVE_LOAD, &load); fake.frame(2);
        CHECK(fake.logged("save load: key 5, argument 108 (replayed)"));
        global = at(world);
        const auto found = "player " + hex(at(actor)) + ", equipment " + hex(at(equipment)) + ", stats " + hex(at(container));
        if (completion) {
            bsx_save_loaded_event loaded{sizeof loaded, 108, 1, 5, nullptr};
            fake.send(BSX_EVENT_SAVE_LOADED, &loaded); fake.frame(3);
            CHECK(fake.logged("save loaded: generation 1") && fake.logged("after the save loaded: " + found));
        } else {
            CHECK(fake.logged("no save_loaded event on this build") && fake.logged("checking every second"));
            std::this_thread::sleep_for(std::chrono::milliseconds(1100));
            fake.frame(3); fake.frame(4);  // a due timer is queued at one frame and runs at the next
            CHECK(fake.logged("player found: " + found));
        }
        on(host, 2);
    }
    {   // first_mod, the script FIRST_MOD.md builds. The fake host has no BSX.Hotkeys/1.
        const auto dir = root / "first";
        fs::create_directories(dir);
        fs::copy(fs::u8path(BSX_LUA_EXAMPLES_DIR) / "first_mod", dir / "first_mod", fs::copy_options::recursive);
        global = 0;
        Fake fake; Host host(fake.api, dir, requirements); CHECK(host.start());
        fake.frame(1); on(host, 1);
        CHECK(fake.logged("ready without a hotkey"));
        global = at(world);
        bsx_save_loaded_event loaded{sizeof loaded, 108, 1, 5, nullptr};
        fake.send(BSX_EVENT_SAVE_LOADED, &loaded); fake.frame(2);
        CHECK(fake.logged("save loaded (1 so far): player actor " + hex(at(actor)) + ", stat container " + hex(at(container))));
        std::ifstream count(dir / "first_mod" / "data" / "loads.txt"); std::string text; std::getline(count, text);
        CHECK(text == "1");
        on(host, 1);
    }
    {   // weapon_watch reads the selection pair (IDs 3047/3048) every 10th frame.
        const auto dir = root / "weapon";
        fs::create_directories(dir);
        fs::copy(fs::u8path(BSX_LUA_EXAMPLES_DIR) / "weapon_watch", dir / "weapon_watch", fs::copy_options::recursive);
        std::uintptr_t component[32] = {}; component[0] = at(vtable);
        auto set = [&](std::uint32_t key, std::uint32_t occurrence) {
            std::memcpy(reinterpret_cast<char*>(component) + 0xB0, &key, 4);
            std::memcpy(reinterpret_cast<char*>(component) + 0xB8, &occurrence, 4);
        };
        const auto saved = table[0x38 / 8]; table[0x38 / 8] = at(component);
        global = 0;
        Fake fake; Host host(fake.api, dir, requirements); CHECK(host.start());
        fake.frame(10); on(host, 1); CHECK(!fake.logged("weapon watch:"));
        global = at(world); set(0, 0);
        fake.frame(20); CHECK(fake.logged("weapon watch: start with nothing selected"));
        set(0x4425304D, 0); fake.frame(25); CHECK(!fake.logged("switch 1"));
        fake.frame(30); CHECK(fake.logged("weapon watch: switch 1: nothing selected -> main weapon #0"));
        set(0x12345678, 1); fake.frame(40);
        CHECK(fake.logged("weapon watch: switch 2: main weapon #0 -> key 0x12345678 #1"));
        fake.frame(50); CHECK(!fake.logged("switch 3"));
        on(host, 1); table[0x38 / 8] = saved; global = 0;
    }
    smoke_examples(root / "smoke-cases");
    heal_examples(root / "heal-cases");
    more_examples(root / "more-cases");
    d9_demo_examples(root / "d9-demo-cases");
}
void configs(const fs::path& root) {
    script(root, "absent", R"lua(
        assert(config.int('', 'Absent', 19) == 19)
        assert(config.float('', 'Absent', 2.5) == 2.5)
        assert(config.bool('', 'Absent', true))
        assert(config.string('', 'Absent', 'fallback') == 'fallback')
        assert(config.int('', 'Absent') == 0 and config.string('', 'Absent') == '')
        assert(not config.bool('', 'Absent'))
    )lua");
    script(root, "loaded", R"lua(
        assert(config.int('', 'Root', 0) == 9)
        assert(config.int('Options', 'Count', 0) == 42)
        assert(config.int('Options', 'Negative', 0) == -8)
        assert(config.float('Options', 'Scale', 0) == 1.25)
        assert(config.float('Options', 'Scientific', 0) == 0.01)
        assert(config.bool('Options', 'Enabled', false))
        assert(not config.bool('Options', 'Disabled', true))
        assert(config.string('Options', 'Title', '') == 'hello world')
        assert(config.string('Options', 'Empty', 'fallback') == '')
        for _, key in ipairs({'Bad', 'Overflow', 'MixedSigns'}) do assert(config.int('Options', key, 7) == 7) end
        for _, key in ipairs({'NaN', 'Infinity', 'Bad', 'FloatOverflow'}) do assert(config.float('Options', key, 2) == 2) end
        assert(config.bool('Options', 'Bad', true))
        assert(config.int('options', 'Count', 8) == 8)
        assert(not pcall(config.int, '', 'x', 1.5))
        assert(not pcall(config.float, '', 'x', 1/0))
        assert(not pcall(config.bool, '', 'x', 'false'))
    )lua");
    put(root / "loaded/settings.ini", "\xEF\xBB\xBF" "Root=9\r\n# comment\n; comment\n[ Options ]\nCount=1\nCount=+42\nNegative=-8\nScale=1.25\nScientific=1e-2\nEnabled=true\nDisabled=0\nTitle= hello world \nEmpty=\nBad=12oops\nOverflow=9007199254740992\nMixedSigns=+-1\nNaN=nan\nInfinity=inf\nFloatOverflow=1e10000\n");
    Fake fake; Host host(fake.api, root); CHECK(host.start()); fake.frame(); on(host, 2);
    fake.settings = {{"TimeBudgetMs", 17}, {"MaxScriptMemoryMB", 3}, {"HotReload", 0}};
    const auto configured = configured_limits(fake.api);
    CHECK(configured.callback_time.count() == 17 && configured.memory_bytes == 3 * 1024 * 1024 && !configured.hot_reload);
    fake.settings = {{"TimeBudgetMs", -1}, {"MaxScriptMemoryMB", 2000}, {"HotReload", 2}};
    const auto defaults = configured_limits(fake.api);
    CHECK(defaults.callback_time.count() == 50 && defaults.memory_bytes == 64 * 1024 * 1024 && defaults.hot_reload);

    // Writable config.set + config.save (Lua API 4): lossless INI comments/keys preserved, no self-reload, console refused.
    {
        const auto wr_root = root / "writable-cfg";
        put(wr_root / "wr/settings.ini", "# top comment\nRootKeep=old\n[Tweaks]\n; section comment\nRate=1.5\nUntouched=yes\n");
        script(wr_root, "wr", R"lua(
            runs = (runs or 0) + 1
            function on_unload() bsx.log('wr_unloaded') end
            local ok1, e1 = config.set('Bad[Sec]', 'k', 'v'); assert(ok1 == nil and type(e1) == 'string')
            local ok2, e2 = config.set('Tweaks', 'bad=key', 'v'); assert(ok2 == nil and type(e2) == 'string')
            local ok3, e3 = config.set('Tweaks', 'k', "bad\nval"); assert(ok3 == nil and type(e3) == 'string')
            config.set('', 'RootKeep', 'new')
            config.set('Tweaks', 'Rate', 2.25)
            config.set('Tweaks', 'Flag', true)
            config.set('Added', 'Item', 'hello')
            assert(config.string('', 'RootKeep', '') == 'new')
            assert(config.float('Tweaks', 'Rate', 0) == 2.25)
            assert(config.bool('Tweaks', 'Flag', false) == true)
            local ok, err = config.save()
            assert(ok == true and err == nil)
            bsx.log('wr_boot:' .. tostring(runs))
        )lua", R"({"name":"WrCfg","version":"1","lua_api":4})");
        Fake wr_fake;
        wr_fake.settings = {{"HotReload", 1}};
        Host wr_host(wr_fake.api, wr_root, {}, configured_limits(wr_fake.api));
        CHECK(wr_host.start());
        wr_fake.frame(1);
        on(wr_host, 1);
        CHECK(wr_fake.logged("wr_boot:1"));
        // Pump frames after brief delay to allow any watcher event on settings.ini; self-reload must be suppressed.
        std::this_thread::sleep_for(std::chrono::milliseconds(60));
        for (int f = 2; f <= 8; ++f) wr_fake.frame(f);
        CHECK(!wr_fake.logged("wr_unloaded"));
        CHECK(!wr_fake.logged("wr_boot:2"));
        std::ifstream saved_in(wr_root / "wr/settings.ini", std::ios::binary);
        const std::string saved_ini((std::istreambuf_iterator<char>(saved_in)), std::istreambuf_iterator<char>());
        CHECK(saved_ini.find("# top comment") != std::string::npos);
        CHECK(saved_ini.find("; section comment") != std::string::npos);
        CHECK(saved_ini.find("Untouched=yes") != std::string::npos);
        CHECK(saved_ini.find("RootKeep=new") != std::string::npos);
        CHECK(saved_ini.find("Rate=2.25") != std::string::npos);
        CHECK(saved_ini.find("Flag=1") != std::string::npos);
        CHECK(saved_ini.find("[Added]") != std::string::npos);
        CHECK(saved_ini.find("Item=hello") != std::string::npos);

        auto* con = wr_host.console_service();
        constexpr char con_save_cmd[] = "local ok, err = config.save(); return tostring(ok) .. ':' .. tostring(err)";
        CHECK(con && con->submit(con->context, con_save_cmd, sizeof con_save_cmd - 1) == 1);
        wr_fake.frame(9);
        std::array<char, 4096> cbuf{};
        con->output(con->context, cbuf.data(), cbuf.size());
        CHECK(std::string(cbuf.data()).find("read-only") != std::string::npos);
    }
}
void reload(const fs::path& run_root) {
    {
        const auto dir = run_root / "dependencies";
        const auto base = R"({"name":"C","version":"1","lua_api":4})";
        script(dir, "a", "bsx.log('consumer boot')",
               R"({"name":"A","version":"1","lua_api":4,"requires":["b"]})");
        script(dir, "b", "", R"({"name":"B","version":"1","lua_api":4,"requires":["c"]})");
        script(dir, "c", "", base);
        Fake f; Host h(f.api, dir); CHECK(h.start()); f.frame(1); on(h, 3);
        auto all_off = [&] {
            for (const auto& status : h.status()) CHECK(status.state.find("off: ") == 0);
        };
        put(dir / "c/main.lua", "error('provider broken')");
        HostTestAccess::settle(h, "c"); f.frame(2); all_off();
        put(dir / "c/main.lua", "");
        auto* con = h.console_service();
        CHECK(con->submit(con->context, ":reload c", 9) == 1); f.frame(3); on(h, 3);
        fs::remove_all(dir / "c");
        HostTestAccess::settle(h, "c"); f.frame(4); all_off();
        script(dir, "c", "", base);
        HostTestAccess::settle(h, "c"); f.frame(5); on(h, 3);
        put(dir / "c/script.json", R"({"name":"C","version":"1","lua_api":4,"requires":["a"]})");
        HostTestAccess::settle(h, "c"); f.frame(6); all_off();
        CHECK(f.logged("dependency cycle"));
        put(dir / "c/script.json", base);
        HostTestAccess::settle(h, "c"); HostTestAccess::settle(h, "b"); f.frame(7); on(h, 3);
        CHECK(std::count_if(f.logs.begin(), f.logs.end(), [](const auto& s) {
            return s.find("consumer boot") != std::string::npos;
        }) == 4); // One load per batch even with multiple changed ancestors.
    }
    const auto root = run_root / "single";
    script(root, "a", R"lua(
        state = 77
        bsx.on('equip', function() bsx.log('old equip') end)
        bsx.after(0, function() bsx.log('old queued timer') end)
        bsx.after(100000, function() bsx.log('old future timer') end)
        function on_unload() bsx.log('old unload') end
    )lua");
    script(root, "b", "bsx.on('equip',function() bsx.log('other equip') end)");
    Fake fake;
    {
        Host host(fake.api, root); CHECK(host.start());
        const auto base_subs = fake.subscriptions.size();
        fake.frame(); on(host, 2);
        CHECK(fake.subscriptions.size() == base_subs + 2 && fake.defer_calls == 1 && HostTestAccess::timers(host) == 2);
        bsx_equip_event equip{sizeof(equip), nullptr, 0, 0, 0}; fake.send(BSX_EVENT_EQUIP, &equip);
        put(root / "a/main.lua", "assert(state == nil); bsx.log('new state'); bsx.on('equip',function() bsx.log('new equip') end)");
        HostTestAccess::settle(host, "a"); fake.frame(2); on(host, 2);
        CHECK(fake.unsubscribe_calls == 1 && fake.subscriptions.size() == base_subs + 2 && HostTestAccess::timers(host) == 0);
        CHECK(fake.logged("old unload") && fake.logged("new state") && fake.logged("other equip"));
        CHECK(!fake.logged("old equip") && !fake.logged("new equip") && !fake.logged("old queued timer"));
        fake.send(BSX_EVENT_EQUIP, &equip); fake.frame(3); CHECK(fake.logged("new equip"));
        put(root / "a/main.lua", "this is a syntax error!");
        HostTestAccess::settle(host, "a"); fake.frame(4);
        CHECK(host.status()[0].state.find("off: ") == 0 && fake.subscriptions.size() == base_subs + 1);
        CHECK(fake.statuses.back().find("[a] off:") != std::string::npos && host.summary().find("1 off, 1 on") != std::string::npos);
        const auto old_logs = fake.logs.size(); fake.frame(5); CHECK(fake.logs.size() == old_logs);
        put(root / "a/main.lua", "bsx.log('recovered'); bsx.after(0,function() bsx.log('later') end)");
        HostTestAccess::settle(host, "a"); fake.frame(6); on(host, 2); CHECK(fake.logged("recovered"));
        // Folder rename/removal used to be blocked by lifetime-pinned directories.
        fs::rename(root / "a", root / "renamed");
        HostTestAccess::settle(host, "a"); fake.frame(7);
        CHECK(host.status()[0].state == "off: folder removed" && !fake.logged("later"));
        HostTestAccess::settle(host, "renamed"); fake.frame(8);
        CHECK(host.status()[0].folder == "renamed" && host.status()[0].state == "on");
    }
    CHECK(fake.subscriptions.empty());
    // A pending BSX defer borrows only a signal, never a destroyed Host or Lua state.
    fake.frame(9);
    CHECK(fake.deferred.empty());
    const auto sub = root / "defer-failure";
    script(sub, "script", "bsx.after(0,function() error('must not run') end)");
    Fake failing; failing.fail_defer = true;
    Host host(failing.api, sub); CHECK(host.start()); failing.frame(); off(host, "defer unavailable");
}
void debounce(const fs::path& root) {
    script(root, "edit", "bsx.log('initial')");
    Fake fake; Host host(fake.api, root); CHECK(host.start()); fake.frame(); on(host);
    for (int i = 0; i < 8; ++i) {
        put(root / "edit/main.lua", "bsx.log('revision " + std::to_string(i) + "')");
        fake.frame(i + 2);
    }
    CHECK(!fake.logged("revision"));
    std::this_thread::sleep_for(std::chrono::milliseconds(20)); fake.frame(19);
    std::this_thread::sleep_for(std::chrono::milliseconds(330)); fake.frame(20); on(host);
    CHECK(fake.logged("revision 7") && !fake.logged("revision 6"));
    const auto before = fake.logs.size();
    put(root / "edit/data/result.txt", "output"); fake.frame(21);
    std::this_thread::sleep_for(std::chrono::milliseconds(330)); fake.frame(22);
    CHECK(fake.logs.size() == before);
    const auto sub = root / "disabled";
    script(sub, "off", "bsx.log('original')");
    Fake other; Limits limits; limits.hot_reload = false; Host h2(other.api, sub, {}, limits);
    CHECK(h2.start()); other.frame(); put(sub / "off/main.lua", "error('changed')");
    HostTestAccess::settle(h2, "off"); other.frame(2); on(h2);
}
void reload_capacity(const fs::path& root) {
    for (int i = 0; i < 64; ++i) script(root, "z" + std::to_string(i), "");
    Fake fake; Host host(fake.api, root); CHECK(host.start()); fake.frame(); on(host, 64);
    fs::rename(root / "z0", root / "a");
    HostTestAccess::settle(host, "z0"); HostTestAccess::settle(host, "a");
    fake.frame(2); on(host, 64);
    const auto status = host.status();
    CHECK(std::any_of(status.begin(), status.end(), [](const auto& s) { return s.folder == "a"; }));
    CHECK(std::none_of(status.begin(), status.end(), [](const auto& s) { return s.folder == "z0"; }));
}
void libraries(const fs::path& root) {
    script(root, "libraries", R"lua(
        -- Nested coroutines stop at the nesting limit instead of overflowing the native stack.
        local depth = 0
        local function nest()
            depth = depth + 1
            local ok, err = coroutine.resume(coroutine.create(nest))
            if not ok then error(err, 0) end
        end
        local ok, err = pcall(nest)
        assert(not ok and tostring(err):find('coroutine nesting limit', 1, true), tostring(err))
        assert(depth >= 60 and depth <= 70, depth)
        local wrapped = 0
        local function wrapnest() wrapped = wrapped + 1; coroutine.wrap(wrapnest)() end
        ok, err = pcall(wrapnest)
        assert(not ok and tostring(err):find('coroutine nesting limit', 1, true), tostring(err))
        -- Ordinary coroutine use still works, including yields through wrap.
        local gen = coroutine.wrap(function() for i = 1, 3 do coroutine.yield(i) end end)
        assert(gen() == 1 and gen() == 2 and gen() == 3)
        local co = coroutine.create(function(a) local b = coroutine.yield(a + 1); return b * 2 end)
        local r1, v1 = coroutine.resume(co, 1); local r2, v2 = coroutine.resume(co, 5)
        assert(r1 and v1 == 2 and r2 and v2 == 10 and coroutine.status(co) == 'dead')
        assert(not pcall(coroutine.wrap(function() error('inner') end)))
        -- string.format: the usual directives work; wide, unknown and object arguments are refused.
        assert(string.format('%d %5.2f %s %x %q %%', 42, 3.14159, 'hi', 255, 'a"b') == '42  3.14 hi ff "a\\"b" %')
        assert(('%03d'):format(7) == '007')
        assert(not pcall(string.format, '%100d', 1))
        assert(not pcall(string.format, '%.100f', 1))
        assert(not pcall(string.format, '%n', 1))
        assert(not pcall(string.format, '%s', {}))
        assert(not pcall(string.format, '%s', setmetatable({}, {__tostring = function() return 'x' end})))
        assert(not pcall(string.format, '%s'))
        local big = string.rep('x', 40000)
        assert(not pcall(string.format, '%s%s', big, big))
        -- table.sort with and without a comparator, capped at 4096 entries.
        local t = {5, 3, 9, 1}
        table.sort(t); assert(t[1] == 1 and t[4] == 9)
        table.sort(t, function(a, b) return a > b end); assert(t[1] == 9 and t[4] == 1)
        local long = {}; for i = 1, 4097 do long[i] = i end
        assert(not pcall(table.sort, long))
        bsx.log('libraries ok')
    )lua");
    Fake fake;
    Host host(fake.api, root); CHECK(host.start());
    fake.frame(); on(host);
    CHECK(fake.logged("libraries ok"));
}
void world_ready(const fs::path& root) {
    script(root, "world", R"lua(
        local saved = false
        local worlds = 0
        bsx.on('save_loaded', function(e) saved = true end)
        bsx.on('world_ready', function(e)
            worlds = worlds + 1
            assert(saved and e.actor == nil)
            if worlds == 1 then
                assert(e.generation == '18446744073709551615' and e.requested_stage == 3 and e.follows_save == true)
                bsx.log('world delivered')
            else
                assert(worlds == 2 and e.generation == '2' and e.requested_stage == 7 and e.follows_save == false)
                bsx.log('travel delivered')
            end
        end)
    )lua");
    Fake fake; Host host(fake.api, root); CHECK(host.start()); fake.frame(); on(host);
    bsx_save_loaded_event save{sizeof save, 0, UINT64_MAX, 1, reinterpret_cast<void*>(1)};
    bsx_world_ready_event world{sizeof world, UINT64_MAX, reinterpret_cast<void*>(1), 3, 1};
    fake.send(BSX_EVENT_SAVE_LOADED, &save);
    fake.send(BSX_EVENT_WORLD_READY, &world);
    world.generation = 2; world.requested_stage = 7; // queued event owns its scalars
    CHECK(!fake.logged("world delivered"));
    fake.frame(2); on(host); CHECK(fake.logged("world delivered"));
    const auto count = fake.logs.size();
    world.struct_size = 24; fake.send(BSX_EVENT_WORLD_READY, &world); // API-2 prefix only
    fake.send(BSX_EVENT_WORLD_READY, nullptr);
    fake.frame(3); CHECK(fake.logs.size() == count); on(host);
    world.struct_size = sizeof world; world.follows_save = 0;
    fake.send(BSX_EVENT_WORLD_READY, &world); fake.frame(4); on(host);
    CHECK(fake.logged("travel delivered"));
    // Cleanup cancels copied world events on reload, just like the other event types.
    fake.send(BSX_EVENT_WORLD_READY, &world);
    script(root, "world", "bsx.log('replacement')");
    HostTestAccess::settle(host, "world"); fake.frame(5); on(host);
    CHECK(fake.logged("replacement"));
    script(root / "older", "old", R"lua(
        local ok, err = pcall(bsx.on, 'world_ready', function() end)
        assert(not ok and err:find('requires BSX API 3', 1, true))
        bsx.log('old host refused')
    )lua");
    Fake older; older.api.api_version = 2;
    Host old_host(older.api, root / "older"); CHECK(old_host.start()); older.frame(); on(old_host);
    CHECK(older.logged("old host refused"));
}
void combat_events(const fs::path& root) {
    script(root, "combat", R"lua(
        bsx.on('hit', function(e)
            assert(e.target_key == 4294967295 and e.attacker_key == 123 and e.skill_key == 456)
            assert(e.damage == nil and e.flags == nil and e.target == nil and e.attacker == nil)
            assert(e.sequence == '18446744073709551615' and e.generation == '99' and e.producer_thread == 321)
            bsx.log('hit copied')
        end)
        bsx.on('death', function(e)
            assert(e.actor_key == 4294967295 and e.source_key == nil and e.killer_key == nil)
            bsx.log('death copied')
        end)
        bsx.on('revive', function(e)
            assert(e.actor_key == 4294967295 and e.actor == nil)
            bsx.log('revive copied')
        end)
    )lua");
    Fake fake; Host host(fake.api, root); CHECK(host.start()); fake.frame(); on(host);
    bsx_hit_event hit{sizeof hit, 123, UINT32_MAX, 456, UINT64_MAX, 99, 321};
    bsx_death_event death{sizeof death, UINT32_MAX, 0, 2, 99, 321};
    bsx_revive_event revive{sizeof revive, UINT32_MAX, 3, 99, 321};
    std::thread producer([&] {
        fake.send(BSX_EVENT_HIT, &hit); fake.send(BSX_EVENT_DEATH, &death); fake.send(BSX_EVENT_REVIVE, &revive);
    }); producer.join();
    hit.attacker_key = 0; death.actor_key = 0; revive.actor_key = 0;
    CHECK(!fake.logged("hit copied")); fake.frame(2); on(host);
    CHECK(fake.logged("hit copied") && fake.logged("death copied") && fake.logged("revive copied"));
    const auto count = fake.logs.size();
    hit.struct_size = death.struct_size = revive.struct_size = 4;
    fake.send(BSX_EVENT_HIT, &hit); fake.send(BSX_EVENT_DEATH, &death); fake.send(BSX_EVENT_REVIVE, &revive);
    fake.send(BSX_EVENT_HIT, nullptr); fake.frame(3); on(host); CHECK(fake.logs.size() == count);
    // Replacement cancels already copied callbacks, including combat callbacks.
    hit.struct_size = sizeof hit; fake.send(BSX_EVENT_HIT, &hit);
    script(root, "combat", "bsx.log('combat replacement')");
    HostTestAccess::settle(host, "combat"); fake.frame(4); on(host); CHECK(fake.logged("combat replacement"));
    script(root / "off", "combat", "assert(not pcall(bsx.on, 'hit', function() end)); bsx.log('gate refused')");
    Fake off; off.unavailable = BSX_EVENT_HIT;
    Host off_host(off.api, root / "off"); CHECK(off_host.start()); off.frame(); on(off_host); CHECK(off.logged("gate refused"));
    script(root / "old", "combat", R"lua(
        local ok, err = pcall(bsx.on, 'revive', function() end)
        assert(not ok and err:find('require BSX API 3', 1, true)); bsx.log('old combat refused')
    )lua");
    Fake older; older.api.api_version = 2;
    Host old_host(older.api, root / "old"); CHECK(old_host.start()); older.frame(); on(old_host); CHECK(older.logged("old combat refused"));
}
// STAT_CHANGE (16) and the after-call events (17-21, 23-24): copied scalars only, delivered on FRAME.
void after_events(const fs::path& root) {
    const std::string api3 = R"({"name":"After","version":"1","lua_api":3})";
    script(root, "after", R"lua(
        bsx.on('stat_change', function(e)
            assert(e.stat_id == 36 and e.delta == '-9223372036854775808' and e.source_kind == 1)
            assert(e.stat_container == nil and e.source_raw == nil and e.source_actor == nil)
            bsx.log('stat copied')
        end)
        bsx.on('save_load_after', function(e)
            assert(e.key == '18446744073709551615' and e.argument == 2 and e.result == 4294967295)
            assert(e.native_result == nil and e.replayed == nil)
            bsx.log('save after copied')
        end)
        bsx.on('equip_after', function(e)
            assert(e.bucket == 1 and e.index == 2 and e.tag == 3 and e.result == -5 and e.equipment == nil)
            bsx.log('equip after copied')
        end)
        bsx.on('unequip_after', function(e)
            assert(e.bucket == 65535 and e.index == 65535 and e.tag == 9 and e.result == 0)
            bsx.log('unequip after copied')
        end)
        bsx.on('load_request_after', function(e)
            assert(e.requested_stage == 6 and e.previous_stage == 2 and e.current_stage == 5 and e.manager == nil)
            bsx.log('load after copied')
        end)
        bsx.on('weapon_swap_after', function(e)
            assert(e.slot == 1 and e.slot2 == 2 and e.result == 7 and e.equipment == nil)
            bsx.log('swap after copied')
        end)
        bsx.on('movie_after', function(e)
            assert(e.path == 'movie/logo.mp4' and e.path_truncated == false and e.opened == true and e.movie == nil)
            bsx.log('movie after copied')
        end)
        bsx.on('battle_state_after', function(e)
            assert(e.in_battle == true and e.hud == nil)
            bsx.log('battle after copied')
        end)
    )lua", api3);
    Fake fake; Host host(fake.api, root); CHECK(host.start()); fake.frame(); on(host);
    void* const p = reinterpret_cast<void*>(0x40);
    bsx_stat_change_event stat{sizeof stat, BSX_STAT_SOURCE_ACTOR, p, 36, INT64_MIN, p, p};
    bsx_save_load_after_event save{sizeof save, UINT64_MAX, 2, 0, p, UINT32_MAX};
    bsx_equip_after_event equip{sizeof equip, p, 1, 2, 3, p, -5};
    bsx_unequip_after_event unequip{sizeof unequip, p, 0xFFFF, 0xFFFF, 9, p, 0};
    bsx_load_request_after_event load{sizeof load, p, 6, 2, 5};
    bsx_weapon_swap_after_event swap{sizeof swap, p, 1, 2, p, 7};
    bsx_movie_after_event movie{}; movie.struct_size = sizeof movie; movie.movie = p;
    std::strcpy(movie.path, "movie/logo.mp4"); movie.result = 1;
    bsx_battle_state_after_event battle{sizeof battle, p, 1};
    const auto send_all = [&] {
        fake.send(BSX_EVENT_STAT_CHANGE, &stat); fake.send(BSX_EVENT_SAVE_LOAD_AFTER, &save);
        fake.send(BSX_EVENT_EQUIP_AFTER, &equip); fake.send(BSX_EVENT_UNEQUIP_AFTER, &unequip);
        fake.send(BSX_EVENT_LOAD_REQUEST_AFTER, &load); fake.send(BSX_EVENT_WEAPON_SWAP_AFTER, &swap);
        fake.send(BSX_EVENT_MOVIE_AFTER, &movie); fake.send(BSX_EVENT_BATTLE_STATE_AFTER, &battle);
    };
    // These events arrive on the game function's own thread; Lua sees them on the next FRAME.
    std::thread producer(send_all); producer.join();
    CHECK(!fake.logged("stat copied")); fake.frame(2); on(host);
    for (const char* line : {"stat copied", "save after copied", "equip after copied", "unequip after copied",
                             "load after copied", "swap after copied", "movie after copied", "battle after copied"})
        CHECK(fake.logged(line));
    // Payloads shorter than the API-3 struct are dropped, never read past their end.
    const auto count = fake.logs.size();
    stat.struct_size = save.struct_size = equip.struct_size = unequip.struct_size = 4;
    load.struct_size = swap.struct_size = movie.struct_size = battle.struct_size = 4;
    send_all(); fake.frame(3); on(host); CHECK(fake.logs.size() == count);
    // A Lua API 2 script or a BSX API 2 host can't subscribe; neither can a script when BSX has the event off.
    for (const auto api : {2u, 3u}) {
        const auto dir = root / ("old" + std::to_string(api));
        script(dir, "old", R"lua(
            for _, name in ipairs({'stat_change', 'save_load_after', 'equip_after', 'movie_after', 'battle_state_after'}) do
                local ok, err = pcall(bsx.on, name, function() end)
                assert(not ok and err:find('requires Lua and BSX API 3', 1, true))
            end
            bsx.log('old refused')
        )lua", api == 2 ? api3 : R"({"name":"Old","version":"1","lua_api":2})");
        Fake old; old.api.api_version = api; Host old_host(old.api, dir); CHECK(old_host.start()); old.frame(); on(old_host);
        if (api == 3) CHECK(old.logged("old refused")); // the Lua API 2 script ran and was refused
    }
    script(root / "off", "off", "assert(not pcall(bsx.on, 'stat_change', function() end)); bsx.log('stat gate refused')", api3);
    Fake off; off.unavailable = BSX_EVENT_STAT_CHANGE;
    Host off_host(off.api, root / "off"); CHECK(off_host.start()); off.frame(); on(off_host); CHECK(off.logged("stat gate refused"));
}
void request_events(const fs::path& root) {
    script(root, "requests", R"lua(
        bsx.on('title_screen', function() bsx.log('title') end)
        bsx.on('load_request', function(e) bsx.log('load ' .. e.requested_stage .. ' ' .. e.previous_stage) end)
        bsx.on('weapon_swap', function(e) bsx.log('swap ' .. e.slot .. ' ' .. e.slot2) end)
        bsx.on('quick_slot_use', function(e)
            assert(e.actor == nil and e.holder == nil)
            bsx.log('use ' .. e.storage .. ' ' .. e.index .. ' ' .. e.use_parameter .. ' ' .. e.amount)
        end)
        bsx.on('movie', function(e) bsx.log('movie ' .. e.path .. ' ' .. tostring(e.path_truncated)) end)
        bsx.on('battle_state', function(e) bsx.log('battle ' .. tostring(e.in_battle)) end)
        bsx.on('equip_applied', function(e) bsx.log('applied ' .. tostring(e.controlled)) end)
        assert(not pcall(bsx.on, 'world_ready', function() end))
    )lua");
    Fake fake; fake.unavailable = BSX_EVENT_WORLD_READY;
    Host host(fake.api, root); CHECK(host.start());
    fake.frame(); on(host);
    bsx_title_screen_event title{sizeof(title), reinterpret_cast<void*>(0x10)};
    bsx_load_request_event load{sizeof(load), reinterpret_cast<void*>(0x20), 8, 6};
    bsx_weapon_swap_event swap{sizeof(swap), reinterpret_cast<void*>(0x30), 1, 2};
    bsx_quick_slot_use_event use{sizeof(use), reinterpret_cast<void*>(0x40), reinterpret_cast<void*>(0x50), 3, 4, 0xFFFF, 0x123456789ULL};
    bsx_movie_event movie{}; movie.struct_size = sizeof(movie); std::strcpy(movie.path, "movie/logo.mp4");
    bsx_battle_state_event battle{sizeof(battle), reinterpret_cast<void*>(0x60), 1};
    bsx_equipment_applied_event applied{};
    applied.struct_size = sizeof(applied); applied.player_flags = BSX_PLAYER_KNOWN | BSX_PLAYER_CONTROLLED;
    fake.send(BSX_EVENT_TITLE_SCREEN, &title); fake.send(BSX_EVENT_LOAD_REQUEST, &load);
    fake.send(BSX_EVENT_WEAPON_SWAP, &swap); fake.send(BSX_EVENT_QUICK_SLOT_USE, &use);
    fake.send(BSX_EVENT_MOVIE, &movie); fake.send(BSX_EVENT_BATTLE_STATE, &battle);
    fake.send(BSX_EVENT_EQUIP_APPLIED, &applied);
    applied.struct_size = offsetof(bsx_equipment_applied_event, player_flags); // payload without flags
    fake.send(BSX_EVENT_EQUIP_APPLIED, &applied);
    std::string long_path(BSX_MOVIE_PATH_CAPACITY - 1, 'p');
    std::memcpy(movie.path, long_path.c_str(), long_path.size() + 1);
    fake.send(BSX_EVENT_MOVIE, &movie);
    fake.frame(2); on(host);
    for (const char* line : {"title", "load 8 6", "swap 1 2", "use 3 4 65535 4886718345", "movie movie/logo.mp4 false",
                             "battle true", "applied true", "applied nil", "true"})
        CHECK(fake.logged(line));
    CHECK(std::any_of(fake.logs.begin(), fake.logs.end(), [](const auto& s) {
        return s.find("movie ppp") != std::string::npos && s.find(" true") != std::string::npos; }));
}
#include "native_tests.inc"
#include "rules_tests.inc"
#include "rule_examples_tests.inc"
#include "rule_examples_more_tests.inc"
#include "rule_examples_gap_tests.inc"
#include "api8_tests.inc"
#include "api9_tests.inc"
#include "api10_tests.inc"
#include "console_tests.inc"
#include "cosave_tests.inc"
#include "keys_tests.inc"
#include "i18n_tests.inc"
void adapter_decode_tests() {
    unsigned char sr_a0[12]{0x48,0x89,0x83,0xA0,0x01,0x00,0x00,0x48,0x8B,0x5C,0x24,0x20};
    unsigned char sr_a8[12]{0x48,0x89,0x83,0xA8,0x01,0x00,0x00,0x48,0x8B,0x5C,0x24,0x20};
    unsigned char sr_c0[12]{0x48,0x89,0x83,0xC0,0x01,0x00,0x00,0x48,0x8B,0x5C,0x24,0x20};
    unsigned char sr_bad[12]{0x48,0x89,0x83,0xD0,0x01,0x00,0x00,0x48,0x8B,0x5C,0x24,0x20};
    CHECK(match_store_rate_bytes(sr_a0, sizeof sr_a0));
    CHECK(match_store_rate_bytes(sr_a8, sizeof sr_a8));
    CHECK(match_store_rate_bytes(sr_c0, sizeof sr_c0));
    CHECK(!match_store_rate_bytes(sr_bad, sizeof sr_bad));

    unsigned char vis_rsi[7]{0x49,0x8D,0xB5,0x08,0x02,0x00,0x00};
    unsigned char vis_r14[7]{0x4D,0x8D,0xB5,0x08,0x02,0x00,0x00};
    unsigned char vis_bad[7]{0x48,0x8D,0xB5,0x08,0x02,0x00,0x00};
    CHECK(decode_visual_equip_vec_offset(vis_rsi, sizeof vis_rsi) == 0x208u);
    CHECK(decode_visual_equip_vec_offset(vis_r14, sizeof vis_r14) == 0x208u);
    CHECK(decode_visual_equip_vec_offset(vis_bad, sizeof vis_bad) == 0u);

    auto copy_fn = +[](void* dst, const void* src, std::size_t bytes) noexcept -> bool {
        if (!src || reinterpret_cast<std::uintptr_t>(src) < 0x10000ULL) return false;
        __try {
            std::memcpy(dst, src, bytes);
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    };
    auto canon_fn = +[](std::uintptr_t p) noexcept -> bool {
        return p >= 0x10000ULL && p < 0x00007FFFFFFFFFFFULL;
    };
    struct Entry { std::uint32_t pad, key; std::uint16_t row; };
    Entry e1{0, 11002u, 42u};
    std::uintptr_t entries[1]{reinterpret_cast<std::uintptr_t>(&e1)};
    struct alignas(256) Bucket { std::uint32_t count; std::uint32_t pad; std::uint32_t pairs[2]; };
    Bucket buckets[2]{};
    const std::uint32_t bidx = 11002u % 2u;
    buckets[bidx].count = 1;
    buckets[bidx].pairs[0] = 11002u;
    buckets[bidx].pairs[1] = 0u;
    // Legacy +0x48..+0x60 layout vs 1.0.0.3999 +0x58..+0x70 layout.
    std::uint8_t mgr_old[0x80]{};
    std::uint32_t bc = 2, ec = 1;
    std::uintptr_t bp = reinterpret_cast<std::uintptr_t>(buckets), ep = reinterpret_cast<std::uintptr_t>(entries);
    std::memcpy(mgr_old + 0x48, &bc, 4);
    std::memcpy(mgr_old + 0x4C, &ec, 4);
    std::memcpy(mgr_old + 0x58, &bp, 8);
    std::memcpy(mgr_old + 0x60, &ep, 8);
    std::uint16_t found = 0xFFFFu;
    CHECK(find_gimmick_row_in_hash(reinterpret_cast<std::uintptr_t>(mgr_old), 0x48u, 11002u, found, copy_fn, canon_fn) && found == 42u);

    std::uint8_t mgr_3999[0x80]{};
    std::memcpy(mgr_3999 + 0x58, &bc, 4);
    std::memcpy(mgr_3999 + 0x5C, &ec, 4);
    std::memcpy(mgr_3999 + 0x68, &bp, 8);
    std::memcpy(mgr_3999 + 0x70, &ep, 8);
    found = 0xFFFFu;
    CHECK(!find_gimmick_row_in_hash(reinterpret_cast<std::uintptr_t>(mgr_3999), 0x48u, 11002u, found, copy_fn, canon_fn));
    CHECK(find_gimmick_row_in_hash(reinterpret_cast<std::uintptr_t>(mgr_3999), 0x58u, 11002u, found, copy_fn, canon_fn) && found == 42u);

    const unsigned char sync_old[4]{0x8B,0x5E,0x30,0x00};
    const unsigned char sync_3999[4]{0x44,0x8B,0x7B,0x30};
    const unsigned char sync_bad[4]{0x8B,0x5E,0x34,0x00};
    CHECK(decode_light_pack_sync_reg(sync_old, 3) == LightMgrReg::Rsi);
    CHECK(decode_light_pack_sync_reg(sync_3999, 4) == LightMgrReg::Rbx);
    CHECK(decode_light_pack_sync_reg(sync_3999, 3) == LightMgrReg::Unknown);
    CHECK(decode_light_pack_sync_reg(sync_bad, 4) == LightMgrReg::Unknown);

    const unsigned char alt_old[4]{0x8B,0x4E,0x30,0x00};
    const unsigned char alt_3999[4]{0x8B,0x4F,0x30,0x00};
    const unsigned char alt_bad[4]{0x8B,0x4D,0x30,0x00};
    CHECK(decode_light_pack_alt_reg(alt_old, 3) == LightMgrReg::Rsi);
    CHECK(decode_light_pack_alt_reg(alt_3999, 3) == LightMgrReg::Rdi);
    CHECK(decode_light_pack_alt_reg(alt_bad, 3) == LightMgrReg::Unknown);

    // CharCtrlSub48::BuildPushback stack arity (7-arg on <=1.0.0.3850 vs 6-arg on 1.0.0.3999+).
    std::uint8_t pb_6arg[0xB0]{};
    const std::uint8_t pb_pro[] = {0x48,0x89,0x5C,0x24,0x08, 0x57, 0x48,0x83,0xEC,0x70};
    const std::uint8_t pb_mov6[] = {0x48,0x8B,0x8C,0x24,0xA8,0x00,0x00,0x00, 0xC5,0xFB,0x10,0x07, 0xC5,0xFB,0x11,0x01};
    std::memcpy(pb_6arg, pb_pro, sizeof pb_pro);
    std::memcpy(pb_6arg + 0x97, pb_mov6, sizeof pb_mov6);
    std::uint32_t pb_arity = 0;
    CHECK(combat_anim_runtime::detail::parse_build_pushback_arity(pb_6arg, sizeof pb_6arg, pb_arity) && pb_arity == 6u);

    std::uint8_t pb_7arg[0xB0]{};
    std::memcpy(pb_7arg, pb_pro, sizeof pb_pro);
    const std::uint8_t pb_mov7[] = {0x48,0x8B,0x8C,0x24,0xB0,0x00,0x00,0x00, 0xC5,0xFB,0x10,0x07, 0xC5,0xFB,0x11,0x01};
    std::memcpy(pb_7arg + 0x97, pb_mov7, sizeof pb_mov7);
    pb_arity = 0;
    CHECK(combat_anim_runtime::detail::parse_build_pushback_arity(pb_7arg, sizeof pb_7arg, pb_arity) && pb_arity == 7u);

    std::uint8_t pb_bad[0xB0]{};
    std::memcpy(pb_bad, pb_pro, sizeof pb_pro);
    pb_bad[0x9B] = 0xC0u;
    CHECK(!combat_anim_runtime::detail::parse_build_pushback_arity(pb_bad, sizeof pb_bad, pb_arity) && pb_arity == 0u);
    CHECK(!combat_anim_runtime::detail::parse_build_pushback_arity(pb_6arg, 0x20u, pb_arity));

    // ServerAttackActorComponent::PostProcessTargetHitEffects hit_entry offsets (1.0.0.3850 vs 1.0.0.3999+).
    std::uint8_t pp_3999[0xC0]{};
    const std::uint8_t pp_bits_3999[] = {0x41,0xF6,0x80,0xFC,0x01,0x00,0x00,0x01};
    const std::uint8_t pp_flags_3999[] = {0xF6,0x86,0xE4,0x01,0x00,0x00,0x10};
    std::memcpy(pp_3999 + 0x4B, pp_bits_3999, sizeof pp_bits_3999);
    std::memcpy(pp_3999 + 0xA8, pp_flags_3999, sizeof pp_flags_3999);
    std::uintptr_t pp_flags = 0, pp_bits = 0;
    CHECK(combat_anim_runtime::detail::parse_post_process_hit_entry_offsets(pp_3999, sizeof pp_3999, pp_flags, pp_bits));
    CHECK(pp_flags == 0x1E4u && pp_bits == 0x1FCu);

    std::uint8_t pp_3850[0xC0]{};
    const std::uint8_t pp_bits_3850[] = {0x41,0xF6,0x80,0xD8,0x01,0x00,0x00,0x01};
    const std::uint8_t pp_flags_3850[] = {0xF6,0x86,0xC0,0x01,0x00,0x00,0x10};
    std::memcpy(pp_3850 + 0x4B, pp_bits_3850, sizeof pp_bits_3850);
    std::memcpy(pp_3850 + 0xA8, pp_flags_3850, sizeof pp_flags_3850);
    CHECK(combat_anim_runtime::detail::parse_post_process_hit_entry_offsets(pp_3850, sizeof pp_3850, pp_flags, pp_bits));
    CHECK(pp_flags == 0x1C0u && pp_bits == 0x1D8u);

    std::uint8_t pp_bad[0xC0]{};
    CHECK(!combat_anim_runtime::detail::parse_post_process_hit_entry_offsets(pp_bad, sizeof pp_bad, pp_flags, pp_bits));
    CHECK(pp_flags == 0u && pp_bits == 0u);
}
int main(int argc, char** argv) {
    try {
        std::cout.setf(std::ios::unitbuf);
        CHECK(argc == 3);
        const std::string which = argv[1];
        // Each run gets a new bounded directory; no recursive cleanup or external files.
        const auto unique_tag = std::to_string(GetCurrentProcessId()) + "-" +
            std::to_string(static_cast<unsigned long long>(std::chrono::steady_clock::now().time_since_epoch().count()));
        const auto root = fs::absolute(fs::u8path(argv[2])) / unique_tag;
        fs::create_directories(root);
        if (which == "sandbox") sandbox(root);
        else if (which == "filesystem") filesystem(root);
        else if (which == "memory") memory(root);
        else if (which == "timeout_interpreted") timeout(root, false);
        else if (which == "timeout_jit") timeout(root, true);
        else if (which == "isolation") isolation(root);
        else if (which == "manifest") manifests(root);
        else if (which == "lifecycle") lifecycle(root);
        else if (which == "diagnostics") diagnostics(root);
        else if (which == "modules") modules(root);
        else if (which == "game") game(root);
        else if (which == "examples") examples(root);
        else if (which == "read_perf") read_perf(root);
        else if (which == "read_cache") read_cache(root);
        else if (which == "inventory") inventory(root);
        else if (which == "inventory_snapshots") inventory_snapshots_test(root);
        else if (which == "inventory_snapshot_races") inventory_snapshot_races_test(root);
        else if (which == "outfits") outfits_test(root);
        else if (which == "inventory_dump") inventory_dump_test(root);
        else if (which == "reads") reads(root);
        else if (which == "world_reads") world_reads(root);
        else if (which == "world_requirements_path") world_requirements(root,false);
        else if (which == "world_requirements_terms") world_requirements(root,true);
        else if (which == "definition_browse") definition_browse(root);
        else if (which == "scope_reads") scope_reads(root);
        else if (which == "snapshot_provider") snapshot_provider_test(root);
        else if (which == "focused_player") focused_player_test(root);
        else if (which == "character_changed") character_changed_test(root);
        else if (which == "server_commands") server_commands_test(root);
        else if (which == "world_service") world_service_test(root);
        else if (which == "api4") api4_test(root);
        else if (which == "ui") ui_test(root);
        else if (which == "player_state") player_state_test(root);
        else if (which == "where_am_i") where_am_i_test(root);
        else if (which == "positions") positions_test(root);
        else if (which == "waypoints") waypoints_test(root);
        else if (which == "changes_permissions") changes_permissions(root);
        else if (which == "changes_native") changes_native(root);
        else if (which == "requests") requests(root);
        else if (which == "request_observer") request_observer_test(root);
        else if (which == "equip_toggle") equip_toggle_test(root);
        else if (which == "use_item") use_item_requests(root);
        else if (which == "use_item_after") use_item_after(root);
        else if (which == "quick_potion") quick_potion_test(root);
        else if (which == "stat_requests") stat_requests(root);
        else if (which == "heal_hotkey") heal_hotkey_test(root);
        else if (which == "policies") policies_test(root);
        else if (which == "policy_chain") policy_chain(root);
        else if (which == "weather_dial") weather_dial_test(root);
        else if (which == "native_permissions") native_permissions(root);
        else if (which == "native_memory") native_memory(root);
        else if (which == "native_patches") native_patches(root);
        else if (which == "native_faults") native_faults(root);
        else if (which == "native_limits") native_limits(root);
        else if (which == "native_finalizers") native_finalizers(root);
        else if (which == "rules_engine") rules_engine();
        else if (which == "native_rules") native_rules(root);
        else if (which == "rule_examples") {
            instant_interact_example(root / "interact"); gather_rates_example(root / "gather");
            infinite_items_example(root / "infinite"); stack_limits_example(root / "stacks");
        }
        else if (which == "rule_examples_more") {
            stat_factors_example(root / "stats"); durability_wear_example(root / "wear");
            ammo_saving_example(root / "ammo"); flight_freedom_example(root / "flight");
            aerial_maneuver_example(root / "aerial"); skill_gain_example(root / "skill");
            bounty_carry_example(root / "carry");
            menu_pause_example(root / "menu"); slow_motion_example(root / "slow");
        }
        else if (which == "rule_examples_gap") {
            flight_cooldown_preview_example(root / "flight_cooldown_preview");
            mobility_jitter_guard_example(root / "mobility_jitter_guard");
            onfoot_reload_predicate_example(root / "onfoot_reload_predicate");
            mounted_reload_predicate_example(root / "mounted_reload_predicate");
            motion_smooth_history_example(root / "motion_smooth_history");
            menu_first_descriptor_example(root / "menu_first_descriptor");
            blackstar_stays_example(root / "blackstar"); wind_tuning_example(root / "wind");
            gear_transition_example(root / "gear"); marker_observer_example(root / "marker");
            combat_hold_probe_example(root / "combat_hold_probe");
            keyed_row_atomicity_test();
            pass5_claim_and_buffer_limits_test();
            mobility_elapsed_wrap_test();
            reload_predicate_limits_test(root / "reload_predicate_limits");
            menu_instant_smoothing_example(root / "menu"); slow_motion_ramp_example(root / "ramp");
            skill_cap_rule_example(root / "skill"); catch_types_example(root / "catch");
            pet_loose_toggle_example(root / "pet"); pet_body_toggle_example(root / "pet_body");
            item_gain_factor_example(root / "item_gain");
            palm_boost_example(root / "palm_boost"); legacy_motion_compensation_example(root / "legacy_motion");
            motion_direction_step_example(root / "motion_direction_step");
            horse_display_limit_example(root / "horse_display_limit");
            wind_result_example(root / "wind_result");
            marker_guard_window_example(root / "marker_guard");
            infinite_items_exact_example(root / "infinite_exact");
            clock_fast_forward_example(root / "clock_fast"); clock_slow_preview_example(root / "clock_slow");
        }
        else if (which == "api8") api8_tests(root);
        else if (which == "api9") { adapter_decode_tests(); api9_tests(root); }
        else if (which == "api10") api10_tests(root);
        else if (which == "bus_service") bus_service_tests(root);
        else if (which == "config") configs(root);
        else if (which == "reload") reload(root);
        else if (which == "debounce") debounce(root);
        else if (which == "reload_capacity") reload_capacity(root);
        else if (which == "libraries") libraries(root);
        else if (which == "request_events") request_events(root);
        else if (which == "world_ready") world_ready(root);
        else if (which == "combat_events") combat_events(root);
        else if (which == "after_events") after_events(root);
        else if (which == "console") console_test(root);
        else if (which == "dev_bridge") dev_bridge_test(root);
        else if (which == "cosave") cosave_test(root);
        else if (which == "keys") keys_test(root);
        else if (which == "i18n") i18n_tests(root);
        else CHECK(false);
        std::cout << "PASS " << which << '\n'; return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
