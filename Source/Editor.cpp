// Groove EQ. Copyright (C) 2026 Funky New Media
// SPDX-License-Identifier: AGPL-3.0-only
// Free software, with no warranty: see LICENSE.
#include "Editor.h"
#include <complex>

using namespace juce;

// ---- the palette: gunmetal, one live colour (magenta), and the spectrum for the sound itself; a band's own colour runs through everything that belongs to it ----
namespace col
{
static const Colour hull (0xff1a151d), hullHi (0xff312936), seam (0xff483c4f), txt (0xffeee2ee), dim (0xffa08fa6), core (0xfff23cb4),
                    ember (0xffff6a3d), over (0xffff3030), pit (0xff0c090e), ink (0xff14060f);
static const Colour band[eq::maxBands] = { Colour (0xffff6b6b), Colour (0xffffa94d), Colour (0xffffd43b), Colour (0xff69db7c),
                                           Colour (0xffd65ae0), Colour (0xff4dabf7), Colour (0xff9775fa), Colour (0xfff783ac) };
}
static Font face (float px, bool bold = false)
{
    SharedResourcePointer<Faces> f;   // the window holds one too, so this never loads it twice
    return Font (FontOptions (bold ? f->bold : f->medium).withPointHeight (px));
}
static Font slanted (float px) { SharedResourcePointer<Faces> f; return Font (FontOptions (f->italic).withPointHeight (px)); }
// A plate with its corners cut: `c` at top-left and bottom-right, `d` at the other two
static Path plate (Rectangle<float> r, float c, float d = 0)
{
    Path p;
    p.startNewSubPath (r.getX() + c, r.getY()); p.lineTo (r.getRight() - d, r.getY()); p.lineTo (r.getRight(), r.getY() + d);
    p.lineTo (r.getRight(), r.getBottom() - c); p.lineTo (r.getRight() - c, r.getBottom()); p.lineTo (r.getX() + d, r.getBottom());
    p.lineTo (r.getX(), r.getBottom() - d); p.lineTo (r.getX(), r.getY() + c); p.closeSubPath();
    return p;
}
static Path hexagon (Point<float> c, float r) { Path p; p.addPolygon (c, 6, r, 0); return p; }
// THE SPECTRUM: the graph's colour is its frequency, as light: ultraviolet at the sub end, down through the
// visible colours to infrared at the top. The two ends darken, as they leave what can be heard (and seen).
static ColourGradient light (float width, float alpha, float lift = 0)
{
    static const std::pair<double, uint32> stops[] = { { 20, 0xff2c0a66 }, { 45, 0xff7420ff }, { 110, 0xff4040ff }, { 250, 0xff1f8bff }, { 600, 0xff14c4c8 },
        { 1200, 0xff35d04a }, { 2600, 0xfff2d31c }, { 5200, 0xffff8a1a }, { 9500, 0xffff2a1c }, { 20000, 0xff6e0614 } };
    ColourGradient c; c.point1 = { 0, 0 }; c.point2 = { width, 0 }; c.isRadial = false;
    for (auto [f, argb] : stops) c.addColour (std::log (f / 20) / std::log (1000.0), Colour (argb).interpolatedWith (Colours::white, lift).withAlpha (alpha));
    return c;
}
static void glow (Graphics& g, const Path& p, Colour c, float width, float span)
{
    for (auto [w, a] : { std::pair<float, float> { 14.0f, 0.025f }, { 10.0f, 0.035f }, { 7.0f, 0.05f }, { 4.0f, 0.08f }, { 2.0f, 0.12f } })
    { g.setGradientFill (light (span, c.getFloatAlpha() * a * 2, 0.25f)); g.strokePath (p, PathStrokeType (width + w, PathStrokeType::curved)); }
    g.setColour (c); g.strokePath (p, PathStrokeType (width, PathStrokeType::curved));
}
static float widthOf (const Font& f, const String& s) { return GlyphArrangement::getStringWidth (f, s); }
static double now() { return Time::getMillisecondCounterHiRes() / 1000.0; }
static float wheelOf (const MouseWheelDetails& w)   // up is more, whichever way the Mac's "natural scrolling" is set; shift turns its wheel sideways
{
    return (w.deltaY != 0.0f ? w.deltaY : w.deltaX) * (w.isReversed ? -1.0f : 1.0f);
}

namespace text
{
static const String minus = String::charToString ((juce_wchar) 0x2212);
String hz (double f)
{
    if (f >= 1000) return String (f / 1000, f >= 10000 ? 1 : 2) + " kHz";
    return (f >= 100 ? String (roundToInt (f)) : String (f, 1)) + " Hz";
}
String db (double g) { return (g > 0 ? String ("+") : g < 0 ? minus : String()) + String (std::abs (g), 1) + " dB"; }
String q (double v)  { return String (v, v < 10 ? 2 : 1); }
String pct (double v) { return (std::abs (v - std::round (v)) < 0.05 ? String (roundToInt (v)) : String (v, 1)) + " %"; }
String cut (double v) { return (v > 0 ? minus : String()) + String (v, 1) + " dB"; }
double number (const String& s) { return s.replace (minus, "-").retainCharacters ("0123456789.-").getDoubleValue(); }
double less (const String& s)   { return std::abs (number (s)); }
double hertz (const String& s)  { return number (s) * (s.containsIgnoreCase ("k") ? 1000 : 1); }
}

// ---- a button ----
int Btn::width() const { return look == chip ? 28 : roundToInt (std::ceil (widthOf (face (look == type ? 11.0f : 12.0f, true), getButtonText()))) + (look == type ? 15 : 20); }

void Btn::paintButton (Graphics& g, bool over, bool down)
{
    const auto r = getLocalBounds().toFloat().reduced (1.5f);
    const Colour live = look == warn ? col::ember : colour.isTransparent() ? col::core : colour;
    const auto shape = look == chip ? hexagon (r.getCentre(), jmin (r.getWidth(), r.getHeight()) / 2 - 0.5f) : plate (r.reduced (0.5f), 6);
    // embossed: it stands proud of the panel, lit from the top left; held down, it goes in
    g.setColour (Colours::black.withAlpha (0.55f)); g.fillPath (shape, AffineTransform::translation (down ? 0.3f : 1.0f, down ? 0.3f : 1.6f));
    const Colour top = lit ? live.brighter (0.2f) : col::hullHi.brighter (0.12f), low = lit ? live.darker (0.45f) : col::hull;
    g.setGradientFill (ColourGradient (down ? low : top, 0, r.getY(), down ? top : low, 0, r.getBottom(), false)); g.fillPath (shape);
    {
        Graphics::ScopedSaveState keep (g); g.reduceClipRegion (shape);   // the bevel: a light edge and a dark one, just inside
        const float b = down ? -1.0f : 1.0f;
        g.setColour (Colours::black.withAlpha (0.5f)); g.strokePath (shape, PathStrokeType (1.6f), AffineTransform::translation (-b * 0.7f, -b * 0.7f));
        g.setColour (Colours::white.withAlpha (lit ? 0.5f : 0.2f)); g.strokePath (shape, PathStrokeType (1.3f), AffineTransform::translation (b * 0.7f, b * 0.7f));
    }
    g.setColour (sel ? Colours::white : look == warn || look == chip ? live.withAlpha (over ? 0.9f : 0.5f) : Colours::black.withAlpha (over ? 0.0f : 0.6f));
    g.strokePath (shape, PathStrokeType (sel ? 1.2f : 0.6f));
    const Colour ink = lit ? col::ink : look == warn || look == chip ? live : over ? Colours::white : col::txt;
    g.setFont (face (look == type ? 11.0f : 12.0f, true));
    g.setColour (lit ? Colours::white.withAlpha (0.3f) : Colours::black.withAlpha (0.7f));   // the lettering stamped in
    g.drawText (getButtonText(), getLocalBounds().translated (0, 1), Justification::centred, false);
    g.setColour (ink);
    g.drawText (getButtonText(), getLocalBounds(), Justification::centred, false);
}

// ---- a dial: drag up or down (shift: fine), or the wheel; double-click: its default; click the number to type ----
Knob::Knob (const String& l, Colour c, bool m, String (*s) (double), double (*pr) (const String&))
    : label (l), colour (c), middle (m), show (s), parse (pr)
{
    addAndMakeVisible (box);
    box.setFont (face (12));
    box.setJustificationType (Justification::centred);
    box.setBorderSize ({ 0, 1, 0, 1 });
    box.setEditable (true, true, false);
    box.setColour (Label::textColourId, col::txt);
    box.setColour (Label::backgroundColourId, col::pit);
    box.setColour (Label::outlineColourId, col::seam);
    box.setColour (Label::textWhenEditingColourId, Colours::white);
    box.setColour (Label::backgroundWhenEditingColourId, col::pit);
    box.setColour (Label::outlineWhenEditingColourId, col::core);
    box.onTextChange = [this]
    {
        if (p != nullptr && ! off && box.getText().containsAnyOf ("0123456789"))
        {
            p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 ((float) parse (box.getText()))); p->endChangeGesture();
        }
        norm = -1; refresh();
    };
}

void Knob::attach (RangedAudioParameter* np, double d, const String& why, Colour c)
{
    colour = c;
    if (p != np && box.isBeingEdited()) box.hideEditor (true);
    p = np; def = d; off = why.isNotEmpty(); norm = -1;
    setTooltip (off ? why : label + ": drag up/down (shift: fine), or the wheel. Double-click: back to " + show (def) + (hint.isEmpty() ? String() : ". " + hint));
    box.setEnabled (! off);
    setAlpha (off ? 0.35f : 1.0f);
    refresh();
}

void Knob::refresh()
{
    if (p == nullptr || p->getValue() == norm) return;
    norm = p->getValue();
    if (! box.isBeingEdited()) box.setText (off ? String::charToString ((juce_wchar) 0x2014) : show (Processor::real (p)), dontSendNotification);
    repaint();
}

void Knob::paint (Graphics& g)
{
    g.setColour (col::dim); g.setFont (face (10.5f, true)); g.drawText (label, 0, 0, getWidth(), 13, Justification::centred, false);
    const float cx = (float) getWidth() / 2, cy = 46, d2r = MathConstants<float>::pi / 180;
    const float a = off ? 0.0f : -135 + 270 * jlimit (0.0f, 1.0f, norm), m = middle ? 0.0f : -135.0f;
    auto at = [&] (float deg, float r) { return Point<float> (cx + r * std::sin (deg * d2r), cy - r * std::cos (deg * d2r)); };
    // the ring: 37 cells, lit from its start (or its middle) round to the value
    for (int i = 0; i <= 36; ++i)
    {
        const float t = -135 + 7.5f * (float) i;
        const bool lit = ! off && t >= jmin (a, m) - 3.75f && t <= jmax (a, m) + 3.75f;
        const Line<float> cell (at (t, 23), at (t, i % 9 == 0 ? 30.0f : 28.0f));
        if (lit) { g.setColour (colour.withAlpha (0.22f)); g.drawLine (cell, 5); }
        g.setColour (lit ? colour : col::seam); g.drawLine (cell, 2);
    }
    // the cap: machined, eight-sided, turning with the value
    Path cap; cap.addPolygon ({ cx, cy }, 8, 18, a * d2r + MathConstants<float>::pi / 8);
    g.setGradientFill (ColourGradient (Colour (0xff51445a), cx - 10, cy - 16, Colour (0xff120e15), cx + 8, cy + 18, false)); g.fillPath (cap);
    g.setColour (Colours::black.withAlpha (0.7f)); g.strokePath (cap, PathStrokeType (0.8f));
    g.setColour (col::hull); g.fillEllipse (Rectangle<float> (18, 18).withCentre ({ cx, cy }));
    g.setColour (col::seam); g.drawEllipse (Rectangle<float> (18, 18).withCentre ({ cx, cy }), 0.6f);
    const Line<float> ptr (at (a, 6), at (a, 17));
    g.setColour (colour.withAlpha (0.35f)); g.drawLine (ptr, 6); g.setColour (off ? col::dim : Colours::white); g.drawLine (ptr, 2);
}

void Knob::mouseDown (const MouseEvent& e)
{
    if (off || p == nullptr || e.mods.isPopupMenu()) return;
    dragging = p; t = p->getValue(); lastY = e.position.y; p->beginChangeGesture();
}
void Knob::mouseDrag (const MouseEvent& e)
{
    if (dragging == nullptr) return;
    t = jlimit (0.0f, 1.0f, t + (lastY - e.position.y) / (e.mods.isShiftDown() ? 1000.0f : 200.0f));
    lastY = e.position.y;
    dragging->setValueNotifyingHost (dragging->convertTo0to1 (dragging->convertFrom0to1 (t)));
    refresh();
}
void Knob::mouseUp (const MouseEvent&) { if (dragging != nullptr) { dragging->endChangeGesture(); dragging = nullptr; } }
void Knob::mouseDoubleClick (const MouseEvent&)
{
    if (off || p == nullptr) return;
    p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 ((float) def)); p->endChangeGesture(); refresh();
}
void Knob::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    const float d = wheelOf (w);
    if (off || p == nullptr || d == 0.0f || w.isInertial) return;
    // Carried in `t`, so steps smaller than the parameter's own rounding still add up
    if (std::abs (p->convertTo0to1 (p->convertFrom0to1 (t)) - p->getValue()) > 1e-5f) t = p->getValue();
    t = jlimit (0.0f, 1.0f, t + (w.isSmooth ? d * 0.6f : d > 0 ? 0.01f : -0.01f) * (e.mods.isShiftDown() ? 0.2f : 1.0f));
    p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (p->convertFrom0to1 (t))); p->endChangeGesture(); refresh();
}

// ---- the graph ----
static constexpr double fLo = 20, fHi = 20000, padY = 16, spLo = -90, spHi = 0, spTilt = 4.5;
static constexpr int fftSize = 8192;

Graph::Graph (Editor& e) : ed (e)
{
    setWantsKeyboardFocus (true);
    setOpaque (true);
    window.resize (fftSize); work.resize (2 * fftSize);
    for (int i = 0; i < fftSize; ++i)   // the browser analyser's Blackman window
    {
        const double x = 2 * eq::pi * i / fftSize;
        window[(size_t) i] = (float) (0.42 - 0.5 * std::cos (x) + 0.08 * std::cos (2 * x));
    }
}

double Graph::fx (double f) const { return getWidth() * std::log (f / fLo) / std::log (fHi / fLo); }
double Graph::xf (double x) const { return fLo * std::exp (x / getWidth() * std::log (fHi / fLo)); }
double Graph::span() const        { return getHeight() / 2.0 - padY; }
double Graph::gy (double g) const { return getHeight() / 2.0 - jlimit (-1.0, 1.0, g / ed.range) * span(); }
double Graph::yg (double y) const { return (getHeight() / 2.0 - y) / span() * ed.range; }
Point<float> Graph::dot (const eq::Band& b) const { return { (float) fx (b.freq), (float) gy (eq::hasGain (b.type) ? b.gain : 0) }; }

int Graph::hit (Point<float> m) const
{
    int best = -1; float bd = 11;
    for (int i = 0; i < eq::maxBands; ++i)
    {
        const auto b = ed.proc.band (i);
        if (b.used) if (const float d = dot (b).getDistanceFrom (m); d <= bd) { bd = d; best = i; }
    }
    return best;
}

void Graph::resized() { colRate = 0; }

void Graph::columns()
{
    const double sr = ed.proc.getSampleRate() > 0 ? ed.proc.getSampleRate() : 44100;
    const double run = ed.model() == eq::clean ? sr : 2 * sr;
    if (sr == colRate && run == runRate) return;
    colRate = sr; runRate = run;
    cols = jmax (64, getWidth() / 2);
    const auto n = (size_t) cols;
    edge.resize (n + 1); mid.resize (n); cos1.resize (n); cos2.resize (n); sin1.resize (n); sin2.resize (n); resp.resize (n);
    for (size_t i = 0; i <= n; ++i) edge[i] = xf ((double) i / cols * getWidth());
    for (size_t i = 0; i < n; ++i)
    {
        mid[i] = std::sqrt (edge[i] * edge[i + 1]);
        const double w = 2 * eq::pi * mid[i] / run;
        cos1[i] = std::cos (w); cos2[i] = std::cos (2 * w); sin1[i] = std::sin (w); sin2[i] = std::sin (2 * w);
    }
    if (in.shown.size() != n) { in.shown.assign (n, -200); out.shown.assign (n, -200); }
}

void Graph::response (const eq::Band& b, std::vector<double>& r) const
{
    const int n = eq::numStages (b.type, b.slope);
    for (int k = 0; k < n; ++k)
    {
        const auto c = eq::design (ed.model(), b.type, b.freq, b.gain, b.atten, b.q, n, k, runRate);
        for (size_t i = 0; i < r.size(); ++i) r[i] += 10 * std::log10 (eq::power (c, cos1[i], cos2[i]));
    }
}

// What the whole EQ does to the level. MIX lays the untouched signal beside it, so there the phases count
std::vector<double> Graph::whole (const std::array<eq::Band, eq::maxBands>& bands) const
{
    const double m = ed.model() == eq::clean ? 1.0 : Processor::real (ed.proc.mix) / 100.0;
    std::vector<std::complex<double>> h ((size_t) cols, 1.0);
    for (const auto& b : bands)
    {
        if (! b.used || ! b.on) continue;
        const int n = eq::numStages (b.type, b.slope);
        for (int k = 0; k < n; ++k)
        {
            const auto c = eq::design (ed.model(), b.type, b.freq, b.gain, b.atten, b.q, n, k, runRate);
            for (size_t i = 0; i < h.size(); ++i)
            {
                const std::complex<double> z1 (cos1[i], -sin1[i]), z2 (cos2[i], -sin2[i]);
                h[i] *= (c.b0 + c.b1 * z1 + c.b2 * z2) / (1.0 + c.a1 * z1 + c.a2 * z2);
            }
        }
    }
    std::vector<double> r (h.size());
    for (size_t i = 0; i < r.size(); ++i) r[i] = 10 * std::log10 (std::max (1e-30, std::norm (1 - m + m * h[i])));
    return r;
}

// One value a column: the mean power of its bins (or between the two nearest, where bins are wider than columns), tilted
// +4.5 dB an octave round 1 kHz so a natural sound reads level, falling back at 60 dB a second
void Graph::spectrum (const Tap& tap, Spectrum& s, double dt)
{
    constexpr size_t half = fftSize / 2;
    s.smooth.resize (half, 0.0f);
    const auto at = tap.at.load (std::memory_order_acquire);
    s.still = at == s.at ? s.still + dt : 0; s.at = at;
    std::fill (work.begin(), work.end(), 0.0f);
    if (s.still < 0.15)   // the host has stopped feeding us: let it fall, instead of freezing the last sound
    {
        for (uint32 i = 0; i < (uint32) fftSize; ++i)
            work[i] = tap.data[(at - (uint32) fftSize + i) & (Tap::size - 1)].load (std::memory_order_relaxed) * window[i];
        fft.performFrequencyOnlyForwardTransform (work.data(), true);
    }
    const float keep = (float) std::pow (0.7, dt * 60);
    for (size_t k = 0; k < half; ++k) s.smooth[k] = keep * s.smooth[k] + (1 - keep) * work[k] / (float) fftSize;

    const double bin = colRate / fftSize;
    auto db = [&] (int k) { return 20 * std::log10 (s.smooth[(size_t) jlimit (0, (int) half - 1, k)] + 1e-10); };
    for (size_t i = 0; i < (size_t) cols; ++i)
    {
        const double b0 = edge[i] / bin, b1 = edge[i + 1] / bin;
        double v;
        if (b1 - b0 < 1) { const double b = mid[i] / bin; const int k = (int) b; v = db (k) + (db (k + 1) - db (k)) * (b - k); }
        else
        {
            double p = 0; int m = 0;
            for (int k = (int) std::ceil (b0); k <= b1 && k < (int) half; ++k, ++m) p += (double) s.smooth[(size_t) k] * s.smooth[(size_t) k];
            v = m > 0 ? 10 * std::log10 (p / m + 1e-20) : -200;
        }
        v += spTilt * std::log2 (mid[i] / 1000);
        s.shown[i] = jmax (v, s.shown[i] - 60 * dt);
    }
}

void Graph::analyse (double dt)
{
    if (getWidth() < 40) return;
    columns();
    if (ed.analyzer) { spectrum (ed.proc.pre, in, dt); if (ed.powered()) spectrum (ed.proc.post, out, dt); }
}

void Graph::area (Graphics& g, const Spectrum& s, const ColourGradient& fill, const ColourGradient& line) const
{
    const float W = (float) getWidth(), H = (float) getHeight();
    Path top, body; body.startNewSubPath (0, H);
    for (int i = 0; i < cols; ++i)
    {
        const float x = ((float) i + 0.5f) / (float) cols * W, y = jmin (H, (float) (H * (1 - (s.shown[(size_t) i] - spLo) / (spHi - spLo))));
        if (i == 0) top.startNewSubPath (x, y); else top.lineTo (x, y);
        body.lineTo (x, y);
    }
    body.lineTo (W, H); body.closeSubPath();
    g.setGradientFill (fill); g.fillPath (body);
    g.setGradientFill (line); g.strokePath (top, PathStrokeType (1));
}

void Graph::paint (Graphics& g)
{
    columns();
    const int W = getWidth(), H = getHeight();
    const bool on = ed.powered();
    g.setGradientFill (ColourGradient (Colour (0xff140e19), (float) W / 2, (float) H * 0.45f, col::pit, 0, (float) H, true)); g.fillAll();
    for (int dec = 10; dec <= 10000; dec *= 10)
        for (int m = 1; m <= 9; ++m)
            if (const int f = dec * m; f >= fLo && f <= fHi) { g.setColour (col::seam.withAlpha (m == 1 ? 0.75f : 0.28f)); g.fillRect (roundToInt (fx (f)), 0, 1, H); }
    const int step = ed.range == 6 ? 2 : ed.range == 12 ? 3 : ed.range == 24 ? 6 : 10;
    for (int v = -ed.range; v <= ed.range; v += step) { g.setColour (v == 0 ? col::core.withAlpha (0.3f) : col::seam.withAlpha (0.35f)); g.fillRect (0, roundToInt (gy (v)), W, 1); }

    if (ed.analyzer)
    {
        if (on)
        {
            area (g, in, light ((float) W, 0.10f, 0.3f), light ((float) W, 0.32f, 0.45f));
            area (g, out, light ((float) W, 0.36f), light ((float) W, 0.95f, 0.15f));
        }
        else area (g, in, light ((float) W, 0.2f), light ((float) W, 0.6f));
    }

    // each band's own shape, filled from 0 dB; the selected one stronger, a bypassed one only dashed
    std::array<eq::Band, eq::maxBands> bands;
    auto stroke = [&] (const std::vector<double>& r, double offset, Colour c, float width, float dash)
    {
        Path p;
        for (int k = 0; k < cols; ++k)
        {
            const float x = ((float) k + 0.5f) / (float) cols * (float) W, y = (float) gy (r[(size_t) k] + offset);
            if (k == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.setColour (c);
        if (dash > 0) { const float d[] = { dash, dash }; PathStrokeType (width).createDashedStroke (p, p, d, 2); g.fillPath (p); }
        else if (width > 1) glow (g, p, c, width, (float) W);
        else g.strokePath (p, PathStrokeType (width));
    };
    for (int i = 0; i < eq::maxBands; ++i)
    {
        const auto b = bands[(size_t) i] = ed.proc.band (i);
        if (! b.used) continue;
        std::fill (resp.begin(), resp.end(), 0.0);
        response (b, resp);
        const bool live = b.on && on;
        if (live)
        {
            Path p; p.startNewSubPath (0, (float) gy (0));
            for (int k = 0; k < cols; ++k) p.lineTo (((float) k + 0.5f) / (float) cols * (float) W, (float) gy (resp[(size_t) k]));
            p.lineTo ((float) W, (float) gy (0)); p.closeSubPath();
            g.setColour (col::band[i].withAlpha (i == ed.sel ? 0.28f : 0.13f)); g.fillPath (p);
        }
        stroke (resp, 0, col::band[i].withAlpha (live ? 0.65f : 0.4f), 1, live ? 0.0f : 4.0f);
    }
    // THE CURVE: what the EQ does, with MIX and OUTPUT
    stroke (whole (bands), Processor::real (ed.proc.output), Colour (0xfffff1e6).withAlpha (on ? 1.0f : 0.35f), 1.5f, on ? 0.0f : 6.0f);

    g.setFont (face (11)); g.setColour (col::dim);
    for (int f : { 50, 100, 200, 500, 1000, 2000, 5000, 10000 })
        g.drawText (f >= 1000 ? String (f / 1000) + "k" : String (f), roundToInt (fx (f)) - 20, H - 15, 40, 13, Justification::centred, false);
    for (int v = -ed.range + step; v < ed.range; v += step)
        if (v != 0) g.drawText ((v > 0 ? "+" : "") + String (v), W - 45, roundToInt (gy (v)) - 7, 40, 14, Justification::centredRight, false);
    if (ed.analyzer)
    {
        if (on) { g.setColour (col::dim); g.drawText ("IN", 16, 10, 20, 13, Justification::left, false); }
        g.setColour (Colours::white);
        g.drawText (on ? "OUT" : "EQ OFF", on ? 34 : 16, 10, 60, 13, Justification::left, false);
    }

    g.setFont (face (11, true));
    for (int i = 0; i < eq::maxBands; ++i)
    {
        const auto& b = bands[(size_t) i];
        if (! b.used) continue;
        const bool live = b.on && on, chosen = i == ed.sel;
        const auto c = dot (b); const auto tone = col::band[i];
        if (chosen)   // locked on: a beam down to its frequency, and a reticle turning round it
        {
            g.setGradientFill (ColourGradient (tone.withAlpha (0.7f), c, tone.withAlpha (0.05f), { c.x, (float) H }, false));
            g.fillRect (c.x - 0.5f, c.y, 1.0f, (float) H - c.y - 16);
            const float turn = (float) std::fmod (ed.spin * 0.6, eq::pi * 2);
            for (int k = 0; k < 3; ++k)
            {
                Path arc; const float s0 = turn + (float) k * MathConstants<float>::twoPi / 3;
                arc.addCentredArc (c.x, c.y, 17, 17, 0, s0, s0 + 1.3f, true);
                g.setColour (tone.withAlpha (0.9f)); g.strokePath (arc, PathStrokeType (1));
            }
        }
        const auto node = hexagon (c, chosen || i == hover ? 11.0f : 9.5f);
        if (live) { g.setColour (tone.withAlpha (0.2f)); g.fillPath (hexagon (c, 15)); }
        g.setColour (live ? tone : col::hull); g.fillPath (node);
        g.setColour (chosen ? Colours::white : live ? tone.brighter (0.6f) : tone); g.strokePath (node, PathStrokeType (chosen ? 1.2f : 0.7f));
        g.setColour (live ? col::ink : tone); g.drawText (String (i + 1), Rectangle<float> (24, 16).withCentre (c), Justification::centred, false);
    }

    // THE READOUT: the dot under the mouse (or being dragged), else where the mouse is
    const int hi = drag >= 0 ? drag : hover;
    String t; Point<float> at;
    if (hi >= 0 && bands[(size_t) hi].used)
    {
        const auto& b = bands[(size_t) hi];
        at = dot (b).translated (0, -26);
        t << (hi + 1) << " " << eq::labels[b.type] << "  " << text::hz (b.freq);
        if (eq::hasGain (b.type)) t << "  " << text::db (b.gain);
        if (eq::hasAtten (ed.model(), b.type) && b.atten > 0) t << "  " << text::cut (b.atten);
        if (eq::hasQ (b.type)) t << "  Q " << String (b.q, 2);
        if (eq::isCut (b.type)) t << "  " << b.slope << " dB/oct";
        if (! b.on) t << "  (bypassed)";
    }
    else if (mouse.x >= 0)
    {
        at = mouse.translated (0, -14);
        t << text::hz (xf (mouse.x)) << "  " << text::db (yg (mouse.y));
        if (std::any_of (bands.begin(), bands.end(), [] (const eq::Band& b) { return ! b.used; })) t << "   double-click: add";
    }
    if (t.isNotEmpty())
    {
        g.setFont (face (12));
        const float tw = widthOf (face (12), t) + 18;
        const Rectangle<float> r (jlimit (2.0f, jmax (2.0f, (float) W - tw - 2), at.x - tw / 2), jmax (2.0f, at.y - 9), tw, 19);
        const auto edge2 = hi >= 0 ? col::band[hi] : col::dim;
        g.setColour (col::pit.withAlpha (0.9f)); g.fillPath (plate (r.reduced (0.5f), 5));
        g.setColour (edge2.withAlpha (0.7f)); g.strokePath (plate (r.reduced (0.5f), 5), PathStrokeType (0.6f));
        g.setColour (Colours::white); g.drawText (t, r, Justification::centred, false);
    }
    // the sight's corners
    g.setColour (col::core.withAlpha (on ? 0.8f : 0.3f));
    for (int cx = 0; cx < 2; ++cx) for (int cy = 0; cy < 2; ++cy)
    {
        const int x = cx ? W - 6 : 5, y = cy ? H - 6 : 5;
        g.fillRect (cx ? x - 17 : x, y, 18, 1); g.fillRect (x, cy ? y - 17 : y, 1, 18);
    }
}

void Graph::mouseMove (const MouseEvent& e)
{
    mouse = e.position; hover = hit (mouse);
    setMouseCursor (hover >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::CrosshairCursor);
}

void Graph::mouseDown (const MouseEvent& e)
{
    grabKeyboardFocus();
    const int i = hit (e.position);
    if (i < 0) { if (! e.mods.isPopupMenu()) ed.select (-1); return; }
    if (e.mods.isPopupMenu() || e.mods.isAltDown()) { ed.remove (i); return; }
    ed.select (i);
    drag = i; last = e.position;
    const auto b = ed.proc.band (i);
    dragX = fx (b.freq); dragG = b.gain;
    const auto& s = ed.proc.slots[(size_t) i];
    s.freq->beginChangeGesture(); s.gain->beginChangeGesture();
}

void Graph::mouseDrag (const MouseEvent& e)
{
    mouse = e.position;
    if (drag < 0) return;
    if (now() - wheelTime < 0.3) { last = e.position; return; }   // Q is being scrolled: the holding finger's tremble moves nothing
    const double k = e.mods.isShiftDown() ? 0.15 : 1;   // shift: fine. By steps, so the dot never jumps as shift goes down or up
    dragX += (e.position.x - last.x) * k; dragG -= (e.position.y - last.y) * k / span() * ed.range;
    last = e.position;
    const auto& s = ed.proc.slots[(size_t) drag];
    s.freq->setValueNotifyingHost (s.freq->convertTo0to1 ((float) jlimit (fLo, fHi, xf (dragX))));
    if (eq::hasGain (ed.proc.band (drag).type)) s.gain->setValueNotifyingHost (s.gain->convertTo0to1 ((float) jlimit (-30.0, 30.0, dragG)));
    ed.refresh();
}

void Graph::mouseUp (const MouseEvent& e)
{
    if (drag >= 0)
    {
        const auto& s = ed.proc.slots[(size_t) drag];
        s.freq->endChangeGesture(); s.gain->endChangeGesture();
        drag = -1;
    }
    hover = hit (e.position);
}

void Graph::mouseDoubleClick (const MouseEvent& e)
{
    if (e.mods.isPopupMenu() || e.mods.isAltDown()) return;
    const int i = hit (e.position);
    if (i < 0) { ed.add (xf (e.position.x), yg (e.position.y)); return; }
    ed.set (ed.proc.slots[(size_t) i].on, ed.proc.band (i).on ? 0 : 1);
    ed.select (i);
}

void Graph::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)   // Q: the dot under the mouse, else the selected band
{
    const int h = hit (e.position), i = drag >= 0 ? drag : h >= 0 ? h : ed.sel;   // a held node keeps it, wherever the pointer slips
    const float d = wheelOf (w);
    if (i < 0 || d == 0.0f || w.isInertial) return;
    const auto b = ed.proc.band (i);
    const bool atten = eq::hasAtten (ed.model(), b.type);
    if (! atten && ! eq::hasQ (b.type)) return;
    if (now() - wheelTime > 0.5) wheeled = 0;
    wheelTime = now();
    wheeled += (w.isSmooth ? d * 6.0 : d > 0 ? 0.125 : -0.125) * (e.mods.isShiftDown() ? 0.2 : 1);
    if (std::abs (wheeled) < (atten ? 0.025 : 0.004)) return;   // a trackpad's smallest steps add up, instead of being rounded away
    const double oct = wheeled; wheeled = 0;
    if (atten) ed.set (ed.proc.slots[(size_t) i].atten, jlimit (0.0, 20.0, b.atten + 4 * oct));   // half a dB a notch
    else ed.set (ed.proc.slots[(size_t) i].q, b.q * std::pow (2.0, oct));
    if (ed.sel != i) ed.select (i); else ed.refresh();
}

bool Graph::keyPressed (const KeyPress& k)
{
    if (ed.sel < 0 || ! (k == KeyPress::deleteKey || k == KeyPress::backspaceKey)) return false;
    ed.remove (ed.sel);
    return true;
}

// ---- the hull ----
void Shell::paint (Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (2);
    const float W = r.getWidth();
    g.fillAll (Colours::black);
    const auto hull = plate (r, 24, 12);
    g.setGradientFill (ColourGradient (Colour (0xff292130), 0, 0, Colour (0xff0f0c12), 0, r.getBottom(), false)); g.fillPath (hull);
    {   // a hexagonal weave in the metal, brighter where the light falls
        Graphics::ScopedSaveState keep (g); g.reduceClipRegion (hull);
        const float s = 9, dx = s * std::sqrt (3.0f), dy = s * 1.5f;
        for (int row = 0; (float) row * dy < r.getBottom() + s; ++row)
            for (int c = 0; (float) c * dx < r.getRight() + dx; ++c)
            {
                const Point<float> at ((float) c * dx + (row & 1 ? dx / 2 : 0), (float) row * dy);
                g.setColour (Colours::white.withAlpha (0.018f + 0.04f * jmax (0.0f, 1 - at.y / 160)));
                g.strokePath (hexagon (at, s - 1), PathStrokeType (1));
            }
        // the header plate, stepped down in the middle
        Path head; const float a = W * 0.36f, b = W * 0.60f;
        head.startNewSubPath (0, 0); head.lineTo (r.getRight(), 0); head.lineTo (r.getRight(), 46); head.lineTo (b + 12, 46); head.lineTo (b, 34);
        head.lineTo (a, 34); head.lineTo (a - 12, 46); head.lineTo (0, 46); head.closeSubPath();
        g.setGradientFill (ColourGradient (Colour (0xff3d3245), 0, 0, Colour (0xff1b151f), 0, 46, false)); g.fillPath (head);
        g.setColour (Colours::black.withAlpha (0.8f)); g.strokePath (head, PathStrokeType (1.4f));
        g.setColour (col::core.withAlpha (0.35f)); g.strokePath (head, PathStrokeType (0.6f));
        // its vents
        for (int i = 0; i < 14; ++i)
        {
            const float x = (a + b) / 2 - 77 + (float) i * 11;
            Path v; v.addQuadrilateral (x + 7, 11, x + 12, 11, x + 5, 25, x, 25);
            g.setColour (Colours::black.withAlpha (0.75f)); g.fillPath (v);
            g.setColour (col::core.withAlpha (0.10f + 0.22f * (1 - std::abs ((float) i - 6.5f) / 7))); g.fillPath (v);
        }
    }
    g.setColour (Colours::black); g.strokePath (hull, PathStrokeType (1.6f));
    g.setColour (col::seam); g.strokePath (hull, PathStrokeType (0.6f));


    // the wells the controls sit in
    auto well = [&] (Rectangle<int> w, Colour edge)
    {
        const auto p = plate (w.toFloat(), 12, 4);
        g.setGradientFill (ColourGradient (col::pit, 0, (float) w.getY(), Colour (0xff1b151f), 0, (float) w.getBottom(), false)); g.fillPath (p);
        g.setColour (Colours::black.withAlpha (0.8f)); g.strokePath (p, PathStrokeType (1.4f));
        g.setColour (edge); g.strokePath (p, PathStrokeType (0.6f));
    };
    const auto tone = ed.sel >= 0 ? col::band[ed.sel].withAlpha (0.55f) : col::seam;
    well (ed.deck, tone);
    well (ed.deckKnobs, tone);
    g.setColour (tone); g.fillRect (ed.deck.getRight(), ed.deck.getCentreY(), ed.deckKnobs.getX() - ed.deck.getRight(), 1);
    well (ed.deckOut, col::seam);
    const auto live = ed.model() == eq::clean ? col::seam : col::core.withAlpha (0.5f);
    well (ed.deckStyle, live); well (ed.deckDrive, live); well (ed.deckMeter, live);
    g.setColour (live); g.fillRect (ed.deckStyle.getRight(), ed.deckStyle.getCentreY(), ed.deckDrive.getX() - ed.deckStyle.getRight(), 1); g.fillRect (ed.deckDrive.getRight(), ed.deckDrive.getCentreY(), ed.deckMeter.getX() - ed.deckDrive.getRight(), 1);

    {   // the nameplate over the four styles: etched, with the header's slashes fading out on either side; it warms a little when one is on
        const bool lit = ed.model() != eq::clean;
        const auto n = ed.plaque.toFloat().reduced (0.5f, 0);
        const auto p = plate (n, 8, 3);
        ColourGradient fill (col::core.withAlpha (0.0f), n.getX(), 0, col::core.withAlpha (0.0f), n.getRight(), 0, false); fill.addColour (0.5, col::core.withAlpha (lit ? 0.13f : 0.05f));
        g.setColour (Colours::black.withAlpha (0.35f)); g.fillPath (p); g.setGradientFill (fill); g.fillPath (p);
        g.setColour (lit ? col::core.withAlpha (0.45f) : col::seam); g.strokePath (p, PathStrokeType (0.7f));
        const auto f = face (12.5f, true).withExtraKerningFactor (0.24f); const String words ("CLASSIC ANALOG EMULATION");
        const float half = widthOf (f, words) / 2 + 16, y = n.getCentreY();
        for (int side : { -1, 1 })
            for (int i = 0; i < 9; ++i)
            {
                const float x = n.getCentreX() + (float) side * (half + (float) i * 9);
                Path v; v.addQuadrilateral (x + 1, y - 5, x + 4, y - 5, x - 1, y + 5, x - 4, y + 5);
                g.setColour ((lit ? col::core : col::dim).withAlpha ((lit ? 0.6f : 0.35f) * (1 - (float) i / 9))); g.fillPath (v);
            }
        g.setFont (f); g.setColour (lit ? col::txt.withAlpha (0.92f) : col::dim); g.drawText (words, n.translated (1.5f, 0), Justification::centred, false);
    }

    for (auto c : { Point<float> (r.getRight() - 14, 60), Point<float> (14, 60), Point<float> (14, r.getBottom() - 8), Point<float> (r.getRight() - 34, r.getBottom() - 8) })
    {
        g.setColour (Colours::black); g.fillPath (hexagon (c, 4.5f)); g.setColour (col::seam.brighter (0.3f)); g.strokePath (hexagon (c, 3.5f), PathStrokeType (0.6f));
    }
}

void Eye::paint (Graphics& g)
{
    const auto c = getLocalBounds().toFloat().getCentre(); const float R = (float) getWidth() / 2 - 2;
    const Colour tone = on ? col::core : col::dim;
    g.setGradientFill (ColourGradient (Colour (0xff2a0d20), c, Colours::black, c.translated (R, 0), true)); g.fillEllipse (Rectangle<float> (2 * R, 2 * R).withCentre (c));
    g.setColour (col::seam.brighter (0.2f)); g.drawEllipse (Rectangle<float> (2 * R, 2 * R).withCentre (c), 0.8f);
    for (int ring = 0; ring < 2; ++ring)
        for (int k = 0; k < 3 + ring; ++k)
        {
            const float r = R - 4 - 4 * (float) ring, a = (ring ? -1.6f : 1.0f) * angle + (float) k * MathConstants<float>::twoPi / (float) (3 + ring);
            Path p; p.addCentredArc (c.x, c.y, r, r, 0, a, a + (ring ? 0.8f : 1.4f), true);
            g.setColour (tone.withAlpha (ring ? 0.55f : 0.9f)); g.strokePath (p, PathStrokeType (ring ? 1.5f : 2.0f));
        }
    const float pupil = on ? 2.0f + level * (R - 13) : 1.5f;
    g.setColour (tone.withAlpha (0.25f)); g.fillEllipse (Rectangle<float> (2 * pupil + 5, 2 * pupil + 5).withCentre (c));
    g.setColour (on ? Colours::white : col::dim); g.fillEllipse (Rectangle<float> (2 * pupil, 2 * pupil).withCentre (c));
}

// ---- the tick box on both pop-ups ----
File& Quiet::file()
{
    static File f = []
    {
        PropertiesFile::Options o; o.applicationName = "Groove EQ"; o.folderName = "Funky New Media"; o.filenameSuffix = "settings"; o.osxLibrarySubFolder = "Application Support";
        return o.getDefaultFile();
    }();
    return f;
}
static PropertiesFile::Options plain() { PropertiesFile::Options o; o.millisecondsBeforeSaving = -1; return o; }   // saved when told to
bool Quiet::get() { return PropertiesFile (file(), plain()).getBoolValue ("quietStart"); }
void Quiet::set (bool on)   // where an app may not write there, the pop-ups just go on showing
{
    PropertiesFile p (file(), plain()); p.setValue ("quietStart", on); p.save();
}
void Quiet::paint (Graphics& g, const Component& c, int left, bool on, bool lit)
{
    auto r = box (c, left).toFloat();
    const auto s = r.withX (5).withWidth ((float) c.getWidth() - 10);
    g.setColour (Colours::black.withAlpha (0.35f)); g.fillRect (s); g.setColour (col::core.withAlpha (0.35f)); g.fillRect (s.withHeight (1));
    const auto b = r.removeFromLeft (22).withSizeKeepingCentre (14, 14);
    g.setColour (on ? col::core : Colours::black.withAlpha (0.5f)); g.fillRect (b);
    g.setColour (lit ? Colours::white : col::core.brighter (0.4f)); g.drawRect (b, 1.2f);
    if (on) { Path t; t.startNewSubPath (b.getX() + 3, b.getCentreY()); t.lineTo (b.getX() + 6, b.getBottom() - 3.5f); t.lineTo (b.getRight() - 3, b.getY() + 3.5f); g.setColour (Colours::white); g.strokePath (t, PathStrokeType (1.8f)); }
    g.setFont (face (12)); g.setColour (lit ? Colours::white : col::txt); g.drawText (String::fromUTF8 ("Don\xe2\x80\x99t show this when Groove EQ opens"), r.withTrimmedLeft (4), Justification::centredLeft, true);
}

// ---- the pop-up: what the mouse does, thrown up over the graph like a projection ----
void Help::step (double dt, bool wanted, bool aside)
{
    open = jlimit (0.0f, 1.0f, open + (float) (wanted ? dt : -dt) * (wanted ? 3.2f : 6.0f));
    fade += ((aside ? 0.12f : 1.0f) - fade) * (float) jmin (1.0, dt * 14);   // a node under the mouse: out of its way
    setVisible (open > 0);
    if (open > 0) repaint();
}

// The sheet every pop-up is thrown up on: first a line drawn out from the middle, then the sheet opens from it
static Path projection (Graphics& g, Rectangle<float> full, float open, double spin, float solid = 0.94f)
{
    const float a = 1 - std::pow (1 - jmin (1.0f, open / 0.45f), 3.0f), b = 1 - std::pow (1 - jlimit (0.0f, 1.0f, (open - 0.35f) / 0.65f), 3.0f);
    const auto r = full.withSizeKeepingCentre (jmax (8.0f, full.getWidth() * a), jmax (2.0f, full.getHeight() * b));
    const auto sheet = plate (r, jmin (16.0f, r.getHeight() / 2), jmin (5.0f, r.getHeight() / 3));
    for (float w : { 9.0f, 6.0f, 3.0f }) { g.setColour (col::core.withAlpha (0.06f)); g.strokePath (sheet, PathStrokeType (w)); }
    g.setGradientFill (ColourGradient (Colour (0xff2c1029).withAlpha (solid), 0, r.getY(), Colour (0xff0f0a13).withAlpha (solid), 0, r.getBottom(), false)); g.fillPath (sheet);
    Graphics::ScopedSaveState keep (g); g.reduceClipRegion (sheet);
    g.setColour (Colours::white.withAlpha (0.022f)); for (float y = full.getY(); y < full.getBottom(); y += 3) g.fillRect (full.getX(), y, full.getWidth(), 1.0f);
    const float sweep = full.getY() + (float) std::fmod (spin * 0.22, 1.0) * (full.getHeight() + 50) - 25;   // a slow scan runs down it
    g.setGradientFill (ColourGradient (col::core.withAlpha (0.0f), 0, sweep - 24, col::core.withAlpha (0.10f), 0, sweep, false)); g.fillRect (full.getX(), sweep - 24, full.getWidth(), 24.0f);
    return sheet;
}
static void sheetEdge (Graphics& g, const Path& sheet) { g.setColour (col::core.withAlpha (0.9f)); g.strokePath (sheet, PathStrokeType (0.8f)); }
static void crossMark (Graphics& g, Rectangle<int> where, bool lit)
{
    const auto x = where.toFloat().reduced (9);
    g.setColour (lit ? Colours::white : col::core.brighter (0.4f)); g.drawLine ({ x.getTopLeft(), x.getBottomRight() }, 1.4f); g.drawLine ({ x.getTopRight(), x.getBottomLeft() }, 1.4f);
}

void Help::paint (Graphics& g)
{
    const auto full = getLocalBounds().toFloat().reduced (5);
    g.beginTransparencyLayer (fade);
    const auto sheet = projection (g, full, open, ed.spin);
    {
        Graphics::ScopedSaveState keep (g); g.reduceClipRegion (sheet);
        g.setGradientFill (ColourGradient (col::core.withAlpha (0.26f), full.getX(), 0, col::core.withAlpha (0.05f), full.getRight(), 0, false)); g.fillRect (full.withHeight (32));
        const char* names[tabs] = { "CONTROLS", "LOOP" };
        g.setFont (face (12.5f, true));
        for (int i = 0; i < tabs; ++i)
        {
            const auto t = spot (i).toFloat();
            if (i == tab) { g.setColour (col::core.withAlpha (0.35f)); g.fillRect (t); g.setColour (col::core.brighter (0.3f)); g.fillRect (t.withTop (t.getBottom() - 2)); }
            g.setColour (i == tab || i == over ? Colours::white : col::dim); g.drawText (names[i], t, Justification::centred, false);
        }
        crossMark (g, spot (tabs), over == tabs);
        Quiet::paint (g, *this, left, ed.quiet, over == tabs + 1);

        auto body = full.withTrimmedTop (38).withTrimmedBottom ((float) Quiet::strip).reduced (20, 4);
        auto tag = [&] (Rectangle<float> t, const String& words)
        {
            g.setColour (col::core.withAlpha (0.16f)); g.fillPath (plate (t, 5)); g.setColour (col::core.withAlpha (0.7f)); g.strokePath (plate (t, 5), PathStrokeType (0.6f));
            g.setFont (face (10.5f, true)); g.setColour (Colours::white); g.drawText (words, t, Justification::centred, false);
        };
        auto headline = [&] (const String& words)
        {
            g.setFont (face (13.5f, true)); g.setColour (Colours::white); g.drawText (words, body.removeFromTop (22), Justification::centredLeft, false);
            body.removeFromTop (3);
        };
        if (tab == controls)
        {
            headline (ed.anyBand() ? "Click a node or a number to dial a band" : "Double-click the graph to add a band");
            const char* rows[6][2] = { { "DRAG", "frequency and gain" }, { "SHIFT-DRAG", "the same, finely" }, { "WHEEL", "Q, wide or narrow" },
                                       { "DOUBLE-CLICK", "bypass a node" }, { "RIGHT-CLICK", "remove a node" }, { "GRAPH EDGE", "double-click: add a cut" } };
            const float rowH = body.getHeight() / 3, colW = body.getWidth() / 2;
            for (int i = 0; i < 6; ++i)
            {
                const Rectangle<float> cell (body.getX() + (float) (i / 3) * colW, body.getY() + (float) (i % 3) * rowH, colW, rowH);
                tag (cell.withWidth (98).withSizeKeepingCentre (98, jmin (20.0f, rowH - 4)), rows[i][0]);
                g.setFont (face (12.5f)); g.setColour (col::txt); g.drawText (rows[i][1], cell.withTrimmedLeft (108), Justification::centredLeft, false);
            }
        }
        else
        {
            const auto& app = ed.proc.app;
            headline ("Looping a region in " + app.name);
            const String on = "Turn LOOP on, here in Groove EQ";   // Audacity opens this window over a selection, so there the region comes first
            const String steps[4] = { app.isAudacity() ? app.region : on, app.isAudacity() ? on : app.region, app.play + ". It goes on looping here",
                                      "Space turns LOOP on and off. Drag the ends of the waveform to trim it" };
            const float rowH = body.getHeight() / 4;
            for (int i = 0; i < 4; ++i)
            {
                const auto row = body.withY (body.getY() + (float) i * rowH).withHeight (rowH);
                tag (row.withWidth (24).withSizeKeepingCentre (24, jmin (20.0f, rowH - 3)), i < 3 ? String (i + 1) : String ("+"));
                g.setFont (face (12.5f)); g.setColour (col::txt); g.drawFittedText (steps[i], row.withTrimmedLeft (34).toNearestInt(), Justification::centredLeft, 1, 0.8f);
            }
        }
    }
    sheetEdge (g, sheet);
    g.endTransparencyLayer();
}
Rectangle<int> Help::spot (int i) const
{
    if (i < tabs) return { 24 + i * 100, 5, 98, 32 };
    if (i > tabs) return Quiet::box (*this, left);
    return { getWidth() - 42, 4, 34, 34 };
}
int Help::at (Point<int> p) const
{
    for (int i = 0; i <= tabs + 1; ++i) if (spot (i).contains (p)) return i;
    return -1;
}
void Help::mouseUp (const MouseEvent& e)
{
    const int i = at (e.getPosition());
    if (i == tabs) ed.showHelp (false);
    else if (i > tabs) ed.setQuiet (! ed.quiet);
    else if (i >= 0) ed.showTab (i);
}

// ---- Audacity's Preview ----
void Nudge::step (double dt, bool wanted)
{
    open = jlimit (0.0f, 1.0f, open + (float) (wanted ? dt * 3.2 : -dt * 6));
    setVisible (open > 0);
    if (open > 0) repaint();
}

void Nudge::mouseUp (const MouseEvent& e)
{
    const int i = at (e.getPosition());
    if (i == 1) ed.closeNudge(); else if (i == 2) ed.setQuiet (! ed.quiet);
}

void Nudge::paint (Graphics& g)
{
    const auto full = getLocalBounds().toFloat().reduced (5);
    const auto sheet = projection (g, full, open, ed.spin);
    {
        Graphics::ScopedSaveState keep (g); g.reduceClipRegion (sheet);
        auto body = full.withTrimmedBottom ((float) Quiet::strip).reduced (22, 10);
        const auto side = body.removeFromLeft (128); body.removeFromLeft (20);
        // the button itself, pressed over and over, with arrows down to where the real one is
        const float beat = (float) std::fmod (ed.spin, 1.8) / 1.8f, push = beat < 0.14f ? 1.0f : 0.0f;
        const auto key = Rectangle<float> (112, 34).withCentre ({ side.getCentreX(), side.getY() + side.getHeight() * 0.36f }).translated (0, push);
        for (int ring = 0; ring < 2; ++ring)
        {
            const float t = std::fmod (beat + (float) ring * 0.5f, 1.0f);
            g.setColour (col::core.withAlpha (0.5f * (1 - t) * (1 - t))); g.strokePath (plate (key.expanded (3 + 15 * t), 8), PathStrokeType (1));
        }
        g.setColour (Colours::black.withAlpha (0.6f)); g.fillPath (plate (key.translated (1, push > 0 ? 0.4f : 2.0f), 6));
        g.setGradientFill (ColourGradient (col::core.brighter (0.25f), 0, key.getY(), col::core.darker (0.45f), 0, key.getBottom(), false)); g.fillPath (plate (key, 6));
        g.setColour (Colours::white.withAlpha (0.45f)); g.strokePath (plate (key.reduced (0.7f), 6), PathStrokeType (0.8f));
        g.setColour (col::ink); g.setFont (face (14, true)); g.drawText ("Preview", key, Justification::centred, false);
        for (int i = 0; i < 3; ++i)
        {
            const float y = side.getY() + side.getHeight() * 0.64f + (float) i * 11, lit = jmax (0.0f, 1 - std::abs (beat * 4 - 0.6f - (float) i));
            Path v; v.startNewSubPath (side.getCentreX() - 11, y); v.lineTo (side.getCentreX(), y + 7); v.lineTo (side.getCentreX() + 11, y);
            g.setColour (col::core.withAlpha (0.25f + 0.75f * lit)); g.strokePath (v, PathStrokeType (2));
        }
        g.setFont (face (18, true)); g.setColour (Colours::white); g.drawText ("Press Preview first", body.removeFromTop (28), Justification::centredLeft, false);
        g.setFont (face (13)); g.setColour (col::txt);
        g.drawFittedText ("Audacity sends no sound here until you do. Press Preview, at the bottom left of this window, and your selection loads in, ready to shape and loop.",
                          body.removeFromTop (54).toNearestInt(), Justification::topLeft, 3, 0.9f);
        g.setFont (face (11)); g.setColour (col::dim);
        g.drawFittedText ("No Preview button? You came from the track's Effects button: press Play instead.\n"
                          "Preview loads 6 seconds, unless you change Effects Preview: Length in Audacity's Playback settings.",
                          body.toNearestInt(), Justification::bottomLeft, 4, 0.9f);
        crossMark (g, cross(), over == 1); Quiet::paint (g, *this, left, ed.quiet, over == 2);
    }
    sheetEdge (g, sheet);
}

// ---- about ----
About::About (Editor& e)
    : ed (e), site ("FUNKYNEWMEDIA.COM", Btn::plain, "https://funkynewmedia.com"), licence ("READ THE LICENCE", Btn::plain, "the GNU AGPL, version 3, at gnu.org"),
      close ("CLOSE", Btn::toggle, {})
{
    for (auto* b : { &site, &licence, &close }) addAndMakeVisible (b);
    close.set (true);
    site.onClick = [] { URL ("https://funkynewmedia.com").launchInDefaultBrowser(); };
    licence.onClick = [] { URL ("https://www.gnu.org/licenses/agpl-3.0.html").launchInDefaultBrowser(); };
    close.onClick = [this] { show (false); };
}
void About::show (bool on) { wanted = on; if (on) { setVisible (true); toFront (false); } }
void About::step (double dt)
{
    if (! isVisible()) return;
    open = jlimit (0.0f, 1.0f, open + (float) (wanted ? dt * 3.0 : -dt * 6));
    for (auto* b : { &site, &licence, &close }) b->setVisible (open >= 1);
    if (open <= 0) setVisible (false); else repaint();
}
void About::mouseUp (const MouseEvent& e) { if (e.eventComponent == this && ! card().contains (e.getPosition())) show (false); }
void About::resized()
{
    auto row = card().reduced (34, 26).removeFromBottom (32);
    close.setBounds (row.removeFromRight (110)); site.setBounds (row.removeFromLeft (170)); row.removeFromLeft (10); licence.setBounds (row.removeFromLeft (160));
}
void About::paint (Graphics& g)
{
    g.fillAll (Colours::black.withAlpha (0.72f * open));
    const auto full = card().toFloat();
    const auto sheet = projection (g, full, open, ed.spin, 0.985f);
    {
        Graphics::ScopedSaveState keep (g); g.reduceClipRegion (sheet);
        auto body = full.reduced (34, 24); body.removeFromBottom (44);
        auto head = body.removeFromTop (44);
        g.setFont (face (32, true).withExtraKerningFactor (0.12f)); g.setColour (Colours::white); g.drawText ("GROOVE EQ", head, Justification::centredLeft, false);
        g.setFont (face (13, true)); g.setColour (col::dim); g.drawText ("VERSION " EQ_VERSION, head, Justification::centredRight, false);
        g.setGradientFill (light (full.getRight(), 1)); g.fillRect (body.removeFromTop (2)); body.removeFromTop (14);   // the spectrum, as a rule
        g.setFont (face (14.5f, true)); g.setColour (col::core.brighter (0.35f)); g.drawText ("Free to use. Free to share.", body.removeFromTop (20), Justification::centredLeft, false);
        g.setFont (face (14.5f)); g.setColour (Colours::white);
        g.drawFittedText ("Make anything with it, paid or not, and pass it on to anyone. The world is a better place when good things are shared.",
                          body.removeFromTop (44).toNearestInt(), Justification::topLeft, 2, 0.95f);
        body.removeFromTop (8);
        struct Part { const char *title, *words; float lines; };
        const Part parts[] = {
            { "LICENCE", "Copyright (C) 2026 Funky New Media. Groove EQ is free software: you can redistribute it and modify it under the terms of the GNU Affero General "
                         "Public License, version 3, as published by the Free Software Foundation. What you make with it is yours.", 3 },
            { "WARRANTY", "It is distributed in the hope that it will be useful, but without any warranty, not even the implied warranty of merchantability or fitness "
                          "for a particular purpose. Funky New Media is not liable for loss or damage from its use.", 3 },
            { "SOURCE", "The complete source code is free too. The link to it is beside the download, at funkynewmedia.com/groove. If you pass Groove EQ on, please pass on that link.", 2 },
            { "CREDITS", "Built with JUCE. Typeface: Chakra Petch, SIL Open Font License. VST is a trademark of Steinberg Media Technologies GmbH, Audio Units of "
                         "Apple Inc. Other names belong to their owners, who have no connection with Groove EQ and do not endorse it.", 3 } };
        const float line = jmin (16.4f, body.getHeight() / 12.6f), gap = jmin (24.0f, (body.getHeight() - line * 11) / 4);   // the same gap between all four
        for (const auto& p : parts)
        {
            auto row = body.removeFromTop (line * p.lines + 2); body.removeFromTop (gap - 2);
            g.setFont (face (11, true)); g.setColour (col::core.brighter (0.35f)); g.drawText (p.title, row.removeFromLeft (92).withHeight (17), Justification::centredLeft, false);
            g.setFont (face (12.5f)); g.setColour (col::txt);
            g.drawFittedText (String (p.words).replace ("(C)", String::charToString ((juce_wchar) 0xa9)), row.toNearestInt(), Justification::topLeft, (int) p.lines, 0.85f);
        }
        // midway between the end of the credits (before their gap) and the buttons' top edge
        auto saying = body.withTop (body.getY() - gap).withBottom ((float) close.getY() + 1.5f); saying = saying.withSizeKeepingCentre (saying.getWidth(), 34).translated (0, -2);   // -2: the letters sit low in their lines
        const auto quote = [] (int c) { return String::charToString ((juce_wchar) c); };
        g.setFont (slanted (12.5f)); g.setColour (Colour (0xffc4a24a));
        g.drawText (quote (0x201c) + "Music is the mediator between the spiritual and the sensual life." + quote (0x201d), saying.removeFromTop (17), Justification::centred, false);
        g.drawText ("attributed to Ludwig van Beethoven", saying, Justification::centred, false);
    }
    sheetEdge (g, sheet);
}

// ---- the name ----
void Logo::step (double dt)
{
    const auto& shown = ed.picture().out.shown; const int n = (int) shown.size();
    for (int k = 0; k < 8; ++k)
    {
        double sum = 0; int m = 0;
        if (ed.powered() && ed.analyzer) for (int i = n * k / 8; i < n * (k + 1) / 8; ++i, ++m) sum += shown[(size_t) i];
        const float to = m > 0 ? (float) jlimit (0.0, 1.0, (sum / m + 66) / 40) : 0.0f;
        energy[k] += (to - energy[k]) * (float) jmin (1.0, dt * (to > energy[k] ? 7 : 2.2));   // rises softly, falls slowly: a breath, not a flicker
    }
    repaint();
}

void Logo::paint (Graphics& g)
{
    if (letters.isEmpty())
    {
        GlyphArrangement line; line.addLineOfText (face (21, true).withExtraKerningFactor (0.14f), "GROOVE EQ", 5, 24);
        for (int i = 0; i < line.getNumGlyphs(); ++i) if (! line.getGlyph (i).isWhitespace()) { Path p; line.getGlyph (i).createPath (p); letters.add (p); }
    }
    const float W = (float) getWidth(), sheen = (float) std::fmod (ed.spin / 9, 1.0) * (W + 500) - 90;   // a glint crosses every nine seconds
    const auto colours = light (1, 1, 0.1f);
    for (int k = 0; k < jmin (8, letters.size()); ++k)
    {
        const auto& p = letters.getReference (k); const float e = energy[k];
        const auto tone = colours.getColourAtPosition ((k + 0.5) / 8);
        g.setColour (Colours::black.withAlpha (0.6f)); g.fillPath (p, AffineTransform::translation (0.8f, 1.2f));
        for (float w : { 7.0f, 4.0f, 2.0f }) { g.setColour (tone.withAlpha (0.11f * e)); g.strokePath (p, PathStrokeType (w, PathStrokeType::curved)); }
        const auto body = p.getBounds();
        g.setGradientFill (ColourGradient (Colours::white, 0, body.getY(), Colour (0xffe6dbe8).interpolatedWith (tone.brighter (0.4f), 0.15f + 0.6f * e), 0, body.getBottom(), false));
        g.fillPath (p);
        if (const float d = std::abs (body.getCentreX() - sheen); d < 26) { g.setColour (col::core.withAlpha (0.4f * (1 - d / 26))); g.fillPath (p); }
    }
}
void Logo::mouseUp (const MouseEvent&) { ed.showAbout (true); }

// ---- the level ladders ----
void Meter::feed (float peak, double dt)
{
    const float v = Decibels::gainToDecibels (peak, -100.0f);
    db = jmax (v, db - (float) (dt * 40));
    heldFor += dt;
    if (v >= held) { held = v; heldFor = 0; } else if (heldFor > 1.2) held = jmax (db, held - (float) (dt * 30));
}

void Meter::paint (Graphics& g)
{
    const int H = getHeight() - 16, n = H / cell;
    for (int i = 0; i < n; ++i)
    {
        const float at = lo + (hi - lo) * ((float) i + 0.5f) / (float) n, half = (hi - lo) / (float) n / 2;
        const Colour c = at > 0 ? col::over : at > -6 ? Colour (0xffffc14d) : col::core;
        const bool lit = db >= at, top = held > lo && std::abs (held - at) <= half;
        g.setColour (lit || top ? c : c.withAlpha (0.1f));
        if (dark) g.setColour (col::seam.withAlpha (0.35f));
        g.fillRect (6, H - cell * (i + 1) + 1, getWidth() - 12, cell - 2);
    }
    g.setColour (col::dim); g.setFont (face (10, true)); g.drawText (label, 0, H + 2, getWidth(), 14, Justification::centred, false);
}

// ---- the loop ----
LoopStrip::LoopStrip (Editor& e) : ed (e)
{
    setTooltip ("what " + e.proc.app.name + " last played, and the part that loops. Drag an end to trim it, drag across for another part, double-click for all of it");
}
float LoopStrip::xOf (int s) const   { return (float) getWidth() * (float) s / (float) jmax (1, ed.proc.take.length.load()); }
int LoopStrip::sampleAt (float x) const { const int n = ed.proc.take.length; return jlimit (0, n, (int) ((double) x / getWidth() * n)); }
int LoopStrip::near (float x) const
{
    const float a = std::abs (x - xOf (ed.proc.take.start())), b = std::abs (x - xOf (ed.proc.take.end()));
    return jmin (a, b) > 7 ? 0 : a < b ? 1 : 2;
}
void LoopStrip::mouseMove (const MouseEvent& e)
{
    setMouseCursor (ed.proc.take.length == 0 ? MouseCursor::NormalCursor : near (e.position.x) ? MouseCursor::LeftRightResizeCursor : MouseCursor::IBeamCursor);
}
void LoopStrip::mouseDown (const MouseEvent& e)
{
    if (ed.proc.take.length == 0 || ! ed.proc.hostIdle()) return;
    grip = near (e.position.x);
    if (grip == 0) { grip = 3; anchor = sampleAt (e.position.x); }
}
void LoopStrip::mouseDrag (const MouseEvent& e)
{
    auto& t = ed.proc.take; const int s = sampleAt (e.position.x), least = (int) (t.rate * 0.03);   // 30 ms at the shortest
    if (grip == 1) t.from = jlimit (0, jmax (0, t.end() - least), s);
    if (grip == 2) t.to = jlimit (jmin (t.length.load(), t.start() + least), t.length.load(), s);
    if (grip == 3 && std::abs (s - anchor) >= least) { t.from = jmin (s, anchor); t.to = jmax (s, anchor); }
}
void LoopStrip::mouseDoubleClick (const MouseEvent&) { ed.proc.take.from = 0; ed.proc.take.to = 0; }

void LoopStrip::paint (Graphics& g)
{
    auto& t = ed.proc.take;
    const auto r = getLocalBounds().toFloat().reduced (1); const float mid = r.getCentreY();
    const auto shape = plate (r, 10, 3);
    const int n = t.length, W = getWidth();
    const bool idle = ed.proc.hostIdle(), running = ed.proc.looping;
    g.setColour (col::pit); g.fillPath (shape);
    if (n > 0)
    {
        Graphics::ScopedSaveState keep (g); g.reduceClipRegion (shape);
        const float a = xOf (t.start()), b = xOf (t.end());
        g.setColour (col::core.withAlpha (running ? 0.14f : 0.07f)); g.fillRect (a, 0.0f, b - a, (float) getHeight());
        for (int x = 1; x < W; x += 3)
        {
            const int i0 = (int) ((int64) n * x / W / Take::bin), i1 = jmax (i0 + 1, (int) ((int64) n * (x + 3) / W / Take::bin));
            float v = 0; for (int i = i0; i < i1 && i * Take::bin < n; ++i) v = jmax (v, t.peaks[(size_t) i].load (std::memory_order_relaxed));
            const float h = jmax (1.0f, std::sqrt (jmin (1.0f, v)) * (r.getHeight() - 8));
            const bool inside = (float) x >= a && (float) x <= b;
            g.setColour (inside ? col::core.withAlpha (0.85f) : col::dim.withAlpha (0.35f)); g.fillRect ((float) x, mid - h / 2, 2.0f, h);
        }
        if (idle)
            for (int side = 0; side < 2; ++side)   // the handles
            {
                const float x = side ? b : a, d = side ? -7.0f : 7.0f;
                g.setColour (Colours::white); g.fillRect (jlimit (0.0f, (float) W - 2, x - 1), 0.0f, 2.0f, (float) getHeight());
                Path tab; tab.addTriangle (x, 1, x + d, 1, x, 9); tab.addTriangle (x, (float) getHeight() - 1, x + d, (float) getHeight() - 1, x, (float) getHeight() - 9); g.fillPath (tab);
            }
        if (running)
        {
            const float x = xOf (ed.proc.loopAt);
            g.setColour (col::ember.withAlpha (0.3f)); g.fillRect (x - 3, 0.0f, 6.0f, (float) getHeight()); g.setColour (col::ember); g.fillRect (x - 1, 0.0f, 2.0f, (float) getHeight());
        }
    }
    else
    {
        const String play = ed.proc.app.isAudacity() ? String ("Press Preview, or play a region") : "Play a region in " + ed.proc.app.name + " once";
        g.setColour (ed.loopWanted ? col::core : col::dim); g.setFont (face (12.5f));
        g.drawText (ed.loopWanted ? "Armed. " + play + ": it loops here when playback stops" : play + ". It lands here, ready to loop", getLocalBounds(), Justification::centred, false);
    }
    g.setColour (running ? col::core : col::seam); g.strokePath (shape, PathStrokeType (0.6f));
}

String LoopOut::start()
{
    if (! open)
    {
        const auto error = device.initialiseWithDefaultDevices (0, 2);
        if (error.isNotEmpty() || device.getCurrentAudioDevice() == nullptr) return error.isNotEmpty() ? error : String ("no audio output");
        device.addAudioCallback (this);
        open = true;
    }
    proc.startLoop (false);
    return {};
}
void LoopOut::stop()
{
    proc.looping = false;
    if (open) { device.removeAudioCallback (this); device.closeAudioDevice(); open = false; }
}
void LoopOut::audioDeviceAboutToStart (AudioIODevice* d)
{
    rate = d->getCurrentSampleRate();
    const int room = 8 * d->getCurrentBufferSizeSamples() + 4096;
    feed.setSize (2, room); block.setSize (2, room); have = 0;
    for (auto& r : resample) r.reset();
}
void LoopOut::audioDeviceIOCallbackWithContext (const float* const*, int, float* const* out, int outs, int n, const AudioIODeviceCallbackContext&)
{
    for (int ch = 0; ch < outs; ++ch) if (out[ch] != nullptr) FloatVectorOperations::clear (out[ch], n);
    if (! proc.looping || proc.viaHost) { have = 0; return; }
    const double ratio = proc.take.rate / rate;   // the take's samples for one of the device's
    const int want = (int) std::ceil (n * ratio) + 4;
    if (want > feed.getNumSamples() || outs < 1) return;
    if (want > have)
    {
        AudioBuffer<float> more (feed.getArrayOfWritePointers(), 2, have, want - have);
        proc.loopBlock (more, 2, want - have); have = want;
    }
    int used = n;
    for (int ch = 0; ch < 2; ++ch)
    {
        if (std::abs (ratio - 1) < 1e-9) block.copyFrom (ch, 0, feed, ch, 0, n);
        else used = resample[ch].process (ratio, feed.getReadPointer (ch), block.getWritePointer (ch), n);
        if (outs >= 2) { if (out[ch] != nullptr) FloatVectorOperations::copy (out[ch], block.getReadPointer (ch), n); }
        else if (out[0] != nullptr) FloatVectorOperations::addWithMultiply (out[0], block.getReadPointer (ch), 0.5f, n);
    }
    have = jmax (0, have - used);
    for (int ch = 0; ch < 2; ++ch) std::memmove (feed.getWritePointer (ch), feed.getReadPointer (ch, used), sizeof (float) * (size_t) have);
}

// ---- the panel ----
Editor::Editor (Processor& p)
    : AudioProcessorEditor (p), proc (p),
      loopBtn ("LOOP", Btn::toggle, "round and round the last thing played, through the EQ, while " + p.app.name + " is stopped. Playing there takes over; a new region replaces the loop. The space bar does the same"),
      power ("ON", Btn::toggle, "the EQ in (on), or bypassed (off). Its bands are kept either way"),
      scale ("", Btn::plain, "the graph's gain scale (the view only: no sound changes)"),
      spec ("ANALYZER", Btn::toggle, "the live spectrum: what goes into the EQ (dim) and what comes out (bright)"),
      flat ("FLAT", Btn::warn, "remove every band, and put OUTPUT, DRIVE and MIX back (click twice)"),
      ask ("?", Btn::toggle, "the controls, and how to loop"),
      aboutBtn ("ABOUT", Btn::plain, "whose this is, and its licence"),
      bandOn ("ON", Btn::toggle, "this band in (on), or bypassed (off)"),
      slope ("", Btn::type, "how steep the cut is: click for 12, 24, 36, 48 dB per octave"),
      removeBtn ("REMOVE", Btn::warn, "remove this band (or option-click its node, or right-click it)"),
      matchBtn ("MATCH", Btn::toggle, "level match: on, DRIVE changes the sound and not the loudness. Off, DRIVE also turns it up"),
      freq ("FREQ", col::core, false, text::hz, text::hertz),
      gain ("GAIN", col::core, true, text::db, text::number),
      q ("Q", col::core, false, text::q, text::number),
      output ("OUTPUT", col::core, true, text::db, text::number),
      drive ("DRIVE", col::core, false, text::pct, text::number),
      mix ("MIX", col::core, false, text::pct, text::number)
{
    const auto& saved = proc.state.state;
    range = saved.getProperty ("viewRange", 12);
    if (range != 6 && range != 24 && range != 30) range = 12;
    analyzer = saved.getProperty ("viewAnalyzer", true);
    quiet = nudge.closed = Quiet::get();
    helpOn = ! quiet && (bool) saved.getProperty ("viewHelp", true);

    for (auto* c : std::initializer_list<Component*> { &shell, &eye, &logo, &graph, &help, &nudge, &meterIn, &meterOut, &loop, &loopBtn, &power, &scale, &spec, &flat, &ask, &aboutBtn, &output, &drive, &mix, &matchBtn, &meterDrive }) addAndMakeVisible (c);
    meterIn.label = "IN"; meterIn.setTooltip ("the level going into the EQ");
    meterOut.label = "OUT"; meterOut.setTooltip ("the level coming out; red is over 0 dB");
    meterDrive.label = "DRIVE LEVEL"; meterDrive.lo = -24; meterDrive.hi = 18; meterDrive.cell = 6;
    meterDrive.setTooltip ("how hard DRIVE is pushing: amber, it is starting to bend; red, it is saturating. This is not the level coming out: that is OUT");
    drive.hint = "Go ahead. See red."; mix.hint = "Less than 100 % lays the untouched sound under it";
    matchBtn.onClick = [this] { set (proc.match, proc.match->getValue() > 0.5f ? 0 : 1); refresh(); };
    loopBtn.onClick = [this] { toggleLoop(); };
    aboutBtn.onClick = [this] { showAbout (true); };
    for (auto* l : { &loopText, &bandText })
    {
        l->setFont (face (12.5f, true)); l->setColour (Label::textColourId, col::txt); l->setInterceptsMouseClicks (false, false); addAndMakeVisible (l);
    }
    loopText.setMinimumHorizontalScale (0.7f);
    for (auto* c : std::initializer_list<Component*> { &bandOn, &slope, &removeBtn, &freq, &gain, &q }) addChildComponent (c);
    for (int i = 0; i < eq::maxBands; ++i)
    {
        auto* b = chips.add (new Btn (String (i + 1), Btn::chip, {}));
        b->colour = col::band[i]; b->onClick = [this, i] { select (i); }; addChildComponent (b);
    }
    for (int i = 0; i < eq::numTypes; ++i)
    {
        auto* b = types.add (new Btn (eq::labels[i], Btn::type, {}));
        b->onClick = [this, i] { setType (i); }; addChildComponent (b);
    }
    // The hardware each style emulates, said in its tooltip and nowhere else (tools/check.mjs holds to that)
    const char* const emulates[eq::numModels] = { "", "Pultec", "Neve 1073", "API 550", "SSL 4000" };
    for (int i = 0; i < eq::numModels; ++i)
    {
        const String line (eq::styles[i].line);
        auto* b = models.add (new Btn (eq::styles[i].name, Btn::toggle, *emulates[i] ? "Emulation: " + String (emulates[i]) + ". " + line : line));
        b->onClick = [this, i] { setModel (i); }; addAndMakeVisible (b);
    }
    slope.onClick = [this]
    {
        if (sel >= 0) set (proc.slots[(size_t) sel].slope, (proc.band (sel).slope / 12) % eq::maxStages);   // 12, 24, 36, 48 and round again
        refresh();
    };
    ask.onClick = [this] { showHelp (help.open <= 0); };
    power.onClick = [this] { set (proc.power, powered() ? 0 : 1); refresh(); };
    scale.onClick = [this] { range = range == 6 ? 12 : range == 12 ? 24 : range == 24 ? 30 : 6; view ("viewRange", range); refresh(); };
    spec.onClick = [this] { analyzer = ! analyzer; view ("viewAnalyzer", analyzer); refresh(); };
    flat.onClick = [this]
    {
        if (now() > armed) { armed = now() + 2; refresh(); return; }
        armed = 0;
        for (auto& s : proc.slots) set (s.used, 0);
        set (proc.output, 0); set (proc.drive, 0); set (proc.mix, 100);
        select (-1);
    };
    bandOn.onClick = [this] { if (sel >= 0) set (proc.slots[(size_t) sel].on, proc.band (sel).on ? 0 : 1); refresh(); };
    removeBtn.onClick = [this] { if (sel >= 0) remove (sel); };
    output.attach (proc.output, 0, {}, col::core);

    for (int i = eq::maxBands; --i >= 0;) if (proc.band (i).used) sel = i;
    setResizable (true, true);
    const int w = saved.getProperty ("shellW", 1040), h0 = saved.getProperty ("shellH", 680), h = h0 + (saved.hasProperty ("viewStyles") ? 0 : 116);   // read first: the limits resize, and that saves
    view ("viewStyles", true);   // the window has the styles' row: one kept from 0.6 is made that much taller, once
    setResizeLimits (960, 736, 2400, 1500);
    setSize (jlimit (960, 2400, w), jlimit (736, 1500, h));
    refresh();
    addChildComponent (about);   // last: over everything
    setWantsKeyboardFocus (true);
    startTimerHz (60);
}

void Editor::showHelp (bool on)   // closed, it stays closed (and is remembered) until asked for
{
    helpOn = helpAsked = on; if (on) help.tab = Help::controls;
    view ("viewHelp", on);
    if (! on && quiet) nudge.closed = true;   // ticked, and closed: that is the last of both
}
void Editor::setQuiet (bool on)
{
    quiet = on; Quiet::set (on);
    if (! on) view ("viewHelp", true);   // wanted again, in this project too
}
void Editor::closeNudge() { nudge.closed = true; if (quiet) helpOn = false; }

Editor::~Editor() { loopOut.stop(); }

void Editor::toggleLoop()
{
    loopWanted = ! loopWanted; hurry = loopWanted;   // asked for by hand, it does not wait for a Preview to finish
    loopError.clear();
    if (! loopWanted) loopOut.stop();
    refresh();
}

bool Editor::keyPressed (const KeyPress& k)
{
    if (k == KeyPress::spaceKey) { toggleLoop(); return true; }
    if (k == KeyPress::escapeKey && about.wanted) { showAbout (false); return true; }
    return false;
}

bool Editor::anyBand() const { for (int i = 0; i < eq::maxBands; ++i) if (proc.band (i).used) return true; return false; }

void Editor::set (RangedAudioParameter* p, double v)
{
    p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 ((float) v)); p->endChangeGesture();
}

void Editor::setType (int t)
{
    if (sel < 0) return;
    const auto b = proc.band (sel); const auto& s = proc.slots[(size_t) sel];
    if (b.type == t) return;
    if (eq::isCut (t) != eq::isCut (b.type)) set (s.q, eq::isCut (t) ? eq::flatQ : 1);   // a cut's Q is resonance: start it flat
    set (s.type, t);
    refresh();
}

void Editor::setModel (int m) { if (m != model()) set (proc.style, m); refresh(); }

void Editor::add (double f, double g)
{
    for (int i = 0; i < eq::maxBands; ++i)
    {
        if (proc.band (i).used) continue;
        const auto& s = proc.slots[(size_t) i];
        const int t = f < 30 ? eq::lowcut : f > 15000 ? eq::highcut : eq::bell;
        set (s.type, t); set (s.freq, jlimit (fLo, fHi, f)); set (s.gain, t == eq::bell ? jlimit (-30.0, 30.0, g) : 0);
        set (s.q, t == eq::bell ? 1 : eq::flatQ); set (s.slope, 1); set (s.atten, 0); set (s.on, 1);
        set (s.used, 1);   // last: the band sounds only once it is whole
        select (i);
        return;
    }
}

void Editor::remove (int i)
{
    set (proc.slots[(size_t) i].used, 0);
    graph.hover = -1;
    if (sel == i)
    {
        sel = -1;
        for (int k = 0; k < eq::maxBands; ++k) if (proc.band (k).used && (sel < 0 || k < i)) sel = k;
    }
    refresh();
}

// Everything the panel shows, from the parameters: the host may move them too
void Editor::refresh()
{
    if (sel >= 0 && ! proc.band (sel).used) sel = -1;
    const auto b = sel >= 0 ? proc.band (sel) : eq::Band();
    power.set (powered()); spec.set (analyzer); loopBtn.set (loopWanted);
    scale.setButtonText (String::charToString ((juce_wchar) 0xb1) + String (range) + " dB");
    const bool sure = now() < armed;
    flat.set (sure); flat.setButtonText (sure ? "SURE?" : "FLAT");
    String key; key << sel << (sel >= 0 ? b.type : -1) << "/" << (int) eq::hasAtten (model(), b.type) << "/";
    for (int i = 0; i < eq::maxBands; ++i)
    {
        const auto x = proc.band (i);
        key << (int) x.used;
        chips[i]->set (x.on, i == sel);
        chips[i]->setTooltip ("band " + String (i + 1) + ": " + eq::labels[x.type] + " " + text::hz (x.freq) + (x.on ? "" : " (bypassed)"));
    }
    bandOn.set (sel >= 0 && b.on);
    for (int i = 0; i < types.size(); ++i) { types[i]->tint (sel >= 0 ? col::band[sel] : col::core); types[i]->set (sel >= 0 && b.type == i); }
    slope.setButtonText (String (b.slope) + " dB/oct");
    if (key != stripKey)
    {
        stripKey = key;
        if (sel >= 0)
        {
            const auto& s = proc.slots[(size_t) sel];
            const auto tone = col::band[sel];
            freq.attach (s.freq, 1000, {}, tone);
            gain.attach (s.gain, 0, eq::hasGain (b.type) ? String() : String ("a ") + eq::labels[b.type] + " has no gain", tone);
            const bool atten = eq::hasAtten (model(), b.type);   // the shelves have no Q: here that dial is the other half of the circuit
            q.label = atten ? "ATTEN" : "Q"; q.show = atten ? text::cut : text::q; q.parse = atten ? text::less : text::number;
            q.hint = atten ? "It takes the lows away while GAIN adds them: the two do not cancel, and a dip opens above" : "";
            if (atten) q.attach (s.atten, 0, {}, tone);
            else q.attach (s.q, eq::isCut (b.type) ? eq::flatQ : 1, eq::hasQ (b.type) ? "" : "the shelves have a fixed slope: no Q", tone);
        }
        else { q.label = "Q"; for (auto* k : { &freq, &gain, &q }) k->attach (proc.slots[0].freq, 1000, "select a band first", col::dim); }
        layoutStrip();
    }
    const int m = model(); const bool styled = m != eq::clean;
    for (int i = 0; i < models.size(); ++i) models[i]->set (i == m);
    matchBtn.set (styled && proc.match->getValue() > 0.5f);
    if (m != styleShown)
    {
        styleShown = m;
        const String why = styled ? "" : "CLEAN has none: choose another style first";
        drive.attach (proc.drive, 0, why, col::core); mix.attach (proc.mix, 100, why, col::core);
        matchBtn.setEnabled (styled); matchBtn.setAlpha (styled ? 1.0f : 0.35f); meterDrive.dark = ! styled; meterDrive.repaint();
        shell.repaint();
    }
    for (auto* k : { &freq, &gain, &q, &output, &drive, &mix }) k->refresh();
}

void Editor::timerCallback()
{
    const double t = now(), dt = lastTick > 0 ? jmin (0.1, t - lastTick) : 1.0 / 60;
    lastTick = t; spin += dt;
    if (proc.looping && proc.viaHost && ! proc.arriving()) proc.looping = false;   // it has stopped calling: over to our own output
    if (passes != proc.passes) { passes = proc.passes; hurry = false; regrab = 1; }
    if (proc.app.isAudacity() && isShowing())   // so the space bar reaches LOOP: as the window opens, and after Preview has had the keyboard
    {
        const bool previewed = regrab == 1 && proc.take.length > 0 && proc.hostIdle();
        if (previewed && proc.previewLeft() > 0) regrab = 2;
        if (! focused || (regrab == 2 && proc.previewLeft() == 0)) { focused = true; regrab = 0; if (! hasKeyboardFocus (true)) grabKeyboardFocus(); }
    }
    if (loopWanted && ! proc.looping && (hurry || proc.previewLeft() == 0) && proc.hostIdle() && proc.take.length > proc.take.rate * 0.03)
    {
        if (proc.arriving()) proc.startLoop (true); else loopError = loopOut.start();
        if (loopError.isNotEmpty()) loopWanted = false;
    }
    refresh();
    idleFor = sel < 0 ? idleFor + dt : 0;   // a moment's wait: the first click of a double-click deselects too
    const bool silent = proc.app.isAudacity() && proc.take.length == 0 && ! nudge.closed;
    nudge.step (dt, silent && ! helpAsked && help.open <= 0);
    about.step (dt);
    help.step (dt, helpAsked || (helpOn && idleFor > 0.5 && ! silent), graph.hover >= 0 || graph.drag >= 0);
    ask.set (help.open > 0);
    const float in = proc.peakIn.exchange (0), out = proc.peakOut.exchange (0);
    meterIn.feed (in, dt); meterOut.feed (out, dt);
    meterDrive.feed (proc.peakDrive.exchange (0), dt);
    eye.on = powered(); eye.level = jlimit (0.0f, 1.0f, (meterOut.db + 48) / 48);
    eye.angle = (float) std::fmod (eye.angle + (eye.on ? dt * (0.5 + 2 * eye.level) : 0), eq::pi * 20);
    graph.analyse (dt); logo.step (dt);
    for (auto* c : std::initializer_list<Component*> { &graph, &eye, &meterIn, &meterOut, &meterDrive, &loop }) c->repaint();

    String s = loopError;
    if (s.isEmpty() && proc.take.length > 0)
        s = (proc.looping ? "LOOPING " : proc.hostIdle() ? "TAKE " : "CAPTURING ") + String ((proc.take.end() - proc.take.start()) / proc.take.rate, 2) + " s";
    loopText.setText (s, dontSendNotification);
}

void Editor::resized()
{
    const int W = getWidth(), H = getHeight(), pad = 16;
    shell.setBounds (getLocalBounds()); about.setBounds (getLocalBounds());
    eye.setBounds (14, 4, 38, 38);
    logo.setBounds (52, 5, 176, 36);
    int x = W - 22;
    auto put = [&] (Btn& b, int w) { x -= w; b.setBounds (x, 10, w, 25); x -= 5; };
    put (flat, 62); put (spec, spec.width()); put (scale, 74); put (power, power.width() + 6); put (ask, 28); put (aboutBtn, 66);

    const int y = 54;
    loopBtn.setBounds (pad + 8, y + 2, 70, 36);
    loopText.setBounds (W - pad - 126, y + 2, 118, 36);
    loop.setBounds (pad + 86, y, W - 2 * pad - 86 - 132, 40);

    const int deckY = H - 242, gy0 = y + 50;
    meterIn.setBounds (pad - 4, gy0, 24, deckY - 10 - gy0);
    meterOut.setBounds (W - pad - 20, gy0, 24, deckY - 10 - gy0);
    graph.setBounds (pad + 22, gy0, W - 2 * pad - 44, deckY - 10 - gy0);
    const auto sky = graph.getBounds().withHeight (graph.getHeight() / 2);   // over the 0 dB line
    const int popH = jmax (206, jmin (190 + Quiet::strip, sky.getHeight() - 4));   // in the smallest windows it reaches a little below the line
    help.setBounds (sky.withSizeKeepingCentre (jmin (640, sky.getWidth() - 60), popH).withY (sky.getY() + jmax (2, (sky.getHeight() - popH) / 2)));
    nudge.setBounds (help.getBounds());
    deckOut = { W - pad - 94, deckY, 94, 108 };
    deckKnobs = { deckOut.getX() - 8 - 256, deckY, 256, 108 };
    const int y2 = deckY + 116;
    deckStyle = { pad, y2, deckKnobs.getX() - 8 - pad, 108 }; deckDrive = deckKnobs.withY (y2); deckMeter = deckOut.withY (y2);
    {
        auto in = deckStyle.reduced (14, 12); const int gap2 = 6, count = models.size(); const float w = (float) (in.getWidth() - (count - 1) * gap2) / (float) count;
        for (int i = 0; i < count; ++i) models[i]->setBounds (Rectangle<float> ((float) in.getX() + (float) i * (w + gap2), (float) in.getY() + 46, w, 38).toNearestInt());
        plaque = models[eq::vacuum]->getBounds().getUnion (models[eq::edge]->getBounds()).withY (in.getY() + 4).withHeight (30);
    }
    drive.setBounds (deckDrive.getX() + 8, y2 + 7, 80, 94); mix.setBounds (deckDrive.getX() + 88, y2 + 7, 80, 94);
    matchBtn.setBounds (deckDrive.getX() + 172, y2 + 35, 72, 38);
    meterDrive.setBounds (deckMeter.reduced (8, 7));
    layoutStrip();
    view ("shellW", W); view ("shellH", H);
}

void Editor::layoutStrip()
{
    const int pad = 16, deckY = deckOut.getY();
    const bool band = sel >= 0, cut = band && eq::isCut (proc.band (sel).type);
    deck = { pad, deckY, deckKnobs.getX() - 8 - pad, 108 };
    output.setBounds (deckOut.reduced (8, 7));
    // one grid of seven equal keys across the panel: the shapes fill the lower row; the upper has the band's name, a
    // cut's slope, then at the right the band numbers, ON and REMOVE
    const auto in = deck.reduced (14, 12); const int gap = 6, rowH = 38; const float cell = (float) (in.getWidth() - 6 * gap) / 7;
    auto key = [&] (int column, int row) { return Rectangle<float> ((float) in.getX() + (float) column * (cell + gap), (float) in.getY() + (float) row * (rowH + 8), cell, (float) rowH).toNearestInt(); };
    int used = 0; for (int i = 0; i < chips.size(); ++i) used += proc.band (i).used ? 1 : 0;
    const int chipW = 28; int x = key (5, 0).getX() - gap - used * chipW;
    for (int i = 0; i < chips.size(); ++i)
    {
        chips[i]->setVisible (proc.band (i).used);
        if (chips[i]->isVisible()) { chips[i]->setBounds (x, in.getY() + (rowH - 28) / 2, 28, 28); x += chipW; }
    }
    for (int i = 0; i < types.size(); ++i) { types[i]->setVisible (true); types[i]->setBounds (key (i, 1)); }
    bandText.setBounds (key (0, 0));
    bandText.setText (band ? "BAND " + String (sel + 1) : String ("NO BAND"), dontSendNotification);
    bandText.setColour (Label::textColourId, band ? col::band[sel] : col::dim);
    for (auto* c : std::initializer_list<Component*> { &bandOn, &removeBtn }) { c->setEnabled (band); c->setAlpha (band ? 1.0f : 0.35f); }
    for (auto* c : types) { c->setEnabled (band); c->setAlpha (band ? 1.0f : 0.35f); }
    slope.setVisible (cut); slope.setBounds (key (1, 0));
    bandOn.setVisible (true); bandOn.setBounds (key (5, 0));
    removeBtn.setVisible (true); removeBtn.setBounds (key (6, 0));
    x = deckKnobs.getX() + 8;
    for (auto* k : { &freq, &gain, &q }) { k->setVisible (true); k->setBounds (x, deckY + 7, 80, 94); x += 80; }
    shell.repaint();
}
