#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace kadris::audio
{
struct TakeSource
{
    std::string name;
    std::uint64_t sampleCount { 0 };
};

struct CompRegion
{
    std::uint64_t timelineStart { 0 };
    std::uint64_t sourceOffset { 0 };
    std::uint64_t length { 0 };
    std::size_t takeIndex { 0 };
};

// Non-owning arrangement model for selecting sections from recorded takes.
// Mutations happen on the UI/model thread; audio rendering consumes a snapshot.
class TakeLaneSet
{
public:
    [[nodiscard]] std::size_t addTake(std::string name, std::uint64_t sampleCount)
    {
        if (sampleCount == 0 || name.empty())
            return invalidIndex;
        takes_.push_back({ std::move(name), sampleCount });
        return takes_.size() - 1;
    }

    [[nodiscard]] bool addCompRegion(CompRegion region)
    {
        if (region.length == 0 || region.takeIndex >= takes_.size()
            || region.timelineStart > std::numeric_limits<std::uint64_t>::max() - region.length)
            return false;

        const auto& take = takes_[region.takeIndex];
        if (region.sourceOffset > take.sampleCount
            || region.length > take.sampleCount - region.sourceOffset)
            return false;

        const auto end = region.timelineStart + region.length;
        const auto position = std::lower_bound(regions_.begin(), regions_.end(), region.timelineStart,
            [](const CompRegion& existing, std::uint64_t start)
            {
                return existing.timelineStart < start;
            });

        if (position != regions_.begin())
        {
            const auto& previous = *std::prev(position);
            if (previous.timelineStart + previous.length > region.timelineStart)
                return false;
        }
        if (position != regions_.end() && end > position->timelineStart)
            return false;

        regions_.insert(position, region);
        return true;
    }

    [[nodiscard]] bool removeCompRegion(std::uint64_t timelineStart) noexcept
    {
        const auto position = std::lower_bound(regions_.begin(), regions_.end(), timelineStart,
            [](const CompRegion& existing, std::uint64_t start)
            {
                return existing.timelineStart < start;
            });
        if (position == regions_.end() || position->timelineStart != timelineStart)
            return false;
        regions_.erase(position);
        return true;
    }

    struct SourcePosition
    {
        std::size_t takeIndex { 0 };
        std::uint64_t sourceSample { 0 };
    };

    // Resolve a timeline sample to the immutable source take and source sample.
    // Gaps intentionally return nullopt so callers can render silence there.
    [[nodiscard]] std::optional<SourcePosition> sourceAt(std::uint64_t timelineSample) const noexcept
    {
        const auto position = std::upper_bound(regions_.begin(), regions_.end(), timelineSample,
            [](std::uint64_t sample, const CompRegion& region)
            {
                return sample < region.timelineStart;
            });
        if (position == regions_.begin())
            return std::nullopt;

        const auto& region = *std::prev(position);
        const auto offset = timelineSample - region.timelineStart;
        if (offset >= region.length)
            return std::nullopt;
        return SourcePosition { region.takeIndex, region.sourceOffset + offset };
    }

    [[nodiscard]] const std::vector<TakeSource>& takes() const noexcept { return takes_; }
    [[nodiscard]] const std::vector<CompRegion>& compRegions() const noexcept { return regions_; }
    [[nodiscard]] static constexpr std::size_t invalidIndex = std::numeric_limits<std::size_t>::max();

private:
    std::vector<TakeSource> takes_;
    std::vector<CompRegion> regions_;
};
} // namespace kadris::audio
