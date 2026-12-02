#pragma once
#include <JuceHeader.h>
#include "../PluginProcessor.h"
#include "VoicePresetCapture.h"
#include "VoiceConversation.h"
#include <cstdint>
#include <array>
#include <functional>
#include <memory>
#include <vector>
class PresetBrowser final:public juce::Component, private juce::Timer {
public:
    explicit PresetBrowser(SkellPresetAudioProcessor&);
    ~PresetBrowser() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&,const juce::MouseWheelDetails&) override;
    bool keyPressed(const juce::KeyPress&) override;
    void open();
    void applyTheme();
    // Cached on the message thread; no image file I/O from paint/audio.
    juce::Image selectedCover() const;
    int visibleFactoryPresetsForTest() const;
    bool canSetCoverForTest() const {return canEditCover();}
    bool testMainVocalsPresetFilterForTest(); // exact two-item factory whitelist
    std::function<void()> onClose;
    std::function<void()> onLoaded;
    std::function<void()> onCoverChanged;
private:
    SkellPresetAudioProcessor& processor;
    juce::TextEditor search;
    juce::TextButton importButton{"IMPORT"},exportButton{"SAVE PRESET"},artworkButton{"SET COVER"};
    juce::TextButton voiceButton{"VOICE COMMAND"};
    skellpreset::voice::Capture voiceCapture;
    bool voiceMode=false;
    std::uint64_t voiceGeneration=0;
    void previewVoiceMix(const std::vector<skellpreset::voice::BatchIntent>& actions);
    skellpreset::voice::Conversation conversation;
    std::function<bool()> voiceHistoryGuard;
    std::vector<skellpreset::voice::Entry> voiceCatalog() const;
    void clearVoiceHistory();
    void updateVoiceHistoryGuard();
    void navigateVoiceHistory(bool redo);
    unsigned voiceScopeStart=0;
    std::uint32_t observedTailSequence=0;
    double tailObservedAt=0.0;
    void timerCallback() override;
    bool freshVoiceTail(const skellcore::intelligence::VocalMetrics&) const noexcept;
    void showVoiceAnalysis();
    void toggleVoiceMode();
    void stopVoiceMode();
    void executeVoiceCommand();
    std::unique_ptr<juce::FileChooser> fileChooser;
    bool chooserActive=false;
    void setChooserActive(bool active);
    void chooseImport();
    void chooseExport();
    void chooseArtwork();
    void refreshArtwork();
    int bank=0,scroll=0,hoveredCard=-1;
    juce::StringArray favoriteKeys; // sidecar only; not in VST3 state or preset ZIP
    std::vector<juce::File> userPresets;
    std::vector<juce::Image> userArtwork; // UI-thread thumbnail cache, no filesystem in paint()
    juce::Image alchemistArtwork; // editable factory cover, stored separately
    juce::Image selectedUserBackdrop; // single full-res cached artwork
    juce::File activeUserPreset;
    std::vector<int> filtered() const; // >=0 factory ID; <0 user library index (-i-1)
    juce::String favoriteKey(int entry) const;
    bool isFavorite(int entry) const;
    void toggleFavorite(int entry);
    void loadFavorites();
    bool saveFavorites() const;
    juce::File favoritesFile() const;
    juce::File libraryDirectory() const;
    juce::File activeArtworkDestination() const;
    bool canEditCover() const;
    void reloadAlchemistArtwork();
    void scanLibrary();
    void copyToLibrary(const juce::File& file);
    void loadFactoryFromBrowser(int index);
    void loadUserFromBrowser(int index);
    void auditionEntry(int entry);
};
