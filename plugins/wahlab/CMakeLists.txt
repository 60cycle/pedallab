# WahLab: six wah pedals, each a nodal simulation of the real circuit.

# The wah engine on the core simulator: no framework dependencies, shared by the plugin and
# the tools. One file per wah model in dsp/models/, listed in dsp/models/Models.cpp.
add_library(wahdsp STATIC
  dsp/Wah.cpp
  dsp/Measure.cpp
  dsp/models/Models.cpp
  dsp/models/GCB95.cpp
  dsp/models/V847.cpp
  dsp/models/Colorsound.cpp
  dsp/models/Boomerang.cpp
  dsp/models/BadHorsie2.cpp)
target_include_directories(wahdsp PUBLIC dsp)
target_link_libraries(wahdsp PUBLIC pedalcore)
set_target_properties(wahdsp PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(NOT MSVC)
  target_compile_options(wahdsp PRIVATE -Wall -Wextra)
endif()

add_executable(wahtool tools/wahtool.cpp)
target_link_libraries(wahtool PRIVATE wahdsp)
set_target_properties(wahtool PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)

if(PEDALLAB_BUILD_PLUGINS)
  juce_add_plugin(WahLab
    COMPANY_NAME "WahLab"
    PRODUCT_NAME "WahLab"
    PLUGIN_MANUFACTURER_CODE Crwh
    PLUGIN_CODE Gcb9  # with the manufacturer code, how hosts identify the plugin: never change
    FORMATS VST3 AU  # AU exists on macOS only; JUCE leaves it out elsewhere
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Filter
    COPY_PLUGIN_AFTER_BUILD FALSE)

  include(../../core/assets/pedal/Art.cmake)
  pedallab_add_art(WahLab EXTRA assets/pedal/wahlab.svg)

  # The plugin's own sources, also built into editorshot.
  set(WAHLAB_PLUGIN_SOURCES
    plugin/PluginProcessor.cpp
    plugin/Parameters.cpp
    plugin/PedalInput.cpp
    plugin/PedalSetup.cpp
    plugin/DevTuning.cpp
    plugin/PluginEditor.cpp
    plugin/Overlays.cpp
    plugin/SettingsPanel.cpp
    plugin/DevPanel.cpp)
  target_sources(WahLab PRIVATE ${WAHLAB_PLUGIN_SOURCES})
  target_compile_definitions(WahLab PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    # audio and image codecs the plugin never uses: smaller binaries, fewer licences to ship
    JUCE_USE_FLAC=0
    JUCE_USE_OGGVORBIS=0
    JUCE_USE_OPUS=0
    JUCE_USE_WEBP=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)
  target_link_libraries(WahLab
    PRIVATE wahdsp pedalplugin WahLabUI juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
  # Link-time optimisation makes every link take minutes and gains nothing measurable
  # here (the DSP hot loop lives in wahdsp). Opt in for release builds only.
  option(WAHLAB_LTO "Link-time optimisation for the plugin (slow link)" OFF)
  if(WAHLAB_LTO AND NOT MSVC)
    target_compile_options(WahLab PRIVATE -flto=auto)
    target_link_options(WahLab PRIVATE -flto=auto)
  endif()

  # End-to-end test host: loads the built VST3 like a DAW and checks it.
  juce_add_console_app(plugintest PRODUCT_NAME "plugintest")
  target_sources(plugintest PRIVATE tools/plugintest.cpp)
  target_compile_definitions(plugintest PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
  target_link_libraries(plugintest
    PRIVATE wahdsp juce::juce_audio_processors juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags)
  set_target_properties(plugintest PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)

  # Renders the editor to PNGs (one per model) for layout checks without a host.
  juce_add_console_app(editorshot PRODUCT_NAME "editorshot")
  target_sources(editorshot PRIVATE tools/editorshot.cpp ${WAHLAB_PLUGIN_SOURCES})
  target_compile_definitions(editorshot PRIVATE JucePlugin_Name="WahLab" JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
  target_link_libraries(editorshot
    PRIVATE wahdsp pedalplugin WahLabUI juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags)
  set_target_properties(editorshot PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)
endif()
