#include "PluginEditor.h"
#include "Presets.h"

using namespace kvui;

static juce::String U(const char* s) { return juce::String::fromUTF8(s); }

static juce::String noteLabel(float midi) {
    if (midi <= 0) return U("—");
    int n = (int) std::lround(midi);
    int pc = ((n % 12) + 12) % 12;
    int oct = n / 12 - 1;
    return juce::String(koravox::noteNameFr(pc)) + juce::String(oct) + "  (" + koravox::noteNameEn(pc) + juce::String(oct) + ")";
}
static juce::String noteShort(float midi) {
    if (midi <= 0) return {};
    int n = (int) std::lround(midi);
    int pc = ((n % 12) + 12) % 12;
    return juce::String(koravox::noteNameFr(pc)) + juce::String(n / 12 - 1);
}

static juce::Font font(float size, bool bold = false) {
    return juce::Font(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain));
}
static juce::Font spaced(float size, float kerning, bool bold = false) {
    return font(size, bold).withExtraKerningFactor(kerning);
}

// ============================================================================ drawing helpers
// fine brushed-metal grain, tiled over every panel
static const juce::Image& brushedTexture() {
    static const juce::Image img = [] {
        juce::Image im(juce::Image::ARGB, 96, 12, true);
        juce::Random rnd(1234);
        for (int y = 0; y < im.getHeight(); ++y)
            for (int x = 0; x < im.getWidth(); ++x) {
                const bool lightRow = (y % 3) == 0;
                const float n = rnd.nextFloat();
                const juce::uint8 a = (juce::uint8) ((lightRow ? 5 : 3) + (int) (n * 5.0f));
                im.setPixelAt(x, y, lightRow ? juce::Colour::fromRGBA(255, 255, 255, a) : juce::Colour::fromRGBA(0, 0, 0, a));
            }
        return im;
    }();
    return img;
}

// a small slotted screw, like on a rack panel
static void drawScrew(juce::Graphics& g, juce::Point<float> c, float r, float angle) {
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.fillEllipse(c.x - r - 0.5f, c.y - r + 0.8f, 2 * r + 1, 2 * r + 1);
    juce::ColourGradient grad(juce::Colour(0xffa7a197), c.x - r * 0.5f, c.y - r * 0.6f, juce::Colour(0xff3b3a37), c.x + r, c.y + r, true);
    g.setGradientFill(grad);
    g.fillEllipse(c.x - r, c.y - r, 2 * r, 2 * r);
    g.setColour(juce::Colour(0xff1c1c1b));
    g.drawEllipse(c.x - r, c.y - r, 2 * r, 2 * r, 0.6f);
    const juce::Point<float> d(std::cos(angle) * r * 0.72f, std::sin(angle) * r * 0.72f);
    g.setColour(juce::Colour(0xff201f1d));
    g.drawLine({ c - d, c + d }, 1.1f);
    g.setColour(juce::Colours::white.withAlpha(0.18f));
    g.drawLine({ c - d + juce::Point<float>(0.4f, 0.6f), c + d + juce::Point<float>(0.4f, 0.6f) }, 0.5f);
}

// Sahel-style geometric band (lozenges, chevrons and dots), drawn very faintly in amber
static void drawMotifBand(juce::Graphics& g, juce::Rectangle<float> r, float alpha) {
    const float h = r.getHeight(), cy = r.getCentreY();
    const float step = h * 1.25f;
    juce::Path lozenges, chevrons;
    for (float x = r.getX() - step; x < r.getRight() + step; x += step) {
        const float cx = x + step * 0.5f, dh = h * 0.30f, dw = step * 0.36f;
        lozenges.startNewSubPath(cx - dw, cy); lozenges.lineTo(cx, cy - dh); lozenges.lineTo(cx + dw, cy); lozenges.lineTo(cx, cy + dh); lozenges.closeSubPath();
        // chevrons pointing outwards above and below each lozenge
        chevrons.startNewSubPath(cx - dw * 0.7f, r.getY() + h * 0.14f); chevrons.lineTo(cx, r.getY() + h * 0.02f); chevrons.lineTo(cx + dw * 0.7f, r.getY() + h * 0.14f);
        chevrons.startNewSubPath(cx - dw * 0.7f, r.getBottom() - h * 0.14f); chevrons.lineTo(cx, r.getBottom() - h * 0.02f); chevrons.lineTo(cx + dw * 0.7f, r.getBottom() - h * 0.14f);
    }
    g.setColour(colours::accent.withAlpha(alpha));
    g.strokePath(lozenges, juce::PathStrokeType(1.0f));
    g.setColour(colours::accent2.withAlpha(alpha * 0.8f));
    g.strokePath(chevrons, juce::PathStrokeType(0.9f));
    g.setColour(colours::accent.withAlpha(alpha * 1.3f));
    for (float x = r.getX() - step; x < r.getRight() + step; x += step) {
        g.fillEllipse(x + step * 0.5f - 1.2f, cy - 1.2f, 2.4f, 2.4f);           // lozenge centre
        g.fillEllipse(x - 0.9f, cy - 0.9f, 1.8f, 1.8f);                          // between lozenges
    }
}

// engraved horizontal rule with a small lozenge in the middle
static void drawRule(juce::Graphics& g, float x0, float x1, float y) {
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.drawLine(x0, y, x1, y, 1.0f);
    g.setColour(juce::Colours::white.withAlpha(0.07f));
    g.drawLine(x0, y + 1, x1, y + 1, 1.0f);
    const float cx = (x0 + x1) * 0.5f;
    juce::Path d;
    d.addTriangle(cx - 4, y + 0.5f, cx, y - 3.5f, cx + 4, y + 0.5f);
    d.addTriangle(cx - 4, y + 0.5f, cx, y + 4.5f, cx + 4, y + 0.5f);
    g.setColour(colours::accent.withAlpha(0.45f));
    g.fillPath(d);
}

// the metal switch used by toggles (track + ball)
static void drawSwitch(juce::Graphics& g, juce::Rectangle<float> t, bool on, bool hi) {
    const float rr = t.getHeight() * 0.5f;
    juce::ColourGradient track(on ? juce::Colour(0xff493c2b) : juce::Colour(0xff262829), t.getX(), t.getY(),
                               on ? juce::Colour(0xff79603a) : juce::Colour(0xff50504d), t.getX(), t.getBottom(), false);
    g.setGradientFill(track);
    g.fillRoundedRectangle(t, rr);
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.drawRoundedRectangle(t.reduced(1.0f).translated(0, 0.5f), rr - 1, 1.0f);
    g.setColour(on ? juce::Colour(0xffbd8a45) : (hi ? juce::Colour(0xffa58b67) : juce::Colour(0xff79736a)));
    g.drawRoundedRectangle(t, rr, 1.0f);
    const float br = t.getHeight() * 0.62f;
    const float bx = on ? t.getRight() - br - (t.getHeight() - br) * 0.5f : t.getX() + (t.getHeight() - br) * 0.5f;
    const juce::Rectangle<float> ball(bx, t.getCentreY() - br * 0.5f, br, br);
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.fillEllipse(ball.translated(0, 1.0f));
    juce::ColourGradient bg(on ? juce::Colour(0xffffe0a0) : juce::Colour(0xffeee6d4), ball.getX() + br * 0.35f, ball.getY() + br * 0.25f,
                            on ? juce::Colour(0xff6c4621) : juce::Colour(0xff5d5a54), ball.getRight(), ball.getBottom(), true);
    bg.addColour(0.65, on ? juce::Colour(0xffd79339) : juce::Colour(0xff999386));
    g.setGradientFill(bg);
    g.fillEllipse(ball);
    if (on) {
        g.setColour(colours::accent.withAlpha(0.18f));
        g.fillEllipse(ball.expanded(2.5f));
    }
}

static void drawLed(juce::Graphics& g, juce::Point<float> c, float r, juce::Colour col, bool lit) {
    if (lit) {
        g.setColour(col.withAlpha(0.22f));
        g.fillEllipse(c.x - r * 2.2f, c.y - r * 2.2f, r * 4.4f, r * 4.4f);
        g.setColour(col);
    } else {
        g.setColour(juce::Colour(0xff77746c));
    }
    g.fillEllipse(c.x - r, c.y - r, 2 * r, 2 * r);
    g.setColour(juce::Colours::white.withAlpha(lit ? 0.5f : 0.15f));
    g.fillEllipse(c.x - r * 0.45f, c.y - r * 0.6f, r * 0.7f, r * 0.55f);
}

// ============================================================================ LookAndFeel
LookAndFeel::LookAndFeel() {
#if JUCE_WINDOWS
    setDefaultSansSerifTypefaceName("Segoe UI");
#endif
    setColour(juce::Slider::textBoxTextColourId, juce::Colour(0xffc0b8aa));
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::rotarySliderFillColourId, colours::accent);
    setColour(juce::Label::textColourId, colours::text);
    setColour(juce::ComboBox::backgroundColourId, colours::panel);
    setColour(juce::ComboBox::outlineColourId, colours::border);
    setColour(juce::ComboBox::textColourId, colours::text);
    setColour(juce::ComboBox::arrowColourId, colours::accent);
    setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xff232527));
    setColour(juce::PopupMenu::textColourId, colours::text);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, colours::accent.withAlpha(0.85f));
    setColour(juce::PopupMenu::highlightedTextColourId, colours::bg);
    setColour(juce::PopupMenu::headerTextColourId, colours::accent);
    setColour(juce::TextButton::buttonColourId, colours::panelHi);
    setColour(juce::TextButton::textColourOffId, juce::Colour(0xffe5e0d7));
    setColour(juce::TextButton::textColourOnId, colours::bg);
    setColour(juce::ToggleButton::textColourId, colours::muted);
    setColour(juce::TextEditor::backgroundColourId, colours::panel);
    setColour(juce::TextEditor::textColourId, colours::text);
    setColour(juce::TextEditor::highlightColourId, colours::accent.withAlpha(0.4f));
    setColour(juce::CaretComponent::caretColourId, colours::accent);
    setColour(juce::AlertWindow::backgroundColourId, juce::Colour(0xff232527));
    setColour(juce::AlertWindow::textColourId, colours::text);
    setColour(juce::AlertWindow::outlineColourId, colours::border);
    setColour(juce::TooltipWindow::textColourId, colours::text);
}

void LookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end,
                                   juce::Slider& s) {
    const auto bounds = juce::Rectangle<float>((float) x, (float) y, (float) w, (float) h);
    const float r = std::min(bounds.getWidth(), bounds.getHeight()) * 0.5f - 1.0f;
    if (r < 6) return;
    const auto c = bounds.getCentre();
    const bool enabled = s.isEnabled();
    const juce::Colour acc = s.findColour(juce::Slider::rotarySliderFillColourId);

    // the raised machined knob shared by all Diagnostic Music (Khus) plugins (CELLAL, MBAAWKA)
    // ---- value ring: dark track, coloured arc (from the centre when the range is bipolar)
    const float ringR = r * 0.90f, ringW = std::max(2.0f, r * 0.12f);
    juce::Path track;
    track.addCentredArc(c.x, c.y, ringR, ringR, 0.0f, start, end, true);
    g.setColour(juce::Colour(0xff3a3a37));
    g.strokePath(track, juce::PathStrokeType(ringW, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
    const auto range = s.getRange();
    const bool bipolar = range.getStart() < 0 && range.getEnd() > 0;
    const float from = bipolar ? start + (end - start) * (float) s.valueToProportionOfLength(0.0) : start;
    const float to = start + pos * (end - start);
    if (std::abs(to - from) > 0.001f) {
        juce::Path val;
        val.addCentredArc(c.x, c.y, ringR, ringR, 0.0f, std::min(from, to), std::max(from, to), true);
        const auto col = enabled ? acc : acc.withSaturation(0.1f).withAlpha(0.4f);
        g.setColour(col.withAlpha(0.25f));
        g.strokePath(val, juce::PathStrokeType(ringW + 3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
        g.setColour(col);
        g.strokePath(val, juce::PathStrokeType(ringW, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
    }
    // scale dots between the ring and the knob
    g.setColour(juce::Colour(0xffb7a88b).withAlpha(enabled ? 0.45f : 0.2f));
    const int ticks = r > 20 ? 10 : 6;
    for (int i = 0; i <= ticks; ++i) {
        const float a = start + (end - start) * (float) i / (float) ticks;
        const auto p = c.getPointOnCircumference(r * 0.80f, a);
        g.fillEllipse(p.x - 0.8f, p.y - 0.8f, 1.6f, 1.6f);
    }

    // ---- raised machined knob
    const float rb = r * 0.70f;
    const float lift = rb * 0.10f;                         // the knob stands out of the panel
    // cast shadow, soft
    for (int i = 0; i < 4; ++i) {
        const float e = rb * (1.0f + 0.05f * (float) i);
        g.setColour(juce::Colours::black.withAlpha(0.16f - 0.03f * (float) i));
        g.fillEllipse(c.x - e + rb * 0.10f, c.y - e + rb * 0.20f + (float) i, e * 2, e * 2);
    }
    // side wall (the cylinder), knurled
    const juce::Point<float> wc(c.x, c.y + lift * 0.5f);
    juce::ColourGradient wall(juce::Colour(0xff55534f), wc.x, wc.y - rb, juce::Colour(0xff101112), wc.x, wc.y + rb, false);
    wall.addColour(0.55, juce::Colour(0xff26272a));
    g.setGradientFill(wall);
    g.fillEllipse(wc.x - rb, wc.y - rb, rb * 2, rb * 2);
    {
        const int teeth = r > 20 ? 48 : 32;
        for (int i = 0; i < teeth; ++i) {
            const float a = juce::MathConstants<float>::twoPi * (float) i / (float) teeth;
            const auto p1 = wc.getPointOnCircumference(rb * 0.88f, a), p2 = wc.getPointOnCircumference(rb * 0.995f, a);
            const float light = 0.5f + 0.5f * std::cos(a + 0.9f);          // light comes from the top left
            g.setColour(juce::Colours::black.withAlpha(0.45f));
            g.drawLine({ p1, p2 }, 1.0f);
            g.setColour(juce::Colours::white.withAlpha(0.05f + 0.12f * light));
            g.drawLine({ p1.translated(0.6f, 0.0f), p2.translated(0.6f, 0.0f) }, 0.6f);
        }
    }
    g.setColour(juce::Colour(0xff0a0b0c));
    g.drawEllipse(wc.x - rb, wc.y - rb, rb * 2, rb * 2, 1.0f);
    // top face
    const juce::Point<float> tc(c.x, c.y - lift * 0.6f);
    const float rt = rb * 0.84f;
    juce::ColourGradient top(juce::Colour(0xff77746d), tc.x - rt * 0.40f, tc.y - rt * 0.55f, juce::Colour(0xff17181a), tc.x + rt * 0.8f, tc.y + rt * 1.0f, true);
    top.addColour(0.30, juce::Colour(0xff464541));
    top.addColour(0.70, juce::Colour(0xff26282a));
    g.setGradientFill(top);
    g.fillEllipse(tc.x - rt, tc.y - rt, rt * 2, rt * 2);
    // machined rings
    for (int k = 1; k <= 6; ++k) {
        const float rr = rt * (float) k / 7.0f;
        g.setColour(juce::Colours::white.withAlpha(k % 2 ? 0.030f : 0.018f));
        g.drawEllipse(tc.x - rr, tc.y - rr, rr * 2, rr * 2, 0.7f);
    }
    // rim: bright on top, dark below
    juce::ColourGradient rim(juce::Colours::white.withAlpha(0.42f), tc.x, tc.y - rt, juce::Colours::black.withAlpha(0.6f), tc.x, tc.y + rt, false);
    g.setGradientFill(rim);
    g.drawEllipse(tc.x - rt, tc.y - rt, rt * 2, rt * 2, std::max(1.0f, r * 0.035f));
    // specular highlight
    juce::ColourGradient spec(juce::Colours::white.withAlpha(0.20f), tc.x - rt * 0.25f, tc.y - rt * 0.55f,
                              juce::Colours::white.withAlpha(0.0f), tc.x - rt * 0.25f, tc.y + rt * 0.05f, false);
    g.setGradientFill(spec);
    g.fillEllipse(tc.x - rt * 0.72f, tc.y - rt * 0.88f, rt * 1.2f, rt * 0.72f);

    // pointer: cream line with its shadow, and a coloured dot at its tip
    const float ang = start + pos * (end - start);
    const auto p1 = tc.getPointOnCircumference(rt * 0.30f, ang), p2 = tc.getPointOnCircumference(rt * 0.90f, ang);
    const float pw = std::max(2.0f, r * 0.075f);
    g.setColour(juce::Colours::black.withAlpha(0.65f));
    g.drawLine({ p1.translated(0.7f, 1.0f), p2.translated(0.7f, 1.0f) }, pw + 0.8f);
    g.setColour(enabled ? juce::Colour(0xfffff0c7) : juce::Colour(0xff8c877c));
    g.drawLine({ p1, p2 }, pw);
    if (enabled) {
        const auto tip = tc.getPointOnCircumference(rt * 0.90f, ang);
        g.setColour(acc.withAlpha(0.9f));
        g.fillEllipse(tip.x - pw * 0.55f, tip.y - pw * 0.55f, pw * 1.1f, pw * 1.1f);
    } else {
        g.setColour(juce::Colour(0xff111315).withAlpha(0.45f));
        g.fillEllipse(c.x - r, c.y - r, r * 2, r * 2);
    }
}

void LookAndFeel::drawToggleButton(juce::Graphics& g, juce::ToggleButton& b, bool hi, bool) {
    const auto style = b.getProperties()["style"].toString();
    const bool on = b.getToggleState();
    auto r = b.getLocalBounds().toFloat();
    if (style == "chip") {
        r = r.reduced(0.5f);
        g.setColour(on ? juce::Colour(0xff2b261e) : juce::Colour(0xff222426));
        g.fillRoundedRectangle(r, 6.0f);
        g.setColour(on ? juce::Colour(0xff7a6136) : (hi ? juce::Colour(0xffa58b67) : colours::line));
        g.drawRoundedRectangle(r, 6.0f, 1.0f);
        drawLed(g, { r.getX() + 11.0f, r.getCentreY() }, 3.6f, colours::accent, on);
        g.setColour(on ? juce::Colour(0xfff3c678) : colours::muted);
        g.setFont(font(12.0f));
        g.drawText(b.getButtonText(), r.withTrimmedLeft(22).withTrimmedRight(4), juce::Justification::centredLeft, true);
        return;
    }
    // pill / power: metal switch, text on its right
    const float th = std::min(r.getHeight() - 4.0f, style == "power" ? 17.0f : 16.0f);
    const juce::Rectangle<float> t(r.getX() + 1.0f, r.getCentreY() - th * 0.5f, th * 1.85f, th);
    drawSwitch(g, t, on, hi);
    if (b.getButtonText().isNotEmpty()) {
        g.setColour(on ? colours::muted : colours::dim);
        g.setFont(font(style == "power" ? 11.5f : 12.0f));
        g.drawText(b.getButtonText(), r.withTrimmedLeft(t.getWidth() + 7.0f), juce::Justification::centredLeft, true);
    }
}

void LookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool hi, bool down) {
    auto r = b.getLocalBounds().toFloat().reduced(0.5f);
    const bool primary = b.getProperties()["primary"];
    const float rad = 5.0f;
    g.setColour(juce::Colours::black.withAlpha(0.5f));
    g.fillRoundedRectangle(r.translated(0, 1.5f), rad);
    if (b.getToggleState()) { // highlighted action (e.g. update available)
        juce::ColourGradient gr(colours::accent.brighter(hi ? 0.25f : 0.1f), r.getX(), r.getY(), colours::accent2, r.getX(), r.getBottom(), false);
        g.setGradientFill(gr);
        g.fillRoundedRectangle(r, rad);
        g.setColour(juce::Colour(0xffffd48a));
        g.drawRoundedRectangle(r, rad, 1.0f);
        return;
    }
    juce::ColourGradient gr;
    if (primary) {
        gr = juce::ColourGradient(hi ? juce::Colour(0xff795c36) : juce::Colour(0xff634c2f), r.getX(), r.getY(),
                                  hi ? juce::Colour(0xff493723) : juce::Colour(0xff302920), r.getX(), r.getBottom(), false);
        gr.addColour(0.6, hi ? juce::Colour(0xff4d3b26) : juce::Colour(0xff3a3023));
    } else {
        gr = juce::ColourGradient(hi ? juce::Colour(0xff5a5041) : juce::Colour(0xff4a4b4b), r.getX(), r.getY(),
                                  hi ? juce::Colour(0xff302c26) : juce::Colour(0xff202122), r.getX(), r.getBottom(), false);
        gr.addColour(0.54, hi ? juce::Colour(0xff3a352e) : juce::Colour(0xff282a2b));
    }
    if (down) gr.multiplyOpacity(0.8f);
    g.setGradientFill(gr);
    g.fillRoundedRectangle(r, rad);
    g.setColour(primary ? juce::Colour(0xffc09458).withAlpha(0.8f) : juce::Colour(0xff77756d).withAlpha(0.8f));
    g.drawLine(r.getX() + rad, r.getY() + 1.0f, r.getRight() - rad, r.getY() + 1.0f, 1.0f);
    g.setColour(primary ? juce::Colour(0xffa9793d) : (hi ? juce::Colour(0xffa58b67) : juce::Colour(0xff57564f)));
    g.drawRoundedRectangle(r, rad, 1.0f);
}

void LookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& b, bool, bool) {
    const bool primary = b.getProperties()["primary"];
    juce::Colour c = b.getToggleState() ? colours::bg : (primary ? juce::Colour(0xfff6d39c) : juce::Colour(0xffe5e0d7));
    if (!b.isEnabled()) c = c.withAlpha(0.4f);
    const float size = b.getProperties().contains("fontSize") ? (float) b.getProperties()["fontSize"] : 12.5f;
    g.setFont(font(size, primary || b.getToggleState()));
    auto r = b.getLocalBounds();
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.drawText(b.getButtonText(), r.translated(0, 1), juce::Justification::centred, true);
    g.setColour(c);
    g.drawText(b.getButtonText(), r, juce::Justification::centred, true);
}

void LookAndFeel::drawComboBox(juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) {
    auto r = juce::Rectangle<float>(0, 0, (float) w, (float) h).reduced(0.5f);
    juce::ColourGradient gr(juce::Colour(0xff202223), 0, 0, juce::Colour(0xff303233), 0, (float) h, false);
    g.setGradientFill(gr);
    g.fillRoundedRectangle(r, 4.0f);
    g.setColour(juce::Colours::black.withAlpha(0.5f));
    g.drawLine(r.getX() + 4, r.getY() + 1.5f, r.getRight() - 4, r.getY() + 1.5f, 1.5f);
    g.setColour(box.hasKeyboardFocus(true) || box.isPopupActive() ? juce::Colour(0xffa58b67) : juce::Colour(0xff55534d));
    g.drawRoundedRectangle(r, 4.0f, 1.0f);
    g.setColour(juce::Colours::white.withAlpha(0.06f));
    g.drawLine(r.getX() + 4, r.getBottom() + 0.5f, r.getRight() - 4, r.getBottom() + 0.5f, 1.0f);
    juce::Path arrow;
    const float ax = (float) w - 13.0f, ay = (float) h * 0.5f;
    arrow.startNewSubPath(ax - 4, ay - 2); arrow.lineTo(ax, ay + 2); arrow.lineTo(ax + 4, ay - 2);
    g.setColour(colours::muted);
    g.strokePath(arrow, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void LookAndFeel::positionComboBoxText(juce::ComboBox& box, juce::Label& label) {
    label.setBounds(4, 1, box.getWidth() - 26, box.getHeight() - 2);
    label.setFont(getComboBoxFont(box));
}

juce::Label* LookAndFeel::createSliderTextBox(juce::Slider& s) {
    auto* l = LookAndFeel_V4::createSliderTextBox(s);
    l->setFont(font(11.0f));
    l->setColour(juce::Label::textColourId, juce::Colour(0xffc0b8aa));
    l->setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    l->setColour(juce::Label::outlineColourId, juce::Colours::transparentBlack);
    l->setColour(juce::TextEditor::backgroundColourId, colours::panel);
    return l;
}

void LookAndFeel::drawTooltip(juce::Graphics& g, const juce::String& text, int width, int height) {
    auto r = juce::Rectangle<float>(0, 0, (float) width, (float) height);
    g.setColour(juce::Colour(0xff2a2c2e));
    g.fillRoundedRectangle(r, 5.0f);
    g.setColour(juce::Colour(0xff7a6136));
    g.drawRoundedRectangle(r.reduced(0.5f), 5.0f, 1.0f);
    juce::AttributedString s;
    s.setJustification(juce::Justification::centredLeft);
    s.append(text, font(13.0f), colours::text);
    juce::TextLayout tl;
    tl.createLayoutWithBalancedLineLengths(s, (float) width - 16.0f);
    tl.draw(g, r.reduced(8, 4));
}

// ============================================================================ widgets
Knob::Knob(juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& text, bool sm) : small(sm) {
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 80, small ? 14 : 15);
    slider.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.setPopupDisplayEnabled(false, false, nullptr);
    slider.setMouseDragSensitivity(220);
    addAndMakeVisible(slider);
    label.setText(text, juce::dontSendNotification);
    label.setJustificationType(juce::Justification::centred);
    label.setFont(font(small ? 11.0f : 11.5f));
    label.setColour(juce::Label::textColourId, juce::Colour(0xffd2cabc));
    label.setInterceptsMouseClicks(false, false);
    label.setMinimumHorizontalScale(0.7f);
    addAndMakeVisible(label);
    att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(s, id, slider);
    if (auto* p = s.getParameter(id)) slider.setDoubleClickReturnValue(true, p->convertFrom0to1(p->getDefaultValue()));
}

void Knob::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromTop(small ? 14 : 15).expanded(4, 0));
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, r.getWidth() + 10, small ? 14 : 15);
    slider.setBounds(r);
}

Toggle::Toggle(juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& text, const juce::String& style) {
    button.setButtonText(text);
    button.getProperties().set("style", style);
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
    box.setBounds(r.removeFromTop(30));
}

void Meter::paint(juce::Graphics& g) {
    auto r = getLocalBounds().toFloat();
    if (kind == Reduction) {
        auto cap = r.removeFromBottom(caption.isEmpty() ? 0.0f : 13.0f);
        g.setColour(colours::dim);
        g.setFont(spaced(9.0f, 0.08f, true));
        g.drawText(caption, cap.expanded(8, 0), juce::Justification::centred);
        auto bar = r.withSizeKeepingCentre(std::min(14.0f, r.getWidth()), r.getHeight());
        g.setColour(juce::Colour(0xff111315));
        g.fillRoundedRectangle(bar, 3);
        g.setColour(juce::Colours::black.withAlpha(0.6f));
        g.drawRoundedRectangle(bar, 3, 1.0f);
        const float v = juce::jlimit(0.0f, 1.0f, -shown / 20.0f);
        if (v > 0.005f) {
            auto fill = bar.reduced(2).withHeight((bar.getHeight() - 4) * v);
            juce::ColourGradient gr(colours::red, fill.getX(), fill.getY(), colours::accent, fill.getX(), fill.getBottom(), false);
            g.setGradientFill(gr);
            g.fillRoundedRectangle(fill, 2);
        }
        return;
    }
    // horizontal level bar with caption on the left
    auto cap = r.removeFromLeft(caption.isEmpty() ? 0.0f : 28.0f);
    g.setColour(colours::dim);
    g.setFont(spaced(9.0f, 0.08f, true));
    g.drawText(caption, cap, juce::Justification::centredLeft);
    auto bar = r.withSizeKeepingCentre(r.getWidth(), std::min(5.0f, r.getHeight()));
    g.setColour(juce::Colour(0xff15171a));
    g.fillRoundedRectangle(bar.expanded(0.5f), 3);
    const float v = juce::jlimit(0.0f, 1.0f, (shown + 60.0f) / 60.0f);
    if (v > 0.002f) {
        auto fill = bar.withWidth(bar.getWidth() * v);
        juce::ColourGradient gr(colours::teal, bar.getX(), 0, juce::Colour(0xffa8e5b6), bar.getRight(), 0, false);
        gr.addColour(0.86, juce::Colour(0xffd8d27a));
        gr.addColour(0.97, colours::red);
        g.setGradientFill(gr);
        g.fillRoundedRectangle(fill, 2.5f);
    }
}

void SmoothDisplay::paint(juce::Graphics& g) {
    auto r = getLocalBounds().toFloat();
    // inset screen
    g.setColour(juce::Colour(0xff141617));
    g.fillRoundedRectangle(r, 6);
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.drawRoundedRectangle(r.reduced(0.5f), 6, 1.0f);
    g.setColour(juce::Colours::white.withAlpha(0.05f));
    g.drawLine(r.getX() + 6, r.getBottom() + 0.5f, r.getRight() - 6, r.getBottom() + 0.5f, 1.0f);
    auto in = r.reduced(8, 6);
    g.setColour(colours::dim);
    g.setFont(spaced(9.0f, 0.1f, true));
    g.drawText(U("RÉSONANCES LISSÉES"), in.removeFromTop(12), juce::Justification::centredLeft);
    auto lev = in.removeFromBottom(30);
    auto labels = in.removeFromBottom(12);
    auto bars = in.reduced(0, 3);
    // grid: 0, -6, -12 dB
    for (int k = 0; k <= 2; ++k) {
        const float y = bars.getY() + bars.getHeight() * (float) k / 2.0f;
        g.setColour(juce::Colours::white.withAlpha(k == 0 ? 0.12f : 0.05f));
        g.drawHorizontalLine((int) y, bars.getX(), bars.getRight());
    }
    const int n = (int) cuts.size();
    const float bw = bars.getWidth() / (float) n;
    for (int k = 0; k < n; ++k) {
        const float v = juce::jlimit(0.0f, 1.0f, -cuts[(size_t) k] / 12.0f);
        auto slot = juce::Rectangle<float>(bars.getX() + bw * (float) k + 1.5f, bars.getY(), bw - 3.0f, bars.getHeight());
        g.setColour(juce::Colours::white.withAlpha(0.035f));
        g.fillRoundedRectangle(slot, 1.5f);
        if (v > 0.01f && active) {
            auto f = slot.withHeight(slot.getHeight() * v);
            juce::ColourGradient gr(colours::accent, f.getX(), f.getY(), colours::accent2, f.getX(), f.getBottom(), false);
            g.setGradientFill(gr);
            g.fillRoundedRectangle(f, 1.5f);
        }
    }
    g.setColour(colours::dim);
    g.setFont(font(9.0f));
    const char* tags[] = { "1k", "2k", "4k", "8k" };
    for (int t = 0; t < 4; ++t) {
        const float cx = bars.getX() + bw * (4.0f * (float) t + 0.5f);
        g.drawText(tags[t], juce::Rectangle<float>(cx - 12, labels.getY(), 24, labels.getHeight()), juce::Justification::centred);
    }
    // Niveleur: centre-zero gain bar
    auto cap = lev.removeFromTop(13);
    g.setColour(colours::dim);
    g.setFont(spaced(9.0f, 0.1f, true));
    g.drawText("NIVELEUR", cap, juce::Justification::centredLeft);
    g.setColour(active ? colours::teal : colours::dim);
    g.setFont(font(10.5f, true));
    g.drawText((levelerDb >= 0 ? "+" : "") + juce::String(levelerDb, 1) + " dB", cap, juce::Justification::centredRight);
    auto bar = lev.withSizeKeepingCentre(lev.getWidth(), 6.0f);
    g.setColour(juce::Colours::white.withAlpha(0.05f));
    g.fillRoundedRectangle(bar, 3);
    const float mid = bar.getCentreX();
    g.setColour(juce::Colours::white.withAlpha(0.25f));
    g.drawVerticalLine((int) mid, bar.getY() - 2, bar.getBottom() + 2);
    const float v = juce::jlimit(-1.0f, 1.0f, levelerDb / 9.0f);
    if (std::abs(v) > 0.01f && active) {
        auto f = v > 0 ? juce::Rectangle<float>(mid, bar.getY(), bar.getWidth() * 0.5f * v, bar.getHeight())
                       : juce::Rectangle<float>(mid + bar.getWidth() * 0.5f * v, bar.getY(), -bar.getWidth() * 0.5f * v, bar.getHeight());
        g.setColour(colours::teal);
        g.fillRoundedRectangle(f, 2);
    }
}

// ============================================================================ voice card
VoiceStrip::VoiceStrip(KoraVoxProcessor& p, int i)
    : proc(p), idx(i),
      on(p.apvts, ids::voice(i, "on"), {}, "pill"),
      interval(p.apvts, ids::voice(i, "iv"), "Intervalle", true),
      level(p.apvts, ids::voice(i, "lvl"), "Niveau", true),
      pan(p.apvts, ids::voice(i, "pan"), "Pan", true),
      formant(p.apvts, ids::voice(i, "fmt"), "Formant", true),
      detune(p.apvts, ids::voice(i, "det"), U("Désacc."), true),
      delay(p.apvts, ids::voice(i, "dly"), "Retard", true) {
    for (auto* c : std::initializer_list<juce::Component*> { &on, &interval, &level, &pan, &formant, &detune, &delay, &target })
        addAndMakeVisible(c);
    on.button.setTooltip(U("Activer / couper la voix ") + juce::String(i + 1));
    interval.slider.textFromValueFunction = [this](double v) {
        int m = (int) std::lround(proc.apvts.getRawParameterValue(ids::mode)->load());
        return intervalLabel(m, (int) std::lround(v));
    };
    interval.slider.valueFromTextFunction = [](const juce::String& t) { return (double) t.retainCharacters("-0123456789").getIntValue(); };
    interval.slider.updateText();
    interval.slider.setColour(juce::Slider::textBoxTextColourId, juce::Colour(0xffe3bd81));
    target.setJustificationType(juce::Justification::centredLeft);
    target.setFont(font(15.0f, true));
    target.setColour(juce::Label::textColourId, colours::accent);
    target.setInterceptsMouseClicks(false, false);
}

void VoiceStrip::paint(juce::Graphics& g) {
    auto r = getLocalBounds().toFloat().reduced(0.5f);
    const bool active = on.button.getToggleState();
    const bool drop = getProperties()["drop"];
    g.setColour(juce::Colours::black.withAlpha(0.35f));
    g.fillRoundedRectangle(r.translated(0, 2), 7.0f);
    juce::ColourGradient gr(juce::Colour(0xff383a3a), r.getX(), r.getY(), juce::Colour(0xff232526), r.getRight(), r.getBottom(), false);
    gr.addColour(0.65, juce::Colour(0xff292b2c));
    g.setGradientFill(gr);
    g.fillRoundedRectangle(r, 7.0f);
    g.setTiledImageFill(brushedTexture(), 0, 0, 1.0f);
    g.fillRoundedRectangle(r, 7.0f);
    g.setColour(juce::Colour(0xff6a675f).withAlpha(0.8f));
    g.drawLine(r.getX() + 7, r.getY() + 1, r.getRight() - 7, r.getY() + 1, 1.0f);
    g.setColour(drop ? colours::accent : juce::Colour(0xff4c4a44));
    g.drawRoundedRectangle(r, 7.0f, drop ? 2.0f : 1.0f);
    // header: LED, name, grip; separator
    const float hy = (float) headerH;
    drawLed(g, { 12.0f, hy * 0.5f + 1 }, 3.6f, colours::teal, active);
    g.setColour(active ? colours::text : colours::muted.withAlpha(0.7f));
    g.setFont(font(12.5f, true));
    g.drawText("Voix " + juce::String(idx + 1), 22, 1, 70, headerH, juce::Justification::centredLeft);
    g.setColour(juce::Colour(0xff4c4a44));
    g.drawLine(8, hy + 2, r.getRight() - 8, hy + 2, 1.0f);
    // grip dots (drag to reorder)
    g.setColour(colours::dim.withAlpha(0.6f));
    for (int k = 0; k < 3; ++k)
        for (int j = 0; j < 2; ++j) g.fillEllipse(r.getRight() - 56.0f + 4.0f * (float) j, hy * 0.5f - 4.0f + 4.0f * (float) k, 1.8f, 1.8f);
}

void VoiceStrip::resized() {
    const int w = getWidth();
    on.setBounds(w - 42, 5, 36, headerH - 8);
    interval.setBounds(4, headerH + 8, 66, 66);
    target.setBounds(72, headerH + 26, w - 76, 24);
    const int kw = (w - 8) / 3, y1 = headerH + 80, y2 = y1 + 70;
    level.setBounds(4, y1, kw, 66);
    pan.setBounds(4 + kw, y1, kw, 66);
    formant.setBounds(4 + 2 * kw, y1, kw, 66);
    detune.setBounds(4 + kw / 2, y2, kw, 66);
    delay.setBounds(4 + kw / 2 + kw, y2, kw, 66);
}

void VoiceStrip::refresh(int mode, float targetMidi) {
    if (mode != lastMode) {
        lastMode = mode;
        interval.slider.updateText();
        interval.setAlpha(mode == 3 ? 0.35f : 1.0f);
        interval.slider.setEnabled(mode != 3);
    }
    const bool active = on.button.getToggleState();
    juce::String t = active && targetMidi > 0 ? U("→ ") + noteShort(targetMidi) : juce::String();
    if (target.getText() != t) target.setText(t, juce::dontSendNotification);
    if (active != lastActive) {
        lastActive = active;
        const float a = active ? 1.0f : 0.5f;
        for (auto* k : { &level, &pan, &formant, &detune, &delay }) k->setAlpha(a);
        if (mode != 3) interval.setAlpha(a);
        repaint();
    }
}

void VoiceStrip::mouseMove(const juce::MouseEvent& e) {
    setMouseCursor(e.y < headerH ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}
// the press decides whether this is a drag: while the card moves under the pointer, the press point
// (given in the card's own coordinates) leaves the header
void VoiceStrip::mouseDown(const juce::MouseEvent& e) { grabbed = e.y < headerH && onDrag; if (grabbed) onDrag(*this, e, 0); }
void VoiceStrip::mouseDrag(const juce::MouseEvent& e) { if (grabbed) onDrag(*this, e, 1); }
void VoiceStrip::mouseUp(const juce::MouseEvent& e) { if (grabbed) { grabbed = false; onDrag(*this, e, 2); } }

// ============================================================================ module frame
void IconButton::paintButton(juce::Graphics& g, bool hi, bool down) {
    auto r = getLocalBounds().toFloat().reduced(1.0f);
    if (hi || down) {
        g.setColour(juce::Colours::white.withAlpha(down ? 0.14f : 0.08f));
        g.fillRoundedRectangle(r, 4.0f);
    }
    g.setColour(hi ? colours::accent : colours::muted.withAlpha(0.85f));
    auto c = r.getCentre();
    const float s = std::min(r.getWidth(), r.getHeight()) * 0.30f;
    if (icon == Hide) {
        g.drawLine(c.x - s, c.y - s, c.x + s, c.y + s, 1.5f);
        g.drawLine(c.x - s, c.y + s, c.x + s, c.y - s, 1.5f);
    } else if (icon == Detach) {
        // two overlapping windows
        g.drawRoundedRectangle(c.x - s - 1.5f, c.y - s + 1.5f, s * 1.5f, s * 1.5f, 1.5f, 1.2f);
        g.fillRoundedRectangle(c.x - s * 0.2f, c.y - s - 1.0f, s * 1.5f, s * 1.5f, 1.5f);
    } else {
        // dock: arrow into a tray
        g.drawLine(c.x, c.y - s - 1, c.x, c.y + s * 0.4f, 1.5f);
        juce::Path a; a.addTriangle(c.x - s * 0.6f, c.y, c.x + s * 0.6f, c.y, c.x, c.y + s * 0.7f);
        g.fillPath(a);
        g.drawLine(c.x - s - 1, c.y + s + 1, c.x + s + 1, c.y + s + 1, 1.5f);
    }
}

Module::Module(int i, const juce::String& t, const juce::String& eb, juce::Point<int> nat)
    : id(i), title(t), eyebrow(eb), natural(nat) {
    addAndMakeVisible(detachBtn);
    addAndMakeVisible(hideBtn);
    detachBtn.setTooltip(U("Détacher le module : il flotte au-dessus de l'interface, placez-le où vous voulez"));
    hideBtn.setTooltip(U("Masquer le module (il reste actif ; ré-affichez-le avec la barre « Modules »)"));
    detachBtn.onClick = [this] { if (onDetach) onDetach(*this); };
    hideBtn.onClick = [this] { if (onHide) onHide(*this); };
    setSize(nat.x, nat.y);
}

void Module::setPower(std::unique_ptr<Toggle> t) {
    power = std::move(t);
    powerText = power->button.getButtonText();
    addAndMakeVisible(*power);
    power->button.setTooltip(U("Allumer / couper cette section (couper = son de la section retiré, réglages gardés)"));
}

void Module::setFloating(bool f) {
    if (floating == f) return;
    floating = f;
    detachBtn.icon = f ? IconButton::Dock : IconButton::Detach;
    detachBtn.setTooltip(f ? U("Rattacher le module à sa place dans l'interface")
                           : U("Détacher le module : il flotte au-dessus de l'interface, placez-le où vous voulez"));
    detachBtn.repaint();
    // JUCE's DropShadower cannot be detached from its owner: make one while floating, drop it when docked
    if (f) {
        shadow = std::make_unique<juce::DropShadower>(juce::DropShadow(juce::Colours::black.withAlpha(0.75f), 18, { 0, 6 }));
        shadow->setOwner(this);
    } else {
        shadow.reset();
    }
    repaint();
}

void Module::setPowered(bool on) {
    if (powered == on) return;
    powered = on;
    for (auto* c : getChildren())
        if (c != power.get() && c != &detachBtn && c != &hideBtn) c->setAlpha(on ? 1.0f : 0.42f);
    repaint();
}

void Module::resized() {
    auto t = getLocalBounds().removeFromTop(titleH).reduced(8, 9);
    hideBtn.setBounds(t.removeFromRight(20));
    t.removeFromRight(2);
    detachBtn.setBounds(t.removeFromRight(20));
    if (power) {
        // narrow module: the switch alone, so the title keeps its room
        t.removeFromRight(8);
        const int titleW = juce::roundToInt(juce::GlyphArrangement::getStringWidth(font(14.0f, true), title)) + 4;
        const bool compact = t.getRight() - 70 < t.getX() + 26 + titleW + 10;
        power->button.setButtonText(compact ? juce::String() : powerText);
        power->setBounds(t.removeFromRight(compact ? 36 : 70));
    }
    if (layout) layout(body());
}

void Module::paint(juce::Graphics& g) {
    auto r = getLocalBounds().toFloat().reduced(0.5f);
    const float rad = 11.0f;
    juce::ColourGradient gr(juce::Colour(0xff383a3b), r.getX(), r.getY(), juce::Colour(0xff2c2d2e), r.getRight(), r.getBottom(), false);
    gr.addColour(0.09, juce::Colour(0xff292b2d));
    gr.addColour(0.60, juce::Colour(0xff222426));
    g.setGradientFill(gr);
    g.fillRoundedRectangle(r, rad);
    g.setTiledImageFill(brushedTexture(), 0, 0, 1.0f);
    g.fillRoundedRectangle(r, rad);
    // bevels
    g.setColour(colours::bevel.withAlpha(0.9f));
    g.drawLine(r.getX() + rad, r.getY() + 1.0f, r.getRight() - rad, r.getY() + 1.0f, 1.0f);
    g.setColour(juce::Colour(0xff141516));
    g.drawLine(r.getX() + rad, r.getBottom() - 1.0f, r.getRight() - rad, r.getBottom() - 1.0f, 1.0f);
    g.setColour(floating ? colours::accent.withAlpha(0.75f) : colours::border);
    g.drawRoundedRectangle(r, rad, floating ? 1.5f : 1.0f);

    // title bar: grip, amber accent bar, title, eyebrow
    const float ty = (float) titleH * 0.5f + 1.0f;
    g.setColour(colours::dim.withAlpha(0.55f));
    for (int k = 0; k < 3; ++k)
        for (int j = 0; j < 2; ++j) g.fillEllipse(12.0f + 4.0f * (float) j, ty - 5.0f + 4.0f * (float) k, 1.8f, 1.8f);
    juce::ColourGradient bar(juce::Colour(0xffffce78), 24, ty - 8, juce::Colour(0xffaf682e), 24, ty + 8, false);
    g.setColour(colours::accent.withAlpha(0.18f));
    g.fillRoundedRectangle(22.5f, ty - 9.5f, 6.0f, 19.0f, 3.0f);
    g.setGradientFill(bar);
    g.fillRoundedRectangle(24.0f, ty - 8.0f, 3.0f, 16.0f, 1.5f);
    g.setFont(font(14.0f, true));
    const int roomW = (power ? power->getX() : detachBtn.getX()) - 6 - 34;
    const int titleW = std::min(roomW, juce::roundToInt(juce::GlyphArrangement::getStringWidth(font(14.0f, true), title)) + 4);
    g.setColour(juce::Colours::black.withAlpha(0.7f));
    g.drawText(title, 35, 1, titleW, titleH, juce::Justification::centredLeft, true);
    g.setColour(powered ? colours::text : colours::muted);
    g.drawText(title, 34, 0, titleW, titleH, juce::Justification::centredLeft, true);
    // eyebrow, right-aligned before the title-bar controls
    int rightEdge = detachBtn.getX() - 8;
    if (power) rightEdge = power->getX() - 10;
    const int ebX = 34 + titleW + 12;
    if (eyebrow.isNotEmpty() && rightEdge - ebX > 40) {
        g.setColour(juce::Colour(0xffb4ad9e).withAlpha(0.85f));
        g.setFont(spaced(9.5f, 0.11f));
        g.drawText(eyebrow, ebX, 0, rightEdge - ebX, titleH, juce::Justification::centredRight, true);
    }
    // engraved line under the title bar
    g.setColour(juce::Colours::black.withAlpha(0.35f));
    g.drawLine(12.0f, (float) titleH - 1.0f, r.getRight() - 12.0f, (float) titleH - 1.0f, 1.0f);
    g.setColour(juce::Colours::white.withAlpha(0.045f));
    g.drawLine(12.0f, (float) titleH, r.getRight() - 12.0f, (float) titleH, 1.0f);

    // corner screws
    const float s = 3.3f, m = 7.0f;
    const float base = (float) id * 0.9f;
    drawScrew(g, { r.getX() + m, r.getBottom() - m }, s, base + 0.4f);
    drawScrew(g, { r.getRight() - m, r.getBottom() - m }, s, base + 1.7f);

    if (!powered) {
        g.setColour(colours::dim.withAlpha(0.7f));
        g.setFont(spaced(9.0f, 0.12f, true));
        g.drawText(U("SECTION COUPÉE"), getLocalBounds().removeFromBottom(18).withTrimmedRight(22), juce::Justification::centredRight);
    }
}

void Module::mouseMove(const juce::MouseEvent& e) {
    setMouseCursor(inTitle(e.getPosition()) ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}
// the press decides whether this is a drag: the module moves under the pointer, so the press point
// (given in the module's own coordinates) soon leaves the title bar
void Module::mouseDown(const juce::MouseEvent& e) {
    grabbed = false;
    if (!inTitle(e.getMouseDownPosition())) return;
    if (e.mods.isPopupMenu()) { if (onMenu) onMenu(*this); return; }
    grabbed = onTitleDrag != nullptr;
    if (grabbed) onTitleDrag(*this, e, 0);
}
void Module::mouseDrag(const juce::MouseEvent& e) {
    if (grabbed) onTitleDrag(*this, e, 1);
}
void Module::mouseUp(const juce::MouseEvent& e) {
    if (grabbed) { grabbed = false; onTitleDrag(*this, e, 2); }
}

void ModuleChip::paintButton(juce::Graphics& g, bool hi, bool down) {
    auto r = getLocalBounds().toFloat().reduced(0.5f);
    const float rad = r.getHeight() * 0.5f;
    juce::ColourGradient gr(shown ? juce::Colour(0xff3d3528) : juce::Colour(0xff25272a), r.getX(), r.getY(),
                            shown ? juce::Colour(0xff28241d) : juce::Colour(0xff1b1d1f), r.getX(), r.getBottom(), false);
    if (down) gr.multiplyOpacity(0.85f);
    g.setGradientFill(gr);
    g.fillRoundedRectangle(r, rad);
    g.setColour(shown ? (hi ? juce::Colour(0xffd7a75e) : juce::Colour(0xff8a6a3a)) : (hi ? juce::Colour(0xffa58b67) : colours::line));
    g.drawRoundedRectangle(r, rad, 1.0f);
    drawLed(g, { r.getX() + 10.0f, r.getCentreY() }, 3.0f, powered ? colours::teal : colours::red, shown || powered);
    g.setColour(shown ? juce::Colour(0xfff3d6a4) : colours::dim);
    g.setFont(font(11.5f, shown));
    g.drawText(getName(), r.withTrimmedLeft(17).withTrimmedRight(4), juce::Justification::centred, true);
}

void DropMarker::paint(juce::Graphics& g) {
    auto r = getLocalBounds().toFloat().reduced(2.0f);
    g.setColour(colours::accent.withAlpha(0.10f));
    g.fillRoundedRectangle(r, 11.0f);
    juce::Path p;
    p.addRoundedRectangle(r, 11.0f);
    juce::Path dashed;
    const float dashes[] = { 7.0f, 5.0f };
    juce::PathStrokeType(2.0f).createDashedStroke(dashed, p, dashes, 2);
    g.setColour(colours::accent.withAlpha(0.9f));
    g.fillPath(dashed);
    if (text.isNotEmpty()) {
        auto t = r.withSizeKeepingCentre(std::min(r.getWidth() - 20, 300.0f), 30.0f);
        g.setColour(juce::Colour(0xee1b1c1e));
        g.fillRoundedRectangle(t, 6.0f);
        g.setColour(colours::accent);
        g.setFont(font(13.0f, true));
        g.drawText(text, t, juce::Justification::centred, true);
    }
}

// ============================================================================ layout state
Content::Layout::Layout() {
    for (int i = 0; i < NumModules; ++i) order.push_back(i);
    for (int v = 0; v < koravox::kNumVoices; ++v) voiceOrder[(size_t) v] = v;
}

juce::String Content::Layout::toString() const {
    juce::StringArray o, h, f, v;
    for (int i : order) o.add(juce::String(i));
    for (int i = 0; i < NumModules; ++i) {
        if (hidden[(size_t) i]) h.add(juce::String(i));
        if (floating[(size_t) i]) f.add(juce::String(i) + "@" + juce::String(pos[(size_t) i].x) + "," + juce::String(pos[(size_t) i].y));
    }
    for (int x : voiceOrder) v.add(juce::String(x));
    return "kv1|order=" + o.joinIntoString(",") + "|hidden=" + h.joinIntoString(",") + "|float=" + f.joinIntoString(";")
         + "|voices=" + v.joinIntoString(",") + "|scale=" + juce::String(scale, 3);
}

Content::Layout Content::Layout::fromString(const juce::String& s) {
    Layout l;
    if (!s.startsWith("kv1|")) return l;
    juce::StringArray parts = juce::StringArray::fromTokens(s, "|", "");
    for (auto& part : parts) {
        const auto key = part.upToFirstOccurrenceOf("=", false, false);
        const auto val = part.fromFirstOccurrenceOf("=", false, false);
        if (key == "order") {
            std::vector<int> o;
            for (auto& t : juce::StringArray::fromTokens(val, ",", "")) {
                const int i = t.getIntValue();
                if (t.isNotEmpty() && i >= 0 && i < NumModules && std::find(o.begin(), o.end(), i) == o.end()) o.push_back(i);
            }
            for (int i = 0; i < NumModules; ++i) if (std::find(o.begin(), o.end(), i) == o.end()) o.push_back(i); // new modules
            l.order = o;
        } else if (key == "hidden") {
            for (auto& t : juce::StringArray::fromTokens(val, ",", ""))
                if (t.isNotEmpty() && t.getIntValue() >= 0 && t.getIntValue() < NumModules) l.hidden[(size_t) t.getIntValue()] = true;
        } else if (key == "float") {
            for (auto& t : juce::StringArray::fromTokens(val, ";", "")) {
                const int i = t.upToFirstOccurrenceOf("@", false, false).getIntValue();
                const auto xy = t.fromFirstOccurrenceOf("@", false, false);
                if (t.isEmpty() || i < 0 || i >= NumModules) continue;
                l.floating[(size_t) i] = true;
                l.pos[(size_t) i] = { xy.upToFirstOccurrenceOf(",", false, false).getIntValue(),
                                      xy.fromFirstOccurrenceOf(",", false, false).getIntValue() };
            }
        } else if (key == "voices") {
            auto t = juce::StringArray::fromTokens(val, ",", "");
            std::array<int, koravox::kNumVoices> vo {};
            std::array<bool, koravox::kNumVoices> seen {};
            bool ok = t.size() == koravox::kNumVoices;
            for (int k = 0; ok && k < koravox::kNumVoices; ++k) {
                const int x = t[k].getIntValue();
                if (x < 0 || x >= koravox::kNumVoices || seen[(size_t) x]) ok = false;
                else { vo[(size_t) k] = x; seen[(size_t) x] = true; }
            }
            if (ok) l.voiceOrder = vo;
        } else if (key == "scale") {
            l.scale = juce::jlimit(0.0f, 2.0f, val.getFloatValue());
        }
    }
    return l;
}

// ============================================================================ main content
Content::Content(KoraVoxProcessor& p)
    : proc(p),
      key(p.apvts, ids::key, U("Tonalité")), scale(p.apvts, ids::scale, "Gamme"), mode(p.apvts, ids::mode, "Mode d'harmonie"),
      chordRoot(p.apvts, ids::chordRoot, "Accord"), chordType(p.apvts, ids::chordType, "Type"),
      correction(p.apvts, ids::correction, "Autotune"), retune(p.apvts, ids::retune, "Vitesse"),
      tuneHuman(p.apvts, ids::tuneHuman, "Naturel"), flexTune(p.apvts, ids::flexTune, "Flex-Tune"),
      tuneVib(p.apvts, ids::tuneVib, "Vibrato"),
      leadPitch(p.apvts, ids::leadPitch, "Hauteur"), leadFormant(p.apvts, ids::leadFormant, "Formant"),
      leadLevel(p.apvts, ids::leadLevel, "Niveau"), leadMute(p.apvts, ids::leadMute, "Couper la voix lead", "chip"),
      dblLevel(p.apvts, ids::dblLevel, "Niveau"), dblWidth(p.apvts, ids::dblWidth, "Largeur"),
      dblTight(p.apvts, ids::dblTight, U("Serré")), dblDetune(p.apvts, ids::dblDetune, U("Désaccord")),
      harmLevel(p.apvts, ids::harmLevel, U("Niveau chœur")), glide(p.apvts, ids::glide, "Glisse"),
      snap(p.apvts, ids::snap, "Justesse"), humanize(p.apvts, ids::humanize, "Humain"), sibGate(p.apvts, ids::sibGate, "Anti-sss"),
      smoothAmt(p.apvts, ids::smoothAmt, "Lissage"), smoothFin(p.apvts, ids::smoothFin, "Finesse"),
      leveler(p.apvts, ids::leveler, "Niveleur"), velvet(p.apvts, ids::velvet, "Velours"),
      inGain(p.apvts, ids::inGain, U("Entrée")), hpf(p.apvts, ids::hpf, "Coupe-bas"),
      eqLow(p.apvts, ids::eqLow, "Graves"), eqMud(p.apvts, ids::eqMud, "Boue 320Hz"), eqPres(p.apvts, ids::eqPres, U("Présence")),
      eqAir(p.apvts, ids::eqAir, "Air"), deEss(p.apvts, ids::deEss, U("Dé-esseur")),
      compThr(p.apvts, ids::compThr, "Seuil"), compRatio(p.apvts, ids::compRatio, "Ratio"),
      compAtk(p.apvts, ids::compAtk, "Attaque"), compRel(p.apvts, ids::compRel, U("Relâche")), compGain(p.apvts, ids::compGain, "Gain"),
      echoMix(p.apvts, ids::echoMix, U("Écho")), echoFb(p.apvts, ids::echoFb, U("Répétitions")),
      echoDiv(p.apvts, ids::echoDiv, U("Tempo synchronisé")), echoPP(p.apvts, ids::echoPP, "Ping-pong", "chip"),
      revMix(p.apvts, ids::revMix, "Reverb", true), revSize(p.apvts, ids::revSize, "Taille", true),
      revDamp(p.apvts, ids::revDamp, "Amorti", true), revPre(p.apvts, ids::revPre, U("Pré-délai"), true),
      revWidth(p.apvts, ids::revWidth, "Largeur", true),
      output(p.apvts, ids::output, "Niveau", true), mix(p.apvts, ids::mix, "Mix", true), limiter(p.apvts, ids::limiter, "Limiteur", "chip") {

    for (auto* c : std::initializer_list<juce::Component*> {
             &presetBox, &prevBtn, &nextBtn, &saveBtn, &loadBtn, &updateBtn, &inMeter, &outMeter, &resetLayoutBtn, &barCaption })
        addAndMakeVisible(c);

    inMeter.caption = "IN"; outMeter.caption = "OUT";
    grMeter.kind = Meter::Reduction; grMeter.caption = "GR";
    outBar.caption = "OUT";

    noteCaption.setText(U("Note chantée · détection en direct"), juce::dontSendNotification);
    noteCaption.setFont(font(11.0f));
    noteCaption.setColour(juce::Label::textColourId, juce::Colour(0xffc0b8a9));
    noteDisplay.setFont(font(22.0f, true));
    noteDisplay.setColour(juce::Label::textColourId, colours::accent);
    noteDisplay.setJustificationType(juce::Justification::centredLeft);
    tunedCaption.setText(U("Note corrigée"), juce::dontSendNotification);
    tunedCaption.setFont(font(11.0f));
    tunedCaption.setColour(juce::Label::textColourId, juce::Colour(0xffc0b8a9));
    tunedDisplay.setFont(font(17.0f, true));
    tunedDisplay.setColour(juce::Label::textColourId, colours::teal);
    tunedDisplay.setJustificationType(juce::Justification::centredLeft);
    for (auto* l : { &noteCaption, &noteDisplay, &tunedCaption, &tunedDisplay, &keyStatus, &midiInfo, &smoothInfo })
        l->setInterceptsMouseClicks(false, false);

    keyDetectBtn.getProperties().set("primary", true);
    keyDetectBtn.setTooltip(U("Chantez quelques phrases (10 à 20 secondes), puis cliquez de nouveau "
                              "pour appliquer la tonalité trouvée."));
    keyDetectBtn.onClick = [this] { keyDetectClicked(); };
    keyStatus.setFont(font(12.0f, true));
    keyStatus.setColour(juce::Label::textColourId, colours::dim);
    keyStatus.setJustificationType(juce::Justification::centredRight);
    refreshKeyDetect();

    correction.slider.setTooltip(U("Quantité de correction de justesse (0 % = voix d'origine)."));
    retune.slider.setTooltip(U("Vitesse de correction : 0 ms = effet robot, 15-25 ms = moderne, 40-80 ms = naturel."));
    tuneHuman.slider.setTooltip(U("Naturel : ralentit la correction sur les notes tenues, garde les notes courtes justes."));
    flexTune.slider.setTooltip(U("Flex-Tune : ne corrige que lorsque vous approchez de la note ; "
                          "les glissés et ornements restent libres."));
    tuneVib.slider.setTooltip(U("Vibrato : 0 % = supprimé, 100 % = d'origine, 200 % = amplifié."));
    smoothAmt.slider.setTooltip(U("Lissage : repère les résonances dures de la voix (aigus agressifs, sifflements nasaux, "
                                  "pièce qui résonne) et les adoucit seulement quand elles apparaissent. "
                                  "Sans latence, sans artefact."));
    smoothFin.slider.setTooltip(U("Finesse : largeur des corrections du Lissage (bas = large et doux, haut = précis)."));
    leveler.slider.setTooltip(U("Niveleur : égalise doucement le niveau des phrases (les passages faibles remontent, "
                                "les forts redescendent), avant le compresseur. Les pauses et respirations ne sont pas remontées."));
    velvet.slider.setTooltip(U("Velours : chaleur douce de type lampe (harmonique paire) et aigus arrondis. "
                               "La même couleur à tous les niveaux de chant."));

    midiInfo.setFont(font(11.5f));
    midiInfo.setColour(juce::Label::textColourId, juce::Colour(0xff9aa5b4));
    midiInfo.setJustificationType(juce::Justification::topLeft);
    smoothInfo.setFont(font(11.0f));
    smoothInfo.setColour(juce::Label::textColourId, colours::dim);
    smoothInfo.setJustificationType(juce::Justification::centredLeft);
    smoothInfo.setText(U("Voix plus lisse, sans latence"), juce::dontSendNotification);

    presetBox.setTextWhenNothingSelected(U("Préréglages..."));
    presetBox.onChange = [this] { presetChosen(); };
    prevBtn.onClick = [this] { stepPreset(-1); };
    nextBtn.onClick = [this] { stepPreset(1); };
    prevBtn.setTooltip(U("Préréglage précédent"));
    nextBtn.setTooltip(U("Préréglage suivant"));
    for (auto* b : { &prevBtn, &nextBtn }) b->getProperties().set("fontSize", 19.0f);
    saveBtn.onClick = [this] { savePreset(); };
    loadBtn.onClick = [this] { loadPresetFile(); };
    rebuildPresetMenu();

    updateBtn.setClickingTogglesState(false);
    updateBtn.onClick = [this] { updateClicked(); };
    updateBtn.getProperties().set("fontSize", 12.0f);
    refreshUpdateButton();
    if (Updater::autoCheckEnabled()) updater->check(false);

    barCaption.setText("MODULES", juce::dontSendNotification);
    barCaption.setFont(spaced(10.0f, 0.12f, true));
    barCaption.setColour(juce::Label::textColourId, colours::muted);
    barCaption.setInterceptsMouseClicks(false, false);
    resetLayoutBtn.setButtonText(U("Disposition d'origine"));
    resetLayoutBtn.getProperties().set("fontSize", 11.5f);
    resetLayoutBtn.setTooltip(U("Ré-affiche tous les modules et les remet à leur place d'origine"));
    resetLayoutBtn.onClick = [this] {
        Layout l;
        l.scale = layout.scale;
        applyLayout(l, true);
        layoutChanged();
    };

    buildModules();
    addChildComponent(dropMarker);

    // the arrangement saved with the project, else the one the user chose last time
    juce::String saved = proc.uiLayout;
    if (saved.isEmpty()) saved = KoraVoxProcessor::defaultLayoutFile().loadFileAsString().trim();
    layout = Layout::fromString(saved);
    savedLayout = saved;
    knownLayoutSerial = proc.uiLayoutSerial;
    relayout(false);

    startTimerHz(30);
}

Content::~Content() { stopTimer(); }

void Content::buildModules() {
    struct Def { int id; const char* title; const char* chip; const char* eyebrow; int w, h; const char* power; const char* powerText; };
    const Def defs[] = {
        { Music,  "Tonalité & harmonie",       "Tonalité", "ANALYSE",            340, 244, nullptr,       nullptr },
        { Lead,   "Voix lead · autotune",      "Lead",     "AUTOTUNE & VOIX",    530, 206, ids::leadOn,   "Actif" },
        { Double, "Doublage stéréo",           "Doublage", "L · R",              300, 206, ids::dblOn,    "Actif" },
        { Choir,  "Chœur harmonique",          "Chœur",    "6 VOIX",             282, 300, ids::harmOn,   "Actif" },
        { Voices, "Réglage des voix",          "Voix 1-6", "GLISSEZ UNE CARTE POUR LA DÉPLACER", 980, 300, ids::harmOn, "Actif" },
        { Smooth, "Lissage de la voix",        "Lissage",  "NOUVEAU",            300, 244, ids::smoothOn, "Actif" },
        { Eq,     "Égaliseur & dé-esseur",     "EQ",       "ENTRÉE",             290, 244, ids::eqOn,     "Actif" },
        { Comp,   "Compresseur",               "Comp",     "",                   240, 244, ids::compOn,   "Actif" },
        { Space,  "Espace · écho & reverb",    "Espace",   "TEMPS",              310, 244, ids::spaceOn,  "Actif" },
        { Out,    "Sortie",                    "Sortie",   "",                   140, 244, nullptr,       nullptr },
    };
    for (auto& d : defs) {
        auto m = std::make_unique<Module>(d.id, U(d.title), U(d.eyebrow), juce::Point<int>(d.w, d.h));
        if (d.power) m->setPower(std::make_unique<Toggle>(proc.apvts, d.power, U(d.powerText), "power"));
        powerIds[(size_t) d.id] = d.power;
        m->onTitleDrag = [this](Module& mm, const juce::MouseEvent& e, int ph) { moduleDrag(mm, e, ph); };
        m->onDetach = [this](Module& mm) {
            const int i = mm.id;
            layout.floating[(size_t) i] = !layout.floating[(size_t) i];
            if (layout.floating[(size_t) i]) layout.pos[(size_t) i] = mm.getPosition() + juce::Point<int>(14, 14);
            relayout(true);
            layoutChanged();
        };
        m->onHide = [this](Module& mm) { layout.hidden[(size_t) mm.id] = true; relayout(true); layoutChanged(); };
        m->onMenu = [this](Module& mm) { showModuleMenu(mm); };
        addAndMakeVisible(*m);

        auto chip = std::make_unique<ModuleChip>(U(d.chip));
        chip->setTooltip(U("Afficher / masquer « ") + U(d.title) + U(" » (un module masqué continue de fonctionner ; "
                                                                        "LED : section allumée ou coupée)"));
        const int id = d.id;
        chip->onClick = [this, id] {
            layout.hidden[(size_t) id] = !layout.hidden[(size_t) id];
            relayout(true);
            layoutChanged();
        };
        addAndMakeVisible(*chip);
        chips.push_back(std::move(chip));
        modules[(size_t) d.id] = std::move(m);
    }

    auto addTo = [](Module& m, std::initializer_list<juce::Component*> cs) { for (auto* c : cs) m.addAndMakeVisible(c); };
    // spreads items evenly over a row, each `w` wide
    auto row = [](juce::Rectangle<int> r, std::initializer_list<juce::Component*> items, int w) {
        const int n = (int) items.size();
        const float slot = (float) r.getWidth() / (float) n;
        int k = 0;
        for (auto* c : items) {
            const int cx = r.getX() + juce::roundToInt(slot * ((float) k + 0.5f));
            c->setBounds(cx - w / 2, r.getY(), w, r.getHeight());
            ++k;
        }
    };

    // ---- Tonalité & harmonie
    {
        auto& m = *modules[Music];
        addTo(m, { &key, &scale, &mode, &chordRoot, &chordType, &noteCaption, &noteDisplay, &keyDetectBtn, &keyStatus });
        m.layout = [this](juce::Rectangle<int> b) {
            const int col = (b.getWidth() - 12) / 2;
            auto r1 = b.removeFromTop(46);
            key.setBounds(r1.removeFromLeft(col)); r1.removeFromLeft(12); scale.setBounds(r1);
            b.removeFromTop(6);
            auto r2 = b.removeFromTop(46);
            mode.setBounds(r2.removeFromLeft(col)); r2.removeFromLeft(12);
            chordRoot.setBounds(r2.removeFromLeft((r2.getWidth() - 6) / 2)); r2.removeFromLeft(6); chordType.setBounds(r2);
            auto bottom = b.removeFromBottom(54);
            auto right = bottom.removeFromRight(150);
            keyDetectBtn.setBounds(right.removeFromTop(32));
            keyStatus.setBounds(right.withTrimmedTop(2).expanded(40, 0).withX(right.getRight() - 190).withWidth(190));
            noteCaption.setBounds(bottom.removeFromTop(16));
            noteDisplay.setBounds(bottom.removeFromTop(32).withTrimmedRight(4));
        };
    }
    // ---- Voix lead
    {
        auto& m = *modules[Lead];
        addTo(m, { &correction, &retune, &tuneHuman, &flexTune, &tuneVib, &leadPitch, &leadFormant, &leadLevel,
                   &leadMute, &tunedCaption, &tunedDisplay });
        m.layout = [this, row](juce::Rectangle<int> b) {
            auto knobs = b.removeFromTop(92);
            row(knobs, { &correction, &retune, &tuneHuman, &flexTune, &tuneVib, &leadPitch, &leadFormant, &leadLevel }, 64);
            auto bottom = b.removeFromBottom(40);
            leadMute.setBounds(bottom.removeFromRight(178).withSizeKeepingCentre(178, 28));
            tunedCaption.setBounds(bottom.removeFromTop(15));
            tunedDisplay.setBounds(bottom);
        };
    }
    // ---- Doublage
    {
        auto& m = *modules[Double];
        addTo(m, { &dblLevel, &dblWidth, &dblTight, &dblDetune });
        dblWidth.slider.setTooltip(U("Écart gauche / droite des deux doublures"));
        m.layout = [this, row](juce::Rectangle<int> b) {
            row(b.withHeight(92).withY(b.getY() + std::max(0, (b.getHeight() - 92) / 2 - 18)), { &dblLevel, &dblWidth, &dblTight, &dblDetune }, 66);
        };
    }
    // ---- Chœur
    {
        auto& m = *modules[Choir];
        addTo(m, { &harmLevel, &glide, &snap, &humanize, &sibGate, &midiInfo });
        m.layout = [this, row](juce::Rectangle<int> b) {
            auto r1 = b.removeFromTop(90);
            row(r1, { &harmLevel, &glide, &snap }, 72);
            b.removeFromTop(6);
            auto r2 = b.removeFromTop(90);
            row(r2.withTrimmedRight(r2.getWidth() / 3), { &humanize, &sibGate }, 72);
            midiInfo.setBounds(b.withTrimmedTop(4));
        };
    }
    // ---- Réglage des voix
    {
        auto& m = *modules[Voices];
        for (int i = 0; i < koravox::kNumVoices; ++i) {
            strips.push_back(std::make_unique<VoiceStrip>(proc, i));
            strips.back()->onDrag = [this](VoiceStrip& s, const juce::MouseEvent& e, int ph) { voiceDrag(s, e, ph); };
            m.addAndMakeVisible(*strips.back());
        }
        m.layout = [this](juce::Rectangle<int> b) { voiceArea = b; layoutVoiceCards(b, false); };
    }
    // ---- Lissage de la voix
    {
        auto& m = *modules[Smooth];
        addTo(m, { &smoothAmt, &smoothFin, &leveler, &velvet, &smoothDisplay });
        m.layout = [this](juce::Rectangle<int> b) {
            auto left = b.removeFromLeft(136);
            b.removeFromLeft(8);
            auto r1 = left.removeFromTop(90), r2 = left.withTrimmedTop(6).withHeight(90);
            smoothAmt.setBounds(r1.removeFromLeft(68)); smoothFin.setBounds(r1);
            leveler.setBounds(r2.removeFromLeft(68)); velvet.setBounds(r2);
            smoothDisplay.setBounds(b.withHeight(std::min(b.getHeight(), 184)));
        };
    }
    // ---- Égaliseur
    {
        auto& m = *modules[Eq];
        addTo(m, { &inGain, &hpf, &eqLow, &eqMud, &eqPres, &eqAir, &deEss });
        m.layout = [this, row](juce::Rectangle<int> b) {
            row(b.removeFromTop(90), { &inGain, &hpf, &eqLow, &eqMud }, 66);
            b.removeFromTop(6);
            row(b.removeFromTop(90), { &eqPres, &eqAir, &deEss }, 66);
        };
    }
    // ---- Compresseur
    {
        auto& m = *modules[Comp];
        addTo(m, { &compThr, &compRatio, &compAtk, &compRel, &compGain, &grMeter });
        m.layout = [this, row](juce::Rectangle<int> b) {
            grMeter.setBounds(b.removeFromRight(22).withTrimmedTop(96).withTrimmedBottom(4));
            row(b.removeFromTop(90), { &compThr, &compRatio, &compAtk }, 66);
            b.removeFromTop(6);
            row(b.removeFromTop(90), { &compRel, &compGain }, 66);
        };
    }
    // ---- Espace
    {
        auto& m = *modules[Space];
        addTo(m, { &echoMix, &echoFb, &echoDiv, &echoPP, &revMix, &revSize, &revDamp, &revPre, &revWidth });
        m.layout = [this, row](juce::Rectangle<int> b) {
            auto top = b.removeFromTop(90);
            auto knobs = top.removeFromLeft(top.getWidth() / 2);
            row(knobs, { &echoMix, &echoFb }, 66);
            top.removeFromLeft(6);
            echoDiv.setBounds(top.removeFromTop(48));
            echoPP.setBounds(top.removeFromTop(30).withTrimmedTop(4));
            b.removeFromTop(8);
            row(b.removeFromTop(76), { &revMix, &revSize, &revDamp, &revPre, &revWidth }, 56);
        };
    }
    // ---- Sortie
    {
        auto& m = *modules[Out];
        addTo(m, { &output, &mix, &outBar, &limiter });
        m.layout = [this, row](juce::Rectangle<int> b) {
            row(b.removeFromTop(76), { &output, &mix }, 54);
            b.removeFromTop(12);
            outBar.setBounds(b.removeFromTop(16));
            b.removeFromTop(12);
            limiter.setBounds(b.removeFromTop(30));
        };
    }
    echoPP.button.setButtonText(U("Ping-pong"));
    limiter.button.setButtonText(U("Limiteur"));
    // a module already at its final size gets no resized() call: lay its controls out now
    for (auto& m : modules) m->resized();
}

void Content::layoutVoiceCards(juce::Rectangle<int> area, bool animate) {
    if (area.isEmpty()) return;
    const int n = koravox::kNumVoices, g = 8;
    const int w = (area.getWidth() - g * (n - 1)) / n;
    for (int slot = 0; slot < n; ++slot) {
        auto* s = strips[(size_t) layout.voiceOrder[(size_t) slot]].get();
        const juce::Rectangle<int> r(area.getX() + slot * (w + g), area.getY(), w, std::min(area.getHeight(), 244));
        if (animate) juce::Desktop::getInstance().getAnimator().animateComponent(s, r, 1.0f, 160, false, 1.0, 1.0);
        else s->setBounds(r);
    }
}

juce::Rectangle<int> Content::moduleArea() const {
    return getLocalBounds().withTrimmedTop(headerH + barH + gap / 2).withTrimmedBottom(footerH + gap / 2).reduced(gap / 2, 0);
}

Module* Content::dockedModuleAt(juce::Point<int> p, const Module* except) const {
    for (auto& m : modules)
        if (m.get() != except && m->isVisible() && !m->isFloating() && m->getBounds().contains(p)) return m.get();
    return nullptr;
}

// Places the docked modules in rows (in the chosen order, each row filled before the next one
// starts), then the floating ones; the content (and the plugin window) takes the size it needs.
void Content::relayout(bool animate) {
    struct Row { std::vector<int> ids; int natW = 0, h = 0; };
    std::vector<Row> rows;
    Row cur;
    for (int id : layout.order) {
        if (layout.hidden[(size_t) id] || layout.floating[(size_t) id]) continue;
        const auto nat = modules[(size_t) id]->natural;
        const int need = cur.ids.empty() ? nat.x : cur.natW + gap + nat.x;
        if (!cur.ids.empty() && need > maxInnerW) { rows.push_back(cur); cur = {}; }
        cur.natW = cur.ids.empty() ? nat.x : cur.natW + gap + nat.x;
        cur.ids.push_back(id);
        cur.h = std::max(cur.h, nat.y);
    }
    if (!cur.ids.empty()) rows.push_back(cur);

    int innerW = 0;
    for (auto& r : rows) innerW = std::max(innerW, r.natW);
    int W = std::max(minW, innerW + 2 * gap);
    for (int i = 0; i < NumModules; ++i)
        if (layout.floating[(size_t) i] && !layout.hidden[(size_t) i]) W = std::max(W, modules[(size_t) i]->natural.x + 2 * gap);

    std::array<juce::Rectangle<int>, NumModules> rects {};
    int y = headerH + barH + gap;
    for (auto& r : rows) {
        const int avail = W - 2 * gap - gap * ((int) r.ids.size() - 1);
        int natSum = 0;
        for (int id : r.ids) natSum += modules[(size_t) id]->natural.x;
        // stretch to fill the row, but never more than 45 % wider than natural: then centre the row
        std::vector<int> widths;
        int used = 0;
        for (int id : r.ids) {
            const int nw = modules[(size_t) id]->natural.x;
            const int w = std::min(juce::roundToInt((float) nw * (float) avail / (float) natSum), juce::roundToInt((float) nw * 1.45f));
            widths.push_back(w);
            used += w;
        }
        if (used < avail && used >= avail - (int) r.ids.size()) { widths.back() += avail - used; used = avail; } // rounding
        int x = gap + (avail - used) / 2;
        for (size_t k = 0; k < r.ids.size(); ++k) {
            rects[(size_t) r.ids[k]] = { x, y, widths[k], r.h };
            x += widths[k] + gap;
        }
        y += r.h + gap;
    }
    if (rows.empty()) y += 110;                       // room for the "everything is hidden" message
    dockedBottom = y - gap;
    int H = y + footerH;
    const int top = headerH + barH + gap;
    for (int i = 0; i < NumModules; ++i) {
        if (!layout.floating[(size_t) i] || layout.hidden[(size_t) i]) continue;
        const auto nat = modules[(size_t) i]->natural;
        auto& p = layout.pos[(size_t) i];
        p.x = juce::jlimit(gap, W - gap - nat.x, p.x);
        p.y = std::max(top, p.y);
        rects[(size_t) i] = { p.x, p.y, nat.x, nat.y };
        H = std::max(H, p.y + nat.y + gap + footerH);
    }

    const bool resizedNeeded = getWidth() != W || getHeight() != H;
    if (resizedNeeded) {
        setSize(W, H);                                // calls resized(): header, bar, footer
        if (onSizeChanged) onSizeChanged();
    }
    for (int i = 0; i < NumModules; ++i) {
        auto& m = *modules[(size_t) i];
        const bool show = !layout.hidden[(size_t) i];
        m.setFloating(show && layout.floating[(size_t) i]);
        if (!show) { m.setVisible(false); continue; }
        const bool wasVisible = m.isVisible();
        m.setVisible(true);
        if (animate && wasVisible && m.getBounds() != rects[(size_t) i])
            juce::Desktop::getInstance().getAnimator().animateComponent(&m, rects[(size_t) i], 1.0f, 200, false, 1.0, 1.0);
        else
            m.setBounds(rects[(size_t) i]);
    }
    for (int i = 0; i < NumModules; ++i)
        if (layout.floating[(size_t) i] && !layout.hidden[(size_t) i]) modules[(size_t) i]->toFront(false);
    for (int i = 0; i < NumModules; ++i) {
        chips[(size_t) i]->shown = !layout.hidden[(size_t) i];
        chips[(size_t) i]->repaint();
    }
    layoutVoiceCards(voiceArea, false);
    repaint();
}

void Content::applyLayout(const Layout& l, bool animate) {
    layout = l;
    relayout(animate);
}

void Content::setScaleMemory(float s) {
    if (std::abs(s - layout.scale) < 0.001f) return;
    layout.scale = s;
    layoutChanged();
}

void Content::layoutChanged() {
    proc.uiLayout = layout.toString();
    layoutDirtyTicks = 20;                            // written as the default a moment later
}

void Content::moduleDrag(Module& m, const juce::MouseEvent& e, int phase) {
    const auto p = e.getEventRelativeTo(this).getPosition();
    if (phase == 0) {
        dragOffset = p - m.getPosition();
        dragging = false;
        dropTarget = nullptr;
        dropAtEnd = false;
        return;
    }
    if (phase == 1) {
        if (!dragging) {
            if (e.getDistanceFromDragStart() < 5) return;
            dragging = true;
            juce::Desktop::getInstance().getAnimator().cancelAnimation(&m, false);
        }
        auto r = m.getBounds().withPosition(p - dragOffset);
        r = r.constrainedWithin(m.isFloating() ? moduleArea() : getLocalBounds());
        m.setBounds(r);
        if (!m.isFloating()) {
            dropTarget = dockedModuleAt(p, &m);
            dropAtEnd = dropTarget == nullptr && p.y > dockedBottom - 4;
            if (dropTarget != nullptr) {
                dropMarker.text = U("Échanger avec « ") + dropTarget->title + U(" »");
                dropMarker.setBounds(dropTarget->getBounds());
            } else if (dropAtEnd) {
                dropMarker.text = U("Placer à la fin");
                dropMarker.setBounds(gap, std::max(dockedBottom - 50, headerH + barH), getWidth() - 2 * gap, 50);
            }
            dropMarker.setVisible(dropTarget != nullptr || dropAtEnd);
            dropMarker.toFront(false);
        }
        m.toFront(false);
        return;
    }
    // phase 2: drop
    if (!dragging) return;
    dragging = false;
    dropMarker.setVisible(false);
    if (m.isFloating()) {
        layout.pos[(size_t) m.id] = m.getPosition();
        layoutChanged();
        return;
    }
    auto& o = layout.order;
    const auto a = std::find(o.begin(), o.end(), m.id);
    if (dropTarget != nullptr) {
        const auto b = std::find(o.begin(), o.end(), dropTarget->id);
        if (a != o.end() && b != o.end()) std::iter_swap(a, b);
    } else if (dropAtEnd && a != o.end()) {
        const int id = m.id;
        o.erase(a);
        o.push_back(id);
    }
    dropTarget = nullptr;
    dropAtEnd = false;
    relayout(true);
    layoutChanged();
}

void Content::voiceDrag(VoiceStrip& s, const juce::MouseEvent& e, int phase) {
    auto* vm = modules[Voices].get();
    const auto p = e.getEventRelativeTo(vm).getPosition();
    auto clearDrop = [this] {
        if (voiceDropTarget != nullptr) { voiceDropTarget->getProperties().set("drop", false); voiceDropTarget->repaint(); }
        voiceDropTarget = nullptr;
    };
    if (phase == 0) { dragOffset = p - s.getPosition(); dragging = false; clearDrop(); return; }
    if (phase == 1) {
        if (!dragging) {
            if (e.getDistanceFromDragStart() < 5) return;
            dragging = true;
            s.toFront(false);
        }
        s.setBounds(s.getBounds().withPosition(p - dragOffset).constrainedWithin(vm->getLocalBounds().reduced(4)));
        VoiceStrip* t = nullptr;
        for (auto& o : strips)
            if (o.get() != &s && o->getBounds().contains(p)) t = o.get();
        if (t != voiceDropTarget) {
            clearDrop();
            voiceDropTarget = t;
            if (t != nullptr) { t->getProperties().set("drop", true); t->repaint(); }
        }
        return;
    }
    if (!dragging) return;
    dragging = false;
    if (voiceDropTarget != nullptr) {
        auto& vo = layout.voiceOrder;
        const auto a = std::find(vo.begin(), vo.end(), s.index());
        const auto b = std::find(vo.begin(), vo.end(), voiceDropTarget->index());
        if (a != vo.end() && b != vo.end()) std::iter_swap(a, b);
        layoutChanged();
    }
    clearDrop();
    layoutVoiceCards(voiceArea, true);
}

void Content::showModuleMenu(Module& m) {
    juce::PopupMenu menu;
    menu.addSectionHeader(m.title);
    menu.addItem(1, m.isFloating() ? U("Rattacher le module") : U("Détacher le module (flottant)"));
    menu.addItem(2, U("Masquer le module"));
    if (auto* pid = powerIds[(size_t) m.id]) {
        const bool on = proc.apvts.getRawParameterValue(pid)->load() > 0.5f;
        menu.addItem(3, on ? U("Couper la section (muet)") : U("Allumer la section"));
    }
    menu.addSeparator();
    menu.addItem(4, U("Afficher tous les modules"));
    menu.addItem(5, U("Disposition d'origine"));
    const int id = m.id;
    juce::Component::SafePointer<Content> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&m).withMousePosition(), [safe, id](int r) {
        auto* self = safe.getComponent();
        if (self == nullptr || r == 0) return;
        auto& mm = *self->modules[(size_t) id];
        if (r == 1) { if (mm.onDetach) mm.onDetach(mm); }
        else if (r == 2) { if (mm.onHide) mm.onHide(mm); }
        else if (r == 3) {
            if (auto* p = self->proc.apvts.getParameter(self->powerIds[(size_t) id]))
                p->setValueNotifyingHost(p->getValue() > 0.5f ? 0.0f : 1.0f);
        } else if (r == 4) {
            self->layout.hidden.fill(false);
            self->relayout(true);
            self->layoutChanged();
        } else if (r == 5) {
            Layout l;
            l.scale = self->layout.scale;
            self->applyLayout(l, true);
            self->layoutChanged();
        }
    });
}

// ============================================================================ presets
void Content::rebuildPresetMenu() {
    presetBox.clear(juce::dontSendNotification);
    auto& list = factoryPresets();
    juce::String lastCat;
    for (size_t i = 0; i < list.size(); ++i) {
        juce::String cat = juce::String::fromUTF8(list[i].category);
        if (cat != lastCat) { presetBox.addSectionHeading(cat); lastCat = cat; }
        presetBox.addItem(juce::String::fromUTF8(list[i].name), (int) i + 1);
    }
    userPresets.clear();
    for (auto& f : KoraVoxProcessor::userPresetFolder().findChildFiles(juce::File::findFiles, false, "*.kvpreset"))
        userPresets.add(f);
    if (!userPresets.isEmpty()) {
        presetBox.addSectionHeading("Mes presets");
        for (int k = 0; k < userPresets.size(); ++k) presetBox.addItem(userPresets[k].getFileNameWithoutExtension(), 1000 + k);
    }
    // show current name
    bool found = false;
    for (int i = 0; i < presetBox.getNumItems(); ++i)
        if (presetBox.getItemText(i) == proc.currentPresetName) { presetBox.setSelectedItemIndex(i, juce::dontSendNotification); found = true; break; }
    if (!found) presetBox.setText(proc.currentPresetName, juce::dontSendNotification);
}

void Content::presetChosen() {
    int id = presetBox.getSelectedId();
    if (id <= 0) return;
    if (id < 1000) proc.setCurrentProgram(id - 1);
    else if (id - 1000 < userPresets.size()) proc.loadUserPreset(userPresets[id - 1000]);
}

void Content::stepPreset(int delta) {
    int n = (int) factoryPresets().size();
    int cur = presetBox.getSelectedId();
    int idx = (cur > 0 && cur < 1000) ? cur - 1 : proc.getCurrentProgram();
    idx = (idx + delta + n) % n;
    presetBox.setSelectedId(idx + 1, juce::sendNotificationSync);
}

void Content::savePreset() {
    chooser = std::make_unique<juce::FileChooser>(U("Enregistrer le preset KoraVox"),
        KoraVoxProcessor::userPresetFolder().getChildFile("Mon preset.kvpreset"), "*.kvpreset");
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles |
                             juce::FileBrowserComponent::warnAboutOverwriting,
        [this](const juce::FileChooser& fc) {
            auto f = fc.getResult();
            if (f == juce::File()) return;
            f = f.withFileExtension("kvpreset");
            proc.saveUserPreset(f, f.getFileNameWithoutExtension());
            rebuildPresetMenu();
        });
}

void Content::loadPresetFile() {
    chooser = std::make_unique<juce::FileChooser>(U("Ouvrir un preset KoraVox"), KoraVoxProcessor::userPresetFolder(), "*.kvpreset");
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this](const juce::FileChooser& fc) {
            auto f = fc.getResult();
            if (f.existsAsFile() && proc.loadUserPreset(f)) rebuildPresetMenu();
        });
}

// ============================================================================ updates
void Content::refreshUpdateButton() {
    auto i = updater->getInfo();
    juce::String text, tip;
    bool highlight = false;
    switch (i.state) {
        case Updater::State::Checking:   text = U("Vérification..."); break;
        case Updater::State::Available:  text = U("Mise à jour v") + i.latestVersion; highlight = true;
                                         tip = U("Une nouvelle version de KoraVox est disponible. Cliquez pour l'installer."); break;
        case Updater::State::Downloading: text = U("Téléchargement ") + juce::String(juce::roundToInt(i.progress * 100)) + " %"; highlight = true; break;
        case Updater::State::Downloaded: text = U("Installer v") + i.latestVersion; highlight = true;
                                         tip = U("Relancer l'installeur téléchargé"); break;
        case Updater::State::UpToDate:   text = U("À jour  v") + Updater::currentVersion(); tip = U("KoraVox est à jour. Cliquez pour les options de mise à jour."); break;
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
        // a new version was found when the plugin was opened: tell the user once per session
        updateClicked();
    } else if (i.state == Updater::State::Downloaded && previous == Updater::State::Downloading) {
        juce::AlertWindow::showAsync(juce::MessageBoxOptions()
            .withIconType(juce::MessageBoxIconType::NoIcon)
            .withTitle(U("Installation de KoraVox v") + i.latestVersion)
            .withMessage(U("L'installeur de la nouvelle version vient de s'ouvrir.\n\n"
                           "Enregistrez votre projet Cubase avant de continuer : l'installeur vous proposera de fermer Cubase "
                           "pour remplacer le plugin. Rouvrez ensuite Cubase et votre projet : tous vos réglages sont conservés."))
            .withButton("OK"), nullptr);
    } else if (i.state == Updater::State::Failed && previous == Updater::State::Downloading) {
        juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::WarningIcon)
            .withTitle(U("Mise à jour")).withMessage(i.error + U("\n\nVous pouvez télécharger l'installeur sur la page GitHub de KoraVox."))
            .withButton("OK"), nullptr);
    }
}

void Content::updateClicked() {
    auto i = updater->getInfo();
    if (i.state == Updater::State::Downloading || i.state == Updater::State::Checking) return;
    // The dialog and menu can outlive this window (the user may close the plugin while they are
    // open), so callbacks only touch the shared updater, never `this`.
    juce::SharedResourcePointer<Updater> up;
    if (i.state == Updater::State::Available || i.state == Updater::State::Downloaded) {
        juce::String notes = i.notes.isNotEmpty() ? i.notes.substring(0, 1200) : juce::String();
        juce::AlertWindow::showAsync(juce::MessageBoxOptions()
            .withIconType(juce::MessageBoxIconType::NoIcon)
            .withTitle(U("KoraVox v") + i.latestVersion + U(" est disponible"))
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
    m.addSectionHeader(U("KoraVox v") + Updater::currentVersion());
    m.addItem(1, U("Vérifier les mises à jour maintenant"));
    m.addItem(2, U("Vérifier automatiquement à l'ouverture"), true, Updater::autoCheckEnabled());
    m.addItem(3, U("Page des versions (GitHub)"));
    if (i.state == Updater::State::Failed) m.addItem(4, i.error, false, false);
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&updateBtn), [up](int r) {
        if (r == 1) up->check(true);
        else if (r == 2) Updater::setAutoCheckEnabled(!Updater::autoCheckEnabled());
        else if (r == 3) up->openReleasePage();
    });
}

// ============================================================================ live updates
void Content::timerCallback() {
    refreshUpdateButton();
    auto& e = proc.engine;
    inMeter.setLevel(e.meterIn.load());
    outMeter.setLevel(e.meterOut.load());
    outBar.setLevel(e.meterOut.load());
    grMeter.setLevel(e.meterGr.load());
    const bool sig = e.meterIn.load() > -55.0f;
    if (sig != signal) { signal = sig; repaint(getWidth() - 360, 0, 360, headerH); }

    float m = e.detectedMidi.load();
    if (m > 0) {
        float dev = (m - std::round(m)) * 100.0f;
        noteDisplay.setText(noteLabel(m) + "   " + (dev >= 0 ? "+" : "") + juce::String(juce::roundToInt(dev)) + " ct",
                            juce::dontSendNotification);
    } else if (noteDisplay.getText().isEmpty()) {
        noteDisplay.setText(U("—"), juce::dontSendNotification);
    }

    const float cm = e.correctedMidi.load();
    if (cm > 0) {
        const float dev = (cm - std::round(cm)) * 100.0f;
        tunedDisplay.setText(noteShort(cm) + "   " + (dev >= 0 ? "+" : "") + juce::String(juce::roundToInt(dev)) + " ct",
                             juce::dontSendNotification);
    } else if (tunedDisplay.getText().isEmpty()) {
        tunedDisplay.setText(U("—"), juce::dontSendNotification);
    }
    refreshKeyDetect();

    int md = (int) std::lround(proc.apvts.getRawParameterValue(ids::mode)->load());
    for (int i = 0; i < (int) strips.size(); ++i) strips[(size_t) i]->refresh(md, e.voiceTargets[i].load());
    float chordAlpha = md == 1 ? 1.0f : 0.4f;
    chordRoot.setAlpha(chordAlpha); chordType.setAlpha(chordAlpha);
    juce::String info;
    if (md == 3) info = U("Mode MIDI : jouez des notes sur la piste MIDI routée vers KoraVox. Notes tenues : ") + juce::String(proc.heldNoteCount.load());
    else if (md == 2) info = U("Intervalle fixe en demi-tons (dt).");
    else if (md == 1) info = U("Les voix suivent les notes de l'accord choisi.");
    else info = U("Le chœur suit la gamme et la tonalité du lead.");
    if (midiInfo.getText() != info) midiInfo.setText(info, juce::dontSendNotification);

    // section switches: dim switched-off modules, LED in the chips
    for (int i = 0; i < NumModules; ++i) {
        bool on = true;
        if (auto* pid = powerIds[(size_t) i]) on = proc.apvts.getRawParameterValue(pid)->load() > 0.5f;
        modules[(size_t) i]->setPowered(on);
        if (chips[(size_t) i]->powered != on) { chips[(size_t) i]->powered = on; chips[(size_t) i]->repaint(); }
    }

    // Lissage display
    const bool smoothActive = proc.apvts.getRawParameterValue(ids::smoothOn)->load() > 0.5f;
    bool changed = smoothDisplay.active != smoothActive;
    smoothDisplay.active = smoothActive;
    for (int k = 0; k < (int) smoothDisplay.cuts.size(); ++k) {
        const float v = e.meterBands[(size_t) k].load();
        float& shown = smoothDisplay.cuts[(size_t) k];
        const float nv = v < shown ? v : shown + std::min(0.6f, v - shown);      // fast down, gentle back
        if (std::abs(nv - shown) > 0.02f) { shown = nv; changed = true; }
    }
    const float lv = e.meterLeveler.load();
    if (std::abs(lv - smoothDisplay.levelerDb) > 0.05f) { smoothDisplay.levelerDb = lv; changed = true; }
    if (changed && smoothDisplay.isShowing()) smoothDisplay.repaint();

    if (presetBox.getText() != proc.currentPresetName && !presetBox.isPopupActive()) rebuildPresetMenu();

    // a project was restored by the host: take its arrangement
    if (proc.uiLayoutSerial != knownLayoutSerial) {
        knownLayoutSerial = proc.uiLayoutSerial;
        if (proc.uiLayout.isNotEmpty() && proc.uiLayout != layout.toString()) {
            applyLayout(Layout::fromString(proc.uiLayout), false);
        }
    }
    // remember the arrangement as the default for new instances
    if (layoutDirtyTicks > 0 && --layoutDirtyTicks == 0) {
        const auto s = layout.toString();
        if (s != savedLayout) {
            auto f = KoraVoxProcessor::defaultLayoutFile();
            f.getParentDirectory().createDirectory();
            if (f.replaceWithText(s)) savedLayout = s;
        }
    }
    // footer: sample rate, channels, latency
    if (++footerTick >= 30) {
        footerTick = 0;
        const double sr = proc.getSampleRate();
        const int ch = proc.getTotalNumOutputChannels();
        juce::String t = (sr > 0 ? juce::String(sr / 1000.0, sr == 44100.0 ? 1 : 0) + " kHz" : juce::String(U("— kHz")))
                         + "     " + (ch >= 2 ? U("Stéréo") : U("Mono")) + "     Latence "
                         + juce::String(sr > 0 ? 1000.0 * proc.getLatencySamples() / sr : 0.0, 1) + " ms";
        if (t != footerText) { footerText = t; repaint(0, getHeight() - footerH, getWidth(), footerH); }
    }
}

static juce::String keyName(int key, bool minor) {
    return juce::String(koravox::noteNameFr(key)) + (minor ? " mineur" : " majeur");
}

void Content::keyDetectClicked() {
    auto& e = proc.engine;
    if (!e.isDetectingKey()) {
        keyResult.clear();
        e.startKeyDetection();
    } else {
        const auto k = e.getKeyEstimate();
        e.stopKeyDetection();
        if (k.key < 0) {
            keyResult = U("Pas assez de chant entendu");
        } else {
            if (auto* kp = proc.apvts.getParameter(ids::key)) kp->setValueNotifyingHost(kp->convertTo0to1((float) k.key));
            if (auto* sp = proc.apvts.getParameter(ids::scale)) sp->setValueNotifyingHost(sp->convertTo0to1(k.minor ? 1.0f : 0.0f));
            keyResult = U("Appliqué : ") + keyName(k.key, k.minor);
        }
    }
    refreshKeyDetect();
}

void Content::refreshKeyDetect() {
    auto& e = proc.engine;
    juce::String btn, status;
    juce::Colour col = colours::dim;
    if (e.isDetectingKey()) {
        btn = U("Appliquer la tonalité");
        const auto k = e.getKeyEstimate();
        if (k.key < 0) {
            status = U("Écoute… chantez");
        } else {
            const int pc = juce::roundToInt(k.confidence * 100.0f);
            status = keyName(k.key, k.minor) + U(" · ") + juce::String(pc) + " %";
            col = k.confidence >= 0.35f ? colours::teal : colours::accent;
        }
    } else {
        btn = U("Détecter la tonalité");
        status = keyResult;
        if (keyResult.isNotEmpty()) col = keyResult.startsWith("Pas") ? colours::red : colours::teal;
    }
    if (keyDetectBtn.getButtonText() != btn) keyDetectBtn.setButtonText(btn);
    if (keyStatus.getText() != status) keyStatus.setText(status, juce::dontSendNotification);
    keyStatus.setColour(juce::Label::textColourId, col);
}

// ============================================================================ chrome
void Content::paint(juce::Graphics& g) {
    const float W = (float) getWidth(), H = (float) getHeight();
    juce::ColourGradient bg(juce::Colour(0xff292b2c), 0, 0, juce::Colour(0xff242526), W, H, false);
    bg.addColour(0.48, juce::Colour(0xff17191a));
    g.setGradientFill(bg);
    g.fillAll();

    // ---- header
    const float hh = (float) headerH;
    juce::ColourGradient hg(juce::Colour(0xff373838), 0, 0, juce::Colour(0xff202223), 0, hh, false);
    hg.addColour(0.24, juce::Colour(0xff292b2c));
    g.setGradientFill(hg);
    g.fillRect(0.0f, 0.0f, W, hh);
    g.setTiledImageFill(brushedTexture(), 0, 0, 1.0f);
    g.fillRect(0.0f, 0.0f, W, hh);
    g.setColour(juce::Colour(0xff777168).withAlpha(0.8f));
    g.drawHorizontalLine(0, 0, W);
    g.setColour(juce::Colour(0xff57534b));
    g.drawHorizontalLine(headerH - 1, 0, W);
    drawScrew(g, { 9.0f, 9.0f }, 3.0f, 0.6f);
    drawScrew(g, { 9.0f, hh - 9.0f }, 3.0f, 2.1f);
    drawScrew(g, { W - 9.0f, 9.0f }, 3.0f, 1.2f);
    drawScrew(g, { W - 9.0f, hh - 9.0f }, 3.0f, 0.2f);

    // logo: Kora (cream) + Vox (amber), slanted brand mark with kora strings
    const auto lf = font(24.0f, true).withExtraKerningFactor(-0.03f);
    const float kw = juce::GlyphArrangement::getStringWidth(lf, "Kora");
    const float vw = juce::GlyphArrangement::getStringWidth(lf, "Vox");
    g.setFont(lf);
    g.setColour(juce::Colours::black.withAlpha(0.7f));
    g.drawText("KoraVox", 25, 7, 160, 30, juce::Justification::centredLeft);
    g.setColour(juce::Colour(0xfff4f0e8));
    g.drawText("Kora", 24, 6, (int) kw + 4, 30, juce::Justification::centredLeft);
    g.setColour(colours::accent);
    g.drawText("Vox", 24 + (int) kw, 6, (int) vw + 4, 30, juce::Justification::centredLeft);
    {
        const float bx = 24 + kw + vw + 14, by = 10, bh = 22, skew = bh * 0.49f;
        g.setColour(colours::accent);
        g.drawLine(bx + skew, by, bx, by + bh, 1.2f);
        g.setColour(juce::Colour(0xff8f5d2b));
        g.drawLine(bx + skew + 45, by, bx + 45, by + bh, 1.2f);
        for (int k = 1; k <= 6; ++k) {                         // kora strings
            const float t = (float) k / 7.0f;
            g.setColour(colours::accent.withAlpha(0.18f + 0.06f * (float) k));
            g.drawLine(bx + skew + 45 * t, by + 3, bx + 45 * t, by + bh - 3, 0.8f);
        }
    }
    g.setColour(juce::Colour(0xffc2b9a8));
    g.setFont(spaced(9.0f, 0.13f));
    g.drawText(U("HARMONISEUR VOCAL · STUDIO EDITION"), 25, 35, 260, 12, juce::Justification::centredLeft);
    g.setFont(font(9.5f));
    const float mbw = juce::GlyphArrangement::getStringWidth(font(9.5f), "Made By ");
    g.setColour(juce::Colour(0xff8e8a80));
    g.drawText("Made By ", 25, 47, 60, 12, juce::Justification::centredLeft);
    g.setColour(juce::Colour(0xffd6b580));
    g.setFont(font(9.5f, true));
    g.drawText("Diagnostic Music (Khus)", 25 + (int) mbw, 47, 200, 12, juce::Justification::centredLeft);

    // signal LED
    {
        if (narrowHeader) {
            drawLed(g, { (float) updateBtn.getX() - 14.0f, hh * 0.5f }, 3.5f, colours::teal, signal);
        } else {
            const auto r = juce::Rectangle<int>(updateBtn.getX() - 112, 0, 104, headerH);
            drawLed(g, { (float) r.getX() + 6.0f, hh * 0.5f - 7.0f }, 3.5f, colours::teal, signal);
            g.setColour(signal ? colours::muted : colours::dim);
            g.setFont(font(11.0f));
            g.drawText(signal ? U("Signal reçu") : U("En attente"), r.getX() + 15, (int) (hh * 0.5f) - 14, 90, 14, juce::Justification::centredLeft);
        }
    }

    // ---- module bar with the geometric band
    const float by = hh, bh = (float) barH;
    g.setColour(juce::Colour(0xff151718));
    g.fillRect(0.0f, by, W, bh);
    drawMotifBand(g, { 0.0f, by + 3.0f, W, bh - 6.0f }, 0.20f);
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.drawHorizontalLine(headerH + barH - 1, 0, W);
    g.setColour(juce::Colours::white.withAlpha(0.05f));
    g.drawHorizontalLine(headerH + barH, 0, W);
    // dark plates behind the chips so they read over the motif
    if (!chips.empty()) {
        auto plate = barCaption.getBounds().getUnion(chips.back()->getBounds()).expanded(8, 3).toFloat();
        g.setColour(juce::Colour(0xf0151718));
        g.fillRoundedRectangle(plate, 6.0f);
        auto plate2 = resetLayoutBtn.getBounds().expanded(6, 3).toFloat();
        g.fillRoundedRectangle(plate2, 6.0f);
    }

    // ---- nothing shown
    bool any = false;
    for (int i = 0; i < NumModules; ++i) any = any || !layout.hidden[(size_t) i];
    if (!any) {
        g.setColour(colours::muted);
        g.setFont(font(14.0f));
        g.drawFittedText(U("Tous les modules sont masqués.\nCliquez sur un module dans la barre « Modules » pour l'afficher."),
                         getLocalBounds().withTrimmedTop(headerH + barH).withTrimmedBottom(footerH), juce::Justification::centred, 3);
    }

    // ---- footer
    const float fy = H - (float) footerH;
    g.setColour(juce::Colour(0xff151617));
    g.fillRect(0.0f, fy, W, (float) footerH);
    drawRule(g, 0, W, fy);
    g.setFont(font(10.5f));
    g.setColour(colours::dim);
    g.drawText(U("KoraVox  ·"), 16, (int) fy, 70, footerH, juce::Justification::centredLeft);
    g.setColour(juce::Colour(0xffc9c2b4));
    g.drawText("Harmoniseur vocal", 74, (int) fy, 140, footerH, juce::Justification::centredLeft);
    g.setColour(colours::dim.withAlpha(0.85f));
    g.drawText(W >= 1180 ? U("Glissez un module par son titre pour le déplacer  ·  boutons du titre : détacher ou masquer  ·  clic droit : options")
                         : U("Glissez un module par son titre  ·  clic droit : options"),
               220, (int) fy, (int) W - 520, footerH, juce::Justification::centred, true);
    g.setColour(colours::muted);
    g.drawText(footerText, (int) W - 300, (int) fy, 284, footerH, juce::Justification::centredRight);
}

void Content::paintOverChildren(juce::Graphics&) {}

void Content::layoutChrome() {
    const int W = getWidth();
    // header, right to left
    auto h = juce::Rectangle<int>(0, 0, W, headerH).reduced(18, 0);
    const int cy = headerH / 2;
    narrowHeader = W < 1180;                                           // e.g. only a few modules shown
    const int upW = narrowHeader ? 108 : 132;
    updateBtn.setBounds(h.removeFromRight(upW).withSizeKeepingCentre(upW, 30).withY(cy - 15));
    h.removeFromRight(narrowHeader ? 26 : 118);                       // signal LED (painted)
    auto meters = h.removeFromRight(narrowHeader ? 70 : 84);
    inMeter.setBounds(meters.getX(), cy - 13, meters.getWidth(), 11);
    outMeter.setBounds(meters.getX(), cy + 2, meters.getWidth(), 11);
    h.removeFromRight(narrowHeader ? 10 : 14);
    h.removeFromLeft(narrowHeader ? 246 : 262);                        // logo (painted)
    auto pr = h.withSizeKeepingCentre(h.getWidth(), 34);
    loadBtn.setBounds(pr.removeFromRight(narrowHeader ? 66 : 72)); pr.removeFromRight(6);
    saveBtn.setBounds(pr.removeFromRight(narrowHeader ? 94 : 100)); pr.removeFromRight(narrowHeader ? 8 : 12);
    prevBtn.setBounds(pr.removeFromLeft(34)); pr.removeFromLeft(6);
    nextBtn.setBounds(pr.removeFromRight(34)); pr.removeFromRight(6);
    presetBox.setBounds(pr.withSizeKeepingCentre(std::min(pr.getWidth(), 330), 34));
    if (presetBox.getRight() < nextBtn.getX() - 6) nextBtn.setTopLeftPosition(presetBox.getRight() + 6, nextBtn.getY());

    // module bar
    auto b = juce::Rectangle<int>(0, headerH, W, barH).reduced(18, 6);
    barCaption.setBounds(b.removeFromLeft(66));
    resetLayoutBtn.setBounds(b.removeFromRight(150));
    b.removeFromLeft(2);
    for (auto& c : chips) {
        c->setBounds(b.removeFromLeft(72));
        b.removeFromLeft(4);
    }
}

void Content::resized() {
    layoutChrome();
}

// ============================================================================ editor
KoraVoxEditor::KoraVoxEditor(KoraVoxProcessor& p) : AudioProcessorEditor(p), content(p) {
    setLookAndFeel(&lnf);
    content.setLookAndFeel(&lnf);
    addAndMakeVisible(content);
    content.onSizeChanged = [this] { followContent(); };
    setResizable(true, true);

    scale = content.layout.scale;
    if (scale <= 0.0f) {
        // Open at 85 % of the design size, smaller if the screen is small (older laptops often have
        // 1366x768 screens: the window and the host's title bar must still fit).
        scale = 0.85f;
        if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) {
            const auto area = display->userArea;
            scale = juce::jmin(scale, (float) area.getWidth() * 0.95f / (float) content.getWidth(),
                               (float) (area.getHeight() - 60) * 0.95f / (float) content.getHeight());
        }
        scale = juce::jlimit(0.5f, 1.6f, scale);
    }
    followContent();
}

KoraVoxEditor::~KoraVoxEditor() {
    content.setLookAndFeel(nullptr);
    setLookAndFeel(nullptr);
}

// the window follows the content: when modules are hidden it shrinks, when they come back it grows
void KoraVoxEditor::followContent() {
    const int cw = content.getWidth(), ch = content.getHeight();
    if (cw <= 0 || ch <= 0) return;
    adjusting = true;
    if (auto* c = getConstrainer()) c->setFixedAspectRatio((double) cw / ch);
    setResizeLimits(juce::roundToInt(cw * 0.5f), juce::roundToInt(ch * 0.5f), juce::roundToInt(cw * 1.6f), juce::roundToInt(ch * 1.6f));
    setSize(juce::roundToInt((float) cw * scale), juce::roundToInt((float) ch * scale));
    content.setTransform(juce::AffineTransform::scale(scale));
    adjusting = false;
}

void KoraVoxEditor::resized() {
    if (content.getWidth() <= 0) return;
    if (!adjusting) {
        scale = juce::jlimit(0.4f, 2.0f, (float) getWidth() / (float) content.getWidth());
        content.setScaleMemory(scale);
    }
    content.setTransform(juce::AffineTransform::scale(scale));
}
