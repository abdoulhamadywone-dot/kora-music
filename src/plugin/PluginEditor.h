// Diagnostic Musique Denoise — editor (French UI, same look as KoraVox).
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "Updater.h"

namespace dmdui {

namespace colours {
const juce::Colour bg       { 0xff10131c };
const juce::Colour panel    { 0xff191e2b };
const juce::Colour panelHi  { 0xff222938 };
const juce::Colour outline  { 0xff2c3446 };
const juce::Colour text     { 0xffe8e6e1 };
const juce::Colour dim      { 0xff8b93a7 };
const juce::Colour accent   { 0xfff0a830 }; // kora gold
const juce::Colour accent2  { 0xffe0603a }; // terracotta
const juce::Colour teal     { 0xff3cc3b0 };
}

class LookAndFeel : public juce::LookAndFeel_V4 {
public:
    LookAndFeel();
    void drawRotarySlider(juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawToggleButton(juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawComboBox(juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override { return juce::Font(juce::FontOptions(13.0f)); }
    juce::Font getPopupMenuFont() override { return juce::Font(juce::FontOptions(14.0f)); }
    juce::Font getTextButtonFont(juce::TextButton&, int h) override { return juce::Font(juce::FontOptions(juce::jmin(15.0f, h * 0.42f), juce::Font::bold)); }
    juce::Label* createSliderTextBox(juce::Slider&) override;
};

// A labelled rotary knob bound to a parameter
class Knob : public juce::Component {
public:
    Knob(juce::AudioProcessorValueTreeState& s, const juce::String& paramId, const juce::String& label,
         juce::Colour c = colours::accent);
    void resized() override;
    juce::Slider slider;
    juce::Label label;
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};

class Toggle : public juce::Component {
public:
    Toggle(juce::AudioProcessorValueTreeState& s, const juce::String& paramId, const juce::String& text);
    void resized() override { button.setBounds(getLocalBounds()); }
    juce::ToggleButton button;
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> att;
};

class Choice : public juce::Component {
public:
    Choice(juce::AudioProcessorValueTreeState& s, const juce::String& paramId, const juce::String& label);
    void resized() override;
    juce::ComboBox box;
    juce::Label label;
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> att;
};

// "DÉTECTÉ" / "non détecté" chip next to each problem
class StatusChip : public juce::Component {
public:
    enum class Kind { None, Found, Suspected, Clean, Busy };
    void set(Kind k, const juce::String& t) { if (k != kind || t != text) { kind = k; text = t; repaint(); } }
    void paint(juce::Graphics&) override;
private:
    Kind kind = Kind::None;
    juce::String text;
};

// Spectrum before / after, with the steady background the processing measures
class Spectrum : public juce::Component {
public:
    explicit Spectrum(dmd::Engine& e) : engine(e) {}
    void refresh();
    void paint(juce::Graphics&) override;
private:
    float xFor(double hz) const;
    float yFor(float db) const;
    juce::Path curve(const std::vector<float>& db, bool closed) const;
    dmd::Engine& engine;
    dmd::SpectrumView view;
    std::vector<float> in, out, bg;   // smoothed for display
};

class Content : public juce::Component, private juce::Timer {
public:
    explicit Content(DenoiseProcessor&);
    ~Content() override;
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override;
    void analyseClicked();
    void refreshDiagnostic();
    void refreshAnalyseButton();
    void updateClicked();
    void refreshUpdateButton();
    void drawPanel(juce::Graphics&, juce::Rectangle<int>, const juce::String& title) const;

    DenoiseProcessor& proc;

    // header
    juce::Label sidechainLabel;
    juce::TextButton updateBtn;
    juce::TooltipWindow tooltips { this, 500 };
    juce::SharedResourcePointer<Updater> updater;   // shared by all instances
    Updater::State lastUpdateState = Updater::State::Idle;

    // 1. diagnostic
    juce::Label howTo, status, summary, sidechainHelp, tipLabel;
    juce::TextButton analyseBtn, forgetBtn;
    int lastDiagnosis = -1;
    bool wasAnalysing = false;

    // 2. what was found
    struct Row {
        std::unique_ptr<Toggle> toggle;
        StatusChip chip;
        juce::Label detail;
        juce::Rectangle<int> area;
    };
    Row rows[5];
    Knob noiseAmt, rumbleHz, bleedAmt, gateAmt, gateThr;
    Choice humMode;

    // 3. listening
    Spectrum spectrum;
    juce::TextButton listenBtn;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> listenAtt;
    Knob output;
    juce::Label gateMeterLabel;

    juce::Rectangle<int> rDiag, rFound, rListen;
};

} // namespace dmdui

class DenoiseEditor : public juce::AudioProcessorEditor {
public:
    explicit DenoiseEditor(DenoiseProcessor&);
    ~DenoiseEditor() override;
    void resized() override;
    void paint(juce::Graphics& g) override { g.fillAll(dmdui::colours::bg); }
    static constexpr int baseW = 1000, baseH = 680;
private:
    dmdui::LookAndFeel lnf;
    dmdui::Content content;
};
