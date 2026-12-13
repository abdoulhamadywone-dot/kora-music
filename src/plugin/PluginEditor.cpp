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
// fine brushed-metal grain, tiled over every plate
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
    juce::ColourGradient grad(juce::Colour(0xffa3a6ab), c.x - r * 0.5f, c.y - r * 0.6f, juce::Colour(0xff36383b), c.x + r, c.y + r, true);
    g.setGradientFill(grad);
    g.fillEllipse(c.x - r, c.y - r, 2 * r, 2 * r);
    g.setColour(juce::Colour(0xff1a1b1c));
    g.drawEllipse(c.x - r, c.y - r, 2 * r, 2 * r, 0.6f);
    const juce::Point<float> d(std::cos(angle) * r * 0.72f, std::sin(angle) * r * 0.72f);
    g.setColour(juce::Colour(0xff1e1f21));
    g.drawLine({ c - d, c + d }, 1.1f);
    g.setColour(juce::Colours::white.withAlpha(0.18f));
    g.drawLine({ c - d + juce::Point<float>(0.4f, 0.6f), c + d + juce::Point<float>(0.4f, 0.6f) }, 0.5f);
}

// the Sahel geometric band of KoraVox (lozenges, chevrons and dots), here in silver
static void drawMotifBand(juce::Graphics& g, juce::Rectangle<float> r, float alpha) {
    const float h = r.getHeight(), cy = r.getCentreY();
    const float step = h * 1.25f;
    juce::Path lozenges, chevrons;
    for (float x = r.getX() - step; x < r.getRight() + step; x += step) {
        const float cx = x + step * 0.5f, dh = h * 0.30f, dw = step * 0.36f;
        lozenges.startNewSubPath(cx - dw, cy); lozenges.lineTo(cx, cy - dh); lozenges.lineTo(cx + dw, cy); lozenges.lineTo(cx, cy + dh); lozenges.closeSubPath();
        chevrons.startNewSubPath(cx - dw * 0.7f, r.getY() + h * 0.14f); chevrons.lineTo(cx, r.getY() + h * 0.02f); chevrons.lineTo(cx + dw * 0.7f, r.getY() + h * 0.14f);
        chevrons.startNewSubPath(cx - dw * 0.7f, r.getBottom() - h * 0.14f); chevrons.lineTo(cx, r.getBottom() - h * 0.02f); chevrons.lineTo(cx + dw * 0.7f, r.getBottom() - h * 0.14f);
    }
    g.setColour(colours::accent.withAlpha(alpha));
    g.strokePath(lozenges, juce::PathStrokeType(1.0f));
    g.setColour(colours::accent2.withAlpha(alpha * 0.9f));
    g.strokePath(chevrons, juce::PathStrokeType(0.9f));
    g.setColour(colours::accent.withAlpha(alpha * 1.3f));
    for (float x = r.getX() - step; x < r.getRight() + step; x += step) {
        g.fillEllipse(x + step * 0.5f - 1.2f, cy - 1.2f, 2.4f, 2.4f);
        g.fillEllipse(x - 0.9f, cy - 0.9f, 1.8f, 1.8f);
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
    g.setColour(colours::accent.withAlpha(0.4f));
    g.fillPath(d);
}

// the metal switch (track + ball)
static void drawSwitch(juce::Graphics& g, juce::Rectangle<float> t, bool on, bool hi) {
    const float rr = t.getHeight() * 0.5f;
    juce::ColourGradient track(on ? juce::Colour(0xff283433) : juce::Colour(0xff232425), t.getX(), t.getY(),
                               on ? juce::Colour(0xff4b6662) : juce::Colour(0xff4a4b4e), t.getX(), t.getBottom(), false);
    g.setGradientFill(track);
    g.fillRoundedRectangle(t, rr);
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.drawRoundedRectangle(t.reduced(1.0f).translated(0, 0.5f), rr - 1, 1.0f);
    g.setColour(on ? juce::Colour(0xff86b9b1) : (hi ? juce::Colour(0xff9ea3aa) : juce::Colour(0xff6f7176)));
    g.drawRoundedRectangle(t, rr, 1.0f);
    const float br = t.getHeight() * 0.62f;
    const float bx = on ? t.getRight() - br - (t.getHeight() - br) * 0.5f : t.getX() + (t.getHeight() - br) * 0.5f;
    const juce::Rectangle<float> ball(bx, t.getCentreY() - br * 0.5f, br, br);
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.fillEllipse(ball.translated(0, 1.0f));
    juce::ColourGradient bg(on ? juce::Colour(0xffffffff) : juce::Colour(0xffe4e6e9), ball.getX() + br * 0.35f, ball.getY() + br * 0.25f,
                            on ? juce::Colour(0xff5c6166) : juce::Colour(0xff55585c), ball.getRight(), ball.getBottom(), true);
    bg.addColour(0.65, on ? juce::Colour(0xffb9bfc6) : juce::Colour(0xff94979c));
    g.setGradientFill(bg);
    g.fillEllipse(ball);
    if (on) {
        g.setColour(colours::teal.withAlpha(0.2f));
        g.fillEllipse(ball.expanded(2.5f));
    }
}

static void drawLed(juce::Graphics& g, juce::Point<float> c, float r, juce::Colour col, bool lit) {
    if (lit) {
        g.setColour(col.withAlpha(0.22f));
        g.fillEllipse(c.x - r * 2.2f, c.y - r * 2.2f, r * 4.4f, r * 4.4f);
        g.setColour(col);
    } else {
        g.setColour(juce::Colour(0xff55575b));
    }
    g.fillEllipse(c.x - r, c.y - r, 2 * r, 2 * r);
    g.setColour(juce::Colours::white.withAlpha(lit ? 0.5f : 0.12f));
    g.fillEllipse(c.x - r * 0.45f, c.y - r * 0.6f, r * 0.7f, r * 0.55f);
}

// ============================================================================ LookAndFeel
LookAndFeel::LookAndFeel() {
#if JUCE_WINDOWS
    setDefaultSansSerifTypefaceName("Segoe UI");
#endif
    setColour(juce::Slider::textBoxTextColourId, juce::Colour(0xffbfc3c9));
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::rotarySliderFillColourId, colours::accent);
    setColour(juce::Label::textColourId, colours::text);
    setColour(juce::ComboBox::backgroundColourId, colours::panel);
    setColour(juce::ComboBox::outlineColourId, colours::border);
    setColour(juce::ComboBox::textColourId, colours::text);
    setColour(juce::ComboBox::arrowColourId, colours::accent);
    setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xff222325));
    setColour(juce::PopupMenu::textColourId, colours::text);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, colours::accent.withAlpha(0.85f));
    setColour(juce::PopupMenu::highlightedTextColourId, colours::bg);
    setColour(juce::PopupMenu::headerTextColourId, colours::accent);
    setColour(juce::TextButton::buttonColourId, colours::panelHi);
    setColour(juce::TextButton::textColourOffId, juce::Colour(0xffe3e5e8));
    setColour(juce::TextButton::textColourOnId, colours::bg);
    setColour(juce::ToggleButton::textColourId, colours::muted);
    setColour(juce::TextEditor::backgroundColourId, colours::panel);
    setColour(juce::TextEditor::textColourId, colours::text);
    setColour(juce::TextEditor::highlightColourId, colours::accent.withAlpha(0.4f));
    setColour(juce::CaretComponent::caretColourId, colours::accent);
    setColour(juce::AlertWindow::backgroundColourId, juce::Colour(0xff222325));
    setColour(juce::AlertWindow::textColourId, colours::text);
    setColour(juce::AlertWindow::outlineColourId, colours::border);
    setColour(juce::TooltipWindow::textColourId, colours::text);
    setColour(juce::ScrollBar::thumbColourId, colours::accent2);
}

void LookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end,
                                   juce::Slider& s) {
    const auto bounds = juce::Rectangle<float>((float) x, (float) y, (float) w, (float) h);
    const float r = std::min(bounds.getWidth(), bounds.getHeight()) * 0.5f - 1.5f;
    if (r < 6) return;
    const auto c = bounds.getCentre();
    const bool enabled = s.isEnabled();
    const juce::Colour acc = s.findColour(juce::Slider::rotarySliderFillColourId);

    // soft shadow under the knob
    g.setColour(juce::Colours::black.withAlpha(0.32f));
    g.fillEllipse(c.x - r * 0.86f, c.y - r * 0.80f + r * 0.14f, r * 1.72f, r * 1.72f);

    // value ring: dark track over the whole travel, lit up to the value (from the centre if bipolar)
    const float ringR = r * 0.89f, ringW = r * 0.20f;
    juce::Path track;
    track.addCentredArc(c.x, c.y, ringR, ringR, 0.0f, start, end, true);
    g.setColour(juce::Colour(0xff444548));
    g.strokePath(track, juce::PathStrokeType(ringW, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
    const auto range = s.getRange();
    const bool bipolar = range.getStart() < 0 && range.getEnd() > 0;
    const float from = bipolar ? start + (end - start) * (float) s.valueToProportionOfLength(0.0) : start;
    const float to = start + pos * (end - start);
    if (std::abs(to - from) > 0.001f) {
        juce::Path val;
        val.addCentredArc(c.x, c.y, ringR, ringR, 0.0f, std::min(from, to), std::max(from, to), true);
        g.setColour(enabled ? acc : acc.withSaturation(0.1f).withAlpha(0.45f));
        g.strokePath(val, juce::PathStrokeType(ringW, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
    }
    // engraved scale ticks over the ring
    const int ticks = r > 22 ? 38 : 26;
    g.setColour(juce::Colour(0xffaab0b8).withAlpha(enabled ? 0.40f : 0.22f));
    for (int i = 0; i <= ticks; ++i) {
        const float a = start + (end - start) * (float) i / (float) ticks;
        g.drawLine(juce::Line<float>(c.getPointOnCircumference(r * 0.80f, a), c.getPointOnCircumference(r, a)), r > 22 ? 1.0f : 0.8f);
    }

    // metal cap: dark ring, light rim, domed body
    const float rc = r * 0.70f;
    g.setColour(juce::Colour(0xff6d7075));
    g.fillEllipse(c.x - rc - 3, c.y - rc - 3, (rc + 3) * 2, (rc + 3) * 2);
    g.setColour(juce::Colour(0xff262729));
    g.fillEllipse(c.x - rc - 2, c.y - rc - 2, (rc + 2) * 2, (rc + 2) * 2);
    juce::ColourGradient cap(juce::Colour(0xff75787d), c.x - rc * 0.28f, c.y - rc * 0.54f,
                             juce::Colour(0xff161718), c.x + rc * 0.9f, c.y + rc * 1.1f, true);
    cap.addColour(0.24, juce::Colour(0xff434548));
    cap.addColour(0.62, juce::Colour(0xff27292b));
    g.setGradientFill(cap);
    g.fillEllipse(c.x - rc, c.y - rc, rc * 2, rc * 2);
    g.setColour(juce::Colour(0xff878b91));
    g.drawEllipse(c.x - rc, c.y - rc, rc * 2, rc * 2, 1.0f);
    g.setColour(juce::Colours::white.withAlpha(0.06f));
    g.fillEllipse(c.x - rc * 0.62f, c.y - rc * 0.82f, rc * 1.1f, rc * 0.7f);

    // pointer
    const float ang = start + pos * (end - start);
    const auto p1 = c.getPointOnCircumference(rc * 0.20f, ang), p2 = c.getPointOnCircumference(rc * 0.92f, ang);
    const float pw = std::max(2.0f, r * 0.105f);
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.drawLine({ p1.translated(0.6f, 0.8f), p2.translated(0.6f, 0.8f) }, pw + 0.6f);
    g.setColour(enabled ? juce::Colour(0xfff4f6f8) : juce::Colour(0xff95989d));
    g.drawLine({ p1, p2 }, pw);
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
            juce::ColourGradient gr(juce::Colour(0xffeef0f3), box.getX(), box.getY(), juce::Colour(0xff98a0aa), box.getX(), box.getBottom(), false);
            g.setGradientFill(gr);
            g.fillRoundedRectangle(box, 3.0f);
            juce::Path tick;
            tick.startNewSubPath(box.getX() + 3.5f, box.getCentreY() + 0.2f);
            tick.lineTo(box.getX() + 6.3f, box.getBottom() - 3.8f);
            tick.lineTo(box.getRight() - 3.2f, box.getY() + 3.6f);
            g.setColour(juce::Colour(0xff15171a));
            g.strokePath(tick, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        } else {
            g.setColour(juce::Colour(0xff17181a));
            g.fillRoundedRectangle(box, 3.0f);
        }
        g.setColour(hi ? juce::Colour(0xffc7ccd3) : (on ? juce::Colour(0xffdfe3e8) : juce::Colour(0xff5d6064)));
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

void LookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool hi, bool down) {
    auto r = b.getLocalBounds().toFloat().reduced(0.5f);
    const bool primary = b.getProperties()["primary"];
    const float rad = 5.0f;
    g.setColour(juce::Colours::black.withAlpha(0.5f));
    g.fillRoundedRectangle(r.translated(0, 1.5f), rad);
    if (b.getToggleState()) { // engaged (analysing, listening, update available)
        juce::ColourGradient gr(juce::Colour(hi ? 0xfffbfcfd : 0xffeceef1), r.getX(), r.getY(),
                                juce::Colour(0xff8d949e), r.getX(), r.getBottom(), false);
        g.setGradientFill(gr);
        g.fillRoundedRectangle(r, rad);
        g.setColour(juce::Colour(0xfff7f9fb));
        g.drawRoundedRectangle(r, rad, 1.0f);
        return;
    }
    juce::ColourGradient gr;
    if (primary) {
        gr = juce::ColourGradient(hi ? juce::Colour(0xff656b73) : juce::Colour(0xff555a61), r.getX(), r.getY(),
                                  hi ? juce::Colour(0xff2f3236) : juce::Colour(0xff24272a), r.getX(), r.getBottom(), false);
        gr.addColour(0.6, hi ? juce::Colour(0xff3d4146) : juce::Colour(0xff32353a));
    } else {
        gr = juce::ColourGradient(hi ? juce::Colour(0xff515357) : juce::Colour(0xff454649), r.getX(), r.getY(),
                                  hi ? juce::Colour(0xff2b2c2e) : juce::Colour(0xff1f2021), r.getX(), r.getBottom(), false);
        gr.addColour(0.54, hi ? juce::Colour(0xff36383a) : juce::Colour(0xff28292b));
    }
    if (down) gr.multiplyOpacity(0.8f);
    g.setGradientFill(gr);
    g.fillRoundedRectangle(r, rad);
    g.setColour((primary ? juce::Colour(0xffb6bdc6) : juce::Colour(0xff76787d)).withAlpha(0.8f));
    g.drawLine(r.getX() + rad, r.getY() + 1.0f, r.getRight() - rad, r.getY() + 1.0f, 1.0f);
    g.setColour(primary ? juce::Colour(0xff9aa2ad) : (hi ? juce::Colour(0xff9ea3aa) : juce::Colour(0xff55575b)));
    g.drawRoundedRectangle(r, rad, 1.0f);
}

void LookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& b, bool, bool) {
    const bool primary = b.getProperties()["primary"];
    juce::Colour c = b.getToggleState() ? juce::Colour(0xff141517) : (primary ? juce::Colour(0xfff4f6f8) : juce::Colour(0xffe3e5e8));
    if (! b.isEnabled()) c = c.withAlpha(0.4f);
    const float size = b.getProperties().contains("fontSize") ? (float) b.getProperties()["fontSize"] : 12.5f;
    g.setFont(font(size, primary || b.getToggleState()));
    auto r = b.getLocalBounds();
    if (! b.getToggleState()) {
        g.setColour(juce::Colours::black.withAlpha(0.6f));
        g.drawText(b.getButtonText(), r.translated(0, 1), juce::Justification::centred, true);
    }
    g.setColour(c);
    g.drawText(b.getButtonText(), r, juce::Justification::centred, true);
}

void LookAndFeel::drawComboBox(juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) {
    auto r = juce::Rectangle<float>(0, 0, (float) w, (float) h).reduced(0.5f);
    juce::ColourGradient gr(juce::Colour(0xff1e1f20), 0, 0, juce::Colour(0xff2e2f31), 0, (float) h, false);
    g.setGradientFill(gr);
    g.fillRoundedRectangle(r, 4.0f);
    g.setColour(juce::Colours::black.withAlpha(0.5f));
    g.drawLine(r.getX() + 4, r.getY() + 1.5f, r.getRight() - 4, r.getY() + 1.5f, 1.5f);
    g.setColour(box.hasKeyboardFocus(true) || box.isPopupActive() ? juce::Colour(0xffaeb4bc) : juce::Colour(0xff535559));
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
    l->setColour(juce::Label::textColourId, juce::Colour(0xffbfc3c9));
    l->setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    l->setColour(juce::Label::outlineColourId, juce::Colours::transparentBlack);
    l->setColour(juce::TextEditor::backgroundColourId, colours::panel);
    return l;
}

void LookAndFeel::drawTooltip(juce::Graphics& g, const juce::String& text, int width, int height) {
    auto r = juce::Rectangle<float>(0, 0, (float) width, (float) height);
    g.setColour(juce::Colour(0xff28292b));
    g.fillRoundedRectangle(r, 5.0f);
    g.setColour(juce::Colour(0xff6f757d));
    g.drawRoundedRectangle(r.reduced(0.5f), 5.0f, 1.0f);
    juce::AttributedString s;
    s.setJustification(juce::Justification::centredLeft);
    s.append(text, font(13.0f), colours::text);
    juce::TextLayout tl;
    tl.createLayoutWithBalancedLineLengths(s, (float) width - 16.0f);
    tl.draw(g, r.reduced(8, 4));
}

void LookAndFeel::drawScrollbar(juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical,
                                int thumbStart, int thumbSize, bool over, bool down) {
    auto track = juce::Rectangle<float>((float) x, (float) y, (float) w, (float) h).reduced(2.0f);
    g.setColour(juce::Colours::black.withAlpha(0.35f));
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
    label.setFont(font(11.0f));
    label.setColour(juce::Label::textColourId, juce::Colour(0xffc9ccd1));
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
        case Kind::None:      c = colours::border.brighter(0.3f); break;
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
        g.setColour(colours::line.withAlpha(0.6f));
        g.drawVerticalLine(juce::roundToInt(x), 0.0f, r.getHeight());
        g.setColour(colours::dim.withAlpha(0.8f));
        const juce::String t = f >= 1000 ? juce::String((int) (f / 1000)) + "k" : juce::String((int) f);
        g.drawText(t, juce::Rectangle<float>(x + 2, r.getHeight() - 13, 30, 12), juce::Justification::left);
    }
    for (float db = -80.0f; db <= -20.0f; db += 20.0f) {
        const float y = yFor(db);
        g.setColour(colours::line.withAlpha(0.45f));
        g.drawHorizontalLine(juce::roundToInt(y), 0.0f, r.getWidth());
        g.setColour(colours::dim.withAlpha(0.7f));
        g.drawText(juce::String((int) db), juce::Rectangle<float>(r.getWidth() - 34, y - 12, 30, 11), juce::Justification::right);
    }

    g.setColour(juce::Colours::white.withAlpha(0.08f));
    g.fillPath(curve(in, true));
    g.setColour(colours::dim.withAlpha(0.75f));
    g.strokePath(curve(in, false), juce::PathStrokeType(1.0f));
    g.setColour(colours::teal.withAlpha(0.85f));
    g.strokePath(curve(bg, false), juce::PathStrokeType(1.2f, juce::PathStrokeType::curved));
    g.setColour(colours::accent);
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
    legend(colours::dim, U("Entrée"));
    legend(colours::accent, U("Sortie"));
    legend(colours::teal, U("Fond mesuré"));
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
        g.setColour(juce::Colours::black.withAlpha(0.35f));
        g.drawHorizontalLine(y + headerH - 1, 6.0f, (float) getWidth() - 6.0f);
        g.setColour(juce::Colours::white.withAlpha(0.04f));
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
            g.setColour(juce::Colours::white.withAlpha(0.022f));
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
      output(p.apvts, ids::output, "Sortie", colours::teal) {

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
    lookMode.box.setTooltip(U("Mixage : le plugin écoute 1,2 s en avance pour reconnaître chaque son avant qu'il passe "
                              "(Cubase compense ce délai, la voix reste calée). Direct : latence faible pour enregistrer ; "
                              "les sons sont listés, mais seuls les silences sont nettoyés."));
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
    auto r = area.toFloat().reduced(0.5f);
    const float rad = 11.0f;
    g.setColour(juce::Colours::black.withAlpha(0.35f));
    g.fillRoundedRectangle(r.translated(0.0f, 2.0f), rad);
    juce::ColourGradient gr(juce::Colour(0xff353637), r.getX(), r.getY(), juce::Colour(0xff2a2b2c), r.getRight(), r.getBottom(), false);
    gr.addColour(0.09, juce::Colour(0xff28292a));
    gr.addColour(0.60, juce::Colour(0xff202122));
    g.setGradientFill(gr);
    g.fillRoundedRectangle(r, rad);
    g.setTiledImageFill(brushedTexture(), 0, 0, 1.0f);
    g.fillRoundedRectangle(r, rad);
    g.setColour(colours::bevel.withAlpha(0.9f));
    g.drawLine(r.getX() + rad, r.getY() + 1.0f, r.getRight() - rad, r.getY() + 1.0f, 1.0f);
    g.setColour(juce::Colour(0xff121314));
    g.drawLine(r.getX() + rad, r.getBottom() - 1.0f, r.getRight() - rad, r.getBottom() - 1.0f, 1.0f);
    g.setColour(colours::border);
    g.drawRoundedRectangle(r, rad, 1.0f);

    // title bar: silver accent bar, title, eyebrow
    const float x0 = r.getX(), y0 = r.getY();
    const float ty = y0 + (float) titleH * 0.5f + 1.0f;
    juce::ColourGradient bar(juce::Colour(0xffffffff), x0 + 14, ty - 8, juce::Colour(0xff7d8590), x0 + 14, ty + 8, false);
    g.setColour(colours::accent.withAlpha(0.14f));
    g.fillRoundedRectangle(x0 + 12.5f, ty - 9.5f, 6.0f, 19.0f, 3.0f);
    g.setGradientFill(bar);
    g.fillRoundedRectangle(x0 + 14.0f, ty - 8.0f, 3.0f, 16.0f, 1.5f);
    g.setFont(font(14.0f, true));
    const int tx = (int) x0 + 25;
    const int titleW = juce::roundToInt(juce::GlyphArrangement::getStringWidth(font(14.0f, true), title)) + 4;
    g.setColour(juce::Colours::black.withAlpha(0.7f));
    g.drawText(title, tx + 1, (int) y0 + 1, titleW, titleH, juce::Justification::centredLeft, true);
    g.setColour(colours::text);
    g.drawText(title, tx, (int) y0, titleW, titleH, juce::Justification::centredLeft, true);
    const int ebX = tx + titleW + 12, rightEdge = (int) r.getRight() - 14;
    if (eyebrow.isNotEmpty() && rightEdge - ebX > 40) {
        g.setColour(juce::Colour(0xffa9aeb5).withAlpha(0.85f));
        g.setFont(spaced(9.5f, 0.11f));
        g.drawText(eyebrow, ebX, (int) y0, rightEdge - ebX, titleH, juce::Justification::centredRight, true);
    }
    g.setColour(juce::Colours::black.withAlpha(0.35f));
    g.drawLine(x0 + 12.0f, y0 + (float) titleH - 1.0f, r.getRight() - 12.0f, y0 + (float) titleH - 1.0f, 1.0f);
    g.setColour(juce::Colours::white.withAlpha(0.045f));
    g.drawLine(x0 + 12.0f, y0 + (float) titleH, r.getRight() - 12.0f, y0 + (float) titleH, 1.0f);

    // corner screws
    const float s = 3.3f, m = 7.0f, base = (float) area.getX() * 0.013f;
    drawScrew(g, { r.getX() + m, r.getBottom() - m }, s, base + 0.4f);
    drawScrew(g, { r.getRight() - m, r.getBottom() - m }, s, base + 1.7f);
}

void Content::paint(juce::Graphics& g) {
    const float W = (float) getWidth(), H = (float) getHeight();
    juce::ColourGradient bg(juce::Colour(0xff252627), 0, 0, juce::Colour(0xff1f2021), W, H, false);
    bg.addColour(0.48, juce::Colour(0xff121314));
    g.setGradientFill(bg);
    g.fillAll();

    // ---- header
    const float hh = (float) headerH;
    juce::ColourGradient hg(juce::Colour(0xff333435), 0, 0, juce::Colour(0xff1c1d1e), 0, hh, false);
    hg.addColour(0.24, juce::Colour(0xff262728));
    g.setGradientFill(hg);
    g.fillRect(0.0f, 0.0f, W, hh);
    g.setTiledImageFill(brushedTexture(), 0, 0, 1.0f);
    g.fillRect(0.0f, 0.0f, W, hh);
    g.setColour(juce::Colour(0xff75777b).withAlpha(0.8f));
    g.drawHorizontalLine(0, 0, W);
    g.setColour(juce::Colour(0xff4f5054));
    g.drawHorizontalLine(headerH - 1, 0, W);
    drawScrew(g, { 9.0f, 9.0f }, 3.0f, 0.6f);
    drawScrew(g, { 9.0f, hh - 9.0f }, 3.0f, 2.1f);
    drawScrew(g, { W - 9.0f, 9.0f }, 3.0f, 1.2f);
    drawScrew(g, { W - 9.0f, hh - 9.0f }, 3.0f, 0.2f);

    // logo: "Diagnostic Musique" in white + "Denoise" in silver, then the mark: a noisy wave that
    // comes out clean
    const auto lf = font(23.0f, true).withExtraKerningFactor(-0.02f);
    const juce::String a = U("Diagnostic Musique "), b = U("Denoise");
    const float aw = juce::GlyphArrangement::getStringWidth(lf, a);
    const float bw = juce::GlyphArrangement::getStringWidth(lf, b);
    g.setFont(lf);
    g.setColour(juce::Colours::black.withAlpha(0.7f));
    g.drawText(a + b, 25, 6, (int) (aw + bw) + 8, 30, juce::Justification::centredLeft);
    g.setColour(juce::Colour(0xfff6f7f8));
    g.drawText(a, 24, 5, (int) aw + 4, 30, juce::Justification::centredLeft);
    {
        juce::ColourGradient sg(juce::Colour(0xffffffff), 0, 8, juce::Colour(0xff8d959f), 0, 32, false);
        g.setGradientFill(sg);
        g.drawText(b, 24 + (int) aw, 5, (int) bw + 4, 30, juce::Justification::centredLeft);
    }
    {
        const float mx = 24 + aw + bw + 16, my = 20.0f, mw = 64.0f;
        juce::Path noisy, clean;
        juce::Random rnd(7);
        for (int i = 0; i <= 32; ++i) {
            const float x = mx + mw * 0.5f * (float) i / 32.0f;
            const float y = my + 7.0f * std::sin((float) i * 0.55f) + (rnd.nextFloat() - 0.5f) * 7.0f;
            if (i == 0) noisy.startNewSubPath(x, y); else noisy.lineTo(x, y);
        }
        for (int i = 0; i <= 32; ++i) {
            const float x = mx + mw * 0.5f + mw * 0.5f * (float) i / 32.0f;
            const float y = my + 7.0f * std::sin((float) (i + 32) * 0.55f);
            if (i == 0) clean.startNewSubPath(x, y); else clean.lineTo(x, y);
        }
        g.setColour(colours::dim.withAlpha(0.8f));
        g.strokePath(noisy, juce::PathStrokeType(1.0f));
        g.setColour(colours::accent);
        g.strokePath(clean, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(colours::teal.withAlpha(0.7f));
        g.drawLine(mx + mw * 0.5f, my - 11.0f, mx + mw * 0.5f, my + 11.0f, 1.0f);
    }
    g.setColour(juce::Colour(0xffb9bdc3));
    g.setFont(spaced(9.0f, 0.13f));
    g.drawText(U("NETTOYAGE DE VOIX · RECONNAISSANCE DES SONS"), 25, 34, 330, 12, juce::Justification::centredLeft);
    g.setFont(font(9.5f));
    const float mbw = juce::GlyphArrangement::getStringWidth(font(9.5f), "Made By ");
    g.setColour(juce::Colour(0xff8a8d93));
    g.drawText("Made By ", 25, 47, 60, 12, juce::Justification::centredLeft);
    g.setColour(juce::Colour(0xffdde1e6));
    g.setFont(font(9.5f, true));
    g.drawText("Diagnostic Music (Khus)", 25 + (int) mbw, 47, 200, 12, juce::Justification::centredLeft);

    // side-chain LED (before the mode box)
    {
        const int right = lookMode.getX() - 16, x = right - 214;
        drawLed(g, { (float) x + 6.0f, hh * 0.5f }, 3.5f, colours::teal, sidechainLit);
        g.setColour(sidechainLit ? colours::muted : colours::dim);
        g.setFont(font(11.5f));
        g.drawText(sidechainText, x + 16, 0, 200, headerH, juce::Justification::centredLeft, true);
    }

    // ---- the geometric band
    const float by = hh, bh = (float) bandH;
    g.setColour(juce::Colour(0xff131415));
    g.fillRect(0.0f, by, W, bh);
    drawMotifBand(g, { 0.0f, by + 3.0f, W, bh - 6.0f }, 0.22f);
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.drawHorizontalLine(headerH + bandH - 1, 0, W);
    g.setColour(juce::Colours::white.withAlpha(0.05f));
    g.drawHorizontalLine(headerH + bandH, 0, W);

    // ---- plates
    drawPlate(g, rDiag, U("1 · DIAGNOSTIC"), U("ANALYSE DE LA PRISE"));
    drawPlate(g, rClean, U("2 · NETTOYAGE"), U("COCHEZ CE QUE VOUS VOULEZ ENLEVER"));
    drawPlate(g, rSounds, U("3 · SONS AUTOUR"), U("RECONNUS SANS INTERNET"));
    drawPlate(g, rListen, U("4 · ÉCOUTE"), U("ENTRÉE / SORTIE"));
    for (int i = 1; i < kRows; ++i) {
        const auto& a2 = rows[i].area;
        g.setColour(juce::Colours::black.withAlpha(0.32f));
        g.drawHorizontalLine(a2.getY(), (float) a2.getX(), (float) a2.getRight());
        g.setColour(juce::Colours::white.withAlpha(0.04f));
        g.drawHorizontalLine(a2.getY() + 1, (float) a2.getX(), (float) a2.getRight());
    }
    // the sound list sits in a recessed well
    {
        auto well = soundView.getBounds().toFloat().expanded(3.0f);
        g.setColour(juce::Colour(0xff151617));
        g.fillRoundedRectangle(well, 5.0f);
        g.setColour(juce::Colours::black.withAlpha(0.55f));
        g.drawRoundedRectangle(well, 5.0f, 1.0f);
        g.setColour(juce::Colours::white.withAlpha(0.05f));
        g.drawHorizontalLine((int) well.getBottom(), well.getX() + 5.0f, well.getRight() - 5.0f);
    }

    // ---- footer
    const float fy = H - (float) footerH;
    g.setColour(juce::Colour(0xff131415));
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
