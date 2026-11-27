#include "timeline/TimelineSession.h"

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
    using namespace kadris::timeline;

    TimelineSession session;
    expect(!session.validate().has_value(), "empty session should be valid");
    expect(session.durationSamples() == 0, "empty session duration should be zero");

    AudioTrack vocals;
    vocals.id = 1;
    vocals.name = "Vocals";
    vocals.clips.push_back(AudioClip { 10, 0, 0, 48000, 1.0 });

    AudioTrack guitar;
    guitar.id = 2;
    guitar.name = "Guitar";
    guitar.clips.push_back(AudioClip { 11, 24000, 1200, 96000, 0.8 });

    session.tracks.push_back(vocals);
    session.tracks.push_back(guitar);
    expect(!session.validate().has_value(), "valid multitrack session should pass");
    expect(session.durationSamples() == 120000, "duration should include the latest clip end");

    auto duplicateTrack = session;
    duplicateTrack.tracks[1].id = duplicateTrack.tracks[0].id;
    expect(duplicateTrack.validate().has_value(), "duplicate track IDs should fail");

    auto duplicateClip = session;
    duplicateClip.tracks[1].clips[0].id = duplicateClip.tracks[0].clips[0].id;
    expect(duplicateClip.validate().has_value(), "duplicate clip IDs should fail");

    auto zeroLength = session;
    zeroLength.tracks[0].clips[0].lengthSamples = 0;
    expect(zeroLength.validate().has_value(), "zero-length clips should fail");

    auto invalidGain = session;
    invalidGain.tracks[0].clips[0].gain = 5.0;
    expect(invalidGain.validate().has_value(), "gain above supported range should fail");

    auto invalidTempo = session;
    invalidTempo.tempoBpm = 0.0;
    expect(invalidTempo.validate().has_value(), "invalid tempo should fail");

    TimelineSession overflow;
    AudioTrack edgeTrack;
    edgeTrack.id = 7;
    edgeTrack.clips.push_back(AudioClip {
        70, std::numeric_limits<std::uint64_t>::max() - 2, 0, 10, 1.0
    });
    overflow.tracks.push_back(edgeTrack);
    expect(overflow.durationSamples() == std::numeric_limits<std::uint64_t>::max(),
           "duration calculation should saturate on integer overflow");

    std::cout << "All TimelineSession tests passed.\n";
    return EXIT_SUCCESS;
}
