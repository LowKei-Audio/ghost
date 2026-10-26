# Ghost — LowKei Audio
# VST3 plugin + Windows standalone. Built with JUCE 8 (pinned below).
cmake_minimum_required(VERSION 3.22)

project(Ghost VERSION 1.0.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Static MSVC runtime so the .vst3 / .exe run on machines without the VC++ redistributable.
if (MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

option(GHOST_BUILD_TESTS "Build the headless test runner" ON)

# --- JUCE --------------------------------------------------------------------
# Use a local checkout when GHOST_JUCE_DIR is set (faster rebuilds), otherwise
# fetch the pinned release. The tag is pinned so every build is reproducible.
set(GHOST_JUCE_TAG "8.0.9")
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

# --- Plugin ------------------------------------------------------------------
# These identifiers are part of the shipped product: changing them makes hosts
# treat Ghost as a different plugin and breaks saved projects. Do not edit.
juce_add_plugin(Ghost
    COMPANY_NAME              "LowKei Audio"
    COMPANY_WEBSITE           "https://lowkeiaudio.com"
    BUNDLE_ID                 "com.lowkeiaudio.ghost"
    PLUGIN_MANUFACTURER_CODE  Lkau
    PLUGIN_CODE               Ghst
    PRODUCT_NAME              "Ghost"
    DESCRIPTION               "Haunted modulation, combo and special effects"
    FORMATS                   VST3 Standalone
    IS_SYNTH                  FALSE
    NEEDS_MIDI_INPUT          FALSE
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
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 GHOST_TEST_BUILD=1
        JucePlugin_Name="Ghost" JucePlugin_VersionString="${PROJECT_VERSION}")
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
