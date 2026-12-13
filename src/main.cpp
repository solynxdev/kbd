#include "settings.hpp"
#include "menu.hpp"
#include "pixels.hpp"
#include "screen.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <clocale>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <iostream>
#include <ncurses.h>
#include <string>
#include <unistd.h>

namespace {

using namespace kbd;
using Clock = std::chrono::steady_clock;
constexpr auto particle_time = std::chrono::milliseconds(240);
constexpr std::array<std::string_view, 12> function_labels{
    "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12"
};
constexpr std::string_view function_positions = "1234567890-=";
volatile std::sig_atomic_t stopping = 0;

void request_stop(int) {
    stopping = 1;
}

void help() {
    std::cout << "Usage: kbd [--layout 60|65|75|tkl|100] [--theme NAME] [--legacy]\n"
                 "Shift+Esc opens the menu. Ctrl+U clears text. Ctrl+Q quits.\n";
}

struct Styles {
    int page = A_NORMAL;
    int muted = A_NORMAL;
    int cap = A_NORMAL;
    int edge = A_DIM;
    int held = A_REVERSE | A_BOLD;
    int released = A_UNDERLINE;
    int cap_corner = 0;
    int held_corner = 0;
    int released_corner = 0;
    int pixel_held_text = 0;
};

int xterm_rgb(int index) {
    constexpr std::array ansi{
        0x000000, 0x800000, 0x008000, 0x808000, 0x000080, 0x800080, 0x008080, 0xc0c0c0,
        0x808080, 0xff0000, 0x00ff00, 0xffff00, 0x0000ff, 0xff00ff, 0x00ffff, 0xffffff
    };
    if (index < 16) return ansi[index];
    if (index >= 232) return (8 + (index - 232) * 10) * 0x010101;
    constexpr std::array levels{0, 95, 135, 175, 215, 255};
    const int cube = index - 16;
    return (levels[cube / 36] << 16) | (levels[cube / 6 % 6] << 8) | levels[cube % 6];
}

int nearest_xterm_color(int rgb) {
    int nearest = 16;
    int best = 3 * 256 * 256;
    for (int index = 16; index < 256; ++index) {
        const int color = xterm_rgb(index);
        const int red = (rgb >> 16) - (color >> 16);
        const int green = ((rgb >> 8) & 255) - ((color >> 8) & 255);
        const int blue = (rgb & 255) - (color & 255);
        const int distance = red * red + green * green + blue * blue;
        if (distance < best) {
            nearest = index;
            best = distance;
        }
    }
    return nearest;
}

int terminal_color(ThemeColor color, bool direct) {
    if (!direct) return color.rgb ? nearest_xterm_color(color.value) : color.value;
    if (!color.rgb) return color.value < 8 ? color.value : xterm_rgb(color.value);
    // Common direct-color terminfo entries reserve 0–7 for ANSI colors.
    return color.value == 0 ? COLOR_BLACK : std::max(8, color.value);
}

int theme_pair(short pair, int foreground, int background) {
#ifdef NCURSES_EXT_COLORS
    return init_extended_pair(pair, foreground, background);
#else
    return init_pair(pair, static_cast<short>(foreground), static_cast<short>(background));
#endif
}

Styles palette(const Settings& settings, bool default_colors) {
    if (!has_colors() || COLOR_PAIRS < 7) return {};
    const auto& theme = settings.themes[settings.theme];
    if (COLORS >= 256) {
        bool direct = false;
#ifdef NCURSES_EXT_COLORS
        direct = COLORS == (1 << 24);
#endif
        const bool inherit_background = settings.terminal_background || theme.background.value < 0;
        const int background = inherit_background ? (default_colors ? -1 : COLOR_BLACK) :
                               terminal_color(theme.background, direct);
        const int text = terminal_color(theme.text, direct);
        const int cap = terminal_color(theme.cap, direct);
        const int accent = terminal_color(theme.accent, direct);
        const int afterglow = terminal_color(theme.afterglow, direct);
        theme_pair(1, text, background);
        theme_pair(2, terminal_color(theme.muted, direct), background);
        theme_pair(3, text, cap);
        theme_pair(4, terminal_color(theme.edge, direct), background);
        theme_pair(5, terminal_color(theme.ink, direct), accent);
        theme_pair(6, text, afterglow);
        Styles styles{COLOR_PAIR(1), COLOR_PAIR(2), COLOR_PAIR(3), COLOR_PAIR(4),
                      COLOR_PAIR(5) | A_BOLD, COLOR_PAIR(6)};
        if (COLOR_PAIRS >= 10 && theme_pair(7, cap, background) == OK &&
            theme_pair(8, accent, background) == OK &&
            theme_pair(9, afterglow, background) == OK) {
            styles.cap_corner = COLOR_PAIR(7);
            styles.held_corner = COLOR_PAIR(8);
            styles.released_corner = COLOR_PAIR(9);
        }
        if (COLOR_PAIRS >= 11 && theme_pair(10, terminal_color(theme.ink, direct), background) == OK) {
            styles.pixel_held_text = COLOR_PAIR(10);
        }
        return styles;
    }
    if (theme.basic_accent >= 0 && COLORS >= 8) {
        init_pair(3, COLOR_WHITE, COLOR_BLACK);
        init_pair(5, COLOR_BLACK, theme.basic_accent);
        return {A_NORMAL, A_NORMAL, COLOR_PAIR(3), A_DIM,
                COLOR_PAIR(5) | A_BOLD, A_UNDERLINE};
    }
    return {};
}

wchar_t key_symbol(int code) {
    switch (code) {
    case KEY_LEFT: return L'←';
    case KEY_DOWN: return L'↓';
    case KEY_UP: return L'↑';
    case KEY_RIGHT: return L'→';
    case KEY_BACKSPACE: return L'⌫';
    case '\n': return L'↵';
    case '\t': return L'⇥';
    case left_shift:
    case right_shift: return L'⇧';
    case ' ': return L'␣';
    default: return L'\0';
    }
}

std::string_view fit_label(const Key& key, std::string_view label, std::size_t width) {
    if (label.size() <= width) return label;
    if (label.size() == 3 && label.starts_with('F')) return label.substr(1);
    switch (key.code) {
    case KEY_HOME: return "Hm";
    case KEY_END: return "En";
    case KEY_PPAGE: return width >= 3 ? "PgU" : "PU";
    case KEY_NPAGE: return width >= 3 ? "PgD" : "PD";
    case left_ctrl: case right_ctrl: return width >= 3 ? "Ctl" : "Ct";
    case left_super: case right_super: return width >= 3 ? "Win" : "Su";
    default: return label.substr(0, width);
    }
}

struct KeyState {
    bool held = false;
    bool afterglow = false;
    Clock::time_point until{};
    Clock::time_point pulse{};
};

bool pressed(const KeyState& state, Clock::time_point now) {
    return state.held || (!state.afterglow && state.until > now);
}

struct KeyStates {
    std::array<KeyState, 512> terminal{};
    std::array<KeyState, 57454 - caps_lock + 1> extended{};

    const KeyState& operator[](int code) const {
        return code < 512 ? terminal[code] : extended[code - caps_lock];
    }

    KeyState& operator[](int code) {
        return code < 512 ? terminal[code] : extended[code - caps_lock];
    }

    static bool supports(int code) {
        return (code > 0 && code < 512) || (code >= caps_lock && code <= 57454);
    }
};

void draw_typed(std::wstring_view text, int y, int x, int width, const Styles& styles) {
    if (text.empty()) {
        put(y, x, "start typing...", styles.muted);
        return;
    }
    int columns = 0;
    std::size_t start = text.size();
    while (start > 0) {
        const int size = std::max(0, wcwidth(text[start - 1]));
        if (columns + size > width) break;
        columns += size;
        --start;
    }
    while (start < text.size() && wcwidth(text[start]) == 0) ++start;
    attrset(styles.page | A_BOLD);
    mvaddnwstr(y, x, text.data() + start, static_cast<int>(text.size() - start));
}

int status_rows(const Settings& settings) {
    return 3 + (settings.show_text ? 2 : 0) + (settings.show_status ? 1 : 0);
}

int pixel_color(ThemeColor color) {
    return color.rgb ? color.value : xterm_rgb(color.value);
}

void draw(const Layout& layout, const Settings& settings, const Styles& styles,
          const KeyStates& states, Clock::time_point now,
          bool releases, bool caps, bool num, std::wstring_view typed, Pixels& pixels) {
    const bool use_pixels = settings.corners == KeyCorners::pixels && pixels.available() &&
                            styles.pixel_held_text != 0;
    if (use_pixels) pixels.begin_frame(COLS, LINES, now, settings.pixel_motion_ms);
    wbkgdset(stdscr, ' ' | styles.page);
    erase();
    const int min_width = (layout.width * 3 + 3) / 4 + 2 * settings.padding;
    const int min_height = layout.rows + status_rows(settings);
    if (COLS < min_width || LINES < min_height) {
        const int y = std::max(0, (LINES - 4) / 2);
        const int x = std::max(0, (COLS - 32) / 2);
        const auto size = std::to_string(COLS) + " x " + std::to_string(LINES);
        const auto minimum = std::to_string(min_width) + " x " + std::to_string(min_height);
        put(y, x, "Terminal too small", styles.page | A_BOLD);
        put(y + 1, x, size + " now  /  " + minimum + " needed", styles.muted);
        put(y + 3, x, releases ? "Shift+Esc menu   ^Q quit" : "F2 menu   ^Q quit", styles.muted);
        refresh();
        if (use_pixels) pixels.present();
        return;
    }

    const int left = settings.padding;
    const int width = COLS - 2 * left;
    const int board = 2;
    const int board_height = LINES - status_rows(settings);
    const int footer = board + board_height;
    const bool unicode = settings.unicode && wcwidth(L'▀') == 1;
    constexpr std::array stepped_corners{L'▟', L'▙', L'▜', L'▛'};
    constexpr std::array outline_glyphs{L'╭', L'╮', L'╰', L'╯', L'─', L'│'};
    const auto single_cell = [](wchar_t symbol) { return wcwidth(symbol) == 1; };
    const bool use_outline = unicode && settings.corners == KeyCorners::outline &&
                             std::ranges::all_of(outline_glyphs, single_cell);
    const bool cut_corners = unicode && settings.corners != KeyCorners::square &&
                             std::ranges::all_of(stepped_corners, single_cell);
    const bool fn_layer = layout.rows == 5 && settings.fn_key != 0 && states[settings.fn_key].held;
    const bool shift = settings.shift_layer && (states[left_shift].held || states[right_shift].held);
    const auto& theme = settings.themes[settings.theme];

    const auto header = "kbd  " + std::string(layout.name);
    const std::string_view menu_hint = releases ? "Shift+Esc menu" : "F2 menu";
    put(0, left, header, styles.page);
    put(0, left + width - static_cast<int>(menu_hint.size()), menu_hint, styles.muted);
    const int column_gap = std::min(settings.key_gap, std::max(0, width * 4 / layout.width - 2));
    const int row_gap = std::min(settings.key_gap, std::max(0, board_height / layout.rows - 1));
    for (const auto& key : layout.keys) {
        const int x = left + key.x * width / layout.width;
        const int right = key.x + key.width;
        const int key_width = left + right * width / layout.width - x -
                              (right == layout.width ? 0 : column_gap);
        const int top = board + key.row * board_height / layout.rows;
        const int bottom = key.row + key.height;
        const int slot_height = board + bottom * board_height / layout.rows - top;
        const int travel = slot_height > 1 && settings.shadow_depth != 0 ? 1 : 0;
        const int spacing = bottom == layout.rows ? 0 : row_gap;
        const int height = slot_height - std::min(slot_height - 1, std::max(travel, spacing));
        const auto& state = states[key.code];
        const auto fn_position = key.code >= 32 && key.code < 127 ?
                                 function_positions.find(static_cast<char>(key.code)) :
                                 function_positions.npos;
        const auto& fn_state = layout.rows == 5 && fn_position != function_positions.npos ?
                               states[KEY_F(static_cast<int>(fn_position) + 1)] : states[0];
        const bool fn_output = fn_state.held || fn_state.until > now;
        const bool down = pressed(state, now) || pressed(fn_state, now);
        const int cell_offset = use_pixels ? (travel * settings.shadow_depth + 50) / 100 : travel;
        const int y = top + (down ? cell_offset : 0);
        const bool locked = (key.code == caps_lock && caps) || (key.code == num_lock && num);
        const bool fading = state.until > now || fn_output;
        const int locked_style = locked ? A_BOLD | A_UNDERLINE : 0;
        const int style = use_pixels ?
                          (down ? styles.pixel_held_text | A_BOLD : styles.page | locked_style) :
                          (down ? styles.held : fading ? styles.released : styles.cap | locked_style);
        if (!use_pixels && !down && travel != 0) {
            glyph(y + height, x, unicode ? L'█' : '-', key_width, styles.edge);
        }
        if (!use_pixels) {
            attrset(style);
            for (int line = 0; line < height; ++line) mvhline(y + line, x, ' ', key_width);
        }
        const int corner = down ? styles.held_corner : fading ? styles.released_corner :
                           styles.cap_corner;
        const bool outlined = use_outline && height >= 3 && key_width >= 4;
        const bool stepped = !use_pixels && cut_corners && corner != 0 && height >= 2 && key_width >= 4;
        if (outlined) {
            const int border = down && styles.held_corner ? styles.held_corner : styles.muted;
            glyph(y, x, L'╭', 1, border);
            glyph(y, x + key_width - 1, L'╮', 1, border);
            glyph(y + height - 1, x, L'╰', 1, border);
            glyph(y + height - 1, x + key_width - 1, L'╯', 1, border);
            glyph(y, x + 1, L'─', key_width - 2, border);
            glyph(y + height - 1, x + 1, L'─', key_width - 2, border);
            for (int line = 1; line < height - 1; ++line) {
                glyph(y + line, x, L'│', 1, border);
                glyph(y + line, x + key_width - 1, L'│', 1, border);
            }
        } else if (stepped) {
            glyph(y, x, stepped_corners[0], 1, corner);
            glyph(y, x + key_width - 1, stepped_corners[1], 1, corner);
            glyph(y + height - 1, x, stepped_corners[2], 1, corner);
            glyph(y + height - 1, x + key_width - 1, stepped_corners[3], 1, corner);
        }
        const int label_y = y + (height - 1) / 2;
        const bool show_function = fn_output || (fn_layer && fn_position != function_positions.npos);
        const auto symbol = unicode && !show_function ? key_symbol(key.code) : L'\0';
        const bool use_symbol = symbol != L'\0' && wcwidth(symbol) == 1 &&
                                (!use_pixels || pixels.has_glyph(symbol));
        const char base = key.code >= 'a' && key.code <= 'z' && settings.shift_layer ?
                          static_cast<char>(key.code) : '\0';
        const char shifted = shift && key.code >= '!' && key.code <= '~' ?
                             shifted_char(static_cast<char>(key.code)) : base;
        const std::string_view legend = show_function ? function_labels[fn_position] :
            shifted ? std::string_view(&shifted, 1) : key.label;
        const int label_width = outlined || (stepped && label_y == y) ? key_width - 2 : key_width;
        const auto label = fit_label(key, legend, static_cast<std::size_t>(label_width));
        if (use_pixels) {
            const auto fill = down ? theme.accent : fading ? theme.afterglow : theme.cap;
            pixels.add_key(x, top, {
                .width = key_width, .height = height, .face = pixel_color(fill),
                .ink = pixel_color(down ? theme.ink : theme.text),
                .radius_percent = settings.pixel_radius, .underlined = locked,
                .label = use_symbol ? std::wstring(1, symbol) : std::wstring(label.begin(), label.end()),
            }, pixel_color(theme.edge), travel * settings.shadow_depth, down);
        } else if (use_symbol) {
            glyph(label_y, x + (key_width - 1) / 2, symbol, 1, style);
        } else {
            put(label_y, x + (key_width - static_cast<int>(label.size())) / 2, label, style);
        }
        const auto age = std::chrono::duration_cast<std::chrono::milliseconds>(
            now - std::max(state.pulse, fn_state.pulse));
        if (settings.particles && age < particle_time && key_width >= 4 &&
            height >= (outlined ? 4 : 2)) {
            const int distance = 1 + static_cast<int>(age.count() * (key_width / 2 - 1) /
                                                     particle_time.count());
            const int row = outlined ? y + height - 2 :
                            age < particle_time / 2 || height == 2 ? y + height - 1 : y;
            const wchar_t dot = unicode ? L'·' : '.';
            glyph(row, x + key_width / 2 - distance, dot, 1, style | A_BOLD);
            glyph(row, x + std::min(key_width - 1, key_width / 2 + distance - 1),
                  dot, 1, style | A_BOLD);
        }
    }
    if (settings.show_text) draw_typed(typed, footer + 1, left, width, styles);
    if (settings.show_status) {
        const std::string_view status = releases ? "press / release" : "press only";
        put(footer + (settings.show_text ? 2 : 0), left + width - static_cast<int>(status.size()),
            status, styles.muted);
    }
    // ncurses writes outside stdout's buffer. Finish any image upload first.
    if (use_pixels) std::fflush(stdout);
    refresh();
    if (use_pixels) pixels.present();
}

void update_text(std::wstring& typed, const Event& event) {
    if (event.phase == Phase::release) return;
    if (event.code == KEY_BACKSPACE) {
        while (!typed.empty() && wcwidth(typed.back()) == 0) typed.pop_back();
        if (!typed.empty()) typed.pop_back();
        return;
    }
    if (event.text_size > 0) {
        for (std::size_t i = 0; i < event.text_size; ++i) {
            if (wcwidth(event.text[i]) >= 0) typed.push_back(event.text[i]);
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
        typed.push_back(ch);
    }
    constexpr std::size_t limit = 2048;
    if (typed.size() > limit) typed.erase(0, typed.size() - limit);
}

int key_loop(Settings settings, const std::filesystem::path& directory, bool default_colors) {
    auto layout = make_layout(settings.preset, settings.fn_key);
    auto styles = palette(settings, default_colors);
    KeyStates states;
    Pixels pixels;
    Menu menu;
    std::wstring typed;
    bool releases = false;
    const bool protocol_enabled = settings.enhanced_input;
    bool caps = false;
    bool num = false;
    bool focused = true;
    bool dirty = true;
    auto last_draw = Clock::time_point{};

    while (!stopping) {
        const auto now = Clock::now();
        auto wake = Clock::time_point::max();
        bool animating = false;
        for (const auto& key : layout.keys) {
            if (states[key.code].until > now) wake = std::min(wake, states[key.code].until);
            animating |= states[key.code].pulse + particle_time > now;
        }
        if (layout.rows == 5) {
            for (int i = 1; i <= 12; ++i) {
                if (states[KEY_F(i)].until > now) wake = std::min(wake, states[KEY_F(i)].until);
                animating |= states[KEY_F(i)].pulse + particle_time > now;
            }
        }
        if (dirty) {
            if (menu.open) {
                wbkgdset(stdscr, ' ' | styles.page);
                erase();
                draw_menu(menu, settings, styles.page, styles.muted, styles.held);
                refresh();
            } else {
                if (settings.corners == KeyCorners::pixels) pixels.probe();
                draw(layout, settings, styles, states, now, releases, caps, num, typed, pixels);
            }
            last_draw = now;
        }
        if (!menu.open && ((settings.particles && animating) || pixels.animating())) {
            wake = std::min(wake, last_draw + std::chrono::microseconds(1000000 / settings.animation_fps));
        }
        dirty = false;
        const int wait_ms = wake == Clock::time_point::max() ? -1 :
            static_cast<int>(std::max(std::chrono::milliseconds::zero(),
                        std::chrono::ceil<std::chrono::milliseconds>(wake - Clock::now())).count());
        auto event = read_input(wait_ms);
        dirty = Clock::now() >= wake;
        switch (event.type) {
        case EventType::closed:
            return EXIT_SUCCESS;
        case EventType::flags:
            releases = protocol_enabled && (event.flags & required_flags) == required_flags;
            dirty = true;
            continue;
        case EventType::graphics:
            dirty |= pixels.reply(event.code, event.flags != 0);
            continue;
        case EventType::font:
            dirty |= pixels.set_terminal_font(std::move(event.font_name));
            continue;
        case EventType::focus_lost:
            focused = false;
            states = {};
            dirty = true;
            continue;
        case EventType::focus_gained:
            focused = true;
            continue;
        case EventType::resize:
            pixels.reset();
            dirty = true;
            continue;
        case EventType::timeout:
            dirty = true;
            continue;
        case EventType::ignored:
            continue;
        case EventType::key:
            break;
        }

        if (!focused) continue;
        const bool toggle_menu = event.phase == Phase::press &&
            ((event.code == 27 && (event.flags & 63) == shift_modifier) ||
             (!releases && event.code == KEY_F(2) && (event.flags & 63) == 0));
        if (toggle_menu) {
            menu.open = !menu.open;
            if (menu.open) pixels.reset();
            states = {};
            dirty = true;
            continue;
        }

        if (event.phase == Phase::press) {
            const bool ctrl = event.enhanced && (event.flags & 63) == ctrl_modifier;
            const int command = ctrl && event.logical >= '@' && event.logical <= '~' ?
                                event.logical & 31 : event.enhanced ? 0 : event.logical;
            if (command == 17) return EXIT_SUCCESS;
            if (command == 21 && !menu.open) {
                typed.clear();
                dirty = true;
                continue;
            }
            if (menu.open) {
                if (handle_menu(menu, settings, event, directory)) {
                    layout = make_layout(settings.preset, settings.fn_key);
                    styles = palette(settings, default_colors);
                }
                if (!settings.show_text) typed.clear();
                dirty = true;
                continue;
            }
            if (command == 29) {
                pixels.reset();
                settings.preset = static_cast<Preset>((settings.preset + 1) % preset_names.size());
                layout = make_layout(settings.preset, settings.fn_key);
                dirty = true;
            }
            if (command == 7) {
                pixels.reset();
                settings.theme = (settings.theme + 1) % settings.themes.size();
                styles = palette(settings, default_colors);
                clearok(stdscr, TRUE);
                dirty = true;
            }
        }
        if (menu.open) {
            handle_menu(menu, settings, event, directory);
            dirty = true;
            continue;
        }
        if (releases && event.enhanced) {
            const bool next_caps = (event.flags & 64) != 0;
            const bool next_num = (event.flags & 128) != 0;
            dirty |= caps != next_caps || num != next_num;
            caps = next_caps;
            num = next_num;
        }

        if (settings.show_text && event.phase != Phase::release) {
            const auto previous_size = typed.size();
            update_text(typed, event);
            dirty |= previous_size != typed.size() || typed.size() == 2048;
        }
        if (!KeyStates::supports(event.code)) continue;
        auto& state = states[event.code];
        const bool held = releases && event.enhanced;
        const auto time = Clock::now();
        if (event.phase == Phase::release) {
            if (state.held) {
                state.held = false;
                state.afterglow = true;
                state.until = settings.release_effect ?
                    time + std::chrono::milliseconds(settings.release_ms) : Clock::time_point{};
                dirty = true;
            }
        } else if (held) {
            dirty |= !state.held;
            state.held = true;
            state.afterglow = false;
            state.until = {};
        } else {
            state.afterglow = false;
            state.until = time + std::chrono::milliseconds(settings.flash_ms);
            dirty = true;
        }
        if (settings.particles && event.phase == Phase::press) state.pulse = time;
    }
    return EXIT_SUCCESS;
}

}

int main(int argc, char** argv) {
    try {
        for (int i = 1; i < argc; ++i) {
            const std::string_view option = argv[i];
            if (option == "--help" || option == "-h") {
                help();
                return EXIT_SUCCESS;
            }
        }
        const char* term = std::getenv("TERM");
        if (!term || std::string_view(term).empty() || std::string_view(term) == "dumb" ||
            !isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) {
            throw std::runtime_error("kbd needs an interactive terminal");
        }

        const auto directory = config_dir();
        ensure_config(directory);
        auto settings = load_settings(directory);
        for (int i = 1; i < argc; ++i) {
            const std::string_view option = argv[i];
            if (option == "--layout" && i + 1 < argc) set_layout(settings, argv[++i]);
            else if (option == "--theme" && i + 1 < argc) set_theme(settings, argv[++i]);
            else if (option == "--legacy") settings.enhanced_input = false;
            else throw std::runtime_error("Invalid argument " + std::string(option));
        }

        std::setlocale(LC_ALL, "");
        initscr();
        raw();
        noecho();
        curs_set(0);
        const bool default_colors = has_colors() && start_color() == OK && use_default_colors() == OK;
        refresh();

        const bool enhanced = settings.enhanced_input;
        if (enhanced) std::fputs(enable_input.data(), stdout);
        std::fputs(enable_focus.data(), stdout);
        std::fflush(stdout);
        struct sigaction action{};
        action.sa_handler = request_stop;
        sigemptyset(&action.sa_mask);
        sigaction(SIGTERM, &action, nullptr);
        sigaction(SIGINT, &action, nullptr);
        const auto cleanup = [enhanced] {
            std::fputs(disable_focus.data(), stdout);
            if (enhanced) std::fputs(disable_input.data(), stdout);
            std::fflush(stdout);
            endwin();
        };
        try {
            const auto result = key_loop(std::move(settings), directory, default_colors);
            cleanup();
            return result;
        } catch (...) {
            cleanup();
            throw;
        }
    } catch (const std::exception& error) {
        std::cerr << "kbd: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
