#pragma once

#include "MultitrackMixer.h"
#include "TakeLaneSet.h"
#include "../timeline/ClipEditing.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <memory>
#include <algorithm>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace kadris::audio
{
// Owning source data for one clip. Populate this structure on a non-audio
// thread, then move it into an immutable MultitrackRenderPlan.
struct SharedAudioSource
{
    std::vector<float> left;
    std::vector<float> right; // empty means mono
};

struct OwnedAudioClip
{
    std::vector<float> left;
    std::vector<float> right; // empty means mono; used before sharing
    std::shared_ptr<const SharedAudioSource> sharedSource;

    [[nodiscard]] const std::vector<float>& leftSamples() const noexcept
    {
        return sharedSource != nullptr ? sharedSource->left : left;
    }

    [[nodiscard]] const std::vector<float>& rightSamples() const noexcept
    {
        return sharedSource != nullptr ? sharedSource->right : right;
    }
    std::uint64_t timelineStart { 0 };
    std::uint64_t sourceOffset { 0 };
    std::uint64_t length { 0 };
    float gain { 1.0f };
    std::uint64_t fadeInSamples { 0 };
    std::uint64_t fadeOutSamples { 0 };
};

struct OwnedAudioTrack
{
    std::vector<OwnedAudioClip> clips;
    // Render-ready comp regions are kept separate from ordinary arrangement clips.
    std::vector<OwnedAudioClip> takeCompClips;
    // Recorded takes remain available as source material for later comp editing.
    std::vector<OwnedAudioClip> takes;
    TakeLaneSet takeLanes;
    float gain { 1.0f };
    bool muted { false };
    bool solo { false };
    float pan { 0.0f };
    TrackOutputRouting outputRouting { TrackOutputRouting::stereoMaster };

    // Per-track recording state; hardware input indices are zero-based in
    // the compact list of enabled device inputs.
    bool recordingArmed { false };
    std::size_t recordingInput { 0 };
};


[[nodiscard]] inline std::optional<std::pair<OwnedAudioClip, OwnedAudioClip>>
splitOwnedAudioClip(OwnedAudioClip& clip, std::uint64_t splitAtTimelineSample)
{
    const auto regions = kadris::timeline::splitClipRegion(
        { clip.timelineStart, clip.sourceOffset, clip.length }, splitAtTimelineSample);
    if (!regions || clip.leftSamples().empty())
        return std::nullopt;

    const auto sourceSize = static_cast<std::uint64_t>(clip.leftSamples().size());
    if ((!clip.rightSamples().empty() && clip.rightSamples().size() != sourceSize)
        || regions->second.sourceOffset > sourceSize
        || regions->second.length > sourceSize - regions->second.sourceOffset)
        return std::nullopt;

    if (clip.sharedSource == nullptr)
    {
        auto source = std::make_shared<SharedAudioSource>();
        source->left = std::move(clip.left);
        source->right = std::move(clip.right);
        clip.sharedSource = std::move(source);
    }

    auto right = clip;
    clip.timelineStart = regions->first.timelineStart;
    clip.sourceOffset = regions->first.sourceOffset;
    clip.length = regions->first.length;
    clip.fadeOutSamples = 0;
    clip.fadeInSamples = std::min(clip.fadeInSamples, clip.length);
    right.timelineStart = regions->second.timelineStart;
    right.sourceOffset = regions->second.sourceOffset;
    right.length = regions->second.length;
    right.fadeInSamples = 0;
    right.fadeOutSamples = std::min(right.fadeOutSamples, right.length);
    return std::pair<OwnedAudioClip, OwnedAudioClip> { clip, std::move(right) };
}

// Immutable after construction. The plan owns every sample buffer referenced
// by its non-owning views, so those views remain valid for the plan's lifetime.
// Build plans away from the audio thread. The owner must still guarantee that
// the plan outlives every callback using tracks(); do not destroy/replace a
// published plan until audio processing has been stopped or safely quiesced.
class MultitrackRenderPlan
{
public:
    explicit MultitrackRenderPlan(std::vector<OwnedAudioTrack> tracks)
        : ownedTracks_(std::move(tracks))
    {
        for (const auto& track : ownedTracks_)
        {
            if (!std::isfinite(track.gain) || track.gain < 0.0f || track.gain > 4.0f)
            {
                validationError_ = "Track gain must be finite and between 0 and 4.";
                return;
            }
            if (!std::isfinite(track.pan) || track.pan < -1.0f || track.pan > 1.0f)
            {
                validationError_ = "Track pan must be finite and between -1 and 1.";
                return;
            }
            if (track.outputRouting != TrackOutputRouting::stereoMaster
                && track.outputRouting != TrackOutputRouting::leftMaster
                && track.outputRouting != TrackOutputRouting::rightMaster)
            {
                validationError_ = "Track output routing is not supported.";
                return;
            }

            std::vector<ClipAudioView> clipViews;
            clipViews.reserve(track.clips.size() + track.takeCompClips.size());
            std::vector<const OwnedAudioClip*> renderClips;
            renderClips.reserve(track.clips.size() + track.takeCompClips.size());
            for (const auto& clip : track.clips)
                renderClips.push_back(&clip);
            for (const auto& clip : track.takeCompClips)
                renderClips.push_back(&clip);

            for (const auto* clipPointer : renderClips)
            {
                const auto& clip = *clipPointer;
                const auto& leftSamples = clip.leftSamples();
                const auto& rightSamples = clip.rightSamples();
                if (leftSamples.empty())
                {
                    validationError_ = "Audio clips must contain left-channel samples.";
                    return;
                }
                if (!rightSamples.empty() && rightSamples.size() != leftSamples.size())
                {
                    validationError_ = "Stereo clip channels must have equal sample counts.";
                    return;
                }
                if (!std::isfinite(clip.gain) || clip.gain < 0.0f || clip.gain > 4.0f)
                {
                    validationError_ = "Clip gain must be finite and between 0 and 4.";
                    return;
                }
                const auto sourceSamples = static_cast<std::uint64_t>(leftSamples.size());
                if (clip.length == 0)
                {
                    validationError_ = "Audio clips must have a non-zero timeline length.";
                    return;
                }
                if (clip.fadeInSamples > clip.length || clip.fadeOutSamples > clip.length)
                {
                    validationError_ = "Clip fade lengths must not exceed the clip timeline length.";
                    return;
                }
                if (clip.sourceOffset > sourceSamples
                    || clip.length > sourceSamples - clip.sourceOffset)
                {
                    validationError_ = "Clip source range exceeds its owned sample data.";
                    return;
                }

                clipViews.push_back({
                    leftSamples.data(),
                    rightSamples.empty() ? nullptr : rightSamples.data(),
                    leftSamples.size(),
                    clip.timelineStart,
                    clip.sourceOffset,
                    clip.length,
                    clip.gain,
                    clip.fadeInSamples,
                    clip.fadeOutSamples
                });
            }

            clipViews_.push_back(std::move(clipViews));
        }

        trackViews_.reserve(ownedTracks_.size());
        for (std::size_t i = 0; i < ownedTracks_.size(); ++i)
        {
            const auto& track = ownedTracks_[i];
            trackViews_.push_back({
                clipViews_[i],
                track.gain,
                track.muted,
                track.solo,
                track.pan,
                track.outputRouting
            });
        }
    }

    MultitrackRenderPlan(const MultitrackRenderPlan&) = delete;
    MultitrackRenderPlan& operator=(const MultitrackRenderPlan&) = delete;
    MultitrackRenderPlan(MultitrackRenderPlan&&) = delete;
    MultitrackRenderPlan& operator=(MultitrackRenderPlan&&) = delete;

    [[nodiscard]] bool isValid() const noexcept { return !validationError_.has_value(); }

    [[nodiscard]] const std::optional<std::string>& validationError() const noexcept
    {
        return validationError_;
    }

    [[nodiscard]] std::span<const TrackAudioView> tracks() const noexcept
    {
        return isValid() ? std::span<const TrackAudioView>(trackViews_)
                         : std::span<const TrackAudioView> {};
    }

    [[nodiscard]] std::size_t trackCount() const noexcept
    {
        return isValid() ? trackViews_.size() : 0;
    }

private:
    std::vector<OwnedAudioTrack> ownedTracks_;
    std::vector<std::vector<ClipAudioView>> clipViews_;
    std::vector<TrackAudioView> trackViews_;
    std::optional<std::string> validationError_;
};
} // namespace kadris::audio
