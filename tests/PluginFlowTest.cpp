// KoraVox — interface flow test (developer / CI tool, not shipped).
//
// Opens the real editor in a window, like a DAW, and uses it like a person would: drags a module
// onto another one to swap them, drags a voice card, detaches a module, hides modules from the
// "Modules" bar, switches sections off, then checks that the window follows the visible modules
// and that the whole arrangement comes back with the project.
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

// a press - move - release with the left button on `target`, from `from` to `to` given in the
// coordinates of `ref` (which does not move). Like a real mouse, the pointer stays put on screen
// while the dragged component moves under it.
static void drag(juce::Component& target, juce::Component& ref, juce::Point<float> from, juce::Point<float> to) {
    auto src = juce::Desktop::getInstance().getMainMouseSource();
    const auto t0 = juce::Time::getCurrentTime();
    auto ev = [&](juce::Point<float> refPos, bool dragged, juce::ModifierKeys mods) {
        const auto local = target.getLocalPoint(&ref, refPos);
        const auto downLocal = target.getLocalPoint(&ref, from);
        return juce::MouseEvent(src, local, mods, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &target, &target, juce::Time::getCurrentTime(),
                                downLocal, t0, 1, dragged);
    };
    const auto down = juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier);
    target.mouseDown(ev(from, false, down));
    for (int k = 1; k <= 10; ++k) target.mouseDrag(ev(from + (to - from) * ((float) k / 10.0f), true, down));
    target.mouseUp(ev(to, true, juce::ModifierKeys()));
}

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
            ph += 2 * juce::MathConstants<double>::pi * 220.0 / 48000.0;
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

    // start from the factory arrangement (the default file may hold a developer's own)
    const auto defFile = KoraVoxProcessor::defaultLayoutFile();
    const juce::String keepDefault = defFile.existsAsFile() ? defFile.loadFileAsString() : juce::String();
    defFile.deleteFile();

    std::printf("[interface]\n");
    juce::MemoryBlock projectState;
    {
        KoraVoxProcessor proc;
        proc.setPlayConfigDetails(2, 2, 48000.0, 512);
        proc.prepareToPlay(48000.0, 512);
        // a voice and the smoothing on, so every display has something to show
        auto set = [&](const char* id, float v) { if (auto* p = proc.apvts.getParameter(id)) p->setValueNotifyingHost(p->convertTo0to1(v)); };
        set(ids::voice(0, "on").toRawUTF8(), 1); set(ids::voice(1, "on").toRawUTF8(), 1);
        set(ids::smoothAmt, 0.8f); set(ids::leveler, 0.5f); set(ids::velvet, 0.4f);
        set(ids::compOn, 1);
        render(proc, 40);

        std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
        juce::DocumentWindow window("KoraVox flow test", juce::Colours::black, juce::DocumentWindow::closeButton);
        window.setUsingNativeTitleBar(true);
        window.setContentNonOwned(editor.get(), true);
        window.setVisible(true);
        render(proc, 20);
        pump(700);

        std::vector<Content*> cs;
        collect(*editor, cs);
        check(cs.size() == 1, "the editor holds the interface");
        if (cs.empty()) return 1;
        auto& content = *cs.front();
        const int fullW = editor->getWidth(), fullH = editor->getHeight();
        std::printf("  window %d x %d, interface %d x %d\n", fullW, fullH, content.getWidth(), content.getHeight());
        check(fullW >= 700 && fullH >= 500, "the window has a usable size");

        std::vector<Module*> mods;
        collect(content, mods);
        int visible = 0;
        for (auto* m : mods) visible += m->isVisible() ? 1 : 0;
        check(mods.size() == 10 && visible == 10, "all 10 modules are shown (" + juce::String(visible) + ")");
        bool inside = true, overlap = false;
        for (auto* a : mods) {
            inside = inside && content.getLocalBounds().contains(a->getBounds());
            for (auto* b : mods) if (a != b && a->getBounds().intersects(b->getBounds())) overlap = true;
        }
        check(inside, "every module is inside the window");
        check(!overlap, "docked modules never overlap");
        auto* smooth = findModule(content, juce::String::fromUTF8("Lissage de la voix"));
        check(smooth != nullptr && smooth->isVisible(), "the new \"Lissage de la voix\" module is there");
        snapshot(*editor, folder, "koravox_full.png");

        // ---- drag "Doublage" by its title onto "Tonalité & harmonie": they swap places
        auto* dbl = findModule(content, juce::String::fromUTF8("Doublage stéréo"));
        auto* music = findModule(content, juce::String::fromUTF8("Tonalité & harmonie"));
        check(dbl != nullptr && music != nullptr, "modules found by title");
        if (dbl && music) {
            const auto musicPos = music->getPosition(), dblPos = dbl->getPosition();
            drag(*dbl, content, (dblPos + juce::Point<int>(60, 18)).toFloat(), music->getBounds().getCentre().toFloat());
            pump(500);
            check(dbl->getPosition() == musicPos, "dragged module takes the place of the one it was dropped on");
            check(music->getY() == dblPos.y && music->getX() > dbl->getX(), "and that one moves to the dragged module's place");
        }

        // ---- drag voice card 1 onto voice card 4
        std::vector<VoiceStrip*> strips;
        collect(content, strips);
        check(strips.size() == 6, "six voice cards");
        if (strips.size() == 6) {
            auto* v1 = strips[0]; auto* v4 = strips[3];
            const auto p1 = v1->getPosition(), p4 = v4->getPosition();
            auto& vm = *v1->getParentComponent();
            drag(*v1, vm, (p1 + juce::Point<int>(40, 12)).toFloat(), v4->getBounds().getCentre().toFloat());
            pump(400);
            check(v1->getPosition() == p4 && v4->getPosition() == p1, "voice cards swap when one is dropped on another");
        }

        // ---- power switch: the section is cut and the module dims
        if (auto* p = proc.apvts.getParameter(ids::dblOn)) p->setValueNotifyingHost(0.0f);
        pump(200);
        bool dimmed = false;
        if (dbl) for (auto* c : dbl->getChildren()) if (dynamic_cast<Knob*>(c) && c->getAlpha() < 0.6f) dimmed = true;
        check(dimmed, "a switched-off section is shown dimmed");
        if (auto* p = proc.apvts.getParameter(ids::dblOn)) p->setValueNotifyingHost(1.0f);

        // ---- detach "Lissage de la voix": it floats above the interface, inside the window
        if (smooth) {
            smooth->onDetach(*smooth);
            pump(500);
            check(smooth->isFloating(), "a detached module floats");
            check(content.getLocalBounds().contains(smooth->getBounds()), "a floating module stays inside the window");
            const auto before = smooth->getPosition();
            const auto grab = (before + juce::Point<int>(80, 18)).toFloat();
            drag(*smooth, content, grab, grab + juce::Point<float>(120.0f, -60.0f));
            pump(300);
            std::printf("  floating module moved from %s to %s\n", before.toString().toRawUTF8(), smooth->getPosition().toString().toRawUTF8());
            check(smooth->getPosition() == before + juce::Point<int>(120, -60), "a floating module can be moved anywhere in the window");
            snapshot(*editor, folder, "koravox_floating.png");
            smooth->onDetach(*smooth);           // dock it again
            pump(500);
            check(!smooth->isFloating(), "a floating module can be docked again");
        }

        // ---- keep only two modules with the "Modules" bar: the window shrinks
        std::vector<ModuleChip*> chips;
        collect(content, chips);
        check(chips.size() == 10, "one chip per module in the Modules bar");
        for (auto* c : chips)
            if (c->getName() != "Lissage" && c->getName() != "EQ") c->onClick();
        pump(500);
        visible = 0;
        for (auto* m : mods) visible += m->isVisible() ? 1 : 0;
        check(visible == 2, "hidden modules disappear (" + juce::String(visible) + " left)");
        std::printf("  compact window %d x %d\n", editor->getWidth(), editor->getHeight());
        check(editor->getHeight() < fullH * 6 / 10, "the window shrinks to the modules in use");
        check(editor->getWidth() <= fullW, "and is never wider than before");
        snapshot(*editor, folder, "koravox_compact.png");

        // ---- the arrangement is saved with the project
        proc.getStateInformation(projectState);
        check(proc.uiLayout.contains("hidden="), "the arrangement is part of the project state");
        window.setVisible(false);
        window.clearContentComponent();
        editor.reset();
        pump(200);
    }
    {
        // a new instance restores the project: same modules, same order
        KoraVoxProcessor proc;
        proc.setPlayConfigDetails(2, 2, 48000.0, 512);
        proc.prepareToPlay(48000.0, 512);
        proc.setStateInformation(projectState.getData(), (int) projectState.getSize());
        pump(100);
        std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
        juce::DocumentWindow window("KoraVox flow test (restored)", juce::Colours::black, juce::DocumentWindow::closeButton);
        window.setUsingNativeTitleBar(true);
        window.setContentNonOwned(editor.get(), true);
        window.setVisible(true);
        pump(500);
        std::vector<Module*> mods;
        collect(*editor, mods);
        int visible = 0;
        for (auto* m : mods) visible += m->isVisible() ? 1 : 0;
        check(visible == 2, "the project reopens with the same modules shown");

        // "Disposition d'origine" brings every module back
        std::vector<juce::TextButton*> buttons;
        collect(*editor, buttons);
        for (auto* b : buttons)
            if (b->getButtonText() == juce::String::fromUTF8("Disposition d'origine")) b->onClick();
        pump(500);
        visible = 0;
        for (auto* m : mods) visible += m->isVisible() ? 1 : 0;
        check(visible == 10, "\"Disposition d'origine\" shows every module again");
        window.setVisible(false);
        window.clearContentComponent();
        editor.reset();
        pump(100);
    }

    // leave the developer's own default arrangement as it was
    if (keepDefault.isNotEmpty()) defFile.replaceWithText(keepDefault); else defFile.deleteFile();

    std::printf(failures == 0 ? "FLOW TEST PASSED\n" : "FLOW TEST FAILED (%d)\n", failures);
    return failures == 0 ? 0 : 1;
}
