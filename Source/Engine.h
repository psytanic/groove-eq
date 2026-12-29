// Groove EQ. Copyright (C) 2026 Funky New Media
// SPDX-License-Identifier: AGPL-3.0-only
// Free software, with no warranty: see LICENSE.
// THE SOUND, one style of it: the bands, then DRIVE, MIX and OUTPUT.
//   CLEAN      the bands and OUTPUT. No delay, and nothing else touches the signal
//   a style    in -> bands -> DRIVE -> level match -> MIX with the input -> OUTPUT, all `delayOf` samples late.
//              The bands run at twice the sample rate, where their curves have room, and DRIVE at four times. Only what they
//              CHANGE comes back down, to be added to the input: so with nothing set, the input comes out, to the bit
#pragma once
#include <array>
#include <cstring>
#include "Analog.h"

namespace eq
{
constexpr int chunk = 32;      // the settings glide in steps this long

struct Settings
{
    int model = clean;
    bool power = true, match = true;
    std::array<Band, maxBands> bands;
    double trim = 1, drive = 0, mix = 1;   // OUTPUT as a gain; DRIVE and MIX, 0 to 1
};

// ---- twice the sample rate, and back ----
// A linear-phase half-band filter of 4M-1 taps: every second tap is zero but the middle one, which is a plain delay
template <int M> struct Halfband
{
    static constexpr int taps = 2 * M;            // the ones that count
    static const std::array<double, taps>& table()
    {
        static const auto t = []
        {
            std::array<double, taps> h {}; double sum = 0;
            const auto bessel = [] (double x) { double s = 1, v = 1; for (int k = 1; k < 40; ++k) { v *= x / (2 * k) * x / (2 * k); s += v; } return s; };
            for (int i = 0; i < taps; ++i)
            {
                const double d = 2 * i - (2 * M - 1), r = d / (2 * M);   // samples from the middle
                h[(size_t) i] = std::sin (pi * d / 2) / (pi * d) * bessel (9 * std::sqrt (1 - r * r)) / bessel (9);   // Kaiser: 90 dB down
                sum += h[(size_t) i];
            }
            for (auto& v : h) v *= 0.5 / sum;
            return h;
        }();
        return t;
    }
    // Only the taps' own branch: the newest sample last
    struct Line
    {
        double z[2 * taps] = {}; int at = 0;
        double run (double x, const std::array<double, taps>& h)
        {
            z[at] = z[at + taps] = x; at = at + 1 == taps ? 0 : at + 1;
            const double* p = z + at; double s0 = 0, s1 = 0;
            for (int i = 0; i < taps; i += 2) { s0 += p[i] * h[(size_t) i]; s1 += p[i + 1] * h[(size_t) i + 1]; }
            return s0 + s1;
        }
        double back (int n) const { return z[at + taps - 1 - n]; }   // the sample n before the newest
    };
    Line up, down; double mid[M + 1] = {}; int midAt = 0;

    void raise (const double* x, double* y, int n)
    {
        const auto& h = table();
        for (int i = 0; i < n; ++i) { y[2 * i] = 2 * up.run (x[i], h); y[2 * i + 1] = up.back (M - 1); }
    }
    void lower (const double* x, double* y, int n)   // n: how many come out
    {
        const auto& h = table();
        for (int i = 0; i < n; ++i)
        {
            const double a = down.run (x[2 * i], h);
            y[i] = a + 0.5 * mid[midAt];                      // the odd sample from M before
            mid[midAt] = x[2 * i + 1]; midAt = midAt + 1 == M ? 0 : midAt + 1;
        }
    }
};

inline bool twice (double sr) { return sr > 50000; }   // there DRIVE too runs at twice the rate, which is enough
inline int delayOf (int model, double sr) { return model == clean ? 0 : twice (sr) ? 39 : 44; }

// ---- DRIVE ----
// f(u): straight through the middle, slope 1, and bending from about |u| = 1
inline double bend (int shape, double u)
{
    switch (shape)
    {
        case soft: return u / std::sqrt (1 + u * u);
        case round: return std::tanh (u);
        case firm: return u / std::sqrt (std::sqrt (1 + u * u * u * u));
        case hard: { const double v = u * u * u * u; return u / std::sqrt (std::sqrt (std::sqrt (1 + v * v))); }
        default:   return u;
    }
}
inline double slope (int shape, double u)
{
    const double h = 1e-4;
    return shape == none ? 1 : (bend (shape, u + h) - bend (shape, u - h)) / (2 * h);
}
struct Bend   // with the style's bias: lopsided, but still 0 at 0 and slope 1
{
    int shape = none; double bias = 0, zero = 0, fix = 1;
    explicit Bend (const Style& s) : shape (s.shape), bias (s.bias), zero (bend (s.shape, s.bias)), fix (1 / slope (s.shape, s.bias)) {}
    double operator() (double u) const { return (bend (shape, u + bias) - zero) * fix; }
};

// DRIVE's dial as a gain into the bend. 0: none at all, so the bend is never reached; a quarter, 6 dB under; half, 6 over; full, 23
inline double pushOf (double drive) { return drive <= 0 ? 0 : (std::pow (10.0, 1.2 * drive) - 1) * std::sqrt (drive); }

struct Tilt   // a first-order shelf, and its exact opposite
{
    double b0 = 1, b1 = 0, a1 = 0;
    void set (double dB, double hz, double sr)
    {
        const double g = std::pow (10.0, std::abs (dB) / 20), k = std::tan (pi * hz / sr);
        a1 = (k - 1) / (1 + k);
        if (dB >= 0) { b0 = (1 + g * k) / (1 + k); b1 = (g * k - 1) / (1 + k); }
        else         { b0 = (g + k) / (1 + k);     b1 = (k - g) / (1 + k); }
    }
};

struct Drive   // one channel, at twice the rate, in place. It comes out 10 samples late where it goes up to four times
{
    static constexpr int late = 10;
    Halfband<5> second; double wait[late] = {}; int at = 0;
    double xz = 0, yz = 0, wz = 0, vz = 0, pad = 0, dcIn = 0, dcOut = 0;

    void straight (double* x, int n) { for (int i = 0; i < n; ++i) { std::swap (x[i], wait[at]); at = at + 1 == late ? 0 : at + 1; } }

    double run (double* x, int n, const Bend& f, const Tilt& t, bool four, double g0, double g1, double dcKeep)
    {
        double add[2 * chunk], b[4 * chunk]; double* v = add; int m = n;
        if (four) { second.raise (x, b, n); v = b; m = 2 * n; } else std::memcpy (add, x, sizeof (double) * (size_t) n);
        double top = 0;
        for (int i = 0; i < m; ++i)
        {
            const double g = std::max (1e-9, g0 + (g1 - g0) * (i + 1) / m), in = v[i];
            const double e = t.b0 * in + t.b1 * xz - t.a1 * yz; xz = in; yz = e;           // lean on one end of the spectrum
            top = std::max (top, std::abs (g * e));
            const double w = f (g * e) / g;
            const double o = (w + t.a1 * wz - t.b1 * vz) / t.b0; wz = w; vz = o;           // and stand up again
            v[i] = o - in;
        }
        if (four) { second.lower (b, add, n); for (int i = 0; i < n; ++i) std::swap (add[i], pad); straight (x, n); }   // pad: 9 samples late becomes 10
        for (int i = 0; i < n; ++i) { const double y = add[i] - dcIn + dcKeep * dcOut; dcIn = add[i]; dcOut = y; x[i] += y; }   // lopsided makes DC: out
        return top;
    }
};

// ---- the level match: loudness into DRIVE against loudness out of it ----
struct Loud   // the ear's weighting (ITU-R BS.1770), one channel; gives the power of what went through
{
    double z[2][2] = {};
    struct Filter { Coefs c[2]; };
    static Filter at (double sr)
    {
        Filter f;
        {
            const double K = std::tan (pi * 1681.974450955533 / sr), Q = 0.7071752369554196, Vh = std::pow (10.0, 3.999843853973347 / 20), Vb = std::pow (Vh, 0.4996667741545416), a0 = 1 + K / Q + K * K;
            f.c[0] = { (Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0 };
        }
        const double K = std::tan (pi * 38.13547087602444 / sr), Q = 0.5003270373238773, a0 = 1 + K / Q + K * K;
        f.c[1] = { 1, -2, 1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0 };
        return f;
    }
    double run (const double* x, int n, const Filter& f)
    {
        double p = 0;
        for (int i = 0; i < n; ++i)
        {
            double v = x[i];
            for (int k = 0; k < 2; ++k)
            {
                const auto& c = f.c[k]; const double y = c.b0 * v + z[k][0];
                z[k][0] = c.b1 * v - c.a1 * y + z[k][1]; z[k][1] = c.b2 * v - c.a2 * y; v = y;
            }
            p += v * v;
        }
        return p;
    }
};

// What the bend does to the level of a typical mix (-18 dBFS, its peaks spread like noise's): the first guess, before anything is heard
inline double guess (const Bend& f, double g)
{
    if (g <= 1e-9) return 1;
    double sum = 0, mean = 0, all = 0;
    for (int i = -16; i <= 16; ++i)
    {
        const double x = i / 4.0, p = std::exp (-x * x / 2), y = f (g * 0.126 * x) / (g * 0.126);
        all += p; mean += p * y; sum += p * y * y;
    }
    return std::sqrt (std::max (1e-12, sum / all - mean / all * mean / all));
}

// ---- one style, sounding ----
class Engine
{
public:
    void start (const Settings& s, double newRate)   // at the settings, not gliding to them
    {
        *this = Engine(); sr = newRate; model = s.model; power = s.power; delay = delayOf (model, sr);
        const auto& style = styles[model];
        rate = model == clean ? sr : 2 * sr;
        f = Bend (style); four = ! twice (sr); tilt.set (style.lean, style.leanHz, sr * (four ? 4 : 2)); weigh = Loud::at (rate);
        dcKeep = std::exp (-2 * pi * 5 / rate);
        trim = s.trim; push = pushTo (s); mix = s.mix; expect = guess (f, push); level = levelTo (s);
        for (size_t i = 0; i < strips.size(); ++i) { auto& v = strips[i].v[0]; begin (v, s.bands[i]); }
    }
    bool is (const Settings& s, double r) const { return model == s.model && power == s.power && sr == r; }

    // It keeps the style and ON it was started with, whatever `s` says of them (Processor::run crosses over to another Engine).
    // x: up to `chunk` samples a channel, in place. Gives DRIVE's level: 1 is where the bend begins
    double run (double (*x)[chunk], int chans, int n, const Settings& s)
    {
        const double glide = 1.0 - std::exp (-chunk / (sr * 0.015));   // 15 ms
        double dry[2][chunk];
        if (delay > 0) for (int ch = 0; ch < chans; ++ch) { std::memcpy (dry[ch], x[ch], sizeof (double) * (size_t) n); late (dry, ch, n); }
        double top = 0;
        if (! power) { if (delay > 0) for (int ch = 0; ch < chans; ++ch) std::memcpy (x[ch], dry[ch], sizeof (double) * (size_t) n); }
        else
        {
            if (model == clean) { double* const all[2] = { x[0], x[1] }; for (size_t i = 0; i < strips.size(); ++i) band (strips[i], s.bands[i], all, chans, n, glide); }
            else top = analog (x, dry, chans, n, s, glide);
            const double t0 = trim;
            trim += (s.trim - trim) * glide; if (std::abs (s.trim - trim) < 1e-7) trim = s.trim;
            for (int ch = 0; ch < chans; ++ch) for (int i = 0; i < n; ++i) x[ch][i] = x[ch][i] * (t0 + (trim - t0) * (i + 1) / n);
        }
        at = (at + n) & (ring - 1);
        return top;
    }

private:
    struct Voice   // a band as it sounds now: its values glide to the settings'
    {
        bool active = false;
        int type = -1, stages = 0;
        double freq = 0, gain = 0, q = 0, atten = 0;
        std::array<Coefs, maxStages> c;
        double z[maxStages][2][2] = {};
    };
    struct Strip { Voice v[2]; int now = 0; double fade = -1; };   // fade: from `now` to the other, 0 to 1; -1 when there is none

    static int stagesOf (const Band& b) { return numStages (b.type, b.slope); }
    static bool same (const Voice& v, const Band& b)
    {
        const bool sounds = b.used && b.on;
        return v.active == sounds && (! sounds || (v.type == b.type && v.stages == stagesOf (b)));
    }
    void shape (Voice& v) const
    {
        for (int k = 0; k < v.stages; ++k) v.c[(size_t) k] = design (model, v.type, v.freq, v.gain, v.atten, v.q, v.stages, k, rate);
    }
    void begin (Voice& v, const Band& b) const
    {
        v = {}; if (! b.used || ! b.on) return;
        v.active = true; v.type = b.type; v.stages = stagesOf (b); v.freq = b.freq; v.gain = b.gain; v.q = b.q; v.atten = b.atten; shape (v);
    }
    static void filter (Voice& v, double* x, int ch, int n)
    {
        if (v.active)
            for (int k = 0; k < v.stages; ++k)
            {
                const auto f = v.c[(size_t) k];
                double z1 = v.z[k][ch][0], z2 = v.z[k][ch][1];
                for (int i = 0; i < n; ++i)
                {
                    const double in = x[i], y = f.b0 * in + z1;
                    z1 = f.b1 * in - f.a1 * y + z2; z2 = f.b2 * in - f.a2 * y;
                    x[i] = y;
                }
                v.z[k][ch][0] = z1; v.z[k][ch][1] = z2;
            }
    }
    // A band switched on or off, or given another shape, crosses over in 12 ms: the old filter fades out as the new one fades in
    void band (Strip& s, const Band& b, double* const* x, int chans, int n, double glide) const
    {
        if (s.fade < 0 && ! same (s.v[s.now], b)) { begin (s.v[1 - s.now], b); s.fade = 0; }
        auto& v = s.fade < 0 ? s.v[s.now] : s.v[1 - s.now];
        if (v.active && same (v, b))
        {
            bool moved = false;
            auto go = [&] (double& now, double to)
            {
                if (now == to) return;
                now += (to - now) * glide; if (std::abs (to - now) < 1e-5 * std::max (1.0, std::abs (to))) now = to;
                moved = true;
            };
            go (v.freq, b.freq); go (v.gain, b.gain); go (v.q, b.q); go (v.atten, b.atten);
            if (moved) shape (v);
        }
        if (s.fade < 0) { for (int ch = 0; ch < chans; ++ch) filter (v, x[ch], ch, n); return; }
        const double step = 1 / (0.012 * rate);
        for (int ch = 0; ch < chans; ++ch)
        {
            double old[2 * chunk]; std::memcpy (old, x[ch], sizeof (double) * (size_t) n);
            filter (s.v[s.now], old, ch, n); filter (v, x[ch], ch, n);
            for (int i = 0; i < n; ++i) { const double t = std::min (1.0, s.fade + step * (i + 1)); x[ch][i] = old[i] + (x[ch][i] - old[i]) * t * t * (3 - 2 * t); }
        }
        s.fade += step * n;
        if (s.fade >= 1) { s.v[s.now] = {}; s.now = 1 - s.now; s.fade = -1; }
    }

    double pushTo (const Settings& s) const { return pushOf (s.drive) * styles[model].push; }
    double levelTo (const Settings& s) const   // matched: as loud as with no DRIVE. Not matched: DRIVE pushes the level up, as turning up a preamp does
    {
        if (push <= 0) return 1;
        return s.match ? std::clamp (std::exp (lost) / expect, 0.25, 32.0) : 1 + push / styles[model].push;
    }

    double analog (double (*x)[chunk], double (*dry)[chunk], int chans, int n, const Settings& s, double glide)
    {
        double top = 0, wide[2][2 * chunk], was[2][2 * chunk]; const int n2 = 2 * n;
        for (int ch = 0; ch < chans; ++ch)
        {
            half[(size_t) ch].raise (x[ch], wide[ch], n); std::memcpy (was[ch], wide[ch], sizeof (double) * (size_t) n2);
            if (four) before[(size_t) ch].straight (was[ch], n2);
        }
        double* const all[2] = { wide[0], wide[1] };
        for (size_t i = 0; i < strips.size(); ++i) band (strips[i], s.bands[i], all, chans, n2, glide);

        const double p0 = push, l0 = level, m0 = mix, to = pushTo (s);
        push += (to - push) * glide; if (std::abs (to - push) < 1e-5) push = to;
        if (p0 > 0 || push > 0)
        {
            if (push != p0) expect = guess (f, push);
            double in = 0, out = 0;
            for (int ch = 0; ch < chans; ++ch)
            {
                in += ears[(size_t) ch][0].run (wide[ch], n2, weigh);
                top = std::max (top, drive[(size_t) ch].run (wide[ch], n2, f, tilt, four, p0, push, dcKeep));
                out += ears[(size_t) ch][1].run (wide[ch], n2, weigh);
            }
            in /= n2 * chans; out /= n2 * chans;
            if (in > 1e-6 && push == p0)   // below -60 dB, or while DRIVE moves, it keeps what it has learned
            {
                // The loudness of the last moment, in and out; and their DIFFERENCE over the last second or so. Not one long average
                // of each: a loud part would outweigh the quiet one after it, and hold that up for many seconds
                heard = std::min (heard + n, sr);
                const double k = n / (std::min (heard, 0.15 * sr) + 0.02 * sr);
                heardIn += (in - heardIn) * k; heardOut += (out / (expect * expect) - heardOut) * k;
                lost += (0.5 * std::log (heardIn / heardOut) - lost) * n / (heard + 0.05 * sr);
            }
        }
        else if (four) for (int ch = 0; ch < chans; ++ch) drive[(size_t) ch].straight (wide[ch], n2);
        for (int ch = 0; ch < chans; ++ch)
        {
            double add[chunk];
            for (int i = 0; i < n2; ++i) wide[ch][i] -= was[ch][i];
            half[(size_t) ch].lower (wide[ch], add, n);
            for (int i = 0; i < n; ++i) x[ch][i] = dry[ch][i] + add[i];
        }
        const double target = levelTo (s);
        level += (target - level) * glide; if (std::abs (target - level) < 1e-6) level = target;
        mix += (s.mix - mix) * glide; if (std::abs (s.mix - mix) < 1e-6) mix = s.mix;
        if (l0 != 1 || level != 1) for (int ch = 0; ch < chans; ++ch) for (int i = 0; i < n; ++i) x[ch][i] *= l0 + (level - l0) * (i + 1) / n;
        if (m0 != 1 || mix != 1)
            for (int ch = 0; ch < chans; ++ch)
                for (int i = 0; i < n; ++i) { const double m = m0 + (mix - m0) * (i + 1) / n; x[ch][i] = dry[ch][i] + (x[ch][i] - dry[ch][i]) * m; }
        return top;
    }

    // `delay` samples late, in place
    static constexpr int ring = 128;
    void late (double (*x)[chunk], int ch, int n)
    {
        auto& z = wait[(size_t) ch];
        for (int i = 0; i < n; ++i) { z[(size_t) ((at + i) & (ring - 1))] = x[ch][i]; x[ch][i] = z[(size_t) ((at + i - delay) & (ring - 1))]; }
    }

    static constexpr double typical = 0.126 * 0.126;
    int model = clean, delay = 0, at = 0;
    bool power = true, four = false;
    double sr = 44100, rate = 44100, trim = 1, push = 0, mix = 1, level = 1, expect = 1, dcKeep = 1;
    double heard = 0, heardIn = typical, heardOut = typical, lost = 0;   // heardOut and `lost` are beside the guess, so the guess can move with the dial
    std::array<Strip, maxBands> strips;
    Bend f { styles[clean] };
    Tilt tilt;
    std::array<Halfband<20>, 2> half;
    std::array<Drive, 2> drive, before;        // before: only its wait, for the signal without the bands
    std::array<std::array<Loud, 2>, 2> ears;   // for each channel: before DRIVE, and after
    Loud::Filter weigh;
    std::array<std::array<double, ring>, 2> wait {};
};
}
