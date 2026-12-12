#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <type_traits>

namespace kadris::audio
{
// Single-producer/single-consumer stereo FIFO for the audio callback and a
// background recording writer. push() never waits and never partially writes.
template <std::size_t Capacity>
class StereoRecordingFifo
{
    static_assert(Capacity > 0, "FIFO capacity must be positive");
    static_assert((Capacity & (Capacity - 1)) == 0,
                  "FIFO capacity must be a power of two");
    static_assert(std::atomic<std::size_t>::is_always_lock_free,
                  "Recording FIFO indices must be lock-free on real-time targets");

public:
    struct Frame { float left; float right; };

    [[nodiscard]] bool push(const float* left, const float* right,
                            std::size_t frames) noexcept
    {
        if (frames == 0)
            return true;
        if (left == nullptr || right == nullptr || frames > Capacity)
        {
            droppedFrames_.fetch_add(frames, std::memory_order_relaxed);
            return false;
        }

        const auto write = writePosition_.load(std::memory_order_relaxed);
        const auto read = readPosition_.load(std::memory_order_acquire);
        const auto available = Capacity - (write - read);
        if (frames > available)
        {
            droppedFrames_.fetch_add(frames, std::memory_order_relaxed);
            return false;
        }

        for (std::size_t i = 0; i < frames; ++i)
            data_[(write + i) & (Capacity - 1)] = { left[i], right[i] };

        writePosition_.store(write + frames, std::memory_order_release);
        return true;
    }

    [[nodiscard]] std::size_t pop(float* left, float* right,
                                  std::size_t maximumFrames) noexcept
    {
        if (left == nullptr || right == nullptr || maximumFrames == 0)
            return 0;

        const auto read = readPosition_.load(std::memory_order_relaxed);
        const auto write = writePosition_.load(std::memory_order_acquire);
        const auto count = (write - read) < maximumFrames
            ? (write - read) : maximumFrames;

        for (std::size_t i = 0; i < count; ++i)
        {
            const auto& frame = data_[(read + i) & (Capacity - 1)];
            left[i] = frame.left;
            right[i] = frame.right;
        }

        readPosition_.store(read + count, std::memory_order_release);
        return count;
    }

    [[nodiscard]] std::size_t availableFrames() const noexcept
    {
        const auto write = writePosition_.load(std::memory_order_acquire);
        const auto read = readPosition_.load(std::memory_order_acquire);
        return write - read;
    }

    [[nodiscard]] std::size_t droppedFrames() const noexcept
    {
        return droppedFrames_.load(std::memory_order_relaxed);
    }

    void reset() noexcept
    {
        // Call only while producer and consumer are stopped.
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
