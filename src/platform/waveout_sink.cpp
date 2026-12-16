#include "waveout_sink.hpp"

#include <algorithm>
#include <cstring>

namespace viradio {

#ifdef _WIN32

WaveOutSink::~WaveOutSink()
{
    close();
}

void WaveOutSink::clear_slots()
{
    for (Slot& slot : slots_) {
        slot.prepared = false;
        slot.queued = false;
        slot.frames = 0;
        slot.header = {};
    }
}

void WaveOutSink::unprepare_all()
{
    if (!device_)
        return;
    for (Slot& slot : slots_) {
        if (slot.prepared) {
            waveOutUnprepareHeader(device_, &slot.header, sizeof(WAVEHDR));
            slot.prepared = false;
        }
        slot.queued = false;
        slot.frames = 0;
    }
}

bool WaveOutSink::open(uint32_t sample_rate, uint32_t channels, std::string& error)
{
    close();
    if (sample_rate == 0 || channels != 2) {
        error = "waveOut sink needs a sample rate and stereo output";
        return false;
    }
    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 2;
    format.nSamplesPerSec = sample_rate;
    format.wBitsPerSample = 16;
    format.nBlockAlign = static_cast<WORD>(format.nChannels * format.wBitsPerSample / 8);
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;
    format.cbSize = 0;

    event_ = CreateEventW(nullptr, FALSE /* auto reset */, FALSE, nullptr);
    if (!event_) {
        error = "CreateEvent failed for waveOut";
        return false;
    }
    const MMRESULT mm = waveOutOpen(&device_, WAVE_MAPPER, &format,
                                    reinterpret_cast<DWORD_PTR>(event_), 0, CALLBACK_EVENT);
    if (mm != MMSYSERR_NOERROR) {
        error = "waveOutOpen failed (code " + std::to_string(static_cast<unsigned long>(mm)) + ")";
        CloseHandle(event_);
        event_ = nullptr;
        device_ = nullptr;
        return false;
    }
    sample_rate_ = sample_rate;
    channels_ = channels;
    played_frames_ = 0;
    paused_ = false;
    for (Slot& slot : slots_) {
        slot = Slot{};
        slot.data.resize(static_cast<size_t>(kFramesPerBuffer) * 2u);
    }
    return true;
}

void WaveOutSink::close()
{
    if (device_) {
        waveOutReset(device_);
        unprepare_all();
        waveOutClose(device_);
        device_ = nullptr;
    }
    if (event_) {
        CloseHandle(event_);
        event_ = nullptr;
    }
    sample_rate_ = 0;
    channels_ = 0;
    played_frames_ = 0;
    paused_ = false;
    clear_slots();
}

bool WaveOutSink::is_open() const
{
    return device_ != nullptr;
}

void WaveOutSink::harvest()
{
    for (Slot& slot : slots_) {
        if (slot.queued && (slot.header.dwFlags & WHDR_DONE)) {
            played_frames_ += slot.frames;
            slot.queued = false;
            // Leave the header prepared; write() unprepares before reusing it.
        }
    }
}

void WaveOutSink::reset()
{
    if (!device_)
        return;
    waveOutReset(device_);
    unprepare_all();
    if (event_)
        ResetEvent(event_);
    played_frames_ = 0;
    paused_ = false;
    // waveOutReset may leave the device paused; make sure it is running again.
    waveOutRestart(device_);
}

void WaveOutSink::pause()
{
    if (device_ && !paused_) {
        waveOutPause(device_);
        paused_ = true;
    }
}

void WaveOutSink::resume()
{
    if (device_ && paused_) {
        waveOutRestart(device_);
        paused_ = false;
    }
}

bool WaveOutSink::write(const int16_t* interleaved_stereo, uint32_t frames)
{
    if (!device_ || !interleaved_stereo || frames == 0)
        return device_ != nullptr;
    constexpr uint64_t kStallTimeoutMs = 2000;
    uint64_t waited_ms = 0;
    Slot* free_slot = nullptr;
    for (;;) {
        harvest();
        free_slot = nullptr;
        for (Slot& slot : slots_) {
            if (!slot.queued) {
                free_slot = &slot;
                break;
            }
        }
        if (free_slot)
            break;
        const DWORD wait = WaitForSingleObject(event_, 20);
        waited_ms += 20;
        if (wait == WAIT_FAILED)
            return false;
        if (waited_ms >= kStallTimeoutMs) {
            harvest();
            bool any_free = false;
            for (const Slot& slot : slots_)
                any_free = any_free || !slot.queued;
            if (!any_free)
                return false;
        }
    }

    Slot& slot = *free_slot;
    const uint32_t copy_frames = std::min(frames, kFramesPerBuffer);
    if (slot.prepared) {
        waveOutUnprepareHeader(device_, &slot.header, sizeof(WAVEHDR));
        slot.prepared = false;
    }
    std::memcpy(slot.data.data(), interleaved_stereo,
                static_cast<size_t>(copy_frames) * 2u * sizeof(int16_t));
    slot.header = {};
    slot.header.lpData = reinterpret_cast<LPSTR>(slot.data.data());
    slot.header.dwBufferLength = copy_frames * 2u * sizeof(int16_t);
    MMRESULT mm = waveOutPrepareHeader(device_, &slot.header, sizeof(WAVEHDR));
    if (mm != MMSYSERR_NOERROR)
        return false;
    slot.prepared = true;
    slot.frames = copy_frames;
    slot.queued = true;
    mm = waveOutWrite(device_, &slot.header, sizeof(WAVEHDR));
    if (mm != MMSYSERR_NOERROR) {
        slot.queued = false;
        return false;
    }
    if (copy_frames < frames) {
        // Caller chunks are never larger than one device buffer; guard anyway.
        return write(interleaved_stereo + static_cast<size_t>(copy_frames) * 2u,
                     frames - copy_frames);
    }
    return true;
}

#else // !_WIN32

WaveOutSink::~WaveOutSink() = default;
bool WaveOutSink::open(uint32_t, uint32_t, std::string& error)
{
    error = "waveOut is only available on Windows";
    return false;
}
void WaveOutSink::close() {}
bool WaveOutSink::is_open() const { return false; }
void WaveOutSink::reset() {}
void WaveOutSink::pause() {}
void WaveOutSink::resume() {}
bool WaveOutSink::write(const int16_t*, uint32_t) { return false; }
uint64_t WaveOutSink::played_frames() const { return 0; }
uint32_t WaveOutSink::sample_rate() const { return 0; }

#endif

} // namespace viradio
