// KoraVox — interface flow test (developer / CI tool, not shipped).
//
// Opens the real editor in a window, like a DAW, and uses it like a person would: goes through the
// three pages (Autotune, Harmonie, Mixage) with the tabs, checks that every section fits in the
// window without overlapping, switches sections off, resizes the window, and checks that the page
// and the size come back with the project.
//
//   koravox_flowtest [snapshot-folder]     (or KORAVOX_SNAPSHOT_DIR=folder)
#include "../src/plugin/PluginEditor.h"
#include <cstdio>
#if JUCE_LINUX
 #include <dlfcn.h>
#endif

using namespace kvui;

#if JUCE_LINUX
// A console program is not a "standalone app" for JUCE, so it keeps Xlib's default error handler,
// which ends the program on harmless errors from a desktop without a window manager (CI's xvfb).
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
    if (!ok) ++failures;
}

template <typename T>
static void collect(juce::Component& c, std::vector<T*>& out) {
    for (auto* ch : c.getChildren()) {
        if (auto* t = dynamic_cast<T*>(ch)) out.push_back(t);
        collect(*ch, out);
    }
}
static Module* findModule(juce::Component& root, const juce::String& title) {
    std::vector<Module*> all;
    collect(root, all);
    for (auto* m : all) if (m->title == title) return m;
    return nullptr;
}

static void pump(int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil(ms); }

static void snapshot(juce::Component& c, const juce::String& folder, const juce::String& name) {
    if (folder.isEmpty()) return;
    // keep the pointer away so no tooltip covers the picture
    juce::Desktop::getInstance().getMainMouseSource().setScreenPosition({ 1590.0f, 990.0f });
    pump(250);
    std::vector<juce::TooltipWindow*> tips;
    collect(c, tips);
    for (auto* t : tips) t->setVisible(false);
    const float scale = juce::jlimit(0.5f, 3.0f, (float) juce::SystemStats::getEnvironmentVariable("KORAVOX_SNAPSHOT_SCALE", "1").getDoubleValue());
    auto img = c.createComponentSnapshot(c.getLocalBounds(), true, scale);
    juce::File f = juce::File(folder).getChildFile(name);
    f.deleteFile();
    juce::FileOutputStream os(f);
    juce::PNGImageFormat png;
    check(os.openedOk() && png.writeImageToStream(img, os), "snapshot " + name);
}

static void render(KoraVoxProcessor& p, int blocks) {
    juce::AudioBuffer<float> buf(2, 512);
    juce::MidiBuffer midi;
    static double ph = 0;
    for (int b = 0; b < blocks; ++b) {
        for (int i = 0; i < 512; ++i) {
            // a bright, slightly harsh tone so the meters and the Lissage display move
            const float v = 0.25f * (float) (std::sin(ph) + 0.3 * std::sin(3 * ph) + 0.2 * std::sin(7.1 * ph));
            // a singer slightly off pitch, with vibrato, moving between two notes
            static long n = 0;
            const double t = (double) n++ / 48000.0;
            const double semis = 0.3 + 0.45 * std::sin(2 * juce::MathConstants<double>::pi * 5.5 * t) / 2.0
                                 + (std::fmod(t, 2.4) < 1.2 ? 0.0 : 2.0);
            ph += 2 * juce::MathConstants<double>::pi * 220.0 * std::pow(2.0, semis / 12.0) / 48000.0;
            buf.setSample(0, i, v); buf.setSample(1, i, v);
        }
        p.processBlock(buf, midi);
    }
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    juce::ScopedJuceInitialiser_GUI gui;
#if JUCE_LINUX
    installTolerantXErrorHandler();
#endif
    juce::String folder = argc > 1 ? juce::String(argv[1]) : juce::SystemStats::getEnvironmentVariable("KORAVOX_SNAPSHOT_DIR", {});
    if (folder.isNotEmpty()) juce::File(folder).createDirectory();

    // start from the factory state (the default file may hold a developer's own page and size)
    const auto defFile = KoraVoxProcessor::defaultLayoutFile();
    const juce::String keepDefault = defFile.existsAsFile() ? defFile.loadFileAsString() : juce::String();
    defFile.deleteFile();

    const char* pageNames[] = { "autotune", "harmonie", "mixage" };
    std::printf("[interface]\n");
    juce::MemoryBlock projectState;
    {
        KoraVoxProcessor proc;
        proc.setPlayConfigDetails(2, 2, 48000.0, 512);
        proc.prepareToPlay(48000.0, 512);
        // voices and the smoothing on, so every display has something to show
        auto set = [&](const char* id, float v) { if (auto* p = proc.apvts.getParameter(id)) p->setValueNotifyingHost(p->convertTo0to1(v)); };
        set(ids::voice(0, "on").toRawUTF8(), 1); set(ids::voice(1, "on").toRawUTF8(), 1);
        set(ids::smoothAmt, 0.8f); set(ids::leveler, 0.5f); set(ids::velvet, 0.4f);
        set(ids::compOn, 1);
        set(ids::correction, 0.85f); set(ids::retune, 20);
        render(proc, 40);

        std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
        auto* kv = dynamic_cast<KoraVoxEditor*>(editor.get());
        check(kv != nullptr, "the editor is KoraVox's own interface");
        if (kv == nullptr) return 1;
        auto& content = kv->getContent();
        juce::DocumentWindow window("KoraVox flow test", juce::Colours::black, juce::DocumentWindow::closeButton);
        window.setUsingNativeTitleBar(true);
        window.setContentNonOwned(editor.get(), true);
        window.setVisible(true);
        for (int k = 0; k < 90; ++k) { render(proc, 3); pump(33); }      // the pitch trail fills (about 3 s)

        // ---- size: about Auto-Tune 8's, fixed proportions
        check(content.getWidth() == Content::W && content.getHeight() == Content::H, "the interface is drawn at 1000 x 640");
        // full size, or smaller when the screen is small (the CI machines have small virtual screens)
        float expected = 1.0f;
        if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            expected = juce::jlimit(0.5f, 1.0f, juce::jmin(1.0f, (float) d->userArea.getWidth() * 0.95f / (float) Content::W,
                                                           (float) (d->userArea.getHeight() - 60) * 0.95f / (float) Content::H));
        check(std::abs(kv->getScale() - expected) < 0.01f, "it opens at full size, 1000 x 640, if the screen allows (" + editor->getBounds().toString() + ")");
        check(editor->getWidth() == juce::roundToInt(Content::W * kv->getScale()), "the window follows the scale");

        // ---- three pages
        std::vector<Module*> mods;
        collect(content, mods);
        check(mods.size() == (size_t) Content::NumModules, "11 sections (" + juce::String((int) mods.size()) + ")");
        check(content.currentPage() == Content::AutotunePage, "the Autotune page is shown first");
        for (int p = 0; p < Content::NumPages; ++p) {
            content.pageButton(p).triggerClick();
            pump(150);
            render(proc, 6);
            pump(150);
            check(content.currentPage() == p, juce::String("the tab opens the ") + pageNames[p] + " page");
            check(content.pageButton(p).getToggleState(), "its tab is lit");
            const auto area = juce::Rectangle<int>(0, Content::pageY, Content::W, Content::H - Content::pageY - Content::footerH);
            bool inside = true, overlap = false, othersHidden = true;
            int shown = 0;
            for (auto* m : mods) {
                if (Content::pageOf(m->id) != p) { othersHidden = othersHidden && !m->isVisible(); continue; }
                ++shown;
                inside = inside && m->isVisible() && area.contains(m->getBounds());
                for (auto* o : mods)
                    if (o != m && Content::pageOf(o->id) == p && o->getBounds().intersects(m->getBounds())) overlap = true;
                // every control of the section is inside it and big enough to use
                std::vector<juce::Slider*> sliders;
                collect(*m, sliders);
                for (auto* s : sliders) {
                    const auto b = m->getLocalArea(s->getParentComponent(), s->getBounds());
                    if (!m->getLocalBounds().contains(b) || b.getWidth() < 40 || b.getHeight() < 40) {
                        inside = false;
                        std::printf("        control outside or too small in %s: %s\n", m->title.toRawUTF8(), b.toString().toRawUTF8());
                    }
                }
            }
            check(shown >= 3 && inside, juce::String(shown) + " sections, every one and its knobs inside the page");
            check(!overlap, "sections never overlap");
            check(othersHidden, "the other pages' sections are hidden");
            snapshot(*editor, folder, juce::String("koravox_") + pageNames[p] + ".png");
        }

        // ---- the voices: touching a control of a switched-off voice switches it on (and the choir)
        {
            content.pageButton(Content::HarmonyPage).triggerClick();
            pump(100);
            std::vector<VoiceStrip*> strips;
            collect(content, strips);
            check(strips.size() == 6, "six voice cards");
            auto isOn = [&](const juce::String& id) { return proc.apvts.getRawParameterValue(id)->load() > 0.5f; };
            set(ids::harmOn, 0);
            pump(100);
            check(!content.module(Content::Voices)->isPowered(), "with the choir switched off, the voices are shown dimmed");
            if (strips.size() == 6 && !isOn(ids::voice(4, "on"))) {
                std::vector<juce::Slider*> ks;
                collect(*strips[4], ks);
                check(!ks.empty() && ks[0]->onDragStart != nullptr, "voice 5 knobs react to a touch");
                if (!ks.empty() && ks[0]->onDragStart) ks[0]->onDragStart();
                pump(150);
                check(isOn(ids::voice(4, "on")), "touching a knob of a switched-off voice switches it on");
                check(isOn(ids::harmOn), "and switches the choir on");
                check(content.module(Content::Voices)->isPowered(), "the voices are lit again");
                snapshot(*editor, folder, "koravox_voix.png");
                set(ids::voice(4, "on").toRawUTF8(), 0);
            }
        }

        // ---- a switched-off section is dimmed
        content.pageButton(Content::MixPage).triggerClick();
        auto set2 = [&](const char* id, float v) { if (auto* p = proc.apvts.getParameter(id)) p->setValueNotifyingHost(p->convertTo0to1(v)); };
        set2(ids::eqOn, 0);
        pump(200);
        check(!content.module(Content::Eq)->isPowered(), "a switched-off section is shown dimmed");
        set2(ids::eqOn, 1);
        pump(200);
        check(content.module(Content::Eq)->isPowered(), "and lit again when switched on");

        // ---- every parameter has a control somewhere
        std::vector<juce::Slider*> sliders;
        std::vector<juce::ComboBox*> boxes;
        std::vector<juce::Button*> buttons;
        collect(content, sliders); collect(content, boxes); collect(content, buttons);
        check(sliders.size() >= 60, juce::String((int) sliders.size()) + " knobs");

        // ---- the window can be made smaller or larger, and keeps its shape
        editor->setSize(juce::roundToInt(Content::W * 0.8f), juce::roundToInt(Content::H * 0.8f));
        pump(200);
        check(std::abs(kv->getScale() - 0.8f) < 0.01f, "the window can be made smaller");
        check(content.getTransform().getScaleFactor() > 0.79f && content.getTransform().getScaleFactor() < 0.81f, "the interface scales with it");

        // ---- page and size are saved with the project
        content.pageButton(Content::HarmonyPage).triggerClick();
        pump(200);
        proc.getStateInformation(projectState);
        check(proc.uiLayout.contains("page=1") && proc.uiLayout.contains("scale=0.8"), "page and size are part of the project (" + proc.uiLayout + ")");
        window.setVisible(false);
        window.clearContentComponent();
        editor.reset();
        pump(700);     // the default file is written half a second after a change
        check(defFile.loadFileAsString().contains("page=1"), "and remembered for the next KoraVox opened");
    }
    {
        // a new instance restores the project: same page, same size
        KoraVoxProcessor proc;
        proc.setPlayConfigDetails(2, 2, 48000.0, 512);
        proc.prepareToPlay(48000.0, 512);
        defFile.replaceWithText("page=2;scale=1.00");                     // the project must win over the default
        proc.setStateInformation(projectState.getData(), (int) projectState.getSize());
        pump(100);
        std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
        auto* kv = dynamic_cast<KoraVoxEditor*>(editor.get());
        juce::DocumentWindow window("KoraVox flow test (restored)", juce::Colours::black, juce::DocumentWindow::closeButton);
        window.setUsingNativeTitleBar(true);
        window.setContentNonOwned(editor.get(), true);
        window.setVisible(true);
        pump(400);
        check(kv != nullptr && kv->getContent().currentPage() == Content::HarmonyPage, "the project reopens on the Harmonie page");
        check(kv != nullptr && std::abs(kv->getScale() - 0.8f) < 0.01f, "with the same window size (" + juce::String(kv != nullptr ? kv->getScale() : 0.0f, 2) + ", " + editor->getBounds().toString() + ")");

        // an old KoraVox 1.x project (modules arrangement) opens without trouble on the first page
        proc.uiLayout = "order=0,1,2,3,4,5,6,7,8,9;hidden=0000000011;float=;scale=0.85";
        proc.uiLayoutSerial++;
        pump(300);
        check(kv != nullptr && kv->getContent().currentPage() == Content::AutotunePage, "an older project's layout is accepted");
        window.setVisible(false);
        window.clearContentComponent();
        editor.reset();
        pump(100);
    }

    // leave the developer's own default as it was
    if (keepDefault.isNotEmpty()) defFile.replaceWithText(keepDefault); else defFile.deleteFile();

    std::printf(failures == 0 ? "FLOW TEST PASSED\n" : "FLOW TEST FAILED (%d)\n", failures);
    return failures == 0 ? 0 : 1;
}
