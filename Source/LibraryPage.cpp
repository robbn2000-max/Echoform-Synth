#include "LibraryPage.h"
#include "WorldArt.h"
#include "DspCommon.h"

using namespace ef;

namespace
{
const juce::Colour kPaper (0xffe9f3ef), kGold (0xffd8a83a);
const juce::String kStar = juce::String::fromUTF8 ("\xe2\x98\x85"), kStarOpen = juce::String::fromUTF8 ("\xe2\x98\x86"), kDot = juce::String::fromUTF8 ("  \xc2\xb7  "),
                   kCross = juce::String::fromUTF8 ("\xc3\x97");
constexpr float kPi = juce::MathConstants<float>::pi;

float approach (float x, float target, float dt, float speed) { return x + (target - x) * (1.0f - std::exp (-dt * speed)); }
float easeOut (float t) { t = juce::jlimit (0.0f, 1.0f, t); return 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t); }
int countOf (const std::map<juce::String, int>& m, const juce::String& k) { const auto it = m.find (k); return it != m.end() ? it->second : 0; }

// plastic key that sinks in and lights up; `lit` 0..1 is animated by the owner
void drawKeycap (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour base, float lit, int seed)
{
    const float press = 2.0f * lit;
    if (lit > 0.02f) { g.setColour (base.withAlpha (0.30f * lit)); g.fillRoundedRectangle (r.expanded (2.5f), 7); }
    g.setColour (Colours::ink); g.fillRoundedRectangle (r, 5);
    auto cap = r.reduced (1.5f).withTrimmedBottom (3.0f - press).translated (0, press);
    g.setColour (base.darker (0.3f)); g.fillRoundedRectangle (cap, 4);
    auto face = cap.reduced (2.5f, 1.5f).withTrimmedBottom (3);
    juce::ColourGradient fg (base.brighter (0.14f), face.getX(), face.getY(), base.darker (0.08f), face.getX(), face.getBottom(), false);
    g.setGradientFill (fg); g.fillRoundedRectangle (face, 3);
    Theme::grime (g, face, 0.35f, seed);
}
}

juce::Colour LibraryPage::categoryColour (const juce::String& c)
{
    static const juce::uint32 cols[] = { 0xffd2668c, 0xffd8784f, 0xffd88a48, 0xffd4b04e, 0xffb9b257, 0xffa3b35c,   // drums
                                         0xffc45a5a, 0xff52aeb0, 0xff4a8fa8,                                         // bass
                                         0xffc873a8, 0xff6fae7a, 0xffcf9a4a, 0xff5fa58f,                             // synths
                                         0xffc9a36a, 0xffb07f5a, 0xff8fc0c4, 0xffb98d4c, 0xffa184bd, 0xffd18a9c,     // instruments
                                         0xff8b88c4, 0xff7d8fb0, 0xff6290c2, 0xffb5665f };                           // textures, effects
    const int i = PresetLibrary::categories().indexOf (c);
    return juce::Colour (juce::isPositiveAndBelow (i, juce::numElementsInArray (cols)) ? cols[i] : 0xff958f80);
}

juce::Colour LibraryPage::genreColour (const juce::String& n)
{
    return juce::Colour::fromHSV (std::fmod ((float) std::max (0, PresetLibrary::genres().indexOf (n)) / 21.0f * 0.92f + 0.93f, 1.0f), 0.42f, 0.78f, 1.0f);
}

// ===================================================================================== film strip of sound worlds
// Nineteen frames on a film that can be dragged, wheeled and flicked. Each frame shows a painted miniature:
// a still image while it rests, alive while the mouse is over it or while it is the chosen world.
class LibraryPage::WorldStrip : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit WorldStrip (LibraryPage& p) : page (p) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    static int count() { return PresetLibrary::worlds().size() + 1; }
    int selected() const { return page.filter.world.isEmpty() ? 0 : PresetLibrary::worlds().indexOf (page.filter.world) + 1; }
    float widthOf (int i) const { return 146.0f + 78.0f * easeInOut (open[(size_t) i]); }
    static float easeInOut (float x) { return x * x * (3 - 2 * x); }
    juce::Rectangle<float> frame (int i) const
    {
        float x = 14.0f - scroll; for (int k = 0; k < i; ++k) x += widthOf (k) + 8;
        return { x, 17.0f, widthOf (i), getHeight() - 34.0f };
    }
    float contentWidth() const { float w = 20; for (int k = 0; k < count(); ++k) w += widthOf (k) + 8; return w; }
    float maxScroll() const { return std::max (0.0f, contentWidth() - getWidth()); }
    int at (juce::Point<float> p) const { for (int i = 0; i < count(); ++i) if (frame (i).contains (p)) return i; return -1; }

    void reveal (int i)
    {
        // centre the frame, using the widths the frames will have once they have finished opening
        float x = 14; for (int k = 0; k < i; ++k) x += 154.0f;
        const float total = 20 + count() * 154.0f + 78.0f;
        target = juce::jlimit (0.0f, std::max (0.0f, total - getWidth()), x + 112.0f - getWidth() * 0.5f); gliding = true;
    }

    int frameCount = 0;
    void tick (float dt, float level, float pace)
    {
        bool moving = false; const int sel = selected();
        for (int i = 0; i < count(); ++i)
        {
            const float o = open[(size_t) i], h = glow[(size_t) i];
            open[(size_t) i] = approach (o, i == sel ? 1.0f : 0.0f, dt, 9.0f); glow[(size_t) i] = approach (h, i == hover ? 1.0f : 0.0f, dt, 12.0f);
            if (std::abs (open[(size_t) i] - o) > 0.0005f || std::abs (glow[(size_t) i] - h) > 0.002f) moving = true;
        }
        const float before = scroll;
        if (dragging) {}
        else if (gliding) { scroll = approach (scroll, target, dt, 7.0f); if (std::abs (scroll - target) < 0.3f) { scroll = target; gliding = false; } }
        else if (std::abs (speed) > 4) { scroll += speed * dt; speed *= std::exp (-dt * 3.6f); }
        // soft ends: the film springs back
        const float lim = juce::jlimit (0.0f, maxScroll(), scroll);
        if (! dragging && lim != scroll) { scroll = approach (scroll, lim, dt, 14.0f); speed *= 0.6f; if (std::abs (lim - scroll) < 0.4f) scroll = lim; }
        if (std::abs (scroll - before) > 0.05f) moving = true;
        energy = level; clock += dt * pace;
        if (moving) repaint();
        else if (pace > 0 && (++frameCount & 1)) for (int i : { sel, hover }) if (i >= 0) repaint (frame (i).expanded (6).toNearestInt());
    }

    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff12101a)); g.fillRoundedRectangle (b, 6);
        juce::Path clip; clip.addRoundedRectangle (b, 6); g.reduceClipRegion (clip);
        g.setColour (juce::Colour (0xff2a2030)); g.fillRect (b.reduced (0, 3));
        // perforation travels with the film
        const float step = 19.0f, off = std::fmod (-scroll, step) - step;
        for (float x = off; x < b.getWidth() + step; x += step)
            for (float y : { 5.5f, b.getHeight() - 13.5f })
            {
                g.setColour (juce::Colour (0xff08070d)); g.fillRoundedRectangle (x, y, 11, 8, 2.2f);
                g.setColour (Colours::cream.withAlpha (0.16f)); g.fillRoundedRectangle (x, y + 6.8f, 11, 1.4f, 0.7f);
            }
        const int sel = selected();
        for (int i = 0; i < count(); ++i)
        {
            const auto f = frame (i);
            if (f.getRight() < 0 || f.getX() > b.getWidth() || ! g.getClipBounds().toFloat().intersects (f.expanded (6))) continue;
            drawFrame (g, i, f, i == sel, i == sel || i == hover);
        }
        // the film leaves the console at both sides
        for (int s = 0; s < 2; ++s)
        {
            const bool more = s == 0 ? scroll > 4 : scroll < maxScroll() - 4;
            const float w = more ? 46.0f : 12.0f, x = s == 0 ? 0.0f : b.getWidth() - w;
            juce::ColourGradient e (juce::Colour (0xff07060c).withAlpha (0.92f), s == 0 ? 0.0f : b.getWidth(), 0, juce::Colour (0x0007060c), s == 0 ? w : b.getWidth() - w, 0, false);
            g.setGradientFill (e); g.fillRect (x, 0.0f, w, b.getHeight());
            if (! more) continue;
            juce::Path a; const float cx = s == 0 ? 12.0f : b.getWidth() - 12.0f, d = s == 0 ? 1.0f : -1.0f;
            a.startNewSubPath (cx + 4 * d, b.getCentreY() - 9); a.lineTo (cx - 4 * d, b.getCentreY()); a.lineTo (cx + 4 * d, b.getCentreY() + 9);
            g.setColour (Colours::amber); g.strokePath (a, { 3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
        }
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const int h = at (e.position); if (h == hover) return;
        hover = h; setTooltip (h > 0 ? PresetLibrary::worlds()[h - 1] + ": " + PresetLibrary::worldText (PresetLibrary::worlds()[h - 1]) : juce::String()); repaint();
    }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        const float d = std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY;
        gliding = false; scroll = juce::jlimit (-30.0f, maxScroll() + 30.0f, scroll - d * 420.0f); speed = w.isInertial ? 0.0f : -d * 900.0f; repaint();
    }
    void mouseDown (const juce::MouseEvent& e) override { dragging = true; gliding = false; speed = 0; start = scroll; lastX = e.position.x; lastT = juce::Time::getMillisecondCounterHiRes(); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.getDistanceFromDragStart() < 5) return;
        float s = start - (float) e.getDistanceFromDragStartX(); const float m = maxScroll();
        if (s < 0) s *= 0.35f; if (s > m) s = m + (s - m) * 0.35f;
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (now - lastT > 4) { speed = 0.6f * speed + 0.4f * (float) ((lastX - e.position.x) / (now - lastT) * 1000.0); lastX = e.position.x; lastT = now; }
        scroll = s; repaint();
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        dragging = false;
        if (e.getDistanceFromDragStart() >= 5) return;
        speed = 0;
        // arrows at the ends turn a page
        if (e.position.x < 26 && scroll > 4) { target = std::max (0.0f, scroll - getWidth() * 0.7f); gliding = true; return; }
        if (e.position.x > getWidth() - 26 && scroll < maxScroll() - 4) { target = std::min (maxScroll(), scroll + getWidth() * 0.7f); gliding = true; return; }
        const int i = at (e.position); if (i < 0) return;
        auto f = page.filter; const auto name = i == 0 ? juce::String() : PresetLibrary::worlds()[i - 1];
        f.world = f.world == name ? juce::String() : name;
        page.setFilter (f);
    }

private:
    void drawFrame (juce::Graphics& g, int i, juce::Rectangle<float> f, bool sel, bool live)
    {
        const float o = open[(size_t) i], h = glow[(size_t) i];
        const auto ac = WorldArt::accent (i - 1);
        const auto name = i == 0 ? T ("Alle Klangwelten") : PresetLibrary::worlds()[i - 1];
        const int n = i == 0 ? page.worldTotal : countOf (page.worldCount, name);
        auto r = f.translated (0, -2.0f * h);
        if (o > 0.02f || h > 0.02f) { const float a = std::max (o, h * 0.5f); g.setColour (ac.withAlpha (0.22f * a)); g.fillRoundedRectangle (r.expanded (5), 9); g.setColour (ac.withAlpha (0.9f * a)); g.fillRoundedRectangle (r.expanded (2), 6); }
        g.setColour (Colours::ink); g.fillRoundedRectangle (r, 5);
        auto pic = r.reduced (2);
        {
            juce::Graphics::ScopedSaveState ss (g);
            juce::Path cp; cp.addRoundedRectangle (pic, 4); g.reduceClipRegion (cp);
            const auto art = pic.withSizeKeepingCentre (224.0f, pic.getHeight());
            if (live) WorldArt::paint (g, art, i - 1, still (i) + clock, std::max (0.35f * h, energy));
            else
            {
                auto& im = stills[(size_t) i];
                const float sc = 1.5f;
                if (im.isNull() || im.getHeight() != juce::roundToInt (art.getHeight() * sc))
                {
                    im = juce::Image (juce::Image::RGB, juce::roundToInt (art.getWidth() * sc), juce::roundToInt (art.getHeight() * sc), true);
                    juce::Graphics ig (im); ig.addTransform (juce::AffineTransform::scale (sc));
                    WorldArt::paint (ig, { 0, 0, art.getWidth(), art.getHeight() }, i - 1, still (i), 0.0f);
                }
                g.drawImage (im, art);
                g.setColour (juce::Colour (0xff0b0a18).withAlpha (n > 0 ? 0.18f : 0.6f)); g.fillRect (pic);
            }
            // title plate
            const float th = 25.0f + 17.0f * easeInOut (o);
            auto t = pic.withTop (pic.getBottom() - th);
            juce::ColourGradient tg (juce::Colour (0xff0a0918).withAlpha (0.0f), 0, t.getY() - 16, juce::Colour (0xff0a0918).withAlpha (0.88f), 0, t.getY() + 9, false);
            g.setGradientFill (tg); g.fillRect (t.withTop (t.getY() - 16));
            t = t.reduced (8, 0);
            auto l = t.removeFromTop (24);
            g.setColour (ac.brighter (0.35f)); g.setFont (Theme::mono (13.0f)); g.drawText (juce::String (n), l.removeFromRight (34), juce::Justification::centredRight);
            g.setColour (sel ? juce::Colours::white : Colours::cream); g.setFont (Theme::browser (17.0f, true));
            g.drawFittedText (name, l.toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
            if (o > 0.4f)
            {
                g.setColour (Colours::cream.withAlpha ((o - 0.4f) / 0.6f * 0.85f)); g.setFont (Theme::browser (12.5f));
                g.drawFittedText (i == 0 ? T ("Alles, was im Labor gewachsen ist") : PresetLibrary::worldText (name), t.withHeight (15).toNearestInt(), juce::Justification::centredLeft, 1, 0.62f);
            }
            // a light sweeps over the glass when the frame opens or the mouse arrives
            const float sw = sel ? o : h;
            if (sw > 0.02f && sw < 0.985f)
            {
                const float x = pic.getX() + (sw * 1.6f - 0.3f) * pic.getWidth(); juce::Path s; s.addQuadrilateral (x, pic.getY(), x + 26, pic.getY(), x - 14, pic.getBottom(), x - 40, pic.getBottom());
                g.setColour (juce::Colours::white.withAlpha (0.20f * std::sin (sw * kPi))); g.fillPath (s);
            }
        }
        g.setColour (juce::Colours::white.withAlpha (0.14f)); g.drawRoundedRectangle (pic.reduced (0.5f), 4, 1.0f);
    }
    static float still (int i) { return 3.1f + i * 1.37f; }
    LibraryPage& page;
    std::array<float, 19> open {}, glow {};
    std::array<juce::Image, 19> stills;
    float scroll = 0, target = 0, speed = 0, start = 0, lastX = 0, energy = 0, clock = 0; double lastT = 0;
    bool dragging = false, gliding = false; int hover = -1;
};

// ===================================================================================== drawer with the other orders
class LibraryPage::Drawer : public juce::Component
{
public:
    explicit Drawer (LibraryPage& p) : page (p) {}
    int order = byType;

    struct Key { juce::Rectangle<float> r; juce::String name; bool heading = false; };
    void rebuild()
    {
        keysNow.clear(); const float W = (float) getWidth(), top = 38, H = (float) getHeight() - top, gap = 5;
        const int cols = order == byType ? 3 : 2; const float cw = (W - (cols - 1) * gap) / cols;
        auto rowsOf = [cols] (const juce::StringArray& n) { return (float) ((n.size() + cols - 1) / cols); };
        auto grid = [&] (const juce::StringArray& names, float y, float h)
        {
            for (int i = 0; i < names.size(); ++i) keysNow.push_back ({ { (i % cols) * (cw + gap), y + (i / cols) * (h + gap), cw, h }, names[i], false });
        };
        if (order == byType)
        {
            float rows = 0; for (auto& g : PresetLibrary::groups()) rows += rowsOf (g.categories);
            const float hh = 19, h = (H - (float) PresetLibrary::groups().size() * (hh + 2) - (rows) * gap) / rows; float y = top;
            for (auto& g : PresetLibrary::groups())
            {
                keysNow.push_back ({ { 0, y, W, hh }, g.name, true }); y += hh + 2;
                grid (g.categories, y, h); y += rowsOf (g.categories) * (h + gap);
            }
        }
        else { const auto& n = order == byClassic ? PresetLibrary::classics() : PresetLibrary::genres(); const float rows = rowsOf (n); grid (n, top, (H - (rows - 1) * gap) / rows); }
        lit.assign (keysNow.size(), 0.0f); for (size_t i = 0; i < keysNow.size(); ++i) lit[i] = isOn (keysNow[i]) ? 1.0f : 0.0f;
        hover = -1; slide = 0;
    }
    void resized() override { rebuild(); slide = 1; }
    bool isOn (const Key& k) const { const auto& f = page.filter; return k.heading ? f.group == k.name : (order == byType ? f.category : (order == byClassic ? f.classic : f.genre)) == k.name; }
    juce::Colour colourOf (const Key& k) const
    {
        if (order == byGenre) return genreColour (k.name);
        if (order == byType) return categoryColour (k.name);
        return juce::Colour::fromHSV (std::fmod (0.93f + (float) PresetLibrary::classics().indexOf (k.name) * 0.0355f, 1.0f), 0.40f, 0.76f, 1.0f);
    }
    juce::Rectangle<float> tab (int i) const { const float w = (getWidth() - 8) / 3.0f; return { i * (w + 4), 0, w, 30 }; }

    void tick (float dt)
    {
        bool moving = false;
        for (size_t i = 0; i < lit.size(); ++i) { const float o = lit[i]; lit[i] = approach (o, isOn (keysNow[i]) ? 1.0f : 0.0f, dt, 14.0f); if (std::abs (lit[i] - o) > 0.002f) moving = true; }
        const float want = (float) order; if (std::abs (knob - want) > 0.002f) { knob = approach (knob, want, dt, 13.0f); moving = true; }
        if (slide < 1) { slide = std::min (1.0f, slide + dt * 2.6f); moving = true; }
        if (moving) repaint();
    }

    void paint (juce::Graphics& g) override
    {
        // switch with a sliding light
        auto bar = juce::Rectangle<float> (0, 0, (float) getWidth(), 30);
        g.setColour (Colours::ink); g.fillRoundedRectangle (bar, 6);
        auto k = tab (0).withX (knob * (tab (1).getX())).reduced (2);
        g.setColour (Colours::amber.withAlpha (0.35f)); g.fillRoundedRectangle (k.expanded (1.5f), 6); g.setColour (Colours::amber); g.fillRoundedRectangle (k, 5);
        g.setColour (juce::Colours::white.withAlpha (0.3f)); g.fillRoundedRectangle (k.reduced (3, 2).withHeight (4), 2);
        const char* names[] = { "Klang", "Klassisch", "Genres" };
        const auto& f = page.filter; const bool used[] = { f.category.isNotEmpty() || f.group.isNotEmpty(), f.classic.isNotEmpty(), f.genre.isNotEmpty() };
        g.setFont (Theme::browser (15.5f, true));
        for (int i = 0; i < 3; ++i)
        {
            const float on = juce::jlimit (0.0f, 1.0f, 1 - std::abs (knob - i));
            g.setColour (Colours::cream.interpolatedWith (Colours::ink, on)); g.drawText (T (names[i]), tab (i), juce::Justification::centred);
            if (used[i]) Theme::led (g, { tab (i).getRight() - 10, 9 }, 3.0f, Colours::synth, true);
        }
        for (size_t i = 0; i < keysNow.size(); ++i)
        {
            const auto& key = keysNow[i];
            const float a = easeOut (slide * 1.7f - (float) i / (float) keysNow.size() * 0.7f); if (a <= 0) continue;
            juce::Graphics::ScopedSaveState ss (g);
            g.addTransform (juce::AffineTransform::translation ((1 - a) * -26.0f, 0)); if (a < 1) g.setOpacity (a);
            auto r = key.r;
            const int n = countOf (key.heading ? page.groupCount : (order == byType ? page.categoryCount : (order == byClassic ? page.classicCount : page.genreCount)), key.name);
            if (key.heading)
            {
                const bool on = isOn (key) || hover == (int) i;
                g.setColour (Colours::text.withAlpha (a * (on ? 1.0f : 0.72f))); g.setFont (Theme::browser (13.0f, true));
                const auto t = Theme::upper (key.name); g.drawText (t, r.withTrimmedLeft (15), juce::Justification::centredLeft);
                Theme::led (g, { r.getX() + 6, r.getCentreY() }, 3.2f, Colours::synth, isOn (key));
                const float tw = juce::GlyphArrangement::getStringWidth (Theme::browser (13.0f, true), t) + 22;
                g.setColour (Colours::text.withAlpha (0.25f * a)); g.fillRect (r.getX() + tw, r.getCentreY(), r.getWidth() - tw - 34, 1.2f);
                g.setColour (Colours::text.withAlpha (0.6f * a)); g.setFont (Theme::mono (12.0f)); g.drawText (juce::String (n), r.withTrimmedRight (4), juce::Justification::centredRight);
                continue;
            }
            const auto cc = colourOf (key); const float l = lit[i];
            const auto base = juce::Colour (0xffd3c9b1).interpolatedWith (cc, std::max (l, hover == (int) i ? 0.34f : 0.10f));
            drawKeycap (g, r, base.withMultipliedAlpha (a), l, (int) i * 7 + order);
            auto face = r.reduced (4, 2).withTrimmedBottom (3).translated (0, 2 * l);
            g.setColour ((l > 0.5f ? Colours::ink.withAlpha (0.6f) : cc).withMultipliedAlpha (a)); g.fillRoundedRectangle (face.withWidth (4).translated (3, 0).reduced (0, 4), 2);
            g.setColour ((n > 0 ? Colours::text : Colours::text.withAlpha (0.45f)).withMultipliedAlpha (a)); g.setFont (Theme::browser (14.5f, true));
            g.drawFittedText (key.name, face.withTrimmedLeft (10).withTrimmedRight (n > 99 ? 25.0f : 18.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.68f);
            g.setColour (Colours::text.withAlpha (0.6f * a)); g.setFont (Theme::mono (11.5f)); g.drawText (juce::String (n), face.withTrimmedRight (4), juce::Justification::centredRight);
        }
    }
    void mouseMove (const juce::MouseEvent& e) override { int h = -1; for (size_t i = 0; i < keysNow.size(); ++i) if (keysNow[i].r.contains (e.position)) h = (int) i; if (h != hover) { hover = h; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < 3; ++i) if (tab (i).contains (e.position)) { if (i != order) { order = i; rebuild(); } return; }
        for (auto& k : keysNow)
            if (k.r.contains (e.position))
            {
                auto f = page.filter; const bool on = isOn (k); const auto v = on ? juce::String() : k.name;
                if (order == byType) { f.group = k.heading ? v : juce::String(); f.category = k.heading ? juce::String() : v; }
                else if (order == byClassic) f.classic = v;
                else f.genre = v;
                page.setFilter (f); return;
            }
    }
private:
    LibraryPage& page; std::vector<Key> keysNow; std::vector<float> lit; float knob = 0, slide = 1; int hover = -1;
};

// ===================================================================================== active filters
class LibraryPage::FilterChips : public juce::Component
{
public:
    explicit FilterChips (LibraryPage& p) : page (p) {}
    struct Chip { juce::Rectangle<float> r; juce::String text; juce::Colour c; int what; };
    void update()
    {
        const auto& f = page.filter; chipsNow.clear(); float x = 0; const auto font = Theme::browser (14.0f, true);
        auto add = [&] (const juce::String& t, juce::Colour c, int what) { if (t.isEmpty()) return; const float w = juce::GlyphArrangement::getStringWidth (font, t) + 32; chipsNow.push_back ({ { x, 1, w, getHeight() - 2.0f }, t, c, what }); x += w + 5; };
        add (page.similarTo.isEmpty() ? juce::String() : T ("Ähnliche Sounds"), Colours::fx, 0);
        if (page.similarTo.isEmpty())
        {
            add (f.world, WorldArt::accent (PresetLibrary::worlds().indexOf (f.world)), 1); add (f.group, Colours::synth, 2); add (f.category, categoryColour (f.category), 3);
            add (f.classic, Colours::amber, 4); add (f.genre, genreColour (f.genre), 5); add (f.bank, Colours::import, 6); add (f.favourites ? kStar + T (" Favoriten") : juce::String(), kGold, 7);
        }
        // squeeze when all orders are in use
        if (x > getWidth()) { const float k = getWidth() / x; for (auto& c : chipsNow) c.r = { c.r.getX() * k, c.r.getY(), c.r.getWidth() * k, c.r.getHeight() }; }
        repaint();
    }
    void resized() override { update(); }
    void paint (juce::Graphics& g) override
    {
        if (chipsNow.empty()) { g.setColour (Colours::text.withAlpha (0.55f)); g.setFont (Theme::browser (14.0f)); g.drawText (T ("Alle Sounds. Welt, Klang, Kategorie und Genre lassen sich frei kombinieren."), getLocalBounds(), juce::Justification::centredLeft); return; }
        for (auto& c : chipsNow)
        {
            g.setColour (Colours::ink); g.fillRoundedRectangle (c.r, 9); g.setColour (c.c); g.fillRoundedRectangle (c.r.reduced (1.5f), 8);
            g.setColour (juce::Colours::white.withAlpha (0.25f)); g.fillRoundedRectangle (c.r.reduced (7, 3).withHeight (3), 1.5f);
            g.setColour (Colours::ink); g.setFont (Theme::browser (14.0f, true)); g.drawFittedText (c.text, c.r.withTrimmedLeft (9).withTrimmedRight (20).toNearestInt(), juce::Justification::centredLeft, 1, 0.6f);
            g.setFont (Theme::browser (17.0f, true)); g.drawText (kCross, c.r.withLeft (c.r.getRight() - 20), juce::Justification::centred);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        for (auto& c : chipsNow)
            if (c.r.contains (e.position))
            {
                auto f = page.filter;
                switch (c.what) { case 1: f.world = {}; break; case 2: f.group = {}; break; case 3: f.category = {}; break; case 4: f.classic = {}; break; case 5: f.genre = {}; break; case 6: f.bank = {}; break; case 7: f.favourites = false; break; default: break; }
                page.setFilter (f); return;
            }
    }
private:
    LibraryPage& page; std::vector<Chip> chipsNow;
};

// ===================================================================================== specimen monitor
// The chosen sound as a living cell: bright sounds grow spikes, dark ones stay round, long ones are larger.
// It breathes slowly, reacts to the output level and morphs when another sound is chosen.
class LibraryPage::Specimen : public juce::Component
{
public:
    Specimen() { setInterceptsMouseClicks (false, false); }
    void show (const PresetInfo* p, const juce::String& fallback)
    {
        if (p != nullptr)
        {
            name = p->name; category = p->category; genres = p->genres.joinIntoString (kDot); bank = p->bank;
            { auto w = p->worlds; w.addArray (p->classics); where = w.joinIntoString (kDot); } tags = p->tags.joinIntoString (kDot);
            colour = categoryColour (p->category);
            const float br = p->brightness > 0 ? std::log2 (p->brightness / 150.0f) / 6.0f : 0.4f;
            tSpike = juce::jlimit (0.0f, 1.0f, br);
            tSize = juce::jlimit (0.55f, 1.0f, 0.55f + 0.16f * std::log2 (1.0f + p->length * 2.0f));
            const auto h = (juce::uint32) p->id.hashCode();
            tLobes = 5.0f + (float) (h % 5u); seed = (float) (h % 1000u) * 0.01f;
        }
        else { name = fallback; category = {}; genres = {}; tags = {}; where = {}; bank = {}; colour = Colours::phosphor; tSpike = 0.2f; tSize = 0.7f; }
        flash = 1.0f;
        repaint();
    }
    float angle = 0;
    void paint (juce::Graphics& g) override
    {
        auto glass = Theme::crt (g, *this, getLocalBounds().toFloat());
        {
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (glass.toNearestInt());
            // counting grid of a microscope slide
            const juce::Point<float> c (glass.getCentreX(), glass.getY() + glass.getHeight() * 0.40f);
            const float R = std::min (glass.getWidth(), glass.getHeight() * 0.8f) * 0.36f;
            g.setColour (Colours::phosphor.withAlpha (0.14f));
            for (float k : { 1.25f, 0.8f, 0.4f }) g.drawEllipse (juce::Rectangle<float> (R * 2 * k, R * 2 * k).withCentre (c), 1.0f);
            g.drawLine (c.x - R * 1.4f, c.y, c.x + R * 1.4f, c.y, 1.0f); g.drawLine (c.x, c.y - R * 1.4f, c.x, c.y + R * 1.4f, 1.0f);

            juce::ColourGradient halo (shownColour.withAlpha (0.28f + 0.35f * level), c.x, c.y, shownColour.withAlpha (0.0f), c.x + R * 1.7f, c.y, true);
            g.setGradientFill (halo); g.fillRect (juce::Rectangle<float> (R * 3.4f, R * 3.4f).withCentre (c).getIntersection (glass));

            auto membrane = [&] (float scale, float phase, float wob)
            {
                juce::Path p; const int N = 180;
                for (int i = 0; i <= N; ++i)
                {
                    const float a = kTwoPi * i / N;
                    const float soft = 0.05f * std::sin (a * 3 + t * 0.9f + seed) + 0.035f * std::sin (a * 2 - t * 0.6f + phase);
                    const float arm = 0.62f + 0.38f * std::sin (a * 3 + seed * 5 + t * 0.5f) * std::cos (a * 2 - seed * 3 + t * 0.31f);
                    const float sp = std::pow (0.5f + 0.5f * std::sin (a * std::round (lobes) + 0.35f * std::sin (a * 2 + t * 0.4f + seed) + angle * 0.5f + phase), 4.0f) * spike * 0.62f * arm - spike * 0.10f;
                    const float au = level * 0.16f * std::sin (a * 9 - t * 9.0f);
                    const float r = R * scale * size * (0.86f + soft * wob + sp + au);
                    const auto q = c + juce::Point<float> (std::cos (a) * r, std::sin (a) * r);
                    if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
                }
                p.closeSubPath(); return p;
            };
            auto outer = membrane (1.0f, 0, 1.0f);
            juce::ColourGradient body (shownColour.withAlpha (0.42f), c.x - R * 0.3f, c.y - R * 0.4f, shownColour.darker (0.8f).withAlpha (0.35f), c.x + R, c.y + R, true);
            g.setGradientFill (body); g.fillPath (outer);
            Theme::glowPath (g, outer, shownColour, 1.8f + flash * 1.6f);
            g.setColour (shownColour.brighter (0.4f).withAlpha (0.35f)); g.strokePath (membrane (0.82f, 1.7f, 1.6f), juce::PathStrokeType (1.0f));
            // organelles drift around the nucleus
            for (int i = 0; i < 9; ++i)
            {
                const float a = seed * 3 + i * 2.4f + t * (0.12f + 0.03f * (i % 3)), d = R * size * (0.36f + 0.05f * (i % 5));
                const float s = 3.0f + (i % 4) * 1.6f + level * 5.0f;
                g.setColour (shownColour.brighter (0.6f).withAlpha (0.45f));
                g.fillEllipse (juce::Rectangle<float> (s, s).withCentre (c + juce::Point<float> (std::cos (a) * d, std::sin (a) * d * 0.9f)));
            }
            const float nr = R * size * (0.24f + 0.10f * level);
            const auto nc = c + juce::Point<float> (std::sin (t * 0.5f + seed) * 5.0f, std::cos (t * 0.43f) * 4.0f);
            juce::ColourGradient nu (kPaper.withAlpha (0.85f), nc.x - nr * 0.3f, nc.y - nr * 0.3f, shownColour.withAlpha (0.55f), nc.x + nr, nc.y + nr, true);
            g.setGradientFill (nu); g.fillEllipse (juce::Rectangle<float> (nr * 2, nr * 2).withCentre (nc));
            if (flash > 0.02f)   // scan ring while a new sound settles in
            {
                g.setColour (shownColour.brighter (0.5f).withAlpha (flash * 0.6f));
                const float rr = R * (0.4f + (1.0f - flash) * 1.4f); g.drawEllipse (juce::Rectangle<float> (rr * 2, rr * 2).withCentre (c), 2.0f);
            }
        }
        auto t2 = glass.reduced (14, 10).withTop (glass.getY() + glass.getHeight() * 0.74f);
        g.setColour (shownColour.brighter (0.2f)); g.setFont (Theme::browser (13.0f, true));
        g.drawText (Theme::upper (category) + (bank.isNotEmpty() ? "  /  " + Theme::upper (bank) : juce::String()), t2.removeFromTop (17), juce::Justification::centredLeft);
        g.setColour (kPaper); g.setFont (Theme::browser (25.0f, true));
        g.drawFittedText (name, t2.removeFromTop (29).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
        g.setColour (Colours::phosphor); g.setFont (Theme::browser (14.0f));
        g.drawFittedText (genres, t2.removeFromTop (18).toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
        g.setColour (Colours::phosphor.withAlpha (0.65f));
        g.drawFittedText (where, t2.removeFromTop (18).toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
        Theme::crtOverlay (g, *this, glass);
    }
    void tick (float dt, float output, float pace)
    {
        const bool changing = flash > 0.01f || std::abs (tSize - size) > 0.004f || std::abs (tSpike - spike) > 0.004f || std::abs (tLobes - lobes) > 0.02f;
        if (pace <= 0 && ! changing) return;
        const float k = 1.0f - std::exp (-dt * 7.0f);
        level = output; t += dt * pace; angle += dt * pace * (0.18f + level * 2.2f);
        size += (tSize - size) * k; spike += (tSpike - spike) * k; lobes += (tLobes - lobes) * k;
        shownColour = shownColour.interpolatedWith (colour, 1.0f - std::exp (-dt * 9.0f));
        flash *= std::exp (-dt * 3.0f);
        // the writing below the cell stands still
        if (changing) repaint(); else if (++frameCount & 1) repaint (getLocalBounds().withHeight (juce::roundToInt (getHeight() * 0.74f)));
    }
private:
    juce::String name, category, genres, tags, where, bank;
    juce::Colour colour = Colours::phosphor, shownColour = Colours::phosphor;
    int frameCount = 0;
    float t = 0, level = 0, flash = 0, seed = 0, size = 0.7f, tSize = 0.7f, spike = 0.2f, tSpike = 0.2f, lobes = 6, tLobes = 6;
};
// ===================================================================================== save panel
class LibraryPage::SavePanel : public juce::Component
{
public:
    explicit SavePanel (LibraryPage& p) : page (p)
    {
        name.setFont (Theme::browser (20.0f)); name.setIndents (12, 0); name.setJustification (juce::Justification::centredLeft);
        name.setColour (juce::TextEditor::backgroundColourId, Colours::slot); name.setColour (juce::TextEditor::textColourId, Colours::phosphor);
        name.setColour (juce::TextEditor::outlineColourId, Colours::ink); name.setColour (juce::TextEditor::focusedOutlineColourId, Colours::import);
        name.setColour (juce::CaretComponent::caretColourId, Colours::phosphor);
        name.setTextToShowWhenEmpty (T ("Name des Sounds"), Colours::phosphor.withAlpha (0.45f));
        name.onReturnKey = [this] { commit(); }; name.onEscapeKey = [this] { setVisible (false); };
        category.addItemList (PresetLibrary::categories(), 1); world.addItemList (PresetLibrary::worlds(), 1); classic.addItemList (PresetLibrary::classics(), 1);
        world.setTextWhenNothingSelected (T ("Klangwelt")); classic.setTextWhenNothingSelected (T ("Klassische Kategorie"));
        // the category suggests a home in the other two orders
        category.onChange = [this]
        {
            PresetInfo p; p.category = category.getText(); PresetLibrary::fileInEveryOrder (p);
            world.setSelectedId (PresetLibrary::worlds().indexOf (p.worlds[0]) + 1, juce::dontSendNotification);
            classic.setSelectedId (PresetLibrary::classics().indexOf (p.classics[0]) + 1, juce::dontSendNotification);
        };
        for (auto& g : PresetLibrary::genres())
        {
            auto* b = genreKeys.add (new juce::TextButton (g)); b->setClickingTogglesState (true);
            b->setColour (juce::TextButton::buttonOnColourId, Colours::amber); addAndMakeVisible (b);
        }
        ok.setColour (juce::TextButton::buttonColourId, Colours::import);
        ok.onClick = [this] { commit(); }; cancel.onClick = [this] { setVisible (false); };
        for (auto* c : std::initializer_list<juce::Component*> { &name, &category, &world, &classic, &ok, &cancel }) addAndMakeVisible (c);
    }
    void open (const PresetInfo* from, const juce::String& current)
    {
        name.setText (current, false);
        category.setSelectedId (from != nullptr ? PresetLibrary::categories().indexOf (from->category) + 1 : 0, juce::dontSendNotification);
        world.setSelectedId (from != nullptr ? PresetLibrary::worlds().indexOf (from->worlds[0]) + 1 : 0, juce::dontSendNotification);
        classic.setSelectedId (from != nullptr ? PresetLibrary::classics().indexOf (from->classics[0]) + 1 : 0, juce::dontSendNotification);
        source = from != nullptr ? *from : PresetInfo();
        category.setTextWhenNothingSelected (T ("Kategorie wählen"));
        for (auto* b : genreKeys) b->setToggleState (from != nullptr && from->genres.contains (b->getButtonText()), juce::dontSendNotification);
        message.clear(); setVisible (true); toFront (true); name.grabKeyboardFocus(); name.selectAll();
    }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff0c1024).withAlpha (0.55f));
        const auto b = box().toFloat();
        Theme::metalPanel (g, *this, b, Colours::panel);
        Theme::labelPlate (g, { b.getX() + 16, b.getY() + 7, b.getWidth() - 40, 19 }, T ("Eigenen Sound speichern"), Colours::import);
        g.setColour (Colours::text); g.setFont (Theme::browser (14.0f, true));
        g.drawText (T ("Genres (mehrere möglich)"), box().getX() + 22, box().getY() + 126, 300, 18, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xffa8372e)); g.drawText (message, box().getX() + 22, box().getBottom() - 50, 330, 30, juce::Justification::centredLeft);
    }
    juce::Rectangle<int> box() const { return getLocalBounds().withSizeKeepingCentre (640, 400); }
    void resized() override
    {
        auto r = box().reduced (22, 14).withTrimmedTop (26);
        name.setBounds (r.removeFromTop (38)); r.removeFromTop (8);
        auto row = r.removeFromTop (32);
        category.setBounds (row.removeFromLeft (190)); row.removeFromLeft (8); world.setBounds (row.removeFromLeft (190)); row.removeFromLeft (8); classic.setBounds (row); r.removeFromTop (32);
        const int cols = 4, h = 32;
        for (int i = 0; i < genreKeys.size(); ++i)
            genreKeys[i]->setBounds (r.getX() + (i % cols) * (r.getWidth() / cols), r.getY() + (i / cols) * (h + 4), r.getWidth() / cols - 6, h);
        auto bottom = box().reduced (22, 14).removeFromBottom (38);
        ok.setBounds (bottom.removeFromRight (130)); bottom.removeFromRight (8); cancel.setBounds (bottom.removeFromRight (120));
    }
    void mouseDown (const juce::MouseEvent& e) override { if (! box().contains (e.getPosition())) setVisible (false); }
    void commit()
    {
        const auto n = juce::File::createLegalFileName (name.getText().trim());
        if (n.isEmpty()) { message = T ("Bitte einen Namen eingeben."); repaint(); return; }
        if (category.getSelectedId() == 0) { message = T ("Bitte eine Kategorie wählen."); repaint(); return; }
        const auto file = PresetLibrary::presetFolder().getChildFile (n + ".efpreset");
        if (file.existsAsFile() && confirmed != n) { confirmed = n; message = T ("Gibt es schon. Noch einmal klicken zum Überschreiben."); repaint(); return; }
        PresetInfo m (source); m.name = n; m.category = category.getText(); m.genres.clear();
        for (auto* b : genreKeys) if (b->getToggleState()) m.genres.add (b->getButtonText());
        if (m.genres.isEmpty()) { message = T ("Bitte mindestens ein Genre wählen."); repaint(); return; }
        m.worlds = juce::StringArray (world.getText()); m.classics = juce::StringArray (classic.getText());
        confirmed.clear(); setVisible (false);
        page.savePreset (m);
    }
    LibraryPage& page;
    juce::TextEditor name; juce::ComboBox category, world, classic; PresetInfo source; juce::OwnedArray<juce::TextButton> genreKeys;
    juce::TextButton ok { T ("Speichern") }, cancel { T ("Abbrechen") };
    juce::String message, confirmed;
};

// ===================================================================================== synth or sampler
// Two kinds of sounds: patches the synth makes (every knob works on them) and recordings that play in the sampler.
class LibraryPage::EngineSwitch : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit EngineSwitch (LibraryPage& p) : page (p) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    juce::Rectangle<float> part (int i) const { const float w = (float) getWidth(); const float x[] = { 0, 0.19f * w, 0.62f * w, w }; return { x[i], 0, x[i + 1] - x[i], (float) getHeight() }; }
    void tick (float dt)
    {
        const auto t = part (page.filter.engine).reduced (2);
        if (box.isEmpty()) box = t;
        if (std::abs (box.getX() - t.getX()) + std::abs (box.getWidth() - t.getWidth()) < 0.2f) return;
        box = { approach (box.getX(), t.getX(), dt, 13.0f), t.getY(), approach (box.getWidth(), t.getWidth(), dt, 13.0f), t.getHeight() }; repaint();
    }
    static void icon (juce::Graphics& g, juce::Rectangle<float> r, bool sampled)
    {
        if (sampled) { const float h[] = { 0.3f, 0.8f, 1.0f, 0.55f, 0.75f, 0.35f }; for (int i = 0; i < 6; ++i) { const float w = r.getWidth() / 6; g.fillRoundedRectangle (r.getX() + w * (float) i + 0.5f, r.getCentreY() - r.getHeight() * 0.5f * h[i], w - 1.2f, r.getHeight() * h[i], 0.8f); } }
        else { juce::Path p; for (int i = 0; i <= 20; ++i) { const float u = (float) i / 20, y = r.getCentreY() - std::sin (u * kPi * 3) * r.getHeight() * 0.42f; if (i == 0) p.startNewSubPath (r.getX(), y); else p.lineTo (r.getX() + u * r.getWidth(), y); } g.strokePath (p, juce::PathStrokeType (1.8f)); }
    }
    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat(); g.setColour (Colours::ink); g.fillRoundedRectangle (b, 6);
        const juce::Colour cols[] = { Colours::amber, Colours::synth, Colours::sampler }; const auto c = cols[page.filter.engine];
        const auto k = box.isEmpty() ? part (page.filter.engine).reduced (2) : box;
        g.setColour (c); g.fillRoundedRectangle (k, 5); g.setColour (juce::Colours::white.withAlpha (0.28f)); g.fillRoundedRectangle (k.reduced (3, 2).withHeight (4), 2);
        const juce::String names[] = { T ("Alle"), T ("Synth, anpassbar"), T ("Sampler") };
        for (int i = 0; i < 3; ++i)
        {
            auto p = part (i).reduced (8, 0); const bool on = page.filter.engine == i;
            g.setColour (on ? Colours::ink : Colours::cream.withAlpha (hover == i ? 1.0f : 0.8f));
            if (i > 0) { icon (g, p.removeFromLeft (17).withSizeKeepingCentre (16, 13), i == 2); p.removeFromLeft (6); }
            g.setFont (Theme::mono (12.0f)); g.drawText (juce::String (page.engineCount[i]), p, juce::Justification::centredRight);
            g.setFont (Theme::browser (15.0f, true)); g.drawFittedText (names[i], p.withTrimmedRight (34).toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
        }
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < 3; ++i) if (part (i).contains (e.position) && hover != i) { hover = i; setTooltip (i == 0 ? T ("Alle Sounds") : (i == 1 ? T ("Vom Synthesizer erzeugt: jeder Regler im Synth wirkt darauf") : T ("Aufnahmen, die im Sampler spielen"))); repaint(); }
    }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override { for (int i = 0; i < 3; ++i) if (part (i).contains (e.position)) { auto f = page.filter; f.engine = i; page.setFilter (f); } }
private:
    LibraryPage& page; juce::Rectangle<float> box; int hover = -1;
};

// ===================================================================================== page
LibraryPage::LibraryPage (EchoformProcessor& p) : proc (p)
{
    search.setTextToShowWhenEmpty (T ("Sounds suchen: Name, Stil, Charakter …"), Colours::phosphor.withAlpha (0.45f));
    search.setColour (juce::TextEditor::backgroundColourId, Colours::slot);
    search.setColour (juce::TextEditor::outlineColourId, Colours::ink);
    search.setColour (juce::TextEditor::focusedOutlineColourId, Colours::import);
    search.setColour (juce::TextEditor::textColourId, Colours::phosphor);
    search.setColour (juce::CaretComponent::caretColourId, Colours::phosphor);
    search.setJustification (juce::Justification::centredLeft); search.setIndents (12, 0); search.setFont (Theme::browser (18.0f));
    search.onTextChange = [this] { auto f = filter; f.text = search.getText(); setFilter (f); };
    search.onReturnKey = [this] { list.grabKeyboardFocus(); if (! shown.empty() && list.getSelectedRow() < 0) list.selectRow (0); };

    favOnly.setButtonText (kStar + T (" Favoriten")); favOnly.setClickingTogglesState (true);
    favOnly.setColour (juce::TextButton::buttonOnColourId, kGold);
    favOnly.onClick = [this] { auto f = filter; f.favourites = favOnly.getToggleState(); setFilter (f); };
    bankBox.setTooltip (T ("Bank: mitgelieferte CELL-Sounds, eigene Sounds und Unterordner deines Preset-Ordners"));
    bankBox.onChange = [this] { auto f = filter; f.bank = bankBox.getSelectedId() <= 1 ? juce::String() : bankBox.getText(); if (f.bank != filter.bank) setFilter (f); };
    sortBox.addItemList ({ T ("Kategorie"), T ("Name"), T ("Dunkel → Hell"), T ("Kurz → Lang"), T ("Synth, dann Sampler") }, 1);
    sortBox.setSelectedId (1, juce::dontSendNotification);
    sortBox.onChange = [this] { auto f = filter; f.sort = sortBox.getSelectedId(); setFilter (f); };
    randomButton.setButtonText (T ("Überrasch mich"));
    randomButton.setTooltip (T ("Lädt einen zufälligen Sound aus der aktuellen Auswahl"));
    randomButton.onClick = [this] { if (! shown.empty()) { const int r = juce::Random::getSystemRandom().nextInt ((int) shown.size()); list.selectRow (r); list.scrollToEnsureRowIsOnscreen (r); } };
    autoPlay.setButtonText (T ("Auto-Vorhören")); autoPlay.setClickingTogglesState (true);
    autoPlay.setToggleState (true, juce::dontSendNotification); autoPlay.setColour (juce::TextButton::buttonOnColourId, Colours::import);
    autoPlay.setTooltip (T ("Spielt jeden Sound beim Auswählen kurz an"));
    transport.onPlay = [this] { audition(); };
    padButton.setButtonText (T ("Auf ein Pad")); padButton.setTooltip (T ("Legt den Sound auf das nächste freie Pad im Drum-Sampler. Du kannst ihn auch aus der Liste auf ein Pad ziehen."));
    padButton.onClick = [this] { if (auto id = proc.currentPresetId(); lib->find (id) != nullptr && onToPad) onToPad (id); };
    starButton.setButtonText (kStarOpen + T (" Merken")); starButton.setColour (juce::TextButton::buttonOnColourId, kGold);
    starButton.onClick = [this] { if (auto id = proc.currentPresetId(); lib->find (id) != nullptr) toggleFavourite (id); };
    similarButton.setButtonText (T ("Ähnliche Sounds")); similarButton.onClick = [this] { showSimilar(); };
    similarButton.setColour (juce::TextButton::buttonOnColourId, Colours::fx);
    saveButton.setButtonText (T ("Als eigenen Sound speichern …")); saveButton.onClick = [this] { openSavePanel(); };

    list.setModel (this); list.setRowHeight (40);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    list.setColour (juce::ListBox::outlineColourId, juce::Colours::transparentBlack);

    worlds = std::make_unique<WorldStrip> (*this);
    drawer = std::make_unique<Drawer> (*this);
    chips = std::make_unique<FilterChips> (*this);
    specimen = std::make_unique<Specimen>();
    savePanel = std::make_unique<SavePanel> (*this);
    engines = std::make_unique<EngineSwitch> (*this);
    for (auto* c : std::initializer_list<juce::Component*> { &search, &bankBox, &sortBox, &favOnly, &autoPlay, &randomButton, worlds.get(), drawer.get(), chips.get(), &list, specimen.get(),
                                                               &transport, engines.get(), &padButton, &starButton, &similarButton, &saveButton })
        addAndMakeVisible (c);
    addChildComponent (*savePanel);
    checkLibrary();
    syncToProcessor();
}

LibraryPage::~LibraryPage() { if (proc.auditionNote() >= 0) proc.stopPreview(); }

void LibraryPage::visibilityChanged()
{
    if (isVisible()) { lib->rescanUserFolder(); checkLibrary(); cascade = 0; countShown = 0; startTimerHz (40); }
    else stopTimer();
}

void LibraryPage::timerCallback()
{
    if (! isVisible()) { stopTimer(); return; }
    checkLibrary();
    tick (1.0f / 40.0f);
}

void LibraryPage::tick (float dt)
{
    time += dt;
    const float l = juce::jlimit (0.0f, 1.0f, proc.outputLevel.load() * 1.6f);
    level = approach (level, l, dt, l > level ? 30.0f : 6.0f);
    // The scenes live while somebody plays, points or chooses. After a while without any of that they come to rest and cost nothing.
    const auto mouse = juce::Desktop::getInstance().getMainMouseSource().getScreenPosition().roundToInt();
    if (level > 0.004f || proc.isPreviewing() || cascade < 1 || burst < 1 || mouse != lastMouse) { restAfter = 6.0f; lastMouse = mouse; }
    else restAfter = std::max (0.0f, restAfter - dt);
    pace = approach (pace, restAfter > 0 ? 1.0f : 0.0f, dt, restAfter > 0 ? 8.0f : 2.0f); if (pace < 0.01f && restAfter <= 0) pace = 0;
    worlds->tick (dt, level, pace); drawer->tick (dt); specimen->tick (dt, level, pace); engines->tick (dt);
    if (cascade < 1) { cascade = std::min (1.0f, cascade + dt * 2.2f); list.repaint(); }
    if (burst < 1)   { burst = std::min (1.0f, burst + dt * 1.8f); list.repaint(); }
    if (const int r = list.getSelectedRow(); r >= 0 && level > 0.004f) list.repaintRow (r);
    if (std::abs (countShown - (float) shown.size()) > 0.4f) { countShown = approach (countShown, (float) shown.size(), dt, 9.0f); repaint (listArea.withHeight (30)); }
}

void LibraryPage::showAnimationFrame (float seconds) { for (float t = 0; t < seconds; t += 0.025f) tick (0.025f); }
void LibraryPage::showOrder (int o) { drawer->order = o; drawer->rebuild(); }

void LibraryPage::checkLibrary()
{
    if (lib->version() == libVersion) return;
    libVersion = lib->version();
    const auto banks = lib->banks();
    bankBox.clear (juce::dontSendNotification);
    bankBox.addItem (T ("Alle Bänke"), 1);
    for (int i = 0; i < banks.size(); ++i) bankBox.addItem (banks[i], i + 2);
    if (! banks.contains (filter.bank)) filter.bank = {};
    bankBox.setSelectedId (filter.bank.isEmpty() ? 1 : banks.indexOf (filter.bank) + 2, juce::dontSendNotification);
    refilter();
    syncToProcessor();
}

void LibraryPage::setFilter (const Filter& f)
{
    const bool other = filter.world != f.world;
    filter = f; similarTo.clear();
    if (search.getText() != f.text) search.setText (f.text, false);
    favOnly.setToggleState (f.favourites, juce::dontSendNotification);
    sortBox.setSelectedId (f.sort, juce::dontSendNotification);
    bankBox.setSelectedId (f.bank.isEmpty() ? 1 : lib->banks().indexOf (f.bank) + 2, juce::dontSendNotification);
    refilter();
    if (other) worlds->reveal (f.world.isEmpty() ? 0 : PresetLibrary::worlds().indexOf (f.world) + 1);
    list.scrollToEnsureRowIsOnscreen (std::max (0, list.getSelectedRow()));
}

void LibraryPage::refilter()
{
    juce::StringArray words; words.addTokens (filter.text.trim().toLowerCase(), " ", "\""); words.removeEmptyStrings();
    shown.clear(); worldTotal = 0; std::fill (std::begin (engineCount), std::end (engineCount), 0);
    for (auto* m : { &worldCount, &classicCount, &categoryCount, &groupCount, &genreCount }) m->clear();
    std::vector<const PresetInfo*> hits;
    for (auto& id : similarTo) if (auto* p = lib->find (id)) hits.push_back (p);
    for (auto& p : lib->all())
    {
        if (filter.bank.isNotEmpty() && p.bank != filter.bank) continue;
        if (filter.favourites && ! lib->isFavourite (p.id)) continue;
        bool ok = true;
        for (auto& w : words) if (! p.haystack.contains (w)) { ok = false; break; }
        if (! ok) continue;
        const bool sampled = p.isSampled(), kind = filter.engine == 0 || (filter.engine == 2) == sampled;
        const auto group = PresetLibrary::groupOf (p.category);
        const bool w = filter.world.isEmpty() || p.worlds.contains (filter.world), c = filter.classic.isEmpty() || p.classics.contains (filter.classic),
                   g = filter.genre.isEmpty() || p.genres.contains (filter.genre),
                   t = (filter.category.isEmpty() || p.category == filter.category) && (filter.group.isEmpty() || group == filter.group);
        if (w && c && g && t) { ++engineCount[0]; ++engineCount[sampled ? 2 : 1]; }
        if (! kind) continue;
        // every entry counts what choosing it would show, given the choices in the other orders
        if (c && g && t) { ++worldTotal; for (auto& x : p.worlds) ++worldCount[x]; }
        if (w && g && t) for (auto& x : p.classics) ++classicCount[x];
        if (w && c && t) for (auto& x : p.genres) ++genreCount[x];
        if (w && c && g) { ++categoryCount[p.category]; ++groupCount[group]; }
        if (w && c && g && t && similarTo.isEmpty()) hits.push_back (&p);
    }
    if (similarTo.isEmpty())
    {
        const auto& cats = PresetLibrary::categories();
        auto rank = [&cats] (const PresetInfo* p) { const int i = cats.indexOf (p->category); return i < 0 ? 999 : i; };
        std::map<const PresetInfo*, int> ranks; if (filter.sort == 1 || filter.sort == 5) for (auto* p : hits) ranks[p] = rank (p);
        std::stable_sort (hits.begin(), hits.end(), [&] (auto* a, auto* b)
        {
            if (filter.sort == 5 && a->isSampled() != b->isSampled()) return b->isSampled();
            if ((filter.sort == 1 || filter.sort == 5) && ranks[a] != ranks[b]) return ranks[a] < ranks[b];
            if (filter.sort == 3 && a->brightness != b->brightness) return a->brightness < b->brightness;
            if (filter.sort == 4 && a->length != b->length) return a->length < b->length;
            return a->name.compareNatural (b->name) < 0;
        });
    }
    for (auto* p : hits) shown.push_back (p->id);
    similarButton.setToggleState (! similarTo.isEmpty(), juce::dontSendNotification);
    internalSelect = true;
    list.updateContent(); list.deselectAllRows();
    const auto cur = proc.currentPresetId();
    if (cur.isNotEmpty())
        for (int r = 0; r < (int) shown.size(); ++r) if (shown[(size_t) r] == cur) { list.selectRow (r); break; }
    internalSelect = false;
    list.repaint(); worlds->repaint(); drawer->repaint(); chips->update(); engines->repaint(); repaint (listArea); cascade = isShowing() ? 0.0f : 1.0f;
}

void LibraryPage::syncToProcessor()
{
    const auto id = proc.currentPresetId();
    const auto* p = lib->find (id);
    const auto nm = proc.currentPresetName();
    specimen->show (p, nm.isNotEmpty() ? nm : T ("Freier Klang"));
    const bool fav = p != nullptr && lib->isFavourite (id);
    starButton.setEnabled (p != nullptr); padButton.setEnabled (p != nullptr); similarButton.setEnabled (p != nullptr && p->isFactory());
    starButton.setButtonText ((fav ? kStar : kStarOpen) + (fav ? T (" Favorit") : T (" Merken")));
    starButton.setToggleState (fav, juce::dontSendNotification);
    for (int r = 0; r < (int) shown.size(); ++r)
        if (shown[(size_t) r] == id && list.getSelectedRow() != r) { internalSelect = true; list.selectRow (r); internalSelect = false; }
}

void LibraryPage::load (const juce::String& id, bool play)
{
    auto* p = lib->find (id); if (p == nullptr) return;
    const PresetInfo copy (*p);
    stopAudition();
    if (! proc.loadLibraryPreset (copy))
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "CELL", T ("Der Sound konnte nicht geladen werden: ") + copy.name);
        return;
    }
    if (play) audition();
}

void LibraryPage::audition()
{
    int note = 60; float hold = 0.6f;
    if (auto* p = lib->find (proc.currentPresetId())) { note = p->note; hold = p->hold; }
    proc.audition (note, 0.8f, hold);
}

void LibraryPage::stopAudition() { if (proc.isPreviewing()) proc.stopPreview(); }

juce::var LibraryPage::getDragSourceDescription (const juce::SparseSet<int>& rows)
{
    juce::StringArray ids; for (int i = 0; i < rows.size(); ++i) if (juce::isPositiveAndBelow (rows[i], (int) shown.size())) ids.add (shown[(size_t) rows[i]]);
    return ids.isEmpty() ? juce::var() : juce::var ("cell-preset|" + ids.joinIntoString ("|"));
}

void LibraryPage::step (int d)
{
    if (shown.empty()) return;
    const int n = (int) shown.size(), cur = list.getSelectedRow();
    const int r = cur < 0 ? (d > 0 ? 0 : n - 1) : (cur + d + n) % n;
    list.selectRow (r); list.scrollToEnsureRowIsOnscreen (r);
}

void LibraryPage::toggleFavourite (const juce::String& id)
{
    lib->setFavourite (id, ! lib->isFavourite (id));
    if (lib->isFavourite (id)) { burst = 0; burstId = id; }
    checkLibrary(); cascade = 1;
}

void LibraryPage::showSimilar()
{
    if (! similarTo.isEmpty()) { similarTo.clear(); refilter(); return; }
    auto* p = lib->find (proc.currentPresetId()); if (p == nullptr) return;
    // distance of two patches: every knob on its 0..1 scale, plus measured brightness and length
    auto vec = [] (const PresetInfo& i)
    {
        std::map<juce::String, float> m; for (auto& [k, v] : i.values) m[k] = v;
        std::vector<float> out;
        for (auto& d : paramDefs())
        {
            const juce::String id (d.id);
            if (! EchoformProcessor::isPatchParam (d) || id == "synthLevel") continue;
            const auto it = m.find (id); const float v = it != m.end() ? it->second : d.def;
            const float n = rangeFor (d).convertTo0to1 (juce::jlimit (d.min, d.max, v));
            out.push_back (d.type == PType::Choice || d.type == PType::Bool ? n * 0.5f : n);
        }
        out.push_back (2.0f * std::log2 (1.0f + i.brightness / 100.0f) / 7.0f);
        out.push_back (1.5f * std::log2 (1.0f + i.length * 4.0f) / 5.0f);
        return out;
    };
    const auto me = vec (*p);
    std::vector<std::pair<float, juce::String>> d;
    for (auto& q : lib->all())
    {
        if (! q.isFactory()) continue;
        const auto v = vec (q); float s = 0; for (size_t i = 0; i < v.size(); ++i) s += (v[i] - me[i]) * (v[i] - me[i]);
        d.push_back ({ s, q.id });
    }
    std::sort (d.begin(), d.end());
    for (size_t i = 0; i < std::min<size_t> (d.size(), 40); ++i) similarTo.add (d[i].second);
    refilter();
    list.scrollToEnsureRowIsOnscreen (0);
}

void LibraryPage::openSavePanel() { savePanel->open (lib->find (proc.currentPresetId()), proc.currentPresetName()); }

void LibraryPage::savePreset (const PresetInfo& meta)
{
    const auto f = PresetLibrary::presetFolder().getChildFile (meta.name + ".efpreset");
    if (! proc.saveUserPreset (f, &meta))
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "CELL", T ("Speichern fehlgeschlagen: ") + f.getFullPathName());
        return;
    }
    lib->rescanUserFolder();
    proc.setCurrentPreset ("file/" + f.getFileName(), meta.name);
    checkLibrary();
    Filter own; own.bank = PresetLibrary::ownBank(); setFilter (own);
}

void LibraryPage::rowMenu (int row)
{
    auto* p = lib->find (shown[(size_t) row]); if (p == nullptr) return;
    const auto id = p->id; const auto file = p->file; const auto name = p->name;
    juce::PopupMenu m;
    m.addItem (4, T ("Auf ein Pad im Drum-Sampler legen"));
    if (onToBass && ! p->isSampled() && PresetLibrary::groupOf (p->category) == "Bass") m.addItem (5, T ("Ins Bass-Labor laden"));
    m.addSeparator();
    m.addItem (1, lib->isFavourite (id) ? T ("Aus Favoriten entfernen") : T ("Zu Favoriten hinzufügen"));
    if (file != juce::File()) { m.addSeparator(); m.addItem (2, T ("Im Ordner zeigen")); m.addItem (3, T ("In den Papierkorb legen")); }
    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe = juce::Component::SafePointer<LibraryPage> (this), id, file, name] (int r)
    {
        if (safe == nullptr) return;
        if (r == 1) safe->toggleFavourite (id);
        else if (r == 4) { if (safe->onToPad) safe->onToPad (id); }
        else if (r == 5) { if (safe->onToBass) safe->onToBass (id); }
        else if (r == 2) file.revealToUser();
        else if (r == 3)
        {
            if (! file.moveToTrash()) juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "CELL", T ("Konnte nicht in den Papierkorb gelegt werden: ") + name);
            safe->lib->rescanUserFolder(); safe->checkLibrary();
        }
    });
}

// ---------------- list
void LibraryPage::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (! juce::isPositiveAndBelow (row, (int) shown.size())) return;
    auto* p = lib->find (shown[(size_t) row]); if (p == nullptr) return;
    const auto cc = categoryColour (p->category);
    // new results fall into place one after the other
    const int first = list.getRowContainingPosition (2, 2), k = juce::jlimit (0, 12, row - std::max (0, first));
    const float a = cascade >= 1 ? 1.0f : easeOut (cascade * 2.4f - k * 0.11f);
    if (a <= 0) return;
    if (a < 1) g.addTransform (juce::AffineTransform::translation ((1 - a) * 40.0f, 0));
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (4, 2);
    if (selected)
    {
        juce::ColourGradient sg (cc.withAlpha (0.50f), r.getX(), 0, cc.withAlpha (0.12f), r.getRight(), 0, false);
        g.setGradientFill (sg); g.fillRoundedRectangle (r, 5);
        g.setColour (cc.darker (0.3f)); g.drawRoundedRectangle (r.reduced (0.5f), 5, 1.2f);
        // small trace that dances with the sound
        juce::Path tr; const float x1 = r.getRight() - 136, y = r.getCentreY();
        for (int i = 0; i <= 26; ++i) { const float u = i / 26.0f, v = std::sin (u * kPi) * std::sin (u * 21 + time * 17) * (1.0f + level * 12.0f); if (i == 0) tr.startNewSubPath (x1, y + v); else tr.lineTo (x1 + u * 78, y + v); }
        g.setColour (cc.darker (0.55f)); g.strokePath (tr, juce::PathStrokeType (1.7f));
    }
    g.setColour (Colours::ink.withAlpha (0.08f)); g.fillRect (r.getX() + 8, r.getBottom() + 1.5f, r.getWidth() - 16, 1.0f);
    // little cell: bright sounds are spiky, long ones larger
    {
        const float br = p->brightness > 0 ? juce::jlimit (0.0f, 1.0f, std::log2 (p->brightness / 150.0f) / 6.0f) : 0.4f, sz = juce::jlimit (6.5f, 11.0f, 6.5f + 2.2f * std::log2 (1.0f + p->length));
        const juce::Point<float> c (r.getX() + 22, r.getCentreY()); const int lobes = 5 + (int) ((juce::uint32) p->id.hashCode() % 5u);
        juce::Path m; for (int i = 0; i <= 54; ++i) { const float an = kTwoPi * i / 54, rr = sz * (1 + (0.06f + 0.26f * br) * std::sin (an * lobes + (selected ? time * 1.3f : 0.0f)) + (selected ? 0.25f * level * std::sin (an * 7 - time * 12) : 0.0f)); const auto q = c + juce::Point<float> (std::cos (an), std::sin (an)) * rr; if (i == 0) m.startNewSubPath (q); else m.lineTo (q); }
        m.closeSubPath(); g.setColour (cc.withMultipliedAlpha (a)); g.fillPath (m); g.setColour (Colours::ink.withAlpha (0.75f * a)); g.strokePath (m, juce::PathStrokeType (1.3f));
        g.setColour (kPaper.withAlpha (0.8f * a)); g.fillEllipse (juce::Rectangle<float> (sz * 0.7f, sz * 0.7f).withCentre (c.translated (-1.0f, -1.2f)));
    }
    const float star = 34, tx = r.getX() + 42, right = r.getRight() - star - (selected ? 96.0f : 30.0f);
    g.setColour (Colours::text.withAlpha (a)); g.setFont (Theme::browser (17.5f, true));
    g.drawText (p->name, juce::Rectangle<float> (tx, r.getY(), right - tx - (p->isFactory() ? 0.0f : 80.0f), 20), juce::Justification::centredLeft, true);
    g.setColour (Colours::text.withAlpha (0.8f * a)); g.setFont (Theme::browser (13.5f));
    g.drawText (p->category + kDot + p->genres.joinIntoString (", ") + (p->tags.isEmpty() ? juce::String() : kDot + p->tags.joinIntoString (" ")),
                juce::Rectangle<float> (tx, r.getY() + 19, right - tx, 16), juce::Justification::centredLeft, true);
    if (! p->isFactory())
    {
        g.setFont (Theme::browser (12.0f, true)); g.setColour (Colours::import.darker (0.35f));
        g.drawText (Theme::upper (p->bank), juce::Rectangle<float> (right - 80, r.getY() + 2, 82, 16), juce::Justification::centredRight, true);
    }
    if (filter.engine == 0)
    {
        // what makes the sound: wave = synth, bars = recording in the sampler
        g.setColour ((p->isSampled() ? Colours::sampler : Colours::synth).darker (0.25f).withAlpha (0.85f * a)); EngineSwitch::icon (g, { r.getRight() - star - 24, r.getY() + 20, 17, 11 }, p->isSampled());
    }
    const bool fav = lib->isFavourite (p->id);
    const juce::Point<float> sc (r.getRight() - star / 2, r.getCentreY());
    float pop = 1;
    if (burst < 1 && burstId == p->id)
    {
        pop = 1 + 0.7f * std::sin (std::min (1.0f, burst * 2.2f) * kPi);
        for (int i = 0; i < 10; ++i) { const float an = kTwoPi * i / 10 + 0.3f, d = 6 + 17 * easeOut (burst); g.setColour (kGold.brighter (0.2f).withAlpha (1 - burst)); g.fillEllipse (juce::Rectangle<float> (3.2f, 3.2f).withCentre (sc + juce::Point<float> (std::cos (an), std::sin (an)) * d)); }
    }
    g.setColour (fav ? kGold.darker (0.1f) : Colours::text.withAlpha (0.35f * a)); g.setFont (Theme::browser (22.0f * pop));
    g.drawText (fav ? kStar : kStarOpen, juce::Rectangle<float> (44, 40).withCentre (sc), juce::Justification::centred);
}

void LibraryPage::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (! juce::isPositiveAndBelow (row, (int) shown.size())) return;
    if (e.mods.isPopupMenu()) { rowMenu (row); return; }
    if (e.x > list.getVisibleRowWidth() - 44) { toggleFavourite (shown[(size_t) row]); return; }
    if (shown[(size_t) row] == proc.currentPresetId() && autoPlay.getToggleState() && ! proc.isPreviewing()) audition();   // click again = hear again
}

void LibraryPage::listBoxItemDoubleClicked (int, const juce::MouseEvent&) { audition(); }

void LibraryPage::selectedRowsChanged (int row)
{
    if (internalSelect || ! juce::isPositiveAndBelow (row, (int) shown.size())) return;
    if (shown[(size_t) row] != proc.currentPresetId()) load (shown[(size_t) row], autoPlay.getToggleState());
}

// ---------------- layout
void LibraryPage::paint (juce::Graphics& g)
{
    Theme::metalPanel (g, *this, topArea.toFloat(), Colours::panel, false);
    Theme::metalPanel (g, *this, worldArea.toFloat(), Colours::panelLo, false);
    Theme::metalPanel (g, *this, drawerArea.toFloat(), Colours::panel, false);
    Theme::metalPanel (g, *this, listArea.toFloat(), Colours::panel, false);
    const int n = juce::roundToInt (countShown);
    Theme::labelPlate (g, { listArea.getX() + 14.0f, listArea.getY() + 7.0f, listArea.getWidth() - 28.0f, 19.0f }, juce::String (n) + (n == 1 ? T (" Sound") : T (" Sounds")),
                       filter.category.isEmpty() ? Colours::synth : categoryColour (filter.category));
    Theme::metalPanel (g, *this, monitorArea.toFloat(), Colours::panel, false);
    if (shown.empty())
    {
        g.setColour (Colours::text.withAlpha (0.7f)); g.setFont (Theme::browser (17.0f));
        g.drawFittedText (filter.favourites ? T ("Noch keine Favoriten in dieser Auswahl.\nMit dem Stern neben einem Sound merkst du ihn dir hier.") : T ("Kein Sound passt zu dieser Auswahl.\nNimm oben einen Filter heraus, dann geht es weiter."),
                          listArea.reduced (40).withHeight (200), juce::Justification::centred, 3);
    }
}

void LibraryPage::resized()
{
    auto r = getLocalBounds();
    topArea = r.removeFromTop (48); r.removeFromTop (5);
    worldArea = r.removeFromTop (156); r.removeFromTop (5);
    {
        auto t = topArea.reduced (10, 7);
        search.setBounds (t.removeFromLeft (350)); t.removeFromLeft (8);
        favOnly.setBounds (t.removeFromLeft (124)); t.removeFromLeft (8);
        bankBox.setBounds (t.removeFromLeft (160).reduced (0, 1)); t.removeFromLeft (8);
        sortBox.setBounds (t.removeFromLeft (170).reduced (0, 1)); t.removeFromLeft (8);
        autoPlay.setBounds (t.removeFromRight (140)); t.removeFromRight (8);
        randomButton.setBounds (t);
    }
    worlds->setBounds (worldArea.reduced (7, 6));
    drawerArea = r.removeFromLeft (318); r.removeFromLeft (6);
    drawer->setBounds (drawerArea.reduced (10, 9));
    monitorArea = r.removeFromRight (326); r.removeFromRight (6);
    listArea = r;
    auto l = listArea.reduced (8, 7).withTrimmedTop (23);
    engines->setBounds (l.removeFromTop (30).reduced (4, 1)); l.removeFromTop (3);
    chips->setBounds (l.removeFromTop (25).reduced (5, 0)); l.removeFromTop (4);
    list.setBounds (l);
    auto m = monitorArea.reduced (9);
    saveButton.setBounds (m.removeFromBottom (34)); m.removeFromBottom (5);
    auto row = m.removeFromBottom (34); m.removeFromBottom (6);
    transport.setBounds (m.removeFromBottom (36)); m.removeFromBottom (7);
    const int w = (row.getWidth() - 12) / 3;
    padButton.setBounds (row.removeFromLeft (w)); row.removeFromLeft (6);
    starButton.setBounds (row.removeFromLeft (w)); row.removeFromLeft (6);
    similarButton.setBounds (row);
    specimen->setBounds (m);
    savePanel->setBounds (getLocalBounds());
}

// ===================================================================================== header display
void PresetDisplay::paint (juce::Graphics& g)
{
    Theme::lcdWindow (g, getLocalBounds().toFloat());
    const auto* p = lib->find (proc.currentPresetId());
    auto nm = proc.currentPresetName(); if (nm.isEmpty()) nm = T ("Library öffnen");
    auto r = getLocalBounds().toFloat().reduced (10, 3);
    const auto star = r.removeFromRight (26);
    const bool fav = p != nullptr && lib->isFavourite (p->id);
    g.setColour (Colours::lcdInk.withAlpha (p == nullptr ? 0.25f : 1.0f)); g.setFont (Theme::browser (21.0f)); g.drawText (fav ? kStar : kStarOpen, star, juce::Justification::centred);
    if (p != nullptr)
    {
        g.setColour (Colours::lcdInk.withAlpha (0.75f)); g.setFont (Theme::browser (11.5f, true));
        g.drawText (Theme::upper (p->category) + kDot + p->worlds[0], r.removeFromBottom (13), juce::Justification::centredLeft, true);
    }
    g.setColour (Colours::lcdInk); g.setFont (Theme::browser (18.0f, true)); g.drawFittedText (nm, r.toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
}

void PresetDisplay::mouseUp (const juce::MouseEvent& e)
{
    if (! getLocalBounds().toFloat().contains (e.position)) return;
    if (e.position.x > getWidth() - 38 && lib->find (proc.currentPresetId()) != nullptr) { const auto id = proc.currentPresetId(); lib->setFavourite (id, ! lib->isFavourite (id)); if (proc.onPresetLoaded) proc.onPresetLoaded(); }
    else if (onOpen) onOpen();
}
