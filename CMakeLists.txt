cmake_minimum_required(VERSION 3.22)
project(Glitcher VERSION 1.0.0 LANGUAGES C CXX)

if(NOT WIN32)
    message(FATAL_ERROR "GLITCHER solo se compila para Windows x64 (VST3).")
endif()
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Se requiere una compilacion de 64 bits (-A x64).")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(GLITCHER_BUILD_TESTS "Compilar las pruebas" OFF)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.13
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(Glitcher
    PRODUCT_NAME "GLITCHER"
    COMPANY_NAME "ASTRAX"
    PLUGIN_MANUFACTURER_CODE Astx
    PLUGIN_CODE Gltc
    FORMATS VST3
    VST3_CATEGORIES Fx
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

juce_add_binary_data(GlitcherAssets SOURCES
    Assets/chassis.png
    Assets/indicator.png
    Assets/led_pink.png
    Assets/led_cyan.png)

set(GLITCHER_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Dsp/GlitchEngine.cpp)

target_sources(Glitcher PRIVATE ${GLITCHER_SOURCES})

target_compile_definitions(Glitcher PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Glitcher
    PRIVATE
        GlitcherAssets
        juce::juce_audio_processors
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(GLITCHER_BUILD_TESTS)
    juce_add_console_app(GlitcherTests)
    target_sources(GlitcherTests PRIVATE Tests/GlitcherTests.cpp ${GLITCHER_SOURCES})
    target_include_directories(GlitcherTests PRIVATE Source)
    target_compile_definitions(GlitcherTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(GlitcherTests PRIVATE
        GlitcherAssets
        juce::juce_audio_processors
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
endif()
