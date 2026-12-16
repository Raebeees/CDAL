// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "overlay.hpp"
#include "bidi_arabic.hpp"
#include "hotkey_capture.hpp"
#include "item_width.hpp"
#include "reshade_cursor.hpp"
#include <algorithm>
#include <Psapi.h>
#include <imgui.h>
#include <reshade_events.hpp>
// Import only the pinned official function-table type, never inline replacements
// for ImGui symbols (the standalone renderer links its own ImGui implementation).
#define RESHADE_API_LIBRARY_EXPORT
#include <reshade_overlay.hpp>
#undef RESHADE_API_LIBRARY_EXPORT

namespace bsx::overlay {
namespace {
const imgui_function_table_19191* table = nullptr;
bool cursor_fallback_logged = false;
thread_local bool clamp_item_widths = false;
struct ScopedItemWidthClamp {
    bool prev;
    explicit ScopedItemWidthClamp(bool enable) noexcept : prev(clamp_item_widths) { clamp_item_widths = enable; }
    ~ScopedItemWidthClamp() noexcept { clamp_item_widths = prev; }
};
void fit_labeled_item_width(const char* label) {
    if (!clamp_item_widths || !label || !label[0] || !table ||
        !table->CalcTextSize || !table->GetContentRegionAvail ||
        !table->CalcItemWidth || !table->GetStyle || !table->SetNextItemWidth) {
        return;
    }
    const float label_w = table->CalcTextSize(label, nullptr, true, -1.0f).x;
    if (label_w <= 0.0f) return;
    const float avail_x = table->GetContentRegionAvail().x;
    const float planned_w = table->CalcItemWidth();
    const float fitted = fit_labeled_width(planned_w, avail_x, label_w, table->GetStyle().ItemInnerSpacing.x);
    if (fitted < planned_w) table->SetNextItemWidth(fitted);
}
struct ScopedStylePop {
    int count = 0;
    ~ScopedStylePop() {
        if (count > 0 && table && table->PopStyleColor) table->PopStyleColor(count);
    }
};
struct ScopedWindowEnd {
    bool active = false;
    ~ScopedWindowEnd() {
        if (active && table && table->End) table->End();
    }
};
ImGuiCol map_style_color(int kind) noexcept {
    switch (kind) {
    case 1: return ImGuiCol_Button;
    case 2: return ImGuiCol_ChildBg;
    case 3: return ImGuiCol_FrameBg;
    case 4: return ImGuiCol_Header;
    case 5: return ImGuiCol_TextDisabled;
    case 6: return ImGuiCol_ButtonHovered;
    case 7: return ImGuiCol_ButtonActive;
    case 8: return ImGuiCol_HeaderHovered;
    case 9: return ImGuiCol_HeaderActive;
    case 10: return ImGuiCol_Border;
    default: return ImGuiCol_Text;
    }
}
void draw(reshade::api::effect_runtime* runtime) {
    if (!app || app->off || !app->startup.ready()) return;
    try {
        std::unique_lock<std::recursive_mutex> lock(app->mutex, std::try_to_lock);
        if (!lock || app->off) return;
        const auto& io = table->GetIO();
        if (io.DisplaySize.x > 64.0f && io.DisplaySize.y > 64.0f) {
            set_draw_viewport(app->api, io.DisplaySize.x, io.DisplaySize.y);
        }
        const bool menu_open = app->open.load();
        const bool menu_play = menu_open && app->play_through.load(std::memory_order_relaxed);
        const bool menu_interactive = menu_open && !menu_play;
        const bool solo_hide_main = menu_open && app->has_solo_hud.load(std::memory_order_relaxed) &&
                                    !app->solo_show_main.load(std::memory_order_relaxed);
        const bool show_main_window = menu_open && !solo_hide_main;
        const bool want_solo_bar = solo_hide_main && menu_interactive;
        const bool want_hud = menu_open ? app->has_hud.load() : app->has_pinned_hud.load();
        const bool want_toasts = app->has_toasts.load();
        const bool want_draws = app->has_draws.load() || has_active_draws(app->api);
        if (!menu_interactive) {
            app->capturing_hotkey = false;
            app->capture_is_overlay_toggle = false;
        }
        if (!show_main_window && !want_solo_bar && !want_hud && !want_toasts && !want_draws) return;
        // Probe ReShade's active ImGui font for representative glyphs of the active language.
        // ReShade owns its own font atlas (ReShade.ini); fall back Overlay chrome to ENG if missing.
        {
            const uint32_t probe_cp = probe_codepoint_for_locale(app->locale.active_index);
            bool need_fallback = false;
            if (probe_cp != 0u && table->GetFont && table->ImFont_FindGlyphNoFallback) {
                ImFont* cur_font = table->GetFont();
                need_fallback = !cur_font ||
                    table->ImFont_FindGlyphNoFallback(cur_font, static_cast<ImWchar>(probe_cp)) == nullptr;
            }
            if (need_fallback) {
                if (!app->locale.reshade_glyph_fallback) {
                    app->locale.reshade_glyph_fallback = true;
                    app->locale.display_index = 0u;
                    app->force_refresh.store(true, std::memory_order_release);
                    if (!app->locale.reshade_fallback_logged) {
                        app->locale.reshade_fallback_logged = true;
                        const std::string msg = "ReShade font lacks glyphs for " + app->locale.active_code +
                            "; showing English in BSX Overlay (set a Unicode/CJK font in ReShade.ini).";
                        app->log(msg.c_str());
                    }
                }
            } else if (app->locale.reshade_glyph_fallback) {
                app->locale.reshade_glyph_fallback = false;
                app->locale.display_index = app->locale.active_index;
                app->force_refresh.store(true, std::memory_order_release);
            }
        }
        if (menu_interactive) runtime->block_input_next_frame();
        const WidgetsV1 widgets{
            [](const char* text) { table->TextUnformatted(shape_imgui_text(text).c_str(), nullptr); },
            [] { table->Separator(); },
            [](const char* label) { return table->CollapsingHeader(shape_imgui_label(label).c_str(), ImGuiTreeNodeFlags_DefaultOpen); },
            [](char* data, size_t size) { return table->InputText("##console", data, size, ImGuiInputTextFlags_EnterReturnsTrue, nullptr, nullptr); },
            [](const char* label) { return table->Button(shape_imgui_label(label).c_str(), ImVec2(0, 0)); },
            [](const char* label, bool* value) { return table->Checkbox(shape_imgui_label(label).c_str(), value); },
            [](const char* label, float* value, float lo, float hi) { const auto s = shape_imgui_label(label); fit_labeled_item_width(s.c_str()); return table->SliderFloat(s.c_str(), value, lo, hi, "%.2f", 0); },
            [](int id) { table->PushID4(id); },
            [] { table->PopID(); },
            [] { table->SameLine(0.0f, -1.0f); },
            [](float frac, const char* ov) { const auto s = shape_imgui_text(ov); table->ProgressBar(frac, ImVec2(-1.0f, 0.0f), (ov && ov[0]) ? s.c_str() : nullptr); },
            [](const char* label, int* cur, const char* items_nul) { const auto s = shape_imgui_label(label); const auto si = shape_imgui_items_nul(items_nul); fit_labeled_item_width(s.c_str()); return table->Combo2(s.c_str(), cur, si.c_str(), -1); },
            [](const char* label, char* data, size_t size) { const auto s = shape_imgui_label(label); fit_labeled_item_width(s.c_str()); return table->InputText(s.c_str(), data, size, ImGuiInputTextFlags_EnterReturnsTrue, nullptr, nullptr); },
            [](const char* label, bool default_open) {
                return table->CollapsingHeader(shape_imgui_label(label).c_str(), default_open ? ImGuiTreeNodeFlags_DefaultOpen : 0);
            },
            nullptr,
            [](char* data, size_t size, bool (*on_hist)(char*, size_t, int, void*), void* user) {
                struct HistCtx { bool (*fn)(char*, size_t, int, void*); void* u; } hctx{on_hist, user};
                auto cb = [](ImGuiInputTextCallbackData* d) -> int {
                    if (!d || !(d->EventFlag & ImGuiInputTextFlags_CallbackHistory) || !d->UserData) return 0;
                    const auto* c = static_cast<const HistCtx*>(d->UserData);
                    const int dir = d->EventKey == ImGuiKey_UpArrow ? -1 : (d->EventKey == ImGuiKey_DownArrow ? 1 : 0);
                    if (dir != 0 && c->fn && c->fn(d->Buf, static_cast<size_t>(d->BufSize), dir, c->u)) {
                        const int nlen = static_cast<int>(std::strlen(d->Buf));
                        d->BufTextLen = nlen;
                        d->CursorPos = d->SelectionStart = d->SelectionEnd = nlen;
                        d->BufDirty = true;
                    }
                    return 0;
                };
                return table->InputText("##console", data, size,
                    ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackHistory, cb, &hctx);
            },
            [](char* out, size_t cap, bool* cancelled, bool* cleared) {
                return poll_imgui_hotkey_capture(
                    table->GetIO(), [](ImGuiKey k) { return table->IsKeyPressed && table->IsKeyPressed(k, false); },
                    out, cap, cancelled, cleared);
            },
            [](const char* label, float col[4]) {
                const auto s = shape_imgui_label(label);
                fit_labeled_item_width(s.c_str());
                return table->ColorEdit4 && table->ColorEdit4(s.c_str(), col, 0);
            },
            [](const char* str_id) {
                return table->BeginTabBar && table->BeginTabBar(str_id, 0);
            },
            [] {
                if (table->EndTabBar) table->EndTabBar();
            },
            [](const char* label) {
                return table->BeginTabItem && table->BeginTabItem(shape_imgui_label(label).c_str(), nullptr, 0);
            },
            [] {
                if (table->EndTabItem) table->EndTabItem();
            },
            [](const char* str_id, float w, float h, bool border) {
                return table->BeginChild && table->BeginChild(str_id, ImVec2(w, h),
                    border ? ImGuiChildFlags_Borders : ImGuiChildFlags_None, 0);
            },
            [] {
                if (table->EndChild) table->EndChild();
            },
            [](const char* label, bool selected) {
                return table->Selectable && table->Selectable(shape_imgui_label(label).c_str(), selected, 0, ImVec2(0, 0));
            },
            [](float width) {
                if (table->SetNextItemWidth) table->SetNextItemWidth(width);
            },
            [] {
                return table->IsItemHovered && table->IsItemHovered(0);
            },
            [] {
                return table->BeginTooltip && table->BeginTooltip();
            },
            [] {
                if (table->EndTooltip) table->EndTooltip();
            },
            [](const char* label, bool default_open) {
                return table->TreeNodeEx && table->TreeNodeEx(shape_imgui_label(label).c_str(), default_open ? ImGuiTreeNodeFlags_DefaultOpen : 0);
            },
            [] {
                if (table->TreePop) table->TreePop();
            },
            [](const char* label, float* v, float speed, float vmin, float vmax) {
                const auto s = shape_imgui_label(label);
                fit_labeled_item_width(s.c_str());
                return table->DragFloat && table->DragFloat(s.c_str(), v, speed, vmin, vmax, "%.2f", 0);
            },
            [](const char* label, char* buf, size_t cap, float height) {
                const auto s = shape_imgui_label(label);
                fit_labeled_item_width(s.c_str());
                return table->InputTextMultiline &&
                    table->InputTextMultiline(s.c_str(), buf, cap, ImVec2(0.0f, height), 0, nullptr, nullptr);
            },
            [](const char* str_id, int columns) {
                return table->BeginTable && table->BeginTable(str_id, columns,
                    ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp,
                    ImVec2(0.0f, 0.0f), 0.0f);
            },
            [] {
                if (table->EndTable) table->EndTable();
            },
            [] {
                if (table->TableNextRow) table->TableNextRow(0, 0.0f);
            },
            [] {
                return table->TableNextColumn && table->TableNextColumn();
            },
            [](const char* label) {
                if (table->TableSetupColumn) table->TableSetupColumn(shape_imgui_label(label).c_str(), 0, 0.0f, 0);
            },
            [] {
                if (table->TableHeadersRow) table->TableHeadersRow();
            },
            [](const char* text, const float col[4]) {
                const auto s = shape_imgui_text(text);
                if (col && table->PushStyleColor2 && table->PopStyleColor) {
                    table->PushStyleColor2(ImGuiCol_Text, ImVec4(col[0], col[1], col[2], col[3]));
                    table->TextUnformatted(s.c_str(), nullptr);
                    table->PopStyleColor(1);
                } else {
                    table->TextUnformatted(s.c_str(), nullptr);
                }
            },
            [](int idx, const float col[4]) {
                if (table->PushStyleColor2) {
                    const ImVec4 v = col ? ImVec4(col[0], col[1], col[2], col[3]) : ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
                    table->PushStyleColor2(map_style_color(idx), v);
                }
            },
            [](int count) {
                if (table->PopStyleColor) table->PopStyleColor(count);
            },
            [](const char* label, char* data, size_t size) {
                const auto s = shape_imgui_label(label);
                fit_labeled_item_width(s.c_str());
                return table->InputText && table->InputText(s.c_str(), data, size, 0, nullptr, nullptr);
            },
            [](const char* label, const char* preview) {
                const auto s = shape_imgui_label(label);
                const auto sp = shape_imgui_text(preview);
                fit_labeled_item_width(s.c_str());
                return table->BeginCombo && table->BeginCombo(s.c_str(), sp.c_str(), 0);
            },
            [] {
                if (table->EndCombo) table->EndCombo();
            }};
        if (show_main_window) {
            bool open = true;
            const float bg_alpha = menu_play
                ? (static_cast<float>(std::clamp(app->config.pinned_alpha, 20, 100)) / 100.0f)
                : 1.0f;
            const ImGuiWindowFlags win_flags = menu_play
                ? (ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing)
                : 0;
            table->SetNextWindowSize(ImVec2(1080, 680), ImGuiCond_FirstUseEver);
            table->SetNextWindowBgAlpha(bg_alpha);
            ScopedStylePop style_guard;
            if (table->PushStyleColor2 && table->PopStyleColor) {
                table->PushStyleColor2(ImGuiCol_WindowBg, ImVec4(0.075f, 0.082f, 0.102f, bg_alpha * 0.96f));
                table->PushStyleColor2(ImGuiCol_ChildBg, ImVec4(0.095f, 0.104f, 0.128f, bg_alpha * 0.94f));
                table->PushStyleColor2(ImGuiCol_FrameBg, ImVec4(0.135f, 0.148f, 0.180f, 1.00f));
                table->PushStyleColor2(ImGuiCol_Button, ImVec4(0.175f, 0.190f, 0.232f, 1.00f));
                table->PushStyleColor2(ImGuiCol_Header, ImVec4(0.200f, 0.215f, 0.260f, 0.90f));
                table->PushStyleColor2(ImGuiCol_TitleBgActive, ImVec4(0.145f, 0.068f, 0.084f, 1.00f));
                style_guard.count = 6;
            }
            {
                ScopedWindowEnd win_guard{true};
                const std::string raw_title = std::string(tr(app->locale.display_index, StrId::WindowTitle)) + "###BSX status";
                const auto win_title = shape_imgui_label(raw_title.c_str());
                if (table->Begin(win_title.c_str(), menu_play ? nullptr : &open, win_flags)) {
                    ScopedItemWidthClamp clamp(true);
                    replay_ui(*app, widgets);
                }
            }
            if (!open) {
                app->open = false;
                app->play_through = false;
                app->solo_show_main = false;
                app->clear_input = true;
                app->capturing_hotkey = false;
            }
        }
        if (want_solo_bar) {
            const float vw = table->GetIO().DisplaySize.x > 0.0f ? table->GetIO().DisplaySize.x : 1920.0f;
            const float pill_x = (std::max)(vw - 16.0f, 16.0f);
            table->SetNextWindowBgAlpha(0.90f);
            table->SetNextWindowPos(ImVec2(pill_x, 16.0f), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
            const ImGuiWindowFlags pill_flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                ImGuiWindowFlags_NoNav | ImGuiWindowFlags_AlwaysAutoResize |
                ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoSavedSettings;
            {
                ScopedWindowEnd pill_guard{true};
                if (table->Begin("###BSX solo bar", nullptr, pill_flags)) {
                    const std::string raw_menu = std::string(tr(app->locale.display_index, StrId::OverlayShowBsxMenu)) + "##solo_show_main";
                    const auto menu_lbl = shape_imgui_label(raw_menu.c_str());
                    if (table->Button(menu_lbl.c_str(), ImVec2(0, 0))) {
                        app->solo_show_main.store(true, std::memory_order_relaxed);
                        app->force_refresh.store(true, std::memory_order_release);
                    }
                    table->SameLine(0.0f, -1.0f);
                    if (table->Button("X##solo_close", ImVec2(0, 0))) {
                        app->open = false;
                        app->play_through = false;
                        app->solo_show_main = false;
                        app->clear_input = true;
                        app->capturing_hotkey = false;
                    }
                }
            }
        }
        if (want_hud) {
            auto begin_hud = [](const char* title, float alpha, float x, float y, float w, float h, bool interactive,
                                float* out_x, float* out_y) -> bool {
                table->SetNextWindowBgAlpha(alpha);
                if (x >= 0.0f && y >= 0.0f) table->SetNextWindowPos(ImVec2(x, y), ImGuiCond_FirstUseEver, ImVec2(0, 0));
                else table->SetNextWindowPos(ImVec2(24.0f, 24.0f), ImGuiCond_FirstUseEver, ImVec2(0, 0));
                const bool sized = (w > 0.0f || h > 0.0f);
                if (sized) {
                    table->SetNextWindowSize(ImVec2(w > 0.0f ? w : 420.0f, h > 0.0f ? h : 320.0f), ImGuiCond_FirstUseEver);
                }
                const ImGuiWindowFlags flags = interactive
                    ? (sized ? ImGuiWindowFlags_NoFocusOnAppearing
                             : (ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing))
                    : (ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                       ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav |
                       (sized ? 0 : ImGuiWindowFlags_AlwaysAutoResize) | ImGuiWindowFlags_NoFocusOnAppearing);
                const auto shaped = shape_imgui_label(title);
                const bool ok = table->Begin(shaped.c_str(), nullptr, flags);
                if (ok) {
                    clamp_item_widths = sized;
                    if (out_x && out_y && table->GetWindowPos) {
                        const ImVec2 pos = table->GetWindowPos();
                        *out_x = pos.x;
                        *out_y = pos.y;
                    }
                }
                return ok;
            };
            auto end_hud = [] { clamp_item_widths = false; table->End(); };
            draw_hud_panels(*app, widgets, begin_hud, end_hud);
        }
        if (want_toasts) {
            auto begin_toast = [](const char* id, float alpha, float right_x, float y, float* out_h) -> bool {
                table->SetNextWindowBgAlpha(alpha);
                table->SetNextWindowPos(ImVec2(right_x, y), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
                const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
                    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoNav |
                    ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing;
                const bool ok = table->Begin(id, nullptr, flags);
                if (ok && out_h && table->GetWindowHeight) *out_h = table->GetWindowHeight();
                return ok;
            };
            auto text_line = [](uint32_t level, const char* text) {
                const auto shaped = shape_imgui_text(text);
                if (table->PushStyleColor2 && table->PopStyleColor) {
                    table->PushStyleColor2(ImGuiCol_Text, toast_level_color(level));
                    table->TextUnformatted(shaped.c_str(), nullptr);
                    table->PopStyleColor(1);
                } else {
                    table->TextUnformatted(shaped.c_str(), nullptr);
                }
            };
            auto end_toast = [] { table->End(); };
            const float vw = table->GetIO().DisplaySize.x > 0.0f ? table->GetIO().DisplaySize.x : 1920.0f;
            draw_toasts(*app, begin_toast, text_line, end_toast, vw);
        }
        if (want_draws && table->GetForegroundDrawList) {
            snapshot_draws_into(app->api, app->model.draws);
            app->has_draws.store(!app->model.draws.empty(), std::memory_order_relaxed);
            const ForegroundDrawApi fg{
                [](float x1, float y1, float x2, float y2, uint32_t col, float th) {
                    auto* dl = table->GetForegroundDrawList(nullptr);
                    if (dl && table->ImDrawList_AddLine) table->ImDrawList_AddLine(dl, ImVec2(x1, y1), ImVec2(x2, y2), col, th);
                },
                [](float x1, float y1, float x2, float y2, uint32_t col, bool filled, float th) {
                    auto* dl = table->GetForegroundDrawList(nullptr);
                    if (!dl) return;
                    if (filled && table->ImDrawList_AddRectFilled) table->ImDrawList_AddRectFilled(dl, ImVec2(x1, y1), ImVec2(x2, y2), col, 0.0f, 0);
                    else if (!filled && table->ImDrawList_AddRect) table->ImDrawList_AddRect(dl, ImVec2(x1, y1), ImVec2(x2, y2), col, 0.0f, 0, th);
                },
                [](float cx, float cy, float r, uint32_t col, bool filled, float th) {
                    auto* dl = table->GetForegroundDrawList(nullptr);
                    if (!dl) return;
                    if (filled && table->ImDrawList_AddCircleFilled) table->ImDrawList_AddCircleFilled(dl, ImVec2(cx, cy), r, col, 0);
                    else if (!filled && table->ImDrawList_AddCircle) table->ImDrawList_AddCircle(dl, ImVec2(cx, cy), r, col, 0, th);
                },
                [](float x, float y, uint32_t col, const char* txt) {
                    auto* dl = table->GetForegroundDrawList(nullptr);
                    if (dl && table->ImDrawList_AddText) {
                        const auto shaped = shape_imgui_text(txt);
                        table->ImDrawList_AddText(dl, ImVec2(x, y), col, shaped.c_str(), nullptr);
                    }
                },
                [](float x, float y, uint32_t col, float scale, const char* txt) {
                    auto* dl = table->GetForegroundDrawList(nullptr);
                    if (!dl) return;
                    const auto shaped = shape_imgui_text(txt);
                    if (scale > 0.0f && scale != 1.0f && table->ImDrawList_AddText2 &&
                        table->GetFont && table->GetFontSize) {
                        if (ImFont* font = table->GetFont()) {
                            const float base = table->GetFontSize();
                            if (base > 0.0f) {
                                table->ImDrawList_AddText2(dl, font, base * scale, ImVec2(x, y), col, shaped.c_str(), nullptr, 0.0f, nullptr);
                                return;
                            }
                        }
                    }
                    if (table->ImDrawList_AddText) table->ImDrawList_AddText(dl, ImVec2(x, y), col, shaped.c_str(), nullptr);
                },
                [](float x1, float y1, float x2, float y2, float x3, float y3, uint32_t col, bool filled, float th) {
                    auto* dl = table->GetForegroundDrawList(nullptr);
                    if (!dl) return;
                    if (filled && table->ImDrawList_AddTriangleFilled)
                        table->ImDrawList_AddTriangleFilled(dl, ImVec2(x1, y1), ImVec2(x2, y2), ImVec2(x3, y3), col);
                    else if (!filled && table->ImDrawList_AddTriangle)
                        table->ImDrawList_AddTriangle(dl, ImVec2(x1, y1), ImVec2(x2, y2), ImVec2(x3, y3), col, th);
                },
                nullptr,
                [](float x, float y, uint32_t col, float scale, uint8_t, uint8_t text_style, const char* txt) {
                    auto* dl = table->GetForegroundDrawList(nullptr);
                    if (!dl || !txt || !txt[0]) return;
                    const auto shaped = shape_imgui_text(txt);
                    const char* draw_txt = shaped.c_str();
                    ImFont* font = table->GetFont ? table->GetFont() : nullptr;
                    const float base = table->GetFontSize ? table->GetFontSize() : 14.0f;
                    const float px = (base > 0.0f ? base : 14.0f) * (scale > 0.0f ? scale : 1.0f);
                    auto emit = [&](float px_x, float px_y, uint32_t c) {
                        if (font && px > 0.0f && table->ImDrawList_AddText2) {
                            table->ImDrawList_AddText2(dl, font, px, ImVec2(px_x, px_y), c, draw_txt, nullptr, 0.0f, nullptr);
                        } else if (table->ImDrawList_AddText) {
                            table->ImDrawList_AddText(dl, ImVec2(px_x, px_y), c, draw_txt, nullptr);
                        }
                    };
                    if (text_style == BSX_LUA_TEXT_STYLE_SHADOW ||
                        text_style == BSX_LUA_TEXT_STYLE_OUTLINE ||
                        text_style == BSX_LUA_TEXT_STYLE_HEAVY_OUTLINE) {
                        const uint32_t a_ch = (col >> 24) & 0xFFu;
                        const uint32_t out_col = (a_ch << 24);
                        if (text_style == BSX_LUA_TEXT_STYLE_SHADOW) {
                            const float off = (std::max)(1.0f, (std::min)(3.0f, px * 0.08f));
                            emit(x + off, y + off, (((a_ch * 235u) / 255u) << 24));
                        } else if (text_style == BSX_LUA_TEXT_STYLE_OUTLINE) {
                            const float o = (std::max)(1.0f, (std::min)(2.2f, px * 0.08f));
                            static constexpr float kDirs[8][2] = {
                                {-1, -1}, {0, -1}, {1, -1}, {-1, 0}, {1, 0}, {-1, 1}, {0, 1}, {1, 1}
                            };
                            for (const auto& d : kDirs) emit(x + d[0] * o, y + d[1] * o, out_col);
                            emit(x + o, y + o + 1.0f, out_col);
                        } else {
                            const float o2 = (std::max)(2.0f, (std::min)(3.4f, px * 0.13f));
                            const float o1 = o2 * 0.55f;
                            static constexpr float kOuter[8][2] = {
                                {-1, -1}, {0, -1}, {1, -1}, {-1, 0}, {1, 0}, {-1, 1}, {0, 1}, {1, 1}
                            };
                            static constexpr float kInner[4][2] = {
                                {0, -1}, {-1, 0}, {1, 0}, {0, 1}
                            };
                            for (const auto& d : kOuter) emit(x + d[0] * o2, y + d[1] * o2, out_col);
                            for (const auto& d : kInner) emit(x + d[0] * o1, y + d[1] * o1, out_col);
                            emit(x + o2 * 0.6f, y + o2 + 1.0f, out_col);
                        }
                    }
                    emit(x, y, col);
                },
            };
            draw_script_primitives(*app, fg);
        }
        // ReShade owns this ImGui context. Query the same frame and function
        // table used for replay, after all interactive items have been drawn.
        const bool hovered = menu_interactive && (table->IsWindowHovered(ImGuiHoveredFlags_AnyWindow) ||
                                                   table->IsAnyItemHovered() || table->IsAnyItemActive());
        app->publish_pointer(io.MousePos.x, io.MousePos.y, io.MouseDown, hovered);
        // Replay can close the window or switch to Play. Draw last so script
        // primitives never cover the pointer, even with no active script HUD.
        if (menu_interactive) {
            CURSORINFO ci{sizeof ci};
            const bool os_visible = GetCursorInfo(&ci) && (ci.flags & CURSOR_SHOWING) != 0 && ci.hCursor != nullptr;
            if (draw_reshade_cursor(*table, app->is_interactive(), os_visible) && !cursor_fallback_logged) {
                cursor_fallback_logged = true;
                app->log("ReShade cursor fallback active (ImGui table 19191, copied IO).");
            }
        }
    } catch (...) { app->disable("off: ReShade overlay callback exception"); }
}
void callback(reshade::api::effect_runtime* runtime) {
    if (!guarded([](void* p) { draw(static_cast<reshade::api::effect_runtime*>(p)); }, runtime) && app)
        app->disable("off: ReShade overlay callback native fault");
}
}
bool start_reshade(App& a, HMODULE self) {
    HMODULE modules[1024]{}; DWORD bytes = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), modules, sizeof modules, &bytes)) return false;
    for (size_t i = 0; i < (std::min)(size_t(bytes / sizeof(HMODULE)), std::size(modules)); ++i) {
        if (!a.startup.pending()) return false;
        const auto module = modules[i];
        const auto reg = reinterpret_cast<bool (*)(HMODULE, uint32_t)>(GetProcAddress(module, "ReShadeRegisterAddon"));
        if (!reg) continue;
        const auto unreg = reinterpret_cast<void (*)(HMODULE)>(GetProcAddress(module, "ReShadeUnregisterAddon"));
        const auto get_table = reinterpret_cast<const imgui_function_table_19191* (*)(uint32_t)>(GetProcAddress(module, "ReShadeGetImGuiFunctionTable"));
        const auto event = reinterpret_cast<void (*)(reshade::addon_event, void*)>(GetProcAddress(module, "ReShadeRegisterEvent"));
        if (!unreg || !get_table || !event || !(table = get_table(IMGUI_VERSION_NUM)) || !reg(self, 17)) {
            a.log("ReShade detected; add-on API 17 / ImGui 19191 unavailable. Using CDAL DX12 hooks."); return false;
        }
        if (!a.startup.pending()) return false;
        a.structured_ui = true;
        event(reshade::addon_event::reshade_overlay, reinterpret_cast<void*>(&callback));
        a.log("ReShade add-on callback registered (API 17, ImGui table 19191); no BSX Present hook.");
        return true;
    }
    return false;
}
}
