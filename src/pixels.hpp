#pragma once

#include <chrono>
#include <compare>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace kbd {

inline constexpr int graphics_probe_id = 753000;

enum class GraphicsState { untested, probing, available, unavailable };

const std::vector<std::string>& pixel_fonts();

struct PixelCap {
    int width;
    int height;
    int face;
    int ink;
    int radius_percent;
    int font_percent;
    int font_columns;
    int font_rows;
    bool underlined;
    std::wstring label;
    int shadow_width = 0;
    int shadow_height = 0;
    int shadow_radius = -1;
    auto operator<=>(const PixelCap&) const = default;
};

class Pixels {
public:
    Pixels();
    ~Pixels();
    void probe();
    bool reply(int id, bool okay);
    bool set_terminal_font(std::string name);
    void select_font(std::string_view name);
    bool available() const { return state == GraphicsState::available; }
    bool has_glyph(wchar_t symbol) const;
    void reset();
    void resize();

    using Clock = std::chrono::steady_clock;
    void begin_frame(int columns, int rows, Clock::time_point now, int animation_ms);
    void add_key(int x, int y, PixelCap cap, int edge, int shadow_percent, bool down);
    void present();
    bool animating() const { return moving; }

private:
    struct Font;

    struct Placement {
        int id;
        int x;
        int y;
        int columns;
        int offset;
        int layer;
        int source_y = 0;
        bool operator==(const Placement&) const = default;
    };

    struct Motion {
        double from = 0;
        int target = 0;
        Clock::time_point started{};
    };
    double position(const Motion& motion) const;
    std::pair<int, int> face_size(const PixelCap& cap) const;
    bool load_font(bool fallback = true);
    int texture(PixelCap cap);
    void upload(const PixelCap& cap, int id);
    GraphicsState state = GraphicsState::untested;
    int placement_cell_width = 8;
    int placement_cell_height = 16;
    int next_id = graphics_probe_id + 1;
    int first_image_id = next_id;
    Clock::time_point last_error{};
    Clock::time_point frame_time{};
    int animation_ms = 0;
    bool moving = false;
    std::unique_ptr<Font> font;
    std::string preferred_font = "auto";
    std::string terminal_font;
    std::string environment_font;
    std::map<PixelCap, int> sprites;
    std::vector<std::pair<const PixelCap*, int>> uploads;
    std::vector<Placement> frame;
    std::vector<Placement> shown;
    std::vector<Motion> motions;
};

}
