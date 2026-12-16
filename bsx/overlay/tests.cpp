// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "model.hpp"
#include "overlay.hpp"
#include "bidi_arabic.hpp"
#include "dx12_safety.hpp"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iostream>
#include <memory>
#include <set>
#include <stdexcept>
using namespace bsx::overlay;
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while (false)
namespace {
std::string_view label_text(const char* lbl) noexcept {
    if (!lbl) return {};
    const std::string_view sv(lbl);
    const size_t pos = sv.find("##");
    return pos == std::string_view::npos ? sv : sv.substr(0, pos);
}
std::string_view label_id(const char* lbl) noexcept {
    if (!lbl) return {};
    const std::string_view sv(lbl);
    const size_t pos = sv.find("##");
    return pos == std::string_view::npos ? std::string_view{} : sv.substr(pos);
}
std::string key, received;
int lines = 200, debug = 0, start_open = 0, nits = 200;
bsx_status_service_v1 statuses{sizeof(statuses), 1, []() -> uint32_t { return 2; },
    [](uint32_t i, bsx_status_row_v1* row) -> bsx_result {
        if (i >= 2) return BSX_E_NOT_FOUND;
        *row = {}; strcpy_s(row->name, i ? "Disabled" : "Live");
        row->state = i ? BSX_PLUGIN_DISABLED : BSX_PLUGIN_LOADED;
        strcpy_s(row->reason, i ? "missing dependency" : "");
        strcpy_s(row->status, "100% ready"); return BSX_OK;
    }};
size_t copy(const char* text, char* out, size_t capacity) {
    if (out && capacity) { const auto n = (std::min)(std::strlen(text), capacity - 1); std::memcpy(out, text, n); out[n] = 0; }
    return std::strlen(text) + 1;
}
bool available = true;
unsigned replayed_texts = 0;
bsx_lua_console_service_v1 console{sizeof(console), 1, nullptr,
    [](void*, char* out, size_t cap) { return copy("[example] on (read-only)\n[bad] off: needs ID\n", out, cap); },
    [](void*, const char* text, size_t n) -> int { received.assign(text, n); return 1; },
    [](void*, char* out, size_t cap) { return copy("hi\n", out, cap); }};
}
int main(int argc, char** argv) {
    try {
        CHECK(argc == 2);
        void* factory = reinterpret_cast<void*>(1);
        CHECK(backend_create_factory(__uuidof(IUnknown), &factory) == E_NOTIMPL && !factory);
        HANDLE event = CreateEventW(nullptr, TRUE, FALSE, nullptr); CHECK(event);
        CHECK(backend_wait(event, 0) == WAIT_TIMEOUT);
        bool timed_out = false;
        try { backend_wait(event, INFINITE); } catch (const std::runtime_error&) { timed_out = true; }
        CHECK(timed_out); SetEvent(event); CHECK(backend_wait(event, INFINITE) == WAIT_OBJECT_0);
        CloseHandle(event);
        bool assertion = false;
        try { backend_check(false, "test backend failure"); } catch (const std::runtime_error&) { assertion = true; }
        CHECK(assertion);
        QueueWitnesses queues;
        CHECK(!queues.capture(0, 1) && !queues.capture(1, 0));
        queues.presented(1); CHECK(queues.capture(1, 11)); CHECK(queues.select(1) == 0);
        queues.presented(2); CHECK(queues.select(1) == 0);
        queues.presented(1); CHECK(queues.select(1) == 11 && queues.select(2) == 0);
        CHECK(queues.capture(1, 22) && queues.select(1) == 0);
        queues.presented(2); CHECK(queues.select(1) == 0);
        queues.presented(1); CHECK(queues.select(1) == 22);
        for (uintptr_t i = 2; i <= 16; ++i) CHECK(queues.capture(i, 22));
        CHECK(!queues.capture(17, 22));
        bsx_interface api{}; api.bsx_version = "test"; api.api_version = 3;
        api.get_service = [](const char* name) -> void* {
            if (std::strcmp(name, "BSX.Status/1") == 0) return &statuses;
            if (available && std::strcmp(name, "BSX.Lua.Console/1") == 0) return &console;
            return nullptr;
        };
        api.config_string = [](bsx_plugin*, const char*, const char*, const char*, char* out, size_t cap) { return copy(key.c_str(), out, cap); };
        api.config_int = [](bsx_plugin*, const char*, const char* name, int32_t) {
            if (std::strcmp(name, "Debug") == 0) return debug;
            if (std::strcmp(name, "StartOpen") == 0) return start_open;
            if (std::strcmp(name, "HdrPaperWhiteNits") == 0) return nits;
            return lines;
        };
        CHECK(!configuration(api).debug);
        debug = 1; CHECK(configuration(api).debug);
        debug = 2; CHECK(!configuration(api).debug);
        debug = -1; CHECK(!configuration(api).debug); debug = 0;
        CHECK(!configuration(api).start_open);
        start_open = 1; CHECK(configuration(api).start_open);
        start_open = 2; CHECK(!configuration(api).start_open);
        start_open = -1; CHECK(!configuration(api).start_open); start_open = 0;
        for (const auto* invalid : {"", "insert", "F0", "F13", "F10x", "121", "F99999999999"}) CHECK(toggle_key(invalid) == 0x79);
        CHECK(toggle_key("F1") == 0x70 && toggle_key("F12") == 0x7B && toggle_key("Insert") == 0x2D);
        key = "Insert"; lines = 1000; auto c = configuration(api); CHECK(c.toggle_key == 0x2D && c.log_lines == 1000);
        key = std::string(100, 'x'); lines = -1; c = configuration(api); CHECK(c.toggle_key == 0x79 && c.log_lines == 200);
        lines = 1001; CHECK(configuration(api).log_lines == 200);
        CHECK(configuration(api).hdr_paper_white_nits == 200);
        nits = 80; CHECK(configuration(api).hdr_paper_white_nits == 80);
        nits = 450; CHECK(configuration(api).hdr_paper_white_nits == 450);
        nits = 79; CHECK(configuration(api).hdr_paper_white_nits == 200);
        nits = 1001; CHECK(configuration(api).hdr_paper_white_nits == 200);
        nits = 200;
        const auto m = snapshot(api, c, "0.6.0", "1.0.test");
        CHECK(m.versions.find("API 3") != std::string::npos && m.versions.find("1.0.test") != std::string::npos);
        CHECK(m.plugins.size() == 2 && m.plugins[1].state == "off" && m.plugins[1].reason == "missing dependency");
        CHECK(m.plugins[0].status == "100% ready" && m.scripts.find("read-only") != std::string::npos);
        App ui_app; ui_app.model = m;
        const WidgetsV1 widgets{
            [](const char*) { ++replayed_texts; }, [] {}, [](const char*) { return true; },
            [](char* out, size_t size) { strcpy_s(out, size, "return 7"); return true; },
            [](const char*) { return false; },
            [](const char*, bool*) { return false; },
            [](const char*, float*, float, float) { return false; },
            [](int) {}, [] {}
        };
        record_ui(ui_app); CHECK(replayed_texts == 0 && !ui_app.ui_commands.empty());
        replay_ui(ui_app, widgets); CHECK(replayed_texts > 0 && ui_app.pending.empty());
        record_ui(ui_app); CHECK(ui_app.pending == "return 7" && ui_app.input[0] == 0 && !ui_app.console_enter);
        CHECK(submit(api, "bsx.log('hi')") && received == "bsx.log('hi')");
        available = false; CHECK(!submit(api, "x") && !snapshot(api, c, "", "").console_available);
        available = true; console.api_version = 2; CHECK(!console_service(api)); console.api_version = 1;
        console.struct_size = 4; CHECK(!console_service(api)); console.struct_size = sizeof(console);

        // BSX.Lua.UI/1 snapshot, panel/widget rendering, checkbox/slider/button action forwarding, and service guards.
        struct UiActionSeen { uint64_t panel, widget; uint32_t kind; uint8_t b; float f; };
        static std::vector<UiActionSeen> ui_seen;
        static bool ui_avail = true;
        ui_seen.clear();
        bsx_lua_ui_service_v1 ui_svc{sizeof(bsx_lua_ui_service_v1), 1, nullptr,
            [](void*, bsx_lua_ui_panel_v1* out, size_t cap) -> size_t {
                if (out && cap >= 1) {
                    bsx_lua_ui_panel_v1 p{};
                    p.panel_id = 42;
                    strcpy_s(p.owner, "demo");
                    strcpy_s(p.title, "HUD");
                    p.widget_count = 4;
                    p.widgets[0].widget_id = 1; p.widgets[0].kind = BSX_LUA_UI_TEXT; strcpy_s(p.widgets[0].label, "info");
                    p.widgets[1].widget_id = 2; p.widgets[1].kind = BSX_LUA_UI_BUTTON; strcpy_s(p.widgets[1].label, "Click");
                    p.widgets[2].widget_id = 3; p.widgets[2].kind = BSX_LUA_UI_CHECKBOX; p.widgets[2].bool_value = 0; strcpy_s(p.widgets[2].label, "Flag");
                    p.widgets[3].widget_id = 4; p.widgets[3].kind = BSX_LUA_UI_SLIDER; p.widgets[3].float_value = 0.25f; p.widgets[3].min_value = 0.0f; p.widgets[3].max_value = 1.0f; strcpy_s(p.widgets[3].label, "Rate");
                    out[0] = p;
                }
                return 1;
            },
            [](void*, uint64_t pid, uint64_t wid, uint32_t k, uint8_t b, float f) -> int {
                ui_seen.push_back({pid, wid, k, b, f});
                return 1;
            }};
        auto prev_get = api.get_service;
        static auto* prev_ptr = &statuses; (void)prev_ptr;
        static bsx_lua_ui_service_v1* active_ui = &ui_svc;
        active_ui = &ui_svc;
        api.get_service = [](const char* name) -> void* {
            if (std::strcmp(name, "BSX.Status/1") == 0) return &statuses;
            if (ui_avail && std::strcmp(name, BSX_LUA_UI_SERVICE) == 0) return active_ui;
            return nullptr;
        };
        const auto m_ui = snapshot(api, c, "0.7.8", "1.0.test");
        CHECK(m_ui.script_panels.size() == 1 && m_ui.script_panels[0].widget_count == 4);
        ui_app.model = m_ui;
        ui_app.pending_ui.clear();
        const WidgetsV1 interactive{
            [](const char*) {}, [] {}, [](const char*) { return true; },
            [](char*, size_t) { return false; },
            [](const char* lbl) { return std::strcmp(lbl, "Click") == 0; },
            [](const char* lbl, bool* val) { if (std::strcmp(lbl, "Flag") == 0) { *val = true; return true; } return false; },
            [](const char* lbl, float* val, float, float) { if (std::strcmp(lbl, "Rate") == 0) { *val = 0.75f; return true; } return false; },
            [](int) {}, [] {}
        };
        record_ui(ui_app);
        replay_ui(ui_app, interactive);
        CHECK(ui_app.pending_ui.size() == 3);
        for (const auto& act : ui_app.pending_ui) {
            CHECK(submit_ui_action(api, act.panel_id, act.widget_id, act.kind, act.bool_value, act.float_value));
        }
        CHECK(ui_seen.size() == 3 && ui_seen[0].kind == BSX_LUA_UI_BUTTON &&
              ui_seen[1].kind == BSX_LUA_UI_CHECKBOX && ui_seen[1].b == 1 &&
              ui_seen[2].kind == BSX_LUA_UI_SLIDER && ui_seen[2].f == 0.75f);
        ui_svc.api_version = 2; CHECK(!ui_service(api)); ui_svc.api_version = 1;
        ui_svc.struct_size = 4; CHECK(!ui_service(api)); ui_svc.struct_size = sizeof(ui_svc);
        ui_avail = false; CHECK(!submit_ui_action(api, 42, 2, BSX_LUA_UI_BUTTON, false, 0.0f));
        api.get_service = prev_get;

        // Workbench tests: BSX.Lua.UI/2 widgets, section collapse, script row controls, log filtering/clear.
        {
            const auto rows = parse_script_rows(
                "[<console>] Lua console: on (read-only); errors=0\n"
                "[world_inspector] World Inspector: on (read-only); errors=0\n"
                "[paused_mod] Paused Mod: on [paused] (read-only); errors=0\n"
                "[broken_mod] Broken: off: missing ID; errors=1\n");
            CHECK(rows.size() == 3);
            CHECK(rows[0].folder == "world_inspector" && rows[0].name == "World Inspector" && rows[0].is_on && !rows[0].is_paused);
            CHECK(rows[1].folder == "paused_mod" && rows[1].is_on && rows[1].is_paused);
            CHECK(rows[2].folder == "broken_mod" && !rows[2].is_on && !rows[2].is_paused);
            const auto named = parse_script_rows(
                "[camera] Camera: Studio: on (read-only: approval needed) [paused]; errors=0\n"
                "[title] Title: on: off: missing ID; errors=1; last error: on [paused]\n"
                "[off] off: on; errors=0; last error: on [paused]\n");
            CHECK(named.size() == 3 && named[0].name == "Camera: Studio" && named[0].is_on && named[0].is_paused);
            CHECK(named[1].name == "Title: on" && !named[1].is_on && !named[1].is_paused);
            CHECK(named[2].name == "off" && named[2].is_on && !named[2].is_paused);

            struct V2Action { uint64_t panel, widget; uint32_t kind; int32_t ival; std::string txt; };
            static std::vector<V2Action> v2_seen;
            v2_seen.clear();
            bsx_lua_ui_service_v2 ui2{sizeof(bsx_lua_ui_service_v2), 2, nullptr,
                [](void*, bsx_lua_ui_panel_v2* out, size_t cap) -> size_t {
                    if (out && cap >= 1) {
                        bsx_lua_ui_panel_v2 p{};
                        p.panel_id = 77;
                        strcpy_s(p.owner, "workbench");
                        strcpy_s(p.title, "Tools");
                        p.widget_count = 7;
                        p.widgets[0].widget_id = 10; p.widgets[0].kind = BSX_LUA_UI_PROGRESS; p.widgets[0].float_value = 0.6f; strcpy_s(p.widgets[0].text_value, "60%");
                        p.widgets[1].widget_id = 11; p.widgets[1].kind = BSX_LUA_UI_SAME_LINE;
                        p.widgets[2].widget_id = 12; p.widgets[2].kind = BSX_LUA_UI_COMBO; p.widgets[2].int_value = 1; strcpy_s(p.widgets[2].label, "Mode");
                        std::memcpy(p.widgets[2].items_nul, "Low\0Med\0High\0\0", 14);
                        p.widgets[3].widget_id = 13; p.widgets[3].kind = BSX_LUA_UI_INPUT_TEXT; strcpy_s(p.widgets[3].label, "Note"); strcpy_s(p.widgets[3].text_value, "hi");
                        p.widgets[4].widget_id = 14; p.widgets[4].kind = BSX_LUA_UI_SECTION; p.widgets[4].bool_value = 0; strcpy_s(p.widgets[4].label, "Hidden");
                        p.widgets[5].widget_id = 15; p.widgets[5].kind = BSX_LUA_UI_TEXT; strcpy_s(p.widgets[5].label, "SecretText");
                        p.widgets[6].widget_id = 16; p.widgets[6].kind = BSX_LUA_UI_END_SECTION;
                        out[0] = p;
                    }
                    return 1;
                },
                [](void*, uint64_t pid, uint64_t wid, uint32_t k, uint8_t, float, int32_t ival, const char* txt) -> int {
                    v2_seen.push_back({pid, wid, k, ival, txt ? txt : ""});
                    return 1;
                }};
            static bsx_lua_ui_service_v2* active_ui2 = &ui2;
            api.get_service = [](const char* name) -> void* {
                if (std::strcmp(name, "BSX.Status/1") == 0) return &statuses;
                if (std::strcmp(name, "BSX.Lua.Console/1") == 0) return &console;
                if (std::strcmp(name, BSX_LUA_UI_SERVICE_V2) == 0) return active_ui2;
                return nullptr;
            };
            const auto mv2 = snapshot(api, c, "0.7.8", "1.0.test");
            CHECK(mv2.script_panels.size() == 1 && mv2.script_panels[0].widget_count == 7);
            App wb; wb.model = mv2; wb.model.script_rows = rows;
            wb.model.log = "[INFO] boot ok\n[WARN] check build\n[INFO] [BSX.Lua] [world_inspector] loaded\n";
            CHECK(filter_log_text(wb.model.log, 1, "").find("[WARN] check build") != std::string::npos);
            CHECK(filter_log_text(wb.model.log, 1, "").find("boot ok") == std::string::npos);
            CHECK(filter_log_text(wb.model.log, 2, "").find("[BSX.Lua]") != std::string::npos);
            static bool secret_drawn = false, same_line_seen = false, progress_seen = false;
            secret_drawn = false; same_line_seen = false; progress_seen = false;
            const WidgetsV1 wb_widgets{
                [](const char* txt) { if (std::strcmp(txt, "SecretText") == 0) secret_drawn = true; },
                [] {}, [](const char*) { return true; },
                [](char*, size_t) { return false; },
                [](const char* lbl) { return label_text(lbl) == "Reload All" || label_text(lbl) == "Pause"; },
                [](const char*, bool*) { return false; },
                [](const char*, float*, float, float) { return false; },
                [](int) {}, [] {},
                [] { same_line_seen = true; },
                [](float f, const char* ov) { progress_seen = (f > 0.5f && std::strcmp(ov, "60%") == 0); },
                [](const char* lbl, int* cur, const char* items) {
                    if (std::strcmp(lbl, "Mode") == 0 && std::strcmp(items, "Low") == 0 &&
                        std::strcmp(items + 4, "Med") == 0 && std::strcmp(items + 8, "High") == 0) {
                        *cur = 2;
                        return true;
                    }
                    return false;
                },
                [](const char* lbl, char* buf, size_t sz) {
                    if (std::strcmp(lbl, "Note") == 0 && std::strcmp(buf, "hi") == 0) {
                        strcpy_s(buf, sz, "updated");
                        return true;
                    }
                    return false;
                },
                [](const char*, bool def_open) { return def_open; }
            };
            record_ui(wb);
            replay_ui(wb, wb_widgets);
            CHECK(same_line_seen && progress_seen && !secret_drawn);
            CHECK(wb.pending_commands.size() == 2 && wb.pending_commands[0] == ":reload-all" &&
                  wb.pending_commands[1] == ":pause world_inspector");
            CHECK(wb.pending_ui.size() == 2);
            for (const auto& act : wb.pending_ui) {
                CHECK(submit_ui_action_v2(api, act.panel_id, act.widget_id, act.kind, act.bool_value,
                                          act.float_value, act.int_value, act.text_value.c_str()));
            }
            CHECK(v2_seen.size() == 2 && v2_seen[0].kind == BSX_LUA_UI_COMBO && v2_seen[0].ival == 2 &&
                  v2_seen[1].kind == BSX_LUA_UI_INPUT_TEXT && v2_seen[1].txt == "updated");
            const WidgetsV1 log_btns{
                [](const char*) {}, [] {}, [](const char*) { return true; },
                [](char*, size_t) { return false; },
                [](const char* lbl) { return label_text(lbl) == "Clear"; },
                [](const char*, bool*) { return false; },
                [](const char*, float*, float, float) { return false; },
                [](int) {}, [] {}
            };
            record_ui(wb);
            replay_ui(wb, log_btns);
            CHECK(!wb.log_clear_anchor.empty());
            CHECK(filter_log_text(wb.model.log, 0, wb.log_clear_anchor).find("waiting for new lines") != std::string::npos);
            wb.model.log += "[ERROR] fresh fault\n";
            CHECK(filter_log_text(wb.model.log, 0, wb.log_clear_anchor) == "[ERROR] fresh fault\n");
            api.get_service = prev_get;
        }
        // Native C/C++ plugin UI service (BSX.Overlay.UI/1): CRUD, bounds, rendering, and bsx->defer dispatch.
        {
            static std::vector<void (*)(void*)> deferred_fns;
            static std::vector<void*> deferred_users;
            deferred_fns.clear(); deferred_users.clear();

            App native_app;
            native_app.api = api;
            native_app.api.self = reinterpret_cast<bsx_plugin*>(0x1234);
            native_app.api.defer = [](bsx_plugin*, void (*fn)(void*), void* user) -> bsx_result {
                deferred_fns.push_back(fn);
                deferred_users.push_back(user);
                return BSX_OK;
            };
            native_app.init_native_ui();
            const auto* svc = native_app.native_ui.service();
            CHECK(svc && svc->struct_size >= sizeof(*svc) && svc->api_version == 1);

            uint64_t tmp_pid = 0;
            CHECK(svc->create_panel(svc->context, "test", nullptr, &tmp_pid) == BSX_E_ARGS);
            CHECK(svc->create_panel(svc->context, "test", "", &tmp_pid) == BSX_E_ARGS);
            const std::string too_long(BSX_OVERLAY_UI_MAX_TEXT, 'x');
            CHECK(svc->create_panel(svc->context, "test", too_long.c_str(), &tmp_pid) == BSX_E_ARGS);
            CHECK(svc->remove_panel(svc->context, 9999) == BSX_E_NOT_FOUND);
            CHECK(svc->clear_panel(svc->context, 9999) == BSX_E_NOT_FOUND);

            struct CbEvent {
                uint64_t pid, wid;
                uint32_t kind;
                uint8_t bval;
                float fval;
                int32_t ival;
                std::string text;
            };
            static std::vector<CbEvent> cb_events;
            cb_events.clear();
            auto cb = [](uint64_t pid, uint64_t wid, uint32_t k, uint8_t b, float f, int32_t i,
                         const char* txt, void* u) {
                CHECK(u == reinterpret_cast<void*>(0xBEEF));
                cb_events.push_back({pid, wid, k, b, f, i, txt ? txt : ""});
            };
            void* ctx = svc->context;
            void* u = reinterpret_cast<void*>(0xBEEF);

            uint64_t pid = 0;
            CHECK(svc->create_panel(ctx, "NativeMod", "Native Panel", &pid) == BSX_OK && pid != 0);
            uint64_t w_txt = 0, w_sep = 0, w_same = 0, w_prog = 0, w_btn = 0, w_chk = 0;
            uint64_t w_sld = 0, w_cmb = 0, w_inp = 0, w_sec = 0, w_end = 0;
            CHECK(svc->add_text(ctx, pid, "hello", &w_txt) == BSX_OK);
            CHECK(svc->add_separator(ctx, pid, &w_sep) == BSX_OK);
            CHECK(svc->add_same_line(ctx, pid, &w_same) == BSX_OK);
            CHECK(svc->add_progress(ctx, pid, 0.25f, "25%", &w_prog) == BSX_OK);
            CHECK(svc->add_section(ctx, pid, "Controls", 1, &w_sec) == BSX_OK);
            CHECK(svc->add_button(ctx, pid, "Go", cb, u, &w_btn) == BSX_OK);
            CHECK(svc->add_checkbox(ctx, pid, "Active", 0, cb, u, &w_chk) == BSX_OK);
            CHECK(svc->add_slider(ctx, pid, "Speed", 1.0f, 5.0f, 2.0f, cb, u, &w_sld) == BSX_OK);
            CHECK(svc->add_combo(ctx, pid, "Mode", "A\0B\0C\0\0", 0, cb, u, &w_cmb) == BSX_OK);
            CHECK(svc->add_input_text(ctx, pid, "Tag", "init", cb, u, &w_inp) == BSX_OK);
            CHECK(svc->end_section(ctx, pid, &w_end) == BSX_OK);

            CHECK(svc->set_text(ctx, pid, w_txt, "updated") == BSX_OK);
            CHECK(svc->set_text(ctx, pid, w_prog, "75%") == BSX_OK);
            CHECK(svc->set_value(ctx, pid, w_prog, 0, 0.75f, 0) == BSX_OK);
            CHECK(svc->set_value(ctx, pid, w_chk, 1, 0.0f, 0) == BSX_OK);
            CHECK(svc->set_value(ctx, pid, w_sld, 0, 9.0f, 0) == BSX_OK); // clamped to 5.0
            CHECK(svc->set_value(ctx, pid, w_cmb, 0, 0.0f, 1) == BSX_OK);
            CHECK(svc->add_slider(ctx, pid, "Bad", 5.0f, 1.0f, 2.0f, cb, u, nullptr) == BSX_E_ARGS);
            CHECK(svc->add_combo(ctx, pid, "Bad", "", 0, cb, u, nullptr) == BSX_E_ARGS);
            CHECK(svc->add_combo(ctx, pid, "Bad", "A\0B\0\0", 5, cb, u, nullptr) == BSX_E_ARGS);

            native_app.model = snapshot(api, c, "0.7.8", "1.0.test");
            native_app.model.native_panels = native_app.native_ui.snapshot();
            CHECK(native_app.model.native_panels.size() == 1);
            CHECK(native_app.model.native_panels[0].widgets[3].float_value == 0.75f);
            CHECK(native_app.model.native_panels[0].widgets[7].float_value == 5.0f);

            const WidgetsV1 native_widgets{
                [](const char*) {}, [] {}, [](const char*) { return true; },
                [](char*, size_t) { return false; },
                [](const char* lbl) { return std::strcmp(lbl, "Go") == 0; },
                [](const char* lbl, bool* v) { if (std::strcmp(lbl, "Active") == 0) { *v = false; return true; } return false; },
                [](const char*, float*, float, float) { return false; },
                [](int) {}, [] {},
                [] {}, [](float, const char*) {},
                [](const char* lbl, int* cur, const char*) {
                    if (std::strcmp(lbl, "Mode") == 0) { *cur = 2; return true; }
                    return false;
                },
                [](const char* lbl, char* buf, size_t sz) {
                    if (std::strcmp(lbl, "Tag") == 0) { strcpy_s(buf, sz, "next"); return true; }
                    return false;
                },
                [](const char*, bool def_open) { return def_open; }
            };
            record_ui(native_app);
            replay_ui(native_app, native_widgets);
            // Must defer onto FRAME, never execute inline during replay_ui/Present.
            CHECK(cb_events.empty() && deferred_fns.size() == 1);
            for (size_t i = 0; i < deferred_fns.size(); ++i) deferred_fns[i](deferred_users[i]);
            CHECK(cb_events.size() == 4);
            CHECK(cb_events[0].wid == w_btn && cb_events[0].kind == BSX_OVERLAY_UI_BUTTON);
            CHECK(cb_events[1].wid == w_chk && cb_events[1].bval == 0);
            CHECK(cb_events[2].wid == w_cmb && cb_events[2].ival == 2 && cb_events[2].text == "C");
            CHECK(cb_events[3].wid == w_inp && cb_events[3].text == "next");

            // Enforce 32-widget cap and 16-panel cap cleanly.
            uint64_t fill_pid = 0;
            CHECK(svc->create_panel(ctx, "NativeMod", "Cap Panel", &fill_pid) == BSX_OK);
            for (uint32_t i = 0; i < BSX_OVERLAY_UI_MAX_WIDGETS; ++i)
                CHECK(svc->add_text(ctx, fill_pid, "w", nullptr) == BSX_OK);
            CHECK(svc->add_text(ctx, fill_pid, "overflow", nullptr) == BSX_E_UNAVAILABLE);
            CHECK(svc->clear_panel(ctx, fill_pid) == BSX_OK);
            CHECK(svc->add_text(ctx, fill_pid, "after clear", nullptr) == BSX_OK);

            std::vector<uint64_t> extra_pids;
            for (uint32_t i = 2; i < BSX_OVERLAY_UI_MAX_PANELS; ++i) {
                uint64_t ep = 0;
                CHECK(svc->create_panel(ctx, "NativeMod", "Extra", &ep) == BSX_OK);
                extra_pids.push_back(ep);
            }
            CHECK(svc->create_panel(ctx, "NativeMod", "Overflow", &tmp_pid) == BSX_E_UNAVAILABLE);
            CHECK(svc->remove_panel(ctx, pid) == BSX_OK);
            CHECK(svc->create_panel(ctx, "NativeMod", "Reclaimed", &tmp_pid) == BSX_OK);
        }
        // Console history (32 cap, dedup, Up/Down + draft restoration) and Clear anchor.
        {
            App h_app;
            h_app.model = snapshot(api, c, "0.7.8", "1.0.test");
            for (int i = 1; i <= 35; ++i) push_console_history(h_app, "cmd_" + std::to_string(i));
            push_console_history(h_app, "cmd_35"); // consecutive duplicate ignored
            CHECK(h_app.console_history.size() == 32 && h_app.console_history.front() == "cmd_4" &&
                  h_app.console_history.back() == "cmd_35");
            strcpy_s(h_app.input, "draft()");
            CHECK(step_console_history(h_app, -1, h_app.input, sizeof(h_app.input)) &&
                  std::string(h_app.input) == "cmd_35");
            CHECK(step_console_history(h_app, -1, h_app.input, sizeof(h_app.input)) &&
                  std::string(h_app.input) == "cmd_34");
            CHECK(step_console_history(h_app, 1, h_app.input, sizeof(h_app.input)) &&
                  std::string(h_app.input) == "cmd_35");
            CHECK(step_console_history(h_app, 1, h_app.input, sizeof(h_app.input)) &&
                  std::string(h_app.input) == "draft()");
            CHECK(!step_console_history(h_app, 1, h_app.input, sizeof(h_app.input)));

            h_app.model.output = "42\n";
            const WidgetsV1 clear_widgets{
                [](const char*) {}, [] {}, [](const char*) { return true; },
                [](char*, size_t) { return false; },
                [](const char* lbl) { return label_text(lbl) == "Clear"; },
                [](const char*, bool*) { return false; },
                [](const char*, float*, float, float) { return false; },
                [](int) {}, [] {},
                [] {}, [](float, const char*) {},
                [](const char*, int*, const char*) { return false; },
                [](const char*, char*, size_t) { return false; },
                [](const char*, bool def_open) { return def_open; }
            };
            record_ui(h_app);
            replay_ui(h_app, clear_widgets);
            CHECK(filter_console_text(h_app.model.output, h_app.console_clear_anchor).find("waiting for new output") != std::string::npos);
            h_app.model.output += "42\n"; // repeating identical line still appears!
            CHECK(filter_console_text(h_app.model.output, h_app.console_clear_anchor) == "42\n");
        }
        // Tab bar switching (@tab:0..4) and DefaultTab configuration parsing.
        {
            CHECK(parse_tab("Mods") == 1 && parse_tab("Status") == 2 && parse_tab("Console") == 3 &&
                  parse_tab("Log") == 4 && parse_tab("All") == 0 && parse_tab("bogus") == 1);
            auto tab_api = api;
            tab_api.config_string = [](bsx_plugin*, const char*, const char* name, const char*, char* out, size_t cap) {
                if (std::strcmp(name, "DefaultTab") == 0) return copy("Console", out, cap);
                return copy("F10", out, cap);
            };
            CHECK(configuration(tab_api).default_tab == 3);

            App tab_app;
            tab_app.model = snapshot(api, c, "0.7.8", "1.0.test");
            auto sp_ptr = std::make_unique<bsx_lua_ui_panel_v5>();
            auto& sp = *sp_ptr;
            sp.panel_id = 5; strcpy_s(sp.owner, "demo"); strcpy_s(sp.title, "DemoPanel");
            tab_app.model.script_panels.push_back(sp);
            tab_app.active_tab = 1; // Mods tab
            static std::vector<std::string> seen_headers;
            seen_headers.clear();
            const WidgetsV1 tab_widgets{
                [](const char*) {}, [] {},
                [](const char* lbl) { seen_headers.emplace_back(lbl); return true; },
                [](char*, size_t) { return false; },
                [](const char* lbl) { return label_text(lbl) == "Console"; },
                [](const char*, bool*) { return false; },
                [](const char*, float*, float, float) { return false; },
                [](int) {}, [] {}
            };
            record_ui(tab_app);
            replay_ui(tab_app, tab_widgets);
            CHECK(seen_headers.size() == 1 && seen_headers[0] == "DemoPanel [demo]##hdr_panel");
            CHECK(tab_app.active_tab == 3); // clicking "Console" button switched active_tab -> 3
            seen_headers.clear();
            record_ui(tab_app);
            replay_ui(tab_app, tab_widgets);
            CHECK(seen_headers.size() == 1 && seen_headers[0] == "Lua console##hdr_console");
        }
        // Wave A: corner toasts, BSX_LUA_UI_HOTKEY capture (chord/cancel/clear), and overlay ToggleKey rebind/persistence.
        {
            static int toast_svc_mode = 0; // 0=ok, 1=bad_ver, 2=bad_size, 3=off
            toast_svc_mode = 0;
            bsx_lua_toast_service_v1 tsvc{sizeof(tsvc), BSX_LUA_TOAST_VERSION, nullptr,
                [](void*, bsx_lua_toast_v1* out, size_t cap) -> size_t {
                    if (out && cap >= 2) {
                        out[0] = bsx_lua_toast_v1{};
                        out[0].toast_id = 1; out[0].level = BSX_LUA_TOAST_OK; out[0].remaining_ms = 2500; out[0].duration_ms = 3000;
                        strcpy_s(out[0].owner, "tweaks"); strcpy_s(out[0].text, "Free Fly ON");
                        out[1] = bsx_lua_toast_v1{};
                        out[1].toast_id = 2; out[1].level = BSX_LUA_TOAST_WARN; out[1].remaining_ms = 175; out[1].duration_ms = 2000;
                        strcpy_s(out[1].owner, "tweaks"); strcpy_s(out[1].text, "Fading Toast");
                    }
                    return 2;
                }};
            static bsx_lua_toast_service_v1* tsvc_ptr = &tsvc;
            auto wave_api = api;
            wave_api.get_service = [](const char* name) -> void* {
                if (std::strcmp(name, "BSX.Status/1") == 0) return &statuses;
                if (toast_svc_mode != 3 && std::strcmp(name, BSX_LUA_TOAST_SERVICE) == 0) return tsvc_ptr;
                return nullptr;
            };
            const auto fetched = snapshot_toasts(wave_api);
            CHECK(fetched.size() == 2 && std::string(fetched[0].text) == "Free Fly ON");
            tsvc.api_version = 2; toast_svc_mode = 1; CHECK(snapshot_toasts(wave_api).empty()); tsvc.api_version = BSX_LUA_TOAST_VERSION;
            tsvc.struct_size = 4; toast_svc_mode = 2; CHECK(snapshot_toasts(wave_api).empty()); tsvc.struct_size = sizeof(tsvc);
            toast_svc_mode = 0;

            App toast_app;
            toast_app.model.toasts = fetched;
            struct DrawnToast { std::string id; float alpha; float y; uint32_t level; std::string text; };
            static std::vector<DrawnToast> drawn_toasts;
            drawn_toasts.clear();
            draw_toasts(toast_app,
                [](const char* id, float alpha, float right_x, float y, float* out_h) -> bool {
                    CHECK(right_x > 1000.0f);
                    *out_h = 30.0f;
                    drawn_toasts.push_back({id, alpha, y, 0, ""});
                    return true;
                },
                [](uint32_t level, const char* text) {
                    drawn_toasts.back().level = level;
                    drawn_toasts.back().text = text ? text : "";
                },
                [] {}, 1280.0f);
            CHECK(drawn_toasts.size() == 2);
            CHECK(drawn_toasts[0].alpha > 0.85f && drawn_toasts[0].alpha < 0.95f && drawn_toasts[0].level == BSX_LUA_TOAST_OK);
            CHECK(drawn_toasts[1].alpha > 0.25f && drawn_toasts[1].alpha < 0.40f && drawn_toasts[1].y > drawn_toasts[0].y);

            // BSX_LUA_UI_HOTKEY capture: chord, Esc cancel, Backspace clear.
            App hk_app;
            auto hp_ptr = std::make_unique<bsx_lua_ui_panel_v5>();
            auto& hp = *hp_ptr;
            hp.panel_id = 88; hp.widget_count = 1;
            strcpy_s(hp.owner, "demo"); strcpy_s(hp.title, "Keys");
            hp.widgets[0].widget_id = 5; hp.widgets[0].kind = BSX_LUA_UI_HOTKEY;
            strcpy_s(hp.widgets[0].label, "Fly Key"); strcpy_s(hp.widgets[0].text_value, "f7");
            hk_app.model.script_panels.push_back(hp);
            hk_app.active_tab = 1;
            static int cap_mode = 0; // 0=chord, 1=cancel, 2=clear
            static bool click_fly_btn = false;
            WidgetsV1 hk_widgets{
                [](const char*) {}, [] {}, [](const char*) { return true; },
                [](char*, size_t) { return false; },
                [](const char* lbl) { return click_fly_btn && std::string(lbl).find("Fly Key") != std::string::npos; },
                [](const char*, bool*) { return false; },
                [](const char*, float*, float, float) { return false; },
                [](int) {}, [] {}
            };
            hk_widgets.poll_hotkey_capture = [](char* out, size_t cap, bool* cancelled, bool* cleared) -> bool {
                if (cancelled) *cancelled = false;
                if (cleared) *cleared = false;
                if (cap_mode == 0) { strcpy_s(out, cap, "ctrl+shift+h"); return true; }
                if (cap_mode == 1) { if (cancelled) *cancelled = true; return true; }
                if (cap_mode == 2) { if (cleared) *cleared = true; return true; }
                return false;
            };
            // Frame 1 clicks "Fly Key" button to enter capture mode; Frame 2 polls chord.
            click_fly_btn = true; record_ui(hk_app); replay_ui(hk_app, hk_widgets);
            CHECK(hk_app.pending_ui.empty() && hk_app.capturing_hotkey &&
                  hk_app.capture_panel_id == 88 && hk_app.capture_widget_id == 5);
            click_fly_btn = false; cap_mode = 0;
            record_ui(hk_app); replay_ui(hk_app, hk_widgets);
            CHECK(hk_app.pending_ui.size() == 1 && hk_app.pending_ui[0].kind == BSX_LUA_UI_HOTKEY &&
                  hk_app.pending_ui[0].text_value == "ctrl+shift+h" && !hk_app.capturing_hotkey &&
                  hk_app.capture_widget_id == 0);
            hk_app.pending_ui.clear();
            // Cancel with Esc.
            click_fly_btn = true; record_ui(hk_app); replay_ui(hk_app, hk_widgets);
            click_fly_btn = false; cap_mode = 1;
            record_ui(hk_app); replay_ui(hk_app, hk_widgets);
            CHECK(hk_app.pending_ui.empty() && !hk_app.capturing_hotkey && hk_app.capture_widget_id == 0);
            // Clear with Backspace.
            click_fly_btn = true; record_ui(hk_app); replay_ui(hk_app, hk_widgets);
            click_fly_btn = false; cap_mode = 2;
            record_ui(hk_app); replay_ui(hk_app, hk_widgets);
            CHECK(hk_app.pending_ui.size() == 1 && hk_app.pending_ui[0].text_value.empty());

            // Overlay toggle key canonical naming, capture rebind, and lossless INI persistence.
            CHECK(toggle_key_name(0x79) == "F10" && toggle_key_name(0x2D) == "Insert" && toggle_key_name(0x41) == "F10");
            App tog_app;
            tog_app.active_tab = 2; // Status tab
            tog_app.config.toggle_key = 0x79;
            static bool click_toggle_btn = false;
            WidgetsV1 tog_widgets{
                [](const char*) {}, [] {}, [](const char*) { return true; },
                [](char*, size_t) { return false; },
                [](const char* lbl) { return click_toggle_btn && std::string(lbl).find("Overlay Toggle Key") != std::string::npos; },
                [](const char*, bool*) { return false; },
                [](const char*, float*, float, float) { return false; },
                [](int) {}, [] {}
            };
            tog_widgets.poll_hotkey_capture = [](char* out, size_t cap, bool* cancelled, bool* cleared) -> bool {
                if (cancelled) *cancelled = false;
                if (cleared) *cleared = false;
                strcpy_s(out, cap, "insert");
                return true;
            };
            click_toggle_btn = true; record_ui(tog_app); replay_ui(tog_app, tog_widgets);
            CHECK(tog_app.capturing_hotkey && tog_app.capture_is_overlay_toggle);
            click_toggle_btn = false; record_ui(tog_app); replay_ui(tog_app, tog_widgets);
            CHECK(tog_app.pending_toggle_key_name == "Insert" &&
                  !tog_app.capturing_hotkey && !tog_app.capture_is_overlay_toggle);

            const auto ini_path = std::filesystem::temp_directory_path() / "bsx-overlay-toggle-test.ini";
            std::filesystem::remove(ini_path);
            {
                std::ofstream out(ini_path, std::ios::binary);
                out << "# keep overlay header\n[Overlay]\nEnabled=1\nToggleKey=F10\nStartOpen=0\n[Other]\nFoo=Bar\n";
            }
            CHECK(save_overlay_toggle_key(ini_path.string(), "F7"));
            CHECK(save_overlay_ini_key(ini_path.string(), "KeepVisible", "1"));
            CHECK(save_overlay_ini_key(ini_path.string(), "PinnedAlpha", "65"));
            {
                std::ifstream in(ini_path, std::ios::binary);
                const std::string txt((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                CHECK(txt.find("# keep overlay header") != std::string::npos);
                CHECK(txt.find("ToggleKey=F7") != std::string::npos);
                CHECK(txt.find("ToggleKey=F10") == std::string::npos);
                CHECK(txt.find("KeepVisible=1") != std::string::npos);
                CHECK(txt.find("PinnedAlpha=65") != std::string::npos);
                CHECK(txt.find("[Other]\nFoo=Bar") != std::string::npos);
            }
            {
                bsx_interface pin_api{};
                pin_api.config_int = [](bsx_plugin*, const char*, const char* key, int32_t fallback) -> int32_t {
                    if (std::strcmp(key, "KeepVisible") == 0) return 1;
                    if (std::strcmp(key, "PinnedAlpha") == 0) return 65;
                    return fallback;
                };
                const auto parsed = configuration(pin_api);
                CHECK(parsed.keep_visible && parsed.pinned_alpha == 65);
                pin_api.config_int = [](bsx_plugin*, const char*, const char* key, int32_t fallback) -> int32_t {
                    if (std::strcmp(key, "PinnedAlpha") == 0) return 999;
                    return fallback;
                };
                CHECK(configuration(pin_api).pinned_alpha == 78);

                App pin_app;
                pin_app.open = true;
                pin_app.keep_visible = false;
                pin_app.play_through = false;
                CHECK(pin_app.is_interactive());
                bool click_pin = false;
                WidgetsV1 pin_w = tog_widgets;
                pin_w.button = [](const char* label) -> bool {
                    return false;
                };
                (void)click_pin;
                pin_app.play_through = true;
                CHECK(!pin_app.is_interactive() && pin_app.open.load());
                pin_app.play_through = false;
                CHECK(pin_app.is_interactive());
            }
            std::filesystem::remove(ini_path);
        }
        // Pinned HUD panel detection, interactive vs locked flags, and settings.ini editor service flow.
        {
            static std::string saved_s_folder, saved_s_sec, saved_s_key, saved_s_val;
            bsx_lua_settings_service_v1 set_svc{sizeof(set_svc), BSX_LUA_SETTINGS_VERSION, nullptr,
                [](void*, const char* folder, bsx_lua_setting_entry_v1* out, uint32_t cap) -> uint32_t {
                    if (!folder || std::strcmp(folder, "demo") != 0) return 0;
                    if (out && cap >= 1) {
                        strcpy_s(out[0].section, "Tweaks");
                        strcpy_s(out[0].key, "GodMode");
                        strcpy_s(out[0].value, "false");
                    }
                    return 1;
                },
                [](void*, const char* folder, const char* sec, const char* skey, const char* val) -> int32_t {
                    saved_s_folder = folder; saved_s_sec = sec; saved_s_key = skey; saved_s_val = val;
                    return BSX_OK;
                }};
            auto hud_api = api;
            static bsx_lua_settings_service_v1* set_ptr = &set_svc;
            hud_api.get_service = [](const char* name) -> void* {
                if (std::strcmp(name, "BSX.Status/1") == 0) return &statuses;
                if (std::strcmp(name, "BSX.Lua.Console/1") == 0) return &console;
                if (std::strcmp(name, BSX_LUA_SETTINGS_SERVICE) == 0) return set_ptr;
                return nullptr;
            };
            App hud_app;
            hud_app.api = hud_api;
            hud_app.model = snapshot(hud_api, c, "0.7.8", "1.0.test");
            CHECK(hud_app.model.settings_available);
            CHECK(!model_has_hud(hud_app.model));

            auto hp_ptr = std::make_unique<bsx_lua_ui_panel_v5>();
            auto& hp = *hp_ptr;
            hp.panel_id = 77;
            strcpy_s(hp.owner, "demo");
            strcpy_s(hp.title, "Combat HUD");
            hp.widget_count = 2;
            hp.widgets[0].kind = BSX_LUA_UI_HUD_CONFIG;
            hp.widgets[0].bool_value = 1;
            hp.widgets[0].float_value = 0.40f;
            hp.widgets[0].min_value = 32.0f;
            hp.widgets[0].max_value = 48.0f;
            hp.widgets[1].widget_id = 99;
            hp.widgets[1].kind = BSX_LUA_UI_TEXT;
            strcpy_s(hp.widgets[1].label, "HP: 1234");
            hud_app.model.script_panels.push_back(hp);

            float ha = 0.0f, hx = 0.0f, hy = 0.0f;
            CHECK(panel_is_hud(hp, ha, hx, hy) && ha > 0.39f && hx == 32.0f && hy == 48.0f);
            CHECK(model_has_hud(hud_app.model));

            static bool saw_hud_window = false;
            static bool saw_hud_interactive = true;
            static std::string saw_hud_text;
            saw_hud_window = false;
            saw_hud_interactive = true;
            saw_hud_text.clear();
            hud_app.open = false; // main menu closed: HUD still draws non-interactively!
            const WidgetsV1 hud_widgets{
                [](const char* txt) { saw_hud_text = txt; }, [] {}, [](const char*) { return true; },
                [](char*, size_t) { return false; }, [](const char*) { return false; },
                [](const char*, bool*) { return false; }, [](const char*, float*, float, float) { return false; },
                [](int) {}, [] {}
            };
            draw_hud_panels(hud_app, hud_widgets,
                [](const char*, float, float x, float y, float, float, bool interactive, float* out_x, float* out_y) -> bool {
                    saw_hud_window = true;
                    saw_hud_interactive = interactive;
                    if (out_x && out_y) { *out_x = x; *out_y = y; }
                    return true;
                },
                [] {});
            CHECK(saw_hud_window && !saw_hud_interactive && saw_hud_text == "HP: 1234");
            CHECK(hud_pos_key("demo", "Combat HUD") == "demo.Combat_HUD");

            // Simulate dragging interactively: new position is recorded & marked dirty.
            hud_app.open = true;
            draw_hud_panels(hud_app, hud_widgets,
                [](const char*, float, float, float, float, float, bool interactive, float* out_x, float* out_y) -> bool {
                    saw_hud_interactive = interactive;
                    if (out_x && out_y) { *out_x = 180.5f; *out_y = 240.0f; }
                    return true;
                },
                [] {});
            CHECK(saw_hud_interactive && hud_app.hud_positions_dirty);

            const auto hud_root = std::filesystem::u8path(argv[1]);
            std::filesystem::create_directories(hud_root);
            const auto hud_ini = (hud_root / "hud_pos.ini").u8string();
            CHECK(save_hud_positions(hud_ini, hud_app.hud_positions));
            App restored;
            restored.model = hud_app.model;
            restored.hud_positions = load_hud_positions(hud_ini);
            static float restored_x = -1.0f, restored_y = -1.0f;
            draw_hud_panels(restored, hud_widgets,
                [](const char*, float, float x, float y, float, float, bool, float*, float*) -> bool {
                    restored_x = x; restored_y = y;
                    return true;
                },
                [] {});
            CHECK(restored_x > 180.0f && restored_x < 181.0f && restored_y == 240.0f);

            // Solo HUD panel: hide_when_closed, initial w/h, paused owner suppression, and @solo_hide_menu.
            {
                App solo_app;
                bsx_lua_ui_panel_v5 sp{};
                sp.panel_id = 88;
                strcpy_s(sp.owner, "crimson_body");
                strcpy_s(sp.title, "CrimsonBody");
                sp.widget_count = 2;
                sp.widgets[0].kind = BSX_LUA_UI_HUD_CONFIG;
                sp.widgets[0].bool_value = 1;
                sp.widgets[0].float_value = 0.94f;
                sp.widgets[0].min_value = -1.0f;
                sp.widgets[0].max_value = -1.0f;
                sp.widgets[0].int_value = BSX_LUA_UI_HUD_FLAG_SOLO | BSX_LUA_UI_HUD_FLAG_HIDE_WHEN_CLOSED;
                sp.widgets[0].color[0] = 560.0f;
                sp.widgets[0].color[1] = 840.0f;
                sp.widgets[1].widget_id = 101;
                sp.widgets[1].kind = BSX_LUA_UI_TEXT;
                strcpy_s(sp.widgets[1].label, "Sculpt");
                solo_app.model.script_panels.push_back(sp);
                solo_app.model.script_rows.push_back({"crimson_body", "CrimsonBody", "on", true, false});

                HudPanelConfig hcfg{};
                CHECK(panel_hud_config(sp, hcfg));
                CHECK(hcfg.solo && hcfg.hide_when_closed && hcfg.w == 560.0f && hcfg.h == 840.0f);
                CHECK(model_has_hud(solo_app.model));
                CHECK(!model_has_pinned_hud(solo_app.model));
                CHECK(model_has_solo_hud(solo_app.model));

                // Paused solo script must not hide the main BSX window.
                solo_app.model.script_rows[0].is_paused = true;
                CHECK(!model_has_solo_hud(solo_app.model));
                solo_app.model.script_rows[0].is_paused = false;
                CHECK(model_has_solo_hud(solo_app.model));

                // Closed overlay hides hide_when_closed solo HUD.
                static int drawn_count = 0;
                static float drawn_w = 0.0f, drawn_h = 0.0f;
                drawn_count = 0; drawn_w = 0.0f; drawn_h = 0.0f;
                solo_app.open = false;
                draw_hud_panels(solo_app, hud_widgets,
                    [](const char*, float, float, float, float w, float h, bool, float*, float*) -> bool {
                        ++drawn_count; drawn_w = w; drawn_h = h; return true;
                    }, [] {});
                CHECK(drawn_count == 0);

                // Open overlay draws it with w=560, h=840 (both interactive and play-through).
                solo_app.open = true;
                draw_hud_panels(solo_app, hud_widgets,
                    [](const char*, float, float, float, float w, float h, bool, float*, float*) -> bool {
                        ++drawn_count; drawn_w = w; drawn_h = h; return true;
                    }, [] {});
                CHECK(drawn_count == 1 && drawn_w == 560.0f && drawn_h == 840.0f);

                solo_app.play_through = true;
                draw_hud_panels(solo_app, hud_widgets,
                    [](const char*, float, float, float, float w, float h, bool, float*, float*) -> bool {
                        ++drawn_count; drawn_w = w; drawn_h = h; return true;
                    }, [] {});
                CHECK(drawn_count == 2 && drawn_w == 560.0f && drawn_h == 840.0f);

                // @solo_hide_menu button in main top bar returns from expanded menu to solo mode.
                solo_app.play_through = false;
                solo_app.has_solo_hud = true;
                solo_app.solo_show_main = true;
                record_ui(solo_app);
                bool saw_hide_cmd = false;
                for (const auto& cmd : solo_app.ui_commands) {
                    if (cmd.kind == UiCommand::button && cmd.command == "@solo_hide_menu") saw_hide_cmd = true;
                }
                CHECK(saw_hide_cmd);
                const WidgetsV1 click_hide{
                    [](const char*) {}, [] {}, [](const char*) { return true; },
                    [](char*, size_t) { return false; },
                    [](const char* lbl) { return lbl && std::string_view(lbl).find("##top_solo_hide") != std::string_view::npos; },
                    [](const char*, bool*) { return false; }, [](const char*, float*, float, float) { return false; },
                    [](int) {}, [] {}
                };
                replay_ui(solo_app, click_hide);
                CHECK(!solo_app.solo_show_main.load());
            }

            // Settings service round-trip helper test.
            const auto rows = list_script_settings(hud_api, "demo");
            CHECK(rows.size() == 1 && rows[0].key == "GodMode" && rows[0].value == "false");
            CHECK(save_script_setting(hud_api, "demo", "Tweaks", "GodMode", "true"));
            CHECK(saved_s_folder == "demo" && saved_s_sec == "Tweaks" && saved_s_key == "GodMode" && saved_s_val == "true");
        }
        // Wave 3: BSX.Lua.Draw/1 foreground rendering, BSX.Lua.Approval/1 1-click approve, and Mods search filter.
        {
            static std::string approved_folder;
            static float vp_w = 0.0f, vp_h = 0.0f;
            approved_folder.clear();
            vp_w = 0.0f; vp_h = 0.0f;
            bsx_lua_draw_service_v1 dsvc{sizeof(dsvc), BSX_LUA_DRAW_VERSION, nullptr,
                [](void*, bsx_lua_draw_primitive_v1* out, size_t cap) -> size_t {
                    if (out && cap >= 4) {
                        out[0] = bsx_lua_draw_primitive_v1{BSX_LUA_DRAW_LINE, 0xFF00FF00u, 0, {}, 1, 2, 30, 40, 0, 2.0f, "hud_overlay", ""};
                        out[1] = bsx_lua_draw_primitive_v1{BSX_LUA_DRAW_RECT, 0xCC112233u, 1, {}, 10, 12, 90, 50, 0, 1.0f, "hud_overlay", ""};
                        out[2] = bsx_lua_draw_primitive_v1{BSX_LUA_DRAW_CIRCLE, 0xFFFFFFFFu, 0, {}, 500, 300, 0, 0, 14.0f, 1.5f, "hud_overlay", ""};
                        out[3] = bsx_lua_draw_primitive_v1{BSX_LUA_DRAW_TEXT, 0xFFFFFFFFu, 0, {}, 25, 35, 0, 0, 0, 1.0f, "hud_overlay", "HUD"};
                    }
                    return 4;
                },
                [](void*, float w, float h) { vp_w = w; vp_h = h; }};
            bsx_lua_approval_service_v1 asvc{sizeof(asvc), BSX_LUA_APPROVAL_VERSION, nullptr,
                [](void*, bsx_lua_pending_approval_v1* out, size_t cap) -> size_t {
                    if (out && cap >= 1) {
                        std::memset(&out[0], 0, sizeof(out[0]));
                        strcpy_s(out[0].folder, "new_chg");
                        strcpy_s(out[0].name, "New Changes");
                        strcpy_s(out[0].sha256, "abcdef01");
                        out[0].changes = 1;
                    }
                    return 1;
                },
                [](void*, const char* folder, char* err, size_t cap) -> int32_t {
                    if (!folder) return BSX_E_ARGS;
                    approved_folder = folder;
                    if (err && cap) err[0] = 0;
                    return BSX_OK;
                }};
            auto w3_api = api;
            static bsx_lua_draw_service_v1* p_dsvc = &dsvc;
            static bsx_lua_approval_service_v1* p_asvc = &asvc;
            w3_api.get_service = [](const char* name) -> void* {
                if (std::strcmp(name, "BSX.Status/1") == 0) return &statuses;
                if (std::strcmp(name, BSX_LUA_DRAW_SERVICE) == 0) return p_dsvc;
                if (std::strcmp(name, BSX_LUA_APPROVAL_SERVICE) == 0) return p_asvc;
                return nullptr;
            };
            set_draw_viewport(w3_api, 1280.0f, 720.0f);
            CHECK(vp_w == 1280.0f && vp_h == 720.0f);

            App w3_app;
            w3_app.api = w3_api;
            w3_app.model = snapshot(w3_api, c, "0.7.8", "1.0.test");
            CHECK(w3_app.model.draws.size() == 4);
            CHECK(w3_app.model.pending_approvals.size() == 1 && std::string(w3_app.model.pending_approvals[0].folder) == "new_chg");

            static int lines_drawn = 0, rects_drawn = 0, circles_drawn = 0, texts_drawn = 0;
            lines_drawn = rects_drawn = circles_drawn = texts_drawn = 0;
            const ForegroundDrawApi fg{
                [](float, float, float, float, uint32_t, float) { ++lines_drawn; },
                [](float, float, float, float, uint32_t, bool, float) { ++rects_drawn; },
                [](float, float, float, uint32_t, bool, float) { ++circles_drawn; },
                [](float, float, uint32_t, const char*) { ++texts_drawn; }
            };
            draw_script_primitives(w3_app, fg);
            CHECK(lines_drawn == 1 && rects_drawn == 1 && circles_drawn == 1 && texts_drawn == 1);

            // Draw/4 font_id and text_style snapshot + text_styled dispatch
            bsx_lua_draw_service_v4 dsvc4{sizeof(dsvc4), BSX_LUA_DRAW_V4_VERSION, nullptr,
                [](void*, bsx_lua_draw_primitive_v4* out, size_t cap) -> size_t {
                    if (out && cap >= 1) {
                        out[0] = bsx_lua_draw_primitive_v4{
                            BSX_LUA_DRAW_TEXT, 0xFF00AAFFu, 0, BSX_LUA_FONT_IMPACT, BSX_LUA_TEXT_STYLE_OUTLINE, 0,
                            100.0f, 200.0f, 0, 0, 0, 0, 0, 1.0f, 1.5f, 0, 0, "dps_meter", "999!"};
                    }
                    return 1;
                },
                nullptr};
            auto w4_api = api;
            static bsx_lua_draw_service_v4* p_dsvc4 = &dsvc4;
            w4_api.get_service = [](const char* name) -> void* {
                if (std::strcmp(name, BSX_LUA_DRAW_SERVICE_V4) == 0) return p_dsvc4;
                return nullptr;
            };
            App w4_app;
            CHECK(has_active_draws(w4_api));
            w4_app.model.draws = snapshot_draws(w4_api);
            CHECK(w4_app.model.draws.size() == 1);
            std::vector<bsx_lua_draw_primitive_v4> reused_draws;
            snapshot_draws_into(w4_api, reused_draws);
            CHECK(reused_draws.size() == 1 && reused_draws[0].font_id == BSX_LUA_FONT_IMPACT);
            bsx_interface no_draw_api = w4_api;
            no_draw_api.get_service = [](const char*) -> void* { return nullptr; };
            CHECK(!has_active_draws(no_draw_api));
            snapshot_draws_into(no_draw_api, reused_draws);
            CHECK(reused_draws.empty());
            CHECK(w4_app.model.draws[0].font_id == BSX_LUA_FONT_IMPACT);
            CHECK(w4_app.model.draws[0].text_style == BSX_LUA_TEXT_STYLE_OUTLINE);
            static uint8_t seen_font = 0, seen_style = 0;
            seen_font = seen_style = 0;
            ForegroundDrawApi fg4{};
            fg4.text_styled = [](float, float, uint32_t, float, uint8_t font_id, uint8_t text_style, const char*) {
                seen_font = font_id;
                seen_style = text_style;
            };
            draw_script_primitives(w4_app, fg4);
            CHECK(seen_font == BSX_LUA_FONT_IMPACT && seen_style == BSX_LUA_TEXT_STYLE_OUTLINE);

            // Heavy outline style + raised 4096 draw primitive cap
            w4_app.model.draws[0].text_style = BSX_LUA_TEXT_STYLE_HEAVY_OUTLINE;
            seen_style = 0;
            draw_script_primitives(w4_app, fg4);
            CHECK(seen_style == BSX_LUA_TEXT_STYLE_HEAVY_OUTLINE);
            CHECK(BSX_LUA_DRAW_V4_MAX_PRIMITIVES == 4096u);

            // Extended Draw/4 font slots (fantasy .. custom)
            w4_app.model.draws[0].font_id = BSX_LUA_FONT_FANTASY;
            seen_font = 0;
            draw_script_primitives(w4_app, fg4);
            CHECK(seen_font == BSX_LUA_FONT_FANTASY);
            w4_app.model.draws[0].font_id = BSX_LUA_FONT_CUSTOM;
            seen_font = 0;
            draw_script_primitives(w4_app, fg4);
            CHECK(seen_font == BSX_LUA_FONT_CUSTOM);

            std::string notice;
            CHECK(approve_script_changes(w3_api, "new_chg", notice));
            CHECK(approved_folder == "new_chg" && notice.find("Approved and queued reload") != std::string::npos);

            // Mods filter hides non-matching panel headers.
            w3_app.model.script_panels.resize(2);
            auto& p1 = w3_app.model.script_panels[0]; p1.panel_id = 1; strcpy_s(p1.owner, "alpha"); strcpy_s(p1.title, "Combat HUD");
            auto& p2 = w3_app.model.script_panels[1]; p2.panel_id = 2; strcpy_s(p2.owner, "beta"); strcpy_s(p2.title, "Weather Tuner");
            w3_app.active_tab = 1;
            strcpy_s(w3_app.mods_filter, "combat");
            static std::vector<std::string> seen_headers;
            seen_headers.clear();
            const WidgetsV1 flt_widgets{
                [](const char*) {}, [] {},
                [](const char* lbl) { seen_headers.emplace_back(lbl ? lbl : ""); return false; },
                [](char*, size_t) { return false; }, [](const char*) { return false; },
                [](const char*, bool*) { return false; }, [](const char*, float*, float, float) { return false; },
                [](int) {}, [] {}
            };
            record_ui(w3_app);
            replay_ui(w3_app, flt_widgets);
            CHECK(seen_headers.size() == 1 && seen_headers[0].find("Combat HUD") != std::string::npos);

            // Approval/2 consent banner & @approve_caps command routing
            static uint32_t seen_caps_mask = 0;
            static std::string seen_v2_folder;
            bsx_lua_approval_service_v2 asvc2{sizeof(bsx_lua_approval_service_v2), BSX_LUA_APPROVAL_V2_VERSION, nullptr,
                [](void*, bsx_lua_pending_approval_v2* out, size_t cap) -> size_t {
                    if (out && cap >= 1) {
                        bsx_lua_pending_approval_v2 p{};
                        strcpy_s(p.folder, "cam_mod");
                        strcpy_s(p.name, "Camera Mod");
                        p.changes = 1;
                        p.approved_hash = 0;
                        p.missing_caps_mask = BSX_LUA_CAP_SERVER_COMMANDS | BSX_LUA_CAP_SNAPSHOT_PROVIDER;
                        strcpy_s(p.summary, "Approve script hash, Gameplay & World Changes, Live Game Reads");
                        out[0] = p;
                    }
                    return 1;
                },
                [](void*, const char* folder, uint32_t mask, uint8_t* restart_out, char* err_out, size_t err_cap) -> int32_t {
                    seen_v2_folder = folder ? folder : "";
                    seen_caps_mask = mask;
                    if (restart_out) *restart_out = (mask & BSX_LUA_CAP_COSAVE) ? 1 : 0;
                    if (err_out && err_cap) err_out[0] = 0;
                    return BSX_OK;
                }};
            static bsx_lua_approval_service_v2* p_asvc2 = &asvc2;
            auto v2_api = api;
            v2_api.get_service = [](const char* name) -> void* {
                if (std::strcmp(name, "BSX.Status/1") == 0) return &statuses;
                if (std::strcmp(name, BSX_LUA_APPROVAL_SERVICE_V2) == 0) return p_asvc2;
                return nullptr;
            };
            App v2_app;
            v2_app.api = v2_api;
            v2_app.model = snapshot(v2_api, c, "0.7.8", "1.0.test");
            CHECK(v2_app.model.pending_approvals_v2.size() == 1);
            v2_app.active_tab = 1;
            const WidgetsV1 v2_widgets{
                [](const char*) {}, [] {}, [](const char*) { return false; },
                [](char*, size_t) { return false; },
                [](const char* lbl) { return label_text(lbl) == "Approve & Enable"; },
                [](const char*, bool*) { return false; }, [](const char*, float*, float, float) { return false; },
                [](int) {}, [] {}
            };
            record_ui(v2_app);
            replay_ui(v2_app, v2_widgets);
            CHECK(v2_app.pending_cap_approvals.size() == 1 &&
                  v2_app.pending_cap_approvals[0].first == "cam_mod" &&
                  v2_app.pending_cap_approvals[0].second == (BSX_LUA_CAP_SERVER_COMMANDS | BSX_LUA_CAP_SNAPSHOT_PROVIDER));
            std::string notice2;
            CHECK(approve_script_with_caps(v2_api, v2_app.pending_cap_approvals[0].first, v2_app.pending_cap_approvals[0].second, notice2));
            CHECK(seen_v2_folder == "cam_mod" && seen_caps_mask == (BSX_LUA_CAP_SERVER_COMMANDS | BSX_LUA_CAP_SNAPSHOT_PROVIDER));
            CHECK(notice2.find("active now") != std::string::npos);

            // Wave 10: BSX.Lua.Conflicts/1 snapshot parsing, UI buttons, and override callbacks
            static std::string c_seen_ch, c_seen_sid;
            static int32_t c_seen_prio = 0;
            static bool c_seen_mute = false, c_cleared = false;
            bsx_lua_conflicts_service_v1 csvc{
                sizeof(bsx_lua_conflicts_service_v1), BSX_LUA_CONFLICTS_V1_VERSION, nullptr,
                [](void*, char* out, size_t cap) -> size_t {
                    const char* payload = "{\"channels\":[{\"channel\":\"on_move_speed\",\"effective_value\":1.5,\"winner\":\"mod_b\",\"conflict\":true,\"entries\":[{\"script_id\":\"mod_a\",\"priority\":0,\"effective_priority\":0,\"muted\":false,\"enabled\":true,\"mult\":1.25,\"add\":0,\"has_override\":false},{\"script_id\":\"mod_b\",\"priority\":1,\"effective_priority\":1,\"muted\":false,\"enabled\":true,\"mult\":1.5,\"add\":0,\"has_override\":false}]}],\"overrides\":[]}";
                    const size_t len = std::strlen(payload);
                    if (out && cap) {
                        const size_t n = (std::min)(len, cap - 1);
                        if (n) std::memcpy(out, payload, n);
                        out[n] = 0;
                    }
                    return len + 1;
                },
                [](void*, const char* ch, const char* sid, uint8_t hp, int32_t prio, uint8_t hm, uint8_t muted, char* err, size_t cap) -> int32_t {
                    c_seen_ch = ch ? ch : "";
                    c_seen_sid = sid ? sid : "";
                    if (hp) c_seen_prio = prio;
                    if (hm) c_seen_mute = muted != 0;
                    if (err && cap) err[0] = 0;
                    return BSX_OK;
                },
                [](void*, char* err, size_t cap) -> int32_t {
                    c_cleared = true;
                    if (err && cap) err[0] = 0;
                    return BSX_OK;
                }
            };
            static bsx_lua_conflicts_service_v1* p_csvc = &csvc;
            auto conf_api = api;
            conf_api.get_service = [](const char* name) -> void* {
                if (std::strcmp(name, "BSX.Status/1") == 0) return &statuses;
                if (std::strcmp(name, BSX_LUA_CONFLICTS_SERVICE_V1) == 0) return p_csvc;
                return nullptr;
            };
            App absent_app;
            absent_app.api = api;
            absent_app.model = snapshot(api, c, "0.7.8", "1.0.test");
            CHECK(!absent_app.model.conflicts_available && absent_app.model.conflict_channels.empty());

            App conf_app;
            conf_app.api = conf_api;
            conf_app.model = snapshot(conf_api, c, "0.7.8", "1.0.test");
            CHECK(conf_app.model.conflicts_available && conf_app.model.conflict_channels.size() == 1);
            CHECK(conf_app.model.conflict_channels[0].conflict && conf_app.model.conflict_channels[0].entries.size() == 2);
            conf_app.active_tab = 2;
            const WidgetsV1 conf_widgets{
                [](const char*) {}, [] {},
                [](const char* lbl) { return label_text(lbl) == "Conflicts & Load Order"; },
                [](char*, size_t) { return false; },
                [](const char* lbl) { return label_text(lbl) == "Mute" || label_text(lbl) == "+"; },
                [](const char*, bool*) { return false; }, [](const char*, float*, float, float) { return false; },
                [](int) {}, [] {}
            };
            record_ui(conf_app);
            replay_ui(conf_app, conf_widgets);
            CHECK(!conf_app.pending_conflicts.empty());
            std::string cnotice;
            for (const auto& ca : conf_app.pending_conflicts) {
                CHECK(set_hook_override(conf_api, ca.channel, ca.script_id, ca.has_priority, ca.priority, ca.has_muted, ca.muted, cnotice));
            }
            CHECK(c_seen_ch == "on_move_speed" && c_seen_mute);
            CHECK(clear_hook_overrides(conf_api, cnotice) && c_cleared);
        }
        // UI/3 color picker, tab bar/items, auto-unwind, and Draw/2 font_scale.
        {
            static int bar_begins = 0, bar_ends = 0, tab_begins = 0, tab_ends = 0;
            static std::vector<std::string> drawn_texts;
            static float seen_scale = 0.0f;
            bar_begins = bar_ends = tab_begins = tab_ends = 0;
            drawn_texts.clear();
            seen_scale = 0.0f;

            App ui3_app;
            ui3_app.active_tab = 1;
            ui3_app.open = true;
            auto p_ptr = std::make_unique<bsx_lua_ui_panel_v5>();
            auto& p = *p_ptr;
            p.panel_id = 401;
            strcpy_s(p.owner, "kit");
            strcpy_s(p.title, "UI3 Panel");
            p.widget_count = 6;
            p.widgets[0].widget_id = 1; p.widgets[0].kind = BSX_LUA_UI_TAB_BAR; strcpy_s(p.widgets[0].label, "MainTabs");
            p.widgets[1].widget_id = 2; p.widgets[1].kind = BSX_LUA_UI_TAB_ITEM; strcpy_s(p.widgets[1].label, "TabA");
            p.widgets[2].widget_id = 3; p.widgets[2].kind = BSX_LUA_UI_COLOR_PICKER; strcpy_s(p.widgets[2].label, "Tint");
            p.widgets[2].color[0] = 0.25f; p.widgets[2].color[1] = 0.5f; p.widgets[2].color[2] = 0.75f; p.widgets[2].color[3] = 1.0f;
            p.widgets[3].widget_id = 4; p.widgets[3].kind = BSX_LUA_UI_END_TAB_ITEM;
            p.widgets[4].widget_id = 5; p.widgets[4].kind = BSX_LUA_UI_TAB_ITEM; strcpy_s(p.widgets[4].label, "TabB");
            p.widgets[5].widget_id = 6; p.widgets[5].kind = BSX_LUA_UI_TEXT; strcpy_s(p.widgets[5].label, "HiddenB");
            // Deliberately omit END_TAB_ITEM & END_TAB_BAR to verify auto-unwind.
            ui3_app.model.script_panels.push_back(p);

            static bool mutate_color = true;
            mutate_color = true;
            const WidgetsV1 ui3_widgets{
                [](const char* t) { if (t) drawn_texts.emplace_back(t); },
                [] {}, [](const char*) { return true; },
                [](char*, size_t) { return false; }, [](const char*) { return false; },
                [](const char*, bool*) { return false; }, [](const char*, float*, float, float) { return false; },
                [](int) {}, [] {},
                nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                [](const char*, float col[4]) {
                    if (!mutate_color) return false;
                    col[0] = 0.9f; col[1] = 0.1f; col[2] = 0.2f; col[3] = 0.8f;
                    mutate_color = false;
                    return true;
                },
                [](const char*) { ++bar_begins; return true; },
                [] { ++bar_ends; },
                [](const char* lbl) { ++tab_begins; return label_text(lbl) == "TabA" && label_id(lbl) == "##tab_401_2"; },
                [] { ++tab_ends; }
            };
            record_ui(ui3_app);
            replay_ui(ui3_app, ui3_widgets);
            CHECK(bar_begins == 1 && bar_ends == 1 && tab_begins == 2 && tab_ends == 1);
            CHECK(ui3_app.pending_ui.size() == 1 && ui3_app.pending_ui[0].kind == BSX_LUA_UI_COLOR_PICKER);
            CHECK(ui3_app.pending_ui[0].color[0] > 0.89f && ui3_app.pending_ui[0].color[3] < 0.85f);
            CHECK(std::find(drawn_texts.begin(), drawn_texts.end(), "HiddenB") == drawn_texts.end());

            bsx_lua_draw_primitive_v4 dp{};
            dp.kind = BSX_LUA_DRAW_TEXT; dp.x1 = 10.0f; dp.y1 = 20.0f; dp.color = 0xFFFFFFFFu;
            dp.font_scale = 2.25f; strcpy_s(dp.text, "Scaled");
            ui3_app.model.draws.push_back(dp);
            const ForegroundDrawApi fg2{
                nullptr, nullptr, nullptr, nullptr,
                [](float, float, uint32_t, float sc, const char* txt) {
                    if (txt && std::strcmp(txt, "Scaled") == 0) seen_scale = sc;
                }
            };
            draw_script_primitives(ui3_app, fg2);
            CHECK(seen_scale > 2.24f && seen_scale < 2.26f);
        }
        {
            // Wave 19: Master-Detail Mods view + auto sub-tabs + Status sub-tabs + UI/4 + Draw/3 + Textures/1.
            static std::vector<std::string> selectables_seen, tabs_seen, table_cols_seen, tooltips_seen, colored_seen;
            selectables_seen.clear(); tabs_seen.clear(); table_cols_seen.clear(); tooltips_seen.clear(); colored_seen.clear();
            static std::string select_click_target;
            select_click_target.clear();

            App w19_app;
            w19_app.structured_ui = true;
            w19_app.open = true;
            w19_app.active_tab = 1;
            w19_app.model.console_available = true;
            w19_app.model.script_rows = {
                {"kit", "Kit Mod", "on", true, false},
                {"env", "Env Tuner", "on [paused]", true, true}
            };
            w19_app.model.script_panels.resize(3);
            auto& kp1 = w19_app.model.script_panels[0]; kp1.panel_id = 10; strcpy_s(kp1.owner, "kit"); strcpy_s(kp1.title, "General");
            kp1.widget_count = 11;
            kp1.widgets[0].widget_id = 1; kp1.widgets[0].kind = BSX_LUA_UI_TREE_NODE; kp1.widgets[0].bool_value = 1; strcpy_s(kp1.widgets[0].label, "StatsTree");
            kp1.widgets[1].widget_id = 2; kp1.widgets[1].kind = BSX_LUA_UI_DRAG_FLOAT; kp1.widgets[1].float_value = 1.5f; kp1.widgets[1].max_value = 10.0f; kp1.widgets[1].color[0] = 0.25f; strcpy_s(kp1.widgets[1].label, "PowerDrag");
            kp1.widgets[2].widget_id = 3; kp1.widgets[2].kind = BSX_LUA_UI_TOOLTIP; strcpy_s(kp1.widgets[2].label, "Adjusts power");
            kp1.widgets[3].widget_id = 4; kp1.widgets[3].kind = BSX_LUA_UI_MULTILINE; kp1.widgets[3].float_value = 64.0f; strcpy_s(kp1.widgets[3].label, "Notes"); strcpy_s(kp1.widgets[3].text_value, "line1\nline2");
            kp1.widgets[4].widget_id = 5; kp1.widgets[4].kind = BSX_LUA_UI_BEGIN_TABLE; kp1.widgets[4].int_value = 2; strcpy_s(kp1.widgets[4].label, "StatsTbl"); std::memcpy(kp1.widgets[4].items_nul, "ColA\0ColB\0", 11);
            kp1.widgets[5].widget_id = 6; kp1.widgets[5].kind = BSX_LUA_UI_TABLE_ROW;
            kp1.widgets[6].widget_id = 7; kp1.widgets[6].kind = BSX_LUA_UI_TABLE_CELL; strcpy_s(kp1.widgets[6].label, "Cell1");
            kp1.widgets[7].widget_id = 8; kp1.widgets[7].kind = BSX_LUA_UI_TABLE_CELL; strcpy_s(kp1.widgets[7].label, "Cell2");
            kp1.widgets[8].widget_id = 9; kp1.widgets[8].kind = BSX_LUA_UI_END_TABLE;
            kp1.widgets[9].widget_id = 10; kp1.widgets[9].kind = BSX_LUA_UI_COLORED_TEXT; kp1.widgets[9].color[0] = 1.0f; kp1.widgets[9].color[3] = 1.0f; strcpy_s(kp1.widgets[9].label, "AlertTxt");
            kp1.widgets[10].widget_id = 11; kp1.widgets[10].kind = BSX_LUA_UI_END_TREE_NODE;

            auto& kp2 = w19_app.model.script_panels[1]; kp2.panel_id = 11; strcpy_s(kp2.owner, "kit"); strcpy_s(kp2.title, "Combat");
            auto& ep1 = w19_app.model.script_panels[2]; ep1.panel_id = 12; strcpy_s(ep1.owner, "env"); strcpy_s(ep1.title, "Sky");

            WidgetsV1 full_ui{
                [](const char* t) { if (t) table_cols_seen.emplace_back(t); }, [] {}, [](const char*) { return true; },
                [](char*, size_t) { return false; }, [](const char*) { return false; },
                [](const char*, bool*) { return false; }, [](const char*, float*, float, float) { return false; },
                [](int) {}, [] {}
            };
            full_ui.begin_child = [](const char*, float, float, bool) { return true; };
            full_ui.end_child = [] {};
            full_ui.selectable = [](const char* lbl, bool) {
                selectables_seen.emplace_back(lbl ? lbl : "");
                return lbl && !select_click_target.empty() && std::string(lbl).find(select_click_target) != std::string::npos;
            };
            full_ui.set_next_item_width = [](float) {};
            full_ui.is_item_hovered = [] { return true; };
            full_ui.begin_tooltip = [] { return true; };
            full_ui.end_tooltip = [] { tooltips_seen.emplace_back("ok"); };
            full_ui.tree_node = [](const char*, bool) { return true; };
            full_ui.tree_pop = [] {};
            full_ui.drag_float = [](const char*, float* v, float, float, float) { *v = 3.25f; return true; };
            full_ui.multiline = [](const char*, char* buf, size_t cap, float) { strcpy_s(buf, cap, "updated\ntext"); return true; };
            full_ui.begin_table = [](const char*, int) { return true; };
            full_ui.end_table = [] {};
            full_ui.table_next_row = [] {};
            full_ui.table_next_column = [] { return true; };
            full_ui.table_setup_column = [](const char* c) { if (c) table_cols_seen.emplace_back(c); };
            full_ui.table_headers_row = [] {};
            full_ui.colored_text = [](const char* t, const float*) { if (t) colored_seen.emplace_back(t); };
            full_ui.begin_tab_bar = [](const char*) { return true; };
            full_ui.end_tab_bar = [] {};
            full_ui.begin_tab_item = [](const char* l) { if (l) tabs_seen.emplace_back(l); return true; };
            full_ui.end_tab_item = [] {};

            contents(w19_app, full_ui);
            CHECK(selectables_seen.size() == 2);
            CHECK(tabs_seen.size() == 2 && tabs_seen[0].find("General") != std::string::npos && tabs_seen[1].find("Combat") != std::string::npos);
            CHECK(!tooltips_seen.empty());
            CHECK(std::find(colored_seen.begin(), colored_seen.end(), "AlertTxt") != colored_seen.end());
            CHECK(std::find(table_cols_seen.begin(), table_cols_seen.end(), "Cell1") != table_cols_seen.end());
            CHECK(w19_app.pending_ui.size() == 2);
            CHECK(w19_app.pending_ui[0].kind == BSX_LUA_UI_DRAG_FLOAT && w19_app.pending_ui[0].float_value > 3.2f);
            CHECK(w19_app.pending_ui[1].kind == BSX_LUA_UI_MULTILINE && w19_app.pending_ui[1].text_value == "updated\ntext");

            // Switching mod via selectable updates selected_mod_owner cleanly via record/replay too.
            select_click_target = "Env Tuner";
            w19_app.pending_ui.clear();
            record_ui(w19_app);
            replay_ui(w19_app, full_ui);
            CHECK(w19_app.selected_mod_owner == "env");

            // Draw/3 Triangle + Image and BSX.Lua.Textures/1 copy_texture.
            static bool saw_tri = false, saw_img = false;
            saw_tri = false; saw_img = false;
            bsx_lua_draw_primitive_v4 tri{}; tri.kind = BSX_LUA_DRAW_TRIANGLE; tri.x1 = 1; tri.y1 = 2; tri.x2 = 3; tri.y2 = 4; tri.x3 = 5; tri.y3 = 6; tri.filled = 1;
            bsx_lua_draw_primitive_v4 img{}; img.kind = BSX_LUA_DRAW_IMAGE; img.texture_id = 777; img.x1 = 10; img.y1 = 20; img.x2 = 74; img.y2 = 84; img.color = 0xFFFFFFFFu;
            w19_app.model.draws = {tri, img};
            const ForegroundDrawApi fg3{
                nullptr, nullptr, nullptr, nullptr, nullptr,
                [](float x1, float, float, float, float x3, float, uint32_t, bool f, float) { saw_tri = (x1 == 1 && x3 == 5 && f); },
                [](uint64_t tid, float, float, float x2, float, uint32_t) { saw_img = (tid == 777 && x2 == 74); }
            };
            draw_script_primitives(w19_app, fg3);
            CHECK(saw_tri && saw_img);

            static bsx_lua_textures_service_v1 tex_svc{sizeof(bsx_lua_textures_service_v1), BSX_LUA_TEXTURES_VERSION, nullptr,
                [](void*, uint64_t tid, uint32_t* ow, uint32_t* oh, uint8_t* dst, size_t cap, size_t* req) -> int {
                    if (tid != 777) return 0;
                    if (ow) *ow = 2; if (oh) *oh = 2; if (req) *req = 16;
                    if (!dst || cap < 16) return 0;
                    for (int i = 0; i < 16; ++i) dst[i] = static_cast<uint8_t>(i + 1);
                    return 1;
                }
            };
            bsx_interface tex_api = api;
            tex_api.get_service = [](const char* n) -> void* {
                return std::strcmp(n, BSX_LUA_TEXTURES_SERVICE) == 0 ? &tex_svc : nullptr;
            };
            uint32_t tw = 0, th = 0; std::vector<uint8_t> pix;
            CHECK(copy_texture(tex_api, 777, tw, th, pix) && tw == 2 && th == 2 && pix.size() == 16 && pix[15] == 16);
        }
        {
            // UI/5: snapshot & copy_listbox_items, search + category filtering, ReShade record/replay round-trip,
            // set_width, leaked push_color auto-unwind, live input_text, and balanced panel theme push/pop.
            static std::vector<std::string> drawn_labels;
            static std::vector<std::string> select_clicks;
            static std::vector<float> seen_widths;
            static std::vector<std::pair<std::string, std::string>> seen_combos;
            static int style_balance = 0;
            static int seen_width = 0;
            drawn_labels.clear();
            select_clicks.clear();
            seen_widths.clear();
            seen_combos.clear();
            style_balance = 0;
            seen_width = 0;

            static const char kListPayload[] = "Weapon\x1F" "42: Iron Sword\0Consumable\x1F" "100: Health Potion\0Weapon\x1F" "43: Steel Sword\0\0";
            static bsx_lua_ui_service_v5 svc5{
                sizeof(svc5), BSX_LUA_UI_V5_VERSION, nullptr,
                [](void*, bsx_lua_ui_panel_v5* out, size_t cap) -> size_t {
                    if (out && cap >= 1) {
                        std::memset(&out[0], 0, sizeof(out[0]));
                        auto& p = out[0];
                        p.panel_id = 505;
                        strcpy_s(p.owner, "kit");
                        strcpy_s(p.title, "Catalog UI5");
                        p.theme_mask = BSX_LUA_UI_THEME_ACCENT | BSX_LUA_UI_THEME_HEADER | BSX_LUA_UI_THEME_BORDER;
                        p.theme_accent[0] = 0.8f; p.theme_accent[1] = 0.2f; p.theme_accent[2] = 0.25f; p.theme_accent[3] = 1.0f;
                        p.widget_count = 6;
                        p.widgets[0].widget_id = 1; p.widgets[0].kind = BSX_LUA_UI_SET_WIDTH; p.widgets[0].float_value = 140.0f;
                        p.widgets[1].widget_id = 2; p.widgets[1].kind = BSX_LUA_UI_INPUT_TEXT; p.widgets[1].bool_value = 1; strcpy_s(p.widgets[1].label, "LiveBox"); strcpy_s(p.widgets[1].text_value, "a");
                        p.widgets[2].widget_id = 3; p.widgets[2].kind = BSX_LUA_UI_LISTBOX; p.widgets[2].bool_value = 1; p.widgets[2].float_value = 220.0f; p.widgets[2].list_version = 1; p.widgets[2].list_count = 3; p.widgets[2].int_value = 0; strcpy_s(p.widgets[2].label, "Item Catalog");
                        // Deliberately push 2 colors and pop 1 to assert auto-unwind balances style_balance == 0.
                        p.widgets[3].widget_id = 4; p.widgets[3].kind = BSX_LUA_UI_PUSH_STYLE_COLOR; p.widgets[3].int_value = BSX_LUA_UI_COLOR_BUTTON; p.widgets[3].color[0] = 0.9f; p.widgets[3].color[3] = 1.0f;
                        p.widgets[4].widget_id = 5; p.widgets[4].kind = BSX_LUA_UI_PUSH_STYLE_COLOR; p.widgets[4].int_value = BSX_LUA_UI_COLOR_BUTTON_HOVERED; p.widgets[4].color[0] = 1.0f; p.widgets[4].color[3] = 1.0f;
                        p.widgets[5].widget_id = 6; p.widgets[5].kind = BSX_LUA_UI_POP_STYLE_COLOR; p.widgets[5].int_value = 1;
                    }
                    return 1;
                },
                [](void*, uint64_t, uint64_t, uint32_t, uint8_t, float, int32_t, const char*, const float*) -> int { return 1; },
                [](void*, uint64_t pid, uint64_t wid, uint32_t* out_ver, char* out, size_t cap, size_t* out_bytes) -> int {
                    if (pid != 505 || wid != 3) return 0;
                    if (out_ver) *out_ver = 1;
                    const size_t total = sizeof(kListPayload) - 1;
                    if (out_bytes) *out_bytes = total;
                    if (!out || cap == 0) return 1;
                    if (cap < total) return 0;
                    std::memcpy(out, kListPayload, total);
                    return 1;
                }
            };
            bsx_interface u5_api = api;
            u5_api.get_service = [](const char* n) -> void* {
                if (std::strcmp(n, "BSX.Status/1") == 0) return &statuses;
                if (std::strcmp(n, BSX_LUA_UI_SERVICE_V5) == 0) return &svc5;
                return nullptr;
            };
            App u5_app;
            u5_app.api = u5_api;
            u5_app.structured_ui = true;
            u5_app.open = true;
            u5_app.active_tab = 1;
            u5_app.model = snapshot(u5_api, c, "0.7.8", "1.0.test");
            u5_app.model.script_rows = {{"kit", "Kit", "on", true, false}};
            CHECK(u5_app.model.script_panels.size() == 1 && u5_app.model.script_panels[0].theme_mask != 0);

            std::vector<ListBoxItem> lb_items;
            std::vector<std::string> lb_cats;
            uint32_t lb_ver = 0;
            CHECK(copy_listbox_items(u5_api, 505, 3, lb_ver, lb_items, lb_cats));
            CHECK(lb_ver == 1 && lb_items.size() == 3 && lb_cats.size() == 2);
            CHECK(lb_cats[0] == "Consumable" && lb_cats[1] == "Weapon");
            u5_app.listbox_cache[{505, 3}] = ListBoxCache{lb_ver, lb_items, lb_cats};

            // Filter by "steel" in Search##lbf_3 -> should narrow Items Catalog to 1 matching item ("43: Steel Sword").
            std::snprintf(u5_app.listbox_filters[{505, 3}].data(), u5_app.listbox_filters[{505, 3}].size(), "%s", "steel");

            WidgetsV1 u5_widgets{
                [](const char* t) { if (t) drawn_labels.emplace_back(t); },
                [] {}, [](const char*) { return true; },
                [](char*, size_t) { return false; }, [](const char*) { return false; },
                [](const char*, bool*) { return false; }, [](const char*, float*, float, float) { return false; },
                [](int) {}, [] {}
            };
            u5_widgets.begin_child = [](const char*, float, float, bool) { return true; };
            u5_widgets.end_child = [] {};
            u5_widgets.selectable = [](const char* lbl, bool) {
                if (lbl) drawn_labels.emplace_back(lbl);
                if (lbl && std::string(lbl).find("43: Steel Sword") != std::string::npos) {
                    select_clicks.emplace_back(lbl);
                    return true;
                }
                return false;
            };
            u5_widgets.set_next_item_width = [](float w) {
                seen_widths.push_back(w);
                if (w > 139.0f && w < 141.0f) seen_width = 140;
            };
            u5_widgets.push_style_color = [](int, const float*) { ++style_balance; };
            u5_widgets.pop_style_color = [](int cnt) { style_balance -= cnt; };
            u5_widgets.input_text = [](const char*, char*, size_t) { return false; };
            u5_widgets.input_text_live = [](const char* lbl, char* buf, size_t cap) {
                if (lbl && std::strcmp(lbl, "LiveBox") == 0) {
                    strcpy_s(buf, cap, "sword");
                    return true;
                }
                return false;
            };
            u5_widgets.begin_combo = [](const char* lbl, const char* preview) {
                seen_combos.emplace_back(lbl ? lbl : "", preview ? preview : "");
                return false;
            };
            u5_widgets.end_combo = [] {};

            record_ui(u5_app);
            replay_ui(u5_app, u5_widgets);
            CHECK(style_balance == 0);
            CHECK(seen_width == 140);
            CHECK(seen_widths.size() == 2 && seen_widths[0] > 239.0f && seen_widths[0] < 241.0f &&
                  seen_widths[1] > 139.0f && seen_widths[1] < 141.0f);
            CHECK(std::none_of(seen_widths.begin(), seen_widths.end(), [](float w) { return w < 0.0f; }));
            CHECK(seen_combos.size() == 1 && seen_combos[0].first == "Category##lbc_3" &&
                  seen_combos[0].second == "All Categories");
            CHECK(select_clicks.size() == 1);
            CHECK(std::find(drawn_labels.begin(), drawn_labels.end(), "Item Catalog (1/3)") != drawn_labels.end());
            CHECK(u5_app.pending_ui.size() == 2);
            CHECK(u5_app.pending_ui[0].kind == BSX_LUA_UI_INPUT_TEXT && u5_app.pending_ui[0].text_value == "sword");
            CHECK(u5_app.pending_ui[1].kind == BSX_LUA_UI_LISTBOX && u5_app.pending_ui[1].int_value == 2);

            // Light snapshot (full = false, used while overlay is closed): keeps HUD panels without querying console/plugins.
            const auto light_m = snapshot(u5_api, c, "0.7.8", "1.0.test", false);
            CHECK(light_m.script_panels.size() == 1);
            CHECK(light_m.plugins.empty() && light_m.scripts.empty() && light_m.log.empty());
        }
        {
            // Mods sidebar: All On/All Off, per-mod tickbox toggle, truncated long label, full-name hover tooltip.
            App sb;
            sb.active_tab = 1;
            sb.structured_ui = true;
            sb.model.console_available = true;
            sb.model.script_rows = {
                {"long_mod", "Spellcraft, Weapon VFX & Sound Studio Ultra Deluxe", "on (read-only)", true, false},
                {"paused_mod", "Paused Helper", "on [paused]", true, true},
                {"broken_mod", "Broken Mod", "off: failed", false, false},
            };
            static std::vector<std::string> sb_selectables, sb_tooltips;
            static std::vector<bool> sb_chk_states;
            static int sb_chk_idx = 0;
            static bool toggle_all_off = true, toggle_chks = false;
            sb_selectables.clear(); sb_tooltips.clear(); sb_chk_states.clear();
            sb_chk_idx = 0; toggle_all_off = true; toggle_chks = false;
            WidgetsV1 sb_widgets{
                [](const char* t) { if (t) sb_tooltips.emplace_back(t); },
                [] {}, [](const char*) { return true; },
                [](char*, size_t) { return false; },
                [](const char* lbl) { return toggle_all_off && lbl && label_text(lbl) == "All Off"; },
                [](const char* lbl, bool* v) {
                    if (lbl && std::strcmp(lbl, "##mod_en") == 0 && v) {
                        sb_chk_states.push_back(*v);
                        if (toggle_chks) { *v = !*v; ++sb_chk_idx; return true; }
                    }
                    return false;
                },
                [](const char*, float*, float, float) { return false; },
                [](int) {}, [] {}
            };
            sb_widgets.same_line = [] {};
            sb_widgets.begin_child = [](const char*, float, float, bool) { return true; };
            sb_widgets.end_child = [] {};
            sb_widgets.selectable = [](const char* lbl, bool) {
                if (lbl) sb_selectables.emplace_back(lbl);
                return false;
            };
            sb_widgets.is_item_hovered = [] { return true; };
            sb_widgets.begin_tooltip = [] { return true; };
            sb_widgets.end_tooltip = [] {};
            sb_widgets.push_style_color = [](int, const float*) {};
            sb_widgets.pop_style_color = [](int) {};

            record_ui(sb);
            replay_ui(sb, sb_widgets);
            CHECK(sb.pending_commands.size() == 1 && sb.pending_commands[0] == ":pause-all");
            CHECK(sb_chk_states.size() == 3 && sb_chk_states[0] && !sb_chk_states[1] && !sb_chk_states[2]);
            CHECK(!sb_selectables.empty() && sb_selectables[0].find("...") != std::string::npos &&
                  sb_selectables[0].size() <= 35);
            const bool has_full_tip = std::any_of(sb_tooltips.begin(), sb_tooltips.end(), [](const std::string& t) {
                return t.find("Spellcraft, Weapon VFX & Sound Studio Ultra Deluxe") != std::string::npos;
            });
            CHECK(has_full_tip);

            sb.pending_commands.clear();
            toggle_all_off = false; toggle_chks = true;
            replay_ui(sb, sb_widgets);
            CHECK(sb.pending_commands.size() == 3);
            CHECK(sb.pending_commands[0] == ":pause long_mod");
            CHECK(sb.pending_commands[1] == ":resume paused_mod");
            CHECK(sb.pending_commands[2] == ":reload broken_mod");

            static bsx_status_service_v1 lua_status{sizeof(lua_status), 1, []() -> uint32_t { return 4; },
                [](uint32_t i, bsx_status_row_v1* row) -> bsx_result {
                    if (i >= 4) return BSX_E_NOT_FOUND;
                    *row = {};
                    strcpy_s(row->file, i == 0 ? "scripts/cam" : i == 1 ? "scripts/pause" :
                                        i == 2 ? "scripts/failed" : "scripts/<console>");
                    strcpy_s(row->name, i == 0 ? "Camera: Studio" : i == 1 ? "Studio: off: pending" : "Camera: on");
                    row->state = i == 2 ? BSX_PLUGIN_DISABLED : BSX_PLUGIN_LOADED;
                    strcpy_s(row->status, i == 0 ? "errors=1; last error: [paused]; on" :
                                          i == 1 ? "errors=0; on [paused] (read-only)" : "errors=1; off: invalid: on");
                    return BSX_OK;
                }};
            auto sidebar_api = api;
            sidebar_api.get_service = [](const char* name) -> void* {
                if (std::strcmp(name, "BSX.Status/1") == 0) return &lua_status;
                if (std::strcmp(name, "BSX.Lua.Console/1") == 0) return &console;
                return nullptr;
            };
            sb.model = snapshot(sidebar_api, c, "test", "test");
            CHECK(sb.model.script_rows.size() == 3);
            CHECK(sb.model.script_rows[0].name == "Camera: Studio");
            CHECK(sb.model.script_rows[1].name == "Studio: off: pending");
            CHECK(sb.model.script_rows[1].state == "on [paused] (read-only); errors=0");
            CHECK(sb.model.script_rows[2].name == "Camera: on");
            sb.pending_commands.clear();
            record_ui(sb);
            replay_ui(sb, sb_widgets);
            CHECK(sb.pending_commands.size() == 3 && sb.pending_commands[0] == ":pause cam");
            CHECK(sb.pending_commands[1] == ":resume pause" && sb.pending_commands[2] == ":reload failed");

            // A stale snapshot must never overwrite a setting that the user
            // left alone. Saving without edits still requests a reload.
            sb.pending_commands.clear();
            toggle_chks = false;
            sb.selected_mod_owner = sb.settings_folder = "cam";
            sb.model.settings_available = true;
            sb.settings_rows = {{"UI", "Title", "original"}, {"UI", "Flag", "0"}};
            strcpy_s(sb.settings_inputs["UI\nTitle"].data(), 192, "original");
            strcpy_s(sb.settings_inputs["UI\nFlag"].data(), 192, "1");
            sb_widgets.button = [](const char* lbl) { return label_id(lbl) == "##settings_save"; };
            record_ui(sb);
            replay_ui(sb, sb_widgets);
            CHECK(sb.pending_settings.size() == 1 && sb.pending_settings_reload);
            CHECK(sb.pending_settings[0].key == "Flag" && sb.pending_settings[0].value == "1");
            sb.pending_settings.clear();
            sb.pending_settings_reload = false;
            sb.settings_rows[1].value = "1";
            record_ui(sb);
            replay_ui(sb, sb_widgets);
            CHECK(sb.pending_settings.empty() && sb.pending_commands.size() == 1 && sb.pending_commands[0] == ":reload cam");
        }
        {
            // Regression: unclosed sibling Section widgets inside a TabItem must unwind on
            // EndTabItem (and sibling Section must close the prior Section) in both direct
            // contents() and record_ui()/replay_ui() paths.
            App tab_app;
            tab_app.active_tab = 1;
            tab_app.structured_ui = true;
            tab_app.selected_mod_owner = "tab_mod";
            tab_app.model.script_rows = {{"tab_mod", "Tab Mod", "on", true, false}};
            bsx_lua_ui_panel_v5 p{};
            p.panel_id = 501;
            strcpy_s(p.owner, "tab_mod");
            strcpy_s(p.title, "Blood & Arena");
            uint32_t wi = 0;
            auto add_w = [&](uint32_t kind, const char* lbl, uint8_t bval = 1u) {
                auto& w = p.widgets[wi];
                w.widget_id = 1000u + wi;
                w.kind = kind;
                w.bool_value = bval;
                if (lbl) strcpy_s(w.label, lbl);
                ++wi;
            };
            add_w(BSX_LUA_UI_TAB_BAR, "BloodArenaTabs");
            add_w(BSX_LUA_UI_TAB_ITEM, "Blood & Gore");
            add_w(BSX_LUA_UI_SECTION, "Presets", 0);
            add_w(BSX_LUA_UI_TEXT, "HiddenInPresets");
            add_w(BSX_LUA_UI_SECTION, "Body Blood", 1);
            add_w(BSX_LUA_UI_TEXT, "VisibleInBodyBlood");
            add_w(BSX_LUA_UI_END_TAB_ITEM, "");
            add_w(BSX_LUA_UI_TAB_ITEM, "Test Arena & Spawner");
            add_w(BSX_LUA_UI_SECTION, "Actor Spawner", 1);
            add_w(BSX_LUA_UI_BUTTON, "Spawn Selected");
            add_w(BSX_LUA_UI_END_TAB_ITEM, "");
            add_w(BSX_LUA_UI_END_TAB_BAR, "");
            p.widget_count = wi;
            tab_app.model.script_panels = {p};

            static std::vector<std::string> seen_tabs, seen_texts, seen_buttons;
            static int tab_balance = 0, bar_balance = 0;
            auto run_check = [&](bool via_replay) {
                seen_tabs.clear(); seen_texts.clear(); seen_buttons.clear();
                tab_balance = 0; bar_balance = 0;
                WidgetsV1 ui{
                    [](const char* t) { if (t) seen_texts.emplace_back(t); },
                    [] {}, [](const char*) { return true; },
                    [](char*, size_t) { return false; },
                    [](const char* b) { if (b) seen_buttons.emplace_back(b); return false; },
                    [](const char*, bool*) { return false; },
                    [](const char*, float*, float, float) { return false; },
                    [](int) {}, [] {}
                };
                ui.begin_child = [](const char*, float, float, bool) { return true; };
                ui.end_child = [] {};
                ui.selectable = [](const char*, bool) { return false; };
                ui.collapsing_header = [](const char* lbl, bool def_open) {
                    return (lbl && label_text(lbl) == "Presets") ? false : def_open;
                };
                ui.begin_tab_bar = [](const char*) { ++bar_balance; return true; };
                ui.end_tab_bar = [] { --bar_balance; };
                ui.begin_tab_item = [](const char* lbl) {
                    if (lbl) seen_tabs.emplace_back(lbl);
                    ++tab_balance;
                    return true;
                };
                ui.end_tab_item = [] { --tab_balance; };
                if (via_replay) {
                    record_ui(tab_app);
                    replay_ui(tab_app, ui);
                } else {
                    contents(tab_app, ui);
                }
                CHECK(bar_balance == 0 && tab_balance == 0);
                CHECK(seen_tabs.size() == 2);
                CHECK(seen_tabs[0] == "Blood & Gore##tab_501_1001" && seen_tabs[1] == "Test Arena & Spawner##tab_501_1007");
                CHECK(std::find(seen_texts.begin(), seen_texts.end(), "HiddenInPresets") == seen_texts.end());
                CHECK(std::find(seen_texts.begin(), seen_texts.end(), "VisibleInBodyBlood") != seen_texts.end());
                CHECK(std::find(seen_buttons.begin(), seen_buttons.end(), "Spawn Selected") != seen_buttons.end());
            };
            run_check(false);
            run_check(true);
        }
        // i18n: all 15 languages, invariant ImGui ## IDs & expand keys, BSX.Locale/1 + Control/1,
        // [Overlay] Language compat, HUD position stability across live title translation,
        // BSX.Lua.UI/5 overflow text/items, and Arabic contextual shaper + visual RTL BiDi.
        {
            // 1. All 15 locales render every tab/subtab with identical invariant ## IDs.
            std::set<std::string> baseline_ids;
            for (size_t li = 0; li < i18n_data::kLocaleCount; ++li) {
                CHECK(locale_index_from_code(locale_code(li)) == li);
                CHECK(is_valid_locale_code(locale_code(li)));
                CHECK(locale_is_rtl(li) == (std::string_view(locale_code(li)) == "ARA"));
                std::set<std::string> seen_ids;
                static std::set<std::string>* active_id_set = nullptr;
                active_id_set = &seen_ids;
                WidgetsV1 w{
                    [](const char*) {}, [] {},
                    [](const char* lbl) {
                        const auto id = label_id(lbl);
                        if (!id.empty() && active_id_set) active_id_set->emplace(id);
                        return true;
                    },
                    [](char*, size_t) { return false; },
                    [](const char* lbl) {
                        const auto id = label_id(lbl);
                        if (!id.empty() && active_id_set) active_id_set->emplace(id);
                        return false;
                    },
                    [](const char*, bool*) { return false; },
                    [](const char*, float*, float, float) { return false; },
                    [](int) {}, [] {}
                };
                w.same_line = [] {};
                w.begin_child = [](const char* id, float, float, bool) {
                    if (id && active_id_set) active_id_set->emplace(id);
                    return true;
                };
                w.end_child = [] {};
                w.selectable = [](const char* lbl, bool) {
                    const auto id = label_id(lbl);
                    if (!id.empty() && active_id_set) active_id_set->emplace(id);
                    return false;
                };
                w.begin_combo = [](const char* lbl, const char*) {
                    const auto id = label_id(lbl);
                    if (!id.empty() && active_id_set) active_id_set->emplace(id);
                    return true;
                };
                w.end_combo = [] {};
                w.input_text = [](const char* lbl, char*, size_t) {
                    const auto id = label_id(lbl);
                    if (!id.empty() && active_id_set) active_id_set->emplace(id);
                    return false;
                };
                w.set_next_item_width = [](float) {};
                w.colored_text = [](const char*, const float*) {};
                w.push_style_color = [](int, const float*) {};
                w.pop_style_color = [](int) {};

                for (bool structured_mode : {false, true}) {
                    App la;
                    la.structured_ui = structured_mode;
                    la.model.console_available = true;
                    la.locale.active_index = li;
                    la.locale.display_index = li;
                    la.locale.active_code = locale_code(li);
                    la.locale.active_native = locale_native_name(li);
                    for (int tab = 0; tab <= 4; ++tab) {
                        la.active_tab = tab;
                        if (tab == 2 && structured_mode) {
                            for (int st = 0; st <= 3; ++st) {
                                la.selected_status_subtab = st;
                                record_ui(la);
                                replay_ui(la, w);
                            }
                        } else {
                            record_ui(la);
                            replay_ui(la, w);
                        }
                    }
                    if (!structured_mode) {
                        CHECK(la.expanded.count("hdr_plugins") == 1);
                        CHECK(la.expanded.count("hdr_scripts") == 1);
                        CHECK(la.expanded.count("hdr_conflicts") == 1);
                        CHECK(la.expanded.count("hdr_console") == 1);
                        CHECK(la.expanded.count("hdr_log") == 1);
                    }
                }
                CHECK(seen_ids.count("##overlay_language") == 1);
                CHECK(seen_ids.count("##top_lang") == 1);
                CHECK(seen_ids.count("##nav_mods") == 1);
                if (li == 0) baseline_ids = seen_ids;
                else CHECK(seen_ids == baseline_ids);
            }

            // 2. BSX.Locale/1 + BSX.Locale.Control/1 sync, compat bridge, @lang: / @open_lang, INI cleanup.
            struct MockLocale {
                uint64_t rev = 1;
                uint32_t source = BSX_LOCALE_SOURCE_GAME;
                std::string code = "GER";
                std::string game_code = "GER";
                std::string override_code = "auto";
                int refreshes = 0;
                uint8_t last_persist = 0;
            };
            static MockLocale ml;
            ml = {};
            bsx_locale_service_v1 lsvc{
                sizeof(lsvc), BSX_LOCALE_VERSION, &ml,
                [](void* ctx) -> uint64_t { return static_cast<MockLocale*>(ctx)->rev; },
                [](void* ctx, bsx_locale_snapshot_v1* out) -> bsx_result {
                    auto* m = static_cast<MockLocale*>(ctx);
                    if (!out || out->struct_size < sizeof(*out)) return BSX_E_ARGS;
                    out->api_version = BSX_LOCALE_VERSION;
                    out->revision = m->rev;
                    out->source = m->source;
                    const size_t idx = locale_index_from_code(m->code);
                    out->flags = locale_is_rtl(idx) ? BSX_LOCALE_FLAG_RTL : 0u;
                    strcpy_s(out->code, locale_code(idx));
                    strcpy_s(out->native_name, locale_native_name(idx));
                    strcpy_s(out->game_code, m->game_code.c_str());
                    strcpy_s(out->override_code, m->override_code.c_str());
                    return BSX_OK;
                },
                [](void* ctx) -> bsx_result { ++static_cast<MockLocale*>(ctx)->refreshes; return BSX_OK; },
                [](void*) -> uint32_t { return static_cast<uint32_t>(i18n_data::kLocaleCount); },
                [](void*, uint32_t idx, bsx_locale_info_v1* out) -> bsx_result {
                    if (!out || idx >= i18n_data::kLocaleCount) return BSX_E_ARGS;
                    out->flags = locale_is_rtl(idx) ? BSX_LOCALE_FLAG_RTL : 0u;
                    strcpy_s(out->code, locale_code(idx));
                    strcpy_s(out->native_name, locale_native_name(idx));
                    return BSX_OK;
                }
            };
            bsx_locale_control_service_v1 lctrl{
                sizeof(lctrl), BSX_LOCALE_CONTROL_VERSION, &ml,
                [](void* ctx, bsx_plugin*, const char* val, uint8_t persist, char* err, size_t cap) -> bsx_result {
                    auto* m = static_cast<MockLocale*>(ctx);
                    if (err && cap) err[0] = 0;
                    m->last_persist = persist;
                    if (!val || std::strcmp(val, "auto") == 0) {
                        m->override_code = "auto";
                        m->code = m->game_code;
                        m->source = BSX_LOCALE_SOURCE_GAME;
                    } else {
                        m->override_code = val;
                        m->code = val;
                        m->source = BSX_LOCALE_SOURCE_OVERRIDE;
                    }
                    ++m->rev;
                    return BSX_OK;
                }
            };
            static bsx_locale_service_v1* p_lsvc = &lsvc;
            static bsx_locale_control_service_v1* p_lctrl = &lctrl;
            bsx_interface lapi = api;
            lapi.get_service = [](const char* name) -> void* {
                if (std::strcmp(name, BSX_LOCALE_SERVICE_V1) == 0) return p_lsvc;
                if (std::strcmp(name, BSX_LOCALE_CONTROL_SERVICE_V1) == 0) return p_lctrl;
                return nullptr;
            };
            LocaleState ls;
            apply_startup_overlay_language_compat(lapi, "JPN", ls);
            CHECK(ls.active_code == "JPN" && ml.last_persist == 0 && ls.source == BSX_LOCALE_SOURCE_OVERRIDE);
            CHECK(sync_locale(lapi, ls, true) == false && ml.refreshes == 1);

            const auto lang_ini = std::filesystem::u8path(argv[1]) / "lang-compat.ini";
            std::filesystem::create_directories(lang_ini.parent_path());
            { std::ofstream out(lang_ini, std::ios::binary); out << "[Overlay]\nEnabled=1\nLanguage=JPN\n"; }
            std::string cfg_lang = "JPN";
            CHECK(apply_language_selection(lapi, lang_ini.u8string(), cfg_lang, "ARA", ls));
            CHECK(ls.active_code == "ARA" && ls.is_rtl && ml.last_persist == 1 && cfg_lang == "auto");
            {
                std::ifstream in(lang_ini, std::ios::binary);
                const std::string ini_txt((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                CHECK(ini_txt.find("Language=auto") != std::string::npos);
            }
            CHECK(apply_language_selection(lapi, lang_ini.u8string(), cfg_lang, "auto", ls));
            CHECK(ls.active_code == "GER" && ls.override_code == "auto" && ls.source == BSX_LOCALE_SOURCE_GAME);
            std::filesystem::remove(lang_ini);

            // UI @open_lang shortcut and @lang:KOR selection via record_ui/replay_ui.
            App lang_app;
            lang_app.structured_ui = true;
            lang_app.active_tab = 1;
            lang_app.locale = ls;
            WidgetsV1 lang_ui{
                [](const char*) {}, [] {}, [](const char*) { return true; },
                [](char*, size_t) { return false; },
                [](const char* lbl) { return label_id(lbl) == "##top_lang"; },
                [](const char*, bool*) { return false; },
                [](const char*, float*, float, float) { return false; },
                [](int) {}, [] {}
            };
            lang_ui.begin_child = [](const char*, float, float, bool) { return true; };
            lang_ui.end_child = [] {};
            lang_ui.selectable = [](const char* lbl, bool) { return label_id(lbl) == "##lang_opt_KOR"; };
            lang_ui.begin_combo = [](const char*, const char*) { return true; };
            lang_ui.end_combo = [] {};
            record_ui(lang_app);
            replay_ui(lang_app, lang_ui);
            CHECK(lang_app.active_tab == 2 && lang_app.selected_status_subtab == 3);
            lang_ui.button = [](const char*) { return false; };
            record_ui(lang_app);
            replay_ui(lang_app, lang_ui);
            CHECK(lang_app.locale.pending_override_code == "KOR");

            // 3. HUD dragged position stays pinned across live title translation.
            App hud_tr;
            bsx_lua_ui_panel_v5 hp{};
            hp.panel_id = 777;
            strcpy_s(hp.owner, "demo");
            strcpy_s(hp.title, "Combat HUD");
            hp.widget_count = 1;
            hp.widgets[0].kind = BSX_LUA_UI_HUD_CONFIG;
            hp.widgets[0].bool_value = 1;
            hp.widgets[0].float_value = 0.5f;
            hp.widgets[0].min_value = 20.0f;
            hp.widgets[0].max_value = 30.0f;
            hud_tr.model.script_panels = {hp};
            hud_tr.open = true;
            const WidgetsV1 noop_w{
                [](const char*) {}, [] {}, [](const char*) { return true; },
                [](char*, size_t) { return false; }, [](const char*) { return false; },
                [](const char*, bool*) { return false; }, [](const char*, float*, float, float) { return false; },
                [](int) {}, [] {}
            };
            draw_hud_panels(hud_tr, noop_w,
                [](const char*, float, float, float, float, float, bool, float* ox, float* oy) -> bool {
                    *ox = 310.0f; *oy = 145.0f; return true;
                }, [] {});
            strcpy_s(hud_tr.model.script_panels[0].title, "Kampf-HUD");
            static float seen_hx = 0.0f, seen_hy = 0.0f;
            draw_hud_panels(hud_tr, noop_w,
                [](const char*, float, float x, float y, float, float, bool, float* ox, float* oy) -> bool {
                    seen_hx = x; seen_hy = y; *ox = x; *oy = y; return true;
                }, [] {});
            CHECK(seen_hx == 310.0f && seen_hy == 145.0f);

            // 4. BSX.Lua.UI/5 overflow reader for TOOLTIP, COMBO, BEGIN_TABLE, TEXT, COLORED_TEXT.
            static const std::string kLongTip = std::string(140, 'A') + "\nSecond line of localized tooltip";
            static const std::string kLongText = std::string(150, 'B') + " tail";
            static const std::string kLongColored = std::string(150, 'C') + " tail";
            static const std::string kLongCombo = std::string(90, 'X') + '\0' + std::string(90, 'Y') + '\0' +
                std::string(90, 'Z') + '\0' + '\0';
            static const std::string kLongHeaders = std::string(95, 'H') + '\0' + std::string(95, 'I') + '\0' +
                std::string(95, 'J') + '\0' + '\0';
            static bsx_lua_ui_service_v5 ov_svc{
                sizeof(ov_svc), BSX_LUA_UI_V5_VERSION, nullptr,
                [](void*, bsx_lua_ui_panel_v5*, size_t) -> size_t { return 0; },
                [](void*, uint64_t, uint64_t, uint32_t, uint8_t, float, int32_t, const char*, const float*) -> int { return 1; },
                [](void*, uint64_t pid, uint64_t wid, uint32_t* ver, char* out, size_t cap, size_t* needed) -> int {
                    if (pid != 900) return 0;
                    std::string payload;
                    if (wid == 1) payload = kLongTip + '\0' + '\0';
                    else if (wid == 2) payload = kLongCombo;
                    else if (wid == 3) payload = kLongHeaders;
                    else if (wid == 4) payload = kLongText + '\0' + '\0';
                    else if (wid == 5) payload = kLongColored + '\0' + '\0';
                    else return 0;
                    if (ver) *ver = 7;
                    if (needed) *needed = payload.size();
                    if (!out || cap == 0) return 1;
                    if (cap < payload.size()) return 0;
                    std::memcpy(out, payload.data(), payload.size());
                    return 1;
                }
            };
            bsx_interface ov_api = api;
            ov_api.get_service = [](const char* n) -> void* {
                return std::strcmp(n, BSX_LUA_UI_SERVICE_V5) == 0 ? &ov_svc : nullptr;
            };
            App ov_app;
            ov_app.api = ov_api;
            ov_app.structured_ui = true;
            ov_app.active_tab = 1;
            ov_app.selected_mod_owner = "ov";
            ov_app.model.script_rows = {{"ov", "Overflow Mod", "on", true, false}};
            bsx_lua_ui_panel_v5 ovp{};
            ovp.panel_id = 900; strcpy_s(ovp.owner, "ov"); strcpy_s(ovp.title, "Ov");
            ovp.widget_count = 6;
            ovp.widgets[0].widget_id = 4; ovp.widgets[0].kind = BSX_LUA_UI_TEXT; ovp.widgets[0].list_count = 1; ovp.widgets[0].list_version = 7; strcpy_s(ovp.widgets[0].label, "short");
            ovp.widgets[1].widget_id = 1; ovp.widgets[1].kind = BSX_LUA_UI_TOOLTIP; ovp.widgets[1].list_count = 1; ovp.widgets[1].list_version = 7; strcpy_s(ovp.widgets[1].label, "short");
            ovp.widgets[2].widget_id = 5; ovp.widgets[2].kind = BSX_LUA_UI_COLORED_TEXT; ovp.widgets[2].list_count = 1; ovp.widgets[2].list_version = 7; strcpy_s(ovp.widgets[2].label, "short");
            ovp.widgets[3].widget_id = 2; ovp.widgets[3].kind = BSX_LUA_UI_COMBO; ovp.widgets[3].list_count = 3; ovp.widgets[3].list_version = 7; strcpy_s(ovp.widgets[3].label, "BigCombo");
            ovp.widgets[4].widget_id = 3; ovp.widgets[4].kind = BSX_LUA_UI_BEGIN_TABLE; ovp.widgets[4].int_value = 3; ovp.widgets[4].list_count = 3; ovp.widgets[4].list_version = 7; strcpy_s(ovp.widgets[4].label, "BigTbl");
            ovp.widgets[5].widget_id = 6; ovp.widgets[5].kind = BSX_LUA_UI_END_TABLE;
            ov_app.model.script_panels = {ovp};

            static std::vector<std::string> ov_texts, ov_colored, ov_cols;
            static std::string ov_combo_items;
            ov_texts.clear(); ov_colored.clear(); ov_cols.clear(); ov_combo_items.clear();
            WidgetsV1 ov_w = noop_w;
            ov_w.text = [](const char* t) { if (t) ov_texts.emplace_back(t); };
            ov_w.colored_text = [](const char* t, const float*) { if (t) ov_colored.emplace_back(t); };
            ov_w.combo = [](const char*, int*, const char* items) {
                if (items) {
                    size_t n = 0;
                    while (items[n] || items[n + 1]) ++n;
                    ov_combo_items.assign(items, n + 2);
                }
                return false;
            };
            ov_w.begin_child = [](const char*, float, float, bool) { return true; };
            ov_w.end_child = [] {};
            ov_w.selectable = [](const char*, bool) { return false; };
            ov_w.is_item_hovered = [] { return true; };
            ov_w.begin_tooltip = [] { return true; };
            ov_w.end_tooltip = [] {};
            ov_w.begin_table = [](const char*, int) { return true; };
            ov_w.end_table = [] {};
            ov_w.table_setup_column = [](const char* c) { if (c) ov_cols.emplace_back(c); };
            ov_w.table_headers_row = [] {};
            contents(ov_app, ov_w);
            CHECK(std::find(ov_texts.begin(), ov_texts.end(), kLongText) != ov_texts.end());
            CHECK(std::find(ov_texts.begin(), ov_texts.end(), kLongTip) != ov_texts.end());
            CHECK(std::find(ov_colored.begin(), ov_colored.end(), kLongColored) != ov_colored.end());
            CHECK(ov_combo_items == kLongCombo);
            CHECK(ov_cols.size() == 3 && ov_cols[0] == std::string(95, 'H') && ov_cols[2] == std::string(95, 'J'));

            // 5. Arabic contextual shaper + visual RTL BiDi unit tests.
            {
                const char* ascii = "Reload All##mods_reload_all";
                const auto fast = shape_imgui_label(ascii);
                CHECK(fast.owned.empty() && fast.c_str() == ascii);

                // Three Behs (U+0628 x3): initial (FE91), medial (FE92), final (FE90) -> visually reversed: FE90 FE92 FE91.
                const std::string three_beh = "\xD8\xA8\xD8\xA8\xD8\xA8";
                const auto shaped_beh = shape_imgui_text(three_beh.c_str());
                CHECK(std::string(shaped_beh.c_str()) == "\xEF\xBA\x90\xEF\xBA\x92\xEF\xBA\x91");

                // All 4 Lam-Alef ligatures (isolated and final after Beh) + tashkeel stripping.
                const std::string lam_alef_madda = "\xD9\x84\xD8\xA2";
                const std::string lam_alef_hamza_up = "\xD9\x84\xD8\xA3";
                const std::string lam_alef_hamza_dn = "\xD9\x84\xD8\xA5";
                const std::string lam_alef_plain = "\xD9\x84\xD9\x8E\xD8\xA7"; // Fatha between Lam & Alef stripped
                CHECK(std::string(shape_imgui_text(lam_alef_madda.c_str()).c_str()) == "\xEF\xBB\xB5");
                CHECK(std::string(shape_imgui_text(lam_alef_hamza_up.c_str()).c_str()) == "\xEF\xBB\xB7");
                CHECK(std::string(shape_imgui_text(lam_alef_hamza_dn.c_str()).c_str()) == "\xEF\xBB\xB9");
                CHECK(std::string(shape_imgui_text(lam_alef_plain.c_str()).c_str()) == "\xEF\xBB\xBB");
                const std::string beh_lam_alef = "\xD8\xA8\xD9\x84\xD8\xA7"; // Beh(ini FE91) + Lam-Alef(fin FEFC) -> visual FEFC FE91
                CHECK(std::string(shape_imgui_text(beh_lam_alef.c_str()).c_str()) == "\xEF\xBB\xBC\xEF\xBA\x91");

                // Mixed Arabic + LTR token + brackets + ImGui ### suffix preservation.
                const std::string ar_play = "\xD8\xAA\xD8\xB4\xD8\xBA\xD9\x8A\xD9\x84 (F10)###BSX status";
                const auto shaped_play = shape_imgui_label(ar_play.c_str());
                const std::string sp(shaped_play.c_str());
                CHECK(sp.find("(F10)") != std::string::npos);
                CHECK(sp.size() > 13 && sp.substr(sp.size() - 13) == "###BSX status");

                const std::string ar_svc = "BSX.Lua.Console/1 \xD8\xBA\xD9\x8A\xD8\xB1 \xD9\x85\xD8\xAA\xD8\xA7\xD8\xAD";
                const auto shaped_svc = shape_imgui_text(ar_svc.c_str());
                CHECK(std::string(shaped_svc.c_str()).rfind("BSX.Lua.Console/1 ", 0) == 0);

                // Double-NUL combo items shaping.
                const std::string nul_items = std::string("\xD9\x84\xD8\xA7") + '\0' + "OK" + '\0' + '\0';
                const auto shaped_nul = shape_imgui_items_nul(nul_items.data());
                CHECK(!shaped_nul.owned.empty());
                CHECK(std::string(shaped_nul.c_str()) == "\xEF\xBB\xBB");
                CHECK(std::string(shaped_nul.c_str() + 4) == "OK");
            }
        }
        const auto root = std::filesystem::u8path(argv[1]); std::filesystem::create_directories(root);
        const auto log = root / "tail.log";
        { std::ofstream out(log, std::ios::binary); out << "first\nsecond\n100% last\n"; }
        CHECK(log_tail(log, 2) == "second\n100% last\n");
        CHECK(log_tail(log, 1) == "100% last\n");
        { std::ofstream out(log, std::ios::binary); out << std::string(300000, 'x') << "\nlast"; }
        CHECK(log_tail(log, 200) == "last");
        CHECK(log_tail(root / "absent.log", 200) == "bsx.log unavailable");
        std::cout << "PASS overlay: queue witnesses, FRAME UI snapshot/replay, config, status model, service boundaries, bounded log tail\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
