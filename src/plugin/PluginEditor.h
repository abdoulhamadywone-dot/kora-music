#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "Updater.h"

namespace kvui {

// Studio-hardware palette (brushed graphite, warm amber, teal LEDs)
namespace colours {
const juce::Colour bg       { 0xff111315 };
const juce::Colour shell    { 0xff191b1d };
const juce::Colour panel    { 0xff252729 };
const juce::Colour panelHi  { 0xff2c2e30 };
const juce::Colour line     { 0xff444342 };
const juce::Colour border   { 0xff514f49 };
const juce::Colour bevel    { 0xff716d65 };
const juce::Colour text     { 0xfff3eee4 };
const juce::Colour muted    { 0xffb9b2a5 };
const juce::Colour dim      { 0xff817b71 };
const juce::Colour accent   { 0xffe7a64a }; // amber
const juce::Colour accent2  { 0xffbd742f }; // burnt amber
const juce::Colour teal     { 0xff69c8bb };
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
    juce::Font getComboBoxFont(juce::ComboBox&) override { return juce::Font(juce::FontOptions(12.0f)); }
    juce::Font getPopupMenuFont() override { return juce::Font(juce::FontOptions(14.0f)); }
    juce::Font getTextButtonFont(juce::TextButton&, int) override { return juce::Font(juce::FontOptions(12.5f)); }
    juce::Label* createSliderTextBox(juce::Slider&) override;
    void drawTooltip(juce::Graphics&, const juce::String& text, int width, int height) override;
};

// A labelled rotary knob bound to a parameter (label above, value below)
class Knob : public juce::Component {
public:
    Knob(juce::AudioProcessorValueTreeState& s, const juce::String& paramId, const juce::String& label, bool small = false);
    void resized() override;
    juce::Slider slider;
    juce::Label label;
    bool small = false;
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};

// Toggle bound to a parameter. style: "pill" (metal switch), "chip" (lit label), "power" (switch in a title bar)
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

// Small level meter: horizontal bar (header, output) or vertical gain-reduction bar (compressor)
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

// Lissage display: the cut applied in each band (1 kHz .. 8 kHz) and the Niveleur gain
struct SmoothDisplay : public juce::Component {
    std::array<float, 13> cuts {};
    float levelerDb = 0.0f;
    bool active = true;
    void paint(juce::Graphics&) override;
};

class VoiceStrip : public juce::Component {
public:
    VoiceStrip(KoraVoxProcessor& p, int index);
    void resized() override;
    void paint(juce::Graphics&) override;
    void refresh(int mode, float targetMidi);
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    int index() const { return idx; }
    // drag by the header to reorder the cards
    std::function<void(VoiceStrip&, const juce::MouseEvent&, int phase)> onDrag; // phase 0 down, 1 drag, 2 up
    static constexpr int headerH = 26;
private:
    KoraVoxProcessor& proc;
    int idx;
    Toggle on;
    Knob interval, level, pan, formant, detune, delay;
    juce::Label target;
    int lastMode = -1;
    bool lastActive = true, grabbed = false;
};

// Small icon buttons in a module title bar
struct IconButton : public juce::Button {
    enum Icon { Detach, Dock, Hide };
    Icon icon;
    explicit IconButton(Icon i) : juce::Button({}), icon(i) {}
    void paintButton(juce::Graphics&, bool highlighted, bool down) override;
};

// A movable panel: title bar (drag to move), power switch, detach / dock, hide.
class Module : public juce::Component {
public:
    Module(int id, const juce::String& title, const juce::String& eyebrow, juce::Point<int> natural);
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void setPower(std::unique_ptr<Toggle> t);
    void setFloating(bool f);
    void setPowered(bool on);
    bool isFloating() const { return floating; }
    juce::Rectangle<int> body() const { return getLocalBounds().withTrimmedTop(titleH).reduced(12, 8); }

    const int id;
    const juce::String title, eyebrow;
    const juce::Point<int> natural;               // natural size (design units)
    std::function<void(juce::Rectangle<int> body)> layout;
    std::function<void(Module&, const juce::MouseEvent&, int phase)> onTitleDrag; // 0 down, 1 drag, 2 up
    std::function<void(Module&)> onDetach, onHide, onMenu;
    static constexpr int titleH = 38;

private:
    bool inTitle(juce::Point<int> p) const { return p.y < titleH; }
    std::unique_ptr<Toggle> power;
    IconButton detachBtn { IconButton::Detach }, hideBtn { IconButton::Hide };
    std::unique_ptr<juce::DropShadower> shadow;
    bool floating = false, powered = true, grabbed = false;
    juce::String powerText;
};

// Chip in the module bar: shows / hides a module; its LED shows whether the section is on
struct ModuleChip : public juce::Button {
    ModuleChip(const juce::String& name) : juce::Button(name) {}
    bool shown = true, powered = true;
    void paintButton(juce::Graphics&, bool highlighted, bool down) override;
};

// Where a dragged module would land
struct DropMarker : public juce::Component {
    juce::String text;
    DropMarker() { setInterceptsMouseClicks(false, false); }
    void paint(juce::Graphics&) override;
};

class Content : public juce::Component, private juce::Timer {
public:
    explicit Content(KoraVoxProcessor&);
    ~Content() override;
    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;

    enum ModuleId { Music, Lead, Double, Choir, Voices, Smooth, Eq, Comp, Space, Out, NumModules };

    // the interface arrangement (saved with the project and as the default for new instances)
    struct Layout {
        std::vector<int> order;                          // docking order of every module
        std::array<bool, NumModules> hidden {}, floating {};
        std::array<juce::Point<int>, NumModules> pos {};  // top-left of floating modules
        std::array<int, koravox::kNumVoices> voiceOrder {};
        float scale = 0.0f;                              // window scale (0 = automatic)
        Layout();
        juce::String toString() const;
        static Layout fromString(const juce::String&);
    };
    Layout layout;
    std::function<void()> onSizeChanged;                 // the editor follows the content size
    void setScaleMemory(float s);
    void applyLayout(const Layout& l, bool animate);
    Module* module(int id) { return modules[(size_t) id].get(); }

    static constexpr int maxInnerW = 1330, minW = 940, headerH = 64, barH = 34, footerH = 26, gap = 10;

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
    void relayout(bool animate);
    void layoutChrome();
    void layoutModules(bool animate);
    void layoutVoiceCards(juce::Rectangle<int> area, bool animate);
    void moduleDrag(Module&, const juce::MouseEvent&, int phase);
    void voiceDrag(VoiceStrip&, const juce::MouseEvent&, int phase);
    void showModuleMenu(Module&);
    void layoutChanged();
    juce::Rectangle<int> moduleArea() const;
    Module* dockedModuleAt(juce::Point<int>, const Module* except) const;

    KoraVoxProcessor& proc;

    // header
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

    // module bar
    std::vector<std::unique_ptr<ModuleChip>> chips;
    juce::TextButton resetLayoutBtn;
    juce::Label barCaption;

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

    // voice smoothing (1.4.0)
    Knob smoothAmt, smoothFin, leveler, velvet;
    SmoothDisplay smoothDisplay;
    juce::Label smoothInfo;

    // chain
    Knob inGain, hpf, eqLow, eqMud, eqPres, eqAir, deEss;
    Knob compThr, compRatio, compAtk, compRel, compGain;
    Knob echoMix, echoFb; Choice echoDiv; Toggle echoPP;
    Knob revMix, revSize, revDamp, revPre, revWidth;
    Knob output, mix; Toggle limiter;

    std::array<std::unique_ptr<Module>, NumModules> modules;
    std::array<const char*, NumModules> powerIds {};
    DropMarker dropMarker;

    // drag state
    juce::Point<int> dragOffset;
    bool dragging = false;
    Module* dropTarget = nullptr;
    bool dropAtEnd = false;
    VoiceStrip* voiceDropTarget = nullptr;
    juce::Rectangle<int> voiceArea;
    int dockedBottom = 0;

    int knownLayoutSerial = -1;
    juce::String savedLayout;        // last layout written to the default file
    int layoutDirtyTicks = -1;
    int footerTick = 1000;  // first timer tick fills the footer
    bool narrowHeader = false;
    juce::String footerText;
};

} // namespace kvui

class KoraVoxEditor : public juce::AudioProcessorEditor {
public:
    explicit KoraVoxEditor(KoraVoxProcessor&);
    ~KoraVoxEditor() override;
    void resized() override;
    void paint(juce::Graphics& g) override { g.fillAll(kvui::colours::bg); }
private:
    void followContent();
    kvui::LookAndFeel lnf;
    kvui::Content content;
    float scale = 0.85f;
    bool adjusting = false;
};
