// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "overlay.hpp"
#include "ffx_contract.hpp"
#include "presentation.hpp"
#include <iostream>
#include <stdexcept>
using namespace bsx::overlay;
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while (false)
static bool stored = true, valid_shape = true;
static int supports(uint32_t id, int) { return stored && id == CDAL_ID_FrameGeneration_Configure_Call; }
static uintptr_t address(uint32_t) { return 0x1000; }
static cdal_result original(uintptr_t, void* to, size_t n, uint32_t*) {
    const unsigned char code[]{0xff,0x15,0x12,0,0,0};
    std::memcpy(to,code,n); if(!valid_shape) static_cast<unsigned char*>(to)[0]=0x90;
    return CDAL_OK;
}
int main() {
    try {
        uintptr_t site = 0; unsigned char instruction[6]{};
        // A matched future build is accepted using stored IDs and bytes, with no name test.
        CHECK(!frame_generation_site(true,site,instruction,supports,address,original) && site == 0x1000);
        CHECK(frame_generation_site(false,site,instruction,supports,address,original));
        stored=false; CHECK(frame_generation_site(true,site,instruction,supports,address,original)); stored=true;
        valid_shape=false; CHECK(frame_generation_site(true,site,instruction,supports,address,original)); valid_shape=true;
        FrameGeneration fg;
        CHECK(fg.enabled() == FgState::unknown && std::strcmp(fg.path(), "standalone") == 0);
        CHECK(frame_generation_provider([](const wchar_t*) { return true; }));
        CHECK(fg.enabled() == FgState::unknown); // loaded DLLs cannot change state/path
        ffxContext context = nullptr, other = nullptr;
        const auto key = reinterpret_cast<uintptr_t>(&context);
        FgDesc desc{}; desc.header.type = FFX_API_CONFIGURE_DESC_TYPE_FRAMEGENERATION;
        desc.frameGenerationCallbackUserContext = &context;
        desc.frameGenerationEnabled = true;
        const auto read = [&](const void* from, void* to, size_t size) {
            if (from != &desc || size > sizeof desc) return false;
            std::memcpy(to, from, size); return true;
        };
        unsigned forwarded = 0; bool rewrite = false, downstream_enabled = false;
        ffxReturnCode_t result = FFX_API_RETURN_OK;
        const auto next = [&](ffxContext* c, const ffxConfigureDescHeader* d) {
            CHECK(c == &context || c == &other); CHECK(d == &desc.header);
            ++forwarded;
            auto copy = desc; // models another mod substituting a disabled copy
            if (rewrite) copy.frameGenerationEnabled = false;
            downstream_enabled = copy.frameGenerationEnabled;
            return result;
        };
        CHECK(observe_configure(fg, &context, &desc.header, next, read) == result);
        CHECK(forwarded == 1 && fg.enabled() == FgState::unknown); // unbound context
        const uintptr_t expected_return = site + 6;
        uintptr_t stack_ret = expected_return + 4;
        const auto stack_read = [&](const void* from, void* to, size_t size) {
            if (from == &stack_ret && size == sizeof stack_ret) {
                std::memcpy(to, from, size); return true;
            }
            return read(from, to, size);
        };
        CHECK(!bind_configure_call(fg, expected_return, 0, key, &desc, stack_read));
        CHECK(!bind_configure_call(fg, expected_return, reinterpret_cast<uintptr_t>(&stack_ret), key, &desc, stack_read));
        CHECK(!fg.accepts(key));
        stack_ret = expected_return;
        desc.header.type = 123;
        CHECK(!bind_configure_call(fg, expected_return, reinterpret_cast<uintptr_t>(&stack_ret), key, &desc, stack_read));
        CHECK(!fg.accepts(key));
        desc.header.type = FFX_API_CONFIGURE_DESC_TYPE_FRAMEGENERATION;
        CHECK(bind_configure_call(fg, expected_return, reinterpret_cast<uintptr_t>(&stack_ret), key, &desc, stack_read));
        CHECK(fg.accepts(key));
        ConfigureObservation observation;
        CHECK(read_configure(key, &desc, observation, read));
        observe_configure(fg, &other, &desc.header, next, read);
        CHECK(fg.calls == 0 && fg.enabled() == FgState::unknown);
        observe_configure(fg, &context, &desc.header, next, read);
        CHECK(fg.calls == 1 && fg.enabled() == FgState::on);
        CHECK(std::strcmp(fg.path(), "standalone-warning") == 0);
        desc.frameGenerationEnabled = false; result = FFX_API_RETURN_ERROR;
        CHECK(observe_configure(fg, &context, &desc.header, next, read) == result);
        CHECK(fg.enabled() == FgState::on && fg.failures == 1); // failed disable preserves state
        result = FFX_API_RETURN_OK;
        observe_configure(fg, &context, &desc.header, next, read);
        CHECK(fg.enabled() == FgState::off && std::strcmp(fg.path(), "standalone") == 0);
        desc.header.type = 123;
        observe_configure(fg, &context, &desc.header, next, read);
        CHECK(fg.rejected == 1 && fg.enabled() == FgState::off);
        desc.header.type = FFX_API_CONFIGURE_DESC_TYPE_FRAMEGENERATION;
        desc.header.pNext = &desc.header;
        CHECK(!read_configure(key, &desc, observation, read)); desc.header.pNext = nullptr;
        reinterpret_cast<unsigned char*>(&desc)[offsetof(FgDesc, frameGenerationEnabled)] = 2;
        CHECK(!read_configure(key, &desc, observation, read)); desc.frameGenerationEnabled = true;
        CHECK(!read_configure(key, &desc, observation, [](const void*, void*, size_t) { return false; }));
        CHECK(!read_configure(key, &desc, observation, [&](const void* p, void* out, size_t n) {
            return n <= sizeof(ffxConfigureDescHeader) && read(p, out, n);
        })); // truncated/unreadable full layout
        rewrite = true;
        const auto before = desc;
        observe_configure(fg, &context, &desc.header, next, read);
        CHECK(!downstream_enabled && fg.request() == FgState::on);
        CHECK(std::strcmp(fg.source(), "configure-request") == 0);
        CHECK(std::memcmp(&before, &desc, sizeof desc) == 0); // no callback/resource/flag writes
        CHECK(forwarded == 7);

        fg.configured(key, false, true);
        PresentationRate rate;
        rate.present(0, fg);
        for (uint64_t frame = 1; frame <= 32; ++frame) {
            rate.present(frame, fg, false); // nested, test, failed or a foreign chain
            rate.present(frame, fg);
        }
        CHECK(rate.sample_presents == 32 && rate.sample_frames == 32 && fg.enabled() == FgState::off);
        // Single extra outer present across 32 frames (async pacing jitter) must not trip framegen warning.
        rate.present(33, fg);
        for (uint64_t frame = 33; frame <= 64; ++frame) rate.present(frame, fg);
        CHECK(rate.sample_presents == 33 && rate.sample_frames == 32 && fg.enabled() == FgState::off);
        for (uint64_t frame = 65; frame <= 96; ++frame) { rate.present(frame, fg); rate.present(frame, fg); }
        CHECK(fg.enabled() == FgState::on && fg.request() == FgState::off);
        CHECK(std::strcmp(fg.source(), "present-rate") == 0);
        // Drop the extra boundary present; a fresh known context resets stale rate evidence.
        fg.bind(reinterpret_cast<uintptr_t>(&other)); CHECK(fg.enabled() == FgState::unknown);
        rate.present(96, fg);
        for (uint64_t frame = 97; frame <= 128; ++frame) rate.present(frame, fg);
        CHECK(fg.enabled() == FgState::unknown && rate.sample_presents == 32);
        // No game FRAME denominator: do not infer FG from Present alone.
        PresentationRate no_frames; FrameGeneration unknown;
        for (int i = 0; i != 100; ++i) no_frames.present(0, unknown);
        CHECK(unknown.enabled() == FgState::unknown && no_frames.sample_frames == 0);
        // A 2:1 rate also works without an FFX observer (DLSS/XeSS/unknown build).
        PresentationRate other_provider;
        other_provider.present(0, unknown);
        for (uint64_t frame = 1; frame <= 32; ++frame) { other_provider.present(frame, unknown); other_provider.present(frame, unknown); }
        CHECK(unknown.enabled() == FgState::on && unknown.request() == FgState::unknown);
        CHECK(std::strcmp(unknown.path(), "standalone-warning") == 0);

        App a; a.framegen.bind(key); a.framegen.configured(key, true, true); record_ui(a);
        const auto has_warning = [&] {
            for (const auto& command : a.ui_commands) if (command.label == fg_warning) return true;
            return false;
        };
        CHECK(has_warning()); a.framegen.configured(key, false, true); record_ui(a); CHECK(!has_warning());
        std::cout << "PASS framegen: forwarding/layout guards, on/off/failure, downstream rewrite, per-chain rate, fallback UI\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
