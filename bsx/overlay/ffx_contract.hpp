// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cdal/hooks.h>
#include <cdal/ids.h>
#include "frame_generation.hpp"
// The pinned upstream API unconditionally marks its function declarations as
// dllexport. We use types only, without exporting or linking any FFX functions.
// Leave the downloaded headers intact and remove that decoration in this include.
#pragma push_macro("__declspec")
#define __declspec(x)
#include <ffx_framegeneration.h>
#pragma pop_macro("__declspec")

namespace bsx::overlay {
inline const char* frame_generation_site(bool matched, uintptr_t& site, unsigned char (&instruction)[6],
    decltype(&cdal_build_supports) supports, decltype(&cdal_address) address,
    decltype(&cdal_read_original) original) {
    if (!matched || !supports(CDAL_ID_FrameGeneration_Configure_Call, 0)) return "configure layout is not checked";
    site = address(CDAL_ID_FrameGeneration_Configure_Call);
    if (original(site, instruction, sizeof instruction, nullptr) != CDAL_OK ||
        instruction[0] != 0xff || instruction[1] != 0x15) return "ID 76 is not the checked indirect call";
    return nullptr;
}
using FgDesc = ffxConfigureDescFrameGeneration;
static_assert(sizeof(FgDesc) == 144 && sizeof(ffxConfigureDescHeader) == 16);
static_assert(offsetof(FgDesc, presentCallback) == 0x18);
static_assert(offsetof(FgDesc, frameGenerationCallbackUserContext) == 0x30);
static_assert(offsetof(FgDesc, frameGenerationEnabled) == 0x38);
static_assert(offsetof(FgDesc, flags) == 0x70);
static_assert(offsetof(FgDesc, frameID) == 0x88);

struct ConfigureObservation { uintptr_t context = 0; bool enabled = false; };
// Size comes from the six checked game constructors, not a size/version member
// in the FFX header (there is none). Reading does not authorize a descriptor edit.
template<class Read> bool read_configure(uintptr_t context, const void* descriptor,
        ConfigureObservation& out, Read read) {
    ffxConfigureDescHeader header{};
    if (!context || !descriptor || !read(descriptor, &header, sizeof header) ||
        header.type != FFX_API_CONFIGURE_DESC_TYPE_FRAMEGENERATION || header.pNext) return false;
    unsigned char bytes[sizeof(FgDesc)]{};
    if (!read(descriptor, bytes, sizeof bytes)) return false;
    uintptr_t callback_context = 0;
    std::memcpy(&callback_context, bytes + offsetof(FgDesc, frameGenerationCallbackUserContext), sizeof callback_context);
    const auto enabled = bytes[offsetof(FgDesc, frameGenerationEnabled)];
    if (callback_context != context || enabled > 1) return false;
    out = {context, enabled != 0}; return true;
}
template<class Read> bool bind_configure_call(FrameGeneration& fg, uintptr_t expected_return,
        uintptr_t rsp, uintptr_t context, const void* descriptor, Read read) {
    uintptr_t return_address = 0;
    if (!expected_return || !rsp ||
        !read(reinterpret_cast<const void*>(rsp), &return_address, sizeof return_address) ||
        return_address != expected_return) return false;
    ConfigureObservation observation;
    if (!read_configure(context, descriptor, observation, read)) return false;
    fg.bind(observation.context);
    return true;
}
template<class Next, class Read> ffxReturnCode_t observe_configure(FrameGeneration& fg,
        ffxContext* context, const ffxConfigureDescHeader* desc, Next next, Read read) {
    ConfigureObservation observation;
    const bool ours = fg.accepts(reinterpret_cast<uintptr_t>(context));
    const bool valid = ours && read_configure(reinterpret_cast<uintptr_t>(context), desc, observation, read);
    const auto result = next(context, desc);
    if (valid) fg.configured(observation.context, observation.enabled, result == FFX_API_RETURN_OK);
    else if (ours) ++fg.rejected;
    return result;
}
}
