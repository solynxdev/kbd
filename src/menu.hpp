#pragma once

#include "settings.hpp"

namespace kbd {

struct Menu {
    bool open = false;
    bool credits = false;
    int selected = 0;
    std::string message;
    bool editing_color = false;
    std::string color_entry;
};

void draw_menu(const Menu& menu, const Settings& settings, int page, int muted, int selected);
bool handle_menu(Menu& menu, Settings& settings, const Event& event,
                 const std::filesystem::path& directory);

}
