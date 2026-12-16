// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
struct HostSnapshotFixture : ReadFixture {
    unsigned install_calls = 0, world_calls = 0, stat_calls = 0, focused_calls = 0, spawn_calls = 0;
    bool install_ok = true, world_ok = true, stat_ok = true, focused_ok = true;
    std::string install_error = "hook install failed";
    std::string world_error = "actor snapshot is stale";
    std::string stat_error = "definition row not loaded";
    std::string focused_error = "focused character unavailable";
    WorldSnapshot world;
    FocusedPlayerSnapshot focused;
    StatSnapshot stat;
    MapMarkerSnapshot marker;
    TargetSnapshot target;
    std::vector<SpawnActorRequest> spawned_requests;
    unsigned char char_table[0x60]{}, char_row[0x130]{}, char_provider[0x28]{};
    std::uintptr_t char_global = 0, char_empty = 0, char_vtable[1] = {0x9998}, char_rows[3]{}, char_holder = 0;
    char char_text[64] = "Hero_Kliff";
    HostSnapshotFixture() {
        addresses["ClientActorManager::FindActorScope"] = {0x4001, "resolved"};
        addresses["ClientActorScope::Release"] = {0x4002, "resolved"};
        addresses["ReadLockScope::Acquire"] = {0x4003, "resolved"};
        addresses["ClientActor::GetCutsceneHandle"] = {0x4004, "resolved"};
        char_global = at(char_table);
        char_holder = at(char_text);
        set(char_table, 0, at(char_vtable));
        set(char_table, 8, uint32_t(3));
        set(char_table, 0x58, at(char_rows));
        char_rows[2] = at(char_row);
        set(char_row, 8, uint32_t(77));
        set(char_row, 0, at(&char_holder));
        std::memcpy(text_pool + 24, "Kliff (Loc)", 12);
        set(char_provider, 0x18, uint32_t(24));
        set(char_row, 0x110, at(char_provider));
        addresses["CharacterInfoManager::sInstance"] = {at(&char_global), "resolved"};
        addresses["pa::CharacterInfoManager::vftable"] = {at(char_vtable), "resolved"};
        addresses["CharacterInfoManager::sEmptyRow"] = {at(&char_empty), "resolved"};

        world.sequence = 42;
        world.controlled = 0x12340000;
        world.controlled_key = 0xA0100001u;
        world.total_count = 3;
        world.truncated = true;
        world.has_controlled_dead = true;
        world.controlled_dead = false;
        world.has_cutscene = true;
        world.in_cutscene = false;
        world.cutscene_handle = 0;
        world.has_controlled_character_row = true;
        world.controlled_character_row = 77;
        world.has_controlled_character_name = true;
        world.controlled_character_name = "Hero_Kliff";
        world.has_controlled_display_name = true;
        world.controlled_display_name = "Kliff";
        world.has_controlled_faction = true;
        world.controlled_faction = 4;
        world.has_in_safe_zone = true;
        world.in_safe_zone = true;
        world.has_in_town = true;
        world.in_town = false;
        world.has_weather_mask = true;
        world.weather_mask = 2;
        world.has_active_slot = true;
        world.active_slot_key = 0x1001u;
        world.active_slot_occurrence = 2u;
        world.actors = {
            {0x12340000, 0xA0100001u, true, false, true, true, {-100.5, 25.0, 420.25}},
            {0x12350000, 0xA0100002u, false, true, true, true, {-90.0, 25.0, 400.0}},
            {0x12360000, 0xA0100003u, false, false, false, false, {0.0, 0.0, 0.0}},
        };
        world.actors[0].kind = 1;
        world.actors[0].has_yaw = true;
        world.actors[0].yaw_deg = 45.0;
        world.actors[0].has_character_row = true;
        world.actors[0].character_row = 77;
        world.actors[0].has_character_name = true;
        world.actors[0].character_name = "Hero_Kliff";
        world.actors[0].has_display_name = true;
        world.actors[0].display_name = "Kliff";
        world.actors[0].has_faction = true;
        world.actors[0].faction = 4;
        world.actors[1].kind = 2;
        world.actors[1].has_character_row = true;
        world.actors[1].character_row = 12;
        world.actors[1].has_character_name = true;
        world.actors[1].character_name = "Npc_Blacksmith";
        world.actors[1].has_display_name = true;
        world.actors[1].display_name = "Master Blacksmith";

        stat.stat_id = 0;
        stat.current = 295000;
        stat.stored = 294500;
        stat.base_max = 300000;
        stat.override_max = 15000;
        stat.max = 315000;
        stat.remainder = 123;

        focused.sequence = 42;
        focused.primary_actor = 0x12340000;
        focused.actor = 0x12340000;
        focused.key = 0xA0100001u;
        focused.character_row = 77;
        focused.has_character_name = true;
        focused.character_name = "Hero_Kliff";
        focused.has_display_name = true;
        focused.display_name = "Kliff";
        focused.position[0] = -100.5;
        focused.position[1] = 25.0;
        focused.position[2] = 420.25;
        focused.has_yaw = true;
        focused.yaw_deg = 45.0;
        focused.kind = 2;
        focused.split = false;
    }
    Requirements requirements() {
        auto r = ReadFixture::requirements();
        r.user = this;
        r.install_snapshot = [](void* p, std::string& err) -> bool {
            auto& f = *static_cast<HostSnapshotFixture*>(p);
            ++f.install_calls;
            if (!f.install_ok) { err = f.install_error; return false; }
            return true;
        };
        r.snapshot_world = [](void* p, uint32_t max_actors, WorldSnapshot& out, std::string& err) -> bool {
            auto& f = *static_cast<HostSnapshotFixture*>(p);
            ++f.world_calls;
            if (!f.world_ok) { err = f.world_error; return false; }
            out = f.world;
            if (out.actors.size() > max_actors) out.actors.resize(max_actors);
            return true;
        };
        r.snapshot_focused_player = [](void* p, FocusedPlayerSnapshot& out, std::string& err) -> bool {
            auto& f = *static_cast<HostSnapshotFixture*>(p);
            ++f.focused_calls;
            if (!f.focused_ok) { err = f.focused_error; return false; }
            out = f.focused;
            return true;
        };
        r.install_server_queue = [](void*, std::string&) -> bool { return true; };
        r.spawn_actor = [](void* p, const SpawnActorRequest& req, std::string&) -> bool {
            auto& f = *static_cast<HostSnapshotFixture*>(p);
            ++f.spawn_calls;
            f.spawned_requests.push_back(req);
            return true;
        };
        r.snapshot_stat = [](void* p, std::uintptr_t target_actor, uint32_t stat_id, StatSnapshot& out, std::string& err) -> bool {
            auto& f = *static_cast<HostSnapshotFixture*>(p);
            ++f.stat_calls;
            if (!f.stat_ok) { err = f.stat_error; return false; }
            CHECK((target_actor == 0x12340000 || target_actor == 0x12350000) && stat_id == 0);
            out = f.stat;
            return true;
        };
        r.read_map_marker = [](void* p, MapMarkerSnapshot& out, std::string&) -> bool {
            auto& f = *static_cast<HostSnapshotFixture*>(p);
            out = f.marker;
            return true;
        };
        r.read_target = [](void* p, TargetSnapshot& out, std::string&) -> bool {
            auto& f = *static_cast<HostSnapshotFixture*>(p);
            out = f.target;
            return true;
        };
        r.character_display_name_offset = [](void*, std::uintptr_t& out) -> bool {
            out = 0x110;
            return true;
        };
        r.reset_map_marker = [](void* p) {
            auto& f = *static_cast<HostSnapshotFixture*>(p);
            f.marker = {};
            f.target = {};
        };
        return r;
    }
};

void snapshot_provider_test(const fs::path& root) {
    // Default config enables read-only SnapshotProvider=1, while explicit SnapshotProvider=0 disables it.
    {
        Fake cfg_fake;
        CHECK(configured_limits(cfg_fake.api).snapshot_provider);
        cfg_fake.settings["SnapshotProvider"] = 0;
        CHECK(!configured_limits(cfg_fake.api).snapshot_provider);
        cfg_fake.settings["SnapshotProvider"] = 1;
        CHECK(configured_limits(cfg_fake.api).snapshot_provider);
    }
    {
        HostSnapshotFixture f;
        const auto dir = root / "explicit_off";
        script(dir, "snap", R"lua(
            local v, r = game.actors(8)
            assert(v == nil and r:find('not verified', 1, true))
            v, r = game.position(1)
            assert(v == nil and r:find('not verified', 1, true))
            v, r = game.stats.read(1, 0)
            assert(v == nil and r:find('not verified', 1, true))
            v, r = game.in_cutscene()
            assert(v == nil and r:find('not verified', 1, true))
            v, r = game.player_state()
            assert(v == nil and r:find('lock-free', 1, true))
        )lua", f.manifest());
        Fake fake;
        fake.settings["SnapshotProvider"] = 0;
        Host host(fake.api, dir, f.requirements(), configured_limits(fake.api));
        CHECK(host.start()); fake.frame(); on(host);
        CHECK(f.install_calls == 0 && f.world_calls == 0 && f.stat_calls == 0);
    }
    // Enabled via [Lua] SnapshotProvider=1: gated by world_ready, tracks movie/battle/reset, returns snapshots.
    {
        HostSnapshotFixture f;
        const auto dir = root / "enabled";
        script(dir, "snap", R"lua(
            step = 0
            bsx.on('frame', function(e)
                step = step + 1
                if e.frame == 1 then
                    local v, r = game.actors(32)
                    assert(v == nil and r == 'world is not ready')
                    v, r = game.player_state()
                    assert(v == nil and r == 'world is not ready')
                    bsx.log('frame1 ok')
                elseif e.frame == 2 then
                    local actors = assert(game.actors(32))
                    assert(#actors == 3 and actors.total == 3 and actors.truncated == true and actors.sequence == 42)
                    assert(actors[1].actor == 0x12340000 and actors[1].key == 0xA0100001 and actors[1].controlled == true and actors[1].dead == false)
                    assert(actors[1].kind == 'normal' and actors[1].yaw_deg == 45.0 and actors[1].distance == 0)
                    assert(actors[1].character_row == 77 and actors[1].character_name == 'Hero_Kliff' and actors[1].display_name == 'Kliff' and actors[1].faction == 4)
                    assert(actors[2].dead == true and actors[2].kind == 'child' and actors[2].character_row == 12 and actors[2].character_name == 'Npc_Blacksmith' and actors[2].display_name == 'Master Blacksmith' and actors[2].faction == nil)
                    assert(game.character_display_name(2) == 'Kliff (Loc)')
                    assert(actors[2].distance and math.abs(actors[2].distance - math.sqrt(10.5 * 10.5 + 20.25 * 20.25)) < 1e-9)
                    assert(actors[3].dead == nil and actors[3].x == nil and actors[3].kind == 'other' and actors[3].distance == nil)
                    local pos = assert(game.position(actors[1].actor))
                    assert(pos.x == -100.5 and pos.y == 25.0 and pos.z == 420.25 and pos.yaw_deg == 45.0)
                    local np, nr = game.position(actors[3].actor)
                    assert(np == nil and nr == 'actor position unavailable')
                    local mp, mr = game.position(0x9999)
                    assert(mp == nil and mr == 'actor is not in the current snapshot')
                    local st = assert(game.stats.read(actors[1].actor, 0))
                    assert(st.stat_id == 0 and st.current == 295000 and st.stored == 294500 and st.max == 315000 and st.base_max == 300000 and st.override_max == 15000 and st.remainder == 123)
                    assert(game.in_cutscene() == false)
                    local ps = assert(game.player_state())
                    assert(ps.world_ready == true and ps.in_movie == false and ps.dead == false and ps.in_cutscene == false and ps.in_battle == nil)
                    assert(ps.character_row == 77 and ps.character_name == 'Hero_Kliff' and ps.display_name == 'Kliff' and ps.faction == 4 and ps.in_safe_zone == true and ps.in_town == false and ps.weather_mask == 2)
                    assert(ps.active_slot_key == 0x1001 and ps.active_slot_occurrence == 2)
                    local mv, mr = game.world.map_marker()
                    assert(mv == nil and mr == 'no map marker set yet')
                    local tv = assert(game.world.target())
                    assert(tv.actor_key == 0 and tv.actor == nil)
                    bsx.log('frame2 ok')
                elseif e.frame == 3 then
                    assert(game.in_cutscene() == true)
                    local ps = assert(game.player_state())
                    assert(ps.in_movie == true and ps.in_cutscene == false and ps.in_battle == true)
                    local pin = assert(game.world.map_marker())
                    assert(pin.x == 123.5 and pin.y == 45.25 and pin.z == -678.0 and pin.sequence == 7 and pin.age_ms == 15)
                    local tv = assert(game.world.target())
                    assert(tv.actor_key == 0xA0100002 and tv.sequence == 4 and tv.age_ms == 22)
                    assert(tv.actor and tv.actor.display_name == 'Master Blacksmith' and tv.actor.character_name == 'Npc_Blacksmith')
                    bsx.log('frame3 ok')
                elseif e.frame == 4 then
                    assert(game.in_cutscene() == false)
                    local ps = assert(game.player_state())
                    assert(ps.in_movie == false and ps.in_battle == false)
                    bsx.log('frame4 ok')
                elseif e.frame == 5 then
                    local v, r = game.actors(8)
                    assert(v == nil and r == 'world is not ready')
                    local mv, _ = game.world.map_marker()
                    assert(mv == nil)
                    local tv, tr = game.world.target()
                    assert(tv == nil and tr == 'world is not ready')
                    bsx.log('frame5 ok')
                end
            end)
        )lua", f.manifest());
        Fake fake; fake.settings["SnapshotProvider"] = 1;
        Host host(fake.api, dir, f.requirements(), configured_limits(fake.api));
        CHECK(host.start());
        fake.frame(1); on(host); CHECK(fake.logged("frame1 ok"));
        CHECK(f.install_calls == 1 && f.world_calls == 0);

        bsx_world_ready_event ready{sizeof ready, 0};
        fake.send(BSX_EVENT_WORLD_READY, &ready);
        fake.frame(2); on(host); CHECK(fake.logged("frame2 ok"));

        bsx_movie_event movie{}; movie.struct_size = sizeof movie;
        bsx_battle_state_event battle{sizeof battle, nullptr, 1};
        f.marker = {true, 123.5f, 45.25f, -678.0f, 7, 15};
        f.target = {0xA0100002u, 4u, 22u};
        fake.send(BSX_EVENT_MOVIE, &movie);
        fake.send(BSX_EVENT_BATTLE_STATE, &battle);
        fake.frame(3); on(host); CHECK(fake.logged("frame3 ok"));

        bsx_movie_after_event movie_after{}; movie_after.struct_size = sizeof movie_after;
        bsx_battle_state_after_event battle_after{sizeof battle_after, nullptr, 0};
        fake.send(BSX_EVENT_MOVIE_AFTER, &movie_after);
        fake.send(BSX_EVENT_BATTLE_STATE_AFTER, &battle_after);
        fake.frame(4); on(host); CHECK(fake.logged("frame4 ok"));

        bsx_save_load_event load{sizeof load, 1, 108, 0};
        fake.send(BSX_EVENT_SAVE_LOAD, &load);
        fake.frame(5); on(host); CHECK(fake.logged("frame5 ok"));

        // Wrong-thread check through internal Host state access.
        fake.send(BSX_EVENT_WORLD_READY, &ready);
        CHECK(HostTestAccess::wrong_snapshot_thread(host));
    }
    // Install failure surfaces install_error cleanly without crashing.
    {
        HostSnapshotFixture f;
        f.install_ok = false;
        const auto dir = root / "install_fail";
        script(dir, "snap", R"lua(
            bsx.on('frame', function(e)
                if e.frame == 1 then
                    local v, r = game.actors(8)
                    assert(v == nil and r == 'hook install failed')
                    bsx.log('install fail ok')
                end
            end)
        )lua", f.manifest());
        Fake fake; fake.settings["SnapshotProvider"] = 1;
        Host host(fake.api, dir, f.requirements(), configured_limits(fake.api));
        CHECK(host.start());
        bsx_world_ready_event ready{sizeof ready, 0};
        fake.send(BSX_EVENT_WORLD_READY, &ready);
        fake.frame(1); on(host);
        CHECK(fake.logged("install fail ok") && fake.logged("Lua snapshot provider disabled: hook install failed"));
    }
}

void focused_player_test(const fs::path& root) {
    // The production projection is applied only to a copy, before truncation.
    {
        focus_view::CaptureBuffer v{};
        v.controlled=100; v.controlled_key=11; v.copied_count=v.total_count=1;
        v.actors[0].address=100; v.actors[0].key=11; v.actors[0].controlled=1;
        auto& fp=v.focused;
        fp.valid=1; fp.split=1; fp.primary=100; fp.actor=200; fp.key=22; fp.char_row=3; fp.kind=2;
        fp.position[0]=0.2; fp.position[1]=12.5; fp.position[2]=-44;
        fp.detail.address=200; fp.detail.key=22; fp.detail.char_row=3; fp.detail.has_char_row=1;
        auto view=v;
        CHECK(focus_view::select(view));
        CHECK(view.copied_count==2 && view.controlled==200 && view.actors[0].position[0]==0.2);
        CHECK(view.actors[0].controlled && !view.actors[1].controlled && view.actors[1].address==100);
        CHECK(v.actors[0].controlled && v.actors[0].address==100);
        view=v; view.actors[1]=fp.detail; view.copied_count=2;
        CHECK(focus_view::select(view) && view.copied_count==2 && view.actors[0].key==22);
        view=v; view.copied_count=256;
        CHECK(focus_view::select(view) && view.copied_count==256 && view.actors[0].controlled);
        view=v; view.focused.detail.char_row=0; CHECK(!focus_view::select(view));
        view=v; view.actors[0].key=22; CHECK(!focus_view::select(view));
        view=v; view.focused.primary=101; CHECK(!focus_view::select(view));
        view=v; view.focused.key=11; view.focused.actor=100; view.focused.split=0;
        view.focused.detail.key=11; view.focused.detail.address=100; CHECK(focus_view::select(view));
        CHECK(view.copied_count==1 && view.controlled_key==11);
    }
    // A real Lua VM sees a coherent split snapshot through the standard player APIs.
    {
        HostSnapshotFixture f;
        // Primary child actor (Kliff) remains at X=715 in the legacy snapshot.
        f.world.actors[0].position[0] = 715.0;
        f.world.actors[0].position[1] = 10.0;
        f.world.actors[0].position[2] = -300.0;
        f.world.controlled_character_row = 77;
        f.world.controlled_character_name = "Hero_Kliff";
        // Focused character (Damiane) is at Stoneward port X=0.2.
        f.focused.sequence = 100;
        f.focused.primary_actor = 0x12340000;
        f.focused.actor = 0x56780000;
        f.focused.key = 0xD20001u;
        f.focused.character_row = 201;
        f.focused.has_character_name = true;
        f.focused.character_name = "Hero_Damiane";
        f.focused.has_display_name = true;
        f.focused.display_name = "Damiane";
        f.focused.position[0] = 0.2;
        f.focused.position[1] = 12.5;
        f.focused.position[2] = -44.0;
        f.focused.has_yaw = true;
        f.focused.yaw_deg = 135.0;
        f.focused.kind = 1;
        f.focused.split = true;

        const auto dir = root / "damiane_split";
        script(dir, "focused", R"lua(
            bsx.on('frame', function(e)
                if e.frame == 1 then
                    local fp, err = game.focused_player()
                    assert(fp == nil and err == 'world is not ready', tostring(err))
                    assert(game.player_state() == nil and game.player_position() == nil and game.actors(1) == nil)
                    bsx.log('f1_not_ready')
                elseif e.frame == 2 then
                    local bad, berr = game.focused_player(1)
                    assert(bad == nil and berr:find('no arguments', 1, true))
                    local fp, err = game.focused_player()
                    assert(fp, err)
                    assert(fp.key == 0xD20001 and fp.character_row == 201)
                    assert(fp.character_name == 'Hero_Damiane' and fp.display_name == 'Damiane')
                    assert(fp.kind == 'normal' and fp.split == true)
                    assert(fp.sequence == 100 and fp.generation == '7')
                    assert(fp.actor == nil and fp.primary_actor == nil and fp.user == nil)
                    assert(math.abs(fp.position.x - 0.2) < 1e-9 and fp.position.y == 12.5 and fp.position.z == -44.0 and fp.position.yaw_deg == 135.0)
                    -- Mutating the returned copy must not affect later reads.
                    fp.position.x = 9999
                    fp.character_row = 1
                    local fp2 = assert(game.focused_player())
                    assert(math.abs(fp2.position.x - 0.2) < 1e-9 and fp2.character_row == 201)
                    local ps = assert(game.player_state())
                    assert(ps.character_row == fp2.character_row and ps.character_name == 'Hero_Damiane')
                    assert(ps.split and ps.key == fp2.key and ps.active_slot_key == nil and ps.in_town == nil)
                    local pos = assert(game.player_position())
                    assert(pos.x == fp2.position.x and pos.y == fp2.position.y and pos.z == fp2.position.z)
                    assert(pos.yaw_deg == 135 and pos.x ~= 715)
                    local one = assert(game.actors(1))
                    assert(#one == 1 and one[1].key == ps.key and one[1].x == pos.x and one[1].controlled)
                    local actors = assert(game.actors(8))
                    assert(actors[1].distance == 0 and actors[2].x == 715 and not actors[2].controlled)
                    assert(actors[2].distance > 700)
                    bsx.log('f2_damiane_ok')
                elseif e.frame == 3 then
                    -- Missing optional character names still succeeds with key, row, position.
                    local fp = assert(game.focused_player())
                    assert(fp.key == 0xD20001 and fp.character_row == 201)
                    assert(fp.character_name == nil and fp.display_name == nil)
                    assert(math.abs(fp.position.x - 0.2) < 1e-9)
                    bsx.log('f3_no_names_ok')
                elseif e.frame == 4 then
                    -- Unverified/mismatched/changed observation refuses cleanly without falling back to Kliff.
                    local fp, err = game.focused_player()
                    assert(fp == nil and err == 'focused character changed during read', tostring(err))
                    assert(game.player_state() == nil and game.player_position() == nil and game.actors(1) == nil)
                    bsx.log('f4_mismatch_refused')
                elseif e.frame == 5 then
                    -- Non-finite coordinate is rejected.
                    local fp, err = game.focused_player()
                    assert(fp == nil and err:find('non-finite', 1, true), tostring(err))
                    assert(game.player_state() == nil and game.player_position() == nil and game.actors(1) == nil)
                    bsx.log('f5_nan_refused')
                elseif e.frame == 6 then
                    -- After LOAD_REQUEST, focused_player refuses until WORLD_READY returns.
                    local fp, err = game.focused_player()
                    assert(fp == nil and err == 'world is not ready', tostring(err))
                    assert(game.player_state() == nil and game.player_position() == nil and game.actors(1) == nil)
                    bsx.log('f6_loading_refused')
                end
            end)
        )lua", f.manifest());

        Fake fake; fake.settings["SnapshotProvider"] = 1;
        auto bindings=f.requirements();
        bindings.snapshot_lua_world=[](void* context,uint32_t cap,bool,WorldSnapshot& out,std::string& why) {
            auto& fixture=*static_cast<HostSnapshotFixture*>(context);
            const auto& fp=fixture.focused;
            if (!fixture.focused_ok || !std::isfinite(fp.position[0])) { why="focus changed"; return false; }
            out={};
            out.sequence=fp.sequence; out.controlled=fp.actor; out.controlled_key=fp.key;
            out.focus_split=fp.split; out.has_controlled_character_row=true; out.controlled_character_row=fp.character_row;
            out.has_controlled_character_name=fp.has_character_name; out.controlled_character_name=fp.character_name;
            SnapshotActor a{};
            a.address=fp.actor; a.key=fp.key; a.controlled=true; a.has_position=true; a.has_yaw=true; a.yaw_deg=fp.yaw_deg;
            std::copy_n(fp.position,3,a.position);
            out.actors.push_back(a);
            if (cap>1) { auto primary=fixture.world.actors.front(); primary.controlled=false; out.actors.push_back(primary); }
            return true;
        };
        Host host(fake.api, dir, bindings, configured_limits(fake.api));
        CHECK(host.start());
        fake.frame(1); on(host); CHECK(fake.logged("f1_not_ready"));

        bsx_world_ready_event ready{sizeof ready, 7, reinterpret_cast<void*>(0x56780000), 3, 1};
        fake.send(BSX_EVENT_WORLD_READY, &ready);
        fake.frame(2); on(host); CHECK(fake.logged("f2_damiane_ok"));
        CHECK(HostTestAccess::wrong_focused_thread(host));

        f.focused.has_character_name = false;
        f.focused.character_name.clear();
        f.focused.has_display_name = false;
        f.focused.display_name.clear();
        fake.frame(3); on(host); CHECK(fake.logged("f3_no_names_ok"));

        f.focused_ok = false;
        f.focused_error = "focused character changed during read";
        fake.frame(4); on(host); CHECK(fake.logged("f4_mismatch_refused"));

        f.focused_ok = true;
        f.focused.position[0] = std::numeric_limits<double>::quiet_NaN();
        fake.frame(5); on(host); CHECK(fake.logged("f5_nan_refused"));
        f.focused.position[0] = 0.2;

        bsx_load_request_event load_req{sizeof load_req, reinterpret_cast<void*>(0x400), 3, 2};
        fake.send(BSX_EVENT_LOAD_REQUEST, &load_req);
        fake.frame(6); on(host); CHECK(fake.logged("f6_loading_refused"));
    }

    // 2. SnapshotProvider=0, non-exact build, and Lua API 2 refusal checks.
    {
        HostSnapshotFixture f;
        const auto dir = root / "snap_off";
        script(dir, "off", R"lua(
            local fp, err = game.focused_player()
            assert(fp == nil and err:find('SnapshotProvider=1', 1, true), tostring(err))
            bsx.log('snap_off_ok')
        )lua", f.manifest());
        Fake fake; fake.settings["SnapshotProvider"] = 0;
        Host host(fake.api, dir, f.requirements(), configured_limits(fake.api));
        CHECK(host.start()); fake.frame(1); on(host); CHECK(fake.logged("snap_off_ok"));
        CHECK(f.focused_calls == 0);
    }
    {
        HostSnapshotFixture f;
        f.build = 0;
        const auto dir = root / "non_exact";
        script(dir, "non_exact", R"lua(
            local fp, err = game.focused_player()
            assert(fp == nil and err:find('exact checked', 1, true), tostring(err))
            bsx.log('non_exact_ok')
        )lua", f.manifest());
        Fake fake; fake.settings["SnapshotProvider"] = 1;
        Host host(fake.api, dir, f.requirements(), configured_limits(fake.api));
        CHECK(host.start());
        bsx_world_ready_event ready{sizeof ready, 1, nullptr, 3, 1};
        fake.send(BSX_EVENT_WORLD_READY, &ready);
        fake.frame(1); on(host); CHECK(fake.logged("non_exact_ok"));
    }
    {
        HostSnapshotFixture f;
        const auto dir = root / "api2";
        script(dir, "api2", "assert(game.focused_player == nil); bsx.log('api2_ok')",
               R"({"name":"Api2","version":"1","lua_api":2})");
        Fake fake;
        Host host(fake.api, dir, f.requirements(), configured_limits(fake.api));
        CHECK(host.start()); fake.frame(1); on(host); CHECK(fake.logged("api2_ok"));
    }
}

void character_changed_test(const fs::path& root) {
    // End-to-end character switching: baseline stability, cached snapshot dedup,
    // Kliff -> Damiane -> Oongka -> Kliff (seamless and non-save LOAD_REQUEST),
    // rapid reversal, same-character respawn, reused key, visibility loss,
    // save load / title reset, spawn-request path after split non-save WORLD_READY,
    // and coexistence with legacy player_state/actors scripts.
    {
        HostSnapshotFixture f;
        auto set_char = [&](uint64_t seq, uint32_t key, uint16_t row,
                            const char* cname, const char* dname,
                            uint8_t kind, bool split, double x) {
            f.focused_ok = true;
            f.focused.sequence = seq;
            f.focused.key = key;
            f.focused.character_row = row;
            f.focused.has_character_name = cname != nullptr;
            f.focused.character_name = cname ? cname : "";
            f.focused.has_display_name = dname != nullptr;
            f.focused.display_name = dname ? dname : "";
            f.focused.kind = kind;
            f.focused.split = split;
            f.focused.position[0] = x;
            f.focused.position[1] = 10.0;
            f.focused.position[2] = -20.0;
        };
        set_char(1, 0x101u, 101, "Hero_Kliff", "Kliff", 2, false, 715.0);

        const auto dir = root / "cycle";
        const std::string quest_manifest =
            R"({"name":"FinnQuest","version":"1","lua_api":9,"changes":true,"uses":["snapshots","server_commands"]})";
        script(dir, "finn", R"lua(
            local order = {}
            local changes = {}
            local evaluated = {}
            local spawns = 0

            local function evaluate_quest(gen, fp)
                local tag = tostring(gen) .. ':' .. tostring(fp.character_row)
                if evaluated[tag] then return end
                evaluated[tag] = true
                if fp.character_row == 301 and math.abs(fp.position.x - 50.5) < 0.1 then
                    local ok, err = game.world.spawn_actor(6041, {
                        x = fp.position.x, y = fp.position.y, z = fp.position.z
                    })
                    assert(ok, tostring(err))
                    spawns = spawns + 1
                end
            end

            bsx.on('world_ready', function(e)
                order[#order + 1] = 'wr:' .. tostring(e.generation) .. ':' .. tostring(e.follows_save)
                local fp = game.focused_player()
                if fp then evaluate_quest(e.generation, fp) end
            end)

            bsx.on('character_changed', function(e)
                assert(e.actor == nil and e.previous.actor == nil and e.current.actor == nil)
                local fp = assert(game.focused_player())
                assert(fp.character_row == e.character_row and fp.key == e.key)
                order[#order + 1] = 'cc:' .. tostring(e.previous_character_row) .. '->' .. tostring(e.character_row) .. ':' .. tostring(e.follows_load)
                changes[#changes + 1] = e
                evaluate_quest(e.generation, fp)
                bsx.log(string.format('cc %d->%d key=%d->%d load=%s gen=%s x=%.1f',
                    e.previous_character_row, e.character_row, e.previous_key, e.key,
                    tostring(e.follows_load), e.generation, fp.position.x))
            end)

            bsx.on('frame', function(e)
                if e.frame == 100 then
                    assert(#changes == 4, 'expected 4 changes, got ' .. tostring(#changes))
                    assert(changes[1].previous.character_name == 'Hero_Kliff' and changes[1].current.character_name == 'Hero_Damiane' and changes[1].follows_load == false)
                    assert(changes[2].previous.character_name == 'Hero_Damiane' and changes[2].current.character_name == 'Hero_Oongka' and changes[2].follows_load == true and changes[2].generation == '12')
                    assert(changes[3].previous.character_name == 'Hero_Oongka' and changes[3].current.character_name == 'Hero_Kliff' and changes[3].follows_load == true)
                    assert(changes[4].previous_key == 0x999 and changes[4].key == 0x999 and changes[4].previous_character_row == 101 and changes[4].character_row == 201)
                    assert(spawns == 1, 'expected exactly 1 deduped spawn, got ' .. tostring(spawns))
                    -- Verify world_ready preceded character_changed on gen 12.
                    local wr12, cc12 = 0, 0
                    for i, v in ipairs(order) do
                        if v == 'wr:12:false' then wr12 = i end
                        if v == 'cc:201->301:true' then cc12 = i end
                    end
                    assert(wr12 > 0 and cc12 > wr12, 'world_ready must precede character_changed')
                    bsx.log('cycle_verified')
                elseif e.frame == 9 then
                    local ok_sp, err_sp = game.world.spawn_actor(6041)
                    assert(ok_sp == nil and err_sp == 'world is not ready', tostring(err_sp))
                    bsx.log('spawn_blocked_during_load')
                end
            end)
        )lua", quest_manifest);

        // Coexisting legacy script (Resume Anywhere / Crimson Frame pattern) using player_state & actors.
        script(dir, "legacy", R"lua(
            bsx.on('frame', function(e)
                if e.frame == 100 then
                    local ps = assert(game.player_state())
                    assert(ps.character_row == 77 and ps.character_name == 'Hero_Kliff')
                    bsx.log('legacy_coexist_ok')
                end
            end)
        )lua", f.manifest());

        const auto finn_snap = Directory(dir / "finn").changes_snapshot();
        const auto finn_sha = changes_fingerprint(finn_snap);

        Fake fake;
        fake.settings["SnapshotProvider"] = 1;
        fake.settings["ServerCommands"] = 1;
        fake.settings["Changes/finn"] = 1;
        fake.strings["Changes.SHA256/finn"] = finn_sha;
        Host host(fake.api, dir, f.requirements(), configured_limits(fake.api));
        CHECK(host.start());

        // Initial save load (Kliff): 2 distinct frames/sequences establish baseline with ZERO spurious event.
        bsx_world_ready_event wr1{sizeof wr1, 10, reinterpret_cast<void*>(0x12340000), 3, 1};
        fake.send(BSX_EVENT_WORLD_READY, &wr1);
        fake.frame(1); on(host, 2);
        set_char(2, 0x101u, 101, "Hero_Kliff", "Kliff", 2, false, 715.0);
        fake.frame(2); on(host, 2);
        CHECK(!fake.logged("cc "));

        // Seamless switch Kliff -> Damiane:
        // Frame 3 (seq 3): first Damiane observation -> not confirmed yet.
        set_char(3, 0x201u, 201, "Hero_Damiane", "Damiane", 1, true, 0.2);
        fake.frame(3); on(host, 2);
        CHECK(!fake.logged("cc "));
        // Frame 4 (SAME seq 3 cached snapshot!): counts only once -> still NOT confirmed!
        fake.frame(4); on(host, 2);
        CHECK(!fake.logged("cc "));
        // Frame 5 (distinct seq 4): second independent observation -> confirmed!
        set_char(4, 0x201u, 201, "Hero_Damiane", "Damiane", 1, true, 0.2);
        fake.frame(5); on(host, 2);
        CHECK(fake.logged("cc 101->201 key=257->513 load=false gen=10 x=0.2"));

        // Rapid reversal (Damiane -> Oongka for 1 frame -> back to Damiane): ZERO event.
        set_char(5, 0x301u, 301, "Hero_Oongka", "Oongka", 1, true, 50.5);
        fake.frame(6); on(host, 2);
        set_char(6, 0x201u, 201, "Hero_Damiane", "Damiane", 1, true, 0.2);
        fake.frame(7); on(host, 2);
        CHECK(!fake.logged("cc 201->301"));

        // Temporary visibility loss / mount possession refusal while Damiane: keeps baseline, no event.
        f.focused_ok = false; f.focused_error = "focused character equipment component unavailable";
        fake.frame(8); on(host, 2);

        // Non-save LOAD_REQUEST switch Damiane -> Oongka (gen 12).
        bsx_load_request_event lr1{sizeof lr1, reinterpret_cast<void*>(0x400), 3, 2};
        fake.send(BSX_EVENT_LOAD_REQUEST, &lr1);
        fake.frame(9); on(host, 2);
        CHECK(fake.logged("spawn_blocked_during_load"));

        // Split-actor non-save WORLD_READY restores Host usability & spawn_actor, then confirms Oongka.
        set_char(7, 0x301u, 301, "Hero_Oongka", "Oongka", 1, true, 50.5);
        bsx_world_ready_event wr12{sizeof wr12, 12, reinterpret_cast<void*>(0x56790000), 3, 0};
        fake.send(BSX_EVENT_WORLD_READY, &wr12);
        fake.frame(10); on(host, 2);
        CHECK(!fake.logged("cc 201->301")); // 1st Oongka obs only
        set_char(8, 0x301u, 301, "Hero_Oongka", "Oongka", 1, true, 50.5);
        fake.frame(11); on(host, 2);
        CHECK(fake.logged("cc 201->301 key=513->769 load=true gen=12 x=50.5"));
        CHECK(f.spawn_calls == 1);

        // Same-character fast travel (Oongka key 0x301 -> 0x399, SAME row 301): ZERO character_changed!
        fake.send(BSX_EVENT_LOAD_REQUEST, &lr1);
        fake.frame(12); on(host, 2);
        set_char(9, 0x399u, 301, "Hero_Oongka", "Oongka", 1, true, 60.0);
        bsx_world_ready_event wr13{sizeof wr13, 13, reinterpret_cast<void*>(0x56790001), 3, 0};
        fake.send(BSX_EVENT_WORLD_READY, &wr13);
        fake.frame(13); on(host, 2);
        set_char(10, 0x399u, 301, "Hero_Oongka", "Oongka", 1, true, 60.0);
        fake.frame(14); on(host, 2);
        CHECK(!fake.logged("cc 301->301"));

        // Non-save switch Oongka -> Kliff (row 101, new key 0x999).
        fake.send(BSX_EVENT_LOAD_REQUEST, &lr1);
        fake.frame(15); on(host, 2);
        set_char(11, 0x999u, 101, "Hero_Kliff", "Kliff", 2, false, 715.0);
        bsx_world_ready_event wr14{sizeof wr14, 14, reinterpret_cast<void*>(0x12340000), 3, 0};
        fake.send(BSX_EVENT_WORLD_READY, &wr14);
        fake.frame(16); on(host, 2);
        set_char(12, 0x999u, 101, "Hero_Kliff", "Kliff", 2, false, 715.0);
        fake.frame(17); on(host, 2);
        CHECK(fake.logged("cc 301->101 key=921->2457 load=true gen=14 x=715.0"));

        // Reused key 0x999 with DIFFERENT character_row (Kliff 101 -> Damiane 201): emits change!
        set_char(13, 0x999u, 201, "Hero_Damiane", "Damiane", 1, true, 0.2);
        fake.frame(18); on(host, 2);
        set_char(14, 0x999u, 201, "Hero_Damiane", "Damiane", 1, true, 0.2);
        fake.frame(19); on(host, 2);
        CHECK(fake.logged("cc 101->201 key=2457->2457 load=false gen=14 x=0.2"));

        // Save load (SAVE_LOAD + WORLD_READY follows_save=1) to Kliff: resets baseline, NO spurious event!
        bsx_save_load_event sl{sizeof sl, 1, 107, 0};
        fake.send(BSX_EVENT_SAVE_LOAD, &sl);
        fake.frame(20); on(host, 2);
        set_char(15, 0x105u, 101, "Hero_Kliff", "Kliff", 2, false, 715.0);
        bsx_world_ready_event wr15{sizeof wr15, 15, reinterpret_cast<void*>(0x12340000), 3, 1};
        fake.send(BSX_EVENT_WORLD_READY, &wr15);
        fake.frame(21); on(host, 2);
        set_char(16, 0x105u, 101, "Hero_Kliff", "Kliff", 2, false, 715.0);
        fake.frame(22); on(host, 2);

        // Title return + load into Oongka (away from quest target): resets baseline, NO spurious event!
        bsx_title_screen_event ts{sizeof ts, nullptr};
        fake.send(BSX_EVENT_TITLE_SCREEN, &ts);
        fake.frame(23); on(host, 2);
        set_char(17, 0x305u, 301, "Hero_Oongka", "Oongka", 1, true, 90.0);
        bsx_world_ready_event wr16{sizeof wr16, 16, reinterpret_cast<void*>(0x56790000), 3, 0};
        fake.send(BSX_EVENT_WORLD_READY, &wr16);
        fake.frame(24); on(host, 2);
        set_char(18, 0x305u, 301, "Hero_Oongka", "Oongka", 1, true, 90.0);
        fake.frame(25); on(host, 2);

        fake.frame(100); on(host, 2);
        CHECK(fake.logged("cycle_verified") && fake.logged("legacy_coexist_ok"));
    }

    // Lua API 3 refuses character_changed; script reload establishes clean baseline with no spurious event.
    {
        HostSnapshotFixture f;
        const auto dir = root / "api3_refuse";
        script(dir, "old3", R"lua(
            local ok, err = pcall(bsx.on, 'character_changed', function() end)
            assert(not ok and err:find('requires Lua API 4', 1, true), tostring(err))
            bsx.log('api3_refused_ok')
        )lua", R"({"name":"Old3","version":"1","lua_api":3})");
        Fake fake;
        Host host(fake.api, dir, f.requirements(), configured_limits(fake.api));
        CHECK(host.start()); fake.frame(1); on(host); CHECK(fake.logged("api3_refused_ok"));
    }
    {
        HostSnapshotFixture f;
        const auto dir = root / "reload_baseline";
        script(dir, "watch", R"lua(
            bsx.on('character_changed', function() bsx.log('unexpected_change') end)
            bsx.log('loaded_v1')
        )lua", R"({"name":"Watch","version":"1","lua_api":4,"uses":["snapshots"]})");
        Fake fake; fake.settings["SnapshotProvider"] = 1;
        Host host(fake.api, dir, f.requirements(), configured_limits(fake.api));
        CHECK(host.start());
        bsx_world_ready_event wr{sizeof wr, 1, nullptr, 3, 1};
        fake.send(BSX_EVENT_WORLD_READY, &wr);
        f.focused.sequence = 1; fake.frame(1); on(host);
        f.focused.sequence = 2; fake.frame(2); on(host);
        // Hot reload while world is ready must not emit a spurious initial change.
        script(dir, "watch", R"lua(
            bsx.on('character_changed', function() bsx.log('unexpected_change') end)
            bsx.log('loaded_v2')
        )lua", R"({"name":"Watch","version":"1","lua_api":4,"uses":["snapshots"]})");
        HostTestAccess::settle(host, "watch");
        f.focused.sequence = 3; fake.frame(3); on(host);
        f.focused.sequence = 4; fake.frame(4); on(host);
        CHECK(fake.logged("loaded_v2") && !fake.logged("unexpected_change"));
    }
}
