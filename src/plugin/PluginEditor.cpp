// Diagnostic Musique Denoise — editor (French UI, same look as KoraVox)
#include "PluginEditor.h"

using namespace dmdui;

static juce::String U(const char* s) { return juce::String::fromUTF8(s); }

// ============================================================================ LookAndFeel
LookAndFeel::LookAndFeel() {
    setColour(juce::Slider::textBoxTextColourId, colours::text);
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::Label::textColourId, colours::text);
    setColour(juce::ComboBox::backgroundColourId, colours::panelHi);
    setColour(juce::ComboBox::outlineColourId, colours::outline);
    setColour(juce::ComboBox::textColourId, colours::text);
    setColour(juce::ComboBox::arrowColourId, colours::accent);
    setColour(juce::PopupMenu::backgroundColourId, colours::panel);
    setColour(juce::PopupMenu::textColourId, colours::text);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, colours::accent.withAlpha(0.85f));
    setColour(juce::PopupMenu::highlightedTextColourId, colours::bg);
    setColour(juce::PopupMenu::headerTextColourId, colours::accent);
    setColour(juce::TextButton::buttonColourId, colours::panelHi);
    setColour(juce::TextButton::textColourOffId, colours::text);
    setColour(juce::TextButton::textColourOnId, colours::bg);
    setColour(juce::ToggleButton::textColourId, colours::text);
    setColour(juce::TextEditor::backgroundColourId, colours::panelHi);
    setColour(juce::TextEditor::textColourId, colours::text);
}

void LookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end,
                                   juce::Slider& s) {
    auto bounds = juce::Rectangle<float>((float) x, (float) y, (float) w, (float) h).reduced(3.0f);
    float r = std::min(bounds.getWidth(), bounds.getHeight()) * 0.5f;
    auto c = bounds.getCentre();
    float lw = std::max(2.5f, r * 0.16f);
    float arcR = r - lw * 0.5f;
    juce::Colour acc = s.findColour(juce::Slider::rotarySliderFillColourId);
    bool enabled = s.isEnabled();

    juce::Path bgArc;
    bgArc.addCentredArc(c.x, c.y, arcR, arcR, 0.0f, start, end, true);
    g.setColour(colours::outline);
    g.strokePath(bgArc, juce::PathStrokeType(lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // bipolar parameters fill from the centre
    auto range = s.getRange();
    bool bipolar = range.getStart() < 0 && range.getEnd() > 0;
    float from = start;
    if (bipolar) from = start + (end - start) * (float) s.valueToProportionOfLength(0.0);
    float to = start + pos * (end - start);
    juce::Path valArc;
    valArc.addCentredArc(c.x, c.y, arcR, arcR, 0.0f, std::min(from, to), std::max(from, to), true);
    g.setColour(enabled ? acc : acc.withSaturation(0.1f).withAlpha(0.5f));
    g.strokePath(valArc, juce::PathStrokeType(lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    float kr = arcR - lw * 1.2f;
    juce::ColourGradient grad(colours::panelHi.brighter(0.25f), c.x, c.y - kr, colours::bg, c.x, c.y + kr, false);
    g.setGradientFill(grad);
    g.fillEllipse(c.x - kr, c.y - kr, kr * 2, kr * 2);
    g.setColour(colours::outline.brighter(0.2f));
    g.drawEllipse(c.x - kr, c.y - kr, kr * 2, kr * 2, 1.0f);

    float ang = start + pos * (end - start);
    juce::Point<float> p1 = c.getPointOnCircumference(kr * 0.25f, ang), p2 = c.getPointOnCircumference(kr * 0.9f, ang);
    g.setColour(colours::text);
    g.drawLine({ p1, p2 }, std::max(1.8f, r * 0.08f));
}

void LookAndFeel::drawToggleButton(juce::Graphics& g, juce::ToggleButton& b, bool hi, bool) {
    auto r = b.getLocalBounds().toFloat().reduced(1.0f);
    bool on = b.getToggleState();
    g.setColour(on ? colours::accent.withAlpha(0.18f) : colours::panelHi);
    g.fillRoundedRectangle(r, 6.0f);
    g.setColour(on ? colours::accent : (hi ? colours::dim : colours::outline));
    g.drawRoundedRectangle(r, 6.0f, 1.2f);
    auto led = r.removeFromLeft(r.getHeight()).reduced(r.getHeight() * 0.3f);
    g.setColour(on ? colours::accent : colours::outline.brighter(0.3f));
    g.fillEllipse(led);
    g.setColour(on ? colours::text : colours::dim);
    g.setFont(juce::FontOptions(13.0f, juce::Font::bold));
    g.drawText(b.getButtonText(), r.reduced(2, 0), juce::Justification::centredLeft);
}

void LookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool hi, bool down) {
    auto r = b.getLocalBounds().toFloat().reduced(0.5f);
    if (b.getToggleState()) { // highlighted action (e.g. update available)
        g.setColour(down ? colours::accent.darker(0.3f) : (hi ? colours::accent.brighter(0.15f) : colours::accent));
        g.fillRoundedRectangle(r, 5.0f);
        return;
    }
    g.setColour(down ? colours::accent.withAlpha(0.4f) : (hi ? colours::panelHi.brighter(0.15f) : colours::panelHi));
    g.fillRoundedRectangle(r, 5.0f);
    g.setColour(hi ? colours::accent : colours::outline);
    g.drawRoundedRectangle(r, 5.0f, 1.0f);
}

void LookAndFeel::drawComboBox(juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) {
    auto r = juce::Rectangle<float>(0, 0, (float) w, (float) h).reduced(0.5f);
    g.setColour(colours::panelHi);
    g.fillRoundedRectangle(r, 5.0f);
    g.setColour(box.hasKeyboardFocus(false) ? colours::accent : colours::outline);
    g.drawRoundedRectangle(r, 5.0f, 1.0f);
    juce::Path arrow;
    float ax = (float) w - 14.0f, ay = (float) h * 0.5f;
    arrow.addTriangle(ax - 4, ay - 2, ax + 4, ay - 2, ax, ay + 3);
    g.setColour(colours::accent);
    g.fillPath(arrow);
}

juce::Label* LookAndFeel::createSliderTextBox(juce::Slider& s) {
    auto* l = LookAndFeel_V4::createSliderTextBox(s);
    l->setFont(juce::FontOptions(11.5f));
    l->setColour(juce::Label::textColourId, colours::dim);
    l->setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    l->setColour(juce::Label::outlineColourId, juce::Colours::transparentBlack);
    l->setColour(juce::TextEditor::backgroundColourId, colours::panelHi);
    return l;
}

// ============================================================================ widgets
Knob::Knob(juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& text, juce::Colour c) {
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 80, 15);
    slider.setColour(juce::Slider::rotarySliderFillColourId, c);
    slider.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.setPopupDisplayEnabled(false, false, nullptr);
    addAndMakeVisible(slider);
    label.setText(text, juce::dontSendNotification);
    label.setJustificationType(juce::Justification::centred);
    label.setFont(juce::FontOptions(12.0f, juce::Font::bold));
    label.setColour(juce::Label::textColourId, colours::text.withAlpha(0.85f));
    label.setInterceptsMouseClicks(false, false);
    addAndMakeVisible(label);
    att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(s, id, slider);
    if (auto* p = s.getParameter(id)) slider.setDoubleClickReturnValue(true, p->convertFrom0to1(p->getDefaultValue()));
}

void Knob::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromTop(14));
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, r.getWidth() + 10, 15);
    slider.setBounds(r);
}

Toggle::Toggle(juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& text) {
    button.setButtonText(text);
    addAndMakeVisible(button);
    att = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(s, id, button);
}

Choice::Choice(juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& text) {
    if (auto* p = dynamic_cast<juce::AudioParameterChoice*>(s.getParameter(id)))
        box.addItemList(p->choices, 1);
    addAndMakeVisible(box);
    label.setText(text, juce::dontSendNotification);
    label.setFont(juce::FontOptions(11.5f, juce::Font::bold));
    label.setColour(juce::Label::textColourId, colours::dim);
    addAndMakeVisible(label);
    att = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(s, id, box);
}

void Choice::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromTop(15));
    box.setBounds(r.removeFromTop(26));
}

// ============================================================================ status chip
void StatusChip::paint(juce::Graphics& g) {
    if (kind == Kind::None && text.isEmpty()) return;
    auto r = getLocalBounds().toFloat().reduced(0.5f);
    juce::Colour c = colours::dim;
    bool filled = false;
    switch (kind) {
        case Kind::Found:     c = colours::accent; filled = true; break;
        case Kind::Suspected: c = colours::accent2; filled = true; break;
        case Kind::Clean:     c = colours::teal; break;
        case Kind::Busy:      c = colours::dim; break;
        case Kind::None:      c = colours::outline.brighter(0.4f); break;
    }
    if (filled) {
        g.setColour(c.withAlpha(0.2f));
        g.fillRoundedRectangle(r, r.getHeight() * 0.5f);
    }
    g.setColour(c);
    g.drawRoundedRectangle(r, r.getHeight() * 0.5f, 1.2f);
    g.setFont(juce::FontOptions(11.5f, juce::Font::bold));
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
    g.setColour(colours::bg);
    g.fillRoundedRectangle(r, 6.0f);
    g.saveState();
    g.reduceClipRegion(getLocalBounds());

    g.setFont(juce::FontOptions(10.0f));
    for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 }) {
        const float x = xFor(f);
        g.setColour(colours::outline.withAlpha(0.7f));
        g.drawVerticalLine(juce::roundToInt(x), 0.0f, r.getHeight());
        g.setColour(colours::dim.withAlpha(0.8f));
        const juce::String t = f >= 1000 ? juce::String((int) (f / 1000)) + "k" : juce::String((int) f);
        g.drawText(t, juce::Rectangle<float>(x + 2, r.getHeight() - 13, 30, 12), juce::Justification::left);
    }
    for (float db = -80.0f; db <= -20.0f; db += 20.0f) {
        const float y = yFor(db);
        g.setColour(colours::outline.withAlpha(0.5f));
        g.drawHorizontalLine(juce::roundToInt(y), 0.0f, r.getWidth());
        g.setColour(colours::dim.withAlpha(0.7f));
        g.drawText(juce::String((int) db), juce::Rectangle<float>(r.getWidth() - 34, y - 12, 30, 11), juce::Justification::right);
    }

    g.setColour(colours::text.withAlpha(0.13f));
    g.fillPath(curve(in, true));
    g.setColour(colours::dim.withAlpha(0.7f));
    g.strokePath(curve(in, false), juce::PathStrokeType(1.0f));
    g.setColour(colours::teal.withAlpha(0.85f));
    g.strokePath(curve(bg, false), juce::PathStrokeType(1.2f, juce::PathStrokeType::curved));
    g.setColour(colours::accent);
    g.strokePath(curve(out, false), juce::PathStrokeType(1.6f, juce::PathStrokeType::curved));

    // legend
    g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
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
    g.setColour(colours::outline);
    g.drawRoundedRectangle(r.reduced(0.5f), 6.0f, 1.0f);
}

// ============================================================================ main content
static juce::String dbfs(float v) { return juce::String(juce::roundToInt(v)) + " dBFS"; }

static void styleText(juce::Label& l, float size, juce::Colour c, bool bold = false) {
    l.setFont(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain));
    l.setColour(juce::Label::textColourId, c);
    l.setJustificationType(juce::Justification::topLeft);
    l.setMinimumHorizontalScale(1.0f);
}

Content::Content(DenoiseProcessor& p)
    : proc(p),
      noiseAmt(p.apvts, ids::noiseAmt, U("Réduction")),
      rumbleHz(p.apvts, ids::rumbleHz, "Coupure", colours::accent2),
      bleedAmt(p.apvts, ids::bleedAmt, U("Réduction")),
      gateAmt(p.apvts, ids::gateAmt, U("Réduction")),
      gateThr(p.apvts, ids::gateThr, "Seuil", colours::accent2),
      humMode(p.apvts, ids::humMode, U("Fréquence")),
      spectrum(p.engine),
      output(p.apvts, ids::output, "Sortie", colours::teal) {

    rows[0].toggle = std::make_unique<Toggle>(p.apvts, ids::noiseOn, U("Souffle, air, bruit de fond"));
    rows[1].toggle = std::make_unique<Toggle>(p.apvts, ids::humOn, U("Ronflette électrique (50/60 Hz)"));
    rows[2].toggle = std::make_unique<Toggle>(p.apvts, ids::rumbleOn, U("Grondement grave (sous 60 Hz)"));
    rows[3].toggle = std::make_unique<Toggle>(p.apvts, ids::bleedOn, U("Repisse du casque (instrumental)"));
    rows[4].toggle = std::make_unique<Toggle>(p.apvts, ids::gateOn, U("Voix et bruits autour (entre les phrases)"));
    const char* tips[5] = {
        "Souffle de préampli, air de la pièce, ventilation : un bruit constant. Réduit partout, aussi sous la voix, "
        "sans la déformer (la réduction s'arrête à la valeur choisie).",
        "Ronflement du secteur et ses harmoniques, retiré par des filtres très étroits. Ils s'ouvrent d'eux-mêmes "
        "quand une note de la voix tombe sur la même fréquence.",
        "Vibrations, pas, manipulation du pied de micro : retirés sous la fréquence de coupure, sans décalage de phase.",
        "L'instrumental qui fuit du casque dans le micro. Avec l'instrumental branché sur le side-chain, le plugin "
        "apprend le trajet casque → micro et le soustrait, la voix n'est pas touchée.",
        "Personnes qui parlent, bruits de la pièce : baissés seulement entre les phrases. Les respirations du chanteur "
        "restent ; le seuil règle à partir de quel niveau un son compte comme la voix.",
    };
    for (int i = 0; i < 5; ++i) {
        auto& r = rows[i];
        r.toggle->button.setTooltip(U(tips[i]));
        addAndMakeVisible(*r.toggle);
        addAndMakeVisible(r.chip);
        styleText(r.detail, 12.5f, colours::dim);
        r.detail.setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(r.detail);
    }
    for (auto* c : std::initializer_list<juce::Component*> { &noiseAmt, &rumbleHz, &bleedAmt, &gateAmt, &gateThr, &humMode,
                                                              &spectrum, &listenBtn, &output, &gateMeterLabel, &sidechainLabel,
                                                              &updateBtn, &howTo, &status, &summary, &sidechainHelp, &tipLabel,
                                                              &analyseBtn, &forgetBtn })
        addAndMakeVisible(c);

    noiseAmt.slider.setTooltip(U("Jusqu'où le bruit constant est baissé. 12 dB : naturel ; au-delà, à écouter."));
    bleedAmt.slider.setTooltip(U("Ce qui reste de repisse après la soustraction est baissé d'autant au maximum."));
    gateAmt.slider.setTooltip(U("De combien les sons entre les phrases sont baissés."));
    gateThr.slider.setTooltip(U("+ : seuls les sons plus forts comptent comme la voix (la porte se ferme plus facilement). "
                                "- : protège les fins de phrases très douces."));
    rumbleHz.slider.setTooltip(U("Tout ce qui est sous cette fréquence est retiré (70 Hz convient à la plupart des voix)."));
    humMode.box.setTooltip(U("Auto : la fréquence trouvée par le diagnostic (50 Hz si aucun diagnostic)."));

    listenBtn.setButtonText(U("Écouter ce qui est enlevé"));
    listenBtn.setClickingTogglesState(true);
    listenBtn.setTooltip(U("Fait entendre uniquement ce que le plugin retire : il ne doit pas y avoir de voix dedans."));
    listenAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.apvts, ids::listen, listenBtn);
    styleText(gateMeterLabel, 12.0f, colours::dim);
    gateMeterLabel.setJustificationType(juce::Justification::centred);

    styleText(sidechainLabel, 12.5f, colours::dim, true);
    sidechainLabel.setJustificationType(juce::Justification::centredRight);

    styleText(howTo, 13.0f, colours::text.withAlpha(0.85f));
    howTo.setText(U("Lancez la lecture de votre piste vocale (idéalement la chanson entière), cliquez sur « Analyser », "
                    "puis cliquez de nouveau pour terminer. Le plugin coche lui-même ce qu'il a trouvé : décochez ce que "
                    "vous voulez garder."), juce::dontSendNotification);
    styleText(status, 13.0f, colours::text, true);
    styleText(summary, 12.5f, colours::dim);
    styleText(sidechainHelp, 12.0f, colours::dim);
    styleText(tipLabel, 12.0f, colours::teal.withAlpha(0.9f));
    tipLabel.setText(U("Astuce : cliquez sur « Écouter ce qui est enlevé ». On ne doit y entendre que le bruit, "
                  "jamais la voix. Si la voix s'y entend, baissez la réduction."), juce::dontSendNotification);
    sidechainHelp.setText(U("Repisse du casque : dans Cubase, activez le side-chain du plugin (bouton en haut de sa fenêtre) "
                            "et envoyez-y la piste instrumentale. Le plugin soustrait alors exactement ce qui fuit du casque, "
                            "sans toucher à la voix. Sans side-chain, la repisse est seulement signalée."),
                          juce::dontSendNotification);

    analyseBtn.onClick = [this] { analyseClicked(); };
    analyseBtn.setTooltip(U("Écoute la piste pendant la lecture (jusqu'à 3 minutes) et dit ce qu'il y a en plus de la voix."));
    forgetBtn.setButtonText(U("Oublier le diagnostic"));
    forgetBtn.setTooltip(U("Efface le profil de bruit appris, la fréquence de ronflette et le seuil mesurés."));
    forgetBtn.onClick = [this] {
        // (the SafePointer is made outside the inner lambda: MSVC misreads `this` in a nested init-capture)
        juce::Component::SafePointer<Content> safe(this);
        juce::AlertWindow::showAsync(juce::MessageBoxOptions()
            .withIconType(juce::MessageBoxIconType::QuestionIcon)
            .withTitle(U("Oublier le diagnostic"))
            .withMessage(U("Le profil de bruit, la ronflette et le seuil appris seront effacés. Les cases restent comme elles sont."))
            .withButton(U("Oublier")).withButton("Annuler"),
            [safe](int r) {
                if (r == 1 && safe != nullptr) safe->proc.resetLearned();
            });
    };

    updateBtn.setClickingTogglesState(false);
    updateBtn.onClick = [this] { updateClicked(); };
    refreshUpdateButton();
    if (Updater::autoCheckEnabled()) updater->check(false);

    refreshAnalyseButton();
    refreshDiagnostic();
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
        for (auto& row : rows) { row.chip.set(K::Busy, U("écoute…")); }
        return;
    }
    if (! d.done) {
        status.setText(U("Aucun diagnostic pour l'instant."), juce::dontSendNotification);
        summary.setText({}, juce::dontSendNotification);
        const char* hints[5] = { "Bruit constant de la pièce ou du préampli",
                                 "Ronflement du secteur et de ses harmoniques",
                                 "Vibrations et bruits très graves",
                                 "Instrumental entendu dans le micro (side-chain)",
                                 "Paroles, bruits de la pièce entre les phrases" };
        for (int i = 0; i < 5; ++i) {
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
    summary.setText(U("Voix : ") + dbfs(r.leadDb) + U("\nFond entre les phrases : ") + dbfs(r.backgroundDb),
                    juce::dontSendNotification);

    const int snr = juce::roundToInt(r.leadDb - r.noiseDb);
    rows[0].chip.set(r.noiseFound ? K::Found : K::Clean, r.noiseFound ? U("DÉTECTÉ") : U("absent"));
    rows[0].detail.setText(r.noiseFound ? U("Fond constant à ") + dbfs(r.noiseDb) + ", " + juce::String(snr) + U(" dB sous la voix")
                                        : U("Fond propre : ") + juce::String(snr) + U(" dB sous la voix"), juce::dontSendNotification);

    rows[1].chip.set(r.humFound ? K::Found : K::Clean, r.humFound ? U("DÉTECTÉ") : U("absent"));
    rows[1].detail.setText(r.humFound ? juce::String(juce::roundToInt(r.humHz)) + U(" Hz et harmoniques, ")
                                            + juce::String(juce::roundToInt(r.humAboveDb)) + U(" dB au-dessus du fond")
                                      : U("Aucune ronflette"), juce::dontSendNotification);

    rows[2].chip.set(r.rumbleFound ? K::Found : K::Clean, r.rumbleFound ? U("DÉTECTÉ") : U("absent"));
    rows[2].detail.setText(r.rumbleFound ? U("Grave parasite sous 60 Hz : ") + dbfs(r.rumbleDb)
                                         : U("Rien de gênant sous 60 Hz"), juce::dontSendNotification);

    if (r.sidechain) {
        rows[3].chip.set(r.bleedFound ? K::Found : K::Clean, r.bleedFound ? U("DÉTECTÉ") : U("absent"));
        rows[3].detail.setText(r.bleedFound ? U("Instrumental à ") + dbfs(r.bleedDb) + U(" dans le micro")
                                            : U("Pas de repisse mesurée (instrumental branché)"), juce::dontSendNotification);
    } else if (r.bleedFound) {
        rows[3].chip.set(K::Suspected, U("SOUPÇONNÉ"));
        rows[3].detail.setText(U("Musique entre les phrases : branchez l'instrumental sur le side-chain"),
                               juce::dontSendNotification);
    } else {
        rows[3].chip.set(K::None, U("—"));
        rows[3].detail.setText(U("Branchez l'instrumental sur le side-chain pour la mesurer"), juce::dontSendNotification);
    }

    rows[4].chip.set(r.ambienceFound ? K::Found : K::Clean, r.ambienceFound ? U("DÉTECTÉ") : U("absent"));
    rows[4].detail.setText(r.ambienceFound ? U("Entendu dans ") + juce::String(juce::roundToInt(r.ambiencePercent))
                                                 + U(" % des silences (") + dbfs(r.ambienceDb) + ")"
                                           : U("Silences calmes (les respirations sont conservées)"), juce::dontSendNotification);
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

    juce::String sc;
    juce::Colour scc = colours::dim;
    if (! proc.sidechainConnected()) sc = U("Side-chain : non branché");
    else if (proc.sidechainPlaying()) { sc = U("Instrumental reçu sur le side-chain  ●"); scc = colours::teal; }
    else sc = U("Side-chain branché (instrumental silencieux)");
    if (sidechainLabel.getText() != sc) {
        sidechainLabel.setText(sc, juce::dontSendNotification);
        sidechainLabel.setColour(juce::Label::textColourId, scc);
    }

    const bool gateOn = proc.apvts.getRawParameterValue(ids::gateOn)->load() >= 0.5f;
    const float gg = proc.engine.gateGainDb();
    const juce::String gm = gateOn ? (gg < -0.5f ? U("Entre les phrases : ") + juce::String(juce::roundToInt(gg)) + " dB"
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

// ---------------------------------------------------------------------------- layout
void Content::drawPanel(juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title) const {
    auto rf = r.toFloat();
    g.setColour(colours::panel);
    g.fillRoundedRectangle(rf, 10.0f);
    g.setColour(colours::outline);
    g.drawRoundedRectangle(rf.reduced(0.5f), 10.0f, 1.0f);
    g.setColour(colours::accent);
    g.setFont(juce::FontOptions(13.0f, juce::Font::bold));
    g.drawText(title, r.getX() + 14, r.getY() + 10, r.getWidth() - 28, 18, juce::Justification::left);
}

void Content::paint(juce::Graphics& g) {
    g.fillAll(colours::bg);
    // header
    g.setColour(colours::accent);
    g.setFont(juce::FontOptions(24.0f, juce::Font::bold));
    g.drawText(U("DIAGNOSTIC MUSIQUE DENOISE"), 18, 10, 520, 28, juce::Justification::left);
    g.setColour(colours::dim);
    g.setFont(juce::FontOptions(12.5f));
    g.drawText(U("KoraVox Audio  ·  nettoyage de voix sans artefacts"), 20, 38, 520, 16, juce::Justification::left);

    drawPanel(g, rDiag, U("1 · DIAGNOSTIC"));
    drawPanel(g, rFound, U("2 · CE QUI A ÉTÉ TROUVÉ  —  COCHEZ CE QUE VOUS VOULEZ ENLEVER"));
    drawPanel(g, rListen, U("3 · ÉCOUTE"));
    for (int i = 0; i < 5; ++i) {
        if (i == 0) continue;
        g.setColour(colours::outline.withAlpha(0.6f));
        g.drawHorizontalLine(rows[i].area.getY(), (float) rows[i].area.getX(), (float) rows[i].area.getRight());
    }
}

void Content::resized() {
    sidechainLabel.setBounds(520, 18, 300, 24);
    updateBtn.setBounds(832, 16, 150, 28);

    rDiag = { 16, 66, 320, 598 };
    rFound = { 352, 66, 632, 400 };
    rListen = { 352, 478, 632, 186 };

    // 1. diagnostic
    {
        const int x = rDiag.getX() + 16, w = rDiag.getWidth() - 32;
        howTo.setBounds(x - 4, rDiag.getY() + 38, w + 8, 84);
        analyseBtn.setBounds(x, rDiag.getY() + 128, w, 54);
        status.setBounds(x - 4, rDiag.getY() + 194, w + 8, 74);
        summary.setBounds(x - 4, rDiag.getY() + 270, w + 8, 44);
        sidechainHelp.setBounds(x - 4, rDiag.getY() + 340, w + 8, 120);
        tipLabel.setBounds(x - 4, rDiag.getY() + 462, w + 8, 70);
        forgetBtn.setBounds(x, rDiag.getBottom() - 46, w, 30);
    }
    // 2. rows
    {
        const int x0 = rFound.getX() + 14, right = rFound.getRight() - 14, rowH = 70;
        const int slotA = right - 72, slotB = slotA - 78;
        for (int i = 0; i < 5; ++i) {
            const int y = rFound.getY() + 38 + i * rowH;
            auto& r = rows[i];
            r.area = { x0, y, right - x0, rowH };
            r.toggle->setBounds(x0, y + 8, 300, 28);
            r.chip.setBounds(x0 + 310, y + 10, 104, 24);
            r.detail.setBounds(x0 + 4, y + 40, slotB - x0 - 10, 22);
        }
        auto y = [&](int i) { return rFound.getY() + 38 + i * rowH + 3; };
        noiseAmt.setBounds(slotA, y(0), 72, 64);
        humMode.setBounds(slotB, y(1) + 10, 150, 44);
        rumbleHz.setBounds(slotA, y(2), 72, 64);
        bleedAmt.setBounds(slotA, y(3), 72, 64);
        gateAmt.setBounds(slotB, y(4), 72, 64);
        gateThr.setBounds(slotA, y(4), 72, 64);
    }
    // 3. listening
    {
        spectrum.setBounds(rListen.getX() + 14, rListen.getY() + 34, 448, rListen.getHeight() - 48);
        const int cx = rListen.getX() + 476, cw = rListen.getRight() - 14 - cx;
        listenBtn.setBounds(cx, rListen.getY() + 36, cw, 48);
        gateMeterLabel.setBounds(cx, rListen.getY() + 88, cw, 18);
        output.setBounds(cx + (cw - 80) / 2, rListen.getY() + 104, 80, 76);
    }
}

// ============================================================================ editor
DenoiseEditor::DenoiseEditor(DenoiseProcessor& p) : AudioProcessorEditor(p), content(p) {
    setLookAndFeel(&lnf);
    content.setLookAndFeel(&lnf);
    addAndMakeVisible(content);
    content.setBounds(0, 0, baseW, baseH);
    setResizable(true, true);
    setResizeLimits(baseW * 6 / 10, baseH * 6 / 10, baseW * 3 / 2, baseH * 3 / 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio((double) baseW / baseH);
    // open at 90 % of the design size, smaller on small screens (the host's title bar must fit)
    float scale = 0.9f;
    if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) {
        const auto area = display->userArea;
        scale = juce::jmin(scale, (float) area.getWidth() * 0.95f / (float) baseW,
                           (float) (area.getHeight() - 60) * 0.95f / (float) baseH);
    }
    scale = juce::jmax(0.6f, scale);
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
