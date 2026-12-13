#pragma once

#include "input.hpp"
#include "keyboard.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace kbd {

enum class KeyCorners { square, stepped, outline, pixels };
inline constexpr int max_pixel_radius = 200;
inline constexpr int max_shadow_depth = 100;
inline constexpr int max_pixel_motion = 500;

struct ThemeColor {
    int value;
    bool rgb;

    constexpr ThemeColor(int value, bool rgb = false) : value(value), rgb(rgb) {}
};

struct Theme {
    std::string name;
    ThemeColor background;
    ThemeColor cap;
    ThemeColor edge;
    ThemeColor text;
    ThemeColor muted;
    ThemeColor accent;
    ThemeColor ink;
    ThemeColor afterglow;
    short basic_accent;
};

struct Settings {
    Preset preset = compact;
    std::size_t theme = 0;
    bool terminal_background = false;
    bool unicode = true;
    bool release_effect = true;
    bool enhanced_input = true;
    KeyCorners corners = KeyCorners::stepped;
    int pixel_radius = 65;
    int shadow_depth = 33;
    int pixel_motion_ms = 90;
    std::string pixel_font = "auto";
    bool particles = false;
    bool shift_layer = true;
    bool show_text = true;
    bool show_status = false;
    int animation_fps = 60;
    int release_ms = 90;
    int padding = 1;
    int key_gap = 1;
    int fn_key = right_super;
    int flash_ms = 110;
    std::vector<Theme> themes;
};

std::filesystem::path config_dir();
void ensure_config(const std::filesystem::path& directory);
Settings load_settings(const std::filesystem::path& directory);
void set_layout(Settings& settings, std::string_view value);
void set_theme(Settings& settings, std::string_view value);
void save_settings(const std::filesystem::path& directory, const Settings& settings);
std::string_view fn_name(int code);

}
