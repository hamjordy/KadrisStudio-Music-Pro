#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include "TrackPeakMeterBank.h"

namespace kadris::audio
{
// Non-owning views: all sample memory and view arrays must outlive the render
// call. Build/update these views outside the audio callback.
struct ClipAudioView
{
    const float* left { nullptr };
    const float* right { nullptr }; // null means mono; left is used for both outputs
    std::size_t sourceSamples { 0 };
    std::uint64_t timelineStart { 0 };
    std::uint64_t sourceOffset { 0 };
    std::uint64_t length { 0 };
    float gain { 1.0f };
    std::uint64_t fadeInSamples { 0 };
    std::uint64_t fadeOutSamples { 0 };
};

enum class TrackOutputRouting : std::uint8_t { stereoMaster = 0, leftMaster = 1, rightMaster = 2 };

struct TrackAudioView
{
    std::span<const ClipAudioView> clips {};
    float gain { 1.0f };
    bool muted { false };
    bool solo { false };
    float pan { 0.0f }; // -1 = left, 0 = centre, +1 = right
    TrackOutputRouting outputRouting { TrackOutputRouting::stereoMaster };
};

struct StereoOutputView
{
    std::span<float> left {};
    std::span<float> right {};
};

class MultitrackMixer
{
public:
    // Clears the output and sums every audible clip intersecting this block.
    // No memory is allocated, no locks are taken, and no I/O is performed.
    // Samples are hard-limited to [-1, 1] to prevent over-range float output.
    static void render(std::uint64_t blockStart,
                       std::span<const TrackAudioView> tracks,
                       StereoOutputView output,
                       float masterGain = 1.0f,
                       TrackPeakMeterBank* trackMeters = nullptr) noexcept
    {
        // Clear both complete caller-provided buffers, including any unmatched
        // tail when the channel spans have different lengths. Only the shared
        // frame range can be rendered as stereo audio below.
        std::fill(output.left.begin(), output.left.end(), 0.0f);
        std::fill(output.right.begin(), output.right.end(), 0.0f);
        const auto frameCount = std::min(output.left.size(), output.right.size());
        output.left = output.left.first(frameCount);
        output.right = output.right.first(frameCount);

        // A solo flag only suppresses other tracks when that track has
        // at least one valid clip intersecting this render block. An empty,
        // muted, silent-gain, or invalid solo track must not silence the mix.
        const auto hasRenderableClip = [blockStart, frameCount](const TrackAudioView& track) noexcept
        {
            if (frameCount == 0)
                return false;
            for (const auto& clip : track.clips)
            {
                if (clip.left == nullptr || clip.length == 0
                    || !std::isfinite(clip.gain) || clip.gain <= 0.0f || clip.gain > 4.0f
                    || clip.fadeInSamples > clip.length || clip.fadeOutSamples > clip.length
                    || clip.sourceOffset >= clip.sourceSamples
                    || clip.sourceOffset > UINT64_MAX - clip.length)
                    continue;

                std::uint64_t clipOffset = 0;
                if (clip.timelineStart < blockStart)
                {
                    clipOffset = blockStart - clip.timelineStart;
                    if (clipOffset >= clip.length)
                        continue;
                }
                else
                {
                    const auto blockOffset = clip.timelineStart - blockStart;
                    if (blockOffset >= frameCount)
                        continue;
                }

                if (clipOffset <= UINT64_MAX - clip.sourceOffset
                    && clip.sourceOffset + clipOffset < clip.sourceSamples)
                    return true;
            }
            return false;
        };

        bool hasAudibleSolo = false;
        for (const auto& track : tracks)
        {
            const auto canRender = !track.muted
                && std::isfinite(track.gain) && track.gain > 0.0f && track.gain <= 4.0f
                && std::isfinite(track.pan) && track.pan >= -1.0f && track.pan <= 1.0f
                && (track.outputRouting == TrackOutputRouting::stereoMaster
                    || track.outputRouting == TrackOutputRouting::leftMaster
                    || track.outputRouting == TrackOutputRouting::rightMaster)
                && hasRenderableClip(track);
            hasAudibleSolo = hasAudibleSolo || (track.solo && canRender);
        }

        for (std::size_t trackIndex = 0; trackIndex < tracks.size(); ++trackIndex)
        {
            const auto& track = tracks[trackIndex];
            if (track.muted || (hasAudibleSolo && !track.solo)
                || !std::isfinite(track.gain) || track.gain <= 0.0f || track.gain > 4.0f
                || !std::isfinite(track.pan) || track.pan < -1.0f || track.pan > 1.0f
                || (track.outputRouting != TrackOutputRouting::stereoMaster
                    && track.outputRouting != TrackOutputRouting::leftMaster
                    && track.outputRouting != TrackOutputRouting::rightMaster))
            {
                if (trackMeters != nullptr && trackIndex < TrackPeakMeterBank::capacity)
                    trackMeters->clear(trackIndex);
                continue;
            }

            const auto leftPan = track.pan > 0.0f ? std::cos(track.pan * 1.57079632679f) : 1.0f;
            const auto rightPan = track.pan < 0.0f ? std::cos(-track.pan * 1.57079632679f) : 1.0f;
            float trackPeakLeft = 0.0f;
            float trackPeakRight = 0.0f;

            // Sum all clips on this track per frame before measuring its peak.
            for (std::size_t frame = 0; frame < frameCount; ++frame)
            {
                if (frame > UINT64_MAX - blockStart)
                    break;
                const auto timelineSample = blockStart + static_cast<std::uint64_t>(frame);
                float trackLeft = 0.0f;
                float trackRight = 0.0f;

                for (const auto& clip : track.clips)
                {
                    if (clip.left == nullptr || clip.length == 0
                        || !std::isfinite(clip.gain) || clip.gain <= 0.0f || clip.gain > 4.0f
                        || clip.fadeInSamples > clip.length || clip.fadeOutSamples > clip.length
                        || timelineSample < clip.timelineStart)
                        continue;

                    const auto clipOffset = timelineSample - clip.timelineStart;
                    if (clipOffset >= clip.length || clipOffset > UINT64_MAX - clip.sourceOffset)
                        continue;
                    const auto sourceIndex64 = clip.sourceOffset + clipOffset;
                    if (sourceIndex64 >= clip.sourceSamples)
                        continue;

                    const auto sourceIndex = static_cast<std::size_t>(sourceIndex64);
                    const auto leftSample = clip.left[sourceIndex];
                    const auto rightSample = clip.right != nullptr
                        ? clip.right[sourceIndex] : leftSample;
                    auto envelope = 1.0f;
                    if (clip.fadeInSamples > 0 && clipOffset < clip.fadeInSamples)
                        envelope = std::min(envelope, static_cast<float>(clipOffset)
                            / static_cast<float>(clip.fadeInSamples));
                    const auto samplesRemaining = clip.length - clipOffset;
                    if (clip.fadeOutSamples > 0 && samplesRemaining <= clip.fadeOutSamples)
                    {
                        const auto fadePosition = samplesRemaining - 1;
                        const auto fadeDenominator = clip.fadeOutSamples > 1
                            ? clip.fadeOutSamples - 1 : 1;
                        const auto fadeLevel = clip.fadeOutSamples > 1
                            ? static_cast<float>(fadePosition) / static_cast<float>(fadeDenominator)
                            : 0.0f;
                        envelope = std::min(envelope, fadeLevel);
                    }
                    const auto sampleGain = track.gain * clip.gain * envelope;
                    if (std::isfinite(leftSample))
                        trackLeft += leftSample * sampleGain * leftPan;
                    if (std::isfinite(rightSample))
                        trackRight += rightSample * sampleGain * rightPan;
                }

                if (track.outputRouting == TrackOutputRouting::leftMaster)
                    trackRight = 0.0f;
                else if (track.outputRouting == TrackOutputRouting::rightMaster)
                    trackLeft = 0.0f;

                trackPeakLeft = std::max(trackPeakLeft, std::abs(trackLeft));
                trackPeakRight = std::max(trackPeakRight, std::abs(trackRight));
                output.left[frame] += trackLeft;
                output.right[frame] += trackRight;
            }

            if (trackMeters != nullptr && trackIndex < TrackPeakMeterBank::capacity)
                trackMeters->publish(trackIndex, trackPeakLeft, trackPeakRight);
        }

        for (std::size_t frame = 0; frame < frameCount; ++frame)
        {
            const auto left = output.left[frame] * (std::isfinite(masterGain) ? std::clamp(masterGain, 0.0f, 4.0f) : 0.0f);
            const auto right = output.right[frame] * (std::isfinite(masterGain) ? std::clamp(masterGain, 0.0f, 4.0f) : 0.0f);
            output.left[frame] = std::isfinite(left) ? std::clamp(left, -1.0f, 1.0f) : 0.0f;
            output.right[frame] = std::isfinite(right) ? std::clamp(right, -1.0f, 1.0f) : 0.0f;
        }
    }
};
} // namespace kadris::audio
