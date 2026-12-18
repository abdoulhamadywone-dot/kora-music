// Diagnostic Musique Tempo — editor: a small window in the family look (copper plate, screws, Sahel
// band). Two screens: the BPM (Copier, x2, ÷2) and the key (Copier); under them what is analysed,
// "Ouvrir un fichier" and "Recommencer". A file can also be dropped on the window.
#pragma once
#include "PluginProcessor.h"
#include "../ui/Style.h"
#include <memory>

namespace tui {

namespace colours = tempo::ui::colours;

class Content : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer {
public:
    explicit Content(TempoProcessor& p);
    ~Content() override;
    void paint(juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int, int) override;
    void fileDragEnter(const juce::StringArray&, int, int) override { dragOver = true; repaint(); }
    void fileDragExit(const juce::StringArray&) override { dragOver = false; repaint(); }

    static constexpr int W = 470, H = 262, headerH = 44, bandH = 8, footerH = 18;

    float scaleMemory = 0.0f;
    std::function<void(float)> onScaleRestored;
    void setScaleMemory(float s);

    juce::TextButton copyBpm { "Copier" }, copyKey { "Copier" }, times2 { juce::String::fromUTF8("×2") },
                     half { juce::String::fromUTF8("÷2") }, openFile { "Ouvrir un fichier" }, restart { "Recommencer" };
    juce::String bpmText() const;                    // what "Copier" puts in the clipboard
    juce::String keyText() const;

private:
    void timerCallback() override;
    void refreshUpdateButton();
    void updateClicked();
    void flash(juce::TextButton& b);

    TempoProcessor& proc;
    juce::SharedResourcePointer<Updater> updater;
    juce::TextButton updateBtn;
    Updater::State lastUpdateState = Updater::State::Idle;
    TempoProcessor::Shown s;
    std::unique_ptr<juce::FileChooser> chooser;
    bool dragOver = false;
    int flashBpm = 0, flashKey = 0;
    int layoutDirtyTicks = 0, knownLayoutSerial = 0;
};

} // namespace tui

class TempoEditor : public juce::AudioProcessorEditor {
public:
    explicit TempoEditor(TempoProcessor& p);
    ~TempoEditor() override;
    void resized() override;
    tui::Content& getContent() { return content; }
    float getScale() const { return scale; }
private:
    void applyScale(float s);
    tempo::ui::LookAndFeel lnf;
    tui::Content content;
    float scale = 1.0f;
    bool adjusting = false;
    juce::TooltipWindow tooltips { this, 600 };
};
