# FuzzLab: fuzz pedals, each a nodal simulation of the real circuit.

# The fuzz engine on the core simulator: no framework dependencies, shared by the plugin and
# the tools. One file per fuzz model in dsp/models/, listed in dsp/models/Models.cpp.
add_library(fuzzdsp STATIC
  dsp/Fuzz.cpp
  dsp/models/Models.cpp
  dsp/models/FuzzFaceSi.cpp
  dsp/models/FuzzFaceGe.cpp
  dsp/models/Rangemaster.cpp
  dsp/models/ToneBenderMk2.cpp
  dsp/models/BigMuff.cpp
  dsp/models/Octavia.cpp)
target_include_directories(fuzzdsp PUBLIC dsp)
target_link_libraries(fuzzdsp PUBLIC pedalcore)
set_target_properties(fuzzdsp PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(NOT MSVC)
  target_compile_options(fuzzdsp PRIVATE -Wall -Wextra)
endif()

add_executable(fuzztool tools/fuzztool.cpp)
target_link_libraries(fuzztool PRIVATE fuzzdsp)
set_target_properties(fuzztool PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)

if(PEDALLAB_BUILD_PLUGINS)
  juce_add_plugin(FuzzLab
    COMPANY_NAME "PedalLab"
    PRODUCT_NAME "FuzzLab"
    PLUGIN_MANUFACTURER_CODE Crwh  # WahLab's: one manufacturer for the family
    PLUGIN_CODE Fzlb  # with the manufacturer code, how hosts identify the plugin: never change
    FORMATS VST3 AU  # AU exists on macOS only; JUCE leaves it out elsewhere
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Distortion
    COPY_PLUGIN_AFTER_BUILD FALSE)

  include(../../core/assets/pedal/Art.cmake)
  pedallab_add_art(FuzzLab)

  # The plugin's own sources, also built into fuzzeditorshot.
  set(FUZZLAB_PLUGIN_SOURCES
    plugin/PluginProcessor.cpp
    plugin/Parameters.cpp
    plugin/PluginEditor.cpp
    plugin/DevTuning.cpp
    plugin/DevPanel.cpp)
  target_sources(FuzzLab PRIVATE ${FUZZLAB_PLUGIN_SOURCES})
  target_compile_definitions(FuzzLab PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    # audio and image codecs the plugin never uses: smaller binaries, fewer licences to ship
    JUCE_USE_FLAC=0
    JUCE_USE_OGGVORBIS=0
    JUCE_USE_OPUS=0
    JUCE_USE_WEBP=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)
  target_link_libraries(FuzzLab
    PRIVATE fuzzdsp pedalplugin FuzzLabUI juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

  # End-to-end test host: loads the built VST3 like a DAW and checks it.
  juce_add_console_app(fuzzplugintest PRODUCT_NAME "fuzzplugintest")
  target_sources(fuzzplugintest PRIVATE tools/plugintest.cpp)
  target_compile_definitions(fuzzplugintest PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
  target_link_libraries(fuzzplugintest
    PRIVATE fuzzdsp juce::juce_audio_processors juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags)
  set_target_properties(fuzzplugintest PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)

  # Renders the editor to PNGs (one per model, fuzz on and off) for layout checks without a host.
  juce_add_console_app(fuzzeditorshot PRODUCT_NAME "fuzzeditorshot")
  target_sources(fuzzeditorshot PRIVATE tools/editorshot.cpp ${FUZZLAB_PLUGIN_SOURCES})
  target_compile_definitions(fuzzeditorshot PRIVATE JucePlugin_Name="FuzzLab" JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
  target_link_libraries(fuzzeditorshot
    PRIVATE fuzzdsp pedalplugin FuzzLabUI juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags)
  set_target_properties(fuzzeditorshot PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)
endif()
