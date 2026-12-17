// Core tests. Run with the fixture folder written by `python -m cdal_tools fixture <dir>`.
#include <cdal/cdal.hpp>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <map>
#include <sstream>
#include <system_error>

static int g_failures = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::fprintf(stderr, "%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #cond); \
            ++g_failures;                                                    \
        }                                                                    \
    } while (0)

namespace fs = std::filesystem;

static std::vector<std::uint8_t> read_all(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

// Atomically reserve a directory for this invocation, even when other core tests run at the same time.
static fs::path make_report_directory() {
    const auto temp = fs::temp_directory_path();
    for (std::uint64_t i = 0;; ++i) {
        const auto dir = temp / ("cdal-core-reports-" + std::to_string(i));
        std::error_code ec;
        if (fs::create_directory(dir, ec)) return dir;
        if (ec && ec != std::errc::file_exists) throw fs::filesystem_error("cannot create report directory", dir, ec);
    }
}

static void test_pattern() {
    std::string err;
    CHECK(!cdal::Pattern::parse("?? ??", &err));
    CHECK(err == "pattern has no fixed bytes");
    CHECK(!cdal::Pattern::parse("4G"));
    CHECK(!cdal::Pattern::parse(""));
    auto p = cdal::Pattern::parse("48 8b ? ?? C3");
    CHECK(p && p->str() == "48 8B ?? ?? C3");

    const std::uint8_t data[] = {0xAA, 0xAA, 0xAA, 0xAA, 0x01, 0xAA, 0xAA};
    auto q = cdal::Pattern::parse("AA AA");
    std::vector<std::size_t> hits;
    q->find(data, sizeof data, hits, 100);
    CHECK((hits == std::vector<std::size_t>{0, 1, 2, 5}));  // overlapping matches count
    hits.clear();
    q->find(data, sizeof data, hits, 2);
    CHECK(hits.size() == 2);
    hits.clear();
    auto tail = cdal::Pattern::parse("01 AA AA ??");
    tail->find(data, sizeof data, hits, 10);
    CHECK(hits.empty());  // would run past the end
}

static void test_recipe() {
    CHECK(cdal::Recipe::parse("add 0x3; call"));
    CHECK(cdal::Recipe::parse("rip 3 7"));
    CHECK(cdal::Recipe::parse("read i32 -4")->produces_value());
    CHECK(cdal::Recipe::parse("")->ops().empty());
    CHECK(!cdal::Recipe::parse("read u8 1; add 2"));
    CHECK(!cdal::Recipe::parse("read u12 1"));
    CHECK(!cdal::Recipe::parse("jump 3"));
    CHECK(cdal::Recipe::parse("rip 3 7; ptr 0x10; add 4")->ops()[1].type == cdal::Op::Type::Ptr);
    CHECK(!cdal::Recipe::parse("ptr"));
    CHECK(cdal::Recipe::parse("add 4; expect 8B 05 ?? ?? ?? ??; rip 2 6")->ops()[1].expect.size() == 6);
    CHECK(!cdal::Recipe::parse("expect ?? ??"));
    CHECK(!cdal::Recipe::parse("expect 8B5"));
    CHECK(cdal::Recipe::parse("read xor32 0")->produces_value());
    CHECK(!cdal::Recipe::parse("read xor32 0; add 1"));
    CHECK(cdal::Recipe::parse("read sub32 0")->produces_value());
    CHECK(!cdal::Recipe::parse("read sub32 0; add 1"));
    const auto store = cdal::Recipe::parse("read store32 -2");
    CHECK(store && store->produces_value() && store->ops()[0].type == cdal::Op::Type::ReadStore32);
    CHECK(!cdal::Recipe::parse("read store32"));
    CHECK(!cdal::Recipe::parse("read store32 0; add 1"));
    CHECK(cdal::Recipe::parse("func_start")->ops()[0].type == cdal::Op::Type::FuncStart);
    CHECK(!cdal::Recipe::parse("func_start 1"));
    const auto fif = cdal::Recipe::parse("func_start; find_in_func 48 8b ?? 05; expect 90");
    CHECK(fif && fif->ops()[1].type == cdal::Op::Type::FindInFunc && fif->ops()[1].expect.size() == 4 &&
          fif->ops()[1].expect[2] == -1);
    CHECK(!cdal::Recipe::parse("find_in_func"));
    CHECK(!cdal::Recipe::parse("find_in_func ?? ??"));
    std::string many = "find_in_func";
    for (int i = 0; i < 255; ++i) many += " 90";
    CHECK(cdal::Recipe::parse(many));
    CHECK(!cdal::Recipe::parse(many + " 90"));
    CHECK(!cdal::Recipe::parse("read u8 0; func_start"));
    const auto fp = cdal::Recipe::parse("find_ptr; add -0x10");
    CHECK(fp && fp->ops()[0].type == cdal::Op::Type::FindPtr);
    CHECK(!cdal::Recipe::parse("find_ptr 1"));
    CHECK(!cdal::Recipe::parse("read u8 0; find_ptr"));
}

static void test_bad_images() {
    std::vector<std::uint8_t> junk(0x1000, 0);
    std::string err;
    CHECK(!cdal::Image::from_mapped(junk.data(), junk.size(), &err));
    CHECK(err == "missing MZ header");
    CHECK(!cdal::Database::from_bytes({'C', 'D', 'A', 'L'}, &err));
    // An e_lfanew near 4 GB must not wrap the header bounds check.
    junk[0] = 'M';
    junk[1] = 'Z';
    const std::uint32_t lfanew = 0xFFFFFF00u;
    std::memcpy(junk.data() + 0x3C, &lfanew, sizeof lfanew);
    CHECK(!cdal::Image::from_mapped(junk.data(), junk.size(), &err));
    CHECK(err == "truncated PE header");
}

// Signatures that find different places give no value, and a stored address outside the image is
// not trusted (an offset may be any number).
static void test_safety_checks(const fs::path& dir) {
    auto img = read_all(dir / "fixture.exe");
    for (const char* mode : {"scan", "exact"}) {
        cdal::Library lib;
        cdal::Options opt;
        opt.directory = dir / "checks" / mode;
        opt.module_base = img.data();
        opt.module_size = img.size();
        CHECK(lib.init(opt));
        if (std::string(mode) == "scan") {
            CHECK(!lib.build_supports(2));
            CHECK(!lib.build_supports(2, true));
            const auto bad = lib.lookup(1);
            CHECK(!bad.ok && bad.error.find("signatures disagree") != std::string::npos);
            const auto good = lib.lookup(2);
            CHECK(good.ok && good.value == 0x1300 && good.status == cdal::Status::Scanned);
            // A scanned value that can't be right for its kind is refused, as `cdal resolve` does.
            const auto data_in_code = lib.lookup(3);
            CHECK(!data_in_code.ok && data_in_code.error.find("inside the function at 0x1300") != std::string::npos);
            const auto fn_in_data = lib.lookup(4);
            CHECK(!fn_in_data.ok && fn_in_data.error.find("outside the code sections") != std::string::npos);
            CHECK(lib.lookup(5).ok && lib.lookup(5).value == 0x2040);
            CHECK(lib.lookup(6).ok && lib.lookup(6).value == 0x1300);  // the signatures file still scans for it
        } else {
            CHECK(lib.exact_match());
            const auto outside = lib.lookup(1);
            CHECK(!outside.ok && outside.error.find("outside the game's image") != std::string::npos);
            CHECK(lib.lookup(2).ok);
            CHECK(lib.lookup(3).ok && lib.lookup(3).value == 0x1300);
            CHECK(!lib.build_supports(1));  // out-of-image stored address
            CHECK(lib.build_supports(2, true));
            CHECK(lib.build_supports(3, true));
            CHECK(lib.build_supports(4, true));  // stored zero is available
            CHECK(lib.lookup(5).ok);  // scanning does not grant a stored layout contract
            CHECK(!lib.build_supports(5));
            CHECK(!lib.build_supports(999));
            // An ID the exact build withholds (quarantined, held or unavailable) has no value and no
            // signature there: it fails at once, without a scan, although scanning is allowed.
            const auto withheld = lib.lookup(6);
            CHECK(!withheld.ok && withheld.matches == 0);
            CHECK(withheld.error == "no value for this game build and no signature");
            CHECK(!lib.build_supports(6));
            CHECK(lib.lookup(7).ok && lib.lookup(7).value == 0x2548);
            CHECK(!lib.lookup(8).ok);  // plain missing still scans and needs direct evidence
        }
    }
    const auto why = "vtable find_ptr needs an agreeing RTTI or direct RIP reference";
    for (bool shifted : {false, true}) {
        // Point the writer at Base. Insert a new first slot, moving both old slots by eight bytes.
        const std::int32_t disp = 0x2548 - 0x1507;
        std::memcpy(img.data() + 0x1503, &disp, sizeof disp);
        if (shifted) {
            std::memmove(img.data() + 0x2550, img.data() + 0x2548, 16);
            std::memcpy(img.data() + 0x2548, img.data() + 0x2348, 8);
        }
        cdal::Options opt;
        opt.directory = dir / "checks" / "scan";
        opt.module_base = img.data();
        opt.module_size = img.size();
        cdal::Library lib;
        CHECK(lib.init(opt));
        lib.prefetch();
        const auto hits = lib.resolve_signatures(7);
        CHECK(hits.size() == 2 && hits[0].ok && hits[1].ok && hits[0].value == hits[1].value &&
              hits[0].value == (shifted ? 0x2550u : 0x2548u));
        const auto slots = lib.lookup(7);
        CHECK(!slots.ok && slots.value == 0 && slots.error == why);
        for (auto id : {8u, 9u}) {
            const auto checked = lib.lookup(id);
            if (shifted) CHECK(!checked.ok && checked.error.find("signatures disagree") != std::string::npos);
            else CHECK(checked.ok && checked.value == 0x2548);
        }
    }
}

static std::map<std::uint32_t, std::optional<std::uint64_t>> read_expected(const fs::path& p) {
    std::map<std::uint32_t, std::optional<std::uint64_t>> out;
    std::ifstream f(p);
    std::uint32_t id;
    std::string v;
    while (f >> id >> v) out[id] = v == "-" ? std::nullopt : std::optional<std::uint64_t>(std::stoull(v, nullptr, 16));
    return out;
}

static void test_fixture(const fs::path& dir) {
    auto img = read_all(dir / "fixture.exe");
    CHECK(!img.empty());
    const auto expected = read_expected(dir / "expected.txt");
    CHECK(expected.size() == 16);

    const auto report_dir = make_report_directory();
    for (const char* mode : {"scan", "exact"}) {
        const bool exact = std::string(mode) == "exact";
        cdal::Library lib;
        cdal::Options opt;
        opt.directory = dir / mode;
        opt.module_base = img.data();
        opt.module_size = img.size();
        CHECK(lib.init(opt));
        CHECK(lib.exact_match() == exact);
        CHECK(lib.build() == (exact ? "fixture-1.0" : "signatures"));
        for (const auto& [id, want] : expected) {
            auto rec = lib.lookup(id);
            CHECK(rec.ok == want.has_value());
            if (!want) continue;
            CHECK(rec.value == *want);
            CHECK(rec.status == (exact ? cdal::Status::Resolved : cdal::Status::Scanned));
            if (rec.kind == cdal::Kind::Offset) {
                CHECK(lib.value(id) == *want);
                CHECK(lib.address(id) == 0);
            } else {
                CHECK(lib.address(id) == reinterpret_cast<std::uintptr_t>(img.data()) + *want);
                CHECK(!lib.value(id));
            }
        }
        CHECK(lib.address("Test::Direct") == reinterpret_cast<std::uintptr_t>(img.data()) + 0x1300);
        CHECK(lib.address("No::Such") == 0);
        CHECK(!lib.lookup(12345).ok);

        std::string missing;
        CHECK(lib.require({1, 3, 4}, &missing) && missing.empty());
        CHECK(!lib.require({1, 6, 8}, &missing));
        CHECK(missing.find("Test::Missing: pattern not found") != std::string::npos);
        CHECK(missing.find("Test::Ambiguous: pattern is not unique") != std::string::npos);
        // str/wstr signatures: the lea that loads the string, then the recipe.
        CHECK(lib.lookup(14).error == "string not found");
        CHECK(lib.lookup(16).error == "the string is loaded by more than one lea");
        if (!exact) CHECK(lib.lookup(15).matches == 2);

        const auto report = report_dir / (std::string("cdal-report-") + mode + ".json");
        CHECK(lib.write_report(report));
        auto text = read_all(report);
        std::string s(text.begin(), text.end());
        CHECK(s.find("\"pe_timestamp\": \"0x6A1B2C3D\"") != std::string::npos);
        CHECK(s.find("\"name\": \"Test::Second\", \"kind\": \"function\", \"ok\": true") != std::string::npos);
        fs::remove(report);
    }
    fs::remove(report_dir);

    {   // RTTI signatures: slot -1 of a loaded module's vtable holds the relocated locator address.
        auto moved = img;
        const std::uint64_t meta = reinterpret_cast<std::uintptr_t>(moved.data()) + 0x2300;
        std::memcpy(moved.data() + 0x2340, &meta, sizeof meta);
        cdal::Library lib;
        cdal::Options opt;
        opt.directory = dir / "scan";
        opt.module_base = moved.data();
        opt.module_size = moved.size();
        CHECK(lib.init(opt));
        auto rec = lib.lookup(11);
        CHECK(rec.ok && rec.value == 0x2348 && rec.matches == 1);
        rec = lib.lookup(12);
        CHECK(!rec.ok && rec.error == "RTTI type name not found");
        // The locator for offset 8 is not a primary vtable's, so removing offset 0's leaves none.
        std::memset(moved.data() + 0x2300, 0, 4);
        CHECK(lib.init(opt));
        rec = lib.lookup(11);
        CHECK(!rec.ok && rec.error == "RTTI complete object locator not found");
    }

    {   // Classes by name and objects by class. The fixture's vtables hold the locator at the header's
        // ImageBase, as in a dump; a loaded module holds it relocated, which the RTTI block above covers.
        cdal::Library lib;
        cdal::Options opt;
        opt.directory = dir / "exact";
        opt.module_base = img.data();
        opt.module_size = img.size();
        CHECK(lib.find_vtable("test::Base") == 0);  // not initialized yet
        CHECK(lib.init(opt));
        const auto base = reinterpret_cast<std::uintptr_t>(img.data());
        CHECK(lib.find_vtable("test::Fixture") == base + 0x2348);
        CHECK(lib.find_vtable(".?AVFixture@test@@") == base + 0x2348);
        CHECK(lib.find_vtable("test::Base") == base + 0x2548);
        CHECK(lib.find_vtable("test::Other") == 0);  // a base without a vtable of its own
        CHECK(lib.find_vtable("test::Nope") == 0);
        CHECK(lib.find_vtable("std::vector<int>") == 0);

        std::uintptr_t object[2] = {base + 0x2348, base + 0x2368};  // Fixture: primary and Other subobject
        std::uintptr_t other = base + 0x2548;
        CHECK(std::string(lib.class_name(&object[0])) == ".?AVFixture@test@@");
        CHECK(std::string(lib.class_name(&object[1])) == ".?AVFixture@test@@");  // most-derived class
        CHECK(std::string(lib.class_name(&other)) == ".?AVBase@test@@");
        std::uintptr_t local = base + 0x2668;
        CHECK(std::string(lib.class_name(&local)) == ".?AVLocal@?1??run@test@@YAXXZ@");
        std::uintptr_t junk[3] = {0, base + 0x1300, reinterpret_cast<std::uintptr_t>(&object)};
        for (const auto& j : junk) CHECK(lib.class_name(&j) == nullptr);
        CHECK(lib.class_name(nullptr) == nullptr);
    }
    CHECK(cdal::demangle_rtti(".?AVFixture@test@@") == "test::Fixture");
    CHECK(cdal::demangle_rtti(".?AUPlain@@") == "Plain");
    CHECK(cdal::demangle_rtti(".?AV?$vector@HV?$allocator@H@std@@@std@@") == "std::vector<int,std::allocator<int>>");
    CHECK(cdal::demangle_rtti(".?AV?$VectorReflectPropertyBind@VSceneObject@pa@@PEAVReflectObject@2@$01@pa@@") == "pa::VectorReflectPropertyBind<pa::SceneObject,pa::ReflectObject*,2>");
    CHECK(cdal::demangle_rtti(".?AV?$SimpleReflectPropertyBind@VCustomAttributeColor@pa@@VColor@2@AEBV32@AEBV32@@pa@@") == "pa::SimpleReflectPropertyBind<pa::CustomAttributeColor,pa::Color,const pa::Color&,const pa::Color&>");
    CHECK(cdal::demangle_rtti(".?AV?$Num@$0A@$0?0$0BA@_N_KPEBD@@") == "Num<0,-1,16,bool,unsigned __int64,const char*>");
    CHECK(cdal::demangle_rtti(".?AV?$Pack@$$V@std@@") == "std::Pack<>");
    CHECK(cdal::demangle_rtti(".?AVA@?A0x5b3c@@") == "`anonymous namespace'::A");
    for (const char* raw : {".?AVLocal@?1??run@test@@YAXXZ@", ".?AV?$F@P6AXXZ@@", ".?AV?$Bad@H", ".?AVX@9@@", "ns::Foo"})
        CHECK(cdal::demangle_rtti(raw) == raw);
    CHECK(cdal::demangle_rtti("not a type") == "not a type");
    CHECK((cdal::decorate_rtti("ns::Foo") == std::vector<std::string>{".?AVFoo@ns@@", ".?AUFoo@ns@@"}));
    CHECK((cdal::decorate_rtti("Foo") == std::vector<std::string>{".?AVFoo@@", ".?AUFoo@@"}));
    CHECK((cdal::decorate_rtti(".?AVFoo@ns@@") == std::vector<std::string>{".?AVFoo@ns@@"}));
    for (const char* bad : {"", "ns::", "::Foo", "a::::b", "1x", "std::vector<int>"}) CHECK(cdal::decorate_rtti(bad).empty());

    // No scanning allowed and no exact database: nothing resolves.
    cdal::Library lib;
    cdal::Options opt;
    opt.directory = dir / "scan";
    opt.module_base = img.data();
    opt.module_size = img.size();
    opt.allow_scan = false;
    CHECK(lib.init(opt));
    CHECK(!lib.lookup(4).ok);

    // Missing folder fails cleanly.
    opt.directory = dir / "nope";
    CHECK(!lib.init(opt));
    CHECK(!lib.last_error().empty());

    // An embedded database works without a folder, and an exact one beats a folder without values.
    const auto exact_bytes = read_all(dir / "exact" / "cdal-fixture-1.0.cdal");
    const auto scan_bytes = read_all(dir / "scan" / "cdal-signatures.cdal");
    CHECK(!exact_bytes.empty() && !scan_bytes.empty());
    opt.allow_scan = true;
    opt.embedded_data = exact_bytes.data();
    opt.embedded_size = exact_bytes.size();
    CHECK(lib.init(opt));
    CHECK(lib.exact_match() && lib.source() == "embedded");
    CHECK(lib.lookup(4).status == cdal::Status::Resolved);
    opt.directory = dir / "scan";
    CHECK(lib.init(opt));
    CHECK(lib.exact_match() && lib.source() == "embedded");
    // A folder database for this build wins over an embedded one.
    opt.directory = dir / "exact";
    opt.embedded_data = scan_bytes.data();
    opt.embedded_size = scan_bytes.size();
    CHECK(lib.init(opt));
    CHECK(lib.exact_match() && lib.source() != "embedded");
    // An embedded database without values still resolves by signature.
    opt.directory = dir / "nope";
    CHECK(lib.init(opt));
    CHECK(!lib.exact_match() && lib.source() == "embedded");
    CHECK(lib.lookup(4).status == cdal::Status::Scanned);
    std::vector<std::uint8_t> junk_db(16, 0);
    opt.embedded_data = junk_db.data();
    opt.embedded_size = junk_db.size();
    CHECK(!lib.init(opt));
    CHECK(lib.last_error().find("embedded database") != std::string::npos);
    opt.embedded_data = nullptr;
    opt.embedded_size = 0;

    // Truncated database is rejected, not trusted.
    auto bytes = read_all(dir / "exact" / "cdal-fixture-1.0.cdal");
    bytes.resize(bytes.size() - 8);
    std::string err;
    CHECK(!cdal::Database::from_bytes(bytes, &err));
    CHECK(err.find("corrupt") != std::string::npos);

    // Global API and Relocation.
    opt.directory = dir / "exact";
    opt.allow_scan = true;
    CHECK(cdal::init(opt));
    cdal::Relocation<const std::uint8_t*> direct(4);
    CHECK(direct && direct.get()[0] == 0x40);
    CHECK(cdal::ptr<const std::uint8_t*>(4) == direct.get());
    CHECK(cdal::value(2) == 0x30u);
}

#ifdef _WIN32
// A live module can hold pages that may not be read. The scan and the recipe
// ops must step over them instead of faulting.
static void test_unreadable_pages() {
    auto* base = static_cast<std::uint8_t*>(::VirtualAlloc(nullptr, 0x3000, MEM_RESERVE, PAGE_NOACCESS));
    CHECK(base != nullptr);
    if (!base) return;
    CHECK(::VirtualAlloc(base, 0x1000, MEM_COMMIT, PAGE_READWRITE) != nullptr);
    CHECK(::VirtualAlloc(base + 0x2000, 0x1000, MEM_COMMIT, PAGE_READWRITE) != nullptr);
    base[0] = 'M';
    base[1] = 'Z';
    const std::uint32_t lfanew = 0x40;
    std::memcpy(base + 0x3C, &lfanew, 4);
    std::uint8_t* pe = base + lfanew;
    std::memcpy(pe, "PE\0\0", 4);
    const std::uint16_t nsec = 1, opt_size = 0xF0, magic = 0x20B;
    std::memcpy(pe + 6, &nsec, 2);
    std::memcpy(pe + 20, &opt_size, 2);
    std::memcpy(pe + 24, &magic, 2);
    const std::uint32_t image_size = 0x3000;
    std::memcpy(pe + 24 + 56, &image_size, 4);
    std::uint8_t* sec = pe + 24 + opt_size;
    std::memcpy(sec, ".text", 5);
    const std::uint32_t vsize = 0x2000, rva = 0x1000, chars = 0x60000020;
    std::memcpy(sec + 8, &vsize, 4);
    std::memcpy(sec + 12, &rva, 4);
    std::memcpy(sec + 36, &chars, 4);
    const std::uint8_t code[] = {0xDE, 0xAD, 0xBE, 0xEF, 0x11, 0x22};
    std::memcpy(base + 0x2100, code, sizeof code);

    auto img = cdal::Image::from_mapped(base);
    CHECK(img.has_value());
    if (img) {
        auto pat = cdal::Pattern::parse("DE AD BE EF 11 22");
        auto direct = cdal::Recipe::parse("");
        auto into_hole = cdal::Recipe::parse("add -0x1100; read u32 0");
        auto r = cdal::resolve(*img, *pat, *direct);
        CHECK(r.ok && r.value == 0x2100);
        r = cdal::resolve(*img, *pat, *into_hole);
        CHECK(!r.ok && r.error == "read out of image");
        CHECK(!cdal::resolve(*img, *cdal::Pattern::parse("DE AD 00 00 00 00"), *direct).ok);
    }
    ::VirtualFree(base, 0, MEM_RELEASE);
}
#endif

// Another mod's hook over a function's first bytes (docs/reference/FORMAT.md, "Scanning rules").
static void test_hooked_start(const fs::path& dir) {
    using Bytes = std::vector<std::uint8_t>;
    const Bytes clean = read_all(dir / "fixture.exe");
    const Bytes body = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x48,
                        0x8B, 0xF9, 0x48, 0x8B, 0xF2, 0x33, 0xDB, 0x48, 0x8B, 0x0D, 0x11, 0x22, 0x33, 0x44, 0x48, 0x85,
                        0xC9, 0x74, 0x1E, 0x8B, 0x41, 0x18, 0x3B, 0x47, 0x20, 0x0F, 0x8D, 0xA0, 0x00, 0x00, 0x00};
    const auto pat = *cdal::Pattern::parse(
        "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 30 48 8B F9 48 8B F2 33 DB 48 8B 0D ?? ?? ?? ?? 48 85 C9 74 1E "
        "8B 41 18 3B 47 20 0F 8D A0 00 00 00");
    constexpr std::size_t at = 0x1800;  // free, INT3-filled .text in the fixture
    struct Write {
        std::ptrdiff_t offset;
        Bytes bytes;
    };
    auto run = [&](const std::vector<Write>& writes, const char* recipe = "", std::int32_t index = -1,
                   bool twice = false) {
        Bytes img = clean;
        for (std::size_t copy = 0; copy < (twice ? 2u : 1u); ++copy) {
            const std::size_t base = at + copy * 0x100;
            std::copy(body.begin(), body.end(), img.begin() + static_cast<std::ptrdiff_t>(base));
            for (const auto& w : writes)
                std::copy(w.bytes.begin(), w.bytes.end(), img.begin() + static_cast<std::ptrdiff_t>(base) + w.offset);
        }
        const auto image = cdal::Image::from_mapped(img.data(), img.size());
        return cdal::resolve(*image, pat, *cdal::Recipe::parse(recipe), index);
    };
    const Bytes e9 = {0xE9, 0x10, 0x20, 0x30, 0x40};

    auto r = run({});
    CHECK(r.ok && r.value == at && !r.hooked);
    r = run({{0, e9}});  // MinHook or SafetyHook, jmp rel32 on an instruction boundary
    CHECK(r.ok && r.value == at && r.hooked && r.matches == 1);
    r = run({{0, {0xFF, 0x25, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 0, 0}}, {14, {0x90}}});  // jmp [rip+0]; dq, NOP padded
    CHECK(r.ok && r.value == at && r.hooked);
    r = run({{0, {0x48, 0xB8, 1, 2, 3, 4, 5, 6, 7, 8, 0xFF, 0xE0}}, {12, {0xCC, 0xCC, 0xCC}}});  // mov rax; jmp rax
    CHECK(r.ok && r.value == at && r.hooked);
    r = run({{0, {0xFF, 0x25, 0x10, 0x20, 0x30, 0x40}}, {6, {0x90, 0x90, 0x90, 0x90}}});  // jmp [rip+disp32]
    CHECK(r.ok && r.value == at && r.hooked);
    r = run({{-5, e9}, {0, {0xEB, 0xF9}}});  // MinHook hot patch
    CHECK(r.ok && r.value == at && r.hooked);
    // expect checks the bytes at the cursor and leaves it where it is.
    r = run({}, "add 0x17; expect 48 8B 0D ?? ?? ?? ??");
    CHECK(r.ok && r.value == at + 0x17);
    r = run({}, "add 0x17; expect 48 8B 05");
    CHECK(!r.ok && r.error == "expect: the bytes there differ");
    r = run({{0, e9}}, "expect 48 89 5C; add 0x17");
    CHECK(!r.ok && r.error == "pattern start is hooked by another mod and the recipe reads the hooked bytes");
    r = run({{0, e9}}, "add 0x17; expect 48 8B 0D");
    CHECK(r.ok && r.value == at + 0x17 && r.hooked);

    r = run({{0, e9}}, "read u8 34");  // reads past the hooked bytes
    CHECK(r.ok && r.is_value && r.value == 0x1E);
    r = run({{0, e9}}, "read u8 3");  // reads a byte the hook may have overwritten
    CHECK(!r.ok && r.hooked && r.error.find("hooked") != std::string::npos);
    r = run({{0, e9}}, "", 0);  // an indexed signature never falls back
    CHECK(!r.ok && !r.hooked && r.error == "pattern not found");
    r = run({{0, e9}}, "", -1, true);
    CHECK(!r.ok && r.hooked && r.matches == 2 && r.error == "pattern is not unique");
    r = run({{0, {0x50}}});  // a changed first byte is not a hook
    CHECK(!r.ok && !r.hooked);
    r = run({{0, e9}, {7, {0x00}}});  // the hooked window holds a byte that is not the function's, NOP or INT3
    CHECK(!r.ok && !r.hooked);
    r = run({{0, e9}, {38, {0x3C}}});  // past the window the pattern must match exactly
    CHECK(!r.ok && !r.hooked);
    const auto short_pat = *cdal::Pattern::parse("48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 30 48 8B F9 48 8B F2");
    Bytes img = clean;
    std::copy(body.begin(), body.end(), img.begin() + at);
    std::copy(e9.begin(), e9.end(), img.begin() + at);
    const auto image = cdal::Image::from_mapped(img.data(), img.size());
    r = cdal::resolve(*image, short_pat, *cdal::Recipe::parse(""));
    CHECK(!r.ok && !r.hooked);  // too few bytes past the window to trust a hooked match
    // allow_hooked false (a clean image): no search past a hook jump at all.
    Bytes hooked = clean;
    std::copy(body.begin(), body.end(), hooked.begin() + at);
    std::copy(e9.begin(), e9.end(), hooked.begin() + at);
    const auto himage = cdal::Image::from_mapped(hooked.data(), hooked.size());
    CHECK(cdal::resolve(*himage, pat, *cdal::Recipe::parse(""), -1, true).hooked);
    r = cdal::resolve(*himage, pat, *cdal::Recipe::parse(""), -1, false);
    CHECK(!r.ok && !r.hooked && r.error == "pattern not found");
}

// func_start and find_in_func on the fixture's .pdata: Direct (0x1300), its part 0x1600, and 0x1700 chained to
// 0x1600. The same cases as python/tests/test_func_ops.py.
static void test_func_ops(const fs::path& dir) {
    using Bytes = std::vector<std::uint8_t>;
    const Bytes clean = read_all(dir / "fixture.exe");
    auto resolve = [](const Bytes& img, const char* pat, const char* recipe) {
        const auto image = cdal::Image::from_mapped(img.data(), img.size());
        return cdal::resolve(*image, *cdal::Pattern::parse(pat), *cdal::Recipe::parse(recipe));
    };
    const char* direct = "40 53 48 83 EC 20 8B D9";
    auto r = resolve(clean, "8B D9 33 C0", "func_start");
    CHECK(r.ok && r.value == 0x1300);
    r = resolve(clean, "8B 81 A8 01", "func_start");  // a chained part
    CHECK(r.ok && r.value == 0x1300);
    r = resolve(clean, "8B 81 B0 01", "func_start");  // two links
    CHECK(r.ok && r.value == 0x1300);
    r = resolve(clean, "8B 81 B0 01", "add 0x20; func_start");  // 0x1720 is in no function
    CHECK(!r.ok && r.error == "func_start: no function in the exception directory holds the cursor");
    r = resolve(clean, direct, "find_in_func 48 83 C4 20");
    CHECK(r.ok && r.value == 0x130A);
    r = resolve(clean, direct, "find_in_func 8B 81 A8 01");  // in a chained part
    CHECK(r.ok && r.value == 0x1600);
    r = resolve(clean, "8B 81 B0 01", "find_in_func 8B 81 A8 01");  // from a chained part
    CHECK(r.ok && r.value == 0x1600);
    r = resolve(clean, direct, "find_in_func 0F 0B 0F 0B");
    CHECK(!r.ok && r.error == "find_in_func: the pattern is not in the function");
    r = resolve(clean, direct, "find_in_func 48 8B 48 30");  // 0x1100's bytes, outside Direct
    CHECK(!r.ok && r.error == "find_in_func: the pattern is not in the function");
    r = resolve(clean, direct, "find_in_func 8B 81 ?? 01 00 00");
    CHECK(!r.ok && r.error == "find_in_func: the pattern is not unique in the function");

    // Unwind information outside the image: fails closed.
    Bytes bad = clean;
    const std::uint32_t away = 0x7FFFFFF0;
    std::memcpy(bad.data() + 0x2700 + 3 * 12 + 8, &away, 4);  // 0x1600's entry
    r = resolve(bad, "8B 81 A8 01", "func_start");
    CHECK(!r.ok && r.error == "func_start: the function's unwind information is unreadable");
    r = resolve(bad, "8B 81 A8 01", "find_in_func 8B 81");
    CHECK(!r.ok && r.error == "find_in_func: the function's unwind information is unreadable");
    r = resolve(bad, direct, "find_in_func 8B 81 ?? 01 00 00");  // 0x1600 is skipped, 0x1700 still leads here
    CHECK(r.ok && r.value == 0x1700);

    // A chain of nine links fails; eight is fine.
    Bytes chain = clean;
    for (std::uint32_t i = 0; i < 10; ++i) {
        const std::uint32_t at = 0x2B00 + i * 16;
        chain[at] = i < 9 ? (1 | 4 << 3) : 1;
        const std::uint32_t rf[3] = {0x1700, 0x1710, at + 16};
        if (i < 9) std::memcpy(chain.data() + at + 4, rf, sizeof rf);
    }
    std::uint32_t first = 0x2B00;
    std::memcpy(chain.data() + 0x2700 + 4 * 12 + 8, &first, 4);
    r = resolve(chain, "8B 81 B0 01", "func_start");
    CHECK(!r.ok && r.error == "func_start: the function's unwind information is unreadable");
    first = 0x2B10;
    std::memcpy(chain.data() + 0x2700 + 4 * 12 + 8, &first, 4);
    r = resolve(chain, "8B 81 B0 01", "func_start");
    CHECK(r.ok && r.value == 0x1700);

    // A function that runs past the image.
    Bytes big = clean;
    const std::uint32_t end = 0x1300 + 512 * 1024;
    std::memcpy(big.data() + 0x2700 + 2 * 12 + 4, &end, 4);
    r = resolve(big, direct, "find_in_func 48 83 C4 20");
    CHECK(!r.ok && r.error == "find_in_func: the function lies outside the image");

    // Bit-0 indirect RUNTIME_FUNCTION entry (UnwindData & 1 points to target RUNTIME_FUNCTION, not UNWIND_INFO).
    Bytes ind = clean;
    const std::uint32_t rf_target_at = 0x2B00;
    const std::uint32_t ind_uw_at = 0x2B10;
    const std::uint32_t target_rf[3] = {0x1300, 0x1311, ind_uw_at};
    std::memcpy(ind.data() + rf_target_at, target_rf, sizeof target_rf);
    ind[ind_uw_at] = 1 | (4 << 3);  // UNW_FLAG_CHAININFO pointing to primary 0x1300 (Wait: primary has 0x1300's uw or non-chained)
    const std::uint32_t direct_rf[3] = {0x1300, 0x1311, 0x2940};  // Direct's primary RUNTIME_FUNCTION copied into chain trailer
    std::memcpy(ind.data() + ind_uw_at + 4, direct_rf, sizeof direct_rf);
    const std::uint32_t bit0 = rf_target_at | 1u;
    std::memcpy(ind.data() + 0x2700 + 3 * 12 + 8, &bit0, 4);  // 0x1600 uses indirect bit-0 RUNTIME_FUNCTION
    r = resolve(ind, "8B 81 A8 01", "func_start");
    CHECK(r.ok && r.value == 0x1300);
    r = resolve(ind, direct, "find_in_func 8B 81 A8 01");
    CHECK(r.ok && r.value == 0x1600);
    // Out-of-bounds indirect pointer fails closed instead of reading past the image.
    const std::uint32_t bad_bit0 = 0x7FFFFFF1u;
    std::memcpy(ind.data() + 0x2700 + 3 * 12 + 8, &bad_bit0, 4);
    r = resolve(ind, "8B 81 A8 01", "func_start");
    CHECK(!r.ok && r.error == "func_start: the function's unwind information is unreadable");

    // Demangler safety: deep nested pointer chains cap safely without stack overflow and large integers never invoke signed UB.
    std::string deep = ".?AV?$Box@";
    for (int k = 0; k < 80; ++k) deep += "PEA";
    deep += "H@ns@@";
    CHECK(cdal::demangle_rtti(deep) == deep);
    CHECK(cdal::demangle_rtti(".?AV?$Val@$0?IIIIIIIIIIIIIIII@@ns@@") != "");

    // CDAL's own hook over the bytes find_in_func looks for: the overlay puts the game's bytes back, so it finds
    // them; without the overlay (another mod's hook) it fails closed rather than finding them somewhere else.
    Bytes hooked = clean;
    const Bytes jmp = {0xE9, 0, 0, 0, 0};
    std::copy(jmp.begin(), jmp.end(), hooked.begin() + 0x130A);
    const auto himg = cdal::Image::from_mapped(hooked.data(), hooked.size());
    const std::vector<cdal::detail::Overlay> ov{{0x130A, clean.data() + 0x130A, 5}};
    const auto pat = cdal::Pattern::from_tokens({0x48, 0x83, 0xC4, 0x20});
    std::uint64_t at = 0;
    CHECK(cdal::detail::find_in_func(*himg, &ov, pat, 0x1300, at).empty() && at == 0x130A);
    CHECK(cdal::detail::find_in_func(*himg, nullptr, pat, 0x1300, at) == "find_in_func: the pattern is not in the function");
    r = cdal::detail::apply_recipe(*himg, {0x1300}, false, *cdal::Recipe::parse("find_in_func 48 83 C4 20"), -1, &ov);
    CHECK(r.ok && r.value == 0x130A);

    // A match behind another mod's hook jump: recipes that read after func_start, or use find_in_func, are refused.
    Bytes jumped = clean;
    std::copy(jmp.begin(), jmp.end(), jumped.begin() + 0x1300);
    const auto jimg = cdal::Image::from_mapped(jumped.data(), jumped.size());
    CHECK(!cdal::detail::recipe_reads_hooked(*cdal::Recipe::parse("func_start"), *jimg, 0x1300));
    CHECK(cdal::detail::recipe_reads_hooked(*cdal::Recipe::parse("func_start; read u8 0x20"), *jimg, 0x1300));
    CHECK(cdal::detail::recipe_reads_hooked(*cdal::Recipe::parse("func_start; add 0x40"), *jimg, 0x1300));
    CHECK(cdal::detail::recipe_reads_hooked(*cdal::Recipe::parse("add 0x40; find_in_func 5B C3"), *jimg, 0x1300));
    CHECK(!cdal::detail::recipe_reads_hooked(*cdal::Recipe::parse("add 0x40"), *jimg, 0x1300));

    // find_ptr: unique pointer lookup in data sections, relocated live pointer, errors, and hooked-start safety.
    r = resolve(clean, "55 41 56 E8 ?? ?? ?? ?? 41 5E 5D", "find_ptr; add -8");
    CHECK(r.ok && r.value == 0x2548);
    r = resolve(clean, "48 8B 05 ?? ?? ?? ?? 48 8B 48 30 C3", "find_ptr; ptr 8");
    CHECK(r.ok && r.value == 0x1200);
    {
        const auto image = cdal::Image::from_mapped(clean.data(), clean.size());
        r = cdal::resolve(*image, *cdal::Pattern::parse("DE AD BE EF 11 22"), *cdal::Recipe::parse("find_ptr"), 0);
        CHECK(!r.ok && r.error == "find_ptr: no pointer to the cursor in data sections");
    }
    r = resolve(clean, direct, "find_ptr");
    CHECK(!r.ok && r.error == "find_ptr: pointer to the cursor is not unique in data sections");
    {
        Bytes live = clean;
        const std::uint64_t reloc = reinterpret_cast<std::uintptr_t>(live.data()) + 0x1100;
        std::memcpy(live.data() + 0x2548, &reloc, sizeof reloc);
        r = resolve(live, "48 8B 05 ?? ?? ?? ?? 48 8B 48 30 C3", "find_ptr; ptr 8");
        CHECK(r.ok && r.value == 0x1200);
    }
    CHECK(!cdal::detail::recipe_reads_hooked(*cdal::Recipe::parse("find_ptr; ptr 8"), *jimg, 0x1300));
    CHECK(cdal::detail::recipe_reads_hooked(*cdal::Recipe::parse("func_start; find_ptr"), *jimg, 0x1300));
}

// Only sections marked executable are scanned; sections that just say they hold code count when none is.
static void test_scan_sections(const fs::path& dir) {
    auto img = read_all(dir / "fixture.exe");
    const auto lfanew = cdal::detail::load<std::uint32_t>(img.data() + 0x3C);
    std::uint8_t* sh = img.data() + lfanew + 24 + cdal::detail::load<std::uint16_t>(img.data() + lfanew + 20);
    auto set = [&](int i, std::uint32_t ch) { std::memcpy(sh + i * 40 + 36, &ch, 4); };
    const auto in_data = *cdal::Pattern::parse("2E 3F 41 56 46 69 78 74 75 72 65 40");  // ".?AVFixture@" in .data
    const auto in_text = *cdal::Pattern::parse("40 53 48 83 EC 20 8B D9");
    const auto none = *cdal::Recipe::parse("");
    auto found = [&](const cdal::Pattern& p) {
        const auto image = cdal::Image::from_mapped(img.data(), img.size());
        return cdal::resolve(*image, p, none).ok;
    };
    CHECK(found(in_text) && !found(in_data));
    set(1, 0xC0000060);  // .data also says it holds code, but isn't executable
    CHECK(found(in_text) && !found(in_data));
    {
        const auto image = cdal::Image::from_mapped(img.data(), img.size());
        CHECK(cdal::detail::scan_mask(*image) == cdal::detail::kScnMemExecute);
        // RTTI is looked for outside the scanned sections, so the vtable is still found.
        CHECK(cdal::resolve_rtti(*image, ".?AVFixture@test@@").ok);
    }
    set(0, 0x40000020);  // nothing executable: both sections that say code are scanned
    CHECK(found(in_text) && found(in_data));
    set(0, 0x40000040);
    set(1, 0xC0000040);  // neither flag anywhere: every section
    CHECK(found(in_text) && found(in_data));
}

static void test_overlay_hit_limits(const fs::path& dir) {
    auto clean = read_all(dir / "fixture.exe");
    std::copy_n(clean.begin() + 0x1300, 8, clean.begin() + 0x1800);
    auto live = clean;
    // Two patch-only matches fill both the indexed and the uniqueness scan before either real one.
    auto changes = std::make_shared<std::vector<cdal::HookedBytes>>();
    std::vector<cdal::detail::Overlay> overlays;
    for (std::size_t at : {0x1180, 0x1200}) {
        std::copy_n(clean.begin() + 0x1300, 8, live.begin() + at);
        changes->push_back({reinterpret_cast<std::uintptr_t>(live.data() + at),
                            {clean.begin() + at, clean.begin() + at + 8}});
        overlays.push_back({at, clean.data() + at, 8});
    }
    const auto image = cdal::Image::from_mapped(live.data(), live.size());
    const auto pattern = *cdal::Pattern::parse("40 53 48 83 EC 20 8B D9");
    const auto recipe = *cdal::Recipe::parse("");
    for (int i : {-1, 0, 1, 2}) {
        const auto result = cdal::detail::resolve_with_overlays(*image, pattern, recipe, i, false, &overlays);
        if (i == -1) CHECK(!result.ok && result.error == "pattern is not unique");
        if (i == 0) CHECK(result.ok && result.value == 0x1300);
        if (i == 1) CHECK(result.ok && result.value == 0x1800);
        if (i == 2) CHECK(!result.ok && result.matches == 2);
    }
    // With just one patch-only match the old code accepted 0x1300 as unique.
    std::copy_n(clean.begin() + 0x1200, 8, live.begin() + 0x1200);
    changes->pop_back();
    for (bool prefetch : {false, true}) {
        cdal::Library lib;
        cdal::Options opt;
        opt.directory = dir / "scan";
        opt.module_base = live.data();
        opt.module_size = live.size();
        lib.set_hooked_bytes([&] { return changes; });
        CHECK(lib.init(opt));
        if (prefetch) CHECK(lib.prefetch() > 0);
        const auto rec = lib.lookup(*lib.id_of("Test::Direct"));
        CHECK(!rec.ok && rec.error == "pattern is not unique");
    }
}

// prefetch()'s batch passes give exactly what each signature finds on its own, for rtti and str signatures
// too, and resolve_signatures() gives each signature's own result.
static void test_batch_prefetch(const fs::path& dir) {
    auto img = read_all(dir / "fixture.exe");
    const auto image = cdal::Image::from_mapped(img.data(), img.size());
    CHECK(image.has_value());
    const std::vector<std::string> names = {".?AVFixture@test@@", ".?AVNoClass@test@@", ".?AV", ".?AVFixture@test@@"};
    const auto rtti = cdal::detail::resolve_rtti_batch(*image, names);
    for (std::size_t i = 0; i < names.size(); ++i) {
        const auto one = cdal::resolve_rtti(*image, names[i]);
        CHECK(rtti[i].ok == one.ok && rtti[i].value == one.value && rtti[i].matches == one.matches &&
              rtti[i].error == one.error);
    }
    CHECK(rtti[0].ok && rtti[0].value == 0x2348 && !rtti[1].ok);
    const std::vector<std::string> texts = {
        "str Fixture\xEC\x9D\x98 _field\xEB\xA5\xBC \xEC\x9D\xBD\xEC\x96\xB4\xEB\x93\xA4\xEC\x9D\xB4\xEB\x8A\x94\xEB\x8D\xB0 "
        "\xEC\x8B\xA4\xED\x8C\xA8\xED\x96\x88\xEB\x8B\xA4.",
        "wstr Wide \xEB\xA9\x94\xEC\x8B\x9C\xEC\xA7\x80", "str no such message", "str  padded", "str ", "wstr \xFF"};
    std::vector<cdal::Resolution> res;
    std::vector<std::vector<std::size_t>> leas;
    cdal::detail::find_string_leas_batch(*image, texts, res, leas);
    for (std::size_t i = 0; i < texts.size(); ++i) {
        std::vector<std::size_t> one_leas;
        const auto one = cdal::find_string_leas(*image, texts[i], one_leas);
        CHECK(res[i].ok == one.ok && res[i].matches == one.matches && res[i].error == one.error && leas[i] == one_leas);
    }
    CHECK(res[0].ok && leas[0].size() == 1 && res[1].ok && leas[1].size() == 2 && !res[2].ok && !res[3].ok);

    auto open = [&](cdal::Library& lib) {
        cdal::Options opt;
        opt.directory = dir / "scan";
        opt.module_base = img.data();
        opt.module_size = img.size();
        CHECK(lib.init(opt));
    };
    cdal::Library lazy, batched;
    open(lazy);
    open(batched);
    CHECK(batched.prefetch() > 0);
    std::size_t n = 0;
    for (const auto& e : lazy.database()->entries()) {
        const auto a = lazy.resolve_signatures(e.id), b = batched.resolve_signatures(e.id);
        CHECK(a.size() == e.sig_count && a.size() == b.size());
        for (std::size_t k = 0; k < a.size() && k < b.size(); ++k, ++n)
            CHECK(a[k].ok == b[k].ok && a[k].value == b[k].value && a[k].is_value == b[k].is_value &&
                  a[k].matches == b[k].matches && a[k].error == b[k].error && a[k].hooked == b[k].hooked);
        const auto rec = batched.lookup(e.id);
        if (!a.empty() && a[0].ok && rec.ok) CHECK(rec.value == a[0].value);
    }
    CHECK(n == 16);
    CHECK(lazy.resolve_signatures(999999).empty());
}

// The one-pass scan finds the same matches, in the same order and capped the same way, as one scan per pattern.
static void test_multi_scan(const fs::path& dir) {
    auto img = read_all(dir / "fixture.exe");
    const auto image = cdal::Image::from_mapped(img.data(), img.size());
    CHECK(image.has_value());
    const char* texts[] = {"40 53 48 83 EC 20 8B D9", "DE AD BE EF", "DE AD BE EF 11 22", "8B 81 A8 01 ?? ?? 48 8B F1",
                           "48 8B 05 ?? ?? ?? ?? 48 8B 48 30 C3", "0F 0B 0F 0B 0F 0B", "CC CC CC CC"};
    std::vector<cdal::Pattern> pats;
    for (const char* t : texts) pats.push_back(*cdal::Pattern::parse(t));
    cdal::detail::MultiScan scan;
    for (const auto& p : pats) CHECK(scan.add(p, 3));
    CHECK(!scan.add(*cdal::Pattern::parse("8B 81 ?? ?? 01 00"), 2));  // no four fixed bytes in a row
    scan.run(*image);
    for (std::size_t i = 0; i < pats.size(); ++i) {
        std::vector<std::size_t> one;
        cdal::detail::for_each_scan_range(
            *image, [&](const std::uint8_t* d, std::size_t n, std::size_t bias) { pats[i].find(d, n, one, 3, bias); },
            [&] { return one.size() >= 3; });
        CHECK(scan.hits(i) == one);
    }
    CHECK((scan.hits(1) == std::vector<std::size_t>{0x1400, 0x1410}));
    CHECK(scan.hits(5).empty() && scan.hits(6).size() == 3);
}

// A site pack opened next to the main database: stored values on a build the pack has a file for, a
// one-pass scan on one it hasn't, and no way back to a site whose function changed.
static void test_pack(const fs::path& dir) {
    auto img = read_all(dir / "pack-new.exe");
    const auto base = reinterpret_cast<std::uintptr_t>(img.data());
    for (const char* mode : {"exact", "scan"}) {
        const bool exact = std::string(mode) == "exact";
        cdal::Options opt;
        opt.directory = dir / "pack" / mode;
        opt.module_base = img.data();
        opt.module_size = img.size();
        cdal::Pack pack;
        CHECK(pack.open("test-pack", opt));
        CHECK(pack.exact_match() == exact);
        CHECK(pack.build() == (exact ? "fixture-2.0" : "signatures"));
        const auto scanned = exact ? cdal::Status::Resolved : cdal::Status::Scanned;
        CHECK(pack.address(1) == base + 0x1180);
        CHECK(pack.status(1) == (exact ? cdal::Status::Verified : scanned));
        CHECK(pack.address("Pack::Direct") == base + 0x1240 && pack.status(2) == scanned);
        CHECK(pack.address(3) == base + 0x1387);
        CHECK(pack.address(6) == base + 0x2080);
        // Through a vtable found by its RTTI name, and a table of callbacks found through the code that
        // uses it. The file's pointers are at the header's ImageBase, not at this buffer.
        CHECK(pack.address("Pack::Virt2") == base + 0x1AA0 && pack.status(11) == scanned);
        CHECK(pack.address("Pack::Cb2") == base + 0x1CA0 && pack.status(12) == scanned);
        // Its function changed: the pack's file for this build withholds it; a scan finds it, unchecked.
        CHECK(pack.address(4) == (exact ? 0 : base + 0x148C));
        CHECK(pack.status(4) == (exact ? cdal::Status::Missing : cdal::Status::Scanned));
        CHECK(pack.address(5) == 0 && pack.status(5) == cdal::Status::Missing);
        std::string missing;
        CHECK(!pack.require({1, 4, 5}, &missing));
        CHECK(missing.find("Pack::Gone: pattern not found") != std::string::npos);
        CHECK((missing.find("Pack::Changed_call: no value for this game build and no signature") !=
               std::string::npos) == exact);
    }
    {   // A loaded module holds its pointers relocated to where it was loaded.
        auto live = img;
        const std::uint64_t at = reinterpret_cast<std::uintptr_t>(live.data()) + 0x1AA0;
        std::memcpy(live.data() + 0x2368 + 8, &at, sizeof at);
        cdal::Options opt;
        opt.directory = dir / "pack" / "scan";
        opt.module_base = live.data();
        opt.module_size = live.size();
        cdal::Pack pack;
        CHECK(pack.open("test-pack", opt));
        CHECK(pack.address(11) == at);
    }
    cdal::Options opt;
    opt.directory = dir / "pack" / "exact";
    opt.module_base = img.data();
    opt.module_size = img.size();
    cdal::Pack bad;
    CHECK(!bad.open("Bad Name", opt));
    CHECK(bad.last_error().find("bad pack name") != std::string::npos);
}

static void test_store32(const fs::path& dir) {
    auto data = read_all(dir / "fixture.exe");
    const auto img = cdal::Image::from_mapped(data.data(), data.size());
    CHECK(img);
    if (!img) return;
    const auto recipe = *cdal::Recipe::parse("read store32 0");
    // End each test at the image boundary so a short instruction cannot depend on trailing bytes.
    auto read_store = [&](std::initializer_list<std::uint8_t> bytes) {
        const auto at = data.size() - bytes.size();
        std::copy(bytes.begin(), bytes.end(), data.begin() + at);
        return cdal::detail::apply_recipe(*img, {at}, false, recipe, -1, nullptr);
    };
    for (auto r : {read_store({0x89, 0x06}), read_store({0x89, 0x07}), read_store({0x89, 0x46, 0})})
        CHECK(r.ok && r.is_value && r.value == 0);
    auto r = read_store({0x89, 0x47, 0x7F});
    CHECK(r.ok && r.is_value && r.value == 0x7F);
    r = read_store({0x89, 0x86, 0xFF, 0xFF, 0xFF, 0x7F});
    CHECK(r.ok && r.is_value && r.value == 0x7FFFFFFF);
    for (auto bad : {read_store({0x89, 0x46, 0x80}), read_store({0x89, 0x87, 0, 0, 0, 0x80})})
        CHECK(!bad.ok && bad.error == "read store32: negative displacement");
    for (auto bad : {read_store({0x8B, 0x06}), read_store({0x89, 0x0F}), read_store({0x89, 0x04}),
                     read_store({0x89, 0xC6}), read_store({0x48, 0x89, 0x07})})
        CHECK(!bad.ok && bad.error == "read store32: expected mov [rsi/rdi + disp], eax");
    for (auto bad : {read_store({0x89}), read_store({0x89, 0x47}), read_store({0x89, 0x86, 0, 0, 0})})
        CHECK(!bad.ok && bad.error == "read out of image");

    // Both opcode and displacement must come from the original bytes under CDAL's overlay.
    const std::uint8_t clean[]{0x89, 0x87, 0x34, 0x12, 0, 0};
    const std::vector<cdal::detail::Overlay> ov{{0x1800, clean, sizeof clean}};
    r = cdal::detail::apply_recipe(*img, {0x1802}, false, *cdal::Recipe::parse("read store32 -2"), -1, &ov);
    CHECK(r.ok && r.is_value && r.value == 0x1234);
}

static void test_checked_data(const fs::path& dir) {
    auto bytes = read_all(dir / "checks/exact/cdal-fixture-1.0.cdal");
    // The fixture file name is independent of its arbitrary build name.
    CHECK(!bytes.empty());
    if (bytes.empty()) return;
    auto db = cdal::Database::from_bytes(bytes);
    CHECK(db && db->checked(2) && db->checked(4) && !db->checked(5));
    auto bad = bytes;
    bad.pop_back();
    CHECK(!cdal::Database::from_bytes(bad));
    bad = bytes;
    const std::uint32_t missing = 5;
    std::memcpy(bad.data() + bad.size() - 4, &missing, 4);
    CHECK(!cdal::Database::from_bytes(bad));
    bad = bytes;
    std::memcpy(bad.data() + bad.size() - 4, bad.data() + bad.size() - 8, 4);
    CHECK(!cdal::Database::from_bytes(bad));
    db = cdal::Database::from_bytes(read_all(dir / "exact/cdal-fixture-1.0.cdal"));
    CHECK(db && !db->checked(2));

    auto data = read_all(dir / "fixture.exe");
    const unsigned char instructions[]{0xB9, 0, 0, 0, 0, 0x33, 0x0D, 0, 0, 0, 0};
    const auto pattern = *cdal::Pattern::parse("B9 ?? ?? ?? ?? 33 ?? ?? ?? ?? ??");
    const auto recipe = *cdal::Recipe::parse("read xor32 0");
    std::memcpy(data.data() + 0x1800, instructions, sizeof instructions);
    const std::int32_t displacement = 0x2080 - 0x180B;
    std::memcpy(data.data() + 0x1807, &displacement, 4);
    for (const std::uint32_t value : {0u, 0x92Fu, 0xFFFFu}) {
        const std::uint32_t mask = 0x288733, encoded = value ^ mask;
        std::memcpy(data.data() + 0x1801, &encoded, 4);
        std::memcpy(data.data() + 0x2080, &mask, 4);
        auto img = cdal::Image::from_mapped(data.data(), data.size());
        CHECK(img);
        auto r = cdal::resolve(*img, pattern, recipe);
        CHECK(r.ok && r.is_value && r.value == value);
    }
    auto img = cdal::Image::from_mapped(data.data(), data.size());
    data[0x1806] = 0x15;
    CHECK(!cdal::resolve(*img, pattern, recipe).ok);
    data[0x1806] = 0x0D;
    const std::int32_t outside = 0x10000;
    std::memcpy(data.data() + 0x1807, &outside, 4);
    CHECK(!cdal::resolve(*img, pattern, recipe).ok);

    // read sub32: mov ecx, [rip+disp32]; sub ecx, imm32 (the 3479 packet-kind builders).
    data = read_all(dir / "fixture.exe");
    const unsigned char sub_instructions[]{0x8B, 0x0D, 0, 0, 0, 0, 0x81, 0xE9, 0, 0, 0, 0};
    const auto sub_pattern = *cdal::Pattern::parse("8B 0D ?? ?? ?? ?? 81 E9 ?? ?? ?? ??");
    const auto sub_recipe = *cdal::Recipe::parse("read sub32 0");
    std::memcpy(data.data() + 0x1800, sub_instructions, sizeof sub_instructions);
    const std::int32_t sub_displacement = 0x2080 - 0x1806;
    std::memcpy(data.data() + 0x1802, &sub_displacement, 4);
    for (const std::uint32_t value : {0u, 0xA05u, 0xFFFFu}) {
        const std::uint32_t imm = 0x480822C0, stored = value + imm;
        std::memcpy(data.data() + 0x1808, &imm, 4);
        std::memcpy(data.data() + 0x2080, &stored, 4);
        auto sub_img = cdal::Image::from_mapped(data.data(), data.size());
        CHECK(sub_img);
        auto r = cdal::resolve(*sub_img, sub_pattern, sub_recipe);
        CHECK(r.ok && r.is_value && r.value == value);
    }
    auto sub_img = cdal::Image::from_mapped(data.data(), data.size());
    data[0x1807] = 0xE8;  // sub ecx -> another instruction
    CHECK(!cdal::resolve(*sub_img, sub_pattern, sub_recipe).ok);
    data[0x1807] = 0xE9;
    std::memcpy(data.data() + 0x1802, &outside, 4);
    CHECK(!cdal::resolve(*sub_img, sub_pattern, sub_recipe).ok);
}

static std::vector<std::uint8_t> build_adpt_test_db(
    std::uint32_t ts, std::uint32_t soi, std::uint16_t extra_flags,
    const std::vector<std::pair<std::uint32_t, std::uint8_t>>& entries, // (id, kind: 1=fn, 5=code) + (status, val) below
    const std::vector<std::pair<std::uint8_t, std::uint64_t>>& entry_vals,
    const std::vector<cdal::AdapterRecord>& adapters, const std::vector<std::uint32_t>& checked_ids) {
    auto push_u16 = [](std::vector<std::uint8_t>& b, std::uint16_t v) {
        const std::size_t off = b.size();
        b.resize(off + 2);
        std::memcpy(b.data() + off, &v, 2);
    };
    auto push_u32 = [](std::vector<std::uint8_t>& b, std::uint32_t v) {
        const std::size_t off = b.size();
        b.resize(off + 4);
        std::memcpy(b.data() + off, &v, 4);
    };
    auto push_u64 = [](std::vector<std::uint8_t>& b, std::uint64_t v) {
        const std::size_t off = b.size();
        b.resize(off + 8);
        std::memcpy(b.data() + off, &v, 8);
    };
    std::vector<std::uint8_t> strings, ebytes, abytes, chkd;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const std::uint32_t name_off = static_cast<std::uint32_t>(strings.size());
        const std::string name = "Test::S" + std::to_string(entries[i].first);
        strings.insert(strings.end(), name.begin(), name.end());
        strings.push_back('\0');
        push_u32(ebytes, entries[i].first);
        ebytes.push_back(entries[i].second);
        ebytes.push_back(entry_vals[i].first);
        push_u16(ebytes, 0);
        push_u32(ebytes, name_off);
        push_u32(ebytes, 0);
        push_u64(ebytes, entry_vals[i].second);
    }
    if (!adapters.empty()) {
        abytes.insert(abytes.end(), {'A', 'D', 'P', 'T'});
        push_u32(abytes, 1);
        push_u32(abytes, static_cast<std::uint32_t>(adapters.size()));
        push_u32(abytes, 0);
        for (const auto& ad : adapters) {
            push_u32(abytes, ad.id);
            push_u32(abytes, ad.target_id);
            abytes.push_back(static_cast<std::uint8_t>(ad.kind));
            abytes.push_back(ad.flags);
            abytes.push_back(ad.old_arity);
            abytes.push_back(ad.param_a);
            abytes.push_back(ad.param_b);
            abytes.push_back(0);
            abytes.push_back(0);
            abytes.push_back(0);
            abytes.insert(abytes.end(), ad.payload, ad.payload + 16);
        }
    }
    if (!checked_ids.empty()) {
        chkd.insert(chkd.end(), {'C', 'H', 'K', 'D'});
        push_u32(chkd, 1);
        push_u32(chkd, static_cast<std::uint32_t>(checked_ids.size()));
        for (std::uint32_t cid : checked_ids) push_u32(chkd, cid);
    }
    const std::uint16_t flags = static_cast<std::uint16_t>(
        cdal::kFlagHasValues | (checked_ids.empty() ? 0 : cdal::kFlagCheckedIds) |
        (adapters.empty() ? 0 : cdal::kFlagHasAdapters) | extra_flags);
    const std::uint32_t entries_off = 64;
    const std::uint32_t sigs_off = entries_off + static_cast<std::uint32_t>(ebytes.size());
    const std::uint32_t strings_off = sigs_off + static_cast<std::uint32_t>(abytes.size());
    std::vector<std::uint8_t> out;
    out.insert(out.end(), {'C', 'D', 'A', 'L'});
    push_u16(out, 1);
    push_u16(out, flags);
    push_u32(out, ts);
    push_u32(out, soi);
    push_u32(out, static_cast<std::uint32_t>(entries.size()));
    push_u32(out, entries_off);
    push_u32(out, 0);
    push_u32(out, sigs_off);
    push_u32(out, strings_off);
    push_u32(out, static_cast<std::uint32_t>(strings.size()));
    std::uint8_t bname[24]{};
    std::memcpy(bname, "1.0.0.test", 10);
    out.insert(out.end(), bname, bname + 24);
    out.insert(out.end(), ebytes.begin(), ebytes.end());
    out.insert(out.end(), abytes.begin(), abytes.end());
    out.insert(out.end(), strings.begin(), strings.end());
    out.insert(out.end(), chkd.begin(), chkd.end());
    return out;
}

static void test_adapters(const fs::path& dir) {
    const auto img_bytes = read_all(dir / "fixture.exe");
    const auto image = cdal::Image::from_mapped(img_bytes.data(), img_bytes.size());
    CHECK(image.has_value());
    const std::uint32_t ts = image->timestamp();
    const std::uint32_t soi = image->size_of_image();

    struct ESpec { std::uint32_t id; std::uint8_t kind; std::uint8_t status; std::uint64_t val; };
    const std::vector<ESpec> specs = {
        {10, 1, 0, 0}, {11, 1, 0, 0}, {12, 1, 0, 0}, {13, 1, 0, 0}, {14, 1, 0, 0},
        {15, 1, 0, 0}, {16, 5, 0, 0}, {17, 5, 0, 0}, {100, 1, 2, 0x1100}, {101, 5, 1, 0x1200},
    };
    std::vector<std::pair<std::uint32_t, std::uint8_t>> entries;
    std::vector<std::pair<std::uint8_t, std::uint64_t>> vals;
    for (const auto& sp : specs) {
        entries.push_back({sp.id, sp.kind});
        vals.push_back({sp.status, sp.val});
    }
    cdal::AdapterRecord a_ins{10, 100, cdal::AdapterKind::InsertArg,
                              cdal::kAdapterFlagChecked | cdal::kAdapterFlagReturnsOutPtr, 2, 1, 4, {}};
    const std::uint64_t def_out = 0x1234;
    std::memcpy(a_ins.payload, &def_out, 8);
    cdal::AdapterRecord a_const{11, 100, cdal::AdapterKind::InsertArg, cdal::kAdapterFlagSourceConst, 2, 0, 8, {}};
    const std::uint64_t cval = 0x55AA;
    std::memcpy(a_const.payload, &cval, 8);
    cdal::AdapterRecord a_mov{12, 100, cdal::AdapterKind::MoveArg, 0, 3, 0, 0, {2, 0, 1}};
    cdal::AdapterRecord a_drp{13, 100, cdal::AdapterKind::DropArg, 0, 3, 2, 0, {7}};
    cdal::AdapterRecord a_ret1{14, 100, cdal::AdapterKind::ReturnPtrToValue, 0, 2, 1, 4, {}};
    cdal::AdapterRecord a_ret2{15, 100, cdal::AdapterKind::ReturnPtrToValue, cdal::kAdapterFlagScalarToOutPtr, 3, 1, 8, {}};
    cdal::AdapterRecord a_reg{16, 101, cdal::AdapterKind::RegAlias, 0, 0, 1, 0, {7, 3}};
    cdal::AdapterRecord a_ra{17, 101, cdal::AdapterKind::ReturnAddressMap, 0, 0, 5, 1, {6, 12}};
    const std::vector<cdal::AdapterRecord> all = {a_ins, a_const, a_mov, a_drp, a_ret1, a_ret2, a_reg, a_ra};

    const auto buf = build_adpt_test_db(ts, soi, 0, entries, vals, all, {100});
    std::string err;
    auto db = cdal::Database::from_bytes(buf, &err);
    CHECK(db.has_value());
    if (db) {
        CHECK((db->header().flags & cdal::kFlagHasAdapters) != 0);
        CHECK((db->header().flags & cdal::kFlagCheckedIds) != 0);
        CHECK(db->checked(100) && !db->checked(101));
        CHECK(db->adapters().size() == all.size());
        const auto* got = db->find_adapter(10);
        CHECK(got && got->target_id == 100 && got->kind == cdal::AdapterKind::InsertArg);
        CHECK(got->checked() && got->returns_out_ptr() && !got->source_is_const() && got->imm64() == 0x1234);
        CHECK(db->find_adapter(15) && db->find_adapter(15)->scalar_to_out_ptr());
        CHECK(db->find_adapter(17) && db->find_adapter(17)->param_a == 5 && db->find_adapter(17)->param_b == 1);
        CHECK(std::string(cdal::to_string(cdal::Status::Adapted)) == "adapted");
    }

    // Header-only Library fails closed on adapted IDs and reports requires cdal.dll.
    cdal::Library lib;
    cdal::Options opt;
    opt.embedded_data = buf.data();
    opt.embedded_size = buf.size();
    opt.module_base = img_bytes.data();
    opt.module_size = img_bytes.size();
    CHECK(lib.init(opt) && lib.exact_match());
    const auto r10 = lib.lookup(10);
    CHECK(!r10.ok && r10.error == "requires cdal.dll for contract adapter");
    CHECK(!lib.build_supports(10, false));
    CHECK(lib.build_supports(100, true));

    // Malformed ADPT chunks are rejected.
    auto check_bad = [&](const std::vector<std::uint8_t>& bad, const char* needle) {
        std::string e;
        CHECK(!cdal::Database::from_bytes(bad, &e));
        CHECK(e.find(needle) != std::string::npos);
    };
    {
        auto bad = buf;
        bad[64 + entries.size() * 24] = 'X';
        check_bad(bad, "adapter");
    }
    check_bad(build_adpt_test_db(ts, soi, 0, entries, vals, {cdal::AdapterRecord{10, 100, cdal::AdapterKind::InsertArg, cdal::kAdapterFlagChecked, 2, 1, 4, {}}}, {}),
              "checked adapter");
    check_bad(build_adpt_test_db(ts, soi, 0, entries, vals, {cdal::AdapterRecord{16, 101, cdal::AdapterKind::RegAlias, 0, 0, 1, 0, {7, 16}}}, {}),
              "reg_alias");
    {
        cdal::AdapterRecord bad_trail{10, 100, cdal::AdapterKind::DropArg, 0, 3, 2, 0, {}};
        bad_trail.payload[10] = 1;
        check_bad(build_adpt_test_db(ts, soi, 0, entries, vals, {bad_trail}, {}), "payload");
    }
}

static std::vector<std::string> read_lines(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::vector<std::string> out;
    for (std::string line; std::getline(f, line);) out.push_back(line);
    return out;
}

static std::string cache_line(const std::string& body) {
    char crc[16];
    std::snprintf(crc, sizeof crc, "%08X", static_cast<unsigned>(cdal::detail::fnv1a64(body.data(), body.size())));
    return std::string(crc) + " " + body;
}

// Options::scan_cache: one scan per game executable and database, then the remembered results.
static void test_scan_cache(const fs::path& dir) {
    auto img = read_all(dir / "fixture.exe");
    const auto expected = read_expected(dir / "expected.txt");
    const auto work = make_report_directory();
    fs::copy_file(dir / "scan" / "cdal-signatures.cdal", work / "cdal-signatures.cdal");
    cdal::Options opt;
    opt.directory = work;
    opt.module_base = img.data();
    opt.module_size = img.size();

    {   // Off by default: nothing is written.
        cdal::Library lib;
        CHECK(lib.init(opt));
        CHECK(lib.cache_file().empty());
        CHECK(lib.lookup(1).ok);
        CHECK(!fs::exists(work / "cache"));
    }
    opt.scan_cache = true;
    fs::path first_file;
    {   // First start: every lookup scans and is written down.
        cdal::Library lib;
        CHECK(lib.init(opt));
        CHECK(lib.cached() == 0);
        first_file = lib.cache_file();
        CHECK(first_file.parent_path() == work / "cache");
        CHECK(first_file.filename().string().rfind("scan-6A1B2C3D-", 0) == 0);
        for (const auto& [id, want] : expected) CHECK(lib.lookup(id).ok == want.has_value());
        const auto lines = read_lines(first_file);
        CHECK(lines.size() == expected.size() + 1);
        CHECK(!lines.empty() && lines[0].rfind("cdal-scan-cache 3 0x6A1B2C3D ", 0) == 0);
    }
    for (const auto old : {"cdal-scan-cache 1", "cdal-scan-cache 2"}) {
        // Old scans could remember false unique results or shifted vtable starts.
        auto lines = read_lines(first_file);
        lines.front().replace(0, std::strlen("cdal-scan-cache 3"), old);
        std::ofstream f(first_file, std::ios::binary | std::ios::trunc);
        for (const auto& line : lines) f << line << '\n';
        f.close();
        cdal::Library lib;
        CHECK(lib.init(opt));
        CHECK(lib.cached() == 0);
        for (const auto& [id, want] : expected) CHECK(lib.lookup(id).ok == want.has_value());
    }
    {   // Next start: the same results without scanning, failures included.
        cdal::Library lib;
        CHECK(lib.init(opt));
        CHECK(lib.cache_file() == first_file);
        CHECK(lib.cached() == expected.size());
        for (const auto& [id, want] : expected) {
            const auto r = lib.lookup(id);
            CHECK(r.ok == want.has_value());
            if (want) CHECK(r.value == *want && r.status == cdal::Status::Scanned);
            else CHECK(r.error.find("remembered") != std::string::npos);
        }
        CHECK(read_lines(first_file).size() == expected.size() + 1);  // nothing new to write
    }
    {   // A damaged line, an address outside the image and an unknown ID are not used; the entry is scanned again.
        auto lines = read_lines(first_file);
        std::ofstream f(first_file, std::ios::binary | std::ios::trunc);
        f << lines[0] << '\n';
        cdal::Library probe;
        CHECK(probe.init(opt));
        const auto kind1 = static_cast<unsigned>(probe.lookup(1).kind);
        const auto kind3 = static_cast<unsigned>(probe.lookup(3).kind);
        for (std::size_t i = 1; i < lines.size(); ++i) {
            if (lines[i].find(" 1 ", 8) == 8) {
                f << cache_line("1 " + std::to_string(kind1) + " ok 0x7FFFFFFF 1 0") << '\n';
            } else if (lines[i].find(" 3 ", 8) == 8) {
                auto bad = lines[i];
                bad[bad.size() - 3] ^= 1;  // a changed match count without a matching check
                f << bad << '\n';
            } else {
                f << lines[i] << '\n';
            }
        }
        f << cache_line("424242 " + std::to_string(kind3) + " ok 0x1300 1 0") << '\n';
        f.close();
        cdal::Library lib;
        CHECK(lib.init(opt));
        CHECK(lib.cached() == expected.size() - 2);
        CHECK(lib.lookup(1).ok && lib.lookup(1).value == 0x2040);
        CHECK(lib.lookup(3).ok && lib.lookup(3).value == 0x1300);
    }
    {   // A different database for the same executable starts a new file and deletes the old one.
        fs::copy_file(dir / "checks" / "scan" / "cdal-signatures.cdal", work / "cdal-signatures.cdal",
                      fs::copy_options::overwrite_existing);
        cdal::Library lib;
        CHECK(lib.init(opt));
        CHECK(lib.cached() == 0);
        CHECK(lib.cache_file() != first_file && !fs::exists(first_file));
        CHECK(lib.lookup(2).ok);
        CHECK(fs::exists(lib.cache_file()));
    }
    {   // A cache file that doesn't start with this exe's and database's header is replaced, not appended to.
        cdal::Library probe;
        CHECK(probe.init(opt));
        const auto file = probe.cache_file();
        { std::ofstream f(file, std::ios::binary | std::ios::trunc); f << "garbage\n"; }
        cdal::Library lib;
        CHECK(lib.init(opt));
        CHECK(lib.cached() == 0);
        CHECK(lib.lookup(2).ok);
        const auto lines = read_lines(file);
        CHECK(lines.size() == 2 && lines[0].rfind("cdal-scan-cache 3 ", 0) == 0);
    }
    std::error_code ec;
    fs::remove_all(work, ec);
}

int main(int argc, char** argv) {
#ifdef _WIN32
    test_unreadable_pages();
#endif
    test_pattern();
    test_recipe();
    test_bad_images();
    if (argc > 1) {
        test_fixture(argv[1]);
        test_safety_checks(argv[1]);
        test_checked_data(argv[1]);
        test_store32(argv[1]);
        test_hooked_start(argv[1]);
        test_func_ops(argv[1]);
        test_multi_scan(argv[1]);
        test_scan_sections(argv[1]);
        test_overlay_hit_limits(argv[1]);
        test_batch_prefetch(argv[1]);
        test_pack(argv[1]);
        test_adapters(argv[1]);
        test_scan_cache(argv[1]);
    }
    else std::fprintf(stderr, "no fixture folder given; skipping fixture tests\n");
    if (g_failures) std::fprintf(stderr, "%d check(s) failed\n", g_failures);
    else std::puts("all tests passed");
    return g_failures ? 1 : 0;
}
