cmake_minimum_required(VERSION 3.22)

# Potal - compressor (three models, microphone characters, softener)
project(DiagnosticMusiqueCompresseur VERSION 2.0.0 LANGUAGES C CXX)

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

option(COMPR_BUILD_PLUGIN "Build the JUCE plugin" ON)
option(COMPR_BUILD_TESTS "Build the offline DSP tests" ON)
option(COMPR_BUILD_HOSTTEST "Build the VST3 host test and the interface test" OFF)

# ------------------------------------------------------------------ DSP core (pure C++)
add_library(compresseur_dsp STATIC src/dsp/Deesser.cpp src/dsp/Comp.cpp)
target_include_directories(compresseur_dsp PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src/dsp)
if (MSVC)
    target_compile_options(compresseur_dsp PRIVATE /O2 /fp:precise /utf-8)
else()
    target_compile_options(compresseur_dsp PRIVATE -O3)
endif()

if (COMPR_BUILD_TESTS)
    # compresseur_tests [output folder] [voice.wav]: the DSP checks, on a synthetic singer with hisses and,
    # if given, on a real recording
    add_executable(compresseur_tests tests/CompTest.cpp)
    enable_testing()
    add_test(NAME compresseur_dsp_tests COMMAND compresseur_tests ${CMAKE_BINARY_DIR})
    target_link_libraries(compresseur_tests PRIVATE compresseur_dsp)
    if (MSVC)
        target_compile_options(compresseur_tests PRIVATE /utf-8)
    else()
        target_compile_options(compresseur_tests PRIVATE -O2)
    endif()
endif()

# ------------------------------------------------------------------ Plugin
if (COMPR_BUILD_PLUGIN)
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

    set(COMPR_FORMATS VST3 Standalone)
    if (APPLE)
        list(APPEND COMPR_FORMATS AU)
    endif()

    # Version the plugin reports to the updater. Override only to test the update flow locally.
    if(DEFINED COMPR_TEST_VERSION)
        set(COMPR_REPORTED_VERSION "${COMPR_TEST_VERSION}")
    else()
        set(COMPR_REPORTED_VERSION "${PROJECT_VERSION}")
    endif()

    juce_add_plugin(DiagnosticCompresseur
        PRODUCT_NAME "Potal"
        COMPANY_NAME "Diagnostic Music"
        COMPANY_WEBSITE "https://github.com/abdoulhamadywone-dot/kora-music"
        BUNDLE_ID "com.diagnosticmusic.compresseur"
        PLUGIN_MANUFACTURER_CODE Dgmk
        PLUGIN_CODE Dmcp
        FORMATS ${COMPR_FORMATS}
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        NEEDS_CURL TRUE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        VST3_CATEGORIES Fx Dynamics
        AU_MAIN_TYPE kAudioUnitType_Effect
        DESCRIPTION "Compressor with three models, microphone characters and a built-in softener")

    target_sources(DiagnosticCompresseur PRIVATE
        src/plugin/PluginProcessor.cpp
        src/plugin/PluginEditor.cpp
        src/plugin/Updater.cpp
        src/ui/Style.cpp)

    target_compile_definitions(DiagnosticCompresseur PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        COMPR_VERSION="${COMPR_REPORTED_VERSION}"
        COMPR_UPDATE_REPO="abdoulhamadywone-dot/kora-music")

    if (COMPR_BUILD_HOSTTEST)
        juce_add_console_app(compresseur_hosttest PRODUCT_NAME "Compresseur Host Test")
        target_sources(compresseur_hosttest PRIVATE tests/HostSmokeTest.cpp)
        target_compile_definitions(compresseur_hosttest PRIVATE
            JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
        if (MSVC)
            target_compile_options(compresseur_hosttest PRIVATE /utf-8)
        endif()
        target_link_libraries(compresseur_hosttest PRIVATE
            juce::juce_audio_processors juce::juce_gui_basics juce::juce_recommended_config_flags ${CMAKE_DL_LIBS})

        # interface test: opens the editor, turns the knobs and switches like a user, checks the
        # window, the size kept with the project, and saves a snapshot
        juce_add_console_app(compresseur_flowtest PRODUCT_NAME "Compresseur Flow Test")
        target_sources(compresseur_flowtest PRIVATE
            tests/PluginFlowTest.cpp
            src/plugin/PluginProcessor.cpp
            src/plugin/PluginEditor.cpp
                src/plugin/Updater.cpp
            src/ui/Style.cpp)
        target_compile_definitions(compresseur_flowtest PRIVATE
            JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1
            COMPR_VERSION="${COMPR_REPORTED_VERSION}"
            COMPR_UPDATE_REPO="abdoulhamadywone-dot/kora-music"
            COMPR_UPDATE_NO_AUTOCHECK=1
            COMPR_UPDATE_TEST_URL="http://127.0.0.1:47831/"
            COMPR_UPDATE_NO_LAUNCH=1)
        if (MSVC)
            target_compile_options(compresseur_flowtest PRIVATE /utf-8)
        endif()
        target_link_libraries(compresseur_flowtest PRIVATE
            compresseur_dsp juce::juce_audio_utils juce::juce_cryptography juce::juce_recommended_config_flags ${CMAKE_DL_LIBS})
    endif()

    if (MSVC)
        target_compile_options(DiagnosticCompresseur PRIVATE /utf-8)
    else()
        target_compile_options(DiagnosticCompresseur PRIVATE -Wno-float-equal)
    endif()

    target_link_libraries(DiagnosticCompresseur
        PRIVATE
            compresseur_dsp
            juce::juce_audio_utils
            juce::juce_cryptography
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
endif()
