#include <juce_audio_utils/juce_audio_utils.h>
#include "../audio/MultitrackBlockRenderer.h"
#include "../audio/MultitrackRenderPlan.h"

#include <algorithm>
#include <atomic>
#include <array>
#include <cmath>
#include <limits>
#include <utility>
#include <span>
#include <vector>

namespace kadris
{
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
        graphics.drawText("Foundation build 0.8.0 | Multitrack audio import",
                          area.removeFromTop(24), juce::Justification::centredLeft);

        graphics.setColour(juce::Colour::fromRGB(48, 50, 62));
        graphics.drawRoundedRectangle(area.toFloat(), 10.0f, 1.0f);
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

        statusLabel.setBounds(area.removeFromTop(32));
        area.removeFromTop(8);
        deviceSelector->setBounds(area.removeFromTop(300));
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

        auto candidate = std::make_unique<kadris::audio::MultitrackRenderPlan>(sourceTracks);
        if (!candidate->isValid())
        {
            sourceTracks.pop_back();
            statusLabel.setText("Import rejected: " + juce::String(candidate->validationError()->c_str()),
                                juce::dontSendNotification);
            return;
        }

        // Quiesce the device callback before replacing plan storage. This safe
        // initial implementation restarts audio I/O on import.
        multitrackPlaying.store(false, std::memory_order_release);
        shutdownAudio();
        renderPlan = std::move(candidate);
        multitrackRenderer.reset();
        setAudioChannels(0, 2);

        statusLabel.setText("Track " + juce::String(sourceTracks.size()) + ": "
                            + file.getFileName() + "  |  "
                            + juce::String(reader->sampleRate, 0) + " Hz",
                            juce::dontSendNotification);
    }

    // Media and immutable plans are built on the UI thread. The audio device
    // is shut down before replacing the plan, so callback readers are quiescent.
    std::vector<kadris::audio::OwnedAudioTrack> sourceTracks;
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
    const juce::String getApplicationVersion() override { return "0.8.0"; }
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
