// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
// Included in modules.cpp's private namespace. Disk-image evidence: READS_CONTRACT.md.
// These are observations, not owned/atomic snapshots. Never call game functions here.
struct PositionPlayer {
    std::uintptr_t world = 0, manager = 0, actor = 0;
    bool load(Walk& w) {
        std::uintptr_t global = 0, expected_manager = 0, expected_actor = 0, actual = 0;
        if (!(w.address("WorldSystem::sInstance", global) &&
              w.address("pa::ClientActorManager::vftable", expected_manager) &&
              w.address("pa::ClientChildOnlyInGameActor::vftable", expected_actor) &&
              w.pointer(global, "no world yet", world) &&
              w.member(world, "WorldSystem::ActorManager", manager) &&
              w.read(manager, 0, actual, "player manager vtable"))) return false;
        if (actual != expected_manager) return w.reject("player manager vtable differs");
        if (!(w.member(manager, "ClientActorManager::ControlledActor", actor) &&
              w.read(actor, 0, actual, "player vtable"))) return false;
        return actual == expected_actor || w.reject("player vtable differs");
    }
    bool same(const PositionPlayer& other) const {
        return world == other.world && manager == other.manager && actor == other.actor;
    }
};

struct PositionTransform {
    std::uintptr_t table = 0, component = 0;
    bool load(Walk& w, std::uintptr_t actor) {
        std::uintptr_t expected = 0, actual = 0, owner = 0;
        if (!(w.address("pa::ClientTransformSyncActorComponent::vftable", expected) &&
              w.member(actor, "Actor::Components", table) &&
              w.member(table, "ActorComponents::TransformSync", component) &&
              w.read(component, 0, actual, "transform vtable"))) return false;
        if (actual != expected) return w.reject("player transform vtable differs");
        if (!w.member(component, "ClientTransformSyncActorComponent::Owner", owner)) return false;
        return owner == actor || w.reject("player transform owner differs");
    }
};

bool position_world(Walk& w, const std::array<unsigned char, 0x78>& bytes,
                    std::uintptr_t relative_offset, double (&out)[3],
                    bool& has_yaw, double& yaw_deg) {
    unsigned char raw[0x78]{};
    std::memcpy(raw, bytes.data(), sizeof raw);
    const char* reason = "invalid transform";
    if (!compute_world_transform(raw, static_cast<std::size_t>(relative_offset), out, has_yaw, yaw_deg, reason))
        return w.reject(reason);
    return true;
}

int position_result(lua_State* L, const double (&position)[3], const double* yaw_deg = nullptr) {
    lua_createtable(L, 0, yaw_deg ? 4 : 3);
    number_field(L, "x", position[0]); number_field(L, "y", position[1]); number_field(L, "z", position[2]);
    if (yaw_deg) number_field(L, "yaw_deg", *yaw_deg);
    return 1;
}

int game_player_position(lua_State* L) {
    auto& s = script(L);
    Walk w(s);
    if (s.owner.requirements.snapshot_lua_world) {
        uint32_t build = 0;
        if (!w.build(build)) return w.result(L, 0);
        std::string reason;
        if (!snapshot_ready(s, false, "controlled position requires SnapshotProvider=1", reason))
            return failure(L, reason.c_str());
        WorldSnapshot view;
        bool ok = false;
        {
            Watchdog::HostPause pause(s.owner.watchdog);
            ok = lua_view(s, 1, false, view, reason);
        }
        if (!ok) return failure(L, reason.c_str());
        if (view.actors.empty() || !view.actors[0].controlled || !view.actors[0].has_position ||
            view.actors[0].address != view.controlled || view.actors[0].key != view.controlled_key)
            return failure(L, "focused position unavailable");
        const auto& actor = view.actors.front();
        return position_result(L, actor.position, actor.has_yaw ? &actor.yaw_deg : nullptr);
    }
    double position[3]{}, yaw_deg = 0.0;
    bool has_yaw = false;
    const char* fail_msg = nullptr;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        uint32_t build = 0;
        std::uintptr_t snapshot_offset = 0, relative_offset = 0;
        if (w.build(build) && w.value("CommonTransformSyncActorComponent::TransformSnapshot", snapshot_offset) &&
            w.value("TransformSnapshot::RelativeFrame", relative_offset)) {
            if (relative_offset < sizeof(PositionPackedTransform) || relative_offset > 0x78 - sizeof(PositionPackedTransform) ||
                relative_offset % alignof(float)) {
                fail_msg = "invalid relative transform offset";
            } else {
                PositionPlayer player, again; PositionTransform transform, transform_again;
                std::array<unsigned char, 0x78> first{}, second{};
                if (player.load(w) && transform.load(w, player.actor) &&
                    w.read(transform.component, snapshot_offset, first, "player transform") &&
                    again.load(w) && transform_again.load(w, again.actor) &&
                    w.read(transform.component, snapshot_offset, second, "player transform recheck")) {
                    if (!player.same(again) || transform.table != transform_again.table ||
                        transform.component != transform_again.component || first != second) {
                        fail_msg = "player position changed while reading";
                    } else {
                        (void)position_world(w, first, relative_offset, position, has_yaw, yaw_deg);
                    }
                }
            }
        }
    }
    if (fail_msg) return failure(L, fail_msg);
    if (!w.reason().empty()) return w.result(L, 0);
    return position_result(L, position, has_yaw ? &yaw_deg : nullptr);
}

int game_camera_position(lua_State* L) {
    auto& s = script(L);
    Walk w(s);
    double position[3]{};
    const char* fail_msg = nullptr;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        uint32_t build = 0;
        std::uintptr_t global = 0, position_offset = 0, active_offset = 0;
        if (w.build(build) && w.address("ViewRenderer::sInstance", global) &&
            w.value("ViewRenderer::CameraPosition", position_offset) &&
            w.value("ViewRenderer::ActiveCameraReference", active_offset)) {
            PositionPlayer player, again;
            std::uintptr_t renderer = 0, renderer_again = 0, active = 0, active_again = 0, vptr = 0, vptr_again = 0;
            std::array<float, 3> first{}, second{};
            if (player.load(w) && w.pointer(global, "no camera renderer", renderer) &&
                w.pointer(renderer, "camera renderer has no vtable", vptr) &&
                w.read(renderer, active_offset, active, "active camera reference") &&
                w.read(renderer, position_offset, first, "camera position")) {
                if (!active) {
                    fail_msg = "no active camera";
                } else if (again.load(w) && w.pointer(global, "no camera renderer", renderer_again) &&
                           w.pointer(renderer, "camera renderer has no vtable", vptr_again) &&
                           w.read(renderer, active_offset, active_again, "active camera recheck") &&
                           w.read(renderer, position_offset, second, "camera position recheck")) {
                    if (!player.same(again) || renderer != renderer_again || active != active_again || vptr != vptr_again ||
                        std::memcmp(first.data(), second.data(), sizeof first) != 0) {
                        fail_msg = "camera position changed while reading";
                    } else {
                        for (unsigned i = 0; i != 3; ++i) {
                            if (!std::isfinite(first[i])) {
                                fail_msg = "non-finite camera position";
                                break;
                            }
                            position[i] = first[i];
                        }
                    }
                }
            }
        }
    }
    if (fail_msg) return failure(L, fail_msg);
    if (!w.reason().empty()) return w.result(L, 0);
    return position_result(L, position);
}
