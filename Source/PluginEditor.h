#pragma once
#include "PluginProcessor.h"
#include "Look.h"

namespace bld::ui
{
#if JUCE_LINUX
// test hook: plays a held C3 through the engine in real time with no audio device (Linux screenshots only)
struct DemoThread : juce::Thread
{
    explicit DemoThread (BldProcessor& p) : juce::Thread ("bld demo"), proc (p) {}
    void run() override
    {
        const auto render = juce::SystemStats::getEnvironmentVariable ("BLD_RENDER", {});
        if (render.isNotEmpty()) { renderDemo (render); return; }
        proc.setPlayConfigDetails (0, 2, 48000.0, 512);
        proc.prepareToPlay (48000.0, 512);
        juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi; bool first = true;
        while (! threadShouldExit())
        {
            buf.clear(); midi.clear();
            if (first) { midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0); first = false; }
            proc.processBlock (buf, midi);
            wait (10);
        }
    }
    // BLD_RENDER="out.wav;3,17,30": each preset for 7 s (held C3, or a little line in keys mode), then 1.5 s of tail
    void renderDemo (const juce::String& spec)
    {
        const double sr = 48000; const int bs = 512;
        proc.setPlayConfigDetails (0, 2, sr, bs);
        proc.prepareToPlay (sr, bs);
        juce::AudioBuffer<float> all (2, 0), buf (2, bs); juce::MidiBuffer midi;
        juce::StringArray ids; ids.addTokens (spec.fromFirstOccurrenceOf (";", false, false), ",", {});
        const int segBlocks = (int) (7.0 * sr / bs), tailBlocks = (int) (1.5 * sr / bs), noteBlocks = (int) (0.75 * sr / bs);
        all.setSize (2, ids.size() * (segBlocks + tailBlocks) * bs); int at = 0;
        for (auto& id : ids)
        {
            proc.applyFactory (id.getIntValue());
            const bool keys = proc.apvts.getRawParameterValue ("mode")->load() > 1.5f;
            const int line[] { 60, 63, 67, 70, 72, 67, 63, 58 };
            int held = -1;
            for (int b = 0; b < segBlocks + tailBlocks; ++b)
            {
                buf.clear(); midi.clear();
                if (b < segBlocks)
                {
                    const int want = keys ? line[(b / noteBlocks) % 8] : 60;
                    if (want != held) { if (held >= 0) midi.addEvent (juce::MidiMessage::noteOff (1, held), 0); midi.addEvent (juce::MidiMessage::noteOn (1, want, (juce::uint8) 100), 0); held = want; }
                }
                else if (held >= 0) { midi.addEvent (juce::MidiMessage::noteOff (1, held), 0); held = -1; }
                proc.processBlock (buf, midi);
                for (int ch = 0; ch < 2; ++ch) all.copyFrom (ch, at, buf, ch, 0, bs);
                at += bs;
            }
        }
        juce::File out (spec.upToFirstOccurrenceOf (";", false, false)); out.deleteFile();
        juce::WavAudioFormat wav;
        if (auto os = out.createOutputStream())
            if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (os.release(), sr, 2, 24, {}, 0)))
                w->writeFromAudioSampleBuffer (all, 0, all.getNumSamples());
        juce::MessageManager::callAsync ([] { juce::JUCEApplicationBase::quit(); });
    }
    BldProcessor& proc;
};
#endif
class MainView;

// a grain knob: coloured ring, white dial; drag up/down (Shift = fine), double-click to type a value,
// Alt/Ctrl-click to reset. Unlinked, it edits only the selected cell.
class Knob : public Component, public SettableTooltipClient
{
public:
    Knob (BldProcessor& p, const String& paramId, const String& label, Colour ring, int modDst, int linkIndex);
    void paint (Graphics&) override;
    void mouseDown (const MouseEvent&) override;
    void mouseDrag (const MouseEvent&) override;
    void mouseUp (const MouseEvent&) override;
    void mouseDoubleClick (const MouseEvent&) override;
    void mouseWheelMove (const MouseEvent&, const MouseWheelDetails&) override;
    Point<float> connector() const   // where cables plug in: the ring's upper-left, clear of the title and the link icon
    { const float w = (float) getWidth(), d = juce::jmin (w - 16.0f, 64.0f); return { w * 0.5f - d * 0.36f, 18.0f + d * 0.5f - d * 0.36f }; }
    int dst; int linkIndex;
    // cell mode (unlinked): the knob reads/writes the selected cell; value in the parameter's units
    std::function<float (float global)> cellGet;
    std::function<void (float global, float value)> cellSet;
    bool linked() const { return linkIndex < 0 || proc.link[(size_t) linkIndex]; }
    std::function<void()> onCablesChanged;
    float shownValue() const;
private:
    void setValue (float v);   // parameter units
    void typeValue();
    BldProcessor& proc;
    RangedAudioParameter* param;
    ParameterAttachment att;
    String label; Colour ring;
    float dragStartNorm = 0; int dragStartY = 0;
    Rectangle<float> linkBox() const { return { getWidth() - 20.0f, 18.0f, 16.0f, 16.0f }; }
};

class Screen;
class StepsPanel;
class EnvelopePanel;
class FilterPanel;
class WiringPanel;

// everything, laid out at 1160 x 800; the editor scales it to the window
class MainView : public Component, public FileDragAndDropTarget, public DragAndDropContainer, private Timer
{
public:
    static constexpr int W = 1160, H = 800;
    explicit MainView (BldProcessor&);
    ~MainView() override;
    void paint (Graphics&) override;
    void paintOverChildren (Graphics&) override;
    void resized() override;
    void mouseDown (const MouseEvent&) override;
    void mouseDrag (const MouseEvent&) override;
    void mouseUp (const MouseEvent&) override;
    void mouseMove (const MouseEvent&) override;
    bool isInterestedInFileDrag (const StringArray&) override { return true; }
    void filesDropped (const StringArray&, int, int) override;
    bool keyPressed (const KeyPress&) override;

    // cables: dragged from a jack (source) onto a knob or filter handle (destination)
    void beginCable (int src, Point<int> from);
    Point<float> jackPoint (int src) const;
    Point<float> destPoint (int dst, int which) const;
    void refreshAll();
    void setParam (const String& id, float value);
    float getParam (const String& id) const;
    BldProcessor& proc;

private:
    void timerCallback() override;
    void makeBoard();
    void presetMenu();
    void loopMenu();
    void loadMenu();
    void chipMenu (int which);
    std::vector<Rectangle<float>> chipRects() const;
    StringArray chipTexts() const;

    Look look;
    TooltipWindow tips { this, 500 };
    Image board, blurred;
    std::unique_ptr<Screen> screen;
    std::unique_ptr<StepsPanel> steps;
    std::unique_ptr<EnvelopePanel> envelope;
    std::unique_ptr<FilterPanel> filter;
    std::unique_ptr<WiringPanel> wiring;
    OwnedArray<Knob> knobs;
    Rectangle<float> topBar, grainPanel, wiringRect, stepsRect, envRect, filterRect, screenRect;
    Rectangle<float> presetBox, recBox, outBox, loadBox, loopChip;
    Segments sourceSeg, playSeg;
    // live cable drag
    int dragSrc = -1; Point<float> dragPos;
    int lastPresetSerial = -1, lastSourceSerial = -1, lastStatus = -1, lastCellSerial = -1;
    String status;
    bool dragLoop = false;
    std::unique_ptr<FileChooser> chooser;
   #if JUCE_LINUX
    std::unique_ptr<DemoThread> demoThread;
   #else
    std::unique_ptr<juce::Thread> demoThread;
   #endif
    float scale = 1;
    float dragStartOut = 0, chipStart = 0, chipValue = 0; bool outDrag = false, chipMoved = false; int chipDrag = -1; int lastNoteSerial = -1;
    friend class Screen; friend class StepsPanel; friend class EnvelopePanel; friend class FilterPanel; friend class WiringPanel;
};
class BldEditor : public AudioProcessorEditor
{
public:
    explicit BldEditor (BldProcessor& p) : AudioProcessorEditor (p), view (p)
    {
        addAndMakeVisible (view);
        view.setBounds (0, 0, MainView::W, MainView::H);
        setResizable (true, true);
        getConstrainer()->setFixedAspectRatio ((double) MainView::W / MainView::H);
        setResizeLimits (MainView::W * 7 / 10, MainView::H * 7 / 10, MainView::W * 2, MainView::H * 2);
        setSize (MainView::W, MainView::H);
    }
    void resized() override { view.setTransform (AffineTransform::scale ((float) getWidth() / MainView::W)); }
    void paint (Graphics& g) override { g.fillAll (col::lab); }
private:
    MainView view;
};
} // namespace bld::ui

using BldEditor = bld::ui::BldEditor;
