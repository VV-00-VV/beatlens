cmake_minimum_required(VERSION 3.22)
project(BeatLens VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(BEATLENS_BUILD_TESTS "Build headless analysis and URL tests" ON)
option(BEATLENS_BUILD_PLUGIN "Build the VST3 plugin target" ON)
set(BEATLENS_JUCE_URL "https://github.com/juce-framework/JUCE/archive/refs/tags/9.0.6.tar.gz" CACHE STRING "Pinned JUCE source archive")
set(BEATLENS_JUCE_SHA256 "103e6c9d5f17f19bc7b5485a890573609d326513aad4db6b045181f4936ef424" CACHE STRING "SHA256 of the JUCE archive")

include(FetchContent)
FetchContent_Declare(JUCE URL "${BEATLENS_JUCE_URL}" URL_HASH SHA256=${BEATLENS_JUCE_SHA256} DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
set(JUCE_BUILD_EXTRAS OFF CACHE BOOL "" FORCE)
set(JUCE_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
if(NOT BEATLENS_BUILD_PLUGIN)
    set(JUCE_MODULES_ONLY ON CACHE BOOL "" FORCE)
endif()
FetchContent_MakeAvailable(JUCE)

add_library(beatlens_core STATIC
    Source/AudioAnalysis.cpp
    Source/UrlValidation.cpp
    Source/DownloadService.cpp
    Source/ProcessRunner.cpp)
target_include_directories(beatlens_core PUBLIC Source)
target_compile_definitions(beatlens_core PUBLIC
    JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_MODULE_AVAILABLE_juce_core=1
    JUCE_MODULE_AVAILABLE_juce_audio_basics=1
    JUCE_MODULE_AVAILABLE_juce_audio_formats=1
    JUCE_MODULE_AVAILABLE_juce_events=1
    JUCE_MODULE_AVAILABLE_juce_dsp=1)
target_link_libraries(beatlens_core PUBLIC
    juce::juce_core juce::juce_audio_basics juce::juce_audio_formats juce::juce_events juce::juce_dsp
    juce::juce_recommended_warning_flags)
if(WIN32)
    target_link_libraries(beatlens_core PUBLIC advapi32)
endif()

if(BEATLENS_BUILD_PLUGIN)
    juce_add_plugin(BeatLens
        COMPANY_NAME "BeatLens"
        PLUGIN_MANUFACTURER_CODE BtLn
        PLUGIN_CODE BlYt
        FORMATS VST3
        PRODUCT_NAME "BeatLens"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        VST3_CATEGORIES Fx Analyzer)

    target_sources(BeatLens PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
    target_include_directories(BeatLens PRIVATE Source)
    target_compile_definitions(BeatLens PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)
    target_link_libraries(BeatLens PRIVATE
        beatlens_core
        juce::juce_audio_utils
        juce::juce_gui_extra
        juce::juce_dsp
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)
    juce_generate_juce_header(BeatLens)
endif()

if(BEATLENS_BUILD_TESTS)
    enable_testing()
    add_executable(beatlens_tests Tests/AnalysisTests.cpp)
    target_link_libraries(beatlens_tests PRIVATE beatlens_core)
    add_test(NAME beatlens_tests COMMAND beatlens_tests)
endif()
