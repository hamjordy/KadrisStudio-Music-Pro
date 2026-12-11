#pragma once

#include <cstdint>
#include <limits>
#include <optional>

namespace kadris::timeline
{
// Snap a sample position to the nearest grid line. Positions are represented
// in samples so the result is independent of the UI zoom level.
[[nodiscard]] inline std::optional<std::uint64_t>
snapSampleToGrid(std::uint64_t sample, std::uint64_t gridIntervalSamples) noexcept
{
    if (gridIntervalSamples == 0)
        return std::nullopt;

    const auto remainder = sample % gridIntervalSamples;
    if (remainder == 0)
        return sample;

    const auto distanceToNext = gridIntervalSamples - remainder;
    if (remainder < distanceToNext)
        return sample - remainder;

    // Avoid wrapping when the nearest grid point above the sample is out of range.
    if (distanceToNext > std::numeric_limits<std::uint64_t>::max() - sample)
        return sample - remainder;

    return sample + distanceToNext;
}
} // namespace kadris::timeline
