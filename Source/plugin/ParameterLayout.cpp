#include "ParameterLayout.h"

namespace nisyandan::plugin {

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    // Bootstrap: intentionally empty. Parameters are added together with the DSP they control, using
    // juce::ParameterID{"id", versionHint} so that IDs stay stable once released.
    return {};
}

} // namespace nisyandan::plugin
