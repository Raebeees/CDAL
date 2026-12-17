// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "manifest.hpp"
#include "filesystem.hpp"
#include "../src/settings.hpp"
#include <windows.h>
#include <charconv>
#include <set>
#include <stdexcept>

namespace bsx::lua {
namespace {
// Deliberately small schema parser, not a general JSON dependency. No recursion,
// duplicate keys, unknown fields, trailing input, lossy numbers or coerced types.
class Parser {
    static constexpr int max_api = 10;
    std::string_view text;
    std::size_t pos = 0;
    std::string field, expected = "JSON object";
    [[noreturn]] void bad(const std::string& detail = {}) const {
        const auto line = 1 + std::count(text.begin(), text.begin() + pos, '\n');
        throw std::runtime_error("invalid script.json:" + std::to_string(line) +
            (field.empty() ? "" : " key '" + field + "'") + ": " +
            (detail.empty() ? "expected " + expected : detail));
    }
    void space() { while (pos < text.size() && (text[pos] == ' ' || text[pos] == '\n' || text[pos] == '\r' || text[pos] == '\t')) ++pos; }
    bool take(char c) { space(); if (pos < text.size() && text[pos] == c) { ++pos; return true; } return false; }
    void expect(char c) { if (!take(c)) bad(); }
    unsigned hex4() {
        unsigned n = 0;
        for (int i = 0; i < 4; ++i) {
            if (pos == text.size()) bad();
            char c = text[pos++];
            unsigned digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 16;
            if (digit == 16) bad();
            n = n * 16 + digit;
        }
        return n;
    }
    std::string string() {
        expect('"');
        std::string s;
        bool closed = false;
        while (pos < text.size()) {
            unsigned char c = text[pos++];
            if (c == '"') { closed = true; break; }
            if (c < 32 || c == 127) bad();
            if (c == '\\') {
                if (pos == text.size()) bad();
                c = text[pos++];
                switch (c) {
                case '"': case '\\': case '/': s += static_cast<char>(c); break;
                case 'u': {
                    auto u = hex4();
                    if (u >= 0xd800 && u <= 0xdbff) {
                        if (text.substr(pos, 2) != "\\u") bad();
                        pos += 2;
                        const auto low = hex4();
                        if (low < 0xdc00 || low > 0xdfff) bad();
                        u = 0x10000 + ((u - 0xd800) << 10) + (low - 0xdc00);
                    } else if (u >= 0xdc00 && u <= 0xdfff) bad();
                    if (u < 32 || u == 127) bad();
                    if (u < 128) s += static_cast<char>(u);
                    else if (u < 2048) { s += static_cast<char>(0xc0 | (u >> 6)); s += static_cast<char>(0x80 | (u & 63)); }
                    else if (u < 65536) { s += static_cast<char>(0xe0 | (u >> 12)); s += static_cast<char>(0x80 | ((u >> 6) & 63)); s += static_cast<char>(0x80 | (u & 63)); }
                    else { s += static_cast<char>(0xf0 | (u >> 18)); s += static_cast<char>(0x80 | ((u >> 12) & 63)); s += static_cast<char>(0x80 | ((u >> 6) & 63)); s += static_cast<char>(0x80 | (u & 63)); }
                    break;
                }
                default: bad(); // Control escapes are not valid manifest identifiers.
                }
            } else s += static_cast<char>(c);
            if (s.size() > 256) bad();
        }
        if (!closed || s.empty() || !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()), nullptr, 0)) bad();
        return s;
    }
    std::vector<std::string> array() {
        expect('[');
        std::vector<std::string> out;
        std::set<std::string> seen;
        if (take(']')) return out;
        do {
            auto value = string();
            if (out.size() == 128 || !seen.insert(value).second) bad();
            out.push_back(std::move(value));
        } while (take(','));
        expect(']');
        return out;
    }
public:
    explicit Parser(std::string_view t) : text(t) {}
    Manifest parse() {
        if (text.size() > 65536) bad();
        Manifest m;
        std::set<std::string> keys;
        expect('{');
        if (!take('}')) {
            do {
                field.clear(); expected = "JSON field name string";
                auto key = string();
                field = key;
                if (!keys.insert(key).second) bad("duplicate key");
                expect(':');
                expected = "nonempty UTF-8 string, at most 256 bytes, no control characters";
                if (key == "needs_ids" || key == "needs_plugins" || key == "packs" || key == "uses" || key == "requires")
                    expected = "array of at most 128 unique nonempty UTF-8 strings (256 bytes each)";
                if (key == "lua_api") expected = "integer 1.." + std::to_string(max_api);
                if (key == "changes" || key == "native" || key == "data_only") expected = "boolean true or false";
                if (key == "name") m.name = string();
                else if (key == "version") m.version = string();
                else if (key == "author") string();
                else if (key == "needs_ids") m.ids = array();
                else if (key == "needs_plugins") m.plugins = array();
                else if (key == "packs") m.packs = array();
                else if (key == "uses") m.uses = array();
                else if (key == "requires") m.requires = array();
                else if (key == "lua_api") {
                    space();
                    // Diagnose a future version only for a complete positive JSON integer.
                    if (pos == text.size() || text[pos] < '1' || text[pos] > '9') bad();
                    const auto [end, error] = std::from_chars(text.data() + pos, text.data() + text.size(), m.lua_api);
                    if (error != std::errc{}) bad();
                    pos = static_cast<std::size_t>(end - text.data());
                    space();
                    if (pos == text.size() || (text[pos] != ',' && text[pos] != '}')) bad();
                    if (m.lua_api > max_api)
                        bad("script needs Lua API " + std::to_string(m.lua_api) +
                            ", this BSX.Lua.dll supports 1.." + std::to_string(max_api) +
                            ". Check the installed Lua host and script versions.");
                }
                else if (key == "changes") {
                    space();
                    if (text.substr(pos, 4) == "true") { m.changes = true; pos += 4; }
                    else if (text.substr(pos, 5) == "false") { pos += 5; }
                    else bad();
                }
                else if (key == "native") {
                    space();
                    if (text.substr(pos, 4) == "true") { m.native = true; pos += 4; }
                    else if (text.substr(pos, 5) == "false") { pos += 5; }
                    else bad();
                } else if (key == "data_only") {
                    space();
                    if (text.substr(pos, 4) == "true") { m.data_only = true; pos += 4; }
                    else if (text.substr(pos, 5) == "false") { pos += 5; }
                    else bad();
                } else bad("unknown key; nearest valid key is '" + settings::nearest(key,
                    {"name", "version", "author", "needs_ids", "needs_plugins", "packs", "lua_api", "uses", "requires", "changes", "native", "data_only"}) + "'");
            } while (take(','));
            expect('}');
        }
        space();
        if (pos != text.size()) bad("unexpected trailing input");
        if (m.name.empty() || m.version.empty()) bad("name and version are required nonempty strings");
        if (m.changes && m.lua_api < 3) throw std::runtime_error("changes requires lua_api 3");
        if (m.native && m.lua_api < 3) throw std::runtime_error("native requires lua_api 3");
        if (!m.uses.empty() && m.lua_api < 4) throw std::runtime_error("uses requires lua_api 4");
        if (!m.requires.empty() && m.lua_api < 4) throw std::runtime_error("requires requires lua_api 4");
        if (m.data_only && m.lua_api < 4) throw std::runtime_error("data_only requires lua_api 4");
        if (m.data_only && !m.changes) throw std::runtime_error("data_only requires changes=true");
        if (m.uses.size() > 32) throw std::runtime_error("uses allows at most 32 capabilities");
        for (const auto& p : m.packs) if (!safe_relative_path(p)) bad();
        for (const auto& dep : m.requires) {
            if (dep.empty() || dep.find('/') != dep.npos || dep.find('\\') != dep.npos || !safe_relative_path(dep))
                throw std::runtime_error("requires: expected script folder names without slashes");
        }
        if (!m.uses.empty()) {
            struct Cap { const char* name; const char* const* ids; std::size_t count; bool needs_changes; };
            static constexpr const char* kPlayer[] = {
                "WorldSystem::sInstance", "WorldSystem::ActorManager", "ClientActorManager::ControlledActor",
                "Actor::Components", "ActorComponents::Status", "CommonStatusActorComponent::StatContainer",
                "ActorComponents::Equipment", "pa::ClientEquipSlotActorComponent::vftable"
            };
            static constexpr const char* kSnapshots[] = {
                "ClientActorManager::FindActorScope", "ClientActorScope::Release",
                "ReadLockScope::Acquire", "ClientActor::GetCutsceneHandle"
            };
            static constexpr const char* kPositions[] = {
                "WorldSystem::sInstance", "WorldSystem::ActorManager", "ClientActorManager::ControlledActor",
                "pa::ClientActorManager::vftable", "pa::ClientChildOnlyInGameActor::vftable",
                "Actor::Components", "ActorComponents::TransformSync",
                "pa::ClientTransformSyncActorComponent::vftable",
                "CommonTransformSyncActorComponent::TransformSnapshot",
                "ClientTransformSyncActorComponent::Owner", "TransformSnapshot::RelativeFrame",
                "ViewRenderer::sInstance", "ViewRenderer::CameraPosition", "ViewRenderer::ActiveCameraReference"
            };
            static constexpr const char* kInventory[] = {
                "WorldSystem::sInstance", "WorldSystem::ActorManager", "ClientActorManager::ControlledActor",
                "pa::ClientActorManager::vftable", "pa::ClientNormalInGameActor::vftable",
                "pa::ClientChildOnlyInGameActor::vftable", "Actor::Key",
                "Actor::Components", "ActorComponents::Equipment", "pa::ClientEquipSlotActorComponent::vftable",
                "CommonEquipSlotActorComponent::StorageOffset", "EquipmentSlotRecord::Stride",
                "EquipmentSlotRecord::SlotTag",
                "ActorComponents::Inventory", "pa::ClientInventoryActorComponent::vftable",
                "InventoryHolder::Buckets", "InventoryHolder::BucketCount", "InventoryBucket::SlotCount",
                "InventoryBucket::Tag", "InventoryItem::Stride", "InventoryItem::Row",
                "InventoryItem::Amount", "InventoryItem::ItemNo",
                "Inventory::GetHolder", "Inventory::GetItem", "Inventory::GetBucketForItemRow",
                "ClientRequest::SendPacket", "ClientRequest::UseItemPacketKind",
                "UsableItem::Construct", "UsableItem::Copy", "UsableItem::Destroy", "UsableItem::Use"
            };
            static constexpr const char* kDefinitions[] = {
                "ItemInfoManager::sInstance", "pa::ItemInfoManager::vftable", "ItemInfoManager::sEmptyRow",
                "StatusInfo::sTable", "DefinitionTable::Capacity", "DefinitionTable::CachedRows",
                "DefinitionRow::Key", "DefinitionRow::InternalName",
                "Localization::sTextPoolManager",
                "ItemInfo::MaxStackCount", "ItemInfo::MaxDurability",
                "ItemInfo::CategoryRow", "ItemInfo::DisplayName", "ItemInfo::ItemType"
            };
            static constexpr const char* kWorld[] = {
                "FieldTime::sClientTime", "WorldSystem::sInstance", "WorldSystem::RenderManager",
                "RenderManager::WeatherState", "WeatherState::Resource", "WeatherResource::Climate",
                "Climate::RainBase", "Climate::SnowBase",
                "Climate::DustTermA", "Climate::DustTermB",
                "Weather::GetRainIntensity", "Weather::GetSnowIntensity"
            };
            static constexpr Cap kCaps[] = {
                {"player", kPlayer, std::size(kPlayer), false},
                {"snapshots", kSnapshots, std::size(kSnapshots), false},
                {"positions", kPositions, std::size(kPositions), false},
                {"inventory", kInventory, std::size(kInventory), false},
                {"definitions", kDefinitions, std::size(kDefinitions), false},
                {"world", kWorld, std::size(kWorld), false},
                {"bus", nullptr, 0, false},
                {"ui", nullptr, 0, false},
                {"hud", nullptr, 0, false},
                {"blood", nullptr, 0, false},
                {"physics", nullptr, 0, false},
                {"combat", nullptr, 0, false},
                {"camera", nullptr, 0, false},
                {"photo", nullptr, 0, false},
                {"server_stats", nullptr, 0, true},
                {"server_commands", nullptr, 0, true},
            };
            std::set<std::string> seen_ids(m.ids.begin(), m.ids.end());
            for (const auto& u : m.uses) {
                const Cap* match = nullptr;
                for (const auto& c : kCaps) {
                    if (u == c.name) { match = &c; break; }
                }
                if (!match) {
                    throw std::runtime_error("unknown uses capability '" + u + "'; nearest valid capability is '" +
                        settings::nearest(u, {"player", "snapshots", "positions", "inventory", "definitions", "world", "bus", "ui", "hud", "blood", "physics", "combat", "camera", "photo", "server_stats", "server_commands"}) + "'");
                }
                if (match->needs_changes && !m.changes)
                    throw std::runtime_error("uses '" + u + "' requires changes: true");
                for (std::size_t i = 0; i < match->count; ++i) {
                    if (seen_ids.insert(match->ids[i]).second)
                        m.ids.emplace_back(match->ids[i]);
                }
            }
        }
        return m;
    }
};
}
Manifest parse_manifest(std::string_view text) { return Parser(text).parse(); }
} // namespace bsx::lua
