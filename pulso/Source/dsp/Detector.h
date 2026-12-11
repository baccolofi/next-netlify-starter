#pragma once
#include "Biquad.h"
#include <cstdint>
#include <cmath>
#include <algorithm>
#include <vector>

// A detected onset, reported once its measurement window has been analysed.
struct DetectedHit
{
    int64_t onset   = 0;     // internal sample index (input timeline) of the onset
    float   peakDb  = -120;  // peak of the (input-gained, unfiltered) signal inside the window
    float   colour  = 0.5f;  // 0 = dark / low (kick) ... 1 = bright / high (hats)
};

// Onset detector.
//  - band-limited detection signal (HPF/LPF only affect detection)
//  - transient test: fast envelope must exceed threshold AND jump above a slow
//    envelope, so a ringing drum does not re-trigger when HOLD expires
//  - HOLD lockout after every onset
//  - a measurement window after the onset gives peak level and spectral colour
class Detector
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        fastRel = (float) std::exp (-1.0 / (0.0015 * sr));
        slowRel = (float) std::exp (-1.0 / (0.030 * sr));
        refDelay = std::max (1, (int) std::lround (0.002 * sr));
        refLine.assign ((size_t) refDelay, 0.0f);
        for (auto* b : { &lowBand1, &lowBand2 })   b->setLowPass (sr, 160.0);
        for (auto* b : { &highBand1, &highBand2 }) b->setHighPass (sr, 2500.0);
        curHpf = curLpf = -1.0f;
        reset();
    }

    void reset()
    {
        for (auto* b : { &hp1, &hp2, &lp1, &lp2, &lowBand1, &lowBand2, &highBand1, &highBand2 })
            b->reset();
        envFast = envSlow = 0.0f;
        std::fill (refLine.begin(), refLine.end(), 0.0f);
        refPos = 0;
        lastOnset = INT64_MIN / 2;
        measuring = false;
    }

    void setParameters (float thresholdDb, float holdMs, float hpfHz, float lpfHz, int windowSamples)
    {
        thrLin = std::pow (10.0f, thresholdDb / 20.0f);
        holdSamples = (int64_t) std::lround (holdMs * 0.001 * sr);
        window = std::max (8, windowSamples);

        if (std::abs (hpfHz - curHpf) > 1.0e-3f) { curHpf = hpfHz; hp1.setHighPass (sr, hpfHz); hp2.setHighPass (sr, hpfHz); }
        if (std::abs (lpfHz - curLpf) > 1.0e-3f) { curLpf = lpfHz; lp1.setLowPass (sr, lpfHz);  lp2.setLowPass (sr, lpfHz); }
    }

    // Feed one (mono, input-gained) sample at internal time t.
    // Returns true when a hit has been finalised into 'out'.
    bool process (float x, int64_t t, DetectedHit& out)
    {
        const float y = lp2.process (lp1.process (hp2.process (hp1.process (x))));
        const float a = std::fabs (y);

        // fast peak follower, and a slow peak follower seen ~2 ms in the past:
        // a real onset rises well above what was there a moment ago, a noisy
        // or ringing tail does not.
        envFast = a > envFast ? a : envFast * fastRel;
        envSlow = a > envSlow ? a : envSlow * slowRel;
        const float reference = refLine[(size_t) refPos];
        refLine[(size_t) refPos] = envSlow;
        refPos = (refPos + 1) % refDelay;

        const float lo = lowBand2.process (lowBand1.process (x));
        const float hi = highBand2.process (highBand1.process (x));

        if (! measuring
            && t - lastOnset >= holdSamples
            && envFast > thrLin
            && envFast > reference * transientRatio)
        {
            measuring = true;
            onset = t;
            lastOnset = t;
            count = 0;
            peak = 0.0f;
            eLow = eHigh = 0.0;
        }

        if (measuring)
        {
            peak = std::max (peak, std::fabs (x));
            eLow  += (double) lo * lo;
            eHigh += (double) hi * hi;

            if (++count >= window)
            {
                measuring = false;
                out.onset  = onset;
                out.peakDb = 20.0f * std::log10 (std::max (peak, 1.0e-6f));
                const double ratio = std::log10 ((eHigh + 1.0e-12) / (eLow + 1.0e-12));
                out.colour = (float) (0.5 + std::atan (ratio * 1.1) / 3.14159265358979323846);
                return true;
            }
        }
        return false;
    }

    float getDetectionEnvelope() const noexcept { return envFast; }
    int64_t getHoldSamples() const noexcept     { return holdSamples; }

private:
    double sr = 44100.0;
    Biquad hp1, hp2, lp1, lp2, lowBand1, lowBand2, highBand1, highBand2;
    float curHpf = -1, curLpf = -1;

    float envFast = 0, envSlow = 0, fastRel = 0.99f, slowRel = 0.999f;
    std::vector<float> refLine;
    int refDelay = 96, refPos = 0;
    float thrLin = 0.01f;
    const float transientRatio = 1.5f;
    int64_t holdSamples = 600, lastOnset = 0, onset = 0;
    int window = 200, count = 0;
    bool measuring = false;
    float peak = 0;
    double eLow = 0, eHigh = 0;
};
