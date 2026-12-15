// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "../vfx_runtime.hpp"

struct Api4Hotkeys {
    struct Key { uint32_t code, modifiers; bsx_event_fn fn; void* user; bool active = true; };
    std::vector<Key> keys;
    unsigned removed = 0;
    bsx_hotkeys_service_v1 api{sizeof(bsx_hotkeys_service_v1), 1,
        [](bsx_plugin* self, uint32_t key, uint32_t modifiers, bsx_event_fn fn, void* user, const char*, uint64_t* token) {
            auto& f = *reinterpret_cast<Fake*>(self);
            auto& s = *static_cast<Api4Hotkeys*>(f.services.at("api4-keys"));
            s.keys.push_back({key, modifiers, fn, user});
            *token = s.keys.size();
            return BSX_OK;
        },
        [](bsx_plugin* self, uint64_t token) {
            auto& f = *reinterpret_cast<Fake*>(self);
            auto& s = *static_cast<Api4Hotkeys*>(f.services.at("api4-keys"));
            if (!token || token > s.keys.size() || !s.keys[token - 1].active) return BSX_E_NOT_FOUND;
            s.keys[token - 1].active = false;
            ++s.removed;
            return BSX_OK;
        }};
    void attach(Fake& f) {
        f.services["api4-keys"] = this;
        f.services[BSX_HOTKEYS_SERVICE] = &api;
    }
    void press(uint32_t key, uint32_t modifiers = 0) {
        for (const auto& k : keys) {
            if (k.active && k.code == key && k.modifiers == modifiers) {
                bsx_key_event e{sizeof e, key, 0, 1, 0, modifiers, 1, 0};
                k.fn(BSX_EVENT_KEY, &e, k.user);
            }
        }
    }
};

void api4_wave4_test(const fs::path& root) {
    // 1. manifest "requires" topological ordering (alphabetical earlier 'app' waits for 'base_lib'),
    //    bsx.export / bsx.mods.get / bsx.mods.list, require("lib.helper"), and missing/cycle detection.
    {
        CHECK(parse_manifest(R"({"name":"x","version":"1","lua_api":4,"requires":["base_lib"]})").requires ==
              std::vector<std::string>{"base_lib"});
        bool bad_dep = false;
        try { parse_manifest(R"({"name":"x","version":"1","lua_api":4,"requires":["a/b"]})"); } catch (...) { bad_dep = true; }
        CHECK(bad_dep);

        const auto dir = root / "wave4_interop";
        script(dir, "app", R"lua(
            local helper = require('lib.helper')
            assert(helper.tag == 'HELPER_LIB')
            local mods = bsx.mods.list()
            assert(#mods >= 1)
            local api = assert(bsx.mods.get('base_lib'))
            local sum, tag = api.add_pair(12, 30)
            assert(sum == 42 and tag == 'base_ok')
            bsx.log('APP_INTEROP_OK:' .. tostring(sum))
        )lua", R"({"name":"App","version":"1","lua_api":4,"requires":["base_lib"]})");
        put(dir / "app/lib/helper.lua", "return { tag = 'HELPER_LIB' }\n");

        script(dir, "base_lib", R"lua(
            local h = bsx.export('add_pair', function(a, b)
                return a + b, 'base_ok'
            end)
            assert(h and h:active())
            bsx.log('BASE_LIB_READY')
        )lua", R"({"name":"Base Lib","version":"1","lua_api":4})");

        script(dir, "broken_dep", "bsx.log('SHOULD_NOT_RUN')",
               R"({"name":"Broken","version":"1","lua_api":4,"requires":["absent_mod"]})");
        script(dir, "cyc_a", "bsx.log('SHOULD_NOT_RUN')",
               R"({"name":"CycA","version":"1","lua_api":4,"requires":["cyc_b"]})");
        script(dir, "cyc_b", "bsx.log('SHOULD_NOT_RUN')",
               R"({"name":"CycB","version":"1","lua_api":4,"requires":["cyc_a"]})");

        Fake fake;
        Host host(fake.api, dir);
        CHECK(host.start());
        fake.frame(1);
        CHECK(fake.logged("BASE_LIB_READY") && fake.logged("APP_INTEROP_OK:42"));
        CHECK(!fake.logged("SHOULD_NOT_RUN"));
        bool app_on = false, base_on = false, broken_off = false, ca_off = false, cb_off = false;
        for (const auto& s : host.status()) {
            if (s.folder == "app") app_on = s.state == "on";
            if (s.folder == "base_lib") base_on = s.state == "on";
            if (s.folder == "broken_dep") broken_off = s.state.find("missing") != std::string::npos;
            if (s.folder == "cyc_a") ca_off = s.state.find("cycle") != std::string::npos;
            if (s.folder == "cyc_b") cb_off = s.state.find("cycle") != std::string::npos;
        }
        CHECK(app_on && base_on && broken_off && ca_off && cb_off);

        // Removing base_lib cleans up its exports: subsequent bsx.mods.get fails gracefully.
        fs::remove_all(dir / "base_lib");
        HostTestAccess::settle(host, "base_lib");
        fake.frame(2);
        auto* con = host.console_service();
        CHECK(con && con->submit(con->context, "return bsx.mods == nil", 22) == 1);
    }

    // Script hooks survive a world change, transient camera/movement controls do not.
    {
        const auto dir = root / "session_replay";
        script(dir, "effects", R"lua(
            local h
            bsx.on('world_ready', function()
                if h then assert(h:active() and #game.hooks.list() == 1) return end
                h = assert(game.hooks.add('on_move_speed', {mult=2}))
                assert(game.camera.set_free_cam(true))
                assert(game.camera.set_roll(15))
                assert(game.movement.set_free_fly(true))
            end)
        )lua", R"({"name":"Effects","version":"1","lua_api":9,"changes":true,"uses":["server_commands","camera"]})");
        ServerCommandsFixture fix;
        Fake f; f.settings["ServerCommands"] = 1; approve(f, dir, "effects");
        Host host(f.api, dir, fix.requirements(), configured_limits(f.api));
        CHECK(host.start()); f.frame(1);
        bsx_world_ready_event wr{sizeof wr, 1, nullptr, 0, 1};
        f.send(BSX_EVENT_WORLD_READY, &wr); f.frame(2); on(host);
        CHECK(fix.move_speed == 2 && fix.free_cam && fix.free_fly && fix.camera_roll_deg == 15);
        f.send(BSX_EVENT_SAVE_LOAD); f.frame(3);
        CHECK(fix.move_speed == 1 && !fix.free_cam);
        f.send(BSX_EVENT_WORLD_READY, &wr); f.frame(4); on(host);
        CHECK(fix.move_speed == 2 && !fix.free_cam && !fix.free_fly && fix.camera_roll_deg == 0);
        CHECK(HostTestAccess::set_paused(host, "effects", true));
        CHECK(fix.move_speed == 1);
        CHECK(HostTestAccess::set_paused(host, "effects", false));
        CHECK(fix.move_speed == 2 && !fix.free_cam && !fix.free_fly && fix.camera_roll_deg == 0);
    }

    // Setter refusals reach the caller without replacing a working composition.
    {
        const auto dir = root / "hook_refusal";
        script(dir, "effects", R"lua(
            local h
            bsx.on('world_ready', function()
                if h then
                    assert(not h:active() and not game.hooks.list()[1].enabled)
                    assert(game.hooks.add('on_jump_scale', {mult=2}))
                    return
                end
                local bad, why = game.hooks.add('on_move_speed', {mult=3})
                assert(bad == nil and why:find('speed refused') and #game.hooks.list() == 0)
                h = assert(game.hooks.add('on_move_speed', {mult=2}))
                local ok, err = h:set({mult=3})
                assert(ok == nil and err:find('speed refused') and h:active())
                assert(h:set({mult=4, priority=1.5}) == nil)
                assert(game.hooks.list()[1].mult == 2)
                assert(h:enable(false) == nil and h:active())
                assert(h:remove() == false and h:active())
                local d = assert(game.hooks.add('on_damage', {target='dealt', mult=2}))
                assert(d:set({target='taken'}) == nil and d:active())
                assert(d:remove())
            end)
        )lua", R"({"name":"Effects","version":"1","lua_api":4,"changes":true,"uses":["server_commands"]})");
        ServerCommandsFixture fix;
        auto rq = fix.requirements();
        rq.set_move_speed = [](void* p, float value, std::string& err) {
            auto& fixture = *static_cast<ServerCommandsFixture*>(p);
            if (value != 2 || fixture.reset_calls) { err = "speed refused"; return false; }
            fixture.move_speed = value;
            return true;
        };
        rq.set_damage_taken = nullptr;
        Fake f; f.settings["ServerCommands"] = 1; approve(f, dir, "effects");
        Host host(f.api, dir, rq, configured_limits(f.api));
        CHECK(host.start()); f.frame(1);
        bsx_world_ready_event wr{sizeof wr, 1, nullptr, 0, 1};
        f.send(BSX_EVENT_WORLD_READY, &wr); f.frame(2); on(host);
        CHECK(fix.move_speed == 2 && fix.damage_dealt == 1 && f.logged("speed refused"));
        f.send(BSX_EVENT_SAVE_LOAD); f.frame(3);
        f.send(BSX_EVENT_WORLD_READY, &wr); f.frame(4); on(host);
        CHECK(fix.move_speed == 1 && fix.jump_scale == 2);
    }

    // 2. Priority-ordered composable game.hooks.add and cleanup on unload.
    {
        const auto dir = root / "wave4_hooks";
        script(dir, "alpha", R"lua(
            bsx.on('world_ready', function()
                local h = game.hooks.add('on_damage', { priority = 5, mult = 1.5, add = 0.5, target = 'dealt' })
                assert(h and h:active())
                local h2 = game.hooks.add('on_gather_mult', { priority = 1, mult = 3.0 })
                assert(h2 and h2:active())
                bsx.log('ALPHA_HOOKS_OK')
            end)
        )lua", R"({"name":"Alpha","version":"1","lua_api":4,"changes":true,"uses":["server_commands"]})");
        script(dir, "beta", R"lua(
            local h
            bsx.on('world_ready', function()
                h = game.hooks.add('on_damage', { priority = 10, mult = 2.0, add = 1.0, target = 'dealt' })
                assert(h and h:active())
                local list = game.hooks.list('on_damage')
                assert(#list == 2 and #game.hooks.list() == 3)
                bsx.log('BETA_HOOKS_OK')
            end)
            bsx.on('frame', function(e)
                if e.frame == 2 and h then
                    assert(h:set({ mult = 3.0, add = 0.0 }) == true)
                    bsx.log('BETA_SET_OK')
                elseif e.frame == 3 and h then
                    assert(h:enable(false) == true and not h:active())
                    bsx.log('BETA_DISABLE_OK')
                end
            end)
        )lua", R"({"name":"Beta","version":"1","lua_api":4,"changes":true,"uses":["server_commands"]})");

        ServerCommandsFixture fix;
        Fake fake;
        fake.settings["ServerCommands"] = 1;
        approve(fake, dir, "alpha");
        approve(fake, dir, "beta");
        Host host(fake.api, dir, fix.requirements(), configured_limits(fake.api));
        CHECK(host.start());
        bsx_world_ready_event wr{sizeof wr, 1, nullptr, 0, 1};
        fake.frame(1);
        fake.send(BSX_EVENT_WORLD_READY, &wr);
        fake.frame(1);
        on(host, 2);
        CHECK(fake.logged("ALPHA_HOOKS_OK") && fake.logged("BETA_HOOKS_OK"));
        // Initial composition: (1.0 * 1.5 + 0.5) * 2.0 + 1.0 = 5.0
        CHECK(std::fabs(fix.damage_dealt - 5.0f) < 0.001f);
        CHECK(fix.gather_mult == 3);

        fake.frame(2);
        CHECK(fake.logged("BETA_SET_OK") && std::fabs(fix.damage_dealt - 6.0f) < 0.001f);

        fake.frame(3);
        CHECK(fake.logged("BETA_DISABLE_OK") && std::fabs(fix.damage_dealt - 2.0f) < 0.001f);

        // Unloading alpha resets both on_damage and on_gather_mult cleanly back to 1.0 / 1.
        fs::remove_all(dir / "alpha");
        HostTestAccess::settle(host, "alpha");
        fake.frame(4);
        CHECK(std::fabs(fix.damage_dealt - 1.0f) < 0.001f && fix.gather_mult == 1);
    }

    // 3. Host-synthesized zone_changed and weather_changed events on FRAME.
    {
        const auto dir = root / "wave4_env";
        script(dir, "env_mod", R"lua(
            bsx.on('zone_changed', function(e)
                bsx.log(string.format('ZONE:%s,%s<-%s,%s',
                    tostring(e.in_safe_zone), tostring(e.in_town),
                    tostring(e.prev_in_safe_zone), tostring(e.prev_in_town)))
            end)
            bsx.on('weather_changed', function(e)
                bsx.log(string.format('WTH:%d<-%d,%.2f',
                    e.weather_mask, e.prev_weather_mask, e.precipitation))
            end)
        )lua", R"({"name":"EnvMod","version":"1","lua_api":4})");

        struct EnvState {
            bool safe = false, town = false;
            uint32_t mask = 1;
            float precip = 0.2f;
        } env;
        ServerCommandsFixture fix;
        auto reqs = fix.requirements();
        static EnvState* p_env = &env;
        reqs.snapshot_world = [](void*, uint32_t, WorldSnapshot& out, std::string&) -> bool {
            out = WorldSnapshot{};
            out.has_in_safe_zone = true; out.in_safe_zone = p_env->safe;
            out.has_in_town = true; out.in_town = p_env->town;
            out.has_weather_mask = true; out.weather_mask = p_env->mask;
            out.weather_precipitation = p_env->precip;
            return true;
        };
        Fake fake;
        fake.settings["SnapshotProvider"] = 1;
        Host host(fake.api, dir, reqs, configured_limits(fake.api));
        CHECK(host.start());
        bsx_world_ready_event wr{sizeof wr, 1, nullptr, 0, 1};
        fake.frame(1);
        fake.send(BSX_EVENT_WORLD_READY, &wr);
        fake.frame(2); // latches initial env state silently
        CHECK(!fake.logged("ZONE:") && !fake.logged("WTH:"));
        env.safe = true; env.town = true; env.mask = 4; env.precip = 0.75f;
        fake.frame(3);
        CHECK(fake.logged("ZONE:true,true<-false,false"));
        CHECK(fake.logged("WTH:4<-1,0.75"));
    }

    // 4. Reversible game.tweaks.* + tweaks.json autoload & auto-revert on unload.
    {
        const auto dir = root / "wave4_tweaks";
        script(dir, "tweak_mod", R"lua(
            bsx.on('world_ready', function()
                assert(game.tweaks.set_item(2001, { max_stack = 500 }) == true)
                local list = game.tweaks.list()
                assert(#list >= 2)
                bsx.log('TWEAK_SET_2001')
            end)
            bsx.on('frame', function(e)
                if e.frame == 2 then
                    assert(game.tweaks.revert_item(2001) == true)
                    bsx.log('TWEAK_REVERTED_2001')
                end
            end)
        )lua", R"({"name":"TweakMod","version":"1","lua_api":4,"changes":true,"uses":["server_commands"]})");
        put(dir / "tweak_mod/tweaks.json", R"({"items": {"1980": {"max_stack": 999, "max_durability": 65535}}})");

        static std::map<uint16_t, std::pair<int64_t, uint16_t>> items;
        items.clear();
        items[1980] = {1, 100};
        items[2001] = {10, 50};

        ServerCommandsFixture fix;
        auto reqs = fix.requirements();
        reqs.read_item_tweak = [](void*, uint16_t row, int64_t& s, uint16_t& d, std::string& err) -> bool {
            const auto it = items.find(row);
            if (it == items.end()) { err = "missing row"; return false; }
            s = it->second.first; d = it->second.second; return true;
        };
        reqs.write_item_tweak = [](void*, uint16_t row, bool ss, int64_t s, bool sd, uint16_t d, std::string& err) -> bool {
            const auto it = items.find(row);
            if (it == items.end()) { err = "missing row"; return false; }
            if (ss) it->second.first = s;
            if (sd) it->second.second = d;
            return true;
        };
        Fake fake;
        fake.settings["ServerCommands"] = 1;
        approve(fake, dir, "tweak_mod");
        Host host(fake.api, dir, reqs, configured_limits(fake.api));
        CHECK(host.start());
        bsx_world_ready_event wr{sizeof wr, 1, nullptr, 0, 1};
        fake.frame(1);
        fake.send(BSX_EVENT_WORLD_READY, &wr);
        fake.frame(1); // world_ready + tweaks.json autoload + game.tweaks.set_item(2001)
        CHECK(fake.logged("TWEAK_SET_2001") && items[2001].first == 500 && items[2001].second == 50);
        CHECK(items[1980].first == 999 && items[1980].second == 65535);
        fake.frame(2); // 2001 reverted
        CHECK(fake.logged("TWEAK_REVERTED_2001"));
        CHECK(items[1980].first == 999 && items[1980].second == 65535);
        CHECK(items[2001].first == 10 && items[2001].second == 50);

        fs::remove_all(dir / "tweak_mod");
        HostTestAccess::settle(host, "tweak_mod");
        fake.frame(3);
        CHECK(items[1980].first == 1 && items[1980].second == 100);
    }
}

void m2_api6_gate(const fs::path& root) {
    const auto dir = root / "m2_api6_gate";
    script(dir, "api6_mod", R"lua(
        bsx.on('world_ready', function()
            assert(type(game.world.raycast) == 'function')
            assert(game.world.raycast_segment == nil and game.world.raycast_dir == nil)
            assert(game.vfx == nil)
            local ok, err = pcall(function()
                bsx.on('weapon_draw', function() end)
            end)
            assert(not ok and string.find(tostring(err), 'Lua API 7', 1, true))
            bsx.log('M2_API6_GATE_OK')
        end)
    )lua", R"({"name":"M2Api6Gate","version":"1","lua_api":6,"changes":true})");

    ServerCommandsFixture fix;
    auto reqs = fix.requirements();
    Fake fake;
    fake.settings["ServerCommands"] = 1;
    fake.settings["SnapshotProvider"] = 1;
    approve(fake, dir, "api6_mod");
    Host host(fake.api, dir, reqs, configured_limits(fake.api));
    CHECK(host.start());
    bsx_world_ready_event wr{sizeof wr, 1, nullptr, 0, 1};
    fake.frame(1);
    fake.send(BSX_EVENT_WORLD_READY, &wr);
    fake.frame(2);
    CHECK(fake.logged("M2_API6_GATE_OK"));
}

void m2_vfx_runtime_native_unit() {
    namespace vd = bsx::lua::vfx_runtime::detail;

    // 1. Minimum accepted scale 0.01f preserved in make_local_transform44 & make_transform44 (BUG-3)
    {
        const auto lxf = vd::make_local_transform44(1.0f, 2.0f, 3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.01f, 0.01f, 0.01f);
        CHECK(std::fabs(lxf.scale[0] - 0.01f) < 1e-6f);
        CHECK(std::fabs(lxf.scale[1] - 0.01f) < 1e-6f);
        CHECK(std::fabs(lxf.scale[2] - 0.01f) < 1e-6f);
        CHECK(lxf.sec_x == 0 && lxf.sec_z == 0);
        CHECK(std::fabs(lxf.local_pos[0] - 1.0f) < 1e-5f);

        const auto wxf = vd::make_transform44(2500.5f, 10.0f, -3500.25f, 0.0f, 0.0f, 0.0f, 1.0f, 0.01f, 0.02f, 50.0f);
        CHECK(std::fabs(wxf.scale[0] - 0.01f) < 1e-6f);
        CHECK(std::fabs(wxf.scale[1] - 0.02f) < 1e-6f);
        CHECK(std::fabs(wxf.scale[2] - 50.0f) < 1e-4f);
        CHECK(wxf.sec_x == 2 && wxf.sec_z == -3);
        CHECK(std::fabs(wxf.local_pos[0] - 500.5f) < 1e-4f);
        CHECK(std::fabs(wxf.local_pos[2] - (-500.25f)) < 1e-4f);

        // Out-of-range < 0.01f or non-finite falls back to 1.0f
        const auto bad = vd::make_transform44(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f,
                                              0.005f, std::numeric_limits<float>::quiet_NaN(), -1.0f);
        CHECK(bad.scale[0] == 1.0f && bad.scale[1] == 1.0f && bad.scale[2] == 1.0f);
    }

    // 2. Duration tick wrapping when looping_override == 1 & duration_sec <= 0 guard (BUG-2)
    {
        float rem = 0.0005f;
        for (int i = 0; i < 10; ++i) {
            CHECK(vd::advance_duration_tick(true, 0.0005f, rem, 1.0f / 60.0f, 2.0f, false, 1, false));
            CHECK(rem > 0.0f && rem <= 0.0005f);
        }
        // Disabling looping lets remaining expire cleanly
        CHECK(!vd::advance_duration_tick(true, 0.0005f, rem, 1.0f / 60.0f, 2.0f, false, 0, false));

        // Guard against duration_sec <= 0.0f (no infinite loop / NaN)
        float rem_zero = 0.0f;
        CHECK(vd::advance_duration_tick(true, 0.0f, rem_zero, 1.0f / 60.0f, 1.0f, false, 1, false));
        CHECK(rem_zero == 0.0f);

        // Pure-GPU ignores speed/paused/looping overrides during duration tick
        float rem_gpu = 0.01f;
        CHECK(!vd::advance_duration_tick(true, 0.01f, rem_gpu, 0.02f, 0.0f, true, 1, true));
    }

    // 3. Pure-GPU spawn & pending state transitions (BUG-4)
    {
        std::string err;
        CHECK(!vd::validate_pure_gpu_spawn_overrides(true, false, true, 2.0f, false, false, err));
        CHECK(err.find("GPU") != std::string::npos);
        err.clear();
        CHECK(!vd::validate_pure_gpu_spawn_overrides(true, false, false, 1.0f, true, false, err));
        CHECK(err.find("GPU") != std::string::npos);
        err.clear();
        CHECK(!vd::validate_pure_gpu_spawn_overrides(true, false, false, 1.0f, false, true, err));
        CHECK(err.find("GPU") != std::string::npos);
        err.clear();
        CHECK(vd::validate_pure_gpu_spawn_overrides(true, false, false, 1.0f, false, false, err));
        CHECK(vd::validate_pure_gpu_spawn_overrides(false, true, true, 2.0f, true, true, err));

        float spd = 2.0f;
        bool paused = true;
        int8_t looping_ov = 1;
        bool rebind = true;
        bool should_erase = false;
        CHECK(vd::resolve_pending_pure_gpu_overrides(
            true, false, false, spd, paused, looping_ov, rebind, should_erase));
        CHECK(spd == 1.0f && !paused && looping_ov == -1 && !rebind && !should_erase);

        spd = 2.0f; paused = true; looping_ov = 1; rebind = true;
        CHECK(vd::resolve_pending_pure_gpu_overrides(
            true, false, true, spd, paused, looping_ov, rebind, should_erase));
        CHECK(spd == 1.0f && !paused && looping_ov == -1 && !rebind && should_erase);
    }

    // 4. SceneObject dynamic layout derivation (1.0.0.3732 & 1.0.0.3840)
    {
        // Exact 1.0.0.3840 ID 3386 (0xDE2DE50) and helper (0x2A8B0A0) bytes
        static const uint8_t kSetLocalXf3840[208] = {
            0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x50, 0xC5,
            0xFC, 0x10, 0x0A, 0xC5, 0xFB, 0x10, 0x42, 0x20, 0x8B, 0x42, 0x28, 0x41, 0x0F, 0xB6, 0xF1, 0xC5,
            0xFC, 0x11, 0x89, 0xC0, 0x01, 0x00, 0x00, 0xC5, 0xFB, 0x11, 0x81, 0xE0, 0x01, 0x00, 0x00, 0xC5,
            0xF8, 0x57, 0xC0, 0x89, 0x81, 0xE8, 0x01, 0x00, 0x00, 0x48, 0x8D, 0x54, 0x24, 0x20, 0xC5, 0xFC,
            0x10, 0x89, 0xC0, 0x01, 0x00, 0x00, 0xC5, 0xFB, 0x10, 0xA1, 0xE0, 0x01, 0x00, 0x00, 0xC5, 0xFC,
            0x11, 0x4C, 0x24, 0x20, 0xC4, 0xE3, 0x7D, 0x19, 0xC9, 0x01, 0xC5, 0xF0, 0xC6, 0xC9, 0xFF, 0xC5,
            0xE0, 0x57, 0xDB, 0xC5, 0xFB, 0x11, 0x64, 0x24, 0x40, 0xC5, 0xDA, 0x58, 0xE3, 0x98, 0x41, 0x0F,
            0xB6, 0xD8, 0xC5, 0xFA, 0x2A, 0xC0, 0xC5, 0xFA, 0x59, 0x15, 0xBA, 0x1B, 0x52, 0xF8, 0x0F, 0xBF,
            0x81, 0xEA, 0x01, 0x00, 0x00, 0x48, 0x89, 0xCF, 0xC5, 0xF2, 0x58, 0xC2, 0xC5, 0xFA, 0x11, 0x44,
            0x24, 0x3C, 0xC5, 0xF8, 0x57, 0xC0, 0xC5, 0xFA, 0x2A, 0xC0, 0xC5, 0xFA, 0x59, 0x15, 0x96, 0x1B,
            0x52, 0xF8, 0xC5, 0xEA, 0x58, 0x5C, 0x24, 0x44, 0xC5, 0xFC, 0x10, 0x44, 0x24, 0x20, 0xC5, 0xD8,
            0x14, 0xCB, 0xC5, 0xFC, 0x11, 0x81, 0x98, 0x01, 0x00, 0x00, 0xC5, 0xFB, 0x11, 0x89, 0xB8, 0x01,
            0x00, 0x00, 0xC5, 0xF8, 0x77, 0xE8, 0x86, 0xD1, 0xC5, 0xF4, 0x48, 0x8B, 0x0F, 0x44, 0x0F, 0xB6
        };
        static const uint8_t kHelper3840[120] = {
            0x4C, 0x8B, 0xDC, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x81, 0xEC, 0x90, 0x00, 0x00, 0x00, 0x48,
            0x8B, 0x81, 0x80, 0x00, 0x00, 0x00, 0x4C, 0x8B, 0xF2, 0x48, 0x8B, 0xE9, 0x48, 0x85, 0xC0, 0x74,
            0x74, 0x48, 0x8B, 0x40, 0x08, 0x48, 0x85, 0xC0, 0x74, 0x6B, 0x80, 0x78, 0x15, 0x00, 0x75, 0x65,
            0x49, 0x89, 0x5B, 0x08, 0x49, 0x8D, 0x53, 0x88, 0x0F, 0xB6, 0x99, 0x96, 0x01, 0x00, 0x00, 0x49,
            0x89, 0x73, 0x10, 0x0F, 0xB6, 0xB1, 0x94, 0x01, 0x00, 0x00, 0x49, 0x89, 0x7B, 0x18, 0x0F, 0xB6,
            0xB9, 0x95, 0x01, 0x00, 0x00, 0xE8, 0x66, 0x0E, 0x00, 0x00, 0x44, 0x0F, 0xB6, 0xCE, 0x88, 0x5C,
            0x24, 0x28, 0x4C, 0x8B, 0xC0, 0x40, 0x88, 0x7C, 0x24, 0x20, 0x48, 0x8D, 0x95, 0xC0, 0x01, 0x00,
            0x00, 0x48, 0x8D, 0x4C, 0x24, 0x5C, 0xE8, 0x65
        };
        static const uint8_t kParentThunk3840[16] = {
            0xE9, 0xFB, 0x02, 0x3A, 0x0B, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC
        };
        static const uint8_t kParentBody3840[336] = {
            0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x50, 0xC5, 0xFB, 0x10, 0x05, 0x96, 0x6C,
            0xCD, 0xF7, 0xC5, 0xFB, 0x11, 0x02, 0x8B, 0x05, 0x94, 0x6C, 0xCD, 0xF7, 0x48, 0x89, 0xD7, 0x89,
            0x42, 0x08, 0x48, 0x89, 0xCE, 0x31, 0xD2, 0x48, 0x89, 0x57, 0x0C, 0x89, 0x57, 0x14, 0x48, 0x89,
            0x57, 0x20, 0x48, 0xC7, 0x47, 0x18, 0x00, 0x00, 0x80, 0x3F, 0x89, 0x57, 0x28, 0x48, 0x8B, 0x89,
            0x80, 0x00, 0x00, 0x00, 0x48, 0x85, 0xC9, 0x0F, 0x84, 0x19, 0x01, 0x00, 0x00, 0x48, 0x8B, 0x49,
            0x08, 0x48, 0x85, 0xC9, 0x0F, 0x84, 0x0C, 0x01, 0x00, 0x00, 0x38, 0x51, 0x15, 0x0F, 0x85, 0x03,
            0x01, 0x00, 0x00, 0x4C, 0x8D, 0x86, 0x40, 0x02, 0x00, 0x00, 0x48, 0x89, 0x6C, 0x24, 0x68, 0x41,
            0x39, 0x10, 0x0F, 0x84, 0xC6, 0x00, 0x00, 0x00, 0x48, 0x8D, 0x69, 0xD8, 0x48, 0x39, 0x91, 0xE8,
            0x00, 0x00, 0x00, 0x0F, 0x84, 0xB5, 0x00, 0x00, 0x00, 0x38, 0x15, 0xB9, 0xBF, 0x55, 0xF9, 0x0F,
            0x84, 0x9C, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xB6, 0x10, 0x01, 0x00, 0x00, 0x48, 0x85, 0xF6, 0x0F,
            0x84, 0x8C, 0x00, 0x00, 0x00, 0x48, 0x89, 0x5C, 0x24, 0x60, 0x48, 0x39, 0x16, 0x74, 0x0F, 0x48,
            0x8B, 0x8D, 0x10, 0x01, 0x00, 0x00, 0x8B, 0x46, 0x08, 0x39, 0x41, 0x30, 0x74, 0x2C, 0x48, 0x8B,
            0x9D, 0x10, 0x01, 0x00, 0x00, 0x4C, 0x89, 0xC2, 0x48, 0x89, 0xD9, 0xE8, 0x40, 0xE4, 0xC5, 0xF4,
            0x8B, 0x4B, 0x30, 0x48, 0x89, 0xC2, 0x48, 0x89, 0x06, 0x87, 0x4E, 0x08, 0x8A, 0x0D, 0x17, 0xD3,
            0x1A, 0xFA, 0x20, 0x0D, 0xC3, 0xD3, 0x1A, 0xFA, 0xEB, 0x05, 0xF0, 0x48, 0x0F, 0xC1, 0x16, 0x48,
            0x8B, 0x5C, 0x24, 0x60, 0x48, 0x85, 0xD2, 0x74, 0x33, 0x4C, 0x8B, 0x02, 0x4D, 0x85, 0xC0, 0x74,
            0x2B, 0x48, 0x8B, 0x4A, 0x08, 0x48, 0x85, 0xC9, 0x74, 0x22, 0x48, 0x8B, 0x01, 0x48, 0x89, 0xFA,
            0xFF, 0x90, 0xB0, 0x02, 0x00, 0x00, 0x48, 0x8B, 0x6C, 0x24, 0x68, 0x48, 0x89, 0xF8, 0xC5, 0xF8,
            0x77, 0x48, 0x8B, 0x74, 0x24, 0x70, 0x48, 0x83, 0xC4, 0x50, 0x5F, 0xC3, 0x48, 0x89, 0xE9, 0xEB,
            0x11, 0x48, 0x89, 0xFA, 0x48, 0x89, 0xE9, 0xE8, 0x84, 0xE7, 0xC5, 0xF4, 0xEB, 0xD8, 0x48, 0x83,
            0xC1, 0xD8, 0x48, 0x8D, 0x54, 0x24, 0x20, 0xE8, 0xF4, 0xEC, 0xC5, 0xF4, 0xC5, 0xFC, 0x10, 0x00
        };
        static const uint8_t kSocketBody3840[144] = {
            0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x50, 0x48, 0x8B, 0xF9, 0x48, 0x8B, 0xDA,
            0x48, 0x8B, 0x89, 0x10, 0x01, 0x00, 0x00, 0x48, 0x85, 0xC9, 0x75, 0x09, 0x48, 0x8D, 0x05, 0x9D,
            0xC6, 0x8F, 0x04, 0xEB, 0x08, 0x49, 0x8B, 0xD0, 0xE8, 0x23, 0xFC, 0xFF, 0xFF, 0x4C, 0x8B, 0x00,
            0x4D, 0x85, 0xC0, 0x74, 0x25, 0x48, 0x8B, 0x48, 0x08, 0x48, 0x85, 0xC9, 0x74, 0x1C, 0x48, 0x8B,
            0x01, 0x48, 0x8B, 0xD3, 0xFF, 0x90, 0xB0, 0x02, 0x00, 0x00, 0xB0, 0x01, 0xC5, 0xF8, 0x77, 0x48,
            0x8B, 0x5C, 0x24, 0x60, 0x48, 0x83, 0xC4, 0x50, 0x5F, 0xC3, 0x48, 0x8D, 0x54, 0x24, 0x20, 0x48,
            0x8B, 0xCF, 0xE8, 0x19, 0x05, 0x00, 0x00, 0xC5, 0xFC, 0x10, 0x00, 0xC5, 0xFC, 0x11, 0x03, 0xC5,
            0xFB, 0x10, 0x48, 0x20, 0xC5, 0xFB, 0x11, 0x4B, 0x20, 0x8B, 0x40, 0x28, 0x89, 0x43, 0x28, 0x32,
            0xC0, 0xC5, 0xF8, 0x77, 0x48, 0x8B, 0x5C, 0x24, 0x60, 0x48, 0x83, 0xC4, 0x50, 0x5F, 0xC3, 0xCC
        };
        vd::SceneObjectLayoutPod l38{};
        std::uintptr_t helper_addr = 0;
        std::uintptr_t parent_xf = 0, parent_body = 0, socket_xf = 0;
        CHECK(vd::parse_scene_local_xf_body(kSetLocalXf3840, sizeof kSetLocalXf3840, 0xDE2DE50u, l38, helper_addr));
        CHECK(helper_addr == 0x2A8B0A0u);
        CHECK(vd::parse_scene_inherit_helper(kHelper3840, sizeof kHelper3840, l38, helper_addr, &parent_xf));
        CHECK(parent_xf == 0x2A8BF60u);
        CHECK(vd::follow_jmp_rel32(kParentThunk3840, sizeof kParentThunk3840, parent_xf, parent_body));
        CHECK(parent_body == 0xDE2C260u);
        CHECK(vd::parse_scene_parent_world_body(kParentBody3840, sizeof kParentBody3840, parent_body, socket_xf));
        CHECK(socket_xf == 0x2A8AB20u);
        CHECK(vd::validate_scene_socket_world_body(kSocketBody3840, sizeof kSocketBody3840, socket_xf, helper_addr));
        CHECK(!vd::validate_scene_socket_world_body(kSocketBody3840, sizeof kSocketBody3840, socket_xf, helper_addr + 4u));
        CHECK(l38.has_inherit && l38.has_children);
        CHECK(l38.off_untiled_local_xf == 0x198u && l38.off_local_xf == 0x1C0u);
        CHECK(l38.off_inherit_pos == 0x194u && l38.off_inherit_rot == 0x195u && l38.off_inherit_scale == 0x196u);
        CHECK(l38.off_children_ptr == 0x118u && l38.off_children_cnt == 0x120u);

        // 1.0.0.3732 layout (+0x1D0 local_xf, +0x1A8 untiled local_xf, +0x1A4..0x1A6 inherit)
        static const uint8_t kSetLocalXf3732[40] = {
            0x48, 0x83, 0xEC, 0x28,
            0xC5, 0xFC, 0x11, 0x89, 0xD0, 0x01, 0x00, 0x00, // vmovups [rcx+0x1D0], ymm1
            0xC5, 0xFC, 0x11, 0x81, 0xA8, 0x01, 0x00, 0x00, // vmovups [rcx+0x1A8], ymm0
            0xC5, 0xF8, 0x77,                               // vzeroupper
            0xE8, 0x10, 0x00, 0x00, 0x00,                   // call +0x10
            0xC3
        };
        static const uint8_t kHelper3732[24] = {
            0x0F, 0xB6, 0x99, 0xA6, 0x01, 0x00, 0x00,       // movzx ebx, byte ptr [rcx+0x1A6]
            0x0F, 0xB6, 0xB1, 0xA4, 0x01, 0x00, 0x00,       // movzx esi, byte ptr [rcx+0x1A4]
            0x0F, 0xB6, 0xB9, 0xA5, 0x01, 0x00, 0x00        // movzx edi, byte ptr [rcx+0x1A5]
        };
        vd::SceneObjectLayoutPod l37{};
        std::uintptr_t h37 = 0;
        CHECK(vd::parse_scene_local_xf_body(kSetLocalXf3732, sizeof kSetLocalXf3732, 0x1000u, l37, h37));
        CHECK(vd::parse_scene_inherit_helper(kHelper3732, sizeof kHelper3732, l37));
        CHECK(l37.off_untiled_local_xf == 0x1A8u && l37.off_local_xf == 0x1D0u);
        CHECK(l37.off_inherit_pos == 0x1A4u && l37.off_inherit_rot == 0x1A5u && l37.off_inherit_scale == 0x1A6u);
        CHECK(l37.off_children_ptr == 0x118u && l37.off_children_cnt == 0x120u);

        // Fail-closed on empty/mismatched bytes & Transform44 bounds/tiling
        static const uint8_t kBadScene[32] = {0x90, 0x90, 0x90, 0x90};
        vd::SceneObjectLayoutPod lbad{};
        std::uintptr_t hbad = 0;
        CHECK(!vd::parse_scene_local_xf_body(nullptr, 0, 0, lbad, hbad));
        CHECK(!vd::parse_scene_local_xf_body(kBadScene, sizeof kBadScene, 0x1000u, lbad, hbad));
        CHECK(!lbad.has_inherit && !lbad.has_children);
        CHECK(!vd::follow_jmp_rel32(kBadScene, sizeof kBadScene, 0x1000u, hbad));
        CHECK(!vd::parse_scene_parent_world_body(kBadScene, sizeof kBadScene, 0x1000u, hbad));
        CHECK(!vd::validate_scene_socket_world_body(kBadScene, sizeof kBadScene, 0x1000u, 0x2000u));

        vd::Transform44Pod xf_tile = vd::make_transform44(2505.5f, 12.25f, -1502.5f, 0, 0, 0, 1, 1, 1, 1);
        CHECK(vd::valid_transform44(xf_tile));
        float wx = 0, wy = 0, wz = 0;
        vd::transform44_world_pos(xf_tile, wx, wy, wz);
        CHECK(std::fabs(wx - 2505.5f) < 1e-3f && std::fabs(wy - 12.25f) < 1e-3f && std::fabs(wz + 1502.5f) < 1e-3f);
        vd::Transform44Pod xf_zero_q = xf_tile;
        xf_zero_q.quat[3] = 0.0f;
        CHECK(!vd::valid_transform44(xf_zero_q));
    }

    // 5. StringInfoManager dynamic layout derivation (1.0.0.3732 & 1.0.0.3840)
    {
        // Exact 1.0.0.3840 ID 112 (0x3E5270) wrapper and 0x3EABD0 body bytes
        static const uint8_t kWrap3840[40] = {
            0x48, 0x83, 0xEC, 0x28, 0x0F, 0xB7, 0x11, 0x48, 0x8B, 0x0D, 0x32, 0xCF, 0x00, 0x07, 0xE8, 0x4D,
            0x59, 0x00, 0x00, 0x48, 0x8B, 0x0D, 0x3E, 0x0D, 0xFA, 0x06, 0x48, 0x85, 0xC0, 0x48, 0x0F, 0x45,
            0xC8, 0x48, 0x8B, 0xC1, 0x48, 0x83, 0xC4, 0x28
        };
        static const uint8_t kBody3840[312] = {
            0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20, 0x57,
            0x48, 0x83, 0xEC, 0x30, 0x8B, 0xEA, 0x48, 0x8B, 0xF1, 0x3B, 0x51, 0x20, 0x0F, 0x83, 0x0E, 0x01,
            0x00, 0x00, 0x48, 0x8B, 0x49, 0x08, 0xE8, 0xF5, 0x60, 0x54, 0x02, 0x84, 0xC0, 0x0F, 0x84, 0xFD,
            0x00, 0x00, 0x00, 0x48, 0x8D, 0x3C, 0x6D, 0x00, 0x00, 0x00, 0x00, 0x48, 0x03, 0xFD, 0x48, 0xC1,
            0xE7, 0x04, 0x48, 0x03, 0x7E, 0x18, 0x48, 0x8B, 0x46, 0x08, 0x80, 0x78, 0x18, 0x00, 0x0F, 0x84,
            0xD6, 0x00, 0x00, 0x00, 0x80, 0x78, 0x20, 0x00, 0x0F, 0x85, 0xCC, 0x00, 0x00, 0x00, 0x80, 0x78,
            0x21, 0x00, 0x0F, 0x85, 0xC2, 0x00, 0x00, 0x00, 0xE8, 0x73, 0xDC, 0xFF, 0xFF, 0x48, 0x8B, 0xD8,
            0x48, 0x89, 0x44, 0x24, 0x20, 0xC6, 0x44, 0x24, 0x28, 0x01, 0xB8, 0x01, 0x00, 0x00, 0x00, 0xF0,
            0x0F, 0xC1, 0x43, 0x08, 0xFF, 0xC0, 0x8B, 0x4B, 0x0C, 0xC1, 0xE9, 0x1F, 0x84, 0xC9, 0x75, 0x0F,
            0x83, 0xF8, 0x01, 0x0F, 0x94, 0xC2, 0x48, 0x8B, 0x03, 0x48, 0x8B, 0xCB, 0xFF, 0x50, 0x30, 0xF7,
            0x43, 0x0C, 0x00, 0x00, 0x00, 0x40, 0x74, 0x04, 0xF0, 0xFF, 0x43, 0x0C, 0x48, 0x8B, 0x03, 0x33,
            0xD2, 0x48, 0x8B, 0xCB, 0xFF, 0x50, 0x18, 0x90, 0x48, 0x83, 0x7F, 0x20, 0x00, 0x75, 0x1A, 0x44,
            0x0F, 0xB7, 0xC5, 0x48, 0x8D, 0x54, 0x24, 0x48, 0x48, 0x8B, 0xCE, 0xE8, 0xA0, 0x21, 0x00, 0x00,
            0x83, 0x38, 0x00, 0x74, 0x04, 0x33, 0xFF, 0xEB, 0x13, 0xE8, 0x52, 0xA9, 0x2D, 0x01, 0x48, 0x05,
            0x30, 0x75, 0x00, 0x00, 0x48, 0x89, 0x47, 0x28, 0x48, 0x8B, 0x7F, 0x20, 0x48, 0x8B, 0x03, 0x33,
            0xD2, 0x48, 0x8B, 0xCB, 0xFF, 0x50, 0x20, 0xB8, 0xFF, 0xFF, 0xFF, 0xFF, 0xF0, 0x0F, 0xC1, 0x43,
            0x08, 0x83, 0xF8, 0x01, 0x75, 0x12, 0xF7, 0x43, 0x0C, 0x00, 0x00, 0x00, 0x40, 0x74, 0x16, 0x48,
            0x8B, 0x03, 0x48, 0x8B, 0xCB, 0xFF, 0x50, 0x40, 0xF7, 0x43, 0x0C, 0x00, 0x00, 0x00, 0x40, 0x74,
            0x04, 0xF0, 0xFF, 0x4B, 0x0C, 0x48, 0x8B, 0xC7, 0xEB, 0x08, 0x48, 0x8B, 0x47, 0x20, 0xEB, 0x02,
            0x33, 0xC0, 0x48, 0x8B, 0x5C, 0x24, 0x40, 0x48
        };
        std::uintptr_t wtarget = 0;
        bool is_jmp = true;
        CHECK(vd::parse_string_get_by_row_wrapper(kWrap3840, sizeof kWrap3840, 0x3E5270u, wtarget, is_jmp));
        CHECK(!is_jmp && wtarget == 0x3EABD0u);
        vd::StringTableLayoutPod st38{};
        CHECK(vd::parse_string_table_body(kBody3840, sizeof kBody3840, st38));
        CHECK(st38.valid && st38.off_entries == 0x18u && st38.off_count == 0x20u);
        CHECK(st38.entry_stride == 0x30u && st38.off_entry_row == 0x20u);

        // 1.0.0.3732 E9 jmp thunk + 0x18-byte entry body
        static const uint8_t kWrap3732Jmp[5] = {0xE9, 0x00, 0x10, 0x00, 0x00};
        std::uintptr_t jtarget = 0;
        CHECK(vd::parse_string_get_by_row_wrapper(kWrap3732Jmp, sizeof kWrap3732Jmp, 0x3D9A30u, jtarget, is_jmp));
        CHECK(is_jmp && jtarget == 0x3DAA35u);
        static const uint8_t kBody3732[48] = {
            0x48, 0x83, 0xEC, 0x30,
            0x3B, 0x51, 0x28,                               // cmp edx, [rcx+0x28]
            0x48, 0x8D, 0x3C, 0x6D, 0x00, 0x00, 0x00, 0x00, // lea rdi, [rbp*2]
            0x48, 0x03, 0xFD,                               // add rdi, rbp
            0x48, 0xC1, 0xE7, 0x03,                         // shl rdi, 3
            0x48, 0x03, 0x7E, 0x20,                         // add rdi, [rsi+0x20]
            0x48, 0x8B, 0x47, 0x08,                         // mov rax, [rdi+0x08]
            0x48, 0x83, 0xC4, 0x30, 0xC3,
            0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
        };
        vd::StringTableLayoutPod st37{};
        CHECK(vd::parse_string_table_body(kBody3732, sizeof kBody3732, st37));
        CHECK(st37.valid && st37.off_entries == 0x20u && st37.off_count == 0x28u);
        CHECK(st37.entry_stride == 0x18u && st37.off_entry_row == 0x08u);

        // Fail-closed on empty/invalid bytes
        static const uint8_t kBadStr[64] = {0x48, 0x83, 0xEC, 0x20, 0xC3};
        vd::StringTableLayoutPod st_bad{};
        CHECK(!vd::parse_string_table_body(nullptr, 0, st_bad));
        CHECK(!vd::parse_string_table_body(kBadStr, sizeof kBadStr, st_bad));
        CHECK(!st_bad.valid);
    }

    // 6. MeshSet part:<Name>[/<SubSocket>] specifier parsing
    {
        std::string_view part, sub;
        CHECK(vd::parse_part_socket_spec("part:MainWeapon", part, sub));
        CHECK(part == "MainWeapon" && sub.empty());
        CHECK(vd::parse_part_socket_spec("part:MainWeapon/FX_Trail_00_Socket", part, sub));
        CHECK(part == "MainWeapon" && sub == "FX_Trail_00_Socket");
        CHECK(!vd::parse_part_socket_spec("Bip_Weapon_R", part, sub));
        CHECK(!vd::parse_part_socket_spec("part:", part, sub));
        CHECK(!vd::parse_part_socket_spec("part:/FX_Trail_00_Socket", part, sub));
        CHECK(!vd::parse_part_socket_spec("part:MainWeapon/", part, sub));
    }

    // 7. Live weapon MeshSet alias classification and part name parsing
    {
        CHECK(vd::parse_part_alias_name("@MainWeapon") == vd::PartAliasKind::MainWeapon);
        CHECK(vd::parse_part_alias_name("@mainweapon") == vd::PartAliasKind::MainWeapon);
        CHECK(vd::parse_part_alias_name("@SubWeapon") == vd::PartAliasKind::SubWeapon);
        CHECK(vd::parse_part_alias_name("@RangedWeapon") == vd::PartAliasKind::RangedWeapon);
        CHECK(vd::parse_part_alias_name("cd_phm_01_sword_0081_r") == vd::PartAliasKind::None);

        const auto sw = vd::classify_weapon_part_alias("cd_phm_01_sword_0081_r", "MainWeapon_Sword_R_Socket", "");
        CHECK(sw.kind == vd::PartAliasKind::MainWeapon && sw.score == 105);
        const auto sw2 = vd::classify_weapon_part_alias("cd_phm_02_sword_0009", "", "");
        CHECK(sw2.kind == vd::PartAliasKind::MainWeapon && sw2.score == 55);
        const auto dag = vd::classify_weapon_part_alias("cd_phm_01_dagger_0055_r", "", "");
        CHECK(dag.kind == vd::PartAliasKind::MainWeapon && dag.score == 50);
        CHECK(sw2.score > dag.score);
        const auto dag_sock = vd::classify_weapon_part_alias("cd_phm_01_dagger_0055_r", "MainWeapon_Sword_R_Socket", "");
        CHECK(dag_sock.kind == vd::PartAliasKind::MainWeapon && dag_sock.score == 100 && sw.score > dag_sock.score);
        const auto axe = vd::classify_weapon_part_alias("cd_t0000_axe_0001", "", "");
        CHECK(axe.kind == vd::PartAliasKind::MainWeapon && axe.score == 55);
        const auto sh = vd::classify_weapon_part_alias("cd_phm_03_shield_0114", "SubWeapon_Shield_L_Socket", "");
        CHECK(sh.kind == vd::PartAliasKind::SubWeapon && sh.score == 100);
        const auto bow = vd::classify_weapon_part_alias("cd_phm_04_bow_0012", "", "Bag_Bow_Socket");
        CHECK(bow.kind == vd::PartAliasKind::RangedWeapon && bow.score == 100);
        CHECK(vd::classify_weapon_part_alias("cd_phm_01_sword_0081_case", "MainWeapon_Sword_R_Socket", "").kind == vd::PartAliasKind::None);
        CHECK(vd::classify_weapon_part_alias("cd_phm_00_ub_00_0376", "", "").kind == vd::PartAliasKind::None);
        CHECK(vd::classify_weapon_part_alias("cd_phm_00_hel_00_0361_d", "", "").kind == vd::PartAliasKind::None);
        CHECK(vd::classify_weapon_part_alias("cd_phm_00_hair_0001", "", "").kind == vd::PartAliasKind::None);
    }

    // 8. EffectSpawnDesc dynamic layout derivation (1.0.0.4014 +8 shift vs legacy 1.0.0.3850)
    {
        static const uint8_t kDtorThunk4014[16] = {
            0xE9, 0x3B, 0x85, 0x41, 0x08, 0x1B, 0x80, 0xB3,
            0x98, 0x30, 0x6D, 0x63, 0x87, 0xDA, 0x3D, 0x0F
        };
        static const uint8_t kDtorBody4014[160] = {
            0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20, 0x48,
            0x89, 0x4C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCB, 0x48, 0x8B, 0xB9, 0xB8,
            0x01, 0x00, 0x00, 0xBD, 0x0E, 0x02, 0x00, 0x00, 0x48, 0x85, 0xFF, 0x74, 0x27, 0xE8, 0x4E, 0x21,
            0xC9, 0xF8, 0x65, 0x48, 0x8B, 0x04, 0x25, 0x58, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x10, 0x48, 0x89,
            0xF9, 0x80, 0x7C, 0x15, 0x00, 0x00, 0x74, 0x07, 0xE8, 0x03, 0x63, 0x37, 0xFC, 0xEB, 0x05, 0xE8,
            0xFC, 0x61, 0x37, 0xFC, 0x31, 0xF6, 0x48, 0x89, 0xB3, 0xB8, 0x01, 0x00, 0x00, 0x48, 0x89, 0xB3,
            0xC0, 0x01, 0x00, 0x00, 0x48, 0x8D, 0x8B, 0xA0, 0x01, 0x00, 0x00, 0xE8, 0xE0, 0x68, 0xA3, 0xF7,
            0x90, 0x48, 0x8D, 0x8B, 0x88, 0x00, 0x00, 0x00, 0xE8, 0x73, 0x52, 0xB7, 0xF7, 0x90, 0x48, 0x8D,
            0x8B, 0x80, 0x00, 0x00, 0x00, 0xE8, 0xC6, 0x68, 0xA3, 0xF7, 0x90, 0x48, 0x8B, 0x7B, 0x68, 0x48,
            0x85, 0xFF, 0x74, 0x35, 0xE8, 0xE7, 0x20, 0xC9, 0xF8, 0x65, 0x48, 0x8B, 0x04, 0x25, 0x58, 0x00
        };
        static const uint8_t kCtorBody4014[224] = {
            0x48, 0x89, 0x4C, 0x24, 0x08, 0x48, 0x83, 0xEC, 0x28, 0x4C, 0x8B, 0xC1, 0x45, 0x33, 0xC9, 0x4C,
            0x89, 0x09, 0x4C, 0x89, 0x49, 0x08, 0x4C, 0x89, 0x49, 0x10, 0x4C, 0x89, 0x49, 0x18, 0x4C, 0x89,
            0x49, 0x20, 0x4C, 0x89, 0x49, 0x28, 0x4C, 0x89, 0x49, 0x30, 0xC7, 0x41, 0x38, 0x00, 0xFF, 0x00,
            0x00, 0xC7, 0x41, 0x3C, 0x01, 0x00, 0x00, 0x00, 0xC7, 0x41, 0x40, 0x01, 0x00, 0x00, 0x00, 0x44,
            0x88, 0x49, 0x44, 0x4C, 0x89, 0x49, 0x48, 0x4C, 0x89, 0x49, 0x50, 0x4C, 0x89, 0x49, 0x58, 0xC7,
            0x41, 0x60, 0x00, 0x00, 0x80, 0x3F, 0x4C, 0x89, 0x49, 0x68, 0x4C, 0x89, 0x49, 0x70, 0x4C, 0x89,
            0x49, 0x78, 0x4C, 0x89, 0x89, 0x80, 0x00, 0x00, 0x00, 0x48, 0x81, 0xC1, 0x88, 0x00, 0x00, 0x00,
            0xE8, 0xDB, 0xE2, 0x7B, 0x02, 0x90, 0x4D, 0x89, 0x88, 0xA0, 0x01, 0x00, 0x00, 0x45, 0x89, 0x88,
            0xA8, 0x01, 0x00, 0x00, 0x49, 0xC7, 0x80, 0xAC, 0x01, 0x00, 0x00, 0x00, 0x00, 0x80, 0x3F, 0x45,
            0x89, 0x88, 0xB4, 0x01, 0x00, 0x00, 0x4D, 0x89, 0x88, 0xB8, 0x01, 0x00, 0x00, 0x4D, 0x89, 0x88,
            0xC0, 0x01, 0x00, 0x00, 0x4D, 0x89, 0x88, 0xC8, 0x01, 0x00, 0x00, 0x4D, 0x89, 0x88, 0xD0, 0x01,
            0x00, 0x00, 0x4D, 0x89, 0x88, 0xD8, 0x01, 0x00, 0x00, 0x41, 0xC7, 0x80, 0xE0, 0x01, 0x00, 0x00,
            0x00, 0xFF, 0x00, 0x01, 0x45, 0x88, 0x88, 0xE4, 0x01, 0x00, 0x00, 0x49, 0x8B, 0xC0, 0x48, 0x83,
            0xC4, 0x28, 0xC3, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC
        };

        std::uintptr_t dtor_target = 0;
        CHECK(vd::follow_jmp_rel32(kDtorThunk4014, sizeof kDtorThunk4014, 0x59E950u, dtor_target));
        CHECK(dtor_target == 0x89B6E90u);

        vd::EffectSpawnDescLayoutPod d40{}, c40{}, combined40{};
        CHECK(vd::parse_effect_spawn_desc_dtor(kDtorBody4014, sizeof kDtorBody4014, d40));
        CHECK(vd::parse_effect_spawn_desc_ctor(kCtorBody4014, sizeof kCtorBody4014, c40));
        CHECK(d40.valid && d40.off_target_weak_ref == 0x1A0u && d40.off_target_bone_id == 0x1A8u);
        CHECK(d40.off_tail_scale == 0x1ACu && d40.off_tail_flags == 0x1E0u);
        CHECK(vd::combine_effect_spawn_desc_layouts(true, d40, true, c40, combined40));
        CHECK(combined40.valid && combined40.off_target_weak_ref == 0x1A0u && combined40.off_tail_flags == 0x1E0u);

        // Legacy 1.0.0.3850 fixture (+0x198 target_weak_ref, +0x1A0 bone, +0x1A4 tail_scale, +0x1D8 tail_flags)
        static const uint8_t kDtorBody3850[48] = {
            0x48, 0x8D, 0x8B, 0x98, 0x01, 0x00, 0x00, 0xE8, 0x00, 0x00, 0x00, 0x00,
            0x48, 0x8D, 0x8B, 0x88, 0x00, 0x00, 0x00, 0xE8, 0x00, 0x00, 0x00, 0x00,
            0x48, 0x8D, 0x8B, 0x80, 0x00, 0x00, 0x00, 0xE8, 0x00, 0x00, 0x00, 0x00,
            0xC3
        };
        static const uint8_t kCtorBody3850[64] = {
            0x49, 0xC7, 0x80, 0xA4, 0x01, 0x00, 0x00, 0x00, 0x00, 0x80, 0x3F,
            0x41, 0xC7, 0x80, 0xD8, 0x01, 0x00, 0x00, 0x00, 0xFF, 0x00, 0x01,
            0xC3
        };
        vd::EffectSpawnDescLayoutPod d38{}, c38{}, combined38{}, single_dtor{}, single_ctor{}, mismatch{};
        CHECK(vd::parse_effect_spawn_desc_dtor(kDtorBody3850, sizeof kDtorBody3850, d38));
        CHECK(vd::parse_effect_spawn_desc_ctor(kCtorBody3850, sizeof kCtorBody3850, c38));
        CHECK(vd::combine_effect_spawn_desc_layouts(true, d38, true, c38, combined38));
        CHECK(combined38.valid && combined38.off_target_weak_ref == 0x198u && combined38.off_target_bone_id == 0x1A0u);
        CHECK(combined38.off_tail_scale == 0x1A4u && combined38.off_tail_flags == 0x1D8u);
        CHECK(vd::combine_effect_spawn_desc_layouts(true, d40, false, c38, single_dtor) && single_dtor.off_target_weak_ref == 0x1A0u);
        CHECK(vd::combine_effect_spawn_desc_layouts(false, d40, true, c38, single_ctor) && single_ctor.off_target_weak_ref == 0x198u);

        // Fail-closed on disagreement and invalid byte sequences
        CHECK(!vd::combine_effect_spawn_desc_layouts(true, d40, true, c38, mismatch) && !mismatch.valid);
        static const uint8_t kBadDesc[72] = {0x90, 0x90, 0xC3};
        CHECK(!vd::parse_effect_spawn_desc_dtor(nullptr, 0, mismatch));
        CHECK(!vd::parse_effect_spawn_desc_dtor(kBadDesc, sizeof kBadDesc, mismatch));
        CHECK(!vd::parse_effect_spawn_desc_ctor(nullptr, 0, mismatch));
        CHECK(!vd::parse_effect_spawn_desc_ctor(kBadDesc, sizeof kBadDesc, mismatch));
    }
}

void m2_vfx_v2(const fs::path& root) {
    const auto dir = root / "m2_vfx_v2";
    script(dir, "vfx2_ro", R"lua(
        bsx.on('world_ready', function()
            local av = assert(game.vfx.available())
            assert(av.available and av.can_playback and av.can_restart and av.can_looping and av.can_tether)
            assert(av.can_set_target == false and av.can_gpu_sync == false)
            assert(#assert(game.vfx.active()) == 0)
            assert(game.vfx.spawn == nil and game.vfx.stop_all == nil)
            bsx.log('M2_VFX2_RO_OK')
        end)
    )lua", R"({"name":"Vfx2Ro","version":"1","lua_api":7,"changes":false})");

    script(dir, "vfx2_mod", R"lua(
        local h_loop, h_ctrl, h_gpu, h_l1, h_l2
        local step = 0
        local age_at_pause = 0
        local age_before_zero = 0
        bsx.on('world_ready', function()
            local av = assert(game.vfx.available())
            assert(av.can_playback and av.can_restart and av.can_looping and av.can_tether)
            assert(av.can_set_target == false and av.can_gpu_sync == false)

            h_loop = assert(game.vfx.spawn({
                path = 'effect/magic/fireball_loop.level.effect',
                pos = {1, 2, 3},
                duration = 0.0005,
                speed = 2.0,
                looping = true,
                paused = false,
                target_actor = 0x1002,
                target_bone = 'Head',
            }))
            assert(h_loop.set_target == nil)
            local inf = assert(h_loop:info())
            assert(math.abs(inf.rate - 2.0) < 1e-6 and inf.looping == true and inf.paused == false)
            assert(math.abs(inf.duration - 0.0005) < 1e-6)
            assert(inf.emitter_count == 2 and inf.gpu_emitter_count == 0)
            assert(inf.target_actor == 0x1002 and inf.target_bone == 'Head')
            local act = game.vfx.active()
            assert(#act == 1 and act[1].target_actor == 0x1002 and act[1].target_bone == 'Head')

            h_gpu = assert(game.vfx.spawn('effect/gpu/pure_gpu_embers.system.effect', {pos = {0, 1, 0}}))
            local gi = assert(h_gpu:info())
            assert(gi.cpu_active == false and gi.gpu_active == true and gi.gpu_emitter_count == 1)
            local p_ok, p_err = h_gpu:pause()
            assert(p_ok == nil and string.find(p_err, 'GPU', 1, true))
            local s_ok, s_err = h_gpu:set_speed(2.0)
            assert(s_ok == nil and string.find(s_err, 'GPU', 1, true))
            local l_ok, l_err = h_gpu:set_looping(true)
            assert(l_ok == nil and string.find(l_err, 'GPU', 1, true))
            local gi2 = assert(h_gpu:info())
            assert(gi2.paused == false and gi2.rate == 1.0 and gi2.looping == false)

            -- Spawn-time pure_gpu rejection
            for _, gopts in ipairs({{speed = 2.0}, {paused = true}, {looping = true}}) do
                local g_ok, g_err = game.vfx.spawn('effect/gpu/pure_gpu_embers.system.effect', gopts)
                assert(g_ok == nil and string.find(g_err, 'GPU', 1, true))
            end

            h_l1 = assert(game.vfx.spawn({
                path = 'effect/a.effect',
                attach_actor = 0x1001,
                bone = 'Bip01 Spine1',
                offset = {0.1, 0.2, 0.3},
                rot = {0, 90, 0},
                scale = {1.5, 2.0, 0.5},
            }))
            h_l2 = assert(game.vfx.spawn({
                path = 'effect/b.effect',
                attach_actor = 0x1001,
                socket = 'Weapon_R',
                pos = {0.4, 0.5, 0.6},
                quat = {0, 0, 0, 1},
                scale = {scale_x = 1.0, scale_y = 2.0, scale_z = 3.0},
            }))
            assert(h_l1:set_transform({
                quat = {0, 0, 0.70710678, 0.70710678},
                scale = {2, 3, 4},
                pos = {0.5, 0, 0},
            }) == true)

            -- Dedicated non-wrapping handle for deterministic playback control assertions
            h_ctrl = assert(game.vfx.spawn({
                path = 'effect/magic/fireball_ctrl.level.effect',
                pos = {4, 5, 6},
                duration = 10.0,
                speed = 2.0,
                looping = false,
                paused = false,
            }))

            -- quat takes precedence over rot when both are supplied
            local h_prec = assert(game.vfx.spawn({
                path = 'effect/a.effect',
                quat = {0, 0, 0, 1},
                rot = {90, 45, 30},
            }))
            assert(h_prec:stop() == true)

            -- Float overflow (1e40) and embedded NUL rejections
            local ov1, ov1e = game.vfx.spawn('effect/a.effect', {pos = {1e40, 0, 0}})
            assert(ov1 == nil and type(ov1e) == 'string')
            local ov2, ov2e = game.vfx.spawn('effect/a.effect', {rot = {1e40, 0, 0}})
            assert(ov2 == nil and type(ov2e) == 'string')
            local ov3, ov3e = game.vfx.spawn('effect/a.effect', {quat = {1e40, 0, 0, 1}})
            assert(ov3 == nil and type(ov3e) == 'string')
            local ov4, ov4e = h_l1:set_pos(1e40, 0, 0)
            assert(ov4 == nil and type(ov4e) == 'string')
            local nul_ok, nul_err = game.vfx.spawn('effect/a.effect', {attach_actor = 0x1001, bone = 'Head\000Bad'})
            assert(nul_ok == nil and type(nul_err) == 'string')

            step = 1
            bsx.log('M2_VFX2_SPAWN_OK')
        end)

        bsx.on('frame', function()
            if step == 0 then return end
            step = step + 1
            if step == 8 then
                -- Dedicated short-duration looping handle wrapped at least once and stayed alive in [0, duration)
                assert(h_loop:alive() == true)
                local inf = assert(h_loop:info())
                assert(inf.age >= 0.0 and inf.age < 0.0005)
                assert(h_loop:set_looping(false) == true)
                assert(assert(h_loop:info()).looping == false)

                -- Non-wrapping playback handle: pause() freezes age
                assert(h_ctrl:alive() == true)
                assert(h_ctrl:pause() == true)
                age_at_pause = assert(h_ctrl:info()).age
                assert(age_at_pause > 0.0 and age_at_pause < 10.0)
                assert(assert(h_ctrl:info()).paused == true)
            elseif step == 12 then
                -- Paused: age remained frozen
                assert(math.abs(assert(h_ctrl:info()).age - age_at_pause) < 1e-6)
                assert(h_ctrl:resume() == true)
                assert(assert(h_ctrl:info()).paused == false)
            elseif step == 15 then
                -- Resumed on non-wrapping handle: age advanced strictly monotonically
                assert(assert(h_ctrl:info()).age > age_at_pause)
                assert(h_ctrl:set_speed(0.5) == true)
                assert(math.abs(assert(h_ctrl:info()).rate - 0.5) < 1e-6)
                for _, bad in ipairs({-1, 101, 0/0, 'fast'}) do
                    local ok, err = h_ctrl:set_speed(bad)
                    assert(ok == nil and type(err) == 'string')
                end
                assert(h_ctrl:restart() == true)
                assert(assert(h_ctrl:info()).age == 0.0)
            elseif step == 18 then
                age_before_zero = assert(h_ctrl:info()).age
                assert(age_before_zero > 0.0)
                assert(h_ctrl:set_speed(0.0) == true)
                assert(math.abs(assert(h_ctrl:info()).rate) < 1e-6)
            elseif step == 22 then
                -- Speed 0.0 freezes age
                assert(math.abs(assert(h_ctrl:info()).age - age_before_zero) < 1e-6)
            elseif step == 35 then
                -- Short-duration handle after set_looping(false) expired cleanly
                assert(h_loop:alive() == false and h_loop:info() == nil)
                -- Stopped/inactive handle rejects all playback controls
                assert(h_ctrl:stop() == true)
                assert(h_ctrl:alive() == false and h_ctrl:info() == nil)
                for _, fn in ipairs({
                    function() return h_ctrl:set_speed(1.0) end,
                    function() return h_ctrl:pause() end,
                    function() return h_ctrl:resume() end,
                    function() return h_ctrl:restart() end,
                    function() return h_ctrl:set_looping(true) end,
                }) do
                    local ok, err = fn()
                    assert(ok == nil and type(err) == 'string')
                end
                bsx.log('M2_VFX2_LIFECYCLE_OK')
            end
        end)
    )lua", R"({"name":"Vfx2Mod","version":"1","lua_api":7,"changes":true})");

    struct Vfx2Entry {
        uint64_t id = 0;
        std::string path;
        std::uintptr_t attach_actor = 0;
        std::string bone;
        float x = 0.0f, y = 0.0f, z = 0.0f;
        float offset_x = 0.0f, offset_y = 0.0f, offset_z = 0.0f;
        float qx = 0.0f, qy = 0.0f, qz = 0.0f, qw = 1.0f;
        float scale_x = 1.0f, scale_y = 1.0f, scale_z = 1.0f;
        bool has_duration = false;
        float duration = 2.5f;
        float remaining = 0.0f;
        float age = 0.0f;
        float rate = 1.0f;
        bool looping = false;
        bool paused = false;
        bool pure_gpu = false;
        std::uintptr_t target_actor = 0;
        std::string target_bone;
    };
    struct Vfx2MockState {
        uint64_t next_id = 1;
        std::vector<Vfx2Entry> entries;
        std::vector<VfxSpawnParams> spawns;
        std::vector<VfxTransformParams> transforms;
        int stop_handles_calls = 0;
        std::size_t stopped_on_cleanup = 0;
    };
    static Vfx2MockState s_m;
    s_m = {};

    ServerCommandsFixture fix;
    auto reqs = fix.requirements();
    reqs.vfx_availability = [](void*) -> VfxAvailability {
        return {true, true, true, true, true, true, "", true, true, true, true, false, false};
    };
    reqs.vfx_spawn = [](void*, const VfxSpawnParams& p, uint64_t& id, std::string& err) -> bool {
        const bool pure_gpu = (p.path.find("pure_gpu") != std::string::npos);
        if (pure_gpu && ((p.has_speed && p.speed != 1.0f) || p.paused)) {
            err = "pure GPU-driven effect clock cannot be paused or speed-scaled";
            return false;
        }
        if (pure_gpu && p.has_looping) {
            err = "pure GPU-driven effect cannot override looping";
            return false;
        }
        id = s_m.next_id++;
        s_m.spawns.push_back(p);
        Vfx2Entry e{};
        e.id = id;
        e.path = p.path;
        e.attach_actor = p.attach_actor;
        e.bone = p.bone;
        e.x = p.x; e.y = p.y; e.z = p.z;
        e.offset_x = p.offset_x; e.offset_y = p.offset_y; e.offset_z = p.offset_z;
        e.qx = p.qx; e.qy = p.qy; e.qz = p.qz; e.qw = p.qw;
        e.scale_x = p.scale_x; e.scale_y = p.scale_y; e.scale_z = p.scale_z;
        e.has_duration = (p.duration > 0.0f);
        e.duration = (p.duration > 0.0f) ? p.duration : 2.5f;
        e.remaining = p.duration;
        e.rate = p.has_speed ? p.speed : 1.0f;
        e.looping = p.has_looping ? p.looping : false;
        e.paused = p.paused;
        e.pure_gpu = pure_gpu;
        e.target_actor = p.target_actor;
        e.target_bone = p.target_bone;
        s_m.entries.push_back(std::move(e));
        return true;
    };
    reqs.vfx_set_transform = [](void*, uint64_t id, const VfxTransformParams& xf, std::string&) -> bool {
        s_m.transforms.push_back(xf);
        for (auto& e : s_m.entries) if (e.id == id) {
            if (xf.has_pos) { e.x = xf.x; e.y = xf.y; e.z = xf.z; }
            if (xf.has_rot) { e.qx = xf.qx; e.qy = xf.qy; e.qz = xf.qz; e.qw = xf.qw; }
            if (xf.has_scale) { e.scale_x = xf.scale_x; e.scale_y = xf.scale_y; e.scale_z = xf.scale_z; }
            return true;
        }
        return false;
    };
    reqs.vfx_set_playback = [](void*, uint64_t id, bool has_speed, float speed,
                               bool has_paused, bool paused, std::string& err) -> bool {
        for (auto& e : s_m.entries) if (e.id == id) {
            if (e.pure_gpu) {
                err = "pure GPU-driven effect clock cannot be paused or speed-scaled";
                return false;
            }
            if (has_speed) e.rate = speed;
            if (has_paused) e.paused = paused;
            return true;
        }
        err = "effect handle is inactive";
        return false;
    };
    reqs.vfx_restart = [](void*, uint64_t id, std::string& err) -> bool {
        for (auto& e : s_m.entries) if (e.id == id) {
            e.age = 0.0f;
            if (e.has_duration) e.remaining = e.duration;
            return true;
        }
        err = "effect handle is inactive";
        return false;
    };
    reqs.vfx_set_looping = [](void*, uint64_t id, bool looping, std::string& err) -> bool {
        for (auto& e : s_m.entries) if (e.id == id) {
            if (e.pure_gpu) {
                err = "pure GPU-driven effect cannot override looping";
                return false;
            }
            e.looping = looping;
            return true;
        }
        err = "effect handle is inactive";
        return false;
    };
    reqs.vfx_stop = [](void*, uint64_t id, float, std::string&) -> bool {
        for (std::size_t i = 0; i < s_m.entries.size(); ++i) {
            if (s_m.entries[i].id == id) {
                s_m.entries.erase(s_m.entries.begin() + static_cast<std::ptrdiff_t>(i));
                return true;
            }
        }
        return false;
    };
    reqs.vfx_is_alive = [](void*, uint64_t id) -> bool {
        for (const auto& e : s_m.entries) if (e.id == id) return true;
        return false;
    };
    reqs.vfx_list_active = [](void*, const std::vector<uint64_t>& ids, std::vector<VfxActiveInfo>& out) -> bool {
        out.clear();
        for (uint64_t id : ids) {
            for (const auto& e : s_m.entries) if (e.id == id) {
                VfxActiveInfo info{};
                info.id = e.id;
                info.path = e.path;
                info.alive = true;
                info.attach_actor = e.attach_actor;
                info.bone = e.bone;
                info.x = e.x; info.y = e.y; info.z = e.z;
                info.scale = e.scale_x;
                info.prepared = true;
                info.attached = (e.attach_actor != 0);
                info.cpu_active = !e.pure_gpu;
                info.gpu_active = e.pure_gpu;
                info.age = e.age;
                info.duration = e.duration;
                info.rate = e.rate;
                info.looping = e.looping;
                info.paused = e.paused;
                info.emitter_count = e.pure_gpu ? 1u : 2u;
                info.gpu_emitter_count = e.pure_gpu ? 1u : 0u;
                info.target_actor = e.target_actor;
                info.target_bone = e.target_bone;
                out.push_back(std::move(info));
            }
        }
        return true;
    };
    reqs.vfx_tick = [](void*, float dt) {
        for (std::size_t i = s_m.entries.size(); i > 0; --i) {
            auto& e = s_m.entries[i - 1];
            if (e.paused) continue;
            const float step = dt * e.rate;
            e.age += step;
            if (e.has_duration) {
                e.remaining -= step;
                if (e.remaining <= 0.0f) {
                    if (e.looping) {
                        if (e.duration > 0.0f) {
                            e.age = std::fmod(e.age, e.duration);
                            e.remaining = e.duration - e.age;
                        } else {
                            e.age = 0.0f;
                            e.remaining = 0.0f;
                        }
                    } else {
                        s_m.entries.erase(s_m.entries.begin() + static_cast<std::ptrdiff_t>(i - 1));
                    }
                }
            }
        }
    };
    reqs.vfx_stop_handles = [](void*, const std::vector<uint64_t>& ids, float) {
        ++s_m.stop_handles_calls;
        s_m.stopped_on_cleanup += ids.size();
        for (uint64_t id : ids) {
            for (std::size_t i = 0; i < s_m.entries.size(); ++i) {
                if (s_m.entries[i].id == id) {
                    s_m.entries.erase(s_m.entries.begin() + static_cast<std::ptrdiff_t>(i));
                    break;
                }
            }
        }
    };

    Fake fake;
    fake.settings["ServerCommands"] = 1;
    approve(fake, dir, "vfx2_mod");
    {
        Host host(fake.api, dir, reqs, configured_limits(fake.api));
        CHECK(host.start());
        bsx_world_ready_event wr{sizeof wr, 1, nullptr, 0, 1};
        fake.frame(1);
        fake.send(BSX_EVENT_WORLD_READY, &wr);
        for (uint64_t f = 2; f <= 38; ++f) fake.frame(f);
        CHECK(fake.logged("M2_VFX2_RO_OK"));
        CHECK(fake.logged("M2_VFX2_SPAWN_OK"));
        CHECK(fake.logged("M2_VFX2_LIFECYCLE_OK"));
        CHECK(s_m.spawns.size() == 6);
        // Verify multi-layer socket spawn params (l1: offset + rot, l2: socket alias + pos->offset reconciliation + scale table)
        CHECK(s_m.spawns[2].attach_actor == 0x1001 && s_m.spawns[2].bone == "Bip01 Spine1");
        CHECK(std::fabs(s_m.spawns[2].offset_x - 0.1f) < 1e-4f && std::fabs(s_m.spawns[2].offset_y - 0.2f) < 1e-4f);
        CHECK(std::fabs(s_m.spawns[2].qy - 0.70710678f) < 1e-3f && std::fabs(s_m.spawns[2].qw - 0.70710678f) < 1e-3f);
        CHECK(std::fabs(s_m.spawns[2].scale_x - 1.5f) < 1e-4f && std::fabs(s_m.spawns[2].scale_y - 2.0f) < 1e-4f &&
              std::fabs(s_m.spawns[2].scale_z - 0.5f) < 1e-4f);
        CHECK(s_m.spawns[3].attach_actor == 0x1001 && s_m.spawns[3].bone == "Weapon_R");
        CHECK(std::fabs(s_m.spawns[3].offset_x - 0.4f) < 1e-4f && std::fabs(s_m.spawns[3].offset_z - 0.6f) < 1e-4f);
        CHECK(std::fabs(s_m.spawns[3].scale_z - 3.0f) < 1e-4f);
        CHECK(s_m.spawns[4].has_speed && std::fabs(s_m.spawns[4].speed - 2.0f) < 1e-4f &&
              s_m.spawns[4].has_looping && !s_m.spawns[4].looping);
        // Verify quat takes precedence over rot when both are supplied
        CHECK(s_m.spawns[5].has_rot &&
              std::fabs(s_m.spawns[5].qx) < 1e-4f && std::fabs(s_m.spawns[5].qy) < 1e-4f &&
              std::fabs(s_m.spawns[5].qz) < 1e-4f && std::fabs(s_m.spawns[5].qw - 1.0f) < 1e-4f);
        CHECK(s_m.transforms.size() == 1);
        CHECK(std::fabs(s_m.transforms[0].qz - 0.70710678f) < 1e-3f && std::fabs(s_m.transforms[0].scale_y - 3.0f) < 1e-4f);
        // Remaining 3 handles: h_gpu, h_l1, h_l2
        CHECK(s_m.entries.size() == 3);
    }
    CHECK(s_m.stop_handles_calls >= 1);
    CHECK(s_m.stopped_on_cleanup == 3);
    CHECK(s_m.entries.empty());

    // Adversarial Subtest: path NUL/length/whitespace, 0.01 scale, partial scale_x,
    // expired :stop() parity, stale handles, 64-cap + slot reuse, and attach_actor/sockets/offset parity.
    {
        const auto dir2 = root / "m2_vfx_v2_adv";
        script(dir2, "vfx2_adv", R"lua(
            local h_exp1, h_exp2
            local step = 0
            bsx.on('world_ready', function()
                -- 1. Path validation: embedded NUL, >256 bytes, whitespace-only (both forms)
                for _, bad_path in ipairs({
                    'effect/a.effect\000bad',
                    string.rep('a', 257),
                    '   \t\n ',
                }) do
                    local ok1, err1 = game.vfx.spawn(bad_path)
                    assert(ok1 == nil and type(err1) == 'string')
                    local ok2, err2 = game.vfx.spawn({ path = bad_path })
                    assert(ok2 == nil and type(err2) == 'string')
                end

                -- 2. Minimum scale 0.01 preserved
                local h_min = assert(game.vfx.spawn('effect/a.effect', { scale = 0.01 }))
                assert(math.abs(assert(h_min:info()).scale - 0.01) < 1e-4)
                assert(h_min:stop() == true)

                -- 3. Partial scale_x rejected in both spawn and set_transform
                local h_tmp = assert(game.vfx.spawn('effect/a.effect', { scale = 2.0 }))
                local ps_ok, ps_err = game.vfx.spawn('effect/a.effect', { scale_x = 2.0 })
                assert(ps_ok == nil and type(ps_err) == 'string')
                local pt_ok, pt_err = h_tmp:set_transform({ scale_x = 2.0 })
                assert(pt_ok == nil and type(pt_err) == 'string')
                assert(math.abs(assert(h_tmp:info()).scale - 2.0) < 1e-4)
                assert(h_tmp:stop() == true)

                -- 4. attach_actor / sockets validation + offset precedence over pos
                local ia_ok, ia_err = game.vfx.spawn('effect/a.effect', { attach_actor = 999999 })
                assert(ia_ok == nil and type(ia_err) == 'string')
                local is_ok, is_err = game.vfx.sockets(999999)
                assert(is_ok == nil and type(is_err) == 'string')
                local h_off = assert(game.vfx.spawn('effect/a.effect', {
                    attach_actor = 0x1001,
                    pos = { 10, 20, 30 },
                    offset = { 1, 2, 3 },
                }))
                local oinf = assert(h_off:info())
                assert(math.abs(oinf.x - 1) < 1e-4 and math.abs(oinf.y - 2) < 1e-4 and math.abs(oinf.z - 3) < 1e-4)
                assert(h_off:stop() == true)

                -- 5. Stale handle rejections across all control methods
                local h_stale = assert(game.vfx.spawn('effect/a.effect'))
                assert(h_stale:stop() == true)
                assert(h_stale:alive() == false and h_stale:info() == nil)
                local ss, sse = h_stale:stop()
                assert(ss == false and sse == nil)
                for _, fn in ipairs({
                    function() return h_stale:pause() end,
                    function() return h_stale:resume() end,
                    function() return h_stale:restart() end,
                    function() return h_stale:set_looping(true) end,
                    function() return h_stale:set_speed(1.5) end,
                    function() return h_stale:set_pos(0, 0, 0) end,
                    function() return h_stale:set_transform({ x = 1, y = 1, z = 1 }) end,
                }) do
                    local ok, err = fn()
                    assert(ok == nil and type(err) == 'string')
                end

                -- 6. Two short-duration handles to test pruned vs unpruned expired :stop()
                h_exp1 = assert(game.vfx.spawn('effect/a.effect', { duration = 0.0005 }))
                h_exp2 = assert(game.vfx.spawn('effect/a.effect', { duration = 0.0005 }))
                step = 1
                bsx.log('M2_VFX2_ADV_SPAWN_OK')
            end)

            bsx.on('frame', function()
                if step == 0 then return end
                step = step + 1
                if step == 6 then
                    -- Unpruned natural expiry: stop() without prior :alive()
                    local s1, e1 = h_exp1:stop()
                    assert(s1 == false and e1 == nil)
                    -- Pruned natural expiry: :alive() first, then :stop()
                    assert(h_exp2:alive() == false)
                    local s2, e2 = h_exp2:stop()
                    assert(s2 == false and e2 == nil)

                    -- 7. 64-handle cap + slot reuse after :stop() + stop_all()
                    local pool = {}
                    for i = 1, 64 do
                        pool[i] = assert(game.vfx.spawn('effect/a.effect'))
                    end
                    local cap_ok, cap_err = game.vfx.spawn('effect/a.effect')
                    assert(cap_ok == nil and string.find(cap_err, '64', 1, true))
                    assert(pool[1]:stop() == true)
                    local reused = assert(game.vfx.spawn('effect/a.effect'))
                    assert(reused:alive() == true)
                    assert(game.vfx.stop_all() == 64)
                    assert(#game.vfx.active() == 0)
                    bsx.log('M2_VFX2_ADV_OK')
                end
            end)
        )lua", R"({"name":"Vfx2Adv","version":"1","lua_api":7,"changes":true})");

        struct AdvState {
            uint64_t next_id = 1;
            struct Entry {
                uint64_t id = 0;
                std::string path;
                float x = 0, y = 0, z = 0, scale = 1.0f;
                bool has_duration = false;
                float remaining = 0.0f;
            };
            std::vector<Entry> entries;
        };
        static AdvState s_adv;
        s_adv = {};

        ServerCommandsFixture fix2;
        auto reqs2 = fix2.requirements();
        reqs2.vfx_availability = [](void*) -> VfxAvailability {
            return {true, true, true, true, true, true, "", true, true, true, true, false, false};
        };
        reqs2.vfx_sockets = [](void*, std::uintptr_t actor, std::vector<std::string>& out, std::string& err) -> bool {
            if (actor != 0 && actor != 0x1001 && actor != 0x1002) {
                err = "actor has no active scene node";
                return false;
            }
            out = {"Bip01_Head", "Weapon_R"};
            return true;
        };
        reqs2.vfx_spawn = [](void*, const VfxSpawnParams& p, uint64_t& id, std::string& err) -> bool {
            if (p.attach_actor != 0 && p.attach_actor != 0x1001 && p.attach_actor != 0x1002) {
                err = "target actor has no active scene node";
                return false;
            }
            if (s_adv.entries.size() >= 64u) {
                err = "active VFX limit reached (64)";
                return false;
            }
            id = s_adv.next_id++;
            AdvState::Entry e{};
            e.id = id;
            e.path = p.path;
            if (p.attach_actor != 0) {
                e.x = p.offset_x; e.y = p.offset_y; e.z = p.offset_z;
            } else {
                e.x = p.x; e.y = p.y; e.z = p.z;
            }
            e.scale = p.scale_x;
            e.has_duration = (p.duration > 0.0f);
            e.remaining = p.duration;
            s_adv.entries.push_back(std::move(e));
            return true;
        };
        reqs2.vfx_set_transform = [](void*, uint64_t id, const VfxTransformParams& xf, std::string&) -> bool {
            for (auto& e : s_adv.entries) if (e.id == id) {
                if (xf.has_pos) { e.x = xf.x; e.y = xf.y; e.z = xf.z; }
                if (xf.has_scale) { e.scale = xf.scale_x; }
                return true;
            }
            return false;
        };
        reqs2.vfx_stop = [](void*, uint64_t id, float, std::string& err) -> bool {
            for (std::size_t i = 0; i < s_adv.entries.size(); ++i) {
                if (s_adv.entries[i].id == id) {
                    s_adv.entries.erase(s_adv.entries.begin() + static_cast<std::ptrdiff_t>(i));
                    return true;
                }
            }
            err = "effect handle is inactive";
            return false;
        };
        reqs2.vfx_is_alive = [](void*, uint64_t id) -> bool {
            for (const auto& e : s_adv.entries) if (e.id == id) return true;
            return false;
        };
        reqs2.vfx_list_active = [](void*, const std::vector<uint64_t>& ids, std::vector<VfxActiveInfo>& out) -> bool {
            out.clear();
            for (uint64_t id : ids) for (const auto& e : s_adv.entries) if (e.id == id) {
                VfxActiveInfo inf{};
                inf.id = e.id; inf.path = e.path; inf.alive = true;
                inf.x = e.x; inf.y = e.y; inf.z = e.z; inf.scale = e.scale;
                out.push_back(std::move(inf));
            }
            return true;
        };
        reqs2.vfx_tick = [](void*, float dt) {
            for (std::size_t i = s_adv.entries.size(); i > 0; --i) {
                auto& e = s_adv.entries[i - 1];
                if (e.has_duration) {
                    e.remaining -= dt;
                    if (e.remaining <= 0.0f) {
                        s_adv.entries.erase(s_adv.entries.begin() + static_cast<std::ptrdiff_t>(i - 1));
                    }
                }
            }
        };
        reqs2.vfx_stop_handles = [](void*, const std::vector<uint64_t>& ids, float) {
            for (uint64_t id : ids) {
                for (std::size_t i = 0; i < s_adv.entries.size(); ++i) {
                    if (s_adv.entries[i].id == id) {
                        s_adv.entries.erase(s_adv.entries.begin() + static_cast<std::ptrdiff_t>(i));
                        break;
                    }
                }
            }
        };
        reqs2.vfx_set_playback = [](void*, uint64_t, bool, float, bool, bool, std::string& err) -> bool {
            err = "effect handle is inactive"; return false;
        };
        reqs2.vfx_restart = [](void*, uint64_t, std::string& err) -> bool {
            err = "effect handle is inactive"; return false;
        };
        reqs2.vfx_set_looping = [](void*, uint64_t, bool, std::string& err) -> bool {
            err = "effect handle is inactive"; return false;
        };

        Fake fake2;
        fake2.settings["ServerCommands"] = 1;
        approve(fake2, dir2, "vfx2_adv");
        Host host2(fake2.api, dir2, reqs2, configured_limits(fake2.api));
        CHECK(host2.start());
        bsx_world_ready_event wr2{sizeof wr2, 1, nullptr, 0, 1};
        fake2.frame(1);
        fake2.send(BSX_EVENT_WORLD_READY, &wr2);
        for (uint64_t f = 2; f <= 10; ++f) fake2.frame(f);
        CHECK(fake2.logged("M2_VFX2_ADV_SPAWN_OK"));
        CHECK(fake2.logged("M2_VFX2_ADV_OK"));
        CHECK(s_adv.entries.empty());
    }
}

void m2_raycast_3d(const fs::path& root) {
    const auto dir = root / "m2_raycast_3d";
    script(dir, "ray3d_mod", R"lua(
        bsx.on('frame', function(e)
            if e.frame == 1 then
                local r1, err1 = game.world.raycast_segment(0, 1, 0, 20, 1, 0)
                assert(r1 == nil and string.find(err1, 'world is not ready', 1, true))
                local r2, err2 = game.world.raycast_dir(0, 1, 0, 1, 0, 0, 10)
                assert(r2 == nil and string.find(err2, 'world is not ready', 1, true))
                bsx.log('M2_RAY3D_PREWORLD_OK')
            end
        end)
        bsx.on('world_ready', function()
            -- Wall hit (missing actor sphere at z=0)
            local hw = assert(game.world.raycast_segment(0, 1, 2, 20, 1, 2))
            assert(hw.hit == true and math.abs(hw.x - 10) < 1e-4 and math.abs(hw.nx + 1) < 1e-4)
            assert(math.abs(hw.distance - 10) < 1e-4 and math.abs(hw.fraction - 0.5) < 1e-4 and hw.actor_key == 0)

            -- Actor hit (sphere at (5,1,0) r=0.9)
            local ha = assert(game.world.raycast_dir(0, 1, 0, 1, 0, 0, 8))
            assert(ha.hit == true and ha.actor_key == 1002)
            assert(math.abs(ha.distance - 4.1) < 1e-3 and ha.nx < -0.99)

            -- Layer filter skipping actor layer (0x01 world only)
            local hwl = assert(game.world.raycast_dir(0, 1, 0, 1, 0, 0, 20, 0x01))
            assert(hwl.hit == true and hwl.actor_key == 0 and math.abs(hwl.distance - 10) < 1e-4)

            -- Ground hit
            local hg = assert(game.world.raycast_dir(0, 5, 0, 0, -1, 0, 10))
            assert(hg.hit == true and math.abs(hg.y) < 1e-4 and math.abs(hg.ny - 1) < 1e-4 and math.abs(hg.fraction - 0.5) < 1e-4)

            -- Sky miss
            local hm = assert(game.world.raycast_dir(0, 5, 0, 0, 1, 0, 25))
            assert(hm.hit == false and hm.fraction == 1.0 and hm.distance == 0.0 and hm.actor_key == 0)

            -- >1000m clamping in raycast_segment
            local hc = assert(game.world.raycast_segment(0, 1, 2, 2000, 1, 2))
            assert(hc.hit == true and math.abs(hc.distance - 10) < 1e-3 and math.abs(hc.fraction - 0.01) < 1e-4)

            -- Invalid arguments (including float32 collapse, NaN/Inf max_dist)
            local bad_cases = {
                {function() return game.world.raycast_segment(0/0, 1, 0, 20, 1, 0) end},
                {function() return game.world.raycast_segment(0, 1, 0, math.huge, 1, 0) end},
                {function() return game.world.raycast_segment(1, 1, 1, 1, 1, 1) end},
                {function() return game.world.raycast_segment(1e5, 0, 0, 1e5 + 0.001, 0, 0) end},
                {function() return game.world.raycast_segment(0, 1, 0, 20, 1, 0, 512) end},
                {function() return game.world.raycast_segment(0, 1, 0, 20, 1, 0, -1) end},
                {function() return game.world.raycast_dir(0, 1, 0, 0, 0, 0, 10) end},
                {function() return game.world.raycast_dir(3.4e38, 0, 0, 1, 0, 0, 10) end},
                {function() return game.world.raycast_dir(0, 1, 0, 1, 0, 0, 0) end},
                {function() return game.world.raycast_dir(0, 1, 0, 1, 0, 0, 1001) end},
                {function() return game.world.raycast_dir(0, 1, 0, 1, 0, 0, 1e-5) end},
                {function() return game.world.raycast_dir(0, 1, 0, 1, 0, 0, math.huge) end},
                {function() return game.world.raycast_dir(0, 1, 0, 1, 0, 0, 0/0) end},
                {function() return game.world.raycast_dir(0, 1, 0, 1, 0, 0, 10, 1.5) end},
            }
            for _, c in ipairs(bad_cases) do
                local ok, err = c[1]()
                assert(ok == nil and type(err) == 'string')
            end

            -- Valid boundary layer masks 0 and 511
            local hb0 = assert(game.world.raycast_segment(0, 1, 2, 20, 1, 2, 0))
            assert(hb0.hit == true)
            local hb511 = assert(game.world.raycast_dir(0, 1, 2, 1, 0, 0, 20, 511))
            assert(hb511.hit == true)

            -- Legacy game.world.raycast backward compatibility
            local leg = assert(game.world.raycast(10.0))
            assert(leg.hit == true and math.abs(leg.distance - 10.0) < 1e-4)

            bsx.log('M2_RAY3D_OK')
        end)
    )lua", R"({"name":"Ray3dMod","version":"1","lua_api":7,"changes":false})");

    ServerCommandsFixture fix;
    auto reqs = fix.requirements();
    reqs.query_raycast = [](void*, float max_dist, RaycastHit& out, std::string&) -> bool {
        out = {true, 0.0f, 0.0f, max_dist, max_dist};
        return true;
    };
    reqs.query_raycast_segment = [](void*, float x1, float y1, float z1, float x2, float y2, float z2,
                                    uint32_t layer_mask, RaycastSegmentResult& out, std::string& err) -> bool {
        out = RaycastSegmentResult{};
        if (!std::isfinite(x1) || !std::isfinite(y1) || !std::isfinite(z1) ||
            !std::isfinite(x2) || !std::isfinite(y2) || !std::isfinite(z2)) {
            err = "non-finite"; return false;
        }
        if (layer_mask >= 0x200u) { err = "bad layer"; return false; }
        double dx = double(x2) - x1, dy = double(y2) - y1, dz = double(z2) - z1;
        double len = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (len <= 1e-4) { err = "too short"; return false; }
        if (len > 1000.0) { double s = 1000.0 / len; dx *= s; dy *= s; dz *= s; len = 1000.0; }
        const uint32_t eff = layer_mask == 0u ? 0x55u : layer_mask;
        double best_t = 2.0, bnx = 0, bny = 0, bnz = 0; uint32_t bak = 0; bool bhit = false;
        if ((eff & 0x01u) && std::abs(dy) > 1e-8 && y1 > 0.0f) {
            const double t = -double(y1) / dy;
            if (t >= 0.0 && t <= 1.0 && t < best_t) { best_t = t; bnx = 0; bny = 1; bnz = 0; bak = 0; bhit = true; }
        }
        if ((eff & 0x01u) && std::abs(dx) > 1e-8 && x1 < 10.0f) {
            const double t = (10.0 - x1) / dx;
            const double hy = y1 + dy * t, hz = z1 + dz * t;
            if (t >= 0.0 && t <= 1.0 && hy >= 0.0 && hy <= 6.0 && hz >= -5.0 && hz <= 5.0 && t < best_t) {
                best_t = t; bnx = -1; bny = 0; bnz = 0; bak = 0; bhit = true;
            }
        }
        if (eff & 0x04u) {
            const double cx = 5.0, cy = 1.0, cz = 0.0, r = 0.9;
            const double ocx = x1 - cx, ocy = y1 - cy, ocz = z1 - cz;
            const double a = dx * dx + dy * dy + dz * dz;
            const double b = 2.0 * (ocx * dx + ocy * dy + ocz * dz);
            const double c = ocx * ocx + ocy * ocy + ocz * ocz - r * r;
            const double disc = b * b - 4.0 * a * c;
            if (c > 0.0 && disc >= 0.0) {
                const double t = (-b - std::sqrt(disc)) / (2.0 * a);
                if (t >= 0.0 && t <= 1.0 && t < best_t) {
                    best_t = t;
                    bnx = (x1 + dx * t - cx) / r; bny = (y1 + dy * t - cy) / r; bnz = (z1 + dz * t - cz) / r;
                    bak = 1002u; bhit = true;
                }
            }
        }
        if (bhit) {
            out.hit = true;
            out.x = float(x1 + dx * best_t); out.y = float(y1 + dy * best_t); out.z = float(z1 + dz * best_t);
            out.nx = float(bnx); out.ny = float(bny); out.nz = float(bnz);
            out.distance = float(best_t * len); out.fraction = float(best_t); out.actor_key = bak;
        }
        return true;
    };

    Fake fake;
    fake.settings["SnapshotProvider"] = 1;
    Host host(fake.api, dir, reqs, configured_limits(fake.api));
    CHECK(host.start());
    bsx_world_ready_event wr{sizeof wr, 1, nullptr, 0, 1};
    fake.frame(1);
    CHECK(fake.logged("M2_RAY3D_PREWORLD_OK"));
    fake.send(BSX_EVENT_WORLD_READY, &wr);
    fake.frame(2);
    CHECK(fake.logged("M2_RAY3D_OK"));
}

void m2_weapon_draw(const fs::path& root) {
    // Subtest A: Edge events, silent latch, no repeat on steady state, unload reset.
    {
        const auto dir = root / "m2_weapon_draw";
        script(dir, "wdraw_mod", R"lua(
            bsx.on('weapon_draw', function(e)
                bsx.log('WDRAW:' .. tostring(e.drawn))
            end)
        )lua", R"({"name":"WDrawMod","version":"1","lua_api":7})");

        static bool s_weapon_out = false;
        s_weapon_out = false;
        ServerCommandsFixture fix;
        auto reqs = fix.requirements();
        reqs.read_player_state = [](void*, PlayerStateSnapshot& out, std::string&) -> bool {
            out = {};
            out.has_weapon_out = true;
            out.weapon_out = s_weapon_out;
            return true;
        };
        Fake fake;
        fake.settings["SnapshotProvider"] = 1;
        Host host(fake.api, dir, reqs, configured_limits(fake.api));
        CHECK(host.start());
        bsx_world_ready_event wr{sizeof wr, 1, nullptr, 0, 1};
        fake.frame(1);
        fake.send(BSX_EVENT_WORLD_READY, &wr);
        fake.frame(2); // silent latch (false)
        CHECK(!fake.logged("WDRAW:"));

        s_weapon_out = true;
        fake.frame(3);
        CHECK(std::count_if(fake.logs.begin(), fake.logs.end(),
                            [](const std::string& s) { return s.find("WDRAW:true") != std::string::npos; }) == 1);

        // Steady state must NOT re-emit
        fake.frame(4);
        CHECK(std::count_if(fake.logs.begin(), fake.logs.end(),
                            [](const std::string& s) { return s.find("WDRAW:true") != std::string::npos; }) == 1);

        s_weapon_out = false;
        fake.frame(5);
        CHECK(std::count_if(fake.logs.begin(), fake.logs.end(),
                            [](const std::string& s) { return s.find("WDRAW:false") != std::string::npos; }) == 1);

        // Unload reset -> re-ready with weapon_out=true must silently latch, then false emits WDRAW:false
        bsx_save_load_event sl{sizeof sl, 1, 1, 0};
        fake.send(BSX_EVENT_SAVE_LOAD, &sl);
        s_weapon_out = true;
        fake.send(BSX_EVENT_WORLD_READY, &wr);
        fake.frame(6);
        CHECK(std::count_if(fake.logs.begin(), fake.logs.end(),
                            [](const std::string& s) { return s.find("WDRAW:true") != std::string::npos; }) == 1);
        s_weapon_out = false;
        fake.frame(7);
        CHECK(std::count_if(fake.logs.begin(), fake.logs.end(),
                            [](const std::string& s) { return s.find("WDRAW:false") != std::string::npos; }) == 2);
    }

    // Subtest B: BSX_LUA_CAP_SNAPSHOT_PROVIDER auto-detection & Approval/2 live unlock.
    {
        const auto dir = root / "m2_weapon_draw_consent";
        script(dir, "wdraw_consent", R"lua(
            bsx.on('weapon_draw', function(e)
                bsx.log('CONSENT_WDRAW:' .. tostring(e.drawn))
            end)
        )lua", R"({"name":"WDrawConsent","version":"1","lua_api":7,"changes":true})");

        static bool s_weapon_out2 = false;
        s_weapon_out2 = false;
        ServerCommandsFixture fix;
        auto reqs = fix.requirements();
        reqs.read_player_state = [](void*, PlayerStateSnapshot& out, std::string&) -> bool {
            out = {};
            out.has_weapon_out = true;
            out.weapon_out = s_weapon_out2;
            return true;
        };
        Fake fake;
        const auto plug_dir = dir.parent_path() / "m2_wdraw_plugins";
        fs::create_directories(plug_dir);
        const auto plug_utf8 = plug_dir.u8string();
        fake.api.plugin_dir_utf8 = plug_utf8.c_str();
        fake.settings["SnapshotProvider"] = 0;
        fake.settings["ServerCommands"] = 0;
        fake.settings["CoSave"] = 0;
        Host host(fake.api, dir, reqs, configured_limits(fake.api));
        CHECK(host.start());
        bsx_world_ready_event wr{sizeof wr, 1, nullptr, 0, 1};
        fake.frame(1);
        fake.send(BSX_EVENT_WORLD_READY, &wr);
        fake.frame(2);

        auto* ap2 = host.approval_v2_service();
        CHECK(ap2 != nullptr);
        bsx_lua_pending_approval_v2 pend[4]{};
        const size_t cnt = ap2->list_pending(ap2->context, pend, 4);
        CHECK(cnt == 1);
        CHECK(std::strcmp(pend[0].folder, "wdraw_consent") == 0);
        CHECK((pend[0].missing_caps_mask & BSX_LUA_CAP_SNAPSHOT_PROVIDER) != 0);

        s_weapon_out2 = true;
        fake.frame(3);
        CHECK(!fake.logged("CONSENT_WDRAW:"));

        uint8_t restart = 0;
        char err[256]{};
        CHECK(ap2->approve_and_enable_caps(ap2->context, "wdraw_consent",
                                             BSX_LUA_CAP_SNAPSHOT_PROVIDER, &restart, err, sizeof err) == BSX_OK);
        CHECK(restart == 0);
        fake.frame(4); // reloads script + subscribes state_receive
        fake.send(BSX_EVENT_WORLD_READY, &wr);
        fake.frame(5); // silent latch (true)
        CHECK(!fake.logged("CONSENT_WDRAW:"));

        s_weapon_out2 = false;
        fake.frame(6);
        CHECK(fake.logged("CONSENT_WDRAW:false"));
        s_weapon_out2 = true;
        fake.frame(7);
        CHECK(fake.logged("CONSENT_WDRAW:true"));
    }

    // Subtest C: lua_api 6 rejection, re-entrant sub:off(), callback error() isolation, and SnapshotProvider=0 + ServerCommands=1.
    {
        const auto dir = root / "m2_weapon_draw_adv";
        script(dir, "wdraw_api6", R"lua(
            local ok, err = pcall(function() bsx.on('weapon_draw', function() end) end)
            assert(not ok and string.find(tostring(err), 'Lua API 7', 1, true))
            bsx.log('WD_API6_REJECTED')
        )lua", R"({"name":"WDrawApi6","version":"1","lua_api":6})");

        script(dir, "wdraw_reentrant", R"lua(
            local sub2
            local sub1 = bsx.on('weapon_draw', function(e)
                bsx.log('WD_CB1:' .. tostring(e.drawn))
                if sub2 then sub2:off() end
            end)
            sub2 = bsx.on('weapon_draw', function()
                bsx.log('WD_CB2_SHOULD_NOT_RUN')
            end)
            assert(sub1 and sub2)
        )lua", R"({"name":"WDrawReentrant","version":"1","lua_api":7})");

        script(dir, "wdraw_fault", R"lua(
            bsx.on('weapon_draw', function()
                error('deliberate wd error')
            end)
        )lua", R"({"name":"WDrawFault","version":"1","lua_api":7})");

        static bool s_weapon_out3 = false;
        s_weapon_out3 = false;
        ServerCommandsFixture fix;
        auto reqs = fix.requirements();
        reqs.read_player_state = [](void*, PlayerStateSnapshot& out, std::string&) -> bool {
            out = {};
            out.has_weapon_out = true;
            out.weapon_out = s_weapon_out3;
            return true;
        };
        reqs.query_raycast_segment = [](void*, float, float, float, float, float, float,
                                        uint32_t, RaycastSegmentResult& out, std::string&) -> bool {
            out = {};
            out.hit = true;
            out.distance = 1.0f;
            return true;
        };
        script(dir, "wdraw_nosnap", R"lua(
            bsx.on('world_ready', function()
                local ps, pse = game.player_state()
                assert(ps == nil and type(pse) == 'string')
                local rs, rse = game.world.raycast_segment(0, 1, 0, 5, 1, 0)
                assert(rs == nil and string.find(tostring(rse), 'SnapshotProvider=1', 1, true))
                local rd, rde = game.world.raycast_dir(0, 1, 0, 1, 0, 0, 5)
                assert(rd == nil and string.find(tostring(rde), 'SnapshotProvider=1', 1, true))
                bsx.log('WD_NOSNAP_OK')
            end)
            bsx.on('weapon_draw', function(e)
                bsx.log('WD_NOSNAP_EVT:' .. tostring(e.drawn))
            end)
        )lua", R"({"name":"WDrawNosnap","version":"1","lua_api":7,"changes":true})");

        Fake fake;
        // Empty plugin_dir_utf8 with SnapshotProvider=0 + ServerCommands=1
        fake.settings["SnapshotProvider"] = 0;
        fake.settings["ServerCommands"] = 1;
        approve(fake, dir, "wdraw_nosnap");
        Host host(fake.api, dir, reqs, configured_limits(fake.api));
        CHECK(host.start());
        bsx_world_ready_event wr{sizeof wr, 1, nullptr, 0, 1};
        fake.frame(1);
        fake.send(BSX_EVENT_WORLD_READY, &wr);
        fake.frame(2); // silent latch (false)
        CHECK(fake.logged("WD_API6_REJECTED"));
        CHECK(fake.logged("WD_NOSNAP_OK"));

        s_weapon_out3 = true;
        fake.frame(3);
        CHECK(fake.logged("WD_CB1:true"));
        CHECK(!fake.logged("WD_CB2_SHOULD_NOT_RUN"));
        CHECK(fake.logged("WD_NOSNAP_EVT:true"));

        bool fault_off = false, reentrant_on = false;
        for (const auto& st : host.status()) {
            if (st.folder == "wdraw_fault") {
                fault_off = (st.state.find("off:") != std::string::npos &&
                             st.state.find("deliberate wd error") != std::string::npos);
            }
            if (st.folder == "wdraw_reentrant") {
                reentrant_on = (st.state == "on");
            }
        }
        CHECK(fault_off && reentrant_on);
    }
}

void api4_test(const fs::path& root) {
    api4_wave4_test(root);
    // 1. manifest "uses" capability validation and ID expansion.
    {
        const auto m = parse_manifest(
            R"({"name":"u","version":"1","lua_api":4,"changes":true,"uses":["player","snapshots","positions","inventory","definitions","world","bus","ui","server_stats","server_commands"]})");
        CHECK(m.lua_api == 4);
        auto has = [&](const std::string& id) {
            return std::find(m.ids.begin(), m.ids.end(), id) != m.ids.end();
        };
        CHECK(has("WorldSystem::sInstance") && has("ViewRenderer::sInstance") && has("FieldTime::sClientTime") && has("ClientActorManager::FindActorScope"));
        const auto dedup = parse_manifest(R"({"name":"d","version":"1","lua_api":4,"uses":["player","snapshots","positions"]})");
        CHECK(std::count(dedup.ids.begin(), dedup.ids.end(), "WorldSystem::sInstance") == 1);

        auto refuses = [](const std::string& j) {
            bool bad = false;
            try { parse_manifest(j); } catch (...) { bad = true; }
            return bad;
        };
        CHECK(refuses(R"({"name":"x","version":"1","lua_api":4,"uses":["unknown_cap"]})"));
        CHECK(refuses(R"({"name":"x","version":"1","lua_api":3,"uses":["player"]})"));
        CHECK(refuses(R"({"name":"x","version":"1","lua_api":4,"uses":["server_stats"]})"));
        CHECK(refuses(R"({"name":"x","version":"1","lua_api":4,"uses":["server_commands"]})"));
        std::string many = R"({"name":"x","version":"1","lua_api":4,"uses":[)";
        for (int i = 0; i < 33; ++i) many += std::string(i ? "," : "") + R"("player")";
        many += "]}";
        CHECK(refuses(many));
    }

    // 2. [Lua] DevMode=1 config, visibility on lua_api 4 only, 60/s log rate, and 50ms debounce.
    {
        Fake cfg;
        CHECK(!configured_limits(cfg.api).dev_mode);
        cfg.settings["DevMode"] = 1;
        CHECK(configured_limits(cfg.api).dev_mode);

        const auto dir = root / "devmode";
        script(dir, "old3", R"lua(
            assert(bsx.dev_mode == nil and bsx.off == nil and bsx.bus == nil)
            bsx.log('old3_ok')
        )lua", R"({"name":"Old3","version":"1","lua_api":3})");
        script(dir, "new4", R"lua(
            assert(bsx.dev_mode == true)
            for i = 1, 35 do bsx.log('dev_burst_' .. i) end
        )lua", R"({"name":"New4","version":"1","lua_api":4})");
        Fake fake;
        approve(fake, dir, "old3");
        approve(fake, dir, "new4");
        Limits lim;
        lim.dev_mode = true;
        Host host(fake.api, dir, {}, lim);
        CHECK(host.start());
        fake.frame(1);
        on(host, 2);
        CHECK(fake.logged("old3_ok") && fake.logged("dev_burst_1") && fake.logged("dev_burst_35"));

        // 50ms debounce in DevMode reloads faster than the standard 300ms window.
        put(dir / "new4/main.lua", R"lua(
            assert(bsx.dev_mode == true)
            bsx.log('dev_reloaded_fast')
        )lua");
        fake.frame(2);
        CHECK(!fake.logged("dev_reloaded_fast"));
        for (int step = 0; step < 22 && !fake.logged("dev_reloaded_fast"); ++step) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            fake.frame(static_cast<uint64_t>(3 + step));
        }
        on(host, 2);
        CHECK(fake.logged("DevMode reloading") && fake.logged("dev_reloaded_fast"));
    }

    // 3. API 1..3 backward compatibility (no handles, no bsx.off, no bsx.bus).
    {
        const auto dir = root / "compat3";
        Api4Hotkeys keys;
        Fake fake;
        keys.attach(fake);
        script(dir, "c3", R"lua(
            assert(bsx.off == nil and bsx.bus == nil and bsx.dev_mode == nil)
            assert(bsx.on('frame', function() end) == nil)
            assert(bsx.after(1000, function() end) == nil)
            assert(bsx.hotkey('f6', function() end) == nil)
            bsx.log('compat3_ok')
        )lua", R"({"name":"Compat3","version":"1","lua_api":3})");
        Host host(fake.api, dir);
        CHECK(host.start());
        fake.frame(1);
        on(host);
        CHECK(fake.logged("compat3_ok") && keys.keys.size() == 1);
    }

    // 4. API 4 handles: bsx.on, bsx.hotkey, bsx.after, self-removal, mid-batch cancel, slot reuse.
    {
        const auto dir = root / "handles";
        Api4Hotkeys keys;
        Fake fake;
        keys.attach(fake);
        script(dir, "h", R"lua(
            assert(bsx.dev_mode == false)
            local event_fires = 0
            local h1
            h1 = bsx.on('frame', function(e)
                event_fires = event_fires + 1
                assert(e.frame == 1)
                assert(h1:active() == true)
                assert(h1:off() == true)
                assert(h1:active() == false)
                assert(h1:off() == false)
            end)
            assert(h1:active() == true)

            local h2 = bsx.on('frame', function() error('h2 must not fire') end)
            assert(bsx.off(h2) == true and not h2:active() and bsx.off(h2) == false)

            for i = 1, 130 do
                local tmp = bsx.on('frame', function() end)
                assert(tmp:off() == true)
            end

            local key_fires = 0
            local hk = bsx.hotkey('f6', function()
                key_fires = key_fires + 1
            end)
            assert(hk:active() == true)
            for i = 1, 130 do
                local th = bsx.hotkey('f7', function() end)
                assert(th:off() == true)
            end

            local dead = bsx.after(0, function() error('dead timer ran') end)
            assert(dead:active() and dead:off() and not dead:active())

            local t1, t2
            local t1_ran = 0
            t1 = bsx.after(0, function()
                t1_ran = t1_ran + 1
                assert(not t1:active() and not t1:off())
                assert(t2:active() and t2:off() and not t2:active())
                bsx.log('handles_timers_ok')
            end)
            t2 = bsx.after(0, function() error('t2 must be cancelled mid-batch') end)
            for i = 1, 135 do
                local tt = bsx.after(100, function() end)
                assert(tt:off() == true)
            end

            local verifier
            verifier = bsx.on('frame', function(e)
                if e.frame == 2 then
                    assert(event_fires == 1)
                    assert(key_fires == 1)
                    assert(hk:off() == true and not hk:active())
                elseif e.frame == 4 then
                    assert(key_fires == 1 and t1_ran == 1)
                    bsx.log('handles_all_ok:' .. event_fires .. ':' .. key_fires .. ':' .. t1_ran)
                    verifier:off()
                end
            end)
        )lua", R"({"name":"Handles","version":"1","lua_api":4})");
        Host host(fake.api, dir);
        CHECK(host.start());
        fake.frame(1); // frame=1: h1 fires once and unsubscribes itself
        on(host);
        keys.press(0x75); // F6 while active
        fake.frame(2);    // runs F6 key pending + due timers queue into work + verifier turns off hk
        on(host);
        keys.press(0x75); // F6 after hk:off() - must not fire
        fake.frame(3);    // deferred ready_work executes t1 (which cancels t2 before t2 runs)
        on(host);
        fake.frame(4);    // verifier confirms counts
        on(host);
        CHECK(fake.logged("handles_timers_ok") && fake.logged("handles_all_ok:1:1:1") && keys.removed >= 131);
    }

    // 5. Cross-script bsx.bus: on/emit (next-FRAME delivery + deep copy + cancel), provide/call, faults, depth, unload cleanup.
    {
        const auto dir = root / "bus";
        script(dir, "provider", R"lua(
            local events = {}
            local sub
            sub = bsx.bus.on('demo.ping', function(msg, topic)
                assert(topic == 'demo.ping')
                events[#events + 1] = msg.n .. ':' .. tostring(msg.nested.ok) .. ':' .. msg.nested.tags[2]
                bsx.log('prov_got:' .. events[#events])
                assert(sub:off() == true and not sub:active())
            end)
            assert(sub:active() == true)

            bsx.on('frame', function(e)
                if #events == 1 and e.frame == 2 then
                    bsx.log('prov_order_ok')
                end
            end)

            local hp = bsx.bus.provide('demo.add', function(req)
                return { sum = req.a + req.b, tag = 'added' }
            end)
            assert(hp:active() == true)

            -- Re-entrant call into self while inside frame callback fails cleanly.
            bsx.provide_reentry_fn = bsx.bus.provide('demo.self', function() return 1 end)
        )lua", R"({"name":"Provider","version":"1","lua_api":4,"uses":["bus"]})");

        script(dir, "consumer", R"lua(
            bsx.on('frame', function(e)
                if e.frame == 1 then
                    local payload = { n = 42, nested = { ok = true, tags = {'x', 'y'} } }
                    local sent = bsx.bus.emit('demo.ping', payload)
                    payload.n = 999
                    payload.nested.ok = false
                    assert(sent == 1)

                    local dup, why = bsx.bus.provide('demo.add', function() return {} end)
                    assert(dup == nil and why == 'bus provider already registered')

                    local ok, res = bsx.bus.call('demo.add', { a = 19, b = 23 })
                    assert(ok == true and res.sum == 42 and res.tag == 'added')

                    local m_ok, m_why = bsx.bus.call('demo.missing', {})
                    assert(m_ok == false and m_why == 'unknown bus provider')

                    local bad_fn = pcall(bsx.bus.emit, 'demo.bad', { f = function() end })
                    assert(not bad_fn)
                    local cyc = {}
                    cyc.self = cyc
                    assert(not pcall(bsx.bus.emit, 'demo.bad', cyc))
                    assert(not pcall(bsx.bus.emit, 'demo.bad', string.rep('a', 4097)))

                    bsx.log('cons_frame1_ok')
                elseif e.frame == 2 then
                    -- sub turned off inside demo.ping handler on frame 2, so emit count should be 0 now.
                    assert(bsx.bus.emit('demo.ping', { n = 1, nested = { ok = true, tags = {'a', 'b'} } }) == 0)
                    local ok_boom, err_boom = bsx.bus.call('demo.boom', {})
                    assert(ok_boom == false and type(err_boom) == 'string')
                    bsx.log('cons_boom_isolated_ok')
                elseif e.frame == 4 then
                    local ok_after, why_after = bsx.bus.call('demo.add', { a = 1, b = 2 })
                    assert(ok_after == false and why_after == 'unknown bus provider')
                    bsx.log('cons_unload_cleanup_ok')
                end
            end)
        )lua", R"({"name":"Consumer","version":"1","lua_api":4,"uses":["bus"]})");

        script(dir, "boom", R"lua(
            bsx.bus.provide('demo.boom', function()
                error('kapow')
            end)
            bsx.on('frame', function(e)
                if e.frame == 1 then
                    local ok, why = bsx.bus.call('demo.boom', {})
                    assert(ok == false and why == 'reentrant or unavailable bus provider')
                    bsx.log('boom_reentrant_guarded_ok')
                end
            end)
        )lua", R"({"name":"Boom","version":"1","lua_api":4,"uses":["bus"]})");

        Fake fake;
        Host host(fake.api, dir);
        CHECK(host.start());
        fake.frame(1);
        CHECK(fake.logged("cons_frame1_ok") && fake.logged("boom_reentrant_guarded_ok"));
        CHECK(!fake.logged("prov_got:")); // queued until next FRAME
        fake.frame(2);
        CHECK(fake.logged("prov_got:42:true:y") && fake.logged("prov_order_ok") && fake.logged("cons_boom_isolated_ok"));
        // Verify Boom transitioned off on provider fault while Consumer & Provider stayed on.
        bool boom_off = false, cons_on = false, prov_on = false;
        for (const auto& s : host.status()) {
            if (s.folder == "boom") boom_off = s.state.rfind("off:", 0) == 0;
            if (s.folder == "consumer") cons_on = s.state == "on";
            if (s.folder == "provider") prov_on = s.state == "on";
        }
        CHECK(boom_off && cons_on && prov_on);

        // Unload provider and confirm demo.add disappears.
        fs::remove_all(dir / "provider");
        HostTestAccess::settle(host, "provider");
        fake.frame(3);
        fake.frame(4);
        CHECK(fake.logged("cons_unload_cleanup_ok"));
    }

    // 6. Bus call depth limit (<= 4): s1 -> d3->d4->d5->d6 (depth 4) succeeds, s1 -> d2->d3->d4->d5->d6 fails on 5th call.
    {
        const auto dir = root / "bus_depth";
        script(dir, "s1", R"lua(
            bsx.on('frame', function()
                local ok4, res4 = bsx.bus.call('d3', 1)
                assert(ok4 == true and res4 == 4)
                local ok5, res5 = bsx.bus.call('d2', 1)
                assert(ok5 == true and res5 == 'ERR:bus call depth limit')
                bsx.log('depth_checked')
            end)
        )lua", R"({"name":"D1","version":"1","lua_api":4,"uses":["bus"]})");
        for (int i = 2; i <= 6; ++i) {
            std::string code;
            if (i < 6) {
                code = "bsx.bus.provide('d" + std::to_string(i) + "', function(v)\n"
                       "  local ok, r = bsx.bus.call('d" + std::to_string(i + 1) + "', v + 1)\n"
                       "  if not ok then return 'ERR:' .. r end\n"
                       "  return r\n"
                       "end)\n";
            } else {
                code = "bsx.bus.provide('d6', function(v) return v end)\n";
            }
            script(dir, "s" + std::to_string(i), code,
                   R"({"name":"D)" + std::to_string(i) + R"(","version":"1","lua_api":4,"uses":["bus"]})");
        }
        Fake fake;
        Host host(fake.api, dir);
        CHECK(host.start());
        fake.frame(1);
        on(host, 6);
        CHECK(fake.logged("depth_checked"));
    }

    // 7. Wave 7: durability-only tweaks.json fix + BSX.Lua.Approval/2 live capability consent.
    {
        const auto dir = root / "wave7_consent";
        script(dir, "dur_pack", R"lua(
            bsx.on('world_ready', function()
                local list = game.tweaks.list()
                if #list == 1 and list[1].row == 77 and list[1].max_durability == 65535 then
                    bsx.log('TWEAKS_DUR_ONLY_OK')
                end
            end)
        )lua", R"({"name":"DurPack","version":"1","lua_api":4,"changes":true})");
        put(dir / "dur_pack/tweaks.json", R"({"items":{"77":{"max_durability":65535}}})");

        script(dir, "nat_pack", "bsx.log('NAT_OK')",
               R"({"name":"NatPack","version":"1","lua_api":3,"native":true})");

        static std::map<uint16_t, std::pair<int64_t, uint16_t>> w7_items;
        w7_items.clear();
        w7_items[77] = {10, 100};
        ServerCommandsFixture fix;
        auto reqs = fix.requirements();
        reqs.read_item_tweak = [](void*, uint16_t row, int64_t& s, uint16_t& d, std::string& err) -> bool {
            const auto it = w7_items.find(row);
            if (it == w7_items.end()) { err = "missing row"; return false; }
            s = it->second.first; d = it->second.second; return true;
        };
        reqs.write_item_tweak = [](void*, uint16_t row, bool ss, int64_t s, bool sd, uint16_t d, std::string& err) -> bool {
            const auto it = w7_items.find(row);
            if (it == w7_items.end()) { err = "missing row"; return false; }
            if (ss) it->second.first = s;
            if (sd) it->second.second = d;
            return true;
        };
        Fake fake;
        // Start with ServerCommands=0 and unapproved changes hash.
        const auto plug_dir = dir.parent_path() / "wave7_plugins";
        fs::create_directories(plug_dir);
        const auto plug_utf8 = plug_dir.u8string();
        fake.api.plugin_dir_utf8 = plug_utf8.c_str();
        fake.api.config_int = [](bsx_plugin*, const char* sec, const char* key, int32_t fallback) -> int32_t {
            if (std::strcmp(sec, "Lua") == 0 && std::strcmp(key, "ServerCommands") == 0) return 0;
            if (std::strcmp(sec, "BSX") == 0 && std::strcmp(key, "CoSave") == 0) return 0;
            return fallback;
        };
        Host host(fake.api, dir, reqs, configured_limits(fake.api));
        CHECK(host.start());
        bsx_world_ready_event wr{sizeof wr, 1, nullptr, 0, 1};
        fake.frame(1);
        fake.send(BSX_EVENT_WORLD_READY, &wr);
        fake.frame(1);

        auto* ap2 = host.approval_v2_service();
        CHECK(ap2 && ap2->api_version == BSX_LUA_APPROVAL_V2_VERSION);
        bsx_lua_pending_approval_v2 pend[8]{};
        const size_t cnt = ap2->list_pending(ap2->context, pend, 8);
        CHECK(cnt == 2);
        bool saw_dur = false, saw_nat = false;
        for (size_t i = 0; i < cnt; ++i) {
            if (std::strcmp(pend[i].folder, "dur_pack") == 0) {
                saw_dur = true;
                CHECK(pend[i].changes == 1 && pend[i].approved_hash == 0);
                CHECK((pend[i].missing_caps_mask & BSX_LUA_CAP_SERVER_COMMANDS) != 0);
            } else if (std::strcmp(pend[i].folder, "nat_pack") == 0) {
                saw_nat = true;
                CHECK(pend[i].native == 1);
            }
        }
        CHECK(saw_dur && saw_nat);

        // Native scripts cannot be approved through Approval/2.
        uint8_t restart = 0;
        char err[256]{};
        CHECK(ap2->approve_and_enable_caps(ap2->context, "nat_pack", 0, &restart, err, sizeof err) != BSX_OK);

        // Approve dur_pack + unlock ServerCommands live without restart!
        CHECK(ap2->approve_and_enable_caps(ap2->context, "dur_pack", BSX_LUA_CAP_SERVER_COMMANDS, &restart, err, sizeof err) == BSX_OK);
        CHECK(restart == 0);
        // INI files were written cleanly.
        std::ifstream ini_in(plug_dir / "BSX.Lua.dll.ini");
        const std::string ini_txt((std::istreambuf_iterator<char>(ini_in)), {});
        CHECK(ini_txt.find("ServerCommands=1") != std::string::npos);
        CHECK(ini_txt.find("[Changes.SHA256]") != std::string::npos);

        // Re-run FRAME: host installs server_queue live, reloads dur_pack, and receives world-ready to apply durability-only tweaks.json.
        fake.frame(2);
        fake.send(BSX_EVENT_WORLD_READY, &wr);
        fake.frame(3);
        CHECK(w7_items[77].first == 10 && w7_items[77].second == 65535);

        // Explicitly test hash pinning: modify a third pending pack on disk before reload and verify rejection.
        const auto pin_dir = root / "wave7_pin";
        fs::create_directories(pin_dir / "pin_pack");
        put(pin_dir / "pin_pack/script.json", R"({"name":"PinPack","version":"1.0","lua_api":4,"changes":true,"data_only":true})");
        put(pin_dir / "pin_pack/tweaks.json", R"({"schema_version":1,"items":{}})");
        Fake pfake;
        Host phost(pfake.api, pin_dir, fix.requirements());
        CHECK(phost.start());
        pfake.frame(1);
        put(pin_dir / "pin_pack/tweaks.json", R"({"schema_version":1,"items":{"1":{"max_stack":99}}})");
        auto* pap2 = phost.approval_v2_service();
        CHECK(pap2);
        uint8_t prestart = 0; char perr[256]{};
        CHECK(pap2->approve_and_enable_caps(pap2->context, "pin_pack", 0, &prestart, perr, sizeof perr) != BSX_OK);
        CHECK(std::string(perr).find("changed") != std::string::npos);
    }

    // A fatal error late in the pack must not apply any earlier fields.
    {
        const auto dir = root / "tweaks_preflight";
        put(dir / "pack/script.json",
            R"({"name":"Pack","version":"1","lua_api":9,"changes":true,"data_only":true,"uses":["server_commands"]})");
        put(dir / "pack/tweaks.json", R"({"gameplay":{"gather_multiplier":4},"hooks":{}})");
        ServerCommandsFixture fix;
        Fake f; f.settings["ServerCommands"] = 1; approve(f, dir, "pack");
        Host host(f.api, dir, fix.requirements(), configured_limits(f.api));
        CHECK(host.start()); f.frame(1); f.send(BSX_EVENT_WORLD_READY); f.frame(2);
        CHECK(f.logged("'hooks' must be an array") && fix.gather_mult == 1);
        auto& rt = HostTestAccess::runtime(host);
        std::size_t applied = 0;
        std::string reason;
        CHECK(apply_tweaks_preview(rt, R"({"gameplay":{"gather_multiplier":2}})", applied, reason));
        CHECK(fix.gather_mult == 2);
        for (const auto* bad : {R"({"gameplay":{"gather_multiplier":4},"physics":{"ragdoll":[]}})",
                                R"({"items":{"1":{},"2":3}})", R"({"camera":[]})"}) {
            CHECK(!apply_tweaks_preview(rt, bad, applied, reason));
            CHECK(applied == 0 && !reason.empty() && fix.gather_mult == 2);
        }
        revert_tweaks_preview(rt);
        CHECK(fix.gather_mult == 1);
    }

    // 8. Wave 8: declarative tweaks.json v2, data_only mod without main.lua, composition and clean revert.
    {
        const auto dir = root / "wave8_tweaks_v2";
        fs::create_directories(dir / "pack_a");
        put(dir / "pack_a/script.json", R"({"name":"DataPackA","version":"1.0","lua_api":4,"changes":true,"data_only":true,"uses":["server_commands"]})");
        put(dir / "pack_a/tweaks.json", R"({
            "schema_version": 2,
            "items": { "99": { "name": "Test Potion", "max_stack": 500 } },
            "gameplay": {
                "parry_window_scale": 2.25,
                "gather_multiplier": 4,
                "ammo_saving": true
            },
            "hooks": [
                { "channel": "on_damage", "target": "dealt", "mult": 1.5, "priority": -5 }
            ]
        })");

        script(dir, "lua_b", R"lua(
            bsx.on('world_ready', function()
                game.tweaks.set_gameplay('parry_window_scale', 1.75)
                local gl = game.tweaks.gameplay_list()
                if #gl >= 3 then bsx.log('W8_GP_LIST_OK') end
                local h = game.hooks.add('on_damage', { target = 'dealt', mult = 2.0, priority = 5 })
                if h then bsx.log('W8_HOOK_OK') end
            end)
        )lua", R"({"name":"LuaB","version":"1.0","lua_api":4,"changes":true,"uses":["server_commands"]})");

        static std::map<uint16_t, std::pair<int64_t, uint16_t>> w8_items;
        w8_items.clear();
        w8_items[99] = {10, 100};
        ServerCommandsFixture fix;
        auto reqs = fix.requirements();
        reqs.read_item_tweak = [](void*, uint16_t row, int64_t& s, uint16_t& d, std::string& err) -> bool {
            const auto it = w8_items.find(row);
            if (it == w8_items.end()) { err = "missing"; return false; }
            s = it->second.first; d = it->second.second; return true;
        };
        reqs.write_item_tweak = [](void*, uint16_t row, bool ss, int64_t s, bool sd, uint16_t d, std::string& err) -> bool {
            const auto it = w8_items.find(row);
            if (it == w8_items.end()) { err = "missing"; return false; }
            if (ss) it->second.first = s;
            if (sd) it->second.second = d;
            return true;
        };
        Fake fake;
        fake.settings["ServerCommands"] = 1;
        approve(fake, dir, "pack_a");
        approve(fake, dir, "lua_b");
        Host host(fake.api, dir, reqs, configured_limits(fake.api));
        CHECK(host.start());
        bsx_world_ready_event wr{sizeof wr, 1, nullptr, 0, 1};
        fake.frame(1);
        fake.send(BSX_EVENT_WORLD_READY, &wr);
        fake.frame(1);
        on(host, 2);

        CHECK(w8_items[99].first == 500 && w8_items[99].second == 100);
        CHECK(fix.gather_mult == 4);
        CHECK(fix.ammo_saving == true);
        CHECK(std::abs(fix.parry_window_scale - 1.75f) < 0.01f);
        // Composed on_damage:dealt = 1.0 * 1.5 (pack_a priority -5) * 2.0 (lua_b priority 5) = 3.0!
        CHECK(std::abs(fix.damage_dealt - 3.0f) < 0.01f);
        CHECK(fake.logged("W8_GP_LIST_OK") && fake.logged("W8_HOOK_OK"));

        // Removing lua_b restores pack_a's parry_window_scale (2.25) and damage_dealt (1.5)!
        fs::remove_all(dir / "lua_b");
        HostTestAccess::settle(host, "lua_b");
        fake.frame(2);
        CHECK(std::abs(fix.parry_window_scale - 2.25f) < 0.01f);
        CHECK(std::abs(fix.damage_dealt - 1.5f) < 0.01f);

        // World reload resets transient overrides on the game side; BSX re-applies tweaks.json on WORLD_READY without duplicating hooks.
        fix.gather_mult = 1;
        fix.ammo_saving = false;
        fix.parry_window_scale = 1.0f;
        bsx_load_request_event lr{sizeof lr, nullptr, 1, 1};
        fake.send(BSX_EVENT_LOAD_REQUEST, &lr);
        fake.frame(3);
        fake.send(BSX_EVENT_WORLD_READY, &wr);
        fake.frame(4);
        CHECK(fix.gather_mult == 4);
        CHECK(fix.ammo_saving == true);
        CHECK(std::abs(fix.parry_window_scale - 2.25f) < 0.01f);
        CHECK(std::abs(fix.damage_dealt - 1.5f) < 0.01f);

        // Removing pack_a reverts item, gameplay, ammo_saving, and hook cleanly to baseline!
        fs::remove_all(dir / "pack_a");
        HostTestAccess::settle(host, "pack_a");
        fake.frame(5);
        CHECK(w8_items[99].first == 10 && w8_items[99].second == 100);
        CHECK(fix.gather_mult == 1);
        CHECK(fix.ammo_saving == false);
        CHECK(std::abs(fix.parry_window_scale - 1.0f) < 0.01f);
        CHECK(std::abs(fix.damage_dealt - 1.0f) < 0.01f);
    }

    // 9. Wave 9: Lua API 5 (5 new hook channels, player_state, actors.nearby/screen_bounds,
    //    unproject_ray round-trip, input capture + overlay auto-release, appearance presets, item_is_dyeable).
    {
        const auto dir = root / "wave9_api5";
        script(dir, "api5_mod", R"lua(
            bsx.on('world_ready', function()
                local ps = game.player_state()
                assert(ps.in_battle == true and ps.weapon_out == true and ps.in_cc_state == false)
                assert(ps.weight_level == 2 and ps.wanted_level == nil)

                local all = assert(game.actors())
                assert(#all == 4)
                local near = assert(game.actors.nearby(20.0, 2))
                assert(#near == 2 and near[1].key == 102 and near[2].key == 103)
                assert(near[1].distance < near[2].distance)

                local b = assert(game.actors.screen_bounds(102, 1.8))
                assert(b.on_screen == true and b.w > 0 and b.h > 0)

                local ray = game.camera.unproject_ray(b.feet_x, b.feet_y)
                local pt = game.camera.world_to_screen(ray.ox + ray.dx * 10, ray.oy + ray.dy * 10, ray.oz + ray.dz * 10)
                assert(math.abs(pt.x - b.feet_x) < 0.01 and math.abs(pt.y - b.feet_y) < 0.01)

                assert(game.item_is_dyeable(12) == true and game.item_is_dyeable(13) == false)

                local preset = game.appearance.export_preset()
                assert(preset.parts[101] == 0)
                assert(game.appearance.apply_preset({ parts = { [202] = 1 } }) == true)

                assert(game.input.set_capture({ keyboard = true, camera = true }) == true)
                local bf = game.input.block_flags()
                assert(bf.valid == true and bf.capture_keyboard == true and bf.capture_camera == true and bf.blocked == true)

                game.hooks.add('on_parry_window', { mult = 2.0 })
                game.hooks.add('on_move_speed', { mult = 1.5 })
                game.hooks.add('on_jump_scale', { mult = 1.4 })
                game.hooks.add('on_skill_xp', { mult = 3.0 })
                game.hooks.add('on_durability_wear', { mult = 0.25 })
                bsx.log('W9_API5_OK')
            end)
        )lua", R"({"name":"Api5","version":"1.0","lua_api":5,"changes":true,"uses":["player","snapshots","positions","server_commands"]})");

        static bool mock_cap_kb = false, mock_cap_mouse = false, mock_cap_cam = false;
        static uint8_t overlay_open_flag = 0;
        mock_cap_kb = mock_cap_mouse = mock_cap_cam = false;
        overlay_open_flag = 0;

        ServerCommandsFixture fix;
        fix.parts = {{101u, "hat_01", 0, 1.0f}, {202u, "cape_01", -1, 1.0f}};
        auto reqs = fix.requirements();
        reqs.address = [](void*, std::string_view) -> Address { return {1, "verified"}; };
        reqs.snapshot_world = [](void*, uint32_t, WorldSnapshot& out, std::string&) -> bool {
            out = {};
            out.sequence = 55;
            out.controlled = 0x1000;
            out.controlled_key = 100;
            out.total_count = 4;
            out.has_in_battle = true; out.in_battle = true;
            out.has_weapon_out = true; out.weapon_out = true;
            out.has_in_cc_state = true; out.in_cc_state = false;
            out.has_weight_level = true; out.weight_level = 2;
            out.has_wanted_level = false; // nil-safety verified
            SnapshotActor p{0x1000, 100, true, false, false, true, {0.0, 0.0, 0.0}};
            SnapshotActor n1{0x2000, 102, false, false, false, true, {0.0, 0.0, 8.0}};
            SnapshotActor n2{0x3000, 103, false, false, false, true, {0.0, 0.0, 15.0}};
            SnapshotActor far_a{0x4000, 104, false, false, false, true, {0.0, 0.0, 60.0}};
            out.actors = {p, n2, n1, far_a};
            return true;
        };
        reqs.get_camera_pose = [](void*, CameraPoseSnapshot& out, std::string&) -> bool {
            out = {};
            out.valid = true;
            out.x = 0.0f; out.y = 1.5f; out.z = -4.0f;
            out.fwd_x = 0.0f; out.fwd_y = 0.0f; out.fwd_z = 1.0f;
            out.right_x = 1.0f; out.right_y = 0.0f; out.right_z = 0.0f;
            out.up_x = 0.0f; out.up_y = 1.0f; out.up_z = 0.0f;
            out.fov = 60.0f;
            return true;
        };
        reqs.read_input_block_flags = [](void*, InputBlockFlags& out, std::string&) -> bool {
            out = {};
            out.valid = true;
            out.move_blocked = 0;
            out.mode = 8;
            out.expected_mode = 8;
            out.capture_keyboard = mock_cap_kb;
            out.capture_mouse = mock_cap_mouse;
            out.capture_camera = mock_cap_cam;
            return true;
        };
        reqs.set_input_capture = [](void*, bool kb, bool mouse, bool cam, std::string&) -> bool {
            mock_cap_kb = kb; mock_cap_mouse = mouse; mock_cap_cam = cam;
            return true;
        };
        reqs.read_item_dyeable = [](void*, uint16_t row, bool& out, std::string& err) -> bool {
            if (row == 12) { out = true; return true; }
            if (row == 13) { out = false; return true; }
            err = "missing";
            return false;
        };

        Fake fake;
        fake.settings["ServerCommands"] = 1;
        fake.settings["SnapshotProvider"] = 1;
        uint8_t ext_menu_open_flag = 0;
        static bsx_overlay_state_service_v1 ov_srv{
            sizeof ov_srv, BSX_OVERLAY_STATE_VERSION, &overlay_open_flag,
            [](void* p) -> uint8_t { return *static_cast<const uint8_t*>(p); }
        };
        static bsx_overlay_state_service_v1 ext_srv{
            sizeof ext_srv, BSX_OVERLAY_STATE_VERSION, &ext_menu_open_flag,
            [](void* p) -> uint8_t { return *static_cast<const uint8_t*>(p); }
        };
        approve(fake, dir, "api5_mod");
        Host host(fake.api, dir, reqs, configured_limits(fake.api));
        CHECK(host.start());
        bsx_world_ready_event wr{sizeof wr, 1, nullptr, 0, 1};
        // Start with neither menu-state service registered yet.
        fake.frame(1);
        fake.send(BSX_EVENT_WORLD_READY, &wr);
        fake.frame(1);
        on(host, 1);

        CHECK(fake.logged("W9_API5_OK"));
        CHECK(mock_cap_kb == true && mock_cap_cam == true && mock_cap_mouse == false);
        CHECK(std::abs(fix.parry_window_scale - 2.0f) < 0.01f);
        CHECK(std::abs(fix.move_speed - 1.5f) < 0.01f);
        CHECK(std::abs(fix.jump_scale - 1.4f) < 0.01f);
        CHECK(std::abs(fix.skill_xp_mult - 3.0f) < 0.01f);
        CHECK(std::abs(fix.durability_wear - 0.25f) < 0.01f);

        // Late-registered overlay service still releases capture when open, then restores it.
        fake.services[BSX_OVERLAY_STATE_SERVICE_V1] = &ov_srv;
        overlay_open_flag = 1;
        fake.frame(2);
        CHECK(mock_cap_kb == false && mock_cap_cam == false);
        overlay_open_flag = 0;
        fake.frame(3);
        CHECK(mock_cap_kb == true && mock_cap_cam == true);

        // External menu state service also releases capture independently and restores on close.
        fake.services[BSX_EXTERNAL_MENU_STATE_SERVICE_V1] = &ext_srv;
        ext_menu_open_flag = 1;
        fake.frame(4);
        CHECK(mock_cap_kb == false && mock_cap_cam == false);
        ext_menu_open_flag = 0;
        fake.frame(5);
        CHECK(mock_cap_kb == true && mock_cap_cam == true);

        // Removing script reverts input capture, preset part visibility, and all 5 hook channels.
        fs::remove_all(dir / "api5_mod");
        HostTestAccess::settle(host, "api5_mod");
        fake.frame(6);
        CHECK(mock_cap_kb == false && mock_cap_cam == false);
        CHECK(std::abs(fix.parry_window_scale - 1.0f) < 0.01f);
        CHECK(std::abs(fix.move_speed - 1.0f) < 0.01f);
        CHECK(std::abs(fix.jump_scale - 1.0f) < 0.01f);
        CHECK(std::abs(fix.skill_xp_mult - 1.0f) < 0.01f);
        CHECK(std::abs(fix.durability_wear - 1.0f) < 0.01f);
    }

    // Abandon an active drag when the world changes. No input release can be
    // requested by Lua after world_ready closes, and capture must not resume.
    {
        const auto dir = root / "capture_world_exit";
        script(dir, "drag", R"lua(
            local captured = false
            bsx.on("world_ready", function()
                if not captured then
                    assert(game.input.set_capture({mouse=true, camera=true}))
                    captured = true
                end
            end)
        )lua", R"({"name":"Drag","version":"1","lua_api":9,"changes":true,"uses":["server_commands"]})");
        constexpr uint32_t exits[] = {BSX_EVENT_SAVE_LOAD, BSX_EVENT_LOAD_REQUEST, BSX_EVENT_TITLE_SCREEN};
        for (const uint32_t event : exits) {
            static bool captured = false;
            captured = false;
            ServerCommandsFixture fix;
            auto req = fix.requirements();
            req.set_input_capture = [](void*, bool, bool mouse, bool camera, std::string&) {
                captured = mouse || camera;
                return true;
            };
            Fake f; approve(f, dir, "drag");
            Limits lim; lim.server_commands = true;
            Host h(f.api, dir, req, lim);
            CHECK(h.start());
            f.frame(0);
            bsx_world_ready_event wr{sizeof wr, 1, nullptr, 0, 0};
            f.send(BSX_EVENT_WORLD_READY, &wr); f.frame(1);
            CHECK(captured);
            f.send(event, nullptr); f.frame(2);
            CHECK(!captured);
            f.send(BSX_EVENT_WORLD_READY, &wr); f.frame(3);
            CHECK(!captured);
        }
    }

    // 10. Wave 10: BSX.Lua.Conflicts/1 + lua_overrides.ini persistence (priority override, mute, reload, clear).
    {
        const auto dir = root / "wave10_conflicts";
        script(dir, "mod_a", R"lua(
            bsx.on('world_ready', function()
                assert(game.hooks.add('on_move_speed', { mult = 1.5, add = 0.0, priority = 0 }))
            end)
        )lua", R"({"name":"ModA","version":"1","lua_api":5,"changes":true,"uses":["server_commands"]})");
        script(dir, "mod_b", R"lua(
            bsx.on('world_ready', function()
                assert(game.hooks.add('on_move_speed', { mult = 2.0, add = 0.25, priority = 1 }))
            end)
        )lua", R"({"name":"ModB","version":"1","lua_api":5,"changes":true,"uses":["server_commands"]})");

        ServerCommandsFixture fix;
        Fake fake;
        fake.settings["ServerCommands"] = 1;
        approve(fake, dir, "mod_a");
        approve(fake, dir, "mod_b");
        bsx_world_ready_event wr{sizeof wr, 1, nullptr, 0, 1};
        {
            Host host(fake.api, dir, fix.requirements(), configured_limits(fake.api));
            CHECK(host.start());
            fake.frame(1);
            fake.send(BSX_EVENT_WORLD_READY, &wr);
            fake.frame(1);
            on(host, 2);
            CHECK(std::abs(fix.move_speed - 3.25f) < 0.01f);
            const auto* cs = host.conflicts_service();
            CHECK(cs != nullptr);
            char jbuf[4096]{};
            cs->snapshot_json(cs->context, jbuf, sizeof jbuf);
            CHECK(std::string(jbuf).find("\"conflict\":true") != std::string::npos);
            CHECK(std::string(jbuf).find("\"winner\":\"mod_b\"") != std::string::npos);

            char err[256]{};
            CHECK(cs->set_hook_override(cs->context, "on_move_speed", "mod_a", 1, 10, 0, 0, err, sizeof err) == BSX_OK);
            fake.frame(2);
            // Sorted order: mod_b (eff_prio 1): (1*2.0+0.25)=2.25; mod_a (eff_prio 10): 2.25*1.5=3.375
            CHECK(std::abs(fix.move_speed - 3.375f) < 0.01f);
            CHECK(fs::exists(dir / "lua_overrides.ini"));

            CHECK(cs->set_hook_override(cs->context, "on_move_speed", "mod_a", 0, 0, 1, 1, err, sizeof err) == BSX_OK);
            fake.frame(3);
            CHECK(std::abs(fix.move_speed - 2.25f) < 0.01f);
        }
        // Reload fresh Host and confirm lua_overrides.ini mute persists across restarts.
        fix.move_speed = 1.0f;
        {
            Host host2(fake.api, dir, fix.requirements(), configured_limits(fake.api));
            CHECK(host2.start());
            fake.frame(4);
            fake.send(BSX_EVENT_WORLD_READY, &wr);
            fake.frame(4);
            on(host2, 2);
            CHECK(std::abs(fix.move_speed - 2.25f) < 0.01f);
            const auto* cs = host2.conflicts_service();
            char err[256]{};
            CHECK(cs->clear_overrides(cs->context, err, sizeof err) == BSX_OK);
            fake.frame(5);
            CHECK(std::abs(fix.move_speed - 3.25f) < 0.01f);
        }
    }

    // 11. Wave 15: Data tables (characters/skills/buffs/quests/stores/craft_tools), cooldown_ms & tweaks.json v3 auto-revert.
    {
        const auto dir = root / "wave15_tables";
        script(dir, "w15_mod", R"lua(
            bsx.on('world_ready', function()
                local chars = assert(game.characters.find('Kliff', 10))
                assert(#chars == 1 and chars[1].row == 77 and chars[1].is_farm_animal == false)
                local ci = assert(game.characters.info(77))
                assert(ci.status_group_row == 9)
                local skills = assert(game.skills.find('', 10))
                assert(skills[1].name == 'Slash_Basic' and skills[1].apply_type == 1)
                local buffs = assert(game.buffs.find('', 10))
                assert(buffs[1].max_level == 5)
                local quests = assert(game.quests.find('Prologue', 10))
                assert(quests[1].key == 1001)
                local stores = assert(game.stores.find('', 10))
                assert(stores[1].sell_percents == 250)
                local tools = assert(game.craft_tools.find('', 10))
                assert(tools[1].fail_item_row == 1980)

                assert(game.tweaks.set_item(1980, { cooldown_ms = 250 }) == true)
                assert(game.tweaks.set_buff(2, { min_level = 3, max_level = 9, use_global_timer = true }) == true)
                assert(#game.tweaks.store_list() == 1)
                assert(#game.tweaks.buff_list() == 1)
                assert(#game.tweaks.craft_tool_list() == 1)
                bsx.log('W15_TABLES_OK')
            end)
        )lua", R"({"name":"W15","version":"1","lua_api":6,"changes":true,"uses":["server_commands"]})");
        put(dir / "w15_mod/tweaks.json", R"({
            "schema_version": 3,
            "items": { "1980": { "cooldown_ms": 150 } },
            "stores": { "1": { "sell_percents": 250, "buyable_stock_count": 50, "is_blocked": true } },
            "craft_tools": { "1": { "is_blocked": true, "fail_item_row": 1999 } }
        })");

        static int64_t cooldown[3]{5000, 5000, 5000};
        static StoreTweakFields st_cur{true, 100, true, 10, true, 10, true, false, true, false, true, 1, true, 6};
        static BuffTweakFields bf_cur{true, 1, true, 5, true, false};
        static CraftToolTweakFields ct_cur{true, false, true, 1980};
        cooldown[0] = cooldown[1] = cooldown[2] = 5000;
        st_cur = {true, 100, true, 10, true, 10, true, false, true, false, true, 1, true, 6};
        bf_cur = {true, 1, true, 5, true, false};
        ct_cur = {true, false, true, 1980};

        ServerCommandsFixture fix;
        auto reqs = fix.requirements();
        reqs.read_item_cooldown = [](void*, uint16_t row, int64_t t[3], int64_t& ms, std::string& e) -> bool {
            if (row != 1980) { e = "no cooldown storage"; return false; }
            std::memcpy(t, cooldown, sizeof cooldown); ms = cooldown[0]; return true;
        };
        reqs.write_item_cooldown = [](void*, uint16_t row, const int64_t t[3], std::string& e) -> bool {
            if (row != 1980) { e = "no cooldown storage"; return false; }
            std::memcpy(cooldown, t, sizeof cooldown); return true;
        };
        reqs.read_store_tweak = [](void*, uint16_t, StoreTweakFields& o, std::string&) -> bool { o = st_cur; return true; };
        reqs.write_store_tweak = [](void*, uint16_t, const StoreTweakFields& in, std::string&) -> bool {
            if (in.set_sell_percents) st_cur.sell_percents = in.sell_percents;
            if (in.set_sellable_stock_count) st_cur.sellable_stock_count = in.sellable_stock_count;
            if (in.set_buyable_stock_count) st_cur.buyable_stock_count = in.buyable_stock_count;
            if (in.set_is_blocked) st_cur.is_blocked = in.is_blocked;
            if (in.set_fixed_price) st_cur.fixed_price = in.fixed_price;
            if (in.set_reset_day) st_cur.reset_day = in.reset_day;
            if (in.set_reset_hour) st_cur.reset_hour = in.reset_hour;
            return true;
        };
        reqs.read_buff_tweak = [](void*, uint16_t, BuffTweakFields& o, std::string&) -> bool { o = bf_cur; return true; };
        reqs.write_buff_tweak = [](void*, uint16_t, const BuffTweakFields& in, std::string&) -> bool {
            if (in.set_min_level) bf_cur.min_level = in.min_level;
            if (in.set_max_level) bf_cur.max_level = in.max_level;
            if (in.set_use_global_timer) bf_cur.use_global_timer = in.use_global_timer;
            return true;
        };
        reqs.read_craft_tool_tweak = [](void*, uint16_t, CraftToolTweakFields& o, std::string&) -> bool { o = ct_cur; return true; };
        reqs.write_craft_tool_tweak = [](void*, uint16_t, const CraftToolTweakFields& in, std::string&) -> bool {
            if (in.set_is_blocked) ct_cur.is_blocked = in.is_blocked;
            if (in.set_fail_item_row) ct_cur.fail_item_row = in.fail_item_row;
            return true;
        };
        auto build_hit = [](DataTableKind k, TableRowHit& h) {
            h = {};
            if (k == DataTableKind::Characters) {
                h.row = 77; h.key = 77; h.internal_name = "Hero_Kliff"; h.display_name = "Kliff";
                h.has_is_farm_animal = true; h.is_farm_animal = false;
                h.has_status_group_row = true; h.status_group_row = 9;
            } else if (k == DataTableKind::Skills) {
                h.row = 1; h.key = 10; h.internal_name = "Slash_Basic";
                h.has_apply_type = true; h.apply_type = 1;
            } else if (k == DataTableKind::Buffs) {
                h.row = 2; h.key = 20; h.internal_name = "Buff_Test";
                h.has_min_level = true; h.min_level = bf_cur.min_level;
                h.has_max_level = true; h.max_level = bf_cur.max_level;
            } else if (k == DataTableKind::Quests) {
                h.row = 1; h.key = 1001; h.internal_name = "Prologue_Quest";
            } else if (k == DataTableKind::Stores) {
                h.row = 1; h.key = 10; h.internal_name = "Merchant_1";
                h.has_sell_percents = true; h.sell_percents = st_cur.sell_percents;
            } else {
                h.row = 1; h.key = 5; h.internal_name = "AlchemyTool";
                h.has_fail_item_row = true; h.fail_item_row = 1980;
            }
        };
        static auto* s_build_hit = +build_hit;
        s_build_hit = +build_hit;
        reqs.search_table = [](void*, DataTableKind k, std::string_view, std::size_t, uint32_t,
                               std::vector<TableRowHit>& out, uint32_t& nc, std::string&) -> bool {
            nc = 0; TableRowHit h; (*s_build_hit)(k, h); out.push_back(h); return true;
        };
        reqs.read_table_row = [](void*, DataTableKind k, uint32_t, TableRowHit& h, std::string&) -> bool {
            (*s_build_hit)(k, h); return true;
        };
        Fake fake;
        fake.settings["ServerCommands"] = 1;
        approve(fake, dir, "w15_mod");
        {
            Host host(fake.api, dir, reqs, configured_limits(fake.api));
            CHECK(host.start());
            bsx_world_ready_event wr{sizeof wr, 1, nullptr, 0, 1};
            fake.frame(1);
            fake.send(BSX_EVENT_WORLD_READY, &wr);
            fake.frame(1);
            CHECK(fake.logged("W15_TABLES_OK"));
            CHECK(cooldown[0] == 250 && st_cur.sell_percents == 250 && st_cur.is_blocked &&
                  bf_cur.max_level == 9 && bf_cur.use_global_timer &&
                  ct_cur.is_blocked && ct_cur.fail_item_row == 1999);
        }
        // Host teardown cleanly reverts all Wave 15 item cooldown, store, buff, and craft_tool overrides.
        CHECK(cooldown[0] == 5000 && st_cur.sell_percents == 100 && !st_cur.is_blocked &&
              bf_cur.max_level == 5 && !bf_cur.use_global_timer &&
              !ct_cur.is_blocked && ct_cur.fail_item_row == 1980);
    }

    // 12. Wave 16: Active buffs, quests, factions, sublevels, dyes/visual items, cooldown/loot hooks & API 6 gating.
    {
        const auto dir = root / "wave16_world";
        script(dir, "w16_mod", R"lua(
            bsx.on('world_ready', function()
                assert(math.abs(game.gameplay.item_cooldown_scale() - 0.25) < 0.01)
                assert(math.abs(game.gameplay.loot_drop_scale() - 4.0) < 0.01)
                local ab = assert(game.buffs.active())
                assert(#ab == 1 and ab[1].buff_row == 2 and ab[1].level == 1 and ab[1].name == 'Buff_Test')
                local eb = assert(game.buffs.active(42))
                assert(#eb == 1 and eb[1].buff_row == 7 and eb[1].level == 2 and eb[1].name == 'Debuff_Burn')
                local qs = assert(game.quests.status(1002))
                assert(qs.completed == true and qs.completion_seconds == 123456)
                local qa = assert(game.quests.active())
                assert(#qa == 2)
                local qopen = assert(game.quests.active(false))
                assert(#qopen == 1 and qopen[1].completed == false and qopen[1].started == true)
                local qbad, qerr = game.quests.active('yes')
                assert(qbad == nil and type(qerr) == 'string')
                assert(game.factions.agreement(1, 2) == 4)
                assert(game.factions.agreement(5, 5) == 3)
                assert(game.factions.agreement(65535, 1) == 5)
                local sl = assert(game.skills.sublevel(101))
                assert(sl.level == 3 and sl.min_level == 1 and sl.max_level == 10)
                assert(game.skills.sublevel(999999) == nil)
                assert(#assert(game.skills.sublevels()) == 1)
                local dyes = assert(game.appearance.equipped_dyes())
                assert(#dyes == 1 and dyes[1].item_row == 1981 and dyes[1].dyes[1].color_id == 0xFF336699)
                local vis = assert(game.appearance.visual_items())
                assert(#vis == 1 and vis[1].items[1].item_row == 1981 and vis[1].items[1].sub_slot == 0)

                assert(game.hooks.add('on_item_cooldown', { mult = 0.5 }) ~= nil)
                assert(game.hooks.add('on_loot_drop', { mult = 2.0 }) ~= nil)
                assert(math.abs(game.gameplay.item_cooldown_scale() - 0.5) < 0.01)
                assert(math.abs(game.gameplay.loot_drop_scale() - 2.0) < 0.01)
                assert(game.gameplay.set_loot_drop_scale(3.5) == true)
                assert(math.abs(game.gameplay.loot_drop_scale() - 3.5) < 0.01)
                bsx.log('W16_WORLD_OK')
            end)
        )lua", R"({"name":"W16","version":"1","lua_api":6,"changes":true,"uses":["server_commands"]})");
        put(dir / "w16_mod/tweaks.json", R"({
            "schema_version": 3,
            "gameplay": { "item_cooldown_scale": 0.25, "loot_drop_scale": 4.0 }
        })");

        script(dir, "w16_api5", R"lua(
            bsx.on('world_ready', function()
                assert(game.factions == nil)
                assert(game.buffs == nil)
                assert(game.quests == nil)
                assert(game.appearance.equipped_dyes == nil)
                assert(game.appearance.visual_items == nil)
                assert(game.gameplay.item_cooldown_scale == nil)
                assert(game.gameplay.loot_drop_scale == nil)
                bsx.log('W16_API5_GATED')
            end)
        )lua", R"({"name":"W16Gate","version":"1","lua_api":5})");

        static float cool_scale = 1.0f;
        static float loot_scale = 1.0f;
        cool_scale = 1.0f;
        loot_scale = 1.0f;

        ServerCommandsFixture fix;
        auto reqs = fix.requirements();
        reqs.read_active_buffs = [](void*, uint32_t actor_key, std::vector<ActiveBuffEntry>& out, std::string&) -> bool {
            if (actor_key == 42u) {
                out = {{7u, 0xFFFFu, 1u, 2, false, "Debuff_Burn"}};
            } else {
                out = {{2u, 0xFFFFu, 0u, 1, false, "Buff_Test"}};
            }
            return true;
        };
        reqs.read_quest_status = [](void*, uint32_t id, QuestStatusEntry& out, std::string&) -> bool {
            out = {id, true, 1u, 5u, true, id == 1002u, id == 1002u ? 123456ULL : 0ULL, "Q002", "Arrival"};
            return true;
        };
        reqs.read_active_quests = [](void*, std::vector<QuestStatusEntry>& out, std::string&) -> bool {
            out = {
                {1001u, true, 0u, 2u, true, false, 0ULL, "Q001", "Prologue"},
                {1002u, true, 1u, 5u, true, true, 123456ULL, "Q002", "Arrival"},
            };
            return true;
        };
        reqs.read_faction_agreement = [](void*, uint16_t a, uint16_t b, uint8_t& ag, std::string&) -> bool {
            ag = (a == 0xFFFFu || b == 0xFFFFu) ? 5u : (a == b ? 3u : 4u); return true;
        };
        reqs.read_sublevels = [](void*, std::vector<SubLevelEntry>& out, std::string&) -> bool {
            out = {{101u, 3, true, 1, 10}}; return true;
        };
        reqs.read_equipped_dyes = [](void*, std::vector<EquippedItemDyes>& out, std::string&) -> bool {
            out = {{0u, 1981u, {{0xFF336699u, 0u, 0u, {1u, 2u, 3u, 0u, 0u, 0u}}}}}; return true;
        };
        reqs.read_visual_equip_items = [](void*, std::vector<VisualEquipSlotEntry>& out, std::string&) -> bool {
            out = {{0u, {{1981u, 0u}}}}; return true;
        };
        reqs.set_item_cooldown_scale = [](void*, float s, std::string&) -> bool { cool_scale = s; return true; };
        reqs.get_item_cooldown_scale = [](void*) -> float { return cool_scale; };
        reqs.set_loot_drop_scale = [](void*, float s, std::string&) -> bool { loot_scale = s; return true; };
        reqs.get_loot_drop_scale = [](void*) -> float { return loot_scale; };

        Fake fake;
        fake.settings["ServerCommands"] = 1;
        approve(fake, dir, "w16_mod");
        {
            Host host(fake.api, dir, reqs, configured_limits(fake.api));
            CHECK(host.start());
            bsx_world_ready_event wr{sizeof wr, 1, nullptr, 0, 1};
            fake.frame(1);
            fake.send(BSX_EVENT_WORLD_READY, &wr);
            fake.frame(1);
            CHECK(fake.logged("W16_WORLD_OK"));
            CHECK(fake.logged("W16_API5_GATED"));
            CHECK(std::abs(cool_scale - 0.5f) < 0.01f);
            CHECK(std::abs(loot_scale - 3.5f) < 0.01f);
        }
        // Host teardown cleanly reverts both tweaks.json gameplay scales to 1.0.
        CHECK(std::abs(cool_scale - 1.0f) < 0.01f);
        CHECK(std::abs(loot_scale - 1.0f) < 0.01f);
    }

    // 13. Wave 20: API 7 hooks, recipes table & tweaks.json v4, domain modules, gating & auto-revert.
    {
        const auto dir = root / "wave20_api7";
        script(dir, "w20_mod", R"lua(
            bsx.on('world_ready', function()
                local recs = assert(game.recipes.find('Potion', 10))
                assert(#recs == 1 and recs[1].name == 'Recipe_Potion' and recs[1].craft_tool_row == 9 and recs[1].fixed_material_count == 2)
                local ri = assert(game.recipes.info(1))
                assert(ri.required_knowledge_row == 55 and ri.apply_enchant_level == true)
                assert(#game.tweaks.recipe_list() == 1)

                assert(math.abs(game.gameplay.parry_range_scale() - 1.5) < 0.01)
                assert(math.abs(game.world.wind_scale() - 0.5) < 0.01)
                assert(math.abs(game.gameplay.conquest_gauge_scale() - 2.0) < 0.01)
                assert(game.world.trails_enabled() == false)

                assert(game.tweaks.set_recipe(2, { craft_tool_row = 7, required_knowledge_row = 88, apply_enchant_level = true, material_count_scale = 0.0 }) == true)
                assert(#game.tweaks.recipe_list() == 2)
                assert(game.tweaks.revert_recipe(2) == true)
                assert(#game.tweaks.recipe_list() == 1)

                assert(game.fishing.set_catch_multiplier(4) == true and game.fishing.catch_multiplier() == 4)
                assert(game.fishing.set_bug_catch_multiplier(3) == true and game.fishing.bug_catch_multiplier() == 3)
                assert(game.fishing.set_trap_chance_scale(2.5) == true)
                local bad_fish, _ = game.fishing.set_catch_multiplier(0)
                assert(bad_fish == nil)

                assert(game.pets.set_loose_loot_blocked(true) == true and game.pets.loose_loot_blocked() == true)
                assert(game.pets.set_body_loot_blocked(true) == true and game.pets.body_loot_blocked() == true)
                assert(game.mounts.set_dragon_anywhere(true) == true and game.mounts.dragon_anywhere() == true)
                assert(game.mounts.set_display_stamina_lock(true) == true and game.mounts.display_stamina_lock() == true)

                assert(game.skills.max_level(20) == 500)
                assert(game.skills.set_max_level(20, 999) == true and game.skills.max_level(20) == 999)

                assert(game.gameplay.set_parry_range_scale(2.25) == true)
                assert(game.gameplay.set_conquest_gauge_scale(1.75) == true)
                assert(game.gameplay.set_ignore_wanted_surcharge(true) == true and game.gameplay.ignore_wanted_surcharge() == true)

                assert(game.minigames.set_ban_bypass(true) == true and game.minigames.ban_bypass() == true)
                assert(game.minigames.ban_duration_days() == 1)
                assert(game.minigames.set_ban_duration_days(0) == true and game.minigames.ban_duration_days() == 0)
                assert(game.minigames.set_boss_rush_limit_scale(3.0) == true)

                assert(game.world.set_wind_scale(0.25) == true and math.abs(game.world.wind_scale() - 0.25) < 0.01)
                assert(game.world.set_trails_enabled(true) == true and game.world.trails_enabled() == true)

                assert(game.actors.has_aggro(42) == true)
                assert(game.actors.has_aggro({ key = 42 }, 99) == false)

                local cp_ok, cp_why = game.ui.close_panel('InventoryEquipmentPanel')
                assert(cp_ok == nil and type(cp_why) == 'string')

                assert(math.abs(game.appearance.character_scale(1) - 1.0) < 0.01)
                assert(game.appearance.set_character_scale(1, 1.35) == true and math.abs(game.appearance.character_scale(1) - 1.35) < 0.01)
                local dp = assert(game.appearance.dye_palettes(10))
                assert(#dp.color_groups == 1 and dp.color_groups[1].color_count == 12)
                assert(#dp.texture_palettes == 1 and dp.texture_palettes[1].texture_set_index == 4)

                assert(game.hooks.add('on_catch_quantity', { mult = 5 }) ~= nil)
                assert(game.hooks.add('on_trap_chance', { mult = 2.0 }) ~= nil)
                assert(game.hooks.add('on_parry_range', { mult = 1.5 }) ~= nil)
                assert(game.hooks.add('on_wind', { mult = 0.4 }) ~= nil)
                assert(game.hooks.add('on_conquest_gauge', { mult = 2.5 }) ~= nil)
                assert(game.hooks.add('on_boss_rush_limit', { mult = 2.0 }) ~= nil)
                bsx.log('W20_API7_OK')
            end)
        )lua", R"({"name":"W20","version":"1","lua_api":7,"changes":true,"uses":["server_commands","snapshots"]})");
        put(dir / "w20_mod/tweaks.json", R"({
            "schema_version": 4,
            "recipes": { "1": { "craft_tool_row": 9, "apply_enchant_level": true, "material_count_scale": 0.5 } },
            "gameplay": { "parry_range_scale": 1.5, "wind_scale": 0.5, "conquest_gauge_scale": 2.0, "trails_enabled": false },
            "hooks": [
                { "channel": "on_catch_quantity", "mult": 2 },
                { "channel": "on_trap_chance", "mult": 1.5 }
            ]
        })");

        script(dir, "w20_api6", R"lua(
            bsx.on('world_ready', function()
                assert(game.recipes == nil)
                assert(game.fishing == nil)
                assert(game.pets == nil)
                assert(game.mounts == nil)
                assert(game.minigames == nil)
                assert(game.skills.max_level == nil)
                assert(game.gameplay.parry_range_scale == nil)
                assert(game.world.wind_scale == nil)
                assert(game.actors.has_aggro == nil)
                assert(game.appearance.dye_palettes == nil)
                bsx.log('W20_API6_GATED')
            end)
        )lua", R"({"name":"W20Gate","version":"1","lua_api":6})");

        struct W20Fake {
            int32_t catch_qty = 1, fish_mult = 1, bug_mult = 1;
            float trap_chance = 1.0f, parry_range = 1.0f, wind = 1.0f, conquest = 1.0f, boss_rush = 1.0f;
            bool pet_loose = false, pet_body = false, dragon = false, mount_lock = false;
            bool ignore_wanted = false, ban_bypass = false, trails = true;
            uint32_t ban_days = 1;
            int32_t sublevel_cap = 500;
            float char_scale = 1.0f;
            RecipeTweakFields rec1{true, 3, true, 55, true, false, false, 1.0f, {10, 4}};
            RecipeTweakFields rec2{true, 2, true, 12, true, false, false, 1.0f, {6}};
        };
        static W20Fake s_w20;
        s_w20 = {};

        ServerCommandsFixture fix;
        auto reqs = fix.requirements();
        reqs.set_catch_quantity_scale = [](void*, int32_t m, std::string&) -> bool { s_w20.catch_qty = m; return true; };
        reqs.get_catch_quantity_scale = [](void*) -> int32_t { return s_w20.catch_qty; };
        reqs.set_fish_catch_multiplier = [](void*, int32_t m, std::string&) -> bool { s_w20.fish_mult = m; return true; };
        reqs.get_fish_catch_multiplier = [](void*) -> int32_t { return s_w20.fish_mult; };
        reqs.set_bug_catch_multiplier = [](void*, int32_t m, std::string&) -> bool { s_w20.bug_mult = m; return true; };
        reqs.get_bug_catch_multiplier = [](void*) -> int32_t { return s_w20.bug_mult; };
        reqs.set_trap_chance_scale = [](void*, float s, std::string&) -> bool { s_w20.trap_chance = s; return true; };
        reqs.get_trap_chance_scale = [](void*) -> float { return s_w20.trap_chance; };
        reqs.set_parry_range_scale = [](void*, float s, std::string&) -> bool { s_w20.parry_range = s; return true; };
        reqs.get_parry_range_scale = [](void*) -> float { return s_w20.parry_range; };
        reqs.set_wind_scale = [](void*, float s, std::string&) -> bool { s_w20.wind = s; return true; };
        reqs.get_wind_scale = [](void*) -> float { return s_w20.wind; };
        reqs.set_conquest_gauge_scale = [](void*, float s, std::string&) -> bool { s_w20.conquest = s; return true; };
        reqs.get_conquest_gauge_scale = [](void*) -> float { return s_w20.conquest; };
        reqs.set_boss_rush_limit_scale = [](void*, float s, std::string&) -> bool { s_w20.boss_rush = s; return true; };
        reqs.get_boss_rush_limit_scale = [](void*) -> float { return s_w20.boss_rush; };
        reqs.set_pet_loose_loot_blocked = [](void*, bool b, std::string&) -> bool { s_w20.pet_loose = b; return true; };
        reqs.get_pet_loose_loot_blocked = [](void*) -> bool { return s_w20.pet_loose; };
        reqs.set_pet_body_loot_blocked = [](void*, bool b, std::string&) -> bool { s_w20.pet_body = b; return true; };
        reqs.get_pet_body_loot_blocked = [](void*) -> bool { return s_w20.pet_body; };
        reqs.set_dragon_anywhere = [](void*, bool b, std::string&) -> bool { s_w20.dragon = b; return true; };
        reqs.get_dragon_anywhere = [](void*) -> bool { return s_w20.dragon; };
        reqs.set_mount_display_stamina_lock = [](void*, bool b, std::string&) -> bool { s_w20.mount_lock = b; return true; };
        reqs.get_mount_display_stamina_lock = [](void*) -> bool { return s_w20.mount_lock; };
        reqs.read_sublevel_max_level = [](void*, uint16_t, int32_t& o, std::string&) -> bool { o = s_w20.sublevel_cap; return true; };
        reqs.write_sublevel_max_level = [](void*, uint16_t, int32_t c, std::string&) -> bool { s_w20.sublevel_cap = c; return true; };
        reqs.set_ignore_wanted_surcharge = [](void*, bool b, std::string&) -> bool { s_w20.ignore_wanted = b; return true; };
        reqs.get_ignore_wanted_surcharge = [](void*) -> bool { return s_w20.ignore_wanted; };
        reqs.set_minigame_ban_bypass = [](void*, bool b, std::string&) -> bool { s_w20.ban_bypass = b; return true; };
        reqs.get_minigame_ban_bypass = [](void*) -> bool { return s_w20.ban_bypass; };
        reqs.read_minigame_ban_days = [](void*, uint32_t& o, std::string&) -> bool { o = s_w20.ban_days; return true; };
        reqs.write_minigame_ban_days = [](void*, uint32_t d, std::string&) -> bool { s_w20.ban_days = d; return true; };
        reqs.set_trails_enabled = [](void*, bool b, std::string&) -> bool { s_w20.trails = b; return true; };
        reqs.get_trails_enabled = [](void*) -> bool { return s_w20.trails; };
        reqs.snapshot_world = [](void*, uint32_t, WorldSnapshot&, std::string&) -> bool { return true; };
        reqs.check_actor_has_aggro = [](void*, uint32_t ak, uint32_t tk, bool& out, std::string&) -> bool {
            out = (ak == 42u && (tk == 0u || tk == 100u)); return true;
        };
        reqs.queue_close_ui_panel = [](void*, std::string_view, std::string& err) -> bool {
            err = "UI panel close requires a proven native close contract on this build"; return false;
        };
        reqs.read_character_scale = [](void*, uint16_t, float& o, std::string&) -> bool { o = s_w20.char_scale; return true; };
        reqs.write_character_scale = [](void*, uint16_t, float sc, std::string&) -> bool { s_w20.char_scale = sc; return true; };
        reqs.read_dye_palettes = [](void*, std::size_t, std::vector<DyeColorGroupEntry>& g,
                                    std::vector<DyeTexturePaletteEntry>& p, std::string&) -> bool {
            g = {{0u, 100u, "DyeGroup_Basic", false, 12u}};
            p = {{0u, 200u, "TexPal_Steel", false, 4u, 8u}};
            return true;
        };
        reqs.read_recipe_tweak = [](void*, uint16_t row, RecipeTweakFields& o, std::string&) -> bool {
            o = (row == 1) ? s_w20.rec1 : s_w20.rec2; return true;
        };
        reqs.write_recipe_tweak = [](void*, uint16_t row, const RecipeTweakFields& in,
                                     const std::vector<int64_t>* orig_counts, std::string&) -> bool {
            auto& dst = (row == 1) ? s_w20.rec1 : s_w20.rec2;
            if (in.set_craft_tool_row) dst.craft_tool_row = in.craft_tool_row;
            if (in.set_required_knowledge_row) dst.required_knowledge_row = in.required_knowledge_row;
            if (in.set_apply_enchant_level) dst.apply_enchant_level = in.apply_enchant_level;
            if (in.set_material_count_scale && orig_counts) {
                dst.material_counts.resize(orig_counts->size());
                for (std::size_t i = 0; i < orig_counts->size(); ++i)
                    dst.material_counts[i] = static_cast<int64_t>(std::llround((*orig_counts)[i] * in.material_count_scale));
            }
            return true;
        };
        reqs.search_table = [](void*, DataTableKind k, std::string_view, std::size_t, uint32_t,
                               std::vector<TableRowHit>& out, uint32_t& nc, std::string&) -> bool {
            nc = 0;
            if (k == DataTableKind::Recipes) {
                TableRowHit h;
                h.row = 1; h.key = 100; h.internal_name = "Recipe_Potion";
                h.has_craft_tool_row = true; h.craft_tool_row = s_w20.rec1.craft_tool_row;
                h.has_required_knowledge_row = true; h.required_knowledge_row = s_w20.rec1.required_knowledge_row;
                h.has_item_consume_type = true; h.item_consume_type = 1;
                h.has_apply_enchant_level = true; h.apply_enchant_level = s_w20.rec1.apply_enchant_level;
                h.has_fixed_material_count = true; h.fixed_material_count = 2;
                out.push_back(h);
                return true;
            }
            return true;
        };
        reqs.read_table_row = [](void*, DataTableKind k, uint32_t row, TableRowHit& h, std::string&) -> bool {
            h = {};
            if (k == DataTableKind::Recipes) {
                h.row = row; h.key = 100; h.internal_name = "Recipe_Potion";
                h.has_craft_tool_row = true; h.craft_tool_row = s_w20.rec1.craft_tool_row;
                h.has_required_knowledge_row = true; h.required_knowledge_row = s_w20.rec1.required_knowledge_row;
                h.has_item_consume_type = true; h.item_consume_type = 1;
                h.has_apply_enchant_level = true; h.apply_enchant_level = s_w20.rec1.apply_enchant_level;
                h.has_fixed_material_count = true; h.fixed_material_count = 2;
                return true;
            }
            return true;
        };

        Fake fake;
        fake.settings["ServerCommands"] = 1;
        fake.settings["SnapshotProvider"] = 1;
        approve(fake, dir, "w20_mod");
        {
            Host host(fake.api, dir, reqs, configured_limits(fake.api));
            CHECK(host.start());
            bsx_world_ready_event wr{sizeof wr, 1, nullptr, 0, 1};
            fake.frame(1);
            fake.send(BSX_EVENT_WORLD_READY, &wr);
            fake.frame(1);
            CHECK(fake.logged("W20_API7_OK"));
            CHECK(fake.logged("W20_API6_GATED"));
            CHECK(s_w20.catch_qty == 10 && s_w20.fish_mult == 4 && s_w20.bug_mult == 3);
            CHECK(s_w20.sublevel_cap == 999 && s_w20.ban_days == 0);
            CHECK(std::abs(s_w20.char_scale - 1.35f) < 0.01f);
            CHECK(s_w20.rec1.craft_tool_row == 9 && s_w20.rec1.apply_enchant_level);
            CHECK(s_w20.rec1.material_counts.size() == 2 && s_w20.rec1.material_counts[0] == 5 && s_w20.rec1.material_counts[1] == 2);
            CHECK(s_w20.rec2.craft_tool_row == 2 && s_w20.rec2.material_counts[0] == 6);
        }
        // Host teardown cleanly reverts all Wave 20 hook channels, recipes, sublevel cap, ban days, and character scale.
        CHECK(s_w20.catch_qty == 1 && s_w20.fish_mult == 1 && s_w20.bug_mult == 1);
        CHECK(std::abs(s_w20.trap_chance - 1.0f) < 0.01f);
        CHECK(std::abs(s_w20.parry_range - 1.0f) < 0.01f);
        CHECK(std::abs(s_w20.wind - 1.0f) < 0.01f);
        CHECK(std::abs(s_w20.conquest - 1.0f) < 0.01f);
        CHECK(std::abs(s_w20.boss_rush - 1.0f) < 0.01f);
        CHECK(!s_w20.pet_loose && !s_w20.pet_body && !s_w20.dragon && !s_w20.mount_lock);
        CHECK(!s_w20.ignore_wanted && !s_w20.ban_bypass && s_w20.trails);
        CHECK(s_w20.sublevel_cap == 500 && s_w20.ban_days == 1);
        CHECK(std::abs(s_w20.char_scale - 1.0f) < 0.01f);
        CHECK(s_w20.rec1.craft_tool_row == 3 && !s_w20.rec1.apply_enchant_level);
        CHECK(s_w20.rec1.material_counts[0] == 10 && s_w20.rec1.material_counts[1] == 4);
    }

    // 14. Wave 21: 9 passive events, pets.observed, audited action helpers, gating & safety refusal.
    {
        const auto dir = root / "wave21_api7";
        script(dir, "w21_mod", R"lua(
            bsx.on('fishing_result', function(e)
                assert(e.matched == true and e.actor_key == 42 and e.category_key == 1001)
                bsx.log('W21_EV_FISHING')
            end)
            bsx.on('loot_pickup', function(e)
                assert(e.kind == 'interaction_reward' and e.actor_key == 42 and e.interaction_key == 77 and e.target_key == 88 and e.result == 0)
                bsx.log('W21_EV_LOOT')
            end)
            bsx.on('skill_learned', function(e)
                assert(e.skill_key == 501 and e.level == 3 and e.reason == 2 and e.result == 0)
                bsx.log('W21_EV_SKILL_LEARN')
            end)
            bsx.on('skill_reset', function(e)
                assert(e.category == 4 and e.result == 0)
                bsx.log('W21_EV_SKILL_RESET')
            end)
            bsx.on('pet_summoned', function(e)
                assert(e.action == 'summon' and e.mercenary_no == '1234567890123456789' and e.actor_key == 99 and e.result == 0)
                bsx.log('W21_EV_PET')
            end)
            bsx.on('quest_dialogue', function(e)
                assert(e.actor_key == 120 and e.dialog_id == 9001 and e.dialog_sub == -1 and e.speaking == true)
                bsx.log('W21_EV_DLG')
            end)
            bsx.on('journal_unlocked', function(e)
                assert(e.count == 2 and e.key == 3003 and e.mode == 1 and e.category == 2 and e.clear == true)
                bsx.log('W21_EV_JOURNAL')
            end)
            bsx.on('minigame_record', function(e)
                assert(e.key == 4004 and math.abs(e.value - 98.5) < 0.01 and e.updated == true)
                bsx.log('W21_EV_MG_REC')
            end)
            bsx.on('boss_rush_event', function(e)
                assert(e.phase == 'play' and e.event_name == 'Win' and e.round == 3 and e.round_limit == 5)
                bsx.log('W21_EV_BOSSRUSH')
            end)

            bsx.on('world_ready', function()
                local obs = assert(game.pets.observed())
                assert(#obs == 1 and obs[1].mercenary_no == '1234567890123456789' and obs[1].actor_key == 99 and obs[1].action == 'summon')

                assert(game.pets.summon('1234567890123456789') == true)
                assert(game.pets.dismiss(555) == true)
                assert(game.appearance.set_decoration(2, 7, false) == true)
                assert(game.appearance.rebuild() == true)
                assert(game.skills.learn(501, 3, 2) == true)
                assert(game.skills.reset(4) == true)
                assert(game.interaction.auto_pickup() == true)

                local ok1, r1 = game.pets.summon(999)
                assert(ok1 == nil and type(r1) == 'string')
                local ok2, r2 = game.interaction.auto_pickup()
                assert(ok2 == nil and type(r2) == 'string')
                bsx.log('W21_API7_ACTIONS_OK')
            end)
        )lua", R"({"name":"W21","version":"1","lua_api":7,"changes":true,"uses":["server_commands"]})");

        script(dir, "w21_ro", R"lua(
            bsx.on('combat_damage', function(e)
                if e.is_ability then
                    assert(e.amount == 5 and e.raw_delta == '-5000' and not e.is_heal and
                           e.target_key == 556 and e.attacker_key == 42 and
                           e.is_player_attacker and not e.is_player_target and e.realm == 'server')
                    bsx.log('W21_EV_ABILITY_DAMAGE')
                    return
                end
                assert(e.is_ability == false)
                assert(e.amount == 420 and e.raw_delta == '-420000' and e.is_heal == false and
                       e.target_key == 555 and e.attacker_key == 42 and
                       e.is_player_target == false and e.is_player_attacker == true and
                       e.realm == 'server' and e.flag == 7)
                bsx.log('W21_EV_COMBAT_DAMAGE')
            end)
            bsx.on('world_ready', function()
                assert(game.pets.observed ~= nil)
                assert(game.pets.summon == nil)
                assert(game.interaction ~= nil and game.interaction.auto_pickup == nil)
                assert(game.appearance.set_decoration == nil)
                assert(game.skills.learn == nil)
                bsx.log('W21_RO_GATED')
            end)
        )lua", R"({"name":"W21ReadOnly","version":"1","lua_api":7,"changes":false})");

        script(dir, "w21_api6", R"lua(
            local ok = pcall(bsx.on, 'fishing_result', function() end)
            assert(not ok)
            assert(not pcall(bsx.on, 'combat_damage', function() end))
            bsx.on('world_ready', function()
                assert(game.interaction == nil)
                assert(game.pets == nil)
                bsx.log('W21_API6_GATED')
            end)
        )lua", R"({"name":"W21Gate","version":"1","lua_api":6})");

        struct W21Mock {
            std::vector<Wave21EventRecord> q;
            std::vector<bool> enabled_kinds = std::vector<bool>(11, false);
            bool fail_second = false;
            int summon_calls = 0;
            uint64_t last_summon = 0, last_dismiss = 0;
            uint32_t deco_idx = 0, learn_key = 0;
            uint8_t deco_val = 0, deco_flag = 0, learn_rsn = 0, reset_cat = 0;
            int32_t learn_lvl = 0;
            bool rebuild_called = false;
            int pickup_calls = 0;
        };
        static W21Mock s_w21;
        s_w21 = {};

        auto push_rec = [](Wave21EventKind k, auto&& fill) {
            Wave21EventRecord r{}; r.kind = k; fill(r); s_w21.q.push_back(r);
        };
        push_rec(Wave21EventKind::FishingResult, [](Wave21EventRecord& r) { r.u32_a = 42; r.u32_b = 1001; r.b0 = 1; });
        push_rec(Wave21EventKind::LootPickup, [](Wave21EventRecord& r) {
            std::strcpy(r.text0, "interaction_reward"); r.u32_a = 42; r.u32_b = 77; r.u32_c = 88; r.i32_a = 0;
        });
        push_rec(Wave21EventKind::SkillLearned, [](Wave21EventRecord& r) { r.u32_a = 501; r.i32_a = 3; r.b0 = 2; r.i32_b = 0; });
        push_rec(Wave21EventKind::SkillReset, [](Wave21EventRecord& r) { r.b0 = 4; r.i32_a = 0; });
        push_rec(Wave21EventKind::PetSummoned, [](Wave21EventRecord& r) {
            std::strcpy(r.text0, "summon"); r.u64_a = 1234567890123456789ULL; r.u32_a = 99; r.i32_a = 0;
        });
        push_rec(Wave21EventKind::QuestDialogue, [](Wave21EventRecord& r) { r.u32_a = 120; r.i32_a = 9001; r.i32_b = -1; r.b0 = 1; });
        push_rec(Wave21EventKind::JournalUnlocked, [](Wave21EventRecord& r) { r.u32_a = 2; r.u32_b = 3003; r.b0 = 1; r.i32_a = 2; r.b1 = 1; });
        push_rec(Wave21EventKind::MinigameRecord, [](Wave21EventRecord& r) { r.u32_a = 4004; r.f32_a = 98.5f; r.b0 = 1; });
        push_rec(Wave21EventKind::BossRushEvent, [](Wave21EventRecord& r) {
            std::strcpy(r.text0, "play"); std::strcpy(r.text1, "Win"); r.u32_a = 3; r.u32_b = 5;
        });
        push_rec(Wave21EventKind::CombatDamage, [](Wave21EventRecord& r) {
            r.u32_a = 555; r.u32_b = 42; r.u32_c = (2u | 8u); r.i32_a = 420;
            r.u64_a = static_cast<uint64_t>(-420000LL); r.b1 = 7;
        });
        push_rec(Wave21EventKind::CombatDamage, [](Wave21EventRecord& r) {
            server_commands::Command cmd{};
            cmd.source_key = 42; cmd.target_key = 556; cmd.delta = -25000;
            CHECK(server_commands::ability_damage_event(cmd, {DamageResult::State::Applied, 556, 5000, 0}, r));
        });

        ServerCommandsFixture fix;
        auto reqs = fix.requirements();
        reqs.enable_wave21_event = [](void*, Wave21EventKind k, std::string&) -> bool {
            const auto idx = static_cast<std::size_t>(k);
            if (idx < s_w21.enabled_kinds.size()) s_w21.enabled_kinds[idx] = true;
            return true;
        };
        reqs.drain_wave21_events = [](void*, Wave21EventRecord* out, std::size_t cap, std::size_t& got) {
            got = 0;
            while (got < cap && !s_w21.q.empty()) {
                out[got++] = s_w21.q.front();
                s_w21.q.erase(s_w21.q.begin());
            }
        };
        reqs.get_observed_pets = [](void*, std::vector<ObservedPetEntry>& out, std::string&) -> bool {
            out = {{1234567890123456789ULL, 99u, "summon"}};
            return true;
        };
        reqs.pet_summon = [](void*, uint64_t m, std::string& err) -> bool {
            ++s_w21.summon_calls;
            if (s_w21.summon_calls > 1) { err = "unsafe on FRAME"; return false; }
            s_w21.last_summon = m; return true;
        };
        reqs.pet_dismiss = [](void*, uint64_t m, std::string&) -> bool { s_w21.last_dismiss = m; return true; };
        reqs.appearance_set_decoration = [](void*, uint32_t i, uint8_t v, uint8_t f, std::string&) -> bool {
            s_w21.deco_idx = i; s_w21.deco_val = v; s_w21.deco_flag = f; return true;
        };
        reqs.appearance_rebuild = [](void*, std::string&) -> bool { s_w21.rebuild_called = true; return true; };
        reqs.skill_learn = [](void*, uint32_t k, int32_t l, uint8_t r, std::string&) -> bool {
            s_w21.learn_key = k; s_w21.learn_lvl = l; s_w21.learn_rsn = r; return true;
        };
        reqs.skill_reset = [](void*, uint8_t c, std::string&) -> bool { s_w21.reset_cat = c; return true; };
        reqs.interaction_auto_pickup = [](void*, std::string& err) -> bool {
            ++s_w21.pickup_calls;
            if (s_w21.pickup_calls > 1) { err = "requires active gimmick state"; return false; }
            return true;
        };

        Fake fake;
        fake.settings["ServerCommands"] = 1;
        approve(fake, dir, "w21_mod");
        approve(fake, dir, "w21_ro");
        Host host(fake.api, dir, reqs, configured_limits(fake.api));
        CHECK(host.start());
        bsx_world_ready_event wr{sizeof wr, 1, nullptr, 0, 1};
        fake.frame(1);
        fake.send(BSX_EVENT_WORLD_READY, &wr);
        fake.frame(2);
        for (const char* line : {
            "W21_EV_FISHING", "W21_EV_LOOT", "W21_EV_SKILL_LEARN", "W21_EV_SKILL_RESET",
            "W21_EV_PET", "W21_EV_DLG", "W21_EV_JOURNAL", "W21_EV_MG_REC", "W21_EV_BOSSRUSH",
            "W21_EV_COMBAT_DAMAGE", "W21_EV_ABILITY_DAMAGE", "W21_API7_ACTIONS_OK", "W21_RO_GATED", "W21_API6_GATED"}) {
            CHECK(fake.logged(line));
        }
        for (std::size_t k = 1; k <= 10; ++k) CHECK(s_w21.enabled_kinds[k]);
        CHECK(s_w21.last_summon == 1234567890123456789ULL);
        CHECK(s_w21.last_dismiss == 555ULL);
        CHECK(s_w21.deco_idx == 2 && s_w21.deco_val == 7 && s_w21.deco_flag == 0);
        CHECK(s_w21.rebuild_called);
        CHECK(s_w21.learn_key == 501 && s_w21.learn_lvl == 3 && s_w21.learn_rsn == 2);
        CHECK(s_w21.reset_cat == 4);
    }

    // Safe-tier Lua API 7 bsx.memory info + non-blocking worker trim + global 30s cooldown.
    {
        const auto dir = root / "memory_mod";
        script(dir, "mem_api6", R"lua(
            assert(bsx.memory == nil)
            bsx.log('MEM_API6_GATED')
        )lua", R"({"name":"MemApi6","version":"1","lua_api":6})");

        script(dir, "mem_first", R"lua(
            local info = assert(bsx.memory.info())
            assert(type(info.working_set_mb) == 'number' and info.working_set_mb > 0)
            assert(type(info.peak_working_set_mb) == 'number' and info.peak_working_set_mb >= info.working_set_mb * 0.99)
            assert(type(info.private_mb) == 'number' and info.private_mb > 0)
            assert(type(info.system_total_mb) == 'number' and info.system_total_mb > 0)
            assert(type(info.system_avail_mb) == 'number' and info.system_avail_mb >= 0)
            assert(type(info.system_load_pct) == 'number' and info.system_load_pct >= 0 and info.system_load_pct <= 100)
            assert(type(info.window_focused) == 'boolean')
            assert(info.cooldown_remaining_sec == 0)
            assert(info.trim_in_progress == false)
            assert(info.last_trim_seq == 0)

            local t1 = assert(bsx.memory.trim())
            assert(type(t1.before_mb) == 'number' and t1.before_mb > 0)
            assert(type(t1.after_mb) == 'number' and t1.after_mb >= 0)
            assert(type(t1.freed_mb) == 'number' and t1.freed_mb >= 0)
            assert(t1.cooldown_sec == 30)
            assert(t1.pending == true)

            local t2, r2 = bsx.memory.trim()
            assert(t2 == nil and type(r2) == 'string' and r2:sub(1, 8) == 'cooldown')
            local info2 = assert(bsx.memory.info())
            assert(info2.cooldown_remaining_sec > 0)
            bsx.log('MEM_FIRST_OK')

            local async_logged = false
            bsx.on('frame', function()
                if async_logged then return end
                local cur = bsx.memory.info()
                if cur and cur.last_trim_seq >= 1 and cur.trim_in_progress == false then
                    assert(cur.last_trim_before_mb > 0 and cur.last_trim_after_mb >= 0 and cur.last_trim_freed_mb >= 0)
                    async_logged = true
                    bsx.log('MEM_ASYNC_DONE_OK')
                end
            end)
        )lua", R"({"name":"MemFirst","version":"1","lua_api":7})");

        script(dir, "mem_second", R"lua(
            local t3, r3 = bsx.memory.trim()
            assert(t3 == nil and type(r3) == 'string' and r3:sub(1, 8) == 'cooldown')
            bsx.log('MEM_COOLDOWN_SHARED_OK')
        )lua", R"({"name":"MemSecond","version":"1","lua_api":7,"requires":["mem_first"]})");

        Fake fake;
        Host host(fake.api, dir);
        CHECK(host.start());
        fake.frame(1);
        CHECK(fake.logged("MEM_API6_GATED"));
        CHECK(fake.logged("MEM_FIRST_OK"));
        CHECK(fake.logged("MEM_COOLDOWN_SHARED_OK"));
        for (int i = 0; i < 200 && !fake.logged("MEM_ASYNC_DONE_OK"); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            fake.frame(static_cast<uint64_t>(2 + i));
        }
        CHECK(fake.logged("MEM_ASYNC_DONE_OK"));
        auto* con = host.console_service();
        CHECK(con && con->submit(con->context, "return bsx.memory == nil", 24) == 1);
        fake.frame(205);
    }

    // Regression: 1-click approval reload stops multi-panel scripts cleanly instead of leaking panels.
    {
        const auto dir = root / "approval_reload_panels";
        script(dir, "tri_panel", R"lua(
            local p1 = assert(bsx.ui.panel('P1'))
            local p2 = assert(bsx.ui.panel('P2'))
            local p3 = assert(bsx.ui.panel('P3'))
            p1:text('one')
            p2:text('two')
            p3:text('three')
            bsx.log('TRI_PANEL_LOADED')
        )lua", R"({"name":"TriPanel","version":"1","lua_api":5,"changes":true})");

        const auto plug_dir = dir.parent_path() / "approval_reload_plugins";
        fs::create_directories(plug_dir);
        const auto plug_utf8 = plug_dir.u8string();
        Fake fake;
        fake.api.plugin_dir_utf8 = plug_utf8.c_str();
        fake.api.config_int = [](bsx_plugin*, const char* sec, const char* key, int32_t fallback) -> int32_t {
            if (std::strcmp(sec, "Lua") == 0 && std::strcmp(key, "ServerCommands") == 0) return 0;
            return fallback;
        };
        Host host(fake.api, dir);
        CHECK(host.start());
        fake.frame(1);
        CHECK(fake.logged("TRI_PANEL_LOADED"));
        auto* ui5 = host.ui_v5_service();
        CHECK(ui5 != nullptr);
        bsx_lua_ui_panel_v5 panels[8]{};
        CHECK(ui5->snapshot(ui5->context, panels, 8) == 3);

        auto* ap2 = host.approval_v2_service();
        CHECK(ap2 != nullptr);
        uint8_t restart = 0;
        char err[256]{};
        CHECK(ap2->approve_and_enable_caps(ap2->context, "tri_panel", BSX_LUA_CAP_SERVER_COMMANDS, &restart, err, sizeof err) == BSX_OK);
        fake.frame(2);

        CHECK(ui5->snapshot(ui5->context, panels, 8) == 3);
        const auto statuses = host.status();
        CHECK(statuses.size() == 1);
        CHECK(statuses[0].state == "on");
        CHECK(statuses[0].error_count == 0);
        CHECK(statuses[0].last_error.empty());
    }

    // Safe-tier Lua API 7 bsx.every repeating timers + bsx.system telemetry/clipboard.
    {
        const auto dir = root / "every_system_mod";
        script(dir, "sys_api6", R"lua(
            assert(bsx.every == nil)
            assert(bsx.system == nil)
            bsx.log('SYS_API6_GATED')
        )lua", R"({"name":"SysApi6","version":"1","lua_api":6})");

        script(dir, "sys_api7", R"lua(
            local ticks = 0
            local h
            h = bsx.every(16, function()
                ticks = ticks + 1
                if ticks >= 3 then
                    assert(h:off() == true)
                    assert(h:active() == false)
                    bsx.log('EVERY_CANCELLED_OK')
                    bsx.after(60, function()
                        assert(ticks == 3)
                        local si = assert(bsx.system.info())
                        assert(type(si.viewport_w) == 'number' and si.viewport_w > 0)
                        assert(type(si.viewport_h) == 'number' and si.viewport_h > 0)
                        assert(type(si.frame_count) == 'number' and si.frame_count >= 2)
                        assert(type(si.fps) == 'number' and si.fps > 0)
                        assert(type(si.frame_ms) == 'number' and si.frame_ms > 0)
                        assert(type(si.fps_1pct_low) == 'number' and si.fps_1pct_low > 0)
                        assert(type(si.uptime_sec) == 'number' and si.uptime_sec >= 0)
                        assert(type(si.window_focused) == 'boolean')
                        assert(type(si.monitor_hz) == 'number' and si.monitor_hz >= 0)
                        local cp_ok, cp_err = bsx.system.copy_text('CDAL-BSX-OK')
                        assert(cp_ok == true or (cp_ok == nil and type(cp_err) == 'string'))
                        assert(type(bsx.system.paste_text) == 'function')
                        local pt_ok, pt_err = bsx.system.paste_text()
                        assert(type(pt_ok) == 'string' or (pt_ok == nil and type(pt_err) == 'string'))

                        local ms = bsx.draw.measure_text('Crimson Sentinel', 1.25, 'bold')
                        assert(ms and ms.w > 40 and ms.h > 15)
                        assert(bsx.draw.text(20, 20, 'Heavy', '#FFFFFFFF', 1.0, 'sans', 'heavy') == true)
                        local wl, wl_err = bsx.draw.world_line(0, 1, 5, 0, 2, 12, '#FF6600FF', 2.0)
                        assert(wl == false and type(wl_err) == 'string')
                        local wc = bsx.draw.world_circle(0, 1, 8, 2.0, '#00FFAAFF', true, 1.5, 12)
                        assert(wc == false)
                        local ws = bsx.draw.world_sphere(0, 1, 8, 0.5, '#FF3300FF', true, true)
                        assert(ws == false)
                        bsx.log('SYSTEM_INFO_OK')
                    end)
                end
            end)
            assert(h and h:active())
        )lua", R"({"name":"SysApi7","version":"1","lua_api":7})");

        Fake fake;
        Host host(fake.api, dir);
        CHECK(host.start());
        fake.frame(1);
        CHECK(fake.logged("SYS_API6_GATED"));
        for (int i = 0; i < 60 && !fake.logged("SYSTEM_INFO_OK"); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(15));
            fake.frame(static_cast<uint64_t>(2 + i));
        }
        CHECK(fake.logged("EVERY_CANCELLED_OK"));
        CHECK(fake.logged("SYSTEM_INFO_OK"));
        auto* con = host.console_service();
        CHECK(con && con->submit(con->context, "return bsx.system == nil", 24) == 1);
        fake.frame(70);
    }

    // 3D draw helpers (world_line, world_circle, world_sphere) + heavy outline style + 100M actor stat delta cap.
    {
        const auto dir = root / "draw3d_and_stat100m";
        script(dir, "fx3d", R"lua(
            bsx.on('frame', function()
                if not game.player_state().world_ready then return end
                bsx.draw.clear()
                local ms = assert(bsx.draw.measure_text('Burn 2', 0.9, 'sans'))
                assert(ms.w > 15 and ms.h > 10)
                assert(bsx.draw.text(10, 10, 'CRIT', '#FFD100FF', 1.4, 'impact', 'heavy') == true)
                assert(bsx.draw.world_line(0, 1.5, 5, 2, 2.5, 10, '#FF6622FF', 2.5) == true)
                assert(bsx.draw.world_line(0, 1.5, -3.99, 0, 1.5, 6.0, '#FFAA00FF', 2.0) == true) -- crosses near plane cleanly
                assert(bsx.draw.world_line(0, 1.5, -10, 0, 1.5, -6, '#FFFFFFFF', 1.0) == false) -- behind camera
                assert(bsx.draw.world_circle(0, 0.5, 10, 2.5, '#38BDF8AA', false, 2.0, 16) == true)
                assert(bsx.draw.world_circle(0, 0.5, 10, 2.5, '#38BDF844', true, 1.0, 12) == true)
                assert(bsx.draw.world_sphere(0, 1.5, 10, 0.45, '#FF4500FF', true, true) == true)
                assert(game.stats.add_actor(102, 0, -2500000) == true)
                local bad_hi, why_hi = game.stats.add_actor(102, 0, -100000001)
                assert(bad_hi == nil and string.find(why_hi, 'delta', 1, true))
                bsx.log('FX3D_AND_100M_OK')
            end)
        )lua", R"({"name":"FX3D","version":"1","lua_api":7,"changes":true,"uses":["ui","snapshots","server_commands"]})");

        ServerCommandsFixture fix;
        auto reqs = fix.requirements();
        reqs.get_camera_pose = [](void*, CameraPoseSnapshot& out, std::string&) -> bool {
            out = {true, 0.0f, 1.5f, -4.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 65.0f, 0.0f};
            return true;
        };
        reqs.snapshot_world = [](void*, uint32_t, WorldSnapshot& out, std::string&) -> bool {
            out = {}; out.sequence = 1; out.controlled = 0x1000; out.controlled_key = 100;
            out.actors = {{0x1000, 100, true, false, false, true, {0, 0, 0}},
                          {0x2000, 102, false, false, false, true, {0, 0, 10}}};
            return true;
        };
        Fake fake;
        fake.settings["SnapshotProvider"] = 1;
        fake.settings["ServerCommands"] = 1;
        approve(fake, dir, "fx3d");
        Host host(fake.api, dir, reqs, configured_limits(fake.api));
        CHECK(host.start());
        bsx_world_ready_event wr{sizeof wr, 1, nullptr, 0, 1};
        fake.send(BSX_EVENT_WORLD_READY, &wr);
        fake.frame(1);
        CHECK(fake.logged("FX3D_AND_100M_OK"));
        CHECK(fix.actor_stats.size() == 1 && fix.actor_stats[0].delta == -2500000);
        auto* d4 = host.draw_v4_service();
        CHECK(d4 != nullptr);
        std::vector<bsx_lua_draw_primitive_v4> draws(BSX_LUA_DRAW_V4_MAX_PRIMITIVES);
        const size_t n = d4->snapshot(d4->context, draws.data(), draws.size());
        CHECK(n > 30);
        CHECK(draws[0].text_style == BSX_LUA_TEXT_STYLE_HEAVY_OUTLINE);
    }

    // Native VFX lifecycle (API 7+): exact proj_x/proj_y projection override, spawn, transform, catalog, active, stop, cleanup.
    {
        const auto dir = root / "vfx_mod";
        script(dir, "vfx_mod", R"lua(
            bsx.on('world_ready', function()
                local pt = assert(game.camera.world_to_screen(5, 3.5, 6))
                -- dx=5, dy=2, dz=10, proj_x=1.0, proj_y=2.0 on 1920x1080 -> sx=1440, sy=324
                assert(math.abs(pt.x - 1440.0) < 0.5 and math.abs(pt.y - 324.0) < 0.5)
                local av = assert(game.vfx.available())
                assert(av.available and av.can_spawn and av.can_transform and av.can_stop and av.can_catalog and av.can_sockets)
                local socks = assert(game.vfx.sockets())
                assert(#socks >= 2 and socks[1] == 'Bip01_Head')
                local cat = assert(game.vfx.catalog('fire', 1000))
                assert(cat.total == 2 and #cat == 2 and string.find(cat[1].path, 'fire', 1, true) and cat[1].kind == 'action')
                local h1 = assert(game.vfx.spawn(cat[1].path, {x = 10, y = 2, z = 20, scale = 1.5}))
                assert(h1:id() >= 1 and h1:alive() == true)
                local inf = assert(h1:info())
                assert(inf.prepared == true and inf.cpu_active == true and inf.gpu_active == true and inf.attached == false)
                assert(h1:set_pos(12, 3, 22) == true)
                assert(h1:set_transform({x = 14, y = 4, z = 24, ry = 45, scale = 2.0}) == true)
                local h2 = assert(game.vfx.spawn({path = 'effect/magic/holy_shield.effect', attach_actor = 0x1000, bone = 'Bip01 Spine1', duration = 10}))
                assert(assert(h2:info()).attached == true)
                local act = game.vfx.active()
                assert(#act == 2)
                assert(h1:stop(0.25) == true and h1:alive() == false and h1:info() == nil)
                assert(#game.vfx.active() == 1)
                assert(h2:alive() == true)
                bsx.log('VFX_LIFECYCLE_OK')
            end)
        )lua", R"({"name":"VfxMod","version":"1","lua_api":7,"changes":true})");

        script(dir, "vfx_ro", R"lua(
            bsx.on('world_ready', function()
                assert(game.vfx ~= nil and game.vfx.available ~= nil and game.vfx.catalog ~= nil and game.vfx.sockets ~= nil)
                assert(#assert(game.vfx.sockets()) >= 2)
                assert(game.vfx.spawn == nil and game.vfx.stop_all == nil)
                bsx.log('VFX_RO_OK')
            end)
        )lua", R"({"name":"VfxRo","version":"1","lua_api":7,"changes":false})");

        script(dir, "vfx_api6", R"lua(
            bsx.on('world_ready', function()
                assert(game.vfx == nil)
                bsx.log('VFX_API6_OK')
            end)
        )lua", R"({"name":"VfxApi6","version":"1","lua_api":6})");

        struct VfxMockState {
            uint64_t next_id = 1;
            struct Entry {
                uint64_t id = 0;
                std::string path;
                std::uintptr_t attach_actor = 0;
                std::string bone;
                float x = 0, y = 0, z = 0, scale = 1.0f;
            };
            std::vector<Entry> entries;
            int stop_handles_calls = 0;
            std::size_t stopped_on_cleanup = 0;
        };
        static VfxMockState s_vfx;
        s_vfx = {};

        ServerCommandsFixture fix;
        auto reqs = fix.requirements();
        reqs.get_camera_pose = [](void*, CameraPoseSnapshot& out, std::string&) -> bool {
            out = {true, 0.0f, 1.5f, -4.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 65.0f, 0.0f, true, 1.0f, 2.0f};
            return true;
        };
        reqs.vfx_availability = [](void*) -> VfxAvailability { return {true, true, true, true, true, true, ""}; };
        reqs.vfx_catalog = [](void*, std::string_view filter, uint32_t, std::vector<VfxCatalogEntry>& out, uint32_t& total, std::string&) -> bool {
            const std::vector<VfxCatalogEntry> all{
                {1, "effect/magic/fireball.action.effect", "action"},
                {2, "effect/magic/ice_lance.action.effect", "action"},
                {3, "effect/weapon/fire_blade.level.effect", "level"},
            };
            out.clear(); total = 0;
            for (const auto& e : all) {
                if (!filter.empty() && e.path.find(filter) == std::string::npos) continue;
                ++total; out.push_back(e);
            }
            return true;
        };
        reqs.vfx_sockets = [](void*, std::uintptr_t, std::vector<std::string>& out, std::string&) -> bool {
            out = {"Bip01_Head", "Bip01_L_Hand", "Bip01_R_Hand", "Bip01_Spine1"};
            return true;
        };
        reqs.vfx_spawn = [](void*, const VfxSpawnParams& p, uint64_t& id, std::string&) -> bool {
            id = s_vfx.next_id++;
            s_vfx.entries.push_back({id, p.path, p.attach_actor, p.bone, p.x, p.y, p.z, p.scale_x});
            return true;
        };
        reqs.vfx_set_transform = [](void*, uint64_t id, const VfxTransformParams& xf, std::string&) -> bool {
            for (auto& e : s_vfx.entries) if (e.id == id) {
                if (xf.has_pos) { e.x = xf.x; e.y = xf.y; e.z = xf.z; }
                if (xf.has_scale) { e.scale = xf.scale_x; }
                return true;
            }
            return false;
        };
        reqs.vfx_stop = [](void*, uint64_t id, float, std::string&) -> bool {
            for (std::size_t i = 0; i < s_vfx.entries.size(); ++i) {
                if (s_vfx.entries[i].id == id) {
                    s_vfx.entries.erase(s_vfx.entries.begin() + static_cast<std::ptrdiff_t>(i));
                    return true;
                }
            }
            return false;
        };
        reqs.vfx_is_alive = [](void*, uint64_t id) -> bool {
            for (const auto& e : s_vfx.entries) if (e.id == id) return true;
            return false;
        };
        reqs.vfx_list_active = [](void*, const std::vector<uint64_t>& ids, std::vector<VfxActiveInfo>& out) -> bool {
            out.clear();
            for (uint64_t id : ids) for (const auto& e : s_vfx.entries) if (e.id == id)
                out.push_back({e.id, e.path, true, false, e.attach_actor, e.bone, e.x, e.y, e.z, e.scale,
                               true, e.attach_actor != 0, true, true});
            return true;
        };
        reqs.vfx_stop_handles = [](void*, const std::vector<uint64_t>& ids, float) {
            ++s_vfx.stop_handles_calls;
            s_vfx.stopped_on_cleanup += ids.size();
            for (uint64_t id : ids) {
                for (std::size_t i = 0; i < s_vfx.entries.size(); ++i) {
                    if (s_vfx.entries[i].id == id) {
                        s_vfx.entries.erase(s_vfx.entries.begin() + static_cast<std::ptrdiff_t>(i));
                        break;
                    }
                }
            }
        };

        Fake fake;
        fake.settings["ServerCommands"] = 1;
        approve(fake, dir, "vfx_mod");
        approve(fake, dir, "vfx_ro");
        {
            Host host(fake.api, dir, reqs, configured_limits(fake.api));
            CHECK(host.start());
            bsx_world_ready_event wr{sizeof wr, 1, nullptr, 0, 1};
            fake.frame(1);
            fake.send(BSX_EVENT_WORLD_READY, &wr);
            fake.frame(2);
            CHECK(fake.logged("VFX_LIFECYCLE_OK"));
            CHECK(fake.logged("VFX_RO_OK"));
            CHECK(fake.logged("VFX_API6_OK"));
            CHECK(s_vfx.entries.size() == 1);
        }
        // Destroying host automatically cleans up remaining active VFX handles (h2).
        CHECK(s_vfx.stop_handles_calls >= 1);
        CHECK(s_vfx.stopped_on_cleanup == 1);
        CHECK(s_vfx.entries.empty());
    }

    // 23. F2 regression: "uses" bundle expands into needs_ids, while undeclared IDs refuse before CDAL.
    {
        const auto dir = root / "uses_allowlist";
        script(dir, "uses_mod", R"lua(
            local addr, awhy = cdal.address("pa::ClientInventoryActorComponent::vftable")
            assert(addr == 0x123456 and awhy == nil)
            assert(cdal.status("pa::ClientInventoryActorComponent::vftable") == "resolved")
            local uaddr, uwhy = cdal.address("Game::Update")
            assert(uaddr == nil and type(uwhy) == "string" and string.find(uwhy, "needs_ids", 1, true))
            local ust, uswhy = cdal.status("Game::Update")
            assert(ust == nil and type(uswhy) == "string" and string.find(uswhy, "needs_ids", 1, true))
            bsx.log("USES_ALLOWLIST_OK")
        )lua", R"({"name":"UsesAllow","version":"1","lua_api":4,"uses":["inventory"]})");
        Fake fake;
        Requirements reqs;
        reqs.require_ids = [](void*, const std::vector<std::string>&) -> std::string { return {}; };
        reqs.address = [](void*, std::string_view name) -> Address {
            if (name == "Game::Update") return {0x999999, "resolved"};
            return {0x123456, "resolved"};
        };
        reqs.value = [](void*, std::string_view) -> Value { return {true, 8, "resolved"}; };
        Host host(fake.api, dir, reqs);
        CHECK(host.start());
        fake.frame(1);
        CHECK(fake.logged("USES_ALLOWLIST_OK"));
    }

    m2_api6_gate(root);
    m2_vfx_runtime_native_unit();
    m2_vfx_v2(root);
    m2_raycast_3d(root);
    m2_weapon_draw(root);
}

void bus_service_tests(const fs::path& root) {
    // 1. BSX.Lua.Bus/1 bidirectional JSON bridge + Safe-tier camera pose observation.
    const auto dir = root / "bus_and_safe_camera";
    script(dir, "bus_mod", R"lua(
        local saw = { npc = false, null_ok = false, cam_ok = false }
        bsx.bus.on('parley.npc', function(p, topic)
            assert(topic == 'parley.npc')
            assert(type(p) == 'table' and p.id == 7 and p.text == 'hi' and p.ok == true)
            assert(p.tags[1] == 'a' and p.tags[2] == 'b')
            local cnt = assert(bsx.bus.emit('parley.reply.ok', { count = 2, echo = p.text, list = {10, 20} }))
            assert(cnt == 2) -- exact + prefix native subscribers
            saw.npc = true
        end)
        bsx.bus.on('parley.null', function(p, topic)
            assert(topic == 'parley.null' and p == nil)
            saw.null_ok = true
        end)
        bsx.bus.on('overflow.trigger', function(n)
            for i = 1, n do
                bsx.bus.emit('overflow.item', { seq = i })
            end
        end)
        bsx.on('world_ready', function()
            local pose = assert(game.camera.pose())
            assert(pose.valid and math.abs(pose.fov - 60.0) < 0.01)
            local scr = assert(game.camera.world_to_screen(0.0, 0.0, 5.0))
            assert(scr.on_screen)
            local bounds = assert(game.actors.screen_bounds(2002))
            assert(bounds.on_screen)
            saw.cam_ok = true
        end)
        bsx.on('frame', function()
            if saw.npc and saw.null_ok and saw.cam_ok then
                bsx.log('BUS_AND_SAFE_CAM_OK')
            end
        end)
    )lua", R"({"name":"BusMod","version":"1","lua_api":8})");

    Fake fake;
    fake.settings["HotReload"] = 0;
    fake.settings["ServerCommands"] = 0;
    fake.settings["SnapshotProvider"] = 1;
    Requirements req{};
    req.install_server_queue = nullptr; // Explicitly unavailable when ServerCommands=0
    req.install_snapshot = [](void*, std::string&) { return true; };
    req.snapshot_world = [](void*, uint32_t, WorldSnapshot& out, std::string&) {
        out.controlled = 0x100000ULL;
        out.controlled_key = 1001u;
        out.total_count = 2u;
        SnapshotActor p{};
        p.address = 0x100000ULL; p.key = 1001u; p.controlled = true; p.has_position = true;
        SnapshotActor n{};
        n.address = 0x200000ULL; n.key = 2002u; n.has_position = true;
        n.position[0] = 0.0; n.position[1] = 0.0; n.position[2] = 5.0;
        out.actors.push_back(p);
        out.actors.push_back(n);
        return true;
    };
    req.get_camera_pose = [](void*, CameraPoseSnapshot& out, std::string&) {
        out = CameraPoseSnapshot{};
        out.valid = true;
        out.fwd_z = 1.0f;
        out.right_x = 1.0f;
        out.up_y = 1.0f;
        out.fov = 60.0f;
        out.has_proj = true;
        out.proj_x = 1.0f;
        out.proj_y = 1.0f;
        return true;
    };

    Host host(fake.api, dir, req, configured_limits(fake.api));
    CHECK(host.start());
    auto* bus = host.bus_service();
    CHECK(bus && bus->struct_size == sizeof(*bus) && bus->api_version == BSX_LUA_BUS_V1_VERSION);

    uint64_t bad_id = 0;
    CHECK(bus->emit_json(bus->context, "bad topic", "1", 1) == BSX_LUA_BUS_INVALID);
    CHECK(bus->emit_json(bus->context, "parley.npc", "", 0) == BSX_LUA_BUS_INVALID);
    CHECK(bus->emit_json(bus->context, "parley.npc", nullptr, 5) == BSX_LUA_BUS_INVALID);
    CHECK(bus->emit_json(bus->context, "parley.npc", "{bad", 4) == BSX_LUA_BUS_INVALID);
    CHECK(bus->subscribe(bus->context, "*", &bad_id) == BSX_LUA_BUS_INVALID);
    CHECK(bus->subscribe(bus->context, "bad .*", &bad_id) == BSX_LUA_BUS_INVALID);
    CHECK(bus->unsubscribe(bus->context, 999999u) == BSX_LUA_BUS_NOT_FOUND);

    uint64_t sub_exact = 0, sub_prefix = 0, sub_overflow = 0;
    CHECK(bus->subscribe(bus->context, "parley.reply.ok", &sub_exact) == BSX_LUA_BUS_OK && sub_exact != 0);
    CHECK(bus->subscribe(bus->context, "parley.reply.*", &sub_prefix) == BSX_LUA_BUS_OK && sub_prefix != 0);
    CHECK(bus->subscribe(bus->context, "overflow.item", &sub_overflow) == BSX_LUA_BUS_OK && sub_overflow != 0);

    char topic[BSX_LUA_BUS_MAX_TOPIC + 1]{};
    char json_buf[4096]{};
    size_t json_bytes = 0;
    uint64_t dropped = 0;
    CHECK(bus->poll(bus->context, sub_exact, topic, sizeof topic, json_buf, sizeof json_buf, &json_bytes, &dropped) == BSX_LUA_BUS_EMPTY);

    fake.frame(1);
    bsx_world_ready_event wr{sizeof wr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
    fake.send(BSX_EVENT_WORLD_READY, &wr);

    std::thread sender([&] {
        const std::string payload = R"({"id":7,"text":"hi","tags":["a","b"],"ok":true})";
        CHECK(bus->emit_json(bus->context, "parley.npc", payload.data(), payload.size()) == BSX_LUA_BUS_OK);
        CHECK(bus->emit_json(bus->context, "parley.null", nullptr, 0) == BSX_LUA_BUS_OK);
        CHECK(bus->emit_json(bus->context, "overflow.trigger", "70", 2) == BSX_LUA_BUS_OK);
    });
    sender.join();

    fake.frame(2); // Delivers inbound to Lua (Lua calls bsx.bus.emit)
    fake.frame(3); // Fans outbound from Lua to native subs
    fake.frame(4); // Re-confirms frame state
    CHECK(fake.logged("BUS_AND_SAFE_CAM_OK"));

    char tiny[4]{};
    CHECK(bus->poll(bus->context, sub_exact, topic, sizeof topic, tiny, sizeof tiny, &json_bytes, &dropped) == BSX_LUA_BUS_TOO_SMALL);
    CHECK(json_bytes > sizeof tiny);
    CHECK(bus->poll(bus->context, sub_exact, topic, sizeof topic, json_buf, sizeof json_buf, &json_bytes, &dropped) == BSX_LUA_BUS_OK);
    CHECK(std::string_view(topic) == "parley.reply.ok");
    const std::string reply_json(json_buf);
    CHECK(reply_json.find("\"count\":2") != std::string::npos);
    CHECK(reply_json.find("\"echo\":\"hi\"") != std::string::npos);
    CHECK(reply_json.find("\"list\":[10,20]") != std::string::npos);
    CHECK(bus->poll(bus->context, sub_exact, topic, sizeof topic, json_buf, sizeof json_buf, &json_bytes, &dropped) == BSX_LUA_BUS_EMPTY);

    CHECK(bus->poll(bus->context, sub_prefix, topic, sizeof topic, json_buf, sizeof json_buf, &json_bytes, &dropped) == BSX_LUA_BUS_OK);
    CHECK(std::string_view(topic) == "parley.reply.ok");
    CHECK(bus->unsubscribe(bus->context, sub_prefix) == BSX_LUA_BUS_OK);
    CHECK(bus->poll(bus->context, sub_prefix, topic, sizeof topic, json_buf, sizeof json_buf, &json_bytes, &dropped) == BSX_LUA_BUS_NOT_FOUND);

    // Overflow sub received 70 messages with cap BSX_LUA_BUS_MAX_PENDING_PER_SUB (64) -> 6 dropped, oldest retained starts at 7.
    CHECK(bus->poll(bus->context, sub_overflow, topic, sizeof topic, json_buf, sizeof json_buf, &json_bytes, &dropped) == BSX_LUA_BUS_OK);
    CHECK(dropped == 6);
    CHECK(std::string_view(json_buf).find("\"seq\":7") != std::string::npos);
}
