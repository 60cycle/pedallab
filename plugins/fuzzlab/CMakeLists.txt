# FuzzLab: fuzz pedals, each a nodal simulation of the real circuit.

# The fuzz engine on the core simulator: no framework dependencies, shared by the plugin and
# the tools. A file per circuit in dsp/models/, the models listed in dsp/models/Models.cpp.
pedallab_add_engine(fuzzdsp TOOL fuzztool SOURCES
  dsp/Fuzz.cpp
  dsp/models/Models.cpp
  dsp/models/FuzzFace.cpp
  dsp/models/Rangemaster.cpp
  dsp/models/ToneBenderMk2.cpp
  dsp/models/BigMuff.cpp
  dsp/models/Octavia.cpp)

if(PEDALLAB_BUILD_PLUGINS)
  pedallab_plugin_identity(FuzzLab RELEASE_CODE Fzlb DEV_CODE Fzld)
  juce_add_plugin(FuzzLab
    COMPANY_NAME "60 Cycle"
    BUNDLE_ID ${LAB_BUNDLE_ID}
    PRODUCT_NAME "${LAB_PRODUCT_NAME}"  # "<Lab> Dev" unless PEDALLAB_DEV is off
    PLUGIN_MANUFACTURER_CODE Crwh  # WahLab's: one manufacturer for the family
    PLUGIN_CODE ${LAB_PLUGIN_CODE}  # with the manufacturer code, how hosts identify the plugin
    FORMATS ${PEDALLAB_FORMATS}
    LV2URI ${LAB_LV2URI}  # how LV2 hosts identify the plugin
    LV2_PLUGIN_CLASS DistortionPlugin
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE  # the volume pedal (PedalSetup.h)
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
