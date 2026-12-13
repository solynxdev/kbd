#pragma once

#include <array>
#include <string_view>
#include <vector>

namespace kbd {

struct Key {
    std::string_view label;
    int code;
    int width = 4;  // Quarter-key units
    int height = 1;
    int x = 0;
    int row = 0;
};

struct Layout {
    std::string_view name;
    int width;
    int rows;
    std::vector<Key> keys;
};

enum Preset { compact, extended, exploded, tkl, full };
inline constexpr std::array<std::string_view, 5> preset_names{
    "60%", "65%", "75%", "TKL", "100%"
};

Layout make_layout(Preset preset, int fn_key);
int base_key(int code);

}  // namespace kbd
