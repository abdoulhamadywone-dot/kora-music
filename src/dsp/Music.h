// KoraVox — music theory helpers (scales, chords, note names)
#pragma once
#include <cmath>
#include <cstdint>
#include <string>

namespace koravox {

enum class Scale : int {
    Major = 0, NaturalMinor, HarmonicMinor, MelodicMinor, Dorian, Phrygian, Lydian,
    Mixolydian, Locrian, PentatonicMajor, PentatonicMinor, Blues, Chromatic, Count
};

enum class ChordType : int {
    Major = 0, Minor, Dom7, Maj7, Min7, Sus2, Sus4, Dim, Aug, Six, Min6, Add9, Nine, Min9, Count
};

enum class HarmonyMode : int { Scale = 0, Chord, Fixed, Midi, Count };

// 12-bit pitch-class masks (bit 0 = root)
inline uint16_t scaleMask(Scale s) {
    static const uint16_t masks[] = {
        0b101010110101, // Major          0 2 4 5 7 9 11
        0b010110101101, // Natural minor  0 2 3 5 7 8 10
        0b100110101101, // Harmonic minor 0 2 3 5 7 8 11
        0b101010101101, // Melodic minor  0 2 3 5 7 9 11
        0b011010101101, // Dorian         0 2 3 5 7 9 10
        0b010110101011, // Phrygian       0 1 3 5 7 8 10
        0b101011010101, // Lydian         0 2 4 6 7 9 11
        0b011010110101, // Mixolydian     0 2 4 5 7 9 10
        0b010101101011, // Locrian        0 1 3 5 6 8 10
        0b001010010101, // Penta major    0 2 4 7 9
        0b010010101001, // Penta minor    0 3 5 7 10
        0b010011101001, // Blues          0 3 5 6 7 10
        0b111111111111, // Chromatic
    };
    int i = (int) s;
    if (i < 0 || i >= (int) Scale::Count) i = 0;
    return masks[i];
}

inline uint16_t chordMask(ChordType c) {
    static const uint16_t masks[] = {
        0b000010010001, // Major 0 4 7
        0b000010001001, // Minor 0 3 7
        0b010010010001, // 7     0 4 7 10
        0b100010010001, // maj7  0 4 7 11
        0b010010001001, // m7    0 3 7 10
        0b000010000101, // sus2  0 2 7
        0b000010100001, // sus4  0 5 7
        0b000001001001, // dim   0 3 6
        0b000100010001, // aug   0 4 8
        0b001010010001, // 6     0 4 7 9
        0b001010001001, // m6    0 3 7 9
        0b000010010101, // add9  0 2 4 7
        0b010010010101, // 9     0 2 4 7 10
        0b010010001101, // m9    0 2 3 7 10
    };
    int i = (int) c;
    if (i < 0 || i >= (int) ChordType::Count) i = 0;
    return masks[i];
}

// Rotate a root-relative mask so that bit k means pitch class k (C = 0)
inline uint16_t transposeMask(uint16_t mask, int root) {
    root = ((root % 12) + 12) % 12;
    uint32_t m = mask;
    m = ((m << root) | (m >> (12 - root))) & 0xFFFu;
    return (uint16_t) m;
}

inline bool inMask(int midiNote, uint16_t mask) {
    int pc = ((midiNote % 12) + 12) % 12;
    return (mask >> pc) & 1u;
}

// Nearest note (integer MIDI) of the set to a fractional MIDI pitch
inline int nearestInMask(float midi, uint16_t mask) {
    if (mask == 0) return (int) std::lround(midi);
    int base = (int) std::floor(midi);
    int best = base;
    float bestDist = 1e9f;
    for (int d = -12; d <= 12; ++d) {
        int n = base + d;
        if (!inMask(n, mask)) continue;
        float dist = std::fabs(midi - (float) n);
        if (dist < bestDist) { bestDist = dist; best = n; }
    }
    return best;
}

// Move `steps` notes through the set, starting from note n (n should be in the set).
// If n is not in the set, the first note above/below counts as step ±1.
inline int stepInMask(int n, int steps, uint16_t mask) {
    if (mask == 0 || steps == 0) return n;
    int cur = n;
    int dir = steps > 0 ? 1 : -1;
    int remaining = steps > 0 ? steps : -steps;
    int guard = 0;
    while (remaining > 0 && guard < 400) {
        cur += dir;
        ++guard;
        if (inMask(cur, mask)) --remaining;
    }
    return cur;
}

// Hysteresis quantiser: keeps the current note unless another set note is clearly closer
struct NoteQuantizer {
    int current = -1000;
    int process(float midi, uint16_t mask, float hysteresis = 0.18f) {
        int cand = nearestInMask(midi, mask);
        if (current < -100 || !inMask(current, mask)) { current = cand; return current; }
        if (cand != current) {
            float dCur = std::fabs(midi - (float) current);
            float dCand = std::fabs(midi - (float) cand);
            if (dCand + hysteresis < dCur) current = cand;
        }
        return current;
    }
    void reset() { current = -1000; }
};

inline const char* noteNameFr(int pc) {
    static const char* names[] = { "Do", "Do#", "Re", "Mib", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "Sib", "Si" };
    return names[((pc % 12) + 12) % 12];
}
inline const char* noteNameEn(int pc) {
    static const char* names[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "G#", "A", "Bb", "B" };
    return names[((pc % 12) + 12) % 12];
}

inline float hzToMidi(float hz) { return 69.0f + 12.0f * std::log2(hz / 440.0f); }
inline float midiToHz(float m) { return 440.0f * std::pow(2.0f, (m - 69.0f) / 12.0f); }

} // namespace koravox
