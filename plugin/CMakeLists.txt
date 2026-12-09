include(FetchContent)
set(STANDEL_JUCE_TAG "8.0.17-security" CACHE STRING "JUCE git tag")
FetchContent_Declare(JUCE
  GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
  GIT_TAG ${STANDEL_JUCE_TAG}
  GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

set(STANDEL_FORMATS VST3 Standalone)
if(APPLE)
  list(APPEND STANDEL_FORMATS AU)
endif()

juce_add_plugin(Standel25L15
  COMPANY_NAME "Derick"
  BUNDLE_ID "com.derick.standel25l15"
  PLUGIN_MANUFACTURER_CODE Drck
  PLUGIN_CODE St25
  PRODUCT_NAME "Standel 25L15"
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS FALSE
  COPY_PLUGIN_AFTER_BUILD FALSE
  VST3_CATEGORIES Fx Distortion
  AU_MAIN_TYPE kAudioUnitType_Effect
  FORMATS ${STANDEL_FORMATS})

juce_add_binary_data(StandelFonts SOURCES
  fonts/ArchivoBlack-Regular.ttf
  fonts/Yellowtail-Regular.ttf)

target_sources(Standel25L15 PRIVATE PluginProcessor.cpp PluginEditor.cpp)
target_compile_definitions(Standel25L15 PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(Standel25L15
  PRIVATE standel_core StandelFonts juce::juce_audio_utils juce::juce_dsp
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Headless smoke test (optional)
option(STANDEL_BUILD_PLUGIN_TEST "Build the headless plugin smoke test" OFF)
if(STANDEL_BUILD_PLUGIN_TEST)
  juce_add_console_app(StandelPluginSmokeTest PRODUCT_NAME "StandelPluginSmokeTest")
  target_sources(StandelPluginSmokeTest PRIVATE PluginSmokeTest.cpp PluginProcessor.cpp PluginEditor.cpp)
  target_compile_definitions(StandelPluginSmokeTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(StandelPluginSmokeTest PRIVATE standel_core StandelFonts juce::juce_audio_utils juce::juce_dsp
    juce::juce_recommended_config_flags)
endif()
