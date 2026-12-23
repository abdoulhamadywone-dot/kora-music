// Diagnostic Musique Denoise — host smoke test
//
// Loads the built VST3 file the way a DAW does and exercises it: scan, instantiate, stereo insert
// with the instrumental on the side-chain, latency (both modes), transparency with nothing ticked, state
// save/restore and editor display. (The diagnostic itself, driven from the plug-in window, is
// tested by PluginFlowTest: a host cannot look inside the plug-in's native window.)
// Built for both 32-bit and 64-bit Windows in CI, so the 32-bit plug-in (Cubase 5) is loaded by
// a real 32-bit host before every release.
//
// Usage: dmd_hosttest <path to .vst3 file or bundle> [--no-editor]
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "HostSession.h"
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
        if (std::getenv("GITHUB_ACTIONS") != nullptr)
            std::printf("::error title=Host test::%s\n", what.toRawUTF8());
    }
    std::fflush(stdout);
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: dmd_hosttest <plugin.vst3> [--no-editor]\n");
        return 2;
    }
    const juce::String path = juce::String::fromUTF8(argv[1]);
    const bool withEditor = ! (argc > 2 && juce::String(argv[2]) == "--no-editor");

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
    check(desc.name == "Diagnostic Musique Denoise", "plugin name");
    check(desc.manufacturerName == "Diagnostic Music", "vendor name");
    check(! desc.isInstrument, "registered as an effect (insert), not an instrument");

    constexpr double sr = 48000.0;
    constexpr int block = 512;
    juce::String error;
    auto plugin = format.createInstanceFromDescription(desc, sr, block, error);
    check(plugin != nullptr, "instantiate" + (error.isNotEmpty() ? " (" + error + ")" : juce::String()));
    if (plugin == nullptr) return 1;

    check(plugin->getBusCount(true) == 2, "has a side-chain input (input buses: " + juce::String(plugin->getBusCount(true)) + ")");
    auto layout = plugin->getBusesLayout();
    auto monoLayout = layout;
    monoLayout.inputBuses.getReference(0) = juce::AudioChannelSet::mono();
    monoLayout.outputBuses.getReference(0) = juce::AudioChannelSet::mono();
    check(plugin->checkBusesLayoutSupported(monoLayout), "accepts mono in / mono out (mono vocal track)");
    layout.inputBuses.getReference(0) = juce::AudioChannelSet::stereo();
    layout.outputBuses.getReference(0) = juce::AudioChannelSet::stereo();
    if (layout.inputBuses.size() > 1) layout.inputBuses.getReference(1) = juce::AudioChannelSet::stereo();
    check(plugin->setBusesLayout(layout), "accepts stereo in / out with the stereo side-chain enabled");

    plugin->setRateAndBufferSizeDetails(sr, block);
    plugin->prepareToPlay(sr, block);
    std::printf("  latency: %d samples\n", plugin->getLatencySamples());
    // "Direct" (default since 1.2): low latency, playback starts and stops at once in the host
    check(plugin->getLatencySamples() > 0 && plugin->getLatencySamples() < (int) (0.05 * sr),
          "Direct mode (default): latency under 50 ms, reported to the host");

    const int numIn = plugin->getTotalNumInputChannels(), numOut = plugin->getTotalNumOutputChannels();
    check(numIn == 4 && numOut == 2, "4 inputs (voice + side-chain) and 2 outputs (got " + juce::String(numIn) + " / " + juce::String(numOut) + ")");
    juce::AudioBuffer<float> buffer(juce::jmax(numIn, numOut), block);
    juce::MidiBuffer midi;
    Session session(sr);
    bool finite = true;
    // energies of input and output in the silences between phrases (output compared at the
    // same moment of the take: delayed by the latency)
    const int lat = plugin->getLatencySamples();
    std::vector<float> inHist((size_t) lat + 1, 0.0f);
    std::vector<uint8_t> singHist((size_t) lat + 1, 1);
    size_t hpos = 0;
    double gapIn = 0, gapOut = 0, phraseIn = 0, phraseOut = 0;
    auto play = [&](double seconds, bool measure) {
        gapIn = gapOut = phraseIn = phraseOut = 0;
        const int blocks = (int) (seconds * sr / block);
        for (int b = 0; b < blocks; ++b) {
            float* mic[2] = { buffer.getWritePointer(0), buffer.getWritePointer(1) };
            std::vector<float> micCopy((size_t) block);
            std::vector<uint8_t> sing((size_t) block);
            for (int i = 0; i < block; ++i) {
                float m, s;
                sing[(size_t) i] = session.singing();
                session.next(m, s);
                mic[0][i] = mic[1][i] = m;
                micCopy[(size_t) i] = m;
                for (int c = 2; c < numIn; ++c) buffer.setSample(c, i, s);
            }
            plugin->processBlock(buffer, midi);
            for (int i = 0; i < block; ++i) {
                const float o = buffer.getSample(0, i);
                if (! std::isfinite(o) || ! std::isfinite(buffer.getSample(1, i))) finite = false;
                // the input that this output sample corresponds to
                inHist[hpos] = micCopy[(size_t) i];
                singHist[hpos] = sing[(size_t) i];
                const size_t old = (hpos + 1) % inHist.size();
                hpos = old;
                if (! measure) continue;
                const float x = inHist[old];
                if (singHist[old]) { phraseIn += (double) x * x; phraseOut += (double) o * o; }
                else { gapIn += (double) x * x; gapOut += (double) o * o; }
            }
        }
    };

    // 1) nothing ticked: the plug-in is transparent
    play(3.0, true);
    check(finite, "output has no NaN/Inf");
    const double transp = 10.0 * std::log10((phraseOut + 1e-20) / (phraseIn + 1e-20));
    check(std::abs(transp) < 0.1, "nothing ticked: level unchanged (" + juce::String(transp, 2) + " dB)");

    if (withEditor) {
        check(plugin->hasEditor(), "has an editor");
        std::unique_ptr<juce::AudioProcessorEditor> editor(plugin->createEditorIfNeeded());
        check(editor != nullptr, "editor opens");
        if (editor != nullptr) {
            std::printf("  editor size: %d x %d\n", editor->getWidth(), editor->getHeight());
            check(editor->getWidth() >= 500 && editor->getHeight() >= 340, "editor has a usable size");
            juce::DocumentWindow window("Diagnostic Denoise host test", juce::Colours::black, juce::DocumentWindow::closeButton);
            window.setUsingNativeTitleBar(true);
            window.setContentNonOwned(editor.get(), true);
            window.setVisible(true);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(800);
            check(editor->isShowing(), "editor is displayed");

            // optional screenshot for visual checks: DMD_SNAPSHOT=/path/to/file.png
            if (auto* snap = std::getenv("DMD_SNAPSHOT")) {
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

    // "Anticipation" mode: 1.2 s look-ahead; the host is told, and back
    {
        juce::AudioProcessorParameter* mode = nullptr;
        for (auto* prm : plugin->getParameters())
            if (prm->getName(64) == "Mode") mode = prm;
        check(mode != nullptr, "has the Mode parameter");
        if (mode != nullptr) {
            mode->setValueNotifyingHost(0.0f);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(400);
            std::printf("  latency in Anticipation mode: %d samples\n", plugin->getLatencySamples());
            check(plugin->getLatencySamples() >= (int) (1.2 * sr) && plugin->getLatencySamples() < (int) (1.4 * sr),
                  "Anticipation mode: latency 1.2-1.4 s, reported to the host");
            mode->setValueNotifyingHost(1.0f);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(400);
            check(plugin->getLatencySamples() > 0 && plugin->getLatencySamples() < (int) (0.05 * sr), "back to Direct: low latency again");
        }
    }

    juce::MemoryBlock state;
    plugin->getStateInformation(state);
    check(state.getSize() > 100, "saves its state (" + juce::String((int) state.getSize()) + " bytes)");
    // a VST3 host stores the plug-in's own data base64-encoded in <IComponent>
    std::string inner;
    if (auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), (int) state.getSize()))
        if (auto* comp = xml->getChildByName("IComponent")) {
            juce::MemoryBlock mb;
            if (mb.fromBase64Encoding(comp->getAllSubText().trim()))
                inner.assign(static_cast<const char*>(mb.getData()), mb.getSize());
        }
    check(inner.find("Learned") != std::string::npos, "what was learnt is saved with the project");
    check(inner.find("<Sounds") != std::string::npos, "the recognised sounds and their ticks are saved with the project");
    plugin->setStateInformation(state.getData(), (int) state.getSize());
    juce::MemoryBlock state2;
    plugin->getStateInformation(state2);
    check(state2.getSize() > 100, "restores its state");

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
