// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <bsx/bsx.h>
#include <atomic>
#include <cstdint>

namespace bsx::focus_ready {
// Private to this paired build. No plugin callbacks, borrowed game pointers or save data.
inline constexpr char service[]="BSX.Private.FocusReady/1";
struct Signal {
    std::uint32_t size=sizeof(Signal);
    std::atomic<std::uint64_t> armed{}, offered{}, fresh_frame{}, accepted{}, transfer{};
    std::atomic<std::uint32_t> primary{}, row{};
    void clear() {
        armed=0; accepted=0; transfer=0; offered=0; fresh_frame=0;
    }
    void arm(std::uint64_t gen, std::uint32_t key, std::uint32_t target) {
        clear(); primary=key; row=target; armed=gen;
    }
};
inline Signal& signal() { static Signal s; return s; }

// FRAME only under the completion lock. Store identities for comparison only.
// Normal saves, native switches and travel bypass this unless a specific save
// reset was proven by the recovery plugin at SAVE_LOADED.
struct Gate {
    std::uint64_t save{}, start{};
    std::uintptr_t manager{}, primary_actor{};
    std::uint32_t primary_key{}, desired{};
    enum class Result { normal, first, hold, released, restored, unchanged };
    Result consider(Signal& s, bsx_world_ready_event& e, std::uintptr_t mgr,
                    std::uintptr_t local, std::uint32_t local_key, std::uint32_t row,
                    std::uint64_t frame, std::uint64_t now, bool eligible, bool fresh) {
        const auto gen=e.generation;
        const auto actor=reinterpret_cast<std::uintptr_t>(e.actor);
        if (!save && e.follows_save && e.requested_stage==3 && gen && mgr && actor &&
            local==actor && local_key && row==0 && s.armed==gen && s.primary==local_key &&
            (s.row==3 || s.row==5) && eligible) {
            save=gen; start=now; manager=mgr; primary_actor=local;
            primary_key=local_key; desired=s.row;
            s.offered=gen;
            s.fresh_frame=fresh ? frame : 0;
            return Result::first;
        }
        if (!save) return Result::normal;
        const bool same=manager==mgr && primary_actor==local && primary_key==local_key;
        if (gen==save && e.follows_save && e.requested_stage==3 && local==actor &&
            row==0 && same && s.armed==save && eligible && now-start<2000) {
            s.fresh_frame=fresh ? frame : 0;
            return Result::hold;
        }
        const auto saved=save;
        const bool matched=same && gen==save+1 && !e.follows_save && e.requested_stage==12 &&
            s.armed==save && s.accepted==save && s.transfer==save && now-start<30000;
        const bool restored=matched && actor && local!=actor && row==desired;
        *this={};
        s.offered=0; s.fresh_frame=0;
        if (restored || (matched && actor==local && row==0)) {
            // Keep the save correlation for CoSave and scripts. The actor and
            // stage come only from the independently qualified transfer edge.
            e.generation=saved;
            e.follows_save=1;
            return restored ? Result::restored : Result::unchanged;
        }
        return gen==saved ? Result::released : Result::normal;
    }
};
} // namespace bsx::focus_ready
