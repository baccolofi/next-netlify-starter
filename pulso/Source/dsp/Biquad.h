#pragma once
#include <cmath>

// Minimal RBJ biquad (TDF-II). Coefficients are computed without allocation,
// so they can be updated from the audio thread.
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double z1 = 0, z2 = 0;

    void reset() { z1 = z2 = 0; }

    void setLowPass (double sr, double f, double q = 0.70710678)  { design (sr, f, q, false); }
    void setHighPass (double sr, double f, double q = 0.70710678) { design (sr, f, q, true); }

    inline float process (float x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }

private:
    void design (double sr, double f, double q, bool high)
    {
        f = std::fmin (std::fmax (f, 5.0), sr * 0.49);
        const double w0 = 2.0 * 3.14159265358979323846 * f / sr;
        const double cw = std::cos (w0), sw = std::sin (w0);
        const double alpha = sw / (2.0 * q);
        const double a0 = 1.0 + alpha;

        if (high)
        {
            b0 = (1.0 + cw) * 0.5 / a0;
            b1 = -(1.0 + cw) / a0;
        }
        else
        {
            b0 = (1.0 - cw) * 0.5 / a0;
            b1 = (1.0 - cw) / a0;
        }
        b2 = b0;
        a1 = -2.0 * cw / a0;
        a2 = (1.0 - alpha) / a0;
    }
};
