#include "UiComponents.h"
#include <map>
#include "Wavetable.h"
#include "BinaryData.h"

namespace ef
{
// ================================================================= Theme (80s anime tech console)
namespace Theme
{
juce::String upper (const juce::String& t)
{
    return t.toUpperCase().replace (juce::String::fromUTF8 ("\xc3\xa4"), juce::String::fromUTF8 ("\xc3\x84"))
                          .replace (juce::String::fromUTF8 ("\xc3\xb6"), juce::String::fromUTF8 ("\xc3\x96"))
                          .replace (juce::String::fromUTF8 ("\xc3\xbc"), juce::String::fromUTF8 ("\xc3\x9c"));
}

// phillips screw head, countersunk in the plastic
void rivet (juce::Graphics& g, juce::Point<float> c, float rad)
{
    auto e = juce::Rectangle<float> (rad * 2, rad * 2).withCentre (c);
    g.setColour (Colours::panelLo.darker (0.25f)); g.fillEllipse (e.expanded (1.2f));
    juce::ColourGradient gr (juce::Colour (0xffe9e6df), e.getX(), e.getY(), juce::Colour (0xff8d8a84), e.getRight(), e.getBottom(), false);
    g.setGradientFill (gr); g.fillEllipse (e);
    g.setColour (Colours::ink.withAlpha (0.8f)); g.drawEllipse (e, 0.7f);
    g.setColour (Colours::ink.withAlpha (0.75f));
    const float s = rad * 0.62f;
    g.drawLine (c.x - s, c.y - s * 0.35f, c.x + s, c.y + s * 0.35f, 1.0f);
    g.drawLine (c.x - s * 0.35f, c.y + s, c.x + s * 0.35f, c.y - s, 1.0f);
}

juce::Font browser (float size, bool bold) { return juce::Font (juce::FontOptions ("CELL Browser", size, bold ? juce::Font::bold : juce::Font::plain)); }
juce::Font mono (float size) { return juce::Font (juce::FontOptions ("CELL Mono", size, juce::Font::plain)); }

void grain (juce::Graphics& g, juce::Rectangle<float> r, float alpha)
{
    static const juce::Image tile = []
    {
        juce::Image im (juce::Image::ARGB, 128, 128, true);
        juce::Random rnd (1234);
        for (int y = 0; y < 128; ++y)
            for (int x = 0; x < 128; ++x)
            {
                const float v = rnd.nextFloat();
                if (v < 0.30f) im.setPixelAt (x, y, juce::Colours::black.withAlpha (0.25f + rnd.nextFloat() * 0.5f));
                else if (v > 0.72f) im.setPixelAt (x, y, juce::Colours::white.withAlpha (0.2f + rnd.nextFloat() * 0.5f));
            }
        return im;
    }();
    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (r.toNearestInt());
    g.setFillType (juce::FillType (tile, juce::AffineTransform()).transformed (juce::AffineTransform()));
    g.setOpacity (alpha);
    g.fillRect (r);
}

void grime (juce::Graphics& g, juce::Rectangle<float> r, float alpha, int seed)
{
    static const juce::Image tile = []
    {
        const int n = 384;
        juce::Image im (juce::Image::ARGB, n, n, true);
        juce::Graphics t (im);
        juce::Random rnd (4711);
        // smudges: soft blotches of darker paint
        for (int i = 0; i < 26; ++i)
        {
            const float x = rnd.nextFloat() * n, y = rnd.nextFloat() * n, rad = 12.0f + rnd.nextFloat() * 40.0f;
            juce::ColourGradient sg (juce::Colour (0xff3a3226).withAlpha (0.10f + rnd.nextFloat() * 0.08f), x, y, juce::Colours::transparentBlack, x + rad, y, true);
            t.setGradientFill (sg); t.fillEllipse (x - rad, y - rad * 0.7f, rad * 2, rad * 1.4f);
        }
        // dust specks
        for (int i = 0; i < 900; ++i)
        {
            const float x = rnd.nextFloat() * n, y = rnd.nextFloat() * n, sz = 0.6f + rnd.nextFloat() * rnd.nextFloat() * 2.2f;
            t.setColour ((rnd.nextFloat() < 0.75f ? juce::Colour (0xff1f1a14) : juce::Colour (0xfffff6e0)).withAlpha (0.25f + rnd.nextFloat() * 0.45f));
            t.fillEllipse (x, y, sz, sz);
        }
        // fine scratches
        for (int i = 0; i < 60; ++i)
        {
            const float x = rnd.nextFloat() * n, y = rnd.nextFloat() * n, len = 6.0f + rnd.nextFloat() * 30.0f, a = rnd.nextFloat() * 6.28f;
            juce::Path sc; sc.startNewSubPath (x, y);
            sc.quadraticTo (x + std::cos (a) * len * 0.5f + rnd.nextFloat() * 3, y + std::sin (a) * len * 0.5f, x + std::cos (a) * len, y + std::sin (a) * len);
            t.setColour ((rnd.nextBool() ? juce::Colour (0xfffff8e8) : juce::Colour (0xff2a241c)).withAlpha (0.18f + rnd.nextFloat() * 0.2f));
            t.strokePath (sc, juce::PathStrokeType (0.5f + rnd.nextFloat() * 0.5f));
        }
        return im;
    }();
    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (r.toNearestInt());
    const float ox = (float) ((seed * 97) % 384), oy = (float) ((seed * 53) % 384);
    g.setFillType (juce::FillType (tile, juce::AffineTransform::translation (r.getX() - ox, r.getY() - oy)));
    g.setOpacity (alpha);
    g.fillRect (r);
}

void hatch (juce::Graphics& g, const juce::Path& area, juce::Colour c, float spacing)
{
    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (area);
    const auto b = area.getBounds();
    g.setColour (c);
    for (float x = b.getX() - b.getHeight(); x < b.getRight(); x += spacing)
        g.drawLine (x, b.getBottom(), x + b.getHeight(), b.getY(), 0.7f);
}

void vents (juce::Graphics& g, juce::Rectangle<float> r, int slots)
{
    const float sw = r.getWidth() / (float) slots;
    for (int i = 0; i < slots; ++i)
    {
        auto s = juce::Rectangle<float> (r.getX() + i * sw + sw * 0.25f, r.getY(), sw * 0.5f, r.getHeight());
        g.setColour (Colours::panelHi); g.fillRoundedRectangle (s.translated (0.6f, 0.8f), s.getWidth() * 0.5f);
        g.setColour (Colours::ink.withAlpha (0.75f)); g.fillRoundedRectangle (s, s.getWidth() * 0.5f);
    }
}

void lcdWindow (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (Colours::panelHi); g.fillRoundedRectangle (r.translated (0, 1.0f), 2.5f);
    g.setColour (Colours::ink); g.fillRoundedRectangle (r, 2.5f);
    auto in = r.reduced (1.3f);
    juce::ColourGradient gr (Colours::lcd.brighter (0.08f), in.getX(), in.getY(), Colours::lcd.darker (0.12f), in.getX(), in.getBottom(), false);
    g.setGradientFill (gr); g.fillRoundedRectangle (in, 1.5f);
    g.setColour (Colours::lcdInk.withAlpha (0.18f)); g.fillRect (in.withHeight (1.5f));   // inner shadow of the bezel
}

void led (juce::Graphics& g, juce::Point<float> c, float rad, juce::Colour col, bool on)
{
    auto e = juce::Rectangle<float> (rad * 2, rad * 2).withCentre (c);
    if (on) { g.setColour (col.withAlpha (0.25f)); g.fillEllipse (e.expanded (rad * 1.1f)); g.setColour (col.withAlpha (0.35f)); g.fillEllipse (e.expanded (rad * 0.5f)); }
    g.setColour (juce::Colour (0xffb9b5ab)); g.fillEllipse (e.expanded (1.6f));   // chrome bezel
    g.setColour (Colours::ink); g.fillEllipse (e.expanded (0.6f));
    g.setColour (on ? col : col.darker (0.75f).withSaturation (0.45f)); g.fillEllipse (e);
    g.setColour (juce::Colours::white.withAlpha (on ? 0.85f : 0.3f));
    g.fillEllipse (e.getX() + rad * 0.45f, e.getY() + rad * 0.35f, rad * 0.7f, rad * 0.6f);
}

void stripes (juce::Graphics& g, juce::Rectangle<float> r, std::initializer_list<juce::Colour> cols)
{
    const float h = r.getHeight() / (float) cols.size();
    float y = r.getY();
    for (auto c : cols) { g.setColour (c); g.fillRect (r.getX(), y, r.getWidth(), h - 1.0f); y += h; }
}

// moulded console face: cream plastic with a raised rim, cel-shaded light and shadow,
// a violet-tinted ambient shadow, grain and corner screws (like the hand-painted consoles of 80s anime)
void metalPanel (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour base, bool screws)
{
    r = r.reduced (1.0f);
    const float cr = 7.0f;
    const auto shade = base.interpolatedWith (ambient, 0.42f);                        // shadows pick up the petrol of the room
    const auto light = base.interpolatedWith (juce::Colour (0xfffff8ea), 0.55f);
    // soft + hard drop shadow on the wall
    g.setColour (Colours::wallLo.darker (0.5f).withAlpha (0.18f)); g.fillRoundedRectangle (r.translated (4.0f, 6.0f).expanded (1.5f), cr + 2);
    g.setColour (Colours::wallLo.darker (0.5f).withAlpha (0.30f)); g.fillRoundedRectangle (r.translated (2.0f, 3.0f), cr);
    g.setColour (Colours::ink.interpolatedWith (ambient, 0.35f)); g.fillRoundedRectangle (r, cr);
    // raised rim
    auto rim = r.reduced (1.4f);
    juce::ColourGradient rg (light, rim.getX(), rim.getY(), shade, rim.getRight(), rim.getBottom(), false);
    rg.addColour (0.45, base);
    g.setGradientFill (rg); g.fillRoundedRectangle (rim, cr - 1);
    {
        // chipped paint along the rim, as on a well-used lab console
        juce::Graphics::ScopedSaveState ss (g);
        juce::Path clip; clip.addRoundedRectangle (rim, cr - 1); g.reduceClipRegion (clip);
        juce::Random rnd ((juce::int64) (r.getWidth() * 31 + r.getHeight()));
        const int chips = (int) ((rim.getWidth() + rim.getHeight()) / 70.0f);
        for (int i = 0; i < chips; ++i)
        {
            const bool horiz = rnd.nextBool();
            const float t = rnd.nextFloat();
            const float x = horiz ? rim.getX() + t * rim.getWidth() : (rnd.nextBool() ? rim.getX() + 1 : rim.getRight() - 4);
            const float y = horiz ? (rnd.nextBool() ? rim.getY() + 1 : rim.getBottom() - 4) : rim.getY() + t * rim.getHeight();
            g.setColour (Colours::panelLo.darker (0.35f).withAlpha (0.55f));
            g.fillEllipse (x, y, 2.0f + rnd.nextFloat() * 4.0f, 1.5f + rnd.nextFloat() * 2.0f);
        }
    }
    // face, set slightly lower than the rim
    auto face = rim.reduced (3.5f);
    g.setColour (shade.withAlpha (0.7f)); g.fillRoundedRectangle (face.translated (-0.8f, -0.8f), cr - 2);   // groove
    g.setColour (light.withAlpha (0.9f)); g.fillRoundedRectangle (face.translated (0.8f, 0.8f), cr - 2);
    juce::ColourGradient fg (base.brighter (0.07f), face.getX(), face.getY(), base.darker (0.05f), face.getX() + face.getWidth() * 0.3f, face.getBottom(), false);
    g.setGradientFill (fg); g.fillRoundedRectangle (face, cr - 2);
    {
        juce::Graphics::ScopedSaveState ss (g);
        juce::Path clip; clip.addRoundedRectangle (face, cr - 2); g.reduceClipRegion (clip);
        // hard-edged cel shadow along the bottom and right
        g.setColour (shade.withAlpha (0.35f));
        juce::Path cel;
        cel.startNewSubPath (face.getX(), face.getBottom());
        cel.lineTo (face.getX() + 14.0f, face.getBottom() - 9.0f);
        cel.lineTo (face.getRight() - 9.0f, face.getBottom() - 9.0f);
        cel.lineTo (face.getRight() - 9.0f, face.getY() + 14.0f);
        cel.lineTo (face.getRight(), face.getY());
        cel.lineTo (face.getRight(), face.getBottom());
        cel.closeSubPath();
        g.fillPath (cel);
        hatch (g, cel, shade.darker (0.3f).withAlpha (0.16f), 3.5f);
        // ambient grime towards the bottom
        juce::ColourGradient soil (juce::Colours::transparentBlack, 0, face.getY() + face.getHeight() * 0.55f,
                                    ambient.darker (0.4f).withAlpha (0.14f), 0, face.getBottom(), false);
        g.setGradientFill (soil); g.fillRect (face);
        // painted specular strokes in the top-left corner
        g.setColour (juce::Colours::white.withAlpha (0.28f));
        juce::Path sp;
        sp.addQuadrilateral (face.getX() + 10, face.getY(), face.getX() + 26, face.getY(), face.getX(), face.getY() + 26, face.getX(), face.getY() + 10);
        sp.addQuadrilateral (face.getX() + 32, face.getY(), face.getX() + 37, face.getY(), face.getX(), face.getY() + 37, face.getX(), face.getY() + 32);
        g.fillPath (sp);
        g.setColour (juce::Colours::white.withAlpha (0.6f));
        g.fillRect (face.withHeight (1.2f).withTrimmedRight (10.0f).withTrimmedLeft (4.0f));
        grain (g, face, 0.09f);
        grime (g, face, 0.55f, (int) (r.getX() + r.getY() * 3));
    }
    if (screws && r.getWidth() > 40 && r.getHeight() > 40)
    {
        const float d = 8.0f;
        rivet (g, { r.getX() + d, r.getY() + d }, 3.0f);
        rivet (g, { r.getRight() - d, r.getY() + d }, 3.0f);
        rivet (g, { r.getX() + d, r.getBottom() - d }, 3.0f);
        rivet (g, { r.getRight() - d, r.getBottom() - d }, 3.0f);
    }
}

// Static scenery (wall, console faces, dust, room light) is painted once per size and then copied.
// The picture lies exactly on device pixels, so a copy looks the same as the painting itself.
void cached (juce::Graphics& g, const juce::Component& owner, juce::Rectangle<float> area, const juce::String& what, const std::function<void (juce::Graphics&)>& painter)
{
    struct Entry { juce::Image im; juce::uint32 used; };
    static std::map<juce::String, Entry> store;
    static size_t bytes = 0; static juce::uint32 clock = 0;
    constexpr size_t limit = 96u << 20;

    const float s = g.getInternalContext().getPhysicalPixelScaleFactor();
    const auto* top = owner.getTopLevelComponent();
    const auto p0 = top->getLocalPoint (&owner, area.getPosition());
    const float own = (top->getLocalPoint (&owner, area.getPosition().translated (100.0f, 0)).x - p0.x) / 100.0f;
    if (s < 0.25f || s > 4.0f || own <= 0 || area.isEmpty()) { painter (g); return; }
    const float toDevice = s / own;
    auto part = [] (float v) { const float f = std::round ((v - std::floor (v)) * 32.0f) / 32.0f; return f >= 1.0f ? 0.0f : f; };
    const float fx = part (p0.x * toDevice), fy = part (p0.y * toDevice);
    const int w = (int) std::ceil (area.getWidth() * s + fx) + 1, h = (int) std::ceil (area.getHeight() * s + fy) + 1;
    const auto key = what + "/" + juce::String (w) + "x" + juce::String (h) + "/" + juce::String (s, 4) + "/" + juce::String (fx, 3) + "," + juce::String (fy, 3)
                   + "/" + juce::String (area.getX(), 1) + "," + juce::String (area.getY(), 1) + "," + juce::String (area.getWidth(), 1) + "," + juce::String (area.getHeight(), 1);
    auto it = store.find (key);
    if (it == store.end())
    {
        juce::Image im (juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
        {
            juce::Graphics ig (im);
            ig.addTransform (juce::AffineTransform::translation (-area.getX(), -area.getY()).scaled (s).translated (fx, fy));
            painter (ig);
        }
        const size_t size = (size_t) w * (size_t) h * 4;
        while (! store.empty() && bytes + size > limit)
        {
            auto old = store.begin(); for (auto i = store.begin(); i != store.end(); ++i) if (i->second.used < old->second.used) old = i;
            bytes -= (size_t) old->second.im.getWidth() * (size_t) old->second.im.getHeight() * 4; store.erase (old);
        }
        bytes += size;
        it = store.emplace (key, Entry { im, 0 }).first;
    }
    it->second.used = ++clock;
    juce::Graphics::ScopedSaveState ss (g);
    g.setOpacity (1.0f);
    g.drawImageTransformed (it->second.im, juce::AffineTransform::translation (-fx, -fy).scaled (1.0f / s).translated (area.getX(), area.getY()));
}

void metalPanel (juce::Graphics& g, const juce::Component& owner, juce::Rectangle<float> r, juce::Colour base, bool screws)
{
    cached (g, owner, r.expanded (9.0f), "panel" + base.toString() + (screws ? "s" : ""), [&] (juce::Graphics& ig) { metalPanel (ig, r, base, screws); });
}

// printed title band: navy plate with a lamp, followed by 80s racing stripes
void labelPlate (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& text, juce::Colour lamp)
{
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), upper (text));
    auto plate = r.withWidth (std::min (r.getWidth(), tw + 32.0f));
    g.setColour (Colours::ink); g.fillRoundedRectangle (plate, 3.0f);
    auto in = plate.reduced (1.2f);
    g.setColour (Colours::shadow); g.fillRoundedRectangle (in, 2.5f);
    g.setColour (Colours::shadow.brighter (0.25f)); g.fillRect (in.reduced (3, 0).withHeight (1.0f).translated (0, 1));
    led (g, { in.getX() + 9.5f, in.getCentreY() }, 3.2f, lamp, true);
    g.setColour (Colours::cream);
    g.drawText (upper (text), in.withTrimmedLeft (19).toNearestInt(), juce::Justification::centredLeft, false);
    const float sx = plate.getRight() + 8.0f, ex = r.getRight() - 30.0f;
    if (ex - sx > 30.0f)
        stripes (g, { sx, plate.getCentreY() - 4.5f, ex - sx, 10.0f }, { lamp, lamp.withMultipliedSaturation (0.7f).withMultipliedBrightness (0.8f), Colours::shadow.withAlpha (0.55f) });
}

// beige monitor housing with a night-blue tube
juce::Rectangle<float> crt (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (juce::Colours::black.withAlpha (0.25f)); g.fillRoundedRectangle (r.translated (1.5f, 2.0f), 7.0f);
    g.setColour (Colours::ink); g.fillRoundedRectangle (r, 7.0f);
    auto bez = r.reduced (1.4f);
    juce::ColourGradient hg (Colours::panelHi, bez.getX(), bez.getY(), Colours::panelLo.interpolatedWith (juce::Colour (0xff6f6a8e), 0.3f), bez.getRight(), bez.getBottom(), false);
    g.setGradientFill (hg); g.fillRoundedRectangle (bez, 6.0f);
    grain (g, bez, 0.12f);
    grime (g, bez, 0.5f, (int) r.getX());
    const float inset = std::min (6.0f, bez.getHeight() * 0.1f);
    auto frame = bez.reduced (inset);
    g.setColour (juce::Colour (0xff2a2c36)); g.fillRoundedRectangle (frame, 6.0f);
    auto glass = frame.reduced (2.5f);
    juce::ColourGradient gr (Colours::glass.brighter (0.35f), glass.getCentreX(), glass.getCentreY(),
                             Colours::glass.darker (0.5f), glass.getX(), glass.getY(), true);
    g.setGradientFill (gr); g.fillRoundedRectangle (glass, 8.0f);
    g.setColour (Colours::phosphor.withAlpha (0.08f));
    for (float x = glass.getX() + 20; x < glass.getRight(); x += 20) g.fillRect (x, glass.getY() + 3, 1.0f, glass.getHeight() - 6);
    for (float y = glass.getY() + 16; y < glass.getBottom(); y += 16) g.fillRect (glass.getX() + 3, y, glass.getWidth() - 6, 1.0f);
    return glass;
}

void crtOverlay (juce::Graphics& g, juce::Rectangle<float> glass)
{
    juce::Graphics::ScopedSaveState ss (g);
    juce::Path clip; clip.addRoundedRectangle (glass, 8.0f); g.reduceClipRegion (clip);
    g.setColour (juce::Colours::black.withAlpha (0.16f));
    for (float y = glass.getY(); y < glass.getBottom(); y += 3.0f) g.fillRect (glass.getX(), y, glass.getWidth(), 1.0f);
    juce::ColourGradient v (juce::Colours::transparentBlack, glass.getCentreX(), glass.getCentreY(),
                            juce::Colours::black.withAlpha (0.4f), glass.getX(), glass.getY(), true);
    g.setGradientFill (v); g.fillRect (glass);
    // curved tube highlight along the top edge
    juce::ColourGradient hl (juce::Colours::white.withAlpha (0.10f), glass.getX(), glass.getY(), juce::Colours::transparentWhite, glass.getX(), glass.getY() + glass.getHeight() * 0.35f, false);
    g.setGradientFill (hl); g.fillRoundedRectangle (glass.reduced (3.0f).withHeight (glass.getHeight() * 0.35f), 6.0f);
    g.setColour (juce::Colours::white.withAlpha (0.05f));
    juce::Path refl;
    refl.addQuadrilateral (glass.getX() + glass.getWidth() * 0.06f, glass.getY(), glass.getX() + glass.getWidth() * 0.16f, glass.getY(),
                           glass.getX() + glass.getWidth() * 0.02f, glass.getBottom(), glass.getX() - glass.getWidth() * 0.08f, glass.getBottom());
    g.fillPath (refl);
}

juce::Rectangle<float> crt (juce::Graphics& g, const juce::Component& owner, juce::Rectangle<float> r)
{
    cached (g, owner, r.expanded (3.0f), "crt", [r] (juce::Graphics& ig) { crt (ig, r); });
    const auto bez = r.reduced (1.4f);
    return bez.reduced (std::min (6.0f, bez.getHeight() * 0.1f)).reduced (2.5f);      // as in crt() above
}

void crtOverlay (juce::Graphics& g, const juce::Component& owner, juce::Rectangle<float> glass)
{
    cached (g, owner, glass, "tube", [glass] (juce::Graphics& ig) { crtOverlay (ig, glass); });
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
namespace
{
const juce::Colour keycap { 0xffd3c9b1 };

juce::Font lcdFont (float size) { return Theme::mono (size + 1.5f); }

struct CellTypefaces
{
    juce::Typeface::Ptr regular = juce::Typeface::createSystemTypefaceFor (CellFonts::ChakraPetchMedium_ttf, (size_t) CellFonts::ChakraPetchMedium_ttfSize);
    juce::Typeface::Ptr semi    = juce::Typeface::createSystemTypefaceFor (CellFonts::ChakraPetchSemiBold_ttf, (size_t) CellFonts::ChakraPetchSemiBold_ttfSize);
    juce::Typeface::Ptr bold    = juce::Typeface::createSystemTypefaceFor (CellFonts::ChakraPetchBold_ttf, (size_t) CellFonts::ChakraPetchBold_ttfSize);
    juce::Typeface::Ptr mono    = juce::Typeface::createSystemTypefaceFor (CellFonts::ShareTechMonoRegular_ttf, (size_t) CellFonts::ShareTechMonoRegular_ttfSize);
    juce::Typeface::Ptr list    = juce::Typeface::createSystemTypefaceFor (CellFonts::BarlowSemiCondensedMedium_ttf, (size_t) CellFonts::BarlowSemiCondensedMedium_ttfSize);
    juce::Typeface::Ptr listB   = juce::Typeface::createSystemTypefaceFor (CellFonts::BarlowSemiCondensedSemiBold_ttf, (size_t) CellFonts::BarlowSemiCondensedSemiBold_ttfSize);
};
CellTypefaces& typefaces() { static CellTypefaces t; return t; }
}

juce::Typeface::Ptr EfLookAndFeel::getTypefaceForFont (const juce::Font& f)
{
    auto& t = typefaces();
    const auto name = f.getTypefaceName();
    if (name == "CELL Mono" || name == juce::Font::getDefaultMonospacedFontName()) return t.mono;
    if (name == "CELL Browser") return f.isBold() ? t.listB : t.list;
    if (name == juce::Font::getDefaultSansSerifFontName() || name == "CELL")
        return f.isBold() ? t.bold : t.regular;
    return juce::LookAndFeel_V4::getTypefaceForFont (f);
}

EfLookAndFeel::EfLookAndFeel()
{
    juce::Typeface::clearTypefaceCache();
    setColour (juce::ResizableWindow::backgroundColourId, Colours::bg);
    setColour (juce::Label::textColourId, Colours::text);
    setColour (juce::ComboBox::backgroundColourId, Colours::slot);
    setColour (juce::ComboBox::textColourId, Colours::phosphor);
    setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::ComboBox::arrowColourId, Colours::ink);
    setColour (juce::PopupMenu::backgroundColourId, Colours::shadow);
    setColour (juce::PopupMenu::textColourId, Colours::cream);
    setColour (juce::PopupMenu::headerTextColourId, Colours::phosphor);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Colours::synth);
    setColour (juce::PopupMenu::highlightedTextColourId, Colours::ink);
    setColour (juce::TextButton::buttonColourId, keycap);
    setColour (juce::ToggleButton::textColourId, Colours::text);
    setColour (juce::TextButton::textColourOffId, Colours::text);
    setColour (juce::TextButton::textColourOnId, Colours::text);
    setColour (juce::Slider::textBoxTextColourId, Colours::text);
    setColour (juce::TooltipWindow::backgroundColourId, Colours::shadow);
    setColour (juce::TooltipWindow::textColourId, Colours::cream);
    setColour (juce::TooltipWindow::outlineColourId, Colours::phosphor);
    setColour (juce::TabbedButtonBar::tabTextColourId, Colours::dim);
    setColour (juce::TabbedButtonBar::frontTextColourId, Colours::text);
    setColour (juce::TextEditor::backgroundColourId, Colours::panelHi);
    setColour (juce::TextEditor::textColourId, Colours::text);
    setColour (juce::TextEditor::highlightColourId, Colours::synth.withAlpha (0.4f));
    setColour (juce::CaretComponent::caretColourId, Colours::synth);
    setColour (juce::ScrollBar::thumbColourId, Colours::panelLo.darker (0.2f));
    setColour (juce::MidiKeyboardComponent::whiteNoteColourId, juce::Colour (0xffeee6d0));
    setColour (juce::MidiKeyboardComponent::blackNoteColourId, juce::Colour (0xff22232b));
    setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, Colours::synth.withAlpha (0.7f));
    setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, Colours::synth.withAlpha (0.3f));
    setColour (juce::AlertWindow::backgroundColourId, Colours::panel);
    setColour (juce::AlertWindow::textColourId, Colours::text);
    setColour (juce::AlertWindow::outlineColourId, Colours::ink);
}

// analog knob: printed scale on the console, knurled black skirt, coloured cap, cream pointer line
void EfLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s)
{
    auto accent = s.findColour (juce::Slider::rotarySliderFillColourId);
    auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f);
    const float r = std::min (b.getWidth(), b.getHeight()) * 0.5f;
    const auto c = b.getCentre();
    const float ang = a0 + pos * (a1 - a0);
    const bool bipolar = s.getMinimum() < 0 && s.getMaximum() > 0;

    // printed scale: 11 ticks, long at 0 / 5 / 10, plus a dot at the current position band
    g.setColour (Colours::text.withAlpha (0.85f));
    for (int i = 0; i <= 10; ++i)
    {
        const float a = a0 + (a1 - a0) * i / 10.0f;
        const bool major = i == 0 || i == 10 || i == 5;
        g.drawLine ({ c.getPointOnCircumference (r - 0.5f, a), c.getPointOnCircumference (r - (major ? 5.5f : 3.5f), a) }, major ? 1.5f : 0.9f);
    }
    // printed arc that marks the range, with a coloured band up to the value (like a painted scale);
    // on hover / while turning the band lights up like a backlit scale
    {
        const float glow = [&] { if (auto* gk = dynamic_cast<GlowKnob*> (&s)) return juce::jmin (1.0f, gk->glow + 0.6f * gk->flash); return 0.0f; }();
        const float from = bipolar ? (a0 + a1) * 0.5f : a0;
        juce::Path band; band.addCentredArc (c.x, c.y, r - 7.5f, r - 7.5f, 0, std::min (from, ang), std::max (from, ang), true);
        if (glow > 0.01f)
        {
            g.setColour (accent.withAlpha (0.22f * glow));
            g.strokePath (band, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (accent.withAlpha (0.12f * glow));
            g.fillEllipse (juce::Rectangle<float> (r * 1.7f, r * 1.7f).withCentre (c));
        }
        g.setColour (accent.withMultipliedBrightness (0.95f + 0.35f * glow));
        g.strokePath (band, juce::PathStrokeType (2.4f + 0.8f * glow, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
    }

    const float kr = r * 0.66f;
    auto knob = juce::Rectangle<float> (kr * 2, kr * 2).withCentre (c);
    g.setColour (juce::Colours::black.withAlpha (0.3f)); g.fillEllipse (knob.translated (1.8f, 2.6f).expanded (1.0f));
    // knurled skirt
    g.setColour (Colours::ink); g.fillEllipse (knob.expanded (1.0f));
    g.setColour (juce::Colour (0xff2c2d35)); g.fillEllipse (knob);
    g.setColour (juce::Colour (0xff4a4c57));
    for (int i = 0; i < 28; ++i)
    {
        const float a = ang + juce::MathConstants<float>::twoPi * i / 28.0f;
        g.drawLine ({ c.getPointOnCircumference (kr * 0.84f, a), c.getPointOnCircumference (kr * 0.98f, a) }, 1.0f);
    }
    // top face with a painted cel highlight
    auto top = knob.reduced (kr * 0.17f);
    juce::ColourGradient tg (juce::Colour (0xff595b66), top.getX(), top.getY(), juce::Colour (0xff1f2027), top.getRight(), top.getBottom(), false);
    g.setGradientFill (tg); g.fillEllipse (top);
    g.setColour (Colours::ink); g.drawEllipse (top, 0.8f);
    {
        juce::Graphics::ScopedSaveState ss (g);
        juce::Path cl; cl.addEllipse (top); g.reduceClipRegion (cl);
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.fillEllipse (top.translated (-top.getWidth() * 0.22f, -top.getHeight() * 0.26f).reduced (top.getWidth() * 0.1f));
    }
    // coloured cap
    auto cap = juce::Rectangle<float> (kr * 0.62f, kr * 0.62f).withCentre (c);
    g.setColour (Colours::ink); g.fillEllipse (cap.expanded (0.8f));
    juce::ColourGradient cg (accent.brighter (0.35f), cap.getX(), cap.getY(), accent.darker (0.3f), cap.getRight(), cap.getBottom(), false);
    g.setGradientFill (cg); g.fillEllipse (cap);
    g.setColour (juce::Colours::white.withAlpha (0.55f)); g.fillEllipse (cap.getX() + cap.getWidth() * 0.22f, cap.getY() + cap.getHeight() * 0.18f, cap.getWidth() * 0.3f, cap.getHeight() * 0.25f);
    // pointer
    g.setColour (Colours::ink);
    g.drawLine ({ c.getPointOnCircumference (kr * 0.38f, ang), c.getPointOnCircumference (kr * 0.98f, ang) }, 3.4f);
    g.setColour (Colours::cream);
    g.drawLine ({ c.getPointOnCircumference (kr * 0.40f, ang), c.getPointOnCircumference (kr * 0.95f, ang) }, 1.8f);
}

// mechanical keycap in a dark key well; a latched key shows a lit LED
void EfLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& col, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = b.getToggleState();
    auto c = col;
    if (over && ! down) c = c.brighter (0.06f);
    const float press = down ? 2.0f : (on ? 1.2f : 0.0f);
    g.setColour (Colours::ink); g.fillRoundedRectangle (r, 4.0f);                    // key well
    g.setColour (juce::Colour (0xff3a3c47)); g.fillRoundedRectangle (r.reduced (1.2f), 3.5f);
    auto cap = r.reduced (2.0f).withTrimmedBottom (2.5f - press).translated (0, press);
    g.setColour (Colours::ink); g.fillRoundedRectangle (cap.expanded (0.6f), 4.0f);
    g.setColour (c.darker (0.28f)); g.fillRoundedRectangle (cap, 3.5f);              // sloped sides
    auto face = cap.reduced (3.0f, 1.5f).withTrimmedBottom (3.0f);
    juce::ColourGradient fg (c.brighter (0.12f), face.getX(), face.getY(), c.darker (0.05f), face.getX(), face.getBottom(), false);
    g.setGradientFill (fg); g.fillRoundedRectangle (face, 3.0f);
    g.setColour (juce::Colours::white.withAlpha (0.45f)); g.fillRect (face.reduced (3, 0).withHeight (1.0f).translated (0, 0.8f));
    {
        juce::Graphics::ScopedSaveState ss (g);
        juce::Path cl; cl.addRoundedRectangle (cap, 3.5f); g.reduceClipRegion (cl);
        g.setColour (c.interpolatedWith (juce::Colour (0xff6f6a8e), 0.4f).withAlpha (0.5f));
        g.fillRect (cap.withLeft (cap.getRight() - 3.0f));                                   // shaded side wall
        Theme::grain (g, cap, 0.08f);
    }
    if (b.getClickingTogglesState() || on)
        Theme::led (g, { face.getX() + 7.0f, face.getCentreY() }, 2.6f, b.findColour (juce::TextButton::buttonOnColourId), on);
}

void EfLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool down)
{
    const bool on = b.getToggleState();
    const float press = down ? 2.0f : (on ? 1.2f : 0.0f);
    auto r = b.getLocalBounds().toFloat().reduced (5.0f, 3.0f).withTrimmedBottom (3.0f).translated (0, press);
    if (b.getClickingTogglesState() || on) r.removeFromLeft (8.0f);
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.setColour (b.findColour (on ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f));
    g.drawFittedText (b.getButtonText(), r.toNearestInt(), juce::Justification::centred, 1, 0.75f);
}

// slide switch with a ribbed thumb and a status LED
void EfLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    auto accent = b.findColour (juce::ToggleButton::tickColourId);
    const bool on = b.getToggleState();
    const bool noText = (bool) b.getProperties().getWithDefault ("noText", false);
    const float sw = 30.0f, sh = 14.0f;
    const float x0 = noText ? r.getCentreX() - (sw + 14.0f) * 0.5f : r.getX();
    const float cy = r.getCentreY();
    Theme::led (g, { x0 + 5.0f, cy }, 3.4f, accent, on);
    auto slotR = juce::Rectangle<float> (x0 + 14.0f, cy - sh * 0.5f, sw, sh);
    g.setColour (Colours::panelHi); g.fillRoundedRectangle (slotR.translated (0, 1.0f), 3.0f);
    g.setColour (Colours::ink); g.fillRoundedRectangle (slotR, 3.0f);
    g.setColour (juce::Colour (0xff2a2c36)); g.fillRoundedRectangle (slotR.reduced (1.5f), 2.0f);
    auto thumb = juce::Rectangle<float> (sw * 0.5f, sh - 3.0f).withCentre ({ on ? slotR.getRight() - sw * 0.27f : slotR.getX() + sw * 0.27f, cy });
    g.setColour (Colours::ink); g.fillRoundedRectangle (thumb.expanded (0.6f), 2.0f);
    juce::ColourGradient tg (juce::Colour (over ? 0xfff4eee0 : 0xffe6dfcd), thumb.getX(), thumb.getY(), juce::Colour (0xff9d9584), thumb.getX(), thumb.getBottom(), false);
    g.setGradientFill (tg); g.fillRoundedRectangle (thumb, 1.6f);
    g.setColour (Colours::ink.withAlpha (0.55f));
    for (int i = -1; i <= 1; ++i) g.fillRect (thumb.getCentreX() + i * 3.0f - 0.5f, thumb.getY() + 2.0f, 1.0f, thumb.getHeight() - 4.0f);
    if (noText) return;
    const auto tc = b.findColour (juce::ToggleButton::textColourId);
    g.setColour (on ? tc : tc.withMultipliedAlpha (0.7f));
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.drawFittedText (b.getButtonText(), r.withTrimmedLeft (sw + 19.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
}

// combo box = backlit display window with a small arrow key
void EfLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h);
    g.setColour (Colours::panelHi.withAlpha (0.7f)); g.fillRoundedRectangle (r.translated (0, 1.0f), 3.0f);
    g.setColour (Colours::ink); g.fillRoundedRectangle (r, 3.0f);
    auto in = r.reduced (1.4f);
    auto bgc = box.findColour (juce::ComboBox::backgroundColourId);
    juce::ColourGradient gr (bgc.brighter (0.25f), in.getCentreX(), in.getCentreY(), bgc.darker (0.3f), in.getX(), in.getY(), true);
    g.setGradientFill (gr); g.fillRoundedRectangle (in, 2.0f);
    g.setColour (juce::Colours::black.withAlpha (0.18f));
    for (float y = in.getY() + 1; y < in.getBottom(); y += 2.0f) g.fillRect (in.getX(), y, in.getWidth(), 0.7f);
    auto key = juce::Rectangle<float> (in.getRight() - 18, in.getY() + 2, 16, in.getHeight() - 4);
    g.setColour (Colours::ink); g.fillRoundedRectangle (key.expanded (0.6f), 2.5f);
    g.setColour (keycap.darker (0.25f)); g.fillRoundedRectangle (key, 2.0f);
    g.setColour (keycap); g.fillRoundedRectangle (key.reduced (2.0f, 1.0f).withTrimmedBottom (2.0f), 2.0f);
    juce::Path p; const float cx = key.getCentreX(), cy = key.getCentreY() - 1;
    p.addTriangle (cx - 3.5f, cy - 1.5f, cx + 3.5f, cy - 1.5f, cx, cy + 2.5f);
    g.setColour (Colours::ink); g.fillPath (p);
}

void EfLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (4, 1, box.getWidth() - 24, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

void EfLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                      juce::Slider::SliderStyle style, juce::Slider& s)
{
    if (style != juce::Slider::LinearHorizontal) { juce::LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, 0, 0, style, s); return; }
    auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const float cy = r.getCentreY();
    // slot with printed scale
    g.setColour (Colours::cream.withAlpha (0.55f));
    for (int i = 0; i <= 10; ++i) { const float tx = r.getX() + r.getWidth() * i / 10.0f; g.fillRect (tx, cy + 6.0f, 1.0f, i % 5 == 0 ? 4.0f : 2.5f); }
    auto slotR = juce::Rectangle<float> (r.getX(), cy - 2.5f, r.getWidth(), 5.0f);
    g.setColour (Colours::ink); g.fillRoundedRectangle (slotR, 2.5f);
    g.setColour (s.findColour (juce::Slider::trackColourId).withAlpha (0.8f));
    g.fillRoundedRectangle (slotR.withWidth (pos - r.getX()).reduced (1.0f), 1.5f);
    // fader cap
    auto cap = juce::Rectangle<float> (12.0f, std::min (18.0f, r.getHeight())).withCentre ({ pos, cy });
    g.setColour (juce::Colours::black.withAlpha (0.3f)); g.fillRoundedRectangle (cap.translated (1.5f, 2.0f), 2.0f);
    g.setColour (Colours::ink); g.fillRoundedRectangle (cap, 2.0f);
    juce::ColourGradient fg (keycap.brighter (0.1f), cap.getX(), cap.getY(), keycap.darker (0.3f), cap.getX(), cap.getBottom(), false);
    g.setGradientFill (fg); g.fillRoundedRectangle (cap.reduced (1.0f), 1.5f);
    g.setColour (Colours::ink); g.fillRect (cap.getCentreX() - 0.6f, cap.getY() + 2, 1.2f, cap.getHeight() - 4);
}

void EfLookAndFeel::drawProgressBar (juce::Graphics& g, juce::ProgressBar&, int w, int h, double progress, const juce::String& text)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h);
    g.setColour (Colours::ink); g.fillRoundedRectangle (r, 3.0f);
    auto in = r.reduced (1.5f);
    g.setColour (Colours::glass); g.fillRoundedRectangle (in, 2.0f);
    if (progress >= 0)
    {
        auto f = in.withWidth (in.getWidth() * (float) juce::jlimit (0.0, 1.0, progress));
        g.setColour (Colours::amber.withAlpha (0.85f)); g.fillRoundedRectangle (f, 2.0f);
        g.setColour (Colours::glass.withAlpha (0.8f));
        for (float x = f.getX() + 6; x < f.getRight(); x += 8) g.fillRect (x, f.getY(), 2.0f, f.getHeight());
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
        toggle->getProperties().set ("noText", true);   // the name is printed above, like the knob labels
        addAndMakeVisible (*toggle);
        ba = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, d.id, *toggle);
    }
    else
    {
        slider = std::make_unique<GlowKnob>();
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
        valueLabel.setFont (lcdFont (10.5f));
        valueLabel.setColour (juce::Label::textColourId, Colours::lcdInk);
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
    if (slider != nullptr) Theme::lcdWindow (g, valueLabel.getBounds().toFloat().reduced (5.0f, 0.5f));
    g.setColour (Colours::text);
    g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
    if (slider != nullptr) g.drawText (Theme::upper (label.isNotEmpty() ? label : T (def.shortName)), 0, getHeight() - 30, getWidth(), 14, juce::Justification::centred);
    else g.drawText (Theme::upper (label.isNotEmpty() ? label : T (def.shortName)), 0, 6, getWidth(), 14, juce::Justification::centred);
}

void ParamControl::resized()
{
    auto r = getLocalBounds();
    if (compact)
    {
        if (combo != nullptr) combo->setBounds (r);
        if (toggle != nullptr) { toggle->getProperties().set ("noText", false); toggle->setBounds (r); }
        if (slider != nullptr) slider->setBounds (r);
        return;
    }
    if (slider != nullptr)
    {
        valueLabel.setBounds (r.removeFromBottom (15).withTrimmedBottom (1));
        r.removeFromBottom (14);
        slider->setBounds (r.reduced (6, 2));
    }
    else if (combo != nullptr) combo->setBounds (r.withTrimmedTop (24).withHeight (24).reduced (4, 0));
    else if (toggle != nullptr) toggle->setBounds (r.withTrimmedTop (24).withHeight (24).reduced (4, 0));
}

// ================================================================= Section
Section::Section (const juce::String& t, juce::Colour a, juce::AudioProcessorValueTreeState& s,
                  const std::vector<const char*>& ids, juce::Component* h, int hh)
    : title (t), accent (a), header (h), headerHeight (hh)
{
    for (auto* id : ids)
    {
        if (juce::String (id) == "|") { breaks.add (controls.size()); continue; }
        const juce::String key (T (id));                       // "id" or "id:label"
        if (auto* d = findDef (key.upToFirstOccurrenceOf (":", false, false))) { auto* c = controls.add (new ParamControl (s, *d, accent)); c->label = key.fromFirstOccurrenceOf (":", false, false); addAndMakeVisible (c); }
    }
    if (header != nullptr) addAndMakeVisible (header);
}

void Section::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    Theme::metalPanel (g, *this, r, Colours::panel);
    Theme::labelPlate (g, { 16.0f, 6.0f, r.getWidth() - 40.0f, 19.0f }, title, accent);
    if (r.getWidth() > 220) Theme::vents (g, { r.getRight() - 46.0f, 9.0f, 24.0f, 12.0f }, 4);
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
    if (type != nullptr && type->load() > 1.5f)
    {
        // a plucked string: the kink where it is picked, damping shortens the swing
        const float at = 0.5f - 0.38f * wave->load(), damp = warp != nullptr ? warp->load() : 0.0f, amp = r.getHeight() * 0.34f;
        for (int k = 0; k < 4; ++k)
        {
            juce::Path q; const float h = amp * std::cos (3.14159f * (float) k / 3.0f) * (1 - 0.7f * damp);
            q.startNewSubPath (r.getX() + 6, r.getCentreY()); q.quadraticTo (r.getX() + r.getWidth() * at * 0.9f, r.getCentreY() - h * 1.1f, r.getX() + r.getWidth() * (at + 0.08f), r.getCentreY() - h); q.lineTo (r.getRight() - 6, r.getCentreY());
            if (k == 0) Theme::glowPath (g, q, colour, 1.6f); else { g.setColour (colour.withAlpha (0.35f)); g.strokePath (q, juce::PathStrokeType (1.0f)); }
        }
        Theme::crtOverlay (g, r); return;
    }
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
    Theme::glowPath (g, p, colour);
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
    g.setColour (colour.withAlpha (0.14f)); g.fillPath (fill);
    Theme::glowPath (g, path, colour);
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
    reveal = 0; sparks.clear(); trail.clear(); startTimerHz (40); repaint();        // the new sound grows out of the centre line
}

void WaveformView::timerCallback()
{
    clock += 0.025f; bool busy = false;
    if (reveal < 1) { reveal = std::min (1.0f, reveal + 0.04f); busy = true; }
    for (auto& t : trail) t.second += 0.07f;
    trail.erase (std::remove_if (trail.begin(), trail.end(), [] (auto& t) { return t.second > 1; }), trail.end());
    auto pass = [&] (float p) { if (p >= 0 && (trail.empty() || std::abs (trail.back().first - p) > 0.002f)) trail.push_back ({ p, 0.0f }); };
    for (auto p : positions) { pass (p); if (grains && sparks.size() < 160) for (int i = 0; i < 2; ++i) sparks.push_back ({ juce::jlimit (0.0f, 1.0f, p + (rnd.nextFloat() - 0.5f) * (0.03f + spray * 0.5f)), 0.5f + (rnd.nextFloat() - 0.5f) * 0.5f, (rnd.nextFloat() - 0.5f) * 0.004f, (rnd.nextFloat() - 0.5f) * 0.02f, 1.0f, 2.0f + rnd.nextFloat() * 4.0f }); }
    pass (progress); if (trail.size() > 60) trail.erase (trail.begin());
    for (auto& p : sparks) { p.x += p.vx; p.y += p.vy; p.vy *= 0.97f; p.life -= 0.035f; }
    sparks.erase (std::remove_if (sparks.begin(), sparks.end(), [] (auto& p) { return p.life <= 0; }), sparks.end());
    busy = busy || ! positions.isEmpty() || progress >= 0 || ! sparks.empty() || ! trail.empty();
    if (! isShowing()) busy = reveal < 1;
    if (! busy) stopTimer();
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
    g.setColour (Colours::phosphor.withAlpha (0.10f)); g.fillRect (area.getX(), mid - 0.5f, area.getWidth(), 1.0f);
    const float colW = area.getWidth() / (float) peaks.size();
    for (size_t i = 0; i < peaks.size(); ++i)
    {
        const float rel = (float) i / (float) peaks.size();
        // columns rise one after the other and swing in; next to a playing head they light up
        float grow = 1, lit = 0;
        if (reveal < 1) { const float t = juce::jlimit (0.0f, 1.0f, reveal * 1.9f - rel * 0.9f); grow = t <= 0 ? 0.0f : 1.0f - std::exp (-5.0f * t) * std::cos (9.0f * t); lit = t > 0 && t < 0.5f ? 1 - t * 2 : 0.0f; }
        auto head = [&] (float p) { const float d = std::abs (rel - p); if (d < 0.03f) lit = std::max (lit, 1 - d / 0.03f); };
        for (auto p : positions) head (p);
        if (progress >= 0) head (progress);
        const bool out = rel < std::min (s0, s1) || rel > std::max (s0, s1);
        g.setColour (lit > 0 ? colour.interpolatedWith (juce::Colours::white, 0.7f * lit).withAlpha (out ? 0.4f : 0.95f) : colour.withAlpha (out ? 0.25f : (progress >= 0 && rel > progress ? 0.55f : 0.85f)));
        const float x = area.getX() + i * colW, k = hh * grow * (1 + 0.06f * lit);
        g.fillRect (x, mid - peaks[i].second * k, std::max (1.0f, colW - 0.3f), std::max (1.0f, (peaks[i].second - peaks[i].first) * k));
    }
    for (auto& [p, age] : trail)
    {
        const float x = area.getX() + p * area.getWidth(), a = (1 - age) * (1 - age);
        g.setColour (colour.brighter (0.6f).withAlpha (0.20f * a)); g.fillRect (x - 2, area.getY(), 4.0f, area.getHeight());
    }
    for (auto& p : sparks)
    {
        const auto c = juce::Point<float> (area.getX() + p.x * area.getWidth(), area.getY() + p.y * area.getHeight()); const float d = p.size * p.life;
        g.setColour (Colours::import.brighter (0.5f).withAlpha (0.18f * p.life)); g.fillEllipse (juce::Rectangle<float> (d * 3.4f, d * 3.4f).withCentre (c));
        g.setColour (Colours::import.brighter (0.9f).withAlpha (0.85f * p.life)); g.fillEllipse (juce::Rectangle<float> (d, d).withCentre (c));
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
    auto heads = positions; if (progress >= 0) heads.add (progress);
    for (auto p : heads)
    {
        const float x = area.getX() + p * area.getWidth();
        g.setColour (colour.brighter (0.8f).withAlpha (0.35f)); g.fillRect (x - 2.5f, area.getY(), 5.0f, area.getHeight());
        g.setColour (juce::Colours::white.withAlpha (0.9f)); g.fillRect (x - 0.7f, area.getY() - 4, 1.4f, area.getHeight() + 8);
        g.fillEllipse (juce::Rectangle<float> (7, 7).withCentre ({ x, area.getY() - 4 })); g.fillEllipse (juce::Rectangle<float> (7, 7).withCentre ({ x, area.getBottom() + 4 }));
    }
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
    else if (onSeek && progress >= 0) onSeek (juce::jlimit (0.0f, 1.0f, ((float) e.x - area.getX()) / area.getWidth()));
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

namespace ef
{
ModulePower::ModulePower (juce::AudioProcessorValueTreeState& s, const juce::String& paramId, juce::Colour a, const juce::String& moduleName)
    : param (s.getParameter (paramId)), accent (a), name (moduleName)
{
    if (param != nullptr)
    {
        attach = std::make_unique<juce::ParameterAttachment> (*param, [this] (float v)
        {
            on = v > 0.5f;
            setTooltip (name + (on ? T (": hörbar (Klick schaltet stumm)") : T (": stumm (Klick schaltet hörbar)")));
            startTimerHz (60); repaint();
        });
        attach->sendInitialUpdate();
    }
    glow = on ? 1.0f : 0.0f;
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void ModulePower::mouseDown (const juce::MouseEvent&)
{
    if (attach != nullptr) attach->setValueAsCompleteGesture (on ? 0.0f : 1.0f);
}

void ModulePower::timerCallback()
{
    const float target = on ? 1.0f : 0.0f;
    glow += (target - glow) * 0.22f;
    if (std::abs (target - glow) < 0.01f) { glow = target; stopTimer(); }
    repaint();
}

void ModulePower::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (1.0f);
    const float d = std::min (b.getWidth(), b.getHeight());
    auto r = juce::Rectangle<float> (d, d).withCentre (b.getCentre());
    // recessed well + chrome bezel
    g.setColour (Colours::ink.withAlpha (0.85f)); g.fillEllipse (r);
    g.setColour (juce::Colour (0xffb9b5ab)); g.drawEllipse (r.reduced (0.8f), 1.2f);
    auto face = r.reduced (2.6f);
    // glowing face: dark when muted, lit in the module colour when audible
    const auto lit = accent.interpolatedWith (juce::Colours::white, 0.15f);
    const auto dark = Colours::slot;
    if (glow > 0.01f)
    {
        g.setColour (accent.withAlpha (0.28f * glow)); g.fillEllipse (r.expanded (3.0f * glow));
    }
    juce::ColourGradient cg (dark.interpolatedWith (lit, glow).brighter (0.25f), face.getX(), face.getY(),
                             dark.interpolatedWith (lit.darker (0.35f), glow), face.getRight(), face.getBottom(), false);
    g.setGradientFill (cg); g.fillEllipse (face);
    // power symbol
    const auto ic = face.reduced (face.getWidth() * 0.26f);
    juce::Path arc; arc.addCentredArc (ic.getCentreX(), ic.getCentreY() + 0.5f, ic.getWidth() * 0.5f, ic.getHeight() * 0.5f, 0, 0.75f, juce::MathConstants<float>::twoPi - 0.75f, true);
    const auto sym = glow > 0.5f ? Colours::ink.withAlpha (0.85f) : Colours::phosphor.withAlpha (hover ? 0.9f : 0.55f);
    g.setColour (sym);
    g.strokePath (arc, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.drawLine (ic.getCentreX(), ic.getY() - 0.5f, ic.getCentreX(), ic.getCentreY(), 1.6f);
    // glass highlight
    g.setColour (juce::Colours::white.withAlpha (0.18f + 0.2f * glow));
    g.fillEllipse (face.getX() + face.getWidth() * 0.22f, face.getY() + face.getHeight() * 0.12f, face.getWidth() * 0.45f, face.getHeight() * 0.3f);
    if (hover) { g.setColour (juce::Colours::white.withAlpha (0.12f)); g.fillEllipse (face); }
}
} // namespace ef
