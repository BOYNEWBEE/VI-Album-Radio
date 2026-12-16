#include "test_framework.hpp"

#include "core/tag_reader.hpp"
#include "core/text_util.hpp"

#include <cstring>

using namespace viradio;

namespace {
std::string fixture(const std::string& rel)
{
    return std::string(VIRADIO_SOURCE_DIR) + "/tests/fixtures/" + rel;
}
} // namespace

TEST(mp3_id3v2_fixture_tags)
{
    const TagInfo t = read_audio_tags(fixture("albums/01_夜航/01 - 沿海公路.mp3"), "mp3");
    CHECK(t.has_title);
    CHECK_EQ(t.title, std::string("沿海公路"));
    CHECK(t.has_artist);
    CHECK_EQ(t.artist, std::string("示例歌手"));
    CHECK_EQ(t.track_number, 1);
}

TEST(flac_vorbis_fixture_tags)
{
    const TagInfo t = read_audio_tags(fixture("albums/01_夜航/02 - 灯塔.flac"), "flac");
    CHECK(t.has_title);
    CHECK_EQ(t.title, std::string("灯塔"));
    CHECK_EQ(t.artist, std::string("示例歌手"));
    CHECK_EQ(t.track_number, 2);
}

TEST(wav_list_info_fixture_tags)
{
    const TagInfo t = read_audio_tags(fixture("albums/02_晴天/01 - 午后.wav"), "wav");
    CHECK(t.has_title);
    CHECK_EQ(t.title, std::string("午后"));
    CHECK(t.has_artist);
    CHECK_EQ(t.artist, std::string("晴天乐队"));
    CHECK_EQ(t.track_number, 1);
}

TEST(untagged_mp3_has_no_tags)
{
    const TagInfo t = read_audio_tags(fixture("edge/no-tags.mp3"), "mp3");
    CHECK(!t.has_title);
    CHECK(!t.has_artist);
    CHECK_EQ(t.track_number, 0);
    CHECK_EQ(file_stem_utf8(fixture("edge/no-tags.mp3")), std::string("no-tags"));
}

TEST(id3v2_encodings_and_vorbis_parser)
{
    // UTF-16LE TIT2 frame inside a minimal ID3v2.3 tag.
    uint8_t tag[10 + 10 + 8] = {};
    std::memcpy(tag, "ID3", 3);
    tag[3] = 3; // v2.3
    const uint32_t frame_payload = 7; // encoding byte + BOM + "A\0B\0" (A, B)
    const uint32_t total = 10 + frame_payload;
    tag[6] = static_cast<uint8_t>((total >> 21) & 0x7F);
    tag[7] = static_cast<uint8_t>((total >> 14) & 0x7F);
    tag[8] = static_cast<uint8_t>((total >> 7) & 0x7F);
    tag[9] = static_cast<uint8_t>(total & 0x7F);
    std::memcpy(tag + 10, "TIT2", 4);
    tag[14] = 0; tag[15] = 0; tag[16] = 0; tag[17] = static_cast<uint8_t>(frame_payload);
    tag[18] = 0; tag[19] = 0; // flags
    tag[20] = 1;              // UTF-16 with BOM
    tag[21] = 0xFF; tag[22] = 0xFE;
    tag[23] = 'A'; tag[24] = 0; tag[25] = 'B'; tag[26] = 0;
    const TagInfo t = parse_id3v2(tag, sizeof(tag));
    CHECK(t.has_title);
    CHECK_EQ(t.title, std::string("AB"));

    // Vorbis comment payload: vendor + TITLE / ARTIST / TRACKNUMBER.
    std::vector<uint8_t> vc;
    auto put_le = [&](uint32_t v) {
        vc.push_back(static_cast<uint8_t>(v & 0xFF));
        vc.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
        vc.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
        vc.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
    };
    auto put_str = [&](const std::string& s) { put_le(static_cast<uint32_t>(s.size())); vc.insert(vc.end(), s.begin(), s.end()); };
    put_str("test");
    put_le(4);
    put_str("TITLE=First");
    put_str("ARTIST=One");
    put_str("artist=Two");
    put_str("TRACKNUMBER=7/12");
    const TagInfo v = parse_vorbis_comment_payload(vc.data(), vc.size());
    CHECK_EQ(v.title, std::string("First"));
    CHECK_EQ(v.artist, std::string("One, Two"));
    CHECK_EQ(v.track_number, 7);

    CHECK_EQ(parse_track_number("03/12"), 3);
    CHECK_EQ(parse_track_number(" 12 "), 12);
    CHECK_EQ(parse_track_number("abc"), 0);
    CHECK_EQ(parse_track_number("0"), 0);
}

TEST(id3v1_fallback)
{
    uint8_t tag[128] = {};
    std::memcpy(tag, "TAG", 3);
    std::memcpy(tag + 3, "Old Title", 9);
    std::memcpy(tag + 33, "Old Artist", 10);
    tag[125] = 0;
    tag[126] = 5;
    const TagInfo t = parse_id3v1(tag, sizeof(tag));
    CHECK_EQ(t.title, std::string("Old Title"));
    CHECK_EQ(t.artist, std::string("Old Artist"));
    CHECK_EQ(t.track_number, 5);
}
