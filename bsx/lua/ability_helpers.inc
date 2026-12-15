// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
// Included after the checked definition and slot readers in modules.cpp.
int equipment_has_item(lua_State* L) {
    const double key = lua_type(L, 1) == LUA_TNUMBER ? lua_tonumber(L, 1) : 0;
    uint32_t tag = 0;
    const bool match_slot = !lua_isnoneornil(L, 2);
    if (lua_gettop(L) > 2 || !(key >= 1 && key <= 4294967295.0 && key == std::floor(key)) ||
        (match_slot && !row_argument(L, 2, tag)))
        return failure(L, "expected a positive u32 item key and optional slot tag 0..65534");
    auto& s = script(L);
    if (s.console || s.stopping || !s.owner.world_ready || std::this_thread::get_id() != s.owner.game_thread)
        return failure(L, "equipment checks require a ready world on the game thread");
    auto& copied = snapshot_buffers().copied;
    uint64_t generation = 0;
    if (!capture_items(s, true, copied, generation)) return failure(L, s.scratch.c_str());
    Walk w(s);
    uint32_t build = 0;
    if (!w.build(build)) return w.result(L, 0);
    bool found = false;
    for (uint32_t i = 0; i < copied.size; ++i) {
        const auto& item = copied.items[i];
        if (!item.occupied() || (match_slot && item.tag != tag)) continue;
        CachedRow cached;
        if (!cached.load(w, item.row, DefKind::Item) || !cached.unchanged(w)) return w.result(L, 0);
        if (cached.key == static_cast<uint32_t>(key)) { found = true; break; }
    }
    if (!s.owner.world_ready || generation != s.snapshot_generation.load())
        return failure(L, "equipment changed during check");
    lua_pushboolean(L, found);
    return 1;
}

int combat_action(lua_State* L) {
    uint32_t layer = 0;
    if (lua_gettop(L) > 2 || (!lua_isnoneornil(L, 1) && !row_argument(L, 1, layer)) || layer > 1 ||
        (!lua_isnoneornil(L, 2) && !lua_isboolean(L, 2)))
        return failure(L, "expected action layer 0 or 1 and optional include_windows boolean");
    const bool include_windows = lua_toboolean(L, 2) != 0;
    auto& s = script(L);
    Walk w(s);
    if (!actor_scopes(w)) return w.result(L, 0);
    const auto epoch = s.owner.world_epoch.load();
    std::string reason;
    if (!snapshot_ready(s, false, "action reads require SnapshotProvider=1", reason))
        return failure(L, reason.c_str());
    const auto read = s.owner.requirements.read_action;
    if (!read || s.stopping || s.console) return failure(L, "action reader unavailable");
    ActionSample a;
    bool ok = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        ok = read(s.owner.requirements.user, static_cast<uint8_t>(layer), a, reason);
    }
    if (!ok) return failure(L, reason.empty() ? "action unavailable" : reason.c_str());
    if (!s.owner.world_ready || epoch != s.owner.world_epoch || !a.actor_key || a.count > a.windows.size() ||
        !(a.duration > 0 && a.duration < 60 && a.elapsed >= 0 && a.elapsed <= a.duration))
        return failure(L, "stale or invalid action sample");
    lua_createtable(L, 0, include_windows ? 8 : 7);
    number_field(L, "actor_key", a.actor_key);
    number_field(L, "layer", layer);
    number_field(L, "elapsed", a.elapsed);
    number_field(L, "duration", a.duration);
    number_field(L, "progress", a.elapsed / a.duration);
    lua_pushboolean(L, a.attack); lua_setfield(L, -2, "attack");
    lua_pushboolean(L, a.attack && a.recovery); lua_setfield(L, -2, "recovery");
    if (include_windows) {
        lua_createtable(L, a.count, 0);
        for (int i = 0; i < a.count; ++i) {
            const auto& span = a.windows[i];
            lua_createtable(L, 0, 4);
            number_field(L, "tag", span.tag);
            number_field(L, "start_time", span.start);
            number_field(L, "end_time", span.end);
            lua_pushboolean(L, a.elapsed >= span.start && a.elapsed <= span.end);
            lua_setfield(L, -2, "active");
            lua_rawseti(L, -2, i+1);
        }
        lua_setfield(L, -2, "windows");
    }
    return 1;
}
