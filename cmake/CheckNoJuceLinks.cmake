# Run as a ctest to guard the JUCE-free core at test time:
#   add_test(NAME core_links_no_juce
#     COMMAND ${CMAKE_COMMAND} -DCORE_NAME=<core target name>
#             "-DLIBS=$<TARGET_PROPERTY:<core target>,LINK_LIBRARIES>"
#             -P ${CMAKE_SOURCE_DIR}/cmake/CheckNoJuceLinks.cmake)
# Fails if any linked library looks like a JUCE target. The configure-time guard is
# project_assert_juce_free() in ProjectWarnings.cmake.
if(NOT DEFINED LIBS)
  message(FATAL_ERROR "LIBS not set")
endif()
if(NOT DEFINED CORE_NAME)
  set(CORE_NAME "core")
endif()
include("${CMAKE_CURRENT_LIST_DIR}/JuceLinkPattern.cmake") # PROJECT_JUCE_LINK_REGEX, shared with ProjectWarnings
foreach(_lib IN LISTS LIBS)
  if(_lib MATCHES "${PROJECT_JUCE_LINK_REGEX}")
    message(FATAL_ERROR "${CORE_NAME} links a JUCE target: ${_lib}")
  endif()
endforeach()
message(STATUS "${CORE_NAME} links no JUCE targets (libs: '${LIBS}')")
