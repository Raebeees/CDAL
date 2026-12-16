// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "../src/settings.hpp"
#include <iostream>
#include <stdexcept>

#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while (false)
int main(int argc, char** argv) {
    try {
        CHECK(argc == 2);
        const auto root = std::filesystem::path(argv[1]);
        std::filesystem::create_directories(root / "plugins");
        std::filesystem::create_directories(root / "scripts/hello");
        const auto core = root / "bsx.ini";
        { std::ofstream f(core); f << "[BSX]\nDelai=5\nDelai=6\nDelay=-1\nCoSave=1oops\nSafeMode=1\nKeys=0\ninvalid\n"; }
        const auto doc = bsx::settings::read(core);
        CHECK(doc.warnings.size() == 4);
        CHECK(doc.warnings[0].find("Delai: unknown key; nearest valid key is [BSX] Delay") != std::string::npos);
        CHECK(doc.get("BSX", "Delay", 20) == 20);
        CHECK(doc.get("BSX", "CoSave", 0) == 0);
        CHECK(doc.get("BSX", "SafeMode", 0) == 1);
        CHECK(doc.get("BSX", "Keys", 1) == 0);
        { std::ofstream f(core, std::ios::binary);
          f << "\xFF\xFE";
          for (char c : std::string("; legacy file\n[BSX]\nKeys=0\nEarlySaveLoad=0\nSafeMode=1\n")) { f.put(c); f.put(0); } }
        const auto legacy = bsx::settings::read(core);
        CHECK(legacy.warnings.empty());
        CHECK(legacy.get("BSX", "Keys", 1) == 0 && legacy.get("BSX", "EarlySaveLoad", 1) == 0);
        CHECK(legacy.get("BSX", "SafeMode", 0) == 1);
        { std::ofstream f(core); f << "[BSX]\nKeys=0 ; off for now\nCoSave=1\t# preview\nDelay=30;no space\nWorldReady=1#x\n[BSX]\nKeys=1\nDelay=40\n"; }
        const auto commented = bsx::settings::read(core);
        CHECK(commented.get("BSX", "Keys", 1) == 0 && commented.get("BSX", "CoSave", 0) == 1);
        CHECK(commented.get("BSX", "Delay", 20) == 30 && commented.get("BSX", "WorldReady", 0) == 1);
        // Like GetPrivateProfileInt: the first occurrence wins, also across repeated [BSX] sections.
        CHECK(commented.warnings.size() == 2 && commented.warnings[0].find("first value kept") != std::string::npos);
        const auto lua = root / "plugins/BSX.Lua.dll.ini";
        { std::ofstream f(lua); f << "[Lua]\nTimeBudgetMS=4\nMaxScriptMemoryMB=65\n[Native]\nhelo=1\nhello=1\n[Native.SHA256]\nhello=bad\n"; }
        const auto l = bsx::settings::read(lua);
        CHECK(l.warnings.size() == 4);
        CHECK(l.warnings[2].find("[Native] hello") != std::string::npos);
        CHECK(l.get("Native", "hello", 0) == 1);
        CHECK(l.values.count({"Native.SHA256", "hello"}) == 0);
        { std::ofstream f(lua); f << "[Policies]\nprecipitation=1\n"; }
        const auto policies = bsx::settings::read(lua);
        CHECK(policies.warnings.empty() && policies.get("Policies", "precipitation", 0) == 1);
        const auto overlay = root / "plugins/BSX.Overlay.dll.ini";
        { std::ofstream f(overlay); f << "[Overlay]\nEnabled=1\nEnabled=true\nToggleKey=F13\nDefaultTab=Mods\nHdrPaperWhiteNits=250\nKeepVisible=1\nPinnedAlpha=65\n"; }
        const auto o = bsx::settings::read(overlay);
        CHECK(o.get("Overlay", "Enabled", 0) == 0);
        CHECK(o.get("Overlay", "KeepVisible", 0) == 1);
        CHECK(o.get("Overlay", "PinnedAlpha", 78) == 65);
        CHECK(o.warnings.size() == 2);
        CHECK(o.warnings[0].find("expected integer 0..1") != std::string::npos);
        { std::ofstream f(overlay); f << "[Overlay]\nDefaultTab=Bogus\nKeepVisible=2\nPinnedAlpha=10\nLanguage=BadCode\n"; }
        const auto o2 = bsx::settings::read(overlay);
        CHECK(o2.warnings.size() == 4);
        CHECK(o2.warnings[0].find("expected Mods, Status, Console, Log, All, or 0..4") != std::string::npos);
        CHECK(o2.warnings[1].find("expected integer 0..1") != std::string::npos);
        CHECK(o2.warnings[2].find("expected integer 20..100") != std::string::npos);
        CHECK(o2.warnings[3].find("expected auto or a game language code") != std::string::npos);
        { std::ofstream f(core); f << "[BSX]\nLanguage=spa-mx ; Mexican Spanish\nSplitActorWorldReady=1\nCoSaveTrace=1\n"; }
        const auto lang_ok = bsx::settings::read(core);
        CHECK(lang_ok.warnings.empty() && lang_ok.get_string("BSX", "Language", "auto") == "spa-mx");
        CHECK(lang_ok.get("BSX", "SplitActorWorldReady", 0) == 1 && lang_ok.get("BSX", "CoSaveTrace", 0) == 1);
        { std::ofstream f(core); f << "[BSX]\nLanguage=Bogus\nSplitActorWorldReady=2\nCoSaveTrace=yes\n"; }
        const auto lang_bad = bsx::settings::read(core);
        CHECK(lang_bad.warnings.size() == 3 && lang_bad.warnings[0].find("expected auto or a game language code") != std::string::npos);
        CHECK(lang_bad.get_string("BSX", "Language", "auto") == "auto");
        CHECK(lang_bad.get("BSX", "SplitActorWorldReady", 0) == 0 && lang_bad.get("BSX", "CoSaveTrace", 0) == 0);
        { std::ofstream f(overlay); f << "[Overlay]\nLanguage=JPN\n"; }
        const auto ov_lang = bsx::settings::read(overlay);
        CHECK(ov_lang.warnings.empty() && ov_lang.get_string("Overlay", "Language", "auto") == "JPN");
        std::cout << "PASS settings: nearest keys, ranges, approval keys, invalid opt-in fallback\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
