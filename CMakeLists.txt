# Ghost — LowKei Audio
# VST3 plugin + Windows standalone. Built with JUCE 8 (pinned below).
cmake_minimum_required(VERSION 3.22)

project(Ghost VERSION 1.10.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Static MSVC runtime so the .vst3 / .exe run on machines without the VC++ redistributable.
if (MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

option(GHOST_BUILD_TESTS "Build the headless test runner" ON)
option(GHOST_BUILD_CLAP  "Add the CLAP format (clap-juce-extensions)" ON)

# --- JUCE --------------------------------------------------------------------
# Use a local checkout when GHOST_JUCE_DIR is set (faster rebuilds), otherwise
# fetch the pinned release. Same JUCE version as the rest of the LowKei Audio
# family; the tag is pinned so every build is reproducible.
set(GHOST_JUCE_TAG "8.0.15")
if (DEFINED GHOST_JUCE_DIR AND EXISTS "${GHOST_JUCE_DIR}/CMakeLists.txt")
    add_subdirectory("${GHOST_JUCE_DIR}" "${CMAKE_BINARY_DIR}/juce" EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(juce
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        ${GHOST_JUCE_TAG}
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(juce)
endif()

# --- CLAP --------------------------------------------------------------------
# clap-juce-extensions adds a CLAP build of the same plugin. Pinned to the same
# commit as the other LowKei Audio plugins: the 0.26.0 release predates JUCE
# 8.0.11's juce_audio_processors_headless split and does not compile with 8.0.15.
if (GHOST_BUILD_CLAP)
    if (DEFINED GHOST_CLAP_JUCE_DIR AND EXISTS "${GHOST_CLAP_JUCE_DIR}/CMakeLists.txt")
        add_subdirectory("${GHOST_CLAP_JUCE_DIR}" "${CMAKE_BINARY_DIR}/clap-juce-extensions" EXCLUDE_FROM_ALL)
    else()
        include(FetchContent)
        FetchContent_Declare(clap-juce-extensions
            GIT_REPOSITORY https://github.com/free-audio/clap-juce-extensions.git
            GIT_TAG        7adee3a1bd4684d4caa5601100e364abccff4b4d
            GIT_SUBMODULES_RECURSE ON)
        FetchContent_MakeAvailable(clap-juce-extensions)
    endif()
endif()

# --- Plugin ------------------------------------------------------------------
# These identifiers are part of the shipped product: changing them makes hosts
# treat Ghost as a different plugin and breaks saved projects. Do not edit.
# (v1.1.0 moved from the early "Lkau" vendor code to the family-wide "Lwki", so
# Ghost sits with every other LowKei Audio plugin; that was the one planned break.)
juce_add_plugin(Ghost
    COMPANY_NAME              "LowKei Audio"
    COMPANY_WEBSITE           "https://lkshot.com"
    BUNDLE_ID                 com.lowkei.ghost
    PLUGIN_MANUFACTURER_CODE  Lwki              # shared by every LowKei Audio plugin
    PLUGIN_CODE               Ghst
    PRODUCT_NAME              "Ghost"
    DESCRIPTION               "Haunted modulation, combo and special effects"
    FORMATS                   VST3 Standalone
    IS_SYNTH                  FALSE
    NEEDS_MIDI_INPUT          TRUE              # MIDI learn + MIDI-played FX pads (notes 36-40)
    NEEDS_MIDI_OUTPUT         FALSE
    IS_MIDI_EFFECT            FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD   FALSE
    VST3_CATEGORIES           Fx Modulation Delay Reverb
    VST3_AUTO_MANIFEST        FALSE)

file(GLOB_RECURSE GHOST_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/*.h")
target_sources(Ghost PRIVATE ${GHOST_SOURCES})
target_include_directories(Ghost PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/Source")

target_compile_definitions(Ghost PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_USE_FLAC=1
    JUCE_USE_OGGVORBIS=1)

target_link_libraries(Ghost
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if (GHOST_BUILD_CLAP)
    clap_juce_extensions_plugin(TARGET Ghost
        CLAP_ID       "com.lowkei.ghost"
        CLAP_FEATURES audio-effect multi-effects delay reverb flanger phaser chorus distortion filter granular tremolo stereo)
endif()

# --- Tests -------------------------------------------------------------------
# Console runner that links the plugin's shared code and exercises the DSP:
# stability, CPU cost per module, latency reporting, bounce determinism, state.
if (GHOST_BUILD_TESTS)
    # Compiles its own copy of the sources (rather than linking the plugin's
    # shared-code library) so JUCE module code is not linked twice.
    juce_add_console_app(GhostTests PRODUCT_NAME "GhostTests")
    target_sources(GhostTests PRIVATE tests/GhostTests.cpp ${GHOST_SOURCES})
    target_include_directories(GhostTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/Source")
    target_compile_definitions(GhostTests PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 GHOST_TEST_BUILD=1 JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Name="Ghost" JucePlugin_Manufacturer="LowKei Audio" JucePlugin_VersionString="${PROJECT_VERSION}")
    target_link_libraries(GhostTests PRIVATE
        juce::juce_audio_utils juce::juce_dsp
        juce::juce_recommended_config_flags)

    # Loads the built Ghost.vst3 through JUCE's VST3 hosting and exercises it
    # the way a DAW would (scan, process, automate, state, editor, instances).
    juce_add_console_app(GhostHostCheck PRODUCT_NAME "GhostHostCheck")
    target_sources(GhostHostCheck PRIVATE tests/HostCheck.cpp)
    target_compile_definitions(GhostHostCheck PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(GhostHostCheck PRIVATE
        juce::juce_audio_processors juce::juce_gui_basics
        juce::juce_recommended_config_flags)
endif()
