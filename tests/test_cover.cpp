#include "test_framework.hpp"

#include "core/cover.hpp"
#include "core/text_util.hpp"

#include <filesystem>
#include <fstream>

using namespace viradio;

namespace {
std::string fixture(const std::string& rel)
{
    return std::string(VIRADIO_SOURCE_DIR) + "/tests/fixtures/" + rel;
}
} // namespace

TEST(cover_jpg_decodes_and_is_centred_square)
{
    std::vector<uint8_t> rgba;
    uint32_t size = 0;
    std::string error;
    const bool ok = decode_cover_square(fixture("albums/01_夜航/cover.jpg"), 512, rgba, size, error);
    CHECK_MSG(ok, error);
    CHECK_EQ(size, 512u);
    CHECK_EQ(rgba.size(), 512u * 512u * 4u);
    if (rgba.size() >= 4) {
        // The fixture is a solid red 300x200 image; after a centre crop the
        // corners and centre must all be red (not stretched / letterboxed).
        CHECK(rgba[0] > 180);
        CHECK(rgba[1] < 90);
        CHECK(rgba[2] < 90);
        const size_t mid = (256u * 512u + 256u) * 4u;
        CHECK(rgba[mid] > 180);
        CHECK(rgba[mid + 1] < 90);
    }
    // Requesting 256 must downscale too.
    std::vector<uint8_t> small;
    uint32_t small_size = 0;
    CHECK(decode_cover_square(fixture("albums/01_夜航/cover.jpg"), 256, small, small_size, error));
    CHECK_EQ(small_size, 256u);
    CHECK_EQ(small.size(), 256u * 256u * 4u);
}

TEST(cover_png_decodes)
{
    std::vector<uint8_t> rgba;
    uint32_t size = 0;
    std::string error;
    CHECK(decode_cover_square(fixture("albums/02_晴天/cover.png"), 256, rgba, size, error));
    CHECK_EQ(size, 256u);
    if (rgba.size() >= 4) {
        CHECK(rgba[2] > 150); // blue
        CHECK(rgba[0] < 90);
    }
}

TEST(corrupt_cover_is_rejected)
{
    const auto path = std::filesystem::temp_directory_path() / "viradio_corrupt_cover.png";
    {
        std::ofstream out(path, std::ios::binary);
        out << "this is not an image";
    }
    std::vector<uint8_t> rgba;
    uint32_t size = 0;
    std::string error;
    CHECK(!decode_cover_square(path_to_utf8(path), 256, rgba, size, error));
    CHECK(!error.empty());
    std::error_code ec;
    std::filesystem::remove(path, ec);
}

TEST(centre_crop_takes_middle_columns)
{
    // 4x2 RGBA image: red | green | blue | white columns.
    std::vector<uint8_t> src(4 * 2 * 4);
    const uint8_t colors[4][4] = {
        {255, 0, 0, 255}, {0, 255, 0, 255}, {0, 0, 255, 255}, {255, 255, 255, 255}};
    for (int y = 0; y < 2; ++y)
        for (int x = 0; x < 4; ++x)
            for (int c = 0; c < 4; ++c)
                src[(static_cast<size_t>(y) * 4 + x) * 4 + c] = colors[x][c];
    std::vector<uint8_t> dst;
    centre_crop_resize(src.data(), 4, 2, 8, dst);
    CHECK_EQ(dst.size(), 8u * 8u * 4u);
    for (uint32_t y = 0; y < 8; ++y) {
        for (uint32_t x = 0; x < 8; ++x) {
            const uint8_t* p = &dst[(static_cast<size_t>(y) * 8 + x) * 4];
            // Middle two columns only: green and blue, never red or white.
            CHECK(!(p[0] > 200 && p[1] < 50 && p[2] < 50));
            CHECK(!(p[0] > 240 && p[1] > 240 && p[2] > 240));
            CHECK(p[3] == 255);
        }
    }
}

TEST(default_cover_is_generated_and_valid)
{
    const CoverImage a = make_default_cover(64);
    const CoverImage b = make_default_cover(64);
    CHECK(a.valid());
    CHECK_EQ(a.width, 64u);
    CHECK(a.is_default);
    CHECK_EQ(a.source, std::string("default"));
    CHECK(a.rgba == b.rgba); // deterministic
    // Not a flat colour (there is artwork).
    bool differs = false;
    for (size_t i = 0; i < a.rgba.size(); i += 4) {
        if (a.rgba[i] != a.rgba[0] || a.rgba[i + 1] != a.rgba[1] || a.rgba[i + 2] != a.rgba[2]) {
            differs = true;
            break;
        }
    }
    CHECK(differs);
}
