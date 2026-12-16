#include "playback_state.hpp"

#include <algorithm>

namespace viradio {

namespace {
const std::string kEmptyId;
}

void PlaybackState::set_library(std::vector<LibraryAlbum> albums)
{
    const std::string was_id = current_album_id();
    const int was_track = current_track_;
    const double was_position = position_;
    library_ = std::move(albums);
    if (!was_id.empty()) {
        const int idx = find_album(was_id);
        if (idx >= 0) {
            current_album_ = idx;
            const int count = static_cast<int>(library_[idx].tracks.size());
            current_track_ = count > 0 ? std::clamp(was_track, 0, count - 1) : 0;
            position_ = std::max(0.0, was_position);
        } else {
            current_album_ = -1;
            current_track_ = 0;
            position_ = 0.0;
        }
    }
    ++media_revision_;
    touch();
}

int PlaybackState::find_album(const std::string& id) const
{
    for (size_t i = 0; i < library_.size(); ++i) {
        if (library_[i].id == id)
            return static_cast<int>(i);
    }
    return -1;
}

void PlaybackState::save_current()
{
    if (current_album_ < 0 || current_album_ >= static_cast<int>(library_.size()))
        return;
    saved_[library_[static_cast<size_t>(current_album_)].id] = {current_track_, position_};
}

bool PlaybackState::select_album(int index)
{
    if (index < 0 || index >= static_cast<int>(library_.size()))
        return false;
    if (has_current() && current_album_ == index)
        return false;
    save_current();
    const LibraryAlbum& album = library_[static_cast<size_t>(index)];
    current_album_ = index;
    auto it = saved_.find(album.id);
    if (it != saved_.end() && !album.tracks.empty()) {
        current_track_ = std::clamp(it->second.track, 0, static_cast<int>(album.tracks.size()) - 1);
        position_ = std::max(0.0, it->second.position);
    } else {
        current_track_ = 0;
        position_ = 0.0;
    }
    paused_ = false;
    ++media_revision_;
    touch();
    return true;
}

void PlaybackState::update_radio(bool player_ready, bool in_vehicle, bool vehicle_radio_on,
                                 int album, bool paused)
{
    set_game_available(player_ready);
    if (!player_ready)
        return;
    // Vehicles retain the last station hash even while the radio is off.
    // On foot, the player's station hash changes with headphone tuning and
    // returns to zero when the portable radio is switched off.
    if ((in_vehicle && !vehicle_radio_on) || album < 0 || album >= album_count()) {
        select_stock();
        return;
    }
    select_album(album);
    set_paused(paused);
}

void PlaybackState::select_stock()
{
    if (!has_current() && !paused_)
        return;
    save_current();
    current_album_ = -1;
    current_track_ = 0;
    position_ = 0.0;
    paused_ = false;
    ++media_revision_;
    touch();
}

double PlaybackState::duration() const
{
    if (!has_current())
        return 0.0;
    const auto& tracks = library_[static_cast<size_t>(current_album_)].tracks;
    if (current_track_ < 0 || current_track_ >= static_cast<int>(tracks.size()))
        return 0.0;
    return std::max(0.0, tracks[static_cast<size_t>(current_track_)].duration_seconds);
}

const std::string& PlaybackState::current_album_id() const
{
    if (!has_current())
        return kEmptyId;
    return library_[static_cast<size_t>(current_album_)].id;
}

void PlaybackState::set_paused(bool paused)
{
    if (paused_ == paused)
        return;
    paused_ = paused;
    touch();
}

void PlaybackState::set_game_available(bool available)
{
    if (game_available_ == available)
        return;
    game_available_ = available;
    touch();
}

void PlaybackState::set_position(double seconds)
{
    const double clamped = std::max(0.0, seconds);
    if (position_ == clamped)
        return;
    position_ = clamped;
    save_current();
}

bool PlaybackState::on_track_finished()
{
    if (!has_current())
        return false;
    const auto& tracks = library_[static_cast<size_t>(current_album_)].tracks;
    if (tracks.empty())
        return false;
    current_track_ = (current_track_ + 1) % static_cast<int>(tracks.size());
    position_ = 0.0;
    save_current();
    ++media_revision_;
    touch();
    return true;
}

std::optional<PlaybackState::SavedPoint> PlaybackState::saved_point(const std::string& album_id) const
{
    const auto it = saved_.find(album_id);
    if (it == saved_.end())
        return std::nullopt;
    return it->second;
}

} // namespace viradio
