# PhaseLab: phasers, each a nodal simulation of the real circuit, its LFO included.

# The phaser engine on the core simulator: no framework dependencies, shared by the plugin and
# the tools. A file per circuit in dsp/models/, the models listed in dsp/models/Models.cpp.
add_library(phasedsp STATIC
  dsp/Phaser.cpp
  dsp/models/Models.cpp
  dsp/models/Phase90.cpp
  dsp/models/Phase45.cpp
  dsp/models/UniVibe.cpp
  dsp/models/SmallStone.cpp
  dsp/models/Tremulator.cpp)
target_include_directories(phasedsp PUBLIC dsp)
target_link_libraries(phasedsp PUBLIC pedalcore)
set_target_properties(phasedsp PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(NOT MSVC)
  target_compile_options(phasedsp PRIVATE -Wall -Wextra)
endif()

add_executable(phasetool tools/phasetool.cpp)
target_link_libraries(phasetool PRIVATE phasedsp)
target_include_directories(phasetool PRIVATE ${PROJECT_SOURCE_DIR}/core/tools)
set_target_properties(phasetool PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)

if(PEDALLAB_BUILD_PLUGINS)
  juce_add_plugin(PhaseLab
    COMPANY_NAME "60 Cycle"
    BUNDLE_ID com.60cycle.PhaseLab  # the company name has a space, which a bundle ID can't
    PRODUCT_NAME "PhaseLab"
    PLUGIN_MANUFACTURER_CODE Crwh  # WahLab's: one manufacturer for the family
    PLUGIN_CODE Phlb  # with the manufacturer code, how hosts identify the plugin: never change
    FORMATS ${PEDALLAB_FORMATS}
    LV2URI urn:60cycle:PhaseLab  # how LV2 hosts identify the plugin: never change
    LV2_PLUGIN_CLASS PhaserPlugin
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE  # the speed pedal (PedalSetup.h)
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Modulation
    NEEDS_CURL TRUE  # the update check on Linux (pedallab_add_lab)
    COPY_PLUGIN_AFTER_BUILD FALSE)

  pedallab_add_art(PhaseLab)
  pedallab_add_lab(PhaseLab DSP phasedsp PLUGINTEST phaseplugintest EDITORSHOT phaseeditorshot SOURCES
    plugin/PluginProcessor.cpp
    plugin/Parameters.cpp
    plugin/FactoryPresets.cpp
    plugin/PluginEditor.cpp
    plugin/SweepMeter.cpp)
endif()
