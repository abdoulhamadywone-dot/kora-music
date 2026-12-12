#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "Updater.h"

namespace kvui {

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

struct Meter : public juce::Component {
    float levelDb = -100, shown = -100;
    bool isGr = false;
    juce::String caption;
    void setLevel(float db) { levelDb = db; shown = std::max(db, shown - 1.5f); repaint(); }
    void paint(juce::Graphics&) override;
};

class VoiceStrip : public juce::Component {
public:
    VoiceStrip(KoraVoxProcessor& p, int index);
    void resized() override;
    void paint(juce::Graphics&) override;
    void refresh(int mode, float targetMidi);
private:
    KoraVoxProcessor& proc;
    int idx;
    Toggle on;
    Knob interval, level, pan, formant, detune, delay;
    juce::Label target;
    int lastMode = -1;
};

class Content : public juce::Component, private juce::Timer {
public:
    explicit Content(KoraVoxProcessor&);
    ~Content() override;
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override;
    void rebuildPresetMenu();
    void presetChosen();
    void stepPreset(int delta);
    void savePreset();
    void loadPresetFile();
    void drawPanel(juce::Graphics&, juce::Rectangle<int>, const juce::String& title) const;
    void updateClicked();
    void refreshUpdateButton();
    void keyDetectClicked();
    void refreshKeyDetect();

    KoraVoxProcessor& proc;

    // header
    juce::ComboBox presetBox;
    juce::TextButton prevBtn { "<" }, nextBtn { ">" }, saveBtn { "Sauver" }, loadBtn { "Ouvrir" };
    juce::TextButton updateBtn;
    juce::TooltipWindow tooltips { this, 500 };
    juce::SharedResourcePointer<Updater> updater; // shared by all KoraVox instances
    Updater::State lastUpdateState = Updater::State::Idle;
    Meter inMeter, outMeter, grMeter;
    juce::Array<juce::File> userPresets;
    std::unique_ptr<juce::FileChooser> chooser;

    // music
    Choice key, scale, mode, chordRoot, chordType;
    juce::Label noteDisplay, noteCaption;
    juce::TextButton keyDetectBtn;
    juce::Label keyStatus;
    juce::String keyResult;          // last applied / failed result, shown while not listening

    // lead
    Knob correction, retune, tuneHuman, flexTune, tuneVib, leadPitch, leadFormant, leadLevel;
    Toggle leadMute;
    juce::Label tunedCaption, tunedDisplay;

    // doubler
    Knob dblLevel, dblWidth, dblTight, dblDetune;

    // choir
    Knob harmLevel, glide, snap, humanize, sibGate;
    std::vector<std::unique_ptr<VoiceStrip>> strips;
    juce::Label midiInfo;

    // chain
    Knob inGain, hpf, eqLow, eqMud, eqPres, eqAir, deEss;
    Toggle compOn;
    Knob compThr, compRatio, compAtk, compRel, compGain;
    Knob echoMix, echoFb; Choice echoDiv; Toggle echoPP;
    Knob revMix, revSize, revDamp, revPre, revWidth;
    Knob output, mix; Toggle limiter;

    // panel rectangles (for painting)
    juce::Rectangle<int> rMusic, rLead, rDouble, rChoir, rEq, rComp, rSpace, rOut;
};

} // namespace kvui

class KoraVoxEditor : public juce::AudioProcessorEditor {
public:
    explicit KoraVoxEditor(KoraVoxProcessor&);
    ~KoraVoxEditor() override;
    void resized() override;
    void paint(juce::Graphics& g) override { g.fillAll(kvui::colours::bg); }
    static constexpr int baseW = 1280, baseH = 900;
private:
    kvui::LookAndFeel lnf;
    kvui::Content content;
};
