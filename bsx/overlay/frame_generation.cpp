// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "overlay.hpp"
#include "ffx_contract.hpp"
#include <cdal/cdal.h>
#include <cdal/ids.hpp>
#include <cdal/hooks.hpp>
#include <cstdio>

namespace bsx::overlay {
namespace {
// The module and hook objects live for the process, just like the DXGI hooks.
struct Observer {
    App& a;
    uintptr_t expected_return = 0;
    cdal::hooks::FunctionHook<PfnFfxConfigure> configure;
    cdal::hooks::MidHook callsite;
};
Observer* observer = nullptr;
bool read(const void* from, void* to, size_t size) noexcept {
    __try { std::memcpy(to, from, size); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
ffxReturnCode_t configure(ffxContext* context, const ffxConfigureDescHeader* desc) {
    auto& o = *observer;
    // Forward every argument exactly once, including foreign/unknown descriptors.
    // Do not catch faults in the rest of the chain or retain caller-owned pointers.
    return observe_configure(o.a.framegen, context, desc, o.configure.original(), read);
}
}
void start_frame_generation(App& a) {
    if (a.off || (!a.startup.pending() && !a.startup.ready())) return;
    const auto fallback = [&](const std::string& reason) {
        a.log(("Overlay framegen observer unavailable: " + reason + "; normal rendering/present-rate fallback remains enabled.").c_str());
    };
    // Require the callsite as its own optional feature. Never gate the renderer
    // on this requirement, on a loaded provider, or on a scanned unknown build.
    const uint32_t ids[] = {cdal::ids::FrameGeneration::Configure_Call};
    char missing[512]{};
    if (cdal_require(ids, 1, missing, sizeof missing) != CDAL_OK) {
        fallback(std::string(cdal_build_name()) + ": " + missing); return;
    }
    if (a.off || (!a.startup.pending() && !a.startup.ready())) return;
    const std::string build = cdal_build_name();
    uintptr_t site = 0;
    unsigned char instruction[6]{};
    if (const auto* reason = frame_generation_site(cdal_build_matched() != 0, site, instruction,
            cdal_build_supports, cdal_address, cdal_read_original)) {
        fallback(build + ": " + reason); return;
    }
    int32_t displacement = 0; std::memcpy(&displacement, instruction + 2, sizeof displacement);
    uintptr_t target = 0;
    if (!read(reinterpret_cast<const void*>(site + 6 + displacement), &target, sizeof target) || !target) {
        fallback(build + ": configure import is unreadable"); return;
    }
    observer = new Observer{a, site + 6};
    // Observe ffxConfigure at entry (MidHook on the callee, matching ID 76 + 6 on the stack)
    // and behind default priority-0 detours (priority -1000). Never place a MidHook on ID 76
    // itself: relocating that call instruction changes _ReturnAddress() for callee hooks (PF-167).
    const cdal::hooks::Options configure_owner{"BSX.Overlay", -1000};
    const cdal::hooks::Options mid_owner{"BSX.Overlay", 0};
    std::string error;
    if (a.off || (!a.startup.pending() && !a.startup.ready())) return;
    if (!observer->configure.install_at(target, configure, configure_owner, &error)) { fallback(error); return; }
    if (a.off || (!a.startup.pending() && !a.startup.ready())) return; // keep the installed call-through pinned
    observer->callsite = cdal::hooks::MidHook::create_at(target, [](cdal_context& c) {
        bind_configure_call(observer->a.framegen, observer->expected_return, c.rsp, c.rcx,
                            reinterpret_cast<const void*>(c.rdx), read);
    }, mid_owner, &error);
    if (!observer->callsite) { fallback(error); return; }
    char line[384]{};
    std::snprintf(line, sizeof line,
        "Overlay framegen observer: build=%s ID76=%p ffxConfigure=%p owner=BSX.Overlay priority=-1000 (entry mid priority=0); request observation only (downstream rewrites possible).",
        build.c_str(), reinterpret_cast<void*>(site), reinterpret_cast<void*>(target));
    a.log(line);
    a.log("Overlay framegen composition: provider version/default UI composition and presentation-queue lifetime unverified; configure descriptors remain unchanged; path=standalone (warning when on).");
}
}
