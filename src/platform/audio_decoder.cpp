#include "audio_decoder.hpp"
#include "../core/text_util.hpp"

#include <algorithm>
#include <climits>
#include <cstdio>
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#include <cstring>
#include <vector>

#define DR_MP3_IMPLEMENTATION
#define DR_FLAC_IMPLEMENTATION
#define DR_WAV_IMPLEMENTATION
#include "dr_mp3.h"
#include "dr_flac.h"
#include "dr_wav.h"

namespace viradio {

AudioDecoder::AudioDecoder() = default;

AudioDecoder::~AudioDecoder()
{
    close();
}

void AudioDecoder::close()
{
    switch (kind_) {
    case Kind::ogg:
        stb_vorbis_close(ogg_);
        ogg_ = nullptr;
        break;
    case Kind::mp3:
        drmp3_uninit(&mp3_);
        break;
    case Kind::flac:
        if (flac_)
            drflac_close(flac_);
        flac_ = nullptr;
        break;
    case Kind::wav:
        drwav_uninit(&wav_);
        break;
    case Kind::none:
        break;
    }
    kind_ = Kind::none;
    sample_rate_ = 0;
    channels_ = 0;
    total_frames_ = 0;
}

bool AudioDecoder::open(const std::string& utf8_path, const std::string& format, std::string& error)
{
    close();
    const auto wide = path_from_utf8(utf8_path);
    if (format == "ogg") {
        FILE* file = _wfopen(wide.c_str(), L"rb");
        // stb owns the FILE even if parsing the stream fails.
        if (!file || !(ogg_ = stb_vorbis_open_file(file, 1, nullptr, nullptr))) {
            error = "cannot open Ogg Vorbis stream";
            return false;
        }
        kind_ = Kind::ogg;
        const auto info = stb_vorbis_get_info(ogg_);
        sample_rate_ = info.sample_rate;
        channels_ = info.channels;
        total_frames_ = stb_vorbis_stream_length_in_samples(ogg_);
        if (!sample_rate_ || !channels_) {
            error = "invalid Vorbis stream parameters";
            close();
            return false;
        }
        return true;
    }
    if (format == "mp3") {
        std::memset(&mp3_, 0, sizeof(mp3_));
        if (!drmp3_init_file_w(&mp3_, wide.c_str(), nullptr)) {
            error = "dr_mp3 could not open the file";
            return false;
        }
        kind_ = Kind::mp3;
        // Forces the first frame: sample rate / channel count become valid.
        drmp3_uint64 total = drmp3_get_pcm_frame_count(&mp3_);
        sample_rate_ = mp3_.sampleRate;
        channels_ = mp3_.channels;
        total_frames_ = total;
        if (sample_rate_ == 0 || channels_ == 0) {
            error = "dr_mp3 reported no audio stream";
            close();
            return false;
        }
        return true;
    }
    if (format == "flac") {
        flac_ = drflac_open_file_w(wide.c_str(), nullptr);
        if (!flac_) {
            error = "dr_flac could not open the file";
            return false;
        }
        kind_ = Kind::flac;
        sample_rate_ = flac_->sampleRate;
        channels_ = flac_->channels;
        total_frames_ = flac_->totalPCMFrameCount;
        if (sample_rate_ == 0 || channels_ == 0) {
            error = "dr_flac reported no audio stream";
            close();
            return false;
        }
        return true;
    }
    if (format == "wav") {
        std::memset(&wav_, 0, sizeof(wav_));
        if (!drwav_init_file_w(&wav_, wide.c_str(), nullptr)) {
            error = "dr_wav could not open the file";
            return false;
        }
        kind_ = Kind::wav;
        sample_rate_ = wav_.sampleRate;
        channels_ = wav_.channels;
        total_frames_ = wav_.totalPCMFrameCount;
        if (sample_rate_ == 0 || channels_ == 0) {
            error = "dr_wav reported no audio stream";
            close();
            return false;
        }
        return true;
    }
    error = "unsupported audio format: " + format;
    return false;
}

double AudioDecoder::duration_seconds() const
{
    if (kind_ == Kind::none || sample_rate_ == 0)
        return 0.0;
    return static_cast<double>(total_frames_) / sample_rate_;
}

uint64_t AudioDecoder::read_stereo(int16_t* out, uint64_t frames)
{
    if (kind_ == Kind::none || !out || frames == 0)
        return 0;
    if (kind_ == Kind::ogg) {
        const auto n = static_cast<int>(std::min<uint64_t>(frames, INT_MAX / 2));
        return stb_vorbis_get_samples_short_interleaved(ogg_, 2, out, n * 2);
    }
    const uint32_t ch = channels_ == 0 ? 1 : channels_;
    if (ch == 2) {
        switch (kind_) {
        case Kind::mp3: return drmp3_read_pcm_frames_s16(&mp3_, frames, out);
        case Kind::flac: return drflac_read_pcm_frames_s16(flac_, frames, out);
        case Kind::wav: return drwav_read_pcm_frames_s16(&wav_, frames, out);
        default: return 0;
        }
    }
    // Convert mono / surround by decoding in small blocks.
    constexpr uint64_t kBlockFrames = 256;
    std::vector<int16_t> tmp;
    tmp.resize(static_cast<size_t>(kBlockFrames) * ch);
    uint64_t produced = 0;
    while (produced < frames) {
        const uint64_t want = std::min<uint64_t>(kBlockFrames, frames - produced);
        uint64_t got = 0;
        switch (kind_) {
        case Kind::mp3: got = drmp3_read_pcm_frames_s16(&mp3_, want, tmp.data()); break;
        case Kind::flac: got = drflac_read_pcm_frames_s16(flac_, want, tmp.data()); break;
        case Kind::wav: got = drwav_read_pcm_frames_s16(&wav_, want, tmp.data()); break;
        default: break;
        }
        if (got == 0)
            break;
        for (uint64_t i = 0; i < got; ++i) {
            int16_t l = tmp[static_cast<size_t>(i * ch)];
            int16_t r = ch == 1 ? l : tmp[static_cast<size_t>(i * ch + 1)];
            out[(produced + i) * 2] = l;
            out[(produced + i) * 2 + 1] = r;
        }
        produced += got;
        if (got < want)
            break;
    }
    return produced;
}

bool AudioDecoder::seek_frame(uint64_t frame)
{
    switch (kind_) {
    case Kind::ogg: return frame <= UINT_MAX && stb_vorbis_seek(ogg_, static_cast<unsigned>(frame));
    case Kind::mp3: return drmp3_seek_to_pcm_frame(&mp3_, frame) != 0;
    case Kind::flac: return drflac_seek_to_pcm_frame(flac_, frame) != 0;
    case Kind::wav: return drwav_seek_to_pcm_frame(&wav_, frame) != 0;
    default: return false;
    }
}

bool AudioDecoder::seek_seconds(double seconds)
{
    if (kind_ == Kind::none || sample_rate_ == 0)
        return false;
    seconds = std::max(0.0, seconds);
    if (total_frames_ > 0) {
        const double max_seconds = duration_seconds();
        if (seconds >= max_seconds)
            seconds = std::max(0.0, max_seconds - 0.05);
    }
    const auto frame = static_cast<uint64_t>(seconds * sample_rate_);
    return seek_frame(frame);
}

bool probe_audio_file(const std::string& utf8_path, const std::string& format,
                      double& duration_seconds)
{
    duration_seconds = 0.0;
    AudioDecoder decoder;
    std::string error;
    if (!decoder.open(utf8_path, format, error))
        return false;
    int16_t sample[512 * 2] = {};
    uint64_t got = decoder.read_stereo(sample, 512);
    if (got == 0)
        return false;
    duration_seconds = decoder.duration_seconds();
    return true;
}

} // namespace viradio
