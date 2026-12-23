cmake_minimum_required(VERSION 3.22)

# Koddé e Kossam — voice bender, talkbox / vocoder and singing crowd (Diagnostic Music)
project(KoddeEKossam VERSION 1.1.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

if (APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
endif()
if (MSVC)
    # static runtime: the plugin works on machines without the VC++ redistributable
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

option(KOSSAM_BUILD_PLUGIN "Build the JUCE plugin" ON)
option(KOSSAM_BUILD_TESTS "Build the offline DSP tests" ON)
option(KOSSAM_BUILD_HOSTTEST "Build the VST3 host test and the interface test" OFF)

# ------------------------------------------------------------------ DSP core (pure C++)
add_library(kossam_dsp STATIC src/dsp/Engine.cpp)
target_include_directories(kossam_dsp PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src/dsp)
if (MSVC)
    target_compile_options(kossam_dsp PRIVATE /O2 /fp:precise /utf-8)
else()
    target_compile_options(kossam_dsp PRIVATE -O3)
endif()

if (KOSSAM_BUILD_TESTS)
    # kossam_tests [output folder] [voice.wav]: the DSP checks, on a synthetic singer and,
    # if given, on a real recording
    add_executable(kossam_tests tests/EngineTest.cpp)
    enable_testing()
    add_test(NAME kossam_dsp_tests COMMAND kossam_tests ${CMAKE_BINARY_DIR})
    target_link_libraries(kossam_tests PRIVATE kossam_dsp)
    if (MSVC)
        target_compile_options(kossam_tests PRIVATE /utf-8)
    else()
        target_compile_options(kossam_tests PRIVATE -O2)
    endif()
endif()

# ------------------------------------------------------------------ Plugin
if (KOSSAM_BUILD_PLUGIN)
    include(FetchContent)
    set(FETCHCONTENT_QUIET OFF)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW ON)
    # JUCE is fetched, then patched (right-to-left text crash of JUCE 8.0.4, see cmake/PatchJuce.cmake),
    # then added. FETCHCONTENT_SOURCE_DIR_JUCE=<folder> uses a local copy instead of downloading.
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/PatchJuce.cmake)
    FetchContent_GetProperties(JUCE)
    if (NOT juce_POPULATED)
        FetchContent_Populate(JUCE)
    endif()
    dm_patch_juce("${juce_SOURCE_DIR}")
    dm_patch_juce_window("${juce_SOURCE_DIR}")
    add_subdirectory("${juce_SOURCE_DIR}" "${juce_BINARY_DIR}")

    set(KOSSAM_FORMATS VST3 Standalone)
    if (APPLE)
        list(APPEND KOSSAM_FORMATS AU)
    endif()

    # Version the plugin reports to the updater. Override only to test the update flow locally.
    if(DEFINED KOSSAM_TEST_VERSION)
        set(KOSSAM_REPORTED_VERSION "${KOSSAM_TEST_VERSION}")
    else()
        set(KOSSAM_REPORTED_VERSION "${PROJECT_VERSION}")
    endif()

    juce_add_plugin(KoddeEKossam
        PRODUCT_NAME "Kodde e Kossam"
        COMPANY_NAME "Diagnostic Music"
        COMPANY_WEBSITE "https://github.com/abdoulhamadywone-dot/kora-music"
        BUNDLE_ID "com.diagnosticmusic.koddeekossam"
        PLUGIN_MANUFACTURER_CODE Dgmk
        PLUGIN_CODE Kdks
        FORMATS ${KOSSAM_FORMATS}
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        NEEDS_CURL TRUE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        VST3_CATEGORIES Fx Pitch\ Shift
        AU_MAIN_TYPE kAudioUnitType_MusicEffect
        DESCRIPTION "Voice bender (pitch, formant, flatten, modulators), talkbox / vocoder and singing crowd")

    target_sources(KoddeEKossam PRIVATE
        src/plugin/PluginProcessor.cpp
        src/plugin/PluginEditor.cpp
        src/plugin/Presets.cpp
        src/plugin/Updater.cpp
        src/ui/Style.cpp)

    target_compile_definitions(KoddeEKossam PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        KOSSAM_VERSION="${KOSSAM_REPORTED_VERSION}"
        KOSSAM_UPDATE_REPO="abdoulhamadywone-dot/kora-music")

    if (KOSSAM_BUILD_HOSTTEST)
        juce_add_console_app(kossam_hosttest PRODUCT_NAME "Kossam Host Test")
        target_sources(kossam_hosttest PRIVATE tests/HostSmokeTest.cpp)
        target_compile_definitions(kossam_hosttest PRIVATE
            JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
        if (MSVC)
            target_compile_options(kossam_hosttest PRIVATE /utf-8)
        endif()
        target_link_libraries(kossam_hosttest PRIVATE
            juce::juce_audio_processors juce::juce_gui_basics juce::juce_recommended_config_flags ${CMAKE_DL_LIBS})

        # interface test: opens the editor, turns the knobs and switches like a user, checks the
        # tabs, Lier / Fin, presets, MIDI for the vocoder, and saves snapshots of every page
        juce_add_console_app(kossam_flowtest PRODUCT_NAME "Kossam Flow Test")
        target_sources(kossam_flowtest PRIVATE
            tests/PluginFlowTest.cpp
            src/plugin/PluginProcessor.cpp
            src/plugin/PluginEditor.cpp
            src/plugin/Presets.cpp
            src/plugin/Updater.cpp
            src/ui/Style.cpp)
        target_compile_definitions(kossam_flowtest PRIVATE
            JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1
            KOSSAM_VERSION="${KOSSAM_REPORTED_VERSION}"
            KOSSAM_UPDATE_REPO="abdoulhamadywone-dot/kora-music"
            KOSSAM_UPDATE_NO_AUTOCHECK=1
            KOSSAM_UPDATE_NO_LAUNCH=1)
        if (MSVC)
            target_compile_options(kossam_flowtest PRIVATE /utf-8)
        endif()
        target_link_libraries(kossam_flowtest PRIVATE
            kossam_dsp juce::juce_audio_utils juce::juce_cryptography juce::juce_recommended_config_flags ${CMAKE_DL_LIBS})
    endif()

    if (MSVC)
        target_compile_options(KoddeEKossam PRIVATE /utf-8)
    else()
        target_compile_options(KoddeEKossam PRIVATE -Wno-float-equal)
    endif()

    target_link_libraries(KoddeEKossam
        PRIVATE
            kossam_dsp
            juce::juce_audio_utils
            juce::juce_cryptography
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
endif()
