#include <juce_audio_utils/juce_audio_utils.h>
#include "../audio/MultitrackBlockRenderer.h"
#include "../audio/MultitrackRenderPlan.h"
#include "../timeline/WaveformPeaks.h"

#include <algorithm>
#include <atomic>
#include <array>
#include <cmath>
#include <functional>
#include <limits>
#include <utility>
#include <span>
#include <vector>

namespace kadris
{

class ArrangementView final : public juce::Component
{
public:
    struct TrackDisplay
    {
        juce::String name;
        std::vector<kadris::timeline::WaveformPeak> peaks;
        std::uint64_t lengthSamples { 0 };
        std::uint64_t timelineStart { 0 };
        std::uint64_t sourceOffset { 0 };
        std::uint64_t sourceLength { 0 };
    };

    void setTracks(std::vector<TrackDisplay> newTracks, std::uint64_t duration,
                   double rate)
    {
        tracks = std::move(newTracks);
        durationSamples = duration;
        sampleRate = rate;
        selectedTrack = tracks.empty() ? -1 : std::clamp(selectedTrack, 0,
            static_cast<int>(tracks.size()) - 1);
        dragTrack = -1;
        repaint();
    }

    std::function<void(std::size_t, std::uint64_t)> onClipMoved;
    std::function<void(std::size_t, std::uint64_t, std::uint64_t, std::uint64_t)> onClipTrimmed;

    void paint(juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds();
        g.fillAll(juce::Colour::fromRGB(27, 28, 36));
        constexpr int headerWidth = 172;
        constexpr int rulerHeight = 30;
        constexpr int laneHeight = 58;
        auto timeline = bounds.withTrimmedLeft(headerWidth).withTrimmedTop(rulerHeight);

        g.setColour(juce::Colour::fromRGB(39, 40, 51));
        g.fillRect(0, 0, bounds.getWidth(), rulerHeight);
        g.fillRect(0, rulerHeight, headerWidth, bounds.getHeight() - rulerHeight);
        g.setColour(juce::Colour::fromRGB(80, 82, 98));
        g.drawLine(static_cast<float>(headerWidth), 0.0f,
                   static_cast<float>(headerWidth), static_cast<float>(bounds.getHeight()), 1.0f);

        const auto seconds = sampleRate > 0.0
            ? static_cast<double>(durationSamples) / sampleRate : 0.0;
        const auto visibleWidth = std::max(1, timeline.getWidth());
        const auto tickCount = std::max(1, static_cast<int>(std::ceil(seconds / 5.0)));
        for (int tick = 0; tick <= tickCount; ++tick)
        {
            const auto time = static_cast<double>(tick) * 5.0;
            const auto x = headerWidth + static_cast<int>(
                seconds > 0.0 ? time / seconds * visibleWidth : 0.0);
            if (x > bounds.getRight())
                break;
            g.setColour(juce::Colour::fromRGB(62, 64, 78));
            g.drawVerticalLine(x, static_cast<float>(rulerHeight),
                               static_cast<float>(bounds.getBottom()));
            g.setColour(juce::Colour::fromRGB(190, 191, 205));
            g.setFont(11.0f);
            g.drawText(juce::String(static_cast<int>(time)) + "s",
                       x + 4, 5, 38, 18, juce::Justification::centredLeft);
        }

        for (std::size_t index = 0; index < tracks.size(); ++index)
        {
            const auto y = rulerHeight + static_cast<int>(index) * laneHeight;
            if (y >= bounds.getBottom())
                break;
            const auto selected = static_cast<int>(index) == selectedTrack;
            g.setColour(selected ? juce::Colour::fromRGB(48, 43, 67)
                                 : juce::Colour::fromRGB(32, 33, 42));
            g.fillRect(0, y, bounds.getWidth(), laneHeight - 1);
            g.setColour(juce::Colour::fromRGB(190, 191, 205));
            g.setFont(13.0f);
            g.drawText(tracks[index].name, 12, y + 5, headerWidth - 22, 20,
                       juce::Justification::centredLeft);

            const auto clipWidth = durationSamples > 0
                ? std::max(1, static_cast<int>(static_cast<double>(tracks[index].lengthSamples)
                    / static_cast<double>(durationSamples) * visibleWidth))
                : 1;
            const auto clipX = headerWidth + static_cast<int>(
                durationSamples > 0 ? static_cast<double>(tracks[index].timelineStart)
                    / static_cast<double>(durationSamples) * visibleWidth : 0.0);
            auto clip = juce::Rectangle<int>(clipX, y + 25,
                std::max(0, std::min(clipWidth, bounds.getRight() - clipX - 2)), 27);
            g.setColour(juce::Colour::fromRGB(69, 49, 112));
            g.fillRoundedRectangle(clip.toFloat(), 4.0f);
            g.setColour(juce::Colour::fromRGB(177, 145, 255));
            const auto& peaks = tracks[index].peaks;
            if (!peaks.empty() && clip.getWidth() > 0)
            {
                const auto centre = static_cast<float>(clip.getCentreY());
                const auto amplitude = static_cast<float>(clip.getHeight()) * 0.46f;
                for (int px = 0; px < clip.getWidth(); ++px)
                {
                    const auto sourceLength = std::max<std::uint64_t>(1, tracks[index].sourceLength);
                    const auto firstPeak = static_cast<std::size_t>(
                        static_cast<double>(tracks[index].sourceOffset) / sourceLength * peaks.size());
                    const auto lastPeak = std::min(peaks.size(), static_cast<std::size_t>(
                        static_cast<double>(tracks[index].sourceOffset + tracks[index].lengthSamples)
                            / sourceLength * peaks.size()));
                    const auto visiblePeakCount = std::max<std::size_t>(1, lastPeak > firstPeak
                        ? lastPeak - firstPeak : 1);
                    const auto peakIndex = std::min(peaks.size() - 1, firstPeak
                        + static_cast<std::size_t>(px) * visiblePeakCount
                            / static_cast<std::size_t>(clip.getWidth()));
                    const auto& peak = peaks[peakIndex];
                    g.drawVerticalLine(clip.getX() + px,
                        centre - peak.maximum * amplitude,
                        centre - peak.minimum * amplitude);
                }
            }
        }

        if (tracks.empty())
        {
            g.setColour(juce::Colour::fromRGB(150, 153, 166));
            g.setFont(14.0f);
            g.drawText("Import an audio file to create your first arrangement track.",
                       headerWidth + 18, rulerHeight + 20,
                       std::max(0, bounds.getWidth() - headerWidth - 36), 28,
                       juce::Justification::centredLeft);
        }
    }

    void mouseDown(const juce::MouseEvent& event) override
    {
        constexpr int headerWidth = 172;
        constexpr int rulerHeight = 30;
        constexpr int laneHeight = 58;
        if (event.y < rulerHeight)
            return;
        const auto index = (event.y - rulerHeight) / laneHeight;
        if (index < 0 || index >= static_cast<int>(tracks.size()))
            return;

        selectedTrack = index;
        dragTrack = index;
        dragOriginX = event.x;
        auto& track = tracks[static_cast<std::size_t>(index)];
        dragOriginalStart = track.timelineStart;
        dragPreviewStart = dragOriginalStart;
        dragOriginalLength = track.lengthSamples;
        dragPreviewLength = dragOriginalLength;
        dragOriginalOffset = track.sourceOffset;
        dragPreviewOffset = dragOriginalOffset;
        const auto timelineWidth = std::max(1, getWidth() - headerWidth);
        samplesPerPixel = durationSamples > 0
            ? static_cast<double>(durationSamples) / timelineWidth : 0.0;
        const auto clipX = headerWidth + static_cast<int>(
            durationSamples > 0 ? static_cast<double>(track.timelineStart)
                / static_cast<double>(durationSamples) * timelineWidth : 0.0);
        const auto clipWidth = durationSamples > 0
            ? static_cast<int>(static_cast<double>(track.lengthSamples)
                / static_cast<double>(durationSamples) * timelineWidth) : 1;
        trimmingLeft = event.x >= clipX && event.x <= clipX + 8;
        trimmingRight = event.x <= clipX + clipWidth
            && event.x >= clipX + clipWidth - 8;
        draggingClip = event.x >= headerWidth && !trimmingLeft && !trimmingRight;
        repaint();
    }

    void mouseDrag(const juce::MouseEvent& event) override
    {
        if (dragTrack < 0 || samplesPerPixel <= 0.0)
            return;
        const auto deltaPixels = event.x - dragOriginX;
        const auto delta = static_cast<std::uint64_t>(
            std::abs(static_cast<double>(deltaPixels)) * samplesPerPixel);
        if (trimmingRight)
            dragPreviewLength = deltaPixels < 0
                ? std::max<std::uint64_t>(1, dragOriginalLength > delta
                    ? dragOriginalLength - delta : 1) : dragOriginalLength;
        else if (trimmingLeft && deltaPixels > 0)
        {
            const auto trim = std::min(delta, dragOriginalLength - 1);
            dragPreviewOffset = dragOriginalOffset + trim;
            dragPreviewStart = dragOriginalStart + trim;
            dragPreviewLength = dragOriginalLength - trim;
        }
        else if (draggingClip)
        {
            const auto signedDelta = static_cast<std::int64_t>(
                static_cast<double>(deltaPixels) * samplesPerPixel);
            if (signedDelta < 0)
                dragPreviewStart = static_cast<std::uint64_t>(-signedDelta) > dragOriginalStart
                    ? 0 : dragOriginalStart - static_cast<std::uint64_t>(-signedDelta);
            else
                dragPreviewStart = dragOriginalStart + static_cast<std::uint64_t>(signedDelta);
        }
        auto& track = tracks[static_cast<std::size_t>(dragTrack)];
        track.timelineStart = dragPreviewStart;
        track.lengthSamples = dragPreviewLength;
        track.sourceOffset = dragPreviewOffset;
        repaint();
    }

    void mouseUp(const juce::MouseEvent&) override
    {
        if (dragTrack >= 0)
        {
            const auto index = static_cast<std::size_t>(dragTrack);
            if ((trimmingLeft || trimmingRight)
                && (dragPreviewLength != dragOriginalLength
                    || dragPreviewOffset != dragOriginalOffset
                    || dragPreviewStart != dragOriginalStart) && onClipTrimmed)
                onClipTrimmed(index, dragPreviewOffset, dragPreviewLength, dragPreviewStart);
            else if (draggingClip && dragPreviewStart != dragOriginalStart && onClipMoved)
                onClipMoved(index, dragPreviewStart);
        }
        draggingClip = false;
        trimmingLeft = false;
        trimmingRight = false;
        dragTrack = -1;
    }

private:
    std::vector<TrackDisplay> tracks;
    std::uint64_t durationSamples { 0 };
    double sampleRate { 48000.0 };
    int selectedTrack { -1 };
    int dragTrack { -1 };
    int dragOriginX { 0 };
    std::uint64_t dragOriginalStart { 0 };
    std::uint64_t dragPreviewStart { 0 };
    std::uint64_t dragOriginalLength { 0 };
    std::uint64_t dragPreviewLength { 0 };
    std::uint64_t dragOriginalOffset { 0 };
    std::uint64_t dragPreviewOffset { 0 };
    double samplesPerPixel { 0.0 };
    bool draggingClip { false };
    bool trimmingLeft { false };
    bool trimmingRight { false };
};

class MainComponent final : public juce::AudioAppComponent
{
public:
    MainComponent()
    {
        formatManager.registerBasicFormats();

        openButton.setButtonText("Import audio track");
        playButton.setButtonText("Play tracks");
        pauseButton.setButtonText("Pause");
        stopButton.setButtonText("Stop");
        statusLabel.setText("No audio file loaded", juce::dontSendNotification);
        statusLabel.setColour(juce::Label::textColourId, juce::Colour::fromRGB(205, 207, 220));

        addAndMakeVisible(openButton);
        addAndMakeVisible(playButton);
        addAndMakeVisible(pauseButton);
        addAndMakeVisible(stopButton);
        addAndMakeVisible(statusLabel);
        addAndMakeVisible(arrangementView);
        arrangementView.onClipMoved = [this](std::size_t trackIndex, std::uint64_t newStart)
        {
            moveAudioClip(trackIndex, newStart);
        };
        arrangementView.onClipTrimmed = [this](std::size_t trackIndex,
            std::uint64_t offset, std::uint64_t length, std::uint64_t start)
        {
            trimAudioClip(trackIndex, offset, length, start);
        };

        openButton.onClick = [this] { openAudioFile(); };
        playButton.onClick = [this] {
            if (renderPlan != nullptr && renderPlan->isValid() && renderPlan->trackCount() > 0)
                multitrackPlaying.store(true, std::memory_order_release);
            else if (transportSource.getTotalLength() > 0.0)
                transportSource.start();
        };
        pauseButton.onClick = [this] {
            multitrackPlaying.store(false, std::memory_order_release);
            transportSource.stop();
        };
        stopButton.onClick = [this] {
            multitrackPlaying.store(false, std::memory_order_release);
            transportSource.stop();
            transportSource.setPosition(0.0);
            multitrackRenderer.reset();
        };

        setAudioChannels(0, 2);
        deviceSelector = std::make_unique<juce::AudioDeviceSelectorComponent>(
            deviceManager, 0, 0, 1, 2, false, false, true, false);
        addAndMakeVisible(*deviceSelector);
        setSize(1100, 700);
    }

    ~MainComponent() override
    {
        transportSource.stop();
        transportSource.setSource(nullptr);
        readerSource.reset();
        shutdownAudio();
    }

    void prepareToPlay(int samplesPerBlockExpected, double sampleRate) override
    {
        transportSource.prepareToPlay(samplesPerBlockExpected, sampleRate);
    }

    void getNextAudioBlock(const juce::AudioSourceChannelInfo& bufferToFill) override
    {
        transportSource.getNextAudioBlock(bufferToFill);

        if (bufferToFill.buffer == nullptr || bufferToFill.numSamples <= 0)
            return;

        auto& buffer = *bufferToFill.buffer;
        if (buffer.getNumChannels() < 2
            || !multitrackPlaying.load(std::memory_order_acquire)
            || renderPlan == nullptr)
            return;

        auto* outputLeft = buffer.getWritePointer(0, bufferToFill.startSample);
        auto* outputRight = buffer.getWritePointer(1, bufferToFill.startSample);
        constexpr auto scratchCapacity = std::size_t { 8192 };
        std::size_t rendered = 0;
        const auto totalSamples = static_cast<std::size_t>(bufferToFill.numSamples);

        while (rendered < totalSamples)
        {
            const auto chunkSize = std::min(scratchCapacity, totalSamples - rendered);
            multitrackRenderer.renderNext(
                renderPlan->tracks(),
                { std::span<float>(scratchLeft.data(), chunkSize),
                  std::span<float>(scratchRight.data(), chunkSize) });

            for (std::size_t sample = 0; sample < chunkSize; ++sample)
            {
                outputLeft[rendered + sample] = std::clamp(
                    outputLeft[rendered + sample] + scratchLeft[sample], -1.0f, 1.0f);
                outputRight[rendered + sample] = std::clamp(
                    outputRight[rendered + sample] + scratchRight[sample], -1.0f, 1.0f);
            }
            rendered += chunkSize;
        }
    }

    void releaseResources() override
    {
        transportSource.releaseResources();
    }

    void paint(juce::Graphics& graphics) override
    {
        graphics.fillAll(juce::Colour::fromRGB(22, 23, 29));
        auto area = getLocalBounds().reduced(32);

        graphics.setColour(juce::Colour::fromRGB(153, 111, 255));
        graphics.setFont(juce::FontOptions(30.0f, juce::Font::bold));
        graphics.drawText("KadrisStudio Music Pro", area.removeFromTop(52),
                          juce::Justification::centredLeft);

        graphics.setColour(juce::Colour::fromRGB(225, 226, 235));
        graphics.setFont(juce::FontOptions(15.0f));
        graphics.drawText("Professional music production starts here.",
                          area.removeFromTop(28), juce::Justification::centredLeft);

        graphics.setColour(juce::Colour::fromRGB(150, 153, 166));
        graphics.setFont(juce::FontOptions(13.0f));
        graphics.drawText("Foundation build 0.9.0 | Waveform arrangement view",
                          area.removeFromTop(24), juce::Justification::centredLeft);


    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(32);
        area.removeFromTop(112);

        auto transportArea = area.removeFromTop(42);
        openButton.setBounds(transportArea.removeFromLeft(150));
        transportArea.removeFromLeft(12);
        playButton.setBounds(transportArea.removeFromLeft(76));
        transportArea.removeFromLeft(8);
        pauseButton.setBounds(transportArea.removeFromLeft(76));
        transportArea.removeFromLeft(8);
        stopButton.setBounds(transportArea.removeFromLeft(76));

        statusLabel.setBounds(area.removeFromTop(28));
        area.removeFromTop(6);
        deviceSelector->setBounds(area.removeFromBottom(174));
        area.removeFromBottom(8);
        arrangementView.setBounds(area);
    }

private:
    void openAudioFile()
    {
        chooser = std::make_unique<juce::FileChooser>(
            "Import audio as a new track", juce::File{}, "*.wav;*.aif;*.aiff;*.flac;*.ogg");
        auto safeThis = juce::Component::SafePointer<MainComponent>(this);
        chooser->launchAsync(juce::FileBrowserComponent::openMode
                             | juce::FileBrowserComponent::canSelectFiles,
            [safeThis](const juce::FileChooser& fileChooser)
            {
                if (safeThis != nullptr)
                    safeThis->loadAudioFile(fileChooser.getResult());
            });
    }

    void loadAudioFile(const juce::File& file)
    {
        if (!file.existsAsFile())
            return;

        std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
        if (reader == nullptr)
        {
            statusLabel.setText("Could not read the selected audio file",
                                juce::dontSendNotification);
            return;
        }

        const auto device = deviceManager.getCurrentAudioDevice();
        const auto deviceRate = device != nullptr ? device->getCurrentSampleRate() : 0.0;
        if (deviceRate <= 0.0 || std::abs(reader->sampleRate - deviceRate) > 0.5)
        {
            statusLabel.setText("Import requires the file sample rate to match the active device rate",
                                juce::dontSendNotification);
            return;
        }

        constexpr std::uint64_t maximumImportBytes = 256ull * 1024ull * 1024ull;
        std::uint64_t existingBytes = 0;
        for (const auto& existingTrack : sourceTracks)
            for (const auto& existingClip : existingTrack.clips)
                existingBytes += static_cast<std::uint64_t>(
                    existingClip.left.size() + existingClip.right.size()) * sizeof(float);

        const auto channelCount = std::clamp(static_cast<int>(reader->numChannels), 1, 2);
        const auto frameCount = static_cast<std::uint64_t>(reader->lengthInSamples);
        const auto bytesPerFrame = static_cast<std::uint64_t>(channelCount * sizeof(float));
        if (frameCount == 0 || existingBytes > maximumImportBytes
            || frameCount > (maximumImportBytes - existingBytes) / bytesPerFrame
            || frameCount > static_cast<std::uint64_t>(std::numeric_limits<int>::max()))
        {
            statusLabel.setText("Audio file is empty or the project exceeds the 256 MiB decoded-media limit",
                                juce::dontSendNotification);
            return;
        }

        juce::AudioBuffer<float> decoded(channelCount, static_cast<int>(frameCount));
        if (!reader->read(&decoded, 0, static_cast<int>(frameCount), 0, true, channelCount > 1))
        {
            statusLabel.setText("Could not decode the selected audio file",
                                juce::dontSendNotification);
            return;
        }

        kadris::audio::OwnedAudioClip clip;
        clip.left.assign(decoded.getReadPointer(0),
                         decoded.getReadPointer(0) + static_cast<int>(frameCount));
        if (channelCount > 1)
            clip.right.assign(decoded.getReadPointer(1),
                              decoded.getReadPointer(1) + static_cast<int>(frameCount));
        clip.length = frameCount;

        kadris::audio::OwnedAudioTrack track;
        track.clips.push_back(std::move(clip));
        sourceTracks.push_back(std::move(track));
        trackNames.push_back(file.getFileNameWithoutExtension());

        auto candidate = std::make_unique<kadris::audio::MultitrackRenderPlan>(sourceTracks);
        if (!candidate->isValid())
        {
            sourceTracks.pop_back();
            trackNames.pop_back();
            statusLabel.setText("Import rejected: " + juce::String(candidate->validationError()->c_str()),
                                juce::dontSendNotification);
            return;
        }

        // Quiesce the device callback before replacing plan storage. This safe
        // initial implementation restarts audio I/O on import.
        multitrackPlaying.store(false, std::memory_order_release);
        transportSource.stop();
        transportSource.setSource(nullptr);
        readerSource.reset();
        shutdownAudio();
        renderPlan = std::move(candidate);
        multitrackRenderer.reset();
        setAudioChannels(0, 2);

        std::vector<ArrangementView::TrackDisplay> displayTracks;
        displayTracks.reserve(sourceTracks.size());
        std::uint64_t arrangementDuration = 0;
        for (std::size_t index = 0; index < sourceTracks.size(); ++index)
        {
            const auto& sourceClip = sourceTracks[index].clips.front();
            ArrangementView::TrackDisplay display;
            display.name = trackNames[index];
            display.lengthSamples = sourceClip.length;
            display.timelineStart = sourceClip.timelineStart;
            display.sourceOffset = sourceClip.sourceOffset;
            display.sourceLength = sourceClip.left.size();
            display.peaks = kadris::timeline::calculateWaveformPeaks(
                sourceClip.left, 1200);
            arrangementDuration = std::max(arrangementDuration,
                sourceClip.timelineStart + sourceClip.length);
            displayTracks.push_back(std::move(display));
        }
        arrangementView.setTracks(std::move(displayTracks), arrangementDuration, reader->sampleRate);

        statusLabel.setText("Track " + juce::String(sourceTracks.size()) + ": "
                            + file.getFileName() + "  |  "
                            + juce::String(reader->sampleRate, 0) + " Hz",
                            juce::dontSendNotification);
    }

    void trimAudioClip(std::size_t trackIndex, std::uint64_t newOffset,
                       std::uint64_t newLength, std::uint64_t newStart)
    {
        if (trackIndex >= sourceTracks.size() || sourceTracks[trackIndex].clips.empty())
            return;
        auto& clip = sourceTracks[trackIndex].clips.front();
        if (newLength == 0 || newOffset > clip.left.size()
            || newLength > clip.left.size() - newOffset)
            return;

        clip.sourceOffset = newOffset;
        clip.length = newLength;
        clip.timelineStart = newStart;
        auto candidate = std::make_unique<kadris::audio::MultitrackRenderPlan>(sourceTracks);
        if (!candidate->isValid())
        {
            statusLabel.setText("Clip trim rejected: " + juce::String(candidate->validationError()->c_str()),
                                juce::dontSendNotification);
            return;
        }

        multitrackPlaying.store(false, std::memory_order_release);
        shutdownAudio();
        renderPlan = std::move(candidate);
        multitrackRenderer.reset();
        setAudioChannels(0, 2);

        std::vector<ArrangementView::TrackDisplay> displayTracks;
        displayTracks.reserve(sourceTracks.size());
        std::uint64_t arrangementDuration = 0;
        const auto* device = deviceManager.getCurrentAudioDevice();
        const auto rate = device != nullptr ? device->getCurrentSampleRate() : 48000.0;
        for (std::size_t index = 0; index < sourceTracks.size(); ++index)
        {
            const auto& source = sourceTracks[index].clips.front();
            ArrangementView::TrackDisplay display;
            display.name = trackNames[index];
            display.lengthSamples = source.length;
            display.timelineStart = source.timelineStart;
            display.sourceOffset = source.sourceOffset;
            display.sourceLength = source.left.size();
            display.peaks = kadris::timeline::calculateWaveformPeaks(source.left, 1200);
            const auto end = source.timelineStart > std::numeric_limits<std::uint64_t>::max() - source.length
                ? std::numeric_limits<std::uint64_t>::max() : source.timelineStart + source.length;
            arrangementDuration = std::max(arrangementDuration, end);
            displayTracks.push_back(std::move(display));
        }
        arrangementView.setTracks(std::move(displayTracks), arrangementDuration, rate);
        statusLabel.setText("Trimmed track " + juce::String(trackIndex + 1),
                            juce::dontSendNotification);
    }

    void moveAudioClip(std::size_t trackIndex, std::uint64_t newStart)
    {
        if (trackIndex >= sourceTracks.size() || sourceTracks[trackIndex].clips.empty())
            return;

        sourceTracks[trackIndex].clips.front().timelineStart = newStart;
        auto candidate = std::make_unique<kadris::audio::MultitrackRenderPlan>(sourceTracks);
        if (!candidate->isValid())
        {
            statusLabel.setText("Clip move rejected: " + juce::String(candidate->validationError()->c_str()),
                                juce::dontSendNotification);
            return;
        }

        multitrackPlaying.store(false, std::memory_order_release);
        shutdownAudio();
        renderPlan = std::move(candidate);
        multitrackRenderer.reset();
        setAudioChannels(0, 2);

        std::vector<ArrangementView::TrackDisplay> displayTracks;
        displayTracks.reserve(sourceTracks.size());
        std::uint64_t arrangementDuration = 0;
        const auto rate = deviceManager.getCurrentAudioDevice() != nullptr
            ? deviceManager.getCurrentAudioDevice()->getCurrentSampleRate() : 48000.0;
        for (std::size_t index = 0; index < sourceTracks.size(); ++index)
        {
            const auto& clip = sourceTracks[index].clips.front();
            ArrangementView::TrackDisplay display;
            display.name = trackNames[index];
            display.lengthSamples = clip.length;
            display.timelineStart = clip.timelineStart;
            display.sourceOffset = clip.sourceOffset;
            display.sourceLength = clip.left.size();
            display.peaks = kadris::timeline::calculateWaveformPeaks(clip.left, 1200);
            const auto end = clip.timelineStart > std::numeric_limits<std::uint64_t>::max() - clip.length
                ? std::numeric_limits<std::uint64_t>::max() : clip.timelineStart + clip.length;
            arrangementDuration = std::max(arrangementDuration, end);
            displayTracks.push_back(std::move(display));
        }
        arrangementView.setTracks(std::move(displayTracks), arrangementDuration, rate);
        statusLabel.setText("Clip moved on track " + juce::String(trackIndex + 1),
                            juce::dontSendNotification);
    }

    // Media and immutable plans are built on the UI thread. The audio device
    // is shut down before replacing the plan, so callback readers are quiescent.
    std::vector<kadris::audio::OwnedAudioTrack> sourceTracks;
    std::vector<juce::String> trackNames;
    ArrangementView arrangementView;
    std::unique_ptr<kadris::audio::MultitrackRenderPlan> renderPlan;
    std::atomic<bool> multitrackPlaying { false };
    std::array<float, 8192> scratchLeft {};
    std::array<float, 8192> scratchRight {};
    kadris::audio::MultitrackBlockRenderer multitrackRenderer;

    juce::AudioFormatManager formatManager;
    std::unique_ptr<juce::AudioFormatReaderSource> readerSource;
    juce::AudioTransportSource transportSource;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TextButton openButton, playButton, pauseButton, stopButton;
    juce::Label statusLabel;
    std::unique_ptr<juce::AudioDeviceSelectorComponent> deviceSelector;
};

class Application final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "KadrisStudio Music Pro"; }
    const juce::String getApplicationVersion() override { return "0.9.0"; }
    bool moreThanOneInstanceAllowed() override { return true; }

    void initialise(const juce::String&) override
    {
        mainWindow = std::make_unique<MainWindow>(getApplicationName());
    }

    void shutdown() override { mainWindow.reset(); }
    void systemRequestedQuit() override { quit(); }
    void anotherInstanceStarted(const juce::String&) override {}

private:
    class MainWindow final : public juce::DocumentWindow
    {
    public:
        explicit MainWindow(const juce::String& name)
            : juce::DocumentWindow(name, juce::Colour::fromRGB(22, 23, 29),
                                   juce::DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar(true);
            setContentOwned(new MainComponent(), true);
            centreWithSize(getWidth(), getHeight());
            setResizable(true, true);
            setVisible(true);
        }

        void closeButtonPressed() override
        {
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }
    };

    std::unique_ptr<MainWindow> mainWindow;
};
} // namespace kadris

START_JUCE_APPLICATION(kadris::Application)
