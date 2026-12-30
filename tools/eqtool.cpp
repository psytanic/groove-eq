// Groove EQ. Copyright (C) 2026 Funky New Media
// SPDX-License-Identifier: AGPL-3.0-only
// Free software, with no warranty: see LICENSE.
// The dev tool. `eqtool png <file> [empty]`: the panel, with noise running through it. `eqtool response`: for each EQ on
// stdin (one a line: "out model mix | type freq gain q slope atten | ..."), the dB it really has at 40 frequencies, from an impulse
// put through the plugin's own processBlock (tools/check.mjs reads it).
#include "../Source/Editor.h"
#include "sound.h"
#include <iostream>
#include <sstream>

using namespace juce;

static int png (const String& path, bool empty, int chosen, int tab, const String& app, int model)
{
    Processor p; put (p.style, model); if (model > 0) { put (p.drive, 60); put (p, 5, eq::lowshelf, 45, 8, 1, 24, 6); }
    if (app.isNotEmpty()) p.app = HostApp::from (app);
    if (! empty)
    {
        put (p, 0, eq::lowcut, 60, 0, 0.7071, 24); put (p, 1, eq::bell, 271, -8, 1.543, 24); put (p, 2, eq::bell, 2500, 6, 2, 24);
        put (p, 3, eq::highshelf, 9000, -5, 1, 24); put (p, 4, eq::notch, 900, 0, 6, 24);
        put (p.slots[4].on, 0);
    }
    p.setPlayConfigDetails (2, 2, 48000, 512); p.prepareToPlay (48000, 512);
    std::unique_ptr<AudioProcessorEditor> ed (p.createEditor()); if (tab == 9 || tab == 7) { ed->setSize (960, 736); tab = tab == 7 ? 1 : app == "Audacity" ? -2 : -1; }   // 9: at its smallest; 7: the LOOP tab there
    if (! empty) static_cast<Editor*> (ed.get())->select (chosen);
    if (tab == 8) { static_cast<Editor*> (ed.get())->setQuiet (true); tab = 0; }   // 8: the controls, their box ticked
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
            if (i < 0) { double out = 0, mix = 100; int model = 0; v >> out >> model >> mix; put (p.output, out); put (p.style, model); if (v) put (p.mix, mix); }
            else { int t = 0, sl = 12; double f = 0, g = 0, q = 0, a = 0; v >> t >> f >> g >> q >> sl >> a; put (p, i, t, f, g, q, sl, a); }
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
        std::unique_ptr<AudioProcessorEditor> ed (p.createEditor()); ed->setSize (1040, 796); ed->addToDesktop (0); ed->setVisible (true);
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
    // the styles' row, by its own buttons and dials
    auto press = [&] (const String& words) { for (auto* k : ed->getChildren()) if (auto* b = dynamic_cast<Btn*> (k)) if (b->getButtonText() == words && b->isVisible() && b->isEnabled()) { b->onClick(); return true; } return false; };
    auto dial = [&] (const String& words) -> Knob* { for (auto* k : ed->getChildren()) if (auto* d = dynamic_cast<Knob*> (k)) if (d->label == words) return d; return nullptr; };
    ok (! press ("MATCH") && dial ("DRIVE")->off && dial ("MIX")->off, "CLEAN: DRIVE, MIX and MATCH are out of reach");
    for (int k = eq::numModels; --k >= 0;) { ok (press (eq::styles[k].name) && p.model() == k, "the MODEL keys"); ok (dial ("DRIVE")->off == (k == eq::clean), "and DRIVE with them"); }
    const std::pair<const char*, const char*> hardware[] = { { "VACUUM", "Pultec" }, { "IRON", "Neve 1073" }, { "IMPACT", "API 550" }, { "EDGE", "SSL 4000" } };
    for (auto& h : hardware) { bool said = false; for (auto* k : ed->getChildren()) if (auto* b = dynamic_cast<Btn*> (k)) if (b->getButtonText() == h.first) said = b->getTooltip().startsWith ("Emulation: " + String (h.second) + ". "); ok (said, "each style's tooltip names what it emulates"); }
    ed->setType (eq::lowshelf); ok (dial ("Q") != nullptr && dial ("Q")->off, "CLEAN's shelf has no Q");
    press ("VACUUM"); auto* a = dial ("ATTEN"); ok (a != nullptr && ! a->off && a->p == p.slots[0].atten, "VACUUM's LO SHELF: that dial becomes ATTEN");
    const auto spot = g.dot (p.band (0)); w.isSmooth = false; w.isReversed = false; w.deltaY = 1; for (int k = 0; k < 4; ++k) g.mouseWheelMove (mouse (spot), w);
    ok (std::abs (p.band (0).atten - 2) < 0.01, "and the wheel turns it"); ok (a->box.getText().containsChar ((juce_wchar) 0x2212), "shown as dB taken away");
    press ("MATCH"); ok (p.match->getValue() < 0.5f, "MATCH off"); press ("MATCH"); ok (p.match->getValue() > 0.5f, "and on");
    put (p.drive, 50); put (p.mix, 40); press ("FLAT"); press ("SURE?"); ok (Processor::real (p.drive) == 0 && Processor::real (p.mix) == 100 && ! ed->anyBand() && p.model() == eq::vacuum, "FLAT puts all but the MODEL back");
    ed->add (500, 3); ok (p.band (0).atten == 0, "a new band starts with no ATTEN"); press ("CLEAN");
    {   // a window size kept by 0.6 grows by the new row, once
        Processor x; x.state.state.setProperty ("shellH", 700, nullptr); { std::unique_ptr<AudioProcessorEditor> e (x.createEditor()); ok (e->getHeight() == 816, "0.6's window grows"); } std::unique_ptr<AudioProcessorEditor> e (x.createEditor()); ok (e->getHeight() == 816, "but once");
    }
    {   // the pop-ups' tick box: by its own clicks, in Audacity with nothing loaded, where both would open
        auto run = [] (int ms) { MessageManager::getInstance()->runDispatchLoopUntil (ms); };
        auto open = [] { auto x = std::make_unique<Processor>(); x->app = HostApp::from ("Audacity"); return x; };
        auto find = [] (Editor& e, auto*& out) { for (auto* k : e.getChildren()) if (auto* t = dynamic_cast<std::remove_reference_t<decltype (out)>> (k)) out = t; };
        auto click = [] (Component& c, Point<int> at) { const auto x = at.toFloat(); const MouseEvent e (Desktop::getInstance().getMainMouseSource(), x, ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, &c, &c, Time(), x, Time(), 1, false); const bool hit = c.hitTest (at.x, at.y); if (hit) c.mouseUp (e); return hit; };
        for (int round = 0; round < 3; ++round)   // unticked; ticked by the first; unticked again from ?
        {
            auto x = open(); std::unique_ptr<Editor> e (static_cast<Editor*> (x->createEditor())); Nudge* n = nullptr; Help* h = nullptr; find (*e, n); find (*e, h);
            run (1200);
            if (round != 1)
            {
                ok (n->isVisible() && ! e->quiet, "Press Preview opens, unticked");
                if (round == 0) { ok (click (*n, Quiet::box (*n, Nudge::left).getCentre()) && e->quiet && Quiet::get(), "its box ticks, and is kept"); run (200); ok (n->isVisible(), "ticking it does not close it"); click (*n, n->cross().getCentre()); run (1200); ok (! n->isVisible() && ! h->isVisible(), "closed, the other does not follow"); }
            }
            else
            {
                ok (! n->isVisible() && ! h->isVisible(), "ticked: neither opens in a new window");
                e->showHelp (true); run (600); ok (h->isVisible(), "? still opens the controls");
                ok (click (*h, h->spot (Help::tabs + 1).getCentre()) && ! e->quiet && ! Quiet::get(), "and its box unticks");
            }
        }
    }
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
    // the loop goes through the styles too, on its own path, and a style can be changed under it
    for (int k = 1; k < eq::numModels; ++k)
    {
        Processor s; put (s.style, k); put (s.drive, 60); put (s, 0, eq::lowshelf, 80, 6, 1, 24); s.setPlayConfigDetails (2, 2, 48000, 480);
        through (s, pink (0.1, 48000)); s.releaseResources(); s.startLoop (false); AudioBuffer<float> x (2, 480); double power = 0, top = 0;
        for (int j = 0; j < 200; ++j) { if (j == 150) put (s.style, k - 1); s.loopBlock (x, 2, 480); const double v = x.getRMSLevel (0, 0, 480); power += v * v / 200; top = std::max (top, (double) x.getMagnitude (0, 480)); }
        ok (std::sqrt (power) > 0.05 && std::sqrt (power) < 0.4 && top < 3, "the loop through a style");
        Processor one; put (one.style, k); put (one.drive, 60); one.setPlayConfigDetails (1, 1, 48000, 480); one.prepareToPlay (48000, 480);   // mono is one side of stereo
        Processor two; put (two.style, k); put (two.drive, 60); two.setPlayConfigDetails (2, 2, 48000, 480); two.prepareToPlay (48000, 480);
        const auto in = pink (0.1, 480 * 50); double apart = 0; AudioBuffer<float> a (1, 480);
        for (int j = 0; j < 50; ++j) { a.copyFrom (0, 0, in.data() + j * 480, 480); for (int ch = 0; ch < 2; ++ch) x.copyFrom (ch, 0, in.data() + j * 480, 480); one.processBlock (a, m); two.processBlock (x, m); for (int i = 0; i < 480; ++i) apart = std::max (apart, (double) std::abs (a.getSample (0, i) - x.getSample (0, i))); }
        ok (apart < 1e-5, "a style in mono");
    }
    if (! bad) std::cout << "loop: passed\n";
    return bad;
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    const TemporaryFile prefs (".settings"); Quiet::file() = prefs.getFile();   // never this user's own
    const StringArray a (argv + 1, argc - 1);
    if (a[0] == "about") return about (a[1]);
    if (a[0] == "png") return png (a[1], a[2] == "empty", a[2].isEmpty() ? 2 : a[2].getIntValue() - 1, a[3].isEmpty() ? -1 : a[3].getIntValue(), a[4], a[5].getIntValue());
    if (a[0] == "response") return response();
    if (a[0] == "speed")   // how much of one core eight bands take, in real time
    {
        for (int k = 0; k < eq::numModels; ++k)
        {
            Processor p; put (p.style, k); put (p.drive, 60); for (int i = 0; i < eq::maxBands; ++i) put (p, i, i % 2 ? eq::bell : eq::lowcut, 100 * (i + 1), 3, 1, 48);
            const auto in = pink (0.1, 48000 * 10); const auto t = Time::getMillisecondCounterHiRes(); through (p, in); std::cout << eq::styles[k].name << ": " << num ((Time::getMillisecondCounterHiRes() - t) / 100, 2) << "% of a core\n";
        }
        return 0;
    }
    if (a[0] == "clean") return clean();
    if (a[0] == "styles") return styles();
    if (a[0] == "drive") return drive();
    if (a[0] == "fades") return fades();
    if (a[0] == "loop") return loop() + ui() + about ({});
    std::cerr << "eqtool png <file> [empty | band [tab app model]] | eqtool response | eqtool loop | clean | styles | drive | fades | speed\n"; return 2;
}
