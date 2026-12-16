// Synthetic readiness witnesses and real Loader dispatch; never attaches to the game.
// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "../src/completion_state.hpp"
#include "../src/focus_ready.hpp"
#include "../src/completion.hpp"
#include "../src/loader.hpp"
#include <cstdio>
#include <filesystem>
#include <vector>

static int failures;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #c); ++failures; } } while (0)
constexpr bsx::CompletionPlayer player{100, 200, 300}, other{101, 201, 301};
static_assert(BSX_EVENT_WORLD_READY == 9 && BSX_API_VERSION == 3);
static_assert(offsetof(bsx_world_ready_event, generation) == 8 && offsetof(bsx_world_ready_event, actor) == 16);
static_assert(offsetof(bsx_world_ready_event, requested_stage) == 24 && sizeof(bsx_world_ready_event) == 32);

struct Run {
    bsx::CompletionState state;
    bsx::Loader loader;
    bsx_plugin plugin;
    std::vector<std::uint32_t> events;
    std::vector<std::uint64_t> frames;
    bsx_world_ready_event world{};
    bsx_save_loaded_event save{};
    std::uint64_t frame{};
    bool replace_on_save{}, replace_on_world{};
    explicit Run(const std::filesystem::path& scratch) : loader([&] {
        bsx::Config c; c.plugin_dir = scratch / "none"; c.log_path = scratch / "world.log";
        c.enable_event = [](std::uint32_t) { return std::string(); }; return c;
    }()) {
        loader.run(); plugin.name = "World test"; plugin.api_version = 3;
        plugin.state = BSX_PLUGIN_LOADED; plugin.ready = true;
        for (auto event : std::array<std::uint32_t, 3>{BSX_EVENT_SAVE_LOADED, BSX_EVENT_WORLD_READY, BSX_EVENT_FRAME})
            CHECK(loader.subscribe(&plugin, event, receive, this) == BSX_OK);
    }
    ~Run() {
        for (auto event : std::array<std::uint32_t, 3>{BSX_EVENT_SAVE_LOADED, BSX_EVENT_WORLD_READY, BSX_EVENT_FRAME})
            loader.unsubscribe(&plugin, event, receive);
    }
    static void receive(std::uint32_t event, const void* data, void* user) {
        auto& r = *static_cast<Run*>(user);
        if (event == BSX_EVENT_FRAME) return;
        r.events.push_back(event); r.frames.push_back(r.frame);
        if (event == BSX_EVENT_SAVE_LOADED) {
            r.save = *static_cast<const bsx_save_loaded_event*>(data);
            if (r.replace_on_save) r.state.begin(400, 900, 7);
        } else {
            r.world = *static_cast<const bsx_world_ready_event*>(data);
            if (r.replace_on_world) r.state.begin(400, 901, 4);
        }
    }
    void request(std::uint8_t stage, bool save_request = false) {
        state.begin(400, 500, stage);
        if (save_request) state.save_queued(400, 500, 77, 9);
    }
    void terminal(std::uint64_t n, bool property = true) {
        state.tick(400, true); state.world_tick(property, n);
    }
    void witness(std::uint64_t n, bsx::CompletionPlayer p = player) {
        state.witness(false, p.actor, n); state.witness(true, p.actor, n);
    }
    void step(std::uint64_t n, bool native_terminal = true, bool clear = true,
              bool property = true, bsx::CompletionPlayer p = player,
              std::uintptr_t local_actor = 0, bool verified_split = false) {
        frame = n;
        const auto local = local_actor ? local_actor : p.actor;
        const auto b = state.frame(p, local, native_terminal, clear, n);
        const auto w = state.world_frame(p, local, native_terminal && property, clear, n, verified_split);
        if (b.saved && state.current(b.save.generation, p)) {
            loader.send(BSX_EVENT_SAVE_LOADED, &b.save);
            state.save_dispatched(b.save.generation, p, n);
        }
        if (w.struct_size && state.current(w.generation, p)) loader.send(BSX_EVENT_WORLD_READY, &w);
        const bsx_frame_event f{sizeof f, n}; loader.send(BSX_EVENT_FRAME, &f);
    }
};

void save_loads(const std::filesystem::path& scratch) {
    Run r(scratch);
    r.request(2); r.terminal(1); r.state.field_success(player.actor); r.witness(1); r.step(2);
    CHECK(r.events.empty()); // title, even with otherwise plausible readiness
    r.request(6, true); r.state.ui_open(700); r.terminal(3); r.witness(3); r.step(4);
    CHECK(r.events.empty()); // first request is not the playable save
    r.request(3); // existing save carryover, unchanged by event 9
    r.terminal(5); r.state.field_success(player.actor); r.state.ui_closed(700);
    r.witness(5); r.step(6);
    CHECK(r.events == std::vector<std::uint32_t>{BSX_EVENT_SAVE_LOADED});
    r.step(6); CHECK(r.events.size() == 1); // not the same boundary
    r.step(7); // saved readiness is sufficient; no new input is needed after SAVE_LOADED
    CHECK(r.events == (std::vector<std::uint32_t>{BSX_EVENT_SAVE_LOADED, BSX_EVENT_WORLD_READY}));
    CHECK(r.frames == (std::vector<std::uint64_t>{6, 7}));
    CHECK(r.world.generation == r.save.generation && r.world.requested_stage == 3 && r.world.follows_save == 1);
    CHECK(r.world.actor == reinterpret_cast<void*>(player.actor));
    r.terminal(7); r.witness(7); r.step(8); CHECK(r.events.size() == 2);
    r.request(6, true); r.terminal(8); r.state.field_success(player.actor); r.witness(8); r.step(9); r.step(10);
    CHECK(r.events.size() == 4);
    CHECK(r.world.generation == r.save.generation && r.world.requested_stage == 6);
}

void non_save_loads(const std::filesystem::path& scratch) {
    Run r(scratch);
    r.request(4); r.terminal(10); r.witness(10); r.step(11); CHECK(r.events.empty()); // no field entry
    r.state.field_success(other.actor); r.witness(11); r.step(12); CHECK(r.events.empty());
    r.state.field_success(player.actor); r.step(14); CHECK(r.events.empty()); // stale witnesses
    r.witness(14); r.step(15, true, false); CHECK(r.events.empty()); // native control reason
    r.witness(15); r.step(16, false); CHECK(r.events.empty()); // native loading resumed
    r.witness(16); r.step(17, true, true, false); CHECK(r.events.empty()); // property false/unreadable
    r.state.ui_open(700); r.witness(17); r.step(18); CHECK(r.events.empty());
    r.state.ui_closed(700); r.step(19); CHECK(r.events.empty()); // witnesses while UI open discarded
    r.witness(19); r.step(20);
    CHECK(r.events == std::vector<std::uint32_t>{BSX_EVENT_WORLD_READY});
    CHECK(r.world.requested_stage == 4 && r.world.follows_save == 0);
    auto generation = r.world.generation;
    r.state.world_tick(false, 20); r.terminal(21); r.witness(21); r.step(22);
    CHECK(r.events.size() == 1); // another edge in one request is not another event
    r.request(7); r.terminal(23); r.state.field_success(player.actor); r.witness(23); r.step(23);
    CHECK(r.events.size() == 1); // only a subsequent FRAME may dispatch
    r.step(24); CHECK(r.events.size() == 2 && r.world.generation > generation);
    r.request(4); r.terminal(25, false); r.state.field_success(player.actor); r.witness(25); r.step(26);
    CHECK(r.events.size() == 2); // no post-Update edge with a true property
    r.terminal(26); r.witness(26); r.step(27); CHECK(r.events.size() == 3);
    r.request(3); r.terminal(28); r.state.field_success(player.actor); r.witness(28);
    r.step(29, true, true, true, other); CHECK(r.events.size() == 3); // actor switch
    r.state.fault(); r.witness(29); r.step(30); CHECK(r.events.size() == 3);
}

void invalidation(const std::filesystem::path& scratch) {
    Run r(scratch);
    r.terminal(1); r.state.field_success(player.actor); r.witness(1); r.step(2);
    CHECK(r.events.empty()); // attachment in an existing world is not a request
    r.request(6, true); r.terminal(3); r.state.field_success(player.actor); r.witness(3);
    r.replace_on_save = true; r.step(4); r.terminal(4); r.witness(4); r.step(5);
    CHECK(r.events.size() == 1); // callback replaced request; old save can't arm event 9
    r.replace_on_save = false; r.request(6, true); r.terminal(6); r.state.field_success(player.actor);
    r.witness(6); r.step(7);
    r.request(2); r.terminal(7); r.state.field_success(player.actor); r.witness(7); r.step(8);
    CHECK(r.events.size() == 2); // title return cancels pending saved event
    r.request(4); r.terminal(9); r.state.field_success(player.actor); r.witness(9);
    r.replace_on_world = true; r.step(10); r.terminal(10); r.witness(10); r.step(11);
    CHECK(r.events.size() == 3); // new request needs its own field witness
    // A SAVE_LOADED candidate is insufficient until the adapter has dispatched it.
    bsx::CompletionState s;
    s.begin(400, 500, 6); s.save_queued(400, 500, 77, 0); s.tick(400, true); s.world_tick(true, 1);
    s.field_success(player.actor); s.witness(false, player.actor, 1); s.witness(true, player.actor, 1);
    CHECK(s.frame(player, player.actor, true, true, 2).saved);
    CHECK(!s.world_frame(player, player.actor, true, true, 3).struct_size);
    s.save_dispatched(s.snapshot().generation, player, 2);
    CHECK(!s.world_frame(player, player.actor, false, true, 3).struct_size);
    CHECK(s.world_frame(player, player.actor, true, true, 4).struct_size); // retry after the missed first frame
}

void save_retries(const std::filesystem::path& scratch) {
    // A transient property/control/UI failure must not lose the saved generation.
    for (int failure = 0; failure < 3; ++failure) {
        Run r(scratch);
        r.request(6, true); r.terminal(1); r.state.field_success(player.actor); r.witness(1); r.step(2);
        if (failure == 2) r.state.ui_open(700);
        r.step(3, true, failure != 1, failure != 0);
        CHECK(r.events.size() == 1 && !r.state.report_world_save_timeout());
        if (failure == 2) r.state.ui_closed(700);
        r.witness(4); r.step(4);
        CHECK(r.events.size() == 2 && r.frames.back() == 4 && r.world.generation == r.save.generation);
        r.step(200); CHECK(r.events.size() == 2 && !r.state.report_world_save_timeout());
    }
    for (bool at_limit : {false, true}) {
        Run r(scratch);
        r.request(6, true); r.terminal(1); r.state.field_success(player.actor); r.witness(1); r.step(2);
        for (std::uint64_t n = 3; n < 122; ++n) r.step(n, true, true, false);
        CHECK(r.events.size() == 1 && !r.state.report_world_save_timeout());
        r.step(122, true, true, at_limit); // last eligible boundary, 120 after SAVE_LOADED
        CHECK(r.events.size() == (at_limit ? 2u : 1u));
        r.step(123);
        CHECK(r.state.report_world_save_timeout() == !at_limit);
        CHECK(!r.state.report_world_save_timeout());
        r.witness(124); r.step(125);
        CHECK(r.events.size() == (at_limit ? 2u : 1u)); // no late revival or duplicate
    }
    Run r(scratch);
    r.request(6, true); r.terminal(1); r.state.field_success(player.actor); r.witness(1); r.step(2);
    r.step(3, true, true, false);
    r.request(2); r.terminal(4); r.step(200);
    CHECK(r.events.size() == 1 && !r.state.report_world_save_timeout()); // replacement cancels the timer
}

void split_actor_non_save_loads(const std::filesystem::path& scratch) {
    constexpr std::uintptr_t kliff_primary = 0x1000;
    constexpr bsx::CompletionPlayer damiane{0x2000, 0x2200, 0x2300};
    constexpr bsx::CompletionPlayer oongka{0x3000, 0x3200, 0x3300};
    Run r(scratch);
    // 1. Direct Damiane save load reaches SAVE_LOADED + WORLD_READY with split actors (field on primary).
    r.request(6, true); r.terminal(1); r.state.field_success(kliff_primary); r.witness(1, damiane);
    r.step(2, true, true, true, damiane, kliff_primary, false);
    r.step(3, true, true, true, damiane, kliff_primary, false);
    CHECK(r.events == (std::vector<std::uint32_t>{BSX_EVENT_SAVE_LOADED, BSX_EVENT_WORLD_READY}));
    CHECK(r.world.follows_save == 1 && r.world.actor == reinterpret_cast<void*>(damiane.actor));
    // 2. Non-save travel/switch on Damiane with opt-in disabled or unverified ownership stays blocked.
    r.request(3); r.terminal(4); r.state.field_success(kliff_primary); r.witness(4, damiane);
    r.step(5, true, true, true, damiane, kliff_primary, false);
    CHECK(r.events.size() == 2);
    // 3. With verified split ownership enabled, non-save WORLD_READY fires once for Damiane.
    r.witness(5, damiane);
    r.step(6, true, true, true, damiane, kliff_primary, true);
    CHECK(r.events.size() == 3 && r.events.back() == BSX_EVENT_WORLD_READY);
    CHECK(r.world.follows_save == 0 && r.world.actor == reinterpret_cast<void*>(damiane.actor));
    // 4. Switching Damiane -> Oongka via non-save LOAD_REQUEST with field_success on focused actor.
    r.request(3); r.terminal(7); r.state.field_success(oongka.actor); r.witness(7, oongka);
    r.step(8, true, true, true, oongka, kliff_primary, true);
    CHECK(r.events.size() == 4 && r.world.follows_save == 0 &&
          r.world.actor == reinterpret_cast<void*>(oongka.actor));
    // 5. Loading UI open or missing loading reasons still blocks split non-save readiness.
    r.request(3); r.state.ui_open(700); r.terminal(9); r.state.field_success(kliff_primary); r.witness(9, damiane);
    r.step(10, true, true, true, damiane, kliff_primary, true);
    CHECK(r.events.size() == 4);
    r.state.ui_closed(700); r.witness(10, damiane);
    r.step(11, true, false, true, damiane, kliff_primary, true);
    CHECK(r.events.size() == 4);
    r.witness(11, damiane);
    r.step(12, true, true, true, damiane, kliff_primary, true);
    CHECK(r.events.size() == 5 && r.world.actor == reinterpret_cast<void*>(damiane.actor));
}

void focus_checks(const std::filesystem::path& scratch) {
    using namespace bsx::focus_ready;
    Run r(scratch);
    auto& s=signal();
    CHECK(r.loader.get_service(service)==&s);
    CHECK(!r.loader.get_public_service(service));
    CHECK(r.loader.register_service(&r.plugin, service, &s)==BSX_E_ARGS);
    for (unsigned scenario=0;scenario<12;++scenario) {
        Gate gate;
        s.clear();
        if (scenario) s.arm(4,11,scenario==11 ? 5 : 3);
        bsx_world_ready_event old{sizeof(old),4,reinterpret_cast<void*>(100),3,1};
        auto start=gate.consider(s,old,400,100,11,0,10,100,scenario!=1,true);
        if (scenario<2) { CHECK(start==Gate::Result::normal); continue; }
        CHECK(start==Gate::Result::first);
        if (scenario!=2) s.transfer=4;
        if (scenario!=3) s.accepted=4;
        if (scenario==4) s.clear();
        bsx_world_ready_event current{sizeof(current),5,reinterpret_cast<void*>(101),12,0};
        if (scenario==5) current.generation=6;
        if (scenario==6) current.requested_stage=7;
        const auto result=gate.consider(s,current,scenario==7 ? 401 : 400,100,scenario==8 ? 12 : 11,
            scenario==11 ? 5 : 3,30,scenario==9 ? 30100 : 900,false,true);
        if (scenario<10) {
            CHECK(result==Gate::Result::normal && !current.follows_save && current.generation!=4);
        } else {
            CHECK(result==Gate::Result::restored && current.generation==4 && current.follows_save);
            CHECK(current.actor!=old.actor && current.requested_stage==12);
            r.loader.send(BSX_EVENT_WORLD_READY,&current);
            CHECK(r.world.actor==current.actor && r.world.generation==4 && r.world.follows_save);
        }
        CHECK(!gate.save);
    }
    s.clear();
}
int main(int argc, char** argv) {
    CHECK(argc == 2); if (argc != 2) return 1;
    save_loads(argv[1]); non_save_loads(argv[1]); invalidation(argv[1]); save_retries(argv[1]);
    split_actor_non_save_loads(argv[1]);
    focus_checks(argv[1]);
#if defined(_WIN32) && defined(CDAL_HAS_HOOKS)
    bsx::Config config; config.plugin_dir = std::filesystem::path(argv[1]) / "none";
    bsx::Loader loader(config);
    bsx::set_world_ready(false);
    CHECK(bsx::enable_completion(BSX_EVENT_WORLD_READY, loader).find("WorldReady=0") != std::string::npos);
    bsx::set_world_ready(true); // no exact CDAL game build in this fake loader process
    bsx::set_split_actor_world_ready(false);
    CHECK(!bsx::enable_completion(BSX_EVENT_WORLD_READY, loader).empty());
#endif
    std::printf("WORLD_READY save/non-save, title, cancellation, stale witnesses, callback reentry and gates: %d failure(s)\n", failures);
    return failures ? 1 : 0;
}
