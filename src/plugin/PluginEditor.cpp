// Koddé e Kossam — editor
#include "PluginEditor.h"
#include "Presets.h"

using namespace kui;
using namespace kossam;
namespace ku = kossam::ui;

static juce::String U(const char* s) { return juce::String::fromUTF8(s); }
// upper case that also works for accented letters whatever the system locale
static juce::String upperFr(const juce::String& s) {
    auto r = s.toUpperCase();
    const char* pairs[][2] = { { "é", "É" }, { "è", "È" }, { "ê", "Ê" }, { "à", "À" }, { "â", "Â" }, { "ç", "Ç" }, { "ô", "Ô" }, { "î", "Î" }, { "û", "Û" }, { "ù", "Ù" } };
    for (auto& p : pairs) r = r.replace(U(p[0]), U(p[1]));
    return r;
}

// ============================================================================ small components
Toggle::Toggle(juce::AudioProcessorValueTreeState& st, const juce::String& id, const juce::String& text, const juce::String& style) {
    button.setButtonText(text);
    button.getProperties().set("style", style);
    addAndMakeVisible(button);
    att = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(st, id, button);
}

Choice::Choice(juce::AudioProcessorValueTreeState& st, const juce::String& id, const juce::String& cap, const juce::StringArray& itemsOverride)
    : caption(cap) {
    if (auto* prm = st.getParameter(id)) {
        juce::StringArray items = itemsOverride;
        if (items.isEmpty()) {
            if (auto* c = dynamic_cast<juce::AudioParameterChoice*>(prm)) items = c->choices;
            else if (auto* ip = dynamic_cast<juce::AudioParameterInt*>(prm))
                for (int v = ip->getRange().getStart(); v <= ip->getRange().getEnd(); ++v) items.add(prm->getText(ip->convertTo0to1((float) v), 64));
        }
        box.addItemList(items, 1);
    }
    addAndMakeVisible(box);
    att = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(st, id, box);
}
void Choice::resized() {
    auto r = getLocalBounds();
    if (caption.isNotEmpty()) r.removeFromTop(15);
    box.setBounds(r.withSizeKeepingCentre(r.getWidth(), std::min(r.getHeight(), 28)));
}
void Choice::paint(juce::Graphics& g) {
    if (caption.isEmpty()) return;
    g.setColour(colours::inkSoft);
    g.setFont(ku::spaced(9.5f, 0.1f, true));
    g.drawText(upperFr(caption), 2, 0, getWidth() - 4, 14, juce::Justification::centredLeft, true);
}

// ============================================================================ step sequencer
StepEditor::StepEditor(KossamProcessor& p, const char* m) : proc(p), mod(m) { startTimerHz(20); }
StepEditor::~StepEditor() { stopTimer(); }

void StepEditor::paint(juce::Graphics& g) {
    auto r = getLocalBounds().toFloat();
    ku::drawScreen(g, r);
    auto a = area();
    const int steps = (int) std::lround(proc.apvts.getRawParameterValue(ids::mod(mod.toRawUTF8(), "steps"))->load());
    const float w = a.getWidth() / 16.0f, mid = a.getCentreY();
    g.setColour(juce::Colours::white.withAlpha(0.12f));
    g.drawHorizontalLine((int) mid, a.getX(), a.getRight());
    for (int i = 0; i < 16; ++i) {
        const float v = proc.apvts.getRawParameterValue(ids::step(mod.toRawUTF8(), i))->load();
        auto cell = juce::Rectangle<float>(a.getX() + w * (float) i + 2.0f, a.getY(), w - 4.0f, a.getHeight());
        const bool used = i < steps;
        g.setColour(juce::Colours::white.withAlpha(used ? 0.05f : 0.02f));
        g.fillRoundedRectangle(cell, 2.0f);
        const float h = std::abs(v) * a.getHeight() * 0.5f;
        auto bar = v >= 0 ? juce::Rectangle<float>(cell.getX(), mid - h, cell.getWidth(), h) : juce::Rectangle<float>(cell.getX(), mid, cell.getWidth(), h);
        const auto c = used ? colours::accent : colours::dim;
        g.setColour(c.withAlpha(used ? 0.9f : 0.35f));
        g.fillRoundedRectangle(bar.withHeight(std::max(2.0f, bar.getHeight())), 2.0f);
        // the semitone value of the step (with the depth applied, on the pitch)
        if (used && w > 26.0f) {
            g.setColour(colours::muted.withAlpha(0.8f));
            g.setFont(ku::font(9.0f));
            g.drawText(juce::String(juce::roundToInt(v * 12.0f)), cell.withHeight(11).withY(a.getBottom() - 11), juce::Justification::centred);
        }
    }
}
void StepEditor::setFrom(juce::Point<float> p) {
    auto a = area();
    const int i = juce::jlimit(0, 15, (int) ((p.x - a.getX()) / (a.getWidth() / 16.0f)));
    float v = juce::jlimit(-1.0f, 1.0f, (a.getCentreY() - p.y) / (a.getHeight() * 0.5f));
    // values land on semitones (x 12) so a sequence plays real notes
    v = std::round(v * 12.0f) / 12.0f;
    if (auto* prm = proc.apvts.getParameter(ids::step(mod.toRawUTF8(), i))) {
        if (!touching[(size_t) i]) { prm->beginChangeGesture(); touching[(size_t) i] = true; }
        prm->setValueNotifyingHost(prm->convertTo0to1(v));
    }
    lastStep = i;
    repaint();
}
void StepEditor::mouseDown(const juce::MouseEvent& e) { setFrom(e.position); }
void StepEditor::mouseDrag(const juce::MouseEvent& e) { setFrom(e.position); }
void StepEditor::mouseUp(const juce::MouseEvent&) {
    for (int i = 0; i < 16; ++i)
        if (touching[(size_t) i]) {
            if (auto* prm = proc.apvts.getParameter(ids::step(mod.toRawUTF8(), i))) prm->endChangeGesture();
            touching[(size_t) i] = false;
        }
}

// ============================================================================ LFO view
LfoView::LfoView(KossamProcessor& p, const char* m, int s) : proc(p), mod(m), slot(s) { startTimerHz(30); }
LfoView::~LfoView() { stopTimer(); }
void LfoView::paint(juce::Graphics& g) {
    auto r = getLocalBounds().toFloat();
    ku::drawScreen(g, r);
    auto a = r.reduced(8.0f, 8.0f);
    LfoParams l;
    auto P = [this](const char* w) { return proc.apvts.getRawParameterValue(ids::mod(mod.toRawUTF8(), w))->load(); };
    l.shape = (ModShape) juce::jlimit(0, (int) ModShape::Count - 1, (int) std::lround(P("shape")));
    l.phase = P("phase"); l.smooth = P("smooth"); l.warp = P("warp");
    l.steps = (int) std::lround(P("steps"));
    for (int i = 0; i < 16; ++i) l.seq[(size_t) i] = proc.apvts.getRawParameterValue(ids::step(mod.toRawUTF8(), i))->load();
    g.setColour(juce::Colours::white.withAlpha(0.10f));
    g.drawHorizontalLine((int) a.getCentreY(), a.getX(), a.getRight());
    juce::Path path;
    const int N = 160;
    for (int i = 0; i <= N; ++i) {
        const double c = 2.0 * i / N;                 // two cycles
        const float v = lfoValue(l, c);
        const float x = a.getX() + a.getWidth() * (float) i / (float) N, y = a.getCentreY() - v * a.getHeight() * 0.45f;
        if (i == 0) path.startNewSubPath(x, y); else path.lineTo(x, y);
    }
    const bool on = P("on") > 0.5f;
    g.setColour(colours::accent.withAlpha(on ? 0.25f : 0.1f));
    g.strokePath(path, juce::PathStrokeType(4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(on ? colours::accent : colours::dim);
    g.strokePath(path, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    if (on) {
        const float v = proc.engine.modNow[slot].load();
        const float y = a.getCentreY() - v * a.getHeight() * 0.45f;
        g.setColour(colours::cream);
        g.fillEllipse(a.getRight() - 6.0f, y - 4.0f, 8.0f, 8.0f);
    }
}

// ============================================================================ tab pages
// every page: a power switch, its controls, a target and a depth
struct Content::ModPage : public juce::Component {
    ModPage(KossamProcessor& p, const char* m, int slot)
        : on(p.apvts, ids::mod(m, "on"), U("Actif"), "power"),
          shape(p.apvts, ids::mod(m, "shape"), "Forme"),
          sync(p.apvts, ids::mod(m, "sync"), U("Sur le tempo"), "power"),
          division(p.apvts, ids::mod(m, "div"), "Valeur"),
          target(p.apvts, ids::mod(m, "target"), "Cible"),
          steps(p.apvts, ids::mod(m, "steps"), "Pas"),
          view(p, m, slot), seq(p, m), proc(p), id(m) {
        rate.attach(p.apvts, ids::mod(m, "rate")); rate.setName("Vitesse");
        phase.attach(p.apvts, ids::mod(m, "phase")); phase.setName("Phase");
        smooth.attach(p.apvts, ids::mod(m, "smooth")); smooth.setName("Lissage");
        warp.attach(p.apvts, ids::mod(m, "warp")); warp.setName(U("Déformation"));
        depth.attach(p.apvts, ids::mod(m, "depth")); depth.setName("Profondeur");
        depth.setHint(U("Profondeur : sur la hauteur et le formant, 100 % = 12 demi-tons ; sur le mix, 100 % = tout le mix ; "
                        "sur la foule et le vocodeur, 100 % = 24 dB."));
        for (auto* c : std::initializer_list<juce::Component*> { &on, &shape, &sync, &division, &target, &steps, &rate, &phase, &smooth, &warp, &depth, &view, &seq })
            addAndMakeVisible(c);
    }
    void resized() override {
        auto r = getLocalBounds().reduced(14, 8);
        auto left = r.removeFromLeft(170);
        on.setBounds(left.removeFromTop(26).withWidth(110));
        left.removeFromTop(8);
        shape.setBounds(left.removeFromTop(46));
        left.removeFromTop(6);
        sync.setBounds(left.removeFromTop(26).withWidth(150));
        left.removeFromTop(4);
        division.setBounds(left.removeFromTop(46));
        rate.setBounds(division.getBounds().withHeight(64));
        auto right = r.removeFromRight(170);
        target.setBounds(right.removeFromTop(46));
        right.removeFromTop(6);
        depth.setBounds(right.removeFromTop(92).withSizeKeepingCentre(90, 92));
        r.reduce(12, 0);
        auto knobs = r.removeFromBottom(78);
        const int kw = 76;
        phase.setBounds(knobs.removeFromLeft(kw));
        smooth.setBounds(knobs.removeFromLeft(kw));
        warp.setBounds(knobs.removeFromLeft(kw));
        steps.setBounds(knobs.removeFromLeft(90).withSizeKeepingCentre(80, 46));
        r.removeFromBottom(6);
        view.setBounds(r);
        seq.setBounds(r);
    }
    void refresh() {
        const bool isSeq = std::lround(proc.apvts.getRawParameterValue(ids::mod(id, "shape"))->load()) == (int) ModShape::Sequence;
        const bool synced = proc.apvts.getRawParameterValue(ids::mod(id, "sync"))->load() > 0.5f;
        seq.setVisible(isSeq); view.setVisible(!isSeq);
        steps.setVisible(isSeq); warp.setVisible(!isSeq);
        division.setVisible(synced); rate.setVisible(!synced);
    }
    Toggle on;
    Choice shape;
    Toggle sync;
    Choice division, target, steps;
    Knob rate { Knob::Small }, phase { Knob::Small }, smooth { Knob::Small }, warp { Knob::Small }, depth { Knob::Big };
    LfoView view;
    StepEditor seq;
    KossamProcessor& proc;
    const char* id;
};

struct Content::AmPage : public juce::Component, private juce::Timer {
    explicit AmPage(KossamProcessor& p)
        : on(p.apvts, ids::mod("am", "on"), U("Actif"), "power"), target(p.apvts, ids::mod("am", "target"), "Cible"), proc(p) {
        atk.attach(p.apvts, ids::mod("am", "atk")); atk.setName("Attaque");
        rel.attach(p.apvts, ids::mod("am", "rel")); rel.setName(U("Relâche"));
        sens.attach(p.apvts, ids::mod("am", "sens")); sens.setName(U("Sensibilité"));
        depth.attach(p.apvts, ids::mod("am", "depth")); depth.setName("Profondeur");
        for (auto* c : std::initializer_list<juce::Component*> { &on, &target, &atk, &rel, &sens, &depth }) addAndMakeVisible(c);
        startTimerHz(30);
    }
    ~AmPage() override { stopTimer(); }
    void timerCallback() override { repaint(meter.toNearestInt().expanded(2)); }
    void paint(juce::Graphics& g) override {
        g.setColour(colours::inkSoft);
        g.setFont(ku::font(12.0f));
        g.drawFittedText(U("AM suit le niveau de la voix : plus la voix est forte, plus la cible bouge "
                           "(par exemple le formant : la bouche s'ouvre quand on chante fort)."),
                         text.toNearestInt(), juce::Justification::topLeft, 3);
        ku::drawScreen(g, meter);
        const float v = proc.engine.modNow[2].load();
        auto f = meter.reduced(4.0f);
        g.setColour(colours::accent);
        g.fillRoundedRectangle(f.withWidth(f.getWidth() * juce::jlimit(0.0f, 1.0f, v)), 2.0f);
    }
    void resized() override {
        auto r = getLocalBounds().reduced(14, 8);
        auto left = r.removeFromLeft(170);
        on.setBounds(left.removeFromTop(26).withWidth(110));
        auto right = r.removeFromRight(170);
        target.setBounds(right.removeFromTop(46));
        right.removeFromTop(6);
        depth.setBounds(right.removeFromTop(92).withSizeKeepingCentre(90, 92));
        r.reduce(12, 0);
        text = r.removeFromTop(50).toFloat();
        meter = r.removeFromTop(16).toFloat().withTrimmedLeft(4).withTrimmedRight(4);
        r.removeFromTop(10);
        auto k = r.removeFromTop(90);
        const int kw = k.getWidth() / 3;
        atk.setBounds(k.removeFromLeft(kw).withSizeKeepingCentre(86, 90));
        rel.setBounds(k.removeFromLeft(kw).withSizeKeepingCentre(86, 90));
        sens.setBounds(k.withSizeKeepingCentre(86, 90));
    }
    Toggle on;
    Choice target;
    Knob atk { Knob::Small }, rel { Knob::Small }, sens { Knob::Small }, depth { Knob::Big };
    KossamProcessor& proc;
    juce::Rectangle<float> text, meter;
};

struct Content::PtPage : public juce::Component, private juce::Timer {
    explicit PtPage(KossamProcessor& p)
        : on(p.apvts, ids::mod("pt", "on"), U("Actif"), "power"), centre(p.apvts, ids::mod("pt", "centre"), "Note centrale"),
          target(p.apvts, ids::mod("pt", "target"), "Cible"), proc(p) {
        range.attach(p.apvts, ids::mod("pt", "range")); range.setName("Plage");
        depth.attach(p.apvts, ids::mod("pt", "depth")); depth.setName("Profondeur");
        for (auto* c : std::initializer_list<juce::Component*> { &on, &centre, &target, &range, &depth }) addAndMakeVisible(c);
        startTimerHz(15);
    }
    ~PtPage() override { stopTimer(); }
    void timerCallback() override { repaint(); }
    void paint(juce::Graphics& g) override {
        g.setColour(colours::inkSoft);
        g.setFont(ku::font(12.0f));
        g.drawFittedText(U("PT suit la note chantée : au-dessus de la note centrale la cible monte, en dessous elle descend "
                           "(par exemple le formant suit la mélodie)."), text.toNearestInt(), juce::Justification::topLeft, 3);
        ku::drawScreen(g, screen);
        const float m = proc.engine.sungMidi.load();
        g.setColour(colours::cream);
        g.setFont(ku::font(22.0f, true));
        g.drawText(m > 0 ? noteLabel(m) : U("—"), screen, juce::Justification::centred);
    }
    void resized() override {
        auto r = getLocalBounds().reduced(14, 8);
        auto left = r.removeFromLeft(170);
        on.setBounds(left.removeFromTop(26).withWidth(110));
        left.removeFromTop(8);
        centre.setBounds(left.removeFromTop(46));
        auto right = r.removeFromRight(170);
        target.setBounds(right.removeFromTop(46));
        right.removeFromTop(6);
        depth.setBounds(right.removeFromTop(92).withSizeKeepingCentre(90, 92));
        r.reduce(12, 0);
        text = r.removeFromTop(50).toFloat();
        auto row = r.removeFromTop(92);
        screen = row.removeFromLeft(160).withSizeKeepingCentre(150, 54).toFloat();
        range.setBounds(row.removeFromLeft(110).withSizeKeepingCentre(86, 90));
    }
    Toggle on;
    Choice centre, target;
    Knob range { Knob::Small }, depth { Knob::Big };
    KossamProcessor& proc;
    juce::Rectangle<float> text, screen;
};

struct Content::VocPage : public juce::Component, private juce::Timer {
    explicit VocPage(KossamProcessor& p)
        : on(p.apvts, ids::voc("on"), U("Actif"), "power"), type(p.apvts, ids::voc("type"), "Type"),
          source(p.apvts, ids::voc("source"), "Notes"), chord(p.apvts, ids::voc("chord"), "Accord"),
          octave(p.apvts, ids::voc("oct"), "Octave"), key(p.apvts, ids::key, U("Tonalité")), scale(p.apvts, ids::scale, "Gamme"), proc(p) {
        timbre.attach(p.apvts, ids::voc("timbre")); timbre.setName("Timbre");
        timbre.setHint(U("Timbre du synthé : 0 % = dents de scie (talkbox classique), 100 % = carré (plus creux)."));
        detune.attach(p.apvts, ids::voc("detune")); detune.setName(U("Désaccord"));
        glide.attach(p.apvts, ids::voc("glide")); glide.setName("Glisse");
        glide.setHint(U("Glisse : passage d'une note à l'autre quand on joue au clavier MIDI (sur la voix, le synthé suit "
                        "exactement vos glissés et votre vibrato)."));
        sib.attach(p.apvts, ids::voc("sib")); sib.setName("Consonnes");
        sib.setHint(U("Garde les s, ch, t de la voix pour que les paroles restent claires."));
        level.attach(p.apvts, ids::voc("lvl")); level.setName("Niveau");
        for (auto* c : std::initializer_list<juce::Component*> { &on, &type, &source, &chord, &octave, &key, &scale, &timbre, &detune, &glide, &sib, &level })
            addAndMakeVisible(c);
        source.box.setTooltip(U("Clavier MIDI : jouez les notes sur une piste MIDI dirigée vers Koddé e Kossam (comme le talkbox de "
                                "California Love). Suit la voix : le synthé joue exactement ce que vous chantez (glissés, vibrato). "
                                "Accord sur la voix : un accord de la tonalité sur la note chantée."));
        key.box.setTooltip(U("Auto : Koddé e Kossam trouve la tonalité en écoutant la voix (environ 2 secondes de chant)."));
        startTimerHz(10);
    }
    ~VocPage() override { stopTimer(); }
    void timerCallback() override {
        repaint(info.toNearestInt());
        scale.setAlpha(proc.apvts.getRawParameterValue(ids::key)->load() < 0.5f ? 0.45f : 1.0f);
    }
    void paint(juce::Graphics& g) override {
        ku::drawScreen(g, info);
        juce::String t;
        const int src = (int) std::lround(proc.apvts.getRawParameterValue(ids::voc("source"))->load());
        const int held = proc.heldNoteCount.load();
        if (src == 0) {
            if (held == 0) t = U("Clavier MIDI : aucune note (le synthé suit la voix en attendant)");
            else {
                t = U("Notes MIDI : ");
                for (int i = 0; i < std::min(held, 8); ++i) t << noteLabel((float) proc.heldNotes[i].load()) << " ";
            }
        } else {
            const float m = proc.engine.outMidi.load();
            t = U("Le synthé suit la voix : ") + (m > 0 ? noteLabel(m) : U("—"));
        }
        t << U("   ·   ") << proc.engine.vocPlaying.load() << U(" note(s) jouée(s)");
        g.setColour(colours::cream);
        g.setFont(ku::font(12.0f));
        g.drawText(t, info.reduced(10.0f, 0.0f), juce::Justification::centredLeft, true);
    }
    void resized() override {
        auto r = getLocalBounds().reduced(14, 8);
        auto left = r.removeFromLeft(170);
        on.setBounds(left.removeFromTop(26).withWidth(110));
        left.removeFromTop(8);
        type.setBounds(left.removeFromTop(46));
        left.removeFromTop(6);
        source.setBounds(left.removeFromTop(46));
        auto right = r.removeFromRight(170);
        level.setBounds(right.removeFromTop(92).withSizeKeepingCentre(90, 92));
        right.removeFromTop(4);
        octave.setBounds(right.removeFromTop(46));
        r.reduce(12, 0);
        info = r.removeFromBottom(28).toFloat();
        r.removeFromBottom(8);
        auto combos = r.removeFromTop(46);
        const int cw = combos.getWidth() / 3;
        chord.setBounds(combos.removeFromLeft(cw).reduced(4, 0));
        key.setBounds(combos.removeFromLeft(cw).reduced(4, 0));
        scale.setBounds(combos.reduced(4, 0));
        r.removeFromTop(6);
        auto k = r;
        const int kw = k.getWidth() / 4;
        for (auto* kn : { &timbre, &detune, &glide, &sib }) kn->setBounds(k.removeFromLeft(kw).withSizeKeepingCentre(86, std::min(90, k.getHeight())));
    }
    Toggle on;
    Choice type, source, chord, octave, key, scale;
    Knob timbre { Knob::Small }, detune { Knob::Small }, glide { Knob::Small }, sib { Knob::Small }, level { Knob::Big };
    KossamProcessor& proc;
    juce::Rectangle<float> info;
};

struct Content::ChoirPage : public juce::Component, private juce::Timer {
    explicit ChoirPage(KossamProcessor& p)
        : on(p.apvts, ids::choir("on"), U("Actif"), "power"), chord(p.apvts, ids::choir("chord"), "Accord"),
          key(p.apvts, ids::key, U("Tonalité")), scale(p.apvts, ids::scale, "Gamme"), proc(p) {
        singers.attach(p.apvts, ids::choir("singers")); singers.setName("Chanteurs");
        width.attach(p.apvts, ids::choir("width")); width.setName("Largeur");
        human.attach(p.apvts, ids::choir("human")); human.setName("Humain");
        human.setHint(U("Humain : chacun chante à sa façon (petits écarts de justesse, vibrato, départs un peu décalés). "
                        "0 % : un groupe très carré ; 100 % : une vraie foule."));
        variety.attach(p.apvts, ids::choir("variety")); variety.setName("Timbres");
        variety.setHint(U("Timbres : à quel point les voix sont différentes (petites et grandes personnes, voix claires ou "
                          "sombres). Toutes chantent votre mélodie, dans votre tonalité."));
        dist.attach(p.apvts, ids::choir("dist")); dist.setName("Distance");
        dist.setHint(U("Distance : de la chorale juste devant vous (0 %) à la foule d'un stade (100 %)."));
        level.attach(p.apvts, ids::choir("lvl")); level.setName("Niveau");
        for (auto* c : std::initializer_list<juce::Component*> { &on, &chord, &key, &scale, &singers, &variety, &width, &human, &dist, &level })
            addAndMakeVisible(c);
        singers.setHint(U("Chanteurs : 2 à 4 = doublage, au-delà = chorale puis foule. Chaque chanteur est une voix à part."));
        chord.box.setTooltip(U("Unisson : tout le monde chante votre mélodie. Selon la gamme : tierce et quinte prises dans la "
                               "tonalité (reste juste avec la musique). Hommes + femmes : une partie de la foule chante à l'octave."));
        key.box.setTooltip(U("Auto : Koddé e Kossam trouve la tonalité en écoutant la voix (environ 2 secondes de chant)."));
        startTimerHz(10);
    }
    ~ChoirPage() override { stopTimer(); }
    void timerCallback() override {
        repaint(info.toNearestInt().expanded(2));
        scale.setAlpha(proc.apvts.getRawParameterValue(ids::key)->load() < 0.5f ? 0.45f : 1.0f);
    }
    void paint(juce::Graphics& g) override {
        // the crowd: a dot per singer, spread by the width, one row per chord note
        ku::drawScreen(g, info);
        const bool active = proc.apvts.getRawParameterValue(ids::choir("on"))->load() > 0.5f;
        const int n = (int) std::lround(proc.apvts.getRawParameterValue(ids::choir("singers"))->load());
        const float w = proc.apvts.getRawParameterValue(ids::choir("width"))->load();
        auto a = info.reduced(10.0f, 6.0f);
        auto text = a.removeFromBottom(14.0f);
        juce::Random rnd(1234);
        for (int i = 0; i < n; ++i) {
            const float pan = (n > 1 ? (float) i / (float) (n - 1) * 2.0f - 1.0f : 0.0f) * w;
            const float x = a.getCentreX() + pan * a.getWidth() * 0.5f + (rnd.nextFloat() - 0.5f) * 4.0f;
            const int row = i % 4;
            const float y = a.getBottom() - 4.0f - (float) row * (a.getHeight() - 8.0f) / 3.0f + (rnd.nextFloat() - 0.5f) * 3.0f;
            g.setColour((active ? colours::accent : colours::dim).withAlpha(active ? 0.55f + 0.45f * (float) (3 - row) / 3.0f : 0.5f));
            g.fillEllipse(x - 2.6f, y - 2.6f, 5.2f, 5.2f);
        }
        juce::String t;
        if (!active) t = U("Foule coupée");
        else {
            juce::StringArray notes;
            for (int j = 0; j < 4; ++j) {
                const float m = proc.engine.choirNotes[j].load();
                if (m > 0 && !notes.contains(noteLabel(m))) notes.add(noteLabel(m));
            }
            t = juce::String(n) + U(" chanteurs") + (notes.isEmpty() ? juce::String() : U("  ·  ") + notes.joinIntoString(" "));
        }
        g.setColour(colours::cream);
        g.setFont(ku::font(11.0f));
        g.drawText(t, text, juce::Justification::centred, true);
    }
    void resized() override {
        auto r = getLocalBounds().reduced(14, 8);
        auto left = r.removeFromLeft(200);
        on.setBounds(left.removeFromTop(26).withWidth(110));
        left.removeFromTop(6);
        chord.setBounds(left.removeFromTop(46).withTrimmedRight(30));
        left.removeFromTop(8);
        info = left.toFloat().withTrimmedRight(8);
        auto right = r.removeFromRight(150);
        level.setBounds(right.removeFromTop(92).withSizeKeepingCentre(90, 92));
        r.reduce(12, 0);
        auto combos = r.removeFromTop(46);
        key.setBounds(combos.removeFromLeft(combos.getWidth() / 2).reduced(4, 0));
        scale.setBounds(combos.reduced(4, 0));
        r.removeFromTop(10);
        auto k = r;
        const int kw = k.getWidth() / 5;
        for (auto* kn : { &singers, &variety, &width, &human, &dist }) kn->setBounds(k.removeFromLeft(kw).withSizeKeepingCentre(80, std::min(92, k.getHeight())));
    }
    Toggle on;
    Choice chord, key, scale;
    Knob singers { Knob::Small }, variety { Knob::Small }, width { Knob::Small }, human { Knob::Small }, dist { Knob::Small }, level { Knob::Big };
    KossamProcessor& proc;
    juce::Rectangle<float> info;
};

// ============================================================================ content
Content::Content(KossamProcessor& p)
    : proc(p),
      flatten(p.apvts, ids::flatten, "FLATTEN", "chip"),
      link(p.apvts, ids::link, "LIER", "chip"),
      fine(p.apvts, ids::fine, "FIN", "chip"),
      voiceOn(p.apvts, ids::voiceOn, "Voix", "power"),
      limiter(p.apvts, ids::limiter, "Limiteur", "power"),
      autotune(p.apvts, ids::tune, "AUTOTUNE", "chip"),
      flatNote(p.apvts, ids::flatNote, "") {
    for (auto* c : std::initializer_list<juce::Component*> { &presetBox, &prevBtn, &nextBtn, &saveBtn, &loadBtn, &updateBtn,
                                                            &pitch, &formant, &mix, &voiceLvl, &outLvl, &flatten, &link, &fine,
                                                            &voiceOn, &limiter, &autotune, &flatNote })
        addAndMakeVisible(c);

    pitch.attach(p.apvts, ids::pitch); pitch.setName("HAUTEUR");
    formant.attach(p.apvts, ids::formant); formant.setName("FORMANT");
    mix.attach(p.apvts, ids::mix); mix.setName("MIX");
    voiceLvl.attach(p.apvts, ids::voiceLvl); voiceLvl.setName("Niveau voix");
    outLvl.attach(p.apvts, ids::outLvl); outLvl.setName("Sortie");
    for (auto* k : { &pitch, &formant, &mix }) {
        k->label.setVisible(false);            // the title is engraved above the gold socket
        k->slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 110, 18);
        k->slider.setColour(juce::Slider::textBoxTextColourId, juce::Colour(0xff2a0810));
    }
    pitch.setHint(U("Hauteur : monte ou descend la voix, sans changer sa durée. Sans « FIN », par demi-tons (-12 à +12) ; "
                    "avec « FIN », au cent près."));
    formant.setHint(U("Formant : le timbre (la bouche, la taille de la personne), sans changer la note. "
                      "Vers le bas : voix plus grosse ; vers le haut : voix plus petite."));
    mix.setHint(U("Mix : mélange entre la voix d'origine (0 %) et la voix transformée (100 %)."));
    flatten.button.setTooltip(U("Flatten : toute la voix chantée sur une seule note (effet robot). Hauteur et modulations "
                                "s'ajoutent à cette note."));
    link.button.setTooltip(U("Lier : la hauteur et le formant bougent ensemble (en gardant leur écart)."));
    fine.button.setTooltip(U("Fin : les boutons Hauteur et Formant au cent près (sinon par demi-tons)."));
    voiceOn.button.setTooltip(U("Coupez la voix transformée pour n'entendre que le vocodeur et / ou la foule."));
    flatNote.box.setTooltip(U("Note du Flatten"));
    autotune.button.setTooltip(U("Autotune : cale la voix et tous les effets sur les notes de la tonalité. "
                                 "Coupé (par défaut) : rien n'est corrigé, chaque voix garde la justesse naturelle du chanteur. "
                                 "Laissez-le coupé pour utiliser votre propre autotune (KoraVox, YO WELL...) avant Koddé e Kossam."));

    // Lier: moving one big knob moves the other by the same amount (only the knob being dragged leads)
    auto startLink = [this](int lead) {
        linkStartPitch = proc.apvts.getRawParameterValue(ids::pitch)->load();
        linkStartFormant = proc.apvts.getRawParameterValue(ids::formant)->load();
        linkLead = proc.apvts.getRawParameterValue(ids::link)->load() > 0.5f ? lead : 0;
        if (linkLead != 0)
            if (auto* f = proc.apvts.getParameter(lead == 1 ? ids::formant : ids::pitch)) f->beginChangeGesture();
    };
    auto endLink = [this](int lead) {
        if (linkLead == lead)
            if (auto* f = proc.apvts.getParameter(lead == 1 ? ids::formant : ids::pitch)) f->endChangeGesture();
        linkLead = 0;
    };
    pitch.slider.onDragStart = [startLink] { startLink(1); };
    pitch.slider.onDragEnd = [endLink] { endLink(1); };
    pitch.slider.onValueChange = [this] {
        if (linkLead != 1) return;
        if (auto* f = proc.apvts.getParameter(ids::formant))
            f->setValueNotifyingHost(f->convertTo0to1(juce::jlimit(-12.0f, 12.0f, linkStartFormant + ((float) pitch.slider.getValue() - linkStartPitch))));
    };
    formant.slider.onDragStart = [startLink] { startLink(2); };
    formant.slider.onDragEnd = [endLink] { endLink(2); };
    formant.slider.onValueChange = [this] {
        if (linkLead != 2) return;
        if (auto* f = proc.apvts.getParameter(ids::pitch))
            f->setValueNotifyingHost(f->convertTo0to1(juce::jlimit(-12.0f, 12.0f, linkStartPitch + ((float) formant.slider.getValue() - linkStartFormant))));
    };

    // tabs
    const char* names[] = { "M1", "M2", "AM", "PT", "VOCODEUR", "FOULE" };
    const char* tips[] = { "Modulateur 1 : LFO ou séquence de 16 pas", "Modulateur 2 : LFO ou séquence de 16 pas",
                           "AM : suit le niveau de la voix", "PT : suit la note chantée",
                           "Vocodeur / talkbox (California Love)", "Foule : la voix devient une foule qui chante en accord" };
    for (int t = 0; t < NumTabs; ++t) {
        auto& b = tabs[(size_t) t];
        b.setButtonText(names[t]);
        b.getProperties().set("style", "tab");
        b.setTooltip(U(tips[t]));
        b.onClick = [this, t] { showTab(t); };
        addAndMakeVisible(b);
    }
    pages[M1] = std::make_unique<ModPage>(proc, "m1", 0);
    pages[M2] = std::make_unique<ModPage>(proc, "m2", 1);
    pages[AM] = std::make_unique<AmPage>(proc);
    pages[PT] = std::make_unique<PtPage>(proc);
    pages[Vocoder] = std::make_unique<VocPage>(proc);
    pages[Choir] = std::make_unique<ChoirPage>(proc);
    for (auto& pg : pages) addChildComponent(*pg);

    // presets / updates
    presetBox.setTextWhenNothingSelected(U("Préréglages..."));
    presetBox.onChange = [this] { presetChosen(); };
    prevBtn.onClick = [this] { stepPreset(-1); };
    nextBtn.onClick = [this] { stepPreset(1); };
    saveBtn.onClick = [this] { savePreset(); };
    loadBtn.onClick = [this] { loadPresetFile(); };
    for (auto* b : { &prevBtn, &nextBtn }) b->getProperties().set("fontSize", 19.0f);
    rebuildPresetMenu();
    updateBtn.onClick = [this] { updateClicked(); };
    refreshUpdateButton();
    if (Updater::autoCheckEnabled()) updater->check(false);

    setSize(W, H);
    // window size: saved with the project, else the one chosen last time
    juce::String saved = proc.uiLayout;
    if (saved.isEmpty()) saved = KossamProcessor::defaultLayoutFile().loadFileAsString().trim();
    savedLayout = saved;
    if (saved.startsWith("scale=")) scaleMemory = juce::jlimit(0.0f, 2.0f, saved.fromFirstOccurrenceOf("=", false, false).getFloatValue());
    const juce::String tabSaved = proc.apvts.state.getProperty("uiTab", "").toString();
    showTab(tabSaved.isNotEmpty() ? juce::jlimit(0, NumTabs - 1, tabSaved.getIntValue()) : (int) Vocoder);
    knownLayoutSerial = proc.uiLayoutSerial;
    refreshFine();
    startTimerHz(30);
}

Content::~Content() {
    stopTimer();
    if (layoutDirtyTicks > 0) {
        auto f = KossamProcessor::defaultLayoutFile();
        f.getParentDirectory().createDirectory();
        f.replaceWithText("scale=" + juce::String(scaleMemory, 2));
    }
}

void Content::showTab(int t) {
    tab = juce::jlimit(0, NumTabs - 1, t);
    for (int i = 0; i < NumTabs; ++i) {
        pages[(size_t) i]->setVisible(i == tab);
        tabs[(size_t) i].setToggleState(i == tab, juce::dontSendNotification);
    }
    proc.apvts.state.setProperty("uiTab", tab, nullptr);
    repaint();
}

void Content::setScaleMemory(float s) {
    if (std::abs(s - scaleMemory) < 0.001f) return;
    scaleMemory = s;
    proc.uiLayout = "scale=" + juce::String(s, 2);
    layoutDirtyTicks = 15;
}

void Content::refreshFine() {
    const bool f = proc.apvts.getRawParameterValue(ids::fine)->load() > 0.5f;
    lastFine = f;
    for (auto* k : { &pitch, &formant }) {
        k->slider.setRange(-12.0, 12.0, f ? 0.01 : 1.0);
        k->slider.textFromValueFunction = [f](double v) {
            if (f) return (v > 0 ? "+" : "") + juce::String(juce::roundToInt(v * 100.0)) + " cents";
            return (v > 0 ? "+" : "") + juce::String(juce::roundToInt(v)) + U(" demi-ton") + (std::abs(v) >= 1.5 ? "s" : "");
        };
        k->slider.updateText();
    }
}

// ---------------------------------------------------------------- presets
void Content::rebuildPresetMenu() {
    presetBox.clear(juce::dontSendNotification);
    auto& list = factoryPresets();
    juce::String lastCat;
    for (size_t i = 0; i < list.size(); ++i) {
        juce::String cat = U(list[i].category);
        if (cat != lastCat) { presetBox.addSectionHeading(cat); lastCat = cat; }
        presetBox.addItem(U(list[i].name), (int) i + 1);
    }
    userPresets.clear();
    for (auto& f : KossamProcessor::userPresetFolder().findChildFiles(juce::File::findFiles, false, "*.kkpreset")) userPresets.add(f);
    if (!userPresets.isEmpty()) {
        presetBox.addSectionHeading("Mes presets");
        for (int k = 0; k < userPresets.size(); ++k) presetBox.addItem(userPresets[k].getFileNameWithoutExtension(), 1000 + k);
    }
    bool found = false;
    for (int i = 0; i < presetBox.getNumItems(); ++i)
        if (presetBox.getItemText(i) == proc.currentPresetName) { presetBox.setSelectedItemIndex(i, juce::dontSendNotification); found = true; break; }
    if (!found) presetBox.setText(proc.currentPresetName, juce::dontSendNotification);
}
void Content::presetChosen() {
    const int id = presetBox.getSelectedId();
    if (id <= 0) return;
    if (id < 1000) proc.setCurrentProgram(id - 1);
    else if (id - 1000 < userPresets.size()) proc.loadUserPreset(userPresets[id - 1000]);
}
void Content::stepPreset(int delta) {
    const int n = (int) factoryPresets().size();
    const int cur = presetBox.getSelectedId();
    int idx = (cur > 0 && cur < 1000) ? cur - 1 : proc.getCurrentProgram();
    idx = (idx + delta + n) % n;
    presetBox.setSelectedId(idx + 1, juce::sendNotificationSync);
}
void Content::savePreset() {
    chooser = std::make_unique<juce::FileChooser>(U("Enregistrer le preset Koddé e Kossam"),
        KossamProcessor::userPresetFolder().getChildFile("Mon preset.kkpreset"), "*.kkpreset");
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
        [this](const juce::FileChooser& fc) {
            auto f = fc.getResult();
            if (f == juce::File()) return;
            f = f.withFileExtension("kkpreset");
            proc.saveUserPreset(f, f.getFileNameWithoutExtension());
            rebuildPresetMenu();
        });
}
void Content::loadPresetFile() {
    chooser = std::make_unique<juce::FileChooser>(U("Ouvrir un preset Koddé e Kossam"), KossamProcessor::userPresetFolder(), "*.kkpreset");
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this](const juce::FileChooser& fc) {
            auto f = fc.getResult();
            if (f.existsAsFile() && proc.loadUserPreset(f)) rebuildPresetMenu();
        });
}

// ---------------------------------------------------------------- updates
void Content::refreshUpdateButton() {
    auto i = updater->getInfo();
    juce::String text, tip;
    bool highlight = false;
    switch (i.state) {
        case Updater::State::Checking:   text = U("Vérification..."); break;
        case Updater::State::Available:  text = U("Mise à jour v") + i.latestVersion; highlight = true;
                                         tip = U("Une nouvelle version de Koddé e Kossam est disponible. Cliquez pour l'installer."); break;
        case Updater::State::Downloading: text = U("Téléchargement ") + juce::String(juce::roundToInt(i.progress * 100)) + " %"; highlight = true; break;
        case Updater::State::Downloaded: text = U("Installer v") + i.latestVersion; highlight = true; tip = U("Relancer l'installeur téléchargé"); break;
        case Updater::State::UpToDate:   text = U("À jour  v") + Updater::currentVersion(); tip = U("Koddé e Kossam est à jour."); break;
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
        updateClicked();
    } else if (i.state == Updater::State::Downloaded && previous == Updater::State::Downloading) {
        juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::NoIcon)
            .withTitle(U("Installation de Koddé e Kossam v") + i.latestVersion)
            .withMessage(U("L'installeur de la nouvelle version vient de s'ouvrir.\n\nEnregistrez votre projet avant de continuer : "
                           "l'installeur vous proposera de fermer Cubase pour remplacer le plugin. Vos réglages sont conservés."))
            .withButton("OK"), nullptr);
    } else if (i.state == Updater::State::Failed && previous == Updater::State::Downloading) {
        juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::WarningIcon)
            .withTitle(U("Mise à jour")).withMessage(i.error + U("\n\nVous pouvez télécharger l'installeur sur la page GitHub."))
            .withButton("OK"), nullptr);
    }
}
void Content::updateClicked() {
    auto i = updater->getInfo();
    if (i.state == Updater::State::Downloading || i.state == Updater::State::Checking) return;
    juce::SharedResourcePointer<Updater> up;
    if (i.state == Updater::State::Available || i.state == Updater::State::Downloaded) {
        const juce::String notes = i.notes.isNotEmpty() ? i.notes.substring(0, 1200) : juce::String();
        juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::NoIcon)
            .withTitle(U("Koddé e Kossam v") + i.latestVersion + U(" est disponible"))
            .withMessage(U("Version installée : v") + Updater::currentVersion() + U("\nNouvelle version : v") + i.latestVersion
                         + (notes.isNotEmpty() ? "\n\n" + notes : juce::String()))
            .withButton(U("Télécharger et installer")).withButton(U("Voir sur GitHub")).withButton(U("Plus tard")),
            [up](int r) { if (r == 1) up->downloadAndInstall(); else if (r == 2) up->openReleasePage(); });
        return;
    }
    juce::PopupMenu m;
    m.addSectionHeader(U("Koddé e Kossam v") + Updater::currentVersion());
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

// ---------------------------------------------------------------- live
void Content::timerCallback() {
    refreshUpdateButton();
    const bool f = proc.apvts.getRawParameterValue(ids::fine)->load() > 0.5f;
    if (f != lastFine) refreshFine();
    if (presetBox.getText() != proc.currentPresetName && !presetBox.isPopupActive()) rebuildPresetMenu();
    if (auto* mp = dynamic_cast<ModPage*>(pages[(size_t) tab].get())) mp->refresh();
    // Flatten note box only means something with Flatten on
    flatNote.setAlpha(proc.apvts.getRawParameterValue(ids::flatten)->load() > 0.5f ? 1.0f : 0.55f);
    repaint(benderArea());                                      // live modulation marks and note display
    for (int t = 0; t < NumTabs; ++t) repaint(tabs[(size_t) t].getBounds().expanded(4));
    if (proc.uiLayoutSerial != knownLayoutSerial) {
        knownLayoutSerial = proc.uiLayoutSerial;
        if (proc.uiLayout.startsWith("scale=")) {
            const float s = proc.uiLayout.fromFirstOccurrenceOf("=", false, false).getFloatValue();
            if (s > 0.0f && std::abs(s - scaleMemory) > 0.001f) { scaleMemory = s; if (onScaleRestored) onScaleRestored(s); }
        }
    }
    if (layoutDirtyTicks > 0 && --layoutDirtyTicks == 0) {
        auto file = KossamProcessor::defaultLayoutFile();
        file.getParentDirectory().createDirectory();
        file.replaceWithText("scale=" + juce::String(scaleMemory, 2));
    }
    if (++footerTick >= 30) {
        footerTick = 0;
        const double sr = proc.getSampleRate();
        juce::String t = (sr > 0 ? juce::String(sr / 1000.0, sr == 44100.0 ? 1 : 0) + " kHz" : U("— kHz")) + U("     Latence ")
                         + juce::String(sr > 0 ? 1000.0 * proc.getLatencySamples() / sr : 0.0, 1) + " ms";
        if (t != footerText) { footerText = t; repaint(0, H - footerH, W, footerH); }
    }
}

// is a modulator (or the AM / PT) active on this target?
static bool modulated(KossamProcessor& p, ModTarget t) {
    for (const char* m : { "m1", "m2", "am", "pt" })
        if (p.apvts.getRawParameterValue(ids::mod(m, "on"))->load() > 0.5f
            && (int) std::lround(p.apvts.getRawParameterValue(ids::mod(m, "target"))->load()) == (int) t
            && std::abs(p.apvts.getRawParameterValue(ids::mod(m, "depth"))->load()) > 0.001f)
            return true;
    return false;
}

void Content::paint(juce::Graphics& g) {
    const float w = (float) W, h = (float) H;
    // the frame: dark wine metal
    juce::ColourGradient bg(juce::Colour(0xff2a0a12), 0, 0, juce::Colour(0xff14050a), 0, h, false);
    g.setGradientFill(bg);
    g.fillAll();
    g.setTiledImageFill(ku::brushedTexture(), 0, 0, 1.0f);
    g.fillAll();

    // ---- header
    const float hh = (float) headerH;
    juce::ColourGradient hg(juce::Colour(0xff6e2233), 0, 0, juce::Colour(0xff3b0e19), 0, hh, false);
    g.setGradientFill(hg);
    g.fillRect(0.0f, 0.0f, w, hh);
    g.setTiledImageFill(ku::brushedLightTexture(), 0, 0, 1.0f);
    g.fillRect(0.0f, 0.0f, w, hh);
    g.setColour(juce::Colours::white.withAlpha(0.18f));
    g.drawHorizontalLine(0, 0, w);
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.drawHorizontalLine(headerH - 1, 0, w);
    ku::drawScrew(g, { 9.0f, 9.0f }, 3.0f, 0.6f);
    ku::drawScrew(g, { 9.0f, hh - 9.0f }, 3.0f, 2.1f);
    ku::drawScrew(g, { w - 9.0f, 9.0f }, 3.0f, 1.2f);
    ku::drawScrew(g, { w - 9.0f, hh - 9.0f }, 3.0f, 0.2f);
    // logo
    const auto lf = ku::font(25.0f, true).withExtraKerningFactor(-0.01f);
    const juce::String a = U("Koddé e "), b = U("Kossam");
    const float aw = juce::GlyphArrangement::getStringWidth(lf, a), bw = juce::GlyphArrangement::getStringWidth(lf, b);
    g.setFont(lf);
    g.setColour(juce::Colours::black.withAlpha(0.5f));
    g.drawText(a + b, 25, 6, (int) (aw + bw) + 6, 30, juce::Justification::centredLeft);
    g.setColour(colours::cream);
    g.drawText(a, 24, 5, (int) aw + 4, 30, juce::Justification::centredLeft);
    {
        juce::ColourGradient gg(juce::Colour(0xffffe39a), 0, 8, juce::Colour(0xffc28a2e), 0, 32, false);
        g.setGradientFill(gg);
        g.drawText(b, 24 + (int) aw, 5, (int) bw + 4, 30, juce::Justification::centredLeft);
    }
    ku::drawBrandMark(g, { 24.0f + aw + bw + 12.0f, 9.0f, 64.0f, 22.0f });
    g.setFont(ku::font(9.5f));
    const float mbw = juce::GlyphArrangement::getStringWidth(ku::font(9.5f), "Made By ");
    g.setColour(colours::inkDim);
    g.drawText("Made By ", 25, 38, 60, 12, juce::Justification::centredLeft);
    g.setColour(juce::Colour(0xfff2c869));
    g.setFont(ku::font(9.5f, true));
    g.drawText("Diagnostic Music (Khus)", 25 + (int) mbw, 38, 200, 12, juce::Justification::centredLeft);

    // ---- motif band
    const float by = hh, bh = (float) bandH;
    g.setColour(juce::Colour(0xff1c060c));
    g.fillRect(0.0f, by, w, bh);
    ku::drawMotifBand(g, { 0.0f, by + 2.0f, w, bh - 4.0f }, 0.6f, false);

    // ---- bender plate
    auto bp = benderArea().toFloat();
    ku::drawPlate(g, bp, "", "", 0, 0.3f);
    // gold sockets behind the two big knobs and the mix (anodised gold discs with engraved scale),
    // the title engraved on the plate above each one
    auto disc = [&](juce::Point<float> c, float rad) {
        g.setColour(juce::Colours::black.withAlpha(0.45f));
        g.fillEllipse(c.x - rad + 2, c.y - rad + 4, rad * 2, rad * 2);
        juce::ColourGradient gold(juce::Colour(0xfff4d17a), c.x - rad * 0.6f, c.y - rad, juce::Colour(0xffa06a22), c.x + rad * 0.5f, c.y + rad, false);
        gold.addColour(0.45, juce::Colour(0xffd9a845));
        g.setGradientFill(gold);
        g.fillEllipse(c.x - rad, c.y - rad, rad * 2, rad * 2);
        g.setTiledImageFill(ku::brushedLightTexture(), 0, 0, 0.6f);
        g.fillEllipse(c.x - rad, c.y - rad, rad * 2, rad * 2);
        g.setColour(juce::Colours::white.withAlpha(0.45f));
        g.drawEllipse(c.x - rad + 1, c.y - rad + 1, rad * 2 - 2, rad * 2 - 2, 1.0f);
        g.setColour(juce::Colour(0xff6b4312));
        g.drawEllipse(c.x - rad, c.y - rad, rad * 2, rad * 2, 1.2f);
    };
    auto title = [&](juce::Point<float> c, float rad, const juce::String& t, float size) {
        const auto r = juce::Rectangle<float>(c.x - 90.0f, c.y - rad - size - 8.0f, 180.0f, size + 4.0f);
        g.setFont(ku::spaced(size, 0.16f, true));
        g.setColour(juce::Colours::black.withAlpha(0.55f));
        g.drawText(t, r.translated(0, 1), juce::Justification::centred);
        g.setColour(colours::amberInk);
        g.drawText(t, r, juce::Justification::centred);
    };
    auto socket = [&](Knob& k, float rad, const juce::String& t, const juce::String& lo, const juce::String& hi) {
        const auto sb = k.slider.getBounds().translated(k.getX(), k.getY()).toFloat().withTrimmedBottom(18.0f);
        const auto c = sb.getCentre();
        disc(c, rad);
        title(c, rad, t, rad > 80.0f ? 15.0f : 12.0f);
        if (lo.isNotEmpty()) {
            g.setColour(juce::Colour(0xff3a0d18));
            g.setFont(ku::font(11.0f, true));
            const auto pl = c.getPointOnCircumference(rad * 0.84f, juce::MathConstants<float>::pi * 1.25f);
            const auto ph = c.getPointOnCircumference(rad * 0.84f, juce::MathConstants<float>::pi * 2.75f);
            g.drawText(lo, juce::Rectangle<float>(48, 14).withCentre(pl.translated(-2, 12)), juce::Justification::centred);
            g.drawText(hi, juce::Rectangle<float>(48, 14).withCentre(ph.translated(2, 12)), juce::Justification::centred);
        }
    };
    const bool f = proc.apvts.getRawParameterValue(ids::fine)->load() > 0.5f;
    socket(pitch, 116.0f, "HAUTEUR", f ? "-1200" : "-12", f ? "+1200" : "+12");
    socket(formant, 116.0f, "FORMANT", f ? "-1200" : "-12", f ? "+1200" : "+12");
    socket(mix, 70.0f, "MIX", "", "");
    {
        const auto c = flatNote.getBounds().toFloat().getCentre();
        disc(c, 56.0f);
        title(c, 56.0f, "NOTE", 11.0f);
    }

    // note display between the knobs: sung note -> heard note, and the key in use
    {
        auto scr = juce::Rectangle<float>(0, 0, 140, 62).withCentre({ (float) link.getBounds().getCentreX(), (float) benderArea().getBottom() - 66.0f });
        ku::drawScreen(g, scr);
        const float sung = proc.engine.sungMidi.load(), out = proc.engine.outMidi.load();
        g.setFont(ku::spaced(8.5f, 0.1f, true));
        g.setColour(colours::dim);
        g.drawText(U("CHANTÉ   ·   ENTENDU"), scr.withHeight(16).translated(0, 3), juce::Justification::centred);
        g.setFont(ku::font(16.0f, true));
        g.setColour(colours::cream);
        g.drawText(noteLabel(sung) + U("  →  ") + noteLabel(out), scr.withTrimmedTop(15).withHeight(24), juce::Justification::centred);
        const int key = proc.engine.keyInUse.load();
        juce::String k;
        if (key < 0) k = U("Tonalité : à l'écoute...");
        else {
            static const char* scales[] = { "majeur", "mineur", "min. harm.", "min. mél.", "dorien", "phrygien", "lydien", "mixolydien",
                                            "locrien", "penta maj.", "penta min.", "blues", "chromatique" };
            const int sc = juce::jlimit(0, 12, proc.engine.scaleInUse.load());
            k = juce::String(koravox::noteNameFr(key)) + " " + U(scales[sc]) + (proc.engine.keyDetected.load() ? U(" (auto)") : juce::String());
        }
        g.setFont(ku::font(10.5f));
        g.setColour(colours::accent);
        g.drawText(k, scr.withTrimmedTop(40).withTrimmedBottom(4), juce::Justification::centred, true);
    }

    // ---- tabs plate
    auto tp = tabsArea().toFloat();
    ku::drawPlate(g, tp, "", "", 0, 1.3f);

    // ---- footer
    const float fy = h - (float) footerH;
    g.setColour(juce::Colour(0xff12040a));
    g.fillRect(0.0f, fy, w, (float) footerH);
    g.setColour(colours::dim);
    g.setFont(ku::font(10.5f));
    g.drawText(U("Koddé e Kossam  ·  hauteur, formant, vocodeur, foule"), 14, (int) fy, 400, footerH, juce::Justification::centredLeft);
    g.drawText(U("Double-clic : valeur par défaut  ·  coin en bas à droite : taille"), 360, (int) fy, 340, footerH, juce::Justification::centred);
    g.setColour(colours::muted);
    g.drawText(footerText, W - 300, (int) fy, 286, footerH, juce::Justification::centredRight);
}

void Content::paintOverChildren(juce::Graphics& g) {
    // LEDs on the tabs: lit when that module is switched on
    const char* onIds[NumTabs] = { "m1_on", "m2_on", "am_on", "pt_on", "voc_on", "choir_on" };
    for (int t = 0; t < NumTabs; ++t) {
        const bool on = proc.apvts.getRawParameterValue(onIds[t])->load() > 0.5f;
        const auto b = tabs[(size_t) t].getBounds().toFloat();
        ku::drawLed(g, { b.getX() + 13.0f, b.getCentreY() }, 3.2f, t == tab ? juce::Colour(0xff7a1a2e) : colours::accent, on);
    }
    // live modulation: a gold dot on the ring of Hauteur / Formant / Mix where the value is now
    auto mark = [&](Knob& k, float value, float lo, float hi, bool active) {
        if (!active) return;
        auto sb = k.slider.getBounds().translated(k.getX(), k.getY()).toFloat();
        sb = sb.withTrimmedBottom(18.0f);
        const float r = std::min(sb.getWidth(), sb.getHeight()) * 0.5f - 1.0f;
        const auto c = sb.getCentre();
        const float start = juce::MathConstants<float>::pi * 1.25f, end = juce::MathConstants<float>::pi * 2.75f;
        const float a = start + (juce::jlimit(lo, hi, value) - lo) / (hi - lo) * (end - start);
        const auto p = c.getPointOnCircumference(r * 0.90f, a);
        g.setColour(juce::Colour(0xfffff3c0).withAlpha(0.35f));
        g.fillEllipse(p.x - 6, p.y - 6, 12, 12);
        g.setColour(juce::Colour(0xfffff3c0));
        g.fillEllipse(p.x - 3.5f, p.y - 3.5f, 7, 7);
    };
    mark(pitch, proc.engine.pitchNow.load(), -12, 12, modulated(proc, ModTarget::Pitch) && proc.engine.sungMidi.load() > 0);
    mark(formant, proc.engine.formantNow.load(), -12, 12, modulated(proc, ModTarget::Formant));
    mark(mix, proc.engine.mixNow.load(), 0, 1, modulated(proc, ModTarget::Mix));
}

void Content::resized() {
    const int cy = headerH / 2;
    prevBtn.setBounds(330, cy - 15, 30, 30);
    presetBox.setBounds(364, cy - 15, 240, 30);
    nextBtn.setBounds(608, cy - 15, 30, 30);
    saveBtn.setBounds(648, cy - 15, 96, 30);
    loadBtn.setBounds(750, cy - 15, 66, 30);
    updateBtn.setBounds(826, cy - 14, W - 18 - 826, 28);

    auto b = benderArea();
    const int midY = b.getY() + 136;
    // Flatten on the left, in its small gold socket
    flatten.setBounds(b.getX() + 22, b.getY() + 18, 110, 28);
    autotune.setBounds(b.getX() + 22, b.getY() + 52, 110, 28);
    flatNote.setBounds(b.getX() + 30, b.getY() + 146, 92, 40);
    // the two big knobs
    pitch.setBounds(b.getX() + 300 - 105, midY - 104, 210, 226);
    formant.setBounds(b.getX() + 640 - 105, midY - 104, 210, 226);
    // link + fine between them
    link.setBounds(b.getX() + 470 - 40, midY - 60, 80, 28);
    fine.setBounds(b.getX() + 470 - 40, midY - 24, 80, 28);
    // mix on the right
    mix.setBounds(b.getRight() - 150, b.getY() + 30, 120, 132);
    voiceOn.setBounds(b.getRight() - 150, b.getY() + 196, 72, 24);
    voiceLvl.setBounds(b.getRight() - 160, b.getY() + 220, 74, 72);
    outLvl.setBounds(b.getRight() - 84, b.getY() + 220, 78, 72);
    limiter.setBounds(b.getX() + 22, b.getBottom() - 40, 110, 24);

    auto t = tabsArea();
    auto row = t.removeFromTop(40).reduced(12, 6);
    const int tw = 118;
    for (int i = 0; i < NumTabs; ++i) tabs[(size_t) i].setBounds(row.getX() + i * (tw + 6), row.getY(), tw, row.getHeight());
    for (auto& pg : pages) pg->setBounds(t.reduced(4, 2));
}

// ============================================================================ editor
KossamEditor::KossamEditor(KossamProcessor& p) : AudioProcessorEditor(p), content(p) {
    setLookAndFeel(&lnf);
    content.setLookAndFeel(&lnf);
    addAndMakeVisible(content);
    content.onScaleRestored = [this](float s) { applyScale(s); };
    float s = content.scaleMemory;
    if (s <= 0.0f) {
        s = 1.0f;
        if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) {
            const auto area = d->userArea;
            s = juce::jmin(s, (float) area.getWidth() * 0.95f / (float) kui::Content::W,
                           (float) (area.getHeight() - 60) * 0.95f / (float) kui::Content::H);
        }
    }
    adjusting = true;
    setResizable(true, true);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio((double) kui::Content::W / kui::Content::H);
    setResizeLimits(juce::roundToInt(kui::Content::W * 0.5f), juce::roundToInt(kui::Content::H * 0.5f),
                    juce::roundToInt(kui::Content::W * 1.6f), juce::roundToInt(kui::Content::H * 1.6f));
    adjusting = false;
    applyScale(s);
}

KossamEditor::~KossamEditor() {
    content.setLookAndFeel(nullptr);
    setLookAndFeel(nullptr);
}

void KossamEditor::applyScale(float s) {
    scale = juce::jlimit(0.5f, 1.6f, s);
    adjusting = true;
    setSize(juce::roundToInt((float) kui::Content::W * scale), juce::roundToInt((float) kui::Content::H * scale));
    content.setTransform(juce::AffineTransform::scale(scale));
    adjusting = false;
}

void KossamEditor::resized() {
    if (!adjusting) {
        scale = juce::jlimit(0.4f, 2.0f, (float) getWidth() / (float) kui::Content::W);
        content.setScaleMemory(scale);
    }
    content.setTransform(juce::AffineTransform::scale(scale));
}
