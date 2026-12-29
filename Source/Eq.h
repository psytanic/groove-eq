// Groove EQ. Copyright (C) 2026 Funky New Media
// SPDX-License-Identifier: AGPL-3.0-only
// Free software, with no warranty: see LICENSE.
// THE EQ's MATHS. The coefficients are the Web Audio specification's for BiquadFilterNode, so a band set here sounds as it
// does in a browser. The audio and the drawn curve both use these functions; tools/check.mjs measures one by the other.
#pragma once
#include <algorithm>
#include <cmath>

namespace eq
{
constexpr int maxBands = 8, maxStages = 4;
constexpr double pi = 3.14159265358979323846, flatQ = 0.7071;

enum Type { bell, lowshelf, highshelf, lowcut, highcut, notch, bandpass, numTypes };
inline const char* const labels[numTypes] = { "BELL", "LO SHELF", "HI SHELF", "LO CUT", "HI CUT", "NOTCH", "BAND" };

inline bool hasGain (int t) { return t == bell || t == lowshelf || t == highshelf; }
inline bool hasQ    (int t) { return t != lowshelf && t != highshelf; }
inline bool isCut   (int t) { return t == lowcut || t == highcut; }

struct Band
{
    bool used = false, on = true;
    int type = bell, slope = 24;            // slope: dB/oct, the cuts only
    double freq = 1000, gain = 0, q = 1;
    double atten = 0;                       // dB taken away while `gain` adds: VACUUM's low shelf only (Analog.h)
};

struct Coefs { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };

inline int numStages (int type, int slope) { return isCut (type) ? std::clamp (slope / 12, 1, maxStages) : 1; }

// A cut of n x 12 dB/oct is n biquads, Butterworth of order 2n; the last (sharpest) carries the resonance
inline double stageQ (int type, int n, int k, double q)
{
    if (! isCut (type)) return q;
    const double s = 1.0 / (2.0 * std::cos ((2 * k + 1) * pi / (4.0 * n)));
    return k == n - 1 ? s * q / std::sqrt (0.5) : s;
}

inline Coefs coefs (int type, double freq, double gain, double q, double sr)
{
    const double f = std::min (std::max (freq, 1.0), sr * 0.4999), w = 2 * pi * f / sr, cs = std::cos (w), sn = std::sin (w);
    const double A = std::pow (10.0, gain / 40), aQ = sn / (2 * q), rA = sn * std::sqrt (2.0) * std::sqrt (A);
    double b0, b1, b2, a0, a1, a2;
    switch (type)
    {
        case highcut:   b0 = (1 - cs) / 2; b1 = 1 - cs;    b2 = b0; a0 = 1 + aQ; a1 = -2 * cs; a2 = 1 - aQ; break;
        case lowcut:    b0 = (1 + cs) / 2; b1 = -(1 + cs); b2 = b0; a0 = 1 + aQ; a1 = -2 * cs; a2 = 1 - aQ; break;
        case bandpass:  b0 = aQ; b1 = 0; b2 = -aQ;                  a0 = 1 + aQ; a1 = -2 * cs; a2 = 1 - aQ; break;
        case notch:     b0 = 1; b1 = -2 * cs; b2 = 1;               a0 = 1 + aQ; a1 = -2 * cs; a2 = 1 - aQ; break;
        case lowshelf:
            b0 = A * ((A + 1) - (A - 1) * cs + rA); b1 = 2 * A * ((A - 1) - (A + 1) * cs); b2 = A * ((A + 1) - (A - 1) * cs - rA);
            a0 = (A + 1) + (A - 1) * cs + rA;       a1 = -2 * ((A - 1) + (A + 1) * cs);    a2 = (A + 1) + (A - 1) * cs - rA; break;
        case highshelf:
            b0 = A * ((A + 1) + (A - 1) * cs + rA); b1 = -2 * A * ((A - 1) + (A + 1) * cs); b2 = A * ((A + 1) + (A - 1) * cs - rA);
            a0 = (A + 1) - (A - 1) * cs + rA;       a1 = 2 * ((A - 1) - (A + 1) * cs);      a2 = (A + 1) - (A - 1) * cs - rA; break;
        default:        b0 = 1 + aQ * A; b1 = -2 * cs; b2 = 1 - aQ * A; a0 = 1 + aQ / A; a1 = -2 * cs; a2 = 1 - aQ / A; break;
    }
    return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
}

// |H|^2 at a frequency given as cos w and cos 2w (the caller keeps them, one pair a column)
inline double power (const Coefs& c, double c1, double c2)
{
    const double n = c.b0 * c.b0 + c.b1 * c.b1 + c.b2 * c.b2 + 2 * (c.b0 * c.b1 + c.b1 * c.b2) * c1 + 2 * c.b0 * c.b2 * c2;
    const double d = 1 + c.a1 * c.a1 + c.a2 * c.a2 + 2 * (c.a1 + c.a1 * c.a2) * c1 + 2 * c.a2 * c2;
    return std::max (1e-30, n / std::max (1e-30, d));
}
}
