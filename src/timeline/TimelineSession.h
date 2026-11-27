#pragma once

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

namespace kadris::timeline
{
using TrackId = std::uint64_t;
using ClipId = std::uint64_t;

// Timeline positions and lengths are measured in audio samples, not pixels or
// wall-clock time. This keeps editing deterministic at the project's sample rate.
struct AudioClip
{
    ClipId id { 0 };
    std::uint64_t startSample { 0 };
    std::uint64_t sourceOffsetSamples { 0 };
    std::uint64_t lengthSamples { 0 };
    double gain { 1.0 };
};

struct AudioTrack
{
    TrackId id { 0 };
    std::string name { "Audio Track" };
    bool muted { false };
    bool solo { false };
    std::vector<AudioClip> clips;
};

struct TimelineSession
{
    double sampleRate { 48000.0 };
    double tempoBpm { 120.0 };
    std::vector<AudioTrack> tracks;

    [[nodiscard]] std::optional<std::string> validate() const
    {
        if (!std::isfinite(sampleRate) || sampleRate < 8000.0 || sampleRate > 384000.0)
            return "Project sample rate must be between 8,000 and 384,000 Hz.";

        if (!std::isfinite(tempoBpm) || tempoBpm < 20.0 || tempoBpm > 400.0)
            return "Project tempo must be between 20 and 400 BPM.";

        std::unordered_set<TrackId> trackIds;
        std::unordered_set<ClipId> clipIds;

        for (const auto& track : tracks)
        {
            if (track.id == 0 || !trackIds.insert(track.id).second)
                return "Track IDs must be non-zero and unique.";

            if (track.name.empty())
                return "Track names cannot be empty.";

            for (const auto& clip : track.clips)
            {
                if (clip.id == 0 || !clipIds.insert(clip.id).second)
                    return "Clip IDs must be non-zero and unique.";

                if (clip.lengthSamples == 0)
                    return "Audio clips must have a positive length.";

                if (!std::isfinite(clip.gain) || clip.gain < 0.0 || clip.gain > 4.0)
                    return "Clip gain must be between 0 and 4.";
            }
        }

        return std::nullopt;
    }

    [[nodiscard]] std::uint64_t durationSamples() const noexcept
    {
        std::uint64_t duration = 0;
        for (const auto& track : tracks)
            for (const auto& clip : track.clips)
            {
                // Saturate rather than wrap if malformed data overflows the range.
                if (clip.lengthSamples > UINT64_MAX - clip.startSample)
                    return UINT64_MAX;
                const auto clipEnd = clip.startSample + clip.lengthSamples;
                if (clipEnd > duration)
                    duration = clipEnd;
            }
        return duration;
    }
};
} // namespace kadris::timeline
