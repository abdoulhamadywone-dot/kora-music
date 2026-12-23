// Diagnostic Musique Compresseur — engine.
//
//   COMPRESSION  feed-forward, stereo-linked, soft knee. The detector ignores the deep bass (no pumping)
//                and looks 1.5 ms ahead. The release adapts: quick after a peak, slower when the
//                reduction lasts, so the level moves without being heard.
//   ADOUCISSEUR  after the compressor (which always brings hisses and hard highs forward): the
//                Deesser's two detectors lower them only when they stick out, and a little body
//                (200 Hz) is given back. One knob.
//   Protection   what goes above -1 dB is rounded, never above 0 dBFS.
#pragma once
#include "Deesser.h"

namespace comp {

struct Params {
    bool compOn = true;
    float amount = 0.45f;       // 0..1 -> threshold +6 .. -42 dB
    float ratio = 4.0f;
    float attackMs = 8.0f, releaseMs = 120.0f;
    float mix = 1.0f;
    bool autoGain = true;
    float outDb = 0.0f;
    bool softOn = true;
    float soft = 0.4f;          // ADOUCISSEUR 0..1
    bool listen = false;        // only what the softener takes away
};

float thresholdDb(float amount);
float reductionDb(float levelDb, float thrDb, float ratio);   // static curve, >= 0
float makeupDb(const Params& p);

class Engine {
public:
    void prepare(double sampleRate, int maxBlock);
    void reset();
    int latencySamples() const { return ahead + soft.latencySamples(); }
    void process(const float* const* in, int numIn, float* const* out, int numOut, int n, const Params& p);

    std::atomic<float> grDb { 0.0f }, inPeak { 0.0f }, outPeak { 0.0f };   // peaks: the UI takes them back to 0
    dees::Engine soft;

private:
    float fsr = 48000.0f;
    int ahead = 72, pos = 0, mask = 0;
    std::vector<float> dl[2];
    dees::Svf hp[2], body[2];
    dees::Svf::Coefs hpC, bodyC;
    float env = 0, gr = 0, avg = 0;
    float gainS = 1, mixS = 1, bodyDb = -1;
    bool fresh = true;
};

} // namespace comp
