# FuzzLab: fuzz pedals, each a nodal simulation of the real circuit.

# The fuzz engine on the core simulator: no framework dependencies, shared by the plugin and
# the tools. A file per circuit in dsp/models/, the models listed in dsp/models/Models.cpp.
add_library(fuzzdsp STATIC
  dsp/Fuzz.cpp
  dsp/models/Models.cpp
  dsp/models/FuzzFace.cpp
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
target_include_directories(fuzztool PRIVATE ${PROJECT_SOURCE_DIR}/core/tools)
set_target_properties(fuzztool PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)

if(PEDALLAB_BUILD_PLUGINS)
  juce_add_plugin(FuzzLab
    COMPANY_NAME "60 Cycle"
    BUNDLE_ID com.60cycle.FuzzLab  # the company name has a space, which a bundle ID can't
    PRODUCT_NAME "FuzzLab"
    PLUGIN_MANUFACTURER_CODE Crwh  # WahLab's: one manufacturer for the family
    PLUGIN_CODE Fzlb  # with the manufacturer code, how hosts identify the plugin: never change
    FORMATS ${PEDALLAB_FORMATS}
    LV2URI urn:60cycle:FuzzLab  # how LV2 hosts identify the plugin: never change
    LV2_PLUGIN_CLASS DistortionPlugin
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Distortion
    NEEDS_CURL TRUE  # the update check on Linux (pedallab_add_lab)
    COPY_PLUGIN_AFTER_BUILD FALSE)

  pedallab_add_art(FuzzLab)
  pedallab_add_lab(FuzzLab DSP fuzzdsp PLUGINTEST fuzzplugintest EDITORSHOT fuzzeditorshot SOURCES
    plugin/PluginProcessor.cpp
    plugin/Parameters.cpp
    plugin/FactoryPresets.cpp
    plugin/PluginEditor.cpp)
endif()
