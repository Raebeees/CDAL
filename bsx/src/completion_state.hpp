// Completion correlation, independent of native memory and hooks. The adapter holds its mutex
// while using this state; no plugin code is called with that mutex held.
// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once

#include <bsx/bsx.h>
#include <cdal/ids.h>
#include <cdal/hooks.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>

namespace bsx {

// Layout values come only from stored build data; register shapes have byte witnesses.
struct CompletionLayout {
    std::uintptr_t ui_phase, ui_script, ui_parent, input_flags;
    std::uint8_t input_mode; // BL value at the gate when the game reads player input
    bool legacy_ui, camera_on_stack;
    // LoadingManager progress byte, blocking-actor count and actor manager; the progress value
    // Update writes when loading is done (0x18 up to 3576, 0x19 on 3663); the camera script slot.
    std::uintptr_t loading_progress, loading_blocks, loading_actor_manager, camera_script;
    std::uint8_t loading_terminal;
};
inline bool completion_layout(const char*, bool matched, CompletionLayout& layout,
    decltype(&cdal_value) value = cdal_value, decltype(&cdal_address) address = cdal_address,
    decltype(&cdal_read_original) original = cdal_read_original,
    decltype(&cdal_build_supports) supports = cdal_build_supports) noexcept {
    if (!matched) return false;
    // ids[0..4] and ids[6..10] are offset IDs; ids[5] is the camera mid-site (byte witness).
    const std::uint32_t ids[]{CDAL_ID_UIGamePlayControl_Phase, CDAL_ID_UIObject_Script,
        CDAL_ID_UIObjectData_Parent, CDAL_ID_ClientInputActorComponent_BlockFlags,
        CDAL_ID_ClientInputActorComponent_PlayerInputMode, CDAL_ID_PlayerCameraComponent_AfterApply,
        CDAL_ID_LoadingManager_Progress, CDAL_ID_LoadingManager_BlockingActorCount,
        CDAL_ID_LoadingManager_ActorManager, CDAL_ID_PlayerCameraComponent_Script,
        CDAL_ID_LoadingManager_TerminalState};
    for (auto id : ids) if (!supports(id, 0)) return false;
    constexpr unsigned count = sizeof ids / sizeof *ids;
    std::uint64_t offsets[count]{};
    for (unsigned i = 0; i < count; ++i) {
        if (i == 5) continue;
        const bool byte = i == 4 || i == 10; // mode and terminal state are u8 constants
        if (value(ids[i], &offsets[i]) != CDAL_OK || offsets[i] > (byte ? 255u : 0x10000u)) return false;
    }
    unsigned char bytes[10]{};
    const auto site = address(ids[5]);
    if (!site || original(site + 1, bytes, sizeof bytes, nullptr) != CDAL_OK) return false;
    const bool stack = !std::memcmp(bytes, "\x4c\x89\x74\x24\x50\x48\x8d\x4c\x24\x50", 10) ||
                       !std::memcmp(bytes, "\x4c\x89\x6c\x24\x50\x48\x8d\x4c\x24\x50", 10);
    if (!stack && std::memcmp(bytes, "\x4c\x89\x65\xf0\x48\x8d\x4d\xf0", 8)) return false;
    const auto at = [&](unsigned i) { return static_cast<std::uintptr_t>(offsets[i]); };
    layout = {at(0), at(1), at(2), at(3), static_cast<std::uint8_t>(offsets[4]), offsets[1] == 0xD8, stack,
              at(6), at(7), at(8), at(9), static_cast<std::uint8_t>(offsets[10])};
    return true;
}

struct CompletionPlayer {
    std::uintptr_t actor{}, equipment{}, storage{};
    bool operator==(const CompletionPlayer& p) const {
        return actor == p.actor && equipment == p.equipment && storage == p.storage;
    }
};

struct CompletionSlot {
    bool readable{}, present{};
    std::uint16_t row{};
    std::uint64_t word0{};
    std::int64_t count{};
    bool valid() const { return readable && present && row != 0xFFFF && count > 0; }
    bool same_item(const CompletionSlot& other) const {
        return present == other.present &&
            (!present || (word0 == other.word0 && row == other.row && count == other.count));
    }
};

class CompletionState {
public:
    static constexpr std::uint64_t world_save_retry_frames = 120;
    struct Capture {
        std::uint64_t generation{};
        CompletionPlayer player{};
        CompletionSlot before{};
        std::uint16_t tag{};
    };
    struct Queued {
        std::uint32_t event{};
        bsx_equipment_applied_event data{};
        CompletionPlayer player{};
    };
    struct Batch {
        bool saved{};
        bsx_save_loaded_event save{};
        std::array<Queued, 128> equipment{};
        std::size_t count{};
    };

    void begin(std::uintptr_t manager, std::uintptr_t request, std::uint8_t requested_stage = 0xFF) {
        // A save load queues one follow-up request on the same manager (stage 6, then 3 on 3446),
        // sometimes after a single terminal tick with the loading UI still open. That request
        // belongs to the save, so the pending save carries over once; a later one is a new load.
        const bool carry = save_pending_ && save_followups_ && manager && manager == manager_;
        if (carry) --save_followups_;
        ++generation_;
        manager_ = manager;
        request_ = request;
        ready_ = {};
        terminal_ = false;
        save_pending_ = carry;
        field_actor_ = 0;
        input_ = camera_ = {};
        queued_ = 0;
        world_stage_ = requested_stage;
        world_save_ = carry;
        world_terminal_ = world_sent_ = world_saved_ = false;
        world_save_expired_ = false;
        world_save_player_ = {};
        // Active UI roots and any observation fault survive the generation change.
    }
    void tick(std::uintptr_t manager, bool terminal) {
        if (manager != manager_) begin(manager, 0);
        terminal_ = terminal;
        if (!terminal) {
            ready_ = {};
            input_ = camera_ = {};
            queued_ = 0;
        }
    }
    void save_queued(std::uintptr_t manager, std::uintptr_t request,
                     std::uint64_t key, std::uint32_t argument) {
        if (!request || manager != manager_ || request != request_) return;
        save_pending_ = true;
        save_followups_ = 1;
        key_ = key;
        argument_ = argument;
        world_save_ = true;
    }
    void field_success(std::uintptr_t actor) { if (actor) field_actor_ = actor; }
    void ui_open(std::uintptr_t control) {
        if (std::find(ui_.begin(), ui_.end(), control) != ui_.end()) return;
        const auto free = std::find(ui_.begin(), ui_.end(), std::uintptr_t(0));
        if (free == ui_.end()) { fault_ = true; return; }
        *free = control;
        ready_ = {};
        input_ = camera_ = {};
        queued_ = 0;
    }
    void ui_closed(std::uintptr_t control) {
        for (auto& entry : ui_) if (entry == control) entry = 0;
    }
    void witness(bool camera, std::uintptr_t actor, std::uint64_t frame) {
        if (!actor || !terminal_ || fault_ || !ui_closed()) return;
        (camera ? camera_ : input_) = {generation_, frame, actor};
    }
    Capture capture(CompletionPlayer player, CompletionSlot before, std::uint16_t tag) const {
        if (!can_capture(player)) return {};
        return {generation_, player, before, tag};
    }
    bool can_capture(CompletionPlayer player) const {
        return player.actor && ready_ == player && terminal_ && !fault_ && ui_closed();
    }
    void applied(const Capture& c, CompletionPlayer player, const CompletionSlot& after,
                 bool success, bool inserting) {
        if (!success || !c.generation || c.generation != generation_ ||
            !(player == c.player) || !can_capture(player) || !c.before.readable || !after.readable) return;
        if (inserting ? (!after.valid() || c.before.same_item(after)) : (!c.before.valid() || after.present)) return;
        if (queued_ == queue_.size()) { fault_ = true; return; }
        const auto& item = inserting ? after : c.before;
        auto& q = queue_[queued_++];
        q.event = inserting ? BSX_EVENT_EQUIP_APPLIED : BSX_EVENT_UNEQUIP_APPLIED;
        q.player = player;
        q.data = {sizeof q.data, BSX_EQUIPMENT_CAUSE_UNKNOWN, generation_,
                  reinterpret_cast<void*>(player.actor), reinterpret_cast<void*>(player.equipment),
                  c.tag, item.row, 0, item.word0, item.count, 0};
    }
    struct TaggedSlot {
        std::uint16_t tag{};
        CompletionSlot slot{};
    };
    template<std::size_t N>
    void apply_slot_diff(std::uint64_t capture_generation, CompletionPlayer player,
                         const std::array<TaggedSlot, N>& before, std::size_t before_count,
                         const std::array<TaggedSlot, N>& after, std::size_t after_count,
                         const std::array<bool, 64>& handled_tags, bool success) {
        std::array<std::uint16_t, 64> list{};
        std::size_t count = 0;
        for (std::size_t i = 0; i < handled_tags.size(); ++i)
            if (handled_tags[i]) list[count++] = static_cast<std::uint16_t>(i);
        apply_slot_diff(capture_generation, player, before, before_count, after, after_count, list.data(), count, success);
    }
    template<std::size_t N>
    void apply_slot_diff(std::uint64_t capture_generation, CompletionPlayer player,
                         const std::array<TaggedSlot, N>& before, std::size_t before_count,
                         const std::array<TaggedSlot, N>& after, std::size_t after_count,
                         const std::uint16_t* handled_tags, std::size_t handled_count, bool success) {
        if (!success || !capture_generation || capture_generation != generation_ ||
            !can_capture(player)) return;
        const auto find_slot = [](const std::array<TaggedSlot, N>& arr, std::size_t cnt, std::uint16_t tag) {
            for (std::size_t i = 0; i < cnt; ++i) if (arr[i].tag == tag) return arr[i].slot;
            CompletionSlot s;
            s.readable = true;
            return s;
        };
        std::array<std::uint16_t, N * 2> seen_tags{};
        std::size_t seen_count = 0;
        const auto add_tag = [&](std::uint16_t tag) {
            for (std::size_t i = 0; i < handled_count; ++i) if (handled_tags[i] == tag) return;
            for (std::size_t i = 0; i < seen_count; ++i) if (seen_tags[i] == tag) return;
            if (seen_count < seen_tags.size()) seen_tags[seen_count++] = tag;
        };
        for (std::size_t i = 0; i < before_count && i < N; ++i) add_tag(before[i].tag);
        for (std::size_t i = 0; i < after_count && i < N; ++i) add_tag(after[i].tag);
        for (std::size_t i = 0; i < seen_count; ++i) {
            const auto tag = seen_tags[i];
            const auto b = find_slot(before, (std::min)(before_count, N), tag);
            const auto a = find_slot(after, (std::min)(after_count, N), tag);
            if (!b.readable || !a.readable) continue;
            if (a.valid() && (!b.present || !b.same_item(a))) {
                applied({capture_generation, player, b, tag}, player, a, true, true);
            } else if (b.valid() && !a.present) {
                applied({capture_generation, player, b, tag}, player, a, true, false);
            }
        }
    }
    Batch frame(CompletionPlayer player, std::uintptr_t local_actor, bool native_terminal,
                bool reasons_clear, std::uint64_t frame_number) {
        Batch batch;
        const bool base = player.actor && terminal_ && native_terminal && reasons_clear && !fault_ && ui_closed();
        if (!base || !(ready_ == player)) ready_ = {};
        if (base && fresh(input_, player.actor, frame_number) && fresh(camera_, player.actor, frame_number) &&
            (!save_pending_ || (local_actor && field_actor_ == local_actor))) {
            ready_ = player;
            if (save_pending_) {
                batch.saved = true;
                batch.save = {sizeof batch.save, argument_, generation_, key_, reinterpret_cast<void*>(player.actor)};
                save_pending_ = false;
            }
        }
        if (can_capture(player)) {
            for (std::size_t i = 0; i < queued_; ++i)
                if (queue_[i].data.generation == generation_ && queue_[i].player == player)
                    batch.equipment[batch.count++] = queue_[i];
        }
        queued_ = 0;
        return batch;
    }
    // Separate from events 6-8: the property adds a WORLD_READY witness only.
    // begin() rearms the edge even when a new request follows a terminal tick immediately.
    void world_tick(bool terminal_with_property, std::uint64_t frame) {
        if (terminal_with_property && !world_terminal_) world_edge_frame_ = frame;
        world_terminal_ = terminal_with_property;
    }
    // Called only AFTER dispatch, outside plugin callbacks. A callback that starts a
    // replacement request must not arm WORLD_READY for the old or the new request.
    void save_dispatched(std::uint64_t generation, CompletionPlayer player, std::uint64_t frame) {
        if (generation != generation_ || !world_save_ || !can_capture(player)) return;
        world_saved_ = true;
        world_save_expired_ = false;
        world_save_frame_ = frame;
        world_save_player_ = player;
    }
    bsx_world_ready_event world_frame(CompletionPlayer player, std::uintptr_t local_actor,
                                      bool native_terminal_with_property, bool reasons_clear,
                                      std::uint64_t frame, bool verified_split_owner = false) {
        // Count FRAME boundaries even while readiness fails. Do not leave a saved
        // generation armed indefinitely or let later witnesses revive an expired one.
        if (world_saved_ && !world_sent_ && frame > world_save_frame_ &&
            frame - world_save_frame_ > world_save_retry_frames) {
            world_saved_ = false;
            world_save_expired_ = true;
        }
        // Stage 2 is the title request seen in the 3460 trace. A selector alone never
        // proves readiness. Unknown requests and late attachment cannot manufacture an event.
        if (!request_ || world_stage_ == 0xFF || world_stage_ == 2 || world_sent_ ||
            !world_terminal_ || frame <= world_edge_frame_ || !native_terminal_with_property ||
            !reasons_clear || !can_capture(player)) return {};
        if (world_save_) {
            if (!world_saved_ || frame <= world_save_frame_ || !(player == world_save_player_)) return {};
        } else {
            const bool matching_actor = local_actor == player.actor && field_actor_ == player.actor;
            const bool verified_split = verified_split_owner && local_actor != 0 &&
                local_actor != player.actor &&
                (field_actor_ == local_actor || field_actor_ == player.actor);
            if (save_pending_ || !(matching_actor || verified_split) ||
                !fresh(input_, player.actor, frame) || !fresh(camera_, player.actor, frame)) return {};
        }
        world_sent_ = true;
        return {sizeof(bsx_world_ready_event), generation_, reinterpret_cast<void*>(player.actor),
                world_stage_, world_save_ ? 1u : 0u};
    }
    bool can_defer_save(std::uint64_t frame) const {
        return world_saved_ && world_save_ && world_sent_ && frame>world_save_frame_ &&
               frame-world_save_frame_<world_save_retry_frames;
    }
    bool focus_fresh(CompletionPlayer player,std::uint64_t frame) const {
        return can_capture(player) && fresh(input_,player.actor,frame) && fresh(camera_,player.actor,frame);
    }
    void defer_save(std::uint64_t frame) {
        if (can_defer_save(frame)) world_sent_=false; // keep the original expiry
    }
    const char* world_ready_blocker(CompletionPlayer player, std::uintptr_t local_actor,
                                    bool native_terminal_with_property, bool reasons_clear,
                                    std::uint64_t frame, bool split_enabled,
                                    bool verified_split_owner) const {
        if (!request_) return "no_request";
        if (world_stage_ == 0xFF) return "unknown_stage";
        if (world_stage_ == 2) return "title_stage";
        if (world_sent_) return "already_sent";
        if (fault_) return "fault";
        if (!ui_closed()) return "ui_open";
        if (!terminal_ || !world_terminal_ || !native_terminal_with_property) return "not_terminal";
        if (frame <= world_edge_frame_) return "edge_frame";
        if (!player.actor) return "no_player";
        if (!reasons_clear) return "loading_reasons";
        if (!can_capture(player)) {
            if (!fresh(input_, player.actor, frame)) return "input_stale";
            if (!fresh(camera_, player.actor, frame)) return "camera_stale";
            if (save_pending_ && (!local_actor || field_actor_ != local_actor)) return "save_field_mismatch";
            return "not_ready";
        }
        if (world_save_) {
            if (!world_saved_) return "awaiting_save_dispatch";
            if (frame <= world_save_frame_) return "save_dispatch_frame";
            if (!(player == world_save_player_)) return "save_player_mismatch";
            return "none";
        }
        if (save_pending_) return "save_pending";
        if (!fresh(input_, player.actor, frame)) return "input_stale";
        if (!fresh(camera_, player.actor, frame)) return "camera_stale";
        if (local_actor != player.actor) {
            if (!local_actor) return "no_local_actor";
            if (!split_enabled) return "split_actor_disabled";
            if (!verified_split_owner) return "split_owner_unverified";
            if (field_actor_ != local_actor && field_actor_ != player.actor) return "split_field_mismatch";
            return "none";
        }
        if (field_actor_ != player.actor) return "field_mismatch";
        return "none";
    }
    bool report_world_save_timeout() {
        const bool expired = world_save_expired_;
        world_save_expired_ = false;
        return expired;
    }
    bool current(std::uint64_t generation, CompletionPlayer player) const {
        return generation == generation_ && can_capture(player);
    }
    std::uintptr_t manager() const { return manager_; }
    std::uint64_t generation() const { return generation_; }
    // For the CompletionTrace log only.
    struct Snapshot {
        std::uint64_t generation, input_frame, camera_frame;
        std::uintptr_t manager, request, field_actor, ready_actor, input_actor, camera_actor;
        bool terminal, save_pending, fault;
        std::size_t open_ui, queued;
        std::uint8_t world_stage;
        bool world_save, world_terminal, world_saved, world_sent;
    };
    Snapshot snapshot() const {
        return {generation_, input_.frame, camera_.frame, manager_, request_, field_actor_, ready_.actor,
                input_.actor, camera_.actor, terminal_, save_pending_, fault_,
                static_cast<std::size_t>(std::count_if(ui_.begin(), ui_.end(), [](auto p) { return p != 0; })),
                queued_, world_stage_, world_save_, world_terminal_, world_saved_, world_sent_};
    }
    void fault() { fault_ = true; }
    bool report_fault() {
        if (!fault_ || warned_) return false;
        warned_ = true;
        return true;
    }

private:
    struct Witness { std::uint64_t generation{}, frame{}; std::uintptr_t actor{}; };
    bool fresh(const Witness& w, std::uintptr_t actor, std::uint64_t frame) const {
        return w.generation == generation_ && w.actor == actor &&
            (w.frame == frame || (frame && w.frame == frame - 1));
    }
    bool ui_closed() const { return std::all_of(ui_.begin(), ui_.end(), [](auto p) { return !p; }); }
    std::uint64_t generation_{1}, key_{};
    std::uint32_t argument_{}, save_followups_{};
    std::uintptr_t manager_{}, request_{}, field_actor_{};
    CompletionPlayer ready_{};
    bool terminal_{}, save_pending_{}, fault_{}, warned_{};
    Witness input_{}, camera_{};
    std::array<std::uintptr_t, 32> ui_{};
    std::array<Queued, 128> queue_{};
    std::size_t queued_{};
    std::uint8_t world_stage_{0xFF};
    bool world_terminal_{}, world_save_{}, world_saved_{}, world_sent_{}, world_save_expired_{};
    std::uint64_t world_edge_frame_{}, world_save_frame_{};
    CompletionPlayer world_save_player_{};
};

} // namespace bsx
