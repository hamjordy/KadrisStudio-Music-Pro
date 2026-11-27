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

    std::cout << "All MultitrackRenderPlan tests passed.\n";
    return EXIT_SUCCESS;
}
