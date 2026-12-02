#pragma once

#include <array>
#include <cstddef>

namespace kadris::audio
{
// Resolves track input assignments against the compacted active hardware inputs.
// Returns zero for invalid/duplicate assignments; performs no allocation or I/O.
template <std::size_t MaximumTracks>
[[nodiscard]] inline std::size_t selectRecordingInputs(
    const float* const* availableInputs,
    std::size_t availableInputCount,
    const std::size_t* selectedInputIndices,
    std::size_t selectedTrackCount,
    std::array<const float*, MaximumTracks>& routedInputs) noexcept
{
    routedInputs.fill(nullptr);
    if (availableInputs == nullptr || selectedInputIndices == nullptr
        || selectedTrackCount == 0 || selectedTrackCount > MaximumTracks
        || selectedTrackCount > availableInputCount)
        return 0;

    for (std::size_t track = 0; track < selectedTrackCount; ++track)
    {
        const auto input = selectedInputIndices[track];
        if (input >= availableInputCount || availableInputs[input] == nullptr)
        {
            routedInputs.fill(nullptr);
            return 0;
        }
        for (std::size_t previous = 0; previous < track; ++previous)
        {
            if (selectedInputIndices[previous] == input)
            {
                routedInputs.fill(nullptr);
                return 0;
            }
        }
        routedInputs[track] = availableInputs[input];
    }
    return selectedTrackCount;
}
} // namespace kadris::audio
