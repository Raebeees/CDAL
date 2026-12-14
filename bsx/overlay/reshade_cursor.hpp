// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <imgui.h>
#include <algorithm>
#include <cmath>

namespace bsx::overlay {
// ReShade initializes MouseDrawCursor before the add-on callbacks each frame.
// Never clear another menu's cursor. Return true only if we drew our own arrow.
template <class Table>
bool draw_reshade_cursor(const Table& table, bool interactive, bool os_visible) {
    if (!interactive || os_visible) return false;
    auto& io = table.GetIO();
    if (io.MouseDrawCursor) return false;
    const auto p = io.MousePos;
    if (!(p.x >= 0 && p.y >= 0 && p.x < io.DisplaySize.x && p.y < io.DisplaySize.y)) return false;
    if (table.GetMouseCursor && table.GetMouseCursor() == ImGuiMouseCursor_None) return false;

    // Native table 19191 returns live IO. Newer ReShade adapters refresh a
    // copy on every GetIO(), so the write can disappear on a fresh read.
    io.MouseDrawCursor = true;
    if (table.GetIO().MouseDrawCursor) return false;

    if (!table.GetForegroundDrawList || !table.ImDrawList_AddConcavePolyFilled ||
        !table.ImDrawList_AddPolyline) return false;
    auto* list = table.GetForegroundDrawList(nullptr);
    if (!list) return false;
    const float scale = table.GetStyle ? table.GetStyle().MouseCursorScale : 1.0f;
    const float s = std::isfinite(scale) ? std::clamp(scale, 1.0f, 4.0f) : 1.0f;
    const auto point = [&](float x, float y) { return ImVec2(p.x + x * s, p.y + y * s); };
    const ImVec2 arrow[] = {
        p, point(15, 14), point(9, 14), point(13, 23), point(9, 25), point(5, 16), point(0, 21)
    };
    table.ImDrawList_AddConcavePolyFilled(list, arrow, IM_ARRAYSIZE(arrow), IM_COL32_WHITE);
    table.ImDrawList_AddPolyline(list, arrow, IM_ARRAYSIZE(arrow), IM_COL32_BLACK, ImDrawFlags_Closed, 1.6f * s);
    return true;
}
}
