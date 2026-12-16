// waveOut (winmm) implementation of IAudioSink. Always 16-bit stereo PCM.
#pragma once

#include "audio_sink.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#endif

namespace viradio {

class WaveOutSink final : public IAudioSink {
public:
    WaveOutSink() = default;
    ~WaveOutSink() override;
    WaveOutSink(const WaveOutSink&) = delete;
    WaveOutSink& operator=(const WaveOutSink&) = delete;

    bool open(uint32_t sample_rate, uint32_t channels, std::string& error) override;
    void close() override;
    bool is_open() const override;
    void reset() override;
    void pause() override;
    void resume() override;
    bool write(const int16_t* interleaved_stereo, uint32_t frames) override;
    uint64_t played_frames() const override { return played_frames_; }
    uint32_t sample_rate() const override { return sample_rate_; }

private:
#ifdef _WIN32
    static constexpr size_t kBuffers = 8;
    static constexpr uint32_t kFramesPerBuffer = 1024;

    struct Slot {
        WAVEHDR header{};
        std::vector<int16_t> data;
        bool prepared = false;
        bool queued = false;
        uint32_t frames = 0;
        uint64_t queued_at = 0;
    };

    void harvest();
    void unprepare_all();
    void clear_slots();

    HWAVEOUT device_ = nullptr;
    HANDLE event_ = nullptr;
    std::array<Slot, kBuffers> slots_{};
    uint32_t sample_rate_ = 0;
    uint32_t channels_ = 0;
    uint64_t played_frames_ = 0;
    bool paused_ = false;
#endif
};

} // namespace viradio
