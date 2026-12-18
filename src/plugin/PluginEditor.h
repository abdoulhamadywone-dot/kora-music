// Koddé e Kossam — editor (French UI). Family look (brushed metal, screws, Sahel band, raised 3D
// knobs) in bordeaux and gold; layout in the spirit of a voice bender: two big knobs (Hauteur,
// Formant) on gold sockets, Flatten on the left, Mix on the right, and below them the tabs
// M1 · M2 · AM · PT · VOCODEUR · FOULE.
#pragma once
#include "PluginProcessor.h"
#include "../ui/Style.h"
#include <array>
#include <memory>

namespace kui {

using kossam::ui::Knob;
namespace colours = kossam::ui::colours;

// a switch bound to a parameter
class Toggle : public juce::Component {
public:
    Toggle(juce::AudioProcessorValueTreeState& st, const juce::String& id, const juce::String& text, const juce::String& style = "power");
    void resized() override { button.setBounds(getLocalBounds()); }
    juce::ToggleButton button;
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> att;
};

// a combo box bound to a choice / int parameter, with its caption above
class Choice : public juce::Component {
public:
    Choice(juce::AudioProcessorValueTreeState& st, const juce::String& id, const juce::String& caption,
           const juce::StringArray& itemsOverride = {});
    void resized() override;
    void paint(juce::Graphics&) override;
    juce::ComboBox box;
    juce::String caption;
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> att;
};

// 16 bars, drawn and dragged like a step sequencer (bipolar, -1..1)
class StepEditor : public juce::Component, private juce::Timer {
public:
    StepEditor(KossamProcessor& p, const char* mod);
    ~StepEditor() override;
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
private:
    void timerCallback() override { repaint(); }
    void setFrom(juce::Point<float> p);
    juce::Rectangle<float> area() const { return getLocalBounds().toFloat().reduced(6.0f, 6.0f); }
    KossamProcessor& proc;
    juce::String mod;
    int lastStep = -1;
    std::array<bool, 16> touching {};
};

// the curve of an LFO, and where it is now
class LfoView : public juce::Component, private juce::Timer {
public:
    LfoView(KossamProcessor& p, const char* mod, int slot);
    ~LfoView() override;
    void paint(juce::Graphics&) override;
private:
    void timerCallback() override { repaint(); }
    KossamProcessor& proc;
    juce::String mod;
    int slot;
};

class Content : public juce::Component, private juce::Timer {
public:
    explicit Content(KossamProcessor& p);
    ~Content() override;
    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;

    enum Tab { M1 = 0, M2, AM, PT, Vocoder, Choir, NumTabs };
    void showTab(int t);
    int currentTab() const { return tab; }
    Knob& pitchKnob() { return pitch; }
    Knob& formantKnob() { return formant; }
    juce::Component* page(int t) { return pages[(size_t) t].get(); }
    juce::TextButton& tabButton(int t) { return tabs[(size_t) t]; }

    static constexpr int W = 980, H = 640, headerH = 58, bandH = 12, footerH = 22;

    // window size memory
    float scaleMemory = 0.0f;
    std::function<void(float)> onScaleRestored;
    void setScaleMemory(float s);

private:
    void timerCallback() override;
    void rebuildPresetMenu();
    void presetChosen();
    void stepPreset(int delta);
    void savePreset();
    void loadPresetFile();
    void refreshUpdateButton();
    void updateClicked();
    void refreshFine();
    juce::Rectangle<int> benderArea() const { return { 10, headerH + bandH + 8, W - 20, 300 }; }
    juce::Rectangle<int> tabsArea() const { return { 10, headerH + bandH + 8 + 300 + 10, W - 20, H - footerH - 8 - (headerH + bandH + 8 + 300 + 10) }; }

    KossamProcessor& proc;
    juce::SharedResourcePointer<Updater> updater;
    int tab = Vocoder;

    // header
    juce::ComboBox presetBox;
    juce::TextButton prevBtn { juce::String::fromUTF8("‹") }, nextBtn { juce::String::fromUTF8("›") },
                     saveBtn { "Enregistrer" }, loadBtn { "Ouvrir" }, updateBtn;

    // bender
    Knob pitch { Knob::Big }, formant { Knob::Big }, mix { Knob::Big };
    Knob voiceLvl { Knob::Small }, outLvl { Knob::Small };
    Toggle flatten, link, fine, voiceOn, limiter, autotune;
    Choice flatNote;
    float linkStartPitch = 0, linkStartFormant = 0;
    int linkLead = 0;            // 1: Hauteur is dragged, 2: Formant is dragged
    bool lastFine = false;

    // tabs
    std::array<juce::TextButton, NumTabs> tabs;
    std::array<std::unique_ptr<juce::Component>, NumTabs> pages;
    struct ModPage;
    struct AmPage;
    struct PtPage;
    struct VocPage;
    struct ChoirPage;

    std::unique_ptr<juce::FileChooser> chooser;
    juce::Array<juce::File> userPresets;
    Updater::State lastUpdateState = Updater::State::Idle;
    juce::String footerText;
    int footerTick = 0, layoutDirtyTicks = 0;
    juce::String savedLayout;
    int knownLayoutSerial = 0;
};

} // namespace kui

class KossamEditor : public juce::AudioProcessorEditor {
public:
    explicit KossamEditor(KossamProcessor& p);
    ~KossamEditor() override;
    void resized() override;
    kui::Content& getContent() { return content; }
    float getScale() const { return scale; }
private:
    void applyScale(float s);
    kossam::ui::LookAndFeel lnf;
    kui::Content content;
    float scale = 1.0f;
    bool adjusting = false;
    juce::TooltipWindow tooltips { this, 600 };
};
