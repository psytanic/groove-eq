// Groove EQ. Copyright (C) 2026 Funky New Media
// SPDX-License-Identifier: AGPL-3.0-only
// Free software, with no warranty: see LICENSE.
// THE PANEL: the graph over a live analyzer, a node per band, the dials, the loop strip and the pop-up, all drawn here.
#pragma once
#include "Processor.h"
#include "Fonts.h"

namespace text
{
juce::String hz (double);
juce::String db (double);
juce::String q (double);
juce::String pct (double);
juce::String cut (double);   // so many dB taken away
double less (const juce::String&);
double number (const juce::String&);
double hertz (const juce::String&);   // "2k" and "2 kHz" too
}

class Editor;

struct Faces   // Chakra Petch, carried inside the plugin
{
    juce::Typeface::Ptr medium = juce::Typeface::createSystemTypefaceFor (fonts::ChakraPetchMedium_ttf, fonts::ChakraPetchMedium_ttfSize),
                        bold = juce::Typeface::createSystemTypefaceFor (fonts::ChakraPetchBold_ttf, fonts::ChakraPetchBold_ttfSize),
                        italic = juce::Typeface::createSystemTypefaceFor (fonts::ChakraPetchItalic_ttf, fonts::ChakraPetchItalic_ttfSize);
};

struct Btn : juce::Button
{
    enum Look { plain, toggle, type, warn, chip };
    Btn (const juce::String& label, Look l, const juce::String& tip) : juce::Button (label), look (l) { setButtonText (label); setTooltip (tip); setWantsKeyboardFocus (false); }
    void paintButton (juce::Graphics&, bool, bool) override;
    int width() const;
    void tint (juce::Colour c) { if (colour != c) { colour = c; repaint(); } }
    void set (bool nowLit, bool nowSelected = false) { if (lit != nowLit || sel != nowSelected) { lit = nowLit; sel = nowSelected; repaint(); } }
    Look look;
    juce::Colour colour;
    bool lit = false, sel = false;
};

struct Knob : juce::Component, juce::SettableTooltipClient
{
    Knob (const juce::String& label, juce::Colour, bool fromMiddle, juce::String (*show) (double), double (*parse) (const juce::String&));
    void attach (juce::RangedAudioParameter*, double defaultValue, const juce::String& unavailable, juce::Colour);   // unavailable: why, or empty
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override { box.setBounds (3, getHeight() - 20, getWidth() - 6, 19); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    juce::String label, hint;   // hint: more for the tooltip
    juce::Colour colour;
    bool middle, off = false;
    juce::String (*show) (double);
    double (*parse) (const juce::String&);
    juce::RangedAudioParameter* p = nullptr;
    juce::RangedAudioParameter* dragging = nullptr;
    double def = 0;
    float norm = -1, t = 0, lastY = 0;
    juce::Label box;
};

struct Graph : juce::Component
{
    explicit Graph (Editor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { mouse = { -1, -1 }; hover = -1; }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void analyse (double dt);

    double fx (double f) const, xf (double x) const, span() const, gy (double g) const, yg (double y) const;
    juce::Point<float> dot (const eq::Band&) const;
    int hit (juce::Point<float>) const;
    void response (const eq::Band&, std::vector<double>& addTo) const;

    struct Spectrum { std::vector<float> smooth; std::vector<double> shown; juce::uint32 at = 0; double still = 1; };
    void spectrum (const Tap&, Spectrum&, double dt);
    void area (juce::Graphics&, const Spectrum&, const juce::ColourGradient& fill, const juce::ColourGradient& line) const;
    void columns();

    Editor& ed;
    int cols = 0, hover = -1, drag = -1;
    double colRate = 0, runRate = 0;   // the host's, and the one the bands run at
    std::vector<double> edge, mid, cos1, cos2, sin1, sin2, resp;
    juce::Point<float> mouse { -1, -1 }, last;
    std::vector<double> whole (const std::array<eq::Band, eq::maxBands>&) const;   // every band, and MIX, in dB
    double dragX = 0, dragG = 0, wheeled = 0, wheelTime = 0;
    juce::dsp::FFT fft { 13 };
    std::vector<float> window, work;
    Spectrum in, out;
};

// The hull: everything that does not move, kept as one picture
struct Shell : juce::Component
{
    explicit Shell (Editor& e) : ed (e) { setInterceptsMouseClicks (false, false); setBufferedToImage (true); }
    void paint (juce::Graphics&) override;
    Editor& ed;
};

// The reactor eye: it turns while the EQ is on, and opens with the sound coming out
struct Eye : juce::Component
{
    Eye() { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;
    float level = 0, angle = 0;
    bool on = true;
};

// "Don't show this when Groove EQ opens": one tick for both pop-ups, kept for this user in every app and project
struct Quiet
{
    static juce::File& file();   // the dev tool points it elsewhere
    static bool get();
    static void set (bool);
    static constexpr int strip = 44;   // its own, along the bottom of the pop-up
    static juce::Rectangle<int> box (const juce::Component& c, int left) { return { left - 4, c.getHeight() - 5 - strip, 254, strip }; }
    static void paint (juce::Graphics&, const juce::Component&, int left, bool on, bool lit);
};

// The pop-up over the graph: what the mouse does, and how to loop in this app
struct Help : juce::Component
{
    enum Tab { controls, looping, tabs };
    explicit Help (Editor& e) : ed (e) {}
    void step (double dt, bool wanted, bool aside);
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override { return at ({ x, y }) >= 0; }   // elsewhere the mouse goes through it to the graph
    void mouseMove (const juce::MouseEvent& e) override { over = at (e.getPosition()); }
    void mouseExit (const juce::MouseEvent&) override { over = -1; }
    void mouseUp (const juce::MouseEvent&) override;
    juce::Rectangle<int> spot (int) const;   // the tabs, then the cross, then the tick box
    int at (juce::Point<int>) const;
    Editor& ed;
    static constexpr int left = 25;   // where its words begin
    float open = 0, fade = 1;
    int over = -1, tab = controls;
};

// In Audacity, until it has sent some sound: press Preview
struct Nudge : juce::Component
{
    explicit Nudge (Editor& e) : ed (e) {}
    void step (double dt, bool wanted);
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override { return at ({ x, y }) > 0; }
    void mouseMove (const juce::MouseEvent& e) override { over = at (e.getPosition()); }
    void mouseExit (const juce::MouseEvent&) override { over = 0; }
    void mouseUp (const juce::MouseEvent&) override;
    int at (juce::Point<int> p) const { return cross().contains (p) ? 1 : Quiet::box (*this, left).contains (p) ? 2 : 0; }
    juce::Rectangle<int> cross() const { return { getWidth() - 42, 4, 34, 34 }; }
    Editor& ed;
    float open = 0;
    static constexpr int left = 175;   // where its words begin
    int over = 0;
    bool closed = false;
};

// Whose this is, and its licence: over the whole window, until dismissed
struct About : juce::Component
{
    explicit About (Editor&);
    void show (bool);
    void step (double dt);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    juce::Rectangle<int> card() const { return getLocalBounds().withSizeKeepingCentre (juce::jmin (760, getWidth() - 60), juce::jmin (540, getHeight() - 40)); }
    Editor& ed;
    Btn site, licence, close;
    float open = 0;
    bool wanted = false;
};

// The name: each letter listens to its own eighth of the spectrum, and warms toward that colour as it sounds
struct Logo : juce::Component, juce::SettableTooltipClient
{
    explicit Logo (Editor& e) : ed (e) { setTooltip ("about Groove EQ"); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void step (double dt);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    Editor& ed;
    juce::Array<juce::Path> letters;
    float energy[8] = {};
};

struct Meter : juce::Component, juce::SettableTooltipClient
{
    void feed (float peak, double dt);
    void paint (juce::Graphics&) override;
    juce::String label;
    float db = -100, held = -100, lo = -54, hi = 6;
    int cell = 5;
    bool dark = false;   // nothing to measure
    double heldFor = 0;
};

// The take, and the part of it that loops: drag an end to trim it, drag elsewhere for a new part, double-click for all of it
struct LoopStrip : juce::Component, juce::SettableTooltipClient
{
    explicit LoopStrip (Editor&);
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { grip = 0; }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    float xOf (int sample) const;
    int sampleAt (float x) const;
    int near (float x) const;   // 1: the start handle, 2: the end's, 0: neither
    Editor& ed;
    int grip = 0, anchor = 0;
};

// The loop's own way out, to the computer's default output: the host is stopped while it plays, and calls nobody
class LoopOut : private juce::AudioIODeviceCallback
{
public:
    explicit LoopOut (Processor& p) : proc (p) {}
    ~LoopOut() override { stop(); }
    juce::String start();   // an error, or empty
    void stop();
private:
    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const*, int, int, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override {}
    Processor& proc;
    juce::AudioDeviceManager device;
    bool open = false;
    double rate = 44100;
    juce::AudioBuffer<float> feed, block;
    int have = 0;
    juce::Interpolators::WindowedSinc resample[2];
};

class Editor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Editor (Processor&);
    ~Editor() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }
    void resized() override;

    void set (juce::RangedAudioParameter*, double realValue);   // one whole gesture
    void setType (int);
    void setModel (int);
    int model() const { return proc.model(); }
    void add (double freq, double gain);
    void remove (int);
    void select (int s) { sel = s; if (s >= 0) { helpAsked = false; if (quiet) helpOn = false; } refresh(); }
    void showHelp (bool);
    void setQuiet (bool);
    void closeNudge();
    void showTab (int t) { help.tab = t; helpAsked = true; }
    void showAbout (bool on) { about.show (on); }
    void toggleLoop();
    bool keyPressed (const juce::KeyPress&) override;
    Graph& canvas() { return graph; }
    void refresh();
    const Graph& picture() const { return graph; }
    bool powered() const { return proc.power->getValue() > 0.5f; }

    Processor& proc;
    int sel = -1, range = 12;
    bool analyzer = true, loopWanted = false;
    double spin = 0;   // the turning parts' clock, seconds
    juce::String loopError;
    juce::Rectangle<int> deck, deckKnobs, deckOut, deckStyle, deckDrive, deckMeter, plaque;
    bool anyBand() const;
    bool helpOn = true, helpAsked = false, quiet = false;

private:
    void timerCallback() override;
    void view (const char* key, const juce::var& v) { proc.state.state.setProperty (key, v, nullptr); }
    void layoutStrip();

    juce::SharedResourcePointer<Faces> faces;   // first: every font below comes from it
    Shell shell { *this };
    Eye eye;
    Graph graph { *this };
    Help help { *this };
    Logo logo { *this };
    Nudge nudge { *this };
    About about { *this };
    Meter meterIn, meterOut, meterDrive;
    LoopStrip loop { *this };
    LoopOut loopOut { proc };
    Btn loopBtn, power, scale, spec, flat, ask, aboutBtn, bandOn, slope, removeBtn, matchBtn;
    juce::OwnedArray<Btn> chips, types, models;
    Knob freq, gain, q, output, drive, mix;
    juce::String stripKey;
    juce::Label loopText, bandText;
    int styleShown = -1;
    double lastTick = 0, armed = 0, idleFor = 0;
    bool hurry = false, focused = false;
    int passes = 0, regrab = 0;
    juce::TooltipWindow tips { this, 700 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Editor)
};
