#include "audio/MultitrackRenderPlan.h"
#include "audio/MultitrackBlockRenderer.h"

#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <utility>
#include <vector>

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
    using namespace kadris::audio;

    // Recording arm and input selections belong to the track model, so they
    // survive the same value copies used by edit history and project edits.
    OwnedAudioTrack recordingStateTrack;
    expect(!recordingStateTrack.recordingArmed && recordingStateTrack.recordingInput == 0,
           "new tracks must start disarmed on the first enabled hardware input");
    recordingStateTrack.recordingArmed = true;
    recordingStateTrack.recordingInput = 3;
    const auto copiedRecordingState = recordingStateTrack;
    expect(copiedRecordingState.recordingArmed && copiedRecordingState.recordingInput == 3,
           "track copies must preserve recording arm and input assignment");

    OwnedAudioClip mono;
    mono.left = { 0.1f, 0.2f, 0.3f, 0.4f };
    mono.timelineStart = 2;
    mono.length = 4;

    OwnedAudioClip stereo;
    stereo.left = { 0.5f, 0.6f, 0.7f };
    stereo.right = { -0.5f, -0.6f, -0.7f };
    stereo.timelineStart = 0;
    stereo.length = 3;
    stereo.gain = 0.5f;

    OwnedAudioTrack firstTrack;
    firstTrack.clips.push_back(std::move(mono));

    OwnedAudioTrack secondTrack;
    secondTrack.clips.push_back(std::move(stereo));
    secondTrack.gain = 0.5f;

    std::vector<OwnedAudioTrack> sourceTracks;
    sourceTracks.push_back(std::move(firstTrack));
    sourceTracks.push_back(std::move(secondTrack));

    const MultitrackRenderPlan plan(std::move(sourceTracks));
    expect(plan.isValid(), "a correctly formed owned plan must validate");
    expect(plan.trackCount() == 2, "plan must expose all owned tracks");

    std::array<float, 4> left {};
    std::array<float, 4> right {};
    MultitrackBlockRenderer renderer;
    renderer.renderNext(plan.tracks(), { left, right });

    expect(std::abs(left[0] - 0.125f) < 0.000001f && std::abs(right[0] + 0.125f) < 0.000001f,
           "stereo owned samples and track/clip gains must reach the renderer");
    expect(std::abs(left[1] - 0.15f) < 0.000001f && std::abs(right[1] + 0.15f) < 0.000001f,
           "stereo sample sequence must remain intact");
    expect(std::abs(left[2] - 0.275f) < 0.000001f && std::abs(right[2] + 0.075f) < 0.000001f,
           "mono and stereo clips must sum at their timeline positions");
    expect(std::abs(left[3] - 0.2f) < 0.000001f && std::abs(right[3] - 0.2f) < 0.000001f,
           "mono clip must feed both output channels");

    OwnedAudioTrack leftOutputTrack;
    OwnedAudioClip leftOutputClip;
    leftOutputClip.left = { 0.25f, 0.5f };
    leftOutputClip.length = 2;
    leftOutputTrack.clips.push_back(std::move(leftOutputClip));
    leftOutputTrack.outputRouting = TrackOutputRouting::leftMaster;
    std::vector<OwnedAudioTrack> leftOutputTracks;
    leftOutputTracks.push_back(std::move(leftOutputTrack));
    const MultitrackRenderPlan leftOutputPlan(std::move(leftOutputTracks));
    expect(leftOutputPlan.isValid(), "left master routing must be accepted by an owned render plan");
    std::array<float, 2> routedLeft {};
    std::array<float, 2> routedRight {};
    MultitrackBlockRenderer routedRenderer;
    routedRenderer.renderNext(leftOutputPlan.tracks(), { routedLeft, routedRight });
    expect(std::abs(routedLeft[0] - 0.25f) < 0.000001f
           && std::abs(routedRight[0]) < 0.000001f,
           "render plan must preserve per-track output routing");

    OwnedAudioTrack invalidRoutingTrack;
    invalidRoutingTrack.outputRouting = static_cast<TrackOutputRouting>(255);
    std::vector<OwnedAudioTrack> invalidRoutingTracks;
    invalidRoutingTracks.push_back(std::move(invalidRoutingTrack));
    const MultitrackRenderPlan invalidRoutingPlan(std::move(invalidRoutingTracks));
    expect(!invalidRoutingPlan.isValid()
           && invalidRoutingPlan.validationError().has_value(),
           "unsupported output routes must be rejected during plan validation");

    OwnedAudioTrack trimmedTrack;
    OwnedAudioClip trimmedClip;
    trimmedClip.left = { 0.1f, 0.2f, 0.3f, 0.4f, 0.5f };
    trimmedClip.sourceOffset = 1;
    trimmedClip.length = 2;
    trimmedTrack.clips.push_back(std::move(trimmedClip));
    std::vector<OwnedAudioTrack> trimmedTracks;
    trimmedTracks.push_back(std::move(trimmedTrack));
    const MultitrackRenderPlan trimmedPlan(std::move(trimmedTracks));
    expect(trimmedPlan.isValid(), "a clip trimmed to a valid source range must validate");
    std::array<float, 2> trimmedLeft {};
    std::array<float, 2> trimmedRight {};
    MultitrackBlockRenderer trimmedRenderer;
    trimmedRenderer.renderNext(trimmedPlan.tracks(), { trimmedLeft, trimmedRight });
    expect(std::abs(trimmedLeft[0] - 0.2f) < 0.000001f
           && std::abs(trimmedLeft[1] - 0.3f) < 0.000001f,
           "trimmed clips must render only the selected source sample range");

    OwnedAudioClip splitSource;
    splitSource.left = { 0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.6f };
    splitSource.length = 6;
    auto splitParts = splitOwnedAudioClip(splitSource, 2);
    expect(splitParts.has_value(), "valid owned clips must split");
    expect(splitSource.sharedSource != nullptr && splitSource.left.empty(),
           "split clips must move samples into shared backing storage");
    expect(splitParts->first.sharedSource == splitParts->second.sharedSource,
           "both split segments must reference the same decoded source buffer");
    expect(splitParts->first.length == 2 && splitParts->second.length == 4
           && splitParts->second.sourceOffset == 2,
           "split segments must retain exact timeline and source ranges");

    OwnedAudioClip splitWithFades;
    splitWithFades.left = { 0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.6f };
    splitWithFades.length = 6;
    splitWithFades.fadeInSamples = 5;
    splitWithFades.fadeOutSamples = 5;
    auto fadedSplitParts = splitOwnedAudioClip(splitWithFades, 2);
    expect(fadedSplitParts.has_value(), "clips with fades must remain splittable");
    expect(fadedSplitParts->first.fadeInSamples == 2
           && fadedSplitParts->first.fadeOutSamples == 0
           && fadedSplitParts->second.fadeInSamples == 0
           && fadedSplitParts->second.fadeOutSamples == 4,
           "split fades must be clamped to their resulting segment lengths");
    OwnedAudioTrack fadedSplitTrack;
    fadedSplitTrack.clips.push_back(fadedSplitParts->first);
    fadedSplitTrack.clips.push_back(fadedSplitParts->second);
    std::vector<OwnedAudioTrack> fadedSplitTracks;
    fadedSplitTracks.push_back(std::move(fadedSplitTrack));
    const MultitrackRenderPlan fadedSplitPlan(std::move(fadedSplitTracks));
    expect(fadedSplitPlan.isValid(),
           "splitting a clip inside its fade regions must produce a valid render plan");

    OwnedAudioTrack splitTrack;
    splitTrack.clips.push_back(splitParts->first);
    splitTrack.clips.push_back(splitParts->second);
    std::vector<OwnedAudioTrack> splitTracks;
    splitTracks.push_back(std::move(splitTrack));
    const MultitrackRenderPlan splitPlan(std::move(splitTracks));
    expect(splitPlan.isValid() && splitPlan.tracks()[0].clips.size() == 2,
           "render plan must accept multiple clips sharing one source");
    std::array<float, 6> splitLeft {};
    std::array<float, 6> splitRight {};
    MultitrackBlockRenderer splitRenderer;
    splitRenderer.renderNext(splitPlan.tracks(), { splitLeft, splitRight });
    for (std::size_t i = 0; i < splitLeft.size(); ++i)
        expect(std::abs(splitLeft[i] - static_cast<float>(i + 1) * 0.1f) < 0.000001f,
               "split clips must render the original samples continuously");

    // Repeated splits must preserve stereo source offsets and shared ownership.
    OwnedAudioClip stereoSplit;
    stereoSplit.left = { 0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.6f, 0.7f, 0.8f };
    stereoSplit.right = { -0.1f, -0.2f, -0.3f, -0.4f, -0.5f, -0.6f, -0.7f, -0.8f };
    stereoSplit.timelineStart = 20;
    stereoSplit.sourceOffset = 1;
    stereoSplit.length = 7;
    auto firstSplit = splitOwnedAudioClip(stereoSplit, 23);
    expect(firstSplit.has_value(), "stereo clips with a non-zero source offset must split");
    expect(firstSplit->first.timelineStart == 20 && firstSplit->first.sourceOffset == 1
           && firstSplit->first.length == 3,
           "first split segment must preserve its original timeline and source range");
    expect(firstSplit->second.timelineStart == 23 && firstSplit->second.sourceOffset == 4
           && firstSplit->second.length == 4,
           "second split segment must advance timeline and source offsets equally");
    auto secondSplit = splitOwnedAudioClip(firstSplit->second, 25);
    expect(secondSplit.has_value(), "a segment backed by shared samples must be splittable again");
    expect(secondSplit->first.sharedSource == firstSplit->first.sharedSource
           && secondSplit->second.sharedSource == firstSplit->first.sharedSource,
           "repeated split segments must all retain the same shared source");
    expect(secondSplit->first.sourceOffset == 4 && secondSplit->first.length == 2
           && secondSplit->second.sourceOffset == 6 && secondSplit->second.length == 2,
           "repeated split must preserve contiguous source ranges");

    OwnedAudioClip invalidSplit;
    invalidSplit.left = { 0.1f, 0.2f, 0.3f };
    invalidSplit.length = 3;
    expect(!splitOwnedAudioClip(invalidSplit, 0).has_value(),
           "splitting at the clip start must be rejected");
    expect(!splitOwnedAudioClip(invalidSplit, 3).has_value(),
           "splitting at the clip end must be rejected");

    OwnedAudioTrack invalidTrack;
    OwnedAudioClip invalidClip;
    invalidClip.left = { 1.0f, 2.0f };
    invalidClip.right = { 1.0f };
    invalidClip.length = 2;
    invalidTrack.clips.push_back(std::move(invalidClip));

    std::vector<OwnedAudioTrack> invalidTracks;
    invalidTracks.push_back(std::move(invalidTrack));
    const MultitrackRenderPlan invalidPlan(std::move(invalidTracks));
    expect(!invalidPlan.isValid(), "mismatched stereo channels must be rejected");
    expect(invalidPlan.tracks().empty(), "invalid plans must expose no render views");
    expect(invalidPlan.validationError().has_value(), "invalid plans must explain the failure");

    OwnedAudioTrack missingSamplesTrack;
    OwnedAudioClip missingSamplesClip;
    missingSamplesClip.length = 16;
    missingSamplesTrack.clips.push_back(std::move(missingSamplesClip));
    std::vector<OwnedAudioTrack> missingSamplesTracks;
    missingSamplesTracks.push_back(std::move(missingSamplesTrack));
    const MultitrackRenderPlan missingSamplesPlan(std::move(missingSamplesTracks));
    expect(!missingSamplesPlan.isValid(), "clips without sample data must be rejected");

    OwnedAudioTrack outOfRangeTrack;
    OwnedAudioClip outOfRangeClip;
    outOfRangeClip.left = { 0.1f, 0.2f, 0.3f };
    outOfRangeClip.sourceOffset = 2;
    outOfRangeClip.length = 2;
    outOfRangeTrack.clips.push_back(std::move(outOfRangeClip));
    std::vector<OwnedAudioTrack> outOfRangeTracks;
    outOfRangeTracks.push_back(std::move(outOfRangeTrack));
    const MultitrackRenderPlan outOfRangePlan(std::move(outOfRangeTracks));
    expect(!outOfRangePlan.isValid(),
           "clip source ranges extending beyond sample data must be rejected");

    OwnedAudioTrack zeroLengthTrack;
    OwnedAudioClip zeroLengthClip;
    zeroLengthClip.left = { 0.1f };
    zeroLengthClip.length = 0;
    zeroLengthTrack.clips.push_back(std::move(zeroLengthClip));
    std::vector<OwnedAudioTrack> zeroLengthTracks;
    zeroLengthTracks.push_back(std::move(zeroLengthTrack));
    const MultitrackRenderPlan zeroLengthPlan(std::move(zeroLengthTracks));
    expect(!zeroLengthPlan.isValid(), "zero-length clips must be rejected");

    OwnedAudioTrack excessiveFadeInTrack;
    OwnedAudioClip excessiveFadeInClip;
    excessiveFadeInClip.left = { 0.1f, 0.2f, 0.3f };
    excessiveFadeInClip.length = 3;
    excessiveFadeInClip.fadeInSamples = 4;
    excessiveFadeInTrack.clips.push_back(std::move(excessiveFadeInClip));
    std::vector<OwnedAudioTrack> excessiveFadeInTracks;
    excessiveFadeInTracks.push_back(std::move(excessiveFadeInTrack));
    const MultitrackRenderPlan excessiveFadeInPlan(std::move(excessiveFadeInTracks));
    expect(!excessiveFadeInPlan.isValid(),
           "fade-in longer than its clip must be rejected");

    OwnedAudioTrack excessiveFadeOutTrack;
    OwnedAudioClip excessiveFadeOutClip;
    excessiveFadeOutClip.left = { 0.1f, 0.2f, 0.3f };
    excessiveFadeOutClip.length = 3;
    excessiveFadeOutClip.fadeOutSamples = 4;
    excessiveFadeOutTrack.clips.push_back(std::move(excessiveFadeOutClip));
    std::vector<OwnedAudioTrack> excessiveFadeOutTracks;
    excessiveFadeOutTracks.push_back(std::move(excessiveFadeOutTrack));
    const MultitrackRenderPlan excessiveFadeOutPlan(std::move(excessiveFadeOutTracks));
    expect(!excessiveFadeOutPlan.isValid(),
           "fade-out longer than its clip must be rejected");

    OwnedAudioTrack excessiveGainTrack;
    excessiveGainTrack.gain = 4.1f;
    std::vector<OwnedAudioTrack> excessiveGainTracks;
    excessiveGainTracks.push_back(std::move(excessiveGainTrack));
    const MultitrackRenderPlan excessiveGainPlan(std::move(excessiveGainTracks));
    expect(!excessiveGainPlan.isValid(), "track gain above the supported range must be rejected");

    std::cout << "All MultitrackRenderPlan tests passed.\n";
    return EXIT_SUCCESS;
}
