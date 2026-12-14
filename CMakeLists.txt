cmake_minimum_required(VERSION 3.22)
# Both have to be set before project(). Apple Silicon and Intel in one binary: -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Oldest macOS the binaries run on")
# Windows: the C++ runtime linked in, so the plugin needs no Visual C++ redistributable
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
project(WahLab VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Circuit simulation: no framework dependencies, shared by the plugin and the tools.
# One file per wah model in dsp/models/, listed in dsp/models/Models.cpp.
add_library(wahdsp STATIC
  dsp/DKCircuit.cpp
  dsp/Source.cpp
  dsp/Wah.cpp
  dsp/Measure.cpp
  dsp/models/Models.cpp
  dsp/models/GCB95.cpp
  dsp/models/V847.cpp
  dsp/models/Colorsound.cpp
  dsp/models/Boomerang.cpp
  dsp/models/BadHorsie2.cpp)
target_include_directories(wahdsp PUBLIC dsp)
set_target_properties(wahdsp PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(NOT MSVC)
  target_compile_options(wahdsp PRIVATE -Wall -Wextra)
endif()

add_executable(wahtool tools/wahtool.cpp)
target_link_libraries(wahtool PRIVATE wahdsp)
set_target_properties(wahtool PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)

option(WAHLAB_BUILD_PLUGIN "Build the JUCE plugin" ON)
if(WAHLAB_BUILD_PLUGIN)
  include(FetchContent)
  FetchContent_Declare(juce
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.7
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(juce)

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

  # Editor art, from plugin/art/<quality>/ (blender -b -P assets/pedal/build_pedal.py -- art
  # <quality>). release is what ships; preview renders in about a minute, for working on the pedal.
  set(WAHLAB_ART release CACHE STRING "Editor art to build in: release or preview")
  set_property(CACHE WAHLAB_ART PROPERTY STRINGS release preview)
  if(NOT WAHLAB_ART MATCHES "^(release|preview)$")
    message(FATAL_ERROR "WAHLAB_ART is release or preview, not '${WAHLAB_ART}'")
  endif()
  set(art_dir ${CMAKE_CURRENT_SOURCE_DIR}/plugin/art/${WAHLAB_ART})
  set(art_command "blender -b -P assets/pedal/build_pedal.py -- art ${WAHLAB_ART}")
  if(NOT EXISTS ${art_dir}/manifest.json)
    message(FATAL_ERROR "No ${WAHLAB_ART} art in plugin/art/${WAHLAB_ART}. Render it: ${art_command}")
  endif()
  # The manifest lists the files the art was rendered from, with their sha256: say when they changed.
  file(READ ${art_dir}/manifest.json art_manifest)
  string(JSON art_inputs ERROR_VARIABLE art_error GET "${art_manifest}" inputs)
  set(art_changed "")
  if(art_error)
    message(WARNING "The ${WAHLAB_ART} art does not record what it was rendered from, so it may not "
                    "match the pedal. Render it again: ${art_command}")
  else()
    string(JSON art_count LENGTH "${art_inputs}")
    math(EXPR art_last "${art_count} - 1")
    foreach(i RANGE ${art_last})
      string(JSON art_name MEMBER "${art_inputs}" ${i})
      string(JSON art_hash GET "${art_inputs}" ${art_name})
      set(art_file ${CMAKE_CURRENT_SOURCE_DIR}/assets/pedal/${art_name})
      set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${art_file})
      set(art_now "")
      if(EXISTS ${art_file})
        file(SHA256 ${art_file} art_now)
      endif()
      if(NOT art_now STREQUAL art_hash)
        list(APPEND art_changed ${art_name})
      endif()
    endforeach()
  endif()
  if(art_changed)
    list(JOIN art_changed ", " art_changed)
    message(WARNING "The ${WAHLAB_ART} art is out of date: ${art_changed} changed since it was rendered. "
                    "Render it again: ${art_command}")
  endif()
  file(GLOB WAHLAB_ART_FILES CONFIGURE_DEPENDS ${art_dir}/*)
  juce_add_binary_data(WahLabUI SOURCES ${WAHLAB_ART_FILES} assets/pedal/wahlab.svg)

  # The plugin's own sources, also built into editorshot.
  set(WAHLAB_PLUGIN_SOURCES
    plugin/PluginProcessor.cpp
    plugin/Parameters.cpp
    plugin/PedalInput.cpp
    plugin/PedalSetup.cpp
    plugin/DevTuning.cpp
    plugin/PluginEditor.cpp
    plugin/Art.cpp
    plugin/Controls.cpp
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
    PRIVATE wahdsp WahLabUI juce::juce_audio_utils juce::juce_dsp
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
    PRIVATE wahdsp WahLabUI juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags)
  set_target_properties(editorshot PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)
endif()
