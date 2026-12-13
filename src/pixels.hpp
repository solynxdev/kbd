#pragma once

#include <compare>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace kbd {

inline constexpr int graphics_probe_id = 753000;

enum class GraphicsState { untested, probing, available, unavailable };

struct PixelCap {
    int width;
    int height;
    int travel;
    int face;
    int edge;
    int ink;
    int radius_percent;
    int shadow_percent;
    bool down;
    bool underlined;
    std::wstring label;
    auto operator<=>(const PixelCap&) const = default;
};

class Pixels {
public:
    Pixels();
    ~Pixels();
    void probe();
    bool reply(int id, bool okay);
    bool available() const { return state == GraphicsState::available; }
    bool has_glyph(wchar_t symbol) const;
    void reset();

    void begin_frame(int columns, int rows);
    void add_key(int x, int y, PixelCap cap);
    void present();

private:
    struct Font;

    struct Placement {
        int id;
        int x;
        int y;
        int columns;
        int rows;
        bool operator==(const Placement&) const = default;
    };

    int upload(const PixelCap& cap);
    GraphicsState state = GraphicsState::untested;
    int cell_width = 8;
    int cell_height = 16;
    int next_id = graphics_probe_id + 1;
    std::unique_ptr<Font> font;
    std::map<PixelCap, int> sprites;
    std::vector<Placement> frame;
    std::vector<Placement> shown;
};

}
