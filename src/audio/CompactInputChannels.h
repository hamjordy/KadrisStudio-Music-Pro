#pragma once

#include <array>
#include <cstddef>

namespace kadris::audio
{
// Compacts enabled hardware input pointers into a fixed-size buffer.
// Safe to call from an audio callback: no allocation, locks, or I/O.
template <std::size_t MaximumChannels>
[[nodiscard]] inline std::size_t compactInputChannels(
    const float* const* inputChannels,
    std::size_t inputChannelCount,
    std::array<const float*, MaximumChannels>& compacted) noexcept
{
    compacted.fill(nullptr);
    if (inputChannels == nullptr)
        return 0;

    std::size_t activeCount = 0;
    for (std::size_t channel = 0;
         channel < inputChannelCount && activeCount < MaximumChannels;
         ++channel)
    {
        if (inputChannels[channel] != nullptr)
            compacted[activeCount++] = inputChannels[channel];
    }
    return activeCount;
}
} // namespace kadris::audio
