# WahLab: six wah pedals, each a nodal simulation of the real circuit.

# The wah engine on the core simulator: no framework dependencies, shared by the plugin and
# the tools. One file per wah model in dsp/models/, listed in dsp/models/Models.cpp.
pedallab_add_engine(wahdsp TOOL wahtool SOURCES
  dsp/Wah.cpp
  dsp/Measure.cpp
  dsp/models/Models.cpp
  dsp/models/GCB95.cpp
  dsp/models/V847.cpp
  dsp/models/Colorsound.cpp
  dsp/models/Boomerang.cpp
  dsp/models/BadHorsie2.cpp)

if(PEDALLAB_BUILD_PLUGINS)
  pedallab_plugin_identity(WahLab RELEASE_CODE Whlb DEV_CODE Wahd)
  juce_add_plugin(WahLab
    COMPANY_NAME "60 Cycle"
    BUNDLE_ID ${LAB_BUNDLE_ID}
    PRODUCT_NAME "${LAB_PRODUCT_NAME}"  # "<Lab> Dev" unless PEDALLAB_DEV is off
    PLUGIN_MANUFACTURER_CODE ${PEDALLAB_MANUFACTURER_CODE}
    PLUGIN_CODE ${LAB_PLUGIN_CODE}  # with the manufacturer code, how hosts identify the plugin
    FORMATS ${PEDALLAB_FORMATS}
    LV2URI ${LAB_LV2URI}  # how LV2 hosts identify the plugin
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
  pedallab_add_lab(WahLab DSP wahdsp PLUGINTEST wahplugintest EDITORSHOT waheditorshot SOURCES
    plugin/PluginProcessor.cpp
    plugin/Parameters.cpp
    plugin/FactoryPresets.cpp
    plugin/WahGuts.cpp
    plugin/PluginEditor.cpp
    plugin/Overlays.cpp
    plugin/WahGutsPanel.cpp)
endif()
