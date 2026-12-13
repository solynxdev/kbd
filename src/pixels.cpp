#include "pixels.hpp"
#include "input.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <string>
#include <string_view>
#include <sys/ioctl.h>
#include <unistd.h>
#include <utility>
#ifdef KBD_HAVE_ZLIB
#include <zlib.h>
#endif
#ifdef KBD_HAVE_PIXEL_FONT
#include <fontconfig/fontconfig.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#endif

namespace kbd {
namespace {

constexpr char base64_table[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string base64(const std::vector<unsigned char>& bytes) {
    std::string result;
    result.reserve((bytes.size() + 2) / 3 * 4);
    for (std::size_t i = 0; i < bytes.size(); i += 3) {
        const bool second = i + 1 < bytes.size();
        const bool third = i + 2 < bytes.size();
        const unsigned value = (bytes[i] << 16) | (second ? bytes[i + 1] << 8 : 0) |
                               (third ? bytes[i + 2] : 0);
        result.push_back(base64_table[value >> 18]);
        result.push_back(base64_table[(value >> 12) & 63]);
        result.push_back(second ? base64_table[(value >> 6) & 63] : '=');
        result.push_back(third ? base64_table[value & 63] : '=');
    }
    return result;
}

int coverage(int x, int y, int width, int height, double radius) {
    const double dx = std::abs(x + 0.5 - width / 2.0) - (width / 2.0 - radius);
    const double dy = std::abs(y + 0.5 - height / 2.0) - (height / 2.0 - radius);
    if (dx <= 0 && dy <= 0) return 255;
    const double distance = std::hypot(std::max(0.0, dx), std::max(0.0, dy));
    return static_cast<int>(std::clamp(radius + 0.5 - distance, 0.0, 1.0) * 255 + 0.5);
}

double corner_radius(const PixelCap& cap, int width, int height) {
    return std::min({width / 2.0, height / 2.0,
                     width * cap.radius_percent / (100.0 * cap.width)});
}

std::vector<unsigned char> raster(int width, int height, int face, double radius, bool shadow) {
    std::vector<unsigned char> data(static_cast<std::size_t>(width) * height * 4);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const int alpha = shadow ? coverage(x, y + height, width, height * 2, radius) :
                                       coverage(x, y, width, height, radius);
            if (alpha == 0) continue;
            const auto index = (static_cast<std::size_t>(y) * width + x) * 4;
            for (int channel = 0; channel < 3; ++channel) {
                const int shift = (2 - channel) * 8;
                data[index + channel] = static_cast<unsigned char>((face >> shift) & 255);
            }
            data[index + 3] = static_cast<unsigned char>(alpha);
        }
    }
    return data;
}

}

const std::vector<std::string>& pixel_fonts() {
    static const auto fonts = [] {
        std::vector<std::string> names{"auto"};
#ifdef KBD_HAVE_PIXEL_FONT
        using Pattern = std::unique_ptr<FcPattern, decltype(&FcPatternDestroy)>;
        using Objects = std::unique_ptr<FcObjectSet, decltype(&FcObjectSetDestroy)>;
        using FontSet = std::unique_ptr<FcFontSet, decltype(&FcFontSetDestroy)>;
        const Pattern pattern(FcPatternCreate(), FcPatternDestroy);
        const Objects objects(FcObjectSetBuild(FC_FAMILY, FC_SPACING, nullptr), FcObjectSetDestroy);
        if (!pattern || !objects || !FcPatternAddBool(pattern.get(), FC_SCALABLE, FcTrue)) return names;
        const FontSet installed(FcFontList(nullptr, pattern.get(), objects.get()), FcFontSetDestroy);
        if (!installed) return names;
        for (int i = 0; i < installed->nfont; ++i) {
            const auto face = installed->fonts[i];
            int spacing = 0;
            FcChar8* family = nullptr;
            if (FcPatternGetInteger(face, FC_SPACING, 0, &spacing) != FcResultMatch ||
                spacing < FC_MONO || FcPatternGetString(face, FC_FAMILY, 0, &family) != FcResultMatch) {
                continue;
            }
            const std::string_view name(reinterpret_cast<const char*>(family));
            if (!name.empty() && name != "auto" && std::ranges::all_of(name, [](unsigned char c) {
                return c >= 32 && c != 127 && c != '#';
            })) names.emplace_back(name);
        }
        std::sort(names.begin() + 1, names.end());
        names.erase(std::unique(names.begin() + 1, names.end()), names.end());
#endif
        return names;
    }();
    return fonts;
}

struct Pixels::Font {
#ifdef KBD_HAVE_PIXEL_FONT
    FT_Library library = nullptr;
    FT_Face face = nullptr;

    ~Font() {
        if (face) FT_Done_Face(face);
        if (library) FT_Done_FreeType(library);
    }

    bool match_font(const std::string& name, bool exact) {
        using Pattern = std::unique_ptr<FcPattern, decltype(&FcPatternDestroy)>;
        const auto* value = reinterpret_cast<const FcChar8*>(name.c_str());
        const Pattern pattern(exact ? FcPatternCreate() : FcNameParse(value), FcPatternDestroy);
        if (exact && (!pattern || !FcPatternAddString(pattern.get(), FC_POSTSCRIPT_NAME, value))) {
            return false;
        }
        if (!pattern || !FcConfigSubstitute(nullptr, pattern.get(), FcMatchPattern)) return false;
        FcDefaultSubstitute(pattern.get());
        FcResult result;
        const Pattern match(FcFontMatch(nullptr, pattern.get(), &result), FcPatternDestroy);
        FcChar8* path = nullptr;
        if (!match || FcPatternGetString(match.get(), FC_FILE, 0, &path) != FcResultMatch) return false;
        if (exact) {
            FcChar8* postscript = nullptr;
            if (FcPatternGetString(match.get(), FC_POSTSCRIPT_NAME, 0, &postscript) != FcResultMatch ||
                name != reinterpret_cast<const char*>(postscript)) return false;
        }
        int index = 0;
        FcPatternGetInteger(match.get(), FC_INDEX, 0, &index);
        return FT_New_Face(library, reinterpret_cast<const char*>(path), index, &face) == 0;
    }

    bool load(const std::string& name, bool use_family, bool fallback = true) {
        if (FT_Init_FreeType(&library)) return false;
        if (!name.empty() && (match_font(name, true) || (use_family && match_font(name, false)))) {
            return true;
        }
        return fallback && match_font("monospace:scalable=true", false);
    }
    struct Bounds {
        int left = std::numeric_limits<int>::max();
        int top = std::numeric_limits<int>::max();
        int right = std::numeric_limits<int>::min();
        int bottom = std::numeric_limits<int>::min();
    };

    template <typename Place>
    void render_glyphs(std::wstring_view label, Place place) const {
        int pen = 0;
        for (const auto symbol : label) {
            if (FT_Load_Char(face, static_cast<FT_ULong>(symbol), FT_LOAD_RENDER | FT_LOAD_NO_BITMAP)) {
                continue;
            }
            const auto glyph = face->glyph;
            const auto& bitmap = glyph->bitmap;
            if (bitmap.width && bitmap.rows && bitmap.pixel_mode == FT_PIXEL_MODE_GRAY) {
                place(pen + glyph->bitmap_left, -glyph->bitmap_top, bitmap);
            }
            pen += static_cast<int>((glyph->advance.x + 32) / 64);
        }
    }

    void draw(std::vector<unsigned char>& pixels, int width, int height, int em,
              const PixelCap& cap) const {
        Bounds bounds;
        const int max_width = std::max(1, width - std::max(2, width / 10));
        const int max_height = std::max(1, height - 2);
        for (; em > 0; --em) {
            if (FT_Set_Pixel_Sizes(face, 0, static_cast<FT_UInt>(em))) return;
            bounds = {};
            render_glyphs(cap.label, [&bounds](int x, int y, const FT_Bitmap& bitmap) {
                bounds.left = std::min(bounds.left, x);
                bounds.top = std::min(bounds.top, y);
                bounds.right = std::max(bounds.right, x + static_cast<int>(bitmap.width));
                bounds.bottom = std::max(bounds.bottom, y + static_cast<int>(bitmap.rows));
            });
            if (bounds.left == std::numeric_limits<int>::max()) return;
            if (cap.underlined) bounds.bottom += 2;
            if (bounds.right - bounds.left <= max_width && bounds.bottom - bounds.top <= max_height) {
                break;
            }
        }
        if (em == 0) return;
        const int label_width = bounds.right - bounds.left;
        const int label_height = bounds.bottom - bounds.top;
        const int left = (width - label_width) / 2 - bounds.left;
        const int top = (height - label_height) / 2 - bounds.top;
        const auto paint = [&](int x, int y, int coverage) {
            if (!coverage) return;
            const auto index = (static_cast<std::size_t>(y) * width + x) * 4;
            const int remaining = (pixels[index + 3] * (255 - coverage) + 127) / 255;
            const int opacity = coverage + remaining;
            for (int channel = 0; channel < 3; ++channel) {
                const int ink = (cap.ink >> ((2 - channel) * 8)) & 255;
                pixels[index + channel] = static_cast<unsigned char>(
                    (ink * coverage + pixels[index + channel] * remaining + opacity / 2) / opacity);
            }
            pixels[index + 3] = static_cast<unsigned char>(opacity);
        };
        render_glyphs(cap.label, [&](int x, int y, const FT_Bitmap& bitmap) {
            const auto* source = bitmap.pitch < 0 ?
                bitmap.buffer - (static_cast<int>(bitmap.rows) - 1) * bitmap.pitch : bitmap.buffer;
            for (unsigned row = 0; row < bitmap.rows; ++row) {
                for (unsigned col = 0; col < bitmap.width; ++col) {
                    paint(left + x + static_cast<int>(col), top + y + static_cast<int>(row),
                          source[col]);
                }
                if (row + 1 < bitmap.rows) source += bitmap.pitch;
            }
        });
        if (cap.underlined) {
            for (int x = bounds.left; x < bounds.right; ++x) {
                paint(left + x, top + bounds.bottom - 1, 255);
            }
        }
    }
#endif
};

Pixels::Pixels() = default;

Pixels::~Pixels() {
    reset();
}

void Pixels::probe() {
    if (state != GraphicsState::untested) return;
#ifdef KBD_HAVE_PIXEL_FONT
    state = GraphicsState::probing;
    const char* override = std::getenv("KBD_PIXEL_FONT");
    if (override && *override) {
        environment_font = override;
    } else {
        std::printf("\033P+q%.*s\033\\", static_cast<int>(terminal_font_key.size()),
                    terminal_font_key.data());
    }
    std::printf("\033_Ga=q,i=%d,s=1,v=1,f=32,t=d;AAAAAA==\033\\", graphics_probe_id);
    std::fflush(stdout);
#else
    state = GraphicsState::unavailable;
#endif
}

bool Pixels::has_glyph(wchar_t symbol) const {
#ifdef KBD_HAVE_PIXEL_FONT
    return font && FT_Get_Char_Index(font->face, static_cast<FT_ULong>(symbol)) != 0;
#else
    (void)symbol;
    return false;
#endif
}

bool Pixels::reply(int id, bool okay) {
    if (state == GraphicsState::probing && id == graphics_probe_id) {
        state = GraphicsState::unavailable;
        if (okay && load_font()) state = GraphicsState::available;
        return available();
    }
    if (available() && !okay && id >= first_image_id && id < next_id) {
        reset();
        const auto now = Clock::now();
        if (last_error != Clock::time_point{} && now - last_error < std::chrono::milliseconds(500)) {
            state = GraphicsState::unavailable;
        }
        last_error = now;
        return true;
    }
    return false;
}

bool Pixels::set_terminal_font(std::string name) {
    if (name == terminal_font) return false;
    terminal_font = std::move(name);
    return available() && preferred_font == "auto" && environment_font.empty() && load_font(false);
}

void Pixels::select_font(std::string_view name) {
    if (name == preferred_font) return;
    preferred_font = name;
    if (font) load_font();
}

bool Pixels::load_font(bool fallback) {
#ifdef KBD_HAVE_PIXEL_FONT
    const bool manual = preferred_font != "auto";
    const auto& name = manual ? preferred_font : environment_font.empty() ? terminal_font :
                       environment_font;
    auto replacement = std::make_unique<Font>();
    if (!replacement->load(name, manual || !environment_font.empty(), fallback)) return false;
    reset();
    font = std::move(replacement);
    return true;
#else
    (void)fallback;
    return false;
#endif
}

void Pixels::reset() {
    if (!sprites.empty()) {
        for (const auto& entry : sprites) {
            std::printf("\033_Ga=d,d=I,i=%d,q=2\033\\", entry.second);
        }
        std::fflush(stdout);
    }
    first_image_id = next_id;
    uploads.clear();
    sprites.clear();
    frame.clear();
    shown.clear();
    motions.clear();
    moving = false;
}

void Pixels::resize() {
    reset();
    last_error = {};
    if (font) state = GraphicsState::available;
}

void Pixels::begin_frame(int columns, int rows, Clock::time_point now, int duration) {
    frame.clear();
    moving = false;
    frame_time = now;
    animation_ms = duration;
    if (!available()) return;
    winsize size{};
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) != 0 ||
        size.ws_col != columns || size.ws_row != rows || size.ws_xpixel == 0 ||
        size.ws_ypixel == 0) return;
    const int measured_width = std::max(1, size.ws_xpixel / columns);
    const int measured_height = std::max(1, size.ws_ypixel / rows);
    if (measured_width != placement_cell_width || measured_height != placement_cell_height) reset();
    placement_cell_width = measured_width;
    placement_cell_height = measured_height;
}

std::pair<int, int> Pixels::face_size(const PixelCap& cap) const {
    const int width = cap.width * placement_cell_width;
    const int height = cap.height * placement_cell_height;
    const double scale = std::min({1.0, 768.0 / width, 384.0 / height});
    const int raster_width = std::max(1, static_cast<int>(std::lround(width * scale)));
    const int raster_height = std::max(1, static_cast<int>(
        std::lround(height * raster_width / static_cast<double>(width))));
    return {raster_width, raster_height};
}

double Pixels::position(const Motion& motion) const {
    if (animation_ms == 0 || motion.from == motion.target) return motion.target;
    const auto elapsed = std::chrono::duration<double, std::milli>(frame_time - motion.started);
    const double progress = std::clamp(elapsed.count() / animation_ms, 0.0, 1.0);
    const double eased = progress * progress * (3 - 2 * progress);
    return std::lerp(motion.from, static_cast<double>(motion.target), eased);
}

int Pixels::texture(PixelCap cap) {
    const auto [entry, inserted] = sprites.try_emplace(std::move(cap), next_id);
    if (inserted) {
        uploads.emplace_back(&entry->first, next_id);
        ++next_id;
    }
    return entry->second;
}

void Pixels::add_key(int x, int y, PixelCap cap, int edge, int shadow_percent, bool down) {
    const int depth = (placement_cell_height * shadow_percent + 50) / 100;
    const auto index = frame.size() / 2;
    if (motions.size() <= index) motions.emplace_back();
    auto& motion = motions[index];
    const int target = down ? depth : 0;
    if (motion.target != target) {
        motion = {position(motion), target, frame_time};
    }
    const int offset = static_cast<int>(std::lround(position(motion)));
    moving |= animation_ms != 0 && motion.from != motion.target &&
              frame_time - motion.started < std::chrono::milliseconds(animation_ms);

    Placement shadow{};
    if (offset < depth) {
        const auto [width, height] = face_size(cap);
        const double scale = width / static_cast<double>(cap.width * placement_cell_width);
        const double radius = corner_radius(cap, width, height);
        const int radius_px = static_cast<int>(std::lround(radius / scale));
        const int strip_height = std::max(1, static_cast<int>(std::lround((radius_px + depth) * scale)));
        const int crop = std::min(strip_height - 1, static_cast<int>(std::lround(offset * scale)));
        const int top = cap.height * placement_cell_height - radius_px + offset;
        const int id = texture({.width = cap.width, .height = cap.height, .face = edge, .ink = edge,
                                .radius_percent = 0, .font_percent = 0, .font_columns = 0,
                                .font_rows = 0, .underlined = false, .label = {},
                                .shadow_width = width, .shadow_height = strip_height,
                                .shadow_radius = static_cast<int>(std::lround(radius))});
        // Crop from the top so the exposed base recedes with the face.
        shadow = {id, x, y + top / placement_cell_height, cap.width,
                  top % placement_cell_height, -12, crop};
    }
    frame.push_back(shadow);
    const int width = cap.width;
    frame.push_back({texture(std::move(cap)), x, y + offset / placement_cell_height, width,
                     offset % placement_cell_height, -10});
}

void Pixels::upload(const PixelCap& cap, int id) {
    const bool shadow = cap.shadow_radius >= 0;
    const auto [width, height] = shadow ? std::pair{cap.shadow_width, cap.shadow_height} : face_size(cap);
    const double radius = shadow ? cap.shadow_radius : corner_radius(cap, width, height);
    auto data = raster(width, height, cap.face, radius, shadow);
#ifdef KBD_HAVE_PIXEL_FONT
    if (!cap.label.empty()) {
        const int reference = std::min(cap.font_columns * placement_cell_width,
                                       cap.font_rows * placement_cell_height);
        const double scale = width / static_cast<double>(cap.width * placement_cell_width);
        const int font_size = std::clamp(static_cast<int>(reference * scale * cap.font_percent / 100), 1,
                                         2 * std::min(width, height));
        font->draw(data, width, height, font_size, cap);
    }
#endif
    const char* compression = "";
#ifdef KBD_HAVE_ZLIB
    uLongf size = compressBound(data.size());
    std::vector<unsigned char> compressed(size);
    if (compress2(compressed.data(), &size, data.data(), data.size(), Z_BEST_SPEED) == Z_OK &&
        size < data.size()) {
        compressed.resize(size);
        data.swap(compressed);
        compression = ",o=z";
    }
#endif
    const auto encoded = base64(data);
    constexpr std::size_t chunk_size = 4096;
    for (std::size_t offset = 0; offset < encoded.size(); offset += chunk_size) {
        const auto length = std::min(chunk_size, encoded.size() - offset);
        const int more = offset + length < encoded.size();
        if (offset == 0) {
            std::printf("\033_Ga=t,f=32,t=d,s=%d,v=%d,i=%d,q=1%s,m=%d;",
                        width, height, id, compression, more);
        } else {
            std::printf("\033_Gm=%d;", more);
        }
        std::fwrite(encoded.data() + offset, 1, length, stdout);
        std::fputs("\033\\", stdout);
    }
}

void Pixels::present() {
    for (const auto& [cap, id] : uploads) upload(*cap, id);
    uploads.clear();
    if (frame == shown) return;

    std::fputs("\033" "7", stdout);
    for (std::size_t i = 0; i < shown.size(); ++i) {
        if (shown[i].id && (i >= frame.size() || shown[i].id != frame[i].id)) {
            std::printf("\033_Ga=d,d=i,i=%d,p=%zu,q=2\033\\", shown[i].id, i + 1);
        }
    }
    for (std::size_t i = 0; i < frame.size(); ++i) {
        const auto& placement = frame[i];
        if (!placement.id || (i < shown.size() && shown[i] == placement)) continue;
        // A fixed row count would subtract the Y offset from the image's height.
        std::printf("\033[%d;%dH\033_Ga=p,i=%d,p=%zu,c=%d,Y=%d,z=%d,y=%d,C=1,q=1\033\\",
                    placement.y + 1, placement.x + 1, placement.id, i + 1,
                    placement.columns, placement.offset, placement.layer,
                    placement.source_y);
    }
    std::fputs("\033" "8", stdout);
    std::fflush(stdout);
    shown = frame;
}

}
