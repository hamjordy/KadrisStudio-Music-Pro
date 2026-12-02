#include "audio/CompactInputChannels.h"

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
    const std::array<const float*, 5> sparse { &a[0], nullptr, &b[0], nullptr, &c[0] };
    std::array<const float*, 3> compacted {};
    auto count = compactInputChannels(sparse.data(), sparse.size(), compacted);
    expect(count == 3, "enabled sparse inputs must be compacted");
    expect(compacted[0] == &a[0] && compacted[1] == &b[0]
           && compacted[2] == &c[0],
           "compacted input order must match hardware channel order");

    const std::array<const float*, 5> tooMany { &a[0], &b[0], &c[0], &a[1], &b[1] };
    count = compactInputChannels(tooMany.data(), tooMany.size(), compacted);
    expect(count == compacted.size(), "input compaction must respect fixed capacity");

    count = compactInputChannels<const float*>(nullptr, 5, compacted);
    expect(count == 0, "null input channel arrays must return no channels");
    expect(compacted[0] == nullptr && compacted[1] == nullptr && compacted[2] == nullptr,
           "output pointer buffer must be cleared on every call");

    std::cout << "All CompactInputChannels tests passed.\n";
    return EXIT_SUCCESS;
}
