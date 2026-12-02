#include "audio/ArmedTrackInputBus.h"

#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
void expect(bool condition, const char* message)
{
    if (!condition)
    {
        std::cerr << "FAILED: " << message << '\\n';
        std::exit(EXIT_FAILURE);
    }
}
}

int main()
{
    using namespace kadris::audio;
    const std::array<float, 2> in1 { 0.1f, 0.2f };
    const std::array<float, 2> in2 { 0.3f, 0.4f };
    const std::array<float, 2> in3 { 0.5f, 0.6f };
    const std::array<const float*, 3> inputs { in1.data(), in2.data(), in3.data() };
    const std::array<bool, 4> armed { false, true, true, false };
    const std::array<std::size_t, 4> assignments { 0, 2, 0, 1 };
    std::array<const float*, 4> bus {};
    std::array<std::size_t, 4> destinations {};

    auto count = buildArmedTrackInputBus(armed.data(), assignments.data(),
        armed.size(), inputs.data(), inputs.size(), bus, destinations);
    expect(count == 2, "only armed tracks must enter the recording bus");
    expect(bus[0] == in3.data() && bus[1] == in1.data(),
           "recording inputs must follow armed track order");
    expect(destinations[0] == 1 && destinations[1] == 2,
           "bus channels must retain their destination track indices");

    const std::array<std::size_t, 4> duplicate { 0, 2, 2, 1 };
    expect(buildArmedTrackInputBus(armed.data(), duplicate.data(), armed.size(),
        inputs.data(), inputs.size(), bus, destinations) == 0,
        "two armed tracks cannot claim the same hardware input");

    const std::array<std::size_t, 4> unavailable { 0, 4, 0, 1 };
    expect(buildArmedTrackInputBus(armed.data(), unavailable.data(), armed.size(),
        inputs.data(), inputs.size(), bus, destinations) == 0,
        "unavailable input assignment must reject the complete bus");

    expect(bus[0] == nullptr && bus[1] == nullptr
        && destinations[0] == std::numeric_limits<std::size_t>::max(),
        "a rejected mapping must clear all partially built bus entries");

    const std::array<bool, 4> noneArmed { false, false, false, false };
    expect(buildArmedTrackInputBus(noneArmed.data(), assignments.data(), armed.size(),
        inputs.data(), inputs.size(), bus, destinations) == 0,
        "no armed tracks must produce an empty recording bus");
    expect(bus[0] == nullptr && destinations[0] == std::numeric_limits<std::size_t>::max(),
        "an empty bus must clear previous destinations");

    const std::array<bool, 3> allArmed { true, true, true };
    const std::array<std::size_t, 3> allAssignments { 0, 1, 2 };
    std::array<const float*, 2> smallBus {};
    std::array<std::size_t, 2> smallDestinations {};
    expect(buildArmedTrackInputBus(allArmed.data(), allAssignments.data(),
        allArmed.size(), inputs.data(), inputs.size(), smallBus, smallDestinations) == 0,
        "track count beyond bus capacity must reject the complete mapping");
    expect(smallBus[0] == nullptr && smallBus[1] == nullptr
        && smallDestinations[0] == std::numeric_limits<std::size_t>::max()
        && smallDestinations[1] == std::numeric_limits<std::size_t>::max(),
        "capacity failure must not leave a partial recording bus");

    std::cout << "All ArmedTrackInputBus tests passed.\\n";
    return EXIT_SUCCESS;
}
