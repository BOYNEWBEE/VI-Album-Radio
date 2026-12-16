// Threaded playback engine: decodes one file at a time and writes PCM to an
// IAudioSink. The game/UI thread only posts requests and reads atomics.
#pragma once

#include "audio_decoder.hpp"
#include "audio_sink.hpp"
#include "../core/volume.hpp"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace viradio {

class PlaybackEngine {
public:
    explicit PlaybackEngine(std::unique_ptr<IAudioSink> sink);
    ~PlaybackEngine();
    PlaybackEngine(const PlaybackEngine&) = delete;
    PlaybackEngine& operator=(const PlaybackEngine&) = delete;

    bool start(std::string& error);
    void shutdown();

    // Replaces the current track. `generation` identifies this request; stale
    // completions/failures are reported with their own generation.
    void load_track(const std::string& utf8_path, const std::string& format,
                    double start_seconds, uint64_t generation);
    void pause();
    void resume();
    void stop();
    void set_volume(int percent) { volume_.store(std::clamp(percent, 0, 100), std::memory_order_relaxed); }
    int volume() const { return volume_.load(std::memory_order_relaxed); }

    uint64_t active_generation() const { return active_gen_.load(std::memory_order_acquire); }
    uint64_t finished_generation() const { return finished_gen_.load(std::memory_order_acquire); }
    uint64_t failed_generation() const { return failed_gen_.load(std::memory_order_acquire); }
    uint64_t take_finished_generation();
    uint64_t take_failed_generation();
    double position_seconds() const { return position_.load(std::memory_order_relaxed); }
    double duration_seconds() const { return duration_.load(std::memory_order_relaxed); }
    uint32_t sample_rate() const { return sample_rate_.load(std::memory_order_relaxed); }
    bool device_ok() const { return device_ok_.load(std::memory_order_relaxed); }
    bool sink_paused() const { return paused_desired_.load(std::memory_order_relaxed); }
    std::string last_error() const;

private:
    void worker();
    void fail(uint64_t generation, const std::string& message);
    void set_error(const std::string& message);

    std::unique_ptr<IAudioSink> sink_;
    std::thread thread_;
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    bool stop_requested_ = false;
    std::string pending_path_;
    std::string pending_format_;
    double pending_start_ = 0.0;
    std::atomic<uint64_t> desired_gen_{0};
    std::atomic<uint64_t> active_gen_{0};
    std::atomic<uint64_t> finished_gen_{0};
    std::atomic<uint64_t> failed_gen_{0};
    std::atomic<bool> paused_desired_{false};
    std::atomic<int> volume_{kDefaultVolume};
    std::atomic<double> position_{0.0};
    std::atomic<double> duration_{0.0};
    std::atomic<uint32_t> sample_rate_{0};
    std::atomic<bool> device_ok_{false};
    std::atomic<uint32_t> stop_counter_{0};
    std::atomic<uint32_t> pause_counter_{0};
    mutable std::mutex error_mutex_;
    std::string last_error_;
};

} // namespace viradio
