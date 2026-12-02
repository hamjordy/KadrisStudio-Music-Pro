#include "audio/MeterScale.h"

#include <cmath>
#include <cstdlib>
#include <iostream>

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
    using kadris::audio::amplitudeToMeterPosition;
    expect(amplitudeToMeterPosition(0.0f) == 0.0f, "silence maps to the meter floor");
    expect(amplitudeToMeterPosition(std::pow(10.0f, -3.0f)) == 0.0f,
           "-60 dBFS maps to the meter floor");
    expect(std::abs(amplitudeToMeterPosition(std::pow(10.0f, -1.5f)) - 0.5f) < 0.0001f,
           "-30 dBFS maps to the middle of the scale");
    expect(std::abs(amplitudeToMeterPosition(1.0f) - 1.0f) < 0.0001f,
           "0 dBFS maps to full scale");
    expect(amplitudeToMeterPosition(2.0f) == 1.0f,
           "over-range amplitude is clamped to full scale");
    expect(amplitudeToMeterPosition(NAN) == 0.0f,
           "non-finite amplitude is treated as silence");

    std::cout << "All MeterScale tests passed.\\n";
    return EXIT_SUCCESS;
}
