#include "menu.hpp"
#include "pixels.hpp"
#include "screen.hpp"

#include <array>
#include <cwchar>

namespace kbd {
namespace {

constexpr std::array logo{
    R"( _     _         _ )",
    R"(| | __| |__   __| |)",
    R"(| |/ /| '_ \ / _` |)",
    R"(|   < | |_) | (_| |)",
    R"(|_|\_\|_.__/ \__,_|)"
};

constexpr std::array<std::string_view, 4> corner_names{"off", "stepped", "outline", "pixels"};

struct Option {
    std::string_view label;
    bool Settings::* toggle = nullptr;
    int Settings::* number = nullptr;
    int low = 0;
    int high = 0;
    int step = 1;
    bool corners = false;
    std::string_view suffix{};
    bool font_choice = false;
    bool cursor_choice = false;
    bool color_choice = false;
};

constexpr std::array options{
    Option{"Layout"}, Option{"Theme"}, Option{"Fn key"},
    Option{"Background", &Settings::terminal_background},
    Option{"Shift legends", &Settings::shift_layer},
    Option{"Unicode", &Settings::unicode},
    Option{.label = "Rounded corners", .corners = true},
    Option{.label = "Pixel radius", .number = &Settings::pixel_radius,
           .high = max_pixel_radius, .step = 5, .suffix = "%"},
    Option{.label = "Shadow depth", .number = &Settings::shadow_depth,
           .high = max_shadow_depth, .step = 5, .suffix = "%"},
    Option{.label = "Pixel motion", .number = &Settings::pixel_motion_ms,
           .high = max_pixel_motion, .step = 10, .suffix = " ms"},
    Option{.label = "Pixel font", .font_choice = true},
    Option{.label = "Pixel font size", .number = &Settings::pixel_font_size, .low = min_pixel_font_size,
           .high = max_pixel_font_size, .step = 5, .suffix = "%"},
    Option{"Release effect", &Settings::release_effect},
    Option{"Release time", nullptr, &Settings::release_ms, 20, 500, 10},
    Option{"Animation fps", nullptr, &Settings::animation_fps, 15, 120, 5},
    Option{"Outer padding", nullptr, &Settings::padding, 0, 8},
    Option{"Key spacing", nullptr, &Settings::key_gap, 0, 4},
    Option{"Typed text", &Settings::show_text},
    Option{.label = "Typing cursor", .cursor_choice = true},
    Option{.label = "Cursor color", .color_choice = true},
    Option{"Cursor blink", &Settings::cursor_blink},
    Option{"Status line", &Settings::show_status},
    Option{"Input (restart)", &Settings::enhanced_input},
    Option{"Legacy flash", nullptr, &Settings::flash_ms, 30, 500, 10}
};

std::string_view on_off(bool value) {
    return value ? "on" : "off";
}

std::string value(const Settings& settings, int index) {
    if (index == 0) return std::string(preset_names[settings.preset]);
    if (index == 1) return settings.themes[settings.theme].name;
    if (index == 2) return std::string(fn_name(settings.fn_key));
    const auto& option = options[index];
    if (option.corners) return std::string(corner_names[static_cast<int>(settings.corners)]);
    if (option.font_choice) return settings.pixel_font == "auto" ? "Auto" : settings.pixel_font;
    if (option.cursor_choice) return std::string(typing_cursor_names[static_cast<int>(settings.typing_cursor)]);
    if (option.color_choice) return cursor_color_name(settings);
    if (option.toggle == &Settings::terminal_background) {
        return settings.terminal_background ? "terminal" : "theme";
    }
    if (option.toggle) return std::string(on_off(settings.*option.toggle));
    auto result = std::to_string(settings.*option.number);
    result += option.suffix;
    return result;
}

struct Clipped {
    std::string_view text;
    int columns;
};

Clipped clip(std::string_view label, int limit) {
    std::mbstate_t state{};
    std::size_t bytes = 0;
    int columns = 0;
    while (bytes < label.size()) {
        wchar_t glyph = 0;
        const auto size = std::mbrtowc(&glyph, label.data() + bytes, label.size() - bytes, &state);
        if (size == 0 || size > label.size() - bytes) break;
        const int width = wcwidth(glyph);
        if (width < 0 || columns + width > limit) break;
        bytes += size;
        columns += width;
    }
    return {label.substr(0, bytes), columns};
}

void draw_clipped(int row, int x, Clipped label, int style) {
    if (label.text.empty()) return;
    attrset(style);
    mvaddnstr(row, x, label.text.data(), static_cast<int>(label.text.size()));
}

void centered(int row, std::string_view label, int style) {
    const auto shown = clip(label, COLS);
    draw_clipped(row, (COLS - shown.columns) / 2, shown, style);
}

bool edit_color(Menu& menu, Settings& settings, const Event& event) {
    if (event.code == 27) {
        menu.editing_color = false;
        menu.message.clear();
        return false;
    }
    if (event.code == '\n') {
        try {
            set_cursor_color(settings, menu.color_entry);
            menu.editing_color = false;
            menu.message.clear();
            return true;
        } catch (const std::runtime_error& error) {
            menu.message = error.what();
            return false;
        }
    }
    if (event.code == KEY_BACKSPACE) {
        if (!menu.color_entry.empty()) menu.color_entry.pop_back();
    } else if (event.code == KEY_DC) {
        menu.color_entry.clear();
    } else if (!(event.flags & 62)) {
        const auto append = [&](wchar_t glyph) {
            if (menu.color_entry.size() == 7) return;
            if (glyph >= 'A' && glyph <= 'Z') glyph += 'a' - 'A';
            if (glyph == '#' || (glyph >= '0' && glyph <= '9') || (glyph >= 'a' && glyph <= 'z')) {
                menu.color_entry += static_cast<char>(glyph);
            }
        };
        if (event.text_size) {
            for (std::size_t i = 0; i < event.text_size; ++i) append(event.text[i]);
        } else if (event.logical >= 32 && event.logical <= 126) {
            const auto glyph = static_cast<char>(event.logical);
            append(event.enhanced && (event.flags & shift_modifier) ? shifted_char(glyph) : glyph);
        }
    }
    menu.message.clear();
    return false;
}

}

void draw_menu(const Menu& menu, const Settings& settings, int page, int muted, int selected) {
    if (LINES < 7 || COLS < 24) {
        const int y = std::max(0, (LINES - 2) / 2);
        centered(y, "Terminal too small", page);
        centered(y + 1, "Esc closes menu", muted);
        return;
    }
    const int width = std::min(COLS, 34);
    const int x = (COLS - width) / 2;
    const int gap = LINES >= 14 ? 1 : 0;
    const bool large_logo = LINES >= 16;
    const int logo_rows = large_logo ? static_cast<int>(logo.size()) : 1;
    const int header = logo_rows + gap + 1 + gap;
    const int footer_rows = menu.credits ? 1 : 3;
    const int total = menu.credits ? 3 : static_cast<int>(options.size());
    const int visible = std::min(total, LINES - header - footer_rows);
    const int y = (LINES - header - visible - footer_rows) / 2;
    const int start = y + header;
    const int footer = start + visible;
    if (large_logo) {
        for (int i = 0; i < logo_rows; ++i) centered(y + i, logo[i], page);
    } else {
        centered(y, "kbd", page);
    }
    centered(y + logo_rows + gap, menu.credits ? "settings   [ credits ]" : "[ settings ]   credits",
             page);
    if (menu.credits) {
        centered(start, "kbd by solynxdev", page);
        centered(start + 1, "Inspired by Monkeytype", muted);
        centered(start + 2, "Built with ncurses", muted);
        centered(footer, "Tab switch   Esc close", muted);
    } else {
        const int first = std::clamp(menu.selected - visible / 2, 0, total - visible);
        const int label_width = std::min(18, width - 12);
        const int value_width = width - label_width - 4;
        for (int line = 0; line < visible; ++line) {
            const int index = first + line;
            const bool active = index == menu.selected;
            put(start + line, x, active ? ">" : " ", active ? selected : muted);
            put(start + line, x + 2, options[index].label.substr(0, label_width),
                active ? selected : page);
            const auto setting = active && menu.editing_color ? menu.color_entry + "_" :
                                 value(settings, index);
            const auto shown = clip(setting, value_width);
            draw_clipped(start + line, x + width - shown.columns, shown, active ? selected : muted);
        }
        const bool font_selected = options[menu.selected].font_choice;
        const bool color_selected = options[menu.selected].color_choice;
        const bool show_font_name = font_selected && menu.message.empty() &&
                                    static_cast<int>(settings.pixel_font.size()) > value_width;
        if (menu.editing_color) {
            centered(footer, menu.message.empty() ? "theme or #RRGGBB" : menu.message, muted);
            centered(footer + 1, "Enter apply   Esc cancel", muted);
        } else {
            centered(footer, show_font_name ? settings.pixel_font : menu.message, muted);
            centered(footer + 1, color_selected ? "Enter edit   S save" : "Arrows edit   S save", muted);
            centered(footer + 2, "Tab switch   Esc close", muted);
        }
    }
}

bool handle_menu(Menu& menu, Settings& settings, const Event& event,
                 const std::filesystem::path& directory) {
    if (event.phase == Phase::release) return false;
    if (menu.editing_color) return edit_color(menu, settings, event);
    if (event.code == 27) {
        menu.open = false;
        return false;
    }
    if (event.code == '\t' && event.phase == Phase::press) {
        menu.credits = !menu.credits;
        return false;
    }
    if (menu.credits) return false;
    if ((event.logical == 's' || event.logical == 'S') &&
        !(event.flags & 62) && event.phase == Phase::press) {
        try {
            save_settings(directory, settings);
            menu.message = "Saved config.conf";
        } catch (const std::exception& error) {
            menu.message = error.what();
        }
        return false;
    }
    const int count = static_cast<int>(options.size());
    if (event.code == KEY_UP || event.code == KEY_DOWN) {
        menu.selected = (menu.selected + (event.code == KEY_UP ? -1 : 1) + count) % count;
        return false;
    }
    if (event.code != KEY_LEFT && event.code != KEY_RIGHT && event.code != '\n' &&
        event.code != ' ') return false;
    const int step = event.code == KEY_LEFT ? -1 : 1;
    if (menu.selected == 0) {
        const int size = static_cast<int>(preset_names.size());
        settings.preset = static_cast<Preset>((settings.preset + step + size) % size);
    } else if (menu.selected == 1) {
        const int size = static_cast<int>(settings.themes.size());
        settings.theme = static_cast<std::size_t>((static_cast<int>(settings.theme) + step + size) % size);
    } else if (menu.selected == 2) {
        constexpr std::array<int, 5> keys{0, kbd::menu, right_alt, right_super, right_ctrl};
        const int index = static_cast<int>(std::ranges::find(keys, settings.fn_key) - keys.begin());
        const int size = static_cast<int>(keys.size());
        settings.fn_key = keys[(index + step + size) % size];
    } else {
        const auto& option = options[menu.selected];
        if (option.font_choice) {
            const auto& fonts = pixel_fonts();
            const auto found = std::ranges::find(fonts, settings.pixel_font);
            const int size = static_cast<int>(fonts.size());
            const int index = found == fonts.end() ? (step < 0 ? 0 : -1) :
                              static_cast<int>(found - fonts.begin());
            settings.pixel_font = fonts[(index + step + size) % size];
        } else if (option.cursor_choice) {
            const int size = static_cast<int>(typing_cursor_names.size());
            settings.typing_cursor = static_cast<TypingCursor>(
                (static_cast<int>(settings.typing_cursor) + step + size) % size);
        } else if (option.color_choice) {
            if (step > 0) {
                menu.editing_color = true;
                menu.color_entry.clear();
            }
        } else if (option.corners) {
            const int size = static_cast<int>(corner_names.size());
            settings.corners = static_cast<KeyCorners>((static_cast<int>(settings.corners) + step + size) % size);
        } else if (option.toggle) settings.*option.toggle = !(settings.*option.toggle);
        else settings.*option.number = std::clamp(settings.*option.number + step * option.step,
                                                  option.low, option.high);
    }
    menu.message = options[menu.selected].toggle == &Settings::enhanced_input ?
        "Input change takes effect on restart" : "";
    return true;
}

}
