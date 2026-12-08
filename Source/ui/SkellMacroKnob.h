#pragma once
#include <JuceHeader.h>
#include "Theme.h"
#include "SkellDrawerDial.h"
#include <cmath>
#include <functional>

// A real JUCE Slider (host automation, mouse and keyboard stay untouched),
// with the shared master-dial rendering and macro-specific value gestures.
class SkellMacroKnob final : public juce::Slider {
public:
    std::function<void()> onReadoutVisibilityChange;
    bool showsValueForTest() const noexcept {return hovered||adjusting;}
    void mouseEnter(const juce::MouseEvent& e) override {
        hovered=true;juce::Slider::mouseEnter(e);updateReadout();
    }
    void mouseExit(const juce::MouseEvent& e) override {
        hovered=false;juce::Slider::mouseExit(e);updateReadout();
    }
    void mouseDown(const juce::MouseEvent& e) override {
        adjusting=true;juce::Slider::mouseDown(e);updateReadout();
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        // Canvas paints the numeric value behind this knob. A held drag must
        // invalidate that readout on *every changed value*, not only hover
        // or press transitions; keep JUCE's original automation gesture.
        const double before=getValue();
        juce::Slider::mouseDrag(e);
        if(getValue()!=before)updateReadout();
    }
    void mouseUp(const juce::MouseEvent& e) override {
        juce::Slider::mouseUp(e);adjusting=false;updateReadout();
    }
    // All seven drawer sliders use the same dedicated hardware face.
    // Zero is a real neutral post-rack amount, never an unassigned parameter.
    bool isNeutral() const noexcept { return std::abs(getValue()) < 0.000001; }
    void refreshPresentation() {
        const auto muted=Theme::stroke.interpolatedWith(Theme::muted,.26f).withSaturation(0.f);
        getProperties().set(SkellDrawerDial::neutralProperty,isNeutral());
        setColour(juce::Slider::rotarySliderFillColourId,isNeutral()?muted:Theme::green);
    }

private:
    void updateReadout(){if(onReadoutVisibilityChange)onReadoutVisibilityChange();}
    bool hovered=false,adjusting=false;
};
