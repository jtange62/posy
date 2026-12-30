cmake_minimum_required(VERSION 3.22)
project(Posy VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# JUCE is fetched at configure time. To use a copy you already have, pass
# -DFETCHCONTENT_SOURCE_DIR_JUCE=<path to JUCE>.
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.7
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(Posy
    PRODUCT_NAME "Posy"
    COMPANY_NAME "Posy Audio"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/posy-icon.png"
    PLUGIN_MANUFACTURER_CODE Posy
    PLUGIN_CODE Psy1
    FORMATS VST3 Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Synth)

# The built-in presets, shared with the Rust app in posy-rs.
juce_add_binary_data(PosyData SOURCES presets/factory.json)

target_sources(Posy PRIVATE
    Source/ChordEngine.cpp
    Source/KeyTools.cpp
    Source/Performer.cpp
    Source/Presets.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(Posy PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Posy
    PRIVATE
        PosyData
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Tests: chord engine and key handling, plus loading the built VST3 the way a host would.
juce_add_console_app(PosyTests PRODUCT_NAME "PosyTests")

target_sources(PosyTests PRIVATE
    tests/PosyTests.cpp
    Source/ChordEngine.cpp
    Source/KeyTools.cpp
    Source/Performer.cpp
    Source/Presets.cpp)

target_compile_definitions(PosyTests PRIVATE
    JUCE_PLUGINHOST_VST3=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0)

target_link_libraries(PosyTests
    PRIVATE
        PosyData
        juce::juce_audio_processors_headless
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# Renders the editor to PNG files, to check the layout without opening a DAW.
juce_add_console_app(PosySnapshot PRODUCT_NAME "PosySnapshot")

target_sources(PosySnapshot PRIVATE
    tests/Snapshot.cpp
    Source/ChordEngine.cpp
    Source/KeyTools.cpp
    Source/Performer.cpp
    Source/Presets.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(PosySnapshot PRIVATE
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0)

target_link_libraries(PosySnapshot
    PRIVATE
        PosyData
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
