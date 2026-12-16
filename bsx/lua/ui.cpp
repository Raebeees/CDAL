// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "host_internal.hpp"
#include <windows.h>
#include <objbase.h>
#include <wincodec.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace bsx::lua {
namespace {
constexpr std::size_t ui_max_panels_per_script = 4;
constexpr std::size_t ui_max_panels_per_script_v9 = 8;
constexpr std::size_t ui_max_text_bytes = 127;
constexpr std::size_t ui_max_overflow_text_bytes = 512;
constexpr std::size_t ui_max_overflow_items_bytes = 2048;
constexpr std::size_t ui_max_category_bytes = 63;
constexpr std::size_t ui_action_queue_limit = 64;
constexpr char ui_list_sep = '\x1F';

struct UiPanelRef {
    Script* script = nullptr;
    uint64_t generation = 0;
    uint64_t panel_id = 0;
};

struct CleanText {
    char data[128]{};
    std::size_t len = 0;
    std::string_view view() const noexcept { return {data, len}; }
};

struct CleanLongText {
    char data[ui_max_overflow_text_bytes + 1]{};
    std::size_t len = 0;
    char prefix[128]{};
    std::size_t prefix_len = 0;
    bool needs_overflow = false;
};

struct CleanItems {
    char data[BSX_LUA_UI_MAX_ITEMS]{};
    std::size_t len = 0;
    char all_data[ui_max_overflow_items_bytes + 1]{};
    std::size_t all_len = 0;
    int32_t count = 0;
    bool needs_overflow = false;
};

Script& self(lua_State* L) {
    void* ud = nullptr;
    lua_getallocf(L, &ud);
    return *static_cast<Script*>(ud);
}

template <std::size_t N>
void copy_cstr(char (&dst)[N], std::string_view src) noexcept {
    const auto n = (std::min)(src.size(), N - 1);
    if (n) std::memcpy(dst, src.data(), n);
    dst[n] = 0;
}

template <typename DstT, typename ExtraFn>
size_t snapshot_draws_filtered(void* context, DstT* out, size_t capacity, ExtraFn&& fill_extra) {
    try {
        if (!context) return 0;
        auto& r = *static_cast<Runtime*>(context);
        std::lock_guard<std::mutex> lock(r.ui_mutex);
        std::size_t active = 0;
        for (const auto& src : r.ui_draws_published) {
            if (src.script && src.script->paused.load(std::memory_order_relaxed)) continue;
            if (out && active < capacity) {
                auto& dst = out[active];
                std::memset(&dst, 0, sizeof(dst));
                dst.kind = src.kind;
                dst.color = src.color;
                dst.filled = src.filled ? 1 : 0;
                dst.x1 = src.x1;
                dst.y1 = src.y1;
                dst.x2 = src.x2;
                dst.y2 = src.y2;
                dst.radius = src.radius;
                dst.thickness = src.thickness;
                copy_cstr(dst.owner, src.owner);
                copy_cstr(dst.text, src.text);
                fill_extra(src, dst);
            }
            ++active;
        }
        return active;
    } catch (...) { return 0; }
}

CleanText clean_ui_string(lua_State* L, int idx, std::size_t max_len, bool nonempty) {
    std::size_t len = 0;
    const char* raw = luaL_checklstring(L, idx, &len);
    if (nonempty && len == 0) luaL_error(L, "UI label must be nonempty");
    if (len > max_len) luaL_error(L, "UI string exceeds %zu bytes", max_len);
    if (len && std::memchr(raw, 0, len)) luaL_error(L, "UI string cannot contain NUL");
    CleanText out;
    out.len = len;
    for (std::size_t i = 0; i < len; ++i) {
        out.data[i] = static_cast<unsigned char>(raw[i]) < 32 ? ' ' : raw[i];
    }
    out.data[len] = 0;
    return out;
}

CleanText clean_ui_multiline_string(lua_State* L, int idx, std::size_t max_len) {
    std::size_t len = 0;
    const char* raw = luaL_checklstring(L, idx, &len);
    if (len > max_len) luaL_error(L, "UI string exceeds %zu bytes", max_len);
    if (len && std::memchr(raw, 0, len)) luaL_error(L, "UI string cannot contain NUL");
    CleanText out;
    std::size_t dst = 0;
    for (std::size_t i = 0; i < len; ++i) {
        const unsigned char ch = static_cast<unsigned char>(raw[i]);
        if (ch == '\r') continue;
        if (ch == '\n' || ch == '\t' || ch >= 32) {
            out.data[dst++] = static_cast<char>(ch);
        } else {
            out.data[dst++] = ' ';
        }
    }
    out.len = dst;
    out.data[dst] = 0;
    return out;
}

std::size_t utf8_clamp_len(const char* data, std::size_t len, std::size_t max_bytes) noexcept {
    if (len <= max_bytes) return len;
    std::size_t n = max_bytes;
    while (n > 0 && (static_cast<unsigned char>(data[n]) & 0xC0u) == 0x80u) --n;
    return n;
}

CleanLongText clean_ui_long_string(lua_State* L, int idx, std::size_t max_len, bool nonempty, bool keep_newlines) {
    std::size_t len = 0;
    const char* raw = luaL_checklstring(L, idx, &len);
    if (nonempty && len == 0) luaL_error(L, "UI label must be nonempty");
    if (len > max_len) luaL_error(L, "UI string exceeds %zu bytes", max_len);
    if (len && std::memchr(raw, 0, len)) luaL_error(L, "UI string cannot contain NUL");
    CleanLongText out;
    std::size_t dst = 0;
    bool has_nl = false;
    for (std::size_t i = 0; i < len; ++i) {
        const unsigned char ch = static_cast<unsigned char>(raw[i]);
        if (keep_newlines) {
            if (ch == '\r') continue;
            if (ch == '\n') { out.data[dst++] = '\n'; has_nl = true; }
            else if (ch >= 32) out.data[dst++] = static_cast<char>(ch);
            else out.data[dst++] = ' ';
        } else {
            out.data[dst++] = ch < 32 ? ' ' : static_cast<char>(ch);
        }
    }
    out.len = dst;
    out.data[dst] = 0;
    if (nonempty && out.len == 0) luaL_error(L, "UI label must be nonempty");

    const std::size_t p_len = utf8_clamp_len(out.data, out.len, ui_max_text_bytes);
    out.prefix_len = p_len;
    for (std::size_t i = 0; i < p_len; ++i) {
        const unsigned char ch = static_cast<unsigned char>(out.data[i]);
        out.prefix[i] = ch < 32 ? ' ' : static_cast<char>(ch);
    }
    out.prefix[p_len] = 0;
    out.needs_overflow = (out.len > ui_max_text_bytes) || (keep_newlines && has_nl);
    return out;
}

CleanItems clean_ui_table_headers(lua_State* L, int idx, int32_t max_cols) {
    luaL_checktype(L, idx, LUA_TTABLE);
    const std::size_t n = lua_objlen(L, idx);
    if (n > static_cast<std::size_t>(max_cols))
        luaL_error(L, "table headers exceed column count (%d)", max_cols);
    CleanItems out;
    bool prefix_full = false;
    for (std::size_t i = 1; i <= n; ++i) {
        lua_rawgeti(L, idx, static_cast<int>(i));
        if (lua_type(L, -1) != LUA_TSTRING) {
            lua_pop(L, 1);
            luaL_error(L, "table headers must be strings");
        }
        std::size_t hlen = 0;
        const char* raw = lua_tolstring(L, -1, &hlen);
        if (hlen > ui_max_text_bytes || (hlen && std::memchr(raw, 0, hlen))) {
            lua_pop(L, 1);
            luaL_error(L, "table header exceeds 127 bytes or contains NUL");
        }
        if (hlen == 0) {
            raw = " ";
            hlen = 1;
        }
        if (out.all_len + hlen + 2 > ui_max_overflow_items_bytes) {
            lua_pop(L, 1);
            luaL_error(L, "table headers exceed %zu bytes", ui_max_overflow_items_bytes - 2);
        }
        for (std::size_t j = 0; j < hlen; ++j) {
            out.all_data[out.all_len + j] = static_cast<unsigned char>(raw[j]) < 32 ? ' ' : raw[j];
        }
        out.all_data[out.all_len + hlen] = 0;
        if (!prefix_full && out.len + hlen + 2 <= BSX_LUA_UI_MAX_ITEMS) {
            std::memcpy(out.data + out.len, out.all_data + out.all_len, hlen + 1);
            out.len += hlen + 1;
        } else {
            prefix_full = true;
            out.needs_overflow = true;
        }
        out.all_len += hlen + 1;
        ++out.count;
        lua_pop(L, 1);
    }
    out.data[out.len] = 0;
    out.all_data[out.all_len] = 0;
    return out;
}

CleanItems clean_ui_items(lua_State* L, int idx) {
    luaL_checktype(L, idx, LUA_TTABLE);
    const std::size_t n = lua_objlen(L, idx);
    if (n == 0 || n > 64) luaL_error(L, "combo requires 1..64 items");
    CleanItems out;
    bool prefix_full = false;
    for (std::size_t i = 1; i <= n; ++i) {
        lua_rawgeti(L, idx, static_cast<int>(i));
        if (lua_type(L, -1) != LUA_TSTRING) {
            lua_pop(L, 1);
            luaL_error(L, "combo items must be strings");
        }
        std::size_t ilen = 0;
        const char* raw = lua_tolstring(L, -1, &ilen);
        if (ilen == 0 || ilen > ui_max_text_bytes || std::memchr(raw, 0, ilen)) {
            lua_pop(L, 1);
            luaL_error(L, "combo item must be nonempty, NUL-free and <= 127 bytes");
        }
        if (out.all_len + ilen + 2 > ui_max_overflow_items_bytes) {
            lua_pop(L, 1);
            luaL_error(L, "combo items exceed %zu bytes", ui_max_overflow_items_bytes - 2);
        }
        for (std::size_t j = 0; j < ilen; ++j) {
            out.all_data[out.all_len + j] = static_cast<unsigned char>(raw[j]) < 32 ? ' ' : raw[j];
        }
        out.all_data[out.all_len + ilen] = 0;
        if (!prefix_full && out.len + ilen + 2 <= BSX_LUA_UI_MAX_ITEMS) {
            std::memcpy(out.data + out.len, out.all_data + out.all_len, ilen + 1);
            out.len += ilen + 1;
        } else {
            prefix_full = true;
            out.needs_overflow = true;
        }
        out.all_len += ilen + 1;
        ++out.count;
        lua_pop(L, 1);
    }
    out.data[out.len] = 0;
    out.all_data[out.all_len] = 0;
    return out;
}

std::string_view combo_item_at(std::string_view items_nul, int32_t target) noexcept {
    if (target < 0) return {};
    std::size_t pos = 0;
    int32_t idx = 0;
    while (pos < items_nul.size()) {
        const std::size_t end = items_nul.find('\0', pos);
        if (end == std::string_view::npos || end == pos) break;
        if (idx == target) return items_nul.substr(pos, end - pos);
        pos = end + 1;
        ++idx;
    }
    return {};
}

void split_listbox_entry(std::string_view entry, std::string_view& label_out, std::string_view& cat_out) noexcept {
    const auto sep = entry.find(ui_list_sep);
    if (sep == std::string_view::npos) {
        cat_out = {};
        label_out = entry;
    } else {
        cat_out = entry.substr(0, sep);
        label_out = entry.substr(sep + 1);
    }
}

int parse_style_color_target(std::string_view name) noexcept {
    if (name == "text") return BSX_LUA_UI_COLOR_TEXT;
    if (name == "button") return BSX_LUA_UI_COLOR_BUTTON;
    if (name == "child_bg") return BSX_LUA_UI_COLOR_CHILD_BG;
    if (name == "frame_bg") return BSX_LUA_UI_COLOR_FRAME_BG;
    if (name == "header") return BSX_LUA_UI_COLOR_HEADER;
    if (name == "text_disabled") return BSX_LUA_UI_COLOR_TEXT_DISABLED;
    if (name == "button_hovered") return BSX_LUA_UI_COLOR_BUTTON_HOVERED;
    if (name == "button_active") return BSX_LUA_UI_COLOR_BUTTON_ACTIVE;
    if (name == "header_hovered") return BSX_LUA_UI_COLOR_HEADER_HOVERED;
    if (name == "header_active") return BSX_LUA_UI_COLOR_HEADER_ACTIVE;
    if (name == "border") return BSX_LUA_UI_COLOR_BORDER;
    return -1;
}

UiPanelRef* check_panel_ref(lua_State* L) {
    return static_cast<UiPanelRef*>(luaL_checkudata(L, 1, "bsx.ui_panel"));
}

Runtime::UiPanel* find_panel_locked(Runtime& r, const UiPanelRef& ref) {
    if (!ref.script || ref.script->stopping || ref.script->generation != ref.generation) return nullptr;
    for (auto& p : r.ui_panels) {
        if (p.panel_id == ref.panel_id && p.script == ref.script && p.generation == ref.generation)
            return &p;
    }
    return nullptr;
}

void unref_callbacks(lua_State* L, const std::vector<int>& refs) {
    if (!L) return;
    for (int ref : refs) {
        if (ref != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, ref);
    }
}

void unref_callbacks_pod(lua_State* L, const int* refs, std::size_t count) {
    if (!L || !refs) return;
    for (std::size_t i = 0; i < count; ++i) {
        if (refs[i] != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, refs[i]);
    }
}

struct NewWidgetSpec {
    uint32_t kind = BSX_LUA_UI_TEXT;
    bool bool_value = false;
    float float_value = 0.0f, min_value = 0.0f, max_value = 1.0f;
    int32_t int_value = 0;
    int32_t item_count = 0;
    float color[4]{1.0f, 1.0f, 1.0f, 1.0f};
    int callback_ref = LUA_NOREF;
    const char* label = nullptr;
    std::size_t label_len = 0;
    const char* text_value = nullptr;
    std::size_t text_len = 0;
    const char* items_nul = nullptr;
    std::size_t items_len = 0;
    const char* overflow_single = nullptr;
    std::size_t overflow_single_len = 0;
    const char* overflow_items_nul = nullptr;
    std::size_t overflow_items_len = 0;
};

float clamp01(float v) noexcept {
    if (!std::isfinite(v)) return 0.0f;
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

bool try_parse_hex_rgba(std::string_view sv, float (&out)[4]) noexcept {
    if (!sv.empty() && sv.front() == '#') sv.remove_prefix(1);
    if (sv.size() != 6 && sv.size() != 8) return false;
    auto hex2 = [&](std::size_t pos, uint8_t& byte_out) -> bool {
        auto dig = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
            if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
            return -1;
        };
        const int hi = dig(sv[pos]);
        const int lo = dig(sv[pos + 1]);
        if (hi < 0 || lo < 0) return false;
        byte_out = static_cast<uint8_t>((hi << 4) | lo);
        return true;
    };
    uint8_t r = 255, g = 255, b = 255, a = 255;
    if (!hex2(0, r) || !hex2(2, g) || !hex2(4, b)) return false;
    if (sv.size() == 8 && !hex2(6, a)) return false;
    out[0] = static_cast<float>(r) / 255.0f;
    out[1] = static_cast<float>(g) / 255.0f;
    out[2] = static_cast<float>(b) / 255.0f;
    out[3] = static_cast<float>(a) / 255.0f;
    return true;
}

void parse_ui_color_rgba(lua_State* L, int idx, float (&out)[4]) {
    if (lua_isnoneornil(L, idx)) {
        out[0] = out[1] = out[2] = out[3] = 1.0f;
        return;
    }
    const int t = lua_type(L, idx);
    if (t == LUA_TSTRING) {
        std::size_t len = 0;
        const char* s = lua_tolstring(L, idx, &len);
        if (!try_parse_hex_rgba(std::string_view(s ? s : "", len), out)) {
            luaL_error(L, "color hex string must be #RRGGBB or #RRGGBBAA");
        }
        return;
    }
    if (t == LUA_TTABLE) {
        double vals[4]{1.0, 1.0, 1.0, 1.0};
        bool max_over_one = false;
        const char* keys[4]{"r", "g", "b", "a"};
        for (int i = 0; i < 4; ++i) {
            lua_getfield(L, idx, keys[i]);
            if (lua_isnil(L, -1)) {
                lua_pop(L, 1);
                lua_rawgeti(L, idx, i + 1);
            }
            if (!lua_isnil(L, -1)) {
                if (lua_type(L, -1) != LUA_TNUMBER) {
                    lua_pop(L, 1);
                    luaL_error(L, "color component must be numeric");
                }
                const double v = lua_tonumber(L, -1);
                lua_pop(L, 1);
                if (!std::isfinite(v) || v < 0.0 || v > 255.0) {
                    luaL_error(L, "color component must be in [0, 1] or [0, 255]");
                }
                vals[i] = v;
                if (v > 1.0) max_over_one = true;
            } else {
                lua_pop(L, 1);
                if (i == 3 && max_over_one) vals[3] = 255.0;
            }
        }
        const double scale = max_over_one ? (1.0 / 255.0) : 1.0;
        for (int i = 0; i < 4; ++i) out[i] = clamp01(static_cast<float>(vals[i] * scale));
        return;
    }
    luaL_error(L, "color value must be #RRGGBBAA string, {r,g,b,a} table, or nil");
}

void format_color_hex(const float (&c)[4], char (&out)[16]) noexcept {
    auto byte_comp = [](float v) noexcept -> unsigned {
        const long r = std::lround(clamp01(v) * 255.0f);
        return static_cast<unsigned>(r < 0 ? 0 : (r > 255 ? 255 : r));
    };
    std::snprintf(out, sizeof(out), "#%02X%02X%02X%02X",
                  byte_comp(c[0]), byte_comp(c[1]), byte_comp(c[2]), byte_comp(c[3]));
}

// Keep all std::mutex / std::string / std::vector scopes in noinline helpers
// isolated from Lua C frames so Release /EHsc never mixes C++ unwind tables
// with LuaJIT luaL_error jumps.
struct HudConfigSpec {
    bool has_config = false;
    bool is_hud = false;
    bool has_solo = false;
    bool solo = false;
    bool has_hide_when_closed = false;
    bool hide_when_closed = false;
    float alpha = 0.45f;
    float x = -1.0f;
    float y = -1.0f;
    float w = -1.0f; // < 0 keeps existing; 0 selects auto-resize
    float h = -1.0f;
};

struct PanelThemeSpec {
    uint32_t mask = 0;
    float accent[4]{1.0f, 1.0f, 1.0f, 1.0f};
    float child_bg[4]{1.0f, 1.0f, 1.0f, 1.0f};
    float frame_bg[4]{1.0f, 1.0f, 1.0f, 1.0f};
    float text[4]{1.0f, 1.0f, 1.0f, 1.0f};
    float border[4]{1.0f, 1.0f, 1.0f, 1.0f};
    float header[4]{1.0f, 1.0f, 1.0f, 1.0f};
};

__declspec(noinline) const char* create_panel_locked(Script& s, const CleanText& title,
                                                      const HudConfigSpec& hud, uint64_t& id_out) {
    std::lock_guard<std::mutex> lock(s.owner.ui_mutex);
    const auto mine = std::count_if(s.owner.ui_panels.begin(), s.owner.ui_panels.end(),
        [&](const auto& p) { return p.script == &s; });
    const std::size_t max_per_script = (s.manifest.lua_api >= 9)
        ? ui_max_panels_per_script_v9
        : ui_max_panels_per_script;
    if (static_cast<std::size_t>(mine) >= max_per_script ||
        s.owner.ui_panels.size() >= BSX_LUA_UI_V5_MAX_PANELS) {
        return "ui panel limit";
    }
    id_out = s.owner.next_ui_id++;
    Runtime::UiPanel panel;
    panel.script = &s;
    panel.generation = s.generation;
    panel.panel_id = id_out;
    panel.owner = s.folder.substr(0, 63);
    panel.title.assign(title.data, title.len);
    panel.has_hud_config = hud.has_config;
    panel.is_hud = hud.is_hud;
    panel.hud_solo = hud.solo;
    panel.hud_hide_when_closed = hud.hide_when_closed;
    panel.hud_alpha = hud.alpha;
    panel.hud_x = hud.x;
    panel.hud_y = hud.y;
    panel.hud_w = hud.w >= 0.0f ? hud.w : 0.0f;
    panel.hud_h = hud.h >= 0.0f ? hud.h : 0.0f;
    s.owner.ui_panels.push_back(std::move(panel));
    return nullptr;
}

__declspec(noinline) bool set_title_locked(Script& s, const UiPanelRef& ref, const CleanText& title) {
    std::lock_guard<std::mutex> lock(s.owner.ui_mutex);
    auto* p = find_panel_locked(s.owner, ref);
    if (!p) return false;
    p->title.assign(title.data, title.len);
    return true;
}

__declspec(noinline) bool set_hud_locked(Script& s, const UiPanelRef& ref, const HudConfigSpec& hud) {
    std::lock_guard<std::mutex> lock(s.owner.ui_mutex);
    auto* p = find_panel_locked(s.owner, ref);
    if (!p) return false;
    if (!p->has_hud_config && p->widgets.size() >= BSX_LUA_UI_V5_MAX_WIDGETS) return false;
    p->has_hud_config = true;
    p->is_hud = hud.is_hud;
    if (hud.has_solo) p->hud_solo = hud.solo;
    if (hud.has_hide_when_closed) p->hud_hide_when_closed = hud.hide_when_closed;
    if (hud.alpha >= 0.0f) p->hud_alpha = hud.alpha;
    if (hud.x >= -1.0f) p->hud_x = hud.x;
    if (hud.y >= -1.0f) p->hud_y = hud.y;
    if (hud.w >= 0.0f) p->hud_w = hud.w;
    if (hud.h >= 0.0f) p->hud_h = hud.h;
    return true;
}

__declspec(noinline) bool set_solo_locked(Script& s, const UiPanelRef& ref, bool solo) {
    std::lock_guard<std::mutex> lock(s.owner.ui_mutex);
    auto* p = find_panel_locked(s.owner, ref);
    if (!p) return false;
    if (!p->has_hud_config && p->widgets.size() >= BSX_LUA_UI_V5_MAX_WIDGETS) return false;
    const bool had_config = p->has_hud_config;
    p->has_hud_config = true;
    p->hud_solo = solo;
    if (solo && !p->is_hud) {
        p->is_hud = true;
        if (!had_config) p->hud_alpha = 0.94f;
    }
    return true;
}

__declspec(noinline) bool set_theme_locked(Script& s, const UiPanelRef& ref, const PanelThemeSpec& theme) {
    std::lock_guard<std::mutex> lock(s.owner.ui_mutex);
    auto* p = find_panel_locked(s.owner, ref);
    if (!p) return false;
    p->theme_mask = theme.mask;
    for (int i = 0; i < 4; ++i) {
        p->theme_accent[i] = theme.accent[i];
        p->theme_child_bg[i] = theme.child_bg[i];
        p->theme_frame_bg[i] = theme.frame_bg[i];
        p->theme_text[i] = theme.text[i];
        p->theme_border[i] = theme.border[i];
        p->theme_header[i] = theme.header[i];
    }
    return true;
}

void unpack_nul_items(const char* nul_buf, std::size_t nul_len, std::vector<std::string>& out) {
    out.clear();
    if (!nul_buf || nul_len == 0) return;
    std::size_t pos = 0;
    while (pos < nul_len) {
        const void* zero = std::memchr(nul_buf + pos, 0, nul_len - pos);
        const std::size_t end = zero ? static_cast<std::size_t>(static_cast<const char*>(zero) - nul_buf) : nul_len;
        if (end == pos) break;
        out.emplace_back(nul_buf + pos, end - pos);
        pos = end + 1;
    }
}

__declspec(noinline) const char* add_widget_locked(Script& s, const UiPanelRef& ref,
                                                   const NewWidgetSpec& spec, uint64_t& id_out) {
    std::lock_guard<std::mutex> lock(s.owner.ui_mutex);
    auto* p = find_panel_locked(s.owner, ref);
    if (!p) return "panel is no longer active";
    const std::size_t max_w = p->has_hud_config ? (BSX_LUA_UI_V5_MAX_WIDGETS - 1u) : BSX_LUA_UI_V5_MAX_WIDGETS;
    if (p->widgets.size() >= max_w) return "panel widget limit";
    id_out = s.owner.next_ui_id++;
    Runtime::UiWidget w;
    w.widget_id = id_out;
    w.kind = spec.kind;
    w.bool_value = spec.bool_value;
    w.float_value = spec.float_value;
    w.min_value = spec.min_value;
    w.max_value = spec.max_value;
    w.int_value = spec.int_value;
    w.item_count = spec.item_count;
    for (int i = 0; i < 4; ++i) w.color[i] = spec.color[i];
    w.callback_ref = spec.callback_ref;
    if (spec.label && spec.label_len) w.label.assign(spec.label, spec.label_len);
    if (spec.text_value && spec.text_len) w.text_value.assign(spec.text_value, spec.text_len);
    if (spec.items_nul && spec.items_len) w.items_nul.assign(spec.items_nul, spec.items_len);
    if (spec.overflow_single && spec.overflow_single_len) {
        w.list_items.emplace_back(spec.overflow_single, spec.overflow_single_len);
        w.list_version = 1;
    } else if (spec.overflow_items_nul && spec.overflow_items_len) {
        unpack_nul_items(spec.overflow_items_nul, spec.overflow_items_len, w.list_items);
        if (!w.list_items.empty()) w.list_version = 1;
    }
    p->widgets.push_back(std::move(w));
    return nullptr;
}

std::string clean_sanitized_segment(const char* raw, std::size_t len, bool is_label) {
    std::string out(len, '\0');
    for (std::size_t i = 0; i < len; ++i) {
        const unsigned char c = static_cast<unsigned char>(raw[i]);
        out[i] = (c < 32) ? ' ' : static_cast<char>(c);
    }
    (void)is_label;
    return out;
}

bool collect_listbox_items_from_lua(lua_State* L, int idx, std::vector<std::string>& out, const char*& err_out) {
    out.clear();
    err_out = nullptr;
    if (lua_type(L, idx) != LUA_TTABLE) {
        err_out = "listbox items must be a table array";
        return false;
    }
    const std::size_t n = lua_objlen(L, idx);
    if (n > BSX_LUA_UI_V5_MAX_LIST_ITEMS) {
        err_out = "listbox exceeds 2048 items";
        return false;
    }
    std::size_t total_bytes = 1; // trailing double-NUL byte
    out.reserve(n);
    for (std::size_t i = 1; i <= n; ++i) {
        lua_rawgeti(L, idx, static_cast<int>(i));
        const int etype = lua_type(L, -1);
        std::string encoded;
        if (etype == LUA_TSTRING) {
            std::size_t len = 0;
            const char* raw = lua_tolstring(L, -1, &len);
            if (!raw || len == 0 || len > ui_max_text_bytes || std::memchr(raw, 0, len)) {
                lua_pop(L, 1);
                err_out = "listbox string item must be nonempty, NUL-free and <= 127 bytes";
                return false;
            }
            encoded = clean_sanitized_segment(raw, len, true);
        } else if (etype == LUA_TTABLE) {
            const int tbl = lua_gettop(L);
            lua_pushliteral(L, "label");
            lua_rawget(L, tbl);
            if (lua_type(L, -1) != LUA_TSTRING) {
                lua_pop(L, 2);
                err_out = "listbox table item requires string 'label'";
                return false;
            }
            std::size_t llen = 0;
            const char* lraw = lua_tolstring(L, -1, &llen);
            if (!lraw || llen == 0 || llen > ui_max_text_bytes || std::memchr(lraw, 0, llen)) {
                lua_pop(L, 2);
                err_out = "listbox item label must be nonempty, NUL-free and <= 127 bytes";
                return false;
            }
            const std::string label_clean = clean_sanitized_segment(lraw, llen, true);
            lua_pop(L, 1);

            std::string cat_clean;
            lua_pushliteral(L, "category");
            lua_rawget(L, tbl);
            if (!lua_isnil(L, -1)) {
                if (lua_type(L, -1) != LUA_TSTRING) {
                    lua_pop(L, 2);
                    err_out = "listbox item 'category' must be a string";
                    return false;
                }
                std::size_t clen = 0;
                const char* craw = lua_tolstring(L, -1, &clen);
                if (clen > ui_max_category_bytes || (clen && std::memchr(craw, 0, clen))) {
                    lua_pop(L, 2);
                    err_out = "listbox item category exceeds 63 bytes or contains NUL";
                    return false;
                }
                if (clen > 0) cat_clean = clean_sanitized_segment(craw, clen, false);
            }
            lua_pop(L, 1);
            if (!cat_clean.empty()) {
                encoded.reserve(cat_clean.size() + 1 + label_clean.size());
                encoded.append(cat_clean);
                encoded.push_back(ui_list_sep);
                encoded.append(label_clean);
            } else {
                encoded = label_clean;
            }
        } else {
            lua_pop(L, 1);
            err_out = "listbox items must be strings or {label, category} tables";
            return false;
        }
        lua_pop(L, 1);
        total_bytes += encoded.size() + 1;
        if (total_bytes > BSX_LUA_UI_V5_MAX_LIST_BYTES) {
            err_out = "listbox items exceed 128 KiB serialized limit";
            return false;
        }
        out.push_back(std::move(encoded));
    }
    return true;
}

__declspec(noinline) const char* add_listbox_locked(
    lua_State* L, int items_idx, Script& s, const UiPanelRef& ref, const CleanText& label,
    bool searchable, float height, bool have_sel, int32_t sel_1based, int cb_idx, uint64_t& id_out) {
    std::vector<std::string> items;
    const char* perr = nullptr;
    if (!collect_listbox_items_from_lua(L, items_idx, items, perr)) return perr;
    if (have_sel) {
        if (items.empty() ? (sel_1based != 0) : (sel_1based < 0 || static_cast<std::size_t>(sel_1based) > items.size()))
            return "listbox selected index out of range";
    }
    int cb_ref = LUA_NOREF;
    if (cb_idx > 0) {
        lua_pushvalue(L, cb_idx);
        cb_ref = luaL_ref(L, LUA_REGISTRYINDEX);
    }
    bool added = false;
    const char* err = nullptr;
    {
        std::lock_guard<std::mutex> lock(s.owner.ui_mutex);
        auto* p = find_panel_locked(s.owner, ref);
        if (!p) {
            err = "panel is no longer active";
        } else {
            const std::size_t max_w = p->has_hud_config ? (BSX_LUA_UI_V5_MAX_WIDGETS - 1u) : BSX_LUA_UI_V5_MAX_WIDGETS;
            if (p->widgets.size() >= max_w) {
                err = "panel widget limit";
            } else {
                id_out = s.owner.next_ui_id++;
                Runtime::UiWidget w;
                w.widget_id = id_out;
                w.kind = BSX_LUA_UI_LISTBOX;
                w.bool_value = searchable;
                w.float_value = height;
                w.int_value = have_sel ? (sel_1based > 0 ? sel_1based - 1 : -1) : (items.empty() ? -1 : 0);
                w.item_count = static_cast<int32_t>(items.size());
                w.callback_ref = cb_ref;
                w.label.assign(label.data, label.len);
                w.list_items = std::move(items);
                w.list_version = 1;
                p->widgets.push_back(std::move(w));
                added = true;
            }
        }
    }
    if (!added) {
        if (cb_ref != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, cb_ref);
        return err ? err : "panel is no longer active";
    }
    return nullptr;
}

__declspec(noinline) const char* set_listbox_items_locked(
    lua_State* L, int items_idx, Script& s, const UiPanelRef& ref, uint64_t widget_id,
    bool have_idx, int32_t sel_1based, bool& updated_out) {
    updated_out = false;
    std::vector<std::string> items;
    const char* perr = nullptr;
    if (!collect_listbox_items_from_lua(L, items_idx, items, perr)) return perr;
    if (have_idx) {
        if (items.empty() ? (sel_1based != 0) : (sel_1based < 0 || static_cast<std::size_t>(sel_1based) > items.size()))
            return "listbox selected index out of range";
    }
    std::lock_guard<std::mutex> lock(s.owner.ui_mutex);
    auto* p = find_panel_locked(s.owner, ref);
    if (!p) return nullptr;
    for (auto& w : p->widgets) {
        if (w.widget_id != widget_id) continue;
        if (w.kind != BSX_LUA_UI_LISTBOX) return "widget is not a listbox";
        w.list_items = std::move(items);
        w.item_count = static_cast<int32_t>(w.list_items.size());
        ++w.list_version;
        if (have_idx) {
            w.int_value = sel_1based > 0 ? sel_1based - 1 : -1;
        } else if (w.list_items.empty()) {
            w.int_value = -1;
        } else if (w.int_value < 0 || w.int_value >= w.item_count) {
            w.int_value = 0;
        }
        auto& q = s.owner.ui_actions;
        q.erase(std::remove_if(q.begin(), q.end(), [&](const auto& a) {
            return a.panel_id == p->panel_id && a.widget_id == widget_id;
        }), q.end());
        updated_out = true;
        break;
    }
    return nullptr;
}

__declspec(noinline) bool widget_kind_and_cols_locked(
    Script& s, const UiPanelRef& ref, uint64_t widget_id, uint32_t& kind_out, int32_t& cols_out) {
    std::lock_guard<std::mutex> lock(s.owner.ui_mutex);
    const auto* p = find_panel_locked(s.owner, ref);
    if (!p) return false;
    for (const auto& w : p->widgets) {
        if (w.widget_id == widget_id) {
            kind_out = w.kind;
            cols_out = w.int_value;
            return true;
        }
    }
    return false;
}

__declspec(noinline) const char* set_text_locked(
    Script& s, const UiPanelRef& ref, uint64_t widget_id,
    const char* raw, std::size_t raw_len, bool& updated_out) {
    updated_out = false;
    std::lock_guard<std::mutex> lock(s.owner.ui_mutex);
    auto* p = find_panel_locked(s.owner, ref);
    if (!p) return nullptr;
    for (auto& w : p->widgets) {
        if (w.widget_id != widget_id) continue;
        if (w.kind == BSX_LUA_UI_SEPARATOR ||
            w.kind == BSX_LUA_UI_SAME_LINE ||
            w.kind == BSX_LUA_UI_END_SECTION ||
            w.kind == BSX_LUA_UI_TAB_BAR ||
            w.kind == BSX_LUA_UI_END_TAB_ITEM ||
            w.kind == BSX_LUA_UI_END_TAB_BAR ||
            w.kind == BSX_LUA_UI_END_TREE_NODE ||
            w.kind == BSX_LUA_UI_TABLE_ROW ||
            w.kind == BSX_LUA_UI_END_TABLE ||
            w.kind == BSX_LUA_UI_END_CHILD ||
            w.kind == BSX_LUA_UI_SET_WIDTH ||
            w.kind == BSX_LUA_UI_PUSH_STYLE_COLOR ||
            w.kind == BSX_LUA_UI_POP_STYLE_COLOR) {
            return nullptr;
        }
        if (w.kind == BSX_LUA_UI_TOOLTIP) {
            std::string full;
            full.reserve(raw_len);
            bool has_nl = false;
            for (std::size_t i = 0; i < raw_len; ++i) {
                const unsigned char ch = static_cast<unsigned char>(raw[i]);
                if (ch == '\r') continue;
                if (ch == '\n') { full.push_back('\n'); has_nl = true; }
                else if (ch >= 32) full.push_back(static_cast<char>(ch));
                else full.push_back(' ');
            }
            if (full.empty()) return nullptr;
            const std::size_t p_len = utf8_clamp_len(full.data(), full.size(), ui_max_text_bytes);
            w.label.resize(p_len);
            for (std::size_t i = 0; i < p_len; ++i) {
                const unsigned char ch = static_cast<unsigned char>(full[i]);
                w.label[i] = ch < 32 ? ' ' : static_cast<char>(ch);
            }
            if (full.size() > ui_max_text_bytes || has_nl) {
                w.list_items.clear();
                w.list_items.push_back(std::move(full));
                ++w.list_version;
            } else if (!w.list_items.empty()) {
                w.list_items.clear();
                ++w.list_version;
            }
            updated_out = true;
            return nullptr;
        }
        if (w.kind == BSX_LUA_UI_TEXT || w.kind == BSX_LUA_UI_COLORED_TEXT) {
            std::string full(raw_len, '\0');
            for (std::size_t i = 0; i < raw_len; ++i) {
                full[i] = static_cast<unsigned char>(raw[i]) < 32 ? ' ' : raw[i];
            }
            const std::size_t p_len = utf8_clamp_len(full.data(), full.size(), ui_max_text_bytes);
            w.label.assign(full.data(), p_len);
            if (full.size() > ui_max_text_bytes) {
                w.list_items.clear();
                w.list_items.push_back(std::move(full));
                ++w.list_version;
            } else if (!w.list_items.empty()) {
                w.list_items.clear();
                ++w.list_version;
            }
            updated_out = true;
            return nullptr;
        }
        if (raw_len > ui_max_text_bytes) return "UI string exceeds 127 bytes";
        std::string clean(raw_len, '\0');
        for (std::size_t i = 0; i < raw_len; ++i) {
            clean[i] = static_cast<unsigned char>(raw[i]) < 32 ? ' ' : raw[i];
        }
        if (w.kind == BSX_LUA_UI_PROGRESS) {
            w.text_value = std::move(clean);
            updated_out = true;
            return nullptr;
        }
        if (!clean.empty()) {
            w.label = std::move(clean);
            updated_out = true;
        }
        return nullptr;
    }
    return nullptr;
}

__declspec(noinline) const char* set_value_locked(
    Script& s, const UiPanelRef& ref, uint64_t widget_id,
    bool have_bool, bool bval, bool have_num, double dval, bool have_str, const CleanText& str_val,
    bool have_color, const float (&color_val)[4], bool& updated_out) {
    updated_out = false;
    std::lock_guard<std::mutex> lock(s.owner.ui_mutex);
    auto* p = find_panel_locked(s.owner, ref);
    if (!p) return nullptr;
    for (auto& w : p->widgets) {
        if (w.widget_id != widget_id) continue;
        if (w.kind == BSX_LUA_UI_CHECKBOX) {
            if (!have_bool) return "checkbox value must be boolean";
            w.bool_value = bval;
            updated_out = true;
        } else if (w.kind == BSX_LUA_UI_SLIDER || w.kind == BSX_LUA_UI_DRAG_FLOAT) {
            if (!have_num) return "numeric widget value must be finite number";
            const float fv = static_cast<float>(dval);
            if (!std::isfinite(fv)) return "numeric widget value overflow";
            w.float_value = (std::max)(w.min_value, (std::min)(w.max_value, fv));
            updated_out = true;
        } else if (w.kind == BSX_LUA_UI_PROGRESS) {
            if (!have_num) return "progress value must be finite number";
            float fv = static_cast<float>(dval);
            if (!std::isfinite(fv)) fv = 0.0f;
            w.float_value = (std::max)(0.0f, (std::min)(1.0f, fv));
            updated_out = true;
        } else if (w.kind == BSX_LUA_UI_COMBO) {
            if (!have_num || std::floor(dval) != dval ||
                dval < 1.0 || dval > static_cast<double>(w.item_count)) {
                return "combo value must be 1-based item index";
            }
            w.int_value = static_cast<int32_t>(dval) - 1;
            updated_out = true;
        } else if (w.kind == BSX_LUA_UI_LISTBOX) {
            if (!have_num || std::floor(dval) != dval ||
                dval < 0.0 || dval > static_cast<double>(w.item_count)) {
                return "listbox value must be 0 or 1-based item index";
            }
            const int32_t idx = static_cast<int32_t>(dval);
            w.int_value = idx > 0 ? idx - 1 : -1;
            updated_out = true;
        } else if (w.kind == BSX_LUA_UI_INPUT_TEXT || w.kind == BSX_LUA_UI_MULTILINE) {
            if (!have_str) return "text widget value must be string";
            w.text_value.assign(str_val.data, str_val.len);
            updated_out = true;
        } else if (w.kind == BSX_LUA_UI_HOTKEY) {
            if (!have_str) return "hotkey value must be string";
            if (str_val.len > 63) return "hotkey string exceeds 63 bytes";
            w.text_value.assign(str_val.data, str_val.len);
            updated_out = true;
        } else if (w.kind == BSX_LUA_UI_COLOR_PICKER || w.kind == BSX_LUA_UI_COLORED_TEXT ||
                   w.kind == BSX_LUA_UI_PUSH_STYLE_COLOR) {
            if (!have_color) return "color value must be #RRGGBBAA string or {r,g,b,a} table";
            for (int i = 0; i < 4; ++i) w.color[i] = color_val[i];
            updated_out = true;
        }
        if (updated_out) {
            auto& q = s.owner.ui_actions;
            q.erase(std::remove_if(q.begin(), q.end(), [&](const auto& a) {
                return a.panel_id == p->panel_id && a.widget_id == widget_id;
            }), q.end());
        }
        break;
    }
    return nullptr;
}

__declspec(noinline) const char* set_items_locked(
    Script& s, const UiPanelRef& ref, uint64_t widget_id, const CleanItems& items,
    bool have_idx, int32_t new_zero_idx, bool for_table, bool& updated_out) {
    updated_out = false;
    std::lock_guard<std::mutex> lock(s.owner.ui_mutex);
    auto* p = find_panel_locked(s.owner, ref);
    if (!p) return nullptr;
    for (auto& w : p->widgets) {
        if (w.widget_id != widget_id) continue;
        if (for_table) {
            if (w.kind != BSX_LUA_UI_BEGIN_TABLE) return "set_items requires a table widget";
            w.items_nul.assign(items.data, items.len + 1);
            w.item_count = items.count;
            if (items.needs_overflow) {
                unpack_nul_items(items.all_data, items.all_len, w.list_items);
                ++w.list_version;
            } else if (!w.list_items.empty()) {
                w.list_items.clear();
                ++w.list_version;
            }
            updated_out = true;
            break;
        }
        if (w.kind != BSX_LUA_UI_COMBO) return "set_items requires a combo, listbox, or table widget";
        w.items_nul.assign(items.data, items.len + 1);
        w.item_count = items.count;
        if (items.needs_overflow) {
            unpack_nul_items(items.all_data, items.all_len, w.list_items);
            ++w.list_version;
        } else if (!w.list_items.empty()) {
            w.list_items.clear();
            ++w.list_version;
        }
        if (have_idx) {
            w.int_value = new_zero_idx;
        } else if (w.int_value < 0 || w.int_value >= w.item_count) {
            w.int_value = 0;
        }
        auto& q = s.owner.ui_actions;
        q.erase(std::remove_if(q.begin(), q.end(), [&](const auto& a) {
            return a.panel_id == p->panel_id && a.widget_id == widget_id;
        }), q.end());
        updated_out = true;
        break;
    }
    return nullptr;
}

__declspec(noinline) bool clear_panel_locked(
    Script& s, const UiPanelRef& ref, int (&dead_refs)[BSX_LUA_UI_V5_MAX_WIDGETS], std::size_t& dead_count) {
    dead_count = 0;
    std::lock_guard<std::mutex> lock(s.owner.ui_mutex);
    auto* p = find_panel_locked(s.owner, ref);
    if (!p) return false;
    for (const auto& w : p->widgets) {
        if (w.callback_ref != LUA_NOREF && dead_count < BSX_LUA_UI_V5_MAX_WIDGETS)
            dead_refs[dead_count++] = w.callback_ref;
    }
    p->widgets.clear();
    auto& q = s.owner.ui_actions;
    q.erase(std::remove_if(q.begin(), q.end(), [&](const auto& a) { return a.panel_id == p->panel_id; }), q.end());
    return true;
}

__declspec(noinline) bool remove_panel_locked(
    Script& s, const UiPanelRef& ref, int (&dead_refs)[BSX_LUA_UI_V5_MAX_WIDGETS], std::size_t& dead_count) {
    dead_count = 0;
    std::lock_guard<std::mutex> lock(s.owner.ui_mutex);
    auto& panels = s.owner.ui_panels;
    for (auto it = panels.begin(); it != panels.end(); ++it) {
        if (ref.script && it->panel_id == ref.panel_id && it->script == ref.script && it->generation == ref.generation) {
            for (const auto& w : it->widgets) {
                if (w.callback_ref != LUA_NOREF && dead_count < BSX_LUA_UI_V5_MAX_WIDGETS)
                    dead_refs[dead_count++] = w.callback_ref;
            }
            const uint64_t pid = it->panel_id;
            panels.erase(it);
            auto& q = s.owner.ui_actions;
            q.erase(std::remove_if(q.begin(), q.end(), [&](const auto& a) { return a.panel_id == pid; }), q.end());
            return true;
        }
    }
    return false;
}

__declspec(noinline) bool panel_active_locked(Script& s, const UiPanelRef& ref) {
    std::lock_guard<std::mutex> lock(s.owner.ui_mutex);
    return find_panel_locked(s.owner, ref) != nullptr;
}

uint64_t check_widget_id(lua_State* L, int idx) {
    luaL_checktype(L, idx, LUA_TNUMBER);
    const double d = lua_tonumber(L, idx);
    if (!std::isfinite(d) || d < 1.0 || d >= 9007199254740992.0 || std::floor(d) != d)
        luaL_error(L, "invalid widget id");
    return static_cast<uint64_t>(d);
}

int panel_text(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const auto text = clean_ui_long_string(L, 2, ui_max_overflow_text_bytes, false, false);
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_TEXT;
    spec.label = text.prefix;
    spec.label_len = text.prefix_len;
    if (text.needs_overflow) {
        spec.overflow_single = text.data;
        spec.overflow_single_len = text.len;
    }
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) return luaL_error(L, "%s", err);
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_separator(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_SEPARATOR;
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) return luaL_error(L, "%s", err);
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_button(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const auto label = clean_ui_string(L, 2, ui_max_text_bytes, true);
    luaL_checktype(L, 3, LUA_TFUNCTION);
    lua_pushvalue(L, 3);
    const int cb_ref = luaL_ref(L, LUA_REGISTRYINDEX);
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_BUTTON;
    spec.label = label.data;
    spec.label_len = label.len;
    spec.callback_ref = cb_ref;
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) {
        luaL_unref(L, LUA_REGISTRYINDEX, cb_ref);
        return luaL_error(L, "%s", err);
    }
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_checkbox(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const auto label = clean_ui_string(L, 2, ui_max_text_bytes, true);
    luaL_checktype(L, 3, LUA_TBOOLEAN);
    const bool initial = lua_toboolean(L, 3) != 0;
    luaL_checktype(L, 4, LUA_TFUNCTION);
    lua_pushvalue(L, 4);
    const int cb_ref = luaL_ref(L, LUA_REGISTRYINDEX);
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_CHECKBOX;
    spec.bool_value = initial;
    spec.label = label.data;
    spec.label_len = label.len;
    spec.callback_ref = cb_ref;
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) {
        luaL_unref(L, LUA_REGISTRYINDEX, cb_ref);
        return luaL_error(L, "%s", err);
    }
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_slider(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const auto label = clean_ui_string(L, 2, ui_max_text_bytes, true);
    const double dmin = luaL_checknumber(L, 3);
    const double dmax = luaL_checknumber(L, 4);
    const double dval = luaL_checknumber(L, 5);
    if (!std::isfinite(dmin) || !std::isfinite(dmax) || !std::isfinite(dval) || dmin >= dmax)
        return luaL_error(L, "slider requires finite min < max and finite initial value");
    const float fmin = static_cast<float>(dmin);
    const float fmax = static_cast<float>(dmax);
    if (!std::isfinite(fmin) || !std::isfinite(fmax) || fmin >= fmax)
        return luaL_error(L, "slider bounds overflow float precision");
    float fval = static_cast<float>(dval);
    if (!std::isfinite(fval)) fval = fmin;
    fval = fval < fmin ? fmin : (fval > fmax ? fmax : fval);
    luaL_checktype(L, 6, LUA_TFUNCTION);
    lua_pushvalue(L, 6);
    const int cb_ref = luaL_ref(L, LUA_REGISTRYINDEX);
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_SLIDER;
    spec.float_value = fval;
    spec.min_value = fmin;
    spec.max_value = fmax;
    spec.label = label.data;
    spec.label_len = label.len;
    spec.callback_ref = cb_ref;
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) {
        luaL_unref(L, LUA_REGISTRYINDEX, cb_ref);
        return luaL_error(L, "%s", err);
    }
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_same_line(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_SAME_LINE;
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) return luaL_error(L, "%s", err);
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_progress(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const double dval = luaL_checknumber(L, 2);
    if (!std::isfinite(dval)) return luaL_error(L, "progress requires finite fraction");
    float frac = static_cast<float>(dval);
    if (!std::isfinite(frac)) frac = 0.0f;
    frac = frac < 0.0f ? 0.0f : (frac > 1.0f ? 1.0f : frac);
    CleanText overlay{};
    if (lua_gettop(L) >= 3 && !lua_isnil(L, 3)) {
        overlay = clean_ui_string(L, 3, ui_max_text_bytes, false);
    }
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_PROGRESS;
    spec.float_value = frac;
    spec.text_value = overlay.data;
    spec.text_len = overlay.len;
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) return luaL_error(L, "%s", err);
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_combo(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const auto label = clean_ui_string(L, 2, ui_max_text_bytes, true);
    const auto items = clean_ui_items(L, 3);
    const double didx = luaL_checknumber(L, 4);
    if (!std::isfinite(didx) || std::floor(didx) != didx ||
        didx < 1.0 || didx > static_cast<double>(items.count))
        return luaL_error(L, "combo initial index out of range");
    const int32_t zero_idx = static_cast<int32_t>(didx) - 1;
    luaL_checktype(L, 5, LUA_TFUNCTION);
    lua_pushvalue(L, 5);
    const int cb_ref = luaL_ref(L, LUA_REGISTRYINDEX);
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_COMBO;
    spec.int_value = zero_idx;
    spec.item_count = items.count;
    spec.label = label.data;
    spec.label_len = label.len;
    spec.items_nul = items.data;
    spec.items_len = items.len + 1;
    if (items.needs_overflow) {
        spec.overflow_items_nul = items.all_data;
        spec.overflow_items_len = items.all_len + 1;
    }
    spec.callback_ref = cb_ref;
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) {
        luaL_unref(L, LUA_REGISTRYINDEX, cb_ref);
        return luaL_error(L, "%s", err);
    }
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_input_text(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const auto label = clean_ui_string(L, 2, ui_max_text_bytes, true);
    const auto initial = clean_ui_string(L, 3, ui_max_text_bytes, false);
    luaL_checktype(L, 4, LUA_TFUNCTION);
    bool live = false;
    if (lua_gettop(L) >= 5 && !lua_isnil(L, 5)) {
        if (lua_isboolean(L, 5)) {
            live = lua_toboolean(L, 5) != 0;
        } else if (lua_type(L, 5) == LUA_TTABLE) {
            lua_getfield(L, 5, "live");
            if (!lua_isnil(L, -1)) {
                if (!lua_isboolean(L, -1)) {
                    lua_pop(L, 1);
                    return luaL_error(L, "input_text opts.live must be boolean");
                }
                live = lua_toboolean(L, -1) != 0;
            }
            lua_pop(L, 1);
        } else {
            return luaL_error(L, "input_text opts must be boolean or table");
        }
    }
    lua_pushvalue(L, 4);
    const int cb_ref = luaL_ref(L, LUA_REGISTRYINDEX);
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_INPUT_TEXT;
    spec.bool_value = live;
    spec.label = label.data;
    spec.label_len = label.len;
    spec.text_value = initial.data;
    spec.text_len = initial.len;
    spec.callback_ref = cb_ref;
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) {
        luaL_unref(L, LUA_REGISTRYINDEX, cb_ref);
        return luaL_error(L, "%s", err);
    }
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_hotkey(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const auto label = clean_ui_string(L, 2, ui_max_text_bytes, true);
    const auto current = clean_ui_string(L, 3, 63, false);
    int cb_ref = LUA_NOREF;
    if (lua_gettop(L) >= 4 && !lua_isnil(L, 4)) {
        luaL_checktype(L, 4, LUA_TFUNCTION);
        lua_pushvalue(L, 4);
        cb_ref = luaL_ref(L, LUA_REGISTRYINDEX);
    }
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_HOTKEY;
    spec.label = label.data;
    spec.label_len = label.len;
    spec.text_value = current.data;
    spec.text_len = current.len;
    spec.callback_ref = cb_ref;
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) {
        if (cb_ref != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, cb_ref);
        return luaL_error(L, "%s", err);
    }
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_section(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const auto label = clean_ui_string(L, 2, ui_max_text_bytes, true);
    bool default_open = true;
    if (lua_gettop(L) >= 3 && !lua_isnil(L, 3)) {
        luaL_checktype(L, 3, LUA_TBOOLEAN);
        default_open = lua_toboolean(L, 3) != 0;
    }
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_SECTION;
    spec.bool_value = default_open;
    spec.label = label.data;
    spec.label_len = label.len;
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) return luaL_error(L, "%s", err);
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_end_section(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_END_SECTION;
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) return luaL_error(L, "%s", err);
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_color(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const auto label = clean_ui_string(L, 2, ui_max_text_bytes, true);
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_COLOR_PICKER;
    spec.label = label.data;
    spec.label_len = label.len;
    parse_ui_color_rgba(L, 3, spec.color);
    int cb_ref = LUA_NOREF;
    if (lua_gettop(L) >= 4 && !lua_isnil(L, 4)) {
        luaL_checktype(L, 4, LUA_TFUNCTION);
        lua_pushvalue(L, 4);
        cb_ref = luaL_ref(L, LUA_REGISTRYINDEX);
    }
    spec.callback_ref = cb_ref;
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) {
        if (cb_ref != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, cb_ref);
        return luaL_error(L, "%s", err);
    }
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_begin_tab_bar(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const auto label = clean_ui_string(L, 2, ui_max_text_bytes, true);
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_TAB_BAR;
    spec.label = label.data;
    spec.label_len = label.len;
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) return luaL_error(L, "%s", err);
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_tab(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const auto label = clean_ui_string(L, 2, ui_max_text_bytes, true);
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_TAB_ITEM;
    spec.label = label.data;
    spec.label_len = label.len;
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) return luaL_error(L, "%s", err);
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_end_tab(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_END_TAB_ITEM;
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) return luaL_error(L, "%s", err);
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_end_tab_bar(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_END_TAB_BAR;
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) return luaL_error(L, "%s", err);
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_tooltip(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const auto txt = clean_ui_long_string(L, 2, ui_max_overflow_text_bytes, true, true);
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_TOOLTIP;
    spec.label = txt.prefix;
    spec.label_len = txt.prefix_len;
    if (txt.needs_overflow) {
        spec.overflow_single = txt.data;
        spec.overflow_single_len = txt.len;
    }
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) return luaL_error(L, "%s", err);
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_tree(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const auto label = clean_ui_string(L, 2, ui_max_text_bytes, true);
    const bool def_open = lua_gettop(L) >= 3 && lua_toboolean(L, 3) != 0;
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_TREE_NODE;
    spec.bool_value = def_open;
    spec.label = label.data;
    spec.label_len = label.len;
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) return luaL_error(L, "%s", err);
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_end_tree(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_END_TREE_NODE;
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) return luaL_error(L, "%s", err);
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_drag_float(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const auto label = clean_ui_string(L, 2, ui_max_text_bytes, true);
    const double dval = luaL_checknumber(L, 3);
    if (!std::isfinite(dval)) return luaL_error(L, "drag_float requires finite initial value");
    double dspeed = 0.1;
    double dmin = -1e6;
    double dmax = 1e6;
    int cb_idx = 0;
    const int argc = lua_gettop(L);
    if (argc >= 4 && lua_isfunction(L, 4)) {
        cb_idx = 4;
    } else {
        if (argc >= 4 && !lua_isnil(L, 4)) {
            dspeed = luaL_checknumber(L, 4);
            if (!std::isfinite(dspeed) || dspeed <= 0.0 || dspeed > 10000.0)
                return luaL_error(L, "drag_float speed must be in (0, 10000]");
        }
        if (argc >= 5 && !lua_isnil(L, 5)) {
            dmin = luaL_checknumber(L, 5);
            if (!std::isfinite(dmin)) return luaL_error(L, "drag_float min must be finite");
        }
        if (argc >= 6 && !lua_isnil(L, 6)) {
            dmax = luaL_checknumber(L, 6);
            if (!std::isfinite(dmax)) return luaL_error(L, "drag_float max must be finite");
        }
        if (dmin > dmax) return luaL_error(L, "drag_float requires min <= max");
        if (argc >= 7 && !lua_isnil(L, 7)) {
            luaL_checktype(L, 7, LUA_TFUNCTION);
            cb_idx = 7;
        }
    }
    const float fmin = static_cast<float>(dmin);
    const float fmax = static_cast<float>(dmax);
    float fval = static_cast<float>(dval);
    if (!std::isfinite(fmin) || !std::isfinite(fmax) || !std::isfinite(fval))
        return luaL_error(L, "drag_float bounds overflow float precision");
    fval = fval < fmin ? fmin : (fval > fmax ? fmax : fval);
    int cb_ref = LUA_NOREF;
    if (cb_idx > 0) {
        lua_pushvalue(L, cb_idx);
        cb_ref = luaL_ref(L, LUA_REGISTRYINDEX);
    }
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_DRAG_FLOAT;
    spec.float_value = fval;
    spec.min_value = fmin;
    spec.max_value = fmax;
    spec.color[0] = static_cast<float>(dspeed);
    spec.label = label.data;
    spec.label_len = label.len;
    spec.callback_ref = cb_ref;
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) {
        if (cb_ref != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, cb_ref);
        return luaL_error(L, "%s", err);
    }
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_multiline(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const auto label = clean_ui_string(L, 2, ui_max_text_bytes, true);
    const auto initial = clean_ui_multiline_string(L, 3, ui_max_text_bytes);
    double height = 96.0;
    int cb_idx = 0;
    const int argc = lua_gettop(L);
    if (argc >= 4 && lua_isfunction(L, 4)) {
        cb_idx = 4;
    } else {
        if (argc >= 4 && !lua_isnil(L, 4)) {
            height = luaL_checknumber(L, 4);
            if (!std::isfinite(height) || height < 24.0 || height > 600.0)
                return luaL_error(L, "multiline height must be in [24, 600]");
        }
        if (argc >= 5 && !lua_isnil(L, 5)) {
            luaL_checktype(L, 5, LUA_TFUNCTION);
            cb_idx = 5;
        }
    }
    int cb_ref = LUA_NOREF;
    if (cb_idx > 0) {
        lua_pushvalue(L, cb_idx);
        cb_ref = luaL_ref(L, LUA_REGISTRYINDEX);
    }
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_MULTILINE;
    spec.float_value = static_cast<float>(height);
    spec.label = label.data;
    spec.label_len = label.len;
    spec.text_value = initial.data;
    spec.text_len = initial.len;
    spec.callback_ref = cb_ref;
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) {
        if (cb_ref != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, cb_ref);
        return luaL_error(L, "%s", err);
    }
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_begin_table(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const auto id_text = clean_ui_string(L, 2, ui_max_text_bytes, true);
    const double dcols = luaL_checknumber(L, 3);
    if (!std::isfinite(dcols) || std::floor(dcols) != dcols || dcols < 1.0 || dcols > 8.0)
        return luaL_error(L, "table column count must be integer 1..8");
    const int32_t cols = static_cast<int32_t>(dcols);
    CleanItems headers{};
    if (lua_gettop(L) >= 4 && !lua_isnil(L, 4)) {
        headers = clean_ui_table_headers(L, 4, cols);
    }
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_BEGIN_TABLE;
    spec.int_value = cols;
    spec.item_count = headers.count;
    spec.label = id_text.data;
    spec.label_len = id_text.len;
    if (headers.count > 0) {
        spec.items_nul = headers.data;
        spec.items_len = headers.len + 1;
        if (headers.needs_overflow) {
            spec.overflow_items_nul = headers.all_data;
            spec.overflow_items_len = headers.all_len + 1;
        }
    }
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) return luaL_error(L, "%s", err);
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_table_row(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_TABLE_ROW;
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) return luaL_error(L, "%s", err);
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_table_cell(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    CleanText txt{};
    if (lua_gettop(L) >= 2 && !lua_isnil(L, 2)) {
        txt = clean_ui_string(L, 2, ui_max_text_bytes, false);
    }
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_TABLE_CELL;
    spec.label = txt.data;
    spec.label_len = txt.len;
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) return luaL_error(L, "%s", err);
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_end_table(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_END_TABLE;
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) return luaL_error(L, "%s", err);
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_colored_text(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const auto txt = clean_ui_long_string(L, 2, ui_max_overflow_text_bytes, false, false);
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_COLORED_TEXT;
    spec.label = txt.prefix;
    spec.label_len = txt.prefix_len;
    if (txt.needs_overflow) {
        spec.overflow_single = txt.data;
        spec.overflow_single_len = txt.len;
    }
    if (lua_gettop(L) >= 3 && lua_type(L, 3) == LUA_TNUMBER) {
        double vals[4]{1.0, 1.0, 1.0, 1.0};
        bool over1 = false;
        for (int i = 0; i < 4; ++i) {
            const int idx = 3 + i;
            if (idx > lua_gettop(L) || lua_isnil(L, idx)) {
                if (i < 3) return luaL_error(L, "colored_text requires r, g, b numbers or color table/hex");
                vals[3] = over1 ? 255.0 : 1.0;
                continue;
            }
            const double v = luaL_checknumber(L, idx);
            if (!std::isfinite(v) || v < 0.0 || v > 255.0)
                return luaL_error(L, "color component must be in [0, 1] or [0, 255]");
            vals[i] = v;
            if (v > 1.0) over1 = true;
        }
        const double scale = over1 ? (1.0 / 255.0) : 1.0;
        for (int i = 0; i < 4; ++i) spec.color[i] = clamp01(static_cast<float>(vals[i] * scale));
    } else {
        parse_ui_color_rgba(L, 3, spec.color);
    }
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) return luaL_error(L, "%s", err);
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_begin_child(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const auto id_text = clean_ui_string(L, 2, ui_max_text_bytes, true);
    double height = 0.0;
    if (lua_gettop(L) >= 3 && !lua_isnil(L, 3)) {
        height = luaL_checknumber(L, 3);
        if (!std::isfinite(height) || height < 0.0 || height > 4096.0)
            return luaL_error(L, "begin_child height must be in [0, 4096]");
    }
    const bool border = lua_gettop(L) < 4 || lua_isnil(L, 4) || lua_toboolean(L, 4) != 0;
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_BEGIN_CHILD;
    spec.float_value = static_cast<float>(height);
    spec.bool_value = border;
    spec.label = id_text.data;
    spec.label_len = id_text.len;
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) return luaL_error(L, "%s", err);
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_end_child(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_END_CHILD;
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) return luaL_error(L, "%s", err);
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_set_text(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const uint64_t widget_id = check_widget_id(L, 2);
    std::size_t raw_len = 0;
    const char* raw = luaL_checklstring(L, 3, &raw_len);
    if (raw_len > ui_max_overflow_text_bytes)
        return luaL_error(L, "UI string exceeds %zu bytes", ui_max_overflow_text_bytes);
    if (raw_len && std::memchr(raw, 0, raw_len))
        return luaL_error(L, "UI string cannot contain NUL");
    bool updated = false;
    const char* err = set_text_locked(s, ref, widget_id, raw, raw_len, updated);
    if (err) return luaL_error(L, "%s", err);
    lua_pushboolean(L, updated ? 1 : 0);
    return 1;
}

int panel_set_value(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const uint64_t widget_id = check_widget_id(L, 2);
    const bool have_bool = lua_isboolean(L, 3) != 0;
    const bool bval = have_bool && lua_toboolean(L, 3) != 0;
    const bool have_num = !have_bool && lua_type(L, 3) == LUA_TNUMBER;
    const bool have_str = !have_bool && !have_num && lua_type(L, 3) == LUA_TSTRING;
    const bool have_tbl = !have_bool && !have_num && !have_str && lua_type(L, 3) == LUA_TTABLE;
    const double dval = have_num ? lua_tonumber(L, 3) : 0.0;
    if ((!have_bool && !have_num && !have_str && !have_tbl) || (have_num && !std::isfinite(dval)))
        return luaL_error(L, "set_value expects boolean, finite number, string, or color table");
    CleanText str_val{};
    bool have_color = false;
    float color_val[4]{1.0f, 1.0f, 1.0f, 1.0f};
    if (have_str) {
        str_val = clean_ui_string(L, 3, ui_max_text_bytes, false);
        have_color = try_parse_hex_rgba(str_val.view(), color_val);
    } else if (have_tbl) {
        parse_ui_color_rgba(L, 3, color_val);
        have_color = true;
    }
    bool updated = false;
    const char* err = set_value_locked(
        s, ref, widget_id, have_bool, bval, have_num, dval, have_str, str_val, have_color, color_val, updated);
    if (err) return luaL_error(L, "%s", err);
    lua_pushboolean(L, updated ? 1 : 0);
    return 1;
}

int panel_listbox(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const auto label = clean_ui_string(L, 2, ui_max_text_bytes, true);
    luaL_checktype(L, 3, LUA_TTABLE);
    bool searchable = true;
    double height = 220.0;
    bool have_sel = false;
    int32_t sel_1based = 0;
    int cb_idx = 0;
    const int argc = lua_gettop(L);
    if (argc >= 4 && lua_isfunction(L, 4)) {
        cb_idx = 4;
    } else {
        if (argc >= 4 && !lua_isnil(L, 4)) {
            luaL_checktype(L, 4, LUA_TTABLE);
            lua_getfield(L, 4, "selected");
            if (!lua_isnil(L, -1)) {
                if (lua_type(L, -1) != LUA_TNUMBER) {
                    lua_pop(L, 1);
                    return luaL_error(L, "listbox opts.selected must be integer");
                }
                const double ds = lua_tonumber(L, -1);
                lua_pop(L, 1);
                if (!std::isfinite(ds) || std::floor(ds) != ds ||
                    ds < 0.0 || ds > static_cast<double>(BSX_LUA_UI_V5_MAX_LIST_ITEMS)) {
                    return luaL_error(L, "listbox opts.selected out of range");
                }
                have_sel = true;
                sel_1based = static_cast<int32_t>(ds);
            } else {
                lua_pop(L, 1);
            }
            lua_getfield(L, 4, "height");
            if (!lua_isnil(L, -1)) {
                if (lua_type(L, -1) != LUA_TNUMBER) {
                    lua_pop(L, 1);
                    return luaL_error(L, "listbox opts.height must be number");
                }
                const double dh = lua_tonumber(L, -1);
                lua_pop(L, 1);
                if (!std::isfinite(dh) || dh < 80.0 || dh > 800.0) {
                    return luaL_error(L, "listbox opts.height must be in [80, 800]");
                }
                height = dh;
            } else {
                lua_pop(L, 1);
            }
            lua_getfield(L, 4, "searchable");
            if (!lua_isnil(L, -1)) {
                if (!lua_isboolean(L, -1)) {
                    lua_pop(L, 1);
                    return luaL_error(L, "listbox opts.searchable must be boolean");
                }
                searchable = lua_toboolean(L, -1) != 0;
            }
            lua_pop(L, 1);
        }
        if (argc >= 5 && !lua_isnil(L, 5)) {
            luaL_checktype(L, 5, LUA_TFUNCTION);
            cb_idx = 5;
        }
    }
    uint64_t id = 0;
    const char* err = add_listbox_locked(
        L, 3, s, ref, label, searchable, static_cast<float>(height), have_sel, sel_1based, cb_idx, id);
    if (err) {
        return luaL_error(L, "%s", err);
    }
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_set_next_width(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const double dw = luaL_checknumber(L, 2);
    if (!std::isfinite(dw) || dw < -1.0 || dw > 2048.0)
        return luaL_error(L, "set_next_width width must be in [-1, 2048]");
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_SET_WIDTH;
    spec.float_value = static_cast<float>(dw);
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) return luaL_error(L, "%s", err);
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_push_color(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    std::size_t tlen = 0;
    const char* tstr = luaL_checklstring(L, 2, &tlen);
    const int target = parse_style_color_target(std::string_view(tstr ? tstr : "", tlen));
    if (target < 0) return luaL_error(L, "unknown push_color target");
    if (lua_isnoneornil(L, 3)) return luaL_error(L, "push_color requires a color value");
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_PUSH_STYLE_COLOR;
    spec.int_value = target;
    parse_ui_color_rgba(L, 3, spec.color);
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) return luaL_error(L, "%s", err);
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_pop_color(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    int32_t count = 1;
    if (lua_gettop(L) >= 2 && !lua_isnil(L, 2)) {
        const double dc = luaL_checknumber(L, 2);
        if (!std::isfinite(dc) || std::floor(dc) != dc || dc < 1.0 || dc > 16.0)
            return luaL_error(L, "pop_color count must be an integer in [1, 16]");
        count = static_cast<int32_t>(dc);
    }
    NewWidgetSpec spec{};
    spec.kind = BSX_LUA_UI_POP_STYLE_COLOR;
    spec.int_value = count;
    uint64_t id = 0;
    const char* err = add_widget_locked(s, ref, spec, id);
    if (err) return luaL_error(L, "%s", err);
    lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

int panel_set_theme(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    PanelThemeSpec theme{};
    if (lua_gettop(L) >= 2 && !lua_isnil(L, 2)) {
        luaL_checktype(L, 2, LUA_TTABLE);
        auto read_field = [&](const char* key, uint32_t bit, float (&dst)[4]) -> bool {
            lua_getfield(L, 2, key);
            if (!lua_isnil(L, -1)) {
                parse_ui_color_rgba(L, -1, dst);
                theme.mask |= bit;
                lua_pop(L, 1);
                return true;
            }
            lua_pop(L, 1);
            return false;
        };
        read_field("accent", BSX_LUA_UI_THEME_ACCENT, theme.accent);
        if (!read_field("child_bg", BSX_LUA_UI_THEME_CHILD_BG, theme.child_bg))
            read_field("bg", BSX_LUA_UI_THEME_CHILD_BG, theme.child_bg);
        read_field("frame_bg", BSX_LUA_UI_THEME_FRAME_BG, theme.frame_bg);
        read_field("text", BSX_LUA_UI_THEME_TEXT, theme.text);
        read_field("border", BSX_LUA_UI_THEME_BORDER, theme.border);
        read_field("header", BSX_LUA_UI_THEME_HEADER, theme.header);
    }
    lua_pushboolean(L, set_theme_locked(s, ref, theme) ? 1 : 0);
    return 1;
}

int panel_set_items(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const uint64_t widget_id = check_widget_id(L, 2);
    luaL_checktype(L, 3, LUA_TTABLE);
    uint32_t kind = 0;
    int32_t cols = 0;
    const bool found = widget_kind_and_cols_locked(s, ref, widget_id, kind, cols);
    if (found && kind == BSX_LUA_UI_LISTBOX) {
        bool have_idx = false;
        int32_t sel_1based = 0;
        if (lua_gettop(L) >= 4 && !lua_isnil(L, 4)) {
            luaL_checktype(L, 4, LUA_TNUMBER);
            const double didx = lua_tonumber(L, 4);
            if (!std::isfinite(didx) || std::floor(didx) != didx ||
                didx < 0.0 || didx > static_cast<double>(BSX_LUA_UI_V5_MAX_LIST_ITEMS)) {
                return luaL_error(L, "listbox selected index out of range");
            }
            have_idx = true;
            sel_1based = static_cast<int32_t>(didx);
        }
        bool updated = false;
        const char* err = set_listbox_items_locked(L, 3, s, ref, widget_id, have_idx, sel_1based, updated);
        if (err) return luaL_error(L, "%s", err);
        lua_pushboolean(L, updated ? 1 : 0);
        return 1;
    }
    if (found && kind == BSX_LUA_UI_BEGIN_TABLE) {
        const auto headers = clean_ui_table_headers(L, 3, cols > 0 ? cols : 8);
        bool updated = false;
        const char* err = set_items_locked(s, ref, widget_id, headers, false, 0, true, updated);
        if (err) return luaL_error(L, "%s", err);
        lua_pushboolean(L, updated ? 1 : 0);
        return 1;
    }
    const auto items = clean_ui_items(L, 3);
    bool have_idx = false;
    int32_t zero_idx = 0;
    if (lua_gettop(L) >= 4 && !lua_isnil(L, 4)) {
        luaL_checktype(L, 4, LUA_TNUMBER);
        const double didx = lua_tonumber(L, 4);
        if (!std::isfinite(didx) || std::floor(didx) != didx ||
            didx < 1.0 || didx > static_cast<double>(items.count)) {
            return luaL_error(L, "combo selected index out of range");
        }
        have_idx = true;
        zero_idx = static_cast<int32_t>(didx) - 1;
    }
    bool updated = false;
    const char* err = set_items_locked(s, ref, widget_id, items, have_idx, zero_idx, false, updated);
    if (err) return luaL_error(L, "%s", err);
    lua_pushboolean(L, updated ? 1 : 0);
    return 1;
}

int panel_set_title(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const auto title = clean_ui_string(L, 2, ui_max_text_bytes, true);
    lua_pushboolean(L, set_title_locked(s, ref, title) ? 1 : 0);
    return 1;
}

int panel_clear(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    int dead_refs[BSX_LUA_UI_V5_MAX_WIDGETS]{};
    std::size_t dead_count = 0;
    const bool cleared = clear_panel_locked(s, ref, dead_refs, dead_count);
    unref_callbacks_pod(s.L, dead_refs, dead_count);
    lua_pushboolean(L, cleared ? 1 : 0);
    return 1;
}

int panel_remove(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    int dead_refs[BSX_LUA_UI_V5_MAX_WIDGETS]{};
    std::size_t dead_count = 0;
    const bool removed = remove_panel_locked(s, ref, dead_refs, dead_count);
    unref_callbacks_pod(s.stopping ? nullptr : s.L, dead_refs, dead_count);
    lua_pushboolean(L, removed ? 1 : 0);
    return 1;
}

int panel_active(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    const bool active = panel_active_locked(s, ref);
    lua_pushboolean(L, active ? 1 : 0);
    return 1;
}

int panel_set_hud(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    luaL_checktype(L, 2, LUA_TBOOLEAN);
    HudConfigSpec hud{};
    hud.has_config = true;
    hud.is_hud = lua_toboolean(L, 2) != 0;
    hud.alpha = -1.0f; // keep previous unless supplied
    hud.x = -2.0f;
    hud.y = -2.0f;
    if (lua_gettop(L) >= 3 && !lua_isnil(L, 3)) {
        const double a = luaL_checknumber(L, 3);
        if (!std::isfinite(a) || a < 0.0 || a > 1.0)
            return luaL_error(L, "HUD alpha must be in [0, 1]");
        hud.alpha = static_cast<float>(a);
    }
    if (lua_gettop(L) >= 4 && !lua_isnil(L, 4)) {
        const double x = luaL_checknumber(L, 4);
        if (!std::isfinite(x) || x < -1.0 || x > 16384.0)
            return luaL_error(L, "HUD x position out of range");
        hud.x = static_cast<float>(x);
    }
    if (lua_gettop(L) >= 5 && !lua_isnil(L, 5)) {
        const double y = luaL_checknumber(L, 5);
        if (!std::isfinite(y) || y < -1.0 || y > 16384.0)
            return luaL_error(L, "HUD y position out of range");
        hud.y = static_cast<float>(y);
    }
    lua_pushboolean(L, set_hud_locked(s, ref, hud) ? 1 : 0);
    return 1;
}

int panel_set_solo(lua_State* L) {
    const auto ref = *check_panel_ref(L);
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    luaL_checktype(L, 2, LUA_TBOOLEAN);
    lua_pushboolean(L, set_solo_locked(s, ref, lua_toboolean(L, 2) != 0) ? 1 : 0);
    return 1;
}

void register_panel_type(lua_State* L) {
    if (luaL_newmetatable(L, "bsx.ui_panel")) {
        lua_newtable(L);
        static const luaL_Reg methods[] = {
            {"text", panel_text},
            {"separator", panel_separator},
            {"button", panel_button},
            {"checkbox", panel_checkbox},
            {"slider", panel_slider},
            {"same_line", panel_same_line},
            {"progress", panel_progress},
            {"combo", panel_combo},
            {"input_text", panel_input_text},
            {"hotkey", panel_hotkey},
            {"section", panel_section},
            {"end_section", panel_end_section},
            {"color", panel_color},
            {"begin_tab_bar", panel_begin_tab_bar},
            {"tab", panel_tab},
            {"end_tab", panel_end_tab},
            {"end_tab_bar", panel_end_tab_bar},
            {"tooltip", panel_tooltip},
            {"tree", panel_tree},
            {"end_tree", panel_end_tree},
            {"drag_float", panel_drag_float},
            {"multiline", panel_multiline},
            {"begin_table", panel_begin_table},
            {"table_row", panel_table_row},
            {"table_cell", panel_table_cell},
            {"end_table", panel_end_table},
            {"colored_text", panel_colored_text},
            {"begin_child", panel_begin_child},
            {"end_child", panel_end_child},
            {"listbox", panel_listbox},
            {"set_next_width", panel_set_next_width},
            {"push_color", panel_push_color},
            {"pop_color", panel_pop_color},
            {"set_theme", panel_set_theme},
            {"set_text", panel_set_text},
            {"set_value", panel_set_value},
            {"set_items", panel_set_items},
            {"set_title", panel_set_title},
            {"set_hud", panel_set_hud},
            {"set_solo", panel_set_solo},
            {"clear", panel_clear},
            {"remove", panel_remove},
            {"active", panel_active},
            {nullptr, nullptr}
        };
        luaL_register(L, nullptr, methods);
        lua_setfield(L, -2, "__index");
        lua_pushboolean(L, 0);
        lua_setfield(L, -2, "__metatable");
    }
    lua_pop(L, 1);
}

int ui_panel_create(lua_State* L) {
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const auto title = clean_ui_string(L, 1, ui_max_text_bytes, true);
    HudConfigSpec hud{};
    uint64_t id = 0;
    const char* err = create_panel_locked(s, title, hud, id);
    if (err) return luaL_error(L, "%s", err);
    auto* ud = static_cast<UiPanelRef*>(lua_newuserdata(L, sizeof(UiPanelRef)));
    *ud = {&s, s.generation, id};
    luaL_getmetatable(L, "bsx.ui_panel");
    lua_setmetatable(L, -2);
    return 1;
}

int ui_hud_create(lua_State* L) {
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const auto title = clean_ui_string(L, 1, ui_max_text_bytes, true);
    HudConfigSpec hud{};
    hud.has_config = true;
    hud.is_hud = true;
    bool has_alpha = false;
    if (lua_gettop(L) >= 2 && !lua_isnil(L, 2)) {
        luaL_checktype(L, 2, LUA_TTABLE);
        lua_getfield(L, 2, "pinned");
        if (!lua_isnil(L, -1)) hud.is_hud = lua_toboolean(L, -1) != 0;
        lua_pop(L, 1);
        lua_getfield(L, 2, "solo");
        if (!lua_isnil(L, -1)) {
            hud.has_solo = true;
            hud.solo = lua_toboolean(L, -1) != 0;
        }
        lua_pop(L, 1);
        lua_getfield(L, 2, "hide_when_closed");
        if (!lua_isnil(L, -1)) {
            hud.has_hide_when_closed = true;
            hud.hide_when_closed = lua_toboolean(L, -1) != 0;
        }
        lua_pop(L, 1);
        lua_getfield(L, 2, "alpha");
        if (!lua_isnil(L, -1)) {
            const double a = luaL_checknumber(L, -1);
            if (!std::isfinite(a) || a < 0.0 || a > 1.0)
                return luaL_error(L, "HUD alpha must be in [0, 1]");
            hud.alpha = static_cast<float>(a);
            has_alpha = true;
        }
        lua_pop(L, 1);
        lua_getfield(L, 2, "x");
        if (!lua_isnil(L, -1)) {
            const double x = luaL_checknumber(L, -1);
            if (!std::isfinite(x) || x < -1.0 || x > 16384.0)
                return luaL_error(L, "HUD x position out of range");
            hud.x = static_cast<float>(x);
        }
        lua_pop(L, 1);
        lua_getfield(L, 2, "y");
        if (!lua_isnil(L, -1)) {
            const double y = luaL_checknumber(L, -1);
            if (!std::isfinite(y) || y < -1.0 || y > 16384.0)
                return luaL_error(L, "HUD y position out of range");
            hud.y = static_cast<float>(y);
        }
        lua_pop(L, 1);
        lua_getfield(L, 2, "w");
        if (!lua_isnil(L, -1)) {
            const double w = luaL_checknumber(L, -1);
            if (!std::isfinite(w) || (w != 0.0 && (w < 120.0 || w > 4096.0)))
                return luaL_error(L, "HUD width must be 0 or in [120, 4096]");
            hud.w = static_cast<float>(w);
        }
        lua_pop(L, 1);
        lua_getfield(L, 2, "h");
        if (!lua_isnil(L, -1)) {
            const double h = luaL_checknumber(L, -1);
            if (!std::isfinite(h) || (h != 0.0 && (h < 80.0 || h > 4096.0)))
                return luaL_error(L, "HUD height must be 0 or in [80, 4096]");
            hud.h = static_cast<float>(h);
        }
        lua_pop(L, 1);
    }
    if (!has_alpha && hud.solo) hud.alpha = 0.94f;
    uint64_t id = 0;
    const char* err = create_panel_locked(s, title, hud, id);
    if (err) return luaL_error(L, "%s", err);
    auto* ud = static_cast<UiPanelRef*>(lua_newuserdata(L, sizeof(UiPanelRef)));
    *ud = {&s, s.generation, id};
    luaL_getmetatable(L, "bsx.ui_panel");
    lua_setmetatable(L, -2);
    return 1;
}

struct ToastText {
    char data[BSX_LUA_TOAST_MAX_TEXT]{};
    std::size_t len = 0;
};

ToastText clean_toast_string(lua_State* L, int idx) {
    std::size_t len = 0;
    const char* raw = luaL_checklstring(L, idx, &len);
    if (len == 0) luaL_error(L, "toast message must be nonempty");
    if (len >= BSX_LUA_TOAST_MAX_TEXT) luaL_error(L, "toast message exceeds %zu bytes", std::size_t(BSX_LUA_TOAST_MAX_TEXT - 1));
    if (std::memchr(raw, 0, len)) luaL_error(L, "toast message cannot contain NUL");
    ToastText out;
    out.len = len;
    for (std::size_t i = 0; i < len; ++i) {
        out.data[i] = static_cast<unsigned char>(raw[i]) < 32 ? ' ' : raw[i];
    }
    out.data[len] = 0;
    return out;
}

__declspec(noinline) void push_toast_locked(
    Script& s, const ToastText& text, uint32_t level, uint32_t duration_ms) {
    std::lock_guard<std::mutex> lock(s.owner.ui_mutex);
    const auto now = Clock::now();
    auto& toasts = s.owner.ui_toasts;
    toasts.erase(std::remove_if(toasts.begin(), toasts.end(),
        [&](const Runtime::UiToast& t) { return t.expires_at <= now; }), toasts.end());
    while (toasts.size() >= BSX_LUA_TOAST_MAX_ACTIVE) {
        toasts.erase(toasts.begin());
    }
    Runtime::UiToast t;
    t.toast_id = s.owner.next_ui_id++;
    t.script = &s;
    t.generation = s.generation;
    t.level = level;
    t.duration_ms = duration_ms;
    t.expires_at = now + std::chrono::milliseconds(duration_ms);
    t.owner = s.folder.substr(0, 63);
    t.text.assign(text.data, text.len);
    toasts.push_back(std::move(t));
}

int ui_toast_push(lua_State* L) {
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const auto msg = clean_toast_string(L, 1);
    uint32_t level = BSX_LUA_TOAST_INFO;
    uint32_t duration_ms = 2800;
    if (lua_gettop(L) >= 2 && !lua_isnil(L, 2)) {
        const int tp = lua_type(L, 2);
        if (tp == LUA_TNUMBER) {
            const double d = lua_tonumber(L, 2);
            if (!std::isfinite(d)) return luaL_error(L, "toast duration_ms must be finite");
            const double clamped = d < 500.0 ? 500.0 : (d > 15000.0 ? 15000.0 : d);
            duration_ms = static_cast<uint32_t>(clamped);
        } else if (tp == LUA_TTABLE) {
            lua_getfield(L, 2, "duration_ms");
            if (!lua_isnil(L, -1)) {
                if (lua_type(L, -1) != LUA_TNUMBER) {
                    lua_pop(L, 1);
                    return luaL_error(L, "toast duration_ms must be finite number");
                }
                const double d = lua_tonumber(L, -1);
                lua_pop(L, 1);
                if (!std::isfinite(d)) return luaL_error(L, "toast duration_ms must be finite");
                const double clamped = d < 500.0 ? 500.0 : (d > 15000.0 ? 15000.0 : d);
                duration_ms = static_cast<uint32_t>(clamped);
            } else {
                lua_pop(L, 1);
            }
            lua_getfield(L, 2, "level");
            if (!lua_isnil(L, -1)) {
                if (lua_type(L, -1) != LUA_TSTRING) {
                    lua_pop(L, 1);
                    return luaL_error(L, "toast level must be info, ok, or warn");
                }
                std::size_t llen = 0;
                const char* lstr = lua_tolstring(L, -1, &llen);
                const std::string_view lv(lstr ? lstr : "", llen);
                if (lv == "info") level = BSX_LUA_TOAST_INFO;
                else if (lv == "ok") level = BSX_LUA_TOAST_OK;
                else if (lv == "warn") level = BSX_LUA_TOAST_WARN;
                else {
                    lua_pop(L, 1);
                    return luaL_error(L, "toast level must be info, ok, or warn");
                }
            }
            lua_pop(L, 1);
        } else {
            return luaL_error(L, "toast options must be number or table");
        }
    }
    push_toast_locked(s, msg, level, duration_ms);
    lua_pushboolean(L, 1);
    return 1;
}

int ui_mouse(lua_State* L) {
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");

    float mx = 0.0f, my = 0.0f;
    uint8_t buttons = 0;
    bool have_overlay_mouse = false;
    bool overlay_open = false;
    bool external_menu_open = false;
    bool ui_hovered = false;

    double vw = 0.0, vh = 0.0;
    bool focused = false, shift = false, ctrl = false, alt = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        if (s.owner.api.get_service) {
            const auto* srv2 = static_cast<const bsx_overlay_state_service_v2*>(
                s.owner.api.get_service(BSX_OVERLAY_STATE_SERVICE_V2));
            if (srv2 && srv2->struct_size >= sizeof(bsx_overlay_state_service_v2) &&
                srv2->api_version >= BSX_OVERLAY_STATE_V2_VERSION) {
                overlay_open = srv2->is_open && (srv2->is_open(srv2->context) != 0);
                ui_hovered = srv2->is_ui_hovered && (srv2->is_ui_hovered(srv2->context) != 0);
                if (srv2->mouse_state) {
                    srv2->mouse_state(srv2->context, &mx, &my, &buttons);
                    if (std::isfinite(mx) && std::isfinite(my)) {
                        have_overlay_mouse = overlay_open && (mx >= -8192.0f && my >= -8192.0f);
                    }
                }
            } else {
                const auto* srv1 = static_cast<const bsx_overlay_state_service_v1*>(
                    s.owner.api.get_service(BSX_OVERLAY_STATE_SERVICE_V1));
                if (srv1 && srv1->struct_size >= sizeof(bsx_overlay_state_service_v1) &&
                    srv1->api_version >= BSX_OVERLAY_STATE_VERSION && srv1->is_open) {
                    overlay_open = (srv1->is_open(srv1->context) != 0);
                }
            }
            const auto* ext = static_cast<const bsx_overlay_state_service_v1*>(
                s.owner.api.get_service(BSX_EXTERNAL_MENU_STATE_SERVICE_V1));
            if (ext && ext->struct_size >= sizeof(bsx_overlay_state_service_v1) &&
                ext->api_version >= BSX_OVERLAY_STATE_VERSION && ext->is_open) {
                external_menu_open = (ext->is_open(ext->context) != 0);
            }
        }

        HWND fg = GetForegroundWindow();
        DWORD fg_pid = 0;
        if (fg) GetWindowThreadProcessId(fg, &fg_pid);
        focused = (fg != nullptr && fg_pid == GetCurrentProcessId());

        if (!have_overlay_mouse && focused) {
            POINT pt{};
            if (GetCursorPos(&pt) && ScreenToClient(fg, &pt)) {
                mx = static_cast<float>(pt.x);
                my = static_cast<float>(pt.y);
            }
        }
        if (focused && !have_overlay_mouse) {
            if (GetAsyncKeyState(VK_LBUTTON) & 0x8000) buttons |= 1u;
            if (GetAsyncKeyState(VK_RBUTTON) & 0x8000) buttons |= 2u;
            if (GetAsyncKeyState(VK_MBUTTON) & 0x8000) buttons |= 4u;
        }
        vw = static_cast<double>(s.owner.viewport_w.load(std::memory_order_acquire));
        vh = static_cast<double>(s.owner.viewport_h.load(std::memory_order_acquire));
        shift = focused && ((GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0);
        ctrl = focused && ((GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0);
        alt = focused && ((GetAsyncKeyState(VK_MENU) & 0x8000) != 0);
    }

    lua_createtable(L, 0, 14);
    lua_pushnumber(L, std::isfinite(mx) ? static_cast<double>(mx) : 0.0); lua_setfield(L, -2, "x");
    lua_pushnumber(L, std::isfinite(my) ? static_cast<double>(my) : 0.0); lua_setfield(L, -2, "y");
    lua_pushboolean(L, (buttons & 1u) != 0 ? 1 : 0); lua_setfield(L, -2, "left");
    lua_pushboolean(L, (buttons & 2u) != 0 ? 1 : 0); lua_setfield(L, -2, "right");
    lua_pushboolean(L, (buttons & 4u) != 0 ? 1 : 0); lua_setfield(L, -2, "middle");
    lua_pushboolean(L, shift ? 1 : 0); lua_setfield(L, -2, "shift");
    lua_pushboolean(L, ctrl ? 1 : 0); lua_setfield(L, -2, "ctrl");
    lua_pushboolean(L, alt ? 1 : 0); lua_setfield(L, -2, "alt");
    lua_pushnumber(L, vw); lua_setfield(L, -2, "viewport_w");
    lua_pushnumber(L, vh); lua_setfield(L, -2, "viewport_h");
    lua_pushboolean(L, overlay_open ? 1 : 0); lua_setfield(L, -2, "overlay_open");
    lua_pushboolean(L, external_menu_open ? 1 : 0); lua_setfield(L, -2, "external_menu_open");
    lua_pushboolean(L, ui_hovered ? 1 : 0); lua_setfield(L, -2, "ui_hovered");
    lua_pushboolean(L, focused ? 1 : 0); lua_setfield(L, -2, "focused");
    return 1;
}


struct UiActionCall {
    Script* script = nullptr;
    int ref = LUA_NOREF;
    uint32_t kind = 0;
    bool bool_value = false;
    float float_value = 0.0f;
    int32_t int_value = 0;
    float color[4]{1.0f, 1.0f, 1.0f, 1.0f};
    char text_value[BSX_LUA_UI_MAX_TEXT]{};
    std::size_t text_len = 0;
    char extra_value[BSX_LUA_UI_MAX_TEXT]{};
    std::size_t extra_len = 0;
    bool has_extra = false;
};

int ui_action_body(lua_State* L) {
    const auto* c = static_cast<const UiActionCall*>(lua_touserdata(L, 1));
    lua_settop(L, 0);
    lua_rawgeti(L, LUA_REGISTRYINDEX, c->ref);
    int argc = 0;
    if (c->kind == BSX_LUA_UI_CHECKBOX) {
        lua_pushboolean(L, c->bool_value ? 1 : 0);
        argc = 1;
    } else if (c->kind == BSX_LUA_UI_SLIDER || c->kind == BSX_LUA_UI_DRAG_FLOAT) {
        lua_pushnumber(L, static_cast<double>(c->float_value));
        argc = 1;
    } else if (c->kind == BSX_LUA_UI_COMBO) {
        lua_pushnumber(L, static_cast<double>(c->int_value + 1));
        lua_pushlstring(L, c->text_value, c->text_len);
        argc = 2;
    } else if (c->kind == BSX_LUA_UI_LISTBOX) {
        lua_pushnumber(L, static_cast<double>(c->int_value + 1));
        lua_pushlstring(L, c->text_value, c->text_len);
        if (c->has_extra) lua_pushlstring(L, c->extra_value, c->extra_len);
        else lua_pushnil(L);
        argc = 3;
    } else if (c->kind == BSX_LUA_UI_INPUT_TEXT || c->kind == BSX_LUA_UI_HOTKEY || c->kind == BSX_LUA_UI_MULTILINE) {
        lua_pushlstring(L, c->text_value, c->text_len);
        argc = 1;
    } else if (c->kind == BSX_LUA_UI_COLOR_PICKER) {
        char hex[16]{};
        format_color_hex(c->color, hex);
        lua_createtable(L, 0, 5);
        lua_pushnumber(L, static_cast<double>(c->color[0])); lua_setfield(L, -2, "r");
        lua_pushnumber(L, static_cast<double>(c->color[1])); lua_setfield(L, -2, "g");
        lua_pushnumber(L, static_cast<double>(c->color[2])); lua_setfield(L, -2, "b");
        lua_pushnumber(L, static_cast<double>(c->color[3])); lua_setfield(L, -2, "a");
        lua_pushstring(L, hex); lua_setfield(L, -2, "hex");
        lua_pushstring(L, hex);
        argc = 2;
    }
    lua_call(L, argc, 0);
    return 0;
}

constexpr std::size_t draw_max_per_script = 2048;

uint32_t pack_abgr(uint8_t r, uint8_t g, uint8_t b, uint8_t a) noexcept {
    return (uint32_t(a) << 24) | (uint32_t(b) << 16) | (uint32_t(g) << 8) | uint32_t(r);
}

uint32_t parse_draw_color(lua_State* L, int idx) {
    if (lua_isnoneornil(L, idx)) return 0xFFFFFFFFu;
    const int t = lua_type(L, idx);
    if (t == LUA_TNUMBER) {
        const double v = lua_tonumber(L, idx);
        if (!std::isfinite(v) || v < 0.0 || v > 4294967295.0)
            luaL_error(L, "color number must be finite uint32 0xRRGGBBAA");
        const uint32_t rgba = static_cast<uint32_t>(v);
        return pack_abgr(uint8_t((rgba >> 24) & 0xFF), uint8_t((rgba >> 16) & 0xFF),
                         uint8_t((rgba >> 8) & 0xFF), uint8_t(rgba & 0xFF));
    }
    if (t == LUA_TSTRING) {
        std::size_t len = 0;
        const char* s = lua_tolstring(L, idx, &len);
        std::string_view sv(s ? s : "", len);
        if (!sv.empty() && sv.front() == '#') sv.remove_prefix(1);
        if (sv.size() != 6 && sv.size() != 8)
            luaL_error(L, "color hex string must be #RRGGBB or #RRGGBBAA");
        auto hex2 = [&](std::size_t pos) -> uint8_t {
            auto dig = [&](char c) -> int {
                if (c >= '0' && c <= '9') return c - '0';
                if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
                if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
                return -1;
            };
            const int hi = dig(sv[pos]);
            const int lo = dig(sv[pos + 1]);
            if (hi < 0 || lo < 0) luaL_error(L, "invalid hex color digit");
            return static_cast<uint8_t>((hi << 4) | lo);
        };
        const uint8_t r = hex2(0), g = hex2(2), b = hex2(4);
        const uint8_t a = sv.size() == 8 ? hex2(6) : 255u;
        return pack_abgr(r, g, b, a);
    }
    if (t == LUA_TTABLE) {
        auto comp = [&](const char* key, int arr_idx, int def_v) -> uint8_t {
            lua_getfield(L, idx, key);
            if (lua_isnil(L, -1)) {
                lua_pop(L, 1);
                lua_rawgeti(L, idx, arr_idx);
            }
            int val = def_v;
            if (!lua_isnil(L, -1)) {
                if (lua_type(L, -1) != LUA_TNUMBER) {
                    lua_pop(L, 1);
                    luaL_error(L, "color component must be numeric");
                }
                const double n = lua_tonumber(L, -1);
                if (!std::isfinite(n)) { lua_pop(L, 1); luaL_error(L, "color component must be finite"); }
                val = static_cast<int>(std::lround(n));
                if (val < 0) val = 0;
                if (val > 255) val = 255;
            }
            lua_pop(L, 1);
            return static_cast<uint8_t>(val);
        };
        return pack_abgr(comp("r", 1, 255), comp("g", 2, 255), comp("b", 3, 255), comp("a", 4, 255));
    }
    return luaL_error(L, "color must be table, #RRGGBBAA string, uint32, or nil");
}

double check_coord(lua_State* L, int idx) {
    if (lua_type(L, idx) != LUA_TNUMBER) luaL_error(L, "coordinate must be a finite number");
    const double v = lua_tonumber(L, idx);
    if (!std::isfinite(v) || v < -16384.0 || v > 32768.0) luaL_error(L, "coordinate out of bounds");
    return v;
}

__declspec(noinline) bool push_draw_locked(Script& s, Runtime::UiDrawPrimitive prim) {
    std::lock_guard<std::mutex> lock(s.owner.ui_mutex);
    if (s.owner.ui_draws.size() >= BSX_LUA_DRAW_V4_MAX_PRIMITIVES) return false;
    if (s.draw_count >= draw_max_per_script) return false;
    s.owner.ui_draws.push_back(std::move(prim));
    ++s.draw_count;
    if (!s.owner.in_frame_dispatch) s.owner.ui_draws_published = s.owner.ui_draws;
    return true;
}

template <typename T>
struct ComPtr {
    T* ptr = nullptr;
    ComPtr() = default;
    ComPtr(const ComPtr&) = delete;
    ComPtr& operator=(const ComPtr&) = delete;
    ~ComPtr() { reset(); }
    void reset() noexcept { if (ptr) { ptr->Release(); ptr = nullptr; } }
    T** put() noexcept { reset(); return &ptr; }
};

struct ComInitGuard {
    bool should_uninit = false;
    HRESULT hr = E_FAIL;
    ComInitGuard() noexcept {
        hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        should_uninit = (hr == S_OK || hr == S_FALSE);
    }
    ComInitGuard(const ComInitGuard&) = delete;
    ComInitGuard& operator=(const ComInitGuard&) = delete;
    ~ComInitGuard() noexcept {
        if (should_uninit) CoUninitialize();
    }
    bool ok() const noexcept { return SUCCEEDED(hr) || hr == RPC_E_CHANGED_MODE; }
};

bool decode_wic_rgba8(std::string_view file_bytes, uint32_t& w_out, uint32_t& h_out,
                      std::vector<uint8_t>& rgba_out, std::string& error) {
    if (file_bytes.empty() || file_bytes.size() > 2u * 1024u * 1024u) {
        error = "image file missing or exceeds 2 MiB";
        return false;
    }
    ComInitGuard com;
    if (!com.ok()) { error = "COM initialization failed"; return false; }
    ComPtr<IWICImagingFactory> factory;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(factory.put()))) || !factory.ptr) {
        error = "WIC factory unavailable";
        return false;
    }
    ComPtr<IWICStream> stream;
    if (FAILED(factory.ptr->CreateStream(stream.put())) || !stream.ptr) {
        error = "WIC stream creation failed";
        return false;
    }
    if (FAILED(stream.ptr->InitializeFromMemory(
            const_cast<BYTE*>(reinterpret_cast<const BYTE*>(file_bytes.data())),
            static_cast<DWORD>(file_bytes.size())))) {
        error = "WIC stream initialization failed";
        return false;
    }
    ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(factory.ptr->CreateDecoderFromStream(
            stream.ptr, nullptr, WICDecodeMetadataCacheOnDemand, decoder.put())) || !decoder.ptr) {
        error = "unsupported or corrupt image";
        return false;
    }
    ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(decoder.ptr->GetFrame(0, frame.put())) || !frame.ptr) {
        error = "image has no frames";
        return false;
    }
    UINT w = 0, h = 0;
    if (FAILED(frame.ptr->GetSize(&w, &h)) || w == 0 || h == 0 ||
        w > BSX_LUA_TEXTURE_MAX_DIM || h > BSX_LUA_TEXTURE_MAX_DIM) {
        error = "image dimensions must be 1..512 px";
        return false;
    }
    WICPixelFormatGUID fmt{};
    if (FAILED(frame.ptr->GetPixelFormat(&fmt))) {
        error = "failed to query pixel format";
        return false;
    }
    const UINT stride = w * 4u;
    const std::size_t total_bytes = static_cast<std::size_t>(stride) * h;
    rgba_out.assign(total_bytes, 0u);
    if (IsEqualGUID(fmt, GUID_WICPixelFormat32bppRGBA)) {
        if (FAILED(frame.ptr->CopyPixels(nullptr, stride, static_cast<UINT>(total_bytes), rgba_out.data()))) {
            rgba_out.clear();
            error = "failed to copy RGBA pixels";
            return false;
        }
    } else {
        ComPtr<IWICFormatConverter> conv;
        if (FAILED(factory.ptr->CreateFormatConverter(conv.put())) || !conv.ptr ||
            FAILED(conv.ptr->Initialize(frame.ptr, GUID_WICPixelFormat32bppRGBA,
                                        WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)) ||
            FAILED(conv.ptr->CopyPixels(nullptr, stride, static_cast<UINT>(total_bytes), rgba_out.data()))) {
            rgba_out.clear();
            error = "failed to convert image to RGBA8";
            return false;
        }
    }
    w_out = static_cast<uint32_t>(w);
    h_out = static_cast<uint32_t>(h);
    return true;
}

__declspec(noinline) bool draw_image_locked(Script& s, const char* rel_ptr, std::size_t rel_len,
                                            float x, float y, float w, float h, uint32_t tint,
                                            std::string& error) {
    if (!s.data) { error = "script data directory unavailable"; return false; }
    const std::string key(rel_ptr, rel_len);
    uint64_t tex_id = 0;
    {
        std::lock_guard<std::mutex> lock(s.owner.ui_mutex);
        for (const auto& t : s.owner.ui_textures) {
            if (t.script == &s && t.generation == s.generation && t.key == key) {
                tex_id = t.texture_id;
                break;
            }
        }
    }
    if (!tex_id) {
        std::string file_bytes;
        uint32_t iw = 0, ih = 0;
        std::vector<uint8_t> rgba;
        {
            Watchdog::HostPause pause(s.owner.watchdog);
            try {
                file_bytes = s.data->read(key, 2u * 1024u * 1024u, false);
            } catch (const std::exception& e) {
                error = e.what();
                return false;
            }
            if (!decode_wic_rgba8(file_bytes, iw, ih, rgba, error)) return false;
        }
        std::lock_guard<std::mutex> lock(s.owner.ui_mutex);
        for (const auto& t : s.owner.ui_textures) {
            if (t.script == &s && t.generation == s.generation && t.key == key) {
                tex_id = t.texture_id;
                break;
            }
        }
        if (!tex_id) {
            std::size_t mine = 0;
            for (const auto& t : s.owner.ui_textures) if (t.script == &s) ++mine;
            if (mine >= 8 || s.owner.ui_textures.size() >= 32) {
                error = "texture cache limit reached";
                return false;
            }
            tex_id = s.owner.next_ui_id++;
            Runtime::DecodedTexture rec;
            rec.script = &s;
            rec.generation = s.generation;
            rec.texture_id = tex_id;
            rec.key = key;
            rec.width = iw;
            rec.height = ih;
            rec.rgba = std::move(rgba);
            s.owner.ui_textures.push_back(std::move(rec));
        }
    }
    Runtime::UiDrawPrimitive p;
    p.script = &s;
    p.generation = s.generation;
    p.owner = s.folder.substr(0, 63);
    p.kind = BSX_LUA_DRAW_IMAGE;
    p.x1 = x;
    p.y1 = y;
    p.x2 = x + w;
    p.y2 = y + h;
    p.color = tint;
    p.texture_id = tex_id;
    p.text = key.substr(0, BSX_LUA_DRAW_MAX_TEXT - 1);
    if (!push_draw_locked(s, std::move(p))) {
        error = "draw primitive limit reached";
        return false;
    }
    return true;
}

__declspec(noinline) void clear_draws_locked(Script& s) {
    std::lock_guard<std::mutex> lock(s.owner.ui_mutex);
    auto& d = s.owner.ui_draws;
    d.erase(std::remove_if(d.begin(), d.end(), [&](const auto& p) { return p.script == &s; }), d.end());
    s.draw_count = 0;
    if (!s.owner.in_frame_dispatch) s.owner.ui_draws_published = d;
}

int draw_clear(lua_State* L) {
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    clear_draws_locked(s);
    lua_pushboolean(L, 1);
    return 1;
}


int draw_line(lua_State* L) {
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const float x1 = static_cast<float>(check_coord(L, 1));
    const float y1 = static_cast<float>(check_coord(L, 2));
    const float x2 = static_cast<float>(check_coord(L, 3));
    const float y2 = static_cast<float>(check_coord(L, 4));
    const uint32_t col = parse_draw_color(L, 5);
    float th_f = 1.5f;
    if (!lua_isnoneornil(L, 6)) {
        const double th = luaL_checknumber(L, 6);
        if (!std::isfinite(th) || th <= 0.0 || th > 32.0) return luaL_error(L, "thickness must be in (0, 32]");
        th_f = static_cast<float>(th);
    }
    Runtime::UiDrawPrimitive p;
    p.script = &s; p.generation = s.generation; p.owner = s.folder.substr(0, 63);
    p.kind = BSX_LUA_DRAW_LINE;
    p.x1 = x1; p.y1 = y1; p.x2 = x2; p.y2 = y2;
    p.color = col; p.thickness = th_f;
    lua_pushboolean(L, push_draw_locked(s, std::move(p)) ? 1 : 0);
    return 1;
}

int draw_rect(lua_State* L) {
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const double x = check_coord(L, 1), y = check_coord(L, 2);
    const double w = check_coord(L, 3), h = check_coord(L, 4);
    const uint32_t col = parse_draw_color(L, 5);
    const bool filled = lua_toboolean(L, 6) != 0;
    float th_f = 1.5f;
    if (!lua_isnoneornil(L, 7)) {
        const double th = luaL_checknumber(L, 7);
        if (!std::isfinite(th) || th <= 0.0 || th > 32.0) return luaL_error(L, "thickness must be in (0, 32]");
        th_f = static_cast<float>(th);
    }
    Runtime::UiDrawPrimitive p;
    p.script = &s; p.generation = s.generation; p.owner = s.folder.substr(0, 63);
    p.kind = BSX_LUA_DRAW_RECT;
    p.x1 = static_cast<float>(x); p.y1 = static_cast<float>(y);
    p.x2 = static_cast<float>(x + w); p.y2 = static_cast<float>(y + h);
    p.color = col; p.filled = filled; p.thickness = th_f;
    lua_pushboolean(L, push_draw_locked(s, std::move(p)) ? 1 : 0);
    return 1;
}

int draw_circle(lua_State* L) {
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const float cx = static_cast<float>(check_coord(L, 1));
    const float cy = static_cast<float>(check_coord(L, 2));
    const double rad = luaL_checknumber(L, 3);
    if (!std::isfinite(rad) || rad <= 0.0 || rad > 4096.0) return luaL_error(L, "radius must be in (0, 4096]");
    const uint32_t col = parse_draw_color(L, 4);
    const bool filled = lua_toboolean(L, 5) != 0;
    float th_f = 1.5f;
    if (!lua_isnoneornil(L, 6)) {
        const double th = luaL_checknumber(L, 6);
        if (!std::isfinite(th) || th <= 0.0 || th > 32.0) return luaL_error(L, "thickness must be in (0, 32]");
        th_f = static_cast<float>(th);
    }
    Runtime::UiDrawPrimitive p;
    p.script = &s; p.generation = s.generation; p.owner = s.folder.substr(0, 63);
    p.kind = BSX_LUA_DRAW_CIRCLE;
    p.x1 = cx; p.y1 = cy; p.radius = static_cast<float>(rad);
    p.color = col; p.filled = filled; p.thickness = th_f;
    lua_pushboolean(L, push_draw_locked(s, std::move(p)) ? 1 : 0);
    return 1;
}

float check_draw_font_scale(lua_State* L, int idx) {
    if (lua_isnoneornil(L, idx)) return 1.0f;
    if (lua_type(L, idx) != LUA_TNUMBER) luaL_error(L, "font_scale must be finite number in [0.5, 4.0]");
    const double s = lua_tonumber(L, idx);
    if (!std::isfinite(s) || s < 0.5 || s > 4.0) luaL_error(L, "font_scale must be in [0.5, 4.0]");
    return static_cast<float>(s);
}

uint8_t parse_draw_font(lua_State* L, int idx) {
    if (lua_isnoneornil(L, idx)) return BSX_LUA_FONT_DEFAULT;
    const int t = lua_type(L, idx);
    if (t == LUA_TNUMBER) {
        const double v = lua_tonumber(L, idx);
        if (!std::isfinite(v) || v != std::floor(v) || v < 0.0 || v >= double(BSX_LUA_FONT_COUNT))
            luaL_error(L, "font must be default, sans, bold, impact, serif, mono, condensed, black, fantasy, cinematic, gothic, tactical, display, medieval, wide, clean, custom, or 0..16");
        return static_cast<uint8_t>(v);
    }
    if (t == LUA_TSTRING) {
        std::size_t len = 0;
        const char* s = lua_tolstring(L, idx, &len);
        const std::string_view sv(s ? s : "", len);
        if (sv == "default") return BSX_LUA_FONT_DEFAULT;
        if (sv == "sans") return BSX_LUA_FONT_SANS;
        if (sv == "bold") return BSX_LUA_FONT_BOLD;
        if (sv == "impact") return BSX_LUA_FONT_IMPACT;
        if (sv == "serif") return BSX_LUA_FONT_SERIF;
        if (sv == "mono") return BSX_LUA_FONT_MONO;
        if (sv == "condensed") return BSX_LUA_FONT_CONDENSED;
        if (sv == "black") return BSX_LUA_FONT_BLACK;
        if (sv == "fantasy") return BSX_LUA_FONT_FANTASY;
        if (sv == "cinematic") return BSX_LUA_FONT_CINEMATIC;
        if (sv == "gothic") return BSX_LUA_FONT_GOTHIC;
        if (sv == "tactical") return BSX_LUA_FONT_TACTICAL;
        if (sv == "display") return BSX_LUA_FONT_DISPLAY;
        if (sv == "medieval") return BSX_LUA_FONT_MEDIEVAL;
        if (sv == "wide") return BSX_LUA_FONT_WIDE;
        if (sv == "clean") return BSX_LUA_FONT_CLEAN;
        if (sv == "custom") return BSX_LUA_FONT_CUSTOM;
    }
    return static_cast<uint8_t>(luaL_error(L, "font must be default, sans, bold, impact, serif, mono, condensed, black, fantasy, cinematic, gothic, tactical, display, medieval, wide, clean, custom, or 0..16"));
}

uint8_t parse_draw_text_style(lua_State* L, int idx) {
    if (lua_isnoneornil(L, idx)) return BSX_LUA_TEXT_STYLE_NONE;
    const int t = lua_type(L, idx);
    if (t == LUA_TNUMBER) {
        const double v = lua_tonumber(L, idx);
        if (!std::isfinite(v) || v != std::floor(v) || v < 0.0 || v > double(BSX_LUA_TEXT_STYLE_HEAVY_OUTLINE))
            luaL_error(L, "text style must be none, shadow, outline, heavy, or 0..3");
        return static_cast<uint8_t>(v);
    }
    if (t == LUA_TSTRING) {
        std::size_t len = 0;
        const char* s = lua_tolstring(L, idx, &len);
        const std::string_view sv(s ? s : "", len);
        if (sv == "none") return BSX_LUA_TEXT_STYLE_NONE;
        if (sv == "shadow") return BSX_LUA_TEXT_STYLE_SHADOW;
        if (sv == "outline") return BSX_LUA_TEXT_STYLE_OUTLINE;
        if (sv == "heavy" || sv == "heavy_outline") return BSX_LUA_TEXT_STYLE_HEAVY_OUTLINE;
    }
    return static_cast<uint8_t>(luaL_error(L, "text style must be none, shadow, outline, heavy, or 0..3"));
}

int draw_text(lua_State* L) {
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const float x1 = static_cast<float>(check_coord(L, 1));
    const float y1 = static_cast<float>(check_coord(L, 2));
    const auto txt = clean_ui_string(L, 3, ui_max_text_bytes, false);
    const uint32_t col = parse_draw_color(L, 4);
    const float fscale = check_draw_font_scale(L, 5);
    const uint8_t fid = parse_draw_font(L, 6);
    const uint8_t tstyle = parse_draw_text_style(L, 7);
    Runtime::UiDrawPrimitive p;
    p.script = &s; p.generation = s.generation; p.owner = s.folder.substr(0, 63);
    p.kind = BSX_LUA_DRAW_TEXT;
    p.x1 = x1; p.y1 = y1;
    p.text.assign(txt.view());
    p.color = col; p.font_scale = fscale; p.font_id = fid; p.text_style = tstyle;
    lua_pushboolean(L, push_draw_locked(s, std::move(p)) ? 1 : 0);
    return 1;
}

int draw_world_label(lua_State* L) {
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    if (lua_type(L, 1) != LUA_TNUMBER || lua_type(L, 2) != LUA_TNUMBER || lua_type(L, 3) != LUA_TNUMBER)
        return luaL_error(L, "world_label x, y, z must be finite numbers");
    const double wx = lua_tonumber(L, 1);
    const double wy = lua_tonumber(L, 2);
    const double wz = lua_tonumber(L, 3);
    if (!std::isfinite(wx) || !std::isfinite(wy) || !std::isfinite(wz))
        return luaL_error(L, "world_label x, y, z must be finite numbers");
    const auto txt = clean_ui_string(L, 4, ui_max_text_bytes, false);
    const uint32_t col = parse_draw_color(L, 5);
    const float fscale = check_draw_font_scale(L, 6);
    const uint8_t fid = parse_draw_font(L, 7);
    const uint8_t tstyle = parse_draw_text_style(L, 8);
    double sx = 0.0, sy = 0.0, depth = 0.0;
    bool on_screen = false;
    std::string reason;
    if (!project_world_to_screen(s, wx, wy, wz, sx, sy, depth, on_screen, reason)) {
        lua_pushboolean(L, 0);
        lua_pushstring(L, reason.c_str());
        return 2;
    }
    if (!on_screen || depth <= 0.01) {
        lua_pushboolean(L, 0);
        return 1;
    }
    Runtime::UiDrawPrimitive p;
    p.script = &s; p.generation = s.generation; p.owner = s.folder.substr(0, 63);
    p.kind = BSX_LUA_DRAW_TEXT;
    p.x1 = static_cast<float>(sx);
    p.y1 = static_cast<float>(sy);
    p.color = col;
    p.font_scale = fscale;
    p.font_id = fid;
    p.text_style = tstyle;
    p.text.assign(txt.view());
    lua_pushboolean(L, push_draw_locked(s, std::move(p)) ? 1 : 0);
    return 1;
}

int draw_triangle(lua_State* L) {
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const float x1 = static_cast<float>(check_coord(L, 1));
    const float y1 = static_cast<float>(check_coord(L, 2));
    const float x2 = static_cast<float>(check_coord(L, 3));
    const float y2 = static_cast<float>(check_coord(L, 4));
    const float x3 = static_cast<float>(check_coord(L, 5));
    const float y3 = static_cast<float>(check_coord(L, 6));
    const uint32_t col = parse_draw_color(L, 7);
    const bool filled = lua_toboolean(L, 8) != 0;
    float th_f = 1.5f;
    if (!lua_isnoneornil(L, 9)) {
        const double th = luaL_checknumber(L, 9);
        if (!std::isfinite(th) || th <= 0.0 || th > 32.0) return luaL_error(L, "thickness must be in (0, 32]");
        th_f = static_cast<float>(th);
    }
    Runtime::UiDrawPrimitive p;
    p.script = &s; p.generation = s.generation; p.owner = s.folder.substr(0, 63);
    p.kind = BSX_LUA_DRAW_TRIANGLE;
    p.x1 = x1; p.y1 = y1; p.x2 = x2; p.y2 = y2; p.x3 = x3; p.y3 = y3;
    p.color = col; p.filled = filled; p.thickness = th_f;
    lua_pushboolean(L, push_draw_locked(s, std::move(p)) ? 1 : 0);
    return 1;
}

int draw_image(lua_State* L) {
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    std::size_t plen = 0;
    const char* rel = luaL_checklstring(L, 1, &plen);
    if (plen == 0 || plen > 240) return luaL_error(L, "image path must be 1..240 bytes");
    const float x = static_cast<float>(check_coord(L, 2));
    const float y = static_cast<float>(check_coord(L, 3));
    const double dw = check_coord(L, 4);
    const double dh = check_coord(L, 5);
    if (dw <= 0.0 || dh <= 0.0) return luaL_error(L, "image width and height must be positive");
    const uint32_t tint = parse_draw_color(L, 6);
    std::string err;
    if (!draw_image_locked(s, rel, plen, x, y, static_cast<float>(dw), static_cast<float>(dh), tint, err)) {
        lua_pushboolean(L, 0);
        lua_pushlstring(L, err.data(), err.size());
        return 2;
    }
    lua_pushboolean(L, 1);
    return 1;
}

uint32_t scale_abgr_alpha(uint32_t abgr, double factor) noexcept {
    const double base_a = static_cast<double>((abgr >> 24) & 0xFFu);
    int na = static_cast<int>(std::lround(base_a * factor));
    if (na < 0) na = 0;
    if (na > 255) na = 255;
    return (abgr & 0x00FFFFFFu) | (static_cast<uint32_t>(na) << 24);
}

uint32_t brighten_abgr(uint32_t abgr, double mix_white) noexcept {
    auto mix_ch = [&](int shift) -> uint32_t {
        const double ch = static_cast<double>((abgr >> shift) & 0xFFu);
        int out = static_cast<int>(std::lround(ch + (255.0 - ch) * mix_white));
        if (out < 0) out = 0;
        if (out > 255) out = 255;
        return static_cast<uint32_t>(out) << shift;
    };
    return (abgr & 0xFF000000u) | mix_ch(0) | mix_ch(8) | mix_ch(16);
}

int draw_measure_text(lua_State* L) {
    const auto txt = clean_ui_string(L, 1, ui_max_text_bytes, false);
    const double scale = static_cast<double>(check_draw_font_scale(L, 2));
    const uint8_t fid = parse_draw_font(L, 3);
    static constexpr double kAdv[BSX_LUA_FONT_COUNT] = {
        7.0, 7.6, 8.2, 7.8, 7.5, 8.8,
        7.4, 8.9, 8.0, 8.1, 7.9, 8.1,
        9.2, 8.3, 9.0, 7.8, 7.8
    };
    static constexpr double kHeight[BSX_LUA_FONT_COUNT] = {
        13.0, 16.0, 16.0, 16.0, 16.0, 16.0,
        16.0, 16.0, 16.0, 16.0, 16.0, 16.0,
        16.0, 16.0, 16.0, 16.0, 16.0
    };
    const double adv = kAdv[fid < BSX_LUA_FONT_COUNT ? fid : 0];
    const double h = kHeight[fid < BSX_LUA_FONT_COUNT ? fid : 0] * scale;
    double w = 0.0;
    const std::string_view sv = txt.view();
    for (std::size_t i = 0; i < sv.size(); ++i) {
        const unsigned char ch = static_cast<unsigned char>(sv[i]);
        if (ch >= 0x80u && ch < 0xC0u) continue; // UTF-8 continuation byte
        uint32_t cp = ch;
        if (ch >= 0xE0u && ch < 0xF0u && i + 2 < sv.size()) {
            const unsigned char b1 = static_cast<unsigned char>(sv[i + 1]);
            const unsigned char b2 = static_cast<unsigned char>(sv[i + 2]);
            if ((b1 & 0xC0u) == 0x80u && (b2 & 0xC0u) == 0x80u) {
                cp = ((ch & 0x0Fu) << 12) | ((b1 & 0x3Fu) << 6) | (b2 & 0x3Fu);
            }
        }
        const bool is_wide_cjk =
            (cp >= 0x1100u && cp <= 0x115Fu) ||
            (cp >= 0x2E80u && cp <= 0x303Eu) ||
            (cp >= 0x3040u && cp <= 0x33FFu) ||
            (cp >= 0x3400u && cp <= 0x4DBFu) ||
            (cp >= 0x4E00u && cp <= 0x9FFFu) ||
            (cp >= 0xAC00u && cp <= 0xD7AFu) ||
            (cp >= 0xF900u && cp <= 0xFAFFu) ||
            (cp >= 0xFE30u && cp <= 0xFE6Fu) ||
            (cp >= 0xFF00u && cp <= 0xFF60u) ||
            (cp >= 0xFFE0u && cp <= 0xFFE6u);
        double mult = 1.0;
        if (is_wide_cjk) {
            mult = 1.9;
        } else if (fid != BSX_LUA_FONT_MONO) {
            if (ch >= 0xC0u) {
                mult = 1.18;
            } else if (ch == ' ' || ch == 'i' || ch == 'l' || ch == 'I' || ch == 'j' || ch == 't' || ch == 'f' ||
                       ch == 'r' || ch == '.' || ch == ',' || ch == ':' || ch == ';' || ch == '!' || ch == '|' ||
                       ch == '\'' || ch == '(' || ch == ')' || ch == '[' || ch == ']') {
                mult = 0.56;
            } else if (ch == 'W' || ch == 'M' || ch == 'w' || ch == 'm' || ch == '@' || ch == '%' || ch == '&' ||
                       ch == '#') {
                mult = 1.30;
            } else if (ch >= 'A' && ch <= 'Z') {
                mult = 1.12;
            }
        }
        w += adv * mult;
    }
    lua_createtable(L, 0, 2);
    lua_pushnumber(L, w * scale); lua_setfield(L, -2, "w");
    lua_pushnumber(L, h); lua_setfield(L, -2, "h");
    return 1;
}

double check_world_coord(lua_State* L, int idx) {
    if (lua_type(L, idx) != LUA_TNUMBER) luaL_error(L, "world coordinate must be a finite number");
    const double v = lua_tonumber(L, idx);
    if (!std::isfinite(v)) luaL_error(L, "world coordinate must be a finite number");
    return v;
}

int draw_world_line(lua_State* L) {
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const double x1 = check_world_coord(L, 1), y1 = check_world_coord(L, 2), z1 = check_world_coord(L, 3);
    const double x2 = check_world_coord(L, 4), y2 = check_world_coord(L, 5), z2 = check_world_coord(L, 6);
    const uint32_t col = parse_draw_color(L, 7);
    float thick = 1.5f;
    if (!lua_isnoneornil(L, 8)) {
        const double th = luaL_checknumber(L, 8);
        if (!std::isfinite(th) || th <= 0.0 || th > 32.0) return luaL_error(L, "thickness must be in (0, 32]");
        thick = static_cast<float>(th);
    }
    CameraProjection cam;
    std::string reason;
    if (!read_camera_projection(s, cam, reason)) {
        lua_pushboolean(L, 0);
        lua_pushstring(L, reason.c_str());
        return 2;
    }
    float sx1 = 0, sy1 = 0, sx2 = 0, sy2 = 0;
    if (!project_world_segment(cam, x1, y1, z1, x2, y2, z2, sx1, sy1, sx2, sy2)) {
        lua_pushboolean(L, 0);
        return 1;
    }
    Runtime::UiDrawPrimitive p;
    p.script = &s; p.generation = s.generation; p.owner = s.folder.substr(0, 63);
    p.kind = BSX_LUA_DRAW_LINE;
    p.x1 = sx1; p.y1 = sy1; p.x2 = sx2; p.y2 = sy2;
    p.color = col; p.thickness = thick;
    lua_pushboolean(L, push_draw_locked(s, std::move(p)) ? 1 : 0);
    return 1;
}

int draw_world_circle(lua_State* L) {
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const double wx = check_world_coord(L, 1), wy = check_world_coord(L, 2), wz = check_world_coord(L, 3);
    const double radius_m = luaL_checknumber(L, 4);
    if (!std::isfinite(radius_m) || radius_m < 0.05 || radius_m > 200.0)
        return luaL_error(L, "radius_m must be finite in [0.05, 200.0]");
    const uint32_t col = parse_draw_color(L, 5);
    const bool filled = lua_toboolean(L, 6) != 0;
    float thick = 1.5f;
    if (!lua_isnoneornil(L, 7)) {
        const double th = luaL_checknumber(L, 7);
        if (!std::isfinite(th) || th <= 0.0 || th > 32.0) return luaL_error(L, "thickness must be in (0, 32]");
        thick = static_cast<float>(th);
    }
    int segments = 24;
    if (!lua_isnoneornil(L, 8)) {
        const double seg = luaL_checknumber(L, 8);
        if (!std::isfinite(seg) || seg != std::floor(seg) || seg < 8.0 || seg > 48.0)
            return luaL_error(L, "segments must be integer 8..48");
        segments = static_cast<int>(seg);
    }
    CameraProjection cam;
    std::string reason;
    if (!read_camera_projection(s, cam, reason)) {
        lua_pushboolean(L, 0);
        lua_pushstring(L, reason.c_str());
        return 2;
    }
    constexpr double kTwoPi = 6.28318530717958647692;
    const std::string owner = s.folder.substr(0, 63);
    bool emitted = false;
    if (filled) {
        auto proj_pt = [&](double px, double py, double pz, float& sx, float& sy) noexcept -> bool {
            const double dx = px - cam.cam_x, dy = py - cam.cam_y, dz = pz - cam.cam_z;
            const double zc = dx * cam.fwd_x + dy * cam.fwd_y + dz * cam.fwd_z;
            if (zc <= 0.15) return false;
            const double xc = dx * cam.right_x + dy * cam.right_y + dz * cam.right_z;
            const double yc = dx * cam.up_x + dy * cam.up_y + dz * cam.up_z;
            const double sxd = ((xc / (zc * cam.tan_half_x)) * 0.5 + 0.5) * cam.vw;
            const double syd = (0.5 - (yc / (zc * cam.tan_half_y)) * 0.5) * cam.vh;
            if (!std::isfinite(sxd) || !std::isfinite(syd) ||
                sxd < -512.0 || sxd > cam.vw + 512.0 || syd < -512.0 || syd > cam.vh + 512.0)
                return false;
            sx = static_cast<float>(sxd);
            sy = static_cast<float>(syd);
            return true;
        };
        float cx_s = 0, cy_s = 0;
        if (!proj_pt(wx, wy, wz, cx_s, cy_s)) {
            lua_pushboolean(L, 0);
            return 1;
        }
        for (int i = 0; i < segments; ++i) {
            const double a0 = (kTwoPi * i) / segments;
            const double a1 = (kTwoPi * (i + 1)) / segments;
            float ax = 0, ay = 0, bx = 0, by = 0;
            if (!proj_pt(wx + radius_m * std::cos(a0), wy, wz + radius_m * std::sin(a0), ax, ay) ||
                !proj_pt(wx + radius_m * std::cos(a1), wy, wz + radius_m * std::sin(a1), bx, by))
                continue;
            Runtime::UiDrawPrimitive p;
            p.script = &s; p.generation = s.generation; p.owner = owner;
            p.kind = BSX_LUA_DRAW_TRIANGLE;
            p.x1 = cx_s; p.y1 = cy_s; p.x2 = ax; p.y2 = ay; p.x3 = bx; p.y3 = by;
            p.color = col; p.filled = true;
            if (!push_draw_locked(s, std::move(p))) break;
            emitted = true;
        }
    } else {
        for (int i = 0; i < segments; ++i) {
            const double a0 = (kTwoPi * i) / segments;
            const double a1 = (kTwoPi * (i + 1)) / segments;
            float sx1 = 0, sy1 = 0, sx2 = 0, sy2 = 0;
            if (!project_world_segment(
                    cam,
                    wx + radius_m * std::cos(a0), wy, wz + radius_m * std::sin(a0),
                    wx + radius_m * std::cos(a1), wy, wz + radius_m * std::sin(a1),
                    sx1, sy1, sx2, sy2))
                continue;
            Runtime::UiDrawPrimitive p;
            p.script = &s; p.generation = s.generation; p.owner = owner;
            p.kind = BSX_LUA_DRAW_LINE;
            p.x1 = sx1; p.y1 = sy1; p.x2 = sx2; p.y2 = sy2;
            p.color = col; p.thickness = thick;
            if (!push_draw_locked(s, std::move(p))) break;
            emitted = true;
        }
    }
    lua_pushboolean(L, emitted ? 1 : 0);
    return 1;
}

int draw_world_sphere(lua_State* L) {
    auto& s = self(L);
    if (s.stopping) return luaL_error(L, "script is stopping");
    const double wx = check_world_coord(L, 1), wy = check_world_coord(L, 2), wz = check_world_coord(L, 3);
    const double radius_m = luaL_checknumber(L, 4);
    if (!std::isfinite(radius_m) || radius_m < 0.02 || radius_m > 100.0)
        return luaL_error(L, "radius_m must be finite in [0.02, 100.0]");
    const uint32_t col = parse_draw_color(L, 5);
    const bool filled = lua_isnoneornil(L, 6) ? true : (lua_toboolean(L, 6) != 0);
    const bool glow = lua_toboolean(L, 7) != 0;
    CameraProjection cam;
    std::string reason;
    if (!read_camera_projection(s, cam, reason)) {
        lua_pushboolean(L, 0);
        lua_pushstring(L, reason.c_str());
        return 2;
    }
    const double dx = wx - cam.cam_x, dy = wy - cam.cam_y, dz = wz - cam.cam_z;
    const double depth = dx * cam.fwd_x + dy * cam.fwd_y + dz * cam.fwd_z;
    if (depth <= 0.15) {
        lua_pushboolean(L, 0);
        return 1;
    }
    const double xc = dx * cam.right_x + dy * cam.right_y + dz * cam.right_z;
    const double yc = dx * cam.up_x + dy * cam.up_y + dz * cam.up_z;
    const double sx = ((xc / (depth * cam.tan_half_x)) * 0.5 + 0.5) * cam.vw;
    const double sy = (0.5 - (yc / (depth * cam.tan_half_y)) * 0.5) * cam.vh;
    double r_px = (radius_m * (cam.vh * 0.5 / cam.tan_half_y)) / depth;
    if (!std::isfinite(r_px)) {
        lua_pushboolean(L, 0);
        return 1;
    }
    r_px = (std::max)(1.5, (std::min)(420.0, r_px));
    const double margin = r_px * (glow ? 2.0 : 1.0) + 64.0;
    if (!std::isfinite(sx) || !std::isfinite(sy) ||
        sx < -margin || sx > cam.vw + margin || sy < -margin || sy > cam.vh + margin) {
        lua_pushboolean(L, 0);
        return 1;
    }
    const std::string owner = s.folder.substr(0, 63);
    auto push_c = [&](double rad, uint32_t c, bool is_filled, float th) -> bool {
        Runtime::UiDrawPrimitive p;
        p.script = &s; p.generation = s.generation; p.owner = owner;
        p.kind = BSX_LUA_DRAW_CIRCLE;
        p.x1 = static_cast<float>(sx);
        p.y1 = static_cast<float>(sy);
        p.radius = static_cast<float>((std::max)(1.0, (std::min)(4096.0, rad)));
        p.color = c;
        p.filled = is_filled;
        p.thickness = th;
        return push_draw_locked(s, std::move(p));
    };
    bool ok = false;
    if (glow) {
        if (push_c(r_px * 1.9, scale_abgr_alpha(col, 0.22), true, 1.0f)) ok = true;
        (void)push_c(r_px * 1.35, scale_abgr_alpha(col, 0.45), true, 1.0f);
    }
    if (push_c(r_px, col, filled, filled ? 1.0f : 1.8f)) ok = true;
    if (glow && filled) {
        (void)push_c((std::max)(1.2, r_px * 0.45), brighten_abgr(col, 0.55), true, 1.0f);
    }
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

struct McmStringsRow {
    const char* code;
    const char* option;
    const char* default_item;
    const char* reset;
    const char* save;
    const char* saved;
    const char* save_failed;
};

constexpr McmStringsRow kMcmStrings[15] = {
    {"ENG", "Option {n}", "Default", "Reset Defaults", "Save INI", "Saved {title} settings", "Save failed: {err}"},
    {"GER", "Option {n}", "Standard", "Standardwerte", "INI speichern", "Einstellungen f\xC3\xBCr {title} gespeichert", "Speichern fehlgeschlagen: {err}"},
    {"FRE", "Option {n}", "Par d\xC3\xA9""faut", "R\xC3\xA9initialiser", "Enregistrer INI", "Param\xC3\xA8tres de {title} enregistr\xC3\xA9s", "\xC3\x89""chec de l'enregistrement : {err}"},
    {"SPA-ES", "Opci\xC3\xB3n {n}", "Predeterminado", "Restablecer", "Guardar INI", "Ajustes de {title} guardados", "Error al guardar: {err}"},
    {"SPA-MX", "Opci\xC3\xB3n {n}", "Predeterminado", "Restablecer", "Guardar INI", "Configuraci\xC3\xB3n de {title} guardada", "Error al guardar: {err}"},
    {"ITA", "Opzione {n}", "Predefinito", "Ripristina", "Salva INI", "Impostazioni di {title} salvate", "Salvataggio non riuscito: {err}"},
    {"POL", "Opcja {n}", "Domy\xC5\x9Blne", "Przywr\xC3\xB3\xC4\x87 domy\xC5\x9Blne", "Zapisz INI", "Zapisano ustawienia: {title}", "B\xC5\x82\xC4\x85""d zapisu: {err}"},
    {"POR-BR", "Op\xC3\xA7\xC3\xA3o {n}", "Padr\xC3\xA3o", "Restaurar padr\xC3\xB5""es", "Salvar INI", "Configura\xC3\xA7\xC3\xB5""es de {title} salvas", "Falha ao salvar: {err}"},
    {"RUS", "\xD0\x9F\xD0\xB0\xD1\x80\xD0\xB0\xD0\xBC\xD0\xB5\xD1\x82\xD1\x80 {n}", "\xD0\x9F\xD0\xBE \xD1\x83\xD0\xBC\xD0\xBE\xD0\xBB\xD1\x87\xD0\xB0\xD0\xBD\xD0\xB8\xD1\x8E", "\xD0\xA1\xD0\xB1\xD1\x80\xD0\xBE\xD1\x81\xD0\xB8\xD1\x82\xD1\x8C", "\xD0\xA1\xD0\xBE\xD1\x85\xD1\x80\xD0\xB0\xD0\xBD\xD0\xB8\xD1\x82\xD1\x8C INI", "\xD0\x9D\xD0\xB0\xD1\x81\xD1\x82\xD1\x80\xD0\xBE\xD0\xB9\xD0\xBA\xD0\xB8 {title} \xD1\x81\xD0\xBE\xD1\x85\xD1\x80\xD0\xB0\xD0\xBD\xD0\xB5\xD0\xBD\xD1\x8B", "\xD0\x9E\xD1\x88\xD0\xB8\xD0\xB1\xD0\xBA\xD0\xB0 \xD1\x81\xD0\xBE\xD1\x85\xD1\x80\xD0\xB0\xD0\xBD\xD0\xB5\xD0\xBD\xD0\xB8\xD1\x8F: {err}"},
    {"TUR", "Se\xC3\xA7""enek {n}", "Varsay\xC4\xB1lan", "Varsay\xC4\xB1lanlar\xC4\xB1 S\xC4\xB1""f\xC4\xB1rla", "INI Kaydet", "{title} ayarlar\xC4\xB1 kaydedildi", "Kaydetme ba\xC5\x9F""ar\xC4\xB1s\xC4\xB1z: {err}"},
    {"JPN", "\xE3\x82\xAA\xE3\x83\x97\xE3\x82\xB7\xE3\x83\xA7\xE3\x83\xB3 {n}", "\xE3\x83\x87\xE3\x83\x95\xE3\x82\xA9\xE3\x83\xAB\xE3\x83\x88", "\xE3\x83\x87\xE3\x83\x95\xE3\x82\xA9\xE3\x83\xAB\xE3\x83\x88\xE3\x81\xAB\xE6\x88\xBB\xE3\x81\x99", "INI\xE3\x82\x92\xE4\xBF\x9D\xE5\xAD\x98", "{title} \xE3\x81\xAE\xE8\xA8\xAD\xE5\xAE\x9A\xE3\x82\x92\xE4\xBF\x9D\xE5\xAD\x98\xE3\x81\x97\xE3\x81\xBE\xE3\x81\x97\xE3\x81\x9F", "\xE4\xBF\x9D\xE5\xAD\x98\xE3\x81\xAB\xE5\xA4\xB1\xE6\x95\x97\xE3\x81\x97\xE3\x81\xBE\xE3\x81\x97\xE3\x81\x9F: {err}"},
    {"KOR", "\xEC\x98\xB5\xEC\x85\x98 {n}", "\xEA\xB8\xB0\xEB\xB3\xB8\xEA\xB0\x92", "\xEA\xB8\xB0\xEB\xB3\xB8\xEA\xB0\x92 \xEB\xB3\xB5\xEC\x9B\x90", "INI \xEC\xA0\x80\xEC\x9E\xA5", "{title} \xEC\x84\xA4\xEC\xA0\x95\xEC\x9D\xB4 \xEC\xA0\x80\xEC\x9E\xA5\xEB\x90\x98\xEC\x97\x88\xEC\x8A\xB5\xEB\x8B\x88\xEB\x8B\xA4", "\xEC\xA0\x80\xEC\x9E\xA5 \xEC\x8B\xA4\xED\x8C\xA8: {err}"},
    {"ZHO-CN", "\xE9\x80\x89\xE9\xA1\xB9 {n}", "\xE9\xBB\x98\xE8\xAE\xA4", "\xE6\x81\xA2\xE5\xA4\x8D\xE9\xBB\x98\xE8\xAE\xA4", "\xE4\xBF\x9D\xE5\xAD\x98 INI", "\xE5\xB7\xB2\xE4\xBF\x9D\xE5\xAD\x98 {title} \xE8\xAE\xBE\xE7\xBD\xAE", "\xE4\xBF\x9D\xE5\xAD\x98\xE5\xA4\xB1\xE8\xB4\xA5\xEF\xBC\x9A{err}"},
    {"ZHO-TW", "\xE9\x81\xB8\xE9\xA0\x85 {n}", "\xE9\xA0\x90\xE8\xA8\xAD", "\xE9\x87\x8D\xE8\xA8\xAD\xE9\xA0\x90\xE8\xA8\xAD\xE5\x80\xBC", "\xE5\x84\xB2\xE5\xAD\x98 INI", "\xE5\xB7\xB2\xE5\x84\xB2\xE5\xAD\x98 {title} \xE8\xA8\xAD\xE5\xAE\x9A", "\xE5\x84\xB2\xE5\xAD\x98\xE5\xA4\xB1\xE6\x95\x97\xEF\xBC\x9A{err}"},
    {"ARA", "\xD8\xA7\xD9\x84\xD8\xAE\xD9\x8A\xD8\xA7\xD8\xB1 {n}", "\xD8\xA7\xD9\x81\xD8\xAA\xD8\xB1\xD8\xA7\xD8\xB6\xD9\x8A", "\xD8\xA5\xD8\xB9\xD8\xA7\xD8\xAF\xD8\xA9 \xD8\xA7\xD9\x84\xD8\xA7\xD9\x81\xD8\xAA\xD8\xB1\xD8\xA7\xD8\xB6\xD9\x8A", "\xD8\xAD\xD9\x81\xD8\xB8 INI", "\xD8\xAA\xD9\x85 \xD8\xAD\xD9\x81\xD8\xB8 \xD8\xA5\xD8\xB9\xD8\xAF\xD8\xA7\xD8\xAF\xD8\xA7\xD8\xAA {title}", "\xD9\x81\xD8\xB4\xD9\x84 \xD8\xA7\xD9\x84\xD8\xAD\xD9\x81\xD8\xB8: {err}"},
};

void push_mcm_l10n_table(lua_State* L) {
    lua_createtable(L, 0, 15);
    for (const auto& row : kMcmStrings) {
        lua_createtable(L, 0, 6);
        lua_pushstring(L, row.option);       lua_setfield(L, -2, "option");
        lua_pushstring(L, row.default_item); lua_setfield(L, -2, "default_item");
        lua_pushstring(L, row.reset);        lua_setfield(L, -2, "reset");
        lua_pushstring(L, row.save);         lua_setfield(L, -2, "save");
        lua_pushstring(L, row.saved);        lua_setfield(L, -2, "saved");
        lua_pushstring(L, row.save_failed);  lua_setfield(L, -2, "save_failed");
        lua_setfield(L, -2, row.code);
    }
}

const char kMcmLuaBuilder[] = R"lua(
local bsx, mcm_l10n = ...
local function clamp_utf8(s, max_b)
    if #s <= max_b then return s end
    local n = max_b
    while n > 0 do
        local b = string.byte(s, n + 1)
        if not b or b < 128 or b >= 192 then break end
        n = n - 1
    end
    return string.sub(s, 1, n)
end
local function fmt_str(tmpl, vars)
    return (string.gsub(tmpl, "{([%w_%.%-]+)}", function(k)
        local v = vars[k]
        if v == nil then return "{" .. k .. "}" end
        return tostring(v)
    end))
end
local function active_l10n(opts)
    local lang = "ENG"
    if bsx.i18n and bsx.i18n.language then
        local ok, code = pcall(bsx.i18n.language)
        if ok and type(code) == "string" then lang = code end
    end
    local base = mcm_l10n[lang] or mcm_l10n.ENG
    local ov = type(opts.labels) == "table" and opts.labels or nil
    return function(k, vars)
        local tmpl = (ov and type(ov[k]) == "string" and ov[k]) or base[k] or mcm_l10n.ENG[k] or k
        if vars then return fmt_str(tmpl, vars) end
        return tmpl
    end
end
return function(title_or_opts, schema)
    local builder_fn = nil
    if type(title_or_opts) == "function" then
        builder_fn = title_or_opts
        title_or_opts, schema = builder_fn()
    end
    local function normalize_args(t_or_o, sch)
        local o = type(t_or_o) == "table" and t_or_o or { title = t_or_o }
        assert(type(o.title) == "string" and #o.title > 0, "bsx.ui.mcm requires a non-empty title")
        assert(type(sch) == "table", "bsx.ui.mcm requires a schema array")
        return o, sch
    end
    local opts, cur_schema = normalize_args(title_or_opts, schema)
    local panel = opts.hud and bsx.ui.hud(opts.title, opts) or bsx.ui.panel(opts.title)
    local values, items_by_key = {}, {}

    local function apply_width(it)
        if type(it.width) == "number" and panel.set_next_width then
            pcall(panel.set_next_width, panel, it.width)
        end
    end

    local function read_cfg(sec, key, kind, def_v)
        local cfg = bsx.config
        if not cfg then return def_v end
        if kind == "checkbox" and cfg.bool then return cfg.bool(sec, key, def_v == true)
        elseif kind == "slider" and cfg.float then return cfg.float(sec, key, tonumber(def_v) or 0)
        elseif (kind == "combo" or kind == "listbox") and cfg.int then return cfg.int(sec, key, math.floor(tonumber(def_v) or 1))
        elseif (kind == "hotkey" or kind == "input_text" or kind == "color") and cfg.string then
            return cfg.string(sec, key, type(def_v) == "string" and def_v or "#FFFFFFFF")
        end
        return def_v
    end

    local function write_cfg(sec, key, v)
        local cfg = bsx.config
        if cfg and cfg.set and key then
            pcall(cfg.set, sec, key, v)
        end
    end

    local ctrl = { panel = panel }
    local function norm_color(v)
        if type(v) == "string" then
            local h = v:match("^#?([%da-fA-F]+)$")
            if h and (#h == 6 or #h == 8) then
                if #h == 6 then h = h .. "FF" end
                h = "#" .. string.upper(h)
                local r = (tonumber(h:sub(2, 3), 16) or 255) / 255
                local g = (tonumber(h:sub(4, 5), 16) or 255) / 255
                local b = (tonumber(h:sub(6, 7), 16) or 255) / 255
                local a = (tonumber(h:sub(8, 9), 16) or 255) / 255
                return { r = r, g = g, b = b, a = a, hex = h }, h
            end
        elseif type(v) == "table" then
            local r = tonumber(v.r or v[1]) or 1
            local g = tonumber(v.g or v[2]) or 1
            local b = tonumber(v.b or v[3]) or 1
            local a = tonumber(v.a or v[4]) or 1
            if r > 1 or g > 1 or b > 1 or a > 1 then
                r, g, b, a = r / 255, g / 255, b / 255, (tonumber(v.a or v[4]) and (a / 255) or 1)
            end
            local c = function(x) return math.max(0, math.min(255, math.floor(x * 255 + 0.5))) end
            local h = string.format("#%02X%02X%02X%02X", c(r), c(g), c(b), c(a))
            return { r = r, g = g, b = b, a = a, hex = h }, h
        end
        return { r = 1, g = 1, b = 1, a = 1, hex = "#FFFFFFFF" }, "#FFFFFFFF"
    end
    function ctrl.get(k) return values[k] end
    function ctrl.set(k, v)
        local entry = items_by_key[k]
        if not entry then return false end
        if entry.spec.type == "color" then
            local rgba, hex = norm_color(v)
            values[k] = hex
            panel:set_value(entry.wid, hex)
            write_cfg(entry.sec, k, hex)
            if type(entry.spec.on_change) == "function" then entry.spec.on_change(rgba, hex) end
            return true
        end
        values[k] = v
        panel:set_value(entry.wid, v)
        write_cfg(entry.sec, k, v)
        if type(entry.spec.on_change) == "function" then
            if entry.spec.type == "combo" and type(entry.spec.items) == "table" then
                entry.spec.on_change(v, entry.spec.items[v])
            elseif entry.spec.type == "listbox" and type(entry.spec.items) == "table" then
                local raw_it = entry.spec.items[v]
                if type(raw_it) == "table" then
                    entry.spec.on_change(v, raw_it.label, raw_it.category)
                else
                    entry.spec.on_change(v, raw_it, nil)
                end
            else
                entry.spec.on_change(v)
            end
        end
        return true
    end
    function ctrl.reset()
        for k, entry in pairs(items_by_key) do
            local def_v = entry.spec.default
            if entry.spec.type == "checkbox" then def_v = def_v == true
            elseif entry.spec.type == "slider" then def_v = tonumber(def_v) or tonumber(entry.spec.min) or 0
            elseif entry.spec.type == "combo" then def_v = math.floor(tonumber(def_v) or 1)
            elseif entry.spec.type == "listbox" then
                local list = type(entry.spec.items) == "table" and entry.spec.items or {}
                def_v = #list > 0 and math.max(1, math.min(#list, math.floor(tonumber(def_v) or 1))) or 0
            elseif entry.spec.type == "color" then def_v = type(def_v) == "table" and def_v or tostring(def_v or "#FFFFFFFF")
            else def_v = tostring(def_v or "") end
            ctrl.set(k, def_v)
        end
    end
    function ctrl.save()
        local cfg = bsx.config
        if cfg and cfg.save then return cfg.save() end
        return nil, "config.save unavailable"
    end

    local function populate(preserve_values)
        local def_section = type(opts.section) == "string" and #opts.section > 0 and opts.section or "Main"
        local tr = active_l10n(opts)
        if type(opts.theme) == "table" and panel.set_theme then
            pcall(panel.set_theme, panel, opts.theme)
        end
        items_by_key = {}
        local open_sec = false
        for i = 1, #cur_schema do
            local it = cur_schema[i]
            local kind = type(it) == "table" and it.type or "text"
            local sec = (type(it.section) == "string" and #it.section > 0) and it.section or def_section
            local label = tostring(it.label or it.key or tr("option", { n = i }))
            if kind == "section" then
                if open_sec then panel:end_section() end
                panel:section(label, it.open ~= false)
                open_sec = true
            elseif kind == "separator" then
                panel:separator()
            elseif kind == "text" then
                panel:text(label)
            elseif kind == "button" then
                apply_width(it)
                panel:button(label, function()
                    if type(it.on_click) == "function" then it.on_click() end
                end)
            elseif kind == "checkbox" then
                local val = (preserve_values and it.key and values[it.key] ~= nil) and values[it.key] or read_cfg(sec, it.key, kind, it.default == true)
                if it.key then values[it.key] = val end
                apply_width(it)
                local wid = panel:checkbox(label, val == true, function(next_v)
                    if it.key then values[it.key] = next_v; write_cfg(sec, it.key, next_v) end
                    if type(it.on_change) == "function" then it.on_change(next_v) end
                end)
                if it.key then items_by_key[it.key] = { spec = it, sec = sec, wid = wid } end
            elseif kind == "slider" then
                local lo = tonumber(it.min) or 0
                local hi = tonumber(it.max) or 10
                local raw_v = (preserve_values and it.key and values[it.key] ~= nil) and values[it.key] or read_cfg(sec, it.key, kind, tonumber(it.default) or lo)
                local val = tonumber(raw_v) or lo
                if it.key then values[it.key] = val end
                apply_width(it)
                local wid = panel:slider(label, lo, hi, val, function(next_v)
                    if it.key then values[it.key] = next_v; write_cfg(sec, it.key, next_v) end
                    if type(it.on_change) == "function" then it.on_change(next_v) end
                end)
                if it.key then items_by_key[it.key] = { spec = it, sec = sec, wid = wid } end
            elseif kind == "combo" then
                local list = type(it.items) == "table" and it.items or { tr("default_item") }
                local raw_v = (preserve_values and it.key and values[it.key] ~= nil) and values[it.key] or read_cfg(sec, it.key, kind, it.default or 1)
                local idx = math.max(1, math.min(#list, math.floor(tonumber(raw_v) or 1)))
                if it.key then values[it.key] = idx end
                apply_width(it)
                local wid = panel:combo(label, list, idx, function(next_idx, text_v)
                    if it.key then values[it.key] = next_idx; write_cfg(sec, it.key, next_idx) end
                    if type(it.on_change) == "function" then it.on_change(next_idx, text_v) end
                end)
                if it.key then items_by_key[it.key] = { spec = it, sec = sec, wid = wid } end
            elseif kind == "listbox" then
                local list = type(it.items) == "table" and it.items or {}
                local raw_v = (preserve_values and it.key and values[it.key] ~= nil) and values[it.key] or read_cfg(sec, it.key, kind, it.default or 1)
                local idx = #list > 0 and math.max(1, math.min(#list, math.floor(tonumber(raw_v) or 1))) or 0
                if it.key then values[it.key] = idx end
                apply_width(it)
                local wid = panel:listbox(label, list, {
                    selected = idx,
                    height = tonumber(it.height) or 200,
                    searchable = it.searchable ~= false,
                }, function(next_idx, text_v, cat_v)
                    if it.key then values[it.key] = next_idx; write_cfg(sec, it.key, next_idx) end
                    if type(it.on_change) == "function" then it.on_change(next_idx, text_v, cat_v) end
                end)
                if it.key then items_by_key[it.key] = { spec = it, sec = sec, wid = wid } end
            elseif kind == "hotkey" then
                local raw_v = (preserve_values and it.key and values[it.key] ~= nil) and values[it.key] or read_cfg(sec, it.key, kind, it.default or "")
                local chord = tostring(raw_v)
                if it.key then values[it.key] = chord end
                apply_width(it)
                local wid = panel:hotkey(label, chord, function(next_c)
                    if it.key then values[it.key] = next_c; write_cfg(sec, it.key, next_c) end
                    if type(it.on_change) == "function" then it.on_change(next_c) end
                end)
                if it.key then items_by_key[it.key] = { spec = it, sec = sec, wid = wid } end
            elseif kind == "input_text" then
                local raw_v = (preserve_values and it.key and values[it.key] ~= nil) and values[it.key] or read_cfg(sec, it.key, kind, it.default or "")
                local txt = tostring(raw_v)
                if it.key then values[it.key] = txt end
                apply_width(it)
                local wid = panel:input_text(label, txt, function(next_t)
                    if it.key then values[it.key] = next_t; write_cfg(sec, it.key, next_t) end
                    if type(it.on_change) == "function" then it.on_change(next_t) end
                end, { live = it.live == true })
                if it.key then items_by_key[it.key] = { spec = it, sec = sec, wid = wid } end
            elseif kind == "color" then
                local cval = (preserve_values and it.key and values[it.key] ~= nil) and values[it.key] or read_cfg(sec, it.key, kind, it.default or "#FFFFFFFF")
                if it.key then values[it.key] = cval end
                apply_width(it)
                local wid = panel:color(label, cval, function(rgba, hex)
                    if it.key then values[it.key] = hex; write_cfg(sec, it.key, hex) end
                    if type(it.on_change) == "function" then it.on_change(rgba, hex) end
                end)
                if it.key then items_by_key[it.key] = { spec = it, sec = sec, wid = wid } end
            end
        end
        if open_sec then panel:end_section() end
        panel:separator()
        panel:button(tr("reset"), ctrl.reset)
        panel:same_line()
        panel:button(tr("save"), function()
            local ok, err = ctrl.save()
            if ok and bsx.ui.toast then
                bsx.ui.toast(clamp_utf8(tr("saved", { title = opts.title }), 159), { level = "ok" })
            elseif not ok and bsx.ui.toast then
                bsx.ui.toast(clamp_utf8(tr("save_failed", { err = tostring(err or "unavailable") }), 159), { level = "warn" })
            end
        end)
    end

    function ctrl.rebuild(next_title_or_opts, next_schema)
        if not panel:active() then return false end
        if next_title_or_opts ~= nil or next_schema ~= nil then
            opts, cur_schema = normalize_args(next_title_or_opts ~= nil and next_title_or_opts or opts,
                                              next_schema ~= nil and next_schema or cur_schema)
        end
        if panel.set_title then
            panel:set_title(opts.title)
        end
        panel:clear()
        populate(true)
        return true
    end

    populate(false)

    if builder_fn and bsx.on then
        local handle = nil
        handle = bsx.on("language_changed", function()
            if not panel:active() then
                if handle and handle.cancel then pcall(handle.cancel, handle) end
                return
            end
            local next_o, next_s = builder_fn()
            ctrl.rebuild(next_o, next_s)
        end)
        ctrl.language_handle = handle
    end

    return ctrl
end
)lua";
} // namespace

void setup_ui_module(lua_State* L, int bsx_table) {
    register_panel_type(L);
    const int abs = bsx_table > 0 ? bsx_table : lua_gettop(L) + bsx_table + 1;
    lua_newtable(L);
    lua_pushcfunction(L, ui_panel_create); lua_setfield(L, -2, "panel");
    lua_pushcfunction(L, ui_hud_create); lua_setfield(L, -2, "hud");
    lua_pushcfunction(L, ui_toast_push); lua_setfield(L, -2, "toast");
    lua_pushcfunction(L, ui_mouse); lua_setfield(L, -2, "mouse");
    if (luaL_loadbuffer(L, kMcmLuaBuilder, sizeof(kMcmLuaBuilder) - 1, "=bsx.ui.mcm") == 0) {
        lua_pushvalue(L, abs);
        push_mcm_l10n_table(L);
        if (lua_pcall(L, 2, 1, 0) == 0) {
            lua_setfield(L, -2, "mcm");
        } else {
            lua_pop(L, 1);
        }
    } else {
        lua_pop(L, 1);
    }
    lua_setfield(L, abs, "ui");
    lua_newtable(L);
    lua_pushcfunction(L, draw_clear); lua_setfield(L, -2, "clear");
    lua_pushcfunction(L, draw_line); lua_setfield(L, -2, "line");
    lua_pushcfunction(L, draw_rect); lua_setfield(L, -2, "rect");
    lua_pushcfunction(L, draw_circle); lua_setfield(L, -2, "circle");
    lua_pushcfunction(L, draw_text); lua_setfield(L, -2, "text");
    lua_pushcfunction(L, draw_world_label); lua_setfield(L, -2, "world_label");
    lua_pushcfunction(L, draw_triangle); lua_setfield(L, -2, "triangle");
    lua_pushcfunction(L, draw_image); lua_setfield(L, -2, "image");
    lua_pushcfunction(L, draw_measure_text); lua_setfield(L, -2, "measure_text");
    lua_pushcfunction(L, draw_world_line); lua_setfield(L, -2, "world_line");
    lua_pushcfunction(L, draw_world_circle); lua_setfield(L, -2, "world_circle");
    lua_pushcfunction(L, draw_world_sphere); lua_setfield(L, -2, "world_sphere");
    lua_setfield(L, abs, "draw");
}

void deliver_ui_actions(Runtime& runtime) {
    std::vector<Runtime::UiAction> batch;
    {
        std::lock_guard<std::mutex> lock(runtime.ui_mutex);
        if (runtime.ui_actions.empty()) return;
        batch.swap(runtime.ui_actions);
    }
    for (const auto& act : batch) {
        Script* target = nullptr;
        UiActionCall call{};
        {
            std::lock_guard<std::mutex> lock(runtime.ui_mutex);
            for (auto& p : runtime.ui_panels) {
                if (p.panel_id != act.panel_id) continue;
                if (!p.script || p.script->generation != p.generation || !p.script->state_on.load(std::memory_order_acquire) ||
                    p.script->stopping || p.script->paused.load(std::memory_order_relaxed) || !p.script->L) break;
                for (auto& w : p.widgets) {
                    if (w.widget_id != act.widget_id || w.kind != act.kind) continue;
                    if (act.kind == BSX_LUA_UI_CHECKBOX) w.bool_value = act.bool_value;
                    else if ((act.kind == BSX_LUA_UI_SLIDER || act.kind == BSX_LUA_UI_DRAG_FLOAT) && std::isfinite(act.float_value))
                        w.float_value = (std::max)(w.min_value, (std::min)(w.max_value, act.float_value));
                    else if (act.kind == BSX_LUA_UI_COMBO && act.int_value >= 0 && act.int_value < w.item_count)
                        w.int_value = act.int_value;
                    else if (act.kind == BSX_LUA_UI_LISTBOX && act.int_value >= 0 &&
                             static_cast<std::size_t>(act.int_value) < w.list_items.size())
                        w.int_value = act.int_value;
                    else if (act.kind == BSX_LUA_UI_INPUT_TEXT || act.kind == BSX_LUA_UI_HOTKEY || act.kind == BSX_LUA_UI_MULTILINE)
                        w.text_value = act.text_value;
                    else if (act.kind == BSX_LUA_UI_COLOR_PICKER) {
                        for (int ci = 0; ci < 4; ++ci) w.color[ci] = act.color[ci];
                    }
                    if (w.callback_ref != LUA_NOREF) {
                        target = p.script;
                        call = {p.script, w.callback_ref, act.kind, w.bool_value, w.float_value, w.int_value};
                        for (int ci = 0; ci < 4; ++ci) call.color[ci] = w.color[ci];
                        if (act.kind == BSX_LUA_UI_COMBO) {
                            const auto item = (!w.list_items.empty() && w.int_value >= 0 &&
                                static_cast<std::size_t>(w.int_value) < w.list_items.size())
                                ? std::string_view(w.list_items[static_cast<std::size_t>(w.int_value)])
                                : combo_item_at(w.items_nul, w.int_value);
                            call.text_len = (std::min)(item.size(), std::size_t(BSX_LUA_UI_MAX_TEXT - 1));
                            if (call.text_len) std::memcpy(call.text_value, item.data(), call.text_len);
                            call.text_value[call.text_len] = 0;
                        } else if (act.kind == BSX_LUA_UI_LISTBOX && w.int_value >= 0 &&
                                   static_cast<std::size_t>(w.int_value) < w.list_items.size()) {
                            std::string_view item_label, item_cat;
                            split_listbox_entry(w.list_items[static_cast<std::size_t>(w.int_value)], item_label, item_cat);
                            call.text_len = (std::min)(item_label.size(), std::size_t(BSX_LUA_UI_MAX_TEXT - 1));
                            if (call.text_len) std::memcpy(call.text_value, item_label.data(), call.text_len);
                            call.text_value[call.text_len] = 0;
                            if (!item_cat.empty()) {
                                call.has_extra = true;
                                call.extra_len = (std::min)(item_cat.size(), std::size_t(BSX_LUA_UI_MAX_TEXT - 1));
                                if (call.extra_len) std::memcpy(call.extra_value, item_cat.data(), call.extra_len);
                                call.extra_value[call.extra_len] = 0;
                            }
                        } else if (act.kind == BSX_LUA_UI_INPUT_TEXT || act.kind == BSX_LUA_UI_HOTKEY || act.kind == BSX_LUA_UI_MULTILINE) {
                            call.text_len = (std::min)(w.text_value.size(), std::size_t(BSX_LUA_UI_MAX_TEXT - 1));
                            if (call.text_len) std::memcpy(call.text_value, w.text_value.data(), call.text_len);
                            call.text_value[call.text_len] = 0;
                        }
                    }
                    break;
                }
                break;
            }
        }
        if (target && call.ref != LUA_NOREF) {
            (void)target->run_protected(ui_action_body, &call, nullptr);
        }
    }
}

void cleanup_ui(Script& s) {
    std::vector<int> dead_refs;
    {
        std::lock_guard<std::mutex> lock(s.owner.ui_mutex);
        std::vector<uint64_t> removed_ids;
        auto& panels = s.owner.ui_panels;
        for (auto it = panels.begin(); it != panels.end();) {
            if (it->script == &s) {
                removed_ids.push_back(it->panel_id);
                for (const auto& w : it->widgets) {
                    if (w.callback_ref != LUA_NOREF) dead_refs.push_back(w.callback_ref);
                }
                it = panels.erase(it);
            } else ++it;
        }
        if (!removed_ids.empty()) {
            auto& q = s.owner.ui_actions;
            q.erase(std::remove_if(q.begin(), q.end(), [&](const auto& a) {
                return std::find(removed_ids.begin(), removed_ids.end(), a.panel_id) != removed_ids.end();
            }), q.end());
        }
        auto& toasts = s.owner.ui_toasts;
        toasts.erase(std::remove_if(toasts.begin(), toasts.end(),
            [&](const Runtime::UiToast& t) { return t.script == &s; }), toasts.end());
        auto& draws = s.owner.ui_draws;
        draws.erase(std::remove_if(draws.begin(), draws.end(),
            [&](const Runtime::UiDrawPrimitive& d) { return d.script == &s; }), draws.end());
        s.draw_count = 0;
        if (!s.owner.in_frame_dispatch) s.owner.ui_draws_published = draws;
        auto& texs = s.owner.ui_textures;
        texs.erase(std::remove_if(texs.begin(), texs.end(),
            [&](const Runtime::DecodedTexture& t) { return t.script == &s; }), texs.end());
    }
    unref_callbacks(s.L, dead_refs);
}

void Runtime::init_ui_service() {
    toast_api = {
        sizeof(toast_api), BSX_LUA_TOAST_VERSION, this,
        [](void* context, bsx_lua_toast_v1* out, size_t capacity) -> size_t {
            try {
                if (!context) return 0;
                auto& r = *static_cast<Runtime*>(context);
                std::lock_guard<std::mutex> lock(r.ui_mutex);
                const auto now = Clock::now();
                r.ui_toasts.erase(std::remove_if(r.ui_toasts.begin(), r.ui_toasts.end(),
                    [&](const UiToast& t) { return t.expires_at <= now; }), r.ui_toasts.end());
                if (out && capacity) {
                    const auto n = (std::min)(capacity, r.ui_toasts.size());
                    for (std::size_t i = 0; i < n; ++i) {
                        const auto& src = r.ui_toasts[i];
                        auto& dst = out[i];
                        std::memset(&dst, 0, sizeof(dst));
                        dst.toast_id = src.toast_id;
                        dst.level = src.level;
                        const auto rem = std::chrono::duration_cast<std::chrono::milliseconds>(src.expires_at - now).count();
                        dst.remaining_ms = rem > 0 ? static_cast<uint32_t>(rem) : 1u;
                        dst.duration_ms = src.duration_ms;
                        copy_cstr(dst.owner, src.owner);
                        copy_cstr(dst.text, src.text);
                    }
                }
                return r.ui_toasts.size();
            } catch (...) { return 0; }
        }
    };
    draw_api = {
        sizeof(draw_api), BSX_LUA_DRAW_VERSION, this,
        [](void* context, bsx_lua_draw_primitive_v1* out, size_t capacity) -> size_t {
            return snapshot_draws_filtered(context, out, capacity, [](const auto&, auto&) {});
        },
        [](void* context, float width, float height) {
            if (!context) return;
            auto& r = *static_cast<Runtime*>(context);
            if (std::isfinite(width) && width >= 64.0f && width <= 16384.0f)
                r.viewport_w.store(width, std::memory_order_release);
            if (std::isfinite(height) && height >= 64.0f && height <= 16384.0f)
                r.viewport_h.store(height, std::memory_order_release);
        }
    };
    draw_v2_api = {
        sizeof(draw_v2_api), BSX_LUA_DRAW_V2_VERSION, this,
        [](void* context, bsx_lua_draw_primitive_v2* out, size_t capacity) -> size_t {
            return snapshot_draws_filtered(context, out, capacity, [](const auto& src, auto& dst) {
                dst.font_scale = src.font_scale;
            });
        },
        [](void* context, float width, float height) {
            if (!context) return;
            auto& r = *static_cast<Runtime*>(context);
            if (std::isfinite(width) && width >= 64.0f && width <= 16384.0f)
                r.viewport_w.store(width, std::memory_order_release);
            if (std::isfinite(height) && height >= 64.0f && height <= 16384.0f)
                r.viewport_h.store(height, std::memory_order_release);
        }
    };
    draw_v3_api = {
        sizeof(draw_v3_api), BSX_LUA_DRAW_V3_VERSION, this,
        [](void* context, bsx_lua_draw_primitive_v3* out, size_t capacity) -> size_t {
            return snapshot_draws_filtered(context, out, capacity, [](const auto& src, auto& dst) {
                dst.x3 = src.x3;
                dst.y3 = src.y3;
                dst.font_scale = src.font_scale;
                dst.texture_id = src.texture_id;
            });
        },
        [](void* context, float width, float height) {
            if (!context) return;
            auto& r = *static_cast<Runtime*>(context);
            if (std::isfinite(width) && width >= 64.0f && width <= 16384.0f)
                r.viewport_w.store(width, std::memory_order_release);
            if (std::isfinite(height) && height >= 64.0f && height <= 16384.0f)
                r.viewport_h.store(height, std::memory_order_release);
        }
    };
    draw_v4_api = {
        sizeof(draw_v4_api), BSX_LUA_DRAW_V4_VERSION, this,
        [](void* context, bsx_lua_draw_primitive_v4* out, size_t capacity) -> size_t {
            return snapshot_draws_filtered(context, out, capacity, [](const auto& src, auto& dst) {
                dst.font_id = src.font_id;
                dst.text_style = src.text_style;
                dst.x3 = src.x3;
                dst.y3 = src.y3;
                dst.font_scale = src.font_scale;
                dst.texture_id = src.texture_id;
            });
        },
        [](void* context, float width, float height) {
            if (!context) return;
            auto& r = *static_cast<Runtime*>(context);
            if (std::isfinite(width) && width >= 64.0f && width <= 16384.0f)
                r.viewport_w.store(width, std::memory_order_release);
            if (std::isfinite(height) && height >= 64.0f && height <= 16384.0f)
                r.viewport_h.store(height, std::memory_order_release);
        }
    };
    textures_api = {
        sizeof(textures_api), BSX_LUA_TEXTURES_VERSION, this,
        [](void* context, uint64_t texture_id, uint32_t* out_width, uint32_t* out_height,
           uint8_t* out_rgba8, size_t out_capacity, size_t* out_bytes) -> int {
            try {
                if (!context || !texture_id) return 0;
                auto& r = *static_cast<Runtime*>(context);
                std::lock_guard<std::mutex> lock(r.ui_mutex);
                for (const auto& t : r.ui_textures) {
                    if (t.texture_id != texture_id) continue;
                    if (!t.script || t.script->stopping || t.script->generation != t.generation) return 0;
                    if (out_width) *out_width = t.width;
                    if (out_height) *out_height = t.height;
                    if (out_bytes) *out_bytes = t.rgba.size();
                    if (!out_rgba8 || out_capacity < t.rgba.size()) return 0;
                    if (!t.rgba.empty()) std::memcpy(out_rgba8, t.rgba.data(), t.rgba.size());
                    return 1;
                }
                return 0;
            } catch (...) { return 0; }
        }
    };
    ui_api = {
        sizeof(ui_api), 1, this,
        [](void* context, bsx_lua_ui_panel_v1* out, size_t capacity) -> size_t {
            try {
                if (!context) return 0;
                auto& r = *static_cast<Runtime*>(context);
                std::lock_guard<std::mutex> lock(r.ui_mutex);
                if (out && capacity) {
                    const auto n = (std::min)(capacity, r.ui_panels.size());
                    for (std::size_t i = 0; i < n; ++i) {
                        const auto& src = r.ui_panels[i];
                        auto& dst = out[i];
                        std::memset(&dst, 0, sizeof(dst));
                        dst.panel_id = src.panel_id;
                        copy_cstr(dst.owner, src.owner);
                        copy_cstr(dst.title, src.title);
                        uint32_t copied = 0;
                        for (std::size_t j = 0; j < src.widgets.size() && copied < BSX_LUA_UI_MAX_WIDGETS; ++j) {
                            const auto& ws = src.widgets[j];
                            if (ws.kind > BSX_LUA_UI_SLIDER) continue;
                            auto& wd = dst.widgets[copied++];
                            wd.widget_id = ws.widget_id;
                            wd.kind = ws.kind;
                            wd.bool_value = ws.bool_value ? 1 : 0;
                            wd.float_value = ws.float_value;
                            wd.min_value = ws.min_value;
                            wd.max_value = ws.max_value;
                            copy_cstr(wd.label, ws.label);
                        }
                        dst.widget_count = copied;
                    }
                }
                return r.ui_panels.size();
            } catch (...) { return 0; }
        },
        [](void* context, uint64_t panel_id, uint64_t widget_id, uint32_t kind, uint8_t bool_value, float float_value) -> int {
            try {
                if (!context) return 0;
                if (kind != BSX_LUA_UI_BUTTON && kind != BSX_LUA_UI_CHECKBOX && kind != BSX_LUA_UI_SLIDER) return 0;
                if (kind == BSX_LUA_UI_SLIDER && !std::isfinite(float_value)) return 0;
                auto& r = *static_cast<Runtime*>(context);
                std::lock_guard<std::mutex> lock(r.ui_mutex);
                if (r.ui_actions.size() >= ui_action_queue_limit) return 0;
                for (const auto& p : r.ui_panels) {
                    if (p.panel_id != panel_id) continue;
                    if (!p.script || p.script->stopping || p.script->generation != p.generation ||
                        !p.script->state_on.load(std::memory_order_acquire) || p.script->paused.load(std::memory_order_relaxed))
                        return 0;
                    for (const auto& w : p.widgets) {
                        if (w.widget_id == widget_id && w.kind == kind) {
                            float clamped = float_value;
                            if (kind == BSX_LUA_UI_SLIDER)
                                clamped = (std::max)(w.min_value, (std::min)(w.max_value, float_value));
                            r.ui_actions.push_back({panel_id, widget_id, kind, bool_value != 0, clamped});
                            return 1;
                        }
                    }
                    return 0;
                }
                return 0;
            } catch (...) { return 0; }
        }
    };
    ui_v2_api = {
        sizeof(ui_v2_api), 2, this,
        [](void* context, bsx_lua_ui_panel_v2* out, size_t capacity) -> size_t {
            try {
                if (!context) return 0;
                auto& r = *static_cast<Runtime*>(context);
                std::lock_guard<std::mutex> lock(r.ui_mutex);
                if (out && capacity) {
                    const auto n = (std::min)(capacity, r.ui_panels.size());
                    for (std::size_t i = 0; i < n; ++i) {
                        const auto& src = r.ui_panels[i];
                        auto& dst = out[i];
                        std::memset(&dst, 0, sizeof(dst));
                        dst.panel_id = src.panel_id;
                        copy_cstr(dst.owner, src.owner);
                        copy_cstr(dst.title, src.title);
                        uint32_t out_idx = 0;
                        if (src.has_hud_config && out_idx < BSX_LUA_UI_MAX_WIDGETS) {
                            auto& hw = dst.widgets[out_idx++];
                            hw.widget_id = 0;
                            hw.kind = BSX_LUA_UI_HUD_CONFIG;
                            hw.bool_value = src.is_hud ? 1 : 0;
                            hw.float_value = src.hud_alpha;
                            hw.min_value = src.hud_x;
                            hw.max_value = src.hud_y;
                            hw.int_value = (src.hud_solo ? BSX_LUA_UI_HUD_FLAG_SOLO : 0) |
                                           (src.hud_hide_when_closed ? BSX_LUA_UI_HUD_FLAG_HIDE_WHEN_CLOSED : 0);
                        }
                        for (std::size_t j = 0; j < src.widgets.size() && out_idx < BSX_LUA_UI_MAX_WIDGETS; ++j) {
                            const auto& ws = src.widgets[j];
                            if (ws.kind > BSX_LUA_UI_HOTKEY) continue;
                            auto& wd = dst.widgets[out_idx++];
                            wd.widget_id = ws.widget_id;
                            wd.kind = ws.kind;
                            wd.bool_value = ws.bool_value ? 1 : 0;
                            wd.float_value = ws.float_value;
                            wd.min_value = ws.min_value;
                            wd.max_value = ws.max_value;
                            wd.int_value = ws.int_value;
                            copy_cstr(wd.label, ws.label);
                            copy_cstr(wd.text_value, ws.text_value);
                            if (!ws.items_nul.empty()) {
                                const auto copy_bytes = (std::min)(ws.items_nul.size(), sizeof(wd.items_nul) - 1);
                                std::memcpy(wd.items_nul, ws.items_nul.data(), copy_bytes);
                            }
                        }
                        dst.widget_count = out_idx;
                    }
                }
                return r.ui_panels.size();
            } catch (...) { return 0; }
        },
        [](void* context, uint64_t panel_id, uint64_t widget_id, uint32_t kind, uint8_t bool_value,
           float float_value, int32_t int_value, const char* text_utf8) -> int {
            try {
                if (!context) return 0;
                if (kind != BSX_LUA_UI_BUTTON && kind != BSX_LUA_UI_CHECKBOX && kind != BSX_LUA_UI_SLIDER &&
                    kind != BSX_LUA_UI_COMBO && kind != BSX_LUA_UI_INPUT_TEXT && kind != BSX_LUA_UI_HOTKEY) return 0;
                if (kind == BSX_LUA_UI_SLIDER && !std::isfinite(float_value)) return 0;
                std::string clean_text;
                if (kind == BSX_LUA_UI_INPUT_TEXT || kind == BSX_LUA_UI_HOTKEY) {
                    if (!text_utf8) return 0;
                    const std::size_t max_len = kind == BSX_LUA_UI_HOTKEY ? 63u : ui_max_text_bytes;
                    const std::size_t len = strnlen(text_utf8, max_len + 1);
                    if (len > max_len) return 0;
                    clean_text.resize(len);
                    for (std::size_t i = 0; i < len; ++i) {
                        clean_text[i] = static_cast<unsigned char>(text_utf8[i]) < 32 ? ' ' : text_utf8[i];
                    }
                }
                auto& r = *static_cast<Runtime*>(context);
                std::lock_guard<std::mutex> lock(r.ui_mutex);
                if (r.ui_actions.size() >= ui_action_queue_limit) return 0;
                for (const auto& p : r.ui_panels) {
                    if (p.panel_id != panel_id) continue;
                    if (!p.script || p.script->stopping || p.script->generation != p.generation ||
                        !p.script->state_on.load(std::memory_order_acquire) || p.script->paused.load(std::memory_order_relaxed))
                        return 0;
                    for (const auto& w : p.widgets) {
                        if (w.widget_id != widget_id || w.kind != kind) continue;
                        if ((kind == BSX_LUA_UI_COMBO || kind == BSX_LUA_UI_LISTBOX) &&
                            (int_value < 0 || int_value >= w.item_count))
                            return 0;
                        float clamped = float_value;
                        if (kind == BSX_LUA_UI_SLIDER)
                            clamped = (std::max)(w.min_value, (std::min)(w.max_value, float_value));
                        r.ui_actions.push_back({panel_id, widget_id, kind, bool_value != 0, clamped, int_value, std::move(clean_text)});
                        return 1;
                    }
                    return 0;
                }
                return 0;
            } catch (...) { return 0; }
        }
    };
    ui_v3_api = {
        sizeof(ui_v3_api), 3, this,
        [](void* context, bsx_lua_ui_panel_v3* out, size_t capacity) -> size_t {
            try {
                if (!context) return 0;
                auto& r = *static_cast<Runtime*>(context);
                std::lock_guard<std::mutex> lock(r.ui_mutex);
                if (out && capacity) {
                    const auto n = (std::min)(capacity, r.ui_panels.size());
                    for (std::size_t i = 0; i < n; ++i) {
                        const auto& src = r.ui_panels[i];
                        auto& dst = out[i];
                        std::memset(&dst, 0, sizeof(dst));
                        dst.panel_id = src.panel_id;
                        copy_cstr(dst.owner, src.owner);
                        copy_cstr(dst.title, src.title);
                        uint32_t out_idx = 0;
                        if (src.has_hud_config && out_idx < BSX_LUA_UI_V3_MAX_WIDGETS) {
                            auto& hw = dst.widgets[out_idx++];
                            hw.widget_id = 0;
                            hw.kind = BSX_LUA_UI_HUD_CONFIG;
                            hw.bool_value = src.is_hud ? 1 : 0;
                            hw.float_value = src.hud_alpha;
                            hw.min_value = src.hud_x;
                            hw.max_value = src.hud_y;
                            hw.int_value = (src.hud_solo ? BSX_LUA_UI_HUD_FLAG_SOLO : 0) |
                                           (src.hud_hide_when_closed ? BSX_LUA_UI_HUD_FLAG_HIDE_WHEN_CLOSED : 0);
                            hw.color[0] = src.hud_w;
                            hw.color[1] = src.hud_h;
                        }
                        for (std::size_t j = 0; j < src.widgets.size() && out_idx < BSX_LUA_UI_V3_MAX_WIDGETS; ++j) {
                            const auto& ws = src.widgets[j];
                            if (ws.kind > BSX_LUA_UI_END_TAB_BAR) continue;
                            auto& wd = dst.widgets[out_idx++];
                            wd.widget_id = ws.widget_id;
                            wd.kind = ws.kind;
                            wd.bool_value = ws.bool_value ? 1 : 0;
                            wd.float_value = ws.float_value;
                            wd.min_value = ws.min_value;
                            wd.max_value = ws.max_value;
                            wd.int_value = ws.int_value;
                            for (int ci = 0; ci < 4; ++ci) wd.color[ci] = ws.color[ci];
                            copy_cstr(wd.label, ws.label);
                            copy_cstr(wd.text_value, ws.text_value);
                            if (!ws.items_nul.empty()) {
                                const auto copy_bytes = (std::min)(ws.items_nul.size(), sizeof(wd.items_nul) - 1);
                                std::memcpy(wd.items_nul, ws.items_nul.data(), copy_bytes);
                            }
                        }
                        dst.widget_count = out_idx;
                    }
                }
                return r.ui_panels.size();
            } catch (...) { return 0; }
        },
        [](void* context, uint64_t panel_id, uint64_t widget_id, uint32_t kind, uint8_t bool_value,
           float float_value, int32_t int_value, const char* text_utf8, const float* color_rgba4) -> int {
            try {
                if (kind != BSX_LUA_UI_BUTTON && kind != BSX_LUA_UI_CHECKBOX && kind != BSX_LUA_UI_SLIDER &&
                    kind != BSX_LUA_UI_COMBO && kind != BSX_LUA_UI_INPUT_TEXT && kind != BSX_LUA_UI_HOTKEY &&
                    kind != BSX_LUA_UI_COLOR_PICKER && kind != BSX_LUA_UI_DRAG_FLOAT && kind != BSX_LUA_UI_MULTILINE &&
                    kind != BSX_LUA_UI_LISTBOX)
                    return 0;
                if ((kind == BSX_LUA_UI_SLIDER || kind == BSX_LUA_UI_DRAG_FLOAT) && !std::isfinite(float_value))
                    return 0;
                float clean_color[4]{1.0f, 1.0f, 1.0f, 1.0f};
                if (kind == BSX_LUA_UI_COLOR_PICKER) {
                    if (!color_rgba4) return 0;
                    for (int ci = 0; ci < 4; ++ci) {
                        if (!std::isfinite(color_rgba4[ci])) return 0;
                        clean_color[ci] = clamp01(color_rgba4[ci]);
                    }
                }
                std::string clean_text;
                if (kind == BSX_LUA_UI_INPUT_TEXT || kind == BSX_LUA_UI_HOTKEY || kind == BSX_LUA_UI_MULTILINE) {
                    if (!text_utf8) return 0;
                    const std::size_t max_len = kind == BSX_LUA_UI_HOTKEY ? 63u : ui_max_text_bytes;
                    const std::size_t len = strnlen(text_utf8, max_len + 1);
                    if (len > max_len) return 0;
                    clean_text.reserve(len);
                    for (std::size_t i = 0; i < len; ++i) {
                        const unsigned char ch = static_cast<unsigned char>(text_utf8[i]);
                        if (kind == BSX_LUA_UI_MULTILINE) {
                            if (ch == '\r') continue;
                            if (ch == '\n' || ch == '\t' || ch >= 32) clean_text.push_back(static_cast<char>(ch));
                            else clean_text.push_back(' ');
                        } else {
                            clean_text.push_back(ch < 32 ? ' ' : static_cast<char>(ch));
                        }
                    }
                }
                auto& r = *static_cast<Runtime*>(context);
                std::lock_guard<std::mutex> lock(r.ui_mutex);
                if (r.ui_actions.size() >= ui_action_queue_limit) return 0;
                for (const auto& p : r.ui_panels) {
                    if (p.panel_id != panel_id) continue;
                    if (!p.script || p.script->stopping || p.script->generation != p.generation ||
                        !p.script->state_on.load(std::memory_order_acquire) || p.script->paused.load(std::memory_order_relaxed))
                        return 0;
                    for (const auto& w : p.widgets) {
                        if (w.widget_id != widget_id || w.kind != kind) continue;
                        if ((kind == BSX_LUA_UI_COMBO || kind == BSX_LUA_UI_LISTBOX) &&
                            (int_value < 0 || int_value >= w.item_count))
                            return 0;
                        float clamped = float_value;
                        if (kind == BSX_LUA_UI_SLIDER || kind == BSX_LUA_UI_DRAG_FLOAT)
                            clamped = (std::max)(w.min_value, (std::min)(w.max_value, float_value));
                        Runtime::UiAction act{panel_id, widget_id, kind, bool_value != 0, clamped, int_value, std::move(clean_text)};
                        for (int ci = 0; ci < 4; ++ci) act.color[ci] = clean_color[ci];
                        r.ui_actions.push_back(std::move(act));
                        return 1;
                    }
                    return 0;
                }
                return 0;
            } catch (...) { return 0; }
        }
    };
    ui_v4_api = {
        sizeof(ui_v4_api), BSX_LUA_UI_V4_VERSION, this,
        [](void* context, bsx_lua_ui_panel_v4* out, size_t capacity) -> size_t {
            try {
                if (!context) return 0;
                auto& r = *static_cast<Runtime*>(context);
                std::lock_guard<std::mutex> lock(r.ui_mutex);
                if (out && capacity) {
                    const auto n = (std::min)(capacity, r.ui_panels.size());
                    for (std::size_t i = 0; i < n; ++i) {
                        const auto& src = r.ui_panels[i];
                        auto& dst = out[i];
                        std::memset(&dst, 0, sizeof(dst));
                        dst.panel_id = src.panel_id;
                        copy_cstr(dst.owner, src.owner);
                        copy_cstr(dst.title, src.title);
                        uint32_t out_idx = 0;
                        if (src.has_hud_config && out_idx < BSX_LUA_UI_V4_MAX_WIDGETS) {
                            auto& hw = dst.widgets[out_idx++];
                            hw.widget_id = 0;
                            hw.kind = BSX_LUA_UI_HUD_CONFIG;
                            hw.bool_value = src.is_hud ? 1 : 0;
                            hw.float_value = src.hud_alpha;
                            hw.min_value = src.hud_x;
                            hw.max_value = src.hud_y;
                            hw.int_value = (src.hud_solo ? BSX_LUA_UI_HUD_FLAG_SOLO : 0) |
                                           (src.hud_hide_when_closed ? BSX_LUA_UI_HUD_FLAG_HIDE_WHEN_CLOSED : 0);
                            hw.color[0] = src.hud_w;
                            hw.color[1] = src.hud_h;
                        }
                        for (std::size_t j = 0; j < src.widgets.size() && out_idx < BSX_LUA_UI_V4_MAX_WIDGETS; ++j) {
                            const auto& ws = src.widgets[j];
                            if (ws.kind > BSX_LUA_UI_END_CHILD) continue;
                            auto& wd = dst.widgets[out_idx++];
                            wd.widget_id = ws.widget_id;
                            wd.kind = ws.kind;
                            wd.bool_value = ws.bool_value ? 1 : 0;
                            wd.float_value = ws.float_value;
                            wd.min_value = ws.min_value;
                            wd.max_value = ws.max_value;
                            wd.int_value = ws.int_value;
                            for (int ci = 0; ci < 4; ++ci) wd.color[ci] = ws.color[ci];
                            copy_cstr(wd.label, ws.label);
                            copy_cstr(wd.text_value, ws.text_value);
                            if (!ws.items_nul.empty()) {
                                const auto copy_bytes = (std::min)(ws.items_nul.size(), sizeof(wd.items_nul) - 1);
                                std::memcpy(wd.items_nul, ws.items_nul.data(), copy_bytes);
                            }
                        }
                        dst.widget_count = out_idx;
                    }
                }
                return r.ui_panels.size();
            } catch (...) { return 0; }
        },
        ui_v3_api.submit_action
    };
    ui_v5_api = {
        sizeof(ui_v5_api), BSX_LUA_UI_V5_VERSION, this,
        [](void* context, bsx_lua_ui_panel_v5* out, size_t capacity) -> size_t {
            try {
                if (!context) return 0;
                auto& r = *static_cast<Runtime*>(context);
                std::lock_guard<std::mutex> lock(r.ui_mutex);
                if (out && capacity) {
                    const auto n = (std::min)(capacity, r.ui_panels.size());
                    for (std::size_t i = 0; i < n; ++i) {
                        const auto& src = r.ui_panels[i];
                        auto& dst = out[i];
                        std::memset(&dst, 0, sizeof(dst));
                        dst.panel_id = src.panel_id;
                        copy_cstr(dst.owner, src.owner);
                        copy_cstr(dst.title, src.title);
                        dst.theme_mask = src.theme_mask;
                        for (int ci = 0; ci < 4; ++ci) {
                            dst.theme_accent[ci] = src.theme_accent[ci];
                            dst.theme_child_bg[ci] = src.theme_child_bg[ci];
                            dst.theme_frame_bg[ci] = src.theme_frame_bg[ci];
                            dst.theme_text[ci] = src.theme_text[ci];
                            dst.theme_border[ci] = src.theme_border[ci];
                            dst.theme_header[ci] = src.theme_header[ci];
                        }
                        uint32_t out_idx = 0;
                        if (src.has_hud_config && out_idx < BSX_LUA_UI_V5_MAX_WIDGETS) {
                            auto& hw = dst.widgets[out_idx++];
                            hw.widget_id = 0;
                            hw.kind = BSX_LUA_UI_HUD_CONFIG;
                            hw.bool_value = src.is_hud ? 1 : 0;
                            hw.float_value = src.hud_alpha;
                            hw.min_value = src.hud_x;
                            hw.max_value = src.hud_y;
                            hw.int_value = (src.hud_solo ? BSX_LUA_UI_HUD_FLAG_SOLO : 0) |
                                           (src.hud_hide_when_closed ? BSX_LUA_UI_HUD_FLAG_HIDE_WHEN_CLOSED : 0);
                            hw.color[0] = src.hud_w;
                            hw.color[1] = src.hud_h;
                        }
                        for (std::size_t j = 0; j < src.widgets.size() && out_idx < BSX_LUA_UI_V5_MAX_WIDGETS; ++j) {
                            const auto& ws = src.widgets[j];
                            auto& wd = dst.widgets[out_idx++];
                            wd.widget_id = ws.widget_id;
                            wd.kind = ws.kind;
                            wd.bool_value = ws.bool_value ? 1 : 0;
                            wd.float_value = ws.float_value;
                            wd.min_value = ws.min_value;
                            wd.max_value = ws.max_value;
                            wd.int_value = ws.int_value;
                            wd.list_version = ws.list_version;
                            wd.list_count = static_cast<uint32_t>(ws.list_items.size());
                            for (int ci = 0; ci < 4; ++ci) wd.color[ci] = ws.color[ci];
                            copy_cstr(wd.label, ws.label);
                            copy_cstr(wd.text_value, ws.text_value);
                            if (!ws.items_nul.empty()) {
                                const auto copy_bytes = (std::min)(ws.items_nul.size(), sizeof(wd.items_nul) - 1);
                                std::memcpy(wd.items_nul, ws.items_nul.data(), copy_bytes);
                            }
                        }
                        dst.widget_count = out_idx;
                    }
                }
                return r.ui_panels.size();
            } catch (...) { return 0; }
        },
        ui_v3_api.submit_action,
        [](void* context, uint64_t panel_id, uint64_t widget_id, uint32_t* out_version,
           char* out_utf8, size_t out_capacity, size_t* out_bytes) -> int {
            try {
                if (out_version) *out_version = 0;
                if (out_bytes) *out_bytes = 0;
                if (!context || !panel_id || !widget_id) return 0;
                auto& r = *static_cast<Runtime*>(context);
                std::lock_guard<std::mutex> lock(r.ui_mutex);
                for (const auto& p : r.ui_panels) {
                    if (p.panel_id != panel_id) continue;
                    if (!p.script || p.script->stopping || p.script->generation != p.generation) return 0;
                    for (const auto& w : p.widgets) {
                        const bool supports_list = (w.kind == BSX_LUA_UI_LISTBOX) ||
                            ((w.kind == BSX_LUA_UI_TOOLTIP || w.kind == BSX_LUA_UI_COMBO ||
                              w.kind == BSX_LUA_UI_BEGIN_TABLE || w.kind == BSX_LUA_UI_TEXT ||
                              w.kind == BSX_LUA_UI_COLORED_TEXT) && !w.list_items.empty());
                        if (w.widget_id != widget_id || !supports_list) continue;
                        if (out_version) *out_version = w.list_version;
                        std::size_t needed = w.list_items.empty() ? 2u : 1u;
                        for (const auto& entry : w.list_items) needed += entry.size() + 1u;
                        if (out_bytes) *out_bytes = needed;
                        if (!out_utf8 || out_capacity == 0) return 1;
                        if (out_capacity < needed) return 0;
                        if (w.list_items.empty()) {
                            out_utf8[0] = 0;
                            out_utf8[1] = 0;
                            return 1;
                        }
                        std::size_t pos = 0;
                        for (const auto& entry : w.list_items) {
                            if (!entry.empty()) {
                                std::memcpy(out_utf8 + pos, entry.data(), entry.size());
                                pos += entry.size();
                            }
                            out_utf8[pos++] = 0;
                        }
                        out_utf8[pos++] = 0;
                        return 1;
                    }
                    return 0;
                }
                return 0;
            } catch (...) { return 0; }
        }
    };
}
} // namespace bsx::lua
