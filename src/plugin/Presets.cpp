// KoraVox — factory presets. Values are in real units (dB, ms, %, semitones...).
// Unlisted parameters keep their default value.
#include "Presets.h"

// short aliases
#define V(n, what) "v" #n "_" what

static const std::vector<std::pair<const char*, float>> cleanChain = {
    { "hpf", 90 }, { "eqMud", -2.5f }, { "eqPres", 2.5f }, { "eqAir", 3 }, { "deEss", 0.45f },
    { "compOn", 1 }, { "compThr", -20 }, { "compRatio", 3 }, { "compAtk", 8 }, { "compRel", 120 }, { "compGain", 3 },
    { "revMix", 0.12f }, { "revSize", 0.4f },
};

static std::vector<std::pair<const char*, float>> withChain(std::vector<std::pair<const char*, float>> v) {
    std::vector<std::pair<const char*, float>> out = cleanChain;
    out.insert(out.end(), v.begin(), v.end()); // later entries override earlier ones
    return out;
}

const std::vector<FactoryPreset>& factoryPresets() {
    static const std::vector<FactoryPreset> list = {
        { "Init", "Défaut (voix seule)", {} },

        // ------------------------------------------------------------ Harmonies
        { "Harmonie", "Tierce au-dessus", withChain({
            { V(1, "on"), 1 }, { V(1, "iv"), 2 }, { V(1, "lvl"), -5 }, { V(1, "pan"), -0.35f } }) },
        { "Harmonie", "Tierce + Quinte (pop)", withChain({
            { V(1, "on"), 1 }, { V(1, "iv"), 2 }, { V(1, "lvl"), -5 }, { V(1, "pan"), -0.5f },
            { V(2, "on"), 1 }, { V(2, "iv"), 4 }, { V(2, "lvl"), -7 }, { V(2, "pan"), 0.5f } }) },
        { "Harmonie", "Harmonie sous la voix", withChain({
            { V(1, "on"), 1 }, { V(1, "iv"), -2 }, { V(1, "lvl"), -5 }, { V(1, "pan"), -0.4f },
            { V(2, "on"), 1 }, { V(2, "iv"), -4 }, { V(2, "lvl"), -8 }, { V(2, "pan"), 0.4f } }) },
        { "Harmonie", "Chœur Gospel (4 voix)", withChain({
            { V(1, "on"), 1 }, { V(1, "iv"), 2 }, { V(1, "lvl"), -6 }, { V(1, "pan"), -0.5f },
            { V(2, "on"), 1 }, { V(2, "iv"), 4 }, { V(2, "lvl"), -7 }, { V(2, "pan"), 0.5f },
            { V(3, "on"), 1 }, { V(3, "iv"), -3 }, { V(3, "lvl"), -8 }, { V(3, "pan"), -0.8f },
            { V(4, "on"), 1 }, { V(4, "iv"), 7 }, { V(4, "lvl"), -12 }, { V(4, "pan"), 0.8f },
            { "humanize", 0.5f }, { "revMix", 0.22f }, { "revSize", 0.6f } }) },
        { "Harmonie", "Chœur Afro (tierces & sixtes)", withChain({
            { V(1, "on"), 1 }, { V(1, "iv"), 2 }, { V(1, "lvl"), -5 }, { V(1, "pan"), -0.6f }, { V(1, "dly"), 12 },
            { V(2, "on"), 1 }, { V(2, "iv"), -3 }, { V(2, "lvl"), -6 }, { V(2, "pan"), 0.6f }, { V(2, "dly"), 18 },
            { V(3, "on"), 1 }, { V(3, "iv"), 5 }, { V(3, "lvl"), -10 }, { V(3, "pan"), 0.2f }, { V(3, "dly"), 8 },
            { "humanize", 0.55f }, { "dblLevel", -12 }, { "echoMix", 0.08f }, { "echoDiv", 2 } }) },
        { "Harmonie", "Octaves (haut + bas)", withChain({
            { V(1, "on"), 1 }, { V(1, "iv"), 7 }, { V(1, "lvl"), -10 }, { V(1, "pan"), -0.3f },
            { V(2, "on"), 1 }, { V(2, "iv"), -7 }, { V(2, "lvl"), -9 }, { V(2, "pan"), 0.3f } }) },
        { "Harmonie", "Quintes puissantes", withChain({
            { V(1, "on"), 1 }, { V(1, "iv"), 4 }, { V(1, "lvl"), -6 }, { V(1, "pan"), -0.5f },
            { V(2, "on"), 1 }, { V(2, "iv"), -3 }, { V(2, "lvl"), -7 }, { V(2, "pan"), 0.5f } }) },
        { "Harmonie", "Grand chœur 6 voix", withChain({
            { V(1, "on"), 1 }, { V(1, "iv"), 2 }, { V(1, "lvl"), -7 }, { V(1, "pan"), -0.45f },
            { V(2, "on"), 1 }, { V(2, "iv"), 4 }, { V(2, "lvl"), -8 }, { V(2, "pan"), 0.45f },
            { V(3, "on"), 1 }, { V(3, "iv"), -3 }, { V(3, "lvl"), -8 }, { V(3, "pan"), -0.8f },
            { V(4, "on"), 1 }, { V(4, "iv"), 7 }, { V(4, "lvl"), -12 }, { V(4, "pan"), 0.8f },
            { V(5, "on"), 1 }, { V(5, "iv"), -7 }, { V(5, "lvl"), -11 }, { V(5, "pan"), 0.0f },
            { V(6, "on"), 1 }, { V(6, "iv"), 9 }, { V(6, "lvl"), -14 }, { V(6, "pan"), 0.25f },
            { "harmLevel", -2 }, { "humanize", 0.6f }, { "revMix", 0.25f }, { "revSize", 0.7f } }) },
        { "Harmonie", "Chœur sur accord (mode Accord)", withChain({
            { "mode", 1 },
            { V(1, "on"), 1 }, { V(1, "iv"), 1 }, { V(1, "lvl"), -6 }, { V(1, "pan"), -0.5f },
            { V(2, "on"), 1 }, { V(2, "iv"), 2 }, { V(2, "lvl"), -7 }, { V(2, "pan"), 0.5f },
            { V(3, "on"), 1 }, { V(3, "iv"), -1 }, { V(3, "lvl"), -8 }, { V(3, "pan"), 0.0f } }) },
        { "Harmonie", "Clavier MIDI (4 voix)", withChain({
            { "mode", 3 }, { "snap", 1 },
            { V(1, "on"), 1 }, { V(1, "lvl"), -6 }, { V(1, "pan"), -0.6f },
            { V(2, "on"), 1 }, { V(2, "lvl"), -6 }, { V(2, "pan"), 0.6f },
            { V(3, "on"), 1 }, { V(3, "lvl"), -7 }, { V(3, "pan"), -0.25f },
            { V(4, "on"), 1 }, { V(4, "lvl"), -7 }, { V(4, "pan"), 0.25f } }) },

        // ------------------------------------------------------------ Doubling
        { "Doublage", "Double serré (naturel)", withChain({
            { "dblLevel", -6 }, { "dblTight", 0.8f }, { "dblDetune", 6 }, { "dblWidth", 0.9f } }) },
        { "Doublage", "Double large (refrain / rap)", withChain({
            { "dblLevel", -4 }, { "dblTight", 0.25f }, { "dblDetune", 12 }, { "dblWidth", 1.0f } }) },
        { "Doublage", "Double + octave basse", withChain({
            { "dblLevel", -6 }, { "dblTight", 0.6f }, { "dblDetune", 8 },
            { V(1, "on"), 1 }, { V(1, "iv"), -7 }, { V(1, "lvl"), -14 }, { V(1, "pan"), 0.0f } }) },

        // ------------------------------------------------------------ Pitch correction
        { "Autotune", "Correction naturelle", withChain({
            { "correction", 1.0f }, { "retune", 45 }, { "tuneHuman", 0.45f }, { "flexTune", 0.2f } }) },
        { "Autotune", "Flex-Tune (garde les glissés)", withChain({
            { "correction", 1.0f }, { "retune", 25 }, { "tuneHuman", 0.3f }, { "flexTune", 0.65f } }) },
        { "Autotune", "Autotune moderne (RnB)", withChain({
            { "correction", 1.0f }, { "retune", 15 }, { "tuneHuman", 0.15f }, { "tuneVib", 0.7f } }) },
        { "Autotune", "Effet robot (hard tune)", withChain({ { "correction", 1.0f }, { "retune", 0 }, { "tuneVib", 0 } }) },

        // ------------------------------------------------------------ Voice changer
        { "Voix", "Voix plus grave", withChain({ { "leadPitch", -4 }, { "leadFormant", -2.5f } }) },
        { "Voix", "Voix plus aiguë", withChain({ { "leadPitch", 4 }, { "leadFormant", 2.5f } }) },
        { "Voix", "Voix enfant / dessin animé", withChain({ { "leadPitch", 7 }, { "leadFormant", 6 } }) },
        { "Voix", "Voix monstre", withChain({ { "leadPitch", -9 }, { "leadFormant", -6 } }) },

        // ------------------------------------------------------------ Mixing chains
        { "Mixage", "Voix pop claire", withChain({ { "eqAir", 4 }, { "eqPres", 3 } }) },
        { "Mixage", "Voix rap punchy", {
            { "hpf", 100 }, { "eqLow", 1 }, { "eqMud", -4 }, { "eqPres", 4 }, { "eqAir", 2 }, { "deEss", 0.4f },
            { "compOn", 1 }, { "compThr", -24 }, { "compRatio", 5 }, { "compAtk", 5 }, { "compRel", 80 }, { "compGain", 6 },
            { "echoMix", 0.07f }, { "echoDiv", 1 }, { "echoFb", 0.2f }, { "revMix", 0.06f }, { "revSize", 0.3f } } },
        { "Mixage", "Voix RnB chaude", {
            { "hpf", 80 }, { "eqLow", 2 }, { "eqMud", -2 }, { "eqPres", 1.5f }, { "eqAir", 3 }, { "deEss", 0.5f },
            { "compOn", 1 }, { "compThr", -20 }, { "compRatio", 3 }, { "compAtk", 12 }, { "compRel", 150 }, { "compGain", 4 },
            { "revMix", 0.25f }, { "revSize", 0.6f }, { "echoMix", 0.1f }, { "echoDiv", 3 } } },
        { "Mixage", "Voix Afrobeat / Coupé-décalé", {
            { "hpf", 95 }, { "eqMud", -3 }, { "eqPres", 3 }, { "eqAir", 3 }, { "deEss", 0.5f },
            { "compOn", 1 }, { "compThr", -22 }, { "compRatio", 4 }, { "compAtk", 6 }, { "compRel", 100 }, { "compGain", 5 },
            { "dblLevel", -12 }, { "echoMix", 0.12f }, { "echoDiv", 2 }, { "revMix", 0.18f }, { "revSize", 0.5f } } },
        { "Mixage", "Master voix (finition)", {
            { "hpf", 60 }, { "eqMud", -1.5f }, { "eqPres", 1.5f }, { "eqAir", 2 }, { "deEss", 0.3f },
            { "compOn", 1 }, { "compThr", -14 }, { "compRatio", 2 }, { "compAtk", 20 }, { "compRel", 200 }, { "compGain", 2 },
            { "limiter", 1 } } },
        { "Espace", "Reverb grande salle", withChain({ { "revMix", 0.35f }, { "revSize", 0.85f }, { "revPre", 40 }, { "revDamp", 0.4f } }) },
        { "Espace", "Écho dub", withChain({ { "echoMix", 0.3f }, { "echoFb", 0.6f }, { "echoDiv", 4 }, { "revMix", 0.15f } }) },

        // ------------------------------------------------------------ Voice smoothing (since 1.4.0)
        { "Lissage", "Voix lisse (douce)", withChain({
            { "smoothAmt", 0.5f }, { "smoothFin", 0.5f }, { "leveler", 0.5f }, { "velvet", 0.35f } }) },
        { "Lissage", "Voix lisse + autotune naturel", withChain({
            { "smoothAmt", 0.45f }, { "leveler", 0.5f }, { "velvet", 0.3f },
            { "correction", 1.0f }, { "retune", 45 }, { "tuneHuman", 0.45f }, { "flexTune", 0.2f } }) },
        { "Lissage", "Voix soyeuse (aigus doux)", withChain({
            { "smoothAmt", 0.7f }, { "smoothFin", 0.35f }, { "leveler", 0.4f }, { "velvet", 0.6f }, { "deEss", 0.55f } }) },
        { "Lissage", "Voix chaude et régulière (RnB)", withChain({
            { "smoothAmt", 0.35f }, { "leveler", 0.7f }, { "velvet", 0.55f }, { "eqLow", 1.5f },
            { "revMix", 0.2f }, { "revSize", 0.55f } }) },
    };
    return list;
}
