# Single source of the pinned JUCE fetch. Parametrised by PROJECT_PREFIX (UPPERCASE; NISYANDAN here),
# which must be set BEFORE include(JucePin):
#   set(PROJECT_PREFIX NISYANDAN)
#   include(JucePin)   # defines ${PROJECT_PREFIX}_JUCE_VERSION / _SHA / _SHA256
# The CI JUCE cache key should hash only this file, so changing the pin invalidates the cached download.
if(NOT DEFINED PROJECT_PREFIX)
  message(FATAL_ERROR "JucePin.cmake: set(PROJECT_PREFIX <UPPERCASE_NAME>) before include(JucePin)")
endif()

# Values below are the ones Ethernauta ships (JUCE 9.0.0).
# TODO(verify before bumping to 9.0.7; research 2026-12-28 says it is the latest release):
#   1. Resolve tag 9.0.7 to its commit SHA (git ls-remote https://github.com/juce-framework/JUCE refs/tags/9.0.7).
#   2. Download https://github.com/juce-framework/JUCE/archive/<SHA>.tar.gz and compute its SHA256.
#   3. Read BREAKING_CHANGES.md between 9.0.0 and 9.0.7; rebuild, run all tests and pluginval.
# Do not invent or copy hashes: change all three values together.
set(${PROJECT_PREFIX}_JUCE_VERSION "9.0.0")
set(${PROJECT_PREFIX}_JUCE_SHA "f8f8864172464b9adf9eba6101e1f784838d1597")
set(${PROJECT_PREFIX}_JUCE_SHA256 "0bef95e4d4e6e8e1aaa98dfa9aae7529235152e140a7710525bc38b03f8c93a9")
