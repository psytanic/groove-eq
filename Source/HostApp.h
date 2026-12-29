// Groove EQ. Copyright (C) 2026 Funky New Media
// SPDX-License-Identifier: AGPL-3.0-only
// Free software, with no warranty: see LICENSE.
// WHICH APP THIS IS RUNNING IN: its name, and how a region is looped there, for the window's words. `transport`: it reports
// playing and stopped, and may go on sending silence while stopped; Audacity does neither, it just stops calling.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#if JUCE_MAC
 #define EQ_COMMAND "Cmd"
#else
 #define EQ_COMMAND "Ctrl"
#endif

struct HostApp
{
    juce::String name { "your audio app" }, region { "Select a region, or set a loop range over it" };
    bool transport = false;
    juce::String play { "Play it through once, then stop" };
    bool isAudacity() const { return name == "Audacity"; }

    static HostApp detect()
    {
        const auto path = juce::PluginHostType::getHostPath();
        if (path.containsIgnoreCase ("audacity")) return from ("Audacity");
        const juce::PluginHostType host;
        auto app = host.type == juce::PluginHostType::UnknownHost ? HostApp() : from (host.getHostDescription());
        if (host.type == juce::PluginHostType::UnknownHost && path.contains (".app/") && ! path.contains ("AUHosting"))   // not one JUCE knows: its own name will do
            app.name = path.upToFirstOccurrenceOf (".app/", false, false).fromLastOccurrenceOf ("/", false, false);
        return app;
    }

    static HostApp from (const juce::String& description)
    {
        struct Known { const char *key, *name, *region; bool transport; };
        static const char* const range = "Set the loop range over a region";
        static const Known known[] = {
            { "Audacity",    "Audacity",        "Select a region of the track, then open Groove EQ", false },
            { "Logic",       "Logic Pro",       "Press C for the cycle range, and drag it over a region", true },
            { "GarageBand",  "GarageBand",      "Press C for the cycle range, and drag it over a region", true },
            { "Ableton",     "Ableton Live",    "Select a region in the Arrangement, and press " EQ_COMMAND "-L to loop it", true },
            { "Cubase",      "Cubase",          "Select an event, and press P to set the locators round it", true },
            { "Nuendo",      "Nuendo",          "Select an event, and press P to set the locators round it", true },
            { "Fruity",      "FL Studio",       "In Song mode, select a range on the Playlist timeline", true },
            { "Reaper",      "REAPER",          "Drag a time selection over a region", true },
            { "Studio One",  "Studio One",      range, true },
            { "Fender",      "Studio Pro",      range, true },
            { "Bitwig",      "Bitwig Studio",   range, true },
            { "Pro Tools",   "Pro Tools",       "Select a region of the track", true } };
        for (const auto& k : known)
            if (description.containsIgnoreCase (k.key))
            {
                HostApp app; app.name = k.name; app.region = k.region; app.transport = k.transport;
                if (app.isAudacity()) app.play = "Press Preview (or play it, if you came from the track's Effects button)";
                return app;
            }
        HostApp app; app.name = description; app.region = range; app.transport = true;
        return app;
    }
};
