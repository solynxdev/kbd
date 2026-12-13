#include "typing.hpp"
#include "screen.hpp"

#include <algorithm>
#include <cstdio>
#include <cwchar>
#include <cwctype>
#include <term.h>

namespace kbd {
namespace {

const char* capability(const char* name) {
    const auto* result = tigetstr(name);
    return result == reinterpret_cast<char*>(-1) ? nullptr : result;
}

int cursor_sequence(TypingCursor shape, bool blink) {
    switch (shape) {
    case TypingCursor::block: return blink ? 1 : 2;
    case TypingCursor::underline: return blink ? 3 : 4;
    case TypingCursor::bar: return blink ? 5 : 6;
    case TypingCursor::off: return 0;
    }
    return 0;
}

}

void TypingLine::clear() {
    text.clear();
    caret = 0;
}

std::size_t TypingLine::previous(std::size_t index) const {
    if (index == 0) return 0;
    --index;
    while (index > 0 && wcwidth(text[index]) == 0) --index;
    return index;
}

std::size_t TypingLine::next(std::size_t index) const {
    if (index == text.size()) return index;
    ++index;
    while (index < text.size() && wcwidth(text[index]) == 0) ++index;
    return index;
}

std::size_t TypingLine::word_left() const {
    auto index = caret;
    while (index > 0 && std::iswspace(text[previous(index)])) index = previous(index);
    while (index > 0 && !std::iswspace(text[previous(index)])) index = previous(index);
    return index;
}

std::size_t TypingLine::word_right() const {
    auto index = caret;
    while (index < text.size() && !std::iswspace(text[index])) index = next(index);
    while (index < text.size() && std::iswspace(text[index])) index = next(index);
    return index;
}

bool TypingLine::handle(const Event& event) {
    if (event.phase == Phase::release) return false;
    const bool ctrl = (event.flags & ctrl_modifier) != 0;
    const auto old_caret = caret;
    switch (event.code) {
    case KEY_LEFT: caret = ctrl ? word_left() : previous(caret); break;
    case KEY_RIGHT: caret = ctrl ? word_right() : next(caret); break;
    case KEY_HOME: caret = 0; break;
    case KEY_END: caret = text.size(); break;
    case KEY_BACKSPACE:
        caret = ctrl ? word_left() : previous(caret);
        text.erase(caret, old_caret - caret);
        break;
    case KEY_DC: {
        const auto end = ctrl ? word_right() : next(caret);
        text.erase(caret, end - caret);
        return end != caret;
    }
    default: {
        if (event.text_size > 0) {
            for (std::size_t i = 0; i < event.text_size; ++i) {
                if (wcwidth(event.text[i]) >= 0) text.insert(caret++, 1, event.text[i]);
            }
        } else if (!(event.flags & 62) && event.logical >= 32 && event.logical <= 0x10ffff &&
                   wcwidth(static_cast<wchar_t>(event.logical)) >= 0 &&
                   !(event.logical >= 57344 && event.logical <= 63743)) {
            auto ch = static_cast<wchar_t>(event.logical);
            const bool shift = (event.flags & shift_modifier) != 0;
            if (event.enhanced && ch >= 'a' && ch <= 'z') {
                if (shift != ((event.flags & 64) != 0)) ch = shifted_char(static_cast<char>(ch));
            } else if (event.enhanced && shift && ch <= '~') {
                ch = shifted_char(static_cast<char>(ch));
            }
            text.insert(caret++, 1, ch);
        }
        if (old_caret == caret) return false;
        constexpr std::size_t limit = 2048;
        if (text.size() > limit) {
            const auto drop = text.size() - limit;
            text.erase(0, drop);
            caret -= std::min(caret, drop);
        }
        return true;
    }
    }
    return caret != old_caret;
}

int TypingLine::draw(int row, int x, int width, int ink, int muted, bool show_cursor) const {
    if (text.empty()) {
        put(row, x, "start typing...", muted);
        return x;
    }
    const int caret_width = caret == text.size() ? 1 : std::max(1, wcwidth(text[caret]));
    const int limit = std::max(0, width - (show_cursor ? caret_width : 0));
    int before = 0;
    std::size_t start = caret;
    while (start > 0) {
        const auto at = previous(start);
        const int size = std::max(0, wcwidth(text[at]));
        if (before + size > limit) break;
        start = at;
        before += size;
    }
    while (start < caret && wcwidth(text[start]) == 0) ++start;
    int after = before;
    auto end = caret;
    while (end < text.size()) {
        const int size = std::max(0, wcwidth(text[end]));
        if (after + size > width) break;
        end = next(end);
        after += size;
    }
    attrset(ink | A_BOLD);
    mvaddnwstr(row, x, text.data() + start, static_cast<int>(end - start));
    return x + std::min(before, width - 1);
}

TextCursor::~TextCursor() {
    if (style != 0) {
        if (const auto* reset = capability("Se")) tputs(reset, 1, std::putchar);
    }
    if (color != -1) {
        if (const auto* reset = capability("Cr")) tputs(reset, 1, std::putchar);
    }
    if (style != 0 || color != -1) std::fflush(stdout);
}

bool TextCursor::set(TypingCursor shape, bool blink, bool show, int rgb) {
    show = show && shape != TypingCursor::off;
    const bool revealing = show && !visible;
    if (visible != show) {
        if (curs_set(show ? 1 : 0) == ERR && show) return false;
        visible = show;
    }
    if (visible) {
        bool changed = false;
        const int next_style = cursor_sequence(shape, blink);
        const auto* set_style = capability("Ss");
        if ((revealing || next_style != style) && set_style && capability("Se")) {
            if (const auto* sequence = tiparm(set_style, next_style)) {
                tputs(sequence, 1, std::putchar);
                style = next_style;
                changed = true;
            }
        }
        const auto* set_color = capability("Cs");
        if (rgb != color && set_color && capability("Cr")) {
            char hex[8];
            std::snprintf(hex, sizeof hex, "#%06x", static_cast<unsigned>(rgb));
            if (const auto* sequence = tiparm(set_color, hex)) {
                tputs(sequence, 1, std::putchar);
                color = rgb;
                changed = true;
            }
        }
        if (changed) std::fflush(stdout);
    }
    return visible;
}

}
