#pragma once
// 单行紧凑 (ui_command_mode == 3): the address row is gone.
//
// The row the address bar used to own now carries, left to right, the four
// navigation buttons, the command row (New / pins / Sort / Filter / Group /
// layout / More) and a 32-DIP search icon at the right end. Every pane's own
// header draws the path, so nothing repeats it.
//
// This file owns the only geometry the command-row layout function cannot
// express by itself: where the navigation buttons sit and how much room the
// search icon takes from the right.
#include "toolbar_layout.h"
#include <array>

namespace pulse::ui {

struct SingleRowMetrics {
    std::array<D2D1_RECT_F, 4> navigation{};  // back / forward / up / refresh
    D2D1_RECT_F search{};                      // the icon slot at the right end
    float indent = 0.0f;                       // row left edge -> first command
    float right_reserve = 0.0f;                // row right edge inward: icon + gap
};

// `top` is the toolbar band's top (the title bar's height). The row is 44 DIP
// tall, so the 32-DIP buttons sit at top+6 and the search icon matches them.
inline SingleRowMetrics MakeSingleRowMetrics(float width, float left, float top, float margin,
                                             float scale, bool can_forward) {
    SingleRowMetrics out;
    const float available = (width - left) / scale;   // DIP, as the tier tests want
    const float step = NavigationStep(width - left, scale);   // px, as the helper wants
    float x = left + margin;
    for (int i = 0; i < 4; ++i) {
        // A disabled 前进 gives its slot back on a narrow window, as the
        // address row always did.
        if (i == 1 && !can_forward && available < 600) continue;
        out.navigation[static_cast<size_t>(i)] =
            D2D1::RectF(x, top + 6 * scale, x + step - 4 * scale, top + 38 * scale);
        x += step;
    }
    out.indent = (x - (left + margin)) + 4 * scale;
    // 6 DIP between the More button and the icon, both 32 DIP wide.
    out.right_reserve = 38 * scale;
    out.search = D2D1::RectF(width - margin - 32 * scale, top + 6 * scale,
                             width - margin, top + 38 * scale);
    return out;
}

// An open search field takes the row's right end, from the last navigation
// button to the right margin, and the command cluster steps aside for as long
// as it is open. On one row there is nowhere else to put a 200+ DIP field:
// drawing it over the commands (or under them) is what made the icons and the
// input overlap, so the commands come back the moment the field closes.
inline void TakeOverSingleRowForSearch(ToolbarLayout& row, float width, float margin) {
    if (row.create.right <= row.create.left) return;   // no command row to give up
    const D2D1_RECT_F field = D2D1::RectF(row.create.left, row.create.top,
                                          width - margin, row.create.bottom);
    if (field.right <= field.left) return;
    row.search = field;
    row.create = D2D1_RECT_F{};
    row.sort = D2D1_RECT_F{};
    row.filter = D2D1_RECT_F{};
    row.group = D2D1_RECT_F{};
    row.overflow = D2D1_RECT_F{};
    row.commands.fill(D2D1_RECT_F{});
    row.pins.fill(D2D1_RECT_F{});
    row.pin_label = D2D1_RECT_F{};
    row.pin_dividers = 0;
}

} // namespace pulse::ui
