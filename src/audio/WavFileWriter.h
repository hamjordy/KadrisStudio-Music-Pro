#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <limits>
#include <string>

namespace kadris::audio
{
// Blocking PCM16 WAV writer. Call only from a worker thread, never the
// realtime audio callback. The writer emits interleaved stereo samples.
class WavFileWriter
{
public:
    WavFileWriter() = default;
    WavFileWriter(const WavFileWriter&) = delete;
    WavFileWriter& operator=(const WavFileWriter&) = delete;

    ~WavFileWriter() { close(); }

    [[nodiscard]] bool open(const std::string& path, std::uint32_t sampleRate)
    {
        close();
        if (path.empty() || sampleRate == 0
            || sampleRate > std::numeric_limits<std::uint32_t>::max() / 4u)
            return false;

        file_.open(path, std::ios::binary | std::ios::out | std::ios::trunc);
        if (!file_)
            return false;

        sampleRate_ = sampleRate;
        dataBytes_ = 0;
        writeHeader(0);
        if (!file_)
        {
            close();
            return false;
        }
        isOpen_ = true;
        return true;
    }

    [[nodiscard]] bool writeStereo(const float* left, const float* right,
                                   std::size_t frames)
    {
        if (!isOpen_ || (frames > 0 && (left == nullptr || right == nullptr)))
            return false;

        constexpr std::uint64_t maximumDataBytes =
            std::numeric_limits<std::uint32_t>::max() - 36ull;
        if (frames > (maximumDataBytes - dataBytes_) / 4ull)
            return false;

        for (std::size_t i = 0; i < frames; ++i)
        {
            writeSample(left[i]);
            writeSample(right[i]);
        }

        const auto bytes = static_cast<std::uint64_t>(frames) * 4ull;
        dataBytes_ += bytes;
        return static_cast<bool>(file_);
    }

    [[nodiscard]] bool close()
    {
        if (!file_.is_open())
        {
            isOpen_ = false;
            return true;
        }

        bool success = true;
        if (isOpen_)
        {
            file_.seekp(0, std::ios::beg);
            writeHeader(static_cast<std::uint32_t>(dataBytes_));
            file_.flush();
            success = static_cast<bool>(file_);
        }
        file_.close();
        isOpen_ = false;
        return success;
    }

    [[nodiscard]] bool isOpen() const noexcept { return isOpen_; }
    [[nodiscard]] std::uint64_t dataBytes() const noexcept { return dataBytes_; }

private:
    static void writeU16(std::ostream& out, std::uint16_t value)
    {
        const char bytes[] { static_cast<char>(value & 0xffu),
                             static_cast<char>((value >> 8u) & 0xffu) };
        out.write(bytes, 2);
    }

    static void writeU32(std::ostream& out, std::uint32_t value)
    {
        const char bytes[] { static_cast<char>(value & 0xffu),
                             static_cast<char>((value >> 8u) & 0xffu),
                             static_cast<char>((value >> 16u) & 0xffu),
                             static_cast<char>((value >> 24u) & 0xffu) };
        out.write(bytes, 4);
    }

    void writeHeader(std::uint32_t payloadBytes)
    {
        file_.write("RIFF", 4);
        writeU32(file_, 36u + payloadBytes);
        file_.write("WAVE", 4);
        file_.write("fmt ", 4);
        writeU32(file_, 16u);
        writeU16(file_, 1u); // PCM
        writeU16(file_, 2u); // stereo
        writeU32(file_, sampleRate_);
        writeU32(file_, sampleRate_ * 4u);
        writeU16(file_, 4u); // block alignment
        writeU16(file_, 16u);
        file_.write("data", 4);
        writeU32(file_, payloadBytes);
        file_.seekp(0, std::ios::end);
    }

    void writeSample(float sample)
    {
        if (!std::isfinite(sample))
            sample = 0.0f;
        const auto bounded = std::clamp(sample, -1.0f, 1.0f);
        const auto scaled = bounded <= -1.0f ? -32768
            : static_cast<int>(std::lround(bounded * 32767.0f));
        writeU16(file_, static_cast<std::uint16_t>(
            static_cast<std::int16_t>(scaled)));
    }

    std::ofstream file_;
    std::uint32_t sampleRate_ { 0 };
    std::uint64_t dataBytes_ { 0 };
    bool isOpen_ { false };
};
} // namespace kadris::audio
