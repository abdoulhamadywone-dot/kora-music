// Diagnostic Musique Denoise — the sounds the plug-in recognises and lists, grouped for a home
// studio in West Africa (animals in the yard, motorbikes and horns in the street, the generator,
// the mortar and pestle, the radio...). Each group gathers classes of the AudioSet ontology
// (YAMNet's 521 outputs, by index).
#pragma once

namespace dmd {

// GapsOnly: may be confused with the singer (speech, music-like singing), so it only counts
// where the singer is silent. Anywhere: counted even under the voice.
enum class Where { GapsOnly, Anywhere };

struct SoundCategory {
    const char* id;          // stable: the projects save the ticked groups by this name
    const char* name;        // French, UTF-8
    const char* hint;        // short explanation for the list (UTF-8)
    float threshold;         // detection score (0..1)
    Where where;
    bool removeByDefault;    // ticked when first detected
    int classes[24];         // YAMNet class indices, -1 terminated
};

// Classes that mean "the singer" (speech and singing): a patch where they score high is never
// treated as a noise.
inline constexpr int kVoiceClasses[] = { 0, 1, 2, 3, 24, 25, 26, 27, 28, 29, 31, 32, 249, 250, -1 };

inline constexpr SoundCategory kCategories[] = {
    { "voices",   "Voix autour",                 "des gens qui parlent pr\xC3\xA8s du micro",           0.25f, Where::GapsOnly, true,
      { 0, 1, 2, 3, 4, 6, 7, 8, 9, 12, 63, 64, 65, -1 } },
    { "children", "Enfants",                     "cris et jeux d'enfants",                               0.20f, Where::GapsOnly, true,
      { 10, 11, 66, -1 } },
    { "baby",     "B\xC3\xA9" "b\xC3\xA9 qui pleure", "pleurs de b\xC3\xA9" "b\xC3\xA9 ou d'enfant",     0.20f, Where::GapsOnly, true,
      { 19, 20, -1 } },
    { "moans",    "G\xC3\xA9missements",         "g\xC3\xA9missements, plaintes, soupirs",               0.20f, Where::GapsOnly, true,
      { 21, 22, 23, 33, 34, -1 } },
    { "laughter", "Rires",                       "rires et gloussements",                                0.25f, Where::GapsOnly, true,
      { 13, 14, 15, 16, 17, 18, -1 } },
    { "cough",    "Toux, \xC3\xA9ternuements",   "toux, raclements de gorge, \xC3\xA9ternuements",       0.25f, Where::GapsOnly, true,
      { 42, 43, 44, 45, -1 } },
    { "breath",   "Respirations fortes",         "souffles, hal\xC3\xA8tements (d\xC3\xA9" "coch\xC3\xA9 : on les garde)", 0.30f, Where::GapsOnly, false,
      { 36, 37, 38, 39, 40, 41, -1 } },
    { "crowd",    "Foule, applaudissements",     "foule, acclamations, applaudissements",               0.25f, Where::GapsOnly, true,
      { 58, 61, 62, -1 } },
    { "sheep",    "Moutons, ch\xC3\xA8vres",     "b\xC3\xAAlements",                                     0.15f, Where::Anywhere, true,
      { 90, 91, 92, -1 } },
    { "cattle",   "Vaches, b\xC5\x93ufs",        "meuglements, cloches de vache",                        0.15f, Where::Anywhere, true,
      { 85, 86, 87, -1 } },
    { "poultry",  "Coqs, poules, pintades",      "chants de coq, caqu\xC3\xA8tements, canards",                 0.15f, Where::Anywhere, true,
      { 93, 94, 95, 96, 97, 98, 99, 100, 101, 102, -1 } },
    { "dogs",     "Chiens",                      "aboiements, grognements",                              0.15f, Where::Anywhere, true,
      { 69, 70, 71, 72, 73, 74, 75, 117, -1 } },
    { "cats",     "Chats",                       "miaulements",                                          0.15f, Where::Anywhere, true,
      { 76, 77, 78, 79, 80, -1 } },
    { "horses",   "\xC3\x82nes, chevaux",        "braiments, hennissements, sabots",                     0.15f, Where::Anywhere, true,
      { 82, 83, 84, -1 } },
    { "animals",  "Autres animaux",              "porcs, rongeurs, animaux de la cour",                  0.30f, Where::Anywhere, true,
      { 67, 68, 81, 88, 89, 103, 104, 105, 118, 119, -1 } },
    { "birds",    "Oiseaux",                     "chants et cris d'oiseaux, pigeons",                    0.20f, Where::Anywhere, true,
      { 106, 107, 108, 109, 110, 111, 112, 113, 114, 115, 116, -1 } },
    { "insects",  "Insectes, grenouilles",       "grillons, moustiques, mouches, crapauds",              0.20f, Where::Anywhere, true,
      { 121, 122, 123, 124, 125, 126, 127, 128, -1 } },
    { "cars",     "Voitures, camions",           "circulation, voitures et camions qui passent",         0.20f, Where::Anywhere, true,
      { 294, 300, 301, 306, 307, 308, 309, 310, 311, 315, 321, 322, 323, 326, -1 } },
    { "motos",    "Motos",                       "motos et mobylettes (jakarta)",                        0.15f, Where::Anywhere, true,
      { 320, 347, -1 } },
    { "horns",    "Klaxons",                     "klaxons, coups de trompe",                             0.15f, Where::Anywhere, true,
      { 302, 303, 312, 324, 325, -1 } },
    { "sirens",   "Sir\xC3\xA8nes, alarmes",     "sir\xC3\xA8nes, alarmes, bips de recul",               0.20f, Where::Anywhere, true,
      { 304, 313, 316, 317, 318, 319, 382, 389, 390, 391, 392, 393, 394, -1 } },
    { "engines",  "Moteurs, groupe \xC3\xA9lectrog\xC3\xA8ne", "groupe, ventilateur, climatiseur, moulin", 0.20f, Where::Anywhere, true,
      { 337, 338, 340, 341, 342, 343, 344, 345, 346, 363, 371, 406, 407, 418, 482, -1 } },
    { "aircraft", "Avions",                      "avions, h\xC3\xA9licopt\xC3\xA8res",                   0.20f, Where::Anywhere, true,
      { 329, 330, 331, 332, 333, 334, -1 } },
    { "music",    "Musique, radio, t\xC3\xA9l\xC3\xA9", "musique ou radio d'\xC3\xA0 c\xC3\xB4t\xC3\xA9, t\xC3\xA9l\xC3\xA9vision", 0.30f, Where::GapsOnly, true,
      { 132, 133, 156, 157, 158, 159, 211, 212, 223, 251, 252, 254, 262, 269, 518, 519, -1 } },
    { "knocks",   "Coups, chocs, pilon",         "pilon, portes, marmites, objets qui tombent",          0.20f, Where::Anywhere, true,
      { 348, 351, 352, 353, 354, 356, 357, 358, 359, 360, 431, 432, 454, 455, 460, 461, 462, 463, 478, 483, -1 } },
    { "steps",    "Pas, frottements",            "pas, sandales, d\xC3\xA9placements",                   0.25f, Where::Anywhere, true,
      { 46, 47, 48, -1 } },
    { "kitchen",  "Cuisine, feu",                "friture, feu, \xC3\xA9" "bullition",                   0.25f, Where::Anywhere, true,
      { 292, 293, 361, 450, 484, -1 } },
    { "water",    "Eau",                         "robinet, seau, versement, gouttes",                    0.25f, Where::Anywhere, true,
      { 282, 286, 364, 365, 438, 439, 440, 442, 443, 444, 445, 446, 447, -1 } },
    { "weather",  "Pluie, vent, orage",          "pluie sur le toit, vent dans le micro, tonnerre",      0.20f, Where::Anywhere, true,
      { 277, 278, 279, 280, 281, 283, 284, 285, -1 } },
    { "phones",   "T\xC3\xA9l\xC3\xA9phones, sonneries", "sonneries, notifications, sonnettes",          0.20f, Where::Anywhere, true,
      { 349, 350, 383, 384, 385, 386, 387, 388, 475, -1 } },
    { "tools",    "Outils, chantier",            "marteau, scie, perceuse, meuleuse",                    0.20f, Where::Anywhere, true,
      { 339, 412, 413, 414, 415, 416, 417, 419, -1 } },
};

inline constexpr int kNumCategories = (int) (sizeof(kCategories) / sizeof(kCategories[0]));
static_assert(kNumCategories <= 32, "the removal choices are kept in 32 bits");

inline int categoryIndex(const char* id) {
    for (int c = 0; c < kNumCategories; ++c) {
        const char* a = kCategories[c].id; const char* b = id;
        while (*a != 0 && *a == *b) { ++a; ++b; }
        if (*a == 0 && *b == 0) return c;
    }
    return -1;
}

// bit c set = sound group c is removed
inline unsigned int defaultRemoveMask() {
    unsigned int m = 0;
    for (int c = 0; c < kNumCategories; ++c) if (kCategories[c].removeByDefault) m |= 1u << c;
    return m;
}

} // namespace dmd
