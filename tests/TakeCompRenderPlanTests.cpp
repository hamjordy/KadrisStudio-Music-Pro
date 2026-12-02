#include "audio/TakeCompRenderPlan.h"

#include <cassert>
#include <cstdint>
#include <vector>

int main()
{
    using namespace kadris::audio;

    TakeLaneSet lanes;
    assert(lanes.addTake("Take 001", 8) == 0);
    assert(lanes.addTake("Take 002", 8) == 1);
    assert(lanes.addCompRegion({ 0, 2, 3, 0 }));
    assert(lanes.addCompRegion({ 5, 1, 4, 1 }));

    std::vector<OwnedAudioClip> takes(2);
    takes[0].left = { 0, 1, 2, 3, 4, 5, 6, 7 };
    takes[0].gain = 0.75f;
    takes[1].left = { 10, 11, 12, 13, 14, 15, 16, 17 };
    takes[1].right = { 20, 21, 22, 23, 24, 25, 26, 27 };

    const auto comp = buildCompRenderClips(lanes, takes);
    assert(comp && comp->size() == 2);
    assert((*comp)[0].timelineStart == 0 && (*comp)[0].sourceOffset == 2
           && (*comp)[0].length == 3);
    assert((*comp)[0].leftSamples()[2] == 2.0f);
    assert((*comp)[0].gain == 0.75f);
    assert((*comp)[1].timelineStart == 5 && (*comp)[1].sourceOffset == 1
           && (*comp)[1].length == 4);
    assert((*comp)[1].leftSamples()[1] == 11.0f);
    assert((*comp)[1].rightSamples()[1] == 21.0f);

    // Comp output owns/shared-owns source data after the input vector is gone.
    auto shared = (*comp)[0].sharedSource;
    takes.clear();
    assert(shared && shared->left[2] == 2.0f);

    // Mismatched source count and source data shorter than the take metadata fail.
    assert(!buildCompRenderClips(lanes, std::span<const OwnedAudioClip>{}));
    std::vector<OwnedAudioClip> shortTakes(2);
    shortTakes[0].left = { 1, 2 };
    shortTakes[1].left = { 1, 2, 3, 4, 5, 6, 7, 8 };
    assert(!buildCompRenderClips(lanes, shortTakes));
    return 0;
}
