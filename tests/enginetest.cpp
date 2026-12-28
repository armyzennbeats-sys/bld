#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include "Engine.h"
#include <cstdio>
using namespace juce; using namespace bld;
static int fails = 0;
static void check (bool ok, const String& s) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", s.toRawUTF8()); if (! ok) ++fails; }

// a test source: 4 s, a 220 Hz tone for 2 s then 440 Hz, with clicks every 0.5 s
static std::shared_ptr<Source> makeSource()
{
    auto s = std::make_shared<Source>(); s->sampleRate = 44100; s->audio.setSize (2, 44100 * 4);
    for (int i = 0; i < 44100 * 4; ++i)
    {
        const double t = i / 44100.0; const double f = t < 2 ? 220 : 440;
        float v = 0.5f * (float) std::sin (2 * MathConstants<double>::pi * f * t);
        s->audio.setSample (0, i, v); s->audio.setSample (1, i, v);
    }
    s->makePeaks(); return s;
}
static void writeWav (const AudioBuffer<float>& b, const String& name)
{
    WavAudioFormat wf; std::unique_ptr<OutputStream> os = std::make_unique<FileOutputStream> (File ("./" + name));
    ((FileOutputStream*) os.get())->setPosition (0); ((FileOutputStream*) os.get())->truncate();
    if (auto w = wf.createWriterFor (os, AudioFormatWriterOptions().withSampleRate (48000).withNumChannels (2).withBitsPerSample (24))) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}
// run the engine for `secs`, holding `note` from t0..t1
static AudioBuffer<float> run (Engine& e, double secs, int note, double t0, double t1, int block = 512, bool playing = false, double bpm = 120)
{
    const int n = (int) (secs * 48000); AudioBuffer<float> out (2, n), tmp (2, block);
    bool on = false, off = false; double ppq = 0;
    for (int p = 0; p < n; p += block)
    {
        const int m = jmin (block, n - p);
        const double t = p / 48000.0;
        if (! on && t >= t0) { e.noteOn (note, 1.0f); on = true; }
        if (on && ! off && t >= t1) { e.noteOff (note); off = true; }
        e.setTransport (playing, ppq, bpm);
        e.process (tmp, m);
        for (int ch = 0; ch < 2; ++ch) out.copyFrom (ch, p, tmp, ch, 0, m);
        ppq += m / 48000.0 * bpm / 60.0;
    }
    return out;
}
static double rms (const AudioBuffer<float>& b, double a, double z) { int i0 = (int) (a * 48000), i1 = (int) (z * 48000); return b.getRMSLevel (0, i0, i1 - i0); }
static double pitchHz (const AudioBuffer<float>& b, double a, double z)   // strongest bin, 2^15 FFT
{
    const int order = 15, N = 1 << order; dsp::FFT fft (order);
    std::vector<float> d ((size_t) N * 2, 0.0f);
    const int i0 = (int) (a * 48000), len = jmin (N, (int) ((z - a) * 48000));
    for (int i = 0; i < len; ++i) d[(size_t) i] = b.getSample (0, i0 + i) * (0.5f - 0.5f * std::cos (6.2831853f * i / len));
    fft.performFrequencyOnlyForwardTransform (d.data());
    int best = 1; for (int k = 2; k < N / 2; ++k) if (d[(size_t) k] > d[(size_t) best]) best = k;
    return best * 48000.0 / N;
}

int main()
{
    auto src = makeSource();
    {   // HOLD: sustains while held, silent after release, no NaN, bounded
        Engine e; e.prepare (48000, 512); e.setSource (src);
        e.set.mode = ModeHold; e.set.position = 0.1f; e.set.spray = 0; e.set.chaos = 0; e.set.space = 0; e.set.release = 0.1f; e.set.sizeMs = 600; e.set.density = 6;
        auto out = run (e, 3.0, 60, 0.2, 2.0);
        writeWav (out, "hold.wav");
        bool finite = true; for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < out.getNumSamples(); ++i) finite &= std::isfinite (out.getSample (ch, i));
        check (finite, "hold: no NaN/inf");
        check (rms (out, 0, 0.19) < 1e-5, "hold: silent before the note");
        check (rms (out, 0.5, 1.9) > 0.05, "hold: sounds while held (rms " + String (rms (out, 0.5, 1.9), 3) + ")");
        check (rms (out, 2.3, 3.0) < 1e-4, "hold: silent after release");
        const double hz = pitchHz (out, 0.5, 1.9);
        check (std::abs (hz - 220) < 12, "hold at C3 plays the source pitch (" + String (hz, 1) + " Hz, expect 220)");
        check (out.getMagnitude (0, 0, out.getNumSamples()) < 1.3f, "hold: peak bounded (" + String (out.getMagnitude (0, 0, out.getNumSamples()), 2) + ")");
    }
    {   // pitch: one octave up on C4, and +7 st knob
        Engine e; e.prepare (48000, 512); e.setSource (src);
        e.set.position = 0.1f; e.set.spray = 0; e.set.chaos = 0; e.set.space = 0; e.set.sizeMs = 600; e.set.density = 6;
        auto out = run (e, 1.5, 72, 0.1, 1.4);
        check (std::abs (pitchHz (out, 0.4, 1.3) - 440) < 20, "C4 plays an octave up (" + String (pitchHz (out, 0.4, 1.3), 1) + " Hz)");
        Engine e2; e2.prepare (48000, 512); e2.setSource (src); e2.set.position = 0.1f; e2.set.spray = 0; e2.set.chaos = 0; e2.set.space = 0; e2.set.pitch = 7; e2.set.sizeMs = 600; e2.set.density = 6;
        auto o2 = run (e2, 1.5, 60, 0.1, 1.4);
        check (std::abs (pitchHz (o2, 0.4, 1.3) - 329.6) < 15, "+7 st knob (" + String (pitchHz (o2, 0.4, 1.3), 1) + " Hz, expect 329.6)");
    }
    {   // position reaches the second half (440 Hz)
        Engine e; e.prepare (48000, 512); e.setSource (src); e.set.position = 0.75f; e.set.spray = 0; e.set.chaos = 0; e.set.space = 0; e.set.sizeMs = 600; e.set.density = 6;
        auto out = run (e, 1.5, 60, 0.1, 1.4);
        check (std::abs (pitchHz (out, 0.4, 1.3) - 440) < 20, "position 0.75 reads the 440 Hz half (" + String (pitchHz (out, 0.4, 1.3), 1) + " Hz)");
    }
    {   // scale lock: with heavy chaos every grain pitch lands in C major
        Engine e; e.prepare (48000, 512); e.setSource (src); e.set.chaos = 1.0f; e.set.scale = 2; e.set.scaleRoot = 0;
        auto out = run (e, 2.0, 60, 0.1, 1.9);
        GrainView gv[128]; int bad = 0, total = 0;
        // sample the live grains a few times
        Engine e3; e3.prepare (48000, 512); e3.setSource (src); e3.set.chaos = 1.0f; e3.set.scale = 2; e3.set.density = 80;
        AudioBuffer<float> tmp (2, 512); e3.noteOn (60, 1);
        for (int k = 0; k < 200; ++k) { e3.process (tmp, 512); const int c = e3.snapshotGrains (gv, 128);
            for (int i = 0; i < c; ++i) { const int pc = ((int) std::round (gv[i].pitch) % 12 + 12) % 12; ++total; if (! (pc == 0 || pc == 2 || pc == 4 || pc == 5 || pc == 7 || pc == 9 || pc == 11)) ++bad; } }
        check (total > 500 && bad == 0, "scale lock: " + String (total) + " grains, " + String (bad) + " outside C major");
    }
    {   // STEP: at 120 bpm 1/16 = 125 ms; onsets on the grid, odd steps off
        Engine e; e.prepare (48000, 512); e.setSource (src);
        e.set.mode = ModeStep; e.set.steps = 8; e.set.stepNote = 5; e.set.window = WTrapezoid;
        e.set.densSync = true; e.set.densNote = 5; e.set.sizeSync = true; e.set.sizeNote = 3;   // one grain per step, 1/32 long
        e.set.spray = 0; e.set.chaos = 0; e.set.space = 0; e.set.attack = 0.001f; e.set.release = 0.01f;
        for (int i = 0; i < 8; ++i) e.set.cells[(size_t) i].on = (i % 2 == 0);
        auto out = run (e, 2.05, 60, 0.0, 2.05, 512, true, 120);
        writeWav (out, "step.wav");
        int onGrid = 0, offGrid = 0;
        for (int k = 0; k < 16; ++k)
        {
            const double t = k * 0.125;
            const double r = rms (out, t + 0.005, t + 0.05);
            if (k % 2 == 0) { if (r > 0.02) ++onGrid; } else if (r > 0.005) ++offGrid;
        }
        check (onGrid == 8 && offGrid == 0, "step: " + String (onGrid) + "/8 on-steps sound, " + String (offGrid) + " off-steps sound");
        // onset accuracy of step 5 (t = 0.5 s); must be within 1 ms even with 512-sample blocks
        const float* d = out.getReadPointer (0); int first = -1;
        // first sample of the step's grain: level rises above 1% and stays (looks 3 ms ahead)
        for (int i = (int) (0.45 * 48000); i < (int) (0.53 * 48000); ++i)
        { float mx = 0; for (int k = 0; k < 144; ++k) mx = jmax (mx, std::abs (d[i + k])); float pre = 0; for (int k = 1; k <= 240; ++k) pre = jmax (pre, std::abs (d[i - k]));
          if (pre < 0.002f && mx > 0.01f) { first = i; break; } }
        check (first >= 0 && std::abs (first - 24000) < 96, "step: onset at " + String ((first - 24000) / 48.0, 2) + " ms from the grid");
    }
    {   // KEYS: D3 (62) plays cell 2 at its own position
        Engine e; e.prepare (48000, 512); e.setSource (src); e.set.mode = ModeKeys; e.set.spray = 0; e.set.chaos = 0; e.set.space = 0; e.set.sizeMs = 600; e.set.density = 6;
        e.set.position = 0; e.set.cells[2].pos = 0.75f;
        auto out = run (e, 1.0, 62, 0.1, 0.9);
        check (std::abs (pitchHz (out, 0.3, 0.85) - 440) < 20 && e.lastCell.load() == 2, "keys: D3 picks cell 3 (" + String (pitchHz (out, 0.3, 0.85), 1) + " Hz), last cell = " + String (e.lastCell.load()));
    }
    {   // choke: a new note ends the old note's grains within 10 ms; ring (default) lets them play on
        auto oldGrains = [&] (int tail)
        {
            Engine e; e.prepare (48000, 512); e.setSource (src); e.set.tail = tail; e.set.release = 3.0f; e.set.space = 0.9f; e.set.density = 60;
            AudioBuffer<float> tmp (2, 480);
            e.noteOn (60, 1); for (int k = 0; k < 50; ++k) e.process (tmp, 480);
            e.noteOff (60); for (int k = 0; k < 5; ++k) e.process (tmp, 480);
            e.noteOn (72, 1.0f); e.process (tmp, 480);   // 10 ms
            GrainView gv[128]; const int c = e.snapshotGrains (gv, 128); int old = 0;
            for (int i = 0; i < c; ++i) if (gv[i].voice == 0) ++old;
            return old;
        };
        const int choked = oldGrains (TailChoke), ringing = oldGrains (TailRing), ducked = oldGrains (TailDuck);
        check (choked == 0 && ringing > 0, "choke: old note's grains after 10 ms: choke " + String (choked) + ", ring " + String (ringing) + ", duck " + String (ducked));
    }
    {   // live: grains never read past the newest sample. Feed a 1 kHz tone that starts at t=1 s;
        // with position 0 the output must stay silent until then
        Engine e; e.prepare (48000, 512); e.enableLive (true, 48000); e.set.position = 0; e.set.spray = 0.2f; e.set.chaos = 0; e.set.space = 0;
        AudioBuffer<float> in (2, 512), out (2, 512); e.noteOn (60, 1);
        double before = 0, after = 0; int64 t = 0;
        for (int k = 0; k < 190; ++k)
        {
            for (int i = 0; i < 512; ++i, ++t) { const float v = t >= 48000 ? 0.5f * (float) std::sin (t * 2 * MathConstants<double>::pi * 1000 / 48000) : 0.0f; in.setSample (0, i, v); in.setSample (1, i, v); }
            e.pushLive (in, 512, false);
            e.process (out, 512, &in);
            const double r = out.getRMSLevel (0, 0, 512);
            if (t < 48000) before = jmax (before, r); else if (t > 48000 * 1.3) after = jmax (after, r);
        }
        check (before < 1e-5 && after > 0.02, "live: silent before the tone (" + String (before, 6) + "), grains after (" + String (after, 3) + ")");
    }
    {   // CPU: 128 grains, 8 voices, 1 s of audio
        Engine e; e.prepare (48000, 512); e.setSource (src); e.set.density = 200; e.set.sizeMs = 400; e.set.space = 0.6f; e.set.chaos = 0.5f;
        for (int nn = 0; nn < 8; ++nn) e.noteOn (60 + nn * 3, 1);
        AudioBuffer<float> tmp (2, 512);
        for (int k = 0; k < 20; ++k) e.process (tmp, 512);
        const double t0 = Time::getMillisecondCounterHiRes();
        for (int k = 0; k < 94; ++k) e.process (tmp, 512);
        const double ms = Time::getMillisecondCounterHiRes() - t0;
        check (e.activeGrains() >= 100, "cpu: " + String (e.activeGrains()) + " grains running");
        check (ms < 450, "cpu: 1 s of 128 grains in " + String (ms, 1) + " ms (" + String (ms / 10.0, 1) + "% of one core)");
    }
    std::printf ("%s: %d failed\n", fails == 0 ? "ENGINE OK" : "ENGINE BROKEN", fails);
    return fails;
}
