# Single source of the pinned JUCE fetch. Parametrised by PROJECT_PREFIX (UPPERCASE; NISYANDAN here),
# which must be set BEFORE include(JucePin):
#   set(PROJECT_PREFIX NISYANDAN)
#   include(JucePin)   # defines ${PROJECT_PREFIX}_JUCE_VERSION / _SHA / _SHA256
# The CI JUCE cache key should hash only this file, so changing the pin invalidates the cached download.
if(NOT DEFINED PROJECT_PREFIX)
  message(FATAL_ERROR "JucePin.cmake: set(PROJECT_PREFIX <UPPERCASE_NAME>) before include(JucePin)")
endif()

# JUCE 9.0.7. SHA = commit of tag 9.0.7 (GitHub API, lightweight tag); SHA256 = of
# https://github.com/juce-framework/JUCE/archive/<SHA>.tar.gz, computed locally.
# Change all three values together; never invent or copy hashes. After a bump: read BREAKING_CHANGES.md,
# rebuild, run all tests and pluginval.
set(${PROJECT_PREFIX}_JUCE_VERSION "9.0.7")
set(${PROJECT_PREFIX}_JUCE_SHA "ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a")
set(${PROJECT_PREFIX}_JUCE_SHA256 "3c9aff1431b167a504db8d1723a535eb6a8179058505eaa619f6043a715a3235")
