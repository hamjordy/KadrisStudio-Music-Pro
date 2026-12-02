#include "audio/TakeLaneSet.h"

#include <cassert>
#include <cstdint>

int main()
{
    using kadris::audio::CompRegion;
    using kadris::audio::TakeLaneSet;

    TakeLaneSet lanes;
    assert(lanes.addTake("Take 001", 48000) == 0);
    assert(lanes.addTake("Take 002", 48000) == 1);
    assert(lanes.addTake("Take 003", 0) == TakeLaneSet::invalidIndex);
    assert(lanes.addTake("", 100) == TakeLaneSet::invalidIndex);

    assert(lanes.addCompRegion({ 0, 0, 12000, 0 }));
    assert(lanes.addCompRegion({ 12000, 4000, 8000, 1 }));
    assert(lanes.addCompRegion({ 20000, 20000, 6000, 0 }));
    assert(lanes.compRegions().size() == 3);
    assert(lanes.compRegions()[1].takeIndex == 1);

    // Comp regions remain ordered and cannot overlap.
    assert(!lanes.addCompRegion({ 10000, 0, 5000, 1 }));
    assert(!lanes.addCompRegion({ 19000, 0, 3000, 1 }));
    assert(!lanes.addCompRegion({ 26000, 0, 1, 1 }));

    // Invalid source ranges, take references, zero lengths and overflow reject.
    assert(!lanes.addCompRegion({ 30000, 47999, 2, 0 }));
    assert(!lanes.addCompRegion({ 30000, 0, 10, 9 }));
    assert(!lanes.addCompRegion({ 30000, 0, 0, 0 }));
    assert(!lanes.addCompRegion({ UINT64_MAX - 2, 0, 4, 0 }));

    const auto firstSample = lanes.sourceAt(11999);
    assert(firstSample && firstSample->takeIndex == 0 && firstSample->sourceSample == 11999);
    const auto secondTake = lanes.sourceAt(12000);
    assert(secondTake && secondTake->takeIndex == 1 && secondTake->sourceSample == 4000);
    const auto secondTakeEnd = lanes.sourceAt(19999);
    assert(secondTakeEnd && secondTakeEnd->takeIndex == 1 && secondTakeEnd->sourceSample == 11999);
    assert(!lanes.sourceAt(26000)); // end boundary is outside the comp
    assert(!lanes.sourceAt(50000)); // empty timeline gap

    assert(lanes.removeCompRegion(12000));
    assert(!lanes.sourceAt(12000)); // removed section becomes a gap
    assert(!lanes.removeCompRegion(12000));
    assert(lanes.compRegions().size() == 2);
    assert(lanes.compRegions()[1].timelineStart == 20000);
    return 0;
}
