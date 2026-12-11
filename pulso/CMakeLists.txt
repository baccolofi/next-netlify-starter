cmake_minimum_required(VERSION 3.22)
project(Pulso VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")

# Use a local JUCE checkout with -DJUCE_DIR=/path/to/JUCE, otherwise it is downloaded.
if(DEFINED JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

set(PULSO_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND PULSO_FORMATS AU)
endif()

juce_add_plugin(Pulso
    COMPANY_NAME "Pulso Lab"
    PLUGIN_MANUFACTURER_CODE Pslb
    PLUGIN_CODE Pls1
    FORMATS ${PULSO_FORMATS}
    PRODUCT_NAME "Pulso Trigger"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Drum
    AU_MAIN_TYPE kAudioUnitType_MusicEffect)

set(PULSO_SOURCES
    Source/Params.cpp
    Source/dsp/SampleLibrary.cpp
    Source/dsp/LinkHub.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/ui/LookAndFeel.cpp
    Source/ui/ScopeView.cpp
    Source/ui/MatrixView.cpp
    Source/ui/SlotPanel.cpp
    Source/ui/Popups.cpp)

target_sources(Pulso PRIVATE ${PULSO_SOURCES})

set(PULSO_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_definitions(Pulso PUBLIC ${PULSO_DEFS})
target_include_directories(Pulso PRIVATE Source)
target_link_libraries(Pulso
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# ---- Offline test harness (no audio device, no window) ----
option(PULSO_BUILD_TESTS "Build the offline test harness" ON)
if(PULSO_BUILD_TESTS)
    juce_add_console_app(PulsoTests PRODUCT_NAME "PulsoTests")
    target_sources(PulsoTests PRIVATE Tests/TestMain.cpp ${PULSO_SOURCES})
    target_compile_definitions(PulsoTests PRIVATE ${PULSO_DEFS} PULSO_TESTS=1)
    target_include_directories(PulsoTests PRIVATE Source)
    target_link_libraries(PulsoTests
        PRIVATE juce::juce_audio_utils juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()
