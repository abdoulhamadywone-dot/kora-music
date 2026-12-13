// Diagnostic Musique Denoise — stationary noise spectrum tracker.
//
// Follows the steady background (air, hiss, fan, room tone) and ignores what comes and
// goes (the voice, a door, a word spoken nearby):
//  - minimum statistics (Martin 2001) over a ~2.4 s window give a floor that a voice cannot
//    lift unless it holds the same frequency for longer than the window;
//  - a recursive average updated only where the frame is close to that floor (MCRA) gives
//    an unbiased level;
//  - rises are slowed (1 s), falls are quick (50 ms), so a long held note cannot drag the
//    estimate up and make the reduction eat into the voice;
//  - an analysed noise profile (optional) caps the estimate.
#pragma once
#include <cstddef>
#include <vector>

namespace dmd {

class NoiseTracker {
public:
    void prepare(int bins, double framesPerSecond);
    void reset();                                 // forget the adaptive state
    // |X(k)|^2 of the current frame. Digital silence (an edited take, the pre-roll) carries no
    // information about the noise: such frames are skipped and the estimate is kept.
    void update(const float* power, bool digitalSilence = false);
    bool settled() const { return n >= settleFrames; }   // 1.5 s of sound heard: estimate usable
    const float* estimate() const { return out.data(); }
    void setProfile(const float* profile);        // nullptr clears; also seeds the estimate
    bool hasProfile() const { return profileValid; }
    long long frames() const { return n; }

private:
    int nb = 0, U = 8, V = 40, sub = 0, slot = 0;
    long long n = 0, settleFrames = 0;
    float aS = 0.85f, aD = 0.95f, aP = 0.8f, rise = 0.005f, fall = 0.1f;
    std::vector<float> S, cmin, ringMin, rec, pr, out, profile, ring;
    bool profileValid = false;
};

} // namespace dmd
