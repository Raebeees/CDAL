// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <bsx/bsx.h>
#include "service.h"
#include "free_cam_aim.hpp"
#include <bsx/status.h>
#include <bsx/world.h>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace bsx::lua {
namespace rules { struct Rule; }
enum class PolicyId;
struct Policies;
struct Limits {
    std::size_t memory_bytes = 64 * 1024 * 1024;
    std::size_t disk_bytes = 4 * 1024 * 1024;
    std::chrono::milliseconds callback_time{50};
    bool enable_jit = true;
    bool hot_reload = true;
    bool snapshot_provider = true;
    bool server_commands = false;
    bool dev_mode = false;
    std::wstring dev_bridge_pipe;
};

struct Address { std::uintptr_t value = 0; std::string status; };
struct Value { bool ok = false; std::uint64_t value = 0; std::string status; };  // offset IDs
using PackResults = std::map<std::string, Address, std::less<>>;

struct SnapshotActor {
    std::uintptr_t address = 0;
    uint32_t key = 0;
    bool controlled = false;
    bool dead = false;
    bool has_dead = false;
    bool has_position = false;
    double position[3]{};
    bool has_yaw = false;
    double yaw_deg = 0.0;
    bool has_character_row = false;
    uint16_t character_row = 0;
    bool has_faction = false;
    uint16_t faction = 0;
    uint8_t kind = 0; // 0 = other, 1 = normal, 2 = child
    bool has_character_name = false;
    std::string character_name;
    bool has_display_name = false;
    std::string display_name;
};

struct FocusedPlayerSnapshot {
    uint64_t sequence = 0;
    std::uintptr_t primary_actor = 0; // internal comparison token only; never exposed to Lua
    std::uintptr_t actor = 0;         // internal comparison token only; never exposed to Lua
    uint32_t key = 0;
    uint16_t character_row = 0;
    bool has_character_name = false;
    std::string character_name;
    bool has_display_name = false;
    std::string display_name;
    double position[3]{};
    bool has_yaw = false;
    double yaw_deg = 0.0;
    uint8_t kind = 0; // 1 = normal, 2 = child
    bool split = false;
};

struct TargetSnapshot {
    uint32_t actor_key = 0;
    uint64_t sequence = 0;
    uint64_t age_ms = 0;
    bool available = false;
};

struct ItemSearchHit {
    uint16_t row = 0;
    uint32_t key = 0;
    std::string internal_name;
    std::string display_name;
    int64_t max_stack = 0;
    uint16_t max_durability = 0;
    bool dyeable = false;
    bool has_cooldown = false;
    int64_t cooldown_ms = 0;
};

enum class DataTableKind : uint8_t {
    Characters = 0,
    Skills = 1,
    Buffs = 2,
    Quests = 3,
    Stores = 4,
    CraftTools = 5,
    Recipes = 6,
    Items = 7,
    Categories = 8,
};

struct TableRowHit {
    uint32_t row = 0;
    uint32_t key = 0;
    std::string internal_name;
    std::string display_name;
    bool has_is_farm_animal = false;
    bool is_farm_animal = false;
    bool has_status_group_row = false;
    uint16_t status_group_row = 0;
    bool has_apply_type = false;
    uint8_t apply_type = 0;
    bool has_use_global_timer = false;
    bool use_global_timer = false;
    bool has_min_level = false;
    int32_t min_level = 0;
    bool has_max_level = false;
    int32_t max_level = 0;
    bool has_is_blocked = false;
    bool is_blocked = false;
    bool has_fixed_price = false;
    bool fixed_price = false;
    bool has_store_type = false;
    uint8_t store_type = 0;
    bool has_reduce_price_by_looted_dead_body = false;
    bool reduce_price_by_looted_dead_body = false;
    bool has_reset_day = false;
    int32_t reset_day = 0;
    bool has_reset_hour = false;
    int32_t reset_hour = 0;
    bool has_sellable_stock_count = false;
    int32_t sellable_stock_count = 0;
    bool has_buyable_stock_count = false;
    int32_t buyable_stock_count = 0;
    bool has_sell_percents = false;
    int64_t sell_percents = 0;
    bool has_craft_tool_group_row = false;
    uint16_t craft_tool_group_row = 0;
    bool has_fail_item_row = false;
    uint16_t fail_item_row = 0;
    bool has_craft_tool_row = false;
    uint16_t craft_tool_row = 0;
    bool has_required_knowledge_row = false;
    uint16_t required_knowledge_row = 0;
    bool has_item_consume_type = false;
    uint8_t item_consume_type = 0;
    bool has_apply_enchant_level = false;
    bool apply_enchant_level = false;
    bool has_fixed_material_count = false;
    uint32_t fixed_material_count = 0;
    bool has_category_row = false;
    uint16_t category_row = 0;
    bool has_item_type = false;
    uint8_t item_type = 0;
    bool has_max_stack = false;
    int64_t max_stack = 0;
    bool has_max_durability = false;
    uint16_t max_durability = 0;
    bool has_dyeable = false;
    bool dyeable = false;
};

struct StoreTweakFields {
    bool set_sell_percents = false;
    int64_t sell_percents = 0;
    bool set_sellable_stock_count = false;
    int32_t sellable_stock_count = 0;
    bool set_buyable_stock_count = false;
    int32_t buyable_stock_count = 0;
    bool set_is_blocked = false;
    bool is_blocked = false;
    bool set_fixed_price = false;
    bool fixed_price = false;
    bool set_reset_day = false;
    int32_t reset_day = 0;
    bool set_reset_hour = false;
    int32_t reset_hour = 0;
};

struct BuffTweakFields {
    bool set_min_level = false;
    int32_t min_level = 0;
    bool set_max_level = false;
    int32_t max_level = 0;
    bool set_use_global_timer = false;
    bool use_global_timer = false;
};

struct CraftToolTweakFields {
    bool set_is_blocked = false;
    bool is_blocked = false;
    bool set_fail_item_row = false;
    uint16_t fail_item_row = 0;
};

struct RecipeTweakFields {
    bool set_craft_tool_row = false;
    uint16_t craft_tool_row = 0;
    bool set_required_knowledge_row = false;
    uint16_t required_knowledge_row = 0;
    bool set_apply_enchant_level = false;
    bool apply_enchant_level = false;
    bool set_material_count_scale = false;
    float material_count_scale = 1.0f;
    std::vector<int64_t> material_counts;
};

struct DyeColorGroupEntry {
    uint32_t row = 0;
    uint32_t key = 0;
    std::string internal_name;
    bool is_blocked = false;
    uint32_t color_count = 0;
};

struct DyeTexturePaletteEntry {
    uint32_t row = 0;
    uint16_t key = 0;
    std::string internal_name;
    bool is_blocked = false;
    uint32_t texture_set_index = 0;
    uint32_t texture_set_count = 0;
};

struct ActionWindow {
    float start, end;
    uint8_t tag, padding[3];
};

// HP values are thousandths. -1 means the corresponding read was unavailable.
struct DamageResult {
    enum class State { Pending, Stale, Unavailable, Rejected, Applied, Fault, NoScope };
    State state = State::Pending;
    uint32_t target = 0;
    int64_t before = -1, after = -1;
    bool dead = false;
    const char* fault_stage = nullptr; // Static diagnostic label only.
    uint32_t wait_ms = 0;
    bool requested_pass = false;
};

struct ActionSample {
    uint32_t actor_key = 0;
    float elapsed = 0.0f;
    float duration = 0.0f;
    bool attack = false, recovery = false;
    uint8_t count = 0;
    std::array<ActionWindow, 64> windows{};
};

struct WorldSnapshot {
    bool focus_split = false;
    uint64_t sequence = 0;
    std::uintptr_t controlled = 0;
    uint32_t controlled_key = 0;
    uint32_t total_count = 0;
    bool truncated = false;
    bool has_controlled_dead = false;
    bool controlled_dead = false;
    bool has_cutscene = false;
    bool in_cutscene = false;
    uint64_t cutscene_handle = 0;
    bool has_controlled_character_row = false;
    uint16_t controlled_character_row = 0;
    bool has_controlled_faction = false;
    uint16_t controlled_faction = 0;
    bool has_controlled_character_name = false;
    std::string controlled_character_name;
    bool has_controlled_display_name = false;
    std::string controlled_display_name;
    bool has_in_safe_zone = false;
    bool in_safe_zone = false;
    bool has_in_town = false;
    bool in_town = false;
    bool has_in_battle = false;
    bool in_battle = false;
    bool has_weapon_out = false;
    bool weapon_out = false;
    bool has_in_cc_state = false;
    bool in_cc_state = false;
    bool has_weight_level = false;
    int32_t weight_level = 0;
    bool has_wanted_level = false;
    int32_t wanted_level = 0;
    bool has_weather_mask = false;
    uint32_t weather_mask = 0;
    bool has_active_slot = false;
    uint32_t active_slot_key = 0;
    uint32_t active_slot_occurrence = 0;
    uint8_t has_weather_ctrl = 0;
    uint32_t weather_override_count = 0;
    float weather_precipitation = 0.0f;
    float weather_humidity = 0.0f;
    float weather_cloudiness = 0.0f;
    float weather_wind_direction = 0.0f;
    float weather_wind_speed = 0.0f;
    std::vector<SnapshotActor> actors;
    uint64_t age_ms = 0;
};

struct StatSnapshot {
    uint32_t stat_id = 0;
    int64_t current = 0;
    int64_t stored = 0;
    int64_t base_max = 0;
    int64_t override_max = 0;
    int64_t max = 0;
    uint16_t remainder = 0;
};

struct MapMarkerSnapshot {
    bool valid = false;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    uint64_t sequence = 0;
    uint64_t age_ms = 0;
};

struct CameraPoseSnapshot {
    bool valid = false;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float fwd_x = 0.0f, fwd_y = 0.0f, fwd_z = 1.0f;
    float right_x = 1.0f, right_y = 0.0f, right_z = 0.0f;
    float up_x = 0.0f, up_y = 1.0f, up_z = 0.0f;
    float fov = 0.0f;
    float roll_deg = 0.0f;
    bool has_proj = false;
    float proj_x = 0.0f;
    float proj_y = 0.0f;
};
struct VfxAvailability {
    bool available = false;
    bool can_spawn = false;
    bool can_transform = false;
    bool can_stop = false;
    bool can_catalog = false;
    bool can_sockets = false;
    std::string reason;
    bool can_playback = false;
    bool can_restart = false;
    bool can_looping = false;
    bool can_tether = false;
    bool can_set_target = false;
    bool can_gpu_sync = false;
    bool can_params = false;
    std::string last_error;
    uint32_t failed_spawns = 0;
};
struct VfxCatalogEntry {
    uint32_t row = 0;
    std::string path;
    std::string kind;
};
struct VfxSpawnParams {
    std::string path;
    bool has_pos = false;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    bool has_rot = false;
    float qx = 0.0f, qy = 0.0f, qz = 0.0f, qw = 1.0f;
    float scale_x = 1.0f, scale_y = 1.0f, scale_z = 1.0f;
    std::uintptr_t attach_actor = 0;
    std::string bone;
    float offset_x = 0.0f, offset_y = 0.0f, offset_z = 0.0f;
    float duration = 0.0f;
    std::uintptr_t target_actor = 0;
    std::string target_bone;
    bool has_speed = false;
    float speed = 1.0f;
    bool has_looping = false;
    bool looping = false;
    bool paused = false;
    bool has_color = false;
    float color_r = 1.0f, color_g = 1.0f, color_b = 1.0f;
    bool has_emissive = false;
    float emissive_r = 1.0f, emissive_g = 1.0f, emissive_b = 1.0f;
    bool has_opacity = false;
    float opacity = 1.0f;
    bool has_spawn_count = false;
    uint32_t spawn_count = 0;
    bool has_particle_scale = false;
    float particle_scale = 1.0f;
    bool has_lifetime = false;
    float lifetime = 1.0f;
};
struct VfxTransformParams {
    bool has_pos = false;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    bool has_rot = false;
    float qx = 0.0f, qy = 0.0f, qz = 0.0f, qw = 1.0f;
    bool has_scale = false;
    float scale_x = 1.0f, scale_y = 1.0f, scale_z = 1.0f;
};
struct VfxSocketTransform {
    bool valid = false;
    bool matched = false;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float qx = 0.0f, qy = 0.0f, qz = 0.0f, qw = 1.0f;
    float sx = 1.0f, sy = 1.0f, sz = 1.0f;
};
struct VfxActiveInfo {
    uint64_t id = 0;
    std::string path;
    bool alive = false;
    bool pending = false;
    std::uintptr_t attach_actor = 0;
    std::string bone;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float scale = 1.0f;
    bool prepared = false;
    bool attached = false;
    bool cpu_active = false;
    bool gpu_active = false;
    float age = 0.0f;
    float duration = 0.0f;
    float rate = 1.0f;
    bool looping = false;
    bool paused = false;
    uint32_t emitter_count = 0;
    uint32_t gpu_emitter_count = 0;
    std::uintptr_t target_actor = 0;
    std::string target_bone;
    bool world_valid = false;
    float qx = 0.0f, qy = 0.0f, qz = 0.0f, qw = 1.0f;
    float local_x = 0.0f, local_y = 0.0f, local_z = 0.0f;
    bool parent_valid = false;
    float parent_x = 0.0f, parent_y = 0.0f, parent_z = 0.0f;
    float parent_qx = 0.0f, parent_qy = 0.0f, parent_qz = 0.0f, parent_qw = 1.0f;
    float parent_sx = 1.0f, parent_sy = 1.0f, parent_sz = 1.0f;
};

struct CameraDofConfig {
    bool override_active = false;
    bool enabled = false;
    float focus_distance = 5.0f;
    float focal_length = 35.0f;
    float aperture = 2.8f;
    float bokeh_size = 4.0f;
    bool live_valid = false;
    bool live_enabled = false;
    float live_focus_distance = 0.0f;
    float live_focal_length = 0.0f;
    float live_aperture = 0.0f;
    float live_bokeh_size = 0.0f;
};

enum class Wave21EventKind : uint32_t {
    FishingResult = 1,
    LootPickup = 2,
    SkillLearned = 3,
    SkillReset = 4,
    PetSummoned = 5,
    QuestDialogue = 6,
    JournalUnlocked = 7,
    MinigameRecord = 8,
    BossRushEvent = 9,
    CombatDamage = 10,
    AttackHit = 11,
    Kill = 12,
    JustAction = 13,
    GroggyChanged = 14,
    BuffApplied = 15,
    BuffRemoved = 16,
    InteractionRequest = 17,
    InteractionReceived = 18,
    InteractionResult = 19,
};

inline constexpr uint32_t ability_damage_flag = 32u;
struct Wave21EventRecord {
    Wave21EventKind kind = Wave21EventKind::FishingResult;
    uint32_t u32_a = 0;
    uint32_t u32_b = 0;
    uint32_t u32_c = 0;
    int32_t i32_a = 0;
    int32_t i32_b = 0;
    uint64_t u64_a = 0;
    float f32_a = 0.0f;
    uint8_t b0 = 0;
    uint8_t b1 = 0;
    char text0[64]{};
    char text1[64]{};
};

struct ObservedPetEntry {
    uint64_t mercenary_no = 0;
    uint32_t actor_key = 0;
    std::string last_action;
};

struct RaycastHit {
    bool hit = false;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float distance = 0.0f;
};

struct RaycastSegmentResult {
    bool hit = false;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float nx = 0.0f, ny = 0.0f, nz = 0.0f;
    float distance = 0.0f;
    float fraction = 1.0f;
    uint32_t actor_key = 0;
};

struct AppearancePartEntry {
    uint32_t key = 0;
    std::string name;
    int8_t override_mode = -1; // -1 = native, 0 = hide, 1 = show
    float last_native = -1.0f;
};

struct CustomizationRecord {
    bool valid = false;
    std::vector<std::pair<uint32_t, uint8_t>> mesh_parts;
    std::vector<std::pair<uint32_t, uint8_t>> decorations;
};

struct PlayerStateSnapshot {
    bool has_in_safe_zone = false;
    bool in_safe_zone = false;
    bool has_in_town = false;
    bool in_town = false;
    bool has_in_battle = false;
    bool in_battle = false;
    bool has_weapon_out = false;
    bool weapon_out = false;
    bool has_in_cc_state = false;
    bool in_cc_state = false;
    bool has_weight_level = false;
    int32_t weight_level = 0;
    bool has_wanted_level = false;
    int32_t wanted_level = 0;
};

struct InputBlockFlags {
    bool valid = false;
    uint8_t move_blocked = 0;
    uint8_t mode = 0;
    uint8_t expected_mode = 8;
    bool capture_keyboard = false;
    bool capture_mouse = false;
    bool capture_camera = false;
};

struct ActiveBuffEntry {
    uint16_t buff_row = 0xFFFFu;
    uint16_t skill_row = 0xFFFFu;
    uint32_t sub_index = 0;
    int32_t level = 0;
    bool is_skill = false;
    std::string name;
    uint32_t uid = 0;
};

struct StatBonusEntry {
    uint32_t stat_id = 0;
    int64_t delta = 0;
    std::string name;
};

struct AudioAvailability {
    bool available = false;
    bool initialized = false;
    bool has_post = false;
    bool has_stop = false;
    bool has_rtpc = false;
    bool has_state = false;
    bool has_switch = false;
    uint32_t observed_count = 0;
    bool has_catalog = false;
    uint32_t catalog_count = 0;
    uint32_t observed_event_count = 0;
};

struct UiStateSnapshot {
    bool available = false;
    bool world_map_open = false;
    bool main_menu_open = false;
    bool menu_open = false;
    float menu_time_scale = 1.0f;
    uint32_t active_control_count = 0;
};

struct AudioCatalogEntry {
    uint32_t event_id = 0;
    std::string name;
};

struct AudioObservedEvent {
    uint32_t event_id = 0;
    std::string name;
    uint64_t obj_id = 0;
    uint32_t count = 0;
};

struct QuestStatusEntry {
    uint32_t key = 0;
    bool has_row = false;
    uint32_t row = 0;
    uint8_t state = 0;
    bool started = false;
    bool completed = false;
    uint64_t completion_seconds = 0;
    std::string name;
    std::string display_name;
};

struct SubLevelEntry {
    uint32_t key = 0;
    int32_t level = 0;
    bool has_bounds = false;
    int32_t min_level = 0;
    int32_t max_level = 0;
};

struct EquippedDyeRecord {
    uint32_t color_id = 0;
    uint16_t sub_index = 0;
    uint8_t channel = 0;
    uint8_t params[6]{};
};

struct EquippedItemDyes {
    uint16_t slot_tag = 0;
    uint16_t item_row = 0xFFFFu;
    std::vector<EquippedDyeRecord> dyes;
};

struct VisualEquipItemRecord {
    uint16_t item_row = 0xFFFFu;
    uint16_t sub_slot = 0;
};

struct VisualEquipSlotEntry {
    uint16_t slot_tag = 0;
    std::vector<VisualEquipItemRecord> items;
};

struct WeatherAtmosphereOpts {
    float fog = -1.0f;
    float cloud_density = -1.0f;
    float cloud_alpha = -1.0f;
    float cloud_speed = -1.0f;
    float cloud_thickness = -1.0f;
    float sun_brightness = -1.0f;
    float wetness = -1.0f;
    float dust = -1.0f;
};

struct CameraRigConfig {
    float distance_scale = 1.0f;
    float offset_x = 0.0f;
    float offset_y = 0.0f;
    float offset_z = 0.0f;
    float yaw_speed = 1.0f;
    float pitch_speed = 1.0f;
    bool has_input_damping = false;
    float input_damping = 0.0f;
    bool has_pivot_smoothing = false;
    float pivot_smoothing = 0.0f;
    float sway_scale = 1.0f;
    bool pitch_zoom = true;
    bool camera_shake = true;
};

struct GamepadCameraConfig {
    float sensitivity_x = 1.0f;
    float sensitivity_y = 1.0f;
    bool has_inner_deadzone = false;
    float inner_deadzone = 0.15f;
    float outer_deadzone = 0.0f;
    float curve = 1.0f;
    bool native_deadzone_available = false;
};

struct HudElementState {
    std::string name;
    bool found = false;
    bool has_override = false;
    bool visible = true;
};

struct BloodSettingsConfig {
    float decal_lifetime_scale = 1.0f;
    float decal_fade_scale = 1.0f;
    float splatter_scale = 1.0f;
    float splatter_lifetime_scale = 1.0f;
    float pool_scale = 1.0f;
    bool player_only = false;
    bool npc_only = false;
    bool wash_off_enabled = false;
    bool wash_off_available = false;
    uint32_t active_decals_observed = 0;
    float pool_lifetime_scale = 1.0f;
    int32_t max_body_decals = 6;
    bool hooks_ready = false;
    uint32_t body_decals_created = 0;
    uint32_t blood_effects_matched = 0;
    uint32_t ground_decals_matched = 0;
    uint32_t decal_emitters_extended = 0;
    float droplet_count_scale = 1.0f;
    float spray_velocity_scale = 1.0f;
    float gravity_scale = 1.0f;
    float sim_speed_scale = 1.0f;
    float opacity_scale = 1.0f;
    bool decal_all_surfaces = false;
    float wetness_duration_scale = 1.0f;
    // Runtime blood visuals & crispness (append-only)
    bool crisp_blood_decals = false;
    float blood_tint_r = -1.0f;
    float blood_tint_g = -1.0f;
    float blood_tint_b = -1.0f;
    float body_wet_gloss = -1.0f;
    float body_stain_opacity = -1.0f;
    float body_slope_sharpness = -1.0f;
    float body_blood_scale = 1.0f;
    uint32_t body_blood_instances_tuned = 0;
    // Full Creative Control Blood & Gore (append-only)
    bool unlimited_blood_pools = false;
    int32_t multi_hit_blood_count = 3;
    float weapon_blood_lifetime_scale = 1.0f;
    float weapon_blood_opacity_scale = 1.0f;
    bool player_attacker_spatter = false;
    float player_spatter_intensity = 1.0f;
    float player_blood_duration_sec = 90.0f;
    bool spawn_hit_blood_pools = false;
    bool corpse_bleed_pools = false;
    bool arterial_spray_bursts = false;
    bool bloody_footprints = false;
    int32_t max_spawned_blood_pools = 128;
    float spawned_blood_scale = 1.0f;
    uint32_t spawned_blood_active = 0;
    uint32_t spawned_blood_total = 0;
    uint32_t player_spatters_applied = 0;
    uint32_t pool_evictions_blocked = 0;
    uint32_t popin_refreshes = 0;
    uint32_t footprints_spawned = 0;
};

struct DestructionSettingsConfig {
    bool persistent = false;
    bool full_physics_debris = false;
    float lifetime_scale = 1.0f;
    int32_t max_pieces = 100000;
    float debris_fade_scale = 1.0f;
    float distance_scale = 1.0f;
    int32_t fragility = 0;
    bool easy_shatter = false;
    float world_gravity_scale = 1.0f;
    uint32_t breakable_checks_boosted = 0;
    float contact_break_scale = 1.0f;
    float debris_scatter_scale = 1.0f;
    uint32_t breaks_triggered = 0;
    uint32_t contact_breaks_triggered = 0;
    float debris_gravity_factor = 1.0f;
    float debris_linear_damping = -1.0f;
    float debris_angular_damping = -1.0f;
    uint32_t debris_bodies_tuned = 0;
    float debris_mass = -1.0f;
    float destruction_damage_scale = 1.0f;
    bool one_hit_destroy = false;
    float chain_reaction_scale = 1.0f;
    bool debris_no_cull = false;
    float debris_restitution = -1.0f;
    float debris_friction = -1.0f;
    float debris_max_linear_speed = -1.0f;
    float debris_max_angular_speed = -1.0f;
    float debris_density = -1.0f;
    float air_density = -1.0f;
    uint32_t attack_impulses_boosted = 0;
    uint32_t radial_breaks_triggered = 0;
    // Disabled destructible unlock (append-only)
    int32_t unlock_disabled_destructibles = 0;
    uint32_t disabled_destructibles_unlocked = 0;
};

struct RagdollStateConfig {
    bool available = false;
    std::vector<int32_t> observed_presets;
    int32_t last_preset = -1;
};

struct RagdollTuningConfig {
    bool available = false;
    float impulse_scale = 1.0f;
    float horizontal_scale = 1.0f;
    float upward_lift = 0.0f;
    float velocity_scale = 1.0f;
    float transition_scale = 1.0f;
    float corpse_lifetime_sec = 10.0f;
    int32_t max_dead_bodies = 30;
    uint32_t observed_impulses = 0;
    uint32_t observed_ragdolls = 0;
    bool instant_free_fall = false;
    float motor_stiffness = 1.0f;
    bool never_freeze = false;
    bool unclamp_speed = false;
    float death_launch_scale = 1.0f;
    float gravity_factor = 1.0f;
    float linear_damping = -1.0f;
    float angular_damping = -1.0f;
    bool physics_world_ready = false;
    uint32_t impulses_applied = 0;
    // Stage 1-3 realistic ragdolls, hit flinches, and living ProcessFall trips
    bool frame0_death_ragdoll = false;
    bool no_kill_animations = false;
    bool bypass_fatal_bleedout = false;
    int32_t suppress_kill_slowmo = 0;
    int32_t suppress_finisher_camera = 0;
    bool hit_flinch_enabled = false;
    int32_t hit_flinch_preset = 7;
    float hit_flinch_duration = 0.28f;
    float hit_flinch_stiffness = 0.45f;
    float hit_flinch_impulse = 2.5f;
    float hit_flinch_cooldown = 0.35f;
    bool heavy_hit_trips = false;
    float heavy_hit_min_damage = 40.0f;
    float heavy_hit_chance = 0.35f;
    float heavy_hit_cooldown = 3.0f;
    float heavy_hit_impulse = 4.5f;
    bool sprint_bump_trips = false;
    int32_t sprint_bump_target = 0;
    float sprint_bump_min_speed = 5.2f;
    float sprint_bump_cooldown = 3.0f;
    float sprint_bump_impulse = 5.0f;
    uint32_t frame0_deaths_triggered = 0;
    uint32_t fatal_bypasses = 0;
    uint32_t slowmo_suppressed = 0;
    uint32_t camera_cuts_suppressed = 0;
    uint32_t hit_flinches_triggered = 0;
    uint32_t living_falls_triggered = 0;
    uint32_t corpses_protected = 0;
    uint32_t kill_anims_blocked = 0;
    int32_t reduce_hit_reactions = 0;
    uint32_t hit_reactions_reduced = 0;
    // Phase 11 combat, hit-reaction, hitstop, speed, cancel, camera-lock & Havok motor/collision tuning
    float hit_reaction_duration_scale = 1.0f;
    float hit_pushback_scale = 1.0f;
    int32_t disable_finisher_grabs = 0;
    float finisher_hp_threshold = 0.25f;
    float player_hitstop_scale = 1.0f;
    float npc_hitstop_scale = 1.0f;
    float player_attack_anim_speed = 1.0f;
    float player_recovery_speed = 1.0f;
    float npc_hit_reaction_speed = 1.0f;
    float attack_cancel_window_scale = 1.0f;
    bool suppress_combat_camera_lock = false;
    bool suppress_forced_attack_rotation = false;
    float motor_tau_scale = 1.0f;
    float motor_damping_scale = 1.0f;
    float motor_max_force_scale = 1.0f;
    float hierarchy_gain_scale = 1.0f;
    int32_t impulse_mode = 0;
    float directional_falloff = -1.0f;
    float point_falloff = -1.0f;
    bool corpse_piling = false;
    bool debris_hits_ragdolls = false;
    bool debris_hits_npcs = false;
    bool corpses_hit_npcs = false;
    float bowling_trip_threshold = 0.0f;
    uint32_t bodies_blasted = 0;
    uint32_t bowling_trips_triggered = 0;
    uint32_t bone_impulses_applied = 0;
    uint32_t server_reactions_stripped = 0;
    uint32_t reaction_anims_blocked = 0;
    uint32_t finisher_grabs_blocked = 0;
    uint32_t hitstops_scaled = 0;
    uint32_t camera_locks_suppressed = 0;
    uint32_t forced_rotations_suppressed = 0;
};

// Internal queue identity. Owner 0 never authorizes a removal. A nonzero
// owner with both IDs unset denotes a clear for that script load only.
struct SpawnTarget {
    uint64_t owner = 0;
    uint32_t actor_key = 0;
    uint32_t summon_id = 0;

    template<class Record>
    bool matches(const Record& r) const noexcept {
        return owner && owner == r.spawn_owner &&
            ((!actor_key && !summon_id) || (actor_key == r.actor_key && summon_id == r.summon_id));
    }
};

template<class Records>
SpawnTarget find_owned_spawn(const Records& records, uint64_t owner, uint32_t key) noexcept {
    if (!owner || !key) return {};
    SpawnTarget result{};
    for (const auto& r : records) {
        if (r.spawn_owner != owner || (r.actor_key != key && r.summon_id != key)) continue;
        // A key can also be another record's summon ID. Reject ambiguous requests.
        if (result.owner || !r.actor_key || !r.summon_id) return {};
        result = {owner, r.actor_key, r.summon_id};
    }
    return result;
}

struct SpawnedActorInfo {
    uint32_t actor_key = 0;
    uint32_t summon_id = 0;
    uint32_t character_key = 0;
    uint8_t ally_group = 1;
    bool pacified = false;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    uint64_t spawn_owner = 0;
};

struct SpawnActorRequest {
    uint32_t character_key = 54104;
    uint8_t ally_group = 1; // 0 = friendly (summoner side), 1 = enemy (character side)
    bool pacify = true;
    bool has_pos = false;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float distance = 4.5f;
    bool has_yaw = false;
    float yaw_deg = 0.0f;
    uint32_t count = 1;
    uint64_t spawn_owner = 0;
};

struct SpawnPropRequest {
    std::string prefab_path;
    uint32_t gimmick_key = 0;
    bool has_pos = false;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float distance = 5.0f;
    bool has_yaw = false;
    float yaw_deg = 0.0f;
    float scale = 1.0f;
    uint32_t count = 1;
    float spacing = 1.5f;
    uint64_t spawn_owner = 0;
};

struct SpawnedPropInfo {
    uint32_t actor_key = 0;
    uint32_t summon_id = 0;
    uint32_t gimmick_key = 0;
    std::string prefab_path;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float yaw_deg = 0.0f;
    float scale = 1.0f;
    uint64_t spawn_owner = 0;
};

struct DestructiblePropEntry {
    uint32_t row = 0;
    uint32_t gimmick_key = 0;
    uint16_t breakable_id = 0xFFFFu;
    uint8_t break_level = 0xBu;
    float mass = 0.0f;
    float init_scale = 1.0f;
    std::string prefab_path;
};

struct PhotoAvailabilityConfig {
    bool poses = false;
    bool expressions = false;
    bool look_at = false;
    bool transform = false;
    bool idle_props = false;
    bool bones = false;
    bool cloth = false;
    bool world_speed = false;
    bool lights = false;
};

struct PhotoStatusConfig {
    bool pose_active = false;
    bool pose_paused = false;
    float pose_speed = 1.0f;
    float pose_time_sec = 0.0f;
    float pose_duration_sec = 0.0f;
    float scrub_norm = 0.0f;
    std::string clip_path;
    std::string clip_status{"idle"};
    std::string clip_error;
    int32_t expression_idx = 0;
    int32_t look_at_mode = 0;
    float look_at_strength = 1.0f;
    bool hide_idle_props = false;
    float yaw_deg = 0.0f;
    float offset_x = 0.0f;
    float offset_z = 0.0f;
    bool world_frozen = false;
    float world_speed = 1.0f;
    bool cloth_freeze = false;
    bool cloth_wind_override = false;
    float cloth_wind_dir_deg = 90.0f;
    float cloth_wind_speed = 8.0f;
    float cloth_wind_lift = 0.0f;
    bool cloth_gravity_override = false;
    float cloth_gravity_scale = 1.0f;
    bool gizmo_active = false;
    bool anatomical_limits = true;
    int32_t selected_bone = 4;
    bool lantern_suppressed = false;
    std::array<bool, 3> light_enabled{};
};

struct PhotoVec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct PhotoBonesConfig {
    bool valid = false;
    uint32_t resolved_count = 0;
    int32_t selected_slot = 4;
    std::array<PhotoVec3, 19> positions{};
    PhotoVec3 sel_x{1.0f, 0.0f, 0.0f};
    PhotoVec3 sel_y{0.0f, 1.0f, 0.0f};
    PhotoVec3 sel_z{0.0f, 0.0f, 1.0f};
    uint64_t seq = 0;
};

struct PhotoBoneGizmoConfig {
    bool has_visible = false;
    bool visible = false;
    bool has_selected_bone = false;
    int32_t selected_bone = 4;
    bool has_anatomical_limits = false;
    bool anatomical_limits = true;
    bool has_bone_pyr = false;
    int32_t pyr_bone = 4;
    float pitch_deg = 0.0f;
    float yaw_deg = 0.0f;
    float roll_deg = 0.0f;
    uint32_t bone_pyr_mask = 0;
    std::array<std::array<float, 3>, 19> bone_pyr{};
    bool has_root_offset = false;
    float root_x = 0.0f;
    float root_y = 0.0f;
    float root_z = 0.0f;
};

struct PhotoClothConfig {
    bool has_freeze = false;
    bool freeze = false;
    bool has_wind = false;
    bool wind_override = false;
    float wind_dir_deg = 90.0f;
    float wind_speed = 8.0f;
    float wind_lift = 0.0f;
    bool has_gravity = false;
    bool gravity_override = false;
    float gravity_scale = 1.0f;
    bool reset_cloth = false;
};

struct PhotoLightConfig {
    bool enabled = false;
    int32_t kind = 0;
    float pos[3]{};
    uint8_t r = 255;
    uint8_t g = 255;
    uint8_t b = 255;
    float intensity = 12.0f;
    float range = 10.0f;
    float softness = 0.35f;
    float width = 1.2f;
    float height = 1.0f;
    float yaw_deg = 0.0f;
    float pitch_deg = 0.0f;
    bool two_side = true;
};

// Host adapters; opaque patch lifetimes stay in Script, never in Lua.
struct Requirements {
    void* user = nullptr;
    std::string (*require_ids)(void*, const std::vector<std::string>&) = nullptr;
    Address (*address)(void*, std::string_view) = nullptr;
    // The host holds the checked regular file open throughout this call. The
    // adapter must use these bytes, not reopen an unchecked path or directory.
    PackResults (*load_pack)(void*, std::string_view, const std::filesystem::path&) = nullptr;
    Value (*value)(void*, std::string_view) = nullptr;  // Lua API 2: cdal.value and the game helpers
    // Internal adapter only: exact executable/database match, or 0. Not a BSX ABI field.
    uint32_t (*exact_build)(void*) = nullptr;
    // A successful handle restores the bytes when its last owner releases it.
    std::shared_ptr<void> (*patch)(void*, std::string_view name, std::string_view bytes,
                                 std::string_view owner, std::string& error) = nullptr;
    // Native-tier hook rules: one CDAL mid hook at a named ID, owner = script
    // name. The handle unhooks when released; the rule block stays alive for
    // in-flight calls. A `returns` rule needs a function-kind ID: the adapter
    // sets its return_target.
    std::shared_ptr<void> (*rule)(void*, std::string_view name, const std::shared_ptr<rules::Rule>&,
                                std::string_view owner, std::string& error) = nullptr;
    // Native-tier `cdal.clock_rate`: the game's clock reads run `factor` times as
    // fast (0.1 to 10); hooks are installed on the first change and kept.
    bool (*clock_rate)(void*, double factor, std::string& error) = nullptr;
    // Installs the process-lifetime typed sender observer, once and lazily.
    bool (*observe_requests)(void*, std::string& error) = nullptr;
    // Fixed compiled policy adapters only; never accepts a script address/callback.
    bool (*install_policy)(void*, PolicyId, const std::shared_ptr<Policies>&, std::string& error) = nullptr;
    // Opt-in host-owned snapshot provider ([Lua] SnapshotProvider=1).
    bool (*install_snapshot)(void*, std::string& error) = nullptr;
    bool (*snapshot_world)(void*, uint32_t max_actors, WorldSnapshot& out, std::string& error) = nullptr;
    bool (*snapshot_world_actors)(void*, uint32_t max_actors, WorldSnapshot& out, std::string& error) = nullptr;
    // Lua player observations only. Native services and command validation retain the primary actor.
    bool (*snapshot_lua_world)(void*, uint32_t, bool, WorldSnapshot&, std::string&) = nullptr;
    bool (*snapshot_focused_player)(void*, FocusedPlayerSnapshot& out, std::string& error) = nullptr;
    bool (*snapshot_stat)(void*, std::uintptr_t actor, uint32_t stat_id, StatSnapshot& out, std::string& error) = nullptr;
    bool (*read_map_marker)(void*, MapMarkerSnapshot& out, std::string& error) = nullptr;
    void (*reset_map_marker)(void*) = nullptr;
    bool (*read_target)(void*, TargetSnapshot& out, std::string& error) = nullptr;
    bool (*character_display_name_offset)(void*, std::uintptr_t& out) = nullptr;
    // Opt-in host-owned server-thread command queue ([Lua] ServerCommands=1).
    bool (*install_server_queue)(void*, std::string& error) = nullptr;
    bool (*queue_stat_add)(void*, uint32_t stat_id, int64_t delta, std::string& error) = nullptr;
    bool (*queue_actor_stat_add)(void*, uint32_t actor_key, uint32_t stat_id, int64_t delta, std::string& error) = nullptr;
    bool (*queue_equip)(void*, uint16_t bucket, uint16_t index, uint16_t slot_tag, std::string& error) = nullptr;
    bool (*queue_unequip)(void*, uint16_t slot_tag, std::string& error) = nullptr;
    bool (*queue_inventory_add)(void*, uint16_t row, int64_t count, std::string& error) = nullptr;
    bool (*queue_inventory_remove)(void*, uint16_t bucket, int16_t slot, int64_t count, std::string& error) = nullptr;
    bool (*queue_set_time)(void*, uint8_t hour, uint8_t minute, uint8_t second, bool same_day, std::string& error) = nullptr;
    bool (*queue_set_weather)(void*, float precip, float humidity, float cloud,
                              float wind_dir, float wind_speed, float rain, float snow,
                              std::string& error) = nullptr;
    bool (*queue_reset_weather)(void*, std::string& error) = nullptr;
    bool (*queue_teleport)(void*, float x, float y, float z, bool has_yaw, float yaw_deg,
                           bool snap_ground, std::string& error) = nullptr;
    bool (*set_time_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_time_scale)(void*) = nullptr;
    bool (*set_interact_hold)(void*, bool active, float seconds, std::string& error) = nullptr;
    bool (*get_interact_hold)(void*, float& seconds) = nullptr;
    bool (*set_durability_wear)(void*, float scale, std::string& error) = nullptr;
    float (*get_durability_wear)(void*) = nullptr;
    bool (*set_gather_multiplier)(void*, int32_t mult, std::string& error) = nullptr;
    int32_t (*get_gather_multiplier)(void*) = nullptr;
    bool (*set_damage_dealt)(void*, float scale, std::string& error) = nullptr;
    float (*get_damage_dealt)(void*) = nullptr;
    bool (*set_damage_taken)(void*, float scale, std::string& error) = nullptr;
    float (*get_damage_taken)(void*) = nullptr;
    bool (*set_skill_xp_multiplier)(void*, float mult, std::string& error) = nullptr;
    float (*get_skill_xp_multiplier)(void*) = nullptr;
    bool (*set_ammo_saving)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_ammo_saving)(void*) = nullptr;
    bool (*set_infinite_items)(void*, int32_t mode, std::string& error) = nullptr;
    int32_t (*get_infinite_items)(void*) = nullptr;
    bool (*set_stamina_cost_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_stamina_cost_scale)(void*) = nullptr;
    bool (*set_mp_cost_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_mp_cost_scale)(void*) = nullptr;
    bool (*set_flight_freedom)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_flight_freedom)(void*) = nullptr;
    bool (*set_no_timewrap_cooldown)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_no_timewrap_cooldown)(void*) = nullptr;
    bool (*set_parry_window_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_parry_window_scale)(void*) = nullptr;
    bool (*set_menu_time_scale)(void*, bool active, float scale, std::string& error) = nullptr;
    bool (*get_menu_time_scale)(void*, float& scale) = nullptr;
    bool (*set_camera_fov)(void*, bool active, float deg, std::string& error) = nullptr;
    bool (*get_camera_fov)(void*, float& deg) = nullptr;
    bool (*set_free_fly)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_free_fly)(void*) = nullptr;
    bool (*set_fly_speed)(void*, float speed, std::string& error) = nullptr;
    float (*get_fly_speed)(void*) = nullptr;
    bool (*set_move_speed)(void*, float scale, std::string& error) = nullptr;
    float (*get_move_speed)(void*) = nullptr;
    bool (*set_jump_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_jump_scale)(void*) = nullptr;
    bool (*set_game_speed)(void*, bool active, float scale, std::string& error) = nullptr;
    bool (*get_game_speed)(void*, float& scale) = nullptr;
    bool (*set_stealth)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_stealth)(void*) = nullptr;
    bool (*set_no_wanted)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_no_wanted)(void*) = nullptr;
    bool (*set_shop_price_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_shop_price_scale)(void*) = nullptr;
    bool (*get_camera_pose)(void*, CameraPoseSnapshot& out, std::string& error) = nullptr;
    bool (*set_camera_roll)(void*, float deg, std::string& error) = nullptr;
    float (*get_camera_roll)(void*) = nullptr;
    bool (*set_free_cam)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_free_cam)(void*) = nullptr;
    bool (*set_free_cam_speed)(void*, float speed, std::string& error) = nullptr;
    float (*get_free_cam_speed)(void*) = nullptr;
    bool (*set_free_cam_pos)(void*, float x, float y, float z, const FreeCamDirection* direction, std::string& error) = nullptr;
    bool (*set_camera_dof)(void*, bool override_active, bool enabled, float focus_distance,
                           float focal_length, float aperture, float bokeh_size, std::string& error) = nullptr;
    bool (*get_camera_dof)(void*, CameraDofConfig& out) = nullptr;
    bool (*query_ground_height)(void*, float x, float z, float& out_y, std::string& error) = nullptr;
    bool (*query_raycast)(void*, float max_dist, RaycastHit& out, std::string& error) = nullptr;
    bool (*get_map_zoom)(void*, float& out_zoom, std::string& error) = nullptr;
    bool (*set_map_zoom_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_map_zoom_scale)(void*) = nullptr;
    bool (*set_craft_cost_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_craft_cost_scale)(void*) = nullptr;
    bool (*get_appearance_parts)(void*, std::vector<AppearancePartEntry>& out, std::string& error) = nullptr;
    bool (*set_part_visibility)(void*, uint32_t key, int8_t mode, std::string& error) = nullptr;
    bool (*clear_part_overrides)(void*, std::string& error) = nullptr;
    bool (*get_customization_state)(void*, CustomizationRecord& out, std::string& error) = nullptr;
    bool (*queue_open_ui_panel)(void*, std::string_view panel_name, std::string& error) = nullptr;
    bool (*get_observed_ui_panels)(void*, std::vector<std::string>& out) = nullptr;
    bool (*read_item_tweak)(void*, uint16_t row, int64_t& max_stack, uint16_t& max_durability, std::string& error) = nullptr;
    bool (*write_item_tweak)(void*, uint16_t row, bool set_stack, int64_t max_stack,
                             bool set_durability, uint16_t max_durability, std::string& error) = nullptr;
    bool (*read_item_cooldown)(void*, uint16_t row, int64_t out_triplet[3], int64_t& out_active_ms, std::string& error) = nullptr;
    bool (*write_item_cooldown)(void*, uint16_t row, const int64_t triplet[3], std::string& error) = nullptr;
    bool (*read_player_state)(void*, PlayerStateSnapshot& out, std::string& error) = nullptr;
    bool (*read_input_block_flags)(void*, InputBlockFlags& out, std::string& error) = nullptr;
    bool (*set_input_capture)(void*, bool keyboard, bool mouse, bool camera, std::string& error) = nullptr;
    bool (*read_item_dyeable)(void*, uint16_t row, bool& out_dyeable, std::string& error) = nullptr;
    bool (*search_items)(void*, std::string_view query, std::size_t limit,
                         std::vector<ItemSearchHit>& out, std::string& error) = nullptr;
    bool (*search_table)(void*, DataTableKind kind, std::string_view query, std::size_t limit,
                         uint32_t cursor, std::vector<TableRowHit>& out, uint32_t& next_cursor,
                         std::string& error) = nullptr;
    bool (*read_table_row)(void*, DataTableKind kind, uint32_t row, TableRowHit& out, std::string& error) = nullptr;
    bool (*read_store_tweak)(void*, uint16_t row, StoreTweakFields& out, std::string& error) = nullptr;
    bool (*write_store_tweak)(void*, uint16_t row, const StoreTweakFields& in, std::string& error) = nullptr;
    bool (*read_buff_tweak)(void*, uint16_t row, BuffTweakFields& out, std::string& error) = nullptr;
    bool (*write_buff_tweak)(void*, uint16_t row, const BuffTweakFields& in, std::string& error) = nullptr;
    bool (*read_craft_tool_tweak)(void*, uint16_t row, CraftToolTweakFields& out, std::string& error) = nullptr;
    bool (*write_craft_tool_tweak)(void*, uint16_t row, const CraftToolTweakFields& in, std::string& error) = nullptr;
    bool (*read_active_buffs)(void*, uint32_t actor_key, std::vector<ActiveBuffEntry>& out, std::string& error) = nullptr;
    bool (*read_quest_status)(void*, uint32_t id_or_key, QuestStatusEntry& out, std::string& error) = nullptr;
    bool (*read_active_quests)(void*, std::vector<QuestStatusEntry>& out, std::string& error) = nullptr;
    bool (*read_faction_agreement)(void*, uint16_t faction_a, uint16_t faction_b, uint8_t& out_agreement, std::string& error) = nullptr;
    bool (*read_sublevels)(void*, std::vector<SubLevelEntry>& out, std::string& error) = nullptr;
    bool (*read_equipped_dyes)(void*, std::vector<EquippedItemDyes>& out, std::string& error) = nullptr;
    bool (*read_visual_equip_items)(void*, std::vector<VisualEquipSlotEntry>& out, std::string& error) = nullptr;
    bool (*set_item_cooldown_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_item_cooldown_scale)(void*) = nullptr;
    bool (*set_loot_drop_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_loot_drop_scale)(void*) = nullptr;
    void (*set_crash_context)(const char* context) noexcept = nullptr;
    std::string (*server_diagnostics)(void*) = nullptr;
    void (*reset_server_queue)(void*) = nullptr;
    void (*reset_world_observers)(void*) = nullptr;
    // Lua API 7 callbacks (append-only)
    bool (*set_catch_quantity_scale)(void*, int32_t mult, std::string& error) = nullptr;
    int32_t (*get_catch_quantity_scale)(void*) = nullptr;
    bool (*set_fish_catch_multiplier)(void*, int32_t mult, std::string& error) = nullptr;
    int32_t (*get_fish_catch_multiplier)(void*) = nullptr;
    bool (*set_bug_catch_multiplier)(void*, int32_t mult, std::string& error) = nullptr;
    int32_t (*get_bug_catch_multiplier)(void*) = nullptr;
    bool (*set_trap_chance_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_trap_chance_scale)(void*) = nullptr;
    bool (*set_parry_range_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_parry_range_scale)(void*) = nullptr;
    bool (*set_wind_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_wind_scale)(void*) = nullptr;
    bool (*set_conquest_gauge_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_conquest_gauge_scale)(void*) = nullptr;
    bool (*set_boss_rush_limit_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_boss_rush_limit_scale)(void*) = nullptr;
    bool (*set_pet_loose_loot_blocked)(void*, bool blocked, std::string& error) = nullptr;
    bool (*get_pet_loose_loot_blocked)(void*) = nullptr;
    bool (*set_pet_body_loot_blocked)(void*, bool blocked, std::string& error) = nullptr;
    bool (*get_pet_body_loot_blocked)(void*) = nullptr;
    bool (*set_dragon_anywhere)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_dragon_anywhere)(void*) = nullptr;
    bool (*set_mount_display_stamina_lock)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_mount_display_stamina_lock)(void*) = nullptr;
    bool (*read_sublevel_max_level)(void*, uint16_t ordinal, int32_t& out_cap, std::string& error) = nullptr;
    bool (*write_sublevel_max_level)(void*, uint16_t ordinal, int32_t cap, std::string& error) = nullptr;
    bool (*set_ignore_wanted_surcharge)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_ignore_wanted_surcharge)(void*) = nullptr;
    bool (*set_minigame_ban_bypass)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_minigame_ban_bypass)(void*) = nullptr;
    bool (*read_minigame_ban_days)(void*, uint32_t& out_days, std::string& error) = nullptr;
    bool (*write_minigame_ban_days)(void*, uint32_t days, std::string& error) = nullptr;
    bool (*set_trails_enabled)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_trails_enabled)(void*) = nullptr;
    bool (*check_actor_has_aggro)(void*, uint32_t actor_key, uint32_t target_key, bool& out_has_aggro, std::string& error) = nullptr;
    bool (*queue_close_ui_panel)(void*, std::string_view panel_name, std::string& error) = nullptr;
    bool (*read_character_scale)(void*, uint16_t row, float& out_scale, std::string& error) = nullptr;
    bool (*write_character_scale)(void*, uint16_t row, float scale, std::string& error) = nullptr;
    bool (*read_dye_palettes)(void*, std::size_t limit, std::vector<DyeColorGroupEntry>& groups,
                              std::vector<DyeTexturePaletteEntry>& palettes, std::string& error) = nullptr;
    bool (*read_recipe_tweak)(void*, uint16_t row, RecipeTweakFields& out, std::string& error) = nullptr;
    bool (*write_recipe_tweak)(void*, uint16_t row, const RecipeTweakFields& in,
                               const std::vector<int64_t>* orig_counts, std::string& error) = nullptr;
    // Lua API 7 Wave 21 passive events and audited actions (append-only)
    bool (*enable_wave21_event)(void*, Wave21EventKind kind, std::string& error) = nullptr;
    void (*drain_wave21_events)(void*, Wave21EventRecord* out, std::size_t cap, std::size_t& out_count) = nullptr;
    bool (*get_observed_pets)(void*, std::vector<ObservedPetEntry>& out, std::string& error) = nullptr;
    bool (*pet_summon)(void*, uint64_t mercenary_no, std::string& error) = nullptr;
    bool (*pet_dismiss)(void*, uint64_t mercenary_no, std::string& error) = nullptr;
    bool (*appearance_set_decoration)(void*, uint32_t index, uint8_t value, uint8_t flag, std::string& error) = nullptr;
    bool (*appearance_rebuild)(void*, std::string& error) = nullptr;
    bool (*skill_learn)(void*, uint32_t skill_key, int32_t level, uint8_t reason, std::string& error) = nullptr;
    bool (*skill_reset)(void*, uint8_t category, std::string& error) = nullptr;
    bool (*interaction_auto_pickup)(void*, std::string& error) = nullptr;
    VfxAvailability (*vfx_availability)(void*) = nullptr;
    bool (*vfx_catalog)(void*, std::string_view filter, uint32_t limit, std::vector<VfxCatalogEntry>& out,
                        uint32_t& total, std::string& error) = nullptr;
    bool (*vfx_spawn)(void*, const VfxSpawnParams& params, uint64_t& out_id, std::string& error) = nullptr;
    bool (*vfx_set_transform)(void*, uint64_t id, const VfxTransformParams& xf, std::string& error) = nullptr;
    bool (*vfx_stop)(void*, uint64_t id, float fade_sec, std::string& error) = nullptr;
    bool (*vfx_is_alive)(void*, uint64_t id) = nullptr;
    bool (*vfx_list_active)(void*, const std::vector<uint64_t>& ids, std::vector<VfxActiveInfo>& out) = nullptr;
    void (*vfx_tick)(void*, float dt_sec) = nullptr;
    void (*vfx_stop_handles)(void*, const std::vector<uint64_t>& ids, float fade_sec) = nullptr;
    bool (*vfx_sockets)(void*, std::uintptr_t actor, std::vector<std::string>& out, std::string& error) = nullptr;
    bool (*vfx_set_playback)(void*, uint64_t id, bool has_speed, float speed,
                             bool has_paused, bool paused, std::string& error) = nullptr;
    bool (*vfx_restart)(void*, uint64_t id, std::string& error) = nullptr;
    bool (*vfx_set_looping)(void*, uint64_t id, bool looping, std::string& error) = nullptr;
    bool (*vfx_set_target)(void*, uint64_t id, std::uintptr_t target_actor,
                           std::string_view target_bone, std::string& error) = nullptr;
    void (*vfx_take_errors)(void*, std::vector<std::string>& out) = nullptr;
    bool (*query_raycast_segment)(void*, float x1, float y1, float z1, float x2, float y2, float z2,
                                  uint32_t layer_mask, RaycastSegmentResult& out, std::string& error) = nullptr;
    // Lua API 8 combat, buff, audio, world, render, and stat-lookup callbacks (append-only)
    bool (*find_stat_by_name)(void*, std::string_view name, uint32_t& out_id, std::string& out_name, std::string& error) = nullptr;
    bool (*set_attack_speed_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_attack_speed_scale)(void*) = nullptr;
    bool (*set_move_speed_stat_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_move_speed_stat_scale)(void*) = nullptr;
    bool (*set_action_speed_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_action_speed_scale)(void*) = nullptr;
    bool (*trigger_hitstop)(void*, uint32_t duration_ms, float time_scale, std::string& error) = nullptr;
    bool (*set_knockback_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_knockback_scale)(void*) = nullptr;
    bool (*set_life_steal)(void*, float ratio, std::string& error) = nullptr;
    float (*get_life_steal)(void*) = nullptr;
    bool (*set_groggy_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_groggy_scale)(void*) = nullptr;
    bool (*set_stat_bonus)(void*, uint32_t stat_id, int64_t delta, std::string& error) = nullptr;
    bool (*clear_stat_bonuses)(void*, std::string& error) = nullptr;
    bool (*get_stat_bonuses)(void*, std::vector<StatBonusEntry>& out) = nullptr;
    bool (*queue_apply_buff)(void*, uint32_t actor_key, uint16_t buff_row, uint32_t duration_ms,
                             uint16_t skill_row, uint32_t skill_level, uint32_t buff_index, std::string& error) = nullptr;
    bool (*queue_remove_buff)(void*, uint32_t actor_key, uint32_t uid, std::string& error) = nullptr;
    bool (*queue_clear_buffs)(void*, uint32_t actor_key, uint32_t& out_count, std::string& error) = nullptr;
    bool (*actor_is_groggy)(void*, uint32_t actor_key, bool& out_groggy, std::string& error) = nullptr;
    bool (*queue_add_groggy)(void*, uint32_t actor_key, int32_t amount, uint16_t selector, std::string& error) = nullptr;
    bool (*queue_apply_impulse)(void*, uint32_t actor_key, float dx, float dy, float dz, float scalar, uint32_t type, std::string& error) = nullptr;
    bool (*set_hp_regen_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_hp_regen_scale)(void*) = nullptr;
    bool (*set_stamina_regen_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_stamina_regen_scale)(void*) = nullptr;
    bool (*set_mp_regen_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_mp_regen_scale)(void*) = nullptr;
    bool (*set_no_fall_damage)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_no_fall_damage)(void*) = nullptr;
    bool (*set_day_speed)(void*, float scale, std::string& error) = nullptr;
    float (*get_day_speed)(void*) = nullptr;
    bool (*set_fast_travel_anywhere)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_fast_travel_anywhere)(void*) = nullptr;
    bool (*set_resolution_scale)(void*, bool active, float scale, std::string& error) = nullptr;
    bool (*get_resolution_scale)(void*, float& scale) = nullptr;
    bool (*audio_availability)(void*, AudioAvailability& out) = nullptr;
    bool (*audio_event_id)(void*, std::string_view name, uint32_t& out_id, std::string& error) = nullptr;
    bool (*audio_observed_objects)(void*, std::vector<uint64_t>& out) = nullptr;
    bool (*audio_post)(void*, std::string_view name, uint32_t id, bool by_name, uint64_t obj_id, uint32_t& out_playing_id, std::string& error) = nullptr;
    bool (*audio_stop)(void*, bool has_playing_id, uint32_t playing_id, std::string& error) = nullptr;
    bool (*audio_set_rtpc)(void*, std::string_view name, uint32_t id, bool by_name, float value, uint64_t obj_id, std::string& error) = nullptr;
    bool (*audio_set_state)(void*, std::string_view group, std::string_view state, std::string& error) = nullptr;
    bool (*audio_set_switch)(void*, std::string_view group, std::string_view state, uint64_t obj_id, std::string& error) = nullptr;
    // Lua API 8 UI state & Wwise catalog / observed events (append-only)
    bool (*read_ui_state)(void*, UiStateSnapshot& out, std::string& error) = nullptr;
    bool (*audio_catalog)(void*, std::string_view filter, uint32_t limit,
                          std::vector<AudioCatalogEntry>& out, uint32_t& total, std::string& error) = nullptr;
    bool (*audio_observed_events)(void*, std::vector<AudioObservedEvent>& out) = nullptr;
    bool (*vfx_socket_transform)(void*, std::uintptr_t actor, std::string_view socket_name,
                                 VfxSocketTransform& out, std::string& error) = nullptr;
    bool (*queue_set_weather_ex)(void*, float precip, float humidity, float cloud,
                                 float wind_dir, float wind_speed, float rain, float snow,
                                 const WeatherAtmosphereOpts& ex, std::string& error) = nullptr;
    void (*report_feature)(void*, const char* owner, const char* feature, bool on,
                           const char* reason, const std::vector<std::string>* id_names) noexcept = nullptr;
    // Lua API 9 Phase 1 camera rig and gamepad camera callbacks (append-only)
    bool (*set_camera_distance_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_camera_distance_scale)(void*) = nullptr;
    bool (*set_camera_offset_x)(void*, float v, std::string& error) = nullptr;
    float (*get_camera_offset_x)(void*) = nullptr;
    bool (*set_camera_offset_y)(void*, float v, std::string& error) = nullptr;
    float (*get_camera_offset_y)(void*) = nullptr;
    bool (*set_camera_offset_z)(void*, float v, std::string& error) = nullptr;
    float (*get_camera_offset_z)(void*) = nullptr;
    bool (*set_camera_yaw_speed)(void*, float scale, std::string& error) = nullptr;
    float (*get_camera_yaw_speed)(void*) = nullptr;
    bool (*set_camera_pitch_speed)(void*, float scale, std::string& error) = nullptr;
    float (*get_camera_pitch_speed)(void*) = nullptr;
    bool (*set_camera_input_damping)(void*, bool active, float v, std::string& error) = nullptr;
    bool (*get_camera_input_damping)(void*, float& out_v) = nullptr;
    bool (*set_camera_pivot_smoothing)(void*, bool active, float v, std::string& error) = nullptr;
    bool (*get_camera_pivot_smoothing)(void*, float& out_v) = nullptr;
    bool (*set_camera_sway_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_camera_sway_scale)(void*) = nullptr;
    bool (*set_camera_pitch_zoom)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_camera_pitch_zoom)(void*) = nullptr;
    bool (*set_camera_shake)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_camera_shake)(void*) = nullptr;
    bool (*get_camera_rig)(void*, CameraRigConfig& out) = nullptr;
    bool (*set_gamepad_sensitivity_x)(void*, float scale, std::string& error) = nullptr;
    float (*get_gamepad_sensitivity_x)(void*) = nullptr;
    bool (*set_gamepad_sensitivity_y)(void*, float scale, std::string& error) = nullptr;
    float (*get_gamepad_sensitivity_y)(void*) = nullptr;
    bool (*set_gamepad_inner_deadzone)(void*, bool active, float dz, std::string& error) = nullptr;
    bool (*get_gamepad_inner_deadzone)(void*, float& out_dz) = nullptr;
    bool (*set_gamepad_outer_deadzone)(void*, float dz, std::string& error) = nullptr;
    float (*get_gamepad_outer_deadzone)(void*) = nullptr;
    bool (*set_gamepad_curve)(void*, float curve, std::string& error) = nullptr;
    float (*get_gamepad_curve)(void*) = nullptr;
    bool (*get_gamepad_camera)(void*, GamepadCameraConfig& out) = nullptr;
    bool (*set_camera_distance_hook_scale)(void*, float scale, std::string& error) = nullptr;
    bool (*set_camera_turn_speed_hook_scale)(void*, float scale, std::string& error) = nullptr;
    bool (*set_gamepad_sens_hook_scale)(void*, float scale, std::string& error) = nullptr;
    // Lua API 9 Phase 2 native HUD callbacks (append-only)
    bool (*set_hud_letterbox)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_hud_letterbox)(void*) = nullptr;
    bool (*set_hud_letterbox_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_hud_letterbox_scale)(void*) = nullptr;
    bool (*hud_set_element)(void*, const char* name, bool visible, std::string& error) = nullptr;
    bool (*hud_clear_element)(void*, const char* name, std::string& error) = nullptr;
    bool (*hud_add_class)(void*, const char* name, const char* class_name, std::string& error) = nullptr;
    bool (*hud_remove_class)(void*, const char* name, const char* class_name, std::string& error) = nullptr;
    bool (*hud_set_float_property)(void*, const char* name, uint8_t prop_id, float value, uint8_t flag, std::string& error) = nullptr;
    bool (*hud_clear_overrides)(void*, std::string& error) = nullptr;
    bool (*hud_get_element)(void*, const char* name, HudElementState& out, std::string& error) = nullptr;
    bool (*hud_list_elements)(void*, std::vector<HudElementState>& out, std::string& error) = nullptr;
    // Lua API 9 Phase 3 blood, decals, destruction, collision, and ragdoll callbacks (append-only)
    bool (*set_blood_decal_lifetime_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_blood_decal_lifetime_scale)(void*) = nullptr;
    bool (*set_blood_decal_fade_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_blood_decal_fade_scale)(void*) = nullptr;
    bool (*set_blood_splatter_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_blood_splatter_scale)(void*) = nullptr;
    bool (*set_blood_splatter_lifetime_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_blood_splatter_lifetime_scale)(void*) = nullptr;
    bool (*set_blood_pool_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_blood_pool_scale)(void*) = nullptr;
    bool (*set_blood_player_only)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_blood_player_only)(void*) = nullptr;
    bool (*set_blood_npc_only)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_blood_npc_only)(void*) = nullptr;
    bool (*set_blood_wash_off)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_blood_settings)(void*, BloodSettingsConfig& out) = nullptr;
    bool (*set_blood_decal_lifetime_hook_scale)(void*, float scale, std::string& error) = nullptr;
    bool (*set_blood_splatter_hook_scale)(void*, float scale, std::string& error) = nullptr;
    bool (*set_destruction_persistent)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_destruction_persistent)(void*) = nullptr;
    bool (*set_destruction_lifetime_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_destruction_lifetime_scale)(void*) = nullptr;
    bool (*set_destruction_max_pieces)(void*, int32_t max_pieces, std::string& error) = nullptr;
    int32_t (*get_destruction_max_pieces)(void*) = nullptr;
    bool (*set_destruction_debris_fade_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_destruction_debris_fade_scale)(void*) = nullptr;
    bool (*set_destruction_distance_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_destruction_distance_scale)(void*) = nullptr;
    bool (*set_destruction_lifetime_hook_scale)(void*, float scale, std::string& error) = nullptr;
    bool (*get_destruction_settings)(void*, DestructionSettingsConfig& out) = nullptr;
    bool (*set_npc_collision)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_npc_collision)(void*) = nullptr;
    bool (*get_ragdoll_state)(void*, RagdollStateConfig& out, std::string& error) = nullptr;
    bool (*trigger_ragdoll)(void*, int32_t preset_id, std::string& error) = nullptr;
    // Lua API 9+ destruction full-physics toggle, ragdoll tuning, corpse persistence & targeted ragdoll (append-only)
    bool (*set_destruction_full_physics_debris)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_destruction_full_physics_debris)(void*) = nullptr;
    bool (*set_ragdoll_impulse_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_ragdoll_impulse_scale)(void*) = nullptr;
    bool (*set_ragdoll_horizontal_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_ragdoll_horizontal_scale)(void*) = nullptr;
    bool (*set_ragdoll_upward_lift)(void*, float lift, std::string& error) = nullptr;
    float (*get_ragdoll_upward_lift)(void*) = nullptr;
    bool (*set_ragdoll_velocity_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_ragdoll_velocity_scale)(void*) = nullptr;
    bool (*set_ragdoll_transition_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_ragdoll_transition_scale)(void*) = nullptr;
    bool (*set_corpse_lifetime_sec)(void*, float sec, std::string& error) = nullptr;
    float (*get_corpse_lifetime_sec)(void*) = nullptr;
    bool (*set_max_dead_bodies)(void*, int32_t count, std::string& error) = nullptr;
    int32_t (*get_max_dead_bodies)(void*) = nullptr;
    bool (*get_ragdoll_tuning)(void*, RagdollTuningConfig& out) = nullptr;
    bool (*trigger_ragdoll_actor)(void*, int32_t preset_id, uint32_t actor_key, std::string& error) = nullptr;
    // Lua API 9+ blood ground-pool lifetime/cap, ragdoll free-fall/stiffness, and timed trigger (append-only)
    bool (*set_blood_pool_lifetime_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_blood_pool_lifetime_scale)(void*) = nullptr;
    bool (*set_blood_max_body_decals)(void*, int32_t count, std::string& error) = nullptr;
    int32_t (*get_blood_max_body_decals)(void*) = nullptr;
    bool (*set_ragdoll_instant_free_fall)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_ragdoll_instant_free_fall)(void*) = nullptr;
    bool (*set_ragdoll_motor_stiffness)(void*, float stiffness, std::string& error) = nullptr;
    float (*get_ragdoll_motor_stiffness)(void*) = nullptr;
    bool (*trigger_ragdoll_actor_ex)(void*, int32_t preset_id, uint32_t actor_key,
                                     float duration_sec, std::string& error) = nullptr;
    // Lua API 9+ Phase 4 deep ragdoll, Havok body/world gravity, emitter blood & breakable callbacks (append-only)
    bool (*set_blood_droplet_count_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_blood_droplet_count_scale)(void*) = nullptr;
    bool (*set_blood_spray_velocity_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_blood_spray_velocity_scale)(void*) = nullptr;
    bool (*set_blood_gravity_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_blood_gravity_scale)(void*) = nullptr;
    bool (*set_blood_sim_speed_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_blood_sim_speed_scale)(void*) = nullptr;
    bool (*set_blood_opacity_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_blood_opacity_scale)(void*) = nullptr;
    bool (*set_blood_decal_all_surfaces)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_blood_decal_all_surfaces)(void*) = nullptr;
    bool (*set_blood_wetness_duration_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_blood_wetness_duration_scale)(void*) = nullptr;
    bool (*set_ragdoll_never_freeze)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_ragdoll_never_freeze)(void*) = nullptr;
    bool (*set_ragdoll_unclamp_speed)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_ragdoll_unclamp_speed)(void*) = nullptr;
    bool (*set_ragdoll_death_launch_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_ragdoll_death_launch_scale)(void*) = nullptr;
    bool (*set_ragdoll_gravity_factor)(void*, float factor, std::string& error) = nullptr;
    float (*get_ragdoll_gravity_factor)(void*) = nullptr;
    bool (*set_ragdoll_linear_damping)(void*, float damping, std::string& error) = nullptr;
    float (*get_ragdoll_linear_damping)(void*) = nullptr;
    bool (*set_ragdoll_angular_damping)(void*, float damping, std::string& error) = nullptr;
    float (*get_ragdoll_angular_damping)(void*) = nullptr;
    bool (*apply_ragdoll_impulse)(void*, uint32_t actor_key, float ix, float iy, float iz,
                                  std::string& error) = nullptr;
    bool (*blast_ragdolls)(void*, float cx, float cy, float cz, float radius,
                           float strength, float upward, uint32_t& out_applied,
                           std::string& error) = nullptr;
    bool (*set_destruction_fragility)(void*, int32_t fragility, std::string& error) = nullptr;
    int32_t (*get_destruction_fragility)(void*) = nullptr;
    bool (*set_destruction_easy_shatter)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_destruction_easy_shatter)(void*) = nullptr;
    bool (*set_world_gravity_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_world_gravity_scale)(void*) = nullptr;
    // Lua API 9+ Stage 1-3 realistic ragdolls, active hit flinches, and living ProcessFall trips (append-only)
    void (*on_physics_frame)(void*) = nullptr;
    bool (*trigger_ragdoll_state_actor)(void*, int32_t pa_state, uint32_t actor_key,
                                        float duration_sec, std::string& error) = nullptr;
    bool (*trigger_ragdoll_named_actor)(void*, const std::string& preset_name, uint32_t actor_key,
                                        float duration_sec, std::string& error) = nullptr;
    bool (*trigger_living_fall)(void*, uint32_t actor_key, float ix, float iy, float iz,
                                bool cliff_fall, std::string& error) = nullptr;
    bool (*set_ragdoll_frame0_death)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_ragdoll_frame0_death)(void*) = nullptr;
    bool (*set_ragdoll_bypass_fatal)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_ragdoll_bypass_fatal)(void*) = nullptr;
    bool (*set_ragdoll_suppress_kill_slowmo)(void*, int32_t mode, std::string& error) = nullptr;
    int32_t (*get_ragdoll_suppress_kill_slowmo)(void*) = nullptr;
    bool (*set_ragdoll_suppress_finisher_camera)(void*, int32_t mode, std::string& error) = nullptr;
    int32_t (*get_ragdoll_suppress_finisher_camera)(void*) = nullptr;
    bool (*set_ragdoll_hit_flinch_enabled)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_ragdoll_hit_flinch_enabled)(void*) = nullptr;
    bool (*set_ragdoll_hit_flinch_preset)(void*, int32_t pa_state, std::string& error) = nullptr;
    int32_t (*get_ragdoll_hit_flinch_preset)(void*) = nullptr;
    bool (*set_ragdoll_hit_flinch_duration)(void*, float sec, std::string& error) = nullptr;
    float (*get_ragdoll_hit_flinch_duration)(void*) = nullptr;
    bool (*set_ragdoll_hit_flinch_stiffness)(void*, float stiffness, std::string& error) = nullptr;
    float (*get_ragdoll_hit_flinch_stiffness)(void*) = nullptr;
    bool (*set_ragdoll_hit_flinch_impulse)(void*, float impulse, std::string& error) = nullptr;
    float (*get_ragdoll_hit_flinch_impulse)(void*) = nullptr;
    bool (*set_ragdoll_hit_flinch_cooldown)(void*, float sec, std::string& error) = nullptr;
    float (*get_ragdoll_hit_flinch_cooldown)(void*) = nullptr;
    bool (*set_ragdoll_heavy_hit_trips)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_ragdoll_heavy_hit_trips)(void*) = nullptr;
    bool (*set_ragdoll_heavy_hit_min_damage)(void*, float dmg, std::string& error) = nullptr;
    float (*get_ragdoll_heavy_hit_min_damage)(void*) = nullptr;
    bool (*set_ragdoll_heavy_hit_chance)(void*, float chance, std::string& error) = nullptr;
    float (*get_ragdoll_heavy_hit_chance)(void*) = nullptr;
    bool (*set_ragdoll_heavy_hit_cooldown)(void*, float sec, std::string& error) = nullptr;
    float (*get_ragdoll_heavy_hit_cooldown)(void*) = nullptr;
    bool (*set_ragdoll_heavy_hit_impulse)(void*, float impulse, std::string& error) = nullptr;
    float (*get_ragdoll_heavy_hit_impulse)(void*) = nullptr;
    bool (*set_ragdoll_sprint_bump_trips)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_ragdoll_sprint_bump_trips)(void*) = nullptr;
    bool (*set_ragdoll_sprint_bump_target)(void*, int32_t target_mode, std::string& error) = nullptr;
    int32_t (*get_ragdoll_sprint_bump_target)(void*) = nullptr;
    bool (*set_ragdoll_sprint_bump_min_speed)(void*, float speed_mps, std::string& error) = nullptr;
    float (*get_ragdoll_sprint_bump_min_speed)(void*) = nullptr;
    bool (*set_ragdoll_sprint_bump_cooldown)(void*, float sec, std::string& error) = nullptr;
    float (*get_ragdoll_sprint_bump_cooldown)(void*) = nullptr;
    bool (*set_ragdoll_sprint_bump_impulse)(void*, float impulse, std::string& error) = nullptr;
    float (*get_ragdoll_sprint_bump_impulse)(void*) = nullptr;
    // Lua API 9+ test-arena actor spawner, despawner, and non-aggression (append-only)
    bool (*spawn_actor)(void*, const SpawnActorRequest& req, std::string& error) = nullptr;
    bool (*despawn_actor)(void*, uint32_t actor_key, std::string& error) = nullptr;
    bool (*clear_spawned_actors)(void*, uint32_t& out_count, std::string& error) = nullptr;
    bool (*list_spawned_actors)(void*, std::vector<SpawnedActorInfo>& out) = nullptr;
    bool (*set_actor_pacified)(void*, uint32_t actor_key, bool enabled, std::string& error) = nullptr;
    bool (*set_pacify_enemies)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_pacify_enemies)(void*) = nullptr;
    // Lua API 9+ destruction contact & debris scatter controls (append-only)
    bool (*set_destruction_contact_break_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_destruction_contact_break_scale)(void*) = nullptr;
    bool (*set_destruction_debris_scatter_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_destruction_debris_scatter_scale)(void*) = nullptr;
    // Lua API 9+ kill-animation removal (pure physics death ragdolls) (append-only)
    bool (*set_ragdoll_no_kill_animations)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_ragdoll_no_kill_animations)(void*) = nullptr;
    // Lua API 9+ per-debris Havok physics tuning and canned hit-reaction reduction (append-only)
    bool (*set_destruction_debris_gravity_factor)(void*, float factor, std::string& error) = nullptr;
    float (*get_destruction_debris_gravity_factor)(void*) = nullptr;
    bool (*set_destruction_debris_linear_damping)(void*, float damping, std::string& error) = nullptr;
    float (*get_destruction_debris_linear_damping)(void*) = nullptr;
    bool (*set_destruction_debris_angular_damping)(void*, float damping, std::string& error) = nullptr;
    float (*get_destruction_debris_angular_damping)(void*) = nullptr;
    bool (*set_ragdoll_reduce_hit_reactions)(void*, int32_t mode, std::string& error) = nullptr;
    int32_t (*get_ragdoll_reduce_hit_reactions)(void*) = nullptr;
    // Lua API 9+ per-debris mass & Havok area wake (append-only)
    bool (*set_destruction_debris_mass)(void*, float mass, std::string& error) = nullptr;
    float (*get_destruction_debris_mass)(void*) = nullptr;
    bool (*wake_physics_area)(void*, bool has_center, float cx, float cy, float cz, float radius, std::string& error) = nullptr;
    // Lua API 9+ Phase 11 destruction, Havok world powers, active motors, collision matrix, and combat-anim controls (append-only)
    bool (*set_destruction_damage_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_destruction_damage_scale)(void*) = nullptr;
    bool (*set_destruction_one_hit_destroy)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_destruction_one_hit_destroy)(void*) = nullptr;
    bool (*set_destruction_chain_reaction_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_destruction_chain_reaction_scale)(void*) = nullptr;
    bool (*set_destruction_debris_no_cull)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_destruction_debris_no_cull)(void*) = nullptr;
    bool (*set_destruction_debris_restitution)(void*, float restitution, std::string& error) = nullptr;
    float (*get_destruction_debris_restitution)(void*) = nullptr;
    bool (*set_destruction_debris_friction)(void*, float friction, std::string& error) = nullptr;
    float (*get_destruction_debris_friction)(void*) = nullptr;
    bool (*set_destruction_debris_max_linear_speed)(void*, float speed, std::string& error) = nullptr;
    float (*get_destruction_debris_max_linear_speed)(void*) = nullptr;
    bool (*set_destruction_debris_max_angular_speed)(void*, float speed, std::string& error) = nullptr;
    float (*get_destruction_debris_max_angular_speed)(void*) = nullptr;
    bool (*set_destruction_debris_density)(void*, float density, std::string& error) = nullptr;
    float (*get_destruction_debris_density)(void*) = nullptr;
    bool (*set_air_density)(void*, float density, std::string& error) = nullptr;
    float (*get_air_density)(void*) = nullptr;
    bool (*break_radius)(void*, bool has_center, float cx, float cy, float cz, float radius, int32_t attack_level, std::string& error) = nullptr;
    bool (*blast_bodies)(void*, bool has_center, float cx, float cy, float cz, float radius, float strength, float upward, float max_vel, bool affect_debris, bool affect_ragdolls, uint32_t& out_count, std::string& error) = nullptr;
    bool (*vortex_step)(void*, bool has_center, float cx, float cy, float cz, float radius, float pull, float swirl, float lift, float max_vel, uint32_t& out_count, std::string& error) = nullptr;
    bool (*antigrav_pulse)(void*, bool has_center, float cx, float cy, float cz, float radius, float lift_vel, float duration_sec, float spin_vel, uint32_t& out_count, std::string& error) = nullptr;
    bool (*apply_bone_impulse)(void*, uint32_t actor_key, const std::string& bone_name, bool has_world_point, float px, float py, float pz, float dx, float dy, float dz, float mag, bool spinless, std::string& error) = nullptr;
    bool (*set_ragdoll_hit_reaction_duration_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_ragdoll_hit_reaction_duration_scale)(void*) = nullptr;
    bool (*set_ragdoll_hit_pushback_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_ragdoll_hit_pushback_scale)(void*) = nullptr;
    bool (*set_ragdoll_disable_finisher_grabs)(void*, int32_t mode, std::string& error) = nullptr;
    int32_t (*get_ragdoll_disable_finisher_grabs)(void*) = nullptr;
    bool (*set_ragdoll_finisher_hp_threshold)(void*, float threshold, std::string& error) = nullptr;
    float (*get_ragdoll_finisher_hp_threshold)(void*) = nullptr;
    bool (*set_ragdoll_player_hitstop_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_ragdoll_player_hitstop_scale)(void*) = nullptr;
    bool (*set_ragdoll_npc_hitstop_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_ragdoll_npc_hitstop_scale)(void*) = nullptr;
    bool (*set_ragdoll_player_attack_anim_speed)(void*, float speed, std::string& error) = nullptr;
    float (*get_ragdoll_player_attack_anim_speed)(void*) = nullptr;
    bool (*set_ragdoll_player_recovery_speed)(void*, float speed, std::string& error) = nullptr;
    float (*get_ragdoll_player_recovery_speed)(void*) = nullptr;
    bool (*set_ragdoll_npc_hit_reaction_speed)(void*, float speed, std::string& error) = nullptr;
    float (*get_ragdoll_npc_hit_reaction_speed)(void*) = nullptr;
    bool (*set_ragdoll_attack_cancel_window_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_ragdoll_attack_cancel_window_scale)(void*) = nullptr;
    bool (*set_ragdoll_suppress_combat_camera_lock)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_ragdoll_suppress_combat_camera_lock)(void*) = nullptr;
    bool (*set_ragdoll_suppress_forced_attack_rotation)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_ragdoll_suppress_forced_attack_rotation)(void*) = nullptr;
    bool (*set_ragdoll_motor_tau_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_ragdoll_motor_tau_scale)(void*) = nullptr;
    bool (*set_ragdoll_motor_damping_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_ragdoll_motor_damping_scale)(void*) = nullptr;
    bool (*set_ragdoll_motor_max_force_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_ragdoll_motor_max_force_scale)(void*) = nullptr;
    bool (*set_ragdoll_hierarchy_gain_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_ragdoll_hierarchy_gain_scale)(void*) = nullptr;
    bool (*set_ragdoll_impulse_mode)(void*, int32_t mode, std::string& error) = nullptr;
    int32_t (*get_ragdoll_impulse_mode)(void*) = nullptr;
    bool (*set_ragdoll_directional_falloff)(void*, float falloff, std::string& error) = nullptr;
    float (*get_ragdoll_directional_falloff)(void*) = nullptr;
    bool (*set_ragdoll_point_falloff)(void*, float falloff, std::string& error) = nullptr;
    float (*get_ragdoll_point_falloff)(void*) = nullptr;
    bool (*set_ragdoll_corpse_piling)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_ragdoll_corpse_piling)(void*) = nullptr;
    bool (*set_ragdoll_debris_hits_ragdolls)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_ragdoll_debris_hits_ragdolls)(void*) = nullptr;
    bool (*set_ragdoll_debris_hits_npcs)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_ragdoll_debris_hits_npcs)(void*) = nullptr;
    bool (*set_ragdoll_corpses_hit_npcs)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_ragdoll_corpses_hit_npcs)(void*) = nullptr;
    bool (*set_ragdoll_bowling_trip_threshold)(void*, float speed_mps, std::string& error) = nullptr;
    float (*get_ragdoll_bowling_trip_threshold)(void*) = nullptr;
    // Lua API 9+ destructible prop and structure spawner callbacks (append-only)
    bool (*spawn_prop)(void*, const SpawnPropRequest& req, std::string& error) = nullptr;
    bool (*despawn_prop)(void*, uint32_t actor_key, std::string& error) = nullptr;
    bool (*clear_spawned_props)(void*, uint32_t& out_count, std::string& error) = nullptr;
    bool (*list_spawned_props)(void*, std::vector<SpawnedPropInfo>& out) = nullptr;
    bool (*list_destructible_props)(void*, std::string_view filter, uint32_t limit,
                                    std::vector<DestructiblePropEntry>& out,
                                    uint32_t& out_total, std::string& error) = nullptr;
    // Lua API 9+ runtime blood visuals/crispness and disabled destructible unlock callbacks (append-only)
    bool (*set_blood_crisp_decals)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_blood_crisp_decals)(void*) = nullptr;
    bool (*set_blood_tint_r)(void*, float value, std::string& error) = nullptr;
    float (*get_blood_tint_r)(void*) = nullptr;
    bool (*set_blood_tint_g)(void*, float value, std::string& error) = nullptr;
    float (*get_blood_tint_g)(void*) = nullptr;
    bool (*set_blood_tint_b)(void*, float value, std::string& error) = nullptr;
    float (*get_blood_tint_b)(void*) = nullptr;
    bool (*set_blood_body_wet_gloss)(void*, float value, std::string& error) = nullptr;
    float (*get_blood_body_wet_gloss)(void*) = nullptr;
    bool (*set_blood_body_stain_opacity)(void*, float value, std::string& error) = nullptr;
    float (*get_blood_body_stain_opacity)(void*) = nullptr;
    bool (*set_blood_body_slope_sharpness)(void*, float value, std::string& error) = nullptr;
    float (*get_blood_body_slope_sharpness)(void*) = nullptr;
    bool (*set_blood_body_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_blood_body_scale)(void*) = nullptr;
    bool (*set_destruction_unlock_disabled)(void*, int32_t mode, std::string& error) = nullptr;
    int32_t (*get_destruction_unlock_disabled)(void*) = nullptr;
    // Lua API 9+ Full Creative Control Blood & Gore callbacks (append-only)
    bool (*set_blood_unlimited_pools)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_blood_unlimited_pools)(void*) = nullptr;
    bool (*set_blood_multi_hit_count)(void*, int32_t count, std::string& error) = nullptr;
    int32_t (*get_blood_multi_hit_count)(void*) = nullptr;
    bool (*set_blood_weapon_lifetime_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_blood_weapon_lifetime_scale)(void*) = nullptr;
    bool (*set_blood_weapon_opacity_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_blood_weapon_opacity_scale)(void*) = nullptr;
    bool (*set_blood_player_attacker_spatter)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_blood_player_attacker_spatter)(void*) = nullptr;
    bool (*set_blood_player_spatter_intensity)(void*, float intensity, std::string& error) = nullptr;
    float (*get_blood_player_spatter_intensity)(void*) = nullptr;
    bool (*set_blood_player_duration_sec)(void*, float sec, std::string& error) = nullptr;
    float (*get_blood_player_duration_sec)(void*) = nullptr;
    bool (*set_blood_spawn_hit_pools)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_blood_spawn_hit_pools)(void*) = nullptr;
    bool (*set_blood_corpse_bleed_pools)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_blood_corpse_bleed_pools)(void*) = nullptr;
    bool (*set_blood_arterial_spray_bursts)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_blood_arterial_spray_bursts)(void*) = nullptr;
    bool (*set_blood_footprints)(void*, bool enabled, std::string& error) = nullptr;
    bool (*get_blood_footprints)(void*) = nullptr;
    bool (*set_blood_max_spawned_pools)(void*, int32_t count, std::string& error) = nullptr;
    int32_t (*get_blood_max_spawned_pools)(void*) = nullptr;
    bool (*set_blood_spawned_scale)(void*, float scale, std::string& error) = nullptr;
    float (*get_blood_spawned_scale)(void*) = nullptr;
    bool (*clear_spawned_blood)(void*, std::string& error) = nullptr;
    bool (*clean_player_blood)(void*, std::string& error) = nullptr;
    // Lua API 9+ runtime cleanup callbacks for reset/pause/reload (append-only)
    void (*reset_ragdoll_runtime)(void*) = nullptr;
    void (*reset_physics_runtime)(void*) = nullptr;
    // Lua API 9+ native Photo Studio callbacks (append-only)
    PhotoAvailabilityConfig (*photo_availability)(void*) = nullptr;
    PhotoStatusConfig (*photo_status)(void*) = nullptr;
    PhotoBonesConfig (*photo_bones)(void*) = nullptr;
    bool (*photo_play_pose)(void*, std::string_view clip_path,
                            bool has_speed, float speed,
                            bool has_paused, bool paused,
                            std::string& error) = nullptr;
    bool (*photo_stop_pose)(void*, std::string& error) = nullptr;
    bool (*photo_set_pose_control)(void*, bool has_paused, bool paused,
                                   bool has_speed, float speed,
                                   bool has_scrub, float scrub_norm,
                                   std::string& error) = nullptr;
    bool (*photo_set_expression)(void*, int32_t expr_idx, std::string& error) = nullptr;
    bool (*photo_set_look_at)(void*, int32_t mode, bool has_strength, float strength, std::string& error) = nullptr;
    bool (*photo_set_character_transform)(void*, bool has_yaw, float yaw_deg,
                                          bool has_ox, float offset_x,
                                          bool has_oz, float offset_z,
                                          bool reset_transform, std::string& error) = nullptr;
    bool (*photo_set_idle_props)(void*, bool has_hide, bool hide, bool clear_now, std::string& error) = nullptr;
    bool (*photo_set_bone_gizmo)(void*, const PhotoBoneGizmoConfig& upd, std::string& error) = nullptr;
    bool (*photo_clear_bones)(void*, std::string& error) = nullptr;
    bool (*photo_set_ik_target)(void*, int32_t chain, float x, float y, float z, std::string& error) = nullptr;
    bool (*photo_clear_ik)(void*, int32_t chain, std::string& error) = nullptr;
    bool (*photo_set_cloth)(void*, const PhotoClothConfig& upd, std::string& error) = nullptr;
    bool (*photo_reset_cloth)(void*, std::string& error) = nullptr;
    bool (*photo_set_world_speed)(void*, bool active, float speed, bool frozen, std::string& error) = nullptr;
    bool (*photo_set_light)(void*, int32_t slot, const PhotoLightConfig& state, std::string& error) = nullptr;
    bool (*photo_set_lantern_suppressed)(void*, bool suppressed, std::string& error) = nullptr;
    void (*photo_tick)(void*) = nullptr;
    void (*photo_reset_overrides)(void*, bool restore_live_actor) = nullptr;
    void (*photo_shutdown)(void*) = nullptr;
    // Owner-aware replacements. Never fall back to the unscoped callbacks above.
    bool (*despawn_owned_actor)(void*, uint64_t spawn_owner, uint32_t actor_key, std::string& error) = nullptr;
    bool (*clear_owned_actors)(void*, uint64_t spawn_owner, uint32_t& out_count, std::string& error) = nullptr;
    bool (*list_owned_actors)(void*, uint64_t spawn_owner, std::vector<SpawnedActorInfo>& out) = nullptr;
    bool (*despawn_owned_prop)(void*, uint64_t spawn_owner, uint32_t actor_key, std::string& error) = nullptr;
    bool (*clear_owned_props)(void*, uint64_t spawn_owner, uint32_t& out_count, std::string& error) = nullptr;
    bool (*list_owned_props)(void*, uint64_t spawn_owner, std::vector<SpawnedPropInfo>& out) = nullptr;
    bool (*read_action)(void*, uint8_t layer, ActionSample& out, std::string& error) = nullptr;
    bool (*queue_damage)(void*, uint64_t owner, uint32_t source, uint32_t target, uint32_t hp,
                         uint32_t& ticket, std::string& error) = nullptr;
    bool (*damage_result)(void*, uint64_t owner, uint32_t ticket, DamageResult& out) = nullptr;
    bool (*audio_post_banked)(void*, std::string_view event, std::string_view bank,
                              uint32_t& playing_id, std::string& detail) = nullptr;
};

Limits configured_limits(const bsx_interface&);

struct Status {
    std::string folder, name, state;
    std::size_t peak_memory = 0;
    double last_callback_ms = 0;
    uint64_t error_count = 0;
    std::string last_error;
};

class Host {
public:
    Host(const bsx_interface&, std::filesystem::path scripts, Requirements = {}, Limits = {});
    // Disconnects subscriptions and invalidates borrowed deferred work. Destroy
    // outside callbacks; the DLL shell retains the host for process lifetime.
    ~Host();
    Host(const Host&) = delete;
    Host& operator=(const Host&) = delete;
    bool start();                         // subscribe only; does not run Lua
    std::vector<Status> status() const;    // call on the FRAME thread, outside dispatch
    std::string summary() const;          // copied, thread-safe service status
    bsx_lua_console_service_v1* console_service(); // owned by this Host
    bsx_script_status_service_v1* script_status_service();
    bsx_lua_ui_service_v1* ui_service();
    bsx_lua_ui_service_v2* ui_v2_service();
    bsx_lua_ui_service_v3* ui_v3_service();
    bsx_lua_ui_service_v4* ui_v4_service();
    bsx_lua_ui_service_v5* ui_v5_service();
    bsx_lua_toast_service_v1* toast_service();
    bsx_lua_settings_service_v1* settings_service();
    bsx_world_service_v1* world_service();
    bsx_lua_draw_service_v1* draw_service();
    bsx_lua_draw_service_v2* draw_v2_service();
    bsx_lua_draw_service_v3* draw_v3_service();
    bsx_lua_draw_service_v4* draw_v4_service();
    bsx_lua_textures_service_v1* textures_service();
    bsx_lua_approval_service_v1* approval_service();
    bsx_lua_approval_service_v2* approval_v2_service();
    bsx_lua_conflicts_service_v1* conflicts_service();
    bsx_lua_bus_service_v1* bus_service();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    friend struct HostTestAccess;
};
} // namespace bsx::lua
