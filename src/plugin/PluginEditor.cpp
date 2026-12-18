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
// very fine grain over the dark surfaces (plain memory image: no GPU resource kept in a static)
static const juce::Image& grainTexture() {
    static const juce::Image img = [] {
        juce::Image im(juce::Image::ARGB, 128, 128, true, juce::SoftwareImageType());
        juce::Random rnd(77);
        for (int y = 0; y < im.getHeight(); ++y)
            for (int x = 0; x < im.getWidth(); ++x) {
                const float n = rnd.nextFloat();
                const auto a = (juce::uint8) (n * 9.0f);
                im.setPixelAt(x, y, n > 0.5f ? juce::Colour::fromRGBA(255, 255, 255, a) : juce::Colour::fromRGBA(0, 0, 0, (juce::uint8) (a + 4)));
            }
        return im;
    }();
    return img;
}

static void drawLed(juce::Graphics& g, juce::Point<float> c, float r, juce::Colour col, bool lit) {
    if (lit) {
        g.setColour(col.withAlpha(0.25f));
        g.fillEllipse(c.x - r * 2.4f, c.y - r * 2.4f, r * 4.8f, r * 4.8f);
        g.setColour(col);
    } else {
        g.setColour(juce::Colour(0xff3a4450));
    }
    g.fillEllipse(c.x - r, c.y - r, 2 * r, 2 * r);
    g.setColour(juce::Colours::white.withAlpha(lit ? 0.55f : 0.12f));
    g.fillEllipse(c.x - r * 0.45f, c.y - r * 0.6f, r * 0.7f, r * 0.55f);
}

// a dark glass screen with a soft border
static void drawScreen(juce::Graphics& g, juce::Rectangle<float> r, float rad = 8.0f) {
    juce::ColourGradient gl(juce::Colour(0xff0d1116), r.getX(), r.getY(), juce::Colour(0xff080a0d), r.getX(), r.getBottom(), false);
    g.setGradientFill(gl);
    g.fillRoundedRectangle(r, rad);
    g.setColour(juce::Colours::black.withAlpha(0.7f));
    g.drawRoundedRectangle(r.reduced(0.5f), rad, 1.2f);
    g.setColour(juce::Colours::white.withAlpha(0.05f));
    g.drawLine(r.getX() + rad, r.getBottom() + 0.5f, r.getRight() - rad, r.getBottom() + 0.5f, 1.0f);
}

// ============================================================================ LookAndFeel
LookAndFeel::LookAndFeel() {
#if JUCE_WINDOWS
    setDefaultSansSerifTypefaceName("Segoe UI");
#endif
    setColour(juce::Slider::textBoxTextColourId, juce::Colour(0xffcfe0f0));
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::rotarySliderFillColourId, colours::accent);
    setColour(juce::Label::textColourId, colours::text);
    setColour(juce::ComboBox::backgroundColourId, colours::panel);
    setColour(juce::ComboBox::outlineColourId, colours::border);
    setColour(juce::ComboBox::textColourId, colours::text);
    setColour(juce::ComboBox::arrowColourId, colours::accent);
    setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xff171c22));
    setColour(juce::PopupMenu::textColourId, colours::text);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, colours::accent2.withAlpha(0.85f));
    setColour(juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour(juce::PopupMenu::headerTextColourId, colours::accent);
    setColour(juce::TextButton::buttonColourId, colours::panelHi);
    setColour(juce::TextButton::textColourOffId, juce::Colour(0xffdbe5ef));
    setColour(juce::TextButton::textColourOnId, juce::Colours::white);
    setColour(juce::ToggleButton::textColourId, colours::muted);
    setColour(juce::TextEditor::backgroundColourId, colours::panel);
    setColour(juce::TextEditor::textColourId, colours::text);
    setColour(juce::TextEditor::highlightColourId, colours::accent.withAlpha(0.4f));
    setColour(juce::CaretComponent::caretColourId, colours::accent);
    setColour(juce::AlertWindow::backgroundColourId, juce::Colour(0xff171c22));
    setColour(juce::AlertWindow::textColourId, colours::text);
    setColour(juce::AlertWindow::outlineColourId, colours::border);
    setColour(juce::TooltipWindow::textColourId, colours::text);
}

// A large, flat, dark knob in a glowing arc: the value arc (blue, from the centre when the range is
// bipolar) runs over a dark track; the knob itself has a soft dome and a bright pointer.
void LookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end,
                                   juce::Slider& s) {
    const auto bounds = juce::Rectangle<float>((float) x, (float) y, (float) w, (float) h);
    const float r = std::min(bounds.getWidth(), bounds.getHeight()) * 0.5f - 2.0f;
    if (r < 6) return;
    const auto c = bounds.getCentre();
    const bool enabled = s.isEnabled();
    const bool big = s.getProperties()["big"];
    const juce::Colour acc = s.findColour(juce::Slider::rotarySliderFillColourId);

    // track
    const float ringR = r * 0.88f, ringW = std::max(3.0f, r * (big ? 0.085f : 0.11f));
    juce::Path track;
    track.addCentredArc(c.x, c.y, ringR, ringR, 0.0f, start, end, true);
    g.setColour(juce::Colour(0xff0a0d11));
    g.strokePath(track, juce::PathStrokeType(ringW + 2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(juce::Colour(0xff222a34));
    g.strokePath(track, juce::PathStrokeType(ringW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    // value arc with glow
    const auto range = s.getRange();
    const bool bipolar = range.getStart() < 0 && range.getEnd() > 0;
    const float from = bipolar ? start + (end - start) * (float) s.valueToProportionOfLength(0.0) : start;
    const float to = start + pos * (end - start);
    if (std::abs(to - from) > 0.002f) {
        juce::Path val;
        val.addCentredArc(c.x, c.y, ringR, ringR, 0.0f, std::min(from, to), std::max(from, to), true);
        const auto hi = enabled ? acc : acc.withSaturation(0.1f).withAlpha(0.35f);
        const auto lo = enabled ? colours::accent2 : hi;
        if (enabled) {
            g.setColour(hi.withAlpha(0.18f));
            g.strokePath(val, juce::PathStrokeType(ringW + (big ? 9.0f : 6.0f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour(hi.withAlpha(0.28f));
            g.strokePath(val, juce::PathStrokeType(ringW + 3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        juce::ColourGradient vg(lo, c.x - ringR, c.y + ringR, hi, c.x + ringR, c.y - ringR, false);
        g.setGradientFill(vg);
        g.strokePath(val, juce::PathStrokeType(ringW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    // fine scale marks outside the knob
    const int ticks = big ? 20 : 10;
    for (int i = 0; i <= ticks; ++i) {
        const float a = start + (end - start) * (float) i / (float) ticks;
        const bool major = i == 0 || i == ticks || i == ticks / 2;
        g.setColour(juce::Colour(0xff5c6978).withAlpha(enabled ? (major ? 0.9f : 0.5f) : 0.25f));
        const auto p = c.getPointOnCircumference(r * 0.745f, a);
        const float d = major ? 1.3f : 0.9f;
        g.fillEllipse(p.x - d, p.y - d, d * 2, d * 2);
    }

    // knob: shadow, rim, dome
    const float rb = r * 0.64f;
    for (int i = 0; i < 4; ++i) {
        const float e = rb * (1.02f + 0.05f * (float) i);
        g.setColour(juce::Colours::black.withAlpha(0.18f - 0.035f * (float) i));
        g.fillEllipse(c.x - e, c.y - e + rb * 0.12f, e * 2, e * 2);
    }
    juce::ColourGradient rim(juce::Colour(0xff4a5664), c.x, c.y - rb, juce::Colour(0xff0b0e12), c.x, c.y + rb, false);
    g.setGradientFill(rim);
    g.fillEllipse(c.x - rb, c.y - rb, rb * 2, rb * 2);
    const float rf = rb * 0.90f;
    juce::ColourGradient face(juce::Colour(0xff2e3742), c.x - rf * 0.35f, c.y - rf * 0.6f, juce::Colour(0xff12161b), c.x + rf * 0.5f, c.y + rf, true);
    face.addColour(0.55, juce::Colour(0xff1b2129));
    g.setGradientFill(face);
    g.fillEllipse(c.x - rf, c.y - rf, rf * 2, rf * 2);
    for (int k = 1; k <= 5; ++k) {   // brushed concentric finish
        const float rr = rf * (float) k / 6.0f;
        g.setColour(juce::Colours::white.withAlpha(0.022f));
        g.drawEllipse(c.x - rr, c.y - rr, rr * 2, rr * 2, 0.7f);
    }
    juce::ColourGradient spec(juce::Colours::white.withAlpha(0.13f), c.x, c.y - rf, juce::Colours::white.withAlpha(0.0f), c.x, c.y, false);
    g.setGradientFill(spec);
    g.fillEllipse(c.x - rf * 0.78f, c.y - rf * 0.95f, rf * 1.56f, rf * 1.05f);
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.drawEllipse(c.x - rb, c.y - rb, rb * 2, rb * 2, 1.0f);

    // pointer
    const float ang = start + pos * (end - start);
    const auto p1 = c.getPointOnCircumference(rf * 0.42f, ang), p2 = c.getPointOnCircumference(rf * 0.88f, ang);
    const float pw = std::max(2.0f, r * (big ? 0.05f : 0.065f));
    if (enabled) {
        g.setColour(acc.withAlpha(0.35f));
        g.drawLine({ p1, p2 }, pw + 3.5f);
    }
    g.setColour(enabled ? juce::Colour(0xfff2f9ff) : juce::Colour(0xff6c7784));
    g.drawLine({ p1, p2 }, pw);
    if (!enabled) {
        g.setColour(colours::bg.withAlpha(0.35f));
        g.fillEllipse(c.x - r, c.y - r, r * 2, r * 2);
    }
}

void LookAndFeel::drawToggleButton(juce::Graphics& g, juce::ToggleButton& b, bool hi, bool) {
    const auto style = b.getProperties()["style"].toString();
    const bool on = b.getToggleState();
    auto r = b.getLocalBounds().toFloat();
    if (style == "chip") {
        r = r.reduced(0.5f);
        juce::ColourGradient gr(on ? juce::Colour(0xff163049) : juce::Colour(0xff1e252e), r.getX(), r.getY(),
                                on ? juce::Colour(0xff10233a) : juce::Colour(0xff161b21), r.getX(), r.getBottom(), false);
        g.setGradientFill(gr);
        g.fillRoundedRectangle(r, 6.0f);
        g.setColour(on ? colours::accent.withAlpha(0.75f) : (hi ? colours::bevel : colours::border));
        g.drawRoundedRectangle(r, 6.0f, 1.0f);
        drawLed(g, { r.getX() + 12.0f, r.getCentreY() }, 3.4f, colours::accent, on);
        g.setColour(on ? juce::Colour(0xffd9f2ff) : colours::muted);
        g.setFont(font(12.0f));
        g.drawFittedText(b.getButtonText(), r.withTrimmedLeft(23).withTrimmedRight(4).toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
        return;
    }
    // pill / power: a small switch with a blue light when on, text on its right
    const float th = std::min(r.getHeight() - 4.0f, 16.0f);
    const juce::Rectangle<float> t(r.getX() + 1.0f, r.getCentreY() - th * 0.5f, th * 1.9f, th);
    g.setColour(on ? juce::Colour(0xff15385a) : juce::Colour(0xff0d1116));
    g.fillRoundedRectangle(t, th * 0.5f);
    g.setColour(on ? colours::accent.withAlpha(0.8f) : (hi ? colours::bevel : colours::border));
    g.drawRoundedRectangle(t, th * 0.5f, 1.0f);
    const float br = th - 5.0f;
    const float bx = on ? t.getRight() - br - 2.5f : t.getX() + 2.5f;
    const juce::Rectangle<float> ball(bx, t.getCentreY() - br * 0.5f, br, br);
    if (on) {
        g.setColour(colours::accent.withAlpha(0.3f));
        g.fillEllipse(ball.expanded(3.0f));
    }
    juce::ColourGradient bg(on ? juce::Colour(0xffbfeaff) : juce::Colour(0xff8e9aa8), ball.getX(), ball.getY(),
                            on ? colours::accent : juce::Colour(0xff3c4652), ball.getX(), ball.getBottom(), false);
    g.setGradientFill(bg);
    g.fillEllipse(ball);
    if (b.getButtonText().isNotEmpty()) {
        g.setColour(on ? colours::text : colours::dim);
        g.setFont(font(style == "power" ? 11.5f : 12.0f));
        g.drawText(b.getButtonText(), r.withTrimmedLeft(t.getWidth() + 7.0f), juce::Justification::centredLeft, true);
    }
}

void LookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool hi, bool down) {
    auto r = b.getLocalBounds().toFloat().reduced(0.5f);
    const auto style = b.getProperties()["style"].toString();
    if (style == "tab") {   // page tab: lit blue underline and soft glow when selected
        const bool sel = b.getToggleState();
        juce::ColourGradient gr(sel ? juce::Colour(0xff1a3550) : juce::Colour(0xff1a2027), r.getX(), r.getY(),
                                sel ? juce::Colour(0xff10202f) : juce::Colour(0xff13181d), r.getX(), r.getBottom(), false);
        g.setGradientFill(gr);
        g.fillRoundedRectangle(r, 6.0f);
        g.setColour(sel ? colours::accent.withAlpha(0.7f) : (hi ? colours::bevel : colours::border));
        g.drawRoundedRectangle(r, 6.0f, 1.0f);
        if (sel) {
            const auto u = juce::Rectangle<float>(r.getX() + 12.0f, r.getBottom() - 3.5f, r.getWidth() - 24.0f, 2.5f);
            g.setColour(colours::accent.withAlpha(0.35f));
            g.fillRoundedRectangle(u.expanded(2.0f, 1.5f), 2.0f);
            g.setColour(colours::accent);
            g.fillRoundedRectangle(u, 1.25f);
        }
        return;
    }
    const bool primary = b.getProperties()["primary"];
    if (down) r = r.translated(0, 0.6f);
    juce::ColourGradient gr;
    if (primary || b.getToggleState())
        gr = juce::ColourGradient(hi ? juce::Colour(0xff2a8ee8) : juce::Colour(0xff2378cf), r.getX(), r.getY(),
                                  hi ? juce::Colour(0xff1c55b8) : juce::Colour(0xff17479c), r.getX(), r.getBottom(), false);
    else
        gr = juce::ColourGradient(hi ? juce::Colour(0xff2a333e) : juce::Colour(0xff232a33), r.getX(), r.getY(),
                                  hi ? juce::Colour(0xff1b2129) : juce::Colour(0xff161b21), r.getX(), r.getBottom(), false);
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.fillRoundedRectangle(r.translated(0, 1.2f), 6.0f);
    g.setGradientFill(gr);
    g.fillRoundedRectangle(r, 6.0f);
    g.setColour((primary || b.getToggleState()) ? juce::Colour(0xff6cc8ff).withAlpha(0.8f) : (hi ? colours::bevel : colours::border));
    g.drawRoundedRectangle(r, 6.0f, 1.0f);
    g.setColour(juce::Colours::white.withAlpha(0.06f));
    g.drawLine(r.getX() + 6, r.getY() + 1.0f, r.getRight() - 6, r.getY() + 1.0f, 1.0f);
}

void LookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& b, bool, bool) {
    const auto style = b.getProperties()["style"].toString();
    const bool primary = b.getProperties()["primary"];
    const float size = b.getProperties().contains("fontSize") ? (float) b.getProperties()["fontSize"] : 12.5f;
    if (style == "tab") {
        g.setFont(spaced(size, 0.12f, true));
        g.setColour(b.getToggleState() ? juce::Colour(0xffe6f6ff) : colours::muted);
    } else {
        g.setFont(font(size, primary));
        g.setColour((primary || b.getToggleState()) ? juce::Colours::white : juce::Colour(0xffdbe5ef));
    }
    if (!b.isEnabled()) g.setColour(colours::dim);
    g.drawFittedText(b.getButtonText(), b.getLocalBounds().reduced(6, 0), juce::Justification::centred, 1, 0.8f);
}

void LookAndFeel::drawComboBox(juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) {
    auto r = juce::Rectangle<float>(0, 0, (float) w, (float) h).reduced(0.5f);
    juce::ColourGradient gr(juce::Colour(0xff0e1217), 0, 0, juce::Colour(0xff151b22), 0, (float) h, false);
    g.setGradientFill(gr);
    g.fillRoundedRectangle(r, 5.0f);
    g.setColour(box.hasKeyboardFocus(true) || box.isPopupActive() ? colours::accent.withAlpha(0.8f) : colours::border);
    g.drawRoundedRectangle(r, 5.0f, 1.0f);
    juce::Path arrow;
    const float ax = (float) w - 12.0f, ay = (float) h * 0.5f;
    arrow.startNewSubPath(ax - 4.0f, ay - 2.0f);
    arrow.lineTo(ax, ay + 2.2f);
    arrow.lineTo(ax + 4.0f, ay - 2.0f);
    g.setColour(box.isEnabled() ? colours::accent : colours::dim);
    g.strokePath(arrow, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void LookAndFeel::positionComboBoxText(juce::ComboBox& box, juce::Label& label) {
    label.setBounds(4, 0, box.getWidth() - 22, box.getHeight());
    label.setFont(getComboBoxFont(box));
}

juce::Label* LookAndFeel::createSliderTextBox(juce::Slider& s) {
    auto* l = LookAndFeel_V4::createSliderTextBox(s);
    const bool big = s.getProperties()["big"];
    l->setFont(font(big ? 13.5f : 11.5f, big));
    l->setColour(juce::Label::textColourId, s.findColour(juce::Slider::textBoxTextColourId));
    l->setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    l->setColour(juce::Label::outlineColourId, juce::Colours::transparentBlack);
    l->setColour(juce::TextEditor::backgroundColourId, colours::panel);
    return l;
}

void LookAndFeel::drawTooltip(juce::Graphics& g, const juce::String& text, int width, int height) {
    auto r = juce::Rectangle<float>(0, 0, (float) width, (float) height);
    g.setColour(juce::Colour(0xff171c22));
    g.fillRoundedRectangle(r, 5.0f);
    g.setColour(colours::accent.withAlpha(0.5f));
    g.drawRoundedRectangle(r.reduced(0.5f), 5.0f, 1.0f);
    juce::AttributedString s;
    s.append(text, font(13.0f), colours::text);
    juce::TextLayout tl;
    tl.createLayoutWithBalancedLineLengths(s, (float) width - 18.0f);
    tl.draw(g, r.reduced(9, 5));
}

void LookAndFeel::drawPopupMenuBackground(juce::Graphics& g, int width, int height) {
    g.fillAll(juce::Colour(0xff171c22));
    g.setColour(colours::border);
    g.drawRect(0, 0, width, height);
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
    label.setColour(juce::Label::textColourId, juce::Colour(0xffb8c4d2));
    label.setInterceptsMouseClicks(false, false);
    label.setMinimumHorizontalScale(0.7f);
    addAndMakeVisible(label);
    att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(s, id, slider);
    if (auto* p = s.getParameter(id)) slider.setDoubleClickReturnValue(true, p->convertFrom0to1(p->getDefaultValue()));
    // Ctrl (or Alt / Cmd) + drag: fine adjustment
    slider.setVelocityModeParameters(0.25, 1, 0.0, true, juce::ModifierKeys::ctrlAltCommandModifiers);
}

void Knob::resized() {
    auto r = getLocalBounds();
    const int lh = big ? 18 : (small ? 14 : 15), th = big ? 20 : (small ? 14 : 15);
    label.setFont(big ? spaced(12.0f, 0.08f, true) : font(small ? 11.0f : 11.5f));
    label.setColour(juce::Label::textColourId, big ? juce::Colour(0xffd6e6f5) : juce::Colour(0xffb8c4d2));
    label.setBounds(r.removeFromTop(lh).expanded(6, 0));
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, r.getWidth() + 10, th);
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
    label.setFont(spaced(10.0f, 0.06f, true));
    label.setColour(juce::Label::textColourId, colours::dim);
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
        g.setColour(juce::Colour(0xff0a0d11));
        g.fillRoundedRectangle(bar, 3);
        g.setColour(colours::border);
        g.drawRoundedRectangle(bar, 3, 1.0f);
        const float v = juce::jlimit(0.0f, 1.0f, -shown / 20.0f);
        if (v > 0.005f) {
            auto fill = bar.reduced(2).withHeight((bar.getHeight() - 4) * v);
            juce::ColourGradient gr(colours::amber, fill.getX(), fill.getY(), colours::accent, fill.getX(), fill.getBottom(), false);
            g.setGradientFill(gr);
            g.fillRoundedRectangle(fill, 2);
        }
        return;
    }
    auto cap = r.removeFromLeft(caption.isEmpty() ? 0.0f : 28.0f);
    g.setColour(colours::dim);
    g.setFont(spaced(9.0f, 0.08f, true));
    g.drawText(caption, cap, juce::Justification::centredLeft);
    auto bar = r.withSizeKeepingCentre(r.getWidth(), std::min(5.0f, r.getHeight()));
    g.setColour(juce::Colour(0xff0a0d11));
    g.fillRoundedRectangle(bar.expanded(0.5f), 3);
    const float v = juce::jlimit(0.0f, 1.0f, (shown + 60.0f) / 60.0f);
    if (v > 0.002f) {
        auto fill = bar.withWidth(bar.getWidth() * v);
        juce::ColourGradient gr(colours::accent2, bar.getX(), 0, colours::teal, bar.getRight(), 0, false);
        gr.addColour(0.80, colours::accent);
        gr.addColour(0.93, colours::amber);
        gr.addColour(0.99, colours::red);
        g.setGradientFill(gr);
        g.fillRoundedRectangle(fill, 2.5f);
    }
}

void SmoothDisplay::paint(juce::Graphics& g) {
    auto r = getLocalBounds().toFloat();
    drawScreen(g, r, 6.0f);
    auto in = r.reduced(8, 6);
    g.setColour(colours::dim);
    g.setFont(spaced(9.0f, 0.1f, true));
    g.drawText(U("RÉSONANCES LISSÉES"), in.removeFromTop(12), juce::Justification::centredLeft);
    auto lev = in.removeFromBottom(30);
    auto labels = in.removeFromBottom(12);
    auto bars = in.reduced(0, 3);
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

// ============================================================================ pitch display
void PitchView::push(float sungMidi, float correctedMidi, uint16_t scaleMask, bool active) {
    sung[(size_t) write] = sungMidi;
    tuned[(size_t) write] = correctedMidi;
    write = (write + 1) % kHistory;
    count = std::min(count + 1, kHistory);
    lastSung = sungMidi;
    lastTuned = correctedMidi;
    mask = scaleMask;
    on = active;
    if (sungMidi > 0) centre += (sungMidi - centre) * 0.05f;      // the view follows the voice gently
    repaint();
}

void PitchView::paint(juce::Graphics& g) {
    auto r = getLocalBounds().toFloat();
    drawScreen(g, r, 9.0f);
    auto in = r.reduced(14.0f, 10.0f);

    // ---- left: notes and correction meter
    auto info = in.removeFromLeft(178.0f);
    in.removeFromLeft(14.0f);
    auto caption = [&](juce::Rectangle<float> a, const juce::String& t) {
        g.setColour(colours::dim);
        g.setFont(spaced(9.5f, 0.12f, true));
        g.drawText(t, a, juce::Justification::centredLeft);
    };
    caption(info.removeFromTop(14), U("NOTE CHANTÉE"));
    {
        auto big = info.removeFromTop(52);
        g.setFont(font(42.0f, true));
        g.setColour(lastSung > 0 ? colours::text : colours::dim);
        g.drawText(lastSung > 0 ? noteShort(lastSung) : U("—"), big, juce::Justification::centredLeft);
        if (lastSung > 0) {
            const float dev = (lastSung - std::round(lastSung)) * 100.0f;
            g.setFont(font(13.0f, true));
            g.setColour(std::abs(dev) < 10.0f ? colours::teal : colours::amber);
            g.drawText((dev >= 0 ? "+" : "") + juce::String(juce::roundToInt(dev)) + " ct", big.removeFromRight(70), juce::Justification::centredRight);
        }
    }
    info.removeFromTop(6);
    caption(info.removeFromTop(14), U("NOTE CORRIGÉE"));
    {
        auto t = info.removeFromTop(34);
        g.setFont(font(26.0f, true));
        g.setColour(lastTuned > 0 && on ? colours::accent : colours::dim);
        g.drawText(lastTuned > 0 ? noteShort(lastTuned) : U("—"), t, juce::Justification::centredLeft);
    }
    // correction meter: how far the voice is moved, -50 .. +50 cents
    auto meterArea = info.removeFromBottom(40);
    caption(meterArea.removeFromTop(14), U("CORRECTION"));
    {
        auto bar = meterArea.withSizeKeepingCentre(meterArea.getWidth(), 10.0f);
        g.setColour(juce::Colour(0xff141a21));
        g.fillRoundedRectangle(bar, 4.0f);
        g.setColour(colours::border);
        g.drawRoundedRectangle(bar, 4.0f, 1.0f);
        for (int k = -2; k <= 2; ++k) {
            const float x = bar.getCentreX() + bar.getWidth() * 0.5f * (float) k / 2.0f;
            g.setColour(juce::Colours::white.withAlpha(k == 0 ? 0.5f : 0.15f));
            g.drawVerticalLine((int) x, bar.getY() - (k == 0 ? 3.0f : 1.0f), bar.getBottom() + (k == 0 ? 3.0f : 1.0f));
        }
        if (lastSung > 0 && lastTuned > 0 && on) {
            const float c = juce::jlimit(-50.0f, 50.0f, (lastTuned - lastSung) * 100.0f);
            const float w = bar.getWidth() * 0.5f * c / 50.0f;
            auto f = w >= 0 ? juce::Rectangle<float>(bar.getCentreX(), bar.getY() + 2, w, bar.getHeight() - 4)
                            : juce::Rectangle<float>(bar.getCentreX() + w, bar.getY() + 2, -w, bar.getHeight() - 4);
            g.setColour(colours::accent.withAlpha(0.3f));
            g.fillRoundedRectangle(f.expanded(1.5f), 3.0f);
            g.setColour(std::abs(c) > 30.0f ? colours::amber : colours::accent);
            g.fillRoundedRectangle(f, 2.5f);
        }
    }

    // ---- right: pitch over the last seconds, and the keyboard of the scale
    auto keys = in.removeFromBottom(30);
    in.removeFromBottom(8);
    auto graph = in;
    const int mid = juce::roundToInt(centre);
    const int lo = mid - 7, hi = mid + 7;
    auto yOf = [&](float m) { return graph.getBottom() - (m - (float) lo + 0.5f) / (float) (hi - lo + 1) * graph.getHeight(); };
    g.saveState();
    g.reduceClipRegion(graph.toNearestInt());
    for (int n = lo; n <= hi; ++n) {
        const bool inScale = koravox::inMask(n, mask);
        const float y = yOf((float) n);
        const int pc = ((n % 12) + 12) % 12;
        g.setColour(inScale ? juce::Colour(0xff26364a) : juce::Colour(0xff151c24));
        g.drawHorizontalLine((int) y, graph.getX() + 34.0f, graph.getRight());
        if (inScale) {
            g.setColour(pc == 0 ? colours::muted : colours::dim);
            g.setFont(font(9.5f, pc == 0));
            g.drawText(juce::String(koravox::noteNameFr(pc)) + (pc == 0 ? juce::String(n / 12 - 1) : juce::String()),
                       juce::Rectangle<float>(graph.getX(), y - 7, 32, 14), juce::Justification::centredRight);
        }
    }
    auto trail = [&](const std::array<float, kHistory>& v, juce::Colour col, float width, bool glow) {
        juce::Path p;
        bool drawing = false;
        for (int k = 0; k < count; ++k) {
            const int idx = (write - count + k + kHistory) % kHistory;
            const float m = v[(size_t) idx];
            const float x = graph.getX() + 36.0f + (graph.getWidth() - 40.0f) * (float) (kHistory - count + k) / (float) (kHistory - 1);
            if (m <= 0 || m < (float) lo - 2 || m > (float) hi + 2) { drawing = false; continue; }
            if (!drawing) { p.startNewSubPath(x, yOf(m)); drawing = true; }
            else p.lineTo(x, yOf(m));
        }
        if (glow) {
            g.setColour(col.withAlpha(0.22f));
            g.strokePath(p, juce::PathStrokeType(width + 5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour(col);
        g.strokePath(p, juce::PathStrokeType(width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    trail(sung, juce::Colour(0xffb9c6d4).withAlpha(0.75f), 1.4f, false);
    if (on) trail(tuned, colours::accent, 2.2f, true);
    g.restoreState();

    // keyboard: the 12 notes, those of the key and scale lit, the sung note highlighted
    const int sungPc = lastSung > 0 ? (((int) std::lround(lastSung) % 12) + 12) % 12 : -1;
    const float kw = keys.getWidth() / 12.0f;
    for (int pc = 0; pc < 12; ++pc) {
        const bool black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
        const bool inScale = (mask >> pc) & 1u;
        auto k = juce::Rectangle<float>(keys.getX() + kw * (float) pc + 1.0f, keys.getY(), kw - 2.0f, keys.getHeight());
        g.setColour(black ? juce::Colour(0xff0b0f14) : juce::Colour(0xff1a222b));
        g.fillRoundedRectangle(k, 3.0f);
        if (pc == sungPc) {
            g.setColour(colours::accent.withAlpha(0.35f));
            g.fillRoundedRectangle(k, 3.0f);
        }
        g.setColour(inScale ? colours::accent.withAlpha(pc == sungPc ? 1.0f : 0.7f) : colours::border);
        g.drawRoundedRectangle(k.reduced(0.5f), 3.0f, inScale ? 1.4f : 1.0f);
        g.setColour(inScale ? juce::Colour(0xffdcefff) : colours::dim);
        g.setFont(font(10.0f, inScale));
        g.drawText(koravox::noteNameFr(pc), k, juce::Justification::centred, false);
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
    interval.slider.setColour(juce::Slider::textBoxTextColourId, juce::Colour(0xff9fdcff));
    target.setJustificationType(juce::Justification::centredRight);
    target.setFont(font(13.0f, true));
    target.setColour(juce::Label::textColourId, colours::accent);
    target.setInterceptsMouseClicks(false, false);
    // touching a control of a switched-off voice switches it on: the change is heard at once
    for (auto* k : { &interval, &level, &pan, &formant, &detune, &delay })
        k->slider.onDragStart = [this] { activate(); };
}

void VoiceStrip::activate() {
    auto setOn = [this](const juce::String& id) {
        if (auto* prm = proc.apvts.getParameter(id))
            if (prm->getValue() < 0.5f) {
                prm->beginChangeGesture();
                prm->setValueNotifyingHost(1.0f);
                prm->endChangeGesture();
            }
    };
    setOn(ids::voice(idx, "on"));
    setOn(ids::harmOn);
}

void VoiceStrip::mouseDown(const juce::MouseEvent& e) {
    // a click on the card's title (or anywhere on a switched-off card) switches the voice on / off
    if (e.y < headerH) on.button.triggerClick();
    else if (!isActive()) activate();
}

void VoiceStrip::paint(juce::Graphics& g) {
    auto r = getLocalBounds().toFloat().reduced(0.5f);
    const bool active = on.button.getToggleState();
    g.setColour(juce::Colours::black.withAlpha(0.35f));
    g.fillRoundedRectangle(r.translated(0, 2), 8.0f);
    juce::ColourGradient gr(juce::Colour(0xff1f262f), r.getX(), r.getY(), juce::Colour(0xff13181e), r.getX(), r.getBottom(), false);
    g.setGradientFill(gr);
    g.fillRoundedRectangle(r, 8.0f);
    g.setColour(active ? colours::accent.withAlpha(0.45f) : colours::border);
    g.drawRoundedRectangle(r, 8.0f, 1.0f);
    const float hy = (float) headerH;
    drawLed(g, { 12.0f, hy * 0.5f + 1 }, 3.4f, colours::accent, active);
    g.setColour(active ? colours::text : colours::muted.withAlpha(0.7f));
    g.setFont(font(12.5f, true));
    g.drawText("Voix " + juce::String(idx + 1), 22, 1, 60, headerH, juce::Justification::centredLeft);
    g.setColour(colours::line);
    g.drawLine(8, hy + 1, r.getRight() - 8, hy + 1, 1.0f);
}

void VoiceStrip::paintOverChildren(juce::Graphics& g) {
    if (on.button.getToggleState()) return;
    // a switched-off voice says how to bring it in
    auto r = getLocalBounds().withTrimmedTop(headerH + 2).toFloat();
    g.setColour(colours::bg.withAlpha(0.45f));
    g.fillRoundedRectangle(r.reduced(1.0f), 7.0f);
    auto pill = r.withSizeKeepingCentre(std::min(r.getWidth() - 12.0f, 118.0f), 24.0f);
    g.setColour(juce::Colour(0xf0151b22));
    g.fillRoundedRectangle(pill, 12.0f);
    g.setColour(colours::accent.withAlpha(0.55f));
    g.drawRoundedRectangle(pill, 12.0f, 1.0f);
    g.setColour(juce::Colour(0xffcfe9ff));
    g.setFont(font(11.0f, true));
    g.drawText(U("Cliquer pour activer"), pill, juce::Justification::centred);
}

void VoiceStrip::resized() {
    const int w = getWidth(), h = getHeight();
    on.setBounds(w - 40, 5, 34, headerH - 8);
    target.setBounds(70, 2, w - 114, headerH - 2);
    const int kw = (w - 8) / 3, kh = 66;
    const int y1 = headerH + std::max(4, (h - headerH - 2 * kh - 6) / 2), y2 = y1 + kh + 6;
    interval.setBounds(4, y1, kw, kh);
    level.setBounds(4 + kw, y1, kw, kh);
    pan.setBounds(4 + 2 * kw, y1, kw, kh);
    formant.setBounds(4, y2, kw, kh);
    detune.setBounds(4 + kw, y2, kw, kh);
    delay.setBounds(4 + 2 * kw, y2, kw, kh);
}

void VoiceStrip::refresh(int mode, float targetMidi) {
    if (mode != lastMode) {
        lastMode = mode;
        interval.slider.updateText();
        interval.setAlpha(mode == 3 ? 0.35f : (on.button.getToggleState() ? 1.0f : 0.4f));
        interval.slider.setEnabled(mode != 3);
    }
    const bool active = on.button.getToggleState();
    juce::String t = active && targetMidi > 0 ? U("→ ") + noteShort(targetMidi) : juce::String();
    if (target.getText() != t) target.setText(t, juce::dontSendNotification);
    if (active != lastActive) {
        lastActive = active;
        const float a = active ? 1.0f : 0.4f;
        for (auto* k : { &level, &pan, &formant, &detune, &delay }) k->setAlpha(a);
        if (mode != 3) interval.setAlpha(a);
        repaint();
    }
}

// ============================================================================ panel
Module::Module(int i, const juce::String& t, const juce::String& eb) : id(i), title(t), eyebrow(eb) {}

void Module::setPower(std::unique_ptr<Toggle> t) {
    power = std::move(t);
    addAndMakeVisible(*power);
    power->button.setTooltip(U("Allumer / couper cette section (les réglages sont gardés, passage sans clic)"));
}

void Module::setPowered(bool on) {
    if (on == powered) return;
    powered = on;
    repaint();
}

void Module::resized() {
    if (power) power->setBounds(getWidth() - 84, 7, 74, titleH - 12);
    if (layout) layout(body());
}

void Module::paint(juce::Graphics& g) {
    auto r = getLocalBounds().toFloat().reduced(0.5f);
    const float rad = 10.0f;
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.fillRoundedRectangle(r.translated(0, 2.5f), rad);
    juce::ColourGradient gr(juce::Colour(0xff1f262f), r.getX(), r.getY(), juce::Colour(0xff151a20), r.getX(), r.getBottom(), false);
    gr.addColour(0.12, juce::Colour(0xff1b2129));
    g.setGradientFill(gr);
    g.fillRoundedRectangle(r, rad);
    g.setTiledImageFill(grainTexture(), 0, 0, 1.0f);
    g.fillRoundedRectangle(r, rad);
    g.setColour(colours::border);
    g.drawRoundedRectangle(r, rad, 1.0f);
    g.setColour(juce::Colours::white.withAlpha(0.07f));
    g.drawLine(r.getX() + rad, r.getY() + 1.0f, r.getRight() - rad, r.getY() + 1.0f, 1.0f);
    // title bar
    const float ty = (float) titleH * 0.5f;
    g.setColour(colours::accent.withAlpha(0.3f));
    g.fillRoundedRectangle(10.5f, ty - 7.5f, 5.0f, 15.0f, 2.5f);
    g.setColour(colours::accent);
    g.fillRoundedRectangle(11.5f, ty - 6.5f, 3.0f, 13.0f, 1.5f);
    g.setColour(colours::text);
    g.setFont(spaced(12.5f, 0.06f, true));
    const int tw = juce::roundToInt(juce::GlyphArrangement::getStringWidth(spaced(12.5f, 0.06f, true), title)) + 6;
    g.drawText(title, 22, 0, tw, titleH, juce::Justification::centredLeft, true);
    if (eyebrow.isNotEmpty()) {
        const int right = getWidth() - (power ? 92 : 14);
        g.setColour(colours::dim);
        g.setFont(spaced(9.0f, 0.12f, true));
        g.drawText(eyebrow, 22 + tw + 10, 0, std::max(0, right - (22 + tw + 10)), titleH, juce::Justification::centredRight, true);
    }
    g.setColour(colours::line);
    g.drawLine(12.0f, (float) titleH - 0.5f, r.getRight() - 12.0f, (float) titleH - 0.5f, 1.0f);
}

// a switched-off section is shown dimmed, controls included (they keep working)
void Module::paintOverChildren(juce::Graphics& g) {
    if (powered) return;
    g.setColour(colours::bg.withAlpha(0.5f));
    g.fillRoundedRectangle(getLocalBounds().toFloat().reduced(1.0f).withTrimmedTop((float) titleH), 9.0f);
}

// ============================================================================ layout state
juce::String Content::Layout::toString() const {
    return "page=" + juce::String(page) + ";scale=" + juce::String(scale, 2);
}

Content::Layout Content::Layout::fromString(const juce::String& s) {
    Layout l;
    for (auto part : juce::StringArray::fromTokens(s, ";", "")) {
        const auto key = part.upToFirstOccurrenceOf("=", false, false).trim();
        const auto val = part.fromFirstOccurrenceOf("=", false, false).trim();
        if (key == "page") l.page = juce::jlimit(0, (int) NumPages - 1, val.getIntValue());
        else if (key == "scale") l.scale = juce::jlimit(0.0f, 2.0f, val.getFloatValue());
    }
    return l;   // the module arrangement of KoraVox 1.4/1.5 is ignored: version 2 has fixed pages
}

int Content::pageOf(int id) {
    switch (id) {
        case Display: case Tune: case Lead: return AutotunePage;
        case Double: case Choir: case Voices: return HarmonyPage;
        default: return MixPage;
    }
}

// ============================================================================ main content
Content::Content(KoraVoxProcessor& p)
    : proc(p),
      key(p.apvts, ids::key, U("TONALITÉ")), scale(p.apvts, ids::scale, "GAMME"), mode(p.apvts, ids::mode, "HARMONIE"),
      chordRoot(p.apvts, ids::chordRoot, "ACCORD"), chordType(p.apvts, ids::chordType, "TYPE"),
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
      echoDiv(p.apvts, ids::echoDiv, U("TEMPO SYNCHRONISÉ")), echoPP(p.apvts, ids::echoPP, "Ping-pong", "chip"),
      revMix(p.apvts, ids::revMix, "Reverb", true), revSize(p.apvts, ids::revSize, "Taille", true),
      revDamp(p.apvts, ids::revDamp, "Amorti", true), revPre(p.apvts, ids::revPre, U("Pré-délai"), true),
      revWidth(p.apvts, ids::revWidth, "Largeur", true),
      output(p.apvts, ids::output, "Niveau", true), mix(p.apvts, ids::mix, "Mix", true), limiter(p.apvts, ids::limiter, "Limiteur", "chip") {

    for (auto* c : std::initializer_list<juce::Component*> {
             &presetBox, &prevBtn, &nextBtn, &saveBtn, &loadBtn, &updateBtn, &inMeter, &outMeter,
             &key, &scale, &mode, &chordRoot, &chordType, &keyDetectBtn, &keyStatus })
        addAndMakeVisible(c);

    inMeter.caption = "IN"; outMeter.caption = "OUT";
    grMeter.kind = Meter::Reduction; grMeter.caption = "GR";
    outBar.caption = "OUT";

    // page tabs
    const char* tabNames[] = { "AUTOTUNE", "HARMONIE", "MIXAGE" };
    const char* tabTips[] = { "Justesse de la voix lead : correction, vitesse, naturel, Flex-Tune, vibrato, hauteur et formant",
                              "Chœur de 6 voix et doublage stéréo",
                              "Lissage, égaliseur, compresseur, écho et reverb, sortie" };
    for (int i = 0; i < NumPages; ++i) {
        auto& t = pageTabs[(size_t) i];
        t.setButtonText(tabNames[i]);
        t.getProperties().set("style", "tab");
        t.getProperties().set("fontSize", 12.0f);
        t.setTooltip(U(tabTips[i]));
        t.setClickingTogglesState(false);
        t.onClick = [this, i] { showPage(i); layoutChanged(); };
        addAndMakeVisible(t);
    }

    for (auto* l : { &tunedCaption, &tunedDisplay, &noteCaption, &noteDisplay, &keyStatus, &midiInfo, &smoothInfo })
        l->setInterceptsMouseClicks(false, false);

    keyDetectBtn.getProperties().set("primary", true);
    keyDetectBtn.setTooltip(U("Chantez quelques phrases (10 à 20 secondes), puis cliquez de nouveau "
                              "pour appliquer la tonalité trouvée."));
    keyDetectBtn.onClick = [this] { keyDetectClicked(); };
    keyStatus.setFont(spaced(10.0f, 0.04f, true));
    keyStatus.setColour(juce::Label::textColourId, colours::dim);
    keyStatus.setJustificationType(juce::Justification::centredLeft);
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
    dblWidth.slider.setTooltip(U("Écart gauche / droite des deux doublures"));
    for (auto* k : { &correction, &retune, &tuneHuman, &flexTune, &tuneVib }) k->setBig(true);

    midiInfo.setFont(font(11.5f));
    midiInfo.setColour(juce::Label::textColourId, colours::muted);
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

    buildModules();
    setSize(W, H);

    // the page saved with the project, else the one the user chose last time
    juce::String saved = proc.uiLayout;
    if (saved.isEmpty()) saved = KoraVoxProcessor::defaultLayoutFile().loadFileAsString().trim();
    layout = Layout::fromString(saved);
    savedLayout = saved;
    knownLayoutSerial = proc.uiLayoutSerial;
    showPage(layout.page);

    startTimerHz(30);
}

Content::~Content() {
    stopTimer();
    // a page or size chosen just before the window was closed is still remembered
    if (layoutDirtyTicks > 0) {
        const auto s = layout.toString();
        auto f = KoraVoxProcessor::defaultLayoutFile();
        f.getParentDirectory().createDirectory();
        if (s != savedLayout) f.replaceWithText(s);
    }
}

void Content::buildModules() {
    struct Def { int id; const char* title; const char* eyebrow; const char* power; };
    const Def defs[] = {
        { Display, "JUSTESSE",               "NOTE · CORRECTION · GAMME",  nullptr },
        { Tune,    "AUTOTUNE",               "VOIX LEAD",                  ids::leadOn },
        { Lead,    "VOIX LEAD",              "HAUTEUR · TIMBRE",           nullptr },
        { Double,  "DOUBLAGE STÉRÉO",        "L · R",                      ids::dblOn },
        { Choir,   "CHŒUR HARMONIQUE",       "6 VOIX",                     ids::harmOn },
        { Voices,  "RÉGLAGE DES VOIX",       "INTERVALLE · NIVEAU · PAN",  nullptr },
        { Smooth,  "LISSAGE DE LA VOIX",     "",                           ids::smoothOn },
        { Eq,      "ÉGALISEUR & DÉ-ESSEUR",  "",                           ids::eqOn },
        { Comp,    "COMPRESSEUR",            "",                           ids::compOn },
        { Space,   "ESPACE · ÉCHO & REVERB", "",                      ids::spaceOn },
        { Out,     "SORTIE",                 "",                           nullptr },
    };
    for (auto& d : defs) {
        auto m = std::make_unique<Module>(d.id, U(d.title), U(d.eyebrow));
        if (d.power) m->setPower(std::make_unique<Toggle>(proc.apvts, d.power, U("Actif"), "power"));
        powerIds[(size_t) d.id] = d.power;
        addChildComponent(*m);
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

    // ---- Autotune page
    {
        auto& m = *modules[Display];
        addTo(m, { &pitchView });
        m.layout = [this](juce::Rectangle<int> b) { pitchView.setBounds(b.withTrimmedBottom(4)); };
    }
    {
        auto& m = *modules[Tune];
        addTo(m, { &correction, &retune, &tuneHuman, &flexTune, &tuneVib });
        m.layout = [this, row](juce::Rectangle<int> b) {
            row(b.withSizeKeepingCentre(b.getWidth(), std::min(b.getHeight(), 150)), { &correction, &retune, &tuneHuman, &flexTune, &tuneVib }, 132);
        };
    }
    {
        auto& m = *modules[Lead];
        addTo(m, { &leadPitch, &leadFormant, &leadLevel, &leadMute, &tunedCaption });
        tunedCaption.setText(U("Hauteur et formant changent la voix lead (effet de voix) ; Niveau la mêle au chœur."),
                             juce::dontSendNotification);
        tunedCaption.setFont(font(11.0f));
        tunedCaption.setColour(juce::Label::textColourId, colours::dim);
        tunedCaption.setJustificationType(juce::Justification::topLeft);
        m.layout = [this, row](juce::Rectangle<int> b) {
            b.removeFromTop(8);
            row(b.removeFromTop(96), { &leadPitch, &leadFormant, &leadLevel }, 88);
            b.removeFromTop(14);
            leadMute.setBounds(b.removeFromTop(32).withSizeKeepingCentre(std::min(240, b.getWidth()), 32));
            b.removeFromTop(12);
            tunedCaption.setBounds(b.withHeight(std::min(b.getHeight(), 48)));
        };
    }
    // ---- Harmonie page
    {
        auto& m = *modules[Choir];
        addTo(m, { &harmLevel, &glide, &snap, &humanize, &sibGate, &midiInfo });
        m.layout = [this, row](juce::Rectangle<int> b) {
            row(b.removeFromTop(92), { &harmLevel, &glide, &snap, &humanize, &sibGate }, 80);
            b.removeFromTop(8);
            midiInfo.setBounds(b.withHeight(std::min(b.getHeight(), 40)));
        };
    }
    {
        auto& m = *modules[Double];
        addTo(m, { &dblLevel, &dblWidth, &dblTight, &dblDetune });
        m.layout = [this, row](juce::Rectangle<int> b) {
            row(b.withHeight(92).withY(b.getY() + std::max(0, (b.getHeight() - 92) / 2 - 10)), { &dblLevel, &dblWidth, &dblTight, &dblDetune }, 84);
        };
    }
    {
        auto& m = *modules[Voices];
        for (int i = 0; i < koravox::kNumVoices; ++i) {
            strips.push_back(std::make_unique<VoiceStrip>(proc, i));
            m.addAndMakeVisible(*strips.back());
        }
        m.layout = [this](juce::Rectangle<int> b) {
            const int n = koravox::kNumVoices, g = 8;
            const int w = (b.getWidth() - g * (n - 1)) / n;
            for (int i = 0; i < n; ++i) strips[(size_t) i]->setBounds(b.getX() + i * (w + g), b.getY(), w, b.getHeight());
        };
    }
    // ---- Mixage page
    {
        auto& m = *modules[Smooth];
        addTo(m, { &smoothAmt, &smoothFin, &leveler, &velvet, &smoothDisplay });
        m.layout = [this](juce::Rectangle<int> b) {
            auto left = b.removeFromLeft(144);
            b.removeFromLeft(8);
            auto r1 = left.removeFromTop(92), r2 = left.withTrimmedTop(6).withHeight(92);
            smoothAmt.setBounds(r1.removeFromLeft(72)); smoothFin.setBounds(r1);
            leveler.setBounds(r2.removeFromLeft(72)); velvet.setBounds(r2);
            smoothDisplay.setBounds(b.withHeight(std::min(b.getHeight(), 192)));
        };
    }
    {
        auto& m = *modules[Eq];
        addTo(m, { &inGain, &hpf, &eqLow, &eqMud, &eqPres, &eqAir, &deEss });
        m.layout = [this, row](juce::Rectangle<int> b) {
            row(b.removeFromTop(92), { &inGain, &hpf, &eqLow, &eqMud }, 70);
            b.removeFromTop(6);
            row(b.removeFromTop(92), { &eqPres, &eqAir, &deEss }, 70);
        };
    }
    {
        auto& m = *modules[Comp];
        addTo(m, { &compThr, &compRatio, &compAtk, &compRel, &compGain, &grMeter });
        m.layout = [this, row](juce::Rectangle<int> b) {
            grMeter.setBounds(b.removeFromRight(22).withTrimmedTop(8).withTrimmedBottom(4));
            row(b.removeFromTop(92), { &compThr, &compRatio, &compAtk }, 70);
            b.removeFromTop(6);
            row(b.removeFromTop(92), { &compRel, &compGain }, 70);
        };
    }
    {
        auto& m = *modules[Space];
        addTo(m, { &echoMix, &echoFb, &echoDiv, &echoPP, &revMix, &revSize, &revDamp, &revPre, &revWidth });
        m.layout = [this, row](juce::Rectangle<int> b) {
            auto top = b.removeFromTop(92);
            auto knobs = top.removeFromLeft(top.getWidth() / 2);
            row(knobs, { &echoMix, &echoFb }, 80);
            top.removeFromLeft(10);
            echoDiv.setBounds(top.removeFromTop(48).withTrimmedRight(10));
            echoPP.setBounds(top.removeFromTop(34).withTrimmedTop(4).withWidth(150));
            b.removeFromTop(8);
            row(b.removeFromTop(80), { &revMix, &revSize, &revDamp, &revPre, &revWidth }, 70);
        };
    }
    {
        auto& m = *modules[Out];
        addTo(m, { &output, &mix, &outBar, &limiter });
        m.layout = [this, row](juce::Rectangle<int> b) {
            row(b.removeFromTop(84), { &output, &mix }, 70);
            b.removeFromTop(14);
            outBar.setBounds(b.removeFromTop(16));
            b.removeFromTop(14);
            limiter.setBounds(b.removeFromTop(32).withSizeKeepingCentre(std::min(170, b.getWidth()), 32));
        };
    }
    echoPP.button.setButtonText(U("Ping-pong"));
    limiter.button.setButtonText(U("Limiteur"));
    layoutPages();
}

// fixed places, page by page (design size 1000 x 640)
void Content::layoutPages() {
    const int x0 = gap, x1 = W - gap, top = pageY, bottom = H - footerH - 6;
    const int full = x1 - x0;
    auto place = [this](int id, int x, int y, int w, int h) { modules[(size_t) id]->setBounds(x, y, w, h); };
    // Autotune: the pitch display and the lead voice above, the big knobs below
    const int tuneH = 206;
    const int upperH = bottom - top - gap - tuneH;
    place(Display, x0, top, 650, upperH);
    place(Lead, x0 + 650 + gap, top, full - 650 - gap, upperH);
    place(Tune, x0, top + upperH + gap, full, tuneH);
    // Harmonie: chœur and doublage, then the six voices
    const int harmH = 176;
    const int halfW = (full - gap) / 2;
    place(Choir, x0, top, halfW, harmH);
    place(Double, x0 + halfW + gap, top, full - halfW - gap, harmH);
    place(Voices, x0, top + harmH + gap, full, bottom - top - harmH - gap);
    // Mixage: lissage, égaliseur, compresseur; espace and sortie
    const int mixH = 244;
    place(Smooth, x0, top, 320, mixH);
    place(Eq, x0 + 320 + gap, top, 340, mixH);
    place(Comp, x0 + 670 + gap, top, full - 670 - gap, mixH);
    place(Space, x0, top + mixH + gap, 650, bottom - top - mixH - gap);
    place(Out, x0 + 650 + gap, top + mixH + gap, full - 650 - gap, bottom - top - mixH - gap);
}

void Content::showPage(int page) {
    layout.page = juce::jlimit(0, (int) NumPages - 1, page);
    for (int i = 0; i < NumModules; ++i) modules[(size_t) i]->setVisible(pageOf(i) == layout.page);
    for (int p = 0; p < NumPages; ++p) pageTabs[(size_t) p].setToggleState(p == layout.page, juce::dontSendNotification);
    repaint();
}

void Content::setScaleMemory(float s) {
    if (std::abs(s - layout.scale) < 0.001f) return;
    layout.scale = s;
    layoutChanged();
}

void Content::layoutChanged() {
    proc.uiLayout = layout.toString();
    layoutDirtyTicks = 15;            // written as the default for new instances half a second later
}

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

void Content::timerCallback() {
    refreshUpdateButton();
    auto& e = proc.engine;
    inMeter.setLevel(e.meterIn.load());
    outMeter.setLevel(e.meterOut.load());
    outBar.setLevel(e.meterOut.load());
    grMeter.setLevel(e.meterGr.load());
    const bool sig = e.meterIn.load() > -55.0f;
    if (sig != signal) { signal = sig; repaint(inMeter.getX() - 20, 0, 120, headerH); }

    // pitch display (only drawn while the Autotune page is shown)
    if (pitchView.isShowing()) {
        const int k = (int) std::lround(proc.apvts.getRawParameterValue(ids::key)->load());
        const int sc = (int) std::lround(proc.apvts.getRawParameterValue(ids::scale)->load());
        const uint16_t mask = koravox::transposeMask(koravox::scaleMask((koravox::Scale) juce::jlimit(0, (int) koravox::Scale::Count - 1, sc)), k);
        const bool tuneOn = proc.apvts.getRawParameterValue(ids::leadOn)->load() > 0.5f
                            && proc.apvts.getRawParameterValue(ids::correction)->load() > 0.001f;
        pitchView.push(e.detectedMidi.load(), e.correctedMidi.load(), mask, tuneOn);
    }
    refreshKeyDetect();

    const int md = (int) std::lround(proc.apvts.getRawParameterValue(ids::mode)->load());
    for (int i = 0; i < (int) strips.size(); ++i) strips[(size_t) i]->refresh(md, e.voiceTargets[i].load());
    const float chordAlpha = md == 1 ? 1.0f : 0.4f;
    chordRoot.setAlpha(chordAlpha); chordType.setAlpha(chordAlpha);
    juce::String info;
    if (md == 3) info = U("Mode MIDI : jouez des notes sur la piste MIDI routée vers KoraVox. Notes tenues : ") + juce::String(proc.heldNoteCount.load());
    else if (md == 2) info = U("Intervalle fixe en demi-tons (dt) pour chaque voix.");
    else if (md == 1) info = U("Les voix suivent les notes de l'accord choisi en haut.");
    else info = U("Le chœur suit la gamme et la tonalité choisies en haut.");
    if (midiInfo.getText() != info) midiInfo.setText(info, juce::dontSendNotification);

    // section switches: switched-off sections are dimmed
    for (int i = 0; i < NumModules; ++i) {
        bool on = true;
        if (auto* pid = powerIds[(size_t) i]) on = proc.apvts.getRawParameterValue(pid)->load() > 0.5f;
        if (i == Voices) on = proc.apvts.getRawParameterValue(ids::harmOn)->load() > 0.5f;   // the choir switch
        modules[(size_t) i]->setPowered(on);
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

    // a project was restored by the host: show the page it was saved with
    if (proc.uiLayoutSerial != knownLayoutSerial) {
        knownLayoutSerial = proc.uiLayoutSerial;
        if (proc.uiLayout.isNotEmpty() && proc.uiLayout != layout.toString()) {
            const auto l = Layout::fromString(proc.uiLayout);
            showPage(l.page);
            if (l.scale > 0.0f && std::abs(l.scale - layout.scale) > 0.001f) {
                layout.scale = l.scale;
                if (onScaleRestored) onScaleRestored(l.scale);
            }
        }
    }
    // remember the page and size as the default for new instances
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

void Content::paint(juce::Graphics& g) {
    const float w = (float) getWidth(), h = (float) getHeight();
    // slate body
    juce::ColourGradient bg(juce::Colour(0xff161b21), 0, 0, juce::Colour(0xff0d1014), 0, h, false);
    g.setGradientFill(bg);
    g.fillAll();
    g.setTiledImageFill(grainTexture(), 0, 0, 1.0f);
    g.fillAll();

    // ---- header
    const float hh = (float) headerH;
    juce::ColourGradient hg(juce::Colour(0xff252d37), 0, 0, juce::Colour(0xff161b22), 0, hh, false);
    g.setGradientFill(hg);
    g.fillRect(0.0f, 0.0f, w, hh);
    g.setColour(juce::Colours::white.withAlpha(0.08f));
    g.drawHorizontalLine(0, 0, w);
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.drawHorizontalLine(headerH - 1, 0, w);

    // logo: round badge with the kora-string mark, then the name
    {
        const juce::Point<float> c { 37.0f, hh * 0.5f };
        const float r = 17.0f;
        g.setColour(colours::accent.withAlpha(0.18f));
        g.fillEllipse(c.x - r - 3, c.y - r - 3, (r + 3) * 2, (r + 3) * 2);
        juce::ColourGradient bgc(juce::Colour(0xff3ec3ff), c.x, c.y - r, juce::Colour(0xff2f6dff), c.x, c.y + r, false);
        g.setGradientFill(bgc);
        g.fillEllipse(c.x - r, c.y - r, r * 2, r * 2);
        g.setColour(juce::Colour(0xff0d1a2b));
        g.fillEllipse(c.x - r + 2.5f, c.y - r + 2.5f, (r - 2.5f) * 2, (r - 2.5f) * 2);
        for (int k = -3; k <= 3; ++k) {                       // strings
            const float x = c.x + (float) k * 3.4f;
            const float half = std::sqrt(std::max(0.0f, (r - 5) * (r - 5) - (x - c.x) * (x - c.x)));
            g.setColour(colours::accent.withAlpha(0.45f + 0.08f * (3 - std::abs(k))));
            g.drawLine(x, c.y - half, x, c.y + half, 1.1f);
        }
        g.setColour(juce::Colours::white);
        g.fillEllipse(c.x - 2.2f, c.y - 2.2f, 4.4f, 4.4f);
    }
    const auto lf = font(23.0f, true).withExtraKerningFactor(-0.02f);
    const float kw = juce::GlyphArrangement::getStringWidth(lf, "Kora");
    g.setFont(lf);
    g.setColour(juce::Colour(0xfff1f5fa));
    g.drawText("Kora", 62, 6, (int) kw + 4, 28, juce::Justification::centredLeft);
    g.setColour(colours::accent);
    g.drawText("Vox", 62 + (int) kw, 6, 60, 28, juce::Justification::centredLeft);
    g.setFont(font(9.5f));
    const float mbw = juce::GlyphArrangement::getStringWidth(font(9.5f), "Made By ");
    g.setColour(colours::dim);
    g.drawText("Made By ", 63, 33, 60, 13, juce::Justification::centredLeft);
    g.setColour(juce::Colour(0xff9fd8ff));
    g.setFont(font(9.5f, true));
    g.drawText("Diagnostic Music (Khus)", 63 + (int) mbw, 33, 160, 13, juce::Justification::centredLeft);

    // signal LED next to the meters
    drawLed(g, { (float) inMeter.getRight() + 12.0f, hh * 0.5f }, 3.6f, colours::teal, signal);

    // ---- control row: key, scale, harmony, page tabs
    const float ry = (float) rowY;
    juce::ColourGradient rg(juce::Colour(0xff1a2028), 0, ry, juce::Colour(0xff13171d), 0, ry + rowH, false);
    g.setGradientFill(rg);
    g.fillRect(0.0f, ry, w, (float) rowH);
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.drawHorizontalLine(rowY + rowH - 1, 0, w);
    g.setColour(juce::Colours::white.withAlpha(0.04f));
    g.drawHorizontalLine(rowY + rowH, 0, w);
    // separators between the groups
    for (int x : { chordRoot.getX() - 9, keyDetectBtn.getX() - 9, pageTabs[0].getX() - 12 }) {
        g.setColour(juce::Colours::black.withAlpha(0.5f));
        g.drawVerticalLine(x, ry + 10, ry + rowH - 10);
        g.setColour(juce::Colours::white.withAlpha(0.05f));
        g.drawVerticalLine(x + 1, ry + 10, ry + rowH - 10);
    }

    // ---- footer
    const float fy = h - (float) footerH;
    g.setColour(juce::Colour(0xff0b0e12));
    g.fillRect(0.0f, fy, w, (float) footerH);
    g.setColour(colours::line);
    g.drawHorizontalLine((int) fy, 0, w);
    g.setFont(font(10.5f));
    g.setColour(colours::dim);
    g.drawText(U("KoraVox  ·"), 16, (int) fy, 70, footerH, juce::Justification::centredLeft);
    g.setColour(colours::muted);
    g.drawText("Harmoniseur vocal", 74, (int) fy, 140, footerH, juce::Justification::centredLeft);
    g.setColour(colours::dim.withAlpha(0.9f));
    g.drawText(U("Double-clic : valeur par défaut  ·  Ctrl + glisser : réglage fin  ·  coin en bas à droite : taille de la fenêtre"),
               220, (int) fy, (int) w - 520, footerH, juce::Justification::centred, true);
    g.setColour(colours::muted);
    g.drawText(footerText, (int) w - 300, (int) fy, 284, footerH, juce::Justification::centredRight);
}

void Content::layoutChrome() {
    const int cy = headerH / 2;
    // header
    prevBtn.setBounds(240, cy - 16, 32, 32);
    presetBox.setBounds(278, cy - 16, 222, 32);
    nextBtn.setBounds(506, cy - 16, 32, 32);
    saveBtn.setBounds(550, cy - 16, 96, 32);
    loadBtn.setBounds(652, cy - 16, 66, 32);
    inMeter.setBounds(734, cy - 13, 74, 11);
    outMeter.setBounds(734, cy + 2, 74, 11);
    updateBtn.setBounds(840, cy - 15, W - 18 - 840, 30);
    // control row
    const int cyTop = rowY + 5;
    key.setBounds(18, cyTop, 86, 46);
    scale.setBounds(112, cyTop, 132, 46);
    mode.setBounds(252, cyTop, 120, 46);
    chordRoot.setBounds(390, cyTop, 66, 46);
    chordType.setBounds(462, cyTop, 84, 46);
    keyStatus.setBounds(564, cyTop, 126, 16);
    keyDetectBtn.setBounds(564, cyTop + 16, 112, 30);
    const int tx = 702, tw = (W - 18 - tx - 2 * 4) / NumPages;
    for (int p = 0; p < NumPages; ++p)
        pageTabs[(size_t) p].setBounds(tx + p * (tw + 4), rowY + 13, tw, 34);
}

void Content::resized() {
    layoutChrome();
    layoutPages();
}

// ============================================================================ editor
KoraVoxEditor::KoraVoxEditor(KoraVoxProcessor& p) : AudioProcessorEditor(p), content(p) {
    setLookAndFeel(&lnf);
    content.setLookAndFeel(&lnf);
    addAndMakeVisible(content);
    content.onScaleRestored = [this](float s) { applyScale(s); };

    float s = content.layout.scale;
    if (s <= 0.0f) {
        // Open at the design size (1000 x 640, close to Auto-Tune 8), smaller if the screen is small
        // (older laptops often have 1366x768 screens: the window and the host's title bar must still fit).
        s = 1.0f;
        if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) {
            const auto area = display->userArea;
            s = juce::jmin(s, (float) area.getWidth() * 0.95f / (float) Content::W,
                           (float) (area.getHeight() - 60) * 0.95f / (float) Content::H);
        }
    }
    // setting the limits resizes the (still empty) editor: that is not the user choosing a size
    adjusting = true;
    setResizable(true, true);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio((double) Content::W / Content::H);
    setResizeLimits(juce::roundToInt(Content::W * 0.5f), juce::roundToInt(Content::H * 0.5f),
                    juce::roundToInt(Content::W * 1.6f), juce::roundToInt(Content::H * 1.6f));
    adjusting = false;
    applyScale(s);
}

KoraVoxEditor::~KoraVoxEditor() {
    content.setLookAndFeel(nullptr);
    setLookAndFeel(nullptr);
}

void KoraVoxEditor::applyScale(float s) {
    scale = juce::jlimit(0.5f, 1.6f, s);
    adjusting = true;
    setSize(juce::roundToInt((float) Content::W * scale), juce::roundToInt((float) Content::H * scale));
    content.setTransform(juce::AffineTransform::scale(scale));
    adjusting = false;
}

void KoraVoxEditor::resized() {
    if (!adjusting) {
        scale = juce::jlimit(0.4f, 2.0f, (float) getWidth() / (float) Content::W);
        content.setScaleMemory(scale);
    }
    content.setTransform(juce::AffineTransform::scale(scale));
}

