#include "cover.hpp"
#include "text_util.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_ONLY_BMP
#define STBI_ONLY_GIF
#define STBI_NO_STDIO
#include "stb_image.h"

namespace viradio {

void centre_crop_resize(const uint8_t* src, uint32_t src_w, uint32_t src_h,
                        uint32_t target, std::vector<uint8_t>& dst)
{
    if (!src || src_w == 0 || src_h == 0 || target == 0) {
        dst.clear();
        return;
    }
    dst.assign(static_cast<size_t>(target) * target * 4u, 0);
    const uint32_t side = std::min(src_w, src_h);
    const uint32_t crop_x = (src_w - side) / 2;
    const uint32_t crop_y = (src_h - side) / 2;
    for (uint32_t y = 0; y < target; ++y) {
        // Box-filter footprint for downscaling (when source is larger than
        // target) or a single bilinear sample when upscaling.
        const double sy0 = crop_y + (static_cast<double>(y) * side) / target;
        const double sy1 = crop_y + (static_cast<double>(y + 1) * side) / target;
        for (uint32_t x = 0; x < target; ++x) {
            const double sx0 = crop_x + (static_cast<double>(x) * side) / target;
            const double sx1 = crop_x + (static_cast<double>(x + 1) * side) / target;
            double sums[4] = {0, 0, 0, 0};
            double weight = 0.0;
            const int iy0 = static_cast<int>(std::floor(sy0));
            const int iy1 = std::max(iy0 + 1, static_cast<int>(std::ceil(sy1)));
            const int ix0 = static_cast<int>(std::floor(sx0));
            const int ix1 = std::max(ix0 + 1, static_cast<int>(std::ceil(sx1)));
            for (int sy = iy0; sy < iy1; ++sy) {
                const double y0 = std::max(static_cast<double>(sy), sy0);
                const double y1 = std::min(static_cast<double>(sy + 1), sy1);
                if (y1 <= y0)
                    continue;
                const int cy = std::clamp(sy, 0, static_cast<int>(src_h) - 1);
                for (int sx = ix0; sx < ix1; ++sx) {
                    const double x0 = std::max(static_cast<double>(sx), sx0);
                    const double x1 = std::min(static_cast<double>(sx + 1), sx1);
                    if (x1 <= x0)
                        continue;
                    const int cx = std::clamp(sx, 0, static_cast<int>(src_w) - 1);
                    const double w = (x1 - x0) * (y1 - y0);
                    const uint8_t* p = src + (static_cast<size_t>(cy) * src_w + cx) * 4u;
                    for (int c = 0; c < 4; ++c)
                        sums[c] += p[c] * w;
                    weight += w;
                }
            }
            uint8_t* out = dst.data() + (static_cast<size_t>(y) * target + x) * 4u;
            if (weight <= 0.0) {
                // Degenerate (tiny source): sample nearest pixel.
                const uint32_t cx = std::min(src_w - 1, static_cast<uint32_t>((sx0 + sx1) * 0.5));
                const uint32_t cy = std::min(src_h - 1, static_cast<uint32_t>((sy0 + sy1) * 0.5));
                std::memcpy(out, src + (static_cast<size_t>(cy) * src_w + cx) * 4u, 4);
            } else {
                for (int c = 0; c < 4; ++c) {
                    const double v = sums[c] / weight;
                    out[c] = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(v)), 0, 255));
                }
            }
        }
    }
}

bool decode_cover_square(const std::string& utf8_path, uint32_t target_size,
                         std::vector<uint8_t>& rgba_out, uint32_t& size_out,
                         std::string& error)
{
    rgba_out.clear();
    size_out = 0;
    target_size = std::clamp(target_size, 1u, 2048u);
    std::error_code ec;
    const auto fs_path = path_from_utf8(utf8_path);
    const auto file_size = std::filesystem::file_size(fs_path, ec);
    if (ec) {
        error = "cannot stat cover file";
        return false;
    }
    constexpr uint64_t kMaxFileBytes = 64ull * 1024 * 1024;
    if (file_size == 0 || file_size > kMaxFileBytes) {
        error = "cover file is empty or too large";
        return false;
    }
    std::vector<uint8_t> bytes(static_cast<size_t>(file_size));
    {
        std::ifstream in(fs_path, std::ios::binary);
        if (!in) {
            error = "cannot open cover file";
            return false;
        }
        in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (static_cast<size_t>(in.gcount()) != bytes.size()) {
            error = "cannot read cover file";
            return false;
        }
    }
    int w = 0, h = 0, comp = 0;
    if (!stbi_info_from_memory(bytes.data(), static_cast<int>(bytes.size()), &w, &h, &comp)) {
        error = "unsupported or corrupt cover image";
        return false;
    }
    if (w <= 0 || h <= 0 || w > 8192 || h > 8192 || static_cast<int64_t>(w) * h > 100'000'000) {
        error = "cover dimensions are out of range";
        return false;
    }
    int comp_out = 0;
    unsigned char* pixels = stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()),
                                                  &w, &h, &comp_out, 4);
    if (!pixels || w <= 0 || h <= 0) {
        error = "cover image could not be decoded";
        if (pixels)
            stbi_image_free(pixels);
        return false;
    }
    centre_crop_resize(pixels, static_cast<uint32_t>(w), static_cast<uint32_t>(h),
                       target_size, rgba_out);
    stbi_image_free(pixels);
    size_out = target_size;
    return true;
}

CoverImage make_default_cover(uint32_t size)
{
    size = std::clamp(size, 16u, 2048u);
    CoverImage cover;
    cover.width = size;
    cover.height = size;
    cover.source = "default";
    cover.is_default = true;
    cover.rgba.assign(static_cast<size_t>(size) * size * 4u, 255);
    const double half = size * 0.5;
    for (uint32_t y = 0; y < size; ++y) {
        for (uint32_t x = 0; x < size; ++x) {
            const double dx = (x + 0.5) - half;
            const double dy = (y + 0.5) - half;
            const double r = std::sqrt(dx * dx + dy * dy) / half; // 0 centre .. 1 edge
            // Deep violet to navy gradient.
            double cr = 22 + 46 * (1.0 - r) + 18 * (static_cast<double>(y) / size);
            double cg = 20 + 14 * (1.0 - r) + 10 * (static_cast<double>(x) / size);
            double cb = 48 + 78 * (1.0 - r);
            // Vinyl grooves and centre label.
            if (r < 0.94) {
                const double groove = 0.5 + 0.5 * std::cos(r * 70.0);
                const double shade = 0.72 + 0.20 * groove;
                cr *= shade; cg *= shade; cb *= shade;
            } else if (r < 0.97) {
                cr = 210; cg = 180; cb = 250;
            }
            if (r < 0.20) {
                const double t = r / 0.20;
                cr = 236 - 30 * t; cg = 108 + 30 * t; cb = 160 + 40 * t;
            }
            if (r >= 0.20 && r < 0.225) {
                cr = 20; cg = 16; cb = 34;
            }
            uint8_t* p = cover.rgba.data() + (static_cast<size_t>(y) * size + x) * 4u;
            p[0] = static_cast<uint8_t>(std::clamp(cr, 0.0, 255.0));
            p[1] = static_cast<uint8_t>(std::clamp(cg, 0.0, 255.0));
            p[2] = static_cast<uint8_t>(std::clamp(cb, 0.0, 255.0));
            p[3] = 255;
        }
    }
    return cover;
}

} // namespace viradio
