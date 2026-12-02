#include "audio/StereoRecordingFifo.h"

#include <array>
#include <cstdlib>
#include <iostream>

namespace
{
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
    using kadris::audio::StereoRecordingFifo;
    StereoRecordingFifo<8> fifo;
    std::array<float, 5> left { 1, 2, 3, 4, 5 };
    std::array<float, 5> right { -1, -2, -3, -4, -5 };
    std::array<float, 8> outLeft {};
    std::array<float, 8> outRight {};

    expect(fifo.availableFrames() == 0, "FIFO starts empty");
    expect(fifo.push(left.data(), right.data(), 5), "accepts a block that fits");
    expect(fifo.availableFrames() == 5, "publishes complete frames");
    expect(fifo.pop(outLeft.data(), outRight.data(), 3) == 3,
           "consumer can drain a smaller block");
    expect(outLeft[0] == 1 && outLeft[2] == 3
           && outRight[0] == -1 && outRight[2] == -3,
           "preserves stereo samples and channel order");

    std::array<float, 5> nextLeft { 6, 7, 8, 9, 10 };
    std::array<float, 5> nextRight { -6, -7, -8, -9, -10 };
    expect(fifo.push(nextLeft.data(), nextRight.data(), 5),
           "wraps around the end of the storage");
    expect(fifo.availableFrames() == 7, "tracks wrapped occupancy");
    expect(!fifo.push(left.data(), right.data(), 2),
           "rejects a block rather than partially recording it");
    expect(fifo.droppedFrames() == 2, "counts dropped input frames");

    expect(fifo.pop(outLeft.data(), outRight.data(), 8) == 7,
           "drains all remaining frames");
    expect(outLeft[0] == 4 && outLeft[1] == 5
           && outLeft[2] == 6 && outLeft[6] == 10,
           "wrapped data remains in chronological order");
    expect(fifo.availableFrames() == 0, "returns to empty after draining");

    // Oversized callback blocks must be rejected atomically and fully counted.
    expect(!fifo.push(left.data(), right.data(), 9),
           "rejects a block larger than FIFO capacity");
    expect(fifo.availableFrames() == 0,
           "oversized block does not publish partial audio");
    expect(fifo.droppedFrames() == 11,
           "counts every frame from a rejected oversized block");

    expect(!fifo.push(nullptr, right.data(), 1), "rejects missing input channel");
    expect(fifo.droppedFrames() == 12, "counts invalid input frames");
    fifo.reset();
    expect(fifo.availableFrames() == 0 && fifo.droppedFrames() == 0,
           "reset clears counters when audio is stopped");

    std::cout << "All StereoRecordingFifo tests passed.\n";
    return EXIT_SUCCESS;
}
