# Groove EQ. Copyright (C) 2026 Funky New Media
# SPDX-License-Identifier: AGPL-3.0-only
# Free software, with no warranty: see LICENSE.
cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")   # named: the Homebrew cmake here is Intel, and would build Intel only
project(GrooveEQ VERSION 1.0.0 LANGUAGES C CXX)
set(EQ_FORMATS VST3)
if(APPLE)
    enable_language(OBJC OBJCXX)
    list(APPEND EQ_FORMATS AU)
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")   # Windows: nothing else to install beside it
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_subdirectory(JUCE)   # fetched by build.sh, pinned there

juce_add_plugin(GrooveEQ
    COMPANY_NAME "Funky New Media"
    BUNDLE_ID com.funkynewmedia.grooveeq
    PLUGIN_MANUFACTURER_CODE Funk
    PLUGIN_CODE Greq
    FORMATS ${EQ_FORMATS}
    PRODUCT_NAME "Groove EQ"
    VST3_CATEGORIES Fx EQ
    AU_MAIN_TYPE kAudioUnitType_Effect
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE)

juce_add_binary_data(EqFonts HEADER_NAME Fonts.h NAMESPACE fonts SOURCES Fonts/ChakraPetch-Medium.ttf Fonts/ChakraPetch-Bold.ttf Fonts/ChakraPetch-Italic.ttf)   # OFL: Fonts/OFL.txt

set(EQ_SOURCES Source/Processor.cpp Source/Editor.cpp)
set(EQ_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
set_source_files_properties(Source/Editor.cpp PROPERTIES COMPILE_DEFINITIONS "EQ_VERSION=\"${PROJECT_VERSION}\"")   # that file only: no rebuild of JUCE at each version

target_sources(GrooveEQ PRIVATE ${EQ_SOURCES})
target_compile_definitions(GrooveEQ PUBLIC ${EQ_DEFS})
target_link_libraries(GrooveEQ PRIVATE EqFonts juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# The dev tool: draws the panel to a PNG, or prints the measured response for tools/check.mjs. Never shipped.
juce_add_console_app(eqtool PRODUCT_NAME "eqtool")
set_target_properties(eqtool PROPERTIES EXCLUDE_FROM_ALL TRUE OSX_ARCHITECTURES arm64)   # this Mac only: half the compile
target_sources(eqtool PRIVATE tools/eqtool.cpp ${EQ_SOURCES})
target_compile_definitions(eqtool PRIVATE ${EQ_DEFS} JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(eqtool PRIVATE EqFonts juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
