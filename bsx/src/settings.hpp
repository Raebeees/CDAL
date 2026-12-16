// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <algorithm>
#include <charconv>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace bsx::settings {
using Key = std::pair<std::string, std::string>;
using Values = std::map<Key, std::string>;
inline std::string trim(std::string s) {
    const auto a = s.find_first_not_of(" \t\r\n");
    return a == s.npos ? "" : s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}
inline std::string lower(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
inline bool integer(const std::string& s, int32_t& n) {
    if (s.empty()) return false;
    const char* first = s.data(); const char* last = first + s.size();
    if (*first == '+' && (++first == last || *first < '0' || *first > '9')) return false;
    const auto r = std::from_chars(first, last, n);
    return r.ec == std::errc{} && r.ptr == last;
}
// GetPrivateProfileIntW accepted BOM-marked UTF-16LE bsx.ini files. Preserve
// that core-file contract while plugin INIs keep their existing UTF-8 format.
inline bool core_utf16(std::string& bytes) {
    if (bytes.compare(0, 2, "\xFF\xFE") != 0) return true;
    if (bytes.size() % 2) return false;
    std::string result;
    const auto unit = [&](std::size_t i) {
        return static_cast<unsigned char>(bytes[i]) | (unsigned(static_cast<unsigned char>(bytes[i + 1])) << 8);
    };
    for (std::size_t i = 2; i < bytes.size(); i += 2) {
        auto c = unit(i);
        if (c >= 0xd800 && c <= 0xdbff) {
            if (i + 3 >= bytes.size()) return false;
            const auto low = unit(i + 2);
            if (low < 0xdc00 || low > 0xdfff) return false;
            c = 0x10000 + ((c - 0xd800) << 10) + low - 0xdc00; i += 2;
        } else if (c >= 0xdc00 && c <= 0xdfff) return false;
        if (c < 0x80) result += static_cast<char>(c);
        else {
            if (c >= 0x10000) {
                result += static_cast<char>(0xf0 | (c >> 18));
                result += static_cast<char>(0x80 | ((c >> 12) & 63));
            } else if (c >= 0x800) result += static_cast<char>(0xe0 | (c >> 12));
            else result += static_cast<char>(0xc0 | (c >> 6));
            if (c >= 0x800) result += static_cast<char>(0x80 | ((c >> 6) & 63));
            result += static_cast<char>(0x80 | (c & 63));
        }
    }
    bytes = std::move(result); return true;
}
inline std::size_t distance(std::string a, std::string b) {
    a = lower(a); b = lower(b);
    std::vector<std::size_t> row(b.size() + 1);
    for (std::size_t j = 0; j <= b.size(); ++j) row[j] = j;
    for (std::size_t i = 0; i < a.size(); ++i) {
        auto diagonal = row[0]; row[0] = i + 1;
        for (std::size_t j = 0; j < b.size(); ++j) {
            const auto old = row[j + 1];
            row[j + 1] = (std::min)({row[j] + 1, old + 1, diagonal + (a[i] != b[j])});
            diagonal = old;
        }
    }
    return row.back();
}
inline std::string nearest(const std::string& key, const std::vector<std::string>& names) {
    std::string result; std::size_t best = SIZE_MAX;
    for (const auto& name : names) {
        const auto d = distance(key, name);
        if (d < best) { best = d; result = name; }
    }
    return result;
}
inline bool valid_language(const std::string& value) {
    const auto v = lower(value);
    if (v == "auto") return true;
    static constexpr const char* kCodes[] = {
        "eng", "ger", "fre", "spa-es", "spa-mx", "ita", "pol", "por-br",
        "rus", "tur", "jpn", "kor", "zho-cn", "zho-tw", "ara"
    };
    for (const auto* code : kCodes) if (v == code) return true;
    return false;
}
struct Rule { std::string section, key; int32_t low = 0, high = 1, fallback = 0; std::string kind; };
inline std::vector<Rule> schema(const std::string& file) {
    if (lower(file) == "bsx.ini") return {
        {"BSX", "Delay", 0, 3600, 20, ""}, {"BSX", "SafeMode", 0, 1, 0, ""}, {"BSX", "Keys", 0, 1, 1, ""}, {"BSX", "Gamepad", 0, 1, 0, ""},
        {"BSX", "EarlySaveLoad", 0, 1, 1, ""}, {"BSX", "EarlySaveLoaded", 0, 1, 1, ""},
        {"BSX", "CompletionTrace", 0, 1, 0, ""}, {"BSX", "StatChange", 0, 1, 1, ""}, {"BSX", "StatChangePlayerOnly", 0, 1, 0, ""},
        {"BSX", "CombatEvents", 0, 1, 1, ""}, {"BSX", "WorldReady", 0, 1, 1, ""}, {"BSX", "SplitActorWorldReady", 0, 1, 0, ""},
        {"BSX", "CoSave", 0, 1, 0, ""}, {"BSX", "CoSaveTrace", 0, 1, 0, ""}, {"BSX", "UncheckedBuild", 0, 1, 0, ""},
        {"BSX", "Language", 0, 0, 0, "language"}};
    if (lower(file) == "bsx.lua.dll.ini") return {
        {"Lua", "TimeBudgetMs", 1, 2000, 50, ""}, {"Lua", "MaxScriptMemoryMB", 1, 64, 64, ""},
        {"Lua", "HotReload", 0, 1, 1, ""}, {"Lua", "SnapshotProvider", 0, 1, 0, ""}, {"Lua", "ServerCommands", 0, 1, 0, ""}, {"Lua", "DevMode", 0, 1, 0, ""}, {"Console", "Changes", 0, 1, 0, ""},
        {"Policies", "precipitation", 0, 1, 0, ""}};
    if (lower(file) == "bsx.overlay.dll.ini") return {
        {"Overlay", "Enabled", 0, 1, 0, ""}, {"Overlay", "Debug", 0, 1, 0, ""}, {"Overlay", "StartOpen", 0, 1, 0, ""},
        {"Overlay", "DefaultTab", 0, 0, 0, "tab"},
        {"Overlay", "LogLines", 1, 1000, 200, ""}, {"Overlay", "HdrPaperWhiteNits", 80, 1000, 200, ""},
        {"Overlay", "KeepVisible", 0, 1, 0, ""}, {"Overlay", "PinnedAlpha", 20, 100, 78, ""},
        {"Overlay", "ToggleKey", 0, 0, 0, "key"}, {"Overlay", "Language", 0, 0, 0, "language"}};
    return {};
}
struct Document {
    Values values;
    std::vector<std::string> warnings;
    int32_t get(const std::string& section, const std::string& key, int32_t fallback) const {
        const auto it = values.find({section, key}); int32_t n;
        return it != values.end() && integer(it->second, n) ? n : fallback;
    }
    std::string get_string(const std::string& section, const std::string& key, const std::string& fallback = "") const {
        const auto it = values.find({section, key});
        return it != values.end() ? it->second : fallback;
    }
};
inline Document read(const std::filesystem::path& path) {
    Document out;
    const auto file = path.filename().u8string();
    const bool core = lower(file) == "bsx.ini", lua = lower(file) == "bsx.lua.dll.ini";
    auto rules = schema(file);
    if (lua) {
        std::error_code ec;
        for (std::filesystem::directory_iterator it(path.parent_path().parent_path() / "scripts", ec), end;
             !ec && it != end && rules.size() < 4100; it.increment(ec)) {
            if (!it->is_directory(ec)) continue;
            const auto folder = it->path().filename().u8string();
            for (const auto* tier : {"Changes", "Native"}) {
                rules.push_back({tier, folder});
                rules.push_back({std::string(tier) + ".SHA256", folder, 0, 0, 0, "hash"});
            }
        }
    }
    const auto warning = [&](std::size_t line, const std::string& message) {
        out.warnings.push_back(file + ":" + std::to_string(line) + ": " + message);
    };
    std::error_code ec;
    if (!std::filesystem::exists(path, ec) && !ec) return out;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec || size > 65536) { warning(1, "expected a readable INI of at most 65536 bytes; defaults used"); return out; }
    std::ifstream f(path, std::ios::binary);
    if (!f) { warning(1, "cannot read INI; defaults used"); return out; }
    std::string bytes(static_cast<std::size_t>(size), '\0');
    if (!f.read(bytes.data(), static_cast<std::streamsize>(bytes.size()))) {
        warning(1, "cannot read complete INI; defaults used"); return out;
    }
    if (core && !core_utf16(bytes)) {
        warning(1, "invalid UTF-16LE INI; SafeMode enabled");
        out.values[{"BSX", "SafeMode"}] = "1"; return out;
    }
    std::istringstream lines(bytes);
    std::string line, section;
    std::size_t number = 0;
    std::set<Key> warned, seen;
    while (std::getline(lines, line)) {
        ++number;
        if (number == 1 && line.compare(0, 3, "\xEF\xBB\xBF") == 0) line.erase(0, 3);
        line = trim(line);
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[') {
            if (line.back() != ']' || line.size() < 3 || line.size() > 258) {
                warning(number, "expected [section]; following keys ignored"); section = "<invalid>";
            } else section = trim(line.substr(1, line.size() - 2));
            continue;
        }
        const auto split = line.find('=');
        const auto key = trim(line.substr(0, split));
        if (split == line.npos || key.empty() || key.size() > 256 || line.find('\0') != line.npos) {
            warning(number, "expected key=value (key at most 256 bytes)"); continue;
        }
        const Key input{section, key};
        const auto warn = [&](const std::string& message) {
            if (warned.insert(input).second) warning(number, "[" + section + "] " + key + ": " + message);
        };
        auto value = trim(line.substr(split + 1));
        // GetPrivateProfileInt read only the leading value, so "Keys=0 ; off" and
        // "Keys=0;off" both meant 0. Every bsx.ini value is an integer or language
        // code: cut at the first ';' or '#'.
        if (core) value = trim(value.substr(0, value.find_first_of(";#")));
        const auto rule = std::find_if(rules.begin(), rules.end(), [&](const Rule& r) {
            return core ? lower(r.section) == lower(section) && lower(r.key) == lower(key)
                        : r.section == section && r.key == key;
        });
        if (!rules.empty() && rule == rules.end()) {
            std::vector<std::string> candidates;
            for (const auto& r : rules) candidates.push_back("[" + r.section + "] " + r.key);
            warn("unknown key; nearest valid key is " + nearest("[" + section + "] " + key, candidates));
            continue;
        }
        const Key canonical = rule != rules.end() ? Key{rule->section, rule->key} : input;
        // Windows reads the first occurrence of a bsx.ini key; keep that.
        if (core && !seen.insert(canonical).second) { warn("duplicate key; first value kept"); continue; }
        const bool duplicate = out.values.count(canonical) != 0;
        out.values.erase(canonical); // an invalid final value must not retain an earlier opt-in
        if (rule != rules.end()) {
            int32_t n = 0; std::string expected;
            if (rule->kind == "hash") {
                if (value.size() != 64 || value.find_first_not_of("0123456789abcdef") != value.npos)
                    expected = "64 lowercase hexadecimal SHA-256 characters";
            } else if (rule->kind == "tab") {
                const auto v = lower(value);
                if (v != "all" && v != "mods" && v != "status" && v != "console" && v != "log" &&
                    v != "0" && v != "1" && v != "2" && v != "3" && v != "4")
                    expected = "Mods, Status, Console, Log, All, or 0..4";
            } else if (rule->kind == "key") {
                if (value != "Insert" && !(value.size() >= 2 && value[0] == 'F' &&
                    integer(value.substr(1), n) && n >= 1 && n <= 12 && value == "F" + std::to_string(n)))
                    expected = "F1..F12 or Insert";
            } else if (rule->kind == "language") {
                if (!valid_language(value))
                    expected = "auto or a game language code (ENG, GER, FRE, SPA-ES, SPA-MX, ITA, POL, POR-BR, RUS, TUR, JPN, KOR, ZHO-CN, ZHO-TW, ARA)";
            } else if (!integer(value, n) || n < rule->low || n > rule->high)
                expected = "integer " + std::to_string(rule->low) + ".." + std::to_string(rule->high);
            if (!expected.empty()) { warn("expected " + expected + "; default used"); continue; }
        }
        if (duplicate) warn("duplicate key; last value wins");
        out.values[canonical] = value;
    }
    return out;
}
} // namespace bsx::settings
