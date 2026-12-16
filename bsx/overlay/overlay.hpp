// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include "model.hpp"
#include "locale.hpp"
#include "startup.hpp"
#include "frame_generation.hpp"
#include "discovery.hpp"
#include <bsx/hotkeys.h>
#include <Windows.h>
#include <array>
#include <atomic>
#include <cfloat>
#include <chrono>
#include <mutex>
#include <map>
#include <thread>
#include <utility>

namespace bsx::overlay {
// Internal widget table shared by both renderers. Raw text only;
// never pass plugin/log/script text as an ImGui format string.
struct WidgetsV1 {
    void (*text)(const char*);
    void (*separator)();
    bool (*header)(const char*);
    bool (*input)(char*, size_t);
    bool (*button)(const char*);
    bool (*checkbox)(const char*, bool*);
    bool (*slider)(const char*, float*, float, float);
    void (*push_id)(int);
    void (*pop_id)();
    void (*same_line)() = nullptr;
    void (*progress)(float, const char*) = nullptr;
    bool (*combo)(const char*, int*, const char*) = nullptr;
    bool (*input_text)(const char*, char*, size_t) = nullptr;
    bool (*collapsing_header)(const char*, bool) = nullptr;
    void (*section_end)() = nullptr;
    bool (*console_input)(char*, size_t, bool (*)(char*, size_t, int, void*), void*) = nullptr;
    bool (*poll_hotkey_capture)(char* out, size_t cap, bool* cancelled, bool* cleared) = nullptr;
    bool (*color_edit4)(const char*, float col[4]) = nullptr;
    bool (*begin_tab_bar)(const char*) = nullptr;
    void (*end_tab_bar)() = nullptr;
    bool (*begin_tab_item)(const char*) = nullptr;
    void (*end_tab_item)() = nullptr;
    bool (*begin_child)(const char* str_id, float w, float h, bool border) = nullptr;
    void (*end_child)() = nullptr;
    bool (*selectable)(const char* label, bool selected) = nullptr;
    void (*set_next_item_width)(float width) = nullptr;
    bool (*is_item_hovered)() = nullptr;
    bool (*begin_tooltip)() = nullptr;
    void (*end_tooltip)() = nullptr;
    bool (*tree_node)(const char* label, bool default_open) = nullptr;
    void (*tree_pop)() = nullptr;
    bool (*drag_float)(const char* label, float* v, float speed, float vmin, float vmax) = nullptr;
    bool (*multiline)(const char* label, char* buf, size_t cap, float height) = nullptr;
    bool (*begin_table)(const char* str_id, int columns) = nullptr;
    void (*end_table)() = nullptr;
    void (*table_next_row)() = nullptr;
    bool (*table_next_column)() = nullptr;
    void (*table_setup_column)(const char* label) = nullptr;
    void (*table_headers_row)() = nullptr;
    void (*colored_text)(const char* text, const float col[4]) = nullptr;
    void (*push_style_color)(int idx, const float col[4]) = nullptr;
    void (*pop_style_color)(int count) = nullptr;
    bool (*input_text_live)(const char*, char*, size_t) = nullptr;
    bool (*begin_combo)(const char*, const char*) = nullptr;
    void (*end_combo)() = nullptr;
};
struct Renderer;
struct UiCommand {
    enum Kind {
        text, separator, header, input, button, checkbox, slider, push_id, pop_id,
        same_line, progress, combo, input_text, section_header, section_end, hotkey,
        color_picker, begin_tab_bar, begin_tab_item, end_tab_item, end_tab_bar,
        tooltip, tree_node, tree_pop, drag_float, multiline,
        begin_table, table_row, table_cell, end_table, colored_text,
        begin_child, end_child,
        selectable, set_next_item_width, table_setup_column, table_headers_row,
        push_style_color, pop_style_color, begin_combo, end_combo, reset_header
    } kind;
    std::string label;
    int id = 0;
    uint64_t panel_id = 0, widget_id = 0;
    uint32_t ui_kind = 0;
    bool is_native = false;
    bool bval = false;
    float fval = 0.0f, fmin = 0.0f, fmax = 1.0f;
    int ival = 0;
    std::string text_val;
    std::string items_nul;
    std::string command;
    std::string expand_key;
    float color[4]{1.0f, 1.0f, 1.0f, 1.0f};
};
struct PendingUiAction {
    uint64_t panel_id = 0, widget_id = 0;
    uint32_t kind = 0;
    bool bool_value = false;
    float float_value = 0.0f;
    int32_t int_value = 0;
    std::string text_value;
    float color[4]{1.0f, 1.0f, 1.0f, 1.0f};
};
struct PendingSettingEdit {
    std::string folder, section, key, value;
};
struct PendingConflictAction {
    bool clear = false;
    std::string channel, script_id;
    bool has_priority = false;
    int priority = 0;
    bool has_muted = false;
    bool muted = false;
};
struct App {
    bsx_interface api{};
    Config config;
    std::recursive_mutex mutex;
    Model model;
    char input[4097]{};
    std::string pending;
    std::vector<std::string> pending_commands;
    std::vector<PendingUiAction> pending_ui;
    std::vector<std::string> pending_approvals;
    std::vector<std::pair<std::string, uint32_t>> pending_cap_approvals;
    std::string approval_notice;
    char mods_filter[64]{};
    std::string settings_folder, settings_notice;
    std::vector<SettingEditRow> settings_rows;
    std::map<std::string, std::array<char, 192>> settings_inputs;
    std::vector<PendingSettingEdit> pending_settings;
    bool pending_settings_reload = false;
    bool settings_refresh_requested = false;
    std::vector<PendingConflictAction> pending_conflicts;
    std::string conflict_notice;
    std::string console_notice;
    std::vector<std::string> console_history;
    int console_history_pos = -1;
    std::string console_history_draft;
    std::string console_clear_anchor;
    int log_filter = 0; // 0 = All, 1 = Warn/Error, 2 = Lua
    std::string log_clear_anchor;
    std::string selected_mod_owner;
    bool mods_stacked_view = false;
    int selected_status_subtab = 0; // 0 = Scripts, 1 = Plugins, 2 = Conflicts & Load Order, 3 = Overlay
    bool structured_ui = false;
    int active_tab = 0; // 0 = All, 1 = Mods, 2 = Status, 3 = Console, 4 = Log
    std::map<std::pair<uint64_t, uint64_t>, std::array<char, BSX_LUA_UI_MAX_TEXT>> widget_inputs;
    std::map<std::pair<uint64_t, uint64_t>, std::string> widget_inputs_synced;
    std::map<std::pair<uint64_t, uint64_t>, ListBoxCache> listbox_cache;
    std::map<std::pair<uint64_t, uint64_t>, std::array<char, BSX_LUA_UI_MAX_TEXT>> listbox_filters;
    std::map<std::pair<uint64_t, uint64_t>, int> listbox_cat_idx;
    std::map<std::pair<uint64_t, uint64_t>, OverflowTextCache> widget_overflow_cache;
    std::map<uint64_t, std::string> hud_panel_keys;
    LocaleState locale;
    std::atomic<bool> force_locale_refresh{false};
    std::atomic<bool> open{false}, keep_visible{false}, play_through{false};
    std::atomic<bool> off{false}, has_hud{false}, has_pinned_hud{false}, has_solo_hud{false}, solo_show_main{false};
    std::atomic<bool> has_toasts{false}, has_draws{false};
    bool is_interactive() const noexcept {
        return open.load(std::memory_order_relaxed) && !play_through.load(std::memory_order_relaxed);
    }
    std::atomic<bool> ui_hovered{false};
    // ImGui's unavailable sentinel lets Lua use the OS cursor until the first sample.
    std::atomic<float> mouse_x{-FLT_MAX}, mouse_y{-FLT_MAX};
    std::atomic<uint8_t> mouse_buttons{0};
    void publish_pointer(float x, float y, const bool* down, bool hovered) noexcept {
        const auto buttons = static_cast<uint8_t>((down[0] ? 1u : 0u) |
                                                   (down[1] ? 2u : 0u) |
                                                   (down[2] ? 4u : 0u));
        ui_hovered.store(hovered, std::memory_order_relaxed);
        mouse_x.store(x, std::memory_order_relaxed);
        mouse_y.store(y, std::memory_order_relaxed);
        mouse_buttons.store(buttons, std::memory_order_relaxed);
    }
    std::atomic<bool> clear_input{false}, force_refresh{false};
    uint64_t toggle_registration = 0;
    Startup startup;
    std::atomic<DWORD> frame_thread{0};
    std::atomic<uint64_t> game_frames{0};
    std::atomic<uint64_t> key_events{0}, key_resets{0}, toggle_matches{0}, toggle_ignored{0};
    FrameGeneration framegen;
    CreationBoundary creation;
    std::chrono::steady_clock::time_point refreshed{}, toasts_refreshed{};
    std::atomic<Renderer*> renderer{nullptr};
    bool reshade = false;
    std::vector<UiCommand> ui_commands;
    std::map<std::string, bool> expanded;
    std::map<std::string, std::pair<float, float>> hud_positions;
    bool hud_positions_dirty = false;
    std::chrono::steady_clock::time_point hud_positions_saved{};
    std::string hud_ini_path;
    std::string overlay_ini_path;
    bool capturing_hotkey = false, capture_is_overlay_toggle = false, capture_is_native = false;
    uint64_t capture_panel_id = 0, capture_widget_id = 0;
    std::string pending_toggle_key_name, toggle_key_notice;
    std::atomic<bool> pending_keep_visible_save{false}, pending_pinned_alpha_save{false};
    bool console_enter = false, console_run = false;
    NativeUiStore native_ui;
    void init_native_ui();
    void log(const char*);
    void disable(const char*);
    void frame();
};
extern App* app;
std::string filter_log_text(std::string_view log_text, int filter, std::string_view clear_anchor, size_t lang_idx = 0);
std::string filter_console_text(std::string_view console_text, std::string_view clear_anchor, size_t lang_idx = 0);
void push_console_history(App&, std::string_view cmd);
bool step_console_history(App&, int direction, char* buf, size_t cap);
void contents(App&, const WidgetsV1&);
void draw_hud_panels(App&, const WidgetsV1&,
                     bool (*begin_window)(const char* title, float alpha, float x, float y, float w, float h, bool interactive, float* out_x, float* out_y),
                     void (*end_window)());
void draw_toasts(App&,
                 bool (*begin_toast)(const char* id, float alpha, float right_x, float y, float* out_h),
                 void (*text_line)(uint32_t level, const char* text),
                 void (*end_toast)(),
                 float viewport_w);
struct ForegroundDrawApi {
    void (*line)(float x1, float y1, float x2, float y2, uint32_t color, float thickness) = nullptr;
    void (*rect)(float x1, float y1, float x2, float y2, uint32_t color, bool filled, float thickness) = nullptr;
    void (*circle)(float cx, float cy, float radius, uint32_t color, bool filled, float thickness) = nullptr;
    void (*text)(float x, float y, uint32_t color, const char* text) = nullptr;
    void (*text_scaled)(float x, float y, uint32_t color, float scale, const char* text) = nullptr;
    void (*triangle)(float x1, float y1, float x2, float y2, float x3, float y3,
                     uint32_t color, bool filled, float thickness) = nullptr;
    void (*image)(uint64_t texture_id, float x1, float y1, float x2, float y2, uint32_t tint) = nullptr;
    void (*text_styled)(float x, float y, uint32_t color, float scale, uint8_t font_id, uint8_t text_style, const char* text) = nullptr;
};
void draw_script_primitives(const App&, const ForegroundDrawApi&);
void record_ui(App&); // game thread builds the ReShade widget command snapshot
void replay_ui(App&, const WidgetsV1&); // ReShade only renders and records input
bool start_renderer(App&, HMODULE);
void discover_renderer(App&); // worker only; drains copied creation metadata
void start_frame_generation(App&);
void renderer_frame(App&);
bool start_reshade(App&, HMODULE);
bool start_async(App&);
void frame_callback(uint32_t, const void*, void*);
void toggle_callback(uint32_t, const void*, void*);
void key_reset_callback(uint32_t, const void*, void*);
struct NativeFaultInfo {
    DWORD code = 0;
    uintptr_t address = 0;
    uintptr_t rva = 0;
    char module[64]{};
};
// Guard only our work, never the next hook/game callback. Compiled /EHa so
// C++ ownership/locks unwind if a native exception reaches this boundary.
bool guarded(void (*fn)(void*), void*) noexcept;
bool guarded(void (*fn)(void*), void*, NativeFaultInfo*) noexcept;
}
