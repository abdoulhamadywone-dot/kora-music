// Diagnostic Musique Tempo — editor
#include "PluginEditor.h"

using namespace tui;
namespace du = tempo::ui;

static juce::String U(const char* s) { return juce::String::fromUTF8(s); }

Content::Content(TempoProcessor& p) : proc(p) {
    for (auto* b : { &copyBpm, &copyKey, &times2, &half, &openFile, &restart, &updateBtn }) addAndMakeVisible(b);
    for (auto* b : { &copyBpm, &copyKey }) b->getProperties().set("primary", true);
    for (auto* b : { &times2, &half, &openFile, &restart, &updateBtn }) b->getProperties().set("fontSize", 11.5f);
    copyBpm.setTooltip(U("Copie le tempo. Dans Cubase : cliquez sur le tempo de la barre de transport, Ctrl+V, Entrée "
                         "(mode tempo fixe)."));
    copyKey.setTooltip(U("Copie la tonalité (par exemple pour la régler dans KoraVox, YO WELL ou Koddé e Kossam)."));
    times2.setTooltip(U("Le double du tempo (par exemple 70 → 140 en trap)."));
    half.setTooltip(U("La moitié du tempo (par exemple 180 → 90)."));
    openFile.setTooltip(U("Analyser un fichier (wav, mp3, aiff, flac) sans le jouer. Vous pouvez aussi le glisser sur la fenêtre."));
    restart.setTooltip(U("Oublier l'analyse et réécouter (pour un autre instrumental)."));

    copyBpm.onClick = [this] { if (s.r.hasTempo) { juce::SystemClipboard::copyTextToClipboard(bpmText()); flash(copyBpm); } };
    copyKey.onClick = [this] { if (s.r.hasKey) { juce::SystemClipboard::copyTextToClipboard(keyText()); flash(copyKey); } };
    times2.onClick = [this] { if (proc.displayedBpm(s.r) * 2.0f <= 400.0f) ++proc.octave; repaint(); };
    half.onClick = [this] { if (proc.displayedBpm(s.r) * 0.5f >= 30.0f) --proc.octave; repaint(); };
    restart.onClick = [this] { proc.restart(); repaint(); };
    openFile.onClick = [this] {
        chooser = std::make_unique<juce::FileChooser>(U("Choisir l'instrumental"), juce::File::getSpecialLocation(juce::File::userMusicDirectory),
                                                      "*.wav;*.mp3;*.aif;*.aiff;*.flac;*.ogg");
        chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this](const juce::FileChooser& fc) {
            const auto f = fc.getResult();
            if (f.existsAsFile()) proc.analyseFile(f);
        });
    };
    updateBtn.onClick = [this] { updateClicked(); };
    refreshUpdateButton();
    if (Updater::autoCheckEnabled()) updater->check(false);

    setSize(W, H);
    juce::String saved = proc.uiLayout;
    if (saved.isEmpty()) saved = TempoProcessor::defaultLayoutFile().loadFileAsString().trim();
    if (saved.startsWith("scale=")) scaleMemory = juce::jlimit(0.0f, 2.5f, saved.fromFirstOccurrenceOf("=", false, false).getFloatValue());
    knownLayoutSerial = proc.uiLayoutSerial;
    s = proc.shown();
    startTimerHz(15);
}

Content::~Content() {
    stopTimer();
    if (layoutDirtyTicks > 0) {
        auto f = TempoProcessor::defaultLayoutFile();
        f.getParentDirectory().createDirectory();
        f.replaceWithText("scale=" + juce::String(scaleMemory, 2));
    }
}

void Content::setScaleMemory(float v) {
    if (std::abs(v - scaleMemory) < 0.001f) return;
    scaleMemory = v;
    proc.uiLayout = "scale=" + juce::String(v, 2);
    layoutDirtyTicks = 15;
}

// "92" when the tempo is whole (most productions), else one decimal ("87.5": Cubase reads the dot)
static juce::String bpmString(float v, bool forClipboard) {
    if (std::fabs(v - std::round(v)) < 0.05f) return juce::String(juce::roundToInt(v));
    const auto t = juce::String(v, 1);
    return forClipboard ? t : t.replaceCharacter('.', ',');
}
juce::String Content::bpmText() const { return bpmString(proc.displayedBpm(s.r), true); }
juce::String Content::keyText() const { return keyNameFr(s.r.key, s.r.minor) + " (" + keyShort(s.r.key, s.r.minor) + ")"; }

void Content::flash(juce::TextButton& b) {
    b.setButtonText(U("Copié !"));
    (&b == &copyBpm ? flashBpm : flashKey) = 22;
}

bool Content::isInterestedInFileDrag(const juce::StringArray& files) {
    for (auto& f : files)
        if (f.endsWithIgnoreCase(".wav") || f.endsWithIgnoreCase(".mp3") || f.endsWithIgnoreCase(".aif") || f.endsWithIgnoreCase(".aiff")
            || f.endsWithIgnoreCase(".flac") || f.endsWithIgnoreCase(".ogg"))
            return true;
    return false;
}
void Content::filesDropped(const juce::StringArray& files, int, int) {
    dragOver = false;
    for (auto& f : files) if (isInterestedInFileDrag({ f })) { proc.analyseFile(juce::File(f)); break; }
    repaint();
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
        case Updater::State::UpToDate:    text = U("À jour v") + Updater::currentVersion(); tip = U("Tempo est à jour."); break;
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
            .withTitle(U("Installation de Tempo v") + i.latestVersion)
            .withMessage(U("L'installeur vient de s'ouvrir. Enregistrez votre projet avant de continuer : l'installeur vous "
                           "proposera de fermer Cubase pour remplacer le plugin."))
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
            .withTitle(U("Tempo v") + i.latestVersion + U(" est disponible"))
            .withMessage(U("Version installée : v") + Updater::currentVersion() + U("\nNouvelle version : v") + i.latestVersion
                         + (notes.isNotEmpty() ? "\n\n" + notes : juce::String()))
            .withButton(U("Télécharger et installer")).withButton(U("Voir sur GitHub")).withButton(U("Plus tard")),
            [up](int r) { if (r == 1) up->downloadAndInstall(); else if (r == 2) up->openReleasePage(); });
        return;
    }
    juce::PopupMenu m;
    m.addSectionHeader(U("Diagnostic Musique Tempo v") + Updater::currentVersion());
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
    s = proc.shown();
    if (flashBpm > 0 && --flashBpm == 0) copyBpm.setButtonText("Copier");
    if (flashKey > 0 && --flashKey == 0) copyKey.setButtonText("Copier");
    copyBpm.setEnabled(s.r.hasTempo);
    times2.setEnabled(s.r.hasTempo);
    half.setEnabled(s.r.hasTempo);
    copyKey.setEnabled(s.r.hasKey);
    repaint(8, headerH + bandH + 4, W - 16, H - footerH - (headerH + bandH + 4));
    if (proc.uiLayoutSerial != knownLayoutSerial) {
        knownLayoutSerial = proc.uiLayoutSerial;
        if (proc.uiLayout.startsWith("scale=")) {
            const float v = proc.uiLayout.fromFirstOccurrenceOf("=", false, false).getFloatValue();
            if (v > 0.0f && std::abs(v - scaleMemory) > 0.001f) { scaleMemory = v; if (onScaleRestored) onScaleRestored(v); }
        }
    }
    if (layoutDirtyTicks > 0 && --layoutDirtyTicks == 0) {
        auto f = TempoProcessor::defaultLayoutFile();
        f.getParentDirectory().createDirectory();
        f.replaceWithText("scale=" + juce::String(scaleMemory, 2));
    }
}

void Content::paint(juce::Graphics& g) {
    const float w = (float) W, h = (float) H;
    juce::ColourGradient bg(juce::Colour(0xff35170b), 0, 0, juce::Colour(0xff180a04), 0, h, false);
    g.setGradientFill(bg);
    g.fillAll();
    g.setTiledImageFill(du::brushedTexture(), 0, 0, 1.0f);
    g.fillAll();

    // ---- header
    const float hh = (float) headerH;
    juce::ColourGradient hg(juce::Colour(0xff8f4b2a), 0, 0, juce::Colour(0xff4a2212), 0, hh, false);
    g.setGradientFill(hg);
    g.fillRect(0.0f, 0.0f, w, hh);
    g.setTiledImageFill(du::brushedLightTexture(), 0, 0, 1.0f);
    g.fillRect(0.0f, 0.0f, w, hh);
    g.setColour(juce::Colours::white.withAlpha(0.18f));
    g.drawHorizontalLine(0, 0, w);
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.drawHorizontalLine(headerH - 1, 0, w);
    du::drawScrew(g, { 8.0f, 8.0f }, 2.6f, 0.9f);
    du::drawScrew(g, { w - 8.0f, 8.0f }, 2.6f, 0.2f);
    const auto lf = du::font(22.0f, true);
    const juce::String a = "Tem", b = "po";
    const float aw = juce::GlyphArrangement::getStringWidth(lf, a), bw = juce::GlyphArrangement::getStringWidth(lf, b);
    g.setFont(lf);
    g.setColour(juce::Colours::black.withAlpha(0.5f));
    g.drawText(a + b, 19, 4, (int) (aw + bw) + 6, 26, juce::Justification::centredLeft);
    g.setColour(colours::ink);
    g.drawText(a, 18, 3, (int) aw + 4, 26, juce::Justification::centredLeft);
    {
        juce::ColourGradient gg(juce::Colour(0xffffe0b0), 0, 6, juce::Colour(0xffd07a35), 0, 28, false);
        g.setGradientFill(gg);
        g.drawText(b, 18 + (int) aw, 3, (int) bw + 4, 26, juce::Justification::centredLeft);
    }
    g.setFont(du::font(12.0f, true));
    g.setColour(colours::inkSoft);
    g.drawText(U("& Tonalité"), 24 + (int) (aw + bw), 9, 80, 18, juce::Justification::centredLeft);
    du::drawBrandMark(g, { 104.0f + aw + bw, 9.0f, 40.0f, 18.0f });
    g.setFont(du::font(9.0f));
    const float mbw = juce::GlyphArrangement::getStringWidth(du::font(9.0f), "Made By ");
    g.setColour(colours::inkDim);
    g.drawText("Made By ", 19, 29, 50, 11, juce::Justification::centredLeft);
    g.setColour(colours::amberInk);
    g.setFont(du::font(9.0f, true));
    g.drawText("Diagnostic Music (Khus)", 19 + (int) mbw, 29, 180, 11, juce::Justification::centredLeft);

    // ---- band
    g.setColour(juce::Colour(0xff140803));
    g.fillRect(0.0f, hh, w, (float) bandH);
    du::drawMotifBand(g, { 0.0f, hh + 1.0f, w, (float) bandH - 2.0f }, 0.6f, false);

    // ---- plate
    const juce::Rectangle<float> plate(8.0f, hh + bandH + 6.0f, w - 16.0f, h - footerH - 8.0f - (hh + bandH + 6.0f));
    du::drawPlate(g, plate, "", "", 0, 0.5f, dragOver);

    // ---- BPM screen
    const auto r = s.r;
    const juce::Rectangle<float> bs(16.0f, 64.0f, 218.0f, 98.0f), ks(238.0f, 64.0f, 216.0f, 98.0f);
    du::drawScreen(g, bs);
    du::drawScreen(g, ks);
    auto label = [&](juce::Rectangle<float> scr, const juce::String& t) {
        g.setFont(du::spaced(8.5f, 0.12f, true));
        g.setColour(colours::dim);
        g.drawText(t, scr.reduced(14.0f, 10.0f).withHeight(12.0f), juce::Justification::centredLeft);
    };
    auto dots = [&](juce::Rectangle<float> scr, float conf) {
        for (int k = 0; k < 3; ++k)
            du::drawLed(g, { scr.getRight() - 40.0f + 10.0f * (float) k, scr.getY() + 16.0f }, 2.6f, colours::accent, conf > 0.2f + 0.3f * (float) k);
    };
    label(bs, "TEMPO (BPM)");
    label(ks, U("TONALITÉ"));
    const bool waiting = s.analysingFile || (!r.hasTempo && !r.hasKey);
    if (r.hasTempo) {
        const float v = proc.displayedBpm(r);
        g.setFont(du::font(42.0f, true));
        g.setColour(juce::Colours::black.withAlpha(0.5f));
        g.drawText(bpmString(v, false), bs.withTrimmedTop(18).withTrimmedBottom(24).translated(0, 1.5f), juce::Justification::centred);
        g.setColour(colours::cream);
        g.drawText(bpmString(v, false), bs.withTrimmedTop(18).withTrimmedBottom(24), juce::Justification::centred);
        dots(bs, r.confidence);
        g.setFont(du::font(10.0f));
        g.setColour(colours::muted);
        g.drawText(U("ou ") + bpmString(v * 2.0f, false) + "  /  " + bpmString(v * 0.5f, false),
                   bs.reduced(14.0f, 8.0f).withTrimmedTop(bs.getHeight() - 30.0f), juce::Justification::centredLeft);
        const float host = proc.hostBpm.load();
        if (host > 0.0f) {
            const bool same = std::fabs(host - v) < 0.05f;
            g.setColour(same ? colours::accent : colours::muted);
            g.drawText(U("projet : ") + bpmString(host, false),
                       bs.reduced(14.0f, 8.0f).withTrimmedTop(bs.getHeight() - 30.0f), juce::Justification::centredRight);
        }
    }
    if (r.hasKey) {
        g.setFont(du::font(25.0f, true));
        g.setColour(juce::Colours::black.withAlpha(0.5f));
        g.drawText(keyNameFr(r.key, r.minor), ks.withTrimmedTop(16).withTrimmedBottom(30).translated(0, 1.5f), juce::Justification::centred);
        g.setColour(colours::cream);
        g.drawText(keyNameFr(r.key, r.minor), ks.withTrimmedTop(16).withTrimmedBottom(30), juce::Justification::centred);
        dots(ks, r.keyConfidence);
        // the relative key has the same notes: good to know for an autotune
        const int rel = r.minor ? (r.key + 3) % 12 : (r.key + 9) % 12;
        g.setFont(du::font(10.0f));
        g.setColour(colours::muted);
        g.drawText(keyShort(r.key, r.minor) + U("  ·  mêmes notes que ") + keyNameFr(rel, !r.minor),
                   ks.reduced(14.0f, 8.0f).withTrimmedTop(ks.getHeight() - 30.0f), juce::Justification::centred);
    }
    if (waiting) {
        g.setFont(du::font(13.0f));
        g.setColour(colours::muted);
        const juce::String t = s.analysingFile ? U("analyse...") : (s.playing ? U("écoute...") : U("—"));
        if (!r.hasTempo) g.drawText(t, bs.withTrimmedTop(16), juce::Justification::centred);
        if (!r.hasKey) g.drawText(t, ks.withTrimmedTop(16), juce::Justification::centred);
    }

    // ---- what is analysed
    juce::String st;
    bool lit = false;
    if (dragOver) { st = U("Déposez l'instrumental ici"); lit = true; }
    else if (s.analysingFile) { st = U("Analyse du fichier... ") + juce::String(juce::roundToInt(s.fileProgress * 100)) + " %"; lit = true; }
    else if (s.fromFile) st = U("Fichier : ") + s.fileName;
    else if (s.fileName.isNotEmpty() && !s.playing) st = U("Résultat ") + s.fileName;
    else if (s.playing && r.seconds < 5.0f) { st = U("Écoute de l'instrumental... (5 à 10 secondes)"); lit = true; }
    else if (s.playing) { st = U("Analysé : ") + juce::String(juce::roundToInt(r.seconds)) + U(" s de musique"); lit = true; }
    else if (r.hasTempo) st = U("Analysé : ") + juce::String(juce::roundToInt(r.seconds)) + U(" s de musique");
    else st = U("Lancez la lecture de l'instrumental, ou ouvrez un fichier");
    du::drawLed(g, { 24.0f, 214.0f }, 3.2f, colours::accent, lit);
    g.setFont(du::font(10.5f));
    g.setColour(colours::inkSoft);
    g.drawFittedText(st, 32, 202, 212, 24, juce::Justification::centredLeft, 2, 0.8f);

    // ---- footer
    const float fy = h - (float) footerH;
    g.setColour(juce::Colour(0xff140803));
    g.fillRect(0.0f, fy, w, (float) footerH);
    g.setColour(colours::dim);
    g.setFont(du::font(9.5f));
    g.drawText(U("Le son passe sans changement"), 12, (int) fy, 220, footerH, juce::Justification::centredLeft);
    g.drawText(U("Glissez un fichier sur la fenêtre"), W - 232, (int) fy, 220, footerH, juce::Justification::centredRight);
}

void Content::resized() {
    updateBtn.setBounds(W - 112, 9, 100, 26);
    copyBpm.setBounds(16, 168, 96, 26);
    times2.setBounds(118, 168, 55, 26);
    half.setBounds(179, 168, 55, 26);
    copyKey.setBounds(298, 168, 96, 26);
    openFile.setBounds(250, 202, 120, 26);
    restart.setBounds(376, 202, 78, 26);
}

// ============================================================================ editor
TempoEditor::TempoEditor(TempoProcessor& p) : AudioProcessorEditor(p), content(p) {
    setLookAndFeel(&lnf);
    content.setLookAndFeel(&lnf);
    addAndMakeVisible(content);
    content.onScaleRestored = [this](float v) { applyScale(v); };
    float v = content.scaleMemory > 0.0f ? content.scaleMemory : 1.2f;
    if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        v = juce::jmin(v, (float) d->userArea.getWidth() * 0.9f / (float) tui::Content::W, (float) (d->userArea.getHeight() - 60) * 0.9f / (float) tui::Content::H);
    adjusting = true;
    setResizable(true, true);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio((double) tui::Content::W / tui::Content::H);
    setResizeLimits(juce::roundToInt(tui::Content::W * 0.8f), juce::roundToInt(tui::Content::H * 0.8f),
                    juce::roundToInt(tui::Content::W * 2.4f), juce::roundToInt(tui::Content::H * 2.4f));
    adjusting = false;
    applyScale(v);
}

TempoEditor::~TempoEditor() {
    content.setLookAndFeel(nullptr);
    setLookAndFeel(nullptr);
}

void TempoEditor::applyScale(float v) {
    scale = juce::jlimit(0.8f, 2.4f, v);
    adjusting = true;
    setSize(juce::roundToInt((float) tui::Content::W * scale), juce::roundToInt((float) tui::Content::H * scale));
    content.setTransform(juce::AffineTransform::scale(scale));
    adjusting = false;
}

void TempoEditor::resized() {
    if (!adjusting) {
        scale = juce::jlimit(0.8f, 2.4f, (float) getWidth() / (float) tui::Content::W);
        content.setScaleMemory(scale);
    }
    content.setTransform(juce::AffineTransform::scale(scale));
}
