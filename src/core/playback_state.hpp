// Game-session playback bookkeeping, independent of the audio device.
//
// The state machine answers: which album is tuned, which track it is on and
// where, whether local audio should be playing, and what each album should
// resume to when the player comes back. It never touches game memory.
#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace viradio {

struct LibraryTrack {
    double duration_seconds = 0.0;
};

struct LibraryAlbum {
    std::string id;                     // stable album identity (folder name)
    std::vector<LibraryTrack> tracks;
    bool operator==(const LibraryAlbum& other) const {
        if (id != other.id || tracks.size() != other.tracks.size())
            return false;
        for (size_t i = 0; i < tracks.size(); ++i) {
            if (tracks[i].duration_seconds != other.tracks[i].duration_seconds)
                return false;
        }
        return true;
    }
};

class PlaybackState {
public:
    void set_library(std::vector<LibraryAlbum> albums);

    const std::vector<LibraryAlbum>& library() const { return library_; }
    int album_count() const { return static_cast<int>(library_.size()); }

    // Tuning changes. select_album resumes that album's saved track/position.
    bool select_album(int index);
    void select_stock(); // back to a stock station / radio off: save and clear
    // album is -1 for a stock station, no station, or an unavailable album.
    void update_radio(bool player_ready, bool in_vehicle, bool vehicle_radio_on,
                      int album, bool paused);

    bool has_current() const { return current_album_ >= 0; }
    int current_album() const { return current_album_; }
    int current_track() const { return current_track_; }
    double position() const { return position_; }
    double duration() const;
    const std::string& current_album_id() const;

    bool paused() const { return paused_; }
    bool game_available() const { return game_available_; }
    bool output_enabled() const { return has_current() && !paused_ && game_available_; }

    void set_paused(bool paused);
    void set_game_available(bool available);
    void set_position(double seconds);

    // Called when the audio engine reports the current track reached its end.
    // Advances to the next track (looping to the first) and resets position.
    bool on_track_finished();

    // Changes whenever the engine must re-read the desired media state.
    uint64_t revision() const { return revision_; }
    // Changes only when the selected media (album/track/restart) changes.
    // Pause and vehicle-availability changes do not bump it.
    uint64_t media_revision() const { return media_revision_; }

    // Persisted per-album resume point (index into library / track / seconds).
    struct SavedPoint {
        int track = 0;
        double position = 0.0;
    };
    std::optional<SavedPoint> saved_point(const std::string& album_id) const;

private:
    void save_current();
    void touch() { ++revision_; }
    int find_album(const std::string& id) const;

    std::vector<LibraryAlbum> library_;
    std::map<std::string, SavedPoint> saved_; // keyed by stable album id
    int current_album_ = -1;
    int current_track_ = 0;
    double position_ = 0.0;
    bool paused_ = false;
    bool game_available_ = true;
    uint64_t revision_ = 1;
    uint64_t media_revision_ = 1;
};

} // namespace viradio
