cmake_minimum_required(VERSION 3.22)
# Both have to be set before project(). Apple Silicon and Intel in one binary: -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Oldest macOS the binaries run on")
# Windows: the C++ runtime linked in, so the plugin needs no Visual C++ redistributable
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
project(PedalLab VERSION 0.2.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# The engines (pedalcore and each lab's library) are position-independent code: they end up in the
# plugins' shared objects. There GCC takes it that another library could replace any of their
# functions that is not inline when the plugin is loaded: it inlines none of them into another and
# calls each through the PLT, even from its own source file. None is ever replaced, and
# -fno-semantic-interposition says so, where the compiler knows the flag (GCC and Clang; MSVC has
# no such rule). The same output, for less CPU.
include(CheckCXXCompilerFlag)
check_cxx_compiler_flag(-fno-semantic-interposition PEDALLAB_HAS_NO_SEMANTIC_INTERPOSITION)

# The circuit simulator every plugin is built on: no framework dependencies.
add_library(pedalcore STATIC
  core/dsp/DKCircuit.cpp
  core/dsp/Source.cpp)
target_include_directories(pedalcore PUBLIC core/dsp)
set_target_properties(pedalcore PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(NOT MSVC)
  target_compile_options(pedalcore PRIVATE -Wall -Wextra)
endif()
# GCC would warn that a function hands on a Quad (core/dsp/Lanes.h) another way in a build for AVX. All
# of those are inlined.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  target_compile_options(pedalcore PRIVATE -Wno-psabi)
endif()
if(PEDALLAB_HAS_NO_SEMANTIC_INTERPOSITION)
  target_compile_options(pedalcore PRIVATE -fno-semantic-interposition)
endif()

# A lab's engine on the simulator, no framework dependencies either: the static library <dsp>,
# with the lab's dsp/ to include, shared by its plugin and its tools; and its command-line tool
# <tool> (tools/<tool>.cpp, helpers in core/tools/) in build/tools/.
#
#   pedallab_add_engine(<dsp> TOOL <tool> SOURCES <file>...)
function(pedallab_add_engine dsp)
  cmake_parse_arguments(ENGINE "" "TOOL" "SOURCES" ${ARGN})
  add_library(${dsp} STATIC ${ENGINE_SOURCES})
  target_include_directories(${dsp} PUBLIC dsp)
  target_link_libraries(${dsp} PUBLIC pedalcore)
  set_target_properties(${dsp} PROPERTIES POSITION_INDEPENDENT_CODE ON)
  if(NOT MSVC)
    target_compile_options(${dsp} PRIVATE -Wall -Wextra)
  endif()
  if(PEDALLAB_HAS_NO_SEMANTIC_INTERPOSITION)
    target_compile_options(${dsp} PRIVATE -fno-semantic-interposition)
  endif()

  add_executable(${ENGINE_TOOL} tools/${ENGINE_TOOL}.cpp)
  target_link_libraries(${ENGINE_TOOL} PRIVATE ${dsp})
  target_include_directories(${ENGINE_TOOL} PRIVATE ${PROJECT_SOURCE_DIR}/core/tools)
  set_target_properties(${ENGINE_TOOL} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)
endfunction()

option(PEDALLAB_BUILD_PLUGINS "Build the JUCE plugins (off: only the simulators and their tools)" ON)
if(PEDALLAB_BUILD_PLUGINS)
  include(FetchContent)
  FetchContent_Declare(juce
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.7
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(juce)
  # The art is JPEG XL (core/assets/pedal/export_art.py), which JUCE cannot read: libjxl's decoder,
  # static, with the submodules it builds from. Only the decoder and its threads are built
  # (EXCLUDE_FROM_ALL), none of libjxl's tools.
  foreach(off JPEGXL_ENABLE_TOOLS JPEGXL_ENABLE_DOXYGEN JPEGXL_ENABLE_MANPAGES JPEGXL_ENABLE_BENCHMARK
      JPEGXL_ENABLE_EXAMPLES JPEGXL_ENABLE_JNI JPEGXL_ENABLE_SJPEG JPEGXL_ENABLE_OPENEXR
      JPEGXL_ENABLE_TRANSCODE_JPEG JPEGXL_ENABLE_FUZZERS JPEGXL_ENABLE_DEVTOOLS JPEGXL_ENABLE_TCMALLOC
      JPEGXL_BUNDLE_LIBPNG BUILD_TESTING HWY_ENABLE_TESTS HWY_ENABLE_EXAMPLES HWY_ENABLE_CONTRIB
      HWY_ENABLE_INSTALL)
    set(${off} OFF CACHE INTERNAL "")
  endforeach()
  set(BUILD_SHARED_LIBS OFF CACHE INTERNAL "")
  FetchContent_Declare(libjxl
    GIT_REPOSITORY https://github.com/libjxl/libjxl.git
    GIT_TAG v0.13.0
    GIT_SHALLOW TRUE
    GIT_SUBMODULES third_party/highway third_party/brotli third_party/skcms
    EXCLUDE_FROM_ALL)
  FetchContent_MakeAvailable(libjxl)
  set_target_properties(jxl_dec jxl_threads PROPERTIES POSITION_INDEPENDENT_CODE ON)
  # Plugin code every plugin shares (JUCE). Its sources compile into each plugin, against that
  # plugin's own BinaryData (its art's manifest), so only targets with art link it.
  add_library(pedalplugin INTERFACE)
  target_include_directories(pedalplugin INTERFACE core/plugin)
  target_sources(pedalplugin INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/AbSlots.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/About.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/Art.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/ArtFolder.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/ArtNotice.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/BlindTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/CircuitLab.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/Controls.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/Dialogs.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/DriveMatch.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/DriveMatchPanel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/ExpressionSettings.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/GutsPanel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/LabParameters.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/LabProcessor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/Look.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/MakerFolder.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/PartsPanel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/PartTweaks.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/PedalEditor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/PedalInput.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/PedalGlass.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/PedalQuestion.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/PedalSetup.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/PresetMenu.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/Presets.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/Screen.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/Settings.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/Sounds.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/SupportAsk.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/Tooltips.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/TopBar.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/plugin/UpdateCheck.cpp)
  target_compile_definitions(pedalplugin INTERFACE PEDALLAB_VERSION="${PROJECT_VERSION}")
  target_link_libraries(pedalplugin INTERFACE jxl_dec jxl_threads)  # the art (Art.cpp)

  # pedaltest checks the expression pedal's Learn, Invert and Reset (PedalSetup), which no host
  # reaches: they start from the settings panel. Into build/tools/.
  juce_add_console_app(pedaltest PRODUCT_NAME pedaltest)
  target_sources(pedaltest PRIVATE
    core/tools/pedaltest.cpp
    core/plugin/LabParameters.cpp
    core/plugin/PedalInput.cpp
    core/plugin/PedalSetup.cpp)
  target_include_directories(pedaltest PRIVATE core/plugin core/dsp core/tools)
  target_compile_definitions(pedaltest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(pedaltest
    PRIVATE juce::juce_audio_processors
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
  set_target_properties(pedaltest PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)

  # presettest checks the presets and A/B slots (Presets.h) as the top bar drives them, which no
  # host reaches either, on a stand-in lab. Into build/tools/.
  juce_add_console_app(presettest PRODUCT_NAME presettest)
  target_sources(presettest PRIVATE
    core/tools/presettest.cpp
    core/plugin/AbSlots.cpp
    core/plugin/LabParameters.cpp
    core/plugin/LabProcessor.cpp
    core/plugin/MakerFolder.cpp
    core/plugin/Presets.cpp
    core/plugin/Sounds.cpp)
  target_include_directories(presettest PRIVATE core/plugin core/dsp core/tools)
  target_compile_definitions(presettest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="TestLab")
  target_link_libraries(presettest
    PRIVATE juce::juce_audio_processors
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
  set_target_properties(presettest PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)

  # matchtest checks matching DRIVE to the guitar (DriveMatch.h), which no host reaches either: it
  # starts from the gear or the display. Into build/tools/.
  juce_add_console_app(matchtest PRODUCT_NAME matchtest)
  target_sources(matchtest PRIVATE
    core/tools/matchtest.cpp
    core/plugin/DriveMatch.cpp
    core/plugin/LabParameters.cpp
    core/plugin/MakerFolder.cpp)
  target_include_directories(matchtest PRIVATE core/plugin core/dsp core/tools)
  target_compile_definitions(matchtest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(matchtest
    PRIVATE juce::juce_audio_processors
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
  set_target_properties(matchtest PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)

  # arttest checks finding a lab's art (ArtFolder.h): a plugin without it opens all the same. With
  # arguments, that a computer has it installed. Into build/tools/.
  juce_add_console_app(arttest PRODUCT_NAME arttest)
  target_sources(arttest PRIVATE
    core/tools/arttest.cpp
    core/plugin/ArtFolder.cpp)
  target_include_directories(arttest PRIVATE core/plugin core/tools)
  target_compile_definitions(arttest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(arttest
    PRIVATE juce::juce_core
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
  set_target_properties(arttest PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)

  include(core/assets/pedal/Art.cmake)

  # The formats every lab is built in: VST3 everywhere, the Audio Unit on macOS (JUCE leaves it
  # out elsewhere) and LV2 on Linux, the format of Linux's own hosts (Ardour, Carla, Qtractor).
  set(PEDALLAB_FORMATS VST3 AU)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    list(APPEND PEDALLAB_FORMATS LV2)
  endif()

  # A developer's build installs beside the release: "<Lab> Dev", with IDs of its own, so a host
  # lists both and copying a build into the plugin folder never replaces the release. Releases are
  # built with -DPEDALLAB_DEV=OFF (.github/workflows/build.yml). Only the plugin's identity
  # differs: the lab inside is the same, its presets shared with the release (LabProcessor.h).
  option(PEDALLAB_DEV "Build the plugins as \"<Lab> Dev\", to install beside the release" ON)

  # Whether each bundle holds its lab's art. A release for macOS or Linux ships it once, for all of
  # the lab's formats, and the installers put it where they share it (core/plugin/ArtFolder.h).
  # Windows has one format, and a developer's build is copied by hand: there it is in the bundle.
  if(PEDALLAB_DEV OR WIN32)
    set(PEDALLAB_ART_IN_BUNDLE ON)
  else()
    set(PEDALLAB_ART_IN_BUNDLE OFF)
  endif()

  # The manufacturer code every lab shares ("Sixty Cycle"), with a lab's plugin code how hosts
  # find the plugin in a project: never change it.
  set(PEDALLAB_MANUFACTURER_CODE Sxcy)

  # Sets what juce_add_plugin identifies the lab by, release or Dev: LAB_PRODUCT_NAME,
  # LAB_BUNDLE_ID, LAB_PLUGIN_CODE and LAB_LV2URI. The codes are how hosts find the plugin in a
  # project: never change them.
  #
  #   pedallab_plugin_identity(<Lab> RELEASE_CODE <code> DEV_CODE <code>)
  function(pedallab_plugin_identity lab)
    cmake_parse_arguments(ID "" "RELEASE_CODE;DEV_CODE" "" ${ARGN})
    if(PEDALLAB_DEV)
      set(LAB_PRODUCT_NAME "${lab} Dev" PARENT_SCOPE)
      set(LAB_BUNDLE_ID io.github.60cycle.${lab}.dev PARENT_SCOPE)
      set(LAB_PLUGIN_CODE ${ID_DEV_CODE} PARENT_SCOPE)
      set(LAB_LV2URI urn:60cycle:${lab}-dev PARENT_SCOPE)
    else()
      set(LAB_PRODUCT_NAME "${lab}" PARENT_SCOPE)
      # the company name has a space, which a bundle ID can't
      set(LAB_BUNDLE_ID io.github.60cycle.${lab} PARENT_SCOPE)
      set(LAB_PLUGIN_CODE ${ID_RELEASE_CODE} PARENT_SCOPE)
      set(LAB_LV2URI urn:60cycle:${lab} PARENT_SCOPE)
    endif()
  endfunction()

  # The rest of a lab's plugin, after its juce_add_plugin (with NEEDS_CURL TRUE: on Linux the
  # update check's https goes through libcurl, loaded only when it asks, so not a dependency) and
  # pedallab_add_art: its own sources (also built into its editorshot), the settings every lab's
  # plugin is built with, and its two test tools in build/tools/ (helpers in core/tools/):
  # <plugintest> loads the built VST3 like a DAW and checks it; <editorshot> renders the editor
  # and its panels to PNGs, for layout checks without a host.
  #
  #   pedallab_add_lab(<target> DSP <engine library> PLUGINTEST <name> EDITORSHOT <name> SOURCES <file>...)
  function(pedallab_add_lab target)
    cmake_parse_arguments(LAB "" "DSP;PLUGINTEST;EDITORSHOT" "SOURCES" ${ARGN})
    set(no_web JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_sources(${target} PRIVATE ${LAB_SOURCES})
    if(PEDALLAB_DEV)
      target_compile_definitions(${target} PRIVATE PEDALLAB_DEV=1)  # DevBuild.h
    endif()
    target_compile_definitions(${target} PRIVATE PEDALLAB_LAB_NAME="${target}")  # not "<Lab> Dev"
    target_compile_definitions(${target} PUBLIC
      JUCE_WEB_BROWSER=0
      JUCE_LOAD_CURL_SYMBOLS_LAZILY=1
      # audio and image codecs the plugin never uses: smaller binaries, fewer licences to ship
      JUCE_USE_FLAC=0
      JUCE_USE_OGGVORBIS=0
      JUCE_USE_OPUS=0
      JUCE_USE_WEBP=0
      JUCE_VST3_CAN_REPLACE_VST2=0
      JUCE_DISPLAY_SPLASH_SCREEN=0)
    target_link_libraries(${target}
      PRIVATE ${LAB_DSP} pedalplugin ${target}UI juce::juce_audio_utils juce::juce_dsp
      PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

    if(PEDALLAB_ART_IN_BUNDLE)
      foreach(format VST3 AU)
        if(TARGET ${target}_${format})
          pedallab_copy_art(${target} ${target}_${format} ../Resources)
        endif()
      endforeach()
      if(TARGET ${target}_LV2)
        pedallab_copy_art(${target} ${target}_LV2 .)
      endif()
    endif()

    juce_add_console_app(${LAB_PLUGINTEST} PRODUCT_NAME "${LAB_PLUGINTEST}")
    target_sources(${LAB_PLUGINTEST} PRIVATE tools/plugintest.cpp)
    target_compile_definitions(${LAB_PLUGINTEST} PRIVATE JUCE_PLUGINHOST_VST3=1 ${no_web} JUCE_MODAL_LOOPS_PERMITTED=1)
    if(LV2 IN_LIST PEDALLAB_FORMATS)
      target_compile_definitions(${LAB_PLUGINTEST} PRIVATE JUCE_PLUGINHOST_LV2=1)
    endif()
    target_link_libraries(${LAB_PLUGINTEST}
      PRIVATE ${LAB_DSP} juce::juce_audio_processors juce::juce_audio_utils
      PUBLIC juce::juce_recommended_config_flags)

    juce_add_console_app(${LAB_EDITORSHOT} PRODUCT_NAME "${LAB_EDITORSHOT}")
    target_sources(${LAB_EDITORSHOT} PRIVATE tools/editorshot.cpp ${LAB_SOURCES})
    target_compile_definitions(${LAB_EDITORSHOT} PRIVATE JucePlugin_Name="${target}" ${no_web} JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(${LAB_EDITORSHOT}
      PRIVATE ${LAB_DSP} pedalplugin ${target}UI juce::juce_audio_utils juce::juce_dsp
      PUBLIC juce::juce_recommended_config_flags)

    pedallab_copy_art(${target} ${LAB_EDITORSHOT} .)

    foreach(tool ${LAB_PLUGINTEST} ${LAB_EDITORSHOT})
      target_include_directories(${tool} PRIVATE ${PROJECT_SOURCE_DIR}/core/tools)
      set_target_properties(${tool} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)
    endforeach()
  endfunction()
endif()

# One folder per plugin, built into build/<plugin>/. All share the project's version.
add_subdirectory(plugins/wahlab wahlab)
add_subdirectory(plugins/fuzzlab fuzzlab)
add_subdirectory(plugins/phaselab phaselab)
add_subdirectory(plugins/complab complab)
add_subdirectory(plugins/springlab springlab)
add_subdirectory(plugins/echolab echolab)
