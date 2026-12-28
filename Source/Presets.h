// BLD factory presets: a library sound + settings + a step pattern + cables. All original.
#pragma once
#include "Engine.h"

namespace bld
{
struct FactoryPreset
{
    const char* name; const char* category; const char* sound;
    std::vector<std::pair<const char*, float>> values;
    const char* pattern = "";            // step cells: x on, . off, 2/3/4 ratchet, ? half chance, r reverse
    std::vector<float> pitches {};       // semitones per cell (repeats)
    std::vector<std::array<int, 2>> cables {};   // {source, destination}; depth comes from cableN in values
    const char* slice = "even";          // how the cells are placed: even, hits, beat
};

inline const std::vector<FactoryPreset>& factoryPresets()
{
    using V = std::vector<std::pair<const char*, float>>;
    static const std::vector<FactoryPreset> p {
        // ------------------------------------------------ texture
        { "glass choir", "texture", "glass_choir", V { { "gain", 1.5f }, { "size", 160 }, { "density", 30 }, { "spray", 0.25f }, { "chaos", 0.2f }, { "space", 0.6f }, { "attack", 0.4f }, { "release", 2.2f }, { "scan", 0.15f } },
          "", {}, { { SrcLfo1, DstPosition } } },
        { "rain on glass", "texture", "rain_glass", V { { "gain", 7.5f }, { "size", 40 }, { "density", 60 }, { "spray", 0.8f }, { "chaos", 0.5f }, { "space", 0.7f }, { "pitch", 0 }, { "release", 1.5f } } },
        { "frost", "texture", "bell_garden", V { { "gain", 1.5f }, { "size", 30 }, { "density", 90 }, { "spray", 0.6f }, { "chaos", 0.35f }, { "space", 0.8f }, { "pitch", 12 }, { "window", WGauss }, { "attack", 0.6f }, { "release", 3.0f }, { "scale", 9 } } },
        { "wool", "texture", "tape_strings", V { { "gain", 3.5f }, { "size", 400 }, { "density", 16 }, { "spray", 0.3f }, { "chaos", 0.1f }, { "space", 0.5f }, { "filterHi", 2500 }, { "attack", 1.0f }, { "release", 3.0f } } },
        { "gravel", "texture", "metal_scrape", V { { "gain", 8.5f }, { "size", 12 }, { "density", 140 }, { "spray", 0.9f }, { "chaos", 0.6f }, { "space", 0.4f }, { "window", WTape }, { "filterLo", 300 } } },
        { "drip", "texture", "rain_glass", V { { "gain", 9.0f }, { "size", 18 }, { "density", 6 }, { "spray", 1.0f }, { "chaos", 0.8f }, { "space", 0.9f }, { "pitch", -5 }, { "window", WPluck }, { "release", 2.0f } } },
        { "copper dust", "texture", "metal_scrape", V { { "gain", 3.0f }, { "size", 60 }, { "density", 45 }, { "spray", 0.5f }, { "chaos", 0.3f }, { "space", 0.7f }, { "pitch", -12 }, { "res", 0.5f }, { "filterHi", 4000 } },
          "", {}, { { SrcLfo2, DstFilterHi } } },
        { "static choir", "texture", "breath", V { { "gain", 1.5f }, { "size", 90 }, { "density", 50 }, { "spray", 0.7f }, { "chaos", 0.4f }, { "space", 0.6f }, { "pitch", 7 }, { "scale", 12 }, { "release", 2.5f } } },
        // ------------------------------------------------ ambient / pad
        { "lab white", "pad", "tape_strings", V { { "gain", 1.5f }, { "size", 700 }, { "density", 10 }, { "spray", 0.2f }, { "chaos", 0.05f }, { "space", 0.75f }, { "attack", 1.5f }, { "release", 4.0f }, { "scan", 0.05f } } },
        { "acrylic sheet", "pad", "glass_choir", V { { "gain", 1.0f }, { "size", 900 }, { "density", 9 }, { "spray", 0.15f }, { "chaos", 0.1f }, { "space", 0.85f }, { "attack", 2.0f }, { "release", 5.0f }, { "filterHi", 6000 }, { "scale", 3 } },
          "", {}, { { SrcLfo1, DstSpray } } },
        { "slow scan", "ambient", "dusty_keys", V { { "size", 500 }, { "density", 12 }, { "spray", 0.1f }, { "scan", 0.12f }, { "chaos", 0.1f }, { "space", 0.8f }, { "attack", 1.2f }, { "release", 4.0f } } },
        { "freeze frame", "ambient", "glass_choir", V { { "gain", -1.0f }, { "size", 250 }, { "density", 40 }, { "spray", 0.05f }, { "freeze", 1 }, { "chaos", 0.05f }, { "space", 0.9f }, { "attack", 0.8f }, { "release", 6.0f } } },
        { "aqua base", "ambient", "sub_hum", V { { "gain", -7.0f }, { "size", 600 }, { "density", 8 }, { "spray", 0.3f }, { "space", 0.6f }, { "pitch", 12 }, { "attack", 1.0f }, { "release", 3.0f }, { "filterHi", 1800 } } },
        { "bell bloom", "ambient", "bell_garden", V { { "size", 1200 }, { "density", 6 }, { "spray", 0.4f }, { "chaos", 0.25f }, { "space", 0.9f }, { "scale", 9 }, { "attack", 2.0f }, { "release", 6.0f } } },
        { "tide", "pad", "ooh_line", V { { "gain", 2.5f }, { "size", 350 }, { "density", 18 }, { "spray", 0.2f }, { "chaos", 0.1f }, { "space", 0.7f }, { "attack", 0.9f }, { "release", 3.5f } },
          "", {}, { { SrcLfo1, DstPosition }, { SrcLfo2, DstSpace } } },
        // ------------------------------------------------ rhythmic (step)
        { "board chops", "rhythmic", "break_120", V { { "mode", ModeStep }, { "steps", 16 }, { "sizeSync", 1 }, { "sizeNote", 5 }, { "densSync", 1 }, { "densNote", 5 }, { "spray", 0 }, { "chaos", 0 }, { "space", 0.2f }, { "attack", 0.002f }, { "release", 0.05f } },
          "x.x.xx.x.x.x2x.x", {}, {}, "hits" },
        { "trace stutter", "rhythmic", "dusty_keys", V { { "gain", 5.0f }, { "mode", ModeStep }, { "steps", 16 }, { "sizeSync", 1 }, { "sizeNote", 3 }, { "densSync", 1 }, { "densNote", 3 }, { "spray", 0.05f }, { "space", 0.3f }, { "attack", 0.002f }, { "release", 0.1f } },
          "x3.x.x2.x.4x.x.x", { 0, 0, 12, 0, 7, 0, 0, 12 } },
        { "glitch grid", "rhythmic", "chip_arp", V { { "gain", -2.0f }, { "mode", ModeStep }, { "steps", 16 }, { "sizeSync", 1 }, { "sizeNote", 1 }, { "densSync", 1 }, { "densNote", 1 }, { "chaos", 0.3f }, { "space", 0.25f }, { "attack", 0.001f }, { "release", 0.04f } },
          "x?x?2?x?x?3?x??4" },
        { "vocal steps", "rhythmic", "ooh_line", V { { "gain", 6.0f }, { "mode", ModeStep }, { "steps", 8 }, { "stepNote", 8 }, { "size", 120 }, { "density", 40 }, { "spray", 0.05f }, { "space", 0.5f }, { "scale", 3 }, { "attack", 0.005f }, { "release", 0.3f } },
          "xxxxxxxx", { 0, 3, 7, 10, 12, 10, 7, 3 } },
        { "pluck ladder", "rhythmic", "pluck_loop", V { { "gain", 1.5f }, { "mode", ModeStep }, { "steps", 16 }, { "sizeSync", 1 }, { "sizeNote", 5 }, { "densSync", 1 }, { "densNote", 5 }, { "space", 0.4f }, { "swing", 0.3f }, { "attack", 0.001f }, { "release", 0.2f } },
          "x.xx.xx.x.xx.x2x", { 0, 0, 5, 0, 7, 0, 12, 0 }, {}, "hits" },
        { "reverse rack", "rhythmic", "dusty_keys", V { { "gain", 5.0f }, { "mode", ModeStep }, { "steps", 8 }, { "stepNote", 8 }, { "sizeSync", 1 }, { "sizeNote", 8 }, { "densSync", 1 }, { "densNote", 8 }, { "space", 0.5f }, { "attack", 0.01f }, { "release", 0.3f } },
          "xr.xr.xr" },
        { "swing house", "rhythmic", "break_120", V { { "gain", 4.0f }, { "mode", ModeStep }, { "steps", 16 }, { "sizeSync", 1 }, { "sizeNote", 5 }, { "densSync", 1 }, { "densNote", 5 }, { "swing", 0.5f }, { "space", 0.25f }, { "attack", 0.001f }, { "release", 0.05f } },
          "x..xx.x..x.xx..x", {}, {}, "beat" },
        { "half time", "rhythmic", "break_120", V { { "gain", 3.5f }, { "mode", ModeStep }, { "steps", 16 }, { "sizeSync", 1 }, { "sizeNote", 8 }, { "densSync", 1 }, { "densNote", 8 }, { "pitch", -5 }, { "space", 0.35f }, { "attack", 0.002f }, { "release", 0.12f } },
          "x...x...x...x2..", {}, {}, "hits" },
        // ------------------------------------------------ broken
        { "broken radio", "broken", "ooh_line", V { { "size", 25 }, { "density", 70 }, { "spray", 0.6f }, { "chaos", 0.75f }, { "space", 0.3f }, { "reverse", 0.4f }, { "filterLo", 400 }, { "filterHi", 3000 }, { "res", 0.4f } },
          "", {}, { { SrcRandom, DstPosition } } },
        { "bad cable", "broken", "dusty_keys", V { { "gain", 5.5f }, { "mode", ModeStep }, { "steps", 16 }, { "sizeSync", 1 }, { "sizeNote", 0 }, { "densSync", 1 }, { "densNote", 0 }, { "chaos", 0.6f }, { "space", 0.2f }, { "attack", 0.001f }, { "release", 0.03f } },
          "4?3?x?2?4?x?3?x?" },
        { "short circuit", "broken", "chip_arp", V { { "gain", -6.5f }, { "size", 8 }, { "density", 180 }, { "spray", 0.4f }, { "chaos", 0.9f }, { "space", 0.4f }, { "window", WSquare }, { "reverse", 0.5f } } },
        { "chewed tape", "broken", "tape_strings", V { { "gain", 4.0f }, { "size", 140 }, { "density", 22 }, { "spray", 0.4f }, { "chaos", 0.5f }, { "space", 0.4f }, { "pitch", -12 }, { "reverse", 0.3f }, { "filterHi", 2200 } },
          "", {}, { { SrcLfo2, DstPitch } } },
        // ------------------------------------------------ lead / melodic (play it)
        { "grain lead", "lead", "glass_choir", V { { "gain", 5.5f }, { "size", 70 }, { "density", 60 }, { "spray", 0.02f }, { "chaos", 0.05f }, { "space", 0.35f }, { "attack", 0.01f }, { "release", 0.5f }, { "voices", 1 } },
          "", {}, { { SrcModWheel, DstSpray } } },
        { "chrome flute", "lead", "breath", V { { "gain", 1.0f }, { "size", 110 }, { "density", 45 }, { "spray", 0.05f }, { "space", 0.45f }, { "pitch", 12 }, { "filterHi", 7000 }, { "attack", 0.05f }, { "release", 0.6f } } },
        { "bit bells", "melodic", "bell_garden", V { { "gain", 9.0f }, { "size", 200 }, { "density", 20 }, { "spray", 0.1f }, { "space", 0.6f }, { "window", WPluck }, { "attack", 0.002f }, { "decay", 0.6f }, { "sustain", 0.3f }, { "release", 1.5f } } },
        { "keys of glass", "melodic", "dusty_keys", V { { "gain", 9.0f }, { "size", 300 }, { "density", 14 }, { "spray", 0.05f }, { "space", 0.6f }, { "attack", 0.003f }, { "decay", 0.8f }, { "sustain", 0.5f }, { "release", 1.2f } },
          "", {}, { { SrcVelocity, DstFilterHi } } },
        { "ooh keys", "melodic", "ooh_line", V { { "gain", 4.0f }, { "mode", ModeKeys }, { "size", 140 }, { "density", 30 }, { "spray", 0.03f }, { "space", 0.5f }, { "attack", 0.01f }, { "release", 0.6f } },
          "", {}, {}, "hits" },
        { "chop shop", "melodic", "break_120", V { { "mode", ModeKeys }, { "size", 2000 }, { "density", 0.5f }, { "window", WTrapezoid }, { "spray", 0 }, { "chaos", 0 }, { "space", 0.15f }, { "attack", 0.001f }, { "release", 0.08f } },
          "", {}, {}, "hits" },
        { "pluck keys", "melodic", "pluck_loop", V { { "gain", 6.0f }, { "mode", ModeKeys }, { "size", 220 }, { "density", 8 }, { "window", WPluck }, { "space", 0.4f }, { "attack", 0.001f }, { "release", 0.5f } },
          "", {}, {}, "hits" },
        // ------------------------------------------------ voice
        { "choir fog", "voice", "glass_choir", V { { "size", 600 }, { "density", 14 }, { "spray", 0.5f }, { "chaos", 0.2f }, { "space", 0.85f }, { "scale", 3 }, { "attack", 1.0f }, { "release", 4.0f } } },
        { "whisper rail", "voice", "breath", V { { "gain", 1.0f }, { "size", 35 }, { "density", 80 }, { "spray", 0.6f }, { "chaos", 0.3f }, { "space", 0.7f }, { "filterLo", 1200 }, { "release", 1.8f } } },
        { "ooh ghost", "voice", "ooh_line", V { { "size", 260 }, { "density", 18 }, { "spray", 0.3f }, { "scan", -0.25f }, { "reverse", 0.35f }, { "space", 0.75f }, { "attack", 0.6f }, { "release", 3.0f } } },
        // ------------------------------------------------ bass
        { "sub grain", "bass", "sub_hum", V { { "gain", -6.0f }, { "size", 180 }, { "density", 20 }, { "spray", 0.02f }, { "chaos", 0 }, { "space", 0.05f }, { "filterHi", 900 }, { "voices", 1 }, { "attack", 0.005f }, { "release", 0.3f } } },
        { "bass steps", "bass", "sub_hum", V { { "gain", -4.5f }, { "mode", ModeStep }, { "steps", 16 }, { "sizeSync", 1 }, { "sizeNote", 5 }, { "densSync", 1 }, { "densNote", 5 }, { "space", 0.05f }, { "filterHi", 1200 }, { "res", 0.3f }, { "attack", 0.002f }, { "release", 0.08f } },
          "x.xx..x.x.x...x2", { 0, 0, 0, 12, 0, 0, 7, 0 }, { { SrcLfo1, DstFilterHi } } },
        // ------------------------------------------------ picture (drop a video; these wire its picture to the grains)
        { "picture to grain", "picture", "glass_choir", V { { "gain", 4.5f }, { "size", 120 }, { "density", 30 }, { "spray", 0.3f }, { "space", 0.55f }, { "cable1", 0.72f }, { "cable2", 0.5f }, { "cable3", 0.55f }, { "release", 1.5f } },
          "", {}, { { SrcLuma, DstDensity }, { SrcHue, DstPitch }, { SrcMotion, DstSpray } } },
        { "motion chops", "picture", "break_120", V { { "gain", 1.0f }, { "mode", ModeStep }, { "steps", 16 }, { "sizeSync", 1 }, { "sizeNote", 5 }, { "densSync", 1 }, { "densNote", 5 }, { "space", 0.3f }, { "cable1", 0.8f }, { "cable2", -0.6f }, { "attack", 0.002f }, { "release", 0.06f } },
          "xxxxxxxxxxxxxxxx", {}, { { SrcMotion, DstChaos }, { SrcLuma, DstFilterHi } }, "hits" },
        { "colour wash", "picture", "tape_strings", V { { "gain", 1.0f }, { "size", 500 }, { "density", 12 }, { "spray", 0.2f }, { "space", 0.8f }, { "cable1", 0.9f }, { "cable2", 0.6f }, { "attack", 1.0f }, { "release", 4.0f } },
          "", {}, { { SrcHue, DstPosition }, { SrcLuma, DstSpace } } },
        // ------------------------------------------------ follower (great on BLD FX)
        { "breathing room", "ambient", "glass_choir", V { { "gain", -2.5f }, { "size", 300 }, { "density", 16 }, { "spray", 0.25f }, { "space", 0.7f }, { "cable1", 0.7f }, { "attack", 0.5f }, { "release", 3.0f } },
          "", {}, { { SrcFollow, DstDensity } } },
        { "init", "init", "glass_choir", V {} },
    };
    return p;
}
} // namespace bld
