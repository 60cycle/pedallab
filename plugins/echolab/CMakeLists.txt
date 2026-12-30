# EchoLab: analog echoes, each a nodal simulation of the real circuit round a model of its
# bucket-brigade chip or its tape.

# The echo engine on the core simulator: no framework dependencies, shared by the plugin and the
# tools. A file per circuit in dsp/models/, the models listed in dsp/models/Models.cpp.
pedallab_add_engine(echodsp TOOL echotool SOURCES
  dsp/Echo.cpp
  dsp/models/Models.cpp
  dsp/models/Dm2.cpp
  dsp/models/MemoryMan.cpp
  dsp/models/Echoplex.cpp)

if(PEDALLAB_BUILD_PLUGINS)
  pedallab_plugin_identity(EchoLab RELEASE_CODE Eclb DEV_CODE Ecld)
  juce_add_plugin(EchoLab
    COMPANY_NAME "60 Cycle"
    BUNDLE_ID ${LAB_BUNDLE_ID}
    PRODUCT_NAME "${LAB_PRODUCT_NAME}"  # "<Lab> Dev" unless PEDALLAB_DEV is off
    PLUGIN_MANUFACTURER_CODE ${PEDALLAB_MANUFACTURER_CODE}
    PLUGIN_CODE ${LAB_PLUGIN_CODE}  # with the manufacturer code, how hosts identify the plugin
    FORMATS ${PEDALLAB_FORMATS}
    LV2URI ${LAB_LV2URI}  # how LV2 hosts identify the plugin
    LV2_PLUGIN_CLASS DelayPlugin
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Delay
    NEEDS_CURL TRUE  # the update check on Linux (pedallab_add_lab)
    COPY_PLUGIN_AFTER_BUILD FALSE)

  pedallab_add_art(EchoLab)
  pedallab_add_lab(EchoLab DSP echodsp PLUGINTEST echoplugintest EDITORSHOT echoeditorshot SOURCES
    plugin/PluginProcessor.cpp
    plugin/Parameters.cpp
    plugin/FactoryPresets.cpp
    plugin/PluginEditor.cpp)
endif()
