#include "audio/MultiChannelRecordingWorker.h"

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
bool expect(bool value, const char* message)
{
    if (!value) std::cerr << "FAILED: " << message << '\n';
    return value;
}
}
int main()
{
    using kadris::audio::MultiChannelRecordingWorker;
    const std::string path = "multichannel_recording_worker_test.wav";
    MultiChannelRecordingWorker worker;
    bool ok = expect(!worker.start(path, 48000, 0), "rejects zero channels")
        && expect(!worker.start(path, 48000, 33), "rejects more than 32 channels")
        && expect(worker.start(path, 48000, 3), "starts a three-channel recording");
    std::array<float, 128> a {}, b {}, c {};
    a.fill(0.5f); b.fill(-0.5f); c.fill(0.25f);
    const float* inputs[] { a.data(), b.data(), c.data() };
    ok = expect(worker.pushPlanar(inputs, 3, a.size()), "queues all three input channels") && ok;
    ok = expect(!worker.pushPlanar(inputs, 2, a.size()), "rejects channel-count mismatch") && ok;
    worker.stop();
    ok = expect(!worker.hasFailed() && !worker.isRecording()
        && worker.droppedFrames() == 0, "stops cleanly without dropped frames") && ok;

    std::ifstream file(path, std::ios::binary);
    char riff[4] {}, wave[4] {};
    file.read(riff, 4);
    const auto riffSize = readU32(file);
    file.read(wave, 4);
    file.seekg(22, std::ios::beg);
    unsigned char channels[2] {};
    file.read(reinterpret_cast<char*>(channels), 2);
    const auto channelCount = static_cast<unsigned>(channels[0])
        | (static_cast<unsigned>(channels[1]) << 8u);
    file.seekg(40, std::ios::beg);
    const auto dataBytes = readU32(file);
    file.seekg(44, std::ios::beg);
    std::int16_t samples[3] {};
    file.read(reinterpret_cast<char*>(samples), sizeof(samples));
    const bool valid = file && std::string(riff, 4) == "RIFF"
        && std::string(wave, 4) == "WAVE" && riffSize == 36 + 128 * 6
        && channelCount == 3 && dataBytes == 128 * 6
        && samples[0] == 16384 && samples[1] == -16384 && samples[2] == 8192;
    file.close();
    std::remove(path.c_str());
    ok = expect(valid, "writes interleaved three-channel audio to WAV") && ok;
    if (!ok) return 1;
    std::cout << "Multi-channel recording worker tests passed\n";
    return 0;
}
