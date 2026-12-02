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
        if (!isValidRegion(region))
            return false;

        const auto position = std::lower_bound(regions_.begin(), regions_.end(), region.timelineStart,
            [](const CompRegion& existing, std::uint64_t start)
            {
                return existing.timelineStart < start;
            });

        if (overlaps(position, region))
            return false;

        regions_.insert(position, region);
        return true;
    }

    // Replace the source take/offset (and optionally the duration) of the
    // region beginning at timelineStart. Validation happens before mutation,
    // so a rejected edit leaves the current comp unchanged.
    [[nodiscard]] bool replaceCompRegion(CompRegion replacement)
    {
        if (!isValidRegion(replacement))
            return false;

        const auto existing = std::lower_bound(regions_.begin(), regions_.end(), replacement.timelineStart,
            [](const CompRegion& region, std::uint64_t start)
            {
                return region.timelineStart < start;
            });
        if (existing == regions_.end() || existing->timelineStart != replacement.timelineStart)
            return false;

        auto updated = regions_;
        const auto index = static_cast<std::size_t>(std::distance(regions_.begin(), existing));
        updated.erase(updated.begin() + static_cast<std::ptrdiff_t>(index));

        const auto position = std::lower_bound(updated.begin(), updated.end(), replacement.timelineStart,
            [](const CompRegion& region, std::uint64_t start)
            {
                return region.timelineStart < start;
            });
        if (overlaps(updated, position, replacement))
            return false;

        updated.insert(position, replacement);
        regions_.swap(updated);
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
    [[nodiscard]] bool isValidRegion(const CompRegion& region) const noexcept
    {
        if (region.length == 0 || region.takeIndex >= takes_.size()
            || region.timelineStart > std::numeric_limits<std::uint64_t>::max() - region.length)
            return false;

        const auto& take = takes_[region.takeIndex];
        return region.sourceOffset <= take.sampleCount
            && region.length <= take.sampleCount - region.sourceOffset;
    }

    using RegionIterator = std::vector<CompRegion>::const_iterator;

    [[nodiscard]] static bool overlaps(RegionIterator position, const CompRegion& region) noexcept
    {
        return overlapsFromNeighbours(position, position == RegionIterator{} ? position : position, region);
    }

    [[nodiscard]] static bool overlaps(const std::vector<CompRegion>& regions,
                                       std::vector<CompRegion>::const_iterator position,
                                       const CompRegion& region) noexcept
    {
        if (position != regions.begin())
        {
            const auto& previous = *std::prev(position);
            if (previous.timelineStart + previous.length > region.timelineStart)
                return true;
        }
        return position != regions.end()
            && region.timelineStart + region.length > position->timelineStart;
    }

    [[nodiscard]] static bool overlapsFromNeighbours(RegionIterator, RegionIterator,
                                                      const CompRegion&) noexcept
    {
        return false;
    }

    std::vector<TakeSource> takes_;
    std::vector<CompRegion> regions_;
};
} // namespace kadris::audio
