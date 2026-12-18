// Diagnostic Musique Denoise — the diagnostic as a user does it, through the plug-in window.
//
// Builds the plug-in's processor and editor directly (same code as the VST3), puts the
// instrumental on the side-chain, then: click "ANALYSER", play a vocal take (voice + hiss +
// headphone bleed), click "TERMINER", and check that the window shows the report, that the right
// boxes got ticked, that the take then comes out cleaner with the voice untouched, and that the
// diagnostic is saved with the project. Also: a too-short analysis changes nothing; the list of
// recognised sounds (ticking, saved with the project, ticking turns the removal on); the two modes
// and their latency.
//
// Usage: dmd_flowtest     (needs a display; xvfb-run on Linux CI)
#include "../src/plugin/PluginProcessor.h"
#include "../src/plugin/PluginEditor.h"
#include "../src/plugin/Updater.h"
#include "HostSession.h"
#include <cstdio>
#include <cstdlib>
#if JUCE_LINUX
 #include <dlfcn.h>
#endif

static int failures = 0;

#if JUCE_LINUX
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
            std::printf("::error title=Plug-in flow test::%s\n", what.toRawUTF8());
    }
    std::fflush(stdout);
}

template <typename T>
static T* find(juce::Component& root, std::function<bool(T&)> match) {
    for (auto* c : root.getChildren()) {
        if (auto* t = dynamic_cast<T*>(c))
            if (match(*t)) return t;
        if (auto* t = find<T>(*c, match)) return t;
    }
    return nullptr;
}

static juce::TextButton* button(juce::Component& root, const juce::String& prefix) {
    return find<juce::TextButton>(root, [&](juce::TextButton& b) { return b.getButtonText().startsWith(prefix); });
}

static bool labelShows(juce::Component& root, const juce::String& text) {
    return find<juce::Label>(root, [&](juce::Label& l) { return l.getText().contains(text); }) != nullptr;
}

static void pump(int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil(ms); }

struct Player {
    DenoiseProcessor& proc;
    Session session;
    juce::AudioBuffer<float> buffer { 4, 512 };
    juce::MidiBuffer midi;
    std::vector<float> inHist;
    std::vector<uint8_t> singHist;
    size_t hpos = 0;
    bool finite = true;
    double gapIn = 0, gapOut = 0, phraseIn = 0, phraseOut = 0;
    bool silent = false;   // play digital silence instead of the take

    Player(DenoiseProcessor& p, double sr) : proc(p), session(sr) {
        const int lat = p.getLatencySamples();
        inHist.assign((size_t) lat + 1, 0.0f);
        singHist.assign((size_t) lat + 1, 1);
    }

    void play(double seconds, bool measure, bool pumpMessages = false) {
        gapIn = gapOut = phraseIn = phraseOut = 0;
        const int block = buffer.getNumSamples();
        const int blocks = (int) (seconds * session.sr / block);
        std::vector<float> mic((size_t) block);
        std::vector<uint8_t> sing((size_t) block);
        for (int b = 0; b < blocks; ++b) {
            for (int i = 0; i < block; ++i) {
                float m, s;
                sing[(size_t) i] = session.singing();
                session.next(m, s);
                if (silent) m = s = 0.0f;
                mic[(size_t) i] = m;
                buffer.setSample(0, i, m); buffer.setSample(1, i, m);
                buffer.setSample(2, i, s); buffer.setSample(3, i, s);
            }
            proc.processBlock(buffer, midi);
            for (int i = 0; i < block; ++i) {
                const float o = buffer.getSample(0, i);
                if (! std::isfinite(o)) finite = false;
                inHist[hpos] = mic[(size_t) i];
                singHist[hpos] = sing[(size_t) i];
                hpos = (hpos + 1) % inHist.size();
                if (! measure) continue;
                const float x = inHist[hpos];
                if (singHist[hpos]) { phraseIn += (double) x * x; phraseOut += (double) o * o; }
                else { gapIn += (double) x * x; gapOut += (double) o * o; }
            }
            if (pumpMessages && b % 8 == 0) pump(1);
        }
    }
};

static void prepare(DenoiseProcessor& proc, double sr) {
    auto layout = proc.getBusesLayout();
    layout.inputBuses.getReference(0) = juce::AudioChannelSet::stereo();
    layout.outputBuses.getReference(0) = juce::AudioChannelSet::stereo();
    layout.inputBuses.getReference(1) = juce::AudioChannelSet::stereo();
    proc.setBusesLayout(layout);
    proc.setRateAndBufferSizeDetails(sr, 512);
    proc.prepareToPlay(sr, 512);
}

static bool on(DenoiseProcessor& p, const char* id) { return p.apvts.getRawParameterValue(id)->load() >= 0.5f; }
static void setGate(DenoiseProcessor& p, bool v) {
    if (auto* prm = p.apvts.getParameter(ids::gateOn)) prm->setValueNotifyingHost(v ? 1.0f : 0.0f);
}

int main() {
    juce::ScopedJuceInitialiser_GUI juceInit;
#if JUCE_LINUX
    installTolerantXErrorHandler();
#endif
    constexpr double sr = 48000.0;

    // The releases live in the KoraVox repository: the updater must only ever pick this plug-in's
    // own releases (tag "denoise-v..."), never a KoraVox one, even when KoraVox is newer.
    std::printf("[updater: release choice]\n");
    {
        auto rel = [](const char* tag, bool draft, const char* asset) {
            auto* o = new juce::DynamicObject();
            o->setProperty("tag_name", tag);
            o->setProperty("draft", draft);
            o->setProperty("prerelease", false);
            juce::Array<juce::var> assets;
            auto* a = new juce::DynamicObject();
            a->setProperty("name", asset);
            assets.add(juce::var(a));
            o->setProperty("assets", assets);
            return juce::var(o);
        };
        juce::Array<juce::var> list;
        list.add(rel("v1.4.0", false, "KoraVox-Harmonizer-1.4.0-Windows-Setup.exe"));
        list.add(rel("denoise-v1.2.0", true, "Diagnostic-Musique-Denoise-1.2.0-Windows-Setup.exe"));
        list.add(rel("v1.3.0", false, "KoraVox-Harmonizer-1.3.0-Windows-Setup.exe"));
        list.add(rel("denoise-v1.0.0", false, "Diagnostic-Musique-Denoise-1.0.0-Windows-Setup.exe"));
        list.add(rel("denoise-v1.1.0", false, "Diagnostic-Musique-Denoise-1.1.0-Windows-Setup.exe"));
        const juce::var chosen = Updater::pickRelease(juce::var(list));
        check(chosen.getProperty("tag_name", "").toString() == "denoise-v1.1.0",
              "newest published Denoise release chosen, KoraVox and drafts ignored (" + chosen.getProperty("tag_name", "none").toString() + ")");
        juce::Array<juce::var> koraOnly;
        koraOnly.add(rel("v1.3.0", false, "KoraVox-Harmonizer-1.3.0-Windows-Setup.exe"));
        check(Updater::pickRelease(juce::var(koraOnly)).isVoid(), "only KoraVox releases: nothing is offered");
        check(Updater::pickRelease(juce::var(juce::Array<juce::var>())).isVoid(), "no release yet: nothing is offered");
        check(! Updater::isNewer("1.0.0", "1.0.0") && Updater::isNewer("1.0.1", "1.0.0"), "version comparison");
    }

    std::printf("[plug-in flow test]\n");
    juce::MemoryBlock savedState;
    {
        DenoiseProcessor proc;
        prepare(proc, sr);
        check(proc.sidechainBusEnabled(), "side-chain bus enabled");
        Player player(proc, sr);
        player.play(2.0, false);
        check(proc.sidechainConnected() && proc.sidechainPlaying(), "the instrumental is received on the side-chain");

        std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditorIfNeeded());
        check(editor != nullptr, "editor opens");
        if (editor == nullptr) return 1;
        juce::DocumentWindow window("Diagnostic Musique Denoise", juce::Colours::black, juce::DocumentWindow::closeButton);
        window.setUsingNativeTitleBar(true);
        window.setContentNonOwned(editor.get(), true);
        window.setVisible(true);
        pump(500);
        check(labelShows(*editor, juce::String::fromUTF8("Aucun diagnostic")), "before any analysis the window says there is no diagnostic");

        auto* analyse = button(*editor, "ANALYSER");
        check(analyse != nullptr, "the ANALYSER button is there");
        if (analyse == nullptr) return 1;
        analyse->triggerClick();
        pump(100);
        check(proc.isAnalysing(), "clicking ANALYSER starts the analysis");
        player.play(14.0, false, true);
        pump(200);
        check(labelShows(*editor, juce::String::fromUTF8("Analyse en cours")), "while analysing, the window shows the progress");
        auto* finish = button(*editor, "TERMINER");
        check(finish != nullptr, "while analysing, the button offers to finish (" + (finish ? finish->getButtonText() : juce::String()) + ")");
        if (finish != nullptr) finish->triggerClick();
        pump(100);
        player.play(0.1, false);   // the audio thread closes the analysis
        pump(500);
        check(! proc.isAnalysing(), "the analysis is finished");
        const auto d = proc.getDiagnosis();
        std::printf("  report: valid %d, %.1f s, lead %.1f, noise %d (%.1f), hum %d, rumble %d, bleed %d (%.1f, side-chain %d), voices around %d\n",
                    d.report.valid, d.report.seconds, d.report.leadDb, d.report.noiseFound, d.report.noiseDb, d.report.humFound,
                    d.report.rumbleFound, d.report.bleedFound, d.report.bleedDb, d.report.sidechain, d.report.ambienceFound);
        check(d.done && d.report.valid, "a valid diagnostic");
        check(labelShows(*editor, juce::String::fromUTF8("Diagnostic du")), "the window shows the diagnostic");
        check(labelShows(*editor, juce::String::fromUTF8("dans le micro")), "the window reports the headphone bleed level");
        check(on(proc, ids::noiseOn), "hiss found: its box is ticked");
        check(on(proc, ids::bleedOn), "headphone bleed found with the side-chain: its box is ticked");
        check(! on(proc, ids::humOn) && ! on(proc, ids::rumbleOn) && ! on(proc, ids::gateOn),
              "nothing else ticked (hum, rumble, voices around)");

        player.play(3.0, false, true);
        player.play(6.0, true, true);
        const double gapRed = 10.0 * std::log10((player.gapIn + 1e-20) / (player.gapOut + 1e-20));
        const double lvl = 10.0 * std::log10((player.phraseOut + 1e-20) / (player.phraseIn + 1e-20));
        std::printf("  cleaned take: between the phrases %.1f dB quieter, phrases %+.2f dB\n", gapRed, lvl);
        check(gapRed > 15.0, "between the phrases, hiss and bleed down by " + juce::String(gapRed, 1) + " dB");
        check(std::abs(lvl) < 0.5, "the phrases keep their level (" + juce::String(lvl, 2) + " dB)");
        check(player.finite, "output has no NaN/Inf");

        if (auto* snap = std::getenv("DMD_SNAPSHOT")) {
            // keep the pointer away from the window so no tooltip covers the picture
            juce::Desktop::getInstance().getMainMouseSource().setScreenPosition({ 1590.0f, 990.0f });
            pump(300);
            for (auto* c : editor->getChildren())
                if (dynamic_cast<juce::TooltipWindow*>(c) != nullptr) c->setVisible(false);
            auto img = editor->createComponentSnapshot(editor->getLocalBounds(), true, 2.0f);
            juce::File f(juce::String::fromUTF8(snap));
            f.deleteFile();
            juce::FileOutputStream os(f);
            juce::PNGImageFormat png;
            check(os.openedOk() && png.writeImageToStream(img, os), "window snapshot written");
        }

        // the recognised sounds: the list is shown, a tick is the user's choice and is saved
        check(proc.recogniserReady(), "the sound recogniser is built in and loaded");
        check(labelShows(*editor, juce::String::fromUTF8("Cochés = enlevés")), "the list of recognised sounds is shown");
        const juce::String sheepName = juce::String::fromUTF8(dmd::kCategories[dmd::categoryIndex("sheep")].name);
        auto* sheep = find<juce::ToggleButton>(*editor, [&](juce::ToggleButton& b) { return b.getButtonText() == sheepName; });
        const unsigned sheepBit = 1u << dmd::categoryIndex("sheep");
        check(sheep != nullptr && sheep->getToggleState() && (proc.getRemoveMask() & sheepBit) != 0,
              "sheep and goats are ticked (removed) by default");
        if (sheep != nullptr) {
            sheep->triggerClick();
            pump(200);
            check((proc.getRemoveMask() & sheepBit) == 0 && ! sheep->getToggleState(), "unticking sheep and goats keeps them");
        }
        const juce::String musicName = juce::String::fromUTF8(dmd::kCategories[dmd::categoryIndex("music")].name);
        std::printf("  sounds heard: ");
        const auto scene = proc.engine.getScene();
        for (int c = 0; c < dmd::kNumCategories; ++c)
            if (scene.count[c] > 0) std::printf("%s (%.1f s) ", dmd::kCategories[c].id, scene.count[c] * dmd::kPatchHopSeconds);
        std::printf("\n");
        check(! on(proc, ids::gateOn) || d.report.ambienceFound,
              "the instrumental heard through the headphones does not switch on the removal of sounds");

        // the two modes: Direct (default, low latency), Anticipation holds the audio back 1.2 s
        const int latDirect = proc.getLatencySamples();
        if (auto* mode = proc.apvts.getParameter(ids::lookMode)) {
            mode->setValueNotifyingHost(0.0f);
            pump(300);
            const int latMix = proc.getLatencySamples();
            std::printf("  latency: Direct %.1f ms, Anticipation %.3f s\n", 1000.0 * latDirect / sr, latMix / sr);
            check(latDirect > 0 && latDirect < (int) (0.05 * sr), "Direct (default): latency under 50 ms");
            check(latMix >= (int) (1.2 * sr) && latMix < (int) (1.4 * sr), "Anticipation: 1.2 s look-ahead reported as latency");
            mode->setValueNotifyingHost(1.0f);
            pump(300);
            check(proc.getLatencySamples() == latDirect, "back to Direct");
        }
        proc.getStateInformation(savedState);
        window.setVisible(false);
        window.clearContentComponent();
        editor.reset();
    }
    {
        // reopening the project: the diagnostic, what was learnt and the boxes come back
        DenoiseProcessor proc;
        prepare(proc, sr);
        proc.setStateInformation(savedState.getData(), (int) savedState.getSize());
        const auto d = proc.getDiagnosis();
        check(d.done && d.report.valid && d.report.noiseFound && d.report.bleedFound, "the diagnostic is restored with the project");
        check(on(proc, ids::noiseOn) && on(proc, ids::bleedOn), "the ticked boxes are restored");
        check(proc.engine.getLearned().hasProfile, "the learnt noise profile is restored");
        const unsigned sheepBit = 1u << dmd::categoryIndex("sheep"), dogBit = 1u << dmd::categoryIndex("dogs");
        check((proc.getRemoveMask() & sheepBit) == 0 && (proc.getRemoveMask() & dogBit) != 0,
              "the sounds ticked and unticked are restored");
        pump(200);
        check(proc.engine.getScene().count[dmd::categoryIndex("music")] > 0, "the list of sounds heard is restored");
        // ticking a sound switches on the stage that removes it
        setGate(proc, false);
        proc.setSoundRemoved(dmd::categoryIndex("sheep"), true);
        check((proc.getRemoveMask() & sheepBit) != 0 && on(proc, ids::gateOn), "ticking a sound switches the removal on");
    }
    {
        // an analysis of silence: no valid diagnostic, nothing changes
        DenoiseProcessor proc;
        prepare(proc, sr);
        Player player(proc, sr);
        player.silent = true;
        proc.startAnalysis();
        player.play(4.0, false);
        proc.stopAnalysis();
        player.play(0.1, false);
        pump(400);
        const auto d = proc.getDiagnosis();
        check(d.done && ! d.report.valid, "an analysis without singing gives no diagnostic");
        check(! on(proc, ids::noiseOn) && ! on(proc, ids::bleedOn) && ! on(proc, ids::humOn), "and ticks nothing");
    }
    std::printf(failures == 0 ? "FLOW TEST PASSED\n" : "FLOW TEST FAILED (%d)\n", failures);
    return failures == 0 ? 0 : 1;
}
