cmake_minimum_required(VERSION 3.22)
project(NightScope VERSION 1.0.0)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)
juce_add_plugin(NightScope
  COMPANY_NAME "Based Audio"
  PRODUCT_NAME "NIGHTSCOPE"
  PLUGIN_MANUFACTURER_CODE Basd
  PLUGIN_CODE Scop
  BUNDLE_ID com.basedaudio.nightscope
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  MICROPHONE_PERMISSION_ENABLED TRUE
  FORMATS VST3 AU Standalone)
target_sources(NightScope PRIVATE Source/Plugin.cpp)
target_compile_definitions(NightScope PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(NightScope PRIVATE juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
