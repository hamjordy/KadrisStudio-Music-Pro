#include "audio/AudioDeviceConfig.h"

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
    using kadris::audio::AudioDeviceConfig;

    AudioDeviceConfig defaults;
    expect(!defaults.validate().has_value(), "default configuration should be valid");

    expect(AudioDeviceConfig::isSupportedSampleRate(44100.0), "44.1 kHz should be supported");
    expect(AudioDeviceConfig::isSupportedSampleRate(192000.0), "192 kHz should be supported");
    expect(!AudioDeviceConfig::isSupportedSampleRate(12345.0), "unknown sample rate should be rejected");

    expect(AudioDeviceConfig::isSupportedBufferSize(64), "64-sample buffer should be supported");
    expect(AudioDeviceConfig::isSupportedBufferSize(4096), "4096-sample buffer should be supported");
    expect(!AudioDeviceConfig::isSupportedBufferSize(100), "unsupported buffer should be rejected");

    auto invalidRate = defaults;
    invalidRate.sampleRate = 12345.0;
    expect(invalidRate.validate().has_value(), "invalid sample rate should fail validation");

    auto invalidBuffer = defaults;
    invalidBuffer.bufferSize = 100;
    expect(invalidBuffer.validate().has_value(), "invalid buffer should fail validation");

    auto invalidChannels = defaults;
    invalidChannels.inputChannels = 65;
    expect(invalidChannels.validate().has_value(), "more than 64 channels should fail validation");

    auto noIo = defaults;
    noIo.inputChannels = 0;
    noIo.outputChannels = 0;
    expect(noIo.validate().has_value(), "configuration without I/O should fail validation");

    std::cout << "All AudioDeviceConfig tests passed.\\n";
    return EXIT_SUCCESS;
}
