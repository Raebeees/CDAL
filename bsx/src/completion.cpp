// BSX API 2 native observations. These layouts were checked by disassembly on the
// baseline images; actual gameplay timing still requires a trace (bsx/README.md).
// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "completion.hpp"
#include "completion_state.hpp"
#include "focus_ready.hpp"
#include "loader.hpp"
#include "game_events.hpp"
#include "../lua/transform_math.hpp"

#if defined(CDAL_HAS_HOOKS)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <cdal/cdal.h>
#include <cdal/hooks.hpp>
#include <cdal/ids.hpp>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <limits>
#include <mutex>
#include <string>

namespace bsx {
namespace {
namespace ids = cdal::ids;
using P = std::uintptr_t;
using I = std::int32_t;

// Fixed contracts retain their documented baseline witnesses. Build-selected operands
// come from stored CDAL IDs; completion_layout() also checks native instruction shapes.
constexpr P world_manager = 0x30, manager_user = 0x58, user_primary_child = 0xD0, actor_components = 0x68;
constexpr P equipment_component = 0x38, component_owner = 8, input_component = 0x1B0;
constexpr P gameplay_component = 0x1C0, reasons_array = 0x20, reasons_count = 0x28;
constexpr P records_array = 8, records_count = 0x10, record_stride = 0xD0;
constexpr P record_tag = 0xC8, record_row = 8, record_count = 0x10;
// Loading progress/blocks/actor manager, the terminal progress value and the camera script
// slot moved on 1.0.0.3663, so they come from layout (IDs 248, 249, 775-777).
constexpr P local_actor_offset = 0x50, save_manager = 0x58, save_key = 0xC90, save_argument = 0xCA4;
constexpr P save_request_stack = 0x50, field_result_stack = 0xE0;
constexpr P ui_callbacks = 0x128, ui_callback_count = 0x130, ui_object_data = 0xA0;
constexpr P actor_camera_guard1 = 0xC2, actor_camera_guard2 = 0xCF;
CompletionLayout layout{};
P world_global{}, user_vt{}, equipment_vt{}, loading_root_vt{}, data_loading_root_vt{};
std::uint64_t controlled_offset{}, storage_offset{};
// Optional ownership and diagnostic contracts resolved from CDAL when supported.
P actor_mgr_vt{}, child_actor_vt{}, normal_actor_vt{}, tsync_vt{};
P off_world_actor_mgr{}, off_mgr_local_actor{}, off_actor_control_token{};
P off_actor_key{}, off_comp_status{}, off_status_char_row{};
P off_comp_tsync{}, off_tsync_owner{}, off_tsync_snapshot{}, off_snapshot_relative{};
bool has_ownership_ids{}, has_actor_control_token{};
bool has_diag_key{}, has_diag_char_row{}, has_diag_tsync{};
bool world_requested{}; // configured before hook installation
std::atomic<bool> world_enabled{false};
std::atomic<bool> split_world_ready_enabled{false};
focus_ready::Gate focus_gate; // state_mutex
P world_request_stage{}, completion_property{}, completion_property_value{};

template<class T> bool load(P address, T& value) noexcept {
    if (!address) return false;
#if defined(_MSC_VER)
    __try {
        value = *reinterpret_cast<const T*>(address);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
#else
    SIZE_T copied = 0;
    return ::ReadProcessMemory(::GetCurrentProcess(), reinterpret_cast<const void*>(address),
                               &value, sizeof value, &copied) && copied == sizeof value;
#endif
}
template<class T> T read(P address, T bad = {}) noexcept {
    T value{};
    return load(address, value) ? value : bad;
}
P ptr(P object, P offset) noexcept { return object ? read<P>(object + offset) : 0; }

CompletionPlayer player() noexcept {
    const P user = ptr(ptr(read<P>(world_global), world_manager), manager_user);
    if (!user || read<P>(user) != user_vt) return {};
    CompletionPlayer p;
    p.actor = ptr(user, static_cast<P>(controlled_offset));
    p.equipment = ptr(ptr(p.actor, actor_components), equipment_component);
    p.storage = ptr(p.equipment, static_cast<P>(storage_offset));
    if (!p.actor || !p.storage || read<P>(p.equipment) != equipment_vt ||
        ptr(p.equipment, component_owner) != p.actor) return {};
    return p;
}
CompletionSlot slot(P storage, std::uint16_t tag) noexcept {
    P records{};
    std::uint32_t count{};
    if (!storage || !load(storage + records_array, records) ||
        !load(storage + records_count, count) || count > 1024 || (count && !records)) return {};
    for (std::uint32_t i = 0; i < count; ++i) {
        const P record = records + P(i) * record_stride;
        std::uint16_t actual_tag{};
        if (!load(record + record_tag, actual_tag)) return {};
        if (actual_tag != tag) continue;
        CompletionSlot item;
        item.present = true;
        item.readable = load(record, item.word0) && load(record + record_row, item.row) &&
                        load(record + record_count, item.count);
        return item;
    }
    CompletionSlot absent;
    absent.readable = true;
    return absent;
}
std::size_t all_slots(P storage, std::array<CompletionState::TaggedSlot, 64>& out, bool& ok) noexcept {
    ok = false;
    P records{};
    std::uint32_t count{};
    if (!storage || !load(storage + records_array, records) ||
        !load(storage + records_count, count) || count > 1024 || (count && !records)) return 0;
    std::size_t written = 0;
    for (std::uint32_t i = 0; i < count; ++i) {
        const P record = records + P(i) * record_stride;
        std::uint16_t actual_tag{};
        CompletionSlot item;
        item.present = true;
        if (!load(record + record_tag, actual_tag) || !load(record, item.word0) ||
            !load(record + record_row, item.row) || !load(record + record_count, item.count)) return 0;
        item.readable = true;
        if (item.valid() && written < out.size()) {
            out[written++] = {actual_tag, item};
        }
    }
    ok = true;
    return written;
}
bool no_loading_reason(P actor) noexcept {
    const P component = ptr(ptr(actor, actor_components), gameplay_component);
    P entries{};
    std::uint32_t count{};
    if (!component || !load(component + reasons_array, entries) ||
        !load(component + reasons_count, count) || count > 128 || (count && !entries)) return false;
    for (std::uint32_t i = 0; i < count; ++i) {
        std::uint8_t reason{};
        if (!load(entries + P(i) * 4, reason) || reason == 4 || reason == 0x0B) return false;
    }
    return true;
}
bool terminal(P manager) noexcept {
    return manager && read<std::uint8_t>(manager + layout.loading_progress, 0xFF) == layout.loading_terminal &&
        read<std::uint32_t>(manager + layout.loading_blocks, UINT32_MAX) == 0;
}
P local_actor(P manager) noexcept { return ptr(ptr(manager, layout.loading_actor_manager), local_actor_offset); }
bool world_terminal(P manager) noexcept {
    return terminal(manager) && completion_property && read<std::uint8_t>(completion_property + completion_property_value) == 1;
}

struct OwnershipProof {
    P world_mgr{}, loading_mgr{}, local{}, user{}, focused{};
    bool mgr_known{}, mgr_match{};
    bool verified{};
    int focused_token_eq_user{-1}; // recovery requires 1. -1 unknown, 0 no, 1 yes
};

OwnershipProof verify_local_user_ownership(P loading_manager, const CompletionPlayer& p) noexcept {
    OwnershipProof out{};
    const P world = read<P>(world_global);
    const P mgr_off = off_world_actor_mgr ? off_world_actor_mgr : world_manager;
    const P local_off = off_mgr_local_actor ? off_mgr_local_actor : local_actor_offset;
    out.world_mgr = ptr(world, mgr_off);
    out.loading_mgr = loading_manager ? ptr(loading_manager, layout.loading_actor_manager) : 0;
    out.mgr_known = out.world_mgr != 0 && out.loading_mgr != 0;
    out.mgr_match = out.mgr_known && out.world_mgr == out.loading_mgr;
    out.local = out.world_mgr ? ptr(out.world_mgr, local_off) : 0;
    out.user = out.world_mgr ? ptr(out.world_mgr, manager_user) : 0;
    out.focused = p.actor;
    if (has_actor_control_token && out.focused && out.user) {
        out.focused_token_eq_user = (ptr(out.focused, off_actor_control_token) == out.user) ? 1 : 0;
    }
    if (!has_ownership_ids || !loading_manager || !p.actor || !out.mgr_match) return out;
    if (!out.local || !out.user) return out;
    if (read<P>(out.world_mgr) != actor_mgr_vt) return out;
    if (read<P>(out.local) != child_actor_vt) return out;
    if (read<P>(out.user) != user_vt) return out;
    // Documented on pa::ClientUserActor::vftable (ID 62): +0xD0 is the primary child at ActorManager+0x50.
    if (ptr(out.user, user_primary_child) != out.local) return out;
    // On builds with Actor::ControlToken (ID 6486), also verify the reciprocal primary -> user link.
    if (has_actor_control_token && ptr(out.local, off_actor_control_token) != out.user) return out;
    if (ptr(out.user, static_cast<P>(controlled_offset)) != p.actor) return out;
    const P focused_vt = read<P>(p.actor);
    if (focused_vt != child_actor_vt && focused_vt != normal_actor_vt) return out;
    const P comp = ptr(p.actor, actor_components);
    const P equip = ptr(comp, equipment_component);
    if (!equip || equip != p.equipment || read<P>(equip) != equipment_vt ||
        ptr(equip, component_owner) != p.actor ||
        !p.storage || ptr(equip, static_cast<P>(storage_offset)) != p.storage) {
        return out;
    }
    // Second-pass stability recheck before granting split-actor ownership proof.
    const P world2 = read<P>(world_global);
    const P world_mgr2 = ptr(world2, mgr_off);
    const P loading_mgr2 = ptr(loading_manager, layout.loading_actor_manager);
    if (world_mgr2 != out.world_mgr || loading_mgr2 != out.loading_mgr) return out;
    if (ptr(world_mgr2, local_off) != out.local || ptr(world_mgr2, manager_user) != out.user) return out;
    if (ptr(out.user, user_primary_child) != out.local) return out;
    if (has_actor_control_token && ptr(out.local, off_actor_control_token) != out.user) return out;
    if (ptr(out.user, static_cast<P>(controlled_offset)) != p.actor) return out;
    out.verified = true;
    return out;
}

struct DiagActorInfo {
    bool has_key{}, has_row{}, has_xyz{};
    std::uint32_t key{};
    std::uint16_t row{};
    double xyz[3]{};
};

DiagActorInfo read_diag_actor(P actor, bool position=true) noexcept {
    DiagActorInfo info{};
    if (!actor) return info;
    if (has_diag_key) {
        std::uint32_t k{};
        if (load(actor + off_actor_key, k) && k != 0 && k != UINT32_MAX) {
            info.has_key = true;
            info.key = k;
        }
    }
    const P comp = ptr(actor, actor_components);
    if (!comp) return info;
    if (has_diag_char_row) {
        const P status = ptr(comp, off_comp_status);
        std::uint16_t row{};
        if (status && ptr(status, component_owner) == actor &&
            load(status + off_status_char_row, row) && row != 0xFFFFu) {
            info.has_row = true;
            info.row = row;
        }
    }
    if (position && has_diag_tsync) {
        const P tsync = ptr(comp, off_comp_tsync);
        if (tsync && read<P>(tsync) == tsync_vt && ptr(tsync, off_tsync_owner) == actor) {
            unsigned char bytes[0x78]{};
            bool ok = true;
            for (std::size_t i = 0; i < sizeof bytes; i += 8) {
                std::uint64_t word{};
                if (!load(tsync + off_tsync_snapshot + i, word)) { ok = false; break; }
                std::memcpy(bytes + i, &word, sizeof word);
            }
            const char* reason = nullptr;
            if (ok && bsx::lua::compute_world_position(bytes, static_cast<std::size_t>(off_snapshot_relative), info.xyz, reason)) {
                info.has_xyz = true;
            }
        }
    }
    return info;
}

// Native UI-object script lookup changed in 3392: the old invalid-object check went away,
// script moved D8->E0, and the parent link inside data moved 58->70.
int loading_script_kind(P object) noexcept {
    for (unsigned depth = 0; object && depth < 16; ++depth) {
        P data{}, script{};
        if (!load(object + ui_object_data, data) || !load(object + layout.ui_script, script)) return -2;
        if (layout.legacy_ui && data && read<P>(data + 8, P(-1)) != 0) return 0;
        if (script) {
            P vt{};
            if (!load(script, vt)) return -2;
            return vt == loading_root_vt ? 1 : vt == data_loading_root_vt ? 2 : 0;
        }
        object = ptr(data, layout.ui_parent);
    }
    return object ? -3 : 0;
}
int loading_control_kind(P control) noexcept {
    P entries{};
    std::uint32_t count{};
    if (!load(control + ui_callbacks, entries) || !load(control + ui_callback_count, count) ||
        count > 256 || (count && !entries)) return -1;
    int kinds = 0;
    for (std::uint32_t i = 0; i < count; ++i) {
        const P entry = entries + P(i) * 16;
        std::uint8_t enabled{};
        P object{};
        if (!load(entry + 8, enabled) || !load(entry, object)) return -2;
        if (!enabled) continue;
        const int kind = loading_script_kind(object);
        if (kind < 0) return -1;
        kinds |= kind;
    }
    return kinds;
}

CompletionState state;
std::mutex state_mutex;

// CompletionTrace=1 in bsx.ini: counts each observer's calls, how many it kept and why it last
// dropped one, and logs them with the correlation state every 300 frames and on each new load.
enum Site { S_QUEUE, S_TICK, S_SAVE, S_FIELD, S_UI_OPEN, S_UI_CLOSED, S_INPUT, S_CAMERA, S_INSERT, S_REMOVE, S_COUNT };
const char* const site_names[S_COUNT] = {"queue", "tick", "save", "field", "ui_open", "ui_closed",
                                         "input", "camera", "insert", "remove"};
struct SiteTrace { std::atomic<std::uint64_t> calls{0}, kept{0}; std::atomic<int> dropped{0}; };
SiteTrace site_trace[S_COUNT];
std::atomic<bool> trace_on{false};
inline void seen(Site s) { if (trace_on.load(std::memory_order_relaxed)) site_trace[s].calls.fetch_add(1, std::memory_order_relaxed); }
inline void kept(Site s) { if (trace_on.load(std::memory_order_relaxed)) site_trace[s].kept.fetch_add(1, std::memory_order_relaxed); }
inline void drop(Site s, int why) { if (trace_on.load(std::memory_order_relaxed)) site_trace[s].dropped.store(why, std::memory_order_relaxed); }
std::atomic<bool> enabled{false};
std::atomic<bool> ui_unknown_logged{false};
std::atomic<std::uint64_t> frame_number{0};
Loader* event_loader{}; // published by enabled.store(release), lives for the process
using TickFn = void (*)(P, float);
using InsertFn = I* (*)(P, I*, const void*, std::uint16_t);
using RemoveFn = I* (*)(P, I*, std::uint16_t, std::uint8_t);
using EquipAckFn = I* (*)(P, I*, std::uint32_t, const void*, std::uint8_t);
struct Hooks {
    // A mid hook, not a function hook: it only reads the arguments, and a function hook ahead of
    // other mods' hooks would hide the game's return address from them (FastLoad checks it).
    cdal::hooks::MidHook queue;
    cdal::hooks::FunctionHook<TickFn> tick;
    cdal::hooks::FunctionHook<InsertFn> insert;
    cdal::hooks::FunctionHook<RemoveFn> remove;
    cdal::hooks::FunctionHook<EquipAckFn> equip_ack;
    cdal::hooks::MidHook save_queued, field_success, ui_open, ui_closed, input, camera;
    void reset_core() {
        camera.reset(); input.reset(); ui_closed.reset(); ui_open.reset();
        field_success.reset(); save_queued.reset(); tick.reset(); queue.reset();
    }
};
Hooks& hooks() { static auto* value = new Hooks; return *value; }
struct AckThreadScope {
    int depth = 0;
    std::array<std::uint16_t, 64> handled_tags{};
    std::size_t handled_count = 0;
    void mark(std::uint16_t tag) noexcept {
        for (std::size_t i = 0; i < handled_count; ++i)
            if (handled_tags[i] == tag) return;
        if (handled_count < handled_tags.size()) handled_tags[handled_count++] = tag;
    }
};
thread_local AckThreadScope ack_scope;

// LoadingManager::QueueRequest(manager rcx, request rdx) or QueueRequestOut(manager rcx, out rdx, request r8).
void queue_entry(P manager, P address) {
    if (!enabled.load(std::memory_order_acquire)) return;
    seen(S_QUEUE); kept(S_QUEUE);
    std::lock_guard<std::mutex> lock(state_mutex);
    const auto stage = world_enabled.load(std::memory_order_acquire) && address &&
        address <= (std::numeric_limits<P>::max)() - world_request_stage
        ? read<std::uint8_t>(address + world_request_stage, 0xFF) : std::uint8_t(0xFF);
    state.begin(manager, address, stage);
    auto& signal=focus_ready::signal();
    signal.fresh_frame=0;
    if (focus_gate.save && (stage!=12 || focus_gate.manager!=manager ||
        state.generation()!=focus_gate.save+1)) {
        focus_gate={};
        signal.clear();
    }
}
void queue_hook(cdal_context& c) { queue_entry(c.rcx, c.rdx); }
void queue_out_hook(cdal_context& c) { queue_entry(c.rcx, c.r8); }
void tick_hook(P manager, float delta) {
    hooks().tick.original()(manager, delta);
    if (!enabled.load(std::memory_order_acquire)) return;
    seen(S_TICK);
    const bool done = terminal(manager);
    if (done) kept(S_TICK);
    else drop(S_TICK, read<std::uint8_t>(manager + layout.loading_progress, 0xFF) != layout.loading_terminal ? 1 : 2);
    std::lock_guard<std::mutex> lock(state_mutex);
    if (manager != state.manager()) drop(S_TICK, 3); // another manager: starts a new generation
    state.tick(manager, done);
    if (world_enabled.load(std::memory_order_acquire))
        state.world_tick(world_terminal(manager), frame_number.load());
}
void after_save_queue(cdal_context& c) {
    if (!enabled.load(std::memory_order_acquire)) return;
    const P manager = ptr(c.rbx, save_manager);
    std::uint64_t key{};
    std::uint32_t argument{};
    seen(S_SAVE);
    if (!manager) return drop(S_SAVE, 1);
    // QueueRequest sets progress 1 on every checked build, including 3663.
    if (read<std::uint8_t>(manager + layout.loading_progress, 0xFF) != 1)
        return drop(S_SAVE, 0x100 | read<std::uint8_t>(manager + layout.loading_progress, 0xFF));
    if (!load(c.rbx + save_key, key) || !load(c.rbx + save_argument, argument)) return drop(S_SAVE, 2);
    std::lock_guard<std::mutex> lock(state_mutex);
    if (manager != state.manager()) drop(S_SAVE, 3);
    else if (c.rsp + save_request_stack != state.snapshot().request) drop(S_SAVE, 4);
    else kept(S_SAVE);
    state.save_queued(manager, c.rsp + save_request_stack, key, argument);
}
void field_success(cdal_context& c) {
    if (!enabled.load(std::memory_order_acquire)) return;
    seen(S_FIELD);
    std::lock_guard<std::mutex> lock(state_mutex);
    if (!c.rdi) {
        drop(S_FIELD, 1);
        return;
    }
    const P local = local_actor(state.manager());
    bool accept_actor = (c.rdi == local);
    if (!accept_actor && split_world_ready_enabled.load(std::memory_order_acquire)) {
        const auto p = player();
        if (p.actor && c.rdi == p.actor) {
            const auto proof = verify_local_user_ownership(state.manager(), p);
            if (proof.verified) accept_actor = true;
        }
    }
    if (!accept_actor) drop(S_FIELD, 2);
    else if (read<I>(c.rsp + field_result_stack, I(-1)) != 0) drop(S_FIELD, 3);
    else { kept(S_FIELD); state.field_success(c.rdi); }
}
void ui_open(cdal_context& c) {
    if (!enabled.load(std::memory_order_acquire)) return;
    seen(S_UI_OPEN);
    if (read<std::uint8_t>(c.rbx + layout.ui_phase, 0xFF) != 0) return drop(S_UI_OPEN, 0x100 | read<std::uint8_t>(c.rbx + layout.ui_phase, 0xFF));
    const int kind = loading_control_kind(c.rbx);
    // A control BSX can't classify (seen on 3446 when opening the inventory) is not a loading root
    // we know of. Loading is still gated by the manager state, blocks and control reasons, so skip
    // it with one log line instead of stopping completion events for the session.
    if (kind < 0) {
        drop(S_UI_OPEN, -kind);
        if (ui_unknown_logged.exchange(true)) return;
        char line[192];
        std::snprintf(line, sizeof line, "completion: skipped a UI control at %p that BSX can't classify (%s); later ones are not logged",
                      reinterpret_cast<void*>(c.rbx),
                      kind == -1 ? "unreadable callback list" : kind == -2 ? "unreadable entry or script" : "parent chain deeper than 16");
        event_loader->log(nullptr, BSX_LOG_WARN, line);
        return;
    }
    if (!kind) return;
    kept(S_UI_OPEN);
    std::lock_guard<std::mutex> lock(state_mutex);
    state.ui_open(c.rbx);
}
void ui_closed(cdal_context& c) {
    if (!enabled.load(std::memory_order_acquire)) return;
    seen(S_UI_CLOSED);
    if (read<std::uint8_t>(c.rbx + layout.ui_phase, 0xFF) != 3) return drop(S_UI_CLOSED, 0x100 | read<std::uint8_t>(c.rbx + layout.ui_phase, 0xFF));
    kept(S_UI_CLOSED);
    std::lock_guard<std::mutex> lock(state_mutex);
    state.ui_closed(c.rbx);
}
void input_gate(cdal_context& c) {
    if (!enabled.load(std::memory_order_acquire)) return;
    seen(S_INPUT);
    const auto p = player();
    if (!p.actor) return drop(S_INPUT, 1);
    if (ptr(ptr(p.actor, actor_components), input_component) != c.rdi) return drop(S_INPUT, 2);
    if (ptr(c.rdi, component_owner) != p.actor) return drop(S_INPUT, 3);
    if (read<std::uint8_t>(c.rdi + layout.input_flags, 0xFF) != 0) return drop(S_INPUT, 0x10000 | read<std::uint8_t>(c.rdi + layout.input_flags, 0xFF));
    // The JNE skips the input read unless BL is the active mode; anything else is not player control.
    if (static_cast<std::uint8_t>(c.rbx) != layout.input_mode) return drop(S_INPUT, 0x500 | static_cast<std::uint8_t>(c.rbx));
    kept(S_INPUT);
    std::lock_guard<std::mutex> lock(state_mutex);
    state.witness(false, p.actor, frame_number.load());
}
void camera_applied(cdal_context& c) {
    if (!enabled.load(std::memory_order_acquire)) return;
    seen(S_CAMERA);
    const P actor = read<P>(layout.camera_on_stack ? c.rsp + 0x58 : c.rbp - 8);
    if (!read<std::uint8_t>(layout.camera_on_stack ? c.rsp + 0x60 : c.rbp)) return drop(S_CAMERA, 1);
    if (!actor) return drop(S_CAMERA, 2);
    if (!ptr(c.rdi, layout.camera_script)) return drop(S_CAMERA, 3);
    if (!read<std::uint8_t>(actor + actor_camera_guard1)) return drop(S_CAMERA, 4);
    if (!read<std::uint8_t>(actor + actor_camera_guard2)) return drop(S_CAMERA, 5);
    if (player().actor != actor) return drop(S_CAMERA, 6);
    kept(S_CAMERA);
    std::lock_guard<std::mutex> lock(state_mutex);
    state.witness(true, actor, frame_number.load());
}
CompletionState::Capture capture(P component, std::uint16_t tag, bool inserting) {
    if (!enabled.load(std::memory_order_acquire)) return {};
    const Site s = inserting ? S_INSERT : S_REMOVE;
    seen(s);
    std::lock_guard<std::mutex> lock(state_mutex);
    const auto p = player();
    if (!p.actor) return drop(s, 1), CompletionState::Capture{};
    if (p.equipment != component) return drop(s, 2), CompletionState::Capture{};
    if (!state.can_capture(p)) return drop(s, 3), CompletionState::Capture{};
    if (!terminal(state.manager())) return drop(s, 4), CompletionState::Capture{};
    if (!no_loading_reason(p.actor)) return drop(s, 5), CompletionState::Capture{};
    kept(s);
    return state.capture(p, slot(p.storage, tag), tag);
}
void applied(const CompletionState::Capture& c, I* result, bool inserting) {
    if (!c.generation || read<I>(reinterpret_cast<P>(result), I(-1)) != 0) return;
    std::lock_guard<std::mutex> lock(state_mutex);
    const auto p = player();
    if (!(p == c.player) || !terminal(state.manager()) || !no_loading_reason(p.actor)) return;
    state.applied(c, p, slot(p.storage, c.tag), true, inserting);
}
I* insert_hook(P component, I* result, const void* item, std::uint16_t tag) {
    const auto c = capture(component, tag, true);
    I* returned = hooks().insert.original()(component, result, item, tag);
    applied(c, returned, true);
    if (ack_scope.depth > 0) ack_scope.mark(tag);
    return returned;
}
I* remove_hook(P component, I* result, std::uint16_t tag, std::uint8_t visuals) {
    const auto c = capture(component, tag, false); // copies the old record before native compaction
    I* returned = hooks().remove.original()(component, result, tag, visuals);
    applied(c, returned, false);
    if (ack_scope.depth > 0) ack_scope.mark(tag);
    return returned;
}
I* equip_ack_hook(P component, I* result, std::uint32_t arg3, const void* arg4, std::uint8_t arg5) {
    std::uint64_t cap_gen = 0;
    CompletionPlayer cap_player{};
    std::array<CompletionState::TaggedSlot, 64> before{};
    std::size_t before_count = 0;
    if (enabled.load(std::memory_order_acquire)) {
        std::lock_guard<std::mutex> lock(state_mutex);
        const auto p = player();
        if (p.equipment == component && state.can_capture(p) &&
            terminal(state.manager()) && no_loading_reason(p.actor)) {
            bool ok = false;
            before_count = all_slots(p.storage, before, ok);
            if (ok) {
                cap_gen = state.snapshot().generation;
                cap_player = p;
            }
        }
    }
    if (ack_scope.depth == 0) ack_scope.handled_count = 0;
    ++ack_scope.depth;
    struct DepthGuard {
        AckThreadScope& s;
        bool active = true;
        int pop() noexcept { active = false; return --s.depth; }
        ~DepthGuard() { if (active) --s.depth; }
    } depth_guard{ack_scope};
    I* returned = hooks().equip_ack.original()(component, result, arg3, arg4, arg5);
    const int remaining = depth_guard.pop();
    if (remaining == 0 && cap_gen && read<I>(reinterpret_cast<P>(returned), I(-1)) == 0) {
        std::lock_guard<std::mutex> lock(state_mutex);
        const auto p = player();
        if (p == cap_player && terminal(state.manager()) && no_loading_reason(p.actor)) {
            std::array<CompletionState::TaggedSlot, 64> after{};
            bool ok = false;
            const std::size_t after_count = all_slots(p.storage, after, ok);
            if (ok) {
                state.apply_slot_diff(cap_gen, p, before, before_count, after, after_count,
                                      ack_scope.handled_tags.data(), ack_scope.handled_count, true);
            }
        }
    }
    return returned;
}

template<std::size_t N> bool require(const std::uint32_t (&needed)[N], std::string& error) {
    char missing[2048]{};
    if (cdal_require(needed, static_cast<std::uint32_t>(N), missing, sizeof missing) == CDAL_OK) {
        for (auto id : needed) if (!cdal_build_supports(id, 0)) {
            error = std::string(cdal_build_name()) + ": completion layouts not checked for this executable (stored ID " + std::to_string(id) + " required)";
            return false;
        }
        return true;
    }
    error = std::string(cdal_build_name()) + ": " + missing;
    return false;
}
const cdal::hooks::Options owner{"BSX", 1000}; // same priority as the legacy BSX hooks

std::string enable_core(Loader& loader) {
    static std::once_flag once;
    static std::string error;
    std::call_once(once, [&] {
        const char* build = cdal_build_name();
        if (!completion_layout(build, cdal_build_matched() != 0, layout)) {
            error = std::string("completion layouts not checked for this executable (") + build + ")";
            return;
        }
        const std::uint32_t needed[] = {
            ids::WorldSystem::sInstance, ids::LoadingManager::QueueRequest, ids::LoadingManager::Update,
            ids::SaveGame::LoadSlot_AfterQueueCall, ids::ClientTransformSyncActorComponent::EnterFieldSuccess,
            ids::UIGamePlayControl::AfterInitPhase, ids::UIGamePlayControl::AfterClosePhase,
            ids::ClientInputActorComponent::ControlGateBranch, ids::PlayerCameraComponent::AfterApply,
            ids::ClientUserActor::ControlledActorOffset, ids::CommonEquipSlotActorComponent::StorageOffset,
            ids::UIGamePlayControl::Phase, ids::UIObject::Script, ids::UIObjectData::Parent,
            ids::ClientInputActorComponent::BlockFlags, ids::ClientInputActorComponent::PlayerInputMode,
            ids::LoadingManager::Progress, ids::LoadingManager::BlockingActorCount,
            ids::LoadingManager::ActorManager, ids::LoadingManager::TerminalState,
            ids::PlayerCameraComponent::Script,
            ids::pa::ClientUserActor::vftable, ids::pa::ClientEquipSlotActorComponent::vftable,
            ids::pa::uiCommonScript::UIGamePlayControlRootLoading::vftable,
            ids::pa::uiCommonScript::UIGamePlayControlRootDataLoading::vftable
        };
        const bool use_queue_out = cdal_build_supports(ids::LoadingManager::QueueRequestOut, 0) != 0 &&
            cdal_address(ids::LoadingManager::QueueRequestOut) != 0;
        const std::uint32_t queue_id = use_queue_out ? ids::LoadingManager::QueueRequestOut : ids::LoadingManager::QueueRequest;
        std::uint32_t resolved_needed[std::size(needed)]{};
        for (std::size_t i = 0; i < std::size(needed); ++i)
            resolved_needed[i] = i == 1 ? queue_id : needed[i];
        if (!require(resolved_needed, error)) return;
        world_global = cdal_address(ids::WorldSystem::sInstance);
        user_vt = cdal_address(ids::pa::ClientUserActor::vftable);
        equipment_vt = cdal_address(ids::pa::ClientEquipSlotActorComponent::vftable);
        loading_root_vt = cdal_address(ids::pa::uiCommonScript::UIGamePlayControlRootLoading::vftable);
        data_loading_root_vt = cdal_address(ids::pa::uiCommonScript::UIGamePlayControlRootDataLoading::vftable);
        if (cdal_value(ids::ClientUserActor::ControlledActorOffset, &controlled_offset) != CDAL_OK ||
            cdal_value(ids::CommonEquipSlotActorComponent::StorageOffset, &storage_offset) != CDAL_OK) {
            error = cdal_last_error();
            return;
        }
        const auto opt_addr = [](std::uint32_t id, P& out) -> bool {
            if (!cdal_build_supports(id, 0)) return false;
            const P a = cdal_address(id);
            if (!a) return false;
            out = a;
            return true;
        };
        const auto opt_off = [](std::uint32_t id, P& out) -> bool {
            std::uint64_t v{};
            if (!cdal_build_supports(id, 0) || cdal_value(id, &v) != CDAL_OK || v > 0x10000u) return false;
            out = static_cast<P>(v);
            return true;
        };
        has_ownership_ids =
            opt_addr(ids::pa::ClientActorManager::vftable, actor_mgr_vt) &&
            opt_addr(ids::pa::ClientChildOnlyInGameActor::vftable, child_actor_vt) &&
            opt_addr(ids::pa::ClientNormalInGameActor::vftable, normal_actor_vt) &&
            opt_off(ids::WorldSystem::ActorManager, off_world_actor_mgr) &&
            opt_off(ids::ClientActorManager::ControlledActor, off_mgr_local_actor);
        has_actor_control_token = opt_off(ids::Actor::ControlToken, off_actor_control_token);
        has_diag_key = opt_off(ids::Actor::Key, off_actor_key);
        has_diag_char_row =
            opt_off(ids::ActorComponents::Status, off_comp_status) &&
            opt_off(ids::CommonStatusActorComponent::CharacterInfoRow, off_status_char_row);
        has_diag_tsync =
            opt_off(ids::ActorComponents::TransformSync, off_comp_tsync) &&
            opt_addr(ids::pa::ClientTransformSyncActorComponent::vftable, tsync_vt) &&
            opt_off(ids::ClientTransformSyncActorComponent::Owner, off_tsync_owner) &&
            opt_off(ids::CommonTransformSyncActorComponent::TransformSnapshot, off_tsync_snapshot) &&
            opt_off(ids::TransformSnapshot::RelativeFrame, off_snapshot_relative) &&
            off_snapshot_relative >= sizeof(bsx::lua::PositionPackedTransform) &&
            off_snapshot_relative <= 0x78 - sizeof(bsx::lua::PositionPackedTransform) &&
            (off_snapshot_relative % alignof(float)) == 0;
        auto& h = hooks();
        h.queue = cdal::hooks::MidHook::create(queue_id, use_queue_out ? queue_out_hook : queue_hook, owner, &error);
        if (h.queue &&
            h.tick.install(ids::LoadingManager::Update, tick_hook, owner, &error)) {
            struct Mid { std::uint32_t id; cdal::hooks::MidHook* hook; void (*fn)(cdal_context&); };
            const Mid mids[] = {
                {ids::SaveGame::LoadSlot_AfterQueueCall, &h.save_queued, after_save_queue},
                {ids::ClientTransformSyncActorComponent::EnterFieldSuccess, &h.field_success, field_success},
                {ids::UIGamePlayControl::AfterInitPhase, &h.ui_open, ui_open},
                {ids::UIGamePlayControl::AfterClosePhase, &h.ui_closed, ui_closed},
                {ids::ClientInputActorComponent::ControlGateBranch, &h.input, input_gate},
                {ids::PlayerCameraComponent::AfterApply, &h.camera, camera_applied}
            };
            bool all = true;
            for (const auto& m : mids) {
                *m.hook = cdal::hooks::MidHook::create(m.id, m.fn, owner, &error);
                if (!*m.hook) { all = false; break; }
            }
            if (all) {
                event_loader = &loader;
                enabled.store(true, std::memory_order_release);
                return;
            }
        }
        h.reset_core(); // roll back a partial install; legacy events remain independent
        if (error.empty()) error = "could not install completion observers";
        error = std::string(build) + ": " + error;
    });
    return error;
}
} // namespace

std::string enable_completion(std::uint32_t event, Loader& loader) {
    if (event == BSX_EVENT_WORLD_READY && !world_requested)
        return "switched off in bsx.ini ([BSX] WorldReady=0)";
    std::string error = enable_core(loader);
    if (!error.empty()) return error;
    if (event == BSX_EVENT_WORLD_READY) {
        static std::once_flag once;
        static std::string world_error;
        std::call_once(once, [&] {
            const std::uint32_t needed[] = {ids::LoadingRequest::Stage, ids::LoadingManager::CompletionProperty,
                ids::LoadingManager::CompletionPropertyValue};
            if (!require(needed, world_error)) return;
            std::uint64_t offset{}, property_offset{};
            completion_property = cdal_address(ids::LoadingManager::CompletionProperty);
            if (cdal_value(ids::LoadingRequest::Stage, &offset) != CDAL_OK || offset > 0x10000 ||
                cdal_value(ids::LoadingManager::CompletionPropertyValue, &property_offset) != CDAL_OK ||
                property_offset > 0x10000 || !completion_property ||
                completion_property > (std::numeric_limits<P>::max)() - property_offset) {
                world_error = std::string(cdal_build_name()) + ": WORLD_READY selector/property lookup failed";
                return;
            }
            world_request_stage = static_cast<P>(offset);
            completion_property_value = static_cast<P>(property_offset);
            world_enabled.store(true, std::memory_order_release);
        });
        return world_error;
    }
    if (event == BSX_EVENT_EQUIP_APPLIED || event == BSX_EVENT_UNEQUIP_APPLIED) {
        static std::once_flag filter_once;
        std::call_once(filter_once, [&] {
            const auto filter_error = player_filter().initialize();
            if (!filter_error.empty()) loader.log(nullptr, BSX_LOG_WARN,
                "player comparison unavailable; completion flags remain UNKNOWN: " + filter_error);
        });
    }
    auto& h = hooks();
    if (event == BSX_EVENT_EQUIP_APPLIED && !h.insert) {
        const std::uint32_t needed[] = {ids::CommonEquipSlotActorComponent::InsertSlot};
        if (!require(needed, error) || !h.insert.install(needed[0], insert_hook, owner, &error)) return error;
    }
    if (event == BSX_EVENT_UNEQUIP_APPLIED && !h.remove) {
        const std::uint32_t needed[] = {ids::ClientEquipSlotActorComponent::RemoveSlot};
        if (!require(needed, error) || !h.remove.install(needed[0], remove_hook, owner, &error)) return error;
    }
    if ((event == BSX_EVENT_EQUIP_APPLIED || event == BSX_EVENT_UNEQUIP_APPLIED) && !h.equip_ack &&
        cdal_build_supports(ids::ClientEquipSlotActorComponent::EquipAck, 0)) {
        const std::uint32_t needed[] = {ids::ClientEquipSlotActorComponent::EquipAck};
        if (!require(needed, error) || !h.equip_ack.install(needed[0], equip_ack_hook, owner, &error)) {
            if (event == BSX_EVENT_EQUIP_APPLIED) h.insert.reset();
            if (event == BSX_EVENT_UNEQUIP_APPLIED) h.remove.reset();
            return error;
        }
    }
    return "";
}

namespace {
void trace_line(std::uint64_t frame, const CompletionPlayer& p, const OwnershipProof& proof,
                const char* blocker, const char* dispatched) {
    // Bounded, change-driven completion diagnostics without raw pointers, save keys, or account IDs.
    static std::string last_signature;
    CompletionState::Snapshot s;
    bool native_terminal{}, native_world_terminal{}, reasons_clear{};
    P local{};
    {
        std::lock_guard<std::mutex> lock(state_mutex);
        s = state.snapshot();
        native_terminal = terminal(s.manager);
        native_world_terminal = world_enabled.load(std::memory_order_acquire) && world_terminal(s.manager);
        local = local_actor(s.manager);
    }
    reasons_clear = p.actor && no_loading_reason(p.actor);
    const bool split_on = split_world_ready_enabled.load(std::memory_order_acquire);
    const std::uint8_t progress = s.manager ? read<std::uint8_t>(s.manager + layout.loading_progress, 0xFF) : 0xFF;
    const std::uint32_t blocks = s.manager ? read<std::uint32_t>(s.manager + layout.loading_blocks, UINT32_MAX) : UINT32_MAX;
    const bool input_fresh = s.input_actor && p.actor && s.input_actor == p.actor &&
        (s.input_frame == frame || (frame && s.input_frame == frame - 1));
    const bool camera_fresh = s.camera_actor && p.actor && s.camera_actor == p.actor &&
        (s.camera_frame == frame || (frame && s.camera_frame == frame - 1));
    const char* mgr_state = !proof.mgr_known ? "unknown" : (proof.mgr_match ? "same" : "diff");
    const char* actor_rel = (!local || !p.actor) ? "unknown" : (local == p.actor ? "same" : "split");
    const char* owner_state = (!local || !p.actor) ? "unknown" :
        (proof.verified ? "verified" : (local != p.actor ? "split_unverified" : "unverified"));
    const char* field_state = !s.field_actor ? "none" :
        (local && s.field_actor == local) ? "local" :
        (p.actor && s.field_actor == p.actor) ? "focused" : "other";
    const auto local_info = read_diag_actor(local);
    const auto focused_info = read_diag_actor(p.actor);

    char sig[512];
    std::snprintf(sig, sizeof sig,
        "%llu|%u|%d|%d|%d|%d|%02X|%u|%s|%s|%s|%s|%d|%d|%zu|%d|%d|%d|%s|%s|%u|%u|%u|%u",
        static_cast<unsigned long long>(s.generation), unsigned(s.world_stage),
        s.save_pending ? 1 : 0, s.world_save ? 1 : 0,
        native_terminal ? 1 : 0, native_world_terminal ? 1 : 0,
        unsigned(progress), blocks,
        mgr_state, actor_rel, owner_state, field_state,
        input_fresh ? 1 : 0, camera_fresh ? 1 : 0,
        s.open_ui, reasons_clear ? 1 : 0, s.fault ? 1 : 0,
        split_on ? 1 : 0, blocker ? blocker : "unknown", dispatched ? dispatched : "none",
        local_info.has_key ? local_info.key : 0u,
        local_info.has_row ? unsigned(local_info.row) : 0xFFFFu,
        focused_info.has_key ? focused_info.key : 0u,
        focused_info.has_row ? unsigned(focused_info.row) : 0xFFFFu);
    const bool has_dispatch = dispatched && std::strcmp(dispatched, "none") != 0;
    if (!has_dispatch && last_signature == sig) return;
    last_signature = sig;

    auto fmt_u32 = [](bool ok, std::uint32_t v, char (&buf)[24]) -> const char* {
        if (!ok) return "unknown";
        std::snprintf(buf, sizeof buf, "%u", v);
        return buf;
    };
    auto fmt_u16 = [](bool ok, std::uint16_t v, char (&buf)[24]) -> const char* {
        if (!ok) return "unknown";
        std::snprintf(buf, sizeof buf, "%u", unsigned(v));
        return buf;
    };
    auto fmt_xyz = [](bool ok, const double (&v)[3], char (&buf)[64]) -> const char* {
        if (!ok) return "unknown";
        std::snprintf(buf, sizeof buf, "%.1f,%.1f,%.1f", v[0], v[1], v[2]);
        return buf;
    };
    char lk[24]{}, lr[24]{}, lx[64]{}, fk[24]{}, fr[24]{}, fx[64]{}, stage_buf[16]{};
    const char* stage_str = "unknown";
    if (s.world_stage != 0xFF) {
        std::snprintf(stage_buf, sizeof stage_buf, "%u", unsigned(s.world_stage));
        stage_str = stage_buf;
    }
    const char* tok_state = proof.focused_token_eq_user < 0 ? "unknown" :
        (proof.focused_token_eq_user ? "match" : "diff");
    char line[1024];
    int n = std::snprintf(line, sizeof line,
        "completion trace frame=%llu gen=%llu stage=%s path=%s save_pending=%d "
        "progress=0x%02X blocks=%u terminal=%d/%d world_terminal=%d ui_open=%zu reasons_clear=%d fault=%d "
        "mgr=%s actors=%s user_owner=%s focused_token=%s field=%s split_gate=%s "
        "local(key=%s row=%s xyz=%s) focused(key=%s row=%s xyz=%s) "
        "input_fresh=%d camera_fresh=%d blocker=%s dispatched=%s |",
        static_cast<unsigned long long>(frame), static_cast<unsigned long long>(s.generation),
        stage_str,
        s.world_save ? "save" : "non_save", s.save_pending ? 1 : 0,
        unsigned(progress), blocks, s.terminal ? 1 : 0, native_terminal ? 1 : 0,
        native_world_terminal ? 1 : 0, s.open_ui, reasons_clear ? 1 : 0, s.fault ? 1 : 0,
        mgr_state, actor_rel, owner_state, tok_state, field_state, split_on ? "on" : "off",
        fmt_u32(local_info.has_key, local_info.key, lk),
        fmt_u16(local_info.has_row, local_info.row, lr),
        fmt_xyz(local_info.has_xyz, local_info.xyz, lx),
        fmt_u32(focused_info.has_key, focused_info.key, fk),
        fmt_u16(focused_info.has_row, focused_info.row, fr),
        fmt_xyz(focused_info.has_xyz, focused_info.xyz, fx),
        input_fresh ? 1 : 0, camera_fresh ? 1 : 0,
        blocker ? blocker : "unknown", dispatched ? dispatched : "none");
    for (int i = 0; i < S_COUNT && n > 0 && n < static_cast<int>(sizeof line); ++i)
        n += std::snprintf(line + n, sizeof line - n, " %s=%llu/%llu(drop=%X)", site_names[i],
            static_cast<unsigned long long>(site_trace[i].calls.load()),
            static_cast<unsigned long long>(site_trace[i].kept.load()), site_trace[i].dropped.load());
    event_loader->log(nullptr, BSX_LOG_INFO, line);
}
} // namespace

void set_completion_trace(bool on) { trace_on.store(on, std::memory_order_release); }
void set_world_ready(bool on) { world_requested = on; }
void set_split_actor_world_ready(bool on) { split_world_ready_enabled.store(on, std::memory_order_release); }

void completion_frame(std::uint64_t frame) {
    frame_number.store(frame);
    if (!enabled.load(std::memory_order_acquire)) return;
    CompletionState::Batch batch;
    bsx_world_ready_event world{};
    CompletionPlayer p;
    OwnershipProof proof{};
    bool fault{}, world_save_timeout{}, world_used_split{};
    const char* blocker = "none";
    const bool split_on = split_world_ready_enabled.load(std::memory_order_acquire);
    const bool tracing = trace_on.load(std::memory_order_relaxed);
    {
        std::lock_guard<std::mutex> lock(state_mutex);
        p = player();
        const P local = local_actor(state.manager());
        const bool reasons_ok = p.actor && no_loading_reason(p.actor);
        const bool need_proof = tracing || (split_on && local && p.actor && local != p.actor);
        if (need_proof) proof = verify_local_user_ownership(state.manager(), p);
        batch = state.frame(p, local, terminal(state.manager()), reasons_ok, frame);
        if (world_enabled.load(std::memory_order_acquire)) {
            const bool wt = world_terminal(state.manager());
            const bool allow_split = split_on && proof.verified && local != 0 && p.actor != 0 && local != p.actor;
            if (tracing) blocker = state.world_ready_blocker(p, local, wt, reasons_ok, frame, split_on, proof.verified);
            world = state.world_frame(p, local, wt, reasons_ok, frame, allow_split);
            world_used_split = world.struct_size != 0 && !world.follows_save && allow_split;
        }
        fault = state.report_fault();
        world_save_timeout = state.report_world_save_timeout();
    }
    if (fault) event_loader->log(nullptr, BSX_LOG_ERROR,
        "completion events stopped: unreadable UI or observation capacity exceeded");
    if (world_save_timeout) event_loader->log(nullptr, BSX_LOG_WARN,
        "WORLD_READY gave up: readiness was not established within 120 frames after SAVE_LOADED");
    const auto current = [&](std::uint64_t generation, CompletionPlayer expected) {
        std::lock_guard<std::mutex> lock(state_mutex);
        return player() == expected && terminal(state.manager()) && no_loading_reason(expected.actor) &&
               state.current(generation, expected);
    };
    const char* dispatched = "none";
    if (batch.saved && current(batch.save.generation, p)) {
        event_loader->send(BSX_EVENT_SAVE_LOADED, &batch.save);
        dispatched = "save_loaded";
        if (event_loader->event_enabled(BSX_EVENT_SAVE_LOADED)) {
            std::lock_guard<std::mutex> lock(state_mutex);
            state.save_dispatched(batch.save.generation, p, frame);
        }
    }
    for (std::size_t i = 0; i < batch.count; ++i) {
        auto& q = batch.equipment[i];
        if (!current(q.data.generation, q.player)) break; // a previous callback may start another load
        q.data.player_flags = player_filter().flags(q.data.actor);
        event_loader->send(q.event, &q.data);
    }
    bool send_world = false;
    if (world.struct_size && current(world.generation, p) &&
        read<std::uint8_t>(completion_property + completion_property_value) == 1) {
        if (!world_used_split) {
            send_world = true;
        } else {
            std::lock_guard<std::mutex> lock(state_mutex);
            const auto recheck = verify_local_user_ownership(state.manager(), p);
            send_world = recheck.verified && recheck.local != 0 && recheck.local != p.actor;
        }
    }
    using Decision=focus_ready::Gate::Result;
    auto choice=Decision::normal;
    if (send_world) {
        std::lock_guard<std::mutex> lock(state_mutex);
        auto& signal=focus_ready::signal();
        if (!state.current(world.generation,p)) send_world=false;
        else if (focus_gate.save || (world.follows_save && signal.armed==world.generation)) {
            const auto checked=verify_local_user_ownership(state.manager(),p);
            const auto local=checked.verified && checked.focused_token_eq_user==1 ? checked.local : P{};
            const auto primary=read_diag_actor(local,false);
            const auto active=local==p.actor ? primary : read_diag_actor(p.actor,false);
            const bool eligible=split_on && has_actor_control_token && checked.verified &&
                primary.has_key && active.has_row && state.can_defer_save(frame);
            choice=focus_gate.consider(signal,world,state.manager(),local,primary.key,
                active.has_row ? active.row : UINT32_MAX,frame,GetTickCount64(),
                eligible,state.focus_fresh(p,frame));
            if (choice==Decision::first || choice==Decision::hold) {
                state.defer_save(frame);
                send_world=false;
                blocker="waiting_for_save_focus";
            }
        }
    }
    if (choice==Decision::first) event_loader->log(nullptr,BSX_LOG_INFO,
        "FocusReady: holding first WORLD_READY for a verified save reset");
    if (choice==Decision::released) event_loader->log(nullptr,BSX_LOG_INFO,
        "FocusReady: recovery unavailable or expired, releasing current save world");
    if (choice==Decision::restored || choice==Decision::unchanged)
        event_loader->log(nullptr,BSX_LOG_INFO,std::string("FocusReady: ")+
            (choice==Decision::restored ? "restored" : "primary retained")+
            " save_gen="+std::to_string(world.generation)+" stage=12");
    if (send_world) {
        dispatched = choice==Decision::restored ? "world_ready_recovered_save"
                   : world.follows_save ? "world_ready_save"
                   : (world_used_split ? "world_ready_split_non_save" : "world_ready_non_save");
        event_loader->send(BSX_EVENT_WORLD_READY, &world);
    }
    if (tracing) trace_line(frame, p, proof, blocker, dispatched);
}
} // namespace bsx
#else
namespace bsx {
std::string enable_completion(std::uint32_t, Loader&) { return "this BSX was built without CDAL's hook manager"; }
void set_completion_trace(bool) {}
void set_world_ready(bool) {}
void set_split_actor_world_ready(bool) {}
void completion_frame(std::uint64_t) {}
} // namespace bsx
#endif
