#pragma once

#include <algorithm>
#include <ncurses.h>
#include <string_view>

namespace kbd {

inline void put(int y, int x, std::string_view label, int style) {
    if (y < 0 || y >= LINES || x < 0 || x >= COLS || label.empty()) return;
    attrset(style);
    mvaddnstr(y, x, label.data(), std::min(COLS - x, static_cast<int>(label.size())));
}

inline void glyph(int y, int x, wchar_t letter, int count, int style) {
    cchar_t cell;
    const wchar_t chars[]{letter, L'\0'};
    if (count > 0 && setcchar(&cell, chars, style & ~A_COLOR, PAIR_NUMBER(style), nullptr) == OK) {
        mvhline_set(y, x, &cell, count);
    }
}

}
