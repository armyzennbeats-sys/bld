// Cutting the region into cells: evenly, on hits (transients), or on the beat (tempo found from the audio).
#pragma once
#include "Engine.h"

namespace bld
{
// onset strength, 100 frames a second (energy rise in four bands, summed)
inline std::vector<float> onsetCurve (const Source& s, double a, double b, double& frameSec)
{
    const int hop = jmax (1, (int) (s.sampleRate / 100.0));
    frameSec = hop / s.sampleRate;
    const int i0 = (int) (a * s.audio.getNumSamples()), i1 = (int) (b * s.audio.getNumSamples());
    const int frames = jmax (0, (i1 - i0) / hop);
    std::vector<float> out ((size_t) frames, 0.0f);
    // four one-pole band splits, energy per frame
    float lp1 = 0, lp2 = 0, lp3 = 0; std::array<float, 4> prev {};
    const float c1 = 1 - std::exp (-6.2832f * 150.0f / (float) s.sampleRate), c2 = 1 - std::exp (-6.2832f * 800.0f / (float) s.sampleRate), c3 = 1 - std::exp (-6.2832f * 4000.0f / (float) s.sampleRate);
    for (int f = 0; f < frames; ++f)
    {
        std::array<float, 4> e {};
        for (int k = 0; k < hop; ++k)
        {
            const int i = i0 + f * hop + k;
            const float x = 0.5f * (s.audio.getSample (0, i) + s.audio.getSample (1, i));
            lp1 += c1 * (x - lp1); lp2 += c2 * (x - lp2); lp3 += c3 * (x - lp3);
            const float b0 = lp1, b1 = lp2 - lp1, b2 = lp3 - lp2, b3 = x - lp3;
            e[0] += b0 * b0; e[1] += b1 * b1; e[2] += b2 * b2; e[3] += b3 * b3;
        }
        float flux = 0;
        for (int k = 0; k < 4; ++k) { const float l = std::log (1e-6f + e[(size_t) k]); flux += jmax (0.0f, l - prev[(size_t) k]); prev[(size_t) k] = l; }
        out[(size_t) f] = flux;
    }
    return out;
}

// positions (0..1 of the region) of up to `count` hits, strongest first then sorted in time
inline std::vector<float> sliceOnHits (const Source& s, float start, float end, int count)
{
    double fs; auto c = onsetCurve (s, start, end, fs);
    std::vector<std::pair<float, int>> peaks;
    const int win = 6;   // 60 ms: one hit per neighbourhood
    float mean = 0; for (float v : c) mean += v; mean /= jmax (1, (int) c.size());
    for (int i = 1; i + 1 < (int) c.size(); ++i)
    {
        bool isMax = c[(size_t) i] > mean * 1.5f;
        for (int k = -win; k <= win && isMax; ++k) if (k != 0 && i + k >= 0 && i + k < (int) c.size() && c[(size_t) (i + k)] > c[(size_t) i]) isMax = false;
        if (isMax) peaks.push_back ({ c[(size_t) i], i });
    }
    std::sort (peaks.begin(), peaks.end(), [] (auto& a, auto& b) { return a.first > b.first; });
    std::vector<float> pos;
    for (int i = 0; i < (int) peaks.size() && (int) pos.size() < count; ++i)
        pos.push_back (jmax (0.0f, (float) ((peaks[(size_t) i].second - 1) / (double) jmax (1, (int) c.size()))));   // one frame early: catch the attack
    std::sort (pos.begin(), pos.end());
    if (pos.empty()) pos.push_back (0);
    return pos;
}

// tempo by autocorrelation of the onset curve (70..180 BPM), and where the first beat falls
inline double estimateBpm (const Source& s, float start, float end, double& firstBeat)
{
    double fs; auto c = onsetCurve (s, start, end, fs);
    firstBeat = 0;
    if (c.size() < 200) return 0;
    double best = 0; int bestLag = 0;
    for (int lag = (int) (60.0 / 180 / fs); lag <= (int) (60.0 / 70 / fs); ++lag)
    {
        double acc = 0;
        for (size_t i = (size_t) lag; i < c.size(); ++i) acc += c[i] * c[i - (size_t) lag];
        // gentle preference for 90-130 BPM where most loops live
        const double bpm = 60.0 / (lag * fs);
        acc *= 1.0 - 0.15 * std::abs (std::log2 (bpm / 110.0));
        if (acc > best) { best = acc; bestLag = lag; }
    }
    if (bestLag == 0) return 0;
    // phase: the offset whose beat train lines up with the most onset energy
    double bestP = 0; int bestOff = 0;
    for (int off = 0; off < bestLag; ++off)
    {
        double acc = 0; for (size_t i = (size_t) off; i < c.size(); i += (size_t) bestLag) acc += c[i];
        if (acc > bestP) { bestP = acc; bestOff = off; }
    }
    firstBeat = bestOff * fs;
    return 60.0 / (bestLag * fs);
}

inline std::vector<float> sliceEven (int count) { std::vector<float> p; for (int i = 0; i < count; ++i) p.push_back ((float) i / count); return p; }

inline std::vector<float> sliceOnBeat (const Source& s, float start, float end, int count, double knownBpm, double& bpmOut)
{
    double first = 0;
    double bpm = knownBpm > 0 ? knownBpm : estimateBpm (s, start, end, first);
    bpmOut = bpm;
    if (bpm <= 0) return sliceEven (count);
    const double regionSec = (end - start) * s.length();
    const double step = 60.0 / bpm / 4.0;   // sixteenths
    std::vector<float> p;
    for (int i = 0; i < count; ++i)
    {
        const double t = first + i * step * jmax (1.0, std::floor (regionSec / step / count));
        if (t >= regionSec) break;
        p.push_back ((float) (t / regionSec));
    }
    if (p.empty()) return sliceEven (count);
    return p;
}
} // namespace bld
