#pragma once

#include "StereoRecordingFifo.h"
#include "WavFileWriter.h"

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
// File I/O is confined to this worker. push() is the non-blocking audio-side API.
class StereoRecordingWorker
{
public:
    static constexpr std::size_t fifoCapacity = 262144;

    StereoRecordingWorker() = default;
    StereoRecordingWorker(const StereoRecordingWorker&) = delete;
    StereoRecordingWorker& operator=(const StereoRecordingWorker&) = delete;
    ~StereoRecordingWorker() { stop(); }

    // Call from the control/UI thread; waits for the file to open.
    [[nodiscard]] bool start(const std::string& path, std::uint32_t sampleRate)
    {
        std::lock_guard<std::mutex> guard(lifecycleMutex_);
        if (thread_.joinable() || path.empty() || sampleRate == 0)
            return false;

        fifo_->reset();
        stopRequested_.store(false, std::memory_order_relaxed);
        accepting_.store(false, std::memory_order_relaxed);
        failed_.store(false, std::memory_order_relaxed);

        std::promise<bool> opened;
        auto ready = opened.get_future();
        thread_ = std::thread([this, path, sampleRate,
                               opened = std::move(opened)]() mutable {
            run(path, sampleRate, std::move(opened));
        });
        const bool success = ready.get();
        if (!success && thread_.joinable())
            thread_.join();
        return success;
    }

    // Single-producer audio callback API: no file access, locks, or allocation.
    [[nodiscard]] bool push(const float* left, const float* right,
                            std::size_t frames) noexcept
    {
        if (!accepting_.load(std::memory_order_acquire))
            return false;
        return fifo_->push(left, right, frames);
    }

    // Stop the audio producer before calling stop() on the control thread.
    void stop()
    {
        std::lock_guard<std::mutex> guard(lifecycleMutex_);
        accepting_.store(false, std::memory_order_release);
        stopRequested_.store(true, std::memory_order_release);
        if (thread_.joinable())
            thread_.join();
    }

    [[nodiscard]] bool isRecording() const noexcept
    {
        return accepting_.load(std::memory_order_acquire);
    }
    [[nodiscard]] bool hasFailed() const noexcept
    {
        return failed_.load(std::memory_order_acquire);
    }
    [[nodiscard]] std::size_t droppedFrames() const noexcept
    {
        return fifo_->droppedFrames();
    }

private:
    void run(const std::string& path, std::uint32_t sampleRate,
             std::promise<bool> opened)
    {
        WavFileWriter writer;
        if (!writer.open(path, sampleRate))
        {
            failed_.store(true, std::memory_order_release);
            opened.set_value(false);
            return;
        }

        accepting_.store(true, std::memory_order_release);
        opened.set_value(true);

        std::array<float, 4096> left {};
        std::array<float, 4096> right {};
        bool writeSucceeded = true;
        while (!stopRequested_.load(std::memory_order_acquire)
               || fifo_->availableFrames() != 0)
        {
            const auto count = fifo_->pop(left.data(), right.data(), left.size());
            if (count != 0)
            {
                if (writeSucceeded)
                    writeSucceeded = writer.writeStereo(left.data(), right.data(), count);
                if (!writeSucceeded)
                    failed_.store(true, std::memory_order_release);
            }
            else if (!stopRequested_.load(std::memory_order_acquire))
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
        if (!writer.close())
            failed_.store(true, std::memory_order_release);
    }

    // Keep the 2 MiB FIFO off the UI/test thread stack (Windows stacks can be small).
    std::unique_ptr<StereoRecordingFifo<fifoCapacity>> fifo_
        = std::make_unique<StereoRecordingFifo<fifoCapacity>>();
    std::thread thread_;
    std::mutex lifecycleMutex_;
    std::atomic<bool> accepting_ { false };
    std::atomic<bool> stopRequested_ { false };
    std::atomic<bool> failed_ { false };
};
} // namespace kadris::audio
