#include "audio/TakeLaneSet.h"

#include <cstdint>
#include <cstdlib>
#include <iostream>

#define CHECK(condition) do { if (!(condition)) { \
    std::cerr << "CHECK failed at line " << __LINE__ << ": " #condition << '\n'; \
    return EXIT_FAILURE; \
} } while (false)

int main()
{
    using kadris::audio::CompRegion;
    using kadris::audio::TakeLaneSet;

    TakeLaneSet lanes;
    CHECK(lanes.addTake("Take 001", 48000) == 0);
    CHECK(lanes.addTake("Take 002", 48000) == 1);
    CHECK(lanes.addTake("Take 003", 0) == TakeLaneSet::invalidIndex);
    CHECK(lanes.addTake("", 100) == TakeLaneSet::invalidIndex);

    CHECK(lanes.addCompRegion({ 0, 0, 12000, 0 }));
    CHECK(lanes.addCompRegion({ 12000, 4000, 8000, 1 }));
    CHECK(lanes.addCompRegion({ 20000, 20000, 6000, 0 }));
    CHECK(lanes.compRegions().size() == 3);
    CHECK(lanes.compRegions()[1].takeIndex == 1);

    CHECK(!lanes.addCompRegion({ 10000, 0, 5000, 1 }));
    CHECK(!lanes.addCompRegion({ 19000, 0, 3000, 1 }));
    CHECK(!lanes.addCompRegion({ 25999, 0, 1, 1 }));

    CHECK(!lanes.addCompRegion({ 30000, 47999, 2, 0 }));
    CHECK(!lanes.addCompRegion({ 30000, 0, 10, 9 }));
    CHECK(!lanes.addCompRegion({ 30000, 0, 0, 0 }));
    CHECK(!lanes.addCompRegion({ UINT64_MAX - 2, 0, 4, 0 }));

    const auto firstSample = lanes.sourceAt(11999);
    CHECK(firstSample && firstSample->takeIndex == 0 && firstSample->sourceSample == 11999);
    const auto secondTake = lanes.sourceAt(12000);
    CHECK(secondTake && secondTake->takeIndex == 1 && secondTake->sourceSample == 4000);
    const auto secondTakeEnd = lanes.sourceAt(19999);
    CHECK(secondTakeEnd && secondTakeEnd->takeIndex == 1 && secondTakeEnd->sourceSample == 11999);
    CHECK(!lanes.sourceAt(26000));
    CHECK(!lanes.sourceAt(50000));

    CHECK(lanes.removeCompRegion(12000));
    CHECK(!lanes.sourceAt(12000));
    CHECK(!lanes.removeCompRegion(12000));
    CHECK(lanes.compRegions().size() == 2);
    CHECK(lanes.compRegions()[1].timelineStart == 20000);

    CHECK(lanes.replaceCompRegion({ 0, 6000, 12000, 1 }));
    const auto switched = lanes.sourceAt(25);
    CHECK(switched && switched->takeIndex == 1 && switched->sourceSample == 6025);

    CHECK(!lanes.replaceCompRegion({ 0, 6000, 21000, 1 }));
    const auto unchanged = lanes.sourceAt(25);
    CHECK(unchanged && unchanged->takeIndex == 1 && unchanged->sourceSample == 6025);

    CHECK(!lanes.replaceCompRegion({ 1, 0, 100, 0 }));
    CHECK(!lanes.replaceCompRegion({ 0, 47999, 2, 0 }));

    // Split the switched region and preserve continuous source mapping.
    CHECK(lanes.splitCompRegionAt(6000));
    CHECK(lanes.compRegions().size() == 3);
    CHECK(lanes.compRegions()[0].timelineStart == 0);
    CHECK(lanes.compRegions()[0].length == 6000);
    CHECK(lanes.compRegions()[1].timelineStart == 6000);
    CHECK(lanes.compRegions()[1].sourceOffset == 12000);
    CHECK(lanes.compRegions()[1].length == 6000);
    CHECK(lanes.compRegions()[1].takeIndex == 1);
    const auto beforeSplit = lanes.sourceAt(5999);
    const auto afterSplit = lanes.sourceAt(6000);
    CHECK(beforeSplit && beforeSplit->takeIndex == 1 && beforeSplit->sourceSample == 11999);
    CHECK(afterSplit && afterSplit->takeIndex == 1 && afterSplit->sourceSample == 12000);
    CHECK(!lanes.splitCompRegionAt(0));
    CHECK(!lanes.splitCompRegionAt(6000));
    CHECK(!lanes.splitCompRegionAt(12000));
    CHECK(!lanes.splitCompRegionAt(99999));
    CHECK(lanes.compRegions().size() == 3);
    return EXIT_SUCCESS;
}
