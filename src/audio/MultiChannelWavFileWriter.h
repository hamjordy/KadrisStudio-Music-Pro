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
// Blocking interleaved PCM16 WAV writer for multi-input recording workers.
// Never call from the realtime audio callback.
class MultiChannelWavFileWriter
{
public:
    static constexpr std::uint16_t maximumChannels = 32;

    MultiChannelWavFileWriter() = default;
    MultiChannelWavFileWriter(const MultiChannelWavFileWriter&) = delete;
    MultiChannelWavFileWriter& operator=(const MultiChannelWavFileWriter&) = delete;
    ~MultiChannelWavFileWriter() { (void) close(); }

    [[nodiscard]] bool open(const std::string& path, std::uint32_t sampleRate,
                            std::uint16_t channelCount)
    {
        (void) close();
        if (path.empty() || sampleRate == 0 || channelCount == 0
            || channelCount > maximumChannels
            || sampleRate > std::numeric_limits<std::uint32_t>::max()
                / (static_cast<std::uint32_t>(channelCount) * 2u))
            return false;

        file_.open(path, std::ios::binary | std::ios::out | std::ios::trunc);
        if (!file_)
            return false;
        sampleRate_ = sampleRate;
        channelCount_ = channelCount;
        blockAlign_ = static_cast<std::uint16_t>(channelCount * 2u);
        dataBytes_ = 0;
        writeHeader(0);
        if (!file_)
        {
            file_.close();
            return false;
        }
        isOpen_ = true;
        return true;
    }

    // channels is a planar array: channels[channel][frame].
    [[nodiscard]] bool writePlanar(const float* const* channels, std::size_t frames)
    {
        if (!isOpen_ || (frames > 0 && channels == nullptr))
            return false;
        for (std::uint16_t channel = 0; channel < channelCount_; ++channel)
            if (frames > 0 && channels[channel] == nullptr)
                return false;

        constexpr std::uint64_t maximumDataBytes =
            std::numeric_limits<std::uint32_t>::max() - 36ull;
        if (dataBytes_ > maximumDataBytes
            || frames > (maximumDataBytes - dataBytes_) / blockAlign_)
            return false;

        for (std::size_t frame = 0; frame < frames; ++frame)
            for (std::uint16_t channel = 0; channel < channelCount_; ++channel)
                writeSample(channels[channel][frame]);

        dataBytes_ += static_cast<std::uint64_t>(frames) * blockAlign_;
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

    [[nodiscard]] std::uint16_t channelCount() const noexcept { return channelCount_; }
    [[nodiscard]] std::uint64_t dataBytes() const noexcept { return dataBytes_; }
    [[nodiscard]] bool isOpen() const noexcept { return isOpen_; }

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
        file_.write("WAVEfmt ", 8);
        writeU32(file_, 16u);
        writeU16(file_, 1u);
        writeU16(file_, channelCount_);
        writeU32(file_, sampleRate_);
        writeU32(file_, sampleRate_ * blockAlign_);
        writeU16(file_, blockAlign_);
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
        writeU16(file_, static_cast<std::uint16_t>(static_cast<std::int16_t>(scaled)));
    }

    std::ofstream file_;
    std::uint32_t sampleRate_ { 0 };
    std::uint16_t channelCount_ { 0 };
    std::uint16_t blockAlign_ { 0 };
    std::uint64_t dataBytes_ { 0 };
    bool isOpen_ { false };
};
} // namespace kadris::audio
