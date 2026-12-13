#include "settings.hpp"
#include "defaults.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <ncurses.h>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <unistd.h>

namespace kbd {
namespace {

constexpr std::string_view example_theme =
    "# Enable with theme = paper. Use xterm palette indices (0–255) or #RRGGBB.\n"
    "# Use background = terminal to inherit the terminal background.\n"
    "background = 230\n"
    "cap = 223\n"
    "edge = 180\n"
    "text = 235\n"
    "muted = 238\n"
    "accent = 94\n"
    "ink = 230\n"
    "afterglow = 187\n";

std::string_view trim(std::string_view text) {
    constexpr auto space = " \t\r";
    const auto start = text.find_first_not_of(space);
    if (start == text.npos) {
        return {};
    }
    return text.substr(start, text.find_last_not_of(space) - start + 1);
}

template <typename ReadSetting>
void read_file(const std::filesystem::path& path, ReadSetting apply) {
    std::ifstream file(path);
    if (!file) {
        throw std::runtime_error("Cannot read " + path.string());
    }
    std::string line;
    int line_number = 0;
    while (std::getline(file, line)) {
        ++line_number;
        const auto content = trim(line);
        if (content.empty() || content.starts_with('#')) {
            continue;
        }
        const auto equals = content.find('=');
        try {
            if (equals == content.npos || content.find('#') < equals) {
                throw std::runtime_error("Expected name = value");
            }
            auto value = trim(content.substr(equals + 1));
            const auto comment = value.find('#', value.starts_with('#') ? 1 : 0);
            apply(trim(content.substr(0, equals)), trim(value.substr(0, comment)));
        } catch (const std::runtime_error& error) {
            throw std::runtime_error(path.string() + ":" + std::to_string(line_number) +
                                     ": " + error.what());
        }
    }
    if (file.bad()) {
        throw std::runtime_error("Cannot finish reading " + path.string());
    }
}

int integer(std::string_view value, int min, int max) {
    int result = 0;
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), result);
    if (error != std::errc{} || end != value.data() + value.size() || result < min || result > max) {
        throw std::runtime_error("Expected a number from " + std::to_string(min) + " to " +
                                 std::to_string(max));
    }
    return result;
}

ThemeColor theme_color(std::string_view value) {
    if (!value.starts_with('#')) return integer(value, 0, 255);
    value.remove_prefix(1);
    if (value.size() == 6) {
        unsigned int rgb = 0;
        const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), rgb, 16);
        if (error == std::errc{} && end == value.data() + value.size()) {
            return {static_cast<int>(rgb), true};
        }
    }
    throw std::runtime_error("Expected a hex color in #RRGGBB form");
}

bool boolean(std::string_view value) {
    if (value == "true") return true;
    if (value == "false") return false;
    throw std::runtime_error("Expected true or false");
}

int fn_code(std::string_view value) {
    if (value == "menu") return menu;
    if (value == "right_alt") return right_alt;
    if (value == "right_super") return right_super;
    if (value == "right_ctrl") return right_ctrl;
    if (value == "off") return 0;
    throw std::runtime_error("Unknown Fn position");
}

void create_file(const std::filesystem::path& path, std::string_view contents) {
    if (std::filesystem::exists(path)) return;
    auto temporary = (path.parent_path() / ".kbd-XXXXXX").string();
    const int fd = mkstemp(temporary.data());
    if (fd < 0) throw std::system_error(errno, std::generic_category(), path.string());
    while (!contents.empty()) {
        const auto count = write(fd, contents.data(), contents.size());
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) {
            const auto error = count < 0 ? errno : EIO;
            unlink(temporary.c_str());
            close(fd);
            throw std::system_error(error, std::generic_category(), path.string());
        }
        contents.remove_prefix(static_cast<std::size_t>(count));
    }
    if (close(fd) != 0) {
        const auto error = errno;
        unlink(temporary.c_str());
        throw std::system_error(error, std::generic_category(), path.string());
    }
    const int result = link(temporary.c_str(), path.c_str());
    const int error = errno;
    unlink(temporary.c_str());
    if (result != 0 && error != EEXIST) {
        throw std::system_error(error, std::generic_category(), path.string());
    }
}

}

std::filesystem::path config_dir() {
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    if (xdg && xdg[0] == '/') return std::filesystem::path(xdg) / "kbd";
    const char* home = std::getenv("HOME");
    if (home && home[0] == '/') return std::filesystem::path(home) / ".config/kbd";
    return {};
}

void ensure_config(const std::filesystem::path& directory) {
    if (directory.empty() || std::filesystem::exists(directory / "config.conf")) return;
    std::filesystem::create_directories(directory / "themes");
    create_file(directory / "themes/paper.conf", example_theme);
    create_file(directory / "config.conf", default_config);
}

void set_layout(Settings& settings, std::string_view value) {
    if (value.ends_with('%')) value.remove_suffix(1);
    if (value == "80" || value == "TKL") value = "tkl";
    constexpr std::array<std::string_view, 5> names{"60", "65", "75", "tkl", "100"};
    const auto match = std::ranges::find(names, value);
    if (match == names.end()) {
        throw std::runtime_error("Unknown layout " + std::string(value));
    }
    settings.preset = static_cast<Preset>(match - names.begin());
}

void set_theme(Settings& settings, std::string_view value) {
    const auto match = std::ranges::find(settings.themes, value, &Theme::name);
    if (match == settings.themes.end()) {
        throw std::runtime_error("Unknown theme " + std::string(value));
    }
    settings.theme = static_cast<std::size_t>(match - settings.themes.begin());
}

void set_cursor_color(Settings& settings, std::string_view value) {
    if (value == "theme") settings.cursor_color.reset();
    else if (value.starts_with('#')) settings.cursor_color = theme_color(value).value;
    else throw std::runtime_error("Enter theme or #RRGGBB");
}

std::string cursor_color_name(const Settings& settings) {
    if (!settings.cursor_color) return "theme";
    char hex[8];
    std::snprintf(hex, sizeof hex, "#%06x", static_cast<unsigned>(*settings.cursor_color));
    return hex;
}

std::string_view fn_name(int code) {
    switch (code) {
    case menu: return "menu";
    case right_alt: return "right_alt";
    case right_super: return "right_super";
    case right_ctrl: return "right_ctrl";
    default: return "off";
    }
}

void save_settings(const std::filesystem::path& directory, const Settings& settings) {
    if (directory.empty()) throw std::runtime_error("Config directory unavailable");
    std::filesystem::create_directories(directory / "themes");
    const auto path = directory / "config.conf";
    auto temporary = (directory / ".kbd-XXXXXX").string();
    const int fd = mkstemp(temporary.data());
    if (fd < 0) throw std::system_error(errno, std::generic_category(), "Cannot create config");
    close(fd);
    try {
        std::ofstream file(temporary);
        file << std::boolalpha
             << "layout = " << preset_names[settings.preset] << '\n'
             << "theme = " << settings.themes[settings.theme].name << '\n'
             << "background = " << (settings.terminal_background ? "terminal" : "theme") << '\n'
             << "unicode = " << settings.unicode << '\n'
             << "release_effect = " << settings.release_effect << '\n'
             << "input = " << (settings.enhanced_input ? "auto" : "legacy") << '\n'
             << "fn_key = " << fn_name(settings.fn_key) << '\n'
             << "flash_ms = " << settings.flash_ms << '\n'
             << "rounded = " << (settings.corners == KeyCorners::pixels ? "pixels" :
                                  settings.corners == KeyCorners::outline ? "outline" :
                                  settings.corners == KeyCorners::stepped ? "true" : "false") << '\n'
             << "pixel_radius = " << settings.pixel_radius << '\n'
             << "shadow_depth = " << settings.shadow_depth << '\n'
             << "pixel_motion_ms = " << settings.pixel_motion_ms << '\n'
             << "pixel_font = " << settings.pixel_font << '\n'
             << "pixel_font_size = " << settings.pixel_font_size << '\n'
             << "shift_layer = " << settings.shift_layer << '\n'
             << "show_text = " << settings.show_text << '\n'
             << "typing_cursor = " << typing_cursor_names[static_cast<int>(settings.typing_cursor)] << '\n'
             << "cursor_color = " << cursor_color_name(settings) << '\n'
             << "cursor_blink = " << settings.cursor_blink << '\n'
             << "show_status = " << settings.show_status << '\n'
             << "animation_fps = " << settings.animation_fps << '\n'
             << "release_ms = " << settings.release_ms << '\n'
             << "padding = " << settings.padding << '\n'
             << "key_gap = " << settings.key_gap << '\n';
        file.close();
        if (!file) throw std::runtime_error("Cannot write config");
        std::filesystem::rename(temporary, path);
    } catch (...) {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        throw;
    }
}

Settings load_settings(const std::filesystem::path& directory) {
    Settings settings;
    settings.themes = {
        {"ember", 235, 237, 236, 223, 249, 215, 234, 239, COLOR_YELLOW},
        {"moon", 235, 237, 236, 255, 249, 117, 234, 239, COLOR_CYAN},
        {"orchid", 235, 237, 236, 255, 249, 183, 234, 239, COLOR_MAGENTA},
        {"amber", 235, 237, 236, 230, 249, 221, 234, 239, COLOR_YELLOW},
        {"mono", 235, 237, 236, 255, 249, 255, 234, 239, -1}
    };
    if (directory.empty()) return settings;

    const auto theme_directory = directory / "themes";
    if (std::filesystem::exists(theme_directory)) {
        std::vector<std::filesystem::path> paths;
        for (const auto& entry : std::filesystem::directory_iterator(theme_directory)) {
            if (entry.path().extension() == ".conf" &&
                entry.is_regular_file()) paths.push_back(entry.path());
        }
        std::ranges::sort(paths);
        for (const auto& path : paths) {
            Theme theme = settings.themes.front();
            theme.name = path.stem().string();
            if (theme.name.empty() || theme.name.find_first_not_of(
                    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos) {
                throw std::runtime_error("Invalid theme filename " + path.string());
            }
            read_file(path, [&](auto name, auto value) {
                if (name == "background" && value == "terminal") {
                    theme.background = -1;
                    return;
                }
                const auto color = theme_color(value);
                if (name == "background") theme.background = color;
                else if (name == "cap") theme.cap = color;
                else if (name == "edge") theme.edge = color;
                else if (name == "text") theme.text = color;
                else if (name == "muted") theme.muted = color;
                else if (name == "accent") theme.accent = color;
                else if (name == "ink") theme.ink = color;
                else if (name == "afterglow") theme.afterglow = color;
                else throw std::runtime_error("Unknown theme setting " + std::string(name));
            });
            const auto match = std::ranges::find(settings.themes, theme.name, &Theme::name);
            if (match == settings.themes.end()) settings.themes.push_back(theme);
            else *match = theme;
        }
    }

    const auto path = directory / "config.conf";
    if (std::filesystem::exists(path)) {
        read_file(path, [&](auto name, auto value) {
            if (name == "layout") set_layout(settings, value);
            else if (name == "theme") set_theme(settings, value);
            else if (name == "background" && (value == "theme" || value == "terminal")) {
                settings.terminal_background = value == "terminal";
            }
            else if (name == "unicode") settings.unicode = boolean(value);
            else if (name == "release_effect") settings.release_effect = boolean(value);
            else if (name == "fn_key") settings.fn_key = fn_code(value);
            else if (name == "flash_ms") settings.flash_ms = integer(value, 30, 500);
            else if (name == "rounded") {
                if (value == "pixels") settings.corners = KeyCorners::pixels;
                else if (value == "outline") settings.corners = KeyCorners::outline;
                else settings.corners = boolean(value) ? KeyCorners::stepped : KeyCorners::square;
            }
            else if (name == "pixel_radius") settings.pixel_radius = integer(value, 0, max_pixel_radius);
            else if (name == "shadow_depth" || name == "pixel_shadow") {
                settings.shadow_depth = integer(value, 0, max_shadow_depth);
            }
            else if (name == "pixel_motion_ms") settings.pixel_motion_ms = integer(value, 0, max_pixel_motion);
            else if (name == "pixel_font" && !value.empty()) settings.pixel_font = value;
            else if (name == "pixel_font_size") {
                settings.pixel_font_size = integer(value, min_pixel_font_size, max_pixel_font_size);
            }
            else if (name == "particles") return; // Ignore this option in older config files.
            else if (name == "shift_layer") settings.shift_layer = boolean(value);
            else if (name == "show_text") settings.show_text = boolean(value);
            else if (name == "typing_cursor") {
                const auto match = std::ranges::find(typing_cursor_names, value);
                if (match == typing_cursor_names.end()) throw std::runtime_error("Unknown cursor shape");
                settings.typing_cursor = static_cast<TypingCursor>(match - typing_cursor_names.begin());
            }
            else if (name == "cursor_blink") settings.cursor_blink = boolean(value);
            else if (name == "cursor_color") set_cursor_color(settings, value);
            else if (name == "show_status") settings.show_status = boolean(value);
            else if (name == "animation_fps") settings.animation_fps = integer(value, 15, 120);
            else if (name == "release_ms") settings.release_ms = integer(value, 20, 500);
            else if (name == "padding") settings.padding = integer(value, 0, 8);
            else if (name == "key_gap") settings.key_gap = integer(value, 0, 4);
            else if (name == "input" && (value == "auto" || value == "legacy")) {
                settings.enhanced_input = value == "auto";
            } else throw std::runtime_error("Unknown setting or value for " + std::string(name));
        });
    }
    return settings;
}

}
