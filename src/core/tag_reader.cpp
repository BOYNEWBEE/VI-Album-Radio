#include "tag_reader.hpp"
#include "text_util.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <cstdio>
#include <memory>
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

namespace viradio {

namespace {

bool read_file_range(const std::string& path, uint64_t offset, size_t size, std::vector<uint8_t>& out)
{
    std::ifstream in(path_from_utf8(path), std::ios::binary);
    if (!in)
        return false;
    in.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
    if (!in)
        return false;
    out.resize(size);
    in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(size));
    const auto got = static_cast<size_t>(in.gcount());
    out.resize(got);
    return got == size;
}

uint64_t file_size_of(const std::string& path)
{
    std::error_code ec;
    const auto s = std::filesystem::file_size(path_from_utf8(path), ec);
    return ec ? 0 : static_cast<uint64_t>(s);
}

uint32_t be32(const uint8_t* p)
{
    return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) | p[3];
}

uint32_t le32(const uint8_t* p)
{
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

uint32_t syncsafe32(const uint8_t* p)
{
    return (static_cast<uint32_t>(p[0] & 0x7F) << 21) | (static_cast<uint32_t>(p[1] & 0x7F) << 14) |
           (static_cast<uint32_t>(p[2] & 0x7F) << 7) | (p[3] & 0x7F);
}

std::string decode_text_payload(const uint8_t* data, size_t size)
{
    if (!data || size == 0)
        return {};
    const uint8_t enc = data[0];
    const uint8_t* body = data + 1;
    const size_t body_size = size - 1;
    std::string out;
    switch (enc) {
    case 0: {
        size_t n = 0;
        while (n < body_size && body[n] != 0) ++n;
        std::string_view raw(reinterpret_cast<const char*>(body), n);
        if (is_valid_utf8(raw))
            out = std::string(raw);
        else
            out = latin1_to_utf8(raw);
        break;
    }
    case 1: {
        bool big = false;
        size_t start = 0;
        if (body_size >= 2) {
            if (body[0] == 0xFF && body[1] == 0xFE) { big = false; start = 2; }
            else if (body[0] == 0xFE && body[1] == 0xFF) { big = true; start = 2; }
        }
        out = utf16_to_utf8(body + start, body_size - start, big);
        break;
    }
    case 2:
        out = utf16_to_utf8(body, body_size, true);
        break;
    case 3: {
        size_t n = 0;
        while (n < body_size && body[n] != 0) ++n;
        out = std::string(reinterpret_cast<const char*>(body), n);
        if (!is_valid_utf8(out))
            out = latin1_to_utf8(out);
        break;
    }
    default:
        break;
    }
    // Trim trailing NULs / whitespace and take only the first NUL-terminated value.
    const auto nul = out.find('\0');
    if (nul != std::string::npos)
        out.resize(nul);
    return trim_ascii(out);
}

void apply_frame(TagInfo& info, const char* id, const uint8_t* payload, size_t size)
{
    const bool title = std::strcmp(id, "TIT2") == 0 || std::strcmp(id, "TT2") == 0;
    const bool artist = std::strcmp(id, "TPE1") == 0 || std::strcmp(id, "TP1") == 0;
    const bool track = std::strcmp(id, "TRCK") == 0 || std::strcmp(id, "TRK") == 0;
    if (!title && !artist && !track)
        return;
    const std::string text = decode_text_payload(payload, size);
    if (title) {
        if (!text.empty()) {
            info.title = text;
            info.has_title = true;
        }
    } else if (artist) {
        if (!text.empty()) {
            if (info.has_artist && !info.artist.empty())
                info.artist += ", " + text;
            else
                info.artist = text;
            info.has_artist = true;
        }
    } else if (track) {
        const int n = parse_track_number(text);
        if (n > 0) {
            info.track_number = n;
            info.has_track_number = true;
        }
    }
}

} // namespace

int parse_track_number(std::string_view text)
{
    // Allow leading zeros but keep the integer value.
    long value = 0;
    bool any = false;
    for (size_t k = 0; k < text.size(); ++k) {
        const unsigned char c = static_cast<unsigned char>(text[k]);
        if (c >= '0' && c <= '9') {
            any = true;
            value = value * 10 + (c - '0');
            if (value > 1000000)
                return 0;
        } else if (k == 0) {
            continue;
        } else if (c == ' ' || c == '\t') {
            continue;
        } else {
            break;
        }
    }
    if (!any || value <= 0)
        return 0;
    return static_cast<int>(value);
}

std::string file_stem_utf8(const std::string& utf8_path)
{
    const auto p = path_from_utf8(utf8_path);
    return path_to_utf8(p.stem());
}

TagInfo parse_id3v2(const uint8_t* data, size_t size)
{
    TagInfo info;
    if (!data || size < 10 || std::memcmp(data, "ID3", 3) != 0)
        return info;
    const int version = data[3];
    if (version != 2 && version != 3 && version != 4)
        return info;
    const uint8_t flags = data[5];
    const uint32_t tag_size = syncsafe32(data + 6);
    if (tag_size == 0 || tag_size > 64u * 1024u * 1024u)
        return info;
    const size_t body_size = std::min<size_t>(tag_size, size - 10);
    std::vector<uint8_t> body(data + 10, data + 10 + body_size);
    if (flags & 0x80u) {
        // Whole-tag unsynchronisation (v2.2/v2.3); v2.4 usually marks frames only.
        std::vector<uint8_t> un;
        un.reserve(body.size());
        for (size_t i = 0; i < body.size(); ++i) {
            un.push_back(body[i]);
            if (body[i] == 0xFF && i + 1 < body.size() && body[i + 1] == 0x00)
                ++i;
        }
        body.swap(un);
    }
    size_t pos = 0;
    if (flags & 0x40u) {
        if (version == 3 && body.size() >= 4) {
            const uint32_t ext = be32(body.data());
            const size_t skip = std::min<size_t>(body.size(), 4u + ext);
            pos = skip;
        } else if (version == 4 && body.size() >= 4) {
            const uint32_t ext = syncsafe32(body.data());
            const size_t skip = std::min<size_t>(body.size(), ext);
            pos = skip;
        } else if (version == 2 && body.size() >= 4) {
            pos = 4;
        }
    }
    while (pos < body.size()) {
        if (body[pos] == 0)
            break; // padding
        if (version == 2) {
            if (pos + 6 > body.size())
                break;
            char id[4] = {static_cast<char>(body[pos]), static_cast<char>(body[pos + 1]),
                          static_cast<char>(body[pos + 2]), 0};
            bool id_ok = true;
            for (int k = 0; k < 3; ++k) {
                const char c = id[k];
                if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')))
                    id_ok = false;
            }
            if (!id_ok)
                break;
            const uint32_t frame_size = (static_cast<uint32_t>(body[pos + 3]) << 16) |
                                        (static_cast<uint32_t>(body[pos + 4]) << 8) | body[pos + 5];
            pos += 6;
            if (frame_size > body.size() - pos)
                break;
            apply_frame(info, id, body.data() + pos, frame_size);
            pos += frame_size;
        } else {
            if (pos + 10 > body.size())
                break;
            char id[5] = {static_cast<char>(body[pos]), static_cast<char>(body[pos + 1]),
                          static_cast<char>(body[pos + 2]), static_cast<char>(body[pos + 3]), 0};
            bool id_ok = true;
            for (int k = 0; k < 4; ++k) {
                const char c = id[k];
                if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')))
                    id_ok = false;
            }
            if (!id_ok)
                break;
            uint32_t frame_size = version == 4 ? syncsafe32(body.data() + pos + 4) : be32(body.data() + pos + 4);
            const uint8_t frame_flags = body[pos + 9];
            pos += 10;
            if (frame_size == 0 || frame_size > body.size() - pos)
                break;
            // Skip frames with data-length indicator / unsync / compression / encryption.
            if ((version == 4 && (frame_flags & 0x0Fu)) || (version == 3 && (frame_flags & 0xC0u))) {
                pos += frame_size;
                continue;
            }
            apply_frame(info, id, body.data() + pos, frame_size);
            pos += frame_size;
        }
    }
    return info;
}

TagInfo parse_id3v1(const uint8_t* data, size_t size)
{
    TagInfo info;
    if (!data || size < 128 || std::memcmp(data + size - 128, "TAG", 3) != 0)
        return info;
    const uint8_t* tag = data + size - 128;
    auto field = [](const uint8_t* p, size_t n) {
        size_t len = 0;
        while (len < n && p[len] != 0) ++len;
        std::string_view raw(reinterpret_cast<const char*>(p), len);
        std::string out = is_valid_utf8(raw) ? std::string(raw) : latin1_to_utf8(raw);
        return trim_ascii(out);
    };
    info.title = field(tag + 3, 30);
    info.has_title = !info.title.empty();
    info.artist = field(tag + 33, 30);
    info.has_artist = !info.artist.empty();
    if (tag[125] == 0 && tag[126] != 0) {
        info.track_number = tag[126];
        info.has_track_number = true;
    }
    return info;
}

static void apply_comment(TagInfo& info, std::string_view entry)
{
    const auto eq = entry.find('=');
    if (eq == std::string_view::npos)
        return;
    const std::string key = ascii_lower(entry.substr(0, eq));
    if (key != "title" && key != "artist" && key != "tracknumber")
        return;
    const std::string value = trim_ascii(entry.substr(eq + 1));
    if (value.empty())
        return;
    if (key == "title" && !info.has_title) {
        info.title = value;
        info.has_title = true;
    } else if (key == "artist") {
        if (info.has_artist)
            info.artist += ", ";
        info.artist += value;
        info.has_artist = true;
    } else if (key == "tracknumber") {
        const int n = parse_track_number(value);
        if (n > 0) {
            info.track_number = n;
            info.has_track_number = true;
        }
    }
}

static TagInfo read_ogg_tags(const std::string& path)
{
    TagInfo info;
    FILE* file = _wfopen(path_from_utf8(path).c_str(), L"rb");
    if (!file)
        return info;
    std::unique_ptr<stb_vorbis, decltype(&stb_vorbis_close)> stream(
        stb_vorbis_open_file(file, 1, nullptr, nullptr), stb_vorbis_close);
    if (!stream)
        return info;
    const auto comments = stb_vorbis_get_comment(stream.get());
    for (int i = 0; i < comments.comment_list_length && i < 4096; ++i)
        if (comments.comment_list[i])
            apply_comment(info, comments.comment_list[i]);
    return info;
}

TagInfo parse_vorbis_comment_payload(const uint8_t* data, size_t size)
{
    TagInfo info;
    if (!data || size < 8)
        return info;
    size_t pos = 0;
    const uint32_t vendor_len = le32(data + pos);
    pos += 4;
    if (vendor_len > size - pos)
        return info;
    pos += vendor_len;
    if (pos + 4 > size)
        return info;
    const uint32_t count = le32(data + pos);
    pos += 4;
    if (count > 4096)
        return info;
    for (uint32_t i = 0; i < count; ++i) {
        if (pos + 4 > size)
            break;
        const uint32_t len = le32(data + pos);
        pos += 4;
        if (len > size - pos)
            break;
        std::string_view entry(reinterpret_cast<const char*>(data + pos), len);
        pos += len;
        apply_comment(info, entry);
    }
    return info;
}

namespace {

TagInfo read_mp3_tags(const std::string& path)
{
    TagInfo info;
    const uint64_t file_size = file_size_of(path);
    if (file_size >= 10) {
        std::vector<uint8_t> header;
        if (read_file_range(path, 0, 10, header) && header.size() == 10 &&
            std::memcmp(header.data(), "ID3", 3) == 0) {
            const uint32_t tag_size = syncsafe32(header.data() + 6);
            if (tag_size > 0 && tag_size <= 64u * 1024u * 1024u) {
                std::vector<uint8_t> tag;
                if (read_file_range(path, 0, static_cast<size_t>(tag_size) + 10u, tag)) {
                    info = parse_id3v2(tag.data(), tag.size());
                }
            }
        }
    }
    // ID3v1 fallback / supplement for fields ID3v2 did not provide.
    if ((!info.has_title || !info.has_artist || !info.has_track_number) && file_size >= 128) {
        std::vector<uint8_t> tail;
        if (read_file_range(path, file_size - 128, 128, tail)) {
            const TagInfo v1 = parse_id3v1(tail.data(), tail.size());
            if (!info.has_title && v1.has_title) { info.title = v1.title; info.has_title = true; }
            if (!info.has_artist && v1.has_artist) { info.artist = v1.artist; info.has_artist = true; }
            if (!info.has_track_number && v1.has_track_number) {
                info.track_number = v1.track_number;
                info.has_track_number = true;
            }
        }
    }
    return info;
}

TagInfo read_flac_tags(const std::string& path)
{
    TagInfo info;
    struct Block {
        uint32_t type = 0;
        uint32_t length = 0;
        uint64_t offset = 0;
    };
    std::vector<Block> blocks;
    {
        std::ifstream in(path_from_utf8(path), std::ios::binary);
        if (!in)
            return info;
        char magic[4] = {};
        in.read(magic, 4);
        if (in.gcount() != 4 || std::memcmp(magic, "fLaC", 4) != 0)
            return info;
        uint64_t off = 4;
        for (int guard = 0; guard < 1024; ++guard) {
            uint8_t h[4];
            in.read(reinterpret_cast<char*>(h), 4);
            if (in.gcount() != 4)
                break;
            const bool last = (h[0] & 0x80) != 0;
            const uint32_t type = h[0] & 0x7F;
            const uint32_t len = (static_cast<uint32_t>(h[1]) << 16) | (static_cast<uint32_t>(h[2]) << 8) | h[3];
            off += 4;
            blocks.push_back({type, len, off});
            off += len;
            in.seekg(static_cast<std::streamoff>(off), std::ios::beg);
            if (!in)
                break;
            if (last)
                break;
        }
    }
    for (const Block& b : blocks) {
        if (b.type == 4 && b.length <= 16u * 1024u * 1024u) {
            std::vector<uint8_t> data;
            if (read_file_range(path, b.offset, b.length, data))
                info = parse_vorbis_comment_payload(data.data(), data.size());
            break;
        }
    }
    return info;
}

TagInfo read_wav_tags(const std::string& path)
{
    TagInfo info;
    std::ifstream in(path_from_utf8(path), std::ios::binary);
    if (!in)
        return info;
    char riff[12] = {};
    in.read(riff, 12);
    if (in.gcount() != 12 || std::memcmp(riff, "RIFF", 4) != 0 || std::memcmp(riff + 8, "WAVE", 4) != 0)
        return info;
    uint64_t pos = 12;
    const uint64_t file_size = file_size_of(path);
    for (int guard = 0; guard < 4096 && pos + 8 <= file_size; ++guard) {
        uint8_t h[8];
        in.seekg(static_cast<std::streamoff>(pos), std::ios::beg);
        in.read(reinterpret_cast<char*>(h), 8);
        if (in.gcount() != 8)
            break;
        const uint32_t size = le32(h + 4);
        const uint64_t data_pos = pos + 8;
        const uint64_t avail = file_size > data_pos ? file_size - data_pos : 0;
        const uint32_t bounded = static_cast<uint32_t>(std::min<uint64_t>(size, avail));
        if (std::memcmp(h, "LIST", 4) == 0 && bounded >= 4) {
            std::vector<uint8_t> list;
            if (read_file_range(path, data_pos, bounded, list) && list.size() >= 4 &&
                std::memcmp(list.data(), "INFO", 4) == 0) {
                size_t p = 4;
                while (p + 8 <= list.size()) {
                    const char* id = reinterpret_cast<const char*>(list.data() + p);
                    const uint32_t len = le32(list.data() + p + 4);
                    p += 8;
                    if (len > list.size() - p)
                        break;
                    std::string_view raw(reinterpret_cast<const char*>(list.data() + p), len);
                    size_t n = 0;
                    while (n < raw.size() && raw[n] != 0) ++n;
                    raw = raw.substr(0, n);
                    std::string text = is_valid_utf8(raw) ? std::string(raw) : latin1_to_utf8(raw);
                    text = trim_ascii(text);
                    if (std::memcmp(id, "INAM", 4) == 0 && !text.empty() && !info.has_title) {
                        info.title = text; info.has_title = true;
                    } else if (std::memcmp(id, "IART", 4) == 0 && !text.empty()) {
                        if (info.has_artist && !info.artist.empty()) info.artist += ", " + text;
                        else info.artist = text;
                        info.has_artist = true;
                    } else if ((std::memcmp(id, "ITRK", 4) == 0 || std::memcmp(id, "IPRT", 4) == 0) &&
                               !info.has_track_number) {
                        const int n2 = parse_track_number(text);
                        if (n2 > 0) { info.track_number = n2; info.has_track_number = true; }
                    }
                    p += len + (len & 1u);
                }
            }
        } else if (std::memcmp(h, "id3 ", 4) == 0 || std::memcmp(h, "ID3 ", 4) == 0) {
            if (bounded <= 64u * 1024u * 1024u) {
                std::vector<uint8_t> id3;
                if (read_file_range(path, data_pos, bounded, id3)) {
                    const TagInfo t = parse_id3v2(id3.data(), id3.size());
                    if (!info.has_title && t.has_title) { info.title = t.title; info.has_title = true; }
                    if (!info.has_artist && t.has_artist) { info.artist = t.artist; info.has_artist = true; }
                    if (!info.has_track_number && t.has_track_number) {
                        info.track_number = t.track_number; info.has_track_number = true;
                    }
                }
            }
        }
        pos = data_pos + size + (size & 1u);
    }
    return info;
}

} // namespace

TagInfo read_audio_tags(const std::string& utf8_path, const std::string& format)
{
    if (format == "mp3")
        return read_mp3_tags(utf8_path);
    if (format == "ogg")
        return read_ogg_tags(utf8_path);
    if (format == "flac")
        return read_flac_tags(utf8_path);
    if (format == "wav")
        return read_wav_tags(utf8_path);
    return {};
}

} // namespace viradio
