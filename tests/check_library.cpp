// Read-only check using the library configuration and decoder of the ASI.
#include "core/scanner.hpp"
#include "core/text_util.hpp"
#include "platform/audio_decoder.hpp"
#include <algorithm>
#include <array>
#include <iostream>
#include <windows.h>

int main()
{
    using namespace viradio;
    SetConsoleOutputCP(CP_UTF8);
    const auto home = path_from_utf8(VIRADIO_BUILD_DIR) / "plugins/VI-Album-Radio";
    const auto root = path_to_utf8(library_root(home));
    std::cout << "Library: " << root << '\n';
    ScanOptions options;
    options.cover_size = 256;
    const auto result = scan_albums(root, options, probe_audio_file, {});
    for (const auto& issue : result.issues)
        std::cout << issue.path << " - " << issue.reason << '\n';
    size_t tracks = 0, passed = 0, covers = 0;
    for (const auto& album : result.albums) {
        std::cout << album.display_name << " / " << album.cover.source << " / "
                  << album.tracks.size() << " tracks\n";
        covers += album.cover.valid() && !album.cover.is_default;
        for (const auto& track : album.tracks) {
            ++tracks;
            AudioDecoder audio;
            std::string error;
            std::array<int16_t, 8192> pcm{};
            bool ok = audio.open(track.path, track.format, error);
            uint64_t frames = 0;
            uint64_t fingerprint = 14695981039346656037ULL;
            bool nonzero = false;
            while (auto n = audio.read_stereo(pcm.data(), pcm.size() / 2)) {
                frames += n;
                for (size_t i = 0; i < n * 2; ++i)
                    fingerprint = (fingerprint ^ static_cast<uint16_t>(pcm[i])) * 1099511628211ULL;
                nonzero |= std::any_of(pcm.begin(), pcm.begin() + n * 2, [](auto s) { return s != 0; });
            }
            const auto total = audio.total_frames();
            ok = ok && nonzero && frames && (!total || frames == total)
                 && audio.seek_frame(frames / 2) && audio.read_stereo(pcm.data(), 512) > 0;
            passed += ok;
            std::cout << "  " << (ok ? "OK " : "FAIL ") << track.title << " / " << track.artist
                      << " / " << track.duration_seconds << " s, " << frames << "/" << total
                      << " frames PCM=" << std::hex << fingerprint << std::dec << error << '\n';
        }
    }
    std::cout << "Albums: " << result.albums.size() << ", covers: " << covers
              << ", decoded + seek: " << passed << "/" << tracks
              << ", scan issues: " << result.issues.size() << '\n';
    return result.issues.empty() && tracks && passed == tracks && covers == result.albums.size() ? 0 : 1;
}
