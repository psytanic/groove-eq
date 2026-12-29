// Groove EQ. Copyright (C) 2026 Funky New Media
// SPDX-License-Identifier: AGPL-3.0-only
// Free software, with no warranty: see LICENSE.
#include "Processor.h"
#include "Editor.h"

using namespace juce;

static float sig4 (float v)
{
    if (v == 0.0f) return 0.0f;
    const double k = std::pow (10.0, 3 - (int) std::floor (std::log10 (std::abs ((double) v))));
    return (float) (std::round (v * k) / k);
}
static float r1 (float v) { return std::round (v * 10.0f) / 10.0f; }

static NormalisableRange<float> logRange (float lo, float hi)
{
    return { lo, hi,
             [] (float a, float b, float t) { return a * std::pow (b / a, t); },
             [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); },
             [] (float a, float b, float v) { return jlimit (a, b, sig4 (v)); } };
}
static NormalisableRange<float> dbRange (float lo, float hi)
{
    return { lo, hi,
             [] (float a, float b, float t) { return a + (b - a) * t; },
             [] (float a, float b, float v) { return (v - a) / (b - a); },
             [] (float a, float b, float v) { return jlimit (a, b, r1 (v)); } };
}

static NormalisableRange<float> percent() { return dbRange (0, 100); }

static AudioProcessorValueTreeState::ParameterLayout layout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    int hint = 1;
    auto flt = [&] (const String& id, const String& name, NormalisableRange<float> r, float def, String (*show) (double), double (*parse) (const String&))
    {
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, hint }, name, r, def, AudioParameterFloatAttributes()
            .withStringFromValueFunction ([show] (float v, int) { return show (v); })
            .withValueFromStringFunction ([parse] (const String& s) { return (float) parse (s); })));
    };
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "power", 1 }, "EQ On", true));
    flt ("output", "Output", dbRange (-24, 24), 0, text::db, text::number);
    StringArray types (eq::labels, eq::numTypes);
    for (int i = 1; i <= eq::maxBands; ++i)
    {
        const String id = "b" + String (i) + "_", nm = "Band " + String (i) + " ";
        l.add (std::make_unique<AudioParameterBool>   (ParameterID { id + "used", 1 }, nm + "Used", false));
        l.add (std::make_unique<AudioParameterBool>   (ParameterID { id + "on", 1 }, nm + "On", true));
        l.add (std::make_unique<AudioParameterChoice> (ParameterID { id + "type", 1 }, nm + "Type", types, 0));
        flt (id + "freq", nm + "Freq", logRange (20, 20000), 1000, text::hz, text::hertz);
        flt (id + "gain", nm + "Gain", dbRange (-30, 30), 0, text::db, text::number);
        flt (id + "q", nm + "Q", logRange (0.1f, 30), 1, text::q, text::number);
        l.add (std::make_unique<AudioParameterChoice> (ParameterID { id + "slope", 1 }, nm + "Slope",
                                                       StringArray { "12 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct" }, 1));
    }
    // 1.0's own, after all of 0.6's and marked 2, so a session made with 0.6 finds its automation where it was
    hint = 2;
    StringArray models; for (const auto& m : eq::styles) models.add (m.name);
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "model", 2 }, "Model", models, 0));
    flt ("drive", "Drive", percent(), 0, text::pct, text::number);
    flt ("mix", "Mix", percent(), 100, text::pct, text::number);
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "match", 2 }, "Level Match", true));
    for (int i = 1; i <= eq::maxBands; ++i) flt ("b" + String (i) + "_atten", "Band " + String (i) + " Atten", dbRange (0, 20), 0, text::cut, text::less);
    return l;
}

void Tap::push (const AudioBuffer<float>& b, int channels, int samples)
{
    auto w = at.load (std::memory_order_relaxed);
    for (int i = 0; i < samples; ++i)
    {
        float v = 0;
        for (int ch = 0; ch < channels; ++ch) v += b.getSample (ch, i);
        data[(size_t) (w++ & (size - 1))].store (channels > 1 ? v / (float) channels : v, std::memory_order_relaxed);
    }
    at.store (w, std::memory_order_release);
}

Processor::Processor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo()).withOutput ("Output", AudioChannelSet::stereo())),
      state (*this, nullptr, "GrooveEQ", layout())
{
    power = state.getParameter ("power");
    output = state.getParameter ("output");
    style = state.getParameter ("model"); drive = state.getParameter ("drive"); mix = state.getParameter ("mix"); match = state.getParameter ("match");
    for (int i = 0; i < eq::maxBands; ++i)
    {
        auto p = [&] (const char* k) { return state.getParameter ("b" + String (i + 1) + "_" + k); };
        slots[(size_t) i] = { p ("used"), p ("on"), p ("type"), p ("freq"), p ("gain"), p ("q"), p ("slope"), p ("atten") };
    }
    eq::Halfband<20>::table(); eq::Halfband<5>::table();   // worked out here, not in the first block
    state.addParameterListener ("model", this);
}
Processor::~Processor() { state.removeParameterListener ("model", this); cancelPendingUpdate(); }

void Processor::handleAsyncUpdate() { if (host.sr > 0) setLatencySamples (eq::delayOf (model(), host.sr)); }

eq::Band Processor::band (int i) const
{
    const auto& s = slots[(size_t) i];
    eq::Band b;
    b.used = s.used->getValue() > 0.5f;
    b.on = s.on->getValue() > 0.5f;
    b.type = roundToInt (real (s.type));
    b.slope = 12 * (1 + roundToInt (real (s.slope)));
    b.freq = real (s.freq); b.gain = real (s.gain); b.q = real (s.q); b.atten = real (s.atten);
    return b;
}

eq::Settings Processor::settings() const
{
    eq::Settings s;
    s.model = model(); s.power = power->getValue() > 0.5f; s.match = match->getValue() > 0.5f;
    for (int i = 0; i < eq::maxBands; ++i) s.bands[(size_t) i] = band (i);
    s.trim = std::pow (10.0, real (output) / 20.0); s.drive = real (drive) / 100.0; s.mix = real (mix) / 100.0;
    return s;
}

bool Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto o = l.getMainOutputChannelSet();
    return o == l.getMainInputChannelSet() && (o == AudioChannelSet::mono() || o == AudioChannelSet::stereo());
}

void Processor::prepareToPlay (double rate, int)
{
    host.sr = rate;
    host.fresh = true;
    newTake = true;   // the next block starts one; until then the last take stands
    looping = false;
    take.prepare (rate);
    setLatencySamples (eq::delayOf (model(), rate));
}

// Is the host playing? One with a transport says so. Any other counts as playing whenever it calls.
bool Processor::hostRolling (bool& wentBack)
{
    wentBack = false;
    auto* head = getPlayHead();
    const auto at = head != nullptr ? head->getPosition() : Optional<AudioPlayHead::PositionInfo>();
    if (! at.hasValue()) return true;
    if (at->getIsPlaying()) tellsTransport = true;
    if (! tellsTransport) return true;
    if (const auto t = at->getTimeInSamples()) { wentBack = *t < lastTime; lastTime = *t; }
    return at->getIsPlaying();
}

void Processor::processBlock (AudioBuffer<float>& buf, MidiBuffer&)
{
    const int n = buf.getNumSamples(), chans = jmin (2, getTotalNumInputChannels(), buf.getNumChannels());
    if (n == 0 || chans == 0) return;
    bool wentBack = false;
    const bool roll = hostRolling (wentBack), pass = roll && (hostIdle() || newTake);
    rolling = roll; released = false; lastBlock = Time::getMillisecondCounter();

    if (! roll && looping && viaHost && ! isNonRealtime())
    {
        host.fresh = true;
        loopBlock (buf, chans, n);
        return;
    }
    looping = false;
    if (roll && ! (tellsTransport && isNonRealtime()))   // a bounce is not a take
    {
        if (pass) { newTake = false; full = false; take.clear(); passStart = lastBlock.load(); ++passes; }   // playback starting: a new pass, a new take
        else if (wentBack) full = true;
        if (! full) take.add (buf, chans, n);
    }
    sound (host, buf, chans, n);
}

int Processor::previewLeft() const
{
    if (tellsTransport || take.rate <= 0) return 0;
    const int sounds = (int) (1000.0 * take.length / take.rate), took = (int) (lastBlock - passStart);
    if (took > sounds / 2) return 0;   // it came at the speed of sound: it has been heard
    return jmax (0, sounds + 700 - (int) (Time::getMillisecondCounter() - passStart));
}

void Processor::startLoop (bool throughHost)
{
    if (take.length < 64 || ! hostIdle()) return;
    loop.sr = take.rate; loop.fresh = true;
    loopAt = take.start();
    viaHost = throughHost;
    looping = true;
}

void Processor::loopBlock (AudioBuffer<float>& b, int chans, int n)
{
    b.clear (0, n);
    {
        const SpinLock::ScopedTryLockType hold (take.lock);
        if (! looping || ! hold.isLocked()) return;
        const int from = take.start(), to = take.end(), len = to - from;
        if (len < 64) return;
        const int fade = jmin ((int) (take.rate * 0.003), len / 4);   // 3 ms at each end, so the seam never clicks
        int at = loopAt;
        for (int i = 0; i < n; ++i, ++at)
        {
            if (at < from || at >= to) at = from;
            const float g = jmin (1.0f, (float) (jmin (at - from, to - 1 - at) + 1) / (float) (fade + 1));
            const float l = g * take.data[0][at].load (std::memory_order_relaxed), rr = g * take.data[1][at].load (std::memory_order_relaxed);
            if (chans > 1) { b.setSample (0, i, l); b.setSample (1, i, rr); } else b.setSample (0, i, (l + rr) / 2);
        }
        loopAt = at;
    }
    sound (loop, b, chans, n);
}

static void peak (std::atomic<float>& p, const AudioBuffer<float>& b, int chans, int n)
{
    float v = p.load();
    for (int ch = 0; ch < chans; ++ch) v = jmax (v, b.getMagnitude (ch, 0, n));
    p = v;
}

void Processor::sound (Chain& c, AudioBuffer<float>& b, int chans, int n)
{
    ScopedNoDenormals noDenormals;
    pre.push (b, chans, n); peak (peakIn, b, chans, n);
    run (c, b, chans, n);
    post.push (b, chans, n); peak (peakOut, b, chans, n);
}

void Processor::run (Chain& c, AudioBuffer<float>& buf, int chans, int n)
{
    // Started here rather than in prepareToPlay: a host may deliver its settings only with the first block
    const auto want = settings();
    if (c.fresh.exchange (false)) { c.e[c.now].start (want, c.sr); c.fade = -1; }
    double top = 0;
    for (int at = 0; at < n; at += eq::chunk)
    {
        const int len = jmin (eq::chunk, n - at);
        double x[2][eq::chunk];
        for (int ch = 0; ch < chans; ++ch) { const auto* d = buf.getReadPointer (ch, at); for (int i = 0; i < len; ++i) x[ch][i] = d[i]; }
        if (c.fade < 0 && ! c.e[c.now].is (want, c.sr)) { c.e[1 - c.now].start (want, c.sr); c.fade = 0; }   // another style, or ON or OFF: 20 ms across
        if (c.fade < 0) top = jmax (top, c.e[c.now].run (x, chans, len, want));
        else
        {
            double old[2][eq::chunk]; std::memcpy (old, x, sizeof (x));
            c.e[c.now].run (old, chans, len, want); top = jmax (top, c.e[1 - c.now].run (x, chans, len, want));
            const double step = 1 / (0.020 * c.sr);
            for (int ch = 0; ch < chans; ++ch)
                for (int i = 0; i < len; ++i) { const double t = jmin (1.0, c.fade + step * (i + 1)); x[ch][i] = old[ch][i] + (x[ch][i] - old[ch][i]) * t * t * (3 - 2 * t); }
            c.fade += step * len;
            if (c.fade >= 1) { c.now = 1 - c.now; c.fade = -1; }
        }
        for (int ch = 0; ch < chans; ++ch) { auto* d = buf.getWritePointer (ch, at); for (int i = 0; i < len; ++i) d[i] = (float) x[ch][i]; }
    }
    peakDrive = jmax (peakDrive.load(), (float) top);
}

AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }

void Processor::getStateInformation (MemoryBlock& m)
{
    if (auto x = state.copyState().createXml()) copyXmlToBinary (*x, m);
}

void Processor::setStateInformation (const void* d, int n)
{
    if (auto x = getXmlFromBinary (d, n))
        if (x->hasTagName (state.state.getType())) state.replaceState (ValueTree::fromXml (*x));
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Processor(); }
