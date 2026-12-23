cmake_minimum_required(VERSION 3.22)

# Universal Mac build (Apple Silicon + Intel). This MUST stay above project().
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "" FORCE)

project(LowLock VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.4
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(JUCE)

# Low Lock is an audio effect for the bass track, with a sidechain input for the kick.
juce_add_plugin(LowLock
    COMPANY_NAME                "WOLLER"
    BUNDLE_ID                   com.woller.lowlock
    PRODUCT_NAME                "Low Lock"
    PLUGIN_MANUFACTURER_CODE    Wolr
    PLUGIN_CODE                 Llk1
    FORMATS                     VST3
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Fx Dynamics)

set(LL_SOURCES
    Source/Analysis.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

set(LL_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

juce_generate_juce_header(LowLock)
target_sources(LowLock PRIVATE ${LL_SOURCES})
target_compile_definitions(LowLock PUBLIC ${LL_DEFINITIONS})
target_link_libraries(LowLock
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Test tool. Off by default so it can never break the Mac build.
option(LL_BUILD_TESTS "Build the Low Lock test tool" OFF)
if(LL_BUILD_TESTS)
    juce_add_console_app(LowLockTest PRODUCT_NAME "LowLockTest")
    juce_generate_juce_header(LowLockTest)
    target_sources(LowLockTest PRIVATE Tools/LowLockTest.cpp ${LL_SOURCES})
    target_compile_definitions(LowLockTest PRIVATE ${LL_DEFINITIONS}
        LL_TEST_BUILD=1 JucePlugin_Name="Low Lock" JucePlugin_VersionString="${PROJECT_VERSION}")
    target_link_libraries(LowLockTest PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
endif()
