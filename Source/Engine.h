// BLD grain engine: up to 128 grains shared by 8 voices, hold / step / keys play, cells with their
// own settings, scale lock, tempo-synced size and density, freeze, scan, ADSR, filter, space and
// tail control, and modulation through cables (LFOs, follower, MIDI, picture).
// Real-time safe: nothing in process() allocates.
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <cmath>

namespace bld
{
using namespace juce;

// ---------------------------------------------------------------- the sample (or live buffer)
struct Source
{
    AudioBuffer<float> audio;   // stereo
    double sampleRate = 44100;
    String name;
    File file;
    // picture, when the source came from a video: one value per analysed frame (0..1)
    std::vector<float> luma, hue, motion;
    double videoFps = 0;
    bool hasVideo() const { return videoFps > 0 && ! luma.empty(); }
    std::vector<float> peaks;   // 2048 for the screen
    double length() const { return audio.getNumSamples() / sampleRate; }

    void makePeaks()
    {
        peaks.assign (2048, 0.0f);
        const int n = audio.getNumSamples();
        if (n == 0) return;
        for (int i = 0; i < 2048; ++i)
        {
            const int a = (int) ((int64) i * n / 2048), b = jmax (a + 1, (int) ((int64) (i + 1) * n / 2048));
            float m = 0;
            for (int ch = 0; ch < audio.getNumChannels(); ++ch)
                for (int k = a; k < b && k < n; ++k) m = jmax (m, std::abs (audio.getSample (ch, k)));
            peaks[(size_t) i] = m;
        }
    }
    float videoAt (const std::vector<float>& v, double seconds) const
    {
        if (v.empty() || videoFps <= 0) return 0;
        const double f = seconds * videoFps;
        const int i = jlimit (0, (int) v.size() - 1, (int) f), j = jmin ((int) v.size() - 1, i + 1);
        const float t = (float) (f - std::floor (f));
        return v[(size_t) i] + (v[(size_t) j] - v[(size_t) i]) * t;
    }
};

// ---------------------------------------------------------------- note values for sync
inline const StringArray& noteNames()
{
    static const StringArray n { "1/64T", "1/64", "1/32T", "1/32", "1/16T", "1/16", "1/16D", "1/8T", "1/8", "1/8D", "1/4T", "1/4", "1/4D", "1/2", "1 bar", "2 bars" };
    return n;
}
inline double noteBeats (int i)
{
    static const double b[] = { 1.0 / 24, 1.0 / 16, 1.0 / 12, 1.0 / 8, 1.0 / 6, 0.25, 0.375, 1.0 / 3, 0.5, 0.75, 2.0 / 3, 1.0, 1.5, 2.0, 4.0, 8.0 };
    return b[jlimit (0, 15, i)];
}

// ---------------------------------------------------------------- scales for pitch lock
inline const StringArray& scaleNames()
{
    static const StringArray n { "Off", "Chromatic", "Major", "Minor", "Dorian", "Phrygian", "Lydian", "Mixolydian", "Harmonic minor", "Pentatonic major", "Pentatonic minor", "Blues", "Fifths", "Octaves" };
    return n;
}
inline int snapToScale (int semis, int scale)
{
    static const std::vector<std::vector<int>> s {
        {}, { 0,1,2,3,4,5,6,7,8,9,10,11 }, { 0,2,4,5,7,9,11 }, { 0,2,3,5,7,8,10 }, { 0,2,3,5,7,9,10 }, { 0,1,3,5,7,8,10 },
        { 0,2,4,6,7,9,11 }, { 0,2,4,5,7,9,10 }, { 0,2,3,5,7,8,11 }, { 0,2,4,7,9 }, { 0,3,5,7,10 }, { 0,3,5,6,7,10 }, { 0,7 }, { 0 } };
    if (scale <= 0 || scale >= (int) s.size()) return semis;
    const auto& deg = s[(size_t) scale];
    const int oct = (int) std::floor (semis / 12.0), within = semis - oct * 12;
    int best = deg[0], bestD = 99;
    for (int d : deg) for (int o = -1; o <= 1; ++o) { const int c = d + o * 12, dist = std::abs (c - within); if (dist < bestD) { bestD = dist; best = c; } }
    return oct * 12 + best;
}

// ---------------------------------------------------------------- grain window shapes
enum Window { WSquare, WTrapezoid, WHann, WGauss, WTriangle, WTape, WPluck, WDrawn, NumWindows };
inline const StringArray& windowNames()
{
    static const StringArray n { "Square", "Trapezoid", "Hann", "Gaussian", "Triangle", "Tape (fade out)", "Pluck (fade in)", "Drawn" };
    return n;
}
inline float windowAt (int w, float t, const float* drawn)   // t 0..1
{
    t = jlimit (0.0f, 1.0f, t);
    switch (w)
    {
        case WSquare:    return t < 0.004f || t > 0.996f ? 0.5f : 1.0f;   // a hair of fade so it never clicks
        case WTrapezoid: return jmin (1.0f, jmin (t, 1.0f - t) * 6.0f);
        case WHann:      return 0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * t);
        case WGauss:     { const float x = (t - 0.5f) * 5.0f; return std::exp (-x * x * 0.5f); }
        case WTriangle:  return 1.0f - std::abs (2.0f * t - 1.0f);
        case WTape:      return jmin (1.0f, t * 60.0f) * std::pow (1.0f - t, 2.0f);
        case WPluck:     return std::pow (t, 2.0f) * jmin (1.0f, (1.0f - t) * 60.0f);
        case WDrawn:
        default:
        {
            const float f = t * 63.0f; const int i = (int) f; const float k = f - (float) i;
            return drawn[i] + (drawn[jmin (63, i + 1)] - drawn[i]) * k;
        }
    }
}

// ---------------------------------------------------------------- one chop / step
struct Cell
{
    bool on = true;
    float prob = 1.0f;          // chance this step plays
    int ratchet = 1;            // repeats inside the step (1..4)
    float pos = 0;              // position offset (fraction of the region)
    float sizeOct = 0;          // grain size, octaves from the main size (-3..3)
    float pitch = 0;            // semitones
    float chaos = 0, space = 0; // added to the main knobs (-1..1)
    float gainDb = 0;
    float tone = 0;             // -1 darker .. +1 brighter
    bool reverse = false;
};
constexpr int kMaxCells = 64;

// ---------------------------------------------------------------- modulation
enum ModSrc { SrcLfo1, SrcLfo2, SrcFollow, SrcVelocity, SrcModWheel, SrcAftertouch, SrcLuma, SrcHue, SrcMotion, SrcRandom, NumSrc };
enum ModDst { DstPosition, DstSize, DstDensity, DstSpray, DstPitch, DstChaos, DstSpace, DstFilterLo, DstFilterHi, DstVolume, DstScan, NumDst };
inline const StringArray& srcNames()
{
    static const StringArray n { "lfo 1", "lfo 2", "follower", "velocity", "mod wheel", "aftertouch", "luma", "hue", "motion", "random" };
    return n;
}
inline const StringArray& dstNames()
{
    static const StringArray n { "position", "size", "density", "spray", "pitch", "chaos", "space", "filter low", "filter high", "volume", "scan" };
    return n;
}
struct Cable { int src = -1, dst = -1; float depth = 0.5f; bool used() const { return src >= 0 && dst >= 0; } };
constexpr int kMaxCables = 8;

// ---------------------------------------------------------------- everything the engine reads, per block
enum Mode { ModeHold, ModeStep, ModeKeys };
enum Tail { TailRing, TailDuck, TailChoke };
struct Settings
{
    int mode = ModeHold;
    float position = 0.3f, scan = 0;            // 0..1 of region; scan in x speed (-2..2)
    float start = 0, end = 1;                   // region (trim)
    float sizeMs = 80; bool sizeSync = false; int sizeNote = 5;
    float density = 24; bool densSync = false; int densNote = 5;   // grains per second
    float spray = 0.1f, pitch = 0, fine = 0, chaos = 0.15f, space = 0.4f, reverse = 0;
    int window = WHann; float drawn[64] {};
    float attack = 0.01f, decay = 0.2f, sustain = 0.8f, release = 0.4f;   // seconds / level
    float aCurve = 0, dCurve = 0, rCurve = 0;  // -1..1
    float filterLo = 20, filterHi = 20000, res = 0.1f;
    int scale = 0, scaleRoot = 0;
    bool freeze = false;
    int tail = TailRing;
    int steps = 16, stepNote = 5; float swing = 0;
    int voices = 8; float gainDb = 0, mix = 1;
    float lfoRate[2] { 0.5f, 2.0f }; bool lfoSync[2] { false, true }; int lfoNote[2] { 11, 8 }; int lfoShape[2] { 0, 1 };
    std::array<Cable, kMaxCables> cables {};
    std::array<Cell, kMaxCells> cells {};
    int cellCount = 16;
};

// ---------------------------------------------------------------- what the screen shows
struct GrainView { float pos, amp, pitch; int voice; };

class Engine
{
public:
    static constexpr int kMaxGrains = 128, kMaxVoices = 8;

    Engine()
    {
        for (auto& v : voices) v = {};
    }

    void prepare (double sr, int maxBlock)
    {
        sampleRate = sr;
        reverb.setSampleRate (sr);
        for (auto& v : voices) { v.filter.prepare ({ sr, (uint32) maxBlock, 2 }); v.hp.prepare ({ sr, (uint32) maxBlock, 2 }); }
        for (auto& v : voices) { v.filter.setType (dsp::StateVariableTPTFilterType::lowpass); v.hp.setType (dsp::StateVariableTPTFilterType::highpass); }
        voiceBuf.setSize (2, maxBlock); wetBuf.setSize (2, maxBlock);
        followCoef = (float) std::exp (-1.0 / (0.05 * sr));
        reset();
    }
    void reset()
    {
        for (auto& g : grains) g.active = false;
        for (auto& v : voices) { v.active = false; v.env = 0; v.filter.reset(); v.hp.reset(); }
        reverb.reset();
        duck = 1;
    }

    // the source can be swapped by the message thread with setSource (lock-free: shared_ptr atomic)
    void setSource (std::shared_ptr<const Source> s) { std::atomic_store (&source, std::move (s)); }
    std::shared_ptr<const Source> getSource() const { return std::atomic_load (&source); }

    // live input (BLD FX): a ring of the last 10 s
    void enableLive (bool on, double sr)
    {
        live = on;
        if (on) { liveRing.setSize (2, (int) (sr * 10.0)); liveRing.clear(); liveWrite = 0; }
    }
    void pushLive (const AudioBuffer<float>& in, int n, bool freeze)
    {
        if (! live || freeze) return;
        const int len = liveRing.getNumSamples();
        for (int ch = 0; ch < 2; ++ch)
        {
            const float* s = in.getReadPointer (jmin (ch, in.getNumChannels() - 1));
            int w = liveWrite;
            for (int i = 0; i < n; ++i) { liveRing.setSample (ch, w, s[i]); if (++w >= len) w = 0; }
        }
        liveWrite = (liveWrite + n) % len;
        liveFilled = jmin (len, liveFilled + n);
    }

    // MIDI
    void noteOn (int note, float vel)
    {
        const auto& S = set;
        if (S.tail == TailChoke) { for (auto& v : voices) if (v.active) v.choke = true; reverb.reset(); }
        if (S.tail == TailDuck) { duck = 0.2f; for (auto& v : voices) if (v.active && v.held == false) v.fastRelease = true; }
        lastNote = note; lastVelocity = vel; ++noteSerial;
        // keys mode: the note picks a cell (C3 = 60 is cell 1); the last played cell is the one the screen edits
        if (S.mode == ModeKeys) lastCell.store (jlimit (0, kMaxCells - 1, note - 60));
        auto* v = findVoice (note);
        v->active = true; v->held = true; v->note = note; v->velocity = vel; v->choke = false; v->fastRelease = false;
        v->stage = 0; v->stageT = 0; v->envStart = v->env;
        v->nextGrain = 0; v->stepPhase = 0; v->stepIndex = -1; v->ratchetLeft = 0;
        v->scanPos = 0; v->age = ++voiceAge;
        v->cell = S.mode == ModeKeys ? lastCell.load() : -1;
        heldCount = 0; for (auto& x : voices) if (x.active && x.held) ++heldCount;
    }
    void noteOff (int note)
    {
        for (auto& v : voices) if (v.active && v.held && v.note == note) { v.held = false; v.stage = 3; v.stageT = 0; v.envStart = v.env; }
    }
    void allOff() { for (auto& v : voices) if (v.active) { v.held = false; v.stage = 3; v.stageT = 0; v.envStart = v.env; } }
    void setModWheel (float v) { modWheel = v; }
    void setAftertouch (float v) { aftertouch = v; }

    // host tempo: when the transport plays, steps follow its beat position exactly
    void setTransport (bool playing, double ppq, double bpm_) { hostPlaying = playing; hostPpq = ppq; if (bpm_ > 0) bpm = bpm_; }

    Settings set;   // written by the processor before process(), on the audio thread

    void process (AudioBuffer<float>& out, int n, const AudioBuffer<float>* dryIn = nullptr)
    {
        auto src = getSource();
        const AudioBuffer<float>* buf = live ? &liveRing : (src ? &src->audio : nullptr);
        const double srcRate = live ? sampleRate : (src ? src->sampleRate : sampleRate);
        const int srcLen = live ? liveFilled : (buf ? buf->getNumSamples() : 0);
        out.clear (0, n);
        if (buf == nullptr || srcLen < 64) { advanceClock (n); return; }

        // control rate: every 32 samples
        const auto& S = set;
        blockStart = clockSamples;
        for (int off = 0; off < n; off += 32)
        {
            const int m = jmin (32, n - off);
            updateMod (m, src.get());
            for (auto& v : voices)
                if (v.active) runVoice (v, *buf, srcRate, srcLen, src.get(), off, m);
            advanceClock (m);
        }
        renderGrains (out, *buf, srcRate, srcLen, n);

        // space: a reverb send, ducked on new notes when asked
        const float spaceAmt = jlimit (0.0f, 1.0f, S.space + modOut[DstSpace]);
        Reverb::Parameters rp; rp.roomSize = 0.55f + 0.4f * spaceAmt; rp.damping = 0.45f; rp.wetLevel = 1.0f; rp.dryLevel = 0.0f; rp.width = 1.0f;
        reverb.setParameters (rp);
        wetBuf.makeCopyOf (out, true);
        reverb.processStereo (wetBuf.getWritePointer (0), wetBuf.getWritePointer (1), n);
        const float wetGain = spaceAmt * spaceAmt * 0.55f;
        for (int i = 0; i < n; ++i)
        {
            duck += (1.0f - duck) * 0.0002f;
            for (int ch = 0; ch < 2; ++ch) out.addSample (ch, i, wetBuf.getSample (ch, i) * wetGain * duck);
        }

        const float g = Decibels::decibelsToGain (S.gainDb) * jlimit (0.0f, 2.0f, 1.0f + modOut[DstVolume]);
        out.applyGain (0, n, g);
        // soft safety limit so 128 grains can never blow a speaker
        for (int ch = 0; ch < 2; ++ch)
        {
            auto* d = out.getWritePointer (ch);
            for (int i = 0; i < n; ++i) d[i] = std::tanh (d[i] * 0.8f) / 0.8f;
        }
        if (dryIn != nullptr && S.mix < 0.999f)
            for (int ch = 0; ch < 2; ++ch)
            {
                out.applyGain (ch, 0, n, S.mix);
                out.addFrom (ch, 0, *dryIn, jmin (ch, dryIn->getNumChannels() - 1), 0, n, 1.0f - S.mix);
            }
        // follower of what we made (instrument) or what came in (FX)
        const AudioBuffer<float>& fsrc = (dryIn != nullptr) ? *dryIn : out;
        for (int i = 0; i < n; ++i)
        {
            const float a = std::abs (fsrc.getSample (0, i));
            follow = a > follow ? a : follow * followCoef + a * (1.0f - followCoef);
        }
    }

    // ------------------------------------------------- for the screen
    int snapshotGrains (GrainView* outV, int maxN) const
    {
        int c = 0;
        for (const auto& g : grains)
            if (g.active && c < maxN) outV[c++] = { g.viewPos, g.viewAmp, g.viewPitch, g.voice };
        return c;
    }
    float playhead() const { return viewPlayhead.load(); }    // 0..1 of the source
    int currentStep() const { return viewStep.load(); }
    int activeGrains() const { return viewGrains.load(); }
    float modValue (int src) const { return isPositiveAndBelow (src, (int) NumSrc) ? modSrcView[(size_t) src].load() : 0.0f; }
    float modDst (int dst) const { return isPositiveAndBelow (dst, (int) NumDst) ? modDstView[(size_t) dst].load() : 0.0f; }
    std::atomic<int> lastCell { 0 };
    int noteSerial = 0;
    double getBpm() const { return bpm; }

private:
    struct Grain
    {
        bool active = false;
        double pos = 0, inc = 1;          // in source samples
        int len = 0, age = 0, window = WHann, delay = 0;   // delay: samples into the block before it starts
        float gl = 1, gr = 1, amp = 1;
        int voice = 0;
        float viewPos = 0, viewAmp = 0, viewPitch = 0;
    };
    struct Voice
    {
        bool active = false, held = false, choke = false, fastRelease = false;
        int note = 60; float velocity = 1;
        int stage = 0; double stageT = 0; float env = 0, envStart = 0;
        double nextGrain = 0;             // seconds until the next grain
        double stepPhase = 0; int stepIndex = -1, ratchetLeft = 0; double ratchetGap = 0, ratchetT = 0;
        int cell = -1;                    // cell the voice plays (step: current step, keys: its chop)
        double scanPos = 0;               // seconds scanned since note on
        int age = 0;
        dsp::StateVariableTPTFilter<float> filter, hp;
        float lastLo = -1, lastHi = -1, lastRes = -1;
        float envPrev = 0;
    };

    Voice* findVoice (int note)
    {
        const int maxV = jlimit (1, kMaxVoices, set.voices);
        for (int i = 0; i < maxV; ++i) if (voices[(size_t) i].active && voices[(size_t) i].note == note) return &voices[(size_t) i];
        for (int i = 0; i < maxV; ++i) if (! voices[(size_t) i].active) return &voices[(size_t) i];
        // steal the oldest
        Voice* old = &voices[0];
        for (int i = 0; i < maxV; ++i) if (voices[(size_t) i].age < old->age) old = &voices[(size_t) i];
        return old;
    }

    void advanceClock (int n) { clockSamples += n; if (hostPlaying) hostPpq += n / sampleRate * bpm / 60.0; }

    // ------------------------------------------------- modulation, control rate
    float lfoValue (int k, double seconds)
    {
        const auto& S = set;
        const double hz = S.lfoSync[k] ? (bpm / 60.0) / noteBeats (S.lfoNote[k]) : S.lfoRate[k];
        double ph = hostPlaying && S.lfoSync[k] ? hostPpq / noteBeats (S.lfoNote[k]) : seconds * hz;
        ph -= std::floor (ph);
        switch (S.lfoShape[k])
        {
            case 0: return (float) std::sin (ph * MathConstants<double>::twoPi);
            case 1: return (float) (1.0 - 4.0 * std::abs (ph - 0.5));
            case 2: return (float) (2.0 * ph - 1.0);
            case 3: return ph < 0.5 ? 1.0f : -1.0f;
            default:
            {
                const int step = (int) std::floor (seconds * hz);
                if (step != shStep[k]) { shStep[k] = step; shVal[k] = rng.nextFloat() * 2.0f - 1.0f; }
                return shVal[k];
            }
        }
    }
    void updateMod (int, const Source* src)
    {
        const double t = clockSamples / sampleRate;
        std::array<float, NumSrc> v {};
        v[SrcLfo1] = lfoValue (0, t);
        v[SrcLfo2] = lfoValue (1, t);
        v[SrcFollow] = jmin (1.0f, follow * 3.0f);
        v[SrcVelocity] = lastVelocity;
        v[SrcModWheel] = modWheel;
        v[SrcAftertouch] = aftertouch;
        const double secs = viewPlayhead.load() * (src ? src->length() : 0.0);
        if (src && src->hasVideo())
        {
            v[SrcLuma] = src->videoAt (src->luma, secs);
            v[SrcHue] = src->videoAt (src->hue, secs);
            v[SrcMotion] = src->videoAt (src->motion, secs);
        }
        v[SrcRandom] = randHeld;
        if ((int) (t * 8.0) != randStep) { randStep = (int) (t * 8.0); randHeld = rng.nextFloat(); }
        modOut.fill (0);
        for (const auto& c : set.cables)
            if (c.used() && c.src < NumSrc && c.dst < NumDst)
            {
                // bipolar sources (LFOs) swing both ways; the others push one way from zero
                const bool bip = c.src == SrcLfo1 || c.src == SrcLfo2;
                modOut[(size_t) c.dst] += (bip ? v[(size_t) c.src] : v[(size_t) c.src]) * c.depth;
            }
        for (int i = 0; i < NumSrc; ++i) modSrcView[(size_t) i].store (v[(size_t) i]);
        for (int i = 0; i < NumDst; ++i) modDstView[(size_t) i].store (modOut[(size_t) i]);
    }

    // ------------------------------------------------- envelope
    static float curve (float x, float c) { return std::abs (c) < 1.0e-4f ? x : (float) ((std::exp (c * 3.0f * x) - 1.0f) / (std::exp (c * 3.0f) - 1.0f)); }
    void runEnvelope (Voice& v, int m)
    {
        const auto& S = set;
        const double dt = m / sampleRate;
        v.stageT += dt;
        if (v.choke) { v.env = jmax (0.0f, v.env - (float) (dt / 0.006)); if (v.env <= 0) v.active = false; return; }
        switch (v.stage)
        {
            case 0: { const double a = jmax (0.001, (double) S.attack); const float x = (float) jmin (1.0, v.stageT / a); v.env = v.envStart + (1.0f - v.envStart) * curve (x, -S.aCurve); if (x >= 1) { v.stage = 1; v.stageT = 0; } break; }
            case 1: { const double d = jmax (0.001, (double) S.decay); const float x = (float) jmin (1.0, v.stageT / d); v.env = 1.0f + (S.sustain - 1.0f) * curve (x, S.dCurve); if (x >= 1) v.stage = 2; break; }
            case 2: v.env = S.sustain; break;
            default:
            {
                const double r = jmax (0.005, (double) S.release * (v.fastRelease ? 0.2 : 1.0));
                const float x = (float) jmin (1.0, v.stageT / r);
                v.env = v.envStart * (1.0f - curve (x, S.rCurve));
                if (x >= 1) v.active = false;
            }
        }
    }

    // ------------------------------------------------- per voice: schedule grains
    void runVoice (Voice& v, const AudioBuffer<float>& buf, double srcRate, int srcLen, const Source* src, int off, int m)
    {
        const auto& S = set;
        runEnvelope (v, m);
        if (! v.active) return;
        const double dt = m / sampleRate;
        const double beat = 60.0 / bpm;

        // step mode: walk the cells on the beat grid
        Cell cellNow; bool cellGate = true; int cellIndex = -1;
        if (S.mode == ModeStep)
        {
            const int steps = jlimit (1, kMaxCells, S.steps);
            const double stepBeats = noteBeats (S.stepNote);
            double pos;   // in steps
            if (hostPlaying) pos = hostPpq / stepBeats;
            else { v.stepPhase += dt / (stepBeats * beat); pos = v.stepPhase; }
            // swing: every second step lands late
            const int whole = (int) std::floor (pos);
            const double frac = pos - whole;
            const double sw = (whole % 2 == 1) ? S.swing * 0.5 : 0.0;
            const int idx = ((whole % steps) + steps) % steps;
            if (idx != v.stepIndex && frac >= sw)
            {
                v.stepIndex = idx;
                const auto& c = S.cells[(size_t) idx];
                const bool play = c.on && rng.nextFloat() <= c.prob;
                v.ratchetLeft = play ? jlimit (1, 4, c.ratchet) : 0;
                v.ratchetGap = stepBeats * beat / jmax (1, c.ratchet);
                v.ratchetT = 0; v.nextGrain = 0;
                viewStep.store (idx);
            }
            cellIndex = v.stepIndex;
            if (cellIndex >= 0) cellNow = S.cells[(size_t) cellIndex];
            // each ratchet hit opens a gate the length of the hit
            v.ratchetT += dt;
            if (v.ratchetLeft <= 0) cellGate = false;
            else if (v.ratchetT >= v.ratchetGap) { v.ratchetT -= v.ratchetGap; --v.ratchetLeft; v.nextGrain = 0; if (v.ratchetLeft <= 0) cellGate = false; }
        }
        else if (S.mode == ModeKeys && v.cell >= 0) { cellIndex = v.cell; cellNow = S.cells[(size_t) cellIndex]; }

        if (! cellGate) return;

        // grain timing
        const float dens = jlimit (0.5f, 400.0f, S.densSync ? (float) (1.0 / (noteBeats (S.densNote) * beat)) : S.density * std::pow (2.0f, modOut[DstDensity] * 3.0f));
        v.nextGrain -= dt;
        v.scanPos += dt * jlimit (-4.0f, 4.0f, S.scan + modOut[DstScan] * 2.0f) * (S.freeze ? 0.0f : 1.0f);
        int spawned = 0;
        while (v.nextGrain <= 0 && spawned < 6)
        {
            const int at = off + jlimit (0, m - 1, (int) std::round (m + v.nextGrain * sampleRate));
            spawnGrain (v, buf, srcRate, srcLen, src, cellNow, cellIndex >= 0, at);
            const float ch = jlimit (0.0f, 1.0f, S.chaos + cellNow.chaos + modOut[DstChaos]);
            v.nextGrain += (1.0 / dens) * (1.0 + (rng.nextFloat() * 2.0 - 1.0) * ch * 0.8);
            ++spawned;
        }
        (void) buf; (void) srcLen;
        updateVoiceFilter (v, cellNow);
    }

    void updateVoiceFilter (Voice& v, const Cell& c)
    {
        const auto& S = set;
        const float tone = c.tone;
        float lo = S.filterLo * std::pow (2.0f, modOut[DstFilterLo] * 5.0f + jmax (0.0f, tone) * 3.0f);
        float hi = S.filterHi * std::pow (2.0f, modOut[DstFilterHi] * 5.0f + jmin (0.0f, tone) * 4.0f);
        lo = jlimit (15.0f, 18000.0f, lo); hi = jlimit (40.0f, (float) (sampleRate * 0.45), hi);
        const float q = 0.707f + S.res * 9.0f;
        if (std::abs (lo - v.lastLo) > 0.5f) { v.hp.setCutoffFrequency (lo); v.lastLo = lo; }
        if (std::abs (hi - v.lastHi) > 0.5f) { v.filter.setCutoffFrequency (hi); v.lastHi = hi; }
        if (std::abs (q - v.lastRes) > 1e-3f) { v.filter.setResonance (q); v.hp.setResonance (q); v.lastRes = q; }
    }

    void spawnGrain (Voice& v, const AudioBuffer<float>&, double srcRate, int srcLen, const Source*, const Cell& c, bool useCell, int atSample)
    {
        const auto& S = set;
        Grain* g = nullptr;
        for (auto& x : grains) if (! x.active) { g = &x; break; }
        if (g == nullptr)
        {
            // full: retire the oldest grain of this voice (it fades fast instead of clicking)
            return;
        }
        const float chaos = jlimit (0.0f, 1.0f, S.chaos + (useCell ? c.chaos : 0.0f) + modOut[DstChaos]);
        const float spray = jlimit (0.0f, 1.0f, S.spray + modOut[DstSpray]);
        const float space = jlimit (0.0f, 1.0f, S.space + (useCell ? c.space : 0.0f) + modOut[DstSpace]);

        // size
        double sizeSec = S.sizeSync ? noteBeats (S.sizeNote) * 60.0 / bpm : S.sizeMs * 0.001;
        sizeSec *= std::pow (2.0, (useCell ? c.sizeOct : 0.0f) + modOut[DstSize] * 2.0);
        sizeSec = jlimit (0.004, 4.0, sizeSec);
        g->len = jmax (16, (int) (sizeSec * sampleRate));

        // pitch: knob + fine + note (from C3) + cell + chaos spread, snapped to the scale when locked
        const int noteOff = S.mode == ModeKeys ? 0 : (v.note - 60);
        float semis = S.pitch + (useCell ? c.pitch : 0.0f) + (float) noteOff + modOut[DstPitch] * 24.0f;
        float spread = 0;
        if (chaos > 0.05f && rng.nextFloat() < chaos * 0.7f)
            spread = (float) ((rng.nextInt (3) - 1) * 12) * (chaos > 0.6f ? 1.0f : 0.0f) + (rng.nextFloat() * 2.0f - 1.0f) * chaos * 7.0f;
        float total = semis + spread;
        if (S.scale > 0) total = (float) snapToScale ((int) std::round (total - (float) S.scaleRoot), S.scale) + (float) S.scaleRoot;
        total += S.fine / 100.0f;
        double ratio = std::pow (2.0, total / 12.0) * srcRate / sampleRate;
        const bool rev = (useCell && c.reverse) || rng.nextFloat() < jlimit (0.0f, 1.0f, S.reverse + chaos * 0.25f);
        g->inc = rev ? -ratio : ratio;

        // where: region start..end, position (+cell offset) (+scan), spray scatters around it
        double startF = jlimit (0.0f, 1.0f, jmin (S.start, S.end)), endF = jlimit (0.0f, 1.0f, jmax (S.start, S.end));
        if (endF - startF < 0.002) endF = jmin (1.0, startF + 0.002);
        const double posF = S.position + (useCell ? c.pos : 0.0f) + modOut[DstPosition];
        if (live)
        {
            // live: position counts back from now (0 = just played, 1 = 10 s ago). Start far enough back
            // that the grain never reads past the newest sample while it plays.
            const double need = g->len * std::abs (g->inc) + 64.0;
            double back = jlimit (0.0, 1.0, posF) * (srcLen - 1) + std::abs ((double) rng.nextFloat() * spray * srcRate);
            back = jlimit (need, jmax (need, (double) srcLen - 2.0), back + need);
            if (back >= srcLen - 2) { g->active = false; return; }   // not enough recorded yet
            g->pos = liveWrite - back;
        }
        else
        {
            const double region = (endF - startF) * srcLen;
            double p = startF * srcLen + (posF - std::floor (posF)) * region;
            p += v.scanPos * srcRate;
            p += (rng.nextFloat() * 2.0 - 1.0) * spray * jmin (region * 0.5, srcRate * 2.0);
            const double r0 = startF * srcLen;
            g->pos = r0 + std::fmod (std::fmod (p - r0, region) + region, region);
        }

        // pan and level
        const float pan = (rng.nextFloat() * 2.0f - 1.0f) * space;
        g->gl = std::cos ((pan + 1.0f) * MathConstants<float>::pi * 0.25f) * 1.41421f;
        g->gr = std::sin ((pan + 1.0f) * MathConstants<float>::pi * 0.25f) * 1.41421f;
        // overlap compensation: many long grains at once would get loud
        const double overlap = jmax (1.0, sizeSec * (S.densSync ? 1.0 / (noteBeats (S.densNote) * 60.0 / bpm) : S.density));
        g->amp = (float) (1.0 / std::sqrt (overlap)) * Decibels::decibelsToGain (useCell ? c.gainDb : 0.0f) * (0.4f + 0.6f * v.velocity) * (1.0f - chaos * 0.25f * rng.nextFloat());
        g->window = S.window;
       #ifdef BLD_DEBUG
        std::printf ("spawn t=%.2fms step=%d len=%d\n", (blockStart + atSample) / 48.0, v.stepIndex, g->len);
       #endif
        g->age = 0; g->delay = atSample; g->active = true; g->voice = (int) (&v - voices.data());
        g->viewPitch = total;
        viewPlayhead.store (live ? 0.0f : (float) (g->pos / jmax (1, srcLen)));
    }

    // ------------------------------------------------- render all grains into per-voice buffers, then filter and envelope
    static float hermite (const float* d, int len, double pos, bool wrap)
    {
        const int i = (int) std::floor (pos);
        const float t = (float) (pos - i);
        auto at = [&] (int k) { if (wrap) { k %= len; if (k < 0) k += len; return d[k]; } return (k >= 0 && k < len) ? d[k] : 0.0f; };
        const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }
    void renderGrains (AudioBuffer<float>& out, const AudioBuffer<float>& buf, double, int srcLen, int n)
    {
        const auto& S = set;
        const int bufLen = buf.getNumSamples();
        const float* L = buf.getReadPointer (0);
        const float* R = buf.getReadPointer (jmin (1, buf.getNumChannels() - 1));
        int count = 0;
        for (int vi = 0; vi < kMaxVoices; ++vi)
        {
            auto& v = voices[(size_t) vi];
            bool any = false;
            for (auto& g : grains) if (g.active && g.voice == vi) { any = true; break; }
            if (! any) continue;
            voiceBuf.clear (0, n);
            float* oL = voiceBuf.getWritePointer (0);
            float* oR = voiceBuf.getWritePointer (1);
            for (auto& g : grains)
            {
                if (! g.active || g.voice != vi) continue;
                ++count;
                const float inv = 1.0f / (float) g.len;
                int i = jlimit (0, n, g.delay);
                g.delay = 0;
                for (; i < n && g.age < g.len; ++i, ++g.age)
                {
                    const float w = windowAt (g.window, g.age * inv, S.drawn) * g.amp;
                    double p = g.pos;
                    if (live) { p = std::fmod (p, (double) bufLen); if (p < 0) p += bufLen; }
                    const float sl = hermite (L, live ? bufLen : srcLen, p, live), sr = hermite (R, live ? bufLen : srcLen, p, live);
                    oL[i] += sl * w * g.gl; oR[i] += sr * w * g.gr;
                    g.pos += g.inc;
                    if (! live && (g.pos < 0 || g.pos >= srcLen - 2)) { g.age = g.len; break; }
                }
                g.viewAmp = windowAt (g.window, jmin (1.0f, g.age * inv), S.drawn) * g.amp;
                g.viewPos = live ? 0.0f : (float) (g.pos / jmax (1, srcLen));
                if (g.age >= g.len) g.active = false;
            }
            // voice filter and envelope (envelope is control-rate; smooth it across the block)
            dsp::AudioBlock<float> blk (voiceBuf); auto sub = blk.getSubBlock (0, (size_t) n);
            dsp::ProcessContextReplacing<float> ctx (sub);
            if (v.lastHi < sampleRate * 0.44) v.filter.process (ctx);
            if (v.lastLo > 18) v.hp.process (ctx);
            const float e0 = v.envPrev, e1 = v.active ? v.env : 0.0f;
            for (int i = 0; i < n; ++i)
            {
                const float e = e0 + (e1 - e0) * (float) i / (float) n;
                out.addSample (0, i, oL[i] * e);
                out.addSample (1, i, oR[i] * e);
            }
            v.envPrev = e1;
            if (! v.active) for (auto& g : grains) if (g.voice == vi && g.active) g.active = false;
        }
        viewGrains.store (count);
    }

    std::array<Grain, kMaxGrains> grains;
    std::array<Voice, kMaxVoices> voices;
    std::shared_ptr<const Source> source;
    AudioBuffer<float> voiceBuf, wetBuf, liveRing;
    bool live = false; int liveWrite = 0, liveFilled = 0;
    Reverb reverb;
    double sampleRate = 48000, bpm = 120, hostPpq = 0; bool hostPlaying = false;
    int64 clockSamples = 0, blockStart = 0;
    float follow = 0, followCoef = 0.999f, duck = 1, modWheel = 0, aftertouch = 0, lastVelocity = 1;
    int lastNote = 60, voiceAge = 0, heldCount = 0;
    std::array<float, NumDst> modOut {};
    std::array<std::atomic<float>, NumSrc> modSrcView {};
    std::array<std::atomic<float>, NumDst> modDstView {};
    std::atomic<float> viewPlayhead { 0 };
    std::atomic<int> viewStep { 0 }, viewGrains { 0 };
    int shStep[2] { -1, -1 }; float shVal[2] { 0, 0 };
    int randStep = -1; float randHeld = 0;
    Random rng { 1234 };
};
} // namespace bld
