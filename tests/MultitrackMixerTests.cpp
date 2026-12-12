#include "audio/MultitrackMixer.h"

#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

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

bool near(float actual, float expected)
{
    return std::abs(actual - expected) < 0.0001f;
}
}

int main()
{
    using namespace kadris::audio;

    const std::array<float, 6> mono { 0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.6f };
    const ClipAudioView clip { mono.data(), nullptr, mono.size(), 2, 1, 4, 1.0f };
    const TrackAudioView track { std::span<const ClipAudioView>(&clip, 1), 1.0f, false, false };
    std::array<float, 6> left {};
    std::array<float, 6> right {};

    MultitrackMixer::render(0, std::span<const TrackAudioView>(&track, 1), { left, right });
    expect(near(left[0], 0.0f) && near(left[1], 0.0f), "clip must be silent before its timeline start");
    expect(near(left[2], 0.2f) && near(left[3], 0.3f), "source offset must be applied at clip start");
    expect(near(left[5], 0.5f), "clip must stop at its declared length");
    expect(near(right[3], left[3]), "mono source must be copied to both output channels");

    std::array<float, 6> longerLeft { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
    std::array<float, 4> shorterRight { 1.0f, 1.0f, 1.0f, 1.0f };
    MultitrackMixer::render(0, std::span<const TrackAudioView> {},
                            { longerLeft, shorterRight });
    expect(near(longerLeft[0], 0.0f) && near(longerLeft[5], 0.0f)
           && near(shorterRight[0], 0.0f) && near(shorterRight[3], 0.0f),
           "render must clear complete output spans when channel lengths differ");

    const std::array<float, 4> a { 0.2f, 0.2f, 0.2f, 0.2f };
    const std::array<float, 4> b { 0.3f, 0.3f, 0.3f, 0.3f };
    const ClipAudioView clipA { a.data(), nullptr, a.size(), 0, 0, 4, 1.0f };
    const ClipAudioView clipB { b.data(), nullptr, b.size(), 0, 0, 4, 1.0f };
    const TrackAudioView trackA { std::span<const ClipAudioView>(&clipA, 1), 1.0f, false, false };
    const TrackAudioView trackB { std::span<const ClipAudioView>(&clipB, 1), 0.5f, false, false };
    const std::array<TrackAudioView, 2> twoTracks { trackA, trackB };
    MultitrackMixer::render(0, twoTracks, { left, right });
    expect(near(left[0], 0.35f), "overlapping tracks must sum with track gain");

    auto mutedTrack = trackA;
    mutedTrack.muted = true;
    const std::array<TrackAudioView, 2> mutedMix { mutedTrack, trackB };
    MultitrackMixer::render(0, mutedMix, { left, right });
    expect(near(left[0], 0.15f), "muted tracks must contribute no samples");

    auto soloTrack = trackB;
    soloTrack.solo = true;
    const std::array<TrackAudioView, 2> soloMix { trackA, soloTrack };
    MultitrackMixer::render(0, soloMix, { left, right });
    expect(near(left[0], 0.15f), "solo must exclude non-solo tracks");

    auto mutedSolo = soloTrack;
    mutedSolo.muted = true;
    const std::array<TrackAudioView, 2> mutedSoloMix { trackA, mutedSolo };
    MultitrackMixer::render(0, mutedSoloMix, { left, right });
    expect(near(left[0], 0.2f), "muted solo track must not silence other audible tracks");

    const std::array<float, 2> hot { 0.9f, -0.9f };
    const ClipAudioView hotClip { hot.data(), nullptr, hot.size(), 0, 0, 2, 2.0f };
    const TrackAudioView hotTrack { std::span<const ClipAudioView>(&hotClip, 1), 1.0f, false, false };
    MultitrackMixer::render(0, std::span<const TrackAudioView>(&hotTrack, 1), { left, right });
    expect(near(left[0], 1.0f) && near(left[1], -1.0f), "output must be clamped to the supported range");

    const std::array<float, 2> stereoL { 0.25f, 0.5f };
    const std::array<float, 2> stereoR { -0.25f, -0.5f };
    const ClipAudioView stereoClip { stereoL.data(), stereoR.data(), 2, 0, 0, 2, 1.0f };
    const TrackAudioView stereoTrack { std::span<const ClipAudioView>(&stereoClip, 1), 1.0f, false, false };
    MultitrackMixer::render(0, std::span<const TrackAudioView>(&stereoTrack, 1), { left, right });
    expect(near(left[0], 0.25f) && near(right[0], -0.25f), "stereo source channels must remain separate");

    auto leftRoutedTrack = trackA;
    leftRoutedTrack.outputRouting = TrackOutputRouting::leftMaster;
    MultitrackMixer::render(0, std::span<const TrackAudioView>(&leftRoutedTrack, 1), { left, right });
    expect(near(left[0], 0.2f) && near(right[0], 0.0f),
           "left output routing must send audio only to the left master channel");

    auto rightRoutedTrack = trackA;
    rightRoutedTrack.outputRouting = TrackOutputRouting::rightMaster;
    MultitrackMixer::render(0, std::span<const TrackAudioView>(&rightRoutedTrack, 1), { left, right });
    expect(near(left[0], 0.0f) && near(right[0], 0.2f),
           "right output routing must send audio only to the right master channel");

    const std::array<float, 4> fadeSource { 0.8f, 0.8f, 0.8f, 0.8f };
    const ClipAudioView fadedClip {
        fadeSource.data(), nullptr, fadeSource.size(), 0, 0, 4, 1.0f, 2, 2
    };
    const TrackAudioView fadedTrack {
        std::span<const ClipAudioView>(&fadedClip, 1), 1.0f, false, false
    };
    MultitrackMixer::render(0, std::span<const TrackAudioView>(&fadedTrack, 1), { left, right });
    expect(near(left[0], 0.0f) && near(left[1], 0.4f),
           "clip fade-in must ramp from silence to full level");
    expect(near(left[2], 0.8f) && near(left[3], 0.0f),
           "clip fade-out must ramp to silence at the final sample");

    auto silentSoloTrack = trackB;
    silentSoloTrack.solo = true;
    silentSoloTrack.gain = 0.0f;
    const std::array<TrackAudioView, 2> silentSoloMix { trackA, silentSoloTrack };
    MultitrackMixer::render(0, silentSoloMix, { left, right });
    expect(near(left[0], 0.2f),
           "a zero-gain solo track must not suppress otherwise audible tracks");

    auto emptySoloTrack = trackA;
    emptySoloTrack.solo = true;
    emptySoloTrack.clips = {};
    const std::array<TrackAudioView, 2> emptySoloMix { trackA, emptySoloTrack };
    MultitrackMixer::render(0, emptySoloMix, { left, right });
    expect(near(left[0], 0.2f),
           "a solo track without clips must not suppress otherwise audible tracks");

    const std::array<float, 2> panSource { 0.5f, 0.5f };
    const ClipAudioView panClip { panSource.data(), nullptr, panSource.size(), 0, 0, 2, 1.0f };
    auto centerPan = TrackAudioView { std::span<const ClipAudioView>(&panClip, 1), 1.0f, false, false };
    MultitrackMixer::render(0, std::span<const TrackAudioView>(&centerPan, 1), { left, right });
    expect(near(left[0], 0.5f) && near(right[0], 0.5f),
           "center pan must preserve equal channel levels");

    auto hardLeftPan = centerPan;
    hardLeftPan.pan = -1.0f;
    MultitrackMixer::render(0, std::span<const TrackAudioView>(&hardLeftPan, 1), { left, right });
    expect(near(left[0], 0.5f) && near(right[0], 0.0f),
           "hard-left pan must silence the right channel");

    auto hardRightPan = centerPan;
    hardRightPan.pan = 1.0f;
    MultitrackMixer::render(0, std::span<const TrackAudioView>(&hardRightPan, 1), { left, right });
    expect(near(left[0], 0.0f) && near(right[0], 0.5f),
           "hard-right pan must silence the left channel");

    MultitrackMixer::render(0, std::span<const TrackAudioView>(&centerPan, 1),
                            { left, right }, 0.25f);
    expect(near(left[0], 0.125f) && near(right[0], 0.125f),
           "master gain must scale both output channels");

    auto invalidPan = centerPan;
    invalidPan.pan = 2.0f;
    MultitrackMixer::render(0, std::span<const TrackAudioView>(&invalidPan, 1), { left, right });
    expect(near(left[0], 0.0f) && near(right[0], 0.0f),
           "out-of-range pan must be rejected without leaking audio");

    auto invalidTrackGain = centerPan;
    invalidTrackGain.gain = 4.1f;
    MultitrackMixer::render(0, std::span<const TrackAudioView>(&invalidTrackGain, 1), { left, right });
    expect(near(left[0], 0.0f) && near(right[0], 0.0f),
           "track gain above the supported range must be rejected");

    auto invalidClipGain = panClip;
    invalidClipGain.gain = 4.1f;
    auto invalidClipGainTrack = centerPan;
    invalidClipGainTrack.clips = std::span<const ClipAudioView>(&invalidClipGain, 1);
    MultitrackMixer::render(0, std::span<const TrackAudioView>(&invalidClipGainTrack, 1), { left, right });
    expect(near(left[0], 0.0f) && near(right[0], 0.0f),
           "clip gain above the supported range must be rejected");

    auto invalidFade = panClip;
    invalidFade.fadeInSamples = invalidFade.length + 1;
    auto invalidFadeTrack = centerPan;
    invalidFadeTrack.clips = std::span<const ClipAudioView>(&invalidFade, 1);
    MultitrackMixer::render(0, std::span<const TrackAudioView>(&invalidFadeTrack, 1), { left, right });
    expect(near(left[0], 0.0f) && near(right[0], 0.0f),
           "fade lengths beyond the clip must be rejected by the mixer");

    auto invalidRouting = centerPan;
    invalidRouting.outputRouting = static_cast<TrackOutputRouting>(255);
    MultitrackMixer::render(0, std::span<const TrackAudioView>(&invalidRouting, 1), { left, right });
    expect(near(left[0], 0.0f) && near(right[0], 0.0f),
           "unsupported output routing must not leak audio");

    MultitrackMixer::render(0, std::span<const TrackAudioView>(&centerPan, 1),
                            { left, right }, 8.0f);
    expect(near(left[0], 1.0f) && near(right[0], 1.0f),
           "master gain above the supported range must be safely limited to four");

    MultitrackMixer::render(0, std::span<const TrackAudioView>(&centerPan, 1),
                            { left, right }, -1.0f);
    expect(near(left[0], 0.0f) && near(right[0], 0.0f),
           "negative master gain must produce silence");

    MultitrackMixer::render(0, std::span<const TrackAudioView>(&centerPan, 1),
                            { left, right }, std::nanf(""));
    expect(near(left[0], 0.0f) && near(right[0], 0.0f),
           "non-finite master gain must produce silence");

    TrackPeakMeterBank meterBank;
    meterBank.publish(0, 0.75f, 0.5f);
    meterBank.clear(0);
    expect(near(meterBank.readAndResetLeft(0), 0.0f)
           && near(meterBank.readAndResetRight(0), 0.0f),
           "clearing an inactive track must remove stale peak values");

    meterBank.publish(0, 0.8f, 0.6f);
    auto mutedMeterTrack = centerPan;
    mutedMeterTrack.muted = true;
    MultitrackMixer::render(0, std::span<const TrackAudioView>(&mutedMeterTrack, 1),
                            { left, right }, 1.0f, &meterBank);
    expect(near(meterBank.readAndResetLeft(0), 0.0f)
           && near(meterBank.readAndResetRight(0), 0.0f),
           "muting a track must clear its previous peak meter values");

    meterBank.publish(0, 0.9f, 0.7f);
    meterBank.publish(1, 0.6f, 0.4f);
    meterBank.clear(1);
    MultitrackMixer::render(0, soloMix, { left, right }, 1.0f, &meterBank);
    expect(near(meterBank.readAndResetLeft(0), 0.0f)
           && near(meterBank.readAndResetRight(0), 0.0f),
           "a non-solo track excluded by solo mode must clear stale peak values");
    expect(near(meterBank.readAndResetLeft(1), 0.15f)
           && near(meterBank.readAndResetRight(1), 0.15f),
           "the active solo track must publish its current peak values");

    meterBank.publish(2, 1.5f, -2.0f);
    expect(near(meterBank.readAndResetLeft(2), 1.0f)
           && near(meterBank.readAndResetRight(2), 1.0f),
           "peak meter values must remain clamped to the normalized range");
    meterBank.publish(2, std::nanf(""), std::numeric_limits<float>::infinity());
    expect(near(meterBank.readAndResetLeft(2), 0.0f)
           && near(meterBank.readAndResetRight(2), 0.0f),
           "non-finite meter input must not create a peak");

    expect(near(meterBank.readAndResetLeft(TrackPeakMeterBank::capacity), 0.0f)
           && near(meterBank.readAndResetRight(TrackPeakMeterBank::capacity), 0.0f),
           "out-of-range meter reads must safely return silence");

    std::cout << "All MultitrackMixer tests passed.\n";
    return EXIT_SUCCESS;
}
