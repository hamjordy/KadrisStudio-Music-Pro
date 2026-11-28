#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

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

struct TrackAudioView
{
    std::span<const ClipAudioView> clips {};
    float gain { 1.0f };
    bool muted { false };
    bool solo { false };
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
                       StereoOutputView output) noexcept
    {
        const auto frameCount = std::min(output.left.size(), output.right.size());
        output.left = output.left.first(frameCount);
        output.right = output.right.first(frameCount);
        std::fill(output.left.begin(), output.left.end(), 0.0f);
        std::fill(output.right.begin(), output.right.end(), 0.0f);

        bool hasAudibleSolo = false;
        for (const auto& track : tracks)
            hasAudibleSolo = hasAudibleSolo || (track.solo && !track.muted);

        for (const auto& track : tracks)
        {
            if (track.muted || (hasAudibleSolo && !track.solo)
                || !std::isfinite(track.gain) || track.gain == 0.0f)
                continue;

            for (const auto& clip : track.clips)
            {
                if (clip.left == nullptr || clip.length == 0
                    || !std::isfinite(clip.gain) || clip.gain == 0.0f)
                    continue;

                for (std::size_t frame = 0; frame < frameCount; ++frame)
                {
                    if (frame > UINT64_MAX - blockStart)
                        break;

                    const auto timelineSample = blockStart + static_cast<std::uint64_t>(frame);
                    if (timelineSample < clip.timelineStart)
                        continue;

                    const auto clipOffset = timelineSample - clip.timelineStart;
                    if (clipOffset >= clip.length || clipOffset > UINT64_MAX - clip.sourceOffset)
                        continue;

                    const auto sourceIndex64 = clip.sourceOffset + clipOffset;
                    if (sourceIndex64 >= clip.sourceSamples)
                        continue;

                    const auto sourceIndex = static_cast<std::size_t>(sourceIndex64);
                    const auto rightSample = clip.right != nullptr
                        ? clip.right[sourceIndex] : clip.left[sourceIndex];
                    const auto leftSample = clip.left[sourceIndex];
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
                        output.left[frame] += leftSample * sampleGain;
                    if (std::isfinite(rightSample))
                        output.right[frame] += rightSample * sampleGain;
                }
            }
        }

        for (std::size_t frame = 0; frame < frameCount; ++frame)
        {
            output.left[frame] = std::isfinite(output.left[frame])
                ? std::clamp(output.left[frame], -1.0f, 1.0f) : 0.0f;
            output.right[frame] = std::isfinite(output.right[frame])
                ? std::clamp(output.right[frame], -1.0f, 1.0f) : 0.0f;
        }
    }
};
} // namespace kadris::audio
