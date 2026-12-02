#include "audio/MultiChannelWavFileWriter.h"

#include <array>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>

namespace
{
std::uint16_t readU16(std::ifstream& file)
{
    unsigned char b[2] {};
    file.read(reinterpret_cast<char*>(b), 2);
    return static_cast<std::uint16_t>(b[0] | (static_cast<unsigned>(b[1]) << 8u));
}
std::uint32_t readU32(std::ifstream& file)
{
    unsigned char b[4] {};
    file.read(reinterpret_cast<char*>(b), 4);
    return static_cast<std::uint32_t>(b[0])
        | (static_cast<std::uint32_t>(b[1]) << 8u)
        | (static_cast<std::uint32_t>(b[2]) << 16u)
        | (static_cast<std::uint32_t>(b[3]) << 24u);
}
bool expect(bool condition, const char* message)
{
    if (!condition) std::cerr << "FAILED: " << message << '\n';
    return condition;
}
}

int main()
{
    using kadris::audio::MultiChannelWavFileWriter;
    const std::string path = "multichannel_wav_writer_test.wav";
    MultiChannelWavFileWriter writer;
    bool ok = expect(!writer.open(path, 48000, 0), "rejects zero channels")
        && expect(!writer.open(path, 48000, 33), "rejects unsupported channel count")
        && expect(writer.open(path, 48000, 3), "opens a three-channel PCM WAV");

    std::array<float, 2> ch0 { 0.5f, -1.0f };
    std::array<float, 2> ch1 { -0.5f, 0.25f };
    std::array<float, 2> ch2 { 1.0f, 0.0f };
    const float* channels[] { ch0.data(), ch1.data(), ch2.data() };
    ok = expect(writer.writePlanar(channels, 2), "writes planar channels interleaved by frame")
        && ok;
    ok = expect(!writer.writePlanar(nullptr, 1), "rejects missing channel array")
        && ok;
    ok = expect(writer.close(), "finalizes the WAV header") && ok;

    std::ifstream file(path, std::ios::binary);
    char riff[4] {}, wave[4] {}, fmt[4] {}, data[4] {};
    file.read(riff, 4);
    const auto riffSize = readU32(file);
    file.read(wave, 4);
    file.read(fmt, 4);
    const auto fmtSize = readU32(file);
    const auto format = readU16(file);
    const auto channelCount = readU16(file);
    const auto sampleRate = readU32(file);
    const auto byteRate = readU32(file);
    const auto blockAlign = readU16(file);
    const auto bits = readU16(file);
    file.read(data, 4);
    const auto dataSize = readU32(file);
    const auto s0 = readU16(file), s1 = readU16(file), s2 = readU16(file);
    const auto s3 = readU16(file), s4 = readU16(file), s5 = readU16(file);
    const bool headerOk = file && std::string(riff, 4) == "RIFF"
        && std::string(wave, 4) == "WAVE" && std::string(fmt, 4) == "fmt "
        && std::string(data, 4) == "data" && riffSize == 48
        && fmtSize == 16 && format == 1 && channelCount == 3
        && sampleRate == 48000 && byteRate == 288000
        && blockAlign == 6 && bits == 16 && dataSize == 12;
    ok = expect(headerOk, "writes valid three-channel PCM16 format metadata") && ok;
    ok = expect(s0 == 16384 && s1 == static_cast<std::uint16_t>(-16384)
        && s2 == 32767 && s3 == 32768 && s4 == 8192 && s5 == 0,
        "preserves channel order and PCM sample values") && ok;
    file.close();
    std::remove(path.c_str());
    if (!ok) return 1;
    std::cout << "Multi-channel WAV writer tests passed\n";
    return 0;
}
