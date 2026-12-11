#include "timeline/SnapGrid.h"

#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
void expect(bool condition, const char* message)
{
    if (!condition)
    {
        std::cerr << "FAILED: " << message << '\\n';
        std::exit(EXIT_FAILURE);
    }
}
}

int main()
{
    using kadris::timeline::snapSampleToGrid;

    expect(snapSampleToGrid(0, 100) == 0, "zero must remain on the grid");
    expect(snapSampleToGrid(200, 100) == 200, "grid-aligned samples must remain unchanged");
    expect(snapSampleToGrid(249, 100) == 200, "positions below the midpoint snap down");
    expect(snapSampleToGrid(251, 100) == 300, "positions above the midpoint snap up");
    expect(snapSampleToGrid(250, 100) == 300, "exact midpoint ties snap forward");
    expect(snapSampleToGrid(1, 1) == 1, "one-sample grid must preserve every position");
    expect(!snapSampleToGrid(42, 0), "zero-sized grid intervals must be rejected");

    const auto max = std::numeric_limits<std::uint64_t>::max();
    expect(snapSampleToGrid(max, 100) == max - (max % 100),
           "overflow near the integer limit must safely snap down");

    std::cout << "All SnapGrid tests passed.\\n";
    return EXIT_SUCCESS;
}
