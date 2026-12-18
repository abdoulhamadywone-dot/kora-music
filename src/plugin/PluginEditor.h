// Diagnostic Musique Deesser — editor: a small window in the family look (teal plate, screws, Sahel
// band, raised knobs). DEESSER on the left, REDEESSER on the right, the live curve in the middle with
// Clarté and Écoute under it.
#pragma once
#include "PluginProcessor.h"
#include "../ui/Style.h"
#include <memory>

namespace dui {

using dees::ui::Knob;
namespace colours = dees::ui::colours;

class Toggle : public juce::Component {
public:
    Toggle(juce::AudioProcessorValueTreeState& st, const juce::String& id, const juce::String& text, const juce::String& style);
    void resized() override { button.setBounds(getLocalBounds()); }
    juce::ToggleButton button;
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> att;
};

class Content : public juce::Component, private juce::Timer {
public:
    explicit Content(DeesserProcessor& p);
    ~Content() override;
    void paint(juce::Graphics&) override;
    void resized() override;

    static constexpr int W = 470, H = 262, headerH = 44, bandH = 8, footerH = 18;

    float scaleMemory = 0.0f;
    std::function<void(float)> onScaleRestored;
    void setScaleMemory(float s);

    Knob amount { Knob::Small }, softness { Knob::Small }, clarity { Knob::Small };
    Toggle deess, redeess, listen;

private:
    void timerCallback() override;
    void refreshUpdateButton();
    void updateClicked();
    juce::Rectangle<float> screenArea() const { return { 160.0f, 64.0f, 150.0f, 96.0f }; }

    DeesserProcessor& proc;
    juce::SharedResourcePointer<Updater> updater;
    juce::TextButton updateBtn;
    Updater::State lastUpdateState = Updater::State::Idle;
    float shownGr = 0.0f;
    int layoutDirtyTicks = 0, knownLayoutSerial = 0;
};

} // namespace dui

class DeesserEditor : public juce::AudioProcessorEditor {
public:
    explicit DeesserEditor(DeesserProcessor& p);
    ~DeesserEditor() override;
    void resized() override;
    dui::Content& getContent() { return content; }
    float getScale() const { return scale; }
private:
    void applyScale(float s);
    dees::ui::LookAndFeel lnf;
    dui::Content content;
    float scale = 1.0f;
    bool adjusting = false;
    juce::TooltipWindow tooltips { this, 600 };
};
