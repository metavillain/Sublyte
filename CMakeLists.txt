cmake_minimum_required(VERSION 3.22)

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    # iPhone / iPad (configure with -G Xcode -DCMAKE_SYSTEM_NAME=iOS): the app
    # and the AUv3 plugin, nothing else. Android: tools/make-android-project.py.
    set(CMAKE_OSX_DEPLOYMENT_TARGET "14.0" CACHE STRING "Oldest supported iOS")
else()
    # macOS: one "universal" build for Apple Silicon + Intel Macs (ignored elsewhere)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS architectures")
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Oldest supported macOS")
endif()

project(Sublyte VERSION 0.3.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Link the C++ runtime statically so the plugin works on PCs that don't have
# the Visual C++ redistributable installed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_subdirectory(external/JUCE)

# JUCE features Sublyte never uses. Leaving them out keeps the binaries small.
set(SUBLYTE_JUCE_OPTIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_USE_FLAC=0
    JUCE_USE_OGGVORBIS=1
    JUCE_USE_WINDOWS_MEDIA_FORMAT=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

# The recordings (assets/samples, written by tools/SampleBuilder.cpp).
file(GLOB SUBLYTE_SAMPLE_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/samples/*.ogg")
juce_add_binary_data(SublyteData
    HEADER_NAME SublyteData.h
    NAMESPACE SublyteData
    SOURCES assets/samples/manifest.txt ${SUBLYTE_SAMPLE_FILES})

# Plain C++, no JUCE: the loop generator, voices, reverb, engine.
set(SUBLYTE_ENGINE_SOURCES
    src/engine/Theory.cpp
    src/engine/LoopGen.cpp
    src/engine/Sounds.cpp
    src/engine/Voice.cpp
    src/engine/Reverb.cpp
    src/engine/Engine.cpp)

set(SUBLYTE_PLUGIN_SOURCES
    src/plugin/Parameters.cpp
    src/plugin/MidiMap.cpp
    src/plugin/InstrumentChoices.cpp
    src/plugin/SampleBank.cpp
    src/plugin/Theme.cpp
    src/plugin/PluginProcessor.cpp
    src/plugin/PluginEditor.cpp
    src/plugin/QuickControls.cpp)

# ---------------------------------------------------------------------------
# The plugin: VST3 (most DAWs) + Standalone app, plus AU on Mac, and AUv3 +
# the app on iPhone / iPad (rules.md "Phones and tablets").
# ---------------------------------------------------------------------------
if(IOS)
    set(SUBLYTE_FORMATS AUv3 Standalone)
elseif(APPLE)
    set(SUBLYTE_FORMATS VST3 Standalone AU)
else()
    set(SUBLYTE_FORMATS VST3 Standalone)
endif()

# The app icon (assets/icon, drawn by tools/IconBuilder.cpp). Optional, so
# the very first IconBuilder run can configure without it.
set(SUBLYTE_ICON)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon/icon.png" AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon/icon-small.png")
    set(SUBLYTE_ICON
        ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon/icon.png"
        ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon/icon-small.png")
endif()

juce_add_plugin(Sublyte
    COMPANY_NAME "Sublyte"
    BUNDLE_ID com.sublyte.sublyte
    PLUGIN_MANUFACTURER_CODE Sbly
    PLUGIN_CODE Sbl1
    FORMATS ${SUBLYTE_FORMATS}
    PRODUCT_NAME "Sublyte"
    DESCRIPTION "Calm loop synth for jamming"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    ${SUBLYTE_ICON}
    VST3_CATEGORIES Instrument Synth
    # iPhone / iPad (ignored on desktop): held sideways, the whole screen
    REQUIRES_FULL_SCREEN TRUE
    STATUS_BAR_HIDDEN TRUE
    IPHONE_SCREEN_ORIENTATIONS UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
    IPAD_SCREEN_ORIENTATIONS UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight)

target_sources(Sublyte PRIVATE ${SUBLYTE_ENGINE_SOURCES} ${SUBLYTE_PLUGIN_SOURCES})
target_compile_definitions(Sublyte PUBLIC ${SUBLYTE_JUCE_OPTIONS})
target_link_libraries(Sublyte
    PRIVATE
        SublyteData
        juce::juce_audio_utils
        juce::juce_audio_formats
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# The tests and tools run on the computer, not on a phone.
if(IOS)
    return()
endif()

# ---------------------------------------------------------------------------
# Test host (tests/TestHost.cpp): tests the engine directly, then loads the
# built VST3 like a DAW does; benchmark, UI snapshots and demo renders.
# ---------------------------------------------------------------------------
juce_add_console_app(SublyteTestHost PRODUCT_NAME "SublyteTestHost")
target_sources(SublyteTestHost PRIVATE tests/TestHost.cpp ${SUBLYTE_ENGINE_SOURCES} ${SUBLYTE_PLUGIN_SOURCES})
target_compile_definitions(SublyteTestHost PRIVATE ${SUBLYTE_JUCE_OPTIONS}
    JUCE_PLUGINHOST_VST3=1
    $<$<BOOL:${APPLE}>:JUCE_PLUGINHOST_AU=1>
    JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(SublyteTestHost
    PRIVATE
        SublyteData
        juce::juce_audio_utils
        juce::juce_audio_formats
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------------------
# SampleBuilder (tools/SampleBuilder.cpp): turns the raw recordings in
# build/samples-raw into the small looped, compressed set in assets/samples.
# Run by bin/check.ps1 -Samples; its output is committed. It reads FLAC (the
# Hungarian zither comes as FLAC); the plugin itself never does.
# ---------------------------------------------------------------------------
juce_add_console_app(SampleBuilder PRODUCT_NAME "SampleBuilder")
target_sources(SampleBuilder PRIVATE tools/SampleBuilder.cpp)
set(SAMPLEBUILDER_JUCE_OPTIONS ${SUBLYTE_JUCE_OPTIONS})
list(TRANSFORM SAMPLEBUILDER_JUCE_OPTIONS REPLACE "JUCE_USE_FLAC=0" "JUCE_USE_FLAC=1")
target_compile_definitions(SampleBuilder PRIVATE ${SAMPLEBUILDER_JUCE_OPTIONS})
target_link_libraries(SampleBuilder
    PRIVATE juce::juce_audio_formats
    PUBLIC  juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------------------
# IconBuilder (tools/IconBuilder.cpp): draws the app icon into assets/icon
# (the PNGs above, and Sublyte.ico). Run by bin/check.ps1 -Icon; its output is
# committed.
# ---------------------------------------------------------------------------
juce_add_console_app(IconBuilder PRODUCT_NAME "IconBuilder")
target_sources(IconBuilder PRIVATE tools/IconBuilder.cpp)
target_link_libraries(IconBuilder
    PRIVATE juce::juce_graphics
    PUBLIC  juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
