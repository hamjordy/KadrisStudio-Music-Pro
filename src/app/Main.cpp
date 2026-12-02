#include <juce_audio_utils/juce_audio_utils.h>
#include "../audio/MultitrackBlockRenderer.h"
#include "../audio/MultitrackRenderPlan.h"
#include "../audio/TakeCompRenderPlan.h"
#include "../audio/StereoPeakMeter.h"
#include "../audio/MultiChannelRecordingWorker.h"
#include "../audio/CompactInputChannels.h"
#include "../audio/SelectRecordingInputs.h"
#include "../audio/ArmedTrackInputBus.h"
#include "../audio/ArmedTrackRecordingDispatch.h"
#include "../audio/MeterScale.h"
#include "../timeline/WaveformPeaks.h"
#include "../timeline/EditHistory.h"

#include <algorithm>
#include <atomic>
#include <array>
#include <cmath>
#include <functional>
#include <iterator>
#include <limits>
#include <utility>
#include <span>
#include <unordered_set>
#include <vector>

namespace kadris
{

class ArrangementView final : public juce::Component
{
public:
    struct ClipDisplay {
        std::vector<kadris::timeline::WaveformPeak> peaks;
        std::uint64_t lengthSamples{0}, timelineStart{0}, sourceOffset{0}, sourceLength{0};
    };
    struct TrackDisplay { juce::String name; std::vector<ClipDisplay> clips; };

    void setTracks(std::vector<TrackDisplay> next, std::uint64_t duration, double rate) {
        tracks=std::move(next); durationSamples=duration; sampleRate=rate;
        trackLevels.resize(tracks.size(), { 0.0f, 0.0f });
        trackPeakHolds.resize(tracks.size(), { 0.0f, 0.0f });
        selectedTrack=tracks.empty()?-1:std::clamp(selectedTrack,0,static_cast<int>(tracks.size())-1);
        selectedClip=(selectedTrack<0 || tracks[static_cast<std::size_t>(selectedTrack)].clips.empty())
            ?-1:std::clamp(selectedClip,0,static_cast<int>(tracks[static_cast<std::size_t>(selectedTrack)].clips.size())-1);
        dragTrack=dragClip=-1; repaint();
    }
    void setTrackLevels(const std::vector<std::array<float, 2>>& levels) {
        const auto count = std::min(trackLevels.size(), levels.size());
        for (std::size_t i = 0; i < count; ++i) {
            trackLevels[i][0] = std::max(levels[i][0], trackLevels[i][0] * 0.72f);
            trackLevels[i][1] = std::max(levels[i][1], trackLevels[i][1] * 0.72f);
            for (std::size_t channel = 0; channel < 2; ++channel)
                trackPeakHolds[i][channel] = std::max(trackPeakHolds[i][channel] * 0.999f,
                                                       levels[i][channel]);
        }
        repaint();
    }
    std::function<void(int)> onTrackSelected;
    std::function<void(std::size_t,std::size_t,std::uint64_t)> onSplitClip;
    std::function<void(std::size_t,std::size_t,std::uint64_t)> onClipMoved;
    std::function<void(std::size_t,std::size_t,std::uint64_t,std::uint64_t,std::uint64_t)> onClipTrimmed;
    void requestSplit() {
        if(selectedTrack>=0 && selectedClip>=0 && onSplitClip)
            onSplitClip(static_cast<std::size_t>(selectedTrack),static_cast<std::size_t>(selectedClip),selectedSplitSample);
    }

    void paint(juce::Graphics& g) override {
        constexpr int header=172, ruler=30, lane=58;
        const auto bounds=getLocalBounds(); const auto width=std::max(1,bounds.getWidth()-header);
        g.fillAll(juce::Colour::fromRGB(27,28,36));
        g.setColour(juce::Colour::fromRGB(39,40,51)); g.fillRect(0,0,bounds.getWidth(),ruler);
        g.fillRect(0,ruler,header,bounds.getHeight()-ruler);
        g.setColour(juce::Colour::fromRGB(80,82,98)); g.drawVerticalLine(header,0.0f,static_cast<float>(bounds.getHeight()));
        const auto seconds=sampleRate>0.0?static_cast<double>(durationSamples)/sampleRate:0.0;
        const auto ticks=std::max(1,static_cast<int>(std::ceil(seconds/5.0)));
        for(int t=0;t<=ticks;++t) {
            const auto x=header+static_cast<int>(seconds>0.0?(t*5.0/seconds)*width:0.0);
            if(x>bounds.getRight()) break;
            g.setColour(juce::Colour::fromRGB(62,64,78)); g.drawVerticalLine(x,static_cast<float>(ruler),static_cast<float>(bounds.getBottom()));
            g.setColour(juce::Colour::fromRGB(190,191,205)); g.setFont(11.0f);
            g.drawText(juce::String(t*5)+"s",x+4,5,38,18,juce::Justification::centredLeft);
        }
        for(std::size_t ti=0;ti<tracks.size();++ti) {
            const auto y=ruler+static_cast<int>(ti)*lane; if(y>=bounds.getBottom()) break;
            const bool active=static_cast<int>(ti)==selectedTrack;
            g.setColour(active?juce::Colour::fromRGB(48,43,67):juce::Colour::fromRGB(32,33,42));
            g.fillRect(0,y,bounds.getWidth(),lane-1);
            g.setColour(juce::Colour::fromRGB(190,191,205)); g.setFont(13.0f);
            g.drawText(tracks[ti].name,12,y+4,header-22,19,juce::Justification::centredLeft);
            const auto meterWidth = header - 36;
            for (std::size_t channel = 0; channel < 2; ++channel) {
                const auto meterY = y + 29 + static_cast<int>(channel) * 10;
                const auto meterBounds = juce::Rectangle<int>(12, meterY, meterWidth, 6);
                g.setColour(juce::Colour::fromRGB(48,49,61));
                g.fillRoundedRectangle(meterBounds.toFloat(), 2.0f);
                const auto level = ti < trackLevels.size() ? trackLevels[ti][channel] : 0.0f;
                const auto meterPosition = kadris::audio::amplitudeToMeterPosition(level);
                const auto fillWidth = static_cast<int>(std::round(meterWidth * meterPosition));
                if (fillWidth > 0) {
                    g.setColour(level >= 0.95f ? juce::Colour::fromRGB(235,75,85)
                        : level >= 0.75f ? juce::Colour::fromRGB(232,174,75)
                        : juce::Colour::fromRGB(91,190,145));
                    g.fillRoundedRectangle(meterBounds.withWidth(fillWidth).toFloat(), 2.0f);
                }
                const auto held = ti < trackPeakHolds.size()
                    ? std::clamp(trackPeakHolds[ti][channel], 0.0f, 1.0f) : 0.0f;
                const auto holdX = meterBounds.getX()
                    + static_cast<int>(std::round(meterWidth * held));
                if (held > 0.015f) {
                    g.setColour(juce::Colour::fromRGB(238, 239, 247));
                    g.drawVerticalLine(std::min(holdX, meterBounds.getRight() - 1),
                                       static_cast<float>(meterY - 1),
                                       static_cast<float>(meterY + 7));
                }
            }
            for(std::size_t ci=0;ci<tracks[ti].clips.size();++ci) {
                const auto& c=tracks[ti].clips[ci];
                const auto x=header+static_cast<int>(durationSamples?static_cast<double>(c.timelineStart)/durationSamples*width:0.0);
                const auto w=std::max(1,static_cast<int>(durationSamples?static_cast<double>(c.lengthSamples)/durationSamples*width:1.0));
                juce::Rectangle<int> r(x,y+25,std::max(0,std::min(w,bounds.getRight()-x-2)),27);
                const bool chosen=active&&static_cast<int>(ci)==selectedClip;
                g.setColour(chosen?juce::Colour::fromRGB(91,62,148):juce::Colour::fromRGB(69,49,112));
                g.fillRoundedRectangle(r.toFloat(),4.0f);
                if(c.peaks.empty()||r.isEmpty()) continue;
                g.setColour(juce::Colour::fromRGB(177,145,255));
                const auto sourceSize=std::max<std::uint64_t>(1,c.sourceLength);
                const auto first=std::min(c.peaks.size()-1,static_cast<std::size_t>(static_cast<double>(c.sourceOffset)/sourceSize*c.peaks.size()));
                const auto endSource=c.sourceOffset+c.lengthSamples;
                const auto last=std::min(c.peaks.size(),static_cast<std::size_t>(static_cast<double>(endSource)/sourceSize*c.peaks.size()));
                const auto count=std::max<std::size_t>(1,last>first?last-first:1);
                for(int px=0;px<r.getWidth();++px) {
                    const auto pi=std::min(c.peaks.size()-1,first+static_cast<std::size_t>(px)*count/static_cast<std::size_t>(r.getWidth()));
                    const auto& p=c.peaks[pi]; const auto mid=static_cast<float>(r.getCentreY()), amp=static_cast<float>(r.getHeight())*0.46f;
                    g.drawVerticalLine(r.getX()+px,mid-p.maximum*amp,mid-p.minimum*amp);
                }
            }
        }
        if(tracks.empty()) {
            g.setColour(juce::Colour::fromRGB(150,153,166)); g.setFont(14.0f);
            g.drawText("Import an audio file to create your first arrangement track.",header+18,ruler+20,
                std::max(0,bounds.getWidth()-header-36),28,juce::Justification::centredLeft);
        }
    }

    void mouseDown(const juce::MouseEvent& e) override {
        constexpr int header=172,ruler=30,lane=58;
        if(e.y<ruler) return;
        const int ti=(e.y-ruler)/lane; if(ti<0||ti>=static_cast<int>(tracks.size())) return;
        selectedTrack=ti; selectedClip=-1; dragTrack=dragClip=-1;
        if (onTrackSelected) onTrackSelected(ti);
        if(e.x>=header) {
            auto& row=tracks[static_cast<std::size_t>(ti)]; const auto tw=std::max(1,getWidth()-header);
            for(std::size_t ci=0;ci<row.clips.size();++ci) {
                auto& c=row.clips[ci];
                const int x=header+static_cast<int>(durationSamples?static_cast<double>(c.timelineStart)/durationSamples*tw:0.0);
                const int w=std::max(1,static_cast<int>(durationSamples?static_cast<double>(c.lengthSamples)/durationSamples*tw:1.0));
                if(e.x<x||e.x>x+w||e.y<ruler+ti*lane+25||e.y>ruler+ti*lane+52) continue;
                selectedClip=static_cast<int>(ci); dragTrack=ti; dragClip=static_cast<int>(ci);
                selectedSplitSample=c.timelineStart+static_cast<std::uint64_t>(
                    static_cast<double>(std::clamp(e.x-x,0,w))/w*c.lengthSamples);
                dragOriginX=e.x; originalStart=previewStart=c.timelineStart;
                originalLength=previewLength=c.lengthSamples; originalOffset=previewOffset=c.sourceOffset;
                samplesPerPixel=durationSamples?static_cast<double>(durationSamples)/tw:0.0;
                trimLeft=e.x<=x+8; trimRight=e.x>=x+w-8; dragging=!trimLeft&&!trimRight;
                break;
            }
        }
        repaint();
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        if(dragTrack<0||dragClip<0||samplesPerPixel<=0.0) return;
        const int dx=e.x-dragOriginX;
        const auto delta=static_cast<std::uint64_t>(std::abs(static_cast<double>(dx))*samplesPerPixel);
        if(trimRight) previewLength=dx<0?std::max<std::uint64_t>(1,originalLength>delta?originalLength-delta:1):originalLength;
        else if(trimLeft&&dx>0) { const auto n=std::min(delta,originalLength-1); previewOffset=originalOffset+n; previewStart=originalStart+n; previewLength=originalLength-n; }
        else if(dragging) {
            const auto signedDelta=static_cast<std::int64_t>(static_cast<double>(dx)*samplesPerPixel);
            if(signedDelta<0) previewStart=static_cast<std::uint64_t>(-signedDelta)>originalStart?0:originalStart-static_cast<std::uint64_t>(-signedDelta);
            else if(static_cast<std::uint64_t>(signedDelta)<=std::numeric_limits<std::uint64_t>::max()-originalStart) previewStart=originalStart+static_cast<std::uint64_t>(signedDelta);
        }
        auto& c=tracks[static_cast<std::size_t>(dragTrack)].clips[static_cast<std::size_t>(dragClip)];
        c.timelineStart=previewStart;c.lengthSamples=previewLength;c.sourceOffset=previewOffset;repaint();
    }
    void mouseUp(const juce::MouseEvent&) override {
        if(dragTrack>=0&&dragClip>=0) {
            const auto ti=static_cast<std::size_t>(dragTrack),ci=static_cast<std::size_t>(dragClip);
            if((trimLeft||trimRight)&&(previewLength!=originalLength||previewOffset!=originalOffset||previewStart!=originalStart)&&onClipTrimmed)
                onClipTrimmed(ti,ci,previewOffset,previewLength,previewStart);
            else if(dragging&&previewStart!=originalStart&&onClipMoved) onClipMoved(ti,ci,previewStart);
        }
        dragging=trimLeft=trimRight=false;dragTrack=dragClip=-1;
    }
private:
    std::vector<TrackDisplay> tracks;
    std::vector<std::array<float, 2>> trackLevels;
    std::vector<std::array<float, 2>> trackPeakHolds;
    std::uint64_t durationSamples{0},selectedSplitSample{0};
    double sampleRate{48000.0},samplesPerPixel{0.0}; int selectedTrack{-1},selectedClip{-1},dragTrack{-1},dragClip{-1},dragOriginX{0};
    std::uint64_t originalStart{0},previewStart{0},originalLength{0},previewLength{0},originalOffset{0},previewOffset{0};
    bool dragging{false},trimLeft{false},trimRight{false};
};

class MasterMeterComponent final : public juce::Component
{
public:
    void setLevels(float left, float right)
    {
        leftLevel = std::clamp(left, 0.0f, 1.0f);
        rightLevel = std::clamp(right, 0.0f, 1.0f);
        leftPeak = std::max(leftPeak, leftLevel);
        rightPeak = std::max(rightPeak, rightLevel);
        repaint();
    }
    void decayPeak()
    {
        leftPeak = std::max(leftLevel, leftPeak - 0.012f);
        rightPeak = std::max(rightLevel, rightPeak - 0.012f);
        repaint();
    }
    void paint(juce::Graphics& g) override
    {
        auto area = getLocalBounds();
        g.setColour(juce::Colour::fromRGB(205, 207, 220));
        g.setFont(11.0f);
        g.drawText("MASTER", area.removeFromLeft(58), juce::Justification::centredLeft);
        area.removeFromLeft(4);
        drawChannel(g, area.removeFromTop(12), leftLevel, leftPeak, "L");
        area.removeFromTop(2);
        drawChannel(g, area.removeFromTop(12), rightLevel, rightPeak, "R");
    }
private:
    static void drawChannel(juce::Graphics& g, juce::Rectangle<int> bounds,
                            float level, float peak, const juce::String& label)
    {
        g.setColour(juce::Colour::fromRGB(130, 132, 148));
        g.drawText(label, bounds.removeFromLeft(14), juce::Justification::centred);
        auto bar = bounds.reduced(0, 2);
        g.setColour(juce::Colour::fromRGB(48, 49, 61));
        g.fillRect(bar);
        const auto meterPosition = kadris::audio::amplitudeToMeterPosition(level);
        const auto width = static_cast<int>(std::round(bar.getWidth() * meterPosition));
        if (width > 0)
        {
            g.setColour(level >= 0.95f ? juce::Colour::fromRGB(235, 75, 85)
                : level >= 0.75f ? juce::Colour::fromRGB(232, 174, 75)
                : juce::Colour::fromRGB(91, 190, 145));
            g.fillRect(bar.withWidth(width));
        }
        const auto peakX = bar.getX() + static_cast<int>(std::round(bar.getWidth()
            * kadris::audio::amplitudeToMeterPosition(peak)));
        g.setColour(juce::Colour::fromRGB(245, 245, 250));
        g.drawVerticalLine(std::clamp(peakX, bar.getX(), bar.getRight()),
                           static_cast<float>(bar.getY()), static_cast<float>(bar.getBottom()));
    }
    float leftLevel { 0.0f }, rightLevel { 0.0f };
    float leftPeak { 0.0f }, rightPeak { 0.0f };
};

class MainComponent final : public juce::AudioAppComponent,
                           public juce::AudioIODeviceCallback,
                           private juce::Timer
{
public:
    MainComponent()
    {
        formatManager.registerBasicFormats();

        openButton.setButtonText("Import audio track");
        recordButton.setButtonText("Record");
        recordButton.setColour(juce::TextButton::buttonColourId, juce::Colour::fromRGB(150, 45, 65));
        recordingInputLabel.setText("Record input", juce::dontSendNotification);
        recordingInputLabel.setColour(juce::Label::textColourId, juce::Colour::fromRGB(205, 207, 220));
        recordingInputBox.addItem("All enabled inputs", 1);
        for (int input = 1; input <= 32; ++input)
            recordingInputBox.addItem("Input " + juce::String(input), input + 1);
        recordingInputBox.setSelectedId(1, juce::dontSendNotification);
        recordingInputBox.onChange = [this]
        {
            recordingInputSelection.store(recordingInputBox.getSelectedId() - 1,
                                           std::memory_order_release);
        };
        playButton.setButtonText("Play tracks");
        pauseButton.setButtonText("Pause");
        stopButton.setButtonText("Stop");
        splitButton.setButtonText("Split clip");
        splitButton.setTooltip("Split the selected clip at the clicked position");
        undoButton.setButtonText("Undo");
        redoButton.setButtonText("Redo");
        trackGainSlider.setRange(0.0, 4.0, 0.01);
        trackGainSlider.setValue(1.0, juce::dontSendNotification);
        trackGainSlider.setTextValueSuffix("x");
        trackGainSlider.setNumDecimalPlacesToDisplay(2);
        trackGainSlider.setSliderStyle(juce::Slider::LinearHorizontal);
        trackGainSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 58, 22);
        trackPanSlider.setRange(-1.0, 1.0, 0.01);
        trackPanSlider.setValue(0.0, juce::dontSendNotification);
        trackPanSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 48, 22);
        trackPanSlider.setSliderStyle(juce::Slider::LinearHorizontal);
        trackPanSlider.setEnabled(false);
        masterGainSlider.setRange(0.0, 2.0, 0.01);
        masterGainSlider.setValue(1.0, juce::dontSendNotification);
        masterGainSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 48, 22);
        masterGainSlider.setSliderStyle(juce::Slider::LinearHorizontal);
        masterGainSlider.setTextValueSuffix("x");
        trackGainLabel.setText("Track vol", juce::dontSendNotification);
        trackGainLabel.setColour(juce::Label::textColourId, juce::Colour::fromRGB(205, 207, 220));
        muteButton.setButtonText("Mute");
        soloButton.setButtonText("Solo");
        recordArmButton.setButtonText("Arm");
        recordArmButton.setClickingTogglesState(true);
        recordingTrackInputLabel.setText("Rec input", juce::dontSendNotification);
        recordingTrackInputLabel.setColour(juce::Label::textColourId, juce::Colour::fromRGB(205, 207, 220));
        for (int input = 1; input <= 32; ++input)
            recordingTrackInputBox.addItem("Input " + juce::String(input), input);
        recordingTrackInputBox.setSelectedId(1, juce::dontSendNotification);
        trackGainSlider.setEnabled(false);
        muteButton.setEnabled(false);
        soloButton.setEnabled(false);
        recordArmButton.setEnabled(false);
        recordingTrackInputBox.setEnabled(false);
        undoButton.setEnabled(false);
        redoButton.setEnabled(false);
        statusLabel.setText("No audio file loaded", juce::dontSendNotification);
        statusLabel.setColour(juce::Label::textColourId, juce::Colour::fromRGB(205, 207, 220));

        addAndMakeVisible(openButton);
        addAndMakeVisible(recordButton);
        addAndMakeVisible(recordingInputLabel);
        addAndMakeVisible(recordingInputBox);
        recordButton.onClick = [this] { toggleRecording(); };
        addAndMakeVisible(playButton);
        addAndMakeVisible(pauseButton);
        addAndMakeVisible(stopButton);
        addAndMakeVisible(splitButton);
        addAndMakeVisible(undoButton);
        addAndMakeVisible(redoButton);
        addAndMakeVisible(trackGainLabel);
        addAndMakeVisible(trackGainSlider);
        addAndMakeVisible(trackPanSlider);
        outputRoutingLabel.setText("Output", juce::dontSendNotification);
        outputRoutingLabel.setColour(juce::Label::textColourId, juce::Colour::fromRGB(205, 207, 220));
        outputRoutingBox.addItem("Stereo", 1);
        outputRoutingBox.addItem("Left", 2);
        outputRoutingBox.addItem("Right", 3);
        outputRoutingBox.setSelectedId(1, juce::dontSendNotification);
        outputRoutingBox.setEnabled(false);
        addAndMakeVisible(outputRoutingLabel);
        addAndMakeVisible(outputRoutingBox);
        outputRoutingBox.onChange = [this] { applySelectedTrackOutputRouting(); };
        addAndMakeVisible(masterGainSlider);
        addAndMakeVisible(muteButton);
        addAndMakeVisible(soloButton);
        addAndMakeVisible(recordArmButton);
        addAndMakeVisible(recordingTrackInputLabel);
        addAndMakeVisible(recordingTrackInputBox);
        recordArmButton.onClick = [this] { applySelectedTrackRecordingArm(); };
        recordingTrackInputBox.onChange = [this] { applySelectedTrackRecordingInput(); };
        addAndMakeVisible(statusLabel);
        addAndMakeVisible(masterMeter);
        addAndMakeVisible(arrangementView);
        arrangementView.onTrackSelected = [this](int trackIndex) { selectMixerTrack(trackIndex); };
        trackGainSlider.onDragEnd = [this] { applySelectedTrackGain(); };
        trackPanSlider.onDragEnd = [this] { applySelectedTrackPan(); };
        masterGainSlider.onDragEnd = [this]
        {
            masterGain.store(static_cast<float>(masterGainSlider.getValue()), std::memory_order_release);
            statusLabel.setText("Master volume updated", juce::dontSendNotification);
        };
        muteButton.onClick = [this] { toggleSelectedTrackMute(); };
        soloButton.onClick = [this] { toggleSelectedTrackSolo(); };
        arrangementView.onClipMoved = [this](std::size_t trackIndex, std::size_t clipIndex, std::uint64_t newStart)
        { moveAudioClip(trackIndex, clipIndex, newStart); };
        arrangementView.onClipTrimmed = [this](std::size_t trackIndex, std::size_t clipIndex,
            std::uint64_t offset, std::uint64_t length, std::uint64_t start)
        { trimAudioClip(trackIndex, clipIndex, offset, length, start); };
        arrangementView.onSplitClip = [this](std::size_t trackIndex, std::size_t clipIndex, std::uint64_t splitAt)
        { splitAudioClip(trackIndex, clipIndex, splitAt); };
        splitButton.onClick = [this] { arrangementView.requestSplit(); };
        undoButton.onClick = [this] { undoEdit(); };
        redoButton.onClick = [this] { redoEdit(); };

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

        startAudioWithInput();
        deviceSelector = std::make_unique<juce::AudioDeviceSelectorComponent>(
            deviceManager, 1, 32, 1, 2, false, false, true, false);
        addAndMakeVisible(*deviceSelector);
        setSize(1100, 700);
        startTimerHz(30);
    }

    ~MainComponent() override
    {
        transportSource.stop();
        transportSource.setSource(nullptr);
        readerSource.reset();
        deviceManager.removeAudioCallback(this);
        multiChannelRecordingWorker.stop();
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
        float blockPeakLeft = 0.0f;
        float blockPeakRight = 0.0f;

        while (rendered < totalSamples)
        {
            const auto chunkSize = std::min(scratchCapacity, totalSamples - rendered);
            multitrackRenderer.renderNext(
                renderPlan->tracks(),
                { std::span<float>(scratchLeft.data(), chunkSize),
                  std::span<float>(scratchRight.data(), chunkSize) },
                masterGain.load(std::memory_order_acquire), &trackPeakMeters);

            for (std::size_t sample = 0; sample < chunkSize; ++sample)
            {
                outputLeft[rendered + sample] = std::clamp(
                    outputLeft[rendered + sample] + scratchLeft[sample], -1.0f, 1.0f);
                outputRight[rendered + sample] = std::clamp(
                    outputRight[rendered + sample] + scratchRight[sample], -1.0f, 1.0f);
                blockPeakLeft = std::max(blockPeakLeft, std::abs(outputLeft[rendered + sample]));
                blockPeakRight = std::max(blockPeakRight, std::abs(outputRight[rendered + sample]));
            }
            rendered += chunkSize;
        }
        stereoPeakMeter.publish(blockPeakLeft, blockPeakRight);
    }

    void audioDeviceIOCallbackWithContext(const float* const* inputChannelData,
        int numInputChannels, float* const* outputChannelData,
        int numOutputChannels, int numSamples,
        const juce::AudioIODeviceCallbackContext& context) override
    {
        juce::ignoreUnused(outputChannelData, numOutputChannels, context);
        if (numSamples <= 0 || numInputChannels <= 0 || inputChannelData == nullptr)
            return;

        // Compact enabled inputs using fixed stack storage; no allocation or
        // locking is performed by either recording path on the audio thread.
        std::array<const float*, kadris::audio::MultiChannelRecordingWorker::maximumChannels> activeInputs {};
        const auto activeInputCount = kadris::audio::compactInputChannels(
            inputChannelData, static_cast<std::size_t>(numInputChannels), activeInputs);
        if (activeInputCount == 0)
            return;

        if (perTrackRecordingActive.load(std::memory_order_acquire))
        {
            std::array<const float*, maximumRecordingTracks> recordingBus {};
            std::array<std::size_t, maximumRecordingTracks> destinationTracks {};
            const auto busSize = kadris::audio::buildArmedTrackInputBus(
                trackRecordingArmed.data(), trackRecordingInputAssignments.data(),
                maximumRecordingTracks, activeInputs.data(), activeInputCount,
                recordingBus, destinationTracks);
            (void) kadris::audio::dispatchArmedTrackInputs(
                recordingBus, destinationTracks, busSize, trackRecordingWorkerPointers,
                static_cast<std::size_t>(numSamples));
            return;
        }

        if (!multiChannelRecordingWorker.isRecording())
            return;

        const auto selectedInput = recordingInputSelection.load(std::memory_order_acquire);
        if (selectedInput == 0)
        {
            (void) multiChannelRecordingWorker.pushPlanar(activeInputs.data(),
                activeInputCount, static_cast<std::size_t>(numSamples));
            return;
        }

        const std::array<std::size_t, 1> selectedIndices {
            static_cast<std::size_t>(selectedInput - 1)
        };
        std::array<const float*, 1> routedInputs {};
        const auto routedCount = kadris::audio::selectRecordingInputs(
            activeInputs.data(), activeInputCount, selectedIndices.data(),
            selectedIndices.size(), routedInputs);
        if (routedCount == 1)
            (void) multiChannelRecordingWorker.pushPlanar(routedInputs.data(), routedCount,
                static_cast<std::size_t>(numSamples));
    }

    void audioDeviceAboutToStart(juce::AudioIODevice*) override {}
    void audioDeviceStopped() override {}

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
        graphics.drawText("Foundation build 0.10.0 | Multi-clip arrangement and split editing",
                          area.removeFromTop(24), juce::Justification::centredLeft);


    }

    void timerCallback() override
    {
        const auto left = stereoPeakMeter.readAndResetLeft();
        const auto right = stereoPeakMeter.readAndResetRight();
        masterMeter.setLevels(left, right);
        masterMeter.decayPeak();

        std::vector<std::array<float, 2>> levels;
        const auto trackCount = renderPlan != nullptr
            ? std::min(renderPlan->trackCount(), kadris::audio::TrackPeakMeterBank::capacity)
            : std::size_t { 0 };
        levels.reserve(trackCount);
        for (std::size_t i = 0; i < trackCount; ++i)
            levels.push_back({ trackPeakMeters.readAndResetLeft(i),
                               trackPeakMeters.readAndResetRight(i) });
        arrangementView.setTrackLevels(levels);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(32);
        area.removeFromTop(112);

        auto transportArea = area.removeFromTop(42);
        openButton.setBounds(transportArea.removeFromLeft(150));
        transportArea.removeFromLeft(8);
        recordButton.setBounds(transportArea.removeFromLeft(82));
        transportArea.removeFromLeft(8);
        recordingInputLabel.setBounds(transportArea.removeFromLeft(82));
        recordingInputBox.setBounds(transportArea.removeFromLeft(150));
        transportArea.removeFromLeft(8);
        playButton.setBounds(transportArea.removeFromLeft(76));
        transportArea.removeFromLeft(8);
        pauseButton.setBounds(transportArea.removeFromLeft(76));
        transportArea.removeFromLeft(8);
        stopButton.setBounds(transportArea.removeFromLeft(76));
        transportArea.removeFromLeft(8);
        splitButton.setBounds(transportArea.removeFromLeft(100));
        transportArea.removeFromLeft(8);
        undoButton.setBounds(transportArea.removeFromLeft(64));
        transportArea.removeFromLeft(6);
        redoButton.setBounds(transportArea.removeFromLeft(64));

        auto mixerArea = area.removeFromTop(34);
        trackGainLabel.setBounds(mixerArea.removeFromLeft(88));
        trackGainSlider.setBounds(mixerArea.removeFromLeft(190));
        trackPanSlider.setBounds(mixerArea.removeFromLeft(140));
        outputRoutingLabel.setBounds(mixerArea.removeFromLeft(52));
        outputRoutingBox.setBounds(mixerArea.removeFromLeft(92));
        masterGainSlider.setBounds(mixerArea.removeFromLeft(130));
        mixerArea.removeFromLeft(6);
        muteButton.setBounds(mixerArea.removeFromLeft(70));
        mixerArea.removeFromLeft(6);
        soloButton.setBounds(mixerArea.removeFromLeft(70));
        mixerArea.removeFromLeft(6);
        recordArmButton.setBounds(mixerArea.removeFromLeft(64));
        mixerArea.removeFromLeft(6);
        recordingTrackInputLabel.setBounds(mixerArea.removeFromLeft(62));
        recordingTrackInputBox.setBounds(mixerArea.removeFromLeft(112));
        statusLabel.setBounds(area.removeFromTop(28));
        masterMeter.setBounds(area.removeFromTop(30));
        area.removeFromTop(4);
        area.removeFromTop(6);
        deviceSelector->setBounds(area.removeFromBottom(174));
        area.removeFromBottom(8);
        arrangementView.setBounds(area);
    }

private:
    void startAudioWithInput()
    {
        juce::AudioAppComponent::setAudioChannels(2, 2);
        deviceManager.addAudioCallback(this);
    }

    void toggleRecording()
    {
        if (perTrackRecordingActive.load(std::memory_order_acquire))
        {
            // Quiesce the audio callback before stopping any per-track writer.
            deviceManager.removeAudioCallback(this);
            perTrackRecordingActive.store(false, std::memory_order_release);
            bool writeFailed = false;
            std::uint64_t droppedFrames = 0;
            std::array<std::string, maximumRecordingTracks> completedPaths {};
            for (std::size_t track = 0; track < maximumRecordingTracks; ++track)
            {
                if (trackRecordingWorkers[track] == nullptr)
                    continue;
                droppedFrames += trackRecordingWorkers[track]->droppedFrames();
                trackRecordingWorkers[track]->stop();
                writeFailed = writeFailed || trackRecordingWorkers[track]->hasFailed();
                completedPaths[track] = trackRecordingPaths[track];
                trackRecordingWorkerPointers[track] = nullptr;
                trackRecordingWorkers[track].reset();
                trackRecordingPaths[track].clear();
                trackRecordingArmed[track] = false;
                trackRecordingInputAssignments[track] = 0;
            }
            recordButton.setButtonText("Record");
            recordButton.setToggleState(false, juce::dontSendNotification);
            deviceManager.addAudioCallback(this);
            if (writeFailed)
            {
                statusLabel.setText("One or more track recordings failed to write", juce::dontSendNotification);
                return;
            }

            int attached = 0;
            for (std::size_t track = 0; track < completedPaths.size(); ++track)
                if (!completedPaths[track].empty())
                {
                    if (loadAudioFile(juce::File(completedPaths[track]),
                                      static_cast<int>(track)))
                        ++attached;
                }
            const auto notice = droppedFrames == 0
                ? juce::String("Attached recordings to ") + juce::String(attached) + " existing tracks"
                : juce::String("Saved track recordings with ")
                    + juce::String(static_cast<juce::int64>(droppedFrames))
                    + " dropped frames";
            statusLabel.setText(notice, juce::dontSendNotification);
            return;
        }

        if (multiChannelRecordingWorker.isRecording())
        {
            // Detach the producer callback before draining/joining the writer.
            // This guarantees no in-flight audio callback can enqueue after stop().
            deviceManager.removeAudioCallback(this);
            const auto droppedFrames = multiChannelRecordingWorker.droppedFrames();
            const auto recordedChannels = multiChannelRecordingWorker.channelCount();
            multiChannelRecordingWorker.stop();
            recordButton.setButtonText("Record");
            recordButton.setToggleState(false, juce::dontSendNotification);
            if (multiChannelRecordingWorker.hasFailed())
            {
                statusLabel.setText("Recording stopped with a WAV write error", juce::dontSendNotification);
                deviceManager.addAudioCallback(this);
                return;
            }
            const auto path = recordingPath;
            const auto dropNotice = droppedFrames == 0
                ? juce::String("Recording saved: ")
                    + juce::File(path).getFileName()
                : juce::String("Recording saved with ")
                    + juce::String(static_cast<juce::int64>(droppedFrames))
                    + " dropped frames (input overload)";
            juce::ignoreUnused(recordedChannels);
            statusLabel.setText(dropNotice, juce::dontSendNotification);
            loadAudioFile(juce::File(path));
            return;
        }

        auto* device = deviceManager.getCurrentAudioDevice();
        if (device == nullptr || device->getActiveInputChannels().countNumberOfSetBits() == 0
            || device->getCurrentSampleRate() <= 0.0)
        {
            statusLabel.setText("Select and enable an audio input before recording", juce::dontSendNotification);
            return;
        }
        const auto inputChannels = device->getActiveInputChannels().countNumberOfSetBits();
        if (inputChannels < 1 || inputChannels > static_cast<int>(kadris::audio::MultiChannelRecordingWorker::maximumChannels))
        {
            statusLabel.setText("Recording supports 1 to 32 enabled input channels", juce::dontSendNotification);
            return;
        }
        chooser = std::make_unique<juce::FileChooser>(
            "Save recording", juce::File::getSpecialLocation(juce::File::userMusicDirectory)
                .getChildFile("KadrisStudio Recording.wav"), "*.wav");
        auto safeThis = juce::Component::SafePointer<MainComponent>(this);
        chooser->launchAsync(juce::FileBrowserComponent::saveMode
            | juce::FileBrowserComponent::canSelectFiles
            | juce::FileBrowserComponent::warnAboutOverwriting,
            [safeThis](const juce::FileChooser& fileChooser)
            {
                if (safeThis == nullptr) return;
                auto file = fileChooser.getResult();
                if (file == juce::File{}) return;
                if (file.getFileExtension().isEmpty()) file = file.withFileExtension(".wav");
                auto* activeDevice = safeThis->deviceManager.getCurrentAudioDevice();
                if (activeDevice == nullptr) return;
                safeThis->recordingPath = file.getFullPathName().toStdString();
                const auto activeInputs = activeDevice->getActiveInputChannels().countNumberOfSetBits();
                if (activeInputs < 1 || activeInputs > static_cast<int>(kadris::audio::MultiChannelRecordingWorker::maximumChannels))
                {
                    safeThis->statusLabel.setText("Select between 1 and 32 input channels", juce::dontSendNotification);
                    return;
                }
                const auto sampleRate = static_cast<std::uint32_t>(
                    std::llround(activeDevice->getCurrentSampleRate()));

                // If tracks are armed, create one mono WAV worker per armed
                // track. All workers are started before the callback sees them.
                std::size_t armedCount = 0;
                bool invalidAssignment = false;
                for (std::size_t track = 0; track < maximumRecordingTracks; ++track)
                {
                    safeThis->trackRecordingArmed[track] = false;
                    safeThis->trackRecordingInputAssignments[track] = 0;
                    safeThis->trackRecordingWorkerPointers[track] = nullptr;
                    safeThis->trackRecordingPaths[track].clear();
                }
                if (safeThis->sourceTracks.size() > maximumRecordingTracks)
                {
                    for (std::size_t track = maximumRecordingTracks;
                         track < safeThis->sourceTracks.size(); ++track)
                        invalidAssignment = invalidAssignment
                            || safeThis->sourceTracks[track].recordingArmed;
                }
                for (std::size_t track = 0;
                     track < std::min(safeThis->sourceTracks.size(), maximumRecordingTracks);
                     ++track)
                {
                    const auto& source = safeThis->sourceTracks[track];
                    if (!source.recordingArmed)
                        continue;
                    ++armedCount;
                    safeThis->trackRecordingArmed[track] = true;
                    safeThis->trackRecordingInputAssignments[track] = source.recordingInput;
                    if (source.recordingInput >= static_cast<std::size_t>(activeInputs))
                        invalidAssignment = true;
                    for (std::size_t previous = 0; previous < track; ++previous)
                        if (safeThis->trackRecordingArmed[previous]
                            && safeThis->trackRecordingInputAssignments[previous] == source.recordingInput)
                            invalidAssignment = true;
                }

                if (armedCount != 0)
                {
                    if (invalidAssignment)
                    {
                        safeThis->statusLabel.setText(
                            "Each armed track needs a unique enabled recording input", juce::dontSendNotification);
                        return;
                    }

                    const auto baseName = file.getFileNameWithoutExtension();

                    // Pick one take number that is free for every armed track.
                    // Never overwrite an earlier take when the same base name is reused.
                    std::uint32_t takeNumber = 1;
                    for (;;)
                    {
                        bool collision = false;
                        for (std::size_t track = 0;
                             track < std::min(safeThis->sourceTracks.size(), maximumRecordingTracks);
                             ++track)
                        {
                            if (!safeThis->trackRecordingArmed[track])
                                continue;
                            const auto takeLabel = juce::String(static_cast<int>(takeNumber))
                                .paddedLeft('0', 3);
                            const auto candidate = file.getSiblingFile(
                                baseName + " - Take " + takeLabel
                                + " - Track " + juce::String(track + 1) + ".wav");
                            if (candidate.existsAsFile())
                            {
                                collision = true;
                                break;
                            }
                        }
                        if (!collision)
                            break;
                        if (takeNumber == std::numeric_limits<std::uint32_t>::max())
                        {
                            safeThis->statusLabel.setText("No free recording take number remains",
                                juce::dontSendNotification);
                            return;
                        }
                        ++takeNumber;
                    }

                    bool allStarted = true;
                    for (std::size_t track = 0;
                         track < std::min(safeThis->sourceTracks.size(), maximumRecordingTracks);
                         ++track)
                    {
                        if (!safeThis->trackRecordingArmed[track])
                            continue;
                        const auto takeLabel = juce::String(static_cast<int>(takeNumber))
                            .paddedLeft('0', 3);
                        const auto trackFile = file.getSiblingFile(
                            baseName + " - Take " + takeLabel
                            + " - Track " + juce::String(track + 1) + ".wav");
                        auto worker = std::make_unique<kadris::audio::MultiChannelRecordingWorker>();
                        if (!worker->start(trackFile.getFullPathName().toStdString(), sampleRate, 1))
                        {
                            allStarted = false;
                            break;
                        }
                        safeThis->trackRecordingPaths[track] = trackFile.getFullPathName().toStdString();
                        safeThis->trackRecordingWorkerPointers[track] = worker.get();
                        safeThis->trackRecordingWorkers[track] = std::move(worker);
                    }

                    if (!allStarted)
                    {
                        for (std::size_t track = 0; track < maximumRecordingTracks; ++track)
                        {
                            if (safeThis->trackRecordingWorkers[track] != nullptr)
                            {
                                safeThis->trackRecordingWorkers[track]->stop();
                                safeThis->trackRecordingWorkers[track].reset();
                            }
                            safeThis->trackRecordingWorkerPointers[track] = nullptr;
                            safeThis->trackRecordingPaths[track].clear();
                            safeThis->trackRecordingArmed[track] = false;
                        }
                        safeThis->statusLabel.setText("Could not start every armed track recorder", juce::dontSendNotification);
                        return;
                    }

                    safeThis->perTrackRecordingActive.store(true, std::memory_order_release);
                    safeThis->recordButton.setButtonText("Stop recording");
                    safeThis->recordButton.setToggleState(true, juce::dontSendNotification);
                    safeThis->statusLabel.setText(
                        "Recording " + juce::String(static_cast<int>(armedCount))
                            + " armed tracks to separate WAV files...", juce::dontSendNotification);
                    return;
                }

                const auto selectedInput = safeThis->recordingInputSelection.load(std::memory_order_acquire);
                const auto recordingChannels = selectedInput == 0 ? activeInputs : 1;
                if (selectedInput > activeInputs)
                {
                    safeThis->statusLabel.setText("The selected input is not enabled on this device", juce::dontSendNotification);
                    return;
                }
                if (safeThis->multiChannelRecordingWorker.start(safeThis->recordingPath,
                    sampleRate, static_cast<std::size_t>(recordingChannels)))
                {
                    safeThis->recordButton.setButtonText("Stop recording");
                    safeThis->recordButton.setToggleState(true, juce::dontSendNotification);
                    safeThis->statusLabel.setText("Recording audio input to WAV...", juce::dontSendNotification);
                }
                else safeThis->statusLabel.setText("Could not start WAV recording", juce::dontSendNotification);
            });
    }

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

    bool loadAudioFile(const juce::File& file, int targetTrackIndex = -1)
    {
        if (!file.existsAsFile())
            return false;

        std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
        if (reader == nullptr)
        {
            statusLabel.setText("Could not read the selected audio file",
                                juce::dontSendNotification);
            return false;
        }

        const auto device = deviceManager.getCurrentAudioDevice();
        const auto deviceRate = device != nullptr ? device->getCurrentSampleRate() : 0.0;
        if (deviceRate <= 0.0 || std::abs(reader->sampleRate - deviceRate) > 0.5)
        {
            statusLabel.setText("Import requires the file sample rate to match the active device rate",
                                juce::dontSendNotification);
            return false;
        }

        constexpr std::uint64_t maximumImportBytes = 256ull * 1024ull * 1024ull;
        std::uint64_t existingBytes = 0;
        std::unordered_set<const kadris::audio::SharedAudioSource*> countedSources;
        for (const auto& existingTrack : sourceTracks)
            for (const auto& existingClip : existingTrack.clips)
            {
                if (existingClip.sharedSource != nullptr)
                {
                    if (!countedSources.insert(existingClip.sharedSource.get()).second)
                        continue; // Split regions share one decoded source buffer.
                }
                existingBytes += static_cast<std::uint64_t>(
                    existingClip.leftSamples().size() + existingClip.rightSamples().size()) * sizeof(float);
            }

        const auto channelCount = static_cast<int>(reader->numChannels);
        const auto frameCount = static_cast<std::uint64_t>(reader->lengthInSamples);
        if (channelCount < 1 || channelCount > 32)
        {
            statusLabel.setText("Import supports audio files with 1 to 32 channels",
                                juce::dontSendNotification);
            return false;
        }
        const auto bytesPerFrame = static_cast<std::uint64_t>(channelCount) * sizeof(float);
        if (frameCount == 0 || existingBytes > maximumImportBytes
            || frameCount > (maximumImportBytes - existingBytes) / bytesPerFrame
            || frameCount > static_cast<std::uint64_t>(std::numeric_limits<int>::max()))
        {
            statusLabel.setText("Audio file is empty or the project exceeds the 256 MiB decoded-media limit",
                                juce::dontSendNotification);
            return false;
        }

        std::vector<kadris::audio::OwnedAudioTrack> importedTracks;
        std::vector<juce::String> importedNames;
        if (channelCount <= 2)
        {
            juce::AudioBuffer<float> decoded(channelCount, static_cast<int>(frameCount));
            if (!reader->read(&decoded, 0, static_cast<int>(frameCount), 0, true, channelCount > 1))
            {
                statusLabel.setText("Could not decode the selected audio file",
                                    juce::dontSendNotification);
                return false;
            }

            auto audioSource = std::make_shared<kadris::audio::SharedAudioSource>();
            audioSource->left.assign(decoded.getReadPointer(0),
                                     decoded.getReadPointer(0) + static_cast<int>(frameCount));
            if (channelCount > 1)
                audioSource->right.assign(decoded.getReadPointer(1),
                                          decoded.getReadPointer(1) + static_cast<int>(frameCount));

            kadris::audio::OwnedAudioClip clip;
            clip.sharedSource = std::move(audioSource);
            clip.length = frameCount;
            kadris::audio::OwnedAudioTrack track;
            track.clips.push_back(std::move(clip));
            importedTracks.push_back(std::move(track));
            importedNames.push_back(file.getFileNameWithoutExtension());
        }
        else
        {
            // AudioFormatReader exposes each source channel through readSamples().
            // Read one channel at a time to keep peak decode memory bounded.
            std::vector<int*> destinations(static_cast<std::size_t>(channelCount), nullptr);
            std::vector<int> rawSamples(static_cast<std::size_t>(frameCount));
            for (int channel = 0; channel < channelCount; ++channel)
            {
                std::fill(destinations.begin(), destinations.end(), nullptr);
                destinations[static_cast<std::size_t>(channel)] = rawSamples.data();
                if (!reader->readSamples(destinations.data(), channelCount, 0, 0,
                                         static_cast<int>(frameCount)))
                {
                    statusLabel.setText("Could not decode channel " + juce::String(channel + 1),
                                        juce::dontSendNotification);
                    return false;
                }

                auto audioSource = std::make_shared<kadris::audio::SharedAudioSource>();
                audioSource->left.resize(static_cast<std::size_t>(frameCount));
                constexpr double intToFloatScale = 1.0 / 2147483648.0;
                for (std::size_t sample = 0; sample < rawSamples.size(); ++sample)
                    audioSource->left[sample] = static_cast<float>(
                        static_cast<double>(rawSamples[sample]) * intToFloatScale);

                kadris::audio::OwnedAudioClip clip;
                clip.sharedSource = std::move(audioSource);
                clip.length = frameCount;
                kadris::audio::OwnedAudioTrack track;
                track.clips.push_back(std::move(clip));
                importedTracks.push_back(std::move(track));
                importedNames.push_back(file.getFileNameWithoutExtension()
                    + " - Ch " + juce::String(channel + 1));
            }
        }

        const auto importedTrackCount = importedNames.size();
        auto nextTracks = sourceTracks;
        auto nextNames = trackNames;
        if (targetTrackIndex >= 0)
        {
            // Per-track recording produces one mono file. Attach its clip to
            // the armed destination track at that track's current end.
            if (importedTracks.size() != 1
                || static_cast<std::size_t>(targetTrackIndex) >= nextTracks.size()
                || importedTracks.front().clips.size() != 1)
            {
                statusLabel.setText("Recorded audio could not be attached to its original track",
                                    juce::dontSendNotification);
                return false;
            }
            auto& destination = nextTracks[static_cast<std::size_t>(targetTrackIndex)];
            auto& clip = importedTracks.front().clips.front();
            std::uint64_t trackEnd = 0;
            for (const auto& existingClip : destination.clips)
                trackEnd = std::max(trackEnd, existingClip.timelineStart + existingClip.length);
            if (!kadris::audio::appendRecordedTake(destination, std::move(clip),
                    file.getFileNameWithoutExtension().toStdString(), trackEnd))
            {
                statusLabel.setText("Recorded take could not be added to the track comp",
                                    juce::dontSendNotification);
                return false;
            }
        }
        else
        {
            nextTracks.insert(nextTracks.end(),
                              std::make_move_iterator(importedTracks.begin()),
                              std::make_move_iterator(importedTracks.end()));
            nextNames.insert(nextNames.end(), importedNames.begin(), importedNames.end());
        }
        auto candidate = std::make_unique<kadris::audio::MultitrackRenderPlan>(nextTracks);
        if (!candidate->isValid())
        {
            statusLabel.setText("Import rejected: "
                + juce::String(candidate->validationError()->c_str()),
                juce::dontSendNotification);
            return false;
        }

        sourceTracks = std::move(nextTracks);
        trackNames = std::move(nextNames);
        editHistory.clear();
        updateHistoryButtons();

        // Quiesce the device callback before replacing plan storage. This safe
        // initial implementation restarts audio I/O on import.
        multitrackPlaying.store(false, std::memory_order_release);
        transportSource.stop();
        transportSource.setSource(nullptr);
        readerSource.reset();
        deviceManager.removeAudioCallback(this);
        shutdownAudio();
        renderPlan = std::move(candidate);
        multitrackRenderer.reset();
        startAudioWithInput();

        rebuildArrangementView(reader->sampleRate);

        statusLabel.setText(targetTrackIndex >= 0
            ? "Recording attached to " + trackNames[static_cast<std::size_t>(targetTrackIndex)]
                + " at the end of its existing clips"
            : "Imported " + juce::String(static_cast<int>(importedTrackCount))
                + (importedTrackCount == 1 ? " track: " : " separate tracks: ")
                + file.getFileName() + "  |  "
                + juce::String(reader->sampleRate, 0) + " Hz",
            juce::dontSendNotification);
        return true;
    }

    void rebuildArrangementView(double requestedRate = 0.0)
    {
        std::vector<ArrangementView::TrackDisplay> rows;
        rows.reserve(sourceTracks.size());
        std::uint64_t duration=0;
        auto* device=deviceManager.getCurrentAudioDevice();
        const auto rate=requestedRate>0.0?requestedRate:(device?device->getCurrentSampleRate():48000.0);
        for(std::size_t ti=0;ti<sourceTracks.size();++ti) {
            ArrangementView::TrackDisplay row; row.name=trackNames[ti];
            for(const auto& source:sourceTracks[ti].clips) {
                ArrangementView::ClipDisplay c;
                c.lengthSamples=source.length;c.timelineStart=source.timelineStart;
                c.sourceOffset=source.sourceOffset;c.sourceLength=source.leftSamples().size();
                c.peaks=kadris::timeline::calculateWaveformPeaks(source.leftSamples(),1200);
                const auto end=source.timelineStart>std::numeric_limits<std::uint64_t>::max()-source.length
                    ?std::numeric_limits<std::uint64_t>::max():source.timelineStart+source.length;
                duration=std::max(duration,end);row.clips.push_back(std::move(c));
            }
            rows.push_back(std::move(row));
        }
        arrangementView.setTracks(std::move(rows),duration,rate);
    }

    bool publishEditedTracks(std::vector<kadris::audio::OwnedAudioTrack> next,
                              bool recordCurrentState)
    {
        // Validate the complete candidate before touching the live project or history.
        auto candidate = std::make_unique<kadris::audio::MultitrackRenderPlan>(next);
        if (!candidate->isValid())
        {
            statusLabel.setText("Edit rejected: "
                + juce::String(candidate->validationError()->c_str()),
                juce::dontSendNotification);
            return false;
        }

        if (recordCurrentState)
            editHistory.record(sourceTracks);

        multitrackPlaying.store(false, std::memory_order_release);
        deviceManager.removeAudioCallback(this);
        shutdownAudio();
        sourceTracks = std::move(next);
        renderPlan = std::move(candidate);
        multitrackRenderer.reset();
        startAudioWithInput();
        rebuildArrangementView();
        updateHistoryButtons();
        refreshMixerControls();
        return true;
    }

    void trimAudioClip(std::size_t ti, std::size_t ci, std::uint64_t offset,
                       std::uint64_t length, std::uint64_t start)
    {
        if (ti >= sourceTracks.size() || ci >= sourceTracks[ti].clips.size())
            return;

        auto next = sourceTracks;
        auto& clip = next[ti].clips[ci];
        const auto size = static_cast<std::uint64_t>(clip.leftSamples().size());
        if (length == 0 || offset > size || length > size - offset)
            return;

        clip.sourceOffset = offset;
        clip.length = length;
        clip.timelineStart = start;
        if (publishEditedTracks(std::move(next), true))
            statusLabel.setText("Trimmed clip on track " + juce::String(ti + 1),
                                juce::dontSendNotification);
    }

    void moveAudioClip(std::size_t ti, std::size_t ci, std::uint64_t start)
    {
        if (ti >= sourceTracks.size() || ci >= sourceTracks[ti].clips.size())
            return;

        auto next = sourceTracks;
        next[ti].clips[ci].timelineStart = start;
        if (publishEditedTracks(std::move(next), true))
            statusLabel.setText("Moved clip on track " + juce::String(ti + 1),
                                juce::dontSendNotification);
    }

    void splitAudioClip(std::size_t ti, std::size_t ci, std::uint64_t splitAt)
    {
        if (ti >= sourceTracks.size() || ci >= sourceTracks[ti].clips.size())
            return;

        auto next = sourceTracks;
        auto parts = kadris::audio::splitOwnedAudioClip(next[ti].clips[ci], splitAt);
        if (!parts)
        {
            statusLabel.setText("Split rejected: click inside the selected clip, away from its edges",
                                juce::dontSendNotification);
            return;
        }

        auto& clips = next[ti].clips;
        clips[ci] = std::move(parts->first);
        clips.insert(clips.begin() + static_cast<std::ptrdiff_t>(ci + 1),
                     std::move(parts->second));
        if (publishEditedTracks(std::move(next), true))
            statusLabel.setText("Clip split into two editable regions",
                                juce::dontSendNotification);
    }

    void selectMixerTrack(int trackIndex)
    {
        if (trackIndex < 0 || static_cast<std::size_t>(trackIndex) >= sourceTracks.size())
            selectedMixerTrack = -1;
        else
            selectedMixerTrack = trackIndex;
        refreshMixerControls();
    }

    void refreshMixerControls()
    {
        const bool valid = selectedMixerTrack >= 0
            && static_cast<std::size_t>(selectedMixerTrack) < sourceTracks.size();
        trackGainSlider.setEnabled(valid);
        trackPanSlider.setEnabled(valid);
        outputRoutingBox.setEnabled(valid);
        muteButton.setEnabled(valid);
        soloButton.setEnabled(valid);
        recordArmButton.setEnabled(valid && !multiChannelRecordingWorker.isRecording());
        recordingTrackInputBox.setEnabled(valid && !multiChannelRecordingWorker.isRecording());
        if (!valid)
        {
            trackGainSlider.setValue(1.0, juce::dontSendNotification);
            trackPanSlider.setValue(0.0, juce::dontSendNotification);
            outputRoutingBox.setSelectedId(1, juce::dontSendNotification);
            muteButton.setToggleState(false, juce::dontSendNotification);
            soloButton.setToggleState(false, juce::dontSendNotification);
            recordArmButton.setToggleState(false, juce::dontSendNotification);
            recordingTrackInputBox.setSelectedId(1, juce::dontSendNotification);
            return;
        }
        const auto& track = sourceTracks[static_cast<std::size_t>(selectedMixerTrack)];
        trackGainSlider.setValue(track.gain, juce::dontSendNotification);
        trackPanSlider.setValue(track.pan, juce::dontSendNotification);
        outputRoutingBox.setSelectedId(static_cast<int>(track.outputRouting) + 1,
                                       juce::dontSendNotification);
        muteButton.setToggleState(track.muted, juce::dontSendNotification);
        soloButton.setToggleState(track.solo, juce::dontSendNotification);
        recordArmButton.setToggleState(track.recordingArmed, juce::dontSendNotification);
        recordingTrackInputBox.setSelectedId(static_cast<int>(track.recordingInput) + 1,
                                             juce::dontSendNotification);
    }

    void applySelectedTrackRecordingArm()
    {
        if (selectedMixerTrack < 0 || static_cast<std::size_t>(selectedMixerTrack) >= sourceTracks.size()
            || multiChannelRecordingWorker.isRecording())
            return;
        auto next = sourceTracks;
        next[static_cast<std::size_t>(selectedMixerTrack)].recordingArmed = recordArmButton.getToggleState();
        if (publishEditedTracks(std::move(next), true))
            statusLabel.setText(recordArmButton.getToggleState() ? "Track armed for recording" : "Track disarmed",
                                juce::dontSendNotification);
        refreshMixerControls();
    }

    void applySelectedTrackRecordingInput()
    {
        if (selectedMixerTrack < 0 || static_cast<std::size_t>(selectedMixerTrack) >= sourceTracks.size()
            || multiChannelRecordingWorker.isRecording())
            return;
        const auto inputId = recordingTrackInputBox.getSelectedId();
        if (inputId < 1 || inputId > 32)
            return;
        auto next = sourceTracks;
        next[static_cast<std::size_t>(selectedMixerTrack)].recordingInput = static_cast<std::size_t>(inputId - 1);
        if (publishEditedTracks(std::move(next), true))
            statusLabel.setText("Track recording input assigned", juce::dontSendNotification);
        refreshMixerControls();
    }

    void applySelectedTrackGain()
    {
        if (selectedMixerTrack < 0 || static_cast<std::size_t>(selectedMixerTrack) >= sourceTracks.size())
            return;
        auto next = sourceTracks;
        next[static_cast<std::size_t>(selectedMixerTrack)].gain = static_cast<float>(trackGainSlider.getValue());
        if (publishEditedTracks(std::move(next), true))
            statusLabel.setText("Track volume updated", juce::dontSendNotification);
        refreshMixerControls();
    }

    void applySelectedTrackPan()
    {
        if (selectedMixerTrack < 0 || static_cast<std::size_t>(selectedMixerTrack) >= sourceTracks.size())
            return;
        auto next = sourceTracks;
        next[static_cast<std::size_t>(selectedMixerTrack)].pan = static_cast<float>(trackPanSlider.getValue());
        if (publishEditedTracks(std::move(next), true))
            statusLabel.setText("Track pan updated", juce::dontSendNotification);
        refreshMixerControls();
    }

    void applySelectedTrackOutputRouting()
    {
        if (selectedMixerTrack < 0
            || static_cast<std::size_t>(selectedMixerTrack) >= sourceTracks.size())
            return;

        const auto selectedId = outputRoutingBox.getSelectedId();
        if (selectedId < 1 || selectedId > 3)
            return;

        auto next = sourceTracks;
        next[static_cast<std::size_t>(selectedMixerTrack)].outputRouting =
            static_cast<kadris::audio::TrackOutputRouting>(selectedId - 1);
        if (publishEditedTracks(std::move(next), true))
        {
            const auto routeName = outputRoutingBox.getText();
            statusLabel.setText("Track output routed to " + routeName,
                                juce::dontSendNotification);
        }
        refreshMixerControls();
    }

    void toggleSelectedTrackMute()
    {
        if (selectedMixerTrack < 0 || static_cast<std::size_t>(selectedMixerTrack) >= sourceTracks.size())
            return;
        auto next = sourceTracks;
        auto& track = next[static_cast<std::size_t>(selectedMixerTrack)];
        track.muted = !track.muted;
        const bool muted = track.muted;
        if (publishEditedTracks(std::move(next), true))
            statusLabel.setText(muted ? "Track muted" : "Track unmuted", juce::dontSendNotification);
        refreshMixerControls();
    }

    void toggleSelectedTrackSolo()
    {
        if (selectedMixerTrack < 0 || static_cast<std::size_t>(selectedMixerTrack) >= sourceTracks.size())
            return;
        auto next = sourceTracks;
        auto& track = next[static_cast<std::size_t>(selectedMixerTrack)];
        track.solo = !track.solo;
        const bool solo = track.solo;
        if (publishEditedTracks(std::move(next), true))
            statusLabel.setText(solo ? "Track solo enabled" : "Track solo disabled", juce::dontSendNotification);
        refreshMixerControls();
    }

    void updateHistoryButtons()
    {
        undoButton.setEnabled(editHistory.canUndo());
        redoButton.setEnabled(editHistory.canRedo());
    }

    void undoEdit()
    {
        const auto* previousState = editHistory.peekUndo();
        if (previousState == nullptr)
            return;

        auto candidate = *previousState;
        auto validatedPlan = std::make_unique<kadris::audio::MultitrackRenderPlan>(candidate);
        if (!validatedPlan->isValid())
        {
            statusLabel.setText("Undo rejected: "
                + juce::String(validatedPlan->validationError()->c_str()),
                juce::dontSendNotification);
            return;
        }

        auto previous = editHistory.undo(sourceTracks);
        if (!previous)
            return;
        commitValidatedTracks(std::move(*previous), std::move(validatedPlan));
        statusLabel.setText("Undo: previous arrangement restored", juce::dontSendNotification);
    }

    void redoEdit()
    {
        const auto* nextState = editHistory.peekRedo();
        if (nextState == nullptr)
            return;

        auto candidate = *nextState;
        auto validatedPlan = std::make_unique<kadris::audio::MultitrackRenderPlan>(candidate);
        if (!validatedPlan->isValid())
        {
            statusLabel.setText("Redo rejected: "
                + juce::String(validatedPlan->validationError()->c_str()),
                juce::dontSendNotification);
            return;
        }

        auto next = editHistory.redo(sourceTracks);
        if (!next)
            return;
        commitValidatedTracks(std::move(*next), std::move(validatedPlan));
        statusLabel.setText("Redo: edit restored", juce::dontSendNotification);
    }

    void commitValidatedTracks(std::vector<kadris::audio::OwnedAudioTrack> next,
                               std::unique_ptr<kadris::audio::MultitrackRenderPlan> plan)
    {
        multitrackPlaying.store(false, std::memory_order_release);
        deviceManager.removeAudioCallback(this);
        shutdownAudio();
        sourceTracks = std::move(next);
        renderPlan = std::move(plan);
        multitrackRenderer.reset();
        startAudioWithInput();
        rebuildArrangementView();
        updateHistoryButtons();
        refreshMixerControls();
    }

    // Media and immutable plans are built on the UI thread. The audio device
    // is shut down before replacing the plan, so callback readers are quiescent.
    std::vector<kadris::audio::OwnedAudioTrack> sourceTracks;
    kadris::timeline::EditHistory<std::vector<kadris::audio::OwnedAudioTrack>> editHistory { 100 };
    std::vector<juce::String> trackNames;
    ArrangementView arrangementView;
    std::unique_ptr<kadris::audio::MultitrackRenderPlan> renderPlan;
    std::atomic<bool> multitrackPlaying { false };
    std::array<float, 8192> scratchLeft {};
    std::array<float, 8192> scratchRight {};
    kadris::audio::MultitrackBlockRenderer multitrackRenderer;
    kadris::audio::StereoPeakMeter stereoPeakMeter;
    kadris::audio::TrackPeakMeterBank trackPeakMeters;
    MasterMeterComponent masterMeter;

    juce::AudioFormatManager formatManager;
    std::unique_ptr<juce::AudioFormatReaderSource> readerSource;
    juce::AudioTransportSource transportSource;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TextButton openButton, recordButton, playButton, pauseButton, stopButton, splitButton, undoButton, redoButton;
    juce::Label recordingInputLabel;
    juce::ComboBox recordingInputBox;
    std::atomic<int> recordingInputSelection { 0 };
    kadris::audio::MultiChannelRecordingWorker multiChannelRecordingWorker;
    static constexpr std::size_t maximumRecordingTracks = 64;
    std::array<std::unique_ptr<kadris::audio::MultiChannelRecordingWorker>,
        maximumRecordingTracks> trackRecordingWorkers {};
    std::array<kadris::audio::MultiChannelRecordingWorker*, maximumRecordingTracks>
        trackRecordingWorkerPointers {};
    std::array<bool, maximumRecordingTracks> trackRecordingArmed {};
    std::array<std::size_t, maximumRecordingTracks> trackRecordingInputAssignments {};
    std::array<std::string, maximumRecordingTracks> trackRecordingPaths {};
    std::atomic<bool> perTrackRecordingActive { false };
    std::string recordingPath;
    juce::TextButton muteButton, soloButton, recordArmButton;
    juce::Label recordingTrackInputLabel;
    juce::ComboBox recordingTrackInputBox;
    juce::Label outputRoutingLabel;
    juce::ComboBox outputRoutingBox;
    juce::Slider trackGainSlider, trackPanSlider, masterGainSlider;
    std::atomic<float> masterGain { 1.0f };
    juce::Label trackGainLabel, statusLabel;
    int selectedMixerTrack { -1 };
    std::unique_ptr<juce::AudioDeviceSelectorComponent> deviceSelector;
};

class Application final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "KadrisStudio Music Pro"; }
    const juce::String getApplicationVersion() override { return "0.10.0"; }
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
