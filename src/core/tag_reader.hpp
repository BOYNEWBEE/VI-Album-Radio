// Tag readers for MP3, FLAC, Ogg Vorbis and WAV.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace viradio {

struct TagInfo {
    bool has_title = false;
    bool has_artist = false;
    bool has_track_number = false;
    std::string title;
    std::string artist;
    int track_number = 0;
};

// `format` is "mp3", "flac" or "wav" (lower case).
TagInfo read_audio_tags(const std::string& utf8_path, const std::string& format);

// Exposed for unit tests.
TagInfo parse_id3v2(const uint8_t* data, size_t size);
TagInfo parse_id3v1(const uint8_t* data, size_t size);
TagInfo parse_vorbis_comment_payload(const uint8_t* data, size_t size);
int parse_track_number(std::string_view text);
std::string file_stem_utf8(const std::string& utf8_path);

} // namespace viradio
