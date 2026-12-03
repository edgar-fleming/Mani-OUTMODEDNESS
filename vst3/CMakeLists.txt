cmake_minimum_required(VERSION 3.22)

# For sharing: one plugin file for Apple Silicon and Intel Macs, loadable on macOS 11 and
# later, and an optimised build unless another build type is asked for.
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

project(OUTMODEDNESS VERSION 0.4.0)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE 8 is downloaded on the first configure and cached in the build folder.
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.15
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(Outmodedness
    COMPANY_NAME "Mani"
    # Hosts find the plugin in saved sessions by the bundle ID and these two codes: don't change them.
    BUNDLE_ID com.maniaudio.outmodedness
    PLUGIN_MANUFACTURER_CODE Mani
    PLUGIN_CODE Otmd
    PRODUCT_NAME "OUTMODEDNESS"
    FORMATS VST3 AU
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    NEEDS_WEBVIEW2 FALSE
    VST3_CATEGORIES Fx
    AU_MAIN_TYPE kAudioUnitType_MusicEffect
    # Each build installs to ~/Library/Audio/Plug-Ins/VST3 and .../Components.
    COPY_PLUGIN_AFTER_BUILD TRUE)

target_sources(Outmodedness PRIVATE
    Source/DspStages.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/FaceplateStyle.cpp
    Source/FaceplateKnob.cpp
    Source/FaceplateControls.cpp
    Source/LedColumn.cpp)

# Fonts drawn by the faceplate (Google Fonts, SIL Open Font License).
juce_add_binary_data(OutmodednessFonts SOURCES
    Resources/Fonts/DMSans-Bold.ttf
    Resources/Fonts/IBMPlexMono-Regular.ttf
    Resources/Fonts/IBMPlexMono-SemiBold.ttf
    Resources/Fonts/IBMPlexMono-Bold.ttf)

target_compile_definitions(Outmodedness PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(Outmodedness
    PRIVATE
        OutmodednessFonts
        juce::juce_audio_processors
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
