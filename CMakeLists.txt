cmake_minimum_required(VERSION 3.22)

project(DiagnosticMusiqueEQ VERSION 2.0.0 LANGUAGES C CXX)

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

option(DEQ_BUILD_PLUGIN "Build the JUCE plugin" ON)
option(DEQ_BUILD_TESTS "Build the engine tests" ON)
option(DEQ_BUILD_HOSTTEST "Build the VST3 host smoke test (loads the built plugin like a DAW)" OFF)

# ------------------------------------------------------------------ engine (pure C++)
add_library(deq_dsp STATIC src/dsp/Eq.cpp src/dsp/Fft.cpp)
target_include_directories(deq_dsp PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src/dsp)
if (MSVC)
    target_compile_options(deq_dsp PRIVATE /O2 /fp:precise)
else()
    target_compile_options(deq_dsp PRIVATE -O3)
endif()

if (DEQ_BUILD_TESTS)
    add_executable(eq_tests tests/EqTest.cpp)
    target_link_libraries(eq_tests PRIVATE deq_dsp)
    enable_testing()
    add_test(NAME eq_tests COMMAND eq_tests)
endif()

# ------------------------------------------------------------------ plugin
if (DEQ_BUILD_PLUGIN)
    include(FetchContent)
    set(FETCHCONTENT_QUIET OFF)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW ON)
    # JUCE is fetched, patched (see cmake/PatchJuce.cmake), then added
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/PatchJuce.cmake)
    FetchContent_GetProperties(JUCE)
    if (NOT juce_POPULATED)
        FetchContent_Populate(JUCE)
    endif()
    dm_patch_juce("${juce_SOURCE_DIR}")
    dm_patch_juce_window("${juce_SOURCE_DIR}")
    add_subdirectory("${juce_SOURCE_DIR}" "${juce_BINARY_DIR}")

    set(DEQ_FORMATS VST3 Standalone)
    if (APPLE)
        list(APPEND DEQ_FORMATS AU)
    endif()

    # Version the plugin reports to the updater. Override only to test the update flow locally.
    if(DEFINED DEQ_TEST_VERSION)
        set(DEQ_REPORTED_VERSION "${DEQ_TEST_VERSION}")
    else()
        set(DEQ_REPORTED_VERSION "${PROJECT_VERSION}")
    endif()

    juce_add_plugin(DiagnosticEQ
        PRODUCT_NAME "Laabal"
        COMPANY_NAME "Diagnostic Music"
        COMPANY_WEBSITE "https://github.com"
        BUNDLE_ID "com.koravox.diagnosticeq"
        PLUGIN_MANUFACTURER_CODE Krvx
        PLUGIN_CODE Dmeq
        FORMATS ${DEQ_FORMATS}
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        NEEDS_CURL TRUE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        VST3_CATEGORIES Fx EQ
        AU_MAIN_TYPE kAudioUnitType_Effect
        DESCRIPTION "Parametric equaliser: 8 analog-matched bands, dynamic bands, mid/side, analyser")

    target_sources(DiagnosticEQ PRIVATE
        src/plugin/PluginProcessor.cpp
        src/plugin/PluginEditor.cpp
        src/plugin/Updater.cpp src/ui/Style.cpp)

    # the updater code is shared with Denoise: its DMD_* names are kept
    target_compile_definitions(DiagnosticEQ PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        DMD_VERSION="${DEQ_REPORTED_VERSION}"
        DMD_UPDATE_REPO="abdoulhamadywone-dot/kora-music"
        DMD_UPDATE_TAG_PREFIX="eq-v")

    if (MSVC)
        target_compile_options(DiagnosticEQ PRIVATE /utf-8)
    else()
        target_compile_options(DiagnosticEQ PRIVATE -Wno-float-equal)
    endif()

    target_link_libraries(DiagnosticEQ
        PRIVATE
            deq_dsp
            juce::juce_audio_utils
            juce::juce_cryptography
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)

    if (DEQ_BUILD_HOSTTEST)
        juce_add_console_app(eq_hosttest PRODUCT_NAME "Diagnostic EQ Host Test")
        target_sources(eq_hosttest PRIVATE tests/HostSmokeTest.cpp)
        target_compile_definitions(eq_hosttest PRIVATE
            JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
        if (MSVC)
            target_compile_options(eq_hosttest PRIVATE /utf-8)
        endif()
        target_link_libraries(eq_hosttest PRIVATE
            juce::juce_audio_processors juce::juce_gui_basics juce::juce_recommended_config_flags ${CMAKE_DL_LIBS})

        # the editor opened in-process, for a picture of the window
        juce_add_console_app(eq_uitest PRODUCT_NAME "Diagnostic EQ UI Test")
        target_sources(eq_uitest PRIVATE tests/UiSnapshot.cpp src/plugin/PluginProcessor.cpp src/plugin/PluginEditor.cpp src/plugin/Updater.cpp src/ui/Style.cpp)
        target_compile_definitions(eq_uitest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1
            DMD_VERSION="${DEQ_REPORTED_VERSION}" DMD_UPDATE_REPO="abdoulhamadywone-dot/kora-music" DMD_UPDATE_TAG_PREFIX="eq-v" DMD_UPDATE_NO_AUTOCHECK=1)
        if (MSVC)
            target_compile_options(eq_uitest PRIVATE /utf-8)
        endif()
        target_link_libraries(eq_uitest PRIVATE deq_dsp juce::juce_audio_utils juce::juce_cryptography juce::juce_recommended_config_flags ${CMAKE_DL_LIBS})
    endif()
endif()
