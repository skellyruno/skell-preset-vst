#pragma once
#include <JuceHeader.h>
namespace skellpreset::host {
// UI thread only. The caller retains the editor and destroys this view first.
std::unique_ptr<juce::Component> createNativeHostedEditorView(juce::AudioProcessorEditor&);
}
