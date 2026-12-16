#include "text_util.hpp"

#include <algorithm>
#include <cctype>
#include <cwctype>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace viradio {

std::filesystem::path path_from_utf8(std::string_view utf8)
{
#ifdef _WIN32
    // std::filesystem::path(std::u8string) converts UTF-8 to the native
    // wchar_t representation on Windows without touching the ANSI code page.
    return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(utf8.data()), utf8.size()));
#else
    return std::filesystem::path(std::string(utf8));
#endif
}

std::string path_to_utf8(const std::filesystem::path& path)
{
#ifdef _WIN32
    const auto u8 = path.u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
#else
    return path.string();
#endif
}

std::string trim_ascii(std::string_view s)
{
    size_t begin = 0;
    size_t end = s.size();
    while (begin < end && static_cast<unsigned char>(s[begin]) <= 0x20)
        ++begin;
    while (end > begin && static_cast<unsigned char>(s[end - 1]) <= 0x20)
        --end;
    return std::string(s.substr(begin, end - begin));
}

std::string ascii_lower(std::string_view s)
{
    std::string out(s);
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

bool iequals_ascii(std::string_view a, std::string_view b)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); ++i) {
        unsigned char ca = static_cast<unsigned char>(a[i]);
        unsigned char cb = static_cast<unsigned char>(b[i]);
        if (ca >= 'A' && ca <= 'Z') ca = static_cast<unsigned char>(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = static_cast<unsigned char>(cb - 'A' + 'a');
        if (ca != cb)
            return false;
    }
    return true;
}

bool ends_with_ci(std::string_view s, std::string_view suffix)
{
    if (s.size() < suffix.size())
        return false;
    return iequals_ascii(s.substr(s.size() - suffix.size()), suffix);
}

namespace {

bool is_ascii_digit(unsigned char c)
{
    return c >= '0' && c <= '9';
}

} // namespace

int natural_compare(std::string_view a, std::string_view b)
{
    size_t i = 0;
    size_t j = 0;
    while (i < a.size() && j < b.size()) {
        const unsigned char ca = static_cast<unsigned char>(a[i]);
        const unsigned char cb = static_cast<unsigned char>(b[j]);
        if (is_ascii_digit(ca) && is_ascii_digit(cb)) {
            size_t si = i;
            size_t sj = j;
            while (i < a.size() && is_ascii_digit(static_cast<unsigned char>(a[i])))
                ++i;
            while (j < b.size() && is_ascii_digit(static_cast<unsigned char>(b[j])))
                ++j;
            size_t za = si;
            size_t zb = sj;
            while (za + 1 < i && a[za] == '0') ++za;
            while (zb + 1 < j && b[zb] == '0') ++zb;
            const size_t la = i - za;
            const size_t lb = j - zb;
            if (la != lb)
                return la < lb ? -1 : 1;
            for (size_t k = 0; k < la; ++k) {
                if (a[za + k] != b[zb + k])
                    return a[za + k] < b[zb + k] ? -1 : 1;
            }
            // Same number: fall through with i/j positioned after the digits.
            continue;
        }
        unsigned char la = ca;
        unsigned char lb = cb;
        if (la >= 'A' && la <= 'Z') la = static_cast<unsigned char>(la - 'A' + 'a');
        if (lb >= 'A' && lb <= 'Z') lb = static_cast<unsigned char>(lb - 'A' + 'a');
        if (la != lb)
            return la < lb ? -1 : 1;
        ++i;
        ++j;
    }
    if (i < a.size()) return 1;
    if (j < b.size()) return -1;
    // Strict weak ordering tie-break: raw bytes.
    if (a == b) return 0;
    return a < b ? -1 : 1;
}

std::string display_name_from_folder(std::string_view folder)
{
    size_t i = 0;
    while (i < folder.size() && is_ascii_digit(static_cast<unsigned char>(folder[i])))
        ++i;
    if (i > 0 && i < folder.size() && folder[i] == '_' && i + 1 < folder.size()) {
        std::string out(folder.substr(i + 1));
        std::string trimmed = trim_ascii(out);
        if (!trimmed.empty())
            return trimmed;
    }
    return std::string(folder);
}

std::string identity_key(std::string_view id)
{
    return ascii_lower(id);
}

std::string latin1_to_utf8(std::string_view bytes)
{
    std::string out;
    out.reserve(bytes.size() * 2);
    for (unsigned char c : bytes) {
        if (c < 0x80) {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back(static_cast<char>(0xC0 | (c >> 6)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
        }
    }
    return out;
}

std::string utf16_to_utf8(const uint8_t* data, size_t size, bool big_endian)
{
    if (!data || size < 2)
        return {};
    size_t start = 0;
    if (size >= 2 && data[0] == 0xFF && data[1] == 0xFE) {
        big_endian = false;
        start = 2;
    } else if (size >= 2 && data[0] == 0xFE && data[1] == 0xFF) {
        big_endian = true;
        start = 2;
    }
    std::string out;
    size_t i = start;
    while (i + 1 < size) {
        uint32_t unit = big_endian ? (static_cast<uint32_t>(data[i]) << 8) | data[i + 1]
                                   : (static_cast<uint32_t>(data[i + 1]) << 8) | data[i];
        i += 2;
        if (unit == 0)
            break;
        uint32_t cp = unit;
        if (unit >= 0xD800 && unit <= 0xDBFF && i + 1 < size) {
            const uint32_t low = big_endian ? (static_cast<uint32_t>(data[i]) << 8) | data[i + 1]
                                            : (static_cast<uint32_t>(data[i + 1]) << 8) | data[i];
            if (low >= 0xDC00 && low <= 0xDFFF) {
                cp = 0x10000 + ((unit - 0xD800) << 10) + (low - 0xDC00);
                i += 2;
            }
        }
        if (cp < 0x80) {
            out.push_back(static_cast<char>(cp));
        } else if (cp < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }
    return out;
}

std::string utf8_from_codepage(unsigned codepage, std::string_view bytes)
{
#ifdef _WIN32
    if (bytes.empty())
        return {};
    const int needed = MultiByteToWideChar(codepage, 0, bytes.data(), static_cast<int>(bytes.size()), nullptr, 0);
    if (needed <= 0)
        return latin1_to_utf8(bytes);
    std::wstring wide(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(codepage, 0, bytes.data(), static_cast<int>(bytes.size()), wide.data(), needed);
    const int out_len = WideCharToMultiByte(CP_UTF8, 0, wide.data(), needed, nullptr, 0, nullptr, nullptr);
    if (out_len <= 0)
        return {};
    std::string out(static_cast<size_t>(out_len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), needed, out.data(), out_len, nullptr, nullptr);
    return out;
#else
    (void)codepage;
    return latin1_to_utf8(bytes);
#endif
}

bool is_valid_utf8(std::string_view s)
{
    size_t i = 0;
    while (i < s.size()) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) {
            ++i;
            continue;
        }
        int extra = 0;
        uint32_t cp = 0;
        if ((c & 0xE0) == 0xC0) { extra = 1; cp = c & 0x1F; }
        else if ((c & 0xF0) == 0xE0) { extra = 2; cp = c & 0x0F; }
        else if ((c & 0xF8) == 0xF0) { extra = 3; cp = c & 0x07; }
        else return false;
        if (i + static_cast<size_t>(extra) >= s.size())
            return false;
        for (int k = 1; k <= extra; ++k) {
            const unsigned char cc = static_cast<unsigned char>(s[i + k]);
            if ((cc & 0xC0) != 0x80)
                return false;
            cp = (cp << 6) | (cc & 0x3F);
        }
        if ((extra == 1 && cp < 0x80) || (extra == 2 && cp < 0x800) ||
            (extra == 3 && cp < 0x10000) || cp > 0x10FFFF ||
            (cp >= 0xD800 && cp <= 0xDFFF))
            return false;
        i += static_cast<size_t>(extra) + 1;
    }
    return true;
}

} // namespace viradio
