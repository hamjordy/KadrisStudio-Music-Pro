#include "audio/TakeCompRenderPlan.h"

#include <cstdlib>
#include <cstdio>
#include <cstdint>
#include <vector>

#define CHECK(condition) do { if (!(condition)) { std::fprintf(stderr, "CHECK failed at line %d: %s\\n", __LINE__, #condition); std::abort(); } } while (false)

int main()
{
    using namespace kadris::audio;

    TakeLaneSet lanes;
    CHECK(lanes.addTake("Take 001", 8) == 0);
    CHECK(lanes.addTake("Take 002", 8) == 1);
    CHECK(lanes.addCompRegion({ 0, 2, 3, 0 }));
    CHECK(lanes.addCompRegion({ 5, 1, 4, 1 }));

    std::vector<OwnedAudioClip> takes(2);
    takes[0].left = { 0, 1, 2, 3, 4, 5, 6, 7 };
    takes[0].gain = 0.75f;
    takes[1].left = { 10, 11, 12, 13, 14, 15, 16, 17 };
    takes[1].right = { 20, 21, 22, 23, 24, 25, 26, 27 };

    const auto comp = buildCompRenderClips(lanes, takes);
    CHECK(comp && comp->size() == 2);
    CHECK((*comp)[0].timelineStart == 0 && (*comp)[0].sourceOffset == 2
           && (*comp)[0].length == 3);
    CHECK((*comp)[0].leftSamples()[2] == 2.0f);
    CHECK((*comp)[0].gain == 0.75f);
    CHECK((*comp)[1].timelineStart == 5 && (*comp)[1].sourceOffset == 1
           && (*comp)[1].length == 4);
    CHECK((*comp)[1].leftSamples()[1] == 11.0f);
    CHECK((*comp)[1].rightSamples()[1] == 21.0f);

    // Comp output owns/shared-owns source data after the input vector is gone.
    auto shared = (*comp)[0].sharedSource;
    takes.clear();
    CHECK(shared && shared->left[2] == 2.0f);

    // Mismatched source count and source data shorter than the take metadata fail.
    CHECK(!buildCompRenderClips(lanes, std::span<const OwnedAudioClip>{}));
    std::vector<OwnedAudioClip> shortTakes(2);
    shortTakes[0].left = { 1, 2 };
    shortTakes[1].left = { 1, 2, 3, 4, 5, 6, 7, 8 };
    CHECK(!buildCompRenderClips(lanes, shortTakes));
    // A recorded take is retained as source material and its comp region is
    // immediately inserted into the dedicated render layer for audio rendering.
    OwnedAudioTrack track;
    OwnedAudioClip recorded;
    recorded.left = { 0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.6f };
    recorded.length = 6;
    CHECK(appendRecordedTake(track, std::move(recorded), "Take 001", 12));
    CHECK(track.takes.size() == 1);
    CHECK(track.takeLanes.takes().size() == 1);
    CHECK(track.takeLanes.compRegions().size() == 1);
    CHECK(track.takeCompClips.size() == 1);
    CHECK(track.takeCompClips.front().timelineStart == 12);
    CHECK(track.takeCompClips.front().length == 6);
    CHECK(track.takeCompClips.front().leftSamples()[3] == 0.4f);

    MultitrackRenderPlan plan({ track });
    CHECK(plan.isValid());
    CHECK(plan.trackCount() == 1);
    CHECK(plan.tracks()[0].clips.size() == 1);
    std::vector<float> renderedLeft(6), renderedRight(6);
    MultitrackMixer::render(12, plan.tracks(), { renderedLeft, renderedRight });
    CHECK(renderedLeft[0] == 0.1f && renderedLeft[3] == 0.4f);

    // Replacing a take selection and rebuilding the comp layer changes the
    // immutable render plan output while preserving ordinary arrangement clips.
    OwnedAudioClip alternate;
    alternate.left = { 0.7f, 0.8f, 0.9f, 0.6f, 0.5f, 0.4f };
    alternate.length = 6;
    track.takes.push_back(std::move(alternate));
    CHECK(track.takeLanes.addTake("Take 002", 6) == 1);
    CHECK(track.takeLanes.replaceCompRegion({ 12, 0, 6, 1 }));
    CHECK(rebuildTakeCompRenderClips(track));
    CHECK(track.takeCompClips.size() == 1);
    MultitrackRenderPlan editedPlan({ track });
    CHECK(editedPlan.isValid());
    MultitrackMixer::render(12, editedPlan.tracks(), { renderedLeft, renderedRight });
    CHECK(renderedLeft[0] == 0.7f && renderedLeft[2] == 0.9f);

    // Alternate recording passes are retained without replacing the active comp.
    OwnedAudioClip thirdPass;
    thirdPass.left = { 0.2f, 0.3f, 0.4f, 0.5f, 0.6f, 0.7f };
    const auto thirdIndex = appendAlternateTake(track, std::move(thirdPass), "Take 003");
    CHECK(thirdIndex && *thirdIndex == 2);
    CHECK(track.takes.size() == 3);
    CHECK(track.takeCompClips.front().leftSamples()[0] == 0.7f);

    CHECK(selectRecordedTake(track, 12, 1, 4, 2));
    CHECK(track.takeCompClips.size() == 1);
    CHECK(track.takeCompClips.front().sourceOffset == 1);
    CHECK(track.takeCompClips.front().length == 4);
    MultitrackRenderPlan thirdPassPlan({ track });
    CHECK(thirdPassPlan.isValid());
    std::vector<float> thirdLeft(6), thirdRight(6);
    MultitrackMixer::render(12, thirdPassPlan.tracks(), { thirdLeft, thirdRight });
    CHECK(thirdLeft[0] == 0.3f && thirdLeft[3] == 0.6f);

    // Invalid selection leaves both stored takes and audible comp unchanged.
    CHECK(!selectRecordedTake(track, 12, 5, 4, 2));
    CHECK(track.takes.size() == 3);
    CHECK(track.takeCompClips.front().sourceOffset == 1);
    CHECK(track.takeCompClips.front().length == 4);

    // Removing an unused take compacts indexes without changing the active audio.
    CHECK(removeUnusedTake(track, 1));
    CHECK(track.takes.size() == 2);
    CHECK(track.takeLanes.takes().size() == 2);
    CHECK(track.takeLanes.compRegions().front().takeIndex == 1);
    CHECK(track.takeCompClips.front().leftSamples()[track.takeCompClips.front().sourceOffset] == 0.3f);
    CHECK(!removeUnusedTake(track, 1)); // The active take is protected.
    CHECK(!removeUnusedTake(track, 9)); // Out-of-range indexes are rejected.
    MultitrackRenderPlan afterRemovalPlan({ track });
    CHECK(afterRemovalPlan.isValid());
    std::vector<float> afterRemovalLeft(6), afterRemovalRight(6);
    MultitrackMixer::render(12, afterRemovalPlan.tracks(), { afterRemovalLeft, afterRemovalRight });
    CHECK(afterRemovalLeft[0] == 0.3f && afterRemovalLeft[3] == 0.6f);

    // Invalid recordings must not partially mutate the destination track.
    OwnedAudioClip emptyTake;
    CHECK(!appendRecordedTake(track, std::move(emptyTake), "Invalid", 18));
    CHECK(track.takes.size() == 2);
    CHECK(track.takeLanes.takes().size() == 2);
    CHECK(track.takeCompClips.size() == 1);
    CHECK(track.takeCompClips.front().leftSamples()[track.takeCompClips.front().sourceOffset] == 0.3f);
    return 0;
}
