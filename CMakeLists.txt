cmake_minimum_required(VERSION 3.22)

project(DiagnosticMusiqueDenoise VERSION 1.2.2 LANGUAGES C CXX)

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

option(DMD_BUILD_PLUGIN "Build the JUCE plugin" ON)
option(DMD_BUILD_TESTS "Build the offline DSP tests" ON)
option(DMD_BUILD_HOSTTEST "Build the VST3 host smoke test (loads the built plugin like a DAW)" OFF)

# ------------------------------------------------------------------ DSP core (pure C++)
add_library(dmd_dsp STATIC
    src/dsp/Fft.cpp
    src/dsp/BleedCanceller.cpp
    src/dsp/NoiseTracker.cpp
    src/dsp/Analyzer.cpp
    src/dsp/SoundClassifier.cpp
    src/dsp/Engine.cpp)
target_include_directories(dmd_dsp PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src/dsp)
find_package(Threads REQUIRED)
target_link_libraries(dmd_dsp PUBLIC Threads::Threads)
if (MSVC)
    target_compile_options(dmd_dsp PRIVATE /O2 /fp:precise)
else()
    target_compile_options(dmd_dsp PRIVATE -O3)
endif()

if (DMD_BUILD_TESTS)
    add_executable(dmd_tests tests/DenoiseTest.cpp)
    enable_testing()
    add_test(NAME dmd_dsp_tests COMMAND dmd_tests ${CMAKE_BINARY_DIR})
    target_link_libraries(dmd_tests PRIVATE dmd_dsp)
    if (NOT MSVC)
        target_compile_options(dmd_tests PRIVATE -O2)
    endif()
    # developer tool: process a real recording, e.g. dmd_render voice.wav out.wav noise=12 gate=18
    add_executable(dmd_render tests/RenderFile.cpp)
    target_link_libraries(dmd_render PRIVATE dmd_dsp)
    # developer tool: list the sounds recognised in a recording
    add_executable(dmd_classify tests/ClassifyFile.cpp)
    target_link_libraries(dmd_classify PRIVATE dmd_dsp)
    target_compile_definitions(dmd_tests PRIVATE DMD_MODEL_FILE="${CMAKE_CURRENT_SOURCE_DIR}/resources/yamnet-int8.bin")
    target_compile_definitions(dmd_render PRIVATE DMD_MODEL_FILE="${CMAKE_CURRENT_SOURCE_DIR}/resources/yamnet-int8.bin")
endif()

# ------------------------------------------------------------------ Plugin
if (DMD_BUILD_PLUGIN)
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

    set(DMD_FORMATS VST3 Standalone)
    if (APPLE)
        list(APPEND DMD_FORMATS AU)
    endif()

    # Version the plugin reports to the updater. Override only to test the update flow locally.
    if(DEFINED DMD_TEST_VERSION)
        set(DMD_REPORTED_VERSION "${DMD_TEST_VERSION}")
    else()
        set(DMD_REPORTED_VERSION "${PROJECT_VERSION}")
    endif()

    # the sound recogniser's weights (YAMNet, Apache 2.0) are built into the plug-in: it works
    # without internet and in offline renders
    juce_add_binary_data(dmd_model_data HEADER_NAME DmdModelData.h NAMESPACE DmdModelData
        SOURCES resources/yamnet-int8.bin)
    set_target_properties(dmd_model_data PROPERTIES POSITION_INDEPENDENT_CODE ON)

    juce_add_plugin(DiagnosticDenoise
        PRODUCT_NAME "Diagnostic Musique Denoise"
        COMPANY_NAME "Diagnostic Music"
        COMPANY_WEBSITE "https://github.com"
        BUNDLE_ID "com.koravox.diagnosticdenoise"
        PLUGIN_MANUFACTURER_CODE Krvx
        PLUGIN_CODE Dmdn
        FORMATS ${DMD_FORMATS}
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        NEEDS_CURL TRUE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        VST3_CATEGORIES Fx Restoration
        AU_MAIN_TYPE kAudioUnitType_Effect
        DESCRIPTION "Vocal clean-up: analyses a recording, recognises the sounds around the voice and removes what you tick")

    target_sources(DiagnosticDenoise PRIVATE
        src/plugin/PluginProcessor.cpp
        src/plugin/PluginEditor.cpp
        src/ui/Style.cpp
        src/plugin/Updater.cpp)

    target_compile_definitions(DiagnosticDenoise PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        DMD_VERSION="${DMD_REPORTED_VERSION}"
        DMD_UPDATE_REPO="abdoulhamadywone-dot/kora-music"
        DMD_UPDATE_TAG_PREFIX="denoise-v")

    if (DMD_BUILD_HOSTTEST)
        juce_add_console_app(dmd_hosttest PRODUCT_NAME "Diagnostic Denoise Host Test")
        target_sources(dmd_hosttest PRIVATE tests/HostSmokeTest.cpp)
        target_compile_definitions(dmd_hosttest PRIVATE
            JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
        target_link_libraries(dmd_hosttest PRIVATE
            juce::juce_audio_processors juce::juce_gui_basics juce::juce_recommended_config_flags ${CMAKE_DL_LIBS})

        # the diagnostic driven from the plug-in window (processor + editor built in)
        juce_add_console_app(dmd_flowtest PRODUCT_NAME "Diagnostic Denoise Flow Test")
        target_sources(dmd_flowtest PRIVATE
            tests/PluginFlowTest.cpp
            src/plugin/PluginProcessor.cpp
            src/plugin/PluginEditor.cpp
            src/ui/Style.cpp
            src/plugin/Updater.cpp)
        target_compile_definitions(dmd_flowtest PRIVATE
            JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1
            DMD_VERSION="${DMD_REPORTED_VERSION}"
            DMD_UPDATE_REPO="abdoulhamadywone-dot/kora-music"
            DMD_UPDATE_TAG_PREFIX="denoise-v"
            DMD_UPDATE_NO_AUTOCHECK=1)
        if (MSVC)
            target_compile_options(dmd_flowtest PRIVATE /utf-8)
        endif()
        target_link_libraries(dmd_flowtest PRIVATE
            dmd_dsp dmd_model_data juce::juce_audio_utils juce::juce_cryptography juce::juce_recommended_config_flags ${CMAKE_DL_LIBS})
    endif()

    if (MSVC)
        target_compile_options(DiagnosticDenoise PRIVATE /utf-8)
    else()
        target_compile_options(DiagnosticDenoise PRIVATE -Wno-float-equal)
    endif()

    target_link_libraries(DiagnosticDenoise
        PRIVATE
            dmd_dsp
            dmd_model_data
            juce::juce_audio_utils
            juce::juce_cryptography
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
endif()
