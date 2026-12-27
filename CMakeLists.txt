cmake_minimum_required(VERSION 3.22)
# macOS: universal binary (Apple Silicon + Intel). Must be set before project(); ignored elsewhere.
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
project(Echoform VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
  add_compile_options(/utf-8)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# JUCE: either -DJUCE_DIR=/path/to/JUCE or fetched automatically
if(DEFINED JUCE_DIR)
  add_subdirectory(${JUCE_DIR} JUCE)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

option(ECHOFORM_BUILD_TESTS "Build headless engine tests" ON)

juce_add_plugin(Echoform
  COMPANY_NAME "CELL Audio"
  COMPANY_WEBSITE "https://example.invalid"
  BUNDLE_ID "audio.echoform.synth"
  PLUGIN_MANUFACTURER_CODE Echf
  PLUGIN_CODE Ecf1
  FORMATS VST3 Standalone
  PRODUCT_NAME "CELL"
  IS_SYNTH TRUE
  NEEDS_MIDI_INPUT TRUE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS FALSE
  VST3_CATEGORIES Instrument Synth Sampler
  COPY_PLUGIN_AFTER_BUILD FALSE)

set(ECHOFORM_DSP_SOURCES
  Source/Params.cpp
  Source/SynthEngine.cpp
  Source/SamplerEngine.cpp
  Source/Effects.cpp
  Source/SoundMatcher.cpp
  Source/Presets.cpp
  Source/BassEngine.cpp
  Source/SampleLibrary.cpp
  Source/Wavetable.cpp)

target_sources(Echoform PRIVATE
  ${ECHOFORM_DSP_SOURCES}
  Source/PluginProcessor.cpp
  Source/PluginEditor.cpp
  Source/UiComponents.cpp
  Source/CrtScreen.cpp)

set(ECHOFORM_DEFS
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_DISPLAY_SPLASH_SCREEN=0
  JUCE_USE_MP3AUDIOFORMAT=1
  JUCE_USE_FLAC=1
  JUCE_USE_OGGVORBIS=1)

target_compile_definitions(Echoform PUBLIC ${ECHOFORM_DEFS})

# UI fonts (SIL Open Font License, see Resources/Fonts/OFL-*.txt)
juce_add_binary_data(EchoformFonts NAMESPACE CellFonts SOURCES
  Resources/Fonts/ChakraPetch-Medium.ttf
  Resources/Fonts/ChakraPetch-SemiBold.ttf
  Resources/Fonts/ChakraPetch-Bold.ttf
  Resources/Fonts/ShareTechMono-Regular.ttf
  Resources/Fonts/BarlowSemiCondensed-Medium.ttf
  Resources/Fonts/BarlowSemiCondensed-SemiBold.ttf
  Resources/Fonts/BarlowSemiCondensed-Bold.ttf)
set_target_properties(EchoformFonts PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_link_libraries(Echoform
  PRIVATE juce::juce_audio_utils juce::juce_dsp EchoformFonts
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

if(ECHOFORM_BUILD_TESTS)
  juce_add_console_app(EchoformTests PRODUCT_NAME "EchoformTests")
  target_sources(EchoformTests PRIVATE Tests/EngineTests.cpp ${ECHOFORM_DSP_SOURCES} Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/UiComponents.cpp Source/CrtScreen.cpp)
  target_compile_definitions(EchoformTests PRIVATE ${ECHOFORM_DEFS} JucePlugin_Name="CELL" ECHOFORM_TEST_BUILD=1 JUCE_MODAL_LOOPS_PERMITTED=1
    JucePlugin_IsSynth=1 JucePlugin_WantsMidiInput=1 JucePlugin_ProducesMidiOutput=0 JucePlugin_IsMidiEffect=0)
  target_link_libraries(EchoformTests PRIVATE EchoformFonts juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
endif()

# Dauertest-Host: lädt CELL.vst3 wie eine DAW und testet stundenlang (Tools/SoakHost)
option(ECHOFORM_BUILD_SOAK "Build the CellSoak VST3 soak-test host" OFF)
if(ECHOFORM_BUILD_SOAK)
  juce_add_console_app(CellSoak PRODUCT_NAME "CellSoak")
  target_sources(CellSoak PRIVATE Tools/SoakHost/SoakMain.cpp)
  target_compile_definitions(CellSoak PRIVATE
    JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_AU=0 JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
  target_link_libraries(CellSoak PRIVATE juce::juce_audio_processors juce::juce_audio_utils juce::juce_gui_extra
    juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()
