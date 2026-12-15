// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include "host.hpp"
#include <cmath>
#include <cstring>
#include <initializer_list>
#include <vector>

namespace bsx::lua::action_reader {

// Instruction witnesses only. Start at the stored ConditionData_ActionFrameTag ID,
// then follow the two direct calls, without scanning or invoking either helper.
using Bytes = std::vector<uint8_t>;
inline bool matches(const Bytes& b, size_t at, std::initializer_list<uint8_t> expected) {
    return at <= b.size() && expected.size() <= b.size() - at &&
           std::memcmp(b.data() + at, expected.begin(), expected.size()) == 0;
}
inline std::uintptr_t direct_call(std::uintptr_t base, const Bytes& b, size_t at) {
    if (!matches(b, at, {0xe8}) || b.size() - at < 5) return 0;
    int32_t displacement = 0;
    std::memcpy(&displacement, b.data() + at + 1, sizeof displacement);
    return base + at + 5 + static_cast<std::intptr_t>(displacement);
}

template<class Read>
bool verify(std::uintptr_t condition, std::uintptr_t components, std::uintptr_t control, Read read) {
    if (!condition || !components || !control || components > 0x7f || control > 0x7f) return false;
    const auto a = read(condition, 0xe5);
    if (!matches(a, 0x89, {0x48,0x8b,0x43,uint8_t(components),0x48,0x8b,0x40,uint8_t(control)}) ||
        !matches(a, 0x9d, {0x48,0x8b,0x88,0x88,0,0,0,0xc5,0xf8,0x10,0x41,0x20}) ||
        !matches(a, 0xba, {0x48,0x8b,0x80,0x90,0,0,0,0xc5,0xf8,0x10,0x40,0x20}) ||
        !matches(a, 0xd7, {0x48,0x83,0xc1,0x18,0x4c,0x8d,0x44,0x24,0x20})) return false;
    const auto test = direct_call(condition, a, 0xe0);
    if (!test) return false;
    const auto b = read(test, 0x76);
    if (!matches(b, 0x43, {0x48,0x8b,1,0x48,0x8b,0x50,0x28,0x48,0x83,0xc2,0x70}) ||
        !matches(b, 0x70, {0x48,0x8b,8,0x38,0x59,8})) return false;
    const auto gather = direct_call(test, b, 0x58);
    if (!gather) return false;
    const auto c = read(gather, 0x102);
    return matches(c, 0x0b, {0x4c,0x8b,0x11,0x44,0x0f,0xb7,0x32,0x0f,0xb6,0x6a,2}) &&
           matches(c, 0x1c, {0x4d,3,0x72,0x38}) && matches(c, 0x3a, {0x49,0x8b,0x42,0x28}) &&
           matches(c, 0x4a, {0xc5,0xfa,0x10,0x50,4}) && matches(c, 0xad, {0xc4,0xc1,0x7a,0x10,0x40,4}) &&
           matches(c, 0xe3, {0x48,0x8d,0x0c,0x40,0xc4,0xc1,0x7a,0x10,4,0x8e}) &&
           matches(c, 0xfd, {0xc5,0xfa,0x10,0x46,4});
}

using Span = ActionWindow;
static_assert(sizeof(Span) == 12);
inline bool attack_tag(uint8_t tag) noexcept {
    return tag == 0x0c || tag == 0x0d || tag == 0x13 || tag == 0x14;
}
inline bool cancel_tag(uint8_t tag) noexcept {
    return tag == 0x0a || tag == 0x0c || tag == 0x0d || tag == 0x0f || tag == 0x10;
}

// Called inside the controlled actor read scope. Only copied values leave it.
template<class Read>
bool sample(std::uintptr_t ctrl, uint8_t index, ActionSample& out, Read read) noexcept {
    if (!ctrl || index > 1) return false;
    const auto slot = ctrl + 0x88 + sizeof(std::uintptr_t) * index;
    std::uintptr_t layer = 0, instance = 0, desc = 0, blob = 0, check = 0;
    uint16_t offset = 0;
    uint8_t count = 0;
    float t = 0, duration = 0;
    if (!read(slot, layer) || !layer || !read(layer + 0x18, instance) || !instance ||
        !read(instance + 0x28, desc) || !desc || !read(layer + 0x24, t) ||
        !read(desc + 4, duration) || !(duration > 0 && duration < 60 && t >= 0 && t <= duration) ||
        !read(desc + 0x70, offset) || !read(desc + 0x72, count) || count > out.windows.size() ||
        (count && (!read(instance + 0x38, blob) || !blob))) return false;
    bool attack = false, window = false;
    for (unsigned i = 0; i < count; ++i) {
        auto& span = out.windows[i];
        if (!read(blob + offset + i * sizeof(Span), span) ||
            !std::isfinite(span.start) || !std::isfinite(span.end) || span.start > span.end) return false;
        attack |= attack_tag(span.tag);
        window |= cancel_tag(span.tag) && t >= span.start && t <= span.end;
    }
    float after = 0;
    if (!read(slot, check) || check != layer || !read(layer + 0x18, check) || check != instance ||
        !read(instance + 0x28, check) || check != desc || !read(layer + 0x24, after) || after != t ||
        (count && (!read(instance + 0x38, check) || check != blob))) return false;
    out.count = count;
    out.elapsed = t;
    out.duration = duration;
    out.attack = attack;
    out.recovery = attack && window;
    return true;
}
} // namespace bsx::lua::action_reader
