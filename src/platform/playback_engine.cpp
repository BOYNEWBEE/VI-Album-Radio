#include "playback_engine.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>

namespace viradio {

PlaybackEngine::PlaybackEngine(std::unique_ptr<IAudioSink> sink)
    : sink_(std::move(sink))
{
}

PlaybackEngine::~PlaybackEngine()
{
    shutdown();
}

bool PlaybackEngine::start(std::string& error)
{
    if (thread_.joinable()) {
        error = "playback engine already started";
        return false;
    }
    if (!sink_) {
        error = "no audio sink";
        return false;
    }
    stop_requested_ = false;
    thread_ = std::thread(&PlaybackEngine::worker, this);
    return true;
}

void PlaybackEngine::shutdown()
{
    if (!thread_.joinable())
        return;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_requested_ = true;
        desired_gen_.store(0, std::memory_order_release);
        paused_desired_.store(false, std::memory_order_release);
    }
    cv_.notify_all();
    thread_.join();
    if (sink_) {
        sink_->reset();
        sink_->close();
    }
    device_ok_.store(false, std::memory_order_relaxed);
}

void PlaybackEngine::set_error(const std::string& message)
{
    std::lock_guard<std::mutex> lock(error_mutex_);
    last_error_ = message;
}

std::string PlaybackEngine::last_error() const
{
    std::lock_guard<std::mutex> lock(error_mutex_);
    return last_error_;
}

void PlaybackEngine::fail(uint64_t generation, const std::string& message)
{
    set_error(message);
    if (generation != 0)
        failed_gen_.store(generation, std::memory_order_release);
    active_gen_.store(0, std::memory_order_release);
}

void PlaybackEngine::load_track(const std::string& utf8_path, const std::string& format,
                                double start_seconds, uint64_t generation)
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        pending_path_ = utf8_path;
        pending_format_ = format;
        pending_start_ = std::max(0.0, start_seconds);
        desired_gen_.store(generation, std::memory_order_release);
        paused_desired_.store(false, std::memory_order_release);
        active_gen_.store(generation, std::memory_order_release);
        finished_gen_.store(0, std::memory_order_release);
        failed_gen_.store(0, std::memory_order_release);
        position_.store(pending_start_, std::memory_order_relaxed);
        duration_.store(0.0, std::memory_order_relaxed);
    }
    cv_.notify_all();
}

void PlaybackEngine::pause()
{
    paused_desired_.store(true, std::memory_order_release);
}

void PlaybackEngine::resume()
{
    paused_desired_.store(false, std::memory_order_release);
}

void PlaybackEngine::stop()
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        desired_gen_.store(0, std::memory_order_release);
        paused_desired_.store(false, std::memory_order_release);
    }
    cv_.notify_all();
}

uint64_t PlaybackEngine::take_finished_generation()
{
    uint64_t expected = finished_gen_.load(std::memory_order_acquire);
    while (expected != 0) {
        if (finished_gen_.compare_exchange_weak(expected, 0, std::memory_order_acq_rel))
            return expected;
        if (finished_gen_.load(std::memory_order_acquire) == 0)
            return 0;
    }
    return 0;
}

uint64_t PlaybackEngine::take_failed_generation()
{
    uint64_t expected = failed_gen_.load(std::memory_order_acquire);
    while (expected != 0) {
        if (failed_gen_.compare_exchange_weak(expected, 0, std::memory_order_acq_rel))
            return expected;
        if (failed_gen_.load(std::memory_order_acquire) == 0)
            return 0;
    }
    return 0;
}

void PlaybackEngine::worker()
{
    AudioDecoder decoder;
    uint64_t local_gen = 0;
    double local_start = 0.0;
    uint32_t opened_rate = 0;
    bool paused_now = false;
    int previous_volume = volume();
    enum class Mode { idle, playing, finished_hold, failed_hold } mode = Mode::idle;
    std::vector<int16_t> buffer(1024 * 2);

    for (;;) {
        uint64_t wanted = desired_gen_.load(std::memory_order_acquire);
        bool stopping = false;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stopping = stop_requested_;
        }
        if (stopping)
            break;

        if (wanted != local_gen) {
            local_gen = wanted;
            previous_volume = volume();
            paused_now = false;
            finished_gen_.store(0, std::memory_order_release);
            failed_gen_.store(0, std::memory_order_release);
            if (local_gen == 0) {
                decoder.close();
                if (sink_->is_open()) {
                    sink_->reset();
                    sink_->pause();
                }
                mode = Mode::idle;
                active_gen_.store(0, std::memory_order_release);
                position_.store(0.0, std::memory_order_relaxed);
                duration_.store(0.0, std::memory_order_relaxed);
                continue;
            }
            std::string path;
            std::string format;
            double start = 0.0;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                path = pending_path_;
                format = pending_format_;
                start = pending_start_;
            }
            if (sink_->is_open())
                sink_->reset();
            else
                sink_->pause();
            std::string error;
            if (!decoder.open(path, format, error)) {
                fail(local_gen, "cannot open track: " + error);
                mode = Mode::failed_hold;
                continue;
            }
            const uint32_t rate = decoder.sample_rate();
            if (!sink_->is_open() || opened_rate != rate) {
                if (sink_->is_open())
                    sink_->close();
                if (!sink_->open(rate, 2, error)) {
                    device_ok_.store(false, std::memory_order_release);
                    fail(local_gen, "audio device unavailable: " + error);
                    decoder.close();
                    mode = Mode::failed_hold;
                    continue;
                }
                opened_rate = rate;
            }
            device_ok_.store(true, std::memory_order_release);
            sink_->resume();
            if (start > 0.0)
                (void)decoder.seek_seconds(start);
            local_start = start;
            position_.store(start, std::memory_order_relaxed);
            duration_.store(decoder.duration_seconds(), std::memory_order_relaxed);
            sample_rate_.store(rate, std::memory_order_relaxed);
            set_error("");
            mode = Mode::playing;
        }

        if (mode == Mode::playing) {
            const bool want_pause = paused_desired_.load(std::memory_order_acquire);
            if (want_pause != paused_now) {
                if (want_pause)
                    sink_->pause();
                else
                    sink_->resume();
                paused_now = want_pause;
            }
            if (paused_now) {
                // Keep the reported position stable while paused.
                std::unique_lock<std::mutex> lock(mutex_);
                cv_.wait_for(lock, std::chrono::milliseconds(20), [this, local_gen] {
                    return stop_requested_ ||
                           desired_gen_.load(std::memory_order_acquire) != local_gen ||
                           !paused_desired_.load(std::memory_order_acquire);
                });
                if (stop_requested_)
                    break;
                continue;
            }
            const uint64_t got = decoder.read_stereo(buffer.data(), 1024);
            if (got == 0) {
                finished_gen_.store(local_gen, std::memory_order_release);
                mode = Mode::finished_hold;
                active_gen_.store(0, std::memory_order_release);
                continue;
            }
            const uint32_t rate = decoder.sample_rate();
            if (rate > 0) {
                const double duration = decoder.duration_seconds();
                if (duration > 0.0)
                    duration_.store(duration, std::memory_order_relaxed);
            }
            const int target_volume = volume();
            apply_volume(buffer.data(), static_cast<size_t>(got), previous_volume, target_volume);
            previous_volume = target_volume;
            if (!sink_->write(buffer.data(), static_cast<uint32_t>(got))) {
                device_ok_.store(false, std::memory_order_release);
                fail(local_gen, "audio device write failed");
                mode = Mode::failed_hold;
                continue;
            }
            const uint32_t sr = decoder.sample_rate();
            if (sr > 0) {
                const double played = static_cast<double>(sink_->played_frames()) / sr;
                position_.store(local_start + played, std::memory_order_relaxed);
            }
            continue;
        }

        // Idle / hold states: wait for a new request (or pause toggle while idle).
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait_for(lock, std::chrono::milliseconds(25), [this, local_gen, mode, paused_now] {
            return stop_requested_ ||
                   desired_gen_.load(std::memory_order_acquire) != local_gen ||
                   (mode == Mode::playing &&
                    paused_desired_.load(std::memory_order_acquire) != paused_now);
        });
    }

    decoder.close();
    if (sink_->is_open()) {
        sink_->reset();
        sink_->close();
    }
    device_ok_.store(false, std::memory_order_relaxed);
    active_gen_.store(0, std::memory_order_release);
}

} // namespace viradio
