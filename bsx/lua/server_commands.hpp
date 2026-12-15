// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include "host.hpp"
#include <algorithm>
#include <atomic>

namespace bsx::lua::server_commands {
constexpr uint32_t max_queued_commands = 128;

enum class CmdKind : uint8_t {
    StatAdd = 0,
    InventoryAdd = 1,
    InventoryRemove = 2,
    Teleport = 3,
    ApplyBuff = 4,
    RemoveBuff = 5,
    ClearBuffs = 6,
    AddGroggy = 7,
    SyncFallDamage = 8,
    SyncStatBonuses = 9,
    SpawnActor = 10,
    DespawnActor = 11,
    ServerTeleport = 12,
    SpawnProp = 13,
    DespawnProp = 14,
    Damage = 15,
};

struct Command {
    CmdKind kind = CmdKind::StatAdd;
    uint32_t target_key = 0;
    uint32_t stat_id = 0;
    int64_t delta = 0;
    uint16_t row = 0;
    uint16_t bucket = 0;
    int16_t slot = 0;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    bool has_yaw = false;
    float yaw_deg = 0.0f;
    uint32_t buff_duration_ms = 0;
    uint16_t skill_row = 0xFFFFu;
    uint32_t skill_level = 1;
    uint32_t buff_index = 0;
    uint32_t buff_uid = 0;
    int32_t groggy_amount = 0;
    uint16_t groggy_selector = 0xFFFFu;
    uint32_t character_key = 0;
    uint8_t ally_group = 1;
    uint8_t spawn_count = 1;
    bool pacify = false;
    uint32_t gimmick_key = 0;
    float prop_scale = 1.0f;
    char prefab_path[260]{};
    SpawnTarget spawn{};
    uint32_t source_key = 0;
    uint32_t damage_ticket = 0;
    uint64_t damage_owner = 0;
    uint64_t queued_ms = 0;
};

inline int64_t damage_delta(int64_t requested, int64_t remaining) noexcept {
    if (requested >= 0 || remaining <= 0) return 0;
    return (std::max)(requested, -remaining);
}

inline constexpr uint64_t damage_timeout_ms = 1500;
inline bool timely_damage(const Command& cmd, uint64_t now) noexcept {
    return cmd.source_key && cmd.target_key && cmd.source_key != cmd.target_key &&
        cmd.delta < 0 && now - cmd.queued_ms <= damage_timeout_ms;
}

// Only report the observed loss. ApplyStatDelta's entry hook stays muted
// for BSX mutations, including its multipliers, procs and hit/kill guesses.
inline constexpr uint8_t ability_damage_reason = 0x13;
inline bool ability_damage_event(const Command& cmd, const DamageResult& result,
                                 Wave21EventRecord& event) noexcept {
    if (result.state != DamageResult::State::Applied || result.target != cmd.target_key ||
        !cmd.source_key || !cmd.target_key || cmd.source_key == cmd.target_key ||
        result.after < 0 || result.before <= result.after) return false;
    const auto loss = static_cast<uint64_t>(result.before - result.after);
    if (loss < 500) return false; // Same half-HP display threshold as native combat_damage.
    event = {};
    event.kind = Wave21EventKind::CombatDamage;
    event.u32_a = cmd.target_key;
    event.u32_b = cmd.source_key;
    event.u32_c = 2u | 8u | ability_damage_flag; // controlled caster, server realm
    event.i32_a = static_cast<int32_t>((std::min<uint64_t>)((loss + 500) / 1000, INT32_MAX));
    event.u64_a = static_cast<uint64_t>(result.after - result.before);
    event.b1 = ability_damage_reason;
    return true;
}

// At CharacterStaticStatus::Lookup inside the server's per-actor pass, R14 is
// the status component. The game has already saved the result of Slot52 in
// the stack record. Never touch the record, extend its lifetime or borrow a
// nested caller's scope. The periodic caller comes from CDAL. A requested
// pass must instead return to our own call AND match its exact saved arguments.
extern "C" uint32_t* bsx_lua_damage_pass(std::uintptr_t status, uint32_t* out,
                                          uint64_t now, std::uintptr_t function);
extern "C" unsigned char bsx_lua_damage_resume;

struct RequestedPass {
    std::uintptr_t actor = 0, status = 0;
    uint64_t now = 0;
    uint32_t out = UINT32_MAX;
};

struct DamagePass {
    std::uintptr_t lookup_return = 0, worker_return = 0, status_vt = 0;
    template<class Read>
    bool match(std::uintptr_t sp, std::uintptr_t bp, std::uintptr_t status,
               std::uintptr_t& actor, Read read, const RequestedPass* request = nullptr) const noexcept {
        constexpr auto frame_gap = 0x108u, worker_offset = 0x68u, record_offset = 0x60u;
        constexpr auto component_offset = 0x10u, timestamp_offset = 0x18u, active_offset = 0x4cu;
        if (!lookup_return || !worker_return || !status_vt || !status || !sp ||
            bp <= sp || bp - sp != frame_gap) return false;
        const auto record = bp - record_offset;
        std::uintptr_t caller = 0, parent = 0, component = 0, vt = 0;
        uint64_t time = 0;
        uint8_t active = 0;
        if (!read(sp, caller) || caller != lookup_return || !read(bp + worker_offset, parent)) return false;
        if (request) {
            constexpr auto out_slot = 0x78u, clock_slot = 0x80u, elapsed_slot = 0x88u;
            std::uintptr_t out = 0;
            uint64_t now = 0, elapsed = 0;
            if (parent != reinterpret_cast<std::uintptr_t>(&bsx_lua_damage_resume) ||
                status != request->status || !read(bp + out_slot, out) ||
                out != reinterpret_cast<std::uintptr_t>(&request->out) ||
                !read(bp + clock_slot, now) || now != request->now ||
                !read(bp + elapsed_slot, elapsed) || elapsed != 0) return false;
        } else if (parent != worker_return) return false;
        return read(record + active_offset, active) && active == 1 &&
               read(record + component_offset, component) && component == status &&
               read(record + timestamp_offset, time) && !time &&
               read(status, vt) && vt == status_vt && read(record, actor) && actor &&
               (!request || actor == request->actor);
    }
};

// All accesses use the existing queue lock. Receipts belong to one script load.
// Reset invalidates even an in-flight reply without recycling its ticket.
class DamageHistory {
    struct Slot {
        uint64_t owner = 0;
        uint32_t ticket = 0;
        DamageResult result{};
        uint64_t queued_ms = 0;
        uint32_t source = 0;
        int64_t delta = 0;
        bool armed = false;
    };
    std::array<Slot, 2 * max_queued_commands> slots{};
    uint32_t serial = 0;
    std::atomic<uint32_t> waiting{0};
    void disarm(Slot& s) noexcept {
        if (s.armed) { s.armed = false; waiting.fetch_sub(1, std::memory_order_release); }
    }
public:
    uint32_t next() noexcept {
        if (++serial == 0) ++serial;
        return serial;
    }
    void start(const Command& cmd) noexcept {
        auto& s = slots[cmd.damage_ticket % slots.size()];
        disarm(s);
        s = {cmd.damage_owner, cmd.damage_ticket, {}, cmd.queued_ms, cmd.source_key, cmd.delta};
        s.result.target = cmd.target_key;
    }
    bool pending(const Command& cmd) const noexcept {
        const auto& s = slots[cmd.damage_ticket % slots.size()];
        return cmd.damage_owner && cmd.damage_ticket && s.owner == cmd.damage_owner &&
            s.ticket == cmd.damage_ticket && s.source == cmd.source_key && s.result.target == cmd.target_key &&
            s.delta == cmd.delta && s.queued_ms == cmd.queued_ms &&
            s.result.state == DamageResult::State::Pending && !s.armed;
    }
    // Arm only if the drain could not claim a fresh record. Never expose a
    // request to both the periodic and requested paths at the same time.
    bool has_waiters() const noexcept { return waiting.load(std::memory_order_acquire) != 0; }
    void arm(const Command& cmd, uint64_t now) noexcept {
        auto& s = slots[cmd.damage_ticket % slots.size()];
        if (!pending(cmd)) return;
        if (!timely_damage(cmd, now)) { s.result.state = DamageResult::State::Stale; return; }
        s.armed = true;
        waiting.fetch_add(1, std::memory_order_release);
    }
    void expire(uint64_t now) noexcept {
        if (!has_waiters()) return;
        for (auto& s : slots) {
            if (s.armed && now - s.queued_ms > damage_timeout_ms) {
                disarm(s);
                s.result.state = DamageResult::State::NoScope;
            }
        }
    }
    bool take(uint32_t key, uint64_t now, Command& cmd) noexcept {
        Slot* first = nullptr;
        for (auto& s : slots) {
            if (!s.armed) continue;
            if (now - s.queued_ms > damage_timeout_ms) {
                disarm(s);
                s.result.state = DamageResult::State::NoScope;
            } else if (s.result.target == key && (!first || s.queued_ms < first->queued_ms)) {
                first = &s;
            }
        }
        if (!first) return false;
        disarm(*first);
        cmd.kind = CmdKind::Damage;
        cmd.source_key = first->source;
        cmd.target_key = first->result.target;
        cmd.damage_ticket = first->ticket;
        cmd.damage_owner = first->owner;
        cmd.delta = first->delta;
        cmd.queued_ms = first->queued_ms;
        return true;
    }
    bool finish(const Command& cmd, const DamageResult& result) noexcept {
        auto& s = slots[cmd.damage_ticket % slots.size()];
        if (!pending(cmd) || result.target != cmd.target_key || result.state == DamageResult::State::Pending)
            return false;
        s.result = result;
        return true;
    }
    bool read(uint64_t owner, uint32_t ticket, DamageResult& out) const noexcept {
        const auto& s = slots[ticket % slots.size()];
        if (!owner || !ticket || s.owner != owner || s.ticket != ticket) return false;
        out = s.result;
        return true;
    }
    void reset() noexcept { slots.fill({}); waiting.store(0, std::memory_order_release); }
};

// Called under the server queue lock. Only the server thread pops commands.
// It finishes each command before popping the next one.
class Queue {
    struct Clear {
        CmdKind kind;
        uint64_t owner;
    };
    Command commands[max_queued_commands]{};
    uint32_t head = 0, count = 0;
    std::vector<Clear> deferred;
    uint64_t actor_in_flight = 0, prop_in_flight = 0;

public:
    uint32_t size() const noexcept { return count + static_cast<uint32_t>(deferred.size()); }

    void reset() noexcept {
        head = count = 0;
        deferred.clear();
        actor_in_flight = prop_in_flight = 0;
    }

    template<class HasSpawns>
    bool push(const Command& cmd, HasSpawns has_spawns) {
        const auto owner = cmd.spawn.owner;
        if (owner && !cmd.spawn.actor_key && !cmd.spawn.summon_id &&
            (cmd.kind == CmdKind::DespawnActor || cmd.kind == CmdKind::DespawnProp)) {
            const bool actors = cmd.kind == CmdKind::DespawnActor;
            const auto create = actors ? CmdKind::SpawnActor : CmdKind::SpawnProp;
            // Cancel this owner's waiting creates, preserving unrelated FIFO order across wrap.
            uint32_t kept = 0;
            for (uint32_t i = 0; i < count; ++i) {
                const auto& pending = commands[(head + i) % max_queued_commands];
                if (pending.kind == create && pending.spawn.owner == owner) continue;
                if (kept != i) commands[(head + kept) % max_queued_commands] = pending;
                ++kept;
            }
            count = kept;
            if (count == max_queued_commands) {
                // A reload cannot retry after the old script load is gone. Keep at most
                // one clear per live owner and kind, plus the single in-flight create.
                if (owner != (actors ? actor_in_flight : prop_in_flight) && !has_spawns(owner, actors))
                    return true;
                for (const auto& clear : deferred)
                    if (clear.owner == owner && clear.kind == cmd.kind) return true;
                deferred.push_back({cmd.kind, owner});
                return true;
            }
        }
        if (count == max_queued_commands) return false;
        commands[(head + count) % max_queued_commands] = cmd;
        ++count;
        return true;
    }

    bool pop(Command& cmd) {
        actor_in_flight = prop_in_flight = 0;
        // Consume a normal drain slot. Never evict another owner's work or let
        // a later create run before a deferred clear.
        if (!deferred.empty()) {
            cmd = {};
            cmd.kind = deferred.front().kind;
            cmd.spawn.owner = deferred.front().owner;
            deferred.erase(deferred.begin());
            return true;
        }
        if (!count) return false;
        cmd = commands[head];
        head = (head + 1) % max_queued_commands;
        --count;
        if (cmd.kind == CmdKind::SpawnActor) actor_in_flight = cmd.spawn.owner;
        if (cmd.kind == CmdKind::SpawnProp) prop_in_flight = cmd.spawn.owner;
        return true;
    }
};

// All record and key access is under spawned_lock. Only active() is lock-free.
// Track standalone set_actor_pacified requests separately from arena records.
template<class Actor, class Prop>
struct Spawns {
    std::vector<Actor> actors;
    std::vector<Prop> props;
    std::vector<uint32_t> explicit_keys, passive_keys;
    std::atomic<bool> any_pacified{false};

    bool active() const noexcept { return any_pacified.load(std::memory_order_acquire); }

    bool has_owner(uint64_t owner, bool is_actor) const {
        const auto owned = [owner](const auto& r) { return r.spawn_owner == owner; };
        return is_actor ? std::any_of(actors.begin(), actors.end(), owned)
                        : std::any_of(props.begin(), props.end(), owned);
    }

    bool pacified(uint32_t key) const {
        return std::find(passive_keys.begin(), passive_keys.end(), key) != passive_keys.end() ||
               std::find(explicit_keys.begin(), explicit_keys.end(), key) != explicit_keys.end();
    }

    void refresh() {
        passive_keys.clear();
        for (const auto& r : actors)
            if (r.pacified) passive_keys.push_back(r.actor_key);
        any_pacified.store(!passive_keys.empty() || !explicit_keys.empty(), std::memory_order_release);
    }

    void set_pacified(uint32_t key, bool enabled) {
        // A later mode change on an arena actor expires with the same record.
        bool tracked = false;
        for (auto& r : actors) {
            if (r.actor_key != key) continue;
            r.pacified = enabled;
            tracked = true;
        }
        const auto it = std::find(explicit_keys.begin(), explicit_keys.end(), key);
        if (enabled) {
            if (!tracked && it == explicit_keys.end()) explicit_keys.push_back(key);
        } else {
            if (it != explicit_keys.end()) explicit_keys.erase(it);
        }
        refresh();
    }

    template<class Record>
    void remember(std::vector<Record>& records, const Record& rec) {
        // Summon IDs can change hands across kinds after gameplay destroys a spawn.
        auto invalidate = [&](auto& entries) {
            entries.erase(std::remove_if(entries.begin(), entries.end(), [&](const auto& r) {
                return r.summon_id == rec.summon_id || r.actor_key == rec.actor_key;
            }), entries.end());
        };
        invalidate(actors);
        invalidate(props);
        records.push_back(rec);
        refresh();
    }

    template<class Record>
    std::vector<SpawnTarget> retire(std::vector<Record>& records, const SpawnTarget& selection) {
        std::vector<SpawnTarget> targets;
        for (const auto& r : records)
            if (selection.matches(r)) targets.push_back({r.spawn_owner, r.actor_key, r.summon_id});
        records.erase(std::remove_if(records.begin(), records.end(),
            [&](const auto& r) { return selection.matches(r); }), records.end());
        // Retire even if logout later reports that the actor is already gone.
        refresh();
        return targets;
    }

    void reset() {
        actors.clear();
        props.clear();
        refresh();
    }
};
}
