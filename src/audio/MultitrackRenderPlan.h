#pragma once

#include "MultitrackMixer.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace kadris::audio
{
// Owning source data for one clip. Populate this structure on a non-audio
// thread, then move it into an immutable MultitrackRenderPlan.
struct OwnedAudioClip
{
    std::vector<float> left;
    std::vector<float> right; // empty means mono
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
    float gain { 1.0f };
    bool muted { false };
    bool solo { false };
};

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

            std::vector<ClipAudioView> clipViews;
            clipViews.reserve(track.clips.size());

            for (const auto& clip : track.clips)
            {
                if (clip.left.empty())
                {
                    validationError_ = "Audio clips must contain left-channel samples.";
                    return;
                }
                if (!clip.right.empty() && clip.right.size() != clip.left.size())
                {
                    validationError_ = "Stereo clip channels must have equal sample counts.";
                    return;
                }
                if (!std::isfinite(clip.gain) || clip.gain < 0.0f || clip.gain > 4.0f)
                {
                    validationError_ = "Clip gain must be finite and between 0 and 4.";
                    return;
                }
                const auto sourceSamples = static_cast<std::uint64_t>(clip.left.size());
                if (clip.length == 0)
                {
                    validationError_ = "Audio clips must have a non-zero timeline length.";
                    return;
                }
                if (clip.sourceOffset > sourceSamples
                    || clip.length > sourceSamples - clip.sourceOffset)
                {
                    validationError_ = "Clip source range exceeds its owned sample data.";
                    return;
                }

                clipViews.push_back({
                    clip.left.data(),
                    clip.right.empty() ? nullptr : clip.right.data(),
                    clip.left.size(),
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
                track.solo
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
