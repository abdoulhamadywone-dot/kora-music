cmake_minimum_required(VERSION 3.22)

project(KoraVox VERSION 1.0.0 LANGUAGES C CXX)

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

# ------------------------------------------------------------------ DSP core (pure C++)
add_library(koravox_dsp STATIC src/dsp/Engine.cpp)
target_include_directories(koravox_dsp PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src/dsp
    ${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/signalsmith-stretch/include
    ${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/signalsmith-linear/include)
if (MSVC)
    # strict IEEE maths: the spectral code relies on inf/NaN-safe comparisons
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
endif()

# ------------------------------------------------------------------ Plugin
if (KORAVOX_BUILD_PLUGIN)
    include(FetchContent)
    set(FETCHCONTENT_QUIET OFF)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)

    set(KORAVOX_FORMATS VST3 Standalone)
    if (APPLE)
        list(APPEND KORAVOX_FORMATS AU)
    endif()

    juce_add_plugin(KoraVox
        PRODUCT_NAME "KoraVox Harmonizer"
        COMPANY_NAME "KoraVox Audio"
        COMPANY_WEBSITE "https://github.com"
        BUNDLE_ID "com.koravox.harmonizer"
        PLUGIN_MANUFACTURER_CODE Krvx
        PLUGIN_CODE Kvhz
        FORMATS ${KORAVOX_FORMATS}
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        VST3_CATEGORIES Fx Pitch\ Shift
        AU_MAIN_TYPE kAudioUnitType_MusicEffect
        DESCRIPTION "Vocal harmonizer, doubler, pitch correction and mixing chain")

    target_sources(KoraVox PRIVATE
        src/plugin/PluginProcessor.cpp
        src/plugin/PluginEditor.cpp
        src/plugin/Presets.cpp)

    target_compile_definitions(KoraVox PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        KORAVOX_VERSION="${PROJECT_VERSION}")

    if (MSVC)
        target_compile_options(KoraVox PRIVATE /utf-8)
    else()
        target_compile_options(KoraVox PRIVATE -Wno-float-equal)
    endif()

    target_link_libraries(KoraVox
        PRIVATE
            koravox_dsp
            juce::juce_audio_utils
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
endif()
