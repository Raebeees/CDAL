// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "input.hpp"
#include "bidi_arabic.hpp"
#include "font_atlas.hpp"
#include "hotkey_capture.hpp"
#include "item_width.hpp"
#include "presentation.hpp"
#include "reshade_cursor.hpp"
#include <cstring>
#include <cwchar>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <thread>
using namespace bsx::overlay;
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while (false)
namespace {
InputEvent message(UINT msg, WPARAM wp = 0, LPARAM lp = 0, unsigned modifiers = 0) {
    InputEvent e; e.msg = msg; e.wp = wp; e.lp = lp; e.modifiers = modifiers; return e;
}
InputEvent raw(LONG x, LONG y, bool absolute = false) {
    InputEvent e; e.kind = InputEvent::raw_mouse; e.x = x; e.y = y; e.absolute = absolute; return e;
}

// Model both versions of ReShade's 19191 GetIO. Use a real ImGui foreground
// list so a successful read of the flag alone cannot satisfy the fallback test.
struct CursorTable {
    struct IO {
        ImVec2 MousePos{120, 80}, DisplaySize{800, 600};
        bool MouseDrawCursor = false;
    };
    bool copied = true;
    mutable IO live, snapshot;
    IO& GetIO() const {
        if (!copied) return live;
        snapshot = live;
        return snapshot;
    }
    ImGuiStyle& (*GetStyle)() = ImGui::GetStyle;
    ImGuiMouseCursor (*GetMouseCursor)() = ImGui::GetMouseCursor;
    ImDrawList* (*GetForegroundDrawList)(ImGuiViewport*) = ImGui::GetForegroundDrawList;
    void (*ImDrawList_AddConcavePolyFilled)(ImDrawList*, const ImVec2*, int, ImU32) =
        [](ImDrawList* list, const ImVec2* points, int n, ImU32 col) { list->AddConcavePolyFilled(points, n, col); };
    void (*ImDrawList_AddPolyline)(ImDrawList*, const ImVec2*, int, ImU32, ImDrawFlags, float) =
        [](ImDrawList* list, const ImVec2* points, int n, ImU32 col, ImDrawFlags flags, float width) {
            list->AddPolyline(points, n, col, flags, width);
        };
};
void check_reshade_cursor() {
    CursorTable table;
    auto* list = ImGui::GetForegroundDrawList();
    const int initial = list->VtxBuffer.Size;
    CHECK(!draw_reshade_cursor(table, false, false)); // closed or Play
    CHECK(!draw_reshade_cursor(table, true, true));   // Windows pointer
    table.live.MouseDrawCursor = true;               // ReShade's own menu
    CHECK(!draw_reshade_cursor(table, true, false) && table.live.MouseDrawCursor);
    CHECK(!draw_reshade_cursor(table, false, false) && table.live.MouseDrawCursor);
    table.live.MouseDrawCursor = false;
    table.copied = false;
    CHECK(!draw_reshade_cursor(table, true, false) && table.live.MouseDrawCursor);
    table.copied = true;
    table.live.MouseDrawCursor = false;
    table.live.MousePos = ImVec2(-FLT_MAX, -FLT_MAX);
    CHECK(!draw_reshade_cursor(table, true, false));
    table.live.MousePos = ImVec2(120, 80);
    CHECK(list->VtxBuffer.Size == initial);
    CHECK(draw_reshade_cursor(table, true, false));
    CHECK(!table.live.MouseDrawCursor && list->VtxBuffer.Size > initial);
    const int with_arrow = list->VtxBuffer.Size;
    CHECK(!draw_reshade_cursor(table, false, false) && list->VtxBuffer.Size == with_arrow);
    table.GetForegroundDrawList = nullptr;
    CHECK(!draw_reshade_cursor(table, true, false));
}
}
int main() {
    try {
        // Provider detection is diagnostic only, never an enabled-state claim.
        for (const auto* provider : {L"amd_fidelityfx_framegeneration_dx12.dll", L"ffx_fsr3_x64.dll",
                L"nvngx_dlssg.dll", L"sl.dlss_g.dll", L"libxess_fg.dll"}) {
            const auto* detected = frame_generation_provider([&](const wchar_t* name) { return std::wcscmp(provider, name) == 0; });
            CHECK(detected && std::wcscmp(provider, detected) == 0);
        }
        CHECK(!frame_generation_provider([](const wchar_t*) { return false; }));
        CHECK(!frame_generation_provider([](const wchar_t* name) {
            return std::wcscmp(name, L"amd_fidelityfx_loader_dx12.dll") == 0 ||
                   std::wcscmp(name, L"nvngx_dlss.dll") == 0 || std::wcscmp(name, L"libxess.dll") == 0;
        }));
        SubmissionRing ring;
        CHECK(!ring.reset(0) && !ring.reset(17) && ring.reset(3));
        // Three outstanding submissions are allowed. Only the slot about to
        // be reused must complete, regardless of repeated/reordered BB indices.
        CHECK(ring.slot() == 0 && ring.required() == 0); ring.submitted(11);
        CHECK(ring.slot() == 1 && ring.required() == 0); ring.submitted(12);
        CHECK(ring.slot() == 2 && ring.required() == 0); ring.submitted(13);
        CHECK(ring.slot() == 0 && ring.required() == 11); ring.submitted(14);
        CHECK(ring.slot() == 1 && ring.required() == 12);
        CHECK(ring.reset(2) && ring.slot() == 0 && ring.required() == 0);

        auto* context = ImGui::CreateContext(); auto& io = ImGui::GetIO();
        io.IniFilename = io.LogFilename = nullptr;
        unsigned char* pixels = nullptr; int width = 0, height = 0;
        io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height); CHECK(pixels && width && height);
        InputQueue input;
        const auto frame = [&](bool open = true) { input.frame(io, 800, 600, 1.0f / 60, open); ImGui::NewFrame(); };
        frame(false); check_reshade_cursor(); ImGui::Render();
        CHECK(ImGui::GetDrawData()->TotalVtxCount > 0);
        frame(); CHECK(io.MouseDrawCursor && io.DisplaySize.x == 800 && io.DeltaTime > 0); ImGui::EndFrame();
        CHECK(overlay_input_message(WM_CHAR) && overlay_input_message(WM_MOUSEWHEEL));
        CHECK(!overlay_input_message(WM_SIZE) && !overlay_input_message(WM_ACTIVATEAPP));
        // Keyboard/Unicode are delivered on FRAME; modifiers are copied at the
        // message time, so a busy render thread cannot turn Ctrl+A into plain A.
        CHECK(input.push(message(WM_KEYDOWN, 'A', 0, 1)));
        CHECK(input.push(message(WM_CHAR, L'\u00e5')));
        frame(); CHECK(ImGui::IsKeyDown(ImGuiKey_A) && io.KeyCtrl);
        CHECK(io.InputQueueCharacters.Size == 1 && io.InputQueueCharacters[0] == L'\u00e5'); ImGui::EndFrame();
        CHECK(input.push(message(WM_KEYUP, 'A')));
        frame(); CHECK(!ImGui::IsKeyDown(ImGuiKey_A) && !io.KeyCtrl); ImGui::EndFrame();
        input.reset(); frame(); ImGui::EndFrame();
        // When OS cursor is visible, MouseDrawCursor stays off and OS client
        // coordinates win over relative raw mouse packets.
        CHECK(input.push(raw(80, 40)));
        input.frame(io, 800, 600, 1.0f / 60, true, true, true, 123, 234); ImGui::NewFrame();
        CHECK(!io.MouseDrawCursor && io.MousePos.x == 123 && io.MousePos.y == 234); ImGui::EndFrame();
        // Transitioning back to hidden OS cursor draws software cursor seeded at last OS point.
        input.frame(io, 800, 600, 1.0f / 60, true, false, true, 123, 234); ImGui::NewFrame();
        CHECK(io.MouseDrawCursor && io.MousePos.x == 123 && io.MousePos.y == 234); ImGui::EndFrame();
        input.reset(); frame(); ImGui::EndFrame();
        // Raw motion wins over legacy recentering, including on later frames
        // with only WM_MOUSEMOVE. No OS cursor or desktop state is changed.
        CHECK(input.push(message(WM_MOUSEMOVE, 0, MAKELPARAM(400, 300))));
        CHECK(input.push(raw(60, -30)));
        CHECK(input.push(message(WM_LBUTTONDOWN)));
        frame(); CHECK(io.MousePos.x == 460 && io.MousePos.y == 270 && io.MouseDown[0]); ImGui::EndFrame();
        CHECK(input.push(message(WM_MOUSEMOVE, 0, MAKELPARAM(400, 300))));
        CHECK(input.push(message(WM_LBUTTONUP)));
        frame(); CHECK(io.MousePos.x == 460 && !io.MouseDown[0]); ImGui::EndFrame();
        // Raw legacy-enabled buttons/wheel are not duplicated; NOLEGACY still
        // provides working buttons, wheel and bounded absolute positioning.
        auto e = raw(0, 0); e.buttons = RI_MOUSE_LEFT_BUTTON_DOWN | RI_MOUSE_WHEEL; e.wheel = WHEEL_DELTA;
        CHECK(input.push(e)); frame(); CHECK(!io.MouseDown[0] && io.MouseWheel == 0); ImGui::EndFrame();
        e.no_legacy = true; CHECK(input.push(e)); frame(); CHECK(io.MouseDown[0]); ImGui::EndFrame();
        // ImGui trickles the wheel behind the button edge to preserve ordering.
        frame(); CHECK(io.MouseDown[0] && io.MouseWheel == 1); ImGui::EndFrame();
        e = raw(10000, -100, true); e.no_legacy = true; e.buttons = RI_MOUSE_LEFT_BUTTON_UP;
        CHECK(input.push(e)); frame(); CHECK(io.MousePos.x == 799 && io.MousePos.y == 0 && !io.MouseDown[0]); ImGui::EndFrame();
        // Reset/focus/close discard queued text and held mouse/keys. Reopen
        // starts with a fresh cursor, and overflow never leaves a stuck press.
        CHECK(input.push(message(WM_KEYDOWN, 'B'))); input.reset();
        frame(false); CHECK(!io.MouseDrawCursor && !ImGui::IsKeyDown(ImGuiKey_B) && !io.MouseDown[0]); ImGui::EndFrame();
        frame(); CHECK(io.MousePos.x == 400 && io.MousePos.y == 300); ImGui::EndFrame();
        for (unsigned i = 0; i < 512; ++i) CHECK(input.push(message(WM_CHAR, 'x')));
        CHECK(!input.push(message(WM_LBUTTONDOWN)) && input.overflows == 1);
        frame(); CHECK(io.InputQueueCharacters.Size == 0 && !io.MouseDown[0]); ImGui::EndFrame();
        input.frame(io, 0, 0, std::numeric_limits<float>::quiet_NaN(), false);
        CHECK(io.DisplaySize.x == 0 && io.DeltaTime > 0);
        frame(); ImGui::EndFrame(); // process the reopen cursor event first
        // The producer does not touch ImGui: it can run while this thread owns
        // the context. Drain only after the bounded producer has joined.
        std::thread producer([&] { for (unsigned i = 0; i < 32; ++i) input.push(message(WM_CHAR, 'z')); });
        producer.join(); frame(); CHECK(io.InputQueueCharacters.Size == 32); ImGui::EndFrame();
        CHECK(input.forwarded > 0);
        // Exercise a real text widget, not just IO fields: focus, type a console
        // command through WM_CHAR copies and submit through a queued Enter.
        input.reset(); char console[64]{};
        const auto console_frame = [&](bool focus = false) {
            frame(); ImGui::SetNextWindowSize(ImVec2(700, 400)); ImGui::Begin("console test");
            if (focus) ImGui::SetKeyboardFocusHere();
            const bool entered = ImGui::InputText("command", console, sizeof console, ImGuiInputTextFlags_EnterReturnsTrue);
            ImGui::End(); ImGui::EndFrame(); return entered;
        };
        console_frame(true); console_frame();
        for (const char ch : std::string("return 2 + 2")) CHECK(input.push(message(WM_CHAR, ch)));
        console_frame(); CHECK(std::strcmp(console, "return 2 + 2") == 0);
        CHECK(input.push(message(WM_KEYDOWN, VK_RETURN)));
        CHECK(console_frame());
        // Hotkey capture supports OEM keys, middle/side mouse buttons, and modifier-free gamepad keys.
        {
            char buf[64]{};
            bool cancelled = false, cleared = false;
            io.KeyCtrl = false; io.KeyAlt = false; io.KeyShift = false;
            CHECK(poll_imgui_hotkey_capture(io, [](ImGuiKey k) { return k == ImGuiKey_GraveAccent; }, buf, sizeof buf, &cancelled, &cleared));
            CHECK(std::string(buf) == "grave" && !cancelled && !cleared);
            io.KeyCtrl = true;
            CHECK(poll_imgui_hotkey_capture(io, [](ImGuiKey k) { return k == ImGuiKey_MouseX1; }, buf, sizeof buf, &cancelled, &cleared));
            CHECK(std::string(buf) == "ctrl+mouse4");
            CHECK(poll_imgui_hotkey_capture(io, [](ImGuiKey k) { return k == ImGuiKey_GamepadFaceDown; }, buf, sizeof buf, &cancelled, &cleared));
            CHECK(std::string(buf) == "pad_a");
            io.KeyCtrl = false;
        }
        // Right-labeled widget width fitting prevents right-side label clipping.
        {
            CHECK(fit_labeled_width(470.0f, 700.0f, 90.0f, 4.0f) == 470.0f);
            CHECK(fit_labeled_width(699.0f, 700.0f, 56.0f, 4.0f) == 640.0f);
            CHECK(fit_labeled_width(470.0f, 700.0f, 270.0f, 4.0f) == 426.0f);
            CHECK(fit_labeled_width(195.0f, 300.0f, 280.0f, 4.0f) == 96.0f);
            CHECK(fit_labeled_width(30.0f, 120.0f, 100.0f, 4.0f) == 30.0f);
            CHECK(fit_labeled_width(699.0f, 700.0f, 0.0f, 4.0f) == 699.0f);
            CHECK(fit_labeled_width(std::numeric_limits<float>::quiet_NaN(), 700.0f, 56.0f, 4.0f) != 0.0f);

            ImGuiStyle& style = ImGui::GetStyle();
            const ImVec2 saved_pad = style.WindowPadding;
            style.WindowPadding = ImVec2(12.0f, 10.0f);

            auto fit_imgui_label = [](const char* label) {
                if (!label || !label[0]) return;
                const float label_w = ImGui::CalcTextSize(label, nullptr, true, -1.0f).x;
                if (label_w <= 0.0f) return;
                const float avail_x = ImGui::GetContentRegionAvail().x;
                const float planned_w = ImGui::CalcItemWidth();
                const float fitted = fit_labeled_width(planned_w, avail_x, label_w, ImGui::GetStyle().ItemInnerSpacing.x);
                if (fitted < planned_w) ImGui::SetNextItemWidth(fitted);
            };

            frame();
            ImGui::SetNextWindowSize(ImVec2(480.0f, 320.0f));
            ImGui::Begin("label fit test");
            const float content_right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;

            char search_buf[64]{};
            ImGui::SetNextItemWidth(-1.0f);
            fit_imgui_label("Search##lbf_1");
            ImGui::InputText("Search##lbf_1", search_buf, sizeof search_buf);
            CHECK(ImGui::GetItemRectMax().x <= content_right + 0.5f);

            ImGui::SetNextItemWidth(-1.0f);
            fit_imgui_label("Category##lbc_1");
            if (ImGui::BeginCombo("Category##lbc_1", "All Categories", 0)) ImGui::EndCombo();
            CHECK(ImGui::GetItemRectMax().x <= content_right + 0.5f);

            int combo_idx = 0;
            const char* long_combo = "Auto-Hide Nameplates When World Map Open";
            fit_imgui_label(long_combo);
            ImGui::Combo(long_combo, &combo_idx, "Off\0On\0\0", -1);
            CHECK(ImGui::GetItemRectMax().x <= content_right + 0.5f);

            char notes_buf[64]{};
            ImGui::SetNextItemWidth(-1.0f);
            fit_imgui_label("Notes");
            ImGui::InputTextMultiline("Notes", notes_buf, sizeof notes_buf, ImVec2(0.0f, 60.0f));
            CHECK(ImGui::GetItemRectMax().x <= content_right + 0.5f);

            char hidden_buf[64]{};
            ImGui::SetNextItemWidth(-1.0f);
            fit_imgui_label("##hidden");
            ImGui::InputText("##hidden", hidden_buf, sizeof hidden_buf);
            CHECK(ImGui::GetItemRectMax().x >= content_right - 2.0f);

            ImGui::End();
            ImGui::EndFrame();
            style.WindowPadding = saved_pad;
        }
        // Build real ImFontAtlas across all 5 FontProfiles and verify <= 4096x4096 bounds
        // and complete glyph coverage for all 15 compiled Overlay catalogs.
        {
            const auto fonts_dir = resolve_windows_fonts_dir();
            auto any_font_present = [&](std::initializer_list<const wchar_t*> names) {
                std::error_code ec;
                for (const wchar_t* n : names) {
                    if (std::filesystem::is_regular_file(fonts_dir / n, ec)) return true;
                }
                return false;
            };
            const bool has_base = any_font_present({L"segoeui.ttf", L"arial.ttf", L"tahoma.ttf"});
            const bool has_jpn = any_font_present({L"YuGothM.ttc", L"YuGothR.ttc", L"meiryo.ttc", L"msgothic.ttc"});
            const bool has_kor = any_font_present({L"malgun.ttf", L"gulim.ttc"});
            const bool has_zhocn = any_font_present({L"msyh.ttc", L"simhei.ttf"});
            const bool has_zhotw = any_font_present({L"msjh.ttc", L"mingliub.ttc"});

            for (FontProfile profile : {FontProfile::Base, FontProfile::Jpn, FontProfile::Kor, FontProfile::ZhoCn, FontProfile::ZhoTw}) {
                ImFontAtlas atlas;
                std::array<ImFont*, BSX_LUA_FONT_COUNT> fonts{};
                ImVector<ImWchar> cjk_ranges;
                build_overlay_font_atlas(&atlas, profile, nullptr, fonts, cjk_ranges);
                unsigned char* tex_px = nullptr;
                int tex_w = 0, tex_h = 0;
                atlas.GetTexDataAsRGBA32(&tex_px, &tex_w, &tex_h);
                CHECK(tex_px != nullptr && tex_w > 0 && tex_h > 0 && tex_w <= 4096 && tex_h <= 4096);
                CHECK(fonts[BSX_LUA_FONT_DEFAULT] != nullptr);

                const bool check_glyphs = has_base && (
                    profile == FontProfile::Base ||
                    (profile == FontProfile::Jpn && has_jpn) ||
                    (profile == FontProfile::Kor && has_kor) ||
                    (profile == FontProfile::ZhoCn && has_zhocn) ||
                    (profile == FontProfile::ZhoTw && has_zhotw));
                if (has_base) {
                    auto font_installed = [&](FontProfile fp) {
                        switch (fp) {
                        case FontProfile::Jpn: return has_jpn;
                        case FontProfile::Kor: return has_kor;
                        case FontProfile::ZhoCn: return has_zhocn;
                        case FontProfile::ZhoTw: return has_zhotw;
                        case FontProfile::Base:
                        default: return true;
                        }
                    };
                    for (size_t li = 0; li < i18n_data::kLocaleCount; ++li) {
                        if (!font_installed(font_profile_for_locale(li))) continue;
                        const auto shaped_native = shape_imgui_text(locale_native_name(li));
                        CHECK(font_has_all_glyphs(fonts[BSX_LUA_FONT_DEFAULT], shaped_native.c_str()));
                    }
                }
                if (check_glyphs) {
                    for (size_t li = 0; li < i18n_data::kLocaleCount; ++li) {
                        if (font_profile_for_locale(li) != profile) continue;
                        const auto shaped_native = shape_imgui_text(locale_native_name(li));
                        CHECK(font_has_all_glyphs(fonts[BSX_LUA_FONT_DEFAULT], shaped_native.c_str()));
                        for (size_t si = 0; si < i18n_data::kStringCount; ++si) {
                            const char* raw = i18n_data::kStrings[li][si];
                            const auto shaped = shape_imgui_text(raw);
                            CHECK(font_has_all_glyphs(fonts[BSX_LUA_FONT_DEFAULT], shaped.c_str()));
                        }
                    }
                }
                release_font_atlas_cpu_buffers(&atlas, cjk_ranges);
                CHECK(atlas.TexPixelsAlpha8 == nullptr && atlas.TexPixelsRGBA32 == nullptr);
                CHECK(cjk_ranges.empty());
                for (const ImFontConfig& cfg : atlas.Sources) {
                    CHECK(cfg.FontData == nullptr && cfg.GlyphRanges == nullptr && !cfg.FontDataOwnedByAtlas);
                }
                CHECK(atlas.PackIdMouseCursors >= 0 && atlas.PackIdMouseCursors < atlas.CustomRects.Size);

                // Verify rendering a frame with software cursor (io.MouseDrawCursor = true) succeeds
                // after releasing CPU font/texture buffers (regression for PF-111).
                ImGuiContext* prev_ctx = ImGui::GetCurrentContext();
                ImGuiContext* render_ctx = ImGui::CreateContext(&atlas);
                CHECK(render_ctx != nullptr);
                ImGui::SetCurrentContext(render_ctx);
                ImGuiIO& rio = ImGui::GetIO();
                rio.IniFilename = nullptr;
                rio.DisplaySize = ImVec2(1280.0f, 720.0f);
                rio.DeltaTime = 1.0f / 60.0f;
                rio.FontDefault = fonts[BSX_LUA_FONT_DEFAULT];
                rio.MouseDrawCursor = true;
                rio.AddMousePosEvent(320.0f, 240.0f);
                ImGui::NewFrame();
                ImGui::Begin("pf111_cursor_test");
                ImGui::TextUnformatted("cursor ok");
                ImGui::End();
                ImGui::Render();
                ImDrawData* dd = ImGui::GetDrawData();
                CHECK(dd != nullptr && dd->Valid && dd->CmdListsCount > 0 && dd->TotalVtxCount > 0);
                ImGui::DestroyContext(render_ctx);
                ImGui::SetCurrentContext(prev_ctx);
            }
        }
        ImGui::DestroyContext(context);
        std::cout << "PASS overlay interaction: provider detection, submission ring, queued keyboard/Unicode/raw mouse, deduplication, focus/close/overflow, frame data\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
