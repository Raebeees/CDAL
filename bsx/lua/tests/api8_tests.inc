void api8_tests(const fs::path& root) {
    // 1. lua_api: 7 rejects API-8 tables/helpers and API-8 events (and lacks game.ui.state).
    const auto v7_dir = root / "v7";
    script(v7_dir, "v7_gate", R"lua(
        assert(game.combat == nil)
        assert(game.audio == nil)
        assert(game.render == nil)
        assert(game.ui.state == nil)
        assert(game.stats.find_by_name == nil)
        for _, ev in ipairs({'attack_hit', 'kill', 'just_action', 'groggy_changed', 'buff_applied', 'buff_removed', 'interaction_request', 'interaction_received', 'interaction_result'}) do
            local ok, err = pcall(bsx.on, ev, function() end)
            assert(not ok and tostring(err):find('Lua API 8'), ev)
        end
        bsx.log("v7_ok")
    )lua", R"({"name":"V7Gate","version":"1.0.0","lua_api":7})");
    {
        Fake fake;
        fake.settings["HotReload"] = 0;
        Requirements req{};
        req.exact_build = [](void*) -> uint32_t { return 3840u; };
        Host host(fake.api, v7_dir, req, configured_limits(fake.api));
        CHECK(host.start());
        fake.send(BSX_EVENT_PLUGINS_LOADED);
        fake.frame(1);
        on(host, 1);
        CHECK(fake.logged("v7_ok"));
    }

    // 2. lua_api: 8 full surface, MockWorld callbacks, tweaks v5, close_panel(), and events.
    const auto v8_dir = root / "v8";
    script(v8_dir, "v8_full", R"lua(
        local saw = {}
        local function mark(k, ok) saw[k] = ok end

        bsx.on('attack_hit', function(e)
            assert(e.amount == 320 and e.raw_delta == '-320000')
            assert(e.target_key == 2002 and e.attacker_key == 1001)
            assert(e.is_player_attacker and not e.is_player_target and e.realm == 'server')
            saw.attack_hit = true
        end)
        bsx.on('kill', function(e)
            assert(e.target_key == 2002 and e.killer_key == 1001 and e.overkill == '4500')
            assert(e.is_player_killer and e.realm == 'server')
            saw.kill = true
        end)
        bsx.on('just_action', function(e)
            assert(e.is_guard == true and e.kind == 'guard' and e.is_late == false and math.abs(e.radius - 1.25) < 0.01)
            saw.just_action = true
        end)
        bsx.on('groggy_changed', function(e)
            assert(e.actor_key == 2002 and e.groggy == true and e.added == true and e.amount == 150 and e.stack_count == 3)
            saw.groggy_changed = true
        end)
        bsx.on('buff_applied', function(e)
            assert(e.actor_key == 1001 and e.buff_key == 55 and e.uid == 777 and e.is_player == true)
            saw.buff_applied = true
        end)
        bsx.on('buff_removed', function(e)
            assert(e.actor_key == 1001 and e.buff_key == 55 and e.uid == 777)
            saw.buff_removed = true
        end)
        bsx.on('interaction_request', function(e)
            assert(e.actor_key == 1001 and e.target_key == 2002 and e.interaction_key == 42 and e.route == 1 and e.tick_ms == 5000)
            saw.interaction_request = true
        end)
        bsx.on('interaction_received', function(e)
            assert(e.actor_key == 1001 and e.target_key == 2002 and e.interaction_key == 42 and e.route == 1 and e.status == 0 and e.tick_ms == 5002)
            saw.interaction_received = true
        end)
        bsx.on('interaction_result', function(e)
            if e.accepted then
                assert(e.stage == 'preemption' and e.actor_key == 1001 and e.target_key == 2002 and e.interaction_key == 42 and e.reason == 0 and e.status == 0 and e.tick_ms == 5005)
                saw.interaction_result_ok = true
            else
                assert(e.stage == 'preemption' and e.actor_key == 1001 and e.target_key == 2002 and e.interaction_key == 42 and e.reason == 1234 and e.status == 0 and e.tick_ms == 5009)
                saw.interaction_result_fail = true
            end
        end)

        bsx.on('world_ready', function()
            -- Stat lookup and actor stat
            local sid, sname = game.stats.find_by_name('AttackSpeedRate')
            assert(sid == 120 and sname == 'AttackSpeedRate')
            local st = game.actors.stat('AttackSpeedRate')
            assert(st and st.stat_id == 120 and st.current == 1000000000 and st.name == 'AttackSpeedRate')

            -- Tweaks v5 loaded initial scales
            assert(math.abs(game.combat.attack_speed_scale() - 1.25) < 0.01)
            assert(math.abs(game.gameplay.hp_regen_scale() - 1.5) < 0.01)
            assert(game.gameplay.no_fall_damage() == true)
            assert(math.abs(game.world.day_speed() - 2.0) < 0.01)
            assert(game.world.fast_travel_anywhere() == true)
            assert(math.abs(game.render.resolution_scale() - 0.85) < 0.01)

            -- Combat mutators & stat bonus tracking
            assert(game.combat.set_damage_dealt_scale(1.4))
            assert(math.abs(game.combat.damage_dealt_scale() - 1.4) < 0.01)
            assert(game.combat.set_damage_taken_scale(0.6))
            assert(math.abs(game.combat.damage_taken_scale() - 0.6) < 0.01)
            assert(game.combat.set_move_speed_scale(1.15))
            assert(math.abs(game.combat.move_speed_scale() - 1.15) < 0.01)
            assert(game.combat.set_action_speed_scale(1.2))
            assert(math.abs(game.combat.action_speed_scale() - 1.2) < 0.01)
            assert(game.combat.hitstop(60, 0.08))
            assert(game.combat.set_knockback_scale(1.8))
            assert(math.abs(game.combat.knockback_scale() - 1.8) < 0.01)
            assert(game.combat.set_life_steal(0.15))
            assert(math.abs(game.combat.life_steal() - 0.15) < 0.01)
            assert(game.combat.set_groggy_scale(2.5))
            assert(math.abs(game.combat.groggy_scale() - 2.5) < 0.01)
            assert(game.combat.set_stat_bonus('AttackSpeedRate', 250000000))
            local bns = game.combat.stat_bonuses()
            assert(#bns == 1 and bns[1].stat_id == 120 and bns[1].delta == 250000000)
            assert(game.combat.clear_stat_bonuses())
            assert(#game.combat.stat_bonuses() == 0)

            -- Buffs uid, has, apply, remove, clear
            local ab = game.buffs.active()
            assert(#ab >= 1 and ab[1].uid == 1001)
            local has_b, entry = game.buffs.has('Buff_Test')
            assert(has_b and entry.uid == 1001)
            assert(game.buffs.apply(2, 5000))
            assert(#game.buffs.active() == 2)
            assert(game.buffs.remove(1001))
            assert(#game.buffs.active() == 1)
            assert(game.buffs.clear())
            assert(#game.buffs.active() == 0)

            -- Groggy, impulse, UI close active panel
            assert(game.actors.is_groggy() == false)
            assert(game.actors.add_groggy(50))
            assert(game.actors.is_groggy() == true)
            assert(game.actors.apply_impulse(0.0, 1.0, 2.0, 3.5))
            assert(game.ui.close_panel())
            assert(game.render.set_resolution_scale(nil))
            assert(math.abs(game.render.resolution_scale() - 1.0) < 0.01)

            -- Regen & world mutators
            assert(game.gameplay.set_stamina_regen_scale(2.0))
            assert(math.abs(game.gameplay.stamina_regen_scale() - 2.0) < 0.01)
            assert(game.gameplay.set_mp_regen_scale(1.75))
            assert(math.abs(game.gameplay.mp_regen_scale() - 1.75) < 0.01)

            -- UI State & Audio Catalog / Observed Events
            local ust = game.ui.state()
            assert(ust and ust.available and not ust.world_map_open and not ust.menu_open)
            local ps = game.player_state()
            assert(ps and ps.world_map_open == false and ps.menu_open == false)
            local av = game.audio.available()
            assert(av.available and av.initialized and av.has_post and av.observed_count == 1)
            assert(av.has_catalog and av.catalog_count >= 2 and av.observed_event_count >= 1)
            local acat, atot = game.audio.catalog('Fire', 50)
            assert(acat and atot >= 1 and acat[1].name:find('Fire'))
            local aobs = game.audio.observed_events()
            assert(aobs and #aobs >= 1 and aobs[1].name == 'Play_Magic_Fire_Cast' and aobs[1].count >= 1)
            assert(game.audio.event_id('Play_Test') == 12345)
            local objs = game.audio.observed_objects()
            assert(#objs == 1 and objs[1] == 100)
            local pid = game.audio.post('Play_Test')
            assert(pid == 99)
            assert(game.audio.set_rtpc('RTPC_Vol', 0.5))
            assert(game.audio.set_state('Music', 'Combat'))
            assert(game.audio.set_switch('Weapon', 'Sword'))
            assert(game.audio.stop(pid))

            mark('world_ok', true)
        end)

        bsx.on('frame', function()
            if saw.world_ok and saw.attack_hit and saw.kill and saw.just_action and
               saw.groggy_changed and saw.buff_applied and saw.buff_removed and
               saw.interaction_request and saw.interaction_received and
               saw.interaction_result_ok and saw.interaction_result_fail then
                bsx.log('api8_all_verified')
            end
        end)
    )lua", R"({"name":"Api8Full","version":"1.0.0","lua_api":8,"changes":true,"uses":["combat","player","snapshots","server_commands","world","definitions"]})");
    put(v8_dir / "v8_full" / "tweaks.json", R"json({
        "schema_version": 5,
        "gameplay": {
            "attack_speed_scale": 1.25,
            "hp_regen_scale": 1.5,
            "no_fall_damage": true,
            "day_speed": 2.0,
            "fast_travel_anywhere": true,
            "resolution_scale": 0.85
        }
    })json");

    struct Api8State {
        std::vector<ActiveBuffEntry> buffs{{2u, 0xFFFFu, 0u, 1, false, "Buff_Test", 1001u}};
        std::map<uint32_t, int64_t> bonuses;
        float dmg_dealt = 1.0f, dmg_taken = 1.0f, atk_spd = 1.0f, mov_spd = 1.0f, act_spd = 1.0f;
        float kb = 1.0f, ls = 0.0f, grog = 1.0f, hpr = 1.0f, str = 1.0f, mpr = 1.0f, day_spd = 1.0f;
        bool no_fall = false, ft = false, res_active = false;
        float res = 1.0f;
        int32_t groggy_stacks = 0;
        bool closed_empty_panel = false;
        std::vector<Wave21EventRecord> evs;
    } st;

    Fake fake;
    fake.settings["HotReload"] = 0;
    const auto snap = Directory(v8_dir / "v8_full").changes_snapshot();
    fake.settings["Changes/v8_full"] = 1;
    fake.strings["Changes.SHA256/v8_full"] = changes_fingerprint(snap);
    fake.settings["ServerCommands"] = 1;
    fake.settings["SnapshotProvider"] = 1;

    Requirements req{};
    req.user = &st;
    req.require_ids = [](void*, const std::vector<std::string>&) { return std::string{}; };
    req.address = [](void*, std::string_view) { return Address{0x1000u, "resolved"}; };
    req.value = [](void*, std::string_view) { return Value{true, 0u, "resolved"}; };
    req.exact_build = [](void*) -> uint32_t { return 3840u; };
    req.install_server_queue = [](void*, std::string&) -> bool { return true; };
    req.install_snapshot = [](void*, std::string&) -> bool { return true; };
    req.snapshot_world = [](void*, uint32_t, WorldSnapshot& out, std::string&) -> bool {
        out.controlled = 0x100000ULL;
        out.controlled_key = 1001u;
        out.total_count = 1u;
        SnapshotActor a{};
        a.address = 0x100000ULL;
        a.key = 1001u;
        a.controlled = true;
        out.actors.push_back(a);
        return true;
    };
    req.snapshot_stat = [](void*, std::uintptr_t, uint32_t id, StatSnapshot& out, std::string&) -> bool {
        out.stat_id = id;
        out.current = 1000000000LL;
        out.stored = 1000000000LL;
        out.max = 1000000000LL;
        return true;
    };
    req.find_stat_by_name = [](void*, std::string_view q, uint32_t& id, std::string& name, std::string&) -> bool {
        if (q == "AttackSpeedRate") { id = 120u; name = "AttackSpeedRate"; return true; }
        if (q == "MoveSpeedRate") { id = 121u; name = "MoveSpeedRate"; return true; }
        return false;
    };
    req.set_damage_dealt = [](void* p, float v, std::string&) { static_cast<Api8State*>(p)->dmg_dealt = v; return true; };
    req.get_damage_dealt = [](void* p) { return static_cast<Api8State*>(p)->dmg_dealt; };
    req.set_damage_taken = [](void* p, float v, std::string&) { static_cast<Api8State*>(p)->dmg_taken = v; return true; };
    req.get_damage_taken = [](void* p) { return static_cast<Api8State*>(p)->dmg_taken; };
    req.set_attack_speed_scale = [](void* p, float v, std::string&) { static_cast<Api8State*>(p)->atk_spd = v; return true; };
    req.get_attack_speed_scale = [](void* p) { return static_cast<Api8State*>(p)->atk_spd; };
    req.set_move_speed_stat_scale = [](void* p, float v, std::string&) { static_cast<Api8State*>(p)->mov_spd = v; return true; };
    req.get_move_speed_stat_scale = [](void* p) { return static_cast<Api8State*>(p)->mov_spd; };
    req.set_action_speed_scale = [](void* p, float v, std::string&) { static_cast<Api8State*>(p)->act_spd = v; return true; };
    req.get_action_speed_scale = [](void* p) { return static_cast<Api8State*>(p)->act_spd; };
    req.trigger_hitstop = [](void*, uint32_t, float, std::string&) { return true; };
    req.set_knockback_scale = [](void* p, float v, std::string&) { static_cast<Api8State*>(p)->kb = v; return true; };
    req.get_knockback_scale = [](void* p) { return static_cast<Api8State*>(p)->kb; };
    req.set_life_steal = [](void* p, float v, std::string&) { static_cast<Api8State*>(p)->ls = v; return true; };
    req.get_life_steal = [](void* p) { return static_cast<Api8State*>(p)->ls; };
    req.set_groggy_scale = [](void* p, float v, std::string&) { static_cast<Api8State*>(p)->grog = v; return true; };
    req.get_groggy_scale = [](void* p) { return static_cast<Api8State*>(p)->grog; };
    req.set_stat_bonus = [](void* p, uint32_t id, int64_t d, std::string&) {
        auto& s = *static_cast<Api8State*>(p);
        if (d == 0) s.bonuses.erase(id); else s.bonuses[id] = d;
        return true;
    };
    req.clear_stat_bonuses = [](void* p, std::string&) { static_cast<Api8State*>(p)->bonuses.clear(); return true; };
    req.get_stat_bonuses = [](void* p, std::vector<StatBonusEntry>& out) {
        out.clear();
        for (const auto& [id, d] : static_cast<Api8State*>(p)->bonuses) out.push_back({id, d, "AttackSpeedRate"});
        return true;
    };
    req.read_active_buffs = [](void* p, uint32_t, std::vector<ActiveBuffEntry>& out, std::string&) {
        out = static_cast<Api8State*>(p)->buffs; return true;
    };
    req.queue_apply_buff = [](void* p, uint32_t, uint16_t br, uint32_t, uint16_t sr, uint32_t sl, uint32_t bi, std::string&) {
        static_cast<Api8State*>(p)->buffs.push_back({br, sr, bi, static_cast<int32_t>(sl), false, "Buff_Test", 1002u});
        return true;
    };
    req.queue_remove_buff = [](void* p, uint32_t, uint32_t uid, std::string&) {
        auto& bs = static_cast<Api8State*>(p)->buffs;
        bs.erase(std::remove_if(bs.begin(), bs.end(), [&](const auto& e) { return e.uid == uid; }), bs.end());
        return true;
    };
    req.queue_clear_buffs = [](void* p, uint32_t, uint32_t& cnt, std::string&) {
        auto& bs = static_cast<Api8State*>(p)->buffs;
        cnt = static_cast<uint32_t>(bs.size());
        bs.clear();
        return true;
    };
    req.actor_is_groggy = [](void* p, uint32_t, bool& g, std::string&) {
        g = static_cast<Api8State*>(p)->groggy_stacks > 0; return true;
    };
    req.queue_add_groggy = [](void* p, uint32_t, int32_t a, uint16_t, std::string&) {
        static_cast<Api8State*>(p)->groggy_stacks += a; return true;
    };
    req.queue_apply_impulse = [](void*, uint32_t, float, float, float, float, uint32_t, std::string&) { return true; };
    req.queue_close_ui_panel = [](void* p, std::string_view name, std::string&) {
        static_cast<Api8State*>(p)->closed_empty_panel = name.empty();
        return true;
    };
    req.set_hp_regen_scale = [](void* p, float v, std::string&) { static_cast<Api8State*>(p)->hpr = v; return true; };
    req.get_hp_regen_scale = [](void* p) { return static_cast<Api8State*>(p)->hpr; };
    req.set_stamina_regen_scale = [](void* p, float v, std::string&) { static_cast<Api8State*>(p)->str = v; return true; };
    req.get_stamina_regen_scale = [](void* p) { return static_cast<Api8State*>(p)->str; };
    req.set_mp_regen_scale = [](void* p, float v, std::string&) { static_cast<Api8State*>(p)->mpr = v; return true; };
    req.get_mp_regen_scale = [](void* p) { return static_cast<Api8State*>(p)->mpr; };
    req.set_no_fall_damage = [](void* p, bool en, std::string&) { static_cast<Api8State*>(p)->no_fall = en; return true; };
    req.get_no_fall_damage = [](void* p) { return static_cast<Api8State*>(p)->no_fall; };
    req.set_day_speed = [](void* p, float v, std::string&) { static_cast<Api8State*>(p)->day_spd = v; return true; };
    req.get_day_speed = [](void* p) { return static_cast<Api8State*>(p)->day_spd; };
    req.set_fast_travel_anywhere = [](void* p, bool en, std::string&) { static_cast<Api8State*>(p)->ft = en; return true; };
    req.get_fast_travel_anywhere = [](void* p) { return static_cast<Api8State*>(p)->ft; };
    req.set_resolution_scale = [](void* p, bool act, float sc, std::string&) {
        auto& s = *static_cast<Api8State*>(p);
        s.res_active = act; s.res = act ? sc : 1.0f;
        return true;
    };
    req.get_resolution_scale = [](void* p, float& sc) {
        auto& s = *static_cast<Api8State*>(p);
        sc = s.res; return s.res_active;
    };
    req.audio_availability = [](void*, AudioAvailability& out) {
        out = {true, true, true, true, true, true, true, 1u, true, 2u, 1u}; return true;
    };
    req.audio_event_id = [](void*, std::string_view, uint32_t& id, std::string&) { id = 12345u; return true; };
    req.audio_observed_objects = [](void*, std::vector<uint64_t>& out) { out = {100ULL}; return true; };
    req.audio_catalog = [](void*, std::string_view filter, uint32_t, std::vector<AudioCatalogEntry>& out, uint32_t& total, std::string&) {
        std::vector<AudioCatalogEntry> all{{1001u, "Play_Magic_Fire_Cast"}, {1002u, "Play_Magic_Frost_Impact"}};
        out.clear(); total = 0;
        for (const auto& e : all) {
            if (filter.empty() || e.name.find(std::string(filter)) != std::string::npos) {
                ++total; out.push_back(e);
            }
        }
        return true;
    };
    req.audio_observed_events = [](void*, std::vector<AudioObservedEvent>& out) {
        out = {{1001u, "Play_Magic_Fire_Cast", 100ULL, 2u}}; return true;
    };
    req.read_ui_state = [](void*, UiStateSnapshot& out, std::string&) {
        out = {true, false, false, false, 1.0f, 1u}; return true;
    };
    req.audio_post = [](void*, std::string_view, uint32_t, bool, uint64_t, uint32_t& pid, std::string&) { pid = 99u; return true; };
    req.audio_stop = [](void*, bool, uint32_t, std::string&) { return true; };
    req.audio_set_rtpc = [](void*, std::string_view, uint32_t, bool, float, uint64_t, std::string&) { return true; };
    req.audio_set_state = [](void*, std::string_view, std::string_view, std::string&) { return true; };
    req.audio_set_switch = [](void*, std::string_view, std::string_view, uint64_t, std::string&) { return true; };
    req.enable_wave21_event = [](void* p, Wave21EventKind kind, std::string&) -> bool {
        auto& s = *static_cast<Api8State*>(p);
        Wave21EventRecord r{};
        r.kind = kind;
        if (kind == Wave21EventKind::AttackHit) {
            r.u32_a = 2002u; r.u32_b = 1001u; r.u32_c = 10u; r.i32_a = 320; r.u64_a = static_cast<uint64_t>(-320000LL);
        } else if (kind == Wave21EventKind::Kill) {
            r.u32_a = 2002u; r.u32_b = 1001u; r.u32_c = 10u; r.u64_a = 4500ULL;
        } else if (kind == Wave21EventKind::JustAction) {
            r.b0 = 1; r.b1 = 0; r.f32_a = 1.25f;
        } else if (kind == Wave21EventKind::GroggyChanged) {
            r.u32_a = 2002u; r.u32_b = 0xFFFFu; r.i32_a = 150; r.i32_b = 3; r.b0 = 1; r.b1 = 1;
        } else if (kind == Wave21EventKind::BuffApplied || kind == Wave21EventKind::BuffRemoved) {
            r.u32_a = 1001u; r.u32_b = 55u; r.u32_c = 0u; r.i32_a = 1; r.i32_b = 0;
            r.u64_a = (777ULL << 32) | 1001ULL; r.b0 = 1;
        } else if (kind == Wave21EventKind::InteractionRequest) {
            r.u32_a = 1001u; r.u32_b = 2002u; r.u32_c = 42u; r.b0 = 1u; r.u64_a = 5000ULL;
        } else if (kind == Wave21EventKind::InteractionReceived) {
            r.u32_a = 1001u; r.u32_b = 2002u; r.u32_c = 42u; r.b0 = 1u; r.i32_a = 0; r.u64_a = 5002ULL;
        } else if (kind == Wave21EventKind::InteractionResult) {
            std::snprintf(r.text0, sizeof r.text0, "preemption");
            r.u32_a = 1001u; r.u32_b = 2002u; r.u32_c = 42u; r.b0 = 1u; r.i32_a = 0; r.i32_b = 0; r.u64_a = 5005ULL;
            s.evs.push_back(r);
            Wave21EventRecord rf = r;
            rf.b0 = 0u; rf.i32_b = 1234; rf.u64_a = 5009ULL;
            s.evs.push_back(rf);
            return true;
        }
        s.evs.push_back(r);
        return true;
    };
    req.drain_wave21_events = [](void* p, Wave21EventRecord* out, std::size_t cap, std::size_t& cnt) {
        auto& evs = static_cast<Api8State*>(p)->evs;
        cnt = (std::min)(cap, evs.size());
        for (std::size_t i = 0; i < cnt; ++i) out[i] = evs[i];
        evs.erase(evs.begin(), evs.begin() + static_cast<std::ptrdiff_t>(cnt));
    };

    Host host(fake.api, v8_dir, req, configured_limits(fake.api));
    CHECK(host.start());
    fake.send(BSX_EVENT_PLUGINS_LOADED);
    fake.frame(1);
    bsx_world_ready_event wr{sizeof wr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
    fake.send(BSX_EVENT_WORLD_READY, &wr);
    fake.frame(2);
    fake.frame(3);
    on(host, 1);
    CHECK(st.closed_empty_panel);
    CHECK(fake.logged("api8_all_verified"));

    // 2b. Interaction request/Ack packet framing and payload decoders (IDs 662, 6585-6588).
    {
        auto write_u16 = [](std::uint8_t* dst, std::uint16_t v) { std::memcpy(dst, &v, 2); };
        auto write_u32 = [](std::uint8_t* dst, std::uint32_t v) { std::memcpy(dst, &v, 4); };
        InteractionPacketFields fields{};

        // PreemptionStepReq (662): 5-byte header + 25-byte payload = 30 bytes.
        std::uint8_t req_pkt[30]{};
        write_u16(req_pkt + 0, 0x0BC0u);
        req_pkt[2] = 1u;
        write_u16(req_pkt + 3, 25u);
        write_u32(req_pkt + 5, 0x10000001u);
        write_u32(req_pkt + 9, 0x20000002u);
        write_u32(req_pkt + 13, 0x0000002Au);
        CHECK(decode_interaction_preemption_req_packet(req_pkt, sizeof req_pkt, fields));
        CHECK(fields.route == 1u && fields.actor_key == 0x10000001u &&
              fields.target_key == 0x20000002u && fields.interaction_key == 42u);
        CHECK(!decode_interaction_preemption_req_packet(req_pkt, 29u, fields));
        CHECK(!decode_interaction_preemption_req_packet(req_pkt, 16u, fields));

        // PreemptionStepSuccessAck (6585): 5-byte header + 29-byte payload = 34 bytes.
        std::uint8_t ok_pkt[34]{};
        write_u16(ok_pkt + 0, 0x0C60u);
        ok_pkt[2] = 0u;
        write_u16(ok_pkt + 3, 29u);
        write_u32(ok_pkt + 5, 0x10000099u);
        write_u32(ok_pkt + 9, 0x10000001u);
        write_u32(ok_pkt + 13, 0x20000002u);
        write_u32(ok_pkt + 17, 0x0000002Au);
        CHECK(decode_interaction_ack_success_packet(ok_pkt, sizeof ok_pkt, fields));
        CHECK(fields.actor_key == 0x10000001u && fields.target_key == 0x20000002u &&
              fields.interaction_key == 42u && fields.reason == 0u);
        CHECK(!decode_interaction_ack_success_packet(ok_pkt, 33u, fields));
        CHECK(!decode_interaction_ack_success_packet(ok_pkt, 20u, fields));

        // PreemptionStepFailAck (6586): 5-byte header + 23-byte payload = 28 bytes.
        std::uint8_t fail_pkt[28]{};
        write_u16(fail_pkt + 0, 0x0B71u);
        fail_pkt[2] = 0u;
        write_u16(fail_pkt + 3, 23u);
        write_u32(fail_pkt + 5, 0x10000001u);
        write_u32(fail_pkt + 9, 0x20000002u);
        write_u32(fail_pkt + 13, 0x0000002Au);
        write_u32(fail_pkt + 17, 0x00001388u);
        CHECK(decode_interaction_ack_fail_packet(fail_pkt, sizeof fail_pkt, fields));
        CHECK(fields.actor_key == 0x10000001u && fields.target_key == 0x20000002u &&
              fields.interaction_key == 42u && fields.reason == 0x1388u);
        CHECK(!decode_interaction_ack_fail_packet(fail_pkt, 27u, fields));
        CHECK(!decode_interaction_ack_fail_packet(nullptr, 28u, fields));
    }

    // 3. Offline cookbook integration checks: dps_meter (map-open suppression + widget budget)
    //    and spellcraft_enchants (no synth WAVs, real Wwise audio + weapon VFX + spell cast).
    const fs::path cookbook_root = fs::path(__FILE__).parent_path().parent_path() / "cookbook";
    {
        const auto d_root = root / "cb_dps";
        fs::create_directories(d_root / "dps_meter");
        fs::copy(cookbook_root / "dps_meter", d_root / "dps_meter",
                 fs::copy_options::recursive | fs::copy_options::overwrite_existing);
        struct DpsMock {
            bool map_open = false;
            bool menu_open = false;
            std::vector<Wave21EventRecord> w21_q;
        } dm;
        Fake dfake;
        dfake.settings["HotReload"] = 0;
        dfake.settings["SnapshotProvider"] = 1;
        Requirements dreq{};
        dreq.user = &dm;
        dreq.require_ids = [](void*, const std::vector<std::string>&) { return std::string{}; };
        dreq.address = [](void*, std::string_view) { return Address{0x1000u, "resolved"}; };
        dreq.value = [](void*, std::string_view) { return Value{true, 0u, "resolved"}; };
        dreq.exact_build = [](void*) -> uint32_t { return 3840u; };
        dreq.install_snapshot = [](void*, std::string&) -> bool { return true; };
        dreq.enable_wave21_event = [](void*, Wave21EventKind, std::string&) -> bool { return true; };
        dreq.drain_wave21_events = [](void* p, Wave21EventRecord* out, std::size_t cap, std::size_t& cnt) {
            auto& q = static_cast<DpsMock*>(p)->w21_q;
            cnt = (std::min)(cap, q.size());
            for (std::size_t i = 0; i < cnt; ++i) out[i] = q[i];
            q.erase(q.begin(), q.begin() + static_cast<std::ptrdiff_t>(cnt));
        };
        dreq.snapshot_world = [](void*, uint32_t, WorldSnapshot& out, std::string&) -> bool {
            out.controlled = 0x100000ULL; out.controlled_key = 1001u; out.total_count = 5u;
            out.has_controlled_faction = true; out.controlled_faction = 1u;
            SnapshotActor p{}; p.address = 0x100000ULL; p.key = 1001u; p.controlled = true; p.has_position = true; p.has_faction = true; p.faction = 1u;
            SnapshotActor e{}; e.address = 0x200000ULL; e.key = 2002u; e.has_position = true; e.position[2] = 6.0; e.has_faction = true; e.faction = 2u;
            e.has_character_name = true; e.character_name = "Righteous Inquisitor";
            e.has_display_name = true; e.display_name = "Righteous Inquisitor";
            SnapshotActor h{}; h.address = 0x300000ULL; h.key = 2003u; h.has_position = true; h.position[2] = 6.0; h.has_faction = true; h.faction = 2u;
            h.has_character_name = true; h.character_name = "Shadow Harpy";
            h.has_display_name = true; h.display_name = "Shadow Harpy";
            SnapshotActor f{}; f.address = 0x400000ULL; f.key = 2004u; f.has_position = true; f.position[2] = 6.0; f.has_faction = true; f.faction = 2u;
            f.has_character_name = true; f.character_name = "Idle Sentinel";
            f.has_display_name = true; f.display_name = "Idle Sentinel";
            SnapshotActor g{}; g.address = 0x500000ULL; g.key = 2005u; g.has_position = true; g.position[2] = 6.0; g.has_faction = true; g.faction = 2u;
            g.has_character_name = true; g.character_name = "WarpPortal";
            g.has_display_name = true; g.display_name = "AbyssNexus";
            out.actors = {p, e, h, f, g};
            return true;
        };
        dreq.snapshot_stat = [](void*, std::uintptr_t actor, uint32_t id, StatSnapshot& out, std::string&) -> bool {
            out.stat_id = id;
            out.max = 1000000LL;
            out.current = (actor == 0x400000ULL) ? 1000000LL : 650000LL;
            return true;
        };
        dreq.get_camera_pose = [](void*, CameraPoseSnapshot& out, std::string&) -> bool {
            out.valid = true; out.z = -5.0f; out.fwd_z = 1.0f; out.up_y = 1.0f; out.right_x = 1.0f;
            out.fov = 70.0f; out.has_proj = true; out.proj_x = 1.5f; out.proj_y = 2.0f;
            return true;
        };
        dreq.read_player_state = [](void*, PlayerStateSnapshot& out, std::string&) -> bool {
            out.has_in_battle = true; out.in_battle = true; return true;
        };
        dreq.read_ui_state = [](void* p, UiStateSnapshot& out, std::string&) -> bool {
            const auto& m = *static_cast<DpsMock*>(p);
            out = {true, m.map_open, false, m.menu_open, m.menu_open ? 0.0f : 1.0f, 1u};
            return true;
        };
        Host dhost(dfake.api, d_root, dreq, configured_limits(dfake.api));
        CHECK(dhost.start());
        dfake.send(BSX_EVENT_PLUGINS_LOADED);
        dfake.frame(1);
        bsx_world_ready_event wr{sizeof wr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        dfake.send(BSX_EVENT_WORLD_READY, &wr);
        dfake.frame(2);
        dfake.frame(3);
        on(dhost, 1);
        auto* u5 = dhost.ui_v5_service();
        std::vector<bsx_lua_ui_panel_v5> panels(BSX_LUA_UI_V5_MAX_PANELS);
        const auto pcnt = u5->snapshot(u5->context, panels.data(), panels.size());
        CHECK(pcnt >= 2 && pcnt <= 4);
        for (std::size_t i = 0; i < pcnt; ++i) CHECK(panels[i].widget_count <= BSX_LUA_UI_V5_MAX_WIDGETS);

        // Passive heal ticks (e.g. regen +3) and non-player ambient damage must not poison
        // recent_hits, and CamelCase teleport/prop names must stay filtered even when damaged.
        auto make_dmg = [](uint32_t target, uint32_t source, uint32_t flags, int32_t amt, int64_t raw) {
            Wave21EventRecord r{};
            r.kind = Wave21EventKind::CombatDamage;
            r.u32_a = target;
            r.u32_b = source;
            r.u32_c = flags;
            r.i32_a = amt;
            r.u64_a = static_cast<uint64_t>(raw);
            return r;
        };
        dm.w21_q.push_back(make_dmg(2004u, 0u, 4u | 8u, 3, 3000LL));
        dm.w21_q.push_back(make_dmg(2005u, 0u, 4u | 8u, 3, 3000LL));
        dm.w21_q.push_back(make_dmg(2004u, 9999u, 8u, 10, -10000LL));

        auto* d4 = dhost.draw_v4_service();
        d4->set_viewport(d4->context, 1920.0f, 1080.0f);
        dfake.frame(4);
        std::vector<bsx_lua_draw_primitive_v4> draws(512);
        const auto dcnt = d4->snapshot(d4->context, draws.data(), draws.size());
        CHECK(dcnt > 0);
        bool saw_enemy = false;
        bool saw_excluded = false;
        bool saw_idle = false;
        bool saw_portal = false;
        for (std::size_t i = 0; i < dcnt; ++i) {
            const std::string txt(draws[i].text);
            if (txt.find("Righteous Inquisitor") != std::string::npos) saw_enemy = true;
            if (txt.find("Shadow Harpy") != std::string::npos) saw_excluded = true;
            if (txt.find("Idle Sentinel") != std::string::npos) saw_idle = true;
            if (txt.find("AbyssNexus") != std::string::npos || txt.find("WarpPortal") != std::string::npos) saw_portal = true;
        }
        CHECK(saw_enemy);
        CHECK(!saw_excluded);
        CHECK(!saw_idle);
        CHECK(!saw_portal);

        // Real player-attacker damage still triggers recent_hits immediately.
        dm.w21_q.push_back(make_dmg(2004u, 1001u, 2u | 8u, 50, -50000LL));
        dfake.frame(5);
        const auto dcnt2 = d4->snapshot(d4->context, draws.data(), draws.size());
        bool saw_idle_after_hit = false;
        for (std::size_t i = 0; i < dcnt2; ++i) {
            if (std::string(draws[i].text).find("Idle Sentinel") != std::string::npos) saw_idle_after_hit = true;
        }
        CHECK(saw_idle_after_hit);

        dm.map_open = true;
        dfake.frame(6);
        CHECK(d4->snapshot(d4->context, draws.data(), draws.size()) == 0);
        dm.map_open = false; dm.menu_open = true;
        dfake.frame(7);
        CHECK(d4->snapshot(d4->context, draws.data(), draws.size()) == 0);
        CHECK(dhost.status()[0].error_count == 0);
    }
    {
        const auto s_root = root / "cb_spellcraft";
        fs::create_directories(s_root / "spellcraft_enchants");
        fs::copy(cookbook_root / "spellcraft_enchants", s_root / "spellcraft_enchants",
                 fs::copy_options::recursive | fs::copy_options::overwrite_existing);
        struct ScMock {
            uint32_t spawns = 0;
            uint32_t stat_adds = 0;
            uint32_t audio_posts = 0;
            uint32_t audio_stop_all = 0;
            bool fail_next_spawn = false;
            bool weapon_out = false;
            VfxSpawnParams last_spawn{};
            VfxTransformParams last_xf{};
            std::vector<VfxSpawnParams> all_spawns;
            std::string last_audio;
            std::vector<Wave21EventRecord> evs;
            struct HkReg { uint32_t vk, mod; bsx_event_fn fn; void* user; uint64_t tok; };
            std::vector<HkReg> hks;
            uint64_t next_tok = 1;
        };
        static ScMock* s_sc_ptr = nullptr;
        ScMock scm;
        s_sc_ptr = &scm;
        bsx_hotkeys_service_v1 hk_svc{sizeof(hk_svc), 1,
            [](bsx_plugin*, uint32_t vk, uint32_t mod, bsx_event_fn fn, void* user, const char*, uint64_t* tok) -> bsx_result {
                if (!s_sc_ptr || !tok) return BSX_E_ARGS;
                const uint64_t t = s_sc_ptr->next_tok++;
                s_sc_ptr->hks.push_back({vk, mod, fn, user, t});
                *tok = t;
                return BSX_OK;
            },
            [](bsx_plugin*, uint64_t tok) -> bsx_result {
                if (!s_sc_ptr) return BSX_E_NOT_FOUND;
                auto& h = s_sc_ptr->hks;
                h.erase(std::remove_if(h.begin(), h.end(), [&](const auto& r) { return r.tok == tok; }), h.end());
                return BSX_OK;
            }};

        Fake sfake;
        sfake.settings["HotReload"] = 0;
        const auto sc_snap = Directory(s_root / "spellcraft_enchants").changes_snapshot();
        sfake.settings["Changes/spellcraft_enchants"] = 1;
        sfake.strings["Changes.SHA256/spellcraft_enchants"] = changes_fingerprint(sc_snap);
        sfake.settings["ServerCommands"] = 1;
        sfake.settings["SnapshotProvider"] = 1;
        sfake.services[BSX_HOTKEYS_SERVICE] = &hk_svc;

        Requirements sreq{};
        sreq.user = &scm;
        sreq.require_ids = [](void*, const std::vector<std::string>&) { return std::string{}; };
        sreq.address = [](void*, std::string_view) { return Address{0x1000u, "resolved"}; };
        sreq.value = [](void*, std::string_view) { return Value{true, 0u, "resolved"}; };
        sreq.exact_build = [](void*) -> uint32_t { return 3840u; };
        sreq.install_server_queue = [](void*, std::string&) -> bool { return true; };
        sreq.install_snapshot = [](void*, std::string&) -> bool { return true; };
        sreq.read_player_state = [](void* p, PlayerStateSnapshot& out, std::string&) -> bool {
            const auto* m = static_cast<const ScMock*>(p);
            out.has_weapon_out = true; out.weapon_out = m->weapon_out;
            out.has_in_battle = true; out.in_battle = true;
            return true;
        };
        sreq.snapshot_world = [](void* usr, uint32_t, WorldSnapshot& out, std::string&) -> bool {
            const auto* m = static_cast<const ScMock*>(usr);
            out.controlled = 0x100000ULL; out.controlled_key = 1001u; out.total_count = 2u;
            out.has_weapon_out = true; out.weapon_out = m->weapon_out;
            out.has_controlled_faction = true; out.controlled_faction = 1u;
            SnapshotActor p{}; p.address = 0x100000ULL; p.key = 1001u; p.controlled = true; p.has_position = true; p.has_faction = true; p.faction = 1u;
            SnapshotActor e{}; e.address = 0x200000ULL; e.key = 2002u; e.has_position = true; e.position[2] = 5.0; e.has_faction = true; e.faction = 2u;
            out.actors = {p, e};
            return true;
        };
        sreq.snapshot_stat = [](void*, std::uintptr_t, uint32_t id, StatSnapshot& out, std::string&) -> bool {
            out.stat_id = id; out.current = 500000LL; out.max = 1000000LL; return true;
        };
        sreq.vfx_availability = [](void*) -> VfxAvailability {
            VfxAvailability a{}; a.available = a.can_spawn = a.can_transform = a.can_stop = a.can_catalog = a.can_sockets = a.can_params = true;
            return a;
        };
        sreq.vfx_catalog = [](void*, std::string_view, uint32_t offset, std::vector<VfxCatalogEntry>& out, uint32_t& tot, std::string&) {
            static const std::vector<VfxCatalogEntry> kAll = [] {
                std::vector<VfxCatalogEntry> rows = {
                    {1u, "fx_fire_blade_loop.level.effect", "level"},
                    {2u, "fx_fireball_hit.action.effect", "action"},
                    {3u, "fx_slash_crimson_proj_01.level.effect", "level"},
                    {4u, "fx_lightning_loop.level.effect", "level"},
                    {5u, "fx_lightning_hit.action.effect", "action"},
                };
                for (uint32_t i = 6u; i <= 500u; ++i) {
                    rows.push_back({i, "fx_mock_extra_" + std::to_string(i) + ".action.effect", "action"});
                }
                return rows;
            }();
            tot = static_cast<uint32_t>(kAll.size());
            out.clear();
            for (std::size_t i = offset; i < kAll.size() && out.size() < 200u; ++i) {
                out.push_back(kAll[i]);
            }
            return true;
        };
        sreq.vfx_sockets = [](void*, std::uintptr_t, std::vector<std::string>& out, std::string&) {
            out = {
                "Gimmick_Hand_R_00_Socket", "Bip_Weapon_R", "MainWeapon_Sword_R_Socket",
                "FX_Trail_00_Socket", "FX_Trail_01_Socket", "Spine2",
                "part:@MainWeapon", "part:cd_phm_01_sword_0081_r"
            };
            return true;
        };
        sreq.vfx_socket_transform = [](void*, std::uintptr_t, std::string_view sock,
                                       VfxSocketTransform& out, std::string&) -> bool {
            out = VfxSocketTransform{};
            out.valid = true;
            out.matched = true;
            out.qw = 1.0f;
            if (sock == "FX_Trail_00_Socket") {
                out.x = 0.0f; out.y = 1.0f; out.z = 0.0f;
            } else if (sock == "FX_Trail_01_Socket") {
                out.x = 0.0f; out.y = 1.17f; out.z = 0.0f; // Bare skeleton trail sockets (must not hijack part:@MainWeapon)
            } else if (sock == "part:@MainWeapon" || sock == "part:cd_phm_01_sword_0081_r" || sock == "MainWeapon_Sword_R_Socket") {
                out.x = 1.0f; out.y = 1.0f; out.z = 2.0f;
            } else {
                out.x = 0.0f; out.y = 1.2f; out.z = 0.0f;
            }
            return true;
        };
        sreq.vfx_spawn = [](void* p, const VfxSpawnParams& params, uint64_t& id, std::string& err) {
            auto* m = static_cast<ScMock*>(p);
            if (m->fail_next_spawn) {
                m->fail_next_spawn = false;
                err = "mock spawn failure";
                return false;
            }
            m->last_spawn = params;
            m->all_spawns.push_back(params);
            id = ++m->spawns; return true;
        };
        sreq.vfx_is_alive = [](void*, uint64_t) { return true; };
        sreq.vfx_set_transform = [](void* p, uint64_t, const VfxTransformParams& xf, std::string&) {
            static_cast<ScMock*>(p)->last_xf = xf;
            return true;
        };
        sreq.vfx_stop = [](void*, uint64_t, float, std::string&) { return true; };
        sreq.audio_availability = [](void*, AudioAvailability& out) {
            out = {true, true, true, true, true, true, true, 1u, true, 2u, 0u}; return true;
        };
        sreq.audio_catalog = [](void*, std::string_view, uint32_t, std::vector<AudioCatalogEntry>& out, uint32_t& tot, std::string&) {
            out = {{2001u, "Play_Magic_Fire_Cast"}, {2002u, "Play_Weapon_Fire_Hit"}, {2003u, "Play_Magic_Fire_Impact"}};
            tot = 3u; return true;
        };
        sreq.audio_post = [](void* p, std::string_view nm, uint32_t, bool, uint64_t, uint32_t& pid, std::string&) {
            auto& m = *static_cast<ScMock*>(p);
            ++m.audio_posts; m.last_audio = nm; pid = m.audio_posts; return true;
        };
        sreq.audio_stop = [](void* p, bool has_id, uint32_t, std::string&) {
            if (!has_id) ++static_cast<ScMock*>(p)->audio_stop_all;
            return true;
        };
        sreq.queue_actor_stat_add = [](void* p, uint32_t, uint32_t, int64_t, std::string&) {
            ++static_cast<ScMock*>(p)->stat_adds; return true;
        };
        sreq.queue_apply_impulse = [](void*, uint32_t, float, float, float, float, uint32_t, std::string&) { return true; };
        sreq.queue_add_groggy = [](void*, uint32_t, int32_t, uint16_t, std::string&) { return true; };
        sreq.enable_wave21_event = [](void*, Wave21EventKind, std::string&) { return true; };
        sreq.drain_wave21_events = [](void* p, Wave21EventRecord* out, std::size_t cap, std::size_t& cnt) {
            auto& evs = static_cast<ScMock*>(p)->evs;
            cnt = (std::min)(cap, evs.size());
            for (std::size_t i = 0; i < cnt; ++i) out[i] = evs[i];
            evs.clear();
        };

        Host shost(sfake.api, s_root, sreq, configured_limits(sfake.api));
        CHECK(shost.start());
        sfake.send(BSX_EVENT_PLUGINS_LOADED);
        sfake.frame(1);
        bsx_world_ready_event swr{sizeof swr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        sfake.send(BSX_EVENT_WORLD_READY, &swr);
        sfake.frame(2);
        sfake.frame(3);
        sfake.frame(4);
        sfake.frame(5);
        on(shost, 1);

        auto* su5 = shost.ui_v5_service();
        std::vector<bsx_lua_ui_panel_v5> spanels(BSX_LUA_UI_V5_MAX_PANELS);
        const auto spcnt = su5->snapshot(su5->context, spanels.data(), spanels.size());
        CHECK(spcnt == 2);
        CHECK(sfake.logged("SPELLCRAFT_WORLD_READY"));
        for (std::size_t i = 0; i < spcnt; ++i) CHECK(spanels[i].widget_count <= BSX_LUA_UI_V5_MAX_WIDGETS);

        // Default enchants start disabled so normal combat isn't modified unexpectedly.
        Wave21EventRecord hit{}; hit.kind = Wave21EventKind::AttackHit;
        hit.u32_a = 2002u; hit.u32_b = 1001u; hit.u32_c = 10u;
        hit.i32_a = 500; hit.u64_a = static_cast<uint64_t>(-500000LL);
        scm.evs.push_back(hit);
        sfake.frame(6);
        CHECK(scm.stat_adds == 0);

        // Enable enchant #1, When Sheathed, Custom Color / Glow, and 3D Gizmo via checkboxes, then fire attack_hit -> proc VFX + damage + Wwise audio.
        bool toggled_enchant = false, toggled_sheathed = false, toggled_color = false, toggled_gizmo = false;
        for (std::size_t pi = 0; pi < spcnt; ++pi) {
            if (std::string_view(spanels[pi].title).find("Weapon Enchants") == std::string_view::npos) continue;
            CHECK(spanels[pi].widget_count <= BSX_LUA_UI_V5_MAX_WIDGETS);
            for (uint32_t wi = 0; wi < spanels[pi].widget_count; ++wi) {
                const auto& w = spanels[pi].widgets[wi];
                if (w.kind != BSX_LUA_UI_CHECKBOX) continue;
                const std::string_view lbl(w.label);
                if (lbl == "Layer Enabled" || lbl == "When Sheathed" || lbl == "Custom Color / Glow" || lbl == "3D Gizmo") {
                    CHECK(su5->submit_action(su5->context, spanels[pi].panel_id, w.widget_id,
                                             BSX_LUA_UI_CHECKBOX, 1, 0.0f, 0, nullptr, nullptr) == 1);
                    if (lbl == "Layer Enabled") toggled_enchant = true;
                    if (lbl == "When Sheathed") toggled_sheathed = true;
                    if (lbl == "Custom Color / Glow") toggled_color = true;
                    if (lbl == "3D Gizmo") toggled_gizmo = true;
                }
            }
        }
        CHECK(toggled_enchant);
        CHECK(toggled_sheathed);
        CHECK(toggled_color);
        CHECK(toggled_gizmo);
        sfake.frame(7);
        CHECK(scm.last_spawn.has_color);
        CHECK(scm.last_spawn.has_emissive);
        // Weapon starts sheathed (weapon_out = false): attaches directly to live sword mesh part:@MainWeapon (so it follows sword on back/hip), NOT hand bone Bip_Weapon_R.
        CHECK(scm.last_spawn.bone == "part:@MainWeapon");

        // Draw weapon -> remains on part:@MainWeapon with Drawn pose settings (separate sheathed_offset/scale remain independent).
        scm.weapon_out = true;
        sfake.frame(8);
        CHECK(scm.last_spawn.bone == "part:@MainWeapon");

        // Click "Tip" while Drawn -> places offset along sword blade -Z (~ -0.90), NOT +Y, while Sheathed pose keeps offset_z = 0.0.
        bool clicked_tip = false;
        for (std::size_t pi = 0; pi < spcnt; ++pi) {
            if (std::string_view(spanels[pi].title).find("Weapon Enchants") == std::string_view::npos) continue;
            CHECK(spanels[pi].widget_count < BSX_LUA_UI_V5_MAX_WIDGETS);
            for (uint32_t wi = 0; wi < spanels[pi].widget_count; ++wi) {
                const auto& w = spanels[pi].widgets[wi];
                if (w.kind == BSX_LUA_UI_BUTTON && std::string_view(w.label) == "Tip") {
                    CHECK(su5->submit_action(su5->context, spanels[pi].panel_id, w.widget_id,
                                             BSX_LUA_UI_BUTTON, 0, 0.0f, 0, nullptr, nullptr) == 1);
                    clicked_tip = true;
                }
            }
        }
        CHECK(clicked_tip);
        sfake.frame(9);
        CHECK(scm.last_xf.has_pos && scm.last_xf.z < -0.5f && std::fabs(scm.last_xf.y) < 0.05f);

        // Sheathe again while Separate Sheathed Slot is OFF -> keeps unified Tip offset (z < -0.5f) on part:@MainWeapon.
        scm.weapon_out = false;
        sfake.frame(10);
        CHECK(scm.last_spawn.bone == "part:@MainWeapon");
        CHECK(scm.last_xf.has_pos && scm.last_xf.z < -0.5f && std::fabs(scm.last_xf.y) < 0.05f);

        // Opt into Separate Sheathed Slot and click Zero Xform while Sheathed -> Sheathed resets to ~0.0 while Drawn keeps Tip (< -0.5f).
        bool toggled_sep = false, clicked_zero = false;
        for (std::size_t pi = 0; pi < spcnt; ++pi) {
            if (std::string_view(spanels[pi].title).find("Weapon Enchants") == std::string_view::npos) continue;
            for (uint32_t wi = 0; wi < spanels[pi].widget_count; ++wi) {
                const auto& w = spanels[pi].widgets[wi];
                if (w.kind == BSX_LUA_UI_CHECKBOX && std::string_view(w.label) == "Separate Sheathed Slot") {
                    CHECK(su5->submit_action(su5->context, spanels[pi].panel_id, w.widget_id,
                                             BSX_LUA_UI_CHECKBOX, 1, 0.0f, 0, nullptr, nullptr) == 1);
                    toggled_sep = true;
                } else if (w.kind == BSX_LUA_UI_BUTTON && std::string_view(w.label) == "Zero Xform") {
                    CHECK(su5->submit_action(su5->context, spanels[pi].panel_id, w.widget_id,
                                             BSX_LUA_UI_BUTTON, 0, 0.0f, 0, nullptr, nullptr) == 1);
                    clicked_zero = true;
                }
            }
        }
        CHECK(toggled_sep && clicked_zero);
        sfake.frame(11);
        CHECK(scm.last_spawn.bone == "part:@MainWeapon");
        CHECK(std::fabs(scm.last_spawn.offset_z) < 0.05f);

        // Restore drawn state for on-hit proc check (Drawn slot still has Tip z < -0.5f).
        scm.weapon_out = true;
        scm.evs.push_back(hit);
        sfake.frame(12);
        CHECK(scm.last_spawn.bone == "part:@MainWeapon");
        CHECK(scm.last_spawn.offset_z < -0.5f);
        // Starts with 1 default enchant (Lightning) and no spellbook hotkeys.
        CHECK(scm.hks.empty());

        CHECK(scm.spawns >= 1);
        CHECK(scm.stat_adds >= 1);
        CHECK(scm.audio_posts == 0);

        // Trigger Preview Ahead when vfx_spawn fails -> must show warn toast without Lua error,
        // and verify no Sounds UI widgets remain on the Studio panels.
        scm.fail_next_spawn = true;
        bool has_sound_ui = false;
        for (std::size_t pi = 0; pi < spcnt; ++pi) {
            for (uint32_t wi = 0; wi < spanels[pi].widget_count; ++wi) {
                const auto& w = spanels[pi].widgets[wi];
                const std::string_view lbl = w.label ? w.label : "";
                if (lbl == "Sounds" || lbl == "Preview Sound" || lbl == "Stop Mod Audio" ||
                    lbl == "Real Sound" || lbl == "Hit Sound Preset" || lbl == "Weapon Hit Sound" ||
                    lbl == "Test Hit SFX" || lbl == "On-Kill Sound") {
                    has_sound_ui = true;
                }
                if (w.kind == BSX_LUA_UI_BUTTON && lbl == "Preview Ahead (3.5s)") {
                    CHECK(su5->submit_action(su5->context, spanels[pi].panel_id, w.widget_id,
                                             BSX_LUA_UI_BUTTON, 0, 0.0f, 0, nullptr, nullptr) == 1);
                }
            }
        }
        CHECK(!has_sound_ui);
        sfake.frame(20);
        CHECK(scm.audio_stop_all == 0);
        CHECK(shost.status()[0].error_count == 0);
        // Weapon Enchants & VFX Studio no longer synthesizes or creates .wav files in data/.
        bool any_wav = false;
        const auto data_dir = s_root / "spellcraft_enchants" / "data";
        if (fs::exists(data_dir)) {
            for (const auto& entry : fs::recursive_directory_iterator(data_dir)) {
                if (entry.path().extension() == ".wav") any_wav = true;
            }
        }
        CHECK(!any_wav);
        s_sc_ptr = nullptr;
    }
    {
        // 4. Combat Overhaul Kit regression: slider changes persist and unchecking Enable restores 1.0x scales.
        const auto c_root = root / "cb_combat_kit";
        const fs::path ex_root = fs::path(__FILE__).parent_path().parent_path() / "examples";
        fs::create_directories(c_root / "combat_overhaul_kit");
        fs::copy(ex_root / "combat_overhaul_kit", c_root / "combat_overhaul_kit",
                 fs::copy_options::recursive | fs::copy_options::overwrite_existing);
        struct KitMock {
            float atk_speed = 1.0f;
            float act_speed = 1.0f;
        } km;
        Fake kfake;
        kfake.settings["HotReload"] = 0;
        const auto k_snap = Directory(c_root / "combat_overhaul_kit").changes_snapshot();
        kfake.settings["Changes/combat_overhaul_kit"] = 1;
        kfake.strings["Changes.SHA256/combat_overhaul_kit"] = changes_fingerprint(k_snap);
        kfake.settings["ServerCommands"] = 1;
        kfake.settings["SnapshotProvider"] = 1;

        Requirements kreq{};
        kreq.user = &km;
        kreq.require_ids = [](void*, const std::vector<std::string>&) { return std::string{}; };
        kreq.address = [](void*, std::string_view) { return Address{0x1000u, "resolved"}; };
        kreq.value = [](void*, std::string_view) { return Value{true, 0u, "resolved"}; };
        kreq.exact_build = [](void*) -> uint32_t { return 3840u; };
        kreq.install_server_queue = [](void*, std::string&) -> bool { return true; };
        kreq.install_snapshot = [](void*, std::string&) -> bool { return true; };
        kreq.find_stat_by_name = [](void*, std::string_view, uint32_t& id, std::string& nm, std::string&) {
            id = 7u; nm = "AttackSpeedRate"; return true;
        };
        kreq.set_attack_speed_scale = [](void* p, float v, std::string&) { static_cast<KitMock*>(p)->atk_speed = v; return true; };
        kreq.get_attack_speed_scale = [](void* p) { return static_cast<KitMock*>(p)->atk_speed; };
        kreq.set_action_speed_scale = [](void* p, float v, std::string&) { static_cast<KitMock*>(p)->act_speed = v; return true; };
        kreq.get_action_speed_scale = [](void* p) { return static_cast<KitMock*>(p)->act_speed; };
        kreq.set_move_speed_stat_scale = [](void*, float, std::string&) { return true; };
        kreq.set_damage_dealt = [](void*, float, std::string&) { return true; };
        kreq.set_damage_taken = [](void*, float, std::string&) { return true; };
        kreq.set_knockback_scale = [](void*, float, std::string&) { return true; };
        kreq.set_life_steal = [](void*, float, std::string&) { return true; };
        kreq.set_groggy_scale = [](void*, float, std::string&) { return true; };
        kreq.set_hp_regen_scale = [](void*, float, std::string&) { return true; };
        kreq.set_stamina_regen_scale = [](void*, float, std::string&) { return true; };
        kreq.set_mp_regen_scale = [](void*, float, std::string&) { return true; };
        kreq.set_no_fall_damage = [](void*, bool, std::string&) { return true; };

        Host khost(kfake.api, c_root, kreq, configured_limits(kfake.api));
        CHECK(khost.start());
        kfake.send(BSX_EVENT_PLUGINS_LOADED);
        kfake.frame(1);
        bsx_world_ready_event kwr{sizeof kwr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        kfake.send(BSX_EVENT_WORLD_READY, &kwr);
        kfake.frame(2);
        on(khost, 1);
        CHECK(std::fabs(km.atk_speed - 1.15f) < 0.01f);
        CHECK(std::fabs(km.act_speed - 1.10f) < 0.01f);

        auto* ku5 = khost.ui_v5_service();
        std::vector<bsx_lua_ui_panel_v5> kpanels(BSX_LUA_UI_V5_MAX_PANELS);
        const auto kpcnt = ku5->snapshot(ku5->context, kpanels.data(), kpanels.size());
        CHECK(kpcnt == 1);
        uint64_t enable_wid = 0, atk_wid = 0;
        for (uint32_t wi = 0; wi < kpanels[0].widget_count; ++wi) {
            const auto& w = kpanels[0].widgets[wi];
            if (w.kind == BSX_LUA_UI_CHECKBOX && std::string_view(w.label) == "Enable Combat Overhaul") enable_wid = w.widget_id;
            if (w.kind == BSX_LUA_UI_SLIDER && std::string_view(w.label) == "Attack Speed") atk_wid = w.widget_id;
        }
        CHECK(enable_wid != 0 && atk_wid != 0);
        CHECK(ku5->submit_action(ku5->context, kpanels[0].panel_id, atk_wid, BSX_LUA_UI_SLIDER, 0, 1.40f, 0, nullptr, nullptr) == 1);
        kfake.frame(3);
        CHECK(std::fabs(km.atk_speed - 1.40f) < 0.01f);

        // Unchecking Enable must restore 1.0x scales without overwriting saved AttackSpeed=1.4.
        CHECK(ku5->submit_action(ku5->context, kpanels[0].panel_id, enable_wid, BSX_LUA_UI_CHECKBOX, 0, 0.0f, 0, nullptr, nullptr) == 1);
        kfake.frame(4);
        CHECK(std::fabs(km.atk_speed - 1.0f) < 0.01f);
        CHECK(std::fabs(km.act_speed - 1.0f) < 0.01f);

        std::ifstream ini_in(c_root / "combat_overhaul_kit" / "settings.ini");
        const std::string ini_text((std::istreambuf_iterator<char>(ini_in)), std::istreambuf_iterator<char>());
        CHECK(ini_text.find("AttackSpeed=1.4") != std::string::npos);
        CHECK(khost.status()[0].error_count == 0);
    }
    {
        // 5. Native VFX override validation (color/emissive/glow/opacity/spawn_count/particle_scale/lifetime)
        //    and bsx.ui.mouse() overlay state v2 bridge.
        const auto m_dir = root / "vfx_mouse";
        script(m_dir, "vfx_mouse_test", R"lua(
            bsx.on("world_ready", function()
                local av = game.vfx.available()
                assert(av.can_params == true)
                local h, err = game.vfx.spawn("fx_fire_blade_loop.level.effect", {
                    color = { 1.0, 0.25, 0.5 },
                    emissive = { 2.0, 0.5, 1.0 },
                    glow = 3.0,
                    opacity = 0.75,
                    spawn_count = 4,
                    particle_scale = 1.5,
                    lifetime = 2.5,
                })
                assert(h ~= nil and err == nil)

                local bad_g, gerr = game.vfx.spawn("fx_fire_blade_loop.level.effect", {
                    glow = -1.0,
                })
                assert(bad_g == nil and type(gerr) == "string")
                local bad_c, cerr = game.vfx.spawn("fx_fire_blade_loop.level.effect", {
                    spawn_count = 0,
                })
                assert(bad_c == nil and type(cerr) == "string")

                local m = bsx.ui.mouse()
                assert(m.x == 640 and m.y == 360 and m.left == true and m.right == false and m.middle == false)
                assert(m.overlay_open == true and m.external_menu_open == false and m.ui_hovered == false)
                assert(m.viewport_w == 1920 and m.viewport_h == 1080)
                assert(type(m.focused) == "boolean")
                bsx.log("vfx_mouse_ok")
            end)
        )lua", R"({"name":"VfxMouseTest","version":"1.0.0","lua_api":8,"changes":true,"uses":["ui","world"]})");

        VfxSpawnParams captured{};
        bsx_overlay_state_service_v2 ov2{
            sizeof(ov2), 2, nullptr,
            [](void*) -> uint8_t { return 1u; },
            [](void*) -> uint8_t { return 0u; },
            [](void*, float* ox, float* oy, uint8_t* ob) {
                if (ox) *ox = 640.0f;
                if (oy) *oy = 360.0f;
                if (ob) *ob = 0x1u;
            }
        };
        Fake mfake;
        mfake.settings["HotReload"] = 0;
        const auto msnap = Directory(m_dir / "vfx_mouse_test").changes_snapshot();
        mfake.settings["Changes/vfx_mouse_test"] = 1;
        mfake.strings["Changes.SHA256/vfx_mouse_test"] = changes_fingerprint(msnap);
        mfake.settings["SnapshotProvider"] = 1;
        mfake.services[BSX_OVERLAY_STATE_SERVICE_V2] = &ov2;

        Requirements mreq{};
        mreq.user = &captured;
        mreq.require_ids = [](void*, const std::vector<std::string>&) { return std::string{}; };
        mreq.address = [](void*, std::string_view) { return Address{0x1000u, "resolved"}; };
        mreq.value = [](void*, std::string_view) { return Value{true, 0u, "resolved"}; };
        mreq.exact_build = [](void*) -> uint32_t { return 3840u; };
        mreq.install_snapshot = [](void*, std::string&) -> bool { return true; };
        mreq.vfx_availability = [](void*) -> VfxAvailability {
            VfxAvailability a{};
            a.available = a.can_spawn = a.can_transform = a.can_stop = a.can_catalog = a.can_sockets = a.can_params = true;
            return a;
        };
        mreq.vfx_spawn = [](void* p, const VfxSpawnParams& params, uint64_t& id, std::string&) {
            *static_cast<VfxSpawnParams*>(p) = params;
            id = 1u;
            return true;
        };

        Host mhost(mfake.api, m_dir, mreq, configured_limits(mfake.api));
        CHECK(mhost.start());
        auto* d4 = mhost.draw_v4_service();
        d4->set_viewport(d4->context, 1920.0f, 1080.0f);
        mfake.send(BSX_EVENT_PLUGINS_LOADED);
        mfake.frame(1);
        bsx_world_ready_event mwr{sizeof mwr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        mfake.send(BSX_EVENT_WORLD_READY, &mwr);
        mfake.frame(2);
        on(mhost, 1);
        CHECK(mfake.logged("vfx_mouse_ok"));
        CHECK(captured.has_color && std::fabs(captured.color_r - 1.0f) < 0.01f);
        CHECK(captured.has_emissive && std::fabs(captured.emissive_r - 6.0f) < 0.01f);
        CHECK(captured.has_opacity && std::fabs(captured.opacity - 0.75f) < 0.01f);
        CHECK(captured.has_spawn_count && captured.spawn_count == 4u);
        CHECK(captured.has_particle_scale && std::fabs(captured.particle_scale - 1.5f) < 0.01f);
        CHECK(captured.has_lifetime && std::fabs(captured.lifetime - 2.5f) < 0.01f);
        CHECK(mhost.status()[0].error_count == 0);
    }
    {
        // 5b. Safe-tier bsx.ui.mouse() dynamically queries BSX.ExternalMenu.State/1
        //     without setting overlay_open and validates struct_size/api_version.
        const auto ext_dir = root / "ext_menu_mouse";
        script(ext_dir, "ext_menu_mouse_test", R"lua(
            local states = {}
            bsx.on("frame", function()
                local m = bsx.ui.mouse()
                assert(m.overlay_open == false)
                table.insert(states, m.external_menu_open)
                if #states == 5 then
                    assert(states[1] == false)
                    assert(states[2] == true)
                    assert(states[3] == false)
                    assert(states[4] == false)
                    assert(states[5] == false)
                    bsx.log("ext_menu_mouse_ok")
                end
            end)
        )lua", R"({"name":"ExtMenuMouseTest","version":"1.0.0","lua_api":7,"uses":["ui"]})");

        uint8_t ext_open = 0;
        bsx_overlay_state_service_v1 ext_valid{
            sizeof(ext_valid), BSX_OVERLAY_STATE_VERSION, &ext_open,
            [](void* ctx) -> uint8_t { return *static_cast<uint8_t*>(ctx); }
        };
        bsx_overlay_state_service_v1 ext_small{
            sizeof(ext_small) - 4, BSX_OVERLAY_STATE_VERSION, &ext_open,
            [](void*) -> uint8_t { return 1u; }
        };
        bsx_overlay_state_service_v1 ext_old_ver{
            sizeof(ext_old_ver), 0u, &ext_open,
            [](void*) -> uint8_t { return 1u; }
        };

        Fake efake;
        efake.settings["HotReload"] = 0;
        Requirements ereq{};
        ereq.exact_build = [](void*) -> uint32_t { return 3840u; };
        Host ehost(efake.api, ext_dir, ereq, configured_limits(efake.api));
        CHECK(ehost.start());
        efake.send(BSX_EVENT_PLUGINS_LOADED);

        // Frame 1: no external menu service registered yet.
        efake.frame(1);
        on(ehost, 1);
        // Frame 2: dynamically registered valid service with open = 1.
        ext_open = 1u;
        efake.services[BSX_EXTERNAL_MENU_STATE_SERVICE_V1] = &ext_valid;
        efake.frame(2);
        // Frame 3: open = 0.
        ext_open = 0u;
        efake.frame(3);
        // Frame 4: undersized struct_size is ignored safely.
        efake.services[BSX_EXTERNAL_MENU_STATE_SERVICE_V1] = &ext_small;
        efake.frame(4);
        // Frame 5: api_version == 0 is ignored safely.
        efake.services[BSX_EXTERNAL_MENU_STATE_SERVICE_V1] = &ext_old_ver;
        efake.frame(5);

        CHECK(efake.logged("ext_menu_mouse_ok"));
        CHECK(ehost.status()[0].error_count == 0);
    }
    {
        // 6. Default INI (SnapshotProvider=0, ServerCommands=0, DevMode=0) still tracks
        //    WORLD_READY / SAVE_LOAD for API 4+ scripts (game.vfx.spawn + vfx cleanup).
        const auto d_dir = root / "vfx_default_ini";
        script(d_dir, "vfx_def_test", R"lua(
            bsx.on("world_ready", function()
                local h, err = game.vfx.spawn("fx_default.level.effect", { x = 1, y = 2, z = 3 })
                assert(h ~= nil, tostring(err))
                bsx.log("vfx_def_spawned")
            end)
        )lua", R"({"name":"VfxDefTest","version":"1.0.0","lua_api":8,"changes":true,"uses":["ui","world"]})");

        Fake dfake_def;
        const auto dsnap = Directory(d_dir / "vfx_def_test").changes_snapshot();
        dfake_def.settings["HotReload"] = 0;
        dfake_def.settings["SnapshotProvider"] = 0;
        dfake_def.settings["ServerCommands"] = 0;
        dfake_def.settings["DevMode"] = 0;
        dfake_def.settings["Changes/vfx_def_test"] = 1;
        dfake_def.strings["Changes.SHA256/vfx_def_test"] = changes_fingerprint(dsnap);
        std::vector<uint64_t> stopped_ids;
        Requirements dreq_def{};
        dreq_def.user = &stopped_ids;
        dreq_def.require_ids = [](void*, const std::vector<std::string>&) { return std::string{}; };
        dreq_def.address = [](void*, std::string_view) { return Address{0x1000u, "resolved"}; };
        dreq_def.value = [](void*, std::string_view) { return Value{true, 0u, "resolved"}; };
        dreq_def.exact_build = [](void*) -> uint32_t { return 3840u; };
        dreq_def.vfx_availability = [](void*) -> VfxAvailability {
            VfxAvailability a{};
            a.available = a.can_spawn = a.can_transform = a.can_stop = true;
            return a;
        };
        dreq_def.vfx_spawn = [](void*, const VfxSpawnParams&, uint64_t& id, std::string&) {
            id = 42u;
            return true;
        };
        dreq_def.vfx_stop_handles = [](void* p, const std::vector<uint64_t>& ids, float) {
            auto* out = static_cast<std::vector<uint64_t>*>(p);
            out->insert(out->end(), ids.begin(), ids.end());
        };

        Host dhost_def(dfake_def.api, d_dir, dreq_def, configured_limits(dfake_def.api));
        CHECK(dhost_def.start());
        dfake_def.send(BSX_EVENT_PLUGINS_LOADED);
        dfake_def.frame(1);
        bsx_world_ready_event dwr{sizeof dwr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        dfake_def.send(BSX_EVENT_WORLD_READY, &dwr);
        dfake_def.frame(2);
        on(dhost_def, 1);
        CHECK(dfake_def.logged("vfx_def_spawned"));
        bsx_save_load_event dsl{sizeof dsl, 1ULL, 1, 0};
        dfake_def.send(BSX_EVENT_SAVE_LOAD, &dsl);
        dfake_def.frame(3);
        CHECK(std::find(stopped_ids.begin(), stopped_ids.end(), 42u) != stopped_ids.end());
    }
    {
        // 7. Regression: vfx.available, audio.available, audio.observed_events/objects, and game.actors
        //    must pause Watchdog so slow host-side initialization/probing cannot trip callback timeout.
        const auto hp_dir = root / "vfx_audio_hostpause";
        script(hp_dir, "hp_mod", R"lua(
            bsx.on("world_ready", function()
                local v = game.vfx.available()
                local a = game.audio.available()
                local oe = game.audio.observed_events()
                local oo = game.audio.observed_objects()
                local acts = game.actors(16)
                assert(v and v.available and a and a.available)
                assert(type(oe) == "table" and type(oo) == "table" and type(acts) == "table")
                bsx.log("HOST_PAUSE_OK")
            end)
        )lua", R"({"name":"HpMod","version":"1.0.0","lua_api":8,"uses":["ui","world","snapshots"]})");

        Fake hfake;
        hfake.settings["TimeBudgetMs"] = 50;
        hfake.settings["HotReload"] = 0;
        hfake.settings["SnapshotProvider"] = 1;
        Requirements hreq{};
        hreq.require_ids = [](void*, const std::vector<std::string>&) { return std::string{}; };
        hreq.address = [](void*, std::string_view) { return Address{0x1000u, "resolved"}; };
        hreq.value = [](void*, std::string_view) { return Value{true, 0u, "resolved"}; };
        hreq.exact_build = [](void*) -> uint32_t { return 3840u; };
        hreq.vfx_availability = [](void*) -> VfxAvailability {
            std::this_thread::sleep_for(std::chrono::milliseconds(60));
            VfxAvailability v{}; v.available = v.can_spawn = true; return v;
        };
        hreq.audio_availability = [](void*, AudioAvailability& a) -> bool {
            std::this_thread::sleep_for(std::chrono::milliseconds(60));
            a.available = a.initialized = a.has_post = true; return true;
        };
        hreq.audio_observed_events = [](void*, std::vector<AudioObservedEvent>&) -> bool {
            std::this_thread::sleep_for(std::chrono::milliseconds(60));
            return true;
        };
        hreq.audio_observed_objects = [](void*, std::vector<uint64_t>&) -> bool {
            std::this_thread::sleep_for(std::chrono::milliseconds(60));
            return true;
        };
        hreq.snapshot_world = [](void*, uint32_t, WorldSnapshot& out, std::string&) -> bool {
            std::this_thread::sleep_for(std::chrono::milliseconds(60));
            out.sequence = 1; return true;
        };

        Host hhost(hfake.api, hp_dir, hreq, configured_limits(hfake.api));
        CHECK(hhost.start());
        hfake.send(BSX_EVENT_PLUGINS_LOADED);
        hfake.frame(1);
        bsx_world_ready_event hwr{sizeof hwr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        hfake.send(BSX_EVENT_WORLD_READY, &hwr);
        hfake.frame(2);
        on(hhost, 1);
        CHECK(hfake.logged("HOST_PAUSE_OK"));
        if (hhost.status()[0].error_count) std::cerr << "API8 HostPause: " << hhost.status()[0].last_error << '\n';
        CHECK(hhost.status()[0].error_count == 0);
    }
    {
        // 8. Socket transform API, VfxActiveInfo world/parent pose fields, CameraPose proj_x/y,
        //    and spellcraft_enchants gizmo.lua (overlay hide + rotated socket pre/post parity).
        const auto g_dir = root / "gizmo_socket_parity";
        const auto g_mod = g_dir / "gizmo_mod";
        fs::create_directories(g_mod);
        fs::copy_file(cookbook_root / "spellcraft_enchants" / "gizmo.lua", g_mod / "gizmo.lua",
                      fs::copy_options::overwrite_existing);
        fs::copy_file(cookbook_root / "spellcraft_enchants" / "presets.lua", g_mod / "presets.lua",
                      fs::copy_options::overwrite_existing);

        script(g_dir, "gizmo_mod", R"lua(
            local P = require("presets")
            local Gizmo = require("gizmo")

            bsx.on("world_ready", function()
                -- 1) camera.pose exposes proj_x and proj_y
                local cam = game.camera.pose()
                assert(cam and cam.valid and type(cam.proj_x) == "number" and cam.proj_x > 0.1)
                assert(type(cam.proj_y) == "number" and cam.proj_y > 0.1)

                -- 2) Safe-tier game.vfx.socket_transform validation + return schema
                local st, serr = game.vfx.socket_transform("Weapon_R", 0)
                assert(st and st.valid and st.matched and math.abs(st.x - 10.0) < 1e-4)
                local bad, berr = game.vfx.socket_transform(123)
                assert(not bad and type(berr) == "string")
                local bad_a, aerr = game.vfx.socket_transform("Weapon_R", -1)
                assert(not bad_a and type(aerr) == "string")

                -- 3) VfxActiveInfo world_valid, local_*, qx..qw, parent_valid, parent_*
                local h = game.vfx.spawn("fx_fire_blade_loop.level.effect", {
                    attach_actor = 0x100000, bone = "Weapon_R",
                    offset_x = 0.30, offset_y = 0.0, offset_z = 0.0,
                })
                assert(h)
                local inf = h:info()
                assert(inf and inf.world_valid and inf.parent_valid)
                assert(math.abs(inf.local_x - 0.30) < 1e-4)
                assert(math.abs(inf.parent_x - 10.0) < 1e-4)
                -- Socket is rotated +90 deg around Y: local (0.3, 0, 0) -> world (0, 0, -0.3) from parent (10, 2, 5)
                assert(math.abs(inf.x - 10.0) < 1e-4 and math.abs(inf.y - 2.0) < 1e-4 and math.abs(inf.z - 4.7) < 1e-4)

                -- 4) Exercise real spellcraft_enchants/gizmo.lua with mocked bsx.draw & bsx.ui.mouse
                local draw_calls, cleared = {}, 0
                local orig_draw, orig_mouse = bsx.draw, bsx.ui.mouse
                bsx.draw = {
                    clear = function() cleared = cleared + 1; draw_calls = {} end,
                    line = function(x1, y1, x2, y2, col, th)
                        draw_calls[#draw_calls + 1] = { k = "line", x1 = x1, y1 = y1, x2 = x2, y2 = y2 }
                    end,
                    circle = function(x, y, r, col, filled)
                        draw_calls[#draw_calls + 1] = { k = "circle", x = x, y = y, r = r }
                    end,
                    rect = function() end,
                    text = function() end,
                }
                local mock_mouse = {
                    x = -100, y = -100, left = false, shift = false,
                    viewport_w = 1920, viewport_h = 1080, overlay_open = true, ui_hovered = false, focused = true,
                }
                bsx.ui.mouse = function() return mock_mouse end

                local saved_count = 0
                local layer = { id = "e1", name = "Test", socket = "Weapon_R", offset_x = 0.30, offset_y = 0.0, offset_z = 0.0, rx = 0, ry = 0, rz = 0, scale = 1.0 }
                local fake_ctx = {
                    gizmo_enabled = true, gizmo_mode = 1, gizmo_snap = false,
                    enchant_runtime = {},
                    selected_enchant = function() return layer end,
                    resolve_enchant_socket = function(e) return e.socket end,
                    make_enchant_xf_key = function(e) return string.format("%.3f:%.3f:%.3f:%.1f:%.1f:%.1f:%.3f", e.offset_x, e.offset_y, e.offset_z, e.rx, e.ry, e.rz, e.scale) end,
                    save_stores = function() saved_count = saved_count + 1 end,
                }
                local G = Gizmo.create(fake_ctx, P)

                -- Pre-enable (layer OFF -> uses game.vfx.socket_transform)
                G.update(0, 0, 0, 0x100000)
                local pre_c = nil
                for _, d in ipairs(draw_calls) do if d.k == "circle" then pre_c = d break end end
                assert(pre_c ~= nil and #draw_calls >= 6)

                -- Post-enable (layer ON -> uses h:info() parent_valid = true)
                fake_ctx.enchant_runtime["e1"] = { handle = h, active = true, last_xf_key = "" }
                G.update(0, 0, 0, 0x100000)
                local post_c = nil
                for _, d in ipairs(draw_calls) do if d.k == "circle" then post_c = d break end end
                assert(post_c ~= nil and math.abs(pre_c.x - post_c.x) < 1e-3 and math.abs(pre_c.y - post_c.y) < 1e-3)

                -- Drag X axis handle in screen space along the rotated socket's X direction
                local x_line = draw_calls[1]
                assert(x_line and x_line.k == "line")
                local mx0 = (x_line.x1 + x_line.x2) * 0.5
                local my0 = (x_line.y1 + x_line.y2) * 0.5
                local dx_s, dy_s = x_line.x2 - x_line.x1, x_line.y2 - x_line.y1
                local slen = math.sqrt(dx_s * dx_s + dy_s * dy_s)
                mock_mouse.x, mock_mouse.y, mock_mouse.left = mx0, my0, true
                G.update(0, 0, 0, 0x100000)
                mock_mouse.x = mx0 + (dx_s / slen) * 30.0
                mock_mouse.y = my0 + (dy_s / slen) * 30.0
                G.update(0, 0, 0, 0x100000)
                assert(layer.offset_x > 0.30 and math.abs(layer.offset_y) < 1e-4 and math.abs(layer.offset_z) < 1e-4)
                mock_mouse.left = false
                G.update(0, 0, 0, 0x100000)
                assert(saved_count == 1)

                -- Closing the mod menu hides and clears gizmo immediately
                local clears_before = cleared
                mock_mouse.overlay_open = false
                G.update(0, 0, 0, 0x100000)
                assert(cleared > clears_before and #draw_calls == 0)

                bsx.draw, bsx.ui.mouse = orig_draw, orig_mouse
                bsx.log("GIZMO_PARITY_OK")
            end)
        )lua", R"({"name":"GizmoParity","version":"1.0.0","lua_api":7,"changes":true,"uses":["ui","world"]})");

        Fake gfake;
        gfake.settings["HotReload"] = 0;
        const auto g_snap = Directory(g_mod).changes_snapshot();
        gfake.settings["Changes/gizmo_mod"] = 1;
        gfake.strings["Changes.SHA256/gizmo_mod"] = changes_fingerprint(g_snap);

        struct MockSocketHost {
            float ox = 0.3f, oy = 0.0f, oz = 0.0f;
            float qx = 0.0f, qy = 0.0f, qz = 0.0f, qw = 1.0f;
        } msh;
        Requirements greq{};
        greq.user = &msh;
        greq.require_ids = [](void*, const std::vector<std::string>&) { return std::string{}; };
        greq.address = [](void*, std::string_view) { return Address{0x1000u, "resolved"}; };
        greq.value = [](void*, std::string_view) { return Value{true, 0u, "resolved"}; };
        greq.exact_build = [](void*) -> uint32_t { return 3840u; };
        greq.get_camera_pose = [](void*, CameraPoseSnapshot& out, std::string&) -> bool {
            // Camera at (7, 3, 2) looking +X slightly right-angled toward socket (10, 2, 5)
            out.valid = true;
            out.x = 7.0f; out.y = 3.0f; out.z = 5.0f;
            out.fwd_x = 1.0f; out.fwd_y = 0.0f; out.fwd_z = 0.0f;
            out.right_x = 0.0f; out.right_y = 0.0f; out.right_z = -1.0f;
            out.up_x = 0.0f; out.up_y = 1.0f; out.up_z = 0.0f;
            out.fov = 60.0f; out.has_proj = true; out.proj_x = 0.97427858f; out.proj_y = 1.7320508f;
            return true;
        };
        const float kS45 = 0.70710678f;
        greq.vfx_socket_transform = [](void*, std::uintptr_t, std::string_view sock,
                                       VfxSocketTransform& out, std::string&) -> bool {
            out = VfxSocketTransform{};
            out.valid = true;
            out.matched = (sock == "Weapon_R");
            out.x = 10.0f; out.y = 2.0f; out.z = 5.0f;
            out.qy = 0.70710678f; out.qw = 0.70710678f; // +90 deg Y rotation
            return true;
        };
        greq.vfx_spawn = [](void* p, const VfxSpawnParams& sp, uint64_t& id, std::string&) -> bool {
            auto* m = static_cast<MockSocketHost*>(p);
            m->ox = sp.offset_x; m->oy = sp.offset_y; m->oz = sp.offset_z;
            id = 77u;
            return true;
        };
        greq.vfx_set_transform = [](void* p, uint64_t, const VfxTransformParams& xf, std::string&) -> bool {
            auto* m = static_cast<MockSocketHost*>(p);
            if (xf.has_pos) { m->ox = xf.x; m->oy = xf.y; m->oz = xf.z; }
            return true;
        };
        greq.vfx_stop = [](void*, uint64_t, float, std::string&) { return true; };
        greq.vfx_list_active = [](void* p, const std::vector<uint64_t>& ids, std::vector<VfxActiveInfo>& out) -> bool {
            (void)ids;
            const auto* m = static_cast<const MockSocketHost*>(p);
            VfxActiveInfo inf{};
            inf.id = 77u; inf.path = "fx_fire_blade_loop.level.effect";
            inf.alive = true; inf.prepared = true; inf.attached = true;
            inf.attach_actor = 0x100000ULL; inf.bone = "Weapon_R";
            inf.local_x = m->ox; inf.local_y = m->oy; inf.local_z = m->oz;
            inf.parent_valid = true;
            inf.parent_x = 10.0f; inf.parent_y = 2.0f; inf.parent_z = 5.0f;
            inf.parent_qy = 0.70710678f; inf.parent_qw = 0.70710678f;
            inf.world_valid = true;
            // R_y(+90) * (ox, oy, oz) = (oz, oy, -ox)
            inf.x = inf.parent_x + m->oz;
            inf.y = inf.parent_y + m->oy;
            inf.z = inf.parent_z - m->ox;
            out.push_back(inf);
            return true;
        };
        (void)kS45;

        Host ghost(gfake.api, g_dir, greq, configured_limits(gfake.api));
        CHECK(ghost.start());
        gfake.send(BSX_EVENT_PLUGINS_LOADED);
        gfake.frame(1);
        bsx_world_ready_event gwr{sizeof gwr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        gfake.send(BSX_EVENT_WORLD_READY, &gwr);
        gfake.frame(2);
        on(ghost, 1);
        CHECK(gfake.logged("GIZMO_PARITY_OK"));
        CHECK(ghost.status()[0].error_count == 0);
    }
    {
        // 6. God Mode & Sandbox showcase verification: panel widgets, cheats, Free Fly hotkey, and Reset All to Vanilla.
        const auto gm_root = root / "cb_godmode_sandbox";
        const fs::path cb_root = fs::path(__FILE__).parent_path().parent_path() / "cookbook";
        fs::create_directories(gm_root / "godmode_sandbox");
        fs::copy(cb_root / "godmode_sandbox", gm_root / "godmode_sandbox",
                 fs::copy_options::recursive | fs::copy_options::overwrite_existing);

        struct GmMock {
            float damage_taken = 1.0f;
            float stam_cost = 1.0f;
            float mp_cost = 1.0f;
            bool no_fall = false;
            bool free_fly = false;
            float fly_speed = 25.0f;
            struct HkReg { uint32_t vk, mod; bsx_event_fn fn; void* user; uint64_t tok; };
            std::vector<HkReg> hks;
            uint64_t next_tok = 1;
        };
        static GmMock* s_gm_ptr = nullptr;
        GmMock gmm;
        s_gm_ptr = &gmm;
        bsx_hotkeys_service_v1 gm_hk{sizeof(gm_hk), 1,
            [](bsx_plugin*, uint32_t vk, uint32_t mod, bsx_event_fn fn, void* user, const char*, uint64_t* tok) -> bsx_result {
                if (!s_gm_ptr || !tok) return BSX_E_ARGS;
                const uint64_t t = s_gm_ptr->next_tok++;
                s_gm_ptr->hks.push_back({vk, mod, fn, user, t});
                *tok = t;
                return BSX_OK;
            },
            [](bsx_plugin*, uint64_t tok) -> bsx_result {
                if (!s_gm_ptr) return BSX_E_NOT_FOUND;
                auto& h = s_gm_ptr->hks;
                h.erase(std::remove_if(h.begin(), h.end(), [&](const auto& r) { return r.tok == tok; }), h.end());
                return BSX_OK;
            }};

        Fake gmfake;
        gmfake.settings["HotReload"] = 0;
        const auto gm_snap = Directory(gm_root / "godmode_sandbox").changes_snapshot();
        gmfake.settings["Changes/godmode_sandbox"] = 1;
        gmfake.strings["Changes.SHA256/godmode_sandbox"] = changes_fingerprint(gm_snap);
        gmfake.settings["ServerCommands"] = 1;
        gmfake.settings["SnapshotProvider"] = 1;
        gmfake.services[BSX_HOTKEYS_SERVICE] = &gm_hk;

        Requirements gmreq{};
        gmreq.user = &gmm;
        gmreq.require_ids = [](void*, const std::vector<std::string>&) { return std::string{}; };
        gmreq.address = [](void*, std::string_view) { return Address{0x1000u, "resolved"}; };
        gmreq.value = [](void*, std::string_view) { return Value{true, 0u, "resolved"}; };
        gmreq.exact_build = [](void*) -> uint32_t { return 3850u; };
        gmreq.install_server_queue = [](void*, std::string&) -> bool { return true; };
        gmreq.install_snapshot = [](void*, std::string&) -> bool { return true; };
        gmreq.set_damage_taken = [](void* p, float v, std::string&) { static_cast<GmMock*>(p)->damage_taken = v; return true; };
        gmreq.set_stamina_cost_scale = [](void* p, float v, std::string&) { static_cast<GmMock*>(p)->stam_cost = v; return true; };
        gmreq.set_mp_cost_scale = [](void* p, float v, std::string&) { static_cast<GmMock*>(p)->mp_cost = v; return true; };
        gmreq.set_no_fall_damage = [](void* p, bool v, std::string&) { static_cast<GmMock*>(p)->no_fall = v; return true; };
        gmreq.set_durability_wear = [](void*, float, std::string&) { return true; };
        gmreq.set_ammo_saving = [](void*, bool, std::string&) { return true; };
        gmreq.set_infinite_items = [](void*, int, std::string&) { return true; };
        gmreq.set_no_timewrap_cooldown = [](void*, bool, std::string&) { return true; };
        gmreq.set_flight_freedom = [](void*, bool, std::string&) { return true; };
        gmreq.set_stealth = [](void*, bool, std::string&) { return true; };
        gmreq.set_no_wanted = [](void*, bool, std::string&) { return true; };
        gmreq.set_craft_cost_scale = [](void*, float, std::string&) { return true; };
        gmreq.set_shop_price_scale = [](void*, float, std::string&) { return true; };
        gmreq.set_skill_xp_multiplier = [](void*, float, std::string&) { return true; };
        gmreq.set_free_fly = [](void* p, bool v, std::string&) { static_cast<GmMock*>(p)->free_fly = v; return true; };
        gmreq.set_fly_speed = [](void* p, float v, std::string&) { static_cast<GmMock*>(p)->fly_speed = v; return true; };
        gmreq.set_move_speed = [](void*, float, std::string&) { return true; };
        gmreq.set_jump_scale = [](void*, float, std::string&) { return true; };

        Host gmhost(gmfake.api, gm_root, gmreq, configured_limits(gmfake.api));
        CHECK(gmhost.start());
        gmfake.send(BSX_EVENT_PLUGINS_LOADED);
        gmfake.frame(1);
        bsx_world_ready_event gmwr{sizeof gmwr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        gmfake.send(BSX_EVENT_WORLD_READY, &gmwr);
        gmfake.frame(2);
        on(gmhost, 1);
        CHECK(gmfake.logged("GODMODE_SANDBOX_READY"));
        CHECK(gmm.hks.size() == 1);

        auto* gmu5 = gmhost.ui_v5_service();
        std::vector<bsx_lua_ui_panel_v5> gmpanels(BSX_LUA_UI_V5_MAX_PANELS);
        const auto gmpcnt = gmu5->snapshot(gmu5->context, gmpanels.data(), gmpanels.size());
        CHECK(gmpcnt == 1);
        uint64_t god_wid = 0, stam_wid = 0, reset_wid = 0;
        for (uint32_t wi = 0; wi < gmpanels[0].widget_count; ++wi) {
            const auto& w = gmpanels[0].widgets[wi];
            const std::string_view lbl(w.label);
            if (w.kind == BSX_LUA_UI_CHECKBOX && lbl == "God Mode (No Damage Taken)") god_wid = w.widget_id;
            if (w.kind == BSX_LUA_UI_CHECKBOX && lbl == "Infinite Stamina (No Drain)") stam_wid = w.widget_id;
            if (w.kind == BSX_LUA_UI_BUTTON && lbl == "Reset All to Vanilla") reset_wid = w.widget_id;
        }
        CHECK(god_wid != 0 && stam_wid != 0 && reset_wid != 0);
        CHECK(gmu5->submit_action(gmu5->context, gmpanels[0].panel_id, god_wid, BSX_LUA_UI_CHECKBOX, 1, 0.0f, 0, nullptr, nullptr) == 1);
        CHECK(gmu5->submit_action(gmu5->context, gmpanels[0].panel_id, stam_wid, BSX_LUA_UI_CHECKBOX, 1, 0.0f, 0, nullptr, nullptr) == 1);
        gmfake.frame(3);
        CHECK(std::fabs(gmm.damage_taken) < 0.01f);
        CHECK(std::fabs(gmm.stam_cost) < 0.01f);

        // Press F7 Free Fly hotkey -> enables Free Fly and No Fall Damage.
        bsx_key_event f7{sizeof f7, gmm.hks[0].vk, 0, 1, 0, gmm.hks[0].mod, 1, 0};
        gmm.hks[0].fn(BSX_EVENT_KEY, &f7, gmm.hks[0].user);
        gmfake.frame(4);
        CHECK(gmm.free_fly == true);
        CHECK(gmm.no_fall == true);

        // Reset All to Vanilla restores all modified toggles back to native values.
        CHECK(gmu5->submit_action(gmu5->context, gmpanels[0].panel_id, reset_wid, BSX_LUA_UI_BUTTON, 0, 0.0f, 0, nullptr, nullptr) == 1);
        gmfake.frame(5);
        CHECK(std::fabs(gmm.damage_taken - 1.0f) < 0.01f);
        CHECK(std::fabs(gmm.stam_cost - 1.0f) < 0.01f);
        CHECK(gmm.free_fly == false);
        CHECK(gmm.no_fall == false);
        CHECK(gmhost.status()[0].error_count == 0);
        s_gm_ptr = nullptr;
    }

    // HostPause coverage for buffs/quests/require and API 8 ServerCommands capability detection.
    {
        const auto hp_dir = root / "api8_hostpause_caps";
        fs::create_directories(hp_dir / "slow_reader");
        fs::create_directories(hp_dir / "api8_implicit_cap");
        auto write_f = [](const fs::path& p, const std::string& s) {
            std::ofstream out(p, std::ios::binary | std::ios::trunc);
            out.write(s.data(), static_cast<std::streamsize>(s.size()));
        };
        write_f(hp_dir / "slow_reader" / "script.json",
                R"({"name":"SlowReader","version":"1","lua_api":8})");
        write_f(hp_dir / "slow_reader" / "helper.lua", "return 42");
        write_f(hp_dir / "slow_reader" / "main.lua", R"lua(
            local v = require("helper")
            assert(v == 42)
            bsx.on("world_ready", function()
                assert(game.buffs.has(10) == false)
                local q = game.quests.active()
                assert(#q == 0)
                bsx.log("SLOW_READER_OK")
            end)
        )lua");
        write_f(hp_dir / "api8_implicit_cap" / "script.json",
                R"({"name":"Api8Implicit","version":"1","lua_api":8,"changes":true})");
        write_f(hp_dir / "api8_implicit_cap" / "main.lua", R"lua(
            bsx.on("world_ready", function()
                game.combat.set_attack_speed_scale(1.25)
            end)
        )lua");

        Fake hpfake;
        hpfake.settings["HotReload"] = 0;
        hpfake.settings["TimeBudgetMs"] = 50;
        hpfake.settings["ServerCommands"] = 0;
        Requirements hpreq{};
        hpreq.read_active_buffs = [](void*, uint32_t, std::vector<ActiveBuffEntry>&, std::string&) {
            std::this_thread::sleep_for(std::chrono::milliseconds(60));
            return true;
        };
        hpreq.read_active_quests = [](void*, std::vector<QuestStatusEntry>&, std::string&) {
            std::this_thread::sleep_for(std::chrono::milliseconds(60));
            return true;
        };

        Host hphost(hpfake.api, hp_dir, hpreq, configured_limits(hpfake.api));
        CHECK(hphost.start());
        hpfake.frame(1);
        bsx_world_ready_event hpwr{sizeof hpwr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        hpfake.send(BSX_EVENT_WORLD_READY, &hpwr);
        hpfake.frame(2);
        CHECK(hpfake.logged("SLOW_READER_OK"));
        bool slow_ok = false;
        for (const auto& st_row : hphost.status()) {
            if (st_row.folder == "slow_reader") {
                slow_ok = (st_row.state == "on" && st_row.error_count == 0);
            }
        }
        CHECK(slow_ok);

        const auto* app2 = hphost.approval_v2_service();
        CHECK(app2 != nullptr);
        std::vector<bsx_lua_pending_approval_v2> pending(8);
        const size_t n_pend = app2->list_pending(app2->context, pending.data(), pending.size());
        bool saw_implicit_srv = false;
        for (size_t i = 0; i < n_pend && i < pending.size(); ++i) {
            if (std::string_view(pending[i].folder) == "api8_implicit_cap") {
                saw_implicit_srv = (pending[i].missing_caps_mask & BSX_LUA_CAP_SERVER_COMMANDS) != 0;
            }
        }
        CHECK(saw_implicit_srv);
    }
}
