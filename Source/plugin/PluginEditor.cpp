#include "PluginEditor.h"

namespace {
constexpr int kWidth = 480;
constexpr int kHeight = 240;
constexpr int kMargin = 16;
} // namespace

NisyandanEditor::NisyandanEditor(NisyandanAudioProcessor& processor) : juce::AudioProcessorEditor(processor)
{
    title_.setText("Nisyandan", juce::dontSendNotification);
    title_.setFont(juce::FontOptions(28.0f));
    title_.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(title_);
    setSize(kWidth, kHeight);
}

void NisyandanEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff15171c));
}

void NisyandanEditor::resized()
{
    title_.setBounds(getLocalBounds().reduced(kMargin));
}
