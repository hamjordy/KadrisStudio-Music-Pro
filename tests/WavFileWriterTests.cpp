#include "audio/WavFileWriter.h"

#include <array>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <string>
#include <vector>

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

std::uint32_t u32(const std::vector<unsigned char>& bytes, std::size_t at)
{
    return static_cast<std::uint32_t>(bytes[at])
        | (static_cast<std::uint32_t>(bytes[at + 1]) << 8u)
        | (static_cast<std::uint32_t>(bytes[at + 2]) << 16u)
        | (static_cast<std::uint32_t>(bytes[at + 3]) << 24u);
}
}

int main()
{
    using kadris::audio::WavFileWriter;
    const std::string path = "kadris_wav_writer_test.wav";
    const std::array<float, 5> left {
        -1.0f, 0.0f, 0.5f, std::numeric_limits<float>::quiet_NaN(), 2.0f
    };
    const std::array<float, 5> right {
        1.0f, -0.5f, 0.25f, std::numeric_limits<float>::infinity(), -2.0f
    };

    WavFileWriter writer;
    expect(!writer.open("", 48000), "rejects an empty path");
    expect(!writer.open(path, 0), "rejects a zero sample rate");
    expect(writer.open(path, 48000), "opens a stereo WAV file");
    expect(writer.isOpen(), "reports open state");
    expect(writer.writeStereo(left.data(), right.data(), left.size()),
           "writes interleaved stereo PCM");
    expect(!writer.writeStereo(nullptr, right.data(), 1),
           "rejects a missing channel");
    expect(writer.close(), "finalizes the WAV header");
    expect(!writer.isOpen(), "reports closed state");

    std::ifstream input(path, std::ios::binary);
    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(input)),
                                     std::istreambuf_iterator<char>());
    expect(bytes.size() == 64, "writes a 44-byte header and 20-byte payload");
    expect(std::string(bytes.begin(), bytes.begin() + 4) == "RIFF",
           "writes RIFF signature");
    expect(std::string(bytes.begin() + 8, bytes.begin() + 12) == "WAVE",
           "writes WAVE signature");
    expect(u32(bytes, 24) == 48000, "stores sample rate");
    expect(u32(bytes, 28) == 192000, "stores stereo byte rate");
    expect(u32(bytes, 40) == 20, "updates data chunk length");
    expect(u32(bytes, 4) == 56, "updates RIFF chunk length");
    const auto sample = [&bytes](std::size_t offset) {
        const auto raw = static_cast<std::uint16_t>(bytes[offset])
            | (static_cast<std::uint16_t>(bytes[offset + 1]) << 8u);
        return static_cast<std::int16_t>(raw);
    };
    expect(sample(44) == -32768 && sample(46) == 32767,
           "preserves full-scale negative and positive stereo samples");
    expect(sample(56) == 0 && sample(58) == 0,
           "converts non-finite samples to silence");
    expect(sample(60) == 32767 && sample(62) == -32768,
           "clips samples outside the normalized audio range");
    input.close();
    std::remove(path.c_str());

    std::cout << "All WavFileWriter tests passed.\n";
    return 0;
}
