#include "test_framework.hpp"

#include "core/scanner.hpp"
#include "core/text_util.hpp"
#include "platform/audio_decoder.hpp"

#include <filesystem>
#include <fstream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

using namespace viradio;

namespace {

namespace fs = std::filesystem;

std::string fixture(const std::string& rel)
{
    return std::string(VIRADIO_SOURCE_DIR) + "/tests/fixtures/" + rel;
}

fs::path temp_root(const std::string& name)
{
    const fs::path p = fs::temp_directory_path() /
                       ("viradio_test_" + name + "_" + std::to_string(static_cast<long long>(::GetCurrentProcessId())));
    std::error_code ec;
    fs::remove_all(p, ec);
    fs::create_directories(p, ec);
    return p;
}

void copy_fixture(const std::string& rel, const fs::path& dest)
{
    std::error_code ec;
    fs::create_directories(dest.parent_path(), ec);
    fs::copy_file(path_from_utf8(fixture(rel)), dest, fs::copy_options::overwrite_existing, ec);
    CHECK_MSG(!ec, ec.message());
}

void write_bytes(const fs::path& dest, const std::string& bytes)
{
    std::error_code ec;
    fs::create_directories(dest.parent_path(), ec);
    std::ofstream out(dest, std::ios::binary);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

TrackProbeFn real_probe()
{
    return [](const std::string& path, const std::string& format, double& duration) {
        return probe_audio_file(path, format, duration);
    };
}

} // namespace

TEST(external_library_and_downloaded_covers)
{
    const auto home = temp_root("external");
    const auto music = home / L"音乐";
    CHECK(library_root(home) == home / L"Albums");
    write_bytes(home / L"library.txt", "\xEF\xBB\xBF" + path_to_utf8(music) + "\r\n");
    CHECK(library_root(home) == music);
    CHECK(!fs::exists(music));
    const auto album = music / L"示例专辑+";
    copy_fixture("edge/no-tags.mp3", album / L"song.mp3");
    copy_fixture("edge/good.png", album / L"100.PNG");
    copy_fixture("albums/01_夜航/cover.jpg", album / L"20.jpg");
    write_bytes(album / L"cover.jpg", "bad picture");
    write_bytes(album / L"bad.OGG", "not an ogg");
    CHECK_EQ(audio_format_of("song.OGG"), std::string("ogg"));
    auto scan = scan_albums(path_to_utf8(library_root(home)), {}, real_probe(), {});
    CHECK_EQ(scan.albums.size(), size_t(1));
    CHECK_EQ(scan.albums.at(0).tracks.size(), size_t(1));
    CHECK_EQ(scan.albums.at(0).cover.source, std::string("20.jpg"));
    copy_fixture("edge/good.png", album / L"cover.png");
    scan = scan_albums(path_to_utf8(music), {}, real_probe(), {});
    CHECK_EQ(scan.albums.at(0).cover.source, std::string("cover.png"));
    std::error_code ec;
    fs::remove_all(home, ec);
}

TEST(scan_standard_library)
{
    const fs::path root = temp_root("standard");
    const fs::path albums = root / "Albums";
    copy_fixture("albums/01_夜航/01 - 沿海公路.mp3", albums / path_from_utf8("01_夜航") / "01 - 沿海公路.mp3");
    copy_fixture("albums/01_夜航/02 - 灯塔.flac", albums / path_from_utf8("01_夜航") / "02 - 灯塔.flac");
    copy_fixture("albums/01_夜航/cover.jpg", albums / path_from_utf8("01_夜航") / "cover.jpg");
    copy_fixture("albums/02_晴天/01 - 午后.wav", albums / path_from_utf8("02_晴天") / "01 - 午后.wav");
    copy_fixture("albums/02_晴天/cover.png", albums / path_from_utf8("02_晴天") / "cover.png");

    std::vector<std::string> logs;
    const LogSink log = [&](LogLevel, std::string_view m) { logs.emplace_back(m); };
    const ScanResult result = scan_albums(path_to_utf8(albums), ScanOptions{}, real_probe(), log);
    CHECK_EQ(result.issues.size(), 0u);
    CHECK_EQ(result.albums.size(), 2u);
    if (result.albums.size() != 2)
        return;
    CHECK_EQ(result.albums[0].id, std::string("01_夜航"));
    CHECK_EQ(result.albums[0].display_name, std::string("夜航"));
    CHECK_EQ(result.albums[1].id, std::string("02_晴天"));
    CHECK_EQ(result.albums[1].display_name, std::string("晴天"));
    const Album& a = result.albums[0];
    CHECK_EQ(a.tracks.size(), 2u);
    if (a.tracks.size() == 2) {
        CHECK_EQ(a.tracks[0].title, std::string("沿海公路"));
        CHECK_EQ(a.tracks[0].artist, std::string("示例歌手"));
        CHECK_EQ(a.tracks[0].track_number, 1);
        CHECK_EQ(a.tracks[0].format, std::string("mp3"));
        CHECK(a.tracks[0].duration_seconds > 0.5);
        CHECK_EQ(a.tracks[1].title, std::string("灯塔"));
        CHECK_EQ(a.tracks[1].track_number, 2);
        CHECK_EQ(a.tracks[1].format, std::string("flac"));
        CHECK(a.tracks[1].duration_seconds > 0.5);
    }
    CHECK(a.cover.valid());
    CHECK_EQ(a.cover.width, 512u);
    CHECK_EQ(a.cover.height, 512u);
    CHECK_EQ(a.cover.source, std::string("cover.jpg"));
    CHECK(!a.cover.is_default);
    const Album& b = result.albums[1];
    CHECK_EQ(b.tracks.size(), 1u);
    if (!b.tracks.empty()) {
        CHECK_EQ(b.tracks[0].title, std::string("午后"));
        CHECK_EQ(b.tracks[0].artist, std::string("晴天乐队"));
        CHECK_EQ(b.tracks[0].format, std::string("wav"));
    }
    CHECK_EQ(b.cover.source, std::string("cover.png"));

    std::error_code ec;
    fs::remove_all(root, ec);
}

TEST(scan_edge_cases_and_fallbacks)
{
    const fs::path root = temp_root("edge");
    const fs::path albums = root / "Albums";
    // Empty folder: skipped, no crash.
    fs::create_directories(albums / path_from_utf8("10_空目录"));
    // Cover-only folder: skipped.
    copy_fixture("edge/good.png", albums / path_from_utf8("14_只有封面") / "cover.png");
    // Corrupt audio only: skipped.
    write_bytes(albums / path_from_utf8("12_全是坏歌") / "broken.mp3", std::string(4096, '\x55'));
    write_bytes(albums / path_from_utf8("12_全是坏歌") / "broken.flac", "not flac at all");
    // Untagged MP3 with an upper-case extension and an unusable cover: valid
    // album, title falls back to the filename stem, default cover is used.
    copy_fixture("edge/no-tags.mp3", albums / path_from_utf8("13_无标签") / "zzz.MP3");
    write_bytes(albums / path_from_utf8("13_无标签") / "cover.jpg", "garbage cover");
    // Bad cover alongside good audio: album stays, cover falls back.
    copy_fixture("albums/01_夜航/01 - 沿海公路.mp3", albums / path_from_utf8("11_坏封面") / "song.mp3");
    write_bytes(albums / path_from_utf8("11_坏封面") / "cover.png", "not a png");
    // Unnumbered tracks: natural filename order after numbered ones.
    copy_fixture("albums/02_晴天/01 - 午后.wav", albums / path_from_utf8("15_未编号") / "b.wav");
    copy_fixture("albums/02_晴天/01 - 午后.wav", albums / path_from_utf8("15_未编号") / "a10.wav");
    copy_fixture("albums/02_晴天/01 - 午后.wav", albums / path_from_utf8("15_未编号") / "a2.wav");

    std::vector<std::string> logs;
    const LogSink log = [&](LogLevel, std::string_view m) { logs.emplace_back(m); };
    const ScanResult result = scan_albums(path_to_utf8(albums), ScanOptions{}, real_probe(), log);
    CHECK_EQ(result.albums.size(), 3u);
    if (result.albums.size() != 3)
        return;
    // Ordering: 11_坏封面, 13_无标签, 15_未编号.
    CHECK_EQ(result.albums[0].id, std::string("11_坏封面"));
    CHECK_EQ(result.albums[1].id, std::string("13_无标签"));
    CHECK_EQ(result.albums[2].id, std::string("15_未编号"));
    // Bad cover -> default, still a valid album.
    CHECK(result.albums[0].cover.is_default);
    CHECK(result.albums[0].cover.valid());
    CHECK_EQ(result.albums[0].tracks.size(), 1u);
    // Untagged fallback.
    const Album& untagged = result.albums[1];
    CHECK_EQ(untagged.tracks.size(), 1u);
    if (!untagged.tracks.empty()) {
        CHECK_EQ(untagged.tracks[0].title, std::string("zzz"));
        CHECK_EQ(untagged.tracks[0].artist, std::string(""));
        CHECK_EQ(untagged.tracks[0].track_number, 0);
        CHECK_EQ(untagged.tracks[0].format, std::string("mp3"));
    }
    CHECK(untagged.cover.is_default);
    // Unnumbered natural order.
    const Album& unnumbered = result.albums[2];
    CHECK_EQ(unnumbered.tracks.size(), 3u);
    if (unnumbered.tracks.size() == 3) {
        CHECK_EQ(unnumbered.tracks[0].filename, std::string("a2.wav"));
        CHECK_EQ(unnumbered.tracks[1].filename, std::string("a10.wav"));
        CHECK_EQ(unnumbered.tracks[2].filename, std::string("b.wav"));
    }
    // Issues recorded for empty, cover-only, all-broken and bad covers.
    bool saw_empty = false, saw_cover_only = false, saw_all_broken = false, saw_bad_cover = false;
    for (const ScanIssue& issue : result.issues) {
        if (issue.path.find("10_空目录") != std::string::npos) saw_empty = true;
        if (issue.path.find("14_只有封面") != std::string::npos) saw_cover_only = true;
        if (issue.path.find("12_全是坏歌") != std::string::npos) saw_all_broken = true;
        if (issue.reason.find("cover") != std::string::npos) saw_bad_cover = true;
    }
    CHECK_MSG(saw_empty, "empty folder issue recorded");
    CHECK_MSG(saw_cover_only, "cover-only folder issue recorded");
    CHECK_MSG(saw_all_broken, "all-broken folder issue recorded");
    CHECK_MSG(saw_bad_cover, "bad cover issue recorded");

    std::error_code ec;
    fs::remove_all(root, ec);
}

TEST(scan_empty_and_missing_directory)
{
    const fs::path root = temp_root("empty");
    const fs::path albums = root / "Albums";
    fs::create_directories(albums);
    const ScanResult empty = scan_albums(path_to_utf8(albums), ScanOptions{}, real_probe(), {});
    CHECK_EQ(empty.albums.size(), 0u);
    CHECK_EQ(empty.issues.size(), 0u);

    const ScanResult missing = scan_albums(path_to_utf8(root / "DoesNotExist"), ScanOptions{}, real_probe(), {});
    CHECK_EQ(missing.albums.size(), 0u);
    CHECK_EQ(missing.issues.size(), 1u);
    std::error_code ec;
    fs::remove_all(root, ec);
}

TEST(scan_respects_album_capacity)
{
    const fs::path root = temp_root("capacity");
    const fs::path albums = root / "Albums";
    for (int i = 0; i < 3; ++i) {
        copy_fixture("albums/02_晴天/01 - 午后.wav",
                     albums / ("0" + std::to_string(i + 1) + "_x") / "a.wav");
    }
    ScanOptions options;
    options.max_albums = 2;
    const ScanResult result = scan_albums(path_to_utf8(albums), options, real_probe(), {});
    CHECK_EQ(result.albums.size(), 2u);
    CHECK_EQ(result.albums[0].id, std::string("01_x"));
    CHECK_EQ(result.albums[1].id, std::string("02_x"));
    CHECK(!result.issues.empty());
    std::error_code ec;
    fs::remove_all(root, ec);
}
