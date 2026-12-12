#include "audio/ArmedTrackRecordingDispatch.h"

#include <array>
#include <cstddef>
#include <cstdlib>
#include <iostream>

namespace
{
struct FakeWorker
{
    const float* captured { nullptr };
    std::size_t channels { 0 };
    std::size_t frames { 0 };
    bool accept { true };

    bool pushPlanar(const float* const* inputs, std::size_t channelCount,
                    std::size_t frameCount) noexcept
    {
        captured = inputs != nullptr && channelCount != 0 ? inputs[0] : nullptr;
        channels = channelCount;
        frames = frameCount;
        return accept;
    }
};

void expect(bool condition, const char* message)
{
    if (!condition)
    {
        std::cerr << "FAILED: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}
}

int main()
{
    using namespace kadris::audio;
    std::array<float, 4> inputA { 0.1f, 0.2f, 0.3f, 0.4f };
    std::array<float, 4> inputB { -0.1f, -0.2f, -0.3f, -0.4f };
    std::array<const float*, 3> bus { inputA.data(), inputB.data(), nullptr };
    std::array<std::size_t, 3> destinations { 0, 2, 0 };
    std::array<FakeWorker, 3> workerStorage {};
    std::array<FakeWorker*, 3> workers {
        &workerStorage[0], &workerStorage[1], &workerStorage[2]
    };

    expect(dispatchArmedTrackInputs(bus, destinations, 2, workers, 4),
           "all valid armed-track inputs must be dispatched");
    expect(workerStorage[0].captured == inputA.data()
           && workerStorage[0].channels == 1 && workerStorage[0].frames == 4,
           "first bus input must reach its assigned mono worker");
    expect(workerStorage[2].captured == inputB.data()
           && workerStorage[2].channels == 1 && workerStorage[2].frames == 4,
           "second bus input must reach its assigned destination track");
    expect(workerStorage[1].frames == 0,
           "unassigned tracks must not receive recording data");

    workerStorage[2].accept = false;
    expect(!dispatchArmedTrackInputs(bus, destinations, 2, workers, 4),
           "a worker FIFO overflow must be reported to the caller");
    expect(dispatchArmedTrackInputs(bus, destinations, 0, workers, 4),
           "an empty armed-track bus must be a successful no-op");
    expect(!dispatchArmedTrackInputs(bus, destinations, 4, workers, 4),
           "bus sizes beyond fixed capacity must be rejected");

    bus[1] = nullptr;
    expect(!dispatchArmedTrackInputs(bus, destinations, 2, workers, 4),
           "null source pointers must be rejected without crashing");

    std::cout << "ArmedTrackRecordingDispatch tests passed\n";
    return EXIT_SUCCESS;
}
