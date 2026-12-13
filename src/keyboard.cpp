#include "keyboard.hpp"
#include "input.hpp"

#include <initializer_list>
#include <ncurses.h>

namespace kbd {

Layout make_layout(Preset preset, int fn_key) {
    const bool compact_arrows = preset == extended || preset == exploded;
    const bool separate_arrows = preset == tkl || preset == full;
    const bool function_row = preset >= exploded;
    Layout layout{preset_names[preset], preset == full ? 92 : separate_arrows ? 74 :
                  compact_arrows ? 65 : 60, function_row ? 6 : 5, {}};

    auto row = [&](int y, int x, std::initializer_list<Key> keys) {
        for (auto key : keys) {
            key.x = x;
            key.row = y;
            layout.keys.push_back(key);
            x += key.width;
        }
    };

    if (function_row) {
        row(0, 0, {{"Esc", 27}});
        row(0, 8, {{"F1", KEY_F(1)}, {"F2", KEY_F(2)}, {"F3", KEY_F(3)}, {"F4", KEY_F(4)}});
        row(0, 26, {{"F5", KEY_F(5)}, {"F6", KEY_F(6)}, {"F7", KEY_F(7)}, {"F8", KEY_F(8)}});
        row(0, 44, {{"F9", KEY_F(9)}, {"F10", KEY_F(10)}, {"F11", KEY_F(11)}, {"F12", KEY_F(12)}});
    }

    const int n = function_row ? 1 : 0;
    row(n, 0, {{function_row ? "`" : "Esc", function_row ? '`' : 27},
               {"1", '1'}, {"2", '2'}, {"3", '3'}, {"4", '4'}, {"5", '5'}, {"6", '6'},
               {"7", '7'}, {"8", '8'}, {"9", '9'}, {"0", '0'}, {"-", '-'}, {"=", '='},
               {"Back", KEY_BACKSPACE, 8}});
    row(n + 1, 0, {{"Tab", '\t', 6}, {"Q", 'q'}, {"W", 'w'}, {"E", 'e'}, {"R", 'r'},
                   {"T", 't'}, {"Y", 'y'}, {"U", 'u'}, {"I", 'i'}, {"O", 'o'}, {"P", 'p'},
                   {"[", '['}, {"]", ']'}, {"\\", '\\', 6}});
    row(n + 2, 0, {{"Caps", caps_lock, 7}, {"A", 'a'}, {"S", 's'}, {"D", 'd'}, {"F", 'f'},
                   {"G", 'g'}, {"H", 'h'}, {"J", 'j'}, {"K", 'k'}, {"L", 'l'},
                   {";", ';'}, {"'", '\''}, {"Enter", '\n', 9}});
    row(n + 3, 0, {{"Shift", left_shift, 9}, {"Z", 'z'}, {"X", 'x'}, {"C", 'c'}, {"V", 'v'},
                   {"B", 'b'}, {"N", 'n'}, {"M", 'm'}, {",", ','}, {".", '.'}, {"/", '/'},
                   {"Shift", right_shift, compact_arrows ? 7 : 11}});
    row(n + 4, 0, {{"Ctrl", left_ctrl, 5}, {"Super", left_super, 5}, {"Alt", left_alt, 5},
                   {"Space", ' ', 25}});
    if (compact_arrows) {
        row(n + 3, 56, {{"Up", KEY_UP}});
        const Key extra = fn_key == right_super ? Key{"Super", right_super} :
                          fn_key == right_ctrl ? Key{"Ctrl", right_ctrl} : Key{"Menu", menu};
        row(n + 4, 40, {{"Alt", right_alt}, extra, {"Lt", KEY_LEFT}, {"Dn", KEY_DOWN}, {"Rt", KEY_RIGHT}});
        row(0, 61, {{"Del", KEY_DC}});
        row(1, 61, {{"Home", KEY_HOME}});
        row(2, 61, {{"PgUp", KEY_PPAGE}});
        row(3, 61, {{"PgDn", KEY_NPAGE}});
        row(4, 61, {{"End", KEY_END}});
    } else {
        row(n + 4, 40, {{"Alt", right_alt, 5}, {"Super", right_super, 5},
                        {"Menu", menu, 5}, {"Ctrl", right_ctrl, 5}});
    }
    if (separate_arrows) {
        row(0, 62, {{"Prt", print_screen}, {"Scr", scroll_lock}, {"Pse", pause}});
        row(1, 62, {{"Ins", KEY_IC}, {"Home", KEY_HOME}, {"PgUp", KEY_PPAGE}});
        row(2, 62, {{"Del", KEY_DC}, {"End", KEY_END}, {"PgDn", KEY_NPAGE}});
        row(4, 66, {{"Up", KEY_UP}});
        row(5, 62, {{"Lt", KEY_LEFT}, {"Dn", KEY_DOWN}, {"Rt", KEY_RIGHT}});
    }
    if (preset == full) {
        row(1, 76, {{"Num", num_lock}, {"/", keypad_divide}, {"*", keypad_multiply}, {"-", keypad_subtract}});
        row(2, 76, {{"7", keypad_7}, {"8", keypad_8}, {"9", keypad_9}, {"+", keypad_add, 4, 2}});
        row(3, 76, {{"4", keypad_4}, {"5", keypad_5}, {"6", keypad_6}});
        row(4, 76, {{"1", keypad_1}, {"2", keypad_2}, {"3", keypad_3}, {"Ent", keypad_enter, 4, 2}});
        row(5, 76, {{"0", keypad_0, 8}, {".", keypad_decimal}});
    }
    if (fn_key != 0 && preset < tkl) {
        for (auto& key : layout.keys) {
            if (key.code == fn_key) {
                key.label = "Fn";
            }
        }
    }
    return layout;
}

int base_key(int code) {
    if (code >= 'A' && code <= 'Z') {
        return code + ('a' - 'A');
    }
    constexpr std::string_view shifted = "~!@#$%^&*()_+{}|:\"<>?";
    constexpr std::string_view base = "`1234567890-=[]\\;',./";
    if (code > 0 && code < 128) {
        const auto index = shifted.find(static_cast<char>(code));
        if (index != std::string_view::npos) {
            return base[index];
        }
    }
    switch (code) {
    case '\r': return '\n';
    case 8:
    case 127: return KEY_BACKSPACE;
    case KEY_BTAB: return '\t';
    case KEY_A1: return keypad_7;
    case KEY_A3: return keypad_9;
    case KEY_B2: return keypad_5;
    case KEY_C1: return keypad_1;
    case KEY_C3: return keypad_3;
    case KEY_ENTER: return keypad_enter;
    case KEY_PRINT: return print_screen;
    case KEY_SLEFT: return KEY_LEFT;
    case KEY_SRIGHT: return KEY_RIGHT;
    case KEY_SHOME: return KEY_HOME;
    case KEY_SEND: return KEY_END;
    case KEY_SDC: return KEY_DC;
    case KEY_SIC: return KEY_IC;
    case KEY_SPREVIOUS: return KEY_PPAGE;
    case KEY_SNEXT: return KEY_NPAGE;
    default: return code;
    }
}

}  // namespace kbd
