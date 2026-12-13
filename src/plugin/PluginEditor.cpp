// Diagnostic Musique EQ — editor (see PluginEditor.h)
#include "PluginEditor.h"

using namespace dequi;

static juce::String U(const char* s) { return juce::String::fromUTF8(s); }
static juce::Font font(float size, bool bold = false) {
    return juce::Font(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain));
}
static juce::Font spaced(float size, float kerning, bool bold = false) {
    return font(size, bold).withExtraKerningFactor(kerning);
}
static juce::String decimal(float v, int places) { return juce::String(v, places).replaceCharacter('.', ','); }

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
    juce::ColourGradient grad(juce::Colour(0xff8295c3), c.x - r * 0.5f, c.y - r * 0.6f, juce::Colour(0xff2b3246), c.x + r, c.y + r, true);
    g.setGradientFill(grad);
    g.fillEllipse(c.x - r, c.y - r, 2 * r, 2 * r);
    g.setColour(juce::Colour(0xff141823));
    g.drawEllipse(c.x - r, c.y - r, 2 * r, 2 * r, 0.6f);
    const juce::Point<float> d(std::cos(angle) * r * 0.72f, std::sin(angle) * r * 0.72f);
    g.setColour(juce::Colour(0xff181b28));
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
[[maybe_unused]] static void drawRule(juce::Graphics& g, float x0, float x1, float y) {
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
    juce::ColourGradient track(on ? juce::Colour(0xff202e3d) : juce::Colour(0xff1c202d), t.getX(), t.getY(),
                               on ? juce::Colour(0xff4b6662) : juce::Colour(0xff3b435b), t.getX(), t.getBottom(), false);
    g.setGradientFill(track);
    g.fillRoundedRectangle(t, rr);
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.drawRoundedRectangle(t.reduced(1.0f).translated(0, 0.5f), rr - 1, 1.0f);
    g.setColour(on ? juce::Colour(0xff86b9b1) : (hi ? juce::Colour(0xff7e92c2) : juce::Colour(0xff586588)));
    g.drawRoundedRectangle(t, rr, 1.0f);
    const float br = t.getHeight() * 0.62f;
    const float bx = on ? t.getRight() - br - (t.getHeight() - br) * 0.5f : t.getX() + (t.getHeight() - br) * 0.5f;
    const juce::Rectangle<float> ball(bx, t.getCentreY() - br * 0.5f, br, br);
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.fillEllipse(ball.translated(0, 1.0f));
    juce::ColourGradient bg(on ? juce::Colour(0xffffffff) : juce::Colour(0xffb6cfff), ball.getX() + br * 0.35f, ball.getY() + br * 0.25f,
                            on ? juce::Colour(0xff495776) : juce::Colour(0xff444f6b), ball.getRight(), ball.getBottom(), true);
    bg.addColour(0.65, on ? juce::Colour(0xff94abe1) : juce::Colour(0xff7687b2));
    g.setGradientFill(bg);
    g.fillEllipse(ball);
    if (on) {
        g.setColour(colours::teal.withAlpha(0.2f));
        g.fillEllipse(ball.expanded(2.5f));
    }
}

[[maybe_unused]] static void drawLed(juce::Graphics& g, juce::Point<float> c, float r, juce::Colour col, bool lit) {
    if (lit) {
        g.setColour(col.withAlpha(0.22f));
        g.fillEllipse(c.x - r * 2.2f, c.y - r * 2.2f, r * 4.4f, r * 4.4f);
        g.setColour(col);
    } else {
        g.setColour(juce::Colour(0xff444e69));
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
    setColour(juce::Slider::textBoxTextColourId, juce::Colour(0xff98afe5));
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::rotarySliderFillColourId, colours::accent);
    setColour(juce::Label::textColourId, colours::text);
    setColour(juce::ComboBox::backgroundColourId, colours::panel);
    setColour(juce::ComboBox::outlineColourId, colours::border);
    setColour(juce::ComboBox::textColourId, colours::text);
    setColour(juce::ComboBox::arrowColourId, colours::accent);
    setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xff1b1f2d));
    setColour(juce::PopupMenu::textColourId, colours::text);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, colours::accent.withAlpha(0.85f));
    setColour(juce::PopupMenu::highlightedTextColourId, colours::bg);
    setColour(juce::PopupMenu::headerTextColourId, colours::accent);
    setColour(juce::TextButton::buttonColourId, colours::panelHi);
    setColour(juce::TextButton::textColourOffId, juce::Colour(0xffb5ceff));
    setColour(juce::TextButton::textColourOnId, colours::bg);
    setColour(juce::ToggleButton::textColourId, colours::muted);
    setColour(juce::TextEditor::backgroundColourId, colours::panel);
    setColour(juce::TextEditor::textColourId, colours::text);
    setColour(juce::TextEditor::highlightColourId, colours::accent.withAlpha(0.4f));
    setColour(juce::CaretComponent::caretColourId, colours::accent);
    setColour(juce::AlertWindow::backgroundColourId, juce::Colour(0xff1b1f2d));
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
    g.setColour(juce::Colour(0xff363e54));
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
    g.setColour(juce::Colour(0xff576487));
    g.fillEllipse(c.x - rc - 3, c.y - rc - 3, (rc + 3) * 2, (rc + 3) * 2);
    g.setColour(juce::Colour(0xff1e2331));
    g.fillEllipse(c.x - rc - 2, c.y - rc - 2, (rc + 2) * 2, (rc + 2) * 2);
    juce::ColourGradient cap(juce::Colour(0xff5d6c90), c.x - rc * 0.28f, c.y - rc * 0.54f,
                             juce::Colour(0xff11141e), c.x + rc * 0.9f, c.y + rc * 1.1f, true);
    cap.addColour(0.24, juce::Colour(0xff353e54));
    cap.addColour(0.62, juce::Colour(0xff1f2434));
    g.setGradientFill(cap);
    g.fillEllipse(c.x - rc, c.y - rc, rc * 2, rc * 2);
    g.setColour(juce::Colour(0xff6c7da6));
    g.drawEllipse(c.x - rc, c.y - rc, rc * 2, rc * 2, 1.0f);
    g.setColour(juce::Colours::white.withAlpha(0.06f));
    g.fillEllipse(c.x - rc * 0.62f, c.y - rc * 0.82f, rc * 1.1f, rc * 0.7f);

    // pointer
    const float ang = start + pos * (end - start);
    const auto p1 = c.getPointOnCircumference(rc * 0.20f, ang), p2 = c.getPointOnCircumference(rc * 0.92f, ang);
    const float pw = std::max(2.0f, r * 0.105f);
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.drawLine({ p1.translated(0.6f, 0.8f), p2.translated(0.6f, 0.8f) }, pw + 0.6f);
    g.setColour(enabled ? juce::Colour(0xfff4f6f8) : juce::Colour(0xff7788b3));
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
            g.setColour(juce::Colour(0xff101421));
            g.strokePath(tick, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        } else {
            g.setColour(juce::Colour(0xff121521));
            g.fillRoundedRectangle(box, 3.0f);
        }
        g.setColour(hi ? juce::Colour(0xff9fb7f0) : (on ? juce::Colour(0xffb2ccff) : juce::Colour(0xff4a5674)));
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
        gr = juce::ColourGradient(hi ? juce::Colour(0xff656b73) : juce::Colour(0xff445170), r.getX(), r.getY(),
                                  hi ? juce::Colour(0xff252d40) : juce::Colour(0xff1c2333), r.getX(), r.getBottom(), false);
        gr.addColour(0.6, hi ? juce::Colour(0xff303a52) : juce::Colour(0xff282f44));
    } else {
        gr = juce::ColourGradient(hi ? juce::Colour(0xff404a65) : juce::Colour(0xff373f55), r.getX(), r.getY(),
                                  hi ? juce::Colour(0xff222737) : juce::Colour(0xff181c28), r.getX(), r.getBottom(), false);
        gr.addColour(0.54, hi ? juce::Colour(0xff2b3244) : juce::Colour(0xff202434));
    }
    if (down) gr.multiplyOpacity(0.8f);
    g.setGradientFill(gr);
    g.fillRoundedRectangle(r, rad);
    g.setColour((primary ? juce::Colour(0xffb6bdc6) : juce::Colour(0xff5e6c90)).withAlpha(0.8f));
    g.drawLine(r.getX() + rad, r.getY() + 1.0f, r.getRight() - rad, r.getY() + 1.0f, 1.0f);
    g.setColour(primary ? juce::Colour(0xff9aa2ad) : (hi ? juce::Colour(0xff7e92c2) : juce::Colour(0xff444e69)));
    g.drawRoundedRectangle(r, rad, 1.0f);
}

void LookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& b, bool, bool) {
    const bool primary = b.getProperties()["primary"];
    juce::Colour c = b.getToggleState() ? juce::Colour(0xff10121d) : (primary ? juce::Colour(0xfff4f6f8) : juce::Colour(0xffb5ceff));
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
    juce::ColourGradient gr(juce::Colour(0xff181b27), 0, 0, juce::Colour(0xff242a3a), 0, (float) h, false);
    g.setGradientFill(gr);
    g.fillRoundedRectangle(r, 4.0f);
    g.setColour(juce::Colours::black.withAlpha(0.5f));
    g.drawLine(r.getX() + 4, r.getY() + 1.5f, r.getRight() - 4, r.getY() + 1.5f, 1.5f);
    g.setColour(box.hasKeyboardFocus(true) || box.isPopupActive() ? juce::Colour(0xffaeb4bc) : juce::Colour(0xff424c67));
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
    l->setColour(juce::Label::textColourId, juce::Colour(0xff98afe5));
    l->setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    l->setColour(juce::Label::outlineColourId, juce::Colours::transparentBlack);
    l->setColour(juce::TextEditor::backgroundColourId, colours::panel);
    return l;
}

void LookAndFeel::drawTooltip(juce::Graphics& g, const juce::String& text, int width, int height) {
    auto r = juce::Rectangle<float>(0, 0, (float) width, (float) height);
    g.setColour(juce::Colour(0xff202434));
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
    label.setColour(juce::Label::textColourId, juce::Colour(0xffa0b7ee));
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
static float sq(float x) { return x * x; }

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
    return c.getLocalBounds().toFloat().withTrimmedLeft(40).withTrimmedRight(12).withTrimmedTop(12).withTrimmedBottom(22);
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

    const int mode = (int) proc.apvts.getRawParameterValue("analyser")->load();
    if (mode < 2) {
        proc.engine.copyScope(bufPre.data(), bufPost.data(), kFft);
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
    // the screen
    juce::ColourGradient bg(juce::Colour(0xff0d131d), 0, full.getY(), juce::Colour(0xff070a10), 0, full.getBottom(), false);
    g.setGradientFill(bg);
    g.fillRoundedRectangle(full, 8.0f);
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.drawRoundedRectangle(full.reduced(0.5f), 8.0f, 1.2f);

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
        g.drawText((k > 0 ? "+" : "") + juce::String(juce::roundToInt(k * step)), juce::Rectangle<float>(2, y - 7, 34, 14), juce::Justification::centredRight);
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
        g.setColour(juce::Colour(0xff8796b0).withAlpha(0.16f));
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
        g.setColour(juce::Colour(0xfffff3e6));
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
                g.setColour(juce::Colour(0xff10141b));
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
        g.setColour(juce::Colour(0xee0b1018));
        g.fillRoundedRectangle(box, 5.0f);
        g.setColour(bandColour(info).withAlpha(0.8f));
        g.drawRoundedRectangle(box, 5.0f, 1.0f);
        g.setColour(colours::text);
        g.drawText(t, box, juce::Justification::centred);
    }
    if (proc.solo.load() >= 0) {
        g.setColour(colours::amber);
        g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
        g.drawText(U("ÉCOUTE DE LA BANDE ") + juce::String(proc.solo.load() + 1), juce::Rectangle<float>(a.getX() + 8, a.getY() + 4, 260, 16), juce::Justification::centredLeft);
    }
    g.setColour(colours::dim.withAlpha(0.9f));
    g.setFont(juce::Font(juce::FontOptions(10.5f)));
    g.drawText(U("Double-clic : ajouter une bande · Glisser : fréquence et gain · Molette : largeur · Alt + clic : écouter · Clic droit : options"),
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
static void styleText(juce::Label& l, float size, juce::Colour c, bool bold = false) {
    l.setFont(font(size, bold));
    l.setColour(juce::Label::textColourId, c);
    l.setInterceptsMouseClicks(false, false);
    l.setMinimumHorizontalScale(0.8f);
}

Content::Content(EqProcessor& p)
    : proc(p), display(p),
      output(p.apvts, "out", U("Sortie")), autoGain(p.apvts, "autogain", U("Gain auto (même volume)")),
      analyser(p.apvts, "analyser", U("Analyseur")), scale(p.apvts, "scale", U("Échelle de la courbe")) {
    addAndMakeVisible(display);
    display.onSelect = [this](int b) { select(b); };

    updateBtn.getProperties().set("style", "update");
    updateBtn.setClickingTogglesState(false);
    updateBtn.onClick = [this] { updateClicked(); };
    addAndMakeVisible(updateBtn);

    for (int b = 0; b < deq::kBands; ++b) {
        auto& btn = bandBtn[b];
        btn.setButtonText(juce::String(b + 1));
        btn.setColour(juce::TextButton::textColourOffId, bandColour(b));
        btn.setColour(juce::TextButton::textColourOnId, bandColour(b).brighter(0.3f));
        btn.setClickingTogglesState(false);
        btn.setTooltip(U("Afficher les réglages de la bande ") + juce::String(b + 1));
        btn.onClick = [this, b] { select(b); };
        addAndMakeVisible(btn);
        bandOn[b] = std::make_unique<Toggle>(p.apvts, EqProcessor::pid(b, "on"), "");
        bandOn[b]->button.setTooltip(U("Allumer / éteindre la bande ") + juce::String(b + 1));
        addAndMakeVisible(*bandOn[b]);

        auto& c = bc[b];
        const auto col = bandColour(b);
        c.type = std::make_unique<Choice>(p.apvts, EqProcessor::pid(b, "type"), U("Type"));
        c.slope = std::make_unique<Choice>(p.apvts, EqProcessor::pid(b, "slope"), U("Pente"));
        c.place = std::make_unique<Choice>(p.apvts, EqProcessor::pid(b, "place"), U("Placement"));
        c.freq = std::make_unique<Knob>(p.apvts, EqProcessor::pid(b, "freq"), U("Fréquence"), col);
        c.gain = std::make_unique<Knob>(p.apvts, EqProcessor::pid(b, "gain"), U("Gain"), col);
        c.q = std::make_unique<Knob>(p.apvts, EqProcessor::pid(b, "q"), U("Largeur (Q)"), col);
        c.dyn = std::make_unique<Knob>(p.apvts, EqProcessor::pid(b, "dyn"), U("Dynamique"), colours::teal);
        c.thr = std::make_unique<Knob>(p.apvts, EqProcessor::pid(b, "thr"), U("Seuil"), colours::teal);
        c.dyn->slider.setTooltip(U("0 = bande fixe. Négatif : la bande baisse quand ce qui passe dans sa zone dépasse le seuil "
                                   "(sifflantes, résonances). Positif : elle monte."));
        c.thr->slider.setTooltip(U("Niveau à partir duquel la bande dynamique agit"));
        c.place->box.setTooltip(U("Stéréo : les deux canaux. Mid : le centre (voix, basse). Side : les côtés (largeur)."));
        for (juce::Component* comp : { (juce::Component*) c.type.get(), (juce::Component*) c.slope.get(), (juce::Component*) c.place.get(),
                                       (juce::Component*) c.freq.get(), (juce::Component*) c.gain.get(), (juce::Component*) c.q.get(),
                                       (juce::Component*) c.dyn.get(), (juce::Component*) c.thr.get() })
            addChildComponent(comp);
    }

    listenBtn.setButtonText(U("Écouter la bande"));
    listenBtn.setClickingTogglesState(false);
    listenBtn.setTooltip(U("N'entendre que la zone de fréquences de cette bande, pour trouver une résonance (aussi : Alt + clic sur le point)"));
    listenBtn.onClick = [this] { proc.solo = proc.solo.load() == selected ? -1 : selected; };
    addAndMakeVisible(listenBtn);
    resetBandBtn.setButtonText(U("Remettre à zéro"));
    resetBandBtn.onClick = [this] {
        for (auto [w, v] : { std::pair<const char*, float> { "gain", 0.0f }, { "dyn", 0.0f }, { "place", 0.0f } })
            if (auto* q = proc.apvts.getParameter(EqProcessor::pid(selected, w))) { q->beginChangeGesture(); q->setValueNotifyingHost(q->convertTo0to1(v)); q->endChangeGesture(); }
    };
    addAndMakeVisible(resetBandBtn);
    styleText(bandInfo, 11.5f, colours::muted);
    addAndMakeVisible(bandInfo);

    addAndMakeVisible(output);
    autoGain.button.setTooltip(U("Compense le volume quand vous montez ou baissez des bandes : vous comparez à volume égal, sans vous tromper"));
    addAndMakeVisible(autoGain);
    addAndMakeVisible(analyser);
    addAndMakeVisible(scale);
    styleText(meter, 12.0f, colours::muted);
    meter.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(meter);

    select(juce::jlimit(0, deq::kBands - 1, proc.selectedBand.load()));
    refreshUpdateButton();
    startTimerHz(30);
}

Content::~Content() { stopTimer(); }

void Content::select(int b) {
    selected = juce::jlimit(0, deq::kBands - 1, b);
    proc.selectedBand = selected;
    for (int i = 0; i < deq::kBands; ++i) {
        auto& c = bc[i];
        const bool v = i == selected;
        for (juce::Component* comp : { (juce::Component*) c.type.get(), (juce::Component*) c.place.get(), (juce::Component*) c.freq.get(),
                                       (juce::Component*) c.q.get() })
            comp->setVisible(v);
        bandBtn[i].setToggleState(v, juce::dontSendNotification);
    }
    shownType = -1;
    refreshBandPanel();
    repaint();
}

void Content::refreshBandPanel() {
    const auto p = proc.currentParams();
    const auto& b = p.band[selected];
    auto& c = bc[selected];
    if (b.type != shownType) {
        shownType = b.type;
        const bool cut = b.type == deq::LowCut || b.type == deq::HighCut;
        c.slope->setVisible(cut);
        c.gain->setVisible(hasGain(b.type));
        c.dyn->setVisible(hasGain(b.type));
        c.thr->setVisible(hasGain(b.type));
        for (int i = 0; i < deq::kBands; ++i) if (i != selected) { bc[i].slope->setVisible(false); bc[i].gain->setVisible(false);
                                                                  bc[i].dyn->setVisible(false); bc[i].thr->setVisible(false); }
        resized();
    }
    listenBtn.setToggleState(proc.solo.load() == selected, juce::dontSendNotification);
    listenBtn.setEnabled(b.on);
    juce::String info;
    if (! b.on) info = U("Bande éteinte : allumez-la (interrupteur ou clic sur son point).");
    else if (deq::isDynamic(b)) {
        const float now = proc.engine.dynamicOffsetDb(selected);
        info = U("Dynamique : ") + (std::abs(now) < 0.05f ? U("au repos") : dbLabel(now) + U(" en ce moment"));
    } else if (b.type == deq::LowCut || b.type == deq::HighCut) info = U("Coupe ") + juce::String(deq::slopeOrder(b.slope) * 6) + U(" dB/oct à ") + hzLabel(b.freq) + ".";
    else info = U("Filtre analogique assorti : même forme qu'en analogique jusqu'à 20 kHz, sans latence.");
    bandInfo.setText(info, juce::dontSendNotification);
}

void Content::timerCallback() {
    display.refresh();
    refreshBandPanel();
    repaint(rBands);
    const float pk = proc.engine.outputPeak();
    if (pk >= meterPeak || --meterHold <= 0) { meterPeak = pk; meterHold = 45; }
    const float db = juce::Decibels::gainToDecibels(meterPeak, -120.0f);
    juce::String t = U("Crête de sortie : ") + (meterPeak > 0.0f ? decimal(db, 1) + U(" dBFS") : U("—"));
    if (proc.apvts.getRawParameterValue("autogain")->load() > 0.5f) t += U("\nGain auto : ") + dbLabel(proc.engine.appliedAutoGainDb());
    meter.setText(t, juce::dontSendNotification);
    meter.setColour(juce::Label::textColourId, db > -0.1f ? colours::red : colours::muted);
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
            .withTitle(U("Installation de Diagnostic Musique EQ v") + i.latestVersion)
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
            .withTitle(U("Diagnostic Musique EQ v") + i.latestVersion + U(" est disponible"))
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
    m.addSectionHeader(U("Diagnostic Musique EQ v") + Updater::currentVersion());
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
    juce::ColourGradient gr(juce::Colour(0xff2a3041), r.getX(), r.getY(), juce::Colour(0xff212635), r.getRight(), r.getBottom(), false);
    gr.addColour(0.09, juce::Colour(0xff202433));
    gr.addColour(0.60, juce::Colour(0xff191d2a));
    g.setGradientFill(gr);
    g.fillRoundedRectangle(r, rad);
    g.setTiledImageFill(brushedTexture(), 0, 0, 1.0f);
    g.fillRoundedRectangle(r, rad);
    g.setColour(colours::bevel.withAlpha(0.9f));
    g.drawLine(r.getX() + rad, r.getY() + 1.0f, r.getRight() - rad, r.getY() + 1.0f, 1.0f);
    g.setColour(juce::Colour(0xff0e111a));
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
        g.setColour(juce::Colour(0xff879cce).withAlpha(0.85f));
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
    juce::ColourGradient bg(juce::Colour(0xff1c2433), 0, 0, juce::Colour(0xff161d29), W, H, false);
    bg.addColour(0.48, juce::Colour(0xff0e131b));
    g.setGradientFill(bg);
    g.fillAll();

    // ---- header
    const float hh = (float) headerH;
    juce::ColourGradient hg(juce::Colour(0xff2a3446), 0, 0, juce::Colour(0xff151b26), 0, hh, false);
    hg.addColour(0.24, juce::Colour(0xff1f2736));
    g.setGradientFill(hg);
    g.fillRect(0.0f, 0.0f, W, hh);
    g.setTiledImageFill(brushedTexture(), 0, 0, 1.0f);
    g.fillRect(0.0f, 0.0f, W, hh);
    g.setColour(juce::Colour(0xff67758e).withAlpha(0.8f));
    g.drawHorizontalLine(0, 0, W);
    g.setColour(juce::Colour(0xff3f4b60));
    g.drawHorizontalLine(headerH - 1, 0, W);
    drawScrew(g, { 9.0f, 9.0f }, 3.0f, 0.6f);
    drawScrew(g, { 9.0f, hh - 9.0f }, 3.0f, 2.1f);
    drawScrew(g, { W - 9.0f, 9.0f }, 3.0f, 1.2f);
    drawScrew(g, { W - 9.0f, hh - 9.0f }, 3.0f, 0.2f);

    const auto lf = font(23.0f, true).withExtraKerningFactor(-0.02f);
    const juce::String a = U("Diagnostic Musique "), b = U("EQ");
    const float aw = juce::GlyphArrangement::getStringWidth(lf, a);
    const float bw = juce::GlyphArrangement::getStringWidth(lf, b);
    g.setFont(lf);
    g.setColour(juce::Colours::black.withAlpha(0.7f));
    g.drawText(a + b, 25, 6, (int) (aw + bw) + 8, 30, juce::Justification::centredLeft);
    g.setColour(juce::Colour(0xfff6f7f8));
    g.drawText(a, 24, 5, (int) aw + 4, 30, juce::Justification::centredLeft);
    {
        juce::ColourGradient sg(juce::Colour(0xffffd9b0), 0, 8, juce::Colour(0xffb27443), 0, 32, false);
        g.setGradientFill(sg);
        g.drawText(b, 24 + (int) aw, 5, (int) bw + 4, 30, juce::Justification::centredLeft);
    }
    {   // the mark: a curve with three band points
        const float mx = 24 + aw + bw + 16, my = 21.0f, mw = 70.0f;
        juce::Path c;
        for (int i = 0; i <= 40; ++i) {
            const float t = (float) i / 40.0f;
            const float y = my - 7.0f * std::exp(-sq((t - 0.3f) * 7.0f)) + 6.0f * std::exp(-sq((t - 0.72f) * 8.0f)) - 4.0f * t * t;
            if (i == 0) c.startNewSubPath(mx + mw * t, y); else c.lineTo(mx + mw * t, y);
        }
        g.setColour(colours::accent.withAlpha(0.3f));
        g.strokePath(c, juce::PathStrokeType(4.0f));
        g.setColour(juce::Colour(0xfffff3e6));
        g.strokePath(c, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const float px[3] = { 0.3f, 0.72f, 0.95f };
        for (int i = 0; i < 3; ++i) {
            const float t = px[i];
            const float y = my - 7.0f * std::exp(-sq((t - 0.3f) * 7.0f)) + 6.0f * std::exp(-sq((t - 0.72f) * 8.0f)) - 4.0f * t * t;
            g.setColour(bandColour(i * 3 + 1));
            g.fillEllipse(mx + mw * t - 3.0f, y - 3.0f, 6.0f, 6.0f);
        }
    }
    g.setColour(juce::Colour(0xffb8c2d2));
    g.setFont(spaced(9.0f, 0.13f));
    g.drawText(U("ÉGALISEUR PARAMÉTRIQUE · DYNAMIQUE · STÉRÉO M/S"), 25, 34, 360, 12, juce::Justification::centredLeft);
    g.setFont(font(9.5f));
    const float mbw = juce::GlyphArrangement::getStringWidth(font(9.5f), "Made By ");
    g.setColour(juce::Colour(0xff8a93a3));
    g.drawText("Made By ", 25, 47, 60, 12, juce::Justification::centredLeft);
    g.setColour(juce::Colour(0xffe6d3c0));
    g.setFont(font(9.5f, true));
    g.drawText("Diagnostic Music (Khus)", 25 + (int) mbw, 47, 200, 12, juce::Justification::centredLeft);

    // ---- the geometric band
    const float by = hh, bh = (float) bandH;
    g.setColour(juce::Colour(0xff0e131b));
    g.fillRect(0.0f, by, W, bh);
    drawMotifBand(g, { 0.0f, by + 3.0f, W, bh - 6.0f }, 0.22f);
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.drawHorizontalLine(headerH + bandH - 1, 0, W);

    // ---- plates
    drawPlate(g, rCurve, U("COURBE"), U("ANALYSEUR · 8 BANDES · FILTRES ANALOGIQUES ASSORTIS · SANS LATENCE"));
    drawPlate(g, rBands, U("BANDES"), U("CLIC : RÉGLER"));
    const auto p = proc.currentParams();
    drawPlate(g, rBand, U("BANDE ") + juce::String(selected + 1), p.band[selected].on ? U("ALLUMÉE") : U("ÉTEINTE"));
    drawPlate(g, rOut, U("SORTIE"), {});
    {   // the selected band's colour next to its title
        const auto col = bandColour(selected);
        g.setColour(col);
        g.fillRoundedRectangle((float) rBand.getX() + 14.0f, (float) rBand.getY() + 8.0f, 3.0f, 16.0f, 1.5f);
    }

    // band cells: type and frequency under each button
    for (int i = 0; i < deq::kBands; ++i) {
        const auto r = bandBtn[i].getBounds();
        const auto& bp = p.band[i];
        g.setColour(bp.on ? bandColour(i) : colours::dim.withAlpha(0.6f));
        g.fillRoundedRectangle((float) r.getX() + 4.0f, (float) r.getBottom() + 2.0f, (float) r.getWidth() - 8.0f, 2.5f, 1.0f);
        g.setColour(bp.on ? colours::text : colours::dim);
        g.setFont(font(10.5f, i == selected));
        g.drawText(U(kTypeShort[bp.type]), r.getX() - 4, r.getBottom() + 26, r.getWidth() + 8, 13, juce::Justification::centred, true);
        g.setColour(bp.on ? colours::muted : colours::dim.withAlpha(0.7f));
        g.drawText(hzLabel(bp.freq), r.getX() - 4, r.getBottom() + 39, r.getWidth() + 8, 13, juce::Justification::centred, true);
    }

    // ---- footer
    const float fy = H - (float) footerH;
    g.setColour(juce::Colour(0xff0b1017));
    g.fillRect(0.0f, fy, W, (float) footerH);
    g.setColour(juce::Colours::white.withAlpha(0.06f));
    g.drawHorizontalLine((int) fy, 0, W);
    g.setFont(font(10.5f));
    g.setColour(colours::dim);
    g.drawText(U("Diagnostic Musique EQ  ·  v") + Updater::currentVersion(), 14, (int) fy, 260, footerH, juce::Justification::centredLeft);
    g.drawText(U("Filtres assortis à l'analogique (Vicanek), réglages lissés : aucun clic, aucune latence"),
               (int) W / 2 - 300, (int) fy, 600, footerH, juce::Justification::centred);
    g.drawText(U("Latence 0 ms"), (int) W - 274, (int) fy, 260, footerH, juce::Justification::centredRight);
}

void Content::resized() {
    updateBtn.setBounds(getWidth() - 236, 15, 212, 36);
    const int top = headerH + bandH + 10;
    rCurve = { 14, top, getWidth() - 28, 400 };
    display.setBounds(rCurve.getX() + 12, rCurve.getY() + titleH + 4, rCurve.getWidth() - 24, rCurve.getHeight() - titleH - 16);

    const int y2 = rCurve.getBottom() + 10, h2 = getHeight() - footerH - 10 - y2;
    rBands = { 14, y2, 300, h2 };
    rBand = { rBands.getRight() + 12, y2, 590, h2 };
    rOut = { rBand.getRight() + 12, y2, getWidth() - 14 - rBand.getRight() - 12, h2 };

    // band cells: 2 rows of 4
    const int cw = 66, gx = rBands.getX() + 14, gy = rBands.getY() + titleH + 8;
    for (int i = 0; i < deq::kBands; ++i) {
        const int x = gx + (i % 4) * (cw + 4), y = gy + (i / 4) * 100;
        bandBtn[i].setBounds(x + 8, y, cw - 16, 30);
        bandOn[i]->setBounds(x + 13, y + 36, 40, 18);
    }

    // the selected band's controls
    const int bx = rBand.getX() + 12, by = rBand.getY() + titleH + 8;
    for (int i = 0; i < deq::kBands; ++i) {
        auto& c = bc[i];
        c.type->setBounds(bx, by, 150, 44);
        c.slope->setBounds(bx + 160, by, 110, 44);
        c.place->setBounds(bx + 280, by, 140, 44);
        const int ky = by + 56, kw = 88, kh = 104;
        c.freq->setBounds(bx, ky, kw, kh);
        c.gain->setBounds(bx + kw + 4, ky, kw, kh);
        c.q->setBounds(bx + 2 * (kw + 4), ky, kw, kh);
        c.dyn->setBounds(bx + 3 * (kw + 4) + 8, ky, kw, kh);
        c.thr->setBounds(bx + 4 * (kw + 4) + 8, ky, kw, kh);
    }
    listenBtn.setBounds(bx + 430, by + 16, 136, 28);
    resetBandBtn.setBounds(rBand.getRight() - 12 - 96, by + 56 + 40, 96, 28);
    bandInfo.setBounds(bx, rBand.getBottom() - 30, rBand.getWidth() - 24, 18);

    const int ox = rOut.getX() + 14, oy = rOut.getY() + titleH + 6, ow = rOut.getWidth() - 28;
    output.setBounds(ox, oy, 92, 104);
    meter.setBounds(ox + 96, oy + 20, ow - 96, 44);
    autoGain.setBounds(ox, oy + 110, ow, 22);
    analyser.setBounds(ox, oy + 138, (ow - 8) / 2, 44);
    scale.setBounds(ox + (ow - 8) / 2 + 8, oy + 138, (ow - 8) / 2, 44);
}

// ============================================================================ editor
EqEditor::EqEditor(EqProcessor& p) : AudioProcessorEditor(p), content(p) {
    setLookAndFeel(&lnf);
    content.setLookAndFeel(&lnf);
    addAndMakeVisible(content);
    content.setBounds(0, 0, baseW, baseH);
    setResizable(true, true);
    setResizeLimits(baseW * 5 / 10, baseH * 5 / 10, baseW * 3 / 2, baseH * 3 / 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio((double) baseW / baseH);
    float s = 0.85f;
    if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) {
        const auto area = display->userArea;
        s = juce::jmin(s, (float) area.getWidth() * 0.95f / (float) baseW, (float) (area.getHeight() - 60) * 0.95f / (float) baseH);
    }
    s = juce::jmax(0.5f, s);
    setSize(juce::roundToInt((float) baseW * s), juce::roundToInt((float) baseH * s));
}

EqEditor::~EqEditor() {
    content.setLookAndFeel(nullptr);
    setLookAndFeel(nullptr);
}

void EqEditor::resized() {
    content.setTransform(juce::AffineTransform::scale((float) getWidth() / (float) baseW));
}
