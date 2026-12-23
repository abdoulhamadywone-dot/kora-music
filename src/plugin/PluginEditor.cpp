// POTAL — editor
#include "PluginEditor.h"

using namespace dui;
namespace du = comp::ui;

static juce::String U(const char* s) { return juce::String::fromUTF8(s); }

Toggle::Toggle(juce::AudioProcessorValueTreeState& st, const juce::String& id, const juce::String& text, const juce::String& style) {
    button.setButtonText(text);
    button.getProperties().set("style", style);
    addAndMakeVisible(button);
    att = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(st, id, button);
}

// ============================================================================ content
Content::Content(CompProcessor& p)
    : on(p.apvts, ids::on, "COMPRESSEUR", "chip"),
      link(p.apvts, ids::link, U("STÉRÉO LIÉE"), "chip"),
      autoGain(p.apvts, ids::autoGain, "GAIN AUTO", "chip"),
      softOn(p.apvts, ids::softOn, "ADOUCISSEUR", "chip"),
      listen(p.apvts, ids::listen, U("ÉCOUTE"), "ear"),
      micOn(p.apvts, ids::micOn, "MICRO", "chip"),
      proc(p) {
    struct K { Knob* k; const char* id; const char* name; const char* hint; };
    for (auto& q : std::initializer_list<K> {
        { &peakRed, ids::peakRed, "RÉDUCTION", "Réduction : plus vous montez, plus la voix est tenue. Visez 3 à 7 dB à l'aiguille." },
        { &input, ids::input, "ENTRÉE", "Entrée : pousse le son dans le compresseur. Plus vous montez, plus ça compresse, et plus la couleur arrive." },
        { &amount, ids::amount, "COMPRESSION", "Compression : plus vous montez, plus les passages forts et faibles se rapprochent." },
        { &out, ids::out, "SORTIE", "Sortie : le volume final (protégé : jamais au-dessus de 0 dB)." },
        { &hiFreq, ids::hiFreq, "HF", "HF : le compresseur écoute davantage les aigus, pour tenir les sifflantes et les voix brillantes." },
        { &fetAttack, ids::fetAttack, "Attaque", "Attaque, de 1 (lente, 0,8 ms : le punch passe) à 7 (0,02 ms : tout est tenu)." },
        { &fetRelease, ids::fetRelease, "Relâche", "Relâche, de 1 (lente, 1,1 s : naturel) à 7 (50 ms : énergique)." },
        { &attack, ids::attack, "Attaque", "Attaque : courte = les pics sont tenus ; longue = le punch passe." },
        { &release, ids::release, "Relâche", "Relâche : le temps pour revenir. Elle ralentit d'elle-même quand la compression dure (pas de pompage)." },
        { &mix, ids::mix, "MIX", "Mix : mélange avec le son non compressé (compression parallèle)." },
        { &soft, ids::soft, "Dosage", "Adoucisseur : après la compression, calme les sifflantes et les aigus durs seulement quand ils ressortent. La voix reste claire." },
        { &micAmount, ids::micAmount, "Dosage", "Dosage : la force du caractère du micro." },
        { &proximity, ids::proximity, "Proximité", "Proximité : vers la droite, la bouche près du micro (graves pleins) ; vers la gauche, plus loin." } }) {
        addAndMakeVisible(q.k);
        q.k->attach(p.apvts, q.id);
        q.k->setName(U(q.name));
        q.k->setHint(U(q.hint));
    }
    for (auto* c : std::initializer_list<juce::Component*> { &on, &link, &autoGain, &softOn, &listen, &micOn, &micBox, &micBtn, &presetBtn, &prevBtn, &nextBtn, &calBtn, &updateBtn })
        addAndMakeVisible(c);
    on.button.setTooltip(U("Coupez pour comparer avec et sans compression."));
    link.button.setTooltip(U("Allumé : la gauche et la droite sont compressées ensemble, l'image stéréo ne bouge pas. Éteint : chaque côté vit sa vie."));
    autoGain.button.setTooltip(U("Gain auto : rend le volume perdu par la compression."));
    softOn.button.setTooltip(U("Coupez pour comparer avec et sans l'adoucisseur."));
    listen.button.setTooltip(U("Écoute : n'entendre que ce que l'adoucisseur retire."));
    micOn.button.setTooltip(U("Donne à la prise le caractère d'un autre type de micro, avant la compression."));

    auto group = [this](auto& buttons, const char* id, std::initializer_list<const char*> names, std::initializer_list<const char*> tips) {
        auto n = names.begin(); auto t = tips.begin();
        int i = 0;
        for (auto& b : buttons) {
            b.setButtonText(U(*n++));
            if (t != tips.end()) b.setTooltip(U(*t++));
            b.getProperties().set("fontSize", 11.5f);
            b.onClick = [this, id, i] { choose(id, i); };
            addAndMakeVisible(b);
            ++i;
        }
    };
    group(models, ids::model, { "LAMPE", "TRANSISTOR", "MODERNE" },
          { "Lampe : compression optique, lente et musicale. Voix chantées, chœurs, basse.",
            "Transistor : très rapide, énergique, devant. Rap, voix pop, batterie.",
            "Moderne : propre et précis, temps en millisecondes. Tout le reste, morceau entier." });
    group(ratios, ids::fetRatio, { "4", "8", "12", "20", "ALL" }, {});
    for (int i = 0; i < 5; ++i)
        ratios[(size_t) i].onClick = [this, i] {
            const int m = choice(ids::model);
            choose(m == comp::Lampe ? ids::limit : m == comp::Transistor ? ids::fetRatio : ids::ratio, i);
        };
    group(hums, ids::hum, { "OFF", "50 Hz", "60 Hz" },
          { "Pas de bruit d'appareil.", "Ajoute le léger ronflement et souffle d'un appareil branché en 50 Hz (Afrique, Europe).", "La même chose en 60 Hz (Amérique)." });
    group(revisions, ids::blue, { "NOIR", "BLEU" }, { "Révision noire : plus propre.", "Révision bleue : plus de couleur et de grain." });
    group(meters, ids::hum, { "GR", "IN", "OUT" }, { "L'aiguille montre la réduction.", "L'aiguille montre le niveau d'entrée.", "L'aiguille montre le niveau de sortie." });
    for (int i = 0; i < 3; ++i) meters[(size_t) i].onClick = [this, i] { proc.meterMode = i; };

    for (int i = 0; i < comp::kMics; ++i) micBox.addItem(U(comp::mics[i].name), i + 1);
    micAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(p.apvts, ids::mic, micBox);
    micBtn.getProperties().set("fontSize", 11.0f);
    micBtn.setTooltip(U("Quel que soit votre micro, Potal écoute 5 secondes de voix, corrige ses défauts (trop aigu, dur, étouffé, trop de graves...), puis lui donne le caractère choisi. Cela se fait tout seul ; cliquez pour refaire l'analyse avec une autre voix ou un autre micro."));
    micBtn.onClick = [this] { if (micListening) { micListening = false; proc.engine.learn = false; } else { choose(ids::micOn, 1); startMicAnalysis(); } };

    presetBtn.onClick = [this] {
        presetMenu().showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&presetBtn), [safe = juce::Component::SafePointer<Content>(this)](int r) { if (safe) safe->presetChosen(r); });
    };
    presetBtn.setTooltip(U("Préréglages par catégorie, et les vôtres."));
    prevBtn.setButtonText("<"); nextBtn.setButtonText(">");
    prevBtn.onClick = [this] { proc.setCurrentProgram((proc.program + comp::kNumPresets - 1) % comp::kNumPresets); refresh(); };
    nextBtn.onClick = [this] { proc.setCurrentProgram((proc.program + 1) % comp::kNumPresets); refresh(); };
    calBtn.onClick = [this] {
        if (calibrating()) { calTicks = 0; return; }
        if (std::abs(proc.apvts.getRawParameterValue(ids::cal)->load()) < 0.05f) { startCalibration(); return; }
        juce::PopupMenu m;
        m.addItem(1, U("Caler de nouveau"));
        m.addItem(2, U("Annuler le calage"));
        m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&calBtn), [safe = juce::Component::SafePointer<Content>(this)](int r) {
            if (safe == nullptr) return;
            if (r == 1) safe->startCalibration();
            else if (r == 2) if (auto* prm = safe->proc.apvts.getParameter(ids::cal)) prm->setValueNotifyingHost(prm->convertTo0to1(0.0f));
        });
    };
    calBtn.setTooltip(U("Caler : lancez la lecture d'un passage chanté et cliquez. Potal mesure la voix 6 secondes et adapte tous les préréglages à votre niveau d'enregistrement."));

    updateBtn.onClick = [this] { updateClicked(); };
    updateBtn.getProperties().set("fontSize", 11.0f);
    refreshUpdateButton();
    if (Updater::autoCheckEnabled()) updater->check(false);

    setSize(W, H);
    refresh();
    juce::String saved = proc.uiLayout;
    if (saved.isEmpty()) saved = CompProcessor::defaultLayoutFile().loadFileAsString().trim();
    // (the window of version 1 was smaller: its remembered scale is not reused)
    if (saved.startsWith("potal=")) scaleMemory = juce::jlimit(0.0f, 2.5f, saved.fromFirstOccurrenceOf("=", false, false).getFloatValue());
    knownLayoutSerial = proc.uiLayoutSerial;
    startTimerHz(30);
}

Content::~Content() {
    stopTimer();
    proc.engine.learn = false;
    if (layoutDirtyTicks > 0) {
        auto f = CompProcessor::defaultLayoutFile();
        f.getParentDirectory().createDirectory();
        f.replaceWithText("potal=" + juce::String(scaleMemory, 2));
    }
}

void Content::setScaleMemory(float s) {
    if (std::abs(s - scaleMemory) < 0.001f) return;
    scaleMemory = s;
    proc.uiLayout = "potal=" + juce::String(s, 2);
    layoutDirtyTicks = 15;
}

void Content::choose(const char* id, int value) {
    if (auto* prm = proc.apvts.getParameter(id)) { prm->beginChangeGesture(); prm->setValueNotifyingHost(prm->convertTo0to1((float) value)); prm->endChangeGesture(); }
    refresh();
}

// ---------------------------------------------------------------- presets
juce::PopupMenu Content::presetMenu() {
    juce::PopupMenu m, sub;
    juce::String cat;
    bool tick = false;
    auto flush = [&] { if (cat.isNotEmpty()) m.addSubMenu(cat, sub, true, nullptr, tick); sub = {}; tick = false; };
    for (int i = 0; i < comp::kNumPresets; ++i) {
        const auto c = U(comp::kPresets[i].cat);
        if (c != cat) { flush(); cat = c; }
        const bool t = proc.userPreset.isEmpty() && proc.program == i;
        tick = tick || t;
        sub.addItem(i + 1, U(comp::kPresets[i].name), true, t);
    }
    flush();
    m.addSeparator();
    const auto mine = CompProcessor::userPresets();
    juce::PopupMenu own, del;
    for (int i = 0; i < mine.size(); ++i) { own.addItem(1000 + i, mine[i], true, mine[i] == proc.userPreset); del.addItem(2000 + i, mine[i]); }
    m.addSubMenu(U("Mes préréglages"), own, mine.size() > 0);
    m.addItem(900, U("Enregistrer mes réglages..."));
    m.addSubMenu("Supprimer", del, mine.size() > 0);
    return m;
}

void Content::presetChosen(int r) {
    if (r <= 0) return;
    const auto mine = CompProcessor::userPresets();
    if (r <= comp::kNumPresets) proc.setCurrentProgram(r - 1);
    else if (r == 900) askPresetName();
    else if (r >= 2000 && r - 2000 < mine.size()) CompProcessor::userPresetFolder().getChildFile(mine[r - 2000] + ".potal").deleteFile();
    else if (r >= 1000 && r - 1000 < mine.size()) proc.loadUserPreset(mine[r - 1000]);
    refresh();
}

void Content::askPresetName() {
    nameWindow = std::make_unique<juce::AlertWindow>(U("Enregistrer mes réglages"), U("Donnez un nom à votre préréglage."), juce::MessageBoxIconType::NoIcon);
    nameWindow->addTextEditor("name", proc.userPreset.isNotEmpty() ? proc.userPreset : U("Ma voix"));
    nameWindow->addButton("Enregistrer", 1, juce::KeyPress(juce::KeyPress::returnKey));
    nameWindow->addButton("Annuler", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    nameWindow->enterModalState(true, juce::ModalCallbackFunction::create([safe = juce::Component::SafePointer<Content>(this)](int r) {
        if (safe == nullptr || safe->nameWindow == nullptr) return;
        const auto n = safe->nameWindow->getTextEditorContents("name");
        safe->nameWindow->setVisible(false);
        if (r == 1) safe->proc.saveUserPreset(n);
        safe->refresh();
    }));
}

// ---------------------------------------------------------------- CALER: 6 s of voice, silences not counted
void Content::startCalibration() { calLevels.clear(); calTicks = 180; if (! micListening) startMicAnalysis(); }

// ---------------------------------------------------------------- the microphone used: found by listening, nothing to ask
void Content::startMicAnalysis() { micListening = true; proc.engine.learnSeconds = 0.0f; proc.engine.learn = true; }

void Content::micTick() {
    if (! micListening) {
        if (proc.micVerdict < 0 && choice(ids::micOn) == 1 && proc.engine.voiceDb.load() > -50.0f) startMicAnalysis();
        return;
    }
    if (proc.engine.learnSeconds.load() < 4.0f) return;          // seconds of sung notes, silences not counted
    micListening = false;
    float lv[5], corr[4];
    for (size_t i = 0; i < 5; ++i) lv[i] = proc.engine.learnDb[i].load();
    proc.engine.learn = false;
    proc.micVerdict = comp::micCorrection(lv, corr);
    for (int i = 0; i < 4; ++i) if (auto* prm = proc.apvts.getParameter(ids::corr[i])) prm->setValueNotifyingHost(prm->convertTo0to1(corr[i]));
}

void Content::calibrationTick() {
    if (calTicks <= 0) return;
    const float v = proc.engine.voiceDb.load();
    if (v > -50.0f) { calLevels.push_back(v); --calTicks; }
    if (calTicks > 0) return;
    std::sort(calLevels.begin(), calLevels.end());
    const float loud = calLevels[(size_t) (0.9f * (float) (calLevels.size() - 1))];
    if (auto* prm = proc.apvts.getParameter(ids::cal)) prm->setValueNotifyingHost(prm->convertTo0to1(juce::jlimit(-24.0f, 36.0f, comp::kVoiceRef - loud)));
}

void Content::refreshUpdateButton() {
    auto i = updater->getInfo();
    juce::String text, tip;
    bool highlight = false;
    switch (i.state) {
        case Updater::State::Checking:    text = U("Vérification..."); break;
        case Updater::State::Available:   text = U("Mise à jour v") + i.latestVersion; highlight = true; tip = U("Nouvelle version disponible : cliquez pour l'installer."); break;
        case Updater::State::Downloading: text = juce::String(juce::roundToInt(i.progress * 100)) + " %"; highlight = true; break;
        case Updater::State::Downloaded:  text = U("Installer v") + i.latestVersion; highlight = true; break;
        case Updater::State::UpToDate:    text = U("À jour v") + Updater::currentVersion(); tip = U("Potal est à jour."); break;
        case Updater::State::Failed:      text = "v" + Updater::currentVersion(); tip = U("Vérification impossible : ") + i.error; break;
        case Updater::State::Idle: default: text = "v" + Updater::currentVersion(); tip = U("Options de mise à jour"); break;
    }
    if (updateBtn.getButtonText() != text) updateBtn.setButtonText(text);
    if (updateBtn.getToggleState() != highlight) updateBtn.setToggleState(highlight, juce::dontSendNotification);
    updateBtn.setTooltip(tip);
    if (i.state == lastUpdateState) return;
    const auto previous = lastUpdateState;
    lastUpdateState = i.state;
    if (i.state == Updater::State::Available && isShowing() && updater->claimNotification()) updateClicked();
    else if (i.state == Updater::State::Downloaded && previous == Updater::State::Downloading)
        juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::NoIcon)
            .withTitle(U("Installation de Potal v") + i.latestVersion)
            .withMessage(U("L'installeur vient de s'ouvrir. Enregistrez votre projet avant de continuer : l'installeur vous "
                           "proposera de fermer Cubase pour remplacer le plugin. Vos réglages sont conservés."))
            .withButton("OK"), nullptr);
    else if (i.state == Updater::State::Failed && previous == Updater::State::Downloading)
        juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::WarningIcon)
            .withTitle(U("Mise à jour")).withMessage(i.error + U("\n\nVous pouvez télécharger l'installeur sur la page GitHub."))
            .withButton("OK"), nullptr);
}

void Content::updateClicked() {
    auto i = updater->getInfo();
    if (i.state == Updater::State::Downloading || i.state == Updater::State::Checking) return;
    juce::SharedResourcePointer<Updater> up;
    if (i.state == Updater::State::Available || i.state == Updater::State::Downloaded) {
        const juce::String notes = i.notes.isNotEmpty() ? i.notes.substring(0, 1200) : juce::String();
        juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::NoIcon)
            .withTitle(U("Potal v") + i.latestVersion + U(" est disponible"))
            .withMessage(U("Version installée : v") + Updater::currentVersion() + U("\nNouvelle version : v") + i.latestVersion
                         + (notes.isNotEmpty() ? "\n\n" + notes : juce::String()))
            .withButton(U("Télécharger et installer")).withButton(U("Voir sur GitHub")).withButton(U("Plus tard")),
            [up](int r) { if (r == 1) up->downloadAndInstall(); else if (r == 2) up->openReleasePage(); });
        return;
    }
    juce::PopupMenu m;
    m.addSectionHeader(U("Potal v") + Updater::currentVersion());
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

void Content::refresh() {
    auto P = [this](const char* id) { return proc.apvts.getRawParameterValue(id)->load(); };
    auto show = [](juce::Component& c, bool v) { if (c.isVisible() != v) c.setVisible(v); };
    auto text = [](juce::Button& b, const juce::String& t) { if (b.getButtonText() != t) b.setButtonText(t); };
    const int m = choice(ids::model);
    show(peakRed, m == comp::Lampe); show(hiFreq, m == comp::Lampe);
    show(input, m == comp::Transistor); show(fetAttack, m == comp::Transistor); show(fetRelease, m == comp::Transistor);
    show(amount, m == comp::Moderne); show(attack, m == comp::Moderne); show(release, m == comp::Moderne);
    for (auto& b : revisions) show(b, m == comp::Transistor);
    static const char* names[3][5] = { { "COMP", "LIMIT", "", "", "" }, { "4", "8", "12", "20", "ALL" }, { "2", "4", "8", "20", "" } };
    const int count = m == comp::Lampe ? 2 : m == comp::Transistor ? 5 : 4;
    const int r = choice(m == comp::Lampe ? ids::limit : m == comp::Transistor ? ids::fetRatio : ids::ratio);
    for (int i = 0; i < 5; ++i) {
        auto& b = ratios[(size_t) i];
        show(b, i < count);
        text(b, names[m][i]);
        b.setToggleState(i == r, juce::dontSendNotification);
    }
    if (shownModel != m) { shownModel = m; repaint(); }
    auto lit = [](auto& buttons, int k) { int i = 0; for (auto& b : buttons) b.setToggleState(i++ == k, juce::dontSendNotification); };
    lit(models, m);
    lit(hums, choice(ids::hum));
    lit(meters, proc.meterMode);
    lit(revisions, choice(ids::blue));
    const float a = P(ids::on) > 0.5f ? 1.0f : 0.45f;
    for (auto* k : { &peakRed, &input, &amount, &hiFreq, &fetAttack, &fetRelease, &attack, &release, &mix }) k->setAlpha(a);
    soft.setAlpha(P(ids::softOn) > 0.5f ? 1.0f : 0.45f);
    const bool mo = P(ids::micOn) > 0.5f;
    for (auto* c : std::initializer_list<juce::Component*> { &micAmount, &proximity, &micBox }) c->setAlpha(mo ? 1.0f : 0.5f);
    micBox.setTooltip(U(comp::mics[juce::jlimit(0, comp::kMics - 1, choice(ids::mic))].hint));
    text(presetBtn, proc.presetName() + (proc.presetModified() ? " *" : ""));
    static const char* found[] = { "Micro équilibré", "Trop aigu : corrigé", "Trop dur : corrigé", "Étouffé : corrigé", "Trop de graves : corrigé", "Trop maigre : corrigé", "Trop sourd : corrigé" };
    text(micBtn, micListening ? (proc.engine.voiceDb.load() > -50.0f ? U("Analyse ") + juce::String(juce::roundToInt(25.0f * juce::jmin(4.0f, proc.engine.learnSeconds.load()))) + " %" : U("Lancez la voix"))
               : proc.micVerdict < 0 ? U("Analyse automatique") : U(found[proc.micVerdict]));
    micBtn.setToggleState(micListening, juce::dontSendNotification);
    const float c = P(ids::cal);
    text(calBtn, calibrating() ? (proc.engine.voiceDb.load() > -50.0f ? U("ÉCOUTE ") + juce::String((calTicks + 29) / 30) + " s" : U("LANCEZ LA VOIX"))
               : std::abs(c) < 0.05f ? juce::String("CALER") : U("CALÉ ") + (c > 0 ? "+" : "") + juce::String(juce::roundToInt(c)) + " dB");
    calBtn.setToggleState(calibrating(), juce::dontSendNotification);
}

void Content::timerCallback() {
    refreshUpdateButton();
    calibrationTick();
    micTick();
    refresh();
    // the needle: quick to move, a little weight coming back
    const int mode = proc.meterMode;
    const float target = mode == 0 ? proc.engine.grDb.load() : mode == 1 ? proc.engine.inVu.load() : proc.engine.outVu.load();
    needle += (juce::jlimit(-40.0f, 40.0f, target) - needle) * (target > needle ? 0.45f : 0.22f);
    proc.engine.inPeak.exchange(0.0f);
    clip = proc.engine.outPeak.exchange(0.0f) > 0.97f ? 1.0f : clip * 0.93f;
    const float sg = proc.engine.soft.maxGr.load();
    softGr = sg > softGr ? sg : softGr * 0.9f;
    repaint(screenArea().toNearestInt().expanded(4));
    repaint(624, 390, 74, 20);
    auto P0 = [this](const char* id) { return proc.apvts.getRawParameterValue(id)->load(); };
    const auto key = juce::String(choice(ids::micOn)) + "/" + juce::String(choice(ids::mic)) + "/" + juce::String(P0(ids::corr[0]) + 3 * P0(ids::corr[1]) + 7 * P0(ids::corr[2]) + 13 * P0(ids::corr[3]), 1) + "/"
                   + juce::String(proc.apvts.getRawParameterValue(ids::micAmount)->load(), 2) + "/" + juce::String(proc.apvts.getRawParameterValue(ids::proximity)->load(), 2);
    if (key != micKey) { micKey = key; repaint(curveArea().toNearestInt().expanded(4)); }
    if (proc.uiLayoutSerial != knownLayoutSerial) {
        knownLayoutSerial = proc.uiLayoutSerial;
        if (proc.uiLayout.startsWith("potal=")) {
            const float s = proc.uiLayout.fromFirstOccurrenceOf("=", false, false).getFloatValue();
            if (s > 0.0f && std::abs(s - scaleMemory) > 0.001f) { scaleMemory = s; if (onScaleRestored) onScaleRestored(s); }
        }
    }
    if (layoutDirtyTicks > 0 && --layoutDirtyTicks == 0) {
        auto f = CompProcessor::defaultLayoutFile();
        f.getParentDirectory().createDirectory();
        f.replaceWithText("potal=" + juce::String(scaleMemory, 2));
    }
}

// ---------------------------------------------------------------- drawing
void Content::paintMeter(juce::Graphics& g) {
    const auto scr = screenArea();
    du::drawScreen(g, scr);
    const auto face = scr.reduced(7.0f);
    juce::Graphics::ScopedSaveState ss(g);
    juce::Path clipPath; clipPath.addRoundedRectangle(face, 4.0f);
    g.reduceClipRegion(clipPath);
    juce::ColourGradient lamp(juce::Colour(0xfffff3d2), face.getCentreX(), face.getBottom() + 10.0f, juce::Colour(0xffd3b071), face.getX(), face.getY(), true);
    g.setGradientFill(lamp);
    g.fillRect(face);
    const juce::Point<float> pivot(face.getCentreX(), face.getBottom() + 22.0f);
    const float R = 106.0f;
    const juce::Colour black(0xff2a2118), blue(0xff1f5fb8), red(0xffb3261e);
    const int mode = proc.meterMode;
    auto pos = [mode](float v) -> float {       // 0 (left) .. 1 (right)
        if (mode == 0) return 1.0f - std::sqrt(juce::jlimit(0.0f, 20.0f, v) / 20.0f);
        const float a = std::pow(10.0f, juce::jlimit(-40.0f, 3.5f, v) / 20.0f);         // a VU dial follows the amplitude
        return juce::jlimit(0.0f, 1.0f, a / 1.4125f);
    };
    auto angle = [&](float v) { return -0.80f + 1.60f * pos(v); };
    juce::Path arc; arc.addCentredArc(pivot.x, pivot.y, R, R, 0.0f, -0.80f, 0.80f, true);
    g.setColour(black); g.strokePath(arc, juce::PathStrokeType(1.2f));
    juce::Path zone;
    if (mode == 0) { zone.addCentredArc(pivot.x, pivot.y, R - 3.0f, R - 3.0f, 0.0f, angle(7.0f), angle(3.0f), true); g.setColour(blue.withAlpha(0.75f)); }
    else { zone.addCentredArc(pivot.x, pivot.y, R - 3.0f, R - 3.0f, 0.0f, angle(0.0f), 0.80f, true); g.setColour(red.withAlpha(0.8f)); }
    g.strokePath(zone, juce::PathStrokeType(4.0f));
    g.setFont(du::font(9.5f, true));
    static const float grMarks[] = { 0, 1, 3, 5, 7, 10, 15, 20 }, vuMarks[] = { -20, -10, -7, -5, -3, 0, 3 };
    for (int i = 0; i < (mode == 0 ? 8 : 7); ++i) {
        const float v = mode == 0 ? grMarks[i] : vuMarks[i], an = angle(v);
        g.setColour(mode != 0 && v >= 0 ? red : black);
        g.drawLine({ pivot.getPointOnCircumference(R, an), pivot.getPointOnCircumference(R + 6.0f, an) }, 1.2f);
        g.drawText(juce::String(std::abs((int) v)), juce::Rectangle<float>(22, 11).withCentre(pivot.getPointOnCircumference(R + 13.0f, an)), juce::Justification::centred);
    }
    g.setFont(du::spaced(9.0f, 0.12f, true));
    g.setColour(black.withAlpha(0.75f));
    static const char* titles[] = { "RÉDUCTION dB", "VU ENTRÉE", "VU SORTIE" };
    g.drawText(U(titles[mode]), face.withTrimmedTop(62.0f).withHeight(12.0f), juce::Justification::centred);
    g.setFont(du::font(8.5f));
    g.setColour(black.withAlpha(0.55f));
    g.drawText("Diagnostic Music", face.withTrimmedTop(76.0f).withHeight(11.0f), juce::Justification::centred);
    const float an = angle(needle);
    const auto tip = pivot.getPointOnCircumference(R + 4.0f, an);
    g.setColour(juce::Colours::black.withAlpha(0.22f));
    g.drawLine({ pivot.translated(3, 3), tip.translated(3, 3) }, 2.0f);
    g.setColour(red);
    g.drawLine({ pivot, tip }, 1.8f);
    // hub and value
    g.setColour(juce::Colour(0xff1a1714));
    g.fillEllipse(juce::Rectangle<float>(56.0f, 56.0f).withCentre(pivot.translated(0, 8.0f)));
    g.setColour(black);
    g.setFont(du::font(11.0f, true));
    g.drawText(mode == 0 ? "-" + juce::String(juce::jmax(0.0f, needle), 1) + " dB" : (needle > 0 ? "+" : "") + juce::String(juce::jmax(-40.0f, needle), 1),
               juce::Rectangle<float>(face.getX() + 8.0f, face.getBottom() - 19.0f, 64.0f, 14.0f), juce::Justification::centredLeft);
    g.setFont(du::font(8.5f, true));
    g.drawText(U("CRÊTE"), juce::Rectangle<float>(face.getRight() - 58.0f, face.getBottom() - 18.0f, 36.0f, 12.0f), juce::Justification::centredRight);
    du::drawLed(g, { face.getRight() - 13.0f, face.getBottom() - 12.0f }, 3.2f, colours::red, clip > 0.1f);
    // glass
    juce::ColourGradient gl(juce::Colours::white.withAlpha(0.28f), face.getX(), face.getY(), juce::Colours::white.withAlpha(0.0f), face.getX(), face.getY() + 40.0f, false);
    g.setGradientFill(gl);
    g.fillRect(face.withHeight(40.0f));
}

void Content::paintMicCurve(juce::Graphics& g) {
    const auto scr = curveArea();
    du::drawScreen(g, scr);
    const auto r = scr.reduced(9.0f, 9.0f);
    comp::Params p;
    auto P = [this](const char* id) { return proc.apvts.getRawParameterValue(id)->load(); };
    p.micOn = P(ids::micOn) > 0.5f; p.mic = choice(ids::mic); for (int i = 0; i < 4; ++i) p.corr[i] = P(ids::corr[i]); p.micAmount = P(ids::micAmount); p.proximity = P(ids::proximity);
    auto y = [&](float db) { return r.getCentreY() - juce::jlimit(-10.0f, 10.0f, db) / 10.0f * r.getHeight() * 0.5f; };
    g.setColour(juce::Colours::white.withAlpha(0.10f));
    for (float hz : { 100.0f, 1000.0f, 10000.0f }) g.drawVerticalLine((int) (r.getX() + std::log(hz / 40.0f) / std::log(400.0f) * r.getWidth()), r.getY(), r.getBottom());
    g.drawHorizontalLine((int) y(0), r.getX(), r.getRight());
    juce::Path c;
    for (int i = 0; i <= 70; ++i) {
        const float t = (float) i / 70.0f, hz = 40.0f * std::pow(400.0f, t);
        const juce::Point<float> q(r.getX() + t * r.getWidth(), y(comp::micCurveDb(p, hz, 96000.0f)));
        if (i == 0) c.startNewSubPath(q); else c.lineTo(q);
    }
    g.setColour((p.micOn ? colours::accent : colours::dim).withAlpha(0.25f));
    g.strokePath(c, juce::PathStrokeType(5.0f));
    g.setColour(p.micOn ? colours::accent : colours::dim);
    g.strokePath(c, juce::PathStrokeType(1.8f));
    g.setFont(du::font(8.0f));
    g.setColour(colours::muted);
    g.drawText("40 Hz", r.withTrimmedTop(r.getHeight() - 9.0f), juce::Justification::bottomLeft);
    g.drawText("16 kHz", r.withTrimmedTop(r.getHeight() - 9.0f), juce::Justification::bottomRight);
}

void Content::paint(juce::Graphics& g) {
    const float w = (float) W, h = (float) H;
    juce::ColourGradient bg(juce::Colour(0xff1c1e21), 0, 0, juce::Colour(0xff0a0b0c), 0, h, false);
    g.setGradientFill(bg);
    g.fillAll();
    g.setTiledImageFill(du::brushedTexture(), 0, 0, 1.0f);
    g.fillAll();

    // ---- header
    const float hh = (float) headerH;
    juce::ColourGradient hg(juce::Colour(0xff4a4d53), 0, 0, juce::Colour(0xff1f2124), 0, hh, false);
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
    const auto lf = du::font(24.0f, true);
    const juce::String a = "Po", b = "tal";
    const float aw = juce::GlyphArrangement::getStringWidth(lf, a), bw = juce::GlyphArrangement::getStringWidth(lf, b);
    g.setFont(lf);
    g.setColour(juce::Colours::black.withAlpha(0.5f));
    g.drawText(a + b, 19, 4, (int) (aw + bw) + 6, 26, juce::Justification::centredLeft);
    g.setColour(colours::ink);
    g.drawText(a, 18, 3, (int) aw + 4, 26, juce::Justification::centredLeft);
    {
        juce::ColourGradient gg(juce::Colour(0xffd3e7ff), 0, 6, juce::Colour(0xff3a7cd6), 0, 28, false);
        g.setGradientFill(gg);
        g.drawText(b, 18 + (int) aw, 3, (int) bw + 4, 26, juce::Justification::centredLeft);
    }
    du::drawBrandMark(g, { 22.0f + aw + bw + 8.0f, 8.0f, 54.0f, 18.0f });
    g.setFont(du::font(9.0f));
    const float mbw = juce::GlyphArrangement::getStringWidth(du::font(9.0f), "Made By ");
    g.setColour(colours::inkDim);
    g.drawText("Made By ", 19, 30, 50, 11, juce::Justification::centredLeft);
    g.setColour(colours::amberInk);
    g.setFont(du::font(9.0f, true));
    g.drawText("Diagnostic Music (Khus)", 19 + (int) mbw, 30, 180, 11, juce::Justification::centredLeft);

    g.setColour(juce::Colour(0xff08090a));
    g.fillRect(0.0f, hh, w, (float) bandH);
    du::drawMotifBand(g, { 0.0f, hh + 1.0f, w, (float) bandH - 2.0f }, 0.6f, false);

    // ---- plates
    du::drawPlate(g, { 8.0f, 60.0f, w - 16.0f, 252.0f }, "", "", 0, 0.7f);
    du::drawPlate(g, { 8.0f, 318.0f, w - 16.0f, 132.0f }, "", "", 0, 1.9f);
    const int m = choice(ids::model);
    if (m == comp::Transistor && choice(ids::blue) == 1) {          // blue revision: a blue panel behind the input
        const juce::Rectangle<float> s(18.0f, 102.0f, 164.0f, 200.0f);
        juce::ColourGradient bs(juce::Colour(0xff2e6bc4), s.getX(), s.getY(), juce::Colour(0xff143a78), s.getX(), s.getBottom(), false);
        g.setGradientFill(bs);
        g.fillRoundedRectangle(s, 7.0f);
        g.setTiledImageFill(du::brushedLightTexture(), 0, 0, 1.0f);
        g.fillRoundedRectangle(s, 7.0f);
        g.setColour(juce::Colours::black.withAlpha(0.5f));
        g.drawRoundedRectangle(s, 7.0f, 1.0f);
    }
    auto groove = [&](float x, float y0, float y1) {
        g.setColour(juce::Colours::black.withAlpha(0.35f)); g.drawVerticalLine((int) x, y0, y1);
        g.setColour(juce::Colours::white.withAlpha(0.08f)); g.drawVerticalLine((int) x + 1, y0, y1);
    };
    groove(515.0f, 330.0f, 438.0f);
    groove(703.0f, 330.0f, 438.0f);
    g.setColour(colours::inkDim);
    g.setFont(du::font(10.0f, true));
    g.drawText(m == comp::Lampe ? "MODE" : "RATIO", 434, 102, 56, 12, juce::Justification::centred);
    g.drawText("ANALOGIQUE", 500, 248, 110, 12, juce::Justification::centredLeft);
    if (m == comp::Transistor) g.drawText(U("RÉVISION"), 656, 248, 80, 12, juce::Justification::centredLeft);
    if (m == comp::Lampe) {
        g.setFont(du::font(10.0f));
        g.drawFittedText(U("Attaque et relâche\nautomatiques\n(cellule optique)"), 344, 214, 86, 60, juce::Justification::centred, 3);
    }
    paintMeter(g);
    paintMicCurve(g);
    g.setFont(du::font(10.0f, true));
    g.setColour(colours::inkDim);
    g.drawText(U("SON DU MICRO"), 182, 350, 160, 12, juce::Justification::centredLeft);
    g.drawText(U("VOTRE MICRO"), 182, 396, 160, 12, juce::Justification::centredLeft);
    {
        const bool so = choice(ids::softOn) == 1;
        du::drawLed(g, { 632.0f, 400.0f }, 3.0f, colours::accent, so && softGr > 0.8f);
        g.setFont(du::font(12.0f, true));
        g.setColour(so ? colours::ink : colours::inkDim);
        g.drawText(so && softGr > 0.05f ? "-" + juce::String(softGr, 1) + " dB" : juce::String("0 dB"), 641, 392, 56, 16, juce::Justification::centredLeft);
    }

    // ---- footer
    const float fy = h - (float) footerH;
    g.setColour(juce::Colour(0xff08090a));
    g.fillRect(0.0f, fy, w, (float) footerH);
    g.setColour(colours::dim);
    g.setFont(du::font(9.5f));
    const double sr = proc.getSampleRate();
    g.drawText(U("Latence ") + juce::String(sr > 0 ? 1000.0 * proc.getLatencySamples() / sr : 4.0, 1) + " ms   -   "
               + (proc.getMainBusNumInputChannels() > 1 ? U("Stéréo") : U("Piste mono")), 12, (int) fy, 240, footerH, juce::Justification::centredLeft);
    g.drawText(U("Double-clic sur un bouton : valeur par défaut"), W - 262, (int) fy, 250, footerH, juce::Justification::centredRight);
}

void Content::resized() {
    prevBtn.setBounds(214, 10, 24, 26);
    presetBtn.setBounds(242, 10, 236, 26);
    nextBtn.setBounds(482, 10, 24, 26);
    calBtn.setBounds(522, 10, 128, 26);
    updateBtn.setBounds(W - 128, 10, 116, 26);
    for (int i = 0; i < 3; ++i) models[(size_t) i].setBounds(20 + i * 108, 70, 104, 26);
    link.setBounds(442, 71, 116, 24);
    autoGain.setBounds(564, 71, 104, 24);
    on.setBounds(674, 71, 124, 24);
    for (auto* k : { &peakRed, &input, &amount }) k->setBounds(22, 106, 156, 192);
    out.setBounds(186, 106, 156, 192);
    for (auto* k : { &hiFreq, &fetAttack, &attack }) k->setBounds(346, 104, 82, 96);
    for (auto* k : { &fetRelease, &release }) k->setBounds(346, 204, 82, 96);
    for (int i = 0; i < 5; ++i) ratios[(size_t) i].setBounds(434, 118 + i * 36, 56, 30);
    for (int i = 0; i < 3; ++i) {
        meters[(size_t) i].setBounds(746, 108 + i * 44, 52, 34);
        hums[(size_t) i].setBounds(500 + i * 50, 264, 46, 26);
    }
    for (int i = 0; i < 2; ++i) revisions[(size_t) i].setBounds(656 + i * 73, 264, 69, 26);
    micOn.setBounds(20, 326, 150, 24);
    micBox.setBounds(182, 364, 176, 26);
    micBtn.setBounds(182, 410, 176, 26);
    micAmount.setBounds(364, 340, 72, 98);
    proximity.setBounds(438, 340, 72, 98);
    softOn.setBounds(526, 326, 168, 24);
    soft.setBounds(526, 352, 92, 92);
    listen.setBounds(624, 358, 72, 26);
    mix.setBounds(712, 330, 88, 110);
}

// ============================================================================ editor
CompEditor::CompEditor(CompProcessor& p) : AudioProcessorEditor(p), content(p) {
    setLookAndFeel(&lnf);
    content.setLookAndFeel(&lnf);
    addAndMakeVisible(content);
    content.onScaleRestored = [this](float s) { applyScale(s); };
    float s = content.scaleMemory > 0.0f ? content.scaleMemory : 1.15f;
    if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        s = juce::jmin(s, (float) d->userArea.getWidth() * 0.9f / (float) Content::W, (float) (d->userArea.getHeight() - 60) * 0.9f / (float) Content::H);
    adjusting = true;
    setResizable(true, true);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio((double) Content::W / Content::H);
    setResizeLimits(juce::roundToInt(Content::W * 0.8f), juce::roundToInt(Content::H * 0.8f),
                    juce::roundToInt(Content::W * 2.4f), juce::roundToInt(Content::H * 2.4f));
    adjusting = false;
    applyScale(s);
}

CompEditor::~CompEditor() {
    content.setLookAndFeel(nullptr);
    setLookAndFeel(nullptr);
}

void CompEditor::applyScale(float s) {
    scale = juce::jlimit(0.8f, 2.4f, s);
    adjusting = true;
    setSize(juce::roundToInt((float) Content::W * scale), juce::roundToInt((float) Content::H * scale));
    content.setTransform(juce::AffineTransform::scale(scale));
    adjusting = false;
}

void CompEditor::resized() {
    if (!adjusting) {
        scale = juce::jlimit(0.8f, 2.4f, (float) getWidth() / (float) Content::W);
        content.setScaleMemory(scale);
    }
    content.setTransform(juce::AffineTransform::scale(scale));
}
