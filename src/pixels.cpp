#include "pixels.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <sys/ioctl.h>
#include <unistd.h>
#ifdef KBD_HAVE_ZLIB
#include <zlib.h>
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

std::vector<unsigned char> raster(int width, int height, int travel, bool down,
                                  int face, int edge, double radius, int drop) {
    const int position = down ? drop : 0;
    const int rows = height + travel;
    std::vector<unsigned char> data(static_cast<std::size_t>(width) * rows * 4);
    for (int y = 0; y < rows; ++y) {
        for (int x = 0; x < width; ++x) {
            const int opacity = coverage(x, y - position, width, height, radius);
            int shadow = !down && drop != 0 && opacity < 255 ?
                         coverage(x, y - drop, width, height, radius) : 0;
            shadow = (shadow * (255 - opacity) + 127) / 255;
            const int alpha = opacity + shadow;
            if (alpha == 0) continue;
            const auto index = (static_cast<std::size_t>(y) * width + x) * 4;
            for (int channel = 0; channel < 3; ++channel) {
                const int shift = (2 - channel) * 8;
                const int fg = (face >> shift) & 255;
                const int bg = (edge >> shift) & 255;
                data[index + channel] = static_cast<unsigned char>(
                    (fg * opacity + bg * shadow + alpha / 2) / alpha);
            }
            data[index + 3] = static_cast<unsigned char>(alpha);
        }
    }
    return data;
}

}

Pixels::~Pixels() {
    reset();
}

void Pixels::probe() {
    if (state != GraphicsState::untested) return;
    state = GraphicsState::probing;
    std::printf("\033_Ga=q,i=%d,s=1,v=1,f=32,t=d;AAAAAA==\033\\", graphics_probe_id);
    std::fflush(stdout);
}

bool Pixels::reply(int id, bool okay) {
    if (state == GraphicsState::probing && id == graphics_probe_id) {
        state = okay ? GraphicsState::available : GraphicsState::unavailable;
        return okay;
    }
    if (available() && !okay && id > graphics_probe_id && id < next_id) {
        reset();
        state = GraphicsState::unavailable;
        return true;
    }
    return false;
}

void Pixels::reset() {
    if (!sprites.empty()) {
        for (const auto& entry : sprites) {
            std::printf("\033_Ga=d,d=I,i=%d,q=2\033\\", entry.second);
        }
        std::fflush(stdout);
    }
    sprites.clear();
    frame.clear();
    shown.clear();
}

void Pixels::begin_frame(int columns, int rows) {
    frame.clear();
    if (!available()) return;
    winsize size{};
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) != 0 ||
        size.ws_col != columns || size.ws_row != rows || size.ws_xpixel == 0 ||
        size.ws_ypixel == 0) return;
    const int width = std::clamp(size.ws_xpixel / columns, 6, 32);
    const int height = std::clamp(size.ws_ypixel / rows, 10, 64);
    if (width != cell_width || height != cell_height) {
        reset();
        cell_width = width;
        cell_height = height;
    }
}

void Pixels::add_key(int x, int y, int width, int height, int travel, bool down, int face, int edge,
                     int radius_percent, int shadow_percent) {
    const Sprite sprite{width, height, travel, face, edge, radius_percent, shadow_percent, down};
    const auto [entry, inserted] = sprites.try_emplace(sprite, 0);
    if (inserted) entry->second = upload(sprite);
    frame.push_back({entry->second, x, y, width, height + travel});
}

int Pixels::upload(const Sprite& sprite) {
    const int width = std::min(sprite.width * cell_width, 768);
    const int height = std::max(1, std::min(sprite.height * cell_height, 384));
    const int travel = sprite.travel == 0 ? 0 :
                       std::max(1, height * sprite.travel / sprite.height);
    const int drop = (travel * sprite.shadow_percent + 50) / 100;
    const double radius = std::min({width / 2.0, height / 2.0,
                                    width * sprite.radius_percent / (100.0 * sprite.width)});
    auto data = raster(width, height, travel, sprite.down, sprite.face, sprite.edge, radius, drop);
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
    const int id = next_id++;
    constexpr std::size_t chunk_size = 4096;
    for (std::size_t offset = 0; offset < encoded.size(); offset += chunk_size) {
        const auto length = std::min(chunk_size, encoded.size() - offset);
        const int more = offset + length < encoded.size();
        if (offset == 0) {
            std::printf("\033_Ga=t,f=32,t=d,s=%d,v=%d,i=%d,q=1%s,m=%d;",
                        width, height + travel, id, compression, more);
        } else {
            std::printf("\033_Gm=%d;", more);
        }
        std::fwrite(encoded.data() + offset, 1, length, stdout);
        std::fputs("\033\\", stdout);
    }
    return id;
}

void Pixels::present() {
    if (frame == shown) return;

    std::fputs("\033" "7", stdout);
    for (std::size_t i = 0; i < shown.size(); ++i) {
        if (i >= frame.size() || shown[i] != frame[i]) {
            std::printf("\033_Ga=d,d=i,i=%d,p=%zu,q=2\033\\", shown[i].id, i + 1);
        }
    }
    for (std::size_t i = 0; i < frame.size(); ++i) {
        const auto& placement = frame[i];
        if (i < shown.size() && shown[i] == placement) continue;
        std::printf("\033[%d;%dH\033_Ga=p,i=%d,p=%zu,c=%d,r=%d,z=-10,C=1,q=1\033\\",
                    placement.y + 1, placement.x + 1, placement.id, i + 1,
                    placement.columns, placement.rows);
    }
    std::fputs("\033" "8", stdout);
    std::fflush(stdout);
    shown = frame;
}

}
