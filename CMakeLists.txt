# GrainBox — ixi audio. SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.22)

# macOS: minimum version (CI builds a universal binary with -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")
# Windows: static C++ runtime (no Visual C++ redistributable needed)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(GrainBox VERSION 0.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE 9.0.6 (AGPLv3 for open-source projects, compatible with GrainBox's GPLv3).
# A local checkout: -DJUCE_DIR=/path/to/JUCE, otherwise it is downloaded.
set(JUCE_DIR "" CACHE PATH "Path to a local JUCE checkout (optional)")
if(JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        9.0.6
        GIT_SHALLOW    ON)
    FetchContent_MakeAvailable(JUCE)
endif()

# Formats: Standalone + VST3 + LV2, AU on macOS (as Lauki; ixi-juce-guide §2).
set(GRAINBOX_FORMATS Standalone VST3 LV2)
if(APPLE)
    list(APPEND GRAINBOX_FORMATS AU)
endif()

juce_add_plugin(GrainBox
    PRODUCT_NAME                 "GrainBox"
    COMPANY_NAME                 "ixi audio"
    COMPANY_WEBSITE              "https://www.ixi-audio.net"
    BUNDLE_ID                    "net.ixi-audio.grainbox"
    PLUGIN_MANUFACTURER_CODE     Ixia
    PLUGIN_CODE                  Grbx
    FORMATS                      ${GRAINBOX_FORMATS}
    IS_SYNTH                     TRUE
    NEEDS_MIDI_INPUT             TRUE     # unused (decision 15); keeps it an instrument in every host
    NEEDS_MIDI_OUTPUT            FALSE
    IS_MIDI_EFFECT               FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS  TRUE
    MICROPHONE_PERMISSION_ENABLED TRUE    # SAMPLING records the audio input (Standalone on macOS)
    MICROPHONE_PERMISSION_TEXT   "GrainBox records the audio input when you sample a sound."
    VST3_CATEGORIES              Instrument Sampler
    AU_MAIN_TYPE                 kAudioUnitType_MusicDevice
    LV2URI                       "https://www.ixi-audio.net/plugins/grainbox"
    COPY_PLUGIN_AFTER_BUILD      FALSE)

juce_generate_juce_header(GrainBox)

set(GRAINBOX_SOURCES
    plugin/Source/dsp/GrainEngine.cpp
    plugin/Source/SampleRecorder.cpp
    plugin/Source/Model.cpp
    plugin/Source/PluginProcessor.cpp
    plugin/Source/PluginEditor.cpp
    plugin/Source/ui/TopBar.cpp
    plugin/Source/ui/FieldComponent.cpp
    plugin/Source/ui/InspectorComponent.cpp
    plugin/Source/ui/HelpOverlay.cpp
    plugin/Source/ixi/standalone/FullScreen.cpp)
# own Standalone app (Options menu = Audio/MIDI Settings only); compiles to nothing outside the Standalone
target_sources(GrainBox PRIVATE ${GRAINBOX_SOURCES} plugin/Source/StandaloneApp.cpp)
target_include_directories(GrainBox PRIVATE plugin/Source)

juce_add_binary_data(GrainBoxAssets SOURCES plugin/Resources/ixi_logo.png plugin/Resources/amiu.aif
    "presets/1 Calm.json" "presets/2 Rhythm.json" "presets/3 Melody.json" "presets/4 Extreme.json")

# scripts/asan-build.sh: JUCE's FLAC decoder shifts negative values left (harmless), and the sounds of an .ixisession are FLAC:
# only that file goes without UBSan's shift check (guide, asan-build.sh)
if(CMAKE_CXX_FLAGS MATCHES "-fsanitize=[^ ]*undefined")
    get_target_property(GRAINBOX_JUCE_FORMATS juce::juce_audio_formats INTERFACE_SOURCES)
    list(FILTER GRAINBOX_JUCE_FORMATS INCLUDE REGEX "juce_audio_formats\\.cpp$")
    set_source_files_properties(${GRAINBOX_JUCE_FORMATS} PROPERTIES COMPILE_OPTIONS -fno-sanitize=shift)
endif()

set(GRAINBOX_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_USE_FLAC=1
    JUCE_USE_OGGVORBIS=1
    JUCE_REPORT_APP_USAGE=0
    GRAINBOX_VERSION="${PROJECT_VERSION}")   # shown next to the title (same as the tag, see CLAUDE.md)
target_compile_definitions(GrainBox PUBLIC ${GRAINBOX_DEFINITIONS} JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1)
# Linux Standalone: JACK as well as ALSA (ixi-juce-guide §4). JUCE loads libjack at run time.
if(UNIX AND NOT APPLE)
    target_compile_definitions(GrainBox PUBLIC JUCE_JACK=1)
endif()

target_link_libraries(GrainBox
    PRIVATE
        GrainBoxAssets
        juce::juce_audio_utils
        juce::juce_audio_formats
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(MSVC)
    target_compile_options(GrainBox PRIVATE /utf-8)
endif()

# ---------------------------------------------------------------------------
# Tests (ctest; the GUI ones need an X server on Linux: xvfb-run + openbox, see scripts/run-gui-tests.sh)
# ---------------------------------------------------------------------------
option(GRAINBOX_BUILD_TESTS "Build the tests" ON)
if(GRAINBOX_BUILD_TESTS)
    enable_testing()

    # Engine tests: the pure DSP (no JUCE), at 44.1 / 48 / 96 kHz
    add_executable(grainbox_engine_tests plugin/tests/engine_tests.cpp plugin/Source/dsp/GrainEngine.cpp)
    target_include_directories(grainbox_engine_tests PRIVATE plugin/Source)
    add_test(NAME engine_44k COMMAND grainbox_engine_tests 44100)
    add_test(NAME engine_48k COMMAND grainbox_engine_tests 48000)
    add_test(NAME engine_96k COMMAND grainbox_engine_tests 96000)

    # Plugin tests: the real processor + model + editor (inside a JUCEApplication)
    juce_add_gui_app(grainbox_plugin_tests PRODUCT_NAME "grainbox_plugin_tests")
    juce_generate_juce_header(grainbox_plugin_tests)
    target_sources(grainbox_plugin_tests PRIVATE plugin/tests/plugin_tests.cpp ${GRAINBOX_SOURCES})
    target_include_directories(grainbox_plugin_tests PRIVATE plugin/Source)
    target_compile_definitions(grainbox_plugin_tests PRIVATE ${GRAINBOX_DEFINITIONS}
        JUCE_STANDALONE_APPLICATION=1 JucePlugin_Name="GrainBox" JucePlugin_VersionString="${PROJECT_VERSION}"
        GRAINBOX_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/plugin/tests/data")
    target_link_libraries(grainbox_plugin_tests PRIVATE GrainBoxAssets
        juce::juce_audio_utils juce::juce_audio_formats
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    add_test(NAME plugin_tests COMMAND grainbox_plugin_tests)

    # Host tests: a JUCE host loads the built VST3 and LV2 binaries like a DAW
    juce_add_gui_app(grainbox_host_tests PRODUCT_NAME "grainbox_host_tests")
    target_sources(grainbox_host_tests PRIVATE plugin/tests/host_tests.cpp)
    target_compile_definitions(grainbox_host_tests PRIVATE
        JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_LV2=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        GRAINBOX_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/plugin/tests/data")
    target_link_libraries(grainbox_host_tests PRIVATE
        juce::juce_audio_processors juce::juce_audio_formats juce::juce_gui_basics
        juce::juce_recommended_config_flags)
    add_dependencies(grainbox_host_tests GrainBox_VST3 GrainBox_LV2)
    add_test(NAME host_vst3_lv2 COMMAND grainbox_host_tests
        "$<GENEX_EVAL:$<TARGET_PROPERTY:GrainBox_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>"
        "$<GENEX_EVAL:$<TARGET_PROPERTY:GrainBox_LV2,JUCE_PLUGIN_ARTEFACT_FILE>>")
endif()
