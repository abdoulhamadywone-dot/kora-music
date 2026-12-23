// POTAL — interface test (developer / CI tool, not shipped).
//   compresseur_flowtest [snapshot-folder]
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
static float param(CompProcessor& p, const char* id) { return p.apvts.getRawParameterValue(id)->load(); }

// a voice: a sung "a" with a "s" every 400 ms
static void render(CompProcessor& p, int blocks) {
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
    const float scale = juce::jlimit(0.5f, 4.0f, (float) juce::SystemStats::getEnvironmentVariable("COMPR_SNAPSHOT_SCALE", "2").getDoubleValue());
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
    const auto defFile = CompProcessor::defaultLayoutFile();
    const juce::String keepDefault = defFile.existsAsFile() ? defFile.loadFileAsString() : juce::String();
    defFile.deleteFile();

    std::printf("[interface]\n");
    juce::MemoryBlock projectState;
    {
        CompProcessor proc;
        proc.setPlayConfigDetails(2, 2, 48000.0, 512);
        proc.prepareToPlay(48000.0, 512);
        std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
        auto* de = dynamic_cast<CompEditor*>(editor.get());
        check(de != nullptr, "the editor is Potal's own window");
        if (de == nullptr) return 1;
        auto& content = de->getContent();
        juce::DocumentWindow window("Compresseur flow test", juce::Colours::black, juce::DocumentWindow::closeButton);
        window.setUsingNativeTitleBar(true);
        window.setContentNonOwned(editor.get(), true);
        window.setVisible(true);
        pump(200);
        check(content.getWidth() == Content::W && content.getHeight() == Content::H, "the window: 820 x 470");
        std::vector<Knob*> knobs;
        collect(content, knobs);
        check(knobs.size() == 13, "thirteen knobs, shown according to the model");
        check(param(proc, ids::on) > 0.5f && param(proc, ids::autoGain) > 0.5f && param(proc, ids::link) > 0.5f && param(proc, ids::micOn) < 0.5f, "compressor, auto gain and stereo link on, microphone off by default");
        // nothing overlaps, everything inside
        for (int m = 0; m < 3; ++m) {
            content.models[(size_t) m].triggerClick(); pump(120);
            check(juce::roundToInt(param(proc, ids::model)) == m && content.models[(size_t) m].getToggleState(), "model " + content.models[(size_t) m].getButtonText());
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
        proc.setCurrentProgram(0); pump(80);
        float gr = 0, sg = 0;
        for (int k = 0; k < 60; ++k) { render(proc, 2); pump(15); gr = std::max(gr, proc.engine.grDb.load()); sg = std::max(sg, proc.engine.soft.maxGr.load()); }
        check(gr > 2.0f && sg > 1.0f, "the voice is compressed (" + juce::String(gr, 1) + " dB) and softened (" + juce::String(sg, 1) + " dB)");
        content.ratios[4].triggerClick(); pump(80);
        check(juce::roundToInt(param(proc, ids::fetRatio)) == 4 && content.ratios[4].getToggleState() && !content.ratios[0].getToggleState(), "a click on ALL selects it");
        check(proc.presetModified() && content.presetBtn.getButtonText().endsWith("*"), "the preset shows it was changed");
        content.models[0].triggerClick(); pump(80);
        content.ratios[1].triggerClick(); pump(80);
        check(param(proc, ids::limit) > 0.5f, "LAMPE: the same buttons choose the limiter");
        // CALER
        content.calBtn.triggerClick(); pump(50);
        check(content.calibrating(), "CALER listens");
        for (int k = 0; k < 700 && content.calibrating(); ++k) { render(proc, 2); pump(15); }
        check(!content.calibrating() && std::abs(param(proc, ids::cal)) > 0.05f, "and sets the level: " + content.calBtn.getButtonText());
        const float cal = param(proc, ids::cal);
        content.listen.button.triggerClick(); pump(60);
        check(param(proc, ids::listen) > 0.5f, "Ecoute switches on");
        content.listen.button.triggerClick(); pump(60);
        content.softOn.button.triggerClick(); pump(60);
        check(param(proc, ids::softOn) < 0.5f, "the softener switches off alone");
        int items = 0;
        { const auto menu = content.presetMenu(); for (juce::PopupMenu::MenuItemIterator it(menu, true); it.next();) if (it.getItem().itemID > 0 && it.getItem().itemID <= comp::kNumPresets) ++items; }
        check(items == comp::kNumPresets, juce::String(items) + " presets in the menu, by category");
        for (int i = 0; i < proc.getNumPrograms(); ++i) {
            content.presetChosen(i + 1);
            render(proc, 4); pump(20);
            const auto& q = comp::kPresets[i];
            check(proc.program == i && !proc.presetModified() && juce::roundToInt(param(proc, ids::model)) == q.model && std::abs(param(proc, ids::mix) - q.mix) < 0.01f
                  && std::abs(param(proc, ids::cal) - cal) < 0.01f, "preset " + proc.getProgramName(i));
        }
        // MICRO: the microphone used is analysed by itself
        proc.micVerdict = -1;
        content.presetChosen(13);
        for (int k = 0; k < 900 && proc.micVerdict < 0; ++k) { render(proc, 2); pump(12); }
        check(proc.micVerdict >= 0, "MICRO on: the microphone is analysed without a question: " + content.micBtn.getButtonText());
        pump(80);
        // the user's own preset
        content.presetChosen(13);
        content.input.slider.setValue(15.0, juce::sendNotificationSync);
        check(proc.saveUserPreset("Test Potal") && !proc.presetModified(), "own preset saved");
        content.presetChosen(1);
        const int own = CompProcessor::userPresets().indexOf("Test Potal");
        content.presetChosen(1000 + own); pump(60);
        check(own >= 0 && std::abs(param(proc, ids::input) - 15.0f) < 0.06f && content.presetBtn.getButtonText() == "Test Potal", "and called back");
        content.presetChosen(2000 + own);
        check(CompProcessor::userPresets().indexOf("Test Potal") < 0, "and deleted");
        struct Shot { int preset, meter; const char* file; };
        for (auto shot : { Shot { 13, 0, "potal.png" }, Shot { 4, 0, "potal-lampe.png" }, Shot { 12, 2, "potal-moderne.png" } }) {
            content.presetChosen(shot.preset); proc.meterMode = shot.meter;
            for (int k = 0; k < 40; ++k) { render(proc, 2); pump(20); }
            snapshot(content, folder, shot.file);
        }
        content.presetChosen(12);
        for (int k = 0; k < 40; ++k) { render(proc, 2); pump(20); }
        content.stopForSnapshot();
        content.amount.slider.setValue(0.8, juce::sendNotificationSync);
        pump(60);
        check(std::abs(param(proc, ids::amount) - 0.8f) < 0.01f, "Compression follows its knob");

        editor->setSize(juce::roundToInt(Content::W * 0.95f), juce::roundToInt(Content::H * 0.95f));
        pump(200);
        check(std::abs(de->getScale() - 0.95f) < 0.01f, "resizing the window scales it (" + juce::String(de->getScale(), 2) + ")");
        proc.getStateInformation(projectState);
        window.setVisible(false);
        window.clearContentComponent();
        editor.reset();
    }
    std::printf("[project reopened]\n");
    {
        CompProcessor proc;
        proc.setPlayConfigDetails(2, 2, 48000.0, 512);
        proc.prepareToPlay(48000.0, 512);
        proc.setStateInformation(projectState.getData(), (int) projectState.getSize());
        pump(100);
        check(std::abs(param(proc, ids::amount) - 0.8f) < 0.01f, "the settings come back with the project");
        std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
        auto* de = dynamic_cast<CompEditor*>(editor.get());
        juce::DocumentWindow window("Compresseur flow test", juce::Colours::black, juce::DocumentWindow::closeButton);
        window.setUsingNativeTitleBar(true);
        window.setContentNonOwned(editor.get(), true);
        window.setVisible(true);
        pump(300);
        check(de != nullptr && std::abs(de->getScale() - 0.95f) < 0.01f, "and the window size too");
        window.setVisible(false);
        window.clearContentComponent();
        editor.reset();
    }
    std::printf("[removed while the network does not answer]\n");
    {
        juce::StreamingSocket silent;                              // accepts the request and never replies
        check(silent.createListener(47831, "127.0.0.1"), "a silent server");
        double slowest = 0;
        for (int k = 0; k < 4; ++k) {
            auto proc = std::make_unique<CompProcessor>();
            proc->prepareToPlay(48000.0, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor(proc->createEditor());
            proc->updater->check(true);
            pump(250);
            const bool waiting = proc->updater->getInfo().state == Updater::State::Checking;
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            editor.reset();
            proc.reset();
            slowest = std::max(slowest, juce::Time::getMillisecondCounterHiRes() - t0);
            if (! waiting) check(false, "the request should still be waiting");
        }
        check(slowest < 1000.0, "removing the effect does not wait (" + juce::String(slowest, 0) + " ms; before: up to 15 s, then a killed thread)");
        silent.close();
        pump(300);
    }
    std::printf("[project of version 1]\n");
    {
        CompProcessor proc;
        juce::MemoryBlock mb; juce::XmlElement old("COMPRESSEUR");
        old.setAttribute("program", 5); old.setAttribute("version", "1.0.0"); old.setAttribute("uiLayout", "scale=1.40");
        auto* e = old.createNewChildElement("PARAM"); e->setAttribute("id", "comp"); e->setAttribute("value", 0.7);
        juce::AudioProcessor::copyXmlToBinary(old, mb);
        proc.setStateInformation(mb.getData(), (int) mb.getSize());
        pump(50);
        check(juce::roundToInt(param(proc, ids::model)) == comp::Moderne && std::abs(param(proc, ids::amount) - 0.7f) < 0.01f && param(proc, ids::micOn) < 0.5f, "opens in MODERNE with its settings");
    }
    if (keepDefault.isNotEmpty()) { defFile.getParentDirectory().createDirectory(); defFile.replaceWithText(keepDefault); }
    else defFile.deleteFile();
    std::printf(failures == 0 ? "FLOW TEST PASSED\n" : "FLOW TEST FAILED (%d)\n", failures);
    return failures == 0 ? 0 : 1;
}
