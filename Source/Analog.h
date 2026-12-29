// Groove EQ. Copyright (C) 2026 Funky New Media
// SPDX-License-Identifier: AGPL-3.0-only
// Free software, with no warranty: see LICENSE.
// THE ANALOG STYLES' CURVES. Each band is worked out as the analog circuit it stands for, H(s), and then turned into a
// digital filter that has that circuit's own level at 0 Hz, at its frequency and at the very top, and runs at twice the
// sample rate besides (Engine.h). So a bell at 12 kHz is as wide as one at 1 kHz, where the clean EQ's (Eq.h, as in a browser) narrows as it nears the top.
#pragma once
#include "Eq.h"

namespace eq
{
enum Model { clean, vacuum, iron, impact, edge, numModels };

struct Style
{
    const char *name, *line;    // the key, and what the panel says of it
    // DRIVE: how it bends (Shape), how early, how lopsided (even harmonics), and which end of the spectrum bends first
    int shape; double push, bias;
    double lean, leanHz;        // dB more into the bend below leanHz; negative: above it
};
enum Shape { none, soft, round, firm, hard };
inline const Style styles[numModels] = {
    { "CLEAN",  "The digital EQ: exact curves, no colour, no delay", none, 1, 0, 0, 100 },
    { "VACUUM", "Passive curves into tubes. LO SHELF can boost and cut at once", soft, 1.0, 0.30, 4, 110 },
    { "IRON",   "Coils and transformers. Warm, wide, and thick in the lows when driven", round, 1.0, 0.14, 10, 140 },
    { "IMPACT", "Discrete and punchy. Small moves are broad, big ones focus themselves", firm, 1.4, 0.10, 3, 150 },
    { "EDGE",   "The big console. Tight, exact bells, and shelves that dip before they lift", hard, 1.6, 0, -4, 3000 },
};

inline bool hasAtten (int model, int type) { return model == vacuum && type == lowshelf; }

// H(s) = (n0 + n1 s + n2 s^2) / (d0 + d1 s + d2 s^2), s in units of the band's own frequency
struct Proto
{
    double n0, n1, n2, d0, d1, d2;
    double power (double w) const
    {
        const double nr = n0 - n2 * w * w, ni = n1 * w, dr = d0 - d2 * w * w, di = d1 * w;
        return (nr * nr + ni * ni) / std::max (1e-300, dr * dr + di * di);
    }
};

// VACUUM's low end: one passive divider that holds both controls. A series resistor K feeds a resistor of 1 to ground. The
// boost pot sits under the 1, with a capacitor across it; the cut pot sits after the K, with its own. At low frequencies the
// capacitors stop conducting and the pots come into play. They let go at different frequencies (the published values put the
// boost's corner at half the marked frequency, the cut's at the mark itself, each with its pot full up), so boost and cut
// together do not cancel: the bottom stays up, and a dip opens above it.
inline Proto passiveLow (double boost, double cut)
{
    const double G = std::pow (10.0, boost / 20), D = std::pow (10.0, cut / 20);
    const double K = std::max (10.0, 1.5 * G);                                  // 10 in the original, which stops at about 15 dB
    const double Rb = (1 + K) * (G - 1) / (1 + K - G), Ra = (1 + K) * (D - 1);  // the pots, as each gives its own dB alone
    const double b = Rb / (10 * 0.49), a = Ra / 100, k = 1 + K;                 // R x C
    return { k * (1 + Rb), k * (a * (1 + Rb) + b), k * a * b, k + Rb + Ra, k * (a + b) + Rb * a + Ra * b, k * a * b };
}

// How a shelf turns. 0: first order, 6 dB an octave. Over 0.71 it overshoots: a small dip before the lift
inline double shelfQ (int model, int type)
{
    switch (model)
    {
        case iron: return type == lowshelf ? 1.0 : 0;   // a firm low end with a little dip above it, and a wide open top
        case impact: return 0.55;                        // gentle turns, no dip
        case edge: return 1.1;                           // steep, with a dip before the lift at both ends
        default:   return 0;
    }
}

// A bell's Q, from its dial. Boost and cut are always each other's mirror
inline double bellQ (int model, double freq, double gain, double q)
{
    const double A = std::pow (10.0, std::abs (gain) / 40);
    switch (model)
    {
        // A coil's own Q falls with its frequency: wider still in the lows. Not followed up the other way: from 1 kHz the width stays
        case iron: return 0.75 * q * std::clamp (std::pow (freq / 1000, 0.15), 0.7, 1.0);
        // The more gain, the narrower: from less than half the dial's Q for a touch, to all of it at 11 dB, and on to 1.4 times
        case impact: return q * (0.4 + 0.054 * std::min (std::abs (gain), 18.0));
        case edge: return q;                             // the dial's own, whatever the gain
        // VACUUM's bell is a coil and a capacitor added to the straight signal: the resonance keeps its width whatever the
        // gain, so a big boost is broad
        default:   return q / A;
    }
}

inline Proto proto (int model, int type, double freq, double gain, double atten, double q)
{
    const double A = std::pow (10.0, gain / 40);
    switch (type)
    {
        case highcut:  return { 1, 0, 0, 1, 1 / q, 1 };
        case lowcut:   return { 0, 0, 1, 1, 1 / q, 1 };
        case bandpass: return { 0, 1 / q, 0, 1, 1 / q, 1 };
        case notch:    return { 1, 0, 1, 1, 1 / q, 1 };
        case lowshelf:
        {
            if (model == vacuum) return passiveLow (std::max (gain, 0.0), atten + std::max (-gain, 0.0));
            const double s = shelfQ (model, type);
            if (s <= 0) return { A, 1, 0, 1 / A, 1, 0 };
            return { A * A, A * std::sqrt (A) / s, A, 1, std::sqrt (A) / s, A };
        }
        case highshelf:
        {
            const double s = shelfQ (model, type);
            if (s <= 0) return { 1, A, 0, 1, 1 / A, 0 };
            return { A, A * std::sqrt (A) / s, A * A, A, std::sqrt (A) / s, 1 };
        }
        default: break;
    }
    const double Q = bellQ (model, freq, gain, q);
    return { 1, A / Q, 1, 1, 1 / (A * Q), 1 };
}

// A cut's sharpest stage, by style: VACUUM's gives way early, IRON's coil holds on and bumps a little
inline double knee (int model) { return model == vacuum ? 0.8 : model == iron ? 1.2 : 1; }

// The digital filter with the circuit's own poles, and its level at three frequencies (after M. Vicanek, "Matched Second
// Order Digital Filters", 2016). w: the band's frequency, in radians a sample
inline Coefs matched (const Proto& p, double w)
{
    if (p.d1 == 0 && p.d2 == 0) { Coefs same; same.b0 = p.n0 / p.d0; return same; }
    double a1, a2;
    if (const double disc = p.d1 * p.d1 - 4 * p.d0 * p.d2; disc >= 0)
    {
        const double h = -0.5 * (p.d1 + std::sqrt (disc)), e1 = p.d2 > 0 ? std::exp (h / p.d2 * w) : 0.0, e2 = std::exp (p.d0 / h * w);
        a1 = -(e1 + e2); a2 = e1 * e2;
    }
    else
    {
        const double r = std::exp (-p.d1 / (2 * p.d2) * w);
        a1 = -2 * r * std::cos (std::sqrt (-disc) / (2 * p.d2) * w); a2 = r * r;
    }
    const double A0 = (1 + a1 + a2) * (1 + a1 + a2), A1 = (1 - a1 + a2) * (1 - a1 + a2), A2 = -4 * a2;
    const double wm = std::min (w, 0.93 * pi), f1 = std::sin (wm / 2) * std::sin (wm / 2), f0 = 1 - f1, f2 = 4 * f0 * f1;
    const double there = p.power (wm / w) * (A0 * f0 + A1 * f1 + A2 * f2);
    double b0, b1, b2;
    if (p.n0 == 0 && p.n2 == 0)                                                            // a band-pass: midway between its slope at 0 Hz and its level at the top
    {
        const double B1 = std::sqrt (p.n1 * p.n1 / (p.d0 * p.d0) * A0 * 4 / (w * w) * p.power (pi / w) * A1), B2 = (there - B1 * f1) / f2, r = std::sqrt (B1);
        b0 = 0.5 * (r / 2 + std::sqrt (std::max (0.0, B1 / 4 + B2))); b1 = -r / 2; b2 = -B2 / (4 * b0);
    }
    else if (p.n0 == 0 && p.n1 == 0) { b0 = b2 = std::sqrt (there) / (4 * f1); b1 = -2 * b0; }   // a low cut: both zeros stay at 0 Hz
    else if (p.n1 == 0 && p.n2 > 0)                                                        // a notch: its zero stays exactly on it
    {
        b0 = b2 = std::sqrt (p.power (0) * A0) / (4 * std::sin (w / 2) * std::sin (w / 2)); b1 = -2 * std::cos (w) * b0;
    }
    else
    {
        const double B0 = p.power (0) * A0, B1 = p.power (pi / w) * A1, B2 = (there - B0 * f0 - B1 * f1) / f2;
        const double s0 = std::sqrt (B0), s1 = std::sqrt (B1), W = 0.5 * (s0 + s1);
        b0 = 0.5 * (W + std::sqrt (std::max (0.0, W * W + B2))); b1 = 0.5 * (s0 - s1); b2 = -B2 / (4 * b0);
    }
    return { b0, b1, b2, a1, a2 };
}

// One stage of a band, in any style: what the audio runs and the graph draws. sr: the rate it runs at, twice the host's in a style
inline Coefs design (int model, int type, double freq, double gain, double atten, double q, int stages, int k, double sr)
{
    double s = stageQ (type, stages, k, q);
    if (model == clean) return coefs (type, freq, gain, s, sr);
    if (isCut (type) && k == stages - 1) s *= knee (model);
    const double f = std::min (std::max (freq, 1.0), sr * 0.4999);
    const double w = 2 * pi * f / sr;
    if (type != bell || gain >= 0) return matched (proto (model, type, f, gain, atten, s), w);
    const auto c = matched (proto (model, type, f, -gain, 0, s), w);   // a bell's cut undoes its boost, exactly
    return { 1 / c.b0, c.a1 / c.b0, c.a2 / c.b0, c.b1 / c.b0, c.b2 / c.b0 };
}
}
