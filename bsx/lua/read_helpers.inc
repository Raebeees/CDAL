// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
// Included inside modules.cpp's private namespace; all game access goes through Walk.
// Layout evidence and refusal boundaries: README.md, "Lua API 3: read snapshots".
bool row_argument(lua_State* L, int index, uint32_t& row) {
    if (lua_type(L, index) != LUA_TNUMBER) return false;
    const auto n = lua_tonumber(L, index);
    if (!std::isfinite(n) || n < 0 || n >= 65535 || n != std::floor(n)) return false;
    row = static_cast<uint32_t>(n); return true;
}
void number_field(lua_State* L, const char* name, double n) {
    lua_pushnumber(L, n); lua_setfield(L, -2, name);
}
void decimal_field(lua_State* L, const char* name, int64_t n) {
    char text[32]; std::snprintf(text, sizeof text, "%lld", static_cast<long long>(n));
    lua_pushstring(L, text); lua_setfield(L, -2, name);
}

// Definition tables have three shapes (PF-014, PF-074). Up to 1.0.0.3576 the table holds a
// flat array of row pointers at DefinitionTable::CachedRows. On 2.05 (1.0.0.3663/3732) it holds
// 0x18-byte entries at DefinitionTable::RowEntries with the row pointer at DefinitionEntry::Row
// and internal names on the row (DefinitionRow::InternalName). On 2.06 (1.0.0.3840+) it holds
// 0x30-byte entries with DefinitionEntry::InternalName on the entry (+0x08) and the row pointer at
// DefinitionEntry::Row (+0x20). Each RowEntries/InternalName signature pins its scaling. A script
// lists DefinitionTable::CachedRows and DefinitionRow::InternalName in needs_ids (Walk::listed).
struct RowShape {
    std::uintptr_t directory = 0, stride = 0, row = 0, entry_name = 0;
    bool name_in_entry = false;
    bool load(Walk& w) {
        if (w.optional_value("DefinitionTable::RowEntries", directory) &&
            w.optional_value("DefinitionEntry::Row", row)) {
            if (w.optional_value("DefinitionEntry::InternalName", entry_name)) {
                stride = 0x30;
                name_in_entry = true;
                return (row + sizeof(std::uintptr_t) <= stride &&
                        entry_name + sizeof(std::uintptr_t) <= stride) ||
                       w.reject("definition entry layout");
            }
            stride = 0x18;
            name_in_entry = false;
            return row + sizeof(std::uintptr_t) <= stride || w.reject("definition entry layout");
        }
        stride = sizeof(std::uintptr_t); row = 0; entry_name = 0; name_in_entry = false;
        return w.value("DefinitionTable::CachedRows", directory);
    }
    std::uintptr_t entry_at(uint32_t index) const { return static_cast<std::uintptr_t>(index) * stride; }
    std::uintptr_t at(uint32_t index) const { return entry_at(index) + row; }
};

// No lazy loaders, cache population or retained game pointers. Table layouts are
// shared by these two definition caches. Both use compact ordinals, independently
// of the serialized u32 key in the selected row.
enum class DefKind { Item, Stat, Character };

struct CachedRow {
    std::uintptr_t global = 0, table = 0, rows = 0, row = 0, key_offset = 0, name_offset = 0;
    std::uintptr_t capacity_offset = 0;
    RowShape shape;
    uint32_t capacity = 0, index = 0, key = 0;
    bool load(Walk& w, uint32_t requested, DefKind kind) {
        index = requested;
        const char* table_id = kind == DefKind::Item ? "ItemInfoManager::sInstance"
                             : kind == DefKind::Stat ? "StatusInfo::sTable"
                             : "CharacterInfoManager::sInstance";
        if (!(w.address(table_id, global) &&
              w.pointer(global, "definition table not loaded", table))) return false;
        if (kind == DefKind::Item || kind == DefKind::Character) {
            const bool is_item = (kind == DefKind::Item);
            std::uintptr_t expected = 0, actual = 0;
            if (!(w.address(is_item ? "pa::ItemInfoManager::vftable" : "pa::CharacterInfoManager::vftable", expected) &&
                  w.pointer(table, is_item ? "item manager has no vtable" : "character manager has no vtable", actual))) return false;
            if (actual != expected) return w.reject(is_item ? "item manager vtable differs" : "character manager vtable differs");
        }
        if (!(w.value("DefinitionTable::Capacity", capacity_offset) &&
              shape.load(w) &&
              w.value("DefinitionRow::Key", key_offset) &&
              (shape.name_in_entry || w.value("DefinitionRow::InternalName", name_offset)) &&
              w.read(table, capacity_offset, capacity, "definition capacity"))) return false;
        if (shape.name_in_entry) name_offset = shape.entry_name;
        if (capacity > 65535) return w.reject("definition capacity limit");
        if (index >= capacity) return w.reject("row outside definition capacity");
        if (!(w.pointer(table + shape.directory, "definition cache not loaded", rows) &&
              w.pointer(rows + shape.at(index), "definition row not loaded", row) &&
              w.read(row, key_offset, key, "definition key"))) return false;
        if (kind == DefKind::Item || kind == DefKind::Character) {
            const bool is_item = (kind == DefKind::Item);
            std::uintptr_t empty_global = 0, empty = 0;
            if (!(w.address(is_item ? "ItemInfoManager::sEmptyRow" : "CharacterInfoManager::sEmptyRow", empty_global) &&
                  w.read(empty_global, 0, empty, is_item ? "empty item row" : "empty character row"))) return false;
            if (row == empty) return w.reject(is_item ? "fallback item row" : "fallback character row");
        }
        return true;
    }
    std::uintptr_t name_base() const { return shape.name_in_entry ? (rows + shape.entry_at(index)) : row; }
    std::uintptr_t name_off() const { return shape.name_in_entry ? shape.entry_name : name_offset; }
    bool unchanged(Walk& w) const {
        std::uintptr_t after_table = 0, after_rows = 0, after_row = 0;
        uint32_t after_capacity = 0, after_key = 0;
        if (!(w.read(global, 0, after_table, "definition table") &&
              w.read(table, capacity_offset, after_capacity, "definition capacity") &&
              w.read(table, shape.directory, after_rows, "definition cache") &&
              w.read(rows, shape.at(index), after_row, "definition row") &&
              w.read(row, key_offset, after_key, "definition key"))) return false;
        return (after_table == table && after_rows == rows && after_row == row &&
                after_capacity == capacity && after_key == key) || w.reject("definition changed during read");
    }
};
struct InternalName {
    char bytes[257]{};
    std::size_t length = 0;
    std::uintptr_t holder_seen = 0, chars_seen = 0;  // compared across a definition page's copies
    bool copy(Walk& w, const CachedRow& cached) {
        std::uintptr_t holder = 0, chars = 0;
        const std::uintptr_t nb = cached.name_base();
        const std::uintptr_t no = cached.name_off();
        if (!(w.pointer(nb + no, "internal name not loaded", holder) &&
              w.pointer(holder, "internal name text not loaded", chars))) return false;
        // Preflight each region once, like inventory's bucket arrays. Keep the
        // per-byte SEH copy and stop at NUL, including at a readable page's end.
        std::size_t validated = 0;
        for (; length < sizeof bytes; ++length) {
            if (chars > UINTPTR_MAX - length) return w.reject("internal name: address overflow");
            if (length == validated) {
                const auto span = readable_prefix(chars + length, sizeof bytes - length);
                if (!span) return w.reject("unreadable: internal name");
                validated += span;
            }
            if (!checked_copy(chars + length, &bytes[length], 1)) return w.reject("unreadable: internal name");
            if (!bytes[length]) break;
        }
        if (length == sizeof bytes) return w.reject("internal name length limit");
        if (!length) return w.reject("empty internal name");
        char after[sizeof bytes]{};
        std::uintptr_t after_holder = 0, after_chars = 0;
        if (!(w.read(nb, no, after_holder, "internal name holder") &&
              w.read(holder, 0, after_chars, "internal name text"))) return false;
        if (!guarded_read(chars, after, length + 1)) return w.reject("unreadable: internal name");
        holder_seen = holder; chars_seen = chars;
        return (after_holder == holder && after_chars == chars && !std::memcmp(bytes, after, length + 1)) ||
            w.reject("internal name changed during read");
    }
};
// Reads a bounded UTF-8 localized display name using an already-resolved text pool.
// Never writes to Walk's failure reason.
bool read_localized_text_from_pool(std::uintptr_t row, std::uintptr_t display_offset,
                                   std::uintptr_t pool, uint32_t pool_size,
                                   std::string& out, const char** err_out = nullptr) {
    out.clear();
    auto fail = [&](const char* msg) {
        if (err_out) *err_out = msg;
        return false;
    };
    if (display_offset > UINTPTR_MAX - sizeof(std::uintptr_t) ||
        row > UINTPTR_MAX - (display_offset + sizeof(std::uintptr_t)))
        return fail("item display name: address overflow");
    std::uintptr_t provider = 0;
    if (!guarded_read(row + display_offset, &provider, sizeof provider))
        return fail("unreadable: item display name provider");
    if (!provider) return fail("empty display name");
    if (provider > UINTPTR_MAX - 0x1C) return fail("item display name provider: address overflow");
    uint32_t str_offset = 0;
    if (!guarded_read(provider + 0x18, &str_offset, sizeof str_offset))
        return fail("unreadable: item display name handle");
    if (!pool || str_offset >= pool_size) return fail("empty display name");
    if (pool > static_cast<std::uintptr_t>(exact_integer) ||
        pool > UINTPTR_MAX - static_cast<std::uintptr_t>(str_offset))
        return fail("text pool: address overflow");
    const std::uintptr_t chars = pool + static_cast<std::uintptr_t>(str_offset);
    const std::size_t avail = static_cast<std::size_t>(pool_size - str_offset);
    constexpr std::size_t max_bytes = 256;
    const std::size_t limit = std::min(avail, max_bytes + 1);
    char buf[max_bytes + 1]{};
    std::size_t length = 0, validated = 0;
    for (; length < limit; ++length) {
        if (chars > UINTPTR_MAX - length) return fail("display name: address overflow");
        if (length == validated) {
            const auto span = readable_prefix(chars + length, limit - length);
            if (!span) return fail("unreadable: display name");
            validated += span;
        }
        if (!checked_copy(chars + length, &buf[length], 1)) return fail("unreadable: display name");
        if (!buf[length]) break;
    }
    if (length == max_bytes + 1) return fail("display name length limit");
    if (length == avail) return fail("display name not terminated");
    if (!length) return fail("empty display name");
    uint32_t after_off = 0;
    std::uintptr_t after_provider = 0;
    char after_buf[max_bytes + 1]{};
    if (!guarded_read(row + display_offset, &after_provider, sizeof after_provider) ||
        after_provider != provider ||
        !guarded_read(provider + 0x18, &after_off, sizeof after_off) ||
        after_off != str_offset ||
        !guarded_read(chars, after_buf, length + 1) ||
        std::memcmp(buf, after_buf, length + 1) != 0)
        return fail("display name changed during read");
    out.assign(buf, length);
    return true;
}

// Reads a bounded UTF-8 localized display name from an item row's embedded
// LocalizableString wrapper (+0x00 cached LocalizationStringBase* provider ->
// +0x18 u32 offset) and Localization::sTextPoolManager (+0x58 char* pool,
// +0x60 u32 size). Never writes to Walk's failure reason.
bool read_localized_text(std::uintptr_t row, std::uintptr_t display_offset, std::uintptr_t pool_global,
                         std::string& out, const char** err_out = nullptr) {
    out.clear();
    auto fail = [&](const char* msg) {
        if (err_out) *err_out = msg;
        return false;
    };
    std::uintptr_t mgr = 0;
    if (!guarded_read(pool_global, &mgr, sizeof mgr))
        return fail("unreadable: text pool manager");
    if (!mgr) return fail("text pool manager not loaded");
    if (mgr > UINTPTR_MAX - 0x64) return fail("text pool header: address overflow");
    std::uintptr_t pool = 0;
    uint32_t pool_size = 0;
    if (!guarded_read(mgr + 0x58, &pool, sizeof pool) ||
        !guarded_read(mgr + 0x60, &pool_size, sizeof pool_size))
        return fail("unreadable: text pool header");
    if (!read_localized_text_from_pool(row, display_offset, pool, pool_size, out, err_out))
        return false;
    std::uintptr_t after_mgr = 0, after_pool = 0;
    uint32_t after_size = 0;
    if (!guarded_read(pool_global, &after_mgr, sizeof after_mgr) ||
        after_mgr != mgr ||
        !guarded_read(mgr + 0x58, &after_pool, sizeof after_pool) ||
        !guarded_read(mgr + 0x60, &after_size, sizeof after_size) ||
        after_pool != pool || after_size != pool_size) {
        out.clear();
        return fail("display name changed during read");
    }
    return true;
}

int definition_name(lua_State* L, DefKind kind, bool fields) {
    uint32_t row = 0, build = 0;
    if (!row_argument(L, 1, row)) return failure(L, "row/id must be an integer from 0 through 65534");
    Walk w(script(L)); CachedRow cached; InternalName name;
    if (!(w.build(build) && cached.load(w, row, kind) && name.copy(w, cached))) return w.result(L, 0);
    int64_t stack = 0; uint16_t durability = 0, category = 0; uint8_t type = 0;
    int64_t cooldown_ms = 0;
    bool has_cooldown = false;
    std::string display_name;
    if (fields) {
        std::uintptr_t stack_offset = 0, durability_offset = 0, category_offset = 0, type_offset = 0;
        if (!(w.value("ItemInfo::MaxStackCount", stack_offset) &&
              w.value("ItemInfo::MaxDurability", durability_offset) &&
              w.value("ItemInfo::CategoryRow", category_offset) && w.value("ItemInfo::ItemType", type_offset)))
            return w.result(L, 0);
        if (!(w.read(cached.row, stack_offset, stack, "item max stack") &&
              w.read(cached.row, durability_offset, durability, "item max durability") &&
              w.read(cached.row, category_offset, category, "item category row") &&
              w.read(cached.row, type_offset, type, "item type"))) return w.result(L, 0);
        std::uintptr_t display_offset = 0, pool_global = 0;
        if (w.optional_value("ItemInfo::DisplayName", display_offset) &&
            w.optional_address("Localization::sTextPoolManager", pool_global)) {
            if (!read_localized_text(cached.row, display_offset, pool_global, display_name))
                display_name.clear();
        }
        auto& sc = script(L);
        if (sc.manifest.lua_api >= 6) {
            has_cooldown = true;
            if (sc.owner.requirements.read_item_cooldown) {
                int64_t triplet[3]{};
                int64_t ms = 0;
                std::string cerr;
                if (sc.owner.requirements.read_item_cooldown(
                        sc.owner.requirements.user, static_cast<uint16_t>(row), triplet, ms, cerr)) {
                    cooldown_ms = ms;
                }
            }
        }
    }
    if (!cached.unchanged(w)) return w.result(L, 0);
    if (!fields) { lua_pushlstring(L, name.bytes, name.length); return 1; }
    lua_newtable(L);
    number_field(L, "row", row); number_field(L, "key", cached.key);
    lua_pushlstring(L, name.bytes, name.length); lua_setfield(L, -2, "name");
    if (!display_name.empty()) {
        lua_pushlstring(L, display_name.data(), display_name.size()); lua_setfield(L, -2, "display_name");
    }
    decimal_field(L, "max_stack", stack);
    number_field(L, "max_durability", durability); number_field(L, "category_row", category);
    number_field(L, "item_type", type);
    if (has_cooldown) number_field(L, "cooldown_ms", static_cast<double>(cooldown_ms));
    return 1;
}
int item_name(lua_State* L) { return definition_name(L, DefKind::Item, false); }
int item_info(lua_State* L) { return definition_name(L, DefKind::Item, true); }
int stat_name(lua_State* L) { return definition_name(L, DefKind::Stat, false); }
int character_name(lua_State* L) { return definition_name(L, DefKind::Character, false); }
int character_display_name(lua_State* L) {
    uint32_t row = 0, build = 0;
    if (!row_argument(L, 1, row)) return failure(L, "row/id must be an integer from 0 through 65534");
    auto& s = script(L);
    Walk w(s); CachedRow cached; InternalName name;
    std::uintptr_t display_offset = 0, pool_global = 0;
    if (!(w.build(build) && cached.load(w, row, DefKind::Character) && name.copy(w, cached) &&
          w.address("Localization::sTextPoolManager", pool_global)))
        return w.result(L, 0);
    if (!s.owner.requirements.character_display_name_offset ||
        !s.owner.requirements.character_display_name_offset(s.owner.requirements.user, display_offset) ||
        display_offset == 0)
        return failure(L, "character display name offset unavailable");
    std::string display_name;
    const char* err = nullptr;
    if (!read_localized_text(cached.row, display_offset, pool_global, display_name, &err))
        return failure(L, err ? err : "display name unavailable");
    if (!cached.unchanged(w)) return w.result(L, 0);
    lua_pushlstring(L, display_name.data(), display_name.size());
    return 1;
}
int item_display_name(lua_State* L) {
    uint32_t row = 0, build = 0;
    if (!row_argument(L, 1, row)) return failure(L, "row/id must be an integer from 0 through 65534");
    Walk w(script(L)); CachedRow cached; InternalName name;
    std::uintptr_t display_offset = 0, pool_global = 0;
    if (!(w.build(build) && cached.load(w, row, DefKind::Item) && name.copy(w, cached) &&
          w.value("ItemInfo::DisplayName", display_offset) &&
          w.address("Localization::sTextPoolManager", pool_global)))
        return w.result(L, 0);
    std::string display_name;
    const char* err = nullptr;
    if (!read_localized_text(cached.row, display_offset, pool_global, display_name, &err))
        return failure(L, err ? err : "display name unavailable");
    if (!cached.unchanged(w)) return w.result(L, 0);
    lua_pushlstring(L, display_name.data(), display_name.size());
    return 1;
}

// A page inspects a bounded number of cache slots, including null and fallback
// slots. The cursor is an ordinal, not a retained pointer or a completeness
// promise. Keep this small: the Lua watchdog cannot interrupt a native read.
constexpr uint32_t definition_page_slots = 8;
struct DefinitionPageSlot {
    uint32_t index = 0, key = 0;
    std::uintptr_t row = 0;
    InternalName name;
    std::string display_name;
    bool occupied = false, selected = false;
};
int definition_page(lua_State* L, bool item) {
    std::string_view needle;
    const int limit_arg = item ? 2 : 1, start_arg = item ? 3 : 2;
    bool ignore_case = false;
    if (item) {
        if (lua_type(L, 1) != LUA_TSTRING) return failure(L, "substring must be a string of at most 256 bytes");
        std::size_t size = 0;
        const char* bytes = lua_tolstring(L, 1, &size);
        if (size > 256 || std::memchr(bytes, 0, size))
            return failure(L, "substring must be a string of at most 256 bytes without NUL");
        needle = {bytes, size};
        if (!lua_isnoneornil(L, 4)) {
            if (lua_type(L, 4) != LUA_TBOOLEAN) return failure(L, "ignore_case must be a boolean");
            ignore_case = lua_toboolean(L, 4) != 0;
        }
    }
    auto integer = [&](int arg, uint32_t fallback, uint32_t minimum, uint32_t maximum, uint32_t& out) {
        if (lua_isnoneornil(L, arg)) { out = fallback; return true; }
        if (lua_type(L, arg) != LUA_TNUMBER) return false;
        const double n = lua_tonumber(L, arg);
        if (!std::isfinite(n) || n < minimum || n > maximum || n != std::floor(n)) return false;
        out = static_cast<uint32_t>(n); return true;
    };
    uint32_t limit = 0, cursor = 0;
    if (!integer(limit_arg, definition_page_slots, 1, definition_page_slots, limit))
        return failure(L, "limit must be an integer from 1 through 8");
    if (!integer(start_arg, 0, 0, 65535, cursor))
        return failure(L, "cursor must be an integer from 0 through 65535");

    const auto deadline = Clock::now() + std::chrono::milliseconds(8);
    Walk w(script(L)); uint32_t build = 0, capacity = 0;
    std::uintptr_t global = 0, table = 0, rows = 0, capacity_offset = 0;
    std::uintptr_t key_offset = 0, name_offset = 0, empty_global = 0, empty = 0, expected = 0;
    RowShape shape;
    // Check every declaration and stored value this page needs before the
    // first game read, so a missing or scan-only ID refuses without touching memory.
    if (!(w.build(build) && w.address(item ? "ItemInfoManager::sInstance" : "StatusInfo::sTable", global) &&
          w.value("DefinitionTable::Capacity", capacity_offset) &&
          shape.load(w) &&
          w.value("DefinitionRow::Key", key_offset) &&
          (shape.name_in_entry || w.value("DefinitionRow::InternalName", name_offset)))) return w.result(L, 0);
    if (shape.name_in_entry) name_offset = shape.entry_name;
    if (item && !(w.address("pa::ItemInfoManager::vftable", expected) &&
                  w.address("ItemInfoManager::sEmptyRow", empty_global))) return w.result(L, 0);
    if (!w.pointer(global, "definition table not loaded", table)) return w.result(L, 0);
    if (item) {
        std::uintptr_t actual = 0;
        if (!w.pointer(table, "item manager has no vtable", actual)) return w.result(L, 0);
        if (actual != expected) return failure(L, "item manager vtable differs");
    }
    if (!w.read(table, capacity_offset, capacity, "definition capacity")) return w.result(L, 0);
    if (capacity > 65535) return failure(L, "definition capacity limit");
    if (cursor > capacity) return failure(L, "cursor outside definition capacity");
    if (!w.read(table, shape.directory, rows, "definition cache")) return w.result(L, 0);
    if (capacity && !rows) return failure(L, "definition cache not loaded");
    if (rows > static_cast<std::uintptr_t>(exact_integer)) return failure(L, "pointer exceeds exact numeric range");
    if (item && !w.read(empty_global, 0, empty, "empty item row")) return w.result(L, 0);
    std::uintptr_t display_offset = 0, pool_global = 0, text_mgr = 0, text_pool = 0;
    uint32_t text_pool_size = 0;
    bool with_display = item &&
        w.optional_value("ItemInfo::DisplayName", display_offset) &&
        w.optional_address("Localization::sTextPoolManager", pool_global);
    if (with_display) {
        with_display = guarded_read(pool_global, &text_mgr, sizeof text_mgr) && text_mgr &&
            text_mgr <= UINTPTR_MAX - 0x64 &&
            guarded_read(text_mgr + 0x58, &text_pool, sizeof text_pool) &&
            guarded_read(text_mgr + 0x60, &text_pool_size, sizeof text_pool_size) &&
            text_pool && text_pool_size;
    }

    std::array<DefinitionPageSlot, definition_page_slots> slots{};
    uint32_t visited = 0, selected = 0, next = cursor;
    while (next < capacity && visited < definition_page_slots && selected < limit) {
        auto& slot = slots[visited]; slot.index = next;
        if (!w.read(rows, shape.at(next), slot.row, "definition row"))
            return w.result(L, 0);
        if (slot.row > static_cast<std::uintptr_t>(exact_integer)) return failure(L, "pointer exceeds exact numeric range");
        slot.occupied = slot.row && (!item || slot.row != empty);
        if (slot.occupied) {
            CachedRow cached; cached.rows = rows; cached.index = next; cached.shape = shape;
            cached.row = slot.row; cached.name_offset = name_offset;
            if (!(w.read(slot.row, key_offset, slot.key, "definition key") && slot.name.copy(w, cached)))
                return w.result(L, 0);
            if (with_display &&
                !read_localized_text_from_pool(slot.row, display_offset, text_pool, text_pool_size, slot.display_name))
                slot.display_name.clear();
            if (!item || needle.empty()) {
                slot.selected = true;
            } else {
                const auto matches_text = [&](std::string_view hay) {
                    if (hay.empty()) return false;
                    if (!ignore_case) return hay.find(needle) != std::string_view::npos;
                    if (needle.size() > hay.size()) return false;
                    const auto eq_ci = [](char a, char b) {
                        const auto ua = static_cast<unsigned char>(a), ub = static_cast<unsigned char>(b);
                        return ((ua >= 'A' && ua <= 'Z') ? ua + 32 : ua) == ((ub >= 'A' && ub <= 'Z') ? ub + 32 : ub);
                    };
                    return std::search(hay.begin(), hay.end(), needle.begin(), needle.end(), eq_ci) != hay.end();
                };
                slot.selected = matches_text(std::string_view(slot.name.bytes, slot.name.length)) ||
                                matches_text(slot.display_name);
            }
            if (slot.selected) ++selected;
        }
        ++visited; ++next;
        // Always advance at least one slot. This is a cooperative target, not a
        // hard timeout on VirtualQuery or a page fault.
        if (Clock::now() >= deadline) break;
    }

    std::uintptr_t after_table = 0, after_rows = 0, after_empty = 0, actual = 0;
    uint32_t after_capacity = 0;
    if (!(w.read(global, 0, after_table, "definition table") &&
          w.read(table, capacity_offset, after_capacity, "definition capacity") &&
          w.read(table, shape.directory, after_rows, "definition cache"))) return w.result(L, 0);
    if (item && !(w.read(table, 0, actual, "item manager vtable") &&
                  w.read(empty_global, 0, after_empty, "empty item row"))) return w.result(L, 0);
    if (after_table != table || after_capacity != capacity || after_rows != rows ||
        (item && (actual != expected || after_empty != empty))) return failure(L, "definition changed during read");
    if (with_display) {
        std::uintptr_t after_mgr = 0, after_pool = 0;
        uint32_t after_pool_size = 0;
        if (!guarded_read(pool_global, &after_mgr, sizeof after_mgr) ||
            after_mgr != text_mgr ||
            !guarded_read(text_mgr + 0x58, &after_pool, sizeof after_pool) ||
            !guarded_read(text_mgr + 0x60, &after_pool_size, sizeof after_pool_size) ||
            after_pool != text_pool || after_pool_size != text_pool_size)
            return failure(L, "definition changed during read");
    }
    for (uint32_t i = 0; i < visited; ++i) {
        const auto& slot = slots[i]; std::uintptr_t after_row = 0; uint32_t after_key = 0;
        if (!w.read(rows, shape.at(slot.index), after_row, "definition row"))
            return w.result(L, 0);
        if (after_row != slot.row) return failure(L, "definition changed during read");
        if (slot.occupied) {
            CachedRow cached; cached.rows = rows; cached.index = slot.index; cached.shape = shape;
            cached.row = slot.row; cached.name_offset = name_offset;
            InternalName after_name;
            if (!(w.read(slot.row, key_offset, after_key, "definition key") && after_name.copy(w, cached)))
                return w.result(L, 0);
            if (after_key != slot.key || after_name.length != slot.name.length ||
                after_name.holder_seen != slot.name.holder_seen || after_name.chars_seen != slot.name.chars_seen ||
                std::memcmp(after_name.bytes, slot.name.bytes, slot.name.length + 1))
                return failure(L, "definition changed during read");
        }
    }
    // Check the table and all visited slots again after the second name copies.
    // These checks detect observed changes; they cannot exclude an ABA race.
    if (!(w.read(global, 0, after_table, "definition table") &&
          w.read(table, capacity_offset, after_capacity, "definition capacity") &&
          w.read(table, shape.directory, after_rows, "definition cache"))) return w.result(L, 0);
    if (item && !(w.read(table, 0, actual, "item manager vtable") &&
                  w.read(empty_global, 0, after_empty, "empty item row"))) return w.result(L, 0);
    if (after_table != table || after_capacity != capacity || after_rows != rows ||
        (item && (actual != expected || after_empty != empty))) return failure(L, "definition changed during read");
    if (with_display) {
        std::uintptr_t after_mgr = 0, after_pool = 0;
        uint32_t after_pool_size = 0;
        if (!guarded_read(pool_global, &after_mgr, sizeof after_mgr) ||
            after_mgr != text_mgr ||
            !guarded_read(text_mgr + 0x58, &after_pool, sizeof after_pool) ||
            !guarded_read(text_mgr + 0x60, &after_pool_size, sizeof after_pool_size) ||
            after_pool != text_pool || after_pool_size != text_pool_size)
            return failure(L, "definition changed during read");
    }
    for (uint32_t i = 0; i < visited; ++i) {
        const auto& slot = slots[i]; std::uintptr_t after_row = 0; uint32_t after_key = 0;
        if (!w.read(rows, shape.at(slot.index), after_row, "definition row"))
            return w.result(L, 0);
        if (after_row != slot.row) return failure(L, "definition changed during read");
        if (slot.occupied && (!w.read(slot.row, key_offset, after_key, "definition key") || after_key != slot.key)) {
            if (!w.reason().empty()) return w.result(L, 0);
            return failure(L, "definition changed during read");
        }
    }
    lua_createtable(L, static_cast<int>(selected), 0);
    int output = 0;
    for (uint32_t i = 0; i < visited; ++i) {
        const auto& slot = slots[i];
        if (!slot.selected) continue;
        lua_createtable(L, 0, slot.display_name.empty() ? 3 : 4);
        number_field(L, "row", slot.index); number_field(L, "key", slot.key);
        lua_pushlstring(L, slot.name.bytes, slot.name.length); lua_setfield(L, -2, "name");
        if (!slot.display_name.empty()) {
            lua_pushlstring(L, slot.display_name.data(), slot.display_name.size());
            lua_setfield(L, -2, "display_name");
        }
        lua_rawseti(L, -2, ++output);
    }
    if (next < capacity) lua_pushnumber(L, next); else lua_pushnil(L);
    return 2;
}
int items_find(lua_State* L) { return definition_page(L, true); }
int stats_list(lua_State* L) { return definition_page(L, false); }

int game_time(lua_State* L) {
    Walk w(script(L)); uint32_t build = 0; std::uintptr_t at = 0;
    if (!(w.build(build) && w.address("FieldTime::sClientTime", at))) return w.result(L, 0);
    uint32_t snapshot[8]{}, after[8]{};
    if (!(w.read(at, 0, snapshot, "client field time") && w.read(at, 0, after, "client field time")))
        return w.result(L, 0);
    if (std::memcmp(snapshot, after, sizeof snapshot)) return failure(L, "field time changed during read");
    if (snapshot[1] >= 24 || snapshot[2] >= 60 || snapshot[3] >= 60 || snapshot[4] >= 1000 ||
        (snapshot[5] & 0xFF) != snapshot[0] % 7) return failure(L, "invalid field time fields");
    lua_newtable(L);
    number_field(L, "day", snapshot[0]); number_field(L, "hour", snapshot[1]);
    number_field(L, "minute", snapshot[2]); number_field(L, "second", snapshot[3]);
    number_field(L, "millisecond", snapshot[4]);
    // The existing 32-byte copy also contains the decoded day modulo seven
    // and the u16 multiplier used by GetTime's progress extrapolation.
    number_field(L, "day_mod_7", snapshot[5] & 0xff);
    number_field(L, "progress_multiplier", snapshot[5] >> 16); return 1;
}
int game_weather(lua_State* L) {
    Walk w(script(L)); uint32_t build = 0;
    std::uintptr_t global = 0, world = 0, manager = 0, state = 0, resource = 0, climate = 0;
    if (!(w.build(build) && w.address("WorldSystem::sInstance", global) &&
          w.pointer(global, "no world yet", world) && w.member(world, "WorldSystem::RenderManager", manager) &&
          w.member(manager, "RenderManager::WeatherState", state) &&
          w.member(state, "WeatherState::Resource", resource) &&
          w.member(resource, "WeatherResource::Climate", climate)))
        return w.result(L, 0);
    float rain = 0, snow = 0;
    std::uintptr_t rain_offset = 0, snow_offset = 0;
    if (!(w.value("Climate::RainBase", rain_offset) && w.value("Climate::SnowBase", snow_offset) &&
          w.read(climate, rain_offset, rain, "weather rain") &&
          w.read(climate, snow_offset, snow, "weather snow"))) return w.result(L, 0);
    if (!std::isfinite(rain) || !std::isfinite(snow)) return failure(L, "invalid weather fields");
    std::uintptr_t after_world = 0, after_manager = 0, after_state = 0, after_resource = 0, after_climate = 0;
    if (!(w.pointer(global, "no world yet", after_world) &&
          w.member(world, "WorldSystem::RenderManager", after_manager) &&
          w.member(manager, "RenderManager::WeatherState", after_state) &&
          w.member(state, "WeatherState::Resource", after_resource) &&
          w.member(resource, "WeatherResource::Climate", after_climate)))
        return w.result(L, 0);
    if (world != after_world || manager != after_manager || state != after_state || resource != after_resource ||
        climate != after_climate) return failure(L, "weather changed during read");
    lua_newtable(L);
    number_field(L, "rain_base", rain); number_field(L, "snow_base", snow);
    auto& owner = script(L).owner;
    if (owner.requirements.snapshot_world) {
        WorldSnapshot snap{};
        std::string ignored;
        bool got_world = false;
        {
            Watchdog::HostPause pause(owner.watchdog);
            got_world = owner.requirements.snapshot_world(owner.requirements.user, 1, snap, ignored);
        }
        if (got_world && snap.has_weather_ctrl) {
            number_field(L, "override_count", static_cast<double>(snap.weather_override_count));
            number_field(L, "precipitation", static_cast<double>(snap.weather_precipitation));
            number_field(L, "humidity", static_cast<double>(snap.weather_humidity));
            number_field(L, "cloudiness", static_cast<double>(snap.weather_cloudiness));
            number_field(L, "wind_direction", static_cast<double>(snap.weather_wind_direction));
            number_field(L, "wind_speed", static_cast<double>(snap.weather_wind_speed));
        }
    }
    return 1;
}

// The unclamped sum is only the first part of the native dust calculation.
// Keep it separate so existing weather scripts need no new declarations.
int weather_dust_base_unclamped(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "dust_base_unclamped takes no arguments");
    Walk w(script(L)); uint32_t build = 0;
    std::uintptr_t global = 0, world = 0, manager = 0, state = 0, resource = 0, climate = 0;
    std::uintptr_t unused = 0, a_offset = 0, b_offset = 0;
    // Refuse missing/scan-only requirements before following any game pointer.
    if (!(w.build(build) && w.address("WorldSystem::sInstance", global) &&
          w.value("WorldSystem::RenderManager", unused) && w.value("RenderManager::WeatherState", unused) &&
          w.value("WeatherState::Resource", unused) && w.value("WeatherResource::Climate", unused) &&
          w.value("Climate::DustTermA", a_offset) && w.value("Climate::DustTermB", b_offset)))
        return w.result(L, 0);
    if (!(w.pointer(global, "no world yet", world) && w.member(world, "WorldSystem::RenderManager", manager) &&
          w.member(manager, "RenderManager::WeatherState", state) &&
          w.member(state, "WeatherState::Resource", resource) &&
          w.member(resource, "WeatherResource::Climate", climate))) return w.result(L, 0);
    float a = 0, b = 0, after_a = 0, after_b = 0;
    if (!(w.read(climate, a_offset, a, "weather dust term A") &&
          w.read(climate, b_offset, b, "weather dust term B") &&
          w.read(climate, a_offset, after_a, "weather dust term A") &&
          w.read(climate, b_offset, after_b, "weather dust term B"))) return w.result(L, 0);
    if (std::memcmp(&a, &after_a, sizeof a) || std::memcmp(&b, &after_b, sizeof b))
        return failure(L, "weather dust changed during read");
    if (!std::isfinite(a) || !std::isfinite(b))
        return failure(L, "invalid weather dust fields");
    const float sum = a + b;
    if (!std::isfinite(sum)) return failure(L, "invalid weather dust fields");
    std::uintptr_t after_world = 0, after_manager = 0, after_state = 0, after_resource = 0, after_climate = 0;
    if (!(w.pointer(global, "no world yet", after_world) &&
          w.member(world, "WorldSystem::RenderManager", after_manager) &&
          w.member(manager, "RenderManager::WeatherState", after_state) &&
          w.member(state, "WeatherState::Resource", after_resource) &&
          w.member(resource, "WeatherResource::Climate", after_climate))) return w.result(L, 0);
    if (world != after_world || manager != after_manager || state != after_state || resource != after_resource ||
        climate != after_climate) return failure(L, "weather changed during read");
    lua_pushnumber(L, sum); return 1;
}

// When [Lua] SnapshotProvider=1 is enabled, the host populates world snapshots on
// FRAME from ClientActorManager::ActorListRead and validates individual stat/cutscene
// reads under checked actor scopes. Otherwise these APIs refuse cleanly (default).
bool actor_scopes(Walk& w) {
    std::uintptr_t unused = 0;
    uint32_t build = 0;
    return w.address("ClientActorManager::FindActorScope", unused) &&
        w.address("ClientActorScope::Release", unused) && w.address("ReadLockScope::Acquire", unused) && w.build(build);
}
bool snapshot_ready(Script& s, bool need_stat, const char* default_refusal, std::string& reason) {
    const bool has_fn = need_stat ? (s.owner.requirements.snapshot_stat != nullptr)
                                  : (s.owner.requirements.snapshot_world != nullptr);
    if (!s.owner.limits.snapshot_provider || !has_fn) {
        reason = default_refusal;
        return false;
    }
    if (std::this_thread::get_id() != s.owner.game_thread) {
        reason = "snapshot reads require the game thread";
        return false;
    }
    if (!s.owner.world_ready.load(std::memory_order_acquire)) {
        reason = "world is not ready";
        return false;
    }
    if (s.owner.requirements.install_snapshot && !s.owner.snapshot_hook_ready) {
        reason = s.owner.snapshot_hook_error.empty() ? "snapshot provider not installed" : s.owner.snapshot_hook_error;
        return false;
    }
    return true;
}
// Lua observations alone select the input actor. Keep services and command
// preflight on their own native owner. Never retry a failed focus read as primary.
bool lua_view(Script& s, uint32_t limit, bool env, WorldSnapshot& snap, std::string& reason) {
    auto& r = s.owner.requirements;
    if (r.snapshot_lua_world) return r.snapshot_lua_world(r.user, limit, env, snap, reason);
    auto fn = !env && r.snapshot_world_actors ? r.snapshot_world_actors : r.snapshot_world;
    return fn && fn(r.user, limit, snap, reason);
}
int game_actors(lua_State* L) {
    const double max = lua_isnoneornil(L, 1) ? 64 : lua_type(L, 1) == LUA_TNUMBER ? lua_tonumber(L, 1) : -1;
    if (!std::isfinite(max) || max < 1 || max > 256 || max != std::floor(max))
        return failure(L, "max must be an integer from 1 through 256");
    auto& s = script(L);
    Walk w(s);
    if (!actor_scopes(w)) return w.result(L, 0);
    std::string reason;
    if (!snapshot_ready(s, false, "actor enumeration requires native ownership and read locks; bounded acquisition, FRAME lock phase and the complete alive predicate are not verified", reason))
        return failure(L, reason.c_str());
    WorldSnapshot snap;
    bool got_world = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        got_world = lua_view(s, static_cast<uint32_t>(max), false, snap, reason);
    }
    if (!got_world)
        return failure(L, reason.c_str());
    if (static_cast<double>(snap.sequence) > exact_integer)
        return failure(L, "snapshot sequence exceeds exact numeric range");
    bool have_ctrl_pos = false;
    double ctrl_pos[3]{};
    for (const auto& a : snap.actors) {
        if ((a.controlled || (snap.controlled && a.address == snap.controlled)) && a.has_position) {
            ctrl_pos[0] = a.position[0];
            ctrl_pos[1] = a.position[1];
            ctrl_pos[2] = a.position[2];
            have_ctrl_pos = true;
            break;
        }
    }
    lua_createtable(L, static_cast<int>(snap.actors.size()), 3);
    int pushed = 0;
    auto push_actor_row = [&](const SnapshotActor& a, const double* explicit_dist) {
        if (!a.address || a.address > static_cast<std::uintptr_t>(exact_integer)) return;
        lua_createtable(L, 0, 12);
        number_field(L, "actor", static_cast<double>(a.address));
        number_field(L, "key", static_cast<double>(a.key));
        lua_pushboolean(L, a.controlled ? 1 : 0); lua_setfield(L, -2, "controlled");
        const char* kind_str = a.kind == 1 ? "normal" : (a.kind == 2 ? "child" : "other");
        lua_pushstring(L, kind_str); lua_setfield(L, -2, "kind");
        if (a.has_dead) { lua_pushboolean(L, a.dead ? 1 : 0); lua_setfield(L, -2, "dead"); }
        if (a.has_position) {
            number_field(L, "x", a.position[0]);
            number_field(L, "y", a.position[1]);
            number_field(L, "z", a.position[2]);
            if (explicit_dist) {
                number_field(L, "distance", *explicit_dist);
            } else if (have_ctrl_pos) {
                const double dx = a.position[0] - ctrl_pos[0];
                const double dy = a.position[1] - ctrl_pos[1];
                const double dz = a.position[2] - ctrl_pos[2];
                number_field(L, "distance", std::sqrt(dx * dx + dy * dy + dz * dz));
            }
        }
        if (a.has_yaw) number_field(L, "yaw_deg", a.yaw_deg);
        if (a.has_character_row) number_field(L, "character_row", static_cast<double>(a.character_row));
        if (a.has_character_name && !a.character_name.empty()) {
            lua_pushlstring(L, a.character_name.data(), a.character_name.size());
            lua_setfield(L, -2, "character_name");
        }
        if (a.has_display_name && !a.display_name.empty()) {
            lua_pushlstring(L, a.display_name.data(), a.display_name.size());
            lua_setfield(L, -2, "display_name");
        }
        if (a.has_faction) number_field(L, "faction", static_cast<double>(a.faction));
        lua_rawseti(L, -2, ++pushed);
    };
    for (const auto& a : snap.actors) push_actor_row(a, nullptr);
    if (s.manifest.lua_api >= 10) number_field(L, "age_ms", static_cast<double>(snap.age_ms));
    number_field(L, "total", static_cast<double>(snap.total_count));
    lua_pushboolean(L, snap.truncated ? 1 : 0); lua_setfield(L, -2, "truncated");
    number_field(L, "sequence", static_cast<double>(snap.sequence));
    return 1;
}
int actors_nearby(lua_State* L) {
    double radius = 50.0;
    if (!lua_isnoneornil(L, 1)) {
        if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, "radius must be a finite number from 0.5 through 500.0");
        radius = lua_tonumber(L, 1);
        if (!std::isfinite(radius) || radius < 0.5 || radius > 500.0)
            return failure(L, "radius must be a finite number from 0.5 through 500.0");
    }
    double limit_d = 16.0;
    if (!lua_isnoneornil(L, 2)) {
        if (lua_type(L, 2) != LUA_TNUMBER) return failure(L, "limit must be an integer from 1 through 64");
        limit_d = lua_tonumber(L, 2);
        if (!std::isfinite(limit_d) || limit_d < 1.0 || limit_d > 64.0 || limit_d != std::floor(limit_d))
            return failure(L, "limit must be an integer from 1 through 64");
    }
    const auto limit = static_cast<std::size_t>(limit_d);
    auto& s = script(L);
    Walk w(s);
    if (!actor_scopes(w)) return w.result(L, 0);
    std::string reason;
    if (!snapshot_ready(s, false, "actor enumeration requires native ownership and read locks", reason))
        return failure(L, reason.c_str());
    WorldSnapshot snap;
    bool got_world = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        got_world = lua_view(s, 256, false, snap, reason);
    }
    if (!got_world)
        return failure(L, reason.c_str());
    bool have_ctrl_pos = false;
    double ctrl_pos[3]{};
    for (const auto& a : snap.actors) {
        if ((a.controlled || (snap.controlled && a.address == snap.controlled)) && a.has_position) {
            ctrl_pos[0] = a.position[0];
            ctrl_pos[1] = a.position[1];
            ctrl_pos[2] = a.position[2];
            have_ctrl_pos = true;
            break;
        }
    }
    if (!have_ctrl_pos) return failure(L, "controlled actor position unavailable");
    struct NearItem { const SnapshotActor* actor; double dist; };
    std::vector<NearItem> found;
    const double r2 = radius * radius;
    for (const auto& a : snap.actors) {
        if (!a.has_position || !a.address || a.address > static_cast<std::uintptr_t>(exact_integer)) continue;
        if (a.controlled || (snap.controlled && a.address == snap.controlled)) continue;
        const double dx = a.position[0] - ctrl_pos[0];
        const double dy = a.position[1] - ctrl_pos[1];
        const double dz = a.position[2] - ctrl_pos[2];
        const double d2 = dx * dx + dy * dy + dz * dz;
        if (d2 <= r2) found.push_back({&a, std::sqrt(d2)});
    }
    std::sort(found.begin(), found.end(), [](const NearItem& a, const NearItem& b) {
        if (a.dist != b.dist) return a.dist < b.dist;
        return a.actor->key < b.actor->key;
    });
    if (found.size() > limit) found.resize(limit);
    lua_createtable(L, static_cast<int>(found.size()), 2);
    int pushed = 0;
    for (const auto& item : found) {
        const auto& a = *item.actor;
        lua_createtable(L, 0, 12);
        number_field(L, "actor", static_cast<double>(a.address));
        number_field(L, "key", static_cast<double>(a.key));
        lua_pushboolean(L, 0); lua_setfield(L, -2, "controlled");
        const char* kind_str = a.kind == 1 ? "normal" : (a.kind == 2 ? "child" : "other");
        lua_pushstring(L, kind_str); lua_setfield(L, -2, "kind");
        if (a.has_dead) { lua_pushboolean(L, a.dead ? 1 : 0); lua_setfield(L, -2, "dead"); }
        number_field(L, "x", a.position[0]);
        number_field(L, "y", a.position[1]);
        number_field(L, "z", a.position[2]);
        number_field(L, "distance", item.dist);
        if (a.has_yaw) number_field(L, "yaw_deg", a.yaw_deg);
        if (a.has_character_row) number_field(L, "character_row", static_cast<double>(a.character_row));
        if (a.has_character_name && !a.character_name.empty()) {
            lua_pushlstring(L, a.character_name.data(), a.character_name.size());
            lua_setfield(L, -2, "character_name");
        }
        if (a.has_display_name && !a.display_name.empty()) {
            lua_pushlstring(L, a.display_name.data(), a.display_name.size());
            lua_setfield(L, -2, "display_name");
        }
        if (a.has_faction) number_field(L, "faction", static_cast<double>(a.faction));
        lua_rawseti(L, -2, ++pushed);
    }
    number_field(L, "sequence", static_cast<double>(snap.sequence));
    return 1;
}
int actors_screen_bounds(lua_State* L) {
    const double raw_key = lua_type(L, 1) == LUA_TNUMBER ? lua_tonumber(L, 1) : -1;
    if (!std::isfinite(raw_key) || raw_key < 1 || raw_key > UINT32_MAX || raw_key != std::floor(raw_key))
        return failure(L, "actor_key must be a nonzero unsigned 32-bit integer");
    double height_m = 1.8;
    if (!lua_isnoneornil(L, 2)) {
        if (lua_type(L, 2) != LUA_TNUMBER) return failure(L, "height_m must be a finite number from 0.2 through 10.0");
        height_m = lua_tonumber(L, 2);
        if (!std::isfinite(height_m) || height_m < 0.2 || height_m > 10.0)
            return failure(L, "height_m must be a finite number from 0.2 through 10.0");
    }
    auto& s = script(L);
    std::string reason;
    if (!snapshot_ready(s, false, "actor bounds require SnapshotProvider=1", reason))
        return failure(L, reason.c_str());
    WorldSnapshot snap;
    bool got_world = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        got_world = lua_view(s, 256, false, snap, reason);
    }
    if (!got_world)
        return failure(L, reason.c_str());
    const uint32_t target_key = static_cast<uint32_t>(raw_key);
    const SnapshotActor* match = nullptr;
    for (const auto& a : snap.actors) {
        if (a.key == target_key) { match = &a; break; }
    }
    if (!match || !match->has_position) return failure(L, "actor position unavailable in current snapshot");
    double fx = 0, fy = 0, fdepth = 0, hx = 0, hy = 0, hdepth = 0;
    bool fon = false, hon = false;
    if (!project_world_to_screen(s, match->position[0], match->position[1], match->position[2], fx, fy, fdepth, fon, reason) ||
        !project_world_to_screen(s, match->position[0], match->position[1] + height_m, match->position[2], hx, hy, hdepth, hon, reason))
        return failure(L, reason.c_str());
    if (fdepth <= 0.01 || hdepth <= 0.01) return failure(L, "actor is behind the camera");
    const double h = (std::max)(8.0, std::abs(fy - hy));
    const double w = (std::max)(6.0, h * 0.45);
    const double cx = (fx + hx) * 0.5;
    const double cy = (fy + hy) * 0.5;
    const double top_y = (std::min)(fy, hy);
    lua_createtable(L, 0, 11);
    number_field(L, "x", cx - w * 0.5);
    number_field(L, "y", top_y);
    number_field(L, "w", w);
    number_field(L, "h", h);
    number_field(L, "cx", cx);
    number_field(L, "cy", cy);
    number_field(L, "feet_x", fx);
    number_field(L, "feet_y", fy);
    number_field(L, "head_y", hy);
    number_field(L, "depth", fdepth);
    lua_pushboolean(L, (fon || hon) ? 1 : 0); lua_setfield(L, -2, "on_screen");
    return 1;
}
int actors_call(lua_State* L) { lua_remove(L, 1); return game_actors(L); }
int game_position(lua_State* L) {
    std::uintptr_t actor = 0;
    if (!exact_address(L, 1, actor)) return failure(L, "actor must be an exact positive integer address");
    auto& s = script(L);
    Walk w(s);
    if (!actor_scopes(w)) return w.result(L, 0);
    std::string reason;
    if (!snapshot_ready(s, false, "position requires native ownership and a relative-transform snapshot; bounded acquisition and FRAME lock phase are not verified", reason))
        return failure(L, reason.c_str());
    WorldSnapshot snap;
    bool got_world = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        got_world = lua_view(s, 256, false, snap, reason);
    }
    if (!got_world)
        return failure(L, reason.c_str());
    for (const auto& a : snap.actors) {
        if (a.address == actor) {
            if (!a.has_position) return failure(L, "actor position unavailable");
            lua_createtable(L, 0, a.has_yaw ? 4 : 3);
            number_field(L, "x", a.position[0]);
            number_field(L, "y", a.position[1]);
            number_field(L, "z", a.position[2]);
            if (a.has_yaw) number_field(L, "yaw_deg", a.yaw_deg);
            return 1;
        }
    }
    return failure(L, "actor is not in the current snapshot");
}
int stats_read(lua_State* L) {
    std::uintptr_t actor = 0; uint32_t id = 0;
    if (!exact_address(L, 1, actor)) return failure(L, "actor must be an exact positive integer address");
    if (!row_argument(L, 2, id)) return failure(L, "stat_id must be an integer from 0 through 65534");
    auto& s = script(L);
    Walk w(s);
    if (!actor_scopes(w)) return w.result(L, 0);
    std::string reason;
    if (!snapshot_ready(s, true, "stat snapshot requires native actor ownership and read locks; bounded acquisition, FRAME lock phase and non-loading current-value evaluation are not verified", reason))
        return failure(L, reason.c_str());
    StatSnapshot stat;
    bool got_stat = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        got_stat = s.owner.requirements.snapshot_stat(s.owner.requirements.user, actor, id, stat, reason);
    }
    if (!got_stat)
        return failure(L, reason.c_str());
    const auto fits_exact = [](int64_t v) {
        constexpr int64_t limit = 9007199254740991LL;
        return v >= -limit && v <= limit;
    };
    if (!(fits_exact(stat.current) && fits_exact(stat.stored) && fits_exact(stat.max) &&
          fits_exact(stat.base_max) && fits_exact(stat.override_max)))
        return failure(L, "stat value exceeds exact numeric range");
    lua_createtable(L, 0, 7);
    number_field(L, "stat_id", static_cast<double>(stat.stat_id));
    number_field(L, "current", static_cast<double>(stat.current));
    number_field(L, "stored", static_cast<double>(stat.stored));
    number_field(L, "max", static_cast<double>(stat.max));
    number_field(L, "base_max", static_cast<double>(stat.base_max));
    number_field(L, "override_max", static_cast<double>(stat.override_max));
    number_field(L, "remainder", static_cast<double>(stat.remainder));
    return 1;
}
int game_in_cutscene(lua_State* L) {
    auto& s = script(L);
    Walk w(s); std::uintptr_t unused = 0; uint32_t build = 0;
    // 334 up to 1.0.0.3850; from 1.0.0.3999 the stage-reference path ending in 6324 (cutscene_handle.hpp).
    const bool have_reader = w.optional_address("ClientActor::GetCutsceneHandle", unused) ||
        w.optional_address("ClientSequencerStageManager::GetCutsceneHandle", unused) ||
        w.address("ClientActor::GetCutsceneHandle", unused);
    if (!(have_reader && w.build(build))) return w.result(L, 0);
    std::string reason;
    if (!snapshot_ready(s, false, "cutscene handle requires a native read scope; bounded acquisition, dependent actor lifetime and FRAME lock phase are not verified", reason))
        return failure(L, reason.c_str());
    WorldSnapshot snap;
    bool got_world = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        got_world = lua_view(s, 1, true, snap, reason);
    }
    if (!got_world)
        return failure(L, reason.c_str());
    if (!snap.has_cutscene) return failure(L, "cutscene handle unavailable");
    lua_pushboolean(L, (snap.in_cutscene || s.owner.movie_depth.load(std::memory_order_relaxed) > 0) ? 1 : 0);
    return 1;
}
// Controlled-player state exposes only verified snapshot and BSX lifecycle flags:
// world_ready, in_movie, optional dead, optional in_cutscene, and optional in_battle
// when observed. Unverified flags remain absent.
int game_player_state(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "player_state takes no arguments");
    auto& s = script(L);
    std::string reason;
    if (!s.owner.limits.snapshot_provider || !s.owner.requirements.snapshot_world)
        return failure(L, "player state flags are not established for lock-free snapshots");
    Walk w(s); uint32_t build = 0;
    if (!w.build(build)) return w.result(L, 0);
    if (!snapshot_ready(s, false, "player state flags are not established for lock-free snapshots", reason))
        return failure(L, reason.c_str());
    WorldSnapshot snap;
    bool got_world = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        got_world = lua_view(s, 1, true, snap, reason);
    }
    if (!got_world)
        return failure(L, reason.c_str());
    lua_createtable(L, 0, 18);
    lua_pushboolean(L, 1); lua_setfield(L, -2, "world_ready");
    lua_pushboolean(L, s.owner.movie_depth.load(std::memory_order_relaxed) > 0 ? 1 : 0);
    lua_setfield(L, -2, "in_movie");
    if (snap.has_controlled_dead) {
        lua_pushboolean(L, snap.controlled_dead ? 1 : 0);
        lua_setfield(L, -2, "dead");
    }
    if (snap.has_cutscene) {
        lua_pushboolean(L, snap.in_cutscene ? 1 : 0);
        lua_setfield(L, -2, "in_cutscene");
    }
    PlayerStateSnapshot ps;
    if (snap.controlled_key) number_field(L, "key", static_cast<double>(snap.controlled_key));
    lua_pushboolean(L, snap.focus_split); lua_setfield(L, -2, "split");
    if (s.manifest.lua_api >= 5 && !snap.focus_split && s.owner.requirements.read_player_state) {
        std::string ps_err;
        Watchdog::HostPause pause(s.owner.watchdog);
        if (!s.owner.requirements.read_player_state(s.owner.requirements.user, ps, ps_err)) ps = {};
    }
    const bool has_battle = snap.has_in_battle || ps.has_in_battle || (!snap.focus_split && s.owner.has_battle.load(std::memory_order_relaxed));
    if (has_battle) {
        const bool val = snap.has_in_battle ? snap.in_battle
                       : ps.has_in_battle ? ps.in_battle
                       : s.owner.in_battle.load(std::memory_order_relaxed);
        lua_pushboolean(L, val ? 1 : 0);
        lua_setfield(L, -2, "in_battle");
    }
    if (snap.has_controlled_character_row)
        number_field(L, "character_row", static_cast<double>(snap.controlled_character_row));
    if (snap.has_controlled_character_name && !snap.controlled_character_name.empty()) {
        lua_pushlstring(L, snap.controlled_character_name.data(), snap.controlled_character_name.size());
        lua_setfield(L, -2, "character_name");
    }
    if (snap.has_controlled_display_name && !snap.controlled_display_name.empty()) {
        lua_pushlstring(L, snap.controlled_display_name.data(), snap.controlled_display_name.size());
        lua_setfield(L, -2, "display_name");
    }
    if (snap.has_controlled_faction)
        number_field(L, "faction", static_cast<double>(snap.controlled_faction));
    if (snap.has_in_safe_zone || ps.has_in_safe_zone) {
        lua_pushboolean(L, (snap.has_in_safe_zone ? snap.in_safe_zone : ps.in_safe_zone) ? 1 : 0);
        lua_setfield(L, -2, "in_safe_zone");
    }
    if (snap.has_in_town || ps.has_in_town) {
        lua_pushboolean(L, (snap.has_in_town ? snap.in_town : ps.in_town) ? 1 : 0);
        lua_setfield(L, -2, "in_town");
    }
    if (snap.has_weapon_out || ps.has_weapon_out) {
        lua_pushboolean(L, (snap.has_weapon_out ? snap.weapon_out : ps.weapon_out) ? 1 : 0);
        lua_setfield(L, -2, "weapon_out");
    }
    if (snap.has_in_cc_state || ps.has_in_cc_state) {
        lua_pushboolean(L, (snap.has_in_cc_state ? snap.in_cc_state : ps.in_cc_state) ? 1 : 0);
        lua_setfield(L, -2, "in_cc_state");
    }
    if (snap.has_weight_level || ps.has_weight_level) {
        number_field(L, "weight_level", static_cast<double>(snap.has_weight_level ? snap.weight_level : ps.weight_level));
    }
    if (snap.has_wanted_level || ps.has_wanted_level) {
        number_field(L, "wanted_level", static_cast<double>(snap.has_wanted_level ? snap.wanted_level : ps.wanted_level));
    }
    if (snap.has_weather_mask)
        number_field(L, "weather_mask", static_cast<double>(snap.weather_mask));
    if (snap.has_active_slot) {
        number_field(L, "active_slot_key", static_cast<double>(snap.active_slot_key));
        number_field(L, "active_slot_occurrence", static_cast<double>(snap.active_slot_occurrence));
    }
    if (s.manifest.lua_api >= 8 && s.owner.requirements.read_ui_state) {
        UiStateSnapshot ui{};
        std::string ui_err;
        bool got_ui = false;
        {
            Watchdog::HostPause pause(s.owner.watchdog);
            got_ui = s.owner.requirements.read_ui_state(s.owner.requirements.user, ui, ui_err) && ui.available;
        }
        if (got_ui) {
            lua_pushboolean(L, ui.world_map_open ? 1 : 0);
            lua_setfield(L, -2, "world_map_open");
            lua_pushboolean(L, ui.main_menu_open ? 1 : 0);
            lua_setfield(L, -2, "main_menu_open");
            lua_pushboolean(L, ui.menu_open ? 1 : 0);
            lua_setfield(L, -2, "menu_open");
            number_field(L, "menu_time_scale", static_cast<double>(ui.menu_time_scale));
        }
    }
    return 1;
}
// Dedicated read-only observation of the character currently controlled by the local user
// (ClientUserActor+ControlledActorOffset). Never falls back to the primary child actor or
// mixes identity and coordinates from separate reads.
int game_focused_player(lua_State* L) {
    if (lua_gettop(L) != 0) return failure(L, "focused_player takes no arguments");
    auto& s = script(L);
    if (!s.owner.limits.snapshot_provider || !s.owner.requirements.snapshot_focused_player)
        return failure(L, "focused_player requires SnapshotProvider=1");
    Walk w(s); uint32_t build = 0;
    if (!w.build(build)) return w.result(L, 0);
    if (std::this_thread::get_id() != s.owner.game_thread)
        return failure(L, "snapshot reads require the game thread");
    if (!s.owner.world_ready.load(std::memory_order_acquire))
        return failure(L, "world is not ready");
    if (s.owner.requirements.install_snapshot && !s.owner.snapshot_hook_ready) {
        const std::string& hook_err = s.owner.snapshot_hook_error;
        return failure(L, hook_err.empty() ? "snapshot provider not installed" : hook_err.c_str());
    }
    FocusedPlayerSnapshot fp;
    std::string reason;
    bool got_focused = false;
    {
        Watchdog::HostPause pause(s.owner.watchdog);
        got_focused = s.owner.requirements.snapshot_focused_player(s.owner.requirements.user, fp, reason);
    }
    if (!got_focused)
        return failure(L, reason.empty() ? "focused player unavailable" : reason.c_str());
    if (!fp.key || fp.key == UINT32_MAX)
        return failure(L, "focused character key unavailable");
    if (fp.kind != 1 && fp.kind != 2)
        return failure(L, "focused character class is not verified");
    if (!std::isfinite(fp.position[0]) || !std::isfinite(fp.position[1]) || !std::isfinite(fp.position[2]))
        return failure(L, "focused character position is non-finite");
    if (static_cast<double>(fp.sequence) > exact_integer)
        return failure(L, "snapshot sequence exceeds exact numeric range");
    const uint64_t world_gen = s.owner.world_generation.load(std::memory_order_acquire);
    char gen_buf[32]{};
    std::snprintf(gen_buf, sizeof gen_buf, "%llu", static_cast<unsigned long long>(world_gen));
    lua_createtable(L, 0, 9);
    number_field(L, "key", static_cast<double>(fp.key));
    number_field(L, "character_row", static_cast<double>(fp.character_row));
    if (fp.has_character_name && !fp.character_name.empty()) {
        lua_pushlstring(L, fp.character_name.data(), fp.character_name.size());
        lua_setfield(L, -2, "character_name");
    }
    if (fp.has_display_name && !fp.display_name.empty()) {
        lua_pushlstring(L, fp.display_name.data(), fp.display_name.size());
        lua_setfield(L, -2, "display_name");
    }
    lua_pushstring(L, fp.kind == 1 ? "normal" : "child");
    lua_setfield(L, -2, "kind");
    lua_pushboolean(L, fp.split ? 1 : 0);
    lua_setfield(L, -2, "split");
    number_field(L, "sequence", static_cast<double>(fp.sequence));
    lua_pushstring(L, gen_buf);
    lua_setfield(L, -2, "generation");
    lua_createtable(L, 0, (fp.has_yaw && std::isfinite(fp.yaw_deg)) ? 4 : 3);
    number_field(L, "x", fp.position[0]);
    number_field(L, "y", fp.position[1]);
    number_field(L, "z", fp.position[2]);
    if (fp.has_yaw && std::isfinite(fp.yaw_deg))
        number_field(L, "yaw_deg", fp.yaw_deg);
    lua_setfield(L, -2, "position");
    return 1;
}
