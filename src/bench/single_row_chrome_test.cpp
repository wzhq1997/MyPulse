// 单行紧凑 (ui_command_mode == 3) 的几何回归。
//
// 这里钉住三件事，任何一件错了都会变成「按钮压在一起 / 点不到 / 命令跑到
// 搜索图标下面」的实机 bug：
//   1. 默认几何必须与改动前逐像素一致（row_offset 50、右上不预留）；
//   2. 单行几何里导航按钮、命令行、搜索图标三段互不重叠，且各段自身有序；
//   3. 窄窗禁用前进时它不占位，其余导航按钮顺次左移一个 step。
#include "../ui/single_row_chrome.h"

#include <cmath>
#include <cstdio>
#include <string>

using namespace pulse::ui;

namespace {

int g_failures = 0;

void Check(bool ok, const std::string& label) {
    std::printf("%s %s\n", ok ? "[PASS]" : "[FAIL]", label.c_str());
    if (!ok) ++g_failures;
}

bool Empty(const D2D1_RECT_F& r) { return r.right <= r.left || r.bottom <= r.top; }

bool Near(float a, float b, float eps = 0.01f) { return std::fabs(a - b) < eps; }

// Touching edges (a.right == b.left) is the normal case; only real overlap fails.
bool Overlaps(const D2D1_RECT_F& a, const D2D1_RECT_F& b) {
    return a.left < b.right - 0.01f && b.left < a.right - 0.01f &&
           a.top < b.bottom - 0.01f && b.top < a.bottom - 0.01f;
}

struct Case {
    float scale = 1.0f;
    float dip = 1000.0f;
    float left = 0.0f;      // sidebar width, px
    bool can_forward = true;
};

// One full row for a case, exactly as MainRenderer builds it.
ToolbarLayout RowOf(const Case& c, int pin_count, float selection_span, bool* ok) {
    const float width = c.dip * c.scale;
    const float top = 32.0f * c.scale;
    const float margin = 10.0f * c.scale;
    const SingleRowMetrics m = MakeSingleRowMetrics(width, c.left, top, margin, c.scale, c.can_forward);
    ToolbarRowGeometry geo;
    geo.row_offset = 6.0f;
    geo.indent = m.indent;
    geo.right_reserve = m.right_reserve;
    auto layout = MakeToolbarLayout(width, c.scale, top, margin, 96.0f * c.scale + 28.0f * c.scale, c.left,
                                    0.0f, 0.0f, 120.0f * c.scale, 0.0f, 0.0f, pin_count, selection_span,
                                    ToolbarPinOptions{}, c.can_forward, geo);
    // Same assignments the renderer makes.
    layout.navigation = m.navigation;
    layout.search = m.search;
    layout.address = D2D1_RECT_F{};
    layout.address_text = D2D1_RECT_F{};
    if (ok) *ok = true;
    return layout;
}

std::string Tag(const Case& c, const char* what) {
    char buffer[160] = {};
    std::snprintf(buffer, sizeof(buffer), "%s: %.0f DIP x%.2f left=%.0f fwd=%d", what, c.dip, c.scale, c.left,
                  c.can_forward ? 1 : 0);
    return buffer;
}

} // namespace

int main() {
    const float top = 32.0f, margin = 10.0f;

    // 1. Legacy layouts keep the old geometry byte for byte: the command row
    //    stays at top+50 and nothing is reserved on the right.
    for (const float scale : {1.0f, 1.25f, 1.5f, 2.0f}) {
        const float width = 1200.0f * scale;
        const ToolbarLayout legacy = MakeToolbarLayout(width, scale, top * scale, margin * scale, 96 * scale, 0.0f);
        Check(Near(legacy.create.top, top * scale + 50.0f * scale) &&
                  Near(legacy.create.bottom, top * scale + 82.0f * scale),
              "default geometry still puts the command row at top+50");
        Check(Near(legacy.overflow.right, width - margin * scale),
              "default geometry reserves nothing at the right end");
    }

    // 2. Single row, every width/scale the tier logic distinguishes.
    bool stable = true, nav_ordered = true, nav_before_commands = true, search_clear = true,
         vertical_aligned = true, row_moved_up = true, search_inside = true;
    for (const Case& c : {Case{1.0f, 640.0f, 0.0f, true}, Case{1.0f, 760.0f, 0.0f, true},
                          Case{1.0f, 1000.0f, 0.0f, true}, Case{1.0f, 1400.0f, 0.0f, true},
                          Case{1.25f, 900.0f, 0.0f, true}, Case{1.5f, 800.0f, 0.0f, true},
                          Case{2.0f, 1000.0f, 0.0f, true}, Case{1.5f, 1200.0f, 220.0f, true}}) {
        const float scale = c.scale, width = c.dip * c.scale;
        const SingleRowMetrics m = MakeSingleRowMetrics(width, c.left, top * scale, margin * scale, scale,
                                                        c.can_forward);
        for (const float span : {0.0f, SelectionChipSpan(scale, 0.0f, 2)}) {
            for (const int pins : {0, 6}) {
                bool built = false;
                const ToolbarLayout l = RowOf(c, pins, span, &built);
                if (!built) { stable = false; continue; }

                // Row band: 44 DIP tall, command row 6..38, above the old top+50.
                row_moved_up &= Near(l.create.top, top * scale + 6.0f * scale) &&
                                Near(l.create.bottom, top * scale + 38.0f * scale) &&
                                l.create.top < top * scale + 50.0f * scale;
                // Left edge follows the navigation buttons exactly.
                stable &= Near(l.create.left, c.left + margin * scale + m.indent);
                // Search icon: 32 DIP square at the right margin, 6 DIP after More.
                search_inside &= Near(l.search.right, width - margin * scale) &&
                                 Near(l.search.left, width - margin * scale - 32.0f * scale) &&
                                 Near(l.overflow.right, width - margin * scale - 38.0f * scale) &&
                                 l.overflow.right <= l.search.left;
                vertical_aligned &= Near(l.search.top, l.navigation[0].top) &&
                                    Near(l.search.bottom, l.navigation[0].bottom);
                // Navigation: increasing, inside the canvas, ending before the commands.
                nav_ordered &= Near(l.navigation[0].left, c.left + margin * scale) &&
                               l.navigation[0].left >= c.left;
                for (int i = 1; i < 4; ++i) {
                    nav_ordered &= l.navigation[i].left > l.navigation[i - 1].left &&
                                   l.navigation[i].right > l.navigation[i].left;
                    nav_ordered &= l.navigation[i].right <= width;
                }
                nav_before_commands &= l.navigation[3].right <= l.create.left;
                // Nothing clickable sits under the search icon.
                if (Overlaps(l.create, l.search) || Overlaps(l.overflow, l.search)) search_clear = false;
                for (const auto& pin : l.pins)
                    if (!Empty(pin) && Overlaps(pin, l.search)) search_clear = false;
                for (const auto& view : {l.sort, l.filter, l.group})
                    if (!Empty(view) && Overlaps(view, l.search)) search_clear = false;
            }
        }
    }
    Check(row_moved_up, "single row puts the command row at top+6..38, above the old top+50");
    Check(stable, "command row starts exactly after the navigation buttons");
    Check(search_inside, "search icon is a 32-DIP slot at the right margin with a 6-DIP gap to More");
    Check(vertical_aligned, "navigation buttons and the search icon share one 32-DIP band");
    Check(nav_ordered, "navigation buttons are ordered and stay inside the window");
    Check(nav_before_commands, "no navigation button is overlapped by the command row");
    Check(search_clear, "no command, pin or view button sits under the search icon");

    // 3. A disabled 前进 gives its slot back below 600 DIP.
    {
        const SingleRowMetrics wide = MakeSingleRowMetrics(600.0f, 0.0f, top, margin, 1.0f, false);
        const SingleRowMetrics narrow = MakeSingleRowMetrics(599.0f, 0.0f, top, margin, 1.0f, false);
        Check(!Empty(wide.navigation[1]), "at 600 DIP a disabled forward button still keeps its slot");
        Check(Empty(narrow.navigation[1]), "below 600 DIP a disabled forward button takes no space");
        Check(Near(narrow.navigation[2].left, narrow.navigation[0].right + 4.0f),
              "上一级 moves into the freed slot");
        Check(narrow.indent < wide.indent, "the freed slot shortens the command row indent");
    }

    // 4. Enabled forward always keeps its slot, at any width.
    {
        bool kept = true;
        for (const float dip : {420.0f, 480.0f, 599.0f, 640.0f, 900.0f})
            kept &= !Empty(MakeSingleRowMetrics(dip, 0.0f, top, margin, 1.0f, true).navigation[1]);
        Check(kept, "an enabled forward button keeps its slot even on a narrow window");
    }

    // 5. Indent is exactly the navigation span plus a 4 DIP lead; the right
    //    reserve is exactly the icon plus its gap.
    {
        bool exact = true;
        for (const float scale : {1.0f, 1.5f, 2.0f})
            for (const float dip : {520.0f, 700.0f, 1100.0f}) {
                const float width = dip * scale;
                const SingleRowMetrics m = MakeSingleRowMetrics(width, 0.0f, top * scale, margin * scale, scale, true);
                const float step = NavigationStep(width, scale);
                exact &= Near(m.indent, 4.0f * step + 4.0f * scale) && Near(m.right_reserve, 38.0f * scale);
            }
        Check(exact, "indent and right reserve match the navigation step and the 32+6 DIP icon slot");
    }

    // 6. An open search field takes over the row's right end: it runs from the
    //    commands' old left edge to the right margin, and every command, pin
    //    and view button gives up its geometry - otherwise the field and the
    //    icon row draw (and hit) on top of each other.
    {
        bool spans_right = true, same_band = true, cleared = true, nav_clear = true;
        for (const Case& c : {Case{1.0f, 640.0f, 0.0f, true}, Case{1.0f, 1000.0f, 0.0f, true},
                              Case{1.5f, 800.0f, 0.0f, true}, Case{1.0f, 1200.0f, 220.0f, true},
                              Case{2.0f, 1000.0f, 0.0f, false}}) {
            const float scale = c.scale, width = c.dip * c.scale, m = margin * scale;
            for (const int pins : {0, 6}) {
                ToolbarLayout l = RowOf(c, pins, SelectionChipSpan(scale, 0.0f, 2), nullptr);
                const float row_left = l.create.left;
                D2D1_RECT_F nav0 = l.navigation[0];
                TakeOverSingleRowForSearch(l, width, m);
                spans_right &= Near(l.search.left, row_left) && Near(l.search.right, width - m);
                same_band &= Near(l.search.top, nav0.top) && Near(l.search.bottom, nav0.bottom);
                cleared &= Empty(l.create) && Empty(l.overflow) && Empty(l.sort) &&
                           Empty(l.filter) && Empty(l.group) && Empty(l.pin_label);
                for (const auto& pin : l.pins) cleared &= Empty(pin);
                for (const auto& command : l.commands) cleared &= Empty(command);
                for (const auto& nav : l.navigation)
                    if (!Empty(nav)) nav_clear &= !Overlaps(nav, l.search);
            }
        }
        Check(spans_right, "an open search field runs from the command row's left edge to the right margin");
        Check(same_band, "an open search field keeps the navigation buttons' 32-DIP band");
        Check(cleared, "an open search field leaves no command, pin or view button behind");
        Check(nav_clear, "an open search field never covers a navigation button");
    }

    // 7. A closed field is still the 32-DIP icon: the takeover is the only
    //    thing that changes the row, and only while a search is open.
    {
        const Case c{1.0f, 1000.0f, 0.0f, true};
        ToolbarLayout l = RowOf(c, 6, 0.0f, nullptr);
        Check(!Empty(l.create) && Near(l.search.right - l.search.left, 32.0f),
              "with the field closed the right end is the 32-DIP search icon and the commands stay");
    }

    std::printf(g_failures ? "\n%d FAILURE(S)\n" : "\nall checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
