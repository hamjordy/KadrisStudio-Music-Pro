#include <juce_audio_utils/juce_audio_utils.h>

namespace kadris
{
class MainComponent final : public juce::AudioAppComponent
{
public:
    MainComponent()
    {
        setAudioChannels(0, 2);
        deviceSelector = std::make_unique<juce::AudioDeviceSelectorComponent>(
            deviceManager, 0, 0, 1, 2, false, false, true, false);
        addAndMakeVisible(*deviceSelector);
        setSize(1100, 700);
    }

    ~MainComponent() override
    {
        shutdownAudio();
    }

    void prepareToPlay(int samplesPerBlockExpected, double sampleRate) override
    {
        juce::ignoreUnused(samplesPerBlockExpected, sampleRate);
    }

    void getNextAudioBlock(const juce::AudioSourceChannelInfo& bufferToFill) override
    {
        // Safe silent output while the playback graph is being developed.
        if (bufferToFill.buffer != nullptr)
            bufferToFill.clearActiveBufferRegion();
    }

    void releaseResources() override
    {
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
                          area.removeFromTop(32), juce::Justification::centredLeft);

        graphics.setColour(juce::Colour::fromRGB(150, 153, 166));
        graphics.setFont(juce::FontOptions(13.0f));
        graphics.drawText("Foundation build 0.1.0 | Audio I/O foundation",
                          area.removeFromTop(24), juce::Justification::centredLeft);

        graphics.setColour(juce::Colour::fromRGB(48, 50, 62));
        graphics.drawRoundedRectangle(area.toFloat(), 10.0f, 1.0f);
        graphics.setColour(juce::Colour::fromRGB(178, 180, 193));
        graphics.drawText("Arrangement, mixer, instruments and editing tools are under active development.",
                          area.reduced(20), juce::Justification::centred);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(32);
        area.removeFromTop(132);
        deviceSelector->setBounds(area.removeFromTop(300));
    }

private:
    std::unique_ptr<juce::AudioDeviceSelectorComponent> deviceSelector;
};

class Application final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "KadrisStudio Music Pro"; }
    const juce::String getApplicationVersion() override { return "0.1.0"; }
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
