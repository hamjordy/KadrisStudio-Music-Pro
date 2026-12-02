#include "timeline/WaveformPeaks.h"

#include <cassert>
#include <cmath>
#include <limits>
#include <vector>

int main()
{
    using kadris::timeline::calculateWaveformPeaks;

    const std::vector<float> samples { -0.8f, 0.2f, 0.7f, -0.4f, 0.1f, 0.9f, -0.3f, 0.5f };
    const auto peaks = calculateWaveformPeaks(samples, 4);
    assert(peaks.size() == 4);
    assert(std::abs(peaks[0].minimum - (-0.8f)) < 0.0001f);
    assert(std::abs(peaks[0].maximum - 0.2f) < 0.0001f);
    assert(std::abs(peaks[1].minimum - (-0.4f)) < 0.0001f);
    assert(std::abs(peaks[1].maximum - 0.7f) < 0.0001f);
    assert(std::abs(peaks[3].minimum - (-0.3f)) < 0.0001f);
    assert(std::abs(peaks[3].maximum - 0.9f) < 0.0001f);

    const auto capped = calculateWaveformPeaks(samples, 100);
    assert(capped.size() == samples.size());
    assert(calculateWaveformPeaks(samples, 0).empty());
    assert(calculateWaveformPeaks({}, 4).empty());

    const std::vector<float> nonFinite {
        -0.5f, std::numeric_limits<float>::quiet_NaN(),
        std::numeric_limits<float>::infinity(), 0.25f
    };
    const auto safe = calculateWaveformPeaks(nonFinite, 1);
    assert(safe.size() == 1);
    assert(std::abs(safe[0].minimum - (-0.5f)) < 0.0001f);
    assert(std::abs(safe[0].maximum - 0.25f) < 0.0001f);
}
