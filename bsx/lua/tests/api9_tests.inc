#include "blood_physics_runtime.hpp"
#include "server_commands.hpp"

void arena_lifecycle_tests() {
    using namespace server_commands;
    Spawns<SpawnedActorInfo, SpawnedPropInfo> live;
    auto has = [&](uint64_t owner, bool actors) { return live.has_owner(owner, actors); };
    SpawnedActorInfo actor{};
    actor.actor_key = 11;
    actor.summon_id = 20;
    actor.spawn_owner = 1;
    actor.pacified = true;
    live.set_pacified(99, true); // Independent of the arena.
    live.remember(live.actors, actor);
    CHECK(live.pacified(11));
    auto other = actor;
    other.spawn_owner = 2;
    other.pacified = false;
    live.remember(live.actors, other);
    CHECK(!live.pacified(11) && !has(1, true) && has(2, true));

    // Both actor keys and summon IDs are recyclable, even across spawn kinds.
    live.set_pacified(11, true);
    SpawnedPropInfo prop{};
    prop.actor_key = 12;
    prop.summon_id = 20;
    prop.spawn_owner = 3;
    live.remember(live.props, prop);
    CHECK(!live.pacified(11) && live.actors.empty());
    actor.summon_id = 21;
    live.remember(live.actors, actor);
    other.summon_id = 22;
    live.remember(live.actors, other);
    CHECK(!live.pacified(11) && !has(1, true));
    live.set_pacified(11, true);
    CHECK(live.retire(live.actors, SpawnTarget{1}).empty() && live.pacified(11));
    // Logout may fail because the actor already vanished. Its key is released first.
    CHECK(live.retire(live.actors, SpawnTarget{2}).size() == 1 && !live.pacified(11));
    CHECK(live.pacified(99));
    live.set_pacified(99, false);
    CHECK(!live.active());

    Queue queue;
    Command create{}, clear{}, out{};
    create.kind = CmdKind::SpawnActor;
    clear.kind = CmdKind::DespawnActor;
    create.spawn.owner = clear.spawn.owner = 1;
    CHECK(queue.push(create, has) && queue.pop(out));
    // The server dequeued the create but has not yet published its record.
    for (uint32_t i = 0; i < max_queued_commands; ++i) CHECK(queue.push(Command{}, has));
    CHECK(!queue.push(Command{}, has));
    CHECK(queue.push(clear, has) && queue.push(clear, has));
    CHECK(queue.size() == max_queued_commands + 1);
    live.remember(live.actors, actor);
    CHECK(queue.pop(out) && out.kind == clear.kind && out.spawn.owner == 1);
    CHECK(live.retire(live.actors, out.spawn).size() == 1);
    CHECK(queue.push(clear, has) && queue.size() == max_queued_commands);
    live.remember(live.actors, actor);
    CHECK(queue.push(clear, has) && queue.size() == max_queued_commands + 1);
    queue.reset();
    live.reset();
    CHECK(!queue.pop(out) && !live.active() && live.actors.empty() && live.props.empty());

    // Wrap the ring, then cancel only the old owner's pending creates.
    CHECK(queue.push(Command{}, has) && queue.pop(out));
    for (uint32_t i = 0; i < max_queued_commands; ++i) {
        create.spawn.owner = i % 2 + 1;
        create.stat_id = i;
        CHECK(queue.push(create, has));
    }
    CHECK(queue.push(clear, has));
    for (uint32_t i = 1; i < max_queued_commands; i += 2)
        CHECK(queue.pop(out) && out.spawn.owner == 2 && out.stat_id == i);
    CHECK(queue.pop(out) && out.kind == clear.kind && out.spawn.owner == 1 && !queue.size());
}

void api9_tests(const fs::path& root) {
    arena_lifecycle_tests();
    {
        using blood_physics_runtime::detail::flinch_bone_impulse;
        using blood_physics_runtime::detail::sprint_target_allowed;
        const auto aggro = [](uint32_t actor, uint32_t target) { return actor == 42 && target == 7; };
        CHECK(sprint_target_allowed(0, 42, 7, aggro));
        CHECK(!sprint_target_allowed(0, 43, 7, aggro));
        CHECK(!sprint_target_allowed(0, 42, 7, nullptr));
        CHECK(sprint_target_allowed(1, 43, 7, nullptr));
        CHECK(!sprint_target_allowed(1, 7, 7, aggro));
        CHECK(!sprint_target_allowed(1, 42, 0, aggro));

        // Check the full API range, including the formerly flat 12..15 UI range.
        CHECK(flinch_bone_impulse(0.0f, 35.0f) == 0.0f);
        CHECK(flinch_bone_impulse(7.5f, 35.0f) == 7.5f);
        float chest = 0.0f, head = 0.0f;
        for (int step = 1; step <= 250; ++step) {
            const float impulse = static_cast<float>(step) / 10.0f;
            const float mag = std::sqrt(impulse * impulse * (1.0f + 0.15f * 0.15f));
            const float next_chest = flinch_bone_impulse(mag * 3.0f, 35.0f);
            const float next_head = flinch_bone_impulse(mag * 1.5f, 18.0f);
            CHECK(next_chest > chest && next_chest <= 35.0f);
            CHECK(next_head > head && next_head <= 18.0f);
            chest = next_chest;
            head = next_head;
        }
    }

    // 1. lua_api: 8 rejects API-9 functions on game.camera and game.input.
    const auto v8_dir = root / "v8_gate";
    script(v8_dir, "v8_gate", R"lua(
        assert(game.camera.rig == nil)
        assert(game.camera.set_rig == nil)
        assert(game.camera.distance_scale == nil)
        assert(game.input.gamepad_camera == nil)
        assert(game.input.set_gamepad_camera == nil)
        assert(game.ui.letterbox == nil)
        assert(game.ui.set_letterbox == nil)
        assert(game.ui.hud_elements == nil)
        assert(game.ui.set_hud_element == nil)
        assert(game.ui.add_class == nil)
        assert(game.ui.set_float_property == nil)
        assert(game.ui.clear_hud_overrides == nil)
        assert(game.blood == nil)
        assert(game.physics == nil)
        assert(game.world.spawn_actor == nil)
        assert(game.world.despawn_actor == nil)
        assert(game.world.clear_spawned_actors == nil)
        assert(game.world.spawned_actors == nil)
        assert(game.world.set_actor_pacified == nil)
        assert(game.world.pacify_enemies == nil)
        assert(game.world.set_pacify_enemies == nil)
        assert(game.world.spawn_prop == nil)
        assert(game.world.despawn_prop == nil)
        assert(game.world.clear_spawned_props == nil)
        assert(game.world.spawned_props == nil)
        assert(game.world.list_destructible_props == nil)
        bsx.log("v8_gate_ok")
    )lua", R"({"name":"V8Gate","version":"1.0.0","lua_api":8,"changes":true,"uses":["camera","server_commands"]})");
    {
        Fake fake;
        fake.settings["HotReload"] = 0;
        const auto snap = Directory(v8_dir / "v8_gate").changes_snapshot();
        fake.settings["Changes/v8_gate"] = 1;
        fake.strings["Changes.SHA256/v8_gate"] = changes_fingerprint(snap);
        fake.settings["ServerCommands"] = 1;
        Requirements req{};
        req.exact_build = [](void*) -> uint32_t { return 3850u; };
        Host host(fake.api, v8_dir, req, configured_limits(fake.api));
        CHECK(host.start());
        fake.send(BSX_EVENT_PLUGINS_LOADED);
        fake.frame(1);
        on(host, 1);
        CHECK(fake.logged("v8_gate_ok"));
    }

    // 2. lua_api: 9 Phase 1 camera rig, gamepad camera, composable hooks, tweaks.json v6, and unload revert.
    const auto v9_dir = root / "v9_phase1";
    script(v9_dir, "v9_p1", R"lua(
        local hook_dist, hook_turn, hook_pad
        bsx.on('world_ready', function()
            -- Verify initial values loaded from tweaks.json v6 structured blocks
            assert(math.abs(game.camera.distance_scale() - 1.35) < 0.01)
            local off = game.camera.offset()
            assert(math.abs(off.x - 0.25) < 0.01 and math.abs(off.y - 0.1) < 0.01 and math.abs(off.z + 0.2) < 0.01)
            local rig0 = game.camera.rig()
            assert(rig0.auto_follow == nil and rig0.camera_shake == false)
            local gp0 = game.input.gamepad_camera()
            assert(math.abs(gp0.sensitivity_x - 1.6) < 0.01 and math.abs(gp0.sensitivity_y - 1.4) < 0.01)
            assert(math.abs(gp0.inner_deadzone - 0.06) < 0.01 and math.abs(gp0.outer_deadzone - 0.08) < 0.01)
            assert(math.abs(gp0.curve - 0.75) < 0.01)

            -- Runtime overrides
            assert(game.camera.set_distance_scale(1.5))
            assert(math.abs(game.camera.distance_scale() - 1.5) < 0.01)
            assert(game.camera.set_offset(0.3, 0.15, -0.4))
            local off2 = game.camera.offset()
            assert(math.abs(off2.x - 0.3) < 0.01 and math.abs(off2.y - 0.15) < 0.01 and math.abs(off2.z + 0.4) < 0.01)
            assert(game.camera.set_turn_speed(1.8, 1.5))
            local ts = game.camera.turn_speed()
            assert(math.abs(ts.yaw - 1.8) < 0.01 and math.abs(ts.pitch - 1.5) < 0.01)
            assert(game.camera.set_rig({
                input_damping = 0.05,
                pivot_smoothing = 12.0,
                sway_scale = 0.3,
                pitch_zoom = false,
                camera_shake = true,
            }))
            local rig1 = game.camera.rig()
            assert(rig1.has_input_damping and math.abs(rig1.input_damping - 0.05) < 0.01)
            assert(rig1.has_pivot_smoothing and math.abs(rig1.pivot_smoothing - 12.0) < 0.01)
            assert(math.abs(rig1.sway_scale - 0.3) < 0.01 and rig1.auto_follow == nil and rig1.pitch_zoom == false)

            assert(game.input.set_gamepad_camera({
                sensitivity = 2.1,
                inner_deadzone = 0.04,
                outer_deadzone = 0.05,
                curve = 0.65,
            }))
            local gp1 = game.input.gamepad_camera()
            assert(math.abs(gp1.sensitivity_x - 2.1) < 0.01 and math.abs(gp1.sensitivity_y - 2.1) < 0.01)
            assert(math.abs(gp1.inner_deadzone - 0.04) < 0.01 and math.abs(gp1.curve - 0.65) < 0.01)

            -- Composable hooks
            hook_dist = game.hooks.add('on_camera_distance', { mult = 1.2 })
            hook_turn = game.hooks.add('on_camera_turn_speed', { mult = 1.25 })
            hook_pad = game.hooks.add('on_gamepad_sensitivity', { mult = 1.3 })
            assert(hook_dist and hook_turn and hook_pad)

            -- Explicit reset_rig and reset_gamepad_camera
            assert(game.camera.reset_rig())
            assert(game.input.reset_gamepad_camera())
            local rig2 = game.camera.rig()
            assert(math.abs(rig2.distance_scale - 1.0) < 0.01 and rig2.pitch_zoom == true and rig2.camera_shake == true)
            local gp2 = game.input.gamepad_camera()
            assert(math.abs(gp2.sensitivity_x - 1.0) < 0.01 and math.abs(gp2.curve - 1.0) < 0.01)

            -- Re-apply so unload test checks host auto-revert
            assert(game.camera.set_distance_scale(1.65))
            assert(game.input.set_gamepad_camera({ sensitivity_x = 1.9, inner_deadzone = 0.05 }))
            bsx.log('api9_phase1_ok')

            -- Phase 2 native HUD tests: initial tweaks.json v6 values
            assert(game.ui.minimap_icon_scale == nil)
            assert(game.ui.set_minimap_icon_scale == nil)
            assert(game.ui.minimap_transition_time == nil)
            assert(game.ui.set_minimap_transition_time == nil)
            local bad_mm_hook, bad_mm_err = game.hooks.add('on_minimap_icon_scale', { mult = 1.15 })
            assert(not bad_mm_hook and bad_mm_err)
            local lb0 = game.ui.letterbox()
            assert(lb0.enabled == false and math.abs(lb0.scale - 0.25) < 0.01)
            local comp = game.ui.hud_element('CompassPanel')
            assert(comp.name == 'CompassPanel' and comp.has_override and comp.visible == false)

            -- Runtime mutators and clear
            assert(game.ui.set_letterbox(true, 0.5))
            local lb1 = game.ui.letterbox()
            assert(lb1.enabled == true and math.abs(lb1.scale - 0.5) < 0.01)
            assert(game.ui.set_letterbox({ enabled = false, scale = 0.0 }))
            assert(game.ui.set_hud_element('MiniMapPanel', false))
            assert(game.ui.add_class('StatusGauge', 'CompactHUD'))
            assert(game.ui.remove_class('StatusGauge', 'OldHUD'))
            assert(game.ui.set_float_property('StatusGauge', 18, 0.5, 1))
            local elems = game.ui.hud_elements()
            assert(#elems >= 2)

            assert(game.ui.clear_hud_overrides())
            local mm_after_clear = game.ui.hud_element('MiniMapPanel')
            assert(not mm_after_clear.has_override and mm_after_clear.visible == true)

            -- Re-apply HUD overrides before shutdown to test auto-revert
            assert(game.ui.set_hud_element('QuestTracker', false))
            assert(game.ui.add_class('StatusGauge', 'TempClass'))
            bsx.log('api9_phase2_ok')

            -- Phase 3 blood & physics tests: initial tweaks.json v6 values
            local b0 = game.blood.settings()
            assert(math.abs(b0.decal_lifetime_scale - 3.5) < 0.01)
            assert(math.abs(b0.splatter_scale - 1.6) < 0.01)
            assert(math.abs(b0.pool_lifetime_scale - 6.0) < 0.01)
            assert(b0.max_body_decals == 24)
            assert(math.abs(b0.droplet_count_scale - 2.2) < 0.01)
            assert(math.abs(b0.spray_velocity_scale - 1.4) < 0.01)
            assert(math.abs(b0.gravity_scale - 0.8) < 0.01)
            assert(math.abs(b0.sim_speed_scale - 1.2) < 0.01)
            assert(math.abs(b0.opacity_scale - 1.3) < 0.01)
            assert(b0.decal_all_surfaces == true)
            assert(math.abs(b0.wetness_duration_scale - 4.5) < 0.01)
            assert(b0.wash_off_available == false and b0.wash_off_enabled == false)
            local bs0 = game.blood.status()
            assert(bs0 and bs0.body_decals_created == 0 and bs0.blood_effects_matched == 0)
            assert(bs0.ground_decals_matched == 0 and bs0.decal_emitters_extended == 0)
            local ok_wash, err_wash = game.blood.set_settings({ wash_off_enabled = true })
            assert(not ok_wash and err_wash)

            local d0 = game.physics.destruction()
            assert(d0.persistent == true and d0.max_pieces == 250000)
            assert(d0.fragility == 5 and d0.easy_shatter == true and math.abs(d0.world_gravity_scale - 0.75) < 0.01)
            assert(math.abs(d0.contact_break_scale - 1.0) < 0.01 and math.abs(d0.debris_scatter_scale - 1.0) < 0.01)
            assert(math.abs(d0.debris_gravity_factor - 1.0) < 0.01 and d0.debris_linear_damping < 0.0 and d0.debris_angular_damping < 0.0 and d0.debris_mass < 0.0)
            assert(d0.breaks_triggered == 0 and d0.contact_breaks_triggered == 0 and d0.debris_bodies_tuned == 0)
            assert(game.physics.npc_collision() == false)
            local rt0 = game.physics.ragdoll_tuning()
            assert(rt0.corpses_protected == 0 and rt0.kill_anims_blocked == 0)
            assert(rt0.instant_free_fall == true and math.abs(rt0.motor_stiffness - 0.45) < 0.01)
            assert(rt0.never_freeze == true and rt0.unclamp_speed == true)
            assert(math.abs(rt0.death_launch_scale - 2.1) < 0.01)
            assert(math.abs(rt0.gravity_factor - 0.65) < 0.01)
            assert(math.abs(rt0.linear_damping - 0.15) < 0.01)
            assert(math.abs(rt0.angular_damping - 0.25) < 0.01)
            assert(rt0.frame0_death_ragdoll == true and rt0.no_kill_animations == true and rt0.bypass_fatal_bleedout == true)
            assert(rt0.suppress_kill_slowmo == 1 and rt0.suppress_finisher_camera == 2)
            assert(rt0.hit_flinch_enabled == true and rt0.hit_flinch_preset == 8)
            assert(rt0.heavy_hit_trips == true and rt0.sprint_bump_trips == true and rt0.sprint_bump_target == 1)

            -- Ragdoll fails closed while ragdoll trigger hooks are unavailable on this host
            local r0 = game.physics.ragdoll_state()
            assert(not r0.available)
            local ok_rag0, err_rag0 = game.physics.trigger_ragdoll()
            assert(not ok_rag0 and err_rag0)
            local ok_bad_name, err_bad_name = game.physics.trigger_ragdoll("not_a_preset")
            assert(not ok_bad_name and err_bad_name)
            local ok_fall0, err_fall0 = game.physics.trigger_fall()
            assert(not ok_fall0 and err_fall0)
        )lua" R"lua(
            -- Runtime mutators + resets + composable hooks
            assert(game.blood.set_decal_lifetime_scale(5.0))
            assert(game.blood.set_decal_fade_scale(2.5))
            assert(game.blood.set_splatter_scale(2.0))
            assert(game.blood.set_splatter_lifetime_scale(4.0))
            assert(game.blood.set_pool_scale(1.8))
            assert(game.blood.set_pool_lifetime_scale(12.0))
            assert(game.blood.set_max_body_decals(28))
            assert(game.blood.set_droplet_count_scale(3.0))
            assert(game.blood.set_spray_velocity_scale(2.5))
            assert(game.blood.set_gravity_scale(-0.5))
            assert(game.blood.set_sim_speed_scale(1.6))
            assert(game.blood.set_opacity_scale(1.4))
            assert(game.blood.set_decal_all_surfaces(true))
            assert(game.blood.set_wetness_duration_scale(5.5))
            assert(math.abs(game.blood.get_droplet_count_scale() - 3.0) < 0.01)
            assert(math.abs(game.blood.get_spray_velocity_scale() - 2.5) < 0.01)
            assert(math.abs(game.blood.get_gravity_scale() + 0.5) < 0.01)
            assert(math.abs(game.blood.get_sim_speed_scale() - 1.6) < 0.01)
            assert(math.abs(game.blood.get_opacity_scale() - 1.4) < 0.01)
            assert(game.blood.get_decal_all_surfaces() == true)
            assert(math.abs(game.blood.get_wetness_duration_scale() - 5.5) < 0.01)
            local bad_drop, bad_drop_err = game.blood.set_droplet_count_scale(99.0)
            assert(not bad_drop and bad_drop_err)
            assert(game.blood.reset())
            local b_rst = game.blood.settings()
            assert(math.abs(b_rst.decal_lifetime_scale - 1.0) < 0.01)
            assert(math.abs(b_rst.pool_lifetime_scale - 1.0) < 0.01)
            assert(b_rst.max_body_decals == 6)
            assert(math.abs(b_rst.droplet_count_scale - 1.0) < 0.01)
            assert(math.abs(b_rst.spray_velocity_scale - 1.0) < 0.01)
            assert(math.abs(b_rst.gravity_scale - 1.0) < 0.01)
            assert(math.abs(b_rst.sim_speed_scale - 1.0) < 0.01)
            assert(math.abs(b_rst.opacity_scale - 1.0) < 0.01)
            assert(b_rst.decal_all_surfaces == false)
            assert(math.abs(b_rst.wetness_duration_scale - 1.0) < 0.01)

            assert(game.blood.set_settings({
                decal_lifetime_scale = 6.0, splatter_scale = 1.9,
                pool_scale = 1.4, pool_lifetime = 9.5, max_body_decals = 20, player_only = true,
                droplet_count_scale = 2.5, spray_velocity_scale = 1.5,
                gravity_scale = 0.7, sim_speed_scale = 1.3, opacity_scale = 1.2,
                decal_all_surfaces = true, wetness_duration_scale = 7.0
            }))
            assert(game.physics.set_destruction({
                persistent = false, full_physics_debris = true, lifetime_scale = 3.0,
                max_pieces = 180000, debris_fade_scale = 2.0, distance_scale = 2.5,
                fragility = 8, easy_shatter = false, contact_break_scale = 3.5,
                debris_scatter_scale = 2.2, debris_gravity_factor = 2.4,
                debris_linear_damping = 0.65, debris_angular_damping = 0.85,
                debris_mass = 35.0,
                world_gravity_scale = 0.6
            }))
            assert(game.physics.destruction().full_physics_debris == true)
            assert(game.physics.get_destruction_fragility() == 8)
            assert(game.physics.get_destruction_easy_shatter() == false)
            assert(math.abs(game.physics.get_destruction_contact_break_scale() - 3.5) < 0.01)
            assert(math.abs(game.physics.get_destruction_debris_scatter_scale() - 2.2) < 0.01)
            assert(math.abs(game.physics.get_destruction_debris_gravity_factor() - 2.4) < 0.01)
            assert(math.abs(game.physics.get_destruction_debris_linear_damping() - 0.65) < 0.01)
            assert(math.abs(game.physics.get_destruction_debris_angular_damping() - 0.85) < 0.01)
            assert(math.abs(game.physics.get_destruction_debris_mass() - 35.0) < 0.01)
            assert(math.abs(game.physics.get_world_gravity_scale() - 0.6) < 0.01)
            local bad_frag, bad_frag_err = game.physics.set_destruction_fragility(11)
            assert(not bad_frag and bad_frag_err)
            local bad_cbs, bad_cbs_err = game.physics.set_destruction_contact_break_scale(99.0)
            assert(not bad_cbs and bad_cbs_err)
            local bad_dss, bad_dss_err = game.physics.set_destruction_debris_scatter_scale(-1.0)
            assert(not bad_dss and bad_dss_err)
            local bad_dgf, bad_dgf_err = game.physics.set_destruction_debris_gravity_factor(25.0)
            assert(not bad_dgf and bad_dgf_err)
            local bad_dld, bad_dld_err = game.physics.set_destruction_debris_linear_damping(-2.0)
            assert(not bad_dld and bad_dld_err)
            local bad_dm0, bad_dm0_err = game.physics.set_destruction_debris_mass(0.0)
            assert(not bad_dm0 and bad_dm0_err)
            local bad_dm1, bad_dm1_err = game.physics.set_destruction_debris_mass(600.0)
            assert(not bad_dm1 and bad_dm1_err)
            assert(game.physics.reset_destruction())
            assert(game.physics.get_destruction_fragility() == 0)
            assert(game.physics.get_destruction_easy_shatter() == false)
            assert(math.abs(game.physics.get_destruction_contact_break_scale() - 1.0) < 0.01)
            assert(math.abs(game.physics.get_destruction_debris_scatter_scale() - 1.0) < 0.01)
            assert(math.abs(game.physics.get_destruction_debris_gravity_factor() - 1.0) < 0.01)
            assert(game.physics.get_destruction_debris_linear_damping() < 0.0)
            assert(game.physics.get_destruction_debris_angular_damping() < 0.0)
            assert(game.physics.get_destruction_debris_mass() < 0.0)
            assert(math.abs(game.physics.get_world_gravity_scale() - 1.0) < 0.01)
            assert(game.physics.set_destruction_fragility(7))
            assert(game.physics.set_destruction_easy_shatter(true))
            assert(game.physics.set_destruction_contact_break_scale(4.0))
            assert(game.physics.set_destruction_debris_scatter_scale(2.5))
            assert(game.physics.set_destruction_debris_gravity_factor(1.8))
            assert(game.physics.set_destruction_debris_linear_damping(0.5))
            assert(game.physics.set_destruction_debris_angular_damping(0.9))
            assert(game.physics.set_destruction_debris_mass(42.5))
            assert(game.physics.wake_area())
            assert(game.physics.wake_area(16.0))
            assert(game.physics.wake_area(1.0, 2.0, 3.0, 20.0))
            local bad_wk1, bad_wk1_err = game.physics.wake_area(-1.0)
            assert(not bad_wk1 and bad_wk1_err)
            local bad_wk2, bad_wk2_err = game.physics.wake_area(1.0, 2.0)
            assert(not bad_wk2 and bad_wk2_err)
            assert(game.physics.set_world_gravity_scale(0.5))
            assert(game.physics.set_destruction({ persistent = false, full_physics_debris = true, lifetime_scale = 3.0, max_pieces = 180000, debris_fade_scale = 2.0, distance_scale = 2.5 }))
            assert(game.physics.set_npc_collision(false))
            assert(game.physics.set_ragdoll_tuning({
                impulse_scale = 1.8, horizontal_scale = 1.4, upward_lift = 3.5,
                velocity_scale = 1.25, transition_scale = 0.75,
                instant_free_fall = true, motor_stiffness = 0.3,
                never_freeze = true, unclamp_speed = true, death_launch_scale = 2.5,
                gravity_factor = 0.4, linear_damping = 0.2, angular_damping = 0.3,
                corpse_lifetime_sec = 90.0, max_dead_bodies = 75
            }))
            local rt = game.physics.ragdoll_tuning()
            assert(rt.available and math.abs(rt.impulse_scale - 1.8) < 0.01 and rt.max_dead_bodies == 75)
            assert(rt.instant_free_fall == true and math.abs(rt.motor_stiffness - 0.3) < 0.01)
            assert(rt.never_freeze == true and rt.unclamp_speed == true)
            assert(math.abs(rt.death_launch_scale - 2.5) < 0.01 and math.abs(rt.gravity_factor - 0.4) < 0.01)
            assert(math.abs(rt.linear_damping - 0.2) < 0.01 and math.abs(rt.angular_damping - 0.3) < 0.01)
            assert(game.physics.reset_ragdoll_tuning())
            local rt_rst = game.physics.ragdoll_tuning()
            assert(math.abs(rt_rst.impulse_scale - 1.0) < 0.01)
            assert(rt_rst.instant_free_fall == false and math.abs(rt_rst.motor_stiffness - 1.0) < 0.01)
            assert(rt_rst.never_freeze == false and rt_rst.unclamp_speed == false)
            assert(math.abs(rt_rst.death_launch_scale - 1.0) < 0.01 and math.abs(rt_rst.gravity_factor - 1.0) < 0.01)
            assert(rt_rst.linear_damping < 0.0 and rt_rst.angular_damping < 0.0)
            assert(game.physics.set_ragdoll_never_freeze(true))
            assert(game.physics.set_ragdoll_unclamp_speed(true))
            assert(game.physics.set_ragdoll_death_launch_scale(2.8))
            assert(game.physics.set_ragdoll_gravity_factor(0.55))
            assert(game.physics.set_ragdoll_linear_damping(0.35))
            assert(game.physics.set_ragdoll_angular_damping(0.45))
            assert(game.physics.get_ragdoll_never_freeze() == true)
            assert(game.physics.get_ragdoll_unclamp_speed() == true)
            assert(math.abs(game.physics.get_ragdoll_death_launch_scale() - 2.8) < 0.01)
            assert(math.abs(game.physics.get_ragdoll_gravity_factor() - 0.55) < 0.01)
            assert(math.abs(game.physics.get_ragdoll_linear_damping() - 0.35) < 0.01)
            assert(math.abs(game.physics.get_ragdoll_angular_damping() - 0.45) < 0.01)
            local bad_gf, bad_gf_err = game.physics.set_ragdoll_gravity_factor(99.0)
            assert(not bad_gf and bad_gf_err)
            assert(game.physics.apply_ragdoll_impulse(1.0, 8.0, -2.0))
            assert(game.physics.apply_ragdoll_impulse(4242, 0.5, 4.0, 0.5))
            local blasted = game.physics.blast_ragdolls(10.0, 20.0, 30.0, 15.0, 12.0, 5.0)
            assert(blasted and blasted >= 1)
            assert(game.physics.ragdoll_tuning().impulses_applied >= 3)
            assert(game.physics.set_ragdoll_tuning({
                impulse_scale = 1.8, horizontal_scale = 1.4, upward_lift = 3.5,
                velocity_scale = 1.25, transition_scale = 0.75,
                instant_free_fall = true, motor_stiffness = 0.35,
                never_freeze = true, unclamp_speed = true, death_launch_scale = 2.8,
                gravity_factor = 0.55, linear_damping = 0.35, angular_damping = 0.45,
                corpse_lifetime_sec = 90.0, max_dead_bodies = 75,
                frame0_death_ragdoll = true, no_kill_animations = true, bypass_fatal_bleedout = true,
                suppress_kill_slowmo = "kills_only", suppress_finisher_camera = "all_combat",
                reduce_hit_reactions = "reduce_pushback",
                hit_flinch_enabled = true, hit_flinch_preset = "upper_body_spring",
                hit_flinch_duration = 0.35, hit_flinch_stiffness = 0.4,
                hit_flinch_impulse = 3.2, hit_flinch_cooldown = 0.5,
                heavy_hit_trips = true, heavy_hit_min_damage = 180.0,
                heavy_hit_chance = 0.5, heavy_hit_cooldown = 2.5, heavy_hit_impulse = 6.0,
                sprint_bump_trips = true, sprint_bump_target = "all_npcs",
                sprint_bump_min_speed = 4.8, sprint_bump_cooldown = 2.0, sprint_bump_impulse = 5.5
            }))
            local rt_s13 = game.physics.ragdoll_tuning()
            assert(rt_s13.frame0_death_ragdoll == true and rt_s13.no_kill_animations == true and rt_s13.bypass_fatal_bleedout == true)
            assert(rt_s13.kill_anims_blocked == 0 and rt_s13.reduce_hit_reactions == 1 and rt_s13.hit_reactions_reduced == 0)
            local bad_rhr, bad_rhr_err = game.physics.set_ragdoll_tuning({ reduce_hit_reactions = "bogus" })
            assert(not bad_rhr and bad_rhr_err)
            assert(game.physics.set_ragdoll_tuning({ reduce_hit_reactions = "suppress_all" }))
            assert(game.physics.ragdoll_tuning().reduce_hit_reactions == 2)
            assert(rt_s13.suppress_kill_slowmo == 1 and rt_s13.suppress_finisher_camera == 2)
            assert(rt_s13.hit_flinch_enabled == true and rt_s13.hit_flinch_preset == 8)
            assert(rt_s13.heavy_hit_trips == true and math.abs(rt_s13.heavy_hit_min_damage - 180.0) < 0.01)
            assert(rt_s13.sprint_bump_trips == true and rt_s13.sprint_bump_target == 1)
            assert(game.hooks.add('on_blood_decal_lifetime', { mult = 1.5 }))
            assert(game.hooks.add('on_blood_splatter_scale', { mult = 1.2 }))
            assert(game.hooks.add('on_destruction_lifetime', { mult = 2.0 }))
            bsx.log('api9_phase3_ok')
        end)
    )lua", R"({"name":"Api9Phase1","version":"1.0.0","lua_api":9,"changes":true,"uses":["camera","hud","blood","physics","server_commands"]})");
    put(v9_dir / "v9_p1" / "tweaks.json", R"json({
        "schema_version": 6,
        "camera": {
            "distance_scale": 1.35,
            "offset_x": 0.25,
            "offset_y": 0.1,
            "offset_z": -0.2,
            "camera_shake": false
        },
        "gamepad": {
            "sensitivity_x": 1.6,
            "sensitivity_y": 1.4,
            "inner_deadzone": 0.06,
            "outer_deadzone": 0.08,
            "curve": 0.75
        },
        "hud": {
            "letterbox": false,
            "letterbox_scale": 0.25,
            "hide_elements": ["CompassPanel"]
        },
        "blood": {
            "decal_lifetime_scale": 3.5,
            "splatter_scale": 1.6,
            "pool_lifetime_scale": 6.0,
            "max_body_decals": 24,
            "droplet_count_scale": 2.2,
            "spray_velocity_scale": 1.4,
            "gravity_scale": 0.8,
            "sim_speed_scale": 1.2,
            "opacity_scale": 1.3,
            "decal_all_surfaces": true,
            "wetness_duration_scale": 4.5
        },
        "physics": {
            "destruction_persistent": true,
            "destruction_max_pieces": 250000,
            "destruction_fragility": 5,
            "destruction_easy_shatter": true,
            "world_gravity_scale": 0.75,
            "npc_collision": false,
            "ragdoll": {
                "instant_free_fall": true,
                "motor_stiffness": 0.45,
                "never_freeze": true,
                "unclamp_speed": true,
                "death_launch_scale": 2.1,
                "gravity_factor": 0.65,
                "linear_damping": 0.15,
                "angular_damping": 0.25,
                "frame0_death_ragdoll": true,
                "no_kill_animations": true,
                "bypass_fatal_bleedout": true,
                "suppress_kill_slowmo": 1,
                "suppress_finisher_camera": 2,
                "hit_flinch_enabled": true,
                "hit_flinch_preset": 8,
                "heavy_hit_trips": true,
                "sprint_bump_trips": true,
                "sprint_bump_target": 1
            }
        }
    })json");

    struct Api9State {
        CameraRigConfig rig{};
        GamepadCameraConfig gp{1.0f, 1.0f, false, 0.15f, 0.0f, 1.0f, true};
        float dist_hook = 1.0f, turn_hook = 1.0f, pad_hook = 1.0f;
        bool hud_lb = true;
        float hud_lb_scale = 1.0f;
        std::vector<HudElementState> hud_elems{
            {"MiniMapPanel", true, false, true},
            {"CompassPanel", true, false, true},
            {"StatusGauge", true, false, true},
            {"QuestTracker", true, false, true},
        };
        std::vector<std::pair<std::string, std::string>> hud_classes{
            {"StatusGauge", "OldHUD"},
        };
        int hud_float_writes = 0;
        int hud_clear_calls = 0;
        int hud_remove_class_calls = 0;
        BloodSettingsConfig blood{};
        int blood_clear_calls = 0;
        int blood_clean_calls = 0;
        float blood_decal_hook = 1.0f, blood_splat_hook = 1.0f;
        DestructionSettingsConfig dest{};
        float dest_hook = 1.0f;
        bool npc_col = true;
        RagdollStateConfig ragdoll{};
        RagdollTuningConfig rag_tuning{true, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f, 10.0f, 30, 0u, 0u, false, 1.0f};
        std::string last_ragdoll_named;
        uint32_t last_ragdoll_actor = 0;
        float last_ragdoll_duration = -1.0f;
        bool last_fall_triggered = false;
        uint32_t last_fall_actor = 0;
        float last_fall_ix = 0.0f, last_fall_iy = 0.0f, last_fall_iz = 0.0f;
        bool last_fall_cliff = false;
        std::vector<SpawnedActorInfo> spawned_actors;
        uint32_t next_spawn_key = 90001u;
        std::set<uint32_t> pacified_actors;
        bool pacify_enemies = false;
        std::vector<SpawnedPropInfo> spawned_props;
        server_commands::Queue* clear_queue = nullptr;
        bool queue_clear(uint64_t owner, server_commands::CmdKind kind) {
            server_commands::Command cmd{};
            cmd.kind = kind;
            cmd.spawn.owner = owner;
            return clear_queue->push(cmd, [&](uint64_t id, bool actors) {
                auto owned = [id](const auto& r) { return id == r.spawn_owner; };
                return actors ? std::any_of(spawned_actors.begin(), spawned_actors.end(), owned)
                              : std::any_of(spawned_props.begin(), spawned_props.end(), owned);
            });
        }
        uint32_t next_prop_key = 95001u;
        std::vector<DestructiblePropEntry> destructible_catalog{
            {10u, 11001u, 1u, 1u, 25.0f, 1.0f, "/object/cd_gimmick/gmk_destruction_box_wood_a.prefab"},
            {11u, 11002u, 2u, 1u, 30.0f, 1.0f, "/object/cd_gimmick/gmk_destruction_barrel_wood_a.prefab"},
            {12u, 11003u, 3u, 2u, 90.0f, 1.0f, "/object/cd_gimmick/gmk_destruction_fence_wood_a.prefab"},
        };
    } st;

    Fake fake;
    fake.settings["HotReload"] = 0;
    const auto snap = Directory(v9_dir / "v9_p1").changes_snapshot();
    fake.settings["Changes/v9_p1"] = 1;
    fake.strings["Changes.SHA256/v9_p1"] = changes_fingerprint(snap);
    fake.settings["ServerCommands"] = 1;

    Requirements req{};
    req.user = &st;
    req.exact_build = [](void*) -> uint32_t { return 3850u; };
    req.require_ids = [](void*, const std::vector<std::string>&) { return std::string{}; };
    req.set_camera_distance_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rig.distance_scale = v; return true; };
    req.get_camera_distance_scale = [](void* p) { return static_cast<Api9State*>(p)->rig.distance_scale; };
    req.set_camera_offset_x = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rig.offset_x = v; return true; };
    req.get_camera_offset_x = [](void* p) { return static_cast<Api9State*>(p)->rig.offset_x; };
    req.set_camera_offset_y = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rig.offset_y = v; return true; };
    req.get_camera_offset_y = [](void* p) { return static_cast<Api9State*>(p)->rig.offset_y; };
    req.set_camera_offset_z = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rig.offset_z = v; return true; };
    req.get_camera_offset_z = [](void* p) { return static_cast<Api9State*>(p)->rig.offset_z; };
    req.set_camera_yaw_speed = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rig.yaw_speed = v; return true; };
    req.get_camera_yaw_speed = [](void* p) { return static_cast<Api9State*>(p)->rig.yaw_speed; };
    req.set_camera_pitch_speed = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rig.pitch_speed = v; return true; };
    req.get_camera_pitch_speed = [](void* p) { return static_cast<Api9State*>(p)->rig.pitch_speed; };
    req.set_camera_input_damping = [](void* p, bool a, float v, std::string&) {
        auto& s = static_cast<Api9State*>(p)->rig; s.has_input_damping = a; s.input_damping = v; return true;
    };
    req.get_camera_input_damping = [](void* p, float& out) {
        const auto& s = static_cast<Api9State*>(p)->rig; out = s.input_damping; return s.has_input_damping;
    };
    req.set_camera_pivot_smoothing = [](void* p, bool a, float v, std::string&) {
        auto& s = static_cast<Api9State*>(p)->rig; s.has_pivot_smoothing = a; s.pivot_smoothing = v; return true;
    };
    req.get_camera_pivot_smoothing = [](void* p, float& out) {
        const auto& s = static_cast<Api9State*>(p)->rig; out = s.pivot_smoothing; return s.has_pivot_smoothing;
    };
    req.set_camera_sway_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rig.sway_scale = v; return true; };
    req.get_camera_sway_scale = [](void* p) { return static_cast<Api9State*>(p)->rig.sway_scale; };
    req.set_camera_pitch_zoom = [](void* p, bool v, std::string&) { static_cast<Api9State*>(p)->rig.pitch_zoom = v; return true; };
    req.get_camera_pitch_zoom = [](void* p) { return static_cast<Api9State*>(p)->rig.pitch_zoom; };
    req.set_camera_shake = [](void* p, bool v, std::string&) { static_cast<Api9State*>(p)->rig.camera_shake = v; return true; };
    req.get_camera_shake = [](void* p) { return static_cast<Api9State*>(p)->rig.camera_shake; };
    req.get_camera_rig = [](void* p, CameraRigConfig& out) { out = static_cast<Api9State*>(p)->rig; return true; };
    req.set_gamepad_sensitivity_x = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->gp.sensitivity_x = v; return true; };
    req.get_gamepad_sensitivity_x = [](void* p) { return static_cast<Api9State*>(p)->gp.sensitivity_x; };
    req.set_gamepad_sensitivity_y = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->gp.sensitivity_y = v; return true; };
    req.get_gamepad_sensitivity_y = [](void* p) { return static_cast<Api9State*>(p)->gp.sensitivity_y; };
    req.set_gamepad_inner_deadzone = [](void* p, bool a, float v, std::string&) {
        auto& g = static_cast<Api9State*>(p)->gp; g.has_inner_deadzone = a; g.inner_deadzone = a ? v : 0.15f; return true;
    };
    req.get_gamepad_inner_deadzone = [](void* p, float& out) {
        const auto& g = static_cast<Api9State*>(p)->gp; out = g.inner_deadzone; return g.has_inner_deadzone;
    };
    req.set_gamepad_outer_deadzone = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->gp.outer_deadzone = v; return true; };
    req.get_gamepad_outer_deadzone = [](void* p) { return static_cast<Api9State*>(p)->gp.outer_deadzone; };
    req.set_gamepad_curve = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->gp.curve = v; return true; };
    req.get_gamepad_curve = [](void* p) { return static_cast<Api9State*>(p)->gp.curve; };
    req.get_gamepad_camera = [](void* p, GamepadCameraConfig& out) { out = static_cast<Api9State*>(p)->gp; return true; };
    req.set_camera_distance_hook_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->dist_hook = v; return true; };
    req.set_camera_turn_speed_hook_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->turn_hook = v; return true; };
    req.set_gamepad_sens_hook_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->pad_hook = v; return true; };
    req.set_hud_letterbox = [](void* p, bool en, std::string&) { static_cast<Api9State*>(p)->hud_lb = en; return true; };
    req.get_hud_letterbox = [](void* p) { return static_cast<Api9State*>(p)->hud_lb; };
    req.set_hud_letterbox_scale = [](void* p, float sc, std::string&) { static_cast<Api9State*>(p)->hud_lb_scale = sc; return true; };
    req.get_hud_letterbox_scale = [](void* p) { return static_cast<Api9State*>(p)->hud_lb_scale; };
    req.hud_set_element = [](void* p, const char* name, bool vis, std::string&) {
        auto& st = *static_cast<Api9State*>(p);
        for (auto& e : st.hud_elems) if (e.name == name) { e.has_override = true; e.visible = vis; return true; }
        st.hud_elems.push_back({name, false, true, vis});
        return true;
    };
    req.hud_clear_element = [](void* p, const char* name, std::string&) {
        auto& st = *static_cast<Api9State*>(p);
        ++st.hud_clear_calls;
        for (auto& e : st.hud_elems) if (e.name == name) { e.has_override = false; e.visible = true; }
        return true;
    };
    req.hud_add_class = [](void* p, const char* name, const char* cls, std::string&) {
        static_cast<Api9State*>(p)->hud_classes.push_back({name, cls}); return true;
    };
    req.hud_remove_class = [](void* p, const char* name, const char* cls, std::string&) {
        auto& st = *static_cast<Api9State*>(p);
        ++st.hud_remove_class_calls;
        auto& cs = st.hud_classes;
        cs.erase(std::remove_if(cs.begin(), cs.end(), [&](const auto& kv) { return kv.first == name && kv.second == cls; }), cs.end());
        return true;
    };
    req.hud_set_float_property = [](void* p, const char*, uint8_t, float, uint8_t, std::string&) {
        ++static_cast<Api9State*>(p)->hud_float_writes; return true;
    };
    req.hud_clear_overrides = [](void* p, std::string&) {
        auto& st = *static_cast<Api9State*>(p);
        for (auto& e : st.hud_elems) { e.has_override = false; e.visible = true; }
        st.hud_classes.clear();
        return true;
    };
    req.hud_get_element = [](void* p, const char* name, HudElementState& out, std::string&) {
        auto& st = *static_cast<Api9State*>(p);
        for (const auto& e : st.hud_elems) if (e.name == name) { out = e; return true; }
        out = {name, false, false, true};
        return true;
    };
    req.hud_list_elements = [](void* p, std::vector<HudElementState>& out, std::string&) {
        out = static_cast<Api9State*>(p)->hud_elems; return true;
    };
    req.set_blood_decal_lifetime_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->blood.decal_lifetime_scale = v; return true; };
    req.get_blood_decal_lifetime_scale = [](void* p) { return static_cast<Api9State*>(p)->blood.decal_lifetime_scale; };
    req.set_blood_decal_fade_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->blood.decal_fade_scale = v; return true; };
    req.get_blood_decal_fade_scale = [](void* p) { return static_cast<Api9State*>(p)->blood.decal_fade_scale; };
    req.set_blood_splatter_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->blood.splatter_scale = v; return true; };
    req.get_blood_splatter_scale = [](void* p) { return static_cast<Api9State*>(p)->blood.splatter_scale; };
    req.set_blood_splatter_lifetime_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->blood.splatter_lifetime_scale = v; return true; };
    req.get_blood_splatter_lifetime_scale = [](void* p) { return static_cast<Api9State*>(p)->blood.splatter_lifetime_scale; };
    req.set_blood_pool_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->blood.pool_scale = v; return true; };
    req.get_blood_pool_scale = [](void* p) { return static_cast<Api9State*>(p)->blood.pool_scale; };
    req.set_blood_player_only = [](void* p, bool en, std::string&) { static_cast<Api9State*>(p)->blood.player_only = en; return true; };
    req.get_blood_player_only = [](void* p) { return static_cast<Api9State*>(p)->blood.player_only; };
    req.set_blood_npc_only = [](void* p, bool en, std::string&) { static_cast<Api9State*>(p)->blood.npc_only = en; return true; };
    req.get_blood_npc_only = [](void* p) { return static_cast<Api9State*>(p)->blood.npc_only; };
    req.set_blood_wash_off = [](void*, bool en, std::string& e) {
        if (en) { e = "swim wash-off actor water state is unavailable on this build"; return false; }
        return true;
    };
    req.get_blood_settings = [](void* p, BloodSettingsConfig& out) { out = static_cast<Api9State*>(p)->blood; return true; };
    req.set_blood_decal_lifetime_hook_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->blood_decal_hook = v; return true; };
    req.set_blood_splatter_hook_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->blood_splat_hook = v; return true; };
    req.set_destruction_persistent = [](void* p, bool en, std::string&) { static_cast<Api9State*>(p)->dest.persistent = en; return true; };
    req.get_destruction_persistent = [](void* p) { return static_cast<Api9State*>(p)->dest.persistent; };
    req.set_destruction_lifetime_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->dest.lifetime_scale = v; return true; };
    req.get_destruction_lifetime_scale = [](void* p) { return static_cast<Api9State*>(p)->dest.lifetime_scale; };
    req.set_destruction_max_pieces = [](void* p, int32_t v, std::string&) { static_cast<Api9State*>(p)->dest.max_pieces = v; return true; };
    req.get_destruction_max_pieces = [](void* p) { return static_cast<Api9State*>(p)->dest.max_pieces; };
    req.set_destruction_debris_fade_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->dest.debris_fade_scale = v; return true; };
    req.get_destruction_debris_fade_scale = [](void* p) { return static_cast<Api9State*>(p)->dest.debris_fade_scale; };
    req.set_destruction_distance_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->dest.distance_scale = v; return true; };
    req.get_destruction_distance_scale = [](void* p) { return static_cast<Api9State*>(p)->dest.distance_scale; };
    req.set_destruction_lifetime_hook_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->dest_hook = v; return true; };
    req.get_destruction_settings = [](void* p, DestructionSettingsConfig& out) { out = static_cast<Api9State*>(p)->dest; return true; };
    req.set_npc_collision = [](void* p, bool en, std::string&) { static_cast<Api9State*>(p)->npc_col = en; return true; };
    req.get_npc_collision = [](void* p) { return static_cast<Api9State*>(p)->npc_col; };
    req.get_ragdoll_state = [](void* p, RagdollStateConfig& out, std::string&) { out = static_cast<Api9State*>(p)->ragdoll; return true; };
    req.trigger_ragdoll = [](void* p, int32_t id, std::string& e) {
        auto& rs = static_cast<Api9State*>(p)->ragdoll;
        if (!rs.available || rs.observed_presets.empty()) { e = "no ragdoll preset observed yet"; return false; }
        rs.last_preset = (id >= 0) ? id : rs.observed_presets.front();
        static_cast<Api9State*>(p)->last_ragdoll_actor = 0u;
        return true;
    };
    req.set_destruction_full_physics_debris = [](void* p, bool en, std::string&) {
        static_cast<Api9State*>(p)->dest.full_physics_debris = en; return true;
    };
    req.get_destruction_full_physics_debris = [](void* p) { return static_cast<Api9State*>(p)->dest.full_physics_debris; };
    req.set_ragdoll_impulse_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.impulse_scale = v; return true; };
    req.get_ragdoll_impulse_scale = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.impulse_scale; };
    req.set_ragdoll_horizontal_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.horizontal_scale = v; return true; };
    req.get_ragdoll_horizontal_scale = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.horizontal_scale; };
    req.set_ragdoll_upward_lift = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.upward_lift = v; return true; };
    req.get_ragdoll_upward_lift = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.upward_lift; };
    req.set_ragdoll_velocity_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.velocity_scale = v; return true; };
    req.get_ragdoll_velocity_scale = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.velocity_scale; };
    req.set_ragdoll_transition_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.transition_scale = v; return true; };
    req.get_ragdoll_transition_scale = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.transition_scale; };
    req.set_corpse_lifetime_sec = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.corpse_lifetime_sec = v; return true; };
    req.get_corpse_lifetime_sec = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.corpse_lifetime_sec; };
    req.set_max_dead_bodies = [](void* p, int32_t v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.max_dead_bodies = v; return true; };
    req.get_max_dead_bodies = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.max_dead_bodies; };
    req.get_ragdoll_tuning = [](void* p, RagdollTuningConfig& out) { out = static_cast<Api9State*>(p)->rag_tuning; return true; };
    req.trigger_ragdoll_actor = [](void* p, int32_t id, uint32_t actor_key, std::string& e) {
        auto& st = *static_cast<Api9State*>(p);
        if (!st.ragdoll.available) { e = "ragdoll trigger unavailable"; return false; }
        st.ragdoll.last_preset = (id >= 0) ? id : 1;
        st.last_ragdoll_actor = actor_key;
        st.last_ragdoll_duration = -1.0f;
        return true;
    };
    req.set_blood_pool_lifetime_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->blood.pool_lifetime_scale = v; return true; };
    req.get_blood_pool_lifetime_scale = [](void* p) { return static_cast<Api9State*>(p)->blood.pool_lifetime_scale; };
    req.set_blood_max_body_decals = [](void* p, int32_t v, std::string&) { static_cast<Api9State*>(p)->blood.max_body_decals = v; return true; };
    req.get_blood_max_body_decals = [](void* p) { return static_cast<Api9State*>(p)->blood.max_body_decals; };
    req.set_ragdoll_instant_free_fall = [](void* p, bool en, std::string&) { static_cast<Api9State*>(p)->rag_tuning.instant_free_fall = en; return true; };
    req.get_ragdoll_instant_free_fall = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.instant_free_fall; };
    req.set_ragdoll_motor_stiffness = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.motor_stiffness = v; return true; };
    req.get_ragdoll_motor_stiffness = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.motor_stiffness; };
    req.trigger_ragdoll_actor_ex = [](void* p, int32_t id, uint32_t actor_key, float duration_sec, std::string& e) {
        auto& st = *static_cast<Api9State*>(p);
        if (!st.ragdoll.available) { e = "ragdoll trigger unavailable"; return false; }
        st.ragdoll.last_preset = (id >= 0) ? id : 1;
        st.last_ragdoll_actor = actor_key;
        st.last_ragdoll_duration = duration_sec;
        return true;
    };
    req.set_blood_droplet_count_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->blood.droplet_count_scale = v; return true; };
    req.get_blood_droplet_count_scale = [](void* p) { return static_cast<Api9State*>(p)->blood.droplet_count_scale; };
    req.set_blood_spray_velocity_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->blood.spray_velocity_scale = v; return true; };
    req.get_blood_spray_velocity_scale = [](void* p) { return static_cast<Api9State*>(p)->blood.spray_velocity_scale; };
    req.set_blood_gravity_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->blood.gravity_scale = v; return true; };
    req.get_blood_gravity_scale = [](void* p) { return static_cast<Api9State*>(p)->blood.gravity_scale; };
    req.set_blood_sim_speed_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->blood.sim_speed_scale = v; return true; };
    req.get_blood_sim_speed_scale = [](void* p) { return static_cast<Api9State*>(p)->blood.sim_speed_scale; };
    req.set_blood_opacity_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->blood.opacity_scale = v; return true; };
    req.get_blood_opacity_scale = [](void* p) { return static_cast<Api9State*>(p)->blood.opacity_scale; };
    req.set_blood_decal_all_surfaces = [](void* p, bool en, std::string&) { static_cast<Api9State*>(p)->blood.decal_all_surfaces = en; return true; };
    req.get_blood_decal_all_surfaces = [](void* p) { return static_cast<Api9State*>(p)->blood.decal_all_surfaces; };
    req.set_blood_wetness_duration_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->blood.wetness_duration_scale = v; return true; };
    req.get_blood_wetness_duration_scale = [](void* p) { return static_cast<Api9State*>(p)->blood.wetness_duration_scale; };
    req.set_blood_crisp_decals = [](void* p, bool en, std::string&) { static_cast<Api9State*>(p)->blood.crisp_blood_decals = en; return true; };
    req.get_blood_crisp_decals = [](void* p) { return static_cast<Api9State*>(p)->blood.crisp_blood_decals; };
    req.set_blood_tint_r = [](void* p, float v, std::string& e) {
        if (!std::isfinite(v) || (std::fabs(v + 1.0f) > 1e-4f && (v < 0.05f || v > 2.0f))) { e = "bad tint_r"; return false; }
        auto& st = *static_cast<Api9State*>(p);
        st.blood.blood_tint_r = (std::fabs(v + 1.0f) <= 1e-4f) ? -1.0f : v;
        if (st.blood.blood_tint_r >= 0.0f) ++st.blood.body_blood_instances_tuned;
        return true;
    };
    req.get_blood_tint_r = [](void* p) { return static_cast<Api9State*>(p)->blood.blood_tint_r; };
    req.set_blood_tint_g = [](void* p, float v, std::string& e) {
        if (!std::isfinite(v) || (std::fabs(v + 1.0f) > 1e-4f && (v < 0.05f || v > 2.0f))) { e = "bad tint_g"; return false; }
        static_cast<Api9State*>(p)->blood.blood_tint_g = (std::fabs(v + 1.0f) <= 1e-4f) ? -1.0f : v;
        return true;
    };
    req.get_blood_tint_g = [](void* p) { return static_cast<Api9State*>(p)->blood.blood_tint_g; };
    req.set_blood_tint_b = [](void* p, float v, std::string& e) {
        if (!std::isfinite(v) || (std::fabs(v + 1.0f) > 1e-4f && (v < 0.05f || v > 2.0f))) { e = "bad tint_b"; return false; }
        static_cast<Api9State*>(p)->blood.blood_tint_b = (std::fabs(v + 1.0f) <= 1e-4f) ? -1.0f : v;
        return true;
    };
    req.get_blood_tint_b = [](void* p) { return static_cast<Api9State*>(p)->blood.blood_tint_b; };
    req.set_blood_body_wet_gloss = [](void* p, float v, std::string& e) {
        if (!std::isfinite(v) || (std::fabs(v + 1.0f) > 1e-4f && (v < 0.0f || v > 1.0f))) { e = "bad wet_gloss"; return false; }
        static_cast<Api9State*>(p)->blood.body_wet_gloss = (std::fabs(v + 1.0f) <= 1e-4f) ? -1.0f : v;
        return true;
    };
    req.get_blood_body_wet_gloss = [](void* p) { return static_cast<Api9State*>(p)->blood.body_wet_gloss; };
    req.set_blood_body_stain_opacity = [](void* p, float v, std::string& e) {
        if (!std::isfinite(v) || (std::fabs(v + 1.0f) > 1e-4f && (v < 0.2f || v > 2.5f))) { e = "bad stain_opacity"; return false; }
        static_cast<Api9State*>(p)->blood.body_stain_opacity = (std::fabs(v + 1.0f) <= 1e-4f) ? -1.0f : v;
        return true;
    };
    req.get_blood_body_stain_opacity = [](void* p) { return static_cast<Api9State*>(p)->blood.body_stain_opacity; };
    req.set_blood_body_slope_sharpness = [](void* p, float v, std::string& e) {
        if (!std::isfinite(v) || (std::fabs(v + 1.0f) > 1e-4f && (v < 0.0f || v > 1.0f))) { e = "bad slope_sharpness"; return false; }
        static_cast<Api9State*>(p)->blood.body_slope_sharpness = (std::fabs(v + 1.0f) <= 1e-4f) ? -1.0f : v;
        return true;
    };
    req.get_blood_body_slope_sharpness = [](void* p) { return static_cast<Api9State*>(p)->blood.body_slope_sharpness; };
    req.set_blood_body_scale = [](void* p, float v, std::string& e) {
        if (!std::isfinite(v) || v < 0.25f || v > 3.0f) { e = "bad body_scale"; return false; }
        static_cast<Api9State*>(p)->blood.body_blood_scale = v;
        return true;
    };
    req.get_blood_body_scale = [](void* p) { return static_cast<Api9State*>(p)->blood.body_blood_scale; };
    req.set_blood_unlimited_pools = [](void* p, bool en, std::string&) {
        auto& st = *static_cast<Api9State*>(p);
        st.blood.unlimited_blood_pools = en;
        if (en) ++st.blood.pool_evictions_blocked;
        return true;
    };
    req.get_blood_unlimited_pools = [](void* p) { return static_cast<Api9State*>(p)->blood.unlimited_blood_pools; };
    req.set_blood_multi_hit_count = [](void* p, int32_t v, std::string& e) {
        if (v < 1 || v > 5) { e = "bad multi_hit_blood_count"; return false; }
        static_cast<Api9State*>(p)->blood.multi_hit_blood_count = v;
        return true;
    };
    req.get_blood_multi_hit_count = [](void* p) { return static_cast<Api9State*>(p)->blood.multi_hit_blood_count; };
    req.set_blood_weapon_lifetime_scale = [](void* p, float v, std::string& e) {
        if (!std::isfinite(v) || v < 0.5f || v > 10.0f) { e = "bad weapon_blood_lifetime_scale"; return false; }
        static_cast<Api9State*>(p)->blood.weapon_blood_lifetime_scale = v;
        return true;
    };
    req.get_blood_weapon_lifetime_scale = [](void* p) { return static_cast<Api9State*>(p)->blood.weapon_blood_lifetime_scale; };
    req.set_blood_weapon_opacity_scale = [](void* p, float v, std::string& e) {
        if (!std::isfinite(v) || v < 0.5f || v > 3.0f) { e = "bad weapon_blood_opacity_scale"; return false; }
        static_cast<Api9State*>(p)->blood.weapon_blood_opacity_scale = v;
        return true;
    };
    req.get_blood_weapon_opacity_scale = [](void* p) { return static_cast<Api9State*>(p)->blood.weapon_blood_opacity_scale; };
    req.set_blood_player_attacker_spatter = [](void* p, bool en, std::string&) {
        auto& st = *static_cast<Api9State*>(p);
        st.blood.player_attacker_spatter = en;
        if (en) ++st.blood.player_spatters_applied;
        return true;
    };
    req.get_blood_player_attacker_spatter = [](void* p) { return static_cast<Api9State*>(p)->blood.player_attacker_spatter; };
    req.set_blood_player_spatter_intensity = [](void* p, float v, std::string& e) {
        if (!std::isfinite(v) || v < 0.2f || v > 3.0f) { e = "bad player_spatter_intensity"; return false; }
        static_cast<Api9State*>(p)->blood.player_spatter_intensity = v;
        return true;
    };
    req.get_blood_player_spatter_intensity = [](void* p) { return static_cast<Api9State*>(p)->blood.player_spatter_intensity; };
    req.set_blood_player_duration_sec = [](void* p, float v, std::string& e) {
        if (!std::isfinite(v) || v < 15.0f || v > 300.0f) { e = "bad player_blood_duration_sec"; return false; }
        static_cast<Api9State*>(p)->blood.player_blood_duration_sec = v;
        return true;
    };
    req.get_blood_player_duration_sec = [](void* p) { return static_cast<Api9State*>(p)->blood.player_blood_duration_sec; };
    req.set_blood_spawn_hit_pools = [](void* p, bool en, std::string&) {
        auto& st = *static_cast<Api9State*>(p);
        st.blood.spawn_hit_blood_pools = en;
        if (en) { ++st.blood.spawned_blood_active; ++st.blood.spawned_blood_total; }
        return true;
    };
    req.get_blood_spawn_hit_pools = [](void* p) { return static_cast<Api9State*>(p)->blood.spawn_hit_blood_pools; };
    req.set_blood_corpse_bleed_pools = [](void* p, bool en, std::string&) { static_cast<Api9State*>(p)->blood.corpse_bleed_pools = en; return true; };
    req.get_blood_corpse_bleed_pools = [](void* p) { return static_cast<Api9State*>(p)->blood.corpse_bleed_pools; };
    req.set_blood_arterial_spray_bursts = [](void* p, bool en, std::string&) { static_cast<Api9State*>(p)->blood.arterial_spray_bursts = en; return true; };
    req.get_blood_arterial_spray_bursts = [](void* p) { return static_cast<Api9State*>(p)->blood.arterial_spray_bursts; };
    req.set_blood_footprints = [](void* p, bool en, std::string&) {
        auto& st = *static_cast<Api9State*>(p);
        st.blood.bloody_footprints = en;
        if (en) { ++st.blood.footprints_spawned; }
        return true;
    };
    req.get_blood_footprints = [](void* p) { return static_cast<Api9State*>(p)->blood.bloody_footprints; };
    req.set_blood_max_spawned_pools = [](void* p, int32_t v, std::string& e) {
        if (v < 32 || v > 256) { e = "bad max_spawned_blood_pools"; return false; }
        static_cast<Api9State*>(p)->blood.max_spawned_blood_pools = v;
        return true;
    };
    req.get_blood_max_spawned_pools = [](void* p) { return static_cast<Api9State*>(p)->blood.max_spawned_blood_pools; };
    req.set_blood_spawned_scale = [](void* p, float v, std::string& e) {
        if (!std::isfinite(v) || v < 0.15f || v > 2.5f) { e = "bad spawned_blood_scale"; return false; }
        static_cast<Api9State*>(p)->blood.spawned_blood_scale = v;
        return true;
    };
    req.get_blood_spawned_scale = [](void* p) { return static_cast<Api9State*>(p)->blood.spawned_blood_scale; };
    req.clear_spawned_blood = [](void* p, std::string&) {
        auto& st = *static_cast<Api9State*>(p);
        ++st.blood_clear_calls;
        st.blood.spawned_blood_active = 0;
        return true;
    };
    req.clean_player_blood = [](void* p, std::string&) {
        auto& st = *static_cast<Api9State*>(p);
        ++st.blood_clean_calls;
        ++st.blood.popin_refreshes;
        return true;
    };
    req.set_ragdoll_never_freeze = [](void* p, bool en, std::string&) { static_cast<Api9State*>(p)->rag_tuning.never_freeze = en; return true; };
    req.get_ragdoll_never_freeze = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.never_freeze; };
    req.set_ragdoll_unclamp_speed = [](void* p, bool en, std::string&) { static_cast<Api9State*>(p)->rag_tuning.unclamp_speed = en; return true; };
    req.get_ragdoll_unclamp_speed = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.unclamp_speed; };
    req.set_ragdoll_death_launch_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.death_launch_scale = v; return true; };
    req.get_ragdoll_death_launch_scale = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.death_launch_scale; };
    req.set_ragdoll_gravity_factor = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.gravity_factor = v; return true; };
    req.get_ragdoll_gravity_factor = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.gravity_factor; };
    req.set_ragdoll_linear_damping = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.linear_damping = v; return true; };
    req.get_ragdoll_linear_damping = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.linear_damping; };
    req.set_ragdoll_angular_damping = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.angular_damping = v; return true; };
    req.get_ragdoll_angular_damping = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.angular_damping; };
    req.apply_ragdoll_impulse = [](void* p, uint32_t, float, float, float, std::string&) {
        ++static_cast<Api9State*>(p)->rag_tuning.impulses_applied; return true;
    };
    req.blast_ragdolls = [](void* p, float, float, float, float radius, float, float,
                            uint32_t& out_applied, std::string& e) {
        if (radius <= 0.0f) { e = "radius must be > 0"; return false; }
        auto& st = *static_cast<Api9State*>(p);
        out_applied = 2u;
        st.rag_tuning.impulses_applied += out_applied;
        return true;
    };
    req.set_destruction_fragility = [](void* p, int32_t v, std::string&) { static_cast<Api9State*>(p)->dest.fragility = v; return true; };
    req.get_destruction_fragility = [](void* p) { return static_cast<Api9State*>(p)->dest.fragility; };
    req.set_destruction_easy_shatter = [](void* p, bool en, std::string&) { static_cast<Api9State*>(p)->dest.easy_shatter = en; return true; };
    req.get_destruction_easy_shatter = [](void* p) { return static_cast<Api9State*>(p)->dest.easy_shatter; };
    req.set_destruction_contact_break_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->dest.contact_break_scale = v; return true; };
    req.get_destruction_contact_break_scale = [](void* p) { return static_cast<Api9State*>(p)->dest.contact_break_scale; };
    req.set_destruction_debris_scatter_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->dest.debris_scatter_scale = v; return true; };
    req.get_destruction_debris_scatter_scale = [](void* p) { return static_cast<Api9State*>(p)->dest.debris_scatter_scale; };
    req.set_destruction_debris_gravity_factor = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->dest.debris_gravity_factor = v; return true; };
    req.get_destruction_debris_gravity_factor = [](void* p) { return static_cast<Api9State*>(p)->dest.debris_gravity_factor; };
    req.set_destruction_debris_linear_damping = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->dest.debris_linear_damping = v; return true; };
    req.get_destruction_debris_linear_damping = [](void* p) { return static_cast<Api9State*>(p)->dest.debris_linear_damping; };
    req.set_destruction_debris_angular_damping = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->dest.debris_angular_damping = v; return true; };
    req.get_destruction_debris_angular_damping = [](void* p) { return static_cast<Api9State*>(p)->dest.debris_angular_damping; };
    req.set_destruction_debris_mass = [](void* p, float v, std::string& e) {
        if (!std::isfinite(v) || (std::fabs(v + 1.0f) > 1e-4f && (v < 0.5f || v > 500.0f))) {
            e = "debris_mass must be -1.0 (vanilla) or in range [0.5, 500.0]";
            return false;
        }
        static_cast<Api9State*>(p)->dest.debris_mass = (v > 0.0f) ? v : -1.0f;
        return true;
    };
    req.get_destruction_debris_mass = [](void* p) { return static_cast<Api9State*>(p)->dest.debris_mass; };
    req.wake_physics_area = [](void*, bool, float cx, float cy, float cz, float radius, std::string& e) {
        if (!std::isfinite(cx) || !std::isfinite(cy) || !std::isfinite(cz) ||
            !std::isfinite(radius) || radius < 0.5f || radius > 200.0f) {
            e = "invalid wake area";
            return false;
        }
        return true;
    };
    req.set_world_gravity_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->dest.world_gravity_scale = v; return true; };
    req.get_world_gravity_scale = [](void* p) { return static_cast<Api9State*>(p)->dest.world_gravity_scale; };
    req.trigger_ragdoll_state_actor = [](void* p, int32_t st_id, uint32_t actor_key, float duration_sec, std::string& e) {
        auto& st = *static_cast<Api9State*>(p);
        if (!st.ragdoll.available) { e = "PARagdollState unavailable"; return false; }
        st.ragdoll.last_preset = st_id;
        st.last_ragdoll_named.clear();
        st.last_ragdoll_actor = actor_key;
        st.last_ragdoll_duration = duration_sec;
        return true;
    };
    req.trigger_ragdoll_named_actor = [](void* p, const std::string& pname, uint32_t actor_key, float duration_sec, std::string& e) {
        auto& st = *static_cast<Api9State*>(p);
        if (!st.ragdoll.available) { e = "named ragdoll preset unavailable"; return false; }
        if (pname != "CustomXmlPreset" && pname != "UpperPulse") {
            e = "unknown ragdoll preset name: " + pname;
            return false;
        }
        st.last_ragdoll_named = pname;
        st.last_ragdoll_actor = actor_key;
        st.last_ragdoll_duration = duration_sec;
        return true;
    };
    req.trigger_living_fall = [](void* p, uint32_t actor_key, float ix, float iy, float iz, bool cliff, std::string& e) {
        auto& st = *static_cast<Api9State*>(p);
        if (!st.ragdoll.available) { e = "living fall unavailable"; return false; }
        st.last_fall_triggered = true;
        st.last_fall_actor = actor_key;
        st.last_fall_ix = ix;
        st.last_fall_iy = iy;
        st.last_fall_iz = iz;
        st.last_fall_cliff = cliff;
        ++st.rag_tuning.living_falls_triggered;
        return true;
    };
    req.set_ragdoll_frame0_death = [](void* p, bool en, std::string&) { static_cast<Api9State*>(p)->rag_tuning.frame0_death_ragdoll = en; return true; };
    req.get_ragdoll_frame0_death = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.frame0_death_ragdoll; };
    req.set_ragdoll_no_kill_animations = [](void* p, bool en, std::string&) { static_cast<Api9State*>(p)->rag_tuning.no_kill_animations = en; return true; };
    req.get_ragdoll_no_kill_animations = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.no_kill_animations; };
    req.set_ragdoll_bypass_fatal = [](void* p, bool en, std::string&) { static_cast<Api9State*>(p)->rag_tuning.bypass_fatal_bleedout = en; return true; };
    req.get_ragdoll_bypass_fatal = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.bypass_fatal_bleedout; };
    req.set_ragdoll_suppress_kill_slowmo = [](void* p, int32_t m, std::string&) { static_cast<Api9State*>(p)->rag_tuning.suppress_kill_slowmo = m; return true; };
    req.get_ragdoll_suppress_kill_slowmo = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.suppress_kill_slowmo; };
    req.set_ragdoll_suppress_finisher_camera = [](void* p, int32_t m, std::string&) { static_cast<Api9State*>(p)->rag_tuning.suppress_finisher_camera = m; return true; };
    req.get_ragdoll_suppress_finisher_camera = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.suppress_finisher_camera; };
    req.set_ragdoll_reduce_hit_reactions = [](void* p, int32_t m, std::string&) { static_cast<Api9State*>(p)->rag_tuning.reduce_hit_reactions = m; return true; };
    req.get_ragdoll_reduce_hit_reactions = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.reduce_hit_reactions; };
    req.set_ragdoll_hit_flinch_enabled = [](void* p, bool en, std::string&) { static_cast<Api9State*>(p)->rag_tuning.hit_flinch_enabled = en; return true; };
    req.get_ragdoll_hit_flinch_enabled = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.hit_flinch_enabled; };
    req.set_ragdoll_hit_flinch_preset = [](void* p, int32_t ps, std::string&) { static_cast<Api9State*>(p)->rag_tuning.hit_flinch_preset = ps; return true; };
    req.get_ragdoll_hit_flinch_preset = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.hit_flinch_preset; };
    req.set_ragdoll_hit_flinch_duration = [](void* p, float d, std::string&) { static_cast<Api9State*>(p)->rag_tuning.hit_flinch_duration = d; return true; };
    req.get_ragdoll_hit_flinch_duration = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.hit_flinch_duration; };
    req.set_ragdoll_hit_flinch_stiffness = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.hit_flinch_stiffness = v; return true; };
    req.get_ragdoll_hit_flinch_stiffness = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.hit_flinch_stiffness; };
    req.set_ragdoll_hit_flinch_impulse = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.hit_flinch_impulse = v; return true; };
    req.get_ragdoll_hit_flinch_impulse = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.hit_flinch_impulse; };
    req.set_ragdoll_hit_flinch_cooldown = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.hit_flinch_cooldown = v; return true; };
    req.get_ragdoll_hit_flinch_cooldown = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.hit_flinch_cooldown; };
    req.set_ragdoll_heavy_hit_trips = [](void* p, bool en, std::string&) { static_cast<Api9State*>(p)->rag_tuning.heavy_hit_trips = en; return true; };
    req.get_ragdoll_heavy_hit_trips = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.heavy_hit_trips; };
    req.set_ragdoll_heavy_hit_min_damage = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.heavy_hit_min_damage = v; return true; };
    req.get_ragdoll_heavy_hit_min_damage = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.heavy_hit_min_damage; };
    req.set_ragdoll_heavy_hit_chance = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.heavy_hit_chance = v; return true; };
    req.get_ragdoll_heavy_hit_chance = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.heavy_hit_chance; };
    req.set_ragdoll_heavy_hit_cooldown = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.heavy_hit_cooldown = v; return true; };
    req.get_ragdoll_heavy_hit_cooldown = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.heavy_hit_cooldown; };
    req.set_ragdoll_heavy_hit_impulse = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.heavy_hit_impulse = v; return true; };
    req.get_ragdoll_heavy_hit_impulse = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.heavy_hit_impulse; };
    req.set_ragdoll_sprint_bump_trips = [](void* p, bool en, std::string&) { static_cast<Api9State*>(p)->rag_tuning.sprint_bump_trips = en; return true; };
    req.get_ragdoll_sprint_bump_trips = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.sprint_bump_trips; };
    req.set_ragdoll_sprint_bump_target = [](void* p, int32_t t, std::string&) { static_cast<Api9State*>(p)->rag_tuning.sprint_bump_target = t; return true; };
    req.get_ragdoll_sprint_bump_target = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.sprint_bump_target; };
    req.set_ragdoll_sprint_bump_min_speed = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.sprint_bump_min_speed = v; return true; };
    req.get_ragdoll_sprint_bump_min_speed = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.sprint_bump_min_speed; };
    req.set_ragdoll_sprint_bump_cooldown = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.sprint_bump_cooldown = v; return true; };
    req.get_ragdoll_sprint_bump_cooldown = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.sprint_bump_cooldown; };
    req.set_ragdoll_sprint_bump_impulse = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.sprint_bump_impulse = v; return true; };
    req.get_ragdoll_sprint_bump_impulse = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.sprint_bump_impulse; };
    req.spawn_actor = [](void* p, const SpawnActorRequest& sreq, std::string&) {
        auto& s = *static_cast<Api9State*>(p);
        for (uint32_t i = 0; i < sreq.count; ++i) {
            SpawnedActorInfo info{};
            info.spawn_owner = sreq.spawn_owner;
            info.actor_key = s.next_spawn_key++;
            info.summon_id = info.actor_key + 1000u;
            info.character_key = sreq.character_key;
            info.ally_group = sreq.ally_group;
            info.pacified = sreq.pacify;
            info.x = sreq.has_pos ? sreq.x : sreq.distance;
            info.y = sreq.has_pos ? sreq.y : 0.0f;
            info.z = sreq.has_pos ? sreq.z : 0.0f;
            if (info.pacified) s.pacified_actors.insert(info.actor_key);
            s.spawned_actors.push_back(info);
        }
        return true;
    };
    req.despawn_owned_actor = [](void* p, uint64_t owner, uint32_t key, std::string& error) {
        auto& state = *static_cast<Api9State*>(p);
        auto& entries = state.spawned_actors;
        const auto target = find_owned_spawn(entries, owner, key);
        if (!target.owner) { error = "spawned actor not found for this script"; return false; }
        state.pacified_actors.erase(target.actor_key);
        entries.erase(std::remove_if(entries.begin(), entries.end(),
            [&](const auto& entry) { return target.matches(entry); }), entries.end());
        return true;
    };
    req.clear_owned_actors = [](void* p, uint64_t owner, uint32_t& out_count, std::string&) {
        auto& state = *static_cast<Api9State*>(p);
        if (state.clear_queue) return state.queue_clear(owner, server_commands::CmdKind::DespawnActor);
        auto& entries = state.spawned_actors;
        const auto before = entries.size();
        const SpawnTarget target{owner};
        for (const auto& a : entries) if (target.matches(a)) state.pacified_actors.erase(a.actor_key);
        entries.erase(std::remove_if(entries.begin(), entries.end(),
            [&](const auto& entry) { return target.matches(entry); }), entries.end());
        out_count = static_cast<uint32_t>(before - entries.size());
        return true;
    };
    req.list_owned_actors = [](void* p, uint64_t owner, std::vector<SpawnedActorInfo>& out) {
        out.clear();
        for (const auto& entry : static_cast<Api9State*>(p)->spawned_actors) {
            if (owner && entry.spawn_owner == owner) out.push_back(entry);
        }
        return true;
    };
    req.spawn_prop = [](void* p, const SpawnPropRequest& preq, std::string& e) {
        auto& s = *static_cast<Api9State*>(p);
        std::string path = preq.prefab_path;
        if (path.empty()) {
            for (const auto& d : s.destructible_catalog) {
                if (d.gimmick_key == preq.gimmick_key) { path = d.prefab_path; break; }
            }
            if (path.empty()) { e = "unknown gimmick_key"; return false; }
        }
        const uint32_t cnt = preq.count ? preq.count : 1u;
        for (uint32_t i = 0; i < cnt; ++i) {
            SpawnedPropInfo info{};
            info.spawn_owner = preq.spawn_owner;
            info.actor_key = s.next_prop_key++;
            info.summon_id = info.actor_key + 1000u;
            info.gimmick_key = preq.gimmick_key;
            info.prefab_path = path;
            info.x = preq.has_pos ? preq.x : preq.distance;
            info.y = preq.has_pos ? preq.y : 0.0f;
            info.z = preq.has_pos ? preq.z : (static_cast<float>(i) * preq.spacing);
            info.yaw_deg = preq.has_yaw ? preq.yaw_deg : 0.0f;
            info.scale = preq.scale;
            if (s.spawned_props.size() >= 128u) {
                auto oldest = std::find_if(s.spawned_props.begin(), s.spawned_props.end(),
                    [&](const auto& entry) { return entry.spawn_owner == info.spawn_owner; });
                if (oldest == s.spawned_props.end()) { e = "prop limit reached"; return false; }
                s.spawned_props.erase(oldest);
            }
            s.spawned_props.push_back(std::move(info));
        }
        return true;
    };
    req.despawn_owned_prop = [](void* p, uint64_t owner, uint32_t key, std::string& error) {
        auto& state = *static_cast<Api9State*>(p);
        auto& entries = state.spawned_props;
        const auto target = find_owned_spawn(entries, owner, key);
        if (!target.owner) { error = "spawned prop not found for this script"; return false; }
        entries.erase(std::remove_if(entries.begin(), entries.end(),
            [&](const auto& entry) { return target.matches(entry); }), entries.end());
        return true;
    };
    req.clear_owned_props = [](void* p, uint64_t owner, uint32_t& out_count, std::string&) {
        auto& state = *static_cast<Api9State*>(p);
        if (state.clear_queue) return state.queue_clear(owner, server_commands::CmdKind::DespawnProp);
        auto& entries = state.spawned_props;
        const auto before = entries.size();
        const SpawnTarget target{owner};
        entries.erase(std::remove_if(entries.begin(), entries.end(),
            [&](const auto& entry) { return target.matches(entry); }), entries.end());
        out_count = static_cast<uint32_t>(before - entries.size());
        return true;
    };
    req.list_owned_props = [](void* p, uint64_t owner, std::vector<SpawnedPropInfo>& out) {
        out.clear();
        for (const auto& entry : static_cast<Api9State*>(p)->spawned_props) {
            if (owner && entry.spawn_owner == owner) out.push_back(entry);
        }
        return true;
    };
    req.list_destructible_props = [](void* p, std::string_view filter, uint32_t limit,
                                     std::vector<DestructiblePropEntry>& out,
                                     uint32_t& out_total, std::string&) {
        auto& s = *static_cast<Api9State*>(p);
        out.clear();
        out_total = 0;
        const uint32_t cap = std::clamp<uint32_t>(limit == 0u ? 64u : limit, 1u, 256u);
        std::string f_low(filter);
        for (char& ch : f_low) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        for (const auto& d : s.destructible_catalog) {
            std::string p_low = d.prefab_path;
            for (char& ch : p_low) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (!f_low.empty() && p_low.find(f_low) == std::string::npos) continue;
            ++out_total;
            if (out.size() < cap) out.push_back(d);
        }
        return true;
    };
    req.set_actor_pacified = [](void* p, uint32_t actor_key, bool enabled, std::string&) {
        auto& s = *static_cast<Api9State*>(p);
        if (enabled) s.pacified_actors.insert(actor_key);
        else s.pacified_actors.erase(actor_key);
        for (auto& a : s.spawned_actors) {
            if (a.actor_key == actor_key) a.pacified = enabled;
        }
        return true;
    };
    req.set_pacify_enemies = [](void* p, bool enabled, std::string&) {
        static_cast<Api9State*>(p)->pacify_enemies = enabled;
        return true;
    };
    req.get_pacify_enemies = [](void* p) { return static_cast<Api9State*>(p)->pacify_enemies; };
    req.set_destruction_damage_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->dest.destruction_damage_scale = v; return true; };
    req.get_destruction_damage_scale = [](void* p) { return static_cast<Api9State*>(p)->dest.destruction_damage_scale; };
    req.set_destruction_one_hit_destroy = [](void* p, bool en, std::string&) { static_cast<Api9State*>(p)->dest.one_hit_destroy = en; return true; };
    req.get_destruction_one_hit_destroy = [](void* p) { return static_cast<Api9State*>(p)->dest.one_hit_destroy; };
    req.set_destruction_chain_reaction_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->dest.chain_reaction_scale = v; return true; };
    req.get_destruction_chain_reaction_scale = [](void* p) { return static_cast<Api9State*>(p)->dest.chain_reaction_scale; };
    req.set_destruction_debris_no_cull = [](void* p, bool en, std::string&) { static_cast<Api9State*>(p)->dest.debris_no_cull = en; return true; };
    req.get_destruction_debris_no_cull = [](void* p) { return static_cast<Api9State*>(p)->dest.debris_no_cull; };
    req.set_destruction_debris_restitution = [](void* p, float v, std::string& e) {
        if (!std::isfinite(v) || (std::fabs(v + 1.0f) > 1e-4f && (v < 0.0f || v > 0.98f))) { e = "bad restitution"; return false; }
        static_cast<Api9State*>(p)->dest.debris_restitution = (std::fabs(v + 1.0f) <= 1e-4f) ? -1.0f : v;
        return true;
    };
    req.get_destruction_debris_restitution = [](void* p) { return static_cast<Api9State*>(p)->dest.debris_restitution; };
    req.set_destruction_debris_friction = [](void* p, float v, std::string& e) {
        if (!std::isfinite(v) || (std::fabs(v + 1.0f) > 1e-4f && (v < 0.0f || v > 4.0f))) { e = "bad friction"; return false; }
        static_cast<Api9State*>(p)->dest.debris_friction = (std::fabs(v + 1.0f) <= 1e-4f) ? -1.0f : v;
        return true;
    };
    req.get_destruction_debris_friction = [](void* p) { return static_cast<Api9State*>(p)->dest.debris_friction; };
    req.set_destruction_debris_max_linear_speed = [](void* p, float v, std::string& e) {
        if (!std::isfinite(v) || (std::fabs(v + 1.0f) > 1e-4f && (v < 1.0f || v > 500.0f))) { e = "bad max linear speed"; return false; }
        static_cast<Api9State*>(p)->dest.debris_max_linear_speed = (std::fabs(v + 1.0f) <= 1e-4f) ? -1.0f : v;
        return true;
    };
    req.get_destruction_debris_max_linear_speed = [](void* p) { return static_cast<Api9State*>(p)->dest.debris_max_linear_speed; };
    req.set_destruction_debris_max_angular_speed = [](void* p, float v, std::string& e) {
        if (!std::isfinite(v) || (std::fabs(v + 1.0f) > 1e-4f && (v < 1.0f || v > 500.0f))) { e = "bad max angular speed"; return false; }
        static_cast<Api9State*>(p)->dest.debris_max_angular_speed = (std::fabs(v + 1.0f) <= 1e-4f) ? -1.0f : v;
        return true;
    };
    req.get_destruction_debris_max_angular_speed = [](void* p) { return static_cast<Api9State*>(p)->dest.debris_max_angular_speed; };
    req.set_destruction_debris_density = [](void* p, float v, std::string& e) {
        if (!std::isfinite(v) || (std::fabs(v + 1.0f) > 1e-4f && (v < 0.01f || v > 100.0f))) { e = "bad density"; return false; }
        static_cast<Api9State*>(p)->dest.debris_density = (std::fabs(v + 1.0f) <= 1e-4f) ? -1.0f : v;
        return true;
    };
    req.get_destruction_debris_density = [](void* p) { return static_cast<Api9State*>(p)->dest.debris_density; };
    req.set_destruction_unlock_disabled = [](void* p, int32_t m, std::string& e) {
        if (m < 0 || m > 2) { e = "bad unlock_disabled_destructibles"; return false; }
        auto& st = *static_cast<Api9State*>(p);
        st.dest.unlock_disabled_destructibles = m;
        if (m > 0) ++st.dest.disabled_destructibles_unlocked;
        return true;
    };
    req.get_destruction_unlock_disabled = [](void* p) { return static_cast<Api9State*>(p)->dest.unlock_disabled_destructibles; };
    req.set_air_density = [](void* p, float v, std::string& e) {
        if (!std::isfinite(v) || (std::fabs(v + 1.0f) > 1e-4f && (v < 0.0f || v > 20.0f))) { e = "bad air density"; return false; }
        static_cast<Api9State*>(p)->dest.air_density = (std::fabs(v + 1.0f) <= 1e-4f) ? -1.0f : v;
        return true;
    };
    req.get_air_density = [](void* p) { return static_cast<Api9State*>(p)->dest.air_density; };
    req.break_radius = [](void* p, bool, float cx, float cy, float cz, float radius, int32_t level, std::string& e) {
        if (!std::isfinite(cx) || !std::isfinite(cy) || !std::isfinite(cz) ||
            !std::isfinite(radius) || radius < 0.5f || radius > 50.0f || level < 1 || level > 10) {
            e = "invalid break_radius"; return false;
        }
        ++static_cast<Api9State*>(p)->dest.radial_breaks_triggered;
        return true;
    };
    req.blast_bodies = [](void* p, bool, float cx, float cy, float cz, float radius, float strength,
                          float upward, float max_vel, bool affect_debris, bool affect_ragdolls,
                          uint32_t& out_count, std::string& e) {
        if (!std::isfinite(cx) || !std::isfinite(cy) || !std::isfinite(cz) ||
            !std::isfinite(radius) || radius < 0.5f || radius > 100.0f ||
            !std::isfinite(strength) || strength < 0.0f || strength > 200.0f ||
            !std::isfinite(upward) || upward < -100.0f || upward > 150.0f ||
            !std::isfinite(max_vel) || max_vel < 1.0f || max_vel > 500.0f) {
            e = "invalid blast_bodies"; return false;
        }
        out_count = (affect_debris || affect_ragdolls) ? 4u : 0u;
        static_cast<Api9State*>(p)->rag_tuning.bodies_blasted += out_count;
        return true;
    };
    req.vortex_step = [](void* p, bool, float cx, float cy, float cz, float radius,
                         float pull, float swirl, float lift, float max_vel,
                         uint32_t& out_count, std::string& e) {
        if (!std::isfinite(cx) || !std::isfinite(cy) || !std::isfinite(cz) ||
            !std::isfinite(radius) || radius < 0.5f || radius > 100.0f ||
            !std::isfinite(pull) || !std::isfinite(swirl) || !std::isfinite(lift) ||
            !std::isfinite(max_vel) || max_vel < 1.0f || max_vel > 500.0f) {
            e = "invalid vortex_step"; return false;
        }
        out_count = 3u;
        static_cast<Api9State*>(p)->rag_tuning.bodies_blasted += out_count;
        return true;
    };
    req.antigrav_pulse = [](void* p, bool, float cx, float cy, float cz, float radius,
                            float lift_vel, float duration_sec, float spin_vel,
                            uint32_t& out_count, std::string& e) {
        if (!std::isfinite(cx) || !std::isfinite(cy) || !std::isfinite(cz) ||
            !std::isfinite(radius) || radius < 0.5f || radius > 100.0f ||
            !std::isfinite(lift_vel) || !std::isfinite(duration_sec) ||
            duration_sec < 0.1f || duration_sec > 60.0f || !std::isfinite(spin_vel)) {
            e = "invalid antigrav_pulse"; return false;
        }
        out_count = 2u;
        static_cast<Api9State*>(p)->rag_tuning.bodies_blasted += out_count;
        return true;
    };
    req.apply_bone_impulse = [](void* p, uint32_t, const std::string& bone_name, bool has_world_point,
                                float px, float py, float pz, float dx, float dy, float dz,
                                float mag, bool, std::string& e) {
        if ((!has_world_point && bone_name.empty()) ||
            (has_world_point && (!std::isfinite(px) || !std::isfinite(py) || !std::isfinite(pz))) ||
            !std::isfinite(dx) || !std::isfinite(dy) || !std::isfinite(dz) ||
            !std::isfinite(mag) || mag < 0.0f || mag > 500.0f) {
            e = "invalid apply_bone_impulse"; return false;
        }
        ++static_cast<Api9State*>(p)->rag_tuning.bone_impulses_applied;
        return true;
    };
    req.set_ragdoll_hit_reaction_duration_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.hit_reaction_duration_scale = v; return true; };
    req.get_ragdoll_hit_reaction_duration_scale = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.hit_reaction_duration_scale; };
    req.set_ragdoll_hit_pushback_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.hit_pushback_scale = v; return true; };
    req.get_ragdoll_hit_pushback_scale = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.hit_pushback_scale; };
    req.set_ragdoll_disable_finisher_grabs = [](void* p, int32_t m, std::string&) { static_cast<Api9State*>(p)->rag_tuning.disable_finisher_grabs = m; return true; };
    req.get_ragdoll_disable_finisher_grabs = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.disable_finisher_grabs; };
    req.set_ragdoll_finisher_hp_threshold = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.finisher_hp_threshold = v; return true; };
    req.get_ragdoll_finisher_hp_threshold = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.finisher_hp_threshold; };
    req.set_ragdoll_player_hitstop_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.player_hitstop_scale = v; return true; };
    req.get_ragdoll_player_hitstop_scale = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.player_hitstop_scale; };
    req.set_ragdoll_npc_hitstop_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.npc_hitstop_scale = v; return true; };
    req.get_ragdoll_npc_hitstop_scale = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.npc_hitstop_scale; };
    req.set_ragdoll_player_attack_anim_speed = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.player_attack_anim_speed = v; return true; };
    req.get_ragdoll_player_attack_anim_speed = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.player_attack_anim_speed; };
    req.set_ragdoll_player_recovery_speed = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.player_recovery_speed = v; return true; };
    req.get_ragdoll_player_recovery_speed = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.player_recovery_speed; };
    req.set_ragdoll_npc_hit_reaction_speed = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.npc_hit_reaction_speed = v; return true; };
    req.get_ragdoll_npc_hit_reaction_speed = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.npc_hit_reaction_speed; };
    req.set_ragdoll_attack_cancel_window_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.attack_cancel_window_scale = v; return true; };
    req.get_ragdoll_attack_cancel_window_scale = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.attack_cancel_window_scale; };
    req.set_ragdoll_suppress_combat_camera_lock = [](void* p, bool en, std::string&) { static_cast<Api9State*>(p)->rag_tuning.suppress_combat_camera_lock = en; return true; };
    req.get_ragdoll_suppress_combat_camera_lock = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.suppress_combat_camera_lock; };
    req.set_ragdoll_suppress_forced_attack_rotation = [](void* p, bool en, std::string&) { static_cast<Api9State*>(p)->rag_tuning.suppress_forced_attack_rotation = en; return true; };
    req.get_ragdoll_suppress_forced_attack_rotation = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.suppress_forced_attack_rotation; };
    req.set_ragdoll_motor_tau_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.motor_tau_scale = v; return true; };
    req.get_ragdoll_motor_tau_scale = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.motor_tau_scale; };
    req.set_ragdoll_motor_damping_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.motor_damping_scale = v; return true; };
    req.get_ragdoll_motor_damping_scale = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.motor_damping_scale; };
    req.set_ragdoll_motor_max_force_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.motor_max_force_scale = v; return true; };
    req.get_ragdoll_motor_max_force_scale = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.motor_max_force_scale; };
    req.set_ragdoll_hierarchy_gain_scale = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.hierarchy_gain_scale = v; return true; };
    req.get_ragdoll_hierarchy_gain_scale = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.hierarchy_gain_scale; };
    req.set_ragdoll_impulse_mode = [](void* p, int32_t m, std::string&) { static_cast<Api9State*>(p)->rag_tuning.impulse_mode = m; return true; };
    req.get_ragdoll_impulse_mode = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.impulse_mode; };
    req.set_ragdoll_directional_falloff = [](void* p, float v, std::string& e) {
        if (!std::isfinite(v) || (std::fabs(v + 1.0f) > 1e-4f && (v < 0.0f || v > 1.0f))) { e = "bad directional_falloff"; return false; }
        static_cast<Api9State*>(p)->rag_tuning.directional_falloff = (std::fabs(v + 1.0f) <= 1e-4f) ? -1.0f : v;
        return true;
    };
    req.get_ragdoll_directional_falloff = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.directional_falloff; };
    req.set_ragdoll_point_falloff = [](void* p, float v, std::string& e) {
        if (!std::isfinite(v) || (std::fabs(v + 1.0f) > 1e-4f && (v < 0.0f || v > 1.0f))) { e = "bad point_falloff"; return false; }
        static_cast<Api9State*>(p)->rag_tuning.point_falloff = (std::fabs(v + 1.0f) <= 1e-4f) ? -1.0f : v;
        return true;
    };
    req.get_ragdoll_point_falloff = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.point_falloff; };
    req.set_ragdoll_corpse_piling = [](void* p, bool en, std::string&) { static_cast<Api9State*>(p)->rag_tuning.corpse_piling = en; return true; };
    req.get_ragdoll_corpse_piling = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.corpse_piling; };
    req.set_ragdoll_debris_hits_ragdolls = [](void* p, bool en, std::string&) { static_cast<Api9State*>(p)->rag_tuning.debris_hits_ragdolls = en; return true; };
    req.get_ragdoll_debris_hits_ragdolls = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.debris_hits_ragdolls; };
    req.set_ragdoll_debris_hits_npcs = [](void* p, bool en, std::string&) { static_cast<Api9State*>(p)->rag_tuning.debris_hits_npcs = en; return true; };
    req.get_ragdoll_debris_hits_npcs = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.debris_hits_npcs; };
    req.set_ragdoll_corpses_hit_npcs = [](void* p, bool en, std::string&) { static_cast<Api9State*>(p)->rag_tuning.corpses_hit_npcs = en; return true; };
    req.get_ragdoll_corpses_hit_npcs = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.corpses_hit_npcs; };
    req.set_ragdoll_bowling_trip_threshold = [](void* p, float v, std::string&) { static_cast<Api9State*>(p)->rag_tuning.bowling_trip_threshold = v; return true; };
    req.get_ragdoll_bowling_trip_threshold = [](void* p) { return static_cast<Api9State*>(p)->rag_tuning.bowling_trip_threshold; };

    {
        Host host(fake.api, v9_dir, req, configured_limits(fake.api));
        CHECK(host.start());
        fake.send(BSX_EVENT_PLUGINS_LOADED);
        fake.frame(1);
        bsx_world_ready_event wr{sizeof wr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        fake.send(BSX_EVENT_WORLD_READY, &wr);
        fake.frame(2);
        on(host, 1);
        CHECK(fake.logged("api9_phase1_ok"));
        CHECK(fake.logged("api9_phase2_ok"));
        CHECK(fake.logged("api9_phase3_ok"));
        CHECK(std::fabs(st.rig.distance_scale - 1.65f) < 0.01f);
        CHECK(std::fabs(st.dist_hook - 1.2f) < 0.01f);
        CHECK(std::fabs(st.turn_hook - 1.25f) < 0.01f);
        CHECK(std::fabs(st.pad_hook - 1.3f) < 0.01f);
        CHECK(std::fabs(st.gp.sensitivity_x - 1.9f) < 0.01f);
        CHECK(std::fabs(st.gp.inner_deadzone - 0.05f) < 0.01f);
        CHECK(st.hud_lb == false);
        CHECK(st.hud_float_writes == 1);
        CHECK(st.hud_classes.size() == 2u && st.hud_classes[0].second == "OldHUD" && st.hud_classes[1].second == "TempClass");
        CHECK(std::fabs(st.blood.decal_lifetime_scale - 6.0f) < 0.01f);
        CHECK(std::fabs(st.blood.splatter_scale - 1.9f) < 0.01f);
        CHECK(std::fabs(st.blood.pool_lifetime_scale - 9.5f) < 0.01f);
        CHECK(st.blood.max_body_decals == 20);
        CHECK(st.blood.player_only == true);
        CHECK(std::fabs(st.blood.droplet_count_scale - 2.5f) < 0.01f);
        CHECK(std::fabs(st.blood.spray_velocity_scale - 1.5f) < 0.01f);
        CHECK(std::fabs(st.blood.gravity_scale - 0.7f) < 0.01f);
        CHECK(std::fabs(st.blood.sim_speed_scale - 1.3f) < 0.01f);
        CHECK(std::fabs(st.blood.opacity_scale - 1.2f) < 0.01f);
        CHECK(st.blood.decal_all_surfaces == true);
        CHECK(std::fabs(st.blood.wetness_duration_scale - 7.0f) < 0.01f);
        CHECK(std::fabs(st.blood_decal_hook - 1.5f) < 0.01f);
        CHECK(std::fabs(st.blood_splat_hook - 1.2f) < 0.01f);
        CHECK(st.dest.max_pieces == 180000);
        CHECK(st.dest.full_physics_debris == true);
        CHECK(st.dest.fragility == 7);
        CHECK(st.dest.easy_shatter == true);
        CHECK(std::fabs(st.dest.contact_break_scale - 4.0f) < 0.01f);
        CHECK(std::fabs(st.dest.debris_scatter_scale - 2.5f) < 0.01f);
        CHECK(std::fabs(st.dest.world_gravity_scale - 0.5f) < 0.01f);
        CHECK(std::fabs(st.dest_hook - 2.0f) < 0.01f);
        CHECK(st.npc_col == false);
        CHECK(std::fabs(st.rag_tuning.impulse_scale - 1.8f) < 0.01f);
        CHECK(std::fabs(st.rag_tuning.upward_lift - 3.5f) < 0.01f);
        CHECK(st.rag_tuning.instant_free_fall == true);
        CHECK(std::fabs(st.rag_tuning.motor_stiffness - 0.35f) < 0.01f);
        CHECK(st.rag_tuning.never_freeze == true);
        CHECK(st.rag_tuning.unclamp_speed == true);
        CHECK(std::fabs(st.rag_tuning.death_launch_scale - 2.8f) < 0.01f);
        CHECK(std::fabs(st.rag_tuning.gravity_factor - 0.55f) < 0.01f);
        CHECK(std::fabs(st.rag_tuning.linear_damping - 0.35f) < 0.01f);
        CHECK(std::fabs(st.rag_tuning.angular_damping - 0.45f) < 0.01f);
        CHECK(st.rag_tuning.impulses_applied >= 3u);
        CHECK(st.rag_tuning.max_dead_bodies == 75);
    }
    // Host shutdown must automatically revert every override and hook back to engine defaults.
    CHECK(std::fabs(st.rig.distance_scale - 1.0f) < 0.01f);
    CHECK(std::fabs(st.dist_hook - 1.0f) < 0.01f);
    CHECK(std::fabs(st.turn_hook - 1.0f) < 0.01f);
    CHECK(std::fabs(st.pad_hook - 1.0f) < 0.01f);
    CHECK(std::fabs(st.gp.sensitivity_x - 1.0f) < 0.01f);
    CHECK(!st.gp.has_inner_deadzone && std::fabs(st.gp.inner_deadzone - 0.15f) < 0.01f);
    CHECK(st.hud_lb == true);
    CHECK(std::fabs(st.hud_lb_scale - 1.0f) < 0.01f);
    CHECK(st.hud_classes.size() == 1u && st.hud_classes[0].second == "OldHUD");
    for (const auto& e : st.hud_elems) {
        CHECK(!e.has_override && e.visible);
    }
    CHECK(std::fabs(st.blood.decal_lifetime_scale - 1.0f) < 0.01f);
    CHECK(std::fabs(st.blood.splatter_scale - 1.0f) < 0.01f);
    CHECK(std::fabs(st.blood.pool_lifetime_scale - 1.0f) < 0.01f);
    CHECK(st.blood.max_body_decals == 6);
    CHECK(std::fabs(st.blood.droplet_count_scale - 1.0f) < 0.01f);
    CHECK(std::fabs(st.blood.spray_velocity_scale - 1.0f) < 0.01f);
    CHECK(std::fabs(st.blood.gravity_scale - 1.0f) < 0.01f);
    CHECK(std::fabs(st.blood.sim_speed_scale - 1.0f) < 0.01f);
    CHECK(std::fabs(st.blood.opacity_scale - 1.0f) < 0.01f);
    CHECK(!st.blood.decal_all_surfaces);
    CHECK(std::fabs(st.blood.wetness_duration_scale - 1.0f) < 0.01f);
    CHECK(!st.blood.player_only && !st.blood.npc_only);
    CHECK(std::fabs(st.blood_decal_hook - 1.0f) < 0.01f);
    CHECK(std::fabs(st.blood_splat_hook - 1.0f) < 0.01f);
    CHECK(!st.dest.persistent && !st.dest.full_physics_debris && st.dest.max_pieces == 100000);
    CHECK(st.dest.fragility == 0 && !st.dest.easy_shatter &&
          std::fabs(st.dest.contact_break_scale - 1.0f) < 0.01f &&
          std::fabs(st.dest.debris_scatter_scale - 1.0f) < 0.01f &&
          std::fabs(st.dest.debris_gravity_factor - 1.0f) < 0.01f &&
          st.dest.debris_linear_damping < 0.0f &&
          st.dest.debris_angular_damping < 0.0f &&
          st.dest.debris_mass < 0.0f &&
          std::fabs(st.dest.world_gravity_scale - 1.0f) < 0.01f);
    CHECK(std::fabs(st.dest.lifetime_scale - 1.0f) < 0.01f);
    CHECK(std::fabs(st.dest_hook - 1.0f) < 0.01f);
    CHECK(st.npc_col == true);
    CHECK(std::fabs(st.rag_tuning.impulse_scale - 1.0f) < 0.01f);
    CHECK(std::fabs(st.rag_tuning.horizontal_scale - 1.0f) < 0.01f);
    CHECK(std::fabs(st.rag_tuning.upward_lift) < 0.01f);
    CHECK(std::fabs(st.rag_tuning.velocity_scale - 1.0f) < 0.01f);
    CHECK(std::fabs(st.rag_tuning.transition_scale - 1.0f) < 0.01f);
    CHECK(st.rag_tuning.instant_free_fall == false);
    CHECK(std::fabs(st.rag_tuning.motor_stiffness - 1.0f) < 0.01f);
    CHECK(st.rag_tuning.never_freeze == false && st.rag_tuning.unclamp_speed == false);
    CHECK(std::fabs(st.rag_tuning.death_launch_scale - 1.0f) < 0.01f);
    CHECK(std::fabs(st.rag_tuning.gravity_factor - 1.0f) < 0.01f);
    CHECK(st.rag_tuning.linear_damping < 0.0f && st.rag_tuning.angular_damping < 0.0f);
    CHECK(std::fabs(st.rag_tuning.corpse_lifetime_sec - 10.0f) < 0.01f);
    CHECK(st.rag_tuning.max_dead_bodies == 30);
    CHECK(st.rag_tuning.frame0_death_ragdoll == false);
    CHECK(st.rag_tuning.no_kill_animations == false);
    CHECK(st.rag_tuning.bypass_fatal_bleedout == false);
    CHECK(st.rag_tuning.suppress_kill_slowmo == 0);
    CHECK(st.rag_tuning.suppress_finisher_camera == 0);
    CHECK(st.rag_tuning.reduce_hit_reactions == 0);
    CHECK(st.rag_tuning.hit_flinch_enabled == false);
    CHECK(st.rag_tuning.hit_flinch_preset == 7);
    CHECK(st.rag_tuning.heavy_hit_trips == false);
    CHECK(st.rag_tuning.sprint_bump_trips == false);
    CHECK(st.rag_tuning.sprint_bump_target == 0);

    // 3. Ragdoll trigger accepts built-in preset names, PARagdollState 0..16, enum names, XML preset names,
    //    and game.physics.trigger_fall triggers native living falls for player or NPCs.
    st.ragdoll = {true, {0, 1, 2, 3, 4, 5, 6}, -1};
    const auto rag_dir = root / "v9_ragdoll";
    script(rag_dir, "rag", R"lua(
        bsx.on('world_ready', function()
            local r = game.physics.ragdoll_state()
            assert(r.available and #r.observed_presets == 7)
            assert(game.physics.trigger_ragdoll("die"))
            assert(game.physics.ragdoll_state().last_preset == 4)
            assert(game.physics.trigger_ragdoll("off"))
            assert(game.physics.ragdoll_state().last_preset == 6)
            assert(game.physics.trigger_ragdoll("upper_additive_pulse", 4242, 0.3))
            assert(game.physics.ragdoll_state().last_preset == 7)
            assert(game.physics.trigger_ragdoll("upper_body_spring", 4242, 0.4))
            assert(game.physics.ragdoll_state().last_preset == 8)
            assert(game.physics.trigger_ragdoll(10, 4242, 0.5))
            assert(game.physics.ragdoll_state().last_preset == 10)
            assert(game.physics.trigger_ragdoll("CustomXmlPreset", 4242, 1.0))
            local bad_xml, bad_xml_err = game.physics.trigger_ragdoll("DoesNotExist")
            assert(not bad_xml and bad_xml_err)
            assert(game.physics.trigger_ragdoll("dynamic", 4242, 3.5))
            assert(game.physics.ragdoll_state().last_preset == 1)
            assert(game.physics.trigger_fall(4242, { ix = 1.0, iy = 1.0, iz = 0.0, cliff_fall = false }))
            assert(game.physics.trigger_fall(4242, { ix = 4.0, iy = 2.0, iz = -1.0 }))
            local bad_fall, bad_fall_err = game.physics.trigger_fall("bad_arg")
            assert(not bad_fall and bad_fall_err)
            bsx.log('ragdoll_ok')
        end)
    )lua", R"({"name":"RagTest","version":"1.0.0","lua_api":9,"changes":true,"uses":["physics","server_commands"]})");
    {
        Fake f2;
        f2.settings["HotReload"] = 0;
        const auto s2 = Directory(rag_dir / "rag").changes_snapshot();
        f2.settings["Changes/rag"] = 1;
        f2.strings["Changes.SHA256/rag"] = changes_fingerprint(s2);
        f2.settings["ServerCommands"] = 1;
        Host host(f2.api, rag_dir, req, configured_limits(f2.api));
        CHECK(host.start());
        f2.send(BSX_EVENT_PLUGINS_LOADED);
        f2.frame(1);
        bsx_world_ready_event wr{sizeof wr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        f2.send(BSX_EVENT_WORLD_READY, &wr);
        f2.frame(2);
        on(host, 1);
        CHECK(f2.logged("ragdoll_ok"));
        CHECK(st.last_ragdoll_actor == 4242u);
        CHECK(std::fabs(st.last_ragdoll_duration - 3.5f) < 0.01f);
        CHECK(st.last_fall_triggered == true);
        CHECK(st.last_fall_actor == 4242u);
        CHECK(std::fabs(st.last_fall_ix - 4.0f) < 0.01f);
        CHECK(std::fabs(st.last_fall_iy - 2.0f) < 0.01f);
        CHECK(std::fabs(st.last_fall_iz + 1.0f) < 0.01f);
        CHECK(st.last_fall_cliff == true);
    }

    // 4. Regression test: pausing/disabling a HUD script via :pause / :pause-all immediately
    // reverts its HUD element overrides, letterbox, and class overrides, and :resume restores them.
    const auto pause_dir = root / "v9_hud_pause";
    script(pause_dir, "hud_a", R"lua(
        bsx.on('world_ready', function()
            assert(game.ui.set_letterbox(false, 0.0))
            assert(game.ui.set_hud_element('MinimapView', false))
            bsx.log('hud_a_ready')
        end)
    )lua", R"({"name":"HudA","version":"1.0.0","lua_api":9,"changes":true,"uses":["hud","server_commands"]})");
    script(pause_dir, "hud_b", R"lua(
        bsx.on('world_ready', function()
            assert(game.ui.set_hud_element('MinimapView', false))
            assert(game.ui.set_hud_element('StatusGaugeView', false))
            assert(game.ui.add_class('StatusGaugeView', 'CompactHUD'))
            bsx.log('hud_b_ready')
        end)
    )lua", R"({"name":"HudB","version":"1.0.0","lua_api":9,"changes":true,"uses":["hud","server_commands"]})");
    st.hud_elems = {
        {"MinimapView", true, false, true},
        {"StatusGaugeView", true, false, true},
    };
    st.hud_classes.clear();
    st.hud_lb = true;
    st.hud_lb_scale = 1.0f;
    st.hud_clear_calls = 0;
    st.hud_remove_class_calls = 0;
    auto find_elem = [&](std::string_view name) -> const HudElementState& {
        for (const auto& e : st.hud_elems) if (e.name == name) return e;
        CHECK(false);
        return st.hud_elems.front();
    };
    auto has_class = [&](std::string_view elem, std::string_view cls) -> bool {
        for (const auto& kv : st.hud_classes) if (kv.first == elem && kv.second == cls) return true;
        return false;
    };
    int remove_calls_while_paused = 0;
    {
        Fake fp;
        fp.settings["HotReload"] = 0;
        fp.settings["ServerCommands"] = 1;
        const auto sa = Directory(pause_dir / "hud_a").changes_snapshot();
        fp.settings["Changes/hud_a"] = 1;
        fp.strings["Changes.SHA256/hud_a"] = changes_fingerprint(sa);
        const auto sb = Directory(pause_dir / "hud_b").changes_snapshot();
        fp.settings["Changes/hud_b"] = 1;
        fp.strings["Changes.SHA256/hud_b"] = changes_fingerprint(sb);

        Host host(fp.api, pause_dir, req, configured_limits(fp.api));
        CHECK(host.start());
        fp.send(BSX_EVENT_PLUGINS_LOADED);
        fp.frame(1);
        bsx_world_ready_event wr{sizeof wr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        fp.send(BSX_EVENT_WORLD_READY, &wr);
        fp.frame(2);
        on(host, 2);
        CHECK(fp.logged("hud_a_ready"));
        CHECK(fp.logged("hud_b_ready"));
        CHECK(st.hud_lb == false && std::fabs(st.hud_lb_scale) < 0.01f);
        CHECK(find_elem("MinimapView").has_override && !find_elem("MinimapView").visible);
        CHECK(find_elem("StatusGaugeView").has_override && !find_elem("StatusGaugeView").visible);
        CHECK(has_class("StatusGaugeView", "CompactHUD"));

        auto* con = host.console_service();
        CHECK(con != nullptr);

        // Pausing hud_b immediately restores StatusGaugeView and removes CompactHUD,
        // while MinimapView stays hidden because active hud_a still overrides it.
        CHECK(con->submit(con->context, ":pause hud_b", 12) == 1);
        fp.frame(3);
        CHECK(!find_elem("StatusGaugeView").has_override && find_elem("StatusGaugeView").visible);
        CHECK(!has_class("StatusGaugeView", "CompactHUD"));
        CHECK(find_elem("MinimapView").has_override && !find_elem("MinimapView").visible);
        CHECK(st.hud_lb == false);
        CHECK(st.hud_clear_calls >= 1);

        // Pausing hud_a immediately restores MinimapView and cutscene letterbox.
        CHECK(con->submit(con->context, ":pause hud_a", 12) == 1);
        fp.frame(4);
        CHECK(!find_elem("MinimapView").has_override && find_elem("MinimapView").visible);
        CHECK(st.hud_lb == true && std::fabs(st.hud_lb_scale - 1.0f) < 0.01f);

        // Resuming hud_b re-applies its element and class overrides.
        CHECK(con->submit(con->context, ":resume hud_b", 13) == 1);
        fp.frame(5);
        CHECK(find_elem("MinimapView").has_override && !find_elem("MinimapView").visible);
        CHECK(find_elem("StatusGaugeView").has_override && !find_elem("StatusGaugeView").visible);
        CHECK(has_class("StatusGaugeView", "CompactHUD"));

        // Bulk pause-all reverts everything again cleanly.
        CHECK(con->submit(con->context, ":pause-all", 10) == 1);
        fp.frame(6);
        CHECK(!find_elem("MinimapView").has_override && find_elem("MinimapView").visible);
        CHECK(!find_elem("StatusGaugeView").has_override && find_elem("StatusGaugeView").visible);
        CHECK(!has_class("StatusGaugeView", "CompactHUD"));
        remove_calls_while_paused = st.hud_remove_class_calls;
    }
    // Shutting down while paused must not double-undo already-suspended class overrides.
    CHECK(st.hud_remove_class_calls == remove_calls_while_paused);
    CHECK(!find_elem("MinimapView").has_override && find_elem("MinimapView").visible);
    CHECK(!find_elem("StatusGaugeView").has_override && find_elem("StatusGaugeView").visible);
    CHECK(st.hud_lb == true && std::fabs(st.hud_lb_scale - 1.0f) < 0.01f);

    // 5. Pause and unload revert for blood, destruction, world gravity, NPC collision,
    //    ragdoll tuning, Stage 1-3 realism flags, and game.world.set_pacify_enemies.
    st.blood = BloodSettingsConfig{};
    st.dest = DestructionSettingsConfig{};
    st.npc_col = true;
    st.rag_tuning = RagdollTuningConfig{true, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f, 10.0f, 30, 0u, 0u, false, 1.0f};
    st.spawned_actors.clear();
    st.pacified_actors.clear();
    st.pacify_enemies = false;

    const auto phys_rev_dir = root / "v9_phys_revert";
    script(phys_rev_dir, "phys_rev", R"lua(
        bsx.on('world_ready', function()
            assert(game.blood.set_settings({
                decal_lifetime_scale = 4.5,
                pool_lifetime_scale = 8.0,
                max_body_decals = 24,
                droplet_count_scale = 2.4,
                wetness_duration_scale = 5.0,
                decal_all_surfaces = true,
            }))
            assert(game.physics.set_destruction({
                persistent = true,
                full_physics_debris = true,
                max_pieces = 320000,
                fragility = 6,
                easy_shatter = true,
                contact_break_scale = 3.0,
                debris_scatter_scale = 2.0,
                world_gravity_scale = 0.7,
            }))
            assert(game.physics.set_npc_collision(false))
            assert(game.physics.set_ragdoll_tuning({
                instant_free_fall = true,
                motor_stiffness = 0.35,
                never_freeze = true,
                unclamp_speed = true,
                death_launch_scale = 2.0,
                gravity_factor = 0.8,
                frame0_death_ragdoll = true,
                no_kill_animations = true,
                bypass_fatal_bleedout = true,
                suppress_kill_slowmo = 1,
                suppress_finisher_camera = 2,
                hit_flinch_enabled = true,
                heavy_hit_trips = true,
                sprint_bump_trips = true,
            }))
            assert(game.world.set_pacify_enemies(true))
            bsx.log('phys_rev_ready')
        end)
    )lua", R"({"name":"PhysRevert","version":"1.0.0","lua_api":9,"changes":true,"uses":["blood","physics","world","server_commands"]})");
    {
        Fake fr;
        fr.settings["HotReload"] = 0;
        fr.settings["ServerCommands"] = 1;
        const auto sr = Directory(phys_rev_dir / "phys_rev").changes_snapshot();
        fr.settings["Changes/phys_rev"] = 1;
        fr.strings["Changes.SHA256/phys_rev"] = changes_fingerprint(sr);

        Host host(fr.api, phys_rev_dir, req, configured_limits(fr.api));
        CHECK(host.start());
        fr.send(BSX_EVENT_PLUGINS_LOADED);
        fr.frame(1);
        bsx_world_ready_event wr{sizeof wr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        fr.send(BSX_EVENT_WORLD_READY, &wr);
        fr.frame(2);
        on(host, 1);
        CHECK(fr.logged("phys_rev_ready"));
        CHECK(std::fabs(st.blood.decal_lifetime_scale - 4.5f) < 0.01f);
        CHECK(st.blood.max_body_decals == 24);
        CHECK(st.blood.decal_all_surfaces == true);
        CHECK(st.dest.persistent == true);
        CHECK(st.dest.full_physics_debris == true);
        CHECK(st.dest.max_pieces == 320000);
        CHECK(st.dest.fragility == 6);
        CHECK(st.dest.easy_shatter == true);
        CHECK(std::fabs(st.dest.contact_break_scale - 3.0f) < 0.01f);
        CHECK(std::fabs(st.dest.debris_scatter_scale - 2.0f) < 0.01f);
        CHECK(std::fabs(st.dest.world_gravity_scale - 0.7f) < 0.01f);
        CHECK(st.npc_col == false);
        CHECK(st.rag_tuning.instant_free_fall == true);
        CHECK(st.rag_tuning.frame0_death_ragdoll == true);
        CHECK(st.rag_tuning.no_kill_animations == true);
        CHECK(st.rag_tuning.bypass_fatal_bleedout == true);
        CHECK(st.rag_tuning.suppress_kill_slowmo == 1);
        CHECK(st.rag_tuning.suppress_finisher_camera == 2);
        CHECK(st.rag_tuning.hit_flinch_enabled == true);
        CHECK(st.rag_tuning.heavy_hit_trips == true);
        CHECK(st.rag_tuning.sprint_bump_trips == true);
        CHECK(st.pacify_enemies == true);

        auto* con = host.console_service();
        CHECK(con != nullptr);
        CHECK(con->submit(con->context, ":pause phys_rev", 15) == 1);
        fr.frame(3);
        CHECK(std::fabs(st.blood.decal_lifetime_scale - 1.0f) < 0.01f);
        CHECK(std::fabs(st.blood.pool_lifetime_scale - 1.0f) < 0.01f);
        CHECK(st.blood.max_body_decals == 6);
        CHECK(std::fabs(st.blood.droplet_count_scale - 1.0f) < 0.01f);
        CHECK(std::fabs(st.blood.wetness_duration_scale - 1.0f) < 0.01f);
        CHECK(st.blood.decal_all_surfaces == false);
        CHECK(st.dest.persistent == false);
        CHECK(st.dest.full_physics_debris == false);
        CHECK(st.dest.max_pieces == 100000);
        CHECK(st.dest.fragility == 0);
        CHECK(st.dest.easy_shatter == false);
        CHECK(std::fabs(st.dest.contact_break_scale - 1.0f) < 0.01f);
        CHECK(std::fabs(st.dest.debris_scatter_scale - 1.0f) < 0.01f);
        CHECK(std::fabs(st.dest.world_gravity_scale - 1.0f) < 0.01f);
        CHECK(st.npc_col == true);
        CHECK(st.rag_tuning.instant_free_fall == false);
        CHECK(std::fabs(st.rag_tuning.motor_stiffness - 1.0f) < 0.01f);
        CHECK(st.rag_tuning.never_freeze == false);
        CHECK(st.rag_tuning.unclamp_speed == false);
        CHECK(std::fabs(st.rag_tuning.death_launch_scale - 1.0f) < 0.01f);
        CHECK(std::fabs(st.rag_tuning.gravity_factor - 1.0f) < 0.01f);
        CHECK(st.rag_tuning.frame0_death_ragdoll == false);
        CHECK(st.rag_tuning.no_kill_animations == false);
        CHECK(st.rag_tuning.bypass_fatal_bleedout == false);
        CHECK(st.rag_tuning.suppress_kill_slowmo == 0);
        CHECK(st.rag_tuning.suppress_finisher_camera == 0);
        CHECK(st.rag_tuning.hit_flinch_enabled == false);
        CHECK(st.rag_tuning.heavy_hit_trips == false);
        CHECK(st.rag_tuning.sprint_bump_trips == false);
        CHECK(st.pacify_enemies == false);

        CHECK(con->submit(con->context, ":resume phys_rev", 16) == 1);
        fr.frame(4);
        CHECK(std::fabs(st.blood.decal_lifetime_scale - 4.5f) < 0.01f);
        CHECK(st.dest.persistent == true);
        CHECK(st.npc_col == false);
        CHECK(st.rag_tuning.frame0_death_ragdoll == true);
        CHECK(st.rag_tuning.no_kill_animations == true);
        CHECK(st.pacify_enemies == true);
    }
    // Host destruction (unload) must revert everything back to native baselines.
    CHECK(std::fabs(st.blood.decal_lifetime_scale - 1.0f) < 0.01f);
    CHECK(st.blood.max_body_decals == 6);
    CHECK(st.blood.decal_all_surfaces == false);
    CHECK(st.dest.persistent == false);
    CHECK(st.dest.full_physics_debris == false);
    CHECK(st.dest.max_pieces == 100000);
    CHECK(st.dest.fragility == 0);
    CHECK(std::fabs(st.dest.world_gravity_scale - 1.0f) < 0.01f);
    CHECK(st.npc_col == true);
    CHECK(st.rag_tuning.frame0_death_ragdoll == false);
    CHECK(st.rag_tuning.no_kill_animations == false);
    CHECK(st.rag_tuning.hit_flinch_enabled == false);
    CHECK(st.rag_tuning.heavy_hit_trips == false);
    CHECK(st.rag_tuning.sprint_bump_trips == false);
    CHECK(st.pacify_enemies == false);

    // 6. Test-arena game.world spawner, despawner, pacification round-trip, validation,
    //    pause/unload pacified-actor cleanup, and ServerCommands=0 capability gating.
    st.spawned_actors.clear();
    st.pacified_actors.clear();
    st.pacify_enemies = false;
    const auto spawn_dir = root / "v9_spawner";
    script(spawn_dir, "spawner", R"lua(
        bsx.on('world_ready', function()
            local ok0, err0 = game.world.spawn_actor(0)
            assert(not ok0 and err0)
            local ok_cnt, err_cnt = game.world.spawn_actor(6041, { count = 99 })
            assert(not ok_cnt and err_cnt)
            local ok_mode, err_mode = game.world.spawn_actor(6041, { mode = 'invalid' })
            assert(not ok_mode and err_mode)

            assert(game.world.spawn_actor(6041, { mode = 'passive', distance = 4.5 }))
            assert(game.world.spawn_actor(2201, { mode = 'friendly', count = 2 }))
            local list = game.world.spawned_actors()
            assert(#list == 3)
            assert(list[1].character_key == 6041 and list[1].mode == 'passive' and list[1].pacified == true)
            assert(list[2].character_key == 2201 and list[2].mode == 'friendly' and list[2].ally_group == 0)

            assert(game.world.set_actor_pacified(list[1].actor_key, false))
            local list2 = game.world.spawned_actors()
            assert(list2[1].pacified == false and list2[1].mode == 'enemy')

            assert(game.world.despawn_actor(list[1].actor_key))
            assert(#game.world.spawned_actors() == 2)
            local cleared = game.world.clear_spawned_actors()
            assert(cleared == 2 and #game.world.spawned_actors() == 0)

            assert(game.world.set_actor_pacified(7777, true))
            assert(game.world.set_pacify_enemies(true))
            assert(game.world.pacify_enemies() == true)
            bsx.log('spawner_ok')
        end)
    )lua", R"({"name":"SpawnerTest","version":"1.0.0","lua_api":9,"changes":true,"uses":["world","server_commands"]})");
    {
        Fake fs_ok;
        fs_ok.settings["HotReload"] = 0;
        fs_ok.settings["ServerCommands"] = 1;
        const auto ss = Directory(spawn_dir / "spawner").changes_snapshot();
        fs_ok.settings["Changes/spawner"] = 1;
        fs_ok.strings["Changes.SHA256/spawner"] = changes_fingerprint(ss);

        Host host(fs_ok.api, spawn_dir, req, configured_limits(fs_ok.api));
        CHECK(host.start());
        fs_ok.send(BSX_EVENT_PLUGINS_LOADED);
        fs_ok.frame(1);
        bsx_world_ready_event wr{sizeof wr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        fs_ok.send(BSX_EVENT_WORLD_READY, &wr);
        fs_ok.frame(2);
        on(host, 1);
        CHECK(fs_ok.logged("spawner_ok"));
        CHECK(st.pacified_actors.count(7777u) == 1);
        CHECK(st.pacify_enemies == true);

        auto* con = host.console_service();
        CHECK(con != nullptr);
        CHECK(con->submit(con->context, ":pause spawner", 14) == 1);
        fs_ok.frame(3);
        CHECK(st.pacified_actors.count(7777u) == 0);
        CHECK(st.pacify_enemies == false);

        CHECK(con->submit(con->context, ":resume spawner", 15) == 1);
        fs_ok.frame(4);
        CHECK(st.pacified_actors.count(7777u) == 1);
        CHECK(st.pacify_enemies == true);
    }
    CHECK(st.pacified_actors.count(7777u) == 0);
    CHECK(st.pacify_enemies == false);

    // ServerCommands=0 capability gating: reads stay allowed, mutators fail closed.
    const auto gate_dir = root / "v9_spawner_gated";
    script(gate_dir, "spawner_gated", R"lua(
        bsx.on('world_ready', function()
            assert(type(game.world.spawned_actors()) == 'table')
            assert(game.world.pacify_enemies() == false)
            local ok1, e1 = game.world.spawn_actor(6041)
            assert(not ok1 and e1)
            local ok2, e2 = game.world.despawn_actor(90001)
            assert(not ok2 and e2)
            local ok3, e3 = game.world.clear_spawned_actors()
            assert(not ok3 and e3)
            local ok4, e4 = game.world.set_actor_pacified(90001, true)
            assert(not ok4 and e4)
            local ok5, e5 = game.world.set_pacify_enemies(true)
            assert(not ok5 and e5)
            bsx.log('spawner_gated_ok')
        end)
    )lua", R"({"name":"SpawnerGated","version":"1.0.0","lua_api":9,"changes":true,"uses":["world","server_commands"]})");
    {
        Fake fg;
        fg.settings["HotReload"] = 0;
        fg.settings["ServerCommands"] = 0;
        const auto sg = Directory(gate_dir / "spawner_gated").changes_snapshot();
        fg.settings["Changes/spawner_gated"] = 1;
        fg.strings["Changes.SHA256/spawner_gated"] = changes_fingerprint(sg);

        Host host(fg.api, gate_dir, req, configured_limits(fg.api));
        CHECK(host.start());
        fg.send(BSX_EVENT_PLUGINS_LOADED);
        fg.frame(1);
        bsx_world_ready_event wr{sizeof wr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        fg.send(BSX_EVENT_WORLD_READY, &wr);
        fg.frame(2);
        on(host, 1);
        CHECK(fg.logged("spawner_gated_ok"));
    }

    // 7. Phase 11 destruction, Havok powers, motors, collision matrix, and combat-anim API:
    //    tweaks.json v6 loading, getters/setters, -1.0 sentinel gaps, string/int modes,
    //    5 radial/bone actions, pause/resume/unload revert, and capability gating.
    st.dest = DestructionSettingsConfig{};
    st.rag_tuning = RagdollTuningConfig{true, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f, 10.0f, 30, 0u, 0u, false, 1.0f};
    const auto p11_dir = root / "v9_phase11";
    script(p11_dir, "phase11", R"lua(
        bsx.on('world_ready', function()
            -- Initial values from tweaks.json v6
            local d0 = game.physics.destruction()
            assert(math.abs(d0.destruction_damage_scale - 6.5) < 0.01)
            assert(d0.one_hit_destroy == true)
            assert(math.abs(d0.chain_reaction_scale - 3.5) < 0.01)
            assert(d0.debris_no_cull == true)
            assert(math.abs(d0.debris_restitution - 0.65) < 0.01)
            assert(math.abs(d0.debris_friction - 1.25) < 0.01)
            assert(math.abs(d0.debris_max_linear_speed - 120.0) < 0.01)
            assert(math.abs(d0.debris_max_angular_speed - 90.0) < 0.01)
            assert(math.abs(d0.debris_density - 2.5) < 0.01)
            assert(math.abs(d0.air_density - 0.4) < 0.01)
            assert(d0.attack_impulses_boosted == 0 and d0.radial_breaks_triggered == 0)

            local rt0 = game.physics.ragdoll_tuning()
            assert(rt0.reduce_hit_reactions == 3)
            assert(math.abs(rt0.hit_reaction_duration_scale - 0.25) < 0.01)
            assert(math.abs(rt0.hit_pushback_scale - 0.35) < 0.01)
            assert(rt0.disable_finisher_grabs == 2)
            assert(math.abs(rt0.finisher_hp_threshold - 0.3) < 0.01)
            assert(math.abs(rt0.player_hitstop_scale - 0.15) < 0.01)
            assert(math.abs(rt0.npc_hitstop_scale - 0.2) < 0.01)
            assert(math.abs(rt0.player_attack_anim_speed - 1.35) < 0.01)
            assert(math.abs(rt0.player_recovery_speed - 1.75) < 0.01)
            assert(math.abs(rt0.npc_hit_reaction_speed - 2.2) < 0.01)
            assert(math.abs(rt0.attack_cancel_window_scale - 0.4) < 0.01)
            assert(rt0.suppress_combat_camera_lock == true)
            assert(rt0.suppress_forced_attack_rotation == true)
            assert(math.abs(rt0.motor_tau_scale - 0.5) < 0.01)
            assert(math.abs(rt0.motor_damping_scale - 0.6) < 0.01)
            assert(math.abs(rt0.motor_max_force_scale - 1.8) < 0.01)
            assert(math.abs(rt0.hierarchy_gain_scale - 0.8) < 0.01)
            assert(rt0.impulse_mode == 1)
            assert(math.abs(rt0.directional_falloff - 0.45) < 0.01)
            assert(math.abs(rt0.point_falloff - 0.55) < 0.01)
            assert(rt0.corpse_piling == true)
            assert(rt0.debris_hits_ragdolls == true)
            assert(rt0.debris_hits_npcs == true)
            assert(rt0.corpses_hit_npcs == true)
            assert(math.abs(rt0.bowling_trip_threshold - 6.5) < 0.01)
            assert(rt0.bodies_blasted == 0 and rt0.bowling_trips_triggered == 0 and rt0.bone_impulses_applied == 0)
            assert(rt0.server_reactions_stripped == 0 and rt0.reaction_anims_blocked == 0 and rt0.finisher_grabs_blocked == 0)
            assert(rt0.hitstops_scaled == 0 and rt0.camera_locks_suppressed == 0 and rt0.forced_rotations_suppressed == 0)

            -- Individual destruction/world setters + sentinel gap validation + 0.0 non-vanilla preservation
            assert(game.physics.set_destruction_damage_scale(12.0))
            assert(math.abs(game.physics.get_destruction_damage_scale() - 12.0) < 0.01)
            assert(game.physics.set_destruction_one_hit_destroy(false))
            assert(game.physics.get_destruction_one_hit_destroy() == false)
            assert(game.physics.set_destruction_chain_reaction_scale(5.0))
            assert(math.abs(game.physics.get_destruction_chain_reaction_scale() - 5.0) < 0.01)
            assert(game.physics.set_destruction_debris_no_cull(false))
            assert(game.physics.get_destruction_debris_no_cull() == false)
            assert(game.physics.set_destruction_debris_restitution(0.0))
            assert(math.abs(game.physics.get_destruction_debris_restitution() - 0.0) < 0.001)
            assert(game.physics.set_destruction_debris_restitution(-1.0))
            assert(game.physics.get_destruction_debris_restitution() < -0.5)
            local ok_r, err_r = game.physics.set_destruction_debris_restitution(-0.5)
            assert(not ok_r and err_r)
            assert(game.physics.set_destruction_debris_friction(0.0))
            assert(math.abs(game.physics.get_destruction_debris_friction() - 0.0) < 0.001)
            local ok_f, err_f = game.physics.set_destruction_debris_friction(-0.2)
            assert(not ok_f and err_f)
            assert(game.physics.set_destruction_debris_max_linear_speed(220.0))
            assert(math.abs(game.physics.get_destruction_debris_max_linear_speed() - 220.0) < 0.01)
            local ok_ml, err_ml = game.physics.set_destruction_debris_max_linear_speed(0.5)
            assert(not ok_ml and err_ml)
            assert(game.physics.set_destruction_debris_max_angular_speed(180.0))
            assert(math.abs(game.physics.get_destruction_debris_max_angular_speed() - 180.0) < 0.01)
            local ok_ma, err_ma = game.physics.set_destruction_debris_max_angular_speed(0.25)
            assert(not ok_ma and err_ma)
            assert(game.physics.set_destruction_debris_density(4.5))
            assert(math.abs(game.physics.get_destruction_debris_density() - 4.5) < 0.01)
            local ok_den, err_den = game.physics.set_destruction_debris_density(0.0)
            assert(not ok_den and err_den)
            assert(game.physics.set_air_density(0.0))
            assert(math.abs(game.physics.get_air_density() - 0.0) < 0.001)
            local ok_air, err_air = game.physics.set_air_density(-0.5)
            assert(not ok_air and err_air)
            assert(game.physics.set_air_density(2.2))
            assert(math.abs(game.physics.get_air_density() - 2.2) < 0.01)

            -- Table setter + reset_destruction
            assert(game.physics.reset_destruction())
            local d_rst = game.physics.destruction()
            assert(math.abs(d_rst.destruction_damage_scale - 1.0) < 0.01 and d_rst.one_hit_destroy == false)
            assert(d_rst.debris_restitution < -0.5 and d_rst.debris_friction < -0.5 and d_rst.air_density < -0.5)

            -- Mode strings, int modes, and sentinel gap validation in set_ragdoll_tuning
            assert(game.physics.set_ragdoll_tuning({
                reduce_hit_reactions = "full_server_and_anim_strip",
                disable_finisher_grabs = "fatal_groggy",
                impulse_mode = "spinless",
                directional_falloff = 0.0,
                point_falloff = -1.0,
            }))
            local rt1 = game.physics.ragdoll_tuning()
            assert(rt1.reduce_hit_reactions == 3 and rt1.disable_finisher_grabs == 1 and rt1.impulse_mode == 2)
            assert(math.abs(rt1.directional_falloff - 0.0) < 0.001 and rt1.point_falloff < -0.5)
            local bad_df, err_df = game.physics.set_ragdoll_tuning({ directional_falloff = -0.3 })
            assert(not bad_df and err_df)
            local bad_pf, err_pf = game.physics.set_ragdoll_tuning({ point_falloff = -0.2 })
            assert(not bad_pf and err_pf)
            local bad_fg, err_fg = game.physics.set_ragdoll_tuning({ disable_finisher_grabs = "bogus" })
            assert(not bad_fg and err_fg)
            local bad_im, err_im = game.physics.set_ragdoll_tuning({ impulse_mode = 9 })
            assert(not bad_im and err_im)
            local bad_rh, err_rh = game.physics.set_ragdoll_tuning({ reduce_hit_reactions = 4 })
            assert(not bad_rh and err_rh)

            assert(game.physics.reset_ragdoll_tuning())
            local rt_rst = game.physics.ragdoll_tuning()
            assert(rt_rst.reduce_hit_reactions == 0 and rt_rst.disable_finisher_grabs == 0 and rt_rst.impulse_mode == 0)
            assert(rt_rst.directional_falloff < -0.5 and rt_rst.point_falloff < -0.5)
            assert(rt_rst.corpse_piling == false and rt_rst.debris_hits_ragdolls == false and rt_rst.bowling_trip_threshold == 0.0)

            -- 5 new physics action functions + argument validation
            assert(game.physics.break_radius())
            assert(game.physics.break_radius(15.0, 8))
            assert(game.physics.break_radius(10.0, 2.0, -5.0, 20.0, 10))
            local bad_br1, err_br1 = game.physics.break_radius(1.0, 2.0, 3.0)
            assert(not bad_br1 and err_br1)
            local bad_br2, err_br2 = game.physics.break_radius(99.0)
            assert(not bad_br2 and err_br2)
            assert(game.physics.destruction().radial_breaks_triggered == 3)

            local b1 = game.physics.blast_bodies()
            assert(b1 == 4)
            local b2 = game.physics.blast_bodies(20.0, 30.0, { upward = 15.0, max_vel = 60.0, affect_debris = true, affect_ragdolls = false })
            assert(b2 == 4)
            local bad_up, err_up = game.physics.blast_bodies(20.0, 30.0, { upward = 200.0 })
            assert(not bad_up and err_up)
            local b3 = game.physics.blast_bodies(1.0, 2.0, 3.0, 18.0, 25.0, { affect_debris = false, affect_ragdolls = false })
            assert(b3 == 0)
            local bad_bb, err_bb = game.physics.blast_bodies(1.0, 2.0, 3.0, 4.0)
            assert(not bad_bb and err_bb)

            local v1 = game.physics.vortex_step()
            assert(v1 == 3)
            local v2 = game.physics.vortex_step(18.0, 12.0, 22.0, 5.0, { max_vel = 55.0 })
            assert(v2 == 3)
            local v3 = game.physics.vortex_step(1.0, 2.0, 3.0, 18.0, 12.0, 22.0, 5.0, { max_vel = 55.0 })
            assert(v3 == 3)
            local bad_vx, err_vx = game.physics.vortex_step(1.0, 2.0, 3.0, 4.0, 5.0, 6.0)
            assert(not bad_vx and err_vx)

            local a1 = game.physics.antigrav_pulse()
            assert(a1 == 2)
            local a2 = game.physics.antigrav_pulse(14.0, 7.0, 5.0, 2.0)
            assert(a2 == 2)
            local a3 = game.physics.antigrav_pulse(1.0, 2.0, 3.0, 14.0, 7.0, 5.0, 2.0)
            assert(a3 == 2)
            local bad_ag, err_ag = game.physics.antigrav_pulse(1.0, 2.0, 3.0, 4.0, 5.0)
            assert(not bad_ag and err_ag)
            assert(game.physics.ragdoll_tuning().bodies_blasted == 23)

            assert(game.physics.apply_bone_impulse(nil, "Bip001_Head", 1.0, 0.2, 0.0, 18.0))
            assert(game.physics.apply_bone_impulse(4242, { x = 1.0, y = 2.0, z = 3.0 }, 0.0, 1.0, 0.0, 25.0, { spinless = true }))
            assert(game.physics.apply_bone_impulse(4242, { 1.0, 2.0, 3.0 }, 0.0, 1.0, 0.0, 15.0, true))
            local bad_bi1, err_bi1 = game.physics.apply_bone_impulse(nil, "", 1.0, 0.0, 0.0, 10.0)
            assert(not bad_bi1 and err_bi1)
            local bad_bi2, err_bi2 = game.physics.apply_bone_impulse(nil, "Bip001_Head", 1.0, 0.0, 0.0, 999.0)
            assert(not bad_bi2 and err_bi2)
            assert(game.physics.ragdoll_tuning().bone_impulses_applied == 3)

            -- Re-apply Phase 11 overrides so pause/resume and host shutdown verify auto-revert
            assert(game.physics.set_destruction({
                destruction_damage_scale = 8.0, one_hit_destroy = true, chain_reaction_scale = 4.0,
                debris_no_cull = true, debris_restitution = 0.7, debris_friction = 1.5,
                debris_max_linear_speed = 150.0, debris_max_angular_speed = 110.0,
                debris_density = 3.0, air_density = 1.8,
            }))
            assert(game.physics.set_ragdoll_tuning({
                reduce_hit_reactions = "full_strip", hit_reaction_duration_scale = 0.2,
                hit_pushback_scale = 0.3, disable_finisher_grabs = "lethal_assassination",
                finisher_hp_threshold = 0.35, player_hitstop_scale = 0.1, npc_hitstop_scale = 0.2,
                player_attack_anim_speed = 1.4, player_recovery_speed = 1.8, npc_hit_reaction_speed = 2.5,
                attack_cancel_window_scale = 0.3, suppress_combat_camera_lock = true,
                suppress_forced_attack_rotation = true, motor_tau_scale = 0.4, motor_damping_scale = 0.5,
                motor_max_force_scale = 2.0, hierarchy_gain_scale = 0.7, impulse_mode = "limb_whip",
                directional_falloff = 0.4, point_falloff = 0.6, corpse_piling = true,
                debris_hits_ragdolls = true, debris_hits_npcs = true, corpses_hit_npcs = true,
                bowling_trip_threshold = 7.5,
            }))
            bsx.log('phase11_ok')
        end)
    )lua", R"({"name":"Phase11Test","version":"1.0.0","lua_api":9,"changes":true,"uses":["physics","server_commands"]})");
    put(p11_dir / "phase11" / "tweaks.json", R"json({
        "schema_version": 6,
        "physics": {
            "destruction_damage_scale": 6.5,
            "destruction_one_hit_destroy": true,
            "destruction_chain_reaction_scale": 3.5,
            "destruction_debris_no_cull": true,
            "destruction_debris_restitution": 0.65,
            "destruction_debris_friction": 1.25,
            "destruction_debris_max_linear_speed": 120.0,
            "destruction_debris_max_angular_speed": 90.0,
            "destruction_debris_density": 2.5,
            "air_density": 0.4,
            "ragdoll": {
                "reduce_hit_reactions": "full_strip",
                "hit_reaction_duration_scale": 0.25,
                "hit_pushback_scale": 0.35,
                "disable_finisher_grabs": "lethal_assassination",
                "finisher_hp_threshold": 0.3,
                "player_hitstop_scale": 0.15,
                "npc_hitstop_scale": 0.2,
                "player_attack_anim_speed": 1.35,
                "player_recovery_speed": 1.75,
                "npc_hit_reaction_speed": 2.2,
                "attack_cancel_window_scale": 0.4,
                "suppress_combat_camera_lock": true,
                "suppress_forced_attack_rotation": true,
                "motor_tau_scale": 0.5,
                "motor_damping_scale": 0.6,
                "motor_max_force_scale": 1.8,
                "hierarchy_gain_scale": 0.8,
                "impulse_mode": "limb_whip",
                "directional_falloff": 0.45,
                "point_falloff": 0.55,
                "corpse_piling": true,
                "debris_hits_ragdolls": true,
                "debris_hits_npcs": true,
                "corpses_hit_npcs": true,
                "bowling_trip_threshold": 6.5
            }
        }
    })json");
    {
        Fake fp11;
        fp11.settings["HotReload"] = 0;
        fp11.settings["ServerCommands"] = 1;
        const auto sp11 = Directory(p11_dir / "phase11").changes_snapshot();
        fp11.settings["Changes/phase11"] = 1;
        fp11.strings["Changes.SHA256/phase11"] = changes_fingerprint(sp11);

        Host host(fp11.api, p11_dir, req, configured_limits(fp11.api));
        CHECK(host.start());
        fp11.send(BSX_EVENT_PLUGINS_LOADED);
        fp11.frame(1);
        bsx_world_ready_event wr{sizeof wr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        fp11.send(BSX_EVENT_WORLD_READY, &wr);
        fp11.frame(2);
        on(host, 1);
        CHECK(fp11.logged("phase11_ok"));
        CHECK(std::fabs(st.dest.destruction_damage_scale - 8.0f) < 0.01f);
        CHECK(st.dest.one_hit_destroy == true);
        CHECK(std::fabs(st.dest.air_density - 1.8f) < 0.01f);
        CHECK(st.rag_tuning.reduce_hit_reactions == 3);
        CHECK(st.rag_tuning.disable_finisher_grabs == 2);
        CHECK(st.rag_tuning.impulse_mode == 1);
        CHECK(st.rag_tuning.corpse_piling == true);
        CHECK(std::fabs(st.rag_tuning.bowling_trip_threshold - 7.5f) < 0.01f);

        // Pause reverts all 34 Phase 11 overrides cleanly
        auto* con = host.console_service();
        CHECK(con != nullptr);
        CHECK(con->submit(con->context, ":pause phase11", 14) == 1);
        fp11.frame(3);
        CHECK(std::fabs(st.dest.destruction_damage_scale - 1.0f) < 0.01f);
        CHECK(st.dest.one_hit_destroy == false);
        CHECK(st.dest.debris_no_cull == false);
        CHECK(st.dest.debris_restitution < -0.5f && st.dest.air_density < -0.5f);
        CHECK(st.rag_tuning.reduce_hit_reactions == 0);
        CHECK(std::fabs(st.rag_tuning.hit_reaction_duration_scale - 1.0f) < 0.01f);
        CHECK(st.rag_tuning.disable_finisher_grabs == 0);
        CHECK(st.rag_tuning.suppress_combat_camera_lock == false);
        CHECK(st.rag_tuning.suppress_forced_attack_rotation == false);
        CHECK(std::fabs(st.rag_tuning.motor_tau_scale - 1.0f) < 0.01f);
        CHECK(st.rag_tuning.impulse_mode == 0);
        CHECK(st.rag_tuning.directional_falloff < -0.5f && st.rag_tuning.point_falloff < -0.5f);
        CHECK(st.rag_tuning.corpse_piling == false && st.rag_tuning.debris_hits_ragdolls == false);
        CHECK(st.rag_tuning.debris_hits_npcs == false && st.rag_tuning.corpses_hit_npcs == false);
        CHECK(std::fabs(st.rag_tuning.bowling_trip_threshold) < 0.01f);

        // Resume restores overrides before shutdown tests unload revert
        CHECK(con->submit(con->context, ":resume phase11", 15) == 1);
        fp11.frame(4);
        CHECK(st.dest.one_hit_destroy == true);
        CHECK(st.rag_tuning.reduce_hit_reactions == 3);
        CHECK(st.rag_tuning.corpse_piling == true);
    }
    // Host shutdown reverts all 34 Phase 11 overrides back to native baselines
    CHECK(std::fabs(st.dest.destruction_damage_scale - 1.0f) < 0.01f);
    CHECK(st.dest.one_hit_destroy == false);
    CHECK(std::fabs(st.dest.chain_reaction_scale - 1.0f) < 0.01f);
    CHECK(st.dest.debris_no_cull == false);
    CHECK(st.dest.debris_restitution < -0.5f && st.dest.debris_friction < -0.5f);
    CHECK(st.dest.debris_max_linear_speed < -0.5f && st.dest.debris_max_angular_speed < -0.5f);
    CHECK(st.dest.debris_density < -0.5f && st.dest.air_density < -0.5f);
    CHECK(st.rag_tuning.reduce_hit_reactions == 0);
    CHECK(std::fabs(st.rag_tuning.hit_reaction_duration_scale - 1.0f) < 0.01f);
    CHECK(std::fabs(st.rag_tuning.hit_pushback_scale - 1.0f) < 0.01f);
    CHECK(st.rag_tuning.disable_finisher_grabs == 0);
    CHECK(std::fabs(st.rag_tuning.finisher_hp_threshold - 0.25f) < 0.01f);
    CHECK(std::fabs(st.rag_tuning.player_hitstop_scale - 1.0f) < 0.01f);
    CHECK(std::fabs(st.rag_tuning.npc_hitstop_scale - 1.0f) < 0.01f);
    CHECK(std::fabs(st.rag_tuning.player_attack_anim_speed - 1.0f) < 0.01f);
    CHECK(std::fabs(st.rag_tuning.player_recovery_speed - 1.0f) < 0.01f);
    CHECK(std::fabs(st.rag_tuning.npc_hit_reaction_speed - 1.0f) < 0.01f);
    CHECK(std::fabs(st.rag_tuning.attack_cancel_window_scale - 1.0f) < 0.01f);
    CHECK(st.rag_tuning.suppress_combat_camera_lock == false);
    CHECK(st.rag_tuning.suppress_forced_attack_rotation == false);
    CHECK(std::fabs(st.rag_tuning.motor_tau_scale - 1.0f) < 0.01f);
    CHECK(std::fabs(st.rag_tuning.motor_damping_scale - 1.0f) < 0.01f);
    CHECK(std::fabs(st.rag_tuning.motor_max_force_scale - 1.0f) < 0.01f);
    CHECK(std::fabs(st.rag_tuning.hierarchy_gain_scale - 1.0f) < 0.01f);
    CHECK(st.rag_tuning.impulse_mode == 0);
    CHECK(st.rag_tuning.directional_falloff < -0.5f && st.rag_tuning.point_falloff < -0.5f);
    CHECK(st.rag_tuning.corpse_piling == false && st.rag_tuning.debris_hits_ragdolls == false);
    CHECK(st.rag_tuning.debris_hits_npcs == false && st.rag_tuning.corpses_hit_npcs == false);
    CHECK(std::fabs(st.rag_tuning.bowling_trip_threshold) < 0.01f);

    // Phase 11 ServerCommands=0 capability gating
    const auto p11_gate_dir = root / "v9_phase11_gated";
    script(p11_gate_dir, "p11_gated", R"lua(
        bsx.on('world_ready', function()
            assert(game.physics.get_destruction_damage_scale() == 1.0)
            assert(game.physics.get_air_density() < -0.5)
            local ok1, e1 = game.physics.break_radius()
            assert(not ok1 and e1)
            local ok2, e2 = game.physics.blast_bodies()
            assert(not ok2 and e2)
            local ok3, e3 = game.physics.vortex_step()
            assert(not ok3 and e3)
            local ok4, e4 = game.physics.antigrav_pulse()
            assert(not ok4 and e4)
            local ok5, e5 = game.physics.apply_bone_impulse(nil, "Bip001_Head", 1.0, 0.0, 0.0, 10.0)
            assert(not ok5 and e5)
            local ok6, e6 = game.physics.set_air_density(1.0)
            assert(not ok6 and e6)
            bsx.log('phase11_gated_ok')
        end)
    )lua", R"({"name":"Phase11Gated","version":"1.0.0","lua_api":9,"changes":true,"uses":["physics"]})");
    {
        Fake fg11;
        fg11.settings["HotReload"] = 0;
        fg11.settings["ServerCommands"] = 0;
        const auto sg11 = Directory(p11_gate_dir / "p11_gated").changes_snapshot();
        fg11.settings["Changes/p11_gated"] = 1;
        fg11.strings["Changes.SHA256/p11_gated"] = changes_fingerprint(sg11);

        Host host(fg11.api, p11_gate_dir, req, configured_limits(fg11.api));
        CHECK(host.start());
        fg11.send(BSX_EVENT_PLUGINS_LOADED);
        fg11.frame(1);
        bsx_world_ready_event wr{sizeof wr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        fg11.send(BSX_EVENT_WORLD_READY, &wr);
        fg11.frame(2);
        on(host, 1);
        CHECK(fg11.logged("phase11_gated_ok"));
        auto* appr2 = host.approval_v2_service();
        CHECK(appr2 != nullptr);
        bsx_lua_pending_approval_v2 pending{};
        CHECK(appr2->list_pending(appr2->context, &pending, 1u) >= 1u);
        CHECK((pending.missing_caps_mask & BSX_LUA_CAP_SERVER_COMMANDS) != 0u);
    }

    // 8. lua_api: 9 raises per-script bsx.ui.panel() cap from 4 to 8 (so 5+ top-level panels work).
    const auto p11_panels_dir = root / "v9_panels8";
    script(p11_panels_dir, "panels8", R"lua(
        local ps = {}
        for i = 1, 8 do
            ps[i] = assert(bsx.ui.panel('Panel ' .. i))
            ps[i]:text('body ' .. i)
        end
        assert(not pcall(bsx.ui.panel, 'Panel 9'))
        bsx.log('panels8_ok')
    )lua", R"({"name":"Panels8","version":"1.0.0","lua_api":9,"uses":["ui"]})");
    {
        Fake fp8;
        fp8.settings["HotReload"] = 0;
        Host host(fp8.api, p11_panels_dir, req, configured_limits(fp8.api));
        CHECK(host.start());
        fp8.send(BSX_EVENT_PLUGINS_LOADED);
        fp8.frame(1);
        on(host, 1);
        CHECK(fp8.logged("panels8_ok"));
        auto* u5 = host.ui_v5_service();
        CHECK(u5 != nullptr);
        std::vector<bsx_lua_ui_panel_v5> p8_snap(BSX_LUA_UI_V5_MAX_PANELS);
        CHECK(u5->snapshot(u5->context, p8_snap.data(), p8_snap.size()) == 8u);
    }

    // 9. lua_api: 9 destructible prop spawner validation, catalog, tracking, unload cleanup, and ServerCommands gating.
    st.spawned_props.clear();
    const auto prop_dir = root / "v9_prop_spawner";
    script(prop_dir, "prop_spawner", R"lua(
        bsx.on('world_ready', function()
            -- Validation checks: reject non-/object/ paths, traversal, >256 bytes, bad options
            local ok_bad1, e1 = game.world.spawn_prop('/data/not_object.prefab')
            assert(not ok_bad1 and e1)
            local ok_bad2, e2 = game.world.spawn_prop('/object/../evil.prefab')
            assert(not ok_bad2 and e2)
            local ok_bad3, e3 = game.world.spawn_prop('/object/' .. string.rep('a', 260))
            assert(not ok_bad3 and e3)
            local ok_bad4, e4 = game.world.spawn_prop('/object/cd_gimmick/gmk_destruction_box_wood_a.prefab', { scale = 9.0 })
            assert(not ok_bad4 and e4)
            local ok_bad5, e5 = game.world.spawn_prop('/object/cd_gimmick/gmk_destruction_box_wood_a.prefab', { count = 32 })
            assert(not ok_bad5 and e5)
            local ok_bad6, e6 = game.world.spawn_prop(0)
            assert(not ok_bad6 and e6)

            -- Catalog query (filtered and unfiltered)
            local all_props, total = game.world.list_destructible_props()
            assert(type(all_props) == 'table' and #all_props == 3 and total == 3)
            local barrels, btot = game.world.list_destructible_props('barrel', 10)
            assert(#barrels == 1 and btot == 1 and barrels[1].gimmick_key == 11002)

            -- Spawn by path (explicit XYZ, yaw_deg, scale) and by gimmick_key (multi-count)
            assert(game.world.spawn_prop('/object/cd_gimmick/gmk_destruction_box_wood_a.prefab',
                { x = 10.5, y = 2.0, z = -4.25, yaw_deg = 45, scale = 1.5 }))
            assert(game.world.spawn_prop(11002, { distance = 6.0, count = 3, spacing = 1.25, yaw = 90 }))
            local spawned = game.world.spawned_props()
            assert(#spawned == 4)
            assert(spawned[1].prefab_path == '/object/cd_gimmick/gmk_destruction_box_wood_a.prefab')
            assert(math.abs(spawned[1].x - 10.5) < 0.01 and math.abs(spawned[1].yaw_deg - 45) < 0.01)
            assert(math.abs(spawned[1].scale - 1.5) < 0.01)
            assert(spawned[2].gimmick_key == 11002 and spawned[2].prefab_path == '/object/cd_gimmick/gmk_destruction_barrel_wood_a.prefab')

            -- Despawn one, then clear remaining, then leave one spawned to verify unload cleanup
            assert(game.world.despawn_prop(spawned[1].actor_key))
            assert(#game.world.spawned_props() == 3)
            local cleared = game.world.clear_spawned_props()
            assert(cleared == 3 and #game.world.spawned_props() == 0)

            assert(game.world.spawn_prop('/object/cd_gimmick/gmk_destruction_fence_wood_a.prefab', { count = 2 }))
            assert(#game.world.spawned_props() == 2)
            bsx.log('prop_spawner_ok')
        end)
    )lua", R"({"name":"PropSpawnerTest","version":"1.0.0","lua_api":9,"changes":true,"uses":["world","server_commands"]})");
    {
        Fake fp;
        fp.settings["HotReload"] = 0;
        fp.settings["ServerCommands"] = 1;
        const auto sp = Directory(prop_dir / "prop_spawner").changes_snapshot();
        fp.settings["Changes/prop_spawner"] = 1;
        fp.strings["Changes.SHA256/prop_spawner"] = changes_fingerprint(sp);

        Host host(fp.api, prop_dir, req, configured_limits(fp.api));
        CHECK(host.start());
        fp.send(BSX_EVENT_PLUGINS_LOADED);
        fp.frame(1);
        bsx_world_ready_event wr{sizeof wr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        fp.send(BSX_EVENT_WORLD_READY, &wr);
        fp.frame(2);
        on(host, 1);
        CHECK(fp.logged("prop_spawner_ok"));
        CHECK(st.spawned_props.size() == 2u);
    }
    // Host teardown unloads script and cleans up tracked spawned props.
    CHECK(st.spawned_props.empty());

    // Two scripts use the same arena API. Each list, single removal and clear
    // must operate on that script's spawns even when another script ran first.
    const auto owned_dir = root / "v9_owned_spawns";
    {
        Fake f;
        f.settings["HotReload"] = 0;
        f.settings["ServerCommands"] = 1;
        for (const std::string folder : {"alice", "bravo"}) {
            script(owned_dir, folder, R"lua(
                bsx.on('world_ready', function()
                    local w = game.world
                    assert(#w.spawned_actors() == 0 and #w.spawned_props() == 0)
                    assert(w.spawn_actor(6041, {count = 2}))
                    assert(w.spawn_prop(11002, {count = 2}))
                    local actors, props = w.spawned_actors(), w.spawned_props()
                    assert(#actors == 2 and #props == 2)
                    -- The preceding IDs belong to the other script, or are unknown.
                    assert(not w.despawn_actor(actors[1].actor_key - 1))
                    assert(not w.despawn_prop(props[1].summon_id - 1))
                    assert(w.despawn_actor(actors[2].summon_id))
                    assert(w.despawn_prop(props[2].actor_key))
                    assert(w.clear_spawned_actors() == 1 and w.clear_spawned_props() == 1)
                    assert(w.spawn_actor(6041) and w.spawn_prop(11002))
                    assert(#w.spawned_actors() == 1 and #w.spawned_props() == 1)
                end)
            )lua", R"({"name":"OwnedSpawns","version":"1.0.0","lua_api":9,"changes":true,"uses":["world","server_commands"]})");
            f.settings["Changes/" + folder] = 1;
            f.strings["Changes.SHA256/" + folder] = changes_fingerprint(Directory(owned_dir / folder).changes_snapshot());
        }
        Host host(f.api, owned_dir, req, configured_limits(f.api));
        CHECK(host.start());
        f.send(BSX_EVENT_PLUGINS_LOADED);
        f.frame(1);
        bsx_world_ready_event wr{sizeof wr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        f.send(BSX_EVENT_WORLD_READY, &wr);
        f.frame(2);
        on(host, 2);
        CHECK(st.spawned_actors.size() == 2u && st.spawned_props.size() == 2u);
        CHECK(st.spawned_actors.at(0).spawn_owner != st.spawned_actors.at(1).spawn_owner);

        // A queued removal cannot target a later script load that reused both IDs.
        auto prior = st.spawned_actors.at(0);
        const auto queued = find_owned_spawn(st.spawned_actors, prior.spawn_owner, prior.actor_key);
        CHECK(queued.matches(prior));
        prior.spawn_owner = st.spawned_actors.at(1).spawn_owner;
        CHECK(!queued.matches(prior));
        CHECK(!SpawnTarget{}.matches(prior));

        auto* con = host.console_service();
        CHECK(con != nullptr);
        CHECK(con->submit(con->context, ":pause alice", 12) == 1);
        f.frame(3);
        CHECK(st.spawned_actors.size() == 2u && st.spawned_props.size() == 1u);
        const auto bravo = st.spawned_props.at(0);
        CHECK(con->submit(con->context, ":resume alice", 13) == 1);
        f.frame(4);
        CHECK(con->submit(con->context, ":reload alice", 13) == 1);
        f.frame(5);
        CHECK(st.spawned_actors.size() == 1u && st.spawned_props.size() == 1u);
        CHECK(st.spawned_actors.at(0).spawn_owner == bravo.spawn_owner);
        CHECK(st.spawned_props.at(0).actor_key == bravo.actor_key);

        // Reload with every slot occupied by unrelated work. Both owner clears
        // must survive teardown without displacing or reordering that work.
        using namespace server_commands;
        Queue queue;
        Command cmd{};
        for (uint32_t i = 0; i < max_queued_commands; ++i) {
            cmd.stat_id = i;
            CHECK(queue.push(cmd, [](uint64_t, bool) { return false; }));
        }
        st.clear_queue = &queue;
        CHECK(con->submit(con->context, ":reload bravo", 13) == 1);
        f.frame(6);
        st.clear_queue = nullptr;
        CHECK(queue.size() == max_queued_commands + 2);
        for (int i = 0; i < 2; ++i) {
            CHECK(queue.pop(cmd) && cmd.spawn.owner == bravo.spawn_owner);
            CHECK(cmd.kind == CmdKind::DespawnActor || cmd.kind == CmdKind::DespawnProp);
            const auto clear = cmd.kind == CmdKind::DespawnActor ? req.clear_owned_actors : req.clear_owned_props;
            uint32_t cleared = 0;
            std::string error;
            CHECK(clear(&st, cmd.spawn.owner, cleared, error) && cleared == 1);
        }
        for (uint32_t i = 0; i < max_queued_commands; ++i)
            CHECK(queue.pop(cmd) && cmd.kind == CmdKind::StatAdd && cmd.stat_id == i);
        CHECK(!queue.pop(cmd));
    }
    CHECK(st.spawned_actors.empty() && st.spawned_props.empty());

    // ServerCommands=0 capability gating for prop spawner mutators (reads stay allowed, approval v2 detects ServerCommands).
    const auto prop_gate_dir = root / "v9_prop_spawner_gated";
    script(prop_gate_dir, "prop_gated", R"lua(
        bsx.on('world_ready', function()
            assert(type(game.world.spawned_props()) == 'table')
            local cat, tot = game.world.list_destructible_props('box', 8)
            assert(type(cat) == 'table' and tot == 1)
            local ok1, e1 = game.world.spawn_prop('/object/cd_gimmick/gmk_destruction_box_wood_a.prefab')
            assert(not ok1 and e1)
            local ok2, e2 = game.world.despawn_prop(95001)
            assert(not ok2 and e2)
            local ok3, e3 = game.world.clear_spawned_props()
            assert(not ok3 and e3)
            bsx.log('prop_spawner_gated_ok')
        end)
    )lua", R"({"name":"PropSpawnerGated","version":"1.0.0","lua_api":9,"changes":true,"uses":["world","server_commands"]})");
    {
        Fake fpg;
        fpg.settings["HotReload"] = 0;
        fpg.settings["ServerCommands"] = 0;
        const auto spg = Directory(prop_gate_dir / "prop_gated").changes_snapshot();
        fpg.settings["Changes/prop_gated"] = 1;
        fpg.strings["Changes.SHA256/prop_gated"] = changes_fingerprint(spg);

        Host host(fpg.api, prop_gate_dir, req, configured_limits(fpg.api));
        CHECK(host.start());
        fpg.send(BSX_EVENT_PLUGINS_LOADED);
        fpg.frame(1);
        bsx_world_ready_event wr{sizeof wr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        fpg.send(BSX_EVENT_WORLD_READY, &wr);
        fpg.frame(2);
        on(host, 1);
        CHECK(fpg.logged("prop_spawner_gated_ok"));
        auto* appr2 = host.approval_v2_service();
        CHECK(appr2 != nullptr);
        bsx_lua_pending_approval_v2 pending{};
        CHECK(appr2->list_pending(appr2->context, &pending, 1u) >= 1u);
        CHECK((pending.missing_caps_mask & BSX_LUA_CAP_SERVER_COMMANDS) != 0u);
    }

    // Phase 13: unlock_disabled_destructibles (0..2) and runtime blood visuals/crispness
    const auto p13_dir = root / "v9_phase13_unlock_blood_vis";
    script(p13_dir, "phase13", R"lua(
        bsx.on('world_ready', function()
            -- Initial defaults after tweaks.json v6 applied before world_ready
            local d0 = game.physics.destruction()
            assert(d0.unlock_disabled_destructibles == 1 and d0.disabled_destructibles_unlocked >= 1)
            local b0 = game.blood.settings()
            assert(b0.crisp_blood_decals == true)
            assert(math.abs(b0.blood_tint_r - 0.35) < 0.01 and math.abs(b0.blood_tint_g - 0.06) < 0.01 and math.abs(b0.blood_tint_b - 0.05) < 0.01)
            assert(math.abs(b0.body_wet_gloss - 0.85) < 0.01 and math.abs(b0.body_stain_opacity - 1.6) < 0.01)
            assert(math.abs(b0.body_slope_sharpness - 0.75) < 0.01 and math.abs(b0.body_blood_scale - 1.4) < 0.01)

            -- Feature A: unlock_disabled_destructibles validation & mode switching
            assert(game.physics.set_destruction({ unlock_disabled_destructibles = 2 }))
            assert(game.physics.get_destruction_unlock_disabled() == 2)
            assert(game.physics.set_destruction_unlock_disabled('off'))
            assert(game.physics.get_destruction_unlock_disabled() == 0)
            assert(game.physics.set_destruction({ unlock_disabled_destructibles = 'safe_world_props' }))
            assert(game.physics.get_destruction_unlock_disabled() == 1)
            assert(game.physics.set_destruction_unlock_disabled('all_fractured_sandbox'))
            assert(game.physics.get_destruction_unlock_disabled() == 2)
            assert(game.physics.set_destruction_unlock_disabled(0))
            assert(game.physics.get_destruction_unlock_disabled() == 0)
            local bad_u1, err_u1 = game.physics.set_destruction({ unlock_disabled_destructibles = 3 })
            assert(not bad_u1 and err_u1)
            local bad_u2, err_u2 = game.physics.set_destruction({ unlock_disabled_destructibles = -1 })
            assert(not bad_u2 and err_u2)
            local bad_u3, err_u3 = game.physics.set_destruction_unlock_disabled(1.5)
            assert(not bad_u3 and err_u3)
            local bad_u4, err_u4 = game.physics.set_destruction_unlock_disabled('bogus')
            assert(not bad_u4 and err_u4)
            assert(game.physics.set_destruction_unlock_disabled(1))
            assert(game.physics.destruction().unlock_disabled_destructibles == 1)
            assert(game.physics.reset_destruction())
            assert(game.physics.destruction().unlock_disabled_destructibles == 0)
            assert(game.physics.set_destruction({ unlock_disabled_destructibles = 2 }))

            -- Feature B: runtime blood visuals via configure alias, set_settings, and individual setters
            assert(game.blood.configure({
                crisp_blood_decals = false,
                blood_tint_r = -1.0,
                blood_tint_g = 0.25,
                blood_tint_b = 0.2,
                body_wet_gloss = 0.0,
                body_stain_opacity = 2.2,
                body_slope_sharpness = 0.4,
                body_blood_scale = 2.1,
            }))
            local b1 = game.blood.settings()
            assert(b1.crisp_blood_decals == false and b1.blood_tint_r < -0.5)
            assert(math.abs(b1.blood_tint_g - 0.25) < 0.01 and math.abs(b1.blood_tint_b - 0.2) < 0.01)
            assert(math.abs(b1.body_wet_gloss - 0.0) < 0.001 and math.abs(b1.body_stain_opacity - 2.2) < 0.01)
            assert(math.abs(b1.body_slope_sharpness - 0.4) < 0.01 and math.abs(b1.body_blood_scale - 2.1) < 0.01)
            assert(game.blood.status().body_blood_instances_tuned >= 1)

            -- Sentinel gap and range validation
            local bad_tr, err_tr = game.blood.set_blood_tint_r(0.01)
            assert(not bad_tr and err_tr)
            local bad_tr2, err_tr2 = game.blood.set_blood_tint_r(-0.5)
            assert(not bad_tr2 and err_tr2)
            local bad_wg, err_wg = game.blood.set_body_wet_gloss(-0.4)
            assert(not bad_wg and err_wg)
            local bad_so, err_so = game.blood.set_body_stain_opacity(0.1)
            assert(not bad_so and err_so)
            local bad_ss, err_ss = game.blood.set_body_slope_sharpness(1.5)
            assert(not bad_ss and err_ss)
            local bad_bs, err_bs = game.blood.set_body_blood_scale(3.5)
            assert(not bad_bs and err_bs)
            local bad_bs2, err_bs2 = game.blood.set_settings({ body_blood_scale = 0.1 })
            assert(not bad_bs2 and err_bs2)

            -- Individual setters & getters + reset
            assert(game.blood.set_crisp_blood_decals(true) and game.blood.get_crisp_blood_decals() == true)
            assert(game.blood.set_blood_tint_r(0.6) and math.abs(game.blood.get_blood_tint_r() - 0.6) < 0.01)
            assert(game.blood.set_blood_tint_g(0.1) and math.abs(game.blood.get_blood_tint_g() - 0.1) < 0.01)
            assert(game.blood.set_blood_tint_b(0.1) and math.abs(game.blood.get_blood_tint_b() - 0.1) < 0.01)
            assert(game.blood.set_body_wet_gloss(0.9) and math.abs(game.blood.get_body_wet_gloss() - 0.9) < 0.01)
            assert(game.blood.set_body_stain_opacity(1.8) and math.abs(game.blood.get_body_stain_opacity() - 1.8) < 0.01)
            assert(game.blood.set_body_slope_sharpness(0.8) and math.abs(game.blood.get_body_slope_sharpness() - 0.8) < 0.01)
            assert(game.blood.set_body_blood_scale(1.5) and math.abs(game.blood.get_body_blood_scale() - 1.5) < 0.01)
            assert(game.blood.reset())
            local br = game.blood.settings()
            assert(br.crisp_blood_decals == false and br.blood_tint_r < -0.5 and br.blood_tint_g < -0.5 and br.blood_tint_b < -0.5)
            assert(br.body_wet_gloss < -0.5 and br.body_stain_opacity < -0.5 and br.body_slope_sharpness < -0.5)
            assert(math.abs(br.body_blood_scale - 1.0) < 0.01)

            -- Re-apply to verify host teardown auto-reverts all Phase 13 settings
            assert(game.blood.set_settings({
                crisp_blood_decals = true, blood_tint_r = 0.45, blood_tint_g = 0.08, blood_tint_b = 0.08,
                body_wet_gloss = 0.95, body_stain_opacity = 1.9, body_slope_sharpness = 0.85, body_blood_scale = 1.75,
            }))
            bsx.log('phase13_ok')
        end)
    )lua", R"({"name":"Phase13Test","version":"1.0.0","lua_api":9,"changes":true,"uses":["blood","physics","server_commands"]})");
    put(p13_dir / "phase13" / "tweaks.json", R"json({
        "schema_version": 6,
        "blood": {
            "crisp_blood_decals": true,
            "blood_tint_r": 0.35,
            "blood_tint_g": 0.06,
            "blood_tint_b": 0.05,
            "body_wet_gloss": 0.85,
            "body_stain_opacity": 1.6,
            "body_slope_sharpness": 0.75,
            "body_blood_scale": 1.4
        },
        "physics": {
            "unlock_disabled_destructibles": "safe_world_props"
        }
    })json");
    {
        Fake fp13;
        fp13.settings["HotReload"] = 0;
        fp13.settings["ServerCommands"] = 1;
        const auto sp13 = Directory(p13_dir / "phase13").changes_snapshot();
        fp13.settings["Changes/phase13"] = 1;
        fp13.strings["Changes.SHA256/phase13"] = changes_fingerprint(sp13);

        Host host(fp13.api, p13_dir, req, configured_limits(fp13.api));
        CHECK(host.start());
        fp13.send(BSX_EVENT_PLUGINS_LOADED);
        fp13.frame(1);
        bsx_world_ready_event wr{sizeof wr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        fp13.send(BSX_EVENT_WORLD_READY, &wr);
        fp13.frame(2);
        on(host, 1);
        CHECK(fp13.logged("phase13_ok"));
        CHECK(st.dest.unlock_disabled_destructibles == 2);
        CHECK(st.blood.crisp_blood_decals == true);
        CHECK(std::fabs(st.blood.blood_tint_r - 0.45f) < 0.01f);
        CHECK(std::fabs(st.blood.body_blood_scale - 1.75f) < 0.01f);
    }
    // Host shutdown must cleanly revert all Phase 13 tweaks back to vanilla defaults.
    CHECK(st.dest.unlock_disabled_destructibles == 0);
    CHECK(st.blood.crisp_blood_decals == false);
    CHECK(st.blood.blood_tint_r < -0.5f);
    CHECK(st.blood.blood_tint_g < -0.5f);
    CHECK(st.blood.blood_tint_b < -0.5f);
    CHECK(st.blood.body_wet_gloss < -0.5f);
    CHECK(st.blood.body_stain_opacity < -0.5f);
    CHECK(st.blood.body_slope_sharpness < -0.5f);
    CHECK(std::fabs(st.blood.body_blood_scale - 1.0f) < 0.01f);

    // ServerCommands=0 capability gating for game.blood.configure and set_destruction_unlock_disabled
    const auto p13_gate_dir = root / "v9_phase13_gated";
    script(p13_gate_dir, "phase13_gated", R"lua(
        bsx.on('world_ready', function()
            assert(game.blood.get_crisp_blood_decals() == false)
            assert(game.physics.get_destruction_unlock_disabled() == 0)
            local ok1, e1 = game.blood.configure({ crisp_blood_decals = true })
            assert(not ok1 and e1)
            local ok2, e2 = game.physics.set_destruction_unlock_disabled(1)
            assert(not ok2 and e2)
            bsx.log('phase13_gated_ok')
        end)
    )lua", R"({"name":"Phase13Gated","version":"1.0.0","lua_api":9,"changes":true,"uses":["blood","physics","server_commands"]})");
    {
        Fake fp13g;
        fp13g.settings["HotReload"] = 0;
        fp13g.settings["ServerCommands"] = 0;
        const auto sp13g = Directory(p13_gate_dir / "phase13_gated").changes_snapshot();
        fp13g.settings["Changes/phase13_gated"] = 1;
        fp13g.strings["Changes.SHA256/phase13_gated"] = changes_fingerprint(sp13g);

        Host host(fp13g.api, p13_gate_dir, req, configured_limits(fp13g.api));
        CHECK(host.start());
        fp13g.send(BSX_EVENT_PLUGINS_LOADED);
        fp13g.frame(1);
        bsx_world_ready_event wr{sizeof wr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        fp13g.send(BSX_EVENT_WORLD_READY, &wr);
        fp13g.frame(2);
        on(host, 1);
        CHECK(fp13g.logged("phase13_gated_ok"));
        auto* appr2 = host.approval_v2_service();
        CHECK(appr2 != nullptr);
        bsx_lua_pending_approval_v2 pending{};
        CHECK(appr2->list_pending(appr2->context, &pending, 1u) >= 1u);
        CHECK((pending.missing_caps_mask & BSX_LUA_CAP_SERVER_COMMANDS) != 0u);
    }

    // Phase 14: Full Creative Control Blood & Gore (IDs 6279-6281, weapon blood, Kliff spatter, BloodVfxPool)
    const auto p14_dir = root / "v9_phase14_blood_gore";
    script(p14_dir, "phase14", R"lua(
        bsx.on('world_ready', function()
            -- Initial values applied from tweaks.json v6 before world_ready
            local b0 = game.blood.settings()
            assert(b0.unlimited_blood_pools == true)
            assert(b0.multi_hit_blood_count == 5)
            assert(math.abs(b0.weapon_blood_lifetime_scale - 4.5) < 0.01)
            assert(math.abs(b0.weapon_blood_opacity_scale - 2.0) < 0.01)
            assert(b0.player_attacker_spatter == true)
            assert(math.abs(b0.player_spatter_intensity - 1.8) < 0.01)
            assert(math.abs(b0.player_blood_duration_sec - 150.0) < 0.01)
            assert(b0.spawn_hit_blood_pools == true)
            assert(b0.corpse_bleed_pools == true)
            assert(b0.arterial_spray_bursts == true)
            assert(b0.bloody_footprints == true)
            assert(b0.max_spawned_blood_pools == 192)
            assert(math.abs(b0.spawned_blood_scale - 0.75) < 0.01)
            assert(b0.pool_evictions_blocked >= 1)
            assert(b0.player_spatters_applied >= 1)
            assert(b0.footprints_spawned >= 1)
            assert(b0.spawned_blood_active >= 1 and b0.spawned_blood_total >= 1)

            local st0 = game.blood.status()
            assert(st0.pool_evictions_blocked >= 1)
            assert(st0.player_spatters_applied >= 1)
            assert(st0.footprints_spawned >= 1)
            assert(st0.spawned_blood_active >= 1 and st0.spawned_blood_total >= 1)
            assert(st0.popin_refreshes >= 0)

            -- Action helpers: clear_spawned_blood and clean_player_blood
            assert(game.blood.clear_spawned_blood())
            assert(game.blood.status().spawned_blood_active == 0)
            assert(game.blood.clean_player_blood())
            assert(game.blood.status().popin_refreshes >= 1)

            -- Range & integer validation
            local ok_m1, err_m1 = game.blood.set_multi_hit_blood_count(0)
            assert(not ok_m1 and err_m1)
            local ok_m2, err_m2 = game.blood.set_multi_hit_blood_count(6)
            assert(not ok_m2 and err_m2)
            local ok_m3, err_m3 = game.blood.set_multi_hit_blood_count(2.5)
            assert(not ok_m3 and err_m3)
            local ok_wl, err_wl = game.blood.set_weapon_blood_lifetime_scale(0.1)
            assert(not ok_wl and err_wl)
            local ok_wo, err_wo = game.blood.set_weapon_blood_opacity_scale(4.0)
            assert(not ok_wo and err_wo)
            local ok_pi, err_pi = game.blood.set_player_spatter_intensity(0.1)
            assert(not ok_pi and err_pi)
            local ok_pd, err_pd = game.blood.set_player_blood_duration_sec(500.0)
            assert(not ok_pd and err_pd)
            local ok_mp1, err_mp1 = game.blood.set_max_spawned_blood_pools(16)
            assert(not ok_mp1 and err_mp1)
            local ok_mp2, err_mp2 = game.blood.set_max_spawned_blood_pools(300)
            assert(not ok_mp2 and err_mp2)
            local ok_mp3, err_mp3 = game.blood.set_settings({ max_spawned_blood_pools = 64.5 })
            assert(not ok_mp3 and err_mp3)
            local ok_ss1, err_ss1 = game.blood.set_spawned_blood_scale(0.05)
            assert(not ok_ss1 and err_ss1)
            local ok_ss2, err_ss2 = game.blood.set_spawned_blood_scale(3.0)
            assert(not ok_ss2 and err_ss2)

            -- Individual setters & getters
            assert(game.blood.set_unlimited_blood_pools(false) and game.blood.get_unlimited_blood_pools() == false)
            assert(game.blood.set_multi_hit_blood_count(2) and game.blood.get_multi_hit_blood_count() == 2)
            assert(game.blood.set_weapon_blood_lifetime_scale(3.0) and math.abs(game.blood.get_weapon_blood_lifetime_scale() - 3.0) < 0.01)
            assert(game.blood.set_weapon_blood_opacity_scale(1.5) and math.abs(game.blood.get_weapon_blood_opacity_scale() - 1.5) < 0.01)
            assert(game.blood.set_player_attacker_spatter(false) and game.blood.get_player_attacker_spatter() == false)
            assert(game.blood.set_player_spatter_intensity(2.4) and math.abs(game.blood.get_player_spatter_intensity() - 2.4) < 0.01)
            assert(game.blood.set_player_blood_duration_sec(45.0) and math.abs(game.blood.get_player_blood_duration_sec() - 45.0) < 0.01)
            assert(game.blood.set_spawn_hit_blood_pools(false) and game.blood.get_spawn_hit_blood_pools() == false)
            assert(game.blood.set_corpse_bleed_pools(false) and game.blood.get_corpse_bleed_pools() == false)
            assert(game.blood.set_arterial_spray_bursts(false) and game.blood.get_arterial_spray_bursts() == false)
            assert(game.blood.set_bloody_footprints(false) and game.blood.get_bloody_footprints() == false)
            assert(game.blood.set_max_spawned_blood_pools(64) and game.blood.get_max_spawned_blood_pools() == 64)
            assert(game.blood.set_spawned_blood_scale(0.6) and math.abs(game.blood.get_spawned_blood_scale() - 0.6) < 0.01)

            -- game.blood.reset restores all Phase 14 fields to vanilla defaults
            assert(game.blood.reset())
            local br = game.blood.settings()
            assert(br.unlimited_blood_pools == false and br.multi_hit_blood_count == 3)
            assert(math.abs(br.weapon_blood_lifetime_scale - 1.0) < 0.01 and math.abs(br.weapon_blood_opacity_scale - 1.0) < 0.01)
            assert(br.player_attacker_spatter == false and math.abs(br.player_spatter_intensity - 1.0) < 0.01)
            assert(math.abs(br.player_blood_duration_sec - 90.0) < 0.01)
            assert(br.spawn_hit_blood_pools == false and br.corpse_bleed_pools == false)
            assert(br.arterial_spray_bursts == false and br.bloody_footprints == false)
            assert(br.max_spawned_blood_pools == 128)
            assert(math.abs(br.spawned_blood_scale - 1.0) < 0.01)

            -- Re-apply via configure to verify host teardown auto-reverts cleanly
            assert(game.blood.configure({
                unlimited_blood_pools = true,
                multi_hit_blood_count = 4,
                weapon_blood_lifetime_scale = 6.0,
                weapon_blood_opacity_scale = 2.5,
                player_attacker_spatter = true,
                player_spatter_intensity = 2.0,
                player_blood_duration_sec = 180.0,
                spawn_hit_blood_pools = true,
                corpse_bleed_pools = true,
                arterial_spray_bursts = true,
                bloody_footprints = true,
                max_spawned_blood_pools = 224,
                spawned_blood_scale = 0.85,
            }))
            bsx.log('phase14_ok')
        end)
    )lua", R"({"name":"Phase14Test","version":"1.0.0","lua_api":9,"changes":true,"uses":["blood","server_commands"]})");
    put(p14_dir / "phase14" / "tweaks.json", R"json({
        "schema_version": 6,
        "blood": {
            "unlimited_blood_pools": true,
            "multi_hit_blood_count": 5,
            "weapon_blood_lifetime_scale": 4.5,
            "weapon_blood_opacity_scale": 2.0,
            "player_attacker_spatter": true,
            "player_spatter_intensity": 1.8,
            "player_blood_duration_sec": 150.0,
            "spawn_hit_blood_pools": true,
            "corpse_bleed_pools": true,
            "arterial_spray_bursts": true,
            "bloody_footprints": true,
            "max_spawned_blood_pools": 192,
            "spawned_blood_scale": 0.75
        }
    })json");
    {
        Fake fp14;
        fp14.settings["HotReload"] = 0;
        fp14.settings["ServerCommands"] = 1;
        const auto sp14 = Directory(p14_dir / "phase14").changes_snapshot();
        fp14.settings["Changes/phase14"] = 1;
        fp14.strings["Changes.SHA256/phase14"] = changes_fingerprint(sp14);

        Host host(fp14.api, p14_dir, req, configured_limits(fp14.api));
        CHECK(host.start());
        fp14.send(BSX_EVENT_PLUGINS_LOADED);
        fp14.frame(1);
        bsx_world_ready_event wr{sizeof wr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        fp14.send(BSX_EVENT_WORLD_READY, &wr);
        fp14.frame(2);
        on(host, 1);
        CHECK(fp14.logged("phase14_ok"));
        CHECK(st.blood_clear_calls >= 1);
        CHECK(st.blood_clean_calls >= 1);
        CHECK(st.blood.unlimited_blood_pools == true);
        CHECK(st.blood.multi_hit_blood_count == 4);
        CHECK(std::fabs(st.blood.weapon_blood_lifetime_scale - 6.0f) < 0.01f);
        CHECK(st.blood.max_spawned_blood_pools == 224);
        CHECK(std::fabs(st.blood.spawned_blood_scale - 0.85f) < 0.01f);
    }
    // Host shutdown must cleanly revert all Phase 14 blood settings to vanilla defaults.
    CHECK(st.blood.unlimited_blood_pools == false);
    CHECK(st.blood.multi_hit_blood_count == 3);
    CHECK(std::fabs(st.blood.weapon_blood_lifetime_scale - 1.0f) < 0.01f);
    CHECK(std::fabs(st.blood.weapon_blood_opacity_scale - 1.0f) < 0.01f);
    CHECK(st.blood.player_attacker_spatter == false);
    CHECK(std::fabs(st.blood.player_spatter_intensity - 1.0f) < 0.01f);
    CHECK(std::fabs(st.blood.player_blood_duration_sec - 90.0f) < 0.01f);
    CHECK(st.blood.spawn_hit_blood_pools == false);
    CHECK(st.blood.corpse_bleed_pools == false);
    CHECK(st.blood.arterial_spray_bursts == false);
    CHECK(st.blood.bloody_footprints == false);
    CHECK(st.blood.max_spawned_blood_pools == 128);
    CHECK(std::fabs(st.blood.spawned_blood_scale - 1.0f) < 0.01f);

    // ServerCommands=0 capability gating & BSX.Lua.Approval/2 detection for clear_spawned_blood / clean_player_blood
    const auto p14_gate_dir = root / "v9_phase14_gated";
    script(p14_gate_dir, "phase14_gated", R"lua(
        bsx.on('world_ready', function()
            assert(game.blood.get_unlimited_blood_pools() == false)
            assert(game.blood.get_multi_hit_blood_count() == 3)
            local ok1, e1 = game.blood.clear_spawned_blood()
            assert(not ok1 and e1)
            local ok2, e2 = game.blood.clean_player_blood()
            assert(not ok2 and e2)
            bsx.log('phase14_gated_ok')
        end)
    )lua", R"({"name":"Phase14Gated","version":"1.0.0","lua_api":9,"changes":true,"uses":["blood","server_commands"]})");
    {
        Fake fp14g;
        fp14g.settings["HotReload"] = 0;
        fp14g.settings["ServerCommands"] = 0;
        const auto sp14g = Directory(p14_gate_dir / "phase14_gated").changes_snapshot();
        fp14g.settings["Changes/phase14_gated"] = 1;
        fp14g.strings["Changes.SHA256/phase14_gated"] = changes_fingerprint(sp14g);

        Host host(fp14g.api, p14_gate_dir, req, configured_limits(fp14g.api));
        CHECK(host.start());
        fp14g.send(BSX_EVENT_PLUGINS_LOADED);
        fp14g.frame(1);
        bsx_world_ready_event wr{sizeof wr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        fp14g.send(BSX_EVENT_WORLD_READY, &wr);
        fp14g.frame(2);
        on(host, 1);
        CHECK(fp14g.logged("phase14_gated_ok"));
        auto* appr2 = host.approval_v2_service();
        CHECK(appr2 != nullptr);
        bsx_lua_pending_approval_v2 pending{};
        CHECK(appr2->list_pending(appr2->context, &pending, 1u) >= 1u);
        CHECK((pending.missing_caps_mask & BSX_LUA_CAP_SERVER_COMMANDS) != 0u);
    }

    // Batch-setter resilience, player_only/npc_only swap, reset runtime hooks, and save-load tweak preservation
    {
        struct BatchState {
            Api9State* base = nullptr;
            bool fail_impulse = false;
            float rag_impulse = 1.0f;
            float rag_bowling_thresh = 0.0f;
            int reset_ragdoll_calls = 0;
            int reset_physics_calls = 0;
            int reset_world_calls = 0;
            int reapply_impulse_calls = 0;
        };
        BatchState bst{&st};
        Requirements req2{};
        req2.user = &bst;
        // Bind only the callbacks exercised by this test so every lambda receives BatchState*.
        req2.set_blood_player_only = [](void* p, bool en, std::string& err) {
            auto* b = static_cast<BatchState*>(p);
            if (en && b->base->blood.npc_only) {
                err = "player_only and npc_only cannot both be true";
                return false;
            }
            b->base->blood.player_only = en;
            return true;
        };
        req2.get_blood_player_only = [](void* p) { return static_cast<BatchState*>(p)->base->blood.player_only; };
        req2.set_blood_npc_only = [](void* p, bool en, std::string& err) {
            auto* b = static_cast<BatchState*>(p);
            if (en && b->base->blood.player_only) {
                err = "player_only and npc_only cannot both be true";
                return false;
            }
            b->base->blood.npc_only = en;
            return true;
        };
        req2.get_blood_npc_only = [](void* p) { return static_cast<BatchState*>(p)->base->blood.npc_only; };
        req2.set_blood_decal_lifetime_scale = [](void* p, float v, std::string&) {
            static_cast<BatchState*>(p)->base->blood.decal_lifetime_scale = v;
            return true;
        };
        req2.get_blood_decal_lifetime_scale = [](void* p) {
            return static_cast<BatchState*>(p)->base->blood.decal_lifetime_scale;
        };
        req2.set_ragdoll_impulse_scale = [](void* p, float v, std::string& err) {
            auto* b = static_cast<BatchState*>(p);
            if (b->fail_impulse) {
                err = "simulated impulse failure";
                return false;
            }
            b->rag_impulse = v;
            ++b->reapply_impulse_calls;
            return true;
        };
        req2.get_ragdoll_impulse_scale = [](void* p) { return static_cast<BatchState*>(p)->rag_impulse; };
        req2.set_ragdoll_bowling_trip_threshold = [](void* p, float v, std::string&) {
            static_cast<BatchState*>(p)->rag_bowling_thresh = v;
            return true;
        };
        req2.get_ragdoll_bowling_trip_threshold = [](void* p) {
            return static_cast<BatchState*>(p)->rag_bowling_thresh;
        };
        req2.set_destruction_persistent = [](void* p, bool en, std::string&) {
            static_cast<BatchState*>(p)->base->dest.persistent = en;
            return true;
        };
        req2.get_destruction_persistent = [](void* p) { return static_cast<BatchState*>(p)->base->dest.persistent; };
        req2.set_world_gravity_scale = [](void* p, float v, std::string&) {
            static_cast<BatchState*>(p)->base->dest.world_gravity_scale = v;
            return true;
        };
        req2.get_world_gravity_scale = [](void* p) { return static_cast<BatchState*>(p)->base->dest.world_gravity_scale; };
        req2.reset_ragdoll_runtime = [](void* p) { ++static_cast<BatchState*>(p)->reset_ragdoll_calls; };
        req2.reset_physics_runtime = [](void* p) { ++static_cast<BatchState*>(p)->reset_physics_calls; };
        req2.reset_world_observers = [](void* p) {
            auto* b = static_cast<BatchState*>(p);
            ++b->reset_world_calls;
            // Simulate save-load runtime reset clearing native values until host reapplies gameplay_tweaks.
            b->rag_impulse = 1.0f;
            b->rag_bowling_thresh = 0.0f;
        };
        req2.clear_spawned_blood = [](void*, std::string&) { return true; };
        req2.clean_player_blood = [](void*, std::string&) { return true; };
        req2.exact_build = [](void*) -> uint32_t { return 3850u; };
        req2.install_server_queue = nullptr;
        req2.reset_server_queue = nullptr;

        const auto batch_dir = root / "v9_batch_resilience";
        script(batch_dir, "batch_resilience", R"lua(
            local ran = false
            bsx.on('world_ready', function()
                if ran then return end
                ran = true
                -- 1. Swap player_only <-> npc_only in one table without false conflict; reject both true upfront.
                assert(game.blood.set_settings({ player_only = true, npc_only = false, decal_lifetime_scale = 2.5 }))
                assert(game.blood.set_settings({ player_only = false, npc_only = true }))
                local ok_both, err_both = game.blood.set_settings({ decal_lifetime_scale = 9.0, player_only = true, npc_only = true })
                assert(not ok_both and err_both)
                assert(game.blood.settings().decal_lifetime_scale == 2.5)

                -- 2. Upfront argument validation does not mutate earlier fields on type error.
                local ok_bad, err_bad = game.physics.set_destruction({ persistent = true, world_gravity_scale = "bad" })
                assert(not ok_bad and err_bad)
                assert(game.physics.destruction().persistent == false)

                -- 3. Best-effort batch apply continues past a runtime failure on an early field.
                local ok_rag, err_rag = game.physics.set_ragdoll_tuning({ impulse_scale = 2.0, bowling_trip_threshold = 7.5 })
                assert(not ok_rag and err_rag)
                assert(game.physics.ragdoll_tuning().bowling_trip_threshold == 7.5)

                -- 4. Reset hooks fire when reverting the sole active script's tuning.
                assert(game.physics.reset_ragdoll_tuning())
                assert(game.physics.reset())
                bsx.log('batch_phase1_ok')
            end)
            bsx.on('key', function()
                -- Set tweaks before save-load to test preservation + reapply.
                assert(game.physics.set_ragdoll_tuning({ impulse_scale = 3.25, bowling_trip_threshold = 6.5 }))
                bsx.log('batch_phase2_set')
            end)
        )lua", R"({"name":"BatchResilience","version":"1.0.0","lua_api":9,"changes":true,"uses":["blood","physics","server_commands"]})");

        bst.fail_impulse = true;
        st.blood.player_only = false;
        st.blood.npc_only = false;
        st.blood.decal_lifetime_scale = 1.0f;
        st.dest.persistent = false;
        bst.rag_impulse = 1.0f;
        bst.rag_bowling_thresh = 0.0f;

        Fake fb;
        fb.settings["HotReload"] = 0;
        fb.settings["ServerCommands"] = 1;
        const auto sfb = Directory(batch_dir / "batch_resilience").changes_snapshot();
        fb.settings["Changes/batch_resilience"] = 1;
        fb.strings["Changes.SHA256/batch_resilience"] = changes_fingerprint(sfb);

        Host host(fb.api, batch_dir, req2, configured_limits(fb.api));
        CHECK(host.start());
        fb.send(BSX_EVENT_PLUGINS_LOADED);
        fb.frame(1);
        bsx_world_ready_event wr{sizeof wr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        fb.send(BSX_EVENT_WORLD_READY, &wr);
        fb.frame(2);
        on(host, 1);
        CHECK(fb.logged("batch_phase1_ok"));
        CHECK(st.blood.player_only == false);
        CHECK(st.blood.npc_only == true);
        CHECK(bst.reset_ragdoll_calls >= 1);
        CHECK(bst.reset_physics_calls >= 1);

        // Now allow impulse_scale, set tweaks via key event, trigger SAVE_LOAD -> WORLD_READY, verify automatic reapply!
        bst.fail_impulse = false;
        bst.reapply_impulse_calls = 0;
        bsx_key_event ke{sizeof ke, 0x41, 1, 0};
        fb.send(BSX_EVENT_KEY, &ke);
        fb.frame(3);
        CHECK(fb.logged("batch_phase2_set"));
        CHECK(std::fabs(bst.rag_impulse - 3.25f) < 0.01f);
        CHECK(std::fabs(bst.rag_bowling_thresh - 6.5f) < 0.01f);

        fb.send(BSX_EVENT_SAVE_LOAD);
        fb.frame(4);
        CHECK(bst.reset_world_calls >= 1);
        CHECK(std::fabs(bst.rag_impulse - 1.0f) < 0.01f);

        fb.send(BSX_EVENT_WORLD_READY, &wr);
        fb.frame(5);
        CHECK(std::fabs(bst.rag_impulse - 3.25f) < 0.01f);
        CHECK(std::fabs(bst.rag_bowling_thresh - 6.5f) < 0.01f);
        CHECK(bst.reapply_impulse_calls >= 2);
    }

    // 11. Read-only (unapproved) havok_physics_ragdoll_blood smoke test:
    // loading without Changes approval must stay on with 0 Lua errors across all panel buttons/toggles.
    {
        const auto ro_dir = root / "v9_havok_readonly";
        fs::create_directories(ro_dir);
        fs::copy(fs::u8path(BSX_LUA_EXAMPLES_DIR) / "havok_physics_ragdoll_blood",
                 ro_dir / "havok_physics_ragdoll_blood", fs::copy_options::recursive);

        Fake ro_fake;
        ro_fake.settings["HotReload"] = 0;
        ro_fake.settings["ServerCommands"] = 1;
        ro_fake.settings["SnapshotProvider"] = 1;
        // Deliberately omit Changes and Changes.SHA256 so the script loads in read-only mode.

        Requirements ro_req{};
        ro_req.require_ids = [](void*, const std::vector<std::string>&) { return std::string{}; };
        ro_req.address = [](void*, std::string_view) { return Address{0x1000u, "resolved"}; };
        ro_req.value = [](void*, std::string_view) { return Value{true, 0u, "resolved"}; };
        ro_req.exact_build = [](void*) -> uint32_t { return 3850u; };
        ro_req.install_snapshot = [](void*, std::string&) -> bool { return true; };
        ro_req.snapshot_world = [](void*, uint32_t, WorldSnapshot& out, std::string&) -> bool {
            out.controlled = 0x100000ULL;
            out.controlled_key = 1001u;
            out.total_count = 2u;
            SnapshotActor p{};
            p.address = 0x100000ULL; p.key = 1001u; p.controlled = true; p.has_position = true;
            p.position[0] = 10.0; p.position[1] = 5.0; p.position[2] = 20.0;
            SnapshotActor npc{};
            npc.address = 0x200000ULL; npc.key = 2002u; npc.controlled = false; npc.dead = false;
            npc.has_position = true;
            npc.position[0] = 12.0; npc.position[1] = 5.0; npc.position[2] = 20.0;
            out.actors = {p, npc};
            return true;
        };
        ro_req.get_blood_settings = [](void*, BloodSettingsConfig& out) -> bool {
            out = BloodSettingsConfig{};
            return true;
        };
        ro_req.get_destruction_settings = [](void*, DestructionSettingsConfig& out) -> bool {
            out = DestructionSettingsConfig{};
            return true;
        };
        ro_req.get_ragdoll_tuning = [](void*, RagdollTuningConfig& out) -> bool {
            out = RagdollTuningConfig{};
            return true;
        };

        Host ro_host(ro_fake.api, ro_dir, ro_req, configured_limits(ro_fake.api));
        CHECK(ro_host.start());
        ro_fake.send(BSX_EVENT_PLUGINS_LOADED);
        uint64_t frame_no = 1;
        ro_fake.frame(frame_no);
        bsx_world_ready_event ro_wr{sizeof ro_wr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        ro_fake.send(BSX_EVENT_WORLD_READY, &ro_wr);
        ro_fake.frame(++frame_no);
        {
            const auto st_rows = ro_host.status();
            CHECK(st_rows.size() == 1);
            CHECK(st_rows[0].state.find("on (read-only:") == 0);
            CHECK(st_rows[0].error_count == 0);
            CHECK(st_rows[0].last_error.empty());
        }

        auto* u5 = ro_host.ui_v5_service();
        CHECK(u5 != nullptr);
        std::vector<bsx_lua_ui_panel_v5> panels(BSX_LUA_UI_V5_MAX_PANELS);
        const auto pcnt = u5->snapshot(u5->context, panels.data(), panels.size());
        CHECK(pcnt == 6);

        const std::vector<std::string_view> target_buttons = {
            "Clean Player Blood",
            "Clear Spawned Blood",
            "Break Radius (12m)",
            "Blast ALL Bodies (16m)",
            "Anti-Grav Pulse (16m)",
            "Wake Nearby Physics (16m)",
            "Ragdoll Player",
            "Stand Up Player",
            "Ragdoll Nearest NPC",
            "Stand Up Nearest NPC",
            "Launch Player Up",
            "Blast Nearby NPCs",
            "Head/Limb Whip Test",
            "Upper Pulse NPC",
            "Upper Spring NPC",
            "Trip / Fall Nearest NPC",
            "Trip / Fall Player",
            "Go to Test Area",
            "Return From Test Area",
            "Spawn Selected Ahead",
            "Quick: Punching Bag",
            "Remove Last",
            "Clear All",
            "Spawn Selected Prop",
            "Remove Last Prop",
            "Clear All Props",
            "Wooden Watchtower",
            "Crate Pyramid",
            "Explosive Barrels",
            "Siege Catapult",
            "Barricade Wall",
        };
        std::size_t buttons_clicked = 0;
        bool toggled_vortex = false;
        bool toggled_pacify = false;
        for (std::size_t pi = 0; pi < pcnt; ++pi) {
            for (uint32_t wi = 0; wi < panels[pi].widget_count; ++wi) {
                const auto& wd = panels[pi].widgets[wi];
                const std::string_view lbl(wd.label);
                if (wd.kind == BSX_LUA_UI_BUTTON) {
                    if (std::find(target_buttons.begin(), target_buttons.end(), lbl) != target_buttons.end()) {
                        CHECK(u5->submit_action(u5->context, panels[pi].panel_id, wd.widget_id,
                                                BSX_LUA_UI_BUTTON, 0, 0.0f, 0, nullptr, nullptr) == 1);
                        ro_fake.frame(++frame_no);
                        ++buttons_clicked;
                    }
                } else if (wd.kind == BSX_LUA_UI_CHECKBOX) {
                    if (lbl == "Physics Vortex (Active)") {
                        CHECK(u5->submit_action(u5->context, panels[pi].panel_id, wd.widget_id,
                                                BSX_LUA_UI_CHECKBOX, 1, 0.0f, 0, nullptr, nullptr) == 1);
                        ro_fake.frame(++frame_no);
                        toggled_vortex = true;
                    } else if (lbl == "Pacify All Nearby Enemies (Global Non-Aggression)") {
                        CHECK(u5->submit_action(u5->context, panels[pi].panel_id, wd.widget_id,
                                                BSX_LUA_UI_CHECKBOX, 1, 0.0f, 0, nullptr, nullptr) == 1);
                        ro_fake.frame(++frame_no);
                        toggled_pacify = true;
                    }
                }
            }
        }
        CHECK(buttons_clicked == target_buttons.size());
        CHECK(toggled_vortex);
        CHECK(toggled_pacify);

        // Advance past the 30-frame periodic refresh_status tick to verify zero timer/frame errors.
        for (int f = 0; f < 35; ++f) {
            ro_fake.frame(++frame_no);
        }
        {
            const auto st_rows = ro_host.status();
            CHECK(st_rows.size() == 1);
            CHECK(st_rows[0].state.find("on (read-only:") == 0);
            CHECK(st_rows[0].error_count == 0);
            CHECK(st_rows[0].last_error.empty());
        }

        const auto pcnt2 = u5->snapshot(u5->context, panels.data(), panels.size());
        CHECK(pcnt2 == 6);
        bool saw_readonly_status = false;
        bool saw_vortex_off = false;
        int arena_readonly_msgs = 0;
        for (std::size_t pi = 0; pi < pcnt2; ++pi) {
            const std::string_view title(panels[pi].title);
            for (uint32_t wi = 0; wi < panels[pi].widget_count; ++wi) {
                const auto& wd = panels[pi].widgets[wi];
                const std::string_view lbl(wd.label);
                CHECK(lbl.find("requires updated BSX.Lua.dll") == std::string_view::npos);
                if (title == "Blood & Gore" && wd.kind == BSX_LUA_UI_TEXT &&
                    lbl.find("[READ-ONLY]") != std::string_view::npos) {
                    saw_readonly_status = true;
                }
                if (title == "Destruction & Havok Powers" && wd.kind == BSX_LUA_UI_CHECKBOX &&
                    lbl == "Physics Vortex (Active)") {
                    CHECK(wd.bool_value == 0);
                    saw_vortex_off = true;
                }
                if (title == "Test Arena & Spawner" && wd.kind == BSX_LUA_UI_TEXT &&
                    lbl.find("Read-only mode: approve script changes in BSX Overlay") != std::string_view::npos) {
                    ++arena_readonly_msgs;
                }
            }
        }
        CHECK(saw_readonly_status);
        CHECK(saw_vortex_off);
        CHECK(arena_readonly_msgs == 3);
    }

    // 12A. Watchdog::HostPause coverage for game.player_position, game.player_state,
    //      and API 9 blood/physics/world status getters and batch setters.
    {
        const auto hp9_dir = root / "v9_hostpause";
        script(hp9_dir, "hp9_mod", R"lua(
            bsx.on("world_ready", function()
                local bs = assert(game.blood.status())
                local bcfg = assert(game.blood.settings())
                local dcfg = assert(game.physics.destruction())
                local rcfg = assert(game.physics.ragdoll_tuning())
                local acts = assert(game.world.spawned_actors())
                local props = assert(game.world.spawned_props())
                local ps = assert(game.player_state())
                local pos, pos_err = game.player_position()
                assert(pos == nil and pos_err == "no world yet", tostring(pos_err))
                assert(bs and bcfg and dcfg and rcfg and ps.world_ready)
                assert(type(acts) == "table" and type(props) == "table")
                assert(game.blood.set_settings({ decal_lifetime_scale = 2.0 }))
                assert(game.physics.set_destruction({ persistent = true }))
                assert(game.physics.set_ragdoll_tuning({ impulse_scale = 1.5 }))
                bsx.log("API9_HOST_PAUSE_OK")
            end)
        )lua", R"({"name":"Hp9Mod","version":"1.0.0","lua_api":9,"changes":true,"uses":["blood","physics","snapshots","positions","server_commands"]})");

        Fake h9_fake;
        h9_fake.settings["HotReload"] = 0;
        h9_fake.settings["TimeBudgetMs"] = 50;
        h9_fake.settings["SnapshotProvider"] = 1;
        h9_fake.settings["ServerCommands"] = 1;
        const auto snap9 = Directory(hp9_dir / "hp9_mod").changes_snapshot();
        h9_fake.settings["Changes/hp9_mod"] = 1;
        h9_fake.strings["Changes.SHA256/hp9_mod"] = changes_fingerprint(snap9);

        static std::uintptr_t zero_world_ptr = 0;
        Requirements h9_req{};
        h9_req.user = &zero_world_ptr;
        h9_req.require_ids = [](void*, const std::vector<std::string>&) { return std::string{}; };
        h9_req.address = [](void* u, std::string_view name) -> Address {
            if (name == "WorldSystem::sInstance") {
                std::this_thread::sleep_for(std::chrono::milliseconds(60));
                return {reinterpret_cast<std::uintptr_t>(u), "resolved"};
            }
            return {0x1000u, "resolved"};
        };
        h9_req.value = [](void*, std::string_view name) -> Value {
            if (name == "TransformSnapshot::RelativeFrame") return {true, 0x38u, "resolved"};
            return {true, 0u, "resolved"};
        };
        h9_req.exact_build = [](void*) -> uint32_t { return 3850u; };
        h9_req.install_snapshot = [](void*, std::string&) -> bool { return true; };
        h9_req.snapshot_world = [](void*, uint32_t, WorldSnapshot& out, std::string&) -> bool {
            std::this_thread::sleep_for(std::chrono::milliseconds(60));
            out.sequence = 1;
            return true;
        };
        h9_req.read_player_state = [](void*, PlayerStateSnapshot& out, std::string&) -> bool {
            std::this_thread::sleep_for(std::chrono::milliseconds(60));
            out.has_in_safe_zone = true;
            return true;
        };
        h9_req.get_blood_settings = [](void*, BloodSettingsConfig& out) -> bool {
            std::this_thread::sleep_for(std::chrono::milliseconds(60));
            out = BloodSettingsConfig{};
            return true;
        };
        h9_req.set_blood_decal_lifetime_scale = [](void*, float, std::string&) -> bool {
            std::this_thread::sleep_for(std::chrono::milliseconds(60));
            return true;
        };
        h9_req.get_destruction_settings = [](void*, DestructionSettingsConfig& out) -> bool {
            std::this_thread::sleep_for(std::chrono::milliseconds(60));
            out = DestructionSettingsConfig{};
            return true;
        };
        h9_req.set_destruction_persistent = [](void*, bool, std::string&) -> bool {
            std::this_thread::sleep_for(std::chrono::milliseconds(60));
            return true;
        };
        h9_req.get_ragdoll_tuning = [](void*, RagdollTuningConfig& out) -> bool {
            std::this_thread::sleep_for(std::chrono::milliseconds(60));
            out = RagdollTuningConfig{};
            return true;
        };
        h9_req.set_ragdoll_impulse_scale = [](void*, float, std::string&) -> bool {
            std::this_thread::sleep_for(std::chrono::milliseconds(60));
            return true;
        };
        h9_req.list_owned_actors = [](void*, uint64_t, std::vector<SpawnedActorInfo>&) -> bool {
            std::this_thread::sleep_for(std::chrono::milliseconds(60));
            return true;
        };
        h9_req.list_owned_props = [](void*, uint64_t, std::vector<SpawnedPropInfo>&) -> bool {
            std::this_thread::sleep_for(std::chrono::milliseconds(60));
            return true;
        };

        Host h9_host(h9_fake.api, hp9_dir, h9_req, configured_limits(h9_fake.api));
        CHECK(h9_host.start());
        h9_fake.send(BSX_EVENT_PLUGINS_LOADED);
        h9_fake.frame(1);
        bsx_world_ready_event h9_wr{sizeof h9_wr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        h9_fake.send(BSX_EVENT_WORLD_READY, &h9_wr);
        h9_fake.frame(2);
        on(h9_host, 1);
        CHECK(h9_fake.logged("API9_HOST_PAUSE_OK"));
        if (h9_host.status()[0].error_count) std::cerr << "12A HostPause: " << h9_host.status()[0].last_error << '\n';
        CHECK(h9_host.status()[0].error_count == 0);
    }

    // 12B. havok_physics_ragdoll_blood must not poll status/position before world_ready or after title_screen,
    //      must not retry deterministic player_position failures, and must survive slow host calls under TimeBudgetMs=100.
    {
        const auto wd_dir = root / "v9_havok_watchdog";
        fs::create_directories(wd_dir);
        fs::copy(fs::u8path(BSX_LUA_EXAMPLES_DIR) / "havok_physics_ragdoll_blood",
                 wd_dir / "havok_physics_ragdoll_blood", fs::copy_options::recursive);

        struct WatchdogCounters {
            std::uintptr_t zero_world = 0;
            int blood_calls = 0;
            int dest_calls = 0;
            int rag_calls = 0;
            int world_pos_lookups = 0;
        } counters;

        Fake wd_fake;
        wd_fake.settings["HotReload"] = 0;
        wd_fake.settings["TimeBudgetMs"] = 100;
        wd_fake.settings["SnapshotProvider"] = 1;
        wd_fake.settings["ServerCommands"] = 1;

        Requirements wd_req{};
        wd_req.user = &counters;
        wd_req.require_ids = [](void*, const std::vector<std::string>&) { return std::string{}; };
        wd_req.address = [](void* u, std::string_view name) -> Address {
            auto& c = *static_cast<WatchdogCounters*>(u);
            if (name == "WorldSystem::sInstance") {
                ++c.world_pos_lookups;
                std::this_thread::sleep_for(std::chrono::milliseconds(120));
                return {reinterpret_cast<std::uintptr_t>(&c.zero_world), "resolved"};
            }
            return {0x1000u, "resolved"};
        };
        wd_req.value = [](void*, std::string_view name) -> Value {
            if (name == "TransformSnapshot::RelativeFrame") return {true, 0x38u, "resolved"};
            return {true, 0u, "resolved"};
        };
        wd_req.exact_build = [](void*) -> uint32_t { return 3850u; };
        wd_req.install_snapshot = [](void*, std::string&) -> bool { return true; };
        wd_req.snapshot_world = [](void*, uint32_t, WorldSnapshot& out, std::string&) -> bool {
            out.sequence = 1;
            return true;
        };
        wd_req.get_blood_settings = [](void* u, BloodSettingsConfig& out) -> bool {
            ++static_cast<WatchdogCounters*>(u)->blood_calls;
            std::this_thread::sleep_for(std::chrono::milliseconds(120));
            out = BloodSettingsConfig{};
            return true;
        };
        wd_req.get_destruction_settings = [](void* u, DestructionSettingsConfig& out) -> bool {
            ++static_cast<WatchdogCounters*>(u)->dest_calls;
            std::this_thread::sleep_for(std::chrono::milliseconds(120));
            out = DestructionSettingsConfig{};
            return true;
        };
        wd_req.get_ragdoll_tuning = [](void* u, RagdollTuningConfig& out) -> bool {
            ++static_cast<WatchdogCounters*>(u)->rag_calls;
            std::this_thread::sleep_for(std::chrono::milliseconds(120));
            out = RagdollTuningConfig{};
            return true;
        };

        const auto wd_limits = configured_limits(wd_fake.api);
        CHECK(!wd_limits.hot_reload);
        Host wd_host(wd_fake.api, wd_dir, wd_req, wd_limits);
        CHECK(wd_host.start());
        wd_fake.send(BSX_EVENT_PLUGINS_LOADED);
        uint64_t frame_no = 0;
        for (int i = 0; i < 65; ++i) {
            wd_fake.frame(++frame_no);
        }
        CHECK(counters.blood_calls == 0);
        CHECK(counters.dest_calls == 0);
        CHECK(counters.rag_calls == 0);
        CHECK(counters.world_pos_lookups == 0);
        {
            const auto st_rows = wd_host.status();
            CHECK(st_rows.size() == 1);
            if (st_rows[0].error_count) std::cerr << "Havok watchdog pre-world: " << st_rows[0].last_error << '\n';
            CHECK(st_rows[0].error_count == 0);
        }

        bsx_world_ready_event wd_wr{sizeof wd_wr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        wd_fake.send(BSX_EVENT_WORLD_READY, &wd_wr);
        for (int i = 0; i < 35; ++i) {
            wd_fake.frame(++frame_no);
        }
        {
            const auto st_rows = wd_host.status();
            CHECK(st_rows.size() == 1);
            CHECK(st_rows[0].state.find("on (read-only:") == 0);
            if (st_rows[0].error_count) std::cerr << "Havok watchdog: " << st_rows[0].last_error << '\n';
            CHECK(st_rows[0].error_count == 0);
            CHECK(st_rows[0].last_error.empty());
        }
        CHECK(counters.blood_calls >= 1);
        CHECK(counters.dest_calls >= 1);
        CHECK(counters.rag_calls >= 1);
        CHECK(counters.world_pos_lookups <= 2);

        bsx_title_screen_event wd_title{sizeof(wd_title), reinterpret_cast<void*>(0x10)};
        wd_fake.send(BSX_EVENT_TITLE_SCREEN, &wd_title);
        counters.blood_calls = 0;
        counters.dest_calls = 0;
        counters.rag_calls = 0;
        counters.world_pos_lookups = 0;
        for (int i = 0; i < 35; ++i) {
            wd_fake.frame(++frame_no);
        }
        CHECK(counters.blood_calls == 0);
        CHECK(counters.dest_calls == 0);
        CHECK(counters.rag_calls == 0);
        CHECK(counters.world_pos_lookups == 0);
        {
            const auto st_rows = wd_host.status();
            CHECK(st_rows.size() == 1);
            if (st_rows[0].error_count) std::cerr << "Havok watchdog post-title: " << st_rows[0].last_error << '\n';
            CHECK(st_rows[0].error_count == 0);
        }
    }

    // A deliberate reload must complete cleanup while the old panel is stopping.
    {
        Fake reload_fake;
        reload_fake.settings["HotReload"] = 1;
        auto limits = configured_limits(reload_fake.api);
        limits.dev_mode = true; // logs each actual reload
        Requirements req_reload{};
        req_reload.require_ids = [](void*, const std::vector<std::string>&) { return std::string{}; };
        Host host_reload(reload_fake.api, root / "v9_havok_watchdog", req_reload, limits);
        CHECK(host_reload.start());
        reload_fake.send(BSX_EVENT_PLUGINS_LOADED);
        reload_fake.frame(1);
        HostTestAccess::settle(host_reload, "havok_physics_ragdoll_blood");
        reload_fake.frame(2);
        CHECK(reload_fake.logged("[havok_physics_ragdoll_blood] DevMode reloading"));
        const auto rows = host_reload.status();
        CHECK(rows.size() == 1 && rows[0].state.find("on (read-only:") == 0);
        CHECK(rows[0].error_count == 0 && rows[0].last_error.empty());
    }

    // 12C. Watchdog::HostPause coverage for bsx.system.info, bsx.memory.info, bsx.i18n.*,
    //      bsx.ui.mouse, and remaining game.* getters under TimeBudgetMs=50 (>600 ms total host wait).
    {
        const auto hp_sys_dir = root / "v9_hostpause_os_svc";
        script(hp_sys_dir, "hp_sys_mod", R"lua(
            bsx.on("world_ready", function()
                local tr = bsx.i18n.load({ ENG = { ok = "1" } })
                local code = bsx.i18n.language()
                local rtl = bsx.i18n.is_rtl()
                local langs = bsx.i18n.languages()
                local sys = bsx.system.info()
                local mem = bsx.memory.info()
                local mouse = bsx.ui.mouse()
                local dof = game.camera.dof()
                local ts = game.world.time_scale()
                local lb = game.ui.letterbox()
                local gc = game.input.gamepad_camera()
                local rs = game.render and game.render.resolution_scale and game.render.resolution_scale() or 1.0
                assert(tr and tr("ok") == "1" and type(code) == "string" and rtl == false and type(langs) == "table")
                assert(sys and sys.viewport_w > 0 and mem and mem.working_set_mb > 0 and mouse and mouse.overlay_open)
                assert(dof and ts == 1.0 and lb and gc and rs == 1.0)
                bsx.log("HOSTPAUSE_OS_SVC_OK")
            end)
        )lua", R"({"name":"HpSysMod","version":"1.0.0","lua_api":9,"uses":["ui","hud","camera"]})");

        bsx_locale_service_v1 slow_locale{};
        slow_locale.struct_size = sizeof(slow_locale);
        slow_locale.api_version = BSX_LOCALE_VERSION;
        slow_locale.revision = [](void*) -> uint64_t { return 1; };
        slow_locale.snapshot = [](void*, bsx_locale_snapshot_v1* out) -> bsx_result {
            std::this_thread::sleep_for(std::chrono::milliseconds(85));
            out->api_version = BSX_LOCALE_VERSION;
            out->revision = 1;
            out->source = BSX_LOCALE_SOURCE_DEFAULT;
            std::snprintf(out->code, sizeof(out->code), "ENG");
            std::snprintf(out->native_name, sizeof(out->native_name), "English");
            std::snprintf(out->game_code, sizeof(out->game_code), "ENG");
            std::snprintf(out->override_code, sizeof(out->override_code), "auto");
            return BSX_OK;
        };
        slow_locale.language_count = [](void*) -> uint32_t { return 1; };
        slow_locale.language_at = [](void*, uint32_t idx, bsx_locale_info_v1* out) -> bsx_result {
            if (idx != 0) return BSX_E_NOT_FOUND;
            std::this_thread::sleep_for(std::chrono::milliseconds(85));
            std::snprintf(out->code, sizeof(out->code), "ENG");
            std::snprintf(out->native_name, sizeof(out->native_name), "English");
            return BSX_OK;
        };

        bsx_overlay_state_service_v2 slow_overlay{};
        slow_overlay.struct_size = sizeof(slow_overlay);
        slow_overlay.api_version = BSX_OVERLAY_STATE_V2_VERSION;
        slow_overlay.is_open = [](void*) -> uint8_t {
            std::this_thread::sleep_for(std::chrono::milliseconds(85));
            return 1;
        };
        slow_overlay.is_ui_hovered = [](void*) -> uint8_t { return 1; };
        slow_overlay.mouse_state = [](void*, float* x, float* y, uint8_t* b) {
            *x = 120.0f; *y = 240.0f; *b = 0;
        };

        Fake hs_fake;
        hs_fake.settings["HotReload"] = 0;
        hs_fake.settings["TimeBudgetMs"] = 50;
        hs_fake.services[BSX_LOCALE_SERVICE_V1] = &slow_locale;
        hs_fake.services[BSX_OVERLAY_STATE_SERVICE_V2] = &slow_overlay;

        Requirements hs_req{};
        hs_req.require_ids = [](void*, const std::vector<std::string>&) { return std::string{}; };
        hs_req.address = [](void*, std::string_view) { return Address{0x1000u, "resolved"}; };
        hs_req.value = [](void*, std::string_view) { return Value{true, 0u, "resolved"}; };
        hs_req.exact_build = [](void*) -> uint32_t { return 3850u; };
        hs_req.get_camera_dof = [](void*, CameraDofConfig& cfg) -> bool {
            std::this_thread::sleep_for(std::chrono::milliseconds(85));
            cfg = CameraDofConfig{};
            return true;
        };
        hs_req.get_time_scale = [](void*) -> float {
            std::this_thread::sleep_for(std::chrono::milliseconds(85));
            return 1.0f;
        };
        hs_req.get_hud_letterbox = [](void*) -> bool {
            std::this_thread::sleep_for(std::chrono::milliseconds(85));
            return false;
        };
        hs_req.get_gamepad_camera = [](void*, GamepadCameraConfig& cfg) -> bool {
            std::this_thread::sleep_for(std::chrono::milliseconds(85));
            cfg = GamepadCameraConfig{};
            return true;
        };
        hs_req.get_resolution_scale = [](void*, float& out) -> bool {
            std::this_thread::sleep_for(std::chrono::milliseconds(85));
            out = 1.0f;
            return true;
        };

        Host hs_host(hs_fake.api, hp_sys_dir, hs_req, configured_limits(hs_fake.api));
        CHECK(hs_host.start());
        hs_fake.send(BSX_EVENT_PLUGINS_LOADED);
        hs_fake.frame(1);
        bsx_world_ready_event hs_wr{sizeof hs_wr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        hs_fake.send(BSX_EVENT_WORLD_READY, &hs_wr);
        hs_fake.frame(2);
        on(hs_host, 1);
        CHECK(hs_fake.logged("HOSTPAUSE_OS_SVC_OK"));
        if (hs_host.status()[0].error_count) std::cerr << "12C HostPause: " << hs_host.status()[0].last_error << '\n';
        CHECK(hs_host.status()[0].error_count == 0);
    }

    // 12C-photo. Native game.photo.* Lua API 9 surface, gating (ServerCommands=0 ok, changes=true, api>=9), and reset on pause/unload/world_leave.
    {
        struct PhotoMockState {
            const Runtime* runtime = nullptr;
            std::size_t scripts_at_reset = 0;
            PhotoAvailabilityConfig avail{true, true, true, true, true, true, true, true, true};
            PhotoStatusConfig status{};
            PhotoBonesConfig bones{};
            std::array<PhotoLightConfig, 3> lights{};
            int tick_calls = 0;
            int reset_calls = 0;
            int reset_live_true_calls = 0;
            int shutdown_calls = 0;
        } pm;
        pm.bones.valid = true;
        pm.bones.resolved_count = 19u;
        pm.bones.positions[4] = {1.0f, 2.0f, 3.0f};

        auto make_photo_req = [&]() -> Requirements {
            Requirements rq{};
            rq.user = &pm;
            rq.exact_build = [](void*) -> uint32_t { return 3850u; };
            rq.photo_availability = [](void* u) { return static_cast<PhotoMockState*>(u)->avail; };
            rq.photo_status = [](void* u) { return static_cast<PhotoMockState*>(u)->status; };
            rq.photo_bones = [](void* u) { return static_cast<PhotoMockState*>(u)->bones; };
            rq.photo_play_pose = [](void* u, std::string_view clip, bool hs, float s, bool hp, bool p, std::string& err) {
                if (clip.rfind("character/motion/", 0) != 0) { err = "invalid clip"; return false; }
                auto& st = static_cast<PhotoMockState*>(u)->status;
                st.pose_active = true; st.clip_path = std::string(clip); st.clip_status = "playing";
                if (hs) st.pose_speed = s;
                if (hp) st.pose_paused = p;
                return true;
            };
            rq.photo_stop_pose = [](void* u, std::string&) {
                auto& st = static_cast<PhotoMockState*>(u)->status;
                st.pose_active = false; st.clip_status = "stopped"; return true;
            };
            rq.photo_set_pose_control = [](void* u, bool hp, bool p, bool hs, float s, bool hc, float c, std::string&) {
                auto& st = static_cast<PhotoMockState*>(u)->status;
                if (hp) st.pose_paused = p;
                if (hs) st.pose_speed = s;
                if (hc) st.scrub_norm = c;
                return true;
            };
            rq.photo_set_expression = [](void* u, int32_t idx, std::string&) {
                static_cast<PhotoMockState*>(u)->status.expression_idx = idx; return true;
            };
            rq.photo_set_look_at = [](void* u, int32_t m, bool hs, float s, std::string&) {
                auto& st = static_cast<PhotoMockState*>(u)->status;
                st.look_at_mode = m; if (hs) st.look_at_strength = s; return true;
            };
            rq.photo_set_character_transform = [](void* u, bool hy, float y, bool hx, float ox, bool hz, float oz, bool rst, std::string&) {
                auto& st = static_cast<PhotoMockState*>(u)->status;
                if (rst) { st.yaw_deg = 0.0f; st.offset_x = 0.0f; st.offset_z = 0.0f; return true; }
                if (hy) st.yaw_deg = y;
                if (hx) st.offset_x = ox;
                if (hz) st.offset_z = oz;
                return true;
            };
            rq.photo_set_idle_props = [](void* u, bool hh, bool h, bool, std::string&) {
                if (hh) static_cast<PhotoMockState*>(u)->status.hide_idle_props = h; return true;
            };
            rq.photo_set_bone_gizmo = [](void* u, const PhotoBoneGizmoConfig& upd, std::string&) {
                auto& pm2 = *static_cast<PhotoMockState*>(u);
                if (upd.has_visible) pm2.status.gizmo_active = upd.visible;
                if (upd.has_selected_bone) { pm2.status.selected_bone = upd.selected_bone; pm2.bones.selected_slot = upd.selected_bone; }
                if (upd.has_anatomical_limits) pm2.status.anatomical_limits = upd.anatomical_limits;
                if (upd.has_bone_pyr || upd.bone_pyr_mask != 0 || upd.has_root_offset) ++pm2.bones.seq;
                return true;
            };
            rq.photo_clear_bones = [](void* u, std::string&) { ++static_cast<PhotoMockState*>(u)->bones.seq; return true; };
            rq.photo_set_ik_target = [](void* u, int32_t, float, float, float, std::string&) { ++static_cast<PhotoMockState*>(u)->bones.seq; return true; };
            rq.photo_clear_ik = [](void* u, int32_t, std::string&) { ++static_cast<PhotoMockState*>(u)->bones.seq; return true; };
            rq.photo_set_cloth = [](void* u, const PhotoClothConfig& upd, std::string&) {
                auto& st = static_cast<PhotoMockState*>(u)->status;
                if (upd.has_freeze) st.cloth_freeze = upd.freeze;
                if (upd.has_wind) { st.cloth_wind_override = upd.wind_override; st.cloth_wind_dir_deg = upd.wind_dir_deg; st.cloth_wind_speed = upd.wind_speed; st.cloth_wind_lift = upd.wind_lift; }
                if (upd.has_gravity) { st.cloth_gravity_override = upd.gravity_override; st.cloth_gravity_scale = upd.gravity_scale; }
                return true;
            };
            rq.photo_reset_cloth = [](void* u, std::string&) {
                auto& st = static_cast<PhotoMockState*>(u)->status;
                st.cloth_freeze = false; st.cloth_wind_override = false; st.cloth_gravity_override = false; return true;
            };
            rq.photo_set_world_speed = [](void* u, bool a, float s, bool f, std::string&) {
                auto& st = static_cast<PhotoMockState*>(u)->status;
                st.world_frozen = a && f; st.world_speed = a ? s : 1.0f; return true;
            };
            rq.photo_set_light = [](void* u, int32_t slot, const PhotoLightConfig& c, std::string&) {
                auto& pm2 = *static_cast<PhotoMockState*>(u);
                pm2.lights[slot] = c; pm2.status.light_enabled[slot] = c.enabled; return true;
            };
            rq.photo_set_lantern_suppressed = [](void* u, bool sup, std::string&) {
                static_cast<PhotoMockState*>(u)->status.lantern_suppressed = sup; return true;
            };
            rq.photo_tick = [](void* u) { ++static_cast<PhotoMockState*>(u)->tick_calls; };
            rq.photo_reset_overrides = [](void* u, bool live) {
                auto& pm2 = *static_cast<PhotoMockState*>(u);
                pm2.scripts_at_reset = pm2.runtime->scripts.size();
                ++pm2.reset_calls;
                if (live) ++pm2.reset_live_true_calls;
                pm2.status = PhotoStatusConfig{};
            };
            rq.photo_shutdown = [](void* u) { ++static_cast<PhotoMockState*>(u)->shutdown_calls; };
            return rq;
        };

        // API < 9 omits game.photo; changes: false omits mutators; ServerCommands=0 permits full photo API.
        {
            const auto dir = root / "v9_photo_surface";
            script(dir, "no_api9", R"(
                assert(game.photo == nil)
            )", R"({"name":"NoApi9","version":"1.0","lua_api":8,"uses":["photo"]})");
            script(dir, "safe_only", R"(
                local av = game.photo.availability()
                assert(av.poses and av.lights)
                assert(av.server_commands == false)
                assert(game.photo.play_pose == nil and game.photo.reset == nil)
            )", R"({"name":"SafeOnly","version":"1.0","lua_api":9,"uses":["photo"]})");
            script(dir, "photo_mod", R"(
                bsx.on("world_ready", function()
                    local av = assert(game.photo.availability())
                    assert(av.poses and av.bones and av.cloth and av.lights)
                    assert(game.photo.play_pose("character/motion/test.paa", { speed = 0.5, paused = true }))
                    assert(game.photo.set_pose_control({ paused = false, speed = 1.25, scrub = 0.4 }))
                    assert(game.photo.set_expression("embarrassed"))
                    assert(game.photo.set_look_at("eyes", 0.75))
                    assert(game.photo.set_character_transform({ yaw = 45.0, offset_x = 0.5, offset_z = -0.25 }))
                    assert(game.photo.set_idle_props({ hide = true, clear_now = true }))
                    assert(game.photo.set_bone_gizmo({
                        visible = true, selected_bone = 5, anatomical_limits = true,
                        bones = { [1] = {10, 0, 0}, [5] = {5, -10, 2} },
                        root_x = 0.1, root_y = 0.2, root_z = -0.1,
                    }))
                    assert(game.photo.set_ik_target(2, { x = 1.0, y = 2.0, z = 3.0 }))
                    assert(game.photo.clear_ik(2))
                    assert(game.photo.set_cloth({ freeze = true, wind_override = true, wind_dir_deg = 120, wind_speed = 15, gravity_override = true, gravity_scale = 0.2 }))
                    assert(game.photo.set_world_speed({ speed = 0.25, frozen = false }))
                    assert(game.photo.set_light(1, { enabled = true, kind = 1, pos = {1, 2, 3}, r = 255, g = 200, b = 180, intensity = 25, range = 12, softness = 0.5, width = 1.5, height = 1.0 }))
                    assert(game.photo.set_lantern_suppressed(true))

                    local st = assert(game.photo.status())
                    assert(st.pose_active and not st.pose_paused and math.abs(st.pose_speed - 1.25) < 0.01)
                    assert(st.expression_idx == 2 and st.look_at_mode == 1)
                    assert(st.selected_bone == 5 and st.gizmo_active and st.lantern_suppressed and st.light_enabled[1])
                    assert(st.hide_idle_props and st.cloth_freeze and math.abs(st.world_speed - 0.25) < 0.01)

                    local bs = assert(game.photo.bones())
                    assert(bs.valid and bs.resolved_count == 19 and bs.selected_slot == 5 and #bs.positions == 19)
                    assert(bs.positions[5].x == 1.0 and bs.positions[5].y == 2.0)

                    local bad, why = game.photo.set_expression("not_an_emotion")
                    assert(bad == nil and type(why) == "string")
                    local bad2, why2 = game.photo.set_look_at("bad_mode")
                    assert(bad2 == nil and type(why2) == "string")
                end)
            )", R"({"name":"PhotoMod","version":"1.0","lua_api":9,"changes":true,"uses":["photo"]})");

            Fake f;
            f.settings["HotReload"] = 0;
            f.settings["ServerCommands"] = 0;  // client-side photo API works without ServerCommands=1
            approve(f, dir, "photo_mod");
            {
                Host h(f.api, dir, make_photo_req(), configured_limits(f.api));
                pm.runtime = &HostTestAccess::runtime(h);
                CHECK(h.start());
                f.send(BSX_EVENT_PLUGINS_LOADED);
                f.frame(1);
                on(h, 3);
                CHECK(pm.tick_calls >= 1);
                bsx_world_ready_event wr{sizeof wr, 1, nullptr, 0, 0};
                f.send(BSX_EVENT_WORLD_READY, &wr);
                f.frame(2);
                for (const auto& st_row : h.status()) {
                    CHECK(st_row.error_count == 0);
                }
                CHECK(pm.status.pose_active && pm.status.expression_idx == 2 && pm.status.look_at_mode == 1);
                CHECK(pm.status.selected_bone == 4 && pm.bones.selected_slot == 4 && pm.bones.seq >= 2);
                CHECK(pm.lights[0].enabled && pm.lights[0].kind == 1 && pm.status.lantern_suppressed);

                // Pausing resets overrides while world is live.
                HostTestAccess::set_paused(h, "photo_mod", true);
                CHECK(pm.reset_live_true_calls >= 1);
                CHECK(pm.scripts_at_reset == 3);
                CHECK(!pm.status.pose_active && !pm.status.lantern_suppressed);
                // Reacquire ownership so shutdown still exercises a live owner.
                HostTestAccess::set_paused(h, "photo_mod", false);
                f.send(BSX_EVENT_WORLD_READY, &wr);
                f.frame(3);
                CHECK(pm.status.pose_active);
            }
            // Cleanup checks which other scripts still use photo overrides.
            // The retiring script must already be out of the list at shutdown.
            CHECK(pm.scripts_at_reset < 3);
            CHECK(pm.shutdown_calls == 1);
        }
        for (bool global_reset : {true, false}) {
            const auto dir = root / (global_reset ? "photo_reset" : "photo_leave");
            const auto mf = R"({"name":"Studio","version":"1","lua_api":9,"changes":true,"uses":["photo"]})";
            script(dir, "a", R"lua(
                local once = false
                bsx.on("world_ready", function()
                    if once then return end
                    once = true
                    assert(game.photo.set_lantern_suppressed(true))
                end)
            )lua", mf);
            script(dir, "b", global_reset ? R"lua(
                bsx.on("world_ready",function()
                    assert(game.photo.reset())
                    assert(game.photo.set_world_speed({frozen=true}))
                end)
            )lua" : R"lua(
                bsx.on("world_ready",function()
                    assert(game.photo.set_world_speed({frozen=true}))
                end)
            )lua", mf);
            Fake f; approve(f, dir, "a"); approve(f, dir, "b");
            auto rq = make_photo_req();
            rq.reset_world_observers = [](void* u) { static_cast<PhotoMockState*>(u)->status = {}; };
            Host h(f.api, dir, rq); pm.runtime = &HostTestAccess::runtime(h);
            CHECK(h.start()); f.frame(1);
            bsx_world_ready_event wr{sizeof wr, 1, nullptr, 0, 0};
            f.send(BSX_EVENT_WORLD_READY, &wr); f.frame(2);
            if (!global_reset) {
                f.send(BSX_EVENT_SAVE_LOAD); f.frame(3);
                f.send(BSX_EVENT_WORLD_READY, &wr); f.frame(4);
            }
            on(h, 2);
            CHECK(pm.status.world_frozen && !pm.status.lantern_suppressed);
            if (global_reset) CHECK(HostTestAccess::set_paused(h, "b", true));
            else {
                fs::remove_all(dir / "b"); HostTestAccess::settle(h, "b"); f.frame(5);
            }
            CHECK(!pm.status.world_frozen);
        }
    }

    // 12D. crimson_frame must gate heavy frame work on world_ready and survive slow host calls under TimeBudgetMs=100.
    {
        const auto psp_wd_dir = root / "v9_psp_watchdog";
        fs::create_directories(psp_wd_dir);
        fs::copy(fs::u8path(BSX_LUA_EXAMPLES_DIR).parent_path() / "cookbook" / "crimson_frame",
                 psp_wd_dir / "crimson_frame", fs::copy_options::recursive);

        struct PspCounters {
            int state_reads = 0;
            int cam_pose_reads = 0;
            std::uintptr_t zero_world = 0;
        } psp_cnt;

        Fake psp_fake;
        psp_fake.settings["HotReload"] = 0;
        psp_fake.settings["TimeBudgetMs"] = 100;
        psp_fake.settings["SnapshotProvider"] = 1;
        psp_fake.settings["ServerCommands"] = 1;
        approve(psp_fake, psp_wd_dir, "crimson_frame");

        Requirements psp_req{};
        psp_req.user = &psp_cnt;
        psp_req.require_ids = [](void*, const std::vector<std::string>&) { return std::string{}; };
        psp_req.address = [](void* u, std::string_view name) -> Address {
            auto& c = *static_cast<PspCounters*>(u);
            if (name == "WorldSystem::sInstance") {
                return {reinterpret_cast<std::uintptr_t>(&c.zero_world), "resolved"};
            }
            return {0x1000u, "resolved"};
        };
        psp_req.value = [](void*, std::string_view name) -> Value {
            if (name == "TransformSnapshot::RelativeFrame") return {true, 0x38u, "resolved"};
            return {true, 0u, "resolved"};
        };
        psp_req.exact_build = [](void*) -> uint32_t { return 3850u; };
        psp_req.photo_availability = [](void*) {
            return PhotoAvailabilityConfig{true, true, true, true, true, true, true, true, true};
        };
        psp_req.install_snapshot = [](void*, std::string&) -> bool { return true; };
        psp_req.snapshot_world = [](void*, uint32_t, WorldSnapshot& out, std::string&) -> bool {
            out.sequence = 1;
            return true;
        };
        psp_req.read_player_state = [](void* u, PlayerStateSnapshot& out, std::string&) -> bool {
            ++static_cast<PspCounters*>(u)->state_reads;
            std::this_thread::sleep_for(std::chrono::milliseconds(120));
            out = PlayerStateSnapshot{};
            return true;
        };
        psp_req.get_camera_pose = [](void* u, CameraPoseSnapshot& out, std::string&) -> bool {
            ++static_cast<PspCounters*>(u)->cam_pose_reads;
            std::this_thread::sleep_for(std::chrono::milliseconds(120));
            out = CameraPoseSnapshot{};
            out.valid = true;
            out.fov = 65.0f;
            return true;
        };

        Host psp_host(psp_fake.api, psp_wd_dir, psp_req, configured_limits(psp_fake.api));
        CHECK(psp_host.start());
        psp_fake.send(BSX_EVENT_PLUGINS_LOADED);
        uint64_t psp_frame = 0;
        for (int i = 0; i < 65; ++i) {
            psp_fake.frame(++psp_frame);
        }
        CHECK(psp_cnt.state_reads <= 6);
        CHECK(psp_cnt.cam_pose_reads == 0);
        {
            const auto st_rows = psp_host.status();
            CHECK(st_rows.size() == 1);
            if (st_rows[0].error_count) std::cerr << "Crimson Frame watchdog pre-world: " << st_rows[0].last_error << '\n';
            CHECK(st_rows[0].error_count == 0);
        }

        bsx_world_ready_event psp_wr{sizeof psp_wr, 1, reinterpret_cast<void*>(0x100000ULL), 1, 0};
        psp_fake.send(BSX_EVENT_WORLD_READY, &psp_wr);
        for (int i = 0; i < 20; ++i) {
            psp_fake.frame(++psp_frame);
        }
        CHECK(psp_fake.logged("PHOTO_STUDIO_POSE_READY"));
        {
            const auto st_rows = psp_host.status();
            CHECK(st_rows.size() == 1);
            if (st_rows[0].error_count) std::cerr << "Crimson Frame watchdog post-world: " << st_rows[0].last_error << '\n';
            CHECK(st_rows[0].error_count == 0);
            CHECK(st_rows[0].state == "on");
        }
    }
}
