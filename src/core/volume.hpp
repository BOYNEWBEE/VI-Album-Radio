#pragma once

#include "text_util.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string_view>

namespace viradio {

inline constexpr int kDefaultVolume = 35;

inline std::optional<int> parse_volume(std::string_view line)
{
    if (line.starts_with("\xEF\xBB\xBF"))
        line.remove_prefix(3);
    const auto value = trim_ascii(line);
    int n = 0;
    const char* end = value.data() + value.size();
    const auto parsed = std::from_chars(value.data(), end, n);
    if (parsed.ec != std::errc{} || parsed.ptr != end || n < 0 || n > 100)
        return std::nullopt;
    return n;
}

// Apply the same gain to both channels. Smooth changes over at most one block.
inline void apply_volume(int16_t* stereo, size_t frames, int previous, int target)
{
    previous = std::clamp(previous, 0, 100);
    target = std::clamp(target, 0, 100);
    if (target == 100 && previous == 100)
        return;
    const size_t ramp = std::min<size_t>(frames, 512);
    for (size_t i = 0; i < frames; ++i) {
        const float percent = i < ramp && previous != target
            ? previous + (target - previous) * static_cast<float>(i + 1) / ramp
            : static_cast<float>(target);
        for (size_t ch = 0; ch < 2; ++ch) {
            auto& sample = stereo[2 * i + ch];
            sample = static_cast<int16_t>(std::lround(sample * (percent / 100.f)));
        }
    }
}

} // namespace viradio
