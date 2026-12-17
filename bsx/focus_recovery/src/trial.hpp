// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <cstdint>
#include <string_view>

namespace focus {
using U = std::uint32_t;
using Q = std::uint64_t;
constexpr U phaseCheck = 16, stageSave = 3, stageTransfer = 12;
// Exact image match plus offline review of the transfer ABI and unnumbered fields.
// A successful ID lookup or a general BSX sign-off alone is insufficient.
constexpr bool reviewedLayout(bool exact, std::string_view build) {
    return exact && (build == "1.0.0.4014" || build == "1.0.0.4090");
}
struct Choice {
    U row{}, definition{};
    const char* name{};
};
constexpr Choice playable(U row) {
    if (row==3) return {3,4,"Damiane"};
    if (row==5) return {5,6,"Oongka"};
    return {};
}
struct Sample {
    U stage{}, phase{}, blocks{}, primary{}, focus{}, row{}, target{}, decision{}, repeat{}, extra{}, pending{};
    bool kliff() const { return primary && primary == focus && !row; }
    bool split() const { return primary && focus && primary != focus && playable(row).definition; }
    bool operator==(const Sample&) const = default;
};
struct Trial {
    enum Mode { idle, loading, loaded, settling, sent, verify };
    Mode mode = idle;
    bool observed{}, response{}, fallback{}, invalid{}, transferStage{}, gotSaveRequest{}, prefaced{};
    std::uintptr_t startupManager{}, titleRoot{};
    U titleThread{};
    bool titleQueued{};
    bool beforePublic{};
    U titleTicks{}, saveStageTicks{};
    Choice desired{};
    U slot{}, primary{}, previous{}, stable{};
    Q since{}, gen{}, key{}, requests{}, nextCheck{}, lastSequence{};
    void begin(U number, Q now, Q loadKey, Q calls) {
        *this = {};
        mode = loading; slot = number; since = now; key = loadKey; requests = calls;
    }
    // PF-068: RootTitle::Tick can overlap the startup 2 -> 6 -> 3 sequence.
    // These identities are compared only, never dereferenced or used as actor evidence.
    bool requestStage(U next, U priorStage, std::uintptr_t manager, Q now) {
        if (mode!=loading || gotSaveRequest || timedOut(now)) return false;
        if (next==6 || next==8) {
            if (prefaced) return false;
            prefaced=true;
            if (next==6 && priorStage==2) startupManager=manager;
            return true;
        }
        if (next!=stageSave || (startupManager && (priorStage!=6 || manager!=startupManager)) ||
            (titleThread && (!titleQueued || !titleTicks))) return false;
        gotSaveRequest=true;
        return true;
    }
    bool overlapsTitle(std::uintptr_t root, Q now, Q count, const Sample& current) {
        if (mode!=loading || !startupManager || !root || (titleRoot && titleRoot!=root) ||
            timedOut(now) || count!=requests || observed || invalid) return false;
        // PF-068: title callbacks can continue during a slow save stage. Only
        // tolerate the same loading sequence before its character decision.
        // A different request, an actual title stage, a finished load or the
        // overall load deadline still clears it. A tick cannot request recovery.
        if (gotSaveRequest) {
            if ((current.stage && current.stage!=stageSave && current.stage!=4) ||
                current.phase>=phaseCheck) return false;
            ++saveStageTicks;
        }
        titleRoot=root;
        ++titleTicks;
        return true;
    }
    void sample(const Sample& s, bool entering) {
        if (mode != loading || invalid) return;
        if (s.stage != stageSave) {
            if (observed) invalid = true;
            return;
        }
        // Only a verified requested non-primary *in the new save's load* can seed a restore.
        if (!observed) {
            if (s.phase==phaseCheck && s.split() && s.target==s.row && !s.decision && !s.repeat) {
                observed=true; primary=s.primary; previous=s.focus; desired=playable(s.row);
            }
            return;
        }
        if (s.primary!=primary) { invalid=true; return; }
        if (fallback) {
            if (!s.kliff() || s.target!=0 || s.repeat || s.phase<10) invalid=true;
            return;
        }
        if (s.phase==phaseCheck && s.split() && s.focus==previous && s.row==desired.row) {
            if (s.target==desired.row && !s.decision && !s.repeat && !response) return;
            if (entering && !s.target && s.decision==1 && s.repeat==1 && s.extra==1 && !s.pending) {
                response=true;
                return;
            }
        }
        if (response && !entering && s.kliff() && !s.target && s.decision==1 && !s.repeat &&
            s.extra==1 && !s.pending && s.phase>=10 && s.phase<=13) {
            fallback=true;
            return;
        }
        invalid=true;
    }
    bool complete(U number, Q loadKey, Q generation, U activeKey, Q calls) {
        if (mode != loading || slot==UINT32_MAX || number != slot || loadKey != key || !generation ||
            (titleThread && (!titleQueued || !gotSaveRequest || !titleTicks)) ||
            !observed || !response || !fallback || invalid || activeKey != primary ||
            calls != requests) return false;
        mode = loaded; gen = generation;
        return true;
    }
    bool ready(Q generation, U stage, bool save, Q now) {
        if (mode == loaded && generation == gen && stage == stageSave && save) {
            mode = settling; since = now; nextCheck = now + 2000;
            return true;
        }
        if (mode == sent && transferStage && generation > gen && stage == stageTransfer && !save) {
            mode = verify; since = now; nextCheck = now + 500;
            return true;
        }
        return false;
    }
    bool timedOut(Q now) const {
        return mode != idle && now - since > (mode == settling || mode == verify ? 9000u :
                                            mode == sent ? 30000u : 120000u);
    }
    bool canSend(Q now, Q calls, const Sample& s, U terminal, Q sequence) {
        if (mode != settling || now < nextCheck || timedOut(now) || calls != requests ||
            s.stage != stageSave || s.phase != terminal || s.blocks || !s.kliff() ||
            s.primary != primary || !sequence || sequence == lastSequence) return false;
        nextCheck = now + 220;
        lastSequence = sequence;
        if (++stable < 3) return false;
        mode = sent; since = now; // consume before the native call can issue LOAD_REQUEST
        return true;
    }
};
}
