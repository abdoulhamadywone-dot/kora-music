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

void Meter::paint(juce::Graphics& g) {
    auto r = getLocalBounds().toFloat();
    auto cap = r.removeFromBottom(13);
    g.setColour(colours::dim);
    g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
    g.drawText(caption, cap, juce::Justification::centred);
    auto bar = r.reduced(r.getWidth() * 0.25f, 0);
    g.setColour(colours::bg);
    g.fillRoundedRectangle(bar, 3);
    float v;
    if (isGr) v = juce::jlimit(0.0f, 1.0f, -levelDb / 20.0f);
    else v = juce::jlimit(0.0f, 1.0f, (shown + 60.0f) / 60.0f);
    if (isGr) {
        auto fill = bar.withHeight(bar.getHeight() * v);
        g.setColour(colours::accent2);
        g.fillRoundedRectangle(fill, 3);
    } else {
        auto fill = bar.withTrimmedTop(bar.getHeight() * (1.0f - v));
        juce::ColourGradient grad(colours::accent2, bar.getX(), bar.getY(), colours::teal, bar.getX(), bar.getBottom(), false);
        grad.addColour(0.25, colours::accent);
        g.setGradientFill(grad);
        g.fillRoundedRectangle(fill, 3);
    }
}

// ============================================================================ voice strip
VoiceStrip::VoiceStrip(KoraVoxProcessor& p, int i)
    : proc(p), idx(i),
      on(p.apvts, ids::voice(i, "on"), "Voix " + juce::String(i + 1)),
      interval(p.apvts, ids::voice(i, "iv"), "Intervalle", colours::accent),
      level(p.apvts, ids::voice(i, "lvl"), "Niveau", colours::teal),
      pan(p.apvts, ids::voice(i, "pan"), "Pan", colours::teal),
      formant(p.apvts, ids::voice(i, "fmt"), "Formant", colours::accent2),
      detune(p.apvts, ids::voice(i, "det"), U("Désacc."), colours::accent2),
      delay(p.apvts, ids::voice(i, "dly"), "Retard", colours::accent2) {
    for (auto* c : std::initializer_list<juce::Component*> { &on, &interval, &level, &pan, &formant, &detune, &delay, &target })
        addAndMakeVisible(c);
    interval.slider.textFromValueFunction = [this](double v) {
        int m = (int) std::lround(proc.apvts.getRawParameterValue(ids::mode)->load());
        return intervalLabel(m, (int) std::lround(v));
    };
    interval.slider.valueFromTextFunction = [](const juce::String& t) { return (double) t.retainCharacters("-0123456789").getIntValue(); };
    interval.slider.updateText();
    target.setJustificationType(juce::Justification::centred);
    target.setFont(juce::FontOptions(15.0f, juce::Font::bold));
    target.setColour(juce::Label::textColourId, colours::accent);
}

void VoiceStrip::paint(juce::Graphics& g) {
    auto r = getLocalBounds().toFloat();
    g.setColour(colours::panelHi.withAlpha(0.55f));
    g.fillRoundedRectangle(r, 8.0f);
    g.setColour(colours::outline);
    g.drawRoundedRectangle(r.reduced(0.5f), 8.0f, 1.0f);
}

void VoiceStrip::resized() {
    on.setBounds(6, 6, getWidth() - 12, 26);
    interval.setBounds(4, 38, 84, 92);
    target.setBounds(88, 56, getWidth() - 92, 40);
    int kw = (getWidth() - 8) / 3;
    level.setBounds(4, 136, kw, 66);
    pan.setBounds(4 + kw, 136, kw, 66);
    formant.setBounds(4 + 2 * kw, 136, kw, 66);
    detune.setBounds(4 + kw / 2, 204, kw, 66);
    delay.setBounds(4 + kw / 2 + kw, 204, kw, 66);
}

void VoiceStrip::refresh(int mode, float targetMidi) {
    if (mode != lastMode) {
        lastMode = mode;
        interval.slider.updateText();
        interval.setAlpha(mode == 3 ? 0.35f : 1.0f);
        interval.slider.setEnabled(mode != 3);
    }
    bool active = on.button.getToggleState();
    juce::String t = active && targetMidi > 0 ? U("→ ") + noteShort(targetMidi) : juce::String();
    if (target.getText() != t) target.setText(t, juce::dontSendNotification);
    float a = active ? 1.0f : 0.55f;
    for (auto* k : { &level, &pan, &formant, &detune, &delay }) k->setAlpha(a);
}

// ============================================================================ main content
Content::Content(KoraVoxProcessor& p)
    : proc(p),
      key(p.apvts, ids::key, U("Tonalité")), scale(p.apvts, ids::scale, "Gamme"), mode(p.apvts, ids::mode, "Mode d'harmonie"),
      chordRoot(p.apvts, ids::chordRoot, "Accord"), chordType(p.apvts, ids::chordType, "Type"),
      correction(p.apvts, ids::correction, "Autotune"), retune(p.apvts, ids::retune, "Vitesse"),
      tuneHuman(p.apvts, ids::tuneHuman, "Naturel"), flexTune(p.apvts, ids::flexTune, "Flex-Tune"),
      tuneVib(p.apvts, ids::tuneVib, "Vibrato"),
      leadPitch(p.apvts, ids::leadPitch, "Hauteur", colours::accent2), leadFormant(p.apvts, ids::leadFormant, "Formant", colours::accent2),
      leadLevel(p.apvts, ids::leadLevel, "Niveau", colours::teal), leadMute(p.apvts, ids::leadMute, "Couper la voix lead"),
      dblLevel(p.apvts, ids::dblLevel, "Niveau", colours::teal), dblWidth(p.apvts, ids::dblWidth, "Largeur"),
      dblTight(p.apvts, ids::dblTight, U("Serré")), dblDetune(p.apvts, ids::dblDetune, U("Désaccord")),
      harmLevel(p.apvts, ids::harmLevel, U("Niveau chœur"), colours::teal), glide(p.apvts, ids::glide, "Glisse"),
      snap(p.apvts, ids::snap, "Justesse"), humanize(p.apvts, ids::humanize, "Humain"), sibGate(p.apvts, ids::sibGate, "Anti-sss"),
      inGain(p.apvts, ids::inGain, U("Entrée"), colours::teal), hpf(p.apvts, ids::hpf, "Coupe-bas"),
      eqLow(p.apvts, ids::eqLow, "Graves"), eqMud(p.apvts, ids::eqMud, "Boue 320Hz"), eqPres(p.apvts, ids::eqPres, U("Présence")),
      eqAir(p.apvts, ids::eqAir, "Air"), deEss(p.apvts, ids::deEss, "De-esseur", colours::accent2),
      compOn(p.apvts, ids::compOn, "Actif"), compThr(p.apvts, ids::compThr, "Seuil"), compRatio(p.apvts, ids::compRatio, "Ratio"),
      compAtk(p.apvts, ids::compAtk, "Attaque"), compRel(p.apvts, ids::compRel, U("Relâche")), compGain(p.apvts, ids::compGain, "Gain", colours::teal),
      echoMix(p.apvts, ids::echoMix, U("Écho"), colours::teal), echoFb(p.apvts, ids::echoFb, U("Répétitions")),
      echoDiv(p.apvts, ids::echoDiv, U("Temps (tempo)")), echoPP(p.apvts, ids::echoPP, "Ping-pong"),
      revMix(p.apvts, ids::revMix, "Reverb", colours::teal), revSize(p.apvts, ids::revSize, "Taille"),
      revDamp(p.apvts, ids::revDamp, "Amorti"), revPre(p.apvts, ids::revPre, U("Pré-délai")), revWidth(p.apvts, ids::revWidth, "Largeur"),
      output(p.apvts, ids::output, "Sortie", colours::teal), mix(p.apvts, ids::mix, "Mix"), limiter(p.apvts, ids::limiter, "Limiteur") {

    for (auto* c : std::initializer_list<juce::Component*> {
             &presetBox, &prevBtn, &nextBtn, &saveBtn, &loadBtn, &updateBtn, &inMeter, &outMeter, &grMeter,
             &key, &scale, &mode, &chordRoot, &chordType, &noteDisplay, &noteCaption, &keyDetectBtn, &keyStatus,
             &correction, &retune, &tuneHuman, &flexTune, &tuneVib, &leadPitch, &leadFormant, &leadLevel, &leadMute,
             &tunedCaption, &tunedDisplay,
             &dblLevel, &dblWidth, &dblTight, &dblDetune,
             &harmLevel, &glide, &snap, &humanize, &sibGate, &midiInfo,
             &inGain, &hpf, &eqLow, &eqMud, &eqPres, &eqAir, &deEss,
             &compOn, &compThr, &compRatio, &compAtk, &compRel, &compGain,
             &echoMix, &echoFb, &echoDiv, &echoPP, &revMix, &revSize, &revDamp, &revPre, &revWidth,
             &output, &mix, &limiter })
        addAndMakeVisible(c);

    for (int i = 0; i < koravox::kNumVoices; ++i) {
        strips.push_back(std::make_unique<VoiceStrip>(p, i));
        addAndMakeVisible(*strips.back());
    }

    inMeter.caption = "IN"; outMeter.caption = "OUT"; grMeter.caption = "COMP"; grMeter.isGr = true;

    noteCaption.setText(U("Note chantée (détection en direct)"), juce::dontSendNotification);
    noteCaption.setFont(juce::FontOptions(11.5f, juce::Font::bold));
    noteCaption.setColour(juce::Label::textColourId, colours::dim);
    noteDisplay.setFont(juce::FontOptions(30.0f, juce::Font::bold));
    noteDisplay.setColour(juce::Label::textColourId, colours::accent);
    noteDisplay.setJustificationType(juce::Justification::centredLeft);
    tunedCaption.setText(U("Note corrigée"), juce::dontSendNotification);
    tunedCaption.setFont(juce::FontOptions(11.5f, juce::Font::bold));
    tunedCaption.setColour(juce::Label::textColourId, colours::dim);
    tunedDisplay.setFont(juce::FontOptions(20.0f, juce::Font::bold));
    tunedDisplay.setColour(juce::Label::textColourId, colours::teal);
    tunedDisplay.setJustificationType(juce::Justification::centredLeft);

    keyDetectBtn.setTooltip(U("Chantez quelques phrases (10 à 20 secondes), puis cliquez de nouveau "
                              "pour appliquer la tonalité trouvée."));
    keyDetectBtn.onClick = [this] { keyDetectClicked(); };
    keyStatus.setFont(juce::FontOptions(12.5f, juce::Font::bold));
    keyStatus.setColour(juce::Label::textColourId, colours::dim);
    keyStatus.setJustificationType(juce::Justification::centredLeft);
    refreshKeyDetect();

    correction.slider.setTooltip(U("Quantité de correction de justesse (0 % = voix d'origine)."));
    retune.slider.setTooltip(U("Vitesse de correction : 0 ms = effet robot, 15-25 ms = moderne, 40-80 ms = naturel."));
    tuneHuman.slider.setTooltip(U("Naturel : ralentit la correction sur les notes tenues, garde les notes courtes justes."));
    flexTune.slider.setTooltip(U("Flex-Tune : ne corrige que lorsque vous approchez de la note ; "
                          "les glissés et ornements restent libres."));
    tuneVib.slider.setTooltip(U("Vibrato : 0 % = supprimé, 100 % = d'origine, 200 % = amplifié."));

    midiInfo.setFont(juce::FontOptions(12.0f));
    midiInfo.setColour(juce::Label::textColourId, colours::dim);
    midiInfo.setJustificationType(juce::Justification::topLeft);

    presetBox.setTextWhenNothingSelected("Presets...");
    presetBox.onChange = [this] { presetChosen(); };
    prevBtn.onClick = [this] { stepPreset(-1); };
    nextBtn.onClick = [this] { stepPreset(1); };
    saveBtn.onClick = [this] { savePreset(); };
    loadBtn.onClick = [this] { loadPresetFile(); };
    rebuildPresetMenu();

    updateBtn.setClickingTogglesState(false);
    updateBtn.onClick = [this] { updateClicked(); };
    refreshUpdateButton();
    if (Updater::autoCheckEnabled()) updater->check(false);

    startTimerHz(30);
}

Content::~Content() { stopTimer(); }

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
    chooser = std::make_unique<juce::FileChooser>(U("Sauver le preset KoraVox"),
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

void Content::timerCallback() {
    refreshUpdateButton();
    auto& e = proc.engine;
    inMeter.setLevel(e.meterIn.load());
    outMeter.setLevel(e.meterOut.load());
    grMeter.setLevel(e.meterGr.load());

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
    if (md == 3) info = U("Mode MIDI : jouez des notes\nsur la piste MIDI routée\nvers KoraVox. Notes tenues : ") + juce::String(proc.heldNoteCount.load());
    else if (md == 2) info = U("Intervalle fixe en\ndemi-tons (dt).");
    else if (md == 1) info = U("Les voix suivent les\nnotes de l'accord choisi.");
    else info = U("Les voix suivent la\ngamme et la tonalité.");
    if (midiInfo.getText() != info) midiInfo.setText(info, juce::dontSendNotification);

    if (presetBox.getText() != proc.currentPresetName && !presetBox.isPopupActive()) rebuildPresetMenu();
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
        if (keyResult.isNotEmpty()) col = keyResult.startsWith("Pas") ? colours::accent2 : colours::teal;
    }
    if (keyDetectBtn.getButtonText() != btn) keyDetectBtn.setButtonText(btn);
    if (keyStatus.getText() != status) keyStatus.setText(status, juce::dontSendNotification);
    keyStatus.setColour(juce::Label::textColourId, col);
}

void Content::drawPanel(juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title) const {
    auto rf = r.toFloat();
    g.setColour(colours::panel);
    g.fillRoundedRectangle(rf, 10.0f);
    g.setColour(colours::outline);
    g.drawRoundedRectangle(rf.reduced(0.5f), 10.0f, 1.0f);
    g.setColour(colours::accent);
    g.fillRoundedRectangle(rf.getX() + 12, rf.getY() + 12, 4, 14, 2);
    g.setColour(colours::text);
    g.setFont(juce::FontOptions(14.5f, juce::Font::bold));
    g.drawText(title, r.getX() + 22, r.getY() + 8, r.getWidth() - 30, 22, juce::Justification::centredLeft);
}

void Content::paint(juce::Graphics& g) {
    juce::ColourGradient bg(colours::bg.brighter(0.05f), 0, 0, colours::bg, 0, (float) getHeight(), false);
    g.setGradientFill(bg);
    g.fillAll();

    // header
    g.setColour(colours::accent);
    g.setFont(juce::FontOptions(30.0f, juce::Font::bold));
    g.drawText("KoraVox", 18, 8, 160, 34, juce::Justification::centredLeft);
    g.setColour(colours::dim);
    g.setFont(juce::FontOptions(12.5f));
    g.drawText(U("Harmoniseur vocal · Doublage · Autotune · Chaîne de mixage   v") + KORAVOX_VERSION, 20, 40, 440, 18,
               juce::Justification::centredLeft);
    // kora strings motif
    for (int i = 0; i < 7; ++i) {
        g.setColour(colours::accent.withAlpha(0.15f + 0.08f * (float) i));
        g.drawLine(170.0f + 6.0f * (float) i, 12.0f, 182.0f + 6.0f * (float) i, 40.0f, 1.3f);
    }

    drawPanel(g, rMusic, U("Tonalité & harmonie"));
    drawPanel(g, rLead, U("Voix lead · Autotune & voix"));
    drawPanel(g, rDouble, U("Doublage (gauche / droite)"));
    drawPanel(g, rChoir, U("Chœur · 6 voix d'harmonie"));
    drawPanel(g, rEq, U("Égaliseur & de-esseur"));
    drawPanel(g, rComp, "Compresseur");
    drawPanel(g, rSpace, U("Espace · Écho & Reverb"));
    drawPanel(g, rOut, "Sortie");
}

void Content::resized() {
    // header
    prevBtn.setBounds(468, 16, 30, 30);
    presetBox.setBounds(502, 16, 296, 30);
    nextBtn.setBounds(802, 16, 30, 30);
    saveBtn.setBounds(842, 16, 70, 30);
    loadBtn.setBounds(916, 16, 70, 30);
    updateBtn.setBounds(996, 16, 146, 30);
    inMeter.setBounds(1150, 6, 34, 54);
    outMeter.setBounds(1190, 6, 34, 54);
    grMeter.setBounds(1230, 6, 40, 54);

    rMusic = { 10, 70, 400, 252 };
    rLead = { 420, 70, 450, 252 };
    rDouble = { 880, 70, 390, 252 };
    rChoir = { 10, 332, 1260, 300 };
    rEq = { 10, 642, 430, 248 };
    rComp = { 450, 642, 330, 248 };
    rSpace = { 790, 642, 340, 248 };
    rOut = { 1140, 642, 130, 248 };

    // music
    {
        int x0 = rMusic.getX() + 14, y0 = rMusic.getY() + 36;
        key.setBounds(x0, y0, 176, 42);
        scale.setBounds(x0 + 186, y0, 186, 42);
        mode.setBounds(x0, y0 + 50, 176, 42);
        chordRoot.setBounds(x0 + 186, y0 + 50, 92, 42);
        chordType.setBounds(x0 + 284, y0 + 50, 88, 42);
        keyDetectBtn.setBounds(x0, y0 + 102, 176, 28);
        keyStatus.setBounds(x0 + 186, y0 + 102, 186, 28);
        noteCaption.setBounds(x0, y0 + 140, 372, 16);
        noteDisplay.setBounds(x0, y0 + 156, 372, 40);
    }
    // lead
    {
        int x0 = rLead.getX() + 14, y0 = rLead.getY() + 38;
        leadMute.setBounds(rLead.getRight() - 178, rLead.getY() + 8, 166, 24);
        Knob* r1[] = { &correction, &retune, &tuneHuman, &flexTune, &tuneVib };
        for (int i = 0; i < 5; ++i) r1[i]->setBounds(x0 + i * 85, y0, 80, 100);
        Knob* r2[] = { &leadPitch, &leadFormant, &leadLevel };
        for (int i = 0; i < 3; ++i) r2[i]->setBounds(x0 + i * 85, y0 + 106, 80, 100);
        tunedCaption.setBounds(x0 + 262, y0 + 130, 160, 16);
        tunedDisplay.setBounds(x0 + 262, y0 + 146, 170, 30);
    }
    // doubler
    {
        int x0 = rDouble.getX() + 14, y0 = rDouble.getY() + 38;
        Knob* ks[] = { &dblLevel, &dblWidth, &dblTight, &dblDetune };
        for (int i = 0; i < 4; ++i) ks[i]->setBounds(x0 + i * 92, y0, 84, 110);
    }
    // choir
    {
        int x0 = rChoir.getX() + 12, y0 = rChoir.getY() + 40;
        harmLevel.setBounds(x0, y0, 70, 96);
        glide.setBounds(x0 + 74, y0, 70, 96);
        snap.setBounds(x0 + 148, y0, 70, 96);
        humanize.setBounds(x0, y0 + 112, 70, 96);
        sibGate.setBounds(x0 + 74, y0 + 112, 70, 96);
        midiInfo.setBounds(x0, y0 + 214, 220, 48);
        int sx = rChoir.getX() + 240;
        int sw = (rChoir.getRight() - 10 - sx) / koravox::kNumVoices;
        for (int i = 0; i < (int) strips.size(); ++i)
            strips[(size_t) i]->setBounds(sx + i * sw, rChoir.getY() + 14, sw - 6, 278);
    }
    // eq
    {
        int x0 = rEq.getX() + 14, y0 = rEq.getY() + 38;
        Knob* r1[] = { &inGain, &hpf, &eqLow, &eqMud };
        Knob* r2[] = { &eqPres, &eqAir, &deEss };
        for (int i = 0; i < 4; ++i) r1[i]->setBounds(x0 + i * 102, y0, 90, 96);
        for (int i = 0; i < 3; ++i) r2[i]->setBounds(x0 + i * 102, y0 + 104, 90, 96);
    }
    // comp
    {
        int x0 = rComp.getX() + 14, y0 = rComp.getY() + 38;
        compOn.setBounds(rComp.getRight() - 96, rComp.getY() + 8, 84, 24);
        Knob* r1[] = { &compThr, &compRatio, &compAtk };
        Knob* r2[] = { &compRel, &compGain };
        for (int i = 0; i < 3; ++i) r1[i]->setBounds(x0 + i * 100, y0, 90, 96);
        for (int i = 0; i < 2; ++i) r2[i]->setBounds(x0 + i * 100, y0 + 104, 90, 96);
        grMeter.setBounds(x0 + 218, y0 + 110, 40, 90);
    }
    // space
    {
        int x0 = rSpace.getX() + 12, y0 = rSpace.getY() + 38;
        echoMix.setBounds(x0, y0, 64, 96);
        echoFb.setBounds(x0 + 66, y0, 72, 96);
        echoDiv.setBounds(x0 + 146, y0 + 6, 172, 42);
        echoPP.setBounds(x0 + 146, y0 + 56, 120, 26);
        Knob* r2[] = { &revMix, &revSize, &revDamp, &revPre, &revWidth };
        for (int i = 0; i < 5; ++i) r2[i]->setBounds(x0 + i * 64, y0 + 104, 62, 96);
    }
    // out
    {
        int x0 = rOut.getX() + 10, y0 = rOut.getY() + 38;
        output.setBounds(x0, y0, 54, 96);
        mix.setBounds(x0 + 56, y0, 54, 96);
        limiter.setBounds(x0, y0 + 112, 110, 28);
    }
    // move the GR meter back to the header if it is placed in comp panel
}

// ============================================================================ editor
KoraVoxEditor::KoraVoxEditor(KoraVoxProcessor& p) : AudioProcessorEditor(p), content(p) {
    setLookAndFeel(&lnf);
    content.setLookAndFeel(&lnf);
    addAndMakeVisible(content);
    content.setBounds(0, 0, baseW, baseH);
    setResizable(true, true);
    setResizeLimits(baseW * 6 / 10, baseH * 6 / 10, baseW * 3 / 2, baseH * 3 / 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio((double) baseW / baseH);
    // Open at 85 % of the design size, smaller if the screen is small (older laptops often have
    // 1366x768 screens: the window and the host's title bar must still fit).
    float scale = 0.85f;
    if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) {
        const auto area = display->userArea;
        scale = juce::jmin(scale, (float) area.getWidth() * 0.95f / (float) baseW,
                           (float) (area.getHeight() - 60) * 0.95f / (float) baseH);
    }
    scale = juce::jmax(0.6f, scale);
    setSize(juce::roundToInt((float) baseW * scale), juce::roundToInt((float) baseH * scale));
}

KoraVoxEditor::~KoraVoxEditor() {
    content.setLookAndFeel(nullptr);
    setLookAndFeel(nullptr);
}

void KoraVoxEditor::resized() {
    float s = (float) getWidth() / (float) baseW;
    content.setTransform(juce::AffineTransform::scale(s));
}
