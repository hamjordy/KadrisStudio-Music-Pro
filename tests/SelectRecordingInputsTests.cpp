#include "audio/SelectRecordingInputs.h"

#include <array>
#include <cstdlib>
#include <iostream>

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
    const std::array<float, 2> a { 0.1f, 0.2f };
    const std::array<float, 2> b { 0.3f, 0.4f };
    const std::array<float, 2> c { 0.5f, 0.6f };
    const std::array<const float*, 3> available { a.data(), b.data(), c.data() };
    const std::array<std::size_t, 2> selected { 2, 0 };
    std::array<const float*, 2> routed {};

    auto count = selectRecordingInputs(available.data(), available.size(),
                                       selected.data(), selected.size(), routed);
    expect(count == 2, "selected input count must be returned");
    expect(routed[0] == c.data() && routed[1] == a.data(),
           "selected inputs must follow track assignment order");

    const std::array<std::size_t, 2> duplicate { 1, 1 };
    expect(selectRecordingInputs(available.data(), available.size(),
               duplicate.data(), duplicate.size(), routed) == 0,
           "duplicate input assignments must be rejected");

    const std::array<std::size_t, 1> outOfRange { 3 };
    expect(selectRecordingInputs(available.data(), available.size(),
               outOfRange.data(), outOfRange.size(), routed) == 0,
           "out-of-range hardware inputs must be rejected");

    expect(selectRecordingInputs(nullptr, available.size(), selected.data(),
               selected.size(), routed) == 0,
           "null available input list must be rejected");

    std::cout << "All SelectRecordingInputs tests passed.\\n";
    return EXIT_SUCCESS;
}
