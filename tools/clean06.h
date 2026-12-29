// Groove EQ. Copyright (C) 2026 Funky New Media
// SPDX-License-Identifier: AGPL-3.0-only
// Free software, with no warranty: see LICENSE.
// THE CLEAN EQ AS 0.6 HAD IT, kept word for word. `eqtool clean` runs CLEAN beside it and wants the same samples, to the bit.
// Do not mend or tidy it: it is the yardstick.
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <utility>

namespace eq06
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

struct Clean06
{
    std::array<eq06::Band, eq06::maxBands> want; double out = 0, sr = 48000;
    struct Live   // a band as it sounds now: its values glide to the parameters'
    {
        bool active = false;
        int type = -1, stages = 0;
        double freq = 0, gain = 0, q = 0;
        std::array<eq06::Coefs, eq06::maxStages> c;
        double z[eq06::maxStages][2][2] = {};
    };
    std::array<Live, eq06::maxBands> live; double trim = 1; bool fresh = true;

    void run (juce::AudioBuffer<float>& buf, int chans, int n)
    {
    
        // Started here rather than in prepareToPlay: a host may deliver its settings only with the first block
        const bool start = std::exchange (fresh, false);

        constexpr int chunk = 32;
        const double glide = 1.0 - std::exp (-chunk / (sr * 0.015));   // 15 ms
        const double trimTo = std::pow (10.0, out / 20.0);
        if (start) { live.fill ({}); trim = trimTo; }


        for (int at = 0; at < n; at += chunk)
        {
            const int len = juce::jmin (chunk, n - at);
            for (size_t i = 0; i < live.size(); ++i)
            {
                auto& L = live[i]; const auto& b = want[i];
                if (! b.used || ! b.on) { L.active = false; continue; }
                const int stages = eq06::numStages (b.type, b.slope);
                bool moved = false;
                if (! L.active || L.type != b.type || L.stages != stages)   // a new shape: straight in, from silence
                {
                    L = {}; L.active = true; L.type = b.type; L.stages = stages;
                    L.freq = b.freq; L.gain = b.gain; L.q = b.q; moved = true;
                }
                else
                {
                    auto go = [&] (double& v, double to)
                    {
                        if (v == to) return;
                        v += (to - v) * glide; if (std::abs (to - v) < 1e-5 * std::max (1.0, std::abs (to))) v = to;
                        moved = true;
                    };
                    go (L.freq, b.freq); go (L.gain, b.gain); go (L.q, b.q);
                }
                if (moved)
                    for (int k = 0; k < stages; ++k)
                        L.c[(size_t) k] = eq06::coefs (L.type, L.freq, L.gain, eq06::stageQ (L.type, stages, k, L.q), sr);
            }

            const double t0 = trim;
            trim += (trimTo - trim) * glide; if (std::abs (trimTo - trim) < 1e-7) trim = trimTo;
            for (int ch = 0; ch < chans; ++ch)
            {
                auto* d = buf.getWritePointer (ch, at);
                double x[chunk];
                for (int i = 0; i < len; ++i) x[i] = d[i];
                for (auto& L : live)
                    if (L.active)
                        for (int k = 0; k < L.stages; ++k)
                        {
                            const auto f = L.c[(size_t) k];
                            double z1 = L.z[k][ch][0], z2 = L.z[k][ch][1];
                            for (int i = 0; i < len; ++i)
                            {
                                const double in = x[i], y = f.b0 * in + z1;
                                z1 = f.b1 * in - f.a1 * y + z2; z2 = f.b2 * in - f.a2 * y;
                                x[i] = y;
                            }
                            L.z[k][ch][0] = z1; L.z[k][ch][1] = z2;
                        }
                for (int i = 0; i < len; ++i) d[i] = (float) (x[i] * (t0 + (trim - t0) * (i + 1) / len));
            }
        }
    }

};
