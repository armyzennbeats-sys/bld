// BLD's parameters (everything a DAW can automate) and the per-block copy into the engine.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Engine.h"

namespace bld
{
using APVTS = AudioProcessorValueTreeState;

namespace choices
{
    inline const StringArray modes { "hold", "step", "keys" };
    inline const StringArray tails { "ring", "duck", "choke" };
    inline const StringArray roots { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    inline const StringArray lfoShapes { "sine", "triangle", "saw", "square", "random" };
}

inline NormalisableRange<float> skewed (float lo, float hi, float centre)
{
    NormalisableRange<float> r (lo, hi); r.setSkewForCentre (centre); return r;
}

inline APVTS::ParameterLayout createLayout (bool fx)
{
    using P = AudioParameterFloat; using C = AudioParameterChoice; using B = AudioParameterBool; using I = AudioParameterInt;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto f = [&] (const char* id, const char* name, NormalisableRange<float> r, float def, const char* label = "",
                  std::function<String (float, int)> txt = nullptr)
    {
        auto attrs = AudioParameterFloatAttributes().withLabel (label);
        if (txt) attrs = attrs.withStringFromValueFunction (txt);
        p.push_back (std::make_unique<P> (ParameterID { id, 1 }, name, r, def, attrs));
    };
    auto pct = [] (float v, int) { return String (roundToInt (v * 100)) + "%"; };
    auto ms = [] (float v, int) { return v < 1000 ? String (roundToInt (v)) + " ms" : String (v / 1000.0f, 2) + " s"; };
    auto hz = [] (float v, int) { return v < 1000 ? String (roundToInt (v)) + " hz" : String (v / 1000.0f, 1) + " khz"; };
    auto sec = [] (float v, int) { return v < 1 ? String (roundToInt (v * 1000)) + " ms" : String (v, 2) + " s"; };
    auto ch = [&] (const char* id, const char* name, const StringArray& c, int def) { p.push_back (std::make_unique<C> (ParameterID { id, 1 }, name, c, def)); };
    auto bo = [&] (const char* id, const char* name, bool def) { p.push_back (std::make_unique<B> (ParameterID { id, 1 }, name, def)); };
    auto in = [&] (const char* id, const char* name, int lo, int hi, int def) { p.push_back (std::make_unique<I> (ParameterID { id, 1 }, name, lo, hi, def)); };

    ch ("mode", "Mode", choices::modes, 0);
    f ("position", "Position", { 0.0f, 1.0f }, fx ? 0.05f : 0.3f, "", [] (float v, int) { return String (v, 2); });
    f ("scan", "Scan", { -2.0f, 2.0f }, 0.0f, "x", [] (float v, int) { return String (v, 2) + "x"; });
    f ("start", "Region start", { 0.0f, 1.0f }, 0.0f, "", pct);
    f ("end", "Region end", { 0.0f, 1.0f }, 1.0f, "", pct);
    f ("size", "Size", skewed (4.0f, 2000.0f, 120.0f), 80.0f, "ms", ms);
    bo ("sizeSync", "Size sync", false);
    ch ("sizeNote", "Size note", noteNames(), 5);
    f ("density", "Density", skewed (0.5f, 200.0f, 24.0f), 24.0f, "/s", [] (float v, int) { return String (v, v < 10 ? 1 : 0) + " /s"; });
    bo ("densSync", "Density sync", false);
    ch ("densNote", "Density note", noteNames(), 5);
    f ("spray", "Spray", { 0.0f, 1.0f }, 0.1f, "", [] (float v, int) { return String (v, 2); });
    f ("pitch", "Pitch", { -24.0f, 24.0f, 1.0f }, 0.0f, "st", [] (float v, int) { return (v > 0 ? "+" : "") + String (roundToInt (v)) + " st"; });
    f ("fine", "Fine", { -100.0f, 100.0f }, 0.0f, "ct", [] (float v, int) { return String (roundToInt (v)) + " ct"; });
    f ("chaos", "Chaos", { 0.0f, 1.0f }, 0.15f, "", pct);
    f ("space", "Space", { 0.0f, 1.0f }, 0.4f, "", pct);
    f ("reverse", "Reverse", { 0.0f, 1.0f }, 0.0f, "", pct);
    ch ("window", "Grain shape", windowNames(), WHann);
    f ("attack", "Attack", skewed (0.001f, 5.0f, 0.2f), 0.012f, "s", sec);
    f ("decay", "Decay", skewed (0.005f, 5.0f, 0.4f), 0.18f, "s", sec);
    f ("sustain", "Sustain", { 0.0f, 1.0f }, 0.7f, "", pct);
    f ("release", "Release", skewed (0.005f, 10.0f, 0.8f), 0.9f, "s", sec);
    f ("aCurve", "Attack curve", { -1.0f, 1.0f }, 0.0f);
    f ("dCurve", "Decay curve", { -1.0f, 1.0f }, 0.0f);
    f ("rCurve", "Release curve", { -1.0f, 1.0f }, 0.0f);
    f ("filterLo", "Filter low", skewed (20.0f, 20000.0f, 600.0f), 20.0f, "hz", hz);
    f ("filterHi", "Filter high", skewed (20.0f, 20000.0f, 3000.0f), 20000.0f, "hz", hz);
    f ("res", "Resonance", { 0.0f, 1.0f }, 0.1f, "", [] (float v, int) { return String (v, 2); });
    ch ("scale", "Scale lock", scaleNames(), 0);
    ch ("root", "Scale root", choices::roots, 0);
    bo ("freeze", "Freeze", false);
    ch ("tail", "Tail", choices::tails, 0);
    in ("steps", "Steps", 1, kMaxCells, 16);
    ch ("stepNote", "Step length", noteNames(), 5);
    f ("swing", "Swing", { 0.0f, 0.75f }, 0.0f, "", pct);
    in ("voices", "Voices", 1, 8, 8);
    bo ("latch", "Play without MIDI", fx);
    f ("gain", "Output", { -36.0f, 12.0f }, 0.0f, "dB", [] (float v, int) { return String (v, 1) + " dB"; });
    f ("mix", "Mix", { 0.0f, 1.0f }, fx ? 0.5f : 1.0f, "", pct);
    for (int k = 1; k <= 2; ++k)
    {
        const String n (k);
        f (("lfo" + n + "Rate").toRawUTF8(), ("LFO " + n + " rate").toRawUTF8(), skewed (0.02f, 30.0f, 1.0f), k == 1 ? 0.3f : 2.0f, "hz", [] (float v, int) { return String (v, 2) + " hz"; });
        bo (("lfo" + n + "Sync").toRawUTF8(), ("LFO " + n + " sync").toRawUTF8(), k == 2);
        ch (("lfo" + n + "Note").toRawUTF8(), ("LFO " + n + " note").toRawUTF8(), noteNames(), k == 1 ? 14 : 8);
        ch (("lfo" + n + "Shape").toRawUTF8(), ("LFO " + n + " shape").toRawUTF8(), choices::lfoShapes, k == 1 ? 0 : 1);
    }
    for (int k = 1; k <= kMaxCables; ++k)
        f (("cable" + String (k)).toRawUTF8(), ("Cable " + String (k) + " depth").toRawUTF8(), { -1.0f, 1.0f }, 0.5f, "",
           [] (float v, int) { return String (roundToInt (v * 100)) + "%"; });
    return { p.begin(), p.end() };
}

inline float pv (APVTS& s, const char* id) { return s.getRawParameterValue (id)->load(); }
inline int pi (APVTS& s, const char* id) { return roundToInt (s.getRawParameterValue (id)->load()); }
inline bool pb (APVTS& s, const char* id) { return s.getRawParameterValue (id)->load() > 0.5f; }

// cached raw pointers so the audio thread doesn't look parameters up by name each block
struct ParamCache
{
    std::atomic<float> *mode, *position, *scan, *start, *end, *size, *sizeSync, *sizeNote, *density, *densSync, *densNote, *spray, *pitch, *fine,
        *chaos, *space, *reverse, *window, *attack, *decay, *sustain, *release, *aCurve, *dCurve, *rCurve, *filterLo, *filterHi, *res, *scale,
        *root, *freeze, *tail, *steps, *stepNote, *swing, *voices, *latch, *gain, *mix;
    std::atomic<float>* lfoRate[2]; std::atomic<float>* lfoSync[2]; std::atomic<float>* lfoNote[2]; std::atomic<float>* lfoShape[2];
    std::atomic<float>* cable[kMaxCables];

    explicit ParamCache (APVTS& s)
    {
        auto g = [&s] (const String& id) { return s.getRawParameterValue (id); };
        mode = g ("mode"); position = g ("position"); scan = g ("scan"); start = g ("start"); end = g ("end"); size = g ("size");
        sizeSync = g ("sizeSync"); sizeNote = g ("sizeNote"); density = g ("density"); densSync = g ("densSync"); densNote = g ("densNote");
        spray = g ("spray"); pitch = g ("pitch"); fine = g ("fine"); chaos = g ("chaos"); space = g ("space"); reverse = g ("reverse");
        window = g ("window"); attack = g ("attack"); decay = g ("decay"); sustain = g ("sustain"); release = g ("release");
        aCurve = g ("aCurve"); dCurve = g ("dCurve"); rCurve = g ("rCurve"); filterLo = g ("filterLo"); filterHi = g ("filterHi"); res = g ("res");
        scale = g ("scale"); root = g ("root"); freeze = g ("freeze"); tail = g ("tail"); steps = g ("steps"); stepNote = g ("stepNote");
        swing = g ("swing"); voices = g ("voices"); latch = g ("latch"); gain = g ("gain"); mix = g ("mix");
        for (int k = 0; k < 2; ++k)
        {
            const String n (k + 1);
            lfoRate[k] = g ("lfo" + n + "Rate"); lfoSync[k] = g ("lfo" + n + "Sync"); lfoNote[k] = g ("lfo" + n + "Note"); lfoShape[k] = g ("lfo" + n + "Shape");
        }
        for (int k = 0; k < kMaxCables; ++k) cable[k] = g ("cable" + String (k + 1));
    }

    void fill (Settings& s) const
    {
        auto r = [] (std::atomic<float>* a) { return a->load(); };
        auto ri = [] (std::atomic<float>* a) { return roundToInt (a->load()); };
        auto rb = [] (std::atomic<float>* a) { return a->load() > 0.5f; };
        s.mode = ri (mode); s.position = r (position); s.scan = r (scan); s.start = r (start); s.end = r (end);
        s.sizeMs = r (size); s.sizeSync = rb (sizeSync); s.sizeNote = ri (sizeNote);
        s.density = r (density); s.densSync = rb (densSync); s.densNote = ri (densNote);
        s.spray = r (spray); s.pitch = r (pitch); s.fine = r (fine); s.chaos = r (chaos); s.space = r (space); s.reverse = r (reverse);
        s.window = ri (window); s.attack = r (attack); s.decay = r (decay); s.sustain = r (sustain); s.release = r (release);
        s.aCurve = r (aCurve); s.dCurve = r (dCurve); s.rCurve = r (rCurve);
        s.filterLo = r (filterLo); s.filterHi = r (filterHi); s.res = r (res);
        s.scale = ri (scale); s.scaleRoot = ri (root); s.freeze = rb (freeze); s.tail = ri (tail);
        s.steps = ri (steps); s.stepNote = ri (stepNote); s.swing = r (swing); s.voices = ri (voices);
        s.gainDb = r (gain); s.mix = r (mix);
        for (int k = 0; k < 2; ++k) { s.lfoRate[k] = r (lfoRate[k]); s.lfoSync[k] = rb (lfoSync[k]); s.lfoNote[k] = ri (lfoNote[k]); s.lfoShape[k] = ri (lfoShape[k]); }
        for (int k = 0; k < kMaxCables; ++k) s.cables[(size_t) k].depth = r (cable[k]);
    }
};
} // namespace bld
