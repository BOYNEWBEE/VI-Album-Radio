// VI Album Radio v0.1 - VISE native plugin entry.
//
// Flow:
//   init            -> paths, radio.log, background album scan, audio engine
//   script tick     -> VISE Game UI bridge, per-album text keys + cover pictures,
//                      song/artist hooks, multi-album wheel injection, then the
//                      runtime loop (tuned station -> playback state -> audio,
//                      wheel labels, song labels).
//
// Every game-specific assumption is checked before memory is written; when a
// prerequisite fails the plugin logs why and leaves the stock radio untouched.
#include <vise.hpp>
#include <vise/game_ui.hpp>

#include "vise_bridge.hpp"
#include "wheel_injector.hpp"
#include "hashes.hpp"
#include "radio_layout.hpp"
#include "../core/scanner.hpp"
#include "../core/playback_state.hpp"
#include "../core/text_util.hpp"
#include "../platform/audio_decoder.hpp"
#include "../platform/playback_engine.hpp"
#include "../platform/waveout_sink.hpp"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

using namespace viradio;
using namespace viradio::game;

// ---------------------------------------------------------------------------
// Native hashes (GTA VI 1.0.2.1, from VISE's verified native table).
// ---------------------------------------------------------------------------
constexpr uint64_t kNPlayerPedId = 0x6471F11FF69D8A77ull;
constexpr uint64_t kNPedGetVehicle = 0xE5D157829F6B52FEull;
constexpr uint64_t kNAudioPlayerStationHash = 0x0329D4DB2FC4C2D5ull;
constexpr uint64_t kNAudioEntityRadioIsOn = 0x2D6C7D8A73506B74ull;
constexpr uint64_t kNMiscGetGameTimer = 0x582C0998B0981713ull;
constexpr uint64_t kNMiscGetFrameTime = 0xEB31C3C7A18DFDD6ull;

// Song / artist text native implementations (same functions public GTA6-FM /
// GTA6 Custom Radio research hooked on 1.0.2.1).
constexpr uint32_t kSongTextRva = 0x4C0BBD0u;
constexpr uint32_t kArtistTextRva = 0x4C0BD00u;
constexpr uint8_t kSongTextPrologue[17] = {0x56, 0x48, 0x83, 0xEC, 0x50, 0x48, 0x8B, 0x01, 0x48,
                                           0x8B, 0x49, 0x08, 0x48, 0x89, 0x44, 0x24, 0x28};

constexpr const char* kExpectedBuild = "1.0.2.1";
constexpr const char* kPluginName = "VI Album Radio";
constexpr const char* kPluginVersion = VIRADIO_VERSION;
constexpr const char* kPluginAuthor = "VI Album Radio contributors";

// ---------------------------------------------------------------------------
// Song-text hook shared state (read by the detours from the game thread).
// ---------------------------------------------------------------------------
using SongTextFn = uint32_t (*)(const uint64_t* entity);
SongTextFn g_song_original = nullptr;
SongTextFn g_artist_original = nullptr;
std::atomic<uint32_t> g_title_labels[kMaxAlbums];
std::atomic<uint32_t> g_artist_labels[kMaxAlbums];
std::atomic<uint32_t> g_station_hashes[kMaxAlbums];
std::atomic<int> g_hook_album_count{0};
std::atomic<uint64_t> g_player_vehicle_lo{0};
std::atomic<uint64_t> g_player_vehicle_hi{0};
std::atomic<uint32_t> g_hook_station_hash{0};

int hook_album_index(uint32_t station_hash)
{
    const int count = g_hook_album_count.load(std::memory_order_acquire);
    for (int i = 0; i < count && i < static_cast<int>(kMaxAlbums); ++i) {
        if (g_station_hashes[i].load(std::memory_order_relaxed) == station_hash)
            return i;
    }
    return -1;
}

uint32_t song_detour_impl(const uint64_t* entity, SongTextFn original, bool artist)
{
    if (!original || !entity)
        return 0;
    const uint32_t original_hash = original(entity);
    if (original_hash != 0)
        return original_hash; // stock station with its own song text
    const uint64_t lo = entity[0];
    const uint64_t hi = entity[1];
    if ((lo | hi) == 0)
        return 0;
    // Only the vehicle the player is currently driving gets our song lines.
    if (lo != g_player_vehicle_lo.load(std::memory_order_relaxed) ||
        hi != g_player_vehicle_hi.load(std::memory_order_relaxed))
        return 0;
    const uint32_t station = g_hook_station_hash.load(std::memory_order_acquire);
    if (station == 0)
        return 0;
    const int idx = hook_album_index(station);
    if (idx < 0)
        return 0;
    return artist ? g_artist_labels[idx].load(std::memory_order_relaxed)
                  : g_title_labels[idx].load(std::memory_order_relaxed);
}

// MS x64 has a single calling convention, so the detour uses the plain C++
// signature of the hooked function: u32 impl(const u64 entity_handle[2]).
uint32_t song_detour(const uint64_t* entity)
{
    return song_detour_impl(entity, g_song_original, false);
}

uint32_t artist_detour(const uint64_t* entity)
{
    return song_detour_impl(entity, g_artist_original, true);
}

// ---------------------------------------------------------------------------
// Logging
// ---------------------------------------------------------------------------
std::mutex g_log_mutex;
std::ofstream g_log_file;
std::filesystem::path g_home_dir;
std::filesystem::path g_albums_dir;
std::filesystem::path g_logs_dir;

void log_file(LogLevel level, std::string_view message)
{
    std::lock_guard<std::mutex> lock(g_log_mutex);
    if (!g_log_file.is_open())
        return;
    std::time_t now = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &now);
#else
    localtime_r(&now, &tm);
#endif
    char stamp[32];
    std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &tm);
    g_log_file << stamp << " [" << log_level_name(level) << "] " << message << '\n';
    g_log_file.flush();
}

LogSink file_log_sink()
{
    return [](LogLevel level, std::string_view message) { log_file(level, message); };
}

std::string format_log(const char* fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    va_list copy;
    va_copy(copy, args);
    const int needed = std::vsnprintf(nullptr, 0, fmt, copy);
    va_end(copy);
    std::string out;
    if (needed > 0) {
        out.resize(static_cast<size_t>(needed));
        std::vsnprintf(out.data(), out.size() + 1, fmt, args);
    }
    va_end(args);
    return out;
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
uint64_t raw_fnv1a64(const uint8_t* data, size_t size)
{
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < size; ++i) {
        h ^= data[i];
        h *= 1099511628211ull;
    }
    return h;
}

std::string hex64(uint64_t v)
{
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%016llx", static_cast<unsigned long long>(v));
    return std::string(buffer);
}

uint64_t now_ms()
{
    using namespace std::chrono;
    return static_cast<uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

std::filesystem::path module_directory()
{
#ifdef _WIN32
    HMODULE self = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&module_directory), &self) &&
        self) {
        std::vector<wchar_t> buffer(32768);
        const DWORD len = GetModuleFileNameW(self, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (len > 0 && len < buffer.size()) {
            return std::filesystem::path(std::wstring(buffer.data(), len)).parent_path();
        }
    }
#endif
    return std::filesystem::current_path();
}

std::string to_utf8(const std::filesystem::path& path)
{
    return path_to_utf8(path);
}

// ---------------------------------------------------------------------------
// Plugin state
// ---------------------------------------------------------------------------
struct AlbumRuntime {
    Album album;
    uint32_t station_hash = 0;
    uint32_t name_label_hash = 0;
    uint64_t picture_key = 0;
    std::string picture_name;
};

enum class Stage { scanning, preparing, injecting, running, failed };

class Plugin {
public:
    ~Plugin()
    {
        try {
            if (!shutdown_done)
                shutdown();
        } catch (...) {
        }
    }

    vise::Host host{nullptr};
    vise_handle_t tick_handle{};

    Stage stage = Stage::scanning;

    // Scan
    std::thread scan_thread;
    std::mutex scan_mutex;
    bool scan_done = false;
    ScanResult scan_result;

    // Prepared albums
    std::vector<AlbumRuntime> albums;
    bool prepared = false;
    uint64_t next_prepare_ms = 0;
    int prepare_failures = 0;
    uint64_t last_prepare_log_ms = 0;

    // Bridge / injector / images
    ViseBridge bridge;
    ProcessMemory process_memory;
    std::unique_ptr<WheelInjector> injector;
    bool bridge_ready = false;
    bool prereqs_ok = false;
    uint64_t image_base = 0;
    uint64_t next_prereq_ms = 0;
    int prereq_failures = 0;
    bool prereq_gave_up = false;

    // Hooks
    bool hooks_installed = false;
    vise_handle_t song_hook{};
    vise_handle_t artist_hook{};
    bool hooks_gave_up = false;

    // Injection
    bool injected = false;
    bool shutdown_done = false;
    uint64_t next_inject_ms = 0;
    int inject_failures = 0;
    uint64_t last_inject_log_ms = 0;

    // Audio / playback
    std::unique_ptr<PlaybackEngine> engine;
    PlaybackState playback;
    bool album_failed_for_session[kMaxAlbums] = {};
    bool engine_loaded = false;
    int engine_loaded_album = -1;
    int engine_loaded_track = -1;
    uint64_t engine_loaded_rev = 0;
    uint64_t engine_loaded_gen = 0;
    uint64_t generation_counter = 0;
    int consecutive_failures = 0;
    double last_position_sync_ms = 0;

    // Labels
    int labeled_album = -1;
    int labeled_track = -1;
    uint32_t owned_title_label = 0;
    uint32_t owned_artist_label = 0;
    uint64_t last_label_log_ms = 0;

    // Game state
    std::atomic<uint64_t> last_tick_ms{0};
    std::thread watchdog_thread;
    std::atomic<bool> stop_watchdog{false};
    int32_t last_game_timer = -1;
    double timer_still_seconds = 0.0;
    bool game_paused = false;
    bool last_in_vehicle = false;
    uint32_t last_station_hash = 0;
    bool last_radio_on = false;
    bool last_snapshot_valid = false;
    bool logged_no_audio = false;

    void log_both(LogLevel level, const std::string& message)
    {
        log_file(level, message);
        if (host) {
            vise_log_level_t vl = VISE_LOG_INFO;
            switch (level) {
            case LogLevel::debug: vl = VISE_LOG_DEBUG; break;
            case LogLevel::info: vl = VISE_LOG_INFO; break;
            case LogLevel::warn: vl = VISE_LOG_WARN; break;
            case LogLevel::error: vl = VISE_LOG_ERROR; break;
            }
            host.log(vl, message);
        }
    }

    void log_rate_limited(LogLevel level, uint64_t& last_ms, uint64_t interval_ms, const std::string& message)
    {
        const uint64_t now = now_ms();
        if (now - last_ms >= interval_ms) {
            last_ms = now;
            log_both(level, message);
        }
    }

    // --- Native helpers -----------------------------------------------------
    bool native_u32(uint64_t hash, uint32_t& out)
    {
        vise::NativeCall call;
        if (host.invoke_native(hash, call) != VISE_OK || call.ctx.return_count < 1)
            return false;
        out = call.return_u32();
        return true;
    }

    bool native_f32(uint64_t hash, float& out)
    {
        vise::NativeCall call;
        if (host.invoke_native(hash, call) != VISE_OK || call.ctx.return_count < 1)
            return false;
        out = call.return_f32();
        return true;
    }

    bool native_handle(uint64_t hash, const std::function<void(vise::NativeCall&)>& push,
                       vise::NativeHandle& out)
    {
        vise::NativeCall call;
        if (push)
            push(call);
        if (host.invoke_native(hash, call) != VISE_OK || call.ctx.return_count < 2)
            return false;
        out = call.return_handle();
        return true;
    }

    // --- Resource preparation ----------------------------------------------
    void clear_now_playing_labels()
    {
        if (owned_title_label != 0) {
            (void)bridge.text_key_release(owned_title_label);
            owned_title_label = 0;
        }
        if (owned_artist_label != 0) {
            (void)bridge.text_key_release(owned_artist_label);
            owned_artist_label = 0;
        }
        const int count = g_hook_album_count.load(std::memory_order_acquire);
        for (int i = 0; i < count && i < static_cast<int>(kMaxAlbums); ++i) {
            g_title_labels[i].store(0, std::memory_order_relaxed);
            g_artist_labels[i].store(0, std::memory_order_relaxed);
        }
        g_hook_station_hash.store(0, std::memory_order_release);
        labeled_album = -1;
        labeled_track = -1;
    }

    void clear_prepared()
    {
        clear_now_playing_labels();
        for (AlbumRuntime& runtime : albums) {
            if (runtime.picture_key != 0 && bridge.ready()) {
                const auto status = bridge.picture_release(runtime.picture_key);
                if (status != VISE_OK && status != VISE_ERR_NOT_FOUND) {
                    log_file(LogLevel::debug, "picture release returned " +
                                                  std::string(vise_status_name(status)) + " for " +
                                                  runtime.picture_name);
                }
                runtime.picture_key = 0;
            }
            if (runtime.name_label_hash != 0 && bridge.ready()) {
                (void)bridge.text_key_release(runtime.name_label_hash);
                runtime.name_label_hash = 0;
            }
        }
        albums.clear();
        prepared = false;
        g_hook_album_count.store(0, std::memory_order_release);
    }

    bool prepare_albums(std::string& why, bool& retryable)
    {
        retryable = false;
        clear_prepared();
        if (scan_result.albums.empty()) {
            why = "no albums found";
            return false;
        }
        if (!bridge.ready()) {
            why = "VISE Game UI bridge unavailable";
            retryable = true;
            return false;
        }
        std::vector<AlbumRuntime> next;
        next.reserve(scan_result.albums.size());
        for (const Album& album : scan_result.albums) {
            AlbumRuntime runtime;
            runtime.album = album;
            runtime.station_hash = album_station_hash(album.id, 0);
            // Station name label (wheel's station caption).
            uint32_t label_hash = 0;
            vise_status_t status = bridge.text_key(album.display_name, label_hash);
            if (status != VISE_OK || label_hash == 0) {
                why = "text_key('" + album.display_name + "') failed: " + vise_status_name(status);
                retryable = status == VISE_ERR_UNAVAILABLE || status == VISE_ERR_NOT_SUPPORTED;
                for (AlbumRuntime& made : next) {
                    if (made.picture_key) (void)bridge.picture_release(made.picture_key);
                    if (made.name_label_hash) (void)bridge.text_key_release(made.name_label_hash);
                }
                return false;
            }
            runtime.name_label_hash = label_hash;
            // Album cover: one TxdStore picture per album so two albums can have
            // two different 64-bit logo keys in their wheel UI records.
            const uint64_t cover_hash = raw_fnv1a64(album.cover.rgba.data(), album.cover.rgba.size());
            runtime.picture_name = "vialbum_" + hex64(fnv1a64(album.id)) + "_" + hex64(cover_hash);
            uint64_t picture_key = 0;
            status = bridge.picture_rgba(runtime.picture_name, album.cover.width, album.cover.height,
                                         album.cover.rgba.data(), album.cover.rgba.size(), picture_key);
            if (status != VISE_OK || picture_key == 0) {
                why = "picture_rgba('" + runtime.picture_name + "') failed: " + vise_status_name(status);
                retryable = status == VISE_ERR_UNAVAILABLE;
                (void)bridge.text_key_release(runtime.name_label_hash);
                for (AlbumRuntime& made : next) {
                    if (made.picture_key) (void)bridge.picture_release(made.picture_key);
                    if (made.name_label_hash) (void)bridge.text_key_release(made.name_label_hash);
                }
                return false;
            }
            runtime.picture_key = picture_key;
            log_file(LogLevel::info, "prepared album '" + album.display_name + "' id='" + album.id +
                                         "' station=0x" + hex64(runtime.station_hash) +
                                         " label=0x" + hex64(runtime.name_label_hash) +
                                         " picture=0x" + hex64(picture_key) +
                                         " cover=" + std::to_string(album.cover.width) + "x" +
                                         std::to_string(album.cover.height) + " tracks=" +
                                         std::to_string(album.tracks.size()));
            next.push_back(std::move(runtime));
        }
        albums = std::move(next);
        // Publish station hashes to the song-text hooks.
        const int count = std::min<int>(static_cast<int>(albums.size()), static_cast<int>(kMaxAlbums));
        for (int i = 0; i < count; ++i)
            g_station_hashes[i].store(albums[static_cast<size_t>(i)].station_hash, std::memory_order_relaxed);
        g_hook_album_count.store(count, std::memory_order_release);
        for (int i = 0; i < count; ++i) {
            g_title_labels[i].store(0, std::memory_order_relaxed);
            g_artist_labels[i].store(0, std::memory_order_relaxed);
        }
        // Playback library mirrors the scanned albums (stable id + durations).
        std::vector<LibraryAlbum> library;
        library.reserve(albums.size());
        for (const AlbumRuntime& runtime : albums) {
            LibraryAlbum entry;
            entry.id = runtime.album.id;
            for (const Track& track : runtime.album.tracks)
                entry.tracks.push_back({track.duration_seconds});
            library.push_back(std::move(entry));
        }
        playback.set_library(std::move(library));
        prepared = true;
        return true;
    }

    // --- Hooks --------------------------------------------------------------
    void unregister_hooks()
    {
        if (!hooks_installed)
            return;
        if (vise_handle_valid(song_hook))
            (void)host.unregister_hook(song_hook);
        if (vise_handle_valid(artist_hook))
            (void)host.unregister_hook(artist_hook);
        song_hook = {};
        artist_hook = {};
        hooks_installed = false;
        g_song_original = nullptr;
        g_artist_original = nullptr;
        g_hook_station_hash.store(0, std::memory_order_release);
        g_player_vehicle_lo.store(0, std::memory_order_relaxed);
        g_player_vehicle_hi.store(0, std::memory_order_relaxed);
    }

    // Returns true when both hooks are live. Fills retryable/gave-up flags.
    bool install_hooks(std::string& why, bool& retryable)
    {
        retryable = false;
        if (hooks_installed)
            return true;
        if (!host.has_capability("hooks")) {
            why = "this VISE host has no 'hooks' capability (needs ABI 1.6+)";
            return false;
        }
        auto install = [&](uint32_t rva, void* detour, const uint8_t* expected, uint32_t expected_len,
                           vise_handle_t& handle, SongTextFn& original) -> vise_status_t {
            vise_hook_desc_v1 desc{};
            desc.size = sizeof(desc);
            desc.target_rva = rva;
            desc.detour = detour;
            desc.original = reinterpret_cast<void**>(&original);
            desc.expected = expected;
            desc.expected_len = expected_len;
            return host.register_hook(&desc, &handle);
        };
        vise_handle_t song_handle{};
        vise_handle_t artist_handle{};
        SongTextFn song_orig = nullptr;
        SongTextFn artist_orig = nullptr;
        vise_status_t status = install(kSongTextRva, reinterpret_cast<void*>(&song_detour),
                                       kSongTextPrologue, sizeof(kSongTextPrologue), song_handle, song_orig);
        if (status != VISE_OK) {
            why = "register_hook(song text 0x4C0BBD0) failed: ";
            why += vise_status_name(status);
            retryable = status == VISE_ERR_UNAVAILABLE;
            return false;
        }
        status = install(kArtistTextRva, reinterpret_cast<void*>(&artist_detour),
                         kSongTextPrologue, sizeof(kSongTextPrologue), artist_handle, artist_orig);
        if (status != VISE_OK) {
            (void)host.unregister_hook(song_handle);
            why = "register_hook(artist text 0x4C0BD00) failed: ";
            why += vise_status_name(status);
            retryable = status == VISE_ERR_UNAVAILABLE;
            return false;
        }
        g_song_original = song_orig;
        g_artist_original = artist_orig;
        song_hook = song_handle;
        artist_hook = artist_handle;
        hooks_installed = true;
        log_both(LogLevel::info, "hooked radio song/artist text functions at game+0x4C0BBD0 / 0x4C0BD00");
        return true;
    }

    // --- Prerequisites ------------------------------------------------------
    bool check_prerequisites(std::string& why, bool& retryable)
    {
        retryable = false;
        if (!host.has_natives()) {
            why = "this VISE host has no 'natives' capability";
            return false;
        }
        vise_target_image_info_v1 info{};
        info.size = sizeof(info);
        const vise_status_t status = host.target_image(&info);
        if (status != VISE_OK || info.base_address == 0) {
            why = "target image is not matched yet (" + std::string(vise_status_name(status)) + ")";
            retryable = status == VISE_ERR_UNAVAILABLE;
            return false;
        }
        const std::string build(info.build.data ? info.build.data : "", info.build.len);
        if (build != kExpectedBuild) {
            why = "unsupported game build '" + build + "' (plugin targets 1.0.2.1)";
            return false;
        }
        image_base = info.base_address;
        if (!bridge_ready) {
            std::string bridge_why;
            if (!bridge.init(bridge_why)) {
                why = "VISE Game UI bridge not ready: " + bridge_why;
                retryable = true;
                return false;
            }
            bridge_ready = true;
            log_both(LogLevel::info, "VISE Game UI bridge ready (game build " + build +
                                         ", image base 0x" + hex64(image_base) + ")");
        }
        prereqs_ok = true;
        return true;
    }

    // --- Injection ----------------------------------------------------------
    bool attempt_injection(std::string& why, bool& retryable, bool& gave_up)
    {
        retryable = false;
        gave_up = false;
        std::string hook_why;
        bool hook_retryable = false;
        if (!install_hooks(hook_why, hook_retryable)) {
            why = hook_why;
            if (hook_retryable) {
                retryable = true;
                return false;
            }
            gave_up = true;
            return false;
        }
        if (!injector) {
            injector = std::make_unique<WheelInjector>(process_memory, kMaxAlbums);
        }
        if (!injector->attached()) {
            std::string attach_why;
            if (!injector->attach(image_base, &attach_why)) {
                why = "radio wheel injector attach: " + attach_why;
                retryable = true;
                return false;
            }
            log_both(LogLevel::info, "radio manager attached at 0x" + hex64(injector->radio_object()));
        }
        std::vector<WheelAlbumEntry> entries;
        entries.reserve(albums.size());
        for (const AlbumRuntime& runtime : albums) {
            WheelAlbumEntry entry;
            entry.album_id = runtime.album.id;
            entry.station_hash = runtime.station_hash;
            entry.label_hash = runtime.name_label_hash;
            entry.logo_key = runtime.picture_key;
            entry.texture_hash = joaat32(runtime.picture_name);
            entries.push_back(std::move(entry));
        }
        const InjectOutcome outcome = injector->ensure(entries);
        if (outcome.status == InjectStatus::ok && injector->applied()) {
            injected = true;
            log_both(LogLevel::info, "wheel injection: " + outcome.detail);
            for (const AlbumRuntime& runtime : albums)
                log_both(LogLevel::info, "  album '" + runtime.album.display_name + "' appends after stock station 22; station=0x" +
                                             hex64(runtime.station_hash) + " label=0x" +
                                             hex64(runtime.name_label_hash) + " picture=0x" +
                                             hex64(runtime.picture_key));
            return true;
        }
        why = "wheel injection " + std::string(inject_status_name(outcome.status)) + ": " + outcome.detail;
        if (outcome.status == InjectStatus::stale || outcome.status == InjectStatus::unsupported ||
            outcome.status == InjectStatus::capacity || outcome.status == InjectStatus::out_of_memory) {
            gave_up = true;
        } else if (outcome.status == InjectStatus::layout_mismatch &&
                   outcome.detail.find("collides") != std::string::npos) {
            gave_up = true;
        } else {
            retryable = true;
        }
        return false;
    }

    // --- Tick stages --------------------------------------------------------
    void start_scan()
    {
        ScanOptions options;
        options.cover_size = 256; // matches the 256x256 radio logo texture
        options.max_albums = kMaxAlbums;
        scan_thread = std::thread([this, options]() {
            ScanResult result = scan_albums(to_utf8(g_albums_dir), options, &probe_audio_file,
                                            file_log_sink());
            std::lock_guard<std::mutex> lock(scan_mutex);
            scan_result = std::move(result);
            scan_done = true;
        });
    }

    void consume_scan()
    {
        ScanResult result;
        {
            std::lock_guard<std::mutex> lock(scan_mutex);
            if (!scan_done)
                return;
            result = std::move(scan_result);
            scan_done = false;
        }
        if (scan_thread.joinable())
            scan_thread.join();
        for (const ScanIssue& issue : result.issues)
            log_file(LogLevel::warn, "scan issue: " + issue.path + " - " + issue.reason);
        log_both(LogLevel::info, format_log("scan finished: %zu album(s), %zu issue(s)",
                                            result.albums.size(), result.issues.size()));
        if (result.albums.empty()) {
            log_both(LogLevel::warn, "no playable album folders under " + to_utf8(g_albums_dir) +
                                         "; the stock radio is left untouched");
            stage = Stage::failed;
            return;
        }
        scan_result = std::move(result);
        stage = Stage::preparing;
    }

    void handle_preparing()
    {
        const uint64_t now = now_ms();
        if (now < next_prepare_ms)
            return;
        std::string why;
        bool retryable = false;
        if (!prepare_albums(why, retryable)) {
            ++prepare_failures;
            if (retryable && prepare_failures < 60) {
                next_prepare_ms = now + 2000;
                log_rate_limited(LogLevel::warn, last_prepare_log_ms, 10000,
                                 "preparing albums failed (will retry): " + why);
            } else {
                stage = Stage::failed;
                log_both(LogLevel::error, "cannot prepare albums; stock radio left untouched: " + why);
            }
            return;
        }
        log_both(LogLevel::info, format_log("prepared %zu album(s) with their own text keys and covers",
                                            albums.size()));
        stage = Stage::injecting;
    }

    void handle_injecting()
    {
        const uint64_t now = now_ms();
        if (now < next_inject_ms)
            return;
        std::string why;
        bool retryable = false;
        bool gave_up = false;
        if (attempt_injection(why, retryable, gave_up)) {
            stage = Stage::running;
            next_inject_ms = 0;
            return;
        }
        ++inject_failures;
        if (retryable && inject_failures < 30) {
            next_inject_ms = now + 2000;
            log_rate_limited(LogLevel::warn, last_inject_log_ms, 6000,
                             "wheel injection not ready (will retry): " + why);
            return;
        }
        stage = Stage::failed;
        log_both(LogLevel::error, "wheel injection failed; stock radio left untouched: " + why);
        unregister_hooks();
        if (prepared)
            clear_prepared();
    }

    // --- Runtime ------------------------------------------------------------
    struct Snapshot {
        bool valid = false;
        bool in_vehicle = false;
        vise::NativeHandle vehicle{};
        uint32_t station_hash = 0;
        bool radio_on = false;
        bool paused = false;
    };

    Snapshot read_snapshot(double dt)
    {
        Snapshot snap;
        if (!host.has_natives())
            return snap;
        vise::NativeHandle ped{};
        {
            vise::NativeCall call;
            if (host.invoke_native(kNPlayerPedId, call) != VISE_OK || call.ctx.return_count < 2)
                return snap;
            ped = call.return_handle();
        }
        uint32_t station_hash = 0;
        if (!native_u32(kNAudioPlayerStationHash, station_hash))
            return snap;
        if (!ped.valid()) {
            snap.valid = true;
            snap.station_hash = station_hash;
            snap.in_vehicle = false;
            snap.paused = game_paused;
            return snap;
        }
        vise::NativeHandle veh{};
        {
            vise::NativeCall call;
            call.push_handle(ped);
            call.push_bool(false);
            if (host.invoke_native(kNPedGetVehicle, call) != VISE_OK || call.ctx.return_count < 2)
                return snap;
            veh = call.return_handle();
        }
        bool radio_on = false;
        if (veh.valid()) {
            vise::NativeCall call;
            call.push_handle(veh);
            call.push_bool(false);
            if (host.invoke_native(kNAudioEntityRadioIsOn, call) != VISE_OK ||
                call.ctx.return_count < 1)
                return snap;
            radio_on = call.return_bool();
        }
        snap.valid = true;
        snap.in_vehicle = veh.valid();
        snap.vehicle = veh;
        snap.station_hash = station_hash;
        snap.radio_on = radio_on;
        snap.paused = game_paused;
        (void)dt;
        return snap;
    }

    void update_pause_state(double dt)
    {
        uint32_t game_timer = 0;
        float frame_time = 0.0f;
        if (!native_u32(kNMiscGetGameTimer, game_timer) || !native_f32(kNMiscGetFrameTime, frame_time)) {
            game_paused = false;
            return;
        }
        const int32_t timer = static_cast<int32_t>(game_timer);
        if (timer == last_game_timer) {
            timer_still_seconds += std::max(0.0, dt);
        } else {
            timer_still_seconds = 0.0;
        }
        last_game_timer = timer;
        const bool paused = frame_time <= 0.0f || timer_still_seconds > 0.15;
        if (paused != game_paused) {
            game_paused = paused;
            log_both(LogLevel::info, std::string("game ") + (paused ? "paused" : "resumed"));
        }
    }

    void update_selection(const Snapshot& snap)
    {
        if (!injector || !injected) {
            playback.set_game_available(false);
            return;
        }
        if (!snap.valid) {
            playback.set_game_available(false);
            return;
        }
        if (snap.in_vehicle) {
            if (!snap.radio_on) {
                if (playback.has_current()) {
                    playback.select_stock();
                    consecutive_failures = 0;
                    log_both(LogLevel::info, "car radio is off; local album audio stopped");
                }
            } else {
                const int album = injector->find_album_by_station_hash(snap.station_hash);
                if (album >= 0 && album < static_cast<int>(albums.size()) &&
                    !album_failed_for_session[album]) {
                    if (!playback.has_current() || playback.current_album() != album) {
                        playback.select_album(album);
                        consecutive_failures = 0;
                        log_both(LogLevel::info, "tuned album '" + albums[static_cast<size_t>(album)].album.display_name + "'");
                    }
                    playback.set_paused(snap.paused);
                    playback.set_game_available(true);
                } else {
                    if (playback.has_current()) {
                        playback.select_stock();
                        consecutive_failures = 0;
                        log_both(LogLevel::info, "tuned a stock station or radio off; local album audio stopped");
                    }
                }
            }
        } else {
            // Out of the vehicle: pause local music but remember the album so
            // getting back into a car still on that album resumes it.
            if (playback.has_current())
                playback.set_paused(snap.paused);
            playback.set_game_available(false);
        }
    }

    void update_hook_context(const Snapshot& snap)
    {
        if (snap.valid && snap.in_vehicle) {
            g_player_vehicle_lo.store(snap.vehicle.lo, std::memory_order_relaxed);
            g_player_vehicle_hi.store(snap.vehicle.hi, std::memory_order_relaxed);
        } else {
            g_player_vehicle_lo.store(0, std::memory_order_relaxed);
            g_player_vehicle_hi.store(0, std::memory_order_relaxed);
        }
    }

    void update_labels()
    {
        const int want_album = playback.has_current() ? playback.current_album() : -1;
        const int want_track = want_album >= 0 ? playback.current_track() : -1;
        if (want_album == labeled_album && want_track == labeled_track)
            return;
        // Release the previous song's labels and clear the hook answers.
        clear_now_playing_labels();
        if (want_album < 0 || want_album >= static_cast<int>(albums.size()))
            return;
        const Album& album = albums[static_cast<size_t>(want_album)].album;
        if (want_track < 0 || want_track >= static_cast<int>(album.tracks.size()))
            return;
        const Track& track = album.tracks[static_cast<size_t>(want_track)];
        uint32_t title_hash = 0;
        const vise_status_t status = bridge.text_key(track.title, title_hash);
        if (status != VISE_OK || title_hash == 0) {
            log_rate_limited(LogLevel::warn, last_label_log_ms, 5000,
                             "text_key for song title failed: " + std::string(vise_status_name(status)));
            return; // labeled stays -1; retried next tick
        }
        uint32_t artist_hash = 0;
        if (!track.artist.empty()) {
            const vise_status_t artist_status = bridge.text_key(track.artist, artist_hash);
            if (artist_status != VISE_OK)
                artist_hash = 0;
        }
        owned_title_label = title_hash;
        owned_artist_label = artist_hash;
        const int count = g_hook_album_count.load(std::memory_order_acquire);
        if (want_album < count && want_album < static_cast<int>(kMaxAlbums)) {
            g_title_labels[want_album].store(title_hash, std::memory_order_relaxed);
            g_artist_labels[want_album].store(artist_hash, std::memory_order_relaxed);
            g_hook_station_hash.store(albums[static_cast<size_t>(want_album)].station_hash,
                                      std::memory_order_release);
        }
        labeled_album = want_album;
        labeled_track = want_track;
    }

    void stop_engine_tracking()
    {
        if (engine_loaded && engine)
            engine->stop();
        engine_loaded = false;
        engine_loaded_album = -1;
        engine_loaded_track = -1;
        engine_loaded_rev = 0;
        engine_loaded_gen = 0;
    }

    void update_audio()
    {
        if (!engine)
            return;
        // Consume completion / failure flags for the generation we loaded.
        const uint64_t finished = engine->finished_generation();
        if (finished != 0) {
            if (engine_loaded && finished == engine_loaded_gen) {
                (void)engine->take_finished_generation();
                engine_loaded = false;
                consecutive_failures = 0;
                if (playback.has_current()) {
                    playback.on_track_finished();
                    log_file(LogLevel::info, format_log("album '%s': track finished, advancing to track %d",
                                                        playback.current_album_id().c_str(),
                                                        playback.current_track() + 1));
                }
            } else {
                (void)engine->take_finished_generation(); // stale completion from an old load
            }
        }
        const uint64_t failed = engine->failed_generation();
        if (failed != 0) {
            if (engine_loaded && failed == engine_loaded_gen) {
                (void)engine->take_failed_generation();
                const std::string error = engine->last_error();
                engine_loaded = false;
                ++consecutive_failures;
                const int album = playback.has_current() ? playback.current_album() : -1;
                const size_t track_count =
                    album >= 0 && album < static_cast<int>(albums.size())
                        ? albums[static_cast<size_t>(album)].album.tracks.size()
                        : 0;
                if (playback.has_current() && album >= 0 &&
                    static_cast<size_t>(consecutive_failures) < track_count) {
                    log_both(LogLevel::warn, "track failed (" + error + "); skipping to the next track");
                    playback.on_track_finished();
                } else {
                    if (album >= 0 && album < static_cast<int>(kMaxAlbums))
                        album_failed_for_session[album] = true;
                    log_both(LogLevel::error, "album cannot be played (" + error +
                                                  "); stopping local audio");
                    playback.select_stock();
                    consecutive_failures = 0;
                }
            } else {
                (void)engine->take_failed_generation();
            }
        }

        const uint64_t media_rev = playback.media_revision();
        if (playback.has_current()) {
            const int album = playback.current_album();
            const int track = playback.current_track();
            const bool same_media = engine_loaded && engine_loaded_album == album &&
                                    engine_loaded_track == track && engine_loaded_rev == media_rev;
            if (playback.output_enabled()) {
                if (!same_media) {
                    if (engine_loaded)
                        engine->stop();
                    const auto& tracks = albums[static_cast<size_t>(album)].album.tracks;
                    if (track >= 0 && track < static_cast<int>(tracks.size())) {
                        const Track& tr = tracks[static_cast<size_t>(track)];
                        ++generation_counter;
                        if (generation_counter == 0)
                            ++generation_counter;
                        engine->load_track(tr.path, tr.format, playback.position(), generation_counter);
                        engine_loaded = true;
                        engine_loaded_album = album;
                        engine_loaded_track = track;
                        engine_loaded_rev = media_rev;
                        engine_loaded_gen = generation_counter;
                        log_file(LogLevel::info, format_log("audio: loading '%s' (album '%s' track %d) at %.2fs",
                                                            tr.filename.c_str(),
                                                            albums[static_cast<size_t>(album)].album.display_name.c_str(),
                                                            track + 1, playback.position()));
                    }
                } else {
                    engine->resume();
                }
            } else if (same_media) {
                engine->pause();
            } else if (engine_loaded) {
                stop_engine_tracking();
            }
        } else if (engine_loaded) {
            stop_engine_tracking();
        }

        if (engine_loaded && engine_loaded_rev == media_rev && playback.output_enabled() &&
            engine->active_generation() == engine_loaded_gen) {
            playback.set_position(engine->position_seconds());
        }
    }

    void runtime_tick(double dt)
    {
        const uint64_t now = now_ms();
        last_tick_ms.store(now, std::memory_order_relaxed);
        update_pause_state(dt);
        const Snapshot snap = read_snapshot(dt);
        update_hook_context(snap);
        if (snap.valid) {
            if (snap.in_vehicle != last_in_vehicle) {
                last_in_vehicle = snap.in_vehicle;
                log_both(LogLevel::info, snap.in_vehicle ? "player entered a vehicle" : "player left the vehicle");
            }
            if (snap.station_hash != last_station_hash) {
                last_station_hash = snap.station_hash;
                log_both(LogLevel::info, format_log("game radio station hash now 0x%08X",
                                                    snap.station_hash));
            }
            if (snap.radio_on != last_radio_on) {
                last_radio_on = snap.radio_on;
                log_both(LogLevel::info, snap.radio_on ? "car radio on" : "car radio off");
            }
        } else if (last_snapshot_valid) {
            log_both(LogLevel::warn, "game state natives failed; pausing local album audio");
        }
        last_snapshot_valid = snap.valid;
        update_selection(snap);
        update_audio();
        update_labels();
    }

    void watchdog_loop()
    {
        while (!stop_watchdog.load(std::memory_order_relaxed)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            if (!engine)
                continue;
            const uint64_t last = last_tick_ms.load(std::memory_order_relaxed);
            if (last != 0 && now_ms() - last > 400) {
                // Script ticks stopped (pause menu, loading, game focus change):
                // pause local audio; the next tick resumes it if still wanted.
                engine->pause();
            }
        }
    }

    void on_tick(double dt)
    {
        if (!host)
            return;
        if (!(dt > 0.0 && dt < 10.0))
            dt = 0.016;
        switch (stage) {
        case Stage::scanning:
            consume_scan();
            return;
        case Stage::failed:
            return;
        default:
            break;
        }
        if (!prereqs_ok) {
            if (prereq_gave_up)
                return;
            const uint64_t now = now_ms();
            if (now >= next_prereq_ms) {
                std::string why;
                bool retryable = false;
                if (check_prerequisites(why, retryable)) {
                    prereqs_ok = true;
                } else {
                    ++prereq_failures;
                    if (retryable && prereq_failures < 30) {
                        next_prereq_ms = now + 2000;
                        log_rate_limited(LogLevel::warn, last_prepare_log_ms, 6000,
                                         "waiting for VISE/game prerequisites: " + why);
                    } else {
                        prereq_gave_up = true;
                        log_both(LogLevel::error, "cannot start game integration; stock radio left untouched: " + why);
                    }
                    return;
                }
            } else {
                return;
            }
        }
        if (stage == Stage::preparing) {
            handle_preparing();
            return;
        }
        if (stage == Stage::injecting) {
            handle_injecting();
            return;
        }
        if (stage == Stage::running) {
            runtime_tick(dt);
        }
    }

    // --- Lifecycle ----------------------------------------------------------
    bool init(const vise_host_api_v1* host_api, vise_plugin_info_v1* info)
    {
        host = vise::Host(host_api);
        if (host.check() != VISE_OK)
            return false;
        if (!host.has_capability("script_tick"))
            return false;
        if (host_api->size < sizeof(vise_host_api_v1))
            return false;
        if (vise::fill_info(info, kPluginName, kPluginVersion, kPluginAuthor) != VISE_OK)
            return false;

        // Resolve data directories next to the ASI: <parent>/VI-Album-Radio.
        std::filesystem::path home;
#ifdef _WIN32
        wchar_t override_buffer[32768];
        const DWORD override_len =
            GetEnvironmentVariableW(L"VI_ALBUM_RADIO_HOME", override_buffer, 32768);
        if (override_len > 0 && override_len < 32768)
            home = std::filesystem::path(std::wstring(override_buffer, override_len));
#endif
        if (home.empty())
            home = module_directory() / L"VI-Album-Radio";
        g_home_dir = home;
        g_albums_dir = library_root(g_home_dir);
        g_logs_dir = g_home_dir / L"logs";
        std::error_code ec;
        if (g_albums_dir == g_home_dir / L"Albums")
            std::filesystem::create_directories(g_albums_dir, ec);
        std::filesystem::create_directories(g_logs_dir, ec);
        {
            std::lock_guard<std::mutex> lock(g_log_mutex);
            g_log_file.open(g_logs_dir / L"radio.log", std::ios::app);
        }
        log_file(LogLevel::info, "=== VI Album Radio " + std::string(kPluginVersion) + " starting ===");
        log_file(LogLevel::info, "data directory: " + to_utf8(g_home_dir));
        log_file(LogLevel::info, "music library: " + to_utf8(g_albums_dir));

        engine = std::make_unique<PlaybackEngine>(std::make_unique<WaveOutSink>());
        std::string engine_error;
        if (!engine->start(engine_error)) {
            log_both(LogLevel::warn, "audio engine did not start: " + engine_error);
            engine.reset();
        }
        stop_watchdog.store(false);
        last_tick_ms.store(now_ms(), std::memory_order_relaxed);
        watchdog_thread = std::thread([this] { watchdog_loop(); });

        start_scan();
        stage = Stage::scanning;
        return true;
    }

    void shutdown()
    {
        if (shutdown_done)
            return;
        shutdown_done = true;
        stop_watchdog.store(true, std::memory_order_relaxed);
        if (watchdog_thread.joinable())
            watchdog_thread.join();
        if (scan_thread.joinable())
            scan_thread.join();
        clear_now_playing_labels();
        g_player_vehicle_lo.store(0, std::memory_order_relaxed);
        g_player_vehicle_hi.store(0, std::memory_order_relaxed);
        // Stop local audio before touching the wheel.
        if (engine) {
            engine->shutdown();
        }
        bool restored = true;
        if (injected && injector) {
            std::string detail;
            restored = injector->restore(detail);
            log_both(restored ? LogLevel::info : LogLevel::warn,
                     "wheel restore: " + detail);
        }
        if (restored && prepared)
            clear_prepared();
        unregister_hooks();
        if (vise_handle_valid(tick_handle))
            (void)host.unregister_tick(tick_handle);
        log_both(LogLevel::info, "=== VI Album Radio stopped ===");
        {
            std::lock_guard<std::mutex> lock(g_log_mutex);
            if (g_log_file.is_open())
                g_log_file.close();
        }
    }
};

Plugin* g_plugin = nullptr;
std::unique_ptr<Plugin> g_owner;

void VISE_CALL on_tick(void* user, double dt_seconds)
{
    auto* plugin = static_cast<Plugin*>(user);
    if (!plugin)
        return;
    try {
        plugin->on_tick(dt_seconds);
    } catch (...) {
        // Never let a C++ exception cross the VISE C ABI boundary.
    }
}

} // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    try {
        if (!host || !info)
            return VISE_ERR_INVALID_ARG;
        if (g_plugin)
            return VISE_ERR_ALREADY_REGISTERED;
        auto plugin = std::make_unique<Plugin>();
        if (!plugin->init(host, info))
            return VISE_ERR_NOT_SUPPORTED;
        vise_handle_t tick{};
        if (const auto status = plugin->host.register_tick(&on_tick, plugin.get(), &tick); status != VISE_OK) {
            plugin->shutdown();
            return status;
        }
        plugin->tick_handle = tick;
        g_plugin = plugin.get();
        g_owner = std::move(plugin);
        return VISE_OK;
    } catch (...) {
        g_owner.reset();
        g_plugin = nullptr;
        return VISE_ERR_INTERNAL;
    }
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host)
{
    try {
        if (!g_plugin || !host || g_plugin->host.get() != host)
            return;
        g_plugin->shutdown();
        g_owner.reset();
        g_plugin = nullptr;
    } catch (...) {
        g_owner.reset();
        g_plugin = nullptr;
    }
}
