#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "Updater.h"

// KoraVox 2 — a studio pitch-correction look: deep slate panels, glowing blue arcs, large flat knobs,
// a central pitch display and a keyboard of the scale, on three pages (Autotune, Harmonie, Mixage),
// at the size of a classic pitch-correction plugin window. Made By Diagnostic Music (Khus).
namespace kvui {

namespace colours {
const juce::Colour bg       { 0xff0f1216 };
const juce::Colour shell    { 0xff151a20 };
const juce::Colour panel    { 0xff1b2129 };
const juce::Colour panelHi  { 0xff222a33 };
const juce::Colour line     { 0xff2b343f };
const juce::Colour border   { 0xff323c48 };
const juce::Colour bevel    { 0xff44505e };
const juce::Colour text     { 0xffe9eef4 };
const juce::Colour muted    { 0xffa9b4c2 };
const juce::Colour dim      { 0xff6f7c8c };
const juce::Colour accent   { 0xff3ec3ff }; // electric blue
const juce::Colour accent2  { 0xff2f6dff }; // deep blue
const juce::Colour teal     { 0xff43e0c4 };
const juce::Colour amber    { 0xffffb547 };
const juce::Colour red      { 0xffff6470 };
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
    void drawPopupMenuBackground(juce::Graphics&, int width, int height) override;
};

class Knob : public juce::Component {
public:
    Knob(juce::AudioProcessorValueTreeState& s, const juce::String& paramId, const juce::String& label, bool small = false);
    void resized() override;
    void setBig(bool b) { big = b; slider.getProperties().set("big", b); resized(); }
    juce::Slider slider;
    juce::Label label;
    bool small = false, big = false;
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};

class Toggle : public juce::Component {
public:
    Toggle(juce::AudioProcessorValueTreeState& s, const juce::String& paramId, const juce::String& text,
           const juce::String& style = "pill");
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
    enum Kind { Level, Reduction };
    Kind kind = Level;
    bool vertical = false;
    float levelDb = -100, shown = -100;
    juce::String caption;
    void setLevel(float db) {
        levelDb = db;
        const float next = kind == Level ? std::max(db, shown - 1.5f) : db;
        if (std::abs(next - shown) > 0.05f) { shown = next; repaint(); }
    }
    void paint(juce::Graphics&) override;
};

struct SmoothDisplay : public juce::Component {
    std::array<float, 13> cuts {};
    float levelerDb = 0.0f;
    bool active = true;
    void paint(juce::Graphics&) override;
};

// the central display: sung note, corrected note, deviation meter, the pitch over the last seconds,
// and a keyboard showing the notes of the key and scale
class PitchView : public juce::Component {
public:
    void push(float sungMidi, float correctedMidi, uint16_t scaleMask, bool active);
    void paint(juce::Graphics&) override;
private:
    static constexpr int kHistory = 240;           // 8 s at 30 frames per second
    std::array<float, kHistory> sung {}, tuned {};
    int write = 0, count = 0;
    float lastSung = 0, lastTuned = 0, centre = 60.0f;
    uint16_t mask = 0xfff;
    bool on = true;
};

class VoiceStrip : public juce::Component {
public:
    VoiceStrip(KoraVoxProcessor& p, int index);
    void resized() override;
    void paint(juce::Graphics&) override;
    void refresh(int mode, float targetMidi);
    void mouseDown(const juce::MouseEvent&) override;
    void paintOverChildren(juce::Graphics&) override;
    int index() const { return idx; }
    bool isActive() const { return on.button.getToggleState(); }
    void activate();            // switches the voice on (and the choir, if it was off)
    static constexpr int headerH = 26;
private:
    KoraVoxProcessor& proc;
    int idx;
    Toggle on;
    Knob interval, level, pan, formant, detune, delay;
    juce::Label target;
    int lastMode = -1;
    bool lastActive = true;
};

// a panel with a title bar and, for a switchable section, an "Actif" switch
class Module : public juce::Component {
public:
    Module(int id, const juce::String& title, const juce::String& eyebrow);
    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;
    void setPower(std::unique_ptr<Toggle> t);
    void setPowered(bool on);
    juce::Rectangle<int> body() const { return getLocalBounds().withTrimmedTop(titleH).reduced(12, 6); }

    const int id;
    const juce::String title, eyebrow;
    std::function<void(juce::Rectangle<int> body)> layout;
    static constexpr int titleH = 32;
    bool isPowered() const { return powered; }

private:
    std::unique_ptr<Toggle> power;
    bool powered = true;
};

class Content : public juce::Component, private juce::Timer {
public:
    explicit Content(KoraVoxProcessor&);
    ~Content() override;
    void paint(juce::Graphics&) override;
    void resized() override;

    enum ModuleId { Display, Tune, Lead, Double, Choir, Voices, Smooth, Eq, Comp, Space, Out, NumModules };
    enum Page { AutotunePage, HarmonyPage, MixPage, NumPages };

    // what the window remembers with the project: the page shown and the window size
    struct Layout {
        int page = AutotunePage;
        float scale = 0.0f;                              // window scale (0 = automatic)
        juce::String toString() const;
        static Layout fromString(const juce::String&);
    };
    Layout layout;
    void setScaleMemory(float s);
    void showPage(int page);
    int currentPage() const { return layout.page; }
    Module* module(int id) { return modules[(size_t) id].get(); }
    juce::TextButton& pageButton(int p) { return pageTabs[(size_t) p]; }
    static int pageOf(int moduleId);
    std::function<void(float)> onScaleRestored;      // a project brought back its window size

    static constexpr int W = 1000, H = 640, headerH = 56, rowY = 56, rowH = 58, pageY = 120, footerH = 24, gap = 10;

private:
    void timerCallback() override;
    void rebuildPresetMenu();
    void presetChosen();
    void stepPreset(int delta);
    void savePreset();
    void loadPresetFile();
    void updateClicked();
    void refreshUpdateButton();
    void keyDetectClicked();
    void refreshKeyDetect();

    void buildModules();
    void layoutChrome();
    void layoutPages();
    void layoutChanged();

    KoraVoxProcessor& proc;

    juce::ComboBox presetBox;
    juce::TextButton prevBtn { juce::String::fromUTF8("‹") }, nextBtn { juce::String::fromUTF8("›") },
                     saveBtn { "Enregistrer" }, loadBtn { "Ouvrir" };
    juce::TextButton updateBtn;
    juce::TooltipWindow tooltips { this, 600 };
    juce::SharedResourcePointer<Updater> updater; // shared by all KoraVox instances
    Updater::State lastUpdateState = Updater::State::Idle;
    Meter inMeter, outMeter, grMeter, outBar;
    juce::Array<juce::File> userPresets;
    std::unique_ptr<juce::FileChooser> chooser;
    bool signal = false;

    std::array<juce::TextButton, NumPages> pageTabs;

    Choice key, scale, mode, chordRoot, chordType;
    juce::Label noteDisplay, noteCaption;
    juce::TextButton keyDetectBtn;
    juce::Label keyStatus;
    juce::String keyResult;          // last applied / failed result, shown while not listening

    PitchView pitchView;
    Knob correction, retune, tuneHuman, flexTune, tuneVib, leadPitch, leadFormant, leadLevel;
    Toggle leadMute;
    juce::Label tunedCaption, tunedDisplay;

    Knob dblLevel, dblWidth, dblTight, dblDetune;

    Knob harmLevel, glide, snap, humanize, sibGate;
    std::vector<std::unique_ptr<VoiceStrip>> strips;
    juce::Label midiInfo;

    Knob smoothAmt, smoothFin, leveler, velvet;
    SmoothDisplay smoothDisplay;
    juce::Label smoothInfo;

    Knob inGain, hpf, eqLow, eqMud, eqPres, eqAir, deEss;
    Knob compThr, compRatio, compAtk, compRel, compGain;
    Knob echoMix, echoFb; Choice echoDiv; Toggle echoPP;
    Knob revMix, revSize, revDamp, revPre, revWidth;
    Knob output, mix; Toggle limiter;

    std::array<std::unique_ptr<Module>, NumModules> modules;
    std::array<const char*, NumModules> powerIds {};

    int knownLayoutSerial = -1;
    juce::String savedLayout;        // last layout written to the default file
    int layoutDirtyTicks = -1;
    int footerTick = 1000;  // first timer tick fills the footer
    juce::String footerText;
};

} // namespace kvui

class KoraVoxEditor : public juce::AudioProcessorEditor {
public:
    explicit KoraVoxEditor(KoraVoxProcessor&);
    ~KoraVoxEditor() override;
    void resized() override;
    void paint(juce::Graphics& g) override { g.fillAll(kvui::colours::bg); }
    kvui::Content& getContent() { return content; }
    float getScale() const { return scale; }
private:
    void applyScale(float s);
    kvui::LookAndFeel lnf;
    kvui::Content content;
    float scale = 1.0f;
    bool adjusting = false;
};
