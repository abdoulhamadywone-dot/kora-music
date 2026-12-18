// Diagnostic Musique Denoise — editor (see PluginEditor.h)
#include "PluginEditor.h"

using namespace dmdui;

static juce::String U(const char* s) { return juce::String::fromUTF8(s); }
static juce::Font font(float size, bool bold = false) {
    return juce::Font(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain));
}
static juce::Font spaced(float size, float kerning, bool bold = false) {
    return font(size, bold).withExtraKerningFactor(kerning);
}
static juce::String decimal(float v, int places) { return juce::String(v, places).replaceCharacter('.', ','); }
static juce::String dbfs(float v) { return juce::String(juce::roundToInt(v)) + " dBFS"; }
static juce::String duration(float s) {
    if (s < 10.0f) return decimal(s, 1) + " s";
    if (s < 600.0f) return juce::String(juce::roundToInt(s)) + " s";
    return juce::String(juce::roundToInt(s / 60.0f)) + " min";
}

// ============================================================================ drawing helpers
// the MBAAWKA family look (src/ui/Style.cpp), in the Denoise colours
using style::drawScrew;
using style::drawSwitch;
using style::drawLed;
using style::drawMotifBand;
using style::drawScreen;
using style::brushedLightTexture;
static void drawRule(juce::Graphics& g, float x0, float x1, float y) {
    g.setColour(juce::Colours::black.withAlpha(0.22f));
    g.drawLine(x0, y, x1, y, 1.0f);
    g.setColour(juce::Colours::white.withAlpha(0.7f));
    g.drawLine(x0, y + 1, x1, y + 1, 1.0f);
    const float cx = (x0 + x1) * 0.5f;
    juce::Path d;
    d.addTriangle(cx - 4, y + 0.5f, cx, y - 3.5f, cx + 4, y + 0.5f);
    d.addTriangle(cx - 4, y + 0.5f, cx, y + 4.5f, cx + 4, y + 0.5f);
    g.setColour(colours::accent.withAlpha(0.4f));
    g.fillPath(d);
}

// ============================================================================ LookAndFeel
LookAndFeel::LookAndFeel() {
#if JUCE_WINDOWS
    setDefaultSansSerifTypefaceName("Segoe UI");
#endif
    setColour(juce::Slider::rotarySliderFillColourId, colours::accent);
    setColour(juce::Label::textColourId, colours::text);
    setColour(juce::ToggleButton::textColourId, colours::muted);
    setColour(juce::AlertWindow::backgroundColourId, juce::Colour(0xff222426));
    setColour(juce::AlertWindow::textColourId, style::colours::text);
    setColour(juce::AlertWindow::outlineColourId, style::colours::border);
    setColour(juce::ScrollBar::thumbColourId, colours::accent2);
}

void LookAndFeel::drawToggleButton(juce::Graphics& g, juce::ToggleButton& b, bool hi, bool) {
    const auto style = b.getProperties()["style"].toString();
    const bool on = b.getToggleState();
    auto r = b.getLocalBounds().toFloat();
    if (style == "check") {
        // a tick box: ticked = this sound is removed
        const bool heard = b.getProperties()["heard"];
        const juce::Rectangle<float> box(6.0f, r.getCentreY() - 7.5f, 15.0f, 15.0f);
        if (on) {
            juce::ColourGradient gr(juce::Colour(0xffb391ff), box.getX(), box.getY(), juce::Colour(0xff6339c4), box.getX(), box.getBottom(), false);
            g.setGradientFill(gr);
            g.fillRoundedRectangle(box, 3.0f);
            juce::Path tick;
            tick.startNewSubPath(box.getX() + 3.5f, box.getCentreY() + 0.2f);
            tick.lineTo(box.getX() + 6.3f, box.getBottom() - 3.8f);
            tick.lineTo(box.getRight() - 3.2f, box.getY() + 3.6f);
            g.setColour(juce::Colours::white);
            g.strokePath(tick, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        } else {
            juce::ColourGradient gr(juce::Colour(0xffcfc8dc), box.getX(), box.getY(), juce::Colour(0xfff3f0f8), box.getX(), box.getBottom(), false);
            g.setGradientFill(gr);
            g.fillRoundedRectangle(box, 3.0f);
        }
        g.setColour(hi ? colours::accent2 : (on ? juce::Colour(0xff4b2d99) : juce::Colour(0xff8f88a2)));
        g.drawRoundedRectangle(box, 3.0f, 1.0f);
        const float nameW = (float) (double) b.getProperties().getWithDefault("nameW", (double) r.getWidth());
        g.setFont(font(12.5f, heard));
        g.setColour(heard ? colours::text : (on ? colours::muted : colours::dim));
        g.drawText(b.getButtonText(), juce::Rectangle<float>(40.0f, 0.0f, nameW, r.getHeight()), juce::Justification::centredLeft, true);
        return;
    }
    // metal switch, text on its right
    const float th = std::min(r.getHeight() - 4.0f, 16.0f);
    const juce::Rectangle<float> t(r.getX() + 1.0f, r.getCentreY() - th * 0.5f, th * 1.85f, th);
    drawSwitch(g, t, on, hi);
    if (b.getButtonText().isNotEmpty()) {
        g.setColour(on ? colours::text : colours::muted);
        g.setFont(font(13.0f, true));
        g.drawText(b.getButtonText(), r.withTrimmedLeft(t.getWidth() + 8.0f), juce::Justification::centredLeft, true);
    }
}

void LookAndFeel::drawScrollbar(juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical,
                                int thumbStart, int thumbSize, bool over, bool down) {
    auto track = juce::Rectangle<float>((float) x, (float) y, (float) w, (float) h).reduced(2.0f);
    g.setColour(juce::Colours::black.withAlpha(0.10f));
    g.fillRoundedRectangle(track, 3.0f);
    if (thumbSize <= 0) return;
    auto thumb = vertical ? juce::Rectangle<float>(track.getX(), (float) thumbStart + 2.0f, track.getWidth(), (float) thumbSize - 4.0f)
                          : juce::Rectangle<float>((float) thumbStart + 2.0f, track.getY(), (float) thumbSize - 4.0f, track.getHeight());
    g.setColour(colours::accent2.withAlpha(down ? 0.95f : (over ? 0.8f : 0.6f)));
    g.fillRoundedRectangle(thumb, 3.0f);
}

// ============================================================================ widgets
Knob::Knob(juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& text, juce::Colour c) {
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 80, 14);
    slider.setColour(juce::Slider::rotarySliderFillColourId, c);
    slider.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.setPopupDisplayEnabled(false, false, nullptr);
    slider.setMouseDragSensitivity(220);
    addAndMakeVisible(slider);
    label.setText(text, juce::dontSendNotification);
    label.setJustificationType(juce::Justification::centred);
    label.setFont(font(11.5f));
    label.setColour(juce::Label::textColourId, colours::muted);
    label.setInterceptsMouseClicks(false, false);
    label.setMinimumHorizontalScale(0.7f);
    addAndMakeVisible(label);
    att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(s, id, slider);
    if (auto* p = s.getParameter(id)) slider.setDoubleClickReturnValue(true, p->convertFrom0to1(p->getDefaultValue()));
}

void Knob::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromTop(14).expanded(6, 0));
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, r.getWidth() + 10, 14);
    slider.setBounds(r);
}

Toggle::Toggle(juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& text) {
    button.setButtonText(text);
    button.getProperties().set("style", "switch");
    addAndMakeVisible(button);
    att = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(s, id, button);
}

Choice::Choice(juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& text) {
    if (auto* p = dynamic_cast<juce::AudioParameterChoice*>(s.getParameter(id)))
        box.addItemList(p->choices, 1);
    addAndMakeVisible(box);
    label.setText(text, juce::dontSendNotification);
    label.setFont(font(11.0f));
    label.setColour(juce::Label::textColourId, colours::muted);
    label.setBorderSize({ 0, 2, 0, 0 });
    addAndMakeVisible(label);
    att = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(s, id, box);
}

void Choice::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromTop(16));
    box.setBounds(r.removeFromTop(28));
}

// ============================================================================ status chip
void StatusChip::paint(juce::Graphics& g) {
    if (kind == Kind::None && text.isEmpty()) return;
    auto r = getLocalBounds().toFloat().reduced(0.5f);
    juce::Colour c = colours::dim;
    bool filled = false;
    switch (kind) {
        case Kind::Found:     c = colours::amber; filled = true; break;
        case Kind::Suspected: c = colours::amber.withAlpha(0.8f); break;
        case Kind::Clean:     c = colours::teal; break;
        case Kind::Busy:      c = colours::muted; break;
        case Kind::None:      c = colours::border; break;
    }
    if (filled) {
        g.setColour(c.withAlpha(0.16f));
        g.fillRoundedRectangle(r, r.getHeight() * 0.5f);
    }
    g.setColour(c);
    g.drawRoundedRectangle(r, r.getHeight() * 0.5f, 1.1f);
    g.setFont(spaced(10.5f, 0.06f, true));
    g.drawText(text, r, juce::Justification::centred);
}

// ============================================================================ spectrum
static constexpr double kLoHz = 30.0, kHiHz = 20000.0;
static constexpr float kTopDb = -10.0f, kBottomDb = -110.0f;

float Spectrum::xFor(double hz) const {
    const double t = std::log(hz / kLoHz) / std::log(kHiHz / kLoHz);
    return (float) (t * getWidth());
}

float Spectrum::yFor(float db) const {
    const float t = (kTopDb - juce::jlimit(kBottomDb, kTopDb, db)) / (kTopDb - kBottomDb);
    return t * (float) getHeight();
}

void Spectrum::refresh() {
    if (! engine.getSpectrum(view)) return;
    const size_t n = (size_t) view.bins;
    if (in.size() != n) { in = view.input; out = view.output; bg = view.noise; }
    for (size_t k = 0; k < n; ++k) {
        // fast up, slower down: readable without hiding what happens
        auto follow = [](float& s, float v) { s = v > s ? v : s + 0.35f * (v - s); };
        follow(in[k], view.input[k]);
        follow(out[k], view.output[k]);
        bg[k] += 0.2f * (view.noise[k] - bg[k]);
    }
    repaint();
}

juce::Path Spectrum::curve(const std::vector<float>& db, bool closed) const {
    juce::Path p;
    if (db.empty() || view.binHz <= 0) return p;
    bool started = false;
    float lastX = -10.0f, peak = -200.0f;
    for (size_t k = 1; k < db.size(); ++k) {
        const double f = (double) k * view.binHz;
        if (f < kLoHz * 0.9) continue;
        if (f > kHiHz) break;
        const float x = xFor(f);
        peak = juce::jmax(peak, db[k]);
        if (x - lastX < 1.5f && k + 1 < db.size()) continue;   // one point per ~2 pixels (peak kept)
        const float y = yFor(peak);
        if (! started) {
            if (closed) { p.startNewSubPath(x, (float) getHeight()); p.lineTo(x, y); }
            else p.startNewSubPath(x, y);
            started = true;
        } else {
            p.lineTo(x, y);
        }
        lastX = x;
        peak = -200.0f;
    }
    if (closed && started) { p.lineTo(lastX, (float) getHeight()); p.closeSubPath(); }
    return p;
}

void Spectrum::paint(juce::Graphics& g) {
    auto r = getLocalBounds().toFloat();
    juce::ColourGradient bgGrad(juce::Colour(0xff0c0d0e), 0, 0, juce::Colour(0xff161718), 0, r.getHeight(), false);
    g.setGradientFill(bgGrad);
    g.fillRoundedRectangle(r, 5.0f);
    g.saveState();
    g.reduceClipRegion(getLocalBounds());

    g.setFont(font(10.0f));
    for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 }) {
        const float x = xFor(f);
        g.setColour(colours::scrLine.withAlpha(0.6f));
        g.drawVerticalLine(juce::roundToInt(x), 0.0f, r.getHeight());
        g.setColour(colours::scrDim.withAlpha(0.8f));
        const juce::String t = f >= 1000 ? juce::String((int) (f / 1000)) + "k" : juce::String((int) f);
        g.drawText(t, juce::Rectangle<float>(x + 2, r.getHeight() - 13, 30, 12), juce::Justification::left);
    }
    for (float db = -80.0f; db <= -20.0f; db += 20.0f) {
        const float y = yFor(db);
        g.setColour(colours::scrLine.withAlpha(0.45f));
        g.drawHorizontalLine(juce::roundToInt(y), 0.0f, r.getWidth());
        g.setColour(colours::scrDim.withAlpha(0.7f));
        g.drawText(juce::String((int) db), juce::Rectangle<float>(r.getWidth() - 34, y - 12, 30, 11), juce::Justification::right);
    }

    g.setColour(juce::Colours::white.withAlpha(0.08f));
    g.fillPath(curve(in, true));
    g.setColour(colours::scrDim.withAlpha(0.75f));
    g.strokePath(curve(in, false), juce::PathStrokeType(1.0f));
    g.setColour(colours::scrTeal.withAlpha(0.85f));
    g.strokePath(curve(bg, false), juce::PathStrokeType(1.2f, juce::PathStrokeType::curved));
    g.setColour(colours::scrViolet);
    g.strokePath(curve(out, false), juce::PathStrokeType(1.6f, juce::PathStrokeType::curved));

    // legend
    g.setFont(font(11.0f, true));
    float lx = 8.0f;
    auto legend = [&](juce::Colour c, const juce::String& t) {
        g.setColour(c);
        g.fillRoundedRectangle(lx, 9.0f, 10.0f, 3.0f, 1.5f);
        g.drawText(t, juce::Rectangle<float>(lx + 14, 3, 120, 14), juce::Justification::left);
        lx += 22.0f + (float) juce::GlyphArrangement::getStringWidthInt(g.getCurrentFont(), t);
    };
    legend(colours::scrDim, U("Entrée"));
    legend(colours::scrViolet, U("Sortie"));
    legend(colours::scrTeal, U("Fond mesuré"));
    g.restoreState();
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.drawRoundedRectangle(r.reduced(0.5f), 5.0f, 1.0f);
    g.setColour(juce::Colours::white.withAlpha(0.05f));
    g.drawHorizontalLine(getHeight() - 1, 4.0f, r.getWidth() - 4.0f);
}

// ============================================================================ recognised sounds
SoundRow::SoundRow(int c) : category(c) {
    const auto& cat = dmd::kCategories[c];
    tick.setButtonText(U(cat.name));
    tick.getProperties().set("style", "check");
    tick.getProperties().set("heard", false);
    tick.setTooltip(U(cat.name) + " : " + U(cat.hint)
                    + U(".\nCoché : enlevé (même s'il est aussi fort que la voix, quand il ne la recouvre pas). "
                        "Décoché : gardé."));
    addAndMakeVisible(tick);
}

bool SoundRow::update(bool removed, int n, bool isLive) {
    bool changed = false;
    if (tick.getToggleState() != removed) { tick.setToggleState(removed, juce::dontSendNotification); changed = true; }
    if (n != count) {
        if ((n > 0) != (count > 0)) tick.getProperties().set("heard", n > 0);
        count = n;
        changed = true;
    }
    if (isLive != live) { live = isLive; changed = true; }
    if (changed) repaint();
    return changed;
}

void SoundRow::paintOverChildren(juce::Graphics& g) {
    const auto r = getLocalBounds().toFloat();
    const bool removed = tick.getToggleState();
    if (live) {
        g.setColour((removed ? colours::red : colours::teal).withAlpha(0.10f));
        g.fillRoundedRectangle(r.reduced(1.0f), 4.0f);
    }
    drawLed(g, { 30.0f, r.getCentreY() }, 3.0f, removed ? colours::red : colours::teal, live);
    const float nameW = (float) (double) tick.getProperties().getWithDefault("nameW", 120.0);
    const float hx = 40.0f + nameW + 8.0f, secW = 46.0f;
    g.setFont(font(11.0f));
    g.setColour(colours::dim.withAlpha(count > 0 ? 0.95f : 0.7f));
    g.drawText(U(dmd::kCategories[category].hint), juce::Rectangle<float>(hx, 0.0f, r.getWidth() - hx - secW - 4.0f, r.getHeight()),
               juce::Justification::centredLeft, true);
    g.setFont(font(11.5f, count > 0));
    g.setColour(count > 0 ? colours::muted : colours::dim.withAlpha(0.6f));
    g.drawText(count > 0 ? duration((float) (count * dmd::kPatchHopSeconds)) : U("—"),
               juce::Rectangle<float>(r.getWidth() - secW - 6.0f, 0.0f, secW, r.getHeight()), juce::Justification::centredRight);
}

SoundList::SoundList(DenoiseProcessor& p) : proc(p) {
    for (int c = 0; c < dmd::kNumCategories; ++c) {
        auto row = std::make_unique<SoundRow>(c);
        const float w = juce::GlyphArrangement::getStringWidth(font(12.5f, true), row->tick.getButtonText()) + 2.0f;
        row->tick.getProperties().set("nameW", (double) std::min(w, 168.0f));
        row->tick.onClick = [this, c] {
            if (auto* r = rows[(size_t) c].get()) proc.setSoundRemoved(c, r->tick.getToggleState());
        };
        addAndMakeVisible(*row);
        rows.push_back(std::move(row));
        order.push_back(c);
    }
    numHeard = 0;
}

int SoundList::contentHeight() const {
    const int rest = dmd::kNumCategories - std::max(0, numHeard);
    return (numHeard > 0 ? headerH + numHeard * rowH : headerH + 20) + (rest > 0 ? headerH + rest * rowH : 0) + 4;
}

void SoundList::refresh(const dmd::SceneReport& s) {
    const unsigned int mask = proc.getRemoveMask();
    std::vector<int> o;
    int heard = 0;
    for (int c = 0; c < dmd::kNumCategories; ++c)
        if (s.count[c] > 0) { o.push_back(c); ++heard; }
    for (int c = 0; c < dmd::kNumCategories; ++c)
        if (s.count[c] <= 0) o.push_back(c);
    const bool relayout = o != order || heard != numHeard;
    order = o;
    numHeard = heard;
    for (int c = 0; c < dmd::kNumCategories; ++c)
        rows[(size_t) c]->update(((mask >> c) & 1u) != 0, s.count[c], s.live[c] >= 1.0f);
    if (relayout) {
        layoutRows();
        repaint();
    }
}

void SoundList::layoutRows() {
    const int w = getWidth();
    int y = headerH;
    if (numHeard <= 0) y += 20;
    sepY = -1;
    for (size_t i = 0; i < order.size(); ++i) {
        if ((int) i == std::max(0, numHeard) && i < order.size()) {
            sepY = y;
            y += headerH;
        }
        rows[(size_t) order[i]]->setBounds(0, y, w, rowH);
        y += rowH;
    }
}

void SoundList::paint(juce::Graphics& g) {
    auto header = [&](int y, const juce::String& t) {
        g.setFont(spaced(9.5f, 0.12f, true));
        g.setColour(colours::accent2);
        g.drawText(t, 6, y + 4, getWidth() - 12, headerH - 6, juce::Justification::bottomLeft, true);
        g.setColour(juce::Colours::black.withAlpha(0.16f));
        g.drawHorizontalLine(y + headerH - 1, 6.0f, (float) getWidth() - 6.0f);
        g.setColour(juce::Colours::white.withAlpha(0.7f));
        g.drawHorizontalLine(y + headerH, 6.0f, (float) getWidth() - 6.0f);
    };
    if (numHeard > 0) {
        header(0, U("ENTENDUS DANS LA PISTE  ·  DURÉE"));
    } else {
        header(0, U("ENTENDUS DANS LA PISTE"));
        g.setFont(font(12.0f));
        g.setColour(colours::dim);
        g.drawText(U("Rien pour l'instant : lancez la lecture."), 8, headerH, getWidth() - 16, 20, juce::Justification::centredLeft, true);
    }
    if (sepY >= 0 && numHeard < dmd::kNumCategories)
        header(sepY, U("PAS ENTENDUS  ·  COCHÉS = ENLEVÉS S'ILS ARRIVENT"));
    // stripes for readability
    for (size_t i = 0; i < order.size(); ++i)
        if (i % 2 == 1) {
            g.setColour(juce::Colour(0xff3a3150).withAlpha(0.045f));
            g.fillRect(rows[(size_t) order[i]]->getBounds().reduced(2, 0));
        }
}

// ============================================================================ main content
static void styleText(juce::Label& l, float size, juce::Colour c, bool bold = false) {
    l.setFont(font(size, bold));
    l.setColour(juce::Label::textColourId, c);
    l.setJustificationType(juce::Justification::topLeft);
    l.setMinimumHorizontalScale(1.0f);
}

namespace {
constexpr int headerH = 66, bandH = 20, footerH = 26, titleH = 34;
enum RowIndex { rNoise, rHum, rRumble, rBleed, rGate, rAmb, rReverb };
}

Content::Content(DenoiseProcessor& p)
    : proc(p),
      lookMode(p.apvts, ids::lookMode, U("MODE")),
      noiseAmt(p.apvts, ids::noiseAmt, U("Réduction")),
      rumbleHz(p.apvts, ids::rumbleHz, "Coupure", colours::accent2),
      bleedAmt(p.apvts, ids::bleedAmt, U("Réduction")),
      gateAmt(p.apvts, ids::gateAmt, U("Réduction")),
      gateThr(p.apvts, ids::gateThr, "Voix proche", colours::accent2),
      ambAmt(p.apvts, ids::ambAmt, U("Réduction")),
      reverbAmt(p.apvts, ids::reverbAmt, U("Réduction")),
      humMode(p.apvts, ids::humMode, U("Fréquence")),
      sounds(p),
      spectrum(p.engine),
      output(p.apvts, ids::output, "Sortie", colours::accent) {

    rows[rNoise].toggle = std::make_unique<Toggle>(p.apvts, ids::noiseOn, U("Souffle, air, bruit de fond"));
    rows[rHum].toggle = std::make_unique<Toggle>(p.apvts, ids::humOn, U("Ronflette électrique"));
    rows[rRumble].toggle = std::make_unique<Toggle>(p.apvts, ids::rumbleOn, U("Grondement grave"));
    rows[rBleed].toggle = std::make_unique<Toggle>(p.apvts, ids::bleedOn, U("Repisse du casque"));
    rows[rGate].toggle = std::make_unique<Toggle>(p.apvts, ids::gateOn, U("Voix et bruits autour"));
    rows[rAmb].toggle = std::make_unique<Toggle>(p.apvts, ids::ambOn, U("Ambiance sous la voix"));
    rows[rReverb].toggle = std::make_unique<Toggle>(p.apvts, ids::reverbOn, U("Écho de la pièce"));
    const char* tips[kRows] = {
        "Souffle de préampli, air de la pièce, ventilation : un bruit constant. Réduit partout, aussi sous la voix, "
        "sans la déformer (la réduction s'arrête à la valeur choisie).",
        "Ronflement du secteur (50 ou 60 Hz) et ses harmoniques, retiré par des filtres très étroits. Ils s'ouvrent "
        "d'eux-mêmes quand une note de la voix tombe sur la même fréquence.",
        "Vibrations, pas, manipulation du pied de micro : retirés sous la fréquence de coupure, sans décalage de phase.",
        "L'instrumental qui fuit du casque dans le micro. Avec l'instrumental branché sur le side-chain, le plugin "
        "apprend le trajet casque → micro et le soustrait, la voix n'est pas touchée.",
        "Les autres voix et les bruits autour du chanteur : baissés entre les phrases, et les sons reconnus cochés "
        "dans la liste (animaux, motos, klaxons...) enlevés même s'ils sont aussi forts que la voix. "
        "« Voix proche » : plus haut, seule la voix la plus proche du micro compte comme la voix.",
        "Le fond qui reste sous la voix pendant le chant (radio, rue, groupe électrogène, gens plus loin) : appris "
        "entre les phrases et retiré doucement de la voix, jamais plus que la réduction choisie.",
        "La réverbération de la pièce qui traîne après chaque mot : prédite à partir du temps de réverbération "
        "mesuré sur la prise et baissée. Le début des mots n'est pas touché.",
    };
    for (int i = 0; i < kRows; ++i) {
        auto& r = rows[i];
        r.toggle->button.setTooltip(U(tips[i]));
        addAndMakeVisible(*r.toggle);
        addAndMakeVisible(r.chip);
        styleText(r.detail, 12.0f, colours::dim);
        r.detail.setJustificationType(juce::Justification::centredLeft);
        r.detail.setMinimumHorizontalScale(0.85f);
        addAndMakeVisible(r.detail);
    }
    for (auto* c : std::initializer_list<juce::Component*> { &noiseAmt, &rumbleHz, &bleedAmt, &gateAmt, &gateThr, &ambAmt, &reverbAmt,
                                                              &humMode, &lookMode, &spectrum, &listenBtn, &output, &gateMeterLabel,
                                                              &nowLabel, &updateBtn, &howTo, &status, &summary, &sidechainHelp,
                                                              &tipLabel, &offlineNote, &analyseBtn, &forgetBtn, &soundView, &soundsInfo,
                                                              &clearSoundsBtn })
        addAndMakeVisible(c);

    noiseAmt.slider.setTooltip(U("Jusqu'où le bruit constant est baissé. 12 dB : naturel ; au-delà, à écouter."));
    bleedAmt.slider.setTooltip(U("Ce qui reste de repisse après la soustraction est baissé d'autant au maximum."));
    gateAmt.slider.setTooltip(U("De combien les sons autour de la voix sont baissés."));
    gateThr.slider.setTooltip(U("Priorité à la voix la plus proche du micro. + : seule la voix forte et proche compte comme "
                                "la voix, les voix plus loin sont baissées. − : protège les fins de phrases très douces."));
    ambAmt.slider.setTooltip(U("Jusqu'où le fond est retiré de la voix. 10 dB : naturel."));
    reverbAmt.slider.setTooltip(U("De combien la traîne de la pièce est baissée. 6 dB : la voix sèche sans paraître étouffée."));
    rumbleHz.slider.setTooltip(U("Tout ce qui est sous cette fréquence est retiré (70 Hz convient à la plupart des voix)."));
    humMode.box.setTooltip(U("Auto : la fréquence trouvée par le diagnostic (50 Hz si aucun diagnostic)."));
    lookMode.box.setTooltip(U("Direct (recommandé) : environ 40 ms de latence, la lecture et la pause répondent tout de suite. "
                              "Les sons autour sont listés et les silences sont nettoyés. "
                              "Anticipation 1,2 s : le plugin écoute 1,2 s en avance pour enlever aussi les sons reconnus "
                              "(chien, klaxon...) dès leur premier instant ; Cubase compense ce délai mais la lecture démarre "
                              "plus lentement. À garder pour l'export final."));
    lookMode.label.setFont(spaced(9.0f, 0.14f, true));

    listenBtn.setButtonText(U("Écouter ce qui est enlevé"));
    listenBtn.setClickingTogglesState(true);
    listenBtn.setTooltip(U("Fait entendre uniquement ce que le plugin retire : il ne doit pas y avoir de voix dedans."));
    listenAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.apvts, ids::listen, listenBtn);
    styleText(gateMeterLabel, 12.0f, colours::dim);
    gateMeterLabel.setJustificationType(juce::Justification::centredLeft);
    styleText(nowLabel, 12.0f, colours::muted);
    nowLabel.setJustificationType(juce::Justification::topLeft);

    styleText(howTo, 12.5f, colours::text.withAlpha(0.85f));
    howTo.setText(U("Lancez la lecture de votre piste vocale (idéalement la chanson entière), cliquez sur « Analyser », "
                    "puis cliquez de nouveau pour terminer. Le plugin coche lui-même ce qu'il a trouvé : décochez ce que "
                    "vous voulez garder."), juce::dontSendNotification);
    styleText(status, 12.5f, colours::text, true);
    styleText(summary, 12.0f, colours::dim);
    styleText(sidechainHelp, 11.5f, colours::dim);
    styleText(tipLabel, 11.5f, colours::teal.withAlpha(0.9f));
    styleText(offlineNote, 11.5f, colours::muted.withAlpha(0.9f));
    offlineNote.setText(U("Hors ligne : la reconnaissance des sons est calculée sur l'ordinateur, sans internet. "
                          "À l'export (Fichier > Exporter > Mixage audio), le plugin attend chaque résultat : "
                          "l'export est identique à ce que vous entendez, à chaque fois."), juce::dontSendNotification);
    tipLabel.setText(U("Astuce : cliquez sur « Écouter ce qui est enlevé ». On ne doit y entendre que le bruit, "
                       "jamais la voix. Si la voix s'y entend, baissez la réduction."), juce::dontSendNotification);
    sidechainHelp.setText(U("Repisse du casque : dans Cubase, activez le side-chain du plugin (bouton en haut de sa fenêtre) "
                            "et envoyez-y la piste instrumentale. Le plugin soustrait alors exactement ce qui fuit du casque, "
                            "sans toucher à la voix."),
                          juce::dontSendNotification);

    analyseBtn.getProperties().set("primary", true);
    analyseBtn.getProperties().set("fontSize", 14.5f);
    analyseBtn.onClick = [this] { analyseClicked(); };
    analyseBtn.setTooltip(U("Écoute la piste pendant la lecture (jusqu'à 3 minutes) et dit ce qu'il y a en plus de la voix."));
    forgetBtn.setButtonText(U("Oublier le diagnostic"));
    forgetBtn.setTooltip(U("Efface le profil de bruit appris, la fréquence de ronflette, le seuil et l'écho mesurés."));
    forgetBtn.onClick = [this] {
        // (the SafePointer is made outside the inner lambda: MSVC misreads `this` in a nested init-capture)
        juce::Component::SafePointer<Content> safe(this);
        juce::AlertWindow::showAsync(juce::MessageBoxOptions()
            .withIconType(juce::MessageBoxIconType::QuestionIcon)
            .withTitle(U("Oublier le diagnostic"))
            .withMessage(U("Le profil de bruit, la ronflette, le seuil et l'écho appris seront effacés. "
                           "Les cases restent comme elles sont."))
            .withButton(U("Oublier")).withButton("Annuler"),
            [safe](int r) {
                if (r == 1 && safe != nullptr) safe->proc.resetLearned();
            });
    };

    // 3. recognised sounds
    soundView.setViewedComponent(&sounds, false);
    soundView.setScrollBarsShown(true, false);
    soundView.setScrollBarThickness(9);
    soundView.setScrollOnDragMode(juce::Viewport::ScrollOnDragMode::never);
    styleText(soundsInfo, 11.5f, colours::muted);
    clearSoundsBtn.setButtonText(U("Effacer la liste"));
    clearSoundsBtn.setTooltip(U("Vide la liste des sons entendus (les cases cochées restent cochées)."));
    clearSoundsBtn.onClick = [this] { proc.clearSounds(); };

    updateBtn.setClickingTogglesState(false);
    updateBtn.onClick = [this] { updateClicked(); };
    refreshUpdateButton();
    if (Updater::autoCheckEnabled()) updater->check(false);

    refreshAnalyseButton();
    refreshDiagnostic();
    refreshSounds();
    startTimerHz(20);
}

Content::~Content() { stopTimer(); }

void Content::analyseClicked() {
    if (proc.isAnalysing()) proc.stopAnalysis();
    else proc.startAnalysis();
    refreshAnalyseButton();
    refreshDiagnostic();
}

void Content::refreshAnalyseButton() {
    const bool ana = proc.isAnalysing();
    const juce::String t = ana ? U("TERMINER L'ANALYSE  (") + juce::String((int) proc.analysedSeconds()) + " s)"
                               : U("ANALYSER");
    if (analyseBtn.getButtonText() != t) analyseBtn.setButtonText(t);
    if (analyseBtn.getToggleState() != ana) analyseBtn.setToggleState(ana, juce::dontSendNotification);
}

void Content::refreshDiagnostic() {
    const bool ana = proc.isAnalysing();
    const auto d = proc.getDiagnosis();
    const auto& r = d.report;
    using K = StatusChip::Kind;

    if (ana) {
        const double s = proc.analysedSeconds();
        if (s < 0.2)
            status.setText(U("Analyse en cours : en attente du son.\nLancez la lecture de la piste dans Cubase."),
                           juce::dontSendNotification);
        else
            status.setText(U("Analyse en cours : ") + juce::String((int) s) + U(" s écoutées.\n")
                           + (s < 10.0 ? U("Laissez jouer au moins 10 secondes de chant.")
                                       : U("Cliquez sur « Terminer » quand vous voulez (ou laissez jouer la chanson).")),
                           juce::dontSendNotification);
        for (auto& row : rows) row.chip.set(K::Busy, U("écoute…"));
        return;
    }
    if (! d.done) {
        status.setText(U("Aucun diagnostic pour l'instant."), juce::dontSendNotification);
        summary.setText(proc.recogniserReady() ? U("Reconnaissance des sons : prête (sur l'ordinateur, sans internet).")
                                               : U("Reconnaissance des sons indisponible."), juce::dontSendNotification);
        const char* hints[kRows] = { "Bruit constant de la pièce ou du préampli",
                                     "Ronflement du secteur (50/60 Hz) et ses harmoniques",
                                     "Vibrations et bruits très graves (sous 60 Hz)",
                                     "Instrumental entendu dans le micro (side-chain)",
                                     "Voix, bruits et sons cochés dans la liste",
                                     "Radio, rue, groupe : le fond qui reste sous la voix",
                                     "La réverbération qui traîne après les mots" };
        for (int i = 0; i < kRows; ++i) {
            rows[i].chip.set(K::None, U("—"));
            rows[i].detail.setText(U(hints[i]), juce::dontSendNotification);
        }
        return;
    }
    if (! r.valid) {
        status.setText(U("Pas assez de voix entendue (") + juce::String((int) r.seconds)
                       + U(" s analysées).\nRelancez l'analyse pendant un passage chanté d'au moins 10 secondes."),
                       juce::dontSendNotification);
        summary.setText({}, juce::dontSendNotification);
        for (auto& row : rows) { row.chip.set(K::None, U("—")); row.detail.setText(U("Pas de résultat"), juce::dontSendNotification); }
        return;
    }

    status.setText(U("Diagnostic du ") + d.when + "\n" + juce::String((int) r.seconds)
                   + U(" s analysées. Les cases ont été cochées selon ce qui a été trouvé."), juce::dontSendNotification);
    summary.setText(U("Voix : ") + dbfs(r.leadDb) + U("\nFond entre les phrases : ") + dbfs(r.backgroundDb)
                    + (r.rt60 > 0.0f ? U("\nRéverbération de la pièce : ") + decimal(r.rt60, 1) + " s" : juce::String()),
                    juce::dontSendNotification);

    const int snr = juce::roundToInt(r.leadDb - r.noiseDb);
    rows[rNoise].chip.set(r.noiseFound ? K::Found : K::Clean, r.noiseFound ? U("DÉTECTÉ") : U("absent"));
    rows[rNoise].detail.setText(r.noiseFound ? U("Fond constant à ") + dbfs(r.noiseDb) + ", " + juce::String(snr) + U(" dB sous la voix")
                                             : U("Fond propre : ") + juce::String(snr) + U(" dB sous la voix"), juce::dontSendNotification);

    rows[rHum].chip.set(r.humFound ? K::Found : K::Clean, r.humFound ? U("DÉTECTÉ") : U("absent"));
    rows[rHum].detail.setText(r.humFound ? juce::String(juce::roundToInt(r.humHz)) + U(" Hz et harmoniques, ")
                                               + juce::String(juce::roundToInt(r.humAboveDb)) + U(" dB au-dessus du fond")
                                         : U("Aucune ronflette"), juce::dontSendNotification);

    rows[rRumble].chip.set(r.rumbleFound ? K::Found : K::Clean, r.rumbleFound ? U("DÉTECTÉ") : U("absent"));
    rows[rRumble].detail.setText(r.rumbleFound ? U("Grave parasite sous 60 Hz : ") + dbfs(r.rumbleDb)
                                               : U("Rien de gênant sous 60 Hz"), juce::dontSendNotification);

    if (r.sidechain) {
        rows[rBleed].chip.set(r.bleedFound ? K::Found : K::Clean, r.bleedFound ? U("DÉTECTÉ") : U("absent"));
        rows[rBleed].detail.setText(r.bleedFound ? U("Instrumental à ") + dbfs(r.bleedDb) + U(" dans le micro")
                                                 : U("Pas de repisse mesurée (instrumental branché)"), juce::dontSendNotification);
    } else if (r.bleedFound) {
        rows[rBleed].chip.set(K::Suspected, U("SOUPÇONNÉ"));
        rows[rBleed].detail.setText(U("Musique entre les phrases : branchez l'instrumental sur le side-chain"),
                                    juce::dontSendNotification);
    } else {
        rows[rBleed].chip.set(K::None, U("—"));
        rows[rBleed].detail.setText(U("Branchez l'instrumental sur le side-chain pour la mesurer"), juce::dontSendNotification);
    }

    // voices and noises around: the silences, and the recognised sounds that are ticked
    const int ticked = proc.soundsToRemove(proc.engine.getScene(), r);
    const bool around = r.ambienceFound || ticked > 0;
    rows[rGate].chip.set(around ? K::Found : K::Clean, around ? U("DÉTECTÉ") : U("absent"));
    juce::String gd = r.ambienceFound ? U("Entendu dans ") + juce::String(juce::roundToInt(r.ambiencePercent))
                                            + U(" % des silences (") + dbfs(r.ambienceDb) + ")"
                                      : U("Silences calmes (les respirations sont gardées)");
    if (ticked > 0) gd << U("  ·  ") << ticked << (ticked > 1 ? U(" sons reconnus") : U(" son reconnu"));
    rows[rGate].detail.setText(gd, juce::dontSendNotification);

    rows[rAmb].chip.set(r.ambUnderFound ? K::Found : K::Clean, r.ambUnderFound ? U("DÉTECTÉ") : U("absent"));
    rows[rAmb].detail.setText(r.ambUnderFound ? U("Fond ") + juce::String(juce::roundToInt(r.ambUnderDb))
                                                    + U(" dB sous la voix, retiré aussi pendant le chant")
                                              : U("Rien de gênant sous la voix"), juce::dontSendNotification);

    if (r.rt60 > 0.0f) {
        rows[rReverb].chip.set(r.reverbFound ? K::Found : K::Clean, r.reverbFound ? U("DÉTECTÉ") : U("absent"));
        rows[rReverb].detail.setText(r.reverbFound ? U("La pièce résonne : ") + decimal(r.rt60, 1) + U(" s de réverbération")
                                                   : U("Pièce mate (") + decimal(r.rt60, 1) + U(" s)"), juce::dontSendNotification);
    } else {
        rows[rReverb].chip.set(K::None, U("—"));
        rows[rReverb].detail.setText(U("Pas de fin de phrase assez nette pour la mesurer"), juce::dontSendNotification);
    }
}

void Content::refreshSounds() {
    const auto scene = proc.engine.getScene();
    sounds.refresh(scene);
    const int w = soundView.getMaximumVisibleWidth();
    const int h = sounds.contentHeight();
    if (sounds.getWidth() != w || sounds.getHeight() != h) sounds.setSize(w, h);

    juce::String info;
    if (! proc.recogniserReady()) {
        info = U("La reconnaissance des sons n'a pas pu démarrer.");
    } else {
        const int heard = sounds.heardCount();
        info = U("Cochés = enlevés, même aussi forts que la voix.\n")
               + U("Écouté : ") + duration(scene.seconds) + U("  ·  ")
               + (heard == 0 ? U("aucun son reconnu") : juce::String(heard) + (heard > 1 ? U(" sons reconnus") : U(" son reconnu")));
    }
    if (soundsInfo.getText() != info) soundsInfo.setText(info, juce::dontSendNotification);

    // what is heard at this moment
    juce::StringArray now;
    const unsigned int mask = proc.getRemoveMask();
    for (int c = 0; c < dmd::kNumCategories; ++c)
        if (scene.live[c] >= 1.0f)
            now.add(U(dmd::kCategories[c].name) + (((mask >> c) & 1u) ? U(" (enlevé)") : U(" (gardé)")));
    const juce::String nt = ! proc.recogniserReady() ? juce::String()
                          : now.isEmpty() ? U("En ce moment : rien de reconnu")
                                          : U("En ce moment : ") + now.joinIntoString(", ");
    if (nowLabel.getText() != nt) {
        nowLabel.setText(nt, juce::dontSendNotification);
        nowLabel.setColour(juce::Label::textColourId, now.isEmpty() ? colours::dim : colours::text);
    }
}

void Content::timerCallback() {
    refreshUpdateButton();
    refreshAnalyseButton();
    const bool ana = proc.isAnalysing();
    const int count = proc.diagnosisCount.load();
    if (count != lastDiagnosis || ana || ana != wasAnalysing) {
        lastDiagnosis = count;
        wasAnalysing = ana;
        refreshDiagnostic();
    }
    refreshSounds();

    juce::String sc;
    bool lit = false;
    if (! proc.sidechainConnected()) sc = U("Side-chain : non branché");
    else if (proc.sidechainPlaying()) { sc = U("Instrumental reçu (side-chain)"); lit = true; }
    else sc = U("Side-chain branché, silencieux");
    const double rate = proc.getSampleRate();
    const int lat = proc.getLatencySamples();
    juce::String ft;
    if (rate > 0 && lat > 0) {
        const double s = lat / rate;
        ft = s >= 0.5 ? U("Latence ") + decimal((float) s, 2) + U(" s, compensée par Cubase")
                      : U("Latence ") + juce::String(juce::roundToInt(s * 1000.0)) + " ms";
    }
    if (sc != sidechainText || lit != sidechainLit || ft != footerText) {
        sidechainText = sc;
        sidechainLit = lit;
        footerText = ft;
        repaint();
    }

    const bool gateOn = proc.apvts.getRawParameterValue(ids::gateOn)->load() >= 0.5f;
    const float gg = proc.engine.gateGainDb();
    const juce::String gm = gateOn ? (gg < -0.5f ? U("Autour de la voix : ") + juce::String(juce::roundToInt(gg)) + " dB"
                                                 : U("Voix : porte ouverte"))
                                   : juce::String();
    if (gateMeterLabel.getText() != gm) gateMeterLabel.setText(gm, juce::dontSendNotification);

    spectrum.refresh();
}

// ---------------------------------------------------------------------------- updates
void Content::refreshUpdateButton() {
    auto i = updater->getInfo();
    juce::String text, tip;
    bool highlight = false;
    switch (i.state) {
        case Updater::State::Checking:   text = U("Vérification..."); break;
        case Updater::State::Available:  text = U("Mise à jour v") + i.latestVersion; highlight = true;
                                         tip = U("Une nouvelle version est disponible. Cliquez pour l'installer."); break;
        case Updater::State::Downloading: text = U("Téléchargement ") + juce::String(juce::roundToInt(i.progress * 100)) + " %"; highlight = true; break;
        case Updater::State::Downloaded: text = U("Installer v") + i.latestVersion; highlight = true;
                                         tip = U("Relancer l'installeur téléchargé"); break;
        case Updater::State::UpToDate:   text = U("À jour  v") + Updater::currentVersion(); tip = U("Le plugin est à jour. Cliquez pour les options de mise à jour."); break;
        case Updater::State::Failed:     text = "v" + Updater::currentVersion(); tip = U("Vérification impossible : ") + i.error; break;
        case Updater::State::Idle: default: text = "v" + Updater::currentVersion(); tip = U("Options de mise à jour"); break;
    }
    if (updateBtn.getButtonText() != text) updateBtn.setButtonText(text);
    if (updateBtn.getToggleState() != highlight) updateBtn.setToggleState(highlight, juce::dontSendNotification);
    updateBtn.setTooltip(tip);

    if (i.state == lastUpdateState) return;
    const auto previous = lastUpdateState;
    lastUpdateState = i.state;

    if (i.state == Updater::State::Available && isShowing() && updater->claimNotification()) {
        updateClicked();   // a new version was found when the plug-in was opened: say it once per session
    } else if (i.state == Updater::State::Downloaded && previous == Updater::State::Downloading) {
        juce::AlertWindow::showAsync(juce::MessageBoxOptions()
            .withIconType(juce::MessageBoxIconType::NoIcon)
            .withTitle(U("Installation de Diagnostic Musique Denoise v") + i.latestVersion)
            .withMessage(U("L'installeur de la nouvelle version vient de s'ouvrir.\n\n"
                           "Enregistrez votre projet Cubase avant de continuer : l'installeur vous proposera de fermer Cubase "
                           "pour remplacer le plugin. Rouvrez ensuite Cubase et votre projet : vos réglages et le diagnostic "
                           "sont conservés."))
            .withButton("OK"), nullptr);
    } else if (i.state == Updater::State::Failed && previous == Updater::State::Downloading) {
        juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::WarningIcon)
            .withTitle(U("Mise à jour")).withMessage(i.error + U("\n\nVous pouvez télécharger l'installeur sur la page GitHub du plugin."))
            .withButton("OK"), nullptr);
    }
}

void Content::updateClicked() {
    auto i = updater->getInfo();
    if (i.state == Updater::State::Downloading || i.state == Updater::State::Checking) return;
    // The dialog and menu can outlive this window, so callbacks only touch the shared updater.
    juce::SharedResourcePointer<Updater> up;
    if (i.state == Updater::State::Available || i.state == Updater::State::Downloaded) {
        juce::String notes = i.notes.isNotEmpty() ? i.notes.substring(0, 1200) : juce::String();
        juce::AlertWindow::showAsync(juce::MessageBoxOptions()
            .withIconType(juce::MessageBoxIconType::NoIcon)
            .withTitle(U("Diagnostic Musique Denoise v") + i.latestVersion + U(" est disponible"))
            .withMessage(U("Version installée : v") + Updater::currentVersion() + U("\nNouvelle version : v") + i.latestVersion
                         + (notes.isNotEmpty() ? "\n\n" + notes : juce::String()))
            .withButton(U("Télécharger et installer"))
            .withButton(U("Voir sur GitHub"))
            .withButton(U("Plus tard")),
            [up](int result) {
                if (result == 1) up->downloadAndInstall();
                else if (result == 2) up->openReleasePage();
            });
        return;
    }
    juce::PopupMenu m;
    m.addSectionHeader(U("Diagnostic Musique Denoise v") + Updater::currentVersion());
    m.addItem(1, U("Vérifier les mises à jour maintenant"));
    m.addItem(2, U("Vérifier automatiquement à l'ouverture"), true, Updater::autoCheckEnabled());
    m.addItem(3, U("Page des versions (GitHub)"));
    if (i.state == Updater::State::Failed) m.addItem(4, i.error, false, false);
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&updateBtn), [up](int r) {
        if (r == 1) up->check(true);
        else if (r == 2) Updater::setAutoCheckEnabled(! Updater::autoCheckEnabled());
        else if (r == 3) up->openReleasePage();
    });
}

// ---------------------------------------------------------------------------- painting
// A brushed-metal plate with its title bar (like a KoraVox module)
void Content::drawPlate(juce::Graphics& g, juce::Rectangle<int> area, const juce::String& title, const juce::String& eyebrow) const {
    style::drawPlate(g, area.toFloat(), title, eyebrow, titleH, (float) area.getX() * 0.013f);
}

void Content::paint(juce::Graphics& g) {
    const float W = (float) getWidth(), H = (float) getHeight();
    // the frame behind the plates: a slightly darker satin aluminium, lavender
    juce::ColourGradient bg(juce::Colour(0xffccc6d6), 0, 0, juce::Colour(0xffb5aec3), W, H, false);
    bg.addColour(0.5, juce::Colour(0xffc1bacd));
    g.setGradientFill(bg);
    g.fillAll();
    g.setTiledImageFill(brushedLightTexture(), 0, 0, 1.0f);
    g.fillAll();

    // ---- header plate
    const float hh = (float) headerH;
    juce::ColourGradient hg(juce::Colour(0xfff4f1f8), 0, 0, juce::Colour(0xffd0c9dc), 0, hh, false);
    hg.addColour(0.30, juce::Colour(0xffe9e5f0));
    g.setGradientFill(hg);
    g.fillRect(0.0f, 0.0f, W, hh);
    g.setTiledImageFill(brushedLightTexture(), 0, 0, 1.0f);
    g.fillRect(0.0f, 0.0f, W, hh);
    g.setColour(juce::Colours::white);
    g.drawHorizontalLine(0, 0, W);
    g.setColour(juce::Colour(0xff8b849b));
    g.drawHorizontalLine(headerH - 1, 0, W);
    drawScrew(g, { 9.0f, 9.0f }, 3.0f, 0.6f);
    drawScrew(g, { 9.0f, hh - 9.0f }, 3.0f, 2.1f);
    drawScrew(g, { W - 9.0f, 9.0f }, 3.0f, 1.2f);
    drawScrew(g, { W - 9.0f, hh - 9.0f }, 3.0f, 0.2f);

    // logo: "Diagnostic Musique" engraved, "Denoise" in violet, then the mark: a noisy line that comes
    // out as a clean wave
    const auto lf = font(23.0f, true).withExtraKerningFactor(-0.02f);
    const juce::String a = U("Diagnostic Musique "), b = U("Denoise");
    const float aw = juce::GlyphArrangement::getStringWidth(lf, a);
    const float bw = juce::GlyphArrangement::getStringWidth(lf, b);
    g.setFont(lf);
    g.setColour(juce::Colours::white.withAlpha(0.9f));
    g.drawText(a + b, 25, 6, (int) (aw + bw) + 8, 30, juce::Justification::centredLeft);
    {
        juce::ColourGradient ig(juce::Colour(0xff3a3546), 0, 8, juce::Colour(0xff15131b), 0, 32, false);
        g.setGradientFill(ig);
        g.drawText(a, 24, 5, (int) aw + 4, 30, juce::Justification::centredLeft);
        juce::ColourGradient vg(juce::Colour(0xff9a6cf5), 0, 8, juce::Colour(0xff4f2aa8), 0, 32, false);
        g.setGradientFill(vg);
        g.drawText(b, 24 + (int) aw, 5, (int) bw + 4, 30, juce::Justification::centredLeft);
    }
    style::drawBrandMark(g, { 24.0f + aw + bw + 14.0f, 8.0f, 74.0f, 24.0f });
    g.setColour(colours::muted);
    g.setFont(spaced(9.0f, 0.13f));
    g.drawText(U("NETTOYAGE DE VOIX · RECONNAISSANCE DES SONS"), 25, 34, 330, 12, juce::Justification::centredLeft);
    g.setFont(font(9.5f));
    const float mbw = juce::GlyphArrangement::getStringWidth(font(9.5f), "Made By ");
    g.setColour(colours::dim);
    g.drawText("Made By ", 25, 47, 60, 12, juce::Justification::centredLeft);
    g.setColour(juce::Colour(0xff5d36b8));
    g.setFont(font(9.5f, true));
    g.drawText("Diagnostic Music (Khus)", 25 + (int) mbw, 47, 200, 12, juce::Justification::centredLeft);

    // side-chain LED (before the mode box)
    {
        const int right = lookMode.getX() - 16, x = right - 214;
        drawLed(g, { (float) x + 6.0f, hh * 0.5f }, 3.5f, style::colours::teal, sidechainLit);
        g.setColour(sidechainLit ? colours::muted : colours::dim);
        g.setFont(font(11.5f));
        g.drawText(sidechainText, x + 16, 0, 200, headerH, juce::Justification::centredLeft, true);
    }

    // ---- the geometric band
    const float by = hh, bh = (float) bandH;
    juce::ColourGradient mb(juce::Colour(0xffd9d3e3), 0, by, juce::Colour(0xffc6bfd2), 0, by + bh, false);
    g.setGradientFill(mb);
    g.fillRect(0.0f, by, W, bh);
    g.setTiledImageFill(brushedLightTexture(), 0, 0, 1.0f);
    g.fillRect(0.0f, by, W, bh);
    g.setColour(juce::Colours::black.withAlpha(0.12f));
    g.drawHorizontalLine(headerH, 0, W);
    drawMotifBand(g, { 0.0f, by + 3.0f, W, bh - 6.0f }, 0.55f, true);
    g.setColour(juce::Colours::black.withAlpha(0.22f));
    g.drawHorizontalLine(headerH + bandH - 1, 0, W);

    // ---- plates
    drawPlate(g, rDiag, U("1 · DIAGNOSTIC"), U("ANALYSE DE LA PRISE"));
    drawPlate(g, rClean, U("2 · NETTOYAGE"), U("COCHEZ CE QUE VOUS VOULEZ ENLEVER"));
    drawPlate(g, rSounds, U("3 · SONS AUTOUR"), U("RECONNUS SANS INTERNET"));
    drawPlate(g, rListen, U("4 · ÉCOUTE"), U("ENTRÉE / SORTIE"));
    for (int i = 1; i < kRows; ++i) {
        const auto& a2 = rows[i].area;
        g.setColour(juce::Colours::black.withAlpha(0.13f));
        g.drawHorizontalLine(a2.getY(), (float) a2.getX(), (float) a2.getRight());
        g.setColour(juce::Colours::white.withAlpha(0.75f));
        g.drawHorizontalLine(a2.getY() + 1, (float) a2.getX(), (float) a2.getRight());
    }
    // the sound list sits in a recessed well
    {
        auto well = soundView.getBounds().toFloat().expanded(3.0f);
        juce::ColourGradient wg(juce::Colour(0xffd9d3e4), well.getX(), well.getY(), juce::Colour(0xffeeeaf4), well.getX(), well.getBottom(), false);
        g.setGradientFill(wg);
        g.fillRoundedRectangle(well, 5.0f);
        g.setColour(juce::Colours::black.withAlpha(0.28f));
        g.drawRoundedRectangle(well, 5.0f, 1.0f);
        g.setColour(juce::Colours::white.withAlpha(0.9f));
        g.drawHorizontalLine((int) well.getBottom() + 1, well.getX() + 5.0f, well.getRight() - 5.0f);
    }

    // ---- footer
    const float fy = H - (float) footerH;
    juce::ColourGradient fg(juce::Colour(0xffe2deea), 0, fy, juce::Colour(0xffc8c1d4), 0, H, false);
    g.setGradientFill(fg);
    g.fillRect(0.0f, fy, W, (float) footerH);
    drawRule(g, 0, W, fy);
    g.setFont(font(10.5f));
    g.setColour(colours::dim);
    g.drawText(U("Diagnostic Musique Denoise  ·  v") + juce::String(DMD_VERSION), 16, (int) fy, 260, footerH, juce::Justification::centredLeft);
    g.setColour(colours::dim.withAlpha(0.9f));
    g.drawText(U("Reconnaissance des sons sur l'ordinateur : sans internet, aussi à l'export hors ligne"),
               280, (int) fy, (int) W - 600, footerH, juce::Justification::centred, true);
    g.setColour(colours::muted);
    g.drawText(footerText, (int) W - 316, (int) fy, 300, footerH, juce::Justification::centredRight);
}

// ---------------------------------------------------------------------------- layout
void Content::resized() {
    const int W = getWidth();
    const int cy = headerH / 2;
    updateBtn.setBounds(W - 18 - 132, cy - 15, 132, 30);
    lookMode.setBounds(updateBtn.getX() - 14 - 226, cy - 23, 226, 46);

    const int top = headerH + bandH + 12, bottom = getHeight() - footerH - 12;
    rDiag = { 14, top, 300, bottom - top };
    rClean = { 326, top, 504, 488 };
    rSounds = { 842, top, W - 14 - 842, 488 };
    rListen = { 326, rClean.getBottom() + 12, W - 14 - 326, bottom - rClean.getBottom() - 12 };

    // 1. diagnostic
    {
        const int x = rDiag.getX() + 16, w = rDiag.getWidth() - 32, y = rDiag.getY();
        howTo.setBounds(x - 4, y + 42, w + 8, 82);
        analyseBtn.setBounds(x, y + 130, w, 50);
        status.setBounds(x - 4, y + 192, w + 8, 72);
        summary.setBounds(x - 4, y + 266, w + 8, 62);
        sidechainHelp.setBounds(x - 4, y + 340, w + 8, 96);
        tipLabel.setBounds(x - 4, y + 446, w + 8, 62);
        offlineNote.setBounds(x - 4, y + 520, w + 8, 80);
        forgetBtn.setBounds(x, rDiag.getBottom() - 48, w, 30);
    }
    // 2. clean-up rows
    {
        const int x0 = rClean.getX() + 14, right = rClean.getRight() - 14, rowH = 63;
        const int slotA = right - 60, slotB = slotA - 64;
        for (int i = 0; i < kRows; ++i) {
            const int y = rClean.getY() + titleH + 6 + i * rowH;
            auto& r = rows[i];
            r.area = { x0, y, right - x0, rowH };
            r.toggle->setBounds(x0, y + 7, 236, 24);
            r.chip.setBounds(x0 + 240, y + 9, 92, 20);
            r.detail.setBounds(x0 + 2, y + 34, slotB - x0 - 10, 20);
        }
        auto y = [&](int i) { return rClean.getY() + titleH + 6 + i * rowH + 1; };
        noiseAmt.setBounds(slotA, y(rNoise), 60, 61);
        humMode.setBounds(slotB, y(rHum) + 8, 124, 46);
        rumbleHz.setBounds(slotA, y(rRumble), 60, 61);
        bleedAmt.setBounds(slotA, y(rBleed), 60, 61);
        gateAmt.setBounds(slotB, y(rGate), 60, 61);
        gateThr.setBounds(slotA, y(rGate), 60, 61);
        ambAmt.setBounds(slotA, y(rAmb), 60, 61);
        reverbAmt.setBounds(slotA, y(rReverb), 60, 61);
    }
    // 3. recognised sounds
    {
        const int x = rSounds.getX() + 14, w = rSounds.getWidth() - 28, y = rSounds.getY();
        soundsInfo.setBounds(x - 4, y + titleH + 6, w + 8, 34);
        soundView.setBounds(x - 2, y + titleH + 46, w + 4, rSounds.getHeight() - titleH - 46 - 50);
        clearSoundsBtn.setBounds(x, rSounds.getBottom() - 42, 140, 28);
        sounds.setSize(soundView.getMaximumVisibleWidth(), sounds.contentHeight());
    }
    // 4. listening
    {
        const int y = rListen.getY() + titleH + 6, h = rListen.getBottom() - 12 - y;
        spectrum.setBounds(rListen.getX() + 14, y, 560, h);
        const int cx = spectrum.getRight() + 16, right = rListen.getRight() - 14;
        output.setBounds(right - 80, y, 80, h);
        const int cw = output.getX() - 12 - cx;
        listenBtn.setBounds(cx, y + 2, cw, 36);
        nowLabel.setBounds(cx - 2, y + 44, cw + 4, 46);
        gateMeterLabel.setBounds(cx - 2, y + 92, cw + 4, 18);
    }
}

// ============================================================================ editor
DenoiseEditor::DenoiseEditor(DenoiseProcessor& p) : AudioProcessorEditor(p), content(p) {
    setLookAndFeel(&lnf);
    content.setLookAndFeel(&lnf);
    addAndMakeVisible(content);
    content.setBounds(0, 0, baseW, baseH);
    setResizable(true, true);
    setResizeLimits(baseW * 5 / 10, baseH * 5 / 10, baseW * 3 / 2, baseH * 3 / 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio((double) baseW / baseH);
    // open at 85 % of the design size, smaller on small screens (the host's title bar must fit)
    float scale = 0.85f;
    if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) {
        const auto area = display->userArea;
        scale = juce::jmin(scale, (float) area.getWidth() * 0.95f / (float) baseW,
                           (float) (area.getHeight() - 60) * 0.95f / (float) baseH);
    }
    scale = juce::jmax(0.5f, scale);
    setSize(juce::roundToInt((float) baseW * scale), juce::roundToInt((float) baseH * scale));
}

DenoiseEditor::~DenoiseEditor() {
    content.setLookAndFeel(nullptr);
    setLookAndFeel(nullptr);
}

void DenoiseEditor::resized() {
    const float s = (float) getWidth() / (float) baseW;
    content.setTransform(juce::AffineTransform::scale(s));
}
