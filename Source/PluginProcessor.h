#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "Engine.h"
#include "Params.h"
#include "Loader.h"

#ifndef BLD_FX
 #define BLD_FX 0
#endif

class BldProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    BldProcessor();
    ~BldProcessor() override;

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return BLD_FX ? "BLD FX" : "BLD"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 6.0; }
    int getNumPrograms() override;
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static constexpr bool isFx = BLD_FX != 0;
    juce::AudioProcessorValueTreeState apvts;
    bld::Engine engine;

    // ---- what the interface edits (the audio thread copies them each block)
    juce::SpinLock editLock;
    std::array<bld::Cell, bld::kMaxCells> cells {};
    std::array<bld::Cable, bld::kMaxCables> cables {};
    float drawn[64] {};
    // link: true = the knob moves every cell together; false = it edits the selected cell only
    enum Link { LPos, LSize, LPitch, LChaos, LSpace, LGain, LTone, NumLinks };
    std::array<bool, NumLinks> link {};
    std::atomic<int> selectedCell { 0 };
    void editCells (std::function<void (std::array<bld::Cell, bld::kMaxCells>&)> fn);
    void setCable (int slot, int src, int dst);

    // ---- the source
    std::shared_ptr<const bld::Source> getSource() const { return engine.getSource(); }
    std::shared_ptr<const bld::Picture> getPicture() const { return std::atomic_load (&picture); }
    void loadLibrary (const juce::String& id);
    void loadFile (const juce::File& f, bool keepRegion = false);
    juce::String sourceRef;            // "lib:<id>" or the file path
    std::atomic<float> loadProgress { -1 };
    double sourceBpm = 0;

    // ---- slicing
    enum SliceMode { SliceEven, SliceHits, SliceBeat };
    void slice (int mode, int count);

    // ---- loop maker: renders N bars of what BLD plays now (seamless: the tail wraps round)
    void renderLoop (int bars, std::function<void (juce::File, juce::String)> done);
    std::atomic<bool> rendering { false };
    juce::File lastLoop;

    // ---- presets
    void applyFactory (int index);
    void saveUserPreset (const juce::String& name);
    bool loadUserPreset (const juce::File& f);
    static juce::File userFolder (const juce::String& sub);
    juce::String presetName { "init" };
    std::atomic<int> presetSerial { 0 }, sourceSerial { 0 }, cellSerial { 0 };

    // ---- status line
    juce::String status; std::atomic<int> statusSerial { 0 };
    void setStatus (const juce::String& s) { status = s; ++statusSerial; }

    // ---- for the screen
    std::atomic<float> outLevel { 0 };
    double hostBpm() const { return lastBpm.load(); }

private:
    void timerCallback() override;
    void copyEditsToEngine();
    juce::ValueTree editsToTree() const;
    void editsFromTree (const juce::ValueTree&);

    bld::ParamCache cache;
    std::shared_ptr<const bld::Picture> picture;
    juce::ThreadPool pool { 2 };
    int currentPreset = 0;
    std::atomic<double> lastBpm { 120 };
    bool latchOn = false;
    juce::AudioBuffer<float> dry;
    std::array<bool, 128> held {};
};
