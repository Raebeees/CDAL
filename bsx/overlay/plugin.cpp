// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "overlay.hpp"
#include <cdal/cdal.h>
#include <cstdio>
#include <cstring>

namespace bsx::overlay {
App* app = nullptr;
namespace {
bool deferred_refresh = false;
int capture_native_fault(EXCEPTION_POINTERS* ep, NativeFaultInfo* out) noexcept {
    if (out) {
        *out = NativeFaultInfo{};
        if (ep && ep->ExceptionRecord) {
            out->code = ep->ExceptionRecord->ExceptionCode;
            out->address = reinterpret_cast<uintptr_t>(ep->ExceptionRecord->ExceptionAddress);
            HMODULE mod = nullptr;
            if (out->address &&
                GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                       GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                   reinterpret_cast<LPCSTR>(out->address), &mod) &&
                mod) {
                out->rva = out->address - reinterpret_cast<uintptr_t>(mod);
                char path[MAX_PATH]{};
                const DWORD len = GetModuleFileNameA(mod, path, MAX_PATH);
                if (len > 0 && len < MAX_PATH) {
                    const char* slash = std::strrchr(path, '\\');
                    const char* fwd = std::strrchr(path, '/');
                    const char* sep = (slash && (!fwd || slash > fwd)) ? slash : fwd;
                    const char* base = sep ? (sep + 1) : path;
                    std::snprintf(out->module, sizeof out->module, "%s", base);
                }
            }
        }
    }
    return EXCEPTION_EXECUTE_HANDLER;
}
}
void App::log(const char* text) { api.log(api.self, BSX_LOG_INFO, text); }
void App::disable(const char* reason) {
    startup.cancel();
    open = false;
    play_through = false;
    solo_show_main = false;
    deferred_refresh = false;
    if (!off.exchange(true)) {
        api.log(api.self, BSX_LOG_ERROR, reason);
        api.set_status(api.self, reason);
    }
}
bool guarded(void (*fn)(void*), void* context, NativeFaultInfo* out_fault) noexcept {
    __try { fn(context); return true; }
    __except (capture_native_fault(GetExceptionInformation(), out_fault)) { return false; }
}
bool guarded(void (*fn)(void*), void* context) noexcept {
    return guarded(fn, context, nullptr);
}
void App::frame() {
    // FRAME must never wait for discovery, a driver call or a renderer lock.
    if (off) return;
    const auto thread = GetCurrentThreadId(); DWORD unbound = 0;
    frame_thread.compare_exchange_strong(unbound, thread);
    if (frame_thread.load() != thread) return;
    // Count game FRAMEs even when UI work skips a busy renderer. Otherwise a
    // busy renderer itself would create a false presents/FRAME > 1 signal.
    if (++game_frames == 1) startup.first_frame(Startup::Clock::now());
    creation.frame();
    if (!startup.ready()) return; // observation only while discovery is pending
    std::unique_lock<std::recursive_mutex> lock(mutex, std::try_to_lock);
    if (!lock || off) return;
    if (!locale.pending_override_code.empty()) {
        const std::string chosen = std::move(locale.pending_override_code);
        locale.pending_override_code.clear();
        (void)apply_language_selection(api, overlay_ini_path, config.language, chosen, locale);
        force_refresh.store(true, std::memory_order_release);
    }
    const bool want_locale_refresh = force_locale_refresh.exchange(false, std::memory_order_acq_rel);
    if (sync_locale(api, locale, want_locale_refresh)) {
        force_refresh.store(true, std::memory_order_release);
    }
    const size_t lang_idx = locale.display_index;
    bool submitted_to_lua = false;
    if (!pending.empty()) {
        console_notice = submit(api, pending.c_str()) ? "" : tr(lang_idx, StrId::NoticeConsoleUnavail);
        pending.clear();
        submitted_to_lua = true;
    }
    if (!pending_commands.empty()) {
        size_t sent = 0;
        while (sent < pending_commands.size()) {
            if (!submit(api, pending_commands[sent].c_str())) {
                console_notice = tr(lang_idx, StrId::NoticeConsoleUnavail);
                break;
            }
            ++sent;
        }
        if (sent > 0) {
            pending_commands.erase(pending_commands.begin(), pending_commands.begin() + static_cast<std::ptrdiff_t>(sent));
            submitted_to_lua = true;
        }
    }
    if (!pending_ui.empty()) {
        for (const auto& act : pending_ui)
            submit_ui_action_v3(api, act.panel_id, act.widget_id, act.kind, act.bool_value,
                                act.float_value, act.int_value, act.text_value.c_str(), act.color);
        pending_ui.clear();
        submitted_to_lua = true;
    }
    if (!pending_approvals.empty()) {
        for (const auto& folder : pending_approvals) {
            (void)approve_script_changes(api, folder, approval_notice, lang_idx);
        }
        pending_approvals.clear();
        submitted_to_lua = true;
    }
    if (!pending_cap_approvals.empty()) {
        for (const auto& [folder, mask] : pending_cap_approvals) {
            (void)approve_script_with_caps(api, folder, mask, approval_notice, lang_idx);
        }
        pending_cap_approvals.clear();
        submitted_to_lua = true;
    }
    if (!pending_conflicts.empty()) {
        for (const auto& ca : pending_conflicts) {
            if (ca.clear) (void)clear_hook_overrides(api, conflict_notice, lang_idx);
            else (void)set_hook_override(api, ca.channel, ca.script_id,
                                         ca.has_priority, ca.priority, ca.has_muted, ca.muted, conflict_notice, lang_idx);
        }
        pending_conflicts.clear();
        submitted_to_lua = true;
    }
    if (!pending_settings.empty()) {
        bool all_ok = true;
        for (const auto& edit : pending_settings) {
            if (!save_script_setting(api, edit.folder, edit.section, edit.key, edit.value)) {
                all_ok = false;
            }
        }
        const std::string saved_folder = pending_settings.front().folder;
        pending_settings.clear();
        if (all_ok) {
            if (pending_settings_reload && !saved_folder.empty()) {
                pending_commands.push_back(":reload " + saved_folder);
                settings_notice = tr(lang_idx, StrId::NoticeSettingsSavedReload);
            } else {
                settings_notice = tr(lang_idx, StrId::NoticeSettingsSaved);
            }
        } else {
            settings_notice = tr(lang_idx, StrId::NoticeSettingsSaveFailed);
        }
        pending_settings_reload = false;
        settings_refresh_requested = true;
        deferred_refresh = true;
    }
    if (!pending_toggle_key_name.empty()) {
        const std::string key_name = std::move(pending_toggle_key_name);
        pending_toggle_key_name.clear();
        const unsigned new_vk = toggle_key(key_name);
        const std::string canonical = toggle_key_name(new_vk);
        if (new_vk == config.toggle_key) {
            const bool saved = save_overlay_toggle_key(overlay_ini_path, canonical);
            toggle_key_notice = tr_fmt(lang_idx, saved ? StrId::OverlayToggleSet : StrId::OverlayToggleActiveSkip,
                                       {{"key", canonical}});
        } else {
            const auto* hotkeys = api.get_service
                ? static_cast<const bsx_hotkeys_service_v1*>(api.get_service(BSX_HOTKEYS_SERVICE))
                : nullptr;
            if (hotkeys && hotkeys->struct_size >= sizeof(*hotkeys) && hotkeys->api_version == 1 &&
                hotkeys->register_key && hotkeys->remove) {
                uint64_t next_reg = 0;
                if (hotkeys->register_key(api.self, new_vk, 0, toggle_callback, nullptr,
                                          "overlay toggle", &next_reg) == BSX_OK) {
                    if (toggle_registration) hotkeys->remove(api.self, toggle_registration);
                    toggle_registration = next_reg;
                    config.toggle_key = new_vk;
                    const bool saved = save_overlay_toggle_key(overlay_ini_path, canonical);
                    toggle_key_notice = tr_fmt(lang_idx, saved ? StrId::OverlayToggleSet : StrId::OverlayToggleActiveFail,
                                               {{"key", canonical}});
                } else {
                    toggle_key_notice = tr_fmt(lang_idx, StrId::OverlayToggleRegFail, {{"key", canonical}});
                }
            } else {
                toggle_key_notice = tr(lang_idx, StrId::OverlayToggleHotkeysUnavail);
            }
        }
        force_refresh.store(true, std::memory_order_release);
    }
    if (pending_keep_visible_save.exchange(false, std::memory_order_acq_rel)) {
        (void)save_overlay_ini_key(overlay_ini_path, "KeepVisible",
                                   keep_visible.load(std::memory_order_relaxed) ? "1" : "0");
    }
    if (pending_pinned_alpha_save.exchange(false, std::memory_order_acq_rel)) {
        (void)save_overlay_ini_key(overlay_ini_path, "PinnedAlpha",
                                   std::to_string(std::clamp(config.pinned_alpha, 20, 100)));
    }
    if (settings_refresh_requested && !settings_folder.empty()) {
        settings_rows = list_script_settings(api, settings_folder);
        settings_inputs.clear();
        for (const auto& r : settings_rows) {
            std::array<char, 192> buf{};
            const auto n = (std::min)(r.value.size(), buf.size() - 1);
            if (n) std::memcpy(buf.data(), r.value.data(), n);
            settings_inputs[r.section + "\n" + r.key] = buf;
        }
        settings_refresh_requested = false;
    }
    const auto now = std::chrono::steady_clock::now();
    has_draws.store(has_active_draws(api), std::memory_order_relaxed);
    if (now - toasts_refreshed >= std::chrono::milliseconds(33)) {
        model.toasts = snapshot_toasts(api);
        toasts_refreshed = now;
        has_toasts.store(!model.toasts.empty(), std::memory_order_relaxed);
    }
    if (hud_positions_dirty && !hud_ini_path.empty() &&
        (now - hud_positions_saved) >= std::chrono::seconds(1)) {
        const auto copy = hud_positions;
        hud_positions_dirty = false;
        hud_positions_saved = now;
        (void)save_hud_positions(hud_ini_path, copy);
    }
    const bool is_open = open.load(std::memory_order_relaxed);
    const auto interval = (is_open || has_hud.load(std::memory_order_relaxed))
        ? std::chrono::milliseconds(250) : std::chrono::milliseconds(1000);
    if (submitted_to_lua) {
        // BSX.Overlay runs FRAME before BSX.Lua; skip snapshot on this submission
        // frame so local optimistic UI state holds until BSX.Lua processes the queue,
        // then force an immediate refresh on the very next frame.
        deferred_refresh = true;
    } else if (const bool need_refresh = (deferred_refresh | force_refresh.exchange(false, std::memory_order_acq_rel));
               need_refresh || (now - refreshed >= interval)) {
        deferred_refresh = false;
        auto next_model = snapshot(api, config, cdal_library_version(), cdal_build_name(), is_open, lang_idx);
        if (!is_open) {
            next_model.plugins = std::move(model.plugins);
            next_model.scripts = std::move(model.scripts);
            next_model.script_rows = std::move(model.script_rows);
            next_model.output = std::move(model.output);
            next_model.console_available = model.console_available;
            next_model.log = std::move(model.log);
            next_model.pending_approvals = std::move(model.pending_approvals);
            next_model.pending_approvals_v2 = std::move(model.pending_approvals_v2);
            next_model.conflicts_available = model.conflicts_available;
            next_model.conflict_channels = std::move(model.conflict_channels);
        } else {
            std::vector<std::pair<uint64_t, uint64_t>> live_listboxes;
            for (const auto& sp : next_model.script_panels) {
                const uint32_t wc = (std::min)(sp.widget_count, uint32_t(BSX_LUA_UI_V5_MAX_WIDGETS));
                for (uint32_t wi = 0; wi < wc; ++wi) {
                    const auto& w = sp.widgets[wi];
                    if (w.kind != BSX_LUA_UI_LISTBOX) continue;
                    const auto key = std::make_pair(sp.panel_id, w.widget_id);
                    live_listboxes.push_back(key);
                    auto it = listbox_cache.find(key);
                    if (it == listbox_cache.end() || it->second.version != w.list_version) {
                        ListBoxCache next;
                        if (copy_listbox_items(api, sp.panel_id, w.widget_id, next.version, next.items, next.categories)) {
                            listbox_cache[key] = std::move(next);
                            auto cit = listbox_cat_idx.find(key);
                            if (cit != listbox_cat_idx.end() &&
                                cit->second > static_cast<int>(listbox_cache[key].categories.size())) {
                                cit->second = 0;
                            }
                        }
                    }
                }
            }
            auto prune_map = [&](auto& mp) {
                for (auto it = mp.begin(); it != mp.end();) {
                    if (std::find(live_listboxes.begin(), live_listboxes.end(), it->first) == live_listboxes.end())
                        it = mp.erase(it);
                    else ++it;
                }
            };
            prune_map(listbox_cache);
            prune_map(listbox_filters);
            prune_map(listbox_cat_idx);
        }
        // Sync BSX.Lua.UI/5 overflow text/item buffers for tooltips, combos, tables, and long text
        // across all live panels (including HUD panels rendered while the main overlay is closed).
        {
            std::vector<std::pair<uint64_t, uint64_t>> live_overflows;
            std::vector<uint64_t> live_panel_ids;
            for (const auto& sp : next_model.script_panels) {
                live_panel_ids.push_back(sp.panel_id);
                const uint32_t wc = (std::min)(sp.widget_count, uint32_t(BSX_LUA_UI_V5_MAX_WIDGETS));
                for (uint32_t wi = 0; wi < wc; ++wi) {
                    const auto& w = sp.widgets[wi];
                    if (w.list_count == 0) continue;
                    if (w.kind != BSX_LUA_UI_TOOLTIP && w.kind != BSX_LUA_UI_COMBO &&
                        w.kind != BSX_LUA_UI_BEGIN_TABLE && w.kind != BSX_LUA_UI_TEXT &&
                        w.kind != BSX_LUA_UI_COLORED_TEXT) {
                        continue;
                    }
                    const auto key = std::make_pair(sp.panel_id, w.widget_id);
                    live_overflows.push_back(key);
                    auto it = widget_overflow_cache.find(key);
                    if (it == widget_overflow_cache.end() || it->second.version != w.list_version) {
                        OverflowTextCache next;
                        if (copy_widget_overflow_raw(api, sp.panel_id, w.widget_id, next.version, next.raw_nul)) {
                            widget_overflow_cache[key] = std::move(next);
                        }
                    }
                }
            }
            for (auto it = widget_overflow_cache.begin(); it != widget_overflow_cache.end();) {
                if (std::find(live_overflows.begin(), live_overflows.end(), it->first) == live_overflows.end())
                    it = widget_overflow_cache.erase(it);
                else ++it;
            }
            for (auto it = hud_panel_keys.begin(); it != hud_panel_keys.end();) {
                if (std::find(live_panel_ids.begin(), live_panel_ids.end(), it->first) == live_panel_ids.end())
                    it = hud_panel_keys.erase(it);
                else ++it;
            }
        }
        model = std::move(next_model);
        refreshed = now;
        has_hud.store(model_has_hud(model), std::memory_order_relaxed);
        has_pinned_hud.store(model_has_pinned_hud(model), std::memory_order_relaxed);
        has_solo_hud.store(model_has_solo_hud(model), std::memory_order_relaxed);
        has_toasts.store(!model.toasts.empty(), std::memory_order_relaxed);
        has_draws.store(!model.draws.empty(), std::memory_order_relaxed);
    }
    model.native_panels = native_ui.snapshot();
    if (!api.defer || !api.self) native_ui.dispatch_pending();
    if (reshade) record_ui(*this);
    else renderer_frame(*this);
}
void frame_callback(uint32_t type, const void*, void*) {
    if (type != BSX_EVENT_FRAME || !app || app->off) return;
    const auto call = [](void* p) { static_cast<App*>(p)->frame(); };
    try {
        NativeFaultInfo fault{};
        if (!guarded(call, app, &fault)) {
            char msg[192]{};
            if (fault.code != 0) {
                std::snprintf(msg, sizeof msg,
                              "off: overlay FRAME native fault (code=0x%08lX mod=%s rva=0x%llX)",
                              static_cast<unsigned long>(fault.code),
                              fault.module[0] ? fault.module : "unknown",
                              static_cast<unsigned long long>(fault.rva));
            } else {
                std::snprintf(msg, sizeof msg, "off: overlay FRAME native fault");
            }
            app->disable(msg);
        }
    } catch (...) { app->disable("off: overlay FRAME exception"); }
}
void toggle_callback(uint32_t, const void*, void*) {
    if (!app) return;
    ++app->toggle_matches;
    if (app->off || !app->startup.ready()) { ++app->toggle_ignored; return; }
    if (!app->open.load(std::memory_order_relaxed)) {
        app->play_through = false;
        app->solo_show_main = false;
        app->open = true;
        app->force_refresh.store(true, std::memory_order_release);
        app->force_locale_refresh.store(true, std::memory_order_release);
    } else if (app->keep_visible.load(std::memory_order_relaxed)) {
        const bool next_play = !app->play_through.load(std::memory_order_relaxed);
        app->play_through = next_play;
        if (!next_play) {
            app->force_refresh.store(true, std::memory_order_release);
            app->force_locale_refresh.store(true, std::memory_order_release);
        } else {
            app->capturing_hotkey = false;
            app->capture_is_overlay_toggle = false;
        }
    } else {
        app->open = false;
        app->play_through = false;
        app->solo_show_main = false;
    }
    app->clear_input = true;
}
void key_reset_callback(uint32_t, const void* data, void*) {
    if (app) ++app->key_events;
    const auto* key = static_cast<const bsx_key_event*>(data);
    if (!app || !key || key->struct_size < sizeof(*key)) return;
    if (!key->virtual_key && (key->flags & BSX_KEY_RESET)) {
        ++app->key_resets;
        app->open = false;
        app->play_through = false;
        app->solo_show_main = false;
        app->clear_input = true;
        return;
    }
    if (key->virtual_key == app->config.toggle_key && key->down == 1 && key->repeat == 0 &&
        key->modifiers == BSX_KEY_MOD_SHIFT && !(key->flags & (BSX_KEY_RESET | BSX_KEY_GAMEPAD))) {
        if (app->off || !app->startup.ready() || app->capturing_hotkey) return;
        if (!app->open.load(std::memory_order_relaxed)) {
            app->keep_visible = true;
            app->play_through = false;
            app->solo_show_main = false;
            app->open = true;
            app->force_refresh.store(true, std::memory_order_release);
            app->force_locale_refresh.store(true, std::memory_order_release);
            app->pending_keep_visible_save = true;
        } else if (!app->keep_visible.load(std::memory_order_relaxed)) {
            app->keep_visible = true;
            app->play_through = true;
            app->capturing_hotkey = false;
            app->capture_is_overlay_toggle = false;
            app->pending_keep_visible_save = true;
        } else {
            app->open = false;
            app->play_through = false;
            app->solo_show_main = false;
            app->capturing_hotkey = false;
            app->capture_is_overlay_toggle = false;
        }
        app->clear_input = true;
    }
}
namespace {
// Capture swap-chain creation before the normal plugin delay when supported.
const bsx_plugin_info info{sizeof(bsx_plugin_info), BSX_API_VERSION, "BSX.Overlay", "0.7.2", "Ratty123",
    nullptr, 0, nullptr, nullptr, BSX_PLUGIN_EARLY, 3};
}
}
extern "C" BSX_EXPORT const bsx_plugin_info* bsx_plugin_query() { return &bsx::overlay::info; }
extern "C" BSX_EXPORT int bsx_plugin_load(const bsx_interface* api) {
    using namespace bsx::overlay;
    if (!api || api->struct_size < sizeof(*api) || api->api_version < 3 || !api->subscribe || !api->unsubscribe ||
        !api->log || !api->get_service || !api->set_status || !api->plugin_dir_utf8) return 0;
    if (app) return !app->off;
    static bool disabled = false;
    if (disabled) return 1;
    try {
        // The loader already read this per-plugin INI snapshot. Check it before
        // allocating App or starting *any* worker/subscription/graphics hook.
        if (!api->config_int || api->config_int(api->self, "Overlay", "Enabled", 0) != 1) {
            disabled = true;
            api->log(api->self, BSX_LOG_INFO,
                "off: experimental overlay disabled; to opt in set [Overlay] Enabled=1 in BSX/plugins/BSX.Overlay.dll.ini and restart; two crashes reported with Steam overlay present.");
            return 1;
        }
        // After the opt-in read, copy and schedule only: no module lookup, window,
        // DXGI/D3D, hook installation, wait or join on the plugin-load thread.
        // BSX retains loaded/failed plugins; the worker pins before adding hooks.
        app = new App; app->api = *api;
        deferred_refresh = false;
        app->hud_ini_path = (std::filesystem::u8path(api->plugin_dir_utf8) / "BSX.Overlay.hud.ini").u8string();
        app->overlay_ini_path = (std::filesystem::u8path(api->plugin_dir_utf8) / "BSX.Overlay.dll.ini").u8string();
        app->hud_positions = load_hud_positions(app->hud_ini_path);
        app->init_native_ui();
        if (api->register_service) {
            (void)api->register_service(api->self, BSX_OVERLAY_UI_SERVICE_V1, app->native_ui.service());
            static bsx_overlay_state_service_v1 state_srv{
                sizeof state_srv, BSX_OVERLAY_STATE_VERSION, nullptr,
                [](void* ctx) -> uint8_t {
                    auto* a = static_cast<App*>(ctx);
                    return (a && !a->off && a->is_interactive()) ? 1 : 0;
                }
            };
            state_srv.context = app;
            (void)api->register_service(api->self, BSX_OVERLAY_STATE_SERVICE_V1, &state_srv);
            static bsx_overlay_state_service_v2 state_srv2{
                sizeof state_srv2, BSX_OVERLAY_STATE_V2_VERSION, nullptr,
                [](void* ctx) -> uint8_t {
                    auto* a = static_cast<App*>(ctx);
                    return (a && !a->off && a->is_interactive()) ? 1 : 0;
                },
                [](void* ctx) -> uint8_t {
                    auto* a = static_cast<App*>(ctx);
                    return (a && !a->off && a->is_interactive() && a->ui_hovered.load(std::memory_order_relaxed)) ? 1 : 0;
                },
                [](void* ctx, float* out_x, float* out_y, uint8_t* out_buttons) {
                    auto* a = static_cast<App*>(ctx);
                    if (!a || a->off || !a->is_interactive()) {
                        if (out_x) *out_x = 0.0f;
                        if (out_y) *out_y = 0.0f;
                        if (out_buttons) *out_buttons = 0;
                        return;
                    }
                    if (out_x) *out_x = a->mouse_x.load(std::memory_order_relaxed);
                    if (out_y) *out_y = a->mouse_y.load(std::memory_order_relaxed);
                    if (out_buttons) *out_buttons = a->mouse_buttons.load(std::memory_order_relaxed);
                }
            };
            state_srv2.context = app;
            (void)api->register_service(api->self, BSX_OVERLAY_STATE_SERVICE_V2, &state_srv2);
        }
        return start_async(*app) ? 1 : 0;
    } catch (...) {
        if (app) { app->off = true; app->startup.cancel(); }
        return 0;
    }
}
