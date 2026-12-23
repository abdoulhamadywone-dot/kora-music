cmake_minimum_required(VERSION 3.22)

project(KoraVox VERSION 2.0.3 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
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

option(KORAVOX_BUILD_PLUGIN "Build the JUCE plugin" ON)
option(KORAVOX_BUILD_TESTS "Build the offline DSP tests" ON)
option(KORAVOX_BUILD_HOSTTEST "Build the VST3 host smoke test (loads the built plugin like a DAW)" OFF)

# ------------------------------------------------------------------ DSP core (pure C++)
add_library(koravox_dsp STATIC src/dsp/Engine.cpp)
target_include_directories(koravox_dsp PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src/dsp)
if (MSVC)
    target_compile_options(koravox_dsp PRIVATE /O2 /fp:precise)
else()
    target_compile_options(koravox_dsp PRIVATE -O3)
endif()

if (KORAVOX_BUILD_TESTS)
    add_executable(koravox_tests tests/EngineTest.cpp)
    enable_testing()
    add_test(NAME koravox_dsp_tests COMMAND koravox_tests ${CMAKE_BINARY_DIR})
    target_link_libraries(koravox_tests PRIVATE koravox_dsp)
    if (NOT MSVC)
        target_compile_options(koravox_tests PRIVATE -O2)
    endif()
    # developer tool: process a real recording, e.g. koravox_render voice.wav out.wav key=11 corr=1
    add_executable(koravox_render tests/RenderFile.cpp)
    target_link_libraries(koravox_render PRIVATE koravox_dsp)
    # developer tool: harmony voice quality against a perfect harmony sung by the same synthetic singer
    add_executable(koravox_harmonyq tests/HarmonyQuality.cpp)
    target_link_libraries(koravox_harmonyq PRIVATE koravox_dsp)
endif()

# ------------------------------------------------------------------ Plugin
if (KORAVOX_BUILD_PLUGIN)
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

    set(KORAVOX_FORMATS VST3 Standalone)
    if (APPLE)
        list(APPEND KORAVOX_FORMATS AU)
    endif()

    # Version the plugin reports to the updater. Override only to test the update flow locally,
    # e.g. -DKORAVOX_TEST_VERSION=0.9.0 makes the build believe a newer release exists.
    if(DEFINED KORAVOX_TEST_VERSION)
        set(KORAVOX_REPORTED_VERSION "${KORAVOX_TEST_VERSION}")
    else()
        set(KORAVOX_REPORTED_VERSION "${PROJECT_VERSION}")
    endif()

    juce_add_plugin(KoraVox
        PRODUCT_NAME "KoraVox Harmonizer"
        COMPANY_NAME "Diagnostic Music"
        COMPANY_WEBSITE "https://github.com"
        BUNDLE_ID "com.koravox.harmonizer"
        PLUGIN_MANUFACTURER_CODE Krvx
        PLUGIN_CODE Kvhz
        FORMATS ${KORAVOX_FORMATS}
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        NEEDS_CURL TRUE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        VST3_CATEGORIES Fx Pitch\ Shift
        AU_MAIN_TYPE kAudioUnitType_MusicEffect
        DESCRIPTION "Vocal harmonizer, doubler, pitch correction and mixing chain")

    target_sources(KoraVox PRIVATE
        src/plugin/PluginProcessor.cpp
        src/plugin/PluginEditor.cpp
        src/plugin/Presets.cpp
        src/plugin/Updater.cpp)

    target_compile_definitions(KoraVox PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        KORAVOX_VERSION="${KORAVOX_REPORTED_VERSION}"
        KORAVOX_UPDATE_REPO="abdoulhamadywone-dot/kora-music")

    if (KORAVOX_BUILD_HOSTTEST)
        juce_add_console_app(koravox_hosttest PRODUCT_NAME "KoraVox Host Test")
        target_sources(koravox_hosttest PRIVATE tests/HostSmokeTest.cpp)
        target_compile_definitions(koravox_hosttest PRIVATE
            JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
        target_link_libraries(koravox_hosttest PRIVATE
            juce::juce_audio_processors juce::juce_gui_basics juce::juce_recommended_config_flags ${CMAKE_DL_LIBS})

        # interface test: opens the editor, moves / detaches / hides modules like a user, checks
        # the window follows and that the arrangement is saved with the project
        juce_add_console_app(koravox_flowtest PRODUCT_NAME "KoraVox Flow Test")
        target_sources(koravox_flowtest PRIVATE
            tests/PluginFlowTest.cpp
            src/plugin/PluginProcessor.cpp
            src/plugin/PluginEditor.cpp
            src/plugin/Presets.cpp
            src/plugin/Updater.cpp)
        target_compile_definitions(koravox_flowtest PRIVATE
            JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1
            KORAVOX_VERSION="${KORAVOX_REPORTED_VERSION}"
            KORAVOX_UPDATE_REPO="abdoulhamadywone-dot/kora-music"
            KORAVOX_UPDATE_NO_AUTOCHECK=1
            KORAVOX_UPDATE_NO_LAUNCH=1)
        if (MSVC)
            target_compile_options(koravox_flowtest PRIVATE /utf-8)
        endif()
        target_link_libraries(koravox_flowtest PRIVATE
            koravox_dsp juce::juce_audio_utils juce::juce_cryptography juce::juce_recommended_config_flags ${CMAKE_DL_LIBS})
    endif()

    if (MSVC)
        target_compile_options(KoraVox PRIVATE /utf-8)
    else()
        target_compile_options(KoraVox PRIVATE -Wno-float-equal)
    endif()

    target_link_libraries(KoraVox
        PRIVATE
            koravox_dsp
            juce::juce_audio_utils
            juce::juce_cryptography
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
endif()
