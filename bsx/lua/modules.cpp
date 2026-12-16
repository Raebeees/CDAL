// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "host_internal.hpp"
#include "audio_banks.hpp"
#include "audio_module.hpp"
#include "request_observer.hpp"
#include "transform_math.hpp"
#include "photo_pose_core.hpp"
#include <cassert>
#include <cctype>
#include <windows.h>
#include <psapi.h>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <stdexcept>

namespace bsx::lua {
namespace {
bool query_read_region(std::uintptr_t address, ReadRegion& out) noexcept {
    MEMORY_BASIC_INFORMATION region{};
    if (!VirtualQuery(reinterpret_cast<const void*>(address), &region, sizeof region)) return false;
    out = {reinterpret_cast<std::uintptr_t>(region.BaseAddress), region.RegionSize, region.State, region.Protect};
    return true;
}
}
thread_local ReadScope* ReadScope::current_ = nullptr;
ReadScope::ReadScope(ReadQuery query) noexcept
    : previous_(current_), query_(query ? query : query_read_region) { current_ = this; }
ReadScope::~ReadScope() {
    current_ = previous_;
    // A nested callback may have changed mappings used by its caller.
    if (previous_) previous_->count_ = previous_->next_ = 0;
}
// Validate only the containing region, not bytes after a caller's early exit
// (e.g. a NUL at the last readable byte). A larger range loops over its regions.
std::size_t readable_prefix(std::uintptr_t address, std::size_t size) noexcept {
    if (!address || !size || address > UINTPTR_MAX - (size - 1)) return 0;
    auto* scope = ReadScope::current_;
    if (scope) for (std::size_t i = 0; i < scope->count_; ++i) {
        const auto& region = scope->regions_[i];
        if (address >= region.base && address - region.base < region.size)
            return std::min(size, region.size - (address - region.base));
    }
    ReadRegion region;
    if (!(scope ? scope->query_ : query_read_region)(address, region) ||
        region.state != MEM_COMMIT || (region.protection & (PAGE_NOACCESS | PAGE_GUARD)) ||
        !(region.protection & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY |
                              PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) ||
        !region.size || region.base > address || region.base > UINTPTR_MAX - (region.size - 1) ||
        address - region.base >= region.size) return 0;
    if (scope) {
        scope->regions_[scope->next_] = region;
        scope->next_ = (scope->next_ + 1) % scope->regions_.size();
        scope->count_ = std::min(scope->count_ + 1, scope->regions_.size());
    }
    return std::min(size, region.size - (address - region.base));
}
bool readable_range(std::uintptr_t address, std::size_t size) noexcept {
    if (!address || !size || address > UINTPTR_MAX - (size - 1)) return false;
    auto cursor = address;
    const auto last = address + size - 1;
    while (cursor <= last) {
        const auto span = readable_prefix(cursor, last - cursor + 1);
        if (!span) return false;
        if (span == last - cursor + 1) break;
        cursor += span;
    }
    return true;
}
// Only for a range readable_range() accepted: the copy still survives a page that changed since.
bool checked_copy(std::uintptr_t address, void* out, std::size_t size) noexcept {
    __try { std::memcpy(out, reinterpret_cast<const void*>(address), size); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    return true;
}
bool guarded_read(std::uintptr_t address, void* out, std::size_t size) noexcept {
    // Cached VirtualQuery metadata is just a preflight. Pages can change at any time.
    return readable_range(address, size) && checked_copy(address, out, size);
}
bool writable_range(std::uintptr_t address, std::size_t size) noexcept {
    if (!address || !size || address > UINTPTR_MAX - (size - 1)) return false;
    auto cursor = address;
    const auto last = address + size - 1;
    while (cursor <= last) {
        MEMORY_BASIC_INFORMATION region{};
        if (!VirtualQuery(reinterpret_cast<const void*>(cursor), &region, sizeof region) ||
            region.State != MEM_COMMIT || (region.Protect & (PAGE_NOACCESS | PAGE_GUARD)) ||
            ((region.Protect & 0xff) != PAGE_READWRITE && (region.Protect & 0xff) != PAGE_WRITECOPY)) return false;
        const auto base = reinterpret_cast<std::uintptr_t>(region.BaseAddress);
        if (!region.RegionSize || base > UINTPTR_MAX - (region.RegionSize - 1)) return false;
        const auto end = base + region.RegionSize - 1;
        if (end >= last) break;
        cursor = end + 1;
    }
    return true;
}
namespace {
constexpr double exact_integer = 9007199254740991.0;
Script& script(lua_State* L) {
    void* ud = nullptr; lua_getallocf(L, &ud); return *static_cast<Script*>(ud);
}
std::string_view text(lua_State* L, int index, std::size_t limit = 256) {
    luaL_checktype(L, index, LUA_TSTRING);
    std::size_t size = 0;
    const char* bytes = lua_tolstring(L, index, &size);
    if (size > limit || std::memchr(bytes, 0, size)) luaL_error(L, "invalid text argument");
    return {bytes, size};
}
int failure(lua_State* L, const char* why) {
    lua_pushnil(L); lua_pushstring(L, why); return 2;
}
int push_address(lua_State* L, std::uintptr_t value, const char* why, bool native_pointer = false) {
    if (!value) return failure(L, *why ? why : "unresolved");
    if (native_pointer) { lua_pushlightuserdata(L, reinterpret_cast<void*>(value)); return 1; }
    if (value > static_cast<std::uintptr_t>(exact_integer)) return failure(L, "address exceeds exact numeric range");
    lua_pushnumber(L, static_cast<double>(value)); return 1;
}
int address(lua_State* L) {
    const auto name = text(L, 1);
    auto& s = script(L);
    if (std::find(s.manifest.ids.begin(), s.manifest.ids.end(), name) == s.manifest.ids.end())
        return failure(L, "ID not listed in script.json needs_ids");
    std::uintptr_t value = 0;
    try {
        const auto result = s.owner.requirements.address
            ? s.owner.requirements.address(s.owner.requirements.user, name) : Address{0, "address adapter unavailable"};
        value = result.value; s.scratch = result.status;
    } catch (...) { s.scratch = "address lookup failed"; }
    if (lua_tointeger(L, lua_upvalueindex(1))) { lua_pushlstring(L, s.scratch.data(), s.scratch.size()); return 1; }
    return push_address(L, value, s.scratch.c_str(), s.native_allowed);
}
int pack_address(lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE); // colon call: pack:address(site)
    const auto site = text(L, 2);
    const auto name = text(L, lua_upvalueindex(1), 240);
    auto& s = script(L);
    const auto pack = s.packs.find(name);
    if (pack == s.packs.end()) return failure(L, "pack not listed in script.json");
    const auto entry = pack->second.find(site);
    if (entry == pack->second.end()) return failure(L, "unknown pack site");
    if (lua_toboolean(L, lua_upvalueindex(2))) {
        lua_pushlstring(L, entry->second.status.data(), entry->second.status.size()); return 1;
    }
    return push_address(L, entry->second.value, entry->second.status.c_str(), s.native_allowed);
}
int pack(lua_State* L) {
    const auto name = text(L, 1, 240);
    if (script(L).packs.find(name) == script(L).packs.end()) return failure(L, "pack not listed in script.json");
    lua_newtable(L);
    for (int status = 0; status < 2; ++status) {
        lua_pushvalue(L, 1); lua_pushboolean(L, status); lua_pushcclosure(L, pack_address, 2);
        lua_setfield(L, -2, status ? "status" : "address");
    }
    return 1;
}
// Lua API 2. An offset ID's value, with the same needs_ids allowlist as cdal.address.
int value(lua_State* L) {
    const auto name = text(L, 1);
    auto& s = script(L);
    if (std::find(s.manifest.ids.begin(), s.manifest.ids.end(), name) == s.manifest.ids.end())
        return failure(L, "ID not listed in script.json needs_ids");
    Value result{false, 0, "value adapter unavailable"};
    try {
        if (s.owner.requirements.value) result = s.owner.requirements.value(s.owner.requirements.user, name);
    } catch (...) { result = {false, 0, "value lookup failed"}; }
    s.scratch = result.status;
    if (!result.ok) return failure(L, s.scratch.c_str());
    if (result.value > static_cast<uint64_t>(exact_integer)) return failure(L, "value exceeds exact numeric range");
    lua_pushnumber(L, static_cast<double>(result.value)); return 1;
}

// Lua API 2 game helpers: fixed pointer walks over declared IDs, read-only and guarded. Each step
// that fails says why (an ID not in needs_ids, unresolved, a null or unreadable pointer).
class Walk {
public:
    explicit Walk(Script& s) : s_(s) {}
    bool address(std::string_view name, std::uintptr_t& out) {
        if (!listed(name)) return false;
        uint32_t matched = 0;
        if (!build(matched)) return false;
        Address a{0, "address adapter unavailable"};
        try {
            if (s_.owner.requirements.address) a = s_.owner.requirements.address(s_.owner.requirements.user, name);
        } catch (...) { a = {0, "address lookup failed"}; }
        if (!a.value || (a.status != "resolved" && a.status != "verified"))
            return fail(std::string(name) + ": " + (a.status.empty() ? "unresolved" : a.status));
        out = a.value; return true;
    }
    // Follows the pointer member `name` of the object at `at`.
    bool member(std::uintptr_t at, std::string_view name, std::uintptr_t& out) {
        std::uintptr_t offset = 0;
        if (!value(name, offset)) return false;
        if (at > UINTPTR_MAX - offset) return fail(std::string(name) + ": address overflow");
        return pointer(at + offset, std::string("no pointer at ") + std::string(name), out);
    }
    bool value(std::string_view name, std::uintptr_t& out) {
        if (!listed(name)) return false;
        uint32_t matched = 0;
        if (!build(matched)) return false;
        Value v{false, 0, "value adapter unavailable"};
        try {
            if (s_.owner.requirements.value) v = s_.owner.requirements.value(s_.owner.requirements.user, name);
        } catch (...) { v = {false, 0, "value lookup failed"}; }
        if (!v.ok || (v.status != "resolved" && v.status != "verified")) return fail(std::string(name) + ": " + v.status);
        if (v.value > static_cast<uint64_t>(exact_integer)) return fail(std::string(name) + ": value exceeds exact numeric range");
        out = static_cast<std::uintptr_t>(v.value); return true;
    }
    // value() that leaves no failure reason behind when the ID has no stored value.
    bool optional_value(std::string_view name, std::uintptr_t& out) {
        if (!why_.empty()) return false;
        if (!value(name, out)) { why_.clear(); return false; }
        return true;
    }
    // address() that leaves no failure reason behind when the ID is unlisted or unavailable.
    bool optional_address(std::string_view name, std::uintptr_t& out) {
        if (!why_.empty()) return false;
        if (!address(name, out)) { why_.clear(); return false; }
        return true;
    }
    bool pointer(std::uintptr_t at, const std::string& what, std::uintptr_t& out) {
        std::uintptr_t p = 0;
        if (!guarded_read(at, &p, sizeof p)) return fail("unreadable: " + what);
        if (!p) return fail(what);
        if (p > static_cast<std::uintptr_t>(exact_integer)) return fail("pointer exceeds exact numeric range");
        out = p; return true;
    }
    template<class T> bool read(std::uintptr_t at, std::uintptr_t offset, T& out, const char* what) {
        if (at > UINTPTR_MAX - offset) return fail(std::string(what) + ": address overflow");
        if (!guarded_read(at + offset, &out, sizeof out)) return fail(std::string("unreadable: ") + what);
        return true;
    }
    bool player(std::uintptr_t& actor) {
        std::uintptr_t global = 0, world = 0, manager = 0;
        return address("WorldSystem::sInstance", global) && pointer(global, "no world yet", world) &&
            member(world, "WorldSystem::ActorManager", manager) &&
            member(manager, "ClientActorManager::ControlledActor", actor);
    }
    bool build(uint32_t& out) {
        try {
            out = s_.owner.requirements.exact_build
                ? s_.owner.requirements.exact_build(s_.owner.requirements.user) : 0;
        } catch (...) { out = 0; }
        return out != 0
            ? true : fail("read layout requires an exact checked game build");
    }
    int result(lua_State* L, std::uintptr_t value) {
        if (!why_.empty()) { s_.scratch = why_; return failure(L, s_.scratch.c_str()); }
        lua_pushnumber(L, static_cast<double>(value)); return 1;
    }
    const std::string& reason() const { return why_; }
    bool reject(const char* why) { return fail(why); }
private:
    bool listed(std::string_view name) {
        if (std::find(s_.manifest.ids.begin(), s_.manifest.ids.end(), name) != s_.manifest.ids.end()) return true;
        // The 2.05/2.06 definition-table shapes (read_helpers.inc, RowShape) are declared by the old names.
        if ((name == "DefinitionTable::RowEntries" || name == "DefinitionEntry::Row") &&
            std::find(s_.manifest.ids.begin(), s_.manifest.ids.end(), "DefinitionTable::CachedRows") != s_.manifest.ids.end())
            return true;
        // The cutscene-handle reader from 1.0.0.3999 on (cutscene_handle.hpp) is declared by 334.
        if ((name == "ClientSequencerStageManager::GetCutsceneHandle" || name == "ReadLockScope::Acquire" ||
             name == "Actor::CallTransformSyncSlot40" || name == "ClientTransformSyncActorComponent::StageRef_Release") &&
            std::find(s_.manifest.ids.begin(), s_.manifest.ids.end(), "ClientActor::GetCutsceneHandle") != s_.manifest.ids.end())
            return true;
        if (name == "DefinitionEntry::InternalName" &&
            std::find(s_.manifest.ids.begin(), s_.manifest.ids.end(), "DefinitionRow::InternalName") != s_.manifest.ids.end())
            return true;
        return fail(std::string(name) + " not listed in script.json needs_ids");
    }
    bool fail(std::string why) { if (why_.empty()) why_ = std::move(why); return false; }
    Script& s_;
    std::string why_;
};
bool exact_address(lua_State* L, int index, std::uintptr_t& out) {
    if (lua_type(L, index) != LUA_TNUMBER) return false;
    const double number = lua_tonumber(L, index);
    if (!std::isfinite(number) || number <= 0 || number > exact_integer || number != std::floor(number)) return false;
    out = static_cast<std::uintptr_t>(number); return true;
}
// game.player(): the controlled character's actor.
int game_player(lua_State* L) {
    Walk w(script(L));
    std::uintptr_t actor = 0;
    (void)w.player(actor);
    return w.result(L, actor);
}
// game.equipment(actor): the actor's equipment component, checked against its vtable ID.
int game_equipment(lua_State* L) {
    std::uintptr_t actor = 0;
    if (!exact_address(L, 1, actor)) return failure(L, "actor must be an exact positive integer address");
    Walk w(script(L));
    std::uintptr_t table = 0, equipment = 0, vtable = 0, expected = 0;
    if (w.member(actor, "Actor::Components", table) && w.member(table, "ActorComponents::Equipment", equipment) &&
        w.address("pa::ClientEquipSlotActorComponent::vftable", expected) &&
        w.pointer(equipment, "equipment component has no vtable", vtable) && vtable != expected)
        return failure(L, "not an equipment component (vtable differs from pa::ClientEquipSlotActorComponent::vftable)");
    return w.result(L, equipment);
}
// game.stats(actor): the actor's stat container (what the StatusComponent IDs take).
int game_stats(lua_State* L) {
    std::uintptr_t actor = 0;
    if (!exact_address(L, 1, actor)) return failure(L, "actor must be an exact positive integer address");
    Walk w(script(L));
    std::uintptr_t table = 0, status = 0, container = 0;
    (void)(w.member(actor, "Actor::Components", table) && w.member(table, "ActorComponents::Status", status) &&
           w.member(status, "CommonStatusActorComponent::StatContainer", container));
    return w.result(L, container);
}

// Retained native diagnostic leaf; stats_add does not invoke it until a checked
// client-to-server request path exists. No target address is exposed to Lua.
using StatClock = std::int64_t (*)();
using ApplyStatDelta = void (*)(void*, std::uint16_t, std::int64_t, std::int64_t, void*,
                               std::uint8_t, std::uint8_t, std::uint8_t, std::uint8_t, std::uint8_t, std::uint64_t*);
struct NativeFault {
    DWORD code = 0;
    std::uintptr_t address = 0, access_address = 0;
    ULONG_PTR access_type = 0, in_page_status = 0;
    bool has_access = false, has_in_page_status = false;
    const char* phase = "clock";
};
// Copy the record before SEH unwinds. No allocation, Lua call, or C++ object
// requiring destruction belongs in the filter/leaf. Preserve LuaJIT unwinding.
int native_exception_filter(EXCEPTION_POINTERS* info, NativeFault* fault) {
    const auto* record = info->ExceptionRecord;
    switch (record->ExceptionCode) {
    case EXCEPTION_ACCESS_VIOLATION: case EXCEPTION_IN_PAGE_ERROR:
    case EXCEPTION_ILLEGAL_INSTRUCTION: case EXCEPTION_PRIV_INSTRUCTION:
    case EXCEPTION_INT_DIVIDE_BY_ZERO: case EXCEPTION_INT_OVERFLOW:
    case EXCEPTION_FLT_DIVIDE_BY_ZERO: case EXCEPTION_FLT_INVALID_OPERATION: case EXCEPTION_FLT_OVERFLOW:
        fault->code = record->ExceptionCode;
        fault->address = reinterpret_cast<std::uintptr_t>(record->ExceptionAddress);
        if ((fault->code == EXCEPTION_ACCESS_VIOLATION || fault->code == EXCEPTION_IN_PAGE_ERROR) &&
            record->NumberParameters >= 2) {
            fault->has_access = true;
            fault->access_type = record->ExceptionInformation[0];
            fault->access_address = record->ExceptionInformation[1];
        }
        if (fault->code == EXCEPTION_IN_PAGE_ERROR && record->NumberParameters >= 3) {
            fault->has_in_page_status = true;
            fault->in_page_status = record->ExceptionInformation[2];
        }
        return EXCEPTION_EXECUTE_HANDLER;
    default: return EXCEPTION_CONTINUE_SEARCH;
    }
}
void call_change_seh(StatChange* call, NativeFault* fault) {
    __try {
        fault->phase = "clock";
        const auto now = reinterpret_cast<StatClock>(call->clock)();
        fault->phase = "apply";
        reinterpret_cast<ApplyStatDelta>(call->apply)(reinterpret_cast<void*>(call->container), 0, now, call->delta,
            nullptr, 0, 0, 0x13, 0x0a, 0, &call->result);
    } __except (native_exception_filter(GetExceptionInformation(), fault)) {}
}
std::string native_fault_reason(const NativeFault& fault, const char* operation = "native stat change") {
    char text[160], path[MAX_PATH]{};
    HMODULE module = nullptr;
    std::snprintf(text, sizeof text, "%s fault 0x%08lX during %s at ", operation, fault.code, fault.phase);
    std::string reason(text);
    DWORD length = 0;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                          reinterpret_cast<LPCSTR>(fault.address), &module))
        length = GetModuleFileNameA(module, path, MAX_PATH);
    if (length && length < MAX_PATH) {
        const char* name = std::strrchr(path, '\\');
        std::snprintf(text, sizeof text, "+0x%llX", static_cast<unsigned long long>(
            fault.address - reinterpret_cast<std::uintptr_t>(module)));
        reason += name ? name + 1 : path; reason += text;
    } else {
        std::snprintf(text, sizeof text, "0x%llX (module unavailable)", static_cast<unsigned long long>(fault.address));
        reason += text;
    }
    if (fault.has_access) {
        const char* access = fault.access_type == 0 ? "read" : fault.access_type == 1 ? "write" :
                             fault.access_type == 8 ? "execute" : "unknown";
        std::snprintf(text, sizeof text, "; access=%s type=%llu address=0x%llX", access,
                      static_cast<unsigned long long>(fault.access_type), static_cast<unsigned long long>(fault.access_address));
        reason += text;
    } else reason += "; access=unavailable";
    if (fault.has_in_page_status) {
        std::snprintf(text, sizeof text, "; in_page_status=0x%08llX", static_cast<unsigned long long>(fault.in_page_status));
        reason += text;
    }
    std::snprintf(text, sizeof text, "; tid=%lu", GetCurrentThreadId());
    return reason + text;
}
int lua_call_seh(lua_State* L, lua_CFunction fn, void* user, NativeFault* fault) {
    __try { return lua_cpcall(L, fn, user); }
    __except (native_exception_filter(GetExceptionInformation(), fault)) { return LUA_ERRRUN; }
}
void lua_close_seh(lua_State* L, NativeFault* fault) {
    __try { lua_close(L); }
    __except (native_exception_filter(GetExceptionInformation(), fault)) {}
}
bool write_seh(std::uintptr_t address, const void* bytes, std::size_t size, NativeFault* fault) {
    __try { std::memcpy(reinterpret_cast<void*>(address), bytes, size); return true; }
    __except (native_exception_filter(GetExceptionInformation(), fault)) { return false; }
}
bool row_argument(lua_State* L, int index, uint32_t& row);
const char* server_command_gate(Script& s, const char* unavailable_msg) {
    if (!s.native_failure.empty()) return s.native_failure.c_str();
    if (!s.changes_allowed) return "changes permission is not active";
    if (s.stopping) return "changes are unavailable during unload";
    if (std::this_thread::get_id() != s.owner.game_thread) return "changes require the game thread";
    if (!s.owner.limits.server_commands) return unavailable_msg;
    if (!s.owner.requirements.exact_build || !s.owner.requirements.exact_build(s.owner.requirements.user))
        return "server stat queue requires exact game build match";
    if (!s.owner.world_ready.load(std::memory_order_acquire))
        return "world is not ready";
    if (s.owner.requirements.install_server_queue && !s.owner.server_queue_ready)
        return s.owner.server_queue_error.empty() ? "server command queue not installed" : s.owner.server_queue_error.c_str();
    return nullptr;
}
const char* photo_change_gate(Script& s, bool require_world_ready) {
    if (!s.native_failure.empty()) return s.native_failure.c_str();
    if (!s.changes_allowed) return "changes permission is not active";
    if (s.console) return "changes are unavailable from the console";
    if (s.stopping) return "changes are unavailable during unload";
    if (std::this_thread::get_id() != s.owner.game_thread) return "changes require the game thread";
    if (!s.owner.requirements.exact_build || !s.owner.requirements.exact_build(s.owner.requirements.user))
        return "photo studio requires exact game build match";
    if (require_world_ready && !s.owner.world_ready.load(std::memory_order_acquire))
        return "world is not ready";
    return nullptr;
}
int stats_add(lua_State* L) {
    auto& s = script(L);
    uint32_t stat_id = 0;
    if (!row_argument(L, 1, stat_id))
        return failure(L, "stat_id must be an integer from 0 through 65534");
    const double delta = lua_type(L, 2) == LUA_TNUMBER ? lua_tonumber(L, 2) : 0;
    if (!std::isfinite(delta) || delta == 0 || delta != std::floor(delta) || std::abs(delta) > 1000000)
        return failure(L, "delta must be a nonzero integer in -1000000..1000000");
    if (const auto why = server_command_gate(s, "stat request semantics and FRAME calling context are not verified"))
        return failure(L, why);
    if (!s.owner.requirements.queue_stat_add)
        return failure(L, "stat request semantics and FRAME calling context are not verified");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.queue_stat_add(s.owner.requirements.user, stat_id, static_cast<int64_t>(delta), reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed to queue server stat command" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int stats_add_actor(lua_State* L) {
    auto& s = script(L);
    const double raw_key = lua_type(L, 1) == LUA_TNUMBER ? lua_tonumber(L, 1) : -1;
    if (!std::isfinite(raw_key) || raw_key < 1 || raw_key > UINT32_MAX || raw_key != std::floor(raw_key))
        return failure(L, "actor_key must be a nonzero unsigned 32-bit integer");
    uint32_t stat_id = 0;
    if (!row_argument(L, 2, stat_id))
        return failure(L, "stat_id must be an integer from 0 through 65534");
    const double delta = lua_type(L, 3) == LUA_TNUMBER ? lua_tonumber(L, 3) : 0;
    if (!std::isfinite(delta) || delta == 0 || delta != std::floor(delta) || std::abs(delta) > 100000000)
        return failure(L, "delta must be a nonzero integer in -100000000..100000000");
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (!s.owner.requirements.queue_actor_stat_add)
        return failure(L, "actor stat command queue unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.queue_actor_stat_add(
            s.owner.requirements.user, static_cast<uint32_t>(raw_key), stat_id, static_cast<int64_t>(delta), reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed to queue actor stat command" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
static uint32_t damage_u32(lua_State* L, int pos) {
    const double n = lua_type(L, pos) == LUA_TNUMBER ? lua_tonumber(L, pos) : 0;
    return n >= 1 && n <= UINT32_MAX && std::floor(n) == n ? static_cast<uint32_t>(n) : 0;
}

int combat_damage_actor(lua_State* L) {
    auto& s = script(L);
    const auto target = damage_u32(L, 1), hp = damage_u32(L, 2), source = damage_u32(L, 3);
    if (lua_gettop(L) != 3 || !target || !source || source == target || !hp || hp > 100000)
        return failure(L, "expected target key, whole HP 1..100000 and a different controlled actor key");
    if (const auto why = server_command_gate(s, "ability damage requires ServerCommands=1")) return failure(L, why);
    if (!s.owner.limits.snapshot_provider) return failure(L, "ability damage requires SnapshotProvider=1");
    const auto& r = s.owner.requirements;
    if (!r.queue_damage || !r.damage_result) return failure(L, "ability damage unavailable");
    std::string reason;
    uint32_t ticket = 0;
    bool ok;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = r.queue_damage(r.user, s.spawn_owner, source, target, hp, ticket, reason);
    }
    if (!ok || !ticket) return failure(L, reason.empty() ? "damage request refused" : reason.c_str());
    lua_pushnumber(L, ticket);
    return 1;
}

int combat_damage_result(lua_State* L) {
    auto& s = script(L);
    const auto ticket = damage_u32(L, 1);
    if (lua_gettop(L) != 1 || !ticket) return failure(L, "expected damage ticket");
    if (const auto why = server_command_gate(s, "ability damage requires ServerCommands=1")) return failure(L, why);
    const auto& r = s.owner.requirements;
    DamageResult result{};
    if (!r.damage_result || !r.damage_result(r.user, s.spawn_owner, ticket, result))
        return failure(L, "damage ticket unavailable or expired");
    const char* status = "unavailable";
    switch (result.state) {
        case DamageResult::State::Pending: status = "pending"; break;
        case DamageResult::State::Stale: status = "stale"; break;
        case DamageResult::State::Unavailable: break;
        case DamageResult::State::Rejected: status = "rejected"; break;
        case DamageResult::State::Applied: status = "applied"; break;
        case DamageResult::State::Fault: status = "fault"; break;
        case DamageResult::State::NoScope: status = "no_scope"; break;
    }
    lua_createtable(L, 0, 7);
    lua_pushstring(L, status); lua_setfield(L, -2, "state");
    lua_pushnumber(L, result.target); lua_setfield(L, -2, "actor_key");
    if (result.before >= 0) { lua_pushnumber(L, result.before / 1000.0); lua_setfield(L, -2, "before_hp"); }
    if (result.after >= 0) { lua_pushnumber(L, result.after / 1000.0); lua_setfield(L, -2, "after_hp"); }
    if (result.state == DamageResult::State::Applied || result.state == DamageResult::State::Rejected) {
        lua_pushboolean(L, result.dead); lua_setfield(L, -2, "dead_flag");
        lua_pushnumber(L, result.wait_ms); lua_setfield(L, -2, "wait_ms");
        lua_pushstring(L, result.requested_pass ? "requested" : "periodic"); lua_setfield(L, -2, "pass");
    } else if (result.state == DamageResult::State::Fault && result.fault_stage) {
        lua_pushstring(L, result.fault_stage); lua_setfield(L, -2, "fault_stage");
    }
    return 1;
}

int equipment_equip(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    uint32_t bucket = 0;
    if (!row_argument(L, 1, bucket))
        return failure(L, "bucket must be an integer from 0 through 65534");
    const double idx = lua_type(L, 2) == LUA_TNUMBER ? lua_tonumber(L, 2) : -1;
    if (!std::isfinite(idx) || idx < 0 || idx > 32767 || idx != std::floor(idx))
        return failure(L, "index must be an integer from 0 through 32767");
    uint16_t slot_tag = 0xFFFFu;
    if (!lua_isnoneornil(L, 3)) {
        uint32_t raw_tag = 0;
        if (!row_argument(L, 3, raw_tag))
            return failure(L, "slot_tag must be nil or an integer from 0 through 65534");
        slot_tag = static_cast<uint16_t>(raw_tag);
    }
    if (!s.owner.requirements.queue_equip)
        return failure(L, "equipment queue unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.queue_equip(
            s.owner.requirements.user, static_cast<uint16_t>(bucket), static_cast<uint16_t>(idx), slot_tag, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed to queue equip action" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int equipment_unequip(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    uint32_t slot_tag = 0;
    if (!row_argument(L, 1, slot_tag))
        return failure(L, "slot_tag must be an integer from 0 through 65534");
    if (!s.owner.requirements.queue_unequip)
        return failure(L, "equipment queue unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.queue_unequip(s.owner.requirements.user, static_cast<uint16_t>(slot_tag), reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed to queue unequip action" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int equipment_call(lua_State* L) { lua_remove(L, 1); return game_equipment(L); }
int inventory_add(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    uint32_t row = 0;
    if (!row_argument(L, 1, row))
        return failure(L, "row must be an integer from 0 through 65534");
    const double count = lua_type(L, 2) == LUA_TNUMBER ? lua_tonumber(L, 2) : 0;
    if (!std::isfinite(count) || count < 1 || count > 10000000 || count != std::floor(count))
        return failure(L, "count must be an integer from 1 through 10000000");
    if (!s.owner.requirements.queue_inventory_add)
        return failure(L, "server inventory queue unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.queue_inventory_add(
            s.owner.requirements.user, static_cast<uint16_t>(row), static_cast<int64_t>(count), reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed to queue server inventory add" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int inventory_remove(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    uint32_t bucket = 0;
    if (!row_argument(L, 1, bucket))
        return failure(L, "bucket must be an integer from 0 through 65534");
    const double slot = lua_type(L, 2) == LUA_TNUMBER ? lua_tonumber(L, 2) : -1;
    if (!std::isfinite(slot) || slot < 0 || slot > 32767 || slot != std::floor(slot))
        return failure(L, "slot must be an integer from 0 through 32767");
    const double count = lua_type(L, 3) == LUA_TNUMBER ? lua_tonumber(L, 3) : 0;
    if (!std::isfinite(count) || count < 1 || count > 10000000 || count != std::floor(count))
        return failure(L, "count must be an integer from 1 through 10000000");
    if (!s.owner.requirements.queue_inventory_remove)
        return failure(L, "server inventory queue unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.queue_inventory_remove(
            s.owner.requirements.user, static_cast<uint16_t>(bucket),
            static_cast<int16_t>(slot), static_cast<int64_t>(count), reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed to queue server inventory remove" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int world_set_time(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    const double hour = lua_type(L, 1) == LUA_TNUMBER ? lua_tonumber(L, 1) : -1;
    const double minute = lua_type(L, 2) == LUA_TNUMBER ? lua_tonumber(L, 2) : -1;
    const double second = lua_isnoneornil(L, 3) ? 0.0 : (lua_type(L, 3) == LUA_TNUMBER ? lua_tonumber(L, 3) : -1);
    if (!std::isfinite(hour) || hour < 0 || hour > 23 || hour != std::floor(hour))
        return failure(L, "hour must be an integer from 0 through 23");
    if (!std::isfinite(minute) || minute < 0 || minute > 59 || minute != std::floor(minute))
        return failure(L, "minute must be an integer from 0 through 59");
    if (!std::isfinite(second) || second < 0 || second > 59 || second != std::floor(second))
        return failure(L, "second must be an integer from 0 through 59");
    if (!lua_isnoneornil(L, 4) && lua_type(L, 4) != LUA_TBOOLEAN)
        return failure(L, "same_day must be a boolean");
    const bool same_day = !lua_isnoneornil(L, 4) && lua_toboolean(L, 4) != 0;
    if (!s.owner.requirements.queue_set_time)
        return failure(L, "server time command unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.queue_set_time(
            s.owner.requirements.user, static_cast<uint8_t>(hour),
            static_cast<uint8_t>(minute), static_cast<uint8_t>(second), same_day, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed to queue time change" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
bool opt_weather_float(lua_State* L, int tbl, const char* field, float limit, float& out,
                       bool* present, const char*& err) {
    out = 0.0f;
    if (present) *present = false;
    lua_getfield(L, tbl, field);
    if (lua_isnil(L, -1)) { lua_pop(L, 1); return true; }
    if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); err = "weather override fields must be finite numbers"; return false; }
    const double v = lua_tonumber(L, -1);
    lua_pop(L, 1);
    if (!std::isfinite(v) || std::abs(v) > limit) { err = "weather override value out of range"; return false; }
    if (present) *present = true;
    out = static_cast<float>(v);
    return true;
}
int world_set_weather(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (!lua_istable(L, 1))
        return failure(L, "options table expected");
    float precip = 0, humidity = 0, cloud = 0, wind_dir = 0, wind_speed = 0, rain = 0, snow = 0;
    bool has_rain = false, has_snow = false;
    const char* err = nullptr;
    if (!opt_weather_float(L, 1, "precipitation", 1000.0f, precip, nullptr, err) ||
        !opt_weather_float(L, 1, "humidity", 1000.0f, humidity, nullptr, err) ||
        !opt_weather_float(L, 1, "cloudiness", 1000.0f, cloud, nullptr, err) ||
        !opt_weather_float(L, 1, "wind_direction", 360.0f, wind_dir, nullptr, err) ||
        !opt_weather_float(L, 1, "wind_speed", 1000.0f, wind_speed, nullptr, err) ||
        !opt_weather_float(L, 1, "rain", 10.0f, rain, &has_rain, err) ||
        !opt_weather_float(L, 1, "snow", 10.0f, snow, &has_snow, err))
        return failure(L, err);
    if (rain < 0.0f || snow < 0.0f)
        return failure(L, "rain and snow must be non-negative");
    if (!has_rain && !has_snow && precip > 0.0f) {
        rain = precip <= 1.0f ? precip : (std::min)(1.0f, precip / 100.0f);
    }
    WeatherAtmosphereOpts ex{};
    auto opt_ex = [&](const char* name, float min_v, float max_v, float& dst) -> bool {
        float val = 0.0f;
        bool present = false;
        if (!opt_weather_float(L, 1, name, max_v, val, &present, err)) return false;
        if (present) {
            if (val < min_v) {
                err = "weather override value out of range";
                return false;
            }
            dst = val;
        }
        return true;
    };
    if (!opt_ex("fog", 0.0f, 1.0f, ex.fog) ||
        !opt_ex("cloud_density", 0.0f, 1.0f, ex.cloud_density) ||
        !opt_ex("cloud_alpha", 0.0f, 1.0f, ex.cloud_alpha) ||
        !opt_ex("cloud_speed", 0.0f, 5.0f, ex.cloud_speed) ||
        !opt_ex("cloud_thickness", 0.1f, 4.0f, ex.cloud_thickness) ||
        !opt_ex("sun_brightness", 0.1f, 2.0f, ex.sun_brightness) ||
        !opt_ex("wetness", 0.0f, 1.0f, ex.wetness) ||
        !opt_ex("dust", 0.0f, 10.0f, ex.dust))
        return failure(L, err);
    std::string reason;
    if (!apply_weather_tweak(s, precip, humidity, cloud, wind_dir, wind_speed, rain, snow, ex, reason))
        return failure(L, reason.empty() ? "failed to queue weather override" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int world_reset_weather(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    std::string reason;
    if (!clear_weather_tweak(s, reason))
        return failure(L, reason.empty() ? "failed to queue weather reset" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int world_teleport(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TNUMBER || lua_type(L, 2) != LUA_TNUMBER || lua_type(L, 3) != LUA_TNUMBER)
        return failure(L, "x, y, and z must be finite numbers");
    const double x = lua_tonumber(L, 1), y = lua_tonumber(L, 2), z = lua_tonumber(L, 3);
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) ||
        std::abs(x) > 1e7 || std::abs(y) > 1e7 || std::abs(z) > 1e7)
        return failure(L, "coordinates must be finite numbers within world bounds");
    bool has_yaw = false;
    float yaw_deg = 0.0f;
    if (!lua_isnoneornil(L, 4)) {
        if (lua_type(L, 4) != LUA_TNUMBER)
            return failure(L, "yaw_deg must be a finite number");
        const double yaw = lua_tonumber(L, 4);
        if (!std::isfinite(yaw) || std::abs(yaw) > 3600.0)
            return failure(L, "yaw_deg out of range");
        has_yaw = true;
        yaw_deg = static_cast<float>(yaw);
    }
    bool snap_ground = false;
    if (!lua_isnoneornil(L, 5)) {
        if (!lua_isboolean(L, 5))
            return failure(L, "snap_to_ground must be a boolean");
        snap_ground = lua_toboolean(L, 5) != 0;
    }
    if (!s.owner.requirements.queue_teleport)
        return failure(L, "server teleport command unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.queue_teleport(
            s.owner.requirements.user, static_cast<float>(x), static_cast<float>(y),
            static_cast<float>(z), has_yaw, yaw_deg, snap_ground, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed to queue server teleport" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int world_spawn_actor(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TNUMBER)
        return failure(L, "character_key must be a nonzero integer");
    const double raw_ck = lua_tonumber(L, 1);
    if (!std::isfinite(raw_ck) || raw_ck < 1.0 || raw_ck > 4294967295.0 || raw_ck != std::floor(raw_ck))
        return failure(L, "character_key must be a nonzero integer");
    SpawnActorRequest req{};
    req.spawn_owner = s.spawn_owner;
    req.character_key = static_cast<uint32_t>(raw_ck);
    if (!lua_isnoneornil(L, 2)) {
        if (lua_type(L, 2) != LUA_TTABLE) return failure(L, "options must be a table or nil");
        lua_getfield(L, 2, "mode");
        if (!lua_isnil(L, -1)) {
            if (lua_type(L, -1) != LUA_TSTRING) { lua_pop(L, 1); return failure(L, "mode must be a string"); }
            std::size_t len = 0;
            const char* ms = lua_tolstring(L, -1, &len);
            std::string m(ms ? ms : "", len);
            for (char& ch : m) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            lua_pop(L, 1);
            if (m == "passive" || m == "non_aggressive" || m == "punching_bag") {
                req.ally_group = 1;
                req.pacify = true;
            } else if (m == "enemy" || m == "hostile") {
                req.ally_group = 1;
                req.pacify = false;
            } else if (m == "friendly" || m == "ally") {
                req.ally_group = 0;
                req.pacify = false;
            } else {
                return failure(L, "mode must be 'passive', 'enemy', or 'friendly'");
            }
        } else {
            lua_pop(L, 1);
        }
        lua_getfield(L, 2, "ally_group");
        if (!lua_isnil(L, -1)) {
            if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return failure(L, "ally_group must be 0 or 1"); }
            const double ag = lua_tonumber(L, -1);
            lua_pop(L, 1);
            if (ag != 0.0 && ag != 1.0) return failure(L, "ally_group must be 0 (friendly) or 1 (enemy)");
            req.ally_group = static_cast<uint8_t>(ag);
        } else {
            lua_pop(L, 1);
        }
        lua_getfield(L, 2, "pacify");
        if (!lua_isnil(L, -1)) {
            if (lua_type(L, -1) != LUA_TBOOLEAN) { lua_pop(L, 1); return failure(L, "pacify must be a boolean"); }
            req.pacify = lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);
        } else {
            lua_pop(L, 1);
        }
        lua_getfield(L, 2, "distance");
        if (!lua_isnil(L, -1)) {
            if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return failure(L, "distance must be a number"); }
            const double dist = lua_tonumber(L, -1);
            lua_pop(L, 1);
            if (!std::isfinite(dist) || dist < 1.5 || dist > 30.0)
                return failure(L, "distance must be a finite number in 1.5..30.0");
            req.distance = static_cast<float>(dist);
        } else {
            lua_pop(L, 1);
        }
        lua_getfield(L, 2, "count");
        if (!lua_isnil(L, -1)) {
            if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return failure(L, "count must be an integer 1..4"); }
            const double cnt = lua_tonumber(L, -1);
            lua_pop(L, 1);
            if (!std::isfinite(cnt) || cnt < 1.0 || cnt > 4.0 || cnt != std::floor(cnt))
                return failure(L, "count must be an integer 1..4");
            req.count = static_cast<uint32_t>(cnt);
        } else {
            lua_pop(L, 1);
        }
        lua_getfield(L, 2, "yaw");
        if (!lua_isnil(L, -1)) {
            if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return failure(L, "yaw must be a finite number"); }
            const double yw = lua_tonumber(L, -1);
            lua_pop(L, 1);
            if (!std::isfinite(yw) || std::abs(yw) > 3600.0) return failure(L, "yaw out of range");
            req.has_yaw = true;
            req.yaw_deg = static_cast<float>(yw);
        } else {
            lua_pop(L, 1);
        }
        lua_getfield(L, 2, "x");
        lua_getfield(L, 2, "y");
        lua_getfield(L, 2, "z");
        const bool has_x = !lua_isnil(L, -3);
        const bool has_y = !lua_isnil(L, -2);
        const bool has_z = !lua_isnil(L, -1);
        if (has_x || has_y || has_z) {
            if (!(has_x && has_y && has_z) ||
                lua_type(L, -3) != LUA_TNUMBER || lua_type(L, -2) != LUA_TNUMBER || lua_type(L, -1) != LUA_TNUMBER) {
                lua_pop(L, 3);
                return failure(L, "x, y, and z must all be finite numbers when provided");
            }
            const double px = lua_tonumber(L, -3), py = lua_tonumber(L, -2), pz = lua_tonumber(L, -1);
            lua_pop(L, 3);
            if (!std::isfinite(px) || !std::isfinite(py) || !std::isfinite(pz) ||
                std::abs(px) > 1e7 || std::abs(py) > 1e7 || std::abs(pz) > 1e7)
                return failure(L, "coordinates must be finite numbers within world bounds");
            req.has_pos = true;
            req.x = static_cast<float>(px);
            req.y = static_cast<float>(py);
            req.z = static_cast<float>(pz);
        } else {
            lua_pop(L, 3);
        }
    }
    if (!s.owner.requirements.spawn_actor)
        return failure(L, "actor summon control unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        s.spawned_actors = true; // A batch can enqueue a prefix before the queue fills.
        ok = s.owner.requirements.spawn_actor(s.owner.requirements.user, req, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "failed to spawn actor" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int world_despawn_actor(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TNUMBER)
        return failure(L, "actor_key must be a nonzero integer");
    const double raw = lua_tonumber(L, 1);
    if (!std::isfinite(raw) || raw < 1.0 || raw > 4294967295.0 || raw != std::floor(raw))
        return failure(L, "actor_key must be a nonzero integer");
    if (!s.owner.requirements.despawn_owned_actor)
        return failure(L, "actor despawn control unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.despawn_owned_actor(s.owner.requirements.user, s.spawn_owner, static_cast<uint32_t>(raw), reason);
    }
    if (!ok) return failure(L, reason.empty() ? "failed to despawn actor" : reason.c_str());
    s.pacified_actor_keys.erase(static_cast<uint32_t>(raw));
    lua_pushboolean(L, 1);
    return 1;
}
int world_clear_spawned_actors(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_gettop(L) != 0) return failure(L, "clear_spawned_actors takes no arguments");
    if (!s.owner.requirements.clear_owned_actors)
        return failure(L, "actor despawn control unavailable");
    uint32_t cleared = 0;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.clear_owned_actors(s.owner.requirements.user, s.spawn_owner, cleared, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "failed to clear spawned actors" : reason.c_str());
    lua_pushnumber(L, static_cast<double>(cleared));
    return 1;
}
int world_spawned_actors(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "spawned_actors takes no arguments");
    auto& s = script(L);
    std::vector<SpawnedActorInfo> items;
    if (s.owner.requirements.list_owned_actors) {
        Watchdog::HostPause pause(s.owner.watchdog);
        (void)s.owner.requirements.list_owned_actors(s.owner.requirements.user, s.spawn_owner, items);
    }
    auto set_num = [&](const char* k, double v) { lua_pushnumber(L, v); lua_setfield(L, -2, k); };
    lua_createtable(L, static_cast<int>(items.size()), 0);
    for (std::size_t i = 0; i < items.size(); ++i) {
        const auto& r = items[i];
        lua_createtable(L, 0, 9);
        set_num("actor_key", static_cast<double>(r.actor_key));
        set_num("summon_id", static_cast<double>(r.summon_id));
        set_num("character_key", static_cast<double>(r.character_key));
        const char* mode = (r.ally_group == 0) ? "friendly" : (r.pacified ? "passive" : "enemy");
        lua_pushstring(L, mode); lua_setfield(L, -2, "mode");
        set_num("ally_group", static_cast<double>(r.ally_group));
        lua_pushboolean(L, r.pacified ? 1 : 0); lua_setfield(L, -2, "pacified");
        set_num("x", r.x);
        set_num("y", r.y);
        set_num("z", r.z);
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    return 1;
}
int world_spawn_prop(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    SpawnPropRequest req{};
    req.spawn_owner = s.spawn_owner;
    const int t1 = lua_type(L, 1);
    if (t1 == LUA_TSTRING) {
        std::size_t len = 0;
        const char* raw = lua_tolstring(L, 1, &len);
        std::string_view p(raw ? raw : "", len);
        if (p.empty()) return failure(L, "prefab_path must be a non-empty string");
        if (p.size() > 256u) return failure(L, "prefab_path exceeds 256 bytes");
        if (p.size() < 8u || p.substr(0, 8) != "/object/")
            return failure(L, "prefab_path must start with '/object/'");
        if (p.find("..") != std::string_view::npos)
            return failure(L, "prefab_path must not contain '..'");
        for (unsigned char c : p) {
            if (c < 0x20u || c > 0x7Eu || c == '\\')
                return failure(L, "prefab_path must contain only printable ASCII characters without backslashes");
        }
        req.prefab_path.assign(p);
    } else if (t1 == LUA_TNUMBER) {
        const double raw_gk = lua_tonumber(L, 1);
        if (!std::isfinite(raw_gk) || raw_gk < 1.0 || raw_gk > 4294967295.0 || raw_gk != std::floor(raw_gk))
            return failure(L, "gimmick_key must be a nonzero integer");
        req.gimmick_key = static_cast<uint32_t>(raw_gk);
    } else {
        return failure(L, "first argument must be a '/object/...' prefab_path string or nonzero gimmick_key integer");
    }

    if (!lua_isnoneornil(L, 2)) {
        if (lua_type(L, 2) != LUA_TTABLE) return failure(L, "options must be a table or nil");
        lua_getfield(L, 2, "distance");
        if (!lua_isnil(L, -1)) {
            if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return failure(L, "distance must be a number"); }
            const double dist = lua_tonumber(L, -1);
            lua_pop(L, 1);
            if (!std::isfinite(dist) || dist < 1.5 || dist > 30.0)
                return failure(L, "distance must be a finite number in 1.5..30.0");
            req.distance = static_cast<float>(dist);
        } else {
            lua_pop(L, 1);
        }
        lua_getfield(L, 2, "scale");
        if (!lua_isnil(L, -1)) {
            if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return failure(L, "scale must be a number"); }
            const double sc = lua_tonumber(L, -1);
            lua_pop(L, 1);
            if (!std::isfinite(sc) || sc < 0.25 || sc > 3.0)
                return failure(L, "scale must be a finite number in 0.25..3.0");
            req.scale = static_cast<float>(sc);
        } else {
            lua_pop(L, 1);
        }
        lua_getfield(L, 2, "count");
        if (!lua_isnil(L, -1)) {
            if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return failure(L, "count must be an integer 1..16"); }
            const double cnt = lua_tonumber(L, -1);
            lua_pop(L, 1);
            if (!std::isfinite(cnt) || cnt < 1.0 || cnt > 16.0 || cnt != std::floor(cnt))
                return failure(L, "count must be an integer 1..16");
            req.count = static_cast<uint32_t>(cnt);
        } else {
            lua_pop(L, 1);
        }
        lua_getfield(L, 2, "spacing");
        if (!lua_isnil(L, -1)) {
            if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return failure(L, "spacing must be a number"); }
            const double sp = lua_tonumber(L, -1);
            lua_pop(L, 1);
            if (!std::isfinite(sp) || sp < 0.5 || sp > 10.0)
                return failure(L, "spacing must be a finite number in 0.5..10.0");
            req.spacing = static_cast<float>(sp);
        } else {
            lua_pop(L, 1);
        }
        lua_getfield(L, 2, "yaw_deg");
        if (lua_isnil(L, -1)) {
            lua_pop(L, 1);
            lua_getfield(L, 2, "yaw");
        }
        if (!lua_isnil(L, -1)) {
            if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return failure(L, "yaw_deg must be a finite number"); }
            const double yw = lua_tonumber(L, -1);
            lua_pop(L, 1);
            if (!std::isfinite(yw) || std::abs(yw) > 3600.0) return failure(L, "yaw_deg out of range");
            req.has_yaw = true;
            req.yaw_deg = static_cast<float>(yw);
        } else {
            lua_pop(L, 1);
        }
        lua_getfield(L, 2, "x");
        lua_getfield(L, 2, "y");
        lua_getfield(L, 2, "z");
        const bool has_x = !lua_isnil(L, -3);
        const bool has_y = !lua_isnil(L, -2);
        const bool has_z = !lua_isnil(L, -1);
        if (has_x || has_y || has_z) {
            if (!(has_x && has_y && has_z) ||
                lua_type(L, -3) != LUA_TNUMBER || lua_type(L, -2) != LUA_TNUMBER || lua_type(L, -1) != LUA_TNUMBER) {
                lua_pop(L, 3);
                return failure(L, "x, y, and z must all be finite numbers when provided");
            }
            const double px = lua_tonumber(L, -3), py = lua_tonumber(L, -2), pz = lua_tonumber(L, -1);
            lua_pop(L, 3);
            if (!std::isfinite(px) || !std::isfinite(py) || !std::isfinite(pz) ||
                std::abs(px) > 1e7 || std::abs(py) > 1e7 || std::abs(pz) > 1e7)
                return failure(L, "coordinates must be finite numbers within world bounds");
            req.has_pos = true;
            req.x = static_cast<float>(px);
            req.y = static_cast<float>(py);
            req.z = static_cast<float>(pz);
        } else {
            lua_pop(L, 3);
        }
    }
    if (!s.owner.requirements.spawn_prop)
        return failure(L, "prop spawner control unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        s.spawned_props = true; // A batch can enqueue a prefix before the queue fills.
        ok = s.owner.requirements.spawn_prop(s.owner.requirements.user, req, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "failed to spawn prop" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int world_despawn_prop(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TNUMBER)
        return failure(L, "actor_key must be a nonzero integer");
    const double raw = lua_tonumber(L, 1);
    if (!std::isfinite(raw) || raw < 1.0 || raw > 4294967295.0 || raw != std::floor(raw))
        return failure(L, "actor_key must be a nonzero integer");
    if (!s.owner.requirements.despawn_owned_prop)
        return failure(L, "prop despawn control unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.despawn_owned_prop(s.owner.requirements.user, s.spawn_owner, static_cast<uint32_t>(raw), reason);
    }
    if (!ok) return failure(L, reason.empty() ? "failed to despawn prop" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int world_clear_spawned_props(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_gettop(L) != 0) return failure(L, "clear_spawned_props takes no arguments");
    if (!s.owner.requirements.clear_owned_props)
        return failure(L, "prop despawn control unavailable");
    uint32_t cleared = 0;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.clear_owned_props(s.owner.requirements.user, s.spawn_owner, cleared, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "failed to clear spawned props" : reason.c_str());
    lua_pushnumber(L, static_cast<double>(cleared));
    return 1;
}
int world_spawned_props(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "spawned_props takes no arguments");
    auto& s = script(L);
    std::vector<SpawnedPropInfo> items;
    if (s.owner.requirements.list_owned_props) {
        Watchdog::HostPause pause(s.owner.watchdog);
        (void)s.owner.requirements.list_owned_props(s.owner.requirements.user, s.spawn_owner, items);
    }
    auto set_num = [&](const char* k, double v) { lua_pushnumber(L, v); lua_setfield(L, -2, k); };
    lua_createtable(L, static_cast<int>(items.size()), 0);
    for (std::size_t i = 0; i < items.size(); ++i) {
        const auto& r = items[i];
        lua_createtable(L, 0, 9);
        set_num("actor_key", static_cast<double>(r.actor_key));
        set_num("summon_id", static_cast<double>(r.summon_id));
        set_num("gimmick_key", static_cast<double>(r.gimmick_key));
        lua_pushlstring(L, r.prefab_path.data(), r.prefab_path.size()); lua_setfield(L, -2, "prefab_path");
        set_num("x", r.x);
        set_num("y", r.y);
        set_num("z", r.z);
        set_num("yaw_deg", r.yaw_deg);
        set_num("scale", r.scale);
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    return 1;
}
int world_list_destructible_props(lua_State* L) {
    auto& s = script(L);
    std::string filter;
    uint32_t limit = 64u;
    if (!lua_isnoneornil(L, 1)) {
        if (lua_type(L, 1) != LUA_TSTRING) return failure(L, "filter must be a string or nil");
        std::size_t len = 0;
        const char* f = lua_tolstring(L, 1, &len);
        if (len > 128u) return failure(L, "filter exceeds 128 bytes");
        filter.assign(f ? f : "", len);
    }
    if (!lua_isnoneornil(L, 2)) {
        if (lua_type(L, 2) != LUA_TNUMBER) return failure(L, "limit must be an integer 1..256");
        const double lim = lua_tonumber(L, 2);
        if (!std::isfinite(lim) || lim < 1.0 || lim > 256.0 || lim != std::floor(lim))
            return failure(L, "limit must be an integer 1..256");
        limit = static_cast<uint32_t>(lim);
    }
    if (!s.owner.requirements.list_destructible_props)
        return failure(L, "destructible prop catalog unavailable");
    std::vector<DestructiblePropEntry> entries;
    uint32_t total = 0;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.list_destructible_props(s.owner.requirements.user, filter, limit, entries, total, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "failed reading destructible props" : reason.c_str());
    auto set_num = [&](const char* k, double v) { lua_pushnumber(L, v); lua_setfield(L, -2, k); };
    lua_createtable(L, static_cast<int>(entries.size()), 0);
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const auto& e = entries[i];
        lua_createtable(L, 0, 7);
        set_num("row", static_cast<double>(e.row));
        set_num("gimmick_key", static_cast<double>(e.gimmick_key));
        set_num("breakable_id", static_cast<double>(e.breakable_id));
        set_num("break_level", static_cast<double>(e.break_level));
        set_num("mass", e.mass);
        set_num("init_scale", e.init_scale);
        lua_pushlstring(L, e.prefab_path.data(), e.prefab_path.size()); lua_setfield(L, -2, "prefab_path");
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    lua_pushnumber(L, static_cast<double>(total));
    return 2;
}
int world_set_actor_pacified(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TNUMBER)
        return failure(L, "actor_key must be a nonzero integer");
    if (lua_type(L, 2) != LUA_TBOOLEAN)
        return failure(L, "enabled must be a boolean");
    const double raw = lua_tonumber(L, 1);
    if (!std::isfinite(raw) || raw < 1.0 || raw > 4294967295.0 || raw != std::floor(raw))
        return failure(L, "actor_key must be a nonzero integer");
    const uint32_t ak = static_cast<uint32_t>(raw);
    const bool enabled = lua_toboolean(L, 2) != 0;
    if (!s.owner.requirements.set_actor_pacified)
        return failure(L, "actor pacification control unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.set_actor_pacified(s.owner.requirements.user, ak, enabled, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed updating actor pacification" : reason.c_str());
    if (enabled) s.pacified_actor_keys.insert(ak);
    else s.pacified_actor_keys.erase(ak);
    lua_pushboolean(L, 1);
    return 1;
}
int world_pacify_enemies(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "pacify_enemies takes no arguments");
    auto& s = script(L);
    bool active = false;
    if (s.owner.requirements.get_pacify_enemies) {
        Watchdog::HostPause pause(s.owner.watchdog);
        active = s.owner.requirements.get_pacify_enemies(s.owner.requirements.user);
    }
    lua_pushboolean(L, active ? 1 : 0);
    return 1;
}
int world_set_pacify_enemies(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TBOOLEAN)
        return failure(L, "enabled must be a boolean");
    std::string reason;
    if (!apply_gameplay_tweak_bool(s, "world_pacify_enemies", lua_toboolean(L, 1) != 0, reason))
        return failure(L, reason.empty() ? "enemy pacification control unavailable" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int stats_call(lua_State* L) { lua_remove(L, 1); return game_stats(L); }

#include "request_helpers.inc"

// Exact row counts in the controlled actor's own holder, not Inventory::GetItemCount's
// ItemInfo grouping, storage selection, exclusions or owner redirection. No native call.
// Fixed prefix: bucket +0 = slots pointer; row/amount offsets come from their IDs.
// Checked in GetHolder/GetItem/GetItemCount and its bucket counter on 2976/3392/3424/3446/3460:
// bucket counters at RVAs 2408990/25F36C0/25F4970/25F5B20/25F92A0.
int inventory_count(lua_State* L) {
    const double item = lua_type(L, 1) == LUA_TNUMBER ? lua_tonumber(L, 1) : -1;
    if (!std::isfinite(item) || item < 0 || item >= 65535 || item != std::floor(item))
        return failure(L, "item_id must be an integer from 0 through 65534");
    Walk w(script(L));
    std::uintptr_t actor = 0, table = 0, holder = 0, expected = 0, vtable = 0;
    std::uintptr_t buckets_offset = 0, count_offset = 0, slots_count_offset = 0, stride = 0;
    std::uintptr_t item_key_offset = 0, item_amount_offset = 0;
    if (!(w.value("InventoryHolder::Buckets", buckets_offset) &&
          w.value("InventoryHolder::BucketCount", count_offset) &&
          w.value("InventoryBucket::SlotCount", slots_count_offset) &&
          w.value("InventoryItem::Stride", stride) &&
          w.value("InventoryItem::Row", item_key_offset) &&
          w.value("InventoryItem::Amount", item_amount_offset) &&
          w.address("pa::ClientInventoryActorComponent::vftable", expected) &&
          w.player(actor) && w.member(actor, "Actor::Components", table) &&
          w.member(table, "ActorComponents::Inventory", holder) &&
          w.pointer(holder, "inventory component has no vtable", vtable))) return w.result(L, 0);
    if (vtable != expected) return failure(L, "not an inventory component (vtable differs from pa::ClientInventoryActorComponent::vftable)");
    // The remaining prefix facts are checked only for this record format. Unknown layouts fail closed.
    constexpr std::size_t item_prefix_size = 0xC8;
    constexpr uint32_t max_buckets = 256, max_slots = 4096;
    if (stride != 0xC8) return failure(L, "unsupported inventory item stride");
    if (item_key_offset > stride - sizeof(uint16_t) || item_amount_offset > stride - sizeof(int64_t) ||
        (item_key_offset < item_amount_offset + sizeof(int64_t) &&
         item_amount_offset < item_key_offset + sizeof(uint16_t)))
        return failure(L, "invalid inventory row/amount offsets");
    const auto prefix_size = std::max(item_key_offset + sizeof(uint16_t), item_amount_offset + sizeof(int64_t));
    std::uintptr_t buckets = 0;
    uint32_t bucket_count = 0;
    if (!(w.read(holder, buckets_offset, buckets, "inventory buckets") &&
          w.read(holder, count_offset, bucket_count, "inventory bucket count"))) return w.result(L, 0);
    if (bucket_count > max_buckets) return failure(L, "inventory bucket limit");
    if (bucket_count && (!buckets || buckets > static_cast<std::uintptr_t>(exact_integer)))
        return failure(L, "invalid inventory buckets pointer");
    int64_t total = 0;
    uint32_t visited = 0;
    for (uint32_t b = 0; b < bucket_count; ++b) {
        std::uintptr_t bucket = 0, slots = 0;
        int16_t capacity = 0;
        if (!(w.read(buckets, b * sizeof(std::uintptr_t), bucket, "inventory bucket pointer") &&
              w.read(bucket, 0, slots, "inventory slots") &&
              w.read(bucket, slots_count_offset, capacity, "inventory slot count"))) return w.result(L, 0);
        if (capacity < 0 || static_cast<uint32_t>(capacity) > max_slots - visited)
            return failure(L, "inventory slot limit");
        visited += static_cast<uint32_t>(capacity);
        if (capacity && (!slots || slots > static_cast<std::uintptr_t>(exact_integer)))
            return failure(L, "invalid inventory slots pointer");
        // One VirtualQuery pass per bucket, not per slot: per-slot queries took about 0.3 s in game.
        const auto span = static_cast<std::size_t>(capacity) * stride;
        if (capacity && (slots > UINTPTR_MAX - span || !readable_range(slots, span)))
            return failure(L, "unreadable: inventory items");
        for (int32_t i = 0; i < capacity; ++i) {
            unsigned char prefix[item_prefix_size]{};
            if (!checked_copy(slots + static_cast<std::uintptr_t>(i) * stride, prefix, prefix_size))
                return failure(L, "unreadable: inventory item");
            uint16_t key = 0; int64_t amount = 0;
            std::memcpy(&key, prefix + item_key_offset, sizeof key);
            std::memcpy(&amount, prefix + item_amount_offset, sizeof amount);
            if (key != static_cast<uint16_t>(item) || amount <= 0) continue;
            if (amount > INT64_MAX - total) return failure(L, "inventory count overflow");
            total += amount;
        }
        std::uintptr_t after_bucket = 0, after_slots = 0;
        int16_t after_capacity = 0;
        if (!(w.read(bucket, 0, after_slots, "inventory slots") &&
              w.read(bucket, slots_count_offset, after_capacity, "inventory slot count") &&
              w.read(buckets, b * sizeof(std::uintptr_t), after_bucket, "inventory bucket pointer"))) return w.result(L, 0);
        if (after_bucket != bucket || after_slots != slots || after_capacity != capacity)
            return failure(L, "inventory changed during read");
    }
    std::uintptr_t after_buckets = 0;
    uint32_t after_count = 0;
    if (!(w.read(holder, buckets_offset, after_buckets, "inventory buckets") &&
          w.read(holder, count_offset, after_count, "inventory bucket count"))) return w.result(L, 0);
    if (after_buckets != buckets || after_count != bucket_count) return failure(L, "inventory changed during read");
    char result[32]; std::snprintf(result, sizeof result, "%lld", static_cast<long long>(total));
    lua_pushstring(L, result); return 1;
}

#include "read_helpers.inc"
#include "position_helpers.inc"
#include "policy_helpers.inc"
#include "inventory_snapshots.inc"
#include "ability_helpers.inc"

int world_map_marker(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "map_marker takes no arguments");
    auto& s = script(L);
    std::string reason;
    if (!snapshot_ready(s, false, "map marker observer requires [Lua] SnapshotProvider=1", reason))
        return failure(L, reason.c_str());
    if (!s.owner.requirements.read_map_marker)
        return failure(L, "map marker observer unavailable");
    MapMarkerSnapshot marker;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.read_map_marker(s.owner.requirements.user, marker, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "map marker observer unavailable" : reason.c_str());
    if (!marker.valid) return failure(L, "no map marker set yet");
    lua_createtable(L, 0, 5);
    number_field(L, "x", static_cast<double>(marker.x));
    number_field(L, "y", static_cast<double>(marker.y));
    number_field(L, "z", static_cast<double>(marker.z));
    number_field(L, "sequence", static_cast<double>(marker.sequence));
    number_field(L, "age_ms", static_cast<double>(marker.age_ms));
    return 1;
}
int world_target(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "target takes no arguments");
    auto& s = script(L);
    std::string reason;
    if (!snapshot_ready(s, false, "target observer requires [Lua] SnapshotProvider=1", reason))
        return failure(L, reason.c_str());
    if (!s.owner.requirements.read_target)
        return failure(L, "target observer unavailable");
    TargetSnapshot target;
    if (!s.owner.requirements.read_target(s.owner.requirements.user, target, reason))
        return failure(L, reason.empty() ? "target observer unavailable" : reason.c_str());
    lua_createtable(L, 0, 4);
    number_field(L, "actor_key", static_cast<double>(target.actor_key));
    number_field(L, "sequence", static_cast<double>(target.sequence));
    number_field(L, "age_ms", static_cast<double>(target.age_ms));
    if (target.actor_key != 0 && s.owner.requirements.snapshot_world) {
        WorldSnapshot snap;
        std::string ignored;
        bool got_world = false;
        {
            Watchdog::HostPause pause(s.owner.watchdog);
            const auto snap_fn = s.owner.requirements.snapshot_world_actors
                ? s.owner.requirements.snapshot_world_actors
                : s.owner.requirements.snapshot_world;
            got_world = snap_fn(s.owner.requirements.user, 256, snap, ignored);
        }
        if (got_world) {
            for (const auto& a : snap.actors) {
                if (a.key == target.actor_key && a.address && a.address <= static_cast<std::uintptr_t>(exact_integer)) {
                    lua_createtable(L, 0, 8);
                    number_field(L, "actor", static_cast<double>(a.address));
                    number_field(L, "key", static_cast<double>(a.key));
                    if (a.has_dead) { lua_pushboolean(L, a.dead ? 1 : 0); lua_setfield(L, -2, "dead"); }
                    if (a.has_position) {
                        number_field(L, "x", a.position[0]);
                        number_field(L, "y", a.position[1]);
                        number_field(L, "z", a.position[2]);
                    }
                    if (a.has_character_row) number_field(L, "character_row", static_cast<double>(a.character_row));
                    if (a.has_character_name && !a.character_name.empty()) {
                        lua_pushlstring(L, a.character_name.data(), a.character_name.size());
                        lua_setfield(L, -2, "character_name");
                    }
                    if (a.has_display_name && !a.display_name.empty()) {
                        lua_pushlstring(L, a.display_name.data(), a.display_name.size());
                        lua_setfield(L, -2, "display_name");
                    }
                    lua_setfield(L, -2, "actor");
                    break;
                }
            }
        }
    }
    return 1;
}
int apply_tracked_num_setter(lua_State* L, const char* gameplay_key, double lo, double hi, bool integer_only,
                             const char* range_msg) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, range_msg);
    const double val = lua_tonumber(L, 1);
    if (!std::isfinite(val) || val < lo || val > hi || (integer_only && val != std::floor(val)))
        return failure(L, range_msg);
    std::string reason;
    if (!apply_gameplay_tweak_num(s, gameplay_key, val, reason))
        return failure(L, reason.empty() ? "gameplay control unavailable" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int apply_tracked_bool_setter(lua_State* L, const char* gameplay_key) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TBOOLEAN) return failure(L, "enabled must be a boolean");
    std::string reason;
    if (!apply_gameplay_tweak_bool(s, gameplay_key, lua_toboolean(L, 1) != 0, reason))
        return failure(L, reason.empty() ? "gameplay control unavailable" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int apply_tracked_optional_float_setter(lua_State* L, const char* gameplay_key, double lo, double hi,
                                        const char* range_msg) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    bool active = false;
    double val = 0.0;
    if (!lua_isnoneornil(L, 1)) {
        if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, range_msg);
        val = lua_tonumber(L, 1);
        if (!std::isfinite(val) || val < lo || val > hi) return failure(L, range_msg);
        active = true;
    }
    std::string reason;
    if (!apply_gameplay_tweak_optional_num(s, gameplay_key, active, val, reason))
        return failure(L, reason.empty() ? "gameplay control unavailable" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}

int push_float_getter(lua_State* L, const char* fn_name, float (*getter)(void*), float fallback);
int push_int_getter(lua_State* L, const char* fn_name, int32_t (*getter)(void*), int32_t fallback);
int push_optional_float_getter(lua_State* L, const char* fn_name, bool (*getter)(void*, float&));

int world_time_scale(lua_State* L) {
    return push_float_getter(L, "time_scale", script(L).owner.requirements.get_time_scale, 1.0f);
}
int world_set_time_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "time_scale", 0.1, 3.0, false,
                                    "scale must be a finite number from 0.1 through 3.0");
}

int gameplay_interact_hold(lua_State* L) {
    return push_optional_float_getter(L, "interact_hold", script(L).owner.requirements.get_interact_hold);
}
int gameplay_set_interact_hold(lua_State* L) {
    return apply_tracked_optional_float_setter(L, "interact_hold", 0.0, 5.0,
                                               "seconds must be nil or a finite number from 0.0 through 5.0");
}
int gameplay_durability_wear(lua_State* L) {
    return push_float_getter(L, "durability_wear", script(L).owner.requirements.get_durability_wear, 1.0f);
}
int gameplay_set_durability_wear(lua_State* L) {
    return apply_tracked_num_setter(L, "durability_wear", 0.0, 1.0, false,
                                    "scale must be a finite number from 0.0 through 1.0");
}
int gameplay_gather_multiplier(lua_State* L) {
    return push_int_getter(L, "gather_multiplier", script(L).owner.requirements.get_gather_multiplier, 1);
}
int gameplay_set_gather_multiplier(lua_State* L) {
    return apply_tracked_num_setter(L, "gather_multiplier", 1.0, 10.0, true,
                                    "multiplier must be an integer from 1 through 10");
}
int gameplay_damage_dealt(lua_State* L) {
    return push_float_getter(L, "damage_dealt", script(L).owner.requirements.get_damage_dealt, 1.0f);
}
int gameplay_set_damage_dealt(lua_State* L) {
    return apply_tracked_num_setter(L, "damage_dealt", 0.0, 20.0, false,
                                    "scale must be a finite number from 0.0 through 20.0");
}
int gameplay_damage_taken(lua_State* L) {
    return push_float_getter(L, "damage_taken", script(L).owner.requirements.get_damage_taken, 1.0f);
}
int gameplay_set_damage_taken(lua_State* L) {
    return apply_tracked_num_setter(L, "damage_taken", 0.0, 5.0, false,
                                    "scale must be a finite number from 0.0 through 5.0");
}

int push_float_getter(lua_State* L, const char* fn_name, float (*getter)(void*), float fallback) {
    if (lua_gettop(L) != 0) {
        std::string msg = std::string(fn_name) + " takes no arguments";
        return failure(L, msg.c_str());
    }
    auto& s = script(L);
    float v = fallback;
    if (getter) {
        Watchdog::HostPause pause(s.owner.watchdog);
        v = getter(s.owner.requirements.user);
    }
    lua_pushnumber(L, static_cast<double>(v));
    return 1;
}
int push_bool_getter(lua_State* L, const char* fn_name, bool (*getter)(void*), bool fallback = false) {
    if (lua_gettop(L) != 0) {
        std::string msg = std::string(fn_name) + " takes no arguments";
        return failure(L, msg.c_str());
    }
    auto& s = script(L);
    bool v = fallback;
    if (getter) {
        Watchdog::HostPause pause(s.owner.watchdog);
        v = getter(s.owner.requirements.user);
    }
    lua_pushboolean(L, v ? 1 : 0);
    return 1;
}
int push_int_getter(lua_State* L, const char* fn_name, int32_t (*getter)(void*), int32_t fallback) {
    if (lua_gettop(L) != 0) {
        std::string msg = std::string(fn_name) + " takes no arguments";
        return failure(L, msg.c_str());
    }
    auto& s = script(L);
    int32_t v = fallback;
    if (getter) {
        Watchdog::HostPause pause(s.owner.watchdog);
        v = getter(s.owner.requirements.user);
    }
    lua_pushinteger(L, v);
    return 1;
}
int push_optional_float_getter(lua_State* L, const char* fn_name, bool (*getter)(void*, float&)) {
    if (lua_gettop(L) != 0) {
        std::string msg = std::string(fn_name) + " takes no arguments";
        return failure(L, msg.c_str());
    }
    auto& s = script(L);
    float val = 0.0f;
    bool ok = false;
    if (getter) {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = getter(s.owner.requirements.user, val);
    }
    if (!ok) {
        lua_pushnil(L);
        return 1;
    }
    lua_pushnumber(L, static_cast<double>(val));
    return 1;
}

int gameplay_skill_xp_multiplier(lua_State* L) {
    return push_float_getter(L, "skill_xp_multiplier", script(L).owner.requirements.get_skill_xp_multiplier, 1.0f);
}
int gameplay_set_skill_xp_multiplier(lua_State* L) {
    return apply_tracked_num_setter(L, "skill_xp_multiplier", 0.0, 100.0, false,
                                    "multiplier must be a finite number from 0.0 through 100.0");
}
int gameplay_ammo_saving(lua_State* L) {
    return push_bool_getter(L, "ammo_saving", script(L).owner.requirements.get_ammo_saving);
}
int gameplay_set_ammo_saving(lua_State* L) {
    return apply_tracked_bool_setter(L, "ammo_saving");
}
int gameplay_infinite_items(lua_State* L) {
    return push_int_getter(L, "infinite_items", script(L).owner.requirements.get_infinite_items, 0);
}
int gameplay_set_infinite_items(lua_State* L) {
    return apply_tracked_num_setter(L, "infinite_items", 0.0, 2.0, true,
                                    "mode must be an integer 0, 1, or 2");
}
int gameplay_stamina_cost_scale(lua_State* L) {
    return push_float_getter(L, "stamina_cost_scale", script(L).owner.requirements.get_stamina_cost_scale, 1.0f);
}
int gameplay_set_stamina_cost_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "stamina_cost_scale", 0.0, 5.0, false,
                                    "scale must be a finite number from 0.0 through 5.0");
}
int gameplay_mp_cost_scale(lua_State* L) {
    return push_float_getter(L, "mp_cost_scale", script(L).owner.requirements.get_mp_cost_scale, 1.0f);
}
int gameplay_set_mp_cost_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "mp_cost_scale", 0.0, 5.0, false,
                                    "scale must be a finite number from 0.0 through 5.0");
}
int gameplay_flight_freedom(lua_State* L) {
    return push_bool_getter(L, "flight_freedom", script(L).owner.requirements.get_flight_freedom);
}
int gameplay_set_flight_freedom(lua_State* L) {
    return apply_tracked_bool_setter(L, "flight_freedom");
}
int gameplay_no_timewrap_cooldown(lua_State* L) {
    return push_bool_getter(L, "no_timewrap_cooldown", script(L).owner.requirements.get_no_timewrap_cooldown);
}
int gameplay_set_no_timewrap_cooldown(lua_State* L) {
    return apply_tracked_bool_setter(L, "no_timewrap_cooldown");
}
int gameplay_parry_window_scale(lua_State* L) {
    return push_float_getter(L, "parry_window_scale", script(L).owner.requirements.get_parry_window_scale, 1.0f);
}
int gameplay_set_parry_window_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "parry_window_scale", 0.5, 5.0, false,
                                    "scale must be a finite number from 0.5 through 5.0");
}
int gameplay_menu_time_scale(lua_State* L) {
    return push_optional_float_getter(L, "menu_time_scale", script(L).owner.requirements.get_menu_time_scale);
}
int gameplay_set_menu_time_scale(lua_State* L) {
    return apply_tracked_optional_float_setter(L, "menu_time_scale", 0.0, 1.0,
                                               "scale must be nil or a finite number from 0.0 through 1.0");
}
int camera_fov(lua_State* L) {
    return push_optional_float_getter(L, "fov", script(L).owner.requirements.get_camera_fov);
}
int camera_set_fov(lua_State* L) {
    return apply_tracked_optional_float_setter(L, "camera_fov", 30.0, 140.0,
                                               "fov must be nil or a finite angle from 30.0 through 140.0");
}
int world_game_speed(lua_State* L) {
    return push_optional_float_getter(L, "game_speed", script(L).owner.requirements.get_game_speed);
}
int world_set_game_speed(lua_State* L) {
    return apply_tracked_optional_float_setter(L, "game_speed", 0.05, 5.0,
                                               "scale must be nil or a finite number from 0.05 through 5.0");
}
int gameplay_stealth(lua_State* L) {
    return push_bool_getter(L, "stealth", script(L).owner.requirements.get_stealth);
}
int gameplay_set_stealth(lua_State* L) {
    return apply_tracked_bool_setter(L, "stealth");
}
int gameplay_no_wanted(lua_State* L) {
    return push_bool_getter(L, "no_wanted", script(L).owner.requirements.get_no_wanted);
}
int gameplay_set_no_wanted(lua_State* L) {
    return apply_tracked_bool_setter(L, "no_wanted");
}
int gameplay_shop_price_scale(lua_State* L) {
    return push_float_getter(L, "shop_price_scale", script(L).owner.requirements.get_shop_price_scale, 1.0f);
}
int gameplay_set_shop_price_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "shop_price_scale", 0.0, 5.0, false,
                                    "scale must be a finite number from 0.0 through 5.0");
}
int movement_free_fly(lua_State* L) {
    return push_bool_getter(L, "free_fly", script(L).owner.requirements.get_free_fly);
}
int movement_set_free_fly(lua_State* L) {
    return apply_tracked_bool_setter(L, "free_fly");
}
int movement_fly_speed(lua_State* L) {
    return push_float_getter(L, "fly_speed", script(L).owner.requirements.get_fly_speed, 25.0f);
}
int movement_set_fly_speed(lua_State* L) {
    return apply_tracked_num_setter(L, "fly_speed", 5.0, 200.0, false,
                                    "speed must be a finite number from 5.0 through 200.0");
}
int movement_speed(lua_State* L) {
    return push_float_getter(L, "speed", script(L).owner.requirements.get_move_speed, 1.0f);
}
int movement_set_speed(lua_State* L) {
    return apply_tracked_num_setter(L, "move_speed", 0.1, 10.0, false,
                                    "scale must be a finite number from 0.1 through 10.0");
}
int movement_jump_scale(lua_State* L) {
    return push_float_getter(L, "jump_scale", script(L).owner.requirements.get_jump_scale, 1.0f);
}
int movement_set_jump_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "jump_scale", 0.1, 5.0, false,
                                    "scale must be a finite number from 0.1 through 5.0");
}
int camera_pose(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "pose takes no arguments");
    auto& s = script(L);
    if (!s.owner.world_ready.load(std::memory_order_acquire))
        return failure(L, "world is not ready");
    if (!s.owner.requirements.get_camera_pose)
        return failure(L, "camera pose observer unavailable");
    CameraPoseSnapshot pose;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.get_camera_pose(s.owner.requirements.user, pose, reason);
    }
    if (!ok || !pose.valid)
        return failure(L, reason.empty() ? "camera pose unavailable" : reason.c_str());
    lua_createtable(L, 0, 17);
    lua_pushboolean(L, 1); lua_setfield(L, -2, "valid");
    number_field(L, "x", static_cast<double>(pose.x));
    number_field(L, "y", static_cast<double>(pose.y));
    number_field(L, "z", static_cast<double>(pose.z));
    number_field(L, "fwd_x", static_cast<double>(pose.fwd_x));
    number_field(L, "fwd_y", static_cast<double>(pose.fwd_y));
    number_field(L, "fwd_z", static_cast<double>(pose.fwd_z));
    number_field(L, "right_x", static_cast<double>(pose.right_x));
    number_field(L, "right_y", static_cast<double>(pose.right_y));
    number_field(L, "right_z", static_cast<double>(pose.right_z));
    number_field(L, "up_x", static_cast<double>(pose.up_x));
    number_field(L, "up_y", static_cast<double>(pose.up_y));
    number_field(L, "up_z", static_cast<double>(pose.up_z));
    number_field(L, "fov", static_cast<double>(pose.fov));
    number_field(L, "roll_deg", static_cast<double>(pose.roll_deg));
    if (pose.has_proj && std::isfinite(pose.proj_x) && std::isfinite(pose.proj_y) &&
        pose.proj_x > 0.05f && pose.proj_y > 0.05f) {
        number_field(L, "proj_x", static_cast<double>(pose.proj_x));
        number_field(L, "proj_y", static_cast<double>(pose.proj_y));
    }
    return 1;
}
int camera_roll(lua_State* L) {
    return push_float_getter(L, "roll", script(L).owner.requirements.get_camera_roll, 0.0f);
}
int camera_set_roll(lua_State* L) {
    return apply_tracked_num_setter(L, "camera_roll", -180.0, 180.0, false,
                                    "roll must be a finite angle from -180.0 through 180.0");
}
int camera_free_cam(lua_State* L) {
    return push_bool_getter(L, "free_cam", script(L).owner.requirements.get_free_cam);
}
int camera_set_free_cam(lua_State* L) {
    return apply_tracked_bool_setter(L, "free_cam");
}
int camera_free_cam_speed(lua_State* L) {
    return push_float_getter(L, "free_cam_speed", script(L).owner.requirements.get_free_cam_speed, 20.0f);
}
int camera_set_free_cam_speed(lua_State* L) {
    return apply_tracked_num_setter(L, "free_cam_speed", 1.0, 200.0, false,
                                    "speed must be a finite number from 1.0 through 200.0");
}
int camera_set_free_cam_pos(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TNUMBER || lua_type(L, 2) != LUA_TNUMBER || lua_type(L, 3) != LUA_TNUMBER)
        return failure(L, "x, y, z must be finite numbers");
    const double x = lua_tonumber(L, 1);
    const double y = lua_tonumber(L, 2);
    const double z = lua_tonumber(L, 3);
    if (!std::isfinite(static_cast<float>(x)) || !std::isfinite(static_cast<float>(y)) || !std::isfinite(static_cast<float>(z)))
        return failure(L, "x, y, z must be finite numbers");
    FreeCamDirection direction;
    const bool with_direction = s.manifest.lua_api >= 9 && lua_gettop(L) > 3;
    if (with_direction) {
        if (lua_gettop(L) != 6 || lua_type(L, 4) != LUA_TNUMBER || lua_type(L, 5) != LUA_TNUMBER ||
            lua_type(L, 6) != LUA_TNUMBER ||
            !FreeCamDirection::from_vector(lua_tonumber(L, 4), lua_tonumber(L, 5), lua_tonumber(L, 6), direction))
            return failure(L, "fwd_x, fwd_y, fwd_z must form a finite nonzero direction");
        if (!s.owner.requirements.get_free_cam || !s.owner.requirements.get_free_cam(s.owner.requirements.user))
            return failure(L, "enable Free Cam before restoring a direction");
    }
    if (!s.owner.requirements.set_free_cam_pos)
        return failure(L, "free cam position control unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.set_free_cam_pos(
            s.owner.requirements.user, static_cast<float>(x), static_cast<float>(y), static_cast<float>(z),
            with_direction ? &direction : nullptr, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed to set free cam position" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int camera_dof(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "dof takes no arguments");
    auto& s = script(L);
    if (!s.owner.requirements.get_camera_dof)
        return failure(L, "camera DOF observer unavailable");
    CameraDofConfig cfg;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.get_camera_dof(s.owner.requirements.user, cfg);
    }
    if (!ok)
        return failure(L, "camera DOF observer unavailable");
    lua_createtable(L, 0, 12);
    lua_pushboolean(L, cfg.override_active ? 1 : 0); lua_setfield(L, -2, "override_active");
    lua_pushboolean(L, cfg.enabled ? 1 : 0); lua_setfield(L, -2, "enabled");
    number_field(L, "focus_distance", static_cast<double>(cfg.focus_distance));
    number_field(L, "focal_length", static_cast<double>(cfg.focal_length));
    number_field(L, "aperture", static_cast<double>(cfg.aperture));
    number_field(L, "bokeh_size", static_cast<double>(cfg.bokeh_size));
    lua_pushboolean(L, cfg.live_valid ? 1 : 0); lua_setfield(L, -2, "live_valid");
    lua_pushboolean(L, cfg.live_enabled ? 1 : 0); lua_setfield(L, -2, "live_enabled");
    number_field(L, "live_focus_distance", static_cast<double>(cfg.live_focus_distance));
    number_field(L, "live_focal_length", static_cast<double>(cfg.live_focal_length));
    number_field(L, "live_aperture", static_cast<double>(cfg.live_aperture));
    number_field(L, "live_bokeh_size", static_cast<double>(cfg.live_bokeh_size));
    return 1;
}
int camera_set_dof(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (!s.owner.requirements.set_camera_dof)
        return failure(L, "camera DOF control unavailable");
    if (lua_isnoneornil(L, 1)) {
        std::string reason;
        bool ok = false;
        {
            Watchdog::HostPause pause(s.owner.watchdog);
            ok = apply_dof_tweak(s, false, false, 5.0f, 35.0f, 2.8f, 4.0f, reason);
        }
        if (!ok)
            return failure(L, reason.empty() ? "failed to reset DOF override" : reason.c_str());
        lua_pushboolean(L, 1);
        return 1;
    }
    if (lua_type(L, 1) != LUA_TTABLE)
        return failure(L, "options must be nil or a table");
    auto read_opt_num = [&](const char* field, double def_v, double lo, double hi, float& out_v) -> const char* {
        lua_getfield(L, 1, field);
        if (lua_isnil(L, -1)) { lua_pop(L, 1); out_v = static_cast<float>(def_v); return nullptr; }
        if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return "numeric DOF field expected"; }
        const double v = lua_tonumber(L, -1);
        lua_pop(L, 1);
        if (!std::isfinite(v) || v < lo || v > hi) return "DOF field out of allowed range";
        out_v = static_cast<float>(v);
        return nullptr;
    };
    bool enabled = true;
    lua_getfield(L, 1, "enabled");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TBOOLEAN) { lua_pop(L, 1); return failure(L, "enabled must be a boolean"); }
        enabled = lua_toboolean(L, -1) != 0;
    }
    lua_pop(L, 1);
    float focus_dist = 5.0f, focal_len = 35.0f, aperture = 2.8f, bokeh_size = 4.0f;
    if (const char* err = read_opt_num("focus_distance", 5.0, 0.1, 5000.0, focus_dist)) return failure(L, err);
    if (const char* err = read_opt_num("focal_length", 35.0, 1.0, 500.0, focal_len)) return failure(L, err);
    if (const char* err = read_opt_num("aperture", 2.8, 0.5, 64.0, aperture)) return failure(L, err);
    if (const char* err = read_opt_num("bokeh_size", 4.0, 0.0, 32.0, bokeh_size)) return failure(L, err);
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = apply_dof_tweak(s, true, enabled, focus_dist, focal_len, aperture, bokeh_size, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed to set camera DOF" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int camera_distance_scale(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "distance_scale takes no arguments");
    return push_float_getter(L, "distance_scale", script(L).owner.requirements.get_camera_distance_scale, 1.0f);
}
int camera_set_distance_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "camera_distance_scale", 0.25, 4.0, false,
                                    "scale must be a finite number from 0.25 through 4.0");
}
int camera_offset(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "offset takes no arguments");
    auto& s = script(L);
    float x = 0.0f, y = 0.0f, z = 0.0f;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        if (s.owner.requirements.get_camera_offset_x) x = s.owner.requirements.get_camera_offset_x(s.owner.requirements.user);
        if (s.owner.requirements.get_camera_offset_y) y = s.owner.requirements.get_camera_offset_y(s.owner.requirements.user);
        if (s.owner.requirements.get_camera_offset_z) z = s.owner.requirements.get_camera_offset_z(s.owner.requirements.user);
    }
    lua_createtable(L, 0, 3);
    number_field(L, "x", x);
    number_field(L, "y", y);
    number_field(L, "z", z);
    return 1;
}
int camera_set_offset(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TNUMBER || lua_type(L, 2) != LUA_TNUMBER || lua_type(L, 3) != LUA_TNUMBER)
        return failure(L, "x, y, z must be finite numbers");
    const double x = lua_tonumber(L, 1);
    const double y = lua_tonumber(L, 2);
    const double z = lua_tonumber(L, 3);
    if (!std::isfinite(x) || x < -3.0 || x > 3.0 ||
        !std::isfinite(y) || y < -3.0 || y > 3.0 ||
        !std::isfinite(z) || z < -5.0 || z > 5.0)
        return failure(L, "offset out of range (x/y -3..3, z -5..5)");
    std::string reason;
    if (!apply_gameplay_tweak_num(s, "camera_offset_x", x, reason) ||
        !apply_gameplay_tweak_num(s, "camera_offset_y", y, reason) ||
        !apply_gameplay_tweak_num(s, "camera_offset_z", z, reason))
        return failure(L, reason.empty() ? "camera offset control unavailable" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int camera_turn_speed(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "turn_speed takes no arguments");
    auto& s = script(L);
    float yaw = 1.0f, pitch = 1.0f;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        if (s.owner.requirements.get_camera_yaw_speed) yaw = s.owner.requirements.get_camera_yaw_speed(s.owner.requirements.user);
        if (s.owner.requirements.get_camera_pitch_speed) pitch = s.owner.requirements.get_camera_pitch_speed(s.owner.requirements.user);
    }
    lua_createtable(L, 0, 2);
    number_field(L, "yaw", yaw);
    number_field(L, "pitch", pitch);
    return 1;
}
int camera_set_turn_speed(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TNUMBER)
        return failure(L, "yaw scale must be a finite number from 0.1 through 5.0");
    const double yaw = lua_tonumber(L, 1);
    const double pitch = lua_isnoneornil(L, 2) ? yaw : lua_tonumber(L, 2);
    if (!lua_isnoneornil(L, 2) && lua_type(L, 2) != LUA_TNUMBER)
        return failure(L, "pitch scale must be a finite number from 0.1 through 5.0");
    if (!std::isfinite(yaw) || yaw < 0.1 || yaw > 5.0 ||
        !std::isfinite(pitch) || pitch < 0.1 || pitch > 5.0)
        return failure(L, "turn speed must be from 0.1 through 5.0");
    std::string reason;
    if (!apply_gameplay_tweak_num(s, "camera_yaw_speed", yaw, reason) ||
        !apply_gameplay_tweak_num(s, "camera_pitch_speed", pitch, reason))
        return failure(L, reason.empty() ? "camera turn speed control unavailable" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int camera_rig(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "rig takes no arguments");
    auto& s = script(L);
    if (!s.owner.requirements.get_camera_rig)
        return failure(L, "camera rig observer unavailable");
    CameraRigConfig cfg{};
    bool got_rig = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        got_rig = s.owner.requirements.get_camera_rig(s.owner.requirements.user, cfg);
    }
    if (!got_rig)
        return failure(L, "camera rig observer unavailable");
    lua_createtable(L, 0, 13);
    number_field(L, "distance_scale", cfg.distance_scale);
    number_field(L, "offset_x", cfg.offset_x);
    number_field(L, "offset_y", cfg.offset_y);
    number_field(L, "offset_z", cfg.offset_z);
    number_field(L, "yaw_speed", cfg.yaw_speed);
    number_field(L, "pitch_speed", cfg.pitch_speed);
    lua_pushboolean(L, cfg.has_input_damping ? 1 : 0); lua_setfield(L, -2, "has_input_damping");
    if (cfg.has_input_damping) number_field(L, "input_damping", cfg.input_damping);
    else { lua_pushnil(L); lua_setfield(L, -2, "input_damping"); }
    lua_pushboolean(L, cfg.has_pivot_smoothing ? 1 : 0); lua_setfield(L, -2, "has_pivot_smoothing");
    if (cfg.has_pivot_smoothing) number_field(L, "pivot_smoothing", cfg.pivot_smoothing);
    else { lua_pushnil(L); lua_setfield(L, -2, "pivot_smoothing"); }
    number_field(L, "sway_scale", cfg.sway_scale);
    lua_pushboolean(L, cfg.pitch_zoom ? 1 : 0); lua_setfield(L, -2, "pitch_zoom");
    lua_pushboolean(L, cfg.camera_shake ? 1 : 0); lua_setfield(L, -2, "camera_shake");
    return 1;
}
int camera_reset_rig(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_gettop(L) != 0) return failure(L, "reset_rig takes no arguments");
    static constexpr const char* kCamKeys[] = {
        "camera_distance_scale", "camera_offset_x", "camera_offset_y", "camera_offset_z",
        "camera_yaw_speed", "camera_pitch_speed", "camera_input_damping", "camera_pivot_smoothing",
        "camera_sway_scale", "camera_pitch_zoom", "camera_shake"
    };
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        std::string ignored;
        for (const char* k : kCamKeys) (void)revert_gameplay_tweak(s, k, ignored);
    }
    lua_pushboolean(L, 1);
    return 1;
}
int camera_set_rig(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_isnoneornil(L, 1)) return camera_reset_rig(L);
    if (lua_type(L, 1) != LUA_TTABLE) return failure(L, "options must be nil or a table");
    auto opt_num = [&](const char* field, const char* gp_key, double lo, double hi) -> const char* {
        lua_getfield(L, 1, field);
        if (lua_isnil(L, -1)) { lua_pop(L, 1); return nullptr; }
        if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return "camera rig field must be a number"; }
        const double v = lua_tonumber(L, -1);
        lua_pop(L, 1);
        if (!std::isfinite(v) || v < lo || v > hi) return "camera rig numeric field out of range";
        std::string err;
        if (!apply_gameplay_tweak_num(s, gp_key, v, err)) return "camera rig control unavailable";
        return nullptr;
    };
    auto opt_opt_num = [&](const char* field, const char* gp_key, double lo, double hi) -> const char* {
        lua_getfield(L, 1, field);
        if (lua_isnil(L, -1)) { lua_pop(L, 1); return nullptr; }
        if (lua_type(L, -1) == LUA_TBOOLEAN && lua_toboolean(L, -1) == 0) {
            lua_pop(L, 1);
            std::string err;
            (void)apply_gameplay_tweak_optional_num(s, gp_key, false, 0.0, err);
            return nullptr;
        }
        if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return "camera rig optional field must be number or false"; }
        const double v = lua_tonumber(L, -1);
        lua_pop(L, 1);
        if (!std::isfinite(v) || v < lo || v > hi) return "camera rig field out of range";
        std::string err;
        if (!apply_gameplay_tweak_num(s, gp_key, v, err)) return "camera rig control unavailable";
        return nullptr;
    };
    auto opt_bool = [&](const char* field, const char* gp_key) -> const char* {
        lua_getfield(L, 1, field);
        if (lua_isnil(L, -1)) { lua_pop(L, 1); return nullptr; }
        if (lua_type(L, -1) != LUA_TBOOLEAN) { lua_pop(L, 1); return "camera rig flag must be a boolean"; }
        const bool b = lua_toboolean(L, -1) != 0;
        lua_pop(L, 1);
        std::string err;
        if (!apply_gameplay_tweak_bool(s, gp_key, b, err)) return "camera rig control unavailable";
        return nullptr;
    };
    if (const char* e = opt_num("distance_scale", "camera_distance_scale", 0.25, 4.0)) return failure(L, e);
    if (const char* e = opt_num("offset_x", "camera_offset_x", -3.0, 3.0)) return failure(L, e);
    if (const char* e = opt_num("offset_y", "camera_offset_y", -3.0, 3.0)) return failure(L, e);
    if (const char* e = opt_num("offset_z", "camera_offset_z", -5.0, 5.0)) return failure(L, e);
    if (const char* e = opt_num("yaw_speed", "camera_yaw_speed", 0.1, 5.0)) return failure(L, e);
    if (const char* e = opt_num("pitch_speed", "camera_pitch_speed", 0.1, 5.0)) return failure(L, e);
    if (const char* e = opt_opt_num("input_damping", "camera_input_damping", 0.0, 1.0)) return failure(L, e);
    if (const char* e = opt_opt_num("pivot_smoothing", "camera_pivot_smoothing", 0.0, 100.0)) return failure(L, e);
    if (const char* e = opt_num("sway_scale", "camera_sway_scale", 0.0, 3.0)) return failure(L, e);
    if (const char* e = opt_bool("pitch_zoom", "camera_pitch_zoom")) return failure(L, e);
    if (const char* e = opt_bool("camera_shake", "camera_shake")) return failure(L, e);
    lua_pushboolean(L, 1);
    return 1;
}
int camera_world_to_screen(lua_State* L) {
    auto& s = script(L);
    if (lua_type(L, 1) != LUA_TNUMBER || lua_type(L, 2) != LUA_TNUMBER || lua_type(L, 3) != LUA_TNUMBER)
        return failure(L, "x, y, z must be finite numbers");
    const double wx = lua_tonumber(L, 1);
    const double wy = lua_tonumber(L, 2);
    const double wz = lua_tonumber(L, 3);
    if (!std::isfinite(wx) || !std::isfinite(wy) || !std::isfinite(wz))
        return failure(L, "x, y, z must be finite numbers");
    double sx = 0.0, sy = 0.0, depth = 0.0;
    bool on_screen = false;
    std::string reason;
    if (!project_world_to_screen(s, wx, wy, wz, sx, sy, depth, on_screen, reason))
        return failure(L, reason.c_str());
    lua_createtable(L, 0, 5);
    number_field(L, "x", sx);
    number_field(L, "y", sy);
    number_field(L, "depth", depth);
    lua_pushboolean(L, depth > 0.01 ? 1 : 0); lua_setfield(L, -2, "visible");
    lua_pushboolean(L, on_screen ? 1 : 0); lua_setfield(L, -2, "on_screen");
    return 1;
}
int world_ground_height(lua_State* L) {
    if (lua_type(L, 1) != LUA_TNUMBER || lua_type(L, 2) != LUA_TNUMBER)
        return failure(L, "x and z must be finite numbers");
    const double x = lua_tonumber(L, 1);
    const double z = lua_tonumber(L, 2);
    if (!std::isfinite(x) || !std::isfinite(z))
        return failure(L, "x and z must be finite numbers");
    auto& s = script(L);
    if (!s.owner.world_ready.load(std::memory_order_acquire))
        return failure(L, "world is not ready");
    if (!s.owner.requirements.query_ground_height)
        return failure(L, "ground height query unavailable");
    float out_y = 0.0f;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.query_ground_height(
            s.owner.requirements.user, static_cast<float>(x), static_cast<float>(z), out_y, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "ground height unavailable" : reason.c_str());
    lua_pushnumber(L, static_cast<double>(out_y));
    return 1;
}
int world_raycast(lua_State* L) {
    double max_dist = 250.0;
    if (!lua_isnoneornil(L, 1)) {
        if (lua_type(L, 1) != LUA_TNUMBER)
            return failure(L, "max_distance must be a finite number from 2.0 through 1000.0");
        max_dist = lua_tonumber(L, 1);
        if (!std::isfinite(max_dist) || max_dist < 2.0 || max_dist > 1000.0)
            return failure(L, "max_distance must be a finite number from 2.0 through 1000.0");
    }
    auto& s = script(L);
    if (!s.owner.world_ready.load(std::memory_order_acquire))
        return failure(L, "world is not ready");
    if (!s.owner.requirements.query_raycast)
        return failure(L, "camera raycast unavailable");
    RaycastHit hit;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.query_raycast(s.owner.requirements.user, static_cast<float>(max_dist), hit, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "camera raycast unavailable" : reason.c_str());
    lua_createtable(L, 0, hit.hit ? 5 : 1);
    lua_pushboolean(L, hit.hit ? 1 : 0); lua_setfield(L, -2, "hit");
    if (hit.hit) {
        number_field(L, "x", static_cast<double>(hit.x));
        number_field(L, "y", static_cast<double>(hit.y));
        number_field(L, "z", static_cast<double>(hit.z));
        number_field(L, "distance", static_cast<double>(hit.distance));
    }
    return 1;
}
bool raycast_finite_float(double v) noexcept {
    return std::isfinite(v) && std::isfinite(static_cast<float>(v));
}
bool parse_raycast_layer(lua_State* L, int idx, uint32_t& out_layer, const char*& err_out) {
    out_layer = 0u;
    if (lua_isnoneornil(L, idx)) return true;
    if (lua_type(L, idx) != LUA_TNUMBER) {
        err_out = "layer must be an integer from 0 through 511";
        return false;
    }
    const double v = lua_tonumber(L, idx);
    if (!std::isfinite(v) || v < 0.0 || v >= 512.0 || v != std::floor(v)) {
        err_out = "layer must be an integer from 0 through 511";
        return false;
    }
    out_layer = static_cast<uint32_t>(v);
    return true;
}
int push_raycast_segment_result(lua_State* L, const RaycastSegmentResult& res) {
    lua_createtable(L, 0, 10);
    lua_pushboolean(L, res.hit ? 1 : 0); lua_setfield(L, -2, "hit");
    number_field(L, "x", static_cast<double>(res.x));
    number_field(L, "y", static_cast<double>(res.y));
    number_field(L, "z", static_cast<double>(res.z));
    number_field(L, "nx", static_cast<double>(res.nx));
    number_field(L, "ny", static_cast<double>(res.ny));
    number_field(L, "nz", static_cast<double>(res.nz));
    number_field(L, "distance", static_cast<double>(res.distance));
    number_field(L, "fraction", static_cast<double>(res.fraction));
    number_field(L, "actor_key", static_cast<double>(res.actor_key));
    return 1;
}
int world_raycast_segment(lua_State* L) {
    double coords[6]{};
    for (int i = 0; i < 6; ++i) {
        if (lua_type(L, i + 1) != LUA_TNUMBER)
            return failure(L, "segment coordinates must be finite numbers");
        coords[i] = lua_tonumber(L, i + 1);
        if (!raycast_finite_float(coords[i]))
            return failure(L, "segment coordinates must be finite numbers");
    }
    uint32_t layer = 0u;
    const char* layer_err = nullptr;
    if (!parse_raycast_layer(L, 7, layer, layer_err))
        return failure(L, layer_err);
    const double dx = coords[3] - coords[0];
    const double dy = coords[4] - coords[1];
    const double dz = coords[5] - coords[2];
    const double seg_len = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (!std::isfinite(seg_len) || seg_len <= 1e-4 || static_cast<float>(seg_len) <= 1e-4f)
        return failure(L, "raycast segment length must exceed 1e-4");
    double ex = coords[3], ey = coords[4], ez = coords[5];
    if (seg_len > 1000.0) {
        const double scale = 1000.0 / seg_len;
        ex = coords[0] + dx * scale;
        ey = coords[1] + dy * scale;
        ez = coords[2] + dz * scale;
        if (!raycast_finite_float(ex) || !raycast_finite_float(ey) || !raycast_finite_float(ez))
            return failure(L, "segment coordinates must be finite numbers");
    }
    const float fx1 = static_cast<float>(coords[0]), fy1 = static_cast<float>(coords[1]), fz1 = static_cast<float>(coords[2]);
    const float fx2 = static_cast<float>(ex), fy2 = static_cast<float>(ey), fz2 = static_cast<float>(ez);
    const double fdx = static_cast<double>(fx2) - static_cast<double>(fx1);
    const double fdy = static_cast<double>(fy2) - static_cast<double>(fy1);
    const double fdz = static_cast<double>(fz2) - static_cast<double>(fz1);
    const double fseg_len = std::sqrt(fdx * fdx + fdy * fdy + fdz * fdz);
    if (!std::isfinite(fseg_len) || fseg_len <= 1e-4)
        return failure(L, "raycast segment length must exceed 1e-4");
    auto& s = script(L);
    if (!s.owner.limits.snapshot_provider)
        return failure(L, "3D physics raycast requires [Lua] SnapshotProvider=1");
    if (!s.owner.world_ready.load(std::memory_order_acquire))
        return failure(L, "world is not ready");
    if (!s.owner.requirements.query_raycast_segment)
        return failure(L, "3D raycast unavailable");
    RaycastSegmentResult res{};
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.query_raycast_segment(
            s.owner.requirements.user, fx1, fy1, fz1, fx2, fy2, fz2, layer, res, reason);
    }
    if (!ok) {
        return failure(L, reason.empty() ? "3D raycast unavailable" : reason.c_str());
    }
    return push_raycast_segment_result(L, res);
}
int world_raycast_dir(lua_State* L) {
    double origin[3]{};
    for (int i = 0; i < 3; ++i) {
        if (lua_type(L, i + 1) != LUA_TNUMBER)
            return failure(L, "origin coordinates must be finite numbers");
        origin[i] = lua_tonumber(L, i + 1);
        if (!raycast_finite_float(origin[i]))
            return failure(L, "origin coordinates must be finite numbers");
    }
    double dir[3]{};
    for (int i = 0; i < 3; ++i) {
        if (lua_type(L, i + 4) != LUA_TNUMBER)
            return failure(L, "direction coordinates must be finite numbers");
        dir[i] = lua_tonumber(L, i + 4);
        if (!raycast_finite_float(dir[i]))
            return failure(L, "direction coordinates must be finite numbers");
    }
    const double dir_len = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    if (!std::isfinite(dir_len) || dir_len <= 1e-6)
        return failure(L, "raycast direction vector must be non-zero");
    if (lua_type(L, 7) != LUA_TNUMBER)
        return failure(L, "max_dist must be a finite number in (0, 1000]");
    const double max_dist = lua_tonumber(L, 7);
    if (!std::isfinite(max_dist) || max_dist <= 0.0 || max_dist > 1000.0)
        return failure(L, "max_dist must be a finite number in (0, 1000]");
    if (max_dist <= 1e-4 || static_cast<float>(max_dist) <= 1e-4f)
        return failure(L, "raycast max_dist must exceed 1e-4");
    uint32_t layer = 0u;
    const char* layer_err = nullptr;
    if (!parse_raycast_layer(L, 8, layer, layer_err))
        return failure(L, layer_err);
    const double inv = 1.0 / dir_len;
    const double ex = origin[0] + dir[0] * inv * max_dist;
    const double ey = origin[1] + dir[1] * inv * max_dist;
    const double ez = origin[2] + dir[2] * inv * max_dist;
    if (!raycast_finite_float(ex) || !raycast_finite_float(ey) || !raycast_finite_float(ez))
        return failure(L, "raycast endpoint coordinates must be finite");
    const float fx1 = static_cast<float>(origin[0]), fy1 = static_cast<float>(origin[1]), fz1 = static_cast<float>(origin[2]);
    const float fx2 = static_cast<float>(ex), fy2 = static_cast<float>(ey), fz2 = static_cast<float>(ez);
    const double fdx = static_cast<double>(fx2) - static_cast<double>(fx1);
    const double fdy = static_cast<double>(fy2) - static_cast<double>(fy1);
    const double fdz = static_cast<double>(fz2) - static_cast<double>(fz1);
    const double fseg_len = std::sqrt(fdx * fdx + fdy * fdy + fdz * fdz);
    if (!std::isfinite(fseg_len) || fseg_len <= 1e-4)
        return failure(L, "raycast segment length must exceed 1e-4");
    auto& s = script(L);
    if (!s.owner.limits.snapshot_provider)
        return failure(L, "3D physics raycast requires [Lua] SnapshotProvider=1");
    if (!s.owner.world_ready.load(std::memory_order_acquire))
        return failure(L, "world is not ready");
    if (!s.owner.requirements.query_raycast_segment)
        return failure(L, "3D raycast unavailable");
    RaycastSegmentResult res{};
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.query_raycast_segment(
            s.owner.requirements.user, fx1, fy1, fz1, fx2, fy2, fz2, layer, res, reason);
    }
    if (!ok) {
        return failure(L, reason.empty() ? "3D raycast unavailable" : reason.c_str());
    }
    return push_raycast_segment_result(L, res);
}
int world_map_zoom(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "map_zoom takes no arguments");
    auto& s = script(L);
    if (!s.owner.world_ready.load(std::memory_order_acquire))
        return failure(L, "world is not ready");
    if (!s.owner.requirements.get_map_zoom)
        return failure(L, "world map zoom observer unavailable");
    float zoom = 1.0f;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.get_map_zoom(s.owner.requirements.user, zoom, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "world map zoom unavailable" : reason.c_str());
    lua_pushnumber(L, static_cast<double>(zoom));
    return 1;
}
int world_map_zoom_scale(lua_State* L) {
    return push_float_getter(L, "map_zoom_scale", script(L).owner.requirements.get_map_zoom_scale, 1.0f);
}
int world_set_map_zoom_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "map_zoom_scale", 0.2, 4.0, false,
                                    "scale must be a finite number from 0.2 through 4.0");
}
int gameplay_craft_cost_scale(lua_State* L) {
    return push_float_getter(L, "craft_cost_scale", script(L).owner.requirements.get_craft_cost_scale, 1.0f);
}
int gameplay_set_craft_cost_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "craft_cost_scale", 0.0, 1.0, false,
                                    "scale must be a finite number from 0.0 through 1.0");
}
int gameplay_item_cooldown_scale(lua_State* L) {
    return push_float_getter(L, "item_cooldown_scale", script(L).owner.requirements.get_item_cooldown_scale, 1.0f);
}
int gameplay_set_item_cooldown_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "item_cooldown_scale", 0.0, 10.0, false,
                                    "scale must be a finite number from 0.0 through 10.0");
}
int gameplay_loot_drop_scale(lua_State* L) {
    return push_float_getter(L, "loot_drop_scale", script(L).owner.requirements.get_loot_drop_scale, 1.0f);
}
int gameplay_set_loot_drop_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "loot_drop_scale", 0.0, 20.0, false,
                                    "scale must be a finite number from 0.0 through 20.0");
}
int gameplay_parry_range_scale(lua_State* L) {
    return push_float_getter(L, "parry_range_scale", script(L).owner.requirements.get_parry_range_scale, 1.0f);
}
int gameplay_set_parry_range_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "parry_range_scale", 0.25, 5.0, false,
                                    "scale must be a finite number from 0.25 through 5.0");
}
int gameplay_conquest_gauge_scale(lua_State* L) {
    return push_float_getter(L, "conquest_gauge_scale", script(L).owner.requirements.get_conquest_gauge_scale, 1.0f);
}
int gameplay_set_conquest_gauge_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "conquest_gauge_scale", 0.0, 5.0, false,
                                    "scale must be a finite number from 0.0 through 5.0");
}
int gameplay_ignore_wanted_surcharge(lua_State* L) {
    return push_bool_getter(L, "ignore_wanted_surcharge", script(L).owner.requirements.get_ignore_wanted_surcharge);
}
int gameplay_set_ignore_wanted_surcharge(lua_State* L) {
    return apply_tracked_bool_setter(L, "ignore_wanted_surcharge");
}
int fishing_catch_multiplier(lua_State* L) {
    return push_int_getter(L, "catch_multiplier", script(L).owner.requirements.get_fish_catch_multiplier, 1);
}
int fishing_set_catch_multiplier(lua_State* L) {
    return apply_tracked_num_setter(L, "fish_catch_multiplier", 1.0, 100.0, true,
                                    "multiplier must be an integer from 1 through 100");
}
int fishing_bug_catch_multiplier(lua_State* L) {
    return push_int_getter(L, "bug_catch_multiplier", script(L).owner.requirements.get_bug_catch_multiplier, 1);
}
int fishing_set_bug_catch_multiplier(lua_State* L) {
    return apply_tracked_num_setter(L, "bug_catch_multiplier", 1.0, 100.0, true,
                                    "multiplier must be an integer from 1 through 100");
}
int fishing_trap_chance_scale(lua_State* L) {
    return push_float_getter(L, "trap_chance_scale", script(L).owner.requirements.get_trap_chance_scale, 1.0f);
}
int fishing_set_trap_chance_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "trap_chance_scale", 0.0, 10.0, false,
                                    "scale must be a finite number from 0.0 through 10.0");
}
int pets_loose_loot_blocked(lua_State* L) {
    return push_bool_getter(L, "loose_loot_blocked", script(L).owner.requirements.get_pet_loose_loot_blocked);
}
int pets_set_loose_loot_blocked(lua_State* L) {
    return apply_tracked_bool_setter(L, "pet_loose_loot_blocked");
}
int pets_body_loot_blocked(lua_State* L) {
    return push_bool_getter(L, "body_loot_blocked", script(L).owner.requirements.get_pet_body_loot_blocked);
}
int pets_set_body_loot_blocked(lua_State* L) {
    return apply_tracked_bool_setter(L, "pet_body_loot_blocked");
}
int mounts_dragon_anywhere(lua_State* L) {
    return push_bool_getter(L, "dragon_anywhere", script(L).owner.requirements.get_dragon_anywhere);
}
int mounts_set_dragon_anywhere(lua_State* L) {
    return apply_tracked_bool_setter(L, "dragon_anywhere");
}
int mounts_display_stamina_lock(lua_State* L) {
    return push_bool_getter(L, "display_stamina_lock", script(L).owner.requirements.get_mount_display_stamina_lock);
}
int mounts_set_display_stamina_lock(lua_State* L) {
    return apply_tracked_bool_setter(L, "mount_display_stamina_lock");
}
int skills_max_level(lua_State* L) {
    uint32_t ordinal = 0;
    if (!row_argument(L, 1, ordinal)) return failure(L, "ordinal must be an integer from 0 through 65534");
    auto& s = script(L);
    if (!s.owner.requirements.read_sublevel_max_level)
        return failure(L, "sublevel max_level reader unavailable");
    int32_t cap = 0;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.read_sublevel_max_level(s.owner.requirements.user, static_cast<uint16_t>(ordinal), cap, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed reading sublevel max_level" : reason.c_str());
    lua_pushinteger(L, cap);
    return 1;
}
int skills_set_max_level(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    uint32_t ordinal = 0;
    if (!row_argument(L, 1, ordinal)) return failure(L, "ordinal must be an integer from 0 through 65534");
    if (lua_type(L, 2) != LUA_TNUMBER) return failure(L, "cap must be an integer from 1 through 9999");
    const double raw = lua_tonumber(L, 2);
    if (!std::isfinite(raw) || raw < 1.0 || raw > 9999.0 || raw != std::floor(raw))
        return failure(L, "cap must be an integer from 1 through 9999");
    std::string reason;
    if (!apply_sublevel_cap_tweak(s, static_cast<uint16_t>(ordinal), static_cast<int32_t>(raw), reason))
        return failure(L, reason.empty() ? "failed setting sublevel max_level" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int minigames_ban_bypass(lua_State* L) {
    return push_bool_getter(L, "ban_bypass", script(L).owner.requirements.get_minigame_ban_bypass);
}
int minigames_set_ban_bypass(lua_State* L) {
    return apply_tracked_bool_setter(L, "minigame_ban_bypass");
}
int minigames_ban_duration_days(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "ban_duration_days takes no arguments");
    auto& s = script(L);
    if (!s.owner.requirements.read_minigame_ban_days)
        return failure(L, "minigame ban duration reader unavailable");
    uint32_t days = 0;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.read_minigame_ban_days(s.owner.requirements.user, days, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed reading minigame ban duration" : reason.c_str());
    lua_pushinteger(L, static_cast<lua_Integer>(days));
    return 1;
}
int minigames_set_ban_duration_days(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, "days must be an integer from 0 through 36500");
    const double raw = lua_tonumber(L, 1);
    if (!std::isfinite(raw) || raw < 0.0 || raw > 36500.0 || raw != std::floor(raw))
        return failure(L, "days must be an integer from 0 through 36500");
    std::string reason;
    if (!apply_minigame_ban_days_tweak(s, static_cast<uint32_t>(raw), reason))
        return failure(L, reason.empty() ? "failed setting minigame ban duration" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int minigames_boss_rush_limit_scale(lua_State* L) {
    return push_float_getter(L, "boss_rush_limit_scale", script(L).owner.requirements.get_boss_rush_limit_scale, 1.0f);
}
int minigames_set_boss_rush_limit_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "boss_rush_limit_scale", 0.25, 10.0, false,
                                    "scale must be a finite number from 0.25 through 10.0");
}
int world_wind_scale(lua_State* L) {
    return push_float_getter(L, "wind_scale", script(L).owner.requirements.get_wind_scale, 1.0f);
}
int world_set_wind_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "wind_scale", 0.0, 5.0, false,
                                    "scale must be a finite number from 0.0 through 5.0");
}
int world_trails_enabled(lua_State* L) {
    return push_bool_getter(L, "trails_enabled", script(L).owner.requirements.get_trails_enabled, true);
}
int world_set_trails_enabled(lua_State* L) {
    return apply_tracked_bool_setter(L, "trails_enabled");
}
bool read_actor_key_arg(lua_State* L, int idx, uint32_t& out_key) {
    const int tp = lua_type(L, idx);
    if (tp == LUA_TNUMBER) {
        const double v = lua_tonumber(L, idx);
        if (!std::isfinite(v) || v < 1.0 || v > 4294967295.0 || v != std::floor(v)) return false;
        out_key = static_cast<uint32_t>(v);
        return true;
    }
    if (tp == LUA_TTABLE) {
        lua_getfield(L, idx, "key");
        const bool ok = lua_type(L, -1) == LUA_TNUMBER;
        const double v = ok ? lua_tonumber(L, -1) : 0.0;
        lua_pop(L, 1);
        if (!ok || !std::isfinite(v) || v < 1.0 || v > 4294967295.0 || v != std::floor(v)) return false;
        out_key = static_cast<uint32_t>(v);
        return true;
    }
    return false;
}
int actors_has_aggro(lua_State* L) {
    auto& s = script(L);
    std::string reason;
    if (!snapshot_ready(s, false, "actor aggro observer requires [Lua] SnapshotProvider=1", reason))
        return failure(L, reason.c_str());
    uint32_t actor_key = 0;
    if (!read_actor_key_arg(L, 1, actor_key))
        return failure(L, "actor must be a non-zero actor key or actor table");
    uint32_t target_key = 0;
    if (!lua_isnoneornil(L, 2)) {
        if (!read_actor_key_arg(L, 2, target_key))
            return failure(L, "target must be a non-zero actor key or actor table");
    }
    if (!s.owner.requirements.check_actor_has_aggro)
        return failure(L, "actor aggro observer unavailable");
    bool has = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        if (!s.owner.requirements.check_actor_has_aggro(s.owner.requirements.user, actor_key, target_key, has, reason))
            return failure(L, reason.empty() ? "failed reading actor aggro" : reason.c_str());
    }
    lua_pushboolean(L, has ? 1 : 0);
    return 1;
}
int appearance_parts(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "parts takes no arguments");
    auto& s = script(L);
    if (!s.owner.world_ready.load(std::memory_order_acquire))
        return failure(L, "world is not ready");
    if (!s.owner.requirements.get_appearance_parts)
        return failure(L, "appearance parts observer unavailable");
    std::vector<AppearancePartEntry> list;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.get_appearance_parts(s.owner.requirements.user, list, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "appearance parts unavailable" : reason.c_str());
    lua_createtable(L, static_cast<int>(list.size()), 0);
    for (size_t i = 0; i < list.size(); ++i) {
        const auto& e = list[i];
        lua_createtable(L, 0, e.name.empty() ? 3 : 4);
        number_field(L, "key", static_cast<double>(e.key));
        if (!e.name.empty()) {
            lua_pushlstring(L, e.name.data(), e.name.size());
            lua_setfield(L, -2, "name");
        }
        number_field(L, "override_mode", static_cast<double>(e.override_mode));
        number_field(L, "last_native", static_cast<double>(e.last_native));
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    return 1;
}
int appearance_set_part_visibility(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    const double raw_key = lua_type(L, 1) == LUA_TNUMBER ? lua_tonumber(L, 1) : -1;
    if (!std::isfinite(raw_key) || raw_key < 1 || raw_key > UINT32_MAX || raw_key != std::floor(raw_key))
        return failure(L, "key must be a nonzero unsigned 32-bit integer");
    const double raw_mode = lua_type(L, 2) == LUA_TNUMBER ? lua_tonumber(L, 2) : 99;
    if (!std::isfinite(raw_mode) || raw_mode < -1.0 || raw_mode > 1.0 || raw_mode != std::floor(raw_mode))
        return failure(L, "mode must be -1 (native), 0 (hide), or 1 (show)");
    std::string reason;
    if (!apply_part_vis_tweak(s, static_cast<uint32_t>(raw_key), static_cast<int8_t>(raw_mode), reason))
        return failure(L, reason.empty() ? "failed to set part visibility" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int appearance_clear_part_overrides(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "clear_part_overrides takes no arguments");
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    std::string reason;
    if (!clear_part_vis_tweaks(s, reason))
        return failure(L, reason.empty() ? "failed to clear part overrides" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int appearance_customization(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "customization takes no arguments");
    auto& s = script(L);
    if (!s.owner.world_ready.load(std::memory_order_acquire))
        return failure(L, "world is not ready");
    if (!s.owner.requirements.get_customization_state)
        return failure(L, "customization observer unavailable");
    CustomizationRecord rec;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.get_customization_state(s.owner.requirements.user, rec, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "customization observer unavailable" : reason.c_str());
    lua_createtable(L, 0, 3);
    lua_pushboolean(L, rec.valid ? 1 : 0); lua_setfield(L, -2, "valid");
    lua_createtable(L, static_cast<int>(rec.mesh_parts.size()), 0);
    for (size_t i = 0; i < rec.mesh_parts.size(); ++i) {
        lua_createtable(L, 0, 2);
        number_field(L, "part", static_cast<double>(rec.mesh_parts[i].first));
        number_field(L, "value", static_cast<double>(rec.mesh_parts[i].second));
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    lua_setfield(L, -2, "mesh_parts");
    lua_createtable(L, static_cast<int>(rec.decorations.size()), 0);
    for (size_t i = 0; i < rec.decorations.size(); ++i) {
        lua_createtable(L, 0, 2);
        number_field(L, "index", static_cast<double>(rec.decorations[i].first));
        number_field(L, "value", static_cast<double>(rec.decorations[i].second));
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    lua_setfield(L, -2, "decorations");
    return 1;
}
int ui_open_panel(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TSTRING)
        return failure(L, "panel_name must be a non-empty string");
    size_t len = 0;
    const char* raw = lua_tolstring(L, 1, &len);
    if (!raw || len == 0 || len >= 64)
        return failure(L, "panel_name must be 1..63 characters");
    if (!s.owner.requirements.queue_open_ui_panel)
        return failure(L, "UI panel open action unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.queue_open_ui_panel(s.owner.requirements.user, std::string_view(raw, len), reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed to queue UI panel open" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int ui_observed_panels(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "observed_panels takes no arguments");
    auto& s = script(L);
    if (!s.owner.requirements.get_observed_ui_panels)
        return failure(L, "UI panel observer unavailable");
    std::vector<std::string> list;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.get_observed_ui_panels(s.owner.requirements.user, list);
    }
    if (!ok)
        return failure(L, "UI panel observer unavailable");
    lua_createtable(L, static_cast<int>(list.size()), 0);
    for (size_t i = 0; i < list.size(); ++i) {
        lua_pushlstring(L, list[i].data(), list[i].size());
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    return 1;
}
int ui_close_panel(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    std::string_view panel_sv;
    if (!lua_isnoneornil(L, 1)) {
        if (lua_type(L, 1) != LUA_TSTRING)
            return failure(L, "panel_name must be a string or nil");
        size_t len = 0;
        const char* raw = lua_tolstring(L, 1, &len);
        if (!raw || len >= 64)
            return failure(L, "panel_name must be 0..63 characters");
        panel_sv = std::string_view(raw, len);
    }
    if (!s.owner.requirements.queue_close_ui_panel)
        return failure(L, "UI panel close action unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.queue_close_ui_panel(s.owner.requirements.user, panel_sv, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed to close UI panel" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int ui_state(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "ui.state takes no arguments");
    auto& s = script(L);
    if (!s.owner.requirements.read_ui_state)
        return failure(L, "UI state observer unavailable");
    UiStateSnapshot st{};
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.read_ui_state(s.owner.requirements.user, st, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "UI state observer unavailable" : reason.c_str());
    lua_createtable(L, 0, 6);
    lua_pushboolean(L, st.available ? 1 : 0); lua_setfield(L, -2, "available");
    lua_pushboolean(L, st.world_map_open ? 1 : 0); lua_setfield(L, -2, "world_map_open");
    lua_pushboolean(L, st.main_menu_open ? 1 : 0); lua_setfield(L, -2, "main_menu_open");
    lua_pushboolean(L, st.menu_open ? 1 : 0); lua_setfield(L, -2, "menu_open");
    number_field(L, "menu_time_scale", static_cast<double>(st.menu_time_scale));
    number_field(L, "active_control_count", static_cast<double>(st.active_control_count));
    return 1;
}
int ui_letterbox(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "letterbox takes no arguments");
    auto& s = script(L);
    bool en = true;
    float sc = 1.0f;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        if (s.owner.requirements.get_hud_letterbox) en = s.owner.requirements.get_hud_letterbox(s.owner.requirements.user);
        if (s.owner.requirements.get_hud_letterbox_scale) sc = s.owner.requirements.get_hud_letterbox_scale(s.owner.requirements.user);
    }
    lua_createtable(L, 0, 2);
    lua_pushboolean(L, en ? 1 : 0); lua_setfield(L, -2, "enabled");
    number_field(L, "scale", sc);
    return 1;
}
int ui_set_letterbox(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    std::string reason;
    if (lua_type(L, 1) == LUA_TTABLE) {
        bool touched = false;
        lua_getfield(L, 1, "enabled");
        if (!lua_isnil(L, -1)) {
            if (lua_type(L, -1) != LUA_TBOOLEAN) return failure(L, "enabled must be a boolean");
            const bool en = lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);
            if (!apply_gameplay_tweak_bool(s, "hud_letterbox", en, reason))
                return failure(L, reason.empty() ? "hud letterbox control unavailable" : reason.c_str());
            touched = true;
        } else lua_pop(L, 1);
        lua_getfield(L, 1, "scale");
        if (!lua_isnil(L, -1)) {
            if (lua_type(L, -1) != LUA_TNUMBER) return failure(L, "scale must be a number");
            const double sc = lua_tonumber(L, -1);
            lua_pop(L, 1);
            if (!std::isfinite(sc) || sc < 0.0 || sc > 4.0) return failure(L, "scale must be from 0.0 through 4.0");
            if (!apply_gameplay_tweak_num(s, "hud_letterbox_scale", sc, reason))
                return failure(L, reason.empty() ? "hud letterbox scale control unavailable" : reason.c_str());
            touched = true;
        } else lua_pop(L, 1);
        if (!touched) return failure(L, "set_letterbox options table has no valid fields");
        lua_pushboolean(L, 1);
        return 1;
    }
    if (lua_type(L, 1) != LUA_TBOOLEAN)
        return failure(L, "enabled must be a boolean (or options table)");
    const bool en = lua_toboolean(L, 1) != 0;
    if (!apply_gameplay_tweak_bool(s, "hud_letterbox", en, reason))
        return failure(L, reason.empty() ? "hud letterbox control unavailable" : reason.c_str());
    if (!lua_isnoneornil(L, 2)) {
        if (lua_type(L, 2) != LUA_TNUMBER) return failure(L, "scale must be a finite number from 0.0 through 4.0");
        const double sc = lua_tonumber(L, 2);
        if (!std::isfinite(sc) || sc < 0.0 || sc > 4.0) return failure(L, "scale must be from 0.0 through 4.0");
        if (!apply_gameplay_tweak_num(s, "hud_letterbox_scale", sc, reason))
            return failure(L, reason.empty() ? "hud letterbox scale control unavailable" : reason.c_str());
    }
    lua_pushboolean(L, 1);
    return 1;
}
int ui_hud_elements(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "hud_elements takes no arguments");
    auto& s = script(L);
    if (!s.owner.requirements.hud_list_elements)
        return failure(L, "HUD element observer unavailable");
    std::vector<HudElementState> list;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.hud_list_elements(s.owner.requirements.user, list, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "HUD element observer unavailable" : reason.c_str());
    lua_createtable(L, static_cast<int>(list.size()), 0);
    for (std::size_t i = 0; i < list.size(); ++i) {
        lua_createtable(L, 0, 4);
        lua_pushlstring(L, list[i].name.data(), list[i].name.size()); lua_setfield(L, -2, "name");
        lua_pushboolean(L, list[i].found ? 1 : 0); lua_setfield(L, -2, "found");
        lua_pushboolean(L, list[i].has_override ? 1 : 0); lua_setfield(L, -2, "has_override");
        lua_pushboolean(L, list[i].visible ? 1 : 0); lua_setfield(L, -2, "visible");
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    return 1;
}
int ui_hud_element(lua_State* L) {
    if (lua_type(L, 1) != LUA_TSTRING) return failure(L, "element name string required");
    const std::string_view name(lua_tostring(L, 1), lua_objlen(L, 1));
    if (name.empty()) return failure(L, "element name must not be empty");
    auto& s = script(L);
    if (!s.owner.requirements.hud_get_element)
        return failure(L, "HUD element observer unavailable");
    HudElementState st{};
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.hud_get_element(s.owner.requirements.user, std::string(name).c_str(), st, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "HUD element observer unavailable" : reason.c_str());
    lua_createtable(L, 0, 4);
    lua_pushlstring(L, st.name.data(), st.name.size()); lua_setfield(L, -2, "name");
    lua_pushboolean(L, st.found ? 1 : 0); lua_setfield(L, -2, "found");
    lua_pushboolean(L, st.has_override ? 1 : 0); lua_setfield(L, -2, "has_override");
    lua_pushboolean(L, st.visible ? 1 : 0); lua_setfield(L, -2, "visible");
    return 1;
}
int ui_set_hud_element(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TSTRING || lua_type(L, 2) != LUA_TBOOLEAN)
        return failure(L, "set_hud_element(name, visible) requires string and boolean");
    const std::string_view name(lua_tostring(L, 1), lua_objlen(L, 1));
    const bool visible = lua_toboolean(L, 2) != 0;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = tracked_hud_set_element(s, name, visible, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "failed to set HUD element" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int ui_add_class(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TSTRING || lua_type(L, 2) != LUA_TSTRING)
        return failure(L, "add_class(name, class_name) requires two strings");
    const std::string_view name(lua_tostring(L, 1), lua_objlen(L, 1));
    const std::string_view cls(lua_tostring(L, 2), lua_objlen(L, 2));
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = tracked_hud_add_class(s, name, cls, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "failed to add HUD class" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int ui_remove_class(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TSTRING || lua_type(L, 2) != LUA_TSTRING)
        return failure(L, "remove_class(name, class_name) requires two strings");
    const std::string_view name(lua_tostring(L, 1), lua_objlen(L, 1));
    const std::string_view cls(lua_tostring(L, 2), lua_objlen(L, 2));
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = tracked_hud_remove_class(s, name, cls, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "failed to remove HUD class" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int ui_set_float_property(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TSTRING || lua_type(L, 2) != LUA_TNUMBER || lua_type(L, 3) != LUA_TNUMBER)
        return failure(L, "set_float_property(name, prop_id, value [, flag]) requires string, integer, number");
    const std::string_view name(lua_tostring(L, 1), lua_objlen(L, 1));
    const double pid_d = lua_tonumber(L, 2);
    const double val_d = lua_tonumber(L, 3);
    if (name.empty() || !std::isfinite(pid_d) || pid_d != std::floor(pid_d) || pid_d < 0.0 || pid_d > 255.0)
        return failure(L, "prop_id must be an integer from 0 through 255");
    if (!std::isfinite(val_d)) return failure(L, "value must be a finite number");
    uint8_t flag = 1u;
    if (!lua_isnoneornil(L, 4)) {
        if (lua_type(L, 4) != LUA_TNUMBER) return failure(L, "flag must be an integer from 0 through 255");
        const double fl_d = lua_tonumber(L, 4);
        if (!std::isfinite(fl_d) || fl_d != std::floor(fl_d) || fl_d < 0.0 || fl_d > 255.0)
            return failure(L, "flag must be an integer from 0 through 255");
        flag = static_cast<uint8_t>(fl_d);
    }
    if (!s.owner.requirements.hud_set_float_property)
        return failure(L, "HUD float property control unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.hud_set_float_property(
            s.owner.requirements.user, std::string(name).c_str(),
            static_cast<uint8_t>(pid_d), static_cast<float>(val_d), flag, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "failed to set HUD float property" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int ui_clear_hud_overrides(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "clear_hud_overrides takes no arguments");
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = tracked_hud_clear_overrides(s, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "failed clearing HUD overrides" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int appearance_character_scale(lua_State* L) {
    uint32_t row = 0;
    if (!row_argument(L, 1, row)) return failure(L, "row must be an integer from 0 through 65534");
    auto& s = script(L);
    if (!s.owner.requirements.read_character_scale)
        return failure(L, "character_scale reader unavailable");
    float scale = 1.0f;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.read_character_scale(s.owner.requirements.user, static_cast<uint16_t>(row), scale, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed reading character_scale" : reason.c_str());
    lua_pushnumber(L, static_cast<double>(scale));
    return 1;
}
int appearance_set_character_scale(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    uint32_t row = 0;
    if (!row_argument(L, 1, row)) return failure(L, "row must be an integer from 0 through 65534");
    if (lua_type(L, 2) != LUA_TNUMBER) return failure(L, "scale must be finite 0.25..4.0");
    const double raw = lua_tonumber(L, 2);
    if (!std::isfinite(raw) || raw < 0.25 || raw > 4.0)
        return failure(L, "scale must be finite 0.25..4.0");
    std::string reason;
    if (!apply_char_scale_tweak(s, static_cast<uint16_t>(row), static_cast<float>(raw), reason))
        return failure(L, reason.empty() ? "failed setting character_scale" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int appearance_dye_palettes(lua_State* L) {
    std::size_t limit = 64;
    if (!lua_isnoneornil(L, 1)) {
        if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, "limit must be an integer 1..256");
        const double lv = lua_tonumber(L, 1);
        if (!std::isfinite(lv) || lv < 1.0 || lv > 256.0 || lv != std::floor(lv))
            return failure(L, "limit must be an integer 1..256");
        limit = static_cast<std::size_t>(lv);
    }
    auto& s = script(L);
    if (!s.owner.requirements.read_dye_palettes)
        return failure(L, "dye palettes reader unavailable");
    std::vector<DyeColorGroupEntry> groups;
    std::vector<DyeTexturePaletteEntry> palettes;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.read_dye_palettes(s.owner.requirements.user, limit, groups, palettes, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed reading dye palettes" : reason.c_str());
    lua_createtable(L, 0, 2);
    lua_createtable(L, static_cast<int>(groups.size()), 0);
    for (std::size_t i = 0; i < groups.size(); ++i) {
        const auto& g = groups[i];
        lua_createtable(L, 0, 5);
        number_field(L, "row", static_cast<double>(g.row));
        number_field(L, "key", static_cast<double>(g.key));
        lua_pushlstring(L, g.internal_name.data(), g.internal_name.size()); lua_setfield(L, -2, "name");
        lua_pushboolean(L, g.is_blocked ? 1 : 0); lua_setfield(L, -2, "is_blocked");
        number_field(L, "color_count", static_cast<double>(g.color_count));
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    lua_setfield(L, -2, "color_groups");
    lua_createtable(L, static_cast<int>(palettes.size()), 0);
    for (std::size_t i = 0; i < palettes.size(); ++i) {
        const auto& p = palettes[i];
        lua_createtable(L, 0, 6);
        number_field(L, "row", static_cast<double>(p.row));
        number_field(L, "key", static_cast<double>(p.key));
        lua_pushlstring(L, p.internal_name.data(), p.internal_name.size()); lua_setfield(L, -2, "name");
        lua_pushboolean(L, p.is_blocked ? 1 : 0); lua_setfield(L, -2, "is_blocked");
        number_field(L, "texture_set_index", static_cast<double>(p.texture_set_index));
        number_field(L, "texture_set_count", static_cast<double>(p.texture_set_count));
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    lua_setfield(L, -2, "texture_palettes");
    return 1;
}
bool parse_u64_id_arg(lua_State* L, int idx, uint64_t& out) {
    out = 0;
    const int tp = lua_type(L, idx);
    if (tp == LUA_TNUMBER) {
        const double v = lua_tonumber(L, idx);
        if (!std::isfinite(v) || v < 1.0 || v > exact_integer || v != std::floor(v)) return false;
        out = static_cast<uint64_t>(v);
        return out != 0;
    }
    if (tp == LUA_TSTRING) {
        std::size_t len = 0;
        const char* p = lua_tolstring(L, idx, &len);
        if (!p || len == 0 || len > 20) return false;
        for (std::size_t i = 0; i < len; ++i) {
            if (p[i] < '0' || p[i] > '9') return false;
        }
        uint64_t parsed = 0;
        const auto [ptr, ec] = std::from_chars(p, p + len, parsed);
        if (ec != std::errc{} || ptr != p + len || parsed == 0) return false;
        out = parsed;
        return true;
    }
    return false;
}
int pets_observed(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "observed takes no arguments");
    auto& s = script(L);
    if (!s.owner.requirements.get_observed_pets)
        return failure(L, "pet observer unavailable");
    std::vector<ObservedPetEntry> list;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.get_observed_pets(s.owner.requirements.user, list, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed reading observed pets" : reason.c_str());
    lua_createtable(L, static_cast<int>(list.size()), 0);
    for (std::size_t i = 0; i < list.size(); ++i) {
        const auto& e = list[i];
        lua_createtable(L, 0, 3);
        char buf[32]{};
        std::snprintf(buf, sizeof buf, "%llu", static_cast<unsigned long long>(e.mercenary_no));
        lua_pushstring(L, buf); lua_setfield(L, -2, "mercenary_no");
        number_field(L, "actor_key", static_cast<double>(e.actor_key));
        lua_pushlstring(L, e.last_action.data(), e.last_action.size()); lua_setfield(L, -2, "action");
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    return 1;
}
int pets_action(lua_State* L, bool (*fn)(void*, uint64_t, std::string&), const char* unavail_msg) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    uint64_t merc_no = 0;
    if (!parse_u64_id_arg(L, 1, merc_no))
        return failure(L, "mercenary_no must be a non-zero integer or decimal string");
    if (!fn) return failure(L, unavail_msg);
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = fn(s.owner.requirements.user, merc_no, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? unavail_msg : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int pets_summon(lua_State* L) {
    return pets_action(L, script(L).owner.requirements.pet_summon, "pet summon action unavailable");
}
int pets_dismiss(lua_State* L) {
    return pets_action(L, script(L).owner.requirements.pet_dismiss, "pet dismiss action unavailable");
}
int appearance_set_decoration(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TNUMBER || lua_type(L, 2) != LUA_TNUMBER)
        return failure(L, "index and value must be integers from 0 through 255");
    const double idx = lua_tonumber(L, 1);
    const double val = lua_tonumber(L, 2);
    if (!std::isfinite(idx) || idx < 0.0 || idx > 255.0 || idx != std::floor(idx) ||
        !std::isfinite(val) || val < 0.0 || val > 255.0 || val != std::floor(val))
        return failure(L, "index and value must be integers from 0 through 255");
    uint8_t flag = 1;
    if (!lua_isnoneornil(L, 3)) {
        if (lua_type(L, 3) == LUA_TBOOLEAN) {
            flag = lua_toboolean(L, 3) ? 1 : 0;
        } else if (lua_type(L, 3) == LUA_TNUMBER) {
            const double fv = lua_tonumber(L, 3);
            if (!std::isfinite(fv) || fv < 0.0 || fv > 255.0 || fv != std::floor(fv))
                return failure(L, "flag must be a boolean or integer 0..255");
            flag = static_cast<uint8_t>(fv);
        } else {
            return failure(L, "flag must be a boolean or integer 0..255");
        }
    }
    if (!s.owner.requirements.appearance_set_decoration)
        return failure(L, "appearance set_decoration unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.appearance_set_decoration(
            s.owner.requirements.user, static_cast<uint32_t>(idx), static_cast<uint8_t>(val), flag, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed setting decoration" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int appearance_rebuild(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "rebuild takes no arguments");
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (!s.owner.requirements.appearance_rebuild)
        return failure(L, "appearance rebuild unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.appearance_rebuild(s.owner.requirements.user, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "appearance rebuild failed" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int skills_learn(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, "skill_key must be a non-zero unsigned 32-bit integer");
    const double sk = lua_tonumber(L, 1);
    if (!std::isfinite(sk) || sk < 1.0 || sk > 4294967295.0 || sk != std::floor(sk))
        return failure(L, "skill_key must be a non-zero unsigned 32-bit integer");
    int32_t level = 1;
    if (!lua_isnoneornil(L, 2)) {
        if (lua_type(L, 2) != LUA_TNUMBER) return failure(L, "level must be an integer 1..9999");
        const double lv = lua_tonumber(L, 2);
        if (!std::isfinite(lv) || lv < 1.0 || lv > 9999.0 || lv != std::floor(lv))
            return failure(L, "level must be an integer 1..9999");
        level = static_cast<int32_t>(lv);
    }
    uint8_t reason_code = 0;
    if (!lua_isnoneornil(L, 3)) {
        if (lua_type(L, 3) != LUA_TNUMBER) return failure(L, "reason must be an integer 0..255");
        const double rc = lua_tonumber(L, 3);
        if (!std::isfinite(rc) || rc < 0.0 || rc > 255.0 || rc != std::floor(rc))
            return failure(L, "reason must be an integer 0..255");
        reason_code = static_cast<uint8_t>(rc);
    }
    if (!s.owner.requirements.skill_learn)
        return failure(L, "skill learn action unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.skill_learn(s.owner.requirements.user, static_cast<uint32_t>(sk), level, reason_code, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "skill learn unavailable" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int skills_reset(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    uint8_t cat = 0;
    if (!lua_isnoneornil(L, 1)) {
        if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, "category must be an integer 0..255");
        const double cv = lua_tonumber(L, 1);
        if (!std::isfinite(cv) || cv < 0.0 || cv > 255.0 || cv != std::floor(cv))
            return failure(L, "category must be an integer 0..255");
        cat = static_cast<uint8_t>(cv);
    }
    if (!s.owner.requirements.skill_reset)
        return failure(L, "skill reset action unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.skill_reset(s.owner.requirements.user, cat, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "skill reset unavailable" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int interaction_auto_pickup(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "auto_pickup takes no arguments");
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (!s.owner.requirements.interaction_auto_pickup)
        return failure(L, "interaction auto_pickup unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.interaction_auto_pickup(s.owner.requirements.user, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "interaction auto_pickup unavailable" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int camera_unproject_ray(lua_State* L) {
    if (lua_type(L, 1) != LUA_TNUMBER || lua_type(L, 2) != LUA_TNUMBER)
        return failure(L, "sx and sy must be finite pixel coordinates");
    const double sx = lua_tonumber(L, 1);
    const double sy = lua_tonumber(L, 2);
    if (!std::isfinite(sx) || !std::isfinite(sy))
        return failure(L, "sx and sy must be finite pixel coordinates");
    auto& s = script(L);
    CameraProjection cam;
    std::string reason;
    if (!read_camera_projection(s, cam, reason))
        return failure(L, reason.c_str());
    const double ndc_x = (sx / cam.vw - 0.5) * 2.0;
    const double ndc_y = (0.5 - sy / cam.vh) * 2.0;
    double dx = cam.fwd_x + cam.right_x * (ndc_x * cam.tan_half_x) + cam.up_x * (ndc_y * cam.tan_half_y);
    double dy = cam.fwd_y + cam.right_y * (ndc_x * cam.tan_half_x) + cam.up_y * (ndc_y * cam.tan_half_y);
    double dz = cam.fwd_z + cam.right_z * (ndc_x * cam.tan_half_x) + cam.up_z * (ndc_y * cam.tan_half_y);
    const double len = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (!std::isfinite(len) || len <= 1e-6) return failure(L, "invalid camera basis");
    dx /= len; dy /= len; dz /= len;
    lua_createtable(L, 0, 6);
    number_field(L, "ox", cam.cam_x);
    number_field(L, "oy", cam.cam_y);
    number_field(L, "oz", cam.cam_z);
    number_field(L, "dx", dx);
    number_field(L, "dy", dy);
    number_field(L, "dz", dz);
    return 1;
}
int input_block_flags(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "block_flags takes no arguments");
    auto& s = script(L);
    if (!s.owner.requirements.read_input_block_flags)
        return failure(L, "input block observer unavailable");
    InputBlockFlags flags;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.read_input_block_flags(s.owner.requirements.user, flags, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "input block observer unavailable" : reason.c_str());
    lua_createtable(L, 0, 8);
    lua_pushboolean(L, flags.valid ? 1 : 0); lua_setfield(L, -2, "valid");
    number_field(L, "move_blocked", static_cast<double>(flags.move_blocked));
    number_field(L, "mode", static_cast<double>(flags.mode));
    number_field(L, "expected_mode", static_cast<double>(flags.expected_mode));
    lua_pushboolean(L, (flags.capture_keyboard || s.owner.last_input_kb) ? 1 : 0);
    lua_setfield(L, -2, "capture_keyboard");
    lua_pushboolean(L, (flags.capture_mouse || s.owner.last_input_mouse) ? 1 : 0);
    lua_setfield(L, -2, "capture_mouse");
    lua_pushboolean(L, (flags.capture_camera || s.owner.last_input_cam) ? 1 : 0);
    lua_setfield(L, -2, "capture_camera");
    const bool blocked = flags.valid && (flags.move_blocked != 0 || flags.mode != flags.expected_mode ||
        flags.capture_keyboard || flags.capture_mouse || flags.capture_camera);
    lua_pushboolean(L, blocked ? 1 : 0); lua_setfield(L, -2, "blocked");
    return 1;
}
int input_set_capture(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (!s.owner.requirements.set_input_capture)
        return failure(L, "input capture control unavailable");
    bool kb = false, mouse = false, cam = false;
    if (!lua_isnoneornil(L, 1)) {
        if (lua_type(L, 1) != LUA_TTABLE) return failure(L, "capture options must be nil or a table");
        auto read_flag = [&](const char* k, bool& out) -> bool {
            lua_getfield(L, 1, k);
            if (lua_isnil(L, -1)) { lua_pop(L, 1); return true; }
            if (lua_type(L, -1) != LUA_TBOOLEAN) { lua_pop(L, 1); return false; }
            out = lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);
            return true;
        };
        if (!read_flag("keyboard", kb) || !read_flag("mouse", mouse) || !read_flag("camera", cam))
            return failure(L, "keyboard, mouse, and camera must be booleans");
    }
    const bool prev_kb = s.capture_kb, prev_mouse = s.capture_mouse, prev_cam = s.capture_camera;
    s.capture_kb = kb;
    s.capture_mouse = mouse;
    s.capture_camera = cam;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = sync_input_capture(s.owner, reason);
    }
    if (!ok) {
        s.capture_kb = prev_kb; s.capture_mouse = prev_mouse; s.capture_camera = prev_cam;
        return failure(L, reason.empty() ? "failed applying input capture" : reason.c_str());
    }
    lua_pushboolean(L, 1);
    return 1;
}
int input_gamepad_camera(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "gamepad_camera takes no arguments");
    auto& s = script(L);
    if (!s.owner.requirements.get_gamepad_camera)
        return failure(L, "gamepad camera observer unavailable");
    GamepadCameraConfig cfg{};
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.get_gamepad_camera(s.owner.requirements.user, cfg);
    }
    if (!ok)
        return failure(L, "gamepad camera observer unavailable");
    lua_createtable(L, 0, 7);
    number_field(L, "sensitivity_x", cfg.sensitivity_x);
    number_field(L, "sensitivity_y", cfg.sensitivity_y);
    lua_pushboolean(L, cfg.has_inner_deadzone ? 1 : 0); lua_setfield(L, -2, "has_inner_deadzone");
    number_field(L, "inner_deadzone", cfg.inner_deadzone);
    number_field(L, "outer_deadzone", cfg.outer_deadzone);
    number_field(L, "curve", cfg.curve);
    lua_pushboolean(L, cfg.native_deadzone_available ? 1 : 0); lua_setfield(L, -2, "native_deadzone_available");
    return 1;
}
int input_reset_gamepad_camera(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_gettop(L) != 0) return failure(L, "reset_gamepad_camera takes no arguments");
    static constexpr const char* kPadKeys[] = {
        "gamepad_sensitivity_x", "gamepad_sensitivity_y",
        "gamepad_inner_deadzone", "gamepad_outer_deadzone", "gamepad_curve"
    };
    std::string ignored;
    for (const char* k : kPadKeys) (void)revert_gameplay_tweak(s, k, ignored);
    lua_pushboolean(L, 1);
    return 1;
}
int input_set_gamepad_camera(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_isnoneornil(L, 1)) return input_reset_gamepad_camera(L);
    if (lua_type(L, 1) != LUA_TTABLE) return failure(L, "options must be nil or a table");
    std::string err;
    lua_getfield(L, 1, "sensitivity");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return failure(L, "sensitivity must be a number"); }
        const double v = lua_tonumber(L, -1);
        lua_pop(L, 1);
        if (!std::isfinite(v) || v < 0.1 || v > 5.0) return failure(L, "sensitivity must be from 0.1 through 5.0");
        if (!apply_gameplay_tweak_num(s, "gamepad_sensitivity_x", v, err) ||
            !apply_gameplay_tweak_num(s, "gamepad_sensitivity_y", v, err))
            return failure(L, err.empty() ? "gamepad camera control unavailable" : err.c_str());
    } else {
        lua_pop(L, 1);
    }
    auto opt_num = [&](const char* field, const char* gp_key, double lo, double hi) -> const char* {
        lua_getfield(L, 1, field);
        if (lua_isnil(L, -1)) { lua_pop(L, 1); return nullptr; }
        if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return "gamepad option must be a number"; }
        const double v = lua_tonumber(L, -1);
        lua_pop(L, 1);
        if (!std::isfinite(v) || v < lo || v > hi) return "gamepad option out of range";
        std::string e;
        if (!apply_gameplay_tweak_num(s, gp_key, v, e)) { err = std::move(e); return err.empty() ? "gamepad camera control unavailable" : err.c_str(); }
        return nullptr;
    };
    if (const char* e = opt_num("sensitivity_x", "gamepad_sensitivity_x", 0.1, 5.0)) return failure(L, e);
    if (const char* e = opt_num("sensitivity_y", "gamepad_sensitivity_y", 0.1, 5.0)) return failure(L, e);
    lua_getfield(L, 1, "inner_deadzone");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) == LUA_TBOOLEAN && lua_toboolean(L, -1) == 0) {
            lua_pop(L, 1);
            (void)apply_gameplay_tweak_optional_num(s, "gamepad_inner_deadzone", false, 0.15, err);
        } else if (lua_type(L, -1) == LUA_TNUMBER) {
            const double v = lua_tonumber(L, -1);
            lua_pop(L, 1);
            if (!std::isfinite(v) || v < 0.0 || v > 0.6) return failure(L, "inner_deadzone must be from 0.0 through 0.6");
            if (!apply_gameplay_tweak_num(s, "gamepad_inner_deadzone", v, err))
                return failure(L, err.empty() ? "gamepad deadzone control unavailable" : err.c_str());
        } else {
            lua_pop(L, 1);
            return failure(L, "inner_deadzone must be a number or false");
        }
    } else {
        lua_pop(L, 1);
    }
    if (const char* e = opt_num("outer_deadzone", "gamepad_outer_deadzone", 0.0, 0.5)) return failure(L, e);
    if (const char* e = opt_num("curve", "gamepad_curve", 0.25, 4.0)) return failure(L, e);
    lua_pushboolean(L, 1);
    return 1;
}
int blood_settings(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "settings takes no arguments");
    auto& s = script(L);
    BloodSettingsConfig cfg{};
    bool ok = true;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        if (s.owner.requirements.get_blood_settings) {
            ok = s.owner.requirements.get_blood_settings(s.owner.requirements.user, cfg);
        } else {
            if (s.owner.requirements.get_blood_decal_lifetime_scale)
                cfg.decal_lifetime_scale = s.owner.requirements.get_blood_decal_lifetime_scale(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_decal_fade_scale)
                cfg.decal_fade_scale = s.owner.requirements.get_blood_decal_fade_scale(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_splatter_scale)
                cfg.splatter_scale = s.owner.requirements.get_blood_splatter_scale(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_splatter_lifetime_scale)
                cfg.splatter_lifetime_scale = s.owner.requirements.get_blood_splatter_lifetime_scale(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_pool_scale)
                cfg.pool_scale = s.owner.requirements.get_blood_pool_scale(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_pool_lifetime_scale)
                cfg.pool_lifetime_scale = s.owner.requirements.get_blood_pool_lifetime_scale(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_max_body_decals)
                cfg.max_body_decals = s.owner.requirements.get_blood_max_body_decals(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_player_only)
                cfg.player_only = s.owner.requirements.get_blood_player_only(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_npc_only)
                cfg.npc_only = s.owner.requirements.get_blood_npc_only(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_droplet_count_scale)
                cfg.droplet_count_scale = s.owner.requirements.get_blood_droplet_count_scale(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_spray_velocity_scale)
                cfg.spray_velocity_scale = s.owner.requirements.get_blood_spray_velocity_scale(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_gravity_scale)
                cfg.gravity_scale = s.owner.requirements.get_blood_gravity_scale(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_sim_speed_scale)
                cfg.sim_speed_scale = s.owner.requirements.get_blood_sim_speed_scale(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_opacity_scale)
                cfg.opacity_scale = s.owner.requirements.get_blood_opacity_scale(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_decal_all_surfaces)
                cfg.decal_all_surfaces = s.owner.requirements.get_blood_decal_all_surfaces(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_wetness_duration_scale)
                cfg.wetness_duration_scale = s.owner.requirements.get_blood_wetness_duration_scale(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_crisp_decals)
                cfg.crisp_blood_decals = s.owner.requirements.get_blood_crisp_decals(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_tint_r)
                cfg.blood_tint_r = s.owner.requirements.get_blood_tint_r(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_tint_g)
                cfg.blood_tint_g = s.owner.requirements.get_blood_tint_g(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_tint_b)
                cfg.blood_tint_b = s.owner.requirements.get_blood_tint_b(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_body_wet_gloss)
                cfg.body_wet_gloss = s.owner.requirements.get_blood_body_wet_gloss(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_body_stain_opacity)
                cfg.body_stain_opacity = s.owner.requirements.get_blood_body_stain_opacity(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_body_slope_sharpness)
                cfg.body_slope_sharpness = s.owner.requirements.get_blood_body_slope_sharpness(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_body_scale)
                cfg.body_blood_scale = s.owner.requirements.get_blood_body_scale(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_unlimited_pools)
                cfg.unlimited_blood_pools = s.owner.requirements.get_blood_unlimited_pools(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_multi_hit_count)
                cfg.multi_hit_blood_count = s.owner.requirements.get_blood_multi_hit_count(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_weapon_lifetime_scale)
                cfg.weapon_blood_lifetime_scale = s.owner.requirements.get_blood_weapon_lifetime_scale(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_weapon_opacity_scale)
                cfg.weapon_blood_opacity_scale = s.owner.requirements.get_blood_weapon_opacity_scale(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_player_attacker_spatter)
                cfg.player_attacker_spatter = s.owner.requirements.get_blood_player_attacker_spatter(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_player_spatter_intensity)
                cfg.player_spatter_intensity = s.owner.requirements.get_blood_player_spatter_intensity(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_player_duration_sec)
                cfg.player_blood_duration_sec = s.owner.requirements.get_blood_player_duration_sec(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_spawn_hit_pools)
                cfg.spawn_hit_blood_pools = s.owner.requirements.get_blood_spawn_hit_pools(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_corpse_bleed_pools)
                cfg.corpse_bleed_pools = s.owner.requirements.get_blood_corpse_bleed_pools(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_arterial_spray_bursts)
                cfg.arterial_spray_bursts = s.owner.requirements.get_blood_arterial_spray_bursts(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_footprints)
                cfg.bloody_footprints = s.owner.requirements.get_blood_footprints(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_max_spawned_pools)
                cfg.max_spawned_blood_pools = s.owner.requirements.get_blood_max_spawned_pools(s.owner.requirements.user);
            if (s.owner.requirements.get_blood_spawned_scale)
                cfg.spawned_blood_scale = s.owner.requirements.get_blood_spawned_scale(s.owner.requirements.user);
        }
    }
    if (!ok) return failure(L, "blood observer unavailable");
    lua_createtable(L, 0, 51);
    number_field(L, "decal_lifetime_scale", cfg.decal_lifetime_scale);
    number_field(L, "decal_fade_scale", cfg.decal_fade_scale);
    number_field(L, "splatter_scale", cfg.splatter_scale);
    number_field(L, "splatter_lifetime_scale", cfg.splatter_lifetime_scale);
    number_field(L, "pool_scale", cfg.pool_scale);
    number_field(L, "pool_lifetime_scale", cfg.pool_lifetime_scale);
    number_field(L, "max_body_decals", static_cast<double>(cfg.max_body_decals));
    number_field(L, "droplet_count_scale", cfg.droplet_count_scale);
    number_field(L, "spray_velocity_scale", cfg.spray_velocity_scale);
    number_field(L, "gravity_scale", cfg.gravity_scale);
    number_field(L, "sim_speed_scale", cfg.sim_speed_scale);
    number_field(L, "opacity_scale", cfg.opacity_scale);
    lua_pushboolean(L, cfg.decal_all_surfaces ? 1 : 0); lua_setfield(L, -2, "decal_all_surfaces");
    number_field(L, "wetness_duration_scale", cfg.wetness_duration_scale);
    lua_pushboolean(L, cfg.crisp_blood_decals ? 1 : 0); lua_setfield(L, -2, "crisp_blood_decals");
    number_field(L, "blood_tint_r", cfg.blood_tint_r);
    number_field(L, "blood_tint_g", cfg.blood_tint_g);
    number_field(L, "blood_tint_b", cfg.blood_tint_b);
    number_field(L, "body_wet_gloss", cfg.body_wet_gloss);
    number_field(L, "body_stain_opacity", cfg.body_stain_opacity);
    number_field(L, "body_slope_sharpness", cfg.body_slope_sharpness);
    number_field(L, "body_blood_scale", cfg.body_blood_scale);
    lua_pushboolean(L, cfg.unlimited_blood_pools ? 1 : 0); lua_setfield(L, -2, "unlimited_blood_pools");
    number_field(L, "multi_hit_blood_count", static_cast<double>(cfg.multi_hit_blood_count));
    number_field(L, "weapon_blood_lifetime_scale", cfg.weapon_blood_lifetime_scale);
    number_field(L, "weapon_blood_opacity_scale", cfg.weapon_blood_opacity_scale);
    lua_pushboolean(L, cfg.player_attacker_spatter ? 1 : 0); lua_setfield(L, -2, "player_attacker_spatter");
    number_field(L, "player_spatter_intensity", cfg.player_spatter_intensity);
    number_field(L, "player_blood_duration_sec", cfg.player_blood_duration_sec);
    lua_pushboolean(L, cfg.spawn_hit_blood_pools ? 1 : 0); lua_setfield(L, -2, "spawn_hit_blood_pools");
    lua_pushboolean(L, cfg.corpse_bleed_pools ? 1 : 0); lua_setfield(L, -2, "corpse_bleed_pools");
    lua_pushboolean(L, cfg.arterial_spray_bursts ? 1 : 0); lua_setfield(L, -2, "arterial_spray_bursts");
    lua_pushboolean(L, cfg.bloody_footprints ? 1 : 0); lua_setfield(L, -2, "bloody_footprints");
    number_field(L, "max_spawned_blood_pools", static_cast<double>(cfg.max_spawned_blood_pools));
    number_field(L, "spawned_blood_scale", cfg.spawned_blood_scale);
    lua_pushboolean(L, cfg.player_only ? 1 : 0); lua_setfield(L, -2, "player_only");
    lua_pushboolean(L, cfg.npc_only ? 1 : 0); lua_setfield(L, -2, "npc_only");
    lua_pushboolean(L, cfg.wash_off_enabled ? 1 : 0); lua_setfield(L, -2, "wash_off_enabled");
    lua_pushboolean(L, cfg.wash_off_available ? 1 : 0); lua_setfield(L, -2, "wash_off_available");
    number_field(L, "active_decals_observed", static_cast<double>(cfg.active_decals_observed));
    number_field(L, "body_decals_created", static_cast<double>(cfg.body_decals_created));
    number_field(L, "blood_effects_matched", static_cast<double>(cfg.blood_effects_matched));
    number_field(L, "ground_decals_matched", static_cast<double>(cfg.ground_decals_matched));
    number_field(L, "decal_emitters_extended", static_cast<double>(cfg.decal_emitters_extended));
    number_field(L, "body_blood_instances_tuned", static_cast<double>(cfg.body_blood_instances_tuned));
    number_field(L, "spawned_blood_active", static_cast<double>(cfg.spawned_blood_active));
    number_field(L, "spawned_blood_total", static_cast<double>(cfg.spawned_blood_total));
    number_field(L, "player_spatters_applied", static_cast<double>(cfg.player_spatters_applied));
    number_field(L, "pool_evictions_blocked", static_cast<double>(cfg.pool_evictions_blocked));
    number_field(L, "popin_refreshes", static_cast<double>(cfg.popin_refreshes));
    number_field(L, "footprints_spawned", static_cast<double>(cfg.footprints_spawned));
    return 1;
}
int blood_status(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "status takes no arguments");
    auto& s = script(L);
    BloodSettingsConfig cfg{};
    bool ok = true;
    if (s.owner.requirements.get_blood_settings) {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.get_blood_settings(s.owner.requirements.user, cfg);
    }
    if (!ok) return failure(L, "blood observer unavailable");
    lua_createtable(L, 0, 13);
    lua_pushboolean(L, cfg.hooks_ready ? 1 : 0); lua_setfield(L, -2, "hooks_ready");
    number_field(L, "active_decals_observed", static_cast<double>(cfg.active_decals_observed));
    number_field(L, "body_decals_created", static_cast<double>(cfg.body_decals_created));
    number_field(L, "blood_effects_matched", static_cast<double>(cfg.blood_effects_matched));
    number_field(L, "ground_decals_matched", static_cast<double>(cfg.ground_decals_matched));
    number_field(L, "decal_emitters_extended", static_cast<double>(cfg.decal_emitters_extended));
    number_field(L, "body_blood_instances_tuned", static_cast<double>(cfg.body_blood_instances_tuned));
    number_field(L, "spawned_blood_active", static_cast<double>(cfg.spawned_blood_active));
    number_field(L, "spawned_blood_total", static_cast<double>(cfg.spawned_blood_total));
    number_field(L, "player_spatters_applied", static_cast<double>(cfg.player_spatters_applied));
    number_field(L, "pool_evictions_blocked", static_cast<double>(cfg.pool_evictions_blocked));
    number_field(L, "popin_refreshes", static_cast<double>(cfg.popin_refreshes));
    number_field(L, "footprints_spawned", static_cast<double>(cfg.footprints_spawned));
    return 1;
}
int blood_decal_lifetime_scale(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "decal_lifetime_scale takes no arguments");
    return push_float_getter(L, "decal_lifetime_scale", script(L).owner.requirements.get_blood_decal_lifetime_scale, 1.0f);
}
int blood_splatter_scale(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "splatter_scale takes no arguments");
    return push_float_getter(L, "splatter_scale", script(L).owner.requirements.get_blood_splatter_scale, 1.0f);
}
int blood_set_decal_lifetime_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "blood_decal_lifetime_scale", 0.05, 100.0, false,
                                    "scale must be a finite number from 0.05 through 100.0");
}
int blood_set_decal_fade_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "blood_decal_fade_scale", 0.05, 20.0, false,
                                    "scale must be a finite number from 0.05 through 20.0");
}
int blood_set_splatter_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "blood_splatter_scale", 0.05, 10.0, false,
                                    "scale must be a finite number from 0.05 through 10.0");
}
int blood_set_splatter_lifetime_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "blood_splatter_lifetime_scale", 0.05, 100.0, false,
                                    "scale must be a finite number from 0.05 through 100.0");
}
int blood_set_pool_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "blood_pool_scale", 0.05, 10.0, false,
                                    "scale must be a finite number from 0.05 through 10.0");
}
int blood_set_pool_lifetime_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "blood_pool_lifetime_scale", 0.1, 30.0, false,
                                    "scale must be a finite number from 0.1 through 30.0");
}
int blood_set_max_body_decals(lua_State* L) {
    return apply_tracked_num_setter(L, "blood_max_body_decals", 6.0, 32.0, true,
                                    "count must be an integer from 6 through 32");
}
int blood_get_droplet_count_scale(lua_State* L) {
    return push_float_getter(L, "get_droplet_count_scale", script(L).owner.requirements.get_blood_droplet_count_scale, 1.0f);
}
int blood_set_droplet_count_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "blood_droplet_count_scale", 0.05, 20.0, false,
                                    "scale must be a finite number from 0.05 through 20.0");
}
int blood_get_spray_velocity_scale(lua_State* L) {
    return push_float_getter(L, "get_spray_velocity_scale", script(L).owner.requirements.get_blood_spray_velocity_scale, 1.0f);
}
int blood_set_spray_velocity_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "blood_spray_velocity_scale", 0.0, 20.0, false,
                                    "scale must be a finite number from 0.0 through 20.0");
}
int blood_get_gravity_scale(lua_State* L) {
    return push_float_getter(L, "get_gravity_scale", script(L).owner.requirements.get_blood_gravity_scale, 1.0f);
}
int blood_set_gravity_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "blood_gravity_scale", -5.0, 10.0, false,
                                    "scale must be a finite number from -5.0 through 10.0");
}
int blood_get_sim_speed_scale(lua_State* L) {
    return push_float_getter(L, "get_sim_speed_scale", script(L).owner.requirements.get_blood_sim_speed_scale, 1.0f);
}
int blood_set_sim_speed_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "blood_sim_speed_scale", 0.05, 10.0, false,
                                    "scale must be a finite number from 0.05 through 10.0");
}
int blood_get_opacity_scale(lua_State* L) {
    return push_float_getter(L, "get_opacity_scale", script(L).owner.requirements.get_blood_opacity_scale, 1.0f);
}
int blood_set_opacity_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "blood_opacity_scale", 0.0, 10.0, false,
                                    "scale must be a finite number from 0.0 through 10.0");
}
int blood_get_decal_all_surfaces(lua_State* L) {
    return push_bool_getter(L, "get_decal_all_surfaces", script(L).owner.requirements.get_blood_decal_all_surfaces, false);
}
int blood_set_decal_all_surfaces(lua_State* L) {
    return apply_tracked_bool_setter(L, "blood_decal_all_surfaces");
}
int blood_get_wetness_duration_scale(lua_State* L) {
    return push_float_getter(L, "get_wetness_duration_scale", script(L).owner.requirements.get_blood_wetness_duration_scale, 1.0f);
}
int blood_set_wetness_duration_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "blood_wetness_duration_scale", 0.05, 100.0, false,
                                    "scale must be a finite number from 0.05 through 100.0");
}
int apply_tracked_sentinel_num_setter(lua_State* L, const char* gp_key, double lo, double hi, const char* msg);
int blood_get_crisp_blood_decals(lua_State* L) {
    return push_bool_getter(L, "get_crisp_blood_decals", script(L).owner.requirements.get_blood_crisp_decals, false);
}
int blood_set_crisp_blood_decals(lua_State* L) {
    return apply_tracked_bool_setter(L, "blood_crisp_decals");
}
int blood_get_tint_r(lua_State* L) {
    return push_float_getter(L, "get_blood_tint_r", script(L).owner.requirements.get_blood_tint_r, -1.0f);
}
int blood_set_tint_r(lua_State* L) {
    return apply_tracked_sentinel_num_setter(L, "blood_tint_r", 0.05, 2.0,
                                             "blood_tint_r must be -1.0 (vanilla) or a finite number from 0.05 through 2.0");
}
int blood_get_tint_g(lua_State* L) {
    return push_float_getter(L, "get_blood_tint_g", script(L).owner.requirements.get_blood_tint_g, -1.0f);
}
int blood_set_tint_g(lua_State* L) {
    return apply_tracked_sentinel_num_setter(L, "blood_tint_g", 0.05, 2.0,
                                             "blood_tint_g must be -1.0 (vanilla) or a finite number from 0.05 through 2.0");
}
int blood_get_tint_b(lua_State* L) {
    return push_float_getter(L, "get_blood_tint_b", script(L).owner.requirements.get_blood_tint_b, -1.0f);
}
int blood_set_tint_b(lua_State* L) {
    return apply_tracked_sentinel_num_setter(L, "blood_tint_b", 0.05, 2.0,
                                             "blood_tint_b must be -1.0 (vanilla) or a finite number from 0.05 through 2.0");
}
int blood_get_body_wet_gloss(lua_State* L) {
    return push_float_getter(L, "get_body_wet_gloss", script(L).owner.requirements.get_blood_body_wet_gloss, -1.0f);
}
int blood_set_body_wet_gloss(lua_State* L) {
    return apply_tracked_sentinel_num_setter(L, "blood_body_wet_gloss", 0.0, 1.0,
                                             "body_wet_gloss must be -1.0 (vanilla) or a finite number from 0.0 through 1.0");
}
int blood_get_body_stain_opacity(lua_State* L) {
    return push_float_getter(L, "get_body_stain_opacity", script(L).owner.requirements.get_blood_body_stain_opacity, -1.0f);
}
int blood_set_body_stain_opacity(lua_State* L) {
    return apply_tracked_sentinel_num_setter(L, "blood_body_stain_opacity", 0.2, 2.5,
                                             "body_stain_opacity must be -1.0 (vanilla) or a finite number from 0.2 through 2.5");
}
int blood_get_body_slope_sharpness(lua_State* L) {
    return push_float_getter(L, "get_body_slope_sharpness", script(L).owner.requirements.get_blood_body_slope_sharpness, -1.0f);
}
int blood_set_body_slope_sharpness(lua_State* L) {
    return apply_tracked_sentinel_num_setter(L, "blood_body_slope_sharpness", 0.0, 1.0,
                                             "body_slope_sharpness must be -1.0 (vanilla) or a finite number from 0.0 through 1.0");
}
int blood_get_body_blood_scale(lua_State* L) {
    return push_float_getter(L, "get_body_blood_scale", script(L).owner.requirements.get_blood_body_scale, 1.0f);
}
int blood_set_body_blood_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "blood_body_scale", 0.25, 3.0, false,
                                    "body_blood_scale must be a finite number from 0.25 through 3.0");
}
int blood_get_unlimited_blood_pools(lua_State* L) {
    return push_bool_getter(L, "get_unlimited_blood_pools", script(L).owner.requirements.get_blood_unlimited_pools, false);
}
int blood_set_unlimited_blood_pools(lua_State* L) {
    return apply_tracked_bool_setter(L, "blood_unlimited_pools");
}
int blood_get_multi_hit_blood_count(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "get_multi_hit_blood_count takes no arguments");
    auto& req = script(L).owner.requirements;
    const int32_t v = req.get_blood_multi_hit_count ? req.get_blood_multi_hit_count(req.user) : 3;
    lua_pushnumber(L, static_cast<double>(v));
    return 1;
}
int blood_set_multi_hit_blood_count(lua_State* L) {
    return apply_tracked_num_setter(L, "blood_multi_hit_count", 1.0, 5.0, true,
                                    "multi_hit_blood_count must be an integer from 1 through 5");
}
int blood_get_weapon_blood_lifetime_scale(lua_State* L) {
    return push_float_getter(L, "get_weapon_blood_lifetime_scale", script(L).owner.requirements.get_blood_weapon_lifetime_scale, 1.0f);
}
int blood_set_weapon_blood_lifetime_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "blood_weapon_lifetime_scale", 0.5, 10.0, false,
                                    "weapon_blood_lifetime_scale must be a finite number from 0.5 through 10.0");
}
int blood_get_weapon_blood_opacity_scale(lua_State* L) {
    return push_float_getter(L, "get_weapon_blood_opacity_scale", script(L).owner.requirements.get_blood_weapon_opacity_scale, 1.0f);
}
int blood_set_weapon_blood_opacity_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "blood_weapon_opacity_scale", 0.5, 3.0, false,
                                    "weapon_blood_opacity_scale must be a finite number from 0.5 through 3.0");
}
int blood_get_player_attacker_spatter(lua_State* L) {
    return push_bool_getter(L, "get_player_attacker_spatter", script(L).owner.requirements.get_blood_player_attacker_spatter, false);
}
int blood_set_player_attacker_spatter(lua_State* L) {
    return apply_tracked_bool_setter(L, "blood_player_attacker_spatter");
}
int blood_get_player_spatter_intensity(lua_State* L) {
    return push_float_getter(L, "get_player_spatter_intensity", script(L).owner.requirements.get_blood_player_spatter_intensity, 1.0f);
}
int blood_set_player_spatter_intensity(lua_State* L) {
    return apply_tracked_num_setter(L, "blood_player_spatter_intensity", 0.2, 3.0, false,
                                    "player_spatter_intensity must be a finite number from 0.2 through 3.0");
}
int blood_get_player_blood_duration_sec(lua_State* L) {
    return push_float_getter(L, "get_player_blood_duration_sec", script(L).owner.requirements.get_blood_player_duration_sec, 90.0f);
}
int blood_set_player_blood_duration_sec(lua_State* L) {
    return apply_tracked_num_setter(L, "blood_player_duration_sec", 15.0, 300.0, false,
                                    "player_blood_duration_sec must be a finite number from 15.0 through 300.0");
}
int blood_get_spawn_hit_blood_pools(lua_State* L) {
    return push_bool_getter(L, "get_spawn_hit_blood_pools", script(L).owner.requirements.get_blood_spawn_hit_pools, false);
}
int blood_set_spawn_hit_blood_pools(lua_State* L) {
    return apply_tracked_bool_setter(L, "blood_spawn_hit_pools");
}
int blood_get_corpse_bleed_pools(lua_State* L) {
    return push_bool_getter(L, "get_corpse_bleed_pools", script(L).owner.requirements.get_blood_corpse_bleed_pools, false);
}
int blood_set_corpse_bleed_pools(lua_State* L) {
    return apply_tracked_bool_setter(L, "blood_corpse_bleed_pools");
}
int blood_get_arterial_spray_bursts(lua_State* L) {
    return push_bool_getter(L, "get_arterial_spray_bursts", script(L).owner.requirements.get_blood_arterial_spray_bursts, false);
}
int blood_set_arterial_spray_bursts(lua_State* L) {
    return apply_tracked_bool_setter(L, "blood_arterial_spray_bursts");
}
int blood_get_bloody_footprints(lua_State* L) {
    return push_bool_getter(L, "get_bloody_footprints", script(L).owner.requirements.get_blood_footprints, false);
}
int blood_set_bloody_footprints(lua_State* L) {
    return apply_tracked_bool_setter(L, "blood_footprints");
}
int blood_get_max_spawned_blood_pools(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "get_max_spawned_blood_pools takes no arguments");
    auto& req = script(L).owner.requirements;
    const int32_t v = req.get_blood_max_spawned_pools ? req.get_blood_max_spawned_pools(req.user) : 128;
    lua_pushnumber(L, static_cast<double>(v));
    return 1;
}
int blood_set_max_spawned_blood_pools(lua_State* L) {
    return apply_tracked_num_setter(L, "blood_max_spawned_pools", 32.0, 256.0, true,
                                    "max_spawned_blood_pools must be an integer from 32 through 256");
}
int blood_get_spawned_blood_scale(lua_State* L) {
    return push_float_getter(L, "get_spawned_blood_scale", script(L).owner.requirements.get_blood_spawned_scale, 1.0f);
}
int blood_set_spawned_blood_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "blood_spawned_scale", 0.15, 2.5, false,
                                    "spawned_blood_scale must be a finite number from 0.15 through 2.5");
}
int blood_clear_spawned_blood(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_gettop(L) != 0) return failure(L, "clear_spawned_blood takes no arguments");
    if (!s.owner.requirements.clear_spawned_blood) return failure(L, "clear_spawned_blood unavailable");
    std::string err;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.clear_spawned_blood(s.owner.requirements.user, err);
    }
    if (!ok)
        return failure(L, err.empty() ? "clear_spawned_blood failed" : err.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int blood_clean_player_blood(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_gettop(L) != 0) return failure(L, "clean_player_blood takes no arguments");
    if (!s.owner.requirements.clean_player_blood) return failure(L, "clean_player_blood unavailable");
    std::string err;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.clean_player_blood(s.owner.requirements.user, err);
    }
    if (!ok)
        return failure(L, err.empty() ? "clean_player_blood failed" : err.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int blood_reset(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_gettop(L) != 0) return failure(L, "reset takes no arguments");
    static constexpr const char* kBloodKeys[] = {
        "blood_decal_lifetime_scale", "blood_decal_fade_scale",
        "blood_splatter_scale", "blood_splatter_lifetime_scale",
        "blood_pool_scale", "blood_pool_lifetime_scale", "blood_max_body_decals",
        "blood_droplet_count_scale", "blood_spray_velocity_scale",
        "blood_gravity_scale", "blood_sim_speed_scale",
        "blood_opacity_scale", "blood_decal_all_surfaces",
        "blood_wetness_duration_scale",
        "blood_crisp_decals", "blood_tint_r", "blood_tint_g", "blood_tint_b",
        "blood_body_wet_gloss", "blood_body_stain_opacity",
        "blood_body_slope_sharpness", "blood_body_scale",
        "blood_unlimited_pools", "blood_multi_hit_count",
        "blood_weapon_lifetime_scale", "blood_weapon_opacity_scale",
        "blood_player_attacker_spatter", "blood_player_spatter_intensity",
        "blood_player_duration_sec", "blood_spawn_hit_pools",
        "blood_corpse_bleed_pools", "blood_arterial_spray_bursts",
        "blood_footprints", "blood_max_spawned_pools", "blood_spawned_scale",
        "blood_player_only", "blood_npc_only"
    };
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        std::string ignored;
        for (const char* k : kBloodKeys) (void)revert_gameplay_tweak(s, k, ignored);
        if (s.owner.requirements.clear_spawned_blood)
            (void)s.owner.requirements.clear_spawned_blood(s.owner.requirements.user, ignored);
        if (s.owner.requirements.clean_player_blood)
            (void)s.owner.requirements.clean_player_blood(s.owner.requirements.user, ignored);
    }
    lua_pushboolean(L, 1);
    return 1;
}
int blood_set_settings(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_isnoneornil(L, 1)) return blood_reset(L);
    if (lua_type(L, 1) != LUA_TTABLE) return failure(L, "options must be nil or a table");
    std::string err;
    lua_getfield(L, 1, "wash_off_enabled");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TBOOLEAN) { lua_pop(L, 1); return failure(L, "wash_off_enabled must be a boolean"); }
        const bool wo = lua_toboolean(L, -1) != 0;
        lua_pop(L, 1);
        if (wo) {
            if (s.owner.requirements.set_blood_wash_off) {
                (void)s.owner.requirements.set_blood_wash_off(s.owner.requirements.user, true, err);
            }
            return failure(L, err.empty() ? "swim wash-off actor water state is unavailable on this build" : err.c_str());
        }
    } else {
        lua_pop(L, 1);
    }
    struct ParsedTweak {
        const char* key;
        bool is_bool;
        bool bval;
        double dval;
    };
    std::vector<ParsedTweak> ops;
    ops.reserve(40);
    auto parse_num = [&](const char* field, const char* gp_key, double lo, double hi, bool int_only = false) -> const char* {
        lua_getfield(L, 1, field);
        if (lua_isnil(L, -1)) { lua_pop(L, 1); return nullptr; }
        if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return "blood option must be a number"; }
        const double v = lua_tonumber(L, -1);
        lua_pop(L, 1);
        if (!std::isfinite(v) || (int_only && v != std::floor(v)) || v < lo || v > hi) return "blood option out of range";
        ops.push_back({gp_key, false, false, v});
        return nullptr;
    };
    auto parse_bool = [&](const char* field, const char* gp_key) -> const char* {
        lua_getfield(L, 1, field);
        if (lua_isnil(L, -1)) { lua_pop(L, 1); return nullptr; }
        if (lua_type(L, -1) != LUA_TBOOLEAN) { lua_pop(L, 1); return "blood flag must be a boolean"; }
        const bool b = lua_toboolean(L, -1) != 0;
        lua_pop(L, 1);
        ops.push_back({gp_key, true, b, 0.0});
        return nullptr;
    };
    auto parse_sentinel_num = [&](const char* field, const char* gp_key, double lo, double hi, const char* range_msg) -> const char* {
        lua_getfield(L, 1, field);
        if (lua_isnil(L, -1)) { lua_pop(L, 1); return nullptr; }
        if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return "blood option must be a number"; }
        const double v = lua_tonumber(L, -1);
        lua_pop(L, 1);
        if (!std::isfinite(v) || (std::fabs(v + 1.0) > 1e-4 && (v < lo || v > hi)))
            return range_msg;
        const double norm = (std::fabs(v + 1.0) <= 1e-4) ? -1.0 : v;
        ops.push_back({gp_key, false, false, norm});
        return nullptr;
    };
    if (const char* e = parse_num("decal_lifetime_scale", "blood_decal_lifetime_scale", 0.05, 100.0)) return failure(L, e);
    if (const char* e = parse_num("decal_fade_scale", "blood_decal_fade_scale", 0.05, 20.0)) return failure(L, e);
    if (const char* e = parse_num("splatter_scale", "blood_splatter_scale", 0.05, 10.0)) return failure(L, e);
    if (const char* e = parse_num("splatter_lifetime_scale", "blood_splatter_lifetime_scale", 0.05, 100.0)) return failure(L, e);
    if (const char* e = parse_num("pool_scale", "blood_pool_scale", 0.05, 10.0)) return failure(L, e);
    if (const char* e = parse_num("pool_lifetime", "blood_pool_lifetime_scale", 0.1, 30.0)) return failure(L, e);
    if (const char* e = parse_num("pool_lifetime_scale", "blood_pool_lifetime_scale", 0.1, 30.0)) return failure(L, e);
    if (const char* e = parse_num("max_body_decals", "blood_max_body_decals", 6.0, 32.0, true)) return failure(L, e);
    if (const char* e = parse_num("droplet_count_scale", "blood_droplet_count_scale", 0.05, 20.0)) return failure(L, e);
    if (const char* e = parse_num("spray_velocity_scale", "blood_spray_velocity_scale", 0.0, 20.0)) return failure(L, e);
    if (const char* e = parse_num("gravity_scale", "blood_gravity_scale", -5.0, 10.0)) return failure(L, e);
    if (const char* e = parse_num("sim_speed_scale", "blood_sim_speed_scale", 0.05, 10.0)) return failure(L, e);
    if (const char* e = parse_num("opacity_scale", "blood_opacity_scale", 0.0, 10.0)) return failure(L, e);
    if (const char* e = parse_bool("decal_all_surfaces", "blood_decal_all_surfaces")) return failure(L, e);
    if (const char* e = parse_num("wetness_duration_scale", "blood_wetness_duration_scale", 0.05, 100.0)) return failure(L, e);
    if (const char* e = parse_bool("crisp_blood_decals", "blood_crisp_decals")) return failure(L, e);
    if (const char* e = parse_sentinel_num("blood_tint_r", "blood_tint_r", 0.05, 2.0,
                                           "blood_tint_r must be -1.0 (vanilla) or a finite number from 0.05 through 2.0"))
        return failure(L, e);
    if (const char* e = parse_sentinel_num("blood_tint_g", "blood_tint_g", 0.05, 2.0,
                                           "blood_tint_g must be -1.0 (vanilla) or a finite number from 0.05 through 2.0"))
        return failure(L, e);
    if (const char* e = parse_sentinel_num("blood_tint_b", "blood_tint_b", 0.05, 2.0,
                                           "blood_tint_b must be -1.0 (vanilla) or a finite number from 0.05 through 2.0"))
        return failure(L, e);
    if (const char* e = parse_sentinel_num("body_wet_gloss", "blood_body_wet_gloss", 0.0, 1.0,
                                           "body_wet_gloss must be -1.0 (vanilla) or a finite number from 0.0 through 1.0"))
        return failure(L, e);
    if (const char* e = parse_sentinel_num("body_stain_opacity", "blood_body_stain_opacity", 0.2, 2.5,
                                           "body_stain_opacity must be -1.0 (vanilla) or a finite number from 0.2 through 2.5"))
        return failure(L, e);
    if (const char* e = parse_sentinel_num("body_slope_sharpness", "blood_body_slope_sharpness", 0.0, 1.0,
                                           "body_slope_sharpness must be -1.0 (vanilla) or a finite number from 0.0 through 1.0"))
        return failure(L, e);
    if (const char* e = parse_num("body_blood_scale", "blood_body_scale", 0.25, 3.0)) return failure(L, e);
    if (const char* e = parse_bool("unlimited_blood_pools", "blood_unlimited_pools")) return failure(L, e);
    if (const char* e = parse_num("multi_hit_blood_count", "blood_multi_hit_count", 1.0, 5.0, true)) return failure(L, e);
    if (const char* e = parse_num("weapon_blood_lifetime_scale", "blood_weapon_lifetime_scale", 0.5, 10.0)) return failure(L, e);
    if (const char* e = parse_num("weapon_blood_opacity_scale", "blood_weapon_opacity_scale", 0.5, 3.0)) return failure(L, e);
    if (const char* e = parse_bool("player_attacker_spatter", "blood_player_attacker_spatter")) return failure(L, e);
    if (const char* e = parse_num("player_spatter_intensity", "blood_player_spatter_intensity", 0.2, 3.0)) return failure(L, e);
    if (const char* e = parse_num("player_blood_duration_sec", "blood_player_duration_sec", 15.0, 300.0)) return failure(L, e);
    if (const char* e = parse_bool("spawn_hit_blood_pools", "blood_spawn_hit_pools")) return failure(L, e);
    if (const char* e = parse_bool("corpse_bleed_pools", "blood_corpse_bleed_pools")) return failure(L, e);
    if (const char* e = parse_bool("arterial_spray_bursts", "blood_arterial_spray_bursts")) return failure(L, e);
    if (const char* e = parse_bool("bloody_footprints", "blood_footprints")) return failure(L, e);
    if (const char* e = parse_num("max_spawned_blood_pools", "blood_max_spawned_pools", 32.0, 256.0, true)) return failure(L, e);
    if (const char* e = parse_num("spawned_blood_scale", "blood_spawned_scale", 0.15, 2.5, false)) return failure(L, e);

    bool has_player_only = false, player_only_val = false;
    bool has_npc_only = false, npc_only_val = false;
    lua_getfield(L, 1, "player_only");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TBOOLEAN) { lua_pop(L, 1); return failure(L, "blood flag must be a boolean"); }
        has_player_only = true;
        player_only_val = lua_toboolean(L, -1) != 0;
    }
    lua_pop(L, 1);
    lua_getfield(L, 1, "npc_only");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TBOOLEAN) { lua_pop(L, 1); return failure(L, "blood flag must be a boolean"); }
        has_npc_only = true;
        npc_only_val = lua_toboolean(L, -1) != 0;
    }
    lua_pop(L, 1);
    if (has_player_only && player_only_val && has_npc_only && npc_only_val)
        return failure(L, "player_only and npc_only cannot both be true");
    // Apply false flags before true flags so swapping player_only <-> npc_only in one table succeeds.
    if (has_player_only && !player_only_val) ops.push_back({"blood_player_only", true, false, 0.0});
    if (has_npc_only && !npc_only_val) ops.push_back({"blood_npc_only", true, false, 0.0});
    if (has_player_only && player_only_val) ops.push_back({"blood_player_only", true, true, 0.0});
    if (has_npc_only && npc_only_val) ops.push_back({"blood_npc_only", true, true, 0.0});

    std::string first_err;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        for (const auto& op : ops) {
            std::string e;
            const bool ok = op.is_bool
                ? apply_gameplay_tweak_bool(s, op.key, op.bval, e)
                : apply_gameplay_tweak_num(s, op.key, op.dval, e);
            if (!ok && first_err.empty()) {
                first_err = e.empty() ? "blood control unavailable" : std::move(e);
            }
        }
    }
    if (!first_err.empty()) return failure(L, first_err.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int physics_destruction(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "destruction takes no arguments");
    auto& s = script(L);
    DestructionSettingsConfig cfg{};
    bool ok = true;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        if (s.owner.requirements.get_destruction_settings) {
            ok = s.owner.requirements.get_destruction_settings(s.owner.requirements.user, cfg);
        } else {
            if (s.owner.requirements.get_destruction_persistent)
                cfg.persistent = s.owner.requirements.get_destruction_persistent(s.owner.requirements.user);
            if (s.owner.requirements.get_destruction_full_physics_debris)
                cfg.full_physics_debris = s.owner.requirements.get_destruction_full_physics_debris(s.owner.requirements.user);
            if (s.owner.requirements.get_destruction_lifetime_scale)
                cfg.lifetime_scale = s.owner.requirements.get_destruction_lifetime_scale(s.owner.requirements.user);
            if (s.owner.requirements.get_destruction_max_pieces)
                cfg.max_pieces = s.owner.requirements.get_destruction_max_pieces(s.owner.requirements.user);
            if (s.owner.requirements.get_destruction_debris_fade_scale)
                cfg.debris_fade_scale = s.owner.requirements.get_destruction_debris_fade_scale(s.owner.requirements.user);
            if (s.owner.requirements.get_destruction_distance_scale)
                cfg.distance_scale = s.owner.requirements.get_destruction_distance_scale(s.owner.requirements.user);
            if (s.owner.requirements.get_destruction_fragility)
                cfg.fragility = s.owner.requirements.get_destruction_fragility(s.owner.requirements.user);
            if (s.owner.requirements.get_destruction_easy_shatter)
                cfg.easy_shatter = s.owner.requirements.get_destruction_easy_shatter(s.owner.requirements.user);
            if (s.owner.requirements.get_destruction_contact_break_scale)
                cfg.contact_break_scale = s.owner.requirements.get_destruction_contact_break_scale(s.owner.requirements.user);
            if (s.owner.requirements.get_destruction_debris_scatter_scale)
                cfg.debris_scatter_scale = s.owner.requirements.get_destruction_debris_scatter_scale(s.owner.requirements.user);
            if (s.owner.requirements.get_destruction_debris_gravity_factor)
                cfg.debris_gravity_factor = s.owner.requirements.get_destruction_debris_gravity_factor(s.owner.requirements.user);
            if (s.owner.requirements.get_destruction_debris_linear_damping)
                cfg.debris_linear_damping = s.owner.requirements.get_destruction_debris_linear_damping(s.owner.requirements.user);
            if (s.owner.requirements.get_destruction_debris_angular_damping)
                cfg.debris_angular_damping = s.owner.requirements.get_destruction_debris_angular_damping(s.owner.requirements.user);
            if (s.owner.requirements.get_destruction_debris_mass)
                cfg.debris_mass = s.owner.requirements.get_destruction_debris_mass(s.owner.requirements.user);
            if (s.owner.requirements.get_destruction_damage_scale)
                cfg.destruction_damage_scale = s.owner.requirements.get_destruction_damage_scale(s.owner.requirements.user);
            if (s.owner.requirements.get_destruction_one_hit_destroy)
                cfg.one_hit_destroy = s.owner.requirements.get_destruction_one_hit_destroy(s.owner.requirements.user);
            if (s.owner.requirements.get_destruction_chain_reaction_scale)
                cfg.chain_reaction_scale = s.owner.requirements.get_destruction_chain_reaction_scale(s.owner.requirements.user);
            if (s.owner.requirements.get_destruction_debris_no_cull)
                cfg.debris_no_cull = s.owner.requirements.get_destruction_debris_no_cull(s.owner.requirements.user);
            if (s.owner.requirements.get_destruction_debris_restitution)
                cfg.debris_restitution = s.owner.requirements.get_destruction_debris_restitution(s.owner.requirements.user);
            if (s.owner.requirements.get_destruction_debris_friction)
                cfg.debris_friction = s.owner.requirements.get_destruction_debris_friction(s.owner.requirements.user);
            if (s.owner.requirements.get_destruction_debris_max_linear_speed)
                cfg.debris_max_linear_speed = s.owner.requirements.get_destruction_debris_max_linear_speed(s.owner.requirements.user);
            if (s.owner.requirements.get_destruction_debris_max_angular_speed)
                cfg.debris_max_angular_speed = s.owner.requirements.get_destruction_debris_max_angular_speed(s.owner.requirements.user);
            if (s.owner.requirements.get_destruction_debris_density)
                cfg.debris_density = s.owner.requirements.get_destruction_debris_density(s.owner.requirements.user);
            if (s.owner.requirements.get_destruction_unlock_disabled)
                cfg.unlock_disabled_destructibles = s.owner.requirements.get_destruction_unlock_disabled(s.owner.requirements.user);
            if (s.owner.requirements.get_air_density)
                cfg.air_density = s.owner.requirements.get_air_density(s.owner.requirements.user);
            if (s.owner.requirements.get_world_gravity_scale)
                cfg.world_gravity_scale = s.owner.requirements.get_world_gravity_scale(s.owner.requirements.user);
        }
    }
    if (!ok) return failure(L, "destruction observer unavailable");
    lua_createtable(L, 0, 33);
    lua_pushboolean(L, cfg.persistent ? 1 : 0); lua_setfield(L, -2, "persistent");
    lua_pushboolean(L, cfg.full_physics_debris ? 1 : 0); lua_setfield(L, -2, "full_physics_debris");
    number_field(L, "lifetime_scale", cfg.lifetime_scale);
    number_field(L, "max_pieces", static_cast<double>(cfg.max_pieces));
    number_field(L, "debris_fade_scale", cfg.debris_fade_scale);
    number_field(L, "distance_scale", cfg.distance_scale);
    number_field(L, "fragility", static_cast<double>(cfg.fragility));
    lua_pushboolean(L, cfg.easy_shatter ? 1 : 0); lua_setfield(L, -2, "easy_shatter");
    number_field(L, "contact_break_scale", cfg.contact_break_scale);
    number_field(L, "debris_scatter_scale", cfg.debris_scatter_scale);
    number_field(L, "debris_gravity_factor", cfg.debris_gravity_factor);
    number_field(L, "debris_linear_damping", cfg.debris_linear_damping);
    number_field(L, "debris_angular_damping", cfg.debris_angular_damping);
    number_field(L, "debris_mass", cfg.debris_mass);
    number_field(L, "debris_bodies_tuned", static_cast<double>(cfg.debris_bodies_tuned));
    number_field(L, "world_gravity_scale", cfg.world_gravity_scale);
    number_field(L, "breakable_checks_boosted", static_cast<double>(cfg.breakable_checks_boosted));
    number_field(L, "breaks_triggered", static_cast<double>(cfg.breaks_triggered));
    number_field(L, "contact_breaks_triggered", static_cast<double>(cfg.contact_breaks_triggered));
    number_field(L, "destruction_damage_scale", cfg.destruction_damage_scale);
    lua_pushboolean(L, cfg.one_hit_destroy ? 1 : 0); lua_setfield(L, -2, "one_hit_destroy");
    number_field(L, "chain_reaction_scale", cfg.chain_reaction_scale);
    lua_pushboolean(L, cfg.debris_no_cull ? 1 : 0); lua_setfield(L, -2, "debris_no_cull");
    number_field(L, "debris_restitution", cfg.debris_restitution);
    number_field(L, "debris_friction", cfg.debris_friction);
    number_field(L, "debris_max_linear_speed", cfg.debris_max_linear_speed);
    number_field(L, "debris_max_angular_speed", cfg.debris_max_angular_speed);
    number_field(L, "debris_density", cfg.debris_density);
    number_field(L, "air_density", cfg.air_density);
    number_field(L, "attack_impulses_boosted", static_cast<double>(cfg.attack_impulses_boosted));
    number_field(L, "radial_breaks_triggered", static_cast<double>(cfg.radial_breaks_triggered));
    number_field(L, "unlock_disabled_destructibles", static_cast<double>(cfg.unlock_disabled_destructibles));
    number_field(L, "disabled_destructibles_unlocked", static_cast<double>(cfg.disabled_destructibles_unlocked));
    return 1;
}
int physics_reset_destruction(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_gettop(L) != 0) return failure(L, "reset_destruction takes no arguments");
    static constexpr const char* kDestKeys[] = {
        "physics_destruction_persistent", "physics_destruction_full_physics",
        "physics_destruction_lifetime_scale", "physics_destruction_max_pieces",
        "physics_debris_fade_scale", "physics_destruction_distance_scale",
        "physics_destruction_fragility", "physics_destruction_easy_shatter",
        "physics_destruction_contact_scale", "physics_destruction_scatter_scale",
        "physics_destruction_debris_gravity", "physics_destruction_debris_lin_damp",
        "physics_destruction_debris_ang_damp", "physics_destruction_debris_mass",
        "physics_destruction_damage_scale", "physics_destruction_one_hit",
        "physics_destruction_chain_scale", "physics_destruction_debris_no_cull",
        "physics_destruction_debris_restit", "physics_destruction_debris_friction",
        "physics_destruction_debris_max_lin", "physics_destruction_debris_max_ang",
        "physics_destruction_debris_density", "physics_destruction_unlock_disabled",
        "physics_air_density",
        "physics_world_gravity_scale"
    };
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        std::string ignored;
        for (const char* k : kDestKeys) (void)revert_gameplay_tweak(s, k, ignored);
    }
    lua_pushboolean(L, 1);
    return 1;
}
int physics_set_destruction(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_isnoneornil(L, 1)) return physics_reset_destruction(L);
    if (lua_type(L, 1) != LUA_TTABLE) return failure(L, "options must be nil or a table");
    struct ParsedTweak {
        const char* key;
        bool is_bool;
        bool bval;
        double dval;
    };
    std::vector<ParsedTweak> ops;
    ops.reserve(28);
    auto parse_bool = [&](const char* field, const char* gp_key, const char* msg) -> const char* {
        lua_getfield(L, 1, field);
        if (lua_isnil(L, -1)) { lua_pop(L, 1); return nullptr; }
        if (lua_type(L, -1) != LUA_TBOOLEAN) { lua_pop(L, 1); return msg; }
        const bool b = lua_toboolean(L, -1) != 0;
        lua_pop(L, 1);
        ops.push_back({gp_key, true, b, 0.0});
        return nullptr;
    };
    auto parse_num = [&](const char* field, const char* gp_key, double lo, double hi, bool int_only = false) -> const char* {
        lua_getfield(L, 1, field);
        if (lua_isnil(L, -1)) { lua_pop(L, 1); return nullptr; }
        if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return "destruction option must be a number"; }
        const double v = lua_tonumber(L, -1);
        lua_pop(L, 1);
        if (!std::isfinite(v) || (int_only && v != std::floor(v)) || v < lo || v > hi) return "destruction option out of range";
        ops.push_back({gp_key, false, false, v});
        return nullptr;
    };
    auto parse_sentinel_num = [&](const char* field, const char* gp_key, double lo, double hi, const char* range_msg) -> const char* {
        lua_getfield(L, 1, field);
        if (lua_isnil(L, -1)) { lua_pop(L, 1); return nullptr; }
        if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return "destruction option must be a number"; }
        const double v = lua_tonumber(L, -1);
        lua_pop(L, 1);
        if (!std::isfinite(v) || (std::fabs(v + 1.0) > 1e-4 && (v < lo || v > hi)))
            return range_msg;
        const double norm = (std::fabs(v + 1.0) <= 1e-4) ? -1.0 : v;
        ops.push_back({gp_key, false, false, norm});
        return nullptr;
    };
    auto parse_unlock_disabled = [&](const char* field, const char* gp_key) -> const char* {
        lua_getfield(L, 1, field);
        if (lua_isnil(L, -1)) { lua_pop(L, 1); return nullptr; }
        int32_t mode = 0;
        if (lua_type(L, -1) == LUA_TNUMBER) {
            const double v = lua_tonumber(L, -1);
            if (!std::isfinite(v) || v != std::floor(v) || v < 0.0 || v > 2.0) {
                lua_pop(L, 1);
                return "unlock_disabled_destructibles must be an integer 0..2 or 'off'/'safe_world_props'/'all_fractured_sandbox'";
            }
            mode = static_cast<int32_t>(v);
        } else if (lua_type(L, -1) == LUA_TSTRING) {
            std::size_t len = 0;
            const char* raw = lua_tolstring(L, -1, &len);
            std::string lower(raw ? raw : "", len);
            for (char& ch : lower) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (lower == "off" || lower == "0") mode = 0;
            else if (lower == "safe_world_props" || lower == "1") mode = 1;
            else if (lower == "all_fractured_sandbox" || lower == "2") mode = 2;
            else {
                lua_pop(L, 1);
                return "unlock_disabled_destructibles must be 'off', 'safe_world_props', 'all_fractured_sandbox', or integer 0..2";
            }
        } else {
            lua_pop(L, 1);
            return "unlock_disabled_destructibles must be an integer 0..2 or mode string";
        }
        lua_pop(L, 1);
        ops.push_back({gp_key, false, false, static_cast<double>(mode)});
        return nullptr;
    };
    if (const char* e = parse_bool("persistent", "physics_destruction_persistent", "persistent must be a boolean"))
        return failure(L, e);
    if (const char* e = parse_bool("full_physics_debris", "physics_destruction_full_physics", "full_physics_debris must be a boolean"))
        return failure(L, e);
    if (const char* e = parse_bool("easy_shatter", "physics_destruction_easy_shatter", "easy_shatter must be a boolean"))
        return failure(L, e);
    if (const char* e = parse_bool("one_hit_destroy", "physics_destruction_one_hit", "one_hit_destroy must be a boolean"))
        return failure(L, e);
    if (const char* e = parse_bool("debris_no_cull", "physics_destruction_debris_no_cull", "debris_no_cull must be a boolean"))
        return failure(L, e);
    if (const char* e = parse_num("lifetime_scale", "physics_destruction_lifetime_scale", 0.05, 100.0)) return failure(L, e);
    if (const char* e = parse_num("max_pieces", "physics_destruction_max_pieces", 100.0, 10000000.0)) return failure(L, e);
    if (const char* e = parse_num("debris_fade_scale", "physics_debris_fade_scale", 0.05, 100.0)) return failure(L, e);
    if (const char* e = parse_num("distance_scale", "physics_destruction_distance_scale", 0.1, 20.0)) return failure(L, e);
    if (const char* e = parse_num("fragility", "physics_destruction_fragility", 0.0, 10.0, true)) return failure(L, e);
    if (const char* e = parse_num("contact_break_scale", "physics_destruction_contact_scale", 0.05, 20.0)) return failure(L, e);
    if (const char* e = parse_num("debris_scatter_scale", "physics_destruction_scatter_scale", 0.0, 10.0)) return failure(L, e);
    if (const char* e = parse_num("debris_gravity_factor", "physics_destruction_debris_gravity", -5.0, 10.0)) return failure(L, e);
    if (const char* e = parse_num("debris_linear_damping", "physics_destruction_debris_lin_damp", -1.0, 50.0)) return failure(L, e);
    if (const char* e = parse_num("debris_angular_damping", "physics_destruction_debris_ang_damp", -1.0, 50.0)) return failure(L, e);
    if (const char* e = parse_sentinel_num("debris_mass", "physics_destruction_debris_mass", 0.5, 500.0,
                                           "debris_mass must be -1.0 (vanilla) or a finite number from 0.5 through 500.0"))
        return failure(L, e);
    if (const char* e = parse_num("destruction_damage_scale", "physics_destruction_damage_scale", 0.1, 100.0)) return failure(L, e);
    if (const char* e = parse_num("chain_reaction_scale", "physics_destruction_chain_scale", 0.1, 20.0)) return failure(L, e);
    if (const char* e = parse_sentinel_num("debris_restitution", "physics_destruction_debris_restit", 0.0, 0.98,
                                           "debris_restitution must be -1.0 (vanilla) or a finite number from 0.0 through 0.98"))
        return failure(L, e);
    if (const char* e = parse_sentinel_num("debris_friction", "physics_destruction_debris_friction", 0.0, 4.0,
                                           "debris_friction must be -1.0 (vanilla) or a finite number from 0.0 through 4.0"))
        return failure(L, e);
    if (const char* e = parse_sentinel_num("debris_max_linear_speed", "physics_destruction_debris_max_lin", 1.0, 500.0,
                                           "debris_max_linear_speed must be -1.0 (vanilla) or a finite number from 1.0 through 500.0"))
        return failure(L, e);
    if (const char* e = parse_sentinel_num("debris_max_angular_speed", "physics_destruction_debris_max_ang", 1.0, 500.0,
                                           "debris_max_angular_speed must be -1.0 (vanilla) or a finite number from 1.0 through 500.0"))
        return failure(L, e);
    if (const char* e = parse_sentinel_num("debris_density", "physics_destruction_debris_density", 0.01, 100.0,
                                           "debris_density must be -1.0 (vanilla) or a finite number from 0.01 through 100.0"))
        return failure(L, e);
    if (const char* e = parse_unlock_disabled("unlock_disabled_destructibles", "physics_destruction_unlock_disabled"))
        return failure(L, e);
    if (const char* e = parse_sentinel_num("air_density", "physics_air_density", 0.0, 20.0,
                                           "air_density must be -1.0 (vanilla) or a finite number from 0.0 through 20.0"))
        return failure(L, e);
    if (const char* e = parse_num("world_gravity_scale", "physics_world_gravity_scale", 0.0, 5.0)) return failure(L, e);

    std::string first_err;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        for (const auto& op : ops) {
            std::string e;
            const bool ok = op.is_bool
                ? apply_gameplay_tweak_bool(s, op.key, op.bval, e)
                : apply_gameplay_tweak_num(s, op.key, op.dval, e);
            if (!ok && first_err.empty()) {
                first_err = e.empty() ? "destruction control unavailable" : std::move(e);
            }
        }
    }
    if (!first_err.empty()) return failure(L, first_err.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int physics_npc_collision(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "npc_collision takes no arguments");
    auto& s = script(L);
    bool en = true;
    if (s.owner.requirements.get_npc_collision) {
        Watchdog::HostPause pause(s.owner.watchdog);
        en = s.owner.requirements.get_npc_collision(s.owner.requirements.user);
    }
    lua_pushboolean(L, en ? 1 : 0);
    return 1;
}
int physics_set_npc_collision(lua_State* L) {
    return apply_tracked_bool_setter(L, "physics_npc_collision");
}
int physics_ragdoll_state(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "ragdoll_state takes no arguments");
    auto& s = script(L);
    if (!s.owner.requirements.get_ragdoll_state)
        return failure(L, "ragdoll observer unavailable");
    RagdollStateConfig cfg{};
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.get_ragdoll_state(s.owner.requirements.user, cfg, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "ragdoll observer unavailable" : reason.c_str());
    lua_createtable(L, 0, 3);
    lua_pushboolean(L, cfg.available ? 1 : 0); lua_setfield(L, -2, "available");
    number_field(L, "last_preset", static_cast<double>(cfg.last_preset));
    lua_createtable(L, static_cast<int>(cfg.observed_presets.size()), 0);
    for (std::size_t i = 0; i < cfg.observed_presets.size(); ++i) {
        lua_pushnumber(L, static_cast<double>(cfg.observed_presets[i]));
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    lua_setfield(L, -2, "observed_presets");
    return 1;
}
bool parse_pa_ragdoll_state_name(std::string_view lower, int32_t& out_state) noexcept {
    struct Entry { const char* name; int32_t state; };
    static constexpr Entry kTable[] = {
        {"keyframed_no_bodies", 0},
        {"keyframed", 1},
        {"pulse", 2},
        {"spring", 3},
        {"dynamic", 4},
        {"die", 5},
        {"freezing", 6},
        {"upper_additive_pulse", 7},
        {"upper_body_spring", 8},
        {"lower_body_spring", 9},
        {"limbs_spring", 10},
        {"hold_pelvis_spring", 11},
        {"hold_limbs_spring", 12},
        {"hold_hands_spring", 13},
        {"hold_left_hand_spring", 14},
        {"hold_right_hand_spring", 15},
        {"hold_rope_grip_dynamic", 16},
    };
    for (const auto& e : kTable) {
        if (lower == e.name) {
            out_state = e.state;
            return true;
        }
    }
    return false;
}

int physics_trigger_ragdoll(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    enum class Kind { Legacy, State, Named };
    Kind kind = Kind::Legacy;
    int32_t preset_id = 1; // default "dynamic" free-fall
    int32_t pa_state = -1;
    std::string raw_name;
    if (!lua_isnoneornil(L, 1)) {
        const int t = lua_type(L, 1);
        if (t == LUA_TNUMBER) {
            const double v = lua_tonumber(L, 1);
            if (!std::isfinite(v) || v != std::floor(v) || v < 0.0 || v > 16.0)
                return failure(L, "preset must be an integer 0..16 or a preset name");
            const int32_t iv = static_cast<int32_t>(v);
            if (iv <= 6) {
                kind = Kind::Legacy;
                preset_id = iv;
            } else {
                kind = Kind::State;
                pa_state = iv;
            }
        } else if (t == LUA_TSTRING) {
            std::size_t len = 0;
            const char* raw = lua_tolstring(L, 1, &len);
            if (!raw || len == 0u) return failure(L, "preset name must not be empty");
            raw_name.assign(raw, len);
            std::string lower(raw_name);
            for (char& ch : lower) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (lower == "keyframed") { kind = Kind::Legacy; preset_id = 0; }
            else if (lower == "dynamic") { kind = Kind::Legacy; preset_id = 1; }
            else if (lower == "pulse") { kind = Kind::Legacy; preset_id = 2; }
            else if (lower == "spring") { kind = Kind::Legacy; preset_id = 3; }
            else if (lower == "die") { kind = Kind::Legacy; preset_id = 4; }
            else if (lower == "freezing") { kind = Kind::Legacy; preset_id = 5; }
            else if (lower == "off") { kind = Kind::Legacy; preset_id = 6; }
            else if (parse_pa_ragdoll_state_name(lower, pa_state)) {
                kind = Kind::State;
            } else {
                kind = Kind::Named;
            }
        } else {
            return failure(L, "preset must be an integer 0..16 or a preset name");
        }
    }
    uint32_t actor_key = 0;
    if (!lua_isnoneornil(L, 2)) {
        if (lua_type(L, 2) != LUA_TNUMBER) return failure(L, "actor_key must be a non-negative integer");
        const double v = lua_tonumber(L, 2);
        if (!std::isfinite(v) || v != std::floor(v) || v < 0.0 || v > 4294967295.0)
            return failure(L, "actor_key must be a non-negative integer");
        actor_key = static_cast<uint32_t>(v);
    }
    float duration_sec = -1.0f;
    if (!lua_isnoneornil(L, 3)) {
        if (lua_type(L, 3) != LUA_TNUMBER) return failure(L, "duration_sec must be a number");
        const double v = lua_tonumber(L, 3);
        if (!std::isfinite(v) || v > 600.0) return failure(L, "duration_sec must be finite and <= 600.0");
        if (v > 0.0) duration_sec = static_cast<float>(std::clamp(v, 0.1, 600.0));
    }
    std::string reason;
    bool ok = false;
    if (kind == Kind::Named) {
        if (!s.owner.requirements.trigger_ragdoll_named_actor)
            return failure(L, "named ragdoll preset control unavailable");
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.trigger_ragdoll_named_actor(
            s.owner.requirements.user, raw_name, actor_key, duration_sec, reason);
    } else if (kind == Kind::State) {
        if (!s.owner.requirements.trigger_ragdoll_state_actor)
            return failure(L, "PARagdollState control unavailable");
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.trigger_ragdoll_state_actor(
            s.owner.requirements.user, pa_state, actor_key, duration_sec, reason);
    } else if (s.owner.requirements.trigger_ragdoll_actor_ex) {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.trigger_ragdoll_actor_ex(s.owner.requirements.user, preset_id, actor_key, duration_sec, reason);
    } else if (actor_key != 0u) {
        if (!s.owner.requirements.trigger_ragdoll_actor)
            return failure(L, "targeted actor ragdoll control unavailable");
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.trigger_ragdoll_actor(s.owner.requirements.user, preset_id, actor_key, reason);
    } else if (s.owner.requirements.trigger_ragdoll) {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.trigger_ragdoll(s.owner.requirements.user, preset_id, reason);
    } else if (s.owner.requirements.trigger_ragdoll_actor) {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.trigger_ragdoll_actor(s.owner.requirements.user, preset_id, 0u, reason);
    } else {
        return failure(L, "ragdoll control unavailable");
    }
    if (!ok) return failure(L, reason.empty() ? "failed triggering ragdoll preset" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int physics_ragdoll_tuning(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "ragdoll_tuning takes no arguments");
    auto& s = script(L);
    RagdollTuningConfig cfg{};
    bool ok = true;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        if (s.owner.requirements.get_ragdoll_tuning) {
            ok = s.owner.requirements.get_ragdoll_tuning(s.owner.requirements.user, cfg);
        } else {
            void* u = s.owner.requirements.user;
            if (s.owner.requirements.get_ragdoll_impulse_scale) cfg.impulse_scale = s.owner.requirements.get_ragdoll_impulse_scale(u);
            if (s.owner.requirements.get_ragdoll_horizontal_scale) cfg.horizontal_scale = s.owner.requirements.get_ragdoll_horizontal_scale(u);
            if (s.owner.requirements.get_ragdoll_upward_lift) cfg.upward_lift = s.owner.requirements.get_ragdoll_upward_lift(u);
            if (s.owner.requirements.get_ragdoll_velocity_scale) cfg.velocity_scale = s.owner.requirements.get_ragdoll_velocity_scale(u);
            if (s.owner.requirements.get_ragdoll_transition_scale) cfg.transition_scale = s.owner.requirements.get_ragdoll_transition_scale(u);
            if (s.owner.requirements.get_corpse_lifetime_sec) cfg.corpse_lifetime_sec = s.owner.requirements.get_corpse_lifetime_sec(u);
            if (s.owner.requirements.get_max_dead_bodies) cfg.max_dead_bodies = s.owner.requirements.get_max_dead_bodies(u);
            if (s.owner.requirements.get_ragdoll_instant_free_fall) cfg.instant_free_fall = s.owner.requirements.get_ragdoll_instant_free_fall(u);
            if (s.owner.requirements.get_ragdoll_motor_stiffness) cfg.motor_stiffness = s.owner.requirements.get_ragdoll_motor_stiffness(u);
            if (s.owner.requirements.get_ragdoll_never_freeze) cfg.never_freeze = s.owner.requirements.get_ragdoll_never_freeze(u);
            if (s.owner.requirements.get_ragdoll_unclamp_speed) cfg.unclamp_speed = s.owner.requirements.get_ragdoll_unclamp_speed(u);
            if (s.owner.requirements.get_ragdoll_death_launch_scale) cfg.death_launch_scale = s.owner.requirements.get_ragdoll_death_launch_scale(u);
            if (s.owner.requirements.get_ragdoll_gravity_factor) cfg.gravity_factor = s.owner.requirements.get_ragdoll_gravity_factor(u);
            if (s.owner.requirements.get_ragdoll_linear_damping) cfg.linear_damping = s.owner.requirements.get_ragdoll_linear_damping(u);
            if (s.owner.requirements.get_ragdoll_angular_damping) cfg.angular_damping = s.owner.requirements.get_ragdoll_angular_damping(u);
            if (s.owner.requirements.get_ragdoll_frame0_death) cfg.frame0_death_ragdoll = s.owner.requirements.get_ragdoll_frame0_death(u);
            if (s.owner.requirements.get_ragdoll_no_kill_animations) cfg.no_kill_animations = s.owner.requirements.get_ragdoll_no_kill_animations(u);
            if (s.owner.requirements.get_ragdoll_bypass_fatal) cfg.bypass_fatal_bleedout = s.owner.requirements.get_ragdoll_bypass_fatal(u);
            if (s.owner.requirements.get_ragdoll_suppress_kill_slowmo) cfg.suppress_kill_slowmo = s.owner.requirements.get_ragdoll_suppress_kill_slowmo(u);
            if (s.owner.requirements.get_ragdoll_suppress_finisher_camera) cfg.suppress_finisher_camera = s.owner.requirements.get_ragdoll_suppress_finisher_camera(u);
            if (s.owner.requirements.get_ragdoll_reduce_hit_reactions) cfg.reduce_hit_reactions = s.owner.requirements.get_ragdoll_reduce_hit_reactions(u);
            if (s.owner.requirements.get_ragdoll_hit_flinch_enabled) cfg.hit_flinch_enabled = s.owner.requirements.get_ragdoll_hit_flinch_enabled(u);
            if (s.owner.requirements.get_ragdoll_hit_flinch_preset) cfg.hit_flinch_preset = s.owner.requirements.get_ragdoll_hit_flinch_preset(u);
            if (s.owner.requirements.get_ragdoll_hit_flinch_duration) cfg.hit_flinch_duration = s.owner.requirements.get_ragdoll_hit_flinch_duration(u);
            if (s.owner.requirements.get_ragdoll_hit_flinch_stiffness) cfg.hit_flinch_stiffness = s.owner.requirements.get_ragdoll_hit_flinch_stiffness(u);
            if (s.owner.requirements.get_ragdoll_hit_flinch_impulse) cfg.hit_flinch_impulse = s.owner.requirements.get_ragdoll_hit_flinch_impulse(u);
            if (s.owner.requirements.get_ragdoll_hit_flinch_cooldown) cfg.hit_flinch_cooldown = s.owner.requirements.get_ragdoll_hit_flinch_cooldown(u);
            if (s.owner.requirements.get_ragdoll_heavy_hit_trips) cfg.heavy_hit_trips = s.owner.requirements.get_ragdoll_heavy_hit_trips(u);
            if (s.owner.requirements.get_ragdoll_heavy_hit_min_damage) cfg.heavy_hit_min_damage = s.owner.requirements.get_ragdoll_heavy_hit_min_damage(u);
            if (s.owner.requirements.get_ragdoll_heavy_hit_chance) cfg.heavy_hit_chance = s.owner.requirements.get_ragdoll_heavy_hit_chance(u);
            if (s.owner.requirements.get_ragdoll_heavy_hit_cooldown) cfg.heavy_hit_cooldown = s.owner.requirements.get_ragdoll_heavy_hit_cooldown(u);
            if (s.owner.requirements.get_ragdoll_heavy_hit_impulse) cfg.heavy_hit_impulse = s.owner.requirements.get_ragdoll_heavy_hit_impulse(u);
            if (s.owner.requirements.get_ragdoll_sprint_bump_trips) cfg.sprint_bump_trips = s.owner.requirements.get_ragdoll_sprint_bump_trips(u);
            if (s.owner.requirements.get_ragdoll_sprint_bump_target) cfg.sprint_bump_target = s.owner.requirements.get_ragdoll_sprint_bump_target(u);
            if (s.owner.requirements.get_ragdoll_sprint_bump_min_speed) cfg.sprint_bump_min_speed = s.owner.requirements.get_ragdoll_sprint_bump_min_speed(u);
            if (s.owner.requirements.get_ragdoll_sprint_bump_cooldown) cfg.sprint_bump_cooldown = s.owner.requirements.get_ragdoll_sprint_bump_cooldown(u);
            if (s.owner.requirements.get_ragdoll_sprint_bump_impulse) cfg.sprint_bump_impulse = s.owner.requirements.get_ragdoll_sprint_bump_impulse(u);
            if (s.owner.requirements.get_ragdoll_hit_reaction_duration_scale) cfg.hit_reaction_duration_scale = s.owner.requirements.get_ragdoll_hit_reaction_duration_scale(u);
            if (s.owner.requirements.get_ragdoll_hit_pushback_scale) cfg.hit_pushback_scale = s.owner.requirements.get_ragdoll_hit_pushback_scale(u);
            if (s.owner.requirements.get_ragdoll_disable_finisher_grabs) cfg.disable_finisher_grabs = s.owner.requirements.get_ragdoll_disable_finisher_grabs(u);
            if (s.owner.requirements.get_ragdoll_finisher_hp_threshold) cfg.finisher_hp_threshold = s.owner.requirements.get_ragdoll_finisher_hp_threshold(u);
            if (s.owner.requirements.get_ragdoll_player_hitstop_scale) cfg.player_hitstop_scale = s.owner.requirements.get_ragdoll_player_hitstop_scale(u);
            if (s.owner.requirements.get_ragdoll_npc_hitstop_scale) cfg.npc_hitstop_scale = s.owner.requirements.get_ragdoll_npc_hitstop_scale(u);
            if (s.owner.requirements.get_ragdoll_player_attack_anim_speed) cfg.player_attack_anim_speed = s.owner.requirements.get_ragdoll_player_attack_anim_speed(u);
            if (s.owner.requirements.get_ragdoll_player_recovery_speed) cfg.player_recovery_speed = s.owner.requirements.get_ragdoll_player_recovery_speed(u);
            if (s.owner.requirements.get_ragdoll_npc_hit_reaction_speed) cfg.npc_hit_reaction_speed = s.owner.requirements.get_ragdoll_npc_hit_reaction_speed(u);
            if (s.owner.requirements.get_ragdoll_attack_cancel_window_scale) cfg.attack_cancel_window_scale = s.owner.requirements.get_ragdoll_attack_cancel_window_scale(u);
            if (s.owner.requirements.get_ragdoll_suppress_combat_camera_lock) cfg.suppress_combat_camera_lock = s.owner.requirements.get_ragdoll_suppress_combat_camera_lock(u);
            if (s.owner.requirements.get_ragdoll_suppress_forced_attack_rotation) cfg.suppress_forced_attack_rotation = s.owner.requirements.get_ragdoll_suppress_forced_attack_rotation(u);
            if (s.owner.requirements.get_ragdoll_motor_tau_scale) cfg.motor_tau_scale = s.owner.requirements.get_ragdoll_motor_tau_scale(u);
            if (s.owner.requirements.get_ragdoll_motor_damping_scale) cfg.motor_damping_scale = s.owner.requirements.get_ragdoll_motor_damping_scale(u);
            if (s.owner.requirements.get_ragdoll_motor_max_force_scale) cfg.motor_max_force_scale = s.owner.requirements.get_ragdoll_motor_max_force_scale(u);
            if (s.owner.requirements.get_ragdoll_hierarchy_gain_scale) cfg.hierarchy_gain_scale = s.owner.requirements.get_ragdoll_hierarchy_gain_scale(u);
            if (s.owner.requirements.get_ragdoll_impulse_mode) cfg.impulse_mode = s.owner.requirements.get_ragdoll_impulse_mode(u);
            if (s.owner.requirements.get_ragdoll_directional_falloff) cfg.directional_falloff = s.owner.requirements.get_ragdoll_directional_falloff(u);
            if (s.owner.requirements.get_ragdoll_point_falloff) cfg.point_falloff = s.owner.requirements.get_ragdoll_point_falloff(u);
            if (s.owner.requirements.get_ragdoll_corpse_piling) cfg.corpse_piling = s.owner.requirements.get_ragdoll_corpse_piling(u);
            if (s.owner.requirements.get_ragdoll_debris_hits_ragdolls) cfg.debris_hits_ragdolls = s.owner.requirements.get_ragdoll_debris_hits_ragdolls(u);
            if (s.owner.requirements.get_ragdoll_debris_hits_npcs) cfg.debris_hits_npcs = s.owner.requirements.get_ragdoll_debris_hits_npcs(u);
            if (s.owner.requirements.get_ragdoll_corpses_hit_npcs) cfg.corpses_hit_npcs = s.owner.requirements.get_ragdoll_corpses_hit_npcs(u);
            if (s.owner.requirements.get_ragdoll_bowling_trip_threshold) cfg.bowling_trip_threshold = s.owner.requirements.get_ragdoll_bowling_trip_threshold(u);
            cfg.available = (s.owner.requirements.set_ragdoll_impulse_scale != nullptr ||
                             s.owner.requirements.set_ragdoll_velocity_scale != nullptr ||
                             s.owner.requirements.set_corpse_lifetime_sec != nullptr ||
                             s.owner.requirements.set_ragdoll_instant_free_fall != nullptr ||
                             s.owner.requirements.set_ragdoll_motor_stiffness != nullptr ||
                             s.owner.requirements.set_ragdoll_never_freeze != nullptr ||
                             s.owner.requirements.set_ragdoll_unclamp_speed != nullptr ||
                             s.owner.requirements.set_ragdoll_death_launch_scale != nullptr ||
                             s.owner.requirements.set_ragdoll_gravity_factor != nullptr ||
                             s.owner.requirements.set_ragdoll_frame0_death != nullptr ||
                             s.owner.requirements.set_ragdoll_no_kill_animations != nullptr ||
                             s.owner.requirements.set_ragdoll_reduce_hit_reactions != nullptr ||
                             s.owner.requirements.set_ragdoll_hit_flinch_enabled != nullptr ||
                             s.owner.requirements.set_ragdoll_heavy_hit_trips != nullptr ||
                             s.owner.requirements.set_ragdoll_hit_reaction_duration_scale != nullptr ||
                             s.owner.requirements.set_ragdoll_motor_tau_scale != nullptr ||
                             s.owner.requirements.set_ragdoll_corpse_piling != nullptr);
        }
    }
    if (!ok) return failure(L, "ragdoll tuning observer unavailable");
    lua_createtable(L, 0, 84);
    lua_pushboolean(L, cfg.available ? 1 : 0); lua_setfield(L, -2, "available");
    number_field(L, "impulse_scale", cfg.impulse_scale);
    number_field(L, "horizontal_scale", cfg.horizontal_scale);
    number_field(L, "upward_lift", cfg.upward_lift);
    number_field(L, "velocity_scale", cfg.velocity_scale);
    number_field(L, "transition_scale", cfg.transition_scale);
    number_field(L, "corpse_lifetime_sec", cfg.corpse_lifetime_sec);
    number_field(L, "max_dead_bodies", static_cast<double>(cfg.max_dead_bodies));
    lua_pushboolean(L, cfg.instant_free_fall ? 1 : 0); lua_setfield(L, -2, "instant_free_fall");
    number_field(L, "motor_stiffness", cfg.motor_stiffness);
    lua_pushboolean(L, cfg.never_freeze ? 1 : 0); lua_setfield(L, -2, "never_freeze");
    lua_pushboolean(L, cfg.unclamp_speed ? 1 : 0); lua_setfield(L, -2, "unclamp_speed");
    number_field(L, "death_launch_scale", cfg.death_launch_scale);
    number_field(L, "gravity_factor", cfg.gravity_factor);
    number_field(L, "linear_damping", cfg.linear_damping);
    number_field(L, "angular_damping", cfg.angular_damping);
    lua_pushboolean(L, cfg.physics_world_ready ? 1 : 0); lua_setfield(L, -2, "physics_world_ready");
    number_field(L, "impulses_applied", static_cast<double>(cfg.impulses_applied));
    number_field(L, "observed_impulses", static_cast<double>(cfg.observed_impulses));
    number_field(L, "observed_ragdolls", static_cast<double>(cfg.observed_ragdolls));
    lua_pushboolean(L, cfg.frame0_death_ragdoll ? 1 : 0); lua_setfield(L, -2, "frame0_death_ragdoll");
    lua_pushboolean(L, cfg.no_kill_animations ? 1 : 0); lua_setfield(L, -2, "no_kill_animations");
    lua_pushboolean(L, cfg.bypass_fatal_bleedout ? 1 : 0); lua_setfield(L, -2, "bypass_fatal_bleedout");
    number_field(L, "suppress_kill_slowmo", static_cast<double>(cfg.suppress_kill_slowmo));
    number_field(L, "suppress_finisher_camera", static_cast<double>(cfg.suppress_finisher_camera));
    lua_pushboolean(L, cfg.hit_flinch_enabled ? 1 : 0); lua_setfield(L, -2, "hit_flinch_enabled");
    number_field(L, "hit_flinch_preset", static_cast<double>(cfg.hit_flinch_preset));
    number_field(L, "hit_flinch_duration", cfg.hit_flinch_duration);
    number_field(L, "hit_flinch_stiffness", cfg.hit_flinch_stiffness);
    number_field(L, "hit_flinch_impulse", cfg.hit_flinch_impulse);
    number_field(L, "hit_flinch_cooldown", cfg.hit_flinch_cooldown);
    lua_pushboolean(L, cfg.heavy_hit_trips ? 1 : 0); lua_setfield(L, -2, "heavy_hit_trips");
    number_field(L, "heavy_hit_min_damage", cfg.heavy_hit_min_damage);
    number_field(L, "heavy_hit_chance", cfg.heavy_hit_chance);
    number_field(L, "heavy_hit_cooldown", cfg.heavy_hit_cooldown);
    number_field(L, "heavy_hit_impulse", cfg.heavy_hit_impulse);
    lua_pushboolean(L, cfg.sprint_bump_trips ? 1 : 0); lua_setfield(L, -2, "sprint_bump_trips");
    number_field(L, "sprint_bump_target", static_cast<double>(cfg.sprint_bump_target));
    number_field(L, "sprint_bump_min_speed", cfg.sprint_bump_min_speed);
    number_field(L, "sprint_bump_cooldown", cfg.sprint_bump_cooldown);
    number_field(L, "sprint_bump_impulse", cfg.sprint_bump_impulse);
    number_field(L, "frame0_deaths_triggered", static_cast<double>(cfg.frame0_deaths_triggered));
    number_field(L, "fatal_bypasses", static_cast<double>(cfg.fatal_bypasses));
    number_field(L, "slowmo_suppressed", static_cast<double>(cfg.slowmo_suppressed));
    number_field(L, "camera_cuts_suppressed", static_cast<double>(cfg.camera_cuts_suppressed));
    number_field(L, "hit_flinches_triggered", static_cast<double>(cfg.hit_flinches_triggered));
    number_field(L, "living_falls_triggered", static_cast<double>(cfg.living_falls_triggered));
    number_field(L, "corpses_protected", static_cast<double>(cfg.corpses_protected));
    number_field(L, "kill_anims_blocked", static_cast<double>(cfg.kill_anims_blocked));
    number_field(L, "reduce_hit_reactions", static_cast<double>(cfg.reduce_hit_reactions));
    number_field(L, "hit_reactions_reduced", static_cast<double>(cfg.hit_reactions_reduced));
    number_field(L, "hit_reaction_duration_scale", cfg.hit_reaction_duration_scale);
    number_field(L, "hit_pushback_scale", cfg.hit_pushback_scale);
    number_field(L, "disable_finisher_grabs", static_cast<double>(cfg.disable_finisher_grabs));
    number_field(L, "finisher_hp_threshold", cfg.finisher_hp_threshold);
    number_field(L, "player_hitstop_scale", cfg.player_hitstop_scale);
    number_field(L, "npc_hitstop_scale", cfg.npc_hitstop_scale);
    number_field(L, "player_attack_anim_speed", cfg.player_attack_anim_speed);
    number_field(L, "player_recovery_speed", cfg.player_recovery_speed);
    number_field(L, "npc_hit_reaction_speed", cfg.npc_hit_reaction_speed);
    number_field(L, "attack_cancel_window_scale", cfg.attack_cancel_window_scale);
    lua_pushboolean(L, cfg.suppress_combat_camera_lock ? 1 : 0); lua_setfield(L, -2, "suppress_combat_camera_lock");
    lua_pushboolean(L, cfg.suppress_forced_attack_rotation ? 1 : 0); lua_setfield(L, -2, "suppress_forced_attack_rotation");
    number_field(L, "motor_tau_scale", cfg.motor_tau_scale);
    number_field(L, "motor_damping_scale", cfg.motor_damping_scale);
    number_field(L, "motor_max_force_scale", cfg.motor_max_force_scale);
    number_field(L, "hierarchy_gain_scale", cfg.hierarchy_gain_scale);
    number_field(L, "impulse_mode", static_cast<double>(cfg.impulse_mode));
    number_field(L, "directional_falloff", cfg.directional_falloff);
    number_field(L, "point_falloff", cfg.point_falloff);
    lua_pushboolean(L, cfg.corpse_piling ? 1 : 0); lua_setfield(L, -2, "corpse_piling");
    lua_pushboolean(L, cfg.debris_hits_ragdolls ? 1 : 0); lua_setfield(L, -2, "debris_hits_ragdolls");
    lua_pushboolean(L, cfg.debris_hits_npcs ? 1 : 0); lua_setfield(L, -2, "debris_hits_npcs");
    lua_pushboolean(L, cfg.corpses_hit_npcs ? 1 : 0); lua_setfield(L, -2, "corpses_hit_npcs");
    number_field(L, "bowling_trip_threshold", cfg.bowling_trip_threshold);
    number_field(L, "bodies_blasted", static_cast<double>(cfg.bodies_blasted));
    number_field(L, "bowling_trips_triggered", static_cast<double>(cfg.bowling_trips_triggered));
    number_field(L, "bone_impulses_applied", static_cast<double>(cfg.bone_impulses_applied));
    number_field(L, "server_reactions_stripped", static_cast<double>(cfg.server_reactions_stripped));
    number_field(L, "reaction_anims_blocked", static_cast<double>(cfg.reaction_anims_blocked));
    number_field(L, "finisher_grabs_blocked", static_cast<double>(cfg.finisher_grabs_blocked));
    number_field(L, "hitstops_scaled", static_cast<double>(cfg.hitstops_scaled));
    number_field(L, "camera_locks_suppressed", static_cast<double>(cfg.camera_locks_suppressed));
    number_field(L, "forced_rotations_suppressed", static_cast<double>(cfg.forced_rotations_suppressed));
    return 1;
}
int physics_reset_ragdoll_tuning(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_gettop(L) != 0) return failure(L, "reset_ragdoll_tuning takes no arguments");
    static constexpr const char* kRagKeys[] = {
        "physics_ragdoll_impulse_scale", "physics_ragdoll_horizontal_scale",
        "physics_ragdoll_upward_lift", "physics_ragdoll_velocity_scale",
        "physics_ragdoll_transition_scale", "physics_corpse_lifetime_sec",
        "physics_max_dead_bodies", "physics_ragdoll_instant_free_fall",
        "physics_ragdoll_motor_stiffness", "physics_ragdoll_never_freeze",
        "physics_ragdoll_unclamp_speed", "physics_ragdoll_death_launch_scale",
        "physics_ragdoll_gravity_factor", "physics_ragdoll_linear_damping",
        "physics_ragdoll_angular_damping",
        "physics_ragdoll_frame0_death", "physics_ragdoll_no_kill_animations",
        "physics_ragdoll_bypass_fatal",
        "physics_ragdoll_suppress_kill_slowmo", "physics_ragdoll_suppress_finisher_camera",
        "physics_ragdoll_reduce_hit_reactions",
        "physics_ragdoll_hit_flinch_enabled", "physics_ragdoll_hit_flinch_preset",
        "physics_ragdoll_hit_flinch_duration", "physics_ragdoll_hit_flinch_stiffness",
        "physics_ragdoll_hit_flinch_impulse", "physics_ragdoll_hit_flinch_cooldown",
        "physics_ragdoll_heavy_hit_trips", "physics_ragdoll_heavy_hit_min_damage",
        "physics_ragdoll_heavy_hit_chance", "physics_ragdoll_heavy_hit_cooldown",
        "physics_ragdoll_heavy_hit_impulse", "physics_ragdoll_sprint_bump_trips",
        "physics_ragdoll_sprint_bump_target", "physics_ragdoll_sprint_bump_min_speed",
        "physics_ragdoll_sprint_bump_cooldown", "physics_ragdoll_sprint_bump_impulse",
        "physics_ragdoll_hit_react_dur", "physics_ragdoll_hit_pushback",
        "physics_ragdoll_disable_finishers", "physics_ragdoll_finisher_hp_thresh",
        "physics_ragdoll_player_hitstop", "physics_ragdoll_npc_hitstop",
        "physics_ragdoll_player_atk_speed", "physics_ragdoll_player_rec_speed",
        "physics_ragdoll_npc_react_speed", "physics_ragdoll_cancel_window",
        "physics_ragdoll_suppress_cam_lock", "physics_ragdoll_suppress_atk_rot",
        "physics_ragdoll_motor_tau", "physics_ragdoll_motor_damping",
        "physics_ragdoll_motor_max_force", "physics_ragdoll_hierarchy_gain",
        "physics_ragdoll_impulse_mode", "physics_ragdoll_dir_falloff",
        "physics_ragdoll_point_falloff", "physics_ragdoll_corpse_piling",
        "physics_ragdoll_debris_ragdolls", "physics_ragdoll_debris_npcs",
        "physics_ragdoll_corpses_npcs", "physics_ragdoll_bowling_thresh"
    };
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        std::string ignored;
        for (const char* k : kRagKeys) (void)revert_gameplay_tweak(s, k, ignored);
        auto starts_with = [](std::string_view sv, std::string_view prefix) noexcept {
            return sv.size() >= prefix.size() && sv.compare(0, prefix.size(), prefix) == 0;
        };
        bool other_ragdoll = false;
        for (const auto& ov : s.owner.gameplay_tweaks) {
            if (!ov.script || ov.script->stopping || ov.script->paused.load(std::memory_order_relaxed)) continue;
            if (starts_with(ov.key, "physics_ragdoll_") || starts_with(ov.key, "physics_corpse_") ||
                starts_with(ov.key, "physics_max_dead_")) {
                other_ragdoll = true;
                break;
            }
        }
        if (!other_ragdoll && s.owner.requirements.reset_ragdoll_runtime) {
            s.owner.requirements.reset_ragdoll_runtime(s.owner.requirements.user);
        }
    }
    lua_pushboolean(L, 1);
    return 1;
}
int physics_set_ragdoll_tuning(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_isnoneornil(L, 1)) return physics_reset_ragdoll_tuning(L);
    if (lua_type(L, 1) != LUA_TTABLE) return failure(L, "options must be nil or a table");
    struct ParsedTweak {
        const char* key;
        bool is_bool;
        bool bval;
        double dval;
    };
    std::vector<ParsedTweak> ops;
    ops.reserve(64);
    auto parse_num = [&](const char* field, const char* gp_key, double lo, double hi, bool int_only) -> const char* {
        lua_getfield(L, 1, field);
        if (lua_isnil(L, -1)) { lua_pop(L, 1); return nullptr; }
        if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return "ragdoll tuning option must be a number"; }
        const double v = lua_tonumber(L, -1);
        lua_pop(L, 1);
        if (!std::isfinite(v) || (int_only && v != std::floor(v)) || v < lo || v > hi)
            return "ragdoll tuning option out of range";
        ops.push_back({gp_key, false, false, v});
        return nullptr;
    };
    auto parse_bool = [&](const char* field, const char* gp_key) -> const char* {
        lua_getfield(L, 1, field);
        if (lua_isnil(L, -1)) { lua_pop(L, 1); return nullptr; }
        if (lua_type(L, -1) != LUA_TBOOLEAN) { lua_pop(L, 1); return "ragdoll tuning flag must be a boolean"; }
        const bool b = lua_toboolean(L, -1) != 0;
        lua_pop(L, 1);
        ops.push_back({gp_key, true, b, 0.0});
        return nullptr;
    };
    auto parse_fx_mode = [&](const char* field, const char* gp_key) -> const char* {
        lua_getfield(L, 1, field);
        if (lua_isnil(L, -1)) { lua_pop(L, 1); return nullptr; }
        int32_t mode = -1;
        if (lua_type(L, -1) == LUA_TNUMBER) {
            const double v = lua_tonumber(L, -1);
            if (!std::isfinite(v) || v != std::floor(v) || v < 0.0 || v > 2.0) {
                lua_pop(L, 1);
                return "suppression mode must be 0..2 or 'off'/'kills_only'/'all_combat'";
            }
            mode = static_cast<int32_t>(v);
        } else if (lua_type(L, -1) == LUA_TSTRING) {
            std::size_t len = 0;
            const char* raw = lua_tolstring(L, -1, &len);
            std::string lower(raw ? raw : "", len);
            for (char& ch : lower) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (lower == "off") mode = 0;
            else if (lower == "kills_only") mode = 1;
            else if (lower == "all_combat") mode = 2;
            else {
                lua_pop(L, 1);
                return "suppression mode must be 'off', 'kills_only', or 'all_combat'";
            }
        } else {
            lua_pop(L, 1);
            return "suppression mode must be a mode string or integer 0..2";
        }
        lua_pop(L, 1);
        ops.push_back({gp_key, false, false, static_cast<double>(mode)});
        return nullptr;
    };
    auto parse_bump_target = [&](const char* field, const char* gp_key) -> const char* {
        lua_getfield(L, 1, field);
        if (lua_isnil(L, -1)) { lua_pop(L, 1); return nullptr; }
        int32_t mode = -1;
        if (lua_type(L, -1) == LUA_TNUMBER) {
            const double v = lua_tonumber(L, -1);
            if (!std::isfinite(v) || v != std::floor(v) || v < 0.0 || v > 1.0) {
                lua_pop(L, 1);
                return "sprint_bump_target must be 0..1 or 'enemies_only'/'all_npcs'";
            }
            mode = static_cast<int32_t>(v);
        } else if (lua_type(L, -1) == LUA_TSTRING) {
            std::size_t len = 0;
            const char* raw = lua_tolstring(L, -1, &len);
            std::string lower(raw ? raw : "", len);
            for (char& ch : lower) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (lower == "enemies_only") mode = 0;
            else if (lower == "all_npcs") mode = 1;
            else {
                lua_pop(L, 1);
                return "sprint_bump_target must be 'enemies_only' or 'all_npcs'";
            }
        } else {
            lua_pop(L, 1);
            return "sprint_bump_target must be a string or integer 0..1";
        }
        lua_pop(L, 1);
        ops.push_back({gp_key, false, false, static_cast<double>(mode)});
        return nullptr;
    };
    auto parse_flinch_preset = [&](const char* field, const char* gp_key) -> const char* {
        lua_getfield(L, 1, field);
        if (lua_isnil(L, -1)) { lua_pop(L, 1); return nullptr; }
        int32_t st = -1;
        if (lua_type(L, -1) == LUA_TNUMBER) {
            const double v = lua_tonumber(L, -1);
            if (!std::isfinite(v) || v != std::floor(v) || v < 0.0 || v > 16.0) {
                lua_pop(L, 1);
                return "hit_flinch_preset must be an integer 0..16 or PARagdollState name";
            }
            st = static_cast<int32_t>(v);
        } else if (lua_type(L, -1) == LUA_TSTRING) {
            std::size_t len = 0;
            const char* raw = lua_tolstring(L, -1, &len);
            std::string lower(raw ? raw : "", len);
            for (char& ch : lower) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (!parse_pa_ragdoll_state_name(lower, st)) {
                lua_pop(L, 1);
                return "unknown hit_flinch_preset PARagdollState name";
            }
        } else {
            lua_pop(L, 1);
            return "hit_flinch_preset must be an integer 0..16 or PARagdollState name";
        }
        lua_pop(L, 1);
        ops.push_back({gp_key, false, false, static_cast<double>(st)});
        return nullptr;
    };
    auto parse_reduce_hit_mode = [&](const char* field, const char* gp_key) -> const char* {
        lua_getfield(L, 1, field);
        if (lua_isnil(L, -1)) { lua_pop(L, 1); return nullptr; }
        int32_t mode = -1;
        if (lua_type(L, -1) == LUA_TNUMBER) {
            const double v = lua_tonumber(L, -1);
            if (!std::isfinite(v) || v != std::floor(v) || v < 0.0 || v > 3.0) {
                lua_pop(L, 1);
                return "reduce_hit_reactions must be 0..3 or 'off'/'reduce_pushback'/'suppress_all'/'full_strip'";
            }
            mode = static_cast<int32_t>(v);
        } else if (lua_type(L, -1) == LUA_TSTRING) {
            std::size_t len = 0;
            const char* raw = lua_tolstring(L, -1, &len);
            std::string lower(raw ? raw : "", len);
            for (char& ch : lower) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (lower == "off") mode = 0;
            else if (lower == "reduce_pushback" || lower == "pushback") mode = 1;
            else if (lower == "suppress_all" || lower == "suppress") mode = 2;
            else if (lower == "full_strip" || lower == "full_server_and_anim_strip") mode = 3;
            else {
                lua_pop(L, 1);
                return "reduce_hit_reactions must be 'off', 'reduce_pushback', 'suppress_all', or 'full_strip'";
            }
        } else {
            lua_pop(L, 1);
            return "reduce_hit_reactions must be a mode string or integer 0..3";
        }
        lua_pop(L, 1);
        ops.push_back({gp_key, false, false, static_cast<double>(mode)});
        return nullptr;
    };
    auto parse_finisher_mode = [&](const char* field, const char* gp_key) -> const char* {
        lua_getfield(L, 1, field);
        if (lua_isnil(L, -1)) { lua_pop(L, 1); return nullptr; }
        int32_t mode = -1;
        if (lua_type(L, -1) == LUA_TNUMBER) {
            const double v = lua_tonumber(L, -1);
            if (!std::isfinite(v) || v != std::floor(v) || v < 0.0 || v > 2.0) {
                lua_pop(L, 1);
                return "disable_finisher_grabs must be 0..2 or 'off'/'fatal_groggy'/'lethal_assassination'";
            }
            mode = static_cast<int32_t>(v);
        } else if (lua_type(L, -1) == LUA_TSTRING) {
            std::size_t len = 0;
            const char* raw = lua_tolstring(L, -1, &len);
            std::string lower(raw ? raw : "", len);
            for (char& ch : lower) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (lower == "off") mode = 0;
            else if (lower == "fatal_groggy") mode = 1;
            else if (lower == "lethal_assassination") mode = 2;
            else {
                lua_pop(L, 1);
                return "disable_finisher_grabs must be 'off', 'fatal_groggy', or 'lethal_assassination'";
            }
        } else {
            lua_pop(L, 1);
            return "disable_finisher_grabs must be a mode string or integer 0..2";
        }
        lua_pop(L, 1);
        ops.push_back({gp_key, false, false, static_cast<double>(mode)});
        return nullptr;
    };
    auto parse_impulse_mode = [&](const char* field, const char* gp_key) -> const char* {
        lua_getfield(L, 1, field);
        if (lua_isnil(L, -1)) { lua_pop(L, 1); return nullptr; }
        int32_t mode = -1;
        if (lua_type(L, -1) == LUA_TNUMBER) {
            const double v = lua_tonumber(L, -1);
            if (!std::isfinite(v) || v != std::floor(v) || v < 0.0 || v > 2.0) {
                lua_pop(L, 1);
                return "impulse_mode must be 0..2 or 'directional'/'limb_whip'/'spinless'";
            }
            mode = static_cast<int32_t>(v);
        } else if (lua_type(L, -1) == LUA_TSTRING) {
            std::size_t len = 0;
            const char* raw = lua_tolstring(L, -1, &len);
            std::string lower(raw ? raw : "", len);
            for (char& ch : lower) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (lower == "directional") mode = 0;
            else if (lower == "limb_whip") mode = 1;
            else if (lower == "spinless") mode = 2;
            else {
                lua_pop(L, 1);
                return "impulse_mode must be 'directional', 'limb_whip', or 'spinless'";
            }
        } else {
            lua_pop(L, 1);
            return "impulse_mode must be a mode string or integer 0..2";
        }
        lua_pop(L, 1);
        ops.push_back({gp_key, false, false, static_cast<double>(mode)});
        return nullptr;
    };
    auto parse_sentinel_num = [&](const char* field, const char* gp_key, double lo, double hi, const char* range_msg) -> const char* {
        lua_getfield(L, 1, field);
        if (lua_isnil(L, -1)) { lua_pop(L, 1); return nullptr; }
        if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return "ragdoll tuning option must be a number"; }
        const double v = lua_tonumber(L, -1);
        lua_pop(L, 1);
        if (!std::isfinite(v) || (std::fabs(v + 1.0) > 1e-4 && (v < lo || v > hi)))
            return range_msg;
        const double norm = (std::fabs(v + 1.0) <= 1e-4) ? -1.0 : v;
        ops.push_back({gp_key, false, false, norm});
        return nullptr;
    };
    if (const char* e = parse_num("impulse_scale", "physics_ragdoll_impulse_scale", 0.0, 10.0, false)) return failure(L, e);
    if (const char* e = parse_num("horizontal_scale", "physics_ragdoll_horizontal_scale", 0.0, 10.0, false)) return failure(L, e);
    if (const char* e = parse_num("upward_lift", "physics_ragdoll_upward_lift", -20.0, 25.0, false)) return failure(L, e);
    if (const char* e = parse_num("velocity_scale", "physics_ragdoll_velocity_scale", 0.0, 5.0, false)) return failure(L, e);
    if (const char* e = parse_num("transition_scale", "physics_ragdoll_transition_scale", 0.1, 5.0, false)) return failure(L, e);
    if (const char* e = parse_num("corpse_lifetime_sec", "physics_corpse_lifetime_sec", 1.0, 3600.0, false)) return failure(L, e);
    if (const char* e = parse_num("max_dead_bodies", "physics_max_dead_bodies", 5.0, 500.0, true)) return failure(L, e);
    if (const char* e = parse_bool("instant_free_fall", "physics_ragdoll_instant_free_fall")) return failure(L, e);
    if (const char* e = parse_num("motor_stiffness", "physics_ragdoll_motor_stiffness", 0.0, 1.0, false)) return failure(L, e);
    if (const char* e = parse_bool("never_freeze", "physics_ragdoll_never_freeze")) return failure(L, e);
    if (const char* e = parse_bool("unclamp_speed", "physics_ragdoll_unclamp_speed")) return failure(L, e);
    if (const char* e = parse_num("death_launch_scale", "physics_ragdoll_death_launch_scale", 0.0, 50.0, false)) return failure(L, e);
    if (const char* e = parse_num("gravity_factor", "physics_ragdoll_gravity_factor", -5.0, 10.0, false)) return failure(L, e);
    if (const char* e = parse_num("linear_damping", "physics_ragdoll_linear_damping", -1.0, 50.0, false)) return failure(L, e);
    if (const char* e = parse_num("angular_damping", "physics_ragdoll_angular_damping", -1.0, 50.0, false)) return failure(L, e);
    if (const char* e = parse_bool("frame0_death_ragdoll", "physics_ragdoll_frame0_death")) return failure(L, e);
    if (const char* e = parse_bool("no_kill_animations", "physics_ragdoll_no_kill_animations")) return failure(L, e);
    if (const char* e = parse_bool("bypass_fatal_bleedout", "physics_ragdoll_bypass_fatal")) return failure(L, e);
    if (const char* e = parse_fx_mode("suppress_kill_slowmo", "physics_ragdoll_suppress_kill_slowmo")) return failure(L, e);
    if (const char* e = parse_fx_mode("suppress_finisher_camera", "physics_ragdoll_suppress_finisher_camera")) return failure(L, e);
    if (const char* e = parse_reduce_hit_mode("reduce_hit_reactions", "physics_ragdoll_reduce_hit_reactions")) return failure(L, e);
    if (const char* e = parse_flinch_preset("hit_flinch_preset", "physics_ragdoll_hit_flinch_preset")) return failure(L, e);
    if (const char* e = parse_num("hit_flinch_duration", "physics_ragdoll_hit_flinch_duration", 0.05, 3.0, false)) return failure(L, e);
    if (const char* e = parse_num("hit_flinch_stiffness", "physics_ragdoll_hit_flinch_stiffness", 0.0, 1.0, false)) return failure(L, e);
    if (const char* e = parse_num("hit_flinch_impulse", "physics_ragdoll_hit_flinch_impulse", 0.0, 25.0, false)) return failure(L, e);
    if (const char* e = parse_num("hit_flinch_cooldown", "physics_ragdoll_hit_flinch_cooldown", 0.05, 10.0, false)) return failure(L, e);
    if (const char* e = parse_bool("hit_flinch_enabled", "physics_ragdoll_hit_flinch_enabled")) return failure(L, e);
    if (const char* e = parse_num("heavy_hit_min_damage", "physics_ragdoll_heavy_hit_min_damage", 1.0, 100000.0, false)) return failure(L, e);
    if (const char* e = parse_num("heavy_hit_chance", "physics_ragdoll_heavy_hit_chance", 0.0, 1.0, false)) return failure(L, e);
    if (const char* e = parse_num("heavy_hit_cooldown", "physics_ragdoll_heavy_hit_cooldown", 0.2, 30.0, false)) return failure(L, e);
    if (const char* e = parse_num("heavy_hit_impulse", "physics_ragdoll_heavy_hit_impulse", 0.0, 30.0, false)) return failure(L, e);
    if (const char* e = parse_bool("heavy_hit_trips", "physics_ragdoll_heavy_hit_trips")) return failure(L, e);
    if (const char* e = parse_bump_target("sprint_bump_target", "physics_ragdoll_sprint_bump_target")) return failure(L, e);
    if (const char* e = parse_num("sprint_bump_min_speed", "physics_ragdoll_sprint_bump_min_speed", 1.0, 30.0, false)) return failure(L, e);
    if (const char* e = parse_num("sprint_bump_cooldown", "physics_ragdoll_sprint_bump_cooldown", 0.2, 30.0, false)) return failure(L, e);
    if (const char* e = parse_num("sprint_bump_impulse", "physics_ragdoll_sprint_bump_impulse", 0.0, 30.0, false)) return failure(L, e);
    if (const char* e = parse_bool("sprint_bump_trips", "physics_ragdoll_sprint_bump_trips")) return failure(L, e);
    if (const char* e = parse_num("hit_reaction_duration_scale", "physics_ragdoll_hit_react_dur", 0.0, 1.0, false)) return failure(L, e);
    if (const char* e = parse_num("hit_pushback_scale", "physics_ragdoll_hit_pushback", 0.0, 2.0, false)) return failure(L, e);
    if (const char* e = parse_finisher_mode("disable_finisher_grabs", "physics_ragdoll_disable_finishers")) return failure(L, e);
    if (const char* e = parse_num("finisher_hp_threshold", "physics_ragdoll_finisher_hp_thresh", 0.0, 0.5, false)) return failure(L, e);
    if (const char* e = parse_num("player_hitstop_scale", "physics_ragdoll_player_hitstop", 0.0, 2.0, false)) return failure(L, e);
    if (const char* e = parse_num("npc_hitstop_scale", "physics_ragdoll_npc_hitstop", 0.0, 2.0, false)) return failure(L, e);
    if (const char* e = parse_num("player_attack_anim_speed", "physics_ragdoll_player_atk_speed", 0.5, 3.0, false)) return failure(L, e);
    if (const char* e = parse_num("player_recovery_speed", "physics_ragdoll_player_rec_speed", 1.0, 3.0, false)) return failure(L, e);
    if (const char* e = parse_num("npc_hit_reaction_speed", "physics_ragdoll_npc_react_speed", 1.0, 4.0, false)) return failure(L, e);
    if (const char* e = parse_num("attack_cancel_window_scale", "physics_ragdoll_cancel_window", 0.0, 1.0, false)) return failure(L, e);
    if (const char* e = parse_bool("suppress_combat_camera_lock", "physics_ragdoll_suppress_cam_lock")) return failure(L, e);
    if (const char* e = parse_bool("suppress_forced_attack_rotation", "physics_ragdoll_suppress_atk_rot")) return failure(L, e);
    if (const char* e = parse_num("motor_tau_scale", "physics_ragdoll_motor_tau", 0.0, 5.0, false)) return failure(L, e);
    if (const char* e = parse_num("motor_damping_scale", "physics_ragdoll_motor_damping", 0.0, 5.0, false)) return failure(L, e);
    if (const char* e = parse_num("motor_max_force_scale", "physics_ragdoll_motor_max_force", 0.0, 5.0, false)) return failure(L, e);
    if (const char* e = parse_num("hierarchy_gain_scale", "physics_ragdoll_hierarchy_gain", 0.0, 5.0, false)) return failure(L, e);
    if (const char* e = parse_impulse_mode("impulse_mode", "physics_ragdoll_impulse_mode")) return failure(L, e);
    if (const char* e = parse_sentinel_num("directional_falloff", "physics_ragdoll_dir_falloff", 0.0, 1.0,
                                           "directional_falloff must be -1.0 (vanilla) or a finite number from 0.0 through 1.0"))
        return failure(L, e);
    if (const char* e = parse_sentinel_num("point_falloff", "physics_ragdoll_point_falloff", 0.0, 1.0,
                                           "point_falloff must be -1.0 (vanilla) or a finite number from 0.0 through 1.0"))
        return failure(L, e);
    if (const char* e = parse_bool("corpse_piling", "physics_ragdoll_corpse_piling")) return failure(L, e);
    if (const char* e = parse_bool("debris_hits_ragdolls", "physics_ragdoll_debris_ragdolls")) return failure(L, e);
    if (const char* e = parse_bool("debris_hits_npcs", "physics_ragdoll_debris_npcs")) return failure(L, e);
    if (const char* e = parse_bool("corpses_hit_npcs", "physics_ragdoll_corpses_npcs")) return failure(L, e);
    if (const char* e = parse_num("bowling_trip_threshold", "physics_ragdoll_bowling_thresh", 0.0, 30.0, false)) return failure(L, e);

    std::string first_err;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        for (const auto& op : ops) {
            std::string e;
            const bool ok = op.is_bool
                ? apply_gameplay_tweak_bool(s, op.key, op.bval, e)
                : apply_gameplay_tweak_num(s, op.key, op.dval, e);
            if (!ok && first_err.empty()) {
                first_err = e.empty() ? "ragdoll tuning control unavailable" : std::move(e);
            }
        }
    }
    if (!first_err.empty()) return failure(L, first_err.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int physics_get_ragdoll_never_freeze(lua_State* L) {
    return push_bool_getter(L, "get_ragdoll_never_freeze", script(L).owner.requirements.get_ragdoll_never_freeze, false);
}
int physics_set_ragdoll_never_freeze(lua_State* L) {
    return apply_tracked_bool_setter(L, "physics_ragdoll_never_freeze");
}
int physics_get_ragdoll_unclamp_speed(lua_State* L) {
    return push_bool_getter(L, "get_ragdoll_unclamp_speed", script(L).owner.requirements.get_ragdoll_unclamp_speed, false);
}
int physics_set_ragdoll_unclamp_speed(lua_State* L) {
    return apply_tracked_bool_setter(L, "physics_ragdoll_unclamp_speed");
}
int physics_get_ragdoll_death_launch_scale(lua_State* L) {
    return push_float_getter(L, "get_ragdoll_death_launch_scale", script(L).owner.requirements.get_ragdoll_death_launch_scale, 1.0f);
}
int physics_set_ragdoll_death_launch_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "physics_ragdoll_death_launch_scale", 0.0, 50.0, false,
                                    "scale must be a finite number from 0.0 through 50.0");
}
int physics_get_ragdoll_gravity_factor(lua_State* L) {
    return push_float_getter(L, "get_ragdoll_gravity_factor", script(L).owner.requirements.get_ragdoll_gravity_factor, 1.0f);
}
int physics_set_ragdoll_gravity_factor(lua_State* L) {
    return apply_tracked_num_setter(L, "physics_ragdoll_gravity_factor", -5.0, 10.0, false,
                                    "factor must be a finite number from -5.0 through 10.0");
}
int physics_get_ragdoll_linear_damping(lua_State* L) {
    return push_float_getter(L, "get_ragdoll_linear_damping", script(L).owner.requirements.get_ragdoll_linear_damping, -1.0f);
}
int physics_set_ragdoll_linear_damping(lua_State* L) {
    return apply_tracked_num_setter(L, "physics_ragdoll_linear_damping", -1.0, 50.0, false,
                                    "damping must be a finite number from -1.0 through 50.0");
}
int physics_get_ragdoll_angular_damping(lua_State* L) {
    return push_float_getter(L, "get_ragdoll_angular_damping", script(L).owner.requirements.get_ragdoll_angular_damping, -1.0f);
}
int physics_set_ragdoll_angular_damping(lua_State* L) {
    return apply_tracked_num_setter(L, "physics_ragdoll_angular_damping", -1.0, 50.0, false,
                                    "damping must be a finite number from -1.0 through 50.0");
}
int physics_apply_ragdoll_impulse(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (!s.owner.requirements.apply_ragdoll_impulse)
        return failure(L, "ragdoll impulse control unavailable");
    const int top = lua_gettop(L);
    if (top != 3 && top != 4)
        return failure(L, "apply_ragdoll_impulse expects (ix, iy, iz) or (actor_key_or_nil, ix, iy, iz)");
    uint32_t actor_key = 0;
    int arg_idx = 1;
    if (top == 4) {
        if (!lua_isnil(L, 1)) {
            if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, "actor_key must be nil or a non-negative integer");
            const double v = lua_tonumber(L, 1);
            if (!std::isfinite(v) || v != std::floor(v) || v < 0.0 || v > 4294967295.0)
                return failure(L, "actor_key must be nil or a non-negative integer");
            actor_key = static_cast<uint32_t>(v);
        }
        arg_idx = 2;
    }
    double vals[3]{};
    for (int i = 0; i < 3; ++i) {
        if (lua_type(L, arg_idx + i) != LUA_TNUMBER) return failure(L, "impulse components must be finite numbers");
        vals[i] = lua_tonumber(L, arg_idx + i);
        if (!std::isfinite(vals[i])) return failure(L, "impulse components must be finite numbers");
    }
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.apply_ragdoll_impulse(
            s.owner.requirements.user, actor_key,
            static_cast<float>(vals[0]), static_cast<float>(vals[1]), static_cast<float>(vals[2]), reason);
    }
    if (!ok) return failure(L, reason.empty() ? "failed applying ragdoll impulse" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int physics_blast_ragdolls(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (!s.owner.requirements.blast_ragdolls)
        return failure(L, "ragdoll blast control unavailable");
    const int top = lua_gettop(L);
    if (top < 5 || top > 6)
        return failure(L, "blast_ragdolls expects (cx, cy, cz, radius, strength [, upward])");
    double nums[5]{};
    for (int i = 0; i < 5; ++i) {
        if (lua_type(L, i + 1) != LUA_TNUMBER) return failure(L, "blast parameters must be finite numbers");
        nums[i] = lua_tonumber(L, i + 1);
        if (!std::isfinite(nums[i])) return failure(L, "blast parameters must be finite numbers");
    }
    if (nums[3] <= 0.0 || nums[3] > 100000.0)
        return failure(L, "radius must be a positive finite number");
    double upward = 0.0;
    if (top == 6 && !lua_isnil(L, 6)) {
        if (lua_type(L, 6) != LUA_TNUMBER) return failure(L, "upward impulse must be a finite number");
        upward = lua_tonumber(L, 6);
        if (!std::isfinite(upward)) return failure(L, "upward impulse must be a finite number");
    }
    uint32_t applied = 0;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.blast_ragdolls(
            s.owner.requirements.user,
            static_cast<float>(nums[0]), static_cast<float>(nums[1]), static_cast<float>(nums[2]),
            static_cast<float>(nums[3]), static_cast<float>(nums[4]), static_cast<float>(upward),
            applied, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "failed blasting ragdolls" : reason.c_str());
    lua_pushinteger(L, static_cast<lua_Integer>(applied));
    return 1;
}
int physics_trigger_fall(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (!s.owner.requirements.trigger_living_fall)
        return failure(L, "living fall control unavailable");
    const int top = lua_gettop(L);
    if (top > 2) return failure(L, "trigger_fall expects ([actor_key_or_nil [, options]])");
    uint32_t actor_key = 0;
    int opts_idx = 0;
    if (top >= 1 && !lua_isnil(L, 1)) {
        if (lua_type(L, 1) == LUA_TTABLE && top == 1) {
            opts_idx = 1;
        } else if (lua_type(L, 1) == LUA_TNUMBER) {
            const double v = lua_tonumber(L, 1);
            if (!std::isfinite(v) || v != std::floor(v) || v < 0.0 || v > 4294967295.0)
                return failure(L, "actor_key must be nil or a non-negative integer");
            actor_key = static_cast<uint32_t>(v);
        } else {
            return failure(L, "actor_key must be nil, a non-negative integer, or an options table");
        }
    }
    if (top == 2 && !lua_isnil(L, 2)) {
        if (opts_idx != 0 || lua_type(L, 2) != LUA_TTABLE)
            return failure(L, "trigger_fall options must be a table");
        opts_idx = 2;
    }
    float ix = 0.0f, iy = 0.0f, iz = 0.0f;
    bool cliff_fall = true;
    if (opts_idx != 0) {
        auto read_opt_f = [&](const char* key, float& dst) -> const char* {
            lua_getfield(L, opts_idx, key);
            if (lua_isnil(L, -1)) { lua_pop(L, 1); return nullptr; }
            if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return "fall impulse must be a number"; }
            const double v = lua_tonumber(L, -1);
            lua_pop(L, 1);
            if (!std::isfinite(v) || v < -5000.0 || v > 5000.0) return "fall impulse out of range";
            dst = static_cast<float>(v);
            return nullptr;
        };
        if (const char* e = read_opt_f("ix", ix)) return failure(L, e);
        if (const char* e = read_opt_f("iy", iy)) return failure(L, e);
        if (const char* e = read_opt_f("iz", iz)) return failure(L, e);
        lua_getfield(L, opts_idx, "cliff_fall");
        if (!lua_isnil(L, -1)) {
            if (lua_type(L, -1) != LUA_TBOOLEAN) { lua_pop(L, 1); return failure(L, "cliff_fall must be a boolean"); }
            cliff_fall = (lua_toboolean(L, -1) != 0);
        }
        lua_pop(L, 1);
        lua_getfield(L, opts_idx, "impulse");
        if (!lua_isnil(L, -1)) {
            if (lua_type(L, -1) != LUA_TTABLE) { lua_pop(L, 1); return failure(L, "impulse must be a table"); }
            const int itbl = lua_gettop(L);
            auto read_vec = [&](const char* k, int idx, float& dst) -> const char* {
                lua_getfield(L, itbl, k);
                if (lua_isnil(L, -1)) {
                    lua_pop(L, 1);
                    lua_rawgeti(L, itbl, idx);
                }
                if (lua_isnil(L, -1)) { lua_pop(L, 1); return nullptr; }
                if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return "impulse components must be numbers"; }
                const double v = lua_tonumber(L, -1);
                lua_pop(L, 1);
                if (!std::isfinite(v) || v < -5000.0 || v > 5000.0) return "impulse component out of range";
                dst = static_cast<float>(v);
                return nullptr;
            };
            if (const char* e = read_vec("x", 1, ix)) { lua_pop(L, 1); return failure(L, e); }
            if (const char* e = read_vec("y", 2, iy)) { lua_pop(L, 1); return failure(L, e); }
            if (const char* e = read_vec("z", 3, iz)) { lua_pop(L, 1); return failure(L, e); }
        }
        lua_pop(L, 1);
    }
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.trigger_living_fall(
            s.owner.requirements.user, actor_key, ix, iy, iz, cliff_fall, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "failed triggering living fall" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int physics_get_destruction_fragility(lua_State* L) {
    return push_int_getter(L, "get_destruction_fragility", script(L).owner.requirements.get_destruction_fragility, 0);
}
int physics_set_destruction_fragility(lua_State* L) {
    return apply_tracked_num_setter(L, "physics_destruction_fragility", 0.0, 10.0, true,
                                    "fragility must be an integer from 0 through 10");
}
int physics_get_destruction_easy_shatter(lua_State* L) {
    return push_bool_getter(L, "get_destruction_easy_shatter", script(L).owner.requirements.get_destruction_easy_shatter, false);
}
int physics_set_destruction_easy_shatter(lua_State* L) {
    return apply_tracked_bool_setter(L, "physics_destruction_easy_shatter");
}
int physics_get_destruction_contact_break_scale(lua_State* L) {
    return push_float_getter(L, "get_destruction_contact_break_scale", script(L).owner.requirements.get_destruction_contact_break_scale, 1.0f);
}
int physics_set_destruction_contact_break_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "physics_destruction_contact_scale", 0.05, 20.0, false,
                                    "scale must be a finite number from 0.05 through 20.0");
}
int physics_get_destruction_debris_scatter_scale(lua_State* L) {
    return push_float_getter(L, "get_destruction_debris_scatter_scale", script(L).owner.requirements.get_destruction_debris_scatter_scale, 1.0f);
}
int physics_set_destruction_debris_scatter_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "physics_destruction_scatter_scale", 0.0, 10.0, false,
                                    "scale must be a finite number from 0.0 through 10.0");
}
int physics_get_destruction_debris_gravity_factor(lua_State* L) {
    return push_float_getter(L, "get_destruction_debris_gravity_factor", script(L).owner.requirements.get_destruction_debris_gravity_factor, 1.0f);
}
int physics_set_destruction_debris_gravity_factor(lua_State* L) {
    return apply_tracked_num_setter(L, "physics_destruction_debris_gravity", -5.0, 10.0, false,
                                    "factor must be a finite number from -5.0 through 10.0");
}
int physics_get_destruction_debris_linear_damping(lua_State* L) {
    return push_float_getter(L, "get_destruction_debris_linear_damping", script(L).owner.requirements.get_destruction_debris_linear_damping, -1.0f);
}
int physics_set_destruction_debris_linear_damping(lua_State* L) {
    return apply_tracked_num_setter(L, "physics_destruction_debris_lin_damp", -1.0, 50.0, false,
                                    "damping must be a finite number from -1.0 through 50.0");
}
int physics_get_destruction_debris_angular_damping(lua_State* L) {
    return push_float_getter(L, "get_destruction_debris_angular_damping", script(L).owner.requirements.get_destruction_debris_angular_damping, -1.0f);
}
int physics_set_destruction_debris_angular_damping(lua_State* L) {
    return apply_tracked_num_setter(L, "physics_destruction_debris_ang_damp", -1.0, 50.0, false,
                                    "damping must be a finite number from -1.0 through 50.0");
}
int physics_get_destruction_debris_mass(lua_State* L) {
    return push_float_getter(L, "get_destruction_debris_mass", script(L).owner.requirements.get_destruction_debris_mass, -1.0f);
}
int physics_set_destruction_debris_mass(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_gettop(L) == 1 && lua_type(L, 1) == LUA_TNUMBER) {
        const double v = lua_tonumber(L, 1);
        if (!std::isfinite(v) || (std::fabs(v + 1.0) > 1e-4 && (v < 0.5 || v > 500.0)))
            return failure(L, "debris_mass must be -1.0 (vanilla) or a finite number from 0.5 through 500.0");
    }
    return apply_tracked_num_setter(L, "physics_destruction_debris_mass", -1.0, 500.0, false,
                                    "debris_mass must be -1.0 (vanilla) or a finite number from 0.5 through 500.0");
}
int physics_wake_area(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (!s.owner.requirements.wake_physics_area)
        return failure(L, "physics area wake unavailable");
    const int top = lua_gettop(L);
    bool has_center = false;
    double cx = 0.0, cy = 0.0, cz = 0.0, radius = 12.0;
    if (top == 0) {
        has_center = false;
    } else if (top == 1) {
        if (!lua_isnil(L, 1)) {
            if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, "radius must be a finite number");
            radius = lua_tonumber(L, 1);
            if (!std::isfinite(radius) || radius < 0.5 || radius > 200.0)
                return failure(L, "radius must be a finite number from 0.5 through 200.0");
        }
    } else if (top == 3 || top == 4) {
        has_center = true;
        double xyz[3]{};
        for (int i = 0; i < 3; ++i) {
            if (lua_type(L, i + 1) != LUA_TNUMBER) return failure(L, "center coordinates must be finite numbers");
            xyz[i] = lua_tonumber(L, i + 1);
            if (!std::isfinite(xyz[i])) return failure(L, "center coordinates must be finite numbers");
        }
        cx = xyz[0]; cy = xyz[1]; cz = xyz[2];
        if (top == 4 && !lua_isnil(L, 4)) {
            if (lua_type(L, 4) != LUA_TNUMBER) return failure(L, "radius must be a finite number");
            radius = lua_tonumber(L, 4);
            if (!std::isfinite(radius) || radius < 0.5 || radius > 200.0)
                return failure(L, "radius must be a finite number from 0.5 through 200.0");
        }
    } else {
        return failure(L, "wake_area expects ([radius]) or (x, y, z [, radius])");
    }
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.wake_physics_area(
            s.owner.requirements.user, has_center,
            static_cast<float>(cx), static_cast<float>(cy), static_cast<float>(cz),
            static_cast<float>(radius), reason);
    }
    if (!ok) return failure(L, reason.empty() ? "failed waking physics area" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int physics_get_world_gravity_scale(lua_State* L) {
    return push_float_getter(L, "get_world_gravity_scale", script(L).owner.requirements.get_world_gravity_scale, 1.0f);
}
int physics_set_world_gravity_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "physics_world_gravity_scale", 0.0, 5.0, false,
                                    "scale must be a finite number from 0.0 through 5.0");
}
int apply_tracked_sentinel_num_setter(lua_State* L, const char* gp_key, double lo, double hi, const char* msg) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_gettop(L) != 1 || lua_type(L, 1) != LUA_TNUMBER)
        return failure(L, msg);
    const double v = lua_tonumber(L, 1);
    if (!std::isfinite(v) || (std::fabs(v + 1.0) > 1e-4 && (v < lo || v > hi)))
        return failure(L, msg);
    const double norm = (std::fabs(v + 1.0) <= 1e-4) ? -1.0 : v;
    std::string err;
    if (!apply_gameplay_tweak_num(s, gp_key, norm, err))
        return failure(L, err.empty() ? "physics control unavailable" : err.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int physics_get_destruction_damage_scale(lua_State* L) {
    return push_float_getter(L, "get_destruction_damage_scale", script(L).owner.requirements.get_destruction_damage_scale, 1.0f);
}
int physics_set_destruction_damage_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "physics_destruction_damage_scale", 0.1, 100.0, false,
                                    "scale must be a finite number from 0.1 through 100.0");
}
int physics_get_destruction_one_hit_destroy(lua_State* L) {
    return push_bool_getter(L, "get_destruction_one_hit_destroy", script(L).owner.requirements.get_destruction_one_hit_destroy, false);
}
int physics_set_destruction_one_hit_destroy(lua_State* L) {
    return apply_tracked_bool_setter(L, "physics_destruction_one_hit");
}
int physics_get_destruction_chain_reaction_scale(lua_State* L) {
    return push_float_getter(L, "get_destruction_chain_reaction_scale", script(L).owner.requirements.get_destruction_chain_reaction_scale, 1.0f);
}
int physics_set_destruction_chain_reaction_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "physics_destruction_chain_scale", 0.1, 20.0, false,
                                    "scale must be a finite number from 0.1 through 20.0");
}
int physics_get_destruction_debris_no_cull(lua_State* L) {
    return push_bool_getter(L, "get_destruction_debris_no_cull", script(L).owner.requirements.get_destruction_debris_no_cull, false);
}
int physics_set_destruction_debris_no_cull(lua_State* L) {
    return apply_tracked_bool_setter(L, "physics_destruction_debris_no_cull");
}
int physics_get_destruction_debris_restitution(lua_State* L) {
    return push_float_getter(L, "get_destruction_debris_restitution", script(L).owner.requirements.get_destruction_debris_restitution, -1.0f);
}
int physics_set_destruction_debris_restitution(lua_State* L) {
    return apply_tracked_sentinel_num_setter(L, "physics_destruction_debris_restit", 0.0, 0.98,
                                             "debris_restitution must be -1.0 (vanilla) or a finite number from 0.0 through 0.98");
}
int physics_get_destruction_debris_friction(lua_State* L) {
    return push_float_getter(L, "get_destruction_debris_friction", script(L).owner.requirements.get_destruction_debris_friction, -1.0f);
}
int physics_set_destruction_debris_friction(lua_State* L) {
    return apply_tracked_sentinel_num_setter(L, "physics_destruction_debris_friction", 0.0, 4.0,
                                             "debris_friction must be -1.0 (vanilla) or a finite number from 0.0 through 4.0");
}
int physics_get_destruction_debris_max_linear_speed(lua_State* L) {
    return push_float_getter(L, "get_destruction_debris_max_linear_speed", script(L).owner.requirements.get_destruction_debris_max_linear_speed, -1.0f);
}
int physics_set_destruction_debris_max_linear_speed(lua_State* L) {
    return apply_tracked_sentinel_num_setter(L, "physics_destruction_debris_max_lin", 1.0, 500.0,
                                             "debris_max_linear_speed must be -1.0 (vanilla) or a finite number from 1.0 through 500.0");
}
int physics_get_destruction_debris_max_angular_speed(lua_State* L) {
    return push_float_getter(L, "get_destruction_debris_max_angular_speed", script(L).owner.requirements.get_destruction_debris_max_angular_speed, -1.0f);
}
int physics_set_destruction_debris_max_angular_speed(lua_State* L) {
    return apply_tracked_sentinel_num_setter(L, "physics_destruction_debris_max_ang", 1.0, 500.0,
                                             "debris_max_angular_speed must be -1.0 (vanilla) or a finite number from 1.0 through 500.0");
}
int physics_get_destruction_debris_density(lua_State* L) {
    return push_float_getter(L, "get_destruction_debris_density", script(L).owner.requirements.get_destruction_debris_density, -1.0f);
}
int physics_set_destruction_debris_density(lua_State* L) {
    return apply_tracked_sentinel_num_setter(L, "physics_destruction_debris_density", 0.01, 100.0,
                                             "debris_density must be -1.0 (vanilla) or a finite number from 0.01 through 100.0");
}
int physics_get_destruction_unlock_disabled(lua_State* L) {
    return push_int_getter(L, "get_destruction_unlock_disabled", script(L).owner.requirements.get_destruction_unlock_disabled, 0);
}
int physics_set_destruction_unlock_disabled(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_gettop(L) != 1)
        return failure(L, "set_destruction_unlock_disabled takes one argument (0..2 or mode string)");
    int32_t mode = 0;
    if (lua_type(L, 1) == LUA_TNUMBER) {
        const double v = lua_tonumber(L, 1);
        if (!std::isfinite(v) || v != std::floor(v) || v < 0.0 || v > 2.0)
            return failure(L, "unlock_disabled_destructibles must be an integer 0..2 or 'off'/'safe_world_props'/'all_fractured_sandbox'");
        mode = static_cast<int32_t>(v);
    } else if (lua_type(L, 1) == LUA_TSTRING) {
        std::size_t len = 0;
        const char* raw = lua_tolstring(L, 1, &len);
        std::string lower(raw ? raw : "", len);
        for (char& ch : lower) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (lower == "off" || lower == "0") mode = 0;
        else if (lower == "safe_world_props" || lower == "1") mode = 1;
        else if (lower == "all_fractured_sandbox" || lower == "2") mode = 2;
        else
            return failure(L, "unlock_disabled_destructibles must be 'off', 'safe_world_props', 'all_fractured_sandbox', or integer 0..2");
    } else {
        return failure(L, "unlock_disabled_destructibles must be an integer 0..2 or mode string");
    }
    std::string err;
    if (!apply_gameplay_tweak_num(s, "physics_destruction_unlock_disabled", static_cast<double>(mode), err))
        return failure(L, err.empty() ? "destruction control unavailable" : err.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int physics_get_air_density(lua_State* L) {
    return push_float_getter(L, "get_air_density", script(L).owner.requirements.get_air_density, -1.0f);
}
int physics_set_air_density(lua_State* L) {
    return apply_tracked_sentinel_num_setter(L, "physics_air_density", 0.0, 20.0,
                                             "air_density must be -1.0 (vanilla) or a finite number from 0.0 through 20.0");
}
int physics_break_radius(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (!s.owner.requirements.break_radius)
        return failure(L, "radial destruction control unavailable");
    const int top = lua_gettop(L);
    bool has_center = false;
    double cx = 0.0, cy = 0.0, cz = 0.0, radius = 12.0;
    int32_t attack_level = 10;
    auto read_rad = [&](int idx) -> const char* {
        if (lua_isnoneornil(L, idx)) return nullptr;
        if (lua_type(L, idx) != LUA_TNUMBER) return "radius must be a finite number";
        radius = lua_tonumber(L, idx);
        if (!std::isfinite(radius) || radius < 0.5 || radius > 50.0)
            return "radius must be a finite number from 0.5 through 50.0";
        return nullptr;
    };
    auto read_lvl = [&](int idx) -> const char* {
        if (lua_isnoneornil(L, idx)) return nullptr;
        if (lua_type(L, idx) != LUA_TNUMBER) return "attack_level must be an integer from 1 through 10";
        const double v = lua_tonumber(L, idx);
        if (!std::isfinite(v) || v != std::floor(v) || v < 1.0 || v > 10.0)
            return "attack_level must be an integer from 1 through 10";
        attack_level = static_cast<int32_t>(v);
        return nullptr;
    };
    if (top <= 2) {
        has_center = false;
        if (top >= 1) { if (const char* e = read_rad(1)) return failure(L, e); }
        if (top >= 2) { if (const char* e = read_lvl(2)) return failure(L, e); }
    } else if (top == 4 || top == 5) {
        has_center = true;
        double xyz[3]{};
        for (int i = 0; i < 3; ++i) {
            if (lua_type(L, i + 1) != LUA_TNUMBER) return failure(L, "center coordinates must be finite numbers");
            xyz[i] = lua_tonumber(L, i + 1);
            if (!std::isfinite(xyz[i])) return failure(L, "center coordinates must be finite numbers");
        }
        cx = xyz[0]; cy = xyz[1]; cz = xyz[2];
        if (const char* e = read_rad(4)) return failure(L, e);
        if (top == 5) { if (const char* e = read_lvl(5)) return failure(L, e); }
    } else {
        return failure(L, "break_radius expects ([radius [, attack_level]]) or (x, y, z, radius [, attack_level])");
    }
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.break_radius(
            s.owner.requirements.user, has_center,
            static_cast<float>(cx), static_cast<float>(cy), static_cast<float>(cz),
            static_cast<float>(radius), attack_level, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "failed triggering radial destruction" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int physics_blast_bodies(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (!s.owner.requirements.blast_bodies)
        return failure(L, "body blast control unavailable");
    const int top = lua_gettop(L);
    bool has_center = false;
    double cx = 0.0, cy = 0.0, cz = 0.0;
    double radius = 16.0, strength = 18.0;
    double upward = 0.35, max_vel = 45.0;
    bool affect_debris = true, affect_ragdolls = true;
    int opts_idx = 0;
    auto read_rad = [&](int idx) -> const char* {
        if (lua_isnoneornil(L, idx)) return nullptr;
        if (lua_type(L, idx) != LUA_TNUMBER) return "radius must be a finite number";
        radius = lua_tonumber(L, idx);
        if (!std::isfinite(radius) || radius < 0.5 || radius > 100.0)
            return "radius must be a finite number from 0.5 through 100.0";
        return nullptr;
    };
    auto read_str = [&](int idx) -> const char* {
        if (lua_isnoneornil(L, idx)) return nullptr;
        if (lua_type(L, idx) != LUA_TNUMBER) return "strength must be a finite number";
        strength = lua_tonumber(L, idx);
        if (!std::isfinite(strength) || strength < 0.0 || strength > 200.0)
            return "strength must be a finite number from 0.0 through 200.0";
        return nullptr;
    };
    if (top <= 3) {
        has_center = false;
        if (top == 1 && lua_type(L, 1) == LUA_TTABLE) {
            opts_idx = 1;
        } else {
            if (top >= 1) { if (const char* e = read_rad(1)) return failure(L, e); }
            if (top == 2 && lua_type(L, 2) == LUA_TTABLE) {
                opts_idx = 2;
            } else {
                if (top >= 2) { if (const char* e = read_str(2)) return failure(L, e); }
                if (top == 3 && !lua_isnil(L, 3)) {
                    if (lua_type(L, 3) != LUA_TTABLE) return failure(L, "blast_bodies opts must be a table");
                    opts_idx = 3;
                }
            }
        }
    } else if (top == 5 || top == 6) {
        has_center = true;
        double xyz[3]{};
        for (int i = 0; i < 3; ++i) {
            if (lua_type(L, i + 1) != LUA_TNUMBER) return failure(L, "center coordinates must be finite numbers");
            xyz[i] = lua_tonumber(L, i + 1);
            if (!std::isfinite(xyz[i])) return failure(L, "center coordinates must be finite numbers");
        }
        cx = xyz[0]; cy = xyz[1]; cz = xyz[2];
        if (const char* e = read_rad(4)) return failure(L, e);
        if (const char* e = read_str(5)) return failure(L, e);
        if (top == 6 && !lua_isnil(L, 6)) {
            if (lua_type(L, 6) != LUA_TTABLE) return failure(L, "blast_bodies opts must be a table");
            opts_idx = 6;
        }
    } else {
        return failure(L, "blast_bodies expects ([radius [, strength [, opts]]]) or (x, y, z, radius, strength [, opts])");
    }
    if (opts_idx != 0) {
        lua_getfield(L, opts_idx, "upward");
        if (!lua_isnil(L, -1)) {
            if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return failure(L, "upward must be a finite number"); }
            upward = lua_tonumber(L, -1);
            if (!std::isfinite(upward) || upward < -100.0 || upward > 150.0) { lua_pop(L, 1); return failure(L, "upward must be from -100.0 through 150.0"); }
        }
        lua_pop(L, 1);
        lua_getfield(L, opts_idx, "max_vel");
        if (!lua_isnil(L, -1)) {
            if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return failure(L, "max_vel must be a finite number"); }
            max_vel = lua_tonumber(L, -1);
            if (!std::isfinite(max_vel) || max_vel < 1.0 || max_vel > 500.0) { lua_pop(L, 1); return failure(L, "max_vel must be from 1.0 through 500.0"); }
        }
        lua_pop(L, 1);
        lua_getfield(L, opts_idx, "affect_debris");
        if (!lua_isnil(L, -1)) {
            if (lua_type(L, -1) != LUA_TBOOLEAN) { lua_pop(L, 1); return failure(L, "affect_debris must be a boolean"); }
            affect_debris = (lua_toboolean(L, -1) != 0);
        }
        lua_pop(L, 1);
        lua_getfield(L, opts_idx, "affect_ragdolls");
        if (!lua_isnil(L, -1)) {
            if (lua_type(L, -1) != LUA_TBOOLEAN) { lua_pop(L, 1); return failure(L, "affect_ragdolls must be a boolean"); }
            affect_ragdolls = (lua_toboolean(L, -1) != 0);
        }
        lua_pop(L, 1);
    }
    uint32_t count = 0;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.blast_bodies(
            s.owner.requirements.user, has_center,
            static_cast<float>(cx), static_cast<float>(cy), static_cast<float>(cz),
            static_cast<float>(radius), static_cast<float>(strength),
            static_cast<float>(upward), static_cast<float>(max_vel),
            affect_debris, affect_ragdolls, count, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "failed blasting physics bodies" : reason.c_str());
    lua_pushinteger(L, static_cast<lua_Integer>(count));
    return 1;
}
int physics_vortex_step(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (!s.owner.requirements.vortex_step)
        return failure(L, "vortex control unavailable");
    const int top = lua_gettop(L);
    bool has_center = false;
    double cx = 0.0, cy = 0.0, cz = 0.0;
    double radius = 16.0, pull = 14.0, swirl = 18.0, lift = 4.0, max_vel = 40.0;
    int opts_idx = 0;
    auto read_num = [&](int idx, double& dst, double lo, double hi, const char* msg) -> const char* {
        if (lua_isnoneornil(L, idx)) return nullptr;
        if (lua_type(L, idx) != LUA_TNUMBER) return msg;
        const double v = lua_tonumber(L, idx);
        if (!std::isfinite(v) || v < lo || v > hi) return msg;
        dst = v;
        return nullptr;
    };
    if (top <= 5) {
        has_center = false;
        if (top >= 1) { if (const char* e = read_num(1, radius, 0.5, 100.0, "radius must be a finite number from 0.5 through 100.0")) return failure(L, e); }
        if (top >= 2) { if (const char* e = read_num(2, pull, -100.0, 200.0, "pull must be a finite number from -100.0 through 200.0")) return failure(L, e); }
        if (top >= 3) { if (const char* e = read_num(3, swirl, -200.0, 200.0, "swirl must be a finite number from -200.0 through 200.0")) return failure(L, e); }
        if (top >= 4) { if (const char* e = read_num(4, lift, -100.0, 200.0, "lift must be a finite number from -100.0 through 200.0")) return failure(L, e); }
        if (top == 5 && !lua_isnil(L, 5)) {
            if (lua_type(L, 5) != LUA_TTABLE) return failure(L, "vortex_step opts must be a table");
            opts_idx = 5;
        }
    } else if (top == 7 || top == 8) {
        has_center = true;
        double xyz[3]{};
        for (int i = 0; i < 3; ++i) {
            if (lua_type(L, i + 1) != LUA_TNUMBER) return failure(L, "center coordinates must be finite numbers");
            xyz[i] = lua_tonumber(L, i + 1);
            if (!std::isfinite(xyz[i])) return failure(L, "center coordinates must be finite numbers");
        }
        cx = xyz[0]; cy = xyz[1]; cz = xyz[2];
        if (const char* e = read_num(4, radius, 0.5, 100.0, "radius must be a finite number from 0.5 through 100.0")) return failure(L, e);
        if (const char* e = read_num(5, pull, -100.0, 200.0, "pull must be a finite number from -100.0 through 200.0")) return failure(L, e);
        if (const char* e = read_num(6, swirl, -200.0, 200.0, "swirl must be a finite number from -200.0 through 200.0")) return failure(L, e);
        if (const char* e = read_num(7, lift, -100.0, 200.0, "lift must be a finite number from -100.0 through 200.0")) return failure(L, e);
        if (top == 8 && !lua_isnil(L, 8)) {
            if (lua_type(L, 8) != LUA_TTABLE) return failure(L, "vortex_step opts must be a table");
            opts_idx = 8;
        }
    } else {
        return failure(L, "vortex_step expects ([radius [, pull [, swirl [, lift [, opts]]]]]) or (x, y, z, radius, pull, swirl, lift [, opts])");
    }
    if (opts_idx != 0) {
        lua_getfield(L, opts_idx, "max_vel");
        if (!lua_isnil(L, -1)) {
            if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return failure(L, "max_vel must be a finite number"); }
            max_vel = lua_tonumber(L, -1);
            if (!std::isfinite(max_vel) || max_vel < 1.0 || max_vel > 500.0) { lua_pop(L, 1); return failure(L, "max_vel must be from 1.0 through 500.0"); }
        }
        lua_pop(L, 1);
    }
    uint32_t count = 0;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.vortex_step(
            s.owner.requirements.user, has_center,
            static_cast<float>(cx), static_cast<float>(cy), static_cast<float>(cz),
            static_cast<float>(radius), static_cast<float>(pull),
            static_cast<float>(swirl), static_cast<float>(lift),
            static_cast<float>(max_vel), count, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "failed stepping physics vortex" : reason.c_str());
    lua_pushinteger(L, static_cast<lua_Integer>(count));
    return 1;
}
int physics_antigrav_pulse(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (!s.owner.requirements.antigrav_pulse)
        return failure(L, "antigrav pulse control unavailable");
    const int top = lua_gettop(L);
    bool has_center = false;
    double cx = 0.0, cy = 0.0, cz = 0.0;
    double radius = 16.0, lift_vel = 6.0, duration_sec = 4.0, spin_vel = 1.5;
    auto read_num = [&](int idx, double& dst, double lo, double hi, const char* msg) -> const char* {
        if (lua_isnoneornil(L, idx)) return nullptr;
        if (lua_type(L, idx) != LUA_TNUMBER) return msg;
        const double v = lua_tonumber(L, idx);
        if (!std::isfinite(v) || v < lo || v > hi) return msg;
        dst = v;
        return nullptr;
    };
    if (top <= 4) {
        has_center = false;
        if (top >= 1) { if (const char* e = read_num(1, radius, 0.5, 100.0, "radius must be a finite number from 0.5 through 100.0")) return failure(L, e); }
        if (top >= 2) { if (const char* e = read_num(2, lift_vel, -100.0, 100.0, "lift_vel must be a finite number from -100.0 through 100.0")) return failure(L, e); }
        if (top >= 3) { if (const char* e = read_num(3, duration_sec, 0.1, 60.0, "duration_sec must be a finite number from 0.1 through 60.0")) return failure(L, e); }
        if (top >= 4) { if (const char* e = read_num(4, spin_vel, -50.0, 50.0, "spin_vel must be a finite number from -50.0 through 50.0")) return failure(L, e); }
    } else if (top == 6 || top == 7) {
        has_center = true;
        double xyz[3]{};
        for (int i = 0; i < 3; ++i) {
            if (lua_type(L, i + 1) != LUA_TNUMBER) return failure(L, "center coordinates must be finite numbers");
            xyz[i] = lua_tonumber(L, i + 1);
            if (!std::isfinite(xyz[i])) return failure(L, "center coordinates must be finite numbers");
        }
        cx = xyz[0]; cy = xyz[1]; cz = xyz[2];
        if (const char* e = read_num(4, radius, 0.5, 100.0, "radius must be a finite number from 0.5 through 100.0")) return failure(L, e);
        if (const char* e = read_num(5, lift_vel, -100.0, 100.0, "lift_vel must be a finite number from -100.0 through 100.0")) return failure(L, e);
        if (const char* e = read_num(6, duration_sec, 0.1, 60.0, "duration_sec must be a finite number from 0.1 through 60.0")) return failure(L, e);
        if (top == 7) { if (const char* e = read_num(7, spin_vel, -50.0, 50.0, "spin_vel must be a finite number from -50.0 through 50.0")) return failure(L, e); }
    } else {
        return failure(L, "antigrav_pulse expects ([radius [, lift_vel [, duration_sec [, spin_vel]]]]) or (x, y, z, radius, lift_vel, duration_sec [, spin_vel])");
    }
    uint32_t count = 0;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.antigrav_pulse(
            s.owner.requirements.user, has_center,
            static_cast<float>(cx), static_cast<float>(cy), static_cast<float>(cz),
            static_cast<float>(radius), static_cast<float>(lift_vel),
            static_cast<float>(duration_sec), static_cast<float>(spin_vel),
            count, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "failed triggering antigrav pulse" : reason.c_str());
    lua_pushinteger(L, static_cast<lua_Integer>(count));
    return 1;
}
int physics_apply_bone_impulse(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (!s.owner.requirements.apply_bone_impulse)
        return failure(L, "bone impulse control unavailable");
    const int top = lua_gettop(L);
    if (top != 6 && top != 7)
        return failure(L, "apply_bone_impulse expects (actor_key_or_nil, bone_name_or_xyz, dx, dy, dz, mag [, opts])");
    uint32_t actor_key = 0;
    if (!lua_isnil(L, 1)) {
        if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, "actor_key must be nil or a non-negative integer");
        const double v = lua_tonumber(L, 1);
        if (!std::isfinite(v) || v != std::floor(v) || v < 0.0 || v > 4294967295.0)
            return failure(L, "actor_key must be nil or a non-negative integer");
        actor_key = static_cast<uint32_t>(v);
    }
    std::string bone_name;
    bool has_world_point = false;
    double px = 0.0, py = 0.0, pz = 0.0;
    if (lua_type(L, 2) == LUA_TSTRING) {
        std::size_t len = 0;
        const char* raw = lua_tolstring(L, 2, &len);
        if (!raw || len == 0 || len > 128) return failure(L, "bone_name must be a non-empty string");
        bone_name.assign(raw, len);
    } else if (lua_type(L, 2) == LUA_TTABLE) {
        has_world_point = true;
        auto read_pt = [&](const char* k, int idx, double& dst) -> bool {
            lua_getfield(L, 2, k);
            if (lua_isnil(L, -1)) {
                lua_pop(L, 1);
                lua_rawgeti(L, 2, idx);
            }
            if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return false; }
            const double v = lua_tonumber(L, -1);
            lua_pop(L, 1);
            if (!std::isfinite(v)) return false;
            dst = v;
            return true;
        };
        if (!read_pt("x", 1, px) || !read_pt("y", 2, py) || !read_pt("z", 3, pz))
            return failure(L, "world point table must contain finite x, y, z (or [1], [2], [3]) numbers");
    } else {
        return failure(L, "bone_name_or_xyz must be a bone name string or {x, y, z} table");
    }
    double dir[3]{};
    for (int i = 0; i < 3; ++i) {
        if (lua_type(L, 3 + i) != LUA_TNUMBER) return failure(L, "direction components must be finite numbers");
        dir[i] = lua_tonumber(L, 3 + i);
        if (!std::isfinite(dir[i])) return failure(L, "direction components must be finite numbers");
    }
    if (lua_type(L, 6) != LUA_TNUMBER) return failure(L, "magnitude must be a finite number from 0.0 through 500.0");
    const double mag = lua_tonumber(L, 6);
    if (!std::isfinite(mag) || mag < 0.0 || mag > 500.0)
        return failure(L, "magnitude must be a finite number from 0.0 through 500.0");
    bool spinless = false;
    if (top == 7 && !lua_isnil(L, 7)) {
        if (lua_type(L, 7) == LUA_TBOOLEAN) {
            spinless = (lua_toboolean(L, 7) != 0);
        } else if (lua_type(L, 7) == LUA_TTABLE) {
            lua_getfield(L, 7, "spinless");
            if (!lua_isnil(L, -1)) {
                if (lua_type(L, -1) != LUA_TBOOLEAN) { lua_pop(L, 1); return failure(L, "spinless must be a boolean"); }
                spinless = (lua_toboolean(L, -1) != 0);
            }
            lua_pop(L, 1);
        } else {
            return failure(L, "apply_bone_impulse opts must be a table or boolean");
        }
    }
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.apply_bone_impulse(
            s.owner.requirements.user, actor_key, bone_name, has_world_point,
            static_cast<float>(px), static_cast<float>(py), static_cast<float>(pz),
            static_cast<float>(dir[0]), static_cast<float>(dir[1]), static_cast<float>(dir[2]),
            static_cast<float>(mag), spinless, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "failed applying bone impulse" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int physics_reset(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_gettop(L) != 0) return failure(L, "reset takes no arguments");
    static constexpr const char* kPhysKeys[] = {
        "physics_destruction_persistent", "physics_destruction_full_physics",
        "physics_destruction_lifetime_scale", "physics_destruction_max_pieces",
        "physics_debris_fade_scale", "physics_destruction_distance_scale",
        "physics_destruction_fragility", "physics_destruction_easy_shatter",
        "physics_destruction_contact_scale", "physics_destruction_scatter_scale",
        "physics_destruction_debris_gravity", "physics_destruction_debris_lin_damp",
        "physics_destruction_debris_ang_damp", "physics_destruction_debris_mass",
        "physics_destruction_damage_scale", "physics_destruction_one_hit",
        "physics_destruction_chain_scale", "physics_destruction_debris_no_cull",
        "physics_destruction_debris_restit", "physics_destruction_debris_friction",
        "physics_destruction_debris_max_lin", "physics_destruction_debris_max_ang",
        "physics_destruction_debris_density", "physics_destruction_unlock_disabled",
        "physics_air_density",
        "physics_world_gravity_scale",
        "physics_npc_collision",
        "physics_ragdoll_impulse_scale", "physics_ragdoll_horizontal_scale",
        "physics_ragdoll_upward_lift", "physics_ragdoll_velocity_scale",
        "physics_ragdoll_transition_scale", "physics_corpse_lifetime_sec",
        "physics_max_dead_bodies", "physics_ragdoll_instant_free_fall",
        "physics_ragdoll_motor_stiffness", "physics_ragdoll_never_freeze",
        "physics_ragdoll_unclamp_speed", "physics_ragdoll_death_launch_scale",
        "physics_ragdoll_gravity_factor", "physics_ragdoll_linear_damping",
        "physics_ragdoll_angular_damping",
        "physics_ragdoll_frame0_death", "physics_ragdoll_no_kill_animations",
        "physics_ragdoll_bypass_fatal",
        "physics_ragdoll_suppress_kill_slowmo", "physics_ragdoll_suppress_finisher_camera",
        "physics_ragdoll_reduce_hit_reactions",
        "physics_ragdoll_hit_flinch_enabled", "physics_ragdoll_hit_flinch_preset",
        "physics_ragdoll_hit_flinch_duration", "physics_ragdoll_hit_flinch_stiffness",
        "physics_ragdoll_hit_flinch_impulse", "physics_ragdoll_hit_flinch_cooldown",
        "physics_ragdoll_heavy_hit_trips", "physics_ragdoll_heavy_hit_min_damage",
        "physics_ragdoll_heavy_hit_chance", "physics_ragdoll_heavy_hit_cooldown",
        "physics_ragdoll_heavy_hit_impulse", "physics_ragdoll_sprint_bump_trips",
        "physics_ragdoll_sprint_bump_target", "physics_ragdoll_sprint_bump_min_speed",
        "physics_ragdoll_sprint_bump_cooldown", "physics_ragdoll_sprint_bump_impulse",
        "physics_ragdoll_hit_react_dur", "physics_ragdoll_hit_pushback",
        "physics_ragdoll_disable_finishers", "physics_ragdoll_finisher_hp_thresh",
        "physics_ragdoll_player_hitstop", "physics_ragdoll_npc_hitstop",
        "physics_ragdoll_player_atk_speed", "physics_ragdoll_player_rec_speed",
        "physics_ragdoll_npc_react_speed", "physics_ragdoll_cancel_window",
        "physics_ragdoll_suppress_cam_lock", "physics_ragdoll_suppress_atk_rot",
        "physics_ragdoll_motor_tau", "physics_ragdoll_motor_damping",
        "physics_ragdoll_motor_max_force", "physics_ragdoll_hierarchy_gain",
        "physics_ragdoll_impulse_mode", "physics_ragdoll_dir_falloff",
        "physics_ragdoll_point_falloff", "physics_ragdoll_corpse_piling",
        "physics_ragdoll_debris_ragdolls", "physics_ragdoll_debris_npcs",
        "physics_ragdoll_corpses_npcs", "physics_ragdoll_bowling_thresh"
    };
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        std::string ignored;
        for (const char* k : kPhysKeys) (void)revert_gameplay_tweak(s, k, ignored);
        auto starts_with = [](std::string_view sv, std::string_view prefix) noexcept {
            return sv.size() >= prefix.size() && sv.compare(0, prefix.size(), prefix) == 0;
        };
        bool other_physics = false;
        bool other_ragdoll = false;
        for (const auto& ov : s.owner.gameplay_tweaks) {
            if (!ov.script || ov.script->stopping || ov.script->paused.load(std::memory_order_relaxed)) continue;
            if (starts_with(ov.key, "physics_") || starts_with(ov.key, "destruction_")) other_physics = true;
            if (starts_with(ov.key, "physics_ragdoll_") || starts_with(ov.key, "physics_corpse_") ||
                starts_with(ov.key, "physics_max_dead_")) other_ragdoll = true;
        }
        if (!other_physics && s.owner.requirements.reset_physics_runtime) {
            s.owner.requirements.reset_physics_runtime(s.owner.requirements.user);
        } else if (!other_ragdoll && s.owner.requirements.reset_ragdoll_runtime) {
            s.owner.requirements.reset_ragdoll_runtime(s.owner.requirements.user);
        }
    }
    lua_pushboolean(L, 1);
    return 1;
}
int appearance_export_preset(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "export_preset takes no arguments");
    auto& s = script(L);
    if (!s.owner.world_ready.load(std::memory_order_acquire))
        return failure(L, "world is not ready");
    if (!s.owner.requirements.get_appearance_parts && !s.owner.requirements.get_customization_state)
        return failure(L, "appearance preset observer unavailable");
    std::vector<AppearancePartEntry> parts_list;
    bool got_parts = false;
    CustomizationRecord custom_rec;
    bool got_custom = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        std::string reason;
        if (s.owner.requirements.get_appearance_parts)
            got_parts = s.owner.requirements.get_appearance_parts(s.owner.requirements.user, parts_list, reason);
        if (s.owner.requirements.get_customization_state)
            got_custom = s.owner.requirements.get_customization_state(s.owner.requirements.user, custom_rec, reason);
    }
    lua_createtable(L, 0, 3);
    number_field(L, "version", 1.0);
    lua_newtable(L);
    if (got_parts) {
        for (const auto& e : parts_list) {
            if (e.override_mode == 0 || e.override_mode == 1) {
                lua_pushnumber(L, static_cast<lua_Number>(e.key));
                lua_pushinteger(L, static_cast<lua_Integer>(e.override_mode));
                lua_rawset(L, -3);
            }
        }
    }
    lua_setfield(L, -2, "parts");
    if (got_custom) {
        lua_createtable(L, 0, 3);
        lua_pushboolean(L, custom_rec.valid ? 1 : 0); lua_setfield(L, -2, "valid");
        lua_createtable(L, static_cast<int>(custom_rec.mesh_parts.size()), 0);
        for (size_t i = 0; i < custom_rec.mesh_parts.size(); ++i) {
            lua_createtable(L, 0, 2);
            number_field(L, "part", static_cast<double>(custom_rec.mesh_parts[i].first));
            number_field(L, "value", static_cast<double>(custom_rec.mesh_parts[i].second));
            lua_rawseti(L, -2, static_cast<int>(i + 1));
        }
        lua_setfield(L, -2, "mesh_parts");
        lua_createtable(L, static_cast<int>(custom_rec.decorations.size()), 0);
        for (size_t i = 0; i < custom_rec.decorations.size(); ++i) {
            lua_createtable(L, 0, 2);
            number_field(L, "index", static_cast<double>(custom_rec.decorations[i].first));
            number_field(L, "value", static_cast<double>(custom_rec.decorations[i].second));
            lua_rawseti(L, -2, static_cast<int>(i + 1));
        }
        lua_setfield(L, -2, "decorations");
        lua_setfield(L, -2, "customization");
    }
    return 1;
}
int appearance_apply_preset(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TTABLE)
        return failure(L, "preset must be a table");
    if (!s.owner.requirements.set_part_visibility)
        return failure(L, "appearance part control unavailable");
    std::vector<std::pair<uint32_t, int8_t>> ops;
    lua_getfield(L, 1, "parts");
    if (lua_type(L, -1) == LUA_TTABLE) {
        const int tbl = lua_gettop(L);
        lua_pushnil(L);
        while (lua_next(L, tbl) != 0) {
            if (lua_type(L, -2) != LUA_TNUMBER || lua_type(L, -1) != LUA_TNUMBER) {
                lua_pop(L, 3);
                return failure(L, "preset.parts keys must be integer part keys and values -1, 0, or 1");
            }
            const double rk = lua_tonumber(L, -2);
            const double rv = lua_tonumber(L, -1);
            if (!std::isfinite(rk) || rk < 1 || rk > UINT32_MAX || rk != std::floor(rk) ||
                !std::isfinite(rv) || rv < -1.0 || rv > 1.0 || rv != std::floor(rv)) {
                lua_pop(L, 3);
                return failure(L, "preset.parts keys must be nonzero uint32 and values -1, 0, or 1");
            }
            if (ops.size() >= 128) {
                lua_pop(L, 3);
                return failure(L, "preset exceeds 128 part overrides");
            }
            ops.emplace_back(static_cast<uint32_t>(rk), static_cast<int8_t>(rv));
            lua_pop(L, 1);
        }
    } else if (!lua_isnil(L, -1)) {
        lua_pop(L, 1);
        return failure(L, "preset.parts must be a table");
    }
    lua_pop(L, 1);
    std::string reason;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        for (const auto& [k, mode] : ops) {
            if (!apply_part_vis_tweak(s, k, mode, reason))
                return failure(L, reason.empty() ? "failed applying preset part visibility" : reason.c_str());
        }
    }
    lua_pushboolean(L, 1);
    return 1;
}
int game_item_is_dyeable(lua_State* L) {
    uint32_t row = 0;
    if (!row_argument(L, 1, row)) return failure(L, "row must be an integer from 0 through 65534");
    auto& s = script(L);
    if (!s.owner.requirements.read_item_dyeable)
        return failure(L, "item dyeability lookup unavailable");
    bool dyeable = false;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.read_item_dyeable(s.owner.requirements.user, static_cast<uint16_t>(row), dyeable, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "item row unavailable" : reason.c_str());
    lua_pushboolean(L, dyeable ? 1 : 0);
    return 1;
}

enum Read { u8, u32, u64, f32, ptr };
bool memory_address(lua_State* L, int index, std::uintptr_t& out) {
    if (script(L).native_allowed && lua_islightuserdata(L, index)) {
        out = reinterpret_cast<std::uintptr_t>(lua_touserdata(L, index)); return true;
    }
    if (lua_type(L, index) != LUA_TNUMBER) return false;
    const double number = lua_tonumber(L, index);
    if (!std::isfinite(number) || number < 0 || number > exact_integer || number != std::floor(number)) return false;
    out = static_cast<std::uintptr_t>(number); return true;
}
int read_memory(lua_State* L) {
    const auto kind = static_cast<Read>(lua_tointeger(L, lua_upvalueindex(1)));
    std::uintptr_t address = 0;
    if (!memory_address(L, 1, address))
        return failure(L, "address must be an exact nonnegative integer");
    uint64_t value = 0;
    const std::size_t size = kind == u8 ? 1 : (kind == u32 || kind == f32) ? 4 : 8;
    if (!guarded_read(address, &value, size)) return failure(L, "unreadable address");
    if (kind == u64) {
        char buffer[32]; std::snprintf(buffer, sizeof buffer, "%llu", static_cast<unsigned long long>(value));
        lua_pushstring(L, buffer);
    } else if (kind == f32) {
        float result; std::memcpy(&result, &value, sizeof result); lua_pushnumber(L, result);
    } else {
        if (kind == ptr && value > static_cast<uint64_t>(exact_integer)) return failure(L, "pointer exceeds exact numeric range");
        lua_pushnumber(L, static_cast<double>(value));
    }
    return 1;
}
const char* native_permission(Script& s) {
    if (!s.native_failure.empty()) return s.native_failure.c_str();
    if (!s.native_allowed) return "native permission is not active";
    if (s.stopping) return "native operations are unavailable during unload";
    if (std::this_thread::get_id() != s.owner.game_thread) return "native operations require the game thread";
    return nullptr;
}
enum Write { write_u8, write_u16, write_u32, write_u64, write_f32, write_ptr };
int write_memory(lua_State* L) {
    auto& s = script(L);
    if (const auto why = native_permission(s)) return failure(L, why);
    std::uintptr_t address = 0;
    if (!memory_address(L, 1, address)) return failure(L, "address must be an exact nonnegative integer or CDAL pointer");
    const auto kind = static_cast<Write>(lua_tointeger(L, lua_upvalueindex(1)));
    const std::size_t size = kind == write_u8 ? 1 : kind == write_u16 ? 2 :
                             (kind == write_u32 || kind == write_f32) ? 4 : 8;
    std::uint64_t bits = 0;
    if (kind == write_f32) {
        if (lua_type(L, 2) != LUA_TNUMBER) return failure(L, "value must be a finite f32");
        const auto n = lua_tonumber(L, 2);
        if (!std::isfinite(n) || std::abs(n) > (std::numeric_limits<float>::max)())
            return failure(L, "value must be a finite f32");
        const auto value = static_cast<float>(n);
        std::memcpy(&bits, &value, sizeof value);
    } else {
        bool valid = false;
        if (kind == write_ptr && lua_islightuserdata(L, 2)) {
            bits = reinterpret_cast<std::uintptr_t>(lua_touserdata(L, 2)); valid = true;
        } else if ((kind == write_u64 || kind == write_ptr) && lua_type(L, 2) == LUA_TSTRING) {
            std::size_t n = 0; const char* value = lua_tolstring(L, 2, &n);
            if (n && n <= 20) {
                const auto parsed = std::from_chars(value, value + n, bits);
                valid = parsed.ec == std::errc{} && parsed.ptr == value + n;
            }
        } else if (lua_type(L, 2) == LUA_TNUMBER) {
            const auto n = lua_tonumber(L, 2);
            valid = std::isfinite(n) && n >= 0 && n <= exact_integer && n == std::floor(n);
            if (valid) bits = static_cast<std::uint64_t>(n);
        }
        const auto max = size == 8 ? UINT64_MAX : (std::uint64_t(1) << (size * 8)) - 1;
        if (!valid || bits > max) return failure(L, "value must be an unsigned integer in range (u64 accepts decimal text)");
    }
    if (!writable_range(address, size)) return failure(L, "address is not writable non-executable committed memory");
    NativeFault fault; fault.phase = "write";
    if (!write_seh(address, &bits, size, &fault)) {
        s.native_failure = native_fault_reason(fault, "native");
        return failure(L, s.native_failure.c_str());
    }
    lua_pushboolean(L, true); return 1;
}
// An unsigned value for mem.cas_*: a whole number up to 2^53, or decimal text for u64.
bool cas_value(lua_State* L, int index, std::size_t size, std::uint64_t& bits) {
    bool valid = false;
    if (size == 8 && lua_type(L, index) == LUA_TSTRING) {
        std::size_t n = 0; const char* value = lua_tolstring(L, index, &n);
        if (n && n <= 20) {
            const auto parsed = std::from_chars(value, value + n, bits);
            valid = parsed.ec == std::errc{} && parsed.ptr == value + n;
        }
    } else if (lua_type(L, index) == LUA_TNUMBER) {
        const auto n = lua_tonumber(L, index);
        valid = std::isfinite(n) && n >= 0 && n <= exact_integer && n == std::floor(n);
        if (valid) bits = static_cast<std::uint64_t>(n);
    }
    return valid && (size == 8 || bits <= UINT32_MAX);
}
bool cas_seh(std::uintptr_t address, std::size_t size, std::uint64_t expected, std::uint64_t desired,
             std::uint64_t& observed, NativeFault* fault) {
    __try {
        if (size == 8)
            observed = static_cast<std::uint64_t>(_InterlockedCompareExchange64(reinterpret_cast<volatile long long*>(address),
                static_cast<long long>(desired), static_cast<long long>(expected)));
        else
            observed = static_cast<std::uint32_t>(_InterlockedCompareExchange(reinterpret_cast<volatile long*>(address),
                static_cast<long>(desired), static_cast<long>(expected)));
        return true;
    } __except (native_exception_filter(GetExceptionInformation(), fault)) { return false; }
}
// mem.cas_u32 / mem.cas_u64(address, expected, new): writes `new` only if the
// aligned memory still holds `expected`, as one step. Returns true, or false
// and the value found (u64 as decimal text).
int cas_memory(lua_State* L) {
    auto& s = script(L);
    if (const auto why = native_permission(s)) return failure(L, why);
    std::uintptr_t address = 0;
    if (!memory_address(L, 1, address)) return failure(L, "address must be an exact nonnegative integer or CDAL pointer");
    const std::size_t size = lua_tointeger(L, lua_upvalueindex(1)) == 8 ? 8 : 4;
    if (address % size) return failure(L, size == 8 ? "address must be 8-byte aligned" : "address must be 4-byte aligned");
    std::uint64_t expected = 0, desired = 0;
    if (!cas_value(L, 2, size, expected) || !cas_value(L, 3, size, desired))
        return failure(L, "expected and new must be unsigned integers in range (u64 accepts decimal text)");
    if (!writable_range(address, size)) return failure(L, "address is not writable non-executable committed memory");
    NativeFault fault; fault.phase = "write";
    std::uint64_t observed = 0;
    if (!cas_seh(address, size, expected, desired, observed, &fault)) {
        s.native_failure = native_fault_reason(fault, "native");
        return failure(L, s.native_failure.c_str());
    }
    if (observed == expected) { lua_pushboolean(L, true); return 1; }
    lua_pushboolean(L, false);
    if (size == 8) {
        char buffer[32]; std::snprintf(buffer, sizeof buffer, "%llu", static_cast<unsigned long long>(observed));
        lua_pushstring(L, buffer);
    } else lua_pushnumber(L, static_cast<double>(observed));
    return 2;
}
int patch(lua_State* L) {
    auto& s = script(L);
    if (const auto why = native_permission(s)) return failure(L, why);
    const auto name = text(L, 1);
    if (std::find(s.manifest.ids.begin(), s.manifest.ids.end(), name) == s.manifest.ids.end())
        return failure(L, "ID not listed in script.json needs_ids");
    luaL_checktype(L, 2, LUA_TSTRING);
    std::size_t size = 0; const char* bytes = lua_tolstring(L, 2, &size);
    if (!size || size > 4096) return failure(L, "patch must contain 1..4096 bytes");
    if (s.patches.size() >= callback_limit) return failure(L, "patch limit");
    if (!s.owner.requirements.patch) return failure(L, "CDAL patch adapter unavailable (hooks required)");
    bool ok = false;
    try {
        Watchdog::HostPause pause(s.owner.watchdog);
        s.error.clear();
        auto handle = s.owner.requirements.patch(s.owner.requirements.user, name, {bytes, size}, s.manifest.name, s.error);
        if (handle) { s.patches.push_back(std::move(handle)); ok = true; }
        else if (s.error.empty()) s.error = "CDAL patch failed";
    } catch (const std::exception& e) { s.error = e.what(); }
    catch (...) { s.error = "CDAL patch failed"; }
    if (!ok) return failure(L, s.error.c_str());
    lua_pushboolean(L, true); return 1;
}
#include "rule_helpers.inc"
std::string_view trim(std::string_view s) {
    const auto start = s.find_first_not_of(" \t\r\n");
    return start == s.npos ? std::string_view{} : s.substr(start, s.find_last_not_of(" \t\r\n") - start + 1);
}
enum Config { integer, floating, boolean, string };
int config(lua_State* L) {
    const auto section = text(L, 1), key = text(L, 2);
    const auto kind = static_cast<Config>(lua_tointeger(L, lua_upvalueindex(1)));
    const std::string* value = nullptr;
    bool found = true;
    try {
        const auto& values = script(L).config;
        const auto it = values.find({std::string(section), std::string(key)});
        if (it != values.end()) value = &it->second;
    } catch (...) { found = false; }
    if (!found) return luaL_error(L, "config lookup failed");
    if (kind == string) {
        const auto fallback = lua_isnoneornil(L, 3) ? std::string_view{} : text(L, 3, 4096);
        if (value) lua_pushlstring(L, value->data(), value->size());
        else lua_pushlstring(L, fallback.data() ? fallback.data() : "", fallback.size());
    } else if (kind == boolean) {
        if (!lua_isnoneornil(L, 3)) luaL_checktype(L, 3, LUA_TBOOLEAN);
        bool result = lua_toboolean(L, 3) != 0;
        if (value && (*value == "true" || *value == "1")) result = true;
        if (value && (*value == "false" || *value == "0")) result = false;
        lua_pushboolean(L, result);
    } else {
        if (!lua_isnoneornil(L, 3)) luaL_checktype(L, 3, LUA_TNUMBER);
        const double fallback = luaL_optnumber(L, 3, 0);
        if (!std::isfinite(fallback) || (kind == integer &&
            (std::abs(fallback) > exact_integer || fallback != std::floor(fallback))))
            return luaL_error(L, "invalid numeric default");
        double result = fallback;
        if (value && !value->empty()) {
            const char* begin = value->data(); const char* end = begin + value->size();
            if (*begin == '+') ++begin;
            // Reject '+-1'; from_chars itself does not accept the leading '+'.
            if (begin != end && (begin == value->data() || (*begin >= '0' && *begin <= '9'))) {
                if (kind == integer) {
                    int64_t number = 0;
                    const auto parsed = std::from_chars(begin, end, number);
                    if (parsed.ec == std::errc{} && parsed.ptr == end &&
                        number >= -static_cast<int64_t>(exact_integer) && number <= static_cast<int64_t>(exact_integer))
                        result = static_cast<double>(number);
                } else {
                    double number = 0;
                    const auto parsed = std::from_chars(begin, end, number);
                    if (parsed.ec == std::errc{} && parsed.ptr == end && std::isfinite(number)) result = number;
                }
            }
        }
        lua_pushnumber(L, result);
    }
    return 1;
}
std::string_view trim_cfg(std::string_view s) noexcept {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return s;
}
__declspec(noinline) bool apply_config_set(Script& s, std::string_view sec, std::string_view key,
                                           std::string_view val, std::string& err_out) {
    try {
        const auto s_tr = trim_cfg(sec), k_tr = trim_cfg(key), v_tr = trim_cfg(val);
        if (!valid_ini_token(s_tr, true, 63, false, true) ||
            !valid_ini_token(k_tr, false, 63, true, false) ||
            !valid_ini_token(v_tr, true, 191, false, false)) {
            err_out = "invalid config section, key, or value";
            return false;
        }
        const std::pair<std::string, std::string> entry{std::string(s_tr), std::string(k_tr)};
        if (s.config.find(entry) == s.config.end() && s.config.size() >= 512) {
            err_out = "config entry limit";
            return false;
        }
        s.config[entry] = std::string(v_tr);
        s.config_dirty.insert(entry);
        return true;
    } catch (const std::exception& e) {
        err_out = e.what();
        return false;
    } catch (...) {
        err_out = "config update failed";
        return false;
    }
}
__declspec(noinline) bool apply_config_save(Script& s, std::string& err_out) {
    if (s.config_dirty.empty()) return true;
    if (!s.directory) {
        err_out = "script directory unavailable";
        return false;
    }
    Watchdog::HostPause pause(s.owner.watchdog);
    try {
        std::lock_guard<std::mutex> lock(s.owner.settings_mutex);
        std::string cur = s.directory->read("settings.ini", string_limit, true);
        for (const auto& k : s.config_dirty) {
            const auto it = s.config.find(k);
            const std::string val = it == s.config.end() ? std::string{} : it->second;
            cur = update_ini_entry(cur, k.first, k.second, val);
            if (cur.size() > string_limit) {
                err_out = "settings file size limit";
                return false;
            }
        }
        s.suppress_settings_reload_until = Clock::now() + std::chrono::milliseconds(1500);
        s.directory->write_settings(cur);
        s.config_dirty.clear();
        return true;
    } catch (const std::exception& e) {
        err_out = e.what();
        return false;
    } catch (...) {
        err_out = "settings write failed";
        return false;
    }
}
int config_set(lua_State* L) {
    auto& s = script(L);
    if (s.console) return failure(L, "console config is read-only");
    const auto sec = text(L, 1, 128), key = text(L, 2, 128);
    char num_buf[64]{};
    std::string_view val_sv;
    const int vt = lua_type(L, 3);
    if (vt == LUA_TBOOLEAN) {
        val_sv = lua_toboolean(L, 3) ? "1" : "0";
    } else if (vt == LUA_TNUMBER) {
        const double d = lua_tonumber(L, 3);
        if (!std::isfinite(d)) return failure(L, "config number must be finite");
        int n = 0;
        if (std::abs(d) <= exact_integer && d == std::floor(d)) {
            n = std::snprintf(num_buf, sizeof num_buf, "%.0f", d);
        } else {
            n = std::snprintf(num_buf, sizeof num_buf, "%.6g", d);
        }
        if (n <= 0 || n >= static_cast<int>(sizeof num_buf)) return failure(L, "config number format failed");
        val_sv = {num_buf, static_cast<std::size_t>(n)};
    } else if (vt == LUA_TSTRING) {
        val_sv = text(L, 3, 256);
    } else {
        return luaL_error(L, "config.set expects boolean, finite number, or string value");
    }
    if (!apply_config_set(s, sec, key, val_sv, s.scratch)) return failure(L, s.scratch.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int config_save(lua_State* L) {
    auto& s = script(L);
    if (s.console) return failure(L, "console config is read-only");
    if (!apply_config_save(s, s.scratch)) return failure(L, s.scratch.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
void closure(lua_State* L, const char* name, lua_CFunction function, int option) {
    lua_pushinteger(L, option); lua_pushcclosure(L, function, 1); lua_setfield(L, -2, name);
}
}
bool invoke_stat_change(Script& s, StatChange& call) {
    if (!s.native_failure.empty()) return false;
    NativeFault fault;
    try {
        call_change_seh(&call, &fault);
        if (fault.code) s.native_failure = native_fault_reason(fault);
    } catch (...) {
        s.native_failure = std::string("native stat change C++ exception during ") + fault.phase;
    }
    if (s.native_failure.empty()) return true;
    s.changes_allowed = false;
    return false;
}
int protected_lua_call(Script& s, lua_CFunction fn, void* user) {
    NativeFault fault; fault.phase = "callback";
    const int result = lua_call_seh(s.L, fn, user, &fault);
    if (fault.code) s.native_failure = native_fault_reason(fault, "native");
    return result;
}
void close_lua(Script& s) {
    if (!s.manifest.native) { lua_close(s.L); return; }
    NativeFault fault; fault.phase = "close";
    lua_close_seh(s.L, &fault);
    if (fault.code) {
        s.native_failure = native_fault_reason(fault, "native");
        s.owner.log(BSX_LOG_ERROR, "[" + s.folder + "] " + s.native_failure);
    }
}
void load_config(Script& s, std::string_view bytes) {
    if (bytes.size() > string_limit) throw std::runtime_error("file size limit");
    std::string_view remaining(bytes);
    if (remaining.substr(0, 3) == "\xEF\xBB\xBF") remaining.remove_prefix(3);
    std::string section;
    while (!remaining.empty()) {
        const auto end = remaining.find('\n');
        const auto line = trim(remaining.substr(0, end));
        remaining = end == remaining.npos ? std::string_view{} : remaining.substr(end + 1);
        if (line.empty() || line.front() == ';' || line.front() == '#') continue;
        if (line.front() == '[') {
            if (line.back() == ']') section = trim(line.substr(1, line.size() - 2));
            if (section.size() > 256) throw std::runtime_error("config section size limit");
            continue;
        }
        const auto split = line.find('=');
        if (split == line.npos) continue;
        const auto key = trim(line.substr(0, split)), value = trim(line.substr(split + 1));
        if (key.empty()) continue;
        if (key.size() > 256 || value.size() > 4096 || line.find('\0') != line.npos)
            throw std::runtime_error("invalid config entry");
        s.config[{section, std::string(key)}] = value;
        if (s.config.size() > 512) throw std::runtime_error("config entry limit");
    }
}
bool read_camera_projection(Script& s, CameraProjection& out, std::string& reason) {
    if (!s.owner.world_ready.load(std::memory_order_acquire)) {
        reason = "world is not ready";
        return false;
    }
    if (!s.owner.requirements.get_camera_pose) {
        reason = "camera pose observer unavailable";
        return false;
    }
    CameraPoseSnapshot pose;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.get_camera_pose(s.owner.requirements.user, pose, reason);
    }
    if (!ok || !pose.valid) {
        if (reason.empty()) reason = "camera pose unavailable";
        return false;
    }
    double vw = static_cast<double>(s.owner.viewport_w.load(std::memory_order_acquire));
    double vh = static_cast<double>(s.owner.viewport_h.load(std::memory_order_acquire));
    if (!std::isfinite(vw) || vw < 64.0) vw = 1920.0;
    if (!std::isfinite(vh) || vh < 64.0) vh = 1080.0;
    double tan_half_x = 0.0, tan_half_y = 0.0;
    if (pose.has_proj && std::isfinite(pose.proj_x) && std::isfinite(pose.proj_y) &&
        pose.proj_x > 0.05f && pose.proj_y > 0.05f) {
        tan_half_y = 1.0 / static_cast<double>(pose.proj_y);
        tan_half_x = 1.0 / static_cast<double>(pose.proj_x);
    } else {
        const double fov_deg = (std::isfinite(pose.fov) && pose.fov >= 10.0f && pose.fov <= 165.0f)
            ? static_cast<double>(pose.fov) : 65.0;
        constexpr double kPi = 3.14159265358979323846;
        tan_half_y = std::tan((fov_deg * kPi / 180.0) * 0.5);
        const double aspect = vw / vh;
        tan_half_x = tan_half_y * aspect;
    }
    if (!std::isfinite(tan_half_y) || tan_half_y <= 1e-6 || !std::isfinite(tan_half_x) || tan_half_x <= 1e-6) {
        reason = "invalid camera projection";
        return false;
    }
    out.cam_x = static_cast<double>(pose.x);
    out.cam_y = static_cast<double>(pose.y);
    out.cam_z = static_cast<double>(pose.z);
    out.fwd_x = static_cast<double>(pose.fwd_x);
    out.fwd_y = static_cast<double>(pose.fwd_y);
    out.fwd_z = static_cast<double>(pose.fwd_z);
    out.right_x = static_cast<double>(pose.right_x);
    out.right_y = static_cast<double>(pose.right_y);
    out.right_z = static_cast<double>(pose.right_z);
    out.up_x = static_cast<double>(pose.up_x);
    out.up_y = static_cast<double>(pose.up_y);
    out.up_z = static_cast<double>(pose.up_z);
    out.vw = vw;
    out.vh = vh;
    out.tan_half_x = tan_half_x;
    out.tan_half_y = tan_half_y;
    return true;
}

bool project_world_segment(const CameraProjection& cam,
                           double x1, double y1, double z1,
                           double x2, double y2, double z2,
                           float& sx1_out, float& sy1_out,
                           float& sx2_out, float& sy2_out) noexcept {
    auto to_cam = [&](double wx, double wy, double wz, double& xc, double& yc, double& zc) {
        const double dx = wx - cam.cam_x;
        const double dy = wy - cam.cam_y;
        const double dz = wz - cam.cam_z;
        xc = dx * cam.right_x + dy * cam.right_y + dz * cam.right_z;
        yc = dx * cam.up_x + dy * cam.up_y + dz * cam.up_z;
        zc = dx * cam.fwd_x + dy * cam.fwd_y + dz * cam.fwd_z;
    };
    double xc1 = 0.0, yc1 = 0.0, zc1 = 0.0;
    double xc2 = 0.0, yc2 = 0.0, zc2 = 0.0;
    to_cam(x1, y1, z1, xc1, yc1, zc1);
    to_cam(x2, y2, z2, xc2, yc2, zc2);
    constexpr double z_near = 0.15;
    if (zc1 <= z_near && zc2 <= z_near) return false;
    if (zc1 < z_near) {
        const double denom = zc2 - zc1;
        if (std::abs(denom) <= 1e-9) return false;
        const double t = (z_near - zc1) / denom;
        xc1 += t * (xc2 - xc1);
        yc1 += t * (yc2 - yc1);
        zc1 = z_near;
    } else if (zc2 < z_near) {
        const double denom = zc1 - zc2;
        if (std::abs(denom) <= 1e-9) return false;
        const double t = (z_near - zc2) / denom;
        xc2 += t * (xc1 - xc2);
        yc2 += t * (yc1 - yc2);
        zc2 = z_near;
    }
    const double sx1 = ((xc1 / (zc1 * cam.tan_half_x)) * 0.5 + 0.5) * cam.vw;
    const double sy1 = (0.5 - (yc1 / (zc1 * cam.tan_half_y)) * 0.5) * cam.vh;
    const double sx2 = ((xc2 / (zc2 * cam.tan_half_x)) * 0.5 + 0.5) * cam.vw;
    const double sy2 = (0.5 - (yc2 / (zc2 * cam.tan_half_y)) * 0.5) * cam.vh;
    if (!std::isfinite(sx1) || !std::isfinite(sy1) || !std::isfinite(sx2) || !std::isfinite(sy2))
        return false;

    // Liang-Barsky 2D viewport margin clip so near-plane segments stay bounded and visible.
    const double xmin = -128.0, xmax = cam.vw + 128.0;
    const double ymin = -128.0, ymax = cam.vh + 128.0;
    const double ddx = sx2 - sx1;
    const double ddy = sy2 - sy1;
    double t0 = 0.0, t1 = 1.0;
    const double p[4] = {-ddx, ddx, -ddy, ddy};
    const double q[4] = {sx1 - xmin, xmax - sx1, sy1 - ymin, ymax - sy1};
    for (int i = 0; i < 4; ++i) {
        if (std::abs(p[i]) <= 1e-12) {
            if (q[i] < 0.0) return false;
        } else {
            const double r = q[i] / p[i];
            if (p[i] < 0.0) {
                if (r > t1) return false;
                if (r > t0) t0 = r;
            } else {
                if (r < t0) return false;
                if (r < t1) t1 = r;
            }
        }
    }
    sx1_out = static_cast<float>(sx1 + t0 * ddx);
    sy1_out = static_cast<float>(sy1 + t0 * ddy);
    sx2_out = static_cast<float>(sx1 + t1 * ddx);
    sy2_out = static_cast<float>(sy1 + t1 * ddy);
    return std::isfinite(sx1_out) && std::isfinite(sy1_out) && std::isfinite(sx2_out) && std::isfinite(sy2_out);
}

bool project_world_to_screen(Script& s, double wx, double wy, double wz,
                             double& sx_out, double& sy_out, double& depth_out,
                             bool& on_screen_out, std::string& reason) {
    CameraProjection cam;
    if (!read_camera_projection(s, cam, reason)) return false;
    const double dx = wx - cam.cam_x;
    const double dy = wy - cam.cam_y;
    const double dz = wz - cam.cam_z;
    const double z_cam = dx * cam.fwd_x + dy * cam.fwd_y + dz * cam.fwd_z;
    const double x_cam = dx * cam.right_x + dy * cam.right_y + dz * cam.right_z;
    const double y_cam = dx * cam.up_x + dy * cam.up_y + dz * cam.up_z;
    depth_out = z_cam;
    if (z_cam <= 0.01) {
        sx_out = 0.0;
        sy_out = 0.0;
        on_screen_out = false;
        return true;
    }
    const double ndc_x = x_cam / (z_cam * cam.tan_half_x);
    const double ndc_y = y_cam / (z_cam * cam.tan_half_y);
    const double sx = (ndc_x * 0.5 + 0.5) * cam.vw;
    const double sy = (0.5 - ndc_y * 0.5) * cam.vh;
    sx_out = sx;
    sy_out = sy;
    on_screen_out = (sx >= 0.0 && sx <= cam.vw && sy >= 0.0 && sy <= cam.vh);
    return true;
}

struct GameHookUserdata {
    Script* script = nullptr;
    uint64_t generation = 0;
    uint64_t id = 0;
};

bool valid_hook_channel(std::string_view ch) noexcept {
    return valid_hook_channel_name(ch);
}

Runtime::GameHookEntry* find_game_hook(lua_State* L, GameHookUserdata* h) {
    if (!h) return nullptr;
    auto& s = script(L);
    if (h->script != &s || h->generation != s.generation || s.stopping) return nullptr;
    for (auto& entry : s.owner.game_hooks) {
        if (entry.script == &s && entry.generation == s.generation && entry.id == h->id)
            return &entry;
    }
    return nullptr;
}

bool apply_hook_opts(lua_State* L, int idx, const std::string& channel,
                     Runtime::GameHookEntry& entry, std::string& err) {
    if (lua_isnoneornil(L, idx)) return true;
    if (lua_type(L, idx) != LUA_TTABLE) {
        err = "hook options must be a table";
        return false;
    }
    lua_getfield(L, idx, "priority");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); err = "priority must be an integer"; return false; }
        const double p = lua_tonumber(L, -1);
        if (!std::isfinite(p) || p != std::floor(p) || p < -1000.0 || p > 1000.0) {
            lua_pop(L, 1); err = "priority must be integer -1000..1000"; return false;
        }
        entry.priority = static_cast<int>(p);
    }
    lua_pop(L, 1);

    lua_getfield(L, idx, "mult");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); err = "mult must be numeric"; return false; }
        const double m = lua_tonumber(L, -1);
        if (!std::isfinite(m) || m < 0.0 || m > 100.0) {
            lua_pop(L, 1); err = "mult must be finite 0.0..100.0"; return false;
        }
        entry.mult = m;
    }
    lua_pop(L, 1);

    lua_getfield(L, idx, "add");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); err = "add must be numeric"; return false; }
        const double a = lua_tonumber(L, -1);
        if (!std::isfinite(a) || a < -1000.0 || a > 1000.0) {
            lua_pop(L, 1); err = "add must be finite -1000.0..1000.0"; return false;
        }
        entry.add = a;
    }
    lua_pop(L, 1);

    lua_getfield(L, idx, "enabled");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TBOOLEAN) { lua_pop(L, 1); err = "enabled must be boolean"; return false; }
        entry.enabled = lua_toboolean(L, -1) != 0;
    }
    lua_pop(L, 1);

    lua_getfield(L, idx, "target");
    if (!lua_isnil(L, -1)) {
        if (channel != "on_damage") {
            lua_pop(L, 1); err = "target only applies to on_damage"; return false;
        }
        if (lua_type(L, -1) != LUA_TSTRING) { lua_pop(L, 1); err = "target must be 'dealt' or 'taken'"; return false; }
        const std::string_view tgt(lua_tostring(L, -1));
        if (tgt != "dealt" && tgt != "taken") {
            lua_pop(L, 1); err = "target must be 'dealt' or 'taken'"; return false;
        }
        entry.target.assign(tgt);
    }
    lua_pop(L, 1);
    return true;
}

int update_game_hook(lua_State* L, Runtime::GameHookEntry& entry, Runtime::GameHookEntry next) {
    auto& owner = script(L).owner;
    std::swap(entry, next);
    std::string err;
    if (!recompute_game_hooks(owner, &entry, &next, &err)) {
        std::swap(entry, next);
        recompute_game_hooks(owner, &entry, &next);
        return failure(L, err.c_str());
    }
    lua_pushboolean(L, 1);
    return 1;
}

int hook_method_set(lua_State* L) {
    auto* h = static_cast<GameHookUserdata*>(luaL_checkudata(L, 1, "bsx.game_hook"));
    auto* entry = find_game_hook(L, h);
    if (!entry) return failure(L, "hook handle inactive or expired");
    std::string err;
    auto next = *entry;
    if (!apply_hook_opts(L, 2, next.channel, next, err)) return failure(L, err.c_str());
    return update_game_hook(L, *entry, std::move(next));
}

int hook_method_enable(lua_State* L) {
    auto* h = static_cast<GameHookUserdata*>(luaL_checkudata(L, 1, "bsx.game_hook"));
    auto* entry = find_game_hook(L, h);
    if (!entry) return failure(L, "hook handle inactive or expired");
    luaL_checktype(L, 2, LUA_TBOOLEAN);
    auto next = *entry;
    next.enabled = lua_toboolean(L, 2) != 0;
    return update_game_hook(L, *entry, std::move(next));
}

int hook_method_remove(lua_State* L) {
    auto* h = static_cast<GameHookUserdata*>(luaL_checkudata(L, 1, "bsx.game_hook"));
    auto& s = script(L);
    if (!h || h->script != &s || h->generation != s.generation || s.stopping) {
        lua_pushboolean(L, 0);
        return 1;
    }
    auto& hooks = s.owner.game_hooks;
    const auto it = std::find_if(hooks.begin(), hooks.end(),
        [&](const auto& e) { return e.script == &s && e.generation == s.generation && e.id == h->id; });
    if (it != hooks.end()) {
        const auto old = *it;
        const auto pos = hooks.erase(it);
        std::string err;
        if (!recompute_game_hooks(s.owner, &old, nullptr, &err)) {
            hooks.insert(pos, old);
            recompute_game_hooks(s.owner, &old);
            lua_pushboolean(L, 0);
            lua_pushlstring(L, err.data(), err.size());
            return 2;
        }
        lua_pushboolean(L, 1);
        return 1;
    }
    lua_pushboolean(L, 0);
    return 1;
}

int hook_method_active(lua_State* L) {
    auto* h = static_cast<GameHookUserdata*>(luaL_checkudata(L, 1, "bsx.game_hook"));
    auto* entry = find_game_hook(L, h);
    lua_pushboolean(L, (entry && entry->enabled && !entry->apply_failed) ? 1 : 0);
    return 1;
}

void register_game_hook_type(lua_State* L) {
    if (luaL_newmetatable(L, "bsx.game_hook")) {
        lua_newtable(L);
        lua_pushcfunction(L, hook_method_set); lua_setfield(L, -2, "set");
        lua_pushcfunction(L, hook_method_enable); lua_setfield(L, -2, "enable");
        lua_pushcfunction(L, hook_method_remove); lua_setfield(L, -2, "remove");
        lua_pushcfunction(L, hook_method_active); lua_setfield(L, -2, "active");
        lua_setfield(L, -2, "__index");
        lua_pushboolean(L, 0); lua_setfield(L, -2, "__metatable");
    }
    lua_pop(L, 1);
}

int hooks_add(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TSTRING) return failure(L, "channel must be a string");
    std::size_t len = 0;
    const char* raw = lua_tolstring(L, 1, &len);
    const std::string_view ch(raw, len);
    if (!valid_hook_channel(ch))
        return failure(L, "unknown hook channel");
    const auto mine = std::count_if(s.owner.game_hooks.begin(), s.owner.game_hooks.end(),
        [&](const auto& h) { return h.script == &s; });
    if (mine >= 64 || s.owner.game_hooks.size() >= 256)
        return failure(L, "active game hook limit reached");
    Runtime::GameHookEntry entry;
    entry.script = &s;
    entry.generation = s.generation;
    entry.id = s.next_handle_id++;
    entry.folder = s.folder;
    entry.channel.assign(ch);
    if (ch == "on_damage") entry.target = "dealt";
    std::string err;
    if (!apply_hook_opts(L, 2, entry.channel, entry, err)) return failure(L, err.c_str());
    s.owner.game_hooks.push_back(entry);
    if (!recompute_game_hooks(s.owner, &entry, nullptr, &err)) {
        s.owner.game_hooks.pop_back();
        recompute_game_hooks(s.owner, &entry);
        return failure(L, err.c_str());
    }
    auto* ud = static_cast<GameHookUserdata*>(lua_newuserdata(L, sizeof(GameHookUserdata)));
    *ud = {&s, s.generation, entry.id};
    luaL_getmetatable(L, "bsx.game_hook");
    lua_setmetatable(L, -2);
    return 1;
}

int hooks_list(lua_State* L) {
    auto& s = script(L);
    std::string_view filter;
    if (!lua_isnoneornil(L, 1)) {
        if (lua_type(L, 1) != LUA_TSTRING) return failure(L, "channel filter must be a string");
        std::size_t len = 0;
        const char* p = lua_tolstring(L, 1, &len);
        filter = std::string_view(p, len);
    }
    lua_newtable(L);
    int idx = 1;
    for (const auto& h : s.owner.game_hooks) {
        if (!filter.empty() && h.channel != filter) continue;
        lua_createtable(L, 0, 8);
        lua_pushlstring(L, h.folder.data(), h.folder.size()); lua_setfield(L, -2, "folder");
        number_field(L, "id", static_cast<double>(h.id));
        lua_pushlstring(L, h.channel.data(), h.channel.size()); lua_setfield(L, -2, "channel");
        if (!h.target.empty()) {
            lua_pushlstring(L, h.target.data(), h.target.size());
            lua_setfield(L, -2, "target");
        }
        number_field(L, "priority", static_cast<double>(h.priority));
        number_field(L, "mult", h.mult);
        number_field(L, "add", h.add);
        lua_pushboolean(L, h.enabled && !h.apply_failed ? 1 : 0); lua_setfield(L, -2, "enabled");
        lua_rawseti(L, -2, idx++);
    }
    return 1;
}

int tweaks_set_item(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, "row must be an integer 0..65535");
    const double raw_row = lua_tonumber(L, 1);
    if (!std::isfinite(raw_row) || raw_row < 0.0 || raw_row > 65535.0 || raw_row != std::floor(raw_row))
        return failure(L, "row must be an integer 0..65535");
    if (lua_type(L, 2) != LUA_TTABLE) return failure(L, "fields must be a table with max_stack, max_durability, and/or cooldown_ms");
    bool set_stack = false, set_dur = false, set_cool = false;
    int64_t stack_v = 0, cool_v = 0;
    uint16_t dur_v = 0;
    lua_getfield(L, 2, "max_stack");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return failure(L, "max_stack must be integer 1..1000000000"); }
        const double v = lua_tonumber(L, -1);
        if (!std::isfinite(v) || v < 1.0 || v > 1000000000.0 || v != std::floor(v)) {
            lua_pop(L, 1); return failure(L, "max_stack must be integer 1..1000000000");
        }
        set_stack = true;
        stack_v = static_cast<int64_t>(v);
    }
    lua_pop(L, 1);
    lua_getfield(L, 2, "max_durability");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return failure(L, "max_durability must be integer 0..65535"); }
        const double v = lua_tonumber(L, -1);
        if (!std::isfinite(v) || v < 0.0 || v > 65535.0 || v != std::floor(v)) {
            lua_pop(L, 1); return failure(L, "max_durability must be integer 0..65535");
        }
        set_dur = true;
        dur_v = static_cast<uint16_t>(v);
    }
    lua_pop(L, 1);
    if (s.manifest.lua_api >= 6) {
        lua_getfield(L, 2, "cooldown_ms");
        if (!lua_isnil(L, -1)) {
            if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return failure(L, "cooldown_ms must be integer 0..3600000"); }
            const double v = lua_tonumber(L, -1);
            if (!std::isfinite(v) || v < 0.0 || v > 3600000.0 || v != std::floor(v)) {
                lua_pop(L, 1); return failure(L, "cooldown_ms must be integer 0..3600000");
            }
            set_cool = true;
            cool_v = static_cast<int64_t>(v);
        }
        lua_pop(L, 1);
    }
    if (!set_stack && !set_dur && !set_cool)
        return failure(L, "specify max_stack, max_durability, and/or cooldown_ms");
    std::string err;
    if (!apply_item_tweak(s, static_cast<uint16_t>(raw_row), set_stack, stack_v, set_dur, dur_v, set_cool, cool_v, err))
        return failure(L, err.empty() ? "failed applying item tweak" : err.c_str());
    lua_pushboolean(L, 1);
    return 1;
}

int tweaks_revert_item(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, "row must be an integer 0..65535");
    const double raw_row = lua_tonumber(L, 1);
    if (!std::isfinite(raw_row) || raw_row < 0.0 || raw_row > 65535.0 || raw_row != std::floor(raw_row))
        return failure(L, "row must be an integer 0..65535");
    std::string err;
    const bool ok = revert_item_tweak(s, static_cast<uint16_t>(raw_row), err);
    if (!ok && !err.empty()) return failure(L, err.c_str());
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

int tweaks_revert_all(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    cleanup_item_tweaks(s);
    cleanup_store_tweaks(s);
    cleanup_buff_tweaks(s);
    cleanup_craft_tool_tweaks(s);
    cleanup_recipe_tweaks(s);
    cleanup_sublevel_cap_tweaks(s);
    cleanup_char_scale_tweaks(s);
    cleanup_minigame_ban_days_tweaks(s);
    cleanup_gameplay_tweaks(s);
    lua_pushboolean(L, 1);
    return 1;
}

int tweaks_set_gameplay(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TSTRING) return failure(L, "gameplay key must be a string");
    std::size_t klen = 0;
    const char* kraw = lua_tolstring(L, 1, &klen);
    const std::string_view key(kraw, klen);
    std::string err;
    bool ok = false;
    const int vt = lua_type(L, 2);
    if (vt == LUA_TBOOLEAN) {
        ok = apply_gameplay_tweak_bool(s, key, lua_toboolean(L, 2) != 0, err);
    } else if (vt == LUA_TNUMBER) {
        ok = apply_gameplay_tweak_num(s, key, lua_tonumber(L, 2), err);
    } else {
        return failure(L, "value must be a number or boolean");
    }
    if (!ok) return failure(L, err.empty() ? "failed applying gameplay tweak" : err.c_str());
    lua_pushboolean(L, 1);
    return 1;
}

int tweaks_revert_gameplay(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TSTRING) return failure(L, "gameplay key must be a string");
    std::size_t klen = 0;
    const char* kraw = lua_tolstring(L, 1, &klen);
    std::string err;
    const bool ok = revert_gameplay_tweak(s, std::string_view(kraw, klen), err);
    if (!ok && !err.empty()) return failure(L, err.c_str());
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

int tweaks_gameplay_list(lua_State* L) {
    auto& s = script(L);
    lua_newtable(L);
    int idx = 1;
    for (const auto& [k, orig] : s.owner.gameplay_tweak_originals) {
        lua_createtable(L, 0, 4);
        lua_pushlstring(L, k.data(), k.size()); lua_setfield(L, -2, "key");
        if (orig.is_bool) lua_pushboolean(L, orig.orig_bool ? 1 : 0);
        else number_field(L, "orig", orig.orig_num);
        if (orig.is_bool) lua_setfield(L, -2, "orig");
        bool cur_bool = orig.orig_bool;
        double cur_num = orig.orig_num;
        lua_newtable(L);
        int oidx = 1;
        for (const auto& ov : s.owner.gameplay_tweaks) {
            if (ov.key != k || !ov.script) continue;
            if (ov.is_bool) cur_bool = ov.bool_val;
            else cur_num = ov.num_val;
            lua_pushlstring(L, ov.script->folder.data(), ov.script->folder.size());
            lua_rawseti(L, -2, oidx++);
        }
        lua_setfield(L, -2, "owners");
        if (orig.is_bool) {
            lua_pushboolean(L, cur_bool ? 1 : 0);
            lua_setfield(L, -2, "value");
        } else {
            number_field(L, "value", cur_num);
        }
        lua_rawseti(L, -2, idx++);
    }
    return 1;
}

int tweaks_list(lua_State* L) {
    auto& s = script(L);
    lua_newtable(L);
    int idx = 1;
    for (const auto& [row, orig] : s.owner.item_tweak_originals) {
        lua_createtable(L, 0, 7);
        number_field(L, "row", static_cast<double>(row));
        number_field(L, "orig_max_stack", static_cast<double>(orig.orig_stack));
        number_field(L, "orig_max_durability", static_cast<double>(orig.orig_dur));
        if (orig.has_orig_cooldown) number_field(L, "orig_cooldown_ms", static_cast<double>(orig.orig_cooldown[0]));
        int64_t cur_stack = orig.orig_stack;
        uint16_t cur_dur = orig.orig_dur;
        bool has_cool = orig.has_orig_cooldown;
        int64_t cur_cool = orig.orig_cooldown[0];
        lua_newtable(L);
        int oidx = 1;
        for (const auto& ov : s.owner.item_tweaks) {
            if (ov.row != row || !ov.script) continue;
            if (ov.has_stack) cur_stack = ov.max_stack;
            if (ov.has_dur) cur_dur = ov.max_dur;
            if (ov.has_cooldown) { has_cool = true; cur_cool = ov.cooldown_ms; }
            lua_pushlstring(L, ov.script->folder.data(), ov.script->folder.size());
            lua_rawseti(L, -2, oidx++);
        }
        lua_setfield(L, -2, "owners");
        number_field(L, "max_stack", static_cast<double>(cur_stack));
        number_field(L, "max_durability", static_cast<double>(cur_dur));
        if (has_cool) number_field(L, "cooldown_ms", static_cast<double>(cur_cool));
        lua_rawseti(L, -2, idx++);
    }
    return 1;
}

bool read_opt_int_field(lua_State* L, int idx, const char* name, double lo, double hi,
                        bool& set_out, int64_t& val_out, const char*& err) {
    lua_getfield(L, idx, name);
    if (lua_isnil(L, -1)) { lua_pop(L, 1); return true; }
    if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); err = name; return false; }
    const double v = lua_tonumber(L, -1);
    lua_pop(L, 1);
    if (!std::isfinite(v) || v < lo || v > hi || v != std::floor(v)) { err = name; return false; }
    set_out = true;
    val_out = static_cast<int64_t>(v);
    return true;
}

bool read_opt_bool_field(lua_State* L, int idx, const char* name,
                         bool& set_out, bool& val_out, const char*& err) {
    lua_getfield(L, idx, name);
    if (lua_isnil(L, -1)) { lua_pop(L, 1); return true; }
    if (lua_type(L, -1) != LUA_TBOOLEAN) { lua_pop(L, 1); err = name; return false; }
    set_out = true;
    val_out = lua_toboolean(L, -1) != 0;
    lua_pop(L, 1);
    return true;
}

int tweaks_set_store(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, "row must be an integer 0..65535");
    const double raw_row = lua_tonumber(L, 1);
    if (!std::isfinite(raw_row) || raw_row < 0.0 || raw_row > 65535.0 || raw_row != std::floor(raw_row))
        return failure(L, "row must be an integer 0..65535");
    if (lua_type(L, 2) != LUA_TTABLE) return failure(L, "fields must be a table");
    StoreTweakFields f{};
    const char* bad = nullptr;
    int64_t i64 = 0;
    if (!read_opt_int_field(L, 2, "sell_percents", 0.0, 10000.0, f.set_sell_percents, f.sell_percents, bad) ||
        !read_opt_int_field(L, 2, "sellable_stock_count", -1.0, 1000000.0, f.set_sellable_stock_count, i64, bad)) {
        return failure(L, bad ? bad : "invalid integer field");
    }
    if (f.set_sellable_stock_count) f.sellable_stock_count = static_cast<int32_t>(i64);
    if (!read_opt_int_field(L, 2, "buyable_stock_count", -1.0, 1000000.0, f.set_buyable_stock_count, i64, bad))
        return failure(L, bad ? bad : "invalid buyable_stock_count");
    if (f.set_buyable_stock_count) f.buyable_stock_count = static_cast<int32_t>(i64);
    if (!read_opt_bool_field(L, 2, "is_blocked", f.set_is_blocked, f.is_blocked, bad) ||
        !read_opt_bool_field(L, 2, "fixed_price", f.set_fixed_price, f.fixed_price, bad))
        return failure(L, bad ? bad : "invalid boolean field");
    if (!read_opt_int_field(L, 2, "reset_day", 0.0, 365.0, f.set_reset_day, i64, bad))
        return failure(L, "reset_day must be integer 0..365");
    if (f.set_reset_day) f.reset_day = static_cast<int32_t>(i64);
    if (!read_opt_int_field(L, 2, "reset_hour", 0.0, 23.0, f.set_reset_hour, i64, bad))
        return failure(L, "reset_hour must be integer 0..23");
    if (f.set_reset_hour) f.reset_hour = static_cast<int32_t>(i64);
    if (!f.set_sell_percents && !f.set_sellable_stock_count && !f.set_buyable_stock_count &&
        !f.set_is_blocked && !f.set_fixed_price && !f.set_reset_day && !f.set_reset_hour)
        return failure(L, "specify at least one StoreInfo field");
    std::string err;
    if (!apply_store_tweak(s, static_cast<uint16_t>(raw_row), f, err))
        return failure(L, err.empty() ? "failed applying store tweak" : err.c_str());
    lua_pushboolean(L, 1);
    return 1;
}

int tweaks_revert_store(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, "row must be an integer 0..65535");
    const double raw_row = lua_tonumber(L, 1);
    if (!std::isfinite(raw_row) || raw_row < 0.0 || raw_row > 65535.0 || raw_row != std::floor(raw_row))
        return failure(L, "row must be an integer 0..65535");
    std::string err;
    const bool ok = revert_store_tweak(s, static_cast<uint16_t>(raw_row), err);
    if (!ok && !err.empty()) return failure(L, err.c_str());
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

int tweaks_store_list(lua_State* L) {
    auto& s = script(L);
    lua_newtable(L);
    int idx = 1;
    for (const auto& [row, orig] : s.owner.store_tweak_originals) {
        lua_createtable(L, 0, 10);
        number_field(L, "row", static_cast<double>(row));
        StoreTweakFields cur = orig.orig;
        lua_newtable(L);
        int oidx = 1;
        for (const auto& ov : s.owner.store_tweaks) {
            if (ov.row != row || !ov.script) continue;
            if (ov.fields.set_sell_percents) cur.sell_percents = ov.fields.sell_percents;
            if (ov.fields.set_sellable_stock_count) cur.sellable_stock_count = ov.fields.sellable_stock_count;
            if (ov.fields.set_buyable_stock_count) cur.buyable_stock_count = ov.fields.buyable_stock_count;
            if (ov.fields.set_is_blocked) cur.is_blocked = ov.fields.is_blocked;
            if (ov.fields.set_fixed_price) cur.fixed_price = ov.fields.fixed_price;
            if (ov.fields.set_reset_day) cur.reset_day = ov.fields.reset_day;
            if (ov.fields.set_reset_hour) cur.reset_hour = ov.fields.reset_hour;
            lua_pushlstring(L, ov.script->folder.data(), ov.script->folder.size());
            lua_rawseti(L, -2, oidx++);
        }
        lua_setfield(L, -2, "owners");
        number_field(L, "sell_percents", static_cast<double>(cur.sell_percents));
        number_field(L, "sellable_stock_count", static_cast<double>(cur.sellable_stock_count));
        number_field(L, "buyable_stock_count", static_cast<double>(cur.buyable_stock_count));
        lua_pushboolean(L, cur.is_blocked ? 1 : 0); lua_setfield(L, -2, "is_blocked");
        lua_pushboolean(L, cur.fixed_price ? 1 : 0); lua_setfield(L, -2, "fixed_price");
        number_field(L, "reset_day", static_cast<double>(cur.reset_day));
        number_field(L, "reset_hour", static_cast<double>(cur.reset_hour));
        lua_rawseti(L, -2, idx++);
    }
    return 1;
}

int tweaks_set_buff(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, "row must be an integer 0..65535");
    const double raw_row = lua_tonumber(L, 1);
    if (!std::isfinite(raw_row) || raw_row < 0.0 || raw_row > 65535.0 || raw_row != std::floor(raw_row))
        return failure(L, "row must be an integer 0..65535");
    if (lua_type(L, 2) != LUA_TTABLE) return failure(L, "fields must be a table");
    BuffTweakFields f{};
    const char* bad = nullptr;
    int64_t i64 = 0;
    if (!read_opt_int_field(L, 2, "min_level", 0.0, 1000.0, f.set_min_level, i64, bad))
        return failure(L, "min_level must be integer 0..1000");
    if (f.set_min_level) f.min_level = static_cast<int32_t>(i64);
    if (!read_opt_int_field(L, 2, "max_level", 0.0, 1000.0, f.set_max_level, i64, bad))
        return failure(L, "max_level must be integer 0..1000");
    if (f.set_max_level) f.max_level = static_cast<int32_t>(i64);
    if (!read_opt_bool_field(L, 2, "use_global_timer", f.set_use_global_timer, f.use_global_timer, bad))
        return failure(L, "use_global_timer must be boolean");
    if (!f.set_min_level && !f.set_max_level && !f.set_use_global_timer)
        return failure(L, "specify min_level, max_level, and/or use_global_timer");
    std::string err;
    if (!apply_buff_tweak(s, static_cast<uint16_t>(raw_row), f, err))
        return failure(L, err.empty() ? "failed applying buff tweak" : err.c_str());
    lua_pushboolean(L, 1);
    return 1;
}

int tweaks_revert_buff(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, "row must be an integer 0..65535");
    const double raw_row = lua_tonumber(L, 1);
    if (!std::isfinite(raw_row) || raw_row < 0.0 || raw_row > 65535.0 || raw_row != std::floor(raw_row))
        return failure(L, "row must be an integer 0..65535");
    std::string err;
    const bool ok = revert_buff_tweak(s, static_cast<uint16_t>(raw_row), err);
    if (!ok && !err.empty()) return failure(L, err.c_str());
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

int tweaks_buff_list(lua_State* L) {
    auto& s = script(L);
    lua_newtable(L);
    int idx = 1;
    for (const auto& [row, orig] : s.owner.buff_tweak_originals) {
        lua_createtable(L, 0, 5);
        number_field(L, "row", static_cast<double>(row));
        BuffTweakFields cur = orig.orig;
        lua_newtable(L);
        int oidx = 1;
        for (const auto& ov : s.owner.buff_tweaks) {
            if (ov.row != row || !ov.script) continue;
            if (ov.fields.set_min_level) cur.min_level = ov.fields.min_level;
            if (ov.fields.set_max_level) cur.max_level = ov.fields.max_level;
            if (ov.fields.set_use_global_timer) cur.use_global_timer = ov.fields.use_global_timer;
            lua_pushlstring(L, ov.script->folder.data(), ov.script->folder.size());
            lua_rawseti(L, -2, oidx++);
        }
        lua_setfield(L, -2, "owners");
        number_field(L, "min_level", static_cast<double>(cur.min_level));
        number_field(L, "max_level", static_cast<double>(cur.max_level));
        lua_pushboolean(L, cur.use_global_timer ? 1 : 0); lua_setfield(L, -2, "use_global_timer");
        lua_rawseti(L, -2, idx++);
    }
    return 1;
}

int tweaks_set_craft_tool(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, "row must be an integer 0..65535");
    const double raw_row = lua_tonumber(L, 1);
    if (!std::isfinite(raw_row) || raw_row < 0.0 || raw_row > 65535.0 || raw_row != std::floor(raw_row))
        return failure(L, "row must be an integer 0..65535");
    if (lua_type(L, 2) != LUA_TTABLE) return failure(L, "fields must be a table");
    CraftToolTweakFields f{};
    const char* bad = nullptr;
    int64_t i64 = 0;
    if (!read_opt_bool_field(L, 2, "is_blocked", f.set_is_blocked, f.is_blocked, bad))
        return failure(L, "is_blocked must be boolean");
    if (!read_opt_int_field(L, 2, "fail_item_row", 0.0, 65535.0, f.set_fail_item_row, i64, bad))
        return failure(L, "fail_item_row must be integer 0..65535");
    if (f.set_fail_item_row) f.fail_item_row = static_cast<uint16_t>(i64);
    if (!f.set_is_blocked && !f.set_fail_item_row)
        return failure(L, "specify is_blocked and/or fail_item_row");
    std::string err;
    if (!apply_craft_tool_tweak(s, static_cast<uint16_t>(raw_row), f, err))
        return failure(L, err.empty() ? "failed applying craft_tool tweak" : err.c_str());
    lua_pushboolean(L, 1);
    return 1;
}

int tweaks_revert_craft_tool(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, "row must be an integer 0..65535");
    const double raw_row = lua_tonumber(L, 1);
    if (!std::isfinite(raw_row) || raw_row < 0.0 || raw_row > 65535.0 || raw_row != std::floor(raw_row))
        return failure(L, "row must be an integer 0..65535");
    std::string err;
    const bool ok = revert_craft_tool_tweak(s, static_cast<uint16_t>(raw_row), err);
    if (!ok && !err.empty()) return failure(L, err.c_str());
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

int tweaks_craft_tool_list(lua_State* L) {
    auto& s = script(L);
    lua_newtable(L);
    int idx = 1;
    for (const auto& [row, orig] : s.owner.craft_tool_tweak_originals) {
        lua_createtable(L, 0, 4);
        number_field(L, "row", static_cast<double>(row));
        CraftToolTweakFields cur = orig.orig;
        lua_newtable(L);
        int oidx = 1;
        for (const auto& ov : s.owner.craft_tool_tweaks) {
            if (ov.row != row || !ov.script) continue;
            if (ov.fields.set_is_blocked) cur.is_blocked = ov.fields.is_blocked;
            if (ov.fields.set_fail_item_row) cur.fail_item_row = ov.fields.fail_item_row;
            lua_pushlstring(L, ov.script->folder.data(), ov.script->folder.size());
            lua_rawseti(L, -2, oidx++);
        }
        lua_setfield(L, -2, "owners");
        lua_pushboolean(L, cur.is_blocked ? 1 : 0); lua_setfield(L, -2, "is_blocked");
        number_field(L, "fail_item_row", static_cast<double>(cur.fail_item_row));
        lua_rawseti(L, -2, idx++);
    }
    return 1;
}

int tweaks_set_recipe(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, "row must be an integer 0..65535");
    const double raw_row = lua_tonumber(L, 1);
    if (!std::isfinite(raw_row) || raw_row < 0.0 || raw_row > 65535.0 || raw_row != std::floor(raw_row))
        return failure(L, "row must be an integer 0..65535");
    if (lua_type(L, 2) != LUA_TTABLE) return failure(L, "fields must be a table");
    RecipeTweakFields f{};
    const char* bad = nullptr;
    int64_t i64 = 0;
    if (!read_opt_int_field(L, 2, "craft_tool_row", 0.0, 65535.0, f.set_craft_tool_row, i64, bad))
        return failure(L, "craft_tool_row must be integer 0..65535");
    if (f.set_craft_tool_row) f.craft_tool_row = static_cast<uint16_t>(i64);
    if (!read_opt_int_field(L, 2, "required_knowledge_row", 0.0, 65535.0, f.set_required_knowledge_row, i64, bad))
        return failure(L, "required_knowledge_row must be integer 0..65535");
    if (f.set_required_knowledge_row) f.required_knowledge_row = static_cast<uint16_t>(i64);
    if (!read_opt_bool_field(L, 2, "apply_enchant_level", f.set_apply_enchant_level, f.apply_enchant_level, bad))
        return failure(L, "apply_enchant_level must be boolean");
    lua_getfield(L, 2, "material_count_scale");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return failure(L, "material_count_scale must be finite 0.0..10.0"); }
        const double ms = lua_tonumber(L, -1);
        if (!std::isfinite(ms) || ms < 0.0 || ms > 10.0) { lua_pop(L, 1); return failure(L, "material_count_scale must be finite 0.0..10.0"); }
        f.set_material_count_scale = true;
        f.material_count_scale = static_cast<float>(ms);
    }
    lua_pop(L, 1);
    if (!f.set_craft_tool_row && !f.set_required_knowledge_row &&
        !f.set_apply_enchant_level && !f.set_material_count_scale) {
        return failure(L, "specify craft_tool_row, required_knowledge_row, apply_enchant_level, and/or material_count_scale");
    }
    std::string err;
    if (!apply_recipe_tweak(s, static_cast<uint16_t>(raw_row), f, err))
        return failure(L, err.empty() ? "failed applying recipe tweak" : err.c_str());
    lua_pushboolean(L, 1);
    return 1;
}

int tweaks_revert_recipe(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, "row must be an integer 0..65535");
    const double raw_row = lua_tonumber(L, 1);
    if (!std::isfinite(raw_row) || raw_row < 0.0 || raw_row > 65535.0 || raw_row != std::floor(raw_row))
        return failure(L, "row must be an integer 0..65535");
    std::string err;
    const bool ok = revert_recipe_tweak(s, static_cast<uint16_t>(raw_row), err);
    if (!ok && !err.empty()) return failure(L, err.c_str());
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

int tweaks_recipe_list(lua_State* L) {
    auto& s = script(L);
    lua_newtable(L);
    int idx = 1;
    for (const auto& [row, orig] : s.owner.recipe_tweak_originals) {
        lua_createtable(L, 0, 6);
        number_field(L, "row", static_cast<double>(row));
        RecipeTweakFields cur = orig.orig;
        cur.material_count_scale = 1.0f;
        lua_newtable(L);
        int oidx = 1;
        for (const auto& ov : s.owner.recipe_tweaks) {
            if (ov.row != row || !ov.script) continue;
            if (ov.fields.set_craft_tool_row) cur.craft_tool_row = ov.fields.craft_tool_row;
            if (ov.fields.set_required_knowledge_row) cur.required_knowledge_row = ov.fields.required_knowledge_row;
            if (ov.fields.set_apply_enchant_level) cur.apply_enchant_level = ov.fields.apply_enchant_level;
            if (ov.fields.set_material_count_scale) cur.material_count_scale = ov.fields.material_count_scale;
            lua_pushlstring(L, ov.script->folder.data(), ov.script->folder.size());
            lua_rawseti(L, -2, oidx++);
        }
        lua_setfield(L, -2, "owners");
        number_field(L, "craft_tool_row", static_cast<double>(cur.craft_tool_row));
        number_field(L, "required_knowledge_row", static_cast<double>(cur.required_knowledge_row));
        lua_pushboolean(L, cur.apply_enchant_level ? 1 : 0); lua_setfield(L, -2, "apply_enchant_level");
        number_field(L, "material_count_scale", static_cast<double>(cur.material_count_scale));
        lua_rawseti(L, -2, idx++);
    }
    return 1;
}

void push_table_row_hit(lua_State* L, const TableRowHit& h) {
    lua_createtable(L, 0, 14);
    number_field(L, "row", static_cast<double>(h.row));
    number_field(L, "key", static_cast<double>(h.key));
    lua_pushlstring(L, h.internal_name.data(), h.internal_name.size());
    lua_setfield(L, -2, "name");
    if (!h.display_name.empty()) {
        lua_pushlstring(L, h.display_name.data(), h.display_name.size());
        lua_setfield(L, -2, "display_name");
    }
    if (h.has_is_farm_animal) { lua_pushboolean(L, h.is_farm_animal ? 1 : 0); lua_setfield(L, -2, "is_farm_animal"); }
    if (h.has_status_group_row) number_field(L, "status_group_row", static_cast<double>(h.status_group_row));
    if (h.has_apply_type) number_field(L, "apply_type", static_cast<double>(h.apply_type));
    if (h.has_use_global_timer) { lua_pushboolean(L, h.use_global_timer ? 1 : 0); lua_setfield(L, -2, "use_global_timer"); }
    if (h.has_min_level) number_field(L, "min_level", static_cast<double>(h.min_level));
    if (h.has_max_level) number_field(L, "max_level", static_cast<double>(h.max_level));
    if (h.has_is_blocked) { lua_pushboolean(L, h.is_blocked ? 1 : 0); lua_setfield(L, -2, "is_blocked"); }
    if (h.has_fixed_price) { lua_pushboolean(L, h.fixed_price ? 1 : 0); lua_setfield(L, -2, "fixed_price"); }
    if (h.has_store_type) number_field(L, "store_type", static_cast<double>(h.store_type));
    if (h.has_reduce_price_by_looted_dead_body) {
        lua_pushboolean(L, h.reduce_price_by_looted_dead_body ? 1 : 0);
        lua_setfield(L, -2, "reduce_price_by_looted_dead_body");
    }
    if (h.has_reset_day) number_field(L, "reset_day", static_cast<double>(h.reset_day));
    if (h.has_reset_hour) number_field(L, "reset_hour", static_cast<double>(h.reset_hour));
    if (h.has_sellable_stock_count) number_field(L, "sellable_stock_count", static_cast<double>(h.sellable_stock_count));
    if (h.has_buyable_stock_count) number_field(L, "buyable_stock_count", static_cast<double>(h.buyable_stock_count));
    if (h.has_sell_percents) number_field(L, "sell_percents", static_cast<double>(h.sell_percents));
    if (h.has_craft_tool_group_row) number_field(L, "craft_tool_group_row", static_cast<double>(h.craft_tool_group_row));
    if (h.has_fail_item_row) number_field(L, "fail_item_row", static_cast<double>(h.fail_item_row));
    if (h.has_craft_tool_row) number_field(L, "craft_tool_row", static_cast<double>(h.craft_tool_row));
    if (h.has_required_knowledge_row) number_field(L, "required_knowledge_row", static_cast<double>(h.required_knowledge_row));
    if (h.has_item_consume_type) number_field(L, "item_consume_type", static_cast<double>(h.item_consume_type));
    if (h.has_apply_enchant_level) { lua_pushboolean(L, h.apply_enchant_level ? 1 : 0); lua_setfield(L, -2, "apply_enchant_level"); }
    if (h.has_fixed_material_count) number_field(L, "fixed_material_count", static_cast<double>(h.fixed_material_count));
    if (h.has_category_row) number_field(L, "category_row", static_cast<double>(h.category_row));
    if (h.has_item_type) number_field(L, "item_type", static_cast<double>(h.item_type));
    if (h.has_max_stack) number_field(L, "max_stack", static_cast<double>(h.max_stack));
    if (h.has_max_durability) number_field(L, "max_durability", static_cast<double>(h.max_durability));
    if (h.has_dyeable) { lua_pushboolean(L, h.dyeable ? 1 : 0); lua_setfield(L, -2, "dyeable"); }
}

template<DataTableKind K>
int data_table_find(lua_State* L) {
    auto& s = script(L);
    if (!s.owner.requirements.search_table)
        return failure(L, "definition table browser adapter unavailable");
    std::string_view query;
    if (!lua_isnoneornil(L, 1)) {
        if (lua_type(L, 1) != LUA_TSTRING) return failure(L, "query must be a string");
        std::size_t qlen = 0;
        const char* qp = lua_tolstring(L, 1, &qlen);
        if (qlen > 256) return failure(L, "query exceeds 256 bytes");
        query = std::string_view(qp, qlen);
    }
    std::size_t limit = 50;
    if (!lua_isnoneornil(L, 2)) {
        if (lua_type(L, 2) != LUA_TNUMBER) return failure(L, "limit must be an integer 1..100");
        const double lv = lua_tonumber(L, 2);
        if (!std::isfinite(lv) || lv < 1.0 || lv > 100.0 || lv != std::floor(lv))
            return failure(L, "limit must be an integer 1..100");
        limit = static_cast<std::size_t>(lv);
    }
    uint32_t cursor = 0;
    if (!lua_isnoneornil(L, 3)) {
        if (lua_type(L, 3) != LUA_TNUMBER) return failure(L, "cursor must be a non-negative integer");
        const double cv = lua_tonumber(L, 3);
        if (!std::isfinite(cv) || cv < 0.0 || cv > 65535.0 || cv != std::floor(cv))
            return failure(L, "cursor must be a non-negative integer");
        cursor = static_cast<uint32_t>(cv);
    }
    std::vector<TableRowHit> hits;
    uint32_t next_cursor = 0;
    std::string err;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.search_table(s.owner.requirements.user, K, query, limit, cursor, hits, next_cursor, err);
    }
    if (!ok)
        return failure(L, err.empty() ? "failed searching definition table" : err.c_str());
    lua_createtable(L, static_cast<int>(hits.size()), 0);
    for (std::size_t i = 0; i < hits.size(); ++i) {
        push_table_row_hit(L, hits[i]);
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    if (next_cursor > 0) lua_pushnumber(L, static_cast<double>(next_cursor));
    else lua_pushnil(L);
    return 2;
}

template<DataTableKind K>
int data_table_info(lua_State* L) {
    auto& s = script(L);
    if (!s.owner.requirements.read_table_row)
        return failure(L, "definition table browser adapter unavailable");
    uint32_t row = 0;
    if (!row_argument(L, 1, row)) return failure(L, "row/id must be an integer from 0 through 65534");
    TableRowHit hit{};
    std::string err;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.read_table_row(s.owner.requirements.user, K, row, hit, err);
    }
    if (!ok)
        return failure(L, err.empty() ? "definition table row unavailable" : err.c_str());
    push_table_row_hit(L, hit);
    return 1;
}

int items_search(lua_State* L) {
    auto& s = script(L);
    if (!s.owner.requirements.search_table)
        return failure(L, "definition table browser adapter unavailable");
    std::string_view query;
    if (!lua_isnoneornil(L, 1)) {
        if (lua_type(L, 1) != LUA_TSTRING) return failure(L, "query must be a string");
        std::size_t qlen = 0;
        const char* qp = lua_tolstring(L, 1, &qlen);
        if (qlen > 256) return failure(L, "query exceeds 256 bytes");
        query = std::string_view(qp, qlen);
    }
    std::size_t limit = 50;
    if (!lua_isnoneornil(L, 2)) {
        if (lua_type(L, 2) != LUA_TNUMBER) return failure(L, "limit must be an integer 1..100");
        const double lv = lua_tonumber(L, 2);
        if (!std::isfinite(lv) || lv < 1.0 || lv > 100.0 || lv != std::floor(lv))
            return failure(L, "limit must be an integer 1..100");
        limit = static_cast<std::size_t>(lv);
    }
    uint32_t cursor = 0;
    if (!lua_isnoneornil(L, 3)) {
        if (lua_type(L, 3) != LUA_TNUMBER) return failure(L, "cursor must be a non-negative integer");
        const double cv = lua_tonumber(L, 3);
        if (!std::isfinite(cv) || cv < 0.0 || cv > 65535.0 || cv != std::floor(cv))
            return failure(L, "cursor must be a non-negative integer");
        cursor = static_cast<uint32_t>(cv);
    }
    bool has_category_filter = false;
    uint16_t filter_category_row = 0;
    bool has_type_filter = false;
    uint8_t filter_item_type = 0;
    if (!lua_isnoneornil(L, 4)) {
        if (lua_type(L, 4) != LUA_TTABLE) return failure(L, "opts must be a table");
        const char* bad = nullptr;
        int64_t i64 = 0;
        if (!read_opt_int_field(L, 4, "category_row", 0.0, 65534.0, has_category_filter, i64, bad))
            return failure(L, "category_row must be an integer 0..65534");
        if (has_category_filter) filter_category_row = static_cast<uint16_t>(i64);
        if (!read_opt_int_field(L, 4, "item_type", 0.0, 255.0, has_type_filter, i64, bad))
            return failure(L, "item_type must be an integer 0..255");
        if (has_type_filter) filter_item_type = static_cast<uint8_t>(i64);
    }

    std::vector<TableRowHit> out_hits;
    uint32_t final_next_cursor = 0;
    std::string err;
    bool search_ok = true;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        if (!has_category_filter && !has_type_filter) {
            search_ok = s.owner.requirements.search_table(
                s.owner.requirements.user, DataTableKind::Items, query, limit, cursor, out_hits, final_next_cursor, err);
        } else {
            uint32_t cur = cursor;
            for (int chunk_idx = 0; chunk_idx < 16 && out_hits.size() < limit; ++chunk_idx) {
                std::vector<TableRowHit> chunk;
                uint32_t next_c = 0;
                if (!s.owner.requirements.search_table(
                        s.owner.requirements.user, DataTableKind::Items, query, 100, cur, chunk, next_c, err)) {
                    search_ok = false;
                    break;
                }
                bool filled = false;
                for (std::size_t j = 0; j < chunk.size(); ++j) {
                    const auto& h = chunk[j];
                    if (has_category_filter && (!h.has_category_row || h.category_row != filter_category_row)) continue;
                    if (has_type_filter && (!h.has_item_type || h.item_type != filter_item_type)) continue;
                    out_hits.push_back(h);
                    if (out_hits.size() >= limit) {
                        final_next_cursor = (j + 1 < chunk.size()) ? chunk[j + 1].row : next_c;
                        filled = true;
                        break;
                    }
                }
                if (!filled) final_next_cursor = next_c;
                if (filled || next_c == 0 || next_c == cur) break;
                cur = next_c;
                if (chunk_idx == 15) final_next_cursor = cur;
            }
        }
    }
    if (!search_ok)
        return failure(L, err.empty() ? "failed searching items table" : err.c_str());

    lua_createtable(L, static_cast<int>(out_hits.size()), 0);
    for (std::size_t i = 0; i < out_hits.size(); ++i) {
        push_table_row_hit(L, out_hits[i]);
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    if (final_next_cursor > 0) lua_pushnumber(L, static_cast<double>(final_next_cursor));
    else lua_pushnil(L);
    return 2;
}

void push_quest_entry(lua_State* L, const QuestStatusEntry& e) {
    lua_createtable(L, 0, 8);
    number_field(L, "key", static_cast<double>(e.key));
    if (e.has_row) number_field(L, "row", static_cast<double>(e.row));
    number_field(L, "state", static_cast<double>(e.state));
    lua_pushboolean(L, e.started ? 1 : 0); lua_setfield(L, -2, "started");
    lua_pushboolean(L, e.completed ? 1 : 0); lua_setfield(L, -2, "completed");
    number_field(L, "completion_seconds", static_cast<double>(e.completion_seconds));
    if (!e.name.empty()) {
        lua_pushlstring(L, e.name.data(), e.name.size()); lua_setfield(L, -2, "name");
    }
    if (!e.display_name.empty()) {
        lua_pushlstring(L, e.display_name.data(), e.display_name.size()); lua_setfield(L, -2, "display_name");
    }
}

void push_sublevel_entry(lua_State* L, const SubLevelEntry& e) {
    lua_createtable(L, 0, e.has_bounds ? 4 : 2);
    number_field(L, "key", static_cast<double>(e.key));
    number_field(L, "level", static_cast<double>(e.level));
    if (e.has_bounds) {
        number_field(L, "min_level", static_cast<double>(e.min_level));
        number_field(L, "max_level", static_cast<double>(e.max_level));
    }
}

int buffs_active(lua_State* L) {
    const int top = lua_gettop(L);
    if (top > 1) return failure(L, "active accepts at most 1 optional actor_key argument");
    uint32_t actor_key = 0;
    if (top == 1 && !lua_isnil(L, 1)) {
        if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, "actor_key must be an integer 1..4294967295");
        const double raw = lua_tonumber(L, 1);
        if (!std::isfinite(raw) || raw < 1.0 || raw > 4294967295.0 || raw != std::floor(raw))
            return failure(L, "actor_key must be an integer 1..4294967295");
        actor_key = static_cast<uint32_t>(raw);
    }
    auto& s = script(L);
    if (!s.owner.world_ready.load(std::memory_order_acquire))
        return failure(L, "world is not ready");
    if (!s.owner.requirements.read_active_buffs)
        return failure(L, "active buff reader unavailable");
    std::vector<ActiveBuffEntry> list;
    std::string err;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        if (!s.owner.requirements.read_active_buffs(s.owner.requirements.user, actor_key, list, err))
            return failure(L, err.empty() ? "failed reading active buffs" : err.c_str());
    }
    lua_createtable(L, static_cast<int>(list.size()), 0);
    for (std::size_t i = 0; i < list.size(); ++i) {
        const auto& b = list[i];
        lua_createtable(L, 0, 7);
        if (b.buff_row != 0xFFFFu) number_field(L, "buff_row", static_cast<double>(b.buff_row));
        if (b.skill_row != 0xFFFFu) number_field(L, "skill_row", static_cast<double>(b.skill_row));
        number_field(L, "sub_index", static_cast<double>(b.sub_index));
        number_field(L, "level", static_cast<double>(b.level));
        number_field(L, "uid", static_cast<double>(b.uid));
        lua_pushboolean(L, b.is_skill ? 1 : 0); lua_setfield(L, -2, "is_skill");
        if (!b.name.empty()) {
            lua_pushlstring(L, b.name.data(), b.name.size()); lua_setfield(L, -2, "name");
        }
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    return 1;
}

int quests_status(lua_State* L) {
    auto& s = script(L);
    if (!s.owner.world_ready.load(std::memory_order_acquire))
        return failure(L, "world is not ready");
    if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, "id must be an integer 0..4294967295");
    const double raw = lua_tonumber(L, 1);
    if (!std::isfinite(raw) || raw < 0.0 || raw > 4294967295.0 || raw != std::floor(raw))
        return failure(L, "id must be an integer 0..4294967295");
    if (!s.owner.requirements.read_quest_status)
        return failure(L, "quest status reader unavailable");
    QuestStatusEntry entry{};
    std::string err;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.read_quest_status(s.owner.requirements.user, static_cast<uint32_t>(raw), entry, err);
    }
    if (!ok)
        return failure(L, err.empty() ? "failed reading quest status" : err.c_str());
    push_quest_entry(L, entry);
    return 1;
}

int quests_active(lua_State* L) {
    const int argc = lua_gettop(L);
    if (argc > 1) return failure(L, "active takes at most one boolean argument (include_completed)");
    bool include_completed = true;
    if (argc == 1 && !lua_isnil(L, 1)) {
        if (lua_type(L, 1) != LUA_TBOOLEAN)
            return failure(L, "include_completed must be a boolean");
        include_completed = (lua_toboolean(L, 1) != 0);
    }
    auto& s = script(L);
    if (!s.owner.world_ready.load(std::memory_order_acquire))
        return failure(L, "world is not ready");
    if (!s.owner.requirements.read_active_quests)
        return failure(L, "active quests reader unavailable");
    std::vector<QuestStatusEntry> list;
    std::string err;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.read_active_quests(s.owner.requirements.user, list, err);
    }
    if (!ok)
        return failure(L, err.empty() ? "failed reading active quests" : err.c_str());
    int pushed = 0;
    lua_createtable(L, static_cast<int>(list.size()), 0);
    for (const auto& entry : list) {
        if (!include_completed && (!entry.started || entry.completed)) continue;
        push_quest_entry(L, entry);
        lua_rawseti(L, -2, ++pushed);
    }
    return 1;
}

int factions_agreement(lua_State* L) {
    auto& s = script(L);
    if (!s.owner.world_ready.load(std::memory_order_acquire))
        return failure(L, "world is not ready");
    if (lua_type(L, 1) != LUA_TNUMBER || lua_type(L, 2) != LUA_TNUMBER)
        return failure(L, "faction_a and faction_b must be integers 0..65535");
    const double ra = lua_tonumber(L, 1);
    const double rb = lua_tonumber(L, 2);
    if (!std::isfinite(ra) || ra < 0.0 || ra > 65535.0 || ra != std::floor(ra) ||
        !std::isfinite(rb) || rb < 0.0 || rb > 65535.0 || rb != std::floor(rb))
        return failure(L, "faction_a and faction_b must be integers 0..65535");
    if (!s.owner.requirements.read_faction_agreement)
        return failure(L, "faction agreement reader unavailable");
    uint8_t ag = 4;
    std::string err;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        if (!s.owner.requirements.read_faction_agreement(
                s.owner.requirements.user, static_cast<uint16_t>(ra), static_cast<uint16_t>(rb), ag, err))
            return failure(L, err.empty() ? "failed reading faction agreement" : err.c_str());
    }
    lua_pushinteger(L, static_cast<lua_Integer>(ag));
    return 1;
}

int skills_sublevels(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "sublevels takes no arguments");
    auto& s = script(L);
    if (!s.owner.world_ready.load(std::memory_order_acquire))
        return failure(L, "world is not ready");
    if (!s.owner.requirements.read_sublevels)
        return failure(L, "sublevel reader unavailable");
    std::vector<SubLevelEntry> list;
    std::string err;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.read_sublevels(s.owner.requirements.user, list, err);
    }
    if (!ok)
        return failure(L, err.empty() ? "failed reading skill sublevels" : err.c_str());
    lua_createtable(L, static_cast<int>(list.size()), 0);
    for (std::size_t i = 0; i < list.size(); ++i) {
        push_sublevel_entry(L, list[i]);
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    return 1;
}

int skills_sublevel(lua_State* L) {
    auto& s = script(L);
    if (!s.owner.world_ready.load(std::memory_order_acquire))
        return failure(L, "world is not ready");
    if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, "key must be an integer 0..4294967295");
    const double rk = lua_tonumber(L, 1);
    if (!std::isfinite(rk) || rk < 0.0 || rk > 4294967295.0 || rk != std::floor(rk))
        return failure(L, "key must be an integer 0..4294967295");
    if (!s.owner.requirements.read_sublevels)
        return failure(L, "sublevel reader unavailable");
    std::vector<SubLevelEntry> list;
    std::string err;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.read_sublevels(s.owner.requirements.user, list, err);
    }
    if (!ok)
        return failure(L, err.empty() ? "failed reading skill sublevels" : err.c_str());
    const uint32_t want = static_cast<uint32_t>(rk);
    for (const auto& e : list) {
        if (e.key == want) {
            push_sublevel_entry(L, e);
            return 1;
        }
    }
    lua_pushnil(L);
    return 1;
}

int appearance_equipped_dyes(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "equipped_dyes takes no arguments");
    auto& s = script(L);
    if (!s.owner.world_ready.load(std::memory_order_acquire))
        return failure(L, "world is not ready");
    if (!s.owner.requirements.read_equipped_dyes)
        return failure(L, "equipped dyes reader unavailable");
    std::vector<EquippedItemDyes> list;
    std::string err;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.read_equipped_dyes(s.owner.requirements.user, list, err);
    }
    if (!ok)
        return failure(L, err.empty() ? "failed reading equipped dyes" : err.c_str());
    lua_createtable(L, static_cast<int>(list.size()), 0);
    for (std::size_t i = 0; i < list.size(); ++i) {
        const auto& slot = list[i];
        lua_createtable(L, 0, 3);
        number_field(L, "slot_tag", static_cast<double>(slot.slot_tag));
        number_field(L, "item_row", static_cast<double>(slot.item_row));
        lua_createtable(L, static_cast<int>(slot.dyes.size()), 0);
        for (std::size_t j = 0; j < slot.dyes.size(); ++j) {
            const auto& d = slot.dyes[j];
            lua_createtable(L, 0, 4);
            number_field(L, "color_id", static_cast<double>(d.color_id));
            number_field(L, "sub_index", static_cast<double>(d.sub_index));
            number_field(L, "channel", static_cast<double>(d.channel));
            lua_createtable(L, 6, 0);
            for (int p = 0; p < 6; ++p) {
                lua_pushinteger(L, d.params[p]);
                lua_rawseti(L, -2, p + 1);
            }
            lua_setfield(L, -2, "params");
            lua_rawseti(L, -2, static_cast<int>(j + 1));
        }
        lua_setfield(L, -2, "dyes");
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    return 1;
}

int appearance_visual_items(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "visual_items takes no arguments");
    auto& s = script(L);
    if (!s.owner.world_ready.load(std::memory_order_acquire))
        return failure(L, "world is not ready");
    if (!s.owner.requirements.read_visual_equip_items)
        return failure(L, "visual equip items reader unavailable");
    std::vector<VisualEquipSlotEntry> list;
    std::string err;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.read_visual_equip_items(s.owner.requirements.user, list, err);
    }
    if (!ok)
        return failure(L, err.empty() ? "failed reading visual equip items" : err.c_str());
    lua_createtable(L, static_cast<int>(list.size()), 0);
    for (std::size_t i = 0; i < list.size(); ++i) {
        const auto& grp = list[i];
        lua_createtable(L, 0, 2);
        number_field(L, "slot_tag", static_cast<double>(grp.slot_tag));
        lua_createtable(L, static_cast<int>(grp.items.size()), 0);
        for (std::size_t j = 0; j < grp.items.size(); ++j) {
            const auto& rec = grp.items[j];
            lua_createtable(L, 0, 2);
            number_field(L, "item_row", static_cast<double>(rec.item_row));
            number_field(L, "sub_slot", static_cast<double>(rec.sub_slot));
            lua_rawseti(L, -2, static_cast<int>(j + 1));
        }
        lua_setfield(L, -2, "items");
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    return 1;
}

struct VfxUserdata {
    Script* script = nullptr;
    uint64_t generation = 0;
    uint64_t id = 0;
};

bool vfx_finite_float(double v) noexcept {
    return std::isfinite(v) && std::isfinite(static_cast<float>(v));
}

bool vfx_read_opt_float(lua_State* L, int idx, const char* key, bool& has_out, float& out, const char* err_msg,
                        std::string& err_out) {
    lua_getfield(L, idx, key);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        return true;
    }
    if (lua_type(L, -1) != LUA_TNUMBER) {
        lua_pop(L, 1);
        err_out = err_msg;
        return false;
    }
    const double v = lua_tonumber(L, -1);
    lua_pop(L, 1);
    if (!vfx_finite_float(v)) {
        err_out = err_msg;
        return false;
    }
    has_out = true;
    out = static_cast<float>(v);
    return true;
}

bool vfx_read_opt_actor(lua_State* L, int idx, const char* key, std::uintptr_t& out, const char* err_msg,
                        std::string& err_out) {
    lua_getfield(L, idx, key);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        return true;
    }
    if (lua_type(L, -1) != LUA_TNUMBER) {
        lua_pop(L, 1);
        err_out = err_msg;
        return false;
    }
    const double av = lua_tonumber(L, -1);
    lua_pop(L, 1);
    if (!std::isfinite(av) || av < 0.0 || av > exact_integer || av != std::floor(av)) {
        err_out = err_msg;
        return false;
    }
    out = static_cast<std::uintptr_t>(av);
    return true;
}

bool vfx_validate_path(const char* p, std::size_t len, std::string& out, std::string& err_out) {
    if (!p || len == 0) {
        err_out = "effect path must not be empty";
        return false;
    }
    if (len > 256) {
        err_out = "effect path must not exceed 256 bytes";
        return false;
    }
    if (std::memchr(p, 0, len) != nullptr) {
        err_out = "effect path must not contain embedded NUL";
        return false;
    }
    bool all_ws = true;
    for (std::size_t i = 0; i < len; ++i) {
        if (!std::isspace(static_cast<unsigned char>(p[i]))) {
            all_ws = false;
            break;
        }
    }
    if (all_ws) {
        err_out = "effect path must not be empty";
        return false;
    }
    out.assign(p, len);
    return true;
}

bool vfx_read_opt_string(lua_State* L, int idx, const char* key, bool& has_out, std::string& out, const char* err_msg,
                         std::string& err_out) {
    lua_getfield(L, idx, key);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        return true;
    }
    if (lua_type(L, -1) != LUA_TSTRING) {
        lua_pop(L, 1);
        err_out = err_msg;
        return false;
    }
    std::size_t len = 0;
    const char* p = lua_tolstring(L, -1, &len);
    if (!p || len > 256 || std::memchr(p, 0, len) != nullptr) {
        lua_pop(L, 1);
        err_out = err_msg;
        return false;
    }
    out.assign(p, len);
    lua_pop(L, 1);
    has_out = true;
    return true;
}

bool vfx_read_opt_bool(lua_State* L, int idx, const char* key, bool& has_out, bool& out, const char* err_msg,
                       std::string& err_out) {
    lua_getfield(L, idx, key);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        return true;
    }
    if (lua_type(L, -1) != LUA_TBOOLEAN) {
        lua_pop(L, 1);
        err_out = err_msg;
        return false;
    }
    out = (lua_toboolean(L, -1) != 0);
    lua_pop(L, 1);
    has_out = true;
    return true;
}

bool vfx_read_opt_rgb(lua_State* L, int idx, const char* key, float max_val,
                      bool& has_out, float& out_r, float& out_g, float& out_b, std::string& err_out) {
    lua_getfield(L, idx, key);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        return true;
    }
    const int tp = lua_type(L, -1);
    if (tp == LUA_TSTRING) {
        std::size_t len = 0;
        const char* p = lua_tolstring(L, -1, &len);
        auto hex_byte = [](const char* s, uint8_t& out) noexcept -> bool {
            auto nib = [](char c) noexcept -> int {
                if (c >= '0' && c <= '9') return c - '0';
                if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
                if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
                return -1;
            };
            const int hi = nib(s[0]), lo = nib(s[1]);
            if (hi < 0 || lo < 0) return false;
            out = static_cast<uint8_t>((hi << 4) | lo);
            return true;
        };
        uint8_t rb = 0, gb = 0, bb = 0, ab = 255;
        const bool ok_len = (p != nullptr) && ((len == 7 || len == 9) && p[0] == '#');
        const bool ok_hex = ok_len && hex_byte(p + 1, rb) && hex_byte(p + 3, gb) && hex_byte(p + 5, bb) &&
                            (len == 7 || hex_byte(p + 7, ab));
        lua_pop(L, 1);
        if (!ok_hex) {
            err_out = std::string(key) + " must be #RRGGBB, #RRGGBBAA, or an {r, g, b} table";
            return false;
        }
        out_r = static_cast<float>(rb) / 255.0f;
        out_g = static_cast<float>(gb) / 255.0f;
        out_b = static_cast<float>(bb) / 255.0f;
        has_out = true;
        return true;
    }
    if (tp != LUA_TTABLE) {
        lua_pop(L, 1);
        err_out = std::string(key) + " must be #RRGGBB, #RRGGBBAA, or an {r, g, b} table";
        return false;
    }
    const int tbl = lua_gettop(L);
    float rv = 0.0f, gv = 0.0f, bv = 0.0f;
    bool hr = false, hg = false, hb = false;
    auto read_chan = [&](const char* name, int pos_i, bool& h, float& v) -> bool {
        lua_getfield(L, tbl, name);
        if (!lua_isnil(L, -1)) {
            if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return false; }
            const double d = lua_tonumber(L, -1);
            lua_pop(L, 1);
            if (!std::isfinite(d) || d < 0.0 || d > static_cast<double>(max_val)) return false;
            v = static_cast<float>(d);
            h = true;
            return true;
        }
        lua_pop(L, 1);
        lua_rawgeti(L, tbl, pos_i);
        if (!lua_isnil(L, -1)) {
            if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return false; }
            const double d = lua_tonumber(L, -1);
            lua_pop(L, 1);
            if (!std::isfinite(d) || d < 0.0 || d > static_cast<double>(max_val)) return false;
            v = static_cast<float>(d);
            h = true;
            return true;
        }
        lua_pop(L, 1);
        return false;
    };
    const bool ok = read_chan("r", 1, hr, rv) && read_chan("g", 2, hg, gv) && read_chan("b", 3, hb, bv);
    lua_pop(L, 1);
    if (!ok || !hr || !hg || !hb) {
        err_out = std::string(key) + " table channels must be finite numbers in 0.0.." + std::to_string(static_cast<int>(max_val));
        return false;
    }
    out_r = rv;
    out_g = gv;
    out_b = bv;
    has_out = true;
    return true;
}

bool vfx_read_vec3_table(lua_State* L, int idx, const char* field, const char* k1, const char* k2, const char* k3,
                         bool allow_xyz_alias, bool allow_partial_named, bool& has_out,
                         float& out_x, float& out_y, float& out_z, const char* err_msg, std::string& err_out) {
    lua_getfield(L, idx, field);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        return true;
    }
    if (lua_type(L, -1) != LUA_TTABLE) {
        lua_pop(L, 1);
        err_out = err_msg;
        return false;
    }
    const int tbl = lua_gettop(L);
    bool pos_present[3]{};
    double pos_vals[3]{};
    bool any_pos = false;
    bool bad_pos = false;
    for (int i = 0; i < 3; ++i) {
        lua_rawgeti(L, tbl, i + 1);
        if (!lua_isnil(L, -1)) {
            any_pos = true;
            if (lua_type(L, -1) != LUA_TNUMBER) {
                bad_pos = true;
            } else {
                const double v = lua_tonumber(L, -1);
                if (!vfx_finite_float(v)) bad_pos = true;
                else {
                    pos_present[i] = true;
                    pos_vals[i] = v;
                }
            }
        }
        lua_pop(L, 1);
    }
    if (any_pos) {
        lua_pop(L, 1);
        if (bad_pos || !pos_present[0] || !pos_present[1] || !pos_present[2]) {
            err_out = err_msg;
            return false;
        }
        has_out = true;
        out_x = static_cast<float>(pos_vals[0]);
        out_y = static_cast<float>(pos_vals[1]);
        out_z = static_cast<float>(pos_vals[2]);
        return true;
    }

    bool h1 = false, h2 = false, h3 = false;
    float v1 = 0.0f, v2 = 0.0f, v3 = 0.0f;
    if (!vfx_read_opt_float(L, tbl, k1, h1, v1, err_msg, err_out) ||
        !vfx_read_opt_float(L, tbl, k2, h2, v2, err_msg, err_out) ||
        !vfx_read_opt_float(L, tbl, k3, h3, v3, err_msg, err_out)) {
        lua_pop(L, 1);
        return false;
    }
    if (allow_xyz_alias) {
        if (!h1 && std::strcmp(k1, "x") != 0 && !vfx_read_opt_float(L, tbl, "x", h1, v1, err_msg, err_out)) {
            lua_pop(L, 1);
            return false;
        }
        if (!h2 && std::strcmp(k2, "y") != 0 && !vfx_read_opt_float(L, tbl, "y", h2, v2, err_msg, err_out)) {
            lua_pop(L, 1);
            return false;
        }
        if (!h3 && std::strcmp(k3, "z") != 0 && !vfx_read_opt_float(L, tbl, "z", h3, v3, err_msg, err_out)) {
            lua_pop(L, 1);
            return false;
        }
    }
    lua_pop(L, 1);
    if (allow_partial_named) {
        if (!h1 && !h2 && !h3) {
            err_out = err_msg;
            return false;
        }
    } else if (!h1 || !h2 || !h3) {
        err_out = err_msg;
        return false;
    }
    has_out = true;
    out_x = v1;
    out_y = v2;
    out_z = v3;
    return true;
}

bool vfx_read_quat_table(lua_State* L, int idx, const char* field, bool& has_out,
                         float& out_qx, float& out_qy, float& out_qz, float& out_qw,
                         const char* err_msg, std::string& err_out) {
    lua_getfield(L, idx, field);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        return true;
    }
    if (lua_type(L, -1) != LUA_TTABLE) {
        lua_pop(L, 1);
        err_out = err_msg;
        return false;
    }
    const int tbl = lua_gettop(L);
    bool pos_present[4]{};
    double pos_vals[4]{};
    bool any_pos = false;
    bool bad_pos = false;
    for (int i = 0; i < 4; ++i) {
        lua_rawgeti(L, tbl, i + 1);
        if (!lua_isnil(L, -1)) {
            any_pos = true;
            if (lua_type(L, -1) != LUA_TNUMBER) {
                bad_pos = true;
            } else {
                const double v = lua_tonumber(L, -1);
                if (!vfx_finite_float(v)) bad_pos = true;
                else {
                    pos_present[i] = true;
                    pos_vals[i] = v;
                }
            }
        }
        lua_pop(L, 1);
    }
    if (any_pos) {
        lua_pop(L, 1);
        if (bad_pos || !pos_present[0] || !pos_present[1] || !pos_present[2] || !pos_present[3]) {
            err_out = err_msg;
            return false;
        }
        has_out = true;
        out_qx = static_cast<float>(pos_vals[0]);
        out_qy = static_cast<float>(pos_vals[1]);
        out_qz = static_cast<float>(pos_vals[2]);
        out_qw = static_cast<float>(pos_vals[3]);
        return true;
    }

    bool hqx = false, hqy = false, hqz = false, hqw = false;
    float qx = 0.0f, qy = 0.0f, qz = 0.0f, qw = 1.0f;
    if (!vfx_read_opt_float(L, tbl, "qx", hqx, qx, err_msg, err_out) ||
        !vfx_read_opt_float(L, tbl, "qy", hqy, qy, err_msg, err_out) ||
        !vfx_read_opt_float(L, tbl, "qz", hqz, qz, err_msg, err_out) ||
        !vfx_read_opt_float(L, tbl, "qw", hqw, qw, err_msg, err_out)) {
        lua_pop(L, 1);
        return false;
    }
    if ((!hqx && !vfx_read_opt_float(L, tbl, "x", hqx, qx, err_msg, err_out)) ||
        (!hqy && !vfx_read_opt_float(L, tbl, "y", hqy, qy, err_msg, err_out)) ||
        (!hqz && !vfx_read_opt_float(L, tbl, "z", hqz, qz, err_msg, err_out)) ||
        (!hqw && !vfx_read_opt_float(L, tbl, "w", hqw, qw, err_msg, err_out))) {
        lua_pop(L, 1);
        return false;
    }
    lua_pop(L, 1);
    if (!hqx || !hqy || !hqz || !hqw) {
        err_out = err_msg;
        return false;
    }
    has_out = true;
    out_qx = qx;
    out_qy = qy;
    out_qz = qz;
    out_qw = qw;
    return true;
}

void vfx_euler_deg_to_quat(double rx_deg, double ry_deg, double rz_deg,
                           float& qx, float& qy, float& qz, float& qw) noexcept {
    constexpr double kHalfRad = 3.14159265358979323846 / 360.0;
    const double hx = rx_deg * kHalfRad;
    const double hy = ry_deg * kHalfRad;
    const double hz = rz_deg * kHalfRad;
    const double cx = std::cos(hx), sx = std::sin(hx);
    const double cy = std::cos(hy), sy = std::sin(hy);
    const double cz = std::cos(hz), sz = std::sin(hz);
    qw = static_cast<float>(cy * cx * cz + sy * sx * sz);
    qx = static_cast<float>(cy * sx * cz + sy * cx * sz);
    qy = static_cast<float>(sy * cx * cz - cy * sx * sz);
    qz = static_cast<float>(cy * cx * sz - sy * sx * cz);
}

bool vfx_parse_transform_fields(lua_State* L, int idx, bool is_spawn,
                                VfxTransformParams& xf, std::string& err) {
    bool has_pos_tbl = false;
    float pvx = 0.0f, pvy = 0.0f, pvz = 0.0f;
    if (!vfx_read_vec3_table(L, idx, "pos", "x", "y", "z", false, false,
                             has_pos_tbl, pvx, pvy, pvz, "pos must be {x, y, z} or {1, 2, 3} of finite numbers", err))
        return false;
    if (has_pos_tbl) {
        xf.has_pos = true;
        xf.x = pvx; xf.y = pvy; xf.z = pvz;
    }
    bool has_x = false, has_y = false, has_z = false;
    float vx = 0.0f, vy = 0.0f, vz = 0.0f;
    if (!vfx_read_opt_float(L, idx, "x", has_x, vx, "x must be a finite number", err) ||
        !vfx_read_opt_float(L, idx, "y", has_y, vy, "y must be a finite number", err) ||
        !vfx_read_opt_float(L, idx, "z", has_z, vz, "z must be a finite number", err))
        return false;
    if (has_x || has_y || has_z) {
        if (!has_x || !has_y || !has_z) {
            err = "x, y, and z must all be provided together";
            return false;
        }
        xf.has_pos = true;
        xf.x = vx; xf.y = vy; xf.z = vz;
    }

    bool has_quat_tbl = false;
    float tqx = 0.0f, tqy = 0.0f, tqz = 0.0f, tqw = 1.0f;
    if (!vfx_read_quat_table(L, idx, "quat", has_quat_tbl, tqx, tqy, tqz, tqw,
                             "quat must be {qx, qy, qz, qw}, {x, y, z, w}, or {1, 2, 3, 4} of finite numbers", err))
        return false;
    if (has_quat_tbl) {
        xf.has_rot = true;
        xf.qx = tqx; xf.qy = tqy; xf.qz = tqz; xf.qw = tqw;
    }
    bool has_qx = false, has_qy = false, has_qz = false, has_qw = false;
    float qx = 0.0f, qy = 0.0f, qz = 0.0f, qw = 1.0f;
    if (!vfx_read_opt_float(L, idx, "qx", has_qx, qx, "quaternion components must be finite numbers", err) ||
        !vfx_read_opt_float(L, idx, "qy", has_qy, qy, "quaternion components must be finite numbers", err) ||
        !vfx_read_opt_float(L, idx, "qz", has_qz, qz, "quaternion components must be finite numbers", err) ||
        !vfx_read_opt_float(L, idx, "qw", has_qw, qw, "quaternion components must be finite numbers", err))
        return false;
    if (has_qx || has_qy || has_qz || has_qw) {
        if (!has_qx || !has_qy || !has_qz || !has_qw) {
            err = "qx, qy, qz, and qw must all be provided together";
            return false;
        }
        xf.has_rot = true;
        xf.qx = qx; xf.qy = qy; xf.qz = qz; xf.qw = qw;
    } else if (!xf.has_rot) {
        bool has_rot_tbl = false;
        float rx = 0.0f, ry = 0.0f, rz = 0.0f;
        if (!vfx_read_vec3_table(L, idx, "rot", "rx", "ry", "rz", true, true,
                                 has_rot_tbl, rx, ry, rz, "rot must be {rx, ry, rz}, {x, y, z}, or {1, 2, 3} of finite numbers", err))
            return false;
        bool has_rx = false, has_ry = false, has_rz = false;
        if (!vfx_read_opt_float(L, idx, "rx", has_rx, rx, "rx/ry/rz angles must be finite numbers", err) ||
            !vfx_read_opt_float(L, idx, "ry", has_ry, ry, "rx/ry/rz angles must be finite numbers", err) ||
            !vfx_read_opt_float(L, idx, "rz", has_rz, rz, "rx/ry/rz angles must be finite numbers", err))
            return false;
        if (has_rot_tbl || has_rx || has_ry || has_rz) {
            xf.has_rot = true;
            vfx_euler_deg_to_quat(rx, ry, rz, xf.qx, xf.qy, xf.qz, xf.qw);
        }
    }

    float sx = 1.0f, sy = 1.0f, sz = 1.0f;
    lua_getfield(L, idx, "scale");
    if (!lua_isnil(L, -1)) {
        const int st = lua_type(L, -1);
        if (st == LUA_TNUMBER) {
            const double v = lua_tonumber(L, -1);
            lua_pop(L, 1);
            if (!std::isfinite(v) || v < 0.01 || v > 50.0) {
                err = "scale must be a finite number from 0.01 through 50.0";
                return false;
            }
            sx = sy = sz = static_cast<float>(v);
            xf.has_scale = true;
        } else if (st == LUA_TTABLE) {
            lua_pop(L, 1);
            bool has_scale_tbl = false;
            if (!vfx_read_vec3_table(L, idx, "scale", "scale_x", "scale_y", "scale_z", true, false,
                                     has_scale_tbl, sx, sy, sz,
                                     "scale table must be {x, y, z}, {scale_x, scale_y, scale_z}, or {1, 2, 3} from 0.01 through 50.0", err))
                return false;
            if (sx < 0.01f || sx > 50.0f || sy < 0.01f || sy > 50.0f || sz < 0.01f || sz > 50.0f) {
                err = "scale factors must be finite numbers from 0.01 through 50.0";
                return false;
            }
            xf.has_scale = true;
        } else {
            lua_pop(L, 1);
            err = "scale must be a finite number from 0.01 through 50.0 or a 3-component table";
            return false;
        }
    } else {
        lua_pop(L, 1);
    }

    bool has_sx = false, has_sy = false, has_sz = false;
    if (!vfx_read_opt_float(L, idx, "scale_x", has_sx, sx, "scale_x must be a finite number from 0.01 through 50.0", err) ||
        !vfx_read_opt_float(L, idx, "scale_y", has_sy, sy, "scale_y must be a finite number from 0.01 through 50.0", err) ||
        !vfx_read_opt_float(L, idx, "scale_z", has_sz, sz, "scale_z must be a finite number from 0.01 through 50.0", err))
        return false;
    if (has_sx || has_sy || has_sz) {
        if (!has_sx || !has_sy || !has_sz) {
            err = "scale_x, scale_y, and scale_z must all be provided together";
            return false;
        }
        if (sx < 0.01f || sx > 50.0f || sy < 0.01f || sy > 50.0f || sz < 0.01f || sz > 50.0f) {
            err = "scale factors must be finite numbers from 0.01 through 50.0";
            return false;
        }
        xf.has_scale = true;
    }
    if (xf.has_scale || is_spawn) {
        xf.scale_x = sx;
        xf.scale_y = sy;
        xf.scale_z = sz;
    }
    return true;
}

VfxUserdata* check_vfx_ud(lua_State* L) {
    return static_cast<VfxUserdata*>(luaL_checkudata(L, 1, "bsx.vfx"));
}

int vfx_method_id(lua_State* L) {
    const auto* ud = check_vfx_ud(L);
    lua_pushnumber(L, static_cast<double>(ud->id));
    return 1;
}

int vfx_method_alive(lua_State* L) {
    const auto* ud = check_vfx_ud(L);
    auto& s = script(L);
    bool alive = false;
    if (ud->script == &s && ud->generation == s.generation && s.vfx_handles.count(ud->id) != 0 &&
        s.owner.world_ready.load(std::memory_order_acquire) && s.owner.requirements.vfx_is_alive) {
        {
            Watchdog::HostPause pause(s.owner.watchdog);
            alive = s.owner.requirements.vfx_is_alive(s.owner.requirements.user, ud->id);
        }
        if (!alive) s.vfx_handles.erase(ud->id);
    }
    lua_pushboolean(L, alive ? 1 : 0);
    return 1;
}

int vfx_method_set_pos(lua_State* L) {
    const auto* ud = check_vfx_ud(L);
    auto& s = script(L);
    if (!s.changes_allowed || s.console) return failure(L, "effect transforms require script changes approval");
    if (!s.owner.world_ready.load(std::memory_order_acquire)) return failure(L, "world is not ready");
    if (ud->script != &s || ud->generation != s.generation || s.vfx_handles.count(ud->id) == 0)
        return failure(L, "effect handle is inactive");
    if (lua_type(L, 2) != LUA_TNUMBER || lua_type(L, 3) != LUA_TNUMBER || lua_type(L, 4) != LUA_TNUMBER)
        return failure(L, "x, y, z must be finite numbers");
    const double x = lua_tonumber(L, 2), y = lua_tonumber(L, 3), z = lua_tonumber(L, 4);
    if (!vfx_finite_float(x) || !vfx_finite_float(y) || !vfx_finite_float(z))
        return failure(L, "x, y, z must be finite numbers");
    if (!s.owner.requirements.vfx_set_transform) return failure(L, "native VFX transform unavailable");
    VfxTransformParams xf{};
    xf.has_pos = true;
    xf.x = static_cast<float>(x);
    xf.y = static_cast<float>(y);
    xf.z = static_cast<float>(z);
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.vfx_set_transform(s.owner.requirements.user, ud->id, xf, reason);
    }
    if (!ok) {
        return failure(L, reason.empty() ? "failed to move effect" : reason.c_str());
    }
    lua_pushboolean(L, 1);
    return 1;
}

int vfx_method_set_transform(lua_State* L) {
    const auto* ud = check_vfx_ud(L);
    auto& s = script(L);
    if (!s.changes_allowed || s.console) return failure(L, "effect transforms require script changes approval");
    if (!s.owner.world_ready.load(std::memory_order_acquire)) return failure(L, "world is not ready");
    if (ud->script != &s || ud->generation != s.generation || s.vfx_handles.count(ud->id) == 0)
        return failure(L, "effect handle is inactive");
    if (lua_type(L, 2) != LUA_TTABLE) return failure(L, "opts table required");
    VfxTransformParams xf{};
    std::string err;
    if (!vfx_parse_transform_fields(L, 2, false, xf, err)) return failure(L, err.c_str());
    if (!xf.has_pos && !xf.has_rot && !xf.has_scale)
        return failure(L, "opts must include position, rotation, or scale fields");
    if (!s.owner.requirements.vfx_set_transform) return failure(L, "native VFX transform unavailable");
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.vfx_set_transform(s.owner.requirements.user, ud->id, xf, err);
    }
    if (!ok) {
        return failure(L, err.empty() ? "failed to update effect transform" : err.c_str());
    }
    lua_pushboolean(L, 1);
    return 1;
}

int vfx_method_set_speed(lua_State* L) {
    const auto* ud = check_vfx_ud(L);
    auto& s = script(L);
    if (!s.changes_allowed || s.console) return failure(L, "effect playback controls require script changes approval");
    if (!s.owner.world_ready.load(std::memory_order_acquire)) return failure(L, "world is not ready");
    if (ud->script != &s || ud->generation != s.generation || s.vfx_handles.count(ud->id) == 0)
        return failure(L, "effect handle is inactive");
    if (lua_type(L, 2) != LUA_TNUMBER)
        return failure(L, "speed must be a finite number in 0.0..100.0");
    const double rate = lua_tonumber(L, 2);
    if (!std::isfinite(rate) || rate < 0.0 || rate > 100.0)
        return failure(L, "speed must be a finite number in 0.0..100.0");
    if (!s.owner.requirements.vfx_set_playback) return failure(L, "native VFX playback control unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.vfx_set_playback(
            s.owner.requirements.user, ud->id, true, static_cast<float>(rate), false, false, reason);
    }
    if (!ok) {
        return failure(L, reason.empty() ? "failed to set effect speed" : reason.c_str());
    }
    lua_pushboolean(L, 1);
    return 1;
}

int vfx_set_paused_impl(lua_State* L, bool paused) {
    const auto* ud = check_vfx_ud(L);
    auto& s = script(L);
    if (!s.changes_allowed || s.console) return failure(L, "effect playback controls require script changes approval");
    if (!s.owner.world_ready.load(std::memory_order_acquire)) return failure(L, "world is not ready");
    if (ud->script != &s || ud->generation != s.generation || s.vfx_handles.count(ud->id) == 0)
        return failure(L, "effect handle is inactive");
    if (!s.owner.requirements.vfx_set_playback) return failure(L, "native VFX playback control unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.vfx_set_playback(
            s.owner.requirements.user, ud->id, false, 1.0f, true, paused, reason);
    }
    if (!ok) {
        return failure(L, reason.empty() ? "failed to update effect pause state" : reason.c_str());
    }
    lua_pushboolean(L, 1);
    return 1;
}

int vfx_method_pause(lua_State* L) { return vfx_set_paused_impl(L, true); }
int vfx_method_resume(lua_State* L) { return vfx_set_paused_impl(L, false); }

int vfx_method_restart(lua_State* L) {
    const auto* ud = check_vfx_ud(L);
    auto& s = script(L);
    if (!s.changes_allowed || s.console) return failure(L, "effect playback controls require script changes approval");
    if (!s.owner.world_ready.load(std::memory_order_acquire)) return failure(L, "world is not ready");
    if (ud->script != &s || ud->generation != s.generation || s.vfx_handles.count(ud->id) == 0)
        return failure(L, "effect handle is inactive");
    if (!s.owner.requirements.vfx_restart) return failure(L, "native VFX restart unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.vfx_restart(s.owner.requirements.user, ud->id, reason);
    }
    if (!ok) {
        return failure(L, reason.empty() ? "failed to restart effect" : reason.c_str());
    }
    lua_pushboolean(L, 1);
    return 1;
}

int vfx_method_set_looping(lua_State* L) {
    const auto* ud = check_vfx_ud(L);
    auto& s = script(L);
    if (!s.changes_allowed || s.console) return failure(L, "effect playback controls require script changes approval");
    if (!s.owner.world_ready.load(std::memory_order_acquire)) return failure(L, "world is not ready");
    if (ud->script != &s || ud->generation != s.generation || s.vfx_handles.count(ud->id) == 0)
        return failure(L, "effect handle is inactive");
    if (lua_type(L, 2) != LUA_TBOOLEAN)
        return failure(L, "looping must be a boolean");
    const bool looping = (lua_toboolean(L, 2) != 0);
    if (!s.owner.requirements.vfx_set_looping) return failure(L, "native VFX looping control unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.vfx_set_looping(s.owner.requirements.user, ud->id, looping, reason);
    }
    if (!ok) {
        return failure(L, reason.empty() ? "failed to set effect looping" : reason.c_str());
    }
    lua_pushboolean(L, 1);
    return 1;
}

int vfx_method_stop(lua_State* L) {
    const auto* ud = check_vfx_ud(L);
    auto& s = script(L);
    if (!s.changes_allowed || s.console) return failure(L, "stopping effects requires script changes approval");
    double fade = 0.0;
    if (!lua_isnoneornil(L, 2)) {
        if (lua_type(L, 2) != LUA_TNUMBER) return failure(L, "fade_sec must be a finite number >= 0");
        fade = lua_tonumber(L, 2);
        if (!std::isfinite(fade) || fade < 0.0 || fade > 30.0)
            return failure(L, "fade_sec must be a finite number from 0.0 through 30.0");
    }
    if (ud->script != &s || ud->generation != s.generation || s.vfx_handles.count(ud->id) == 0) {
        lua_pushboolean(L, 0);
        return 1;
    }
    if (!s.owner.requirements.vfx_stop) return failure(L, "native VFX stop unavailable");
    if (s.owner.requirements.vfx_is_alive) {
        bool is_alive = false;
        {
            Watchdog::HostPause pause(s.owner.watchdog);
            is_alive = s.owner.requirements.vfx_is_alive(s.owner.requirements.user, ud->id);
        }
        if (!is_alive) {
            s.vfx_handles.erase(ud->id);
            lua_pushboolean(L, 0);
            return 1;
        }
    }
    s.vfx_handles.erase(ud->id);
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.vfx_stop(s.owner.requirements.user, ud->id, static_cast<float>(fade), reason);
    }
    if (!ok) {
        if (reason == "effect handle is inactive") {
            lua_pushboolean(L, 0);
            return 1;
        }
        return failure(L, reason.empty() ? "failed to stop effect" : reason.c_str());
    }
    lua_pushboolean(L, 1);
    return 1;
}

void push_vfx_active_info(lua_State* L, const VfxActiveInfo& info) {
    lua_createtable(L, 0, 39);
    number_field(L, "id", static_cast<double>(info.id));
    lua_pushlstring(L, info.path.data(), info.path.size()); lua_setfield(L, -2, "path");
    lua_pushboolean(L, info.alive ? 1 : 0); lua_setfield(L, -2, "alive");
    lua_pushboolean(L, info.pending ? 1 : 0); lua_setfield(L, -2, "pending");
    lua_pushboolean(L, info.prepared ? 1 : 0); lua_setfield(L, -2, "prepared");
    lua_pushboolean(L, info.attached ? 1 : 0); lua_setfield(L, -2, "attached");
    lua_pushboolean(L, info.cpu_active ? 1 : 0); lua_setfield(L, -2, "cpu_active");
    lua_pushboolean(L, info.gpu_active ? 1 : 0); lua_setfield(L, -2, "gpu_active");
    number_field(L, "attach_actor", static_cast<double>(info.attach_actor));
    lua_pushlstring(L, info.bone.data(), info.bone.size()); lua_setfield(L, -2, "bone");
    number_field(L, "x", static_cast<double>(info.x));
    number_field(L, "y", static_cast<double>(info.y));
    number_field(L, "z", static_cast<double>(info.z));
    lua_pushboolean(L, info.world_valid ? 1 : 0); lua_setfield(L, -2, "world_valid");
    number_field(L, "qx", static_cast<double>(info.qx));
    number_field(L, "qy", static_cast<double>(info.qy));
    number_field(L, "qz", static_cast<double>(info.qz));
    number_field(L, "qw", static_cast<double>(info.qw));
    number_field(L, "local_x", static_cast<double>(info.local_x));
    number_field(L, "local_y", static_cast<double>(info.local_y));
    number_field(L, "local_z", static_cast<double>(info.local_z));
    lua_pushboolean(L, info.parent_valid ? 1 : 0); lua_setfield(L, -2, "parent_valid");
    number_field(L, "parent_x", static_cast<double>(info.parent_x));
    number_field(L, "parent_y", static_cast<double>(info.parent_y));
    number_field(L, "parent_z", static_cast<double>(info.parent_z));
    number_field(L, "parent_qx", static_cast<double>(info.parent_qx));
    number_field(L, "parent_qy", static_cast<double>(info.parent_qy));
    number_field(L, "parent_qz", static_cast<double>(info.parent_qz));
    number_field(L, "parent_qw", static_cast<double>(info.parent_qw));
    number_field(L, "parent_sx", static_cast<double>(info.parent_sx));
    number_field(L, "parent_sy", static_cast<double>(info.parent_sy));
    number_field(L, "parent_sz", static_cast<double>(info.parent_sz));
    number_field(L, "scale", static_cast<double>(info.scale));
    number_field(L, "age", static_cast<double>(info.age));
    number_field(L, "duration", static_cast<double>(info.duration));
    number_field(L, "rate", static_cast<double>(info.rate));
    lua_pushboolean(L, info.looping ? 1 : 0); lua_setfield(L, -2, "looping");
    lua_pushboolean(L, info.paused ? 1 : 0); lua_setfield(L, -2, "paused");
    number_field(L, "emitter_count", static_cast<double>(info.emitter_count));
    number_field(L, "gpu_emitter_count", static_cast<double>(info.gpu_emitter_count));
    number_field(L, "target_actor", static_cast<double>(info.target_actor));
    lua_pushlstring(L, info.target_bone.data(), info.target_bone.size()); lua_setfield(L, -2, "target_bone");
}

int vfx_method_info(lua_State* L) {
    const auto* ud = check_vfx_ud(L);
    auto& s = script(L);
    if (ud->script == &s && ud->generation == s.generation && s.vfx_handles.count(ud->id) != 0 &&
        s.owner.world_ready.load(std::memory_order_acquire) && s.owner.requirements.vfx_list_active) {
        std::vector<VfxActiveInfo> rows;
        bool listed = false;
        {
            Watchdog::HostPause pause(s.owner.watchdog);
            listed = s.owner.requirements.vfx_list_active(s.owner.requirements.user, {ud->id}, rows);
        }
        if (listed && !rows.empty() && rows[0].alive) {
            push_vfx_active_info(L, rows[0]);
            return 1;
        }
        s.vfx_handles.erase(ud->id);
    }
    lua_pushnil(L);
    return 1;
}

void register_vfx_type(lua_State* L) {
    if (luaL_newmetatable(L, "bsx.vfx")) {
        lua_newtable(L);
        lua_pushcfunction(L, vfx_method_id); lua_setfield(L, -2, "id");
        lua_pushcfunction(L, vfx_method_alive); lua_setfield(L, -2, "alive");
        lua_pushcfunction(L, vfx_method_info); lua_setfield(L, -2, "info");
        lua_pushcfunction(L, vfx_method_set_pos); lua_setfield(L, -2, "set_pos");
        lua_pushcfunction(L, vfx_method_set_transform); lua_setfield(L, -2, "set_transform");
        lua_pushcfunction(L, vfx_method_set_speed); lua_setfield(L, -2, "set_speed");
        lua_pushcfunction(L, vfx_method_pause); lua_setfield(L, -2, "pause");
        lua_pushcfunction(L, vfx_method_resume); lua_setfield(L, -2, "resume");
        lua_pushcfunction(L, vfx_method_restart); lua_setfield(L, -2, "restart");
        lua_pushcfunction(L, vfx_method_set_looping); lua_setfield(L, -2, "set_looping");
        lua_pushcfunction(L, vfx_method_stop); lua_setfield(L, -2, "stop");
        lua_setfield(L, -2, "__index");
        lua_pushboolean(L, 0); lua_setfield(L, -2, "__metatable");
    }
    lua_pop(L, 1);
}

int vfx_available(lua_State* L) {
    auto& s = script(L);
    VfxAvailability avail{};
    if (s.owner.requirements.vfx_availability) {
        Watchdog::HostPause pause(s.owner.watchdog);
        avail = s.owner.requirements.vfx_availability(s.owner.requirements.user);
    } else {
        avail.reason = "native VFX observer unavailable";
    }
    lua_createtable(L, 0, 16);
    lua_pushboolean(L, avail.available ? 1 : 0); lua_setfield(L, -2, "available");
    lua_pushboolean(L, avail.can_spawn ? 1 : 0); lua_setfield(L, -2, "can_spawn");
    lua_pushboolean(L, avail.can_transform ? 1 : 0); lua_setfield(L, -2, "can_transform");
    lua_pushboolean(L, avail.can_stop ? 1 : 0); lua_setfield(L, -2, "can_stop");
    lua_pushboolean(L, avail.can_catalog ? 1 : 0); lua_setfield(L, -2, "can_catalog");
    lua_pushboolean(L, avail.can_sockets ? 1 : 0); lua_setfield(L, -2, "can_sockets");
    lua_pushboolean(L, avail.can_playback ? 1 : 0); lua_setfield(L, -2, "can_playback");
    lua_pushboolean(L, avail.can_restart ? 1 : 0); lua_setfield(L, -2, "can_restart");
    lua_pushboolean(L, avail.can_looping ? 1 : 0); lua_setfield(L, -2, "can_looping");
    lua_pushboolean(L, avail.can_tether ? 1 : 0); lua_setfield(L, -2, "can_tether");
    lua_pushboolean(L, avail.can_set_target ? 1 : 0); lua_setfield(L, -2, "can_set_target");
    lua_pushboolean(L, avail.can_gpu_sync ? 1 : 0); lua_setfield(L, -2, "can_gpu_sync");
    lua_pushboolean(L, avail.can_params ? 1 : 0); lua_setfield(L, -2, "can_params");
    if (!avail.reason.empty()) {
        lua_pushlstring(L, avail.reason.data(), avail.reason.size());
    } else {
        lua_pushstring(L, "");
    }
    lua_setfield(L, -2, "reason");
    if (!avail.last_error.empty()) {
        lua_pushlstring(L, avail.last_error.data(), avail.last_error.size());
    } else {
        lua_pushstring(L, "");
    }
    lua_setfield(L, -2, "last_error");
    number_field(L, "failed_spawns", static_cast<double>(avail.failed_spawns));
    return 1;
}

int vfx_catalog(lua_State* L) {
    auto& s = script(L);
    std::string_view filter;
    if (!lua_isnoneornil(L, 1)) {
        if (lua_type(L, 1) != LUA_TSTRING) return failure(L, "filter must be a string");
        std::size_t len = 0;
        const char* p = lua_tolstring(L, 1, &len);
        filter = std::string_view(p, len);
    }
    double limit_d = 100.0;
    if (!lua_isnoneornil(L, 2)) {
        if (lua_type(L, 2) != LUA_TNUMBER) return failure(L, "limit must be an integer from 1 through 2000");
        limit_d = lua_tonumber(L, 2);
        if (!std::isfinite(limit_d) || limit_d < 1.0 || limit_d > 2000.0 || limit_d != std::floor(limit_d))
            return failure(L, "limit must be an integer from 1 through 2000");
    }
    if (!s.owner.requirements.vfx_catalog)
        return failure(L, "VFX catalog unavailable");
    std::vector<VfxCatalogEntry> entries;
    uint32_t total = 0;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.vfx_catalog(s.owner.requirements.user, filter, static_cast<uint32_t>(limit_d), entries, total, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "VFX catalog unavailable" : reason.c_str());
    lua_createtable(L, static_cast<int>(entries.size()), 1);
    for (std::size_t i = 0; i < entries.size(); ++i) {
        lua_createtable(L, 0, 3);
        number_field(L, "row", static_cast<double>(entries[i].row));
        lua_pushlstring(L, entries[i].path.data(), entries[i].path.size());
        lua_setfield(L, -2, "path");
        lua_pushlstring(L, entries[i].kind.data(), entries[i].kind.size());
        lua_setfield(L, -2, "kind");
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    number_field(L, "total", static_cast<double>(total));
    return 1;
}

int vfx_sockets(lua_State* L) {
    auto& s = script(L);
    if (!s.owner.world_ready.load(std::memory_order_acquire)) return failure(L, "world is not ready");
    if (!s.owner.requirements.vfx_sockets) return failure(L, "VFX socket enumeration unavailable");
    std::uintptr_t actor = 0;
    if (!lua_isnoneornil(L, 1)) {
        if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, "actor must be an actor address integer");
        const double av = lua_tonumber(L, 1);
        if (!std::isfinite(av) || av < 0.0 || av > 9007199254740992.0 || av != std::floor(av))
            return failure(L, "actor must be a valid actor address integer");
        actor = static_cast<std::uintptr_t>(av);
    }
    std::vector<std::string> names;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.vfx_sockets(s.owner.requirements.user, actor, names, reason);
    }
    if (!ok) {
        return failure(L, reason.empty() ? "failed to read actor sockets" : reason.c_str());
    }
    lua_createtable(L, static_cast<int>(names.size()), 0);
    for (std::size_t i = 0; i < names.size(); ++i) {
        lua_pushlstring(L, names[i].data(), names[i].size());
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    return 1;
}

int vfx_socket_transform(lua_State* L) {
    auto& s = script(L);
    if (!s.owner.world_ready.load(std::memory_order_acquire)) return failure(L, "world is not ready");
    if (!s.owner.requirements.vfx_socket_transform) return failure(L, "VFX socket transform lookup unavailable");
    std::string socket_name;
    if (!lua_isnoneornil(L, 1)) {
        if (lua_type(L, 1) != LUA_TSTRING) return failure(L, "socket_name must be a string");
        std::size_t len = 0;
        const char* p = lua_tolstring(L, 1, &len);
        if (len > 256 || (p && std::memchr(p, '\0', len) != nullptr)) {
            return failure(L, "socket_name must be <= 256 bytes and NUL-free");
        }
        if (p && len > 0) socket_name.assign(p, len);
    }
    std::uintptr_t actor = 0;
    if (!lua_isnoneornil(L, 2)) {
        if (lua_type(L, 2) != LUA_TNUMBER) return failure(L, "actor must be an actor address integer");
        const double av = lua_tonumber(L, 2);
        if (!std::isfinite(av) || av < 0.0 || av > 9007199254740992.0 || av != std::floor(av))
            return failure(L, "actor must be a valid actor address integer");
        actor = static_cast<std::uintptr_t>(av);
    }
    VfxSocketTransform xf{};
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.vfx_socket_transform(
            s.owner.requirements.user, actor, socket_name, xf, reason);
    }
    if (!ok || !xf.valid) {
        return failure(L, reason.empty() ? "failed to read socket transform" : reason.c_str());
    }
    lua_createtable(L, 0, 12);
    lua_pushboolean(L, xf.valid ? 1 : 0); lua_setfield(L, -2, "valid");
    lua_pushboolean(L, xf.matched ? 1 : 0); lua_setfield(L, -2, "matched");
    number_field(L, "x", static_cast<double>(xf.x));
    number_field(L, "y", static_cast<double>(xf.y));
    number_field(L, "z", static_cast<double>(xf.z));
    number_field(L, "qx", static_cast<double>(xf.qx));
    number_field(L, "qy", static_cast<double>(xf.qy));
    number_field(L, "qz", static_cast<double>(xf.qz));
    number_field(L, "qw", static_cast<double>(xf.qw));
    number_field(L, "sx", static_cast<double>(xf.sx));
    number_field(L, "sy", static_cast<double>(xf.sy));
    number_field(L, "sz", static_cast<double>(xf.sz));
    return 1;
}

int vfx_active(lua_State* L) {
    auto& s = script(L);
    std::vector<uint64_t> ids(s.vfx_handles.begin(), s.vfx_handles.end());
    std::vector<VfxActiveInfo> rows;
    bool queried = false;
    if (!ids.empty() && s.owner.requirements.vfx_list_active) {
        Watchdog::HostPause pause(s.owner.watchdog);
        queried = s.owner.requirements.vfx_list_active(s.owner.requirements.user, ids, rows);
    }
    std::set<uint64_t> alive_ids;
    lua_createtable(L, static_cast<int>(rows.size()), 0);
    int pushed = 0;
    for (const auto& info : rows) {
        if (!info.alive) continue;
        alive_ids.insert(info.id);
        push_vfx_active_info(L, info);
        lua_rawseti(L, -2, ++pushed);
    }
    if (queried) s.vfx_handles.swap(alive_ids);
    return 1;
}

int vfx_spawn(lua_State* L) {
    auto& s = script(L);
    if (!s.changes_allowed || s.console) return failure(L, "spawning effects requires script changes approval");
    if (!s.owner.world_ready.load(std::memory_order_acquire)) return failure(L, "world is not ready");
    if (!s.owner.requirements.vfx_spawn) return failure(L, "native VFX spawning unavailable");

    VfxSpawnParams params{};
    int opts_idx = 0;
    if (lua_type(L, 1) == LUA_TSTRING) {
        std::size_t len = 0;
        const char* p = lua_tolstring(L, 1, &len);
        std::string path_err;
        if (!vfx_validate_path(p, len, params.path, path_err)) return failure(L, path_err.c_str());
        if (!lua_isnoneornil(L, 2)) {
            if (lua_type(L, 2) != LUA_TTABLE) return failure(L, "opts must be a table");
            opts_idx = 2;
        }
    } else if (lua_type(L, 1) == LUA_TTABLE) {
        opts_idx = 1;
        lua_getfield(L, 1, "path");
        if (lua_type(L, -1) != LUA_TSTRING) {
            lua_pop(L, 1);
            return failure(L, "opts.path must be a non-empty .effect path string");
        }
        std::size_t len = 0;
        const char* p = lua_tolstring(L, -1, &len);
        std::string path_err;
        const bool path_ok = vfx_validate_path(p, len, params.path, path_err);
        lua_pop(L, 1);
        if (!path_ok) return failure(L, path_err.c_str());
    } else {
        return failure(L, "path string or opts table required");
    }

    if (opts_idx != 0) {
        VfxTransformParams xf{};
        std::string err;
        if (!vfx_parse_transform_fields(L, opts_idx, true, xf, err)) return failure(L, err.c_str());
        params.has_pos = xf.has_pos;
        params.x = xf.x; params.y = xf.y; params.z = xf.z;
        params.has_rot = xf.has_rot;
        params.qx = xf.qx; params.qy = xf.qy; params.qz = xf.qz; params.qw = xf.qw;
        params.scale_x = xf.scale_x; params.scale_y = xf.scale_y; params.scale_z = xf.scale_z;

        if (!vfx_read_opt_actor(L, opts_idx, "attach_actor", params.attach_actor,
                                "attach_actor must be a valid actor address integer", err))
            return failure(L, err.c_str());

        bool has_bone = false, has_socket = false;
        std::string bone_str, socket_str;
        if (!vfx_read_opt_string(L, opts_idx, "bone", has_bone, bone_str, "bone must be a string", err) ||
            !vfx_read_opt_string(L, opts_idx, "socket", has_socket, socket_str, "socket must be a string", err))
            return failure(L, err.c_str());
        if (!bone_str.empty() && !socket_str.empty() && bone_str != socket_str)
            return failure(L, "bone and socket cannot differ");
        params.bone = !bone_str.empty() ? std::move(bone_str) : std::move(socket_str);

        bool has_off_tbl = false;
        float ox = 0.0f, oy = 0.0f, oz = 0.0f;
        if (!vfx_read_vec3_table(L, opts_idx, "offset", "x", "y", "z", false, false,
                                 has_off_tbl, ox, oy, oz, "offset must be {x, y, z} or {1, 2, 3} of finite numbers", err))
            return failure(L, err.c_str());
        bool has_ox = false, has_oy = false, has_oz = false;
        if (!vfx_read_opt_float(L, opts_idx, "offset_x", has_ox, ox, "offset_x must be a finite number", err) ||
            !vfx_read_opt_float(L, opts_idx, "offset_y", has_oy, oy, "offset_y must be a finite number", err) ||
            !vfx_read_opt_float(L, opts_idx, "offset_z", has_oz, oz, "offset_z must be a finite number", err))
            return failure(L, err.c_str());
        params.offset_x = ox;
        params.offset_y = oy;
        params.offset_z = oz;
        const bool has_offset = has_off_tbl || has_ox || has_oy || has_oz;
        if (params.attach_actor != 0) {
            if (has_offset && !params.has_pos) {
                params.x = params.offset_x;
                params.y = params.offset_y;
                params.z = params.offset_z;
                params.has_pos = true;
            } else if (!has_offset && params.has_pos) {
                params.offset_x = params.x;
                params.offset_y = params.y;
                params.offset_z = params.z;
            }
        }

        if (!vfx_read_opt_actor(L, opts_idx, "target_actor", params.target_actor,
                                "target_actor must be a valid actor address integer", err))
            return failure(L, err.c_str());
        bool has_tbone = false;
        if (!vfx_read_opt_string(L, opts_idx, "target_bone", has_tbone, params.target_bone,
                                 "target_bone must be a string", err))
            return failure(L, err.c_str());

        bool has_dur = false;
        float dur = 0.0f;
        if (!vfx_read_opt_float(L, opts_idx, "duration", has_dur, dur, "duration must be a finite number >= 0", err))
            return failure(L, err.c_str());
        if (has_dur) {
            if (dur < 0.0f || dur > 3600.0f) return failure(L, "duration must be from 0.0 through 3600.0 seconds");
            params.duration = dur;
        }

        bool has_speed = false;
        float speed = 1.0f;
        if (!vfx_read_opt_float(L, opts_idx, "speed", has_speed, speed,
                                "speed must be a finite number in 0.0..100.0", err))
            return failure(L, err.c_str());
        if (has_speed) {
            if (speed < 0.0f || speed > 100.0f)
                return failure(L, "speed must be a finite number in 0.0..100.0");
            params.has_speed = true;
            params.speed = speed;
        }

        bool has_looping = false, looping = false;
        if (!vfx_read_opt_bool(L, opts_idx, "looping", has_looping, looping, "looping must be a boolean", err))
            return failure(L, err.c_str());
        if (has_looping) {
            params.has_looping = true;
            params.looping = looping;
        }

        bool has_paused = false, paused = false;
        if (!vfx_read_opt_bool(L, opts_idx, "paused", has_paused, paused, "paused must be a boolean", err))
            return failure(L, err.c_str());
        if (has_paused) {
            params.paused = paused;
        }

        if (!vfx_read_opt_rgb(L, opts_idx, "color", 10.0f,
                              params.has_color, params.color_r, params.color_g, params.color_b, err))
            return failure(L, err.c_str());
        if (!vfx_read_opt_rgb(L, opts_idx, "emissive", 50.0f,
                              params.has_emissive, params.emissive_r, params.emissive_g, params.emissive_b, err))
            return failure(L, err.c_str());

        bool has_glow = false;
        float glow = 1.0f;
        if (!vfx_read_opt_float(L, opts_idx, "glow", has_glow, glow,
                                "glow must be a finite number in 0.0..25.0", err))
            return failure(L, err.c_str());
        if (has_glow) {
            if (glow < 0.0f || glow > 25.0f) {
                return failure(L, "glow must be a finite number in 0.0..25.0");
            }
            if (!params.has_emissive) {
                params.emissive_r = params.has_color ? params.color_r : 1.0f;
                params.emissive_g = params.has_color ? params.color_g : 1.0f;
                params.emissive_b = params.has_color ? params.color_b : 1.0f;
                params.has_emissive = true;
            }
            params.emissive_r = (std::min)(50.0f, params.emissive_r * glow);
            params.emissive_g = (std::min)(50.0f, params.emissive_g * glow);
            params.emissive_b = (std::min)(50.0f, params.emissive_b * glow);
        }

        bool has_opacity = false;
        float opacity = 1.0f;
        if (!vfx_read_opt_float(L, opts_idx, "opacity", has_opacity, opacity,
                                "opacity must be a finite number in 0.0..5.0", err))
            return failure(L, err.c_str());
        if (has_opacity) {
            if (opacity < 0.0f || opacity > 5.0f) {
                return failure(L, "opacity must be a finite number in 0.0..5.0");
            }
            params.has_opacity = true;
            params.opacity = opacity;
        }

        bool has_spawn_count = false;
        float spawn_count_f = 0.0f;
        if (!vfx_read_opt_float(L, opts_idx, "spawn_count", has_spawn_count, spawn_count_f,
                                "spawn_count must be an integer in 1..1000", err))
            return failure(L, err.c_str());
        if (has_spawn_count) {
            if (spawn_count_f < 1.0f || spawn_count_f > 1000.0f || spawn_count_f != std::floor(spawn_count_f)) {
                return failure(L, "spawn_count must be an integer in 1..1000");
            }
            params.has_spawn_count = true;
            params.spawn_count = static_cast<uint32_t>(spawn_count_f);
        }

        bool has_p_scale = false;
        float p_scale = 1.0f;
        if (!vfx_read_opt_float(L, opts_idx, "particle_scale", has_p_scale, p_scale,
                                "particle_scale must be a finite number in 0.05..10.0", err))
            return failure(L, err.c_str());
        if (has_p_scale) {
            if (p_scale < 0.05f || p_scale > 10.0f) {
                return failure(L, "particle_scale must be a finite number in 0.05..10.0");
            }
            params.has_particle_scale = true;
            params.particle_scale = p_scale;
        }

        bool has_lifetime = false;
        float lifetime = 1.0f;
        if (!vfx_read_opt_float(L, opts_idx, "lifetime", has_lifetime, lifetime,
                                "lifetime must be a finite number in 0.05..120.0", err))
            return failure(L, err.c_str());
        if (has_lifetime) {
            if (lifetime < 0.05f || lifetime > 120.0f) {
                return failure(L, "lifetime must be a finite number in 0.05..120.0");
            }
            params.has_lifetime = true;
            params.lifetime = lifetime;
        }
    }

    uint64_t out_id = 0;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.vfx_spawn(s.owner.requirements.user, params, out_id, reason);
    }
    if (!ok) {
        return failure(L, reason.empty() ? "failed to spawn effect" : reason.c_str());
    }
    s.vfx_handles.insert(out_id);
    auto* ud = static_cast<VfxUserdata*>(lua_newuserdata(L, sizeof(VfxUserdata)));
    *ud = {&s, s.generation, out_id};
    luaL_getmetatable(L, "bsx.vfx");
    lua_setmetatable(L, -2);
    return 1;
}

int vfx_stop_all(lua_State* L) {
    auto& s = script(L);
    if (!s.changes_allowed || s.console) return failure(L, "stopping effects requires script changes approval");
    double fade = 0.0;
    if (!lua_isnoneornil(L, 1)) {
        if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, "fade_sec must be a finite number >= 0");
        fade = lua_tonumber(L, 1);
        if (!std::isfinite(fade) || fade < 0.0 || fade > 30.0)
            return failure(L, "fade_sec must be a finite number from 0.0 through 30.0");
    }
    const std::size_t n = s.vfx_handles.size();
    if (n > 0 && s.owner.requirements.vfx_stop_handles) {
        std::vector<uint64_t> ids(s.vfx_handles.begin(), s.vfx_handles.end());
        Watchdog::HostPause pause(s.owner.watchdog);
        s.owner.requirements.vfx_stop_handles(s.owner.requirements.user, ids, static_cast<float>(fade));
    }
    s.vfx_handles.clear();
    lua_pushinteger(L, static_cast<lua_Integer>(n));
    return 1;
}

bool resolve_stat_id_arg(lua_State* L, Script& s, int idx, uint32_t& out_id, std::string& out_name, std::string& err) {
    out_id = 0;
    out_name.clear();
    const int tp = lua_type(L, idx);
    if (tp == LUA_TNUMBER) {
        const double raw = lua_tonumber(L, idx);
        if (!std::isfinite(raw) || raw < 0.0 || raw > 65534.0 || raw != std::floor(raw)) {
            err = "stat_id must be an integer 0..65534";
            return false;
        }
        out_id = static_cast<uint32_t>(raw);
        return true;
    }
    if (tp == LUA_TSTRING) {
        size_t n = 0;
        const char* raw = lua_tolstring(L, idx, &n);
        if (!raw || n == 0 || n >= 120) {
            err = "stat name must be 1..119 characters";
            return false;
        }
        if (!s.owner.requirements.find_stat_by_name) {
            err = "stat name lookup unavailable";
            return false;
        }
        Watchdog::HostPause pause(s.owner.watchdog);
        return s.owner.requirements.find_stat_by_name(s.owner.requirements.user, std::string_view(raw, n), out_id, out_name, err);
    }
    err = "expected stat_id integer or stat name string";
    return false;
}

int stats_find_by_name(lua_State* L) {
    if (lua_type(L, 1) != LUA_TSTRING)
        return failure(L, "name must be a non-empty string");
    size_t n = 0;
    const char* raw = lua_tolstring(L, 1, &n);
    if (!raw || n == 0 || n >= 120)
        return failure(L, "name must be 1..119 characters");
    auto& s = script(L);
    if (!s.owner.requirements.find_stat_by_name)
        return failure(L, "stat lookup unavailable");
    uint32_t out_id = 0;
    std::string out_name, reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.find_stat_by_name(s.owner.requirements.user, std::string_view(raw, n), out_id, out_name, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "stat not found" : reason.c_str());
    lua_pushinteger(L, static_cast<lua_Integer>(out_id));
    lua_pushlstring(L, out_name.data(), out_name.size());
    return 2;
}

int combat_damage_dealt_scale(lua_State* L) {
    return push_float_getter(L, "damage_dealt_scale", script(L).owner.requirements.get_damage_dealt, 1.0f);
}
int combat_set_damage_dealt_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "damage_dealt", 0.0, 20.0, false,
                                    "scale must be a finite number from 0.0 through 20.0");
}
int combat_damage_taken_scale(lua_State* L) {
    return push_float_getter(L, "damage_taken_scale", script(L).owner.requirements.get_damage_taken, 1.0f);
}
int combat_set_damage_taken_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "damage_taken", 0.0, 5.0, false,
                                    "scale must be a finite number from 0.0 through 5.0");
}
int combat_attack_speed_scale(lua_State* L) {
    return push_float_getter(L, "attack_speed_scale", script(L).owner.requirements.get_attack_speed_scale, 1.0f);
}
int combat_set_attack_speed_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "attack_speed_scale", 0.1, 5.0, false,
                                    "scale must be a finite number from 0.1 through 5.0");
}
int combat_move_speed_scale(lua_State* L) {
    return push_float_getter(L, "move_speed_scale", script(L).owner.requirements.get_move_speed_stat_scale, 1.0f);
}
int combat_set_move_speed_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "move_speed_stat_scale", 0.1, 5.0, false,
                                    "scale must be a finite number from 0.1 through 5.0");
}
int combat_action_speed_scale(lua_State* L) {
    return push_float_getter(L, "action_speed_scale", script(L).owner.requirements.get_action_speed_scale, 1.0f);
}
int combat_set_action_speed_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "action_speed_scale", 0.1, 5.0, false,
                                    "scale must be a finite number from 0.1 through 5.0");
}
int combat_hitstop(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TNUMBER)
        return failure(L, "duration_ms must be an integer from 10 through 2000");
    const double dur = lua_tonumber(L, 1);
    if (!std::isfinite(dur) || dur < 10.0 || dur > 2000.0 || dur != std::floor(dur))
        return failure(L, "duration_ms must be an integer from 10 through 2000");
    double scale = 0.05;
    if (!lua_isnoneornil(L, 2)) {
        if (lua_type(L, 2) != LUA_TNUMBER)
            return failure(L, "time_scale must be a finite number from 0.01 through 1.0");
        scale = lua_tonumber(L, 2);
        if (!std::isfinite(scale) || scale < 0.01 || scale > 1.0)
            return failure(L, "time_scale must be a finite number from 0.01 through 1.0");
    }
    if (!s.owner.requirements.trigger_hitstop)
        return failure(L, "hitstop control unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.trigger_hitstop(s.owner.requirements.user, static_cast<uint32_t>(dur), static_cast<float>(scale), reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "hitstop failed" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int combat_knockback_scale(lua_State* L) {
    return push_float_getter(L, "knockback_scale", script(L).owner.requirements.get_knockback_scale, 1.0f);
}
int combat_set_knockback_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "knockback_scale", 0.0, 5.0, false,
                                    "scale must be a finite number from 0.0 through 5.0");
}
int combat_life_steal(lua_State* L) {
    return push_float_getter(L, "life_steal", script(L).owner.requirements.get_life_steal, 0.0f);
}
int combat_set_life_steal(lua_State* L) {
    return apply_tracked_num_setter(L, "life_steal", 0.0, 1.0, false,
                                    "ratio must be a finite number from 0.0 through 1.0");
}
int combat_groggy_scale(lua_State* L) {
    return push_float_getter(L, "groggy_scale", script(L).owner.requirements.get_groggy_scale, 1.0f);
}
int combat_set_groggy_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "groggy_scale", 0.0, 10.0, false,
                                    "scale must be a finite number from 0.0 through 10.0");
}
int combat_set_stat_bonus(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    uint32_t stat_id = 0;
    std::string stat_name_out, reason;
    if (!resolve_stat_id_arg(L, s, 1, stat_id, stat_name_out, reason))
        return failure(L, reason.c_str());
    if (lua_type(L, 2) != LUA_TNUMBER)
        return failure(L, "delta must be an integer");
    const double rd = lua_tonumber(L, 2);
    if (!std::isfinite(rd) || rd != std::floor(rd) || std::fabs(rd) > 9007199254740991.0)
        return failure(L, "delta must be a finite exact integer");
    if (!s.owner.requirements.set_stat_bonus)
        return failure(L, "stat bonus control unavailable");
    const int64_t delta = static_cast<int64_t>(rd);
    auto& tweaks = s.owner.stat_bonus_tweaks;
    const uint64_t gen = s.generation.load(std::memory_order_acquire);
    if (delta == 0) {
        const auto prev = tweaks.size();
        tweaks.erase(std::remove_if(tweaks.begin(), tweaks.end(), [&](const auto& ov) {
            return ov.script == &s && ov.generation == gen && ov.stat_id == stat_id;
        }), tweaks.end());
        bool ok = false;
        {
            Watchdog::HostPause pause(s.owner.watchdog);
            ok = tweaks.size() != prev
                ? reconcile_stat_bonus(s.owner, stat_id, reason)
                : s.owner.requirements.set_stat_bonus(s.owner.requirements.user, stat_id, 0, reason);
        }
        if (!ok) return failure(L, reason.empty() ? "failed setting stat bonus" : reason.c_str());
    } else {
        bool ok = false;
        {
            Watchdog::HostPause pause(s.owner.watchdog);
            ok = s.owner.requirements.set_stat_bonus(s.owner.requirements.user, stat_id, delta, reason);
        }
        if (!ok) return failure(L, reason.empty() ? "failed setting stat bonus" : reason.c_str());
        // Erase any older entry for this script/stat so push_back keeps last-writer-wins order.
        tweaks.erase(std::remove_if(tweaks.begin(), tweaks.end(), [&](const auto& ov) {
            return ov.script == &s && ov.generation == gen && ov.stat_id == stat_id;
        }), tweaks.end());
        tweaks.push_back({&s, gen, stat_id, delta});
    }
    lua_pushboolean(L, 1);
    return 1;
}
int combat_clear_stat_bonuses(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "clear_stat_bonuses takes no arguments");
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (!s.owner.requirements.clear_stat_bonuses)
        return failure(L, "stat bonus control unavailable");
    auto& tweaks = s.owner.stat_bonus_tweaks;
    std::vector<uint32_t> affected;
    for (const auto& ov : tweaks) {
        if (ov.script == &s && std::find(affected.begin(), affected.end(), ov.stat_id) == affected.end())
            affected.push_back(ov.stat_id);
    }
    tweaks.erase(std::remove_if(tweaks.begin(), tweaks.end(), [&](const auto& ov) {
        return ov.script == &s;
    }), tweaks.end());
    std::string reason;
    bool ok = true;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        if (tweaks.empty()) {
            ok = s.owner.requirements.clear_stat_bonuses(s.owner.requirements.user, reason);
        } else {
            for (uint32_t sid : affected) {
                if (!reconcile_stat_bonus(s.owner, sid, reason)) {
                    ok = false;
                    break;
                }
            }
        }
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed clearing stat bonuses" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int combat_stat_bonuses(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "stat_bonuses takes no arguments");
    auto& s = script(L);
    std::vector<StatBonusEntry> list;
    if (s.owner.requirements.get_stat_bonuses) {
        Watchdog::HostPause pause(s.owner.watchdog);
        (void)s.owner.requirements.get_stat_bonuses(s.owner.requirements.user, list);
    }
    lua_createtable(L, static_cast<int>(list.size()), 0);
    for (std::size_t i = 0; i < list.size(); ++i) {
        lua_createtable(L, 0, list[i].name.empty() ? 2 : 3);
        number_field(L, "stat_id", static_cast<double>(list[i].stat_id));
        number_field(L, "delta", static_cast<double>(list[i].delta));
        if (!list[i].name.empty()) {
            lua_pushlstring(L, list[i].name.data(), list[i].name.size());
            lua_setfield(L, -2, "name");
        }
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    return 1;
}

bool resolve_buff_row_arg(lua_State* L, Script& s, int idx, uint16_t& out_row, std::string& err) {
    out_row = 0xFFFFu;
    const int tp = lua_type(L, idx);
    if (tp == LUA_TNUMBER) {
        const double raw = lua_tonumber(L, idx);
        if (!std::isfinite(raw) || raw < 0.0 || raw > 65534.0 || raw != std::floor(raw)) {
            err = "buff_row must be an integer 0..65534";
            return false;
        }
        out_row = static_cast<uint16_t>(raw);
        return true;
    }
    if (tp == LUA_TSTRING) {
        size_t n = 0;
        const char* raw = lua_tolstring(L, idx, &n);
        if (!raw || n == 0 || n >= 120) { err = "buff name must be 1..119 characters"; return false; }
        if (!s.owner.requirements.search_table) { err = "buff table search unavailable"; return false; }
        std::vector<TableRowHit> hits;
        uint32_t next_c = 0;
        const std::string_view q(raw, n);
        bool ok = false;
        {
            Watchdog::HostPause pause(s.owner.watchdog);
            ok = s.owner.requirements.search_table(s.owner.requirements.user, DataTableKind::Buffs, q, 25, 0, hits, next_c, err);
        }
        if (!ok)
            return false;
        if (hits.empty()) { err = "buff not found: " + std::string(q); return false; }
        for (const auto& h : hits) {
            if (h.internal_name == q) { out_row = static_cast<uint16_t>(h.row); return true; }
        }
        out_row = static_cast<uint16_t>(hits[0].row);
        return true;
    }
    err = "expected buff_row integer or buff name string";
    return false;
}

int buffs_has(lua_State* L) {
    auto& s = script(L);
    if (!s.owner.world_ready.load(std::memory_order_acquire))
        return failure(L, "world is not ready");
    if (!s.owner.requirements.read_active_buffs)
        return failure(L, "active buff reader unavailable");
    uint32_t actor_key = 0;
    if (!lua_isnoneornil(L, 2)) {
        if (!read_actor_key_arg(L, 2, actor_key))
            return failure(L, "actor must be a positive actor key or actor table");
    }
    uint16_t target_row = 0xFFFFu;
    std::string qname, err;
    if (lua_type(L, 1) == LUA_TNUMBER) {
        const double raw = lua_tonumber(L, 1);
        if (!std::isfinite(raw) || raw < 0.0 || raw > 65534.0 || raw != std::floor(raw))
            return failure(L, "buff_row must be an integer 0..65534");
        target_row = static_cast<uint16_t>(raw);
    } else if (lua_type(L, 1) == LUA_TSTRING) {
        size_t n = 0;
        const char* raw = lua_tolstring(L, 1, &n);
        if (!raw || n == 0) return failure(L, "buff name must be non-empty");
        qname.assign(raw, n);
    } else {
        return failure(L, "expected buff_row integer or buff name string");
    }
    std::vector<ActiveBuffEntry> list;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.read_active_buffs(s.owner.requirements.user, actor_key, list, err);
    }
    if (!ok)
        return failure(L, err.empty() ? "failed reading active buffs" : err.c_str());
    for (const auto& b : list) {
        const bool match = !qname.empty() ? (b.name == qname) : (b.buff_row == target_row || b.skill_row == target_row);
        if (match) {
            lua_pushboolean(L, 1);
            lua_createtable(L, 0, 7);
            if (b.buff_row != 0xFFFFu) number_field(L, "buff_row", static_cast<double>(b.buff_row));
            if (b.skill_row != 0xFFFFu) number_field(L, "skill_row", static_cast<double>(b.skill_row));
            number_field(L, "sub_index", static_cast<double>(b.sub_index));
            number_field(L, "level", static_cast<double>(b.level));
            number_field(L, "uid", static_cast<double>(b.uid));
            lua_pushboolean(L, b.is_skill ? 1 : 0); lua_setfield(L, -2, "is_skill");
            if (!b.name.empty()) {
                lua_pushlstring(L, b.name.data(), b.name.size()); lua_setfield(L, -2, "name");
            }
            return 2;
        }
    }
    lua_pushboolean(L, 0);
    return 1;
}

int buffs_apply(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    uint16_t buff_row = 0xFFFFu;
    std::string reason;
    if (!resolve_buff_row_arg(L, s, 1, buff_row, reason))
        return failure(L, reason.c_str());
    uint32_t duration_ms = 10000u;
    if (!lua_isnoneornil(L, 2)) {
        if (lua_type(L, 2) != LUA_TNUMBER)
            return failure(L, "duration_ms must be an integer 0..86400000");
        const double d = lua_tonumber(L, 2);
        if (!std::isfinite(d) || d < 0.0 || d > 86400000.0 || d != std::floor(d))
            return failure(L, "duration_ms must be an integer 0..86400000");
        duration_ms = static_cast<uint32_t>(d);
    }
    uint32_t actor_key = 0;
    if (!lua_isnoneornil(L, 3)) {
        if (!read_actor_key_arg(L, 3, actor_key))
            return failure(L, "actor must be a positive actor key or actor table");
    }
    uint16_t skill_row = 0xFFFFu;
    uint32_t skill_level = 1u;
    uint32_t buff_index = 0u;
    if (!lua_isnoneornil(L, 4)) {
        if (!lua_istable(L, 4)) return failure(L, "options must be a table");
        lua_getfield(L, 4, "skill_row");
        if (lua_type(L, -1) == LUA_TNUMBER) {
            const double v = lua_tonumber(L, -1);
            if (std::isfinite(v) && v >= 0.0 && v <= 65534.0 && v == std::floor(v)) skill_row = static_cast<uint16_t>(v);
        }
        lua_pop(L, 1);
        lua_getfield(L, 4, "skill_level");
        if (lua_type(L, -1) == LUA_TNUMBER) {
            const double v = lua_tonumber(L, -1);
            if (std::isfinite(v) && v >= 1.0 && v <= 1000.0 && v == std::floor(v)) skill_level = static_cast<uint32_t>(v);
        }
        lua_pop(L, 1);
        lua_getfield(L, 4, "buff_index");
        if (lua_type(L, -1) == LUA_TNUMBER) {
            const double v = lua_tonumber(L, -1);
            if (std::isfinite(v) && v >= 0.0 && v <= 1000.0 && v == std::floor(v)) buff_index = static_cast<uint32_t>(v);
        }
        lua_pop(L, 1);
    }
    if (!s.owner.requirements.queue_apply_buff)
        return failure(L, "buff apply action unavailable");
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.queue_apply_buff(s.owner.requirements.user, actor_key, buff_row, duration_ms,
                                                   skill_row, skill_level, buff_index, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed queuing apply buff" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}

int buffs_remove(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TNUMBER)
        return failure(L, "uid must be an integer 1..4294967295");
    const double raw = lua_tonumber(L, 1);
    if (!std::isfinite(raw) || raw < 1.0 || raw > 4294967295.0 || raw != std::floor(raw))
        return failure(L, "uid must be an integer 1..4294967295");
    uint32_t actor_key = 0;
    if (!lua_isnoneornil(L, 2)) {
        if (!read_actor_key_arg(L, 2, actor_key))
            return failure(L, "actor must be a positive actor key or actor table");
    }
    if (!s.owner.requirements.queue_remove_buff)
        return failure(L, "buff remove action unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.queue_remove_buff(s.owner.requirements.user, actor_key, static_cast<uint32_t>(raw), reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed queuing remove buff" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}

int buffs_clear(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    uint32_t actor_key = 0;
    if (!lua_isnoneornil(L, 1)) {
        if (!read_actor_key_arg(L, 1, actor_key))
            return failure(L, "actor must be a positive actor key or actor table");
    }
    if (!s.owner.requirements.queue_clear_buffs)
        return failure(L, "buff clear action unavailable");
    uint32_t out_cnt = 0;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.queue_clear_buffs(s.owner.requirements.user, actor_key, out_cnt, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed queuing clear buffs" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}

int actors_is_groggy(lua_State* L) {
    auto& s = script(L);
    if (!s.owner.world_ready.load(std::memory_order_acquire))
        return failure(L, "world is not ready");
    uint32_t actor_key = 0;
    if (!lua_isnoneornil(L, 1)) {
        if (!read_actor_key_arg(L, 1, actor_key))
            return failure(L, "actor must be a positive actor key or actor table");
    }
    if (!s.owner.requirements.actor_is_groggy)
        return failure(L, "actor groggy query unavailable");
    bool groggy = false;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.actor_is_groggy(s.owner.requirements.user, actor_key, groggy, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed checking groggy state" : reason.c_str());
    lua_pushboolean(L, groggy ? 1 : 0);
    return 1;
}

int actors_add_groggy(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    uint32_t actor_key = 0;
    int amt_idx = 1;
    if (!lua_isnoneornil(L, 2) && (lua_type(L, 1) == LUA_TTABLE || lua_type(L, 1) == LUA_TNIL || lua_gettop(L) >= 2)) {
        if (!lua_isnil(L, 1)) {
            if (!read_actor_key_arg(L, 1, actor_key))
                return failure(L, "actor must be a positive actor key or actor table");
        }
        amt_idx = 2;
    }
    if (lua_type(L, amt_idx) != LUA_TNUMBER)
        return failure(L, "amount must be an integer");
    const double raw = lua_tonumber(L, amt_idx);
    if (!std::isfinite(raw) || raw != std::floor(raw) || raw < -2000000000.0 || raw > 2000000000.0)
        return failure(L, "amount must be a 32-bit integer");
    uint16_t selector = 0xFFFFu;
    if (!lua_isnoneornil(L, amt_idx + 1)) {
        if (lua_type(L, amt_idx + 1) != LUA_TNUMBER)
            return failure(L, "selector must be an integer 0..65535");
        const double rs = lua_tonumber(L, amt_idx + 1);
        if (!std::isfinite(rs) || rs < 0.0 || rs > 65535.0 || rs != std::floor(rs))
            return failure(L, "selector must be an integer 0..65535");
        selector = static_cast<uint16_t>(rs);
    }
    if (!s.owner.requirements.queue_add_groggy)
        return failure(L, "actor groggy action unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.queue_add_groggy(s.owner.requirements.user, actor_key, static_cast<int32_t>(raw), selector, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed queuing add_groggy" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}

int actors_apply_impulse(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    uint32_t actor_key = 0;
    int vec_idx = 1;
    if (lua_type(L, 1) == LUA_TTABLE || lua_isnil(L, 1) ||
        (lua_type(L, 1) == LUA_TNUMBER && lua_type(L, 2) == LUA_TNUMBER &&
         lua_type(L, 3) == LUA_TNUMBER && lua_type(L, 4) == LUA_TNUMBER &&
         lua_gettop(L) >= 4)) {
        // Distinguish apply_impulse(actor_key, dx, dy, dz, ...) vs apply_impulse(dx, dy, dz, scalar)
        bool first_is_actor = (lua_type(L, 1) == LUA_TTABLE || lua_isnil(L, 1));
        if (!first_is_actor && lua_gettop(L) >= 4) {
            const double maybe_key = lua_tonumber(L, 1);
            if (std::isfinite(maybe_key) && maybe_key >= 100.0 && maybe_key == std::floor(maybe_key) &&
                lua_gettop(L) >= 4 && lua_type(L, 5) != LUA_TNONE) {
                first_is_actor = true;
            }
        }
        if (first_is_actor) {
            if (!lua_isnil(L, 1) && !read_actor_key_arg(L, 1, actor_key))
                return failure(L, "actor must be a positive actor key, actor table, or nil");
            vec_idx = 2;
        }
    }
    if (lua_type(L, vec_idx) != LUA_TNUMBER || lua_type(L, vec_idx + 1) != LUA_TNUMBER || lua_type(L, vec_idx + 2) != LUA_TNUMBER)
        return failure(L, "dx, dy, dz must be finite numbers");
    const double dx = lua_tonumber(L, vec_idx);
    const double dy = lua_tonumber(L, vec_idx + 1);
    const double dz = lua_tonumber(L, vec_idx + 2);
    if (!std::isfinite(dx) || !std::isfinite(dy) || !std::isfinite(dz))
        return failure(L, "dx, dy, dz must be finite numbers");
    double scalar = 1.0;
    if (!lua_isnoneornil(L, vec_idx + 3)) {
        if (lua_type(L, vec_idx + 3) != LUA_TNUMBER) return failure(L, "scalar must be finite 0..100");
        scalar = lua_tonumber(L, vec_idx + 3);
        if (!std::isfinite(scalar) || scalar < 0.0 || scalar > 100.0) return failure(L, "scalar must be finite 0..100");
    }
    uint32_t itype = 0;
    if (!lua_isnoneornil(L, vec_idx + 4)) {
        if (lua_type(L, vec_idx + 4) != LUA_TNUMBER) return failure(L, "type must be integer 0..255");
        const double rt = lua_tonumber(L, vec_idx + 4);
        if (!std::isfinite(rt) || rt < 0.0 || rt > 255.0 || rt != std::floor(rt)) return failure(L, "type must be integer 0..255");
        itype = static_cast<uint32_t>(rt);
    }
    if (!s.owner.requirements.queue_apply_impulse)
        return failure(L, "actor impulse action unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.queue_apply_impulse(
            s.owner.requirements.user, actor_key,
            static_cast<float>(dx), static_cast<float>(dy), static_cast<float>(dz),
            static_cast<float>(scalar), itype, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed queuing impulse" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}

int actors_stat(lua_State* L) {
    auto& s = script(L);
    std::string reason;
    if (!snapshot_ready(s, false, "actor stat lookup requires [Lua] SnapshotProvider=1", reason))
        return failure(L, reason.c_str());
    if (!s.owner.requirements.snapshot_world || !s.owner.requirements.snapshot_stat)
        return failure(L, "snapshot stat callbacks unavailable");
    uint32_t actor_key = 0;
    std::uintptr_t explicit_actor = 0;
    int stat_idx = 1;
    if (lua_gettop(L) >= 2 && !lua_isnil(L, 2)) {
        if (!lua_isnil(L, 1)) {
            if (lua_type(L, 1) == LUA_TTABLE) {
                lua_getfield(L, 1, "actor");
                if (lua_type(L, -1) == LUA_TNUMBER) {
                    const double av = lua_tonumber(L, -1);
                    if (!std::isfinite(av) || av < 0.0 || av > 9007199254740992.0 || av != std::floor(av)) {
                        lua_pop(L, 1);
                        return failure(L, "actor must be a finite integer");
                    }
                    explicit_actor = static_cast<std::uintptr_t>(av);
                }
                lua_pop(L, 1);
                if (!explicit_actor && !read_actor_key_arg(L, 1, actor_key))
                    return failure(L, "actor must be a valid actor key or actor table");
            } else if (!read_actor_key_arg(L, 1, actor_key)) {
                return failure(L, "actor must be a positive actor key");
            }
        }
        stat_idx = 2;
    }
    uint32_t stat_id = 0;
    std::string stat_name_out;
    if (!resolve_stat_id_arg(L, s, stat_idx, stat_id, stat_name_out, reason))
        return failure(L, reason.c_str());
    if (!explicit_actor) {
        WorldSnapshot snap;
        bool ok = false;
        {
            Watchdog::HostPause pause(s.owner.watchdog);
            const auto snap_fn = s.owner.requirements.snapshot_world_actors
                ? s.owner.requirements.snapshot_world_actors
                : s.owner.requirements.snapshot_world;
            ok = snap_fn(s.owner.requirements.user, actor_key ? 256 : 1, snap, reason);
        }
        if (!ok)
            return failure(L, reason.empty() ? "world snapshot unavailable" : reason.c_str());
        if (actor_key == 0) {
            explicit_actor = snap.controlled;
        } else {
            for (const auto& a : snap.actors) {
                if (a.key == actor_key) { explicit_actor = a.address; break; }
            }
        }
        if (!explicit_actor) return failure(L, "actor not found in current snapshot");
    }
    StatSnapshot stat;
    bool stat_ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        stat_ok = s.owner.requirements.snapshot_stat(s.owner.requirements.user, explicit_actor, static_cast<uint16_t>(stat_id), stat, reason);
    }
    if (!stat_ok)
        return failure(L, reason.empty() ? "failed reading actor stat" : reason.c_str());
    lua_createtable(L, 0, stat_name_out.empty() ? 7 : 8);
    number_field(L, "stat_id", static_cast<double>(stat.stat_id));
    number_field(L, "current", static_cast<double>(stat.current));
    number_field(L, "stored", static_cast<double>(stat.stored));
    number_field(L, "max", static_cast<double>(stat.max));
    number_field(L, "base_max", static_cast<double>(stat.base_max));
    number_field(L, "override_max", static_cast<double>(stat.override_max));
    number_field(L, "remainder", static_cast<double>(stat.remainder));
    if (!stat_name_out.empty()) {
        lua_pushlstring(L, stat_name_out.data(), stat_name_out.size());
        lua_setfield(L, -2, "name");
    }
    return 1;
}

int gameplay_hp_regen_scale(lua_State* L) {
    return push_float_getter(L, "hp_regen_scale", script(L).owner.requirements.get_hp_regen_scale, 1.0f);
}
int gameplay_set_hp_regen_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "hp_regen_scale", 0.0, 10.0, false,
                                    "scale must be a finite number from 0.0 through 10.0");
}
int gameplay_stamina_regen_scale(lua_State* L) {
    return push_float_getter(L, "stamina_regen_scale", script(L).owner.requirements.get_stamina_regen_scale, 1.0f);
}
int gameplay_set_stamina_regen_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "stamina_regen_scale", 0.0, 10.0, false,
                                    "scale must be a finite number from 0.0 through 10.0");
}
int gameplay_mp_regen_scale(lua_State* L) {
    return push_float_getter(L, "mp_regen_scale", script(L).owner.requirements.get_mp_regen_scale, 1.0f);
}
int gameplay_set_mp_regen_scale(lua_State* L) {
    return apply_tracked_num_setter(L, "mp_regen_scale", 0.0, 10.0, false,
                                    "scale must be a finite number from 0.0 through 10.0");
}
int gameplay_no_fall_damage(lua_State* L) {
    return push_bool_getter(L, "no_fall_damage", script(L).owner.requirements.get_no_fall_damage);
}
int gameplay_set_no_fall_damage(lua_State* L) {
    return apply_tracked_bool_setter(L, "no_fall_damage");
}

int world_day_speed(lua_State* L) {
    return push_float_getter(L, "day_speed", script(L).owner.requirements.get_day_speed, 1.0f);
}
int world_set_day_speed(lua_State* L) {
    return apply_tracked_num_setter(L, "day_speed", 0.0, 20.0, false,
                                    "scale must be a finite number from 0.0 through 20.0");
}
int world_fast_travel_anywhere(lua_State* L) {
    return push_bool_getter(L, "fast_travel_anywhere", script(L).owner.requirements.get_fast_travel_anywhere);
}
int world_set_fast_travel_anywhere(lua_State* L) {
    return apply_tracked_bool_setter(L, "fast_travel_anywhere");
}

int render_resolution_scale(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "resolution_scale takes no arguments");
    auto& s = script(L);
    float scale = 1.0f;
    if (s.owner.requirements.get_resolution_scale) {
        Watchdog::HostPause pause(s.owner.watchdog);
        (void)s.owner.requirements.get_resolution_scale(s.owner.requirements.user, scale);
    }
    lua_pushnumber(L, static_cast<double>(scale));
    return 1;
}
int render_set_resolution_scale(lua_State* L) {
    return apply_tracked_optional_float_setter(L, "resolution_scale", 0.25, 2.0,
                                               "scale must be a finite number from 0.25 through 2.0");
}

int audio_available(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "available takes no arguments");
    auto& s = script(L);
    AudioAvailability av{};
    if (s.owner.requirements.audio_availability) {
        Watchdog::HostPause pause(s.owner.watchdog);
        (void)s.owner.requirements.audio_availability(s.owner.requirements.user, av);
    }
    lua_createtable(L, 0, 11);
    lua_pushboolean(L, av.available ? 1 : 0); lua_setfield(L, -2, "available");
    lua_pushboolean(L, av.initialized ? 1 : 0); lua_setfield(L, -2, "initialized");
    lua_pushboolean(L, av.has_post ? 1 : 0); lua_setfield(L, -2, "has_post");
    lua_pushboolean(L, av.has_stop ? 1 : 0); lua_setfield(L, -2, "has_stop");
    lua_pushboolean(L, av.has_rtpc ? 1 : 0); lua_setfield(L, -2, "has_rtpc");
    lua_pushboolean(L, av.has_state ? 1 : 0); lua_setfield(L, -2, "has_state");
    lua_pushboolean(L, av.has_switch ? 1 : 0); lua_setfield(L, -2, "has_switch");
    number_field(L, "observed_count", static_cast<double>(av.observed_count));
    lua_pushboolean(L, av.has_catalog ? 1 : 0); lua_setfield(L, -2, "has_catalog");
    number_field(L, "catalog_count", static_cast<double>(av.catalog_count));
    number_field(L, "observed_event_count", static_cast<double>(av.observed_event_count));
    return 1;
}
int audio_catalog(lua_State* L) {
    std::string_view filter;
    if (!lua_isnoneornil(L, 1)) {
        if (lua_type(L, 1) != LUA_TSTRING) return failure(L, "filter must be a string or nil");
        std::size_t n = 0;
        const char* raw = lua_tolstring(L, 1, &n);
        if (!raw || n >= 256) return failure(L, "filter must be 0..255 characters");
        filter = std::string_view(raw, n);
    }
    uint32_t limit = 200u;
    if (!lua_isnoneornil(L, 2)) {
        if (lua_type(L, 2) != LUA_TNUMBER) return failure(L, "limit must be an integer 1..2000");
        const double v = lua_tonumber(L, 2);
        if (!std::isfinite(v) || v < 1.0 || v > 2000.0 || v != std::floor(v))
            return failure(L, "limit must be an integer 1..2000");
        limit = static_cast<uint32_t>(v);
    }
    auto& s = script(L);
    if (!s.owner.requirements.audio_catalog)
        return failure(L, "Wwise audio catalog unavailable");
    std::vector<AudioCatalogEntry> entries;
    uint32_t total = 0;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.audio_catalog(s.owner.requirements.user, filter, limit, entries, total, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed reading Wwise audio catalog" : reason.c_str());
    lua_createtable(L, static_cast<int>(entries.size()), 0);
    for (std::size_t i = 0; i < entries.size(); ++i) {
        lua_createtable(L, 0, 2);
        number_field(L, "id", static_cast<double>(entries[i].event_id));
        lua_pushlstring(L, entries[i].name.data(), entries[i].name.size());
        lua_setfield(L, -2, "name");
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    lua_pushnumber(L, static_cast<double>(total));
    return 2;
}
int audio_observed_events(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "observed_events takes no arguments");
    auto& s = script(L);
    std::vector<AudioObservedEvent> list;
    if (s.owner.requirements.audio_observed_events) {
        Watchdog::HostPause pause(s.owner.watchdog);
        (void)s.owner.requirements.audio_observed_events(s.owner.requirements.user, list);
    }
    lua_createtable(L, static_cast<int>(list.size()), 0);
    for (std::size_t i = 0; i < list.size(); ++i) {
        lua_createtable(L, 0, 4);
        number_field(L, "id", static_cast<double>(list[i].event_id));
        lua_pushlstring(L, list[i].name.data(), list[i].name.size());
        lua_setfield(L, -2, "name");
        number_field(L, "object_id", static_cast<double>(list[i].obj_id));
        number_field(L, "count", static_cast<double>(list[i].count));
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    return 1;
}
int audio_event_id(lua_State* L) {
    if (lua_type(L, 1) != LUA_TSTRING) return failure(L, "name must be a non-empty string");
    size_t n = 0;
    const char* raw = lua_tolstring(L, 1, &n);
    if (!raw || n == 0 || n >= 256) return failure(L, "name must be 1..255 characters");
    auto& s = script(L);
    if (!s.owner.requirements.audio_event_id)
        return failure(L, "Wwise audio lookup unavailable");
    uint32_t out_id = 0;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.audio_event_id(s.owner.requirements.user, std::string_view(raw, n), out_id, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed resolving Wwise event id" : reason.c_str());
    lua_pushnumber(L, static_cast<double>(out_id));
    return 1;
}
int audio_observed_objects(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "observed_objects takes no arguments");
    auto& s = script(L);
    std::vector<uint64_t> objs;
    if (s.owner.requirements.audio_observed_objects) {
        Watchdog::HostPause pause(s.owner.watchdog);
        (void)s.owner.requirements.audio_observed_objects(s.owner.requirements.user, objs);
    }
    lua_createtable(L, static_cast<int>(objs.size()), 0);
    for (std::size_t i = 0; i < objs.size(); ++i) {
        lua_pushnumber(L, static_cast<double>(objs[i]));
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    return 1;
}
int audio_post(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    bool by_name = false;
    std::string_view name;
    uint32_t id = 0;
    if (lua_type(L, 1) == LUA_TSTRING) {
        size_t n = 0;
        const char* raw = lua_tolstring(L, 1, &n);
        if (!raw || n == 0 || n >= 256) return failure(L, "event name must be 1..255 characters");
        name = std::string_view(raw, n);
        by_name = true;
    } else if (lua_type(L, 1) == LUA_TNUMBER) {
        const double raw = lua_tonumber(L, 1);
        if (!std::isfinite(raw) || raw < 1.0 || raw > 4294967295.0 || raw != std::floor(raw))
            return failure(L, "event_id must be an integer 1..4294967295");
        id = static_cast<uint32_t>(raw);
    } else {
        return failure(L, "event must be a string name or integer ID");
    }
    uint64_t obj_id = 0;
    if (!lua_isnoneornil(L, 2)) {
        if (lua_type(L, 2) != LUA_TNUMBER) return failure(L, "object_id must be a finite integer");
        const double ro = lua_tonumber(L, 2);
        if (!std::isfinite(ro) || ro < 0.0 || ro > exact_integer || ro != std::floor(ro))
            return failure(L, "object_id must be an exact non-negative integer");
        obj_id = static_cast<uint64_t>(ro);
    }
    if (!s.owner.requirements.audio_post) return failure(L, "Wwise PostEvent unavailable");
    uint32_t playing_id = 0;
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.audio_post(s.owner.requirements.user, name, id, by_name, obj_id, playing_id, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed posting audio event" : reason.c_str());
    lua_pushnumber(L, static_cast<double>(playing_id));
    return 1;
}
int audio_post_banked(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "game audio requires ServerCommands=1")) return failure(L, why);
    if (lua_gettop(L) != 2 || lua_type(L, 1) != LUA_TSTRING || lua_type(L, 2) != LUA_TSTRING)
        return failure(L, "expected a sound effect name and bank name");
    size_t n = 0, m = 0;
    const auto* event = lua_tolstring(L, 1, &n);
    const auto* bank = lua_tolstring(L, 2, &m);
    const std::string_view ev(event, n), bk(bank, m);
    if (!audio_banks::permitted(ev, bk))
        return failure(L, "expected lowercase sfx_ names or the one-shot thunder event and its bank");
    const auto& r = s.owner.requirements;
    if (!r.audio_post_banked) return failure(L, "sound bank playback unavailable");
    uint32_t playing_id = 0;
    std::string detail;
    bool ok;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = r.audio_post_banked(r.user, ev, bk, playing_id, detail);
    }
    if (!ok || !playing_id) return failure(L, detail.empty() ? "sound event refused" : detail.c_str());
    lua_pushnumber(L, playing_id);
    lua_pushlstring(L, detail.data(), detail.size());
    return 2;
}
int audio_stop(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    bool has_id = false;
    uint32_t playing_id = 0;
    if (!lua_isnoneornil(L, 1)) {
        if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, "playing_id must be an integer 1..4294967295");
        const double raw = lua_tonumber(L, 1);
        if (!std::isfinite(raw) || raw < 1.0 || raw > 4294967295.0 || raw != std::floor(raw))
            return failure(L, "playing_id must be an integer 1..4294967295");
        has_id = true;
        playing_id = static_cast<uint32_t>(raw);
    }
    if (!s.owner.requirements.audio_stop) return failure(L, "Wwise stop unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.audio_stop(s.owner.requirements.user, has_id, playing_id, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed stopping audio" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int audio_set_rtpc(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    bool by_name = false;
    std::string_view name;
    uint32_t id = 0;
    if (lua_type(L, 1) == LUA_TSTRING) {
        size_t n = 0;
        const char* raw = lua_tolstring(L, 1, &n);
        if (!raw || n == 0 || n >= 256) return failure(L, "rtpc name must be 1..255 characters");
        name = std::string_view(raw, n);
        by_name = true;
    } else if (lua_type(L, 1) == LUA_TNUMBER) {
        const double raw = lua_tonumber(L, 1);
        if (!std::isfinite(raw) || raw < 1.0 || raw > 4294967295.0 || raw != std::floor(raw))
            return failure(L, "rtpc_id must be an integer 1..4294967295");
        id = static_cast<uint32_t>(raw);
    } else {
        return failure(L, "rtpc must be a string name or integer ID");
    }
    if (lua_type(L, 2) != LUA_TNUMBER || !std::isfinite(lua_tonumber(L, 2)))
        return failure(L, "value must be a finite number");
    const float value = static_cast<float>(lua_tonumber(L, 2));
    uint64_t obj_id = 0;
    if (!lua_isnoneornil(L, 3)) {
        if (lua_type(L, 3) != LUA_TNUMBER) return failure(L, "object_id must be a finite integer");
        const double ro = lua_tonumber(L, 3);
        if (!std::isfinite(ro) || ro < 0.0 || ro > exact_integer || ro != std::floor(ro))
            return failure(L, "object_id must be an exact non-negative integer");
        obj_id = static_cast<uint64_t>(ro);
    }
    if (!s.owner.requirements.audio_set_rtpc) return failure(L, "Wwise SetRTPCValue unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.audio_set_rtpc(s.owner.requirements.user, name, id, by_name, value, obj_id, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed setting RTPC value" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int audio_set_state(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TSTRING || lua_type(L, 2) != LUA_TSTRING)
        return failure(L, "group and state must be strings");
    size_t gn = 0, sn = 0;
    const char* g = lua_tolstring(L, 1, &gn);
    const char* st = lua_tolstring(L, 2, &sn);
    if (!g || !st || gn == 0 || sn == 0 || gn >= 256 || sn >= 256)
        return failure(L, "group and state must be 1..255 characters");
    if (!s.owner.requirements.audio_set_state) return failure(L, "Wwise SetState unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.audio_set_state(s.owner.requirements.user, std::string_view(g, gn), std::string_view(st, sn), reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed setting audio state" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}
int audio_set_switch(lua_State* L) {
    auto& s = script(L);
    if (const auto why = server_command_gate(s, "server commands are disabled; enable [Lua] ServerCommands=1 in BSX.Lua.dll.ini"))
        return failure(L, why);
    if (lua_type(L, 1) != LUA_TSTRING || lua_type(L, 2) != LUA_TSTRING)
        return failure(L, "group and state must be strings");
    size_t gn = 0, sn = 0;
    const char* g = lua_tolstring(L, 1, &gn);
    const char* st = lua_tolstring(L, 2, &sn);
    if (!g || !st || gn == 0 || sn == 0 || gn >= 256 || sn >= 256)
        return failure(L, "group and state must be 1..255 characters");
    uint64_t obj_id = 0;
    if (!lua_isnoneornil(L, 3)) {
        if (lua_type(L, 3) != LUA_TNUMBER) return failure(L, "object_id must be a finite integer");
        const double ro = lua_tonumber(L, 3);
        if (!std::isfinite(ro) || ro < 0.0 || ro > exact_integer || ro != std::floor(ro))
            return failure(L, "object_id must be an exact non-negative integer");
        obj_id = static_cast<uint64_t>(ro);
    }
    if (!s.owner.requirements.audio_set_switch) return failure(L, "Wwise SetSwitch unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.audio_set_switch(s.owner.requirements.user, std::string_view(g, gn), std::string_view(st, sn), obj_id, reason);
    }
    if (!ok)
        return failure(L, reason.empty() ? "failed setting audio switch" : reason.c_str());
    lua_pushboolean(L, 1);
    return 1;
}

int photo_availability(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "availability takes no arguments");
    auto& s = script(L);
    if (!s.owner.requirements.photo_availability)
        return failure(L, "photo studio observer unavailable");
    PhotoAvailabilityConfig cfg{};
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        cfg = s.owner.requirements.photo_availability(s.owner.requirements.user);
    }
    lua_createtable(L, 0, 10);
    lua_pushboolean(L, s.owner.limits.server_commands); lua_setfield(L, -2, "server_commands");
    lua_pushboolean(L, cfg.poses ? 1 : 0); lua_setfield(L, -2, "poses");
    lua_pushboolean(L, cfg.expressions ? 1 : 0); lua_setfield(L, -2, "expressions");
    lua_pushboolean(L, cfg.look_at ? 1 : 0); lua_setfield(L, -2, "look_at");
    lua_pushboolean(L, cfg.transform ? 1 : 0); lua_setfield(L, -2, "transform");
    lua_pushboolean(L, cfg.idle_props ? 1 : 0); lua_setfield(L, -2, "idle_props");
    lua_pushboolean(L, cfg.bones ? 1 : 0); lua_setfield(L, -2, "bones");
    lua_pushboolean(L, cfg.cloth ? 1 : 0); lua_setfield(L, -2, "cloth");
    lua_pushboolean(L, cfg.world_speed ? 1 : 0); lua_setfield(L, -2, "world_speed");
    lua_pushboolean(L, cfg.lights ? 1 : 0); lua_setfield(L, -2, "lights");
    return 1;
}

int photo_status(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "status takes no arguments");
    auto& s = script(L);
    if (!s.owner.requirements.photo_status)
        return failure(L, "photo studio observer unavailable");
    PhotoStatusConfig st{};
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        st = s.owner.requirements.photo_status(s.owner.requirements.user);
    }
    lua_createtable(L, 0, 29);
    lua_pushboolean(L, st.pose_active ? 1 : 0); lua_setfield(L, -2, "pose_active");
    lua_pushboolean(L, st.pose_paused ? 1 : 0); lua_setfield(L, -2, "pose_paused");
    number_field(L, "pose_speed", st.pose_speed);
    number_field(L, "pose_time_sec", st.pose_time_sec);
    number_field(L, "pose_duration_sec", st.pose_duration_sec);
    number_field(L, "scrub_norm", st.scrub_norm);
    lua_pushlstring(L, st.clip_path.data(), st.clip_path.size()); lua_setfield(L, -2, "clip_path");
    lua_pushlstring(L, st.clip_status.data(), st.clip_status.size()); lua_setfield(L, -2, "clip_status");
    lua_pushlstring(L, st.clip_error.data(), st.clip_error.size()); lua_setfield(L, -2, "clip_error");
    number_field(L, "expression_idx", static_cast<double>(st.expression_idx));
    number_field(L, "look_at_mode", static_cast<double>(st.look_at_mode));
    number_field(L, "look_at_strength", st.look_at_strength);
    lua_pushboolean(L, st.hide_idle_props ? 1 : 0); lua_setfield(L, -2, "hide_idle_props");
    number_field(L, "yaw_deg", st.yaw_deg);
    number_field(L, "offset_x", st.offset_x);
    number_field(L, "offset_z", st.offset_z);
    lua_pushboolean(L, st.world_frozen ? 1 : 0); lua_setfield(L, -2, "world_frozen");
    number_field(L, "world_speed", st.world_speed);
    lua_pushboolean(L, st.cloth_freeze ? 1 : 0); lua_setfield(L, -2, "cloth_freeze");
    lua_pushboolean(L, st.cloth_wind_override ? 1 : 0); lua_setfield(L, -2, "cloth_wind_override");
    number_field(L, "cloth_wind_dir_deg", st.cloth_wind_dir_deg);
    number_field(L, "cloth_wind_speed", st.cloth_wind_speed);
    number_field(L, "cloth_wind_lift", st.cloth_wind_lift);
    lua_pushboolean(L, st.cloth_gravity_override ? 1 : 0); lua_setfield(L, -2, "cloth_gravity_override");
    number_field(L, "cloth_gravity_scale", st.cloth_gravity_scale);
    lua_pushboolean(L, st.gizmo_active ? 1 : 0); lua_setfield(L, -2, "gizmo_active");
    lua_pushboolean(L, st.anatomical_limits ? 1 : 0); lua_setfield(L, -2, "anatomical_limits");
    const int sel_1based = photo_pose_core::clampi(st.selected_bone, 0, photo_pose_core::kBoneCount - 1) + 1;
    number_field(L, "selected_bone", static_cast<double>(sel_1based));
    lua_pushboolean(L, st.lantern_suppressed ? 1 : 0); lua_setfield(L, -2, "lantern_suppressed");
    lua_createtable(L, 3, 0);
    for (int i = 0; i < 3; ++i) {
        lua_pushboolean(L, st.light_enabled[i] ? 1 : 0);
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "light_enabled");
    return 1;
}

void push_photo_vec3(lua_State* L, const PhotoVec3& v) {
    lua_createtable(L, 0, 3);
    number_field(L, "x", v.x);
    number_field(L, "y", v.y);
    number_field(L, "z", v.z);
}

int photo_bones(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "bones takes no arguments");
    auto& s = script(L);
    if (!s.owner.requirements.photo_bones)
        return failure(L, "photo studio observer unavailable");
    PhotoBonesConfig cfg{};
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        cfg = s.owner.requirements.photo_bones(s.owner.requirements.user);
    }
    lua_createtable(L, 0, 8);
    lua_pushboolean(L, cfg.valid ? 1 : 0); lua_setfield(L, -2, "valid");
    number_field(L, "resolved_count", static_cast<double>(cfg.resolved_count));
    const int sel_1based = photo_pose_core::clampi(cfg.selected_slot, 0, photo_pose_core::kBoneCount - 1) + 1;
    number_field(L, "selected_slot", static_cast<double>(sel_1based));
    number_field(L, "seq", static_cast<double>(cfg.seq));
    lua_createtable(L, photo_pose_core::kBoneCount, 0);
    for (int i = 0; i < photo_pose_core::kBoneCount; ++i) {
        push_photo_vec3(L, cfg.positions[i]);
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "positions");
    push_photo_vec3(L, cfg.sel_x); lua_setfield(L, -2, "sel_x");
    push_photo_vec3(L, cfg.sel_y); lua_setfield(L, -2, "sel_y");
    push_photo_vec3(L, cfg.sel_z); lua_setfield(L, -2, "sel_z");
    return 1;
}

bool read_opt_finite(lua_State* L, int table_idx, const char* key, bool& has_out, double& val_out,
                     double lo, double hi, const char* err_msg, std::string& err) {
    lua_getfield(L, table_idx, key);
    if (lua_isnil(L, -1)) { lua_pop(L, 1); return true; }
    if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); err = err_msg; return false; }
    const double v = lua_tonumber(L, -1);
    lua_pop(L, 1);
    if (!std::isfinite(v) || v < lo || v > hi) { err = err_msg; return false; }
    has_out = true;
    val_out = v;
    return true;
}

bool read_opt_bool(lua_State* L, int table_idx, const char* key, bool& has_out, bool& val_out,
                   const char* err_msg, std::string& err) {
    lua_getfield(L, table_idx, key);
    if (lua_isnil(L, -1)) { lua_pop(L, 1); return true; }
    if (lua_type(L, -1) != LUA_TBOOLEAN) { lua_pop(L, 1); err = err_msg; return false; }
    has_out = true;
    val_out = (lua_toboolean(L, -1) != 0);
    lua_pop(L, 1);
    return true;
}

bool read_opt_int(lua_State* L, int table_idx, const char* key, bool& has_out, int64_t& val_out,
                  int64_t lo, int64_t hi, const char* err_msg, std::string& err) {
    lua_getfield(L, table_idx, key);
    if (lua_isnil(L, -1)) { lua_pop(L, 1); return true; }
    if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); err = err_msg; return false; }
    const double v = lua_tonumber(L, -1);
    lua_pop(L, 1);
    if (!std::isfinite(v) || v != std::floor(v) || v < static_cast<double>(lo) || v > static_cast<double>(hi)) {
        err = err_msg;
        return false;
    }
    has_out = true;
    val_out = static_cast<int64_t>(v);
    return true;
}

int photo_play_pose(lua_State* L) {
    auto& s = script(L);
    if (const auto why = photo_change_gate(s, true)) return failure(L, why);
    if (!s.owner.requirements.photo_play_pose) return failure(L, "photo studio unavailable");
    std::string clip_path;
    bool has_speed = false, has_paused = false, paused = false;
    double speed = 1.0;
    int opts_idx = 0;
    if (lua_type(L, 1) == LUA_TSTRING) {
        size_t len = 0;
        const char* p = lua_tolstring(L, 1, &len);
        clip_path.assign(p ? p : "", len);
        if (!lua_isnoneornil(L, 2)) {
            if (lua_type(L, 2) != LUA_TTABLE) return failure(L, "play_pose opts must be a table");
            opts_idx = 2;
        }
    } else if (lua_type(L, 1) == LUA_TTABLE) {
        opts_idx = 1;
        lua_getfield(L, 1, "clip_path");
        if (lua_type(L, -1) != LUA_TSTRING) {
            lua_pop(L, 1);
            return failure(L, "clip_path must be a string");
        }
        size_t len = 0;
        const char* p = lua_tolstring(L, -1, &len);
        clip_path.assign(p ? p : "", len);
        lua_pop(L, 1);
    } else {
        return failure(L, "play_pose expects clip_path string or opts table");
    }
    if (clip_path.empty() || clip_path.size() >= 240)
        return failure(L, "clip_path must be a normalized character/motion/*.paa path");
    std::string parse_err;
    if (opts_idx != 0) {
        if (!read_opt_finite(L, opts_idx, "speed", has_speed, speed, 0.0, 2.0, "speed must be a finite number from 0.0 through 2.0", parse_err))
            return failure(L, parse_err.c_str());
        if (!read_opt_bool(L, opts_idx, "paused", has_paused, paused, "paused must be a boolean", parse_err))
            return failure(L, parse_err.c_str());
    }
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.photo_play_pose(
            s.owner.requirements.user, clip_path, has_speed, static_cast<float>(speed),
            has_paused, paused, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "play_pose failed" : reason.c_str());
    s.used_photo = true;
    lua_pushboolean(L, 1);
    return 1;
}

int photo_stop_pose(lua_State* L) {
    auto& s = script(L);
    if (lua_gettop(L) != 0) return failure(L, "stop_pose takes no arguments");
    if (const auto why = photo_change_gate(s, true)) return failure(L, why);
    if (!s.owner.requirements.photo_stop_pose) return failure(L, "photo studio unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.photo_stop_pose(s.owner.requirements.user, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "stop_pose failed" : reason.c_str());
    s.used_photo = true;
    lua_pushboolean(L, 1);
    return 1;
}

int photo_set_pose_control(lua_State* L) {
    auto& s = script(L);
    if (lua_type(L, 1) != LUA_TTABLE) return failure(L, "set_pose_control expects an opts table");
    if (const auto why = photo_change_gate(s, true)) return failure(L, why);
    if (!s.owner.requirements.photo_set_pose_control) return failure(L, "photo studio unavailable");
    bool has_paused = false, paused = false, has_speed = false, has_scrub = false;
    double speed = 1.0, scrub = 0.0;
    std::string parse_err;
    if (!read_opt_bool(L, 1, "paused", has_paused, paused, "paused must be a boolean", parse_err))
        return failure(L, parse_err.c_str());
    if (!read_opt_finite(L, 1, "speed", has_speed, speed, 0.0, 2.0, "speed must be a finite number from 0.0 through 2.0", parse_err))
        return failure(L, parse_err.c_str());
    if (!read_opt_finite(L, 1, "scrub", has_scrub, scrub, 0.0, 1.0, "scrub must be a finite number from 0.0 through 1.0", parse_err))
        return failure(L, parse_err.c_str());
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.photo_set_pose_control(
            s.owner.requirements.user, has_paused, paused,
            has_speed, static_cast<float>(speed),
            has_scrub, static_cast<float>(scrub), reason);
    }
    if (!ok) return failure(L, reason.empty() ? "set_pose_control failed" : reason.c_str());
    s.used_photo = true;
    lua_pushboolean(L, 1);
    return 1;
}

int photo_set_expression(lua_State* L) {
    auto& s = script(L);
    if (const auto why = photo_change_gate(s, true)) return failure(L, why);
    if (!s.owner.requirements.photo_set_expression) return failure(L, "photo studio unavailable");
    int32_t expr_idx = -1;
    if (lua_type(L, 1) == LUA_TNUMBER) {
        const double v = lua_tonumber(L, 1);
        if (!std::isfinite(v) || v != std::floor(v) || v < 0 || v >= photo_pose_core::kEmotionCount)
            return failure(L, "expression index must be an integer from 0 through 22");
        expr_idx = static_cast<int32_t>(v);
    } else if (lua_type(L, 1) == LUA_TSTRING) {
        size_t len = 0;
        const char* p = lua_tolstring(L, 1, &len);
        if (!p || std::strlen(p) != len) return failure(L, "unknown expression name");
        expr_idx = photo_pose_core::find_emotion_index(p);
        if (expr_idx < 0) return failure(L, "unknown expression name");
    } else {
        return failure(L, "set_expression expects integer 0..22 or emotion name string");
    }
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.photo_set_expression(s.owner.requirements.user, expr_idx, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "set_expression failed" : reason.c_str());
    s.used_photo = true;
    lua_pushboolean(L, 1);
    return 1;
}

int parse_look_at_mode_val(lua_State* L, int idx) {
    if (lua_type(L, idx) == LUA_TNUMBER) {
        const double v = lua_tonumber(L, idx);
        if (!std::isfinite(v) || v != std::floor(v) || v < 0 || v >= photo_pose_core::kLookCount) return -1;
        return static_cast<int>(v);
    }
    if (lua_type(L, idx) == LUA_TSTRING) {
        size_t len = 0;
        const char* p = lua_tolstring(L, idx, &len);
        std::string low(p ? p : "", len);
        for (char& ch : low) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (low == "off") return 0;
        if (low == "eyes") return 1;
        if (low == "head") return 2;
        if (low == "all") return 3;
    }
    return -1;
}

int photo_set_look_at(lua_State* L) {
    auto& s = script(L);
    if (const auto why = photo_change_gate(s, true)) return failure(L, why);
    if (!s.owner.requirements.photo_set_look_at) return failure(L, "photo studio unavailable");
    int mode = -1;
    bool has_strength = false;
    double strength = 1.0;
    if (lua_type(L, 1) == LUA_TTABLE) {
        lua_getfield(L, 1, "mode");
        mode = parse_look_at_mode_val(L, -1);
        lua_pop(L, 1);
        if (mode < 0) return failure(L, "look_at mode must be 0..3 or 'off'|'eyes'|'head'|'all'");
        std::string parse_err;
        if (!read_opt_finite(L, 1, "strength", has_strength, strength, 0.0, 1.0,
                             "strength must be a finite number from 0.0 through 1.0", parse_err))
            return failure(L, parse_err.c_str());
    } else {
        mode = parse_look_at_mode_val(L, 1);
        if (mode < 0) return failure(L, "look_at mode must be 0..3 or 'off'|'eyes'|'head'|'all'");
        if (!lua_isnoneornil(L, 2)) {
            if (lua_type(L, 2) != LUA_TNUMBER)
                return failure(L, "strength must be a finite number from 0.0 through 1.0");
            strength = lua_tonumber(L, 2);
            if (!std::isfinite(strength) || strength < 0.0 || strength > 1.0)
                return failure(L, "strength must be a finite number from 0.0 through 1.0");
            has_strength = true;
        }
    }
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.photo_set_look_at(
            s.owner.requirements.user, static_cast<int32_t>(mode), has_strength, static_cast<float>(strength), reason);
    }
    if (!ok) return failure(L, reason.empty() ? "set_look_at failed" : reason.c_str());
    s.used_photo = true;
    lua_pushboolean(L, 1);
    return 1;
}

int photo_set_character_transform(lua_State* L) {
    auto& s = script(L);
    if (lua_type(L, 1) != LUA_TTABLE) return failure(L, "set_character_transform expects an opts table");
    if (const auto why = photo_change_gate(s, true)) return failure(L, why);
    if (!s.owner.requirements.photo_set_character_transform) return failure(L, "photo studio unavailable");
    bool has_yaw = false, has_ox = false, has_oz = false, has_reset = false, reset = false;
    double yaw = 0.0, ox = 0.0, oz = 0.0;
    std::string parse_err;
    if (!read_opt_finite(L, 1, "yaw", has_yaw, yaw, -180.0, 180.0, "yaw must be in -180..180", parse_err) ||
        !read_opt_finite(L, 1, "offset_x", has_ox, ox, -4.0, 4.0, "offset_x must be in -4.0..4.0", parse_err) ||
        !read_opt_finite(L, 1, "offset_z", has_oz, oz, -4.0, 4.0, "offset_z must be in -4.0..4.0", parse_err) ||
        !read_opt_bool(L, 1, "reset", has_reset, reset, "reset must be a boolean", parse_err))
        return failure(L, parse_err.c_str());
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.photo_set_character_transform(
            s.owner.requirements.user, has_yaw, static_cast<float>(yaw),
            has_ox, static_cast<float>(ox), has_oz, static_cast<float>(oz), reset, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "set_character_transform failed" : reason.c_str());
    s.used_photo = true;
    lua_pushboolean(L, 1);
    return 1;
}

int photo_set_idle_props(lua_State* L) {
    auto& s = script(L);
    if (lua_type(L, 1) != LUA_TTABLE) return failure(L, "set_idle_props expects an opts table");
    if (const auto why = photo_change_gate(s, true)) return failure(L, why);
    if (!s.owner.requirements.photo_set_idle_props) return failure(L, "photo studio unavailable");
    bool has_hide = false, hide = false, has_clear = false, clear_now = false;
    std::string parse_err;
    if (!read_opt_bool(L, 1, "hide", has_hide, hide, "hide must be a boolean", parse_err) ||
        !read_opt_bool(L, 1, "clear_now", has_clear, clear_now, "clear_now must be a boolean", parse_err))
        return failure(L, parse_err.c_str());
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.photo_set_idle_props(s.owner.requirements.user, has_hide, hide, clear_now, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "set_idle_props failed" : reason.c_str());
    s.used_photo = true;
    lua_pushboolean(L, 1);
    return 1;
}

int photo_set_bone_gizmo(lua_State* L) {
    auto& s = script(L);
    if (lua_type(L, 1) != LUA_TTABLE) return failure(L, "set_bone_gizmo expects an opts table");
    if (const auto why = photo_change_gate(s, true)) return failure(L, why);
    if (!s.owner.requirements.photo_set_bone_gizmo) return failure(L, "photo studio unavailable");
    PhotoBoneGizmoConfig upd{};
    std::string parse_err;
    if (!read_opt_bool(L, 1, "visible", upd.has_visible, upd.visible, "visible must be a boolean", parse_err) ||
        !read_opt_bool(L, 1, "anatomical_limits", upd.has_anatomical_limits, upd.anatomical_limits, "anatomical_limits must be a boolean", parse_err))
        return failure(L, parse_err.c_str());
    int64_t sel_1based = 0, bone_1based = 0;
    if (!read_opt_int(L, 1, "selected_bone", upd.has_selected_bone, sel_1based, 1, photo_pose_core::kBoneCount,
                      "selected_bone must be an integer 1..19", parse_err))
        return failure(L, parse_err.c_str());
    if (upd.has_selected_bone) upd.selected_bone = static_cast<int32_t>(sel_1based - 1);

    bool has_bone = false, has_p = false, has_y = false, has_r = false;
    double p = 0.0, y = 0.0, r = 0.0;
    if (!read_opt_int(L, 1, "bone", has_bone, bone_1based, 1, photo_pose_core::kBoneCount,
                      "bone must be an integer 1..19", parse_err) ||
        !read_opt_finite(L, 1, "pitch", has_p, p, -180.0, 180.0, "pitch must be in -180..180", parse_err) ||
        !read_opt_finite(L, 1, "yaw", has_y, y, -180.0, 180.0, "yaw must be in -180..180", parse_err) ||
        !read_opt_finite(L, 1, "roll", has_r, r, -180.0, 180.0, "roll must be in -180..180", parse_err))
        return failure(L, parse_err.c_str());
    if (has_bone || has_p || has_y || has_r) {
        if (!has_bone) return failure(L, "bone (1..19) is required with pitch/yaw/roll");
        upd.has_bone_pyr = true;
        upd.pyr_bone = static_cast<int32_t>(bone_1based - 1);
        upd.pitch_deg = static_cast<float>(p);
        upd.yaw_deg = static_cast<float>(y);
        upd.roll_deg = static_cast<float>(r);
    }

    lua_getfield(L, 1, "bones");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TTABLE) { lua_pop(L, 1); return failure(L, "bones must be a table {[1..19]={p,y,r}}"); }
        const int bt = lua_gettop(L);
        for (int slot = 0; slot < photo_pose_core::kBoneCount; ++slot) {
            lua_rawgeti(L, bt, slot + 1);
            if (!lua_isnil(L, -1)) {
                if (lua_type(L, -1) != LUA_TTABLE) {
                    lua_pop(L, 2);
                    return failure(L, "each bones[i] entry must be a {pitch, yaw, roll} table");
                }
                for (int ax = 0; ax < 3; ++ax) {
                    lua_rawgeti(L, -1, ax + 1);
                    if (lua_type(L, -1) != LUA_TNUMBER) {
                        lua_pop(L, 3);
                        return failure(L, "bone angles must be finite numbers in -180..180");
                    }
                    const double ang = lua_tonumber(L, -1);
                    lua_pop(L, 1);
                    if (!std::isfinite(ang) || ang < -180.0 || ang > 180.0) {
                        lua_pop(L, 2);
                        return failure(L, "bone angles must be finite numbers in -180..180");
                    }
                    upd.bone_pyr[slot][ax] = static_cast<float>(ang);
                }
                upd.bone_pyr_mask |= (1u << slot);
            }
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);

    bool has_rx = false, has_ry = false, has_rz = false;
    double rx = 0.0, ry = 0.0, rz = 0.0;
    if (!read_opt_finite(L, 1, "root_x", has_rx, rx, -1.5, 1.5, "root_x must be in -1.5..1.5", parse_err) ||
        !read_opt_finite(L, 1, "root_y", has_ry, ry, -1.5, 1.5, "root_y must be in -1.5..1.5", parse_err) ||
        !read_opt_finite(L, 1, "root_z", has_rz, rz, -1.5, 1.5, "root_z must be in -1.5..1.5", parse_err))
        return failure(L, parse_err.c_str());
    if (has_rx || has_ry || has_rz) {
        upd.has_root_offset = true;
        upd.root_x = static_cast<float>(rx);
        upd.root_y = static_cast<float>(ry);
        upd.root_z = static_cast<float>(rz);
    }

    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.photo_set_bone_gizmo(s.owner.requirements.user, upd, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "set_bone_gizmo failed" : reason.c_str());
    s.used_photo = true;
    lua_pushboolean(L, 1);
    return 1;
}

int photo_clear_bones(lua_State* L) {
    auto& s = script(L);
    if (lua_gettop(L) != 0) return failure(L, "clear_bones takes no arguments");
    if (const auto why = photo_change_gate(s, true)) return failure(L, why);
    if (!s.owner.requirements.photo_clear_bones) return failure(L, "photo studio unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.photo_clear_bones(s.owner.requirements.user, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "clear_bones failed" : reason.c_str());
    s.used_photo = true;
    lua_pushboolean(L, 1);
    return 1;
}

int photo_set_ik_target(lua_State* L) {
    auto& s = script(L);
    if (const auto why = photo_change_gate(s, true)) return failure(L, why);
    if (!s.owner.requirements.photo_set_ik_target) return failure(L, "photo studio unavailable");
    if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, "chain must be an integer 1..5");
    const double ch = lua_tonumber(L, 1);
    if (!std::isfinite(ch) || ch != std::floor(ch) || ch < 1 || ch > photo_pose_core::kIkChainCount)
        return failure(L, "chain must be an integer 1..5");
    double x = 0.0, y = 0.0, z = 0.0;
    if (lua_type(L, 2) == LUA_TTABLE) {
        const char* keys[3] = {"x", "y", "z"};
        double* dst[3] = {&x, &y, &z};
        for (int i = 0; i < 3; ++i) {
            lua_getfield(L, 2, keys[i]);
            if (lua_isnil(L, -1)) {
                lua_pop(L, 1);
                lua_rawgeti(L, 2, i + 1);
            }
            if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return failure(L, "IK coordinates must be finite numbers"); }
            *dst[i] = lua_tonumber(L, -1);
            lua_pop(L, 1);
        }
    } else {
        if (lua_type(L, 2) != LUA_TNUMBER || lua_type(L, 3) != LUA_TNUMBER || lua_type(L, 4) != LUA_TNUMBER)
            return failure(L, "IK coordinates must be finite numbers");
        x = lua_tonumber(L, 2);
        y = lua_tonumber(L, 3);
        z = lua_tonumber(L, 4);
    }
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z))
        return failure(L, "IK coordinates must be finite numbers");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.photo_set_ik_target(
            s.owner.requirements.user, static_cast<int32_t>(ch) - 1,
            static_cast<float>(x), static_cast<float>(y), static_cast<float>(z), reason);
    }
    if (!ok) return failure(L, reason.empty() ? "set_ik_target failed" : reason.c_str());
    s.used_photo = true;
    lua_pushboolean(L, 1);
    return 1;
}

int photo_clear_ik(lua_State* L) {
    auto& s = script(L);
    if (const auto why = photo_change_gate(s, true)) return failure(L, why);
    if (!s.owner.requirements.photo_clear_ik) return failure(L, "photo studio unavailable");
    int32_t chain = -1;
    if (!lua_isnoneornil(L, 1)) {
        if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, "chain must be nil or an integer 1..5");
        const double ch = lua_tonumber(L, 1);
        if (!std::isfinite(ch) || ch != std::floor(ch) || ch < 1 || ch > photo_pose_core::kIkChainCount)
            return failure(L, "chain must be nil or an integer 1..5");
        chain = static_cast<int32_t>(ch) - 1;
    }
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.photo_clear_ik(s.owner.requirements.user, chain, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "clear_ik failed" : reason.c_str());
    s.used_photo = true;
    lua_pushboolean(L, 1);
    return 1;
}

int photo_set_cloth(lua_State* L) {
    auto& s = script(L);
    if (lua_type(L, 1) != LUA_TTABLE) return failure(L, "set_cloth expects an opts table");
    if (const auto why = photo_change_gate(s, true)) return failure(L, why);
    if (!s.owner.requirements.photo_set_cloth) return failure(L, "photo studio unavailable");
    PhotoClothConfig upd{};
    if (s.owner.requirements.photo_status) {
        Watchdog::HostPause pause(s.owner.watchdog);
        const PhotoStatusConfig st = s.owner.requirements.photo_status(s.owner.requirements.user);
        upd.wind_override = st.cloth_wind_override;
        upd.wind_dir_deg = st.cloth_wind_dir_deg;
        upd.wind_speed = st.cloth_wind_speed;
        upd.wind_lift = st.cloth_wind_lift;
        upd.gravity_override = st.cloth_gravity_override;
        upd.gravity_scale = st.cloth_gravity_scale;
    }
    std::string parse_err;
    if (!read_opt_bool(L, 1, "freeze", upd.has_freeze, upd.freeze, "freeze must be a boolean", parse_err))
        return failure(L, parse_err.c_str());

    bool has_wo = false, wo = false, has_wd = false, has_ws = false, has_wl = false;
    double wd = upd.wind_dir_deg, ws = upd.wind_speed, wl = upd.wind_lift;
    if (!read_opt_bool(L, 1, "wind_override", has_wo, wo, "wind_override must be a boolean", parse_err) ||
        !read_opt_finite(L, 1, "wind_dir_deg", has_wd, wd, -360.0, 360.0, "wind_dir_deg must be in -360..360", parse_err) ||
        !read_opt_finite(L, 1, "wind_speed", has_ws, ws, 0.0, 50.0, "wind_speed must be in 0..50", parse_err) ||
        !read_opt_finite(L, 1, "wind_lift", has_wl, wl, -20.0, 20.0, "wind_lift must be in -20..20", parse_err))
        return failure(L, parse_err.c_str());
    if (has_wo || has_wd || has_ws || has_wl) {
        upd.has_wind = true;
        if (has_wo) upd.wind_override = wo;
        upd.wind_dir_deg = static_cast<float>(wd);
        upd.wind_speed = static_cast<float>(ws);
        upd.wind_lift = static_cast<float>(wl);
    }

    bool has_go = false, go = false, has_gs = false;
    double gs = upd.gravity_scale;
    if (!read_opt_bool(L, 1, "gravity_override", has_go, go, "gravity_override must be a boolean", parse_err) ||
        !read_opt_finite(L, 1, "gravity_scale", has_gs, gs, -5.0, 5.0, "gravity_scale must be in -5..5", parse_err))
        return failure(L, parse_err.c_str());
    if (has_go || has_gs) {
        upd.has_gravity = true;
        if (has_go) upd.gravity_override = go;
        upd.gravity_scale = static_cast<float>(gs);
    }

    bool has_rc = false;
    if (!read_opt_bool(L, 1, "reset_cloth", has_rc, upd.reset_cloth, "reset_cloth must be a boolean", parse_err))
        return failure(L, parse_err.c_str());

    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.photo_set_cloth(s.owner.requirements.user, upd, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "set_cloth failed" : reason.c_str());
    s.used_photo = true;
    lua_pushboolean(L, 1);
    return 1;
}

int photo_reset_cloth(lua_State* L) {
    auto& s = script(L);
    if (lua_gettop(L) != 0) return failure(L, "reset_cloth takes no arguments");
    if (const auto why = photo_change_gate(s, true)) return failure(L, why);
    if (!s.owner.requirements.photo_reset_cloth) return failure(L, "photo studio unavailable");
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.photo_reset_cloth(s.owner.requirements.user, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "reset_cloth failed" : reason.c_str());
    s.used_photo = true;
    lua_pushboolean(L, 1);
    return 1;
}

int photo_set_world_speed(lua_State* L) {
    auto& s = script(L);
    if (const auto why = photo_change_gate(s, true)) return failure(L, why);
    if (!s.owner.requirements.photo_set_world_speed) return failure(L, "photo studio unavailable");
    bool active = true, frozen = false;
    double speed = 1.0;
    if (lua_isnoneornil(L, 1)) {
        active = false;
    } else if (lua_type(L, 1) == LUA_TTABLE) {
        bool has_a = false, has_f = false, has_s = false;
        std::string parse_err;
        if (!read_opt_bool(L, 1, "active", has_a, active, "active must be a boolean", parse_err) ||
            !read_opt_bool(L, 1, "frozen", has_f, frozen, "frozen must be a boolean", parse_err) ||
            !read_opt_finite(L, 1, "speed", has_s, speed, 0.0, 3.0, "speed must be in 0.0..3.0", parse_err))
            return failure(L, parse_err.c_str());
    } else if (lua_type(L, 1) == LUA_TNUMBER) {
        speed = lua_tonumber(L, 1);
        if (!std::isfinite(speed) || speed < 0.0 || speed > 3.0)
            return failure(L, "speed must be in 0.0..3.0");
        if (!lua_isnoneornil(L, 2)) {
            if (lua_type(L, 2) != LUA_TBOOLEAN) return failure(L, "frozen must be a boolean");
            frozen = (lua_toboolean(L, 2) != 0);
        }
        active = frozen || std::fabs(speed - 1.0) >= 0.005;
    } else {
        return failure(L, "set_world_speed expects nil, opts table, or speed number");
    }
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.photo_set_world_speed(
            s.owner.requirements.user, active, static_cast<float>(speed), frozen, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "set_world_speed failed" : reason.c_str());
    s.used_photo = true;
    lua_pushboolean(L, 1);
    return 1;
}

int photo_set_light(lua_State* L) {
    auto& s = script(L);
    if (const auto why = photo_change_gate(s, true)) return failure(L, why);
    if (!s.owner.requirements.photo_set_light) return failure(L, "photo studio unavailable");
    if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, "light slot must be an integer 1..3");
    const double slot_num = lua_tonumber(L, 1);
    if (!std::isfinite(slot_num) || slot_num != std::floor(slot_num) || slot_num < 1 || slot_num > photo_pose_core::kStudioLightCount)
        return failure(L, "light slot must be an integer 1..3");
    if (lua_type(L, 2) != LUA_TTABLE) return failure(L, "set_light expects an opts table");

    PhotoLightConfig cfg{};
    std::string parse_err;
    bool has_en = false, has_two = false;
    int64_t kind = 0, r_i = 255, g_i = 255, b_i = 255;
    bool has_kind = false, has_r = false, has_g = false, has_b = false;
    double inten = 12.0, rng = 10.0, soft = 0.35, wd = 1.2, ht = 1.0, yaw = 0.0, pitch = 0.0;
    bool has_in = false, has_rng = false, has_soft = false, has_wd = false, has_ht = false, has_yaw = false, has_pitch = false;
    if (!read_opt_bool(L, 2, "enabled", has_en, cfg.enabled, "enabled must be a boolean", parse_err) ||
        !read_opt_int(L, 2, "kind", has_kind, kind, 0, 4, "kind must be 0..4", parse_err) ||
        !read_opt_int(L, 2, "r", has_r, r_i, 0, 255, "r must be 0..255", parse_err) ||
        !read_opt_int(L, 2, "g", has_g, g_i, 0, 255, "g must be 0..255", parse_err) ||
        !read_opt_int(L, 2, "b", has_b, b_i, 0, 255, "b must be 0..255", parse_err) ||
        !read_opt_finite(L, 2, "intensity", has_in, inten, 0.0, 150.0, "intensity must be in 0..150", parse_err) ||
        !read_opt_finite(L, 2, "range", has_rng, rng, 0.5, 50.0, "range must be in 0.5..50", parse_err) ||
        !read_opt_finite(L, 2, "softness", has_soft, soft, 0.01, 3.0, "softness must be in 0.01..3.0", parse_err) ||
        !read_opt_finite(L, 2, "width", has_wd, wd, 0.05, 6.0, "width must be in 0.05..6.0", parse_err) ||
        !read_opt_finite(L, 2, "height", has_ht, ht, 0.10, 6.0, "height must be in 0.10..6.0", parse_err) ||
        !read_opt_finite(L, 2, "yaw", has_yaw, yaw, -180.0, 180.0, "yaw must be in -180..180", parse_err) ||
        !read_opt_finite(L, 2, "pitch", has_pitch, pitch, -89.0, 89.0, "pitch must be in -89..89", parse_err) ||
        !read_opt_bool(L, 2, "two_side", has_two, cfg.two_side, "two_side must be a boolean", parse_err))
        return failure(L, parse_err.c_str());

    if (!has_yaw) {
        if (!read_opt_finite(L, 2, "yaw_deg", has_yaw, yaw, -180.0, 180.0, "yaw_deg must be in -180..180", parse_err))
            return failure(L, parse_err.c_str());
    }
    if (!has_pitch) {
        if (!read_opt_finite(L, 2, "pitch_deg", has_pitch, pitch, -89.0, 89.0, "pitch_deg must be in -89..89", parse_err))
            return failure(L, parse_err.c_str());
    }
    lua_getfield(L, 2, "pos");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TTABLE) { lua_pop(L, 1); return failure(L, "pos must be {x, y, z}"); }
        const char* keys[3] = {"x", "y", "z"};
        for (int i = 0; i < 3; ++i) {
            lua_getfield(L, -1, keys[i]);
            if (lua_isnil(L, -1)) {
                lua_pop(L, 1);
                lua_rawgeti(L, -1, i + 1);
            }
            if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 2); return failure(L, "pos coordinates must be finite numbers"); }
            const double pv = lua_tonumber(L, -1);
            lua_pop(L, 1);
            if (!std::isfinite(pv)) { lua_pop(L, 1); return failure(L, "pos coordinates must be finite numbers"); }
            cfg.pos[i] = static_cast<float>(pv);
        }
    }
    lua_pop(L, 1);

    cfg.kind = static_cast<int32_t>(kind);
    cfg.r = static_cast<uint8_t>(r_i);
    cfg.g = static_cast<uint8_t>(g_i);
    cfg.b = static_cast<uint8_t>(b_i);
    cfg.intensity = static_cast<float>(inten);
    cfg.range = static_cast<float>(rng);
    cfg.softness = static_cast<float>(soft);
    cfg.width = static_cast<float>(wd);
    cfg.height = static_cast<float>(ht);
    cfg.yaw_deg = static_cast<float>(yaw);
    cfg.pitch_deg = static_cast<float>(pitch);

    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.photo_set_light(
            s.owner.requirements.user, static_cast<int32_t>(slot_num) - 1, cfg, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "set_light failed" : reason.c_str());
    s.used_photo = true;
    lua_pushboolean(L, 1);
    return 1;
}

int photo_set_lantern_suppressed(lua_State* L) {
    auto& s = script(L);
    if (lua_type(L, 1) != LUA_TBOOLEAN) return failure(L, "set_lantern_suppressed expects a boolean");
    if (const auto why = photo_change_gate(s, true)) return failure(L, why);
    if (!s.owner.requirements.photo_set_lantern_suppressed) return failure(L, "photo studio unavailable");
    const bool sup = (lua_toboolean(L, 1) != 0);
    std::string reason;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = s.owner.requirements.photo_set_lantern_suppressed(s.owner.requirements.user, sup, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "set_lantern_suppressed failed" : reason.c_str());
    s.used_photo = true;
    lua_pushboolean(L, 1);
    return 1;
}

int photo_reset(lua_State* L) {
    auto& s = script(L);
    if (lua_gettop(L) != 0) return failure(L, "reset takes no arguments");
    if (const auto why = photo_change_gate(s, false)) return failure(L, why);
    if (!s.owner.requirements.photo_reset_overrides) return failure(L, "photo studio unavailable");
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        s.owner.requirements.photo_reset_overrides(
            s.owner.requirements.user, s.owner.world_ready.load(std::memory_order_acquire));
        // reset() clears the entire native studio, including other scripts' effects.
        for (auto& other : s.owner.scripts) if (other) other->used_photo = false;
        s.used_photo = false;
    }
    lua_pushboolean(L, 1);
    return 1;
}

void setup_modules(lua_State* L, int globals) {
    register_game_hook_type(L);
    register_vfx_type(L);
    lua_newtable(L);
    closure(L, "address", address, 0); closure(L, "status", address, 1);
    lua_pushcfunction(L, pack); lua_setfield(L, -2, "pack");
    if (script(L).native_allowed) {
        lua_pushcfunction(L, patch); lua_setfield(L, -2, "patch");
        lua_pushcfunction(L, rule); lua_setfield(L, -2, "rule");
        lua_pushcfunction(L, cell); lua_setfield(L, -2, "cell");
        lua_pushcfunction(L, set_cell); lua_setfield(L, -2, "set_cell");
        lua_pushcfunction(L, table_keep); lua_setfield(L, -2, "table_keep");
        lua_pushcfunction(L, table_rows); lua_setfield(L, -2, "table_rows");
        lua_pushcfunction(L, tick); lua_setfield(L, -2, "tick");
        lua_pushcfunction(L, clock_rate); lua_setfield(L, -2, "clock_rate");
    }
    const bool api2 = script(L).manifest.lua_api >= 2;
    if (api2) { lua_pushcfunction(L, value); lua_setfield(L, -2, "value"); }
    lua_setfield(L, globals, "cdal");
    if (api2) {
        lua_newtable(L);
        lua_pushcfunction(L, game_player); lua_setfield(L, -2, "player");
        if (script(L).manifest.lua_api >= 3) {
            lua_newtable(L);
            if (script(L).changes_allowed && !script(L).console) {
                lua_pushcfunction(L, equipment_equip); lua_setfield(L, -2, "equip");
                lua_pushcfunction(L, equipment_unequip); lua_setfield(L, -2, "unequip");
            }
            if (script(L).manifest.lua_api >= 10 && !script(L).console) {
                lua_pushcfunction(L, equipment_has_item); lua_setfield(L, -2, "has_item");
            }
            lua_newtable(L);
            lua_pushcfunction(L, equipment_call); lua_setfield(L, -2, "__call");
            lua_pushboolean(L, false); lua_setfield(L, -2, "__metatable");
            lua_setmetatable(L, -2);
        } else lua_pushcfunction(L, game_equipment);
        lua_setfield(L, -2, "equipment");
        if (script(L).manifest.lua_api >= 3) {
            lua_newtable(L);
            lua_pushcfunction(L, stats_read); lua_setfield(L, -2, "read");
            lua_pushcfunction(L, stats_list); lua_setfield(L, -2, "list");
            if (script(L).manifest.lua_api >= 8) {
                lua_pushcfunction(L, stats_find_by_name); lua_setfield(L, -2, "find_by_name");
            }
            if (script(L).changes_allowed) {
                lua_pushcfunction(L, stats_add); lua_setfield(L, -2, "add");
                lua_pushcfunction(L, stats_add_actor); lua_setfield(L, -2, "add_actor");
            }
            lua_newtable(L);
            lua_pushcfunction(L, stats_call); lua_setfield(L, -2, "__call");
            lua_pushboolean(L, false); lua_setfield(L, -2, "__metatable");
            lua_setmetatable(L, -2);
        } else lua_pushcfunction(L, game_stats);
        lua_setfield(L, -2, "stats");
        if (script(L).manifest.lua_api >= 3) {
            if (script(L).manifest.lua_api >= 5) {
                lua_newtable(L);
                lua_pushcfunction(L, actors_nearby); lua_setfield(L, -2, "nearby");
                lua_pushcfunction(L, actors_screen_bounds); lua_setfield(L, -2, "screen_bounds");
                if (script(L).manifest.lua_api >= 7) {
                    lua_pushcfunction(L, actors_has_aggro); lua_setfield(L, -2, "has_aggro");
                }
                if (script(L).manifest.lua_api >= 8) {
                    lua_pushcfunction(L, actors_is_groggy); lua_setfield(L, -2, "is_groggy");
                    lua_pushcfunction(L, actors_stat); lua_setfield(L, -2, "stat");
                    if (script(L).changes_allowed && !script(L).console) {
                        lua_pushcfunction(L, actors_add_groggy); lua_setfield(L, -2, "add_groggy");
                        lua_pushcfunction(L, actors_apply_impulse); lua_setfield(L, -2, "apply_impulse");
                    }
                }
                lua_newtable(L);
                lua_pushcfunction(L, actors_call); lua_setfield(L, -2, "__call");
                lua_pushboolean(L, false); lua_setfield(L, -2, "__metatable");
                lua_setmetatable(L, -2);
            } else lua_pushcfunction(L, game_actors);
            lua_setfield(L, -2, "actors");
            lua_pushcfunction(L, game_position); lua_setfield(L, -2, "position");
            lua_pushcfunction(L, game_player_position); lua_setfield(L, -2, "player_position");
            lua_pushcfunction(L, game_camera_position); lua_setfield(L, -2, "camera_position");
            lua_pushcfunction(L, game_player_state); lua_setfield(L, -2, "player_state");
            lua_pushcfunction(L, game_focused_player); lua_setfield(L, -2, "focused_player");
            lua_pushcfunction(L, item_name); lua_setfield(L, -2, "item_name");
            lua_pushcfunction(L, item_display_name); lua_setfield(L, -2, "item_display_name");
            lua_pushcfunction(L, item_info); lua_setfield(L, -2, "item_info");
            if (script(L).manifest.lua_api >= 5) {
                lua_pushcfunction(L, game_item_is_dyeable); lua_setfield(L, -2, "item_is_dyeable");
            }
            lua_pushcfunction(L, stat_name); lua_setfield(L, -2, "stat_name");
            lua_pushcfunction(L, character_name); lua_setfield(L, -2, "character_name");
            lua_pushcfunction(L, character_display_name); lua_setfield(L, -2, "character_display_name");
            lua_newtable(L);
            lua_pushcfunction(L, items_find); lua_setfield(L, -2, "find");
            if (script(L).manifest.lua_api >= 4) {
                lua_pushcfunction(L, items_search); lua_setfield(L, -2, "search");
            }
            if (script(L).manifest.lua_api >= 6) {
                lua_pushcfunction(L, item_info); lua_setfield(L, -2, "info");
            }
            lua_setfield(L, -2, "items");
            if (script(L).manifest.lua_api >= 4) {
                lua_newtable(L);
                lua_pushcfunction(L, data_table_find<DataTableKind::Categories>); lua_setfield(L, -2, "find");
                lua_pushcfunction(L, data_table_info<DataTableKind::Categories>); lua_setfield(L, -2, "info");
                lua_setfield(L, -2, "categories");
            }
            if (script(L).manifest.lua_api >= 6) {
                lua_newtable(L);
                lua_pushcfunction(L, data_table_find<DataTableKind::Characters>); lua_setfield(L, -2, "find");
                lua_pushcfunction(L, data_table_info<DataTableKind::Characters>); lua_setfield(L, -2, "info");
                lua_setfield(L, -2, "characters");
                lua_newtable(L);
                lua_pushcfunction(L, data_table_find<DataTableKind::Skills>); lua_setfield(L, -2, "find");
                lua_pushcfunction(L, data_table_info<DataTableKind::Skills>); lua_setfield(L, -2, "info");
                lua_pushcfunction(L, skills_sublevel); lua_setfield(L, -2, "sublevel");
                lua_pushcfunction(L, skills_sublevels); lua_setfield(L, -2, "sublevels");
                if (script(L).manifest.lua_api >= 7) {
                    lua_pushcfunction(L, skills_max_level); lua_setfield(L, -2, "max_level");
                    if (script(L).changes_allowed && !script(L).console) {
                        lua_pushcfunction(L, skills_set_max_level); lua_setfield(L, -2, "set_max_level");
                        lua_pushcfunction(L, skills_learn); lua_setfield(L, -2, "learn");
                        lua_pushcfunction(L, skills_reset); lua_setfield(L, -2, "reset");
                    }
                }
                lua_setfield(L, -2, "skills");
                lua_newtable(L);
                lua_pushcfunction(L, data_table_find<DataTableKind::Buffs>); lua_setfield(L, -2, "find");
                lua_pushcfunction(L, data_table_info<DataTableKind::Buffs>); lua_setfield(L, -2, "info");
                lua_pushcfunction(L, buffs_active); lua_setfield(L, -2, "active");
                if (script(L).manifest.lua_api >= 8) {
                    lua_pushcfunction(L, buffs_has); lua_setfield(L, -2, "has");
                    if (script(L).changes_allowed && !script(L).console) {
                        lua_pushcfunction(L, buffs_apply); lua_setfield(L, -2, "apply");
                        lua_pushcfunction(L, buffs_remove); lua_setfield(L, -2, "remove");
                        lua_pushcfunction(L, buffs_clear); lua_setfield(L, -2, "clear");
                    }
                }
                lua_setfield(L, -2, "buffs");
                lua_newtable(L);
                lua_pushcfunction(L, data_table_find<DataTableKind::Quests>); lua_setfield(L, -2, "find");
                lua_pushcfunction(L, data_table_info<DataTableKind::Quests>); lua_setfield(L, -2, "info");
                lua_pushcfunction(L, quests_status); lua_setfield(L, -2, "status");
                lua_pushcfunction(L, quests_active); lua_setfield(L, -2, "active");
                lua_setfield(L, -2, "quests");
                lua_newtable(L);
                lua_pushcfunction(L, factions_agreement); lua_setfield(L, -2, "agreement");
                lua_setfield(L, -2, "factions");
                lua_newtable(L);
                lua_pushcfunction(L, data_table_find<DataTableKind::Stores>); lua_setfield(L, -2, "find");
                lua_pushcfunction(L, data_table_info<DataTableKind::Stores>); lua_setfield(L, -2, "info");
                lua_setfield(L, -2, "stores");
                lua_newtable(L);
                lua_pushcfunction(L, data_table_find<DataTableKind::CraftTools>); lua_setfield(L, -2, "find");
                lua_pushcfunction(L, data_table_info<DataTableKind::CraftTools>); lua_setfield(L, -2, "info");
                lua_setfield(L, -2, "craft_tools");
                if (script(L).manifest.lua_api >= 7) {
                    lua_newtable(L);
                    lua_pushcfunction(L, data_table_find<DataTableKind::Recipes>); lua_setfield(L, -2, "find");
                    lua_pushcfunction(L, data_table_info<DataTableKind::Recipes>); lua_setfield(L, -2, "info");
                    lua_setfield(L, -2, "recipes");
                }
            }
            lua_pushcfunction(L, game_time); lua_setfield(L, -2, "time");
            setup_weather_policy(L); lua_setfield(L, -2, "weather");
            lua_pushcfunction(L, game_in_cutscene); lua_setfield(L, -2, "in_cutscene");
            lua_pushcfunction(L, equipment_snapshot); lua_setfield(L, -2, "equipment_snapshot");
            lua_newtable(L);
            lua_pushcfunction(L, inventory_count); lua_setfield(L, -2, "count");
            lua_pushcfunction(L, inventory_list); lua_setfield(L, -2, "list");
            if (script(L).changes_allowed && !script(L).console) {
                lua_pushcfunction(L, inventory_add); lua_setfield(L, -2, "add");
                lua_pushcfunction(L, inventory_remove); lua_setfield(L, -2, "remove");
            }
            lua_setfield(L, -2, "inventory");
            lua_newtable(L);
            lua_pushcfunction(L, world_map_marker); lua_setfield(L, -2, "map_marker");
            lua_pushcfunction(L, world_target); lua_setfield(L, -2, "target");
            lua_pushcfunction(L, world_time_scale); lua_setfield(L, -2, "time_scale");
            if (script(L).manifest.lua_api >= 4) {
                lua_pushcfunction(L, world_game_speed); lua_setfield(L, -2, "game_speed");
                lua_pushcfunction(L, world_ground_height); lua_setfield(L, -2, "ground_height");
                lua_pushcfunction(L, world_raycast); lua_setfield(L, -2, "raycast");
                lua_pushcfunction(L, world_map_zoom); lua_setfield(L, -2, "map_zoom");
                lua_pushcfunction(L, world_map_zoom_scale); lua_setfield(L, -2, "map_zoom_scale");
            }
            if (script(L).manifest.lua_api >= 7) {
                lua_pushcfunction(L, world_raycast_segment); lua_setfield(L, -2, "raycast_segment");
                lua_pushcfunction(L, world_raycast_dir); lua_setfield(L, -2, "raycast_dir");
                lua_pushcfunction(L, world_wind_scale); lua_setfield(L, -2, "wind_scale");
                lua_pushcfunction(L, world_trails_enabled); lua_setfield(L, -2, "trails_enabled");
            }
            if (script(L).manifest.lua_api >= 8) {
                lua_pushcfunction(L, world_day_speed); lua_setfield(L, -2, "day_speed");
                lua_pushcfunction(L, world_fast_travel_anywhere); lua_setfield(L, -2, "fast_travel_anywhere");
            }
            if (script(L).manifest.lua_api >= 9) {
                lua_pushcfunction(L, world_spawned_actors); lua_setfield(L, -2, "spawned_actors");
                lua_pushcfunction(L, world_pacify_enemies); lua_setfield(L, -2, "pacify_enemies");
                lua_pushcfunction(L, world_spawned_props); lua_setfield(L, -2, "spawned_props");
                lua_pushcfunction(L, world_list_destructible_props); lua_setfield(L, -2, "list_destructible_props");
            }
            if (script(L).changes_allowed && !script(L).console) {
                lua_pushcfunction(L, world_set_time); lua_setfield(L, -2, "set_time");
                lua_pushcfunction(L, world_set_weather); lua_setfield(L, -2, "set_weather");
                lua_pushcfunction(L, world_reset_weather); lua_setfield(L, -2, "reset_weather");
                lua_pushcfunction(L, world_teleport); lua_setfield(L, -2, "teleport");
                lua_pushcfunction(L, world_set_time_scale); lua_setfield(L, -2, "set_time_scale");
                if (script(L).manifest.lua_api >= 4) {
                    lua_pushcfunction(L, world_set_game_speed); lua_setfield(L, -2, "set_game_speed");
                    lua_pushcfunction(L, world_set_map_zoom_scale); lua_setfield(L, -2, "set_map_zoom_scale");
                }
                if (script(L).manifest.lua_api >= 7) {
                    lua_pushcfunction(L, world_set_wind_scale); lua_setfield(L, -2, "set_wind_scale");
                    lua_pushcfunction(L, world_set_trails_enabled); lua_setfield(L, -2, "set_trails_enabled");
                }
                if (script(L).manifest.lua_api >= 8) {
                    lua_pushcfunction(L, world_set_day_speed); lua_setfield(L, -2, "set_day_speed");
                    lua_pushcfunction(L, world_set_fast_travel_anywhere); lua_setfield(L, -2, "set_fast_travel_anywhere");
                }
                if (script(L).manifest.lua_api >= 9) {
                    lua_pushcfunction(L, world_spawn_actor); lua_setfield(L, -2, "spawn_actor");
                    lua_pushcfunction(L, world_despawn_actor); lua_setfield(L, -2, "despawn_actor");
                    lua_pushcfunction(L, world_clear_spawned_actors); lua_setfield(L, -2, "clear_spawned_actors");
                    lua_pushcfunction(L, world_set_actor_pacified); lua_setfield(L, -2, "set_actor_pacified");
                    lua_pushcfunction(L, world_set_pacify_enemies); lua_setfield(L, -2, "set_pacify_enemies");
                    lua_pushcfunction(L, world_spawn_prop); lua_setfield(L, -2, "spawn_prop");
                    lua_pushcfunction(L, world_despawn_prop); lua_setfield(L, -2, "despawn_prop");
                    lua_pushcfunction(L, world_clear_spawned_props); lua_setfield(L, -2, "clear_spawned_props");
                }
            }
            lua_setfield(L, -2, "world");
            if (script(L).manifest.lua_api >= 4) {
                lua_newtable(L);
                lua_pushcfunction(L, gameplay_interact_hold); lua_setfield(L, -2, "interact_hold");
                lua_pushcfunction(L, gameplay_durability_wear); lua_setfield(L, -2, "durability_wear");
                lua_pushcfunction(L, gameplay_gather_multiplier); lua_setfield(L, -2, "gather_multiplier");
                lua_pushcfunction(L, gameplay_damage_dealt); lua_setfield(L, -2, "damage_dealt");
                lua_pushcfunction(L, gameplay_damage_taken); lua_setfield(L, -2, "damage_taken");
                lua_pushcfunction(L, gameplay_skill_xp_multiplier); lua_setfield(L, -2, "skill_xp_multiplier");
                lua_pushcfunction(L, gameplay_ammo_saving); lua_setfield(L, -2, "ammo_saving");
                lua_pushcfunction(L, gameplay_infinite_items); lua_setfield(L, -2, "infinite_items");
                lua_pushcfunction(L, gameplay_stamina_cost_scale); lua_setfield(L, -2, "stamina_cost_scale");
                lua_pushcfunction(L, gameplay_mp_cost_scale); lua_setfield(L, -2, "mp_cost_scale");
                lua_pushcfunction(L, gameplay_flight_freedom); lua_setfield(L, -2, "flight_freedom");
                lua_pushcfunction(L, gameplay_no_timewrap_cooldown); lua_setfield(L, -2, "no_timewrap_cooldown");
                lua_pushcfunction(L, gameplay_parry_window_scale); lua_setfield(L, -2, "parry_window_scale");
                lua_pushcfunction(L, gameplay_menu_time_scale); lua_setfield(L, -2, "menu_time_scale");
                lua_pushcfunction(L, gameplay_stealth); lua_setfield(L, -2, "stealth");
                lua_pushcfunction(L, gameplay_no_wanted); lua_setfield(L, -2, "no_wanted");
                lua_pushcfunction(L, gameplay_shop_price_scale); lua_setfield(L, -2, "shop_price_scale");
                lua_pushcfunction(L, gameplay_craft_cost_scale); lua_setfield(L, -2, "craft_cost_scale");
                if (script(L).manifest.lua_api >= 6) {
                    lua_pushcfunction(L, gameplay_item_cooldown_scale); lua_setfield(L, -2, "item_cooldown_scale");
                    lua_pushcfunction(L, gameplay_loot_drop_scale); lua_setfield(L, -2, "loot_drop_scale");
                }
                if (script(L).manifest.lua_api >= 7) {
                    lua_pushcfunction(L, gameplay_parry_range_scale); lua_setfield(L, -2, "parry_range_scale");
                    lua_pushcfunction(L, gameplay_conquest_gauge_scale); lua_setfield(L, -2, "conquest_gauge_scale");
                    lua_pushcfunction(L, gameplay_ignore_wanted_surcharge); lua_setfield(L, -2, "ignore_wanted_surcharge");
                }
                if (script(L).manifest.lua_api >= 8) {
                    lua_pushcfunction(L, gameplay_hp_regen_scale); lua_setfield(L, -2, "hp_regen_scale");
                    lua_pushcfunction(L, gameplay_stamina_regen_scale); lua_setfield(L, -2, "stamina_regen_scale");
                    lua_pushcfunction(L, gameplay_mp_regen_scale); lua_setfield(L, -2, "mp_regen_scale");
                    lua_pushcfunction(L, gameplay_no_fall_damage); lua_setfield(L, -2, "no_fall_damage");
                }
                if (script(L).changes_allowed && !script(L).console) {
                    lua_pushcfunction(L, gameplay_set_interact_hold); lua_setfield(L, -2, "set_interact_hold");
                    lua_pushcfunction(L, gameplay_set_durability_wear); lua_setfield(L, -2, "set_durability_wear");
                    lua_pushcfunction(L, gameplay_set_gather_multiplier); lua_setfield(L, -2, "set_gather_multiplier");
                    lua_pushcfunction(L, gameplay_set_damage_dealt); lua_setfield(L, -2, "set_damage_dealt");
                    lua_pushcfunction(L, gameplay_set_damage_taken); lua_setfield(L, -2, "set_damage_taken");
                    lua_pushcfunction(L, gameplay_set_skill_xp_multiplier); lua_setfield(L, -2, "set_skill_xp_multiplier");
                    lua_pushcfunction(L, gameplay_set_ammo_saving); lua_setfield(L, -2, "set_ammo_saving");
                    lua_pushcfunction(L, gameplay_set_infinite_items); lua_setfield(L, -2, "set_infinite_items");
                    lua_pushcfunction(L, gameplay_set_stamina_cost_scale); lua_setfield(L, -2, "set_stamina_cost_scale");
                    lua_pushcfunction(L, gameplay_set_mp_cost_scale); lua_setfield(L, -2, "set_mp_cost_scale");
                    lua_pushcfunction(L, gameplay_set_flight_freedom); lua_setfield(L, -2, "set_flight_freedom");
                    lua_pushcfunction(L, gameplay_set_no_timewrap_cooldown); lua_setfield(L, -2, "set_no_timewrap_cooldown");
                    lua_pushcfunction(L, gameplay_set_parry_window_scale); lua_setfield(L, -2, "set_parry_window_scale");
                    lua_pushcfunction(L, gameplay_set_menu_time_scale); lua_setfield(L, -2, "set_menu_time_scale");
                    lua_pushcfunction(L, gameplay_set_stealth); lua_setfield(L, -2, "set_stealth");
                    lua_pushcfunction(L, gameplay_set_no_wanted); lua_setfield(L, -2, "set_no_wanted");
                    lua_pushcfunction(L, gameplay_set_shop_price_scale); lua_setfield(L, -2, "set_shop_price_scale");
                    lua_pushcfunction(L, gameplay_set_craft_cost_scale); lua_setfield(L, -2, "set_craft_cost_scale");
                    if (script(L).manifest.lua_api >= 6) {
                        lua_pushcfunction(L, gameplay_set_item_cooldown_scale); lua_setfield(L, -2, "set_item_cooldown_scale");
                        lua_pushcfunction(L, gameplay_set_loot_drop_scale); lua_setfield(L, -2, "set_loot_drop_scale");
                    }
                    if (script(L).manifest.lua_api >= 7) {
                        lua_pushcfunction(L, gameplay_set_parry_range_scale); lua_setfield(L, -2, "set_parry_range_scale");
                        lua_pushcfunction(L, gameplay_set_conquest_gauge_scale); lua_setfield(L, -2, "set_conquest_gauge_scale");
                        lua_pushcfunction(L, gameplay_set_ignore_wanted_surcharge); lua_setfield(L, -2, "set_ignore_wanted_surcharge");
                    }
                    if (script(L).manifest.lua_api >= 8) {
                        lua_pushcfunction(L, gameplay_set_hp_regen_scale); lua_setfield(L, -2, "set_hp_regen_scale");
                        lua_pushcfunction(L, gameplay_set_stamina_regen_scale); lua_setfield(L, -2, "set_stamina_regen_scale");
                        lua_pushcfunction(L, gameplay_set_mp_regen_scale); lua_setfield(L, -2, "set_mp_regen_scale");
                        lua_pushcfunction(L, gameplay_set_no_fall_damage); lua_setfield(L, -2, "set_no_fall_damage");
                    }
                }
                lua_setfield(L, -2, "gameplay");
                lua_newtable(L);
                lua_pushcfunction(L, movement_free_fly); lua_setfield(L, -2, "free_fly");
                lua_pushcfunction(L, movement_fly_speed); lua_setfield(L, -2, "fly_speed");
                lua_pushcfunction(L, movement_speed); lua_setfield(L, -2, "speed");
                lua_pushcfunction(L, movement_jump_scale); lua_setfield(L, -2, "jump_scale");
                if (script(L).changes_allowed && !script(L).console) {
                    lua_pushcfunction(L, movement_set_free_fly); lua_setfield(L, -2, "set_free_fly");
                    lua_pushcfunction(L, movement_set_fly_speed); lua_setfield(L, -2, "set_fly_speed");
                    lua_pushcfunction(L, movement_set_speed); lua_setfield(L, -2, "set_speed");
                    lua_pushcfunction(L, movement_set_jump_scale); lua_setfield(L, -2, "set_jump_scale");
                }
                lua_setfield(L, -2, "movement");
                lua_newtable(L);
                lua_pushcfunction(L, camera_fov); lua_setfield(L, -2, "fov");
                lua_pushcfunction(L, camera_pose); lua_setfield(L, -2, "pose");
                lua_pushcfunction(L, camera_roll); lua_setfield(L, -2, "roll");
                lua_pushcfunction(L, camera_free_cam); lua_setfield(L, -2, "free_cam");
                lua_pushcfunction(L, camera_free_cam_speed); lua_setfield(L, -2, "free_cam_speed");
                lua_pushcfunction(L, camera_dof); lua_setfield(L, -2, "dof");
                lua_pushcfunction(L, camera_world_to_screen); lua_setfield(L, -2, "world_to_screen");
                if (script(L).manifest.lua_api >= 5) {
                    lua_pushcfunction(L, camera_unproject_ray); lua_setfield(L, -2, "unproject_ray");
                }
                if (script(L).manifest.lua_api >= 9) {
                    lua_pushcfunction(L, camera_distance_scale); lua_setfield(L, -2, "distance_scale");
                    lua_pushcfunction(L, camera_offset); lua_setfield(L, -2, "offset");
                    lua_pushcfunction(L, camera_turn_speed); lua_setfield(L, -2, "turn_speed");
                    lua_pushcfunction(L, camera_rig); lua_setfield(L, -2, "rig");
                }
                if (script(L).changes_allowed && !script(L).console) {
                    lua_pushcfunction(L, camera_set_fov); lua_setfield(L, -2, "set_fov");
                    lua_pushcfunction(L, camera_set_roll); lua_setfield(L, -2, "set_roll");
                    lua_pushcfunction(L, camera_set_free_cam); lua_setfield(L, -2, "set_free_cam");
                    lua_pushcfunction(L, camera_set_free_cam_speed); lua_setfield(L, -2, "set_free_cam_speed");
                    lua_pushcfunction(L, camera_set_free_cam_pos); lua_setfield(L, -2, "set_free_cam_pos");
                    lua_pushcfunction(L, camera_set_dof); lua_setfield(L, -2, "set_dof");
                    if (script(L).manifest.lua_api >= 9) {
                        lua_pushcfunction(L, camera_set_distance_scale); lua_setfield(L, -2, "set_distance_scale");
                        lua_pushcfunction(L, camera_set_offset); lua_setfield(L, -2, "set_offset");
                        lua_pushcfunction(L, camera_set_turn_speed); lua_setfield(L, -2, "set_turn_speed");
                        lua_pushcfunction(L, camera_set_rig); lua_setfield(L, -2, "set_rig");
                        lua_pushcfunction(L, camera_reset_rig); lua_setfield(L, -2, "reset_rig");
                    }
                }
                lua_setfield(L, -2, "camera");
                lua_newtable(L);
                lua_pushcfunction(L, appearance_parts); lua_setfield(L, -2, "parts");
                lua_pushcfunction(L, appearance_customization); lua_setfield(L, -2, "customization");
                if (script(L).manifest.lua_api >= 5) {
                    lua_pushcfunction(L, appearance_export_preset); lua_setfield(L, -2, "export_preset");
                }
                if (script(L).manifest.lua_api >= 6) {
                    lua_pushcfunction(L, appearance_equipped_dyes); lua_setfield(L, -2, "equipped_dyes");
                    lua_pushcfunction(L, appearance_visual_items); lua_setfield(L, -2, "visual_items");
                }
                if (script(L).manifest.lua_api >= 7) {
                    lua_pushcfunction(L, appearance_character_scale); lua_setfield(L, -2, "character_scale");
                    lua_pushcfunction(L, appearance_dye_palettes); lua_setfield(L, -2, "dye_palettes");
                }
                if (script(L).changes_allowed && !script(L).console) {
                    lua_pushcfunction(L, appearance_set_part_visibility); lua_setfield(L, -2, "set_part_visibility");
                    lua_pushcfunction(L, appearance_clear_part_overrides); lua_setfield(L, -2, "clear_part_overrides");
                    if (script(L).manifest.lua_api >= 5) {
                        lua_pushcfunction(L, appearance_apply_preset); lua_setfield(L, -2, "apply_preset");
                    }
                    if (script(L).manifest.lua_api >= 7) {
                        lua_pushcfunction(L, appearance_set_character_scale); lua_setfield(L, -2, "set_character_scale");
                        lua_pushcfunction(L, appearance_set_decoration); lua_setfield(L, -2, "set_decoration");
                        lua_pushcfunction(L, appearance_rebuild); lua_setfield(L, -2, "rebuild");
                    }
                }
                lua_setfield(L, -2, "appearance");
                if (script(L).manifest.lua_api >= 5) {
                    lua_newtable(L);
                    lua_pushcfunction(L, input_block_flags); lua_setfield(L, -2, "block_flags");
                    if (script(L).manifest.lua_api >= 9) {
                        lua_pushcfunction(L, input_gamepad_camera); lua_setfield(L, -2, "gamepad_camera");
                    }
                    if (script(L).changes_allowed && !script(L).console) {
                        lua_pushcfunction(L, input_set_capture); lua_setfield(L, -2, "set_capture");
                        if (script(L).manifest.lua_api >= 9) {
                            lua_pushcfunction(L, input_set_gamepad_camera); lua_setfield(L, -2, "set_gamepad_camera");
                            lua_pushcfunction(L, input_reset_gamepad_camera); lua_setfield(L, -2, "reset_gamepad_camera");
                        }
                    }
                    lua_setfield(L, -2, "input");
                }
                lua_newtable(L);
                lua_pushcfunction(L, ui_observed_panels); lua_setfield(L, -2, "observed_panels");
                if (script(L).manifest.lua_api >= 8) {
                    lua_pushcfunction(L, ui_state); lua_setfield(L, -2, "state");
                }
                if (script(L).manifest.lua_api >= 9) {
                    lua_pushcfunction(L, ui_letterbox); lua_setfield(L, -2, "letterbox");
                    lua_pushcfunction(L, ui_hud_elements); lua_setfield(L, -2, "hud_elements");
                    lua_pushcfunction(L, ui_hud_element); lua_setfield(L, -2, "hud_element");
                }
                if (script(L).changes_allowed && !script(L).console) {
                    lua_pushcfunction(L, ui_open_panel); lua_setfield(L, -2, "open_panel");
                    if (script(L).manifest.lua_api >= 7) {
                        lua_pushcfunction(L, ui_close_panel); lua_setfield(L, -2, "close_panel");
                    }
                    if (script(L).manifest.lua_api >= 9) {
                        lua_pushcfunction(L, ui_set_letterbox); lua_setfield(L, -2, "set_letterbox");
                        lua_pushcfunction(L, ui_set_hud_element); lua_setfield(L, -2, "set_hud_element");
                        lua_pushcfunction(L, ui_add_class); lua_setfield(L, -2, "add_class");
                        lua_pushcfunction(L, ui_remove_class); lua_setfield(L, -2, "remove_class");
                        lua_pushcfunction(L, ui_set_float_property); lua_setfield(L, -2, "set_float_property");
                        lua_pushcfunction(L, ui_clear_hud_overrides); lua_setfield(L, -2, "clear_hud_overrides");
                    }
                }
                lua_setfield(L, -2, "ui");
                if (script(L).manifest.lua_api >= 9) {
                    lua_newtable(L);
                    lua_pushcfunction(L, blood_settings); lua_setfield(L, -2, "settings");
                    lua_pushcfunction(L, blood_status); lua_setfield(L, -2, "status");
                    lua_pushcfunction(L, blood_decal_lifetime_scale); lua_setfield(L, -2, "decal_lifetime_scale");
                    lua_pushcfunction(L, blood_splatter_scale); lua_setfield(L, -2, "splatter_scale");
                    lua_pushcfunction(L, blood_get_droplet_count_scale); lua_setfield(L, -2, "get_droplet_count_scale");
                    lua_pushcfunction(L, blood_get_spray_velocity_scale); lua_setfield(L, -2, "get_spray_velocity_scale");
                    lua_pushcfunction(L, blood_get_gravity_scale); lua_setfield(L, -2, "get_gravity_scale");
                    lua_pushcfunction(L, blood_get_sim_speed_scale); lua_setfield(L, -2, "get_sim_speed_scale");
                    lua_pushcfunction(L, blood_get_opacity_scale); lua_setfield(L, -2, "get_opacity_scale");
                    lua_pushcfunction(L, blood_get_decal_all_surfaces); lua_setfield(L, -2, "get_decal_all_surfaces");
                    lua_pushcfunction(L, blood_get_wetness_duration_scale); lua_setfield(L, -2, "get_wetness_duration_scale");
                    lua_pushcfunction(L, blood_get_crisp_blood_decals); lua_setfield(L, -2, "get_crisp_blood_decals");
                    lua_pushcfunction(L, blood_get_tint_r); lua_setfield(L, -2, "get_blood_tint_r");
                    lua_pushcfunction(L, blood_get_tint_g); lua_setfield(L, -2, "get_blood_tint_g");
                    lua_pushcfunction(L, blood_get_tint_b); lua_setfield(L, -2, "get_blood_tint_b");
                    lua_pushcfunction(L, blood_get_body_wet_gloss); lua_setfield(L, -2, "get_body_wet_gloss");
                    lua_pushcfunction(L, blood_get_body_stain_opacity); lua_setfield(L, -2, "get_body_stain_opacity");
                    lua_pushcfunction(L, blood_get_body_slope_sharpness); lua_setfield(L, -2, "get_body_slope_sharpness");
                    lua_pushcfunction(L, blood_get_body_blood_scale); lua_setfield(L, -2, "get_body_blood_scale");
                    lua_pushcfunction(L, blood_get_unlimited_blood_pools); lua_setfield(L, -2, "get_unlimited_blood_pools");
                    lua_pushcfunction(L, blood_get_multi_hit_blood_count); lua_setfield(L, -2, "get_multi_hit_blood_count");
                    lua_pushcfunction(L, blood_get_weapon_blood_lifetime_scale); lua_setfield(L, -2, "get_weapon_blood_lifetime_scale");
                    lua_pushcfunction(L, blood_get_weapon_blood_opacity_scale); lua_setfield(L, -2, "get_weapon_blood_opacity_scale");
                    lua_pushcfunction(L, blood_get_player_attacker_spatter); lua_setfield(L, -2, "get_player_attacker_spatter");
                    lua_pushcfunction(L, blood_get_player_spatter_intensity); lua_setfield(L, -2, "get_player_spatter_intensity");
                    lua_pushcfunction(L, blood_get_player_blood_duration_sec); lua_setfield(L, -2, "get_player_blood_duration_sec");
                    lua_pushcfunction(L, blood_get_spawn_hit_blood_pools); lua_setfield(L, -2, "get_spawn_hit_blood_pools");
                    lua_pushcfunction(L, blood_get_corpse_bleed_pools); lua_setfield(L, -2, "get_corpse_bleed_pools");
                    lua_pushcfunction(L, blood_get_arterial_spray_bursts); lua_setfield(L, -2, "get_arterial_spray_bursts");
                    lua_pushcfunction(L, blood_get_bloody_footprints); lua_setfield(L, -2, "get_bloody_footprints");
                    lua_pushcfunction(L, blood_get_max_spawned_blood_pools); lua_setfield(L, -2, "get_max_spawned_blood_pools");
                    lua_pushcfunction(L, blood_get_spawned_blood_scale); lua_setfield(L, -2, "get_spawned_blood_scale");
                    if (script(L).changes_allowed && !script(L).console) {
                        lua_pushcfunction(L, blood_set_decal_lifetime_scale); lua_setfield(L, -2, "set_decal_lifetime_scale");
                        lua_pushcfunction(L, blood_set_decal_fade_scale); lua_setfield(L, -2, "set_decal_fade_scale");
                        lua_pushcfunction(L, blood_set_splatter_scale); lua_setfield(L, -2, "set_splatter_scale");
                        lua_pushcfunction(L, blood_set_splatter_lifetime_scale); lua_setfield(L, -2, "set_splatter_lifetime_scale");
                        lua_pushcfunction(L, blood_set_pool_scale); lua_setfield(L, -2, "set_pool_scale");
                        lua_pushcfunction(L, blood_set_pool_lifetime_scale); lua_setfield(L, -2, "set_pool_lifetime_scale");
                        lua_pushcfunction(L, blood_set_max_body_decals); lua_setfield(L, -2, "set_max_body_decals");
                        lua_pushcfunction(L, blood_set_droplet_count_scale); lua_setfield(L, -2, "set_droplet_count_scale");
                        lua_pushcfunction(L, blood_set_spray_velocity_scale); lua_setfield(L, -2, "set_spray_velocity_scale");
                        lua_pushcfunction(L, blood_set_gravity_scale); lua_setfield(L, -2, "set_gravity_scale");
                        lua_pushcfunction(L, blood_set_sim_speed_scale); lua_setfield(L, -2, "set_sim_speed_scale");
                        lua_pushcfunction(L, blood_set_opacity_scale); lua_setfield(L, -2, "set_opacity_scale");
                        lua_pushcfunction(L, blood_set_decal_all_surfaces); lua_setfield(L, -2, "set_decal_all_surfaces");
                        lua_pushcfunction(L, blood_set_wetness_duration_scale); lua_setfield(L, -2, "set_wetness_duration_scale");
                        lua_pushcfunction(L, blood_set_crisp_blood_decals); lua_setfield(L, -2, "set_crisp_blood_decals");
                        lua_pushcfunction(L, blood_set_tint_r); lua_setfield(L, -2, "set_blood_tint_r");
                        lua_pushcfunction(L, blood_set_tint_g); lua_setfield(L, -2, "set_blood_tint_g");
                        lua_pushcfunction(L, blood_set_tint_b); lua_setfield(L, -2, "set_blood_tint_b");
                        lua_pushcfunction(L, blood_set_body_wet_gloss); lua_setfield(L, -2, "set_body_wet_gloss");
                        lua_pushcfunction(L, blood_set_body_stain_opacity); lua_setfield(L, -2, "set_body_stain_opacity");
                        lua_pushcfunction(L, blood_set_body_slope_sharpness); lua_setfield(L, -2, "set_body_slope_sharpness");
                        lua_pushcfunction(L, blood_set_body_blood_scale); lua_setfield(L, -2, "set_body_blood_scale");
                        lua_pushcfunction(L, blood_set_unlimited_blood_pools); lua_setfield(L, -2, "set_unlimited_blood_pools");
                        lua_pushcfunction(L, blood_set_multi_hit_blood_count); lua_setfield(L, -2, "set_multi_hit_blood_count");
                        lua_pushcfunction(L, blood_set_weapon_blood_lifetime_scale); lua_setfield(L, -2, "set_weapon_blood_lifetime_scale");
                        lua_pushcfunction(L, blood_set_weapon_blood_opacity_scale); lua_setfield(L, -2, "set_weapon_blood_opacity_scale");
                        lua_pushcfunction(L, blood_set_player_attacker_spatter); lua_setfield(L, -2, "set_player_attacker_spatter");
                        lua_pushcfunction(L, blood_set_player_spatter_intensity); lua_setfield(L, -2, "set_player_spatter_intensity");
                        lua_pushcfunction(L, blood_set_player_blood_duration_sec); lua_setfield(L, -2, "set_player_blood_duration_sec");
                        lua_pushcfunction(L, blood_set_spawn_hit_blood_pools); lua_setfield(L, -2, "set_spawn_hit_blood_pools");
                        lua_pushcfunction(L, blood_set_corpse_bleed_pools); lua_setfield(L, -2, "set_corpse_bleed_pools");
                        lua_pushcfunction(L, blood_set_arterial_spray_bursts); lua_setfield(L, -2, "set_arterial_spray_bursts");
                        lua_pushcfunction(L, blood_set_bloody_footprints); lua_setfield(L, -2, "set_bloody_footprints");
                        lua_pushcfunction(L, blood_set_max_spawned_blood_pools); lua_setfield(L, -2, "set_max_spawned_blood_pools");
                        lua_pushcfunction(L, blood_set_spawned_blood_scale); lua_setfield(L, -2, "set_spawned_blood_scale");
                        lua_pushcfunction(L, blood_clear_spawned_blood); lua_setfield(L, -2, "clear_spawned_blood");
                        lua_pushcfunction(L, blood_clean_player_blood); lua_setfield(L, -2, "clean_player_blood");
                        lua_pushcfunction(L, blood_set_settings); lua_setfield(L, -2, "set_settings");
                        lua_pushcfunction(L, blood_set_settings); lua_setfield(L, -2, "configure");
                        lua_pushcfunction(L, blood_reset); lua_setfield(L, -2, "reset");
                    }
                    lua_setfield(L, -2, "blood");

                    lua_newtable(L);
                    lua_pushcfunction(L, physics_destruction); lua_setfield(L, -2, "destruction");
                    lua_pushcfunction(L, physics_npc_collision); lua_setfield(L, -2, "npc_collision");
                    lua_pushcfunction(L, physics_ragdoll_state); lua_setfield(L, -2, "ragdoll_state");
                    lua_pushcfunction(L, physics_ragdoll_tuning); lua_setfield(L, -2, "ragdoll_tuning");
                    lua_pushcfunction(L, physics_get_ragdoll_never_freeze); lua_setfield(L, -2, "get_ragdoll_never_freeze");
                    lua_pushcfunction(L, physics_get_ragdoll_unclamp_speed); lua_setfield(L, -2, "get_ragdoll_unclamp_speed");
                    lua_pushcfunction(L, physics_get_ragdoll_death_launch_scale); lua_setfield(L, -2, "get_ragdoll_death_launch_scale");
                    lua_pushcfunction(L, physics_get_ragdoll_gravity_factor); lua_setfield(L, -2, "get_ragdoll_gravity_factor");
                    lua_pushcfunction(L, physics_get_ragdoll_linear_damping); lua_setfield(L, -2, "get_ragdoll_linear_damping");
                    lua_pushcfunction(L, physics_get_ragdoll_angular_damping); lua_setfield(L, -2, "get_ragdoll_angular_damping");
                    lua_pushcfunction(L, physics_get_destruction_fragility); lua_setfield(L, -2, "get_destruction_fragility");
                    lua_pushcfunction(L, physics_get_destruction_easy_shatter); lua_setfield(L, -2, "get_destruction_easy_shatter");
                    lua_pushcfunction(L, physics_get_destruction_contact_break_scale); lua_setfield(L, -2, "get_destruction_contact_break_scale");
                    lua_pushcfunction(L, physics_get_destruction_debris_scatter_scale); lua_setfield(L, -2, "get_destruction_debris_scatter_scale");
                    lua_pushcfunction(L, physics_get_destruction_debris_gravity_factor); lua_setfield(L, -2, "get_destruction_debris_gravity_factor");
                    lua_pushcfunction(L, physics_get_destruction_debris_linear_damping); lua_setfield(L, -2, "get_destruction_debris_linear_damping");
                    lua_pushcfunction(L, physics_get_destruction_debris_angular_damping); lua_setfield(L, -2, "get_destruction_debris_angular_damping");
                    lua_pushcfunction(L, physics_get_destruction_debris_mass); lua_setfield(L, -2, "get_destruction_debris_mass");
                    lua_pushcfunction(L, physics_get_destruction_damage_scale); lua_setfield(L, -2, "get_destruction_damage_scale");
                    lua_pushcfunction(L, physics_get_destruction_one_hit_destroy); lua_setfield(L, -2, "get_destruction_one_hit_destroy");
                    lua_pushcfunction(L, physics_get_destruction_chain_reaction_scale); lua_setfield(L, -2, "get_destruction_chain_reaction_scale");
                    lua_pushcfunction(L, physics_get_destruction_debris_no_cull); lua_setfield(L, -2, "get_destruction_debris_no_cull");
                    lua_pushcfunction(L, physics_get_destruction_debris_restitution); lua_setfield(L, -2, "get_destruction_debris_restitution");
                    lua_pushcfunction(L, physics_get_destruction_debris_friction); lua_setfield(L, -2, "get_destruction_debris_friction");
                    lua_pushcfunction(L, physics_get_destruction_debris_max_linear_speed); lua_setfield(L, -2, "get_destruction_debris_max_linear_speed");
                    lua_pushcfunction(L, physics_get_destruction_debris_max_angular_speed); lua_setfield(L, -2, "get_destruction_debris_max_angular_speed");
                    lua_pushcfunction(L, physics_get_destruction_debris_density); lua_setfield(L, -2, "get_destruction_debris_density");
                    lua_pushcfunction(L, physics_get_destruction_unlock_disabled); lua_setfield(L, -2, "get_destruction_unlock_disabled");
                    lua_pushcfunction(L, physics_get_air_density); lua_setfield(L, -2, "get_air_density");
                    lua_pushcfunction(L, physics_get_world_gravity_scale); lua_setfield(L, -2, "get_world_gravity_scale");
                    if (script(L).changes_allowed && !script(L).console) {
                        lua_pushcfunction(L, physics_set_destruction); lua_setfield(L, -2, "set_destruction");
                        lua_pushcfunction(L, physics_reset_destruction); lua_setfield(L, -2, "reset_destruction");
                        lua_pushcfunction(L, physics_set_npc_collision); lua_setfield(L, -2, "set_npc_collision");
                        lua_pushcfunction(L, physics_trigger_ragdoll); lua_setfield(L, -2, "trigger_ragdoll");
                        lua_pushcfunction(L, physics_trigger_fall); lua_setfield(L, -2, "trigger_fall");
                        lua_pushcfunction(L, physics_set_ragdoll_tuning); lua_setfield(L, -2, "set_ragdoll_tuning");
                        lua_pushcfunction(L, physics_reset_ragdoll_tuning); lua_setfield(L, -2, "reset_ragdoll_tuning");
                        lua_pushcfunction(L, physics_set_ragdoll_never_freeze); lua_setfield(L, -2, "set_ragdoll_never_freeze");
                        lua_pushcfunction(L, physics_set_ragdoll_unclamp_speed); lua_setfield(L, -2, "set_ragdoll_unclamp_speed");
                        lua_pushcfunction(L, physics_set_ragdoll_death_launch_scale); lua_setfield(L, -2, "set_ragdoll_death_launch_scale");
                        lua_pushcfunction(L, physics_set_ragdoll_gravity_factor); lua_setfield(L, -2, "set_ragdoll_gravity_factor");
                        lua_pushcfunction(L, physics_set_ragdoll_linear_damping); lua_setfield(L, -2, "set_ragdoll_linear_damping");
                        lua_pushcfunction(L, physics_set_ragdoll_angular_damping); lua_setfield(L, -2, "set_ragdoll_angular_damping");
                        lua_pushcfunction(L, physics_apply_ragdoll_impulse); lua_setfield(L, -2, "apply_ragdoll_impulse");
                        lua_pushcfunction(L, physics_blast_ragdolls); lua_setfield(L, -2, "blast_ragdolls");
                        lua_pushcfunction(L, physics_set_destruction_fragility); lua_setfield(L, -2, "set_destruction_fragility");
                        lua_pushcfunction(L, physics_set_destruction_easy_shatter); lua_setfield(L, -2, "set_destruction_easy_shatter");
                        lua_pushcfunction(L, physics_set_destruction_contact_break_scale); lua_setfield(L, -2, "set_destruction_contact_break_scale");
                        lua_pushcfunction(L, physics_set_destruction_debris_scatter_scale); lua_setfield(L, -2, "set_destruction_debris_scatter_scale");
                        lua_pushcfunction(L, physics_set_destruction_debris_gravity_factor); lua_setfield(L, -2, "set_destruction_debris_gravity_factor");
                        lua_pushcfunction(L, physics_set_destruction_debris_linear_damping); lua_setfield(L, -2, "set_destruction_debris_linear_damping");
                        lua_pushcfunction(L, physics_set_destruction_debris_angular_damping); lua_setfield(L, -2, "set_destruction_debris_angular_damping");
                        lua_pushcfunction(L, physics_set_destruction_debris_mass); lua_setfield(L, -2, "set_destruction_debris_mass");
                        lua_pushcfunction(L, physics_set_destruction_damage_scale); lua_setfield(L, -2, "set_destruction_damage_scale");
                        lua_pushcfunction(L, physics_set_destruction_one_hit_destroy); lua_setfield(L, -2, "set_destruction_one_hit_destroy");
                        lua_pushcfunction(L, physics_set_destruction_chain_reaction_scale); lua_setfield(L, -2, "set_destruction_chain_reaction_scale");
                        lua_pushcfunction(L, physics_set_destruction_debris_no_cull); lua_setfield(L, -2, "set_destruction_debris_no_cull");
                        lua_pushcfunction(L, physics_set_destruction_debris_restitution); lua_setfield(L, -2, "set_destruction_debris_restitution");
                        lua_pushcfunction(L, physics_set_destruction_debris_friction); lua_setfield(L, -2, "set_destruction_debris_friction");
                        lua_pushcfunction(L, physics_set_destruction_debris_max_linear_speed); lua_setfield(L, -2, "set_destruction_debris_max_linear_speed");
                        lua_pushcfunction(L, physics_set_destruction_debris_max_angular_speed); lua_setfield(L, -2, "set_destruction_debris_max_angular_speed");
                        lua_pushcfunction(L, physics_set_destruction_debris_density); lua_setfield(L, -2, "set_destruction_debris_density");
                        lua_pushcfunction(L, physics_set_destruction_unlock_disabled); lua_setfield(L, -2, "set_destruction_unlock_disabled");
                        lua_pushcfunction(L, physics_set_air_density); lua_setfield(L, -2, "set_air_density");
                        lua_pushcfunction(L, physics_wake_area); lua_setfield(L, -2, "wake_area");
                        lua_pushcfunction(L, physics_break_radius); lua_setfield(L, -2, "break_radius");
                        lua_pushcfunction(L, physics_blast_bodies); lua_setfield(L, -2, "blast_bodies");
                        lua_pushcfunction(L, physics_vortex_step); lua_setfield(L, -2, "vortex_step");
                        lua_pushcfunction(L, physics_antigrav_pulse); lua_setfield(L, -2, "antigrav_pulse");
                        lua_pushcfunction(L, physics_apply_bone_impulse); lua_setfield(L, -2, "apply_bone_impulse");
                        lua_pushcfunction(L, physics_set_world_gravity_scale); lua_setfield(L, -2, "set_world_gravity_scale");
                        lua_pushcfunction(L, physics_reset); lua_setfield(L, -2, "reset");
                    }
                    lua_setfield(L, -2, "physics");
                    lua_newtable(L);
                    lua_pushcfunction(L, photo_availability); lua_setfield(L, -2, "availability");
                    lua_pushcfunction(L, photo_status); lua_setfield(L, -2, "status");
                    lua_pushcfunction(L, photo_bones); lua_setfield(L, -2, "bones");
                    if (script(L).changes_allowed && !script(L).console) {
                        lua_pushcfunction(L, photo_play_pose); lua_setfield(L, -2, "play_pose");
                        lua_pushcfunction(L, photo_stop_pose); lua_setfield(L, -2, "stop_pose");
                        lua_pushcfunction(L, photo_set_pose_control); lua_setfield(L, -2, "set_pose_control");
                        lua_pushcfunction(L, photo_set_expression); lua_setfield(L, -2, "set_expression");
                        lua_pushcfunction(L, photo_set_look_at); lua_setfield(L, -2, "set_look_at");
                        lua_pushcfunction(L, photo_set_character_transform); lua_setfield(L, -2, "set_character_transform");
                        lua_pushcfunction(L, photo_set_idle_props); lua_setfield(L, -2, "set_idle_props");
                        lua_pushcfunction(L, photo_set_bone_gizmo); lua_setfield(L, -2, "set_bone_gizmo");
                        lua_pushcfunction(L, photo_clear_bones); lua_setfield(L, -2, "clear_bones");
                        lua_pushcfunction(L, photo_set_ik_target); lua_setfield(L, -2, "set_ik_target");
                        lua_pushcfunction(L, photo_clear_ik); lua_setfield(L, -2, "clear_ik");
                        lua_pushcfunction(L, photo_set_cloth); lua_setfield(L, -2, "set_cloth");
                        lua_pushcfunction(L, photo_reset_cloth); lua_setfield(L, -2, "reset_cloth");
                        lua_pushcfunction(L, photo_set_world_speed); lua_setfield(L, -2, "set_world_speed");
                        lua_pushcfunction(L, photo_set_light); lua_setfield(L, -2, "set_light");
                        lua_pushcfunction(L, photo_set_lantern_suppressed); lua_setfield(L, -2, "set_lantern_suppressed");
                        lua_pushcfunction(L, photo_reset); lua_setfield(L, -2, "reset");
                    }
                    lua_setfield(L, -2, "photo");
                }
                lua_newtable(L);
                lua_pushcfunction(L, hooks_list); lua_setfield(L, -2, "list");
                if (script(L).changes_allowed && !script(L).console) {
                    lua_pushcfunction(L, hooks_add); lua_setfield(L, -2, "add");
                }
                lua_setfield(L, -2, "hooks");
                lua_newtable(L);
                lua_pushcfunction(L, tweaks_list); lua_setfield(L, -2, "list");
                lua_pushcfunction(L, tweaks_gameplay_list); lua_setfield(L, -2, "gameplay_list");
                if (script(L).manifest.lua_api >= 6) {
                    lua_pushcfunction(L, tweaks_store_list); lua_setfield(L, -2, "store_list");
                    lua_pushcfunction(L, tweaks_buff_list); lua_setfield(L, -2, "buff_list");
                    lua_pushcfunction(L, tweaks_craft_tool_list); lua_setfield(L, -2, "craft_tool_list");
                }
                if (script(L).manifest.lua_api >= 7) {
                    lua_pushcfunction(L, tweaks_recipe_list); lua_setfield(L, -2, "recipe_list");
                }
                if (script(L).changes_allowed && !script(L).console) {
                    lua_pushcfunction(L, tweaks_set_item); lua_setfield(L, -2, "set_item");
                    lua_pushcfunction(L, tweaks_revert_item); lua_setfield(L, -2, "revert_item");
                    lua_pushcfunction(L, tweaks_set_gameplay); lua_setfield(L, -2, "set_gameplay");
                    lua_pushcfunction(L, tweaks_revert_gameplay); lua_setfield(L, -2, "revert_gameplay");
                    lua_pushcfunction(L, tweaks_revert_all); lua_setfield(L, -2, "revert_all");
                    if (script(L).manifest.lua_api >= 6) {
                        lua_pushcfunction(L, tweaks_set_store); lua_setfield(L, -2, "set_store");
                        lua_pushcfunction(L, tweaks_revert_store); lua_setfield(L, -2, "revert_store");
                        lua_pushcfunction(L, tweaks_set_buff); lua_setfield(L, -2, "set_buff");
                        lua_pushcfunction(L, tweaks_revert_buff); lua_setfield(L, -2, "revert_buff");
                        lua_pushcfunction(L, tweaks_set_craft_tool); lua_setfield(L, -2, "set_craft_tool");
                        lua_pushcfunction(L, tweaks_revert_craft_tool); lua_setfield(L, -2, "revert_craft_tool");
                    }
                    if (script(L).manifest.lua_api >= 7) {
                        lua_pushcfunction(L, tweaks_set_recipe); lua_setfield(L, -2, "set_recipe");
                        lua_pushcfunction(L, tweaks_revert_recipe); lua_setfield(L, -2, "revert_recipe");
                    }
                }
                lua_setfield(L, -2, "tweaks");
                if (script(L).manifest.lua_api >= 7) {
                    lua_newtable(L);
                    lua_pushcfunction(L, fishing_catch_multiplier); lua_setfield(L, -2, "catch_multiplier");
                    lua_pushcfunction(L, fishing_bug_catch_multiplier); lua_setfield(L, -2, "bug_catch_multiplier");
                    lua_pushcfunction(L, fishing_trap_chance_scale); lua_setfield(L, -2, "trap_chance_scale");
                    if (script(L).changes_allowed && !script(L).console) {
                        lua_pushcfunction(L, fishing_set_catch_multiplier); lua_setfield(L, -2, "set_catch_multiplier");
                        lua_pushcfunction(L, fishing_set_bug_catch_multiplier); lua_setfield(L, -2, "set_bug_catch_multiplier");
                        lua_pushcfunction(L, fishing_set_trap_chance_scale); lua_setfield(L, -2, "set_trap_chance_scale");
                    }
                    lua_setfield(L, -2, "fishing");

                    lua_newtable(L);
                    lua_pushcfunction(L, pets_observed); lua_setfield(L, -2, "observed");
                    lua_pushcfunction(L, pets_loose_loot_blocked); lua_setfield(L, -2, "loose_loot_blocked");
                    lua_pushcfunction(L, pets_body_loot_blocked); lua_setfield(L, -2, "body_loot_blocked");
                    if (script(L).changes_allowed && !script(L).console) {
                        lua_pushcfunction(L, pets_set_loose_loot_blocked); lua_setfield(L, -2, "set_loose_loot_blocked");
                        lua_pushcfunction(L, pets_set_body_loot_blocked); lua_setfield(L, -2, "set_body_loot_blocked");
                        lua_pushcfunction(L, pets_summon); lua_setfield(L, -2, "summon");
                        lua_pushcfunction(L, pets_dismiss); lua_setfield(L, -2, "dismiss");
                    }
                    lua_setfield(L, -2, "pets");

                    lua_newtable(L);
                    if (script(L).changes_allowed && !script(L).console) {
                        lua_pushcfunction(L, interaction_auto_pickup); lua_setfield(L, -2, "auto_pickup");
                    }
                    lua_setfield(L, -2, "interaction");

                    lua_newtable(L);
                    lua_pushcfunction(L, mounts_dragon_anywhere); lua_setfield(L, -2, "dragon_anywhere");
                    lua_pushcfunction(L, mounts_display_stamina_lock); lua_setfield(L, -2, "display_stamina_lock");
                    if (script(L).changes_allowed && !script(L).console) {
                        lua_pushcfunction(L, mounts_set_dragon_anywhere); lua_setfield(L, -2, "set_dragon_anywhere");
                        lua_pushcfunction(L, mounts_set_display_stamina_lock); lua_setfield(L, -2, "set_display_stamina_lock");
                    }
                    lua_setfield(L, -2, "mounts");

                    lua_newtable(L);
                    lua_pushcfunction(L, minigames_ban_bypass); lua_setfield(L, -2, "ban_bypass");
                    lua_pushcfunction(L, minigames_ban_duration_days); lua_setfield(L, -2, "ban_duration_days");
                    lua_pushcfunction(L, minigames_boss_rush_limit_scale); lua_setfield(L, -2, "boss_rush_limit_scale");
                    if (script(L).changes_allowed && !script(L).console) {
                        lua_pushcfunction(L, minigames_set_ban_bypass); lua_setfield(L, -2, "set_ban_bypass");
                        lua_pushcfunction(L, minigames_set_ban_duration_days); lua_setfield(L, -2, "set_ban_duration_days");
                        lua_pushcfunction(L, minigames_set_boss_rush_limit_scale); lua_setfield(L, -2, "set_boss_rush_limit_scale");
                    }
                    lua_setfield(L, -2, "minigames");

                    lua_newtable(L);
                    lua_pushcfunction(L, vfx_available); lua_setfield(L, -2, "available");
                    lua_pushcfunction(L, vfx_catalog); lua_setfield(L, -2, "catalog");
                    lua_pushcfunction(L, vfx_sockets); lua_setfield(L, -2, "sockets");
                    lua_pushcfunction(L, vfx_socket_transform); lua_setfield(L, -2, "socket_transform");
                    lua_pushcfunction(L, vfx_active); lua_setfield(L, -2, "active");
                    if (script(L).changes_allowed && !script(L).console) {
                        lua_pushcfunction(L, vfx_spawn); lua_setfield(L, -2, "spawn");
                        lua_pushcfunction(L, vfx_stop_all); lua_setfield(L, -2, "stop_all");
                    }
                    lua_setfield(L, -2, "vfx");
                }
                if (script(L).manifest.lua_api >= 8) {
                    lua_newtable(L);
                    if (script(L).manifest.lua_api >= 10 && !script(L).console) {
                        lua_pushcfunction(L, combat_action); lua_setfield(L, -2, "action");
                        if (script(L).changes_allowed) {
                            lua_pushcfunction(L, combat_damage_actor); lua_setfield(L, -2, "damage_actor");
                            lua_pushcfunction(L, combat_damage_result); lua_setfield(L, -2, "damage_result");
                        }
                    }
                    lua_pushcfunction(L, combat_damage_dealt_scale); lua_setfield(L, -2, "damage_dealt_scale");
                    lua_pushcfunction(L, combat_damage_taken_scale); lua_setfield(L, -2, "damage_taken_scale");
                    lua_pushcfunction(L, combat_attack_speed_scale); lua_setfield(L, -2, "attack_speed_scale");
                    lua_pushcfunction(L, combat_move_speed_scale); lua_setfield(L, -2, "move_speed_scale");
                    lua_pushcfunction(L, combat_action_speed_scale); lua_setfield(L, -2, "action_speed_scale");
                    lua_pushcfunction(L, combat_knockback_scale); lua_setfield(L, -2, "knockback_scale");
                    lua_pushcfunction(L, combat_life_steal); lua_setfield(L, -2, "life_steal");
                    lua_pushcfunction(L, combat_groggy_scale); lua_setfield(L, -2, "groggy_scale");
                    lua_pushcfunction(L, combat_stat_bonuses); lua_setfield(L, -2, "stat_bonuses");
                    if (script(L).changes_allowed && !script(L).console) {
                        lua_pushcfunction(L, combat_set_damage_dealt_scale); lua_setfield(L, -2, "set_damage_dealt_scale");
                        lua_pushcfunction(L, combat_set_damage_taken_scale); lua_setfield(L, -2, "set_damage_taken_scale");
                        lua_pushcfunction(L, combat_set_attack_speed_scale); lua_setfield(L, -2, "set_attack_speed_scale");
                        lua_pushcfunction(L, combat_set_move_speed_scale); lua_setfield(L, -2, "set_move_speed_scale");
                        lua_pushcfunction(L, combat_set_action_speed_scale); lua_setfield(L, -2, "set_action_speed_scale");
                        lua_pushcfunction(L, combat_hitstop); lua_setfield(L, -2, "hitstop");
                        lua_pushcfunction(L, combat_set_knockback_scale); lua_setfield(L, -2, "set_knockback_scale");
                        lua_pushcfunction(L, combat_set_life_steal); lua_setfield(L, -2, "set_life_steal");
                        lua_pushcfunction(L, combat_set_groggy_scale); lua_setfield(L, -2, "set_groggy_scale");
                        lua_pushcfunction(L, combat_set_stat_bonus); lua_setfield(L, -2, "set_stat_bonus");
                        lua_pushcfunction(L, combat_clear_stat_bonuses); lua_setfield(L, -2, "clear_stat_bonuses");
                    }
                    lua_setfield(L, -2, "combat");

                    lua_newtable(L);
                    lua_pushcfunction(L, audio_available); lua_setfield(L, -2, "available");
                    lua_pushcfunction(L, audio_event_id); lua_setfield(L, -2, "event_id");
                    lua_pushcfunction(L, audio_observed_objects); lua_setfield(L, -2, "observed_objects");
                    lua_pushcfunction(L, audio_catalog); lua_setfield(L, -2, "catalog");
                    lua_pushcfunction(L, audio_observed_events); lua_setfield(L, -2, "observed_events");
                    if (script(L).changes_allowed && !script(L).console) {
                        lua_pushcfunction(L, audio_post); lua_setfield(L, -2, "post");
                        if (script(L).manifest.lua_api >= 10) {
                            lua_pushcfunction(L, audio_post_banked); lua_setfield(L, -2, "post_banked");
                        }
                        lua_pushcfunction(L, audio_stop); lua_setfield(L, -2, "stop");
                        lua_pushcfunction(L, audio_set_rtpc); lua_setfield(L, -2, "set_rtpc");
                        lua_pushcfunction(L, audio_set_state); lua_setfield(L, -2, "set_state");
                        lua_pushcfunction(L, audio_set_switch); lua_setfield(L, -2, "set_switch");
                    }
                    lua_setfield(L, -2, "audio");

                    lua_newtable(L);
                    lua_pushcfunction(L, render_resolution_scale); lua_setfield(L, -2, "resolution_scale");
                    if (script(L).changes_allowed && !script(L).console) {
                        lua_pushcfunction(L, render_set_resolution_scale); lua_setfield(L, -2, "set_resolution_scale");
                    }
                    lua_setfield(L, -2, "render");
                }
            }
            if (script(L).changes_allowed && !script(L).console) {
                lua_newtable(L);
                lua_pushcfunction(L, request_equip); lua_setfield(L, -2, "equip");
                lua_pushcfunction(L, request_unequip); lua_setfield(L, -2, "unequip");
                lua_pushcfunction(L, request_use_item); lua_setfield(L, -2, "use_item");
                lua_setfield(L, -2, "request");
            }
        }
        lua_setfield(L, globals, "game");
    }
    lua_newtable(L);
    closure(L, "read_u8", read_memory, u8); closure(L, "read_u32", read_memory, u32);
    closure(L, "read_u64", read_memory, u64); closure(L, "read_f32", read_memory, f32);
    closure(L, "read_ptr", read_memory, ptr);
    if (script(L).native_allowed) {
        closure(L, "write_u8", write_memory, write_u8); closure(L, "write_u16", write_memory, write_u16);
        closure(L, "write_u32", write_memory, write_u32); closure(L, "write_u64", write_memory, write_u64);
        closure(L, "write_f32", write_memory, write_f32); closure(L, "write_ptr", write_memory, write_ptr);
        closure(L, "cas_u32", cas_memory, 4); closure(L, "cas_u64", cas_memory, 8);
    }
    lua_setfield(L, globals, "mem");
    lua_newtable(L);
    closure(L, "int", config, integer); closure(L, "float", config, floating);
    closure(L, "bool", config, boolean); closure(L, "string", config, string);
    if (script(L).manifest.lua_api >= 4) {
        lua_pushcfunction(L, config_set); lua_setfield(L, -2, "set");
        lua_pushcfunction(L, config_save); lua_setfield(L, -2, "save");
    }
    lua_setfield(L, globals, "config");
    lua_getfield(L, globals, "bsx");
    if (script(L).manifest.lua_api >= 3) setup_save_module(L, lua_gettop(L));
    if (script(L).manifest.lua_api >= 4) {
        lua_pushboolean(L, script(L).owner.limits.dev_mode ? 1 : 0); lua_setfield(L, -2, "dev_mode");
        setup_i18n_module(L, lua_gettop(L));
        if (!script(L).console) {
            setup_bus_module(L, lua_gettop(L));
            setup_ui_module(L, lua_gettop(L));
            setup_audio_module(L, lua_gettop(L));
            setup_tween_module(L, lua_gettop(L));
        }
    }
    if (script(L).manifest.lua_api >= 7 && !script(L).console) {
        setup_memory_module(L, lua_gettop(L));
        setup_system_module(L, lua_gettop(L));
    }
    lua_pushinteger(L, script(L).owner.api.api_version); lua_setfield(L, -2, "api_version");
    lua_pushinteger(L, script(L).manifest.lua_api); lua_setfield(L, -2, "lua_api");
    lua_getfield(L, globals, "mem"); lua_setfield(L, -2, "mem");
    lua_getfield(L, globals, "config"); lua_setfield(L, -2, "config"); lua_pop(L, 1);
}

namespace {
double apply_tween_ease(int kind, double t) noexcept {
    if (t <= 0.0) return 0.0;
    if (t >= 1.0) return 1.0;
    switch (kind) {
    case 1: return t * t; // in_quad
    case 2: return t * (2.0 - t); // out_quad
    case 3: return t < 0.5 ? 2.0 * t * t : -1.0 + (4.0 - 2.0 * t) * t; // in_out_quad
    case 4: return t * t * t; // in_cubic
    case 5: { const double u = t - 1.0; return u * u * u + 1.0; } // out_cubic
    case 6: {
        if (t < 0.5) return 4.0 * t * t * t;
        const double u = 2.0 * t - 2.0;
        return 0.5 * u * u * u + 1.0;
    } // in_out_cubic
    case 7: return t * t * (3.0 - 2.0 * t); // smoothstep
    default: return t; // linear
    }
}

int parse_tween_ease(std::string_view name) noexcept {
    if (name == "linear") return 0;
    if (name == "in_quad") return 1;
    if (name == "out_quad") return 2;
    if (name == "in_out_quad") return 3;
    if (name == "in_cubic") return 4;
    if (name == "out_cubic") return 5;
    if (name == "in_out_cubic") return 6;
    if (name == "smoothstep") return 7;
    return -1;
}

struct TweenCall {
    int ref = LUA_NOREF;
    bool has_value = false;
    bool is_table = false;
    double scalar = 0.0;
    double raw_t = 0.0;
    double eased_t = 0.0;
    const std::vector<std::string>* keys = nullptr;
    const std::vector<int64_t>* key_indices = nullptr;
    const std::vector<double>* vals = nullptr;
};

int tween_call_body(lua_State* L) {
    const auto* c = static_cast<const TweenCall*>(lua_touserdata(L, 1));
    lua_settop(L, 0);
    lua_rawgeti(L, LUA_REGISTRYINDEX, c->ref);
    if (!c->has_value) {
        lua_call(L, 0, 0);
        return 0;
    }
    if (!c->is_table) {
        lua_pushnumber(L, c->scalar);
    } else {
        const std::size_t n = c->vals ? c->vals->size() : 0;
        lua_createtable(L, 0, static_cast<int>(n));
        for (std::size_t i = 0; i < n; ++i) {
            if ((*c->key_indices)[i] >= 0) {
                lua_pushnumber(L, (*c->vals)[i]);
                lua_rawseti(L, -2, static_cast<int>((*c->key_indices)[i]));
            } else {
                const auto& k = (*c->keys)[i];
                lua_pushlstring(L, k.data(), k.size());
                lua_pushnumber(L, (*c->vals)[i]);
                lua_rawset(L, -3);
            }
        }
    }
    lua_pushnumber(L, c->eased_t);
    lua_pushnumber(L, c->raw_t);
    lua_call(L, 3, 0);
    return 0;
}

__declspec(noinline) uint64_t enqueue_tween_locked(Script& s, Runtime::TweenEntry entry, std::string& error) {
    auto& list = s.owner.tweens;
    std::size_t active_count = 0;
    for (const auto& t : list) if (t.active) ++active_count;
    if (active_count >= 64) {
        error = "tween limit reached (64)";
        return 0;
    }
    const uint64_t id = s.next_handle_id++;
    entry.script = &s;
    entry.generation = s.generation;
    entry.id = id;
    entry.active = true;
    list.push_back(std::move(entry));
    return id;
}

int lua_tween_to(lua_State* L) {
    auto& s = script(L);
    if (s.stopping || s.console) return failure(L, "tween is disabled here");

    const int t1 = lua_type(L, 1);
    const int t2 = lua_type(L, 2);
    if (t1 != t2 || (t1 != LUA_TNUMBER && t1 != LUA_TTABLE))
        return failure(L, "tween.to expects (number, number, ...) or (table, table, ...)");
    if (lua_type(L, 3) != LUA_TNUMBER)
        return failure(L, "tween.to duration_sec must be a finite number");
    const double duration_sec = lua_tonumber(L, 3);
    if (!std::isfinite(duration_sec) || duration_sec < 0.0 || duration_sec > 3600.0)
        return failure(L, "tween.to duration_sec must be in [0, 3600]");

    int ease_kind = 0;
    int update_idx = 0;
    int done_idx = 0;
    const int argc = lua_gettop(L);
    if (argc < 4) return failure(L, "tween.to expects update callback or options table");
    if (lua_isfunction(L, 4)) {
        update_idx = 4;
        if (argc >= 5 && !lua_isnil(L, 5)) {
            if (!lua_isfunction(L, 5)) return failure(L, "tween on_done must be a function");
            done_idx = 5;
        }
    } else if (lua_istable(L, 4)) {
        lua_getfield(L, 4, "ease");
        if (!lua_isnil(L, -1)) {
            if (lua_type(L, -1) != LUA_TSTRING) { lua_pop(L, 1); return failure(L, "tween ease must be a string"); }
            std::size_t elen = 0;
            const char* es = lua_tolstring(L, -1, &elen);
            ease_kind = parse_tween_ease({es, elen});
            if (ease_kind < 0) { lua_pop(L, 1); return failure(L, "unknown tween ease"); }
        }
        lua_pop(L, 1);

        lua_getfield(L, 4, "on_update");
        if (!lua_isfunction(L, -1)) { lua_pop(L, 1); return failure(L, "tween options require on_update function"); }
        update_idx = lua_gettop(L);

        lua_getfield(L, 4, "on_done");
        if (!lua_isnil(L, -1)) {
            if (!lua_isfunction(L, -1)) { lua_pop(L, 2); return failure(L, "tween on_done must be a function"); }
            done_idx = lua_gettop(L);
        } else {
            lua_pop(L, 1);
            if (argc >= 5 && !lua_isnil(L, 5)) {
                if (!lua_isfunction(L, 5)) { lua_pop(L, 1); return failure(L, "tween on_done must be a function"); }
                done_idx = 5;
            }
        }
    } else {
        return failure(L, "tween.to argument 4 must be function or table");
    }

    Runtime::TweenEntry entry;
    entry.ease_kind = ease_kind;
    entry.duration_sec = duration_sec;
    entry.start_time = Clock::now();
    char table_err[128]{};
    if (t1 == LUA_TNUMBER) {
        const double sv = lua_tonumber(L, 1);
        const double ev = lua_tonumber(L, 2);
        if (!std::isfinite(sv) || !std::isfinite(ev)) {
            std::snprintf(table_err, sizeof table_err, "tween bounds must be finite numbers");
        } else {
            entry.is_table = false;
            entry.start_scalar = sv;
            entry.end_scalar = ev;
        }
    } else {
        entry.is_table = true;
        lua_pushnil(L);
        while (lua_next(L, 2)) {
            if (entry.end_vals.size() >= 32) {
                lua_pop(L, 2);
                std::snprintf(table_err, sizeof table_err, "tween table exceeds 32 numeric fields");
                break;
            }
            if (lua_type(L, -1) != LUA_TNUMBER) {
                lua_pop(L, 2);
                std::snprintf(table_err, sizeof table_err, "tween target fields must be numbers");
                break;
            }
            const double ev = lua_tonumber(L, -1);
            if (!std::isfinite(ev)) {
                lua_pop(L, 2);
                std::snprintf(table_err, sizeof table_err, "tween target values must be finite");
                break;
            }
            const int kt = lua_type(L, -2);
            if (kt == LUA_TNUMBER) {
                const double kd = lua_tonumber(L, -2);
                if (!std::isfinite(kd) || kd < 0.0 || kd > 1000000.0 || std::floor(kd) != kd) {
                    lua_pop(L, 2);
                    std::snprintf(table_err, sizeof table_err, "tween integer key out of range");
                    break;
                }
                const auto ki = static_cast<int64_t>(kd);
                lua_rawgeti(L, 1, static_cast<int>(ki));
                if (lua_type(L, -1) != LUA_TNUMBER || !std::isfinite(lua_tonumber(L, -1))) {
                    lua_pop(L, 3);
                    std::snprintf(table_err, sizeof table_err, "tween start table missing finite matching numeric key");
                    break;
                }
                entry.keys.emplace_back();
                entry.key_indices.push_back(ki);
                entry.start_vals.push_back(lua_tonumber(L, -1));
                entry.end_vals.push_back(ev);
                lua_pop(L, 1);
            } else if (kt == LUA_TSTRING) {
                std::size_t kl = 0;
                const char* kp = lua_tolstring(L, -2, &kl);
                if (!kp || kl == 0 || kl > 64) {
                    lua_pop(L, 2);
                    std::snprintf(table_err, sizeof table_err, "tween string key must be 1..64 bytes");
                    break;
                }
                lua_pushvalue(L, -2);
                lua_rawget(L, 1);
                if (lua_type(L, -1) != LUA_TNUMBER || !std::isfinite(lua_tonumber(L, -1))) {
                    lua_pop(L, 3);
                    std::snprintf(table_err, sizeof table_err, "tween start table missing finite matching key");
                    break;
                }
                entry.keys.emplace_back(kp, kl);
                entry.key_indices.push_back(-1);
                entry.start_vals.push_back(lua_tonumber(L, -1));
                entry.end_vals.push_back(ev);
                lua_pop(L, 1);
            } else {
                lua_pop(L, 2);
                std::snprintf(table_err, sizeof table_err, "tween table keys must be strings or integers");
                break;
            }
            lua_pop(L, 1);
        }
        if (!table_err[0] && entry.end_vals.empty()) {
            std::snprintf(table_err, sizeof table_err, "tween tables must have at least one numeric field");
        }
    }
    if (table_err[0]) {
        entry = {}; // destroy vectors cleanly before returning failure
        lua_settop(L, argc);
        return failure(L, table_err);
    }

    lua_pushvalue(L, update_idx);
    entry.on_update_ref = luaL_ref(L, LUA_REGISTRYINDEX);
    if (done_idx > 0) {
        lua_pushvalue(L, done_idx);
        entry.on_done_ref = luaL_ref(L, LUA_REGISTRYINDEX);
    }

    std::string err;
    const uint64_t id = enqueue_tween_locked(s, std::move(entry), err);
    if (!id) {
        if (entry.on_update_ref != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, entry.on_update_ref);
        if (entry.on_done_ref != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, entry.on_done_ref);
        lua_pushnil(L);
        lua_pushlstring(L, err.data(), err.size());
        return 2;
    }
    push_lua_handle(L, s, HandleRef::cb_tween, id);
    return 1;
}

int lua_tween_cancel_all(lua_State* L) {
    cleanup_tweens(script(L));
    lua_pushboolean(L, 1);
    return 1;
}
} // namespace

void setup_tween_module(lua_State* L, int bsx_table) {
    lua_newtable(L);
    lua_pushcfunction(L, lua_tween_to); lua_setfield(L, -2, "to");
    lua_pushcfunction(L, lua_tween_cancel_all); lua_setfield(L, -2, "cancel_all");
    lua_setfield(L, bsx_table, "tween");
}

void cleanup_tweens(Script& s) {
    auto& list = s.owner.tweens;
    for (auto& t : list) {
        if (t.script == &s) {
            if (s.L && t.on_update_ref != LUA_NOREF) luaL_unref(s.L, LUA_REGISTRYINDEX, t.on_update_ref);
            if (s.L && t.on_done_ref != LUA_NOREF) luaL_unref(s.L, LUA_REGISTRYINDEX, t.on_done_ref);
            t.on_update_ref = LUA_NOREF;
            t.on_done_ref = LUA_NOREF;
            t.active = false;
        }
    }
    list.erase(std::remove_if(list.begin(), list.end(),
        [&](const Runtime::TweenEntry& t) { return t.script == &s || !t.active; }), list.end());
}

bool cancel_tween_handle(Script& s, uint64_t id) noexcept {
    for (auto& t : s.owner.tweens) {
        if (t.active && t.script == &s && t.generation == s.generation && t.id == id) {
            if (s.L && t.on_update_ref != LUA_NOREF) luaL_unref(s.L, LUA_REGISTRYINDEX, t.on_update_ref);
            if (s.L && t.on_done_ref != LUA_NOREF) luaL_unref(s.L, LUA_REGISTRYINDEX, t.on_done_ref);
            t.on_update_ref = LUA_NOREF;
            t.on_done_ref = LUA_NOREF;
            t.active = false;
            return true;
        }
    }
    return false;
}

bool is_tween_handle_active(const Script& s, uint64_t id) noexcept {
    if (s.stopping) return false;
    for (const auto& t : s.owner.tweens) {
        if (t.active && t.script == &s && t.generation == s.generation && t.id == id) return true;
    }
    return false;
}

void tick_tweens(Runtime& r) {
    if (r.tweens.empty()) return;
    struct PendingTweenStep {
        Script* script = nullptr;
        uint64_t generation = 0;
        uint64_t id = 0;
        bool is_table = false;
        bool done = false;
        double raw_t = 0.0;
        double eased_t = 0.0;
        double scalar = 0.0;
        std::vector<std::string> keys;
        std::vector<int64_t> key_indices;
        std::vector<double> vals;
        int update_ref = LUA_NOREF;
        int done_ref = LUA_NOREF;
    };
    const auto now = Clock::now();
    std::vector<PendingTweenStep> steps;
    steps.reserve(r.tweens.size());
    for (auto& t : r.tweens) {
        if (!t.active || !t.script || t.script->stopping || t.script->generation != t.generation ||
            t.script->state != "on" || t.script->paused.load(std::memory_order_relaxed)) {
            continue;
        }
        const double elapsed = std::chrono::duration<double>(now - t.start_time).count();
        const double raw_t = t.duration_sec <= 0.0 ? 1.0 : (std::max)(0.0, (std::min)(1.0, elapsed / t.duration_sec));
        const double eased_t = apply_tween_ease(t.ease_kind, raw_t);
        PendingTweenStep step;
        step.script = t.script;
        step.generation = t.generation;
        step.id = t.id;
        step.is_table = t.is_table;
        step.done = raw_t >= 1.0;
        step.raw_t = raw_t;
        step.eased_t = eased_t;
        if (!t.is_table) {
            step.scalar = t.start_scalar + (t.end_scalar - t.start_scalar) * eased_t;
        } else {
            step.keys = t.keys;
            step.key_indices = t.key_indices;
            step.vals.resize(t.start_vals.size());
            for (std::size_t i = 0; i < t.start_vals.size(); ++i) {
                step.vals[i] = t.start_vals[i] + (t.end_vals[i] - t.start_vals[i]) * eased_t;
            }
        }
        step.update_ref = t.on_update_ref;
        step.done_ref = t.on_done_ref;
        if (step.done) {
            t.active = false;
            t.on_update_ref = LUA_NOREF;
            t.on_done_ref = LUA_NOREF;
        }
        steps.push_back(std::move(step));
    }

    for (const auto& step : steps) {
        if (!step.script || step.script->stopping || step.script->generation != step.generation ||
            step.script->state != "on" || !step.script->L) {
            if (step.done && step.script && step.script->L) {
                if (step.update_ref != LUA_NOREF) luaL_unref(step.script->L, LUA_REGISTRYINDEX, step.update_ref);
                if (step.done_ref != LUA_NOREF) luaL_unref(step.script->L, LUA_REGISTRYINDEX, step.done_ref);
            }
            continue;
        }
        // Skip update if a previous tween callback in this frame cancelled this tween.
        if (!step.done && !is_tween_handle_active(*step.script, step.id)) continue;

        if (step.update_ref != LUA_NOREF) {
            TweenCall call;
            call.ref = step.update_ref;
            call.has_value = true;
            call.is_table = step.is_table;
            call.scalar = step.scalar;
            call.raw_t = step.raw_t;
            call.eased_t = step.eased_t;
            call.keys = &step.keys;
            call.key_indices = &step.key_indices;
            call.vals = &step.vals;
            (void)step.script->run_protected(tween_call_body, &call, nullptr);
        }
        if (step.done && step.done_ref != LUA_NOREF &&
            !step.script->stopping && step.script->generation == step.generation && step.script->state == "on") {
            TweenCall done_call;
            done_call.ref = step.done_ref;
            done_call.has_value = false;
            (void)step.script->run_protected(tween_call_body, &done_call, nullptr);
        }
        if (step.done && step.script->L) {
            if (step.update_ref != LUA_NOREF) luaL_unref(step.script->L, LUA_REGISTRYINDEX, step.update_ref);
            if (step.done_ref != LUA_NOREF) luaL_unref(step.script->L, LUA_REGISTRYINDEX, step.done_ref);
        }
    }
    r.tweens.erase(std::remove_if(r.tweens.begin(), r.tweens.end(),
        [](const Runtime::TweenEntry& t) { return !t.active; }), r.tweens.end());
}

namespace {
constexpr int kMemoryTrimCooldownSec = 30;

double bytes_to_mb(std::uint64_t bytes) noexcept {
    return static_cast<double>(bytes) / (1024.0 * 1024.0);
}

double memory_trim_remaining_sec(const Runtime& r) noexcept {
    if (!r.has_memory_trim) return 0.0;
    const double elapsed = std::chrono::duration<double>(Clock::now() - r.last_memory_trim).count();
    if (elapsed >= static_cast<double>(kMemoryTrimCooldownSec)) return 0.0;
    return static_cast<double>(kMemoryTrimCooldownSec) - elapsed;
}

bool query_process_memory(PROCESS_MEMORY_COUNTERS_EX& out) noexcept {
    out = {};
    out.cb = sizeof(out);
    return K32GetProcessMemoryInfo(GetCurrentProcess(),
        reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&out), sizeof(out)) != FALSE;
}

bool is_process_window_focused() noexcept {
    const HWND fg = GetForegroundWindow();
    if (!fg) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    return pid == GetCurrentProcessId();
}

void run_memory_trim_worker(Runtime* r) noexcept {
    std::unique_lock<std::mutex> lock(r->memory_trim_mutex);
    for (;;) {
        r->memory_trim_cv.wait(lock, [r] { return r->memory_trim_requested || r->memory_trim_stopping; });
        if (r->memory_trim_stopping) break;
        const double before_mb = r->memory_trim_pending_before_mb;
        r->memory_trim_requested = false;
        lock.unlock();

        const BOOL trimmed = SetProcessWorkingSetSize(
            GetCurrentProcess(), static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1));
        PROCESS_MEMORY_COUNTERS_EX after{};
        const bool has_after = trimmed && query_process_memory(after);
        const double after_mb = has_after
            ? bytes_to_mb(static_cast<std::uint64_t>(after.WorkingSetSize))
            : before_mb;
        const double freed_mb = trimmed ? std::max(0.0, before_mb - after_mb) : 0.0;

        lock.lock();
        if (trimmed) {
            r->last_trim_before_mb = before_mb;
            r->last_trim_after_mb = after_mb;
            r->last_trim_freed_mb = freed_mb;
        }
        ++r->last_trim_seq;
        r->memory_trim_in_progress = false;
    }
}

int lua_memory_info(lua_State* L) {
    auto& r = script(L).owner;
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    bool pmc_ok = false;
    MEMORYSTATUSEX ms{};
    ms.dwLength = sizeof(ms);
    bool ms_ok = false;
    bool focused = false;
    double cooldown_rem = 0.0;
    bool in_progress = false;
    uint64_t trim_seq = 0;
    double last_before_mb = 0.0, last_after_mb = 0.0, last_freed_mb = 0.0;
    {
        Watchdog::HostPause pause(r.watchdog);
        pmc_ok = query_process_memory(pmc);
        if (pmc_ok) {
            ms_ok = GlobalMemoryStatusEx(&ms) != FALSE;
            focused = is_process_window_focused();
            std::lock_guard<std::mutex> lock(r.memory_trim_mutex);
            cooldown_rem = memory_trim_remaining_sec(r);
            in_progress = r.memory_trim_in_progress;
            trim_seq = r.last_trim_seq;
            last_before_mb = r.last_trim_before_mb;
            last_after_mb = r.last_trim_after_mb;
            last_freed_mb = r.last_trim_freed_mb;
        }
    }
    if (!pmc_ok) return failure(L, "process memory query failed");

    lua_newtable(L);
    lua_pushnumber(L, bytes_to_mb(static_cast<std::uint64_t>(pmc.WorkingSetSize))); lua_setfield(L, -2, "working_set_mb");
    lua_pushnumber(L, bytes_to_mb(static_cast<std::uint64_t>(pmc.PeakWorkingSetSize))); lua_setfield(L, -2, "peak_working_set_mb");
    lua_pushnumber(L, bytes_to_mb(static_cast<std::uint64_t>(pmc.PrivateUsage))); lua_setfield(L, -2, "private_mb");
    lua_pushnumber(L, ms_ok ? bytes_to_mb(static_cast<std::uint64_t>(ms.ullTotalPhys)) : 0.0); lua_setfield(L, -2, "system_total_mb");
    lua_pushnumber(L, ms_ok ? bytes_to_mb(static_cast<std::uint64_t>(ms.ullAvailPhys)) : 0.0); lua_setfield(L, -2, "system_avail_mb");
    lua_pushinteger(L, ms_ok ? static_cast<lua_Integer>(ms.dwMemoryLoad) : 0); lua_setfield(L, -2, "system_load_pct");
    lua_pushboolean(L, focused ? 1 : 0); lua_setfield(L, -2, "window_focused");
    lua_pushnumber(L, cooldown_rem); lua_setfield(L, -2, "cooldown_remaining_sec");
    lua_pushboolean(L, in_progress ? 1 : 0); lua_setfield(L, -2, "trim_in_progress");
    lua_pushinteger(L, static_cast<lua_Integer>(trim_seq)); lua_setfield(L, -2, "last_trim_seq");
    lua_pushnumber(L, last_before_mb); lua_setfield(L, -2, "last_trim_before_mb");
    lua_pushnumber(L, last_after_mb); lua_setfield(L, -2, "last_trim_after_mb");
    lua_pushnumber(L, last_freed_mb); lua_setfield(L, -2, "last_trim_freed_mb");
    return 1;
}

int lua_memory_trim(lua_State* L) {
    auto& r = script(L).owner;
    double before_mb = 0.0;
    char err_buf[64]{};
    {
        Watchdog::HostPause pause(r.watchdog);
        {
            std::lock_guard<std::mutex> lock(r.memory_trim_mutex);
            const double rem = memory_trim_remaining_sec(r);
            if (rem > 0.0) {
                const int secs = std::max(1, static_cast<int>(std::ceil(rem)));
                std::snprintf(err_buf, sizeof err_buf, "cooldown (%ds remaining)", secs);
            } else if (r.memory_trim_in_progress) {
                std::snprintf(err_buf, sizeof err_buf, "trim already in progress");
            } else {
                PROCESS_MEMORY_COUNTERS_EX before{};
                if (!query_process_memory(before)) {
                    std::snprintf(err_buf, sizeof err_buf, "process memory query failed");
                } else {
                    before_mb = bytes_to_mb(static_cast<std::uint64_t>(before.WorkingSetSize));
                    if (r.memory_trim_stopping) {
                        std::snprintf(err_buf, sizeof err_buf, "host shutting down");
                    } else {
                        try {
                            if (!r.memory_trim_thread.joinable()) {
                                r.memory_trim_thread = std::thread(run_memory_trim_worker, &r);
                            }
                        } catch (...) {
                            std::snprintf(err_buf, sizeof err_buf, "failed to start memory trim worker");
                        }
                    }
                }
            }
            if (!err_buf[0]) {
                r.last_memory_trim = Clock::now();
                r.has_memory_trim = true;
                r.memory_trim_in_progress = true;
                r.memory_trim_requested = true;
                r.memory_trim_pending_before_mb = before_mb;
            }
        }
        if (!err_buf[0]) r.memory_trim_cv.notify_one();
    }
    if (err_buf[0]) return failure(L, err_buf);

    lua_newtable(L);
    lua_pushnumber(L, before_mb); lua_setfield(L, -2, "before_mb");
    lua_pushnumber(L, before_mb); lua_setfield(L, -2, "after_mb");
    lua_pushnumber(L, 0.0); lua_setfield(L, -2, "freed_mb");
    lua_pushinteger(L, kMemoryTrimCooldownSec); lua_setfield(L, -2, "cooldown_sec");
    lua_pushboolean(L, 1); lua_setfield(L, -2, "pending");
    return 1;
}
} // namespace

void setup_memory_module(lua_State* L, int bsx_table) {
    lua_newtable(L);
    lua_pushcfunction(L, lua_memory_info); lua_setfield(L, -2, "info");
    lua_pushcfunction(L, lua_memory_trim); lua_setfield(L, -2, "trim");
    lua_setfield(L, bsx_table, "memory");
}

void stop_memory_trim_worker(Runtime& r) noexcept {
    std::thread worker;
    {
        std::lock_guard<std::mutex> lock(r.memory_trim_mutex);
        r.memory_trim_stopping = true;
        r.memory_trim_requested = false;
        worker.swap(r.memory_trim_thread);
    }
    r.memory_trim_cv.notify_all();
    if (worker.joinable()) worker.join();
}

namespace {
BOOL CALLBACK find_process_window_cb(HWND hwnd, LPARAM lparam) noexcept {
    struct Search { DWORD pid; HWND found; };
    auto* ctx = reinterpret_cast<Search*>(lparam);
    if (!IsWindowVisible(hwnd) || GetWindow(hwnd, GW_OWNER) != nullptr) return TRUE;
    DWORD wpid = 0;
    GetWindowThreadProcessId(hwnd, &wpid);
    if (wpid != ctx->pid) return TRUE;
    RECT rc{};
    if (!GetClientRect(hwnd, &rc) || rc.right <= rc.left || rc.bottom <= rc.top) return TRUE;
    ctx->found = hwnd;
    return FALSE;
}

HWND resolve_process_window(Runtime& r) noexcept {
    auto cached = static_cast<HWND>(r.cached_main_hwnd);
    if (cached && IsWindow(cached) && IsWindowVisible(cached)) {
        RECT rc{};
        if (GetClientRect(cached, &rc) && rc.right > rc.left && rc.bottom > rc.top) return cached;
    }
    struct Search { DWORD pid; HWND found; } search{GetCurrentProcessId(), nullptr};
    EnumWindows(&find_process_window_cb, reinterpret_cast<LPARAM>(&search));
    if (!search.found) {
        const HWND fg = GetForegroundWindow();
        if (fg) {
            DWORD wpid = 0;
            GetWindowThreadProcessId(fg, &wpid);
            if (wpid == search.pid) search.found = fg;
        }
    }
    r.cached_main_hwnd = search.found;
    return search.found;
}

int lua_system_info(lua_State* L) {
    auto& r = script(L).owner;
    int vw = 0, vh = 0, monitor_hz = 0;
    double avg_ms = 0.0, fps = 0.0, fps_1pct_low = 0.0, uptime_sec = 0.0;
    uint64_t total_frames = 0;
    bool focused = false;
    {
        Watchdog::HostPause pause(r.watchdog);
        const HWND hwnd = resolve_process_window(r);
        if (hwnd) {
            RECT rc{};
            if (GetClientRect(hwnd, &rc)) {
                vw = static_cast<int>(rc.right - rc.left);
                vh = static_cast<int>(rc.bottom - rc.top);
            }
        }
        if (vw <= 0 || vh <= 0) {
            vw = GetSystemMetrics(SM_CXSCREEN);
            vh = GetSystemMetrics(SM_CYSCREEN);
        }

        if (r.frame_dt_count > 0) {
            double sum = 0.0;
            for (std::size_t i = 0; i < r.frame_dt_count; ++i) sum += r.frame_dt_ms[i];
            avg_ms = sum / static_cast<double>(r.frame_dt_count);
            if (avg_ms > 0.0) fps = 1000.0 / avg_ms;

            std::array<double, 120> sorted{};
            std::copy_n(r.frame_dt_ms.begin(), r.frame_dt_count, sorted.begin());
            std::sort(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(r.frame_dt_count));
            const std::size_t p99_idx = std::min(
                r.frame_dt_count - 1,
                static_cast<std::size_t>(std::max<std::ptrdiff_t>(0,
                    static_cast<std::ptrdiff_t>(std::ceil(0.99 * static_cast<double>(r.frame_dt_count))) - 1)));
            const double p99_ms = sorted[p99_idx];
            if (p99_ms > 0.0) fps_1pct_low = 1000.0 / p99_ms;
        }

        const auto now = Clock::now();
        if (r.cached_monitor_hz <= 0 || vw != r.cached_monitor_vw || vh != r.cached_monitor_vh ||
            (now - r.cached_monitor_hz_ts) >= std::chrono::seconds(2)) {
            DEVMODEW dm{};
            dm.dmSize = sizeof(dm);
            r.cached_monitor_hz = EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &dm)
                ? static_cast<int>(dm.dmDisplayFrequency) : 0;
            r.cached_monitor_vw = vw;
            r.cached_monitor_vh = vh;
            r.cached_monitor_hz_ts = now;
        }
        monitor_hz = r.cached_monitor_hz;
        uptime_sec = std::max(0.0, std::chrono::duration<double>(now - r.host_started_ts).count());
        total_frames = r.total_frames;
        focused = is_process_window_focused();
    }

    lua_newtable(L);
    lua_pushinteger(L, vw); lua_setfield(L, -2, "viewport_w");
    lua_pushinteger(L, vh); lua_setfield(L, -2, "viewport_h");
    lua_pushnumber(L, fps); lua_setfield(L, -2, "fps");
    lua_pushnumber(L, avg_ms); lua_setfield(L, -2, "frame_ms");
    lua_pushnumber(L, fps_1pct_low); lua_setfield(L, -2, "fps_1pct_low");
    lua_pushnumber(L, uptime_sec); lua_setfield(L, -2, "uptime_sec");
    lua_pushinteger(L, static_cast<lua_Integer>(total_frames)); lua_setfield(L, -2, "frame_count");
    lua_pushboolean(L, focused ? 1 : 0); lua_setfield(L, -2, "window_focused");
    lua_pushinteger(L, monitor_hz); lua_setfield(L, -2, "monitor_hz");
    return 1;
}

int lua_system_copy_text(lua_State* L) {
    const auto sv = text(L, 1, 65536);
    auto& r = script(L).owner;
    const char* err = nullptr;
    {
        Watchdog::HostPause pause(r.watchdog);
        int wlen = 0;
        if (!sv.empty()) {
            wlen = MultiByteToWideChar(CP_UTF8, 0, sv.data(), static_cast<int>(sv.size()), nullptr, 0);
            if (wlen <= 0) err = "invalid utf8 text";
        }
        if (!err) {
            const SIZE_T bytes = static_cast<SIZE_T>(wlen + 1) * sizeof(wchar_t);
            HGLOBAL hmem = GlobalAlloc(GMEM_MOVEABLE, bytes);
            if (!hmem) {
                err = "clipboard allocation failed";
            } else {
                auto* dst = static_cast<wchar_t*>(GlobalLock(hmem));
                if (!dst) {
                    GlobalFree(hmem);
                    err = "clipboard lock failed";
                } else {
                    if (wlen > 0) {
                        MultiByteToWideChar(CP_UTF8, 0, sv.data(), static_cast<int>(sv.size()), dst, wlen);
                    }
                    dst[wlen] = L'\0';
                    GlobalUnlock(hmem);

                    if (!OpenClipboard(nullptr)) {
                        GlobalFree(hmem);
                        err = "clipboard open failed";
                    } else {
                        EmptyClipboard();
                        if (!SetClipboardData(CF_UNICODETEXT, hmem)) {
                            CloseClipboard();
                            GlobalFree(hmem);
                            err = "clipboard set failed";
                        } else {
                            CloseClipboard();
                        }
                    }
                }
            }
        }
    }
    if (err) return failure(L, err);
    lua_pushboolean(L, 1);
    return 1;
}

int lua_system_paste_text(lua_State* L) {
    auto& r = script(L).owner;
    const char* err = nullptr;
    std::string out;
    {
        Watchdog::HostPause pause(r.watchdog);
        if (!IsClipboardFormatAvailable(CF_UNICODETEXT)) {
            err = "clipboard has no text";
        } else if (!OpenClipboard(nullptr)) {
            err = "clipboard open failed";
        } else {
            HANDLE hdata = GetClipboardData(CF_UNICODETEXT);
            if (!hdata) {
                CloseClipboard();
                err = "clipboard get failed";
            } else {
                const auto* wsrc = static_cast<const wchar_t*>(GlobalLock(hdata));
                if (!wsrc) {
                    CloseClipboard();
                    err = "clipboard lock failed";
                } else {
                    constexpr std::size_t max_wchars = 65536;
                    std::size_t wlen = 0;
                    while (wlen < max_wchars && wsrc[wlen] != L'\0') ++wlen;
                    if (wlen >= max_wchars && wsrc[wlen] != L'\0') {
                        err = "clipboard text exceeds 64 KiB";
                    } else if (wlen > 0) {
                        const int utf8_len = WideCharToMultiByte(
                            CP_UTF8, 0, wsrc, static_cast<int>(wlen), nullptr, 0, nullptr, nullptr);
                        if (utf8_len <= 0 || static_cast<std::size_t>(utf8_len) > 65536) {
                            err = utf8_len <= 0 ? "clipboard utf8 conversion failed" : "clipboard text exceeds 64 KiB";
                        } else {
                            out.assign(static_cast<std::size_t>(utf8_len), '\0');
                            WideCharToMultiByte(
                                CP_UTF8, 0, wsrc, static_cast<int>(wlen), out.data(), utf8_len, nullptr, nullptr);
                        }
                    }
                    GlobalUnlock(hdata);
                    CloseClipboard();
                }
            }
        }
    }
    if (err) return failure(L, err);
    lua_pushlstring(L, out.data(), out.size());
    return 1;
}
} // namespace

void setup_system_module(lua_State* L, int bsx_table) {
    lua_newtable(L);
    lua_pushcfunction(L, lua_system_info); lua_setfield(L, -2, "info");
    lua_pushcfunction(L, lua_system_copy_text); lua_setfield(L, -2, "copy_text");
    lua_pushcfunction(L, lua_system_paste_text); lua_setfield(L, -2, "paste_text");
    lua_setfield(L, bsx_table, "system");
}
}
