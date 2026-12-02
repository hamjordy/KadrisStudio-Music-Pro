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

    assert(lanes.removeCompRegion(12000));
    assert(!lanes.removeCompRegion(12000));
    assert(lanes.compRegions().size() == 2);
    assert(lanes.compRegions()[1].timelineStart == 20000);
    return 0;
}
