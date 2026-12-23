// LAABAL — editor (French UI), family look (metal plates, screws, Sahel band, raised 3D knobs), bottle green
// and gold. Top: the curve. Middle: the 8 bands. Bottom: the selected band, then the output and its needle.
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "Updater.h"
#include "Fft.h"
#include "../ui/Style.h"

namespace dequi {

namespace colours = fam::ui::colours;
using fam::ui::Knob;
juce::Colour bandColour(int band);          // one colour per band

class Toggle : public juce::Component {
public:
    Toggle(juce::AudioProcessorValueTreeState& s, const juce::String& paramId, const juce::String& text, const juce::String& style);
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
    float vu = -60.0f;                              // output level, 0 VU = -18 dBFS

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
    static constexpr int W = 1000, H = 640, headerH = 48, bandH = 8, footerH = 18;
    void choosePreset(int i);
    void select(int band);
    void stopForSnapshot() { stopTimer(); repaint(); }

    juce::TextButton updateBtn, presetBtn, prevBtn, nextBtn;
    juce::TextButton bandBtn[deq::kBands];
    std::unique_ptr<Toggle> bandOn[deq::kBands];
    // the selected band's controls (one set per band, only the selected one is shown)
    struct BandControls {
        std::unique_ptr<Choice> type, slope, place;
        std::unique_ptr<Knob> freq, gain, q, dyn, thr;
    };
    BandControls bc[deq::kBands];
    juce::TextButton listenBtn, resetBandBtn;

private:
    void timerCallback() override;
    void refreshBandPanel();
    void refreshUpdateButton();
    void updateClicked();
    void paintMeter(juce::Graphics&);

    EqProcessor& proc;
    juce::TooltipWindow tooltips { this, 500 };
    juce::SharedResourcePointer<Updater> updater;
    Updater::State lastUpdateState = Updater::State::Idle;
    Display display;
    int selected = 2, shownType = -1;
    Knob output;
    Toggle autoGain;
    Choice analyser, scale;
    float needle = -40.0f, clip = 0.0f;
    juce::Rectangle<int> rBands, rBand, rMeter;
};

} // namespace dequi

class EqEditor : public juce::AudioProcessorEditor {
public:
    explicit EqEditor(EqProcessor&);
    ~EqEditor() override;
    void resized() override;
    void paint(juce::Graphics& g) override { g.fillAll(juce::Colour(0xff06110c)); }
    static constexpr int baseW = dequi::Content::W, baseH = dequi::Content::H;
    dequi::Content& getContent() { return content; }
private:
    fam::ui::LookAndFeel lnf;
    dequi::Content content;
};
