# BLD

**BLD** (short for build) is a granular synth, sampler and loop maker by World Is Bond.
Load a sound or a video, cut it into grains, play it from the keys or a step sequencer, wire
anything to anything, and print the result as a seamless loop you drag straight into your DAW.

- **BLD**: the instrument (VST3 on Windows and Mac, AU on Mac)
- **BLD FX**: the same engine on live audio: grains from the last 10 seconds of the track it sits on

## Install

| | |
|---|---|
| Windows | Run `BLD-Windows-Setup.exe` from the [latest release](https://github.com/armyzennbeats-sys/bld/releases/latest), or in PowerShell: `irm https://raw.githubusercontent.com/armyzennbeats-sys/bld/main/install.ps1 \| iex` |
| Mac | In Terminal: `curl -fsSL https://raw.githubusercontent.com/armyzennbeats-sys/bld/main/install.sh \| bash` |

Details and a quick start: [INSTALL.txt](INSTALL.txt).

## What it does

**Sources**
- 12 built-in sounds, all synthesised from scratch for BLD: glass choir, rain on glass, dusty keys, tape strings,
  bell garden, pluck loop, break 120, breath, ooh line, metal scrape, sub hum, chip arp
- Your own audio (WAV, AIFF, FLAC, MP3, OGG) or video (MP4, MOV), dropped on the screen or dragged from the DAW
- Video brings its sound **and** its picture: brightness (luma), colour (hue) and movement (motion) are
  measured 12 times a second and become modulation sources you can wire to any knob
- Cut the sound into chops evenly, on its hits (onset detection), or on the beat (tempo detected)

**Grains**
- 128 grains, 8 voices, Hermite interpolation, sample-exact timing
- Position, size, density, spray, pitch, chaos (timing, pitch jumps, reverse), space (spread + room)
- Size and density in milliseconds or locked to the song (1/64 triplet to 2 bars)
- Scale lock keeps random pitches in key (13 scales, any root)
- Scan (time-stretch through the sound), freeze, region start/end, 8 grain shapes including one you draw
- Tail: ring, duck or choke when a new note comes in

**Play modes**
- **hold**: grains while a note is held (latch available)
- **step**: 64 chops, each with its own position, size, pitch, chaos, space, level, tone, reverse,
  chance and ratchet; swing; in time with the host transport
- **keys**: each key plays its own chop, and the last one played is the one you edit

**Shaping**
- Amp envelope with curves, drawn by dragging its points; low- and high-pass filter with resonance
- Wiring: 2 LFOs (free or synced), envelope follower, velocity, mod wheel, aftertouch, random, plus a
  video's luma, hue and motion. Eight cables, each with its own depth (negative too)

**Loop maker**
- rec renders 1, 2, 4 or 8 bars at the song tempo. It plays the loop twice and keeps the second pass,
  so the tails wrap and the loop has no gap. Drag the chip into the DAW.

**Presets**: 43 original factory presets (texture, pad, ambient, rhythmic, broken, lead, melodic, voice,
bass, picture), level-matched, plus your own.

## Build

JUCE 9.0.7 is fetched by CMake.

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Every push builds and validates on GitHub Actions (Windows x64 and macOS universal): Steinberg's VST3
validator, pluginval at strictness 7, Apple's auval, a media decode self-test and the engine test suite.

## Licences

Space Grotesk and JetBrains Mono are under the SIL Open Font License (`Resources/fonts`).
BLD's sounds and presets are original. JUCE is used under its licence.
