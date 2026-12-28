// BLD's library: original source sounds, synthesised on first use (no recordings, nothing borrowed).
// Each is made to be cut into grains: long sustained material, movement, a few loops in time.
#pragma once
#include "Engine.h"

namespace bld
{
struct LibrarySound { const char* id; const char* name; const char* kind; double seconds; float bpm; };

inline const std::vector<LibrarySound>& library()
{
    static const std::vector<LibrarySound> l {
        { "glass_choir", "glass choir", "voice", 8.0, 0 },
        { "rain_glass", "rain on glass", "texture", 8.0, 0 },
        { "dusty_keys", "dusty keys", "keys", 8.0, 90 },
        { "tape_strings", "tape strings", "pad", 8.0, 0 },
        { "bell_garden", "bell garden", "bells", 8.0, 0 },
        { "pluck_loop", "pluck loop", "loop", 8.0, 120 },
        { "break_120", "pcb break", "drums", 8.0, 120 },
        { "breath", "breath", "voice", 6.0, 0 },
        { "ooh_line", "ooh line", "voice", 8.0, 90 },
        { "metal_scrape", "metal scrape", "texture", 6.0, 0 },
        { "sub_hum", "sub hum", "bass", 6.0, 0 },
        { "chip_arp", "chip arp", "loop", 8.0, 128 },
    };
    return l;
}

namespace synth
{
    struct Rng { uint32 s; float next() { s = s * 1664525u + 1013904223u; return (float) ((s >> 8) & 0xffffff) / 8388608.0f - 1.0f; } };
    inline float mtof (float m) { return 440.0f * std::pow (2.0f, (m - 69.0f) / 12.0f); }
    struct Biquad { float b0=1,b1=0,b2=0,a1=0,a2=0,x1=0,x2=0,y1=0,y2=0;
        void bandpass (float f, float q, float sr) { const float w = 6.2831853f * f / sr, al = std::sin (w) / (2 * q), a0 = 1 + al; b0 = al / a0; b1 = 0; b2 = -al / a0; a1 = -2 * std::cos (w) / a0; a2 = (1 - al) / a0; }
        void lowpass (float f, float q, float sr) { const float w = 6.2831853f * f / sr, al = std::sin (w) / (2 * q), c = std::cos (w), a0 = 1 + al; b0 = (1 - c) * 0.5f / a0; b1 = (1 - c) / a0; b2 = b0; a1 = -2 * c / a0; a2 = (1 - al) / a0; }
        float run (float x) { const float y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2; x2 = x1; x1 = x; y2 = y1; y1 = y; return y; } };

    // vowel formants (F1, F2, F3) for a, e, i, o, u
    inline void vowel (int v, float& f1, float& f2, float& f3)
    {
        static const float F[5][3] { { 800, 1150, 2900 }, { 400, 1600, 2700 }, { 350, 2000, 2800 }, { 450, 800, 2830 }, { 325, 700, 2530 } };
        f1 = F[v][0]; f2 = F[v][1]; f3 = F[v][2];
    }
}

// fills `s` with the sound `id` at 44.1 kHz stereo
inline bool makeLibrarySound (const String& id, Source& s)
{
    using namespace synth;
    const LibrarySound* info = nullptr;
    for (auto& l : library()) if (id == l.id) info = &l;
    if (info == nullptr) return false;
    const float sr = 44100.0f;
    const int n = (int) (info->seconds * sr);
    s.sampleRate = sr; s.name = info->name; s.file = File(); s.luma.clear(); s.hue.clear(); s.motion.clear(); s.videoFps = 0;
    s.audio.setSize (2, n); s.audio.clear();
    float* L = s.audio.getWritePointer (0); float* R = s.audio.getWritePointer (1);
    Rng rng { 0x5eed1234u ^ (uint32) String (id).hashCode() };
    const float tw = 6.2831853f;
    auto fadeEnds = [&] (float sec) { const int f = (int) (sec * sr); for (int i = 0; i < f && i < n; ++i) { const float g = (float) i / f; L[i] *= g; R[i] *= g; L[n - 1 - i] *= g; R[n - 1 - i] *= g; } };
    auto normalise = [&] (float peak) { float m = 1e-6f; for (int i = 0; i < n; ++i) m = jmax (m, std::abs (L[i]), std::abs (R[i])); const float g = peak / m; for (int i = 0; i < n; ++i) { L[i] *= g; R[i] *= g; } };
    const String sid (id);

    if (sid == "glass_choir" || sid == "breath" || sid == "ooh_line")
    {
        // a small choir: pulse-ish voices through vowel formants, slow vowel morphs, vibrato, breath
        const bool breath = sid == "breath", line = sid == "ooh_line";
        const float chord[] { 57, 60, 64, 67, 71 };    // A minor 9
        const float melody[] { 64, 67, 69, 67, 64, 62, 60, 62 };
        const int voices = breath ? 1 : (line ? 2 : 5);
        for (int v = 0; v < voices; ++v)
        {
            Biquad f1, f2, f3; float ph = 0, vibPh = rng.next() * 3.0f, pan = voices > 1 ? -0.7f + 1.4f * v / (voices - 1) : 0.0f;
            const float gl = std::sqrt (0.5f * (1 - pan)), gr = std::sqrt (0.5f * (1 + pan));
            for (int i = 0; i < n; ++i)
            {
                const float t = i / sr;
                float note = line ? melody[(int) (t / 1.0f) % 8] - (v == 1 ? 12.0f : 0.0f) : chord[v];
                const float vib = std::sin (vibPh += tw * 5.2f / sr) * 0.12f * jmin (1.0f, t * 0.6f);
                const float f = mtof (note + vib + 0.04f * (v - 2));
                ph += f / sr; if (ph >= 1) ph -= 1;
                // glottal-ish source: a soft pulse plus a little noise
                const float src = (breath ? 0.15f : 1.0f) * (ph < 0.35f ? std::sin (ph / 0.35f * 3.14159f) : 0.0f) + rng.next() * (breath ? 0.6f : 0.05f);
                // vowels move a -> o -> u -> e across the sound (per voice offset)
                const float vp = std::fmod (t * (line ? 1.0f : 0.25f) + v * 0.4f, 4.0f);
                const int va = (int) vp, vb = (va + 1) % 4; const float k = vp - va;
                static const int order[] { 0, 3, 4, 1 };
                float a1, a2, a3, b1, b2, b3; vowel (order[va], a1, a2, a3); vowel (order[vb], b1, b2, b3);
                if (i % 32 == 0) { f1.bandpass (a1 + (b1 - a1) * k, 6, sr); f2.bandpass (a2 + (b2 - a2) * k, 8, sr); f3.bandpass (a3 + (b3 - a3) * k, 10, sr); }
                const float y = f1.run (src) * 1.0f + f2.run (src) * 0.6f + f3.run (src) * 0.25f;
                const float amp = line ? jmin (1.0f, std::fmod (t, 1.0f) * 12.0f) * (0.6f + 0.4f * std::cos (std::fmod (t, 1.0f) * 3.14159f)) : 1.0f;
                L[i] += y * gl * amp; R[i] += y * gr * amp;
            }
        }
        fadeEnds (0.3f); normalise (0.8f);
    }
    else if (sid == "rain_glass")
    {
        // drops: short resonant pings at random pitches over soft filtered noise
        Biquad wash; wash.lowpass (900, 0.7f, sr);
        for (int i = 0; i < n; ++i) { const float w = wash.run (rng.next()) * 0.25f; L[i] += w; R[i] += w * 0.9f; }
        for (int d = 0; d < 420; ++d)
        {
            const int at = (int) ((rng.next() * 0.5f + 0.5f) * (n - 4000));
            const float f = 1800.0f + (rng.next() * 0.5f + 0.5f) * 4200.0f, pan = rng.next(), a = 0.15f + 0.35f * (rng.next() * 0.5f + 0.5f);
            const float decay = 0.012f + 0.02f * (rng.next() * 0.5f + 0.5f);
            for (int k = 0; k < (int) (decay * 6 * sr) && at + k < n; ++k)
            {
                const float t = k / sr, y = std::sin (tw * f * t * (1.0f + 0.3f * std::exp (-t * 120))) * std::exp (-t / decay) * a;
                L[at + k] += y * (1 - pan) * 0.7f; R[at + k] += y * (1 + pan) * 0.7f;
            }
        }
        fadeEnds (0.2f); normalise (0.75f);
    }
    else if (sid == "dusty_keys")
    {
        // FM electric piano, a four-chord loop at 90 BPM, with tape wobble and hiss
        const float bar = 4 * 60.0f / 90.0f;
        const float chords[4][4] { { 50, 57, 60, 65 }, { 46, 53, 57, 62 }, { 48, 55, 58, 64 }, { 45, 52, 55, 60 } };
        for (int c = 0; c < 4; ++c)
            for (int v = 0; v < 4; ++v)
                for (int hit = 0; hit < 2; ++hit)
                {
                    const int at = (int) ((c * bar / 2 + hit * bar / 4) * sr * 1.0f);
                    const float f = mtof (chords[c][v]);
                    for (int k = 0; k < (int) (1.6f * sr) && at + k < n; ++k)
                    {
                        const float t = k / sr, env = std::exp (-t * 2.2f), mi = 1.6f * std::exp (-t * 5.0f);
                        const float y = std::sin (tw * f * t + mi * std::sin (tw * f * 14.0f * t * 0.5f)) * env * 0.25f;
                        L[at + k] += y * (v % 2 ? 0.8f : 1.0f); R[at + k] += y * (v % 2 ? 1.0f : 0.8f);
                    }
                }
        // second pass of the same four chords to fill 8 s
        const int half = (int) (2 * bar * sr);
        for (int i = half; i < n; ++i) { L[i] += L[i - half] * 0.9f; R[i] += R[i - half] * 0.9f; }
        for (int i = 0; i < n; ++i) { const float h = rng.next() * 0.01f; L[i] += h; R[i] += h; }
        fadeEnds (0.05f); normalise (0.8f);
    }
    else if (sid == "tape_strings")
    {
        // seven detuned saws per note, a slow chord change, gentle low-pass that breathes
        const float chords[2][4] { { 45, 52, 57, 60 }, { 41, 48, 53, 57 } };
        Biquad lpL, lpR;
        std::vector<float> phase (64, 0.0f);
        for (int i = 0; i < n; ++i)
        {
            const float t = i / sr; const int c = t < info->seconds * 0.5 ? 0 : 1;
            const float wow = 1.0f + 0.003f * std::sin (tw * 0.6f * t);
            float yl = 0, yr = 0;
            for (int v = 0; v < 4; ++v)
                for (int d = 0; d < 7; ++d)
                {
                    float& p = phase[(size_t) (v * 7 + d)];
                    p += mtof (chords[c][v] + (d - 3) * 0.08f) * wow / sr; if (p >= 1) p -= 1;
                    const float saw = 2 * p - 1;
                    (d % 2 ? yl : yr) += saw;
                }
            if (i % 64 == 0) { const float fc = 1200 + 900 * std::sin (tw * 0.15f * t); lpL.lowpass (fc, 0.9f, sr); lpR.lowpass (fc * 1.05f, 0.9f, sr); }
            L[i] = lpL.run (yl) * 0.05f; R[i] = lpR.run (yr) * 0.05f;
        }
        fadeEnds (0.6f); normalise (0.8f);
    }
    else if (sid == "bell_garden" || sid == "metal_scrape")
    {
        // inharmonic partials; bells ring out, the scrape is the same partials driven by rubbing noise
        const bool scrape = sid == "metal_scrape";
        const float ratios[] { 1.0f, 2.76f, 5.40f, 8.93f, 13.34f, 18.64f };
        const float notes[] { 72, 79, 76, 84, 74, 81, 77, 86 };
        if (! scrape)
            for (int b = 0; b < 16; ++b)
            {
                const int at = (int) (b * 0.5f * sr); const float base = mtof (notes[b % 8] - 12), pan = rng.next() * 0.8f;
                for (int k = 0; k < (int) (3.5f * sr) && at + k < n; ++k)
                {
                    const float t = k / sr; float y = 0;
                    for (int p = 0; p < 6; ++p) y += std::sin (tw * base * ratios[p] * t) * std::exp (-t * (0.8f + p * 1.1f)) / (1 + p);
                    L[at + k] += y * (1 - pan) * 0.2f; R[at + k] += y * (1 + pan) * 0.2f;
                }
            }
        else
        {
            Biquad bp[6];
            for (int p = 0; p < 6; ++p) bp[p].bandpass (mtof (50) * ratios[p] * 3.0f, 40, sr);
            for (int i = 0; i < n; ++i)
            {
                const float t = i / sr, rub = (0.5f + 0.5f * std::sin (tw * 1.3f * t)) * (0.6f + 0.4f * std::sin (tw * 7.0f * t));
                const float x = rng.next() * rub; float y = 0;
                for (int p = 0; p < 6; ++p) y += bp[p].run (x) / (1 + p * 0.5f);
                L[i] = y; R[i] = y * (0.8f + 0.2f * std::sin (tw * 0.4f * t));
            }
        }
        fadeEnds (0.1f); normalise (0.8f);
    }
    else if (sid == "pluck_loop" || sid == "chip_arp")
    {
        // pluck: Karplus-Strong arpeggio at 120 BPM; chip: square-wave arpeggio at 128 BPM
        const bool chip = sid == "chip_arp";
        const float bpm = info->bpm, six = 60.0f / bpm / 4.0f;
        const float pat[] { 57, 64, 69, 72, 76, 72, 69, 64, 55, 62, 67, 71, 74, 71, 67, 62 };
        const int steps = (int) (info->seconds / six);
        for (int st = 0; st < steps; ++st)
        {
            const int at = (int) (st * six * sr);
            const float f = mtof (pat[st % 16] + ((st / 16) % 2 ? -2.0f : 0.0f));
            const float pan = (st % 2 ? 0.35f : -0.35f);
            if (chip)
            {
                float ph = 0;
                for (int k = 0; k < (int) (six * 0.9f * sr) && at + k < n; ++k)
                {
                    ph += f / sr; if (ph >= 1) ph -= 1;
                    const float y = (ph < 0.25f ? 1.0f : -1.0f) * std::exp (-k / sr * 9.0f) * 0.25f;
                    L[at + k] += y * (1 - pan); R[at + k] += y * (1 + pan);
                }
            }
            else
            {
                const int period = jmax (2, (int) (sr / f)); std::vector<float> dl ((size_t) period);
                for (auto& x : dl) x = rng.next();
                int w = 0; float prev = 0;
                for (int k = 0; k < (int) (1.2f * sr) && at + k < n; ++k)
                {
                    const float y = dl[(size_t) w]; const float avg = 0.5f * (y + prev) * 0.996f; prev = y; dl[(size_t) w] = avg; w = (w + 1) % period;
                    L[at + k] += y * (1 - pan) * 0.3f; R[at + k] += y * (1 + pan) * 0.3f;
                }
            }
        }
        fadeEnds (0.01f); normalise (0.8f);
    }
    else if (sid == "break_120")
    {
        // a two-bar break, played twice: kick, snare, hats, a little room
        const float six = 60.0f / 120.0f / 4.0f;
        const char* kick  = "x.....x...x.....x.....x..x.x....";
        const char* snare = "....x.......x.......x.......x..x";
        const char* hat   = "x.x.x.xxx.x.x.x.x.x.x.xxx.x.x.xx";
        for (int rep = 0; rep < 2; ++rep)
            for (int st = 0; st < 32; ++st)
            {
                const int at = (int) ((rep * 32 + st) * six * sr);
                if (kick[st] == 'x')
                    for (int k = 0; k < (int) (0.4f * sr) && at + k < n; ++k)
                    { const float t = k / sr; const float y = std::sin (tw * (45 + 90 * std::exp (-t * 30)) * t) * std::exp (-t * 7) * 0.9f; L[at + k] += y; R[at + k] += y; }
                if (snare[st] == 'x')
                    for (int k = 0; k < (int) (0.3f * sr) && at + k < n; ++k)
                    { const float t = k / sr; const float y = (std::sin (tw * 190 * t) * std::exp (-t * 25) * 0.4f + rng.next() * std::exp (-t * 14) * 0.5f); L[at + k] += y; R[at + k] += y * 0.95f; }
                if (hat[st] == 'x')
                {
                    Biquad hp; hp.bandpass (8000, 1.2f, sr); const float a = (st % 4 == 2) ? 0.35f : 0.2f;
                    for (int k = 0; k < (int) (0.06f * sr) && at + k < n; ++k)
                    { const float t = k / sr; const float y = hp.run (rng.next()) * std::exp (-t * 70) * a; L[at + k] += y * 0.8f; R[at + k] += y; }
                }
            }
        normalise (0.85f);
    }
    else if (sid == "sub_hum")
    {
        float ph = 0, ph2 = 0;
        for (int i = 0; i < n; ++i)
        {
            const float t = i / sr, f = mtof (33 + (t > 3 ? 3.0f : 0.0f));
            ph += f / sr; ph2 += f * 2.003f / sr;
            const float y = std::sin (tw * ph) * 0.8f + std::sin (tw * ph2) * 0.2f * (0.5f + 0.5f * std::sin (tw * 0.3f * t)) + std::tanh (std::sin (tw * ph) * 3.0f) * 0.15f;
            L[i] = y; R[i] = y;
        }
        fadeEnds (0.2f); normalise (0.8f);
    }
    s.makePeaks();
    return true;
}
} // namespace bld
