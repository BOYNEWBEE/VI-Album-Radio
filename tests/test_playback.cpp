#include "test_framework.hpp"

#include "core/playback_state.hpp"

using namespace viradio;

namespace {
std::vector<LibraryAlbum> make_library()
{
    LibraryAlbum a;
    a.id = "01_夜航";
    a.tracks = {{1.0}, {2.0}};
    LibraryAlbum b;
    b.id = "02_晴天";
    b.tracks = {{3.0}};
    return {a, b};
}
} // namespace

TEST(playback_select_pause_and_stop)
{
    PlaybackState state;
    state.set_library(make_library());
    CHECK(!state.has_current());
    CHECK(!state.output_enabled());
    CHECK(state.select_album(0));
    CHECK(state.has_current());
    CHECK_EQ(state.current_album(), 0);
    CHECK_EQ(state.current_track(), 0);
    CHECK(state.output_enabled());
    CHECK_NEAR(state.duration(), 1.0, 1e-9);
    CHECK_EQ(state.current_album_id(), std::string("01_夜航"));
    // Selecting the same album again is not a change.
    CHECK(!state.select_album(0));
    // Syncing position changes duration readout.
    state.set_position(0.6);
    CHECK_NEAR(state.position(), 0.6, 1e-9);
    // Pause stops output but keeps the album/track/position.
    state.set_paused(true);
    CHECK(!state.output_enabled());
    CHECK(state.has_current());
    CHECK_NEAR(state.position(), 0.6, 1e-9);
    state.set_paused(false);
    CHECK(state.output_enabled());
    // Game unavailable (pause menu / left vehicle / radio off).
    state.set_game_available(false);
    CHECK(!state.output_enabled());
    state.set_game_available(true);
    CHECK(state.output_enabled());
    // Back to stock clears selection but saves the point.
    state.select_stock();
    CHECK(!state.has_current());
    CHECK(!state.output_enabled());
    const auto saved = state.saved_point("01_夜航");
    CHECK(saved.has_value());
    if (saved) {
        CHECK_EQ(saved->track, 0);
        CHECK_NEAR(saved->position, 0.6, 1e-9);
    }
    // Re-selecting restores that point.
    CHECK(state.select_album(0));
    CHECK_NEAR(state.position(), 0.6, 1e-9);
}

TEST(headphones_follow_player_station_without_vehicle_power)
{
    PlaybackState state;
    state.set_library(make_library());
    // Vehicle retains its last station while off. On foot there is no vehicle switch.
    state.update_radio(true, true, false, 0, false);
    CHECK(!state.output_enabled());
    state.update_radio(true, false, false, -1, false);
    CHECK(!state.has_current());
    state.update_radio(true, false, false, 0, false);
    CHECK(state.output_enabled());
    state.set_position(0.55);
    state.update_radio(true, false, false, -1, false);
    CHECK(!state.output_enabled());
    state.update_radio(true, false, false, 0, false);
    CHECK_NEAR(state.position(), 0.55, 1e-6);
    state.update_radio(true, false, false, 1, false);
    CHECK_EQ(state.current_album(), 1);
    CHECK(state.output_enabled());
    state.update_radio(true, false, false, 1, true);
    CHECK(!state.output_enabled());
    state.update_radio(false, false, false, 1, false);
    CHECK(!state.output_enabled());
    state.update_radio(true, false, false, 1, false);
    CHECK(state.output_enabled());
    const auto rev = state.media_revision();
    state.update_radio(true, true, true, 1, false);
    CHECK_EQ(state.media_revision(), rev);
    CHECK(state.output_enabled());
    state.update_radio(true, true, false, 1, false);
    CHECK(!state.has_current());
    state.update_radio(true, true, true, 0, false);
    CHECK(state.output_enabled());
    CHECK_NEAR(state.position(), 0.55, 1e-6);
    state.update_radio(true, false, false, -1, false);
    CHECK(!state.output_enabled());
}

TEST(playback_album_loops_and_resumes)
{
    PlaybackState state;
    state.set_library(make_library());
    CHECK(state.select_album(0));
    CHECK(state.on_track_finished()); // track 1
    CHECK_EQ(state.current_track(), 1);
    CHECK_NEAR(state.position(), 0.0, 1e-9);
    CHECK_NEAR(state.duration(), 2.0, 1e-9);
    state.set_position(1.25);
    CHECK(state.on_track_finished()); // loops to track 0
    CHECK_EQ(state.current_track(), 0);
    CHECK_NEAR(state.position(), 0.0, 1e-9);
    // Save A at track 1 / 0.5 and switch to B, then back.
    state.on_track_finished();
    state.set_position(0.5);
    CHECK_EQ(state.current_track(), 1);
    CHECK(state.select_album(1));
    CHECK_EQ(state.current_album(), 1);
    CHECK_EQ(state.current_track(), 0);
    CHECK_NEAR(state.position(), 0.0, 1e-9);
    CHECK(state.select_album(0));
    CHECK_EQ(state.current_album(), 0);
    CHECK_EQ(state.current_track(), 1);
    CHECK_NEAR(state.position(), 0.5, 1e-9);
    // B has its own saved point.
    CHECK(state.select_album(1));
    state.set_position(2.0);
    state.select_stock();
    CHECK(state.select_album(1));
    CHECK_NEAR(state.position(), 2.0, 1e-9);
}

TEST(playback_library_update_keeps_identity)
{
    PlaybackState state;
    state.set_library(make_library());
    CHECK(state.select_album(1));
    state.set_position(1.5);
    // Sort order changes (folder renamed prefix): identity "02_晴天" now first.
    std::vector<LibraryAlbum> updated;
    updated.push_back({"02_晴天", {{3.0}, {4.0}}});
    updated.push_back({"01_夜航", {{1.0}}});
    state.set_library(updated);
    CHECK(state.has_current());
    CHECK_EQ(state.current_album(), 0);
    CHECK_EQ(state.current_album_id(), std::string("02_晴天"));
    CHECK_NEAR(state.position(), 1.5, 1e-9);
    // Album removed: no stale selection remains.
    std::vector<LibraryAlbum> without;
    without.push_back({"01_夜航", {{1.0}}});
    state.set_library(without);
    CHECK(!state.has_current());
    CHECK(!state.output_enabled());
    // Out-of-range selections are refused.
    CHECK(!state.select_album(-1));
    CHECK(!state.select_album(5));
}

TEST(playback_revision_tracks_engine_relevant_changes)
{
    PlaybackState state;
    state.set_library(make_library());
    const uint64_t r0 = state.revision();
    CHECK(state.select_album(0));
    const uint64_t r1 = state.revision();
    CHECK(r1 > r0);
    state.set_position(0.1); // position sync does not require reloading media
    CHECK_EQ(state.revision(), r1);
    state.set_paused(true);
    CHECK(state.revision() > r1);
    const uint64_t r2 = state.revision();
    state.set_paused(true); // no change
    CHECK_EQ(state.revision(), r2);
    state.set_game_available(false);
    CHECK(state.revision() > r2);
}
