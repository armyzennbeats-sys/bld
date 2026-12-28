#include "PluginEditor.h"
#include "Presets.h"
#include "Sounds.h"

using namespace juce;

namespace bld::ui
{
// ================================================================ Knob
Knob::Knob (BldProcessor& p, const String& id, const String& l, Colour c, int d, int li)
    : dst (d), linkIndex (li), proc (p), param (p.apvts.getParameter (id)),
      att (*param, [this] (float) { repaint(); }, nullptr), label (l), ring (c)
{
    att.sendInitialUpdate();
    setRepaintsOnMouseActivity (true);
}

float Knob::shownValue() const
{
    const float g = param->convertFrom0to1 (param->getValue());
    if (! linked() && cellGet) return cellGet (g);
    return g;
}

void Knob::setValue (float v)
{
    const float g = param->convertFrom0to1 (param->getValue());
    if (! linked() && cellSet) { cellSet (g, v); repaint(); return; }
    att.setValueAsPartOfGesture (param->convertFrom0to1 (param->convertTo0to1 (v)));
}

void Knob::paint (Graphics& g)
{
    const float w = (float) getWidth();
    const float d = jmin (w - 16.0f, 64.0f);
    auto r = Rectangle<float> ((w - d) * 0.5f, 18.0f, d, d);
    const float norm = param->convertTo0to1 (shownValue());
    // soft shadow, coloured ring, white dial with a black tick
    g.setColour (Colours::black.withAlpha (0.12f)); g.fillEllipse (r.translated (0, 3));
    ColourGradient rg (ring.brighter (0.25f), r.getX(), r.getY(), ring.darker (0.15f), r.getRight(), r.getBottom(), false);
    g.setGradientFill (rg); g.fillEllipse (r);
    auto dial = r.reduced (d * 0.16f);
    ColourGradient dg (Colours::white, dial.getX(), dial.getY(), Colour (0xffe9ebee), dial.getRight(), dial.getBottom(), false);
    g.setGradientFill (dg); g.fillEllipse (dial);
    g.setColour (Colours::black.withAlpha (0.06f)); g.drawEllipse (dial, 1.0f);
    const float a = MathConstants<float>::pi * (1.25f + 1.5f * norm);
    const auto c = dial.getCentre();
    const float r1 = dial.getWidth() * 0.18f, r2 = dial.getWidth() * 0.42f;
    g.setColour (col::ink);
    g.drawLine (c.x + std::sin (a) * r1, c.y - std::cos (a) * r1, c.x + std::sin (a) * r2, c.y - std::cos (a) * r2, 3.2f);
    // the value arc on the ring
    Path arc; arc.addCentredArc (c.x, c.y, d * 0.5f + 3, d * 0.5f + 3, 0, MathConstants<float>::pi * 1.25f, a, true);
    g.setColour (col::ink.withAlpha (0.35f)); g.strokePath (arc, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
    // modulation shown live as a thin white arc
    const float m = proc.engine.modDst (dst);
    if (std::abs (m) > 0.002f)
    {
        Path ma; ma.addCentredArc (c.x, c.y, d * 0.5f - 3, d * 0.5f - 3, 0, a, a + jlimit (-1.0f, 1.0f, m) * MathConstants<float>::pi * 0.75f, true);
        g.setColour (Colours::white.withAlpha (0.9f)); g.strokePath (ma, PathStrokeType (2.5f));
    }
    // label + value
    g.setColour (col::ink); g.setFont (bold (16.0f));
    g.drawText (label, 0, (int) r.getBottom() + 6, getWidth(), 20, Justification::centred);
    g.setColour (col::grey); g.setFont (mono (13.0f));
    g.drawText (param->getText (param->convertTo0to1 (shownValue()), 12), 0, (int) r.getBottom() + 24, getWidth(), 16, Justification::centred);
    // link: chain when it moves every cell, open chain when it moves only the selected cell
    if (linkIndex >= 0)
    {
        auto lb = linkBox();
        g.setColour (linked() ? col::grey.withAlpha (isMouseOver() ? 0.9f : 0.45f) : col::magenta);
        Path chain;
        chain.addRoundedRectangle (lb.getX() + 1, lb.getY() + 4, 8, 6, 3); chain.addRoundedRectangle (lb.getX() + 7, lb.getY() + 7, 8, 6, 3);
        g.strokePath (chain, PathStrokeType (1.6f));
        if (! linked()) { g.setFont (mono (10.0f)); g.drawText (String (proc.selectedCell.load() + 1), lb.translated (-16, 0).toNearestInt(), Justification::centredRight); }
    }
}

void Knob::mouseDown (const MouseEvent& e)
{
    if (linkIndex >= 0 && linkBox().contains (e.position))
    {
        proc.link[(size_t) linkIndex] = ! proc.link[(size_t) linkIndex];
        repaint();
        return;
    }
    if (e.mods.isPopupMenu())
    {
        PopupMenu m;
        m.addItem (1, "Type a value...");
        m.addItem (2, "Reset");
        if (linkIndex >= 0) m.addItem (3, linked() ? "Edit the selected cell only" : "Move every cell together");
        m.addItem (4, "Remove cables into " + label);
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [this] (int r)
        {
            if (r == 1) typeValue();
            else if (r == 2) { att.beginGesture(); att.setValueAsPartOfGesture (param->convertFrom0to1 (param->getDefaultValue())); att.endGesture(); }
            else if (r == 3) { proc.link[(size_t) linkIndex] = ! proc.link[(size_t) linkIndex]; repaint(); }
            else if (r == 4) { for (int k = 0; k < kMaxCables; ++k) if (proc.cables[(size_t) k].dst == dst) proc.setCable (k, -1, -1); if (onCablesChanged) onCablesChanged(); }
        });
        return;
    }
    if (e.mods.isAltDown() || e.mods.isCommandDown())
    {
        att.beginGesture(); att.setValueAsPartOfGesture (param->convertFrom0to1 (param->getDefaultValue())); att.endGesture();
        return;
    }
    dragStartNorm = param->convertTo0to1 (shownValue());
    dragStartY = e.getScreenY();
    if (linked()) att.beginGesture();
}

void Knob::mouseDrag (const MouseEvent& e)
{
    if (e.mods.isPopupMenu() || (linkIndex >= 0 && linkBox().contains (e.mouseDownPosition))) return;
    const float sens = e.mods.isShiftDown() ? 0.0012f : 0.005f;
    const float n = jlimit (0.0f, 1.0f, dragStartNorm + (dragStartY - e.getScreenY()) * sens);
    setValue (param->convertFrom0to1 (n));
}

void Knob::mouseUp (const MouseEvent& e)
{
    if (! e.mods.isPopupMenu() && linked() && ! (linkIndex >= 0 && linkBox().contains (e.mouseDownPosition))) att.endGesture();
}

void Knob::mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w)
{
    const float n = jlimit (0.0f, 1.0f, param->convertTo0to1 (shownValue()) + w.deltaY * 0.05f);
    if (linked()) att.beginGesture();
    setValue (param->convertFrom0to1 (n));
    if (linked()) att.endGesture();
}

void Knob::mouseDoubleClick (const MouseEvent& e)
{
    if (linkIndex >= 0 && linkBox().contains (e.position)) return;
    typeValue();
}

void Knob::typeValue()
{
    // exact values: "64", "64 ms", "1/16" (size / density switch to sync), "-7"
    auto* ed = new TextEditor();
    ed->setFont (mono (15.0f));
    ed->setJustification (Justification::centred);
    ed->setText (param->getText (param->convertTo0to1 (shownValue()), 12).upToFirstOccurrenceOf (" ", false, false), false);
    ed->setSelectAllWhenFocused (true);
    ed->setSize (110, 30);
    ed->onReturnKey = [this, ed]
    {
        String t = ed->getText().trim();
        if (t.containsChar ('/') || t.containsIgnoreCase ("bar"))
        {
            const int idx = noteNames().indexOf (t.removeCharacters (" "), true);
            const String id = param->getParameterID();
            if (idx >= 0 && (id == "size" || id == "density"))
            {
                auto set = [this] (const String& pid, float v) { if (auto* pp = proc.apvts.getParameter (pid)) pp->setValueNotifyingHost (pp->convertTo0to1 (v)); };
                set (id == "size" ? "sizeSync" : "densSync", 1.0f); set (id == "size" ? "sizeNote" : "densNote", (float) idx);
            }
        }
        else
        {
            float v = t.retainCharacters ("-+.0123456789").getFloatValue();
            if (t.endsWithIgnoreCase ("s") && ! t.endsWithIgnoreCase ("ms") && param->getParameterID() == "size") v *= 1000.0f;
            if (t.endsWithChar ('%')) v /= 100.0f;
            if (t.endsWithIgnoreCase ("k") || t.endsWithIgnoreCase ("khz")) v *= 1000.0f;
            if (linked()) att.beginGesture();
            setValue (param->getNormalisableRange().snapToLegalValue (v));
            if (linked()) att.endGesture();
        }
        if (auto* box = ed->findParentComponentOfClass<CallOutBox>()) box->dismiss();
    };
    auto& box = CallOutBox::launchAsynchronously (std::unique_ptr<Component> (ed), getScreenBounds(), nullptr);
    box.setLookAndFeel (&getLookAndFeel());
    ed->grabKeyboardFocus();
}

// ================================================================ Screen: waveform, grains, region, frames, picture jacks
class Screen : public Component, public SettableTooltipClient
{
public:
    explicit Screen (MainView& v) : view (v), proc (v.proc) { setRepaintsOnMouseActivity (true); }
    Rectangle<float> waveArea() const { return { 18.0f, 40.0f, (float) getWidth() - 380.0f, (float) getHeight() - 118.0f }; }
    Rectangle<float> stripArea() const { auto w = waveArea(); return { w.getX(), w.getBottom() + 16, w.getWidth(), 50.0f }; }
    Rectangle<float> pictureArea() const { return { (float) getWidth() - 340.0f, 40.0f, 320.0f, 120.0f }; }
    Point<float> jack (int which) const { return { (float) getWidth() - 22.0f, 186.0f + which * 30.0f }; }   // luma, hue, motion
    std::vector<std::pair<Rectangle<float>, int>> cutChips() const
    {
        auto w = waveArea();
        return { { { w.getRight() - 232, 10, 52, 22 }, 0 }, { { w.getRight() - 172, 10, 52, 22 }, 1 }, { { w.getRight() - 112, 10, 52, 22 }, 2 }, { { w.getRight() - 52, 10, 52, 22 }, 3 } };
    }

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (col::screen); g.fillRoundedRectangle (r, 16);
        // fine grid like a scope
        g.setColour (col::screenLine.withAlpha (0.35f));
        for (float x = 18; x < r.getWidth() - 360; x += 40) g.drawVerticalLine ((int) x, 40.0f, r.getHeight() - 78);
        g.setColour (Colours::white.withAlpha (0.08f)); g.drawRoundedRectangle (r.reduced (1), 16, 1.5f);
        auto src = proc.getSource();
        const auto w = waveArea();
        g.setFont (mono (13.0f)); g.setColour (Colours::white.withAlpha (0.85f));
        g.drawText ("source" + sDot() + (src ? src->name + (src->file.existsAsFile() ? "." + src->file.getFileExtension().trimCharactersAtStart (".") : String()) : String (proc.isFx ? "live input" : "none")),
                    18, 10, 400, 22, Justification::centredLeft);
        // cut chips
        static const char* cuts[] { "16 /", "even", "hits", "beat" };
        for (auto& c : cutChips())
        {
            g.setColour (c.second == 0 ? Colours::transparentBlack : Colours::white.withAlpha (c.first.contains (getMouseXYRelative().toFloat()) ? 0.22f : 0.1f));
            g.fillRoundedRectangle (c.first, 6);
            g.setColour (c.second == 0 ? Colours::white.withAlpha (0.5f) : Colours::white.withAlpha (0.85f));
            g.drawText (c.second == 0 ? "cut" : cuts[c.second], c.first.toNearestInt(), Justification::centred);
        }
        // grains count + position
        g.setColour (col::lime);
        g.drawText ("grains " + String (proc.engine.activeGrains()) + " / 128" + sDot() + "pos " + String (pv (proc.apvts, "position"), 2),
                    (int) w.getRight() - 560, 10, 320, 22, Justification::centredRight);

        if (src != nullptr && ! src->peaks.empty())
        {
            const float a = pv (proc.apvts, "start"), b = pv (proc.apvts, "end");
            const float x0 = w.getX() + w.getWidth() * jmin (a, b), x1 = w.getX() + w.getWidth() * jmax (a, b);
            // waveform: mirrored peaks, teal fill, aqua edge
            Path wave; const int N = (int) w.getWidth();
            wave.startNewSubPath (w.getX(), w.getCentreY());
            for (int i = 0; i < N; ++i)
            {
                const float v = src->peaks[(size_t) (i * (int) src->peaks.size() / N)];
                wave.lineTo (w.getX() + (float) i, w.getCentreY() - v * w.getHeight() * 0.47f);
            }
            for (int i = N - 1; i >= 0; --i)
            {
                const float v = src->peaks[(size_t) (i * (int) src->peaks.size() / N)];
                wave.lineTo (w.getX() + (float) i, w.getCentreY() + v * w.getHeight() * 0.47f);
            }
            wave.closeSubPath();
            g.setColour (col::aqua.withAlpha (0.28f)); g.fillPath (wave);
            g.setColour (col::aqua); g.strokePath (wave, PathStrokeType (1.2f));
            // outside the region: dimmed
            g.setColour (col::screen.withAlpha (0.72f));
            g.fillRect (Rectangle<float> (w.getX(), w.getY(), x0 - w.getX(), w.getHeight()));
            g.fillRect (Rectangle<float> (x1, w.getY(), w.getRight() - x1, w.getHeight()));
            // region handles: lime flags you drag
            for (float x : { x0, x1 })
            {
                g.setColour (col::lime); g.fillRect (x - 1.0f, w.getY(), 2.0f, w.getHeight());
                Path f; f.addTriangle (x, w.getY(), x + (x == x0 ? 9.0f : -9.0f), w.getY(), x, w.getY() + 10); g.fillPath (f);
            }
            // the selected cell: dashed box over where its grains read
            const int sel = proc.selectedCell.load();
            Cell c; { const SpinLock::ScopedLockType l (proc.editLock); c = proc.cells[(size_t) sel]; }
            const float posF = pv (proc.apvts, "position") + c.pos;
            const float cellX = x0 + (x1 - x0) * (posF - std::floor (posF));
            const double sizeSec = (pb (proc.apvts, "sizeSync") ? noteBeats (pi (proc.apvts, "sizeNote")) * 60.0 / proc.hostBpm() : pv (proc.apvts, "size") * 0.001) * std::pow (2.0, c.sizeOct);
            const float spray = pv (proc.apvts, "spray");
            const float cw = jlimit (8.0f, w.getWidth(), (float) (w.getWidth() * (sizeSec + spray * 1.0) / jmax (0.1, src->length())));
            auto box = Rectangle<float> (cellX - cw * 0.15f, w.getY() + 4, cw, w.getHeight() - 8);
            g.setColour (col::lime.withAlpha (0.12f)); g.fillRect (box);
            Path dash; dash.addRectangle (box); Path dashed; float dl[] { 5, 4 };
            PathStrokeType (1.5f).createDashedStroke (dashed, dash, dl, 2); g.setColour (col::lime); g.fillPath (dashed);
            // playhead
            const float ph = proc.engine.playhead();
            g.setColour (Colours::white); g.fillRect (w.getX() + w.getWidth() * ph - 1.0f, w.getY(), 2.0f, w.getHeight());
        }
        else
        {
            g.setColour (Colours::white.withAlpha (0.6f)); g.setFont (medium (17.0f));
            g.drawText (proc.isFx ? "BLD FX granulates the track it sits on. Play your track." : "Drop audio or video here", w.toNearestInt(), Justification::centred);
        }
        // grains: dots in brand colours, size by loudness
        GrainView gv[128];
        const int n = proc.engine.snapshotGrains (gv, 128);
        static const Colour dots[] { col::lime, col::magenta, col::aqua, Colours::white, col::yellow };
        for (int i = 0; i < n; ++i)
        {
            const float x = proc.isFx ? w.getX() + w.getWidth() * (0.92f - 0.05f * (float) (i % 17)) : w.getX() + w.getWidth() * gv[i].pos;
            const uint32 h = (uint32) (i * 2654435761u) ^ (uint32) (gv[i].voice * 97);
            const float y = w.getCentreY() + ((float) ((h >> 8) % 1000) / 1000.0f - 0.5f) * w.getHeight() * 0.7f;
            const float rad = 2.0f + 6.0f * jlimit (0.0f, 1.0f, gv[i].amp * 1.6f);
            const Colour c = dots[(size_t) (((int) std::round (gv[i].pitch) % 5 + 5) % 5)];
            g.setColour (c.withAlpha (0.9f)); g.fillEllipse (x - rad, y - rad, rad * 2, rad * 2);
        }
        // strip: video frames, or colour of each stretch of the sound
        auto st = stripArea();
        auto pic = proc.getPicture();
        const int cells = 14;
        const float cw = (st.getWidth() - (cells - 1) * 4) / cells;
        const float ph = proc.engine.playhead();
        for (int i = 0; i < cells; ++i)
        {
            auto cr = Rectangle<float> (st.getX() + i * (cw + 4), st.getY(), cw, st.getHeight());
            if (pic != nullptr && i < (int) pic->strip.size())
            {
                Graphics::ScopedSaveState ss (g);
                Path rr; rr.addRoundedRectangle (cr, 4); g.reduceClipRegion (rr);
                g.drawImage (pic->strip[(size_t) i], cr, RectanglePlacement::fillDestination);
            }
            else
            {
                const float hue = std::fmod (0.02f + i * 0.068f, 1.0f);
                ColourGradient cg (Colour::fromHSV (hue, 0.65f, 0.55f, 1.0f), cr.getX(), cr.getY(), Colour::fromHSV (std::fmod (hue + 0.05f, 1.0f), 0.7f, 0.4f, 1.0f), cr.getRight(), cr.getBottom(), false);
                g.setGradientFill (cg); g.fillRoundedRectangle (cr, 4);
            }
            if (ph * cells >= i && ph * cells < i + 1) { g.setColour (col::lime); g.drawRoundedRectangle (cr.expanded (1.5f), 5, 2.5f); }
        }
        // picture -> grain
        auto pa = pictureArea();
        g.setColour (Colours::white.withAlpha (0.1f)); g.fillRect (pa.getX() - 22, 14.0f, 1.0f, r.getHeight() - 28);
        g.setColour (Colours::white.withAlpha (0.85f)); g.setFont (mono (13.0f));
        g.drawText ("picture " + sArrow().trim() + " grain", pa.getX(), 10, 200, 22, Justification::centredLeft);
        {
            Graphics::ScopedSaveState ss (g);
            Path rr; rr.addRoundedRectangle (pa, 6); g.reduceClipRegion (rr);
            if (pic != nullptr && ! pic->strip.empty())
                g.drawImage (pic->strip[(size_t) jlimit (0, (int) pic->strip.size() - 1, (int) (ph * pic->strip.size()))], pa, RectanglePlacement::fillDestination);
            else
            {
                ColourGradient cg (col::aqua.withAlpha (0.9f), pa.getX(), pa.getY(), col::blue, pa.getRight(), pa.getBottom(), false);
                g.setGradientFill (cg); g.fillRect (pa);
                g.setColour (Colours::white.withAlpha (0.08f));
                for (float y = pa.getY(); y < pa.getBottom(); y += 4) g.fillRect (pa.getX(), y, pa.getWidth(), 1.5f);
            }
        }
        g.setColour (col::lime); g.drawRoundedRectangle (pa, 6, 2.5f);
        g.setColour (Colours::white); g.setFont (mono (12.0f));
        const double secs = (src ? src->length() : 0) * ph;
        g.drawText ((pic ? "frame " : "no video" + sDot() + "drop one  ") + String ((int) secs / 60) + ":" + String (std::fmod (secs, 60.0), 2).paddedLeft ('0', 5),
                    (int) pa.getX() + 10, (int) pa.getBottom() - 24, 300, 18, Justification::centredLeft);
        static const char* names[] { "luma", "hue", "motion" };
        for (int k = 0; k < 3; ++k)
        {
            const auto j = jack (k);
            const float v = proc.engine.modValue (SrcLuma + k);
            g.setColour (Colours::white.withAlpha (0.85f)); g.setFont (mono (12.5f));
            g.drawText (names[k], (int) pa.getX(), (int) j.y - 9, 90, 18, Justification::centredLeft);
            auto bar = Rectangle<float> (pa.getX() + 92, j.y - 4, 190, 8);
            g.setColour (Colours::white.withAlpha (0.12f)); g.fillRoundedRectangle (bar, 4);
            g.setColour (col::forSource (SrcLuma + k)); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * jlimit (0.0f, 1.0f, v)), 4);
            g.setColour (col::forSource (SrcLuma + k)); g.fillEllipse (j.x - 7, j.y - 7, 14, 14);
            g.setColour (col::screen); g.fillEllipse (j.x - 3, j.y - 3, 6, 6);
        }
        if (proc.loadProgress.load() >= 0)
        {
            g.setColour (col::screen.withAlpha (0.8f)); g.fillRect (w);
            g.setColour (col::lime); g.setFont (mono (14.0f));
            g.drawText ("reading the picture  " + String (roundToInt (proc.loadProgress.load() * 100)) + "%", w.toNearestInt(), Justification::centred);
        }
    }

    void mouseDown (const MouseEvent& e) override
    {
        drag = None;
        for (int k = 0; k < 3; ++k) if (jack (k).getDistanceFrom (e.position) < 12) { view.beginCable (SrcLuma + k, e.getEventRelativeTo (&view).getPosition()); drag = Cable; return; }
        for (auto& c : cutChips())
            if (c.first.contains (e.position) && c.second > 0)
            {
                const int mode = c.second == 1 ? BldProcessor::SliceEven : c.second == 2 ? BldProcessor::SliceHits : BldProcessor::SliceBeat;
                proc.slice (mode, jmax (16, pi (proc.apvts, "steps")));
                return;
            }
        const auto w = waveArea();
        if (! w.contains (e.position) || proc.getSource() == nullptr) { if (stripArea().contains (e.position) || pictureArea().contains (e.position)) view.loadMenu(); return; }
        const float a = pv (proc.apvts, "start"), b = pv (proc.apvts, "end");
        const float x0 = w.getX() + w.getWidth() * a, x1 = w.getX() + w.getWidth() * b;
        if (std::abs (e.position.x - x0) < 8) drag = Start;
        else if (std::abs (e.position.x - x1) < 8) drag = End;
        else drag = Pos;
        mouseDrag (e);
    }
    void mouseDrag (const MouseEvent& e) override
    {
        if (drag == Cable) { view.mouseDrag (e.getEventRelativeTo (&view)); return; }
        const auto w = waveArea();
        const float t = jlimit (0.0f, 1.0f, (e.position.x - w.getX()) / w.getWidth());
        if (drag == Start) view.setParam ("start", jmin (t, pv (proc.apvts, "end") - 0.002f));
        else if (drag == End) view.setParam ("end", jmax (t, pv (proc.apvts, "start") + 0.002f));
        else if (drag == Pos)
        {
            // click in the region: where the grains read. Unlinked position edits the selected cell.
            const float a = pv (proc.apvts, "start"), b = pv (proc.apvts, "end");
            const float within = jlimit (0.0f, 0.999f, (t - a) / jmax (0.002f, b - a));
            if (proc.link[BldProcessor::LPos]) view.setParam ("position", within);
            else { const int sel = proc.selectedCell.load(); const float g = pv (proc.apvts, "position"); proc.editCells ([&] (auto& c) { c[(size_t) sel].pos = within - g; }); }
        }
        repaint();
    }
    void mouseUp (const MouseEvent& e) override { if (drag == Cable) view.mouseUp (e.getEventRelativeTo (&view)); drag = None; }
    void mouseMove (const MouseEvent& e) override
    {
        const auto w = waveArea();
        const float a = pv (proc.apvts, "start"), b = pv (proc.apvts, "end");
        const bool onHandle = std::abs (e.position.x - (w.getX() + w.getWidth() * a)) < 8 || std::abs (e.position.x - (w.getX() + w.getWidth() * b)) < 8;
        setMouseCursor (onHandle && w.contains (e.position) ? MouseCursor::LeftRightResizeCursor : MouseCursor::NormalCursor);
    }
private:
    enum Drag { None, Start, End, Pos, Cable } drag = None;
    MainView& view; BldProcessor& proc;
};

// ================================================================ Steps
class StepsPanel : public Component
{
public:
    explicit StepsPanel (MainView& v) : view (v), proc (v.proc) {}
    Rectangle<float> cellRect (int i) const
    {
        const float x0 = 22, y0 = 52, gw = (float) getWidth() - 44, gh = (float) getHeight() - 110;
        const float cw = (gw - 7 * 10) / 8, ch = (gh - 10) / 2;
        return { x0 + (i % 8) * (cw + 10), y0 + (i / 8) * (ch + 10), cw, ch };
    }
    Rectangle<float> pageRect (int p) const { return { getWidth() - 132.0f + p * 26.0f, 16.0f, 22.0f, 18.0f }; }
    Segments modeSeg() const { Segments s; s.items = { "hold", "step", "keys" }; s.selected = pi (proc.apvts, "mode"); s.bounds = { 22, (float) getHeight() - 46, 210, 30 }; return s; }
    Rectangle<float> btn (int i) const { return { (float) getWidth() - 22 - (3 - i) * 72.0f, (float) getHeight() - 46, 68, 30 }; }
    Rectangle<float> stepsChip() const { return { 244, (float) getHeight() - 46, 110, 30 }; }

    void paint (Graphics& g) override
    {
        g.setColour (col::ink); g.setFont (bold (21.0f));
        g.drawText ("Steps", 22, 12, 200, 28, Justification::centredLeft);
        const int steps = pi (proc.apvts, "steps"), mode = pi (proc.apvts, "mode");
        g.setFont (mono (13.0f)); g.setColour (col::grey);
        g.drawText (String (steps) + " of 64" + sDot() + noteNames()[pi (proc.apvts, "stepNote")] + sDot() + "swing " + String (roundToInt (pv (proc.apvts, "swing") * 100)) + "%",
                    100, 14, getWidth() - 250, 22, Justification::centredRight);
        for (int p = 0; p < 4; ++p)
        {
            auto pr = pageRect (p);
            g.setColour (p == page ? col::ink : (p * 16 < steps ? col::grey.withAlpha (0.5f) : col::line));
            g.fillRoundedRectangle (pr, 4);
            g.setColour (p == page ? col::lime : col::white); g.setFont (mono (11.0f));
            g.drawText (String (p + 1), pr.toNearestInt(), Justification::centred);
        }
        const int sel = proc.selectedCell.load();
        const int playing = mode == ModeStep ? proc.engine.currentStep() : (mode == ModeKeys ? proc.engine.lastCell.load() : -1);
        std::array<Cell, kMaxCells> cs; { const SpinLock::ScopedLockType l (proc.editLock); cs = proc.cells; }
        for (int i = 0; i < 16; ++i)
        {
            const int idx = page * 16 + i;
            auto r = cellRect (i);
            const auto& c = cs[(size_t) idx];
            const bool inUse = mode == ModeKeys || idx < steps;
            Colour fill = c.on ? col::lime : col::lime.withAlpha (0.18f).overlaidWith (Colours::white.withAlpha (0.55f));
            if (! inUse) fill = Colours::white.withAlpha (0.35f);
            g.setColour (Colours::black.withAlpha (0.08f)); g.fillRoundedRectangle (r.translated (0, 2), 9);
            g.setColour (fill); g.fillRoundedRectangle (r, 9);
            if (idx == playing && inUse) { g.setColour (Colours::white.withAlpha (0.55f)); g.fillRoundedRectangle (r.reduced (4), 7); }
            g.setColour (idx == sel ? col::ink : Colours::white.withAlpha (0.9f));
            g.drawRoundedRectangle (r, 9, idx == sel ? 2.5f : 1.0f);
            g.setColour (col::ink.withAlpha (inUse ? 1.0f : 0.35f)); g.setFont (mono (13.0f));
            g.drawText (String (idx + 1).paddedLeft ('0', 2), r.reduced (9, 6).toNearestInt(), Justification::bottomLeft);
            // on/off dot, and what else the cell does
            g.setColour (Colours::white); g.fillEllipse (r.getRight() - 15, r.getY() + 7, 7, 7);
            String tags;
            if (c.ratchet > 1) tags << "x" << c.ratchet << " ";
            if (c.prob < 0.99f) tags << roundToInt (c.prob * 100) << "% ";
            if (c.reverse) tags << "rev ";
            if (std::abs (c.pitch) > 0.01f) tags << (c.pitch > 0 ? "+" : "") << roundToInt (c.pitch) << " ";
            g.setFont (mono (10.5f)); g.setColour (col::ink.withAlpha (0.7f));
            g.drawText (tags.trim(), r.reduced (8, 6).toNearestInt(), Justification::topLeft);
            if (mode == ModeKeys) { g.setColour (col::grey); g.drawText (MidiMessage::getMidiNoteName (60 + idx, true, true, 4), r.reduced (8, 6).toNearestInt(), Justification::bottomRight); }
        }
        modeSeg().paint (g);
        auto sc = stepsChip();
        g.setColour (Colours::white); g.fillRoundedRectangle (sc, 8); g.setColour (col::line); g.drawRoundedRectangle (sc.reduced (0.5f), 8, 1);
        g.setColour (col::ink); g.setFont (mono (13.0f));
        g.drawText ("steps " + String (steps) + sDown(), sc.toNearestInt(), Justification::centred);
        static const char* b[] { "copy", "paste", "to all" };
        for (int i = 0; i < 3; ++i)
        {
            auto r = btn (i);
            g.setColour (i == 1 && ! clipboard ? Colours::white.withAlpha (0.5f) : Colours::white); g.fillRoundedRectangle (r, 8);
            g.setColour (col::line); g.drawRoundedRectangle (r.reduced (0.5f), 8, 1);
            g.setColour (col::ink.withAlpha (i == 1 && ! clipboard ? 0.4f : 1.0f)); g.drawText (b[i], r.toNearestInt(), Justification::centred);
        }
    }

    void mouseDown (const MouseEvent& e) override
    {
        for (int p = 0; p < 4; ++p) if (pageRect (p).contains (e.position)) { page = p; repaint(); return; }
        const int ms = modeSeg().hit (e.position);
        if (ms >= 0) { view.setParam ("mode", (float) ms); return; }
        if (stepsChip().contains (e.position)) { stepsMenu(); return; }
        for (int i = 0; i < 3; ++i) if (btn (i).contains (e.position)) { button (i); return; }
        for (int i = 0; i < 16; ++i)
        {
            auto r = cellRect (i);
            if (! r.contains (e.position)) continue;
            const int idx = page * 16 + i;
            if (e.mods.isPopupMenu()) { proc.selectedCell = idx; cellMenu (idx); }
            else if (Rectangle<float> (r.getRight() - 20, r.getY(), 20, 20).contains (e.position) || e.mods.isShiftDown())
            { proc.editCells ([idx] (auto& c) { c[(size_t) idx].on = ! c[(size_t) idx].on; }); paintMode = proc.cells[(size_t) idx].on ? 1 : 0; }
            else { proc.selectedCell = idx; paintMode = -1; }
            view.refreshAll();
            return;
        }
    }
    void mouseDrag (const MouseEvent& e) override
    {
        // drag across dots to paint steps on or off
        if (paintMode < 0) return;
        for (int i = 0; i < 16; ++i)
            if (cellRect (i).contains (e.position))
            {
                const int idx = page * 16 + i; const bool on = paintMode == 1;
                proc.editCells ([idx, on] (auto& c) { c[(size_t) idx].on = on; });
                repaint();
            }
    }
    void mouseUp (const MouseEvent&) override { paintMode = -1; }

    void stepsMenu()
    {
        PopupMenu m, rate, sw;
        for (int s : { 4, 8, 12, 16, 24, 32, 48, 64 }) m.addItem (s, String (s) + " steps", true, pi (proc.apvts, "steps") == s);
        for (int i = 0; i < noteNames().size(); ++i) rate.addItem (100 + i, noteNames()[i], true, pi (proc.apvts, "stepNote") == i);
        for (int s = 0; s <= 75; s += 15) sw.addItem (200 + s, String (s) + "%", true, roundToInt (pv (proc.apvts, "swing") * 100) == s);
        m.addSeparator(); m.addSubMenu ("step length", rate); m.addSubMenu ("swing", sw);
        m.setLookAndFeel (&view.look);
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [this] (int r)
        {
            if (r <= 0) return;
            if (r < 100) view.setParam ("steps", (float) r);
            else if (r < 200) view.setParam ("stepNote", (float) (r - 100));
            else view.setParam ("swing", (r - 200) / 100.0f);
            repaint();
        });
    }

    void button (int i)
    {
        const int sel = proc.selectedCell.load();
        if (i == 0) { clipboard = true; clip = proc.cells[(size_t) sel]; view.status = "Copied cell " + String (sel + 1); }
        else if (i == 1 && clipboard) { const Cell c = clip; proc.editCells ([sel, c] (auto& cs) { cs[(size_t) sel] = c; }); }
        else if (i == 2) { const Cell c = proc.cells[(size_t) sel]; proc.editCells ([c] (auto& cs) { for (int k = 0; k < kMaxCells; ++k) { const float p = cs[(size_t) k].pos; cs[(size_t) k] = c; cs[(size_t) k].pos = p; } }); view.status = "Cell " + String (sel + 1) + " sent to every cell (positions kept)"; }
        view.refreshAll();
    }

    void cellMenu (int idx)
    {
        const Cell c = proc.cells[(size_t) idx];
        PopupMenu m, paste, chance, rat;
        m.addItem (1, "Copy");
        paste.addItem (10, "Everything", clipboard);
        paste.addItem (11, "Position only", clipboard); paste.addItem (12, "Size only", clipboard); paste.addItem (13, "Pitch only", clipboard);
        paste.addItem (14, "Chaos only", clipboard); paste.addItem (15, "Space only", clipboard);
        m.addSubMenu ("Paste", paste, clipboard);
        m.addItem (2, "Copy to all (keep positions)");
        m.addSeparator();
        m.addItem (3, c.on ? "Disable step" : "Enable step");
        for (int p : { 100, 75, 50, 25 }) chance.addItem (100 + p, String (p) + "%", true, roundToInt (c.prob * 100) == p);
        m.addSubMenu ("Chance", chance);
        for (int k = 1; k <= 4; ++k) rat.addItem (200 + k, k == 1 ? "off" : "x" + String (k), true, c.ratchet == k);
        m.addSubMenu ("Ratchet", rat);
        m.addItem (4, "Reverse", true, c.reverse);
        m.addSeparator();
        m.addItem (5, "Reset cell");
        m.setLookAndFeel (&view.look);
        m.showMenuAsync (PopupMenu::Options(), [this, idx] (int r)
        {
            if (r <= 0) return;
            const Cell cl = clip;
            proc.editCells ([&] (auto& cs)
            {
                auto& x = cs[(size_t) idx];
                switch (r)
                {
                    case 3: x.on = ! x.on; break;
                    case 4: x.reverse = ! x.reverse; break;
                    case 5: { const float p = x.pos; x = {}; x.pos = p; break; }
                    case 10: x = cl; break;
                    case 11: x.pos = cl.pos; break; case 12: x.sizeOct = cl.sizeOct; break; case 13: x.pitch = cl.pitch; break;
                    case 14: x.chaos = cl.chaos; break; case 15: x.space = cl.space; break;
                    default:
                        if (r >= 100 && r < 200) x.prob = (r - 100) / 100.0f;
                        if (r > 200) x.ratchet = r - 200;
                }
            });
            if (r == 1) { clipboard = true; clip = proc.cells[(size_t) idx]; }
            if (r == 2) { proc.selectedCell = idx; button (2); }
            view.refreshAll();
        });
    }
    int page = 0;
private:
    MainView& view; BldProcessor& proc;
    bool clipboard = false; Cell clip; int paintMode = -1;
};

// ================================================================ Envelope: amp (draw the ADSR) and grain shape
class EnvelopePanel : public Component
{
public:
    explicit EnvelopePanel (MainView& v) : view (v), proc (v.proc) {}
    Rectangle<float> area() const { return { 22, 54, (float) getWidth() - 44, (float) getHeight() - 104 }; }
    Segments tabs() const { Segments s; s.items = { "amp", "grain" }; s.selected = tab; s.on = col::magenta.withAlpha (0.35f); s.bounds = { (float) getWidth() - 128, 14, 106, 24 }; return s; }
    // time axis: 0..8 s, square-root so short attacks get room
    float tx (float sec) const { auto a = area(); return a.getX() + a.getWidth() * std::sqrt (jlimit (0.0f, 1.0f, sec / 8.0f)); }
    float xt (float x) const { auto a = area(); const float k = jlimit (0.0f, 1.0f, (x - a.getX()) / a.getWidth()); return k * k * 8.0f; }
    std::array<Point<float>, 4> points() const
    {
        auto a = area();
        const float at = pv (proc.apvts, "attack"), dt = pv (proc.apvts, "decay"), s = pv (proc.apvts, "sustain"), rt = pv (proc.apvts, "release");
        // the release handle sits a fixed hold after decay, then the release time
        const float x1 = tx (at), x2 = tx (at + dt), x3 = x2 + 30, x4 = jmin (a.getRight(), x3 + (tx (rt) - a.getX()));
        const float ys = a.getBottom() - a.getHeight() * s;
        return { Point<float> { x1, a.getY() }, { x2, ys }, { x3, ys }, { x4, a.getBottom() } };
    }
    void paint (Graphics& g) override
    {
        g.setColour (col::ink); g.setFont (bold (21.0f));
        g.drawText ("Envelope", 22, 12, 160, 28, Justification::centredLeft);
        tabs().paint (g);
        auto a = area();
        if (tab == 0)
        {
            auto p = points();
            Path env; env.startNewSubPath (a.getX(), a.getBottom());
            for (auto& q : p) env.lineTo (q);
            Path fill = env; fill.lineTo (a.getX(), a.getBottom()); fill.closeSubPath();
            g.setColour (col::magenta.withAlpha (0.22f)); g.fillPath (fill);
            g.setColour (col::magenta); g.strokePath (env, PathStrokeType (2.5f));
            for (int i = 0; i < 3; ++i)
            {
                g.setColour (Colours::white); g.fillEllipse (p[(size_t) i].x - 7, p[(size_t) i].y - 7, 14, 14);
                g.setColour (col::ink); g.drawEllipse (p[(size_t) i].x - 7, p[(size_t) i].y - 7, 14, 14, 2.0f);
            }
            auto ms = [] (float s) { return s < 1 ? String (roundToInt (s * 1000)) : String (s, 1) + "s"; };
            g.setFont (mono (12.5f)); g.setColour (col::ink);
            const int y = (int) a.getBottom() + 14;
            const int cw = (int) a.getWidth() / 4;
            g.drawText ("a " + ms (pv (proc.apvts, "attack")), (int) a.getX(), y, cw, 18, Justification::centredLeft);
            g.drawText ("d " + ms (pv (proc.apvts, "decay")), (int) a.getX() + cw, y, cw, 18, Justification::centredLeft);
            g.drawText ("s " + String (roundToInt (pv (proc.apvts, "sustain") * 100)) + "%", (int) a.getX() + cw * 2, y, cw, 18, Justification::centredLeft);
            g.drawText ("r " + ms (pv (proc.apvts, "release")), (int) a.getX() + cw * 3, y, cw, 18, Justification::centredRight);
        }
        else
        {
            // grain shape: pick one, or pick "drawn" and draw it
            const int w = pi (proc.apvts, "window");
            Path shape;
            for (int i = 0; i <= 100; ++i)
            {
                const float t = i / 100.0f, v = windowAt (w, t, proc.drawn);
                const Point<float> q (a.getX() + a.getWidth() * t, a.getBottom() - a.getHeight() * v);
                if (i == 0) shape.startNewSubPath (q); else shape.lineTo (q);
            }
            Path fill = shape; fill.lineTo (a.getRight(), a.getBottom()); fill.lineTo (a.getX(), a.getBottom()); fill.closeSubPath();
            g.setColour (col::magenta.withAlpha (0.22f)); g.fillPath (fill);
            g.setColour (col::magenta); g.strokePath (shape, PathStrokeType (2.5f));
            g.setFont (mono (12.5f)); g.setColour (col::ink);
            g.drawText (windowNames()[w].toLowerCase() + sDown(), (int) a.getX(), (int) a.getBottom() + 14, (int) a.getWidth(), 18, Justification::centredLeft);
            if (w == WDrawn) { g.setColour (col::grey); g.drawText ("draw it", (int) a.getX(), (int) a.getBottom() + 14, (int) a.getWidth(), 18, Justification::centredRight); }
        }
    }
    void mouseDown (const MouseEvent& e) override
    {
        const int t = tabs().hit (e.position);
        if (t >= 0) { tab = t; repaint(); return; }
        auto a = area();
        if (tab == 1 && e.position.y > a.getBottom() + 6) { shapeMenu(); return; }
        grabbed = -1;
        if (tab == 0) { auto p = points(); float best = 22; for (int i = 0; i < 4; ++i) if (p[(size_t) i].getDistanceFrom (e.position) < best) { best = p[(size_t) i].getDistanceFrom (e.position); grabbed = i; } }
        if (tab == 1 && pi (proc.apvts, "window") != WDrawn && a.contains (e.position)) view.setParam ("window", (float) WDrawn);
        mouseDrag (e);
    }
    void mouseDrag (const MouseEvent& e) override
    {
        auto a = area();
        if (tab == 0)
        {
            if (grabbed == 0) view.setParam ("attack", jmax (0.001f, xt (e.position.x)));
            else if (grabbed == 1)
            {
                view.setParam ("decay", jmax (0.005f, xt (e.position.x) - pv (proc.apvts, "attack")));
                view.setParam ("sustain", jlimit (0.0f, 1.0f, (a.getBottom() - e.position.y) / a.getHeight()));
            }
            else if (grabbed == 2) view.setParam ("sustain", jlimit (0.0f, 1.0f, (a.getBottom() - e.position.y) / a.getHeight()));
            else if (grabbed == 3) { auto p = points(); view.setParam ("release", jmax (0.005f, xt (a.getX() + (e.position.x - p[2].x)))); }
        }
        else if (pi (proc.apvts, "window") == WDrawn)
        {
            const int i = jlimit (0, 63, (int) std::round ((e.position.x - a.getX()) / a.getWidth() * 63.0f));
            const float v = jlimit (0.0f, 1.0f, (a.getBottom() - e.position.y) / a.getHeight());
            const SpinLock::ScopedLockType l (proc.editLock);
            // fill between the last point and this one so fast strokes leave no gaps
            const int from = lastDrawn < 0 ? i : lastDrawn;
            for (int k = jmin (from, i); k <= jmax (from, i); ++k) proc.drawn[k] = v;
            proc.drawn[0] = jmin (proc.drawn[0], 0.05f); proc.drawn[63] = jmin (proc.drawn[63], 0.05f);   // ends near zero: no clicks
            lastDrawn = i;
        }
        repaint();
    }
    void mouseUp (const MouseEvent&) override { lastDrawn = -1; grabbed = -1; }
    void shapeMenu()
    {
        PopupMenu m;
        for (int i = 0; i < NumWindows; ++i) m.addItem (i + 1, windowNames()[i].toLowerCase(), true, pi (proc.apvts, "window") == i);
        m.setLookAndFeel (&view.look);
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [this] (int r) { if (r > 0) { view.setParam ("window", (float) (r - 1)); repaint(); } });
    }
    int tab = 0;
private:
    MainView& view; BldProcessor& proc; int grabbed = -1, lastDrawn = -1;
};

// ================================================================ Filter: low + high, resonance
class FilterPanel : public Component
{
public:
    explicit FilterPanel (MainView& v) : view (v), proc (v.proc) {}
    Rectangle<float> area() const { return { 22, 54, (float) getWidth() - 44, (float) getHeight() - 104 }; }
    float fx (float hz) const { auto a = area(); return a.getX() + a.getWidth() * (std::log (hz / 20.0f) / std::log (1000.0f)); }
    float xf (float x) const { auto a = area(); return 20.0f * std::pow (1000.0f, jlimit (0.0f, 1.0f, (x - a.getX()) / a.getWidth())); }
    Point<float> handle (int which) const
    {
        auto a = area(); const float res = pv (proc.apvts, "res");
        return { fx (pv (proc.apvts, which == 0 ? "filterLo" : "filterHi")), a.getY() + a.getHeight() * (0.22f - res * 0.18f) };
    }
    void paint (Graphics& g) override
    {
        g.setColour (col::ink); g.setFont (bold (21.0f));
        g.drawText ("Filter", 22, 12, 160, 28, Justification::centredLeft);
        g.setFont (mono (12.5f)); g.setColour (col::grey);
        g.drawText ("low + high", 0, 14, getWidth() - 22, 22, Justification::centredRight);
        auto a = area();
        const float lo = pv (proc.apvts, "filterLo"), hi = pv (proc.apvts, "filterHi"), res = pv (proc.apvts, "res");
        const float mlo = lo * std::pow (2.0f, proc.engine.modDst (DstFilterLo) * 5.0f), mhi = hi * std::pow (2.0f, proc.engine.modDst (DstFilterHi) * 5.0f);
        Path curve;
        for (int i = 0; i <= 120; ++i)
        {
            const float f = 20.0f * std::pow (1000.0f, i / 120.0f);
            // 12 dB/oct each side with a resonant bump at the corners
            auto side = [res] (float ratio) { const float q = 0.707f + res * 9.0f; return 1.0f / std::sqrt (std::pow (1 - ratio * ratio, 2.0f) + std::pow (ratio / q, 2.0f)); };
            const float hp = mlo > 21 ? side (mlo / f) : 1.0f, lp = mhi < 19900 ? side (f / mhi) : 1.0f;
            const float db = jlimit (-36.0f, 18.0f, Decibels::gainToDecibels (hp * lp));
            const Point<float> q (a.getX() + a.getWidth() * i / 120.0f, a.getY() + a.getHeight() * (0.3f - db / 36.0f * 0.7f));
            if (i == 0) curve.startNewSubPath (q); else curve.lineTo (q);
        }
        Path fill = curve; fill.lineTo (a.getRight(), a.getBottom()); fill.lineTo (a.getX(), a.getBottom()); fill.closeSubPath();
        g.setColour (col::aqua.withAlpha (0.25f)); g.fillPath (fill);
        g.setColour (col::aqua.darker (0.1f)); g.strokePath (curve, PathStrokeType (2.5f));
        for (int k = 0; k < 2; ++k)
        {
            const auto h = handle (k);
            g.setColour (Colours::white); g.fillEllipse (h.x - 7, h.y - 7, 14, 14);
            g.setColour (col::ink); g.drawEllipse (h.x - 7, h.y - 7, 14, 14, 2.0f);
        }
        auto hz = [] (float v) { return v < 1000 ? String (roundToInt (v)) + " hz" : String (v / 1000.0f, 1) + " khz"; };
        g.setFont (mono (12.5f)); g.setColour (col::ink);
        const int y = (int) a.getBottom() + 14, cw = (int) a.getWidth() / 3;
        g.drawText ("lo " + hz (lo), (int) a.getX(), y, cw, 18, Justification::centredLeft);
        g.drawText ("hi " + hz (hi), (int) a.getX() + cw, y, cw, 18, Justification::centred);
        g.drawText ("res " + String (res, 2), (int) a.getX() + cw * 2, y, cw, 18, Justification::centredRight);
    }
    void mouseDown (const MouseEvent& e) override
    {
        grabbed = handle (0).getDistanceFrom (e.position) < handle (1).getDistanceFrom (e.position) ? 0 : 1;
        startY = e.position.y; startRes = pv (proc.apvts, "res");
        if (e.mods.isPopupMenu())
        {
            PopupMenu m; m.addItem (1, "Open the filter"); m.setLookAndFeel (&view.look);
            m.showMenuAsync (PopupMenu::Options(), [this] (int r) { if (r == 1) { view.setParam ("filterLo", 20); view.setParam ("filterHi", 20000); view.setParam ("res", 0.1f); } });
            return;
        }
        mouseDrag (e);
    }
    void mouseDrag (const MouseEvent& e) override
    {
        // left/right: the frequency; up/down: resonance
        view.setParam (grabbed == 0 ? "filterLo" : "filterHi", jlimit (20.0f, 20000.0f, xf (e.position.x)));
        view.setParam ("res", jlimit (0.0f, 1.0f, startRes + (startY - e.position.y) / 120.0f));
        repaint();
    }
    void mouseDoubleClick (const MouseEvent&) override { view.setParam (grabbed == 0 ? "filterLo" : "filterHi", grabbed == 0 ? 20.0f : 20000.0f); }
    int grabbed = 0;
private:
    MainView& view; BldProcessor& proc; float startY = 0, startRes = 0;
};

// ================================================================ Wiring: the other jacks and the cable list
class WiringPanel : public Component
{
public:
    explicit WiringPanel (MainView& v) : view (v), proc (v.proc) {}
    static constexpr int kJacks = 7;
    int jackSrc (int i) const { static const int s[] { SrcLfo1, SrcLfo2, SrcFollow, SrcVelocity, SrcModWheel, SrcAftertouch, SrcRandom }; return s[i]; }
    Rectangle<float> jackRect (int i) const { const float w = ((float) getWidth() - 44 - 3 * 6) / 4; return { 22 + (i % 4) * (w + 6), 46.0f + (i / 4) * 30.0f, w, 26 }; }
    Point<float> jackPoint (int src) const { for (int i = 0; i < kJacks; ++i) if (jackSrc (i) == src) { auto r = jackRect (i); return { r.getX() + 9, r.getCentreY() }; } return {}; }
    Rectangle<float> rowRect (int k) const { const float w = ((float) getWidth() - 50) * 0.5f; return { 22 + (k / 4) * (w + 6), 112 + (k % 4) * 19.0f, w, 18 }; }
    Rectangle<float> lfoRect (int k) const { return { 22 + k * ((float) getWidth() - 44) * 0.5f, (float) getHeight() - 34, ((float) getWidth() - 50) * 0.5f, 24 }; }
    void paint (Graphics& g) override
    {
        g.setColour (col::ink); g.setFont (bold (21.0f));
        g.drawText ("Wiring", 22, 12, 160, 28, Justification::centredLeft);
        g.setFont (mono (12.5f)); g.setColour (col::grey);
        g.drawText ("drag a cable to modulate", 0, 14, getWidth() - 22, 22, Justification::centredRight);
        for (int i = 0; i < kJacks; ++i)
        {
            auto r = jackRect (i); const int s = jackSrc (i);
            g.setColour (Colours::white.withAlpha (0.8f)); g.fillRoundedRectangle (r, 7);
            const float v = proc.engine.modValue (s);
            g.setColour (col::forSource (s).withAlpha (0.25f));
            g.fillRoundedRectangle (r.withWidth (r.getWidth() * jlimit (0.0f, 1.0f, s <= SrcLfo2 ? v * 0.5f + 0.5f : v)), 7);
            g.setColour (col::forSource (s)); g.fillEllipse (r.getX() + 4, r.getCentreY() - 5, 10, 10);
            g.setColour (col::ink); g.setFont (mono (11.0f));
            String label = srcNames()[s];
            if (s == SrcLfo1 || s == SrcLfo2)
            {
                const String n (s + 1);
                label << " " << (pb (proc.apvts, ("lfo" + n + "Sync").toRawUTF8()) ? noteNames()[pi (proc.apvts, ("lfo" + n + "Note").toRawUTF8())]
                                                                                    : String (pv (proc.apvts, ("lfo" + n + "Rate").toRawUTF8()), 2) + "hz");
            }
            g.drawText (label, r.withTrimmedLeft (14).toNearestInt(), Justification::centred, true);
        }
        std::array<Cable, kMaxCables> cs; { const SpinLock::ScopedLockType l (proc.editLock); cs = proc.cables; }
        int row = 0;
        for (int k = 0; k < kMaxCables; ++k)
        {
            if (! cs[(size_t) k].used() || row >= 8) continue;
            auto r = rowRect (row++);
            const float depth = view.getParam ("cable" + String (k + 1));
            g.setColour (col::forSource (cs[(size_t) k].src)); g.fillRoundedRectangle (r.getX(), r.getCentreY() - 3, 18, 6, 3);
            g.setColour (col::ink); g.setFont (mono (11.5f));
            g.drawText (srcNames()[cs[(size_t) k].src] + String::fromUTF8 (" \xe2\x86\x92 ") + dstNames()[cs[(size_t) k].dst], r.withTrimmedLeft (24).withTrimmedRight (52).toNearestInt(), Justification::centredLeft, true);
            g.drawText ((depth >= 0 ? "" : "-") + String (roundToInt (std::abs (depth) * 100)) + "%", r.withTrimmedRight (16).toNearestInt(), Justification::centredRight);
            g.setColour (col::grey); g.drawText ("x", r.removeFromRight (12).toNearestInt(), Justification::centred);
        }
        if (row == 0)
        {
            g.setColour (col::grey); g.setFont (medium (14.0f));
            g.drawFittedText ("Drag from a coloured jack (here, or luma / hue / motion on the screen) onto any knob or the filter. Right-click an lfo for its rate and shape.",
                              Rectangle<int> (22, 114, getWidth() - 44, 70), Justification::topLeft, 4);
        }
        for (int k = 0; k < 0; ++k)
        {
            auto r = lfoRect (k); const String n (k + 1);
            g.setColour (Colours::white.withAlpha (0.8f)); g.fillRoundedRectangle (r, 7);
            g.setColour (col::forSource (k)); g.fillEllipse (r.getX() + 6, r.getCentreY() - 4, 8, 8);
            g.setColour (col::ink); g.setFont (mono (12.0f));
            const String rate = pb (proc.apvts, ("lfo" + n + "Sync").toRawUTF8()) ? noteNames()[pi (proc.apvts, ("lfo" + n + "Note").toRawUTF8())]
                                                                                 : String (pv (proc.apvts, ("lfo" + n + "Rate").toRawUTF8()), 2) + " hz";
            g.drawText ("lfo " + n + "  " + rate + "  " + choices::lfoShapes[pi (proc.apvts, ("lfo" + n + "Shape").toRawUTF8())] + sDown(), r.withTrimmedLeft (18).toNearestInt(), Justification::centredLeft);
        }
    }
    void mouseDown (const MouseEvent& e) override
    {
        for (int i = 0; i < kJacks; ++i)
            if (jackRect (i).contains (e.position))
            {
                // right-click an lfo for its rate and shape; drag any jack to wire it
                if (e.mods.isPopupMenu() && jackSrc (i) <= SrcLfo2) { lfoMenu (jackSrc (i)); return; }
                view.beginCable (jackSrc (i), e.getEventRelativeTo (&view).getPosition()); cabling = true; return;
            }
        // cable rows: drag sideways for depth, x to remove
        std::array<Cable, kMaxCables> cs; { const SpinLock::ScopedLockType l (proc.editLock); cs = proc.cables; }
        int row = 0;
        for (int k = 0; k < kMaxCables; ++k)
        {
            if (! cs[(size_t) k].used() || row >= 8) continue;
            auto r = rowRect (row++);
            if (! r.contains (e.position)) continue;
            if (e.position.x > r.getRight() - 14 || e.mods.isPopupMenu()) { proc.setCable (k, -1, -1); view.refreshAll(); return; }
            depthSlot = k; depthStart = view.getParam ("cable" + String (k + 1)); depthX = e.position.x;
            if (auto* p = proc.apvts.getParameter ("cable" + String (k + 1))) p->beginChangeGesture();
            return;
        }
    }
    void mouseDrag (const MouseEvent& e) override
    {
        if (cabling) { view.mouseDrag (e.getEventRelativeTo (&view)); return; }
        if (depthSlot >= 0) { view.setParam ("cable" + String (depthSlot + 1), jlimit (-1.0f, 1.0f, depthStart + (e.position.x - depthX) / 200.0f)); repaint(); }
    }
    void mouseUp (const MouseEvent& e) override
    {
        if (cabling) view.mouseUp (e.getEventRelativeTo (&view));
        if (depthSlot >= 0) if (auto* p = proc.apvts.getParameter ("cable" + String (depthSlot + 1))) p->endChangeGesture();
        cabling = false; depthSlot = -1;
    }
    void lfoMenu (int k)
    {
        const String n (k + 1);
        PopupMenu m, rate, shape;
        for (float hz : { 0.05f, 0.1f, 0.25f, 0.5f, 1.0f, 2.0f, 4.0f, 8.0f, 16.0f }) rate.addItem (100 + roundToInt (hz * 100), String (hz) + " hz");
        PopupMenu sync; for (int i = 0; i < noteNames().size(); ++i) sync.addItem (300 + i, noteNames()[i]);
        for (int i = 0; i < choices::lfoShapes.size(); ++i) shape.addItem (5000 + i, choices::lfoShapes[i], true, pi (proc.apvts, ("lfo" + n + "Shape").toRawUTF8()) == i);
        m.addSubMenu ("free rate", rate); m.addSubMenu ("synced to tempo", sync); m.addSubMenu ("shape", shape);
        m.setLookAndFeel (&view.look);
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [this, n] (int r)
        {
            if (r <= 0) return;
            if (r >= 5000) view.setParam ("lfo" + n + "Shape", (float) (r - 5000));
            else if (r >= 300) { view.setParam ("lfo" + n + "Sync", 1); view.setParam ("lfo" + n + "Note", (float) (r - 300)); }
            else { view.setParam ("lfo" + n + "Sync", 0); view.setParam ("lfo" + n + "Rate", (r - 100) / 100.0f); }
            repaint();
        });
    }
private:
    MainView& view; BldProcessor& proc; bool cabling = false; int depthSlot = -1; float depthStart = 0, depthX = 0;
};

// ================================================================ MainView
MainView::MainView (BldProcessor& p) : proc (p)
{
    setLookAndFeel (&look);
    setWantsKeyboardFocus (true);
    screen = std::make_unique<Screen> (*this); steps = std::make_unique<StepsPanel> (*this);
    envelope = std::make_unique<EnvelopePanel> (*this); filter = std::make_unique<FilterPanel> (*this); wiring = std::make_unique<WiringPanel> (*this);
    for (Component* c : std::initializer_list<Component*> { screen.get(), steps.get(), envelope.get(), filter.get(), wiring.get() }) addAndMakeVisible (c);

    using L = BldProcessor;
    struct K { const char* id; const char* label; Colour c; int dst; int link; };
    const K ks[] { { "position", "Position", col::lime, DstPosition, L::LPos }, { "size", "Size", col::white, DstSize, L::LSize },
                   { "density", "Density", col::lime, DstDensity, -1 }, { "spray", "Spray", col::aqua, DstSpray, -1 },
                   { "pitch", "Pitch", col::magenta, DstPitch, L::LPitch }, { "chaos", "Chaos", col::yellow, DstChaos, L::LChaos },
                   { "space", "Space", col::white, DstSpace, L::LSpace } };
    for (auto& k : ks)
    {
        auto* kn = knobs.add (new Knob (proc, k.id, k.label, k.c, k.dst, k.link));
        kn->onCablesChanged = [this] { refreshAll(); };
        addAndMakeVisible (kn);
        const String id (k.id);
        auto sel = [this] { return (size_t) proc.selectedCell.load(); };
        // unlinked: the knob shows and edits the selected cell (offsets on top of the main value)
        if (id == "position")
        {
            kn->cellGet = [this, sel] (float g) { const float v = g + proc.cells[sel()].pos; return v - std::floor (v); };
            kn->cellSet = [this, sel] (float g, float v) { const auto i = sel(); proc.editCells ([i, g, v] (auto& c) { c[i].pos = v - g; }); };
        }
        else if (id == "size")
        {
            kn->cellGet = [this, sel] (float g) { return jlimit (4.0f, 2000.0f, g * std::pow (2.0f, proc.cells[sel()].sizeOct)); };
            kn->cellSet = [this, sel] (float g, float v) { const auto i = sel(); proc.editCells ([i, g, v] (auto& c) { c[i].sizeOct = jlimit (-6.0f, 6.0f, std::log2 (v / jmax (1.0f, g))); }); };
        }
        else if (id == "pitch")
        {
            kn->cellGet = [this, sel] (float g) { return jlimit (-24.0f, 24.0f, g + proc.cells[sel()].pitch); };
            kn->cellSet = [this, sel] (float g, float v) { const auto i = sel(); proc.editCells ([i, g, v] (auto& c) { c[i].pitch = std::round (v - g); }); };
        }
        else if (id == "chaos" || id == "space")
        {
            const bool ch = id == "chaos";
            kn->cellGet = [this, sel, ch] (float g) { return jlimit (0.0f, 1.0f, g + (ch ? proc.cells[sel()].chaos : proc.cells[sel()].space)); };
            kn->cellSet = [this, sel, ch] (float g, float v) { const auto i = sel(); proc.editCells ([i, g, v, ch] (auto& c) { (ch ? c[i].chaos : c[i].space) = v - g; }); };
        }
    }
    knobs[0]->setTooltip ("Where in the sound the grains are taken from. Unlink (the chain) to set it per cell.");
    knobs[1]->setTooltip ("Grain length. Double-click and type 64 ms, or a note value like 1/16 to sync it to the tempo.");
    knobs[2]->setTooltip ("Grains per second. Type 1/16 to sync it to the tempo.");
    knobs[3]->setTooltip ("How far grains scatter around the position.");
    knobs[4]->setTooltip ("Pitch in semitones. Scale lock keeps random pitches in key.");
    knobs[5]->setTooltip ("Randomness: timing, pitch jumps, reverse grains.");
    knobs[6]->setTooltip ("Stereo spread and room.");
    sourceSeg.items = { "audio", "video" }; sourceSeg.on = col::aqua;
    playSeg.items = { "hold", "step", "keys" };
    makeBoard();
    startTimerHz (30);
   #if JUCE_LINUX
    {
        // Linux test hook only: drive the engine without an audio device so the screen can be checked with grains playing
        const auto demo = SystemStats::getEnvironmentVariable ("BLD_DEMO", {});
        if (demo.isNotEmpty())
        {
            if (demo.startsWith ("file:")) proc.loadFile (File (demo.fromFirstOccurrenceOf ("file:", false, false).upToFirstOccurrenceOf ("|", false, false)), false);
            const auto mode = demo.fromLastOccurrenceOf ("|", false, false);
            if (mode == "step") setParam ("mode", 1); else if (mode == "keys") setParam ("mode", 2);
            demoThread = std::make_unique<DemoThread> (proc);
            demoThread->startThread();
        }
    }
    if (SystemStats::getEnvironmentVariable ("BLD_DUMP", {}).isNotEmpty())
        Timer::callAfterDelay (jmax (1500, SystemStats::getEnvironmentVariable ("BLD_SNAPMS", "1500").getIntValue()), [this] { auto img = createComponentSnapshot (getLocalBounds()); FileOutputStream o (File ("/tmp/snap.png")); o.setPosition (0); o.truncate(); PNGImageFormat().writeImageToStream (img, o); });
   #endif
}

MainView::~MainView() { if (demoThread) demoThread->stopThread (2000); stopTimer(); setLookAndFeel (nullptr); }

void MainView::setParam (const String& id, float value)
{
    if (auto* p = proc.apvts.getParameter (id)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (value)); p->endChangeGesture(); }
}
float MainView::getParam (const String& id) const { return proc.apvts.getRawParameterValue (id)->load(); }

void MainView::makeBoard()
{
    // the circuit board behind the glass: copper traces, vias, chips and four soft wires
    board = Image (Image::RGB, W, H, true);
    Graphics g (board);
    ColourGradient bg (Colour (0xfff2f3f5), 0, 0, Colour (0xffe3e6ea), (float) W, (float) H, false);
    g.setGradientFill (bg); g.fillAll();
    Random r (7);
    g.setColour (col::copper.withAlpha (0.35f));
    for (int i = 0; i < 70; ++i)
    {
        float x = (float) r.nextInt (W), y = (float) r.nextInt (H);
        Path t; t.startNewSubPath (x, y);
        for (int k = 0; k < 3; ++k) { if (r.nextBool()) x += (float) (r.nextInt (260) - 130); else y += (float) (r.nextInt (200) - 100); t.lineTo (x, y); }
        g.strokePath (t, PathStrokeType (1.6f));
        g.fillEllipse (x - 4, y - 4, 8, 8);
    }
    for (int i = 0; i < 14; ++i)
    {
        auto c = Rectangle<float> ((float) r.nextInt (W - 80), (float) r.nextInt (H - 40), 40.0f + r.nextInt (70), 18.0f + r.nextInt (30));
        g.setColour (Colour (0xff3a3d44).withAlpha (0.45f)); g.fillRoundedRectangle (c, 3);
        g.setColour (Colour (0xffc0c4ca).withAlpha (0.5f));
        for (float x = c.getX() + 4; x < c.getRight() - 4; x += 6) { g.fillRect (x, c.getY() - 4, 2.0f, 4.0f); g.fillRect (x, c.getBottom(), 2.0f, 4.0f); }
    }
    const Colour wires[] { col::lime, col::magenta, col::aqua, col::blue };
    for (int i = 0; i < 4; ++i)
    {
        Path w; const float y0 = 120.0f + i * 160.0f;
        w.startNewSubPath (-20, y0);
        w.cubicTo (W * 0.3f, y0 + 140 - i * 60, W * 0.6f, y0 - 160 + i * 40, W + 20.0f, y0 + 60);
        g.setColour (wires[i].withAlpha (0.55f)); g.strokePath (w, PathStrokeType (7.0f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (Colours::white.withAlpha (0.35f)); g.strokePath (w, PathStrokeType (2.0f));
    }
    // a blurred copy for the frosted panels (quarter size, box blur, scaled back)
    Image small = board.rescaled (W / 4, H / 4, Graphics::mediumResamplingQuality);
    for (int pass = 0; pass < 3; ++pass)
    {
        Image out (Image::RGB, small.getWidth(), small.getHeight(), false);
        Image::BitmapData s (small, Image::BitmapData::readOnly), d (out, Image::BitmapData::writeOnly);
        for (int y = 0; y < small.getHeight(); ++y)
            for (int x = 0; x < small.getWidth(); ++x)
            {
                int rr = 0, gg = 0, bb = 0, n = 0;
                for (int dy = -2; dy <= 2; ++dy) for (int dx = -2; dx <= 2; ++dx)
                {
                    const int xx = jlimit (0, small.getWidth() - 1, x + dx), yy = jlimit (0, small.getHeight() - 1, y + dy);
                    const auto c = s.getPixelColour (xx, yy); rr += c.getRed(); gg += c.getGreen(); bb += c.getBlue(); ++n;
                }
                d.setPixelColour (x, y, Colour ((uint8) (rr / n), (uint8) (gg / n), (uint8) (bb / n)));
            }
        small = out;
    }
    blurred = small.rescaled (W, H, Graphics::mediumResamplingQuality);
   #if JUCE_LINUX
    if (SystemStats::getEnvironmentVariable ("BLD_DUMP", {}).isNotEmpty())
    { FileOutputStream o (File ("/tmp/blurred.png")); o.setPosition (0); o.truncate(); PNGImageFormat().writeImageToStream (blurred, o); }
   #endif
}

void MainView::resized()
{
    topBar = { 20, 14, (float) W - 40, 50 };
    screenRect = { 24, 74, (float) W - 48, 252 };
    grainPanel = { 24, 338, 690, 196 };
    wiringRect = { 726, 338, (float) W - 750, 196 };
    stepsRect = { 24, 546, 600, 214 };
    envRect = { 636, 546, 238, 214 };
    filterRect = { 886, 546, (float) W - 910, 214 };
    screen->setBounds (screenRect.toNearestInt());
    steps->setBounds (stepsRect.toNearestInt());
    envelope->setBounds (envRect.toNearestInt());
    filter->setBounds (filterRect.toNearestInt());
    wiring->setBounds (wiringRect.toNearestInt());
    const float kw = (grainPanel.getWidth() - 20) / 7.0f;
    for (int i = 0; i < knobs.size(); ++i)
        knobs[i]->setBounds (Rectangle<float> (grainPanel.getX() + 10 + i * kw, grainPanel.getY() + 30, kw, 124).toNearestInt());
    presetBox = { 238, 22, 190, 34 };
    loadBox = { 436, 22, 70, 34 };
    sourceSeg.bounds = { 590, 22, 150, 34 };
    playSeg.bounds = { 800, 22, 186, 34 };
    outBox = { 996, 22, 66, 34 };
    recBox = { (float) W - 92, 22, 68, 34 };
}

std::vector<Rectangle<float>> MainView::chipRects() const
{
    std::vector<Rectangle<float>> r;
    float x = grainPanel.getX() + 22; const float y = grainPanel.getBottom() - 32;
    const auto texts = chipTexts();
    for (auto& t : texts) { const float w = textWidth (mono (12.0f), t) + 20; r.push_back ({ x, y, w, 22 }); x += w + 6; }
    return r;
}

StringArray MainView::chipTexts() const
{
    auto& s = proc.apvts;
    StringArray t;
    t.add ("size " + (pb (s, "sizeSync") ? noteNames()[pi (s, "sizeNote")] : String ("ms")));
    t.add ("density " + (pb (s, "densSync") ? noteNames()[pi (s, "densNote")] : String ("/s")));
    t.add ("scale " + (pi (s, "scale") == 0 ? String ("off") : choices::roots[pi (s, "root")] + " " + scaleNames()[pi (s, "scale")].toLowerCase()));
    t.add ("scan " + String (pv (s, "scan"), 2) + "x");
    t.add ("reverse " + String (roundToInt (pv (s, "reverse") * 100)) + "%");
    t.add (pb (s, "freeze") ? "frozen" : "freeze");
    t.add ("tail " + choices::tails[pi (s, "tail")]);
    t.add ("voices " + String (pi (s, "voices")));
    return t;
}

void MainView::paint (Graphics& g)
{
    g.drawImageAt (board, 0, 0);
    // top bar
    frosted (g, topBar, blurred, { 0, 0 }, 14);
    glyph (g, { 38, 24, 52, 30 });
    g.setColour (col::ink); g.setFont (medium (32.0f));
    g.drawText ("bld", 100, 18, 80, 40, Justification::centredLeft);
    if (proc.isFx) { g.setFont (mono (13.0f)); g.setColour (col::grey); g.drawText ("fx", 156, 30, 30, 20, Justification::centredLeft); }
    g.setColour (col::line); g.fillRect (222.0f, 24.0f, 1.0f, 30.0f);
    auto box = [&] (Rectangle<float> r, const String& t, bool dark = false)
    {
        g.setColour (dark ? col::ink : Colours::white); g.fillRoundedRectangle (r, 8);
        if (! dark) { g.setColour (col::line); g.drawRoundedRectangle (r.reduced (0.5f), 8, 1); }
        g.setColour (dark ? Colours::white : col::ink); g.setFont (mono (14.0f));
        g.drawText (t, r.reduced (12, 0).toNearestInt(), dark ? Justification::centred : Justification::centredLeft);
    };
    box (presetBox, proc.presetName + sDown());
    box (loadBox, "load");
    g.setColour (col::grey); g.setFont (mono (13.0f));
    g.drawText ("source", (int) sourceSeg.bounds.getX() - 62, 22, 58, 34, Justification::centredRight);
    g.drawText ("play", (int) playSeg.bounds.getX() - 48, 22, 44, 34, Justification::centredRight);
    auto src = proc.getSource();
    auto s = sourceSeg; s.selected = (src && src->hasVideo()) ? 1 : 0; if (proc.isFx) { s.items = { "live" }; s.selected = 0; } s.paint (g);
    auto pl = playSeg; pl.selected = pi (proc.apvts, "mode"); pl.paint (g);
    box (outBox, String (getParam ("gain"), 1) + " dB");
    box (recBox, "", true);
    g.setColour (proc.rendering.load() ? col::magenta : col::lime);
    g.fillEllipse (recBox.getX() + 12, recBox.getCentreY() - 4, 8, 8);
    g.setColour (Colours::white); g.setFont (mono (14.0f));
    g.drawText (proc.rendering.load() ? "..." : "rec", recBox.withTrimmedLeft (18).toNearestInt(), Justification::centred);

    // panels
    frosted (g, grainPanel, blurred, { 0, 0 });
    g.setColour (col::ink); g.setFont (bold (21.0f));
    g.drawText ("Grain", (int) grainPanel.getX() + 22, (int) grainPanel.getY() + 6, 200, 28, Justification::centredLeft);
    const auto rects = chipRects(); const auto texts = chipTexts();
    for (int i = 0; i < (int) rects.size(); ++i)
    {
        const bool on = (i == 5 && pb (proc.apvts, "freeze")) || (i == 2 && pi (proc.apvts, "scale") > 0);
        g.setColour (on ? col::lime : Colours::white.withAlpha (0.85f)); g.fillRoundedRectangle (rects[(size_t) i], 6);
        g.setColour (col::line); g.drawRoundedRectangle (rects[(size_t) i].reduced (0.5f), 6, 1);
        g.setColour (col::ink); g.setFont (mono (12.0f)); g.drawText (texts[i], rects[(size_t) i].toNearestInt(), Justification::centred);
    }
    frosted (g, wiringRect, blurred, { 0, 0 });
    frosted (g, stepsRect, blurred, { 0, 0 });
    frosted (g, envRect, blurred, { 0, 0 });
    frosted (g, filterRect, blurred, { 0, 0 });
    // status line + loop chip
    g.setColour (col::ink.withAlpha (0.7f)); g.setFont (mono (13.0f));
    g.drawText (status, 28, H - 34, W - 360, 22, Justification::centredLeft);
    if (proc.lastLoop.existsAsFile())
    {
        loopChip = { (float) W - 330, (float) H - 36, 306, 26 };
        g.setColour (col::ink); g.fillRoundedRectangle (loopChip, 8);
        g.setColour (col::lime); g.fillEllipse (loopChip.getX() + 10, loopChip.getCentreY() - 4, 8, 8);
        g.setColour (Colours::white); g.setFont (mono (12.5f));
        g.drawText ("drag into your DAW: " + proc.lastLoop.getFileNameWithoutExtension(), loopChip.withTrimmedLeft (26).reduced (4, 0).toNearestInt(), Justification::centredLeft, true);
    }
    else loopChip = {};
}

Point<float> MainView::jackPoint (int src) const
{
    if (src >= SrcLuma && src <= SrcMotion) return screen->jack (src - SrcLuma) + screen->getPosition().toFloat();
    return wiring->jackPoint (src) + wiring->getPosition().toFloat();
}

Point<float> MainView::destPoint (int dst, int which) const
{
    for (auto* k : knobs) if (k->dst == dst) return k->connector() + k->getPosition().toFloat() + Point<float> ((float) which * 12.0f - 6.0f, 0);
    if (dst == DstFilterLo || dst == DstFilterHi) return filter->handle (dst == DstFilterLo ? 0 : 1) + filter->getPosition().toFloat();
    const auto rects = chipRects();
    if (dst == DstScan) return { rects[3].getCentreX(), rects[3].getY() };
    if (dst == DstVolume) return { outBox.getCentreX(), outBox.getBottom() };
    return {};
}

void MainView::paintOverChildren (Graphics& g)
{
    // cables: thick coloured leads from jack to knob, with a plug at the knob
    std::array<Cable, kMaxCables> cs; { const SpinLock::ScopedLockType l (proc.editLock); cs = proc.cables; }
    std::array<int, NumDst> seen {};
    auto lead = [&g] (Point<float> a, Point<float> b, Colour c)
    {
        Path p; p.startNewSubPath (a);
        const float sag = jmin (120.0f, a.getDistanceFrom (b) * 0.35f);
        p.cubicTo (a.x, a.y + sag, b.x, b.y - sag - 40, b.x, b.y - 8);
        g.setColour (Colours::black.withAlpha (0.18f)); g.strokePath (p, PathStrokeType (7.5f, PathStrokeType::curved, PathStrokeType::rounded), AffineTransform::translation (0, 3));
        g.setColour (c.darker (0.2f)); g.strokePath (p, PathStrokeType (7.0f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (c); g.strokePath (p, PathStrokeType (5.0f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (Colours::white.withAlpha (0.45f)); g.strokePath (p, PathStrokeType (1.4f), AffineTransform::translation (-1, -1));
        g.setColour (c); g.fillRoundedRectangle (b.x - 8, b.y - 10, 16, 12, 3);
        g.setColour (col::ink); g.drawRoundedRectangle (b.x - 8, b.y - 10, 16, 12, 3, 1.5f);
    };
    for (auto& c : cs)
        if (c.used()) lead (jackPoint (c.src), destPoint (c.dst, seen[(size_t) c.dst]++), col::forSource (c.src));
    if (dragSrc >= 0) lead (jackPoint (dragSrc), dragPos + Point<float> (0, 10), col::forSource (dragSrc));
}

void MainView::beginCable (int src, Point<int> from) { dragSrc = src; dragPos = from.toFloat(); repaint(); }

void MainView::mouseDown (const MouseEvent& e)
{
    const auto p = e.position;
    if (presetBox.contains (p)) { presetMenu(); return; }
    if (loadBox.contains (p)) { loadMenu(); return; }
    if (recBox.contains (p)) { loopMenu(); return; }
    if (outBox.contains (p)) { dragStartOut = getParam ("gain"); outDrag = true; return; }
    const int pm = playSeg.hit (p); if (pm >= 0) { setParam ("mode", (float) pm); return; }
    const int sm = sourceSeg.hit (p);
    if (sm == 1 && ! proc.isFx)
    {
        chooser = std::make_unique<FileChooser> ("Choose a video", File::getSpecialLocation (File::userMoviesDirectory), "*.mp4;*.mov;*.m4v;*.avi;*.wmv");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc) { if (fc.getResult().existsAsFile()) proc.loadFile (fc.getResult()); });
        return;
    }
    if (sm == 0 && ! proc.isFx) { loadMenu(); return; }
    const auto rects = chipRects();
    for (int i = 0; i < (int) rects.size(); ++i) if (rects[(size_t) i].contains (p)) { chipDrag = i; chipStart = p.y; chipValue = i == 3 ? getParam ("scan") : getParam ("reverse"); chipMoved = false; return; }
    if (loopChip.contains (p) && proc.lastLoop.existsAsFile()) { dragLoop = true; return; }
}

void MainView::mouseDrag (const MouseEvent& e)
{
    if (dragSrc >= 0) { dragPos = e.position; repaint(); return; }
    if (outDrag) { setParam ("gain", jlimit (-36.0f, 12.0f, dragStartOut + (e.mouseDownPosition.y - e.position.y) * 0.15f)); repaint(); return; }
    if (chipDrag == 3 || chipDrag == 4)
    {
        // scan and reverse: drag up/down
        if (std::abs (e.position.y - chipStart) > 3) chipMoved = true;
        if (chipMoved) { const float d = (chipStart - e.position.y) * (chipDrag == 3 ? 0.01f : 0.005f); setParam (chipDrag == 3 ? "scan" : "reverse", chipValue + d); repaint(); }
        return;
    }
    if (dragLoop && e.getDistanceFromDragStart() > 6)
    {
        dragLoop = false;
        performExternalDragDropOfFiles ({ proc.lastLoop.getFullPathName() }, false, this);
    }
}

void MainView::mouseUp (const MouseEvent& e)
{
    if (dragSrc >= 0)
    {
        // which destination is under the cable end?
        int dst = -1;
        for (auto* k : knobs) if (k->getBounds().toFloat().expanded (6).contains (e.position)) dst = k->dst;
        if (filterRect.contains (e.position))
        {
            const auto lp = e.position - filter->getPosition().toFloat();
            dst = filter->handle (0).getDistanceFrom (lp) < filter->handle (1).getDistanceFrom (lp) ? DstFilterLo : DstFilterHi;
        }
        const auto rects = chipRects();
        if (rects[3].expanded (6).contains (e.position)) dst = DstScan;
        if (outBox.expanded (6).contains (e.position)) dst = DstVolume;
        if (dst >= 0)
        {
            int slot = -1;
            for (int k = 0; k < kMaxCables; ++k) if (proc.cables[(size_t) k].src == dragSrc && proc.cables[(size_t) k].dst == dst) slot = -2;
            if (slot == -1) for (int k = 0; k < kMaxCables; ++k) if (! proc.cables[(size_t) k].used()) { slot = k; break; }
            if (slot >= 0) { proc.setCable (slot, dragSrc, dst); setParam ("cable" + String (slot + 1), 0.5f); status = srcNames()[dragSrc] + sArrow() + dstNames()[dst] + ": drag its row in Wiring for depth"; }
            else if (slot == -1) status = "All 8 cables are in use: remove one in Wiring";
        }
        dragSrc = -1; refreshAll();
        return;
    }
    if (chipDrag >= 0 && ! chipMoved) chipMenu (chipDrag);
    chipDrag = -1; outDrag = false; dragLoop = false;
}

void MainView::mouseMove (const MouseEvent& e)
{
    const bool hand = presetBox.contains (e.position) || recBox.contains (e.position) || loadBox.contains (e.position) || loopChip.contains (e.position);
    setMouseCursor (hand ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
}

void MainView::chipMenu (int which)
{
    PopupMenu m;
    auto& s = proc.apvts;
    auto addNotes = [&] (int base, int current, bool syncOn, const String& freeLabel)
    {
        m.addItem (base + 99, freeLabel, true, ! syncOn);
        m.addSeparator();
        for (int i = 0; i < noteNames().size(); ++i) m.addItem (base + i, noteNames()[i], true, syncOn && current == i);
    };
    if (which == 0) addNotes (100, pi (s, "sizeNote"), pb (s, "sizeSync"), "milliseconds (size knob)");
    else if (which == 1) addNotes (300, pi (s, "densNote"), pb (s, "densSync"), "per second (density knob)");
    else if (which == 2)
    {
        PopupMenu roots; for (int i = 0; i < 12; ++i) roots.addItem (600 + i, choices::roots[i], true, pi (s, "root") == i);
        for (int i = 0; i < scaleNames().size(); ++i) m.addItem (500 + i, scaleNames()[i].toLowerCase(), true, pi (s, "scale") == i);
        m.addSeparator(); m.addSubMenu ("root", roots);
    }
    else if (which == 3) { for (float v : { -2.0f, -1.0f, -0.5f, -0.25f, 0.0f, 0.25f, 0.5f, 1.0f, 2.0f }) m.addItem (700 + roundToInt ((v + 2) * 100), String (v, 2) + "x" + (v == 1 ? "  (plays it in time)" : v == 0 ? "  (still)" : ""), true); }
    else if (which == 4) { for (int v : { 0, 10, 25, 50, 75, 100 }) m.addItem (1200 + v, String (v) + "%", true, roundToInt (getParam ("reverse") * 100) == v); }
    else if (which == 5) { setParam ("freeze", pb (s, "freeze") ? 0.0f : 1.0f); repaint(); return; }
    else if (which == 6) { for (int i = 0; i < choices::tails.size(); ++i) m.addItem (1400 + i, choices::tails[i] + (i == 0 ? "  (tails overlap)" : i == 1 ? "  (old tails dip on a new note)" : "  (a new note cuts the old one)"), true, pi (s, "tail") == i); }
    else if (which == 7) { for (int v = 1; v <= 8; ++v) m.addItem (1500 + v, String (v) + (v == 1 ? " (mono)" : ""), true, pi (s, "voices") == v); }
    m.setLookAndFeel (&look);
    const auto rects = chipRects();
    m.showMenuAsync (PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (rects[(size_t) which].toNearestInt())), [this] (int r)
    {
        if (r <= 0) return;
        if (r >= 100 && r < 300) { if (r == 199) setParam ("sizeSync", 0); else { setParam ("sizeSync", 1); setParam ("sizeNote", (float) (r - 100)); } }
        else if (r >= 300 && r < 500) { if (r == 399) setParam ("densSync", 0); else { setParam ("densSync", 1); setParam ("densNote", (float) (r - 300)); } }
        else if (r >= 500 && r < 600) setParam ("scale", (float) (r - 500));
        else if (r >= 600 && r < 700) setParam ("root", (float) (r - 600));
        else if (r >= 700 && r < 1200) setParam ("scan", (r - 700) / 100.0f - 2.0f);
        else if (r >= 1200 && r < 1400) setParam ("reverse", (r - 1200) / 100.0f);
        else if (r >= 1400 && r < 1500) setParam ("tail", (float) (r - 1400));
        else if (r >= 1500) setParam ("voices", (float) (r - 1500));
        refreshAll();
    });
}

void MainView::presetMenu()
{
    PopupMenu m;
    std::map<String, PopupMenu> cats; StringArray order;
    const auto& fp = factoryPresets();
    for (int i = 0; i < (int) fp.size(); ++i)
    {
        const String c (fp[(size_t) i].category);
        if (! order.contains (c)) order.add (c);
        cats[c].addItem (i + 1, fp[(size_t) i].name, true, proc.getCurrentProgram() == i && proc.presetName == fp[(size_t) i].name);
    }
    for (auto& c : order) m.addSubMenu (c, cats[c]);
    PopupMenu user;
    auto files = BldProcessor::userFolder ("Presets").findChildFiles (File::findFiles, false, "*.bld"); files.sort();
    for (int i = 0; i < files.size(); ++i) user.addItem (1000 + i, files[i].getFileNameWithoutExtension());
    if (files.isEmpty()) user.addItem (999, "nothing saved yet", false);
    m.addSeparator(); m.addSubMenu ("user", user);
    m.addItem (900, "save as...");
    m.setLookAndFeel (&look);
    m.showMenuAsync (PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (presetBox.toNearestInt())), [this, files] (int r)
    {
        if (r <= 0) return;
        if (r == 900)
        {
            auto* w = new AlertWindow ("Save preset", "Name", MessageBoxIconType::NoIcon, this);
            w->setLookAndFeel (&look);
            w->addTextEditor ("n", proc.presetName == "init" ? String ("my sound") : proc.presetName + " 2");
            w->addButton ("Save", 1, KeyPress (KeyPress::returnKey)); w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
            w->enterModalState (true, ModalCallbackFunction::create ([this, w] (int res)
            { if (res == 1 && w->getTextEditorContents ("n").trim().isNotEmpty()) { proc.saveUserPreset (w->getTextEditorContents ("n").trim()); status = "Saved under user"; } }), true);
            return;
        }
        if (r >= 1000) { proc.loadUserPreset (files[r - 1000]); return; }
        proc.setCurrentProgram (r - 1);
    });
}

void MainView::loadMenu()
{
    if (proc.isFx) { status = "BLD FX granulates the track it's on. For samples and video, use BLD."; repaint(); return; }
    PopupMenu m, lib;
    std::map<String, PopupMenu> kinds;
    for (auto& l : library()) kinds[l.kind].addItem (2000 + (int) (&l - library().data()), l.name);
    for (auto& k : kinds) lib.addSubMenu (k.first, k.second);
    m.addItem (1, "audio or video file...");
    m.addSubMenu ("library", lib);
    m.setLookAndFeel (&look);
    m.showMenuAsync (PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (loadBox.toNearestInt())), [this] (int r)
    {
        if (r == 1)
        {
            chooser = std::make_unique<FileChooser> ("Choose audio or video", File::getSpecialLocation (File::userMusicDirectory),
                                                     "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.m4a;*.mp4;*.mov;*.m4v;*.avi;*.wmv");
            chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc) { if (fc.getResult().existsAsFile()) proc.loadFile (fc.getResult()); });
        }
        else if (r >= 2000) { proc.loadLibrary (library()[(size_t) (r - 2000)].id); status = "Library: " + String (library()[(size_t) (r - 2000)].name); }
    });
}

void MainView::loopMenu()
{
    if (proc.rendering.load()) return;
    PopupMenu m;
    for (int b : { 1, 2, 4, 8 }) m.addItem (b, "record a " + String (b) + (b == 1 ? " bar" : " bars") + " loop at " + String (roundToInt (proc.hostBpm())) + " bpm");
    m.addSeparator();
    m.addItem (100, "open the loops folder");
    m.setLookAndFeel (&look);
    m.showMenuAsync (PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (recBox.toNearestInt())), [this] (int r)
    {
        if (r == 100) { BldProcessor::userFolder ("Loops").startAsProcess(); return; }
        if (r <= 0) return;
        status = "Recording the loop...";
        Component::SafePointer<MainView> safe (this);   // made out here: MSVC can't take `this` in a nested init-capture
        proc.renderLoop (r, [sp = safe] (File f, String err)
        {
            if (sp == nullptr) return;
            sp->status = f.existsAsFile() ? "Loop ready: drag the black chip into your DAW (it loops without a gap)" : err;
            sp->repaint();
        });
        repaint();
    });
}

void MainView::filesDropped (const StringArray& files, int, int)
{
    for (auto& f : files) { proc.loadFile (File (f)); break; }
}

bool MainView::keyPressed (const KeyPress& k)
{
    // arrows pick the cell to edit; space toggles it
    const int sel = proc.selectedCell.load();
    if (k == KeyPress::rightKey) { proc.selectedCell = jmin (kMaxCells - 1, sel + 1); steps->page = proc.selectedCell / 16; refreshAll(); return true; }
    if (k == KeyPress::leftKey) { proc.selectedCell = jmax (0, sel - 1); steps->page = proc.selectedCell / 16; refreshAll(); return true; }
    if (k == KeyPress::spaceKey) { proc.editCells ([sel] (auto& c) { c[(size_t) sel].on = ! c[(size_t) sel].on; }); refreshAll(); return true; }
    return false;
}

void MainView::refreshAll()
{
    repaint();
    for (auto* k : knobs) k->repaint();
    steps->repaint(); wiring->repaint(); envelope->repaint(); filter->repaint(); screen->repaint();
}

void MainView::timerCallback()
{
    if (proc.statusSerial.load() != lastStatus) { lastStatus = proc.statusSerial.load(); status = proc.status; repaint(); }
    if (proc.presetSerial.load() != lastPresetSerial || proc.sourceSerial.load() != lastSourceSerial || proc.cellSerial.load() != lastCellSerial)
    {
        lastPresetSerial = proc.presetSerial.load(); lastSourceSerial = proc.sourceSerial.load(); lastCellSerial = proc.cellSerial.load();
        refreshAll();
    }
    // keys mode: the cell you just played is the one the knobs edit (no clicking its box)
    const int mode = pi (proc.apvts, "mode");
    if (mode == ModeKeys && proc.engine.noteSerial != lastNoteSerial)
    {
        lastNoteSerial = proc.engine.noteSerial;
        proc.selectedCell = proc.engine.lastCell.load();
        steps->page = proc.selectedCell / 16;
        for (auto* k : knobs) k->repaint();
    }
    screen->repaint();
    if (mode == ModeStep || mode == ModeKeys) steps->repaint();
    wiring->repaint();
    filter->repaint();
    // knobs show live modulation
    bool anyCable = false; for (auto& c : proc.cables) anyCable |= c.used();
    if (anyCable) for (auto* k : knobs) k->repaint();
    repaint (topBar.toNearestInt());
}
} // namespace bld::ui
