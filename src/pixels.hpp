#pragma once

#include <compare>
#include <map>
#include <vector>

namespace kbd {

inline constexpr int graphics_probe_id = 753000;

enum class GraphicsState { untested, probing, available, unavailable };

class Pixels {
public:
    ~Pixels();
    void probe();
    bool reply(int id, bool okay);
    bool available() const { return state == GraphicsState::available; }
    void reset();

    void begin_frame(int columns, int rows);
    void add_key(int x, int y, int width, int height, int travel, bool down, int face, int edge,
                 int radius_percent, int shadow_percent);
    void present();

private:
    struct Sprite {
        int width;
        int height;
        int travel;
        int face;
        int edge;
        int radius_percent;
        int shadow_percent;
        bool down;
        auto operator<=>(const Sprite&) const = default;
    };

    struct Placement {
        int id;
        int x;
        int y;
        int columns;
        int rows;
        bool operator==(const Placement&) const = default;
    };

    int upload(const Sprite& sprite);
    GraphicsState state = GraphicsState::untested;
    int cell_width = 8;
    int cell_height = 16;
    int next_id = graphics_probe_id + 1;
    std::map<Sprite, int> sprites;
    std::vector<Placement> frame;
    std::vector<Placement> shown;
};

}
