# What Windows shows for our own programs under Properties > Details: name, what it is, who makes it, licence, where the
# source is, and the commit it was built from with that commit's date ("2026.12.27 (commit 919a7d48f012)"), so a published
# file names its own source. cmake/coop_version.cmake writes these two version lines on every build (version_info.h). The
# release's name is not here: a kit stamps it into the co-op version text (version_slot.ps1; coop_server --version).
#
#   coop_program_info(<target> <file name> <what it is> <copyright and licence>)
#
# No-op away from Windows.
set(COOP_VERSION_INFO_H "${CMAKE_BINARY_DIR}/coop_version/version_info.h")
set(_coop_program_info_rc "${CMAKE_CURRENT_LIST_DIR}/program_info.rc.in")

function(coop_program_info target file description copyright)
  if(NOT WIN32)
    return()
  endif()
  set(COOP_PI_FILE "${file}")
  set(COOP_PI_DESCRIPTION "${description}")
  set(COOP_PI_COPYRIGHT "${copyright}")
  get_target_property(_type ${target} TYPE)
  if(_type STREQUAL "EXECUTABLE")
    set(COOP_PI_TYPE "0x1L")   # VFT_APP
  else()
    set(COOP_PI_TYPE "0x2L")   # VFT_DLL
  endif()
  set(_rc "${CMAKE_CURRENT_BINARY_DIR}/${target}_info.rc")
  configure_file("${_coop_program_info_rc}" "${_rc}" @ONLY)
  set_source_files_properties("${_rc}" PROPERTIES OBJECT_DEPENDS "${COOP_VERSION_INFO_H}")
  target_sources(${target} PRIVATE "${_rc}")
  add_dependencies(${target} coop_version_text)
endfunction()
