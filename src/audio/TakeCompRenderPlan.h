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
} // namespace kadris::audio
