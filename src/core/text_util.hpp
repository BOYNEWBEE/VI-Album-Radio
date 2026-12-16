// Small UTF-8 / path / natural-sort helpers shared by the portable core.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace viradio {

std::filesystem::path path_from_utf8(std::string_view utf8);
std::string path_to_utf8(const std::filesystem::path& path);

std::string trim_ascii(std::string_view s);
std::string ascii_lower(std::string_view s);
bool iequals_ascii(std::string_view a, std::string_view b);
bool ends_with_ci(std::string_view s, std::string_view suffix);

// Case-insensitive natural compare: digit runs compare numerically, other
// characters compare after ASCII lower-casing. Falls back to a byte-exact
// comparison so that sorting is a strict weak ordering for every input.
int natural_compare(std::string_view a, std::string_view b);

// "01_夜航" -> "夜航", "1989" -> "1989", "001_" -> "001_".
std::string display_name_from_folder(std::string_view folder);

// Lower-case UTF-8 bytes; used for identity/hash inputs only.
std::string identity_key(std::string_view id);

// Encoding conversions used by tag parsers.
std::string latin1_to_utf8(std::string_view bytes);
std::string utf16_to_utf8(const uint8_t* data, size_t size, bool big_endian);
std::string utf8_from_codepage(unsigned codepage, std::string_view bytes);
bool is_valid_utf8(std::string_view s);

} // namespace viradio
