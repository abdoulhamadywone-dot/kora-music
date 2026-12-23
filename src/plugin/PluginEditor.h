// Diagnostic Musique Compresseur — editor: small window in the family look (sapphire plate). Compression
// on the left, the needle meter and the ratios in the middle, the Adoucisseur on the right.
#pragma once
#include "PluginProcessor.h"
#include "../ui/Style.h"
#include <array>
#include <memory>

namespace dui {

using comp::ui::Knob;
namespace colours = comp::ui::colours;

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
    explicit Content(CompProcessor& p);
    ~Content() override;
    void paint(juce::Graphics&) override;
    void resized() override;

    static constexpr int W = 560, H = 330, headerH = 44, bandH = 8, footerH = 18;

    float scaleMemory = 0.0f;
    std::function<void(float)> onScaleRestored;
    void setScaleMemory(float s);
    void stopForSnapshot() { stopTimer(); repaint(); }     // tests: freeze the needle for the picture

    Knob amount { Knob::Big }, soft { Knob::Big }, attack { Knob::Small }, release { Knob::Small }, mix { Knob::Small }, out { Knob::Small };
    Toggle on, softOn, autoGain, listen;
    std::array<juce::TextButton, 4> ratios;
    juce::ComboBox presetBox;

private:
    void timerCallback() override;
    void refreshUpdateButton();
    void updateClicked();
    juce::Rectangle<float> screenArea() const { return { 158.0f, 66.0f, 244.0f, 112.0f }; }

    CompProcessor& proc;
    juce::SharedResourcePointer<Updater> updater;
    juce::TextButton updateBtn;
    Updater::State lastUpdateState = Updater::State::Idle;
    float needle = 0.0f, inDb = -60.0f, outDb = -60.0f, softGr = 0.0f;
    int layoutDirtyTicks = 0, knownLayoutSerial = 0;
};

} // namespace dui

class CompEditor : public juce::AudioProcessorEditor {
public:
    explicit CompEditor(CompProcessor& p);
    ~CompEditor() override;
    void resized() override;
    dui::Content& getContent() { return content; }
    float getScale() const { return scale; }
private:
    void applyScale(float s);
    comp::ui::LookAndFeel lnf;
    dui::Content content;
    float scale = 1.0f;
    bool adjusting = false;
    juce::TooltipWindow tooltips { this, 600 };
};
