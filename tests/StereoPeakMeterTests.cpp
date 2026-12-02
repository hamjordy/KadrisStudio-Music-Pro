#include "audio/StereoPeakMeter.h"

#include <cmath>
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
    kadris::audio::StereoPeakMeter meter;
    expect(meter.readAndResetLeft() == 0.0f, "left peak starts at silence");
    expect(meter.readAndResetRight() == 0.0f, "right peak starts at silence");

    meter.publish(0.25f, -0.75f);
    meter.publish(-0.9f, 0.2f);
    expect(std::abs(meter.readAndResetLeft() - 0.9f) < 0.0001f,
           "meter retains the maximum absolute left peak until read");
    expect(std::abs(meter.readAndResetRight() - 0.75f) < 0.0001f,
           "meter retains the maximum absolute right peak until read");

    expect(meter.readAndResetLeft() == 0.0f,
           "reading the peak resets the left channel");
    meter.publish(2.0f, -2.0f);
    expect(meter.readAndResetLeft() == 1.0f
           && meter.readAndResetRight() == 1.0f,
           "peak values are clamped to the normalized meter range");

    meter.publish(NAN, INFINITY);
    expect(meter.readAndResetLeft() == 0.0f
           && meter.readAndResetRight() == 0.0f,
           "non-finite samples are ignored");

    std::cout << "All StereoPeakMeter tests passed.\n";
    return EXIT_SUCCESS;
}
