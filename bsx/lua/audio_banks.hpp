// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <array>
#include <cstdint>
#include <string_view>

namespace bsx::lua::audio_banks {
// Named sound effects only. Never accept a file path, raw pointer, numeric
// bank handle, pseudo-event name or a request to unload an arbitrary bank.
inline bool sfx_name(std::string_view name) noexcept {
    if (name.size() <= 4 || name.size() > 127 || name.substr(0, 4) != "sfx_") return false;
    for (const unsigned char ch : name)
        if (!(ch >= 'a' && ch <= 'z') && !(ch >= '0' && ch <= '9') && ch != '_') return false;
    return true;
}

inline bool permitted(std::string_view event, std::string_view bank) noexcept {
    // Only the finite thunderclap, never a weather loop or a state change.
    return (event == "env_oneshot_thunder_2d_common" && bank == "env_oneshot_thunder_2d") ||
           (sfx_name(event) && sfx_name(bank));
}

// The caller serializes only these small bookkeeping operations. No locks
// or pointers into the cache survive a call into the game's audio engine.
struct BankCache {
    struct Entry {
        uint32_t id = 0;
        uint64_t retry_at = 0;
        bool pending = false, owned = false;
    };
    enum class Request { Load, Owned, Pending, Cooling, Full };
    std::array<Entry, 8> entries{};
    uint64_t epoch = 0;

    Request begin(uint32_t id, uint64_t now, uint64_t& token) noexcept {
        token = epoch;
        Entry* free = nullptr;
        for (auto& e : entries) {
            if (e.id == id) {
                if (e.owned) return Request::Owned;
                if (e.pending) return Request::Pending;
                if (now < e.retry_at) return Request::Cooling;
                free = &e;
                break;
            }
            if (!free && !e.pending && !e.owned && now >= e.retry_at) free = &e;
        }
        if (!free) return Request::Full;
        *free = {id, now + 15000, true, false};
        return Request::Load;
    }

    bool complete(uint32_t id, uint64_t token, bool acquired) noexcept {
        if (token != epoch) return false;
        for (auto& e : entries) {
            if (e.id != id || !e.pending) continue;
            e.pending = false;
            e.owned = acquired;
            return true;
        }
        return false;
    }

    auto reset() noexcept {
        auto prior = entries;
        entries = {};
        ++epoch;
        return prior;
    }
};
} // namespace bsx::lua::audio_banks
