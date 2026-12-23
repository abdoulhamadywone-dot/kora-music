// Koddé e Kossam — host smoke test
//
// Loads the built VST3 file the way a DAW does and exercises it: scan, instantiate, process
// audio, save/restore state and open/close the editor. Built for both 32-bit and 64-bit
// Windows in CI, so the 32-bit plugin (used by 32-bit hosts such as Cubase 5) is loaded by a
// real 32-bit host before every release. pluginval only exists as a 64-bit program.
//
// Usage: kossam_hosttest <path to .vst3 file or bundle> [--no-editor]
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#if JUCE_LINUX
 #include <dlfcn.h>
#endif

static int failures = 0;

#if JUCE_LINUX
// JUCE installs its tolerant X11 error handler only in GUI applications. This is a console
// program, and on a bare virtual display (Xvfb, no window manager) a harmless BadAtom error
// would make Xlib's default handler abort the process. Install a tolerant handler instead.
static int ignoreXError(void*, void*) { return 0; }
static void installTolerantXErrorHandler() {
    if (auto* lib = dlopen("libX11.so.6", RTLD_LAZY | RTLD_GLOBAL))
        if (auto* setHandler = (void* (*)(int (*)(void*, void*))) dlsym(lib, "XSetErrorHandler"))
            setHandler(ignoreXError);
}
#endif

static void check(bool ok, const juce::String& what) {
    std::printf("  %s %s\n", ok ? "ok:  " : "FAIL:", what.toRawUTF8());
    if (!ok) {
        ++failures;
        if (std::getenv("GITHUB_ACTIONS") != nullptr)
            std::printf("::error title=Host test::%s\n", what.toRawUTF8());
    }
    std::fflush(stdout);
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: kossam_hosttest <plugin.vst3> [--no-editor]\n");
        return 2;
    }
    const juce::String path = juce::String::fromUTF8(argv[1]);
    const bool withEditor = !(argc > 2 && juce::String(argv[2]) == "--no-editor");

    juce::ScopedJuceInitialiser_GUI juceInit;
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
    check(desc.name == "Kodde e Kossam", "plugin name");
    check(desc.manufacturerName == "Diagnostic Music", "vendor name");
    check(!desc.isInstrument, "registered as an effect (insert), not an instrument");

    constexpr double sr = 48000.0;
    constexpr int block = 512;
    juce::String error;
    auto plugin = format.createInstanceFromDescription(desc, sr, block, error);
    check(plugin != nullptr, "instantiate" + (error.isNotEmpty() ? " (" + error + ")" : juce::String()));
    if (plugin == nullptr) return 1;

    // stereo in / stereo out, as an insert on a stereo audio track
    auto layout = plugin->getBusesLayout();
    if (!layout.inputBuses.isEmpty()) layout.inputBuses.getReference(0) = juce::AudioChannelSet::stereo();
    if (!layout.outputBuses.isEmpty()) layout.outputBuses.getReference(0) = juce::AudioChannelSet::stereo();
    check(plugin->setBusesLayout(layout), "accepts stereo in / stereo out");
    auto monoLayout = layout;
    if (!monoLayout.inputBuses.isEmpty()) monoLayout.inputBuses.getReference(0) = juce::AudioChannelSet::mono();
    check(plugin->checkBusesLayoutSupported(monoLayout), "accepts mono in / stereo out");

    plugin->setRateAndBufferSizeDetails(sr, block);
    plugin->prepareToPlay(sr, block);
    std::printf("  latency: %d samples, %d programs\n", plugin->getLatencySamples(), plugin->getNumPrograms());
    check(plugin->getLatencySamples() > 0 && plugin->getLatencySamples() < (int) sr, "reports a sane latency");

    // every factory preset must load and sound (talkbox, crowd, robot...): 1 s each
    check(plugin->getNumPrograms() >= 20, "factory presets are listed as programs (" + juce::String(plugin->getNumPrograms()) + ")");

    const int numCh = juce::jmax(plugin->getTotalNumInputChannels(), plugin->getTotalNumOutputChannels());
    juce::AudioBuffer<float> buffer(numCh, block);
    juce::MidiBuffer midi;
    double phase = 0.0;
    bool finite = true;
    float peak = 0.0f;
    const int perProgram = (int) (1.0 * sr / block);
    const int blocks = perProgram * juce::jmax(1, plugin->getNumPrograms());
    int badProgram = -1;
    for (int b = 0; b < blocks; ++b) {
        midi.clear();
        if (b % perProgram == 0) {
            plugin->setCurrentProgram(b / perProgram);
            // a MIDI chord for the talkbox presets that play from the keyboard
            for (int n : { 48, 52, 55 }) midi.addEvent(juce::MidiMessage::noteOn(1, n, (juce::uint8) 100), 0);
        }
        for (int i = 0; i < block; ++i) {
            // a "sung" A3 with vibrato and harmonics
            const double f = 220.0 * std::pow(2.0, 0.3 / 12.0 * std::sin(2.0 * juce::MathConstants<double>::pi * 5.5 * b * block / sr));
            phase += 2.0 * juce::MathConstants<double>::pi * f / sr;
            const float s = (float) (0.25 * std::sin(phase) + 0.1 * std::sin(2 * phase) + 0.05 * std::sin(3 * phase));
            for (int c = 0; c < numCh; ++c) buffer.setSample(c, i, s);
        }
        plugin->processBlock(buffer, midi);
        for (int c = 0; c < plugin->getTotalNumOutputChannels(); ++c)
            for (int i = 0; i < block; ++i) {
                const float v = buffer.getSample(c, i);
                if (!std::isfinite(v)) { finite = false; if (badProgram < 0) badProgram = b / perProgram; }
                peak = juce::jmax(peak, std::abs(v));
            }
    }
    check(finite, "output has no NaN/Inf" + (badProgram >= 0 ? " (program " + juce::String(badProgram) + ")" : juce::String()));
    check(peak > 0.01f && peak < 1.5f, "output is audible and not clipping wildly (peak " + juce::String(peak, 3) + ")");

    juce::MemoryBlock state;
    plugin->getStateInformation(state);
    check(state.getSize() > 100, "saves its state (" + juce::String((int) state.getSize()) + " bytes)");
    plugin->setCurrentProgram(0);
    plugin->setStateInformation(state.getData(), (int) state.getSize());
    juce::MemoryBlock state2;
    plugin->getStateInformation(state2);
    check(state2.getSize() > 100, "restores its state");

    if (withEditor) {
        check(plugin->hasEditor(), "has an editor");
        std::unique_ptr<juce::AudioProcessorEditor> editor(plugin->createEditorIfNeeded());
        check(editor != nullptr, "editor opens");
        if (editor != nullptr) {
            std::printf("  editor size: %d x %d\n", editor->getWidth(), editor->getHeight());
            check(editor->getWidth() >= 400 && editor->getHeight() >= 300, "editor has a usable size");
            // show it in a framed top-level window, as a DAW does
            juce::DocumentWindow window("Kodde e Kossam host test", juce::Colours::black, juce::DocumentWindow::closeButton);
            window.setUsingNativeTitleBar(true);
            window.setContentNonOwned(editor.get(), true);
            window.setVisible(true);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(1500);
            check(editor->isShowing(), "editor is displayed");
            // optional screenshot for visual checks: KOSSAM_SNAPSHOT=/path/to/file.png
            if (auto* snap = std::getenv("KOSSAM_SNAPSHOT")) {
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
            buffer.clear();
            p->processBlock(buffer, midi);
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
