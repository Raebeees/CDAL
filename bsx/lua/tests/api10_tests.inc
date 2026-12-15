// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
void action_reader_tests() {
    using namespace action_reader;
    // Synthetic memory with a nonzero span offset and distinct second layer.
    Bytes memory(2048);
    auto put = [&](size_t at, auto value) {
        CHECK(at + sizeof value <= memory.size());
        std::memcpy(&memory[at], &value, sizeof value);
    };
    auto read = [&](std::uintptr_t at, auto& value) {
        if (at >= memory.size() || memory.size() - at < sizeof value) return false;
        std::memcpy(&value, &memory[at], sizeof value);
        return true;
    };
    put(64+0x90, uintptr_t{320});
    put(320+0x18, uintptr_t{448});
    put(320+0x24, 0.6f);
    put(448+0x28, uintptr_t{640});
    put(448+0x38, uintptr_t{960});
    put(640+4, 1.0f);
    put(640+0x70, uint16_t{40});
    put(640+0x72, uint8_t{2});
    put(1000, Span{0.1f, 0.3f, 0x13, {}});
    put(1012, Span{0.5f, 0.7f, 0x0a, {}});
    ActionSample out{};
    CHECK(!sample(64, 0, out, read) && !sample(64, 2, out, read));
    CHECK(sample(64, 1, out, read) && out.attack && out.recovery && out.elapsed == 0.6f);
    CHECK(out.count == 2 && out.windows[0].tag == 0x13 && out.windows[1].start == 0.5f);
    int time_reads = 0;
    CHECK(!sample(64, 1, out, [&](uintptr_t at, auto& value) {
        if (at == 320+0x24 && ++time_reads == 2) put(at, 0.8f);
        return read(at, value);
    }));
    put(320+0x24, 0.4f);
    CHECK(sample(64, 1, out, read) && out.attack && !out.recovery);
    put(640+0x72, uint8_t{65});
    CHECK(!sample(64, 1, out, read));
    put(640+0x72, uint8_t{2});
    put(1012, Span{0.7f, 0.5f, 0x0a, {}});
    CHECK(!sample(64, 1, out, read));
    put(640+0x72, uint8_t{0});
    CHECK(sample(64, 1, out, read) && !out.attack && !out.recovery);
    put(320+0x24, std::numeric_limits<float>::quiet_NaN());
    CHECK(!sample(64, 1, out, read));
    CHECK(!verify(64, 32, 24, [](uintptr_t, size_t) { return Bytes{}; }));
    CHECK(direct_call(64, Bytes{0xe8, 0xfb, 0xff, 0xff, 0xff}, 0) == 64);
    CHECK(!direct_call(64, Bytes{0xe8, 0xfb}, 0));
}

void api10_tests(const fs::path& root) {
    action_reader_tests();
    {
        using namespace audio_banks;
        using Request = BankCache::Request;
        CHECK(sfx_name("sfx_test_2") && !sfx_name("sfx_") && !sfx_name("sfx_../foo"));
        CHECK(!sfx_name("sfx_Foo") && !sfx_name(std::string_view("sfx_a\0b", 7)));
        CHECK(!sfx_name("sfx_" + std::string(124, 'a')));
        CHECK(permitted("env_oneshot_thunder_2d_common", "env_oneshot_thunder_2d"));
        CHECK(!permitted("env_lightning_rate", "env_oneshot_thunder_2d"));
        CHECK(!permitted("env_oneshot_thunder_2d_common", "sfx_other"));
        CHECK(!permitted("sfx_other", "env_oneshot_thunder_2d"));
        BankCache cache;
        uint64_t epoch = 0;
        CHECK(cache.begin(1, 0, epoch) == Request::Load);
        CHECK(cache.begin(1, 100, epoch) == Request::Pending);
        CHECK(cache.complete(1, epoch, false));
        CHECK(cache.begin(1, 14999, epoch) == Request::Cooling);
        CHECK(cache.begin(1, 15000, epoch) == Request::Load);
        CHECK(cache.complete(1, epoch, true) && !cache.complete(1, epoch, false));
        CHECK(cache.begin(1, 32000, epoch) == Request::Owned);
        for (uint32_t i = 2; i <= 8; ++i) CHECK(cache.begin(i, 32000, epoch) == Request::Load);
        CHECK(cache.begin(9, 32000, epoch) == Request::Full);
        const auto old = cache.reset();
        CHECK(old[0].owned && !old[1].owned && old[1].pending);
        const auto prior = epoch;
        CHECK(cache.begin(2, 32001, epoch) == Request::Load);
        CHECK(!cache.complete(2, prior, true) && cache.complete(2, epoch, false));
        CHECK(!cache.reset()[0].owned);
    }
    {
        using namespace server_commands;
        // A genuine server pass owns its record. Reject nested, reused,
        // unrelated and incomplete frames without touching HP.
        DamagePass pass{800, 900, 1000};
        std::array<uint8_t, 2048> bytes{};
        auto put = [&](size_t at, auto v) { std::memcpy(bytes.data()+at, &v, sizeof v); };
        auto read = [&](std::uintptr_t at, auto& v) {
            if (at > bytes.size() - sizeof v) return false;
            std::memcpy(&v, bytes.data()+at, sizeof v);
            return true;
        };
        constexpr uintptr_t sp=64, bp=sp+0x108, status=1200, record=bp-0x60;
        uintptr_t actor = 0;
        put(sp,pass.lookup_return); put(bp+0x68,pass.worker_return);
        put(status,pass.status_vt); put(record,uintptr_t{1350}); put(record+0x10,status);
        CHECK(!pass.match(sp,bp,status,actor,read));
        put(record+0x4c,uint8_t{1});
        CHECK(pass.match(sp,bp,status,actor,read) && actor==1350);
        CHECK(!pass.match(sp+8,bp,status,actor,read) && !pass.match(sp,bp,status+8,actor,read));
        put(record+0x18,uint64_t{1}); CHECK(!pass.match(sp,bp,status,actor,read));
        put(record+0x18,uint64_t{0}); put(bp+0x68,uintptr_t{901});
        CHECK(!pass.match(sp,bp,status,actor,read));
        RequestedPass request{1350, status, 123456};
        const auto probe = +[](uintptr_t who, uint32_t* out, uint64_t now, uint64_t elapsed) {
            *out = (who == 1200 && now == 123456 && elapsed == 0) ? 0u : 1u;
            return out;
        };
        CHECK(bsx_lua_damage_pass(status, &request.out, request.now, reinterpret_cast<uintptr_t>(probe)) ==
              &request.out && request.out == 0);
        put(bp+0x78,reinterpret_cast<uintptr_t>(&request.out));
        put(bp+0x80,request.now);
        CHECK(!pass.match(sp,bp,status,actor,read,&request));
        put(bp+0x68,reinterpret_cast<uintptr_t>(&bsx_lua_damage_resume));
        CHECK(!pass.match(sp,bp,status,actor,read));
        CHECK(pass.match(sp,bp,status,actor,read,&request));
        auto other = request;
        CHECK(!pass.match(sp,bp,status,actor,read,&other)); // different out slot
        put(bp+0x88,uint64_t{1}); CHECK(!pass.match(sp,bp,status,actor,read,&request));
        put(bp+0x88,uint64_t{0}); ++request.now;
        CHECK(!pass.match(sp,bp,status,actor,read,&request));
        --request.now; ++request.actor;
        CHECK(!pass.match(sp,bp,status,actor,read,&request));
        --request.actor; put(record+0x4c,uint8_t{0});
        CHECK(!pass.match(sp,bp,status,actor,read,&request));
        put(record+0x4c,uint8_t{1});
        put(bp+0x68,pass.worker_return); put(sp,uintptr_t{802});
        CHECK(!pass.match(sp,bp,status,actor,read));
        CHECK(damage_delta(-25000, 30000) == -25000);
        CHECK(damage_delta(-25000, 5000) == -5000);
        CHECK(damage_delta(-25000, 25000) == -25000);
        CHECK(damage_delta(-25000, 0) == 0 && damage_delta(25, 1000) == 0);
        DamageHistory history;
        Command cmd{};
        cmd.source_key = 77; cmd.target_key = 88; cmd.delta = -25000; cmd.queued_ms = 25;
        cmd.damage_ticket = history.next(); cmd.damage_owner = 2;
        CHECK(timely_damage(cmd, 1525) && !timely_damage(cmd, 1526));
        history.start(cmd);
        CHECK(history.pending(cmd));
        DamageResult receipt{};
        CHECK(history.read(2, 1, receipt) && receipt.target == 88 && receipt.state == DamageResult::State::Pending);
        CHECK(!history.read(1, 1, receipt));
        Command claimed{};
        CHECK(!history.take(88, 30, claimed));
        history.arm(cmd, 35);
        CHECK(!history.pending(cmd));
        CHECK(history.has_waiters() && !history.take(77, 50, claimed));
        CHECK(history.take(88, 100, claimed) && !history.has_waiters());
        CHECK(claimed.target_key == 88 && claimed.source_key == 77 && claimed.delta == -25000);
        CHECK(!history.take(88, 100, claimed));
        receipt.state = DamageResult::State::Applied;
        receipt.before = 5000; receipt.after = 0;
        CHECK(history.finish(cmd, receipt));
        CHECK(!history.finish(cmd, receipt));
        CHECK(history.read(2, 1, receipt) && receipt.state == DamageResult::State::Applied);
        history.reset();
        CHECK(!history.finish(cmd, receipt));
        CHECK(!history.read(2, 1, receipt) && history.next() == 2);
        history.arm(cmd, 50);
        CHECK(!history.has_waiters());
        cmd.damage_ticket = history.next();
        history.start(cmd); history.arm(cmd, 50); history.expire(1526);
        CHECK(!history.has_waiters() && !history.take(88, 1527, claimed));
        CHECK(history.read(2, cmd.damage_ticket, receipt) && receipt.state == DamageResult::State::NoScope);
        CHECK(receipt.before == -1 && receipt.after == -1);
        // A requested pass finishes at admission. A later timer or duplicate
        // completion cannot deliver a second event, even with a valid ticket.
        cmd.damage_ticket = history.next();
        history.start(cmd);
        receipt = {DamageResult::State::Applied, 88, 5000, 0, false};
        auto wrong = cmd; ++wrong.source_key;
        CHECK(!history.finish(wrong, receipt));
        CHECK(history.finish(cmd, receipt) && !history.finish(cmd, receipt));
        history.arm(cmd, 35);
        CHECK(!history.has_waiters() && !history.take(88, 500, claimed));
        Wave21EventRecord event{};
        CHECK(ability_damage_event(cmd, receipt, event));
        CHECK(event.kind == Wave21EventKind::CombatDamage && event.u32_a == 88 && event.u32_b == 77);
        CHECK(event.u32_c == (2u|8u|ability_damage_flag) && event.i32_a == 5 &&
              static_cast<int64_t>(event.u64_a) == -5000 && event.b1 == 0x13);
        receipt.before = 499; CHECK(!ability_damage_event(cmd, receipt, event));
        receipt.before = 500; CHECK(ability_damage_event(cmd, receipt, event) && event.i32_a == 1);
        receipt.after = 1000; CHECK(!ability_damage_event(cmd, receipt, event));
        receipt.after = -1; CHECK(!ability_damage_event(cmd, receipt, event));
        receipt = {DamageResult::State::Fault, 88, 8000, 0, false};
        CHECK(!ability_damage_event(cmd, receipt, event));
        receipt.state = DamageResult::State::Rejected; CHECK(!ability_damage_event(cmd, receipt, event));
        receipt.state = DamageResult::State::Applied; ++receipt.target;
        CHECK(!ability_damage_event(cmd, receipt, event));
    }
    script(root, "legacy", R"lua(
        assert(not game.audio["post_banked"])
        assert(not game.combat.action and not game.combat.watch_actions and not game.equipment.has_item)
        assert(not game.combat["damage_actor"] and not game.combat["damage_result"])
        assert(not game.abilities and not game.targeting and not game.projectiles)
        bsx.log("legacy unchanged")
    )lua", R"({"name":"Legacy","version":"1","lua_api":9})");
    script(root, "reader", R"lua(
        assert(not game.audio["post_banked"])
        assert(game.projectiles == nil and not game.vfx.spawn)
        assert(not game.combat["damage_actor"] and not game.combat["damage_result"])
        assert(game.combat.action(2) == nil and game.equipment.has_item(0) == nil)
        local cast = assert(game.abilities.new{})
        assert(not cast:begin())
        local checks = 0
        bsx.on("frame", function()
            local sample = game.combat.action()
            if not sample then return end
            assert(sample.actor_key == 77 and sample.layer == 0 and sample.progress == 0.5)
            assert(sample.attack and not sample.recovery and not sample.actor and not sample.windows)
            assert(game.combat.action(0, 1) == nil)
            local spans = assert(game.combat.action(0, true)).windows
            assert(#spans == 2 and spans[1].tag == 0x13 and spans[1].active and not spans[2].active)
            spans[1].tag = 0
            assert(game.combat.action(0, true).windows[1].tag == 0x13)
            local bad, why = game.combat.action(1)
            assert(not bad and why == "layer unavailable")
            assert(game.actors().age_ms == 25)
            local target = assert(game.targeting.acquire{max_distance=15})
            assert(target.key == 88 and target.source_key == 77 and target.distance == 12)
            assert(game.targeting.acquire{actor_key=88, max_distance=10} == nil)
            assert(game.equipment.has_item(90001, 3))
            assert(game.equipment.has_item(42, 3) == false)
            assert(game.equipment.has_item(90001, 5) == false)
            assert(game.equipment.has_item(90001, 4) == nil)
            checks = checks+1
            if checks == 1 then
                assert(cast:begin())
            else
                assert(not cast:release(function() error("stale cast") end))
                assert(cast:begin())
            end
            bsx.log("action checks "..checks)
        end)
    )lua", R"({"name":"Reader","version":"1","lua_api":10,"uses":["snapshots","inventory","definitions"]})");
    script(root, "visual", R"lua(
        assert(type(game.projectiles.launch_vfx) == "function")
        assert(type(game.vfx.spawn) == "function" and type(game.equipment.has_item) == "function")
        assert(game.projectiles.launch_vfx{} == nil)
        bsx.log("visual available")
    )lua", R"({"name":"Visual","version":"1","lua_api":10,"changes":true})");
    script(root, "damage", R"lua(
        local damage, result = game.combat.damage_actor, game.combat.damage_result
        local sound = game.audio.post_banked
        assert(not sound("sfx_test", "sfx_bank"))
        assert(damage(88, 25, 77) == nil)
        bsx.on("frame", function()
            if not game.combat.action() then return end
            assert(not sound("sfx_test", "../sfx_bank") and not sound(1, "sfx_bank"))
            assert(not sound("sfx_test", "sfx_bank", 5))
            local pid, detail = sound("sfx_test", "sfx_bank")
            assert(pid == 42 and detail == "resident")
            local missing, why = sound("sfx_missing", "sfx_bank")
            assert(not missing and why == "load failed")
            local fault = assert(result(103))
            assert(fault.state == "fault" and fault.fault_stage == "apply" and not fault.after_hp)
            assert(not damage(88, 1, 88) and not damage(88, 0, 77) and not damage(88, 1.5, 77))
            assert(not damage(88, 100001, 77) and not damage(-1, 1, 77) and not damage(88, 1))
            local ticket = assert(damage(88, 25, 77))
            assert(ticket == 101 and not result(102) and not result(0))
            local row = assert(result(ticket))
            assert(row.actor_key == 88 and row.state == "applied" and row.before_hp == 5 and row.after_hp == 0 and row.dead_flag)
            assert(row.pass == "requested" and row.wait_ms == 16 and not fault.pass and not fault.wait_ms)
            bsx.log("damage receipt ok")
        end)
    )lua", R"({"name":"Damage","version":"1","lua_api":10,"uses":["snapshots","server_commands"],"changes":true})");
    SnapshotFixture data;
    ReadFixture definitions;
    data.addresses.insert(definitions.addresses.begin(), definitions.addresses.end());
    data.values.insert(definitions.values.begin(), definitions.values.end());
    definitions.item_rows[42] = definitions.item_rows[1980];
    Fake fake;
    fake.settings["HotReload"] = 0;
    fake.settings["SnapshotProvider"] = 1;
    fake.settings["ServerCommands"] = 1;
    fake.settings["Changes/visual"] = 1;
    fake.settings["Changes/damage"] = 1;
    fake.strings["Changes.SHA256/damage"] = changes_fingerprint(Directory(root / "damage").changes_snapshot());
    fake.strings["Changes.SHA256/visual"] = changes_fingerprint(Directory(root / "visual").changes_snapshot());
    auto req = data.requirements();
    req.exact_build = [](void*) -> uint32_t { return 4014; };
    req.install_server_queue = [](void*, std::string&) { return true; };
    req.audio_post_banked = [](void*, std::string_view event, std::string_view bank,
                               uint32_t& pid, std::string& detail) {
        CHECK(bank == "sfx_bank");
        if (event == "sfx_missing") { detail = "load failed"; return false; }
        CHECK(event == "sfx_test");
        pid = 42; detail = "resident"; return true;
    };
    req.queue_damage = [](void*, uint64_t owner, uint32_t source, uint32_t target, uint32_t hp,
                          uint32_t& ticket, std::string&) {
        CHECK(owner && source == 77 && target == 88 && hp == 25);
        ticket = 101;
        return true;
    };
    req.damage_result = [](void*, uint64_t owner, uint32_t ticket, DamageResult& out) {
        if (owner && ticket == 103) {
            out = {DamageResult::State::Fault, 88, 5000, -1, false, "apply"};
            return true;
        }
        if (!owner || ticket != 101) return false;
        out = {DamageResult::State::Applied, 88, 5000, 0, true, nullptr, 16, true};
        return true;
    };
    req.require_ids = [](void*, const std::vector<std::string>&) { return std::string{}; };
    req.install_snapshot = [](void*, std::string&) { return true; };
    req.snapshot_world = [](void*, uint32_t, WorldSnapshot& out, std::string&) {
        out.age_ms = 25;
        SnapshotActor actor{};
        actor.key = 77;
        actor.address = 0x1000;
        actor.controlled = actor.has_position = actor.has_dead = actor.has_faction = true;
        actor.kind = 1;
        actor.faction = 7;
        out.actors.push_back(actor);
        actor.key = 88;
        actor.address = 0x2000;
        actor.controlled = false;
        actor.position[0] = 12;
        actor.faction = 8;
        out.actors.push_back(actor);
        return true;
    };
    req.read_faction_agreement = [](void*, uint16_t, uint16_t, uint8_t& agreement, std::string&) {
        agreement = 1;
        return true;
    };
    req.query_raycast_segment = [](void*, float, float, float, float, float, float,
                                   uint32_t, RaycastSegmentResult& ray, std::string&) {
        ray = {};
        return true;
    };
    req.read_action = [](void*, uint8_t layer, ActionSample& out, std::string& reason) {
        if (layer) { reason = "layer unavailable"; return false; }
        out = {77, 0.5f, 1.0f, true, false};
        out.count = 2;
        out.windows[0] = {0.25f, 0.6f, 0x13, {}};
        out.windows[1] = {0.75f, 1.0f, 0x0a, {}};
        return true;
    };
    Host host(fake.api, root, req, configured_limits(fake.api));
    CHECK(host.start());
    fake.send(BSX_EVENT_PLUGINS_LOADED);
    fake.frame(1);
    on(host, 4);
    CHECK(fake.logged("legacy unchanged") && fake.logged("visual available"));
    bsx_world_ready_event wr{sizeof wr, 1, data.actor, 1, 0};
    fake.send(BSX_EVENT_WORLD_READY, &wr);
    fake.frame(2);
    on(host, 4);
    CHECK(fake.logged("action checks 1"));
    if (!fake.logged("damage receipt ok")) for (const auto& msg : fake.logs) std::cerr << msg << '\n';
    CHECK(fake.logged("damage receipt ok"));
    fake.send(BSX_EVENT_TITLE_SCREEN);
    fake.send(BSX_EVENT_WORLD_READY, &wr);
    fake.frame(3);
    CHECK(fake.logged("action checks 2"));
    auto& runtime = HostTestAccess::runtime(host);
    for (auto& s : runtime.scripts) {
        CHECK(((s->required_caps_mask & BSX_LUA_CAP_SERVER_COMMANDS) != 0) == (s->manifest.name == "Damage"));
        runtime.set_script_paused(*s, true);
        runtime.set_script_paused(*s, false);
    }
    fake.frame(4);
    on(host, 4);
    CHECK(fake.logged("action checks 3"));
}
