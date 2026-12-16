#include "scanner.hpp"
#include "cover.hpp"
#include "tag_reader.hpp"
#include "text_util.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <unordered_map>

namespace viradio {

namespace fs = std::filesystem;

fs::path library_root(const fs::path& home)
{
    std::ifstream config(home / L"library.txt", std::ios::binary);
    std::string line;
    if (std::getline(config, line)) {
        if (line.starts_with("\xEF\xBB\xBF"))
            line.erase(0, 3);
        line = trim_ascii(line);
        if (!line.empty() && is_valid_utf8(line)) {
            const auto path = path_from_utf8(line);
            if (path.is_absolute())
                return path;
        }
    }
    return home / L"Albums";
}

std::string audio_format_of(const std::string& filename)
{
    const auto p = path_from_utf8(filename);
    const std::string ext = ascii_lower(path_to_utf8(p.extension()));
    if (ext == ".mp3") return "mp3";
    if (ext == ".flac") return "flac";
    if (ext == ".wav") return "wav";
    if (ext == ".ogg") return "ogg";
    return {};
}

void sort_tracks(std::vector<Track>& tracks)
{
    std::stable_sort(tracks.begin(), tracks.end(), [](const Track& a, const Track& b) {
        const bool na = a.track_number > 0;
        const bool nb = b.track_number > 0;
        if (na != nb)
            return na; // numbered tracks before unnumbered ones
        if (na && nb && a.track_number != b.track_number)
            return a.track_number < b.track_number;
        const int c = natural_compare(a.filename, b.filename);
        if (c != 0)
            return c < 0;
        return a.path < b.path;
    });
}

ScanResult scan_albums(const std::string& albums_dir_utf8, const ScanOptions& options,
                       const TrackProbeFn& probe, const LogSink& log)
{
    ScanResult result;
    std::error_code ec;
    const fs::path root = path_from_utf8(albums_dir_utf8);
    if (!fs::exists(root, ec) || !fs::is_directory(root, ec)) {
        result.issues.push_back({albums_dir_utf8, "Albums directory does not exist or is not a directory"});
        log_message(log, LogLevel::warn, "scanner: Albums directory missing: " + albums_dir_utf8);
        return result;
    }

    struct FolderEntry {
        std::string name;
        fs::path path;
    };
    std::vector<FolderEntry> folders;
    {
        fs::directory_iterator it(root, fs::directory_options::skip_permission_denied, ec);
        const fs::directory_iterator end;
        if (ec) {
            result.issues.push_back({albums_dir_utf8, "cannot list Albums directory: " + ec.message()});
            log_message(log, LogLevel::error, "scanner: cannot list Albums: " + ec.message());
            return result;
        }
        for (; it != end; it.increment(ec)) {
            if (ec)
                break;
            std::error_code is_dir_ec;
            if (!it->is_directory(is_dir_ec) || is_dir_ec)
                continue;
            const std::string name = path_to_utf8(it->path().filename());
            if (name.empty() || name == "." || name == "..")
                continue;
            folders.push_back({name, it->path()});
        }
    }
    std::sort(folders.begin(), folders.end(), [](const FolderEntry& a, const FolderEntry& b) {
        const int c = natural_compare(a.name, b.name);
        if (c != 0)
            return c < 0;
        return a.name < b.name;
    });
    if (folders.size() > options.max_albums) {
        for (size_t i = options.max_albums; i < folders.size(); ++i) {
            result.issues.push_back({path_to_utf8(folders[i].path),
                                     "album skipped: more than " + std::to_string(options.max_albums) +
                                         " album folders (v0.1 safe capacity)"});
            log_message(log, LogLevel::warn,
                        "scanner: skipping folder beyond capacity: " + folders[i].name);
        }
        folders.resize(options.max_albums);
    }

    for (const FolderEntry& folder : folders) {
        const std::string folder_utf8 = path_to_utf8(folder.path);
        struct FileEntry {
            std::string name;
            fs::path path;
            std::string format;
        };
        std::vector<FileEntry> audio_files;
        std::unordered_map<std::string, fs::path> files_by_lower_name;
        {
            std::error_code dir_ec;
            fs::directory_iterator it(folder.path, fs::directory_options::skip_permission_denied, dir_ec);
            const fs::directory_iterator end;
            if (dir_ec) {
                result.issues.push_back({folder_utf8, "cannot list album folder: " + dir_ec.message()});
                log_message(log, LogLevel::warn, "scanner: cannot list album " + folder.name + ": " + dir_ec.message());
                continue;
            }
            for (; it != end; it.increment(dir_ec)) {
                if (dir_ec)
                    break;
                std::error_code is_file_ec;
                if (!it->is_regular_file(is_file_ec) || is_file_ec)
                    continue;
                const std::string name = path_to_utf8(it->path().filename());
                files_by_lower_name.emplace(ascii_lower(name), it->path());
                const std::string format = audio_format_of(name);
                if (!format.empty())
                    audio_files.push_back({name, it->path(), format});
            }
        }
        std::sort(audio_files.begin(), audio_files.end(), [](const FileEntry& a, const FileEntry& b) {
            const int c = natural_compare(a.name, b.name);
            return c != 0 ? c < 0 : a.name < b.name;
        });

        Album album;
        album.id = folder.name;
        album.display_name = display_name_from_folder(folder.name);
        album.folder_path = folder_utf8;

        for (const FileEntry& file : audio_files) {
            if (album.tracks.size() >= options.max_tracks_per_album)
                break;
            const std::string file_utf8 = path_to_utf8(file.path);
            const TagInfo tags = read_audio_tags(file_utf8, file.format);
            double duration = 0.0;
            bool ok = false;
            try {
                ok = probe && probe(file_utf8, file.format, duration);
            } catch (...) {
                ok = false;
            }
            if (!ok) {
                result.issues.push_back({file_utf8, "audio file is not decodable; skipped"});
                log_message(log, LogLevel::warn,
                            "scanner: skipping undecodable track " + file_utf8);
                continue;
            }
            Track track;
            track.path = file_utf8;
            track.filename = file.name;
            track.title = tags.has_title && !tags.title.empty() ? tags.title : file_stem_utf8(file.name);
            track.artist = tags.has_artist ? tags.artist : std::string();
            track.track_number = tags.track_number;
            track.duration_seconds = duration > 0.0 ? duration : 0.0;
            track.format = file.format;
            album.tracks.push_back(std::move(track));
        }
        if (album.tracks.empty()) {
            result.issues.push_back({folder_utf8,
                                     "album skipped: no decodable MP3/FLAC/WAV/Ogg Vorbis track in the folder"});
            log_message(log, LogLevel::warn,
                        "scanner: skipping album folder " + folder.name + " (no decodable tracks)");
            continue;
        }
        sort_tracks(album.tracks);

        // Prefer explicit cover names. Phone downloads often have numeric filenames.
        std::vector<std::string> candidates{"cover.jpg", "cover.png", "cover.jpeg"};
        for (const auto& [name, path] : files_by_lower_name) {
            if (name != "cover.jpg" && name != "cover.png" && name != "cover.jpeg" &&
                (name.ends_with(".jpg") || name.ends_with(".png") || name.ends_with(".jpeg")))
                candidates.push_back(name);
        }
        std::sort(candidates.begin() + 3, candidates.end(), [](const auto& a, const auto& b) {
            return natural_compare(a, b) < 0;
        });
        bool cover_done = false;
        for (const auto& want : candidates) {
            const auto found = files_by_lower_name.find(want);
            if (found == files_by_lower_name.end())
                continue;
            const std::string cover_path = path_to_utf8(found->second);
            std::vector<uint8_t> rgba;
            uint32_t size = 0;
            std::string error;
            if (decode_cover_square(cover_path, options.cover_size, rgba, size, error)) {
                album.cover.width = size;
                album.cover.height = size;
                album.cover.rgba = std::move(rgba);
                album.cover.source = path_to_utf8(found->second.filename());
                album.cover.is_default = false;
                cover_done = true;
                break;
            }
            const std::string msg = "cover " + std::string(want) + " unusable for album " + folder.name +
                                    ": " + error;
            result.issues.push_back({cover_path, msg});
            log_message(log, LogLevel::warn, "scanner: " + msg);
        }
        if (!cover_done) {
            album.cover = make_default_cover(options.cover_size);
            log_message(log, LogLevel::info,
                        "scanner: album " + folder.name + " uses the built-in default cover");
        }
        log_message(log, LogLevel::info,
                    "scanner: album '" + album.display_name + "' id='" + album.id + "' tracks=" +
                        std::to_string(album.tracks.size()) + " cover=" + album.cover.source);
        result.albums.push_back(std::move(album));
    }

    std::sort(result.albums.begin(), result.albums.end(), [](const Album& a, const Album& b) {
        const int c = natural_compare(a.id, b.id);
        if (c != 0)
            return c < 0;
        return a.id < b.id;
    });
    log_message(log, LogLevel::info,
                "scanner: finished: " + std::to_string(result.albums.size()) + " album(s), " +
                    std::to_string(result.issues.size()) + " issue(s)");
    return result;
}

} // namespace viradio
