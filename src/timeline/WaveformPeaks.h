#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

namespace kadris::timeline
{
struct WaveformPeak
{
    float minimum { 0.0f };
    float maximum { 0.0f };
};

// Build a compact min/max envelope away from the real-time audio callback.
// Each bucket represents a contiguous region of the source audio.
inline std::vector<WaveformPeak> calculateWaveformPeaks(
    std::span<const float> samples, std::size_t bucketCount)
{
    if (samples.empty() || bucketCount == 0)
        return {};

    bucketCount = std::min(bucketCount, samples.size());
    std::vector<WaveformPeak> peaks(bucketCount);

    for (std::size_t bucket = 0; bucket < bucketCount; ++bucket)
    {
        const auto begin = bucket * samples.size() / bucketCount;
        const auto end = (bucket + 1) * samples.size() / bucketCount;
        auto minimum = 0.0f;
        auto maximum = 0.0f;

        for (auto index = begin; index < end; ++index)
        {
            const auto value = std::isfinite(samples[index]) ? samples[index] : 0.0f;
            minimum = std::min(minimum, value);
            maximum = std::max(maximum, value);
        }
        peaks[bucket] = { minimum, maximum };
    }
    return peaks;
}
} // namespace kadris::timeline
