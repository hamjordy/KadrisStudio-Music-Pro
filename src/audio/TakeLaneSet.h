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
        if (overlaps(regions_, position, region))
            return false;
        regions_.insert(position, region);
        return true;
    }

    // Replace the source take/offset (and optionally duration) of the region
    // beginning at timelineStart. A rejected edit leaves the comp unchanged.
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

    // Remove an unused take and keep every later comp reference stable.
    // A take currently used by a comp region cannot be removed.
    [[nodiscard]] bool removeTake(std::size_t takeIndex)
    {
        if (takeIndex >= takes_.size())
            return false;
        if (std::any_of(regions_.begin(), regions_.end(),
                        [takeIndex](const CompRegion& region) { return region.takeIndex == takeIndex; }))
            return false;

        takes_.erase(takes_.begin() + static_cast<std::ptrdiff_t>(takeIndex));
        for (auto& region : regions_)
            if (region.takeIndex > takeIndex)
                --region.takeIndex;
        return true;
    }

    // Split a comp region at an interior timeline sample. The right-hand
    // region keeps the same take and advances its source offset by the split.
    // The operation is atomic: invalid boundaries leave the comp unchanged.
    [[nodiscard]] bool splitCompRegionAt(std::uint64_t timelineSample)
    {
        const auto position = std::upper_bound(regions_.begin(), regions_.end(), timelineSample,
            [](std::uint64_t sample, const CompRegion& region)
            {
                return sample < region.timelineStart;
            });
        if (position == regions_.begin())
            return false;

        const auto index = static_cast<std::size_t>(std::distance(regions_.begin(), position) - 1);
        const auto& original = regions_[index];
        const auto offset = timelineSample - original.timelineStart;
        if (offset == 0 || offset >= original.length)
            return false;

        auto updated = regions_;
        auto& left = updated[index];
        CompRegion right {
            timelineSample,
            original.sourceOffset + offset,
            original.length - offset,
            original.takeIndex
        };
        left.length = offset;
        updated.insert(updated.begin() + static_cast<std::ptrdiff_t>(index + 1), right);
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
    static constexpr std::size_t invalidIndex = std::numeric_limits<std::size_t>::max();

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

    [[nodiscard]] static bool overlaps(const std::vector<CompRegion>& regions,
                                       std::vector<CompRegion>::const_iterator position,
                                       const CompRegion& region) noexcept
    {
        if (position != regions.cbegin())
        {
            const auto& previous = *std::prev(position);
            if (previous.timelineStart + previous.length > region.timelineStart)
                return true;
        }
        return position != regions.cend()
            && region.timelineStart + region.length > position->timelineStart;
    }

    std::vector<TakeSource> takes_;
    std::vector<CompRegion> regions_;
};
} // namespace kadris::audio
