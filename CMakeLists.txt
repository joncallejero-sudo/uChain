cmake_minimum_required(VERSION 3.22)

project(uChain VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Windows: static C++ runtime, so the plugin loads even without the VC++ redistributable
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")
if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")
endif()

# ---------------------------------------------------------------------------
# JUCE: use a local copy if you pass -DJUCE_DIR=path, otherwise download it.
# ---------------------------------------------------------------------------
if(DEFINED JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.15
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

if(APPLE)
    set(UCHAIN_FORMATS VST3 AU)
else()
    set(UCHAIN_FORMATS VST3)
endif()

juce_add_plugin(uChain
    COMPANY_NAME                "Marcel JB"
    COMPANY_WEBSITE             ""
    BUNDLE_ID                   "com.marceljb.uchain"
    PLUGIN_MANUFACTURER_CODE    Mrjb
    PLUGIN_CODE                 Uchn
    FORMATS                     ${UCHAIN_FORMATS}
    PRODUCT_NAME                "uChain"
    DESCRIPTION                 "Vocal chain for Trap, Plug, Detroit and West Coast"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Fx Dynamics EQ
    AU_MAIN_TYPE                kAudioUnitType_Effect)

target_sources(uChain PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_include_directories(uChain PRIVATE Source)

target_compile_definitions(uChain PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

# UTF-8 source (accents in the Spanish tooltips)
if(MSVC)
    target_compile_options(uChain PRIVATE /utf-8)
endif()

target_link_libraries(uChain
    PRIVATE
        juce::juce_audio_processors
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Optional offline DSP test bench:  cmake -B build -DUCHAIN_BUILD_TESTS=ON
option(UCHAIN_BUILD_TESTS "Build the DSP test bench" OFF)
if(UCHAIN_BUILD_TESTS)
    add_executable(uchain_dsp_tests tests/test_dsp.cpp)
    target_include_directories(uchain_dsp_tests PRIVATE Source)
endif()
