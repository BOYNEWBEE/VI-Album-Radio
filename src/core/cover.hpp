// Cover image decoding: any format stb_image understands, centre-cropped to a
// square and resized without stretching. Source files are never modified.
#pragma once

#include "album.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace viradio {

// Decodes `utf8_path` and writes a `target_size` x `target_size` RGBA8 square.
// Returns false and fills `error` when the file cannot be decoded.
bool decode_cover_square(const std::string& utf8_path, uint32_t target_size,
                         std::vector<uint8_t>& rgba_out, uint32_t& size_out,
                         std::string& error);

// Deterministic built-in artwork used when an album has no usable cover.
CoverImage make_default_cover(uint32_t size);

// Exposed for tests: crop a decoded RGBA image to a centred square and resize.
void centre_crop_resize(const uint8_t* src, uint32_t src_w, uint32_t src_h,
                        uint32_t target, std::vector<uint8_t>& dst);

} // namespace viradio
