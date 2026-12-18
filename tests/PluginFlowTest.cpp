// Diagnostic Musique Deesser — interface test (developer / CI tool, not shipped).
//
// Opens the real window like a DAW, turns the knobs and the switches like a person, plays a voice with
// hisses to see the curve and the reduction move, resizes the window and checks that the size comes
// back with the project.
//
//   deesser_flowtest [snapshot-folder]
#include "../src/plugin/PluginEditor.h"
#include <cstdio>
#include <cstdlib>
#if JUCE_LINUX
 #include <dlfcn.h>
#endif

using namespace dui;

#if JUCE_LINUX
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
        if (std::getenv("GITHUB_ACTIONS") != nullptr) std::printf("::error title=Interface test::%s\n", what.toRawUTF8());
    }
    std::fflush(stdout);
}
template <typename T>
static void collect(juce::Component& c, std::vector<T*>& out) {
    for (auto* ch : c.getChildren()) { if (auto* t = dynamic_cast<T*>(ch)) out.push_back(t); collect(*ch, out); }
}
static void pump(int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil(ms); }
static float param(DeesserProcessor& p, const char* id) { return p.apvts.getRawParameterValue(id)->load(); }

// a voice: a sung "a" with a "s" every 400 ms
static void render(DeesserProcessor& p, int blocks) {
    juce::AudioBuffer<float> buf(2, 512);
    juce::MidiBuffer midi;
    static double ph = 0;
    static long n = 0;
    static juce::Random rnd(5);
    for (int b = 0; b < blocks; ++b) {
        for (int i = 0; i < 512; ++i) {
            const double t = (double) n++ / 48000.0;
            float v;
            if (std::fmod(t, 0.4) > 0.3) v = 0.25f * (rnd.nextFloat() * 2.0f - 1.0f);
            else {
                ph += 2 * juce::MathConstants<double>::pi * 220.0 / 48000.0;
                v = 0.3f * (float) (std::sin(ph) + 0.5 * std::sin(2 * ph) + 0.25 * std::sin(3 * ph) + 0.1 * std::sin(5 * ph));
            }
            buf.setSample(0, i, v); buf.setSample(1, i, v);
        }
        p.processBlock(buf, midi);
    }
}

static void snapshot(juce::Component& c, const juce::String& folder, const juce::String& name) {
    if (folder.isEmpty()) return;
    juce::Desktop::getInstance().getMainMouseSource().setScreenPosition({ 1590.0f, 990.0f });
    pump(200);
    std::vector<juce::TooltipWindow*> tips;
    collect(c, tips);
    for (auto* t : tips) t->setVisible(false);
    const float scale = juce::jlimit(0.5f, 4.0f, (float) juce::SystemStats::getEnvironmentVariable("DEESSER_SNAPSHOT_SCALE", "2").getDoubleValue());
    auto img = c.createComponentSnapshot(c.getLocalBounds(), true, scale);
    juce::File f = juce::File(folder).getChildFile(name);
    f.deleteFile();
    juce::FileOutputStream os(f);
    juce::PNGImageFormat png;
    check(os.openedOk() && png.writeImageToStream(img, os), "snapshot " + name);
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    juce::ScopedJuceInitialiser_GUI gui;
#if JUCE_LINUX
    installTolerantXErrorHandler();
#endif
    juce::String folder = argc > 1 ? juce::String(argv[1]) : juce::String();
    if (folder.isNotEmpty()) juce::File(folder).createDirectory();
    const auto defFile = DeesserProcessor::defaultLayoutFile();
    const juce::String keepDefault = defFile.existsAsFile() ? defFile.loadFileAsString() : juce::String();
    defFile.deleteFile();

    std::printf("[interface]\n");
    juce::MemoryBlock projectState;
    {
        DeesserProcessor proc;
        proc.setPlayConfigDetails(2, 2, 48000.0, 512);
        proc.prepareToPlay(48000.0, 512);
        std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
        auto* de = dynamic_cast<DeesserEditor*>(editor.get());
        check(de != nullptr, "the editor is the Deesser's own window");
        if (de == nullptr) return 1;
        auto& content = de->getContent();
        juce::DocumentWindow window("Deesser flow test", juce::Colours::black, juce::DocumentWindow::closeButton);
        window.setUsingNativeTitleBar(true);
        window.setContentNonOwned(editor.get(), true);
        window.setVisible(true);
        pump(200);
        check(content.getWidth() == Content::W && content.getHeight() == Content::H, "a small window: 470 x 262 (x 1.2 on screen)");
        check(std::abs(de->getScale() - 1.2f) < 0.01f || editor->getWidth() < 600, "it opens a little larger than its drawing (" + editor->getBounds().toString() + ")");

        // three small knobs, two switches, Écoute
        std::vector<Knob*> knobs;
        collect(content, knobs);
        check(knobs.size() == 3, "three knobs (" + juce::String((int) knobs.size()) + ")");
        check(param(proc, ids::deess) > 0.5f && param(proc, ids::redeess) > 0.5f, "DEESSER and REDEESSER on by default");
        check(std::abs(param(proc, ids::amount) - 0.5f) < 0.01f && std::abs(param(proc, ids::soft) - 0.4f) < 0.01f && param(proc, ids::clarity) < 0.01f,
              "Sifflantes 50 %, Douceur 40 %, Clarté 0 %");
        // nothing overlaps, everything inside
        {
            std::vector<juce::Component*> items;
            for (auto* c : content.getChildren()) if (c->isVisible()) items.push_back(c);
            bool ok = true; juce::String d;
            for (size_t i = 0; i < items.size(); ++i) {
                if (!content.getLocalBounds().contains(items[i]->getBounds())) { ok = false; d << " out:" << items[i]->getBounds().toString(); }
                for (size_t j = i + 1; j < items.size(); ++j)
                    if (items[i]->getBounds().intersects(items[j]->getBounds())) { ok = false; d << " " << items[i]->getBounds().toString() << "/" << items[j]->getBounds().toString(); }
            }
            check(ok, "everything inside the window, nothing overlaps" + d);
        }
        // play: the hiss light and the reduction move
        float maxGr = 0, maxHiss = 0;
        for (int k = 0; k < 60; ++k) { render(proc, 2); pump(15); maxGr = std::max(maxGr, proc.engine.maxGr.load()); maxHiss = std::max(maxHiss, proc.engine.hissNow.load()); }
        check(maxHiss > 0.5f && maxGr > 2.0f, "the hisses are seen and taken down (" + juce::String(maxGr, 1) + " dB)");
        // the knobs move their parameters
        content.amount.slider.setValue(0.8, juce::sendNotificationSync);
        content.clarity.slider.setValue(0.5, juce::sendNotificationSync);
        pump(60);
        check(std::abs(param(proc, ids::amount) - 0.8f) < 0.01f && std::abs(param(proc, ids::clarity) - 0.5f) < 0.01f, "Sifflantes and Clarté follow the knobs");
        content.listen.button.triggerClick(); pump(60);
        check(param(proc, ids::listen) > 0.5f, "Écoute switches on");
        render(proc, 4); pump(100);
        snapshot(content, folder, "deesser_ecoute.png");
        content.listen.button.triggerClick(); pump(60);
        check(param(proc, ids::listen) < 0.5f, "and off");
        content.redeess.button.triggerClick(); pump(60);
        check(param(proc, ids::redeess) < 0.5f, "REDEESSER can be switched off alone");
        content.redeess.button.triggerClick(); pump(60);
        for (int k = 0; k < 8; ++k) { render(proc, 2); pump(15); }
        // catch the moment of a hiss for the picture
        for (int k = 0; k < 40 && proc.engine.maxGr.load() < 3.0f; ++k) { render(proc, 1); }
        pump(40);
        snapshot(content, folder, "deesser.png");

        editor->setSize(juce::roundToInt(Content::W * 1.6f), juce::roundToInt(Content::H * 1.6f));
        pump(200);
        check(std::abs(de->getScale() - 1.6f) < 0.01f, "resizing the window scales it (" + juce::String(de->getScale(), 2) + ")");
        proc.getStateInformation(projectState);
        window.setVisible(false);
        window.clearContentComponent();
        editor.reset();
    }
    std::printf("[project reopened]\n");
    {
        DeesserProcessor proc;
        proc.setPlayConfigDetails(2, 2, 48000.0, 512);
        proc.prepareToPlay(48000.0, 512);
        proc.setStateInformation(projectState.getData(), (int) projectState.getSize());
        pump(100);
        check(std::abs(param(proc, ids::amount) - 0.8f) < 0.01f, "the settings come back with the project");
        std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
        auto* de = dynamic_cast<DeesserEditor*>(editor.get());
        juce::DocumentWindow window("Deesser flow test", juce::Colours::black, juce::DocumentWindow::closeButton);
        window.setUsingNativeTitleBar(true);
        window.setContentNonOwned(editor.get(), true);
        window.setVisible(true);
        pump(300);
        check(de != nullptr && std::abs(de->getScale() - 1.6f) < 0.01f, "and the window size too");
        window.setVisible(false);
        window.clearContentComponent();
        editor.reset();
    }
    if (keepDefault.isNotEmpty()) { defFile.getParentDirectory().createDirectory(); defFile.replaceWithText(keepDefault); }
    else defFile.deleteFile();
    std::printf(failures == 0 ? "FLOW TEST PASSED\n" : "FLOW TEST FAILED (%d)\n", failures);
    return failures == 0 ? 0 : 1;
}
