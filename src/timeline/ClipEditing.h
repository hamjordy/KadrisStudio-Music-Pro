#pragma once

#include <cstdint>
#include <limits>
#include <optional>
#include <utility>

namespace kadris::timeline
{
// A non-owning description of the source and timeline range represented by a
// clip. Splitting changes only these ranges; the underlying audio stays shared
// by its owner and is never copied by this operation.
struct ClipRegion
{
    std::uint64_t timelineStart { 0 };
    std::uint64_t sourceOffset { 0 };
    std::uint64_t length { 0 };
};

[[nodiscard]] inline std::optional<std::pair<ClipRegion, ClipRegion>>
splitClipRegion(const ClipRegion& clip, std::uint64_t splitAtTimelineSample) noexcept
{
    if (clip.length < 2
        || clip.timelineStart > std::numeric_limits<std::uint64_t>::max() - clip.length
        || clip.sourceOffset > std::numeric_limits<std::uint64_t>::max() - clip.length)
        return std::nullopt;

    const auto clipEnd = clip.timelineStart + clip.length;
    if (splitAtTimelineSample <= clip.timelineStart || splitAtTimelineSample >= clipEnd)
        return std::nullopt;

    const auto leftLength = splitAtTimelineSample - clip.timelineStart;
    const auto rightLength = clip.length - leftLength;
    const ClipRegion left { clip.timelineStart, clip.sourceOffset, leftLength };
    const ClipRegion right {
        splitAtTimelineSample,
        clip.sourceOffset + leftLength,
        rightLength
    };
    return std::pair<ClipRegion, ClipRegion> { left, right };
}
} // namespace kadris::timeline
