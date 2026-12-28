#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets.h"
#include "Sounds.h"
#include "Slicer.h"

using namespace juce;
using namespace bld;

BldProcessor::BldProcessor()
    : AudioProcessor (isFx ? BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true).withOutput ("Output", AudioChannelSet::stereo(), true)
                           : BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "BLD", createLayout (isFx)),
      cache (apvts)
{
    link.fill (true);
    for (int i = 0; i < 64; ++i) drawn[i] = 0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * i / 63.0f);
    for (int i = 0; i < kMaxCells; ++i) cells[(size_t) i].pos = (float) (i % 16) / 16.0f;
    if (isFx) engine.enableLive (true, 48000);
    else applyFactory (0);
    startTimerHz (20);
}

BldProcessor::~BldProcessor() { stopTimer(); pool.removeAllJobs (true, 3000); }

File BldProcessor::userFolder (const String& sub)
{
    auto f = File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("BLD").getChildFile (sub);
    f.createDirectory();
    return f;
}

bool BldProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    if (out != AudioChannelSet::stereo() && out != AudioChannelSet::mono()) return false;
    if (isFx) return l.getMainInputChannelSet() == out || l.getMainInputChannelSet().isDisabled();
    return true;
}

void BldProcessor::prepareToPlay (double sr, int block)
{
    engine.prepare (sr, block);
    if (isFx) engine.enableLive (true, sr);
    dry.setSize (2, block);
    copyEditsToEngine();
}

void BldProcessor::editCells (std::function<void (std::array<Cell, kMaxCells>&)> fn)
{
    { const SpinLock::ScopedLockType l (editLock); fn (cells); }
    ++cellSerial;
}

void BldProcessor::setCable (int slot, int src, int dst)
{
    if (! isPositiveAndBelow (slot, kMaxCables)) return;
    const SpinLock::ScopedLockType l (editLock);
    cables[(size_t) slot].src = src; cables[(size_t) slot].dst = dst;
}

void BldProcessor::copyEditsToEngine()
{
    // the audio thread never waits: if the interface is mid-edit, keep last block's copy
    const SpinLock::ScopedTryLockType l (editLock);
    if (! l.isLocked()) return;
    engine.set.cells = cells;
    for (int k = 0; k < kMaxCables; ++k) { engine.set.cables[(size_t) k].src = cables[(size_t) k].src; engine.set.cables[(size_t) k].dst = cables[(size_t) k].dst; }
    std::memcpy (engine.set.drawn, drawn, sizeof (drawn));
}

void BldProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals nd;
    const int n = buffer.getNumSamples();
    if (n == 0) return;
    // transport
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            double bpm = 120; if (auto b = pos->getBpm()) bpm = *b;
            lastBpm.store (bpm);
            engine.setTransport (pos->getIsPlaying(), pos->getPpqPosition().orFallback (0.0), bpm);
        }
    cache.fill (engine.set);
    copyEditsToEngine();

    // live input (BLD FX): keep the last 10 s, keep a dry copy for the mix
    if (isFx)
    {
        if (dry.getNumSamples() < n) return;   // never allocate here
        for (int ch = 0; ch < 2; ++ch) dry.copyFrom (ch, 0, buffer, jmin (ch, buffer.getNumChannels() - 1), 0, n);
        engine.pushLive (dry, n, engine.set.freeze);
    }

    // MIDI
    int heldCount = 0;
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn()) { engine.noteOn (m.getNoteNumber(), m.getFloatVelocity()); held[(size_t) m.getNoteNumber()] = true; if (latchOn) { engine.noteOff (60); latchOn = false; } }
        else if (m.isNoteOff()) { engine.noteOff (m.getNoteNumber()); held[(size_t) m.getNoteNumber()] = false; }
        else if (m.isAllNotesOff() || m.isAllSoundOff()) { engine.allOff(); held.fill (false); }
        else if (m.isController() && m.getControllerNumber() == 1) engine.setModWheel (m.getControllerValue() / 127.0f);
        else if (m.isChannelPressure()) engine.setAftertouch (m.getChannelPressureValue() / 127.0f);
        else if (m.isAftertouch()) engine.setAftertouch (m.getAfterTouchValue() / 127.0f);
    }
    for (bool h : held) if (h) ++heldCount;
    // "play without MIDI": a held C3 whenever no key is down (always on in BLD FX by default)
    const bool latch = cache.latch->load() > 0.5f;
    if (latch && heldCount == 0 && ! latchOn) { engine.noteOn (60, 0.8f); latchOn = true; }
    if ((! latch || heldCount > 0) && latchOn) { engine.noteOff (60); latchOn = false; }
    midi.clear();

    engine.process (buffer, n, isFx ? &dry : nullptr);
    for (int ch = 2; ch < buffer.getNumChannels(); ++ch) buffer.clear (ch, 0, n);
    outLevel.store (jmax (buffer.getMagnitude (0, 0, n), outLevel.load() * 0.85f));
}

// ---------------------------------------------------------------- loading
void BldProcessor::loadLibrary (const String& id)
{
    auto s = std::make_shared<Source>();
    if (! makeLibrarySound (id, *s)) { setStatus ("No library sound called " + id); return; }
    sourceBpm = 0; for (auto& l : library()) if (id == l.id) sourceBpm = l.bpm;
    engine.setSource (s);
    std::atomic_store (&picture, std::shared_ptr<const Picture> ());
    sourceRef = "lib:" + id;
    ++sourceSerial;
}

void BldProcessor::loadFile (const File& f, bool keepRegion)
{
    if (! isAudioFile (f) && ! isVideoFile (f)) { setStatus ("BLD takes audio or video: " + f.getFileName() + " isn't either"); return; }
    loadProgress.store (0);
    setStatus ("Loading " + f.getFileName() + "...");
    pool.addJob ([this, f, keepRegion]
    {
        auto s = std::make_shared<Source>(); auto pic = std::make_shared<Picture>();
        String err; bool ok;
        if (isVideoFile (f)) ok = loadVideo (f, *s, *pic, err, [this] (float p) { loadProgress.store (p); });
        else ok = loadAudio (f, *s, err);
        MessageManager::callAsync ([this, ok, s, pic, err, f, keepRegion]
        {
            loadProgress.store (-1);
            if (! ok) { setStatus (err); return; }
            if (isFx) { setStatus ("BLD FX granulates what plays through it: load sounds in BLD (the instrument)"); return; }
            engine.setSource (s);
            std::atomic_store (&picture, pic->valid() ? std::shared_ptr<const Picture> (pic) : std::shared_ptr<const Picture> ());
            sourceRef = f.getFullPathName();
            sourceBpm = 0;
            // a new file starts with the whole of it as the region (a reopened session keeps its own)
            if (! keepRegion)
                for (auto id : { "start", "end" }) if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (String (id) == "end" ? 1.0f : 0.0f);
            ++sourceSerial;
            setStatus (err.isNotEmpty() ? err : (s->name + "  " + String (s->length(), 1) + " s" + (s->hasVideo() ? "  · picture wired: luma, hue, motion" : "")));
        });
    });
}

// ---------------------------------------------------------------- slicing
void BldProcessor::slice (int mode, int count)
{
    auto s = getSource();
    if (s == nullptr) return;
    const float a = pv (apvts, "start"), b = pv (apvts, "end");
    std::vector<float> pos;
    double bpm = 0;
    if (mode == SliceHits) pos = sliceOnHits (*s, jmin (a, b), jmax (a, b), count);
    else if (mode == SliceBeat) pos = sliceOnBeat (*s, jmin (a, b), jmax (a, b), count, sourceBpm, bpm);
    else pos = sliceEven (count);
    // the main position knob goes to 0 so each cell sits exactly on its slice
    if (auto* p = apvts.getParameter ("position")) p->setValueNotifyingHost (0.0f);
    editCells ([&] (auto& c)
    {
        for (int i = 0; i < kMaxCells; ++i) c[(size_t) i].pos = pos[(size_t) (i % (int) pos.size())];
    });
    if (mode == SliceHits) setStatus ("Cut on " + String ((int) pos.size()) + " hits");
    else if (mode == SliceBeat) setStatus (bpm > 0 ? "Cut on the beat at " + String (bpm, 1) + " BPM" : "No clear beat: cut evenly");
    else setStatus ("Cut into " + String (count) + " even cells");
}

// ---------------------------------------------------------------- loop maker
void BldProcessor::renderLoop (int bars, std::function<void (File, String)> done)
{
    auto s = getSource();
    if (s == nullptr || rendering.exchange (true)) { if (done) done ({}, "Nothing to render"); return; }
    Settings set;
    cache.fill (set);
    { const SpinLock::ScopedLockType l (editLock); set.cells = cells; for (int k = 0; k < kMaxCables; ++k) { set.cables[(size_t) k].src = cables[(size_t) k].src; set.cables[(size_t) k].dst = cables[(size_t) k].dst; } std::memcpy (set.drawn, drawn, sizeof (drawn)); }
    const double bpm = lastBpm.load();
    const String name = presetName;
    pool.addJob ([this, s, set, bpm, bars, name, done]
    {
        Engine e; const double sr = 48000; e.prepare (sr, 512); e.setSource (s); e.set = set;
        const double loopSec = bars * 4 * 60.0 / bpm;
        const int L = (int) std::round (loopSec * sr);
        AudioBuffer<float> all (2, L * 2), tmp (2, 512);
        // keys mode: play the cells in order, one per step, so the loop shows every chop
        const bool keys = set.mode == ModeKeys;
        const double stepSec = noteBeats (set.stepNote) * 60.0 / bpm;
        int keyIdx = -1;
        if (! keys) e.noteOn (60, 0.85f);
        double ppq = 0;
        for (int p = 0; p < L * 2; p += 512)
        {
            const int m = jmin (512, L * 2 - p);
            if (keys)
            {
                const int k = (int) ((p % L) / sr / stepSec) % jmax (1, set.steps);
                if (k != keyIdx) { if (keyIdx >= 0) e.noteOff (60 + keyIdx); keyIdx = k; if (set.cells[(size_t) k].on) e.noteOn (60 + k, 0.85f); }
            }
            e.setTransport (true, ppq, bpm);
            e.process (tmp, m);
            for (int ch = 0; ch < 2; ++ch) all.copyFrom (ch, p, tmp, ch, 0, m);
            ppq += m / sr * bpm / 60.0;
        }
        // keep the second pass: it already carries the tails of the first, so it loops without a gap
        AudioBuffer<float> loop (2, L);
        for (int ch = 0; ch < 2; ++ch) loop.copyFrom (ch, 0, all, ch, L, L);
        const auto file = userFolder ("Loops").getNonexistentChildFile (File::createLegalFileName (name + " " + String (roundToInt (bpm)) + "bpm " + String (bars) + (bars == 1 ? " bar" : " bars")), ".wav");
        bool ok = false;
        {
            WavAudioFormat wf;
            std::unique_ptr<OutputStream> os = std::make_unique<FileOutputStream> (file);
            if (auto w = wf.createWriterFor (os, AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (24)))
                ok = w->writeFromAudioSampleBuffer (loop, 0, L);
        }
        MessageManager::callAsync ([this, ok, file, done]
        {
            rendering.store (false);
            if (ok) lastLoop = file;
            if (done) done (ok ? file : File(), ok ? String() : String ("Couldn't write the loop"));
        });
    });
}

// ---------------------------------------------------------------- presets
int BldProcessor::getNumPrograms() { return (int) factoryPresets().size(); }
const String BldProcessor::getProgramName (int i) { return isPositiveAndBelow (i, getNumPrograms()) ? String (factoryPresets()[(size_t) i].name) : String ("init"); }
void BldProcessor::setCurrentProgram (int i) { if (isPositiveAndBelow (i, getNumPrograms())) applyFactory (i); }

void BldProcessor::applyFactory (int index)
{
    const auto& fp = factoryPresets()[(size_t) index];
    currentPreset = index; presetName = fp.name;
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
        {
            if (rp->getParameterID() == "mix" || rp->getParameterID() == "latch") continue;
            rp->setValueNotifyingHost (rp->getDefaultValue());
        }
    for (auto& kv : fp.values)
        if (auto* rp = apvts.getParameter (kv.first)) rp->setValueNotifyingHost (rp->convertTo0to1 (kv.second));
    // cells: pattern, pitches, positions
    const String pat (fp.pattern);
    editCells ([&] (auto& c)
    {
        for (int i = 0; i < kMaxCells; ++i)
        {
            Cell x; x.pos = (float) (i % 16) / 16.0f;
            if (pat.isNotEmpty())
            {
                const auto ch = pat[i % pat.length()];
                x.on = ch != '.';
                x.ratchet = (ch >= '2' && ch <= '4') ? (int) (ch - '0') : 1;
                x.prob = ch == '?' ? 0.5f : 1.0f;
                x.reverse = ch == 'r';
            }
            if (! fp.pitches.empty()) x.pitch = fp.pitches[(size_t) i % fp.pitches.size()];
            c[(size_t) i] = x;
        }
    });
    {
        const SpinLock::ScopedLockType l (editLock);
        for (auto& c : cables) c = {};
        for (size_t k = 0; k < fp.cables.size() && k < (size_t) kMaxCables; ++k) { cables[k].src = fp.cables[k][0]; cables[k].dst = fp.cables[k][1]; }
    }
    link.fill (true);
    if (! isFx)
    {
        // keep the user's own sample when they browse looks; load the preset's sound only over a library sound
        if (sourceRef.isEmpty() || sourceRef.startsWith ("lib:")) loadLibrary (fp.sound);
        const String sl (fp.slice);
        if (sl == "hits") slice (SliceHits, 16); else if (sl == "beat") slice (SliceBeat, 16);
        for (auto& kv : fp.values) if (String (kv.first) == "position") if (auto* rp = apvts.getParameter ("position")) rp->setValueNotifyingHost (rp->convertTo0to1 (kv.second));
    }
    ++presetSerial;
}

ValueTree BldProcessor::editsToTree() const
{
    ValueTree t ("BLD_EDITS");
    const SpinLock::ScopedLockType l (const_cast<SpinLock&> (editLock));
    for (int i = 0; i < kMaxCells; ++i)
    {
        const auto& c = cells[(size_t) i];
        ValueTree e ("CELL");
        e.setProperty ("on", c.on, nullptr); e.setProperty ("prob", c.prob, nullptr); e.setProperty ("rat", c.ratchet, nullptr);
        e.setProperty ("pos", c.pos, nullptr); e.setProperty ("size", c.sizeOct, nullptr); e.setProperty ("pitch", c.pitch, nullptr);
        e.setProperty ("chaos", c.chaos, nullptr); e.setProperty ("space", c.space, nullptr); e.setProperty ("gain", c.gainDb, nullptr);
        e.setProperty ("tone", c.tone, nullptr); e.setProperty ("rev", c.reverse, nullptr);
        t.addChild (e, -1, nullptr);
    }
    for (int k = 0; k < kMaxCables; ++k)
    {
        ValueTree e ("CABLE"); e.setProperty ("src", cables[(size_t) k].src, nullptr); e.setProperty ("dst", cables[(size_t) k].dst, nullptr);
        t.addChild (e, -1, nullptr);
    }
    String d; for (int i = 0; i < 64; ++i) d << String (drawn[i], 4) << (i < 63 ? "," : "");
    t.setProperty ("drawn", d, nullptr);
    String lk; for (bool b : link) lk << (b ? "1" : "0");
    t.setProperty ("link", lk, nullptr);
    return t;
}

void BldProcessor::editsFromTree (const ValueTree& t)
{
    const SpinLock::ScopedLockType l (editLock);
    int ci = 0, ki = 0;
    for (int i = 0; i < t.getNumChildren(); ++i)
    {
        auto e = t.getChild (i);
        if (e.hasType ("CELL") && ci < kMaxCells)
        {
            auto& c = cells[(size_t) ci++];
            c.on = e.getProperty ("on", true); c.prob = e.getProperty ("prob", 1.0f); c.ratchet = e.getProperty ("rat", 1);
            c.pos = e.getProperty ("pos", 0.0f); c.sizeOct = e.getProperty ("size", 0.0f); c.pitch = e.getProperty ("pitch", 0.0f);
            c.chaos = e.getProperty ("chaos", 0.0f); c.space = e.getProperty ("space", 0.0f); c.gainDb = e.getProperty ("gain", 0.0f);
            c.tone = e.getProperty ("tone", 0.0f); c.reverse = e.getProperty ("rev", false);
        }
        else if (e.hasType ("CABLE") && ki < kMaxCables)
        { cables[(size_t) ki].src = e.getProperty ("src", -1); cables[(size_t) ki].dst = e.getProperty ("dst", -1); ++ki; }
    }
    auto d = StringArray::fromTokens (t.getProperty ("drawn").toString(), ",", "");
    if (d.size() == 64) for (int i = 0; i < 64; ++i) drawn[i] = jlimit (0.0f, 1.0f, d[i].getFloatValue());
    const String lk = t.getProperty ("link").toString();
    for (int i = 0; i < NumLinks && i < lk.length(); ++i) link[(size_t) i] = lk[i] == '1';
}

void BldProcessor::saveUserPreset (const String& name)
{
    auto st = apvts.copyState();
    st.addChild (editsToTree(), -1, nullptr);
    st.setProperty ("presetName", name, nullptr);
    st.setProperty ("source", sourceRef, nullptr);
    if (auto xml = st.createXml()) xml->writeTo (userFolder ("Presets").getChildFile (File::createLegalFileName (name) + ".bld"));
    presetName = name; ++presetSerial;
}

bool BldProcessor::loadUserPreset (const File& f)
{
    auto xml = XmlDocument::parse (f);
    if (xml == nullptr) return false;
    MemoryBlock mb; copyXmlToBinary (*xml, mb);
    setStateInformation (mb.getData(), (int) mb.getSize());
    presetName = f.getFileNameWithoutExtension(); ++presetSerial;
    return true;
}

// ---------------------------------------------------------------- state
void BldProcessor::getStateInformation (MemoryBlock& dest)
{
    auto st = apvts.copyState();
    st.removeChild (st.getChildWithName ("BLD_EDITS"), nullptr);
    st.addChild (editsToTree(), -1, nullptr);
    st.setProperty ("source", sourceRef, nullptr);
    st.setProperty ("presetName", presetName, nullptr);
    if (auto xml = st.createXml()) copyXmlToBinary (*xml, dest);
}

void BldProcessor::setStateInformation (const void* data, int size)
{
    if (data == nullptr || size <= 0) return;
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    auto st = ValueTree::fromXml (*xml);
    auto edits = st.getChildWithName ("BLD_EDITS");
    const String src = st.getProperty ("source").toString();
    presetName = st.getProperty ("presetName", "init").toString();
    st.removeChild (edits, nullptr);
    apvts.replaceState (st);
    // replaceState skips values that round to the current one: push every value so hosts read back exactly
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
            if (auto* raw = apvts.getRawParameterValue (rp->getParameterID()))
            { const float v = rp->convertTo0to1 (raw->load()); if (std::abs (rp->getValue() - v) > 1.0e-6f) rp->setValueNotifyingHost (v); }
    if (edits.isValid()) editsFromTree (edits);
    ++cellSerial;
    if (! isFx && src.isNotEmpty())
    {
        if (src.startsWith ("lib:")) loadLibrary (src.fromFirstOccurrenceOf ("lib:", false, false));
        else if (File (src).existsAsFile()) loadFile (File (src), true);
        else setStatus ("Can't find " + File (src).getFileName() + ": drop it on BLD again");
    }
    ++presetSerial;
}

void BldProcessor::timerCallback() {}

AudioProcessorEditor* BldProcessor::createEditor() { return new BldEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BldProcessor(); }
