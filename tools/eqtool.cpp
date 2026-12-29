// Groove EQ. Copyright (C) 2026 Funky New Media
// SPDX-License-Identifier: AGPL-3.0-only
// Free software, with no warranty: see LICENSE.
// The dev tool. `eqtool png <file> [empty]`: the panel, with noise running through it. `eqtool response`: for each EQ on
// stdin (one a line: "out | type freq gain q slope | ..."), the dB it really has at 40 frequencies, from an impulse
// put through the plugin's own processBlock (tools/check.mjs reads it).
#include "../Source/Editor.h"
#include <iostream>
#include <sstream>

using namespace juce;

static void put (RangedAudioParameter* p, double v) { p->setValueNotifyingHost (p->convertTo0to1 ((float) v)); }
static void put (Processor& p, int i, int type, double f, double g, double q, int slope)
{
    auto& s = p.slots[(size_t) i];
    put (s.type, type); put (s.freq, f); put (s.gain, g); put (s.q, q); put (s.slope, slope / 12 - 1); put (s.on, 1); put (s.used, 1);
}

static int png (const String& path, bool empty, int chosen, int tab, const String& app)
{
    Processor p;
    if (app.isNotEmpty()) p.app = HostApp::from (app);
    if (! empty)
    {
        put (p, 0, eq::lowcut, 60, 0, 0.7071, 24); put (p, 1, eq::bell, 271, -8, 1.543, 24); put (p, 2, eq::bell, 2500, 6, 2, 24);
        put (p, 3, eq::highshelf, 9000, -5, 1, 24); put (p, 4, eq::notch, 900, 0, 6, 24);
        put (p.slots[4].on, 0);
    }
    p.setPlayConfigDetails (2, 2, 48000, 512); p.prepareToPlay (48000, 512);
    std::unique_ptr<AudioProcessorEditor> ed (p.createEditor());
    if (! empty) static_cast<Editor*> (ed.get())->select (chosen);
    if (tab == 2) static_cast<Editor*> (ed.get())->showAbout (true);
    else if (tab >= 0) static_cast<Editor*> (ed.get())->showTab (tab);
    if (tab == -2) { MessageManager::getInstance()->runDispatchLoopUntil (900); }
    Random r (1); AudioBuffer<float> b (2, 512); MidiBuffer m; double low = 0; int beat = 0;
    auto hit = [&] { return 0.25 + 1.5 * std::exp (-(beat % 12000) / 3000.0); };
    const auto end = Time::getMillisecondCounter() + 1500;
    while (tab != -2 && Time::getMillisecondCounter() < end)
    {
        for (int i = 0; i < 512; ++i, ++beat) { low = 0.97 * low + 0.2 * (r.nextDouble() - 0.5); b.setSample (0, i, (float) (low * hit())); b.setSample (1, i, b.getSample (0, i)); }
        p.processBlock (b, m);
        MessageManager::getInstance()->runDispatchLoopUntil (10);
    }
    if (! empty && tab != -2)   // the host stops, and the take goes round (no device: the tool turns it)
    {
        p.releaseResources(); p.take.from = 24000; p.take.to = 60000; p.startLoop (false);
        const auto stop = Time::getMillisecondCounter() + 700;
        while (Time::getMillisecondCounter() < stop) { p.loopBlock (b, 2, 512); MessageManager::getInstance()->runDispatchLoopUntil (10); }
    }
    const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
    File f (path); f.deleteFile(); FileOutputStream o (f);
    return PNGImageFormat().writeImageToStream (img, o) ? 0 : 1;
}

static int response()
{
    std::string line;
    while (std::getline (std::cin, line))
    {
        Processor p; std::string part; std::stringstream ss (line); int i = -1;
        while (std::getline (ss, part, '|'))
        {
            std::stringstream v (part);
            if (i < 0) { double out = 0; v >> out; put (p.output, out); }
            else { int t = 0, sl = 12; double f = 0, g = 0, q = 0; v >> t >> f >> g >> q >> sl; put (p, i, t, f, g, q, sl); }
            ++i;
        }
        const int n = 1 << 17; const double sr = 48000;
        p.setPlayConfigDetails (1, 1, sr, n); p.prepareToPlay (sr, n);
        AudioBuffer<float> b (1, n); b.clear(); b.setSample (0, 0, 1); MidiBuffer m; p.processBlock (b, m);
        for (int k = 0; k < 40; ++k)
        {
            const double w = 2 * eq::pi * 20 * std::pow (1000.0, k / 39.0) / sr; double re = 0, im = 0;
            for (int s = 0; s < n; ++s) { re += b.getSample (0, s) * std::cos (w * s); im += b.getSample (0, s) * std::sin (w * s); }
            std::cout << 10 * std::log10 (re * re + im * im + 1e-30) << (k == 39 ? "\n" : " ");
        }
    }
    return 0;
}

// About, by the mouse, in Audacity with no sound loaded: whatever is under the ABOUT button and the name is what gets the click
static int about (const String& path)
{
    int bad = 0;
    for (const auto at : { Point<int> (675, 22), Point<int> (120, 22) })
    {
        Processor p; p.app = HostApp::from ("Audacity"); p.setPlayConfigDetails (2, 2, 48000, 512);
        std::unique_ptr<AudioProcessorEditor> ed (p.createEditor()); ed->setSize (1040, 680); ed->addToDesktop (0); ed->setVisible (true);
        MessageManager::getInstance()->runDispatchLoopUntil (900);
        auto* c = ed->getComponentAt (at); const auto x = c->getLocalPoint (ed.get(), at).toFloat();
        const MouseEvent e (Desktop::getInstance().getMainMouseSource(), x, ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, c, c, Time(), x, Time(), 1, false);
        auto* b = dynamic_cast<Button*> (c);
        std::cout << "under " << at.toString() << ": " << (b ? b->getButtonText() : String (typeid (*c).name())) << "\n";
        if (b) b->triggerClick(); else c->mouseUp (e);
        MessageManager::getInstance()->runDispatchLoopUntil (900);
        bool shown = false; for (auto* k : ed->getChildren()) if (auto* a = dynamic_cast<About*> (k)) shown = a->isVisible() && a->open >= 1;
        if (! shown) { ++bad; std::cout << "FAIL about: it did not open\n"; }
        if (path.isNotEmpty()) { File f (path + String (at.x) + ".png"); f.deleteFile(); FileOutputStream o (f); PNGImageFormat().writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f), o); }
    }
    if (! bad) std::cout << "about: passed\n";
    return bad;
}

// The loop: a take of two passes' second pass only, its region round and round, untouched by a flat EQ, stopped by the host
static int ui()
{
    int bad = 0; auto ok = [&] (bool b, const char* what) { if (! b) { ++bad; std::cout << "FAIL ui: " << what << "\n"; } };
    Processor p; put (p, 0, eq::bell, 1000, 6, 1, 24);
    std::unique_ptr<Editor> ed (static_cast<Editor*> (p.createEditor()));
    ok (ed->keyPressed (KeyPress (KeyPress::spaceKey)) && ed->loopWanted, "space turns LOOP on"); ed->keyPressed (KeyPress (KeyPress::spaceKey)); ok (! ed->loopWanted, "space turns LOOP off");
    auto& g = ed->canvas(); const auto at = g.dot (p.band (0));
    auto mouse = [&] (Point<float> x) { return MouseEvent (Desktop::getInstance().getMainMouseSource(), x, ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, &g, &g, Time(), at, Time(), 1, false); };
    MouseWheelDetails w {}; w.isSmooth = true; w.deltaY = 0.05f;
    g.mouseDown (mouse (at)); g.mouseWheelMove (mouse (at), w);
    const auto up = p.band (0); ok (up.q > 1.15, "a held node, scrolled up: Q rises");
    g.mouseDrag (mouse (at.translated (4, 4))); ok (std::abs (p.band (0).freq - 1000) < 1e-3 && std::abs (p.band (0).gain - 6) < 1e-3, "and it stays where it is");
    w.deltaY = 0.05f; w.isReversed = true; g.mouseWheelMove (mouse (at), w); ok (std::abs (p.band (0).q - 1) < 0.01, "natural scrolling: the same fingers, the same way");
    g.mouseUp (mouse (at)); w.isReversed = false; w.isSmooth = false; w.deltaY = 1; g.mouseWheelMove (mouse (at), w); ok (std::abs (p.band (0).q - 1.0905) < 0.01, "a mouse wheel's notch");
    // Audacity's Preview: six seconds handed over at once
    p.setPlayConfigDetails (2, 2, 48000, 480); p.prepareToPlay (48000, 480); AudioBuffer<float> b (2, 480); b.clear(); MidiBuffer m;
    for (int k = 0; k < 600; ++k) p.processBlock (b, m);
    p.releaseResources(); ok (p.previewLeft() > 5500 && p.previewLeft() <= 6700, "the loop waits for Preview to finish sounding");
    if (! bad) std::cout << "ui: passed\n";
    return bad;
}

static int loop()
{
    int bad = 0; auto ok = [&] (bool b, const char* what) { if (! b) { ++bad; std::cout << "FAIL loop: " << what << "\n"; } };
    Processor p; MidiBuffer m; AudioBuffer<float> b (2, 480);
    auto play = [&] (float scale, int blocks)
    {
        p.prepareToPlay (48000, 480);
        for (int k = 0; k < blocks; ++k)
        {
            for (int i = 0; i < 480; ++i) for (int ch = 0; ch < 2; ++ch) b.setSample (ch, i, scale * (float) (k * 480 + i + 1) / 48000.0f);
            p.processBlock (b, m);
        }
    };
    p.setPlayConfigDetails (2, 2, 48000, 480);
    play (0.1f, 40); p.releaseResources(); play (0.5f, 100);
    p.startLoop (false); ok (! p.looping, "it must wait while the host plays");
    p.releaseResources();
    ok (p.take.length == 48000, "the take is the last pass, whole");
    p.take.from = 12000; p.take.to = 24000; p.startLoop (false); ok (p.looping, "it starts once the host has stopped");
    AudioBuffer<float> o (2, 36000); p.loopBlock (o, 2, 36000);
    double worst = 0;
    for (int i = 0; i < 36000; ++i) { const int at = i % 12000; if (at > 200 && at < 11800) worst = std::max (worst, (double) std::abs (o.getSample (1, i) - 0.5f * (float) (12001 + at) / 48000.0f)); }
    ok (worst < 1e-6, "three rounds of the region, unchanged by a flat EQ");
    ok (std::abs (o.getSample (0, 11999)) < 0.002f && std::abs (o.getSample (0, 12000)) < 0.002f, "the seam is faded");
    p.processBlock (b, m); ok (! p.looping, "the host's playback stops it");

    // a host with a transport: it calls all the time, loops by itself, and plays our loop while stopped
    struct Head : AudioPlayHead { bool on = false; int64 t = 0; Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setIsPlaying (on); i.setTimeInSamples (t); return i; } } head;
    Processor d; d.app = HostApp::from ("Ableton Live 10"); d.setPlayHead (&head);
    d.setPlayConfigDetails (2, 2, 48000, 480); d.prepareToPlay (48000, 480);
    auto block = [&] (float v) { for (int i = 0; i < 480; ++i) for (int ch = 0; ch < 2; ++ch) b.setSample (ch, i, v); d.processBlock (b, m); if (head.on) head.t += 480; };
    head.on = true; for (int k = 0; k < 20; ++k) block (0.25f);
    head.t = 0; for (int k = 0; k < 7; ++k) block (0.75f);
    ok (d.take.length == 9600, "the host's own loop coming round does not lengthen the take");
    head.on = false; block (0); ok (d.take.length == 9600 && d.hostIdle() && d.arriving(), "stopped, though it still calls");
    d.startLoop (true); block (0); ok (std::abs (b.getSample (0, 300) - 0.25f) < 1e-6f, "the loop plays through the host");
    head.on = true; block (0.5f); ok (! d.looping && d.take.length == 480 && std::abs (b.getSample (0, 300) - 0.5f) < 1e-6f, "playback takes over, with a new take");
    if (! bad) std::cout << "loop: passed\n";
    return bad;
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    const StringArray a (argv + 1, argc - 1);
    if (a[0] == "about") return about (a[1]);
    if (a[0] == "png") return png (a[1], a[2] == "empty", a[2].isEmpty() ? 2 : a[2].getIntValue() - 1, a[3].isEmpty() ? -1 : a[3].getIntValue(), a[4]);
    if (a[0] == "response") return response();
    if (a[0] == "loop") return loop() + ui() + about ({});
    std::cerr << "eqtool png <file> [empty | band [tab app]] | eqtool response | eqtool loop\n"; return 2;
}
