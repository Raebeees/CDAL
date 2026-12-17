// Hook manager tests: real hooks on functions in this executable.
// Argument: the fixture folder (for the id-based tests and hooks.log).
#include <cdal/hooks.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <new>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#define NOINLINE __declspec(noinline)
#define ARG0 rcx
#else
#include <dlfcn.h>
#include <signal.h>
#include <sys/mman.h>
#include <unistd.h>
#define NOINLINE __attribute__((noinline))
#define ARG0 rdi
#endif

static int g_failures = 0;
#define CHECK(cond)                                                                         \
    do {                                                                                    \
        if (!(cond)) {                                                                      \
            std::fprintf(stderr, "%s:%d: CHECK(%s) [%s]\n", __FILE__, __LINE__, #cond,     \
                         cdal_last_error());                                                \
            ++g_failures;                                                                   \
        }                                                                                   \
    } while (0)

// Targets are big enough to hold a 14-byte absolute jump and are never inlined.
volatile int g_sink = 0;
std::string g_trace;

#define TARGET_BODY(expr)  \
    volatile int x = (expr); \
    x = x * 3;             \
    x = x / 3;             \
    g_sink = x;            \
    g_sink = g_sink + 1;   \
    return x

extern "C" NOINLINE int target_add(int a, int b) { TARGET_BODY(a + b); }
extern "C" NOINLINE int target_mid(int a) { TARGET_BODY(a); }
extern "C" NOINLINE int target_patch(int a) { TARGET_BODY(a + 1); }
extern "C" NOINLINE int target_conflict(int a) { TARGET_BODY(a + 2); }
extern "C" NOINLINE int target_concurrent(int a) { TARGET_BODY(a + 3); }
extern "C" NOINLINE int target_foreign(int a) { TARGET_BODY(a + 4); }
extern "C" NOINLINE int target_mixed(int a) { TARGET_BODY(a + 5); }
extern "C" NOINLINE int target_mixed2(int a, int b) { TARGET_BODY(a + b); }
extern "C" NOINLINE int target_convert(int a) { TARGET_BODY(a + 6); }
extern "C" NOINLINE int target_reuse1(int a) { TARGET_BODY(a + 7); }
extern "C" NOINLINE int target_reuse2(int a) { TARGET_BODY(a + 8); }
extern "C" NOINLINE int target_reuse3(int a) { TARGET_BODY(a + 9); }
extern "C" NOINLINE int target_reuse4(int a) { TARGET_BODY(a + 10); }
extern "C" NOINLINE int target_unlink(int a, int b) { TARGET_BODY(a + b); }
extern "C" NOINLINE int target_mid_unhook(int a) { TARGET_BODY(a + 11); }
extern "C" NOINLINE int target_orig_fn(int a) { TARGET_BODY(a + 12); }
extern "C" NOINLINE int target_orig_mid(int a) { TARGET_BODY(a + 13); }
extern "C" NOINLINE int target_orig_patch(int a) { TARGET_BODY(a + 14); }

// Call through volatile pointers so the compiler can't fold the calls.
template <class F>
F opaque(F f) {
    volatile F v = f;
    return v;
}

using AddFn = int (*)(int, int);
static void* g_orig_a = nullptr;
static void* g_orig_b = nullptr;
static void* g_orig_c = nullptr;
static int detour_a(int a, int b) { g_trace += 'A'; return reinterpret_cast<AddFn>(g_orig_a)(a, b) + 1; }
static int detour_b(int a, int b) { g_trace += 'B'; return reinterpret_cast<AddFn>(g_orig_b)(a, b) + 10; }
static int detour_c(int a, int b) { g_trace += 'C'; return reinterpret_cast<AddFn>(g_orig_c)(a, b) + 100; }

static cdal_hook_options opts(const char* owner, int priority) {
    cdal_hook_options o{};
    o.struct_size = sizeof o;
    o.owner = owner;
    o.priority = priority;
    return o;
}

static std::uintptr_t addr(const void* f) { return reinterpret_cast<std::uintptr_t>(f); }
#define FN(f) addr(reinterpret_cast<const void*>(&f))

static void test_function_chain() {
    auto add = opaque(&target_add);
    CHECK(add(2, 3) == 5);

    cdal_hook_handle ha = 0, hb = 0, hc = 0;
    auto oa = opts("ModA", 0), ob = opts("ModB", 10), oc = opts("ModC", 5);
    CHECK(cdal_hook_function(FN(target_add), reinterpret_cast<void*>(&detour_a), &g_orig_a, &oa, &ha) == CDAL_OK);
    g_trace.clear();
    CHECK(add(2, 3) == 6 && g_trace == "A");

    CHECK(cdal_hook_function(FN(target_add), reinterpret_cast<void*>(&detour_b), &g_orig_b, &ob, &hb) == CDAL_OK);
    CHECK(cdal_hook_function(FN(target_add), reinterpret_cast<void*>(&detour_c), &g_orig_c, &oc, &hc) == CDAL_OK);
    g_trace.clear();
    CHECK(add(2, 3) == 116);
    CHECK(g_trace == "BCA");  // priority 10, 5, 0

    CHECK(cdal_unhook(hc) == CDAL_OK);
    g_trace.clear();
    CHECK(add(2, 3) == 16 && g_trace == "BA");
    // A stale original keeps working: C's stub still leads into the chain.
    CHECK(reinterpret_cast<AddFn>(g_orig_c)(2, 3) >= 5);

    CHECK(cdal_unhook(hb) == CDAL_OK);
    CHECK(cdal_unhook(ha) == CDAL_OK);
    g_trace.clear();
    CHECK(add(2, 3) == 5 && g_trace.empty());  // empty chain passes straight through

    CHECK(cdal_hook_function(FN(target_add), reinterpret_cast<void*>(&detour_a), &g_orig_a, &oa, &ha) == CDAL_OK);
    g_trace.clear();
    CHECK(add(2, 3) == 6 && g_trace == "A");
    CHECK(cdal_unhook(ha) == CDAL_OK);
    CHECK(cdal_unhook(ha) == CDAL_E_ARGS);  // already gone
}

static void mid_double(cdal_context* ctx, void*) { ctx->ARG0 = ctx->ARG0 * 2; }
static void mid_add(cdal_context* ctx, void* user) { ctx->ARG0 = ctx->ARG0 + *static_cast<int*>(user); }

static void test_mid_chain() {
    auto mid = opaque(&target_mid);
    int ten = 10;
    cdal_hook_handle h1 = 0, h2 = 0;
    auto o1 = opts("ModAdd", 1), o2 = opts("ModDouble", 2);
    CHECK(cdal_hook_mid(FN(target_mid), &mid_add, &ten, &o1, &h1) == CDAL_OK);
    CHECK(mid(5) == 15);
    CHECK(cdal_hook_mid(FN(target_mid), &mid_double, nullptr, &o2, &h2) == CDAL_OK);
    CHECK(mid(5) == 20);  // doubled first (priority 2), then +10
    CHECK(cdal_unhook(h2) == CDAL_OK);
    CHECK(mid(5) == 15);

    // The C++ wrapper, with a capturing lambda.
    int calls = 0;
    {
        auto h = cdal::hooks::MidHook::create_at(
            FN(target_mid), [&](cdal_context& ctx) { ++calls; ctx.ARG0 = ctx.ARG0 + 100; }, {"Lambda", -1});
        CHECK(h);
        CHECK(mid(5) == 115 && calls == 1);
    }
    CHECK(mid(5) == 15 && calls == 1);  // wrapper unhooked on destruction
    CHECK(cdal_unhook(h1) == CDAL_OK);
    CHECK(mid(5) == 5);
}

static void test_patches_and_conflicts() {
    auto p = opaque(&target_patch);
    CHECK(p(1) == 2);
    // mov eax, 7; ret
    const std::uint8_t ret7[] = {0xB8, 0x07, 0x00, 0x00, 0x00, 0xC3};
    cdal_hook_handle hp = 0, hx = 0;
    auto o = opts("Patcher", 0), other = opts("Other", 0);
    CHECK(cdal_patch(FN(target_patch), ret7, sizeof ret7, &o, &hp) == CDAL_OK);
    CHECK(p(1) == 7);
    CHECK(cdal_patch(FN(target_patch) + 2, ret7, 2, &other, &hx) == CDAL_E_CONFLICT);
    CHECK(std::strstr(cdal_last_error(), "Patcher") != nullptr);
    void* orig = nullptr;
    CHECK(cdal_hook_function(FN(target_patch), reinterpret_cast<void*>(&detour_a), &orig, &other, &hx) ==
          CDAL_E_CONFLICT);
    CHECK(cdal_unhook(hp) == CDAL_OK);
    CHECK(p(1) == 2);

    // A patch over a hook is refused, and so is a mid hook inside the bytes a function hook moved.
    cdal_hook_handle hf = 0;
    auto of = opts("FnHooker", 0);
    CHECK(cdal_hook_function(FN(target_conflict), reinterpret_cast<void*>(&detour_a), &g_orig_a, &of, &hf) == CDAL_OK);
    CHECK(cdal_patch(FN(target_conflict) + 1, ret7, 1, &other, &hx) == CDAL_E_CONFLICT);
    CHECK(std::strstr(cdal_last_error(), "FnHooker") != nullptr);
    CHECK(cdal_hook_mid(FN(target_conflict) + 1, &mid_double, nullptr, &other, &hx) == CDAL_E_CONFLICT);
    CHECK(cdal_unhook(hf) == CDAL_OK);

    // Argument checks.
    cdal_hook_options bad{};
    CHECK(cdal_patch(FN(target_patch), ret7, 1, &bad, &hx) == CDAL_E_ARGS);
    auto noowner = opts("", 0);
    CHECK(cdal_patch(FN(target_patch), ret7, 1, &noowner, &hx) == CDAL_E_ARGS);
    CHECK(cdal_unhook(987654) == CDAL_E_ARGS);
}

// cdal_read_original gives back the game's bytes under every kind of CDAL change, and the bytes
// around them from memory.
static std::vector<std::uint8_t> bytes_at(std::uintptr_t a, std::size_t n) {
    std::vector<std::uint8_t> v(n);
    std::memcpy(v.data(), reinterpret_cast<const void*>(a), n);
    return v;
}

static void test_read_original() {
    constexpr std::size_t kSpan = 24;
    const std::uintptr_t fn = FN(target_orig_fn), mid = FN(target_orig_mid), pt = FN(target_orig_patch);
    const auto fn0 = bytes_at(fn, kSpan), mid0 = bytes_at(mid, kSpan), pt0 = bytes_at(pt, kSpan);
    std::vector<std::uint8_t> got(kSpan);
    uint32_t changed = 7;
    CHECK(cdal_read_original(fn, got.data(), kSpan, &changed) == CDAL_OK && changed == 0 && got == fn0);

    auto o = opts("Reader", 0);
    cdal_hook_handle hf = 0, hm = 0, hm2 = 0, hp = 0;
    CHECK(cdal_hook_function(fn, reinterpret_cast<void*>(&detour_a), &g_orig_a, &o, &hf) == CDAL_OK);
    CHECK(bytes_at(fn, kSpan) != fn0);
    CHECK(cdal_read_original(fn, got.data(), kSpan, &changed) == CDAL_OK && changed == 1 && got == fn0);
    // A range that starts inside the jump, and one that ends inside it.
    CHECK(cdal_read_original(fn + 3, got.data(), 8, nullptr) == CDAL_OK &&
          std::memcmp(got.data(), fn0.data() + 3, 8) == 0);
    CHECK(cdal_read_original(fn - 2, got.data(), 4, &changed) == CDAL_OK && changed == 1 && got[2] == fn0[0] &&
          got[3] == fn0[1] && got[0] == *reinterpret_cast<const std::uint8_t*>(fn - 2));
    // Unhooking leaves CDAL's jump in place, so the copy still counts.
    CHECK(cdal_unhook(hf) == CDAL_OK);
    CHECK(cdal_read_original(fn, got.data(), kSpan, &changed) == CDAL_OK && changed == 1 && got == fn0);

    // A mid hook, then a function hook joining it: the bytes are still the game's.
    CHECK(cdal_hook_mid(mid, &mid_double, nullptr, &o, &hm) == CDAL_OK);
    CHECK(cdal_read_original(mid, got.data(), kSpan, &changed) == CDAL_OK && changed == 1 && got == mid0);
    CHECK(cdal_hook_function(mid, reinterpret_cast<void*>(&detour_b), &g_orig_b, &o, &hm2) == CDAL_OK);
    CHECK(cdal_read_original(mid, got.data(), kSpan, &changed) == CDAL_OK && changed == 1 && got == mid0);
    CHECK(cdal_unhook(hm2) == CDAL_OK && cdal_unhook(hm) == CDAL_OK);

    // A patch in the middle of the range, and after it is removed.
    const std::uint8_t ret7[] = {0xB8, 0x07, 0x00, 0x00, 0x00, 0xC3};
    CHECK(cdal_patch(pt + 4, ret7, sizeof ret7, &o, &hp) == CDAL_OK);
    CHECK(cdal_read_original(pt, got.data(), kSpan, &changed) == CDAL_OK && changed == 1 && got == pt0);
    CHECK(cdal_unhook(hp) == CDAL_OK);
    CHECK(cdal_read_original(pt, got.data(), kSpan, &changed) == CDAL_OK && changed == 0 && got == pt0);

    // C++ wrapper and argument checks.
    bool c = false;
    std::string err;
    CHECK(cdal::hooks::read_original(fn, kSpan, &c, &err) == fn0 && c);
    CHECK(cdal::hooks::read_original(fn, 0, &c, &err).empty() && !err.empty());
    CHECK(cdal_read_original(fn, nullptr, 4, nullptr) == CDAL_E_ARGS);
    CHECK(cdal_read_original(fn, got.data(), 0, nullptr) == CDAL_E_ARGS);
    CHECK(cdal_read_original(~std::uintptr_t{0} - 2, got.data(), 8, nullptr) == CDAL_E_ARGS);
}

// Function and mid hooks on one address: the mid hooks run first, with the registers the caller
// passed, then the function chain. Either kind may come first.
static void test_mixed_kinds() {
    auto f = opaque(&target_mixed);
    CHECK(f(1) == 6);
    cdal_hook_handle hf = 0, hm = 0, hm2 = 0;
    auto of = opts("FnHooker", 0), om = opts("MidHooker", 0);
    // Function hook first, then a mid hook joins it.
    CHECK(cdal_hook_function(FN(target_mixed), reinterpret_cast<void*>(&detour_a), &g_orig_a, &of, &hf) == CDAL_OK);
    CHECK(f(1) == 7);                    // (1 + 5) + 1
    CHECK(cdal_hook_mid(FN(target_mixed), &mid_double, nullptr, &om, &hm) == CDAL_OK);
    g_trace.clear();
    CHECK(f(1) == 8 && g_trace == "A");  // doubled to 2 first, then (2 + 5) + 1
    CHECK(cdal_unhook(hf) == CDAL_OK);
    CHECK(f(1) == 7);                    // mid hook alone: 2 + 5
    CHECK(cdal_unhook(hm) == CDAL_OK);
    CHECK(f(1) == 6);

    // Mid hook first on a fresh address, then a function hook: the mid hook keeps running.
    auto g = opaque(&target_mixed2);
    int ten = 10;
    cdal_hook_handle hg = 0;
    CHECK(g(1, 2) == 3);
    CHECK(cdal_hook_mid(FN(target_mixed2), &mid_add, &ten, &om, &hm2) == CDAL_OK);
    CHECK(g(1, 2) == 13);
    CHECK(cdal_hook_function(FN(target_mixed2), reinterpret_cast<void*>(&detour_b), &g_orig_b, &of, &hg) == CDAL_OK);
    CHECK(g(1, 2) == 23);                // (11 + 2) + 10
    cdal_hook_info info{};
    info.struct_size = sizeof info;
    int kinds = 0;
    for (uint32_t i = 0; i < cdal_hook_count(); ++i)
        if (cdal_hook_at(i, &info) == CDAL_OK && info.target == FN(target_mixed2)) kinds |= info.kind;
    CHECK(kinds == (CDAL_HOOK_FUNCTION | CDAL_HOOK_MID));
    CHECK(cdal_unhook(hm2) == CDAL_OK);
    CHECK(g(1, 2) == 13);
    CHECK(cdal_unhook(hg) == CDAL_OK);
    CHECK(g(1, 2) == 3);
}

// A function hook that joins a mid hook's address from inside that mid hook's callback: the callback
// still returns through the old mid hook's stub, so the conversion must not free it. New hooks placed
// before the callback returns could reuse freed memory; whether they do depends on the allocator, so
// this runs the path rather than proving the stub survives.
static void* g_orig_convert = nullptr;
static cdal_hook_handle g_convert_fn = 0, g_reuse[4] = {};
static int detour_convert(int a) { return reinterpret_cast<int (*)(int)>(g_orig_convert)(a) + 1000; }
static void mid_convert(cdal_context* ctx, void*) {
    ctx->ARG0 = ctx->ARG0 + 1;
    if (g_convert_fn) return;
    auto o = opts("Converter", 0);
    CHECK(cdal_hook_function(FN(target_convert), reinterpret_cast<void*>(&detour_convert), &g_orig_convert, &o,
                             &g_convert_fn) == CDAL_OK);
    const std::uintptr_t reuse[] = {FN(target_reuse1), FN(target_reuse2), FN(target_reuse3), FN(target_reuse4)};
    for (int i = 0; i < 4; ++i) CHECK(cdal_hook_mid(reuse[i], &mid_double, nullptr, &o, &g_reuse[i]) == CDAL_OK);
}

static void test_conversion_from_a_callback() {
    auto f = opaque(&target_convert);
    cdal_hook_handle hm = 0;
    auto o = opts("MidFirst", 0);
    CHECK(cdal_hook_mid(FN(target_convert), &mid_convert, nullptr, &o, &hm) == CDAL_OK);
    CHECK(f(1) == 8);     // (1 + 1) + 6, through the old stub, while the site becomes a function hook
    CHECK(f(1) == 1008);  // mid hook first, then the function hook
    CHECK(cdal_unhook(g_convert_fn) == CDAL_OK);
    CHECK(cdal_unhook(hm) == CDAL_OK);
    CHECK(f(1) == 7);
    for (auto h : g_reuse) CHECK(cdal_unhook(h) == CDAL_OK);
    CHECK(opaque(&target_reuse1)(1) == 8);
}

// A thread still inside a removed hook's detour calls its stale original(). That must lead to the
// hooks that are still placed, never into one removed after it (audit F03).
static void* g_orig_x = nullptr;
static void* g_orig_y = nullptr;
static void* g_orig_z = nullptr;
static void* g_orig_w = nullptr;
static int detour_x(int a, int b) { g_trace += 'X'; return reinterpret_cast<AddFn>(g_orig_x)(a, b); }
static int detour_y(int a, int b) { g_trace += 'Y'; return reinterpret_cast<AddFn>(g_orig_y)(a, b); }
static int detour_z(int a, int b) { g_trace += 'Z'; return reinterpret_cast<AddFn>(g_orig_z)(a, b); }
static int detour_w(int a, int b) { g_trace += 'W'; return reinterpret_cast<AddFn>(g_orig_w)(a, b); }

static void test_stale_original_skips_removed_hooks() {
    auto f = opaque(&target_unlink);
    cdal_hook_handle hx = 0, hy = 0, hz = 0, hw = 0;
    auto ox = opts("ModX", 2), oy = opts("ModY", 1), oz = opts("ModZ", 0), ow = opts("ModW", 0);
    CHECK(cdal_hook_function(FN(target_unlink), reinterpret_cast<void*>(&detour_x), &g_orig_x, &ox, &hx) == CDAL_OK);
    CHECK(cdal_hook_function(FN(target_unlink), reinterpret_cast<void*>(&detour_y), &g_orig_y, &oy, &hy) == CDAL_OK);
    CHECK(cdal_hook_function(FN(target_unlink), reinterpret_cast<void*>(&detour_z), &g_orig_z, &oz, &hz) == CDAL_OK);
    g_trace.clear();
    CHECK(f(2, 3) == 5 && g_trace == "XYZ");

    const auto stale_y = reinterpret_cast<AddFn>(g_orig_y);
    CHECK(cdal_unhook(hy) == CDAL_OK);
    CHECK(cdal_unhook(hz) == CDAL_OK);
    g_trace.clear();
    CHECK(stale_y(2, 3) == 5 && g_trace.empty());  // Z is gone too: straight to the game's function

    CHECK(cdal_hook_function(FN(target_unlink), reinterpret_cast<void*>(&detour_w), &g_orig_w, &ow, &hw) == CDAL_OK);
    g_trace.clear();
    CHECK(stale_y(2, 3) == 5 && g_trace == "W");  // W took the place below Y
    g_trace.clear();
    CHECK(f(2, 3) == 5 && g_trace == "XW");
    CHECK(cdal_unhook(hx) == CDAL_OK);
    CHECK(cdal_unhook(hw) == CDAL_OK);
    g_trace.clear();
    CHECK(f(2, 3) == 5 && g_trace.empty());
}

// A mid callback that removes a later one at the same site: the thread already holds the call list,
// but the removed callback must not run, and its C++ callback must still be valid memory (audit F02).
static cdal::hooks::MidHook* g_later = nullptr;
static int g_later_calls = 0;
static void test_mid_unhook_during_dispatch() {
    auto f = opaque(&target_mid_unhook);
    auto later = cdal::hooks::MidHook::create_at(
        FN(target_mid_unhook), [](cdal_context& ctx) { ++g_later_calls; ctx.ARG0 = ctx.ARG0 + 100; }, {"Later", 1});
    auto first = cdal::hooks::MidHook::create_at(
        FN(target_mid_unhook), [](cdal_context&) { if (g_later) g_later->reset(); }, {"First", 2});
    CHECK(later && first);
    g_later = &later;
    CHECK(f(1) == 12 && g_later_calls == 0);
    CHECK(!later);
    g_later = nullptr;
    first.reset();
    CHECK(f(1) == 12);
}

// SafetyHook moves the bytes under its jump into a trampoline and widens short branches there; a
// branch to a place inside those bytes is right only forward with nothing widened in between, so CDAL
// refuses the rest (audit F05). Machine code in a page of its own, so the bytes are exact.
using NoArgFn = int (*)();
static void* g_orig_moved = nullptr;
static int detour_moved() { return reinterpret_cast<NoArgFn>(g_orig_moved)() + 1; }

static void test_branches_inside_the_moved_bytes() {
#ifdef _WIN32
    auto* page = static_cast<std::uint8_t*>(::VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
#else
    void* mapped = ::mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    auto* page = mapped == MAP_FAILED ? nullptr : static_cast<std::uint8_t*>(mapped);
#endif
    CHECK(page != nullptr);
    if (!page) return;
    std::memset(page, 0xCC, 4096);
    const std::uint8_t loop[] = {0xFF, 0xC9, 0x75, 0xFC, 0x90, 0x89, 0xC8, 0xC3};     // dec ecx; jne back to it
    const std::uint8_t across[] = {0x74, 0x02, 0xEB, 0x00, 0x90, 0x90, 0xC3};         // je over a short jmp
    const std::uint8_t forward[] = {0x74, 0x01, 0x90, 0x90, 0x90, 0xB8, 0x07, 0x00, 0x00, 0x00, 0xC3};  // returns 7
    std::memcpy(page, loop, sizeof loop);
    std::memcpy(page + 64, across, sizeof across);
    std::memcpy(page + 128, forward, sizeof forward);
    const auto at = reinterpret_cast<std::uintptr_t>(page);

    auto o = opts("Mover", 0);
    cdal_hook_handle h = 0;
    void* orig = nullptr;
    CHECK(cdal_hook_function(at, reinterpret_cast<void*>(&detour_moved), &orig, &o, &h) == CDAL_E_HOOK_FAILED);
    CHECK(std::strstr(cdal_last_error(), "inside the bytes") != nullptr);
    CHECK(cdal_hook_mid(at, &mid_double, nullptr, &o, &h) == CDAL_E_HOOK_FAILED);
    CHECK(cdal_hook_function(at + 64, reinterpret_cast<void*>(&detour_moved), &orig, &o, &h) == CDAL_E_HOOK_FAILED);
    CHECK(std::memcmp(page, loop, sizeof loop) == 0);  // nothing written

    const auto f = reinterpret_cast<NoArgFn>(page + 128);
    CHECK(f() == 7);
    CHECK(cdal_hook_function(at + 128, reinterpret_cast<void*>(&detour_moved), &g_orig_moved, &o, &h) == CDAL_OK);
    CHECK(f() == 8);  // through the trampoline's widened je
    CHECK(cdal_unhook(h) == CDAL_OK);
    CHECK(f() == 7);
}

static std::atomic<int> g_ready{0};
static void* g_conc_orig[8];
template <int I>
int conc_detour(int a) {
    g_trace += static_cast<char>('0' + I);
    return reinterpret_cast<int (*)(int)>(g_conc_orig[I])(a);
}

template <int... I>
static void test_concurrent_impl(std::integer_sequence<int, I...>) {
    void* detours[] = {reinterpret_cast<void*>(&conc_detour<I>)...};
    std::vector<std::thread> threads;
    cdal_hook_handle handles[8] = {};
    cdal_result results[8] = {};
    static const char* names[] = {"T0", "T1", "T2", "T3", "T4", "T5", "T6", "T7"};
    for (int i = 0; i < 8; ++i) {
        threads.emplace_back([&, i] {
            auto o = opts(names[i], i);
            ++g_ready;
            while (g_ready.load() < 8) {
            }
            results[i] = cdal_hook_function(FN(target_concurrent), detours[i], &g_conc_orig[i], &o, &handles[i]);
        });
    }
    for (auto& t : threads) t.join();
    for (int i = 0; i < 8; ++i) CHECK(results[i] == CDAL_OK);
    g_trace.clear();
    CHECK(opaque(&target_concurrent)(1) == 4);
    CHECK(g_trace == "76543210");
    for (auto h : handles) CHECK(cdal_unhook(h) == CDAL_OK);
}

// A function in a system library. Not &strlen: sanitizers and static runtimes can place that in this executable.
static std::uintptr_t system_library_function() {
#ifdef _WIN32
    return addr(reinterpret_cast<const void*>(::GetProcAddress(::GetModuleHandleW(L"kernel32.dll"), "GetTickCount")));
#else
    void* libc = ::dlopen("libc.so.6", RTLD_NOW | RTLD_NOLOAD);
    return libc ? addr(::dlsym(libc, "getpid")) : 0;
#endif
}

static void test_foreign_detection() {
    // Simulate another mod's hook: the target starts with jmp [rip+0] -> a function in another module.
    auto* p = reinterpret_cast<std::uint8_t*>(FN(target_foreign));
    const std::uintptr_t dest = system_library_function();
    CHECK(dest != 0);
#ifdef _WIN32
    DWORD old;
    CHECK(VirtualProtect(p, 14, PAGE_EXECUTE_READWRITE, &old));
#else
    const long page = sysconf(_SC_PAGESIZE);
    auto* start = reinterpret_cast<std::uint8_t*>(reinterpret_cast<std::uintptr_t>(p) & ~static_cast<std::uintptr_t>(page - 1));
    CHECK(mprotect(start, static_cast<std::size_t>(page) * 2, PROT_READ | PROT_WRITE | PROT_EXEC) == 0);
#endif
    const std::uint8_t jmp[6] = {0xFF, 0x25, 0, 0, 0, 0};
    std::memcpy(p, jmp, 6);
    std::memcpy(p + 6, &dest, 8);

    void* orig = nullptr;
    cdal_hook_handle h = 0;
    auto o = opts("Late", 0);
    CHECK(cdal_hook_function(FN(target_foreign), reinterpret_cast<void*>(&detour_a), &orig, &o, &h) == CDAL_OK);
    bool found = false;
    for (const auto& info : cdal::hooks::list()) {
        if (info.target != FN(target_foreign)) continue;
        found = true;
        CHECK(!info.foreign.empty());
        std::fprintf(stderr, "foreign hook detected: %s\n", info.foreign.c_str());
    }
    CHECK(found);
    CHECK(cdal_unhook(h) == CDAL_OK);
}

#ifdef _WIN32
// PF-027: Windows forwards many exports with a jump into another Windows DLL (user32.dll's
// GetDoubleClickTime is "jmp [__imp_NtUserGetDoubleClickTime]" into win32u.dll, kernel32.dll's
// IsDebuggerPresent is "rex.w jmp [...]" into kernelbase.dll). Hooking one is not hooking on top of
// another mod, so no outside hook may be reported. Skipped for an export that isn't such a stub here.
static void* g_orig_forwarded = nullptr;
static std::atomic<int> g_forwarded_calls{0};
static std::uintptr_t WINAPI detour_forwarded() {
    ++g_forwarded_calls;
    return reinterpret_cast<std::uintptr_t(WINAPI*)()>(g_orig_forwarded)();
}

static void test_windows_forwarding_not_foreign() {
    struct Case {
        const wchar_t* dll;
        const char* fn;
    };
    int tested = 0;
    for (const Case c : {Case{L"user32.dll", "GetDoubleClickTime"}, Case{L"kernel32.dll", "IsDebuggerPresent"}}) {
        const HMODULE m = ::LoadLibraryW(c.dll);
        const auto* p = m ? reinterpret_cast<const std::uint8_t*>(::GetProcAddress(m, c.fn)) : nullptr;
        if (!p) continue;
        const int skip = p[0] == 0x48 ? 1 : 0;
        if (p[skip] != 0xFF || p[skip + 1] != 0x25) {
            std::printf("forwarding: %s is no jump stub on this Windows, skipped\n", c.fn);
            continue;
        }
        std::int32_t d;
        std::memcpy(&d, p + 2 + skip, 4);
        std::uintptr_t dest;
        std::memcpy(&dest, p + 6 + skip + d, 8);
        HMODULE dest_mod = nullptr;
        ::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                             reinterpret_cast<LPCWSTR>(dest), &dest_mod);
        if (!dest_mod || dest_mod == m) continue;
        const auto before = ::GetProcAddress(m, c.fn);
        const auto expected = reinterpret_cast<std::uintptr_t(WINAPI*)()>(before)();
        cdal_hook_handle h = 0;
        auto o = opts("ForwardMod", 0);
        CHECK(cdal_hook_function(addr(p), reinterpret_cast<void*>(&detour_forwarded), &g_orig_forwarded, &o, &h) == CDAL_OK);
        bool found = false;
        for (const auto& info : cdal::hooks::list()) {
            if (info.target != addr(p)) continue;
            found = true;
            if (!info.foreign.empty()) std::fprintf(stderr, "%s reported as hooked outside CDAL by %s\n", c.fn, info.foreign.c_str());
            CHECK(info.foreign.empty());
        }
        CHECK(found);
        const int calls = g_forwarded_calls.load();
        CHECK(reinterpret_cast<std::uintptr_t(WINAPI*)()>(before)() == expected);
        CHECK(g_forwarded_calls.load() == calls + 1);
        CHECK(cdal_unhook(h) == CDAL_OK);
        ++tested;
    }
    std::printf("forwarding: %d Windows export stub(s) hooked without an outside-hook report\n", tested);
}
#endif

// A detour can run as soon as it is linked, on any thread, and it calls through its
// original pointer, so CDAL must write that pointer first. To check the order, the pointer
// lives on a read-only page: CDAL's write faults, and the fault handler calls the target
// before letting the write through. At that moment the detour must not be linked yet.
extern "C" NOINLINE int target_publish(int a) { TARGET_BODY(a + 5); }
extern "C" NOINLINE int target_publish_cpp(int a) { TARGET_BODY(a + 6); }

struct Probe {
    std::uint8_t* page = nullptr;
    std::size_t size = 0;
    int (*target)(int) = nullptr;  // called from the fault handler
    int faults = 0;
    int result = 0;
};
static Probe g_probe;
static int g_unpublished = 0;  // detour runs that found no original yet

static void probe_writable(bool writable) {
#ifdef _WIN32
    DWORD old;
    ::VirtualProtect(g_probe.page, g_probe.size, writable ? PAGE_READWRITE : PAGE_READONLY, &old);
#else
    ::mprotect(g_probe.page, g_probe.size, writable ? PROT_READ | PROT_WRITE : PROT_READ);
#endif
}

static bool probe_fault(std::uintptr_t at) {
    const auto page = reinterpret_cast<std::uintptr_t>(g_probe.page);
    if (!g_probe.target || at < page || at >= page + g_probe.size) return false;
    probe_writable(true);
    ++g_probe.faults;
    g_probe.result = g_probe.target(1);
    return true;
}

#ifdef _WIN32
static LONG CALLBACK probe_handler(EXCEPTION_POINTERS* e) {
    const auto* r = e->ExceptionRecord;
    return r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r->NumberParameters >= 2 && r->ExceptionInformation[0] == 1 &&
                   probe_fault(static_cast<std::uintptr_t>(r->ExceptionInformation[1]))
               ? EXCEPTION_CONTINUE_EXECUTION
               : EXCEPTION_CONTINUE_SEARCH;
}
#else
static struct sigaction g_previous_segv;
static void probe_handler(int, siginfo_t* info, void*) {
    // Not ours: put the previous handler back, and the retried access reaches it.
    if (!probe_fault(reinterpret_cast<std::uintptr_t>(info->si_addr))) ::sigaction(SIGSEGV, &g_previous_segv, nullptr);
}
#endif

// Runs install() with the page read-only, then checks what the target did when CDAL wrote to the page.
template <class Install>
static void probe_install(int (*target)(int), Install install) {
    const int unhooked = opaque(target)(1);
    g_probe.target = opaque(target);
    g_probe.faults = 0;
    g_probe.result = 0;
    g_unpublished = 0;
    probe_writable(false);
    install();
    probe_writable(true);
    g_probe.target = nullptr;
    CHECK(g_probe.faults == 1);
    CHECK(g_unpublished == 0);
    CHECK(g_probe.result == unhooked);  // the detour wasn't linked yet when its original was written
}

static void* const* g_publish_original = nullptr;
static int publish_detour(int a) {
    void* next = *const_cast<void* const volatile*>(g_publish_original);
    if (!next) {
        ++g_unpublished;
        return -1;
    }
    return reinterpret_cast<int (*)(int)>(next)(a) + 1000;
}

using PublishFn = int (*)(int);
static cdal::hooks::FunctionHook<PublishFn>* g_publish_hook = nullptr;
static int publish_detour_cpp(int a) {
    const auto next = g_publish_hook->original();
    if (!next) {
        ++g_unpublished;
        return -1;
    }
    return next(a) + 2000;
}

static void test_original_published_first() {
#ifdef _WIN32
    g_probe.size = 4096;
    g_probe.page = static_cast<std::uint8_t*>(::VirtualAlloc(nullptr, g_probe.size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    void* handler = ::AddVectoredExceptionHandler(1, &probe_handler);
    CHECK(handler != nullptr);
#else
    g_probe.size = static_cast<std::size_t>(sysconf(_SC_PAGESIZE));
    void* mapped = ::mmap(nullptr, g_probe.size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    g_probe.page = mapped == MAP_FAILED ? nullptr : static_cast<std::uint8_t*>(mapped);
    struct sigaction sa {};
    sa.sa_sigaction = &probe_handler;
    sa.sa_flags = SA_SIGINFO;
    sigemptyset(&sa.sa_mask);
    CHECK(::sigaction(SIGSEGV, &sa, &g_previous_segv) == 0);
#endif
    CHECK(g_probe.page != nullptr);
    if (!g_probe.page) return;

    // C API: the original pointer is the first word of the page.
    auto** slot = reinterpret_cast<void**>(g_probe.page);
    g_publish_original = slot;
    cdal_hook_handle h = 0;
    auto o = opts("Publish", 0);
    probe_install(&target_publish, [&] {
        CHECK(cdal_hook_function(FN(target_publish), reinterpret_cast<void*>(&publish_detour), slot, &o, &h) == CDAL_OK);
    });
    CHECK(opaque(&target_publish)(1) == 1006);
    CHECK(cdal_unhook(h) == CDAL_OK);

    // C++ wrapper: install() writes straight into the object, which here sits on the page.
    std::memset(g_probe.page, 0, g_probe.size);
    g_publish_hook = new (g_probe.page) cdal::hooks::FunctionHook<PublishFn>();
    probe_install(&target_publish_cpp, [] {
        std::string err;
        CHECK(g_publish_hook->install_at(FN(target_publish_cpp), &publish_detour_cpp, {"PublishCpp", 0}, &err));
    });
    CHECK(opaque(&target_publish_cpp)(1) == 2007);
    g_publish_hook->reset();
    CHECK(opaque(&target_publish_cpp)(1) == 7);
    g_publish_hook->~FunctionHook();
    g_publish_hook = nullptr;

#ifdef _WIN32
    ::RemoveVectoredExceptionHandler(handler);
    ::VirtualFree(g_probe.page, 0, MEM_RELEASE);
#else
    ::sigaction(SIGSEGV, &g_previous_segv, nullptr);
    ::munmap(g_probe.page, g_probe.size);
#endif
    g_probe.page = nullptr;
}

#ifdef _WIN32
struct AdapterTestReq {
    std::uint32_t kind;
    std::uint32_t extra;
};

static volatile std::uint64_t g_adpt_sink = 0;
static DWORD g_detour_saw_gle = 0;
static DWORD g_target_saw_gle = 0;
static bool g_throw_in_target = false;
static bool g_throw_in_detour = false;
static std::uintptr_t g_mid_saw_mgr = 0;
static std::uintptr_t g_mid_saw_req = 0;
static std::uintptr_t g_mid_saw_ret = 0;
static const AdapterTestReq* g_mid_override_req = nullptr;
static void* g_adpt_orig_39 = nullptr;
static void* g_adpt_orig_39_hi = nullptr;
static void* g_adpt_orig_6322 = nullptr;
static void* g_adpt_orig_const = nullptr;

NOINLINE std::uint32_t* adpt_target_queue_out(void* mgr, std::uint32_t* result_out, const AdapterTestReq* req) {
    volatile std::uint64_t x = reinterpret_cast<std::uintptr_t>(mgr) + (req ? req->kind : 0);
    x = x * 3;
    x = x / 3;
    g_adpt_sink = x;
    g_target_saw_gle = ::GetLastError();
    if (g_throw_in_target) throw std::runtime_error("target_unwind");
    if (result_out) *result_out = req ? (0x40u + req->kind) : 0x40u;
    g_trace += "T;";
    return result_out;
}

extern "C" NOINLINE int adpt_target_const_6arg(int a, int b, int c, int const_ins, int d, int e) {
    volatile int x = a + b + c + const_ins + d + e;
    x = x * 3;
    x = x / 3;
    g_sink = x;
    return x;
}

using OldQueueFn = void (*)(void*, const AdapterTestReq*);
using NewQueueFn = std::uint32_t* (*)(void*, std::uint32_t*, const AdapterTestReq*);
using OldConst5Fn = int (*)(int, int, int, int, int);

static bool g_skip_orig_39 = false;
static bool g_call_twice_39 = false;
static bool g_recurse_39 = false;

static void adpt_detour_39(void* mgr, const AdapterTestReq* req) {
    g_detour_saw_gle = ::GetLastError();
    g_trace += "D39;";
    if (g_throw_in_detour) throw std::runtime_error("detour_unwind");
    if (g_recurse_39) {
        g_recurse_39 = false;
        std::uint32_t nested_out = 0x9999u;
        AdapterTestReq nested_req{2, 0};
        opaque(&adpt_target_queue_out)(mgr, &nested_out, &nested_req);
        CHECK(nested_out == 0x42u);
    }
    if (g_skip_orig_39) return;
    ::SetLastError(0x1357u);
    opaque(reinterpret_cast<OldQueueFn>(g_adpt_orig_39))(mgr, req);
    CHECK(::GetLastError() == 0x1357u);
    if (g_call_twice_39) {
        AdapterTestReq r2{5, 0};
        opaque(reinterpret_cast<OldQueueFn>(g_adpt_orig_39))(mgr, &r2);
    }
}

static void adpt_detour_39_hi(void* mgr, const AdapterTestReq* req) {
    g_trace += "H39;";
    opaque(reinterpret_cast<OldQueueFn>(g_adpt_orig_39_hi))(mgr, req);
}

static std::uint32_t* adpt_detour_6322(void* mgr, std::uint32_t* out, const AdapterTestReq* req) {
    g_trace += "N6322;";
    return opaque(reinterpret_cast<NewQueueFn>(g_adpt_orig_6322))(mgr, out, req);
}

static int adpt_detour_const(int a, int b, int c, int d, int e) {
    return opaque(reinterpret_cast<OldConst5Fn>(g_adpt_orig_const))(a, b, c, d + 10, e);
}

static void adpt_mid_cb(cdal_context* ctx, void*) {
    g_mid_saw_mgr = ctx->rcx;
    g_mid_saw_req = ctx->rdx;
    g_mid_saw_ret = ctx->rsp ? *reinterpret_cast<const std::uintptr_t*>(ctx->rsp) : 0;
    if (g_mid_override_req) ctx->rdx = reinterpret_cast<std::uintptr_t>(g_mid_override_req);
}

static std::vector<std::uint8_t> build_live_adapter_db(const void* base_ptr, std::uint32_t ts, std::uint32_t soi,
                                                       bool checked_flag) {
    const auto base = reinterpret_cast<std::uintptr_t>(base_ptr);
    const std::uint64_t rva_6322 = FN(adpt_target_queue_out) - base;
    const std::uint64_t rva_const = FN(adpt_target_const_6arg) - base;
    auto push_u16 = [](std::vector<std::uint8_t>& b, std::uint16_t v) {
        const auto off = b.size(); b.resize(off + 2); std::memcpy(b.data() + off, &v, 2);
    };
    auto push_u32 = [](std::vector<std::uint8_t>& b, std::uint32_t v) {
        const auto off = b.size(); b.resize(off + 4); std::memcpy(b.data() + off, &v, 4);
    };
    auto push_u64 = [](std::vector<std::uint8_t>& b, std::uint64_t v) {
        const auto off = b.size(); b.resize(off + 8); std::memcpy(b.data() + off, &v, 8);
    };
    struct EDef { std::uint32_t id; std::uint8_t kind; std::uint8_t st; std::uint64_t val; const char* name; };
    const EDef defs[] = {
        {39, 1, 0, 0, "LoadingManager::QueueRequest"},
        {40, 1, 0, 0, "Test::ConstOld5"},
        {41, 1, 0, 0, "Test::ConstChecked"},
        {6322, 1, 2, rva_6322, "LoadingManager::QueueRequestOut"},
        {6329, 1, 2, rva_const, "Test::ConstNew6"},
    };
    std::vector<std::uint8_t> strings, ebytes, abytes, chkd;
    for (const auto& d : defs) {
        const auto off = static_cast<std::uint32_t>(strings.size());
        strings.insert(strings.end(), d.name, d.name + std::strlen(d.name) + 1);
        push_u32(ebytes, d.id);
        ebytes.push_back(d.kind);
        ebytes.push_back(d.st);
        push_u16(ebytes, 0);
        push_u32(ebytes, off);
        push_u32(ebytes, 0);
        push_u64(ebytes, d.val);
    }
    auto emit_ad = [&](std::uint32_t id, std::uint32_t tid, std::uint8_t flags, std::uint8_t oa, std::uint8_t pa,
                       std::uint8_t pb, std::uint64_t imm) {
        push_u32(abytes, id);
        push_u32(abytes, tid);
        abytes.push_back(1);  // InsertArg
        abytes.push_back(flags);
        abytes.push_back(oa);
        abytes.push_back(pa);
        abytes.push_back(pb);
        abytes.push_back(0); abytes.push_back(0); abytes.push_back(0);
        push_u64(abytes, imm);
        push_u64(abytes, 0);
    };
    abytes.insert(abytes.end(), {'A', 'D', 'P', 'T'});
    push_u32(abytes, 1);
    push_u32(abytes, 3);
    push_u32(abytes, 0);
    emit_ad(39, 6322, static_cast<std::uint8_t>(2u | (checked_flag ? 1u : 0u)), 2, 1, 4, 0);
    emit_ad(40, 6329, 4u, 5, 3, 4, 0x777u);          // const insert at pos=3, old_arity=5 (unchecked)
    emit_ad(41, 6329, static_cast<std::uint8_t>(4u | 1u), 5, 3, 4, 0x777u);  // checked const insert
    chkd.insert(chkd.end(), {'C', 'H', 'K', 'D'});
    push_u32(chkd, 1);
    push_u32(chkd, 2);
    push_u32(chkd, 6322);
    push_u32(chkd, 6329);

    const std::uint32_t eoff = 64, soff = eoff + static_cast<std::uint32_t>(ebytes.size()),
                        stoff = soff + static_cast<std::uint32_t>(abytes.size());
    std::vector<std::uint8_t> out;
    out.insert(out.end(), {'C', 'D', 'A', 'L'});
    push_u16(out, 1);
    push_u16(out, static_cast<std::uint16_t>(0x01u | 0x04u | 0x10u));
    push_u32(out, ts);
    push_u32(out, soi);
    push_u32(out, 5);
    push_u32(out, eoff);
    push_u32(out, 0);
    push_u32(out, soff);
    push_u32(out, stoff);
    push_u32(out, static_cast<std::uint32_t>(strings.size()));
    std::uint8_t bname[24]{};
    std::memcpy(bname, "1.0.adapter.test", 16);
    out.insert(out.end(), bname, bname + 24);
    out.insert(out.end(), ebytes.begin(), ebytes.end());
    out.insert(out.end(), abytes.begin(), abytes.end());
    out.insert(out.end(), strings.begin(), strings.end());
    out.insert(out.end(), chkd.begin(), chkd.end());
    return out;
}

static void test_insert_arg_adapters(const std::filesystem::path& fixture) {
    HMODULE mod = ::GetModuleHandleW(nullptr);
    const auto* mod_bytes = reinterpret_cast<const std::uint8_t*>(mod);
    std::uint32_t lfanew = 0, ts = 0, soi = 0;
    std::memcpy(&lfanew, mod_bytes + 0x3C, 4);
    std::memcpy(&ts, mod_bytes + lfanew + 8, 4);
    std::memcpy(&soi, mod_bytes + lfanew + 24 + 56, 4);
    const auto db_bytes = build_live_adapter_db(mod, ts, soi, false);
    const std::string dir = (fixture / "exact").string();
    cdal_init_options io{};
    io.struct_size = sizeof io;
    io.directory_utf8 = dir.c_str();
    io.module_base = mod_bytes;
    io.module_size = soi;
    io.embedded_data = db_bytes.data();
    io.embedded_size = db_bytes.size();
    io.allow_scan = 0;
    CHECK(cdal_reinit(&io) == CDAL_OK);

    // 1. Lookup, build_flags, build_supports, and cdal_lookup_adapter.
    CHECK((cdal_build_flags() & CDAL_BUILD_HAS_ADAPTERS) != 0);
    CHECK(cdal_build_supports(39, 0) == 1 && cdal_build_supports(39, 1) == 0);
    CHECK(cdal_build_supports(41, 0) == 1 && cdal_build_supports(41, 1) == 1);
    const std::uint32_t req_ids[2] = {39, 40};
    char req_msg[256]{};
    CHECK(cdal_require(req_ids, 2, req_msg, sizeof req_msg) == CDAL_OK);

    cdal_entry_info ei{};
    ei.struct_size = sizeof ei;
    CHECK(cdal_lookup(39, &ei) == CDAL_OK);
    CHECK(ei.ok == 1 && ei.status == CDAL_STATUS_ADAPTED && ei.kind == CDAL_KIND_FUNCTION);
    CHECK(ei.value == 0 && ei.address != 0);
    cdal_adapter_info ai{};
    ai.struct_size = sizeof ai;
    CHECK(cdal_lookup_adapter(39, &ai) == CDAL_OK);
    CHECK(ai.id == 39 && ai.target_id == 6322 && ai.kind == CDAL_ADAPTER_INSERT_ARG && ai.checked == 0);
    CHECK(cdal_lookup_adapter(41, &ai) == CDAL_OK && ai.checked == 1);
    CHECK(cdal_lookup_adapter(6322, &ai) == CDAL_E_UNRESOLVED);

    // 2. Direct call via cdal_address(39).
    const std::uintptr_t thunk39 = cdal_address(39);
    CHECK(thunk39 == ei.address && thunk39 != 0);
    int fake_mgr = 100;
    AdapterTestReq r1{7, 11};
    g_trace.clear();
    reinterpret_cast<OldQueueFn>(thunk39)(&fake_mgr, &r1);
    CHECK(g_trace == "T;");

    // 3. Patch and read_original fail closed on adapted ID and its call thunk.
    const std::uint8_t nop = 0x90;
    std::uint8_t orig_buf[4]{};
    cdal_hook_handle bad_h = 0;
    auto po = opts("BadPatch", 0);
    CHECK(cdal_patch_id(39, &nop, 1, &po, &bad_h) == CDAL_E_HOOK_FAILED);
    CHECK(cdal_patch(thunk39, &nop, 1, &po, &bad_h) == CDAL_E_HOOK_FAILED);
    for (int offset : {-1, 1}) {
        std::string err;
        CHECK(!cdal::hooks::Patch::create(39, offset, {nop}, {"BadPatch", 0}, &err));
        CHECK(err.find("adapted") != std::string::npos);
    }
    CHECK(cdal_read_original(thunk39, orig_buf, sizeof orig_buf, nullptr) == CDAL_E_HOOK_FAILED);

    // 4. FunctionHook via cdal_hook_function_id(39) + direct call to 6322 + LastError preservation.
    cdal_hook_handle h39 = 0;
    auto o39 = opts("FastLoad", 0);
    CHECK(cdal_hook_function_id(39, reinterpret_cast<void*>(&adpt_detour_39), &g_adpt_orig_39, &o39, &h39) == CDAL_OK);
    std::uint32_t out_val = 0;
    g_trace.clear();
    ::SetLastError(0x2468u);
    auto* ret_ptr = opaque(&adpt_target_queue_out)(&fake_mgr, &out_val, &r1);
    CHECK(ret_ptr == &out_val && out_val == 0x47u && g_trace == "D39;T;");
    CHECK(g_detour_saw_gle == 0x2468u && g_target_saw_gle == 0x1357u);

    // 5. FunctionHook via cdal_hook_function(cdal_address(39)) + native hook on 6322: single ordered chain.
    cdal_hook_handle h6322 = 0, h39_hi = 0;
    auto o6322 = opts("NativeMod", 5);
    auto o39_hi = opts("EarlyOld", 10);
    CHECK(cdal_hook_function_id(6322, reinterpret_cast<void*>(&adpt_detour_6322), &g_adpt_orig_6322, &o6322, &h6322) == CDAL_OK);
    CHECK(cdal_hook_function(thunk39, reinterpret_cast<void*>(&adpt_detour_39_hi), &g_adpt_orig_39_hi, &o39_hi, &h39_hi) == CDAL_OK);
    out_val = 0;
    g_trace.clear();
    opaque(&adpt_target_queue_out)(&fake_mgr, &out_val, &r1);
    CHECK(g_trace == "H39;N6322;D39;T;" && out_val == 0x47u);
    {
        uint32_t on_target = 0;
        const uint32_t total = cdal_hook_count();
        for (uint32_t hi = 0; hi < total; ++hi) {
            cdal_hook_info hinfo{};
            hinfo.struct_size = sizeof hinfo;
            if (cdal_hook_at(hi, &hinfo) == CDAL_OK && hinfo.target == FN(adpt_target_queue_out)) ++on_target;
        }
        CHECK(on_target == 3);
    }
    CHECK(cdal_unhook(h39_hi) == CDAL_OK && cdal_unhook(h6322) == CDAL_OK);

    // 6. Calling direct cdal_address(39) also flows through Site(6322)'s hook chain.
    g_trace.clear();
    reinterpret_cast<OldQueueFn>(thunk39)(&fake_mgr, &r1);
    CHECK(g_trace == "D39;T;");

    // 7. Early return (detour skips original): *out gets default_out (0), ret == &out.
    out_val = 0xDEADBEEFu;
    g_skip_orig_39 = true;
    g_trace.clear();
    ret_ptr = opaque(&adpt_target_queue_out)(&fake_mgr, &out_val, &r1);
    g_skip_orig_39 = false;
    CHECK(ret_ptr == &out_val && out_val == 0u && g_trace == "D39;");

    // 8. Calling original() twice: first uses caller's out_val, second uses stack temp without losing 0x47.
    out_val = 0;
    g_call_twice_39 = true;
    g_trace.clear();
    ret_ptr = opaque(&adpt_target_queue_out)(&fake_mgr, &out_val, &r1);
    g_call_twice_39 = false;
    CHECK(ret_ptr == &out_val && out_val == 0x47u && g_trace == "D39;T;T;");

    // 9. Recursive / re-entrant call isolates nested TLS frames cleanly.
    out_val = 0;
    g_recurse_39 = true;
    g_trace.clear();
    ret_ptr = opaque(&adpt_target_queue_out)(&fake_mgr, &out_val, &r1);
    CHECK(ret_ptr == &out_val && out_val == 0x47u && g_trace == "D39;D39;T;T;");

    // 10. C++ exceptions in target and detour unwind TLS frames via UNW_FLAG_UHANDLER cleanly.
    g_throw_in_target = true;
    bool caught = false;
    try { opaque(&adpt_target_queue_out)(&fake_mgr, &out_val, &r1); } catch (const std::runtime_error&) { caught = true; }
    g_throw_in_target = false;
    CHECK(caught);
    g_throw_in_detour = true;
    caught = false;
    try { opaque(&adpt_target_queue_out)(&fake_mgr, &out_val, &r1); } catch (const std::runtime_error&) { caught = true; }
    g_throw_in_detour = false;
    CHECK(caught);
    // Verify subsequent normal + early-return calls on the same thread work with clean TLS state.
    out_val = 0;
    g_trace.clear();
    ret_ptr = opaque(&adpt_target_queue_out)(&fake_mgr, &out_val, &r1);
    CHECK(ret_ptr == &out_val && out_val == 0x47u && g_trace == "D39;T;");
    CHECK(cdal_unhook(h39) == CDAL_OK);

    // 11. MidHook on 39 projects R8 -> RDX with real [RSP] return address and R8 writeback; 5-arg MidHook refused.
    cdal_hook_handle hm39 = 0, hm_bad = 0;
    auto om = opts("MidOld", 0);
    CHECK(cdal_hook_mid_id(40, adpt_mid_cb, nullptr, &om, &hm_bad) == CDAL_E_HOOK_FAILED);
    CHECK(cdal_hook_mid_id(39, adpt_mid_cb, nullptr, &om, &hm39) == CDAL_OK);
    AdapterTestReq alt_req{9, 0};
    g_mid_override_req = &alt_req;
    g_mid_saw_mgr = g_mid_saw_req = g_mid_saw_ret = 0;
    out_val = 0;
    opaque(&adpt_target_queue_out)(&fake_mgr, &out_val, &r1);
    g_mid_override_req = nullptr;
    CHECK(g_mid_saw_mgr == reinterpret_cast<std::uintptr_t>(&fake_mgr));
    CHECK(g_mid_saw_req == reinterpret_cast<std::uintptr_t>(&r1));
    CHECK(g_mid_saw_ret != 0 && out_val == 0x49u);
    CHECK(cdal_unhook(hm39) == CDAL_OK);

    // 12. insert_arg source="const" with stack arguments (old_arity=5 -> 6 args) in direct call and FunctionHook.
    const std::uintptr_t thunk40 = cdal_address(40);
    CHECK(thunk40 != 0);
    CHECK(reinterpret_cast<OldConst5Fn>(thunk40)(1, 2, 3, 4, 5) == (1 + 2 + 3 + 0x777 + 4 + 5));
    cdal_hook_handle h40 = 0;
    auto oc = opts("ConstMod", 0);
    CHECK(cdal_hook_function_id(40, reinterpret_cast<void*>(&adpt_detour_const), &g_adpt_orig_const, &oc, &h40) == CDAL_OK);
    CHECK(opaque(&adpt_target_const_6arg)(1, 2, 3, 0x111, 4, 5) == (1 + 2 + 3 + 0x777 + 14 + 5));
    CHECK(cdal_unhook(h40) == CDAL_OK);
}

static std::uintptr_t g_ra_observed = 0;
static std::uintptr_t g_ra_arg1 = 0;
static std::uintptr_t g_ra_arg2 = 0;

extern "C" NOINLINE void adpt_ra_callee(void* mgr, std::uint32_t* out, void* req) {
    g_ra_observed = reinterpret_cast<std::uintptr_t>(_ReturnAddress());
    g_ra_arg1 = reinterpret_cast<std::uintptr_t>(mgr);
    g_ra_arg2 = reinterpret_cast<std::uintptr_t>(req);
    if (out) *out = 0x55u;
    g_adpt_sink = g_ra_observed;
}

static std::uintptr_t g_reg_saw_rdi = 0;
static std::uintptr_t g_reg_saw_rcx = 0;
static std::uintptr_t g_reg_saw_rdx = 0;
static std::uint64_t g_reg_saw_xmm0 = 0;
static std::uintptr_t g_reg_post_rbx = 0;
static std::uintptr_t g_reg_post_rcx = 0;
static std::uintptr_t g_reg_post_rdx = 0;

static void adpt_reg_alias_cb(cdal_context* ctx, void*) {
    g_reg_saw_rdi = ctx->rdi;
    g_reg_saw_rcx = ctx->rcx;
    g_reg_saw_rdx = ctx->rdx;
    std::memcpy(&g_reg_saw_xmm0, &ctx->xmm0, 8);
    // Modify aliased old registers: writeback must update new_regs (rbx, rdx, rcx) cleanly without cycle clobbering.
    ctx->rdi = 0x5678u;
    ctx->rcx = 0x1111u;
    ctx->rdx = 0x2222u;
}

static void adpt_reg_post_cb(cdal_context* ctx, void*) {
    g_reg_post_rbx = ctx->rbx;
    g_reg_post_rcx = ctx->rcx;
    g_reg_post_rdx = ctx->rdx;
}

static void adpt_ra_mid_cb(cdal_context* ctx, void*) {
    g_mid_saw_mgr = ctx->rcx;
    g_mid_saw_req = ctx->rdx;
    if (g_mid_override_req) ctx->rdx = reinterpret_cast<std::uintptr_t>(g_mid_override_req);
}

static void test_code_adapters(const std::filesystem::path& fixture) {
    // Minimal executable 2-page PE image with:
    //  +0x1000: sub rsp, 0x28; call +0x1100 (at +0x1004, 5 bytes E8); add rsp, 0x28; ret
    //  +0x1100: mov rax, adpt_ra_callee; jmp rax
    //  +0x1200: padded NOP/INT3 target site for reg_alias mid hook tests
    auto* base = static_cast<std::uint8_t*>(::VirtualAlloc(nullptr, 0x2000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    CHECK(base != nullptr);
    if (!base) return;
    std::memset(base, 0x90, 0x2000);
    std::memset(base, 0, 0x1000);
    base[0] = 'M';
    base[1] = 'Z';
    const std::uint32_t lfanew = 0x40;
    std::memcpy(base + 0x3C, &lfanew, 4);
    std::uint8_t* pe = base + lfanew;
    std::memcpy(pe, "PE\0\0", 4);
    const std::uint32_t pe_ts = 0x55667788u;
    std::memcpy(pe + 8, &pe_ts, 4);
    const std::uint16_t nsec = 1, opt_size = 0xF0, magic = 0x20Bu;
    std::memcpy(pe + 6, &nsec, 2);
    std::memcpy(pe + 20, &opt_size, 2);
    std::memcpy(pe + 24, &magic, 2);
    const std::uint32_t image_size = 0x2000u;
    std::memcpy(pe + 24 + 56, &image_size, 4);
    std::uint8_t* sec = pe + 24 + opt_size;
    std::memcpy(sec, ".text", 5);
    const std::uint32_t vsize = 0x1000u, rva = 0x1000u, chars = 0x60000020u;
    std::memcpy(sec + 8, &vsize, 4);
    std::memcpy(sec + 12, &rva, 4);
    std::memcpy(sec + 36, &chars, 4);

    // +0x1000: 48 83 EC 28 | E8 <+0xF7> | 48 83 C4 28 | C3
    base[0x1000] = 0x48; base[0x1001] = 0x83; base[0x1002] = 0xEC; base[0x1003] = 0x28;
    base[0x1004] = 0xE8;
    const std::int32_t rel_call = 0x1100 - 0x1009;
    std::memcpy(base + 0x1005, &rel_call, 4);
    base[0x1009] = 0x48; base[0x100A] = 0x83; base[0x100B] = 0xC4; base[0x100C] = 0x28;
    base[0x100D] = 0xC3;
    // +0x1100: 48 B8 <addr> FF E0
    base[0x1100] = 0x48; base[0x1101] = 0xB8;
    const std::uint64_t callee_addr = FN(adpt_ra_callee);
    std::memcpy(base + 0x1102, &callee_addr, 8);
    base[0x110A] = 0xFF; base[0x110B] = 0xE0;
    // +0x1200: simple ret site (16 NOPs followed by C3, large enough for SafetyHook MidHook).
    base[0x1210] = 0xC3;
    // +0x1280: small stub that loads rbx=0x1234, rcx=0xAA, rdx=0xBB, xmm1=3.5, calls +0x1200, preserving stack.
    // Even simpler: use a custom machine-code caller at +0x1280:
    //   push rbx; mov rbx, 0x1234; mov ecx, 0xAA; mov edx, 0xBB; mov rax, 0x400C000000000000; movq xmm1, rax; call +0x1200; pop rbx; ret
    {
        std::size_t k = 0x1280;
        base[k++] = 0x53;                                            // push rbx
        base[k++] = 0x48; base[k++] = 0xC7; base[k++] = 0xC3;        // mov rbx, 0x1234
        const std::uint32_t vrbx = 0x1234;
        std::memcpy(base + k, &vrbx, 4); k += 4;
        base[k++] = 0xB9; const std::uint32_t vrcx = 0xAA; std::memcpy(base + k, &vrcx, 4); k += 4;
        base[k++] = 0xBA; const std::uint32_t vrdx = 0xBB; std::memcpy(base + k, &vrdx, 4); k += 4;
        base[k++] = 0x48; base[k++] = 0xB8;
        const std::uint64_t f35 = 0x400C000000000000ULL;
        std::memcpy(base + k, &f35, 8); k += 8;
        base[k++] = 0x66; base[k++] = 0x48; base[k++] = 0x0F; base[k++] = 0x6E; base[k++] = 0xC8;  // movq xmm1, rax
        base[k++] = 0xE8;
        const std::int32_t rc = static_cast<std::int32_t>(0x1200 - (k + 4));
        std::memcpy(base + k, &rc, 4); k += 4;
        base[k++] = 0x5B;                                            // pop rbx
        base[k++] = 0xC3;                                            // ret
    }
    ::FlushInstructionCache(::GetCurrentProcess(), base, 0x2000);

    // Build .cdal for this synthetic PE image:
    //  43 -> 6323 (return_address_map, insn_len=5, reg_aliases=[{rdx(2), r8(8)}])
    //  45 -> 6323 (return_address_map, wrong insn_len=6 -> must fail closed)
    //  5665 -> 6325 (reg_alias: rdi(7)<-rbx(3), rcx(1)<-rdx(2), rdx(2)<-rcx(1), xmm0(16)<-xmm1(17))
    auto push_u16 = [](std::vector<std::uint8_t>& b, std::uint16_t v) {
        const auto off = b.size(); b.resize(off + 2); std::memcpy(b.data() + off, &v, 2);
    };
    auto push_u32 = [](std::vector<std::uint8_t>& b, std::uint32_t v) {
        const auto off = b.size(); b.resize(off + 4); std::memcpy(b.data() + off, &v, 4);
    };
    auto push_u64 = [](std::vector<std::uint8_t>& b, std::uint64_t v) {
        const auto off = b.size(); b.resize(off + 8); std::memcpy(b.data() + off, &v, 8);
    };
    struct EDef { std::uint32_t id; std::uint8_t st; std::uint64_t val; const char* name; };
    const EDef defs[] = {
        {43, 0, 0, "SaveGame::LoadSlot_QueueCall"},
        {45, 0, 0, "Test::BadLenRetAddr"},
        {5665, 0, 0, "LoadingManager::Finish_StateWrite_Store"},
        {6323, 2, 0x1004, "SaveGame::LoadSlot_QueueRequestOutCall"},
        {6325, 2, 0x1200, "LoadingManager::Finish_StateWrite_StoreRbx"},
    };
    std::vector<std::uint8_t> strings, ebytes, abytes;
    for (const auto& d : defs) {
        const auto off = static_cast<std::uint32_t>(strings.size());
        strings.insert(strings.end(), d.name, d.name + std::strlen(d.name) + 1);
        push_u32(ebytes, d.id);
        ebytes.push_back(5);  // Code
        ebytes.push_back(d.st);
        push_u16(ebytes, 0);
        push_u32(ebytes, off);
        push_u32(ebytes, 0);
        push_u64(ebytes, d.val);
    }
    auto emit_ad = [&](std::uint32_t id, std::uint32_t tid, std::uint8_t kind, std::uint8_t pa, std::uint8_t pb,
                       const std::uint8_t* pay) {
        push_u32(abytes, id);
        push_u32(abytes, tid);
        abytes.push_back(kind);
        abytes.push_back(0);
        abytes.push_back(0);
        abytes.push_back(pa);
        abytes.push_back(pb);
        abytes.push_back(0); abytes.push_back(0); abytes.push_back(0);
        abytes.insert(abytes.end(), pay, pay + 16);
    };
    abytes.insert(abytes.end(), {'A', 'D', 'P', 'T'});
    push_u32(abytes, 1);
    push_u32(abytes, 3);
    push_u32(abytes, 0);
    {
        std::uint8_t p43[16]{2, 8};
        emit_ad(43, 6323, 6, 5, 1, p43);
        std::uint8_t p45[16]{};
        emit_ad(45, 6323, 6, 6, 0, p45);
        std::uint8_t p5665[16]{7, 3, 1, 2, 2, 1, 16, 17};
        emit_ad(5665, 6325, 5, 4, 0, p5665);
    }
    const std::uint32_t eoff = 64, soff = eoff + static_cast<std::uint32_t>(ebytes.size()),
                        stoff = soff + static_cast<std::uint32_t>(abytes.size());
    std::vector<std::uint8_t> db_bytes;
    db_bytes.insert(db_bytes.end(), {'C', 'D', 'A', 'L'});
    push_u16(db_bytes, 1);
    push_u16(db_bytes, static_cast<std::uint16_t>(0x01u | 0x10u));
    push_u32(db_bytes, pe_ts);
    push_u32(db_bytes, image_size);
    push_u32(db_bytes, 5);
    push_u32(db_bytes, eoff);
    push_u32(db_bytes, 0);
    push_u32(db_bytes, soff);
    push_u32(db_bytes, stoff);
    push_u32(db_bytes, static_cast<std::uint32_t>(strings.size()));
    std::uint8_t bname[24]{};
    std::memcpy(bname, "1.0.code.test", 13);
    db_bytes.insert(db_bytes.end(), bname, bname + 24);
    db_bytes.insert(db_bytes.end(), ebytes.begin(), ebytes.end());
    db_bytes.insert(db_bytes.end(), abytes.begin(), abytes.end());
    db_bytes.insert(db_bytes.end(), strings.begin(), strings.end());

    const std::string dir = (fixture / "exact").string();
    cdal_init_options io{};
    io.struct_size = sizeof io;
    io.directory_utf8 = dir.c_str();
    io.module_base = base;
    io.module_size = image_size;
    io.embedded_data = db_bytes.data();
    io.embedded_size = db_bytes.size();
    io.allow_scan = 0;
    CHECK(cdal_reinit(&io) == CDAL_OK);

    // 1. reg_alias checks (5665 -> 6325).
    const std::uint32_t ok_ids[2] = {43, 5665};
    char msg[256]{};
    CHECK(cdal_require(ok_ids, 2, msg, sizeof msg) == CDAL_OK);
    cdal_entry_info ei{};
    ei.struct_size = sizeof ei;
    CHECK(cdal_lookup(5665, &ei) == CDAL_OK);
    CHECK(ei.ok == 1 && ei.status == CDAL_STATUS_ADAPTED && ei.kind == CDAL_KIND_CODE);
    CHECK(ei.value == 0 && ei.address == 0);
    CHECK(cdal_address(5665) == 0);
    CHECK(std::string(cdal_last_error()).find("reg_alias") != std::string::npos);
    cdal_adapter_info ai{};
    ai.struct_size = sizeof ai;
    CHECK(cdal_lookup_adapter(5665, &ai) == CDAL_OK && ai.kind == CDAL_ADAPTER_REG_ALIAS && ai.target_id == 6325);
    void* dummy_orig = nullptr;
    cdal_hook_handle bad_h = 0;
    auto o = opts("CodeTest", 0);
    CHECK(cdal_hook_function_id(5665, reinterpret_cast<void*>(&adpt_detour_39), &dummy_orig, &o, &bad_h) == CDAL_E_WRONG_KIND);
    const std::uint8_t nop = 0x90;
    CHECK(cdal_patch_id(5665, &nop, 1, &o, &bad_h) == CDAL_E_HOOK_FAILED);

    // 2. MidHook with reg_alias: read/write rdi<->rbx, swap rcx<->rdx, and xmm0<->xmm1.
    cdal_hook_handle hm_alias = 0, hm_post = 0;
    auto o_post = opts("PostCheck", -10);
    CHECK(cdal_hook_mid_id(5665, adpt_reg_alias_cb, nullptr, &o, &hm_alias) == CDAL_OK);
    CHECK(cdal_hook_mid_id(6325, adpt_reg_post_cb, nullptr, &o_post, &hm_post) == CDAL_OK);
    reinterpret_cast<void (*)()>(base + 0x1280)();
    CHECK(g_reg_saw_rdi == 0x1234u && g_reg_saw_rcx == 0xBBu && g_reg_saw_rdx == 0xAAu);
    CHECK(g_reg_saw_xmm0 == 0x400C000000000000ULL);
    CHECK(g_reg_post_rbx == 0x5678u && g_reg_post_rdx == 0x1111u && g_reg_post_rcx == 0x2222u);
    CHECK(cdal_unhook(hm_post) == CDAL_OK && cdal_unhook(hm_alias) == CDAL_OK);

    // 3. return_address_map (43 -> 6323): address + 5 equals real caller return address, MidHook works,
    //    repeated lookups keep succeeding after hooking 6323, and patch fails closed.
    CHECK(cdal_lookup(43, &ei) == CDAL_OK);
    CHECK(ei.ok == 1 && ei.status == CDAL_STATUS_ADAPTED && ei.kind == CDAL_KIND_CODE);
    CHECK(ei.value == 0x1004u && ei.address == reinterpret_cast<std::uintptr_t>(base + 0x1004));
    const std::uintptr_t a43 = cdal_address(43);
    CHECK(a43 == reinterpret_cast<std::uintptr_t>(base + 0x1004));
    CHECK(cdal_patch_id(43, &nop, 1, &o, &bad_h) == CDAL_E_HOOK_FAILED);

    int mgr = 1, r1 = 2;
    AdapterTestReq alt{3, 0};
    std::uint32_t out_u = 0;
    // Before hooking 43 itself (typical caller: a FunctionHook on 39 checking _ReturnAddress()):
    g_ra_observed = 0;
    reinterpret_cast<void (*)(void*, std::uint32_t*, void*)>(base + 0x1000)(&mgr, &out_u, &r1);
    CHECK(g_ra_observed == a43 + 5 && out_u == 0x55u);

    cdal_hook_handle hm43 = 0;
    CHECK(cdal_hook_mid_id(43, adpt_ra_mid_cb, nullptr, &o, &hm43) == CDAL_OK);
    // Repeated lookup after SafetyHook overwrote base+0x1004 must still pass Zydis length check via hooked-bytes table!
    CHECK(cdal_lookup(43, &ei) == CDAL_OK && cdal_address(43) == a43);

    out_u = 0;
    g_mid_override_req = &alt;
    g_ra_observed = g_ra_arg1 = g_ra_arg2 = 0;
    reinterpret_cast<void (*)(void*, std::uint32_t*, void*)>(base + 0x1000)(&mgr, &out_u, &r1);
    g_mid_override_req = nullptr;
    CHECK(g_mid_saw_mgr == reinterpret_cast<std::uintptr_t>(&mgr) && g_mid_saw_req == reinterpret_cast<std::uintptr_t>(&r1));
    CHECK(g_ra_arg2 == reinterpret_cast<std::uintptr_t>(&alt) && out_u == 0x55u);
    CHECK(cdal_unhook(hm43) == CDAL_OK);

    // 4. return_address_map with mismatched insn_len (45 expects 6 on a 5-byte call) fails closed.
    CHECK(cdal_lookup(45, &ei) == CDAL_E_UNRESOLVED && ei.ok == 0);
    CHECK(cdal_address(45) == 0);
    CHECK(cdal_hook_mid_id(45, adpt_ra_mid_cb, nullptr, &o, &bad_h) == CDAL_E_UNRESOLVED);

    ::VirtualFree(base, 0, MEM_RELEASE);
}

static std::uint64_t adpt_target_move5(int n0, int n1, int n2, int n3, int n4) {
    return static_cast<std::uint64_t>(n0) * 10000ULL + static_cast<std::uint64_t>(n1) * 1000ULL +
           static_cast<std::uint64_t>(n2) * 100ULL + static_cast<std::uint64_t>(n3) * 10ULL +
           static_cast<std::uint64_t>(n4);
}
static void* g_adpt_orig_move5 = nullptr;
static std::uint64_t adpt_detour_move5(int o0, int o1, int o2, int o3, int o4) {
    using Fn = std::uint64_t (*)(int, int, int, int, int);
    return opaque(reinterpret_cast<Fn>(g_adpt_orig_move5))(o0 + 1, o1, o2, o3, o4);
}

static int adpt_target_move3(int n0, int n1, int n2) {
    return n0 * 100 + n1 * 10 + n2;
}
static int g_move3_saw_rcx = 0, g_move3_saw_rdx = 0, g_move3_saw_r8 = 0;
static void adpt_mid_move3_cb(cdal_context* ctx, void*) {
    g_move3_saw_rcx = static_cast<int>(ctx->rcx);
    g_move3_saw_rdx = static_cast<int>(ctx->rdx);
    g_move3_saw_r8 = static_cast<int>(ctx->r8);
    ctx->rcx = 7;
}

static std::uint64_t adpt_target_drop5(std::uint64_t a0, std::uint64_t a1, std::uint64_t a2, std::uint64_t a3,
                                       std::uint64_t a4) {
    return a0 + a1 * 10ULL + a2 * 100ULL + a3 * 1000ULL + a4 * 10000ULL;
}
static void* g_adpt_orig_drop = nullptr;
static std::uint64_t g_drop_saw_default = 0;
static std::uint64_t adpt_detour_drop6(std::uint64_t o0, std::uint64_t o1, std::uint64_t o2, std::uint64_t o3,
                                       std::uint64_t o4, std::uint64_t o5) {
    g_drop_saw_default = o2;
    using Fn = std::uint64_t (*)(std::uint64_t, std::uint64_t, std::uint64_t, std::uint64_t, std::uint64_t,
                                 std::uint64_t);
    return opaque(reinterpret_cast<Fn>(g_adpt_orig_drop))(o0 + 1, o1, o2, o3, o4 + 2, o5);
}

static std::uint32_t* adpt_target_out_ptr4(void*, std::uint32_t* out, std::uint32_t key) {
    if (out) *out = key * 10u + 3u;
    return out;
}
static void* g_adpt_orig_o2s4 = nullptr;
static bool g_o2s4_early = false;
static std::uint32_t adpt_detour_o2s4(void* mgr, std::uint32_t key) {
    if (g_o2s4_early) return 888u;
    using Fn = std::uint32_t (*)(void*, std::uint32_t);
    const std::uint32_t base_v = opaque(reinterpret_cast<Fn>(g_adpt_orig_o2s4))(mgr, key);
    if (key == 7u) return base_v + opaque(reinterpret_cast<Fn>(g_adpt_orig_o2s4))(mgr, 2u);
    return base_v + 10u;
}

static std::uint8_t* adpt_target_out_ptr1(std::uint8_t* out, std::uint32_t key) {
    if (out) *out = static_cast<std::uint8_t>(key & 0xFFu);
    return out;
}
static void* g_adpt_orig_o2s1 = nullptr;
static std::uint8_t adpt_detour_o2s1(std::uint32_t key) {
    using Fn = std::uint8_t (*)(std::uint32_t);
    return static_cast<std::uint8_t>(opaque(reinterpret_cast<Fn>(g_adpt_orig_o2s1))(key) + 1u);
}

static std::uint32_t adpt_target_scalar4(void*, std::uint32_t key) {
    return key * 10u + 7u;
}
static void* g_adpt_orig_s2o4 = nullptr;
static bool g_s2o4_early = false;
static std::uint32_t* adpt_detour_s2o4(void* mgr, std::uint32_t* out, std::uint32_t key) {
    if (g_s2o4_early) {
        *out = 99u;
        return out;
    }
    using Fn = std::uint32_t* (*)(void*, std::uint32_t*, std::uint32_t);
    opaque(reinterpret_cast<Fn>(g_adpt_orig_s2o4))(mgr, out, key);
    *out += 5u;
    return out;
}

static std::uint64_t adpt_target_scalar8(void*, std::uint64_t key) {
    return key ^ 0x1122334400000000ULL;
}

static void test_more_function_adapters(const std::filesystem::path& fixture) {
    HMODULE exe_mod = ::GetModuleHandleW(nullptr);
    const auto* mod_bytes = reinterpret_cast<const std::uint8_t*>(exe_mod);
    std::uint32_t lfanew = 0, ts = 0, soi = 0;
    std::memcpy(&lfanew, mod_bytes + 0x3C, 4);
    std::memcpy(&ts, mod_bytes + lfanew + 8, 4);
    std::memcpy(&soi, mod_bytes + lfanew + 24 + 56, 4);

    const auto base = reinterpret_cast<std::uintptr_t>(mod_bytes);
    auto push_u16 = [](std::vector<std::uint8_t>& b, std::uint16_t v) {
        const auto off = b.size(); b.resize(off + 2); std::memcpy(b.data() + off, &v, 2);
    };
    auto push_u32 = [](std::vector<std::uint8_t>& b, std::uint32_t v) {
        const auto off = b.size(); b.resize(off + 4); std::memcpy(b.data() + off, &v, 4);
    };
    auto push_u64 = [](std::vector<std::uint8_t>& b, std::uint64_t v) {
        const auto off = b.size(); b.resize(off + 8); std::memcpy(b.data() + off, &v, 8);
    };
    struct EDef { std::uint32_t id; std::uint8_t kind; std::uint8_t st; std::uint64_t val; const char* name; };
    const EDef defs[] = {
        {101, 1, 0, 0, "Test::OldMove5"},
        {102, 1, 0, 0, "Test::OldMove3"},
        {103, 1, 0, 0, "Test::OldDrop6"},
        {104, 1, 0, 0, "Test::OldO2S4"},
        {105, 1, 0, 0, "Test::OldO2S1"},
        {106, 1, 0, 0, "Test::OldS2O4"},
        {107, 1, 0, 0, "Test::OldS2O8"},
        {201, 1, 2, FN(adpt_target_move5) - base, "Test::NewMove5"},
        {202, 1, 2, FN(adpt_target_move3) - base, "Test::NewMove3"},
        {203, 1, 2, FN(adpt_target_drop5) - base, "Test::NewDrop5"},
        {204, 1, 2, FN(adpt_target_out_ptr4) - base, "Test::NewO2S4"},
        {205, 1, 2, FN(adpt_target_out_ptr1) - base, "Test::NewO2S1"},
        {206, 1, 2, FN(adpt_target_scalar4) - base, "Test::NewS2O4"},
        {207, 1, 2, FN(adpt_target_scalar8) - base, "Test::NewS2O8"},
    };
    std::vector<std::uint8_t> strings, ebytes, abytes;
    for (const auto& d : defs) {
        const auto off = static_cast<std::uint32_t>(strings.size());
        strings.insert(strings.end(), d.name, d.name + std::strlen(d.name) + 1);
        push_u32(ebytes, d.id);
        ebytes.push_back(d.kind);
        ebytes.push_back(d.st);
        push_u16(ebytes, 0);
        push_u32(ebytes, off);
        push_u32(ebytes, 0);
        push_u64(ebytes, d.val);
    }
    auto emit_ad = [&](std::uint32_t id, std::uint32_t tid, std::uint8_t kind, std::uint8_t flags, std::uint8_t oa,
                       std::uint8_t pa, std::uint8_t pb, const std::uint8_t (&pay)[16]) {
        push_u32(abytes, id);
        push_u32(abytes, tid);
        abytes.push_back(kind);
        abytes.push_back(flags);
        abytes.push_back(oa);
        abytes.push_back(pa);
        abytes.push_back(pb);
        abytes.push_back(0); abytes.push_back(0); abytes.push_back(0);
        abytes.insert(abytes.end(), pay, pay + 16);
    };
    abytes.insert(abytes.end(), {'A', 'D', 'P', 'T'});
    push_u32(abytes, 1);
    push_u32(abytes, 7);
    push_u32(abytes, 0);
    {
        const std::uint8_t p101[16]{2, 0, 4, 1, 3};
        emit_ad(101, 201, 2, 0, 5, 0, 0, p101);  // MoveArg (stack+reg cycle)
        const std::uint8_t p102[16]{1, 2, 0};
        emit_ad(102, 202, 2, 0, 3, 0, 0, p102);  // MoveArg (3-reg cycle)
        std::uint8_t p103[16]{};
        const std::uint64_t def = 0xCAFEu;
        std::memcpy(p103, &def, 8);
        emit_ad(103, 203, 3, 0, 6, 2, 0, p103);  // DropArg (pos=2, old_arity=6)
        const std::uint8_t zero[16]{};
        emit_ad(104, 204, 4, 0, 2, 1, 4, zero);  // ReturnPtrToValue out_ptr_to_scalar u32
        emit_ad(105, 205, 4, 0, 1, 0, 1, zero);  // ReturnPtrToValue out_ptr_to_scalar u8
        emit_ad(106, 206, 4, 8, 3, 1, 4, zero);  // ReturnPtrToValue scalar_to_out_ptr u32
        emit_ad(107, 207, 4, 8, 3, 1, 8, zero);  // ReturnPtrToValue scalar_to_out_ptr u64
    }

    const std::uint32_t eoff = 64, soff = eoff + static_cast<std::uint32_t>(ebytes.size()),
                        stoff = soff + static_cast<std::uint32_t>(abytes.size());
    std::vector<std::uint8_t> db_bytes;
    db_bytes.insert(db_bytes.end(), {'C', 'D', 'A', 'L'});
    push_u16(db_bytes, 1);
    push_u16(db_bytes, static_cast<std::uint16_t>(0x01u | 0x10u));
    push_u32(db_bytes, ts);
    push_u32(db_bytes, soi);
    push_u32(db_bytes, 14);
    push_u32(db_bytes, eoff);
    push_u32(db_bytes, 0);
    push_u32(db_bytes, soff);
    push_u32(db_bytes, stoff);
    push_u32(db_bytes, static_cast<std::uint32_t>(strings.size()));
    std::uint8_t bname[24]{};
    std::memcpy(bname, "1.0.more.test", 13);
    db_bytes.insert(db_bytes.end(), bname, bname + 24);
    db_bytes.insert(db_bytes.end(), ebytes.begin(), ebytes.end());
    db_bytes.insert(db_bytes.end(), abytes.begin(), abytes.end());
    db_bytes.insert(db_bytes.end(), strings.begin(), strings.end());

    const std::string dir = (fixture / "exact").string();
    cdal_init_options io{};
    io.struct_size = sizeof io;
    io.directory_utf8 = dir.c_str();
    io.module_base = mod_bytes;
    io.module_size = soi;
    io.embedded_data = db_bytes.data();
    io.embedded_size = db_bytes.size();
    io.allow_scan = 0;
    CHECK(cdal_reinit(&io) == CDAL_OK);

    auto o = opts("MoreAdpt", 0);
    cdal_hook_handle bad_h = 0;

    // 1. MoveArg (5 args across regs+stack, plus 3-reg MidHook projection and stack MidHook refusal).
    using Move5Fn = std::uint64_t (*)(int, int, int, int, int);
    const std::uintptr_t t101 = cdal_address(101);
    CHECK(t101 != 0);
    CHECK(opaque(reinterpret_cast<Move5Fn>(t101))(1, 2, 3, 4, 5) == 24153ULL);
    cdal_hook_handle h101 = 0;
    CHECK(cdal_hook_function_id(101, reinterpret_cast<void*>(&adpt_detour_move5), &g_adpt_orig_move5, &o, &h101) == CDAL_OK);
    CHECK(opaque(reinterpret_cast<Move5Fn>(t101))(1, 2, 3, 4, 5) == 24253ULL);
    CHECK(cdal_hook_mid_id(101, adpt_mid_move3_cb, nullptr, &o, &bad_h) == CDAL_E_HOOK_FAILED);
    CHECK(cdal_unhook(h101) == CDAL_OK);

    cdal_hook_handle h102 = 0;
    g_move3_saw_rcx = g_move3_saw_rdx = g_move3_saw_r8 = 0;
    CHECK(cdal_hook_mid_id(102, adpt_mid_move3_cb, nullptr, &o, &h102) == CDAL_OK);
    // old(4, 5, 6) under perm [1,2,0] arrives at new as (6, 4, 5); callback bumps old rcx -> 7 -> new rdx = 7 -> 675.
    CHECK(opaque(&adpt_target_move3)(6, 4, 5) == 675);
    CHECK(g_move3_saw_rcx == 4 && g_move3_saw_rdx == 5 && g_move3_saw_r8 == 6);
    CHECK(cdal_unhook(h102) == CDAL_OK);

    // 2. DropArg (old_arity=6, pos=2, default_value=0xCAFE).
    using Drop6Fn = std::uint64_t (*)(std::uint64_t, std::uint64_t, std::uint64_t, std::uint64_t, std::uint64_t,
                                      std::uint64_t);
    const std::uintptr_t t103 = cdal_address(103);
    CHECK(t103 != 0);
    CHECK(opaque(reinterpret_cast<Drop6Fn>(t103))(1, 2, 99, 3, 4, 5) == 54321ULL);
    cdal_hook_handle h103 = 0;
    CHECK(cdal_hook_function_id(103, reinterpret_cast<void*>(&adpt_detour_drop6), &g_adpt_orig_drop, &o, &h103) == CDAL_OK);
    g_drop_saw_default = 0;
    CHECK(opaque(&adpt_target_drop5)(1, 2, 3, 4, 5) == 56322ULL);
    CHECK(g_drop_saw_default == 0xCAFEu);
    CHECK(cdal_hook_mid_id(103, adpt_mid_move3_cb, nullptr, &o, &bad_h) == CDAL_E_HOOK_FAILED);
    CHECK(cdal_unhook(h103) == CDAL_OK);

    // 3. ReturnPtrToValue out_ptr_to_scalar (u32 and u8).
    using O2S4Fn = std::uint32_t (*)(void*, std::uint32_t);
    const std::uintptr_t t104 = cdal_address(104);
    CHECK(t104 != 0);
    int mgr = 1;
    CHECK(opaque(reinterpret_cast<O2S4Fn>(t104))(&mgr, 5u) == 53u);
    cdal_hook_handle h104 = 0;
    CHECK(cdal_hook_function_id(104, reinterpret_cast<void*>(&adpt_detour_o2s4), &g_adpt_orig_o2s4, &o, &h104) == CDAL_OK);
    std::uint32_t out4 = 0;
    CHECK(opaque(&adpt_target_out_ptr4)(&mgr, &out4, 5u) == &out4 && out4 == 63u);
    g_o2s4_early = true;
    CHECK(opaque(&adpt_target_out_ptr4)(&mgr, &out4, 5u) == &out4 && out4 == 888u);
    g_o2s4_early = false;
    // key=7 triggers recursive orig call -> (7*10+3) + (2*10+3) = 96.
    CHECK(opaque(&adpt_target_out_ptr4)(&mgr, &out4, 7u) == &out4 && out4 == 96u);
    CHECK(opaque(&adpt_target_out_ptr4)(&mgr, &out4, 5u) == &out4 && out4 == 63u);
    CHECK(cdal_hook_mid_id(104, adpt_mid_move3_cb, nullptr, &o, &bad_h) == CDAL_E_HOOK_FAILED);
    CHECK(cdal_unhook(h104) == CDAL_OK);

    using O2S1Fn = std::uint8_t (*)(std::uint32_t);
    const std::uintptr_t t105 = cdal_address(105);
    CHECK(opaque(reinterpret_cast<O2S1Fn>(t105))(0x1234565Au) == 0x5Au);
    cdal_hook_handle h105 = 0;
    CHECK(cdal_hook_function_id(105, reinterpret_cast<void*>(&adpt_detour_o2s1), &g_adpt_orig_o2s1, &o, &h105) == CDAL_OK);
    struct GuardedByte { std::uint32_t pre; std::uint8_t val; std::uint32_t post; } gb{0xAAAAAAAAu, 0, 0xBBBBBBBBu};
    CHECK(opaque(&adpt_target_out_ptr1)(&gb.val, 0x41u) == &gb.val);
    CHECK(gb.pre == 0xAAAAAAAAu && gb.val == 0x42u && gb.post == 0xBBBBBBBBu);
    CHECK(cdal_unhook(h105) == CDAL_OK);

    // 4. ReturnPtrToValue scalar_to_out_ptr (u32 and u64).
    using S2O4Fn = std::uint32_t* (*)(void*, std::uint32_t*, std::uint32_t);
    using S2O8Fn = std::uint64_t* (*)(void*, std::uint64_t*, std::uint64_t);
    const std::uintptr_t t106 = cdal_address(106);
    const std::uintptr_t t107 = cdal_address(107);
    out4 = 0;
    CHECK(opaque(reinterpret_cast<S2O4Fn>(t106))(&mgr, &out4, 5u) == &out4 && out4 == 57u);
    std::uint64_t out8 = 0;
    CHECK(opaque(reinterpret_cast<S2O8Fn>(t107))(&mgr, &out8, 0x55667788ULL) == &out8 &&
          out8 == 0x1122334455667788ULL);
    cdal_hook_handle h106 = 0;
    CHECK(cdal_hook_function_id(106, reinterpret_cast<void*>(&adpt_detour_s2o4), &g_adpt_orig_s2o4, &o, &h106) == CDAL_OK);
    CHECK(opaque(&adpt_target_scalar4)(&mgr, 5u) == 62u);
    g_s2o4_early = true;
    CHECK(opaque(&adpt_target_scalar4)(&mgr, 5u) == 99u);
    g_s2o4_early = false;
    CHECK(opaque(&adpt_target_scalar4)(&mgr, 5u) == 62u);
    CHECK(cdal_hook_mid_id(106, adpt_mid_move3_cb, nullptr, &o, &bad_h) == CDAL_E_HOOK_FAILED);
    CHECK(cdal_unhook(h106) == CDAL_OK);

    cdal_reinit(&io);
    CHECK(cdal_hook_count() == 0);
}
#endif

static void test_ids_and_listing(const std::filesystem::path& fixture) {
    // Hook by CDAL id against the synthetic image (its code is never executed).
    static std::vector<std::uint8_t> img;
    std::ifstream f(fixture / "fixture.exe", std::ios::binary);
    img.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    const std::string dir = (fixture / "exact").string();
    cdal_init_options io{};
    io.struct_size = sizeof io;
    io.directory_utf8 = dir.c_str();
    io.module_base = img.data();
    io.module_size = img.size();
    io.allow_scan = 1;
    CHECK(cdal_reinit(&io) == CDAL_OK);
    std::filesystem::remove(fixture / "exact" / "hooks.log");

    void* orig = nullptr;
    cdal_hook_handle h = 0, h2 = 0;
    auto o = opts("IdMod", 3);
    CHECK(cdal_hook_function_id(2, reinterpret_cast<void*>(&detour_a), &orig, &o, &h) == CDAL_E_WRONG_KIND);
    CHECK(cdal_hook_function_id(6, reinterpret_cast<void*>(&detour_a), &orig, &o, &h) == CDAL_E_UNRESOLVED);
    CHECK(cdal_hook_function_id(999, reinterpret_cast<void*>(&detour_a), &orig, &o, &h) == CDAL_E_UNKNOWN_ID);
    CHECK(cdal_hook_function_id(4, reinterpret_cast<void*>(&detour_a), &orig, &o, &h) == CDAL_OK);
    CHECK(cdal_hook_mid_id(10, &mid_double, nullptr, &o, &h2) == CDAL_OK);  // a code site

    CHECK(cdal_hook_count() == 2);
    auto all = cdal::hooks::list();
    CHECK(all.size() == 2);
    if (all.size() == 2) {
        CHECK(all[0].kind == CDAL_HOOK_MID && all[0].name == "Test::Global_FieldLoad" && all[0].id == 10);
        CHECK(all[1].kind == CDAL_HOOK_FUNCTION && all[1].name == "Test::Direct" && all[1].owner == "IdMod");
        CHECK(all[1].target == addr(img.data()) + 0x1300 && all[1].priority == 3 && all[1].chain_index == 0);
    }
    CHECK(cdal_unhook(h) == CDAL_OK);
    CHECK(cdal_unhook(h2) == CDAL_OK);

    std::ifstream logf(fixture / "exact" / "hooks.log");
    std::string log((std::istreambuf_iterator<char>(logf)), std::istreambuf_iterator<char>());
    CHECK(log.find("hook function exe+0x1300 (Test::Direct) owner=IdMod priority=3") != std::string::npos);
    CHECK(log.find("unhook function exe+0x1300") != std::string::npos);
    CHECK(log.find("refused function hook on id 6 for IdMod: ") != std::string::npos);
    CHECK(log.find("refused function hook on id 999 for IdMod: ") != std::string::npos);
    CHECK(log.find("refused function hook on id 2 for IdMod: ") != std::string::npos);
}

// A hook or patch placed through CDAL doesn't hide a signature from cdal.dll's scanner: it matches
// and reads the game's own bytes under them. The ids are the fixture's (python/cdal_tools/fixture.py).
static void test_scan_sees_through_hooks(const std::filesystem::path& fixture) {
    static std::vector<std::uint8_t> img;
    std::ifstream f(fixture / "fixture.exe", std::ios::binary);
    img.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    const std::string dir = (fixture / "scan").string();
    cdal_init_options io{};
    io.struct_size = sizeof io;
    io.directory_utf8 = dir.c_str();
    io.module_base = img.data();
    io.module_size = img.size();
    io.allow_scan = 1;
    const std::uintptr_t base = addr(img.data());
    auto rva = [&](uint32_t id) {
        const std::uintptr_t a = cdal_address(id);
        return a ? a - base : 0;
    };
    auto value = [&](uint32_t id) {
        uint64_t v = 0;
        return cdal_value(id, &v) == CDAL_OK ? v : ~uint64_t{0};
    };

    // NOPs over "mov rax,[rip+x]" at 0x1100 (ids 1, 2 and 10 match there; 1 reads the rip operand),
    // and a function hook on Direct at 0x1300 (id 4).
    const std::uint8_t nops[8] = {0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
    cdal_hook_handle hp = 0, hf = 0;
    auto o = opts("ScanMod", 0);
    CHECK(cdal_patch(base + 0x1100, nops, sizeof nops, &o, &hp) == CDAL_OK);
    void* orig = nullptr;
    CHECK(cdal_hook_function(base + 0x1300, reinterpret_cast<void*>(&detour_a), &orig, &o, &hf) == CDAL_OK);
    CHECK(img[0x1100] == 0x90 && img[0x1300] != 0x40);
    CHECK(cdal_reinit(&io) == CDAL_OK);  // no stored values: every lookup scans
    CHECK(rva(1) == 0x2040);
    CHECK(value(2) == 0x30);
    CHECK(rva(10) == 0x1107);
    CHECK(rva(4) == 0x1300);
    CHECK(rva(3) == 0x1300);  // untouched code still matches as before
    CHECK(rva(8) == 0);       // and an ambiguous pattern stays ambiguous

    // The patch is gone and the hook's jump stays: lookups after a reinit still find both.
    CHECK(cdal_unhook(hp) == CDAL_OK && cdal_unhook(hf) == CDAL_OK);
    CHECK(img[0x1100] == 0x48 && img[0x1300] != 0x40);
    CHECK(cdal_reinit(&io) == CDAL_OK);
    CHECK(rva(1) == 0x2040 && rva(4) == 0x1300);
}

// cdal_reinit while other threads look up IDs: every call sees one whole database, never one that
// is being replaced (audit F07). The ids are in both databases of the fixture.
static void test_reinit_during_lookups(const std::filesystem::path& fixture) {
    static std::vector<std::uint8_t> img;
    std::ifstream f(fixture / "fixture.exe", std::ios::binary);
    img.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    const std::string dirs[] = {(fixture / "exact").string(), (fixture / "scan").string()};
    std::atomic<int> running{4};
    std::atomic<int> bad{0};
    std::vector<std::thread> readers;
    for (int t = 0; t < 4; ++t)
        readers.emplace_back([&] {
            for (int i = 0; i < 300; ++i, std::this_thread::yield()) {
                cdal_entry_info info{};
                info.struct_size = sizeof info;
                if (cdal_lookup(4, &info) != CDAL_OK || info.id != 4 || !info.name) ++bad;
                const uint32_t n = cdal_entry_count();
                if (n == 0 || cdal_entry_at(n - 1, &info) != CDAL_OK) ++bad;
                if (!*cdal_build_name()) ++bad;
            }
            --running;
        });
    for (int i = 0; running.load() > 0; ++i) {
        cdal_init_options io{};
        io.struct_size = sizeof io;
        io.directory_utf8 = dirs[i % 2].c_str();
        io.module_base = img.data();
        io.module_size = img.size();
        io.allow_scan = 1;
        CHECK(cdal_reinit(&io) == CDAL_OK);
    }
    for (auto& r : readers) r.join();
    CHECK(bad.load() == 0);
}

#if defined(_WIN32) && defined(_MSC_VER)
// Crash notes: a child copy of this test crashes inside a CDAL-hooked function; the
// parent checks the note it left in the fixture folder.
extern "C" NOINLINE int target_crash(int a) { TARGET_BODY(a + 5); }
static void* g_orig_crash = nullptr;
static NOINLINE int detour_crash(int a) {
    volatile int* volatile p = nullptr;
    return *p + reinterpret_cast<int (*)(int)>(g_orig_crash)(a);
}

// The same inside a mid hook callback, whose stub Windows can't unwind through.
extern "C" NOINLINE int target_mid_crash(int a) { TARGET_BODY(a + 6); }
static NOINLINE void mid_crash(cdal_context*, void*) {
    volatile int* volatile p = nullptr;
    *p = 1;
}

static void init_fixture(const std::filesystem::path& fixture, std::vector<std::uint8_t>& img) {
    std::ifstream f(fixture / "fixture.exe", std::ios::binary);
    img.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    const std::string dir = (fixture / "exact").string();
    cdal_init_options io{};
    io.struct_size = sizeof io;
    io.directory_utf8 = dir.c_str();
    io.module_base = img.data();
    io.module_size = img.size();
    io.allow_scan = 1;
    CHECK(cdal_reinit(&io) == CDAL_OK);
}

static void report_feature_off(const char* owner, const char* feature, const char* reason,
                               std::uint32_t error_code = CDAL_FEATURE_ERR_NONE) {
    cdal_feature_report r{};
    r.struct_size = sizeof r;
    r.owner = owner;
    r.feature = feature;
    r.state = CDAL_FEATURE_OFF;
    r.reason = reason;
    r.error_code = error_code;
    cdal_report_feature(&r);
}

static int crash_child(const std::filesystem::path& fixture, bool mid) {
    ::SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    static std::vector<std::uint8_t> img;
    init_fixture(fixture, img);
    cdal_set_crash_context("TestContext:crash_child");
    volatile std::uintptr_t probe_addr = 0;
    const std::uint32_t entry_count = cdal_entry_count();
    for (std::uint32_t i = 0; i < entry_count; ++i) {
        cdal_entry_info ei{};
        ei.struct_size = sizeof ei;
        if (cdal_entry_at(i, &ei) == CDAL_OK && ei.ok && ei.address != 0 &&
            (ei.kind == CDAL_KIND_FUNCTION || ei.kind == CDAL_KIND_CODE)) {
            probe_addr = ei.address + 4;
            break;
        }
    }
    const volatile std::uintptr_t* volatile anchor = &probe_addr;
    cdal_hook_handle h = 0;
    auto o = opts("CrashMod", 0);
    report_feature_off("CrashMod", "Crash on purpose", "testing crash notes");
    if (mid) {
        if (cdal_hook_mid(FN(target_mid_crash), &mid_crash, nullptr, &o, &h) != CDAL_OK) return 2;
        return opaque(&target_mid_crash)(anchor ? 1 : 2);  // never returns
    }
    if (cdal_hook_function(FN(target_crash), reinterpret_cast<void*>(&detour_crash), &g_orig_crash, &o, &h) != CDAL_OK)
        return 2;
    return opaque(&target_crash)(anchor ? 1 : 2);  // never returns
}

// The session record: a child copy of this test starts a session in fixture/session, places a hook,
// has one refused, and exits normally. The parent's own process never starts one (it isn't the game
// and has no CDAL_SESSION_ANY_PROCESS when it first initialises).
extern "C" NOINLINE int target_session(int a) { TARGET_BODY(a + 15); }
static void* g_orig_session = nullptr;
static NOINLINE int detour_session(int a) { return reinterpret_cast<int (*)(int)>(g_orig_session)(a) + 1; }

static int session_child(const std::filesystem::path& fixture) {
    static std::vector<std::uint8_t> img;
    std::ifstream f(fixture / "fixture.exe", std::ios::binary);
    img.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    const std::string dir = (fixture / "session").string();
    cdal_init_options io{};
    io.struct_size = sizeof io;
    io.directory_utf8 = dir.c_str();
    io.module_base = img.data();
    io.module_size = img.size();
    io.allow_scan = 1;
    if (cdal_reinit(&io) != CDAL_OK) return 2;
    cdal_hook_handle h = 0, refused = 0;
    auto o = opts("SessionMod", 0);
    void* orig = nullptr;
    if (cdal_hook_function(FN(target_session), reinterpret_cast<void*>(&detour_session), &g_orig_session, &o, &h) != CDAL_OK)
        return 3;
    if (opaque(&target_session)(1) != 17) return 4;
    if (cdal_hook_function_id(6, reinterpret_cast<void*>(&detour_session), &orig, &o, &refused) != CDAL_E_UNRESOLVED) return 5;
    report_feature_off("SessionMod", "Travel", "hook refused");
    report_feature_off("SessionMod", "ConflictFeat", "overlaps", CDAL_FEATURE_ERR_HOOK_CONFLICT);
    const uint32_t ids[] = {6};
    if (cdal_require(ids, 1, nullptr, 0) == CDAL_OK) return 7;  // a failed require outside a named feature
    // The writer thread writes the changes about a second later: wait up to 10 s for them.
    std::string json;
    for (int i = 0; i < 100; ++i, ::Sleep(100)) {
        std::ifstream s(fixture / "session" / "session.json", std::ios::binary);
        json.assign(std::istreambuf_iterator<char>(s), std::istreambuf_iterator<char>());
        if (json.find("\"refused\": 1,") != std::string::npos) break;
    }
    if (json.find("\"state\": \"running\"") == std::string::npos || json.find("\"hooks\": 1,") == std::string::npos ||
        json.find("\"refused\": 1,") == std::string::npos) {
        std::fprintf(stderr, "session.json while running:\n%s\n", json.c_str());
        return 6;
    }
    return 0;  // a normal exit: DLL detach writes "exited"
}

// Run history: a child copy of this test runs as one game start in fixture/history/CDAL (its bin64 is
// fixture/history, with a fake BSX.asi, BSX plugin and bsx.log). "crash" crashes in a hooked function,
// "normal" exits normally. Like BSX, each child rewrites bsx.log only after its first cdal_init.
extern "C" NOINLINE int target_history(int a) { TARGET_BODY(a + 25); }
static void* g_orig_history = nullptr;
static NOINLINE int detour_history(int a) { return reinterpret_cast<int (*)(int)>(g_orig_history)(a) + 1; }

static int history_child(const std::filesystem::path& fixture, const char* mode) {
    ::SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    const bool crash = std::strcmp(mode, "crash") == 0;
    static std::vector<std::uint8_t> img;
    std::ifstream f(fixture / "fixture.exe", std::ios::binary);
    img.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    const std::string dir = (fixture / "history" / "CDAL").string();
    cdal_init_options io{};
    io.struct_size = sizeof io;
    io.directory_utf8 = dir.c_str();
    io.module_base = img.data();
    io.module_size = img.size();
    io.allow_scan = 1;
    if (cdal_reinit(&io) != CDAL_OK) return 2;
    {
        std::ofstream bsx(fixture / "history" / "BSX" / "bsx.log", std::ios::binary | std::ios::trunc);
        bsx << (crash ? "bsx.log of the crash run\n" : "bsx.log of a normal run\n");
    }
    cdal_hook_handle h = 0;
    auto o = opts("HistoryMod", 0);
    report_feature_off("HistoryMod", "Travel", "testing the run history");
    if (crash) {
        if (cdal_hook_function(FN(target_crash), reinterpret_cast<void*>(&detour_crash), &g_orig_crash, &o, &h) != CDAL_OK)
            return 3;
        return opaque(&target_crash)(1);  // never returns
    }
    if (cdal_hook_function(FN(target_history), reinterpret_cast<void*>(&detour_history), &g_orig_history, &o, &h) != CDAL_OK)
        return 3;
    return opaque(&target_history)(1) == 27 ? 0 : 4;  // a normal exit: DLL detach writes "exited"
}

// Hooks on Windows' own functions. While SafetyHook writes a hook it makes the target's
// page non-executable, to catch other threads there. The thread writing the hook runs
// VirtualProtect's body in kernelbase.dll and NtProtectVirtualMemory in ntdll.dll; if
// the target shares a page with either, that thread stops on its own fault and the
// trap handler resumes it on the same fault forever (KB5132061 put kernelbase!Sleep on
// VirtualProtect's page, which hung every game launch with Crimson FastLoad). A child
// runs each case, so a hang shows up as a timeout instead of stopping the tests.
static void* g_orig_system = nullptr;
static std::atomic<int> g_system_calls{0};
using AnyFn = std::uintptr_t (*)(std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t,
                                 std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t,
                                 std::uintptr_t, std::uintptr_t);
// Passes up to twelve arguments through, enough for any Nt* call that may run while hooked.
static std::uintptr_t detour_system(std::uintptr_t a, std::uintptr_t b, std::uintptr_t c, std::uintptr_t d,
                                    std::uintptr_t e, std::uintptr_t f, std::uintptr_t g, std::uintptr_t h,
                                    std::uintptr_t i, std::uintptr_t j, std::uintptr_t k, std::uintptr_t l) {
    ++g_system_calls;
    return reinterpret_cast<AnyFn>(g_orig_system)(a, b, c, d, e, f, g, h, i, j, k, l);
}

// An ntdll syscall stub on the same page as NtProtectVirtualMemory: every Windows build has
// one, because the stubs are 32 bytes each and laid out side by side.
static std::uintptr_t ntdll_neighbour_of_protect(const char** chosen) {
    auto* base = reinterpret_cast<const std::uint8_t*>(::GetModuleHandleW(L"ntdll.dll"));
    const auto protect = reinterpret_cast<std::uintptr_t>(::GetProcAddress(
        reinterpret_cast<HMODULE>(const_cast<std::uint8_t*>(base)), "NtProtectVirtualMemory"));
    if (!base || !protect) return 0;
    auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    auto* exp = reinterpret_cast<const IMAGE_EXPORT_DIRECTORY*>(base + dir.VirtualAddress);
    auto* names = reinterpret_cast<const DWORD*>(base + exp->AddressOfNames);
    auto* ordinals = reinterpret_cast<const WORD*>(base + exp->AddressOfNameOrdinals);
    auto* functions = reinterpret_cast<const DWORD*>(base + exp->AddressOfFunctions);
    const std::uintptr_t page = protect & ~std::uintptr_t{0xFFF};
    std::uintptr_t best = 0;
    for (DWORD n = 0; n < exp->NumberOfNames; ++n) {
        const char* name = reinterpret_cast<const char*>(base + names[n]);
        if (std::strncmp(name, "Nt", 2) != 0) continue;
        const auto a = reinterpret_cast<std::uintptr_t>(base + functions[ordinals[n]]);
        if (a == protect || (a & ~std::uintptr_t{0xFFF}) != page) continue;
        static const std::uint8_t stub[] = {0x4C, 0x8B, 0xD1, 0xB8};  // mov r10, rcx; mov eax, imm32
        if (std::memcmp(reinterpret_cast<const void*>(a), stub, sizeof stub) != 0) continue;
        auto distance = [&](std::uintptr_t x) { return x > protect ? x - protect : protect - x; };
        if (!best || distance(a) < distance(best)) {
            best = a;
            *chosen = name;
        }
    }
    return best;
}

static int system_hook_child(const char* which) {
    ::SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    std::uintptr_t target = 0;
    if (std::strcmp(which, "sleep") == 0)
        target = reinterpret_cast<std::uintptr_t>(::GetProcAddress(::GetModuleHandleW(L"kernelbase.dll"), "Sleep"));
    else if (std::strcmp(which, "ntdll") == 0) {
        const char* name = "";
        target = ntdll_neighbour_of_protect(&name);
        std::fprintf(stderr, "ntdll case: hooking %s, next to NtProtectVirtualMemory\n", name);
    }
    if (!target) return 3;
    cdal_hook_handle h = 0;
    auto o = opts("SystemHookMod", 0);
    if (cdal_hook_function(target, reinterpret_cast<void*>(&detour_system), &g_orig_system, &o, &h) != CDAL_OK) {
        std::fprintf(stderr, "hook refused: %s\n", cdal_last_error());
        return 2;
    }
    if (std::strcmp(which, "sleep") == 0) {
        ::Sleep(0);
        if (g_system_calls.load() == 0) return 4;
    }
    if (cdal_unhook(h) != CDAL_OK) return 5;
    return 0;
}

static void test_system_function_hooks() {
    for (const wchar_t* which : {L"sleep", L"ntdll"}) {
        wchar_t self[MAX_PATH];
        ::GetModuleFileNameW(nullptr, self, MAX_PATH);
        std::wstring cmd = L"\"" + std::wstring(self) + L"\" --system-hook-child " + which;
        STARTUPINFOW si{};
        si.cb = sizeof si;
        PROCESS_INFORMATION pi{};
        CHECK(::CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi));
        if (!pi.hProcess) continue;
        const bool finished = ::WaitForSingleObject(pi.hProcess, 30000) == WAIT_OBJECT_0;
        if (!finished) {
            std::fprintf(stderr, "hooking %ls hung (the hooking thread faulted on the page it made non-executable)\n", which);
            ::TerminateProcess(pi.hProcess, 1);
            ::WaitForSingleObject(pi.hProcess, 5000);
        }
        DWORD code = 1;
        ::GetExitCodeProcess(pi.hProcess, &code);
        ::CloseHandle(pi.hThread);
        ::CloseHandle(pi.hProcess);
        if (finished && code != 0) std::fprintf(stderr, "hooking %ls: child exited with %lu\n", which, code);
        CHECK(finished && code == 0);
    }
}

static std::string read_text(const std::filesystem::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

static DWORD run_child(const wchar_t* mode, const std::filesystem::path& fixture) {
    wchar_t self[MAX_PATH];
    ::GetModuleFileNameW(nullptr, self, MAX_PATH);
    std::wstring cmd = L"\"" + std::wstring(self) + L"\" " + mode + L" \"" + fixture.wstring() + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    // Children start a session as if they were the game.
    ::SetEnvironmentVariableW(L"CDAL_SESSION_ANY_PROCESS", L"1");
    const BOOL started = ::CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi);
    ::SetEnvironmentVariableW(L"CDAL_SESSION_ANY_PROCESS", nullptr);
    CHECK(started);
    if (!started) return ~DWORD{0};
    CHECK(::WaitForSingleObject(pi.hProcess, 60000) == WAIT_OBJECT_0);
    DWORD code = 0;
    ::GetExitCodeProcess(pi.hProcess, &code);
    ::CloseHandle(pi.hThread);
    ::CloseHandle(pi.hProcess);
    return code;
}

// Hang notes: a child copy makes a real window, pumps it, then stalls for 10 s inside a mid hook
// owned by HangMod, spinning or waiting with the loader lock held, then pumps again. With
// CDAL_HANG_TRIP_MS=500 the watchdog writes the note about 6 s in (Windows calls a window hung
// after 5 s) and adds "recovered after" once the window answers again.
extern "C" NOINLINE int target_hang(int a) { TARGET_BODY(a + 16); }
static const char* g_hang_mode = "";
static volatile std::uint64_t g_spin_sink = 0;

static NOINLINE void spin_once(std::uint64_t i) { g_spin_sink = g_spin_sink * 6364136223846793005ull + i; }

static void pump(DWORD ms) {
    const ULONGLONG end = ::GetTickCount64() + ms;
    while (::GetTickCount64() < end) {
        MSG m;
        while (::PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            ::TranslateMessage(&m);
            ::DispatchMessageW(&m);
        }
        ::MsgWaitForMultipleObjects(0, nullptr, FALSE, 50, QS_ALLINPUT);
    }
}

static NOINLINE void hang_callback(cdal_context*, void*) {
    const ULONGLONG end = ::GetTickCount64() + 10000;
    if (std::strcmp(g_hang_mode, "spin") == 0) {
        for (std::uint64_t i = 0; ::GetTickCount64() < end; ++i) spin_once(i);
        return;
    }
    // The loader lock held, as in a DllMain deadlock: the note must not need it.
    using Lock = LONG(NTAPI*)(ULONG, ULONG*, PVOID*);
    using Unlock = LONG(NTAPI*)(ULONG, PVOID);
    const HMODULE ntdll = ::GetModuleHandleW(L"ntdll.dll");
    const auto lock = reinterpret_cast<Lock>(reinterpret_cast<void (*)()>(::GetProcAddress(ntdll, "LdrLockLoaderLock")));
    const auto unlock = reinterpret_cast<Unlock>(reinterpret_cast<void (*)()>(::GetProcAddress(ntdll, "LdrUnlockLoaderLock")));
    PVOID cookie = nullptr;
    const bool locked = lock && unlock && lock(0, nullptr, &cookie) >= 0;
    HANDLE never = ::CreateEventW(nullptr, TRUE, FALSE, nullptr);
    ::WaitForSingleObject(never, 10000);
    ::CloseHandle(never);
    if (locked) unlock(0, cookie);
}

static LRESULT CALLBACK hang_wndproc(HWND h, UINT msg, WPARAM w, LPARAM l) { return ::DefWindowProcW(h, msg, w, l); }

static int hang_child(const std::filesystem::path& fixture, const char* mode) {
    g_hang_mode = mode;
    static std::vector<std::uint8_t> img;
    std::ifstream f(fixture / "fixture.exe", std::ios::binary);
    img.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    const auto dir = fixture / (std::string("hang-") + mode);
    const std::string dir_utf8 = dir.string();
    WNDCLASSW wc{};
    wc.lpfnWndProc = &hang_wndproc;
    wc.hInstance = ::GetModuleHandleW(nullptr);
    wc.lpszClassName = L"CdalHangTest";
    ::RegisterClassW(&wc);
    HWND w = ::CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, L"CDAL hang test", WS_POPUP,
                               -32000, -32000, 64, 64, nullptr, nullptr, wc.hInstance, nullptr);
    if (!w) return 2;
    ::ShowWindow(w, SW_SHOWNOACTIVATE);
    if (std::strcmp(mode, "loader") == 0) {
        // Subclassed, as a mod's menu would do it: the window's own procedure is now outside the main
        // module (a jump to DefWindowProcW in allocated memory), and only its class's procedure is in it.
        auto* thunk = static_cast<std::uint8_t*>(::VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        if (!thunk) return 6;
        const auto def = reinterpret_cast<std::uintptr_t>(&::DefWindowProcW);
        thunk[0] = 0x48;
        thunk[1] = 0xB8;  // mov rax, imm64
        std::memcpy(thunk + 2, &def, 8);
        thunk[10] = 0xFF;
        thunk[11] = 0xE0;  // jmp rax
        ::SetWindowLongPtrW(w, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(thunk));
    }
    cdal_init_options io{};
    io.struct_size = sizeof io;
    io.directory_utf8 = dir_utf8.c_str();
    io.module_base = img.data();
    io.module_size = img.size();
    io.allow_scan = 1;
    if (cdal_reinit(&io) != CDAL_OK) return 3;
    cdal_hook_handle h = 0;
    auto o = opts("HangMod", 0);
    if (cdal_hook_mid(FN(target_hang), &hang_callback, nullptr, &o, &h) != CDAL_OK) return 4;
    pump(2000);  // the window answers, and the watchdog finds it
    opaque(&target_hang)(1);
    // Still stalled a moment ago: the note must be there already, written while the thread was stuck.
    bool noted = false;
    for (const auto& de : std::filesystem::directory_iterator(dir))
        noted |= de.path().filename().string().rfind("hang-", 0) == 0;
    if (!noted) return 5;
    pump(3000);  // answers again: "recovered after"
    return 0;
}

// Windows marks a window "not responding" only on an interactive window station: a CI runner
// that is a service (session 0) never sees one, so there the test can't run.
static bool interactive_desktop(std::string* where) {
    HWINSTA ws = ::GetProcessWindowStation();
    wchar_t name[128] = L"";
    DWORD need = 0;
    ::GetUserObjectInformationW(ws, UOI_NAME, name, sizeof name, &need);
    USEROBJECTFLAGS flags{};
    const bool got = ::GetUserObjectInformationW(ws, UOI_FLAGS, &flags, sizeof flags, &need) != FALSE;
    DWORD session = 0;
    ::ProcessIdToSessionId(::GetCurrentProcessId(), &session);
    char buf[256];
    std::snprintf(buf, sizeof buf, "window station %ls, %s, session %lu", name,
                  got && (flags.dwFlags & WSF_VISIBLE) ? "visible" : "not visible", session);
    *where = buf;
    return got && (flags.dwFlags & WSF_VISIBLE) && session != 0;
}

static void test_hang_notes(const std::filesystem::path& fixture) {
    std::string where;
    if (!interactive_desktop(&where)) {
        std::printf("hang notes: skipped, no interactive desktop here (%s)\n", where.c_str());
        return;
    }
    const char* modes[] = {"spin", "loader"};
    PROCESS_INFORMATION pis[2]{};
    for (int i = 0; i < 2; ++i) {
        const auto dir = fixture / (std::string("hang-") + modes[i]);
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        std::filesystem::create_directories(dir);
        for (const auto& de : std::filesystem::directory_iterator(fixture / "exact"))
            if (de.path().extension() == ".cdal") std::filesystem::copy_file(de.path(), dir / de.path().filename());
        wchar_t self[MAX_PATH];
        ::GetModuleFileNameW(nullptr, self, MAX_PATH);
        std::wstring cmd = L"\"" + std::wstring(self) + L"\" --hang-child \"" + fixture.wstring() + L"\" " +
                           (i ? L"loader" : L"spin");
        STARTUPINFOW si{};
        si.cb = sizeof si;
        ::SetEnvironmentVariableW(L"CDAL_SESSION_ANY_PROCESS", L"1");
        ::SetEnvironmentVariableW(L"CDAL_HANG_TRIP_MS", L"500");
        CHECK(::CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pis[i]));
        ::SetEnvironmentVariableW(L"CDAL_SESSION_ANY_PROCESS", nullptr);
        ::SetEnvironmentVariableW(L"CDAL_HANG_TRIP_MS", nullptr);
    }
    for (int i = 0; i < 2; ++i) {
        if (!pis[i].hProcess) continue;
        CHECK(::WaitForSingleObject(pis[i].hProcess, 60000) == WAIT_OBJECT_0);
        DWORD code = 1;
        ::GetExitCodeProcess(pis[i].hProcess, &code);
        ::CloseHandle(pis[i].hThread);
        ::CloseHandle(pis[i].hProcess);
        if (code) std::fprintf(stderr, "hang child %s exited with %lu (%s)\n", modes[i], code, where.c_str());
        CHECK(code == 0);
        const auto dir = fixture / (std::string("hang-") + modes[i]);
        std::vector<std::filesystem::path> notes;
        for (const auto& de : std::filesystem::directory_iterator(dir))
            if (de.path().filename().string().rfind("hang-", 0) == 0 && de.path().extension() == ".txt")
                notes.push_back(de.path());
        CHECK(notes.size() == 1);
        if (notes.empty()) continue;
        const std::string note = read_text(notes[0]);
        const bool spin = i == 0;
        CHECK(note.find("CDAL hang note") != std::string::npos);
        CHECK(note.find("Hang: the game's window has not answered Windows for about ") != std::string::npos);
        CHECK(note.find(spin ? "spinning: somewhere else 250 ms later" : "waiting: at the same place 250 ms later") !=
              std::string::npos);
        if (!spin) CHECK(note.find("  in: Windows") != std::string::npos);
        CHECK(note.find("inside HangMod's mid hook callback at exe+0x") != std::string::npos);
        CHECK(note.find("<< the stuck thread") != std::string::npos);
        CHECK(note.find("cdal.dll (") != std::string::npos);  // the mid hook dispatcher is on the stuck stack
        CHECK(note.find("HangMod (priority 0, code in exe)") != std::string::npos);
#ifdef NDEBUG  // a debug build's function pointer is an incremental-linking thunk, outside the callback's function
        CHECK(note.find("HangMod (priority 0, code in exe)  << on the stuck thread's stack") != std::string::npos);
#endif
        // cdal.dll is on the stuck stack (the mid hook dispatcher), but its own exit capture hooks are not.
        CHECK(note.find("CDAL (priority 2147483647, code in cdal.dll)") != std::string::npos);
        CHECK(note.find("CDAL (priority 2147483647, code in cdal.dll)  <<") == std::string::npos);
        CHECK(note.find("Last lines of hooks.log, oldest first:") != std::string::npos);
        CHECK(note.find("hang notes on: ") != std::string::npos);
        CHECK(note.find("hang notes: watching the game's window (class CdalHangTest, thread ") != std::string::npos);
        CHECK((note.find(", subclassed by a mod)") != std::string::npos) == !spin);  // found by its class's procedure
        CHECK(note.find("recovered after ") != std::string::npos);
        const std::string name = notes[0].filename().string();
        const std::string log = read_text(dir / "hooks.log");
        CHECK(log.find("note written: " + name) != std::string::npos);
        CHECK(log.find("hang: the game answers again after ") != std::string::npos);
        const std::string json = read_text(dir / "session.json");
        CHECK(json.find("\"notes\": [\"" + name + "\"]") != std::string::npos);
        CHECK(json.find("\"state\": \"exited\",") != std::string::npos);  // back to running, then a normal exit
        CHECK(json.find("\"longest_window_stall_s\": 0,") == std::string::npos);
        if (g_failures) std::fprintf(stderr, "%s note:\n%s\nhooks.log:\n%s\n", modes[i], note.c_str(), log.c_str());
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
}

// Frame-counter hang signal: Game::Update stops updating while the window continues answering
// Windows messages. Verifies stall detection, recovery, frame-signal.off, and hang-notes.off.
extern "C" NOINLINE int target_frame_update(int a) { TARGET_BODY(a + 29); }
static std::atomic<bool> g_frame_should_stall{false};
static HANDLE g_frame_release_event = nullptr;

static NOINLINE void frame_hang_callback(cdal_context*, void*) {
    if (!g_frame_should_stall.load(std::memory_order_acquire)) return;
    if (g_frame_release_event) ::WaitForSingleObject(g_frame_release_event, 15000);
}

static int frame_hang_child(const std::filesystem::path& fixture, const char* mode) {
    static std::vector<std::uint8_t> img;
    std::ifstream f(fixture / "fixture.exe", std::ios::binary);
    img.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    const auto dir = fixture / (std::string("frame-hang-") + mode);
    const std::string dir_utf8 = dir.string();

    WNDCLASSW wc{};
    wc.lpfnWndProc = &hang_wndproc;
    wc.hInstance = ::GetModuleHandleW(nullptr);
    wc.lpszClassName = L"CdalFrameHangTest";
    ::RegisterClassW(&wc);
    HWND w = ::CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, L"CDAL frame hang test",
                               WS_POPUP, -32000, -32000, 64, 64, nullptr, nullptr, wc.hInstance, nullptr);
    if (!w) return 2;
    ::ShowWindow(w, SW_SHOWNOACTIVATE);

    wchar_t addr_buf[32];
    _snwprintf_s(addr_buf, _countof(addr_buf), _TRUNCATE, L"0x%llX",
                 static_cast<unsigned long long>(FN(target_frame_update)));
    ::SetEnvironmentVariableW(L"CDAL_FRAME_TARGET_ADDR", addr_buf);
    ::SetEnvironmentVariableW(L"CDAL_FRAME_TRIP_MS", L"500");

    cdal_init_options io{};
    io.struct_size = sizeof io;
    io.directory_utf8 = dir_utf8.c_str();
    io.module_base = img.data();
    io.module_size = img.size();
    io.allow_scan = 1;
    if (cdal_reinit(&io) != CDAL_OK) return 3;

    cdal_hook_handle h = 0;
    auto o = opts("FrameHangMod", 0);
    if (cdal_hook_mid(FN(target_frame_update), &frame_hang_callback, nullptr, &o, &h) != CDAL_OK) return 4;

    if (std::strcmp(mode, "stall") != 0) {
        // With frame-signal.off or hang-notes.off, stopping updates must not write a hang note.
        opaque(&target_frame_update)(1);
        opaque(&target_frame_update)(2);
        pump(2200);
        return 0;
    }

    g_frame_release_event = ::CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!g_frame_release_event) return 5;
    g_frame_should_stall.store(false, std::memory_order_release);

    std::atomic<bool> worker_done{false};
    std::thread worker([&] {
        opaque(&target_frame_update)(1);
        opaque(&target_frame_update)(2);
        opaque(&target_frame_update)(3);
        g_frame_should_stall.store(true, std::memory_order_release);
        opaque(&target_frame_update)(4);  // blocks in frame_hang_callback until released
        g_frame_should_stall.store(false, std::memory_order_release);
        opaque(&target_frame_update)(5);  // Game::Update resumes
        worker_done.store(true, std::memory_order_release);
    });

    // The file appears before the watchdog samples live callbacks. Keep the
    // worker stalled and pump the window until the writer closes the note.
    bool noted = false;
    const ULONGLONG deadline = ::GetTickCount64() + 15000;
    while (!noted && ::GetTickCount64() < deadline) {
        pump(100);
        noted = read_text(dir / "hooks.log").find("note written: hang-") != std::string::npos;
    }
    ::SetEvent(g_frame_release_event);
    worker.join();
    ::CloseHandle(g_frame_release_event);
    g_frame_release_event = nullptr;
    if (!noted || !worker_done.load()) return 6;

    // Give the watchdog tick time to notice resumed frames and record recovery.
    pump(2200);
    return 0;
}

static void test_frame_signal_hang_notes(const std::filesystem::path& fixture) {
    const char* modes[] = {"stall", "off", "hang-off"};
    for (const char* mode : modes) {
        const auto dir = fixture / (std::string("frame-hang-") + mode);
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        std::filesystem::create_directories(dir);
        for (const auto& de : std::filesystem::directory_iterator(fixture / "exact"))
            if (de.path().extension() == ".cdal") std::filesystem::copy_file(de.path(), dir / de.path().filename());
        if (std::strcmp(mode, "off") == 0) {
            std::ofstream(dir / "frame-signal.off", std::ios::binary) << "";
        } else if (std::strcmp(mode, "hang-off") == 0) {
            std::ofstream(dir / "hang-notes.off", std::ios::binary) << "";
        }

        wchar_t self[MAX_PATH];
        ::GetModuleFileNameW(nullptr, self, MAX_PATH);
        std::wstring wmode(mode, mode + std::strlen(mode));
        std::wstring cmd = L"\"" + std::wstring(self) + L"\" --frame-hang-child \"" + fixture.wstring() + L"\" " + wmode;
        STARTUPINFOW si{};
        si.cb = sizeof si;
        PROCESS_INFORMATION pi{};
        ::SetEnvironmentVariableW(L"CDAL_SESSION_ANY_PROCESS", L"1");
        const BOOL started = ::CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi);
        ::SetEnvironmentVariableW(L"CDAL_SESSION_ANY_PROCESS", nullptr);
        CHECK(started);
        if (started && pi.hProcess) {
            CHECK(::WaitForSingleObject(pi.hProcess, 60000) == WAIT_OBJECT_0);
            DWORD code = 1;
            ::GetExitCodeProcess(pi.hProcess, &code);
            ::CloseHandle(pi.hThread);
            ::CloseHandle(pi.hProcess);
            CHECK(code == 0);
        }

        std::vector<std::filesystem::path> notes;
        for (const auto& de : std::filesystem::directory_iterator(dir))
            if (de.path().filename().string().rfind("hang-", 0) == 0 && de.path().extension() == ".txt")
                notes.push_back(de.path());

        const std::string log = read_text(dir / "hooks.log");
        const std::string json = read_text(dir / "session.json");
        if (std::strcmp(mode, "stall") == 0) {
            CHECK(notes.size() == 1);
            if (!notes.empty()) {
                const std::string note = read_text(notes[0]);
                const std::string name = notes[0].filename().string();
                CHECK(note.find("CDAL hang note") != std::string::npos);
                CHECK(note.find("Hang: Game::Update has not run for about ") != std::string::npos);
                CHECK(note.find("while the game's window still answered Windows") != std::string::npos);
                CHECK(note.find("waiting: at the same place 250 ms later") != std::string::npos);
                CHECK(note.find("inside FrameHangMod's mid hook callback") != std::string::npos);
                CHECK(note.find("<< the stuck thread") != std::string::npos);
                CHECK(note.find("recovered after ") != std::string::npos);
                CHECK(note.find("Game::Update is running again") != std::string::npos);
                CHECK(log.find("hang notes: frame signal on (Game::Update") != std::string::npos);
                CHECK(log.find("note written: " + name) != std::string::npos);
                CHECK(log.find("hang: Game::Update runs again after ") != std::string::npos);
                CHECK(json.find("\"notes\": [\"" + name + "\"]") != std::string::npos);
                CHECK(json.find("\"state\": \"exited\",") != std::string::npos);
                CHECK(json.find("\"hooks\": 1,") != std::string::npos);
                CHECK(json.find("\"file\": \"cdal.dll\"") == std::string::npos);
                CHECK(json.find("\"longest_frame_stall_s\": 0,") == std::string::npos);
            }
        } else if (std::strcmp(mode, "off") == 0) {
            CHECK(notes.empty());
            CHECK(log.find("hang notes: frame signal off (frame-signal.off)") != std::string::npos);
            CHECK(json.find("\"hooks\": 1,") != std::string::npos);
        } else {
            CHECK(notes.empty());
            CHECK(log.find("hang notes off (hang-notes.off)") != std::string::npos);
        }
        std::filesystem::remove_all(dir, ec);
    }
}

/// Silent exits: a child starts a session in fixture/exit and leaves in one of these ways.
//   wait:      waits until the parent kills it (a kill from outside): no detach, session.json says running;
//   second:    starts while a "wait" child runs (a second copy of the game): leaves that session alone;
//   game:      ExitProcess from the main module (the game closing itself): no note;
//   terminate: TerminateProcess on itself from the main module (the game's own Exit, PF-024): exited, no note;
//   handle:    the same through a real handle to itself (OpenProcess on its own pid);
//   nt:        NtTerminateProcess(-1) from the main module;
//   error:     TerminateProcess on itself with 0xC0000005, as a crash handler does: not a clean exit;
//   hooked:    another mod hooks TerminateProcess through CDAL first, then the game ends itself: exited;
//   through:   the game's ExitProcess with cdal_exit_helper.dll's frame above it: no note;
//   dll:       ExitProcess from cdal_exit_helper.dll (a mod closing the game): an exit note naming it;
//   dll-terminate: TerminateProcess on itself from cdal_exit_helper.dll: an exit note naming it.
static NOINLINE void game_exits(UINT code) { ::ExitProcess(code); }

static void* g_orig_terminate_mod = nullptr;
static BOOL WINAPI detour_terminate_mod(HANDLE h, UINT code) {
    return reinterpret_cast<BOOL(WINAPI*)(HANDLE, UINT)>(g_orig_terminate_mod)(h, code);
}

static int exit_child(const std::filesystem::path& fixture, const char* how) {
    static std::vector<std::uint8_t> img;
    std::ifstream f(fixture / "fixture.exe", std::ios::binary);
    img.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    const std::string dir = (fixture / "exit").string();
    cdal_init_options io{};
    io.struct_size = sizeof io;
    io.directory_utf8 = dir.c_str();
    io.module_base = img.data();
    io.module_size = img.size();
    io.allow_scan = 1;
    if (cdal_reinit(&io) != CDAL_OK) return 2;
    report_feature_off("ExitMod", "Closes the game", "testing exit notes");
    auto is = [&](const char* m) { return std::strcmp(how, m) == 0; };
    if (is("wait")) {
        { std::ofstream ready(fixture / "exit" / "ready.txt"); }
        HANDLE never = ::CreateEventW(nullptr, TRUE, FALSE, nullptr);
        ::WaitForSingleObject(never, 60000);
        return 5;
    }
    if (is("second")) return 0;
    if (is("game")) ::ExitProcess(0);
    if (is("terminate")) ::TerminateProcess(::GetCurrentProcess(), 0);
    if (is("handle")) {
        HANDLE me = ::OpenProcess(PROCESS_TERMINATE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, ::GetCurrentProcessId());
        if (!me) return 6;
        ::TerminateProcess(me, 6);
    }
    if (is("nt")) {
        using Nt = LONG(NTAPI*)(HANDLE, LONG);
        const auto nt = reinterpret_cast<Nt>(reinterpret_cast<void (*)()>(::GetProcAddress(::GetModuleHandleW(L"ntdll.dll"), "NtTerminateProcess")));
        if (!nt) return 6;
        nt(reinterpret_cast<HANDLE>(static_cast<LONG_PTR>(-1)), 8);
    }
    if (is("error")) ::TerminateProcess(::GetCurrentProcess(), 0xC0000005);
    if (is("hooked")) {
        const auto target = reinterpret_cast<std::uintptr_t>(::GetProcAddress(::GetModuleHandleW(L"kernelbase.dll"), "TerminateProcess"));
        cdal_hook_handle h = 0;
        auto o = opts("TerminateMod", 0);
        if (cdal_hook_function(target, reinterpret_cast<void*>(&detour_terminate_mod), &g_orig_terminate_mod, &o, &h) != CDAL_OK)
            return 6;
        ::TerminateProcess(::GetCurrentProcess(), 10);
    }
    if (is("terminate") || is("handle") || is("nt") || is("error") || is("hooked")) return 5;
    const HMODULE helper = ::LoadLibraryW(L"cdal_exit_helper.dll");
    if (!helper) return 4;
    if (is("through")) {
        // The game closes itself while a mod's frame is on the stack above it: no note.
        using Through = void (*)(void (*)(UINT), UINT);
        const auto through = reinterpret_cast<Through>(reinterpret_cast<void (*)()>(::GetProcAddress(helper, "cdal_test_call_through")));
        if (!through) return 4;
        through(&game_exits, 9);
        return 5;
    }
    using ExitNow = void (*)(UINT);
    const auto exit_now = reinterpret_cast<ExitNow>(reinterpret_cast<void (*)()>(
        ::GetProcAddress(helper, is("dll-terminate") ? "cdal_test_terminate_now" : "cdal_test_exit_now")));
    if (!exit_now) return 4;
    exit_now(is("dll-terminate") ? 11 : 7);
    return 5;
}

// Starts a "wait" exit child and returns once its session runs (it wrote ready.txt).
static PROCESS_INFORMATION start_waiting_child(const std::filesystem::path& fixture) {
    wchar_t self[MAX_PATH];
    ::GetModuleFileNameW(nullptr, self, MAX_PATH);
    std::wstring cmd = L"\"" + std::wstring(self) + L"\" --exit-child-wait \"" + fixture.wstring() + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    ::SetEnvironmentVariableW(L"CDAL_SESSION_ANY_PROCESS", L"1");
    const BOOL started = ::CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi);
    ::SetEnvironmentVariableW(L"CDAL_SESSION_ANY_PROCESS", nullptr);
    CHECK(started);
    for (int i = 0; started && i < 300 && !std::filesystem::exists(fixture / "exit" / "ready.txt"); ++i) ::Sleep(100);
    CHECK(std::filesystem::exists(fixture / "exit" / "ready.txt"));
    return pi;
}

static void test_exit_notes(const std::filesystem::path& fixture) {
    const auto dir = fixture / "exit";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir);
    for (const auto& de : std::filesystem::directory_iterator(fixture / "exact"))
        if (de.path().extension() == ".cdal") std::filesystem::copy_file(de.path(), dir / de.path().filename());
    auto exit_notes = [&] {
        int n = 0;
        for (const auto& de : std::filesystem::directory_iterator(dir)) n += de.path().filename().string().rfind("exit-", 0) == 0;
        return n;
    };
    auto count = [](const std::string& text, const char* what) {
        int n = 0;
        for (auto at = text.find(what); at != std::string::npos; at = text.find(what, at + 1)) ++n;
        return n;
    };
    auto state_is = [&](const char* state) {
        return read_text(dir / "session.json").find(std::string("\"state\": \"") + state + "\",") != std::string::npos;
    };

    // A kill from outside, with a second copy of the game started meanwhile (PF-025).
    PROCESS_INFORMATION waiting = start_waiting_child(fixture);
    const std::string live = read_text(dir / "session.json");
    CHECK(live.find("\"state\": \"running\",") != std::string::npos);
    CHECK(run_child(L"--exit-child-second", fixture) == 0);
    // The second copy left the running session's record alone.
    const std::string after = read_text(dir / "session.json");
    CHECK(after.find("\"pid\": " + std::to_string(waiting.dwProcessId) + ",") != std::string::npos);
    CHECK(after.find("\"state\": \"running\",") != std::string::npos);
    CHECK(!std::filesystem::exists(dir / "session-prev.json"));
    CHECK(!std::filesystem::exists(dir / "runs"));
    std::string log = read_text(dir / "hooks.log");
    CHECK(log.find("session start skipped: the game is already running as pid " + std::to_string(waiting.dwProcessId) +
                   " (its session started ") != std::string::npos);
    CHECK(count(log, "session start: ") == 1);
    if (waiting.hProcess) {
        CHECK(::TerminateProcess(waiting.hProcess, 3));  // from outside: no capture, no detach
        ::WaitForSingleObject(waiting.hProcess, 10000);
        ::CloseHandle(waiting.hThread);
        ::CloseHandle(waiting.hProcess);
    }
    CHECK(state_is("running"));
    CHECK(read_text(dir / "hooks.log").find("session end:") == std::string::npos);

    CHECK(run_child(L"--exit-child-game", fixture) == 0);
    log = read_text(dir / "hooks.log");
    CHECK(log.find("the previous session (pid ") != std::string::npos);
    CHECK(log.find(") ended without a clean exit and without a note: it was closed from outside") != std::string::npos);
    CHECK(log.find("; its last line: ") != std::string::npos);
    CHECK(log.find("exit capture on: ") != std::string::npos);
    CHECK(log.find("session end: the game closed itself through ExitProcess, exit code 0") != std::string::npos);
    CHECK(exit_notes() == 0);  // the game closing itself leaves no note
    CHECK(state_is("exited"));
    // The capture's hooks are CDAL's own: in hooks.log, not counted in session.json.
    CHECK(read_text(dir / "session.json").find("\"hooks\": 0,") != std::string::npos);
    CHECK(read_text(dir / "session.json").find("\"file\": \"cdal.dll\"") == std::string::npos);

    // The game ends itself without DLL shutdown (PF-024): recorded as a clean exit, no note.
    struct SelfEnd {
        const wchar_t* mode;
        DWORD code;
        const char* via;
    };
    for (const SelfEnd c : {SelfEnd{L"--exit-child-terminate", 0, "TerminateProcess, exit code 0"},
                            SelfEnd{L"--exit-child-handle", 6, "TerminateProcess, exit code 6"},
                            SelfEnd{L"--exit-child-nt", 8, "NtTerminateProcess, exit code 8"},
                            SelfEnd{L"--exit-child-hooked", 10, "TerminateProcess, exit code 10"}}) {
        CHECK(run_child(c.mode, fixture) == c.code);
        const bool exited = state_is("exited");
        if (!exited) std::fprintf(stderr, "%ls: session.json:\n%s\n", c.mode, read_text(dir / "session.json").c_str());
        CHECK(exited);
        CHECK(read_text(dir / "hooks.log").find(std::string("session end: the game closed itself through ") + c.via) !=
              std::string::npos);
        CHECK(exit_notes() == 0);
    }
    log = read_text(dir / "hooks.log");
    CHECK(log.find("chain: CDAL(2147483647) > TerminateMod(0)") != std::string::npos);  // the other mod shares the chain
    CHECK(count(log, "ended without a clean exit") == 1);  // only the kill

    // An error code, as a crash handler ends the game: not recorded as a clean exit.
    CHECK(run_child(L"--exit-child-error", fixture) == 0xC0000005);
    CHECK(state_is("running"));
    CHECK(read_text(dir / "hooks.log").find("with exit code 0xC0000005, an error code") != std::string::npos);

    CHECK(run_child(L"--exit-child-through", fixture) == 9);
    CHECK(exit_notes() == 0);  // the game called ExitProcess; the mod's frame was only on the way
    CHECK(run_child(L"--exit-child-dll", fixture) == 7);
    CHECK(exit_notes() == 1);
    std::string note;
    std::string name;
    for (const auto& de : std::filesystem::directory_iterator(dir))
        if (de.path().filename().string().rfind("exit-", 0) == 0) {
            note = read_text(de.path());
            name = de.path().filename().string();
        }
    CHECK(note.find("CDAL exit note") != std::string::npos);
    CHECK(note.find("Exit: thread ") != std::string::npos);
    CHECK(note.find("  cdal_exit_helper.dll (") != std::string::npos);
    CHECK(note.find("Closed by: cdal_exit_helper.dll (the nearest caller of ExitProcess") != std::string::npos);
    CHECK(note.find("  cdal_hook_tests.exe (") == std::string::npos);  // the main module (the game) is left out of the stack list
    CHECK(note.find("Last lines of hooks.log, oldest first:") != std::string::npos);
    CHECK(note.find("ExitMod / Closes the game (cdal_hook_tests.exe): testing exit notes") != std::string::npos);
    std::string json = read_text(dir / "session.json");
    CHECK(json.find("\"state\": \"exited\",") != std::string::npos);
    CHECK(json.find("\"notes\": [\"" + name + "\"]") != std::string::npos);
    CHECK(read_text(dir / "hooks.log").find("note written: " + name) != std::string::npos);
    CHECK(read_text(dir / "hooks.log").find("session end: closed by cdal_exit_helper.dll through ExitProcess") != std::string::npos);
    // An exit with a note is clean: the next start says nothing about it.
    CHECK(count(read_text(dir / "hooks.log"), "ended without a clean exit") == 2);  // the kill and the error code

    // A mod ends the game with TerminateProcess: an exit note names it.
    for (const auto& de : std::filesystem::directory_iterator(dir))
        if (de.path().filename().string().rfind("exit-", 0) == 0) std::filesystem::remove(de.path(), ec);
    CHECK(run_child(L"--exit-child-dll-terminate", fixture) == 11);
    CHECK(exit_notes() == 1);
    for (const auto& de : std::filesystem::directory_iterator(dir))
        if (de.path().filename().string().rfind("exit-", 0) == 0) note = read_text(de.path());
    CHECK(note.find("Exit: thread ") != std::string::npos);
    CHECK(note.find(", through TerminateProcess, exit code 11") != std::string::npos);
    CHECK(note.find("Closed by: cdal_exit_helper.dll (the nearest caller of TerminateProcess") != std::string::npos);
    CHECK(state_is("exited"));
    CHECK(read_text(dir / "hooks.log").find("session end: closed by cdal_exit_helper.dll through TerminateProcess, exit code 11") !=
          std::string::npos);
    if (g_failures) std::fprintf(stderr, "exit note:\n%s\nhooks.log:\n%s\n", note.c_str(), read_text(dir / "hooks.log").c_str());
    std::filesystem::remove_all(dir, ec);
}

static void test_session(const std::filesystem::path& fixture) {
    const auto dir = fixture / "session";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir);
    for (const auto& de : std::filesystem::directory_iterator(fixture / "exact"))
        if (de.path().extension() == ".cdal") std::filesystem::copy_file(de.path(), dir / de.path().filename());
    {
        std::ofstream big(dir / "hooks.log", std::ios::binary);
        const std::string line(99, 'x');
        for (int i = 0; i < 11000; ++i) big << line << '\n';  // just over 1 MB
    }
    {
        std::ofstream old(dir / "session.json", std::ios::binary);
        old << "{\"old\": 1}\n";
    }

    CHECK(run_child(L"--session-child", fixture) == 0);
    CHECK(std::filesystem::file_size(dir / "hooks.old.log", ec) > 1024 * 1024);
    const std::string log = read_text(dir / "hooks.log");
    CHECK(log.size() < 64 * 1024);
    CHECK(log.find(std::string("session start: cdal.dll ") + cdal_library_version() + " (C API ") != std::string::npos);
    CHECK(log.find("; the old log is now hooks.old.log; the last session is in session-prev.json") != std::string::npos);
    CHECK(log.find("crash notes on") != std::string::npos);  // armed at the start, before the first hook
    CHECK(log.find("crash notes on") < log.find("hook function"));
    CHECK(read_text(dir / "session-prev.json") == "{\"old\": 1}\n");
    std::string json = read_text(dir / "session.json");
    CHECK(json.find("\"cdal_session\": 1,") != std::string::npos);
    CHECK(json.find(std::string("\"cdal\": \"") + cdal_library_version() + "\",") != std::string::npos);
    CHECK(json.find("\"state\": \"exited\",") != std::string::npos);
    CHECK(json.find("\"hooks\": 1,") != std::string::npos);
    CHECK(json.find("\"refused\": 1,") != std::string::npos);
    CHECK(json.find("\"longest_frame_stall_s\": 0,") != std::string::npos);
    CHECK(json.find("{\"file\": \"cdal_hook_tests.exe\", \"owners\": [\"SessionMod\"], \"hooks\": 1, \"refused\": 1}") !=
          std::string::npos);
    CHECK(json.find("{\"module\": \"cdal_hook_tests.exe\", \"owner\": \"SessionMod\", \"feature\": \"Travel\", \"state\": \"off\", "
                    "\"reason\": \"hook refused\"}") != std::string::npos);
    CHECK(json.find("{\"module\": \"cdal_hook_tests.exe\", \"owner\": \"SessionMod\", \"feature\": \"ConflictFeat\", \"state\": \"off\", "
                    "\"reason\": \"overlaps\", \"error_code\": \"hook_conflict\"}") != std::string::npos);
    // A failed require shows the owner its module passed when it hooked.
    CHECK(json.find("{\"module\": \"cdal_hook_tests.exe\", \"owner\": \"SessionMod\", \"feature\": \"\", \"state\": \"off\", "
                    "\"reason\": \"missing on fixture-1.0: Test::Missing: pattern not found\", \"error_code\": \"missing_id\"}") != std::string::npos);
    CHECK(json.find(":\\\\") == std::string::npos && json.find(":/") == std::string::npos);  // file names, no paths
    CHECK(!std::filesystem::exists(dir / "session.json.tmp"));
    if (g_failures) std::fprintf(stderr, "session.json:\n%s\nhooks.log:\n%s\n", json.c_str(), log.c_str());

    // The next start: the log is small now and stays; the last session moves aside.
    CHECK(run_child(L"--session-child", fixture) == 0);
    CHECK(read_text(dir / "session-prev.json").find("\"state\": \"exited\",") != std::string::npos);
    auto count = [](const std::string& text, const char* what) {
        int n = 0;
        for (auto at = text.find(what); at != std::string::npos; at = text.find(what, at + 1)) ++n;
        return n;
    };
    const std::string log2 = read_text(dir / "hooks.log");
    CHECK(count(log2, "session start: ") == 2);
    CHECK(count(log2, "the old log is now hooks.old.log") == 1);
    std::filesystem::remove_all(dir, ec);
}

static DWORD run_history_child(const char* mode, const std::filesystem::path& fixture) {
    const std::wstring m(mode, mode + std::strlen(mode));
    return run_child((L"--history-child-" + m).c_str(), fixture);
}

static std::vector<std::filesystem::path> run_folders(const std::filesystem::path& runs) {
    std::vector<std::filesystem::path> out;
    std::error_code ec;
    for (const auto& de : std::filesystem::directory_iterator(runs, ec))
        if (de.is_directory()) out.push_back(de.path());
    return out;
}

// After a crash and two normal starts, the crash run is still there with its note, its own part of
// hooks.log, the bsx.log it wrote and the hashes of what it ran; pruning keeps failed runs.
static void test_run_history(const std::filesystem::path& fixture) {
    namespace fs = std::filesystem;
    const auto bin = fixture / "history";
    const auto dir = bin / "CDAL";
    std::error_code ec;
    fs::remove_all(bin, ec);
    fs::create_directories(dir);
    fs::create_directories(bin / "BSX" / "plugins");
    for (const auto& de : fs::directory_iterator(fixture / "exact"))
        if (de.path().extension() == ".cdal") fs::copy_file(de.path(), dir / de.path().filename());
    std::ofstream(bin / "BSX.asi", std::ios::binary) << "abc";
    std::ofstream(bin / "BSX" / "plugins" / "Plugin.dll", std::ios::binary).close();  // empty

    CHECK(run_history_child("crash", fixture) == static_cast<DWORD>(EXCEPTION_ACCESS_VIOLATION));
    std::string note;
    for (const auto& de : fs::directory_iterator(dir))
        if (de.path().filename().string().rfind("crash-", 0) == 0) note = de.path().filename().string();
    CHECK(!note.empty());
    // A rotation split the crash run's part of hooks.log: its start line is in hooks.old.log now.
    fs::rename(dir / "hooks.log", dir / "hooks.old.log");
    std::ofstream(dir / "hooks.log", std::ios::binary) << "2026-01-01 00:00:00  a line after the rotation\n";
    // An update between the two starts that keeps the archive's write time, as unzipping does: the
    // same bytes rewritten a second later, with the write time set back.
    ::Sleep(1100);
    std::ofstream(bin / "BSX.asi", std::ios::binary | std::ios::trunc) << "abc";
    fs::last_write_time(bin / "BSX.asi", fs::file_time_type::clock::now() - std::chrono::hours(24 * 365));
    CHECK(run_history_child("normal", fixture) == 0);
    CHECK(read_text(dir / "hooks.log").find("run history: the last session (crashed) is kept in runs\\") != std::string::npos);
    CHECK(run_history_child("normal", fixture) == 0);

    fs::path crashed;
    int runs = 0;
    for (const auto& r : run_folders(dir / "runs")) {
        ++runs;
        if (read_text(r / "run.json").find("\"ended\": \"crashed\"") != std::string::npos) crashed = r;
    }
    CHECK(runs == 2);  // the crash run and the first normal run; the second is the current session
    CHECK(!crashed.empty());
    if (crashed.empty()) return;
    const std::string run = read_text(crashed / "run.json");
    CHECK(run.find("\"cdal_run\": 1,") != std::string::npos);
    CHECK(run.find("\"failed\": true,") != std::string::npos);
    CHECK(run.find("\"hooks_log\": \"hooks.old.log and hooks.log\"") != std::string::npos);
    CHECK(run.find("\"bsx_log\": \"copied\"") != std::string::npos);
    CHECK(run.find("\"notes\": [\"" + note + "\"]") != std::string::npos);
    CHECK(read_text(crashed / "session.json").find("\"state\": \"crashed\",") != std::string::npos);
    CHECK(read_text(crashed / note).find("CDAL crash note") != std::string::npos);
    CHECK(fs::exists(dir / note));  // copied, not moved
    // Its own part of hooks.log: its start line first, its hook, and nothing of the later starts.
    const std::string log = read_text(crashed / "hooks.log");
    const std::string pid = crashed.filename().string().substr(16);
    CHECK(log.find("session start: ") < 32);
    CHECK(log.find("session start: ", 32) == std::string::npos);
    CHECK(log.find(", pid " + pid) != std::string::npos);
    CHECK(log.find("owner=HistoryMod") != std::string::npos);
    CHECK(log.find("note written: " + note) != std::string::npos);
    CHECK(log.find("a line after the rotation") != std::string::npos);
    CHECK(read_text(crashed / "bsx.log") == "bsx.log of the crash run\n");
    // The code it ran, as found at the next start.
    const std::string bins = read_text(crashed / "binaries.json");
    CHECK(bins.find("\"cdal_binaries\": 1,") != std::string::npos);
    CHECK(bins.find("{\"file\": \"cdal.dll\", \"role\": \"cdal\", \"size\": ") != std::string::npos);
    CHECK(bins.find(std::string("\"version\": \"") + cdal_library_version() + ".0\"") != std::string::npos);
    CHECK(bins.find("{\"file\": \"BSX.asi\", \"role\": \"bsx\", \"size\": 3, "
                    "\"sha256\": \"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad\"") != std::string::npos);
    CHECK(bins.find("{\"file\": \"Plugin.dll\", \"role\": \"bsx plugin\", \"size\": 0, "
                    "\"sha256\": \"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\"") != std::string::npos);
    CHECK(bins.find("{\"file\": \"cdal_hook_tests.exe\", \"role\": \"module\", \"size\": ") != std::string::npos);
    // BSX.asi changed after the run started, though its write time says otherwise; Plugin.dll didn't.
    auto row_of = [&](const char* file) {
        const auto at = bins.find(std::string("{\"file\": \"") + file + "\"");
        return at == std::string::npos ? std::string() : bins.substr(at, bins.find('}', at) - at);
    };
    CHECK(row_of("BSX.asi").find("\"changed_since_run\": true") != std::string::npos);
    CHECK(row_of("Plugin.dll").find("\"changed_since_run\": false") != std::string::npos);
    CHECK(row_of("cdal.dll").find("\"changed_since_run\": false") != std::string::npos);
    for (const std::string* text : {&run, &bins})
        CHECK(text->find(":\\\\") == std::string::npos && text->find(":/") == std::string::npos);  // file names, no paths
    if (g_failures) std::fprintf(stderr, "run.json:\n%s\nbinaries.json:\n%s\nhooks.log part:\n%s\n", run.c_str(), bins.c_str(), log.c_str());

    // Pruning: the 5 newest runs, and the 3 newest failed ones even when older. Only run folders go.
    for (int i = 1; i <= 8; ++i) {
        char name[32];
        std::snprintf(name, sizeof name, "20200101-00000%d-1", i);
        fs::create_directories(dir / "runs" / name);
        std::ofstream(dir / "runs" / name / "run.json") << (i % 2 ? "{\"failed\": true}" : "{\"failed\": false}");
    }
    fs::create_directories(dir / "runs" / "not-a-run");
    CHECK(run_history_child("normal", fixture) == 0);
    std::vector<std::string> kept;
    for (const auto& r : run_folders(dir / "runs")) kept.push_back(r.filename().string());
    std::sort(kept.begin(), kept.end());
    // The three real runs (crash, normal, normal) are the newest; then 000008, and the failed 000007 and 000005.
    CHECK(kept.size() == 7);
    if (kept.size() == 7) {
        CHECK(kept[0] == "20200101-000005-1");
        CHECK(kept[1] == "20200101-000007-1");
        CHECK(kept[2] == "20200101-000008-1");
        CHECK(kept[6] == "not-a-run");
    }
    CHECK(fs::exists(crashed / "run.json"));
    if (g_failures) for (const auto& k : kept) std::fprintf(stderr, "kept: %s\n", k.c_str());
    fs::remove_all(bin, ec);
}

static void test_crash_note(const std::filesystem::path& fixture, bool mid) {
    const auto dir = fixture / "exact";
    auto notes = [&] {
        std::vector<std::filesystem::path> out;
        for (const auto& de : std::filesystem::directory_iterator(dir))
            if (de.path().filename().string().rfind("crash-", 0) == 0) out.push_back(de.path());
        return out;
    };
    for (const auto& p : notes()) std::filesystem::remove(p);

    const DWORD code = run_child(mid ? L"--crash-child-mid" : L"--crash-child", fixture);
    if (code != static_cast<DWORD>(EXCEPTION_ACCESS_VIOLATION))
        std::fprintf(stderr, "crash_child(%s) exited with 0x%08lX (expected 0x%08lX)\n",
                     mid ? "mid" : "fn", code, static_cast<DWORD>(EXCEPTION_ACCESS_VIOLATION));
    CHECK(code == static_cast<DWORD>(EXCEPTION_ACCESS_VIOLATION));

    const auto found = notes();
    CHECK(found.size() == 1);
    if (found.empty()) return;
    std::ifstream f(found[0]);
    const std::string note((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    f.close();
    CHECK(note.find("CDAL crash note") != std::string::npos);
    CHECK(note.find("Crash: access violation (0xC0000005)") != std::string::npos);
    CHECK(note.find(mid ? "writing address 0x0" : "reading address 0x0") != std::string::npos);
    const auto sig_pos = note.find("Signature: ");
    CHECK(sig_pos != std::string::npos);
    if (sig_pos != std::string::npos) {
        const auto sig_end = note.find('\n', sig_pos);
        const std::string sig = note.substr(sig_pos, sig_end == std::string::npos ? sig_end : sig_end - sig_pos);
        CHECK(sig.find("build=fixture-1.0") != std::string::npos);
        CHECK(sig.find(std::string("cdal=") + cdal_library_version() + "/") != std::string::npos);
        CHECK(sig.find(" bsx=") != std::string::npos);
        CHECK(sig.find(" exc=0xC0000005 ") != std::string::npos);
        CHECK(sig.find(" at=cdal_hook_tests.exe+0x") != std::string::npos);
        CHECK(sig.find(" pe=") != std::string::npos);
        CHECK(sig.find(":\\") == std::string::npos && sig.find(":/") == std::string::npos);
    }
    CHECK(note.find("CrashMod (priority 0, code in ") != std::string::npos);
    CHECK(note.find("(crashed here, ") != std::string::npos);
    CHECK(note.find("<< on the crashed stack") != std::string::npos);
    // It ends with the timeline: the session's start and the hook that crashed.
    CHECK(note.find("Features that are off (reported by mods, or a require() that failed):\n"
                    "  CrashMod / Crash on purpose (cdal_hook_tests.exe): testing crash notes") != std::string::npos);
    CHECK(note.find("active crash context: TestContext:crash_child") != std::string::npos);
    CHECK(note.find("Game addresses on the crashed stack (nearest CDAL IDs):") != std::string::npos);
    CHECK(note.find("+0x4") != std::string::npos);
    const auto tail = note.find("Last lines of hooks.log, oldest first:");
    CHECK(tail != std::string::npos);
    CHECK(note.find("session start: cdal.dll", tail) != std::string::npos);
    CHECK(note.find("owner=CrashMod", tail) != std::string::npos);
    // hooks.log names the note, and session.json says the session crashed and which note it left.
    const std::string name = found[0].filename().string();
    CHECK(read_text(dir / "hooks.log").find("note written: " + name) != std::string::npos);
    const std::string json = read_text(dir / "session.json");
    CHECK(json.find("\"state\": \"crashed\",") != std::string::npos);
    CHECK(json.find("\"notes\": [\"" + name + "\"]") != std::string::npos);
    CHECK(json.find("\"owners\": [\"CrashMod\"]") != std::string::npos);
    for (const auto& p : found) std::filesystem::remove(p);
    std::error_code ec;
    std::filesystem::remove_all(dir / "runs", ec);  // the second crash child kept the first one's run
}

static int retry_child(const std::filesystem::path& fixture) {
    static std::vector<std::uint8_t> img;
    std::ifstream f(fixture / "fixture.exe", std::ios::binary);
    img.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    const std::filesystem::path dir = fixture / "retry";
    const std::string dir_utf8 = dir.string();
    cdal_init_options io{};
    io.struct_size = sizeof io;
    io.directory_utf8 = dir_utf8.c_str();
    io.module_base = img.data();
    io.module_size = img.size();
    io.allow_scan = 1;
    if (cdal_reinit(&io) != CDAL_OK) return 2;

    HANDLE tmp_lock = ::CreateFileW((dir / "session.json.tmp").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                      FILE_ATTRIBUTE_NORMAL, nullptr);
    if (tmp_lock == INVALID_HANDLE_VALUE) return 3;

    report_feature_off("RetryMod", "RetryFeature", "locked");

    bool saw_warn = false;
    for (int i = 0; i < 100 && !saw_warn; ++i) {
        ::Sleep(50);
        saw_warn = read_text(dir / "hooks.log").find("warning: could not write session.json (will retry)") !=
                   std::string::npos;
    }
    ::CloseHandle(tmp_lock);
    if (!saw_warn) return 4;

    bool saw_retry = false;
    for (int i = 0; i < 100 && !saw_retry; ++i) {
        ::Sleep(50);
        saw_retry = read_text(dir / "session.json").find("\"feature\": \"RetryFeature\"") != std::string::npos;
    }
    return saw_retry ? 0 : 5;
}

static void test_session_write_retry(const std::filesystem::path& fixture) {
    const auto dir = fixture / "retry";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir);
    for (const auto& de : std::filesystem::directory_iterator(fixture / "exact"))
        if (de.path().extension() == ".cdal") std::filesystem::copy_file(de.path(), dir / de.path().filename());
    CHECK(run_child(L"--retry-child", fixture) == 0);
    CHECK(read_text(dir / "hooks.log").find("warning: could not write session.json (will retry)") != std::string::npos);
    CHECK(read_text(dir / "session.json").find("\"feature\": \"RetryFeature\"") != std::string::npos);
    std::filesystem::remove_all(dir, ec);
}

static int init_fail_child(const std::filesystem::path& fixture) {
    static std::vector<std::uint8_t> img;
    std::ifstream f(fixture / "fixture.exe", std::ios::binary);
    img.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    const std::string dir = (fixture / "init_fail").string();
    cdal_init_options io{};
    io.struct_size = sizeof io;
    io.directory_utf8 = dir.c_str();
    io.module_base = img.data();
    io.module_size = img.size();
    return cdal_init_ex(&io) == CDAL_E_NO_DATABASE ? 0 : 2;
}

static void test_init_failure_logged(const std::filesystem::path& fixture) {
    const auto dir = fixture / "init_fail";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir);
    CHECK(run_child(L"--init-fail-child", fixture) == 0);
    const std::string log = read_text(dir / "hooks.log");
    CHECK(log.find(std::string("cdal_init failed (cdal.dll ") + cdal_library_version() + ", pid ") != std::string::npos);
    CHECK(!std::filesystem::exists(dir / "session.json"));
    std::filesystem::remove_all(dir, ec);
}

static int dup_child(const std::filesystem::path& fixture) {
    wchar_t exe[MAX_PATH];
    const DWORD n = ::GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (!n || n >= MAX_PATH) return 2;
    const auto exe_dir = std::filesystem::path(std::wstring(exe, n)).parent_path();

    HMODULE start_a = ::LoadLibraryW((exe_dir / "cdal_dup_a" / "StartupDup.asi").c_str());
    HMODULE start_b = ::LoadLibraryW((exe_dir / "cdal_dup_b" / "StartupDup.asi").c_str());
    if (!start_a || !start_b) return 3;

    static std::vector<std::uint8_t> img;
    std::ifstream f(fixture / "fixture.exe", std::ios::binary);
    img.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    const std::filesystem::path dir = fixture / "dup";
    const std::string dir_utf8 = dir.string();
    cdal_init_options io{};
    io.struct_size = sizeof io;
    io.directory_utf8 = dir_utf8.c_str();
    io.module_base = img.data();
    io.module_size = img.size();
    io.allow_scan = 1;
    if (cdal_reinit(&io) != CDAL_OK) return 4;

    HMODULE late_a = ::LoadLibraryW((exe_dir / "cdal_dup_a" / "LateDup.asi").c_str());
    HMODULE late_b = ::LoadLibraryW((exe_dir / "cdal_dup_b" / "LateDup.asi").c_str());
    if (!late_a || !late_b) return 5;

    bool logged = false;
    bool flushed = false;
    for (int i = 0; i < 80 && !(logged && flushed); ++i) {
        ::Sleep(50);
        logged = read_text(dir / "hooks.log").find("warning: duplicate module LateDup.asi") != std::string::npos;
        flushed = read_text(dir / "session.json").find("\"LateDup.asi\"") != std::string::npos;
    }
    if (!logged || !flushed) return 6;

    volatile int* bad = nullptr;
    *bad = 1;
    return 0;
}

static void test_duplicate_modules(const std::filesystem::path& fixture) {
    namespace fs = std::filesystem;
    wchar_t exe[MAX_PATH];
    const DWORD n = ::GetModuleFileNameW(nullptr, exe, MAX_PATH);
    CHECK(n && n < MAX_PATH);
    if (!n || n >= MAX_PATH) return;
    const fs::path exe_dir = fs::path(std::wstring(exe, n)).parent_path();
    const fs::path helper = exe_dir / "cdal_exit_helper.dll";
    CHECK(fs::exists(helper));
    if (!fs::exists(helper)) return;

    const fs::path sub_a = exe_dir / "cdal_dup_a";
    const fs::path sub_b = exe_dir / "cdal_dup_b";
    const fs::path dir = fixture / "dup";
    std::error_code ec;
    fs::remove_all(sub_a, ec);
    fs::remove_all(sub_b, ec);
    fs::remove_all(dir, ec);
    fs::create_directories(sub_a);
    fs::create_directories(sub_b);
    fs::create_directories(dir);
    for (const auto& de : fs::directory_iterator(fixture / "exact"))
        if (de.path().extension() == ".cdal") fs::copy_file(de.path(), dir / de.path().filename());
    fs::copy_file(helper, sub_a / "StartupDup.asi");
    fs::copy_file(helper, sub_b / "StartupDup.asi");
    fs::copy_file(helper, sub_a / "LateDup.asi");
    fs::copy_file(helper, sub_b / "LateDup.asi");

    CHECK(run_child(L"--dup-child", fixture) == static_cast<DWORD>(EXCEPTION_ACCESS_VIOLATION));

    auto count = [](const std::string& text, const char* what) {
        int c = 0;
        for (auto at = text.find(what); at != std::string::npos; at = text.find(what, at + 1)) ++c;
        return c;
    };
    const std::string log = read_text(dir / "hooks.log");
    CHECK(count(log, "warning: duplicate module StartupDup.asi loaded from cdal_dup_a and cdal_dup_b") == 1);
    CHECK(count(log, "warning: duplicate module LateDup.asi loaded from cdal_dup_a and cdal_dup_b") == 1);

    const std::string json = read_text(dir / "session.json");
    CHECK(json.find("\"duplicates\": [") != std::string::npos);
    CHECK(json.find("{\"file\": \"StartupDup.asi\", \"locations\": [\"cdal_dup_a\", \"cdal_dup_b\"]}") !=
          std::string::npos);
    CHECK(json.find("{\"file\": \"LateDup.asi\", \"locations\": [\"cdal_dup_a\", \"cdal_dup_b\"]}") !=
          std::string::npos);
    CHECK(json.find(":\\\\") == std::string::npos && json.find(":/") == std::string::npos);

    std::string note;
    for (const auto& de : fs::directory_iterator(dir))
        if (de.path().filename().string().rfind("crash-", 0) == 0) note = read_text(de.path());
    CHECK(!note.empty());
    CHECK(note.find("Duplicate loaded modules (remove one copy so its hooks do not run twice):") != std::string::npos);
    CHECK(note.find("  StartupDup.asi: loaded from cdal_dup_a and cdal_dup_b") != std::string::npos);
    CHECK(note.find("  LateDup.asi: loaded from cdal_dup_a and cdal_dup_b") != std::string::npos);
    CHECK(note.find(":\\") == std::string::npos && note.find(":/") == std::string::npos);
    if (g_failures) std::fprintf(stderr, "dup hooks.log:\n%s\ndup session.json:\n%s\n", log.c_str(), json.c_str());

    fs::remove_all(sub_a, ec);
    fs::remove_all(sub_b, ec);
    fs::remove_all(dir, ec);
}
#endif

#ifdef _WIN32
extern "C" NOINLINE int target_retaddr_callee(int a, int b) { TARGET_BODY(a * 10 + b); }

static cdal::hooks::FunctionHook<int (*)(int, int)> g_retaddr_mod_hook;
static cdal::hooks::FunctionHook<int (*)(int, int)> g_retaddr_obs_hook;
static std::uintptr_t g_retaddr_mod_saw = 0;
static std::uintptr_t g_retaddr_mid_saw = 0;
static int g_retaddr_obs_calls = 0;
static int g_retaddr_mid_a = 0;
static int g_retaddr_mid_b = 0;

static int retaddr_mod_detour(int a, int b) {
    g_retaddr_mod_saw = reinterpret_cast<std::uintptr_t>(_ReturnAddress());
    return g_retaddr_mod_hook.original()(a, b);
}

static int retaddr_obs_detour(int a, int b) {
    ++g_retaddr_obs_calls;
    return g_retaddr_obs_hook.original()(a, b);
}

// PF-167: An observer that binds callers via a MidHook at callee entry (matching *(uintptr_t*)ctx.rsp)
// and observes results via a lower-priority FunctionHook (-1000) leaves the indirect call site untouched
// and preserves _ReturnAddress() for default priority-0 detours regardless of hook install order.
static void test_entry_mid_and_low_priority_observer_preserve_return_address() {
    auto* page = static_cast<std::uint8_t*>(
        ::VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    CHECK(page != nullptr);
    if (!page) return;
    // +0x00: sub rsp, 0x28 (48 83 EC 28)
    // +0x04: call qword ptr [rip + 0x16] (FF 15 16 00 00 00) -> reads slot at +0x20, pushes +0x0A
    // +0x0A: add rsp, 0x28 (48 83 C4 28)
    // +0x0E: ret (C3)
    // +0x20: 8-byte function pointer to target_retaddr_callee
    const std::uint8_t stub[] = {
        0x48, 0x83, 0xEC, 0x28,
        0xFF, 0x15, 0x16, 0x00, 0x00, 0x00,
        0x48, 0x83, 0xC4, 0x28,
        0xC3,
    };
    std::memcpy(page, stub, sizeof stub);
    const auto callee = reinterpret_cast<std::uintptr_t>(&target_retaddr_callee);
    std::memcpy(page + 0x20, &callee, sizeof callee);
    ::FlushInstructionCache(::GetCurrentProcess(), page, 0x1000);

    const auto call_site = reinterpret_cast<std::uintptr_t>(page + 4);
    const auto expected_return = call_site + 6;
    const auto invoke = reinterpret_cast<int (*)(int, int)>(page);

    for (int order = 0; order < 2; ++order) {
        g_retaddr_mod_saw = 0;
        g_retaddr_mid_saw = 0;
        g_retaddr_obs_calls = 0;
        g_retaddr_mid_a = 0;
        g_retaddr_mid_b = 0;
        std::string err;
        cdal::hooks::MidHook entry_mid;
        auto install_mod = [&] {
            return g_retaddr_mod_hook.install_at(callee, &retaddr_mod_detour, {"Mod", 0}, &err);
        };
        auto install_obs = [&] {
            if (!g_retaddr_obs_hook.install_at(callee, &retaddr_obs_detour, {"Observer", -1000}, &err)) return false;
            entry_mid = cdal::hooks::MidHook::create_at(callee, [](cdal_context& c) {
                g_retaddr_mid_saw = *reinterpret_cast<const std::uintptr_t*>(c.rsp);
                g_retaddr_mid_a = static_cast<int>(c.rcx);
                g_retaddr_mid_b = static_cast<int>(c.rdx);
            }, {"Observer", 0}, &err);
            return static_cast<bool>(entry_mid);
        };
        if (order == 0) {
            CHECK(install_mod());
            CHECK(install_obs());
        } else {
            CHECK(install_obs());
            CHECK(install_mod());
        }
        CHECK(invoke(11, 22) == 132);
        CHECK(std::memcmp(page + 4, stub + 4, 6) == 0);
        CHECK(g_retaddr_mid_saw == expected_return);
        CHECK(g_retaddr_mid_a == 11 && g_retaddr_mid_b == 22);
        CHECK(g_retaddr_mod_saw == expected_return);
        CHECK(g_retaddr_obs_calls == 1);
        entry_mid.reset();
        g_retaddr_obs_hook.reset();
        g_retaddr_mod_hook.reset();
    }
    ::VirtualFree(page, 0, MEM_RELEASE);
}
#endif

int main(int argc, char** argv) {
#if defined(_WIN32) && defined(_MSC_VER)
    if (argc > 2 && std::strcmp(argv[1], "--crash-child") == 0) return crash_child(argv[2], false);
    if (argc > 2 && std::strcmp(argv[1], "--crash-child-mid") == 0) return crash_child(argv[2], true);
    if (argc > 2 && std::strcmp(argv[1], "--system-hook-child") == 0) return system_hook_child(argv[2]);
    if (argc > 2 && std::strcmp(argv[1], "--session-child") == 0) return session_child(argv[2]);
    if (argc > 2 && std::strcmp(argv[1], "--retry-child") == 0) return retry_child(argv[2]);
    if (argc > 2 && std::strcmp(argv[1], "--init-fail-child") == 0) return init_fail_child(argv[2]);
    if (argc > 2 && std::strcmp(argv[1], "--dup-child") == 0) return dup_child(argv[2]);
    if (argc > 3 && std::strcmp(argv[1], "--hang-child") == 0) return hang_child(argv[2], argv[3]);
    if (argc > 3 && std::strcmp(argv[1], "--frame-hang-child") == 0) return frame_hang_child(argv[2], argv[3]);
    if (argc > 2 && std::strncmp(argv[1], "--exit-child-", 13) == 0) return exit_child(argv[2], argv[1] + 13);
    if (argc > 2 && std::strncmp(argv[1], "--history-child-", 16) == 0) return history_child(argv[2], argv[1] + 16);
#endif
    test_function_chain();
    test_mid_chain();
    test_patches_and_conflicts();
    test_mixed_kinds();
    test_read_original();
    test_conversion_from_a_callback();
    test_stale_original_skips_removed_hooks();
    test_mid_unhook_during_dispatch();
    test_branches_inside_the_moved_bytes();
    test_concurrent_impl(std::make_integer_sequence<int, 8>{});
    test_foreign_detection();
#ifdef _WIN32
    test_windows_forwarding_not_foreign();
    test_entry_mid_and_low_priority_observer_preserve_return_address();
#endif
    test_original_published_first();
    if (argc > 1) test_ids_and_listing(argv[1]);
    if (argc > 1) test_scan_sees_through_hooks(argv[1]);
    if (argc > 1) test_reinit_during_lookups(argv[1]);
#ifdef _WIN32
    if (argc > 1) {
        test_insert_arg_adapters(argv[1]);
        test_code_adapters(argv[1]);
        test_more_function_adapters(argv[1]);
    }
#endif
#if defined(_WIN32) && defined(_MSC_VER)
    test_system_function_hooks();
    if (argc > 1) test_session(argv[1]);
    if (argc > 1) test_hang_notes(argv[1]);
    if (argc > 1) test_frame_signal_hang_notes(argv[1]);
    if (argc > 1) test_exit_notes(argv[1]);
    if (argc > 1) test_run_history(argv[1]);
    if (argc > 1) test_crash_note(argv[1], false);
    if (argc > 1) test_crash_note(argv[1], true);
    if (argc > 1) test_session_write_retry(argv[1]);
    if (argc > 1) test_init_failure_logged(argv[1]);
    if (argc > 1) test_duplicate_modules(argv[1]);
#endif
    if (g_failures) std::fprintf(stderr, "%d check(s) failed\n", g_failures);
    else std::puts("all hook tests passed");
    return g_failures ? 1 : 0;
}
