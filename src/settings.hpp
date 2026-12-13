#pragma once

#include "input.hpp"
#include "keyboard.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace kbd {

struct Theme {
    std::string name;
    short background;
    short cap;
    short edge;
    short text;
    short muted;
    short accent;
    short ink;
    short afterglow;
    short basic_accent;
};

struct Settings {
    Preset preset = compact;
    std::size_t theme = 0;
    bool terminal_background = false;
    bool unicode = true;
    bool release_effect = true;
    bool enhanced_input = true;
    bool rounded = true;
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
