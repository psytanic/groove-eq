// Groove EQ. Copyright (C) 2026 Funky New Media
// SPDX-License-Identifier: AGPL-3.0-only
// Free software, with no warranty: see LICENSE.
// THE TAKE: what the host last played, kept raw (before the EQ) so the panel can loop it. A plugin cannot see the host's
// selection or press its Play; but a host given a selection plays exactly that, so one pass of it IS the selection.
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <atomic>
#include <vector>

struct Take
{
    static constexpr int seconds = 60, bin = 256;   // longer than this, the first minute is kept

    void prepare (double newRate)   // message thread, the host not playing
    {
        if (newRate == rate) return;
        const juce::SpinLock::ScopedLockType hold (lock);
        rate = newRate; cap = (int) (rate * seconds);
        for (auto& d : data) d.calloc ((size_t) cap);
        peaks = std::vector<std::atomic<float>> ((size_t) (cap / bin + 1));
        clear();
    }
    void clear() { length = 0; from = 0; to = 0; }

    void add (const juce::AudioBuffer<float>& b, int chans, int n)   // the host's audio thread
    {
        const juce::SpinLock::ScopedLockType hold (lock);   // the loop holds it only to copy one block out
        const int at = length.load(), m = juce::jmin (n, cap - at);
        for (int i = 0; i < m; ++i)
        {
            const float l = b.getSample (0, i), r = chans > 1 ? b.getSample (1, i) : l;
            data[0][at + i].store (l, std::memory_order_relaxed); data[1][at + i].store (r, std::memory_order_relaxed);
            auto& p = peaks[(size_t) ((at + i) / bin)];
            const float v = juce::jmax (std::abs (l), std::abs (r));
            if ((at + i) % bin == 0 || v > p.load (std::memory_order_relaxed)) p.store (v, std::memory_order_relaxed);
        }
        if (m > 0) length = at + m;
    }

    int start() const { return juce::jlimit (0, juce::jmax (0, length.load() - 1), from.load()); }
    int end() const   { const int t = to.load(), n = length.load(); return t <= 0 ? n : juce::jmin (t, n); }   // 0: to the end

    juce::SpinLock lock;
    juce::HeapBlock<std::atomic<float>> data[2];
    std::vector<std::atomic<float>> peaks;
    std::atomic<int> length { 0 }, from { 0 }, to { 0 };
    double rate = 0;
    int cap = 0;
};
