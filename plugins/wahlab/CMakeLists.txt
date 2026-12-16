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
target_include_directories(wahtool PRIVATE ${PROJECT_SOURCE_DIR}/core/tools)
set_target_properties(wahtool PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)

if(PEDALLAB_BUILD_PLUGINS)
  juce_add_plugin(WahLab
    COMPANY_NAME "60 Cycle"
    BUNDLE_ID com.60cycle.WahLab  # the company name has a space, which a bundle ID can't
    PRODUCT_NAME "WahLab"
    PLUGIN_MANUFACTURER_CODE Crwh
    PLUGIN_CODE Gcb9  # with the manufacturer code, how hosts identify the plugin: never change
    FORMATS ${PEDALLAB_FORMATS}
    LV2URI urn:60cycle:WahLab  # how LV2 hosts identify the plugin: never change
    LV2_PLUGIN_CLASS FilterPlugin
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Filter
    NEEDS_CURL TRUE  # the update check on Linux (pedallab_add_lab)
    COPY_PLUGIN_AFTER_BUILD FALSE)

  pedallab_add_art(WahLab EXTRA assets/pedal/wahlab.svg)
  pedallab_add_lab(WahLab DSP wahdsp PLUGINTEST plugintest EDITORSHOT editorshot SOURCES
    plugin/PluginProcessor.cpp
    plugin/Parameters.cpp
    plugin/FactoryPresets.cpp
    plugin/PedalInput.cpp
    plugin/PedalSetup.cpp
    plugin/DevTuning.cpp
    plugin/PluginEditor.cpp
    plugin/Overlays.cpp
    plugin/ExpressionSettings.cpp
    plugin/DevPanel.cpp)
  # Link-time optimisation makes every link take minutes and gains nothing measurable
  # here (the DSP hot loop lives in wahdsp). Opt in for release builds only.
  option(WAHLAB_LTO "Link-time optimisation for the plugin (slow link)" OFF)
  if(WAHLAB_LTO AND NOT MSVC)
    target_compile_options(WahLab PRIVATE -flto=auto)
    target_link_options(WahLab PRIVATE -flto=auto)
  endif()
endif()
