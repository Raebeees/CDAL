// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "overlay.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <type_traits>

namespace bsx::overlay {
namespace {
std::string safe_label(std::string_view src) {
    std::string out;
    out.reserve(src.size());
    for (size_t i = 0; i < src.size(); ++i) {
        if (src[i] == '#' && i + 1 < src.size() && src[i + 1] == '#') {
            out += "# #";
            ++i;
            continue;
        }
        out.push_back(static_cast<unsigned char>(src[i]) < 32 ? ' ' : src[i]);
    }
    return out;
}
std::string safe_multiline(std::string_view src) {
    std::string out;
    out.reserve(src.size());
    for (size_t i = 0; i < src.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(src[i]);
        if (c == '\n') { out.push_back('\n'); continue; }
        if (c == '\r') continue;
        out.push_back(c < 32 ? ' ' : src[i]);
    }
    return out;
}
size_t items_nul_size(const char* p, size_t max_bytes = BSX_LUA_UI_MAX_ITEMS) noexcept {
    if (!p || !p[0]) return 0;
    for (size_t i = 0; i + 1 < max_bytes; ++i) {
        if (p[i] == 0 && p[i + 1] == 0) return i + 2;
    }
    return 0;
}
std::string safe_items_nul(const char* p, size_t max_bytes = BSX_LUA_UI_MAX_ITEMS) {
    std::string out;
    if (!p || !p[0]) return out;
    size_t pos = 0;
    while (pos < max_bytes && p[pos] != 0) {
        const char* next = static_cast<const char*>(std::memchr(p + pos, 0, max_bytes - pos));
        if (!next) break;
        const size_t len = static_cast<size_t>(next - (p + pos));
        out += safe_label({p + pos, len});
        out.push_back('\0');
        pos += len + 1;
    }
    if (!out.empty()) out.push_back('\0');
    return out;
}
template<typename WidgetT>
std::string resolve_overflow_text(App& a, uint64_t panel_id, const WidgetT& w, bool is_native, bool multiline) {
    if constexpr (std::is_same_v<std::decay_t<WidgetT>, bsx_lua_ui_widget_v5>) {
        if (!is_native && w.list_count > 0) {
            const auto key = std::make_pair(panel_id, w.widget_id);
            auto it = a.widget_overflow_cache.find(key);
            if (it == a.widget_overflow_cache.end() || it->second.version != w.list_version) {
                OverflowTextCache next;
                if (copy_widget_overflow_raw(a.api, panel_id, w.widget_id, next.version, next.raw_nul)) {
                    it = a.widget_overflow_cache.insert_or_assign(key, std::move(next)).first;
                }
            }
            if (it != a.widget_overflow_cache.end() && !it->second.raw_nul.empty()) {
                const auto& raw = it->second.raw_nul;
                const size_t end = raw.find('\0');
                const std::string_view full(raw.data(), end == std::string::npos ? raw.size() : end);
                if (!full.empty()) {
                    return multiline ? safe_multiline(full) : safe_label(full);
                }
            }
        }
    }
    return multiline ? safe_multiline(w.label) : safe_label(w.label);
}
template<typename WidgetT>
std::string resolve_overflow_items_nul(App& a, uint64_t panel_id, const WidgetT& w, bool is_native) {
    if constexpr (std::is_same_v<std::decay_t<WidgetT>, bsx_lua_ui_widget_v5>) {
        if (!is_native && w.list_count > 0) {
            const auto key = std::make_pair(panel_id, w.widget_id);
            auto it = a.widget_overflow_cache.find(key);
            if (it == a.widget_overflow_cache.end() || it->second.version != w.list_version) {
                OverflowTextCache next;
                if (copy_widget_overflow_raw(a.api, panel_id, w.widget_id, next.version, next.raw_nul)) {
                    it = a.widget_overflow_cache.insert_or_assign(key, std::move(next)).first;
                }
            }
            if (it != a.widget_overflow_cache.end() && !it->second.raw_nul.empty()) {
                auto items = safe_items_nul(it->second.raw_nul.data(), it->second.raw_nul.size());
                if (!items.empty()) return items;
            }
        }
    }
    return safe_items_nul(w.items_nul);
}
std::string truncate_label_utf8(std::string_view src, size_t max_chars) {
    if (max_chars < 4) return {};
    size_t count = 0;
    size_t cut_bytes = 0;
    size_t i = 0;
    while (i < src.size()) {
        const unsigned char b = static_cast<unsigned char>(src[i]);
        const size_t adv = (b < 0x80u) ? 1u : ((b & 0xE0u) == 0xC0u ? 2u : ((b & 0xF0u) == 0xE0u ? 3u : 4u));
        const size_t next = (std::min)(src.size(), i + adv);
        if (count == max_chars - 3) cut_bytes = i;
        ++count;
        i = next;
        if (count > max_chars) {
            return std::string(src.substr(0, cut_bytes)) + "...";
        }
    }
    return std::string(src);
}
bool contains_ci(std::string_view hay, std::string_view needle) noexcept {
    if (needle.empty() || hay.size() < needle.size()) return false;
    for (size_t i = 0; i + needle.size() <= hay.size(); ++i) {
        bool match = true;
        for (size_t j = 0; j < needle.size(); ++j) {
            if (std::tolower(static_cast<unsigned char>(hay[i + j])) !=
                std::tolower(static_cast<unsigned char>(needle[j]))) {
                match = false;
                break;
            }
        }
        if (match) return true;
    }
    return false;
}
void set_clear_anchor(App& a) {
    constexpr size_t anchor_bytes = 512;
    if (a.model.log.size() <= anchor_bytes) a.log_clear_anchor = a.model.log;
    else a.log_clear_anchor = a.model.log.substr(a.model.log.size() - anchor_bytes);
}
std::array<char, BSX_LUA_UI_MAX_TEXT>& sync_input_buffer(
    App& a, uint64_t panel_id, uint64_t widget_id, const char* server_text, bool is_native = false) {
    const uint64_t keyed_panel = is_native ? (panel_id | (1ULL << 63)) : panel_id;
    const auto key = std::make_pair(keyed_panel, widget_id);
    auto& buf = a.widget_inputs[key];
    const std::string srv(server_text ? server_text : "");
    auto it = a.widget_inputs_synced.find(key);
    if (it == a.widget_inputs_synced.end() || it->second != srv) {
        const auto n = (std::min)(srv.size(), buf.size() - 1);
        std::memset(buf.data(), 0, buf.size());
        if (n) std::memcpy(buf.data(), srv.data(), n);
        a.widget_inputs_synced[key] = srv;
    }
    return buf;
}
void handle_overlay_command(App& a, std::string_view cmd) {
    if (cmd == "@tab:0") { a.active_tab = 0; return; }
    if (cmd == "@tab:1") { a.active_tab = 1; return; }
    if (cmd == "@tab:2") { a.active_tab = 2; return; }
    if (cmd == "@tab:3") { a.active_tab = 3; return; }
    if (cmd == "@tab:4") { a.active_tab = 4; return; }
    if (cmd == "@open_lang") { a.active_tab = 2; a.selected_status_subtab = 3; return; }
    if (cmd.rfind("@lang:", 0) == 0) {
        const std::string_view code = cmd.substr(6);
        if (code == "auto" || is_valid_locale_code(code)) {
            a.locale.pending_override_code = std::string(code);
        }
        return;
    }
    if (cmd == "@pin_play") {
        a.keep_visible.store(true, std::memory_order_relaxed);
        a.play_through.store(true, std::memory_order_relaxed);
        a.clear_input = true;
        a.capturing_hotkey = false;
        a.capture_is_overlay_toggle = false;
        a.pending_keep_visible_save.store(true, std::memory_order_relaxed);
        return;
    }
    if (cmd == "@play_now") {
        if (a.open.load(std::memory_order_relaxed)) {
            a.keep_visible.store(true, std::memory_order_relaxed);
            a.play_through.store(true, std::memory_order_relaxed);
            a.clear_input = true;
            a.capturing_hotkey = false;
            a.capture_is_overlay_toggle = false;
            a.pending_keep_visible_save.store(true, std::memory_order_relaxed);
        }
        return;
    }
    if (cmd == "@pin_toggle") {
        const bool next = !a.keep_visible.load(std::memory_order_relaxed);
        a.keep_visible.store(next, std::memory_order_relaxed);
        if (!next) a.play_through.store(false, std::memory_order_relaxed);
        a.pending_keep_visible_save.store(true, std::memory_order_relaxed);
        return;
    }
    if (cmd == "@solo_hide_menu") {
        a.solo_show_main.store(false, std::memory_order_relaxed);
        return;
    }
    if (cmd.rfind("@pinned_alpha:", 0) == 0) {
        int val = a.config.pinned_alpha;
        const auto s = cmd.substr(14);
        if (!s.empty()) {
            const int parsed = std::atoi(std::string(s).c_str());
            if (parsed >= 20 && parsed <= 100) val = parsed;
        }
        a.config.pinned_alpha = std::clamp(val, 20, 100);
        a.pending_pinned_alpha_save.store(true, std::memory_order_relaxed);
        return;
    }
    if (cmd == "@filter:0") { a.log_filter = 0; return; }
    if (cmd == "@filter:1") { a.log_filter = 1; return; }
    if (cmd == "@filter:2") { a.log_filter = 2; return; }
    if (cmd == "@log_clear") { set_clear_anchor(a); return; }
    if (cmd == "@console_clear") { a.console_clear_anchor = a.model.output; return; }
    if (cmd == "@mods_view") { a.mods_stacked_view = !a.mods_stacked_view; return; }
    if (cmd.rfind("@select_mod:", 0) == 0) {
        a.selected_mod_owner = std::string(cmd.substr(12));
        return;
    }
    if (cmd.rfind("@status_tab:", 0) == 0) {
        const auto s = cmd.substr(12);
        if (s == "0") a.selected_status_subtab = 0;
        else if (s == "1") a.selected_status_subtab = 1;
        else if (s == "2") a.selected_status_subtab = 2;
        else if (s == "3") a.selected_status_subtab = 3;
        return;
    }
    if (cmd.rfind("@settings:", 0) == 0) {
        const std::string next_folder(cmd.substr(10));
        if (a.settings_folder == next_folder) {
            a.settings_folder.clear();
            a.settings_rows.clear();
            a.settings_inputs.clear();
            a.settings_notice.clear();
            return;
        }
        a.settings_folder = next_folder;
        a.settings_notice.clear();
        a.settings_refresh_requested = true;
        return;
    }
    if (cmd == "@settings_close") {
        a.settings_folder.clear();
        a.settings_rows.clear();
        a.settings_inputs.clear();
        a.settings_notice.clear();
        return;
    }
    if (cmd == "@settings_save") {
        if (!a.settings_folder.empty() && a.pending_settings.empty()) {
            for (const auto& row : a.settings_rows) {
                const auto it = a.settings_inputs.find(row.section + "\n" + row.key);
                if (it != a.settings_inputs.end() && row.value != it->second.data()) {
                    a.pending_settings.push_back({a.settings_folder, row.section, row.key, it->second.data()});
                }
            }
            if (!a.pending_settings.empty()) {
                a.pending_settings_reload = true;
            } else if (a.pending_commands.size() < 32) {
                a.pending_commands.push_back(":reload " + a.settings_folder);
                a.settings_refresh_requested = true;
            }
        }
        return;
    }
    if (cmd == "@rebind_toggle") {
        if (a.capturing_hotkey && a.capture_is_overlay_toggle) {
            a.capturing_hotkey = false;
            a.capture_is_overlay_toggle = false;
        } else {
            a.capturing_hotkey = true;
            a.capture_is_overlay_toggle = true;
            a.capture_is_native = false;
            a.capture_panel_id = 0;
            a.capture_widget_id = 0;
            a.toggle_key_notice.clear();
        }
        return;
    }
    if (cmd.rfind("@approve:", 0) == 0) {
        const std::string folder(cmd.substr(9));
        if (!folder.empty() && a.pending_approvals.size() < 16) {
            a.pending_approvals.push_back(folder);
        }
        return;
    }
    if (cmd.rfind("@approve_caps:", 0) == 0) {
        const std::string_view rest = cmd.substr(14);
        const auto sep = rest.rfind(':');
        if (sep != rest.npos && sep > 0 && a.pending_cap_approvals.size() < 16) {
            const std::string folder(rest.substr(0, sep));
            uint32_t mask = 0;
            for (char ch : rest.substr(sep + 1)) {
                if (ch >= '0' && ch <= '9') mask = mask * 10u + static_cast<uint32_t>(ch - '0');
            }
            a.pending_cap_approvals.emplace_back(folder, mask);
        }
        return;
    }
    if (cmd == "@hooks_clear") {
        if (a.pending_conflicts.size() < 16) {
            PendingConflictAction act;
            act.clear = true;
            a.pending_conflicts.push_back(std::move(act));
        }
        return;
    }
    if (cmd.rfind("@hook_prio:", 0) == 0 || cmd.rfind("@hook_mute:", 0) == 0) {
        const bool is_prio = cmd.rfind("@hook_prio:", 0) == 0;
        const std::string_view rest = cmd.substr(11);
        const auto p1 = rest.find('|');
        const auto p2 = p1 == rest.npos ? rest.npos : rest.find('|', p1 + 1);
        if (p1 != rest.npos && p2 != rest.npos && a.pending_conflicts.size() < 16) {
            PendingConflictAction act;
            act.channel = std::string(rest.substr(0, p1));
            act.script_id = std::string(rest.substr(p1 + 1, p2 - (p1 + 1)));
            const std::string val_s(rest.substr(p2 + 1));
            try {
                if (is_prio) {
                    act.has_priority = true;
                    act.priority = std::stoi(val_s);
                } else {
                    act.has_muted = true;
                    act.muted = (val_s == "1" || val_s == "true");
                }
                a.pending_conflicts.push_back(std::move(act));
            } catch (...) {}
        }
        return;
    }
    if (cmd.rfind("@lb_cat:", 0) == 0 || cmd.rfind("@lb_sel:", 0) == 0) {
        const bool is_sel = cmd.rfind("@lb_sel:", 0) == 0;
        const std::string_view rest = cmd.substr(8);
        const auto p1 = rest.find(':');
        const auto p2 = p1 == rest.npos ? rest.npos : rest.find(':', p1 + 1);
        if (p1 != rest.npos && p2 != rest.npos) {
            try {
                const uint64_t pid = std::stoull(std::string(rest.substr(0, p1)));
                const uint64_t wid = std::stoull(std::string(rest.substr(p1 + 1, p2 - (p1 + 1))));
                const int idx = std::stoi(std::string(rest.substr(p2 + 1)));
                if (is_sel) {
                    if (idx >= 0) {
                        for (auto& sp : a.model.script_panels) {
                            if (sp.panel_id != pid) continue;
                            const uint32_t wc = (std::min)(sp.widget_count, uint32_t(BSX_LUA_UI_V5_MAX_WIDGETS));
                            for (uint32_t j = 0; j < wc; ++j) {
                                if (sp.widgets[j].widget_id == wid && sp.widgets[j].kind == BSX_LUA_UI_LISTBOX) {
                                    sp.widgets[j].int_value = idx;
                                    break;
                                }
                            }
                        }
                        if (a.pending_ui.size() < 64) {
                            a.pending_ui.push_back({pid, wid, BSX_LUA_UI_LISTBOX, false, 0.0f, idx});
                        }
                    }
                } else if (idx >= 0) {
                    a.listbox_cat_idx[std::make_pair(pid, wid)] = idx;
                }
            } catch (...) {}
        }
        return;
    }
    if (!cmd.empty() && a.pending_commands.size() < 32) {
        a.pending_commands.emplace_back(cmd);
        if (cmd.rfind(":pause ", 0) == 0) {
            const auto folder = cmd.substr(7);
            for (auto& sr : a.model.script_rows) {
                if (sr.folder == folder && sr.is_on) sr.is_paused = true;
            }
        } else if (cmd.rfind(":resume ", 0) == 0) {
            const auto folder = cmd.substr(8);
            for (auto& sr : a.model.script_rows) {
                if (sr.folder == folder && sr.is_on) sr.is_paused = false;
            }
        } else if (cmd == ":pause-all") {
            for (auto& sr : a.model.script_rows) {
                if (sr.is_on) sr.is_paused = true;
            }
        } else if (cmd == ":resume-all") {
            for (auto& sr : a.model.script_rows) {
                if (sr.is_on) sr.is_paused = false;
            }
        }
    }
}
thread_local App* recording = nullptr;
thread_local uint64_t rec_panel_id = 0, rec_widget_id = 0;
thread_local bool rec_is_native = false, rec_is_hotkey = false, rec_bval = false;
thread_local std::string rec_expand_key, rec_button_cmd, rec_setting_key, rec_items_nul;

enum class RetainedKind {
    Unknown = 0,
    Text,
    Separator,
    SameLine,
    Progress,
    Button,
    Checkbox,
    Slider,
    Combo,
    InputText,
    Section,
    EndSection,
    Hotkey,
    ColorPicker,
    TabBar,
    TabItem,
    EndTabItem,
    EndTabBar,
    Tooltip,
    TreeNode,
    EndTreeNode,
    DragFloat,
    Multiline,
    BeginTable,
    TableRow,
    TableCell,
    EndTable,
    ColoredText,
    BeginChild,
    EndChild,
    ListBox,
    SetWidth,
    PushStyleColor,
    PopStyleColor
};

RetainedKind to_retained_kind(uint32_t raw_kind, bool is_native) noexcept {
    if (is_native) {
        switch (raw_kind) {
        case BSX_OVERLAY_UI_TEXT: return RetainedKind::Text;
        case BSX_OVERLAY_UI_SEPARATOR: return RetainedKind::Separator;
        case BSX_OVERLAY_UI_SAME_LINE: return RetainedKind::SameLine;
        case BSX_OVERLAY_UI_PROGRESS: return RetainedKind::Progress;
        case BSX_OVERLAY_UI_BUTTON: return RetainedKind::Button;
        case BSX_OVERLAY_UI_CHECKBOX: return RetainedKind::Checkbox;
        case BSX_OVERLAY_UI_SLIDER: return RetainedKind::Slider;
        case BSX_OVERLAY_UI_COMBO: return RetainedKind::Combo;
        case BSX_OVERLAY_UI_INPUT_TEXT: return RetainedKind::InputText;
        case BSX_OVERLAY_UI_SECTION: return RetainedKind::Section;
        case BSX_OVERLAY_UI_END_SECTION: return RetainedKind::EndSection;
        default: return RetainedKind::Unknown;
        }
    }
    switch (raw_kind) {
    case BSX_LUA_UI_TEXT: return RetainedKind::Text;
    case BSX_LUA_UI_SEPARATOR: return RetainedKind::Separator;
    case BSX_LUA_UI_SAME_LINE: return RetainedKind::SameLine;
    case BSX_LUA_UI_PROGRESS: return RetainedKind::Progress;
    case BSX_LUA_UI_BUTTON: return RetainedKind::Button;
    case BSX_LUA_UI_CHECKBOX: return RetainedKind::Checkbox;
    case BSX_LUA_UI_SLIDER: return RetainedKind::Slider;
    case BSX_LUA_UI_COMBO: return RetainedKind::Combo;
    case BSX_LUA_UI_INPUT_TEXT: return RetainedKind::InputText;
    case BSX_LUA_UI_SECTION: return RetainedKind::Section;
    case BSX_LUA_UI_END_SECTION: return RetainedKind::EndSection;
    case BSX_LUA_UI_HOTKEY: return RetainedKind::Hotkey;
    case BSX_LUA_UI_COLOR_PICKER: return RetainedKind::ColorPicker;
    case BSX_LUA_UI_TAB_BAR: return RetainedKind::TabBar;
    case BSX_LUA_UI_TAB_ITEM: return RetainedKind::TabItem;
    case BSX_LUA_UI_END_TAB_ITEM: return RetainedKind::EndTabItem;
    case BSX_LUA_UI_END_TAB_BAR: return RetainedKind::EndTabBar;
    case BSX_LUA_UI_TOOLTIP: return RetainedKind::Tooltip;
    case BSX_LUA_UI_TREE_NODE: return RetainedKind::TreeNode;
    case BSX_LUA_UI_END_TREE_NODE: return RetainedKind::EndTreeNode;
    case BSX_LUA_UI_DRAG_FLOAT: return RetainedKind::DragFloat;
    case BSX_LUA_UI_MULTILINE: return RetainedKind::Multiline;
    case BSX_LUA_UI_BEGIN_TABLE: return RetainedKind::BeginTable;
    case BSX_LUA_UI_TABLE_ROW: return RetainedKind::TableRow;
    case BSX_LUA_UI_TABLE_CELL: return RetainedKind::TableCell;
    case BSX_LUA_UI_END_TABLE: return RetainedKind::EndTable;
    case BSX_LUA_UI_COLORED_TEXT: return RetainedKind::ColoredText;
    case BSX_LUA_UI_BEGIN_CHILD: return RetainedKind::BeginChild;
    case BSX_LUA_UI_END_CHILD: return RetainedKind::EndChild;
    case BSX_LUA_UI_LISTBOX: return RetainedKind::ListBox;
    case BSX_LUA_UI_SET_WIDTH: return RetainedKind::SetWidth;
    case BSX_LUA_UI_PUSH_STYLE_COLOR: return RetainedKind::PushStyleColor;
    case BSX_LUA_UI_POP_STYLE_COLOR: return RetainedKind::PopStyleColor;
    default: return RetainedKind::Unknown;
    }
}

uint32_t from_retained_kind(RetainedKind kind, bool is_native) noexcept {
    if (is_native) {
        switch (kind) {
        case RetainedKind::Button: return BSX_OVERLAY_UI_BUTTON;
        case RetainedKind::Checkbox: return BSX_OVERLAY_UI_CHECKBOX;
        case RetainedKind::Slider: return BSX_OVERLAY_UI_SLIDER;
        case RetainedKind::Combo: return BSX_OVERLAY_UI_COMBO;
        case RetainedKind::InputText: return BSX_OVERLAY_UI_INPUT_TEXT;
        default: return 0;
        }
    }
    switch (kind) {
    case RetainedKind::Button: return BSX_LUA_UI_BUTTON;
    case RetainedKind::Checkbox: return BSX_LUA_UI_CHECKBOX;
    case RetainedKind::Slider: return BSX_LUA_UI_SLIDER;
    case RetainedKind::Combo: return BSX_LUA_UI_COMBO;
    case RetainedKind::InputText: return BSX_LUA_UI_INPUT_TEXT;
    case RetainedKind::Hotkey: return BSX_LUA_UI_HOTKEY;
    case RetainedKind::ColorPicker: return BSX_LUA_UI_COLOR_PICKER;
    case RetainedKind::DragFloat: return BSX_LUA_UI_DRAG_FLOAT;
    case RetainedKind::Multiline: return BSX_LUA_UI_MULTILINE;
    case RetainedKind::ListBox: return BSX_LUA_UI_LISTBOX;
    default: return 0;
    }
}

void queue_retained_action(App& a, bool is_native, uint64_t panel_id, uint64_t widget_id,
                           RetainedKind kind, bool bool_value, float float_value,
                           int32_t int_value = 0, const char* text_utf8 = nullptr,
                           const float* color_rgba4 = nullptr) {
    const uint32_t raw = from_retained_kind(kind, is_native);
    if (!raw) return;
    if (is_native) {
        a.native_ui.enqueue_action({panel_id, widget_id, raw, bool_value, float_value, int_value,
                                    text_utf8 ? text_utf8 : ""});
        return;
    }
    if (a.pending_ui.size() < 64) {
        PendingUiAction act{panel_id, widget_id, raw, bool_value, float_value, int_value,
                            text_utf8 ? text_utf8 : ""};
        if (color_rgba4) {
            for (int ci = 0; ci < 4; ++ci) act.color[ci] = color_rgba4[ci];
        }
        a.pending_ui.push_back(std::move(act));
    }
}

void start_widget_hotkey_capture(App& a, bool is_native, uint64_t panel_id, uint64_t widget_id) {
    if (a.capturing_hotkey && !a.capture_is_overlay_toggle &&
        a.capture_is_native == is_native && a.capture_panel_id == panel_id &&
        a.capture_widget_id == widget_id) {
        a.capturing_hotkey = false;
        return;
    }
    a.capturing_hotkey = true;
    a.capture_is_overlay_toggle = false;
    a.capture_is_native = is_native;
    a.capture_panel_id = panel_id;
    a.capture_widget_id = widget_id;
}

bool canonical_overlay_toggle_name(std::string_view key, std::string& canonical_out) {
    std::string lower;
    lower.reserve(key.size());
    for (unsigned char c : key) lower.push_back(c >= 'A' && c <= 'Z' ? char(c + 32) : char(c));
    if (lower == "insert") { canonical_out = "Insert"; return true; }
    if (lower.size() >= 2 && lower.size() <= 3 && lower[0] == 'f') {
        unsigned n = 0;
        for (size_t i = 1; i < lower.size(); ++i) {
            if (lower[i] < '0' || lower[i] > '9') return false;
            n = n * 10 + unsigned(lower[i] - '0');
        }
        if (n >= 1 && n <= 12) {
            canonical_out = "F" + std::to_string(n);
            return true;
        }
    }
    return false;
}

void poll_active_hotkey_capture(App& a, const WidgetsV1& ui) {
    if (!a.capturing_hotkey || !ui.poll_hotkey_capture) return;
    char buf[64]{};
    bool cancelled = false, cleared = false;
    const bool captured = ui.poll_hotkey_capture(buf, sizeof buf, &cancelled, &cleared);
    if (cancelled) {
        a.capturing_hotkey = false;
        a.capture_is_overlay_toggle = false;
        a.capture_panel_id = 0;
        a.capture_widget_id = 0;
        return;
    }
    if (cleared) {
        if (!a.capture_is_overlay_toggle && a.capture_panel_id && !a.capture_is_native) {
            for (auto& panel : a.model.script_panels) {
                if (panel.panel_id != a.capture_panel_id) continue;
                const uint32_t wc = (std::min)(panel.widget_count, uint32_t(BSX_LUA_UI_V5_MAX_WIDGETS));
                for (uint32_t j = 0; j < wc; ++j) {
                    if (panel.widgets[j].widget_id == a.capture_widget_id &&
                        panel.widgets[j].kind == BSX_LUA_UI_HOTKEY) {
                        panel.widgets[j].text_value[0] = 0;
                        break;
                    }
                }
            }
            queue_retained_action(a, false, a.capture_panel_id, a.capture_widget_id,
                                  RetainedKind::Hotkey, false, 0.0f, 0, "");
        }
        a.capturing_hotkey = false;
        a.capture_is_overlay_toggle = false;
        a.capture_panel_id = 0;
        a.capture_widget_id = 0;
        return;
    }
    if (!captured || !buf[0]) return;
    if (a.capture_is_overlay_toggle) {
        std::string canonical;
        if (canonical_overlay_toggle_name(buf, canonical)) {
            a.pending_toggle_key_name = std::move(canonical);
        } else {
            a.toggle_key_notice = tr(a.locale.display_index, StrId::OverlayToggleInvalid);
        }
        a.capturing_hotkey = false;
        a.capture_is_overlay_toggle = false;
        a.capture_panel_id = 0;
        a.capture_widget_id = 0;
        return;
    }
    if (a.capture_panel_id && !a.capture_is_native) {
        for (auto& panel : a.model.script_panels) {
            if (panel.panel_id != a.capture_panel_id) continue;
            const uint32_t wc = (std::min)(panel.widget_count, uint32_t(BSX_LUA_UI_V5_MAX_WIDGETS));
            for (uint32_t j = 0; j < wc; ++j) {
                if (panel.widgets[j].widget_id == a.capture_widget_id &&
                    panel.widgets[j].kind == BSX_LUA_UI_HOTKEY) {
                    std::memset(panel.widgets[j].text_value, 0, sizeof(panel.widgets[j].text_value));
                    const size_t n = (std::min)(std::strlen(buf), sizeof(panel.widgets[j].text_value) - 1);
                    if (n) std::memcpy(panel.widgets[j].text_value, buf, n);
                    break;
                }
            }
        }
        queue_retained_action(a, false, a.capture_panel_id, a.capture_widget_id,
                              RetainedKind::Hotkey, false, 0.0f, 0, buf);
    }
    a.capturing_hotkey = false;
    a.capture_panel_id = 0;
    a.capture_widget_id = 0;
}

inline void show_live_tooltip(const WidgetsV1& ui, std::string_view tip) {
    if (tip.empty()) return;
    if (ui.is_item_hovered && ui.begin_tooltip && ui.end_tooltip && ui.is_item_hovered()) {
        if (ui.begin_tooltip()) {
            ui.text(std::string(tip).c_str());
            ui.end_tooltip();
        }
    }
}

struct UiScope {
    enum Kind { Section, TabBar, TabItem, Tree, Table, Child } kind = Section;
    bool begun = false;
    bool need_pop = false;
    int cols = 1;
    bool row_started = false;
    int pushed_colors = 0;
};

template<typename WidgetT>
void draw_retained_widgets(App& a, const WidgetsV1& ui, uint64_t panel_id,
                           WidgetT* widgets, uint32_t widget_count,
                           uint32_t max_widgets, bool is_native, bool read_only = false) {
    const uint64_t saved_rec_panel = rec_panel_id;
    if (read_only) rec_panel_id = 0;
    std::vector<UiScope> scopes;
    int pushed_colors = 0;
    const auto all_visible = [&]() noexcept {
        for (const auto& sc : scopes) {
            if (!sc.begun) return false;
        }
        return true;
    };
    const auto pop_one = [&](const UiScope& sc) {
        if (sc.pushed_colors > 0 && ui.pop_style_color) ui.pop_style_color(sc.pushed_colors);
        switch (sc.kind) {
        case UiScope::Section:
            if (ui.section_end) ui.section_end();
            break;
        case UiScope::TabItem:
            if (sc.need_pop && ui.end_tab_item) ui.end_tab_item();
            break;
        case UiScope::TabBar:
            if (sc.need_pop && ui.end_tab_bar) ui.end_tab_bar();
            break;
        case UiScope::Tree:
            if (sc.need_pop && ui.tree_pop) ui.tree_pop();
            break;
        case UiScope::Table:
            if (sc.need_pop && ui.end_table) ui.end_table();
            break;
        case UiScope::Child:
            if (sc.need_pop && ui.end_child) ui.end_child();
            break;
        }
    };
    const auto close_trailing_items = [&]() {
        for (size_t k = scopes.size(); k > 0; --k) {
            if (scopes[k - 1].kind == UiScope::TabBar) return;
            if (scopes[k - 1].kind == UiScope::TabItem) {
                while (scopes.size() >= k) {
                    pop_one(scopes.back());
                    scopes.pop_back();
                }
                return;
            }
        }
    };
    const auto unwind_kind = [&](UiScope::Kind target_kind) {
        for (size_t k = scopes.size(); k > 0; --k) {
            if (scopes[k - 1].kind == target_kind) {
                while (scopes.size() >= k) {
                    pop_one(scopes.back());
                    scopes.pop_back();
                }
                return;
            }
        }
    };
    const auto current_table = [&]() -> UiScope* {
        for (auto it = scopes.rbegin(); it != scopes.rend(); ++it) {
            if (it->kind == UiScope::Table) return &(*it);
        }
        return nullptr;
    };
    const uint32_t n = (std::min)(widget_count, max_widgets);
    for (uint32_t i = 0; i < n; ++i) {
        auto& w = widgets[i];
        const auto k = to_retained_kind(w.kind, is_native);
        if (k == RetainedKind::Unknown) continue;
        rec_widget_id = w.widget_id;
        // Container widgets manage ImGui's ID/window/table stacks directly.
        if (k == RetainedKind::TabBar) {
            const bool parent_ok = all_visible();
            const std::string tid = safe_label(w.label) + "##tabbar_" +
                std::to_string(panel_id) + "_" + std::to_string(w.widget_id);
            const bool begun = (parent_ok && ui.begin_tab_bar) ? ui.begin_tab_bar(tid.c_str()) : false;
            scopes.push_back({UiScope::TabBar, parent_ok && begun, begun});
            continue;
        }
        if (k == RetainedKind::TabItem) {
            close_trailing_items();
            const bool in_open_bar = !scopes.empty() && scopes.back().kind == UiScope::TabBar && all_visible();
            const std::string tid = safe_label(w.label) + "##tab_" +
                std::to_string(panel_id) + "_" + std::to_string(w.widget_id);
            const bool begun = (in_open_bar && ui.begin_tab_item)
                ? ui.begin_tab_item(tid.c_str()) : false;
            scopes.push_back({UiScope::TabItem, in_open_bar && begun, begun});
            continue;
        }
        if (k == RetainedKind::EndTabItem) {
            close_trailing_items();
            continue;
        }
        if (k == RetainedKind::EndTabBar) {
            close_trailing_items();
            unwind_kind(UiScope::TabBar);
            continue;
        }
        if (k == RetainedKind::TreeNode) {
            const bool parent_ok = all_visible();
            const std::string tid = safe_label(w.label) + "##tree_" +
                std::to_string(panel_id) + "_" + std::to_string(w.widget_id);
            bool open = false, need_pop = false;
            if (parent_ok) {
                if (ui.tree_node) {
                    open = ui.tree_node(tid.c_str(), w.bool_value != 0);
                    need_pop = open;
                } else {
                    open = ui.collapsing_header ? ui.collapsing_header(safe_label(w.label).c_str(), w.bool_value != 0)
                                                : ui.header(safe_label(w.label).c_str());
                }
            }
            scopes.push_back({UiScope::Tree, parent_ok && open, need_pop});
            continue;
        }
        if (k == RetainedKind::EndTreeNode) {
            unwind_kind(UiScope::Tree);
            continue;
        }
        if (k == RetainedKind::BeginTable) {
            const bool parent_ok = all_visible();
            const int cols = (std::max)(1, (std::min)(8, static_cast<int>(w.int_value)));
            const std::string tid = safe_label(w.label) + "##tbl_" +
                std::to_string(panel_id) + "_" + std::to_string(w.widget_id);
            const bool begun = (parent_ok && ui.begin_table) ? ui.begin_table(tid.c_str(), cols) : false;
            if (begun && ui.table_setup_column && ui.table_headers_row) {
                const auto hdrs = resolve_overflow_items_nul(a, panel_id, w, is_native);
                if (!hdrs.empty()) {
                    size_t pos = 0;
                    int emitted = 0;
                    while (pos < hdrs.size() && hdrs[pos] != 0 && emitted < cols) {
                        const size_t end = hdrs.find('\0', pos);
                        if (end == std::string::npos) break;
                        ui.table_setup_column(hdrs.substr(pos, end - pos).c_str());
                        pos = end + 1;
                        ++emitted;
                    }
                    while (emitted < cols) { ui.table_setup_column(""); ++emitted; }
                    ui.table_headers_row();
                }
            }
            scopes.push_back({UiScope::Table, parent_ok && begun, begun, cols, false});
            continue;
        }
        if (k == RetainedKind::TableRow) {
            if (auto* tbl = current_table(); tbl && tbl->begun && all_visible() && ui.table_next_row) {
                ui.table_next_row();
                tbl->row_started = true;
            }
            continue;
        }
        if (k == RetainedKind::TableCell) {
            if (auto* tbl = current_table(); tbl && tbl->begun && all_visible() && ui.table_next_column) {
                if (!tbl->row_started && ui.table_next_row) {
                    ui.table_next_row();
                    tbl->row_started = true;
                }
                if (ui.table_next_column() && w.label[0]) {
                    ui.text(safe_label(w.label).c_str());
                }
            }
            continue;
        }
        if (k == RetainedKind::EndTable) {
            unwind_kind(UiScope::Table);
            continue;
        }
        if (k == RetainedKind::BeginChild) {
            const bool parent_ok = all_visible();
            const std::string cid = safe_label(w.label) + "##child_" +
                std::to_string(panel_id) + "_" + std::to_string(w.widget_id);
            bool need_pop = false, visible = parent_ok;
            if (parent_ok && ui.begin_child) {
                visible = ui.begin_child(cid.c_str(), 0.0f, w.float_value, w.bool_value != 0);
                need_pop = true;
            }
            scopes.push_back({UiScope::Child, visible, need_pop});
            continue;
        }
        if (k == RetainedKind::EndChild) {
            unwind_kind(UiScope::Child);
            continue;
        }
        if (k == RetainedKind::SetWidth) {
            if (all_visible() && ui.set_next_item_width) ui.set_next_item_width(w.float_value);
            continue;
        }
        if (k == RetainedKind::PushStyleColor) {
            if (all_visible() && ui.push_style_color && ui.pop_style_color) {
                if constexpr (std::is_same_v<std::decay_t<WidgetT>, bsx_lua_ui_widget_v3> ||
                              std::is_same_v<std::decay_t<WidgetT>, bsx_lua_ui_widget_v5>) {
                    ui.push_style_color(w.int_value, w.color);
                    auto& slot = scopes.empty() ? pushed_colors : scopes.back().pushed_colors;
                    ++slot;
                }
            }
            continue;
        }
        if (k == RetainedKind::PopStyleColor) {
            if (all_visible()) {
                auto& slot = scopes.empty() ? pushed_colors : scopes.back().pushed_colors;
                const int cnt = (std::min)(slot, (std::max)(1, w.int_value));
                if (cnt > 0 && ui.pop_style_color) {
                    ui.pop_style_color(cnt);
                    slot -= cnt;
                }
            }
            continue;
        }
        ui.push_id(static_cast<int>(w.widget_id & 0x7FFFFFFFull));
        switch (k) {
        case RetainedKind::Section: {
            if (!scopes.empty() && scopes.back().kind == UiScope::Section) {
                pop_one(scopes.back());
                scopes.pop_back();
            }
            const bool parent_ok = all_visible();
            const std::string sid = safe_label(w.label) + (is_native ? "##nsec_" : "##sec_") +
                std::to_string(panel_id) + "_" + std::to_string(w.widget_id);
            const bool open = parent_ok
                ? (ui.collapsing_header ? ui.collapsing_header(sid.c_str(), w.bool_value != 0)
                                        : ui.header(sid.c_str()))
                : false;
            scopes.push_back({UiScope::Section, parent_ok && open, false});
            break;
        }
        case RetainedKind::EndSection:
            unwind_kind(UiScope::Section);
            break;
        case RetainedKind::Text: {
            if (!all_visible()) break;
            bool used_overflow = false;
            if constexpr (std::is_same_v<std::decay_t<WidgetT>, bsx_lua_ui_widget_v5>) {
                if (!is_native && w.list_count > 0) {
                    const auto full = resolve_overflow_text(a, panel_id, w, is_native, true);
                    ui.text(full.c_str());
                    used_overflow = true;
                }
            }
            if (!used_overflow) ui.text(w.label);
            break;
        }
        case RetainedKind::ColoredText: {
            if (!all_visible()) break;
            const auto txt = resolve_overflow_text(a, panel_id, w, is_native, false);
            if constexpr (std::is_same_v<std::decay_t<WidgetT>, bsx_lua_ui_widget_v3> ||
                          std::is_same_v<std::decay_t<WidgetT>, bsx_lua_ui_widget_v5>) {
                if (ui.colored_text) ui.colored_text(txt.c_str(), w.color);
                else ui.text(txt.c_str());
            } else {
                ui.text(txt.c_str());
            }
            break;
        }
        case RetainedKind::Tooltip: {
            if (!all_visible()) break;
            const auto tip = resolve_overflow_text(a, panel_id, w, is_native, true);
            if (recording) {
                recording->ui_commands.push_back({UiCommand::tooltip, tip, 0, panel_id, w.widget_id,
                                                  BSX_LUA_UI_TOOLTIP, is_native});
            } else if (ui.is_item_hovered && ui.begin_tooltip && ui.end_tooltip && ui.is_item_hovered()) {
                if (ui.begin_tooltip()) {
                    ui.text(tip.c_str());
                    ui.end_tooltip();
                }
            }
            break;
        }
        case RetainedKind::Separator:
            if (!all_visible()) break;
            ui.separator();
            break;
        case RetainedKind::SameLine:
            if (!all_visible()) break;
            if (ui.same_line) ui.same_line();
            break;
        case RetainedKind::Progress: {
            if (!all_visible()) break;
            const auto ov = safe_label(w.text_value);
            if (ui.progress) ui.progress(w.float_value, ov.c_str());
            else ui.text(ov.empty() ? tr(a.locale.display_index, StrId::WidgetProgress) : ov.c_str());
            break;
        }
        case RetainedKind::Button:
            if (!all_visible()) break;
            if (ui.button(safe_label(w.label).c_str()) && !read_only) {
                queue_retained_action(a, is_native, panel_id, w.widget_id, RetainedKind::Button, false, 0.0f);
            }
            break;
        case RetainedKind::Checkbox: {
            if (!all_visible()) break;
            bool v = w.bool_value != 0;
            if (ui.checkbox(safe_label(w.label).c_str(), &v) && !read_only) {
                w.bool_value = v ? 1 : 0;
                queue_retained_action(a, is_native, panel_id, w.widget_id, RetainedKind::Checkbox, v, 0.0f);
            }
            break;
        }
        case RetainedKind::Slider: {
            if (!all_visible()) break;
            float v = w.float_value;
            if (ui.slider(safe_label(w.label).c_str(), &v, w.min_value, w.max_value) && !read_only) {
                w.float_value = v;
                queue_retained_action(a, is_native, panel_id, w.widget_id, RetainedKind::Slider, false, v);
            }
            break;
        }
        case RetainedKind::DragFloat: {
            if (!all_visible()) break;
            float v = w.float_value;
            float speed = 0.1f;
            if constexpr (std::is_same_v<std::decay_t<WidgetT>, bsx_lua_ui_widget_v3> ||
                          std::is_same_v<std::decay_t<WidgetT>, bsx_lua_ui_widget_v5>) {
                if (w.color[0] > 0.0f) speed = w.color[0];
            }
            const bool chg = ui.drag_float
                ? ui.drag_float(safe_label(w.label).c_str(), &v, speed, w.min_value, w.max_value)
                : ui.slider(safe_label(w.label).c_str(), &v, w.min_value, w.max_value);
            if (chg && !read_only) {
                w.float_value = v;
                queue_retained_action(a, is_native, panel_id, w.widget_id, RetainedKind::DragFloat, false, v);
            }
            break;
        }
        case RetainedKind::Combo: {
            if (!all_visible()) break;
            const auto items = resolve_overflow_items_nul(a, panel_id, w, is_native);
            if (!items.empty() && ui.combo) {
                int v = w.int_value;
                rec_items_nul = items;
                const bool changed = ui.combo(safe_label(w.label).c_str(), &v, items.data());
                rec_items_nul.clear();
                if (changed && !read_only) {
                    w.int_value = v;
                    queue_retained_action(a, is_native, panel_id, w.widget_id, RetainedKind::Combo, false, 0.0f, v);
                }
            }
            break;
        }
        case RetainedKind::InputText: {
            if (!all_visible()) break;
            auto& buf = sync_input_buffer(a, panel_id, w.widget_id, w.text_value, is_native);
            if (read_only) {
                auto ro_buf = buf;
                if (ui.input_text) (void)ui.input_text(safe_label(w.label).c_str(), ro_buf.data(), ro_buf.size());
                break;
            }
            const bool live = (w.bool_value != 0) && (ui.input_text_live != nullptr);
            const std::string before(buf.data());
            const bool changed = live
                ? ui.input_text_live(safe_label(w.label).c_str(), buf.data(), buf.size())
                : (ui.input_text && ui.input_text(safe_label(w.label).c_str(), buf.data(), buf.size()));
            if (changed && (!live || before != buf.data())) {
                std::memset(w.text_value, 0, sizeof(w.text_value));
                const auto copy_len = (std::min)(std::strlen(buf.data()), sizeof(w.text_value) - 1);
                if (copy_len) std::memcpy(w.text_value, buf.data(), copy_len);
                const uint64_t keyed_panel = is_native ? (panel_id | (1ULL << 63)) : panel_id;
                a.widget_inputs_synced[std::make_pair(keyed_panel, w.widget_id)] = w.text_value;
                queue_retained_action(a, is_native, panel_id, w.widget_id, RetainedKind::InputText,
                                      false, 0.0f, 0, w.text_value);
            }
            break;
        }
        case RetainedKind::ListBox: {
            if (!all_visible()) break;
            const auto lb_key = std::make_pair(panel_id, w.widget_id);
            const auto cache_it = a.listbox_cache.find(lb_key);
            static const ListBoxCache empty_cache{};
            const auto& cache = (cache_it != a.listbox_cache.end()) ? cache_it->second : empty_cache;
            auto& flt_buf = a.listbox_filters[lb_key];
            int& cat_idx = a.listbox_cat_idx[lb_key];
            if (cat_idx < 0 || cat_idx > static_cast<int>(cache.categories.size())) cat_idx = 0;

            const size_t lang = a.locale.display_index;
            const std::string base_lbl = safe_label(w.label);
            const bool searchable = (w.bool_value != 0);
            if (searchable) {
                const std::string flt_lbl = std::string(tr(lang, StrId::WidgetSearch)) + "##lbf_" + std::to_string(w.widget_id);
                rec_setting_key = "__lb_flt:" + std::to_string(panel_id) + ":" + std::to_string(w.widget_id);
                if (ui.input_text_live) (void)ui.input_text_live(flt_lbl.c_str(), flt_buf.data(), flt_buf.size());
                else if (ui.input_text) (void)ui.input_text(flt_lbl.c_str(), flt_buf.data(), flt_buf.size());
                rec_setting_key.clear();
            }

            if (cache.categories.size() > 1) {
                const std::string all_cats = tr(lang, StrId::WidgetAllCategories);
                const std::string preview_str = cat_idx == 0 ? all_cats
                    : safe_label(cache.categories[static_cast<size_t>(cat_idx - 1)]);
                const std::string cat_lbl = std::string(tr(lang, StrId::WidgetCategory)) + "##lbc_" + std::to_string(w.widget_id);
                if (ui.begin_combo && ui.selectable && ui.end_combo) {
                    if (ui.begin_combo(cat_lbl.c_str(), preview_str.c_str())) {
                        auto emit_cat = [&](int idx_val, const std::string& name) {
                            ui.push_id(idx_val);
                            const std::string cmd = "@lb_cat:" + std::to_string(panel_id) + ":" +
                                std::to_string(w.widget_id) + ":" + std::to_string(idx_val);
                            rec_button_cmd = cmd;
                            const bool clicked = ui.selectable(name.c_str(), cat_idx == idx_val);
                            rec_button_cmd.clear();
                            if (clicked) cat_idx = idx_val;
                            ui.pop_id();
                        };
                        emit_cat(0, all_cats);
                        for (size_t ci = 0; ci < cache.categories.size(); ++ci) {
                            emit_cat(static_cast<int>(ci + 1), safe_label(cache.categories[ci]));
                        }
                        ui.end_combo();
                    }
                } else {
                    const int next_cat = (cat_idx + 1) % static_cast<int>(cache.categories.size() + 1);
                    const std::string cmd = "@lb_cat:" + std::to_string(panel_id) + ":" +
                        std::to_string(w.widget_id) + ":" + std::to_string(next_cat);
                    const std::string btn = tr_fmt(lang, StrId::WidgetCategoryBtn, {{"cat", preview_str}}) +
                        "##lbc_" + std::to_string(w.widget_id);
                    rec_button_cmd = cmd;
                    const bool clicked = ui.button(btn.c_str());
                    rec_button_cmd.clear();
                    if (clicked) cat_idx = next_cat;
                }
            }

            const std::string_view q(searchable ? flt_buf.data() : "");
            const std::string wanted_cat = (cat_idx > 0 && static_cast<size_t>(cat_idx - 1) < cache.categories.size())
                ? cache.categories[static_cast<size_t>(cat_idx - 1)] : std::string{};
            std::vector<int32_t> matches;
            matches.reserve(cache.items.size());
            for (size_t idx = 0; idx < cache.items.size(); ++idx) {
                const auto& it = cache.items[idx];
                if (!wanted_cat.empty() && it.category != wanted_cat) continue;
                if (!q.empty() && !contains_ci(it.label, q) && !contains_ci(it.category, q)) continue;
                matches.push_back(static_cast<int32_t>(idx));
            }
            const std::string count_lbl = base_lbl + " (" + std::to_string(matches.size()) + "/" +
                std::to_string(cache.items.size()) + ")";
            ui.text(count_lbl.c_str());

            const float child_h = (w.float_value >= 80.0f && w.float_value <= 800.0f) ? w.float_value : 220.0f;
            const bool have_child = (ui.begin_child != nullptr && ui.end_child != nullptr);
            const std::string child_id = "##lb_s_" + std::to_string(panel_id) + "_" + std::to_string(w.widget_id);
            const bool visible = !have_child || ui.begin_child(child_id.c_str(), 0.0f, child_h, true);
            if (visible) {
                if (matches.empty()) {
                    ui.text(tr(lang, StrId::WidgetNoMatchingItems));
                } else {
                    const size_t cap = recording ? size_t(256) : (have_child ? matches.size() : size_t(32));
                    const size_t show_n = (std::min)(matches.size(), cap);
                    for (size_t mi = 0; mi < show_n; ++mi) {
                        const int32_t raw_idx = matches[mi];
                        const auto& it = cache.items[static_cast<size_t>(raw_idx)];
                        ui.push_id(raw_idx);
                        const std::string row_txt = (wanted_cat.empty() && !it.category.empty())
                            ? ("[" + safe_label(it.category) + "] " + safe_label(it.label))
                            : safe_label(it.label);
                        const std::string sel_cmd = read_only ? std::string{} : ("@lb_sel:" + std::to_string(panel_id) + ":" +
                            std::to_string(w.widget_id) + ":" + std::to_string(raw_idx));
                        rec_button_cmd = sel_cmd;
                        const bool clicked = ui.selectable ? ui.selectable(row_txt.c_str(), w.int_value == raw_idx)
                                                           : ui.button(row_txt.c_str());
                        rec_button_cmd.clear();
                        if (!recording && row_txt.size() > 54) show_live_tooltip(ui, row_txt);
                        if (clicked && !read_only) {
                            w.int_value = raw_idx;
                            queue_retained_action(a, is_native, panel_id, w.widget_id, RetainedKind::ListBox,
                                                  false, 0.0f, raw_idx);
                        }
                        ui.pop_id();
                    }
                    if (matches.size() > show_n) {
                        const std::string rem = std::to_string(matches.size() - show_n);
                        const std::string more = tr_fmt(lang, StrId::WidgetMoreItems, {{"count", rem}});
                        ui.text(more.c_str());
                    }
                }
            }
            if (have_child) ui.end_child();
            break;
        }
        case RetainedKind::Multiline: {
            if (!all_visible()) break;
            auto& buf = sync_input_buffer(a, panel_id, w.widget_id, w.text_value, is_native);
            const float h = w.float_value >= 24.0f ? w.float_value : 96.0f;
            if (read_only) {
                auto ro_buf = buf;
                if (ui.multiline) (void)ui.multiline(safe_label(w.label).c_str(), ro_buf.data(), ro_buf.size(), h);
                else if (ui.input_text) (void)ui.input_text(safe_label(w.label).c_str(), ro_buf.data(), ro_buf.size());
                break;
            }
            const bool chg = ui.multiline
                ? ui.multiline(safe_label(w.label).c_str(), buf.data(), buf.size(), h)
                : (ui.input_text && ui.input_text(safe_label(w.label).c_str(), buf.data(), buf.size()));
            if (chg) {
                std::memset(w.text_value, 0, sizeof(w.text_value));
                const auto copy_len = (std::min)(std::strlen(buf.data()), sizeof(w.text_value) - 1);
                if (copy_len) std::memcpy(w.text_value, buf.data(), copy_len);
                const uint64_t keyed_panel = is_native ? (panel_id | (1ULL << 63)) : panel_id;
                a.widget_inputs_synced[std::make_pair(keyed_panel, w.widget_id)] = w.text_value;
                queue_retained_action(a, is_native, panel_id, w.widget_id, RetainedKind::Multiline,
                                      false, 0.0f, 0, w.text_value);
            }
            break;
        }
        case RetainedKind::Hotkey: {
            if (!all_visible()) break;
            const bool active = !read_only && a.capturing_hotkey && !a.capture_is_overlay_toggle &&
                a.capture_is_native == is_native && a.capture_panel_id == panel_id &&
                a.capture_widget_id == w.widget_id;
            const std::string cur = safe_label(w.text_value);
            const size_t lang = a.locale.display_index;
            const std::string lbl = safe_label(w.label) + ": [" +
                (active ? std::string(tr(lang, StrId::WidgetHotkeyPress))
                        : (cur.empty() ? std::string(tr(lang, StrId::WidgetHotkeyNone)) : cur)) + "]";
            rec_is_hotkey = !read_only;
            const bool clicked = ui.button(lbl.c_str());
            rec_is_hotkey = false;
            if (clicked && !recording && !read_only) start_widget_hotkey_capture(a, is_native, panel_id, w.widget_id);
            break;
        }
        case RetainedKind::ColorPicker: {
            if (!all_visible()) break;
            if constexpr (std::is_same_v<std::decay_t<WidgetT>, bsx_lua_ui_widget_v3> ||
                          std::is_same_v<std::decay_t<WidgetT>, bsx_lua_ui_widget_v5>) {
                float col[4]{w.color[0], w.color[1], w.color[2], w.color[3]};
                if (ui.color_edit4 && ui.color_edit4(safe_label(w.label).c_str(), col) && !read_only) {
                    for (int ci = 0; ci < 4; ++ci) w.color[ci] = col[ci];
                    queue_retained_action(a, is_native, panel_id, w.widget_id,
                                          RetainedKind::ColorPicker, false, 0.0f, 0, nullptr, col);
                }
            }
            break;
        }
        case RetainedKind::Unknown:
        default:
            break;
        }
        ui.pop_id();
    }
    while (!scopes.empty()) {
        pop_one(scopes.back());
        scopes.pop_back();
    }
    if (pushed_colors > 0 && ui.pop_style_color) {
        ui.pop_style_color(pushed_colors);
    }
    rec_panel_id = saved_rec_panel;
}

int push_panel_theme(const WidgetsV1& ui, const bsx_lua_ui_panel_v5& p) {
    if (!p.theme_mask || !ui.push_style_color || !ui.pop_style_color) return 0;
    int pushed = 0;
    auto shade = [](const float (&src)[4], float delta, float (&dst)[4]) noexcept {
        for (int i = 0; i < 3; ++i) {
            const float v = src[i] + delta;
            dst[i] = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
        }
        dst[3] = src[3];
    };
    if (p.theme_mask & BSX_LUA_UI_THEME_ACCENT) {
        float btn[4]{}, hov[4]{}, act[4]{};
        // Keep idle buttons dark-tinted so panels don't turn into bright neon walls;
        // hover/active and header selection highlights still carry the full accent.
        for (int i = 0; i < 3; ++i) {
            btn[i] = 0.13f + 0.30f * p.theme_accent[i];
        }
        btn[3] = 0.92f;
        shade(p.theme_accent, 0.08f, hov);
        shade(p.theme_accent, 0.14f, act);
        ui.push_style_color(BSX_LUA_UI_COLOR_BUTTON, btn); ++pushed;
        ui.push_style_color(BSX_LUA_UI_COLOR_BUTTON_HOVERED, hov); ++pushed;
        ui.push_style_color(BSX_LUA_UI_COLOR_BUTTON_ACTIVE, act); ++pushed;
        ui.push_style_color(BSX_LUA_UI_COLOR_HEADER_HOVERED, hov); ++pushed;
        ui.push_style_color(BSX_LUA_UI_COLOR_HEADER_ACTIVE, act); ++pushed;
        if (!(p.theme_mask & BSX_LUA_UI_THEME_HEADER)) {
            ui.push_style_color(BSX_LUA_UI_COLOR_HEADER, p.theme_accent); ++pushed;
        }
    }
    if (p.theme_mask & BSX_LUA_UI_THEME_HEADER) {
        ui.push_style_color(BSX_LUA_UI_COLOR_HEADER, p.theme_header); ++pushed;
    }
    if (p.theme_mask & BSX_LUA_UI_THEME_CHILD_BG) {
        ui.push_style_color(BSX_LUA_UI_COLOR_CHILD_BG, p.theme_child_bg); ++pushed;
    }
    if (p.theme_mask & BSX_LUA_UI_THEME_FRAME_BG) {
        ui.push_style_color(BSX_LUA_UI_COLOR_FRAME_BG, p.theme_frame_bg); ++pushed;
    }
    if (p.theme_mask & BSX_LUA_UI_THEME_TEXT) {
        ui.push_style_color(BSX_LUA_UI_COLOR_TEXT, p.theme_text); ++pushed;
    }
    if (p.theme_mask & BSX_LUA_UI_THEME_BORDER) {
        ui.push_style_color(BSX_LUA_UI_COLOR_BORDER, p.theme_border); ++pushed;
    }
    return pushed;
}

int push_paused_style(const WidgetsV1& ui) {
    if (!ui.push_style_color || !ui.pop_style_color) return 0;
    static constexpr float c_txt[4] = {0.58f, 0.58f, 0.62f, 0.85f};
    static constexpr float c_btn[4] = {0.20f, 0.20f, 0.23f, 0.60f};
    static constexpr float c_frm[4] = {0.14f, 0.14f, 0.17f, 0.55f};
    ui.push_style_color(BSX_LUA_UI_COLOR_TEXT, c_txt);
    ui.push_style_color(BSX_LUA_UI_COLOR_BUTTON, c_btn);
    ui.push_style_color(BSX_LUA_UI_COLOR_BUTTON_HOVERED, c_btn);
    ui.push_style_color(BSX_LUA_UI_COLOR_BUTTON_ACTIVE, c_btn);
    ui.push_style_color(BSX_LUA_UI_COLOR_FRAME_BG, c_frm);
    return 5;
}

void draw_themed_lua_widgets(App& a, const WidgetsV1& ui, bsx_lua_ui_panel_v5& panel, bool read_only = false) {
    const int tp = push_panel_theme(ui, panel);
    const int pp = read_only ? push_paused_style(ui) : 0;
    draw_retained_widgets(a, ui, panel.panel_id, panel.widgets, panel.widget_count,
                          uint32_t(BSX_LUA_UI_V5_MAX_WIDGETS), false, read_only);
    if (pp > 0 && ui.pop_style_color) ui.pop_style_color(pp);
    if (tp > 0 && ui.pop_style_color) ui.pop_style_color(tp);
}

template<typename WidgetT>
void draw_retained_panel(App& a, const WidgetsV1& ui, uint64_t panel_id, const char* title,
                         const char* owner, WidgetT* widgets, uint32_t widget_count,
                         uint32_t max_widgets, bool is_native,
                         const bsx_lua_ui_panel_v5* theme_panel = nullptr,
                         bool read_only = false) {
    const int pid_int = is_native
        ? static_cast<int>(0x20000000u + (panel_id & 0x0FFFFFFFull))
        : static_cast<int>(panel_id & 0x7FFFFFFFull);
    const std::string header = safe_label(title) + " [" + safe_label(owner) + "]##hdr_panel";
    rec_panel_id = panel_id;
    rec_widget_id = 0;
    rec_is_native = is_native;
    rec_expand_key = std::string(is_native ? "np:" : "p:") + std::to_string(panel_id);
    ui.push_id(pid_int);
    const bool expanded = ui.header(header.c_str());
    rec_expand_key.clear();
    if (expanded) {
        if (read_only) {
            static constexpr float c_warn_ro[4] = {0.98f, 0.78f, 0.34f, 1.0f};
            const char* paused_msg = tr(a.locale.display_index, StrId::ModsPausedNotice);
            if (ui.colored_text) ui.colored_text(paused_msg, c_warn_ro);
            else ui.text(paused_msg);
        }
        const int tp = theme_panel ? push_panel_theme(ui, *theme_panel) : 0;
        const int pp = read_only ? push_paused_style(ui) : 0;
        draw_retained_widgets(a, ui, panel_id, widgets, widget_count, max_widgets, is_native, read_only);
        if (pp > 0 && ui.pop_style_color) ui.pop_style_color(pp);
        if (tp > 0 && ui.pop_style_color) ui.pop_style_color(tp);
    }
    rec_widget_id = 0;
    rec_panel_id = 0;
    rec_is_native = false;
    ui.pop_id();
}
bool console_history_callback(char* buf, size_t cap, int dir, void* user) {
    return user && step_console_history(*static_cast<App*>(user), dir, buf, cap);
}
}
void push_console_history(App& a, std::string_view cmd) {
    if (cmd.empty()) return;
    if (a.console_history.empty() || a.console_history.back() != cmd) {
        a.console_history.emplace_back(cmd);
        if (a.console_history.size() > 32) a.console_history.erase(a.console_history.begin());
    }
    a.console_history_pos = -1;
    a.console_history_draft.clear();
}
bool step_console_history(App& a, int direction, char* buf, size_t cap) {
    if (!buf || !cap || a.console_history.empty()) return false;
    std::string next;
    if (direction < 0) {
        if (a.console_history_pos < 0) {
            a.console_history_draft.assign(buf);
            a.console_history_pos = static_cast<int>(a.console_history.size()) - 1;
        } else if (a.console_history_pos > 0) {
            --a.console_history_pos;
        }
        next = a.console_history[static_cast<size_t>(a.console_history_pos)];
    } else if (direction > 0) {
        if (a.console_history_pos < 0) return false;
        if (a.console_history_pos + 1 < static_cast<int>(a.console_history.size())) {
            ++a.console_history_pos;
            next = a.console_history[static_cast<size_t>(a.console_history_pos)];
        } else {
            a.console_history_pos = -1;
            next = std::move(a.console_history_draft);
            a.console_history_draft.clear();
        }
    } else {
        return false;
    }
    const size_t n = (std::min)(next.size(), cap - 1);
    if (n) std::memcpy(buf, next.data(), n);
    buf[n] = 0;
    return true;
}
std::string filter_console_text(std::string_view console_text, std::string_view clear_anchor, size_t lang_idx) {
    if (clear_anchor.empty()) return std::string(console_text);
    if (console_text.size() >= clear_anchor.size() &&
        console_text.compare(0, clear_anchor.size(), clear_anchor) == 0) {
        console_text.remove_prefix(clear_anchor.size());
        return console_text.empty() ? std::string(tr(lang_idx, StrId::ConsoleCleared)) : std::string(console_text);
    }
    // Fallback if BSX.Lua rotated the oldest bytes past its 32 KB limit.
    const auto tail = clear_anchor.size() > 256 ? clear_anchor.substr(clear_anchor.size() - 256) : clear_anchor;
    const size_t pos = console_text.rfind(tail);
    if (pos != std::string_view::npos) {
        console_text.remove_prefix(pos + tail.size());
        return console_text.empty() ? std::string(tr(lang_idx, StrId::ConsoleCleared)) : std::string(console_text);
    }
    return std::string(console_text);
}
std::string filter_log_text(std::string_view log_text, int filter, std::string_view clear_anchor, size_t lang_idx) {
    if (!clear_anchor.empty()) {
        const size_t pos = log_text.rfind(clear_anchor);
        if (pos != std::string_view::npos) {
            log_text.remove_prefix(pos + clear_anchor.size());
            while (!log_text.empty() && (log_text.front() == '\r' || log_text.front() == '\n'))
                log_text.remove_prefix(1);
            if (log_text.empty()) return std::string(tr(lang_idx, StrId::LogCleared));
        }
    }
    if (filter == 0) return std::string(log_text);
    std::string out;
    size_t pos = 0;
    while (pos < log_text.size()) {
        size_t end = log_text.find('\n', pos);
        const bool has_nl = end != std::string_view::npos;
        if (!has_nl) end = log_text.size();
        const auto line = log_text.substr(pos, end - pos);
        pos = end + (has_nl ? 1 : 0);
        const bool keep = filter == 1
            ? (contains_ci(line, "warn") || contains_ci(line, "error") ||
               contains_ci(line, "off:") || contains_ci(line, "failed"))
            : (line.find("BSX.Lua") != std::string_view::npos ||
               line.find("[Lua") != std::string_view::npos ||
               line.find("[<console>]") != std::string_view::npos);
        if (keep) {
            out.append(line);
            if (has_nl) out.push_back('\n');
        }
    }
    return out.empty() ? std::string(tr(lang_idx, StrId::LogNoMatches)) : out;
}
void contents(App& a, const WidgetsV1& ui) {
    poll_active_hotkey_capture(a, ui);
    auto cmd_button = [&](const char* label, const char* cmd) -> bool {
        rec_button_cmd = cmd ? cmd : "";
        const bool pressed = ui.button(label);
        rec_button_cmd.clear();
        if (pressed && cmd && cmd[0]) handle_overlay_command(a, cmd);
        return pressed;
    };
    const bool structured = (ui.begin_child != nullptr && ui.end_child != nullptr && ui.selectable != nullptr);
    const float c_muted[4]{0.60f, 0.64f, 0.72f, 1.0f};
    const float c_ok[4]{0.36f, 0.86f, 0.54f, 1.0f};
    const float c_warn[4]{0.96f, 0.73f, 0.28f, 1.0f};
    const float c_err[4]{0.95f, 0.38f, 0.42f, 1.0f};
    const float c_native[4]{0.46f, 0.75f, 0.98f, 1.0f};
    const float c_accent[4]{0.90f, 0.30f, 0.35f, 1.0f};
    const float c_tab_active[4]{0.56f, 0.16f, 0.21f, 1.0f};
    auto colored = [&](const char* txt, const float col[4]) {
        if (ui.colored_text) ui.colored_text(txt, col);
        else ui.text(txt);
    };
    auto hover_tip = [&](std::string_view tip) {
        if (tip.empty()) return;
        if (recording) {
            recording->ui_commands.push_back({UiCommand::tooltip, std::string(tip)});
        } else {
            show_live_tooltip(ui, tip);
        }
    };
    auto push_btn_accent = [&](bool active) -> bool {
        if (active && ui.push_style_color && ui.pop_style_color) {
            ui.push_style_color(1, c_tab_active);
            return true;
        }
        return false;
    };
    auto pop_btn_accent = [&](bool pushed) {
        if (pushed && ui.pop_style_color) ui.pop_style_color(1);
    };
    const size_t lang = a.locale.display_index;
    auto with_id = [](const char* visible, const char* id) -> std::string {
        return std::string(visible) + "##" + id;
    };
    auto named_header = [&](const char* visible, const char* key) -> bool {
        const std::string lbl = with_id(visible, key);
        rec_expand_key = key;
        const bool open = ui.header(lbl.c_str());
        rec_expand_key.clear();
        return open;
    };
    auto nav_button = [&](const char* label, const char* id, const char* cmd, bool active) {
        if (structured) {
            const bool p = push_btn_accent(active);
            const std::string full = with_id(label, id);
            (void)cmd_button(full.c_str(), cmd);
            pop_btn_accent(p);
        } else {
            const std::string br = (active ? ("[" + std::string(label) + "]") : std::string(label)) + "##" + id;
            (void)cmd_button(br.c_str(), cmd);
        }
    };

    if (structured) colored(a.model.versions.c_str(), c_muted);
    else ui.text(a.model.versions.c_str());
    if (!a.reshade && a.framegen.enabled() == FgState::on) {
        if (ui.same_line) {
            ui.same_line();
            colored("|", c_muted);
            ui.same_line();
        }
        colored(tr(lang, StrId::BannerFgWarning), c_warn);
    }

    ui.push_id(200000);
    if (structured) {
        nav_button(tr(lang, StrId::NavMods), "nav_mods", "@tab:1", a.active_tab == 1);
        if (ui.same_line) ui.same_line();
        nav_button(tr(lang, StrId::NavStatus), "nav_status", "@tab:2", a.active_tab == 2);
        if (ui.same_line) ui.same_line();
        nav_button(tr(lang, StrId::NavConsole), "nav_console", "@tab:3", a.active_tab == 3);
        if (ui.same_line) ui.same_line();
        nav_button(tr(lang, StrId::NavLog), "nav_log", "@tab:4", a.active_tab == 4);
        if (ui.same_line) ui.same_line();
        nav_button(tr(lang, StrId::NavAll), "nav_all", "@tab:0", a.active_tab == 0);
    } else {
        nav_button(tr(lang, StrId::NavMods), "nav_mods", "@tab:1", a.active_tab == 1);
        if (ui.same_line) ui.same_line();
        nav_button(tr(lang, StrId::NavStatus), "nav_status", "@tab:2", a.active_tab == 2);
        if (ui.same_line) ui.same_line();
        nav_button(tr(lang, StrId::NavConsole), "nav_console", "@tab:3", a.active_tab == 3);
        if (ui.same_line) ui.same_line();
        nav_button(tr(lang, StrId::NavLog), "nav_log", "@tab:4", a.active_tab == 4);
        if (ui.same_line) ui.same_line();
        nav_button(tr(lang, StrId::NavAllView), "nav_all", "@tab:0", a.active_tab == 0);
    }
    {
        const std::string tk = toggle_key_name(a.config.toggle_key);
        const bool is_pinned = a.keep_visible.load(std::memory_order_relaxed);
        const bool is_playing = a.play_through.load(std::memory_order_relaxed);
        if (is_playing) {
            if (ui.same_line) ui.same_line();
            const std::string badge = tr_fmt(lang, StrId::TopPlayingBadge, {{"key", tk}});
            colored(badge.c_str(), c_ok);
        } else if (is_pinned) {
            if (ui.same_line) ui.same_line();
            const std::string play_lbl = tr_fmt(lang, StrId::TopPlayBtn, {{"key", tk}}) + "##top_play";
            (void)cmd_button(play_lbl.c_str(), "@play_now");
            hover_tip(tr(lang, StrId::TopPlayTip));
            if (ui.same_line) ui.same_line();
            nav_button(tr(lang, StrId::TopPinned), "top_pinned", "@pin_toggle", true);
            hover_tip(tr(lang, StrId::TopPinnedTip));
        } else {
            if (ui.same_line) ui.same_line();
            const std::string pin_play = with_id(tr(lang, StrId::TopPinPlay), "top_pin_play");
            (void)cmd_button(pin_play.c_str(), "@pin_play");
            hover_tip(tr(lang, StrId::TopPinPlayTip));
        }
        if (ui.same_line) ui.same_line();
        const std::string lang_btn = "[" + a.locale.active_code + "]##top_lang";
        (void)cmd_button(lang_btn.c_str(), "@open_lang");
        const std::string lang_full = a.locale.active_native + " (" + a.locale.active_code + ")";
        hover_tip(tr_fmt(lang, StrId::TopLangTip, {{"lang", lang_full}}));
        if (a.has_solo_hud.load(std::memory_order_relaxed) && a.solo_show_main.load(std::memory_order_relaxed)) {
            if (ui.same_line) ui.same_line();
            const std::string hide_lbl = with_id(tr(lang, StrId::OverlaySoloHideMenu), "top_solo_hide");
            (void)cmd_button(hide_lbl.c_str(), "@solo_hide_menu");
        }
    }
    ui.pop_id();
    ui.separator();

    const bool show_mods = a.active_tab == 0 || a.active_tab == 1;
    const bool show_status = a.active_tab == 0 || a.active_tab == 2;
    const bool show_console = a.active_tab == 0 || a.active_tab == 3;
    const bool show_log = a.active_tab == 0 || a.active_tab == 4;

    auto draw_pending_approvals = [&]() {
        if (!a.approval_notice.empty()) colored(a.approval_notice.c_str(), c_ok);
        if (!a.model.pending_approvals_v2.empty()) {
            for (const auto& pa : a.model.pending_approvals_v2) {
                if (pa.native == 0 && (pa.changes != 0 || pa.missing_caps_mask != 0)) {
                    ui.push_id(static_cast<int>(0x21000000u + (std::hash<std::string>{}(pa.folder) & 0x0FFFFFFFu)));
                    std::string caps_line;
                    auto add_cap = [&](StrId id) {
                        if (!caps_line.empty()) caps_line += " ";
                        caps_line += tr(lang, id);
                    };
                    if (pa.missing_caps_mask & BSX_LUA_CAP_SERVER_COMMANDS) add_cap(StrId::ApprovalCapGameplay);
                    if (pa.missing_caps_mask & BSX_LUA_CAP_SNAPSHOT_PROVIDER) add_cap(StrId::ApprovalCapReads);
                    if (pa.missing_caps_mask & BSX_LUA_CAP_COSAVE) add_cap(StrId::ApprovalCapCosave);
                    const std::string safe_nm = safe_label(pa.name);
                    const std::string safe_fl = safe_label(pa.folder);
                    const std::string msg = tr_fmt(lang, StrId::ApprovalConsentNeeded, {{"name", safe_nm}, {"folder", safe_fl}}) +
                        (caps_line.empty() ? "" : (" - " + caps_line));
                    colored(msg.c_str(), c_warn);
                    if (pa.summary[0]) {
                        const std::string safe_sum = safe_label(pa.summary);
                        const std::string det = "  " + tr_fmt(lang, StrId::ApprovalRequests, {{"summary", safe_sum}});
                        colored(det.c_str(), c_muted);
                    }
                    if (structured && ui.same_line) ui.same_line();
                    const std::string cmd = "@approve_caps:" + std::string(pa.folder) + ":" + std::to_string(pa.missing_caps_mask);
                    const std::string btn_label = with_id(
                        tr(lang, pa.missing_caps_mask ? StrId::ApprovalApproveEnable : StrId::ApprovalApproveReload),
                        "approve_caps");
                    (void)cmd_button(btn_label.c_str(), cmd.c_str());
                    ui.pop_id();
                } else if (pa.native != 0) {
                    const std::string safe_fl = safe_label(pa.folder);
                    const std::string msg = tr_fmt(lang, StrId::ApprovalWaitingNative, {{"folder", safe_fl}});
                    colored(msg.c_str(), c_warn);
                }
            }
            if (structured) ui.separator();
        } else if (!a.model.pending_approvals.empty()) {
            for (const auto& pa : a.model.pending_approvals) {
                if (pa.native == 0 && pa.changes != 0) {
                    ui.push_id(static_cast<int>(0x21000000u + (std::hash<std::string>{}(pa.folder) & 0x0FFFFFFFu)));
                    const std::string safe_nm = safe_label(pa.name);
                    const std::string safe_fl = safe_label(pa.folder);
                    const std::string msg = tr_fmt(lang, StrId::ApprovalPending, {{"name", safe_nm}, {"folder", safe_fl}});
                    colored(msg.c_str(), c_warn);
                    if (ui.same_line) ui.same_line();
                    const std::string cmd = "@approve:" + std::string(pa.folder);
                    const std::string btn_label = with_id(tr(lang, StrId::ApprovalApproveReload), "approve_reload");
                    (void)cmd_button(btn_label.c_str(), cmd.c_str());
                    ui.pop_id();
                } else if (pa.native != 0) {
                    const std::string safe_fl = safe_label(pa.folder);
                    const std::string msg = tr_fmt(lang, StrId::ApprovalWaitingNative, {{"folder", safe_fl}});
                    colored(msg.c_str(), c_warn);
                }
            }
            if (structured) ui.separator();
        }
    };

    auto draw_settings_editor = [&]() {
        if (a.settings_folder.empty() || !a.model.settings_available) return;
        ui.separator();
        ui.push_id(200100);
        const std::string safe_fl = safe_label(a.settings_folder);
        const std::string title = tr_fmt(lang, StrId::SettingsTitle, {{"folder", safe_fl}});
        colored(title.c_str(), c_accent);
        if (!a.settings_notice.empty()) ui.text(a.settings_notice.c_str());
        if (a.settings_rows.empty()) {
            colored(tr(lang, StrId::SettingsEmpty), c_muted);
        } else {
            for (size_t si = 0; si < a.settings_rows.size(); ++si) {
                const auto& sr = a.settings_rows[si];
                const std::string map_key = sr.section + "\n" + sr.key;
                auto& buf = a.settings_inputs[map_key];
                const std::string label = (sr.section.empty() ? std::string{} : "[" + safe_label(sr.section) + "] ") + safe_label(sr.key);
                ui.push_id(static_cast<int>(si + 1));
                rec_setting_key = map_key;
                if (ui.input_text) (void)ui.input_text(label.c_str(), buf.data(), buf.size());
                else ui.text((label + "=" + buf.data()).c_str());
                rec_setting_key.clear();
                ui.pop_id();
            }
            const std::string save_lbl = with_id(tr(lang, StrId::SettingsSaveReload), "settings_save");
            (void)cmd_button(save_lbl.c_str(), "@settings_save");
            if (ui.same_line) ui.same_line();
        }
        const std::string close_lbl = with_id(tr(lang, StrId::SettingsClose), "settings_close");
        (void)cmd_button(close_lbl.c_str(), "@settings_close");
        ui.pop_id();
    };

    auto draw_conflicts_panel = [&]() {
        ui.push_id(200300);
        if (!a.conflict_notice.empty()) ui.text(a.conflict_notice.c_str());
        if (!a.model.conflicts_available) {
            colored(tr(lang, StrId::ConflictsUnavailable), c_muted);
        } else if (a.model.conflict_channels.empty()) {
            colored(tr(lang, StrId::ConflictsEmpty), c_muted);
        } else {
            const std::string reset_lbl = with_id(tr(lang, StrId::ConflictsReset), "hooks_clear");
            (void)cmd_button(reset_lbl.c_str(), "@hooks_clear");
            ui.separator();
            for (size_t ci = 0; ci < a.model.conflict_channels.size(); ++ci) {
                const auto& ch = a.model.conflict_channels[ci];
                ui.push_id(static_cast<int>(1000 + ci));
                char eff_buf[32]{};
                std::snprintf(eff_buf, sizeof eff_buf, "%.2f", ch.effective_value);
                const std::string safe_win = safe_label(ch.winner);
                const std::string hdr = (ch.conflict ? (std::string(tr(lang, StrId::ConflictsTagConflict)) + " ") : std::string{}) +
                    safe_label(ch.channel) + " => " + eff_buf +
                    (ch.winner.empty() ? std::string{} : (" " + tr_fmt(lang, StrId::ConflictsWinner, {{"winner", safe_win}})));
                colored(hdr.c_str(), ch.conflict ? c_warn : c_ok);
                for (size_t ei = 0; ei < ch.entries.size(); ++ei) {
                    const auto& e = ch.entries[ei];
                    ui.push_id(static_cast<int>(ei + 1));
                    char vals_buf[64]{};
                    std::snprintf(vals_buf, sizeof vals_buf, "prio=%d mult=%.2f add=%.2f",
                                  e.effective_priority, e.mult, e.add);
                    const std::string state_tag = e.muted
                        ? (std::string(" ") + tr(lang, StrId::ConflictsTagMuted))
                        : (!e.enabled ? (std::string(" ") + tr(lang, StrId::ConflictsTagDisabled)) : std::string{});
                    const std::string line = "  " + safe_label(e.script_id) + ": " + vals_buf + state_tag;
                    ui.text(line.c_str());
                    if (ui.same_line) ui.same_line();
                    const std::string dn_cmd = "@hook_prio:" + ch.channel + "|" + e.script_id + "|" + std::to_string(e.effective_priority - 1);
                    (void)cmd_button("-##hook_dn", dn_cmd.c_str());
                    if (ui.same_line) ui.same_line();
                    const std::string up_cmd = "@hook_prio:" + ch.channel + "|" + e.script_id + "|" + std::to_string(e.effective_priority + 1);
                    (void)cmd_button("+##hook_up", up_cmd.c_str());
                    if (ui.same_line) ui.same_line();
                    const std::string mute_cmd = "@hook_mute:" + ch.channel + "|" + e.script_id + "|" + (e.muted ? "0" : "1");
                    const std::string mute_lbl = with_id(tr(lang, e.muted ? StrId::ConflictsUnmute : StrId::ConflictsMute), "hook_mute");
                    (void)cmd_button(mute_lbl.c_str(), mute_cmd.c_str());
                    ui.pop_id();
                }
                ui.pop_id();
            }
        }
        ui.pop_id();
    };

    auto draw_language_selector = [&]() {
        auto is_auto_code = [](std::string_view sv) noexcept {
            if (sv.empty() || sv.size() != 4) return sv.empty();
            return std::tolower(static_cast<unsigned char>(sv[0])) == 'a' &&
                   std::tolower(static_cast<unsigned char>(sv[1])) == 'u' &&
                   std::tolower(static_cast<unsigned char>(sv[2])) == 't' &&
                   std::tolower(static_cast<unsigned char>(sv[3])) == 'o';
        };
        const bool is_auto = is_auto_code(a.locale.override_code);
        const size_t game_idx = locale_index_from_code(a.locale.game_code);
        const std::string game_lbl = std::string(locale_native_name(game_idx)) + " (" + locale_code(game_idx) + ")";
        const std::string active_lbl = std::string(locale_native_name(a.locale.active_index)) + " (" + locale_code(a.locale.active_index) + ")";
        const std::string auto_lbl = tr_fmt(lang, StrId::OverlayLangAuto, {{"lang", game_lbl}});
        const std::string preview = is_auto ? auto_lbl : active_lbl;
        const std::string combo_lbl = with_id(tr(lang, StrId::OverlayLanguage), "overlay_language");

        if (ui.begin_combo && ui.selectable && ui.end_combo) {
            if (ui.set_next_item_width) ui.set_next_item_width(340.0f);
            if (ui.begin_combo(combo_lbl.c_str(), preview.c_str())) {
                ui.push_id(0);
                const std::string auto_item = with_id(auto_lbl.c_str(), "lang_opt_auto");
                rec_button_cmd = "@lang:auto";
                if (ui.selectable(auto_item.c_str(), is_auto)) handle_overlay_command(a, "@lang:auto");
                rec_button_cmd.clear();
                ui.pop_id();
                for (size_t i = 0; i < i18n_data::kLocaleCount; ++i) {
                    ui.push_id(static_cast<int>(i + 1));
                    const std::string code = locale_code(i);
                    const std::string item_lbl = std::string(locale_native_name(i)) + " (" + code + ")##lang_opt_" + code;
                    const std::string cmd = "@lang:" + code;
                    const bool is_sel = !is_auto && a.locale.active_index == i;
                    rec_button_cmd = cmd;
                    if (ui.selectable(item_lbl.c_str(), is_sel)) handle_overlay_command(a, cmd);
                    rec_button_cmd.clear();
                    ui.pop_id();
                }
                ui.end_combo();
            }
        } else {
            const size_t next_idx = is_auto ? 0u : ((a.locale.active_index + 1u) % (i18n_data::kLocaleCount + 1u));
            const std::string next_cmd = (next_idx >= i18n_data::kLocaleCount)
                ? std::string("@lang:auto")
                : (std::string("@lang:") + locale_code(next_idx));
            const std::string btn_lbl = std::string(tr(lang, StrId::OverlayLanguage)) + ": [" + preview + "]##overlay_language_btn";
            (void)cmd_button(btn_lbl.c_str(), next_cmd.c_str());
        }
        const StrId src_id = a.locale.source == BSX_LOCALE_SOURCE_GAME
            ? StrId::OverlayLangSourceGame
            : (a.locale.source == BSX_LOCALE_SOURCE_OVERRIDE ? StrId::OverlayLangSourceOverride : StrId::OverlayLangSourceDefault);
        colored(tr_fmt(lang, src_id, {{"lang", active_lbl}}).c_str(), c_muted);
        if (!a.locale.notice.empty()) colored(a.locale.notice.c_str(), c_ok);
        if (a.locale.reshade_glyph_fallback) {
            colored(tr_fmt(lang, StrId::OverlayReshadeFontFallback, {{"lang", active_lbl}}).c_str(), c_warn);
        }
    };

    if (show_mods && a.active_tab == 1) {
        draw_pending_approvals();
        if (structured) {
            ui.push_id(200140);
            if (ui.set_next_item_width) ui.set_next_item_width(240.0f);
            if (ui.input_text) {
                ui.push_id(200150);
                rec_setting_key = "__mods_filter";
                const std::string flt_lbl = with_id(tr(lang, StrId::ModsFilter), "mods_flt");
                (void)ui.input_text(flt_lbl.c_str(), a.mods_filter, sizeof a.mods_filter);
                rec_setting_key.clear();
                ui.pop_id();
            }
            if (ui.same_line) ui.same_line();
            const std::string view_lbl = with_id(
                tr(lang, a.mods_stacked_view ? StrId::ModsViewMasterDetail : StrId::ModsViewStacked), "mods_view");
            (void)cmd_button(view_lbl.c_str(), "@mods_view");
            if (a.model.console_available) {
                if (ui.same_line) ui.same_line();
                const std::string rel_lbl = with_id(tr(lang, StrId::ModsReloadAll), "mods_reload_all");
                (void)cmd_button(rel_lbl.c_str(), ":reload-all");
            }
            ui.pop_id();

            const std::string_view flt(a.mods_filter);
            struct ModGroup {
                std::string owner;
                std::string name;
                std::string state;
                bool is_on = false;
                bool is_paused = false;
                bool is_native = false;
                std::vector<bsx_lua_ui_panel_v5*> lua_panels;
                std::vector<NativeUiPanel*> native_panels;
            };
            std::vector<ModGroup> all_groups;
            auto find_or_add = [&](std::string_view owner, bool is_native) -> ModGroup& {
                const std::string key = owner.empty() ? std::string("unknown") : std::string(owner);
                for (auto& g : all_groups) {
                    if (g.owner == key && g.is_native == is_native) return g;
                }
                all_groups.push_back({key, key, is_native ? "native" : "on", true, false, is_native});
                return all_groups.back();
            };
            for (const auto& sr : a.model.script_rows) {
                auto& g = find_or_add(sr.folder, false);
                if (!sr.name.empty()) g.name = sr.name;
                g.state = sr.state;
                g.is_on = sr.is_on;
                g.is_paused = sr.is_paused;
            }
            for (auto& p : a.model.script_panels) {
                find_or_add(p.owner, false).lua_panels.push_back(&p);
            }
            for (auto& np : a.model.native_panels) {
                find_or_add(np.owner, true).native_panels.push_back(&np);
            }
            std::vector<ModGroup*> visible_groups;
            size_t total_visible_panels = 0;
            for (auto& g : all_groups) {
                const size_t pc = g.lua_panels.size() + g.native_panels.size();
                if (!flt.empty()) {
                    bool hit = contains_ci(g.owner, flt) || contains_ci(g.name, flt);
                    for (const auto* lp : g.lua_panels) hit |= contains_ci(lp->title, flt);
                    for (const auto* np : g.native_panels) hit |= contains_ci(np->title, flt);
                    if (!hit) continue;
                }
                total_visible_panels += pc;
                visible_groups.push_back(&g);
            }
            if (!visible_groups.empty()) {
                if (ui.same_line) ui.same_line();
                const std::string m_cnt = std::to_string(visible_groups.size());
                const std::string p_cnt = std::to_string(total_visible_panels);
                const std::string stats = tr_fmt(lang, StrId::ModsStats, {{"mods", m_cnt}, {"panels", p_cnt}});
                colored(stats.c_str(), c_muted);
            }
            ui.separator();

            if (a.mods_stacked_view) {
                if (ui.begin_child("##mods_stacked_scroll", 0.0f, 0.0f, false)) {
                    if (total_visible_panels == 0) {
                        colored(tr(lang, StrId::ModsNoneMatchPanels), c_muted);
                    } else {
                        for (auto* g : visible_groups) {
                            const bool g_paused = !g->is_native && g->is_paused;
                            for (auto* lp : g->lua_panels) {
                                draw_retained_panel(a, ui, lp->panel_id, lp->title, lp->owner,
                                                    lp->widgets, lp->widget_count, uint32_t(BSX_LUA_UI_V5_MAX_WIDGETS),
                                                    false, lp, g_paused);
                            }
                            for (auto* np : g->native_panels) {
                                draw_retained_panel(a, ui, np->panel_id, np->title, np->owner,
                                                    np->widgets.data(), static_cast<uint32_t>(np->widgets.size()),
                                                    uint32_t(BSX_OVERLAY_UI_MAX_WIDGETS), true);
                            }
                        }
                    }
                }
                ui.end_child();
            } else if (visible_groups.empty()) {
                colored(tr(lang, all_groups.empty() ? StrId::ModsNoneLoaded : StrId::ModsNoneMatch), c_muted);
            } else {
                ModGroup* selected = visible_groups.front();
                for (auto* g : visible_groups) {
                    if (g->owner == a.selected_mod_owner) { selected = g; break; }
                }
                a.selected_mod_owner = selected->owner;

                if (ui.begin_child("##mods_sidebar", 320.0f, 0.0f, true)) {
                    size_t active_lua = 0, total_lua = 0;
                    for (const auto* g : visible_groups) {
                        if (!g->is_native) {
                            ++total_lua;
                            if (g->is_on && !g->is_paused) ++active_lua;
                        }
                    }
                    const std::string a_cnt = std::to_string(active_lua);
                    const std::string t_cnt = std::to_string(total_lua);
                    const std::string hdr = total_lua > 0
                        ? tr_fmt(lang, StrId::ModsInstalledCount, {{"active", a_cnt}, {"total", t_cnt}})
                        : std::string(tr(lang, StrId::ModsInstalled));
                    colored(hdr.c_str(), c_muted);
                    if (a.model.console_available && total_lua > 0) {
                        ui.push_id(200175);
                        const std::string on_lbl = with_id(tr(lang, StrId::ModsAllOn), "mods_all_on");
                        (void)cmd_button(on_lbl.c_str(), ":resume-all");
                        if (ui.same_line) ui.same_line();
                        const std::string off_lbl = with_id(tr(lang, StrId::ModsAllOff), "mods_all_off");
                        (void)cmd_button(off_lbl.c_str(), ":pause-all");
                        ui.pop_id();
                    }
                    ui.separator();
                    for (size_t gi = 0; gi < visible_groups.size(); ++gi) {
                        const auto* g = visible_groups[gi];
                        ui.push_id(static_cast<int>(0x240000 + gi));
                        const size_t pc = g->lua_panels.size() + g->native_panels.size();
                        if (!g->is_native && a.model.console_available) {
                            bool enabled = g->is_on && !g->is_paused;
                            const std::string toggle_cmd = !g->is_on
                                ? (":reload " + g->owner)
                                : (enabled ? (":pause " + g->owner) : (":resume " + g->owner));
                            rec_button_cmd = toggle_cmd;
                            const bool toggled = ui.checkbox("##mod_en", &enabled);
                            rec_button_cmd.clear();
                            hover_tip(tr(lang, !g->is_on ? StrId::ModsTipReload : (enabled ? StrId::ModsTipPause : StrId::ModsTipResume)));
                            if (toggled) handle_overlay_command(a, toggle_cmd);
                            if (ui.same_line) ui.same_line();
                        }
                        const std::string prefix = g->is_native ? "[C++] " : (!g->is_on ? "[ERR] " : "");
                        const std::string suffix = pc ? (" (" + std::to_string(pc) + ")") : "";
                        constexpr size_t kMaxRowChars = 32;
                        const size_t reserved = prefix.size() + suffix.size();
                        const size_t name_budget = (reserved + 6 < kMaxRowChars) ? (kMaxRowChars - reserved) : 12;
                        const std::string item_lbl = prefix + truncate_label_utf8(safe_label(g->name), name_budget) + suffix;
                        const bool muted_row = !g->is_native && (!g->is_on || g->is_paused);
                        const bool pushed_col = muted_row && ui.push_style_color && ui.pop_style_color;
                        if (pushed_col) ui.push_style_color(BSX_LUA_UI_COLOR_TEXT, !g->is_on ? c_err : c_muted);
                        const std::string sel_cmd = "@select_mod:" + g->owner;
                        rec_button_cmd = sel_cmd;
                        const bool is_sel = (g == selected);
                        const bool clicked = ui.selectable(item_lbl.c_str(), is_sel);
                        rec_button_cmd.clear();
                        if (pushed_col) ui.pop_style_color(1);
                        const std::string safe_st = safe_label(g->state);
                        const std::string tip = safe_label(g->name) + " [" + safe_label(g->owner) + "]\n" +
                            tr_fmt(lang, StrId::ModsStatusLabel, {{"state", safe_st}});
                        hover_tip(tip);
                        if (clicked) handle_overlay_command(a, sel_cmd);
                        ui.pop_id();
                    }
                }
                ui.end_child();
                if (ui.same_line) ui.same_line();
                if (ui.begin_child("##mods_detail", 0.0f, 0.0f, true)) {
                    const std::string header_title = safe_label(selected->name) + "  [" + safe_label(selected->owner) + "]";
                    ui.text(header_title.c_str());
                    const float* st_col = selected->is_native ? c_native
                        : (!selected->is_on ? c_err : (selected->is_paused ? c_warn : c_ok));
                    const std::string safe_sel_st = safe_label(selected->state);
                    const std::string st_txt = tr_fmt(lang, StrId::ModsStatusLabel, {{"state", safe_sel_st}});
                    colored(st_txt.c_str(), st_col);

                    if (!selected->is_native && a.model.console_available) {
                        ui.push_id(200180);
                        const std::string rcmd = ":reload " + selected->owner;
                        const std::string rel_lbl = with_id(tr(lang, StrId::ModsReload), "mod_reload");
                        (void)cmd_button(rel_lbl.c_str(), rcmd.c_str());
                        if (selected->is_on) {
                            if (ui.same_line) ui.same_line();
                            const std::string pcmd = std::string(selected->is_paused ? ":resume " : ":pause ") + selected->owner;
                            const std::string p_lbl = with_id(tr(lang, selected->is_paused ? StrId::ModsResume : StrId::ModsPause), "mod_pause");
                            (void)cmd_button(p_lbl.c_str(), pcmd.c_str());
                        }
                        if (a.model.settings_available) {
                            if (ui.same_line) ui.same_line();
                            const std::string scmd = "@settings:" + selected->owner;
                            const std::string s_lbl = with_id(
                                tr(lang, a.settings_folder == selected->owner ? StrId::ModsHideIni : StrId::ModsIniSettings), "mod_ini");
                            (void)cmd_button(s_lbl.c_str(), scmd.c_str());
                        }
                        ui.pop_id();
                    }
                    if (a.settings_folder == selected->owner) draw_settings_editor();
                    ui.separator();

                    const bool paused_lua = !selected->is_native && selected->is_paused;
                    if (paused_lua) {
                        colored(tr(lang, StrId::ModsPausedNotice), c_warn);
                    }

                    const size_t pc = selected->lua_panels.size() + selected->native_panels.size();
                    if (pc == 0) {
                        colored(tr(lang, StrId::ModsNoUiPanels), c_muted);
                    } else if (pc == 1 || !ui.begin_tab_bar || !ui.begin_tab_item || !ui.end_tab_item || !ui.end_tab_bar) {
                        for (auto* lp : selected->lua_panels) {
                            colored(safe_label(lp->title).c_str(), c_accent);
                            ui.push_id(static_cast<int>(lp->panel_id & 0x7FFFFFFFull));
                            rec_panel_id = lp->panel_id; rec_is_native = false;
                            draw_themed_lua_widgets(a, ui, *lp, paused_lua);
                            rec_panel_id = 0; rec_widget_id = 0;
                            ui.pop_id();
                        }
                        for (auto* np : selected->native_panels) {
                            colored(safe_label(np->title).c_str(), c_native);
                            ui.push_id(static_cast<int>(0x20000000u + (np->panel_id & 0x0FFFFFFFull)));
                            rec_panel_id = np->panel_id; rec_is_native = true;
                            draw_retained_widgets(a, ui, np->panel_id, np->widgets.data(),
                                                  static_cast<uint32_t>(np->widgets.size()),
                                                  uint32_t(BSX_OVERLAY_UI_MAX_WIDGETS), true);
                            rec_panel_id = 0; rec_widget_id = 0; rec_is_native = false;
                            ui.pop_id();
                        }
                    } else {
                        const std::string tbar_id = "##mod_tabs_" + selected->owner;
                        if (ui.begin_tab_bar(tbar_id.c_str())) {
                            for (auto* lp : selected->lua_panels) {
                                const std::string tab_lbl = safe_label(lp->title) + "##mp_" + std::to_string(lp->panel_id);
                                if (ui.begin_tab_item(tab_lbl.c_str())) {
                                    ui.push_id(static_cast<int>(lp->panel_id & 0x7FFFFFFFull));
                                    rec_panel_id = lp->panel_id; rec_is_native = false;
                                    draw_themed_lua_widgets(a, ui, *lp, paused_lua);
                                    rec_panel_id = 0; rec_widget_id = 0;
                                    ui.pop_id();
                                    ui.end_tab_item();
                                }
                            }
                            for (auto* np : selected->native_panels) {
                                const std::string tab_lbl = safe_label(np->title) + "##np_" + std::to_string(np->panel_id);
                                if (ui.begin_tab_item(tab_lbl.c_str())) {
                                    ui.push_id(static_cast<int>(0x20000000u + (np->panel_id & 0x0FFFFFFFull)));
                                    rec_panel_id = np->panel_id; rec_is_native = true;
                                    draw_retained_widgets(a, ui, np->panel_id, np->widgets.data(),
                                                          static_cast<uint32_t>(np->widgets.size()),
                                                          uint32_t(BSX_OVERLAY_UI_MAX_WIDGETS), true);
                                    rec_panel_id = 0; rec_widget_id = 0; rec_is_native = false;
                                    ui.pop_id();
                                    ui.end_tab_item();
                                }
                            }
                            ui.end_tab_bar();
                        }
                    }
                }
                ui.end_child();
            }
        } else {
            if (ui.input_text) {
                ui.push_id(200150);
                rec_setting_key = "__mods_filter";
                const std::string flt_lbl = with_id(tr(lang, StrId::ModsFilterMods), "mods_flt");
                (void)ui.input_text(flt_lbl.c_str(), a.mods_filter, sizeof a.mods_filter);
                rec_setting_key.clear();
                ui.pop_id();
            }
            const std::string_view flt(a.mods_filter);
            auto matches_filter = [&](const char* title, const char* owner) {
                if (flt.empty()) return true;
                return contains_ci(title ? title : "", flt) || contains_ci(owner ? owner : "", flt);
            };
            if (a.model.script_panels.empty() && a.model.native_panels.empty()) {
                ui.text(tr(lang, StrId::ModsNonePanelsLegacy));
            } else {
                size_t shown = 0;
                for (auto& panel : a.model.script_panels) {
                    if (!matches_filter(panel.title, panel.owner)) continue;
                    bool is_panel_paused = false;
                    for (const auto& sr : a.model.script_rows) {
                        if (sr.folder == panel.owner) {
                            is_panel_paused = sr.is_paused;
                            break;
                        }
                    }
                    draw_retained_panel(a, ui, panel.panel_id, panel.title, panel.owner,
                                        panel.widgets, panel.widget_count, uint32_t(BSX_LUA_UI_V5_MAX_WIDGETS),
                                        false, &panel, is_panel_paused);
                    ++shown;
                }
                for (auto& panel : a.model.native_panels) {
                    if (!matches_filter(panel.title, panel.owner)) continue;
                    draw_retained_panel(a, ui, panel.panel_id, panel.title, panel.owner,
                                        panel.widgets.data(), static_cast<uint32_t>(panel.widgets.size()),
                                        uint32_t(BSX_OVERLAY_UI_MAX_WIDGETS), true);
                    ++shown;
                }
                if (shown == 0 && !flt.empty()) ui.text(tr(lang, StrId::ModsNoneMatchLegacy));
            }
        }
    }

    if (show_status) {
        if (structured) {
            ui.push_id(200210);
            nav_button(tr(lang, StrId::StatusSubtabScripts), "st_scripts", "@status_tab:0", a.selected_status_subtab == 0);
            if (ui.same_line) ui.same_line();
            nav_button(tr(lang, StrId::StatusSubtabPlugins), "st_plugins", "@status_tab:1", a.selected_status_subtab == 1);
            if (ui.same_line) ui.same_line();
            nav_button(tr(lang, StrId::StatusSubtabConflicts), "st_conflicts", "@status_tab:2", a.selected_status_subtab == 2);
            if (ui.same_line) ui.same_line();
            nav_button(tr(lang, StrId::StatusSubtabOverlay), "st_overlay", "@status_tab:3", a.selected_status_subtab == 3);
            ui.pop_id();
            ui.separator();

            if (ui.begin_child("##status_scroll", 0.0f, 0.0f, false)) {
                if (a.selected_status_subtab == 0) {
                    if (a.model.console_available) {
                        const std::string rel_lbl = with_id(tr(lang, StrId::ModsReloadAll), "st_reload_all");
                        (void)cmd_button(rel_lbl.c_str(), ":reload-all");
                        ui.separator();
                    }
                    if (a.model.script_rows.empty()) {
                        ui.text(a.model.scripts.c_str());
                    } else if (ui.begin_table && ui.table_setup_column && ui.table_headers_row &&
                               ui.table_next_row && ui.table_next_column && ui.end_table) {
                        if (ui.begin_table("##scripts_tbl", 3)) {
                            ui.table_setup_column(tr(lang, StrId::StatusColScript));
                            ui.table_setup_column(tr(lang, StrId::StatusColState));
                            ui.table_setup_column(tr(lang, StrId::StatusColActions));
                            ui.table_headers_row();
                            for (size_t i = 0; i < a.model.script_rows.size(); ++i) {
                                const auto& row = a.model.script_rows[i];
                                ui.push_id(static_cast<int>(100000 + i));
                                ui.table_next_row();
                                if (ui.table_next_column()) {
                                    const std::string nm = safe_label(row.name) + " [" + safe_label(row.folder) + "]";
                                    ui.text(nm.c_str());
                                }
                                if (ui.table_next_column()) {
                                    const float* col = !row.is_on ? c_err : (row.is_paused ? c_warn : c_ok);
                                    colored(safe_label(row.state).c_str(), col);
                                }
                                if (ui.table_next_column() && a.model.console_available) {
                                    const std::string rcmd = ":reload " + row.folder;
                                    const std::string rlbl = with_id(tr(lang, StrId::ModsReload), "row_reload");
                                    (void)cmd_button(rlbl.c_str(), rcmd.c_str());
                                    if (row.is_on) {
                                        if (ui.same_line) ui.same_line();
                                        const std::string pcmd = std::string(row.is_paused ? ":resume " : ":pause ") + row.folder;
                                        const std::string plbl = with_id(tr(lang, row.is_paused ? StrId::ModsResume : StrId::ModsPause), "row_pause");
                                        (void)cmd_button(plbl.c_str(), pcmd.c_str());
                                    }
                                    if (a.model.settings_available) {
                                        if (ui.same_line) ui.same_line();
                                        const std::string scmd = "@settings:" + row.folder;
                                        const std::string slbl = with_id(tr(lang, a.settings_folder == row.folder ? StrId::StatusIniBtnOpen : StrId::StatusIniBtn), "row_ini");
                                        (void)cmd_button(slbl.c_str(), scmd.c_str());
                                    }
                                }
                                ui.pop_id();
                            }
                            ui.end_table();
                        }
                    } else {
                        for (size_t i = 0; i < a.model.script_rows.size(); ++i) {
                            const auto& row = a.model.script_rows[i];
                            ui.push_id(static_cast<int>(100000 + i));
                            const std::string line = "[" + safe_label(row.folder) + "] " + safe_label(row.name) + ": " + safe_label(row.state);
                            ui.text(line.c_str());
                            ui.pop_id();
                        }
                    }
                    draw_settings_editor();
                } else if (a.selected_status_subtab == 1) {
                    if (ui.begin_table && ui.table_setup_column && ui.table_headers_row &&
                        ui.table_next_row && ui.table_next_column && ui.end_table) {
                        if (ui.begin_table("##plugins_tbl", 4)) {
                            ui.table_setup_column(tr(lang, StrId::StatusColPlugin));
                            ui.table_setup_column(tr(lang, StrId::StatusColVersion));
                            ui.table_setup_column(tr(lang, StrId::StatusColState));
                            ui.table_setup_column(tr(lang, StrId::StatusColDetails));
                            ui.table_headers_row();
                            for (size_t i = 0; i < a.model.plugins.size(); ++i) {
                                const auto& p = a.model.plugins[i];
                                ui.push_id(static_cast<int>(110000 + i));
                                ui.table_next_row();
                                if (ui.table_next_column()) ui.text(p.name.c_str());
                                if (ui.table_next_column()) ui.text(p.version.c_str());
                                if (ui.table_next_column()) colored(p.state.c_str(), p.state == "on" ? c_ok : c_err);
                                if (ui.table_next_column()) {
                                    std::string det = p.status;
                                    if (!p.reason.empty()) det = det.empty() ? p.reason : (p.reason + " | " + det);
                                    ui.text(det.c_str());
                                }
                                ui.pop_id();
                            }
                            ui.end_table();
                        }
                    }
                } else if (a.selected_status_subtab == 2) {
                    draw_conflicts_panel();
                } else {
                    ui.push_id(200200);
                    draw_language_selector();
                    ui.separator();
                    const bool cap_toggle = a.capturing_hotkey && a.capture_is_overlay_toggle;
                    const std::string tk = toggle_key_name(a.config.toggle_key);
                    const std::string tkey_val = cap_toggle ? std::string(tr(lang, StrId::OverlayTogglePress)) : tk;
                    const std::string tlabel = tr_fmt(lang, StrId::OverlayToggleKey, {{"key", tkey_val}}) + "##rebind_toggle";
                    (void)cmd_button(tlabel.c_str(), "@rebind_toggle");
                    if (!a.toggle_key_notice.empty()) ui.text(a.toggle_key_notice.c_str());
                    const bool pin_on = a.keep_visible.load(std::memory_order_relaxed);
                    const std::string pin_state = tr(lang, pin_on ? StrId::OverlayStateOn : StrId::OverlayStateOff);
                    const std::string pin_lbl = tr_fmt(lang, StrId::OverlayKeepVisible, {{"state", pin_state}}) + "##pin_toggle";
                    (void)cmd_button(pin_lbl.c_str(), "@pin_toggle");
                    hover_tip(tr(lang, StrId::OverlayKeepVisibleTip));
                    if (ui.same_line) ui.same_line();
                    const std::string pin_now_lbl = with_id(tr(lang, StrId::OverlayPinPlayNow), "pin_play_now");
                    (void)cmd_button(pin_now_lbl.c_str(), "@pin_play");
                    ui.text(tr(lang, StrId::OverlayPinnedOpacity));
                    if (ui.same_line) ui.same_line();
                    nav_button("50%", "alpha_50", "@pinned_alpha:50", a.config.pinned_alpha <= 60);
                    if (ui.same_line) ui.same_line();
                    nav_button("75%", "alpha_75", "@pinned_alpha:75", a.config.pinned_alpha > 60 && a.config.pinned_alpha < 88);
                    if (ui.same_line) ui.same_line();
                    nav_button("95%", "alpha_95", "@pinned_alpha:95", a.config.pinned_alpha >= 88);
                    ui.separator();
                    colored(tr(lang, StrId::OverlayTipStacked), c_muted);
                    colored(tr(lang, StrId::OverlayTipSubtabs), c_muted);
                    colored(tr_fmt(lang, StrId::OverlayTipHudDrag, {{"key", tk}}).c_str(), c_muted);
                    ui.pop_id();
                }
            }
            ui.end_child();
        } else {
            ui.push_id(200200);
            draw_language_selector();
            const bool cap_toggle = a.capturing_hotkey && a.capture_is_overlay_toggle;
            const std::string tkey_val = cap_toggle
                ? std::string(tr(lang, StrId::OverlayTogglePress))
                : toggle_key_name(a.config.toggle_key);
            const std::string tlabel = tr_fmt(lang, StrId::OverlayToggleKey, {{"key", tkey_val}}) + "##rebind_toggle";
            (void)cmd_button(tlabel.c_str(), "@rebind_toggle");
            if (!a.toggle_key_notice.empty()) ui.text(a.toggle_key_notice.c_str());
            ui.pop_id();
            if (named_header(tr(lang, StrId::StatusHdrPlugins), "hdr_plugins")) for (const auto& p : a.model.plugins) {
                const auto title = p.name + " " + p.version + " - " + p.state;
                ui.text(title.c_str());
                if (!p.reason.empty()) ui.text(p.reason.c_str());
                if (!p.status.empty()) ui.text(p.status.c_str());
                ui.separator();
            }
            if (named_header(tr(lang, StrId::StatusHdrLuaScripts), "hdr_scripts")) {
                if (a.model.console_available) {
                    const std::string rel_lbl = with_id(tr(lang, StrId::ModsReloadAll), "leg_reload_all");
                    (void)cmd_button(rel_lbl.c_str(), ":reload-all");
                }
                if (a.model.script_rows.empty()) {
                    ui.text(a.model.scripts.c_str());
                } else {
                    for (size_t i = 0; i < a.model.script_rows.size(); ++i) {
                        const auto& row = a.model.script_rows[i];
                        ui.push_id(static_cast<int>(100000 + i));
                        const std::string line = "[" + safe_label(row.folder) + "] " + safe_label(row.name) + ": " + safe_label(row.state);
                        ui.text(line.c_str());
                        if (a.model.console_available) {
                            if (ui.same_line) ui.same_line();
                            const std::string rcmd = ":reload " + row.folder;
                            const std::string rlbl = with_id(tr(lang, StrId::ModsReload), "row_reload");
                            (void)cmd_button(rlbl.c_str(), rcmd.c_str());
                            if (row.is_on) {
                                if (ui.same_line) ui.same_line();
                                const std::string pcmd = std::string(row.is_paused ? ":resume " : ":pause ") + row.folder;
                                const std::string plbl = with_id(tr(lang, row.is_paused ? StrId::ModsResume : StrId::ModsPause), "row_pause");
                                (void)cmd_button(plbl.c_str(), pcmd.c_str());
                            }
                            if (a.model.settings_available) {
                                if (ui.same_line) ui.same_line();
                                const std::string scmd = "@settings:" + row.folder;
                                const std::string slbl = with_id(tr(lang, a.settings_folder == row.folder ? StrId::StatusIniBtnOpen : StrId::StatusIniBtn), "row_ini");
                                (void)cmd_button(slbl.c_str(), scmd.c_str());
                            }
                        }
                        ui.pop_id();
                    }
                    draw_settings_editor();
                }
            }
            if (named_header(tr(lang, StrId::StatusHdrConflicts), "hdr_conflicts")) {
                draw_conflicts_panel();
            }
        }
    }

    if (show_mods && a.active_tab == 0) {
        for (auto& panel : a.model.script_panels) {
            draw_retained_panel(a, ui, panel.panel_id, panel.title, panel.owner,
                                panel.widgets, panel.widget_count, uint32_t(BSX_LUA_UI_V5_MAX_WIDGETS), false, &panel);
        }
        for (auto& panel : a.model.native_panels) {
            draw_retained_panel(a, ui, panel.panel_id, panel.title, panel.owner,
                                panel.widgets.data(), static_cast<uint32_t>(panel.widgets.size()),
                                uint32_t(BSX_OVERLAY_UI_MAX_WIDGETS), true);
        }
        if (recording) recording->ui_commands.push_back({UiCommand::reset_header, {}});
    }

    if (show_console && (structured || named_header(tr(lang, StrId::ConsoleHdr), "hdr_console"))) {
        ui.push_id(200001);
        if (structured) colored(tr(lang, StrId::ConsoleHelp), c_muted);
        else ui.text(tr(lang, StrId::ConsoleHelp));
        if (!a.console_notice.empty()) colored(a.console_notice.c_str(), c_warn);
        const auto console_shown = filter_console_text(a.model.output, a.console_clear_anchor, lang);
        if (structured) {
            if (ui.begin_child("##console_scroll", 0.0f, -38.0f, true)) {
                ui.text(console_shown.c_str());
            }
            ui.end_child();
        } else {
            ui.text(console_shown.c_str());
        }
        if (a.model.console_available) {
            if (structured && ui.set_next_item_width) ui.set_next_item_width(-130.0f);
            const bool enter = ui.console_input
                ? ui.console_input(a.input, sizeof a.input, console_history_callback, &a)
                : ui.input(a.input, sizeof a.input);
            if (structured && ui.same_line) ui.same_line();
            const std::string run_lbl = with_id(tr(lang, StrId::ConsoleRun), "console_run");
            if ((ui.button(run_lbl.c_str()) || enter) && a.input[0] && a.pending.empty()) {
                push_console_history(a, a.input);
                a.pending = a.input; a.input[0] = 0;
            }
            if (ui.same_line) ui.same_line();
            const std::string clr_lbl = with_id(tr(lang, StrId::ConsoleClear), "console_clear");
            (void)cmd_button(clr_lbl.c_str(), "@console_clear");
        } else ui.text(tr(lang, StrId::ConsoleInstallLua));
        ui.pop_id();
    }

    if (show_log && (structured || named_header(tr(lang, StrId::LogHdr), "hdr_log"))) {
        if (structured) ui.push_id(200400);
        nav_button(tr(lang, StrId::LogFilterAll), "log_flt_all", "@filter:0", a.log_filter == 0);
        if (ui.same_line) ui.same_line();
        nav_button(tr(lang, StrId::LogFilterWarnErr), "log_flt_warn", "@filter:1", a.log_filter == 1);
        if (ui.same_line) ui.same_line();
        nav_button(tr(lang, StrId::LogFilterLua), "log_flt_lua", "@filter:2", a.log_filter == 2);
        if (ui.same_line) ui.same_line();
        const std::string clr_lbl = with_id(tr(lang, StrId::LogClear), "log_clear");
        (void)cmd_button(clr_lbl.c_str(), "@log_clear");
        const auto shown = filter_log_text(a.model.log, a.log_filter, a.log_clear_anchor, lang);
        if (structured) {
            if (ui.begin_child("##log_scroll", 0.0f, 0.0f, true)) {
                ui.text(shown.c_str());
            }
            ui.end_child();
            ui.pop_id();
        } else {
            ui.text(shown.c_str());
        }
    }
}
void draw_hud_panels(App& a, const WidgetsV1& ui,
                     bool (*begin_window)(const char* title, float alpha, float x, float y, float w, float h, bool interactive, float* out_x, float* out_y),
                     void (*end_window)()) {
    if (!begin_window || !end_window) return;
    const bool overlay_open = a.open.load(std::memory_order_relaxed);
    const bool interactive = a.is_interactive();
    rec_panel_id = 0; rec_widget_id = 0; rec_is_native = false;
    rec_expand_key.clear(); rec_button_cmd.clear(); rec_setting_key.clear(); rec_items_nul.clear();
    for (auto& panel : a.model.script_panels) {
        HudPanelConfig cfg{};
        if (!panel_hud_config(panel, cfg)) continue;
        if (cfg.hide_when_closed && !overlay_open) continue;
        float alpha = cfg.alpha, x = cfg.x, y = cfg.y;
        // Keep the initial HUD storage key stable for this panel_id across live title translations.
        const auto pk_it = a.hud_panel_keys.emplace(panel.panel_id, hud_pos_key(panel.owner, panel.title)).first;
        const std::string& pos_key = pk_it->second;
        const auto saved_it = a.hud_positions.find(pos_key);
        if (saved_it != a.hud_positions.end()) {
            x = saved_it->second.first;
            y = saved_it->second.second;
        }
        rec_panel_id = panel.panel_id;
        rec_is_native = false;
        const std::string win_title = safe_label(panel.title) + " [" + safe_label(panel.owner) + "]##hud_" +
            std::to_string(panel.panel_id);
        ui.push_id(static_cast<int>(0x10000000u + (panel.panel_id & 0x0FFFFFFFull)));
        float out_x = -1.0f, out_y = -1.0f;
        if (begin_window(win_title.c_str(), alpha, x, y, cfg.w, cfg.h, interactive, &out_x, &out_y)) {
            draw_themed_lua_widgets(a, ui, panel);
            if (interactive && std::isfinite(out_x) && std::isfinite(out_y) &&
                out_x >= 0.0f && out_y >= 0.0f && out_x <= 16384.0f && out_y <= 16384.0f) {
                const bool changed = saved_it == a.hud_positions.end() ||
                    std::fabs(out_x - saved_it->second.first) > 1.5f ||
                    std::fabs(out_y - saved_it->second.second) > 1.5f;
                if (changed) {
                    a.hud_positions[pos_key] = {out_x, out_y};
                    a.hud_positions_dirty = true;
                }
            }
        }
        end_window();
        ui.pop_id();
        rec_panel_id = 0;
    }
}
void record_ui(App& a) {
    a.ui_commands.clear(); recording = &a; rec_panel_id = 0; rec_widget_id = 0;
    rec_is_native = false; rec_is_hotkey = false; rec_bval = false;
    rec_expand_key.clear(); rec_button_cmd.clear(); rec_setting_key.clear(); rec_items_nul.clear();
    WidgetsV1 recorder{
        [](const char* text) { recording->ui_commands.push_back({UiCommand::text, text ? text : ""}); },
        [] { recording->ui_commands.push_back({UiCommand::separator, {}}); },
        [](const char* label) {
            const std::string key = rec_expand_key.empty() ? std::string(label ? label : "") : rec_expand_key;
            UiCommand c{UiCommand::header, label ? label : "", 0, rec_panel_id, 0, 0, rec_is_native};
            c.expand_key = key;
            recording->ui_commands.push_back(std::move(c));
            return recording->expanded.emplace(key, true).first->second;
        },
        [](char*, size_t) { recording->ui_commands.push_back({UiCommand::input, {}}); return recording->console_enter; },
        [](const char* label) {
            if (rec_is_hotkey) {
                recording->ui_commands.push_back({UiCommand::hotkey, label ? label : "", 0, rec_panel_id, rec_widget_id, BSX_LUA_UI_HOTKEY, rec_is_native});
                return false;
            }
            UiCommand c{UiCommand::button, label ? label : "", 0, rec_panel_id, rec_widget_id, BSX_LUA_UI_BUTTON, rec_is_native};
            c.command = rec_button_cmd;
            recording->ui_commands.push_back(std::move(c));
            return rec_panel_id == 0 && rec_button_cmd.empty() && recording->console_run;
        },
        [](const char* label, bool* value) {
            UiCommand c{UiCommand::checkbox, label ? label : "", 0, rec_panel_id, rec_widget_id, BSX_LUA_UI_CHECKBOX, rec_is_native, value && *value};
            c.command = rec_button_cmd;
            recording->ui_commands.push_back(std::move(c));
            return false;
        },
        [](const char* label, float* value, float lo, float hi) {
            recording->ui_commands.push_back({UiCommand::slider, label ? label : "", 0, rec_panel_id, rec_widget_id, BSX_LUA_UI_SLIDER, rec_is_native, false, value ? *value : lo, lo, hi});
            return false;
        },
        [](int id) { recording->ui_commands.push_back({UiCommand::push_id, {}, id, rec_panel_id, rec_widget_id, 0, rec_is_native}); },
        [] { recording->ui_commands.push_back({UiCommand::pop_id, {}, 0, rec_panel_id, rec_widget_id, 0, rec_is_native}); },
        [] { recording->ui_commands.push_back({UiCommand::same_line, {}, 0, rec_panel_id, rec_widget_id, 0, rec_is_native}); },
        [](float frac, const char* ov) {
            UiCommand c{UiCommand::progress, {}, 0, rec_panel_id, rec_widget_id, BSX_LUA_UI_PROGRESS, rec_is_native, false, frac};
            c.text_val = ov ? ov : "";
            recording->ui_commands.push_back(std::move(c));
        },
        [](const char* label, int* cur, const char* items_nul) {
            UiCommand c{UiCommand::combo, label ? label : "", 0, rec_panel_id, rec_widget_id, BSX_LUA_UI_COMBO, rec_is_native};
            c.ival = cur ? *cur : 0;
            if (!rec_items_nul.empty()) c.items_nul = rec_items_nul;
            else {
                const size_t sz = items_nul_size(items_nul);
                if (sz) c.items_nul.assign(items_nul, sz);
            }
            recording->ui_commands.push_back(std::move(c));
            return false;
        },
        [](const char* label, char* data, size_t) {
            UiCommand c{UiCommand::input_text, label ? label : "", 0, rec_panel_id, rec_widget_id, BSX_LUA_UI_INPUT_TEXT, rec_is_native};
            c.text_val = data ? data : "";
            c.command = rec_setting_key;
            recording->ui_commands.push_back(std::move(c));
            return false;
        },
        [](const char* label, bool default_open) {
            const std::string key = std::string(rec_is_native ? "ns:" : "s:") + std::to_string(rec_panel_id) + ":" + std::to_string(rec_widget_id);
            recording->ui_commands.push_back({UiCommand::section_header, label ? label : "", 0, rec_panel_id, rec_widget_id, BSX_LUA_UI_SECTION, rec_is_native, default_open});
            return recording->expanded.emplace(key, default_open).first->second;
        },
        [] { recording->ui_commands.push_back({UiCommand::section_end, {}, 0, rec_panel_id, rec_widget_id, BSX_LUA_UI_END_SECTION, rec_is_native}); },
        nullptr,
        nullptr,
        [](const char* label, float col[4]) {
            UiCommand c{UiCommand::color_picker, label ? label : "", 0, rec_panel_id, rec_widget_id, BSX_LUA_UI_COLOR_PICKER, rec_is_native};
            if (col) for (int ci = 0; ci < 4; ++ci) c.color[ci] = col[ci];
            recording->ui_commands.push_back(std::move(c));
            return false;
        },
        [](const char* str_id) {
            recording->ui_commands.push_back({UiCommand::begin_tab_bar, str_id ? str_id : "", 0, rec_panel_id, rec_widget_id, BSX_LUA_UI_TAB_BAR, rec_is_native});
            return true;
        },
        [] {
            recording->ui_commands.push_back({UiCommand::end_tab_bar, {}, 0, rec_panel_id, rec_widget_id, BSX_LUA_UI_END_TAB_BAR, rec_is_native});
        },
        [](const char* label) {
            recording->ui_commands.push_back({UiCommand::begin_tab_item, label ? label : "", 0, rec_panel_id, rec_widget_id, BSX_LUA_UI_TAB_ITEM, rec_is_native});
            return true;
        },
        [] {
            recording->ui_commands.push_back({UiCommand::end_tab_item, {}, 0, rec_panel_id, rec_widget_id, BSX_LUA_UI_END_TAB_ITEM, rec_is_native});
        }};
    recorder.tree_node = [](const char* label, bool default_open) {
        const std::string key = std::string("tr:") + std::to_string(rec_panel_id) + ":" + std::to_string(rec_widget_id);
        recording->ui_commands.push_back({UiCommand::tree_node, label ? label : "", 0, rec_panel_id, rec_widget_id, BSX_LUA_UI_TREE_NODE, rec_is_native, default_open});
        return recording->expanded.emplace(key, default_open).first->second;
    };
    recorder.tree_pop = [] {
        recording->ui_commands.push_back({UiCommand::tree_pop, {}, 0, rec_panel_id, rec_widget_id, BSX_LUA_UI_END_TREE_NODE, rec_is_native});
    };
    recorder.drag_float = [](const char* label, float* v, float speed, float vmin, float vmax) {
        UiCommand c{UiCommand::drag_float, label ? label : "", 0, rec_panel_id, rec_widget_id, BSX_LUA_UI_DRAG_FLOAT, rec_is_native, false, v ? *v : vmin, vmin, vmax};
        c.color[0] = speed;
        recording->ui_commands.push_back(std::move(c));
        return false;
    };
    recorder.multiline = [](const char* label, char* buf, size_t, float h) {
        UiCommand c{UiCommand::multiline, label ? label : "", 0, rec_panel_id, rec_widget_id, BSX_LUA_UI_MULTILINE, rec_is_native, false, h};
        c.text_val = buf ? buf : "";
        recording->ui_commands.push_back(std::move(c));
        return false;
    };
    recorder.begin_table = [](const char* str_id, int columns) {
        UiCommand c{UiCommand::begin_table, str_id ? str_id : "", 0, rec_panel_id, rec_widget_id, BSX_LUA_UI_BEGIN_TABLE, rec_is_native};
        c.ival = columns;
        recording->ui_commands.push_back(std::move(c));
        return true;
    };
    recorder.end_table = [] {
        recording->ui_commands.push_back({UiCommand::end_table, {}, 0, rec_panel_id, rec_widget_id, BSX_LUA_UI_END_TABLE, rec_is_native});
    };
    recorder.table_next_row = [] {
        recording->ui_commands.push_back({UiCommand::table_row, {}, 0, rec_panel_id, rec_widget_id, BSX_LUA_UI_TABLE_ROW, rec_is_native});
    };
    recorder.table_next_column = [] {
        recording->ui_commands.push_back({UiCommand::table_cell, {}, 0, rec_panel_id, rec_widget_id, BSX_LUA_UI_TABLE_CELL, rec_is_native});
        return true;
    };
    recorder.table_setup_column = [](const char* label) {
        recording->ui_commands.push_back({UiCommand::table_setup_column, label ? label : ""});
    };
    recorder.table_headers_row = [] {
        recording->ui_commands.push_back({UiCommand::table_headers_row, {}});
    };
    recorder.colored_text = [](const char* text, const float col[4]) {
        UiCommand c{UiCommand::colored_text, text ? text : "", 0, rec_panel_id, rec_widget_id, BSX_LUA_UI_COLORED_TEXT, rec_is_native};
        if (col) for (int ci = 0; ci < 4; ++ci) c.color[ci] = col[ci];
        recording->ui_commands.push_back(std::move(c));
    };
    recorder.set_next_item_width = [](float w) {
        UiCommand c{UiCommand::set_next_item_width, {}, 0, 0, 0, 0, false, false, w};
        recording->ui_commands.push_back(std::move(c));
    };
    recorder.push_style_color = [](int idx, const float col[4]) {
        UiCommand c{UiCommand::push_style_color, {}, idx};
        if (col) for (int ci = 0; ci < 4; ++ci) c.color[ci] = col[ci];
        recording->ui_commands.push_back(std::move(c));
    };
    recorder.pop_style_color = [](int count) {
        recording->ui_commands.push_back({UiCommand::pop_style_color, {}, count});
    };
    recorder.input_text_live = [](const char* label, char* data, size_t) {
        UiCommand c{UiCommand::input_text, label ? label : "", 0, rec_panel_id, rec_widget_id, BSX_LUA_UI_INPUT_TEXT, rec_is_native, true};
        c.text_val = data ? data : "";
        c.command = rec_setting_key;
        recording->ui_commands.push_back(std::move(c));
        return false;
    };
    recorder.begin_combo = [](const char* label, const char* preview) {
        UiCommand c{UiCommand::begin_combo, label ? label : "", 0, rec_panel_id, rec_widget_id, BSX_LUA_UI_LISTBOX, rec_is_native};
        c.text_val = preview ? preview : "";
        recording->ui_commands.push_back(std::move(c));
        return true;
    };
    recorder.end_combo = [] {
        recording->ui_commands.push_back({UiCommand::end_combo, {}, 0, rec_panel_id, rec_widget_id, BSX_LUA_UI_LISTBOX, rec_is_native});
    };
    if (a.structured_ui) {
        recorder.begin_child = [](const char* str_id, float w, float h, bool border) {
            UiCommand c{UiCommand::begin_child, str_id ? str_id : "", 0, rec_panel_id, rec_widget_id, BSX_LUA_UI_BEGIN_CHILD, rec_is_native, border, w, h};
            recording->ui_commands.push_back(std::move(c));
            return true;
        };
        recorder.end_child = [] {
            recording->ui_commands.push_back({UiCommand::end_child, {}, 0, rec_panel_id, rec_widget_id, BSX_LUA_UI_END_CHILD, rec_is_native});
        };
        recorder.selectable = [](const char* label, bool selected) {
            UiCommand c{UiCommand::selectable, label ? label : "", 0, rec_panel_id, rec_widget_id, 0, rec_is_native, selected};
            c.command = rec_button_cmd;
            recording->ui_commands.push_back(std::move(c));
            return false;
        };
    }
    contents(a, recorder); a.console_enter = false; a.console_run = false;
    rec_panel_id = 0; rec_widget_id = 0; rec_is_native = false; rec_is_hotkey = false; rec_bval = false;
    rec_expand_key.clear(); rec_button_cmd.clear(); rec_items_nul.clear(); recording = nullptr;
}
void replay_ui(App& a, const WidgetsV1& ui) {
    poll_active_hotkey_capture(a, ui);
    struct UiScope {
        enum Kind { Section, TabBar, TabItem, Tree, Table, Child, Combo } kind = Section;
        bool begun = false;
        bool need_pop = false;
        int pushed_colors = 0;
    };
    bool header_visible = true;
    int pushed_colors = 0;
    std::vector<UiScope> scopes;
    const auto all_visible = [&]() noexcept {
        if (!header_visible) return false;
        for (const auto& sc : scopes) {
            if (!sc.begun) return false;
        }
        return true;
    };
    const auto pop_one = [&](const UiScope& sc) {
        if (sc.pushed_colors > 0 && ui.pop_style_color) ui.pop_style_color(sc.pushed_colors);
        switch (sc.kind) {
        case UiScope::Section:
            if (ui.section_end) ui.section_end();
            break;
        case UiScope::TabItem:
            if (sc.need_pop && ui.end_tab_item) ui.end_tab_item();
            break;
        case UiScope::TabBar:
            if (sc.need_pop && ui.end_tab_bar) ui.end_tab_bar();
            break;
        case UiScope::Tree:
            if (sc.need_pop && ui.tree_pop) ui.tree_pop();
            break;
        case UiScope::Table:
            if (sc.need_pop && ui.end_table) ui.end_table();
            break;
        case UiScope::Child:
            if (sc.need_pop && ui.end_child) ui.end_child();
            break;
        case UiScope::Combo:
            if (sc.need_pop && ui.end_combo) ui.end_combo();
            break;
        }
    };
    const auto close_trailing_items = [&]() {
        for (size_t k = scopes.size(); k > 0; --k) {
            if (scopes[k - 1].kind == UiScope::TabBar) return;
            if (scopes[k - 1].kind == UiScope::TabItem) {
                while (scopes.size() >= k) {
                    pop_one(scopes.back());
                    scopes.pop_back();
                }
                return;
            }
        }
    };
    const auto unwind_kind = [&](UiScope::Kind target_kind) {
        for (size_t k = scopes.size(); k > 0; --k) {
            if (scopes[k - 1].kind == target_kind) {
                while (scopes.size() >= k) {
                    pop_one(scopes.back());
                    scopes.pop_back();
                }
                return;
            }
        }
    };
    const auto unwind_non_child = [&]() {
        while (!scopes.empty() && scopes.back().kind != UiScope::Child) {
            pop_one(scopes.back());
            scopes.pop_back();
        }
    };
    const auto current_table_begun = [&]() noexcept {
        for (auto it = scopes.rbegin(); it != scopes.rend(); ++it) {
            if (it->kind == UiScope::Table) return it->begun;
        }
        return false;
    };
    for (auto& cmd : a.ui_commands) {
        if (cmd.kind == UiCommand::push_id) { ui.push_id(cmd.id); continue; }
        if (cmd.kind == UiCommand::pop_id) { ui.pop_id(); continue; }
        if (cmd.kind == UiCommand::header) {
            unwind_non_child();
            header_visible = ui.header(cmd.label.c_str());
            const std::string key = !cmd.expand_key.empty() ? cmd.expand_key
                : (cmd.panel_id ? (std::string(cmd.is_native ? "np:" : "p:") + std::to_string(cmd.panel_id)) : cmd.label);
            a.expanded[key] = header_visible;
            continue;
        }
        if (cmd.kind == UiCommand::reset_header) {
            unwind_non_child();
            header_visible = true;
            continue;
        }
        if (cmd.kind == UiCommand::begin_child) {
            const bool parent_ok = all_visible();
            bool need_pop = false, vis = parent_ok;
            if (parent_ok && ui.begin_child) {
                vis = ui.begin_child(cmd.label.c_str(), cmd.fval, cmd.fmin, cmd.bval);
                need_pop = true;
            }
            scopes.push_back({UiScope::Child, vis, need_pop});
            continue;
        }
        if (cmd.kind == UiCommand::end_child) {
            unwind_kind(UiScope::Child);
            continue;
        }
        if (cmd.kind == UiCommand::begin_combo) {
            const bool parent_ok = all_visible();
            const bool begun = (parent_ok && ui.begin_combo) ? ui.begin_combo(cmd.label.c_str(), cmd.text_val.c_str()) : false;
            scopes.push_back({UiScope::Combo, parent_ok && begun, begun});
            continue;
        }
        if (cmd.kind == UiCommand::end_combo) {
            unwind_kind(UiScope::Combo);
            continue;
        }
        if (cmd.kind == UiCommand::begin_tab_bar) {
            const bool parent_ok = all_visible();
            const bool begun = (parent_ok && ui.begin_tab_bar) ? ui.begin_tab_bar(cmd.label.c_str()) : false;
            scopes.push_back({UiScope::TabBar, parent_ok && begun, begun});
            continue;
        }
        if (cmd.kind == UiCommand::begin_tab_item) {
            close_trailing_items();
            const bool in_open_bar = !scopes.empty() && scopes.back().kind == UiScope::TabBar && all_visible();
            const bool begun = (in_open_bar && ui.begin_tab_item) ? ui.begin_tab_item(cmd.label.c_str()) : false;
            scopes.push_back({UiScope::TabItem, in_open_bar && begun, begun});
            continue;
        }
        if (cmd.kind == UiCommand::end_tab_item) {
            close_trailing_items();
            continue;
        }
        if (cmd.kind == UiCommand::end_tab_bar) {
            close_trailing_items();
            unwind_kind(UiScope::TabBar);
            continue;
        }
        if (cmd.kind == UiCommand::tree_node) {
            const bool parent_ok = all_visible();
            bool open = false, need_pop = false;
            if (parent_ok) {
                if (ui.tree_node) {
                    open = ui.tree_node(cmd.label.c_str(), cmd.bval);
                    need_pop = open;
                } else {
                    open = ui.collapsing_header ? ui.collapsing_header(cmd.label.c_str(), cmd.bval) : ui.header(cmd.label.c_str());
                }
            }
            const std::string key = std::string("tr:") + std::to_string(cmd.panel_id) + ":" + std::to_string(cmd.widget_id);
            a.expanded[key] = open;
            scopes.push_back({UiScope::Tree, parent_ok && open, need_pop});
            continue;
        }
        if (cmd.kind == UiCommand::tree_pop) {
            unwind_kind(UiScope::Tree);
            continue;
        }
        if (cmd.kind == UiCommand::begin_table) {
            const bool parent_ok = all_visible();
            const bool begun = (parent_ok && ui.begin_table) ? ui.begin_table(cmd.label.c_str(), cmd.ival) : false;
            scopes.push_back({UiScope::Table, parent_ok && begun, begun});
            continue;
        }
        if (cmd.kind == UiCommand::table_setup_column) {
            if (current_table_begun() && ui.table_setup_column) ui.table_setup_column(cmd.label.c_str());
            continue;
        }
        if (cmd.kind == UiCommand::table_headers_row) {
            if (current_table_begun() && ui.table_headers_row) ui.table_headers_row();
            continue;
        }
        if (cmd.kind == UiCommand::table_row) {
            if (current_table_begun() && ui.table_next_row) ui.table_next_row();
            continue;
        }
        if (cmd.kind == UiCommand::table_cell) {
            if (current_table_begun() && ui.table_next_column) (void)ui.table_next_column();
            continue;
        }
        if (cmd.kind == UiCommand::end_table) {
            unwind_kind(UiScope::Table);
            continue;
        }
        if (cmd.kind == UiCommand::section_header) {
            if (!scopes.empty() && scopes.back().kind == UiScope::Section) {
                pop_one(scopes.back());
                scopes.pop_back();
            }
            const bool parent_ok = all_visible();
            const bool open = parent_ok
                ? (ui.collapsing_header ? ui.collapsing_header(cmd.label.c_str(), cmd.bval) : ui.header(cmd.label.c_str()))
                : false;
            scopes.push_back({UiScope::Section, parent_ok && open, false});
            const std::string key = std::string(cmd.is_native ? "ns:" : "s:") + std::to_string(cmd.panel_id) + ":" + std::to_string(cmd.widget_id);
            a.expanded[key] = open;
            continue;
        }
        if (cmd.kind == UiCommand::section_end) {
            unwind_kind(UiScope::Section);
            continue;
        }
        if (!all_visible()) continue;
        switch (cmd.kind) {
        case UiCommand::text: ui.text(cmd.label.c_str()); break;
        case UiCommand::colored_text:
            if (ui.colored_text) ui.colored_text(cmd.label.c_str(), cmd.color);
            else ui.text(cmd.label.c_str());
            break;
        case UiCommand::tooltip:
            if (ui.is_item_hovered && ui.begin_tooltip && ui.end_tooltip && ui.is_item_hovered()) {
                if (ui.begin_tooltip()) {
                    ui.text(cmd.label.c_str());
                    ui.end_tooltip();
                }
            }
            break;
        case UiCommand::separator: ui.separator(); break;
        case UiCommand::same_line: if (ui.same_line) ui.same_line(); break;
        case UiCommand::set_next_item_width:
            if (ui.set_next_item_width) ui.set_next_item_width(cmd.fval);
            break;
        case UiCommand::push_style_color:
            if (ui.push_style_color && ui.pop_style_color) {
                ui.push_style_color(cmd.id, cmd.color);
                auto& slot = scopes.empty() ? pushed_colors : scopes.back().pushed_colors;
                ++slot;
            }
            break;
        case UiCommand::pop_style_color: {
            auto& slot = scopes.empty() ? pushed_colors : scopes.back().pushed_colors;
            const int cnt = (std::min)(slot, (std::max)(1, cmd.id));
            if (cnt > 0 && ui.pop_style_color) {
                ui.pop_style_color(cnt);
                slot -= cnt;
            }
            break;
        }
        case UiCommand::progress:
            if (ui.progress) ui.progress(cmd.fval, cmd.text_val.c_str());
            else ui.text(cmd.text_val.empty() ? tr(a.locale.display_index, StrId::WidgetProgress) : cmd.text_val.c_str());
            break;
        case UiCommand::input:
            a.console_enter |= ui.console_input
                ? ui.console_input(a.input, sizeof a.input, console_history_callback, &a)
                : ui.input(a.input, sizeof a.input);
            break;
        case UiCommand::selectable: {
            const bool clicked = ui.selectable ? ui.selectable(cmd.label.c_str(), cmd.bval)
                                               : ui.button(cmd.label.c_str());
            if (clicked && !cmd.command.empty()) handle_overlay_command(a, cmd.command);
            break;
        }
        case UiCommand::button:
            if (ui.button(cmd.label.c_str())) {
                if (!cmd.command.empty()) handle_overlay_command(a, cmd.command);
                else if (cmd.panel_id == 0) a.console_run = true;
                else queue_retained_action(a, cmd.is_native, cmd.panel_id, cmd.widget_id, RetainedKind::Button, false, 0.0f);
            }
            break;
        case UiCommand::hotkey:
            if (ui.button(cmd.label.c_str())) {
                start_widget_hotkey_capture(a, cmd.is_native, cmd.panel_id, cmd.widget_id);
            }
            break;
        case UiCommand::checkbox: {
            bool v = cmd.bval;
            if (ui.checkbox(cmd.label.c_str(), &v)) {
                cmd.bval = v;
                if (cmd.panel_id == 0 && !cmd.command.empty()) {
                    handle_overlay_command(a, cmd.command);
                } else if (cmd.panel_id) {
                    queue_retained_action(a, cmd.is_native, cmd.panel_id, cmd.widget_id, RetainedKind::Checkbox, v, 0.0f);
                }
            }
            break;
        }
        case UiCommand::slider: {
            float v = cmd.fval;
            if (ui.slider(cmd.label.c_str(), &v, cmd.fmin, cmd.fmax)) {
                cmd.fval = v;
                if (cmd.panel_id)
                    queue_retained_action(a, cmd.is_native, cmd.panel_id, cmd.widget_id, RetainedKind::Slider, false, v);
            }
            break;
        }
        case UiCommand::drag_float: {
            float v = cmd.fval;
            const float speed = cmd.color[0] > 0.0f ? cmd.color[0] : 0.1f;
            const bool chg = ui.drag_float ? ui.drag_float(cmd.label.c_str(), &v, speed, cmd.fmin, cmd.fmax)
                                           : ui.slider(cmd.label.c_str(), &v, cmd.fmin, cmd.fmax);
            if (chg) {
                cmd.fval = v;
                if (cmd.panel_id)
                    queue_retained_action(a, cmd.is_native, cmd.panel_id, cmd.widget_id, RetainedKind::DragFloat, false, v);
            }
            break;
        }
        case UiCommand::combo: {
            int v = cmd.ival;
            if (!cmd.items_nul.empty() && ui.combo && ui.combo(cmd.label.c_str(), &v, cmd.items_nul.data())) {
                cmd.ival = v;
                if (cmd.panel_id)
                    queue_retained_action(a, cmd.is_native, cmd.panel_id, cmd.widget_id, RetainedKind::Combo, false, 0.0f, v);
            }
            break;
        }
        case UiCommand::input_text: {
            if (cmd.command.rfind("__lb_flt:", 0) == 0) {
                const auto sep = cmd.command.find(':', 9);
                if (sep != std::string::npos) {
                    try {
                        const uint64_t pid = std::stoull(cmd.command.substr(9, sep - 9));
                        const uint64_t wid = std::stoull(cmd.command.substr(sep + 1));
                        auto& fbuf = a.listbox_filters[std::make_pair(pid, wid)];
                        if (cmd.bval && ui.input_text_live) (void)ui.input_text_live(cmd.label.c_str(), fbuf.data(), fbuf.size());
                        else if (ui.input_text) (void)ui.input_text(cmd.label.c_str(), fbuf.data(), fbuf.size());
                    } catch (...) {}
                }
                break;
            }
            if (cmd.panel_id == 0 && !cmd.command.empty()) {
                if (cmd.command == "__mods_filter") {
                    if (ui.input_text) (void)ui.input_text(cmd.label.c_str(), a.mods_filter, sizeof a.mods_filter);
                } else {
                    auto& buf = a.settings_inputs[cmd.command];
                    if (ui.input_text) (void)ui.input_text(cmd.label.c_str(), buf.data(), buf.size());
                }
                break;
            }
            const uint64_t keyed_panel = cmd.is_native ? (cmd.panel_id | (1ULL << 63)) : cmd.panel_id;
            auto& buf = a.widget_inputs[std::make_pair(keyed_panel, cmd.widget_id)];
            const bool live = cmd.bval && (ui.input_text_live != nullptr);
            const std::string before(buf.data());
            const bool chg = live
                ? ui.input_text_live(cmd.label.c_str(), buf.data(), buf.size())
                : (ui.input_text && ui.input_text(cmd.label.c_str(), buf.data(), buf.size()));
            if (chg && (!live || before != buf.data()) && cmd.panel_id) {
                a.widget_inputs_synced[std::make_pair(keyed_panel, cmd.widget_id)] = buf.data();
                queue_retained_action(a, cmd.is_native, cmd.panel_id, cmd.widget_id, RetainedKind::InputText,
                                      false, 0.0f, 0, buf.data());
            }
            break;
        }
        case UiCommand::multiline: {
            const uint64_t keyed_panel = cmd.is_native ? (cmd.panel_id | (1ULL << 63)) : cmd.panel_id;
            auto& buf = a.widget_inputs[std::make_pair(keyed_panel, cmd.widget_id)];
            const float h = cmd.fval >= 24.0f ? cmd.fval : 96.0f;
            const bool chg = ui.multiline
                ? ui.multiline(cmd.label.c_str(), buf.data(), buf.size(), h)
                : (ui.input_text && ui.input_text(cmd.label.c_str(), buf.data(), buf.size()));
            if (chg && cmd.panel_id) {
                a.widget_inputs_synced[std::make_pair(keyed_panel, cmd.widget_id)] = buf.data();
                queue_retained_action(a, cmd.is_native, cmd.panel_id, cmd.widget_id, RetainedKind::Multiline,
                                      false, 0.0f, 0, buf.data());
            }
            break;
        }
        case UiCommand::color_picker:
            if (ui.color_edit4 && ui.color_edit4(cmd.label.c_str(), cmd.color)) {
                if (cmd.panel_id) {
                    queue_retained_action(a, cmd.is_native, cmd.panel_id, cmd.widget_id,
                                          RetainedKind::ColorPicker, false, 0.0f, 0, nullptr, cmd.color);
                }
            }
            break;
        default: break;
        }
    }
    while (!scopes.empty()) {
        pop_one(scopes.back());
        scopes.pop_back();
    }
    if (pushed_colors > 0 && ui.pop_style_color) {
        ui.pop_style_color(pushed_colors);
    }
}
void draw_toasts(App& a,
                 bool (*begin_toast)(const char* id, float alpha, float right_x, float y, float* out_h),
                 void (*text_line)(uint32_t level, const char* text),
                 void (*end_toast)(),
                 float viewport_w) {
    if (!begin_toast || !text_line || !end_toast || a.model.toasts.empty()) return;
    const float right_x = viewport_w > 48.0f ? viewport_w - 24.0f : 24.0f;
    float cur_y = 24.0f;
    for (const auto& t : a.model.toasts) {
        float alpha = 0.90f;
        if (t.remaining_ms < 500u) {
            alpha = 0.90f * (static_cast<float>(t.remaining_ms) / 500.0f);
            if (alpha < 0.05f) alpha = 0.05f;
        }
        const char* tag = t.level == BSX_LUA_TOAST_OK ? "[OK] "
            : (t.level == BSX_LUA_TOAST_WARN ? "[!] " : "[i] ");
        std::string msg = std::string(tag) + safe_label(t.text);
        if (t.owner[0] != '\0') msg += " [" + safe_label(t.owner) + "]";
        const std::string id = "##bsx_toast_" + std::to_string(t.toast_id);
        float h = 0.0f;
        if (begin_toast(id.c_str(), alpha, right_x, cur_y, &h)) {
            text_line(t.level, msg.c_str());
        }
        end_toast();
        cur_y += (h > 4.0f ? h : 34.0f) + 8.0f;
    }
}
void draw_script_primitives(const App& a, const ForegroundDrawApi& fg) {
    if (a.model.draws.empty()) return;
    for (const auto& d : a.model.draws) {
        switch (d.kind) {
        case BSX_LUA_DRAW_LINE:
            if (fg.line) fg.line(d.x1, d.y1, d.x2, d.y2, d.color, d.thickness > 0.0f ? d.thickness : 1.0f);
            break;
        case BSX_LUA_DRAW_RECT:
            if (fg.rect) fg.rect(d.x1, d.y1, d.x2, d.y2, d.color, d.filled != 0, d.thickness > 0.0f ? d.thickness : 1.0f);
            break;
        case BSX_LUA_DRAW_CIRCLE:
            if (fg.circle) fg.circle(d.x1, d.y1, d.radius, d.color, d.filled != 0, d.thickness > 0.0f ? d.thickness : 1.0f);
            break;
        case BSX_LUA_DRAW_TEXT:
            if (d.text[0]) {
                const float scale = (d.font_scale > 0.0f) ? d.font_scale : 1.0f;
                if (fg.text_styled) fg.text_styled(d.x1, d.y1, d.color, scale, d.font_id, d.text_style, d.text);
                else if (fg.text_scaled) fg.text_scaled(d.x1, d.y1, d.color, scale, d.text);
                else if (fg.text) fg.text(d.x1, d.y1, d.color, d.text);
            }
            break;
        case BSX_LUA_DRAW_TRIANGLE:
            if (fg.triangle) {
                fg.triangle(d.x1, d.y1, d.x2, d.y2, d.x3, d.y3, d.color, d.filled != 0,
                            d.thickness > 0.0f ? d.thickness : 1.0f);
            }
            break;
        case BSX_LUA_DRAW_IMAGE:
            if (fg.image && d.texture_id) {
                fg.image(d.texture_id, d.x1, d.y1, d.x2, d.y2, d.color);
            }
            break;
        default: break;
        }
    }
}
namespace {
void native_ui_defer_callback(void* user) {
    auto* a = static_cast<App*>(user);
    if (a && !a->off) a->native_ui.dispatch_pending();
}
}
void App::init_native_ui() {
    if (!api.defer || !api.self) {
        native_ui.set_defer(nullptr, nullptr);
        return;
    }
    native_ui.set_defer([](void* user) noexcept {
        auto* a = static_cast<App*>(user);
        if (a && !a->off && a->api.defer && a->api.self) {
            return a->api.defer(a->api.self, native_ui_defer_callback, a) == BSX_OK;
        }
        return false;
    }, this);
}
}
