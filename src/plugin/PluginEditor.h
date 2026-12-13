// Diagnostic Musique EQ — editor (French UI). Same family as KoraVox and Denoise: brushed-metal
// plates, screws, Sahel geometric band, metal switches and knobs, here in midnight blue and copper.
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "Updater.h"
#include "Fft.h"

namespace dequi {

namespace colours {
const juce::Colour bg       { 0xff0a0e15 };
const juce::Colour shell    { 0xff101621 };
const juce::Colour panel    { 0xff19212e };
const juce::Colour panelHi  { 0xff212b3b };
const juce::Colour line     { 0xff313e52 };
const juce::Colour border   { 0xff414f67 };
const juce::Colour bevel    { 0xff63728c };
const juce::Colour text     { 0xffeef2f7 };
const juce::Colour muted    { 0xffaeb8c8 };
const juce::Colour dim      { 0xff76829a };
const juce::Colour accent   { 0xffe3a66e }; // copper
const juce::Colour accent2  { 0xffa9774c }; // bronze
const juce::Colour teal     { 0xff5ec3c6 };
const juce::Colour amber    { 0xffe8b04a };
const juce::Colour red      { 0xffef6860 };
}
// one colour per band
juce::Colour bandColour(int band);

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

// The curve: analyser, grid, every band's curve and the total, draggable band points
class Display : public juce::Component {
public:
    explicit Display(EqProcessor& p);
    void refresh();                                 // ~30 times a second
    void paint(juce::Graphics&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    std::function<void(int)> onSelect;

private:
    float xFor(double hz) const;
    double hzFor(float x) const;
    float yFor(double db) const;
    double dbFor(float y) const;
    float ySpec(float db) const;
    juce::Point<float> nodePos(int band) const;
    int bandAt(juce::Point<float> p) const;
    double range() const;
    void setParam(int band, const char* what, float value);
    void gesture(int band, bool begin);
    void showMenu(int band);

    EqProcessor& proc;
    deq::Params params;
    float dynNow[deq::kBands] {};
    std::vector<float> bandCurve[deq::kBands], total;
    std::vector<float> specPre, specPost;           // per pixel, dBFS
    dmd::RealFft fft;
    std::vector<float> win, bufPre, bufPost, work;
    std::vector<dmd::cpx> bins;
    int hover = -1, dragging = -1;
    bool soloByDrag = false;
};

class Content : public juce::Component, private juce::Timer {
public:
    explicit Content(EqProcessor& p);
    ~Content() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    static constexpr int baseW = 1200, baseH = 770;
    static constexpr int headerH = 66, bandH = 20, footerH = 26, titleH = 32;

private:
    void timerCallback() override;
    void select(int band);
    void refreshBandPanel();
    void refreshUpdateButton();
    void updateClicked();
    void drawPlate(juce::Graphics&, juce::Rectangle<int>, const juce::String& title, const juce::String& eyebrow) const;

    EqProcessor& proc;
    juce::TextButton updateBtn;
    juce::TooltipWindow tooltips { this, 500 };
    juce::SharedResourcePointer<Updater> updater;
    Updater::State lastUpdateState = Updater::State::Idle;

    Display display;

    // band strip: select button + on/off switch per band
    juce::TextButton bandBtn[deq::kBands];
    std::unique_ptr<Toggle> bandOn[deq::kBands];

    // the selected band's controls (one set per band, only the selected one is shown)
    struct BandControls {
        std::unique_ptr<Choice> type, slope, place;
        std::unique_ptr<Knob> freq, gain, q, dyn, thr;
    };
    BandControls bc[deq::kBands];
    juce::TextButton listenBtn, resetBandBtn;
    juce::Label bandInfo;
    int selected = 2, shownType = -1;

    // output
    Knob output;
    Toggle autoGain;
    Choice analyser, scale;
    juce::Label meter;
    float meterPeak = 0.0f;
    int meterHold = 0;

    juce::Rectangle<int> rCurve, rBands, rBand, rOut;
};

} // namespace dequi

class EqEditor : public juce::AudioProcessorEditor {
public:
    explicit EqEditor(EqProcessor&);
    ~EqEditor() override;
    void resized() override;
    void paint(juce::Graphics& g) override { g.fillAll(dequi::colours::bg); }
    static constexpr int baseW = dequi::Content::baseW, baseH = dequi::Content::baseH;
private:
    dequi::LookAndFeel lnf;
    dequi::Content content;
};
