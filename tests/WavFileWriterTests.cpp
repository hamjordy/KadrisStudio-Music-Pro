#include "audio/WavFileWriter.h"

#include <array>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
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
    const std::array<float, 3> left { -1.0f, 0.0f, 0.5f };
    const std::array<float, 3> right { 1.0f, -0.5f, 0.25f };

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
    expect(bytes.size() == 56, "writes a 44-byte header and 12-byte payload");
    expect(std::string(bytes.begin(), bytes.begin() + 4) == "RIFF",
           "writes RIFF signature");
    expect(std::string(bytes.begin() + 8, bytes.begin() + 12) == "WAVE",
           "writes WAVE signature");
    expect(u32(bytes, 24) == 48000, "stores sample rate");
    expect(u32(bytes, 28) == 192000, "stores stereo byte rate");
    expect(u32(bytes, 40) == 12, "updates data chunk length");
    expect(u32(bytes, 4) == 48, "updates RIFF chunk length");
    input.close();
    std::remove(path.c_str());

    std::cout << "All WavFileWriter tests passed.\n";
    return 0;
}
