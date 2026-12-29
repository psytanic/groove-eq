# Groove EQ

A free parametric EQ for macOS, Windows and Linux. By [Funky New Media](https://funkynewmedia.com/groove).

- A MODEL key: CLEAN, the digital EQ, or an analog style with its own curves and its own saturation (below)
- Eight bands: bell, low and high shelf, low and high cut (12 to 48 dB per octave), notch and band-pass
- A live analyzer, coloured by frequency from ultraviolet at the sub end to infrared at the top
- A loop: play a region once, stop, and it goes on looping through the EQ while you shape it
- Works out which app it is running in, and explains the loop in that app's terms

## The styles

CLEAN is exact and has no delay. The others are models of classic analog designs, not of any one unit:

| MODEL | Its curves | Its DRIVE |
|---|---|---|
| VACUUM | A passive tube programme EQ. Broad bells, gentle shelves; LO SHELF boosts and cuts at once (GAIN and ATTEN) | Tubes: soft and lopsided, led by the second harmonic |
| IRON | Coils: wide, warm bells, wider still in the lows; a firm low shelf with a small dip above it; an open top | Transformers: the lows thicken first |
| IMPACT | Bells that are broad for a small move and focus as it grows; gentle shelves | Discrete amplifiers: clean, then a firm, punchy edge, led by the third harmonic |
| EDGE | Tight bells of one width whatever the gain; steep shelves that dip before they lift | A console's amplifiers: clean right up to the edge, then hard and bright, odd harmonics only |

- **DRIVE** pushes the sound into the red. At 0 there are only the curves. DRIVE LEVEL shows how hard it is pushing.
- **MATCH** keeps the loudness the same as DRIVE goes up. It matches what DRIVE does, never your EQ moves.
- **MIX** lays the untouched sound under the result.
- Bells keep their width right up to the top of the spectrum.
- A style delays the sound by about a millisecond, and tells your app, so tracks stay in time.

## Install

Get the installer from [funkynewmedia.com/groove](https://funkynewmedia.com/groove) or the
[releases page](https://github.com/psytanic/groove-eq/releases/latest).

| System | Formats | |
|---|---|---|
| macOS 11 or later, Apple silicon or Intel | Audio Unit, VST3 | |
| Windows 10 or 11, 64-bit | VST3 | beta |
| Linux, x86_64, Ubuntu 22.04 or newer or similar | VST3 | beta |

It is not registered with Apple or Microsoft, so your computer warns you the first time. On a Mac: open the installer
once, then System Settings > Privacy & Security > Open Anyway. (There is a zip too, with its own instructions inside.) On Windows: More info > Run anyway.

## Build it yourself

On a Mac, you need Apple's command line tools (`xcode-select --install`), CMake 3.22 or later, and git.

    ./build.sh

This fetches [JUCE 9.0.7](https://github.com/juce-framework/JUCE/tree/9.0.7) into `JUCE/`, builds both formats and
installs them for your user. A plugin you build yourself needs no extra step. For Windows and Linux, follow the steps in
`.github/workflows/build.yml`, which builds, checks and packages all three.

To run the checks (they need Node 18 or later):

    cmake --build build --target eqtool -j 8
    node tools/check.mjs

`tools/package.sh` makes the Mac or Linux download in `dist/`; `packaging/windows.iss` makes the Windows one.

## Where things are

| File | What it holds |
|---|---|
| `Source/Eq.h` | CLEAN's filter maths, shared by the audio and the drawn curve |
| `Source/Analog.h` | The styles' curves, from their circuits |
| `Source/Engine.h` | The sound: bands, DRIVE, MATCH, MIX |
| `Source/Processor.*` | The audio, the parameters and the loop |
| `Source/Take.h` | The recording that the loop plays |
| `Source/HostApp.h` | Which app it is in, and that app's loop instructions |
| `Source/Editor.*` | The window |

## Licence

Copyright (C) 2026 Funky New Media.

Groove EQ is free software: you can redistribute it and modify it under the terms of the GNU Affero General Public
License, version 3 (see `LICENSE`). It comes with no warranty.

What you make with it is yours. The licence covers the plugin, not your audio.

Built with [JUCE](https://juce.com), used here under the AGPLv3. The typeface is Chakra Petch, under the SIL Open Font
License (`Fonts/OFL.txt`). VST is a trademark of Steinberg Media Technologies GmbH. Audio Units is a trademark of Apple
Inc. Other product names belong to their owners, who have no connection with Groove EQ and do not endorse it.
