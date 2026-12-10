#pragma once
#include <array>
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <memory>
#include <SkellCore/GuidedTour.h>
class SkellPresetAudioProcessorEditor final:public juce::AudioProcessorEditor {
public:
    explicit SkellPresetAudioProcessorEditor(SkellPresetAudioProcessor&,const juce::File& libraryRoot={});
    ~SkellPresetAudioProcessorEditor() override;
    void resized() override;
    // Deterministic editor capture hooks used by the headless screenshot test.
    // They exercise the actual editor and controls without a separate mock UI.
    void configureForScreenshot(int themeVariant, int workspaceMode, bool showPresetBrowser);
    void setThemeForScreenshot(int themeVariant);
    unsigned stageCacheBuildsForScreenshot()const;
    void selectRackSlotForScreenshot(int physicalSlot,int scrollOffset);
    void setMatchPageForScreenshot(int page);
    bool smartMatchForScreenshot(int scene);
    bool advanceMatchFeedbackForScreenshot(float seconds);
    bool configureBrowserForScreenshot(int page,int width,int height,bool list=false);
    void setSuiteForScreenshot(int page,bool stylesOpen);
    void setSuiteSpectrumForScreenshot(bool enabled);
    void setMicPanelForScreenshot(bool visible);
    void setSettingsPanelForScreenshot(bool visible);
    void setModOrbForScreenshot(bool enabled);
    void dockRackForScreenshot(bool right);
    void showRoutingForScreenshot();
    void configureEdgesForScreenshot(bool right,bool hide,bool controls,bool sidechain);
    bool updateLiveVisualForScreenshot();
    void updateStageForScreenshot(double nowMs);
    std::array<float,6> hologramMetricsForScreenshot() const;
    bool showHistoryForScreenshot(bool redoAvailable);
    void showHomeForScreenshot();
    bool openRackContextMenuForScreenshot(int visualRow);
    void openModulePickerForScreenshot();
    void openInstalledVST3BrowserForScreenshot();
    juce::StringArray getScreenshotLayoutIssues() const;
    juce::StringArray runScreenshotInteractionTests();
    bool showGuidedTourForScreenshot();
    void dismissGuidedTourForScreenshot();
private:
    class Canvas;
    std::unique_ptr<Canvas> canvas;
    SkellPresetAudioProcessor& processor;
    std::unique_ptr<skellcore::ui::GuidedTourController> guidedTour;
    void showGuidedTour(bool firstRun);
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SkellPresetAudioProcessorEditor)
};
