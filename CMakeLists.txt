cmake_minimum_required(VERSION 3.22)

project(KadrisStudioMusicPro
    VERSION 0.1.0
    DESCRIPTION "Open-source digital audio workstation"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.10
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(JUCE)

juce_add_gui_app(KadrisStudioMusicPro
    PRODUCT_NAME "KadrisStudio Music Pro"
    COMPANY_NAME "KadrisStudio"
    BUNDLE_ID "nl.kadrisstudio.musicpro"
)

target_sources(KadrisStudioMusicPro PRIVATE src/app/Main.cpp)

target_compile_definitions(KadrisStudioMusicPro
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
)

target_link_libraries(KadrisStudioMusicPro
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

if(MSVC)
    target_compile_options(KadrisStudioMusicPro PRIVATE /W4 /permissive-)
else()
    target_compile_options(KadrisStudioMusicPro PRIVATE -Wall -Wextra -Wpedantic)
endif()

include(CTest)

if(BUILD_TESTING)
    add_executable(AudioDeviceConfigTests
        tests/AudioDeviceConfigTests.cpp
    )
    target_include_directories(AudioDeviceConfigTests PRIVATE src)
    target_compile_features(AudioDeviceConfigTests PRIVATE cxx_std_20)
    add_test(NAME AudioDeviceConfigTests COMMAND AudioDeviceConfigTests)

    add_executable(TimelineSessionTests
        tests/TimelineSessionTests.cpp
    )
    target_include_directories(TimelineSessionTests PRIVATE src)
    target_compile_features(TimelineSessionTests PRIVATE cxx_std_20)
    add_test(NAME TimelineSessionTests COMMAND TimelineSessionTests)

    add_executable(MultitrackMixerTests
        tests/MultitrackMixerTests.cpp
    )
    target_include_directories(MultitrackMixerTests PRIVATE src)
    target_compile_features(MultitrackMixerTests PRIVATE cxx_std_20)
    add_test(NAME MultitrackMixerTests COMMAND MultitrackMixerTests)

    add_executable(MultitrackBlockRendererTests
        tests/MultitrackBlockRendererTests.cpp
    )
    target_include_directories(MultitrackBlockRendererTests PRIVATE src)
    target_compile_features(MultitrackBlockRendererTests PRIVATE cxx_std_20)
    add_test(NAME MultitrackBlockRendererTests COMMAND MultitrackBlockRendererTests)

    add_executable(MultitrackRenderPlanTests
        tests/MultitrackRenderPlanTests.cpp
    )
    target_include_directories(MultitrackRenderPlanTests PRIVATE src)
    target_compile_features(MultitrackRenderPlanTests PRIVATE cxx_std_20)
    add_test(NAME MultitrackRenderPlanTests COMMAND MultitrackRenderPlanTests)

    add_executable(WaveformPeaksTests
        tests/WaveformPeaksTests.cpp
    )
    target_include_directories(WaveformPeaksTests PRIVATE src)
    target_compile_features(WaveformPeaksTests PRIVATE cxx_std_20)
    add_test(NAME WaveformPeaksTests COMMAND WaveformPeaksTests)

    add_executable(ClipEditingTests
        tests/ClipEditingTests.cpp
    )
    target_include_directories(ClipEditingTests PRIVATE src)
    target_compile_features(ClipEditingTests PRIVATE cxx_std_20)
    add_test(NAME ClipEditingTests COMMAND ClipEditingTests)

    add_executable(EditHistoryTests
        tests/EditHistoryTests.cpp
    )
    target_include_directories(EditHistoryTests PRIVATE src)
    target_compile_features(EditHistoryTests PRIVATE cxx_std_20)
    add_test(NAME EditHistoryTests COMMAND EditHistoryTests)

    add_executable(StereoPeakMeterTests
        tests/StereoPeakMeterTests.cpp
    )
    target_include_directories(StereoPeakMeterTests PRIVATE src)
    target_compile_features(StereoPeakMeterTests PRIVATE cxx_std_20)
    add_test(NAME StereoPeakMeterTests COMMAND StereoPeakMeterTests)

    add_executable(MeterScaleTests
        tests/MeterScaleTests.cpp
    )
    target_include_directories(MeterScaleTests PRIVATE src)
    target_compile_features(MeterScaleTests PRIVATE cxx_std_20)
    add_test(NAME MeterScaleTests COMMAND MeterScaleTests)

    add_executable(WavFileWriterTests
        tests/WavFileWriterTests.cpp
    )
    target_include_directories(WavFileWriterTests PRIVATE src)
    target_compile_features(WavFileWriterTests PRIVATE cxx_std_20)
    add_test(NAME WavFileWriterTests COMMAND WavFileWriterTests)

    add_executable(StereoRecordingWorkerTests
        tests/StereoRecordingWorkerTests.cpp
    )
    target_include_directories(StereoRecordingWorkerTests PRIVATE src)
    target_compile_features(StereoRecordingWorkerTests PRIVATE cxx_std_20)
    add_test(NAME StereoRecordingWorkerTests COMMAND StereoRecordingWorkerTests)

    add_executable(StereoRecordingFifoTests
        tests/StereoRecordingFifoTests.cpp
    )
    target_include_directories(StereoRecordingFifoTests PRIVATE src)
    target_compile_features(StereoRecordingFifoTests PRIVATE cxx_std_20)
    add_test(NAME StereoRecordingFifoTests COMMAND StereoRecordingFifoTests)

    add_executable(MultiChannelWavFileWriterTests
        tests/MultiChannelWavFileWriterTests.cpp
    )
    target_include_directories(MultiChannelWavFileWriterTests PRIVATE src)
    target_compile_features(MultiChannelWavFileWriterTests PRIVATE cxx_std_20)
    add_test(NAME MultiChannelWavFileWriterTests COMMAND MultiChannelWavFileWriterTests)

    add_executable(MultiChannelRecordingWorkerTests
        tests/MultiChannelRecordingWorkerTests.cpp
    )
    target_include_directories(MultiChannelRecordingWorkerTests PRIVATE src)
    target_compile_features(MultiChannelRecordingWorkerTests PRIVATE cxx_std_20)
    add_test(NAME MultiChannelRecordingWorkerTests COMMAND MultiChannelRecordingWorkerTests)

    add_executable(CompactInputChannelsTests
        tests/CompactInputChannelsTests.cpp
    )
    target_include_directories(CompactInputChannelsTests PRIVATE src)
    target_compile_features(CompactInputChannelsTests PRIVATE cxx_std_20)
    add_test(NAME CompactInputChannelsTests COMMAND CompactInputChannelsTests)

    add_executable(SelectRecordingInputsTests
        tests/SelectRecordingInputsTests.cpp
    )
    target_include_directories(SelectRecordingInputsTests PRIVATE src)
    target_compile_features(SelectRecordingInputsTests PRIVATE cxx_std_20)
    add_test(NAME SelectRecordingInputsTests COMMAND SelectRecordingInputsTests)

    add_executable(ArmedTrackInputBusTests
        tests/ArmedTrackInputBusTests.cpp
    )
    target_include_directories(ArmedTrackInputBusTests PRIVATE src)
    target_compile_features(ArmedTrackInputBusTests PRIVATE cxx_std_20)
    add_test(NAME ArmedTrackInputBusTests COMMAND ArmedTrackInputBusTests)

    add_executable(ArmedTrackRecordingDispatchTests
        tests/ArmedTrackRecordingDispatchTests.cpp
    )
    target_include_directories(ArmedTrackRecordingDispatchTests PRIVATE src)
    target_compile_features(ArmedTrackRecordingDispatchTests PRIVATE cxx_std_20)
    add_test(NAME ArmedTrackRecordingDispatchTests COMMAND ArmedTrackRecordingDispatchTests)

    add_executable(TrackPeakMeterBankTests
        tests/TrackPeakMeterBankTests.cpp
    )
    target_include_directories(TrackPeakMeterBankTests PRIVATE src)
    target_compile_features(TrackPeakMeterBankTests PRIVATE cxx_std_20)
    add_test(NAME TrackPeakMeterBankTests COMMAND TrackPeakMeterBankTests)

    add_executable(TakeLaneSetTests
        tests/TakeLaneSetTests.cpp
    )
    target_include_directories(TakeLaneSetTests PRIVATE src)
    target_compile_features(TakeLaneSetTests PRIVATE cxx_std_20)
    add_test(NAME TakeLaneSetTests COMMAND TakeLaneSetTests)

    add_executable(TakeCompRenderPlanTests
        tests/TakeCompRenderPlanTests.cpp
    )
    target_include_directories(TakeCompRenderPlanTests PRIVATE src)
    target_compile_features(TakeCompRenderPlanTests PRIVATE cxx_std_20)
    add_test(NAME TakeCompRenderPlanTests COMMAND TakeCompRenderPlanTests)
endif()
