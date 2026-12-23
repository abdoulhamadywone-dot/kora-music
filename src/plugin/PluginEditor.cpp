// Diagnostic Musique Compresseur — editor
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
      softOn(p.apvts, ids::softOn, "ADOUCISSEUR", "chip"),
      autoGain(p.apvts, ids::autoGain, "GAIN AUTO", "chip"),
      listen(p.apvts, ids::listen, U("ÉCOUTE"), "ear"),
      proc(p) {
    for (auto* c : std::initializer_list<juce::Component*> { &amount, &soft, &attack, &release, &mix, &out, &on, &softOn, &autoGain, &listen, &presetBox, &updateBtn })
        addAndMakeVisible(c);
    amount.attach(p.apvts, ids::amount); amount.setName("Compression");
    soft.attach(p.apvts, ids::soft); soft.setName("Adoucisseur");
    attack.attach(p.apvts, ids::attack); attack.setName("Attaque");
    release.attach(p.apvts, ids::release); release.setName(U("Relâche"));
    mix.attach(p.apvts, ids::mix); mix.setName("Mix");
    out.attach(p.apvts, ids::out); out.setName("Sortie");
    amount.setHint(U("Compression : plus vous montez, plus les passages forts et faibles se rapprochent. Visez 3 à 6 dB à "
                     "l'aiguille pour une voix naturelle, 8 à 10 dB pour une voix très devant."));
    soft.setHint(U("Adoucisseur : après la compression, adoucit les sifflantes et les aigus durs seulement quand ils ressortent, "
                   "et redonne un peu de corps. La voix reste claire."));
    attack.setHint(U("Attaque : courte = les pics sont tenus ; longue = le punch passe."));
    release.setHint(U("Relâche : le temps pour revenir. Elle ralentit d'elle-même quand la compression dure (pas de pompage)."));
    mix.setHint(U("Mix : mélange avec le son d'origine (compression parallèle)."));
    out.setHint(U("Sortie : le volume final (protégé : jamais au-dessus de 0 dB)."));
    on.button.setTooltip(U("Coupez pour comparer avec et sans compression."));
    softOn.button.setTooltip(U("Coupez pour comparer avec et sans l'adoucisseur."));
    autoGain.button.setTooltip(U("Gain auto : rend le volume perdu par la compression."));
    listen.button.setTooltip(U("Écoute : n'entendre que ce que l'adoucisseur retire."));
    static const char* rn[] = { "2:1", "4:1", "8:1", "20:1" };
    static const char* rt[] = { "Doux", "Normal (voix)", "Ferme", "Limiteur" };
    for (int i = 0; i < 4; ++i) {
        auto& b = ratios[(size_t) i];
        b.setButtonText(rn[i]);
        b.setTooltip(rt[i]);
        b.getProperties().set("fontSize", 11.5f);
        b.onClick = [this, i] {
            if (auto* prm = proc.apvts.getParameter(ids::ratio)) { prm->beginChangeGesture(); prm->setValueNotifyingHost(prm->convertTo0to1((float) i)); prm->endChangeGesture(); }
        };
        addAndMakeVisible(b);
    }
    for (int i = 0; i < proc.getNumPrograms(); ++i) presetBox.addItem(proc.getProgramName(i), i + 1);
    presetBox.setSelectedId(proc.program + 1, juce::dontSendNotification);
    presetBox.setTooltip(U("Préréglages : un point de départ, à ajuster avec le bouton Compression."));
    presetBox.onChange = [this] { if (presetBox.getSelectedId() > 0) proc.setCurrentProgram(presetBox.getSelectedId() - 1); };

    updateBtn.onClick = [this] { updateClicked(); };
    updateBtn.getProperties().set("fontSize", 11.0f);
    refreshUpdateButton();
    if (Updater::autoCheckEnabled()) updater->check(false);

    setSize(W, H);
    juce::String saved = proc.uiLayout;
    if (saved.isEmpty()) saved = CompProcessor::defaultLayoutFile().loadFileAsString().trim();
    if (saved.startsWith("scale=")) scaleMemory = juce::jlimit(0.0f, 2.5f, saved.fromFirstOccurrenceOf("=", false, false).getFloatValue());
    knownLayoutSerial = proc.uiLayoutSerial;
    startTimerHz(30);
}

Content::~Content() {
    stopTimer();
    if (layoutDirtyTicks > 0) {
        auto f = CompProcessor::defaultLayoutFile();
        f.getParentDirectory().createDirectory();
        f.replaceWithText("scale=" + juce::String(scaleMemory, 2));
    }
}

void Content::setScaleMemory(float s) {
    if (std::abs(s - scaleMemory) < 0.001f) return;
    scaleMemory = s;
    proc.uiLayout = "scale=" + juce::String(s, 2);
    layoutDirtyTicks = 15;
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
        case Updater::State::UpToDate:    text = U("À jour v") + Updater::currentVersion(); tip = U("Le Compresseur est à jour."); break;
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
            .withTitle(U("Installation du Compresseur v") + i.latestVersion)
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
            .withTitle(U("Compresseur v") + i.latestVersion + U(" est disponible"))
            .withMessage(U("Version installée : v") + Updater::currentVersion() + U("\nNouvelle version : v") + i.latestVersion
                         + (notes.isNotEmpty() ? "\n\n" + notes : juce::String()))
            .withButton(U("Télécharger et installer")).withButton(U("Voir sur GitHub")).withButton(U("Plus tard")),
            [up](int r) { if (r == 1) up->downloadAndInstall(); else if (r == 2) up->openReleasePage(); });
        return;
    }
    juce::PopupMenu m;
    m.addSectionHeader(U("Diagnostic Musique Compresseur v") + Updater::currentVersion());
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
    // the needle: quick to fall, a little weight coming back
    const float gr = proc.engine.grDb.load();
    needle += (gr - needle) * (gr > needle ? 0.45f : 0.22f);
    auto meter = [](std::atomic<float>& a, float& shown) {
        const float d = juce::Decibels::gainToDecibels(a.exchange(0.0f), -60.0f);
        shown = juce::jmax(d, shown - 1.2f);
    };
    meter(proc.engine.inPeak, inDb);
    meter(proc.engine.outPeak, outDb);
    const float sg = proc.engine.soft.maxGr.load();
    softGr = sg > softGr ? sg : softGr * 0.9f;
    auto P = [this](const char* id) { return proc.apvts.getRawParameterValue(id)->load(); };
    const float a = P(ids::on) > 0.5f ? 1.0f : 0.45f;
    for (auto* k : { &amount, &attack, &release }) k->setAlpha(a);
    soft.setAlpha(P(ids::softOn) > 0.5f ? 1.0f : 0.45f);
    const int r = juce::roundToInt(P(ids::ratio));
    for (int i = 0; i < 4; ++i) ratios[(size_t) i].setToggleState(i == r, juce::dontSendNotification);
    if (!presetBox.isPopupActive()) {            // "*": adjusted since; the preset can be chosen again
        if (proc.presetModified()) {
            const auto t = proc.getProgramName(proc.program) + " *";
            if (presetBox.getText() != t) presetBox.setText(t, juce::dontSendNotification);
        } else if (presetBox.getSelectedId() != proc.program + 1) presetBox.setSelectedId(proc.program + 1, juce::dontSendNotification);
    }
    repaint(screenArea().toNearestInt().expanded(4));
    if (proc.uiLayoutSerial != knownLayoutSerial) {
        knownLayoutSerial = proc.uiLayoutSerial;
        if (proc.uiLayout.startsWith("scale=")) {
            const float s = proc.uiLayout.fromFirstOccurrenceOf("=", false, false).getFloatValue();
            if (s > 0.0f && std::abs(s - scaleMemory) > 0.001f) { scaleMemory = s; if (onScaleRestored) onScaleRestored(s); }
        }
    }
    if (layoutDirtyTicks > 0 && --layoutDirtyTicks == 0) {
        auto f = CompProcessor::defaultLayoutFile();
        f.getParentDirectory().createDirectory();
        f.replaceWithText("scale=" + juce::String(scaleMemory, 2));
    }
}

void Content::paint(juce::Graphics& g) {
    const float w = (float) W, h = (float) H;
    // frame: dark teal metal
    juce::ColourGradient bg(juce::Colour(0xff10233f), 0, 0, juce::Colour(0xff060d1a), 0, h, false);
    g.setGradientFill(bg);
    g.fillAll();
    g.setTiledImageFill(du::brushedTexture(), 0, 0, 1.0f);
    g.fillAll();

    // ---- header
    const float hh = (float) headerH;
    juce::ColourGradient hg(juce::Colour(0xff27548f), 0, 0, juce::Colour(0xff102a52), 0, hh, false);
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
    const auto lf = du::font(22.0f, true);
    const juce::String a = "Compres", b = "seur";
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
    g.drawText("Made By ", 19, 29, 50, 11, juce::Justification::centredLeft);
    g.setColour(colours::amberInk);
    g.setFont(du::font(9.0f, true));
    g.drawText("Diagnostic Music (Khus)", 19 + (int) mbw, 29, 180, 11, juce::Justification::centredLeft);

    // ---- motif band
    g.setColour(juce::Colour(0xff050c18));
    g.fillRect(0.0f, hh, w, (float) bandH);
    du::drawMotifBand(g, { 0.0f, hh + 1.0f, w, (float) bandH - 2.0f }, 0.6f, false);

    // ---- plate
    const juce::Rectangle<float> plate(8.0f, hh + bandH + 6.0f, w - 16.0f, h - footerH - 8.0f - (hh + bandH + 6.0f));
    du::drawPlate(g, plate, "", "", 0, 0.7f);
    for (float x : { 150.0f, 409.0f }) {
        g.setColour(juce::Colours::black.withAlpha(0.25f));
        g.drawVerticalLine((int) x, plate.getY() + 14.0f, plate.getBottom() - 14.0f);
        g.setColour(juce::Colours::white.withAlpha(0.07f));
        g.drawVerticalLine((int) x + 1, plate.getY() + 14.0f, plate.getBottom() - 14.0f);
    }

    // ---- needle meter: reduction in dB, 0 on the right as on the classic units
    const auto scr = screenArea();
    du::drawScreen(g, scr);
    const auto face = scr.reduced(7.0f);
    {
        juce::Graphics::ScopedSaveState ss(g);
        juce::Path clip; clip.addRoundedRectangle(face, 4.0f);
        g.reduceClipRegion(clip);
        juce::ColourGradient lamp(juce::Colour(0xfffff3d2), face.getCentreX(), face.getBottom() + 10.0f, juce::Colour(0xffd9b878), face.getX(), face.getY(), true);
        g.setGradientFill(lamp);
        g.fillRect(face);
        const juce::Point<float> pivot(face.getCentreX(), face.getBottom() + 34.0f);
        const float R = 104.0f;
        const juce::Colour black(0xff2a2118), blue(0xff1f5fb8);
        auto angle = [](float gr) { return juce::jmap(std::sqrt(juce::jlimit(0.0f, 20.0f, gr) / 20.0f), 0.0f, 1.0f, 0.80f, -0.80f); };
        juce::Path arc; arc.addCentredArc(pivot.x, pivot.y, R, R, 0.0f, -0.80f, 0.80f, true);
        g.setColour(black); g.strokePath(arc, juce::PathStrokeType(1.2f));
        juce::Path zone; zone.addCentredArc(pivot.x, pivot.y, R - 3.0f, R - 3.0f, 0.0f, angle(6.0f), angle(3.0f), true);   // the natural zone
        g.setColour(blue.withAlpha(0.75f)); g.strokePath(zone, juce::PathStrokeType(4.0f));
        g.setFont(du::font(9.5f, true));
        for (float v : { 0.0f, 1.0f, 3.0f, 6.0f, 10.0f, 15.0f, 20.0f }) {
            const float an = angle(v);
            g.setColour(black);
            g.drawLine({ pivot.getPointOnCircumference(R, an), pivot.getPointOnCircumference(R + 6.0f, an) }, 1.2f);
            g.drawText(juce::String((int) v), juce::Rectangle<float>(22, 11).withCentre(pivot.getPointOnCircumference(R + 13.0f, an)), juce::Justification::centred);
        }
        g.setFont(du::spaced(8.5f, 0.12f, true));
        g.setColour(black.withAlpha(0.7f));
        g.drawText(U("RÉDUCTION dB"), face.withTrimmedTop(48.0f).withHeight(12.0f), juce::Justification::centred);
        const float an = angle(needle);
        const auto tip = pivot.getPointOnCircumference(R + 4.0f, an);
        g.setColour(juce::Colours::black.withAlpha(0.22f));
        g.drawLine({ pivot.translated(3, 3), tip.translated(3, 3) }, 2.0f);
        g.setColour(juce::Colour(0xffb3261e));
        g.drawLine({ pivot, tip }, 1.8f);
        // in / out bars at the foot of the dial
        auto bar = [&](float y, const juce::String& t, float d) {
            g.setColour(juce::Colours::black.withAlpha(0.72f));
            const juce::Rectangle<float> b(face.getX() + 40.0f, y, face.getWidth() - 50.0f, 6.0f);
            g.fillRoundedRectangle(b, 2.0f);
            g.setColour(d > -1.0f ? juce::Colour(0xffef6860) : colours::accent);
            g.fillRoundedRectangle(b.reduced(1.0f).withWidth((b.getWidth() - 2.0f) * juce::jlimit(0.0f, 1.0f, (d + 48.0f) / 48.0f)), 1.5f);
            g.setColour(black);
            g.setFont(du::font(8.0f, true));
            g.drawText(t, juce::Rectangle<float>(face.getX() + 4.0f, y - 2.0f, 34.0f, 10.0f), juce::Justification::centredRight);
        };
        g.setColour(juce::Colour(0xffe7cd96));
        g.fillRect(face.withTrimmedTop(face.getHeight() - 23.0f));
        bar(face.getBottom() - 19.0f, U("ENTRÉE"), inDb);
        bar(face.getBottom() - 9.0f, "SORTIE", outDb);
        // glass
        juce::ColourGradient gl(juce::Colours::white.withAlpha(0.28f), face.getX(), face.getY(), juce::Colours::white.withAlpha(0.0f), face.getX(), face.getY() + 34.0f, false);
        g.setGradientFill(gl);
        g.fillRect(face.withHeight(34.0f));
    }
    // what the softener is doing now
    {
        const bool so = proc.apvts.getRawParameterValue(ids::softOn)->load() > 0.5f;
        du::drawLed(g, { 432.0f, 256.0f }, 3.0f, colours::accent, so && softGr > 0.8f);
        g.setFont(du::font(11.0f, true));
        g.setColour(so ? colours::ink : colours::inkDim);
        g.drawText(so && softGr > 0.05f ? "-" + juce::String(softGr, 1) + " dB" : juce::String("0 dB"), 442, 248, 84, 16, juce::Justification::centredLeft);
        g.setColour(colours::inkSoft);
        g.drawText(U("Réduit ") + juce::String(needle, 1) + " dB", 20, 248, 122, 16, juce::Justification::centred);
    }

    // ---- footer
    const float fy = h - (float) footerH;
    g.setColour(juce::Colour(0xff050c18));
    g.fillRect(0.0f, fy, w, (float) footerH);
    g.setColour(colours::dim);
    g.setFont(du::font(9.5f));
    const double sr = proc.getSampleRate();
    g.drawText(U("Latence ") + juce::String(sr > 0 ? 1000.0 * proc.getLatencySamples() / sr : 4.0, 1) + " ms",
               12, (int) fy, 140, footerH, juce::Justification::centredLeft);
    g.drawText(U("Double-clic : valeur par défaut"), W - 212, (int) fy, 200, footerH, juce::Justification::centredRight);
}

void Content::resized() {
    presetBox.setBounds(226, 9, 212, 26);
    updateBtn.setBounds(W - 112, 9, 100, 26);
    on.setBounds(20, 68, 122, 24);
    amount.setBounds(20, 98, 122, 146);
    autoGain.setBounds(26, 270, 110, 24);
    softOn.setBounds(418, 68, 122, 24);
    soft.setBounds(418, 98, 122, 146);
    listen.setBounds(434, 270, 90, 24);
    for (int i = 0; i < 4; ++i) ratios[(size_t) i].setBounds(160 + i * 61, 184, 57, 24);
    Knob* small[] = { &attack, &release, &mix, &out };
    for (int i = 0; i < 4; ++i) small[i]->setBounds(158 + i * 61, 214, 61, 84);
}

// ============================================================================ editor
CompEditor::CompEditor(CompProcessor& p) : AudioProcessorEditor(p), content(p) {
    setLookAndFeel(&lnf);
    content.setLookAndFeel(&lnf);
    addAndMakeVisible(content);
    content.onScaleRestored = [this](float s) { applyScale(s); };
    float s = content.scaleMemory > 0.0f ? content.scaleMemory : 1.2f;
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
