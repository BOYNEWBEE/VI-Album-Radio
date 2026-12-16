// VI Album Radio - portable album / track / cover model.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace viradio {

struct Track {
    std::string path;            // UTF-8 filesystem path of the audio file
    std::string filename;        // file name only (UTF-8)
    std::string title;           // tag title, or file stem when the tag is missing
    std::string artist;          // may be empty
    int track_number = 0;        // 0 = no number tag
    double duration_seconds = 0.0;
    std::string format;          // "mp3", "flac", "ogg" or "wav"
};

struct CoverImage {
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<uint8_t> rgba;   // tightly packed, top-down RGBA8
    std::string source;          // source file name, or "default"
    bool is_default = false;

    bool valid() const {
        return width > 0 && height > 0 &&
               rgba.size() == static_cast<size_t>(width) * height * 4u;
    }
};

struct Album {
    // Normalised relative directory name inside Albums (UTF-8). Stable identity
    // that does not depend on the display name or sort position.
    std::string id;
    std::string display_name;    // numeric "NN_" prefix stripped
    std::string folder_path;     // absolute UTF-8 path
    std::vector<Track> tracks;   // already sorted for playback
    CoverImage cover;            // square cover, decoded (or generated default)
};

struct ScanIssue {
    std::string path;
    std::string reason;
};

struct ScanResult {
    std::vector<Album> albums;   // already sorted
    std::vector<ScanIssue> issues;
};

} // namespace viradio
