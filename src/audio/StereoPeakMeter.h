#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>

namespace kadris::audio
{
// Lock-free peak handoff from the audio callback to the UI thread.
// The callback only performs bounded atomic operations; it never waits.
class StereoPeakMeter
{
public:
    void publish(float left, float right) noexcept
    {
        publishPeak(leftPeak_, left);
        publishPeak(rightPeak_, right);
    }

    [[nodiscard]] float readAndResetLeft() noexcept
    {
        return leftPeak_.exchange(0.0f, std::memory_order_acq_rel);
    }

    [[nodiscard]] float readAndResetRight() noexcept
    {
        return rightPeak_.exchange(0.0f, std::memory_order_acq_rel);
    }

private:
    static void publishPeak(std::atomic<float>& destination, float value) noexcept
    {
        if (!std::isfinite(value))
            return;
        value = std::clamp(std::abs(value), 0.0f, 1.0f);
        auto current = destination.load(std::memory_order_relaxed);
        while (value > current
               && !destination.compare_exchange_weak(current, value,
                   std::memory_order_release, std::memory_order_relaxed))
        {
        }
    }

    std::atomic<float> leftPeak_ { 0.0f };
    std::atomic<float> rightPeak_ { 0.0f };
};
} // namespace kadris::audio
