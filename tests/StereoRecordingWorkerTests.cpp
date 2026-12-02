#include "audio/StereoRecordingWorker.h"

#include <array>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>

namespace
{
std::uint32_t readU32(std::ifstream& file)
{
    unsigned char b[4] {};
    file.read(reinterpret_cast<char*>(b), 4);
    return static_cast<std::uint32_t>(b[0])
        | (static_cast<std::uint32_t>(b[1]) << 8u)
        | (static_cast<std::uint32_t>(b[2]) << 16u)
        | (static_cast<std::uint32_t>(b[3]) << 24u);
}
}

int main()
{
    using kadris::audio::StereoRecordingWorker;
    const std::string path = "stereo_recording_worker_test.wav";
    StereoRecordingWorker worker;
    if (!worker.start(path, 48000))
    {
        std::cerr << "worker failed to start\n";
        return 1;
    }

    std::array<float, 512> left {};
    std::array<float, 512> right {};
    left.fill(0.25f);
    right.fill(-0.25f);
    constexpr int blocks = 20;
    for (int i = 0; i < blocks; ++i)
    {
        if (!worker.push(left.data(), right.data(), left.size()))
        {
            std::cerr << "unexpected FIFO overflow\n";
            worker.stop();
            std::remove(path.c_str());
            return 1;
        }
    }

    worker.stop();
    if (worker.hasFailed() || worker.isRecording() || worker.droppedFrames() != 0)
    {
        std::cerr << "worker reported an error or dropped frames\n";
        std::remove(path.c_str());
        return 1;
    }

    std::ifstream file(path, std::ios::binary);
    char riff[4] {};
    file.read(riff, 4);
    const auto riffSize = readU32(file);
    char wave[4] {};
    file.read(wave, 4);
    file.seekg(40, std::ios::beg);
    const auto dataSize = readU32(file);
    const auto expectedData = static_cast<std::uint32_t>(blocks * left.size() * 4);

    // Verify actual interleaved PCM payload, not just a plausible WAV header.
    file.seekg(44, std::ios::beg);
    std::int16_t firstLeft = 0;
    std::int16_t firstRight = 0;
    file.read(reinterpret_cast<char*>(&firstLeft), sizeof(firstLeft));
    file.read(reinterpret_cast<char*>(&firstRight), sizeof(firstRight));
    const bool valid = file && std::string(riff, 4) == "RIFF"
        && std::string(wave, 4) == "WAVE"
        && dataSize == expectedData && riffSize == 36u + expectedData
        && firstLeft == 8192 && firstRight == -8192;
    file.close();
    std::remove(path.c_str());

    if (!valid)
    {
        std::cerr << "recorded WAV header or payload size is incorrect\n";
        return 1;
    }
    std::cout << "Stereo recording worker tests passed\n";
    return 0;
}
