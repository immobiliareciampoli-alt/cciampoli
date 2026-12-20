cmake_minimum_required(VERSION 3.22)
project(CiapoDrums VERSION 0.2.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 7.0.12 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)
set(FORMATS VST3 Standalone)
if(APPLE)
  list(APPEND FORMATS AU)
endif()
set(DRUM_BANK "${CMAKE_CURRENT_SOURCE_DIR}/Generated/drumbank.bin")
if(NOT EXISTS "${DRUM_BANK}")
  message(FATAL_ERROR "Run Assets/prepare_bank.py before configuring")
endif()
file(GLOB DRUM_CHUNKS "${CMAKE_CURRENT_SOURCE_DIR}/Generated/drumbank_*.bin")
if(NOT DRUM_CHUNKS)
  message(FATAL_ERROR "Missing sample chunks: rerun prepare_bank.py")
endif()
juce_add_binary_data(CiapoDrumsSamples SOURCES ${DRUM_CHUNKS})
juce_add_plugin(CiapoDrums
  COMPANY_NAME "Ciapo"
  BUNDLE_ID "music.ciapo.drums"
  PLUGIN_MANUFACTURER_CODE Cipo
  PLUGIN_CODE CDrm
  FORMATS ${FORMATS}
  PRODUCT_NAME "Ciapo Drums"
  IS_SYNTH TRUE
  NEEDS_MIDI_INPUT TRUE
  NEEDS_MIDI_OUTPUT FALSE
  COPY_PLUGIN_AFTER_BUILD FALSE
  VST3_CATEGORIES Instrument Drum
  AU_MAIN_TYPE kAudioUnitType_MusicDevice)
juce_generate_juce_header(CiapoDrums)
target_sources(CiapoDrums PRIVATE Source/Plugin.cpp Source/DrumEngine.h)
target_compile_definitions(CiapoDrums PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(CiapoDrums PRIVATE CiapoDrumsSamples juce::juce_audio_utils juce::juce_audio_processors PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
add_executable(ciapo_engine_test Tests/test_engine.cpp)
enable_testing()
add_test(NAME drum-engine COMMAND ciapo_engine_test "${DRUM_BANK}")
