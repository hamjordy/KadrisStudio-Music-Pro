#include "audio/MultitrackBlockRenderer.h"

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

    MultitrackBlockRenderer renderer;
    std::array<float, 4> left {};
    std::array<float, 4> right {};

    renderer.renderNext({}, { left, right });
    expect(renderer.positionSamples() == 4, "renderer cursor must advance by the rendered frame count");
    for (std::size_t i = 0; i < left.size(); ++i)
        expect(left[i] == 0.0f && right[i] == 0.0f, "empty render plan must produce silence");

    renderer.renderNext({}, { std::span<float>(left.data(), 2), std::span<float>(right.data(), 2) });
    expect(renderer.positionSamples() == 6, "cursor must remain continuous across blocks");

    renderer.reset(128);
    expect(renderer.positionSamples() == 128, "reset must set the timeline position");

    std::array<float, 3> leftShort {};
    std::array<float, 2> rightShort {};
    renderer.renderNext({}, { leftShort, rightShort });
    expect(renderer.positionSamples() == 130, "renderer must use the shorter output channel length");

    renderer.reset(UINT64_MAX - 1);
    renderer.renderNext({}, { leftShort, rightShort });
    expect(renderer.positionSamples() == UINT64_MAX, "cursor must saturate instead of overflowing");

    std::cout << "All MultitrackBlockRenderer tests passed.\n";
    return EXIT_SUCCESS;
}
