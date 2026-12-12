#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <type_traits>

namespace kadris::audio
{
// SPSC, non-blocking planar-input FIFO. Construct/reset only while stopped.
template <std::size_t Capacity, std::size_t MaximumChannels>
class MultiChannelRecordingFifo
{
    static_assert(Capacity > 0 && (Capacity & (Capacity - 1)) == 0);
    static_assert(MaximumChannels > 0);
    static_assert(std::atomic<std::size_t>::is_always_lock_free,
                  "Recording FIFO indices must be lock-free on real-time targets");

public:
    struct Frame { std::array<float, MaximumChannels> samples {}; };

    [[nodiscard]] bool push(const float* const* inputs, std::size_t channels,
                            std::size_t frames) noexcept
    {
        if (frames == 0) return true;
        if (inputs == nullptr || channels == 0 || channels > MaximumChannels)
        {
            droppedFrames_.fetch_add(frames, std::memory_order_relaxed);
            return false;
        }
        for (std::size_t channel = 0; channel < channels; ++channel)
            if (inputs[channel] == nullptr)
            {
                droppedFrames_.fetch_add(frames, std::memory_order_relaxed);
                return false;
            }

        const auto write = writePosition_.load(std::memory_order_relaxed);
        const auto read = readPosition_.load(std::memory_order_acquire);
        if (frames > Capacity - (write - read))
        {
            droppedFrames_.fetch_add(frames, std::memory_order_relaxed);
            return false;
        }
        for (std::size_t frame = 0; frame < frames; ++frame)
        {
            auto& destination = data_[(write + frame) & (Capacity - 1)];
            for (std::size_t channel = 0; channel < channels; ++channel)
                destination.samples[channel] = inputs[channel][frame];
        }
        writePosition_.store(write + frames, std::memory_order_release);
        return true;
    }

    [[nodiscard]] std::size_t pop(float* const* outputs, std::size_t channels,
                                  std::size_t maximumFrames) noexcept
    {
        if (outputs == nullptr || channels == 0 || channels > MaximumChannels
            || maximumFrames == 0) return 0;
        for (std::size_t channel = 0; channel < channels; ++channel)
            if (outputs[channel] == nullptr) return 0;

        const auto read = readPosition_.load(std::memory_order_relaxed);
        const auto write = writePosition_.load(std::memory_order_acquire);
        const auto count = (write - read) < maximumFrames ? write - read : maximumFrames;
        for (std::size_t frame = 0; frame < count; ++frame)
        {
            const auto& source = data_[(read + frame) & (Capacity - 1)];
            for (std::size_t channel = 0; channel < channels; ++channel)
                outputs[channel][frame] = source.samples[channel];
        }
        readPosition_.store(read + count, std::memory_order_release);
        return count;
    }

    [[nodiscard]] std::size_t availableFrames() const noexcept
    {
        return writePosition_.load(std::memory_order_acquire)
            - readPosition_.load(std::memory_order_acquire);
    }
    [[nodiscard]] std::size_t droppedFrames() const noexcept
    {
        return droppedFrames_.load(std::memory_order_relaxed);
    }
    void reset() noexcept
    {
        readPosition_.store(0, std::memory_order_relaxed);
        writePosition_.store(0, std::memory_order_relaxed);
        droppedFrames_.store(0, std::memory_order_relaxed);
    }

private:
    alignas(64) std::array<Frame, Capacity> data_ {};
    alignas(64) std::atomic<std::size_t> writePosition_ { 0 };
    alignas(64) std::atomic<std::size_t> readPosition_ { 0 };
    std::atomic<std::size_t> droppedFrames_ { 0 };
};
} // namespace kadris::audio
