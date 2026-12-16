#include "test_framework.hpp"

#include "platform/audio_decoder.hpp"
#include "platform/playback_engine.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <fstream>
#include <functional>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

using namespace viradio;

namespace {

std::string fixture(const std::string& rel)
{
    return std::string(VIRADIO_SOURCE_DIR) + "/tests/fixtures/" + rel;
}

bool wait_until(const std::function<bool()>& condition, int timeout_ms = 5000)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
    while (std::chrono::steady_clock::now() < deadline) {
        if (condition())
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return condition();
}

class FakeSink final : public IAudioSink {
public:
    bool open(uint32_t sample_rate, uint32_t channels, std::string& error) override
    {
        if (channels != 2 || sample_rate == 0) {
            error = "bad format";
            return false;
        }
        std::lock_guard<std::mutex> lock(mutex_);
        open_ = true;
        rate_ = sample_rate;
        played_ = 0;
        return true;
    }
    void close() override
    {
        std::lock_guard<std::mutex> lock(mutex_);
        open_ = false;
    }
    bool is_open() const override
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return open_;
    }
    void reset() override
    {
        std::lock_guard<std::mutex> lock(mutex_);
        played_ = 0;
        ++resets_;
        paused_ = false;
    }
    void pause() override
    {
        std::lock_guard<std::mutex> lock(mutex_);
        paused_ = true;
        ++pauses_;
    }
    void resume() override
    {
        std::lock_guard<std::mutex> lock(mutex_);
        paused_ = false;
    }
    bool write(const int16_t*, uint32_t frames) override
    {
        {
            std::unique_lock<std::mutex> lock(mutex_);
            ++writes_;
            cv_.notify_all();
            cv_.wait(lock, [this] { return gate_open_ || stopped_; });
            if (stopped_)
                return false;
            played_ += frames;
        }
        return true;
    }
    uint64_t played_frames() const override
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return played_;
    }
    uint32_t sample_rate() const override
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return rate_;
    }

    void set_gate(bool open)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        gate_open_ = open;
        cv_.notify_all();
    }
    int writes() const { std::lock_guard<std::mutex> lock(mutex_); return writes_; }
    int resets() const { std::lock_guard<std::mutex> lock(mutex_); return resets_; }
    int pauses() const { std::lock_guard<std::mutex> lock(mutex_); return pauses_; }
    bool paused() const { std::lock_guard<std::mutex> lock(mutex_); return paused_; }
    bool open_state() const { std::lock_guard<std::mutex> lock(mutex_); return open_; }
    void set_stopped()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopped_ = true;
        cv_.notify_all();
    }

private:
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    bool open_ = false;
    bool paused_ = false;
    bool gate_open_ = true;
    bool stopped_ = false;
    uint32_t rate_ = 0;
    uint64_t played_ = 0;
    int writes_ = 0;
    int resets_ = 0;
    int pauses_ = 0;
};

} // namespace

TEST(local_volume_parsing_and_stereo_levels)
{
    CHECK_EQ(parse_volume(" 35\r").value_or(-1), 35);
    CHECK_EQ(parse_volume("\xEF\xBB\xBF" "0").value_or(-1), 0);
    CHECK_EQ(parse_volume("100").value_or(-1), 100);
    for (const auto* bad : {"", "-1", "101", "20%", "30.5", "35abc", "999999999999"})
        CHECK(!parse_volume(bad));
    int16_t samples[] = {10000, -10000, 32767, -32768};
    apply_volume(samples, 2, 100, 100);
    CHECK_EQ(samples[2], 32767);
    CHECK_EQ(samples[3], -32768);
    apply_volume(samples, 2, kDefaultVolume, kDefaultVolume);
    CHECK_EQ(samples[0], 3500);
    CHECK_EQ(samples[1], -3500);
    CHECK_EQ(samples[2], 11468);
    CHECK_EQ(samples[3], -11469);
    apply_volume(samples, 2, 35, 0);
    CHECK(samples[0] > 0 && samples[0] == -samples[1]);
    CHECK_EQ(samples[2], 0);
    CHECK_EQ(samples[3], 0);
    apply_volume(samples, 2, 0, 0);
    CHECK_EQ(samples[0], 0);
    CHECK_EQ(samples[1], 0);
}

TEST(decoder_reads_mp3_flac_wav)
{
    for (const auto& [rel, format] : std::vector<std::pair<std::string, std::string>>{
             {"albums/01_夜航/01 - 沿海公路.mp3", "mp3"},
             {"albums/01_夜航/02 - 灯塔.flac", "flac"},
             {"albums/02_晴天/01 - 午后.wav", "wav"}}) {
        AudioDecoder decoder;
        std::string error;
        CHECK_MSG(decoder.open(fixture(rel), format, error), format + ": " + error);
        if (!decoder.is_open())
            continue;
        CHECK(decoder.sample_rate() >= 8000);
        CHECK(decoder.channels() >= 1);
        CHECK(decoder.duration_seconds() > 0.4);
        std::vector<int16_t> buffer(1024 * 2);
        const uint64_t first = decoder.read_stereo(buffer.data(), 1024);
        CHECK(first > 0);
        CHECK(first <= 1024);
        const bool seeked = decoder.seek_seconds(0.25);
        CHECK_MSG(seeked, format + " seek");
        const uint64_t after = decoder.read_stereo(buffer.data(), 256);
        CHECK(after > 0);
        // A second seek to the start must be accepted as well.
        CHECK(decoder.seek_seconds(0.0));
        CHECK(decoder.read_stereo(buffer.data(), 256) > 0);
    }
}

TEST(probe_rejects_missing_and_corrupt_files)
{
    double duration = 0.0;
    CHECK(probe_audio_file(fixture("albums/01_夜航/01 - 沿海公路.mp3"), "mp3", duration));
    CHECK(duration > 0.4);
    CHECK(!probe_audio_file(fixture("does-not-exist.mp3"), "mp3", duration));
    duration = 123.0;
    CHECK(!probe_audio_file(fixture("edge/good.png"), "mp3", duration));
    CHECK_NEAR(duration, 0.0, 1e-12);
    CHECK(!probe_audio_file(fixture("edge/good.png"), "unknown", duration));
}

TEST(engine_plays_and_reports_finished_generation)
{
    auto sink = std::make_unique<FakeSink>();
    FakeSink* raw = sink.get();
    PlaybackEngine engine(std::move(sink));
    std::string error;
    CHECK_MSG(engine.start(error), error);
    engine.load_track(fixture("albums/01_夜航/01 - 沿海公路.mp3"), "mp3", 0.0, 7);
    CHECK(wait_until([&] { return engine.finished_generation() == 7; }));
    CHECK_EQ(engine.take_finished_generation(), 7u);
    CHECK_EQ(engine.take_failed_generation(), 0u);
    CHECK(engine.device_ok());
    CHECK(raw->open_state());
    CHECK(raw->writes() > 0);
    CHECK(engine.sample_rate() >= 8000);
    CHECK(engine.duration_seconds() > 0.5);
    CHECK(engine.position_seconds() > 0.1);
    // Second track, different format, nonzero start position.
    engine.load_track(fixture("albums/01_夜航/02 - 灯塔.flac"), "flac", 0.3, 8);
    CHECK(wait_until([&] { return engine.finished_generation() == 8; }));
    CHECK_EQ(engine.take_finished_generation(), 8u);
    CHECK(raw->resets() >= 1); // second load reuses the open device after a reset
    CHECK_MSG(engine.last_error().empty(), engine.last_error());
    // Stop drops the active generation.
    engine.load_track(fixture("albums/02_晴天/01 - 午后.wav"), "wav", 0.0, 9);
    CHECK(wait_until([&] { return raw->writes() > 0; }));
    engine.stop();
    CHECK(wait_until([&] { return engine.active_generation() == 0; }));
    CHECK(raw->paused());
    // Missing file is reported as a failure for that generation.
    engine.load_track(fixture("does-not-exist.flac"), "flac", 0.0, 10);
    CHECK(wait_until([&] { return engine.failed_generation() == 10; }));
    CHECK_EQ(engine.take_failed_generation(), 10u);
    CHECK(!engine.last_error().empty());
    engine.shutdown();
    CHECK(!raw->open_state());
}

TEST(engine_cancels_late_loads_and_handles_pause)
{
    auto sink = std::make_unique<FakeSink>();
    FakeSink* raw = sink.get();
    raw->set_gate(false);
    PlaybackEngine engine(std::move(sink));
    std::string error;
    CHECK_MSG(engine.start(error), error);

    engine.load_track(fixture("albums/01_夜航/01 - 沿海公路.mp3"), "mp3", 0.0, 1);
    CHECK(wait_until([&] { return raw->writes() >= 1; }));
    // While generation 1 is stuck in a write, a newer request arrives.
    engine.load_track(fixture("albums/01_夜航/02 - 灯塔.flac"), "flac", 0.0, 2);
    raw->set_gate(true);
    CHECK(wait_until([&] { return engine.finished_generation() == 2; }));
    CHECK(engine.finished_generation() != 1);
    CHECK_EQ(engine.take_finished_generation(), 2u);

    // Pause mid-track: no more audio is written while paused.
    raw->set_gate(false);
    engine.load_track(fixture("albums/01_夜航/01 - 沿海公路.mp3"), "mp3", 0.0, 3);
    CHECK(wait_until([&] { return raw->writes() >= 1; }));
    engine.pause();
    raw->set_gate(true);
    CHECK(wait_until([&] { return raw->paused(); }));
    const int writes_at_pause = raw->writes();
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    CHECK_EQ(raw->writes(), writes_at_pause);
    engine.resume();
    CHECK(wait_until([&] { return engine.finished_generation() == 3; }));
    CHECK_EQ(engine.take_finished_generation(), 3u);
    engine.shutdown();
}
