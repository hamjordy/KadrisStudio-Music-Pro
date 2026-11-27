#include <juce_audio_utils/juce_audio_utils.h>

namespace kadris
{
class MainComponent final : public juce::AudioAppComponent
{
public:
    MainComponent()
    {
        formatManager.registerBasicFormats();

        openButton.setButtonText("Open audio file");
        playButton.setButtonText("Play");
        pauseButton.setButtonText("Pause");
        stopButton.setButtonText("Stop");
        statusLabel.setText("No audio file loaded", juce::dontSendNotification);
        statusLabel.setColour(juce::Label::textColourId, juce::Colour::fromRGB(205, 207, 220));

        for (auto* component : { static_cast<juce::Component*>(&openButton),
                                 &playButton, &pauseButton, &stopButton, &statusLabel })
            addAndMakeVisible(component);

        openButton.onClick = [this] { openAudioFile(); };
        playButton.onClick = [this] {
            if (transportSource.getTotalLength() > 0.0)
                transportSource.start();
        };
        pauseButton.onClick = [this] { transportSource.stop(); };
        stopButton.onClick = [this] {
            transportSource.stop();
            transportSource.setPosition(0.0);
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
        graphics.drawText("Foundation build 0.2.0 | Audio file playback",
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
            "Choose an audio file", juce::File{}, "*.wav;*.aif;*.aiff;*.flac;*.ogg");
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

        transportSource.stop();
        transportSource.setSource(nullptr);
        readerSource.reset();

        const auto sampleRate = reader->sampleRate;
        readerSource = std::make_unique<juce::AudioFormatReaderSource>(reader.release(), true);
        transportSource.setSource(readerSource.get(), 0, nullptr, sampleRate);
        transportSource.setPosition(0.0);
        statusLabel.setText(file.getFileName() + "  |  "
                            + juce::String(sampleRate, 0) + " Hz",
                            juce::dontSendNotification);
    }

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
    const juce::String getApplicationVersion() override { return "0.2.0"; }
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
