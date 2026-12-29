# Project-wide helpers, generic (no per-project prefix in function names).
#   include(ProjectWarnings)
#   project_set_warnings(<target>)                       # warnings as errors, first-party targets only
#   project_assert_juce_free(<core target>)              # configure-time guard (call via DEFER, see below)
include("${CMAKE_CURRENT_LIST_DIR}/JuceLinkPattern.cmake") # PROJECT_JUCE_LINK_REGEX, shared with CheckNoJuceLinks

# Applies the warning policy to a first-party target. Never use on JUCE or Catch2 targets.
function(project_set_warnings target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /WX /permissive- /utf-8 /Zc:__cplusplus /EHsc)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror)
  endif()
endfunction()

# Fails configure if `target` (or anything it links, recursively) is a JUCE target. Checks both
# LINK_LIBRARIES and INTERFACE_LINK_LIBRARIES. Prefer deferring it so later target_link_libraries calls
# are seen too:
#   cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL project_assert_juce_free <core target>)
function(project_assert_juce_free target)
  foreach(_prop LINK_LIBRARIES INTERFACE_LINK_LIBRARIES)
    get_target_property(_libs ${target} ${_prop})
    if(NOT _libs)
      continue()
    endif()
    foreach(_lib IN LISTS _libs)
      if(_lib MATCHES "${PROJECT_JUCE_LINK_REGEX}")
        message(FATAL_ERROR "${target} must not link JUCE targets (found: ${_lib})")
      endif()
      if(TARGET ${_lib})
        get_property(_seen GLOBAL PROPERTY PROJECT_JUCE_SCAN_${_lib})
        if(NOT _seen)
          set_property(GLOBAL PROPERTY PROJECT_JUCE_SCAN_${_lib} TRUE)
          project_assert_juce_free(${_lib})
        endif()
      endif()
    endforeach()
  endforeach()
endfunction()

# Optional ASan + UBSan toggle, directory-scoped so Catch2 and the core are instrumented together.
# Usage (top-level, before add_subdirectory): project_enable_sanitizers_option(<PREFIX>)
# creates option(<PREFIX>_SANITIZE ...).
macro(project_enable_sanitizers_option prefix)
  option(${prefix}_SANITIZE "Build everything with AddressSanitizer + UBSan (clang/gcc only)" OFF)
  if(${prefix}_SANITIZE)
    if(MSVC)
      message(FATAL_ERROR "${prefix}_SANITIZE is not supported with MSVC (use a clang/gcc toolchain)")
    endif()
    add_compile_options(-fsanitize=address,undefined,float-cast-overflow -fno-sanitize-recover=all -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined,float-cast-overflow -fno-sanitize-recover=all)
  endif()
endmacro()
