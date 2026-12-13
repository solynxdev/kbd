#include "menu.hpp"
#include "screen.hpp"

#include <array>

namespace kbd {
namespace {

constexpr std::array logo{
    R"( _     _         _ )",
    R"(| | __| |__   __| |)",
    R"(| |/ /| '_ \ / _` |)",
    R"(|   < | |_) | (_| |)",
    R"(|_|\_\|_.__/ \__,_|)"
};

struct Option {
    std::string_view label;
    bool Settings::* toggle = nullptr;
    int Settings::* number = nullptr;
    int low = 0;
    int high = 0;
    int step = 1;
};

constexpr std::array options{
    Option{"Layout"}, Option{"Theme"}, Option{"Fn key"},
    Option{"Shift legends", &Settings::shift_layer},
    Option{"Unicode", &Settings::unicode},
    Option{"Rounded corners", &Settings::rounded},
    Option{"Release effect", &Settings::release_effect},
    Option{"Release time", nullptr, &Settings::release_ms, 20, 500, 10},
    Option{"Particles", &Settings::particles},
    Option{"Animation fps", nullptr, &Settings::animation_fps, 15, 120, 5},
    Option{"Outer padding", nullptr, &Settings::padding, 0, 8},
    Option{"Key spacing", nullptr, &Settings::key_gap, 0, 4},
    Option{"Typed text", &Settings::show_text},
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
    if (option.toggle) return std::string(on_off(settings.*option.toggle));
    return std::to_string(settings.*option.number);
}

}

void draw_menu(const Menu& menu, const Settings& settings, int page, int muted, int selected) {
    if (LINES < 7 || COLS < 24) {
        put(0, 0, "Terminal too small", page);
        put(1, 0, "Esc closes menu", muted);
        return;
    }
    const int x = std::max(0, (COLS - 43) / 2);
    const int header = LINES >= 15 ? 6 : 1;
    const int y = std::max(0, (LINES - 25) / 2);
    if (header == 6) {
        for (std::size_t i = 0; i < logo.size(); ++i) {
            put(y + static_cast<int>(i), x, logo[i], page | A_BOLD);
        }
    } else {
        put(y, x, "kbd", page | A_BOLD);
    }
    put(y + header, x, menu.credits ? "settings   [ credits ]" : "[ settings ]   credits", page);
    const int start = y + header + 2;
    const int footer = LINES - 2;
    if (menu.credits) {
        put(start, x, "kbd by solynxdev", page);
        put(start + 1, x, "Monkeytype and Typeflo", muted);
        put(start + 2, x, "Built with ncurses and Kitty keyboard input", muted);
    } else {
        const int total = static_cast<int>(options.size());
        const int visible = std::clamp(footer - start - 1, 0, total);
        const int first = std::clamp(menu.selected - visible + 1, 0, total - visible);
        for (int line = 0; line < visible; ++line) {
            const int index = first + line;
            const bool active = index == menu.selected;
            put(start + line, x, active ? ">" : " ", active ? selected : muted);
            put(start + line, x + 2, options[index].label, active ? selected : page);
            put(start + line, x + 22, value(settings, index), active ? selected : muted);
        }
        put(footer - 1, x, menu.message, muted);
    }
    put(footer, x, "Tab switch   Esc close", muted);
    if (!menu.credits) put(footer + 1, x, "Arrows edit   S save", muted);
}

bool handle_menu(Menu& menu, Settings& settings, const Event& event,
                 const std::filesystem::path& directory) {
    if (event.phase == Phase::release) return false;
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
        if (option.toggle) settings.*option.toggle = !(settings.*option.toggle);
        else settings.*option.number = std::clamp(settings.*option.number + step * option.step,
                                                  option.low, option.high);
    }
    menu.message = menu.selected == 14 ? "Input change takes effect on restart" : "";
    return true;
}

}
