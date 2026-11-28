#include "timeline/ClipEditing.h"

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
    using kadris::timeline::ClipRegion;
    using kadris::timeline::splitClipRegion;

    const ClipRegion original { 1000, 250, 800 };
    const auto split = splitClipRegion(original, 1300);
    expect(split.has_value(), "a split strictly inside a clip must succeed");
    expect(split->first.timelineStart == 1000 && split->first.sourceOffset == 250
           && split->first.length == 300,
           "left segment must retain the original start and source offset");
    expect(split->second.timelineStart == 1300 && split->second.sourceOffset == 550
           && split->second.length == 500,
           "right segment must continue at the split in both timeline and source");

    expect(split->first.length + split->second.length == original.length,
           "split segments must preserve the complete original duration");
    expect(split->first.sourceOffset + split->first.length == split->second.sourceOffset,
           "split source ranges must be contiguous without overlap or gaps");

    expect(!splitClipRegion(original, original.timelineStart),
           "splitting at the clip start must be rejected");
    expect(!splitClipRegion(original, original.timelineStart + original.length),
           "splitting at the clip end must be rejected");
    expect(!splitClipRegion(original, original.timelineStart + original.length + 1),
           "splitting after the clip must be rejected");
    expect(!splitClipRegion(ClipRegion { 0, 0, 1 }, 0),
           "a one-sample clip cannot be split into two non-empty clips");
    expect(!splitClipRegion(ClipRegion { 0, 0, 0 }, 0),
           "an empty clip cannot be split");

    const auto max = std::numeric_limits<std::uint64_t>::max();
    expect(!splitClipRegion(ClipRegion { max - 2, 0, 4 }, max - 1),
           "timeline end overflow must be rejected");
    expect(!splitClipRegion(ClipRegion { 0, max - 1, 4 }, 2),
           "source range overflow must be rejected");

    std::cout << "All ClipEditing tests passed.\\n";
    return EXIT_SUCCESS;
}
