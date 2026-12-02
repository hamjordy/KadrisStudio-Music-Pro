#pragma once

#include "MultiChannelRecordingFifo.h"
#include "MultiChannelWavFileWriter.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace kadris::audio
{
// Background WAV writer; pushPlanar() is suitable for a single audio callback.
class MultiChannelRecordingWorker
{
public:
    static constexpr std::size_t maximumChannels = MultiChannelWavFileWriter::maximumChannels;
    static constexpr std::size_t fifoCapacity = 65536;
    static constexpr std::size_t blockSize = 1024;

    MultiChannelRecordingWorker()
        : fifo_(std::make_unique<Fifo>()) {}
    MultiChannelRecordingWorker(const MultiChannelRecordingWorker&) = delete;
    MultiChannelRecordingWorker& operator=(const MultiChannelRecordingWorker&) = delete;
    ~MultiChannelRecordingWorker() { stop(); }

    [[nodiscard]] bool start(const std::string& path, std::uint32_t sampleRate,
                             std::size_t channels)
    {
        std::lock_guard<std::mutex> guard(lifecycleMutex_);
        if (thread_.joinable() || path.empty() || sampleRate == 0
            || channels == 0 || channels > maximumChannels) return false;
        fifo_->reset();
        channelCount_ = channels;
        stopRequested_.store(false, std::memory_order_relaxed);
        accepting_.store(false, std::memory_order_relaxed);
        failed_.store(false, std::memory_order_relaxed);
        std::promise<bool> opened;
        auto ready = opened.get_future();
        thread_ = std::thread([this, path, sampleRate, opened = std::move(opened)]() mutable {
            run(path, sampleRate, std::move(opened));
        });
        const bool success = ready.get();
        if (!success && thread_.joinable()) thread_.join();
        return success;
    }

    [[nodiscard]] bool pushPlanar(const float* const* inputs, std::size_t channels,
                                  std::size_t frames) noexcept
    {
        if (!accepting_.load(std::memory_order_acquire) || channels != channelCount_)
            return false;
        return fifo_->push(inputs, channels, frames);
    }

    // Stop/detach the producer callback before calling this method.
    void stop()
    {
        std::lock_guard<std::mutex> guard(lifecycleMutex_);
        accepting_.store(false, std::memory_order_release);
        stopRequested_.store(true, std::memory_order_release);
        if (thread_.joinable()) thread_.join();
    }
    [[nodiscard]] bool isRecording() const noexcept
    { return accepting_.load(std::memory_order_acquire); }
    [[nodiscard]] bool hasFailed() const noexcept
    { return failed_.load(std::memory_order_acquire); }
    [[nodiscard]] std::size_t droppedFrames() const noexcept
    { return fifo_->droppedFrames(); }
    [[nodiscard]] std::size_t channelCount() const noexcept { return channelCount_; }

private:
    using Fifo = MultiChannelRecordingFifo<fifoCapacity, maximumChannels>;

    void run(const std::string& path, std::uint32_t sampleRate, std::promise<bool> opened)
    {
        MultiChannelWavFileWriter writer;
        if (!writer.open(path, sampleRate, static_cast<std::uint16_t>(channelCount_)))
        {
            failed_.store(true, std::memory_order_release);
            opened.set_value(false);
            return;
        }
        accepting_.store(true, std::memory_order_release);
        opened.set_value(true);

        std::array<std::array<float, blockSize>, maximumChannels> storage {};
        std::array<float*, maximumChannels> writable {};
        std::array<const float*, maximumChannels> readable {};
        for (std::size_t channel = 0; channel < channelCount_; ++channel)
        {
            writable[channel] = storage[channel].data();
            readable[channel] = storage[channel].data();
        }
        bool writeSucceeded = true;
        while (!stopRequested_.load(std::memory_order_acquire)
               || fifo_->availableFrames() != 0)
        {
            const auto count = fifo_->pop(writable.data(), channelCount_, blockSize);
            if (count != 0)
            {
                if (writeSucceeded)
                    writeSucceeded = writer.writePlanar(readable.data(), count);
                if (!writeSucceeded) failed_.store(true, std::memory_order_release);
            }
            else if (!stopRequested_.load(std::memory_order_acquire))
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        if (!writer.close()) failed_.store(true, std::memory_order_release);
    }

    std::unique_ptr<Fifo> fifo_;
    std::thread thread_;
    std::mutex lifecycleMutex_;
    std::atomic<bool> accepting_ { false };
    std::atomic<bool> stopRequested_ { false };
    std::atomic<bool> failed_ { false };
    std::size_t channelCount_ { 0 };
};
} // namespace kadris::audio
