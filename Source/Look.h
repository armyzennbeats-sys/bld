// BLD look: Lab White ground, frosted panels over a circuit board, Acid Lime / Aqua / Hot Magenta
// knobs, Space Grotesk for words, JetBrains Mono for values.
#pragma once
#include <juce_gui_extra/juce_gui_extra.h>
#include "BinaryData.h"

namespace bld::ui
{
using namespace juce;

namespace col
{
    const Colour lab { 0xffeceef0 }, ink { 0xff111214 }, lime { 0xffc6ff00 }, aqua { 0xff2fd5c9 }, magenta { 0xffff2e88 },
                 pcb { 0xff1d7a4a }, copper { 0xffe0a040 }, yellow { 0xfff5c400 }, white { 0xffffffff }, grey { 0xff6b7078 },
                 line { 0xffd6d9de }, screen { 0xff15302b }, screenLine { 0xff2a4a44 }, blue { 0xff3a5bd9 }, orange { 0xffff8a3d };
    // one colour per modulation source, so a cable says where it comes from
    inline Colour forSource (int s)
    {
        static const Colour c[] { Colour (0xff3a5bd9), Colour (0xff8a5cf6), Colour (0xffff8a3d), Colour (0xffe0a040), Colour (0xff6b7078),
                                  Colour (0xffb0b4bb), lime, magenta, aqua, Colour (0xfff5c400) };
        return c[jlimit (0, 9, s)];
    }
}

struct Fonts
{
    Typeface::Ptr bold = Typeface::createSystemTypefaceFor (BinaryData::SpaceGroteskBold_ttf, BinaryData::SpaceGroteskBold_ttfSize);
    Typeface::Ptr medium = Typeface::createSystemTypefaceFor (BinaryData::SpaceGroteskMedium_ttf, BinaryData::SpaceGroteskMedium_ttfSize);
    Typeface::Ptr mono = Typeface::createSystemTypefaceFor (BinaryData::JetBrainsMonoRegular_ttf, BinaryData::JetBrainsMonoRegular_ttfSize);
    Font b (float h) const { return Font (FontOptions (bold).withHeight (h)); }
    Font m (float h) const { return Font (FontOptions (medium).withHeight (h)); }
    Font mono_ (float h) const { return Font (FontOptions (mono).withHeight (h)); }
    static Fonts& get() { static Fonts f; return f; }
};
inline Font bold (float h) { return Fonts::get().b (h); }
inline Font medium (float h) { return Fonts::get().m (h); }
inline Font mono (float h) { return Fonts::get().mono_ (h); }
// UTF-8 symbols used in labels
inline String sDot() { return String::fromUTF8 ("  \xc2\xb7  "); }
inline String sArrow() { return String::fromUTF8 ("  \xe2\x86\x92  "); }
inline String sDown() { return String::fromUTF8 ("  \xe2\x96\xbe"); }
inline float textWidth (const Font& f, const String& t) { return GlyphArrangement::getStringWidth (f, t); }

class Look : public LookAndFeel_V4
{
public:
    Look()
    {
        setColour (PopupMenu::backgroundColourId, col::white);
        setColour (PopupMenu::textColourId, col::ink);
        setColour (PopupMenu::highlightedBackgroundColourId, col::lime);
        setColour (PopupMenu::highlightedTextColourId, col::ink);
        setColour (TooltipWindow::backgroundColourId, col::ink);
        setColour (TooltipWindow::textColourId, col::white);
        setColour (TextEditor::backgroundColourId, col::white);
        setColour (TextEditor::textColourId, col::ink);
        setColour (TextEditor::highlightColourId, col::lime);
        setColour (TextEditor::outlineColourId, col::line);
        setColour (TextEditor::focusedOutlineColourId, col::ink);
        setColour (CaretComponent::caretColourId, col::ink);
        setColour (AlertWindow::backgroundColourId, col::lab);
        setColour (AlertWindow::textColourId, col::ink);
        setColour (AlertWindow::outlineColourId, col::line);
        setColour (TextButton::buttonColourId, col::white);
        setColour (TextButton::textColourOffId, col::ink);
        setColour (ListBox::backgroundColourId, col::white);
        setColour (ComboBox::backgroundColourId, col::white);
        setColour (ComboBox::textColourId, col::ink);
        setColour (ComboBox::outlineColourId, col::line);
        setColour (ComboBox::arrowColourId, col::ink);
        setColour (Label::textColourId, col::ink);
    }
    Typeface::Ptr getTypefaceForFont (const Font& f) override { return f.isBold() ? Fonts::get().bold : Fonts::get().medium; }
    Font getPopupMenuFont() override { return mono (14.0f); }
    Font getTextButtonFont (TextButton&, int h) override { return mono (jmin (15.0f, h * 0.48f)); }
    Font getAlertWindowMessageFont() override { return medium (15.0f); }
    Font getComboBoxFont (ComboBox&) override { return mono (14.0f); }
    void drawPopupMenuBackground (Graphics& g, int w, int h) override
    {
        g.fillAll (col::white);
        g.setColour (col::line); g.drawRect (0, 0, w, h, 1);
    }
    void drawButtonBackground (Graphics& g, Button& b, const Colour& c, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        g.setColour ((b.getToggleState() ? col::lime : c).brighter (down ? 0.05f : 0.0f).darker (over ? 0.04f : 0.0f));
        g.fillRoundedRectangle (r, 7);
        g.setColour (col::line.darker (0.1f)); g.drawRoundedRectangle (r, 7, 1);
    }
};

// ---------------------------------------------------------------- drawing helpers
// a frosted glass panel: blurred board behind it, then milky white, a bright edge and a soft shadow
inline void frosted (Graphics& g, Rectangle<float> r, const Image& blurred, Point<int> origin, float radius = 16)
{
    { // shadow
        DropShadow ds (Colours::black.withAlpha (0.10f), 18, { 0, 6 });
        Path p; p.addRoundedRectangle (r, radius); ds.drawForPath (g, p);
    }
    Graphics::ScopedSaveState ss (g);
    Path p; p.addRoundedRectangle (r, radius);
    g.reduceClipRegion (p);
    g.setOpacity (1.0f); // drawImage uses the current colour's alpha, which the shadow left at 10%
    if (blurred.isValid()) g.drawImageAt (blurred, origin.x, origin.y);
    g.setColour (Colours::white.withAlpha (0.62f)); g.fillPath (p);
    g.setColour (Colours::white.withAlpha (0.9f)); g.strokePath (p, PathStrokeType (1.5f));
}

// the BLD glyph: B (lime), L (aqua), D (magenta), joined by a wire with three solder dots
inline void glyph (Graphics& g, Rectangle<float> r, bool dark = false)
{
    const float h = r.getHeight(), u = h / 10.0f, x = r.getX(), y = r.getY();
    // B: two bowls
    g.setColour (col::lime);
    g.fillRect (x, y, u * 1.2f, h);
    Path b; b.addRoundedRectangle (x, y, u * 3.0f, h * 0.5f, h * 0.25f, h * 0.25f, false, true, false, true);
    b.addRoundedRectangle (x, y + h * 0.5f, u * 3.2f, h * 0.5f, h * 0.25f, h * 0.25f, false, true, false, true);
    g.fillPath (b);
    // L
    g.setColour (col::aqua);
    g.fillRect (x + u * 3.4f, y, u * 1.4f, h);
    g.fillRect (x + u * 3.4f, y + h - u * 2.2f, u * 3.4f, u * 2.2f);
    // D
    g.setColour (col::magenta);
    Path d; d.addRoundedRectangle (x + u * 5.4f, y, u * 4.8f, h, h * 0.5f, h * 0.5f, false, true, false, true);
    g.fillPath (d);
    g.setColour (col::magenta.darker (0.25f)); g.fillRect (x + u * 5.4f, y + h - u * 2.2f, u * 1.2f, u * 2.2f);
    // the wire
    const Colour ink = dark ? col::white : col::ink;
    g.setColour (ink);
    const float wy = y + h * 0.5f;
    g.fillRect (x + u * 0.55f, y, u * 0.28f, h);
    g.drawLine (x + u * 0.7f, wy, x + u * 8.6f, wy, u * 0.3f);
    g.drawLine (x + u * 4.3f, wy, x + u * 4.3f, y + h * 0.78f, u * 0.3f);
    for (auto px : { std::pair<float, float> { x + u * 0.7f, wy }, { x + u * 8.6f, wy }, { x + u * 4.3f, y + h * 0.78f } })
        g.fillEllipse (px.first - u * 0.45f, px.second - u * 0.45f, u * 0.9f, u * 0.9f);
}

// a segmented pill (audio | video, hold | step | keys)
struct Segments
{
    StringArray items; int selected = 0; Colour on = col::lime;
    Rectangle<float> bounds;
    void paint (Graphics& g) const
    {
        auto r = bounds;
        g.setColour (col::white); g.fillRoundedRectangle (r, 8);
        g.setColour (col::line); g.drawRoundedRectangle (r.reduced (0.5f), 8, 1);
        const float w = r.getWidth() / jmax (1, items.size());
        for (int i = 0; i < items.size(); ++i)
        {
            auto c = Rectangle<float> (r.getX() + i * w, r.getY(), w, r.getHeight());
            if (i == selected) { g.setColour (on); g.fillRoundedRectangle (c.reduced (1.5f), 6.5f); }
            g.setColour (col::ink); g.setFont (mono (14.0f));
            g.drawText (items[i], c, Justification::centred);
        }
    }
    int hit (Point<float> p) const
    {
        if (! bounds.contains (p)) return -1;
        return jlimit (0, items.size() - 1, (int) ((p.x - bounds.getX()) / (bounds.getWidth() / jmax (1, items.size()))));
    }
};
} // namespace bld::ui
