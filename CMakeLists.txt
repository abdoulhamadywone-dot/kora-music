cmake_minimum_required(VERSION 3.22)

# Diagnostic Musique Deesser — smart de-esser (DEESSER + REDEESSER + Clarté)
project(DiagnosticMusiqueDeesser VERSION 1.0.2 LANGUAGES C CXX)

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

option(DEESSER_BUILD_PLUGIN "Build the JUCE plugin" ON)
option(DEESSER_BUILD_TESTS "Build the offline DSP tests" ON)
option(DEESSER_BUILD_HOSTTEST "Build the VST3 host test and the interface test" OFF)

# ------------------------------------------------------------------ DSP core (pure C++)
add_library(deesser_dsp STATIC src/dsp/Deesser.cpp)
target_include_directories(deesser_dsp PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src/dsp)
if (MSVC)
    target_compile_options(deesser_dsp PRIVATE /O2 /fp:precise /utf-8)
else()
    target_compile_options(deesser_dsp PRIVATE -O3)
endif()

if (DEESSER_BUILD_TESTS)
    # deesser_tests [output folder] [voice.wav]: the DSP checks, on a synthetic singer with hisses and,
    # if given, on a real recording
    add_executable(deesser_tests tests/DeesserTest.cpp)
    enable_testing()
    add_test(NAME deesser_dsp_tests COMMAND deesser_tests ${CMAKE_BINARY_DIR})
    target_link_libraries(deesser_tests PRIVATE deesser_dsp)
    if (MSVC)
        target_compile_options(deesser_tests PRIVATE /utf-8)
    else()
        target_compile_options(deesser_tests PRIVATE -O2)
    endif()
endif()

# ------------------------------------------------------------------ Plugin
if (DEESSER_BUILD_PLUGIN)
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

    set(DEESSER_FORMATS VST3 Standalone)
    if (APPLE)
        list(APPEND DEESSER_FORMATS AU)
    endif()

    # Version the plugin reports to the updater. Override only to test the update flow locally.
    if(DEFINED DEESSER_TEST_VERSION)
        set(DEESSER_REPORTED_VERSION "${DEESSER_TEST_VERSION}")
    else()
        set(DEESSER_REPORTED_VERSION "${PROJECT_VERSION}")
    endif()

    juce_add_plugin(DiagnosticDeesser
        PRODUCT_NAME "Diagnostic Musique Deesser"
        COMPANY_NAME "Diagnostic Music"
        COMPANY_WEBSITE "https://github.com/abdoulhamadywone-dot/kora-music"
        BUNDLE_ID "com.diagnosticmusic.deesser"
        PLUGIN_MANUFACTURER_CODE Dgmk
        PLUGIN_CODE Dmds
        FORMATS ${DEESSER_FORMATS}
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        NEEDS_CURL TRUE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        VST3_CATEGORIES Fx Dynamics
        AU_MAIN_TYPE kAudioUnitType_Effect
        DESCRIPTION "Smart de-esser: sibilants, harsh highs and clarity, without muffling the voice")

    target_sources(DiagnosticDeesser PRIVATE
        src/plugin/PluginProcessor.cpp
        src/plugin/PluginEditor.cpp
        src/plugin/Updater.cpp
        src/ui/Style.cpp)

    target_compile_definitions(DiagnosticDeesser PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        DEESSER_VERSION="${DEESSER_REPORTED_VERSION}"
        DEESSER_UPDATE_REPO="abdoulhamadywone-dot/kora-music")

    if (DEESSER_BUILD_HOSTTEST)
        juce_add_console_app(deesser_hosttest PRODUCT_NAME "Deesser Host Test")
        target_sources(deesser_hosttest PRIVATE tests/HostSmokeTest.cpp)
        target_compile_definitions(deesser_hosttest PRIVATE
            JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
        if (MSVC)
            target_compile_options(deesser_hosttest PRIVATE /utf-8)
        endif()
        target_link_libraries(deesser_hosttest PRIVATE
            juce::juce_audio_processors juce::juce_gui_basics juce::juce_recommended_config_flags ${CMAKE_DL_LIBS})

        # interface test: opens the editor, turns the knobs and switches like a user, checks the
        # window, the size kept with the project, and saves a snapshot
        juce_add_console_app(deesser_flowtest PRODUCT_NAME "Deesser Flow Test")
        target_sources(deesser_flowtest PRIVATE
            tests/PluginFlowTest.cpp
            src/plugin/PluginProcessor.cpp
            src/plugin/PluginEditor.cpp
                src/plugin/Updater.cpp
            src/ui/Style.cpp)
        target_compile_definitions(deesser_flowtest PRIVATE
            JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1
            DEESSER_VERSION="${DEESSER_REPORTED_VERSION}"
            DEESSER_UPDATE_REPO="abdoulhamadywone-dot/kora-music"
            DEESSER_UPDATE_NO_AUTOCHECK=1
            DEESSER_UPDATE_NO_LAUNCH=1)
        if (MSVC)
            target_compile_options(deesser_flowtest PRIVATE /utf-8)
        endif()
        target_link_libraries(deesser_flowtest PRIVATE
            deesser_dsp juce::juce_audio_utils juce::juce_cryptography juce::juce_recommended_config_flags ${CMAKE_DL_LIBS})
    endif()

    if (MSVC)
        target_compile_options(DiagnosticDeesser PRIVATE /utf-8)
    else()
        target_compile_options(DiagnosticDeesser PRIVATE -Wno-float-equal)
    endif()

    target_link_libraries(DiagnosticDeesser
        PRIVATE
            deesser_dsp
            juce::juce_audio_utils
            juce::juce_cryptography
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
endif()
