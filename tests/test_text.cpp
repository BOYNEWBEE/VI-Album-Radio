#include "test_framework.hpp"

#include "core/scanner.hpp"
#include "core/text_util.hpp"

using namespace viradio;

TEST(natural_sort_orders_numbers_numerically)
{
    CHECK(natural_compare("track2", "track10") < 0);
    CHECK(natural_compare("track10", "track2") > 0);
    CHECK(natural_compare("01_a", "2_b") < 0);
    CHECK(natural_compare("a", "a") == 0);
    CHECK(natural_compare("A", "a") != 0); // raw-byte tie-break keeps a strict order
    CHECK(natural_compare("Track 2", "track 10") < 0); // case-insensitive
    CHECK(natural_compare("10", "10") == 0);
    CHECK(natural_compare("10a", "10b") < 0);
    CHECK(natural_compare("", "a") < 0);
}

TEST(display_name_strips_sort_prefix)
{
    CHECK_EQ(display_name_from_folder("02_晴天"), std::string("晴天"));
    CHECK_EQ(display_name_from_folder("1989"), std::string("1989"));
    CHECK_EQ(display_name_from_folder("01_夜航"), std::string("夜航"));
    CHECK_EQ(display_name_from_folder("001_"), std::string("001_"));
    CHECK_EQ(display_name_from_folder("no_prefix"), std::string("no_prefix"));
    CHECK_EQ(display_name_from_folder("3_three"), std::string("three"));
    CHECK_EQ(display_name_from_folder("1989_album"), std::string("album"));
}

TEST(track_sort_numbered_first_then_natural)
{
    std::vector<Track> tracks(5);
    tracks[0].filename = "10 - ten.mp3"; tracks[0].track_number = 10;
    tracks[1].filename = "b.mp3"; tracks[1].track_number = 0;
    tracks[2].filename = "02 - two.mp3"; tracks[2].track_number = 2;
    tracks[3].filename = "a10.mp3"; tracks[3].track_number = 0;
    tracks[4].filename = "a2.mp3"; tracks[4].track_number = 0;
    sort_tracks(tracks);
    CHECK_EQ(tracks[0].filename, std::string("02 - two.mp3"));
    CHECK_EQ(tracks[1].filename, std::string("10 - ten.mp3"));
    CHECK_EQ(tracks[2].filename, std::string("a2.mp3"));
    CHECK_EQ(tracks[3].filename, std::string("a10.mp3"));
    CHECK_EQ(tracks[4].filename, std::string("b.mp3"));
}

TEST(track_sort_same_number_falls_back_to_filename)
{
    std::vector<Track> tracks(3);
    tracks[0].filename = "z.mp3"; tracks[0].track_number = 1;
    tracks[1].filename = "10.mp3"; tracks[1].track_number = 1;
    tracks[2].filename = "2.mp3"; tracks[2].track_number = 1;
    sort_tracks(tracks);
    CHECK_EQ(tracks[0].filename, std::string("2.mp3"));
    CHECK_EQ(tracks[1].filename, std::string("10.mp3"));
    CHECK_EQ(tracks[2].filename, std::string("z.mp3"));
}

TEST(utf_conversions)
{
    const std::string latin = latin1_to_utf8("caf\xE9");
    CHECK(is_valid_utf8(latin));
    CHECK_EQ(latin, std::string("caf\xC3\xA9"));
    const uint8_t utf16le[] = {'A', 0, 0x2D, 0x4E}; // "A中" (U+4E2D)
    CHECK_EQ(utf16_to_utf8(utf16le, sizeof(utf16le), false), std::string("A\xE4\xB8\xAD"));
    const uint8_t bomle[] = {0xFF, 0xFE, 'H', 0, 'i', 0};
    CHECK_EQ(utf16_to_utf8(bomle, sizeof(bomle), true), std::string("Hi"));
    CHECK(is_valid_utf8("夜航"));
    CHECK(!is_valid_utf8("\xC3\x28"));
    CHECK_EQ(ascii_lower("AbC"), std::string("abc"));
    CHECK(ends_with_ci("cover.JPG", ".jpg"));
}
