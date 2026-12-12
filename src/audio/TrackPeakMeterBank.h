#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>

namespace kadris::audio
{
// The meter handoff runs inside the real-time audio callback. Refuse targets
// where float atomics could fall back to an internal lock.
static_assert(std::atomic<float>::is_always_lock_free,
              "Track peak meters require lock-free float atomics");

// Fixed-capacity, allocation-free handoff from the audio callback to the UI.
// Track indices are stable for the lifetime of the active render plan.
class TrackPeakMeterBank
{
public:
    static constexpr std::size_t capacity = 64;

    void publish(std::size_t trackIndex, float left, float right) noexcept
    {
        if (trackIndex >= capacity)
            return;
        publishPeak(left_[trackIndex], left);
        publishPeak(right_[trackIndex], right);
    }

    void clear(std::size_t trackIndex) noexcept
    {
        if (trackIndex >= capacity)
            return;
        left_[trackIndex].store(0.0f, std::memory_order_release);
        right_[trackIndex].store(0.0f, std::memory_order_release);
    }

    [[nodiscard]] float readAndResetLeft(std::size_t trackIndex) noexcept
    {
        return trackIndex < capacity
            ? left_[trackIndex].exchange(0.0f, std::memory_order_acq_rel) : 0.0f;
    }

    [[nodiscard]] float readAndResetRight(std::size_t trackIndex) noexcept
    {
        return trackIndex < capacity
            ? right_[trackIndex].exchange(0.0f, std::memory_order_acq_rel) : 0.0f;
    }

    void reset() noexcept
    {
        for (std::size_t i = 0; i < capacity; ++i)
        {
            left_[i].store(0.0f, std::memory_order_release);
            right_[i].store(0.0f, std::memory_order_release);
        }
    }

private:
    static void publishPeak(std::atomic<float>& target, float value) noexcept
    {
        if (!std::isfinite(value))
            return;
        value = std::clamp(std::abs(value), 0.0f, 1.0f);
        auto current = target.load(std::memory_order_relaxed);
        while (value > current
               && !target.compare_exchange_weak(current, value,
                   std::memory_order_release, std::memory_order_relaxed))
        {
        }
    }

    std::array<std::atomic<float>, capacity> left_ {};
    std::array<std::atomic<float>, capacity> right_ {};
};
} // namespace kadris::audio
