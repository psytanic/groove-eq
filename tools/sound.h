// Groove EQ. Copyright (C) 2026 Funky New Media
// SPDX-License-Identifier: AGPL-3.0-only
// Free software, with no warranty: see LICENSE.
// The checks on the sound: `eqtool clean`, `eqtool styles`, `eqtool drive`, `eqtool fades`. Each prints what it measured.
#pragma once
#include "clean06.h"
#include <complex>
#include <functional>
#include <iostream>

using namespace juce;
using Signal = std::vector<float>;

static void put (RangedAudioParameter* p, double v) { p->setValueNotifyingHost (p->convertTo0to1 ((float) v)); }
static void put (Processor& p, int i, int type, double f, double g, double q, int slope, double atten = 0)
{
    auto& s = p.slots[(size_t) i];
    put (s.type, type); put (s.freq, f); put (s.gain, g); put (s.q, q); put (s.slope, slope / 12 - 1); put (s.atten, atten); put (s.on, 1); put (s.used, 1);
}

struct Checks
{
    explicit Checks (const char* n) : name (n) {}
    void ok (bool b, const String& what) { if (! b) { ++bad; std::cout << "FAIL " << name << ": " << what << "\n"; } }
    int done (const String& said) { std::cout << name << ": " << (bad ? "FAILED" : "passed") << ". " << said << "\n"; return bad; }
    const char* name; int bad = 0;
};

static String num (double v, int places = 2) { return places > 0 ? String (v, places) : String (roundToInt (v)); }
static double toDb (double g) { return 20 * std::log10 (std::max (1e-15, g)); }
static Signal sine (double hz, double amp, int n, double sr = 48000) { Signal s ((size_t) n); for (int i = 0; i < n; ++i) s[(size_t) i] = (float) (amp * std::sin (2 * eq::pi * hz * i / sr)); return s; }
static Signal pink (double rms, int n, int seed = 1)   // about 3 dB down an octave, as music is
{
    Random r (seed); Signal s ((size_t) n); double a = 0, b = 0, c = 0, p = 0;
    for (auto& v : s) { const double w = r.nextDouble() * 2 - 1; a = 0.99765 * a + w * 0.0990460; b = 0.96300 * b + w * 0.2965164; c = 0.57000 * c + w * 1.0526913; v = (float) (a + b + c + w * 0.1848); p += (double) v * v; }
    const auto k = (float) (rms / std::sqrt (p / n)); for (auto& v : s) v *= k;
    return s;
}
static double rms (const Signal& s, int from, int to) { double p = 0; for (int i = from; i < to; ++i) p += (double) s[(size_t) i] * s[(size_t) i]; return std::sqrt (p / (to - from)); }
static double at (const Signal& s, double hz, int from, int to, double sr = 48000)   // the amplitude of one frequency (whole cycles, or nearly)
{
    std::complex<double> z; double w = 0;
    for (int i = from; i < to; ++i) { const double h = 0.5 - 0.5 * std::cos (2 * eq::pi * (i - from) / (to - from)); w += h; z += h * (double) s[(size_t) i] * std::polar (1.0, -2 * eq::pi * hz * i / sr); }
    return 2 * std::abs (z) / w;
}
// Through the plugin's own processBlock, the same in both channels; `each` is called before every block of 480
static Signal through (Processor& p, const Signal& in, double sr = 48000, std::function<void (int)> each = {})
{
    p.setPlayConfigDetails (2, 2, sr, 480); p.prepareToPlay (sr, 480);
    AudioBuffer<float> b (2, 480); MidiBuffer m; Signal out (in.size());
    for (int at0 = 0, k = 0; at0 < (int) in.size(); at0 += 480, ++k)
    {
        if (each) each (k);
        const int n = jmin (480, (int) in.size() - at0); b.setSize (2, n, false, false, true);
        for (int ch = 0; ch < 2; ++ch) b.copyFrom (ch, 0, in.data() + at0, n);
        p.processBlock (b, m);
        std::copy_n (b.getReadPointer (1), n, out.data() + at0);
    }
    return out;
}
static double level (Processor& p, double hz)   // dB at one frequency, its bands as set
{
    const int n = 1 << 16; Signal in ((size_t) n, 0.0f); in[0] = 1; const auto o = through (p, in);
    std::complex<double> z; for (int i = 0; i < n; ++i) z += (double) o[(size_t) i] * std::polar (1.0, -2 * eq::pi * hz * i / 48000);
    return toDb (std::abs (z));
}

// ---- CLEAN is what 0.6 was, to the bit, whatever the styles' own dials say ----
static int clean()
{
    Checks c ("clean"); int samples = 0, seed = 0;
    for (double sr : { 44100.0, 48000.0, 96000.0 }) for (int chans : { 1, 2 }) for (int set = 0; set < 5; ++set)
    {
        Processor p; Clean06 old; old.sr = sr; Random r (++seed);
        put (p.drive, 80); put (p.mix, 30); put (p.match, set & 1);   // not CLEAN's: they must do nothing
        auto band = [&] (int i, int type, double f, double g, double q, int slope) { put (p, i, type, f, g, q, slope, 7); };
        if (set == 1) { band (0, eq::lowcut, 60, 0, 0.7071, 24); band (1, eq::bell, 271, -8, 1.543, 24); band (2, eq::bell, 2500, 6, 2, 24); band (3, eq::highshelf, 9000, -5, 1, 24); put (p.output, 3); }
        if (set == 2) { band (0, eq::lowshelf, 80, 9, 1, 24); band (1, eq::notch, 900, 0, 6, 24); band (2, eq::highcut, 12000, 0, 2, 48); band (5, eq::bandpass, 700, 0, 0.3, 24); }
        if (set >= 3) { band (0, eq::bell, 80, 9, 1, 24); put (p.output, -7); }
        if (set == 4) put (p.power, 0);
        auto copy = [&]
        {
            for (int i = 0; i < eq::maxBands; ++i) { const auto b = p.band (i); auto& w = old.want[(size_t) i]; w.used = b.used; w.on = b.on; w.type = b.type; w.slope = b.slope; w.freq = b.freq; w.gain = b.gain; w.q = b.q; }
            old.out = Processor::real (p.output);
        };
        copy(); p.setPlayConfigDetails (chans, chans, sr, 500); p.prepareToPlay (sr, 500);
        c.ok (p.getLatencySamples() == 0, "it has no delay");
        AudioBuffer<float> b (chans, 500), o (chans, 500); MidiBuffer m; bool same = true;
        for (int k = 0; k < 120; ++k)
        {
            if (k == 40 && set >= 3) { put (p.slots[0].freq, 3000); put (p.slots[0].gain, -12); put (p.slots[0].q, 4); put (p.output, 5); copy(); }   // gliding
            for (int ch = 0; ch < chans; ++ch) for (int i = 0; i < 500; ++i) b.setSample (ch, i, r.nextFloat() - 0.5f);
            o.makeCopyOf (b); p.processBlock (b, m); if (set != 4) old.run (o, chans, 500);
            for (int ch = 0; ch < chans; ++ch) same = same && std::memcmp (b.getReadPointer (ch), o.getReadPointer (ch), 2000) == 0;
            samples += 500 * chans;
        }
        c.ok (same, "not the samples of 0.6 (rate " + num (sr, 0) + ", set " + String (set) + ")");
    }
    // a session saved by 0.6 knows none of 1.0's settings
    {
        Processor a, b; put (a, 0, eq::bell, 500, 5, 2, 24); put (a.output, -3);
        auto x = a.state.copyState().createXml();
        for (auto* e = x->getFirstChildElement(); e != nullptr;)
        {
            auto* next = e->getNextElement(); const auto id = e->getStringAttribute ("id");
            if (id == "model" || id == "drive" || id == "mix" || id == "match" || id.endsWith ("_atten")) x->removeChildElement (e, true);
            e = next;
        }
        MemoryBlock m; AudioProcessor::copyXmlToBinary (*x, m);
        put (b.style, 1); put (b.drive, 50); put (b.mix, 10);
        b.setStateInformation (m.getData(), (int) m.getSize());
        c.ok (b.model() == eq::clean && b.band (0).gain == 5 && std::abs (Processor::real (b.output) + 3) < 1e-4, "a session from 0.6 opens on CLEAN, with its bands");
        c.ok (Processor::real (b.drive) == 0 && Processor::real (b.mix) == 100, "and with DRIVE and MIX at rest");
    }
    // and one saved by this version comes back whole
    {
        Processor a, b; put (a.style, 1); put (a.drive, 37); put (a.mix, 62); put (a.match, 0); put (a, 2, eq::lowshelf, 60, 5, 1, 24, 6.5);
        MemoryBlock m; a.getStateInformation (m); b.setStateInformation (m.getData(), (int) m.getSize());
        c.ok (b.model() == 1 && Processor::real (b.drive) == 37 && Processor::real (b.mix) == 62 && b.match->getValue() < 0.5f && b.band (2).atten == 6.5, "a saved style comes back");
    }
    return c.done (String (samples) + " samples the same as 0.6's");
}

// ---- the styles' curves ----
static double width (Processor& p, double f, double gain)   // octaves between a bell's half-gain points; -1: it never comes down before the top
{
    auto side = [&] (double way) { double a = 0, b = 3; if (f * std::pow (2.0, way * b) > 23500) b = std::log2 (23500 / f); if (level (p, f * std::pow (2.0, way * b)) > gain / 2) return -1.0; for (int i = 0; i < 12; ++i) { const double m = (a + b) / 2; (level (p, f * std::pow (2.0, way * m)) > gain / 2 ? a : b) = m; } return a; };
    const double lo = side (-1), hi = side (1); return hi < 0 ? -1 : lo + hi;
}

static int styles()
{
    Checks c ("styles"); String said;
    // VACUUM's low shelf: boost and cut at once
    {
        auto low = [] (double gain, double atten, double hz) { Processor p; put (p.style, eq::vacuum); put (p, 0, eq::lowshelf, 60, gain, 1, 24, atten); return level (p, hz); };
        c.ok (std::abs (low (12, 0, 2) - 12) < 0.1 && std::abs (low (0, 10, 2) + 10) < 0.1, "each control alone gives its own dB at the bottom");
        const double bottom = low (12, 12, 30), dip = low (12, 12, 400), top = low (12, 12, 10000);
        c.ok (bottom > 1 && dip < -2 && std::abs (top) < 0.2, "both at once: a lift below, a dip above it, nothing at the top (" + num (bottom) + ", " + num (dip) + ", " + num (top) + ")");
        const double sum = low (12, 0, 30) + low (0, 12, 30);
        c.ok (bottom - sum > 1, "the two load each other: more than their sum");
        said << "VACUUM at 60 Hz, 12 up and 12 down: " << num (bottom, 1) << " dB at 30 Hz, " << num (dip, 1) << " at 400. ";
    }
    // bells keep their width near the top, where CLEAN's narrows
    for (int m = 0; m < eq::numModels; ++m)
    {
        Processor a, b; put (a.style, m); put (b.style, m); put (a, 0, eq::bell, 1000, 8, 2.5, 24); put (b, 0, eq::bell, 12000, 8, 2.5, 24);
        const double w1 = width (a, 1000, 8), w2 = width (b, 12000, 8), r = w2 / w1;
        said << eq::styles[m].name << "'s bell at 12k is " << num (100 * r, 0) << "% as wide as at 1k. ";
        c.ok (m == eq::clean ? r < 0.8 : r > 0.93 && r < 1.3, String (eq::styles[m].name) + "'s bell at 12 kHz against 1 kHz: " + num (r));
    }
    {   // IRON: a small dip above a low boost, and a coil that is wider in the lows
        auto of = [] (int type, double f, double hz) { Processor p; put (p.style, eq::iron); put (p, 0, type, f, 10, 1, 24); return level (p, hz); };
        double dip = 0; for (double hz = 100; hz < 1500; hz *= 1.12) dip = std::min (dip, of (eq::lowshelf, 80, hz));
        c.ok (dip < -0.2 && dip > -2, "IRON's low shelf dips a little above its lift: " + num (dip)); said << "IRON's shelf dips " << num (dip, 1) << " dB. ";
        c.ok (of (eq::bell, 200, 400) > of (eq::bell, 3200, 6400) + 0.4, "IRON's bells are wider in the lows");
    }
    {   // IMPACT: a small move is broad, a big one narrow; the others' widths hardly change
        auto wide = [] (int m, double gain) { Processor p; put (p.style, m); put (p, 0, eq::bell, 1000, gain, 1.5, 24); return width (p, 1000, gain); };
        const double r = wide (eq::impact, 3) / wide (eq::impact, 12), v = wide (eq::vacuum, 3) / wide (eq::vacuum, 12);
        c.ok (r > 1.6 && v < 1.2, "IMPACT's bell narrows as it grows: " + num (r) + ", VACUUM's " + num (v)); said << "IMPACT's bell is " << num (r, 1) << " times as wide at 3 dB as at 12. ";
    }
    {   // EDGE: the dip before the lift, at both ends; and a bell as wide for a small move as for a big one
        double low = 0, high = 0; for (int e = 0; e < 2; ++e) { Processor p; put (p.style, eq::edge); put (p, 0, e ? eq::highshelf : eq::lowshelf, e ? 6000 : 100, 10, 1, 24); auto& d = e ? high : low; for (double hz = 100; hz < 6000; hz *= 1.12) d = std::min (d, level (p, hz)); }
        c.ok (low < -0.5 && high < -0.5 && low > -3 && high > -3, "EDGE's shelves dip before they lift: " + num (low) + ", " + num (high)); said << "EDGE's shelves dip " << num (low, 1) << " and " << num (high, 1) << " dB. ";
        auto wide = [] (double gain) { Processor p; put (p.style, eq::edge); put (p, 0, eq::bell, 1000, gain, 1.5, 24); return width (p, 1000, gain); };
        c.ok (std::abs (wide (3) / wide (12) - 1) < 0.12, "EDGE's bell keeps its width: " + num (wide (3) / wide (12)));
    }
    // every type, over the whole range of every dial, in every style and at every rate: finite, and it dies away
    int tried = 0;
    for (int m = 1; m < eq::numModels; ++m) for (double sr : { 22050.0, 44100.0, 48000.0, 96000.0, 192000.0 }) for (int t = 0; t < eq::numTypes; ++t)
        for (double f : { 20.0, 1000.0, 20000.0 }) for (double g : { -30.0, -0.1, 0.0, 0.1, 30.0 }) for (double q : { 0.1, 1.0, 30.0 }) for (double a : { 0.0, 20.0 })
        {
            const int n = eq::numStages (t, 48); bool good = true;
            for (int k = 0; k < n; ++k)
            {
                const auto x = eq::design (m, t, f, g, a, q, n, k, sr);
                good = good && std::isfinite (x.b0 + x.b1 + x.b2) && std::abs (x.a2) < 1 && std::abs (x.a1) < 1 + x.a2;   // finite, and its poles inside the circle
            }
            ++tried; c.ok (good, String (eq::styles[m].name) + " " + eq::labels[t] + " " + num (f) + " Hz " + num (g) + " dB Q " + num (q) + " at " + num (sr, 0) + " is not stable");
        }
    said << tried << " settings stable.";
    return c.done (said);
}

// ---- DRIVE, MIX and the level match ----
static int drive()
{
    Checks c ("drive"); String said; const int N = 48000;
    for (int m = 1; m < eq::numModels; ++m)
    {
        const String who = eq::styles[m].name; const int late = eq::delayOf (m, 48000);
        const auto in = pink (0.12, 2 * N);
        // at zero: the input, late, and not a bit of anything else
        for (int what = 0; what < 2; ++what)
        {
            Processor p; put (p.style, m); put (p, 0, eq::bell, 800, 9, 1, 24); put (p.mix, what ? 0 : 100); put (p.drive, what ? 90 : 0); if (! what) put (p.slots[0].on, 0);
            const auto o = through (p, in); c.ok (p.getLatencySamples() == late, who + " tells the host its delay");
            bool same = true; for (size_t i = (size_t) late; i < in.size(); ++i) same = same && o[i] == in[i - (size_t) late];
            c.ok (same, who + (what ? ": MIX 0 is the input, whole" : ": no band and no DRIVE is the input, whole"));
        }
        // its curve at DRIVE 0 is a straight line: no harmonics. Then more and more of them
        double last = -200, h[6] = {}; String line;
        for (double d : { 0.0, 25.0, 50.0, 75.0, 100.0 })
        {
            Processor p; put (p.style, m); put (p, 0, eq::lowshelf, 100, 4, 1, 24); put (p.drive, d);
            const auto o = through (p, sine (1000, 0.25, N)); const double one = at (o, 1000, N / 2, N); double sum = 0;
            for (int k = 2; k <= 9; ++k) { const double a = at (o, 1000 * k, N / 2, N) / one; sum += a * a; if (k < 6 && d == 50) h[k] = toDb (a); }
            const double thd = 10 * std::log10 (sum + 1e-20); line << (line.isEmpty() ? "" : ", ") << num (100 * std::pow (10.0, thd / 20), thd > -40 ? 1 : 3);
            c.ok (d == 0 ? thd < -120 : thd > last + 2, who + ": harmonics at DRIVE " + num (d, 0) + ": " + num (thd) + " dB, after " + num (last)); last = thd;
        }
        said << "\n  " << who << ": distortion % at DRIVE 0 to 100: " << line << "; at 50, 2nd " << num (h[2], 0) << " dB, 3rd " << num (h[3], 0);
        if (m == eq::vacuum) c.ok (h[2] > h[3] + 3, who + " is led by the 2nd harmonic");
        if (m == eq::iron)   // transformers: the lows give way long before the middle does, and the 3rd leads there
        {
            double third[2]; for (int k = 0; k < 2; ++k) { Processor p; put (p.style, m); put (p.drive, 40); const double f = k ? 1000 : 50; const auto o = through (p, sine (f, 0.2, N)); third[k] = toDb (at (o, 3 * f, N / 2, N) / at (o, f, N / 2, N)); }
            c.ok (third[0] > third[1] + 10, who + " bends its lows first"); said << "\n    3rd harmonic of 50 Hz " << num (third[0], 0) << " dB, of 1 kHz " << num (third[1], 0);
        }
        if (m == eq::impact)   // clean for longer, then it goes at once: beside VACUUM at the same DRIVE
        {
            double thd[2]; for (int k = 0; k < 2; ++k) { Processor p; put (p.style, k ? eq::vacuum : m); put (p.drive, 30); const auto o = through (p, sine (1000, 0.25, N)); double sum = 0; for (int j = 2; j < 9; ++j) { const double a = at (o, 1000 * j, N / 2, N); sum += a * a; } thd[k] = toDb (std::sqrt (sum) / at (o, 1000, N / 2, N)); }
            c.ok (thd[0] < thd[1] - 6, who + " stays clean longer than VACUUM: " + num (thd[0]) + ", " + num (thd[1])); c.ok (h[3] > h[2], who + " is led by the 3rd harmonic");
        }
        if (m == eq::edge)   // only odd harmonics, and the highs give way first
        {
            c.ok (h[2] < -100 && h[3] > -60, who + " has no even harmonics");
            double third[2]; for (int k = 0; k < 2; ++k) { Processor p; put (p.style, m); put (p.drive, 50); const double f = k ? 6000 : 300; const auto o = through (p, sine (f, 0.2, N)); third[k] = toDb (at (o, 3 * f, N / 2, N) / at (o, f, N / 2, N)); }
            c.ok (third[1] > third[0] + 6, who + " bends its highs first: " + num (third[0]) + ", " + num (third[1]));
        }
        // aliasing: a high note driven hard leaves nothing where no harmonic is
        {
            Processor p; put (p.style, m); put (p.drive, 60); const auto o = through (p, sine (5000 * 1.0137, 0.5, N)); const double f = 5000 * 1.0137, one = at (o, f, N / 2, N); double worst = 0;
            for (int k = 5; k <= 40; ++k) { double a = std::fmod (k * f, 48000.0); if (a > 24000) a = 48000 - a; if (a > 100 && a < 18000) { bool own = false; for (int j = 1; j < 5; ++j) own = own || std::abs (a - j * f) < 60; if (! own) worst = std::max (worst, at (o, a, N / 2, N) / one); } }
            c.ok (toDb (worst) < -60, who + ": aliasing " + num (toDb (worst)) + " dB"); said << "; aliasing " << num (toDb (worst), 0) << " dB";
        }
        // the level match: as loud driven as not, for quiet and loud, high and low material
        double off = 0;
        for (double loud : { 0.03, 0.12, 0.25 }) for (double d : { 30.0, 70.0, 100.0 })
        {
            const auto s = pink (loud, 6 * N, 3); Processor a, b; for (auto* p : { &a, &b }) { put (p->style, m); put (*p, 0, eq::lowshelf, 80, 6, 1, 24); } put (b.drive, d);
            const auto x = through (a, s), y = through (b, s); const auto w = eq::Loud::at (48000); eq::Loud e, g; double pe = 0, pg = 0;
            for (int i = 0; i < (int) s.size(); ++i) { const double u = x[(size_t) i], v = y[(size_t) i]; const double r = e.run (&u, 1, w), q = g.run (&v, 1, w); if (i >= 3 * N) { pe += r; pg += q; } }
            off = std::max (off, std::abs (10 * std::log10 (pg / pe)));
        }
        c.ok (off < 1, who + ": the level match is " + num (off) + " dB out"); said << "; level match within " << num (off) << " dB";
        {   // a loud part, then a quiet one: it lets go within a few seconds
            auto s = pink (0.25, 10 * N, 5); for (int i = 4 * N; i < 10 * N; ++i) s[(size_t) i] *= 0.125f;
            Processor q; put (q.style, m); put (q.drive, 70); const auto o = through (q, s); auto over = [&] (int from) { return toDb (rms (o, from, from + N / 2) / rms (s, from, from + N / 2)); };
            const double first = over (4 * N + N / 10), later = over (9 * N); c.ok (first < 9 && std::abs (later) < 1.5, who + ": MATCH after a loud part: " + num (first) + " dB, then " + num (later));
            said << "; 18 dB quieter all at once: " << num (first, 1) << " dB up at first, " << num (later, 1) << " after 5 s";
        }
        {
            Processor p; put (p.style, m); put (p.drive, 40); put (p.match, 0); const auto o = through (p, sine (1000, 0.01, N));
            c.ok (toDb (rms (o, N / 2, N) / rms (sine (1000, 0.01, N), N / 2, N)) > 5, who + ": with MATCH off, DRIVE turns it up");
        }
        // the drive meter is its own: it climbs with DRIVE, while OUT stays
        {
            float dr[2], ou[2]; for (int k = 0; k < 2; ++k) { Processor p; put (p.style, m); put (p.drive, k ? 90 : 20); through (p, pink (0.12, 2 * N)); dr[k] = p.peakDrive; ou[k] = p.peakOut; }
            c.ok (toDb (dr[1] / dr[0]) > 12 && dr[1] > 1 && std::abs (toDb (ou[1] / ou[0])) < 6, who + ": the drive meter against OUT: " + num (toDb (dr[1] / dr[0])) + ", " + num (toDb (ou[1] / ou[0])));
            Processor p; put (p.style, m); through (p, pink (0.12, N)); c.ok (p.peakDrive == 0.0f, who + ": at DRIVE 0 its meter is dark");
        }
        // silence stays silence, at every rate, and wild input never breaks it
        for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            Processor p; put (p.style, m); put (p.drive, 100); put (p, 0, eq::bell, 60, 30, 1, 24); const int L = (int) sr;
            auto s = pink (2.0, L); std::fill (s.begin() + L / 4, s.end(), 0.0f); const auto o = through (p, s, sr); double top = 0; for (float v : o) top = std::isfinite (v) ? std::max (top, (double) std::abs (v)) : 1e9;
            c.ok (top < 300 && rms (o, L - L / 10, L) < 1e-4, who + ": quiet again after a very loud sound, at " + num (sr, 0) + " (" + num (top) + ", " + String (rms (o, L - L / 10, L)) + ")");
            Processor q; put (q.style, m); put (q.drive, 50); const auto d = through (q, sine (1000, 0.05, N, sr), sr); double mean = 0; for (int i = N / 2; i < N; ++i) mean += d[(size_t) i]; c.ok (std::abs (mean / (N / 2)) < 1e-4, who + ": no DC");
            // how late it says it is, is how late it is
            Processor z; put (z.style, m); put (z.drive, 5); Signal tick ((size_t) 4800, 0.0f); tick[100] = 0.01f; const auto t = through (z, tick, sr);
            c.ok (std::max_element (t.begin(), t.end()) - t.begin() == 100 + z.getLatencySamples(), who + ": its delay at " + num (sr, 0));
        }
    }
    return c.done (said);
}

// ---- switching never clicks ----
static double click (const Signal& s, int from, int to) { double v = 0; for (int i = from; i < to; ++i) v = std::max (v, (double) std::abs (s[(size_t) i] - 3 * s[(size_t) i - 1] + 3 * s[(size_t) i - 2] - s[(size_t) i - 3])); return v; }

static int fades()
{
    Checks c ("fades"); double worst = -200; String worstOne; const auto in = sine (200, 0.5, 48000);
    struct Move { const char* what; std::function<void (Processor&)> go; };
    const Move moves[] = {
        { "a band off", [] (Processor& p) { put (p.slots[0].on, 0); } },          { "a band on", [] (Processor& p) { put (p.slots[1].on, 1); } },
        { "a band removed", [] (Processor& p) { put (p.slots[0].used, 0); } },    { "a bell to a low shelf", [] (Processor& p) { put (p.slots[0].type, eq::lowshelf); } },
        { "a bell to a low cut", [] (Processor& p) { put (p.slots[0].type, eq::lowcut); } }, { "a cut's slope", [] (Processor& p) { put (p.slots[2].slope, 3); } },
        { "the EQ off", [] (Processor& p) { put (p.power, 0); } } };
    for (int m = 0; m < eq::numModels; ++m)
        for (const auto& move : moves)
        {
            Processor p; put (p.style, m); put (p, 0, eq::bell, 200, 12, 1, 24); put (p, 1, eq::bell, 210, -12, 1, 24); put (p.slots[1].on, 0); put (p, 2, eq::lowcut, 60, 0, 0.7071, 12);
            const auto o = through (p, in, 48000, [&] (int k) { if (k == 50) move.go (p); });
            const double v = toDb (click (o, 23000, 27000) / 0.5); if (v > worst) { worst = v; worstOne = String (eq::styles[m].name) + ", " + move.what; }
            c.ok (v < -60, String (eq::styles[m].name) + ", " + move.what + ": " + num (v) + " dB");
            // and it ends exactly where a fresh start with those settings is
            Processor q; q.state.replaceState (p.state.copyState()); const auto w = through (q, in); double d = 0; for (int i = 46000; i < 48000; ++i) d = std::max (d, (double) std::abs (o[(size_t) i] - w[(size_t) i]));
            c.ok (d < 1e-4, String (eq::styles[m].name) + ", " + move.what + ": it settles " + num (toDb (d)) + " dB from where it should");
        }
    // from style to style, and the host is told of the delay
    for (int m = 0; m < eq::numModels; ++m) for (int to = 0; to < eq::numModels; ++to) if (m != to)
    {
        Processor p; put (p.style, m); put (p, 0, eq::bell, 200, 6, 1, 24); put (p.drive, 40);
        const auto o = through (p, in, 48000, [&] (int k) { if (k == 50) put (p.style, to); }); const double v = toDb (click (o, 23000, 27000) / 0.5);
        c.ok (v < -55, String (eq::styles[m].name) + " to " + eq::styles[to].name + ": " + num (v) + " dB");
        MessageManager::getInstance()->runDispatchLoopUntil (20); c.ok (p.getLatencySamples() == eq::delayOf (to, 48000), "the new style's delay reaches the host");
    }
    // the dials, thrown from end to end while it plays
    for (int m = 1; m < eq::numModels; ++m)
    {
        Processor p; put (p.style, m); put (p, 0, eq::lowshelf, 60, 6, 1, 24);
        const auto o = through (p, in, 48000, [&] (int k) { if (k == 45) put (p.drive, 100); if (k == 50) put (p.mix, 0); if (k == 55) { put (p.mix, 100); put (p.drive, 0); } if (k == 60) put (p.slots[0].atten, 20); if (k == 65) put (p.match, 0); });
        double top = 0; for (float v : o) top = std::max (top, (double) std::abs (v)); c.ok (std::isfinite (top) && top < 2, String (eq::styles[m].name) + ": DRIVE and MIX thrown about: " + num (top));
    }
    return c.done ("The loudest click is " + num (worst, 0) + " dB (" + worstOne + ")");
}
