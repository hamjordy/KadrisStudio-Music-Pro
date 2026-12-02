#include "audio/MultitrackMixer.h"
#include "audio/TrackPeakMeterBank.h"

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
}

int main()
{
    using kadris::audio::TrackPeakMeterBank;
    using kadris::audio::ClipAudioView;
    using kadris::audio::TrackAudioView;
    using kadris::audio::MultitrackMixer;
    TrackPeakMeterBank meters;

    expect(meters.readAndResetLeft(0) == 0.0f, "meters start at silence");
    meters.publish(0, 0.25f, -0.5f);
    meters.publish(0, -0.75f, 0.1f);
    expect(std::abs(meters.readAndResetLeft(0) - 0.75f) < 0.0001f,
           "left channel retains the maximum absolute peak");
    expect(std::abs(meters.readAndResetRight(0) - 0.5f) < 0.0001f,
           "right channel retains the maximum absolute peak");
    expect(meters.readAndResetLeft(0) == 0.0f, "reading resets the peak");

    meters.publish(1, 2.0f, std::numeric_limits<float>::quiet_NaN());
    expect(meters.readAndResetLeft(1) == 1.0f, "peaks clamp to full scale");
    expect(meters.readAndResetRight(1) == 0.0f, "non-finite peaks are ignored");

    meters.publish(TrackPeakMeterBank::capacity, 1.0f, 1.0f);
    expect(meters.readAndResetLeft(TrackPeakMeterBank::capacity) == 0.0f,
           "out-of-range track indices are ignored");

    meters.publish(2, 0.6f, 0.4f);
    meters.reset();
    expect(meters.readAndResetLeft(2) == 0.0f
           && meters.readAndResetRight(2) == 0.0f,
           "reset clears every track meter");

    std::array<float, 4> clipA { 0.2f, 0.4f, 0.3f, 0.1f };
    std::array<float, 4> clipB { 0.1f, 0.2f, 0.1f, 0.1f };
    const ClipAudioView clipsA[] { { clipA.data(), nullptr, clipA.size(), 0, 0, clipA.size(), 1.0f } };
    const ClipAudioView clipsB[] { { clipB.data(), nullptr, clipB.size(), 0, 0, clipB.size(), 1.0f } };
    const TrackAudioView tracks[] {
        { clipsA, 1.0f, false, false, 0.0f },
        { clipsB, 2.0f, false, false, 0.0f }
    };
    std::array<float, 4> outputLeft {};
    std::array<float, 4> outputRight {};
    TrackPeakMeterBank mixMeters;
    MultitrackMixer::render(0, tracks, { outputLeft, outputRight }, 1.0f, &mixMeters);
    expect(std::abs(mixMeters.readAndResetLeft(0) - 0.4f) < 0.0001f,
           "mixer publishes the first track's post-fader peak");
    expect(std::abs(mixMeters.readAndResetLeft(1) - 0.4f) < 0.0001f,
           "mixer publishes the second track's post-fader peak");
    expect(std::abs(outputLeft[0] - 0.4f) < 0.0001f,
           "track meter calculation does not change the summed output");

    std::cout << "All TrackPeakMeterBank tests passed.\n";
    return EXIT_SUCCESS;
}
