// Diagnostic Musique Deesser — editor
#include "PluginEditor.h"

using namespace dui;
namespace du = dees::ui;

static juce::String U(const char* s) { return juce::String::fromUTF8(s); }

Toggle::Toggle(juce::AudioProcessorValueTreeState& st, const juce::String& id, const juce::String& text, const juce::String& style) {
    button.setButtonText(text);
    button.getProperties().set("style", style);
    addAndMakeVisible(button);
    att = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(st, id, button);
}

// ============================================================================ content
Content::Content(DeesserProcessor& p)
    : deess(p.apvts, ids::deess, "DEESSER", "chip"),
      redeess(p.apvts, ids::redeess, "REDEESSER", "chip"),
      listen(p.apvts, ids::listen, U("ÉCOUTE"), "ear"),
      proc(p) {
    for (auto* c : std::initializer_list<juce::Component*> { &amount, &softness, &clarity, &deess, &redeess, &listen, &updateBtn })
        addAndMakeVisible(c);
    amount.attach(p.apvts, ids::amount); amount.setName("Sifflantes");
    softness.attach(p.apvts, ids::soft); softness.setName("Douceur");
    clarity.attach(p.apvts, ids::clarity); clarity.setName(U("Clarté"));
    amount.setHint(U("Sifflantes : les « s », « ch », « t » trop forts sont trouvés tout seuls et adoucis, sans seuil à régler "
                     "(50 % convient à la plupart des voix). La voix garde ses aigus."));
    softness.setHint(U("Douceur : adoucit les aigus durs de tout le morceau (2,5 à 8 kHz), seulement quand ils ressortent. "
                       "Le son devient fluide sans s'étouffer."));
    clarity.setHint(U("Clarté : ajoute de l'air (au-dessus de 10 kHz) sur la voix, retenu sur les sifflantes et les moments "
                      "durs : la clarté revient sans le côté aiguisé."));
    deess.button.setTooltip(U("DEESSER : les sifflantes (s, ch, t)."));
    redeess.button.setTooltip(U("REDEESSER : les aigus durs de tout le morceau."));
    listen.button.setTooltip(U("Écoute : n'entendre que ce qui est retiré, pour vérifier qu'on n'enlève que les sifflantes."));
    clarity.slider.setColour(juce::Slider::rotarySliderFillColourId, juce::Colour(0xffeafffb));

    updateBtn.onClick = [this] { updateClicked(); };
    updateBtn.getProperties().set("fontSize", 11.0f);
    refreshUpdateButton();
    if (Updater::autoCheckEnabled()) updater->check(false);

    setSize(W, H);
    juce::String saved = proc.uiLayout;
    if (saved.isEmpty()) saved = DeesserProcessor::defaultLayoutFile().loadFileAsString().trim();
    if (saved.startsWith("scale=")) scaleMemory = juce::jlimit(0.0f, 2.5f, saved.fromFirstOccurrenceOf("=", false, false).getFloatValue());
    knownLayoutSerial = proc.uiLayoutSerial;
    startTimerHz(30);
}

Content::~Content() {
    stopTimer();
    if (layoutDirtyTicks > 0) {
        auto f = DeesserProcessor::defaultLayoutFile();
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
        case Updater::State::UpToDate:    text = U("À jour v") + Updater::currentVersion(); tip = U("Le Deesser est à jour."); break;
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
            .withTitle(U("Installation du Deesser v") + i.latestVersion)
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
            .withTitle(U("Deesser v") + i.latestVersion + U(" est disponible"))
            .withMessage(U("Version installée : v") + Updater::currentVersion() + U("\nNouvelle version : v") + i.latestVersion
                         + (notes.isNotEmpty() ? "\n\n" + notes : juce::String()))
            .withButton(U("Télécharger et installer")).withButton(U("Voir sur GitHub")).withButton(U("Plus tard")),
            [up](int r) { if (r == 1) up->downloadAndInstall(); else if (r == 2) up->openReleasePage(); });
        return;
    }
    juce::PopupMenu m;
    m.addSectionHeader(U("Diagnostic Musique Deesser v") + Updater::currentVersion());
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
    // the reduction readout: follows a cut at once, lets go slowly (easy to read)
    const float gr = proc.engine.maxGr.load();
    shownGr = gr > shownGr ? gr : shownGr * 0.92f;
    amount.setAlpha(proc.apvts.getRawParameterValue(ids::deess)->load() > 0.5f ? 1.0f : 0.45f);
    softness.setAlpha(proc.apvts.getRawParameterValue(ids::redeess)->load() > 0.5f ? 1.0f : 0.45f);
    repaint(screenArea().toNearestInt().expanded(4));
    if (proc.uiLayoutSerial != knownLayoutSerial) {
        knownLayoutSerial = proc.uiLayoutSerial;
        if (proc.uiLayout.startsWith("scale=")) {
            const float s = proc.uiLayout.fromFirstOccurrenceOf("=", false, false).getFloatValue();
            if (s > 0.0f && std::abs(s - scaleMemory) > 0.001f) { scaleMemory = s; if (onScaleRestored) onScaleRestored(s); }
        }
    }
    if (layoutDirtyTicks > 0 && --layoutDirtyTicks == 0) {
        auto f = DeesserProcessor::defaultLayoutFile();
        f.getParentDirectory().createDirectory();
        f.replaceWithText("scale=" + juce::String(scaleMemory, 2));
    }
}

// analog shapes of the filters, for the curve
static float bellDb(float f, float fc, float q, float db) {
    if (std::fabs(db) < 1.0e-3f) return 0.0f;
    const float A = std::pow(10.0f, db / 40.0f), w = f / fc, a = 1.0f - w * w;
    const float num = a * a + (w * A / q) * (w * A / q), den = a * a + (w / (A * q)) * (w / (A * q));
    return 10.0f * std::log10(num / den);
}
static float shelfDb(float f, float fc, float db) { return db * (0.5f + 0.5f * std::tanh(2.0f * std::log2(f / fc))); }

void Content::paint(juce::Graphics& g) {
    const float w = (float) W, h = (float) H;
    // frame: dark teal metal
    juce::ColourGradient bg(juce::Colour(0xff0f3034), 0, 0, juce::Colour(0xff061618), 0, h, false);
    g.setGradientFill(bg);
    g.fillAll();
    g.setTiledImageFill(du::brushedTexture(), 0, 0, 1.0f);
    g.fillAll();

    // ---- header
    const float hh = (float) headerH;
    juce::ColourGradient hg(juce::Colour(0xff236a70), 0, 0, juce::Colour(0xff0e3a3f), 0, hh, false);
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
    const juce::String a = "De", b = "esser";
    const float aw = juce::GlyphArrangement::getStringWidth(lf, a), bw = juce::GlyphArrangement::getStringWidth(lf, b);
    g.setFont(lf);
    g.setColour(juce::Colours::black.withAlpha(0.5f));
    g.drawText(a + b, 19, 4, (int) (aw + bw) + 6, 26, juce::Justification::centredLeft);
    g.setColour(colours::ink);
    g.drawText(a, 18, 3, (int) aw + 4, 26, juce::Justification::centredLeft);
    {
        juce::ColourGradient gg(juce::Colour(0xffc9fff6), 0, 6, juce::Colour(0xff3aa89c), 0, 28, false);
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
    g.setColour(juce::Colour(0xff041214));
    g.fillRect(0.0f, hh, w, (float) bandH);
    du::drawMotifBand(g, { 0.0f, hh + 1.0f, w, (float) bandH - 2.0f }, 0.6f, false);

    // ---- plate
    const juce::Rectangle<float> plate(8.0f, hh + bandH + 6.0f, w - 16.0f, h - footerH - 8.0f - (hh + bandH + 6.0f));
    du::drawPlate(g, plate, "", "", 0, 0.7f);
    // a thin engraved line between the three parts
    g.setColour(juce::Colours::black.withAlpha(0.25f));
    g.drawVerticalLine(154, plate.getY() + 14.0f, plate.getBottom() - 14.0f);
    g.drawVerticalLine(316, plate.getY() + 14.0f, plate.getBottom() - 14.0f);
    g.setColour(juce::Colours::white.withAlpha(0.07f));
    g.drawVerticalLine(155, plate.getY() + 14.0f, plate.getBottom() - 14.0f);
    g.drawVerticalLine(317, plate.getY() + 14.0f, plate.getBottom() - 14.0f);

    // ---- screen: the live curve of what is taken away
    auto scr = screenArea();
    du::drawScreen(g, scr);
    auto gl = scr.reduced(9.0f, 8.0f);
    const float fLo = 1000.0f, fHi = 18000.0f, dbTop = 6.0f, dbBot = -14.0f;
    auto xOf = [&](float f) { return gl.getX() + gl.getWidth() * std::log(f / fLo) / std::log(fHi / fLo); };
    auto yOf = [&](float db) { return gl.getY() + gl.getHeight() * (dbTop - db) / (dbTop - dbBot); };
    g.setColour(juce::Colours::white.withAlpha(0.07f));
    for (float f : { 2000.0f, 5000.0f, 10000.0f }) g.drawVerticalLine((int) xOf(f), gl.getY(), gl.getBottom());
    g.setColour(juce::Colours::white.withAlpha(0.14f));
    g.drawHorizontalLine((int) yOf(0.0f), gl.getX(), gl.getRight());
    g.setFont(du::font(8.5f));
    g.setColour(colours::dim);
    g.drawText("2k", juce::Rectangle<float>(xOf(2000) - 12, gl.getBottom() - 10, 24, 10), juce::Justification::centred);
    g.drawText("5k", juce::Rectangle<float>(xOf(5000) - 12, gl.getBottom() - 10, 24, 10), juce::Justification::centred);
    g.drawText("10k", juce::Rectangle<float>(xOf(10000) - 12, gl.getBottom() - 10, 24, 10), juce::Justification::centred);
    float sib[dees::Engine::kSib], harsh[dees::Engine::kHarsh];
    for (int i = 0; i < dees::Engine::kSib; ++i) sib[i] = proc.engine.sibGr[i].load();
    for (int i = 0; i < dees::Engine::kHarsh; ++i) harsh[i] = proc.engine.harshGr[i].load();
    const float air = proc.engine.clarityDb.load();
    juce::Path curve, fill;
    const int N = 90;
    for (int k = 0; k <= N; ++k) {
        const float f = fLo * std::pow(fHi / fLo, (float) k / (float) N);
        float db = shelfDb(f, 10000.0f, air);
        for (int i = 0; i < dees::Engine::kSib; ++i) db += bellDb(f, dees::Engine::sibFreq[i], 1.6f, -0.5f * sib[i]);
        for (int i = 0; i < dees::Engine::kHarsh; ++i) db += bellDb(f, dees::Engine::harshFreq[i], 2.2f, -0.7f * harsh[i]);
        const float x = xOf(f), y = juce::jlimit(gl.getY(), gl.getBottom(), yOf(db));
        if (k == 0) { curve.startNewSubPath(x, y); fill.startNewSubPath(x, yOf(0.0f)); fill.lineTo(x, y); }
        else { curve.lineTo(x, y); fill.lineTo(x, y); }
    }
    fill.lineTo(xOf(fHi), yOf(0.0f));
    fill.closeSubPath();
    g.setColour(colours::accent.withAlpha(0.22f));
    g.fillPath(fill);
    g.setColour(colours::accent.withAlpha(0.3f));
    g.strokePath(curve, juce::PathStrokeType(3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(colours::accent);
    g.strokePath(curve, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    // the hiss light and the cut in dB
    const float hiss = proc.engine.hissNow.load();
    du::drawLed(g, { gl.getX() + 5.0f, gl.getY() + 6.0f }, 3.2f, colours::accent, hiss > 0.3f);
    g.setFont(du::font(9.5f, true));
    g.setColour(hiss > 0.3f ? colours::accent : colours::dim);
    g.drawText("S", juce::Rectangle<float>(gl.getX() + 11.0f, gl.getY(), 12.0f, 12.0f), juce::Justification::centredLeft);
    g.setColour(colours::ink);
    g.setFont(du::font(11.0f, true));
    g.drawText(shownGr > 0.05f ? "-" + juce::String(shownGr, 1) + " dB" : U("0 dB"),
               juce::Rectangle<float>(gl.getRight() - 60.0f, gl.getY(), 60.0f, 13.0f), juce::Justification::centredRight);
    if (proc.apvts.getRawParameterValue(ids::listen)->load() > 0.5f) {
        g.setColour(colours::accent);
        g.setFont(du::font(9.5f));
        g.drawText(U("Écoute : ce qui est retiré"), gl.withTrimmedTop(gl.getHeight() - 24.0f).withHeight(12.0f), juce::Justification::centred);
    }

    // ---- footer
    const float fy = h - (float) footerH;
    g.setColour(juce::Colour(0xff041214));
    g.fillRect(0.0f, fy, w, (float) footerH);
    g.setColour(colours::dim);
    g.setFont(du::font(9.5f));
    const double sr = proc.getSampleRate();
    g.drawText(U("Latence ") + juce::String(sr > 0 ? 1000.0 * proc.getLatencySamples() / sr : 2.5, 1) + " ms",
               12, (int) fy, 140, footerH, juce::Justification::centredLeft);
    g.drawText(U("Double-clic : valeur par défaut"), W - 212, (int) fy, 200, footerH, juce::Justification::centredRight);
}

void Content::resized() {
    updateBtn.setBounds(W - 112, 9, 100, 26);
    const int py = headerH + bandH + 6;
    deess.setBounds(22, py + 10, 118, 24);
    amount.setBounds(36, py + 42, 90, 104);
    redeess.setBounds(330, py + 10, 118, 24);
    softness.setBounds(344, py + 42, 90, 104);
    clarity.setBounds(170, py + 104, 64, 72);
    listen.setBounds(242, py + 126, 66, 24);
}

// ============================================================================ editor
DeesserEditor::DeesserEditor(DeesserProcessor& p) : AudioProcessorEditor(p), content(p) {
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

DeesserEditor::~DeesserEditor() {
    content.setLookAndFeel(nullptr);
    setLookAndFeel(nullptr);
}

void DeesserEditor::applyScale(float s) {
    scale = juce::jlimit(0.8f, 2.4f, s);
    adjusting = true;
    setSize(juce::roundToInt((float) Content::W * scale), juce::roundToInt((float) Content::H * scale));
    content.setTransform(juce::AffineTransform::scale(scale));
    adjusting = false;
}

void DeesserEditor::resized() {
    if (!adjusting) {
        scale = juce::jlimit(0.8f, 2.4f, (float) getWidth() / (float) Content::W);
        content.setScaleMemory(scale);
    }
    content.setTransform(juce::AffineTransform::scale(scale));
}
