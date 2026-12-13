// Diagnostic Musique Denoise — editor (French UI). Same family as KoraVox: brushed-metal plates,
// screws, Sahel geometric band, metal switches and knobs, here in graphite grey.
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "Updater.h"

namespace dmdui {

namespace colours {
const juce::Colour bg       { 0xff0e0f10 };
const juce::Colour shell    { 0xff151617 };
const juce::Colour panel    { 0xff212224 };
const juce::Colour panelHi  { 0xff2a2b2d };
const juce::Colour line     { 0xff3c3d40 };
const juce::Colour border   { 0xff4b4c50 };
const juce::Colour bevel    { 0xff6c6e73 };
const juce::Colour text     { 0xffeff0f2 };
const juce::Colour muted    { 0xffb4b7bd };
const juce::Colour dim      { 0xff7e8188 };
const juce::Colour accent   { 0xffd3d7de }; // silver
const juce::Colour accent2  { 0xff8f97a3 }; // steel
const juce::Colour teal     { 0xff69c8bb };
const juce::Colour amber    { 0xffe0a24e }; // something was found
const juce::Colour red      { 0xffef6860 };
}

class LookAndFeel : public juce::LookAndFeel_V4 {
public:
    LookAndFeel();
    void drawRotarySlider(juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawToggleButton(juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    void drawComboBox(juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    void positionComboBoxText(juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override { return juce::Font(juce::FontOptions(12.5f)); }
    juce::Font getPopupMenuFont() override { return juce::Font(juce::FontOptions(14.0f)); }
    juce::Font getTextButtonFont(juce::TextButton&, int) override { return juce::Font(juce::FontOptions(12.5f)); }
    juce::Label* createSliderTextBox(juce::Slider&) override;
    void drawTooltip(juce::Graphics&, const juce::String& text, int width, int height) override;
    void drawScrollbar(juce::Graphics&, juce::ScrollBar&, int x, int y, int w, int h, bool vertical, int thumbStart,
                       int thumbSize, bool over, bool down) override;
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

// A metal switch with its text, bound to a parameter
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

// "DÉTECTÉ" / "absent" chip next to each problem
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

// One sound group of the recogniser: tick = removed. Shows whether it is heard now and for how long
// it was heard.
class SoundRow : public juce::Component {
public:
    explicit SoundRow(int category);
    void resized() override { tick.setBounds(getLocalBounds()); }
    void paintOverChildren(juce::Graphics&) override;
    // true if something shown changed
    bool update(bool removed, int count, bool live);
    const int category;
    juce::ToggleButton tick;
    int count = 0;
    bool live = false;
};

// The recognised sounds: heard ones first, then the others
class SoundList : public juce::Component {
public:
    explicit SoundList(DenoiseProcessor&);
    void refresh(const dmd::SceneReport&);
    void paint(juce::Graphics&) override;
    void resized() override { layoutRows(); }
    int heardCount() const { return numHeard; }
    SoundRow* row(int category) { return rows[(size_t) category].get(); }
    int contentHeight() const;
    static constexpr int rowH = 25, headerH = 22;
private:
    void layoutRows();
    DenoiseProcessor& proc;
    std::vector<std::unique_ptr<SoundRow>> rows;
    std::vector<int> order;
    int numHeard = -1;
    int sepY = -1;
};

class Content : public juce::Component, private juce::Timer {
public:
    explicit Content(DenoiseProcessor&);
    ~Content() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    static constexpr int baseW = 1200, baseH = 806;
private:
    void timerCallback() override;
    void analyseClicked();
    void refreshDiagnostic();
    void refreshAnalyseButton();
    void refreshSounds();
    void updateClicked();
    void refreshUpdateButton();
    void drawPlate(juce::Graphics&, juce::Rectangle<int>, const juce::String& title, const juce::String& eyebrow) const;

    DenoiseProcessor& proc;

    // header
    juce::TextButton updateBtn;
    Choice lookMode;
    juce::TooltipWindow tooltips { this, 500 };
    juce::SharedResourcePointer<Updater> updater;   // shared by all instances
    Updater::State lastUpdateState = Updater::State::Idle;
    juce::String sidechainText;
    bool sidechainLit = false;

    // 1. diagnostic
    juce::Label howTo, status, summary, sidechainHelp, tipLabel, offlineNote;
    juce::TextButton analyseBtn, forgetBtn;
    int lastDiagnosis = -1;
    bool wasAnalysing = false;

    // 2. clean-up stages
    static constexpr int kRows = 7;
    struct Row {
        std::unique_ptr<Toggle> toggle;
        StatusChip chip;
        juce::Label detail;
        juce::Rectangle<int> area;
    };
    Row rows[kRows];
    Knob noiseAmt, rumbleHz, bleedAmt, gateAmt, gateThr, ambAmt, reverbAmt;
    Choice humMode;

    // 3. recognised sounds
    SoundList sounds;
    juce::Viewport soundView;
    juce::Label soundsInfo;
    juce::TextButton clearSoundsBtn;

    // 4. listening
    Spectrum spectrum;
    juce::TextButton listenBtn;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> listenAtt;
    Knob output;
    juce::Label gateMeterLabel, nowLabel;

    juce::String footerText;
    juce::Rectangle<int> rDiag, rClean, rSounds, rListen;
};

} // namespace dmdui

class DenoiseEditor : public juce::AudioProcessorEditor {
public:
    explicit DenoiseEditor(DenoiseProcessor&);
    ~DenoiseEditor() override;
    void resized() override;
    void paint(juce::Graphics& g) override { g.fillAll(dmdui::colours::bg); }
    static constexpr int baseW = dmdui::Content::baseW, baseH = dmdui::Content::baseH;
private:
    dmdui::LookAndFeel lnf;
    dmdui::Content content;
};
