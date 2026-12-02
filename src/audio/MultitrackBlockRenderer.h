#pragma once

#include "MultitrackMixer.h"
#include "TrackPeakMeterBank.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>

namespace kadris::audio
{
// Tracks and their referenced sample buffers must remain immutable and alive
// while processing is active. Replace a render plan only while audio is stopped.
class MultitrackBlockRenderer
{
public:
    [[nodiscard]] std::uint64_t positionSamples() const noexcept { return positionSamples_; }

    void reset(std::uint64_t position = 0) noexcept { positionSamples_ = position; }

    void renderNext(std::span<const TrackAudioView> tracks,
                    StereoOutputView output,
                    float masterGain = 1.0f,
                    TrackPeakMeterBank* trackMeters = nullptr) noexcept
    {
        const auto frameCount = std::min(output.left.size(), output.right.size());
        MultitrackMixer::render(positionSamples_, tracks,
                                { output.left.first(frameCount), output.right.first(frameCount) },
                                masterGain, trackMeters);

        if (frameCount > UINT64_MAX - positionSamples_)
            positionSamples_ = UINT64_MAX;
        else
            positionSamples_ += static_cast<std::uint64_t>(frameCount);
    }

private:
    std::uint64_t positionSamples_ { 0 };
};
} // namespace kadris::audio
