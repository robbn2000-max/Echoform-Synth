#include "UiComponents.h"
#include "Wavetable.h"

namespace ef
{
// ================================================================= Theme (vintage lab)
namespace Theme
{
juce::String upper (const juce::String& t)
{
    return t.toUpperCase().replace (juce::String::fromUTF8 ("\xc3\xa4"), juce::String::fromUTF8 ("\xc3\x84"))
                          .replace (juce::String::fromUTF8 ("\xc3\xb6"), juce::String::fromUTF8 ("\xc3\x96"))
                          .replace (juce::String::fromUTF8 ("\xc3\xbc"), juce::String::fromUTF8 ("\xc3\x9c"));
}

void rivet (juce::Graphics& g, juce::Point<float> c, float rad)
{
    auto e = juce::Rectangle<float> (rad * 2, rad * 2).withCentre (c);
    g.setColour (Colours::ink); g.fillEllipse (e.expanded (0.8f));
    g.setColour (Colours::panelHi.brighter (0.25f)); g.fillEllipse (e);
    g.setColour (Colours::shadow); g.fillEllipse (e.withTrimmedLeft (rad * 0.7f).withTrimmedTop (rad * 0.7f));   // hard cel shadow
    g.setColour (Colours::cream.withAlpha (0.8f)); g.fillEllipse (e.getX() + rad * 0.45f, e.getY() + rad * 0.45f, rad * 0.55f, rad * 0.55f);
}

void metalPanel (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour base, bool rivets)
{
    r = r.reduced (1.0f);
    const float cr = 6.0f;
    // ink outline + cast shadow (hard edge, like painted cels)
    g.setColour (Colours::ink.withAlpha (0.55f)); g.fillRoundedRectangle (r.translated (3.0f, 3.0f), cr);
    g.setColour (Colours::ink); g.fillRoundedRectangle (r, cr);
    auto in = r.reduced (1.6f);
    g.setColour (base); g.fillRoundedRectangle (in, cr - 1);
    // shadow band bottom/right, highlight band top/left
    {
        juce::Graphics::ScopedSaveState ss (g);
        juce::Path clip; clip.addRoundedRectangle (in, cr - 1); g.reduceClipRegion (clip);
        g.setColour (base.darker (0.35f));
        g.fillRect (in.withTop (in.getBottom() - 6.0f));
        g.fillRect (in.withLeft (in.getRight() - 4.0f));
        g.setColour (base.brighter (0.22f));
        g.fillRect (in.withHeight (2.0f));
        g.fillRect (in.withWidth (2.0f));
        // faint brushed streaks (hand-painted texture)
        juce::Random rnd ((juce::int64) (r.getX() * 7 + r.getY() * 13 + r.getWidth()));
        for (int i = 0; i < (int) (in.getHeight() / 9); ++i)
        {
            const float y = in.getY() + 4 + rnd.nextFloat() * (in.getHeight() - 8);
            const float x = in.getX() + rnd.nextFloat() * in.getWidth() * 0.7f;
            g.setColour ((rnd.nextBool() ? base.brighter (0.08f) : base.darker (0.08f)).withAlpha (0.6f));
            g.fillRect (x, y, 20.0f + rnd.nextFloat() * in.getWidth() * 0.3f, 1.0f);
        }
    }
    if (rivets && r.getWidth() > 40 && r.getHeight() > 40)
    {
        const float d = 7.5f;
        rivet (g, { r.getX() + d, r.getY() + d }, 2.6f);
        rivet (g, { r.getRight() - d, r.getY() + d }, 2.6f);
        rivet (g, { r.getX() + d, r.getBottom() - d }, 2.6f);
        rivet (g, { r.getRight() - d, r.getBottom() - d }, 2.6f);
    }
}

void labelPlate (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& text, juce::Colour lamp)
{
    g.setFont (juce::FontOptions (12.5f, juce::Font::bold));
    const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), upper (text));
    auto plate = r.withWidth (std::min (r.getWidth(), tw + 34.0f));
    g.setColour (Colours::ink); g.fillRoundedRectangle (plate.translated (2, 2), 3.0f);
    g.setColour (Colours::ink); g.fillRoundedRectangle (plate, 3.0f);
    auto in = plate.reduced (1.4f);
    g.setColour (Colours::cream); g.fillRoundedRectangle (in, 2.5f);
    g.setColour (Colours::cream.darker (0.25f)); g.fillRect (in.withTop (in.getBottom() - 3.0f));
    // indicator lamp
    auto lampR = juce::Rectangle<float> (9, 9).withCentre ({ in.getX() + 10, in.getCentreY() });
    g.setColour (Colours::ink); g.fillEllipse (lampR.expanded (1.2f));
    g.setColour (lamp); g.fillEllipse (lampR);
    g.setColour (juce::Colours::white.withAlpha (0.7f)); g.fillEllipse (lampR.getX() + 2, lampR.getY() + 1.6f, 3, 3);
    g.setColour (Colours::ink);
    g.drawText (upper (text), in.withTrimmedLeft (19).toNearestInt(), juce::Justification::centredLeft, false);
}

juce::Rectangle<float> crt (juce::Graphics& g, juce::Rectangle<float> r)
{
    // bezel
    g.setColour (Colours::ink); g.fillRoundedRectangle (r, 7.0f);
    auto bez = r.reduced (1.5f);
    g.setColour (juce::Colour (0xff2b3533)); g.fillRoundedRectangle (bez, 6.0f);
    g.setColour (juce::Colour (0xff3e4a47)); g.fillRoundedRectangle (bez.withHeight (bez.getHeight() * 0.45f), 6.0f);
    auto glass = bez.reduced (std::min (5.0f, bez.getHeight() * 0.08f));
    g.setColour (Colours::ink); g.fillRoundedRectangle (glass.expanded (1.0f), 9.0f);
    juce::ColourGradient gr (Colours::glass.brighter (0.25f), glass.getCentreX(), glass.getCentreY(),
                             Colours::glass.darker (0.6f), glass.getX(), glass.getY(), true);
    g.setGradientFill (gr); g.fillRoundedRectangle (glass, 9.0f);
    // faint graticule
    g.setColour (Colours::phosphor.withAlpha (0.07f));
    for (float x = glass.getX() + 20; x < glass.getRight(); x += 20) g.fillRect (x, glass.getY() + 3, 1.0f, glass.getHeight() - 6);
    for (float y = glass.getY() + 16; y < glass.getBottom(); y += 16) g.fillRect (glass.getX() + 3, y, glass.getWidth() - 6, 1.0f);
    return glass;
}

void crtOverlay (juce::Graphics& g, juce::Rectangle<float> glass)
{
    juce::Graphics::ScopedSaveState ss (g);
    juce::Path clip; clip.addRoundedRectangle (glass, 9.0f); g.reduceClipRegion (clip);
    g.setColour (juce::Colours::black.withAlpha (0.18f));
    for (float y = glass.getY(); y < glass.getBottom(); y += 3.0f) g.fillRect (glass.getX(), y, glass.getWidth(), 1.0f);
    juce::ColourGradient v (juce::Colours::transparentBlack, glass.getCentreX(), glass.getCentreY(),
                            juce::Colours::black.withAlpha (0.45f), glass.getX(), glass.getY(), true);
    g.setGradientFill (v); g.fillRect (glass);
    // painted reflection (two hard-edged strokes, typical of 80s cels)
    g.setColour (juce::Colours::white.withAlpha (0.035f));
    juce::Path refl;
    refl.addQuadrilateral (glass.getX() + glass.getWidth() * 0.06f, glass.getY(), glass.getX() + glass.getWidth() * 0.16f, glass.getY(),
                           glass.getX() + glass.getWidth() * 0.02f, glass.getBottom(), glass.getX() - glass.getWidth() * 0.08f, glass.getBottom());
    g.fillPath (refl);
}

void glowPath (juce::Graphics& g, const juce::Path& p, juce::Colour c, float w)
{
    g.setColour (c.withAlpha (0.12f)); g.strokePath (p, juce::PathStrokeType (w * 4.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (c.withAlpha (0.25f)); g.strokePath (p, juce::PathStrokeType (w * 2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (c.brighter (0.3f)); g.strokePath (p, juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// microscope view: round cells with wobbly membranes, granular cytoplasm and a nucleus
void cells (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, int seed, int count)
{
    juce::Graphics::ScopedSaveState ss (g);
    juce::Path clip; clip.addRoundedRectangle (r, 8.0f); g.reduceClipRegion (clip);
    juce::Random rnd (seed);
    const float base = std::min (r.getWidth(), r.getHeight());
    for (int i = 0; i < count; ++i)
    {
        const float rad = base * (0.16f + rnd.nextFloat() * 0.22f);
        const juce::Point<float> ctr (r.getX() + rnd.nextFloat() * r.getWidth(), r.getY() + rnd.nextFloat() * r.getHeight());
        juce::Path m;
        const int pts = 28; const float ph1 = rnd.nextFloat() * 6.28f, ph2 = rnd.nextFloat() * 6.28f;
        for (int k = 0; k <= pts; ++k)
        {
            const float a = 6.2831853f * k / pts;
            const float rr = rad * (1.0f + 0.08f * std::sin (3 * a + ph1) + 0.05f * std::sin (5 * a + ph2));
            const juce::Point<float> q (ctr.x + std::cos (a) * rr * 1.1f, ctr.y + std::sin (a) * rr * 0.9f);
            if (k == 0) m.startNewSubPath (q); else m.lineTo (q);
        }
        m.closeSubPath();
        g.setColour (c.withAlpha (0.10f)); g.fillPath (m);
        g.setColour (c.withAlpha (0.55f)); g.strokePath (m, juce::PathStrokeType (1.3f));
        g.setColour (c.withAlpha (0.18f)); g.strokePath (m, juce::PathStrokeType (4.0f));
        for (int k = 0; k < 7; ++k)
        {
            const float a = rnd.nextFloat() * 6.28f, d = rnd.nextFloat() * rad * 0.75f;
            g.setColour (c.withAlpha (0.35f));
            g.fillEllipse (ctr.x + std::cos (a) * d - 1, ctr.y + std::sin (a) * d - 1, 2.0f, 2.0f);
        }
        const auto nuc = juce::Rectangle<float> (rad * 0.62f, rad * 0.5f).withCentre (ctr.translated (rad * 0.12f, -rad * 0.08f));
        g.setColour (c.withAlpha (0.35f)); g.fillEllipse (nuc);
        g.setColour (c.withAlpha (0.8f)); g.drawEllipse (nuc, 1.1f);
        g.setColour (c.brighter (0.4f)); g.fillEllipse (juce::Rectangle<float> (rad * 0.16f, rad * 0.16f).withCentre (nuc.getCentre().translated (rad * 0.08f, 0)));
    }
}

void coiledCable (juce::Graphics& g, juce::Point<float> a, juce::Point<float> b, juce::Colour c, float radius)
{
    const float len = a.getDistanceFrom (b);
    if (len < 4) return;
    const auto dir = (b - a) / len; const juce::Point<float> nrm (-dir.y, dir.x);
    juce::Path p;
    const int turns = (int) (len / (radius * 1.4f));
    for (int i = 0; i <= turns * 16; ++i)
    {
        const float t = (float) i / (float) (turns * 16);
        const float ang = t * (float) turns * 6.2831853f;
        const auto q = a + dir * (t * len + std::cos (ang) * radius * 0.6f) + nrm * (std::sin (ang) * radius);
        if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
    }
    g.setColour (Colours::ink); g.strokePath (p, juce::PathStrokeType (3.6f));
    g.setColour (c); g.strokePath (p, juce::PathStrokeType (2.0f));
    g.setColour (c.brighter (0.5f).withAlpha (0.6f)); g.strokePath (p, juce::PathStrokeType (0.7f));
}
} // namespace Theme

// ================================================================= LookAndFeel
EfLookAndFeel::EfLookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, Colours::bg);
    setColour (juce::Label::textColourId, Colours::text);
    setColour (juce::ComboBox::backgroundColourId, Colours::slot);
    setColour (juce::ComboBox::textColourId, Colours::text);
    setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::ComboBox::arrowColourId, Colours::dim);
    setColour (juce::PopupMenu::backgroundColourId, Colours::shadow);
    setColour (juce::PopupMenu::textColourId, Colours::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Colours::synth);
    setColour (juce::PopupMenu::highlightedTextColourId, Colours::ink);
    setColour (juce::TextButton::buttonColourId, Colours::panelHi);
    setColour (juce::TextButton::textColourOffId, Colours::text);
    setColour (juce::TextButton::textColourOnId, Colours::ink);
    setColour (juce::Slider::textBoxTextColourId, Colours::text);
    setColour (juce::TooltipWindow::backgroundColourId, Colours::panelHi);
    setColour (juce::TooltipWindow::textColourId, Colours::text);
    setColour (juce::TabbedButtonBar::tabTextColourId, Colours::dim);
    setColour (juce::TabbedButtonBar::frontTextColourId, Colours::text);
    setColour (juce::MidiKeyboardComponent::whiteNoteColourId, juce::Colour (0xffe9e0c4));
    setColour (juce::MidiKeyboardComponent::blackNoteColourId, juce::Colour (0xff1b1f1d));
    setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, Colours::synth.withAlpha (0.7f));
    setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, Colours::synth.withAlpha (0.3f));
    setColour (juce::AlertWindow::backgroundColourId, Colours::panel);
    setColour (juce::AlertWindow::textColourId, Colours::text);
}

void EfLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s)
{
    auto accent = s.findColour (juce::Slider::rotarySliderFillColourId);
    auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
    const float r = std::min (b.getWidth(), b.getHeight()) * 0.5f;
    const auto c = b.getCentre();
    const float ang = a0 + pos * (a1 - a0);
    // scale ticks printed on the panel
    g.setColour (Colours::ink.withAlpha (0.7f));
    for (int i = 0; i <= 10; ++i)
    {
        const float a = a0 + (a1 - a0) * i / 10.0f;
        g.drawLine ({ c.getPointOnCircumference (r - 1.0f, a), c.getPointOnCircumference (r - (i % 5 == 0 ? 5.0f : 3.5f), a) }, i % 5 == 0 ? 1.6f : 1.0f);
    }
    // value arc: a lit lamp-coloured band
    const bool bipolar = s.getMinimum() < 0 && s.getMaximum() > 0;
    const float from = bipolar ? (a0 + a1) * 0.5f : a0;
    juce::Path val; val.addCentredArc (c.x, c.y, r - 7.5f, r - 7.5f, 0, std::min (from, ang), std::max (from, ang), true);
    g.setColour (Colours::ink); g.strokePath (val, juce::PathStrokeType (4.6f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
    g.setColour (accent); g.strokePath (val, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
    // bakelite knob: metal skirt, dark cap, hard cel highlight
    const float kr = r * 0.62f;
    auto skirt = juce::Rectangle<float> (kr * 2.2f, kr * 2.2f).withCentre (c);
    g.setColour (Colours::ink); g.fillEllipse (skirt.expanded (1.3f).translated (1.5f, 2.0f));
    g.setColour (Colours::ink); g.fillEllipse (skirt.expanded (1.3f));
    g.setColour (Colours::panelHi.brighter (0.3f)); g.fillEllipse (skirt);
    g.setColour (Colours::panelHi.darker (0.2f)); g.fillEllipse (skirt.withTrimmedTop (skirt.getHeight() * 0.5f).withTrimmedBottom (-0.01f));
    auto cap = juce::Rectangle<float> (kr * 1.7f, kr * 1.7f).withCentre (c);
    g.setColour (Colours::ink); g.fillEllipse (cap.expanded (1.0f));
    g.setColour (juce::Colour (0xff23211e)); g.fillEllipse (cap);
    {
        juce::Graphics::ScopedSaveState ss (g);
        juce::Path cl; cl.addEllipse (cap); g.reduceClipRegion (cl);
        g.setColour (juce::Colour (0xff47423a));
        g.fillEllipse (cap.translated (-cap.getWidth() * 0.18f, -cap.getHeight() * 0.22f).reduced (cap.getWidth() * 0.12f));
        g.setColour (juce::Colour (0xff23211e));
        g.fillEllipse (cap.translated (-cap.getWidth() * 0.05f, -cap.getHeight() * 0.07f).reduced (cap.getWidth() * 0.12f));
    }
    // pointer: cream painted line
    g.setColour (Colours::cream);
    g.drawLine ({ c.getPointOnCircumference (kr * 0.25f, ang), c.getPointOnCircumference (kr * 1.05f, ang) }, 2.4f);
}

void EfLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& col, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = b.getToggleState();
    auto c = on ? b.findColour (juce::TextButton::buttonOnColourId) : col;
    if (over && ! down) c = c.brighter (0.08f);
    const float press = down || on ? 1.5f : 0.0f;
    g.setColour (Colours::ink); g.fillRoundedRectangle (r.translated (0, 2.5f), 5.0f);           // cast shadow
    auto body = r.translated (0, press).withTrimmedBottom (2.5f);
    g.setColour (Colours::ink); g.fillRoundedRectangle (body, 5.0f);
    auto in = body.reduced (1.4f);
    g.setColour (c); g.fillRoundedRectangle (in, 4.0f);
    g.setColour (c.darker (0.3f)); g.fillRoundedRectangle (in.withTop (in.getBottom() - 4.0f), 3.0f);
    g.setColour (c.brighter (0.25f)); g.fillRect (in.reduced (4.0f, 0).withHeight (1.6f).translated (0, 1.0f));
}

void EfLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (2.0f);
    auto accent = b.findColour (juce::ToggleButton::tickColourId);
    const bool on = b.getToggleState();
    g.setColour (Colours::ink); g.fillRoundedRectangle (r, 5.0f);
    auto in = r.reduced (1.4f);
    g.setColour (Colours::panelHi.brighter (over ? 0.1f : 0.0f)); g.fillRoundedRectangle (in, 4.0f);
    g.setColour (Colours::panelHi.darker (0.35f)); g.fillRoundedRectangle (in.withTop (in.getBottom() - 3.0f), 3.0f);
    // pilot lamp
    auto lamp = juce::Rectangle<float> (11, 11).withCentre ({ in.getX() + 11, in.getCentreY() });
    if (on) { g.setColour (accent.withAlpha (0.35f)); g.fillEllipse (lamp.expanded (4)); }
    g.setColour (Colours::ink); g.fillEllipse (lamp.expanded (1.3f));
    g.setColour (on ? accent : accent.darker (0.85f).withSaturation (0.3f)); g.fillEllipse (lamp);
    g.setColour (juce::Colours::white.withAlpha (on ? 0.8f : 0.25f)); g.fillEllipse (lamp.getX() + 2.5f, lamp.getY() + 2, 3.5f, 3.5f);
    g.setColour (on ? Colours::cream : Colours::dim);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    // the lamp shows the state, so the label carries only the name
    g.drawFittedText (b.getButtonText(), in.withTrimmedLeft (18).toNearestInt(), juce::Justification::centred, 1, 0.8f);
}

void EfLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h);
    g.setColour (Colours::ink); g.fillRoundedRectangle (r, 4.0f);
    auto in = r.reduced (1.4f);
    g.setColour (box.findColour (juce::ComboBox::backgroundColourId)); g.fillRoundedRectangle (in, 3.0f);
    g.setColour (juce::Colours::black.withAlpha (0.35f)); g.fillRect (in.withHeight (2.5f));   // recessed slot
    // arrow on a small cream key
    auto key = juce::Rectangle<float> (in.getRight() - 20, in.getY() + 3, 17, in.getHeight() - 6);
    g.setColour (Colours::cream.darker (0.1f)); g.fillRoundedRectangle (key, 2.5f);
    juce::Path p; const float cx = key.getCentreX(), cy = key.getCentreY();
    p.addTriangle (cx - 4, cy - 2, cx + 4, cy - 2, cx, cy + 3);
    g.setColour (Colours::ink); g.fillPath (p);
}

void EfLookAndFeel::drawProgressBar (juce::Graphics& g, juce::ProgressBar&, int w, int h, double progress, const juce::String& text)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h);
    g.setColour (Colours::ink); g.fillRoundedRectangle (r, 4.0f);
    auto in = r.reduced (1.5f);
    g.setColour (Colours::glass); g.fillRoundedRectangle (in, 3.0f);
    if (progress >= 0)
    {
        auto f = in.withWidth (in.getWidth() * (float) juce::jlimit (0.0, 1.0, progress));
        g.setColour (Colours::phosphor.withAlpha (0.75f)); g.fillRoundedRectangle (f, 3.0f);
        g.setColour (juce::Colours::black.withAlpha (0.25f));
        for (float x = f.getX() + 6; x < f.getRight(); x += 8) g.fillRect (x, f.getY(), 2.0f, f.getHeight());   // segmented like an old meter
    }
    g.setColour (Colours::cream); g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.drawText (text, 0, 0, w, h, juce::Justification::centred);
}

// ================================================================= ParamControl
ParamControl::ParamControl (juce::AudioProcessorValueTreeState& s, const ParamDef& d, juce::Colour a)
    : def (d), accent (a), state (s)
{
    auto* param = s.getParameter (d.id);
    setTooltip (T (d.name));
    if (d.type == PType::Choice)
    {
        combo = std::make_unique<juce::ComboBox>();
        combo->addItemList (choicesFor (d), 1);
        addAndMakeVisible (*combo);
        ca = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (s, d.id, *combo);
    }
    else if (d.type == PType::Bool)
    {
        toggle = std::make_unique<juce::ToggleButton> (T (d.shortName));
        toggle->setColour (juce::ToggleButton::tickColourId, accent);
        addAndMakeVisible (*toggle);
        ba = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, d.id, *toggle);
    }
    else
    {
        slider = std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox);
        slider->setColour (juce::Slider::rotarySliderFillColourId, accent);
        slider->setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
        slider->setVelocityBasedMode (false);
        slider->setMouseDragSensitivity (220);
        slider->setTooltip (T (d.name));
        addAndMakeVisible (*slider);
        sa = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, d.id, *slider);
        slider->setDoubleClickReturnValue (true, d.def);
        slider->onValueChange = [this] { updateValueText(); };
        valueLabel.setJustificationType (juce::Justification::centred);
        valueLabel.setFont (juce::FontOptions (11.0f));
        valueLabel.setColour (juce::Label::textColourId, Colours::dim);
        valueLabel.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (valueLabel);
        updateValueText();
    }
    juce::ignoreUnused (param);
}

void ParamControl::updateValueText()
{
    if (slider == nullptr) return;
    if (auto* p = state.getParameter (def.id)) valueLabel.setText (p->getCurrentValueAsText(), juce::dontSendNotification);
}

void ParamControl::paint (juce::Graphics& g)
{
    if (compact) return;
    g.setColour (Colours::cream);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    if (slider != nullptr) g.drawText (Theme::upper (T (def.shortName)), 0, getHeight() - 30, getWidth(), 14, juce::Justification::centred);
    else if (combo != nullptr) g.drawText (Theme::upper (T (def.shortName)), 0, 6, getWidth(), 14, juce::Justification::centred);
}

void ParamControl::resized()
{
    auto r = getLocalBounds();
    if (compact)
    {
        if (combo != nullptr) combo->setBounds (r);
        if (toggle != nullptr) toggle->setBounds (r);
        if (slider != nullptr) slider->setBounds (r);
        return;
    }
    if (slider != nullptr)
    {
        valueLabel.setBounds (r.removeFromBottom (15));
        r.removeFromBottom (15);
        slider->setBounds (r.reduced (6, 2));
    }
    else if (combo != nullptr) combo->setBounds (r.withTrimmedTop (24).withHeight (24).reduced (4, 0));
    else if (toggle != nullptr) toggle->setBounds (r.withSizeKeepingCentre (r.getWidth() - 8, 26));
}

// ================================================================= Section
Section::Section (const juce::String& t, juce::Colour a, juce::AudioProcessorValueTreeState& s,
                  std::initializer_list<const char*> ids, juce::Component* h, int hh)
    : title (t), accent (a), header (h), headerHeight (hh)
{
    for (auto* id : ids)
    {
        if (juce::String (id) == "|") { breaks.add (controls.size()); continue; }
        if (auto* d = findDef (id)) addAndMakeVisible (controls.add (new ParamControl (s, *d, accent)));
    }
    if (header != nullptr) addAndMakeVisible (header);
}

void Section::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    Theme::metalPanel (g, r, Colours::panel);
    Theme::labelPlate (g, { 16.0f, 6.0f, r.getWidth() - 40.0f, 19.0f }, title, accent);
}

void Section::resized()
{
    auto r = getLocalBounds().reduced (8).withTrimmedTop (22);
    if (header != nullptr) header->setBounds (r.removeFromTop (headerHeight).reduced (4, 2));
    const int cellW = 72, cellH = 84;
    int x = r.getX(), y = r.getY();
    for (int i = 0; i < controls.size(); ++i)
    {
        auto* c = controls[i];
        const int w = c->isWide() ? cellW * 3 / 2 : cellW;
        if ((x + w > r.getRight() || breaks.contains (i)) && x > r.getX()) { x = r.getX(); y += cellH; }
        c->setBounds (x, y, w, c->def.type == PType::Float || c->def.type == PType::Int ? cellH : cellH);
        x += w;
    }
}

// ================================================================= WavePreview
WavePreview::WavePreview (juce::AudioProcessorValueTreeState& s, const char* waveId, const char* noiseId, juce::Colour c, const char* prefix,
                          std::function<const Wavetable* (int)> resolver)
    : wave (s.getRawParameterValue (waveId)), noise (s.getRawParameterValue (noiseId)), colour (c), getTable (std::move (resolver))
{
    if (prefix != nullptr)
    {
        const juce::String px (prefix);
        type = s.getRawParameterValue (px + "Type"); table = s.getRawParameterValue (px + "Table");
        warpMode = s.getRawParameterValue (px + "WarpMode"); warp = s.getRawParameterValue (px + "Warp");
    }
    startTimerHz (15);
}

void WavePreview::timerCallback()
{
    float sig = wave->load() * 1000.0f + noise->load() * 100.0f;
    if (type != nullptr) sig += type->load() * 7.0f + table->load() * 13.0f + warpMode->load() * 17.0f + warp->load() * 19.0f;
    if (sig != lastSig) { lastSig = sig; repaint(); }
}

void WavePreview::paint (juce::Graphics& g)
{
    auto r = Theme::crt (g, getLocalBounds().toFloat());
    const float w = juce::jlimit (0.0f, 1.0f, wave->load()) * 4.0f;
    const int seg = std::min (3, (int) w); const float fr = w - seg;
    auto shape = [&] (float t)
    {
        auto sine = std::sin (kTwoPi * t);
        auto tri  = t < 0.25f ? 4 * t : (t < 0.75f ? 2 - 4 * t : 4 * t - 4);
        float t2 = t + 0.5f; if (t2 >= 1) t2 -= 1; auto saw = 2 * t2 - 1;
        auto pulse = [t] (float pw) { return t < pw ? 1.0f : -1.0f; };
        switch (seg) { case 0: return sine * (1 - fr) + tri * fr; case 1: return tri * (1 - fr) + saw * fr;
                       case 2: return saw * (1 - fr) + pulse (0.5f) * fr; default: return pulse (0.5f - 0.42f * fr); }
    };
    juce::Path p; juce::Random rnd (42);
    const float n = noise->load();
    const Wavetable* wt = (type != nullptr && type->load() > 0.5f && getTable) ? getTable ((int) table->load()) : nullptr;
    const int wm = warpMode != nullptr ? (int) warpMode->load() : 0;
    const float wa = warp != nullptr ? warp->load() : 0.0f;
    for (int i = 0; i <= 200; ++i)
    {
        float t = std::fmod (i / 100.0f, 1.0f);
        if (wm > 0) t = warpPhase (t, wm, wa);
        const float base = wt != nullptr ? wt->lookup (t, wave->load(), 0) : shape (t);
        float v = base * (1 - n) + (rnd.nextFloat() * 2 - 1) * n;
        const float px = r.getX() + 6 + (r.getWidth() - 12) * i / 200.0f;
        const float py = r.getCentreY() - v * (r.getHeight() * 0.38f);
        if (i == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
    }
    Theme::glowPath (g, p, Colours::phosphor);
    Theme::crtOverlay (g, r);
}

// ================================================================= EnvelopeView
EnvelopeView::EnvelopeView (juce::AudioProcessorValueTreeState& s, juce::StringArray ids, juce::Colour c) : colour (c)
{
    for (int i = 0; i < 4; ++i) p[i] = s.getRawParameterValue (ids[i]);
    startTimerHz (15);
}

void EnvelopeView::timerCallback()
{
    bool changed = false;
    for (int i = 0; i < 4; ++i) if (p[i]->load() != last[i]) { last[i] = p[i]->load(); changed = true; }
    if (changed) repaint();
}

void EnvelopeView::paint (juce::Graphics& g)
{
    const auto glass = Theme::crt (g, getLocalBounds().toFloat());
    auto r = glass.reduced (6, 6);
    const float a = std::sqrt (p[0]->load()), d = std::sqrt (p[1]->load()), s = p[2]->load(), rel = std::sqrt (p[3]->load());
    const float total = a + d + 0.8f + rel;
    auto X = [&] (float t) { return r.getX() + r.getWidth() * t / total; };
    auto Y = [&] (float v) { return r.getBottom() - r.getHeight() * v; };
    juce::Path path; path.startNewSubPath (X (0), Y (0));
    path.lineTo (X (a), Y (1));
    for (int i = 1; i <= 20; ++i) { const float t = i / 20.0f; path.lineTo (X (a + d * t), Y (s + (1 - s) * std::exp (-4.6f * t))); }
    path.lineTo (X (a + d + 0.8f), Y (s));
    for (int i = 1; i <= 20; ++i) { const float t = i / 20.0f; path.lineTo (X (a + d + 0.8f + rel * t), Y (s * std::exp (-6.9f * t))); }
    juce::Path fill (path); fill.lineTo (X (total), Y (0)); fill.closeSubPath();
    g.setColour (Colours::phosphor.withAlpha (0.12f)); g.fillPath (fill);
    Theme::glowPath (g, path, Colours::phosphor);
    Theme::crtOverlay (g, glass);
}

// ================================================================= WaveformView
void WaveformView::buildPeaks (const float* const* data, int channels, int len)
{
    peaks.clear();
    const int cols = 600;
    if (len <= 0) { repaint(); return; }
    for (int c = 0; c < cols; ++c)
    {
        const int a = (int) ((juce::int64) c * len / cols), b = std::max (a + 1, (int) ((juce::int64) (c + 1) * len / cols));
        float lo = 0, hi = 0;
        for (int ch = 0; ch < channels; ++ch)
            for (int i = a; i < b && i < len; ++i) { lo = std::min (lo, data[ch][i]); hi = std::max (hi, data[ch][i]); }
        peaks.push_back ({ lo, hi });
    }
    repaint();
}

void WaveformView::setAudio (const juce::AudioBuffer<float>* b, const juce::String& cap)
{
    caption = cap;
    if (b == nullptr) { peaks.clear(); repaint(); return; }
    buildPeaks (b->getArrayOfReadPointers(), b->getNumChannels(), b->getNumSamples());
}

void WaveformView::setAudioMono (const std::vector<float>& m, const juce::String& cap)
{
    caption = cap;
    const float* p = m.data();
    buildPeaks (&p, 1, (int) m.size());
}

void WaveformView::paint (juce::Graphics& g)
{
    auto r = Theme::crt (g, getLocalBounds().toFloat());
    if (peaks.empty())
    {
        Theme::cells (g, r, Colours::phosphor.withAlpha (0.5f), 7, 9);
        g.setColour (Colours::glass.withAlpha (0.65f)); g.fillRoundedRectangle (r.reduced (r.getWidth() * 0.12f, r.getHeight() * 0.2f), 6.0f);
        g.setColour (Colours::phosphor); g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        g.drawFittedText (emptyText, r.toNearestInt().reduced (30), juce::Justification::centred, 6);
        Theme::crtOverlay (g, r);
        return;
    }
    auto area = r.reduced (4, 14);
    const float mid = area.getCentreY(), hh = area.getHeight() * 0.5f;
    // dim outside start/end
    float s0 = 0, s1 = 1;
    for (auto& m : markers)
    {
        if (m.label == "S") s0 = m.param->convertFrom0to1 (m.param->getValue());
        if (m.label == "E") s1 = m.param->convertFrom0to1 (m.param->getValue());
    }
    g.setColour (colour.withAlpha (0.85f));
    const float colW = area.getWidth() / (float) peaks.size();
    for (size_t i = 0; i < peaks.size(); ++i)
    {
        const float rel = (float) i / (float) peaks.size();
        g.setColour (rel < std::min (s0, s1) || rel > std::max (s0, s1) ? colour.withAlpha (0.25f) : colour.withAlpha (0.85f));
        const float x = area.getX() + i * colW;
        g.fillRect (x, mid - peaks[i].second * hh, std::max (1.0f, colW - 0.3f), std::max (1.0f, (peaks[i].second - peaks[i].first) * hh));
    }
    for (auto& m : markers)
    {
        const float v = m.param->convertFrom0to1 (m.param->getValue());
        const float x = area.getX() + v * area.getWidth();
        g.setColour (m.colour); g.drawLine (x, r.getY() + 2, x, r.getBottom() - 2, 2.0f);
        g.fillRoundedRectangle (x - 9, r.getY() + 1, 18, 13, 3);
        g.setColour (juce::Colours::black); g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText (m.label, (int) x - 9, (int) r.getY() + 1, 18, 13, juce::Justification::centred);
    }
    g.setColour (juce::Colours::white.withAlpha (0.8f));
    for (auto p : positions) { const float x = area.getX() + p * area.getWidth(); g.drawLine (x, area.getY(), x, area.getBottom(), 1.2f); }
    g.setColour (Colours::phosphor.withAlpha (0.8f)); g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.drawText (caption, r.toNearestInt().reduced (10, 4), juce::Justification::bottomLeft);
    Theme::crtOverlay (g, r);
}

void WaveformView::mouseDown (const juce::MouseEvent& e)
{
    if (peaks.empty()) { if (onEmptyClick) onEmptyClick(); return; }
    dragging = -1; float best = 12.0f;
    auto area = getLocalBounds().toFloat().reduced (4, 14);
    for (size_t i = 0; i < markers.size(); ++i)
    {
        const float x = area.getX() + markers[i].param->convertFrom0to1 (markers[i].param->getValue()) * area.getWidth();
        if (std::abs (x - (float) e.x) < best) { best = std::abs (x - (float) e.x); dragging = (int) i; }
    }
    if (dragging >= 0) markers[(size_t) dragging].param->beginChangeGesture();
}

void WaveformView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging < 0) return;
    auto area = getLocalBounds().toFloat().reduced (4, 14);
    const float v = juce::jlimit (0.0f, 1.0f, ((float) e.x - area.getX()) / area.getWidth());
    auto* p = markers[(size_t) dragging].param;
    p->setValueNotifyingHost (p->convertTo0to1 (v));
    repaint();
}

void WaveformView::mouseUp (const juce::MouseEvent&)
{
    if (dragging >= 0) markers[(size_t) dragging].param->endChangeGesture();
    dragging = -1;
}
} // namespace ef
