// Audio output abstraction. The Windows build uses waveOut (waveOutSink); the
// offline tests use a fake sink to exercise the playback engine.
#pragma once

#include <cstdint>
#include <string>

namespace viradio {

class IAudioSink {
public:
    virtual ~IAudioSink() = default;

    // Opens the device for interleaved 16-bit stereo at sample_rate.
    virtual bool open(uint32_t sample_rate, uint32_t channels, std::string& error) = 0;
    virtual void close() = 0;
    virtual bool is_open() const = 0;

    // Stops playback and drops everything queued (used on track changes/stop).
    virtual void reset() = 0;
    virtual void pause() = 0;
    virtual void resume() = 0;

    // Writes up to frames interleaved stereo frames. May block until a device
    // buffer is free. Returns false when the device failed.
    virtual bool write(const int16_t* interleaved_stereo, uint32_t frames) = 0;

    // Frames actually played since the last reset. Only called from the worker
    // thread that also calls write/reset/pause.
    virtual uint64_t played_frames() const = 0;
    virtual uint32_t sample_rate() const = 0;
};

} // namespace viradio
