// Koddé e Kossam — interface flow test (developer / CI tool, not shipped).
//
// Opens the real editor in a window, like a DAW, and uses it like a person would: goes through the
// six tabs (M1, M2, AM, PT, Vocodeur, Foule), checks that nothing overlaps or leaves the window,
// turns Hauteur with "Lier" on (Formant must follow), switches "Fin" (cents), draws a step in the
// sequencer, loads presets with the arrows, plays MIDI notes for the talkbox, resizes the window,
// and checks that the tab and the size come back with the project.
//
//   kossam_flowtest [snapshot-folder]     (or KOSSAM_SNAPSHOT_DIR=folder)
#include "../src/plugin/PluginEditor.h"
#include "../src/plugin/Presets.h"
#include <cstdio>
#include <cstdlib>
#if JUCE_LINUX
 #include <dlfcn.h>
#endif

using namespace kui;

#if JUCE_LINUX
// A console program keeps Xlib's default error handler, which ends the program on harmless errors
// from a desktop without a window manager (CI's xvfb).
static int ignoreXError(void*, void*) { return 0; }
static void installTolerantXErrorHandler() {
    if (auto* lib = dlopen("libX11.so.6", RTLD_LAZY | RTLD_GLOBAL))
        if (auto* setHandler = (void* (*)(int (*)(void*, void*))) dlsym(lib, "XSetErrorHandler"))
            setHandler(ignoreXError);
}
#endif

static int failures = 0;
static void check(bool ok, const juce::String& what) {
    std::printf("  %s %s\n", ok ? "ok:  " : "FAIL:", what.toRawUTF8());
    if (!ok) {
        ++failures;
        if (std::getenv("GITHUB_ACTIONS") != nullptr)
            std::printf("::error title=Interface test::%s\n", what.toRawUTF8());
    }
    std::fflush(stdout);
}

template <typename T>
static void collect(juce::Component& c, std::vector<T*>& out) {
    for (auto* ch : c.getChildren()) {
        if (auto* t = dynamic_cast<T*>(ch)) out.push_back(t);
        collect(*ch, out);
    }
}

static void pump(int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil(ms); }

static void snapshot(juce::Component& c, const juce::String& folder, const juce::String& name) {
    if (folder.isEmpty()) return;
    juce::Desktop::getInstance().getMainMouseSource().setScreenPosition({ 1590.0f, 990.0f });
    pump(250);
    std::vector<juce::TooltipWindow*> tips;
    collect(c, tips);
    for (auto* t : tips) t->setVisible(false);
    const float scale = juce::jlimit(0.5f, 3.0f, (float) juce::SystemStats::getEnvironmentVariable("KOSSAM_SNAPSHOT_SCALE", "1").getDoubleValue());
    auto img = c.createComponentSnapshot(c.getLocalBounds(), true, scale);
    juce::File f = juce::File(folder).getChildFile(name);
    f.deleteFile();
    juce::FileOutputStream os(f);
    juce::PNGImageFormat png;
    check(os.openedOk() && png.writeImageToStream(img, os), "snapshot " + name);
}

// a sung voice (A3 -> B3, vibrato, a few harmonics) and, if asked, MIDI notes held for the talkbox
static void render(KossamProcessor& p, int blocks, std::initializer_list<int> notesOn = {}, bool noteOff = false) {
    juce::AudioBuffer<float> buf(2, 512);
    juce::MidiBuffer midi;
    static double ph = 0;
    static long n = 0;
    for (int b = 0; b < blocks; ++b) {
        midi.clear();
        if (b == 0) for (int k : notesOn) midi.addEvent(juce::MidiMessage::noteOn(1, k, (juce::uint8) 100), 0);
        if (b == 0 && noteOff) midi.addEvent(juce::MidiMessage::allNotesOff(1), 0);
        for (int i = 0; i < 512; ++i) {
            const double t = (double) n++ / 48000.0;
            const double semis = 0.25 * std::sin(2 * juce::MathConstants<double>::pi * 5.5 * t) + (std::fmod(t, 2.4) < 1.2 ? 0.0 : 2.0);
            ph += 2 * juce::MathConstants<double>::pi * 220.0 * std::pow(2.0, semis / 12.0) / 48000.0;
            const float v = 0.22f * (float) (std::sin(ph) + 0.5 * std::sin(2 * ph) + 0.3 * std::sin(3 * ph) + 0.15 * std::sin(5 * ph));
            buf.setSample(0, i, v); buf.setSample(1, i, v);
        }
        p.processBlock(buf, midi);
    }
}

static float param(KossamProcessor& p, const juce::String& id) { return p.apvts.getRawParameterValue(id)->load(); }
static void set(KossamProcessor& p, const juce::String& id, float v) {
    if (auto* prm = p.apvts.getParameter(id)) prm->setValueNotifyingHost(prm->convertTo0to1(v));
}

// every visible control of a component sits inside it and does not cover another one
static void checkLayout(juce::Component& root, juce::Component& area, const juce::String& what) {
    std::vector<juce::Component*> items;
    for (auto* c : area.getChildren())
        if (c->isVisible() && c->getWidth() > 0) items.push_back(c);
    bool inside = true, apart = true;
    juce::String detail;
    for (size_t i = 0; i < items.size(); ++i) {
        const auto b = root.getLocalArea(&area, items[i]->getBounds());
        if (!root.getLocalBounds().contains(b) || !area.getLocalBounds().contains(items[i]->getBounds())) {
            inside = false; detail << " out:" << items[i]->getBounds().toString();
        }
        for (size_t j = i + 1; j < items.size(); ++j)
            if (items[i]->getBounds().intersects(items[j]->getBounds())) {
                // a knob and the combo it replaces (Vitesse / Valeur) share a place, but never show together
                apart = false; detail << " overlap:" << items[i]->getBounds().toString() << "/" << items[j]->getBounds().toString();
            }
    }
    check(inside && apart, what + detail);
}

static juce::MouseEvent mouseAt(juce::Component& c, juce::Point<float> p) {
    auto src = juce::Desktop::getInstance().getMainMouseSource();
    const auto now = juce::Time::getCurrentTime();
    return juce::MouseEvent(src, p, juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, p, now, 1, false);
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    juce::ScopedJuceInitialiser_GUI gui;
#if JUCE_LINUX
    installTolerantXErrorHandler();
#endif
    juce::String folder = argc > 1 ? juce::String(argv[1]) : juce::SystemStats::getEnvironmentVariable("KOSSAM_SNAPSHOT_DIR", {});
    if (folder.isNotEmpty()) juce::File(folder).createDirectory();

    // start from the factory state (the default file may hold a developer's own size)
    const auto defFile = KossamProcessor::defaultLayoutFile();
    const juce::String keepDefault = defFile.existsAsFile() ? defFile.loadFileAsString() : juce::String();
    defFile.deleteFile();

    std::printf("[interface]\n");
    juce::MemoryBlock projectState;
    {
        KossamProcessor proc;
        proc.setPlayConfigDetails(2, 2, 48000.0, 512);
        proc.prepareToPlay(48000.0, 512);
        render(proc, 30);

        std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
        auto* ke = dynamic_cast<KossamEditor*>(editor.get());
        check(ke != nullptr, "the editor is Koddé e Kossam's own interface");
        if (ke == nullptr) return 1;
        auto& content = ke->getContent();
        juce::DocumentWindow window("Kodde e Kossam flow test", juce::Colours::black, juce::DocumentWindow::closeButton);
        window.setUsingNativeTitleBar(true);
        window.setContentNonOwned(editor.get(), true);
        window.setVisible(true);
        for (int k = 0; k < 30; ++k) { render(proc, 3); pump(33); }

        // ---- size
        check(content.getWidth() == Content::W && content.getHeight() == Content::H, "the interface is drawn at 980 x 640");
        float expected = 1.0f;
        if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            expected = juce::jlimit(0.5f, 1.0f, juce::jmin(1.0f, (float) d->userArea.getWidth() * 0.95f / (float) Content::W,
                                                           (float) (d->userArea.getHeight() - 60) * 0.95f / (float) Content::H));
        check(std::abs(ke->getScale() - expected) < 0.01f, "it opens at full size if the screen allows (" + editor->getBounds().toString() + ")");
        check(editor->getWidth() == juce::roundToInt(Content::W * ke->getScale()), "the window follows the scale");

        // ---- the six tabs
        check(content.currentTab() == Content::Vocoder, "it opens on the Vocodeur tab");
        const char* tabNames[] = { "M1", "M2", "AM", "PT", "VOCODEUR", "FOULE" };
        const char* files[] = { "kossam_m1.png", "kossam_m2.png", "kossam_am.png", "kossam_pt.png", "kossam_vocodeur.png", "kossam_foule.png" };
        for (int t = 0; t < Content::NumTabs; ++t) {
            check(content.tabButton(t).getButtonText() == tabNames[t], juce::String("tab ") + tabNames[t]);
            content.tabButton(t).triggerClick();
            pump(120);
            check(content.currentTab() == t && content.page(t)->isVisible(), juce::String("a click on ") + tabNames[t] + " shows its page");
            int shown = 0;
            for (int u = 0; u < Content::NumTabs; ++u) shown += content.page(u)->isVisible() ? 1 : 0;
            check(shown == 1, "one page at a time");
            checkLayout(content, *content.page(t), juce::String("page ") + tabNames[t] + ": everything inside, nothing overlaps");
        }
        // whole window: header and bender controls inside, no overlap between them
        {
            std::vector<juce::Component*> top;
            for (auto* c : content.getChildren())
                if (c->isVisible() && c->getBounds().getY() < Content::headerH + Content::bandH + 8 + 300 + 8) top.push_back(c);
            bool ok = true;
            juce::String detail;
            for (size_t i = 0; i < top.size(); ++i) {
                if (!content.getLocalBounds().contains(top[i]->getBounds())) { ok = false; detail << " out:" << top[i]->getBounds().toString(); }
                for (size_t j = i + 1; j < top.size(); ++j)
                    if (top[i]->getBounds().intersects(top[j]->getBounds())) { ok = false; detail << " " << top[i]->getBounds().toString() << "/" << top[j]->getBounds().toString(); }
            }
            check(ok, "header and bender: everything inside the window, nothing overlaps" + detail);
        }

        // ---- the bender: Hauteur, Lier, Fin
        auto& pitch = content.pitchKnob();
        auto& formant = content.formantKnob();
        set(proc, ids::link, 0); set(proc, ids::fine, 0);
        pump(100);
        pitch.slider.onDragStart(); pitch.slider.setValue(5.0, juce::sendNotificationSync); pitch.slider.onDragEnd();
        pump(100);
        check(std::abs(param(proc, ids::pitch) - 5.0f) < 0.01f && std::abs(param(proc, ids::formant)) < 0.01f,
              "Hauteur +5 without Lier: the formant stays at 0");
        check(pitch.slider.getTextFromValue(pitch.slider.getValue()).contains("demi-tons"), "Hauteur shows semitones (" + pitch.slider.getTextFromValue(pitch.slider.getValue()) + ")");
        set(proc, ids::link, 1);
        pump(100);
        pitch.slider.onDragStart(); pitch.slider.setValue(2.0, juce::sendNotificationSync); pitch.slider.onDragEnd();
        pump(150);
        check(std::abs(param(proc, ids::pitch) - 2.0f) < 0.01f && std::abs(param(proc, ids::formant) + 3.0f) < 0.01f,
              "with Lier, Hauteur 5 -> 2 moves Formant 0 -> -3 (formant " + juce::String(param(proc, ids::formant), 2) + ")");
        formant.slider.onDragStart(); formant.slider.setValue(0.0, juce::sendNotificationSync); formant.slider.onDragEnd();
        pump(150);
        check(std::abs(param(proc, ids::pitch) - 5.0f) < 0.01f, "and Formant back to 0 brings Hauteur back to +5");
        set(proc, ids::link, 0);
        set(proc, ids::fine, 1);
        pump(150);
        pitch.slider.setValue(0.37, juce::sendNotificationSync);
        pump(100);
        check(std::abs(param(proc, ids::pitch) - 0.37f) < 0.006f, "with Fin, Hauteur takes cents (+37 cents)");
        check(pitch.slider.getTextFromValue(pitch.slider.getValue()).contains("cents"), "and shows cents (" + pitch.slider.getTextFromValue(pitch.slider.getValue()) + ")");
        set(proc, ids::fine, 0);
        pump(150);
        check(std::abs(pitch.slider.getInterval() - 1.0) < 1e-6, "without Fin the knob steps by semitones again");
        set(proc, ids::pitch, 0); set(proc, ids::formant, 0);

        // ---- Autotune: off by default (nothing is corrected), one click to switch it, one to mute it again
        {
            std::vector<juce::ToggleButton*> tbs;
            collect(content, tbs);
            juce::ToggleButton* at = nullptr;
            for (auto* t : tbs) if (t->getButtonText() == "AUTOTUNE") at = t;
            check(at != nullptr && !at->getToggleState() && param(proc, ids::tune) < 0.5f, "the AUTOTUNE switch is there, off by default");
            if (at != nullptr) {
                at->triggerClick(); pump(60);
                check(param(proc, ids::tune) > 0.5f, "a click switches the autotune on");
                at->triggerClick(); pump(60);
                check(param(proc, ids::tune) < 0.5f, "and another click mutes it");
            }
            check(param(proc, ids::key) < 0.5f, "the key is detected from the voice by default (Auto)");
        }

        // ---- Flatten on a note: the screen shows the heard note
        set(proc, ids::flatten, 1); set(proc, ids::flatNote, 50);
        for (int k = 0; k < 20; ++k) { render(proc, 3); pump(20); }
        check(std::abs(proc.engine.outMidi.load() - 50.0f) < 0.6f, "Flatten on Ré3: the heard note is Ré3 (" + noteLabel(proc.engine.outMidi.load()) + ")");
        set(proc, ids::flatten, 0);

        // ---- M1: sequence, draw a step with the mouse
        content.tabButton(Content::M1).triggerClick();
        set(proc, ids::mod("m1", "on"), 1);
        set(proc, ids::mod("m1", "shape"), (float) kossam::ModShape::Sequence);
        pump(200);
        std::vector<StepEditor*> seqs;
        collect(*content.page(Content::M1), seqs);
        check(seqs.size() == 1 && seqs[0]->isVisible(), "shape Séquence shows the 16-step editor");
        if (!seqs.empty() && seqs[0]->isVisible()) {
            auto& se = *seqs[0];
            const auto a = se.getLocalBounds().toFloat().reduced(6.0f);
            const juce::Point<float> p(a.getX() + a.getWidth() / 16.0f * 2.5f, a.getY() + 0.5f);   // step 3, top
            se.mouseDown(mouseAt(se, p));
            se.mouseUp(mouseAt(se, p));
            check(std::abs(param(proc, ids::step("m1", 2)) - 1.0f) < 0.05f, "a click at the top of step 3 sets it to +12 (" + juce::String(param(proc, ids::step("m1", 2)), 2) + ")");
            const juce::Point<float> q(a.getX() + a.getWidth() / 16.0f * 2.5f, a.getCentreY() + a.getHeight() * 0.25f);
            se.mouseDown(mouseAt(se, q));
            se.mouseUp(mouseAt(se, q));
            check(std::abs(param(proc, ids::step("m1", 2)) * 12.0f + 6.0f) < 0.6f, "a click a quarter down sets it to -6 semitones");
        }
        for (int k = 0; k < 10; ++k) { render(proc, 3); pump(33); }
        snapshot(content, folder, "kossam_m1_sequence.png");
        set(proc, ids::mod("m1", "shape"), 0);
        set(proc, ids::mod("m1", "sync"), 0);
        pump(200);
        check(seqs.empty() || !seqs[0]->isVisible(), "shape Sinus hides the step editor");
        for (int k = 0; k < 10; ++k) { render(proc, 3); pump(33); }
        snapshot(content, folder, "kossam_m1.png");
        set(proc, ids::mod("m1", "on"), 0);

        // ---- presets with the arrows
        juce::TextButton* next = nullptr;
        {
            std::vector<juce::TextButton*> bs;
            collect(content, bs);
            for (auto* b : bs) if (b->getButtonText() == juce::String::fromUTF8("›")) next = b;
        }
        check(next != nullptr, "the › preset button exists");
        if (next != nullptr) {
            proc.setCurrentProgram(0);
            pump(100);
            int vocoderPreset = -1;
            const auto& list = factoryPresets();
            for (size_t i = 0; i < list.size(); ++i) if (juce::String::fromUTF8(list[i].name).startsWith("Talkbox California")) vocoderPreset = (int) i;
            for (int i = 0; i < vocoderPreset; ++i) { next->triggerClick(); pump(60); }
            check(proc.currentPresetName.startsWith("Talkbox California") && param(proc, ids::voc("on")) > 0.5f,
                  "the › arrow walks to « Talkbox California »: vocoder on (" + proc.currentPresetName + ")");
        }

        // ---- talkbox from the MIDI keyboard
        content.tabButton(Content::Vocoder).triggerClick();
        render(proc, 4, { 48, 52, 55 });
        for (int k = 0; k < 30; ++k) { render(proc, 3); pump(33); }
        check(proc.heldNoteCount.load() == 3, "three MIDI notes held are seen (" + juce::String(proc.heldNoteCount.load()) + ")");
        check(proc.engine.vocPlaying.load() == 3, "the talkbox plays them (" + juce::String(proc.engine.vocPlaying.load()) + " notes)");
        snapshot(content, folder, "kossam_vocodeur.png");
        snapshot(content, folder, "kossam.png");
        render(proc, 2, {}, true);
        pump(100);
        check(proc.heldNoteCount.load() == 0, "all notes off releases them");

        // ---- crowd page
        proc.setCurrentProgram(0);
        content.tabButton(Content::Choir).triggerClick();
        set(proc, ids::choir("on"), 1);
        for (int k = 0; k < 20; ++k) { render(proc, 3); pump(33); }
        snapshot(content, folder, "kossam_foule.png");
        content.tabButton(Content::AM).triggerClick();
        set(proc, ids::mod("am", "on"), 1);
        for (int k = 0; k < 10; ++k) { render(proc, 3); pump(33); }
        snapshot(content, folder, "kossam_am.png");
        content.tabButton(Content::PT).triggerClick();
        set(proc, ids::mod("pt", "on"), 1);
        for (int k = 0; k < 10; ++k) { render(proc, 3); pump(33); }
        snapshot(content, folder, "kossam_pt.png");
        set(proc, ids::mod("am", "on"), 0); set(proc, ids::mod("pt", "on"), 0); set(proc, ids::choir("on"), 0);

        // ---- size: the corner, then the project remembers it with the tab
        content.tabButton(Content::Choir).triggerClick();
        editor->setSize(juce::roundToInt(Content::W * 0.8f), juce::roundToInt(Content::H * 0.8f));
        pump(200);
        check(std::abs(ke->getScale() - 0.8f) < 0.01f, "resizing the window scales the interface (" + juce::String(ke->getScale(), 2) + ")");
        check(proc.uiLayout.startsWith("scale=0.8"), "the size is kept for the project (" + proc.uiLayout + ")");
        proc.getStateInformation(projectState);

        window.setVisible(false);
        window.clearContentComponent();
        editor.reset();
    }

    std::printf("[project reopened]\n");
    {
        KossamProcessor proc;
        proc.setPlayConfigDetails(2, 2, 48000.0, 512);
        proc.prepareToPlay(48000.0, 512);
        proc.setStateInformation(projectState.getData(), (int) projectState.getSize());
        pump(100);
        std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
        auto* ke = dynamic_cast<KossamEditor*>(editor.get());
        juce::DocumentWindow window("Kodde e Kossam flow test", juce::Colours::black, juce::DocumentWindow::closeButton);
        window.setUsingNativeTitleBar(true);
        window.setContentNonOwned(editor.get(), true);
        window.setVisible(true);
        pump(300);
        check(ke != nullptr && ke->getContent().currentTab() == Content::Choir, "the Foule tab comes back with the project");
        check(ke != nullptr && std::abs(ke->getScale() - 0.8f) < 0.01f, "and the window size too");
        window.setVisible(false);
        window.clearContentComponent();
        editor.reset();
    }

    // put the developer's own default back
    if (keepDefault.isNotEmpty()) { defFile.getParentDirectory().createDirectory(); defFile.replaceWithText(keepDefault); }
    else defFile.deleteFile();

    std::printf(failures == 0 ? "FLOW TEST PASSED\n" : "FLOW TEST FAILED (%d)\n", failures);
    return failures == 0 ? 0 : 1;
}
