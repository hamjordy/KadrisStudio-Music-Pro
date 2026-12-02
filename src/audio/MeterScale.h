#pragma once

#include <algorithm>
#include <cmath>

namespace kadris::audio
{
// Maps linear sample amplitude to a useful logarithmic dBFS meter position.
// The display range is -60 dBFS (silence/floor) through 0 dBFS (full scale).
[[nodiscard]] inline float amplitudeToMeterPosition(float amplitude) noexcept
{
    if (!std::isfinite(amplitude) || amplitude <= 0.0f)
        return 0.0f;

    constexpr float floorDb = -60.0f;
    const auto db = 20.0f * std::log10(std::min(amplitude, 1.0f));
    return std::clamp((db - floorDb) / -floorDb, 0.0f, 1.0f);
}
} // namespace kadris::audio
