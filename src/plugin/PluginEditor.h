// POTAL — editor: black steel rack unit in the family look. Top: the compressor (model, two large knobs, two
// small ones stacked, ratios, needle meter). Bottom: MICRO, ADOUCISSEUR, MIX.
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

    static constexpr int W = 820, H = 470, headerH = 46, bandH = 8, footerH = 18;

    float scaleMemory = 0.0f;
    std::function<void(float)> onScaleRestored;
    void setScaleMemory(float s);
    void stopForSnapshot() { stopTimer(); repaint(); }     // tests: freeze the needle for the picture
    juce::PopupMenu presetMenu();
    void presetChosen(int menuId);
    void startCalibration();
    void startMicAnalysis();                   // also starts by itself the first time MICRO is on and the voice plays
    bool calibrating() const { return calTicks > 0; }

    // the left knob and the small ones change with the model
    Knob peakRed { Knob::Big }, input { Knob::Big }, amount { Knob::Big }, out { Knob::Big };
    Knob hiFreq { Knob::Small }, fetAttack { Knob::Small }, fetRelease { Knob::Small }, attack { Knob::Small }, release { Knob::Small };
    Knob mix { Knob::Small }, soft { Knob::Small }, micAmount { Knob::Small }, proximity { Knob::Small };
    Toggle on, link, autoGain, softOn, listen, micOn;
    std::array<juce::TextButton, 3> models, hums, meters;
    std::array<juce::TextButton, 5> ratios;
    std::array<juce::TextButton, 2> revisions;             // blue, black
    juce::ComboBox micBox;
    juce::TextButton presetBtn, prevBtn, nextBtn, calBtn, micBtn;

private:
    void timerCallback() override;
    void refresh();                                        // buttons and knobs shown for the current model
    void refreshUpdateButton();
    void updateClicked();
    void choose(const char* id, int value);
    int choice(const char* id) const { return juce::roundToInt(proc.apvts.getRawParameterValue(id)->load()); }
    void calibrationTick();
    void micTick();
    void askPresetName();
    void paintMeter(juce::Graphics&);
    void paintMicCurve(juce::Graphics&);
    juce::Rectangle<float> screenArea() const { return { 500.0f, 104.0f, 236.0f, 138.0f }; }
    juce::Rectangle<float> curveArea() const { return { 20.0f, 354.0f, 150.0f, 84.0f }; }

    CompProcessor& proc;
    juce::SharedResourcePointer<Updater> updater;
    juce::TextButton updateBtn;
    Updater::State lastUpdateState = Updater::State::Idle;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> micAtt;
    std::unique_ptr<juce::AlertWindow> nameWindow;
    std::vector<float> calLevels;
    float needle = 0.0f, softGr = 0.0f, clip = 0.0f;
    bool micListening = false;
    int calTicks = 0, shownModel = -1, layoutDirtyTicks = 0, knownLayoutSerial = 0;
    juce::String micKey;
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
