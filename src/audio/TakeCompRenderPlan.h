#pragma once

#include "MultitrackRenderPlan.h"
#include "TakeLaneSet.h"

#include <cstddef>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace kadris::audio
{
// Build an immutable render-ready clip list from take selections. Call on the
// model/UI thread; the returned clips share source buffers with the take clips.
// Timeline gaps are intentionally left empty and therefore render as silence.
[[nodiscard]] inline std::optional<std::vector<OwnedAudioClip>>
buildCompRenderClips(const TakeLaneSet& lanes,
                     std::span<const OwnedAudioClip> takeAudio)
{
    if (lanes.takes().size() != takeAudio.size())
        return std::nullopt;

    std::vector<OwnedAudioClip> result;
    result.reserve(lanes.compRegions().size());

    for (const auto& region : lanes.compRegions())
    {
        if (region.takeIndex >= takeAudio.size())
            return std::nullopt;

        const auto& take = takeAudio[region.takeIndex];
        const auto& left = take.leftSamples();
        const auto& right = take.rightSamples();
        if (left.empty() || (!right.empty() && right.size() != left.size())
            || region.sourceOffset > left.size()
            || region.length > left.size() - region.sourceOffset)
            return std::nullopt;

        OwnedAudioClip clip;
        if (take.sharedSource != nullptr)
            clip.sharedSource = take.sharedSource;
        else
        {
            auto source = std::make_shared<SharedAudioSource>();
            source->left = left;
            source->right = right;
            clip.sharedSource = std::move(source);
        }
        clip.timelineStart = region.timelineStart;
        clip.sourceOffset = region.sourceOffset;
        clip.length = region.length;
        clip.gain = take.gain;
        result.push_back(std::move(clip));
    }

    return result;
}

// Rebuild the track's render-ready comp clips after any take-lane edit.
// This only replaces the dedicated comp layer; ordinary arrangement clips remain intact.
[[nodiscard]] inline bool rebuildTakeCompRenderClips(OwnedAudioTrack& track)
{
    const auto comp = buildCompRenderClips(track.takeLanes, track.takes);
    if (!comp)
        return false;
    track.takeCompClips = *comp;
    return true;
}

// Store an additional recording pass without changing the currently
// audible comp. The take remains available for later comp selection.
[[nodiscard]] inline std::optional<std::size_t> appendAlternateTake(
    OwnedAudioTrack& track, OwnedAudioClip take, std::string name)
{
    const auto sampleCount = static_cast<std::uint64_t>(take.leftSamples().size());
    if (sampleCount == 0 || name.empty())
        return std::nullopt;
    const auto& right = take.rightSamples();
    if (!right.empty() && right.size() != sampleCount)
        return std::nullopt;

    auto nextLanes = track.takeLanes;
    auto nextTakes = track.takes;
    const auto index = nextLanes.addTake(std::move(name), sampleCount);
    if (index == TakeLaneSet::invalidIndex)
        return std::nullopt;
    nextTakes.push_back(std::move(take));

    // Existing comp regions must still resolve against the expanded take list.
    const auto comp = buildCompRenderClips(nextLanes, nextTakes);
    if (!comp)
        return std::nullopt;
    track.takeLanes = std::move(nextLanes);
    track.takes = std::move(nextTakes);
    track.takeCompClips = *comp;
    return index;
}

// Select a stored take for an existing comp region. Stage both model and
// render data first; invalid selections cannot alter the audible comp.
[[nodiscard]] inline bool selectRecordedTake(OwnedAudioTrack& track,
                                             std::uint64_t timelineStart,
                                             std::uint64_t sourceOffset,
                                             std::uint64_t length,
                                             std::size_t takeIndex)
{
    auto nextLanes = track.takeLanes;
    if (!nextLanes.replaceCompRegion({ timelineStart, sourceOffset, length, takeIndex }))
        return false;
    const auto comp = buildCompRenderClips(nextLanes, track.takes);
    if (!comp)
        return false;
    track.takeLanes = std::move(nextLanes);
    track.takeCompClips = *comp;
    return true;
}

// Remove an unused take without invalidating comp selections. Model and render
// state are staged together so a failed removal leaves the track untouched.
[[nodiscard]] inline bool removeUnusedTake(OwnedAudioTrack& track, std::size_t takeIndex)
{
    if (takeIndex >= track.takes.size())
        return false;

    auto nextLanes = track.takeLanes;
    auto nextTakes = track.takes;
    if (!nextLanes.removeTake(takeIndex))
        return false;
    nextTakes.erase(nextTakes.begin() + static_cast<std::ptrdiff_t>(takeIndex));

    const auto comp = buildCompRenderClips(nextLanes, nextTakes);
    if (!comp)
        return false;
    track.takeLanes = std::move(nextLanes);
    track.takes = std::move(nextTakes);
    track.takeCompClips = *comp;
    return true;
}

// Attach a newly recorded take to its original track and publish its initial
// full-length comp region to the dedicated render layer. All model changes are
// staged first so a rejected take leaves the track intact.
[[nodiscard]] inline bool appendRecordedTake(OwnedAudioTrack& track,
                                             OwnedAudioClip take,
                                             std::string name,
                                             std::uint64_t timelineStart)
{
    const auto sampleCount = static_cast<std::uint64_t>(take.leftSamples().size());
    if (sampleCount == 0 || take.length == 0 || take.sourceOffset > sampleCount
        || take.length > sampleCount - take.sourceOffset)
        return false;

    auto nextLanes = track.takeLanes;
    auto nextTakes = track.takes;
    const auto takeIndex = nextLanes.addTake(std::move(name), sampleCount);
    if (takeIndex == TakeLaneSet::invalidIndex
        || !nextLanes.addCompRegion({ timelineStart, take.sourceOffset, take.length, takeIndex }))
        return false;

    nextTakes.push_back(std::move(take));
    const auto comp = buildCompRenderClips(nextLanes, nextTakes);
    if (!comp || comp->empty())
        return false;

    track.takeLanes = std::move(nextLanes);
    track.takes = std::move(nextTakes);
    // Publish the full comp layer, including the newly recorded take.
    track.takeCompClips = *comp;
    return true;
}
} // namespace kadris::audio
