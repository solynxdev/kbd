#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace kbd {

enum KeyCode {
    caps_lock = 57358, scroll_lock, num_lock, print_screen, pause, menu,
    keypad_0 = 57399, keypad_1, keypad_2, keypad_3, keypad_4,
    keypad_5, keypad_6, keypad_7, keypad_8, keypad_9,
    keypad_decimal, keypad_divide, keypad_multiply, keypad_subtract, keypad_add, keypad_enter,
    left_shift = 57441, left_ctrl, left_alt, left_super,
    right_shift = 57447, right_ctrl, right_alt, right_super
};

enum class Phase { press = 1, repeat, release };
enum class EventType { ignored, key, flags, graphics, font, focus_gained, focus_lost, resize, timeout, closed };

struct Event {
    EventType type = EventType::ignored;
    int code = 0;
    int flags = 0;
    Phase phase = Phase::press;
    bool enhanced = false;
    int logical = 0;
    std::array<wchar_t, 16> text{};
    std::uint8_t text_size = 0;
    std::string font_name{};
};

inline constexpr int shift_modifier = 1;
inline constexpr int ctrl_modifier = 4;
inline constexpr int required_flags = 10;
inline constexpr std::string_view terminal_font_key = "6b697474792d71756572792d666f6e745f66616d696c79";
inline constexpr std::string_view enable_input = "\033[>31u\033[?u";
inline constexpr std::string_view disable_input = "\033[<1u";
inline constexpr std::string_view enable_focus = "\033[?1004h";
inline constexpr std::string_view disable_focus = "\033[?1004l";

Event read_input(int wait_ms);
char shifted_char(char key);

}
