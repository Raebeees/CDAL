// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace bsx::lua {

inline bool match_store_rate_bytes(const unsigned char* orig, std::size_t size) noexcept {
    return orig && size == 12 &&
        orig[0] == 0x48 && orig[1] == 0x89 && orig[2] == 0x83 &&
        (orig[3] == 0xA0 || orig[3] == 0xA8 || orig[3] == 0xC0) &&
        orig[4] == 0x01 && orig[5] == 0x00 && orig[6] == 0x00 &&
        orig[7] == 0x48 && orig[8] == 0x8B && orig[9] == 0x5C &&
        orig[10] == 0x24 && orig[11] == 0x20;
}

inline std::uintptr_t decode_visual_equip_vec_offset(const unsigned char* bytes, std::size_t size) noexcept {
    if (!bytes || size < 7) return 0;
    // Older builds load into RSI (49 8D B5 disp32); 1.0.0.3999 loads into R14 (4D 8D B5 disp32).
    if ((bytes[0] != 0x49 && bytes[0] != 0x4D) || bytes[1] != 0x8D || bytes[2] != 0xB5) return 0;
    std::uint32_t disp = 0;
    std::memcpy(&disp, bytes + 3, sizeof disp);
    return (disp > 0 && disp < 0x1000) ? static_cast<std::uintptr_t>(disp) : 0;
}

using GimmickCopyFn = bool (*)(void* dst, const void* src, std::size_t bytes) noexcept;
using GimmickCanonFn = bool (*)(std::uintptr_t p) noexcept;

inline bool find_gimmick_row_in_hash(std::uintptr_t mgr, std::uint32_t hash_base_off,
                                     std::uint32_t gimmick_key, std::uint16_t& found_row,
                                     GimmickCopyFn copy_fn, GimmickCanonFn canon_fn) noexcept {
    found_row = 0xFFFFu;
    std::uint32_t bucket_count = 0, entry_count = 0;
    std::uintptr_t buckets_ptr = 0, entries_ptr = 0;
    if (!copy_fn(&bucket_count, reinterpret_cast<const void*>(mgr + hash_base_off), sizeof bucket_count) ||
        !copy_fn(&entry_count, reinterpret_cast<const void*>(mgr + hash_base_off + 4u), sizeof entry_count) ||
        entry_count == 0u || bucket_count == 0u ||
        bucket_count > 0x10000u || entry_count > 0x100000u ||
        !copy_fn(&buckets_ptr, reinterpret_cast<const void*>(mgr + hash_base_off + 0x10u), sizeof buckets_ptr) ||
        !copy_fn(&entries_ptr, reinterpret_cast<const void*>(mgr + hash_base_off + 0x18u), sizeof entries_ptr) ||
        !canon_fn(buckets_ptr) || !canon_fn(entries_ptr)) {
        return false;
    }
    const std::uint32_t bidx = gimmick_key % bucket_count;
    const std::uintptr_t bucket = buckets_ptr + (static_cast<std::uintptr_t>(bidx) << 8u);
    std::uint32_t bcount = 0;
    if (!copy_fn(&bcount, reinterpret_cast<const void*>(bucket), sizeof bcount) ||
        bcount == 0u || bcount > 31u) {
        return false;
    }
    for (std::uint32_t i = 0; i < bcount; ++i) {
        std::uint32_t pair[2]{};
        if (!copy_fn(pair, reinterpret_cast<const void*>(bucket + 8u + static_cast<std::uintptr_t>(i) * 8u), sizeof pair))
            break;
        if (pair[0] != gimmick_key) continue;
        std::uintptr_t ent = 0;
        if (!copy_fn(&ent, reinterpret_cast<const void*>(entries_ptr + static_cast<std::uintptr_t>(pair[1]) * 8u), sizeof ent) ||
            !canon_fn(ent)) {
            continue;
        }
        std::uint32_t ent_key = 0;
        std::uint16_t ent_row = 0xFFFFu;
        if (copy_fn(&ent_key, reinterpret_cast<const void*>(ent + 4u), sizeof ent_key) &&
            ent_key == gimmick_key &&
            copy_fn(&ent_row, reinterpret_cast<const void*>(ent + 8u), sizeof ent_row)) {
            found_row = ent_row;
            return true;
        }
    }
    return false;
}

enum class LightMgrReg : std::uint8_t { Unknown = 0, Rsi, Rbx, Rdi };

inline LightMgrReg decode_light_pack_sync_reg(const unsigned char* bytes, std::size_t size) noexcept {
    if (!bytes) return LightMgrReg::Unknown;
    // 6319: mov ebx,[rsi+0x30] (8B 5E 30) on <=3850; mov r15d,[rbx+0x30] (44 8B 7B 30) on 1.0.0.3999.
    if (size >= 3 && bytes[0] == 0x8B && bytes[1] == 0x5E && bytes[2] == 0x30) return LightMgrReg::Rsi;
    if (size >= 4 && bytes[0] == 0x44 && bytes[1] == 0x8B && bytes[2] == 0x7B && bytes[3] == 0x30) return LightMgrReg::Rbx;
    return LightMgrReg::Unknown;
}

inline LightMgrReg decode_light_pack_alt_reg(const unsigned char* bytes, std::size_t size) noexcept {
    if (!bytes) return LightMgrReg::Unknown;
    // 6320: mov ecx,[rsi+0x30] (8B 4E 30) on <=3850; mov ecx,[rdi+0x30] (8B 4F 30) on 1.0.0.3999.
    if (size >= 3 && bytes[0] == 0x8B && bytes[1] == 0x4E && bytes[2] == 0x30) return LightMgrReg::Rsi;
    if (size >= 3 && bytes[0] == 0x8B && bytes[1] == 0x4F && bytes[2] == 0x30) return LightMgrReg::Rdi;
    return LightMgrReg::Unknown;
}

struct InteractionPacketFields {
    std::uint32_t actor_key = 0;
    std::uint32_t target_key = 0;
    std::uint32_t interaction_key = 0;
    std::uint32_t reason = 0;
    std::uint8_t route = 0;
};

// Decodes TrocTrInteractionPreemptionStepReq (ID 662): 5-byte header + >=12-byte payload.
// Payload +0x00 actor_key, +0x04 target_key, +0x08 interaction_key (header +0x02 route).
inline bool decode_interaction_preemption_req_packet(const std::uint8_t* packet, std::uint16_t bytes,
                                                     InteractionPacketFields& out) noexcept {
    if (!packet || bytes < 17u) return false;
    std::uint16_t payload_size = 0;
    std::memcpy(&payload_size, packet + 3, 2);
    if (payload_size < 12u || static_cast<std::uint32_t>(payload_size) + 5u != bytes) return false;
    out = {};
    out.route = packet[2];
    std::memcpy(&out.actor_key, packet + 5, 4);
    std::memcpy(&out.target_key, packet + 9, 4);
    std::memcpy(&out.interaction_key, packet + 13, 4);
    return true;
}

// Decodes TrocTrInteractionPreemptionStepSuccessAck (6585), DoStepSuccessAck (6587),
// and DoStepDoInteractionSuccessAck (6588): 5-byte header + >=16-byte payload.
// Payload +0x00 routing_actor_key, +0x04 interactor_actor_key, +0x08 target_key, +0x0C interaction_key.
inline bool decode_interaction_ack_success_packet(const std::uint8_t* packet, std::uint16_t bytes,
                                                  InteractionPacketFields& out) noexcept {
    if (!packet || bytes < 21u) return false;
    std::uint16_t payload_size = 0;
    std::memcpy(&payload_size, packet + 3, 2);
    if (payload_size < 16u || static_cast<std::uint32_t>(payload_size) + 5u != bytes) return false;
    out = {};
    out.route = packet[2];
    std::memcpy(&out.actor_key, packet + 9, 4);
    std::memcpy(&out.target_key, packet + 13, 4);
    std::memcpy(&out.interaction_key, packet + 17, 4);
    out.reason = 0;
    return true;
}

// Decodes TrocTrInteractionPreemptionStepFailAck (6586): 5-byte header + >=16-byte payload.
// Payload +0x00 routing_actor_key, +0x04 target_key, +0x08 interaction_key, +0x0C error_code.
inline bool decode_interaction_ack_fail_packet(const std::uint8_t* packet, std::uint16_t bytes,
                                               InteractionPacketFields& out) noexcept {
    if (!packet || bytes < 21u) return false;
    std::uint16_t payload_size = 0;
    std::memcpy(&payload_size, packet + 3, 2);
    if (payload_size < 16u || static_cast<std::uint32_t>(payload_size) + 5u != bytes) return false;
    out = {};
    out.route = packet[2];
    std::memcpy(&out.actor_key, packet + 5, 4);
    std::memcpy(&out.target_key, packet + 9, 4);
    std::memcpy(&out.interaction_key, packet + 13, 4);
    std::memcpy(&out.reason, packet + 17, 4);
    return true;
}

}  // namespace bsx::lua
