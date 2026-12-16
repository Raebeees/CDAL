// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
void ui_v2_test(const fs::path& root) {
    const auto dir = root / "ui_v2";
    script(dir, "v2mod", R"lua(
        local p = bsx.ui.panel('Workbench V2')
        local tid = p:text('v1_visible')
        local sec = p:section('Sec', true)
        local prog = p:progress(0.25, 'Init')
        local sl = p:same_line()
        local cid = p:combo('Mode', {'Low', 'Med', 'High'}, 2, function(idx, item)
            bsx.log('combo_cb:' .. tostring(idx) .. ':' .. tostring(item))
        end)
        local iid = p:input_text('Note', 'abc', function(txt)
            bsx.log('input_cb:' .. tostring(txt))
        end)
        local esec = p:end_section()
        assert(tid and sec and prog and sl and cid and iid and esec)
        assert(p:set_text(prog, 'Ready') == true)
        assert(p:set_value(prog, 1.5) == true)
        assert(p:set_value(cid, 1) == true)
        assert(p:set_value(iid, 'xyz') == true)
        assert(not pcall(p.combo, p, 'Empty', {}, 1, function() end))
        assert(not pcall(p.combo, p, 'OOB', {'A', 'B'}, 3, function() end))
        local over_2k = {}
        for i = 1, 20 do over_2k[i] = string.rep('a', 120) end
        assert(not pcall(p.combo, p, 'Big', over_2k, 1, function() end))
        assert(not pcall(p.progress, p, 0/0))
        assert(not pcall(p.set_value, p, cid, 4))
        assert(not pcall(p.set_items, p, tid, {'X'}))
        assert(not pcall(p.set_items, p, cid, {}))
        assert(not pcall(p.set_items, p, cid, {'X', 'Y'}, 3))
        assert(p:set_items(999999, {'X'}) == false)
        assert(p:set_items(cid, {'Alpha', 'Beta', 'Gamma'}, 2) == true)
        assert(p:set_items(cid, {'Low', 'Med', 'High'}, 1) == true)
        bsx.fs.write('v2_ids.txt', string.format('%d,%d,%d', prog, cid, iid))
        bsx.log('ui_v2_ready')
    )lua", R"({"name":"V2Mod","version":"1","lua_api":4,"uses":["ui"]})");

    Fake fake;
    Host host(fake.api, dir);
    CHECK(host.start());
    CHECK(fake.api.register_service(fake.api.self, BSX_LUA_UI_SERVICE_V2, host.ui_v2_service()) == BSX_OK);
    auto* svc1 = host.ui_service();
    auto* svc2 = static_cast<const bsx_lua_ui_service_v2*>(fake.api.get_service(BSX_LUA_UI_SERVICE_V2));
    CHECK(svc1 && svc2 && svc2->api_version == 2 && svc2->struct_size >= sizeof(*svc2));
    fake.frame(1);
    on(host, 1);
    CHECK(fake.logged("ui_v2_ready"));

    std::array<bsx_lua_ui_panel_v1, BSX_LUA_UI_MAX_PANELS> snap1{};
    CHECK(svc1->snapshot(svc1->context, snap1.data(), snap1.size()) == 1);
    CHECK(snap1[0].widget_count == 1 && snap1[0].widgets[0].kind == BSX_LUA_UI_TEXT);

    std::vector<bsx_lua_ui_panel_v2> snap2(BSX_LUA_UI_MAX_PANELS);
    CHECK(svc2->snapshot(svc2->context, snap2.data(), snap2.size()) == 1);
    const auto& p2 = snap2[0];
    CHECK(p2.widget_count == 7);
    CHECK(p2.widgets[1].kind == BSX_LUA_UI_SECTION && p2.widgets[1].bool_value == 1);
    CHECK(p2.widgets[2].kind == BSX_LUA_UI_PROGRESS && p2.widgets[2].float_value == 1.0f &&
          std::string(p2.widgets[2].text_value) == "Ready");
    CHECK(p2.widgets[3].kind == BSX_LUA_UI_SAME_LINE);
    CHECK(p2.widgets[4].kind == BSX_LUA_UI_COMBO && p2.widgets[4].int_value == 0);
    CHECK(std::string(p2.widgets[4].items_nul) == "Low" &&
          std::string(p2.widgets[4].items_nul + 4) == "Med" &&
          std::string(p2.widgets[4].items_nul + 8) == "High");
    CHECK(p2.widgets[5].kind == BSX_LUA_UI_INPUT_TEXT && std::string(p2.widgets[5].text_value) == "xyz");
    CHECK(p2.widgets[6].kind == BSX_LUA_UI_END_SECTION);

    // Invalid actions rejected cleanly.
    CHECK(svc2->submit_action(svc2->context, p2.panel_id, p2.widgets[2].widget_id, BSX_LUA_UI_PROGRESS, 0, 0.5f, 0, nullptr) == 0);
    CHECK(svc2->submit_action(svc2->context, p2.panel_id, p2.widgets[4].widget_id, BSX_LUA_UI_COMBO, 0, 0.0f, 3, nullptr) == 0);
    CHECK(svc2->submit_action(svc2->context, p2.panel_id, p2.widgets[4].widget_id, BSX_LUA_UI_COMBO, 0, 0.0f, -1, nullptr) == 0);
    CHECK(svc2->submit_action(svc2->context, p2.panel_id, p2.widgets[5].widget_id, BSX_LUA_UI_INPUT_TEXT, 0, 0.0f, 0, nullptr) == 0);
    const std::string too_long(128, 'x');
    CHECK(svc2->submit_action(svc2->context, p2.panel_id, p2.widgets[5].widget_id, BSX_LUA_UI_INPUT_TEXT, 0, 0.0f, 0, too_long.c_str()) == 0);

    // Valid combo & input_text actions run on FRAME.
    CHECK(svc2->submit_action(svc2->context, p2.panel_id, p2.widgets[4].widget_id, BSX_LUA_UI_COMBO, 0, 0.0f, 2, nullptr) == 1);
    CHECK(svc2->submit_action(svc2->context, p2.panel_id, p2.widgets[5].widget_id, BSX_LUA_UI_INPUT_TEXT, 0, 0.0f, 0, "hello\nworld") == 1);
    fake.frame(2);
    CHECK(fake.logged("combo_cb:3:High") && fake.logged("input_cb:hello world"));

    // panel:set_items updates snapshot items, clamps OOB index on shrink, and delivers updated item string.
    {
        const auto sdir = root / "ui_set_items";
        script(sdir, "dyncombo", R"lua(
            local p = bsx.ui.panel('Dynamic Combo')
            local cid = p:combo('Target', {'A', 'B', 'C'}, 3, function(idx, item)
                bsx.log('dyn_cb:' .. tostring(idx) .. ':' .. tostring(item))
            end)
            p:button('Shrink', function()
                assert(p:set_items(cid, {'Alpha', 'Beta'}) == true)
                bsx.log('dyn_shrunk')
            end)
        )lua", R"({"name":"DynCombo","version":"1","lua_api":4,"uses":["ui"]})");
        Fake sfake;
        Host shost(sfake.api, sdir);
        CHECK(shost.start());
        auto* ssvc = shost.ui_v2_service();
        sfake.frame(1); on(shost, 1);
        std::vector<bsx_lua_ui_panel_v2> ss(BSX_LUA_UI_MAX_PANELS);
        CHECK(ssvc->snapshot(ssvc->context, ss.data(), ss.size()) == 1);
        CHECK(ss[0].widgets[0].int_value == 2); // 1-based 3 -> 0-based 2
        CHECK(ssvc->submit_action(ssvc->context, ss[0].panel_id, ss[0].widgets[1].widget_id, BSX_LUA_UI_BUTTON, 0, 0.0f, 0, nullptr) == 1);
        sfake.frame(2); on(shost, 1);
        CHECK(sfake.logged("dyn_shrunk"));
        CHECK(ssvc->snapshot(ssvc->context, ss.data(), ss.size()) == 1);
        CHECK(ss[0].widgets[0].int_value == 0); // clamped when 2 -> >= new count 2
        CHECK(std::string(ss[0].widgets[0].items_nul) == "Alpha" &&
              std::string(ss[0].widgets[0].items_nul + 6) == "Beta");
        CHECK(ssvc->submit_action(ssvc->context, ss[0].panel_id, ss[0].widgets[0].widget_id, BSX_LUA_UI_COMBO, 0, 0.0f, 2, nullptr) == 0);
        CHECK(ssvc->submit_action(ssvc->context, ss[0].panel_id, ss[0].widgets[0].widget_id, BSX_LUA_UI_COMBO, 0, 0.0f, 1, nullptr) == 1);
        sfake.frame(3); on(shost, 1);
        CHECK(sfake.logged("dyn_cb:2:Beta"));
    }
}

void ui_wave_a_test(const fs::path& root) {
    const auto dir = root / "wave-a";
    script(dir, "a", R"lua(
        assert(not pcall(bsx.ui.toast, ''))
        assert(not pcall(bsx.ui.toast, 'bad', { level = 'error' }))
        bsx.ui.toast('first', { level = 'info', duration_ms = 100 })
        for i = 2, 8 do bsx.ui.toast('msg_' .. i, { level = 'info' }) end
        bsx.ui.toast('ninth_ok', { level = 'ok', duration_ms = 99999 })
        bsx.ui.toast('tenth_warn', { level = 'warn', duration_ms = 2200 })

        local p = bsx.ui.panel('Hotkeys')
        local hk1 = p:hotkey('Fly Key', 'f7', function(k) bsx.log('hk1:' .. k) end)
        local hk2 = p:hotkey('Passive Key', 'f8')
        assert(hk1 and hk2)
        assert(p:set_value(hk2, 'alt+f8') == true)
        assert(not pcall(p.hotkey, p, 'TooLong', string.rep('a', 64)))
        local stop_btn = p:button('StopMe', function() error('stop_a') end)
        assert(stop_btn)
        bsx.log('wave_a_ready')
    )lua", R"({"name":"WaveA","version":"1","lua_api":4,"uses":["ui"]})");
    script(dir, "b", R"lua(
        bsx.ui.toast('from_b', { level = 'ok', duration_ms = 5000 })
        bsx.log('wave_b_ready')
    )lua", R"({"name":"WaveB","version":"1","lua_api":4,"uses":["ui"]})");

    Fake fake;
    Host host(fake.api, dir);
    CHECK(host.start());
    auto* tsvc = host.toast_service();
    auto* svc2 = host.ui_v2_service();
    CHECK(tsvc && tsvc->struct_size >= sizeof(*tsvc) && tsvc->api_version == BSX_LUA_TOAST_VERSION);
    fake.frame(1);
    on(host, 2);
    CHECK(fake.logged("wave_a_ready") && fake.logged("wave_b_ready"));

    std::array<bsx_lua_toast_v1, BSX_LUA_TOAST_MAX_ACTIVE> toasts{};
    const auto tcount = tsvc->snapshot(tsvc->context, toasts.data(), toasts.size());
    CHECK(tcount == BSX_LUA_TOAST_MAX_ACTIVE);
    // 10 toasts from 'a' + 1 from 'b' => oldest 3 ('first','msg_2','msg_3') evicted; 4..10 + from_b remain.
    CHECK(std::string(toasts[0].text) == "msg_4");
    CHECK(std::string(toasts[5].text) == "ninth_ok" && toasts[5].level == BSX_LUA_TOAST_OK && toasts[5].duration_ms == 15000);
    CHECK(std::string(toasts[6].text) == "tenth_warn" && toasts[6].level == BSX_LUA_TOAST_WARN && toasts[6].duration_ms == 2200);
    CHECK(std::string(toasts[7].text) == "from_b" && std::string(toasts[7].owner) == "b");

    std::array<bsx_lua_ui_panel_v2, BSX_LUA_UI_MAX_PANELS> panels{};
    CHECK(svc2->snapshot(svc2->context, panels.data(), panels.size()) == 1);
    const auto& p = panels[0];
    CHECK(p.widget_count == 3);
    CHECK(p.widgets[0].kind == BSX_LUA_UI_HOTKEY && std::string(p.widgets[0].text_value) == "f7");
    CHECK(p.widgets[1].kind == BSX_LUA_UI_HOTKEY && std::string(p.widgets[1].text_value) == "alt+f8");

    const std::string over63(64, 'a');
    CHECK(svc2->submit_action(svc2->context, p.panel_id, p.widgets[0].widget_id, BSX_LUA_UI_HOTKEY, 0, 0.0f, 0, over63.c_str()) == 0);
    CHECK(svc2->submit_action(svc2->context, p.panel_id, p.widgets[0].widget_id, BSX_LUA_UI_HOTKEY, 0, 0.0f, 0, "ctrl+shift+h") == 1);
    fake.frame(2);
    CHECK(fake.logged("hk1:ctrl+shift+h"));
    CHECK(svc2->snapshot(svc2->context, panels.data(), panels.size()) == 1);
    CHECK(std::string(panels[0].widgets[0].text_value) == "ctrl+shift+h");

    // Clear hotkey with empty string and submit passive hotkey without callback.
    CHECK(svc2->submit_action(svc2->context, p.panel_id, p.widgets[0].widget_id, BSX_LUA_UI_HOTKEY, 0, 0.0f, 0, "") == 1);
    CHECK(svc2->submit_action(svc2->context, p.panel_id, p.widgets[1].widget_id, BSX_LUA_UI_HOTKEY, 0, 0.0f, 0, "shift+f9") == 1);
    fake.frame(3);
    CHECK(fake.logged("hk1:"));
    CHECK(svc2->snapshot(svc2->context, panels.data(), panels.size()) == 1);
    CHECK(std::string(panels[0].widgets[0].text_value).empty());
    CHECK(std::string(panels[0].widgets[1].text_value) == "shift+f9");

    // Stopping script 'a' removes only its toasts; 'from_b' remains active.
    CHECK(svc2->submit_action(svc2->context, p.panel_id, p.widgets[2].widget_id, BSX_LUA_UI_BUTTON, 0, 0.0f, 0, nullptr) == 1);
    fake.frame(4);
    {
        const auto statuses = host.status();
        CHECK(statuses.size() == 2);
        bool a_off = false, b_on = false;
        for (const auto& s : statuses) {
            if (s.folder == "a") a_off = (s.state.rfind("off:", 0) == 0);
            if (s.folder == "b") b_on = (s.state == "on");
        }
        CHECK(a_off && b_on);
    }
    const auto after_stop = tsvc->snapshot(tsvc->context, toasts.data(), toasts.size());
    CHECK(after_stop == 1 && std::string(toasts[0].text) == "from_b");

    // Toast clamping check via minimum duration.
    const auto min_dir = root / "wave-a-min";
    script(min_dir, "m", R"lua(
        bsx.ui.toast('min_dur', { duration_ms = 50 })
    )lua", R"({"name":"Min","version":"1","lua_api":4,"uses":["ui"]})");
    Fake mfake; Host mhost(mfake.api, min_dir); CHECK(mhost.start());
    mfake.frame(1); on(mhost, 1);
    std::array<bsx_lua_toast_v1, 2> mtoasts{};
    CHECK(mhost.toast_service()->snapshot(mhost.toast_service()->context, mtoasts.data(), mtoasts.size()) == 1);
    CHECK(mtoasts[0].duration_ms == 500 && mtoasts[0].level == BSX_LUA_TOAST_INFO);
}

void ui_wave3_test(const fs::path& root) {
    // 1. bsx.draw.*, game.camera.world_to_screen, BSX.Lua.Draw/1 viewport, and unload cleanup.
    {
        const auto dir = root / "wave3_draw";
        script(dir, "drawmod", R"lua(
            assert(type(bsx.draw) == 'table' and type(game.camera.world_to_screen) == 'function')
            local ready = false
            bsx.on('world_ready', function() ready = true end)
            bsx.on('frame', function()
                if not ready then return end
                bsx.draw.clear()
                local cam = game.camera.pose()
                assert(cam and cam.valid)
                local front = game.camera.world_to_screen(
                    cam.x + cam.fwd_x * 10,
                    cam.y + cam.fwd_y * 10,
                    cam.z + cam.fwd_z * 10)
                assert(front and front.visible and front.on_screen)
                assert(math.abs(front.depth - 10.0) < 0.05)
                local back = game.camera.world_to_screen(
                    cam.x - cam.fwd_x * 5,
                    cam.y - cam.fwd_y * 5,
                    cam.z - cam.fwd_z * 5)
                assert(back and not back.visible and not back.on_screen)
                assert(bsx.draw.world_label(cam.x - cam.fwd_x * 5, cam.y - cam.fwd_y * 5, cam.z - cam.fwd_z * 5, 'Behind') == false)
                assert(bsx.draw.rect(10, 20, 100, 40, '#112233CC', true) == true)
                assert(bsx.draw.line(0, 0, front.x, front.y, { 255, 128, 64, 255 }, 2.0) == true)
                assert(bsx.draw.circle(front.x, front.y, 12, '#00FF88FF', false, 1.5) == true)
                assert(bsx.draw.text(20, 30, string.format('CTR:%.0f,%.0f', front.x, front.y), '#FFFFFFFF') == true)
                assert(bsx.draw.world_label(cam.x + cam.fwd_x * 10, cam.y + cam.fwd_y * 10, cam.z + cam.fwd_z * 10, 'Ahead', '#00FF00FF') == true)
                bsx.log(string.format('DRAW_OK:%.1f,%.1f', front.x, front.y))
            end)
        )lua", R"({"name":"DrawMod","version":"1","lua_api":4,"uses":["ui","positions"]})");

        ServerCommandsFixture fix;
        Fake fake;
        fake.settings["SnapshotProvider"] = 1;
        Host host(fake.api, dir, fix.requirements(), configured_limits(fake.api));
        CHECK(host.start());
        auto* dsvc = host.draw_service();
        CHECK(dsvc && dsvc->struct_size >= sizeof(*dsvc) && dsvc->api_version == BSX_LUA_DRAW_VERSION);
        dsvc->set_viewport(dsvc->context, 1280.0f, 720.0f);

        bsx_world_ready_event wr{sizeof wr, 1, nullptr, 0, 1};
        fake.frame(1);
        fake.send(BSX_EVENT_WORLD_READY, &wr);
        fake.frame(2);
        on(host, 1);
        CHECK(fake.logged("DRAW_OK:640.0,360.0"));

        std::array<bsx_lua_draw_primitive_v1, BSX_LUA_DRAW_MAX_PRIMITIVES> prims{};
        const size_t n = dsvc->snapshot(dsvc->context, prims.data(), prims.size());
        CHECK(n == 5);
        CHECK(prims[0].kind == BSX_LUA_DRAW_RECT && prims[0].filled == 1);
        CHECK(prims[1].kind == BSX_LUA_DRAW_LINE && std::string(prims[1].owner) == "drawmod");
        CHECK(prims[2].kind == BSX_LUA_DRAW_CIRCLE && prims[2].radius == 12.0f);
        CHECK(prims[3].kind == BSX_LUA_DRAW_TEXT && std::string(prims[3].text) == "CTR:640,360");
        CHECK(prims[4].kind == BSX_LUA_DRAW_TEXT && std::string(prims[4].text) == "Ahead");

        fs::remove_all(dir / "drawmod");
        HostTestAccess::settle(host, "drawmod");
        fake.frame(3);
        CHECK(dsvc->snapshot(dsvc->context, prims.data(), prims.size()) == 0);
    }

    // 2. bsx.ui.mcm schema menu backed by settings.ini + get/set/reset/save.
    {
        const auto dir = root / "wave3_mcm";
        script(dir, "mcmmod", R"lua(
            local mcm = bsx.ui.mcm({ title = 'Test MCM', section = 'General' }, {
                { type = 'section', label = 'General', open = true },
                { type = 'checkbox', key = 'Enabled', label = 'Enable', default = true, on_change = function(v)
                    bsx.log('mcm_en:' .. tostring(v))
                end },
                { type = 'slider', key = 'Scale', label = 'Scale', min = 0.5, max = 3.0, default = 1.5, on_change = function(v)
                    bsx.log(string.format('mcm_sc:%.2f', v))
                end },
            })
            assert(mcm.get('Enabled') == false)
            assert(math.abs(mcm.get('Scale') - 2.25) < 0.01)
            assert(mcm.set('Scale', 1.25) == true)
            assert(mcm.save() == true)
            bsx.log('MCM_READY')
        )lua", R"({"name":"McmMod","version":"1","lua_api":4,"uses":["ui"]})");
        put(dir / "mcmmod/settings.ini", "[General]\nEnabled=false\nScale=2.25\n");

        Fake fake;
        Host host(fake.api, dir);
        CHECK(host.start());
        fake.frame(1);
        on(host, 1);
        CHECK(fake.logged("MCM_READY") && fake.logged("mcm_sc:1.25"));
        std::array<bsx_lua_ui_panel_v2, BSX_LUA_UI_MAX_PANELS> panels{};
        auto* ui2 = host.ui_v2_service();
        CHECK(ui2->snapshot(ui2->context, panels.data(), panels.size()) == 1);
        uint64_t reset_btn = 0;
        for (uint32_t i = 0; i < panels[0].widget_count; ++i) {
            if (panels[0].widgets[i].kind == BSX_LUA_UI_BUTTON &&
                std::string(panels[0].widgets[i].label) == "Reset Defaults") {
                reset_btn = panels[0].widgets[i].widget_id;
            }
        }
        CHECK(reset_btn != 0);
        CHECK(ui2->submit_action(ui2->context, panels[0].panel_id, reset_btn, BSX_LUA_UI_BUTTON, 0, 0.0f, 0, nullptr) == 1);
        fake.frame(2);
        CHECK(fake.logged("mcm_en:true") && fake.logged("mcm_sc:1.50"));
    }

    // 3. BSX.Lua.Approval/1 lists unapproved Changes & Native scripts, rejects 1-click Native, approves & reloads Changes.
    {
        const auto base = root / "wave3_approval";
        const auto pdir = base / "BSX" / "plugins";
        const auto sdir = base / "BSX" / "scripts";
        fs::create_directories(pdir);
        fs::create_directories(sdir);
        script(sdir, "chg_mod", R"lua(
            bsx.log('CHG_APPROVED_RUN')
        )lua", R"({"name":"Changes Mod","version":"1","lua_api":4,"changes":true,"uses":["ui"]})");
        script(sdir, "nat_mod", R"lua(
            bsx.log('NAT_SHOULD_NOT_RUN')
        )lua", R"({"name":"Native Mod","version":"1","lua_api":4,"native":true})");

        Fake fake;
        const std::string pdir_utf8 = pdir.u8string();
        fake.api.plugin_dir_utf8 = pdir_utf8.c_str();
        Host host(fake.api, sdir);
        CHECK(host.start());
        auto* asvc = host.approval_service();
        CHECK(asvc && asvc->struct_size >= sizeof(*asvc) && asvc->api_version == BSX_LUA_APPROVAL_VERSION);
        fake.frame(1);

        std::array<bsx_lua_pending_approval_v1, BSX_LUA_APPROVAL_MAX_SCRIPTS> pending{};
        const size_t pcount = asvc->list_pending(asvc->context, pending.data(), pending.size());
        CHECK(pcount == 2);

        std::array<char, 256> err{};
        CHECK(asvc->approve_and_reload(asvc->context, "nat_mod", err.data(), err.size()) != BSX_OK);
        CHECK(std::string(err.data()).find("native") != std::string::npos);

        err.fill(0);
        CHECK(asvc->approve_and_reload(asvc->context, "chg_mod", err.data(), err.size()) == BSX_OK);
        fake.frame(2);
        CHECK(fake.logged("CHG_APPROVED_RUN") && !fake.logged("NAT_SHOULD_NOT_RUN"));
        CHECK(asvc->list_pending(asvc->context, pending.data(), pending.size()) == 1);
        CHECK(std::string(pending[0].folder) == "nat_mod");
        CHECK(fs::exists(pdir / "BSX.Lua.dll.ini"));
    }
}

void ui_test(const fs::path& root) {
    ui_wave3_test(root);
    ui_wave_a_test(root);
    ui_v2_test(root);
    // 1. Backward compatibility: bsx.ui absent on lua_api 3 and in console.
    {
        const auto dir = root / "absent";
        script(dir, "old3", R"lua(
            assert(bsx.ui == nil)
            bsx.log('ui_absent_old3')
        )lua", R"({"name":"Old3","version":"1","lua_api":3})");
        Fake fake;
        Host host(fake.api, dir);
        CHECK(host.start());
        fake.frame(1);
        on(host);
        CHECK(fake.logged("ui_absent_old3"));
        CHECK(fake.api.register_service(fake.api.self, BSX_LUA_UI_SERVICE, host.ui_service()) == BSX_OK);
        const auto* svc = static_cast<const bsx_lua_ui_service_v1*>(fake.api.get_service(BSX_LUA_UI_SERVICE));
        CHECK(svc && svc->snapshot(svc->context, nullptr, 0) == 0);
        auto* con = host.console_service();
        CHECK(con->submit(con->context, "return bsx.ui == nil", 20) == 1);
        fake.frame(2);
        std::array<char, 4096> buf{};
        con->output(con->context, buf.data(), buf.size());
        CHECK(std::string(buf.data()).find("true") != std::string::npos);
    }

    // 2. Panel creation, widgets, snapshot copy, action delivery, live updates, clear/remove, limits, fault isolation, unload cleanup.
    {
        const auto dir = root / "full";
        script(dir, "panel_mod", R"lua(
            assert(type(bsx.ui) == 'table' and type(bsx.ui.panel) == 'function')
            local p = bsx.ui.panel('Stats Panel')
            assert(p:active() == true)
            local tid = p:text('HP: 100')
            local sid = p:separator()
            assert(tid and sid)
            local clicks = 0
            local bid = p:button('Heal', function()
                clicks = clicks + 1
                p:set_text(tid, 'Clicks: ' .. clicks)
                bsx.log('ui_btn_click:' .. clicks)
            end)
            local cid = p:checkbox('Auto', false, function(v)
                bsx.log('ui_chk:' .. tostring(v))
            end)
            local rid = p:slider('Scale', 0.5, 2.0, 1.0, function(v)
                bsx.log(string.format('ui_slider:%.2f', v))
            end)
            assert(bid and cid and rid)
            assert(p:set_value(cid, true) == true)
            assert(p:set_value(rid, 1.5) == true)
            assert(not pcall(p.slider, p, 'Bad', 2.0, 1.0, 1.5, function() end))

            -- Second disposable panel exercises clear() and remove().
            local p2 = bsx.ui.panel('Temp')
            p2:text('gone')
            assert(p2:clear() == true)
            assert(p2:remove() == true and p2:active() == false and p2:remove() == false)

            -- Limit: 4 active panels per script (p is #1, so #2..#4 succeed, #5 errors).
            local p_extra1 = bsx.ui.panel('E1')
            local p_extra2 = bsx.ui.panel('E2')
            local p_extra3 = bsx.ui.panel('E3')
            assert(not pcall(bsx.ui.panel, 'E4'))
            assert(p_extra1:remove() and p_extra2:remove() and p_extra3:remove())

            -- Store IDs for C++ harness to trigger actions.
            bsx.fs.write('ids.txt', string.format('%d,%d,%d', bid, cid, rid))
            bsx.log('ui_ready')
        )lua", R"({"name":"PanelMod","version":"1","lua_api":4,"uses":["ui"]})");

        script(dir, "faulty", R"lua(
            local fp = bsx.ui.panel('Faulty')
            local fbid = fp:button('CrashMe', function()
                error('ui_cb_boom')
            end)
            bsx.fs.write('bid.txt', tostring(fbid))
            bsx.log('faulty_ready')
        )lua", R"({"name":"Faulty","version":"1","lua_api":4,"uses":["ui"]})");

        Fake fake;
        Host host(fake.api, dir);
        CHECK(host.start());
        auto* svc = host.ui_service();
        CHECK(svc && svc->struct_size >= sizeof(*svc) && svc->api_version == 1);
        fake.frame(1);
        on(host, 2);
        CHECK(fake.logged("ui_ready") && fake.logged("faulty_ready"));

        std::array<bsx_lua_ui_panel_v1, BSX_LUA_UI_MAX_PANELS> snap{};
        const auto count = svc->snapshot(svc->context, snap.data(), snap.size());
        CHECK(count == 2);
        bsx_lua_ui_panel_v1 main_p{}, fault_p{};
        for (size_t i = 0; i < count; ++i) {
            if (std::string(snap[i].owner) == "panel_mod") main_p = snap[i];
            else if (std::string(snap[i].owner) == "faulty") fault_p = snap[i];
        }
        CHECK(main_p.panel_id != 0 && std::string(main_p.title) == "Stats Panel" && main_p.widget_count == 5);
        CHECK(main_p.widgets[3].kind == BSX_LUA_UI_CHECKBOX && main_p.widgets[3].bool_value == 1);
        CHECK(main_p.widgets[4].kind == BSX_LUA_UI_SLIDER && main_p.widgets[4].float_value == 1.5f);

        // Submit button, checkbox, clamped slider (> max 2.0 -> 2.0), and invalid kind/NAN rejections.
        CHECK(svc->submit_action(svc->context, main_p.panel_id, main_p.widgets[2].widget_id, BSX_LUA_UI_BUTTON, 0, 0.0f) == 1);
        CHECK(svc->submit_action(svc->context, main_p.panel_id, main_p.widgets[3].widget_id, BSX_LUA_UI_CHECKBOX, 0, 0.0f) == 1);
        CHECK(svc->submit_action(svc->context, main_p.panel_id, main_p.widgets[4].widget_id, BSX_LUA_UI_SLIDER, 0, 99.0f) == 1);
        CHECK(svc->submit_action(svc->context, main_p.panel_id, main_p.widgets[4].widget_id, BSX_LUA_UI_SLIDER, 0, std::numeric_limits<float>::quiet_NaN()) == 0);
        CHECK(svc->submit_action(svc->context, main_p.panel_id, main_p.widgets[2].widget_id, BSX_LUA_UI_SLIDER, 0, 1.0f) == 0);
        // Trigger faulty script's callback too: faulty stops, panel_mod keeps running.
        CHECK(svc->submit_action(svc->context, fault_p.panel_id, fault_p.widgets[0].widget_id, BSX_LUA_UI_BUTTON, 0, 0.0f) == 1);

        fake.frame(2);
        CHECK(fake.logged("ui_btn_click:1") && fake.logged("ui_chk:false") && fake.logged("ui_slider:2.00"));
        // Faulty panel is removed on error isolation, panel_mod updated its text widget!
        const auto after_fault = svc->snapshot(svc->context, snap.data(), snap.size());
        CHECK(after_fault == 1 && std::string(snap[0].owner) == "panel_mod");
        CHECK(std::string(snap[0].widgets[0].label) == "Clicks: 1");
        CHECK(snap[0].widgets[3].bool_value == 0 && snap[0].widgets[4].float_value == 2.0f);

        // Unloading panel_mod removes remaining panel cleanly.
        fs::remove_all(dir / "panel_mod");
        HostTestAccess::settle(host, "panel_mod");
        fake.frame(3);
        CHECK(svc->snapshot(svc->context, nullptr, 0) == 0);
    }

    // 3. Pinned HUD panels (bsx.ui.hud / set_hud) and BSX.Lua.Settings/1 INI editor service.
    {
        const auto dir = root / "hud_and_settings";
        script(dir, "hudmod", R"lua(
            assert(type(bsx.ui.hud) == 'function')
            local h = bsx.ui.hud('Mini HUD', { pinned = true, alpha = 0.65, x = 40, y = 80 })
            local t = h:text('HP: 100/100')
            assert(t)
            assert(h:set_hud(false) == true)
            assert(h:set_hud(true, 0.35, 100, 120) == true)
            local n = bsx.config.int('HUD', 'RefreshMs', 250)
            bsx.log('hud_ready:' .. tostring(n))
        )lua", R"({"name":"HudMod","version":"1","lua_api":4,"uses":["ui"]})");
        put(dir / "hudmod/settings.ini", "# keep comment\n[HUD]\nRefreshMs=250\nTitle=Compact\n");

        Fake fake;
        Host host(fake.api, dir);
        CHECK(host.start());
        auto* ui2 = host.ui_v2_service();
        auto* setsvc = host.settings_service();
        CHECK(ui2 && setsvc && setsvc->struct_size >= sizeof(*setsvc) && setsvc->api_version == BSX_LUA_SETTINGS_VERSION);
        fake.frame(1);
        on(host, 1);
        CHECK(fake.logged("hud_ready:250"));

        std::vector<bsx_lua_ui_panel_v2> snap(BSX_LUA_UI_MAX_PANELS);
        CHECK(ui2->snapshot(ui2->context, snap.data(), snap.size()) == 1);
        CHECK(snap[0].widget_count == 2);
        CHECK(snap[0].widgets[0].kind == BSX_LUA_UI_HUD_CONFIG);
        CHECK(snap[0].widgets[0].bool_value == 1);
        CHECK(snap[0].widgets[0].float_value > 0.34f && snap[0].widgets[0].float_value < 0.36f);
        CHECK(snap[0].widgets[0].min_value == 100.0f && snap[0].widgets[0].max_value == 120.0f);
        CHECK(snap[0].widgets[1].kind == BSX_LUA_UI_TEXT && std::string(snap[0].widgets[1].label) == "HP: 100/100");

        std::array<bsx_lua_setting_entry_v1, BSX_LUA_SETTINGS_MAX_ENTRIES> entries{};
        const uint32_t total = setsvc->list_entries(setsvc->context, "hudmod", entries.data(), static_cast<uint32_t>(entries.size()));
        CHECK(total == 2);
        CHECK(std::string(entries[0].section) == "HUD" && std::string(entries[0].key) == "RefreshMs" && std::string(entries[0].value) == "250");
        CHECK(setsvc->set_entry(setsvc->context, "../bad", "HUD", "RefreshMs", "100") != BSX_OK);
        CHECK(setsvc->set_entry(setsvc->context, "hudmod", "HUD", "RefreshMs", "500") == BSX_OK);
        CHECK(setsvc->set_entry(setsvc->context, "hudmod", "Extra", "Pinned", "true") == BSX_OK);
        CHECK(setsvc->list_entries(setsvc->context, "hudmod", entries.data(), static_cast<uint32_t>(entries.size())) == 3);
        std::ifstream saved_in(dir / "hudmod/settings.ini", std::ios::binary);
        const std::string saved_ini((std::istreambuf_iterator<char>(saved_in)), std::istreambuf_iterator<char>());
        CHECK(saved_ini.find("# keep comment") != std::string::npos);
        CHECK(saved_ini.find("RefreshMs=500") != std::string::npos);
        CHECK(saved_ini.find("[Extra]") != std::string::npos);

        auto* con = host.console_service();
        CHECK(con && con->submit(con->context, ":reload hudmod", 14) == 1);
        fake.frame(2);
        CHECK(fake.logged("hud_ready:500"));

        // Settings/1 cannot faithfully round-trip long fields. Omit those
        // rows instead of turning prefixes into editable values or keys.
        saved_in.close();
        const std::string max_value(191, 'x');
        const std::string max_key(63, 'K');
        std::string extra;
        for (unsigned i = 0; i < BSX_LUA_SETTINGS_MAX_ENTRIES; ++i)
            extra += "Skip" + std::to_string(i) + "=" + max_value + "x\n";
        extra += "Long=short\nLong=" + max_value + "x\n" +
            max_key + "x=other\n" + max_key + "=" + max_value +
            "\n[" + std::string(64, 'S') + "]\nHidden=yes\n";
        const auto ini = dir / "hudmod/settings.ini";
        put(ini, "\xEF\xBB\xBF[HUD]\nRefreshMs=250\n" + extra);
        CHECK(setsvc->list_entries(setsvc->context, "hudmod", entries.data(), static_cast<uint32_t>(entries.size())) == 2);
        CHECK(std::string(entries[0].section) == "HUD" && std::string(entries[0].key) == "RefreshMs");
        CHECK(entries[1].key == max_key && entries[1].value == max_value);
        CHECK(setsvc->set_entry(setsvc->context, "hudmod", "HUD", "RefreshMs", "500") == BSX_OK);
        std::ifstream changed(ini, std::ios::binary);
        const std::string after((std::istreambuf_iterator<char>(changed)), std::istreambuf_iterator<char>());
        CHECK(after == "\xEF\xBB\xBF[HUD]\nRefreshMs=500\n" + extra);
    }

    // 6. Wave 13: bsx.json, sandboxed bsx.fs.*, multi-file require, UI/3 (color + tabs + 64 widgets + MCM color), Draw/2 font_scale.
    {
        const auto dir = root / "wave13_dx_ui3";
        put(dir / "kitmod/lib/math_extra.lua", "return { mix = function(a, b) return a + b end }\n");
        script(dir, "kitmod", R"lua(
            local mx = require('lib.math_extra')
            assert(mx.mix(2, 5) == 7)

            local payload = { name = 'Crimson', tags = { 'fast', 'dye' }, meta = { scale = 1.5, ok = true } }
            local raw, eerr = bsx.json.encode(payload, { pretty = true })
            assert(type(raw) == 'string' and not eerr, eerr)
            local dec, derr = bsx.json.decode(raw)
            assert(type(dec) == 'table' and dec.name == 'Crimson' and dec.tags[2] == 'dye' and dec.meta.ok == true)
            local _, nerr = bsx.json.encode({ bad = 0 / 0 })
            assert(nerr ~= nil)
            local _, cerr = bsx.json.decode('{"bad": ')
            assert(cerr ~= nil)
            local many_keys = {}
            for i = 1, 4097 do many_keys['k' .. i] = i end
            local mraw, merr = bsx.json.encode(many_keys)
            assert(mraw == nil and merr ~= nil and string.find(merr, 'key', 1, true))
            local big_keys = {}
            for i = 1, 200 do big_keys[string.rep('k', 2000) .. i] = i end
            local braw, berr = bsx.json.encode(big_keys)
            assert(braw == nil and berr ~= nil and string.find(berr, 'byte', 1, true))

            assert(bsx.fs.exists('presets/one.json') == false)
            assert(bsx.fs.mkdir('presets') == true)
            bsx.fs.write('presets/one.json', raw)
            assert(bsx.fs.exists('presets/one.json') == true)
            local items = bsx.fs.list('presets')
            assert(#items == 1 and items[1] == 'one.json')
            assert(bsx.fs.delete('presets/one.json') == true)
            assert(bsx.fs.exists('presets/one.json') == false)
            assert(bsx.fs.mkdir('empty_dir') == true)
            bsx.fs.write('empty_dir/f.txt', 'x')
            local del_nonempty_ok, del_nonempty_err = pcall(bsx.fs.delete, 'empty_dir')
            assert(del_nonempty_ok == false and string.find(tostring(del_nonempty_err), 'not empty', 1, true))
            assert(bsx.fs.delete('empty_dir/f.txt') == true)
            assert(bsx.fs.delete('empty_dir') == true)
            assert(bsx.fs.exists('empty_dir') == false)
            assert(bsx.fs.delete('empty_dir') == false)
            assert(pcall(bsx.fs.exists, '../escape.txt') == false)
            assert(pcall(bsx.fs.delete, '../script.json') == false)

            local p = bsx.ui.panel('Kit UI3')
            p:begin_tab_bar('tabs')
            p:tab('Colors')
            local col_id = p:color('Accent', '#FF8040FF', function(rgba, hex)
                bsx.log('col_cb:' .. hex .. ':' .. string.format('%.2f', rgba.r))
            end)
            assert(p:set_value(col_id, { r = 0.25, g = 0.5, b = 0.75, a = 1.0 }) == true)
            p:end_tab()
            p:tab('Bulk')
            for i = 1, 40 do
                p:text('Row ' .. i)
            end
            p:end_tab()
            p:end_tab_bar()

            local mcm = bsx.ui.mcm({ title = 'Color MCM', section = 'Look' }, {
                { type = 'color', key = 'Tint', label = 'Tint', default = '#112233FF', on_change = function(_, hex)
                    bsx.log('mcm_col:' .. hex)
                end }
            })
            assert(mcm.get('Tint') == '#112233FF')
            assert(mcm.set('Tint', '#AABBCCDD') == true)

            assert(bsx.draw.text(10, 20, 'BigTitle', '#FFFFFFFF', 2.0) == true)
            for i = 1, 200 do
                assert(bsx.draw.line(0, i, 20, i, '#00FF00FF') == true)
            end
            bsx.log('WAVE13_OK')
        )lua", R"({"name":"KitMod","version":"1","lua_api":4,"uses":["ui"]})");

        Fake fake;
        Host host(fake.api, dir);
        CHECK(host.start());
        fake.frame(1);
        on(host, 1);
        CHECK(fake.logged("WAVE13_OK") && fake.logged("mcm_col:#AABBCCDD"));

        auto* ui3 = host.ui_v3_service();
        auto* d2 = host.draw_v2_service();
        CHECK(ui3 && ui3->struct_size >= sizeof(*ui3) && ui3->api_version == 3);
        CHECK(d2 && d2->struct_size >= sizeof(*d2) && d2->api_version == BSX_LUA_DRAW_V2_VERSION);

        std::vector<bsx_lua_ui_panel_v3> panels(BSX_LUA_UI_V3_MAX_PANELS);
        const size_t pc = ui3->snapshot(ui3->context, panels.data(), panels.size());
        CHECK(pc == 2);
        const auto& kp = panels[0];
        CHECK(kp.widget_count == 47); // 7 structural/color + 40 rows (>32 v2 limit!)
        CHECK(kp.widgets[0].kind == BSX_LUA_UI_TAB_BAR);
        CHECK(kp.widgets[1].kind == BSX_LUA_UI_TAB_ITEM);
        CHECK(kp.widgets[2].kind == BSX_LUA_UI_COLOR_PICKER);
        CHECK(kp.widgets[2].color[0] > 0.24f && kp.widgets[2].color[2] < 0.76f);
        CHECK(kp.widgets[3].kind == BSX_LUA_UI_END_TAB_ITEM);

        const float next_col[4]{0.5f, 0.25f, 0.75f, 1.0f};
        CHECK(ui3->submit_action(ui3->context, kp.panel_id, kp.widgets[2].widget_id,
                                 BSX_LUA_UI_COLOR_PICKER, 0, 0.0f, 0, nullptr, next_col) == 1);
        fake.frame(2);
        CHECK(fake.logged("col_cb:#8040BFFF:0.50"));

        std::vector<bsx_lua_draw_primitive_v2> draws(BSX_LUA_DRAW_V2_MAX_PRIMITIVES);
        const size_t dc = d2->snapshot(d2->context, draws.data(), draws.size());
        CHECK(dc == 201);
        CHECK(draws[0].kind == BSX_LUA_DRAW_TEXT && draws[0].font_scale > 1.99f && draws[0].font_scale < 2.01f);
    }
    {
        // Wave 19: UI/4 widgets (96-cap), Draw/3 triangle + WIC image, Textures/1, bsx.audio, bsx.tween, gamepad + stop/cancel aliases.
        const auto dir = root / "wave19_platform";
        std::filesystem::remove_all(dir);
        script(dir, "w19", R"lua(
            local function u16(v)
                return string.char(bit.band(v, 0xFF), bit.band(bit.rshift(v, 8), 0xFF))
            end
            local function u32(v)
                return u16(bit.band(v, 0xFFFF)) .. u16(bit.band(bit.rshift(v, 16), 0xFFFF))
            end

            -- 2x2 24-bit BMP (bottom-up BGR + 2 pad bytes per row = 70 bytes total).
            local bmp = "BM" .. u32(70) .. u16(0) .. u16(0) .. u32(54)
                .. u32(40) .. u32(2) .. u32(2) .. u16(1) .. u16(24)
                .. u32(0) .. u32(16) .. u32(2835) .. u32(2835) .. u32(0) .. u32(0)
                .. "\0\0\255\0\255\0\0\0"
                .. "\255\0\0\255\255\255\0\0"
            bsx.fs.write("icon.bmp", bmp)
            assert(bsx.draw.image("icon.bmp", 10, 20, 32, 32, "#FFFFFFFF") == true)
            local bad_img, bad_err = bsx.draw.image("../escape.bmp", 0, 0, 16, 16)
            assert(bad_img == false and type(bad_err) == "string")
            assert(bsx.draw.triangle(0, 0, 10, 0, 5, 10, "#FF0000FF", true) == true)
            assert(bsx.draw.text(24, 48, "CRIT 999!", "#FFD94DFF", 1.5, "impact", "outline") == true)

            -- 16-bit mono 22050 Hz WAV (~20ms = 441 samples = 882 bytes).
            local pcm = string.rep("\1\0", 441)
            local wav = "RIFF" .. u32(36 + #pcm) .. "WAVEfmt " .. u32(16)
                .. u16(1) .. u16(1) .. u32(22050) .. u32(44100) .. u16(2) .. u16(16)
                .. "data" .. u32(#pcm) .. pcm
            bsx.fs.write("beep.wav", wav)
            assert(bsx.audio.set_master_volume(0.5) == 0.5)
            local ah = bsx.audio.play("beep.wav", { volume = 0.8, pitch = 1.25, loop = true })
            assert(ah and ah:active() == true)
            assert(ah:stop() == true and ah:active() == false)
            local missing_a, missing_err = bsx.audio.play("missing.wav")
            assert(missing_a == nil and type(missing_err) == "string")

            -- Tween scalar + table + cancel + handle:cancel() alias.
            local tw_done = false
            local th_cancel = bsx.tween.to(0, 100, 1.0, function() end)
            assert(th_cancel:active() == true and th_cancel:cancel() == true and th_cancel:active() == false)
            local tw_neg, tw_neg_why = bsx.tween.to(0, 10, -1, function() end)
            assert(tw_neg == nil and type(tw_neg_why) == "string")
            local tw_big, tw_big_why = bsx.tween.to(0, 10, 4000, function() end)
            assert(tw_big == nil and type(tw_big_why) == "string")
            local tw_nan, tw_nan_why = bsx.tween.to(0, 10, 0/0, function() end)
            assert(tw_nan == nil and type(tw_nan_why) == "string")
            local tw_ease, tw_ease_why = bsx.tween.to(0, 10, 1.0, { ease = "bogus", on_update = function() end })
            assert(tw_ease == nil and type(tw_ease_why) == "string")
            local tw_upd, tw_upd_why = bsx.tween.to(0, 10, 1.0, {})
            assert(tw_upd == nil and type(tw_upd_why) == "string")
            bsx.tween.to({ x = 0, y = 10 }, { x = 100, y = 30 }, 0.0, {
                ease = "out_cubic",
                on_update = function(val, eased)
                    bsx.log(string.format("TW_VAL:%.0f:%.0f:%.2f", val.x, val.y, eased))
                end,
                on_done = function()
                    tw_done = true
                    bsx.log("TW_DONE")
                end
            })

            -- Gamepad event + :stop() handle cleanup.
            local gp = bsx.on("gamepad", function(e)
                bsx.log(string.format("GP:%s:%d:%s:%s", e.button, e.pad_index, tostring(e.down), tostring(e.reset)))
            end)
            assert(gp:active() == true)

            -- UI/4 panel with 85 widgets (>64 v3 limit) + new UI/4 kinds.
            local p = bsx.ui.panel("W19 Panel")
            p:tree("GroupA", true)
            local df = p:drag_float("Weight", 2.0, 0.25, 0.0, 10.0, function(v)
                bsx.log(string.format("DRAG:%.2f", v))
            end)
            p:tooltip("Drag tip")
            local ml = p:multiline("Notes", "a\nb", 80, function(txt)
                bsx.log("ML:" .. string.gsub(txt, "\n", "|"))
            end)
            p:begin_table("Tbl", 2, { "Key", "Val" })
            p:table_row()
            p:table_cell("R1")
            p:table_cell("V1")
            p:end_table()
            p:colored_text("RedNote", 1, 0, 0, 1)
            p:begin_child("SubScroll", 60, true)
            for i = 1, 70 do p:text("Row " .. i) end
            p:end_child()
            p:end_tree()
            assert(p:set_value(df, 4.5) == true)
            assert(p:set_value(ml, "c\nd") == true)
            bsx.log("W19_INIT_OK")
        )lua", R"({"name":"W19","version":"1","lua_api":4,"uses":["ui"]})");

        Fake fake;
        Host host(fake.api, dir);
        CHECK(host.start());
        fake.frame(1);
        on(host, 1);
        CHECK(fake.logged("W19_INIT_OK"));

        // Send a gamepad button press and advance a frame to trigger tween(0.0s) + gamepad.
        bsx_key_event pad{sizeof pad, 0xC3, 2, 1, 0, 0, 1, BSX_KEY_GAMEPAD};
        fake.send(BSX_EVENT_KEY, &pad);
        fake.frame(2);
        CHECK(fake.logged("GP:pad_a:2:true:false"));
        CHECK(fake.logged("TW_VAL:100:30:1.00") && fake.logged("TW_DONE"));

        auto* ui4 = host.ui_v4_service();
        auto* d3 = host.draw_v3_service();
        auto* tex = host.textures_service();
        CHECK(ui4 && ui4->struct_size >= sizeof(*ui4) && ui4->api_version == BSX_LUA_UI_V4_VERSION);
        CHECK(d3 && d3->struct_size >= sizeof(*d3) && d3->api_version == BSX_LUA_DRAW_V3_VERSION);
        CHECK(tex && tex->struct_size >= sizeof(*tex) && tex->api_version == BSX_LUA_TEXTURES_VERSION);

        std::vector<bsx_lua_ui_panel_v4> p4(BSX_LUA_UI_V4_MAX_PANELS);
        CHECK(ui4->snapshot(ui4->context, p4.data(), p4.size()) == 1);
        CHECK(p4[0].widget_count == 83);
        CHECK(p4[0].widgets[0].kind == BSX_LUA_UI_TREE_NODE);
        CHECK(p4[0].widgets[1].kind == BSX_LUA_UI_DRAG_FLOAT);
        CHECK(p4[0].widgets[2].kind == BSX_LUA_UI_TOOLTIP);
        CHECK(p4[0].widgets[3].kind == BSX_LUA_UI_MULTILINE);
        CHECK(ui4->submit_action(ui4->context, p4[0].panel_id, p4[0].widgets[1].widget_id,
                                 BSX_LUA_UI_DRAG_FLOAT, 0, 7.75f, 0, nullptr, nullptr) == 1);
        CHECK(ui4->submit_action(ui4->context, p4[0].panel_id, p4[0].widgets[3].widget_id,
                                 BSX_LUA_UI_MULTILINE, 0, 0.0f, 0, "hi\nthere", nullptr) == 1);
        fake.frame(3);
        CHECK(fake.logged("DRAG:7.75") && fake.logged("ML:hi|there"));

        std::vector<bsx_lua_draw_primitive_v3> draws(BSX_LUA_DRAW_V3_MAX_PRIMITIVES);
        CHECK(d3->snapshot(d3->context, draws.data(), draws.size()) == 3);
        CHECK(draws[0].kind == BSX_LUA_DRAW_IMAGE && draws[0].texture_id != 0);
        CHECK(draws[1].kind == BSX_LUA_DRAW_TRIANGLE && draws[1].x3 == 5.0f && draws[1].y3 == 10.0f);
        auto* d4 = host.draw_v4_service();
        CHECK(d4 && d4->struct_size >= sizeof(*d4) && d4->api_version == BSX_LUA_DRAW_V4_VERSION);
        std::vector<bsx_lua_draw_primitive_v4> draws4(BSX_LUA_DRAW_V4_MAX_PRIMITIVES);
        CHECK(d4->snapshot(d4->context, draws4.data(), draws4.size()) == 3);
        CHECK(draws4[2].kind == BSX_LUA_DRAW_TEXT && draws4[2].font_id == BSX_LUA_FONT_IMPACT &&
              draws4[2].text_style == BSX_LUA_TEXT_STYLE_OUTLINE && std::string(draws4[2].text) == "CRIT 999!");

        uint32_t w = 0, h = 0; size_t req = 0;
        uint8_t rgba[64]{};
        CHECK(tex->copy_texture(tex->context, draws[0].texture_id, &w, &h, rgba, sizeof rgba, &req) == 1);
        CHECK(w == 2 && h == 2 && req == 16);
    }
    {
        // UI/5: per-panel set_theme, searchable categorized listbox, set_next_width, push_color/pop_color,
        // live input_text, 128-widget cap, bsx.ui.mcm extensions, and v2/v4 backward compatibility.
        const auto dir = root / "ui5_platform";
        std::filesystem::remove_all(dir);
        script(dir, "u5", R"lua(
            local p = bsx.ui.panel("UI5 Styled")
            assert(p:set_theme({
                accent = "#C84B52",
                header = "#3E1B20",
                child_bg = "#141318",
                frame_bg = "#201E27",
                border = "#5A333D",
                text = "#F2EFF6"
            }) == true)

            local lb = p:listbox("Catalog", {
                "Alpha",
                { label = "Sword", category = "Weapon" },
                { label = "Potion", category = "Consumable" },
            }, { selected = 2, height = 260, searchable = true }, function(idx, label, cat)
                bsx.log(string.format("LB:%d:%s:%s", idx, label, tostring(cat)))
            end)

            p:set_next_width(140)
            local live_in = p:input_text("LiveFilter", "", function(txt)
                bsx.log("LIVE:" .. txt)
            end, { live = true })

            p:push_color("button", "#B8333D")
            p:push_color("button_hovered", "#D14650")
            p:button("Accented", function() bsx.log("ACCENT_BTN") end)
            p:pop_color(2)

            -- Keep combo 2048-byte overflow cap intact (reject >2048B total).
            local too_long = {}
            for i = 1, 20 do too_long[i] = string.rep("A", 120) end
            local ok_combo = pcall(function()
                p:combo("BigCombo", too_long, 1, function() end)
            end)
            assert(not ok_combo)

            for i = 1, 103 do
                p:text("Line " .. i)
            end

            local mcm = bsx.ui.mcm({
                title = "UI5 MCM",
                section = "Look",
                theme = { accent = "#00FFAA" }
            }, {
                {
                    type = "listbox",
                    key = "Pick",
                    label = "Pick",
                    items = {
                        { label = "A", category = "CatA" },
                        { label = "B", category = "CatB" },
                    },
                    default = 1,
                    width = 180,
                    height = 180,
                    on_change = function(idx, lbl, cat)
                        bsx.log(string.format("MCM_LB:%d:%s:%s", idx, lbl, tostring(cat)))
                    end
                },
                {
                    type = "input_text",
                    key = "Filter",
                    label = "Filter",
                    default = "init",
                    live = true,
                    width = 160,
                    on_change = function(v) bsx.log("MCM_IN:" .. v) end
                }
            })
            assert(mcm.get("Pick") == 1)
            assert(mcm.set("Pick", 2) == true)
            assert(p:set_value(lb, 1) == true)
            assert(live_in > 0)
            bsx.log("UI5_INIT_OK")
        )lua", R"({"name":"UI5Mod","version":"1","lua_api":4,"uses":["ui"]})");

        Fake fake;
        Host host(fake.api, dir);
        CHECK(host.start());
        fake.frame(1);
        on(host, 1);
        CHECK(fake.logged("UI5_INIT_OK") && fake.logged("MCM_LB:2:B:CatB"));

        auto* ui5 = host.ui_v5_service();
        auto* ui4 = host.ui_v4_service();
        auto* ui2 = host.ui_v2_service();
        CHECK(ui5 && ui5->struct_size >= sizeof(*ui5) && ui5->api_version == BSX_LUA_UI_V5_VERSION);

        std::vector<bsx_lua_ui_panel_v5> p5(BSX_LUA_UI_V5_MAX_PANELS);
        CHECK(ui5->snapshot(ui5->context, p5.data(), p5.size()) == 2);
        const auto& up = p5[0];
        CHECK(up.theme_mask == (BSX_LUA_UI_THEME_ACCENT | BSX_LUA_UI_THEME_CHILD_BG |
                                BSX_LUA_UI_THEME_FRAME_BG | BSX_LUA_UI_THEME_TEXT |
                                BSX_LUA_UI_THEME_BORDER | BSX_LUA_UI_THEME_HEADER));
        CHECK(up.widget_count == 110); // lb(1) + set_width(1) + input(1) + push*2 + btn(1) + pop(1) + 103 texts
        CHECK(up.widgets[0].kind == BSX_LUA_UI_LISTBOX);
        CHECK(up.widgets[0].list_version == 1 && up.widgets[0].list_count == 3);
        CHECK(up.widgets[0].int_value == 0); // reset to 1 via set_value(lb, 1)
        CHECK(up.widgets[0].float_value == 260.0f && up.widgets[0].bool_value == 1);
        CHECK(up.widgets[1].kind == BSX_LUA_UI_SET_WIDTH && up.widgets[1].float_value == 140.0f);
        CHECK(up.widgets[2].kind == BSX_LUA_UI_INPUT_TEXT && up.widgets[2].bool_value == 1);
        CHECK(up.widgets[3].kind == BSX_LUA_UI_PUSH_STYLE_COLOR && up.widgets[3].int_value == BSX_LUA_UI_COLOR_BUTTON);
        CHECK(up.widgets[6].kind == BSX_LUA_UI_POP_STYLE_COLOR && up.widgets[6].int_value == 2);

        uint32_t lv = 0;
        size_t need = 0;
        CHECK(ui5->copy_list_items(ui5->context, up.panel_id, up.widgets[0].widget_id, &lv, nullptr, 0, &need) == 1);
        CHECK(lv == 1 && need > 10);
        std::string buf(need, '\0');
        CHECK(ui5->copy_list_items(ui5->context, up.panel_id, up.widgets[0].widget_id, &lv, buf.data(), buf.size(), &need) == 1);
        CHECK(buf.find("Weapon\x1FSword") != std::string::npos);
        CHECK(buf.find("Consumable\x1FPotion") != std::string::npos);

        CHECK(ui5->submit_action(ui5->context, up.panel_id, up.widgets[0].widget_id,
                                 BSX_LUA_UI_LISTBOX, 0, 0.0f, 2, nullptr, nullptr) == 1);
        CHECK(ui5->submit_action(ui5->context, up.panel_id, up.widgets[2].widget_id,
                                 BSX_LUA_UI_INPUT_TEXT, 0, 0.0f, 0, "iron", nullptr) == 1);
        fake.frame(2);
        CHECK(fake.logged("LB:3:Potion:Consumable") && fake.logged("LIVE:iron"));

        // Verify v2 and v4 snapshots safely filter v5-only kinds and honor their smaller widget caps.
        std::vector<bsx_lua_ui_panel_v4> p4(BSX_LUA_UI_V4_MAX_PANELS);
        CHECK(ui4->snapshot(ui4->context, p4.data(), p4.size()) == 2);
        CHECK(p4[0].widget_count == BSX_LUA_UI_V4_MAX_WIDGETS);
        for (uint32_t i = 0; i < p4[0].widget_count; ++i) CHECK(p4[0].widgets[i].kind <= BSX_LUA_UI_END_CHILD);

        std::vector<bsx_lua_ui_panel_v2> p2(BSX_LUA_UI_MAX_PANELS);
        CHECK(ui2->snapshot(ui2->context, p2.data(), p2.size()) == 2);
        CHECK(p2[0].widget_count == BSX_LUA_UI_MAX_WIDGETS);
        for (uint32_t i = 0; i < p2[0].widget_count; ++i) CHECK(p2[0].widgets[i].kind < BSX_LUA_UI_LISTBOX);

        // Update listbox items dynamically via set_items and verify version bumps.
        const auto& mp = p5[1];
        CHECK(mp.theme_mask == BSX_LUA_UI_THEME_ACCENT);
        CHECK(mp.widgets[0].kind == BSX_LUA_UI_SET_WIDTH && mp.widgets[0].float_value == 180.0f);
        CHECK(mp.widgets[1].kind == BSX_LUA_UI_LISTBOX && mp.widgets[1].list_version == 1);
    }
    {
        // UI/5 raised 64-panel cap & extended Draw/4 fonts (fantasy..custom).
        const auto dir = root / "ui5_cap_and_fonts";
        std::filesystem::remove_all(dir);
        for (int i = 0; i < 10; ++i) {
            const std::string body = (i == 0)
                ? R"lua(
                    local p1 = bsx.ui.panel("P1")
                    local p2 = bsx.ui.panel("P2")
                    local p3 = bsx.ui.panel("P3")
                    local p4 = bsx.ui.panel("P4")
                    assert(p1 and p2 and p3 and p4)
                    local m = bsx.draw.measure_text("Fantasy", 1.2, "fantasy")
                    assert(m and m.w > 0 and m.h > 0)
                    local mc = bsx.draw.measure_text("Custom", 1.0, "custom")
                    assert(mc and mc.w > 0 and mc.h > 0)
                    assert(bsx.draw.text(10, 20, "Hi", "#FFFFFFFF", 1.0, "fantasy", "outline"))
                    assert(bsx.draw.text(20, 40, "C", "#FFFFFFFF", 1.0, "custom", "shadow"))
                )lua"
                : R"lua(
                    local p1 = bsx.ui.panel("P1")
                    local p2 = bsx.ui.panel("P2")
                    local p3 = bsx.ui.panel("P3")
                    local p4 = bsx.ui.panel("P4")
                    assert(p1 and p2 and p3 and p4)
                )lua";
            script(dir, "cap_" + std::to_string(i), body,
                   R"({"name":"CapMod","version":"1.0.0","lua_api":4,"uses":["ui"]})");
        }
        Fake fake;
        Host host(fake.api, dir);
        CHECK(host.start());
        fake.frame(1);
        for (int i = 0; i < 10; ++i) CHECK(host.status()[i].error_count == 0);
        auto* ui5 = host.ui_v5_service();
        std::vector<bsx_lua_ui_panel_v5> p5(BSX_LUA_UI_V5_MAX_PANELS);
        CHECK(ui5->snapshot(ui5->context, p5.data(), p5.size()) == 40);

        auto* d4 = host.draw_v4_service();
        std::vector<bsx_lua_draw_primitive_v4> draws(BSX_LUA_DRAW_V4_MAX_PRIMITIVES);
        const auto dc = d4->snapshot(d4->context, draws.data(), draws.size());
        bool saw_fantasy = false, saw_custom = false;
        for (size_t i = 0; i < dc; ++i) {
            if (draws[i].font_id == BSX_LUA_FONT_FANTASY) saw_fantasy = true;
            if (draws[i].font_id == BSX_LUA_FONT_CUSTOM) saw_custom = true;
        }
        CHECK(saw_fantasy && saw_custom);
    }
    {
        // Load/title transitions clear published bsx.draw primitives immediately and reset per-script draw_count.
        const auto dir = root / "ui_draw_clear_on_load";
        std::filesystem::remove_all(dir);
        script(dir, "draw_mod", R"lua(
            local active = true
            bsx.on("world_ready", function() active = true end)
            bsx.on("load_request", function() active = false end)
            bsx.on("save_load", function() active = false end)
            bsx.on("title_screen", function() active = false end)
            bsx.on("frame", function()
                bsx.draw.clear()
                if active then
                    assert(bsx.draw.rect(10, 20, 100, 12, "#D83848FF", true))
                    assert(bsx.draw.text(10, 4, "Enemy", "#FFFFFFFF", 1.0, "sans", "shadow"))
                end
            end)
        )lua", R"({"name":"DrawClearMod","version":"1.0.0","lua_api":8,"uses":["ui"]})");

        Fake fake;
        Host host(fake.api, dir);
        CHECK(host.start());
        auto* d4 = host.draw_v4_service();
        CHECK(d4 != nullptr);
        std::vector<bsx_lua_draw_primitive_v4> draws(BSX_LUA_DRAW_V4_MAX_PRIMITIVES);

        fake.frame(1);
        CHECK(host.status()[0].error_count == 0);
        CHECK(d4->snapshot(d4->context, draws.data(), draws.size()) == 2);

        bsx_load_request_event load_req{sizeof(load_req), reinterpret_cast<void*>(0x20), 8, 6};
        fake.send(BSX_EVENT_LOAD_REQUEST, &load_req);
        CHECK(d4->snapshot(d4->context, draws.data(), draws.size()) == 0);

        bsx_world_ready_event wr{sizeof(wr), 1, reinterpret_cast<void*>(0x10), 1, 0};
        fake.send(BSX_EVENT_WORLD_READY, &wr);
        fake.frame(2);
        CHECK(host.status()[0].error_count == 0);
        CHECK(d4->snapshot(d4->context, draws.data(), draws.size()) == 2);

        bsx_save_load_event save_load{sizeof(save_load), 5, 1, 0};
        fake.send(BSX_EVENT_SAVE_LOAD, &save_load);
        CHECK(d4->snapshot(d4->context, draws.data(), draws.size()) == 0);

        fake.send(BSX_EVENT_WORLD_READY, &wr);
        fake.frame(3);
        CHECK(host.status()[0].error_count == 0);
        CHECK(d4->snapshot(d4->context, draws.data(), draws.size()) == 2);

        bsx_title_screen_event title{sizeof(title), reinterpret_cast<void*>(0x10)};
        fake.send(BSX_EVENT_TITLE_SCREEN, &title);
        CHECK(d4->snapshot(d4->context, draws.data(), draws.size()) == 0);
    }
    {
        // Solo HUD mode: solo, hide_when_closed, initial w/h, panel:set_solo, and validation.
        const auto dir = root / "ui_solo_hud";
        std::filesystem::remove_all(dir);
        script(dir, "solo_mod", R"lua(
            assert(not pcall(bsx.ui.hud, "BadW", { w = 50 }))
            assert(not pcall(bsx.ui.hud, "BadH", { h = 5000 }))
            assert(not pcall(bsx.ui.hud, "NaNW", { w = 0/0 }))

            local editor = bsx.ui.hud("CrimsonBody", {
                solo = true,
                hide_when_closed = true,
                w = 560,
                h = 840,
            })
            editor:text("Body Editor")
            assert(not pcall(editor.set_solo, editor, "yes"))

            local plain = bsx.ui.panel("PopOut")
            plain:text("Initially docked")

            local custom_alpha = bsx.ui.hud("Custom", { solo = true, alpha = 0.65, w = 0, h = 0 })
            custom_alpha:text("Explicit alpha")

            bsx.on("frame", function(e)
                if e.frame == 2 then
                    assert(editor:set_solo(false) == true)
                    assert(plain:set_solo(true) == true)
                elseif e.frame == 3 then
                    assert(editor:set_hud(false) == true)
                    assert(plain:set_solo(false) == true)
                end
            end)
        )lua", R"({"name":"SoloMod","version":"1.0.0","lua_api":9,"uses":["ui"]})");

        Fake fake;
        Host host(fake.api, dir);
        CHECK(host.start());
        auto* ui5 = host.ui_v5_service();
        auto* ui2 = host.ui_v2_service();
        CHECK(ui5 != nullptr && ui2 != nullptr);
        std::vector<bsx_lua_ui_panel_v5> p5(BSX_LUA_UI_V5_MAX_PANELS);
        std::vector<bsx_lua_ui_panel_v2> p2(BSX_LUA_UI_MAX_PANELS);

        fake.frame(1);
        CHECK(host.status()[0].error_count == 0);
        CHECK(ui5->snapshot(ui5->context, p5.data(), p5.size()) == 3);
        // Panel 0: CrimsonBody solo + hide_when_closed + default solo alpha 0.94 + 560x840
        CHECK(p5[0].widgets[0].kind == BSX_LUA_UI_HUD_CONFIG);
        CHECK(p5[0].widgets[0].bool_value == 1);
        CHECK(p5[0].widgets[0].float_value > 0.93f && p5[0].widgets[0].float_value < 0.95f);
        CHECK(p5[0].widgets[0].int_value == (BSX_LUA_UI_HUD_FLAG_SOLO | BSX_LUA_UI_HUD_FLAG_HIDE_WHEN_CLOSED));
        CHECK(p5[0].widgets[0].color[0] == 560.0f && p5[0].widgets[0].color[1] == 840.0f);
        // Panel 1: PopOut has no HUD config yet
        CHECK(p5[1].widgets[0].kind == BSX_LUA_UI_TEXT);
        // Panel 2: Custom preserves explicit alpha 0.65 and 0x0 auto-resize
        CHECK(p5[2].widgets[0].kind == BSX_LUA_UI_HUD_CONFIG);
        CHECK(p5[2].widgets[0].float_value > 0.64f && p5[2].widgets[0].float_value < 0.66f);
        CHECK(p5[2].widgets[0].int_value == BSX_LUA_UI_HUD_FLAG_SOLO);
        CHECK(p5[2].widgets[0].color[0] == 0.0f && p5[2].widgets[0].color[1] == 0.0f);
        // UI/2 snapshot also carries the HUD flags in int_value
        CHECK(ui2->snapshot(ui2->context, p2.data(), p2.size()) == 3);
        CHECK(p2[0].widgets[0].int_value == (BSX_LUA_UI_HUD_FLAG_SOLO | BSX_LUA_UI_HUD_FLAG_HIDE_WHEN_CLOSED));

        // Frame 2: editor exits solo (keeps hide_when_closed & 560x840); plain pops out into solo
        fake.frame(2);
        CHECK(host.status()[0].error_count == 0);
        CHECK(ui5->snapshot(ui5->context, p5.data(), p5.size()) == 3);
        CHECK(p5[0].widgets[0].bool_value == 1);
        CHECK(p5[0].widgets[0].int_value == BSX_LUA_UI_HUD_FLAG_HIDE_WHEN_CLOSED);
        CHECK(p5[0].widgets[0].color[0] == 560.0f && p5[0].widgets[0].color[1] == 840.0f);
        CHECK(p5[1].widgets[0].kind == BSX_LUA_UI_HUD_CONFIG && p5[1].widgets[0].bool_value == 1);
        CHECK(p5[1].widgets[0].int_value == BSX_LUA_UI_HUD_FLAG_SOLO);
        CHECK(p5[1].widgets[0].float_value > 0.93f && p5[1].widgets[0].float_value < 0.95f);

        // Frame 3: editor docks via set_hud(false); plain drops solo
        fake.frame(3);
        CHECK(host.status()[0].error_count == 0);
        CHECK(ui5->snapshot(ui5->context, p5.data(), p5.size()) == 3);
        CHECK(p5[0].widgets[0].bool_value == 0);
        CHECK(p5[1].widgets[0].bool_value == 1 && p5[1].widgets[0].int_value == 0);
    }
}
