// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "combat_anim_runtime.hpp"
#include "action_reader.hpp"
#include "cutscene_handle.hpp"
#include <cdal/cdal.h>
#include <cdal/ids.hpp>
#if defined(CDAL_HAS_HOOKS) && defined(_WIN32)
#include <cdal/hooks.hpp>
#endif
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#if defined(CDAL_HAS_HOOKS) && defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace bsx::lua::combat_anim_runtime {
#if defined(CDAL_HAS_HOOKS) && defined(_WIN32)
namespace {

constexpr bool is_canon_ptr(std::uintptr_t p) noexcept {
    return p >= 0x10000ULL && p < 0x00007FFFFFFFFFFFULL;
}

inline uint64_t steady_ms_now() noexcept {
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}

class SrwExclusiveGuard {
    SRWLOCK& lock_;
public:
    explicit SrwExclusiveGuard(SRWLOCK& lock) noexcept : lock_(lock) { AcquireSRWLockExclusive(&lock_); }
    ~SrwExclusiveGuard() { ReleaseSRWLockExclusive(&lock_); }
    SrwExclusiveGuard(const SrwExclusiveGuard&) = delete;
    SrwExclusiveGuard& operator=(const SrwExclusiveGuard&) = delete;
};

// Hooked game function prototypes (verified on 1.0.0.3850).
using PostProcessTargetHitEffectsFn = void(__fastcall*)(std::uintptr_t srv_atk,
                                                        std::uintptr_t attack_ctx,
                                                        std::uintptr_t hit_entry,
                                                        std::uintptr_t out_flags);
using ShouldPlayReactionAnimFn = uint8_t(__fastcall*)(std::uintptr_t sub_b0,
                                                      const uint16_t* order_idx_ptr,
                                                      std::uintptr_t ctx,
                                                      std::uintptr_t extra,
                                                      uint8_t allow_same);
using CalcDurationFn = uint64_t(__fastcall*)(std::uintptr_t sub_b0,
                                             uint8_t type_dl,
                                             uint32_t order_key,
                                             uint64_t base_dur_ms);
using BuildPushback6Fn = uint8_t(__fastcall*)(std::uintptr_t target_actor,
                                              const float* dir_vec3,
                                              float strength,
                                              float scale_arg,
                                              std::uintptr_t ctx,
                                              std::uintptr_t out_rec);
using BuildPushback7Fn = uint8_t(__fastcall*)(std::uintptr_t target_actor,
                                              const float* dir_vec3,
                                              float strength,
                                              float scale_arg,
                                              std::uintptr_t ctx,
                                              uint8_t flag,
                                              std::uintptr_t out_rec);
using ConsumePushbackFn = uint8_t(__fastcall*)(std::uintptr_t sub_48,
                                               uint64_t now_ms,
                                               float* out_disp_vec3,
                                               uint8_t* out_active);
using CanCatchTargetFn = uint8_t(__fastcall*)(std::uintptr_t catcher_catch,
                                              std::uintptr_t target_actor,
                                              uint32_t ai_event_hash,
                                              float param,
                                              uint32_t catch_tag_hash,
                                              uint8_t single_target_type);
using DispatchDeadActionFn = void(__fastcall*)(std::uintptr_t status_comp, uint8_t reason);
using GetEffectiveAnimSpeedFn = float(__fastcall*)(std::uintptr_t char_ctrl, uint8_t layer_idx);
using FrameEventSlot1Fn = uint32_t*(__fastcall*)(std::uintptr_t self,
                                                 uint32_t* out_err,
                                                 std::uintptr_t event_wrap,
                                                 std::uintptr_t ctx,
                                                 std::uintptr_t* actor_ctx);
using BuildHitstopWindowFn = std::uintptr_t(__fastcall*)(std::uintptr_t out_win,
                                                         std::uintptr_t param,
                                                         uint64_t now_ms);
using GetHitstopSpeedScaleFn = float(__fastcall*)(std::uintptr_t sub_48);
using CanBranchFn = uint32_t*(__fastcall*)(std::uintptr_t self,
                                           uint32_t* out_reason,
                                           uint8_t layer_idx,
                                           const float* time_pair,
                                           uint8_t flag5,
                                           uint8_t flag6,
                                           std::uintptr_t frame_info,
                                           std::uintptr_t branch_entry,
                                           uint32_t extra_idx,
                                           std::uintptr_t extra_ctx);

// Read-only engine helper prototypes.
using CharStaticLookupFn = const void*(__fastcall*)(std::uintptr_t table, uint16_t char_id);
using ArOrderLookupFn = const void*(__fastcall*)(std::uintptr_t mgr, uint32_t order_idx);
using ActorIsInBattleFn = uint8_t(__fastcall*)(std::uintptr_t actor);
using ActorTestGroggyFn = uint8_t(__fastcall*)(std::uintptr_t actor);
using GetStatEntryFn = void*(__fastcall*)(std::uintptr_t stat_container, uint16_t stat_id);
using GetActorTimeMsFn = uint64_t(__fastcall*)(std::uintptr_t actor);

// Struct offsets for engine layouts that have no dedicated CDAL offset IDs.
constexpr std::uintptr_t kCompOwnerActorOff = 0x08u;
constexpr std::uintptr_t kActorDescOff = 0x88u;
constexpr std::uintptr_t kActorCompsStatusOff = 0x20u;
constexpr std::uintptr_t kActorCompsCharCtrlOff = 0x40u;
constexpr std::uintptr_t kActorCompsVehicleRideOff = 0x48u;
constexpr std::uintptr_t kActorCompsCatchOff = 0x70u;
constexpr std::uintptr_t kActorCompsCutsceneOff = 0xA8u;
constexpr std::uintptr_t kVehicleRideSubOff = 0x18u;
constexpr std::uintptr_t kVehicleRideKeyOff = 0x10u;
constexpr std::uintptr_t kStatusCharIdOff = 0x30u;
constexpr std::uintptr_t kStatusGroggyCountOff = 0x340u;
constexpr std::uintptr_t kCharStaticBossByteOff = 0x22u;
constexpr std::uintptr_t kCatchCatcherKeyOff = 0x28u;
constexpr std::uintptr_t kCatchTargetKeyOff = 0x38u;
constexpr std::uintptr_t kCatchActiveTargetOff = 0x44u;
constexpr std::uintptr_t kCutsceneProxyOff = 0x18u;
constexpr std::uintptr_t kCutsceneHandleOff = 0x2C0u;
constexpr std::uintptr_t kHitEntryTargetActorOff = 0x08u;
constexpr std::uintptr_t kCharCtrlLayerCfgOff = 0x30u;
constexpr std::uintptr_t kCharCtrlPrimaryLayerIdxOff = 0x1Bu;
constexpr std::uintptr_t kCharCtrlSub48Off = 0x48u;
constexpr std::uintptr_t kCharCtrlLayersOff = 0x88u;
constexpr std::uintptr_t kCharCtrlSubB0Off = 0xB0u;
constexpr std::uintptr_t kLayerActionNodeOff = 0x10u;
constexpr std::uintptr_t kLayerAnimInstOff = 0x18u;
constexpr std::uintptr_t kLayerCurrTimeOff = 0x24u;
constexpr std::uintptr_t kActionNodeActiveByteOff = 0x111u;
constexpr std::uintptr_t kActionNodeFlagsByteOff = 0x117u;
constexpr std::uintptr_t kAnimInstActionDescOff = 0x28u;
constexpr std::uintptr_t kAnimInstTagBlobOff = 0x38u;
constexpr std::uintptr_t kActionDescDurationOff = 0x04u;
constexpr std::uintptr_t kActionDescTagOffsetOff = 0x70u;
constexpr std::uintptr_t kActionDescTagCountOff = 0x72u;
constexpr std::uintptr_t kFrameTagSpanStride = 12u;
constexpr std::uintptr_t kSub48HitstopStartOff = 0x228u;
constexpr std::uintptr_t kSub48HitstopEndOff = 0x230u;
constexpr std::uintptr_t kSub48HitstopHoldOff = 0x238u;
constexpr std::uintptr_t kSub48HitstopMinSpeedOff = 0x240u;
constexpr std::uintptr_t kSubB0Slot0EndMsOff = 0x10u;
constexpr std::uintptr_t kBranchDescReqTagOff = 0x2Du;
constexpr std::uintptr_t kActorVtGetTimeMsOff = 0x280u;
constexpr std::uintptr_t kArMgrEntriesOff = 0x18u;
constexpr std::uintptr_t kArMgrCapacityOff = 0x20u;
constexpr std::uintptr_t kArEntryStride = 0x30u;
constexpr std::uintptr_t kArEntryRowOff = 0x20u;
constexpr std::uintptr_t kArRowTypeOff = 0x0Fu;

struct ActorOffsets {
    bool resolved = false;
    bool valid = false;
    std::uintptr_t world_g = 0;
    std::uintptr_t off_am = 0;
    std::uintptr_t off_ctrl = 0;
    std::uintptr_t off_ak = 0;
    std::uintptr_t off_comp = 0;
    std::uintptr_t off_status_comp = kActorCompsStatusOff;
    std::uintptr_t off_dead_flag = 0x293u;
    std::uintptr_t off_stat_container = 0;
    std::uintptr_t off_stat_current = 0;
    std::uintptr_t off_stat_max = 0;
    std::uintptr_t off_stat_overcap = 0;
    std::uintptr_t vt_cn = 0;
    std::uintptr_t vt_cc = 0;
};

struct CombatAnimState {
    SRWLOCK init_lock = SRWLOCK_INIT;

    ActorOffsets actor_offs{};
    bool extra_addrs_resolved = false;
    std::uintptr_t addr_char_static_table = 0;
    CharStaticLookupFn fn_char_static_lookup = nullptr;
    std::uintptr_t addr_ar_order_mgr = 0;
    ArOrderLookupFn fn_ar_lookup = nullptr;
    ActorIsInBattleFn fn_is_in_battle = nullptr;
    bsx::cutscene::Reader cutscene;  // 334, or 6324 + owner read scope from 1.0.0.3999
    ActorTestGroggyFn fn_test_groggy = nullptr;
    GetStatEntryFn fn_get_stat_entry = nullptr;

    // Hook groups (all installed lazily on first non-default activation).
    bool post_process_attempted = false;
    bool post_process_ready = false;
    std::string post_process_err;
    std::uintptr_t off_hit_entry_flags = 0;
    std::uintptr_t off_hit_entry_hit_bits = 0;
    cdal::hooks::FunctionHook<PostProcessTargetHitEffectsFn> hook_post_process_hit;

    bool should_play_ar_attempted = false;
    bool should_play_ar_ready = false;
    std::string should_play_ar_err;
    cdal::hooks::FunctionHook<ShouldPlayReactionAnimFn> hook_should_play_ar;

    bool calc_dur_attempted = false;
    bool calc_dur_ready = false;
    std::string calc_dur_err;
    cdal::hooks::FunctionHook<CalcDurationFn> hook_calc_duration;

    bool dispatch_dead_attempted = false;
    bool dispatch_dead_ready = false;
    std::string dispatch_dead_err;
    cdal::hooks::FunctionHook<DispatchDeadActionFn> hook_dispatch_dead;

    bool pushback_attempted = false;
    bool pushback_ready = false;
    bool build_pushback_ready = false;
    std::atomic<bool> consume_pushback_ready{false};
    std::string pushback_err;
    cdal::hooks::FunctionHook<BuildPushback6Fn> hook_build_pushback_6;
    cdal::hooks::FunctionHook<BuildPushback7Fn> hook_build_pushback_7;
    cdal::hooks::FunctionHook<ConsumePushbackFn> hook_consume_pushback;

    bool can_catch_attempted = false;
    bool can_catch_ready = false;
    std::string can_catch_err;
    cdal::hooks::FunctionHook<CanCatchTargetFn> hook_can_catch;

    bool hitstop_attempted = false;
    bool hitstop_ready = false;
    std::string hitstop_err;
    cdal::hooks::FunctionHook<GetHitstopSpeedScaleFn> hook_hitstop_scale;
    cdal::hooks::FunctionHook<BuildHitstopWindowFn> hook_build_hitstop;

    bool anim_speed_attempted = false;
    bool anim_speed_ready = false;
    std::string anim_speed_err;
    cdal::hooks::FunctionHook<GetEffectiveAnimSpeedFn> hook_client_anim_speed;
    cdal::hooks::FunctionHook<GetEffectiveAnimSpeedFn> hook_common_anim_speed;

    bool can_branch_attempted = false;
    bool can_branch_ready = false;
    std::string can_branch_err;
    cdal::hooks::FunctionHook<CanBranchFn> hook_can_branch;

    bool cam_lock_attempted = false;
    bool cam_lock_ready = false;
    std::string cam_lock_err;
    cdal::hooks::FunctionHook<FrameEventSlot1Fn> hook_fe_cam_lock_on;
    cdal::hooks::FunctionHook<FrameEventSlot1Fn> hook_fe_cam_rotate;
    cdal::hooks::FunctionHook<FrameEventSlot1Fn> hook_fe_cam_follow;
    cdal::hooks::FunctionHook<FrameEventSlot1Fn> hook_fe_cam_block_input;

    bool forced_rot_attempted = false;
    bool forced_rot_ready = false;
    std::string forced_rot_err;
    cdal::hooks::FunctionHook<FrameEventSlot1Fn> hook_fe_actor_rotate;

    // Settings (atomics for lock-free hot-path reads).
    std::atomic<int32_t> reduce_hit_reactions_mode{0};
    std::atomic<bool> no_kill_animations{false};
    std::atomic<float> hit_reaction_duration_scale{1.0f};
    std::atomic<float> hit_pushback_scale{1.0f};
    std::atomic<int32_t> disable_finisher_grabs{0};
    std::atomic<float> finisher_hp_threshold{0.25f};
    std::atomic<float> player_hitstop_scale{1.0f};
    std::atomic<float> npc_hitstop_scale{1.0f};
    std::atomic<float> player_attack_anim_speed{1.0f};
    std::atomic<float> player_recovery_speed{1.0f};
    std::atomic<float> npc_hit_reaction_speed{1.0f};
    std::atomic<float> attack_cancel_window_scale{1.0f};
    std::atomic<bool> suppress_combat_camera_lock{false};
    std::atomic<bool> suppress_forced_attack_rotation{false};
    std::atomic<bool> suppress_all_combat_hitstop{false};
    std::atomic<bool> suppress_all_combat_camera_cuts{false};
    std::atomic<uint64_t> last_combat_activity_ms{0};
    std::atomic<uint64_t> last_lethal_activity_ms{0};

    // Telemetry counters.
    std::atomic<uint32_t> server_reactions_stripped{0};
    std::atomic<uint32_t> reaction_anims_blocked{0};
    std::atomic<uint32_t> finisher_grabs_blocked{0};
    std::atomic<uint32_t> hitstops_scaled{0};
    std::atomic<uint32_t> camera_locks_suppressed{0};
    std::atomic<uint32_t> forced_rotations_suppressed{0};
};

CombatAnimState g_ca;

// =========================================================================
// Pure-POD SEH helpers (strictly zero C++ objects with destructors).
// =========================================================================

bool seh_read_ptr(std::uintptr_t addr, std::uintptr_t& out) noexcept {
    out = 0;
    if (!is_canon_ptr(addr)) return false;
    __try {
        out = *reinterpret_cast<const std::uintptr_t*>(addr);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out = 0;
        return false;
    }
}

bool seh_read_u8(std::uintptr_t addr, uint8_t& out) noexcept {
    out = 0;
    if (!is_canon_ptr(addr)) return false;
    __try {
        out = *reinterpret_cast<const uint8_t*>(addr);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out = 0;
        return false;
    }
}

bool seh_write_u32(std::uintptr_t addr, uint32_t v) noexcept {
    if (!is_canon_ptr(addr)) return false;
    __try {
        *reinterpret_cast<volatile uint32_t*>(addr) = v;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool seh_read_controlled_actor(const ActorOffsets& offs,
                               std::uintptr_t& out_actor,
                               uint32_t& out_key,
                               std::uintptr_t& out_comps) noexcept {
    out_actor = 0;
    out_key = 0;
    out_comps = 0;
    if (!offs.valid) return false;
    __try {
        const auto world = *reinterpret_cast<const std::uintptr_t*>(offs.world_g);
        if (!is_canon_ptr(world)) return false;
        const auto am = *reinterpret_cast<const std::uintptr_t*>(world + offs.off_am);
        if (!is_canon_ptr(am)) return false;
        const auto actor = *reinterpret_cast<const std::uintptr_t*>(am + offs.off_ctrl);
        if (!is_canon_ptr(actor)) return false;
        const auto vt = *reinterpret_cast<const std::uintptr_t*>(actor);
        if (vt != offs.vt_cn && vt != offs.vt_cc) return false;
        const auto key = *reinterpret_cast<const uint32_t*>(actor + offs.off_ak);
        if (key == 0u) return false;
        const auto comps = *reinterpret_cast<const std::uintptr_t*>(actor + offs.off_comp);
        if (!is_canon_ptr(comps)) return false;
        out_actor = actor;
        out_key = key;
        out_comps = comps;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out_actor = 0;
        out_key = 0;
        out_comps = 0;
        return false;
    }
}

bool seh_read_actor_key(std::uintptr_t actor, std::uintptr_t off_ak, uint32_t& out_key) noexcept {
    out_key = 0;
    if (!is_canon_ptr(actor) || !off_ak) return false;
    __try {
        out_key = *reinterpret_cast<const uint32_t*>(actor + off_ak);
        return out_key != 0u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out_key = 0;
        return false;
    }
}

bool seh_read_actor_comps(std::uintptr_t actor, std::uintptr_t off_comp,
                          std::uintptr_t& out_comps) noexcept {
    out_comps = 0;
    if (!is_canon_ptr(actor) || !off_comp) return false;
    __try {
        const auto vt = *reinterpret_cast<const std::uintptr_t*>(actor);
        if (!is_canon_ptr(vt)) return false;
        const auto comps = *reinterpret_cast<const std::uintptr_t*>(actor + off_comp);
        if (!is_canon_ptr(comps)) return false;
        out_comps = comps;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out_comps = 0;
        return false;
    }
}

// Single dereference: CharCtrlSub48 (+0x00) holds CommonActor* directly.
bool seh_read_actor_from_sub48(std::uintptr_t sub48, std::uintptr_t& out_actor) noexcept {
    out_actor = 0;
    if (!is_canon_ptr(sub48)) return false;
    __try {
        const auto actor = *reinterpret_cast<const std::uintptr_t*>(sub48);
        if (!is_canon_ptr(actor)) return false;
        out_actor = actor;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out_actor = 0;
        return false;
    }
}

// Double dereference: CharCtrlSubB0 (+0x00) holds CharCtrl*, and [CharCtrl + 0x08] holds CommonActor*.
bool seh_read_actor_from_subB0(std::uintptr_t subB0, std::uintptr_t& out_actor) noexcept {
    out_actor = 0;
    if (!is_canon_ptr(subB0)) return false;
    __try {
        const auto char_ctrl = *reinterpret_cast<const std::uintptr_t*>(subB0);
        if (!is_canon_ptr(char_ctrl)) return false;
        const auto actor = *reinterpret_cast<const std::uintptr_t*>(char_ctrl + kCompOwnerActorOff);
        if (!is_canon_ptr(actor)) return false;
        out_actor = actor;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out_actor = 0;
        return false;
    }
}

bool seh_read_actor_from_comp(std::uintptr_t comp, std::uintptr_t& out_actor) noexcept {
    out_actor = 0;
    if (!is_canon_ptr(comp)) return false;
    __try {
        const auto actor = *reinterpret_cast<const std::uintptr_t*>(comp + kCompOwnerActorOff);
        if (!is_canon_ptr(actor)) return false;
        out_actor = actor;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out_actor = 0;
        return false;
    }
}

bool seh_is_actor_boss(std::uintptr_t status_comp, std::uintptr_t table_addr,
                       CharStaticLookupFn lookup_fn) noexcept {
    if (!is_canon_ptr(status_comp) || !is_canon_ptr(table_addr) || !lookup_fn) return false;
    __try {
        const auto table = *reinterpret_cast<const std::uintptr_t*>(table_addr);
        if (!is_canon_ptr(table)) return false;
        const uint16_t char_id = *reinterpret_cast<const uint16_t*>(status_comp + kStatusCharIdOff);
        const auto info = reinterpret_cast<std::uintptr_t>(lookup_fn(table, char_id));
        if (!is_canon_ptr(info)) return false;
        return *reinterpret_cast<const uint8_t*>(info + kCharStaticBossByteOff) == 1u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool seh_is_actor_in_catch(std::uintptr_t comps) noexcept {
    if (!is_canon_ptr(comps)) return false;
    __try {
        const auto catch_comp = *reinterpret_cast<const std::uintptr_t*>(comps + kActorCompsCatchOff);
        if (!is_canon_ptr(catch_comp)) return false;
        return *reinterpret_cast<const uint32_t*>(catch_comp + kCatchCatcherKeyOff) != 0u ||
               *reinterpret_cast<const uint32_t*>(catch_comp + kCatchTargetKeyOff) != 0u ||
               *reinterpret_cast<const uint32_t*>(catch_comp + kCatchActiveTargetOff) != 0u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool seh_read_status_flags(std::uintptr_t comps, std::uintptr_t off_status, std::uintptr_t off_dead,
                           std::uintptr_t& out_status, bool& out_dead,
                           bool& out_fatal, bool& out_groggy) noexcept {
    out_status = 0;
    out_dead = false;
    out_fatal = false;
    out_groggy = false;
    if (!is_canon_ptr(comps) || off_dead < 1u) return false;
    __try {
        const auto status = *reinterpret_cast<const std::uintptr_t*>(comps + off_status);
        if (!is_canon_ptr(status)) return false;
        out_status = status;
        out_dead = *reinterpret_cast<const uint8_t*>(status + off_dead) != 0u;
        out_fatal = *reinterpret_cast<const uint8_t*>(status + off_dead - 1u) != 0u;
        out_groggy = *reinterpret_cast<const int32_t*>(status + kStatusGroggyCountOff) > 0;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out_status = 0;
        out_dead = false;
        out_fatal = false;
        out_groggy = false;
        return false;
    }
}

bool seh_read_actor_hp_ratio(std::uintptr_t status_comp, const ActorOffsets& offs,
                             GetStatEntryFn fn_get_stat_entry,
                             int64_t& out_cur_hp, int64_t& out_max_hp,
                             float& out_ratio) noexcept {
    out_cur_hp = 0;
    out_max_hp = 0;
    out_ratio = 1.0f;
    if (!is_canon_ptr(status_comp) || !fn_get_stat_entry || !offs.off_stat_container ||
        !offs.off_stat_current || !offs.off_stat_max) {
        return false;
    }
    __try {
        const auto container = *reinterpret_cast<const std::uintptr_t*>(status_comp + offs.off_stat_container);
        if (!is_canon_ptr(container)) return false;
        const auto entry = reinterpret_cast<std::uintptr_t>(fn_get_stat_entry(container, 0u));
        if (!is_canon_ptr(entry)) return false;
        const int64_t cur = *reinterpret_cast<const int64_t*>(entry + offs.off_stat_current);
        const int64_t base_max = *reinterpret_cast<const int64_t*>(entry + offs.off_stat_max);
        int64_t over = 0;
        if (offs.off_stat_overcap) {
            over = *reinterpret_cast<const int64_t*>(entry + offs.off_stat_overcap);
        }
        int64_t max_hp = base_max;
        if (over > 0 && base_max <= (std::numeric_limits<int64_t>::max)() - over) {
            max_hp = base_max + over;
        } else if (over < 0 && base_max >= (std::numeric_limits<int64_t>::min)() - over) {
            max_hp = base_max + over;
        }
        out_cur_hp = cur;
        out_max_hp = max_hp;
        if (max_hp > 0) {
            out_ratio = static_cast<float>(static_cast<double>(cur) / static_cast<double>(max_hp));
            return true;
        }
        return false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out_cur_hp = 0;
        out_max_hp = 0;
        out_ratio = 1.0f;
        return false;
    }
}

bool seh_actor_in_battle(ActorIsInBattleFn fn, std::uintptr_t actor) noexcept {
    if (!fn || !is_canon_ptr(actor)) return false;
    __try {
        return fn(actor) != 0u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool seh_actor_mounted(std::uintptr_t actor, std::uintptr_t comps) noexcept {
    if (!is_canon_ptr(actor)) return false;
    __try {
        const auto desc = *reinterpret_cast<const std::uintptr_t*>(actor + kActorDescOff);
        if (is_canon_ptr(desc) && *reinterpret_cast<const uint8_t*>(desc + 1u) == 7u) {
            return true;
        }
        if (is_canon_ptr(comps)) {
            const auto ride_comp = *reinterpret_cast<const std::uintptr_t*>(comps + kActorCompsVehicleRideOff);
            if (is_canon_ptr(ride_comp)) {
                const auto ride_sub = *reinterpret_cast<const std::uintptr_t*>(ride_comp + kVehicleRideSubOff);
                if (is_canon_ptr(ride_sub) &&
                    *reinterpret_cast<const uint32_t*>(ride_sub + kVehicleRideKeyOff) != 0u) {
                    return true;
                }
            }
        }
        return false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool seh_actor_in_cutscene_call(const bsx::cutscene::Reader& reader, std::uintptr_t actor) noexcept {
    uint64_t handle = 0;
    return bsx::cutscene::seh_cutscene_handle(reader, actor, handle) && handle != 0ULL;
}

bool seh_actor_test_groggy(ActorTestGroggyFn fn, std::uintptr_t actor) noexcept {
    if (!fn || !is_canon_ptr(actor)) return false;
    __try {
        return fn(actor) != 0u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool is_layer_cutscene_flag_set(std::uintptr_t layer) noexcept {
    if (!is_canon_ptr(layer)) return false;
    if (*reinterpret_cast<const std::uintptr_t*>(layer) == 0u) return false;
    if (*reinterpret_cast<const std::uintptr_t*>(layer + 8u) == 0u) return false;
    const auto act = *reinterpret_cast<const std::uintptr_t*>(layer + kLayerActionNodeOff);
    if (!is_canon_ptr(act)) return false;
    if (*reinterpret_cast<const uint8_t*>(act + kActionNodeActiveByteOff) == 0u) return false;
    return (*reinterpret_cast<const uint8_t*>(act + kActionNodeFlagsByteOff) & 2u) != 0u;
}

bool seh_is_char_ctrl_cutscene_layer(std::uintptr_t char_ctrl) noexcept {
    if (!is_canon_ptr(char_ctrl)) return false;
    __try {
        const auto layer0 = *reinterpret_cast<const std::uintptr_t*>(char_ctrl + kCharCtrlLayersOff);
        if (is_layer_cutscene_flag_set(layer0)) return true;
        const auto cfg = *reinterpret_cast<const std::uintptr_t*>(char_ctrl + kCharCtrlLayerCfgOff);
        if (is_canon_ptr(cfg)) {
            const uint8_t primary_idx = *reinterpret_cast<const uint8_t*>(cfg + kCharCtrlPrimaryLayerIdxOff);
            if (primary_idx != 0u && primary_idx < 3u) {
                const auto primary_layer = *reinterpret_cast<const std::uintptr_t*>(
                    char_ctrl + kCharCtrlLayersOff + static_cast<std::uintptr_t>(primary_idx) * 8u);
                if (is_layer_cutscene_flag_set(primary_layer)) return true;
            }
        }
        return false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Lock-free cutscene check safe on both ClientActor* and ServerActor* inside locked detours.
bool seh_is_actor_in_cutscene_lockfree(std::uintptr_t actor, std::uintptr_t comps,
                                       std::uintptr_t vt_cn, std::uintptr_t vt_cc) noexcept {
    if (!is_canon_ptr(actor) || !is_canon_ptr(comps)) return false;
    __try {
        const auto char_ctrl = *reinterpret_cast<const std::uintptr_t*>(comps + kActorCompsCharCtrlOff);
        if (is_canon_ptr(char_ctrl) && seh_is_char_ctrl_cutscene_layer(char_ctrl)) {
            return true;
        }
        const auto vt = *reinterpret_cast<const std::uintptr_t*>(actor);
        if (vt != 0u && (vt == vt_cn || vt == vt_cc)) {
            const auto cut_comp = *reinterpret_cast<const std::uintptr_t*>(comps + kActorCompsCutsceneOff);
            if (is_canon_ptr(cut_comp)) {
                const auto proxy = *reinterpret_cast<const std::uintptr_t*>(cut_comp + kCutsceneProxyOff);
                if (is_canon_ptr(proxy)) {
                    if (*reinterpret_cast<const uint64_t*>(proxy + kCutsceneHandleOff) != 0ULL) {
                        return true;
                    }
                }
            }
        }
        return false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// ActionRestrictionOrderInfo::_actionRestrictionType (+0x0F) lookup via ID 4656 + ID 6283.
// Uses demand-loading Lookup (ID 6283) when available so uncached or >30s-expired rows resolve,
// and matches both type 0 (DamagedActionRestriction) and type 1 (BuffedActionRestriction).
bool seh_is_ar_damaged_type(std::uintptr_t ar_mgr_addr, ArOrderLookupFn fn_lookup,
                            const uint16_t* order_idx_ptr, bool& out_is_damaged) noexcept {
    out_is_damaged = false;
    if (!is_canon_ptr(ar_mgr_addr) || !order_idx_ptr) return false;
    __try {
        const auto mgr = *reinterpret_cast<const std::uintptr_t*>(ar_mgr_addr);
        if (!is_canon_ptr(mgr)) return false;
        const uint16_t idx = *order_idx_ptr;
        std::uintptr_t row = 0;
        if (fn_lookup) {
            row = reinterpret_cast<std::uintptr_t>(fn_lookup(mgr, static_cast<uint32_t>(idx)));
        }
        if (!is_canon_ptr(row)) {
            const uint32_t cap = *reinterpret_cast<const uint32_t*>(mgr + kArMgrCapacityOff);
            if (static_cast<uint32_t>(idx) >= cap) return false;
            const auto entries = *reinterpret_cast<const std::uintptr_t*>(mgr + kArMgrEntriesOff);
            if (!is_canon_ptr(entries)) return false;
            const auto entry = entries + static_cast<std::uintptr_t>(idx) * kArEntryStride;
            row = *reinterpret_cast<const std::uintptr_t*>(entry + kArEntryRowOff);
        }
        if (!is_canon_ptr(row)) return false;
        const uint8_t ar_type = *reinterpret_cast<const uint8_t*>(row + kArRowTypeOff);
        out_is_damaged = (ar_type == 0u || ar_type == 1u);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out_is_damaged = false;
        return false;
    }
}

bool seh_mask_hit_entry_flags(std::uintptr_t hit_entry, std::uintptr_t flags_off,
                              uint32_t mask_bits, uint32_t& out_saved_flags,
                              bool& out_masked) noexcept {
    out_saved_flags = 0;
    out_masked = false;
    if (!is_canon_ptr(hit_entry) || flags_off == 0u) return false;
    __try {
        auto* flags_ptr = reinterpret_cast<volatile uint32_t*>(hit_entry + flags_off);
        const uint32_t orig_flags = *flags_ptr;
        out_saved_flags = orig_flags;
        if ((orig_flags & mask_bits) != 0u) {
            *flags_ptr = orig_flags & ~mask_bits;
            out_masked = true;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out_masked = false;
        return false;
    }
}

bool seh_get_actor_time_ms(std::uintptr_t actor, uint64_t& out_now_ms) noexcept {
    out_now_ms = 0;
    if (!is_canon_ptr(actor)) return false;
    __try {
        const auto vt = *reinterpret_cast<const std::uintptr_t*>(actor);
        if (!is_canon_ptr(vt)) return false;
        const auto fn = *reinterpret_cast<const GetActorTimeMsFn*>(vt + kActorVtGetTimeMsOff);
        if (!is_canon_ptr(reinterpret_cast<std::uintptr_t>(fn))) return false;
        out_now_ms = fn(actor);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out_now_ms = 0;
        return false;
    }
}

bool seh_read_hitstop_window(std::uintptr_t sub48, uint64_t& start_ms, uint64_t& end_ms,
                             uint64_t& hold_ms, float& min_spd) noexcept {
    start_ms = 0;
    end_ms = 0;
    hold_ms = 0;
    min_spd = 1.0f;
    if (!is_canon_ptr(sub48)) return false;
    __try {
        start_ms = *reinterpret_cast<const uint64_t*>(sub48 + kSub48HitstopStartOff);
        end_ms = *reinterpret_cast<const uint64_t*>(sub48 + kSub48HitstopEndOff);
        hold_ms = *reinterpret_cast<const uint64_t*>(sub48 + kSub48HitstopHoldOff);
        min_spd = *reinterpret_cast<const float*>(sub48 + kSub48HitstopMinSpeedOff);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool seh_write_empty_hitstop_window(std::uintptr_t out_win) noexcept {
    if (!is_canon_ptr(out_win)) return false;
    __try {
        *reinterpret_cast<uint64_t*>(out_win + 0x00u) = 0ULL;
        *reinterpret_cast<uint64_t*>(out_win + 0x08u) = 0ULL;
        *reinterpret_cast<uint64_t*>(out_win + 0x10u) = 0ULL;
        *reinterpret_cast<float*>(out_win + 0x18u) = -1.0f;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool seh_scale_vec3(float* vec3, float scale) noexcept {
    if (!vec3) return false;
    __try {
        vec3[0] *= scale;
        vec3[1] *= scale;
        vec3[2] *= scale;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void seh_zero_pushback_out(float* out_disp_vec3, uint8_t* out_active) noexcept {
    __try {
        if (out_disp_vec3) {
            out_disp_vec3[0] = 0.0f;
            out_disp_vec3[1] = 0.0f;
            out_disp_vec3[2] = 0.0f;
        }
        if (out_active) {
            *out_active = 0u;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

bool seh_inspect_layer_attack_phase(std::uintptr_t char_ctrl, uint8_t layer_idx,
                                    bool& out_is_attack,
                                    bool& out_in_recovery) noexcept {
    out_is_attack = false;
    out_in_recovery = false;
    if (!is_canon_ptr(char_ctrl) || layer_idx > 2u) return false;
    __try {
        const auto layer = *reinterpret_cast<const std::uintptr_t*>(
            char_ctrl + kCharCtrlLayersOff + static_cast<std::uintptr_t>(layer_idx) * 8u);
        if (!is_canon_ptr(layer)) return false;
        const auto anim_inst = *reinterpret_cast<const std::uintptr_t*>(layer + kLayerAnimInstOff);
        if (!is_canon_ptr(anim_inst)) return false;
        const auto action_desc = *reinterpret_cast<const std::uintptr_t*>(anim_inst + kAnimInstActionDescOff);
        const auto tag_blob = *reinterpret_cast<const std::uintptr_t*>(anim_inst + kAnimInstTagBlobOff);
        if (!is_canon_ptr(action_desc) || !is_canon_ptr(tag_blob)) return false;

        const float curr_time = *reinterpret_cast<const float*>(layer + kLayerCurrTimeOff);
        const uint16_t tag_off = *reinterpret_cast<const uint16_t*>(action_desc + kActionDescTagOffsetOff);
        const uint8_t tag_cnt = *reinterpret_cast<const uint8_t*>(action_desc + kActionDescTagCountOff);
        const uint32_t count = tag_cnt < 64u ? static_cast<uint32_t>(tag_cnt) : 64u;
        if (count == 0u) return true;

        const auto span_base = tag_blob + static_cast<std::uintptr_t>(tag_off);
        bool has_attack_tag = false;
        bool in_cancel_span = false;
        for (uint32_t i = 0u; i < count; ++i) {
            const auto span = span_base + static_cast<std::uintptr_t>(i) * kFrameTagSpanStride;
            const float st = *reinterpret_cast<const float*>(span + 0x00u);
            const float et = *reinterpret_cast<const float*>(span + 0x04u);
            const uint8_t tid = *reinterpret_cast<const uint8_t*>(span + 0x08u);

            // ActionFrameTag enum: 0x0A CanMove, 0x0C AttackCancel, 0x0D HitCancel,
            // 0x0F MoveCancel, 0x10 EvadeCancel, 0x13 AttackApproach, 0x14 EvadeAttackApproach.
            // PF-107: Classify strict attack swings ONLY on attack-specific tags (0x0C, 0x0D,
            // 0x13, 0x14). Never treat 0x0F (MoveCancel) or 0x10 (EvadeCancel) as attacks:
            // combat walk, strafe, guard, and dodge actions carry those tags.
            if (action_reader::attack_tag(tid)) {
                has_attack_tag = true;
            }
            if (action_reader::cancel_tag(tid) &&
                curr_time >= st && curr_time <= et) {
                in_cancel_span = true;
            }
        }
        out_is_attack = has_attack_tag;
        out_in_recovery = has_attack_tag && in_cancel_span;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out_is_attack = false;
        out_in_recovery = false;
        return false;
    }
}

bool seh_is_damaged_restriction_active(std::uintptr_t char_ctrl, uint64_t now_ms) noexcept {
    if (!is_canon_ptr(char_ctrl) || now_ms == 0ULL) return false;
    __try {
        const auto sub_b0 = *reinterpret_cast<const std::uintptr_t*>(char_ctrl + kCharCtrlSubB0Off);
        if (!is_canon_ptr(sub_b0)) return false;
        const uint64_t end_ms = *reinterpret_cast<const uint64_t*>(sub_b0 + kSubB0Slot0EndMsOff);
        return end_ms != 0ULL && end_ms > now_ms;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool seh_prepare_can_branch_time_pair(std::uintptr_t self, uint8_t layer_idx,
                                      const float* time_pair, std::uintptr_t branch_entry,
                                      float cancel_scale, float (&out_local_tp)[2]) noexcept {
    out_local_tp[0] = 0.0f;
    out_local_tp[1] = 0.0f;
    if (!is_canon_ptr(self) || layer_idx > 2u || !time_pair || !is_canon_ptr(branch_entry)) {
        return false;
    }
    __try {
        const auto desc = *reinterpret_cast<const std::uintptr_t*>(branch_entry);
        if (!is_canon_ptr(desc)) return false;
        const uint8_t req_tag = *reinterpret_cast<const uint8_t*>(desc + kBranchDescReqTagOff);
        if (req_tag != 0x0Au && req_tag != 0x0Cu && req_tag != 0x0Du &&
            req_tag != 0x0Fu && req_tag != 0x10u && req_tag != 0x11u && req_tag != 0x12u) {
            return false;
        }
        const auto layer = *reinterpret_cast<const std::uintptr_t*>(
            self + kCharCtrlLayersOff + static_cast<std::uintptr_t>(layer_idx) * 8u);
        if (!is_canon_ptr(layer)) return false;
        const auto anim_inst = *reinterpret_cast<const std::uintptr_t*>(layer + kLayerAnimInstOff);
        if (!is_canon_ptr(anim_inst)) return false;
        const auto action_desc = *reinterpret_cast<const std::uintptr_t*>(anim_inst + kAnimInstActionDescOff);
        if (!is_canon_ptr(action_desc)) return false;
        const float duration = *reinterpret_cast<const float*>(action_desc + kActionDescDurationOff);
        if (!(duration > 0.01f && duration < 60.0f)) return false;

        const float prev_t = time_pair[0];
        const float curr_t = time_pair[1];
        if (!std::isfinite(prev_t) || !std::isfinite(curr_t)) return false;

        float shift_frac = (1.0f - cancel_scale) * 0.5f;
        if (shift_frac < 0.0f) shift_frac = 0.0f;
        if (shift_frac > 0.5f) shift_frac = 0.5f;
        const float advanced = curr_t + duration * shift_frac;
        const float clamped = advanced < duration ? advanced : duration;
        if (clamped <= curr_t + 1e-5f) return false;
        out_local_tp[0] = prev_t;
        out_local_tp[1] = clamped;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// =========================================================================
// Shared address resolution and actor classification helpers.
// =========================================================================

std::uintptr_t resolve_jmp_stub(std::uintptr_t addr) noexcept {
    if (!addr) return 0;
    const auto bytes = cdal::hooks::read_original(addr, 8);
    if (bytes.size() >= 5 && bytes[0] == 0xE9u) {
        int32_t rel = 0;
        std::memcpy(&rel, &bytes[1], 4);
        const std::uintptr_t target = addr + 5u + static_cast<std::intptr_t>(rel);
        if (is_canon_ptr(target)) return target;
    }
    return addr;
}

void resolve_actor_offsets_locked() noexcept {
    if (g_ca.actor_offs.resolved) return;
    ActorOffsets o{};
    o.resolved = true;
    uint64_t am = 0, ctrl = 0, ak = 0, comp = 0;
    if (cdal_build_supports(cdal::ids::WorldSystem::sInstance, 0) &&
        cdal_build_supports(cdal::ids::WorldSystem::ActorManager, 0) &&
        cdal_build_supports(cdal::ids::ClientActorManager::ControlledActor, 0) &&
        cdal_build_supports(cdal::ids::Actor::Key, 0) &&
        cdal_build_supports(cdal::ids::Actor::Components, 0) &&
        cdal_build_supports(cdal::ids::pa::ClientNormalInGameActor::vftable, 0) &&
        cdal_build_supports(cdal::ids::pa::ClientChildOnlyInGameActor::vftable, 0) &&
        cdal_value(cdal::ids::WorldSystem::ActorManager, &am) == CDAL_OK &&
        cdal_value(cdal::ids::ClientActorManager::ControlledActor, &ctrl) == CDAL_OK &&
        cdal_value(cdal::ids::Actor::Key, &ak) == CDAL_OK &&
        cdal_value(cdal::ids::Actor::Components, &comp) == CDAL_OK) {
        o.world_g = cdal_address(cdal::ids::WorldSystem::sInstance);
        o.vt_cn = cdal_address(cdal::ids::pa::ClientNormalInGameActor::vftable);
        o.vt_cc = cdal_address(cdal::ids::pa::ClientChildOnlyInGameActor::vftable);
        o.off_am = static_cast<std::uintptr_t>(am);
        o.off_ctrl = static_cast<std::uintptr_t>(ctrl);
        o.off_ak = static_cast<std::uintptr_t>(ak);
        o.off_comp = static_cast<std::uintptr_t>(comp);

        uint64_t v = 0;
        if (cdal_build_supports(cdal::ids::ActorComponents::Status, 0) &&
            cdal_value(cdal::ids::ActorComponents::Status, &v) == CDAL_OK && v <= 0x10000u) {
            o.off_status_comp = static_cast<std::uintptr_t>(v);
        }
        if (cdal_build_supports(cdal::ids::CommonStatusActorComponent::DeadFlag, 0) &&
            cdal_value(cdal::ids::CommonStatusActorComponent::DeadFlag, &v) == CDAL_OK &&
            v >= 1u && v <= 0x10000u) {
            o.off_dead_flag = static_cast<std::uintptr_t>(v);
        }
        if (cdal_build_supports(cdal::ids::CommonStatusActorComponent::StatContainer, 0) &&
            cdal_value(cdal::ids::CommonStatusActorComponent::StatContainer, &v) == CDAL_OK &&
            v <= 0x10000u) {
            o.off_stat_container = static_cast<std::uintptr_t>(v);
        }
        if (cdal_build_supports(cdal::ids::StatEntry::Current, 0) &&
            cdal_value(cdal::ids::StatEntry::Current, &v) == CDAL_OK && v <= 0x1000u) {
            o.off_stat_current = static_cast<std::uintptr_t>(v);
        }
        if (cdal_build_supports(cdal::ids::StatEntry::Max, 0) &&
            cdal_value(cdal::ids::StatEntry::Max, &v) == CDAL_OK && v <= 0x1000u) {
            o.off_stat_max = static_cast<std::uintptr_t>(v);
        }
        if (cdal_build_supports(cdal::ids::StatEntry::Overcap, 0) &&
            cdal_value(cdal::ids::StatEntry::Overcap, &v) == CDAL_OK && v <= 0x1000u) {
            o.off_stat_overcap = static_cast<std::uintptr_t>(v);
        }
        o.valid = (o.world_g && o.vt_cn && o.vt_cc && o.off_am && o.off_ctrl && o.off_ak && o.off_comp);
    }
    g_ca.actor_offs = o;
}

void resolve_extra_addrs_locked() noexcept {
    if (g_ca.extra_addrs_resolved) return;
    g_ca.extra_addrs_resolved = true;
    if (cdal_build_supports(cdal::ids::CharacterStaticStatus::Table, 0)) {
        g_ca.addr_char_static_table = cdal_address(cdal::ids::CharacterStaticStatus::Table);
    }
    if (cdal_build_supports(cdal::ids::CharacterStaticStatus::Lookup, 0)) {
        g_ca.fn_char_static_lookup = reinterpret_cast<CharStaticLookupFn>(
            cdal_address(cdal::ids::CharacterStaticStatus::Lookup));
    }
    if (cdal_build_supports(cdal::ids::ActionRestrictionOrderInfoManager::sInstance, 0)) {
        g_ca.addr_ar_order_mgr = cdal_address(cdal::ids::ActionRestrictionOrderInfoManager::sInstance);
    }
    if (cdal_build_supports(cdal::ids::ActionRestrictionOrderInfoManager::Lookup, 0)) {
        g_ca.fn_ar_lookup = reinterpret_cast<ArOrderLookupFn>(
            cdal_address(cdal::ids::ActionRestrictionOrderInfoManager::Lookup));
    }
    if (cdal_build_supports(cdal::ids::Actor::IsInBattle, 0)) {
        g_ca.fn_is_in_battle = reinterpret_cast<ActorIsInBattleFn>(
            cdal_address(cdal::ids::Actor::IsInBattle));
    }
    g_ca.cutscene = bsx::cutscene::resolve();
    if (cdal_build_supports(cdal::ids::Actor::TestGroggy, 0)) {
        g_ca.fn_test_groggy = reinterpret_cast<ActorTestGroggyFn>(
            cdal_address(cdal::ids::Actor::TestGroggy));
    }
    if (cdal_build_supports(cdal::ids::StatusComponent::GetStatEntry, 0)) {
        g_ca.fn_get_stat_entry = reinterpret_cast<GetStatEntryFn>(
            cdal_address(cdal::ids::StatusComponent::GetStatEntry));
    }
}

bool read_player_context(uint32_t& out_pkey, bool& out_player_in_cutscene) noexcept {
    out_pkey = 0;
    out_player_in_cutscene = false;
    std::uintptr_t pactor = 0, pcomps = 0;
    if (!seh_read_controlled_actor(g_ca.actor_offs, pactor, out_pkey, pcomps)) {
        return false;
    }
    out_player_in_cutscene = seh_is_actor_in_cutscene_lockfree(
        pactor, pcomps, g_ca.actor_offs.vt_cn, g_ca.actor_offs.vt_cc);
    return out_pkey != 0u;
}

struct NpcEligibility {
    bool valid_npc = false;
    bool is_boss = false;
    bool in_cutscene = false;
    bool mounted = false;
    bool in_catch = false;
    bool dead = false;
    bool fatal = false;
    bool groggy = false;
    std::uintptr_t comps = 0;
    std::uintptr_t status_comp = 0;
};

NpcEligibility inspect_npc_actor(std::uintptr_t actor) noexcept {
    NpcEligibility info{};
    uint32_t pkey = 0;
    bool player_cutscene = false;
    if (!read_player_context(pkey, player_cutscene)) return info;
    if (player_cutscene) {
        info.in_cutscene = true;
        return info;
    }
    uint32_t actor_key = 0;
    if (!seh_read_actor_key(actor, g_ca.actor_offs.off_ak, actor_key) ||
        actor_key == 0u || actor_key == pkey) {
        return info;
    }
    if (!seh_read_actor_comps(actor, g_ca.actor_offs.off_comp, info.comps)) {
        return info;
    }
    info.valid_npc = true;
    (void)seh_read_status_flags(info.comps, g_ca.actor_offs.off_status_comp,
                                g_ca.actor_offs.off_dead_flag, info.status_comp,
                                info.dead, info.fatal, info.groggy);
    info.is_boss = seh_is_actor_boss(info.status_comp, g_ca.addr_char_static_table,
                                     g_ca.fn_char_static_lookup);
    info.in_cutscene = seh_is_actor_in_cutscene_lockfree(
        actor, info.comps, g_ca.actor_offs.vt_cn, g_ca.actor_offs.vt_cc);
    info.mounted = seh_actor_mounted(actor, info.comps);
    info.in_catch = seh_is_actor_in_catch(info.comps);
    return info;
}

bool seh_is_actor_in_attack_action_impl(std::uintptr_t actor, std::uintptr_t off_comp) noexcept {
    if (!is_canon_ptr(actor) || off_comp == 0u) return false;
    std::uintptr_t comps = 0;
    if (!seh_read_actor_comps(actor, off_comp, comps)) return false;
    std::uintptr_t char_ctrl = 0;
    if (!seh_read_ptr(comps + kActorCompsCharCtrlOff, char_ctrl) || !is_canon_ptr(char_ctrl)) {
        return false;
    }
    for (uint8_t layer = 0u; layer <= 2u; ++layer) {
        bool is_attack = false;
        bool in_recovery = false;
        if (seh_inspect_layer_attack_phase(char_ctrl, layer, is_attack, in_recovery) && is_attack) {
            return true;
        }
    }
    return false;
}

// =========================================================================
// Hook detours.
// =========================================================================

// 1. ServerAttackActorComponent::PostProcessTargetHitEffects (ID 6253).
// Leaves masked reaction bits cleared at hit_entry+0x1C0 because the sole caller
// reads hit_entry+0x1C0 after return to dispatch server hit events and serialize TargetResult.
void __fastcall detour_post_process_target_hit(std::uintptr_t srv_atk,
                                               std::uintptr_t attack_ctx,
                                               std::uintptr_t hit_entry,
                                               std::uintptr_t out_flags) {
    const auto orig = g_ca.hook_post_process_hit.original();
    const bool no_kill = g_ca.no_kill_animations.load(std::memory_order_acquire);
    const int32_t red_mode = g_ca.reduce_hit_reactions_mode.load(std::memory_order_acquire);

    const std::uintptr_t bits_off = g_ca.off_hit_entry_hit_bits;
    const std::uintptr_t flags_off = g_ca.off_hit_entry_flags;
    uint32_t saved_flags = 0;
    bool did_mask = false;
    uint8_t hit_bits = 0u;
    // PF-105 / PF-127: Gate on derived hit_bits bit 0 so rejected overlap entries
    // never record combat activity or touch reaction flags across build layout shifts.
    if (bits_off != 0u && flags_off != 0u && is_canon_ptr(hit_entry) &&
        seh_read_u8(hit_entry + bits_off, hit_bits) &&
        (hit_bits & 1u) != 0u) {
        std::uintptr_t target_actor = 0;
        if (seh_read_ptr(hit_entry + kHitEntryTargetActorOff, target_actor) &&
            is_canon_ptr(target_actor)) {
            const NpcEligibility npc = inspect_npc_actor(target_actor);
            if (npc.valid_npc && !npc.in_cutscene) {
                bool lethal = npc.dead || npc.fatal;
                if (!lethal && npc.status_comp) {
                    int64_t cur_hp = 0, max_hp = 0;
                    float ratio = 1.0f;
                    if (seh_read_actor_hp_ratio(npc.status_comp, g_ca.actor_offs,
                                                g_ca.fn_get_stat_entry, cur_hp, max_hp, ratio) &&
                        cur_hp <= 0) {
                        lethal = true;
                    }
                }
                record_combat_activity(lethal);
                if ((no_kill || red_mode >= 3) && !npc.is_boss) {
                    const bool should_strip =
                        (no_kill && lethal) ||
                        (red_mode >= 3 && !lethal && !npc.mounted && !npc.in_catch);
                    if (should_strip) {
                        // Mask reaction bits 0x10 (yaw-snap), 0x04 (pushback), 0x02 (target hitstop),
                        // 0x20 (hit-react); preserve bit 0x01 (hit confirmed).
                        (void)seh_mask_hit_entry_flags(hit_entry, flags_off,
                                                       0x10u | 0x04u | 0x02u | 0x20u,
                                                       saved_flags, did_mask);
                    }
                }
            }
        }
    }

    if (orig) orig(srv_atk, attack_ctx, hit_entry, out_flags);

    if (did_mask) {
        g_ca.server_reactions_stripped.fetch_add(1u, std::memory_order_relaxed);
    }
}

// 2. ActionRestriction::ShouldPlayReactionAnim (ID 6254, 5-arg ABI, double-deref subB0).
uint8_t __fastcall detour_should_play_reaction_anim(std::uintptr_t sub_b0,
                                                    const uint16_t* order_idx_ptr,
                                                    std::uintptr_t ctx,
                                                    std::uintptr_t extra,
                                                    uint8_t allow_same) {
    const int32_t red_mode = g_ca.reduce_hit_reactions_mode.load(std::memory_order_acquire);
    if (red_mode >= 3 && is_canon_ptr(sub_b0) && order_idx_ptr) {
        bool is_damaged = false;
        std::uintptr_t actor = 0;
        if (seh_is_ar_damaged_type(g_ca.addr_ar_order_mgr, g_ca.fn_ar_lookup, order_idx_ptr, is_damaged) &&
            is_damaged && seh_read_actor_from_subB0(sub_b0, actor)) {
            const NpcEligibility npc = inspect_npc_actor(actor);
            if (npc.valid_npc && !npc.is_boss && !npc.in_cutscene && !npc.mounted && !npc.in_catch) {
                g_ca.reaction_anims_blocked.fetch_add(1u, std::memory_order_relaxed);
                return 0u;
            }
        }
    }
    const auto orig = g_ca.hook_should_play_ar.original();
    return orig ? orig(sub_b0, order_idx_ptr, ctx, extra, allow_same) : 0u;
}

// 3. ActionRestriction::CalcDuration (ID 6255, double-deref subB0).
// Note: r9 (base_dur_ms) is duration in ms; return value is absolute end_ms (or 0 to abort).
uint64_t __fastcall detour_calc_duration(std::uintptr_t sub_b0,
                                         uint8_t type_dl,
                                         uint32_t order_key,
                                         uint64_t base_dur_ms) {
    const auto orig = g_ca.hook_calc_duration.original();
    const bool mode3_strip = (g_ca.reduce_hit_reactions_mode.load(std::memory_order_acquire) >= 3);
    const float scale = mode3_strip ? 0.0f : g_ca.hit_reaction_duration_scale.load(std::memory_order_acquire);
    const bool ar_match = (type_dl == 0u) || (mode3_strip && type_dl == 1u);
    if (ar_match && scale < 0.999f && is_canon_ptr(sub_b0)) {
        std::uintptr_t actor = 0;
        if (seh_read_actor_from_subB0(sub_b0, actor)) {
            const NpcEligibility npc = inspect_npc_actor(actor);
            if (npc.valid_npc && !npc.is_boss && !npc.in_cutscene && !npc.mounted && !npc.in_catch) {
                if (scale <= 0.001f) {
                    g_ca.reaction_anims_blocked.fetch_add(1u, std::memory_order_relaxed);
                    return 0ULL;
                }
                if (base_dur_ms > 0ULL && base_dur_ms != (std::numeric_limits<uint64_t>::max)()) {
                    const double scaled = static_cast<double>(base_dur_ms) * static_cast<double>(scale);
                    const uint64_t new_dur = scaled >= 1.0
                        ? static_cast<uint64_t>(std::llround(scaled))
                        : 1ULL;
                    g_ca.reaction_anims_blocked.fetch_add(1u, std::memory_order_relaxed);
                    return orig ? orig(sub_b0, type_dl, order_key, new_dur) : 0ULL;
                }
            }
        }
    }
    return orig ? orig(sub_b0, type_dl, order_key, base_dur_ms) : 0ULL;
}

// 4. CommonStatusActorComponent::DispatchDeadActionAndReleaseCatch (ID 6259).
// Never skip calling orig: only zero reason (dl=0) so catch-partner release always executes.
void __fastcall detour_dispatch_dead_action(std::uintptr_t status_comp, uint8_t reason) {
    const auto orig = g_ca.hook_dispatch_dead.original();
    if (!orig) return;
    if (reason != 0u && g_ca.no_kill_animations.load(std::memory_order_acquire) &&
        is_canon_ptr(status_comp)) {
        std::uintptr_t actor = 0;
        if (seh_read_actor_from_comp(status_comp, actor)) {
            const NpcEligibility npc = inspect_npc_actor(actor);
            if (npc.valid_npc && !npc.is_boss && !npc.in_cutscene) {
                g_ca.reaction_anims_blocked.fetch_add(1u, std::memory_order_relaxed);
                orig(status_comp, 0u);
                return;
            }
        }
    }
    orig(status_comp, reason);
}

// Full strip overrides the whole slider range. Keep the requested scale for
// the next mode switch, just as CalcDuration does for reaction duration.
float effective_pushback_scale() noexcept {
    if (g_ca.reduce_hit_reactions_mode.load(std::memory_order_acquire) >= 3) return 0.0f;
    return g_ca.hit_pushback_scale.load(std::memory_order_acquire);
}

// 5. CharCtrlSub48::BuildPushback (ID 6256, 7-arg on <=1.0.0.3850 and 6-arg from 1.0.0.3999+).
bool should_strip_or_scale_pushback(std::uintptr_t target_actor, float& strength) noexcept {
    const float push_scale = effective_pushback_scale();
    if (std::fabs(push_scale - 1.0f) > 0.001f && is_canon_ptr(target_actor)) {
        const NpcEligibility npc = inspect_npc_actor(target_actor);
        if (npc.valid_npc && !npc.is_boss && !npc.in_cutscene) {
            if (push_scale <= 0.001f) {
                return true;
            }
            // Avoid double-scaling when ConsumePushback is active; only scale here as fallback.
            if (!g_ca.consume_pushback_ready.load(std::memory_order_acquire)) {
                strength *= push_scale;
            }
        }
    }
    return false;
}

uint8_t __fastcall detour_build_pushback_6(std::uintptr_t target_actor,
                                           const float* dir_vec3,
                                           float strength,
                                           float scale_arg,
                                           std::uintptr_t ctx,
                                           std::uintptr_t out_rec) {
    if (should_strip_or_scale_pushback(target_actor, strength)) return 0u;
    const auto orig = g_ca.hook_build_pushback_6.original();
    return orig ? orig(target_actor, dir_vec3, strength, scale_arg, ctx, out_rec) : 0u;
}

uint8_t __fastcall detour_build_pushback_7(std::uintptr_t target_actor,
                                           const float* dir_vec3,
                                           float strength,
                                           float scale_arg,
                                           std::uintptr_t ctx,
                                           uint8_t flag,
                                           std::uintptr_t out_rec) {
    if (should_strip_or_scale_pushback(target_actor, strength)) return 0u;
    const auto orig = g_ca.hook_build_pushback_7.original();
    return orig ? orig(target_actor, dir_vec3, strength, scale_arg, ctx, flag, out_rec) : 0u;
}

// 6. CharCtrlSub48::ConsumePushback (ID 6257, single-deref *sub48 == Actor*).
uint8_t __fastcall detour_consume_pushback(std::uintptr_t sub_48,
                                           uint64_t now_ms,
                                           float* out_disp_vec3,
                                           uint8_t* out_active) {
    const auto orig = g_ca.hook_consume_pushback.original();
    const float push_scale = effective_pushback_scale();
    bool apply_scale = false;
    if (std::fabs(push_scale - 1.0f) > 0.001f && is_canon_ptr(sub_48)) {
        std::uintptr_t actor = 0;
        if (seh_read_actor_from_sub48(sub_48, actor)) {
            const NpcEligibility npc = inspect_npc_actor(actor);
            if (npc.valid_npc && !npc.is_boss && !npc.in_cutscene) {
                if (push_scale <= 0.001f) {
                    seh_zero_pushback_out(out_disp_vec3, out_active);
                    return 0u;
                }
                apply_scale = true;
            }
        }
    }
    const uint8_t ret = orig ? orig(sub_48, now_ms, out_disp_vec3, out_active) : 0u;
    if (ret != 0u && apply_scale && out_disp_vec3) {
        (void)seh_scale_vec3(out_disp_vec3, push_scale);
    }
    return ret;
}

// 7. CommonCatchActorComponent::CanCatchTarget (ID 6258).
// Rejects only fatal/groggy/low-HP/stealth finishers so wrestling grabs on healthy living enemies stay intact.
uint8_t __fastcall detour_can_catch_target(std::uintptr_t catcher_catch,
                                           std::uintptr_t target_actor,
                                           uint32_t ai_event_hash,
                                           float param,
                                           uint32_t catch_tag_hash,
                                           uint8_t single_target_type) {
    const int32_t mode = g_ca.disable_finisher_grabs.load(std::memory_order_acquire);
    if (mode > 0 && is_canon_ptr(catcher_catch) && is_canon_ptr(target_actor)) {
        uint32_t pkey = 0;
        bool player_cutscene = false;
        std::uintptr_t catcher_actor = 0;
        uint32_t catcher_key = 0;
        if (read_player_context(pkey, player_cutscene) && !player_cutscene &&
            seh_read_actor_from_comp(catcher_catch, catcher_actor) &&
            seh_read_actor_key(catcher_actor, g_ca.actor_offs.off_ak, catcher_key) &&
            catcher_key == pkey) {
            const NpcEligibility npc = inspect_npc_actor(target_actor);
            if (npc.valid_npc && !npc.is_boss && !npc.in_cutscene) {
                const bool is_groggy = npc.groggy &&
                    (g_ca.fn_test_groggy ? seh_actor_test_groggy(g_ca.fn_test_groggy, target_actor) : true);
                bool reject = npc.fatal || npc.dead || is_groggy;
                if (!reject && mode >= 2) {
                    const float thresh = g_ca.finisher_hp_threshold.load(std::memory_order_acquire);
                    if (thresh > 0.0f && npc.status_comp) {
                        int64_t cur_hp = 0, max_hp = 0;
                        float ratio = 1.0f;
                        if (seh_read_actor_hp_ratio(npc.status_comp, g_ca.actor_offs,
                                                    g_ca.fn_get_stat_entry, cur_hp, max_hp, ratio) &&
                            (cur_hp <= 0 || ratio <= thresh)) {
                            reject = true;
                        }
                    }
                    if (!reject && g_ca.fn_is_in_battle &&
                        !seh_actor_in_battle(g_ca.fn_is_in_battle, target_actor)) {
                        reject = true;
                    }
                }
                if (reject) {
                    g_ca.finisher_grabs_blocked.fetch_add(1u, std::memory_order_relaxed);
                    return 0u;
                }
            }
        }
    }
    const auto orig = g_ca.hook_can_catch.original();
    return orig ? orig(catcher_catch, target_actor, ai_event_hash, param,
                       catch_tag_hash, single_target_type)
                : 0u;
}

struct HitstopScales {
    float player;
    float npc;
};

HitstopScales effective_hitstop_scales() noexcept {
    if (g_ca.suppress_all_combat_hitstop.load(std::memory_order_acquire)) return {0.0f, 0.0f};
    return {g_ca.player_hitstop_scale.load(std::memory_order_acquire),
            g_ca.npc_hitstop_scale.load(std::memory_order_acquire)};
}

// 8. CharCtrlSub48::GetHitstopSpeedScale (ID 2302, single-deref *sub48 == Actor*).
// Synchronized across client anim/VFX/pushback and server ConsumePushback.
float __fastcall detour_get_hitstop_speed_scale(std::uintptr_t sub_48) {
    const auto orig = g_ca.hook_hitstop_scale.original();
    const auto [p_scale, n_scale] = effective_hitstop_scales();
    if (std::fabs(p_scale - 1.0f) <= 0.001f && std::fabs(n_scale - 1.0f) <= 0.001f) {
        return orig ? orig(sub_48) : 1.0f;
    }

    std::uintptr_t actor = 0;
    if (!seh_read_actor_from_sub48(sub_48, actor)) {
        return orig ? orig(sub_48) : 1.0f;
    }

    uint32_t pkey = 0;
    bool player_cutscene = false;
    (void)read_player_context(pkey, player_cutscene);
    if (player_cutscene) {
        return orig ? orig(sub_48) : 1.0f;
    }

    uint32_t actor_key = 0;
    const bool have_key = seh_read_actor_key(actor, g_ca.actor_offs.off_ak, actor_key);
    const bool is_player = (pkey != 0u && have_key && actor_key == pkey);
    const float scale = is_player ? p_scale : n_scale;
    if (std::fabs(scale - 1.0f) <= 0.001f) {
        return orig ? orig(sub_48) : 1.0f;
    }

    uint64_t start_ms = 0, end_ms = 0, hold_ms = 0;
    float min_spd = 1.0f;
    uint64_t now_ms = 0;
    if (!seh_read_hitstop_window(sub_48, start_ms, end_ms, hold_ms, min_spd) ||
        !seh_get_actor_time_ms(actor, now_ms)) {
        return orig ? orig(sub_48) : 1.0f;
    }
    if (end_ms <= start_ms || now_ms <= start_ms) {
        return 1.0f;
    }

    if (scale <= 0.001f) {
        if (now_ms < end_ms) {
            g_ca.hitstops_scaled.fetch_add(1u, std::memory_order_relaxed);
        }
        return 1.0f;
    }

    const uint64_t orig_total = end_ms - start_ms;
    if (orig_total > 60000ULL) {
        return orig ? orig(sub_48) : 1.0f;
    }
    const uint64_t orig_hold = hold_ms > start_ms ? (hold_ms - start_ms) : 0ULL;
    const uint64_t scaled_total = static_cast<uint64_t>(
        std::llround(static_cast<double>(orig_total) * static_cast<double>(scale)));
    const uint64_t scaled_hold = static_cast<uint64_t>(
        std::llround(static_cast<double>(orig_hold) * static_cast<double>(scale)));
    const uint64_t scaled_end = start_ms + scaled_total;
    const uint64_t scaled_hold_end = start_ms + (scaled_hold <= scaled_total ? scaled_hold : scaled_total);

    if (now_ms >= scaled_end) {
        if (now_ms < end_ms) {
            g_ca.hitstops_scaled.fetch_add(1u, std::memory_order_relaxed);
        }
        return 1.0f;
    }

    g_ca.hitstops_scaled.fetch_add(1u, std::memory_order_relaxed);
    const float clamped_min = std::clamp(min_spd, 0.0f, 1.0f);
    if (now_ms <= scaled_hold_end || scaled_end <= scaled_hold_end) {
        return clamped_min;
    }
    const float t = static_cast<float>(static_cast<double>(now_ms - scaled_hold_end) /
                                       static_cast<double>(scaled_end - scaled_hold_end));
    return clamped_min + std::clamp(t, 0.0f, 1.0f) * (1.0f - clamped_min);
}

// 9. CharCtrlSub48::BuildHitstopWindow (ID 6267).
// Clears client hit-shake copy (+0x108 -> +0x100) when All-Combat hitstop suppression is active
// or both player and NPC hitstop scales are 0 (always respecting cutscenes).
std::uintptr_t __fastcall detour_build_hitstop_window(std::uintptr_t out_win,
                                                      std::uintptr_t param,
                                                      uint64_t now_ms) {
    const auto [eff_p, eff_n] = effective_hitstop_scales();
    if (eff_p <= 0.001f && eff_n <= 0.001f) {
        uint32_t pkey = 0;
        bool player_cutscene = false;
        (void)read_player_context(pkey, player_cutscene);
        if (!player_cutscene && seh_write_empty_hitstop_window(out_win)) {
            g_ca.hitstops_scaled.fetch_add(1u, std::memory_order_relaxed);
            return out_win;
        }
    }
    const auto orig = g_ca.hook_build_hitstop.original();
    return orig ? orig(out_win, param, now_ms) : out_win;
}

// 10. Symmetric Client + Common GetEffectiveAnimSpeed (IDs 6260 & 6261).
float apply_effective_anim_speed(std::uintptr_t char_ctrl, uint8_t layer_idx,
                                 float orig_speed) noexcept {
    if (!(orig_speed > 0.001f) || !std::isfinite(orig_speed)) return orig_speed;
    const float p_atk = g_ca.player_attack_anim_speed.load(std::memory_order_acquire);
    const float p_rec = g_ca.player_recovery_speed.load(std::memory_order_acquire);
    const float n_react = g_ca.npc_hit_reaction_speed.load(std::memory_order_acquire);
    if (std::fabs(p_atk - 1.0f) <= 0.001f && p_rec <= 1.001f && n_react <= 1.001f) {
        return orig_speed;
    }

    // Respect built-in cutscene guard ([action+0x111]!=0 && ([+0x117]&2)!=0).
    if (seh_is_char_ctrl_cutscene_layer(char_ctrl)) {
        return orig_speed;
    }

    uint32_t pkey = 0;
    bool player_cutscene = false;
    if (!read_player_context(pkey, player_cutscene) || player_cutscene) {
        return orig_speed;
    }

    std::uintptr_t actor = 0;
    uint32_t actor_key = 0;
    if (!seh_read_actor_from_comp(char_ctrl, actor) ||
        !seh_read_actor_key(actor, g_ca.actor_offs.off_ak, actor_key)) {
        return orig_speed;
    }

    if (actor_key == pkey) {
        if (std::fabs(p_atk - 1.0f) <= 0.001f && p_rec <= 1.001f) {
            return orig_speed;
        }
        bool is_attack = false;
        bool in_recovery = false;
        if (!seh_inspect_layer_attack_phase(char_ctrl, layer_idx, is_attack, in_recovery)) {
            return orig_speed;
        }
        float mult = 1.0f;
        if (is_attack && std::fabs(p_atk - 1.0f) > 0.001f) {
            mult *= p_atk;
        }
        if (in_recovery && p_rec > 1.001f) {
            mult *= p_rec;
        }
        if (std::fabs(mult - 1.0f) <= 0.001f) {
            return orig_speed;
        }
        const float min_floor = orig_speed < 0.25f ? orig_speed : 0.25f;
        return std::clamp(orig_speed * mult, min_floor, 3.0f);
    }

    if (n_react > 1.001f) {
        std::uintptr_t comps = 0, status_comp = 0;
        bool dead = false, fatal = false, groggy = false;
        if (seh_read_actor_comps(actor, g_ca.actor_offs.off_comp, comps)) {
            (void)seh_read_status_flags(comps, g_ca.actor_offs.off_status_comp,
                                        g_ca.actor_offs.off_dead_flag, status_comp,
                                        dead, fatal, groggy);
            if (!seh_is_actor_boss(status_comp, g_ca.addr_char_static_table,
                                   g_ca.fn_char_static_lookup) &&
                !seh_is_actor_in_cutscene_lockfree(actor, comps,
                                                   g_ca.actor_offs.vt_cn, g_ca.actor_offs.vt_cc)) {
                uint64_t now_ms = 0;
                if (seh_get_actor_time_ms(actor, now_ms) &&
                    seh_is_damaged_restriction_active(char_ctrl, now_ms)) {
                    const float min_floor = orig_speed < 0.25f ? orig_speed : 0.25f;
                    return std::clamp(orig_speed * n_react, min_floor, 4.0f);
                }
            }
        }
    }
    return orig_speed;
}

float __fastcall detour_client_anim_speed(std::uintptr_t char_ctrl, uint8_t layer_idx) {
    const auto orig = g_ca.hook_client_anim_speed.original();
    const float base = orig ? orig(char_ctrl, layer_idx) : 1.0f;
    return apply_effective_anim_speed(char_ctrl, layer_idx, base);
}

float __fastcall detour_common_anim_speed(std::uintptr_t char_ctrl, uint8_t layer_idx) {
    const auto orig = g_ca.hook_common_anim_speed.original();
    const float base = orig ? orig(char_ctrl, layer_idx) : 1.0f;
    return apply_effective_anim_speed(char_ctrl, layer_idx, base);
}

// 11. CommonActionChartActorComponent::CanBranch (ID 1907, exact 10-arg ABI returning uint32_t*).
uint32_t* __fastcall detour_can_branch(std::uintptr_t self,
                                       uint32_t* out_reason,
                                       uint8_t layer_idx,
                                       const float* time_pair,
                                       uint8_t flag5,
                                       uint8_t flag6,
                                       std::uintptr_t frame_info,
                                       std::uintptr_t branch_entry,
                                       uint32_t extra_idx,
                                       std::uintptr_t extra_ctx) {
    const auto orig = g_ca.hook_can_branch.original();
    const float cancel_scale = g_ca.attack_cancel_window_scale.load(std::memory_order_acquire);
    if (cancel_scale < 0.999f && is_canon_ptr(self) && time_pair && is_canon_ptr(branch_entry)) {
        uint32_t pkey = 0;
        bool player_cutscene = false;
        std::uintptr_t actor = 0;
        uint32_t actor_key = 0;
        if (read_player_context(pkey, player_cutscene) && !player_cutscene &&
            seh_read_actor_from_comp(self, actor) &&
            seh_read_actor_key(actor, g_ca.actor_offs.off_ak, actor_key) &&
            actor_key == pkey) {
            float local_tp[2]{};
            if (seh_prepare_can_branch_time_pair(self, layer_idx, time_pair, branch_entry,
                                                 cancel_scale, local_tp)) {
                return orig ? orig(self, out_reason, layer_idx, local_tp, flag5, flag6,
                                   frame_info, branch_entry, extra_idx, extra_ctx)
                            : out_reason;
            }
        }
    }
    return orig ? orig(self, out_reason, layer_idx, time_pair, flag5, flag6,
                       frame_info, branch_entry, extra_idx, extra_ctx)
                : out_reason;
}

// 12. Combat Camera-Lock & Forced-Rotation FrameEvents (IDs 6262..6266).
// Suppresses during active battle, recent combat/lethal hits, or player attack actions
// so passive/pacified Test Area targets and opening strikes are covered while staying safe in cutscenes.
bool should_suppress_frame_event_for_actor(std::uintptr_t* actor_ctx, bool player_only) noexcept {
    if (!actor_ctx) return false;
    std::uintptr_t actor = 0;
    if (!seh_read_ptr(reinterpret_cast<std::uintptr_t>(actor_ctx), actor) || !is_canon_ptr(actor)) {
        return false;
    }
    if (seh_actor_in_cutscene_call(g_ca.cutscene, actor)) {
        return false;
    }
    uint32_t pkey = 0;
    bool player_cutscene = false;
    if (!read_player_context(pkey, player_cutscene) || player_cutscene) {
        return false;
    }
    if (player_only) {
        uint32_t actor_key = 0;
        if (!seh_read_actor_key(actor, g_ca.actor_offs.off_ak, actor_key) || actor_key != pkey) {
            return false;
        }
    }
    if (seh_actor_in_battle(g_ca.fn_is_in_battle, actor)) {
        return true;
    }
    if (is_recent_combat_activity(3500ULL) || is_recent_lethal_activity(1500ULL)) {
        return true;
    }
    return seh_is_actor_in_attack_action_impl(actor, g_ca.actor_offs.off_comp);
}

uint32_t* __fastcall detour_fe_cam_lock_on(std::uintptr_t self, uint32_t* out_err,
                                           std::uintptr_t event_wrap, std::uintptr_t ctx,
                                           std::uintptr_t* actor_ctx) {
    if ((g_ca.suppress_combat_camera_lock.load(std::memory_order_acquire) ||
         g_ca.suppress_all_combat_camera_cuts.load(std::memory_order_acquire)) &&
        should_suppress_frame_event_for_actor(actor_ctx, false)) {
        (void)seh_write_u32(reinterpret_cast<std::uintptr_t>(out_err), 0u);
        g_ca.camera_locks_suppressed.fetch_add(1u, std::memory_order_relaxed);
        return out_err;
    }
    const auto orig = g_ca.hook_fe_cam_lock_on.original();
    return orig ? orig(self, out_err, event_wrap, ctx, actor_ctx) : out_err;
}

uint32_t* __fastcall detour_fe_cam_rotate(std::uintptr_t self, uint32_t* out_err,
                                          std::uintptr_t event_wrap, std::uintptr_t ctx,
                                          std::uintptr_t* actor_ctx) {
    if ((g_ca.suppress_combat_camera_lock.load(std::memory_order_acquire) ||
         g_ca.suppress_all_combat_camera_cuts.load(std::memory_order_acquire)) &&
        should_suppress_frame_event_for_actor(actor_ctx, false)) {
        (void)seh_write_u32(reinterpret_cast<std::uintptr_t>(out_err), 0u);
        g_ca.camera_locks_suppressed.fetch_add(1u, std::memory_order_relaxed);
        return out_err;
    }
    const auto orig = g_ca.hook_fe_cam_rotate.original();
    return orig ? orig(self, out_err, event_wrap, ctx, actor_ctx) : out_err;
}

uint32_t* __fastcall detour_fe_cam_follow(std::uintptr_t self, uint32_t* out_err,
                                          std::uintptr_t event_wrap, std::uintptr_t ctx,
                                          std::uintptr_t* actor_ctx) {
    if ((g_ca.suppress_combat_camera_lock.load(std::memory_order_acquire) ||
         g_ca.suppress_all_combat_camera_cuts.load(std::memory_order_acquire)) &&
        should_suppress_frame_event_for_actor(actor_ctx, false)) {
        (void)seh_write_u32(reinterpret_cast<std::uintptr_t>(out_err), 0u);
        g_ca.camera_locks_suppressed.fetch_add(1u, std::memory_order_relaxed);
        return out_err;
    }
    const auto orig = g_ca.hook_fe_cam_follow.original();
    return orig ? orig(self, out_err, event_wrap, ctx, actor_ctx) : out_err;
}

uint32_t* __fastcall detour_fe_cam_block_input(std::uintptr_t self, uint32_t* out_err,
                                               std::uintptr_t event_wrap, std::uintptr_t ctx,
                                               std::uintptr_t* actor_ctx) {
    if ((g_ca.suppress_combat_camera_lock.load(std::memory_order_acquire) ||
         g_ca.suppress_all_combat_camera_cuts.load(std::memory_order_acquire)) &&
        should_suppress_frame_event_for_actor(actor_ctx, false)) {
        (void)seh_write_u32(reinterpret_cast<std::uintptr_t>(out_err), 0u);
        g_ca.camera_locks_suppressed.fetch_add(1u, std::memory_order_relaxed);
        return out_err;
    }
    const auto orig = g_ca.hook_fe_cam_block_input.original();
    return orig ? orig(self, out_err, event_wrap, ctx, actor_ctx) : out_err;
}

// PF-107: ClientFrameEventRotate::Slot1 (ID 6266, 0x09374930) populates the 0x3C-byte
// FrameEventAttribute_Rotate struct ([event_wrap + 8]) into [CharCtrl+0xC8 + 0x360][layer].
// Every action change (0x009D08B0) resets that slot to turn_speed (+0x10) = 0.0f and
// use_constant_speed (+0x39) = 1, so dropping Slot1 during locomotion freezes Kliff's yaw.
// Suppress ONLY instant-snap (+0x39 != 0 && +0x10 < 0.0f) or forced-direction (+0x38 != 0)
// attributes during strict player attack swings; always pass through positive player turn speeds.
bool seh_is_forced_rotate_attr(std::uintptr_t event_wrap) noexcept {
    if (!is_canon_ptr(event_wrap)) return false;
    __try {
        const auto attr = *reinterpret_cast<const std::uintptr_t*>(event_wrap + 0x08u);
        if (!is_canon_ptr(attr)) return false;
        const float const_speed = *reinterpret_cast<const float*>(attr + 0x10u);
        const int8_t forced_dir = *reinterpret_cast<const int8_t*>(attr + 0x38u);
        const uint8_t use_const = *reinterpret_cast<const uint8_t*>(attr + 0x39u);
        if (forced_dir != 0) {
            return true;
        }
        if (use_const != 0u && std::isfinite(const_speed) && const_speed < 0.0f) {
            return true;
        }
        return false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool should_suppress_actor_rotate(std::uintptr_t* actor_ctx, std::uintptr_t event_wrap) noexcept {
    if (!actor_ctx) return false;
    std::uintptr_t actor = 0;
    if (!seh_read_ptr(reinterpret_cast<std::uintptr_t>(actor_ctx), actor) || !is_canon_ptr(actor)) {
        return false;
    }
    if (seh_actor_in_cutscene_call(g_ca.cutscene, actor)) {
        return false;
    }
    uint32_t pkey = 0;
    bool player_cutscene = false;
    if (!read_player_context(pkey, player_cutscene) || player_cutscene) {
        return false;
    }
    uint32_t actor_key = 0;
    if (!seh_read_actor_key(actor, g_ca.actor_offs.off_ak, actor_key) || actor_key != pkey) {
        return false;
    }
    if (!seh_is_actor_in_attack_action_impl(actor, g_ca.actor_offs.off_comp)) {
        return false;
    }
    return seh_is_forced_rotate_attr(event_wrap);
}

uint32_t* __fastcall detour_fe_actor_rotate(std::uintptr_t self, uint32_t* out_err,
                                            std::uintptr_t event_wrap, std::uintptr_t ctx,
                                            std::uintptr_t* actor_ctx) {
    if (g_ca.suppress_forced_attack_rotation.load(std::memory_order_acquire) &&
        should_suppress_actor_rotate(actor_ctx, event_wrap)) {
        (void)seh_write_u32(reinterpret_cast<std::uintptr_t>(out_err), 0u);
        g_ca.forced_rotations_suppressed.fetch_add(1u, std::memory_order_relaxed);
        return out_err;
    }
    const auto orig = g_ca.hook_fe_actor_rotate.original();
    return orig ? orig(self, out_err, event_wrap, ctx, actor_ctx) : out_err;
}

// =========================================================================
// Lazy hook installers (one per independent feature group).
// =========================================================================

bool ensure_post_process_hit_hook(std::string& error) {
    SrwExclusiveGuard lk(g_ca.init_lock);
    resolve_actor_offsets_locked();
    resolve_extra_addrs_locked();
    if (g_ca.post_process_ready) return true;
    if (g_ca.post_process_attempted) {
        error = g_ca.post_process_err;
        return false;
    }
    g_ca.post_process_attempted = true;
    if (!cdal_build_supports(cdal::ids::ServerAttackActorComponent::PostProcessTargetHitEffects, 0)) {
        g_ca.post_process_err = "ServerAttackActorComponent::PostProcessTargetHitEffects unavailable on this build";
        error = g_ca.post_process_err;
        return false;
    }
    const auto pp_addr = cdal_address(cdal::ids::ServerAttackActorComponent::PostProcessTargetHitEffects);
    const auto pp_bytes = pp_addr ? cdal::hooks::read_original(pp_addr, 288u) : std::vector<uint8_t>{};
    std::uintptr_t flags_off = 0;
    std::uintptr_t bits_off = 0;
    if (!detail::parse_post_process_hit_entry_offsets(pp_bytes.data(), pp_bytes.size(), flags_off, bits_off)) {
        g_ca.post_process_err = "failed deriving hit_entry offsets from PostProcessTargetHitEffects";
        error = g_ca.post_process_err;
        return false;
    }
    g_ca.off_hit_entry_flags = flags_off;
    g_ca.off_hit_entry_hit_bits = bits_off;
    std::string h_err;
    if (!g_ca.hook_post_process_hit.install(
            cdal::ids::ServerAttackActorComponent::PostProcessTargetHitEffects,
            &detour_post_process_target_hit,
            {"BSX.Lua.CombatAnim.PostProcessHit", 0}, &h_err)) {
        g_ca.post_process_err = h_err.empty() ? "failed hooking PostProcessTargetHitEffects" : h_err;
        error = g_ca.post_process_err;
        return false;
    }
    g_ca.post_process_ready = true;
    return true;
}

bool ensure_should_play_ar_hook(std::string& error) {
    SrwExclusiveGuard lk(g_ca.init_lock);
    resolve_actor_offsets_locked();
    resolve_extra_addrs_locked();
    if (g_ca.should_play_ar_ready) return true;
    if (g_ca.should_play_ar_attempted) {
        error = g_ca.should_play_ar_err;
        return false;
    }
    g_ca.should_play_ar_attempted = true;
    if (!cdal_build_supports(cdal::ids::ActionRestriction::ShouldPlayReactionAnim, 0) ||
        !g_ca.addr_ar_order_mgr) {
        g_ca.should_play_ar_err = "ActionRestriction::ShouldPlayReactionAnim IDs unavailable on this build";
        error = g_ca.should_play_ar_err;
        return false;
    }
    std::string h_err;
    if (!g_ca.hook_should_play_ar.install(
            cdal::ids::ActionRestriction::ShouldPlayReactionAnim,
            &detour_should_play_reaction_anim,
            {"BSX.Lua.CombatAnim.ShouldPlayReactionAnim", 0}, &h_err)) {
        g_ca.should_play_ar_err = h_err.empty() ? "failed hooking ShouldPlayReactionAnim" : h_err;
        error = g_ca.should_play_ar_err;
        return false;
    }
    g_ca.should_play_ar_ready = true;
    return true;
}

bool ensure_calc_duration_hook(std::string& error) {
    SrwExclusiveGuard lk(g_ca.init_lock);
    resolve_actor_offsets_locked();
    resolve_extra_addrs_locked();
    if (g_ca.calc_dur_ready) return true;
    if (g_ca.calc_dur_attempted) {
        error = g_ca.calc_dur_err;
        return false;
    }
    g_ca.calc_dur_attempted = true;
    if (!cdal_build_supports(cdal::ids::ActionRestriction::CalcDuration, 0)) {
        g_ca.calc_dur_err = "ActionRestriction::CalcDuration unavailable on this build";
        error = g_ca.calc_dur_err;
        return false;
    }
    std::string h_err;
    if (!g_ca.hook_calc_duration.install(
            cdal::ids::ActionRestriction::CalcDuration,
            &detour_calc_duration,
            {"BSX.Lua.CombatAnim.CalcDuration", 0}, &h_err)) {
        g_ca.calc_dur_err = h_err.empty() ? "failed hooking ActionRestriction::CalcDuration" : h_err;
        error = g_ca.calc_dur_err;
        return false;
    }
    g_ca.calc_dur_ready = true;
    return true;
}

bool ensure_dispatch_dead_hook(std::string& error) {
    SrwExclusiveGuard lk(g_ca.init_lock);
    resolve_actor_offsets_locked();
    resolve_extra_addrs_locked();
    if (g_ca.dispatch_dead_ready) return true;
    if (g_ca.dispatch_dead_attempted) {
        error = g_ca.dispatch_dead_err;
        return false;
    }
    g_ca.dispatch_dead_attempted = true;
    if (!cdal_build_supports(cdal::ids::CommonStatusActorComponent::DispatchDeadActionAndReleaseCatch, 0)) {
        g_ca.dispatch_dead_err = "DispatchDeadActionAndReleaseCatch unavailable on this build";
        error = g_ca.dispatch_dead_err;
        return false;
    }
    std::string h_err;
    if (!g_ca.hook_dispatch_dead.install(
            cdal::ids::CommonStatusActorComponent::DispatchDeadActionAndReleaseCatch,
            &detour_dispatch_dead_action,
            {"BSX.Lua.CombatAnim.DispatchDeadAction", 0}, &h_err)) {
        g_ca.dispatch_dead_err = h_err.empty() ? "failed hooking DispatchDeadActionAndReleaseCatch" : h_err;
        error = g_ca.dispatch_dead_err;
        return false;
    }
    g_ca.dispatch_dead_ready = true;
    return true;
}

bool ensure_pushback_hooks(std::string& error) {
    SrwExclusiveGuard lk(g_ca.init_lock);
    resolve_actor_offsets_locked();
    resolve_extra_addrs_locked();
    if (g_ca.pushback_ready) return true;
    if (g_ca.pushback_attempted) {
        error = g_ca.pushback_err;
        return false;
    }
    g_ca.pushback_attempted = true;
    std::string e1, e2;
    if (cdal_build_supports(cdal::ids::CharCtrlSub48::ConsumePushback, 0)) {
        if (g_ca.hook_consume_pushback.install(
                cdal::ids::CharCtrlSub48::ConsumePushback,
                &detour_consume_pushback,
                {"BSX.Lua.CombatAnim.ConsumePushback", 0}, &e1)) {
            g_ca.consume_pushback_ready.store(true, std::memory_order_release);
        }
    }
    if (cdal_build_supports(cdal::ids::CharCtrlSub48::BuildPushback, 0)) {
        const auto target = resolve_jmp_stub(cdal_address(cdal::ids::CharCtrlSub48::BuildPushback));
        const auto body = target ? cdal::hooks::read_original(target, 256u) : std::vector<uint8_t>{};
        uint32_t arity = 0;
        if (detail::parse_build_pushback_arity(body.data(), body.size(), arity)) {
            if (arity == 6u &&
                g_ca.hook_build_pushback_6.install_at(
                    target, &detour_build_pushback_6,
                    {"BSX.Lua.CombatAnim.BuildPushback", 0}, &e2)) {
                g_ca.build_pushback_ready = true;
            } else if (arity == 7u &&
                       g_ca.hook_build_pushback_7.install_at(
                           target, &detour_build_pushback_7,
                           {"BSX.Lua.CombatAnim.BuildPushback", 0}, &e2)) {
                g_ca.build_pushback_ready = true;
            }
        } else {
            e2 = "unrecognized BuildPushback stack arity";
        }
    }
    if (!g_ca.consume_pushback_ready.load(std::memory_order_acquire) && !g_ca.build_pushback_ready) {
        g_ca.pushback_err = !e1.empty() ? e1 : (!e2.empty() ? e2 :
            "CharCtrlSub48 pushback CDAL IDs unavailable on this build");
        error = g_ca.pushback_err;
        return false;
    }
    g_ca.pushback_ready = true;
    return true;
}

bool ensure_can_catch_hook(std::string& error) {
    SrwExclusiveGuard lk(g_ca.init_lock);
    resolve_actor_offsets_locked();
    resolve_extra_addrs_locked();
    if (g_ca.can_catch_ready) return true;
    if (g_ca.can_catch_attempted) {
        error = g_ca.can_catch_err;
        return false;
    }
    g_ca.can_catch_attempted = true;
    if (!cdal_build_supports(cdal::ids::CommonCatchActorComponent::CanCatchTarget, 0)) {
        g_ca.can_catch_err = "CommonCatchActorComponent::CanCatchTarget unavailable on this build";
        error = g_ca.can_catch_err;
        return false;
    }
    std::string h_err;
    if (!g_ca.hook_can_catch.install(
            cdal::ids::CommonCatchActorComponent::CanCatchTarget,
            &detour_can_catch_target,
            {"BSX.Lua.CombatAnim.CanCatchTarget", 0}, &h_err)) {
        g_ca.can_catch_err = h_err.empty() ? "failed hooking CanCatchTarget" : h_err;
        error = g_ca.can_catch_err;
        return false;
    }
    g_ca.can_catch_ready = true;
    return true;
}

bool ensure_hitstop_hooks(std::string& error) {
    SrwExclusiveGuard lk(g_ca.init_lock);
    resolve_actor_offsets_locked();
    resolve_extra_addrs_locked();
    if (g_ca.hitstop_ready) return true;
    if (g_ca.hitstop_attempted) {
        error = g_ca.hitstop_err;
        return false;
    }
    g_ca.hitstop_attempted = true;
    if (!cdal_build_supports(cdal::ids::ProjectileShot::Helper, 0)) {
        g_ca.hitstop_err = "CharCtrlSub48::GetHitstopSpeedScale (ID 2302) unavailable on this build";
        error = g_ca.hitstop_err;
        return false;
    }
    std::string h_err;
    if (!g_ca.hook_hitstop_scale.install(
            cdal::ids::ProjectileShot::Helper,
            &detour_get_hitstop_speed_scale,
            {"BSX.Lua.CombatAnim.HitstopSpeedScale", 0}, &h_err)) {
        g_ca.hitstop_err = h_err.empty() ? "failed hooking GetHitstopSpeedScale" : h_err;
        error = g_ca.hitstop_err;
        return false;
    }
    if (cdal_build_supports(cdal::ids::CharCtrlSub48::BuildHitstopWindow, 0)) {
        std::string ignored;
        (void)g_ca.hook_build_hitstop.install(
            cdal::ids::CharCtrlSub48::BuildHitstopWindow,
            &detour_build_hitstop_window,
            {"BSX.Lua.CombatAnim.BuildHitstopWindow", 0}, &ignored);
    }
    g_ca.hitstop_ready = true;
    return true;
}

bool ensure_anim_speed_hooks(std::string& error) {
    SrwExclusiveGuard lk(g_ca.init_lock);
    resolve_actor_offsets_locked();
    resolve_extra_addrs_locked();
    if (g_ca.anim_speed_ready) return true;
    if (g_ca.anim_speed_attempted) {
        error = g_ca.anim_speed_err;
        return false;
    }
    g_ca.anim_speed_attempted = true;
    if (!cdal_build_supports(cdal::ids::ClientCharacterControlActorComponent::GetEffectiveAnimSpeed, 0) ||
        !cdal_build_supports(cdal::ids::CommonCharacterControlActorComponent::GetEffectiveAnimSpeed, 0)) {
        g_ca.anim_speed_err = "GetEffectiveAnimSpeed client/common CDAL IDs unavailable on this build";
        error = g_ca.anim_speed_err;
        return false;
    }
    std::string e1, e2;
    if (!g_ca.hook_client_anim_speed.install(
            cdal::ids::ClientCharacterControlActorComponent::GetEffectiveAnimSpeed,
            &detour_client_anim_speed,
            {"BSX.Lua.CombatAnim.ClientAnimSpeed", 0}, &e1)) {
        g_ca.anim_speed_err = e1.empty() ? "failed hooking Client GetEffectiveAnimSpeed" : e1;
        error = g_ca.anim_speed_err;
        return false;
    }
    if (!g_ca.hook_common_anim_speed.install(
            cdal::ids::CommonCharacterControlActorComponent::GetEffectiveAnimSpeed,
            &detour_common_anim_speed,
            {"BSX.Lua.CombatAnim.CommonAnimSpeed", 0}, &e2)) {
        g_ca.hook_client_anim_speed.reset();
        g_ca.anim_speed_err = e2.empty() ? "failed hooking Common GetEffectiveAnimSpeed" : e2;
        error = g_ca.anim_speed_err;
        return false;
    }
    g_ca.anim_speed_ready = true;
    return true;
}

bool ensure_can_branch_hook(std::string& error) {
    SrwExclusiveGuard lk(g_ca.init_lock);
    resolve_actor_offsets_locked();
    resolve_extra_addrs_locked();
    if (g_ca.can_branch_ready) return true;
    if (g_ca.can_branch_attempted) {
        error = g_ca.can_branch_err;
        return false;
    }
    g_ca.can_branch_attempted = true;
    if (!cdal_build_supports(cdal::ids::Unclassified::RiderBranchCheck, 0)) {
        g_ca.can_branch_err = "CommonActionChartActorComponent::CanBranch (ID 1907) unavailable on this build";
        error = g_ca.can_branch_err;
        return false;
    }
    std::string h_err;
    if (!g_ca.hook_can_branch.install(
            cdal::ids::Unclassified::RiderBranchCheck,
            &detour_can_branch,
            {"BSX.Lua.CombatAnim.CanBranch", 0}, &h_err)) {
        g_ca.can_branch_err = h_err.empty() ? "failed hooking CanBranch" : h_err;
        error = g_ca.can_branch_err;
        return false;
    }
    g_ca.can_branch_ready = true;
    return true;
}

bool ensure_cam_lock_hooks(std::string& error) {
    SrwExclusiveGuard lk(g_ca.init_lock);
    resolve_actor_offsets_locked();
    resolve_extra_addrs_locked();
    if (g_ca.cam_lock_ready) return true;
    if (g_ca.cam_lock_attempted) {
        error = g_ca.cam_lock_err;
        return false;
    }
    g_ca.cam_lock_attempted = true;
    bool any_ok = false;
    std::string e1, e2, e3, e4;
    if (cdal_build_supports(cdal::ids::ClientFrameEventCameraLockOn::Slot1, 0)) {
        if (g_ca.hook_fe_cam_lock_on.install(
                cdal::ids::ClientFrameEventCameraLockOn::Slot1,
                &detour_fe_cam_lock_on,
                {"BSX.Lua.CombatAnim.CamLockOn", 0}, &e1)) {
            any_ok = true;
        }
    }
    if (cdal_build_supports(cdal::ids::ClientFrameEventRotateCamera::Slot1, 0)) {
        const auto target = resolve_jmp_stub(cdal_address(cdal::ids::ClientFrameEventRotateCamera::Slot1));
        if (target && g_ca.hook_fe_cam_rotate.install_at(
                          target, &detour_fe_cam_rotate,
                          {"BSX.Lua.CombatAnim.CamRotate", 0}, &e2)) {
            any_ok = true;
        }
    }
    if (cdal_build_supports(cdal::ids::ClientFrameEventFollowTargetCameraEffect::Slot1, 0)) {
        if (g_ca.hook_fe_cam_follow.install(
                cdal::ids::ClientFrameEventFollowTargetCameraEffect::Slot1,
                &detour_fe_cam_follow,
                {"BSX.Lua.CombatAnim.CamFollowTarget", 0}, &e3)) {
            any_ok = true;
        }
    }
    if (cdal_build_supports(cdal::ids::ClientFrameEventBlockCameraInputUntilNeutral::Slot1, 0)) {
        if (g_ca.hook_fe_cam_block_input.install(
                cdal::ids::ClientFrameEventBlockCameraInputUntilNeutral::Slot1,
                &detour_fe_cam_block_input,
                {"BSX.Lua.CombatAnim.CamBlockInput", 0}, &e4)) {
            any_ok = true;
        }
    }
    if (!any_ok) {
        g_ca.cam_lock_err = !e1.empty() ? e1 : (!e2.empty() ? e2 : (!e3.empty() ? e3 :
            (!e4.empty() ? e4 : "combat camera lock CDAL IDs unavailable on this build")));
        error = g_ca.cam_lock_err;
        return false;
    }
    g_ca.cam_lock_ready = true;
    return true;
}

bool ensure_forced_rotation_hook(std::string& error) {
    SrwExclusiveGuard lk(g_ca.init_lock);
    resolve_actor_offsets_locked();
    resolve_extra_addrs_locked();
    if (g_ca.forced_rot_ready) return true;
    if (g_ca.forced_rot_attempted) {
        error = g_ca.forced_rot_err;
        return false;
    }
    g_ca.forced_rot_attempted = true;
    if (!cdal_build_supports(cdal::ids::ClientFrameEventRotate::Slot1, 0)) {
        g_ca.forced_rot_err = "ClientFrameEventRotate::Slot1 unavailable on this build";
        error = g_ca.forced_rot_err;
        return false;
    }
    const auto target = resolve_jmp_stub(cdal_address(cdal::ids::ClientFrameEventRotate::Slot1));
    std::string h_err;
    if (!target || !g_ca.hook_fe_actor_rotate.install_at(
                       target, &detour_fe_actor_rotate,
                       {"BSX.Lua.CombatAnim.ActorRotate", 0}, &h_err)) {
        g_ca.forced_rot_err = h_err.empty() ? "failed hooking ClientFrameEventRotate::Slot1" : h_err;
        error = g_ca.forced_rot_err;
        return false;
    }
    g_ca.forced_rot_ready = true;
    return true;
}

}  // namespace

// =========================================================================
// Public API.
// =========================================================================

bool set_reduce_hit_reactions_mode(int32_t mode, std::string& error) {
    const int32_t clamped = std::clamp(mode, 0, 3);
    if (clamped >= 3) {
        std::string e1, e2, e3, e4;
        const bool ok1 = ensure_post_process_hit_hook(e1);
        const bool ok2 = ensure_should_play_ar_hook(e2);
        const bool ok3 = ensure_calc_duration_hook(e3);
        const bool ok4 = ensure_pushback_hooks(e4);
        if (!ok1 && !ok2 && !ok3 && !ok4) {
            error = !e1.empty() ? e1 : (!e2.empty() ? e2 : (!e3.empty() ? e3 : e4));
            return false;
        }
    }
    g_ca.reduce_hit_reactions_mode.store(clamped, std::memory_order_release);
    return true;
}

int32_t get_reduce_hit_reactions_mode() noexcept {
    return g_ca.reduce_hit_reactions_mode.load(std::memory_order_acquire);
}

bool set_no_kill_animations(bool enabled, std::string& error) {
    if (enabled) {
        std::string e1, e2;
        const bool ok1 = ensure_post_process_hit_hook(e1);
        const bool ok2 = ensure_dispatch_dead_hook(e2);
        if (!ok1 && !ok2) {
            error = !e1.empty() ? e1 : e2;
            return false;
        }
    }
    g_ca.no_kill_animations.store(enabled, std::memory_order_release);
    return true;
}

bool get_no_kill_animations() noexcept {
    return g_ca.no_kill_animations.load(std::memory_order_acquire);
}

bool set_hit_reaction_duration_scale(float scale, std::string& error) {
    if (!std::isfinite(scale)) {
        error = "hit_reaction_duration_scale must be finite";
        return false;
    }
    const float clamped = std::clamp(scale, 0.0f, 1.0f);
    if (clamped < 0.999f && !ensure_calc_duration_hook(error)) {
        return false;
    }
    g_ca.hit_reaction_duration_scale.store(clamped, std::memory_order_release);
    return true;
}

float get_hit_reaction_duration_scale() noexcept {
    return g_ca.hit_reaction_duration_scale.load(std::memory_order_acquire);
}

bool set_hit_pushback_scale(float scale, std::string& error) {
    if (!std::isfinite(scale)) {
        error = "hit_pushback_scale must be finite";
        return false;
    }
    const float clamped = std::clamp(scale, 0.0f, 2.0f);
    if (std::fabs(clamped - 1.0f) > 0.001f && !ensure_pushback_hooks(error)) {
        return false;
    }
    g_ca.hit_pushback_scale.store(clamped, std::memory_order_release);
    return true;
}

float get_hit_pushback_scale() noexcept {
    return g_ca.hit_pushback_scale.load(std::memory_order_acquire);
}

bool set_disable_finisher_grabs(int32_t mode, std::string& error) {
    const int32_t clamped = std::clamp(mode, 0, 2);
    if (clamped > 0 && !ensure_can_catch_hook(error)) {
        return false;
    }
    g_ca.disable_finisher_grabs.store(clamped, std::memory_order_release);
    return true;
}

int32_t get_disable_finisher_grabs() noexcept {
    return g_ca.disable_finisher_grabs.load(std::memory_order_acquire);
}

bool set_finisher_hp_threshold(float threshold, std::string& error) {
    if (!std::isfinite(threshold)) {
        error = "finisher_hp_threshold must be finite";
        return false;
    }
    const float clamped = std::clamp(threshold, 0.0f, 0.5f);
    g_ca.finisher_hp_threshold.store(clamped, std::memory_order_release);
    return true;
}

float get_finisher_hp_threshold() noexcept {
    return g_ca.finisher_hp_threshold.load(std::memory_order_acquire);
}

bool set_player_hitstop_scale(float scale, std::string& error) {
    if (!std::isfinite(scale)) {
        error = "player_hitstop_scale must be finite";
        return false;
    }
    const float clamped = std::clamp(scale, 0.0f, 2.0f);
    if (std::fabs(clamped - 1.0f) > 0.001f && !ensure_hitstop_hooks(error)) {
        return false;
    }
    g_ca.player_hitstop_scale.store(clamped, std::memory_order_release);
    return true;
}

float get_player_hitstop_scale() noexcept {
    return g_ca.player_hitstop_scale.load(std::memory_order_acquire);
}

bool set_npc_hitstop_scale(float scale, std::string& error) {
    if (!std::isfinite(scale)) {
        error = "npc_hitstop_scale must be finite";
        return false;
    }
    const float clamped = std::clamp(scale, 0.0f, 2.0f);
    if (std::fabs(clamped - 1.0f) > 0.001f && !ensure_hitstop_hooks(error)) {
        return false;
    }
    g_ca.npc_hitstop_scale.store(clamped, std::memory_order_release);
    return true;
}

float get_npc_hitstop_scale() noexcept {
    return g_ca.npc_hitstop_scale.load(std::memory_order_acquire);
}

bool set_player_attack_anim_speed(float speed, std::string& error) {
    if (!std::isfinite(speed)) {
        error = "player_attack_anim_speed must be finite";
        return false;
    }
    const float clamped = std::clamp(speed, 0.5f, 3.0f);
    if (std::fabs(clamped - 1.0f) > 0.001f && !ensure_anim_speed_hooks(error)) {
        return false;
    }
    g_ca.player_attack_anim_speed.store(clamped, std::memory_order_release);
    return true;
}

float get_player_attack_anim_speed() noexcept {
    return g_ca.player_attack_anim_speed.load(std::memory_order_acquire);
}

bool set_player_recovery_speed(float speed, std::string& error) {
    if (!std::isfinite(speed)) {
        error = "player_recovery_speed must be finite";
        return false;
    }
    const float clamped = std::clamp(speed, 1.0f, 3.0f);
    if (clamped > 1.001f && !ensure_anim_speed_hooks(error)) {
        return false;
    }
    g_ca.player_recovery_speed.store(clamped, std::memory_order_release);
    return true;
}

float get_player_recovery_speed() noexcept {
    return g_ca.player_recovery_speed.load(std::memory_order_acquire);
}

bool set_npc_hit_reaction_speed(float speed, std::string& error) {
    if (!std::isfinite(speed)) {
        error = "npc_hit_reaction_speed must be finite";
        return false;
    }
    const float clamped = std::clamp(speed, 1.0f, 4.0f);
    if (clamped > 1.001f && !ensure_anim_speed_hooks(error)) {
        return false;
    }
    g_ca.npc_hit_reaction_speed.store(clamped, std::memory_order_release);
    return true;
}

float get_npc_hit_reaction_speed() noexcept {
    return g_ca.npc_hit_reaction_speed.load(std::memory_order_acquire);
}

bool set_attack_cancel_window_scale(float scale, std::string& error) {
    if (!std::isfinite(scale)) {
        error = "attack_cancel_window_scale must be finite";
        return false;
    }
    const float clamped = std::clamp(scale, 0.0f, 1.0f);
    if (clamped < 0.999f && !ensure_can_branch_hook(error)) {
        return false;
    }
    g_ca.attack_cancel_window_scale.store(clamped, std::memory_order_release);
    return true;
}

float get_attack_cancel_window_scale() noexcept {
    return g_ca.attack_cancel_window_scale.load(std::memory_order_acquire);
}

bool set_suppress_combat_camera_lock(bool enabled, std::string& error) {
    if (enabled && !ensure_cam_lock_hooks(error)) {
        return false;
    }
    g_ca.suppress_combat_camera_lock.store(enabled, std::memory_order_release);
    return true;
}

bool get_suppress_combat_camera_lock() noexcept {
    return g_ca.suppress_combat_camera_lock.load(std::memory_order_acquire);
}

bool set_suppress_forced_attack_rotation(bool enabled, std::string& error) {
    if (enabled && !ensure_forced_rotation_hook(error)) {
        return false;
    }
    g_ca.suppress_forced_attack_rotation.store(enabled, std::memory_order_release);
    return true;
}

bool get_suppress_forced_attack_rotation() noexcept {
    return g_ca.suppress_forced_attack_rotation.load(std::memory_order_acquire);
}

bool set_suppress_all_combat_hitstop(bool enabled, std::string& error) {
    if (enabled && !ensure_hitstop_hooks(error)) {
        return false;
    }
    g_ca.suppress_all_combat_hitstop.store(enabled, std::memory_order_release);
    return true;
}

bool get_suppress_all_combat_hitstop() noexcept {
    return g_ca.suppress_all_combat_hitstop.load(std::memory_order_acquire);
}

bool set_suppress_all_combat_camera_cuts(bool enabled, std::string& error) {
    if (enabled && !ensure_cam_lock_hooks(error)) {
        return false;
    }
    g_ca.suppress_all_combat_camera_cuts.store(enabled, std::memory_order_release);
    return true;
}

bool get_suppress_all_combat_camera_cuts() noexcept {
    return g_ca.suppress_all_combat_camera_cuts.load(std::memory_order_acquire);
}

void record_combat_activity(bool is_lethal) noexcept {
    const uint64_t now = steady_ms_now();
    g_ca.last_combat_activity_ms.store(now, std::memory_order_release);
    if (is_lethal) {
        g_ca.last_lethal_activity_ms.store(now, std::memory_order_release);
    }
}

bool is_recent_combat_activity(uint64_t window_ms) noexcept {
    const uint64_t last = g_ca.last_combat_activity_ms.load(std::memory_order_acquire);
    if (last == 0ULL) return false;
    const uint64_t now = steady_ms_now();
    return now >= last && (now - last) <= window_ms;
}

bool is_recent_lethal_activity(uint64_t window_ms) noexcept {
    const uint64_t last = g_ca.last_lethal_activity_ms.load(std::memory_order_acquire);
    if (last == 0ULL) return false;
    const uint64_t now = steady_ms_now();
    return now >= last && (now - last) <= window_ms;
}

bool is_actor_in_attack_action(std::uintptr_t actor) noexcept {
    if (!g_ca.actor_offs.resolved) {
        SrwExclusiveGuard lk(g_ca.init_lock);
        resolve_actor_offsets_locked();
    }
    return seh_is_actor_in_attack_action_impl(actor, g_ca.actor_offs.off_comp);
}

void get_snapshot(CombatAnimSnapshot& out) noexcept {
    out.reduce_hit_reactions_mode = g_ca.reduce_hit_reactions_mode.load(std::memory_order_acquire);
    out.no_kill_animations = g_ca.no_kill_animations.load(std::memory_order_acquire);
    out.hit_reaction_duration_scale = g_ca.hit_reaction_duration_scale.load(std::memory_order_acquire);
    out.hit_pushback_scale = g_ca.hit_pushback_scale.load(std::memory_order_acquire);
    out.disable_finisher_grabs = g_ca.disable_finisher_grabs.load(std::memory_order_acquire);
    out.finisher_hp_threshold = g_ca.finisher_hp_threshold.load(std::memory_order_acquire);
    out.player_hitstop_scale = g_ca.player_hitstop_scale.load(std::memory_order_acquire);
    out.npc_hitstop_scale = g_ca.npc_hitstop_scale.load(std::memory_order_acquire);
    out.player_attack_anim_speed = g_ca.player_attack_anim_speed.load(std::memory_order_acquire);
    out.player_recovery_speed = g_ca.player_recovery_speed.load(std::memory_order_acquire);
    out.npc_hit_reaction_speed = g_ca.npc_hit_reaction_speed.load(std::memory_order_acquire);
    out.attack_cancel_window_scale = g_ca.attack_cancel_window_scale.load(std::memory_order_acquire);
    out.suppress_combat_camera_lock = g_ca.suppress_combat_camera_lock.load(std::memory_order_acquire);
    out.suppress_forced_attack_rotation = g_ca.suppress_forced_attack_rotation.load(std::memory_order_acquire);
    out.server_reactions_stripped = g_ca.server_reactions_stripped.load(std::memory_order_relaxed);
    out.reaction_anims_blocked = g_ca.reaction_anims_blocked.load(std::memory_order_relaxed);
    out.finisher_grabs_blocked = g_ca.finisher_grabs_blocked.load(std::memory_order_relaxed);
    out.hitstops_scaled = g_ca.hitstops_scaled.load(std::memory_order_relaxed);
    out.camera_locks_suppressed = g_ca.camera_locks_suppressed.load(std::memory_order_relaxed);
    out.forced_rotations_suppressed = g_ca.forced_rotations_suppressed.load(std::memory_order_relaxed);
}

void reset() noexcept {
    g_ca.reduce_hit_reactions_mode.store(0, std::memory_order_release);
    g_ca.no_kill_animations.store(false, std::memory_order_release);
    g_ca.hit_reaction_duration_scale.store(1.0f, std::memory_order_release);
    g_ca.hit_pushback_scale.store(1.0f, std::memory_order_release);
    g_ca.disable_finisher_grabs.store(0, std::memory_order_release);
    g_ca.finisher_hp_threshold.store(0.25f, std::memory_order_release);
    g_ca.player_hitstop_scale.store(1.0f, std::memory_order_release);
    g_ca.npc_hitstop_scale.store(1.0f, std::memory_order_release);
    g_ca.player_attack_anim_speed.store(1.0f, std::memory_order_release);
    g_ca.player_recovery_speed.store(1.0f, std::memory_order_release);
    g_ca.npc_hit_reaction_speed.store(1.0f, std::memory_order_release);
    g_ca.attack_cancel_window_scale.store(1.0f, std::memory_order_release);
    g_ca.suppress_combat_camera_lock.store(false, std::memory_order_release);
    g_ca.suppress_forced_attack_rotation.store(false, std::memory_order_release);
    g_ca.suppress_all_combat_hitstop.store(false, std::memory_order_release);
    g_ca.suppress_all_combat_camera_cuts.store(false, std::memory_order_release);
    g_ca.last_combat_activity_ms.store(0ULL, std::memory_order_release);
    g_ca.last_lethal_activity_ms.store(0ULL, std::memory_order_release);
    g_ca.server_reactions_stripped.store(0u, std::memory_order_relaxed);
    g_ca.reaction_anims_blocked.store(0u, std::memory_order_relaxed);
    g_ca.finisher_grabs_blocked.store(0u, std::memory_order_relaxed);
    g_ca.hitstops_scaled.store(0u, std::memory_order_relaxed);
    g_ca.camera_locks_suppressed.store(0u, std::memory_order_relaxed);
    g_ca.forced_rotations_suppressed.store(0u, std::memory_order_relaxed);
}

#else

bool set_reduce_hit_reactions_mode(int32_t, std::string& e) { e = "CDAL hooks disabled"; return false; }
int32_t get_reduce_hit_reactions_mode() noexcept { return 0; }

bool set_no_kill_animations(bool, std::string& e) { e = "CDAL hooks disabled"; return false; }
bool get_no_kill_animations() noexcept { return false; }

bool set_hit_reaction_duration_scale(float, std::string& e) { e = "CDAL hooks disabled"; return false; }
float get_hit_reaction_duration_scale() noexcept { return 1.0f; }

bool set_hit_pushback_scale(float, std::string& e) { e = "CDAL hooks disabled"; return false; }
float get_hit_pushback_scale() noexcept { return 1.0f; }

bool set_disable_finisher_grabs(int32_t, std::string& e) { e = "CDAL hooks disabled"; return false; }
int32_t get_disable_finisher_grabs() noexcept { return 0; }

bool set_finisher_hp_threshold(float, std::string& e) { e = "CDAL hooks disabled"; return false; }
float get_finisher_hp_threshold() noexcept { return 0.25f; }

bool set_player_hitstop_scale(float, std::string& e) { e = "CDAL hooks disabled"; return false; }
float get_player_hitstop_scale() noexcept { return 1.0f; }

bool set_npc_hitstop_scale(float, std::string& e) { e = "CDAL hooks disabled"; return false; }
float get_npc_hitstop_scale() noexcept { return 1.0f; }

bool set_player_attack_anim_speed(float, std::string& e) { e = "CDAL hooks disabled"; return false; }
float get_player_attack_anim_speed() noexcept { return 1.0f; }

bool set_player_recovery_speed(float, std::string& e) { e = "CDAL hooks disabled"; return false; }
float get_player_recovery_speed() noexcept { return 1.0f; }

bool set_npc_hit_reaction_speed(float, std::string& e) { e = "CDAL hooks disabled"; return false; }
float get_npc_hit_reaction_speed() noexcept { return 1.0f; }

bool set_attack_cancel_window_scale(float, std::string& e) { e = "CDAL hooks disabled"; return false; }
float get_attack_cancel_window_scale() noexcept { return 1.0f; }

bool set_suppress_combat_camera_lock(bool, std::string& e) { e = "CDAL hooks disabled"; return false; }
bool get_suppress_combat_camera_lock() noexcept { return false; }

bool set_suppress_forced_attack_rotation(bool, std::string& e) { e = "CDAL hooks disabled"; return false; }
bool get_suppress_forced_attack_rotation() noexcept { return false; }

bool set_suppress_all_combat_hitstop(bool, std::string& e) { e = "CDAL hooks disabled"; return false; }
bool get_suppress_all_combat_hitstop() noexcept { return false; }

bool set_suppress_all_combat_camera_cuts(bool, std::string& e) { e = "CDAL hooks disabled"; return false; }
bool get_suppress_all_combat_camera_cuts() noexcept { return false; }

void record_combat_activity(bool) noexcept {}
bool is_recent_combat_activity(uint64_t) noexcept { return false; }
bool is_recent_lethal_activity(uint64_t) noexcept { return false; }
bool is_actor_in_attack_action(std::uintptr_t) noexcept { return false; }

void get_snapshot(CombatAnimSnapshot& out) noexcept { out = CombatAnimSnapshot{}; }
void reset() noexcept {}

#endif
}  // namespace bsx::lua::combat_anim_runtime
