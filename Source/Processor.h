// Groove EQ. Copyright (C) 2026 Funky New Media
// SPDX-License-Identifier: AGPL-3.0-only
// Free software, with no warranty: see LICENSE.
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <vector>
#include "Engine.h"
#include "Take.h"
#include "HostApp.h"

// The last stretch of a signal, mono, for the analyzer: the audio thread writes, the window reads
struct Tap
{
    static constexpr int size = 1 << 15;
    std::vector<std::atomic<float>> data = std::vector<std::atomic<float>> ((size_t) size);
    std::atomic<juce::uint32> at { 0 };
    void push (const juce::AudioBuffer<float>&, int channels, int samples);
};

class Processor : public juce::AudioProcessor, private juce::AudioProcessorValueTreeState::Listener, private juce::AsyncUpdater
{
public:
    // One band's parameters. `used`: the slot holds a band at all (the panel's dots come and go; a host's parameters cannot)
    struct Slot { juce::RangedAudioParameter *used, *on, *type, *freq, *gain, *q, *slope, *atten; };

    Processor();
    ~Processor() override;

    void prepareToPlay (double, int) override;
    void reset() override { host.fresh = true; }
    void releaseResources() override { released = true; }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                          { return true; }
    const juce::String getName() const override              { return "Groove EQ"; }
    bool acceptsMidi() const override                        { return false; }
    bool producesMidi() const override                       { return false; }
    double getTailLengthSeconds() const override             { return 0; }
    int getNumPrograms() override                            { return 1; }
    int getCurrentProgram() override                         { return 0; }
    void setCurrentProgram (int) override                    {}
    const juce::String getProgramName (int) override         { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    eq::Band band (int) const;
    int model() const { return juce::roundToInt (real (style)); }
    eq::Settings settings() const;
    static float real (const juce::RangedAudioParameter* p) { return p->convertFrom0to1 (p->getValue()); }

    juce::AudioProcessorValueTreeState state;
    std::array<Slot, eq::maxBands> slots;
    juce::RangedAudioParameter *power, *output, *style, *drive, *mix, *match;
    Tap pre, post;
    std::atomic<float> peakIn { 0 }, peakOut { 0 }, peakDrive { 0 };   // since the window last looked (it zeroes them)

    // THE LOOP: the take, round and round through the same EQ, while the host is stopped. A host that goes on calling then
    // plays it itself, in place of its silence (`viaHost`: through the track's fader, to the host's own output). One that
    // falls silent leaves it to the window's output device (Editor.cpp, LoopOut). The host's playback always stops it.
    HostApp app = HostApp::detect();
    Take take;
    std::atomic<bool> looping { false }, viaHost { false };
    std::atomic<int> loopAt { 0 };
    bool arriving() const { return ! released && sinceBlock() < 300; }
    bool hostIdle() const { return released || ! rolling || sinceBlock() > 700; }
    // Audacity's Preview hands over the whole selection at once and only then plays it. How long that has left to sound, in ms
    int previewLeft() const;
    std::atomic<int> passes { 0 };   // how many takes there have been
    void startLoop (bool throughHost);
    void loopBlock (juce::AudioBuffer<float>&, int channels, int samples);   // at the take's rate

private:
    struct Chain   // the EQ as one stream hears it: the host's, or the loop's
    {
        eq::Engine e[2];                   // the second only while a style, or ON, crosses over to another
        int now = 0;
        double sr = 44100, fade = -1;
        std::atomic<bool> fresh { true };  // start at the parameters' values, not gliding to them
    };
    void sound (Chain&, juce::AudioBuffer<float>&, int channels, int samples);
    void run (Chain&, juce::AudioBuffer<float>&, int channels, int samples);

    void parameterChanged (const juce::String&, float) override { triggerAsyncUpdate(); }   // the style: each has its own delay
    void handleAsyncUpdate() override;

    Chain host, loop;
    juce::uint32 sinceBlock() const { return juce::Time::getMillisecondCounter() - lastBlock; }
    bool hostRolling (bool& wentBack);
    std::atomic<bool> released { true }, newTake { true }, rolling { false };
    bool tellsTransport = app.transport, full = false;   // full: the take has its one pass; the host's own loop is round again
    juce::int64 lastTime = 0;
    std::atomic<juce::uint32> passStart { 0 };
    std::atomic<juce::uint32> lastBlock { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
};
