#include "input.hpp"
#include "keyboard.hpp"

#include <array>
#include <cerrno>
#include <charconv>
#include <ncurses.h>

namespace kbd {
namespace {

int number(std::string_view value, int fallback = -1) {
    if (value.empty()) {
        return fallback;
    }
    int result = 0;
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), result);
    return error == std::errc{} && end == value.data() + value.size() ? result : -1;
}

std::string_view field(std::string_view& text, char separator) {
    const auto pos = text.find(separator);
    const auto part = text.substr(0, pos);
    text.remove_prefix(pos == text.npos ? text.size() : pos + 1);
    return part;
}

int function_key(char end, int param) {
    switch (end) {
    case 'A': return KEY_UP;
    case 'B': return KEY_DOWN;
    case 'C': return KEY_RIGHT;
    case 'D': return KEY_LEFT;
    case 'E': return keypad_5;
    case 'F': return KEY_END;
    case 'H': return KEY_HOME;
    case 'P': return KEY_F(1);
    case 'Q': return KEY_F(2);
    case 'R': return KEY_F(3);
    case 'S': return KEY_F(4);
    case 'Z': return '\t';
    case '~':
        switch (param) {
        case 1: case 7: return KEY_HOME;
        case 2: return KEY_IC;
        case 3: return KEY_DC;
        case 4: case 8: return KEY_END;
        case 5: return KEY_PPAGE;
        case 6: return KEY_NPAGE;
        case 11: return KEY_F(1);
        case 12: return KEY_F(2);
        case 13: return KEY_F(3);
        case 14: return KEY_F(4);
        case 15: return KEY_F(5);
        case 17: return KEY_F(6);
        case 18: return KEY_F(7);
        case 19: return KEY_F(8);
        case 20: return KEY_F(9);
        case 21: return KEY_F(10);
        case 23: return KEY_F(11);
        case 24: return KEY_F(12);
        case 57427: return keypad_5;
        }
    }
    return 0;
}

int ss3_key(char end) {
    if (end >= 'p' && end <= 'y') return keypad_0 + end - 'p';
    switch (end) {
    case 'j': return keypad_multiply;
    case 'k': return keypad_add;
    case 'm': return keypad_subtract;
    case 'n': return keypad_decimal;
    case 'o': return keypad_divide;
    case 'M': return keypad_enter;
    default: return function_key(end, 1);
    }
}

int ss3_text(char end) {
    if (end >= 'p' && end <= 'y') return '0' + end - 'p';
    constexpr std::string_view keypad_chars = "*+,-./";
    return end >= 'j' && end <= 'o' ? keypad_chars[end - 'j'] : 0;
}

int physical_key(int code) {
    switch (code) {
    case 57417: return keypad_4;
    case 57418: return keypad_6;
    case 57419: return keypad_8;
    case 57420: return keypad_2;
    case 57421: return keypad_9;
    case 57422: return keypad_3;
    case 57423: return keypad_7;
    case 57424: return keypad_1;
    case 57425: return keypad_0;
    case 57426: return keypad_decimal;
    case 57453: return right_alt;
    default: return code >= 128 && code < 57344 ? 0 : base_key(code);
    }
}

Event sequence(std::string_view params, char end, bool ss3) {
    if ((end == 'I' || end == 'O') && params.empty() && !ss3) {
        return {end == 'I' ? EventType::focus_gained : EventType::focus_lost};
    }
    if (end == 'u' && params.starts_with('?') && !ss3) {
        const int flags = number(params.substr(1));
        return flags >= 0 ? Event{EventType::flags, 0, flags} : Event{};
    }

    auto codes = field(params, ';');
    const int primary = number(field(codes, ':'), 1);
    field(codes, ':');
    const int base = number(codes, 0);
    auto modifiers = field(params, ';');
    const int flags = number(field(modifiers, ':'), 1);
    const int phase = number(modifiers, 1);
    if (flags < 1 || phase < 1 || phase > 3 || primary < 0 || primary > 0x10ffff) {
        return {};
    }
    if (end == '~' && primary == 27 && !params.empty() && !ss3) {
        // xterm modifyOtherKeys sends the character in the third field.
        const int character = number(params);
        if (character < 1 || character > 0x10ffff) return {};
        return {EventType::key, physical_key(character), flags - 1, Phase::press, true, character};
    }
    if (end == 'R' && !ss3 && primary != 1) {
        return {};
    }
    const int code = ss3 ? ss3_key(end) : end == 'u' ? physical_key(base > 0 ? base : primary)
                                                   : function_key(end, primary);
    const int logical = ss3 ? ss3_text(end) : end == 'u' ? primary : 0;
    Event event{EventType::key, code, flags - 1, static_cast<Phase>(phase),
                end == 'u' || phase != 1 || !ss3, logical};
    if (end == 'u') {
        while (!params.empty() && event.text_size < event.text.size()) {
            const auto value = number(field(params, ':'));
            if (value >= 0x20 && value <= 0x10ffff && !(value >= 0x7f && value < 0xa0) &&
                !(value >= 0xd800 && value <= 0xdfff)) {
                event.text[event.text_size++] = static_cast<wchar_t>(value);
            }
        }
    }
    return code != 0 || event.text_size != 0 || logical >= 32 ? event : Event{};
}

Event text_key(int input) {
    return {EventType::key, input < 128 ? base_key(input) : 0, 0, Phase::press, false, input};
}

Event font_reply(std::string_view response) {
    if (!response.starts_with("1+r")) return {};
    response.remove_prefix(3);
    if (field(response, '=') != terminal_font_key || response.empty() ||
        response.size() % 2 != 0) return {};
    Event event{EventType::font};
    while (!response.empty()) {
        unsigned byte = 0;
        const char* end = response.data() + 2;
        const auto parsed = std::from_chars(response.data(), end, byte, 16);
        if (parsed.ec != std::errc{} || parsed.ptr != end || byte < 32 || byte > 126) return {};
        event.font_name.push_back(static_cast<char>(byte));
        response.remove_prefix(2);
    }
    return event;
}

Event terminal_reply(bool dcs) {
    std::array<char, 512> message{};
    std::size_t length = 0;
    for (int value; (value = getch()) != ERR;) {
        if (value == KEY_RESIZE) return {EventType::resize};
        if (value == 27) {
            if (getch() != '\\') return {};
            const std::string_view response(message.data(), length);
            if (dcs) return length < message.size() ? font_reply(response) : Event{};
            if (!response.starts_with("Gi=")) return {};
            const auto header_end = response.find(';');
            if (header_end == response.npos) return {};
            auto header = response.substr(3, header_end - 3);
            const int id = number(field(header, ','));
            if (id <= 0) return {};
            return {EventType::graphics, id, response.substr(header_end + 1) == "OK"};
        }
        if (length < message.size()) message[length++] = static_cast<char>(value);
    }
    return {};
}

}

Event read_input(int wait_ms) {
    timeout(wait_ms);
    errno = 0;
    wint_t value = 0;
    const int status = get_wch(&value);
    if (status == ERR) {
        return {wait_ms >= 0 || errno == EINTR ? EventType::timeout : EventType::closed};
    }
    const auto input = static_cast<int>(value);
    if (status == KEY_CODE_YES) return {input == KEY_RESIZE ? EventType::resize : EventType::ignored};
    if (input != 27) return text_key(input);

    timeout(35);
    wint_t next = 0;
    const int next_status = get_wch(&next);
    if (next_status == ERR) return text_key(27);
    if (next_status == KEY_CODE_YES) {
        return {next == KEY_RESIZE ? EventType::resize : EventType::ignored};
    }
    const auto prefix = static_cast<int>(next);
    if (prefix == '_' || prefix == 'P') return terminal_reply(prefix == 'P');
    if (prefix != '[' && prefix != 'O') {
        if (prefix < 32 && prefix != '\t' && prefix != '\r' && prefix != 27) return {};
        auto event = text_key(prefix);
        event.flags = 2;  // Alt
        event.enhanced = true;
        return event;
    }

    std::array<char, 64> buffer{};
    std::size_t length = 0;
    bool linux_function = false;
    for (int byte; (byte = getch()) != ERR;) {
        if (byte == KEY_RESIZE) {
            return {EventType::resize};
        }
        if (byte >= 0x40 && byte <= 0x7e) {
            if (byte == '[' && prefix == '[' && length == 0 && !linux_function) {
                linux_function = true;
                continue;
            }
            if (linux_function) {
                return byte >= 'A' && byte <= 'E' ?
                    Event{EventType::key, KEY_F(1 + byte - 'A')} : Event{};
            }
            if (length <= buffer.size()) {
                return sequence({buffer.data(), length}, static_cast<char>(byte), prefix == 'O');
            }
            break;
        }
        if (byte < 0x20 || byte > 0x3f) {
            ungetch(byte);
            break;
        }
        if (length < buffer.size()) {
            buffer[length++] = static_cast<char>(byte);
        } else {
            length = buffer.size() + 1;
        }
    }
    return {};
}

char shifted_char(char key) {
    constexpr std::string_view base = "`1234567890-=[]\\;',./";
    constexpr std::string_view shifted = "~!@#$%^&*()_+{}|:\"<>?";
    if (key >= 'a' && key <= 'z') return static_cast<char>(key - 'a' + 'A');
    const auto position = base.find(key);
    return position == base.npos ? key : shifted[position];
}

}
