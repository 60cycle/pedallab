# SpringLab: spring reverb units, each a nodal simulation of the real circuit around a model of
# the pan's springs.

# The reverb engine on the core simulator: no framework dependencies, shared by the plugin and
# the tools. A file per circuit in dsp/models/, the models listed in dsp/models/Models.cpp.
pedallab_add_engine(springdsp TOOL springtool SOURCES
  dsp/Reverb.cpp
  dsp/Tank.cpp
  dsp/models/Models.cpp
  dsp/models/Fender6G15.cpp
  dsp/models/Princeton.cpp)

if(PEDALLAB_BUILD_PLUGINS)
  pedallab_plugin_identity(SpringLab RELEASE_CODE Splb DEV_CODE Spld)
  juce_add_plugin(SpringLab
    COMPANY_NAME "60 Cycle"
    BUNDLE_ID ${LAB_BUNDLE_ID}
    PRODUCT_NAME "${LAB_PRODUCT_NAME}"  # "<Lab> Dev" unless PEDALLAB_DEV is off
    PLUGIN_MANUFACTURER_CODE ${PEDALLAB_MANUFACTURER_CODE}
    PLUGIN_CODE ${LAB_PLUGIN_CODE}  # with the manufacturer code, how hosts identify the plugin
    FORMATS ${PEDALLAB_FORMATS}
    LV2URI ${LAB_LV2URI}  # how LV2 hosts identify the plugin
    LV2_PLUGIN_CLASS ReverbPlugin
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Reverb
    NEEDS_CURL TRUE  # the update check on Linux (pedallab_add_lab)
    COPY_PLUGIN_AFTER_BUILD FALSE)

  pedallab_add_art(SpringLab)
  pedallab_add_lab(SpringLab DSP springdsp PLUGINTEST springplugintest EDITORSHOT springeditorshot SOURCES
    plugin/PluginProcessor.cpp
    plugin/Parameters.cpp
    plugin/FactoryPresets.cpp
    plugin/PluginEditor.cpp)
endif()
