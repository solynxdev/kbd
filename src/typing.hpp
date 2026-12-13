#pragma once

#include "settings.hpp"

namespace kbd {

class TypingLine {
public:
    bool handle(const Event& event);
    void clear();
    int draw(int row, int x, int width, int ink, int muted, bool show_cursor) const;

private:
    std::size_t previous(std::size_t index) const;
    std::size_t next(std::size_t index) const;
    std::size_t word_left() const;
    std::size_t word_right() const;
    std::wstring text;
    std::size_t caret = 0;
};

class TextCursor {
public:
    ~TextCursor();
    bool set(TypingCursor shape, bool blink, bool show, int rgb = 0);

private:
    bool visible = false;
    int style = 0;
    int color = -1;
};

}
