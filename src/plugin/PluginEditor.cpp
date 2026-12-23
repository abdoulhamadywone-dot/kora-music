// LAABAL — editor (see PluginEditor.h)
#include "PluginEditor.h"

using namespace dequi;
namespace du = fam::ui;

static juce::String U(const char* s) { return juce::String::fromUTF8(s); }
static juce::Font font(float size, bool bold = false) { return du::font(size, bold); }
static juce::String decimal(float v, int places) { return juce::String(v, places).replaceCharacter('.', ','); }

Toggle::Toggle(juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& text, const juce::String& style) {
    button.setButtonText(text);
    button.getProperties().set("style", style);
    addAndMakeVisible(button);
    att = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(s, id, button);
}

Choice::Choice(juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& text) {
    if (auto* p = dynamic_cast<juce::AudioParameterChoice*>(s.getParameter(id))) box.addItemList(p->choices, 1);
    addAndMakeVisible(box);
    label.setText(text, juce::dontSendNotification);
    label.setFont(font(10.0f, true));
    label.setColour(juce::Label::textColourId, colours::inkDim);
    label.setBorderSize({ 0, 1, 0, 0 });
    addAndMakeVisible(label);
    att = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(s, id, box);
}
void Choice::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromTop(14));
    box.setBounds(r.removeFromTop(25));
}

juce::Colour dequi::bandColour(int b) {
    static const juce::uint32 c[deq::kBands] = { 0xffe8705e, 0xfff0a24b, 0xffe6cf62, 0xff93cf68,
                                                 0xff55c8ae, 0xff5ba9ef, 0xff9e86ef, 0xffdf7bc6 };
    return juce::Colour(c[juce::jlimit(0, deq::kBands - 1, b)]);
}

static const char* kTypeShort[deq::kNumTypes] = { "Cloche", "Plateau grave", "Plateau aigu", "Coupe-bas", "Coupe-haut", "Coupure" };
static juce::String hzLabel(double hz) {
    if (hz >= 1000.0) return decimal((float) (hz / 1000.0), hz >= 10000.0 ? 1 : 2) + " kHz";
    return juce::String(juce::roundToInt(hz)) + " Hz";
}
static juce::String dbLabel(double db) { return (db > 0.04 ? "+" : "") + decimal((float) db, 1) + " dB"; }
static bool hasGain(int type) { return type == deq::Bell || type == deq::LowShelf || type == deq::HighShelf; }

// ============================================================================ the curve
static constexpr double kLo = 20.0, kHi = 20000.0;
static constexpr int kFft = 8192;

Display::Display(EqProcessor& p) : proc(p) {
    fft.init(kFft);
    win.resize(kFft);
    for (int i = 0; i < kFft; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos(juce::MathConstants<float>::twoPi * (float) i / (float) kFft);
    bufPre.resize(kFft); bufPost.resize(kFft); work.resize(kFft); bins.resize((size_t) kFft / 2 + 1);
    setMouseCursor(juce::MouseCursor::CrosshairCursor);
}

static juce::Rectangle<float> plotArea(const juce::Component& c) {
    return c.getLocalBounds().toFloat().withTrimmedLeft(42).withTrimmedRight(16).withTrimmedTop(14).withTrimmedBottom(26);
}
float Display::xFor(double hz) const {
    const auto a = plotArea(*this);
    return a.getX() + a.getWidth() * (float) (std::log(hz / kLo) / std::log(kHi / kLo));
}
double Display::hzFor(float x) const {
    const auto a = plotArea(*this);
    return kLo * std::pow(kHi / kLo, (double) (x - a.getX()) / a.getWidth());
}
double Display::range() const {
    const int s = (int) proc.apvts.getRawParameterValue("scale")->load();
    return s == 0 ? 6.0 : (s == 1 ? 12.0 : 24.0);
}
float Display::yFor(double db) const {
    const auto a = plotArea(*this);
    return a.getCentreY() - (float) (db / range()) * a.getHeight() * 0.46f;
}
double Display::dbFor(float y) const {
    const auto a = plotArea(*this);
    return (double) (a.getCentreY() - y) / (a.getHeight() * 0.46) * range();
}
float Display::ySpec(float db) const {
    const auto a = plotArea(*this);
    return a.getBottom() - (db + 96.0f) / 90.0f * a.getHeight();
}

juce::Point<float> Display::nodePos(int b) const {
    const auto& p = params.band[b];
    const double r = range();
    const double g = hasGain(p.type) ? juce::jlimit(-r * 1.05, r * 1.05, (double) p.gain) : 0.0;
    return { xFor(juce::jlimit(kLo, kHi, (double) p.freq)), yFor(g) };
}

int Display::bandAt(juce::Point<float> pt) const {
    int best = -1;
    float bestD = 13.0f;
    for (int pass = 0; pass < 2 && best < 0; ++pass)          // bands switched on first
        for (int b = 0; b < deq::kBands; ++b) {
            if (params.band[b].on != (pass == 0)) continue;
            const float d = nodePos(b).getDistanceFrom(pt);
            if (d < bestD) { bestD = d; best = b; }
        }
    return best;
}

void Display::setParam(int b, const char* what, float value) {
    if (auto* p = proc.apvts.getParameter(EqProcessor::pid(b, what)))
        p->setValueNotifyingHost(p->convertTo0to1(value));
}
void Display::gesture(int b, bool begin) {
    for (const char* w : { "freq", "gain" })
        if (auto* p = proc.apvts.getParameter(EqProcessor::pid(b, w))) { if (begin) p->beginChangeGesture(); else p->endChangeGesture(); }
}

void Display::refresh() {
    params = proc.currentParams();
    const auto a = plotArea(*this);
    const int W = juce::jmax(2, (int) a.getWidth());
    const double fs = proc.rate.load();
    total.assign((size_t) W, 0.0f);
    for (int b = 0; b < deq::kBands; ++b) {
        dynNow[b] = proc.engine.dynamicOffsetDb(b);
        auto& c = bandCurve[b];
        if (! params.band[b].on) { c.clear(); continue; }
        deq::Biquad s[deq::kMaxSections];
        const int n = deq::designBand(params.band[b], fs, params.band[b].gain + dynNow[b], s);
        c.resize((size_t) W);
        for (int i = 0; i < W; ++i) {
            const float v = (float) deq::bandDb(s, n, fs, hzFor(a.getX() + (float) i));
            c[(size_t) i] = v;
            total[(size_t) i] += v;
        }
    }

    proc.engine.copyScope(bufPre.data(), bufPost.data(), kFft);
    {
        double e = 0;
        for (float v : bufPost) e += (double) v * v;
        vu = (float) (10.0 * std::log10(2.0 * e / kFft + 1e-9)) + 18.0f;      // 0 VU = -18 dBFS
    }
    const int mode = (int) proc.apvts.getRawParameterValue("analyser")->load();
    if (mode < 2) {
        const double binHz = fs / kFft;
        const float norm = 2.0f / ((float) kFft * 0.5f);
        auto analyse = [&](const std::vector<float>& src, std::vector<float>& out) {
            for (int i = 0; i < kFft; ++i) work[(size_t) i] = src[(size_t) i] * win[(size_t) i];
            fft.forward(work.data(), bins.data());
            if ((int) out.size() != W) out.assign((size_t) W, -120.0f);
            for (int i = 0; i < W; ++i) {
                const double h0 = hzFor(a.getX() + (float) i - 0.5f), h1 = hzFor(a.getX() + (float) i + 0.5f), hc = hzFor(a.getX() + (float) i);
                float pw = 0.0f;
                const int k0 = (int) std::floor(h0 / binHz), k1 = (int) std::ceil(h1 / binHz);
                if (k1 - k0 <= 2) {
                    const double k = hc / binHz;
                    const int ki = juce::jlimit(0, kFft / 2 - 1, (int) k);
                    const float t = (float) (k - ki);
                    pw = (1.0f - t) * dmd::norm2(bins[(size_t) ki]) + t * dmd::norm2(bins[(size_t) ki + 1]);
                } else {
                    for (int k = juce::jmax(0, k0); k <= juce::jmin(kFft / 2, k1); ++k) pw = juce::jmax(pw, dmd::norm2(bins[(size_t) k]));
                }
                // +3 dB/oct around 1 kHz: music reads flat, like on a reference analyser
                const float db = 10.0f * std::log10(pw * norm * norm + 1e-14f) + 3.0f * (float) std::log2(hc / 1000.0);
                float& o = out[(size_t) i];
                o = db > o ? o + 0.6f * (db - o) : juce::jmax(db, o - 1.2f);
            }
        };
        if (mode == 0) analyse(bufPre, specPre); else specPre.clear();
        analyse(bufPost, specPost);
    } else { specPre.clear(); specPost.clear(); }
    repaint();
}

void Display::paint(juce::Graphics& g) {
    const auto full = getLocalBounds().toFloat();
    const auto a = plotArea(*this);
    // the screen: dark glass in its metal frame
    du::drawScreen(g, full);
    // grid
    g.setFont(juce::Font(juce::FontOptions(10.5f)));
    for (double hz : { 30.0, 40.0, 60.0, 70.0, 80.0, 90.0, 300.0, 400.0, 600.0, 700.0, 800.0, 900.0, 3000.0, 4000.0, 6000.0, 7000.0, 8000.0, 9000.0 }) {
        g.setColour(juce::Colours::white.withAlpha(0.035f));
        g.drawVerticalLine(juce::roundToInt(xFor(hz)), a.getY(), a.getBottom());
    }
    for (double hz : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 }) {
        const float x = xFor(hz);
        g.setColour(juce::Colours::white.withAlpha(0.08f));
        g.drawVerticalLine(juce::roundToInt(x), a.getY(), a.getBottom());
        g.setColour(colours::dim);
        const juce::String t = hz >= 1000.0 ? juce::String(juce::roundToInt(hz / 1000.0)) + "k" : juce::String(juce::roundToInt(hz));
        g.drawText(t, juce::Rectangle<float>(x - 20, a.getBottom() + 4, 40, 14), juce::Justification::centred);
    }
    const double r = range(), step = r / 4.0;
    for (int k = -4; k <= 4; ++k) {
        const float y = yFor(k * step);
        g.setColour(juce::Colours::white.withAlpha(k == 0 ? 0.16f : 0.06f));
        g.drawHorizontalLine(juce::roundToInt(y), a.getX(), a.getRight());
        g.setColour(k == 0 ? colours::muted : colours::dim);
        g.drawText((k > 0 ? "+" : "") + juce::String(juce::roundToInt(k * step)), juce::Rectangle<float>(6, y - 7, 32, 14), juce::Justification::centredRight);
    }

    // analyser
    auto specPath = [&](const std::vector<float>& s, bool closed) {
        juce::Path p;
        for (size_t i = 0; i < s.size(); ++i) {
            const float x = a.getX() + (float) i, y = juce::jlimit(a.getY(), a.getBottom(), ySpec(s[i]));
            if (i == 0) p.startNewSubPath(x, closed ? a.getBottom() : y);
            if (i == 0 && closed) p.lineTo(x, y); else p.lineTo(x, y);
        }
        if (closed && ! s.empty()) { p.lineTo(a.getX() + (float) s.size() - 1, a.getBottom()); p.closeSubPath(); }
        return p;
    };
    if (! specPre.empty()) {
        g.setColour(juce::Colour(0xff9fb7a8).withAlpha(0.16f));
        g.fillPath(specPath(specPre, true));
    }
    if (! specPost.empty()) {
        juce::ColourGradient sg(colours::accent.withAlpha(0.20f), 0, a.getY(), colours::accent.withAlpha(0.02f), 0, a.getBottom(), false);
        g.setGradientFill(sg);
        g.fillPath(specPath(specPost, true));
        g.setColour(colours::accent.withAlpha(0.45f));
        g.strokePath(specPath(specPost, false), juce::PathStrokeType(1.0f));
    }

    // every band's own curve, then the total
    const int sel = proc.selectedBand.load();
    const float y0 = yFor(0.0);
    for (int b = 0; b < deq::kBands; ++b) {
        const auto& c = bandCurve[b];
        if (c.empty()) continue;
        juce::Path fill, line;
        fill.startNewSubPath(a.getX(), y0);
        for (size_t i = 0; i < c.size(); ++i) {
            const float y = juce::jlimit(a.getY() - 4.0f, a.getBottom() + 4.0f, yFor(c[i]));
            fill.lineTo(a.getX() + (float) i, y);
            if (i == 0) line.startNewSubPath(a.getX(), y); else line.lineTo(a.getX() + (float) i, y);
        }
        fill.lineTo(a.getX() + (float) c.size() - 1, y0);
        fill.closeSubPath();
        const auto col = bandColour(b);
        g.setColour(col.withAlpha(b == sel || b == hover ? 0.22f : 0.09f));
        g.fillPath(fill);
        g.setColour(col.withAlpha(b == sel ? 0.8f : 0.4f));
        g.strokePath(line, juce::PathStrokeType(1.0f));
    }
    {
        juce::Path t;
        for (size_t i = 0; i < total.size(); ++i) {
            const float y = juce::jlimit(a.getY() - 4.0f, a.getBottom() + 4.0f, yFor(total[i]));
            if (i == 0) t.startNewSubPath(a.getX(), y); else t.lineTo(a.getX() + (float) i, y);
        }
        g.setColour(colours::accent.withAlpha(0.22f));
        g.strokePath(t, juce::PathStrokeType(6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(juce::Colour(0xfffff6dc));
        g.strokePath(t, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // band points
    for (int pass = 0; pass < 2; ++pass)
        for (int b = 0; b < deq::kBands; ++b) {
            const auto& p = params.band[b];
            if (p.on != (pass == 1)) continue;
            const auto c = nodePos(b);
            const auto col = bandColour(b);
            const float rad = (b == hover || b == dragging) ? 10.5f : 9.0f;
            if (p.on && std::abs(dynNow[b]) > 0.01f && hasGain(p.type)) {     // the dynamic band moving now
                const float yd = yFor(juce::jlimit(-r * 1.05, r * 1.05, (double) (p.gain + dynNow[b])));
                g.setColour(col.withAlpha(0.7f));
                g.drawLine(c.x, c.y, c.x, yd, 2.0f);
                g.fillEllipse(c.x - 3.5f, yd - 3.5f, 7.0f, 7.0f);
            }
            if (p.on) {
                g.setColour(juce::Colours::black.withAlpha(0.5f));
                g.fillEllipse(c.x - rad, c.y - rad + 1.5f, rad * 2, rad * 2);
                juce::ColourGradient ng(col.brighter(0.35f), c.x, c.y - rad, col.darker(0.25f), c.x, c.y + rad, false);
                g.setGradientFill(ng);
                g.fillEllipse(c.x - rad, c.y - rad, rad * 2, rad * 2);
                g.setColour(b == sel ? juce::Colours::white : juce::Colours::black.withAlpha(0.5f));
                g.drawEllipse(c.x - rad, c.y - rad, rad * 2, rad * 2, b == sel ? 1.8f : 1.0f);
                g.setColour(juce::Colour(0xff0d1a13));
            } else {
                g.setColour(col.withAlpha(b == hover ? 0.75f : 0.35f));
                g.drawEllipse(c.x - rad, c.y - rad, rad * 2, rad * 2, 1.3f);
            }
            g.setFont(juce::Font(juce::FontOptions(11.5f, juce::Font::bold)));
            g.drawText(juce::String(b + 1), juce::Rectangle<float>(c.x - rad, c.y - rad, rad * 2, rad * 2), juce::Justification::centred);
        }

    // what the pointer is on
    const int info = dragging >= 0 ? dragging : hover;
    if (info >= 0) {
        const auto& p = params.band[info];
        juce::String t = U("Bande ") + juce::String(info + 1) + U(" · ") + U(kTypeShort[p.type]) + U(" · ") + hzLabel(p.freq);
        if (hasGain(p.type)) t += U(" · ") + dbLabel(p.gain);
        if (p.type == deq::LowCut || p.type == deq::HighCut) t += U(" · ") + juce::String(deq::slopeOrder(p.slope) * 6) + " dB/oct";
        else t += U(" · Q ") + decimal(p.q, 2);
        if (! p.on) t = U("Bande ") + juce::String(info + 1) + U(" (éteinte) : cliquez pour l'allumer");
        const auto c = nodePos(info);
        g.setFont(juce::Font(juce::FontOptions(12.0f)));
        const float tw = juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), t) + 16.0f;
        auto box = juce::Rectangle<float>(c.x - tw * 0.5f, c.y - 38.0f, tw, 22.0f);
        if (box.getY() < a.getY()) box.setY(c.y + 16.0f);
        box.setX(juce::jlimit(a.getX(), a.getRight() - tw, box.getX()));
        g.setColour(juce::Colour(0xee07140e));
        g.fillRoundedRectangle(box, 5.0f);
        g.setColour(bandColour(info).withAlpha(0.8f));
        g.drawRoundedRectangle(box, 5.0f, 1.0f);
        g.setColour(colours::text);
        g.drawText(t, box, juce::Justification::centred);
    }
    if (proc.solo.load() >= 0) {
        g.setColour(colours::accent);
        g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
        g.drawText(U("ÉCOUTE DE LA BANDE ") + juce::String(proc.solo.load() + 1), juce::Rectangle<float>(a.getX() + 8, a.getY() + 4, 260, 16), juce::Justification::centredLeft);
    }
    g.setColour(colours::dim.withAlpha(0.9f));
    g.setFont(juce::Font(juce::FontOptions(10.5f)));
    g.drawText(U("Double-clic : ajouter · Glisser : fréquence et gain · Molette : largeur · Alt + clic : écouter · Clic droit : options"),
               juce::Rectangle<float>(a.getRight() - 760, a.getY() + 4, 752, 14), juce::Justification::centredRight);
}

void Display::mouseMove(const juce::MouseEvent& e) {
    const int h = bandAt(e.position);
    if (h != hover) { hover = h; repaint(); }
}
void Display::mouseExit(const juce::MouseEvent&) { if (hover >= 0) { hover = -1; repaint(); } }

void Display::mouseDown(const juce::MouseEvent& e) {
    const int b = bandAt(e.position);
    if (b < 0) return;
    if (onSelect) onSelect(b);
    if (e.mods.isPopupMenu()) { showMenu(b); return; }
    if (! params.band[b].on) {
        if (auto* p = proc.apvts.getParameter(EqProcessor::pid(b, "on"))) { p->beginChangeGesture(); p->setValueNotifyingHost(1.0f); p->endChangeGesture(); }
        params.band[b].on = true;
    }
    if (e.mods.isAltDown()) { proc.solo = b; soloByDrag = true; }
    dragging = b;
    gesture(b, true);
}

void Display::mouseDrag(const juce::MouseEvent& e) {
    if (dragging < 0) return;
    const auto a = plotArea(*this);
    const float x = juce::jlimit(a.getX(), a.getRight(), e.position.x);
    setParam(dragging, "freq", (float) juce::jlimit(10.0, 30000.0, hzFor(x)));
    if (hasGain(params.band[dragging].type))
        setParam(dragging, "gain", (float) juce::jlimit(-30.0, 30.0, std::round(dbFor(e.position.y) * 10.0) / 10.0));
    params = proc.currentParams();
    repaint();
}

void Display::mouseUp(const juce::MouseEvent&) {
    if (dragging >= 0) gesture(dragging, false);
    dragging = -1;
    if (soloByDrag) { proc.solo = -1; soloByDrag = false; }
}

void Display::mouseDoubleClick(const juce::MouseEvent& e) {
    const int b = bandAt(e.position);
    if (b >= 0) {
        if (dragging >= 0) { gesture(dragging, false); dragging = -1; }
        if (auto* p = proc.apvts.getParameter(EqProcessor::pid(b, "on"))) { p->beginChangeGesture(); p->setValueNotifyingHost(0.0f); p->endChangeGesture(); }
        return;
    }
    // add: the first free band (middle ones first), shaped by where the click is
    static const int order[deq::kBands] = { 2, 3, 4, 5, 1, 6, 0, 7 };
    int free = -1;
    for (int o : order) if (! params.band[o].on) { free = o; break; }
    if (free < 0) return;
    const double hz = juce::jlimit(10.0, 30000.0, hzFor(e.position.x));
    const int type = hz < 35.0 ? deq::LowCut : (hz > 15000.0 ? deq::HighCut : deq::Bell);
    for (const char* w : { "type", "freq", "gain", "q", "on" })
        if (auto* p = proc.apvts.getParameter(EqProcessor::pid(free, w))) {
            p->beginChangeGesture();
            const float v = juce::String(w) == "type" ? (float) type : juce::String(w) == "freq" ? (float) hz
                          : juce::String(w) == "gain" ? (type == deq::Bell ? (float) juce::jlimit(-30.0, 30.0, std::round(dbFor(e.position.y) * 10.0) / 10.0) : 0.0f)
                          : juce::String(w) == "q" ? (type == deq::Bell ? 1.0f : 0.71f) : 1.0f;
            p->setValueNotifyingHost(p->convertTo0to1(v));
            p->endChangeGesture();
        }
    if (onSelect) onSelect(free);
}

void Display::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& w) {
    int b = bandAt(e.position);
    if (b < 0) b = proc.selectedBand.load();
    if (b < 0 || ! params.band[b].on || std::abs(w.deltaY) < 1e-6f) return;
    const float q = juce::jlimit(0.1f, 40.0f, params.band[b].q * std::pow(1.12f, w.deltaY > 0 ? 1.0f : -1.0f));
    if (auto* p = proc.apvts.getParameter(EqProcessor::pid(b, "q"))) { p->beginChangeGesture(); p->setValueNotifyingHost(p->convertTo0to1(q)); p->endChangeGesture(); }
}

void Display::showMenu(int b) {
    const auto& p = params.band[b];
    juce::PopupMenu m;
    m.addSectionHeader(U("Bande ") + juce::String(b + 1));
    for (int t = 0; t < deq::kNumTypes; ++t) m.addItem(1 + t, U(kTypeShort[t]), true, p.type == t);
    m.addSeparator();
    static const char* places[deq::kNumPlaces] = { "Stéréo", "Mid (centre)", "Side (côtés)", "Gauche", "Droite" };
    juce::PopupMenu pl;
    for (int k = 0; k < deq::kNumPlaces; ++k) pl.addItem(11 + k, U(places[k]), true, p.place == k);
    m.addSubMenu(U("Placement"), pl);
    if (p.type == deq::LowCut || p.type == deq::HighCut) {
        juce::PopupMenu sl;
        for (int k = 0; k < deq::kNumSlopes; ++k) sl.addItem(21 + k, juce::String(deq::slopeOrder(k) * 6) + " dB/oct", true, p.slope == k);
        m.addSubMenu(U("Pente"), sl);
    }
    m.addSeparator();
    m.addItem(31, U("Écouter la bande"), p.on, proc.solo.load() == b);
    m.addItem(32, U("Remettre la bande à zéro"));
    m.addItem(33, p.on ? U("Éteindre la bande") : U("Allumer la bande"));
    juce::Component::SafePointer<Display> self(this);
    m.showMenuAsync(juce::PopupMenu::Options().withMousePosition(), [self, b](int r) {
        if (self == nullptr || r == 0) return;
        auto& pr = self->proc;
        auto set = [&](const char* w, float v) {
            if (auto* q = pr.apvts.getParameter(EqProcessor::pid(b, w))) { q->beginChangeGesture(); q->setValueNotifyingHost(q->convertTo0to1(v)); q->endChangeGesture(); }
        };
        if (r >= 1 && r <= deq::kNumTypes) set("type", (float) (r - 1));
        else if (r >= 11 && r < 11 + deq::kNumPlaces) set("place", (float) (r - 11));
        else if (r >= 21 && r < 21 + deq::kNumSlopes) set("slope", (float) (r - 21));
        else if (r == 31) pr.solo = pr.solo.load() == b ? -1 : b;
        else if (r == 32) { set("gain", 0.0f); set("dyn", 0.0f); set("place", 0.0f);
                            set("q", self->params.band[b].type == deq::Bell || self->params.band[b].type == deq::Notch ? 1.0f : 0.71f); }
        else if (r == 33) set("on", self->params.band[b].on ? 0.0f : 1.0f);
    });
}

// ============================================================================ content
Content::Content(EqProcessor& p)
    : proc(p), display(p), output(Knob::Small), autoGain(p.apvts, "autogain", "GAIN AUTO", "chip"),
      analyser(p.apvts, "analyser", "ANALYSEUR"), scale(p.apvts, "scale", U("ÉCHELLE")) {
    addAndMakeVisible(display);
    display.onSelect = [this](int b) { select(b); };
    updateBtn.getProperties().set("fontSize", 11.0f);
    updateBtn.onClick = [this] { updateClicked(); };
    presetBtn.setTooltip(U("Préréglages par catégorie : un point de départ, à ajuster sur la courbe."));
    presetBtn.onClick = [this] {
        juce::PopupMenu m, sub;
        juce::String cat;
        bool tick = false;
        auto flush = [&] { if (cat.isNotEmpty()) m.addSubMenu(cat, sub, true, nullptr, tick); sub = {}; tick = false; };
        for (int i = 0; i < proc.getNumPrograms(); ++i) {
            const auto c = U(eqPresets()[(size_t) i].cat);
            if (c != cat) { flush(); cat = c; }
            tick = tick || i == proc.program;
            sub.addItem(i + 1, proc.getProgramName(i), true, i == proc.program);
        }
        flush();
        const juce::Component::SafePointer<Content> safe(this);
        m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&presetBtn), [safe](int r) {
            if (auto* c = safe.getComponent(); c != nullptr && r > 0) c->choosePreset(r - 1);
        });
    };
    prevBtn.setButtonText("<"); nextBtn.setButtonText(">");
    prevBtn.onClick = [this] { choosePreset((proc.program + proc.getNumPrograms() - 1) % proc.getNumPrograms()); };
    nextBtn.onClick = [this] { choosePreset((proc.program + 1) % proc.getNumPrograms()); };
    for (auto* b : { &updateBtn, &presetBtn, &prevBtn, &nextBtn }) addAndMakeVisible(b);

    for (int b = 0; b < deq::kBands; ++b) {
        auto& btn = bandBtn[b];
        btn.setButtonText(juce::String(b + 1));
        btn.setTooltip(U("Régler la bande ") + juce::String(b + 1));
        btn.onClick = [this, b] { select(b); };
        addAndMakeVisible(btn);
        bandOn[b] = std::make_unique<Toggle>(p.apvts, EqProcessor::pid(b, "on"), "", "switch");
        bandOn[b]->button.setTooltip(U("Allumer ou éteindre la bande ") + juce::String(b + 1));
        addAndMakeVisible(*bandOn[b]);

        auto& c = bc[b];
        c.type = std::make_unique<Choice>(p.apvts, EqProcessor::pid(b, "type"), "TYPE");
        c.slope = std::make_unique<Choice>(p.apvts, EqProcessor::pid(b, "slope"), "PENTE");
        c.place = std::make_unique<Choice>(p.apvts, EqProcessor::pid(b, "place"), "PLACEMENT");
        c.place->box.setTooltip(U("Stéréo : les deux côtés. Mid : le centre (voix, basse). Side : les côtés (largeur)."));
        struct K { std::unique_ptr<Knob>* k; Knob::Size size; const char* id; const char* name; const char* hint; };
        for (auto& q : std::initializer_list<K> {
            { &c.freq, Knob::Big, "freq", "FRÉQUENCE", "Fréquence : l'endroit du son que la bande travaille." },
            { &c.gain, Knob::Big, "gain", "GAIN", "Gain : vers la droite on ajoute, vers la gauche on retire." },
            { &c.q, Knob::Small, "q", "Largeur", "Largeur (Q) : petit = large et doux, grand = étroit et précis." },
            { &c.dyn, Knob::Small, "dyn", "Dynamique", "Dynamique : 0 = bande fixe. Vers la gauche, la bande baisse seulement quand ça dépasse le seuil (sifflantes, résonances). Vers la droite, elle monte." },
            { &c.thr, Knob::Small, "thr", "Seuil", "Seuil : le niveau à partir duquel la bande dynamique agit." } }) {
            *q.k = std::make_unique<Knob>(q.size);
            (*q.k)->attach(p.apvts, EqProcessor::pid(b, q.id));
            (*q.k)->setName(U(q.name));
            (*q.k)->setHint(U(q.hint));
            (*q.k)->slider.setColour(juce::Slider::rotarySliderFillColourId, bandColour(b));
        }
        for (juce::Component* comp : { (juce::Component*) c.type.get(), (juce::Component*) c.slope.get(), (juce::Component*) c.place.get(),
                                       (juce::Component*) c.freq.get(), (juce::Component*) c.gain.get(), (juce::Component*) c.q.get(),
                                       (juce::Component*) c.dyn.get(), (juce::Component*) c.thr.get() })
            addChildComponent(comp);
    }

    listenBtn.setButtonText(U("ÉCOUTER LA BANDE"));
    listenBtn.getProperties().set("fontSize", 11.0f);
    listenBtn.setTooltip(U("N'entendre que la zone de cette bande, pour trouver une résonance (aussi : Alt + clic sur le point)."));
    listenBtn.onClick = [this] { proc.solo = proc.solo.load() == selected ? -1 : selected; };
    addAndMakeVisible(listenBtn);
    resetBandBtn.setButtonText(U("REMETTRE À ZÉRO"));
    resetBandBtn.getProperties().set("fontSize", 11.0f);
    resetBandBtn.onClick = [this] {
        for (auto [w, v] : { std::pair<const char*, float> { "gain", 0.0f }, { "dyn", 0.0f }, { "place", 0.0f } })
            if (auto* q = proc.apvts.getParameter(EqProcessor::pid(selected, w))) { q->beginChangeGesture(); q->setValueNotifyingHost(q->convertTo0to1(v)); q->endChangeGesture(); }
    };
    addAndMakeVisible(resetBandBtn);

    output.attach(p.apvts, "out"); output.setName("SORTIE"); output.setHint(U("Sortie : le volume final."));
    autoGain.button.setTooltip(U("Gain auto : garde le même volume quand vous montez ou baissez des bandes, pour comparer sans vous tromper."));
    for (juce::Component* c : { (juce::Component*) &output, (juce::Component*) &autoGain, (juce::Component*) &analyser, (juce::Component*) &scale }) addAndMakeVisible(c);

    setSize(W, H);
    select(juce::jlimit(0, deq::kBands - 1, proc.selectedBand.load()));
    refreshUpdateButton();
    if (Updater::autoCheckEnabled()) updater->check(false);
    startTimerHz(30);
}

Content::~Content() { stopTimer(); proc.solo = -1; }

void Content::choosePreset(int i) {
    proc.setCurrentProgram(i);
    const auto& q = eqPresets()[(size_t) proc.program];
    if (! q.bands.empty()) select(q.bands[q.bands.size() > 1 ? 1 : 0].band); else refreshBandPanel();
}

void Content::select(int b) {
    selected = juce::jlimit(0, deq::kBands - 1, b);
    if (proc.solo.load() >= 0) proc.solo = selected;
    proc.selectedBand = selected;
    for (int i = 0; i < deq::kBands; ++i) {
        auto& c = bc[i];
        for (juce::Component* comp : { (juce::Component*) c.type.get(), (juce::Component*) c.place.get(), (juce::Component*) c.freq.get(), (juce::Component*) c.q.get() })
            comp->setVisible(i == selected);
        bandBtn[i].setToggleState(i == selected, juce::dontSendNotification);
    }
    shownType = -1;
    refreshBandPanel();
    repaint();
}

void Content::refreshBandPanel() {
    const auto p = proc.currentParams();
    const auto& b = p.band[selected];
    if (b.type != shownType) {
        shownType = b.type;
        const bool cut = b.type == deq::LowCut || b.type == deq::HighCut;
        for (int i = 0; i < deq::kBands; ++i) {
            const bool me = i == selected;
            bc[i].slope->setVisible(me && cut);
            for (auto* k : { bc[i].gain.get(), bc[i].dyn.get(), bc[i].thr.get() }) k->setVisible(me && hasGain(b.type));
        }
        repaint(rBand);
    }
    const float al = b.on ? 1.0f : 0.5f;
    auto& c = bc[selected];
    for (auto* k : { c.freq.get(), c.gain.get(), c.q.get(), c.dyn.get(), c.thr.get() }) k->setAlpha(al);
    listenBtn.setToggleState(proc.solo.load() == selected, juce::dontSendNotification);
    listenBtn.setEnabled(b.on);
    const auto t = proc.getProgramName(proc.program) + (proc.presetModified() ? " *" : "");
    if (presetBtn.getButtonText() != t) presetBtn.setButtonText(t);
}

void Content::timerCallback() {
    display.refresh();
    refreshBandPanel();
    needle += (juce::jlimit(-40.0f, 6.0f, display.vu) - needle) * (display.vu > needle ? 0.45f : 0.22f);
    clip = proc.engine.outputPeak() > 0.999f ? 1.0f : clip * 0.93f;
    repaint(rBands);
    repaint(rMeter.expanded(4));
    refreshUpdateButton();
}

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
            .withTitle(U("Installation de LAAƁAL v") + i.latestVersion)
            .withMessage(U("L'installeur de la nouvelle version vient de s'ouvrir.\n\n"
                           "Enregistrez votre projet Cubase avant de continuer : l'installeur vous proposera de fermer Cubase "
                           "pour remplacer le plugin. Vos réglages sont conservés."))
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
            .withTitle(U("LAAƁAL v") + i.latestVersion + U(" est disponible"))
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
    m.addSectionHeader(U("LAAƁAL v") + Updater::currentVersion());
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
void Content::paintMeter(juce::Graphics& g) {
    const auto scr = rMeter.toFloat();
    du::drawScreen(g, scr);
    const auto face = scr.reduced(7.0f);
    juce::Graphics::ScopedSaveState ss(g);
    juce::Path clipPath; clipPath.addRoundedRectangle(face, 4.0f);
    g.reduceClipRegion(clipPath);
    juce::ColourGradient lamp(juce::Colour(0xfffff3d2), face.getCentreX(), face.getBottom() + 10.0f, juce::Colour(0xffd3b071), face.getX(), face.getY(), true);
    g.setGradientFill(lamp);
    g.fillRect(face);
    const juce::Point<float> pivot(face.getCentreX(), face.getBottom() + 18.0f);
    const float R = 67.0f;
    const juce::Colour black(0xff2a2118), red(0xffb3261e);
    auto angle = [](float v) { return -0.84f + 1.68f * juce::jlimit(0.0f, 1.0f, std::pow(10.0f, juce::jlimit(-40.0f, 3.5f, v) / 20.0f) / 1.4125f); };
    juce::Path arc; arc.addCentredArc(pivot.x, pivot.y, R, R, 0.0f, -0.84f, 0.84f, true);
    g.setColour(black); g.strokePath(arc, juce::PathStrokeType(1.2f));
    juce::Path zone; zone.addCentredArc(pivot.x, pivot.y, R - 3.0f, R - 3.0f, 0.0f, angle(0.0f), 0.84f, true);
    g.setColour(red.withAlpha(0.8f)); g.strokePath(zone, juce::PathStrokeType(4.0f));
    g.setFont(font(8.5f, true));
    for (float v : { -20.0f, -10.0f, -5.0f, 0.0f, 3.0f }) {
        const float an = angle(v);
        g.setColour(v >= 0 ? red : black);
        g.drawLine({ pivot.getPointOnCircumference(R, an), pivot.getPointOnCircumference(R + 5.0f, an) }, 1.2f);
        g.drawText(juce::String(std::abs((int) v)), juce::Rectangle<float>(20, 10).withCentre(pivot.getPointOnCircumference(R + 11.0f, an)), juce::Justification::centred);
    }
    g.setColour(black.withAlpha(0.7f));
    g.setFont(du::spaced(8.0f, 0.12f, true));
    g.drawText("VU SORTIE", face.withTrimmedTop(face.getHeight() - 38.0f).withHeight(10.0f), juce::Justification::centred);
    const auto tip = pivot.getPointOnCircumference(R + 3.0f, angle(needle));
    g.setColour(juce::Colours::black.withAlpha(0.22f));
    g.drawLine({ pivot.translated(3, 3), tip.translated(3, 3) }, 2.0f);
    g.setColour(red);
    g.drawLine({ pivot, tip }, 1.6f);
    du::drawLed(g, { face.getRight() - 9.0f, face.getBottom() - 9.0f }, 2.8f, colours::red, clip > 0.1f);
    juce::ColourGradient gl(juce::Colours::white.withAlpha(0.28f), face.getX(), face.getY(), juce::Colours::white.withAlpha(0.0f), face.getX(), face.getY() + 30.0f, false);
    g.setGradientFill(gl);
    g.fillRect(face.withHeight(30.0f));
}

void Content::paint(juce::Graphics& g) {
    const float w = (float) W, h = (float) H, hh = (float) headerH;
    juce::ColourGradient bg(juce::Colour(0xff143024), 0, 0, juce::Colour(0xff06110c), 0, h, false);
    g.setGradientFill(bg);
    g.fillAll();
    g.setTiledImageFill(du::brushedTexture(), 0, 0, 1.0f);
    g.fillAll();

    // ---- header
    juce::ColourGradient hg(juce::Colour(0xff3a755b), 0, 0, juce::Colour(0xff143a2b), 0, hh, false);
    g.setGradientFill(hg);
    g.fillRect(0.0f, 0.0f, w, hh);
    g.setTiledImageFill(du::brushedLightTexture(), 0, 0, 1.0f);
    g.fillRect(0.0f, 0.0f, w, hh);
    g.setColour(juce::Colours::white.withAlpha(0.18f));
    g.drawHorizontalLine(0, 0, w);
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.drawHorizontalLine(headerH - 1, 0, w);
    du::drawScrew(g, { 8.0f, 8.0f }, 2.6f, 0.4f);
    du::drawScrew(g, { w - 8.0f, 8.0f }, 2.6f, 1.3f);
    const auto lf = font(25.0f, true);
    const juce::String a = "LAA", b = U("ƁAL");
    const float aw = juce::GlyphArrangement::getStringWidth(lf, a), bw = juce::GlyphArrangement::getStringWidth(lf, b);
    g.setFont(lf);
    g.setColour(juce::Colours::black.withAlpha(0.5f));
    g.drawText(a + b, 19, 5, (int) (aw + bw) + 6, 27, juce::Justification::centredLeft);
    g.setColour(colours::ink);
    g.drawText(a, 18, 4, (int) aw + 4, 27, juce::Justification::centredLeft);
    {
        juce::ColourGradient gg(juce::Colour(0xfffff0c4), 0, 7, juce::Colour(0xffc7912f), 0, 30, false);
        g.setGradientFill(gg);
        g.drawText(b, 21 + juce::roundToInt(aw), 4, (int) bw + 6, 27, juce::Justification::centredLeft);
    }
    du::drawBrandMark(g, { 27.0f + aw + bw + 10.0f, 8.0f, 62.0f, 20.0f });
    g.setFont(font(9.0f));
    const float mbw = juce::GlyphArrangement::getStringWidth(font(9.0f), "Made By ");
    g.setColour(colours::inkDim);
    g.drawText("Made By ", 19, 32, 50, 11, juce::Justification::centredLeft);
    g.setColour(colours::amberInk);
    g.setFont(font(9.0f, true));
    g.drawText("Diagnostic Music (Khus)", 19 + (int) mbw, 32, 180, 11, juce::Justification::centredLeft);

    g.setColour(juce::Colour(0xff04100b));
    g.fillRect(0.0f, hh, w, (float) bandH);
    du::drawMotifBand(g, { 0.0f, hh + 1.0f, w, (float) bandH - 2.0f }, 0.6f, false);

    // ---- plates
    du::drawPlate(g, rBands.toFloat(), "", "", 0, 0.9f);
    du::drawPlate(g, rBand.toFloat(), "", "", 0, 1.9f);
    const auto p = proc.currentParams();
    for (int i = 0; i < deq::kBands; ++i) {
        const int x = rBands.getX() + 10 + i * 121;
        const auto& bp = p.band[i];
        const auto col = bandColour(i);
        if (i > 0) {
            g.setColour(juce::Colours::black.withAlpha(0.32f)); g.drawVerticalLine(x - 4, (float) rBands.getY() + 9.0f, (float) rBands.getBottom() - 9.0f);
            g.setColour(juce::Colours::white.withAlpha(0.08f)); g.drawVerticalLine(x - 3, (float) rBands.getY() + 9.0f, (float) rBands.getBottom() - 9.0f);
        }
        du::drawLed(g, { (float) x + 8.0f, (float) rBands.getCentreY() }, 3.6f, col, bp.on);
        g.setColour(bp.on ? colours::ink : colours::inkDim);
        g.setFont(font(10.5f, true));
        g.drawText(U(kTypeShort[bp.type]), x + 52, rBands.getY() + 9, 66, 13, juce::Justification::centredLeft, true);
        g.setColour(bp.on ? colours::inkSoft : colours::inkDim);
        g.setFont(font(10.0f));
        g.drawText(hzLabel(bp.freq), x + 52, rBands.getY() + 22, 66, 12, juce::Justification::centredLeft, true);
    }
    // the selected band
    const auto& sb = p.band[selected];
    const auto col = bandColour(selected);
    g.setColour(col.withAlpha(0.2f)); g.fillRoundedRectangle(20.0f, (float) rBand.getY() + 9.0f, 6.0f, 21.0f, 3.0f);
    g.setColour(col); g.fillRoundedRectangle(21.5f, (float) rBand.getY() + 11.0f, 3.0f, 17.0f, 1.5f);
    g.setFont(font(14.0f, true));
    g.setColour(colours::ink);
    g.drawText("BANDE " + juce::String(selected + 1), 32, rBand.getY() + 10, 90, 19, juce::Justification::centredLeft);
    g.setFont(font(10.0f, true));
    g.setColour(sb.on ? col : colours::inkDim);
    g.drawText(sb.on ? U("ALLUMÉE") : U("ÉTEINTE"), 112, rBand.getY() + 10, 64, 19, juce::Justification::centredRight);
    if (deq::isDynamic(sb)) {
        const float now = proc.engine.dynamicOffsetDb(selected);
        g.setColour(colours::inkSoft);
        g.setFont(font(11.0f));
        g.drawText(U("en ce moment : ") + (std::abs(now) < 0.05f ? U("au repos") : dbLabel(now)), 480, rBand.getBottom() - 78, 250, 14, juce::Justification::centred);
    } else if (! hasGain(sb.type)) {
        g.setColour(colours::inkDim);
        g.setFont(font(11.0f));
        g.drawFittedText(sb.type == deq::Notch ? U("Coupure : retire une seule fréquence.\nRéglez la largeur.") : U("Coupe : enlève tout ce qui dépasse.\nRéglez la fréquence et la pente."),
                         576, rBand.getY() + 40, 160, 60, juce::Justification::centredLeft, 3);
    }
    g.setColour(juce::Colours::black.withAlpha(0.35f)); g.drawVerticalLine(748, (float) rBand.getY() + 14.0f, (float) rBand.getBottom() - 14.0f);
    g.setColour(juce::Colours::white.withAlpha(0.08f)); g.drawVerticalLine(749, (float) rBand.getY() + 14.0f, (float) rBand.getBottom() - 14.0f);
    paintMeter(g);

    // ---- footer
    const float fy = h - (float) footerH;
    g.setColour(juce::Colour(0xff04100b));
    g.fillRect(0.0f, fy, w, (float) footerH);
    g.setColour(colours::inkDim.withAlpha(0.8f));
    g.setFont(font(9.5f));
    g.drawText(U("Latence 0 ms   -   ") + (proc.getMainBusNumInputChannels() > 1 ? U("Stéréo") : U("Piste mono")), 12, (int) fy, 240, footerH, juce::Justification::centredLeft);
    g.drawText(U("Double-clic sur un bouton : valeur par défaut"), W - 262, (int) fy, 250, footerH, juce::Justification::centredRight);
}

void Content::resized() {
    prevBtn.setBounds(300, 11, 24, 26);
    presetBtn.setBounds(328, 11, 300, 26);
    nextBtn.setBounds(632, 11, 24, 26);
    updateBtn.setBounds(W - 150, 11, 136, 26);
    display.setBounds(8, headerH + bandH + 6, W - 16, 312);
    rBands = { 8, 380, W - 16, 48 };
    rBand = { 8, 434, W - 16, H - footerH - 6 - 434 };
    for (int i = 0; i < deq::kBands; ++i) {
        const int x = rBands.getX() + 10 + i * 121;
        bandBtn[i].setBounds(x + 17, rBands.getY() + 6, 30, 20);
        bandOn[i]->setBounds(x + 16, rBands.getY() + 28, 32, 16);
    }
    const int y = rBand.getY();
    for (int i = 0; i < deq::kBands; ++i) {
        auto& c = bc[i];
        c.type->setBounds(20, y + 38, 156, 40);
        c.place->setBounds(20, y + 84, 156, 40);
        c.slope->setBounds(20, y + 130, 156, 40);
        c.freq->setBounds(188, y + 12, 136, 158);
        c.gain->setBounds(334, y + 12, 136, 158);
        c.q->setBounds(486, y + 10, 78, 94);
        c.dyn->setBounds(570, y + 10, 78, 94);
        c.thr->setBounds(654, y + 10, 78, 94);
    }
    listenBtn.setBounds(486, y + 138, 122, 28);
    resetBandBtn.setBounds(614, y + 138, 122, 28);
    output.setBounds(758, y + 8, 76, 96);
    rMeter = { 840, y + 10, 142, 94 };
    autoGain.setBounds(760, y + 138, 0, 0);
    autoGain.setBounds(758, y + 110, 224, 22);
    analyser.setBounds(758, y + 134, 118, 40);
    scale.setBounds(882, y + 134, 100, 40);
}

// ============================================================================ editor
EqEditor::EqEditor(EqProcessor& p) : AudioProcessorEditor(p), content(p) {
    setLookAndFeel(&lnf);
    content.setLookAndFeel(&lnf);
    addAndMakeVisible(content);
    float s = 1.0f;
    if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        s = juce::jmin(s, (float) d->userArea.getWidth() * 0.95f / (float) baseW, (float) (d->userArea.getHeight() - 60) * 0.95f / (float) baseH);
    s = juce::jmax(0.6f, s);
    setResizable(true, true);
    setResizeLimits(baseW * 6 / 10, baseH * 6 / 10, baseW * 2, baseH * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio((double) baseW / baseH);
    setSize(juce::roundToInt((float) baseW * s), juce::roundToInt((float) baseH * s));
}

EqEditor::~EqEditor() {
    content.setLookAndFeel(nullptr);
    setLookAndFeel(nullptr);
}

void EqEditor::resized() { content.setTransform(juce::AffineTransform::scale((float) getWidth() / (float) baseW)); }
