// POTAL — factory presets, by category. Voice presets were set by measuring real and generated takes
// (tests/Calibrate.cpp prints what each one does); the others start from usual studio settings.
#pragma once
#include "Comp.h"

namespace comp {
struct Preset {
    const char* cat; const char* name;
    int model;
    float main;            // LAMPE: Peak Reduction 0..100 / TRANSISTOR: Input dB / MODERNE: 0..1
    int sub;               // LAMPE: 1 = limiter / TRANSISTOR: 4, 8, 12, 20, ALL / MODERNE: 2, 4, 8, 20
    float att, rel;        // TRANSISTOR 1..7 / MODERNE ms / LAMPE: att = HF 0..1
    bool blue;
    float mix, soft;       // soft < 0: ADOUCISSEUR off
    int mic; float micAmt; // mic < 0: MICRO off
};
inline constexpr int L_ = Lampe, T_ = Transistor, M_ = Moderne;
inline const Preset kPresets[] = {
    { "Départ",      "Par défaut",                 T_,  6, 0, 3, 5, false, 1, .40f, -1, 1 },
    { "Départ",      "Sans compression",           M_,  0, 0, 10, 120, false, 1, -1, -1, 1 },
    { "Départ",      "Adoucisseur seul",           M_,  0, 0, 10, 120, false, 1, .60f, -1, 1 },
    { "Voix",        "Voix naturelle",             L_, 40, 0, .2f, 0, false, 1, .35f, -1, 1 },
    { "Voix",        "Voix pop devant",            T_,  9, 0, 3, 6, false, 1, .45f, 0, .7f },
    { "Voix",        "Voix douce, chuchotée",      L_, 50, 0, .4f, 0, false, 1, .60f, 2, .7f },
    { "Voix",        "Ballade R&B",                L_, 45, 0, .3f, 0, false, 1, .50f, 3, .8f },
    { "Voix",        "Voix puissante",             T_,  8, 1, 4, 5, false, 1, .60f, 6, .7f },
    { "Voix",        "Voix rock",                  T_, 12, 2, 4, 6, true,  1, .50f, 7, .6f },
    { "Voix",        "Voix afro moderne",          T_,  9, 0, 4, 6, false, 1, .45f, 5, .7f },
    { "Voix",        "Voix chaude à l'ancienne",   L_, 46, 0, 0, 0, false, 1, .35f, 1, 1 },
    { "Voix",        "Voix agressive à calmer",    M_, .5f, 1, 2, 110, false, 1, .85f, 3, .8f },
    { "Rap",         "Rap devant",                 T_, 11, 0, 4, 7, false, 1, .45f, 5, .6f },
    { "Rap",         "Rap grosse voix",            T_, 11, 1, 3, 6, true,  1, .40f, 6, .8f },
    { "Rap",         "Rap parallèle (énergie)",    T_, 16, 4, 5, 7, true, .4f, .40f, -1, 1 },
    { "Rap",         "Ad-libs écrasés",            T_, 17, 4, 6, 7, true,  1, .60f, 7, .7f },
    { "Chœurs",      "Chœurs collés",              L_, 52, 0, .3f, 0, false, 1, .60f, -1, 1 },
    { "Chœurs",      "Chœurs aériens",             L_, 46, 0, .5f, 0, false, 1, .50f, 2, .9f },
    { "Chœurs",      "Doubles discrets",           M_, .55f, 1, 4, 180, false, 1, .75f, 8, .5f },
    { "Batterie",    "Kick punch",                 T_,  5, 0, 1, 6, false, 1, -1, -1, 1 },
    { "Batterie",    "Kick serré",                 M_, .42f, 1, 25, 70, false, 1, -1, -1, 1 },
    { "Batterie",    "Snare claquante",            T_,  6, 0, 1.5f, 6, true, 1, -1, -1, 1 },
    { "Batterie",    "Snare épaisse",              T_,  9, 1, 3, 7, true, 1, -1, -1, 1 },
    { "Batterie",    "Overhead",                   M_, .38f, 0, 20, 160, false, 1, .30f, -1, 1 },
    { "Batterie",    "Ambiance écrasée",           T_, 18, 4, 4, 7, true, 1, -1, -1, 1 },
    { "Batterie",    "Batterie parallèle",         T_, 16, 4, 3, 7, true, .35f, -1, -1, 1 },
    { "Batterie",    "Percussions, sabar",         M_, .38f, 1, 15, 60, false, 1, .15f, -1, 1 },
    { "Basse",       "Basse stable",               L_, 48, 0, 0, 0, false, 1, -1, -1, 1 },
    { "Basse",       "Basse qui accroche",         T_,  7, 0, 2, 5, true, 1, -1, -1, 1 },
    { "Basse",       "808 tenue",                  M_, .45f, 1, 20, 200, false, 1, -1, -1, 1 },
    { "Instruments", "Piano",                      L_, 36, 0, .1f, 0, false, 1, -1, -1, 1 },
    { "Instruments", "Guitare acoustique",         T_,  4, 0, 3, 5, false, 1, .30f, -1, 1 },
    { "Instruments", "Guitare électrique",         L_, 42, 0, .2f, 0, false, 1, .25f, -1, 1 },
    { "Instruments", "Kora, hoddu",                L_, 40, 0, .3f, 0, false, 1, .30f, -1, 1 },
    { "Instruments", "Synthés, nappes",            L_, 38, 0, 0, 0, false, 1, .20f, -1, 1 },
    { "Morceau",     "Colle légère",               M_, .34f, 0, 30, 200, false, 1, -1, -1, 1 },
    { "Morceau",     "Énergie parallèle",          T_, 10, 0, 2, 6, false, .3f, -1, -1, 1 },
    { "Morceau",     "Limiteur doux",              L_, 36, 1, .1f, 0, false, 1, -1, -1, 1 },
};
inline constexpr int kNumPresets = (int) (sizeof kPresets / sizeof kPresets[0]);

inline Params toParams(const Preset& q) {
    Params p;
    static const float ratios[] = { 2, 4, 8, 20 };
    p.model = q.model;
    if (q.model == Lampe) { p.peakRed = q.main; p.limiter = q.sub == 1; p.hiFreq = q.att; }
    else if (q.model == Transistor) { p.inputDb = q.main; p.fetRatio = q.sub; p.fetAttack = q.att; p.fetRelease = q.rel; }
    else { p.amount = q.main; p.ratio = ratios[q.sub]; p.attackMs = q.att; p.releaseMs = q.rel; }
    p.blue = q.blue; p.mix = q.mix; p.softOn = q.soft >= 0; p.soft = q.soft >= 0 ? q.soft : 0;
    p.micOn = q.mic >= 0; p.mic = q.mic >= 0 ? q.mic : 0; p.micAmount = q.micAmt;
    return p;
}
inline constexpr float kVoiceRef = -14.0f;      // voiceDb of a voice recorded at a good level
} // namespace comp
