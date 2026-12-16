// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "model.hpp"
#include "locale.hpp"
#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace bsx::overlay {
bool QueueWitnesses::capture(uintptr_t chain, uintptr_t queue) {
    if (!chain || !queue) return false;
    for (auto& p : pairs_) if (p.chain == chain) { p = {chain, queue, false}; return true; }
    if (pairs_.size() == 16) return false;
    pairs_.push_back({chain, queue, false}); return true;
}
void QueueWitnesses::presented(uintptr_t chain) { for (auto& p : pairs_) if (p.chain == chain) p.presented = true; }
void QueueWitnesses::erase(uintptr_t chain) {
    pairs_.erase(std::remove_if(pairs_.begin(), pairs_.end(), [&](const auto& p) { return p.chain == chain; }), pairs_.end());
}
uintptr_t QueueWitnesses::select(uintptr_t chain) const {
    for (const auto& p : pairs_) if (p.chain == chain && p.presented) return p.queue;
    return 0;
}
unsigned toggle_key(std::string_view key) {
    if (key == "Insert") return 0x2D;
    if (key.size() >= 2 && key[0] == 'F') {
        unsigned n = 0;
        const auto r = std::from_chars(key.data() + 1, key.data() + key.size(), n);
        if (r.ec == std::errc{} && r.ptr == key.data() + key.size() && n >= 1 && n <= 12) return 0x6F + n;
    }
    return 0x79;
}
std::string toggle_key_name(unsigned vk) {
    if (vk == 0x2D) return "Insert";
    if (vk >= 0x70 && vk <= 0x7B) return "F" + std::to_string(vk - 0x6F);
    return "F10";
}
bool save_overlay_ini_key(const std::string& ini_path, std::string_view key, std::string_view value) {
    if (ini_path.empty() || key.empty() || value.empty()) return false;
    try {
        const auto target = std::filesystem::u8path(ini_path);
        const auto tmp = std::filesystem::u8path(ini_path + ".tmp");
        std::string bytes;
        {
            std::ifstream in(target, std::ios::binary);
            if (in) {
                bytes.assign((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            }
        }
        const std::string nl = bytes.find("\r\n") != std::string::npos ? "\r\n" : "\n";
        std::vector<std::string> lines;
        std::size_t pos = 0;
        while (pos < bytes.size()) {
            const auto e = bytes.find('\n', pos);
            std::string_view raw = e == std::string::npos
                ? std::string_view(bytes).substr(pos)
                : std::string_view(bytes).substr(pos, e - pos);
            if (!raw.empty() && raw.back() == '\r') raw.remove_suffix(1);
            lines.emplace_back(raw);
            if (e == std::string::npos) break;
            pos = e + 1;
        }
        std::string cur_sec;
        int match_idx = -1, sec_end_idx = -1;
        bool seen_overlay = false;
        for (int i = 0; i < static_cast<int>(lines.size()); ++i) {
            std::string_view sv = lines[static_cast<size_t>(i)];
            while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t')) sv.remove_prefix(1);
            while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t')) sv.remove_suffix(1);
            if (sv.empty() || sv.front() == '#' || sv.front() == ';') {
                if (cur_sec == "Overlay") sec_end_idx = i + 1;
                continue;
            }
            if (sv.front() == '[' && sv.back() == ']') {
                cur_sec = std::string(sv.substr(1, sv.size() - 2));
                if (cur_sec == "Overlay") { seen_overlay = true; sec_end_idx = i + 1; }
                continue;
            }
            const auto eq = sv.find('=');
            if (eq != std::string_view::npos && cur_sec == "Overlay") {
                sec_end_idx = i + 1;
                std::string_view k = sv.substr(0, eq);
                while (!k.empty() && (k.back() == ' ' || k.back() == '\t')) k.remove_suffix(1);
                if (k == key) match_idx = i;
            }
        }
        const std::string entry = std::string(key) + "=" + std::string(value);
        if (match_idx >= 0) {
            lines[static_cast<size_t>(match_idx)] = entry;
        } else if (seen_overlay) {
            if (sec_end_idx >= 0 && sec_end_idx <= static_cast<int>(lines.size()))
                lines.insert(lines.begin() + sec_end_idx, entry);
            else
                lines.push_back(entry);
        } else {
            if (!lines.empty() && !lines.back().empty()) lines.emplace_back();
            lines.emplace_back("[Overlay]");
            lines.push_back(entry);
        }
        std::error_code ec;
        if (target.has_parent_path()) std::filesystem::create_directories(target.parent_path(), ec);
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            if (!out) return false;
            for (const auto& l : lines) out << l << nl;
            out.flush();
            if (!out) return false;
        }
#ifdef _WIN32
        if (MoveFileExW(tmp.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING)) {
            return true;
        }
        std::error_code cp_ec;
        std::filesystem::copy_file(tmp, target, std::filesystem::copy_options::overwrite_existing, cp_ec);
        std::error_code rm_ec;
        std::filesystem::remove(tmp, rm_ec);
        return !cp_ec;
#else
        std::filesystem::rename(tmp, target, ec);
        if (ec) {
            std::error_code cp_ec;
            std::filesystem::copy_file(tmp, target, std::filesystem::copy_options::overwrite_existing, cp_ec);
            std::error_code rm_ec;
            std::filesystem::remove(tmp, rm_ec);
            return !cp_ec;
        }
        return true;
#endif
    } catch (...) {
        return false;
    }
}
bool save_overlay_toggle_key(const std::string& ini_path, std::string_view key_name) {
    return save_overlay_ini_key(ini_path, "ToggleKey", key_name);
}
int parse_tab(std::string_view name) {
    std::string lower;
    lower.reserve(name.size());
    for (unsigned char c : name) {
        lower.push_back(c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : static_cast<char>(c));
    }
    if (lower == "all" || lower == "0") return 0;
    if (lower == "mods" || lower == "1") return 1;
    if (lower == "status" || lower == "2") return 2;
    if (lower == "console" || lower == "3") return 3;
    if (lower == "log" || lower == "4") return 4;
    return 1;
}
Config configuration(const bsx_interface& api) {
    Config c;
    if (api.config_string) {
        char key[32]{};
        const auto n = api.config_string(api.self, "Overlay", "ToggleKey", "F10", key, sizeof key);
        if (n <= sizeof key) c.toggle_key = toggle_key(key);
        char tab[32]{};
        const auto tn = api.config_string(api.self, "Overlay", "DefaultTab", "Mods", tab, sizeof tab);
        if (tn <= sizeof tab) c.default_tab = parse_tab(tab);
        char lang[32]{};
        const auto ln = api.config_string(api.self, "Overlay", "Language", "auto", lang, sizeof lang);
        if (ln <= sizeof lang && lang[0] && is_valid_locale_code(lang)) {
            c.language = locale_code(locale_index_from_code(lang));
        }
    }
    if (api.config_int) {
        const auto n = api.config_int(api.self, "Overlay", "LogLines", 200);
        if (n >= 1 && n <= 1000) c.log_lines = static_cast<size_t>(n);
        const auto nits = api.config_int(api.self, "Overlay", "HdrPaperWhiteNits", 200);
        if (nits >= 80 && nits <= 1000) c.hdr_paper_white_nits = nits;
        c.debug = api.config_int(api.self, "Overlay", "Debug", 0) == 1;
        c.start_open = api.config_int(api.self, "Overlay", "StartOpen", 0) == 1;
        c.keep_visible = api.config_int(api.self, "Overlay", "KeepVisible", 0) == 1;
        const auto pa = api.config_int(api.self, "Overlay", "PinnedAlpha", 78);
        if (pa >= 20 && pa <= 100) c.pinned_alpha = pa;
    }
    return c;
}
std::string log_tail(const std::filesystem::path& path, size_t lines, size_t lang_idx) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) return tr(lang_idx, StrId::LogUnavailable);
    const auto end = file.tellg();
    if (end < 0) return tr(lang_idx, StrId::LogUnavailable);
    const auto n = (std::min)(static_cast<size_t>(end), size_t(256 * 1024));
    std::string text(n, '\0'); file.seekg(end - static_cast<std::streamoff>(n));
    file.read(text.data(), static_cast<std::streamsize>(n)); text.resize(static_cast<size_t>(file.gcount()));
    if (static_cast<size_t>(end) > n) {
        const auto first = text.find('\n'); text.erase(0, first == text.npos ? text.size() : first + 1);
    }
    size_t count = 0, begin = text.size();
    if (begin && text[begin - 1] == '\n') --begin;
    while (begin) { --begin; if (text[begin] == '\n' && ++count >= lines) { ++begin; break; } }
    text.erase(0, begin);
    // ImGui TextUnformatted is safe for percent signs; avoid embedded NUL truncation.
    std::replace(text.begin(), text.end(), '\0', '?');
    return text;
}
const bsx_lua_console_service_v1* console_service(const bsx_interface& api) {
    if (!api.get_service) return nullptr;
    const auto* s = static_cast<const bsx_lua_console_service_v1*>(api.get_service("BSX.Lua.Console/1"));
    return s && s->struct_size >= sizeof(*s) && s->api_version == 1 && s->scripts && s->submit && s->output ? s : nullptr;
}
bool submit(const bsx_interface& api, const char* source) {
    const auto* s = console_service(api);
    return s && source && s->submit(s->context, source, std::strlen(source)) == 1;
}
const bsx_lua_ui_service_v1* ui_service(const bsx_interface& api) {
    if (!api.get_service) return nullptr;
    const auto* s = static_cast<const bsx_lua_ui_service_v1*>(api.get_service(BSX_LUA_UI_SERVICE));
    return s && s->struct_size >= sizeof(*s) && s->api_version == 1 && s->snapshot && s->submit_action ? s : nullptr;
}
const bsx_lua_ui_service_v2* ui_service_v2(const bsx_interface& api) {
    if (!api.get_service) return nullptr;
    const auto* s = static_cast<const bsx_lua_ui_service_v2*>(api.get_service(BSX_LUA_UI_SERVICE_V2));
    return s && s->struct_size >= sizeof(*s) && s->api_version == 2 && s->snapshot && s->submit_action ? s : nullptr;
}
const bsx_lua_ui_service_v3* ui_service_v3(const bsx_interface& api) {
    if (!api.get_service) return nullptr;
    const auto* s = static_cast<const bsx_lua_ui_service_v3*>(api.get_service(BSX_LUA_UI_SERVICE_V3));
    return s && s->struct_size >= sizeof(*s) && s->api_version == 3 && s->snapshot && s->submit_action ? s : nullptr;
}
const bsx_lua_ui_service_v4* ui_service_v4(const bsx_interface& api) {
    if (!api.get_service) return nullptr;
    const auto* s = static_cast<const bsx_lua_ui_service_v4*>(api.get_service(BSX_LUA_UI_SERVICE_V4));
    return s && s->struct_size >= sizeof(*s) && s->api_version == BSX_LUA_UI_V4_VERSION && s->snapshot && s->submit_action ? s : nullptr;
}
const bsx_lua_ui_service_v5* ui_service_v5(const bsx_interface& api) {
    if (!api.get_service) return nullptr;
    const auto* s = static_cast<const bsx_lua_ui_service_v5*>(api.get_service(BSX_LUA_UI_SERVICE_V5));
    return s && s->struct_size >= sizeof(*s) && s->api_version == BSX_LUA_UI_V5_VERSION &&
        s->snapshot && s->submit_action && s->copy_list_items ? s : nullptr;
}
bool copy_listbox_items(const bsx_interface& api, uint64_t panel_id, uint64_t widget_id,
                        uint32_t& out_version, std::vector<ListBoxItem>& out_items,
                        std::vector<std::string>& out_categories) {
    out_version = 0;
    out_items.clear();
    out_categories.clear();
    const auto* s5 = ui_service_v5(api);
    if (!s5) return false;
    uint32_t ver = 0;
    size_t needed = 0;
    if (s5->copy_list_items(s5->context, panel_id, widget_id, &ver, nullptr, 0, &needed) != 1)
        return false;
    if (needed > BSX_LUA_UI_V5_MAX_LIST_BYTES + 16) return false;
    out_version = ver;
    if (needed <= 2) return true;
    std::vector<char> buf(needed, '\0');
    size_t copied = 0;
    if (s5->copy_list_items(s5->context, panel_id, widget_id, &ver, buf.data(), buf.size(), &copied) != 1)
        return false;
    out_version = ver;
    const size_t limit = (std::min)(copied, buf.size());
    size_t pos = 0;
    while (pos < limit && buf[pos] != '\0') {
        const char* end = static_cast<const char*>(std::memchr(buf.data() + pos, '\0', limit - pos));
        if (!end) break;
        const size_t len = static_cast<size_t>(end - (buf.data() + pos));
        const std::string_view entry(buf.data() + pos, len);
        const size_t sep = entry.find('\x1F');
        ListBoxItem item;
        if (sep != std::string_view::npos) {
            item.category.assign(entry.substr(0, sep));
            item.label.assign(entry.substr(sep + 1));
        } else {
            item.label.assign(entry);
        }
        if (!item.category.empty() &&
            std::find(out_categories.begin(), out_categories.end(), item.category) == out_categories.end()) {
            out_categories.push_back(item.category);
        }
        out_items.push_back(std::move(item));
        pos += len + 1;
    }
    std::sort(out_categories.begin(), out_categories.end());
    return true;
}
bool copy_widget_overflow_raw(const bsx_interface& api, uint64_t panel_id, uint64_t widget_id,
                              uint32_t& out_version, std::string& out_raw_nul) {
    out_version = 0;
    out_raw_nul.clear();
    const auto* s5 = ui_service_v5(api);
    if (!s5) return false;
    uint32_t ver = 0;
    size_t needed = 0;
    if (s5->copy_list_items(s5->context, panel_id, widget_id, &ver, nullptr, 0, &needed) != 1)
        return false;
    if (needed > BSX_LUA_UI_V5_MAX_LIST_BYTES + 16) return false;
    out_version = ver;
    if (needed <= 1) return true;
    std::string buf(needed, '\0');
    size_t copied = 0;
    if (s5->copy_list_items(s5->context, panel_id, widget_id, &ver, buf.data(), buf.size(), &copied) != 1)
        return false;
    out_version = ver;
    buf.resize((std::min)(copied, buf.size()));
    while (buf.size() < 2 || buf[buf.size() - 1] != '\0' || buf[buf.size() - 2] != '\0') {
        buf.push_back('\0');
    }
    out_raw_nul = std::move(buf);
    return true;
}
const bsx_lua_toast_service_v1* toast_service(const bsx_interface& api) {
    if (!api.get_service) return nullptr;
    const auto* s = static_cast<const bsx_lua_toast_service_v1*>(api.get_service(BSX_LUA_TOAST_SERVICE));
    return s && s->struct_size >= sizeof(*s) && s->api_version == BSX_LUA_TOAST_VERSION && s->snapshot ? s : nullptr;
}
std::vector<bsx_lua_toast_v1> snapshot_toasts(const bsx_interface& api) {
    std::vector<bsx_lua_toast_v1> out;
    const auto* ts = toast_service(api);
    if (!ts) return out;
    std::vector<bsx_lua_toast_v1> buf(BSX_LUA_TOAST_MAX_ACTIVE);
    const size_t active = ts->snapshot(ts->context, buf.data(), buf.size());
    const size_t n = (std::min)(active, buf.size());
    out.assign(buf.begin(), buf.begin() + static_cast<std::ptrdiff_t>(n));
    return out;
}
const bsx_lua_draw_service_v1* draw_service(const bsx_interface& api) {
    if (!api.get_service) return nullptr;
    const auto* s = static_cast<const bsx_lua_draw_service_v1*>(api.get_service(BSX_LUA_DRAW_SERVICE));
    return s && s->struct_size >= sizeof(*s) && s->api_version == BSX_LUA_DRAW_VERSION && s->snapshot ? s : nullptr;
}
const bsx_lua_draw_service_v2* draw_service_v2(const bsx_interface& api) {
    if (!api.get_service) return nullptr;
    const auto* s = static_cast<const bsx_lua_draw_service_v2*>(api.get_service(BSX_LUA_DRAW_SERVICE_V2));
    return s && s->struct_size >= sizeof(*s) && s->api_version == BSX_LUA_DRAW_V2_VERSION && s->snapshot ? s : nullptr;
}
const bsx_lua_draw_service_v3* draw_service_v3(const bsx_interface& api) {
    if (!api.get_service) return nullptr;
    const auto* s = static_cast<const bsx_lua_draw_service_v3*>(api.get_service(BSX_LUA_DRAW_SERVICE_V3));
    return s && s->struct_size >= sizeof(*s) && s->api_version == BSX_LUA_DRAW_V3_VERSION && s->snapshot ? s : nullptr;
}
const bsx_lua_draw_service_v4* draw_service_v4(const bsx_interface& api) {
    if (!api.get_service) return nullptr;
    const auto* s = static_cast<const bsx_lua_draw_service_v4*>(api.get_service(BSX_LUA_DRAW_SERVICE_V4));
    return s && s->struct_size >= sizeof(*s) && s->api_version == BSX_LUA_DRAW_V4_VERSION && s->snapshot ? s : nullptr;
}
const bsx_lua_textures_service_v1* textures_service(const bsx_interface& api) {
    if (!api.get_service) return nullptr;
    const auto* s = static_cast<const bsx_lua_textures_service_v1*>(api.get_service(BSX_LUA_TEXTURES_SERVICE));
    return s && s->struct_size >= sizeof(*s) && s->api_version == BSX_LUA_TEXTURES_VERSION && s->copy_texture ? s : nullptr;
}
bool copy_texture(const bsx_interface& api, uint64_t texture_id, uint32_t& width_out, uint32_t& height_out,
                  std::vector<uint8_t>& rgba_out) {
    width_out = height_out = 0;
    rgba_out.clear();
    const auto* ts = textures_service(api);
    if (!ts || !texture_id) return false;
    uint32_t w = 0, h = 0;
    size_t req = 0;
    (void)ts->copy_texture(ts->context, texture_id, &w, &h, nullptr, 0, &req);
    if (w == 0 || h == 0 || w > BSX_LUA_TEXTURE_MAX_DIM || h > BSX_LUA_TEXTURE_MAX_DIM ||
        req == 0 || req > size_t(BSX_LUA_TEXTURE_MAX_DIM) * BSX_LUA_TEXTURE_MAX_DIM * 4u) {
        return false;
    }
    rgba_out.resize(req);
    size_t copied = 0;
    if (ts->copy_texture(ts->context, texture_id, &w, &h, rgba_out.data(), rgba_out.size(), &copied) != 1 ||
        copied != size_t(w) * size_t(h) * 4u) {
        rgba_out.clear();
        return false;
    }
    width_out = w;
    height_out = h;
    return true;
}
bool has_active_draws(const bsx_interface& api) {
    if (const auto* ds4 = draw_service_v4(api)) return ds4->snapshot(ds4->context, nullptr, 0) > 0;
    if (const auto* ds3 = draw_service_v3(api)) return ds3->snapshot(ds3->context, nullptr, 0) > 0;
    if (const auto* ds2 = draw_service_v2(api)) return ds2->snapshot(ds2->context, nullptr, 0) > 0;
    if (const auto* ds = draw_service(api)) return ds->snapshot(ds->context, nullptr, 0) > 0;
    return false;
}
void snapshot_draws_into(const bsx_interface& api, std::vector<bsx_lua_draw_primitive_v4>& out) {
    if (const auto* ds4 = draw_service_v4(api)) {
        thread_local std::vector<bsx_lua_draw_primitive_v4> buf(BSX_LUA_DRAW_V4_MAX_PRIMITIVES);
        if (buf.size() < BSX_LUA_DRAW_V4_MAX_PRIMITIVES) buf.resize(BSX_LUA_DRAW_V4_MAX_PRIMITIVES);
        const size_t active = ds4->snapshot(ds4->context, buf.data(), buf.size());
        const size_t n = (std::min)(active, buf.size());
        out.assign(buf.begin(), buf.begin() + static_cast<std::ptrdiff_t>(n));
        return;
    }
    if (const auto* ds3 = draw_service_v3(api)) {
        thread_local std::vector<bsx_lua_draw_primitive_v3> buf(BSX_LUA_DRAW_V3_MAX_PRIMITIVES);
        if (buf.size() < BSX_LUA_DRAW_V3_MAX_PRIMITIVES) buf.resize(BSX_LUA_DRAW_V3_MAX_PRIMITIVES);
        const size_t active = ds3->snapshot(ds3->context, buf.data(), buf.size());
        const size_t n = (std::min)(active, buf.size());
        out.resize(n);
        for (size_t i = 0; i < n; ++i) {
            const auto& src = buf[i];
            auto& dst = out[i];
            dst = {};
            dst.kind = src.kind;
            dst.color = src.color;
            dst.filled = src.filled;
            dst.x1 = src.x1;
            dst.y1 = src.y1;
            dst.x2 = src.x2;
            dst.y2 = src.y2;
            dst.x3 = src.x3;
            dst.y3 = src.y3;
            dst.radius = src.radius;
            dst.thickness = src.thickness;
            dst.font_scale = src.font_scale;
            dst.texture_id = src.texture_id;
            std::memcpy(dst.owner, src.owner, sizeof(dst.owner));
            std::memcpy(dst.text, src.text, sizeof(dst.text));
        }
        return;
    }
    if (const auto* ds2 = draw_service_v2(api)) {
        thread_local std::vector<bsx_lua_draw_primitive_v2> buf(BSX_LUA_DRAW_V2_MAX_PRIMITIVES);
        if (buf.size() < BSX_LUA_DRAW_V2_MAX_PRIMITIVES) buf.resize(BSX_LUA_DRAW_V2_MAX_PRIMITIVES);
        const size_t active = ds2->snapshot(ds2->context, buf.data(), buf.size());
        const size_t n = (std::min)(active, buf.size());
        out.resize(n);
        for (size_t i = 0; i < n; ++i) {
            const auto& src = buf[i];
            auto& dst = out[i];
            dst = {};
            dst.kind = src.kind;
            dst.color = src.color;
            dst.filled = src.filled;
            dst.x1 = src.x1;
            dst.y1 = src.y1;
            dst.x2 = src.x2;
            dst.y2 = src.y2;
            dst.radius = src.radius;
            dst.thickness = src.thickness;
            dst.font_scale = src.font_scale;
            std::memcpy(dst.owner, src.owner, sizeof(dst.owner));
            std::memcpy(dst.text, src.text, sizeof(dst.text));
        }
        return;
    }
    const auto* ds = draw_service(api);
    if (!ds) { out.clear(); return; }
    thread_local std::vector<bsx_lua_draw_primitive_v1> buf(BSX_LUA_DRAW_MAX_PRIMITIVES);
    if (buf.size() < BSX_LUA_DRAW_MAX_PRIMITIVES) buf.resize(BSX_LUA_DRAW_MAX_PRIMITIVES);
    const size_t active = ds->snapshot(ds->context, buf.data(), buf.size());
    const size_t n = (std::min)(active, buf.size());
    out.resize(n);
    for (size_t i = 0; i < n; ++i) {
        const auto& src = buf[i];
        auto& dst = out[i];
        dst = {};
        dst.kind = src.kind;
        dst.color = src.color;
        dst.filled = src.filled;
        dst.x1 = src.x1;
        dst.y1 = src.y1;
        dst.x2 = src.x2;
        dst.y2 = src.y2;
        dst.radius = src.radius;
        dst.thickness = src.thickness;
        dst.font_scale = 1.0f;
        std::memcpy(dst.owner, src.owner, sizeof(dst.owner));
        std::memcpy(dst.text, src.text, sizeof(dst.text));
    }
}
std::vector<bsx_lua_draw_primitive_v4> snapshot_draws(const bsx_interface& api) {
    std::vector<bsx_lua_draw_primitive_v4> out;
    snapshot_draws_into(api, out);
    return out;
}
void set_draw_viewport(const bsx_interface& api, float width, float height) {
    if (const auto* ds4 = draw_service_v4(api); ds4 && ds4->set_viewport) {
        ds4->set_viewport(ds4->context, width, height);
        return;
    }
    if (const auto* ds3 = draw_service_v3(api); ds3 && ds3->set_viewport) {
        ds3->set_viewport(ds3->context, width, height);
        return;
    }
    if (const auto* ds2 = draw_service_v2(api); ds2 && ds2->set_viewport) {
        ds2->set_viewport(ds2->context, width, height);
        return;
    }
    const auto* ds = draw_service(api);
    if (ds && ds->set_viewport) ds->set_viewport(ds->context, width, height);
}
const bsx_lua_approval_service_v1* approval_service(const bsx_interface& api) {
    if (!api.get_service) return nullptr;
    const auto* s = static_cast<const bsx_lua_approval_service_v1*>(api.get_service(BSX_LUA_APPROVAL_SERVICE));
    return s && s->struct_size >= sizeof(*s) && s->api_version == BSX_LUA_APPROVAL_VERSION &&
           s->list_pending && s->approve_and_reload ? s : nullptr;
}
std::vector<bsx_lua_pending_approval_v1> snapshot_pending_approvals(const bsx_interface& api) {
    std::vector<bsx_lua_pending_approval_v1> out;
    const auto* as = approval_service(api);
    if (!as) return out;
    std::vector<bsx_lua_pending_approval_v1> buf(BSX_LUA_APPROVAL_MAX_SCRIPTS);
    const size_t total = as->list_pending(as->context, buf.data(), buf.size());
    const size_t n = (std::min)(total, buf.size());
    out.assign(buf.begin(), buf.begin() + static_cast<std::ptrdiff_t>(n));
    return out;
}
bool approve_script_changes(const bsx_interface& api, const std::string& folder, std::string& notice_out, size_t lang_idx) {
    const auto* as = approval_service(api);
    if (!as || folder.empty()) {
        notice_out = tr(lang_idx, StrId::NoticeApprovalUnavailable);
        return false;
    }
    char err[256]{};
    if (as->approve_and_reload(as->context, folder.c_str(), err, sizeof err) == BSX_OK) {
        notice_out = tr_fmt(lang_idx, StrId::NoticeApprovedReload, {{"folder", folder}});
        return true;
    }
    notice_out = err[0] ? std::string(err) : tr_fmt(lang_idx, StrId::NoticeApproveFailed, {{"folder", folder}});
    return false;
}
const bsx_lua_approval_service_v2* approval_service_v2(const bsx_interface& api) {
    if (!api.get_service) return nullptr;
    const auto* s = static_cast<const bsx_lua_approval_service_v2*>(api.get_service(BSX_LUA_APPROVAL_SERVICE_V2));
    return s && s->struct_size >= sizeof(*s) && s->api_version == BSX_LUA_APPROVAL_V2_VERSION &&
           s->list_pending && s->approve_and_enable_caps ? s : nullptr;
}
std::vector<bsx_lua_pending_approval_v2> snapshot_pending_approvals_v2(const bsx_interface& api) {
    std::vector<bsx_lua_pending_approval_v2> out;
    if (const auto* as2 = approval_service_v2(api)) {
        std::vector<bsx_lua_pending_approval_v2> buf(BSX_LUA_APPROVAL_MAX_SCRIPTS);
        const size_t total = as2->list_pending(as2->context, buf.data(), buf.size());
        const size_t n = (std::min)(total, buf.size());
        out.assign(buf.begin(), buf.begin() + static_cast<std::ptrdiff_t>(n));
        return out;
    }
    for (const auto& p1 : snapshot_pending_approvals(api)) {
        bsx_lua_pending_approval_v2 p2{};
        std::memcpy(p2.folder, p1.folder, sizeof p2.folder);
        std::memcpy(p2.name, p1.name, sizeof p2.name);
        std::memcpy(p2.sha256, p1.sha256, sizeof p2.sha256);
        p2.changes = p1.changes;
        p2.native = p1.native;
        p2.approved_hash = p1.sha256[0] == 0 ? 1 : 0;
        out.push_back(p2);
    }
    return out;
}
bool approve_script_with_caps(const bsx_interface& api, const std::string& folder, uint32_t caps_mask, std::string& notice_out, size_t lang_idx) {
    if (const auto* as2 = approval_service_v2(api)) {
        if (folder.empty()) {
            notice_out = tr(lang_idx, StrId::NoticeInvalidFolder);
            return false;
        }
        uint8_t restart = 0;
        char err[256]{};
        if (as2->approve_and_enable_caps(as2->context, folder.c_str(), caps_mask, &restart, err, sizeof err) == BSX_OK) {
            notice_out = tr_fmt(lang_idx, restart ? StrId::NoticeApprovedRestart : StrId::NoticeApprovedActive,
                                {{"folder", folder}});
            return true;
        }
        notice_out = err[0] ? std::string(err) : tr_fmt(lang_idx, StrId::NoticeApproveFailed, {{"folder", folder}});
        return false;
    }
    return approve_script_changes(api, folder, notice_out, lang_idx);
}
const bsx_lua_settings_service_v1* settings_service(const bsx_interface& api) {
    if (!api.get_service) return nullptr;
    const auto* s = static_cast<const bsx_lua_settings_service_v1*>(api.get_service(BSX_LUA_SETTINGS_SERVICE));
    return s && s->struct_size >= sizeof(*s) && s->api_version == BSX_LUA_SETTINGS_VERSION &&
           s->list_entries && s->set_entry ? s : nullptr;
}
std::vector<SettingEditRow> list_script_settings(const bsx_interface& api, const std::string& folder) {
    std::vector<SettingEditRow> rows;
    const auto* s = settings_service(api);
    if (!s || folder.empty()) return rows;
    std::vector<bsx_lua_setting_entry_v1> raw(BSX_LUA_SETTINGS_MAX_ENTRIES);
    const uint32_t total = s->list_entries(s->context, folder.c_str(), raw.data(), static_cast<uint32_t>(raw.size()));
    const uint32_t count = (std::min)(total, static_cast<uint32_t>(raw.size()));
    rows.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        rows.push_back({raw[i].section, raw[i].key, raw[i].value});
    }
    return rows;
}
bool save_script_setting(const bsx_interface& api, const std::string& folder,
                         const std::string& section, const std::string& key, const std::string& value) {
    const auto* s = settings_service(api);
    if (!s || folder.empty() || key.empty()) return false;
    return s->set_entry(s->context, folder.c_str(), section.c_str(), key.c_str(), value.c_str()) == BSX_OK;
}
bool panel_hud_config(const bsx_lua_ui_panel_v5& p, HudPanelConfig& out) noexcept {
    const uint32_t count = (std::min)(p.widget_count, uint32_t(BSX_LUA_UI_V5_MAX_WIDGETS));
    for (uint32_t i = 0; i < count; ++i) {
        const auto& w = p.widgets[i];
        if (w.kind == BSX_LUA_UI_HUD_CONFIG) {
            if (w.bool_value == 0) return false;
            out = HudPanelConfig{};
            out.alpha = (w.float_value >= 0.0f && w.float_value <= 1.0f) ? w.float_value : 0.45f;
            out.x = w.min_value;
            out.y = w.max_value;
            out.solo = (w.int_value & BSX_LUA_UI_HUD_FLAG_SOLO) != 0;
            out.hide_when_closed = (w.int_value & BSX_LUA_UI_HUD_FLAG_HIDE_WHEN_CLOSED) != 0;
            out.w = (std::isfinite(w.color[0]) && w.color[0] >= 120.0f && w.color[0] <= 4096.0f) ? w.color[0] : 0.0f;
            out.h = (std::isfinite(w.color[1]) && w.color[1] >= 80.0f && w.color[1] <= 4096.0f) ? w.color[1] : 0.0f;
            return true;
        }
    }
    return false;
}
template <typename PanelT, uint32_t MaxW>
bool panel_is_hud_impl(const PanelT& p, float& alpha_out, float& x_out, float& y_out) noexcept {
    const uint32_t count = (std::min)(p.widget_count, MaxW);
    for (uint32_t i = 0; i < count; ++i) {
        const auto& w = p.widgets[i];
        if (w.kind == BSX_LUA_UI_HUD_CONFIG) {
            if (w.bool_value == 0) return false;
            alpha_out = (w.float_value >= 0.0f && w.float_value <= 1.0f) ? w.float_value : 0.45f;
            x_out = w.min_value;
            y_out = w.max_value;
            return true;
        }
    }
    return false;
}
bool panel_is_hud(const bsx_lua_ui_panel_v2& p, float& alpha_out, float& x_out, float& y_out) noexcept {
    return panel_is_hud_impl<bsx_lua_ui_panel_v2, uint32_t(BSX_LUA_UI_MAX_WIDGETS)>(p, alpha_out, x_out, y_out);
}
bool panel_is_hud(const bsx_lua_ui_panel_v3& p, float& alpha_out, float& x_out, float& y_out) noexcept {
    return panel_is_hud_impl<bsx_lua_ui_panel_v3, uint32_t(BSX_LUA_UI_V3_MAX_WIDGETS)>(p, alpha_out, x_out, y_out);
}
bool panel_is_hud(const bsx_lua_ui_panel_v4& p, float& alpha_out, float& x_out, float& y_out) noexcept {
    return panel_is_hud_impl<bsx_lua_ui_panel_v4, uint32_t(BSX_LUA_UI_V4_MAX_WIDGETS)>(p, alpha_out, x_out, y_out);
}
bool panel_is_hud(const bsx_lua_ui_panel_v5& p, float& alpha_out, float& x_out, float& y_out) noexcept {
    return panel_is_hud_impl<bsx_lua_ui_panel_v5, uint32_t(BSX_LUA_UI_V5_MAX_WIDGETS)>(p, alpha_out, x_out, y_out);
}
bool model_has_hud(const Model& m) noexcept {
    HudPanelConfig cfg{};
    for (const auto& p : m.script_panels) {
        if (panel_hud_config(p, cfg)) return true;
    }
    return false;
}
bool model_has_pinned_hud(const Model& m) noexcept {
    HudPanelConfig cfg{};
    for (const auto& p : m.script_panels) {
        if (panel_hud_config(p, cfg) && !cfg.hide_when_closed) return true;
    }
    return false;
}
bool model_has_solo_hud(const Model& m) noexcept {
    HudPanelConfig cfg{};
    for (const auto& p : m.script_panels) {
        if (!panel_hud_config(p, cfg) || !cfg.solo) continue;
        bool paused = false;
        for (const auto& sr : m.script_rows) {
            if (sr.folder == p.owner) { paused = sr.is_paused; break; }
        }
        if (!paused) return true;
    }
    return false;
}
std::string hud_pos_key(std::string_view owner, std::string_view title) {
    std::string raw;
    raw.reserve(owner.size() + 1 + title.size());
    raw.append(owner);
    raw.push_back('.');
    raw.append(title);
    std::string out;
    out.reserve((std::min)(raw.size(), size_t(128)));
    for (char ch : raw) {
        if (out.size() >= 128) break;
        const unsigned char u = static_cast<unsigned char>(ch);
        if (std::isalnum(u) || ch == '_' || ch == '-' || ch == '.') out.push_back(ch);
        else out.push_back('_');
    }
    return out.empty() || out == "." ? std::string("hud") : out;
}
std::map<std::string, std::pair<float, float>> load_hud_positions(const std::string& path) {
    std::map<std::string, std::pair<float, float>> out;
    if (path.empty()) return out;
    std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
    if (!in) return out;
    std::string line;
    bool in_section = false;
    while (std::getline(in, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.pop_back();
        size_t start = 0;
        while (start < line.size() && (line[start] == ' ' || line[start] == '\t')) ++start;
        if (start >= line.size() || line[start] == '#' || line[start] == ';') continue;
        std::string_view sv(line.data() + start, line.size() - start);
        if (sv.front() == '[' && sv.back() == ']') {
            in_section = (sv == "[HudPositions]");
            continue;
        }
        if (!in_section) continue;
        const size_t eq = sv.find('=');
        if (eq == std::string_view::npos || eq == 0) continue;
        std::string_view k = sv.substr(0, eq);
        while (!k.empty() && (k.back() == ' ' || k.back() == '\t')) k.remove_suffix(1);
        std::string_view val = sv.substr(eq + 1);
        const size_t comma = val.find(',');
        if (comma == std::string_view::npos) continue;
        std::string xs(val.substr(0, comma));
        std::string ys(val.substr(comma + 1));
        char* endx = nullptr;
        char* endy = nullptr;
        const float fx = std::strtof(xs.c_str(), &endx);
        const float fy = std::strtof(ys.c_str(), &endy);
        if (endx == xs.c_str() || endy == ys.c_str()) continue;
        if (!std::isfinite(fx) || !std::isfinite(fy) ||
            fx < 0.0f || fy < 0.0f || fx > 16384.0f || fy > 16384.0f) continue;
        out[std::string(k)] = {fx, fy};
    }
    return out;
}
bool save_hud_positions(const std::string& path, const std::map<std::string, std::pair<float, float>>& positions) {
    if (path.empty()) return false;
    try {
        const auto target = std::filesystem::u8path(path);
        const auto tmp = std::filesystem::u8path(path + ".tmp");
        std::error_code ec;
        if (target.has_parent_path()) std::filesystem::create_directories(target.parent_path(), ec);
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            if (!out) return false;
            out << "[HudPositions]\n";
            for (const auto& [k, pos] : positions) {
                if (!std::isfinite(pos.first) || !std::isfinite(pos.second)) continue;
                char buf[64]{};
                std::snprintf(buf, sizeof buf, "%.1f,%.1f", pos.first, pos.second);
                out << k << "=" << buf << "\n";
            }
            out.flush();
            if (!out) return false;
        }
#ifdef _WIN32
        if (MoveFileExW(tmp.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING)) {
            return true;
        }
        std::error_code cp_ec;
        std::filesystem::copy_file(tmp, target, std::filesystem::copy_options::overwrite_existing, cp_ec);
        std::error_code rm_ec;
        std::filesystem::remove(tmp, rm_ec);
        return !cp_ec;
#else
        std::filesystem::rename(tmp, target, ec);
        if (ec) {
            std::error_code cp_ec;
            std::filesystem::copy_file(tmp, target, std::filesystem::copy_options::overwrite_existing, cp_ec);
            std::error_code rm_ec;
            std::filesystem::remove(tmp, rm_ec);
            return !cp_ec;
        }
        return true;
#endif
    } catch (...) {
        return false;
    }
}
bool submit_ui_action(const bsx_interface& api, uint64_t panel_id, uint64_t widget_id,
                      uint32_t kind, bool bool_value, float float_value) {
    const auto* s = ui_service(api);
    return s && s->submit_action(s->context, panel_id, widget_id, kind, bool_value ? 1 : 0, float_value) == 1;
}
bool submit_ui_action_v2(const bsx_interface& api, uint64_t panel_id, uint64_t widget_id,
                         uint32_t kind, bool bool_value, float float_value,
                         int32_t int_value, const char* text_utf8) {
    if (const auto* s2 = ui_service_v2(api)) {
        return s2->submit_action(s2->context, panel_id, widget_id, kind,
                                 bool_value ? 1 : 0, float_value, int_value, text_utf8) == 1;
    }
    if (kind <= BSX_LUA_UI_SLIDER) {
        return submit_ui_action(api, panel_id, widget_id, kind, bool_value, float_value);
    }
    return false;
}
bool submit_ui_action_v3(const bsx_interface& api, uint64_t panel_id, uint64_t widget_id,
                         uint32_t kind, bool bool_value, float float_value,
                         int32_t int_value, const char* text_utf8,
                         const float* color_rgba4) {
    if (const auto* s5 = ui_service_v5(api)) {
        return s5->submit_action(s5->context, panel_id, widget_id, kind,
                                 bool_value ? 1 : 0, float_value, int_value, text_utf8, color_rgba4) == 1;
    }
    if (const auto* s4 = ui_service_v4(api)) {
        return s4->submit_action(s4->context, panel_id, widget_id, kind,
                                 bool_value ? 1 : 0, float_value, int_value, text_utf8, color_rgba4) == 1;
    }
    if (const auto* s3 = ui_service_v3(api)) {
        return s3->submit_action(s3->context, panel_id, widget_id, kind,
                                 bool_value ? 1 : 0, float_value, int_value, text_utf8, color_rgba4) == 1;
    }
    if (kind != BSX_LUA_UI_COLOR_PICKER) {
        return submit_ui_action_v2(api, panel_id, widget_id, kind, bool_value, float_value, int_value, text_utf8);
    }
    return false;
}
std::vector<ScriptRow> parse_script_rows(std::string_view text) {
    std::vector<ScriptRow> rows;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string_view::npos) end = text.size();
        auto line = text.substr(pos, end - pos);
        pos = end + 1;
        while (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        if (line.size() < 4 || line[0] != '[') continue;
        const size_t close = line.find(']', 1);
        if (close == std::string_view::npos || close == 1) continue;
        const auto folder = line.substr(1, close - 1);
        if (folder == "<console>") continue;
        auto rem = line.substr(close + 1);
        while (!rem.empty() && rem.front() == ' ') rem.remove_prefix(1);
        if (rem.empty()) continue;
        ScriptRow row;
        row.folder = std::string(folder);
        // Legacy console-only providers. Search backwards before diagnostics
        // for an actual state, leaving ": " in the display name intact.
        const auto summary = rem.substr(0, rem.find("; errors="));
        size_t colon = summary.rfind(": ");
        while (colon != summary.npos && colon > 0) {
            const auto tail = summary.substr(colon + 2);
            if (tail == "on" || tail.rfind("on (", 0) == 0 || tail.rfind("on [paused]", 0) == 0 ||
                tail == "pending" || tail == "off" || tail.rfind("off: ", 0) == 0) break;
            colon = summary.rfind(": ", colon - 1);
        }
        if (colon != std::string_view::npos && colon > 0) {
            row.name = std::string(rem.substr(0, colon));
            row.state = std::string(rem.substr(colon + 2));
        } else {
            row.name = row.folder;
            row.state = std::string(rem);
        }
        row.is_on = row.state == "on" || row.state.rfind("on ", 0) == 0 || row.state.rfind("on;", 0) == 0;
        row.is_paused = row.is_on && row.state.find(" [paused]") < row.state.find("; errors=");
        rows.push_back(std::move(row));
    }
    return rows;
}

const bsx_lua_conflicts_service_v1* conflicts_service(const bsx_interface& api) {
    if (!api.get_service) return nullptr;
    const auto* s = static_cast<const bsx_lua_conflicts_service_v1*>(api.get_service(BSX_LUA_CONFLICTS_SERVICE_V1));
    return s && s->struct_size >= sizeof(*s) && s->api_version == BSX_LUA_CONFLICTS_V1_VERSION &&
           s->snapshot_json && s->set_hook_override && s->clear_overrides ? s : nullptr;
}

namespace {
struct JVal {
    enum Kind { Null, Bool, Num, Str, Arr, Obj } kind = Null;
    bool b = false;
    double n = 0.0;
    std::string s;
    std::vector<JVal> arr;
    std::vector<std::pair<std::string, JVal>> obj;
    const JVal* get(std::string_view k) const noexcept {
        for (const auto& [fk, fv] : obj) if (fk == k) return &fv;
        return nullptr;
    }
    std::string str(std::string_view k) const {
        const auto* v = get(k);
        return v && v->kind == Str ? v->s : std::string{};
    }
    double num(std::string_view k, double def = 0.0) const noexcept {
        const auto* v = get(k);
        return v && v->kind == Num ? v->n : def;
    }
    bool flag(std::string_view k, bool def = false) const noexcept {
        const auto* v = get(k);
        return v && v->kind == Bool ? v->b : def;
    }
};
void skip_jws(std::string_view& sv) noexcept {
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r' || sv.front() == '\n'))
        sv.remove_prefix(1);
}
bool parse_jstr(std::string_view& sv, std::string& out) {
    skip_jws(sv);
    if (sv.empty() || sv.front() != '"') return false;
    sv.remove_prefix(1);
    out.clear();
    while (!sv.empty()) {
        char c = sv.front();
        sv.remove_prefix(1);
        if (c == '"') return true;
        if (c == '\\') {
            if (sv.empty()) return false;
            char e = sv.front();
            sv.remove_prefix(1);
            switch (e) {
            case '"': case '\\': case '/': out.push_back(e); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u':
                if (sv.size() < 4) return false;
                sv.remove_prefix(4);
                out.push_back('?');
                break;
            default: out.push_back(e); break;
            }
        } else {
            out.push_back(c);
        }
    }
    return false;
}
bool parse_jval(std::string_view& sv, JVal& out, int depth = 0) {
    if (depth > 16) return false;
    skip_jws(sv);
    if (sv.empty()) return false;
    char c = sv.front();
    if (c == '"') {
        out.kind = JVal::Str;
        return parse_jstr(sv, out.s);
    }
    if (c == '{') {
        out.kind = JVal::Obj;
        sv.remove_prefix(1);
        skip_jws(sv);
        if (!sv.empty() && sv.front() == '}') { sv.remove_prefix(1); return true; }
        while (!sv.empty()) {
            std::string k;
            if (!parse_jstr(sv, k)) return false;
            skip_jws(sv);
            if (sv.empty() || sv.front() != ':') return false;
            sv.remove_prefix(1);
            JVal v;
            if (!parse_jval(sv, v, depth + 1)) return false;
            out.obj.emplace_back(std::move(k), std::move(v));
            skip_jws(sv);
            if (!sv.empty() && sv.front() == ',') { sv.remove_prefix(1); continue; }
            if (!sv.empty() && sv.front() == '}') { sv.remove_prefix(1); return true; }
            return false;
        }
        return false;
    }
    if (c == '[') {
        out.kind = JVal::Arr;
        sv.remove_prefix(1);
        skip_jws(sv);
        if (!sv.empty() && sv.front() == ']') { sv.remove_prefix(1); return true; }
        while (!sv.empty()) {
            JVal v;
            if (!parse_jval(sv, v, depth + 1)) return false;
            out.arr.push_back(std::move(v));
            skip_jws(sv);
            if (!sv.empty() && sv.front() == ',') { sv.remove_prefix(1); continue; }
            if (!sv.empty() && sv.front() == ']') { sv.remove_prefix(1); return true; }
            return false;
        }
        return false;
    }
    if (sv.rfind("true", 0) == 0) { out.kind = JVal::Bool; out.b = true; sv.remove_prefix(4); return true; }
    if (sv.rfind("false", 0) == 0) { out.kind = JVal::Bool; out.b = false; sv.remove_prefix(5); return true; }
    if (sv.rfind("null", 0) == 0) { out.kind = JVal::Null; sv.remove_prefix(4); return true; }
    std::size_t len = 0;
    while (len < sv.size()) {
        char ch = sv[len];
        if ((ch >= '0' && ch <= '9') || ch == '-' || ch == '+' || ch == '.' || ch == 'e' || ch == 'E') ++len;
        else break;
    }
    if (len == 0) return false;
    try {
        std::string tmp(sv.substr(0, len));
        out.kind = JVal::Num;
        out.n = std::stod(tmp);
        sv.remove_prefix(len);
        return true;
    } catch (...) {
        return false;
    }
}
}

std::vector<HookConflictChannel> parse_conflicts_json(std::string_view json) {
    std::vector<HookConflictChannel> out;
    JVal root;
    if (!parse_jval(json, root) || root.kind != JVal::Obj) return out;
    const auto* chs = root.get("channels");
    if (!chs || chs->kind != JVal::Arr) return out;
    for (const auto& c : chs->arr) {
        if (c.kind != JVal::Obj) continue;
        HookConflictChannel ch;
        ch.channel = c.str("channel");
        if (ch.channel.empty()) continue;
        ch.effective_value = c.num("effective_value", 1.0);
        ch.winner = c.str("winner");
        ch.conflict = c.flag("conflict", false);
        const auto* ents = c.get("entries");
        if (ents && ents->kind == JVal::Arr) {
            for (const auto& e : ents->arr) {
                if (e.kind != JVal::Obj) continue;
                HookConflictEntry he;
                he.script_id = e.str("script_id");
                he.priority = static_cast<int>(e.num("priority", 0.0));
                he.effective_priority = static_cast<int>(e.num("effective_priority", 0.0));
                he.muted = e.flag("muted", false);
                he.enabled = e.flag("enabled", true);
                he.mult = e.num("mult", 1.0);
                he.add = e.num("add", 0.0);
                he.has_override = e.flag("has_override", false);
                ch.entries.push_back(std::move(he));
            }
        }
        out.push_back(std::move(ch));
    }
    return out;
}

std::vector<HookConflictChannel> snapshot_conflicts(const bsx_interface& api) {
    const auto* cs = conflicts_service(api);
    if (!cs) return {};
    std::vector<char> buf(65536, 0);
    const size_t needed = cs->snapshot_json(cs->context, buf.data(), buf.size());
    if (needed > buf.size()) {
        buf.assign(needed, 0);
        cs->snapshot_json(cs->context, buf.data(), buf.size());
    }
    return parse_conflicts_json(std::string_view(buf.data()));
}

bool set_hook_override(const bsx_interface& api, const std::string& channel, const std::string& script_id,
                       bool has_priority, int priority, bool has_muted, bool muted, std::string& notice_out, size_t lang_idx) {
    const auto* cs = conflicts_service(api);
    if (!cs) {
        notice_out = tr(lang_idx, StrId::NoticeConflictsUnavailable);
        return false;
    }
    char err[256]{};
    if (cs->set_hook_override(cs->context, channel.c_str(), script_id.c_str(),
                              has_priority ? 1 : 0, priority, has_muted ? 1 : 0, muted ? 1 : 0,
                              err, sizeof err) == BSX_OK) {
        notice_out = tr_fmt(lang_idx, StrId::NoticeOverrideUpdated, {{"script", script_id}, {"channel", channel}});
        return true;
    }
    notice_out = err[0] ? std::string(err) : tr(lang_idx, StrId::NoticeOverrideFailed);
    return false;
}

bool clear_hook_overrides(const bsx_interface& api, std::string& notice_out, size_t lang_idx) {
    const auto* cs = conflicts_service(api);
    if (!cs) {
        notice_out = tr(lang_idx, StrId::NoticeConflictsUnavailable);
        return false;
    }
    char err[256]{};
    if (cs->clear_overrides(cs->context, err, sizeof err) == BSX_OK) {
        notice_out = tr(lang_idx, StrId::NoticeOverridesCleared);
        return true;
    }
    notice_out = err[0] ? std::string(err) : tr(lang_idx, StrId::NoticeOverridesClearFailed);
    return false;
}

Model snapshot(const bsx_interface& api, const Config& config, const std::string& version, const std::string& build, bool full, size_t lang_idx) {
    Model m;
    const std::string api_ver_str = std::to_string(api.api_version);
    m.versions = tr_fmt(lang_idx, StrId::VersionsBar, {
        {"bsx_ver", api.bsx_version ? std::string_view(api.bsx_version) : std::string_view(tr(lang_idx, StrId::CommonUnknown))},
        {"api_ver", api_ver_str},
        {"cdal_ver", version},
        {"db_build", build.empty() ? std::string_view(tr(lang_idx, StrId::CommonUnavailable)) : std::string_view(build)}
    });
    if (full) {
        const auto* status = api.get_service ? static_cast<const bsx_status_service_v1*>(api.get_service("BSX.Status/1")) : nullptr;
        if (status && status->struct_size >= sizeof(*status) && status->api_version == 1 && status->count && status->at) {
            const auto count = (std::min)(status->count(), uint32_t(4096));
            for (uint32_t i = 0; i < count; ++i) {
                bsx_status_row_v1 row{};
                if (status->at(i, &row) != BSX_OK) continue;
                m.plugins.push_back({row.name, row.version, row.state == BSX_PLUGIN_LOADED ? "on" : "off", row.reason, row.status});
                // BSX.Status/1 appends BSX.Lua.Status/1 rows. Use its separate
                // localized name and state even for names ending in ": on".
                const std::string_view file(row.file);
                constexpr std::string_view prefix = "scripts/";
                if (file.rfind(prefix, 0) != 0) continue;
                const std::string folder(file.substr(prefix.size()));
                if (folder.empty() || folder == "<console>") continue;
                const bool on = row.state == BSX_PLUGIN_LOADED;
                std::string state = row.status[0] ? row.status : row.reason;
                // The status service puts diagnostics first. Keep the script
                // state first in the UI and ignore pause text in errors.
                const auto sep = state.rfind(on ? "; on" : "; off:");
                if (sep != state.npos) state = state.substr(sep + 2) + "; " + state.substr(0, sep);
                const bool is_paused = on && state.find(" [paused]") < state.find("; errors=");
                m.script_rows.push_back({folder, row.name[0] ? row.name : folder, state, on, is_paused});
            }
        } else m.plugins.push_back({tr(lang_idx, StrId::StatusPluginDetailsUnavail), "", "", tr(lang_idx, StrId::StatusPluginStatusNeedsLoader), ""});
        const auto* lua = console_service(api);
        if (lua) {
            // Bounded copies; the service may change between calls, so no size-query allocation.
            std::vector<char> buffer(128 * 1024);
            lua->scripts(lua->context, buffer.data(), buffer.size()); m.scripts = buffer.data();
            if (m.script_rows.empty()) m.script_rows = parse_script_rows(m.scripts);
            lua->output(lua->context, buffer.data(), buffer.size()); m.output = buffer.data();
            m.console_available = true;
        } else m.scripts = tr(lang_idx, StrId::StatusLuaConsoleUnavail);
    }
    m.settings_available = settings_service(api) != nullptr;
    m.textures_available = textures_service(api) != nullptr;
    auto copy_v3_widget = [](const bsx_lua_ui_widget_v3& sw, bsx_lua_ui_widget_v5& dw) {
        dw.widget_id = sw.widget_id;
        dw.kind = sw.kind;
        dw.bool_value = sw.bool_value;
        dw.float_value = sw.float_value;
        dw.min_value = sw.min_value;
        dw.max_value = sw.max_value;
        dw.int_value = sw.int_value;
        for (int ci = 0; ci < 4; ++ci) dw.color[ci] = sw.color[ci];
        std::memcpy(dw.label, sw.label, (std::min)(sizeof(dw.label), sizeof(sw.label)));
        std::memcpy(dw.text_value, sw.text_value, (std::min)(sizeof(dw.text_value), sizeof(sw.text_value)));
        std::memcpy(dw.items_nul, sw.items_nul, (std::min)(sizeof(dw.items_nul), sizeof(sw.items_nul)));
    };
    if (const auto* lua_ui5 = ui_service_v5(api)) {
        thread_local std::vector<bsx_lua_ui_panel_v5> panels(BSX_LUA_UI_V5_MAX_PANELS);
        if (panels.size() < BSX_LUA_UI_V5_MAX_PANELS) panels.resize(BSX_LUA_UI_V5_MAX_PANELS);
        const auto active = lua_ui5->snapshot(lua_ui5->context, panels.data(), panels.size());
        const auto count = (std::min)(active, panels.size());
        m.script_panels.assign(panels.begin(), panels.begin() + static_cast<std::ptrdiff_t>(count));
    } else if (const auto* lua_ui4 = ui_service_v4(api)) {
        std::vector<bsx_lua_ui_panel_v4> panels(BSX_LUA_UI_V4_MAX_PANELS);
        const auto active = lua_ui4->snapshot(lua_ui4->context, panels.data(), panels.size());
        const auto count = (std::min)(active, panels.size());
        m.script_panels.resize(count);
        for (size_t i = 0; i < count; ++i) {
            const auto& sp = panels[i];
            auto& dp = m.script_panels[i];
            std::memset(&dp, 0, sizeof(dp));
            dp.panel_id = sp.panel_id;
            std::memcpy(dp.owner, sp.owner, (std::min)(sizeof(dp.owner), sizeof(sp.owner)));
            std::memcpy(dp.title, sp.title, (std::min)(sizeof(dp.title), sizeof(sp.title)));
            dp.widget_count = (std::min)(sp.widget_count, uint32_t(BSX_LUA_UI_V4_MAX_WIDGETS));
            for (uint32_t j = 0; j < dp.widget_count; ++j) copy_v3_widget(sp.widgets[j], dp.widgets[j]);
        }
    } else if (const auto* lua_ui3 = ui_service_v3(api)) {
        std::vector<bsx_lua_ui_panel_v3> panels(BSX_LUA_UI_V3_MAX_PANELS);
        const auto active = lua_ui3->snapshot(lua_ui3->context, panels.data(), panels.size());
        const auto count = (std::min)(active, panels.size());
        m.script_panels.resize(count);
        for (size_t i = 0; i < count; ++i) {
            const auto& sp = panels[i];
            auto& dp = m.script_panels[i];
            std::memset(&dp, 0, sizeof(dp));
            dp.panel_id = sp.panel_id;
            std::memcpy(dp.owner, sp.owner, (std::min)(sizeof(dp.owner), sizeof(sp.owner)));
            std::memcpy(dp.title, sp.title, (std::min)(sizeof(dp.title), sizeof(sp.title)));
            dp.widget_count = (std::min)(sp.widget_count, uint32_t(BSX_LUA_UI_V3_MAX_WIDGETS));
            for (uint32_t j = 0; j < dp.widget_count; ++j) copy_v3_widget(sp.widgets[j], dp.widgets[j]);
        }
    } else if (const auto* lua_ui2 = ui_service_v2(api)) {
        std::vector<bsx_lua_ui_panel_v2> panels(BSX_LUA_UI_MAX_PANELS);
        const auto active = lua_ui2->snapshot(lua_ui2->context, panels.data(), panels.size());
        const auto count = (std::min)(active, panels.size());
        m.script_panels.resize(count);
        for (size_t i = 0; i < count; ++i) {
            const auto& sp = panels[i];
            auto& dp = m.script_panels[i];
            std::memset(&dp, 0, sizeof(dp));
            dp.panel_id = sp.panel_id;
            std::memcpy(dp.owner, sp.owner, (std::min)(sizeof(dp.owner), sizeof(sp.owner)));
            std::memcpy(dp.title, sp.title, (std::min)(sizeof(dp.title), sizeof(sp.title)));
            dp.widget_count = (std::min)(sp.widget_count, uint32_t(BSX_LUA_UI_MAX_WIDGETS));
            for (uint32_t j = 0; j < dp.widget_count; ++j) {
                const auto& sw = sp.widgets[j];
                auto& dw = dp.widgets[j];
                dw.widget_id = sw.widget_id;
                dw.kind = sw.kind;
                dw.bool_value = sw.bool_value;
                dw.float_value = sw.float_value;
                dw.min_value = sw.min_value;
                dw.max_value = sw.max_value;
                dw.int_value = sw.int_value;
                for (int ci = 0; ci < 4; ++ci) dw.color[ci] = 1.0f;
                std::memcpy(dw.label, sw.label, (std::min)(sizeof(dw.label), sizeof(sw.label)));
                std::memcpy(dw.text_value, sw.text_value, (std::min)(sizeof(dw.text_value), sizeof(sw.text_value)));
                std::memcpy(dw.items_nul, sw.items_nul, (std::min)(sizeof(dw.items_nul), sizeof(sw.items_nul)));
            }
        }
    } else if (const auto* lua_ui = ui_service(api)) {
        std::vector<bsx_lua_ui_panel_v1> panels(BSX_LUA_UI_MAX_PANELS);
        const auto active = lua_ui->snapshot(lua_ui->context, panels.data(), panels.size());
        const auto count = (std::min)(active, panels.size());
        m.script_panels.resize(count);
        for (size_t i = 0; i < count; ++i) {
            const auto& sp = panels[i];
            auto& dp = m.script_panels[i];
            std::memset(&dp, 0, sizeof(dp));
            dp.panel_id = sp.panel_id;
            std::memcpy(dp.owner, sp.owner, (std::min)(sizeof(dp.owner), sizeof(sp.owner)));
            std::memcpy(dp.title, sp.title, (std::min)(sizeof(dp.title), sizeof(sp.title)));
            dp.widget_count = (std::min)(sp.widget_count, uint32_t(BSX_LUA_UI_MAX_WIDGETS));
            for (uint32_t j = 0; j < dp.widget_count; ++j) {
                const auto& sw = sp.widgets[j];
                auto& dw = dp.widgets[j];
                dw.widget_id = sw.widget_id;
                dw.kind = sw.kind;
                dw.bool_value = sw.bool_value;
                dw.float_value = sw.float_value;
                dw.min_value = sw.min_value;
                dw.max_value = sw.max_value;
                for (int ci = 0; ci < 4; ++ci) dw.color[ci] = 1.0f;
                std::memcpy(dw.label, sw.label, (std::min)(sizeof(dw.label), sizeof(sw.label)));
            }
        }
    }
    if (full && api.plugin_dir_utf8) m.log = log_tail(std::filesystem::u8path(api.plugin_dir_utf8).parent_path() / "bsx.log", config.log_lines, lang_idx);
    m.toasts = snapshot_toasts(api);
    snapshot_draws_into(api, m.draws);
    if (full) {
        m.pending_approvals = snapshot_pending_approvals(api);
        m.pending_approvals_v2 = snapshot_pending_approvals_v2(api);
        m.conflicts_available = conflicts_service(api) != nullptr;
        m.conflict_channels = m.conflicts_available ? snapshot_conflicts(api) : std::vector<HookConflictChannel>{};
    }
    return m;
}
}
