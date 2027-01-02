cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
project(Songstarter VERSION 0.2.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
  add_compile_options(/utf-8)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
set(CELL ${CMAKE_CURRENT_SOURCE_DIR}/..)     # CELL's sources are used as they are, never changed from here

include(FetchContent)
if(DEFINED JUCE_DIR)
  add_subdirectory(${JUCE_DIR} JUCE)
else()
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE
    PATCH_COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/PatchJuce.cmake)
  FetchContent_MakeAvailable(JUCE)
endif()
if(NOT DEFINED RUBBERBAND_DIR)
  FetchContent_Declare(rubberband GIT_REPOSITORY https://github.com/breakfastquay/rubberband.git GIT_TAG 4b373f4502b64ce33aaceb7a6b1fe6283e070715)
  FetchContent_MakeAvailable(rubberband)
  set(RUBBERBAND_DIR ${rubberband_SOURCE_DIR})
endif()

# Rubber Band (GPL v2 or later), time stretching and pitch shifting
add_library(RubberBand STATIC ${RUBBERBAND_DIR}/single/RubberBandSingle.cpp)
target_include_directories(RubberBand PUBLIC ${RUBBERBAND_DIR})
set_target_properties(RubberBand PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(NOT MSVC)
  target_compile_options(RubberBand PRIVATE -O3 -w)
endif()
if(APPLE)
  target_link_libraries(RubberBand PUBLIC "-framework Accelerate")
endif()

juce_add_binary_data(SongstarterData NAMESPACE SongstarterData HEADER_NAME SongstarterData.h SOURCES Resources/basicpitch.bin)
set_target_properties(SongstarterData PROPERTIES POSITION_INDEPENDENT_CODE ON)

set(CORE Source/Core/Common.cpp Source/Core/Transcriber.cpp Source/Core/Analysis.cpp Source/Core/Stretch.cpp Source/Core/Sculptor.cpp Source/Core/Glide.cpp Source/Core/Rhythm.cpp Source/Core/Model.cpp
  Source/Core/Renderer.cpp Source/Core/Engine.cpp Source/Core/Separator.cpp Source/Params.cpp Source/Processor.cpp Source/Library.cpp Source/Cloner.cpp)
set(UI Source/Ui/Editor.cpp Source/Ui/Look.cpp)
set(DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_USE_MP3AUDIOFORMAT=1 JUCE_USE_FLAC=1 JUCE_USE_OGGVORBIS=1)

# all of CELL as a library: its presets and its sound matcher make the single sounds, its look is the look of Songstarter
juce_add_binary_data(SongstarterFonts NAMESPACE SongstarterFonts HEADER_NAME SongstarterFonts.h SOURCES Resources/Fonts/Roboto-Regular.ttf Resources/Fonts/Roboto-Medium.ttf)
set_target_properties(SongstarterFonts PROPERTIES POSITION_INDEPENDENT_CODE ON)
juce_add_binary_data(CellFontData NAMESPACE CellFonts SOURCES
  ${CELL}/Resources/Fonts/ChakraPetch-Medium.ttf ${CELL}/Resources/Fonts/ChakraPetch-SemiBold.ttf ${CELL}/Resources/Fonts/ChakraPetch-Bold.ttf ${CELL}/Resources/Fonts/ShareTechMono-Regular.ttf
  ${CELL}/Resources/Fonts/BarlowSemiCondensed-Medium.ttf ${CELL}/Resources/Fonts/BarlowSemiCondensed-SemiBold.ttf ${CELL}/Resources/Fonts/BarlowSemiCondensed-Bold.ttf)
juce_add_binary_data(CellPresetData NAMESPACE CellLibrary HEADER_NAME CellLibrary.h SOURCES ${CELL}/Resources/Library/factory.json)
set_target_properties(CellFontData CellPresetData PROPERTIES POSITION_INDEPENDENT_CODE ON)
file(GLOB CELL_SOURCES ${CELL}/Source/*.cpp)
set_source_files_properties(${CELL_SOURCES} PROPERTIES COMPILE_DEFINITIONS "createPluginFilter=createCellFilter")
set(CORE_LIBS RubberBand SongstarterData SongstarterFonts CellFontData CellPresetData juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)

juce_add_plugin(Songstarter COMPANY_NAME "Redline Rig" COMPANY_WEBSITE "https://example.invalid" BUNDLE_ID "audio.echoform.songstarter" PLUGIN_MANUFACTURER_CODE Echf PLUGIN_CODE Sgs1
  FORMATS VST3 Standalone PRODUCT_NAME "Songstarter" IS_SYNTH TRUE NEEDS_MIDI_INPUT TRUE NEEDS_MIDI_OUTPUT FALSE IS_MIDI_EFFECT FALSE EDITOR_WANTS_KEYBOARD_FOCUS FALSE VST3_CATEGORIES Instrument Sampler Drum COPY_PLUGIN_AFTER_BUILD FALSE)
target_sources(Songstarter PRIVATE ${CORE} ${UI} ${CELL_SOURCES})
target_compile_definitions(Songstarter PUBLIC ${DEFS})
target_link_libraries(Songstarter PRIVATE RubberBand SongstarterData SongstarterFonts CellFontData CellPresetData juce::juce_audio_utils juce::juce_dsp PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

option(SONGSTARTER_BUILD_TESTS "Build the headless tests" ON)
if(SONGSTARTER_BUILD_TESTS)
  juce_add_console_app(CoreTests PRODUCT_NAME "CoreTests")
  target_sources(CoreTests PRIVATE Tests/CoreTests.cpp ${CORE} ${UI} ${CELL_SOURCES})
  target_compile_definitions(CoreTests PRIVATE ${DEFS} SONGSTARTER_NO_ENTRY=1 JucePlugin_Name="CELL" ECHOFORM_TEST_BUILD=1 JUCE_MODAL_LOOPS_PERMITTED=1
    JucePlugin_IsSynth=1 JucePlugin_WantsMidiInput=1 JucePlugin_ProducesMidiOutput=0 JucePlugin_IsMidiEffect=0)
  target_link_libraries(CoreTests PRIVATE ${CORE_LIBS})
endif()
