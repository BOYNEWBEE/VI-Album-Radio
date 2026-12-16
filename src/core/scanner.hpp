// Albums directory scanner. Portable: filesystem, tag parsing and cover
// decoding live here; actual audio probing is supplied by the caller so the
// same scanner can be tested with a fake probe and used in-game with dr_libs.
#pragma once

#include "album.hpp"
#include "log.hpp"

#include <functional>
#include <filesystem>
#include <string>
#include <vector>

namespace viradio {

// Returns true when the file is decodable; fills duration in seconds (0 when
// unknown). Must never throw.
using TrackProbeFn = std::function<bool(const std::string& utf8_path, const std::string& format,
                                        double& duration_seconds)>;

struct ScanOptions {
    uint32_t cover_size = 512;
    size_t max_albums = 16;        // v0.1 safe capacity, see docs
    size_t max_tracks_per_album = 512;
};

// Optional UTF-8 path in library.txt. Never create the external music directory.
std::filesystem::path library_root(const std::filesystem::path& home);

// Supported lower-case extension without the dot, else "".
std::string audio_format_of(const std::string& filename);

// Numbered tracks first (ascending number, ties natural filename); tracks
// without a number follow in natural filename order.
void sort_tracks(std::vector<Track>& tracks);

ScanResult scan_albums(const std::string& albums_dir_utf8, const ScanOptions& options,
                       const TrackProbeFn& probe, const LogSink& log);

} // namespace viradio
