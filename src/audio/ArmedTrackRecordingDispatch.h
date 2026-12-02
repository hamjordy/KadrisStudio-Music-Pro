#pragma once

#include <array>
#include <cstddef>

namespace kadris::audio
{
// Dispatches a prepared armed-track bus to one mono recording worker per track.
// Call only from the audio callback: workers must already be started and the
// bus/worker arrays must be prepared before recording begins.
template <typename Worker, std::size_t MaximumTracks>
[[nodiscard]] inline bool dispatchArmedTrackInputs(
    const std::array<const float*, MaximumTracks>& bus,
    const std::array<std::size_t, MaximumTracks>& destinationTracks,
    std::size_t busSize,
    const std::array<Worker*, MaximumTracks>& workers,
    std::size_t frames) noexcept
{
    if (busSize > MaximumTracks || (busSize != 0 && frames != 0 && busSize == 0))
        return false;

    bool allAccepted = true;
    for (std::size_t channel = 0; channel < busSize; ++channel)
    {
        const auto track = destinationTracks[channel];
        if (bus[channel] == nullptr || track >= MaximumTracks || workers[track] == nullptr)
        {
            allAccepted = false;
            continue;
        }

        const float* monoInput = bus[channel];
        if (!workers[track]->pushPlanar(&monoInput, 1, frames))
            allAccepted = false;
    }
    return allAccepted;
}
} // namespace kadris::audio
