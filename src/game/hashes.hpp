// Small hash helpers used for radio station identities.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace viradio::game {

// GTA's 32-bit JOAAT hash (case-insensitive ASCII).
inline uint32_t joaat32(std::string_view s) noexcept
{
    uint32_t h = 0;
    for (char ch : s) {
        unsigned char c = static_cast<unsigned char>(ch);
        if (c >= 'A' && c <= 'Z')
            c = static_cast<unsigned char>(c - 'A' + 'a');
        h += c;
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    h += h << 15;
    return h;
}

inline uint64_t fnv1a64(std::string_view s) noexcept
{
    uint64_t h = 1469598103934665603ull;
    for (char ch : s) {
        unsigned char c = static_cast<unsigned char>(ch);
        if (c >= 'A' && c <= 'Z')
            c = static_cast<unsigned char>(c - 'A' + 'a');
        h ^= c;
        h *= 1099511628211ull;
    }
    return h;
}

// Station identity name for an album: stable across games for the same folder
// name, independent of sort position. `salt` resolves a (astronomically
// unlikely) collision with an existing station hash.
inline std::string album_station_name(const std::string& album_id, uint32_t salt = 0)
{
    static const char* kHex = "0123456789abcdef";
    const uint64_t h = fnv1a64(album_id);
    std::string out = "vialbum_";
    for (int shift = 60; shift >= 0; shift -= 4)
        out.push_back(kHex[(h >> shift) & 0xF]);
    if (salt != 0) {
        out.push_back('_');
        out += std::to_string(salt);
    }
    return out;
}

inline uint32_t album_station_hash(const std::string& album_id, uint32_t salt = 0)
{
    return joaat32(album_station_name(album_id, salt));
}

} // namespace viradio::game
