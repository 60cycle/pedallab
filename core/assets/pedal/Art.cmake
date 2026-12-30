# A lab's rendered layers, rendered again first if the Blender sources changed: their manifest built
# into the plugin, the pictures put where it looks for them (core/plugin/ArtFolder.h).

# What changed since the lab's art in art_dir was rendered, in out_var: the files it was rendered
# from whose sha256 differs now (the manifest records them), or why it has to be rendered anyway.
function(pedallab_art_changed art_dir out_var)
  set(manifest "${art_dir}/manifest.json")
  if(NOT EXISTS "${manifest}")
    set(${out_var} "there is none yet" PARENT_SCOPE)
    return()
  endif()
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${manifest}")
  file(READ "${manifest}" art_manifest)
  string(JSON art_inputs ERROR_VARIABLE art_error GET "${art_manifest}" inputs)
  if(art_error)
    set(${out_var} "it does not record what it was rendered from" PARENT_SCOPE)
    return()
  endif()
  set(art_changed "")
  string(JSON art_count LENGTH "${art_inputs}")
  math(EXPR art_last "${art_count} - 1")
  foreach(i RANGE ${art_last})
    string(JSON art_name MEMBER "${art_inputs}" ${i})
    string(JSON art_hash GET "${art_inputs}" ${art_name})
    set(art_file ${CMAKE_CURRENT_SOURCE_DIR}/assets/pedal/${art_name})
    cmake_path(NORMAL_PATH art_file)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${art_file})
    set(art_now "")
    if(EXISTS ${art_file})
      file(SHA256 ${art_file} art_now)
    endif()
    if(NOT art_now STREQUAL art_hash)
      list(APPEND art_changed ${art_name})
    endif()
  endforeach()
  if(art_changed)
    list(JOIN art_changed ", " art_changed)
    set(art_changed "${art_changed} changed")
  endif()
  set(${out_var} "${art_changed}" PARENT_SCOPE)
endfunction()

function(pedallab_add_art target)
  string(TOLOWER "${target}" lab)
  string(TOUPPER "${target}_ART" option_name)
  set(${option_name} release CACHE STRING "Editor art to build with: release or preview")
  set_property(CACHE ${option_name} PROPERTY STRINGS release preview)
  set(quality "${${option_name}}")
  if(NOT quality MATCHES "^(release|preview)$")
    message(FATAL_ERROR "${option_name} is release or preview, not '${quality}'")
  endif()
  cmake_parse_arguments(ART "" "" "EXTRA" ${ARGN})
  set(pedal "${CMAKE_CURRENT_SOURCE_DIR}/assets/pedal")
  set(art_dir "${CMAKE_CURRENT_SOURCE_DIR}/plugin/art/${quality}")
  # Art older than the pedal is rendered again (preview in about 20 seconds, release in hours; an
  # interrupted release render picks up where it stopped). Without Blender (CI) the build takes the
  # art as it is.
  pedallab_art_changed("${art_dir}" art_changed)
  if(art_changed)
    find_program(BLENDER_EXECUTABLE blender)
  endif()
  if(art_changed AND BLENDER_EXECUTABLE)
    # One render of a lab at a time: another configure (the IDE's) waits, then finds the art done.
    file(LOCK "${pedal}/out" DIRECTORY GUARD FUNCTION)
    pedallab_art_changed("${art_dir}" art_changed)
  endif()
  if(art_changed AND BLENDER_EXECUTABLE)
    message(STATUS "Rendering ${target}'s ${quality} art: ${art_changed}")
    execute_process(
      COMMAND "${BLENDER_EXECUTABLE}" -b --python-exit-code 1 -P "${pedal}/build_pedal.py" -- art ${quality}
      WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}" RESULT_VARIABLE art_result)
    pedallab_art_changed("${art_dir}" art_changed)
    if(NOT art_result EQUAL 0 OR art_changed)
      message(FATAL_ERROR "Rendering ${target}'s ${quality} art failed")
    endif()
  elseif(NOT EXISTS "${art_dir}/manifest.json")
    message(FATAL_ERROR "No ${quality} art in ${art_dir}, and no Blender to render it")
  elseif(art_changed)
    message(STATUS "${target}'s ${quality} art is older than the pedal (${art_changed}); "
                   "without Blender the build takes it as it is")
  endif()
  # with the 60 Cycle logo every lab's About shows, and the lab's logo and the signature its
  # support card shows (SupportAsk.h)
  juce_add_binary_data(${target}UI SOURCES ${art_dir}/manifest.json ${ART_EXTRA} ${PROJECT_SOURCE_DIR}/core/assets/logo-60cycle.svg
    ${PROJECT_SOURCE_DIR}/docs/images/${lab}-logo-light.svg ${PROJECT_SOURCE_DIR}/core/assets/signature.svg)
  set_target_properties(${target}UI PROPERTIES PEDALLAB_ART_DIR "${art_dir}")
endfunction()

# Copies a lab's art (after its pedallab_add_art) to art/<Lab> in `folder`, relative to where
# `binary`'s file is, whenever that is linked: before it is, as JUCE signs a macOS bundle right after.
function(pedallab_copy_art lab binary folder)
  get_target_property(art_dir ${lab}UI PEDALLAB_ART_DIR)
  set(to "$<TARGET_FILE_DIR:${binary}>/${folder}/art/${lab}")
  add_custom_command(TARGET ${binary} PRE_LINK
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:${binary}>"
    COMMAND ${CMAKE_COMMAND} -E rm -rf "${to}"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${art_dir}" "${to}"
    VERBATIM)
  file(GLOB art_files CONFIGURE_DEPENDS "${art_dir}/*.jxl" "${art_dir}/manifest.json")
  set_property(TARGET ${binary} APPEND PROPERTY LINK_DEPENDS ${art_files})
endfunction()
