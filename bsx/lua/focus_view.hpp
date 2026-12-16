// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <cmath>

namespace bsx::lua::focus_view {
struct CapturedActor {
    std::uintptr_t address = 0;
    uint32_t key = 0;
    uint8_t controlled = 0;
    uint8_t has_dead = 0;
    uint8_t dead = 0;
    uint8_t has_position = 0;
    double position[3]{};
    uint8_t has_yaw = 0;
    double yaw_deg = 0.0;
    uint8_t has_char_row = 0;
    uint16_t char_row = 0;
    uint8_t has_faction = 0;
    uint16_t faction = 0;
    uint8_t kind = 0;
};

struct CapturedFocusedPlayer {
    CapturedActor detail{};
    uint8_t valid = 0;
    uint8_t fail_code = 0; // 1=no_ids, 2=mgr_vtable, 3=user_owner, 4=actor_class, 5=equip, 6=key, 7=status, 8=transform, 9=changed
    uint8_t kind = 0;      // 1=normal, 2=child
    uint8_t split = 0;
    uint8_t has_yaw = 0;
    uint16_t char_row = 0;
    uint32_t key = 0;
    std::uintptr_t primary = 0;
    std::uintptr_t user = 0;
    std::uintptr_t actor = 0;
    double position[3]{};
    double yaw_deg = 0.0;
};

struct CaptureBuffer {
    uint64_t sequence = 0;
    uint64_t tick_ms = 0;
    std::uintptr_t manager = 0;
    std::uintptr_t controlled = 0;
    uint32_t controlled_key = 0;
    uint32_t total_count = 0;
    uint32_t copied_count = 0;
    CapturedFocusedPlayer focused{};
    CapturedActor actors[256]{};
};

// Only called on a local copy. Promote before applying the caller's row limit.
// The focused actor can be outside the bounded list near the primary child.
inline bool select(CaptureBuffer& view) noexcept {
    const auto& f = view.focused;
    if (!f.valid || !f.primary || !f.actor || f.primary != view.controlled ||
        !f.key || f.key == UINT32_MAX || f.char_row == UINT16_MAX ||
        !view.controlled_key || view.controlled_key == UINT32_MAX ||
        (f.actor != f.primary) != bool(f.split) || (f.key != view.controlled_key) != bool(f.split) ||
        f.detail.address != f.actor || f.detail.key != f.key ||
        !f.detail.has_char_row || f.detail.char_row != f.char_row ||
        view.copied_count > std::size(view.actors)) return false;
    for (double p : f.position) if (!std::isfinite(p)) return false;
    auto first = view.actors;
    auto end = first + view.copied_count;
    auto found = end;
    for (auto it = first; it != end; ++it) {
        if (it->address == f.actor || it->key == f.key) {
            if (found != end || it->address != f.actor || it->key != f.key ||
                (it->has_char_row && it->char_row != f.char_row)) return false;
            found = it;
        }
    }
    if (found == end) {
        if (view.copied_count < std::size(view.actors)) ++view.copied_count;
        else --found;
        view.total_count = (std::max)(view.total_count, view.copied_count);
    }
    std::move_backward(first, found, found + 1);
    auto& player = *first;
    player = f.detail;
    player.controlled = 1;
    player.kind = f.kind;
    player.has_position = 1;
    std::copy_n(f.position, 3, player.position);
    player.has_yaw = f.has_yaw;
    player.yaw_deg = f.yaw_deg;
    view.controlled = f.actor;
    view.controlled_key = f.key;
    for (uint32_t i=1; i<view.copied_count; ++i) view.actors[i].controlled = 0;
    return true;
}
} // namespace bsx::lua::focus_view
