#pragma once

#include <optional>
#include <string>

namespace kadris::audio
{
enum class AudioBackend
{
    automatic,
    asio,
    wasapi,
    directSound
};

struct AudioDeviceConfig
{
    AudioBackend backend { AudioBackend::automatic };
    double sampleRate { 48000.0 };
    unsigned int bufferSize { 256 };
    unsigned int inputChannels { 0 };
    unsigned int outputChannels { 2 };

    [[nodiscard]] static bool isSupportedSampleRate(double rate) noexcept
    {
        constexpr double supported[] {
            44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0
        };

        for (const auto candidate : supported)
            if (rate == candidate)
                return true;

        return false;
    }

    [[nodiscard]] static bool isSupportedBufferSize(unsigned int size) noexcept
    {
        switch (size)
        {
            case 32: case 64: case 128: case 256:
            case 512: case 1024: case 2048: case 4096:
                return true;
            default:
                return false;
        }
    }

    [[nodiscard]] std::optional<std::string> validate() const
    {
        if (!isSupportedSampleRate(sampleRate))
            return "Unsupported sample rate. Choose 44.1, 48, 88.2, 96, 176.4 or 192 kHz.";

        if (!isSupportedBufferSize(bufferSize))
            return "Unsupported buffer size. Choose 32, 64, 128, 256, 512, 1024, 2048 or 4096 samples.";

        if (inputChannels > 64 || outputChannels > 64)
            return "Channel count must be between 0 and 64.";

        if (inputChannels == 0 && outputChannels == 0)
            return "At least one input or output channel must be enabled.";

        return std::nullopt;
    }
};
} // namespace kadris::audio
