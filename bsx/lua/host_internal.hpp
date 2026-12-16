// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include "host.hpp"
#include "filesystem.hpp"
#include "i18n.hpp"
#include "manifest.hpp"
#include "watcher.hpp"
#include "policies.hpp"
#include "rules.hpp"
#include <bsx/hotkeys.h>
#include <bsx/status.h>
extern "C" {
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
#include <luajit.h>
}
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <set>
#include <thread>
#include <variant>

namespace bsx::lua {
using Clock = std::chrono::steady_clock;
constexpr std::size_t string_limit = 65536;
constexpr std::size_t callback_limit = 128;
struct ReadRegion {
    std::uintptr_t base = 0;
    std::size_t size = 0;
    uint32_t state = 0, protection = 0;
};
using ReadQuery = bool (*)(std::uintptr_t, ReadRegion&) noexcept;
// Lives outside the protected Lua call: errors/longjmps cannot retain its cache.
// Only metadata is cached; every copy still uses SEH. No cache crosses threads.
class ReadScope {
public:
    explicit ReadScope(ReadQuery = nullptr) noexcept;
    ~ReadScope();
    ReadScope(const ReadScope&) = delete;
    ReadScope& operator=(const ReadScope&) = delete;
private:
    friend std::size_t readable_prefix(std::uintptr_t, std::size_t) noexcept;
    static thread_local ReadScope* current_;
    ReadScope* previous_;
    ReadQuery query_;
    std::array<ReadRegion, 64> regions_{};
    std::size_t count_ = 0, next_ = 0;
};

constexpr int console_chunk_ref = -3;
// One copied BSX payload. Request events reuse the generic fields: WEAPON_SWAP slot/slot2 in
// bucket/index; QUICK_SLOT_USE storage/index/use_parameter in bucket/index/tag and amount in
// key; LOAD_REQUEST and BATTLE_STATE use stage. STAT_CHANGE puts stat_id in tag, delta in count and
// source_kind in cause. After-call events copy the same fields as their request event plus
// after_result (and current_stage for LOAD_REQUEST_AFTER). No pointer reaches Lua.
struct Event {
    uint32_t type = 0, argument = 0, cause = 0, player_flags = 0;
    uint64_t frame = 0, key = 0, generation = 0, item_word0 = 0;
    int64_t count = 0;
    int32_t request_result = 0; // QUICK_SLOT_USE_AFTER; copied, never a borrowed pointer
    int64_t after_result = 0;   // events 17-21 and 23: the copied native result
    uint16_t bucket = 0, index = 0, tag = 0, row = 0;
    uint8_t stage = 0, previous_stage = 0, current_stage = 0;
    bool path_truncated = false;
    bool replayed = false; // SAVE_LOAD: BSX_EVENT_FLAG_REPLAYED
    bool follows_save = false; // WORLD_READY (BSX API 3); actor stays native
    uint32_t actor_key = 0, other_key = 0, skill_key = 0, producer_thread = 0;
    uint64_t combat_sequence = 0;
    std::array<char, 260> path{}; // MOVIE; longer paths are cut and marked truncated
    bsx_key_event keyboard{};
    bool prev_bool0 = false, prev_bool1 = false, cur_bool0 = false, cur_bool1 = false;
    uint32_t prev_mask = 0;
    float precipitation = 0.0f;
    int32_t signed_a = 0, signed_b = 0;
    std::array<char, 64> tag_text{};
    std::array<char, 64> sub_text{};
    std::array<char, 64> cur_display_text{};
    std::array<char, 64> prev_display_text{};
};
constexpr uint32_t BSX_EVENT_ZONE_CHANGED = BSX_EVENT_REVIVE + 1;
constexpr uint32_t BSX_EVENT_WEATHER_CHANGED = BSX_EVENT_REVIVE + 2;
constexpr uint32_t BSX_EVENT_GAMEPAD = BSX_EVENT_REVIVE + 3;
constexpr uint32_t BSX_EVENT_FISHING_RESULT = BSX_EVENT_GAMEPAD + 1;
constexpr uint32_t BSX_EVENT_LOOT_PICKUP = BSX_EVENT_GAMEPAD + 2;
constexpr uint32_t BSX_EVENT_SKILL_LEARNED = BSX_EVENT_GAMEPAD + 3;
constexpr uint32_t BSX_EVENT_SKILL_RESET = BSX_EVENT_GAMEPAD + 4;
constexpr uint32_t BSX_EVENT_PET_SUMMONED = BSX_EVENT_GAMEPAD + 5;
constexpr uint32_t BSX_EVENT_QUEST_DIALOGUE = BSX_EVENT_GAMEPAD + 6;
constexpr uint32_t BSX_EVENT_JOURNAL_UNLOCKED = BSX_EVENT_GAMEPAD + 7;
constexpr uint32_t BSX_EVENT_MINIGAME_RECORD = BSX_EVENT_GAMEPAD + 8;
constexpr uint32_t BSX_EVENT_BOSS_RUSH_EVENT = BSX_EVENT_GAMEPAD + 9;
constexpr uint32_t BSX_EVENT_COMBAT_DAMAGE = BSX_EVENT_GAMEPAD + 10;
constexpr uint32_t BSX_EVENT_WAVE21_FIRST = BSX_EVENT_FISHING_RESULT;
constexpr uint32_t BSX_EVENT_WAVE21_LAST = BSX_EVENT_COMBAT_DAMAGE;
constexpr uint32_t BSX_EVENT_WEAPON_DRAW = BSX_EVENT_COMBAT_DAMAGE + 1u;
constexpr uint32_t BSX_EVENT_ATTACK_HIT = BSX_EVENT_WEAPON_DRAW + 1u;
constexpr uint32_t BSX_EVENT_KILL = BSX_EVENT_WEAPON_DRAW + 2u;
constexpr uint32_t BSX_EVENT_JUST_ACTION = BSX_EVENT_WEAPON_DRAW + 3u;
constexpr uint32_t BSX_EVENT_GROGGY_CHANGED = BSX_EVENT_WEAPON_DRAW + 4u;
constexpr uint32_t BSX_EVENT_BUFF_APPLIED = BSX_EVENT_WEAPON_DRAW + 5u;
constexpr uint32_t BSX_EVENT_BUFF_REMOVED = BSX_EVENT_WEAPON_DRAW + 6u;
constexpr uint32_t BSX_EVENT_INTERACTION_REQUEST = BSX_EVENT_BUFF_REMOVED + 1u;
constexpr uint32_t BSX_EVENT_INTERACTION_RECEIVED = BSX_EVENT_INTERACTION_REQUEST + 1u;
constexpr uint32_t BSX_EVENT_INTERACTION_RESULT = BSX_EVENT_INTERACTION_RECEIVED + 1u;
constexpr uint32_t BSX_EVENT_API8_FIRST = BSX_EVENT_ATTACK_HIT;
constexpr uint32_t BSX_EVENT_API8_LAST = BSX_EVENT_INTERACTION_RESULT;
constexpr uint32_t BSX_EVENT_LANGUAGE_CHANGED = BSX_EVENT_INTERACTION_RESULT + 1u;
constexpr uint32_t BSX_EVENT_CHARACTER_CHANGED = BSX_EVENT_LANGUAGE_CHANGED + 1u;
class DevBridge;
struct AudioRuntime;
struct Runtime;
struct Script;
struct HandleRef {
    Script* script = nullptr;
    uint64_t generation = 0;
    uint64_t id = 0;
    enum Kind { cb_event, cb_hotkey, cb_timer, cb_bus_sub, cb_bus_provider, cb_mod_export, cb_game_hook, cb_tween, cb_audio } kind = cb_event;
};
struct BusValue {
    enum Kind { Nil, Bool, Number, String, Table } kind = Nil;
    bool b = false;
    double n = 0;
    std::string s;
    std::vector<std::pair<BusValue, BusValue>> items;
};
struct Script {
    Runtime& owner;
    std::string folder;
    Manifest manifest;
    std::string state = "pending";
    std::atomic<bool> state_on{false};
    std::string dep_error;
    bool tweaks_json_attempted = false;
    bool has_tweaks_json_snapshot = false;
    std::string tweaks_json_snapshot;
    std::unique_ptr<Directory> directory, data;
    // Lua modules for require, from the approved snapshot (lower-case relative path -> source). Empty for
    // a script without changes or native approval: its require reads the folder when called.
    ScriptFiles modules;
    bool module_snapshot = false;
    ScriptFiles locale_files;
    bool locale_snapshot = false;
    std::string localized_name;
    std::unique_ptr<I18nState> i18n;
    lua_State* L = nullptr;
    std::size_t memory = 0, peak = 0;
    bool memory_failed = false;
    std::atomic<bool> expired{false};
    double last_ms = 0;
    struct Callback { uint64_t id = 0; uint32_t event = 0; int ref = LUA_NOREF; bool active = false; };
    struct Timer { uint64_t id = 0; Clock::time_point due; int ref = LUA_NOREF; int64_t repeat_ms = 0; };
    uint64_t running_timer_id = 0;
    bool running_timer_cancelled = false;
    std::vector<Callback> callbacks;
    struct Hotkey { Script* script = nullptr; uint64_t id = 0; int ref = LUA_NOREF; uint64_t token = 0; bool active = false; };
    std::vector<Hotkey> hotkeys;
    const bsx_hotkeys_service_v1* hotkey_service = nullptr;
    std::vector<Timer> timers;
    std::size_t slot = 0, queued_timers = 0;
    std::size_t queued_events = 0;
    std::size_t draw_count = 0; // guarded by owner.ui_mutex
    uint64_t dropped_events = 0;
    bool queue_overflow_warn = false;
    bool keys_lost = false;
    std::atomic<uint64_t> generation{0};
    uint64_t next_handle_id = 1;
    unsigned emit_depth = 0;
    bool call_active = false;
    // Snapshot generations invalidate at event receipt, even if the Lua queue is full.
    // Identity values are comparison tokens only; never dereference them later.
    std::atomic<uint64_t> ability_epoch{1};
    std::atomic<uint64_t> snapshot_generation{1};
    std::array<std::uintptr_t, 3> snapshot_identity{};
    std::array<bool, BSX_EVENT_REVIVE + 1> subscriptions{};
    unsigned resume_depth = 0; // nested coroutine.resume calls, see sandbox.cpp
    bsx_event_fn receiver = nullptr;
    std::atomic<bool> stopping{false};
    std::atomic<bool> paused{false};
    std::chrono::nanoseconds host_call_elapsed{0};
    uint64_t host_call_cpu_ns = 0;
    bool console = false;
    bool changes_allowed = false;
    bool native_allowed = false;
    bool capture_kb = false;
    bool capture_mouse = false;
    bool capture_camera = false;
    std::vector<uint32_t> preset_part_keys;
    struct HudClassOp {
        std::string element;
        std::string class_name;
        bool added = true;
    };
    std::map<std::string, bool> hud_element_overrides;
    std::vector<HudClassOp> hud_class_overrides;
    bool hud_classes_suspended = false;
    std::set<uint32_t> pacified_actor_keys;
    // Identifies this load even if the script object or its address is reused.
    uint64_t spawn_owner = 0;
    bool spawned_actors = false;
    bool spawned_props = false;
    bool used_photo = false;
    std::string changes_note, native_failure, pending_changes_sha256;
    uint32_t required_caps_mask = 0;
    uint32_t missing_caps_mask = 0;
    std::string caps_summary;
    uint64_t error_count = 0;
    std::string last_error, approval_lines;
    std::array<char, 2048> traceback{};
    std::vector<std::shared_ptr<void>> patches;
    struct RuleSlot { std::shared_ptr<rules::Rule> rule; std::shared_ptr<void> hook; };
    std::vector<RuleSlot> rules;  // native tier; hooks released on stop before Lua closes
    std::shared_ptr<rules::Cells> cells;  // $0..$15 shared by the script's rules; new on each load
    std::vector<int> finalizers;
    std::set<uint64_t> vfx_handles;
    std::vector<std::string> last_required_ids;
    std::map<std::string, PackResults, std::less<>> packs;
    std::map<std::pair<std::string, std::string>, std::string> config;
    std::set<std::pair<std::string, std::string>> config_dirty;
    Clock::time_point suppress_settings_reload_until{};
    const bsx_cosave_service_v1* cosave = nullptr;
    bsx_cosave_handle cosave_handle = 0;
    using SaveValue = std::variant<std::string, double>;
    std::map<std::string, SaveValue> save_values;
    Clock::time_point log_window{};
    unsigned log_count = 0;
    // Native buffers are bounded separately. Keep them in the state owner so a
    // Lua longjmp on allocation cannot skip a C++ destructor and leak them.
    std::string source, scratch, error;
    void set_state(std::string next) {
        state = std::move(next);
        state_on.store(state == "on", std::memory_order_release);
    }
    explicit Script(Runtime& r) : owner(r) {}
    ~Script();
    void stop(bool unload);
    void off(std::string why);
    void record_error(const std::string& why, const char* outcome);
    bsx_result subscribe(uint32_t);
    std::size_t active_callbacks() const noexcept;
    bool cancel_handle(HandleRef::Kind, uint64_t id);
    bool is_handle_active(HandleRef::Kind, uint64_t id) const noexcept;
    bool call(int ref, const Event* event = nullptr, bool keep_ref = false);
    bool run_protected(lua_CFunction body, void* user, std::string* error_out = nullptr);
    std::string display_state() const {
        std::string out = state;
        if (state == "on" && native_allowed) out = "on (native: safety promises off)";
        else if (state == "on" && !changes_note.empty()) out = "on (read-only: " + changes_note + ")";
        if (state == "on" && paused.load(std::memory_order_relaxed)) out += " [paused]";
        return out;
    }
    static void* allocate(void*, void*, std::size_t, std::size_t);
};
class Watchdog {
public:
    Watchdog();
    ~Watchdog();
    void arm(Script&, std::chrono::milliseconds);
    void disarm();
    struct Saved {
        Script* script = nullptr;
        std::chrono::milliseconds budget{50};
        Clock::time_point deadline{};
        Clock::time_point hard_deadline{};
        uint64_t start_cpu_ns = 0;
        uint64_t host_cpu_ns = 0;
        unsigned pause_depth = 0;
        Clock::time_point pause_start{};
        uint64_t pause_cpu_start_ns = 0;
    };
    Saved swap(Script&, std::chrono::milliseconds);
    void restore(const Saved&);
    void pause_host_call() noexcept;
    void resume_host_call() noexcept;
    class HostPause {
    public:
        explicit HostPause(Watchdog& w) noexcept : w_(w) { w_.pause_host_call(); }
        ~HostPause() { w_.resume_host_call(); }
        HostPause(const HostPause&) = delete;
        HostPause& operator=(const HostPause&) = delete;
    private:
        Watchdog& w_;
    };
private:
    std::mutex mutex_;
    std::condition_variable cv_;
    Script* active_ = nullptr;
    std::chrono::milliseconds budget_{50};
    Clock::time_point deadline_{};
    Clock::time_point hard_deadline_{};
    uint64_t start_cpu_ns_ = 0;
    uint64_t host_cpu_ns_ = 0;
    unsigned pause_depth_ = 0;
    Clock::time_point pause_start_{};
    uint64_t pause_cpu_start_ns_ = 0;
    uint32_t lua_tid_ = 0;
    void* lua_thread_ = nullptr;
    bool stopping_ = false;
    std::thread thread_;
    void bind_current_thread_locked() noexcept;
    static void stop_hook(lua_State*, lua_Debug*);
    void run();
};
struct DeferredSignal {
    std::mutex mutex;
    bool ready = false;
    // BSX borrows user data and has no cancel-defer. One bounded ticket survives
    // Host destruction until delivery; it contains no Runtime/Lua pointers.
    std::shared_ptr<DeferredSignal> pending;
    static void receive(void*) noexcept;
};
struct Runtime {
    bsx_interface api;
    std::filesystem::path root;
    Requirements requirements;
    ReadQuery read_query = nullptr; // internal fake-host seam; null uses VirtualQuery
    Limits limits;
    Watchdog watchdog;
    std::shared_ptr<Policies> policies = std::make_shared<Policies>();
    Script* clock_owner = nullptr;  // the native script whose cdal.clock_rate is in force
    double clock_factor = 1.0;
    bool clock_paused = false;
    double clock_paused_factor = 1.0;
    // Once the clock has been changed, the host rebases it at the same factor
    // every clock_rebase_interval, so the 32-bit clocks stay well inside their
    // wrap range and a late-loaded winmm.dll gets its timeGetTime hook.
    bool clock_used = false;
    std::chrono::steady_clock::time_point clock_rebased{};
    void rebase_clock();
    std::vector<std::unique_ptr<Script>> scripts;
    std::unique_ptr<Watcher> watcher;
    std::map<std::string, Clock::time_point> changed;
    std::shared_ptr<DeferredSignal> deferred = std::make_shared<DeferredSignal>();
    struct Pending { Script* script; uint64_t generation; Event event; int ref = LUA_NOREF; uint64_t handle_id = 0; };
    struct Work { Script* script; uint64_t generation; int ref; uint64_t handle_id = 0; int64_t repeat_ms = 0; };
    std::vector<Work> work;
    std::vector<Work> ready_work;
    struct BusSubscription { Script* script = nullptr; uint64_t generation = 0; uint64_t handle_id = 0; std::string topic; int ref = LUA_NOREF; };
    struct BusMessage { std::string topic; BusValue payload; Script* sender = nullptr; uint64_t sender_generation = 0; };
    struct BusProvider { Script* script = nullptr; uint64_t generation = 0; uint64_t handle_id = 0; std::string name; int ref = LUA_NOREF; };
    std::vector<BusSubscription> bus_subs;
    std::vector<BusMessage> bus_queue;
    std::vector<BusProvider> bus_providers;
    struct NativeBusOutbound {
        std::string topic;
        std::string json;
    };
    struct NativeBusSub {
        uint64_t id = 0;
        std::string filter;
        bool is_prefix = false;
        std::deque<NativeBusOutbound> pending;
        uint64_t dropped = 0;
    };
    std::mutex native_bus_mutex;
    std::vector<BusMessage> native_bus_inbound;
    std::vector<NativeBusSub> native_bus_subs;
    uint64_t next_native_bus_sub_id = 1;
    bsx_lua_bus_service_v1 bus_api{};
    unsigned bus_call_depth = 0;
    struct ModExport { Script* script = nullptr; uint64_t generation = 0; uint64_t id = 0; std::string name; int ref = LUA_NOREF; };
    std::vector<ModExport> mod_exports;
    unsigned mod_call_depth = 0;
    struct GameHookEntry {
        Script* script = nullptr;
        uint64_t generation = 0;
        uint64_t id = 0;
        std::string folder;
        std::string channel;
        std::string target;
        int priority = 0;
        double mult = 1.0;
        double add = 0.0;
        bool enabled = true;
        bool from_tweaks_json = false;
        bool apply_failed = false;
    };
    std::vector<GameHookEntry> game_hooks;
    std::set<std::string> game_hooks_owned_channels;
    struct HookOverride {
        bool has_priority = false;
        int priority = 0;
        bool muted = false;
    };
    std::map<std::pair<std::string, std::string>, HookOverride> hook_overrides;
    std::map<std::string, double> hook_channel_effective;
    std::map<std::string, std::string> hook_channel_winner;
    std::mutex conflicts_mutex;
    std::string conflicts_snapshot_cache = "{\"channels\":[],\"overrides\":[]}";
    std::atomic<bool> conflicts_dirty{false};
    std::atomic<bool> vfx_world_left{false};
    bsx_lua_conflicts_service_v1 conflicts_api{};
    std::unique_ptr<Script> preview_script;
    struct ItemTweakOriginal {
        uint16_t row = 0;
        bool has_orig_stack = false;
        int64_t orig_stack = 0;
        bool has_orig_dur = false;
        uint16_t orig_dur = 0;
        bool has_orig_cooldown = false;
        int64_t orig_cooldown[3]{};
    };
    struct ItemTweakOverride {
        Script* script = nullptr;
        uint64_t generation = 0;
        uint16_t row = 0;
        bool has_stack = false;
        int64_t max_stack = 0;
        bool has_dur = false;
        uint16_t max_dur = 0;
        bool has_cooldown = false;
        int64_t cooldown_ms = 0;
    };
    std::map<uint16_t, ItemTweakOriginal> item_tweak_originals;
    std::vector<ItemTweakOverride> item_tweaks;

    struct StoreTweakOriginal {
        uint16_t row = 0;
        StoreTweakFields orig{};
    };
    struct StoreTweakOverride {
        Script* script = nullptr;
        uint64_t generation = 0;
        uint16_t row = 0;
        StoreTweakFields fields{};
    };
    std::map<uint16_t, StoreTweakOriginal> store_tweak_originals;
    std::vector<StoreTweakOverride> store_tweaks;

    struct BuffTweakOriginal {
        uint16_t row = 0;
        BuffTweakFields orig{};
    };
    struct BuffTweakOverride {
        Script* script = nullptr;
        uint64_t generation = 0;
        uint16_t row = 0;
        BuffTweakFields fields{};
    };
    std::map<uint16_t, BuffTweakOriginal> buff_tweak_originals;
    std::vector<BuffTweakOverride> buff_tweaks;

    struct CraftToolTweakOriginal {
        uint16_t row = 0;
        CraftToolTweakFields orig{};
    };
    struct CraftToolTweakOverride {
        Script* script = nullptr;
        uint64_t generation = 0;
        uint16_t row = 0;
        CraftToolTweakFields fields{};
    };
    std::map<uint16_t, CraftToolTweakOriginal> craft_tool_tweak_originals;
    std::vector<CraftToolTweakOverride> craft_tool_tweaks;

    struct RecipeTweakOriginal {
        uint16_t row = 0;
        RecipeTweakFields orig{};
    };
    struct RecipeTweakOverride {
        Script* script = nullptr;
        uint64_t generation = 0;
        uint16_t row = 0;
        RecipeTweakFields fields{};
    };
    std::map<uint16_t, RecipeTweakOriginal> recipe_tweak_originals;
    std::vector<RecipeTweakOverride> recipe_tweaks;

    struct SublevelCapOverride {
        Script* script = nullptr;
        uint64_t generation = 0;
        uint16_t ordinal = 0;
        int32_t cap = 0;
    };
    std::map<uint16_t, int32_t> sublevel_cap_originals;
    std::vector<SublevelCapOverride> sublevel_cap_tweaks;

    struct CharScaleOverride {
        Script* script = nullptr;
        uint64_t generation = 0;
        uint16_t row = 0;
        float scale = 1.0f;
    };
    std::map<uint16_t, float> char_scale_originals;
    std::vector<CharScaleOverride> char_scale_tweaks;

    struct BanDaysOverride {
        Script* script = nullptr;
        uint64_t generation = 0;
        uint32_t days = 1;
    };
    bool has_minigame_ban_days_orig = false;
    uint32_t minigame_ban_days_orig = 1;
    std::vector<BanDaysOverride> minigame_ban_days_tweaks;

    struct GameplayTweakOriginal {
        bool is_bool = false;
        bool active = false;
        bool orig_bool = false;
        double orig_num = 1.0;
    };
    struct GameplayTweakOverride {
        Script* script = nullptr;
        uint64_t generation = 0;
        std::string key;
        bool is_bool = false;
        bool bool_val = false;
        double num_val = 1.0;
    };
    std::map<std::string, GameplayTweakOriginal> gameplay_tweak_originals;
    std::vector<GameplayTweakOverride> gameplay_tweaks;
    struct StatBonusOverride {
        Script* script = nullptr;
        uint64_t generation = 0;
        uint32_t stat_id = 0;
        int64_t delta = 0;
    };
    std::vector<StatBonusOverride> stat_bonus_tweaks;
    struct WeatherTweakOverride {
        Script* script = nullptr;
        uint64_t generation = 0;
        float precip = 0.0f;
        float humidity = 0.0f;
        float cloud = 0.0f;
        float wind_dir = 0.0f;
        float wind_speed = 0.0f;
        float rain = 0.0f;
        float snow = 0.0f;
        WeatherAtmosphereOpts ex{};
    };
    std::vector<WeatherTweakOverride> weather_tweaks;
    struct DofTweakOverride {
        Script* script = nullptr;
        uint64_t generation = 0;
        bool enabled = true;
        float focus_dist = 5.0f;
        float focal_len = 35.0f;
        float aperture = 2.8f;
        float bokeh_size = 4.0f;
    };
    std::vector<DofTweakOverride> dof_tweaks;
    struct PartVisTweakOverride {
        Script* script = nullptr;
        uint64_t generation = 0;
        uint32_t part_key = 0;
        int8_t mode = -1;
    };
    std::vector<PartVisTweakOverride> part_vis_tweaks;
    bool last_input_kb = false;
    bool last_input_mouse = false;
    bool last_input_cam = false;
    std::atomic<bool> has_zone_obs{false};
    bool last_in_safe_zone = false;
    bool last_in_town = false;
    std::atomic<bool> has_weather_obs{false};
    uint32_t last_weather_mask = 0;
    bool has_locale_obs = false;
    uint64_t last_locale_revision = 0;
    LocaleState current_locale;
    std::mutex queue_mutex;
    std::vector<Pending> queue;
    std::size_t queue_global_cap = 256;
    uint64_t dropped_events_total = 0;
    bool keys_lost = false; // under queue_mutex; guarantees a Lua reset on overflow
    std::thread::id game_thread;
    std::atomic<uint32_t> game_thread_id{0};
    std::atomic_flag dispatching = ATOMIC_FLAG_INIT;
    bool started = false, discovered = false, reported = false;
    std::atomic<uint64_t> world_epoch{1};
    std::atomic<bool> world_ready{false};
    std::atomic<uint64_t> world_generation{0};
    struct FocusedIdentity {
        bool valid = false;
        uint32_t key = 0;
        uint16_t character_row = 0;
        std::string character_name;
        std::string display_name;
        uint8_t kind = 0;
        bool split = false;
    };
    struct FocusedCharacterTracker {
        FocusedIdentity baseline;
        FocusedIdentity candidate;
        uint32_t candidate_confirm_count = 0;
        uint64_t last_seen_seq = 0;
        uint64_t last_seen_frame = 0;
        bool has_seen_obs = false;
        bool pending_non_save_load = false;
        bool reset_baseline_on_next_stable = true;
    };
    mutable std::mutex focused_char_mutex;
    FocusedCharacterTracker focused_char;
    void reset_focused_character_baseline() noexcept {
        std::lock_guard<std::mutex> lock(focused_char_mutex);
        focused_char.baseline = {};
        focused_char.candidate = {};
        focused_char.candidate_confirm_count = 0;
        focused_char.pending_non_save_load = false;
        focused_char.reset_baseline_on_next_stable = true;
    }
    void note_focused_character_load_request() noexcept {
        std::lock_guard<std::mutex> lock(focused_char_mutex);
        focused_char.candidate = {};
        focused_char.candidate_confirm_count = 0;
        focused_char.pending_non_save_load = true;
    }
    std::atomic<bool> tweaks_need_reapply{false};
    std::atomic<uint32_t> movie_depth{0};
    std::atomic<bool> has_battle{false};
    std::atomic<bool> in_battle{false};
    bool snapshot_hook_attempted = false;
    bool snapshot_hook_ready = false;
    std::string snapshot_hook_error;
    bool server_queue_attempted = false;
    bool server_queue_ready = false;
    std::string server_queue_error;
    std::array<bool, 8> state_subscriptions{};
    std::array<bool, 13> spy_subscriptions{};
    struct EventSpyEntry {
        uint64_t seq = 0;
        uint64_t ts_ms = 0;
        uint32_t event_type = 0;
        std::string name;
        std::string summary;
    };
    static constexpr std::size_t event_spy_capacity = 200;
    Clock::time_point spy_epoch = Clock::now();
    std::mutex event_spy_mutex;
    std::deque<EventSpyEntry> event_spy_ring;
    uint64_t next_event_spy_seq = 1;
    std::string published_status;
    std::string published_scripts;
    std::vector<bsx_status_row_v1> published_rows;
    mutable std::mutex status_mutex;
    std::unique_ptr<Script> console;
    std::mutex console_mutex;
    std::vector<std::string> console_pending;
    std::string console_output;
    std::vector<std::string>* dev_eval_capture = nullptr;
    std::unique_ptr<DevBridge> dev_bridge;
    bsx_lua_console_service_v1 console_api{};
    bsx_script_status_service_v1 script_status_api{};
    struct UiWidget {
        uint64_t widget_id = 0;
        uint32_t kind = BSX_LUA_UI_TEXT;
        bool bool_value = false;
        float float_value = 0.0f, min_value = 0.0f, max_value = 1.0f;
        std::string label;
        int callback_ref = LUA_NOREF;
        int32_t int_value = 0;
        int32_t item_count = 0;
        float color[4]{1.0f, 1.0f, 1.0f, 1.0f};
        std::string text_value;
        std::string items_nul;
        uint32_t list_version = 0;
        std::vector<std::string> list_items;
    };
    struct UiPanel {
        Script* script = nullptr;
        uint64_t generation = 0;
        uint64_t panel_id = 0;
        std::string owner, title;
        bool has_hud_config = false;
        bool is_hud = false;
        bool hud_solo = false;
        bool hud_hide_when_closed = false;
        float hud_alpha = 0.45f;
        float hud_x = -1.0f;
        float hud_y = -1.0f;
        float hud_w = 0.0f;
        float hud_h = 0.0f;
        uint32_t theme_mask = 0;
        float theme_accent[4]{1.0f, 1.0f, 1.0f, 1.0f};
        float theme_child_bg[4]{1.0f, 1.0f, 1.0f, 1.0f};
        float theme_frame_bg[4]{1.0f, 1.0f, 1.0f, 1.0f};
        float theme_text[4]{1.0f, 1.0f, 1.0f, 1.0f};
        float theme_border[4]{1.0f, 1.0f, 1.0f, 1.0f};
        float theme_header[4]{1.0f, 1.0f, 1.0f, 1.0f};
        std::vector<UiWidget> widgets;
    };
    struct UiAction {
        uint64_t panel_id = 0, widget_id = 0;
        uint32_t kind = 0;
        bool bool_value = false;
        float float_value = 0.0f;
        int32_t int_value = 0;
        std::string text_value;
        float color[4]{1.0f, 1.0f, 1.0f, 1.0f};
    };
    struct UiToast {
        uint64_t toast_id = 0;
        Script* script = nullptr;
        uint64_t generation = 0;
        uint32_t level = BSX_LUA_TOAST_INFO;
        uint32_t duration_ms = 2800;
        Clock::time_point expires_at{};
        std::string owner, text;
    };
    struct UiDrawPrimitive {
        Script* script = nullptr;
        uint64_t generation = 0;
        uint32_t kind = BSX_LUA_DRAW_LINE;
        uint32_t color = 0xFFFFFFFFu;
        bool filled = false;
        uint8_t font_id = 0;
        uint8_t text_style = 0;
        float x1 = 0, y1 = 0, x2 = 0, y2 = 0, x3 = 0, y3 = 0, radius = 0, thickness = 1.5f, font_scale = 1.0f;
        uint64_t texture_id = 0;
        std::string owner, text;
    };
    struct DecodedTexture {
        Script* script = nullptr;
        uint64_t generation = 0;
        uint64_t texture_id = 0;
        std::string key;
        uint32_t width = 0, height = 0;
        std::vector<uint8_t> rgba;
    };
    std::mutex ui_mutex;
    std::vector<UiPanel> ui_panels;
    std::vector<UiAction> ui_actions;
    std::vector<UiToast> ui_toasts;
    std::vector<UiDrawPrimitive> ui_draws;
    std::vector<UiDrawPrimitive> ui_draws_published;
    bool in_frame_dispatch = false;
    std::vector<DecodedTexture> ui_textures;
    std::atomic<float> viewport_w{1920.0f};
    std::atomic<float> viewport_h{1080.0f};
    uint64_t next_ui_id = 1;
    bsx_lua_ui_service_v1 ui_api{};
    bsx_lua_ui_service_v2 ui_v2_api{};
    bsx_lua_ui_service_v3 ui_v3_api{};
    bsx_lua_ui_service_v4 ui_v4_api{};
    bsx_lua_ui_service_v5 ui_v5_api{};
    bsx_lua_toast_service_v1 toast_api{};
    bsx_lua_draw_service_v1 draw_api{};
    bsx_lua_draw_service_v2 draw_v2_api{};
    bsx_lua_draw_service_v3 draw_v3_api{};
    bsx_lua_draw_service_v4 draw_v4_api{};
    bsx_lua_textures_service_v1 textures_api{};
    struct TweenEntry {
        Script* script = nullptr;
        uint64_t generation = 0;
        uint64_t id = 0;
        int ease_kind = 0;
        bool is_table = false;
        double start_scalar = 0.0;
        double end_scalar = 0.0;
        std::vector<std::string> keys;
        std::vector<int64_t> key_indices;
        std::vector<double> start_vals;
        std::vector<double> end_vals;
        Clock::time_point start_time{};
        double duration_sec = 0.0;
        int on_update_ref = LUA_NOREF;
        int on_done_ref = LUA_NOREF;
        bool active = true;
    };
    std::vector<TweenEntry> tweens;
    std::mutex memory_trim_mutex;
    std::condition_variable memory_trim_cv;
    std::thread memory_trim_thread;
    Clock::time_point last_memory_trim{};
    bool has_memory_trim = false;
    bool memory_trim_in_progress = false;
    bool memory_trim_requested = false;
    bool memory_trim_stopping = false;
    double memory_trim_pending_before_mb = 0.0;
    uint64_t last_trim_seq = 0;
    double last_trim_before_mb = 0.0;
    double last_trim_after_mb = 0.0;
    double last_trim_freed_mb = 0.0;
    std::array<double, 120> frame_dt_ms{};
    std::size_t frame_dt_count = 0;
    std::size_t frame_dt_next = 0;
    Clock::time_point last_frame_ts{};
    bool has_last_frame_ts = false;
    Clock::time_point host_started_ts = Clock::now();
    uint64_t total_frames = 0;
    void* cached_main_hwnd = nullptr;
    int cached_monitor_hz = 0;
    int cached_monitor_vw = 0;
    int cached_monitor_vh = 0;
    Clock::time_point cached_monitor_hz_ts{};
    std::unique_ptr<AudioRuntime> audio;
    bsx_lua_approval_service_v1 approval_api{};
    bsx_lua_approval_service_v2 approval_v2_api{};
    bsx_lua_settings_service_v1 settings_api{};
    std::mutex settings_mutex;
    std::mutex ini_mutex;
    std::mutex approval_mutex;
    std::map<std::string, std::string> approved_changes_sha;
    std::map<std::string, std::string> expected_pending_sha;
    struct PendingApprovalRequest {
        std::string folder;
        uint32_t enable_caps_mask = 0;
    };
    std::vector<std::string> pending_approval_reloads;
    std::vector<PendingApprovalRequest> pending_approval_requests;
    uint32_t session_enabled_caps = 0;
    std::vector<bsx_lua_pending_approval_v1> pending_approvals_snapshot;
    std::vector<bsx_lua_pending_approval_v2> pending_approvals_v2_snapshot;
    bsx_world_service_v1 world_api{};
    void init_console_service();
    void init_ui_service();
    void init_approval_service();
    void init_conflicts_service();
    void init_bus_service();
    void init_settings_service();
    void init_world_service();
    void run_console();
    bool exec_console_source(std::string source, std::string* error_out = nullptr);
    void console_line(std::string_view);
    Runtime(const bsx_interface&, std::filesystem::path, Requirements, Limits);
    ~Runtime();
    bool start();
    void ensure_state_subscriptions();
    static void receive(uint32_t, const void*, void*) noexcept;
    static void state_receive(uint32_t, const void*, void*) noexcept;
    static void spy_receive(uint32_t, const void*, void*) noexcept;
    template<std::size_t Slot> static void script_receive(uint32_t, const void*, void*) noexcept;
    static void hotkey_receive(uint32_t, const void*, void*) noexcept;
    void record_event_spy(const Event&) noexcept;
    void frame(const Event&);
    void discover();
    void load(Script&);
    void reload_changes();
    std::size_t reload_scripts(std::set<std::string> folders, bool unload);
    void emit(Script&, const Event&);
    void set_script_paused(Script&, bool);
    void publish_status();
    void log(bsx_log_level, const std::string&) noexcept;
};
struct Host::Impl : Runtime { using Runtime::Runtime; };
int setup_sandbox(lua_State*);
int register_event_callback(lua_State*, uint32_t event, int fn_idx);
void setup_modules(lua_State*, int globals);
void setup_save_module(lua_State*, int bsx_table);
void register_save(Script&);
void setup_bus_module(lua_State*, int bsx_table);
void deliver_bus_events(Runtime&);
bool cancel_bus_handle(Script&, HandleRef::Kind, uint64_t id);
bool is_bus_handle_active(const Script&, HandleRef::Kind, uint64_t id) noexcept;
void cleanup_bus(Script&);
bool serialize_lua_value(lua_State*, int idx, BusValue& out, std::string& error);
void push_serialized_value(lua_State*, const BusValue&);
bool recompute_game_hooks(Runtime&, const Runtime::GameHookEntry* changed = nullptr,
                          const Runtime::GameHookEntry* previous = nullptr, std::string* error = nullptr);
void cleanup_game_hooks(Script&);
bool valid_hook_channel_name(std::string_view channel) noexcept;
void load_hook_overrides(Runtime&);
bool save_hook_overrides(const Runtime&, std::string& error);
void refresh_conflicts_snapshot(Runtime&);
std::string conflicts_snapshot_json(Runtime&);
bool set_hook_override_entry(Runtime&, std::string_view channel, std::string_view script_id,
                             bool has_priority, int priority, bool has_muted, bool muted,
                             std::string& error);
bool clear_hook_overrides(Runtime&, std::string& error);
bool apply_tweaks_preview(Runtime&, std::string_view json_text, std::size_t& applied_out, std::string& error);
void revert_tweaks_preview(Runtime&);
bool apply_item_tweak(Script&, uint16_t row, bool set_stack, int64_t max_stack,
                      bool set_dur, uint16_t max_dur, bool set_cooldown, int64_t cooldown_ms,
                      std::string& error);
bool revert_item_tweak(Script&, uint16_t row, std::string& error);
bool apply_store_tweak(Script&, uint16_t row, const StoreTweakFields&, std::string& error);
bool revert_store_tweak(Script&, uint16_t row, std::string& error);
bool apply_buff_tweak(Script&, uint16_t row, const BuffTweakFields&, std::string& error);
bool revert_buff_tweak(Script&, uint16_t row, std::string& error);
bool apply_craft_tool_tweak(Script&, uint16_t row, const CraftToolTweakFields&, std::string& error);
bool revert_craft_tool_tweak(Script&, uint16_t row, std::string& error);
bool apply_recipe_tweak(Script&, uint16_t row, const RecipeTweakFields&, std::string& error);
bool revert_recipe_tweak(Script&, uint16_t row, std::string& error);
bool apply_sublevel_cap_tweak(Script&, uint16_t ordinal, int32_t cap, std::string& error);
bool revert_sublevel_cap_tweak(Script&, uint16_t ordinal, std::string& error);
bool apply_char_scale_tweak(Script&, uint16_t row, float scale, std::string& error);
bool revert_char_scale_tweak(Script&, uint16_t row, std::string& error);
bool apply_minigame_ban_days_tweak(Script&, uint32_t days, std::string& error);
bool apply_gameplay_tweak_num(Script&, std::string_view key, double value, std::string& error);
bool apply_gameplay_tweak_optional_num(Script&, std::string_view key, bool active, double value, std::string& error);
bool apply_gameplay_tweak_bool(Script&, std::string_view key, bool value, std::string& error);
bool revert_gameplay_tweak(Script&, std::string_view key, std::string& error);
bool reconcile_stat_bonus(Runtime&, uint32_t stat_id, std::string& error);
bool apply_weather_tweak(Script&, float precip, float humidity, float cloud,
                         float wind_dir, float wind_speed, float rain, float snow,
                         std::string& error);
bool apply_weather_tweak(Script&, float precip, float humidity, float cloud,
                         float wind_dir, float wind_speed, float rain, float snow,
                         const WeatherAtmosphereOpts& ex, std::string& error);
bool clear_weather_tweak(Script&, std::string& error);
void cleanup_weather_tweaks(Script&);
bool apply_dof_tweak(Script&, bool active, bool enabled, float focus_dist,
                     float focal_len, float aperture, float bokeh_size,
                     std::string& error);
void cleanup_dof_tweaks(Script&);
bool apply_part_vis_tweak(Script&, uint32_t part_key, int8_t mode, std::string& error);
bool clear_part_vis_tweaks(Script&, std::string& error);
void cleanup_part_vis_tweaks(Script&);
bool apply_tweaks_json(Script&, std::string_view json_text, std::size_t& applied_out, std::string& error);
void apply_autoload_tweaks(Script&);
void cleanup_item_tweaks(Script&);
void cleanup_store_tweaks(Script&);
void cleanup_buff_tweaks(Script&);
void cleanup_craft_tool_tweaks(Script&);
void cleanup_recipe_tweaks(Script&);
void cleanup_sublevel_cap_tweaks(Script&);
void cleanup_char_scale_tweaks(Script&);
void cleanup_minigame_ban_days_tweaks(Script&);
void cleanup_gameplay_tweaks(Script&);
void cleanup_script_pacified_actors(Script&);
void cleanup_script_spawns(Script&, bool include_actors);
void cleanup_script_photo(Script&);
void cleanup_stat_bonuses(Script&);
bool sync_input_capture(Runtime&, std::string& error);
void cleanup_input_capture(Script&);
void cleanup_appearance_preset(Script&);
void poll_env_events(Runtime&, uint64_t frame_num);
void setup_ui_module(lua_State*, int bsx_table);
void deliver_ui_actions(Runtime&);
void cleanup_ui(Script&);
void setup_tween_module(lua_State*, int bsx_table);
void setup_memory_module(lua_State*, int bsx_table);
void stop_memory_trim_worker(Runtime&) noexcept;
void setup_system_module(lua_State*, int bsx_table);
void tick_tweens(Runtime&);
void cleanup_tweens(Script&);
bool cancel_tween_handle(Script&, uint64_t id) noexcept;
bool is_tween_handle_active(const Script&, uint64_t id) noexcept;
struct CameraProjection {
    double cam_x = 0.0, cam_y = 0.0, cam_z = 0.0;
    double fwd_x = 0.0, fwd_y = 0.0, fwd_z = 1.0;
    double right_x = 1.0, right_y = 0.0, right_z = 0.0;
    double up_x = 0.0, up_y = 1.0, up_z = 0.0;
    double vw = 1920.0, vh = 1080.0;
    double tan_half_x = 0.0, tan_half_y = 0.0;
};
bool read_camera_projection(Script&, CameraProjection& out, std::string& reason);
bool project_world_segment(const CameraProjection& cam,
                           double x1, double y1, double z1,
                           double x2, double y2, double z2,
                           float& sx1_out, float& sy1_out,
                           float& sx2_out, float& sy2_out) noexcept;
bool project_world_to_screen(Script&, double wx, double wy, double wz,
                             double& sx_out, double& sy_out, double& depth_out,
                             bool& on_screen_out, std::string& reason);
void push_lua_handle(lua_State*, Script&, HandleRef::Kind, uint64_t id);
void setup_console(lua_State*);
// Internal diagnostic leaf exercised with fake targets. No Lua binding calls it
// while the client-to-server stat request contract is unmapped.
struct StatChange {
    std::uintptr_t clock = 0, apply = 0, container = 0;
    std::int64_t delta = 0;
    std::uint64_t result = 0;
};
bool invoke_stat_change(Script&, StatChange&);
int protected_lua_call(Script&, lua_CFunction, void*);
void close_lua(Script&);
void load_config(Script&, std::string_view bytes);
bool valid_ini_token(std::string_view text, bool allow_empty, std::size_t max_len, bool is_key, bool is_section) noexcept;
std::string update_ini_entry(std::string_view bytes, std::string_view target_section,
                             std::string_view target_key, std::string_view target_value);
bool guarded_read(std::uintptr_t, void*, std::size_t) noexcept;
void push_event(lua_State*, const Event&);
bool tracked_hud_set_element(Script&, std::string_view name, bool visible, std::string& error);
bool tracked_hud_add_class(Script&, std::string_view name, std::string_view class_name, std::string& error);
bool tracked_hud_remove_class(Script&, std::string_view name, std::string_view class_name, std::string& error);
bool tracked_hud_clear_overrides(Script&, std::string& error);
void cleanup_script_hud_overrides(Script&);
} // namespace bsx::lua
