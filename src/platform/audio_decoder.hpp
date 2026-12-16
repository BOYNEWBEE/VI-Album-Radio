// Decoders (dr_mp3 / dr_flac / dr_wav / stb_vorbis). Decoding is
// always converted to interleaved 16-bit stereo by the caller-facing reads.
#pragma once

#include <cstdint>
#include <string>

#include "dr_mp3.h"
#include "dr_flac.h"
#include "dr_wav.h"

struct stb_vorbis;
namespace viradio {

class AudioDecoder {
public:
    AudioDecoder();
    ~AudioDecoder();
    AudioDecoder(const AudioDecoder&) = delete;
    AudioDecoder& operator=(const AudioDecoder&) = delete;

    bool open(const std::string& utf8_path, const std::string& format, std::string& error);
    void close();
    bool is_open() const { return kind_ != Kind::none; }

    uint32_t sample_rate() const { return sample_rate_; }
    uint32_t channels() const { return channels_; }
    uint64_t total_frames() const { return total_frames_; }
    double duration_seconds() const;

    // Reads up to `frames` interleaved stereo frames. Returns frames actually
    // produced (0 at end of stream or on error). Mono sources are duplicated.
    uint64_t read_stereo(int16_t* out, uint64_t frames);

    bool seek_frame(uint64_t frame);
    bool seek_seconds(double seconds);

private:
    enum class Kind { none, mp3, flac, wav, ogg };
    stb_vorbis* ogg_ = nullptr;
    Kind kind_ = Kind::none;
    drmp3 mp3_{};
    drflac* flac_ = nullptr;
    drwav wav_{};
    uint32_t sample_rate_ = 0;
    uint32_t channels_ = 0;
    uint64_t total_frames_ = 0;
    std::string scratch_; // one-frame scratch for mono/surround conversion
};

// Opens with the matching decoder, verifies at least one frame decodes and
// reports the duration. Used by the scanner and tests.
bool probe_audio_file(const std::string& utf8_path, const std::string& format,
                      double& duration_seconds);

} // namespace viradio
