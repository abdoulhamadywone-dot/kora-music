// LAABAL — loads the built VST3 like a DAW: scan, instantiate, mono and stereo layouts,
// zero latency, transparency with every band off, a band measured through the host's parameters,
// state saved and restored, editor shown.
// Usage: eq_hosttest <path to .vst3 file or bundle> [--no-editor]
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#if JUCE_LINUX
 #include <dlfcn.h>
#endif

static int failures = 0;

#if JUCE_LINUX
// JUCE installs its tolerant X11 error handler only in GUI applications; on a bare virtual
// display a harmless BadAtom error would otherwise abort this console program.
static int ignoreXError(void*, void*) { return 0; }
static void installTolerantXErrorHandler() {
    if (auto* lib = dlopen("libX11.so.6", RTLD_LAZY | RTLD_GLOBAL))
        if (auto* setHandler = (void* (*)(int (*)(void*, void*))) dlsym(lib, "XSetErrorHandler"))
            setHandler(ignoreXError);
}
#endif

static void check(bool ok, const juce::String& what) {
    std::printf("  %s %s\n", ok ? "ok:  " : "FAIL:", what.toRawUTF8());
    if (! ok) {
        ++failures;
        if (std::getenv("GITHUB_ACTIONS") != nullptr) std::printf("::error title=Host test::%s\n", what.toRawUTF8());
    }
}

static juce::AudioProcessorParameter* param(juce::AudioPluginInstance& p, const juce::String& name) {
    for (auto* prm : p.getParameters()) if (prm->getName(128) == name) return prm;
    return nullptr;
}

static double runSine(juce::AudioPluginInstance& p, double hz, double sr, int block, double& inDb) {
    juce::AudioBuffer<float> buf(2, block);
    juce::MidiBuffer midi;
    double sIn = 0, sOut = 0;
    long long n = 0;
    for (int b = 0; b < 200; ++b) {
        for (int i = 0; i < block; ++i) {
            const float v = (float) (0.25 * std::sin(2.0 * juce::MathConstants<double>::pi * hz * (double) n++ / sr));
            buf.setSample(0, i, v); buf.setSample(1, i, v);
            if (b >= 100) sIn += (double) v * v;
        }
        p.processBlock(buf, midi);
        if (b >= 100) for (int i = 0; i < block; ++i) sOut += (double) buf.getSample(0, i) * buf.getSample(0, i);
    }
    inDb = 10.0 * std::log10(sIn + 1e-30);
    return 10.0 * std::log10(sOut + 1e-30);
}

int main(int argc, char** argv) {
    if (argc < 2) { std::printf("usage: eq_hosttest <plugin.vst3> [--no-editor]\n"); return 2; }
    const juce::String path = juce::String::fromUTF8(argv[1]);
    const bool withEditor = ! (argc > 2 && juce::String(argv[2]) == "--no-editor");
    juce::ScopedJuceInitialiser_GUI gui;
#if JUCE_LINUX
    installTolerantXErrorHandler();
#endif
    std::printf("[host test] %d-bit host, plugin: %s\n", (int) sizeof(void*) * 8, path.toRawUTF8());

    juce::VST3PluginFormat format;
    juce::OwnedArray<juce::PluginDescription> types;
    format.findAllTypesForFile(types, path);
    check(types.size() == 1, "scan finds exactly one plugin (found " + juce::String(types.size()) + ")");
    if (types.isEmpty()) return 1;
    const auto& desc = *types[0];
    std::printf("  plugin: %s by %s, category %s, version %s\n", desc.name.toRawUTF8(),
                desc.manufacturerName.toRawUTF8(), desc.category.toRawUTF8(), desc.version.toRawUTF8());
    check(desc.name == "Laabal", "plugin name");
    check(desc.manufacturerName == "Diagnostic Music", "vendor name");
    check(! desc.isInstrument, "registered as an effect (insert)");

    constexpr double sr = 48000.0;
    constexpr int block = 512;
    juce::String error;
    auto plugin = format.createInstanceFromDescription(desc, sr, block, error);
    check(plugin != nullptr, "instantiate" + (error.isNotEmpty() ? " (" + error + ")" : juce::String()));
    if (plugin == nullptr) return 1;

    auto layout = plugin->getBusesLayout();
    auto mono = layout;
    mono.inputBuses.getReference(0) = juce::AudioChannelSet::mono();
    mono.outputBuses.getReference(0) = juce::AudioChannelSet::mono();
    check(plugin->checkBusesLayoutSupported(mono), "accepts mono in / mono out");
    layout.inputBuses.getReference(0) = juce::AudioChannelSet::stereo();
    layout.outputBuses.getReference(0) = juce::AudioChannelSet::stereo();
    check(plugin->setBusesLayout(layout), "accepts stereo in / out");
    plugin->setRateAndBufferSizeDetails(sr, block);
    plugin->prepareToPlay(sr, block);
    check(plugin->getLatencySamples() == 0, "no latency (" + juce::String(plugin->getLatencySamples()) + " samples)");

    double inDb = 0;
    double outDb = runSine(*plugin, 1000, sr, block, inDb);
    check(std::abs(outDb - inDb) < 0.001, "every band off: level unchanged (" + juce::String(outDb - inDb, 4) + " dB)");

    auto* on = param(*plugin, "Bande 3 active");
    auto* fq = param(*plugin, juce::String::fromUTF8("Bande 3 fréquence"));
    auto* gn = param(*plugin, "Bande 3 gain");
    check(on != nullptr && fq != nullptr && gn != nullptr, "band parameters are visible to the host");
    if (on != nullptr && fq != nullptr && gn != nullptr) {
        // 1 kHz on the log range 10 Hz .. 30 kHz, +6 dB on -30 .. +30
        fq->setValueNotifyingHost((float) (std::log(1000.0 / 10.0) / std::log(3000.0)));
        gn->setValueNotifyingHost((6.0f + 30.0f) / 60.0f);
        on->setValueNotifyingHost(1.0f);
        std::printf("  band 3: %s, %s\n", fq->getCurrentValueAsText().toRawUTF8(), gn->getCurrentValueAsText().toRawUTF8());
        outDb = runSine(*plugin, 1000, sr, block, inDb);
        check(std::abs(outDb - inDb - 6.0) < 0.15, "band 3 at +6 dB measured through the host: " + juce::String(outDb - inDb, 2) + " dB");

        juce::MemoryBlock state;
        plugin->getStateInformation(state);
        std::printf("  state: %d bytes\n", (int) state.getSize());
        gn->setValueNotifyingHost(0.5f);
        plugin->setStateInformation(state.getData(), (int) state.getSize());
        check(std::abs(gn->getValue() - (36.0f / 60.0f)) < 0.001f, "state restored (gain back to +6 dB)");
    }


    if (withEditor) {
        check(plugin->hasEditor(), "has an editor");
        std::unique_ptr<juce::AudioProcessorEditor> editor(plugin->createEditorIfNeeded());
        check(editor != nullptr, "editor opens");
        if (editor != nullptr) {
            std::printf("  editor size: %d x %d\n", editor->getWidth(), editor->getHeight());
            check(editor->getWidth() >= 500 && editor->getHeight() >= 340, "editor has a usable size");
            juce::DocumentWindow window("Diagnostic EQ host test", juce::Colours::black, juce::DocumentWindow::closeButton);
            window.setUsingNativeTitleBar(true);
            window.setContentNonOwned(editor.get(), true);
            window.setVisible(true);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(800);
            check(editor->isShowing(), "editor is displayed");

            // optional screenshot for visual checks: EQ_SNAPSHOT=/path/to/file.png
            if (auto* snap = std::getenv("EQ_SNAPSHOT")) {
                juce::MessageManager::getInstance()->runDispatchLoopUntil(300);
                auto img = editor->createComponentSnapshot(editor->getLocalBounds(), true, 1.0f);
                juce::File f(juce::String::fromUTF8(snap));
                f.deleteFile();
                juce::FileOutputStream os(f);
                juce::PNGImageFormat png;
                check(os.openedOk() && png.writeImageToStream(img, os), "editor snapshot written");
            }
            window.setVisible(false);
            window.clearContentComponent();
            editor.reset();
        }
    }
    plugin->releaseResources();
    plugin.reset();

    // put on a track and taken off again, window open or not, while it may still be asking for updates
    {
        double slowest = 0.0;
        bool all = true;
        for (int k = 0; k < 12; ++k) {
            auto p = format.createInstanceFromDescription(desc, sr, block, error);
            if (p == nullptr) { all = false; break; }
            p->prepareToPlay(sr, block);
            juce::AudioBuffer<float> silence(2, block);
            juce::MidiBuffer noMidi;
            silence.clear();
            p->processBlock(silence, noMidi);
            std::unique_ptr<juce::AudioProcessorEditor> ed(withEditor && k % 3 != 2 ? p->createEditorIfNeeded() : nullptr);
            if (ed != nullptr) {
                ed->addToDesktop(juce::ComponentPeer::windowHasTitleBar);
                ed->setVisible(true);
                juce::MessageManager::getInstance()->runDispatchLoopUntil(k % 2 == 0 ? 60 : 300);
            }
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            ed.reset();
            p->releaseResources();
            p.reset();
            slowest = juce::jmax(slowest, juce::Time::getMillisecondCounterHiRes() - t0);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
        }
        check(all && slowest < 1500.0, "put on and taken off 12 times, never waits (slowest " + juce::String(slowest, 0) + " ms)");
    }
    std::printf(failures == 0 ? "HOST TEST PASSED\n" : "HOST TEST FAILED (%d)\n", failures);
    return failures == 0 ? 0 : 1;
}
