#pragma once

#include <array>
#include <cstddef>
#include <limits>

namespace kadris::audio
{
// Builds a compact recording bus in armed-track order. inputAssignments stores
// zero-based compact hardware-input indices; unarmed tracks are ignored.
// Invalid, duplicate or unavailable assignments reject the entire bus.
template <std::size_t MaximumTracks>
[[nodiscard]] inline std::size_t buildArmedTrackInputBus(
    const bool* armedTracks,
    const std::size_t* inputAssignments,
    std::size_t trackCount,
    const float* const* availableInputs,
    std::size_t availableInputCount,
    std::array<const float*, MaximumTracks>& bus,
    std::array<std::size_t, MaximumTracks>& destinationTracks) noexcept
{
    bus.fill(nullptr);
    destinationTracks.fill(std::numeric_limits<std::size_t>::max());
    if (armedTracks == nullptr || inputAssignments == nullptr
        || availableInputs == nullptr || trackCount > MaximumTracks)
        return 0;

    std::array<std::size_t, MaximumTracks> assignedInputs {};
    std::size_t busSize = 0;
    for (std::size_t track = 0; track < trackCount; ++track)
    {
        if (!armedTracks[track])
            continue;

        const auto input = inputAssignments[track];
        if (input >= availableInputCount || availableInputs[input] == nullptr
            || busSize == MaximumTracks)
        {
            bus.fill(nullptr);
            destinationTracks.fill(std::numeric_limits<std::size_t>::max());
            return 0;
        }

        for (std::size_t previous = 0; previous < busSize; ++previous)
        {
            if (assignedInputs[previous] == input)
            {
                bus.fill(nullptr);
                destinationTracks.fill(std::numeric_limits<std::size_t>::max());
                return 0;
            }
        }

        bus[busSize] = availableInputs[input];
        destinationTracks[busSize] = track;
        assignedInputs[busSize] = input;
        ++busSize;
    }
    return busSize;
}
} // namespace kadris::audio
