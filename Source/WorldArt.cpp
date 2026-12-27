#include "WorldArt.h"
#include "UiComponents.h"

namespace ef
{
namespace
{
constexpr float kPi2 = juce::MathConstants<float>::twoPi;
using P = juce::Point<float>;
using R = juce::Rectangle<float>;

struct Mood { juce::uint32 top, bottom, accent, light; };
const Mood moods[] = {
    { 0xff2a2f5c, 0xff101634, 0xff86cfc9, 0xffeae0c8 },   // all worlds
    { 0xff5b2f3a, 0xff1d1526, 0xffe2824e, 0xffffd9a0 },   // Spannungswerk
    { 0xff1f4c6b, 0xff0d1c3a, 0xff7fd0e6, 0xffe6fbff },   // Glasfaser
    { 0xff7a5a3c, 0xff33241f, 0xffd9a35a, 0xfff2e2bd },   // Bandsalat
    { 0xff4a3a72, 0xff191a3e, 0xffd2668c, 0xffffd1dc },   // Studio A
    { 0xff27503f, 0xff0e211f, 0xff9ccf6a, 0xffe3f7c0 },   // Kellerlabor
    { 0xff5a2030, 0xff190c18, 0xffff6a55, 0xffffe3c4 },   // Starkstrom
    { 0xff3b2a80, 0xff120d30, 0xffc873d8, 0xffffe0ff },   // Strobo
    { 0xff24406f, 0xff0a1130, 0xff9fb4ea, 0xfff1f0ff },   // Schwerelos
    { 0xff45663d, 0xff17261d, 0xffb5c65a, 0xfff0f1c4 },   // Biotop
    { 0xff8a3f2c, 0xff2c1518, 0xfff0a04a, 0xffffe3a6 },   // Glut
    { 0xff6b2f6e, 0xff14123a, 0xffff7fa6, 0xffffd58a },   // Neonleinwand
    { 0xff6a3a2a, 0xff231318, 0xffd79a62, 0xfff7e3c2 },   // Kammerspiel
    { 0xff2f6260, 0xff0f2329, 0xff74cbb4, 0xffe4fff2 },   // Petrischale
    { 0xff8a6238, 0xff362116, 0xffe8bd74, 0xfffff0cc },   // Instrumentarium
    { 0xff3c3b63, 0xff12122a, 0xfff2d37c, 0xfffff6d8 },   // Rampenlicht
    { 0xff74374f, 0xff25121f, 0xffee8fa0, 0xffffe2df },   // Stimmlabor
    { 0xff1e5a4d, 0xff0b201f, 0xff5fd6a0, 0xffe5ffe9 },   // Schaltkreis
    { 0xff56555f, 0xff1d1c25, 0xffc3a58d, 0xfff3e8da } }; // Rohmaterie

void line (juce::Graphics& g, const juce::Path& p, juce::Colour c, float w)
{
    g.setColour (c.withAlpha (0.18f)); g.strokePath (p, { w * 3.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
    g.setColour (c);                   g.strokePath (p, { w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
}
void dot (juce::Graphics& g, P c, float r, juce::Colour col, float glow = 2.6f)
{
    if (glow > 1) { g.setColour (col.withMultipliedAlpha (0.2f)); g.fillEllipse (R (r * 2 * glow, r * 2 * glow).withCentre (c)); }
    g.setColour (col); g.fillEllipse (R (r * 2, r * 2).withCentre (c));
}
void halo (juce::Graphics& g, P c, float r, juce::Colour col, float a)
{
    juce::ColourGradient h (col.withAlpha (a), c, col.withAlpha (0.0f), c.translated (r, 0), true);
    h.addColour (0.45, col.withAlpha (a * 0.35f));
    g.setGradientFill (h); g.fillEllipse (R (r * 2, r * 2).withCentre (c));
}
float hash (int i) { return std::fmod (std::abs (std::sin ((float) i * 12.9898f) * 43758.547f), 1.0f); }
float frac (float x) { return x - std::floor (x); }

void branch (juce::Graphics& g, P a, float ang, float len, int depth, float t, juce::Colour c, juce::Colour tip, float sway)
{
    const float an = ang + std::sin (t * 1.1f + depth * 0.9f + a.x * 0.03f) * sway;
    const P b = a + P (std::cos (an), std::sin (an)) * len;
    g.setColour (c.interpolatedWith (tip, 1.0f - depth / 6.0f)); g.drawLine ({ a, b }, 0.7f + depth * 0.5f);
    if (depth == 0) { dot (g, b, 1.7f, tip, 2.4f); return; }
    branch (g, b, an - 0.42f, len * 0.76f, depth - 1, t, c, tip, sway);
    branch (g, b, an + 0.36f, len * 0.72f, depth - 1, t, c, tip, sway);
}
}

juce::Colour WorldArt::accent (int w) { return juce::Colour (moods[juce::jlimit (0, 18, w + 1)].accent); }

void WorldArt::paint (juce::Graphics& g, R r, int world, float t, float e)
{
    const auto& m = moods[juce::jlimit (0, 18, world + 1)];
    const juce::Colour ac (m.accent), li (m.light), ink = Colours::ink;
    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (r.toNearestInt());
    juce::ColourGradient bg (juce::Colour (m.top), r.getCentreX(), r.getY(), juce::Colour (m.bottom), r.getCentreX(), r.getBottom(), false);
    g.setGradientFill (bg); g.fillRect (r);
    const float w = r.getWidth(), h = r.getHeight(), x0 = r.getX(), y0 = r.getY();
    const P c (r.getCentreX(), r.getCentreY());
    auto at = [&] (float fx, float fy) { return P (x0 + fx * w, y0 + fy * h); };

    switch (world)
    {
        case -1:   // the CELL cell, orbited by eighteen small worlds
        {
            halo (g, c, h * 0.75f, ac, 0.35f + 0.2f * e);
            for (int i = 0; i < 18; ++i)
            {
                const float a = kPi2 * i / 18 + t * 0.12f, k = 0.62f + 0.08f * std::sin (t * 0.7f + i);
                dot (g, c + P (std::cos (a) * w * 0.42f * k * 1.3f, std::sin (a) * h * 0.62f * k), 2.2f + hash (i) * 1.8f, accent (i), 2.8f);
            }
            juce::Path p;
            for (int i = 0; i <= 90; ++i)
            {
                const float a = kPi2 * i / 90, rr = h * 0.27f * (1 + 0.07f * std::sin (a * 5 + t) + 0.05f * std::sin (a * 3 - t * 1.4f) + 0.05f * e * std::sin (a * 11 + t * 6));
                const P q = c + P (std::cos (a), std::sin (a)) * rr; if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
            }
            p.closeSubPath(); g.setColour (ac.withAlpha (0.25f)); g.fillPath (p); line (g, p, ac, 1.6f);
            dot (g, c + P (std::sin (t * 0.6f) * 4, std::cos (t * 0.5f) * 3), h * 0.09f, li, 1.7f);
            break;
        }
        case 0:    // glowing filaments of three valves with a wave running through them
        {
            for (int i = 0; i < 3; ++i)
            {
                const P v = at (0.22f + 0.28f * i, 0.5f); const float vw = w * 0.17f, vh = h * 0.72f;
                const float glow = 0.55f + 0.2f * std::sin (t * 2 + i * 1.7f) + 0.25f * e;
                halo (g, v.translated (0, h * 0.05f), vh * 0.7f, ac, 0.55f * glow);
                juce::Path b; b.addRoundedRectangle (v.x - vw / 2, v.y - vh * 0.5f, vw, vh * 0.86f, vw * 0.48f, vw * 0.48f, true, true, false, false);
                g.setColour (li.withAlpha (0.12f)); g.fillPath (b); g.setColour (li.withAlpha (0.55f)); g.strokePath (b, juce::PathStrokeType (1.2f));
                g.setColour (ink); g.fillRect (v.x - vw * 0.42f, v.y + vh * 0.36f, vw * 0.84f, vh * 0.12f);
                juce::Path f; for (int k = 0; k <= 24; ++k) { const P q (v.x + std::sin (k * 0.9f) * vw * 0.2f, v.y + vh * (0.3f - 0.55f * k / 24.0f)); if (k == 0) f.startNewSubPath (q); else f.lineTo (q); }
                line (g, f, li.interpolatedWith (ac, 0.4f).withAlpha (juce::jlimit (0.3f, 1.0f, glow)), 1.3f);
                g.setColour (juce::Colours::white.withAlpha (0.3f)); g.fillEllipse (v.x - vw * 0.32f, v.y - vh * 0.4f, vw * 0.12f, vh * 0.35f);
            }
            juce::Path s; for (int i = 0; i <= 80; ++i) { const float u = i / 80.0f, y = std::tanh (3 * std::sin (u * 14 - t * 3)) * h * (0.08f + 0.07f * e); const P q = at (u, 0.86f).translated (0, y * 0.6f); if (i == 0) s.startNewSubPath (q); else s.lineTo (q); }
            line (g, s, ac, 1.5f);
            break;
        }
        case 1:    // fan of glass fibres, light pulses travel to the tips
            for (int i = 0; i < 30; ++i)
            {
                const float u = i / 29.0f, sw = std::sin (t * 0.8f + i * 0.5f) * 0.015f;
                const P a = at (0.5f + (u - 0.5f) * 0.08f, 1.04f), b = at (0.06f + 0.88f * u + sw, 0.52f - 0.36f * std::sin (u * juce::MathConstants<float>::pi) + 0.18f * hash (i)), k = at (0.5f + (u - 0.5f) * 0.3f, 0.45f);
                juce::Path p; p.startNewSubPath (a); p.quadraticTo (k, b);
                g.setColour (ac.withAlpha (0.35f)); g.strokePath (p, juce::PathStrokeType (0.9f));
                const float ph = frac (t * (0.35f + 0.4f * e) + hash (i + 9)); const float q = 1 - ph;
                dot (g, a * (q * q) + k * (2 * q * ph) + b * (ph * ph), 1.2f, li, 2.6f);
                dot (g, b, 1.6f + 0.9f * std::pow (ph, 4.0f), ac.interpolatedWith (li, ph), 3.0f);
            }
            break;
        case 2:    // cassette with turning reels and tape running wild
        {
            juce::Path sp; for (int i = 0; i <= 140; ++i) { const float u = i / 140.0f; const P q = at (0.02f + 0.96f * u, 0.72f + 0.2f * std::sin (u * 17 + t * 0.6f) * std::sin (u * 5 + 1)); if (i == 0) sp.startNewSubPath (q); else sp.lineTo (q); }
            g.setColour (ink.withAlpha (0.8f)); g.strokePath (sp, juce::PathStrokeType (3.0f)); g.setColour (ac.withAlpha (0.6f)); g.strokePath (sp, juce::PathStrokeType (0.9f));
            auto cas = R (h * 1.05f, h * 0.64f).withCentre (at (0.5f, 0.42f));
            g.setColour (ink); g.fillRoundedRectangle (cas.expanded (1.5f), 6); g.setColour (li.darker (0.12f)); g.fillRoundedRectangle (cas, 5);
            Theme::stripes (g, cas.withTrimmedTop (cas.getHeight() * 0.12f).withHeight (cas.getHeight() * 0.18f).reduced (6, 0), { Colours::synth, Colours::amber, Colours::import });
            auto win = cas.withSizeKeepingCentre (cas.getWidth() * 0.72f, cas.getHeight() * 0.36f).translated (0, cas.getHeight() * 0.08f);
            g.setColour (ink); g.fillRoundedRectangle (win, win.getHeight() / 2);
            for (int s = 0; s < 2; ++s)
            {
                const P k (s == 0 ? win.getX() + win.getHeight() / 2 : win.getRight() - win.getHeight() / 2, win.getCentreY()); const float rr = win.getHeight() * 0.36f;
                g.setColour (li); g.fillEllipse (R (rr * 2, rr * 2).withCentre (k)); g.setColour (ink);
                for (int q = 0; q < 6; ++q) { const float a = t * (1.6f + e * 3) + q * kPi2 / 6; g.drawLine ({ k + P (std::cos (a), std::sin (a)) * rr * 0.35f, k + P (std::cos (a), std::sin (a)) * rr }, 2.0f); }
            }
            break;
        }
        case 3:    // skyline made of level meters
            halo (g, at (0.72f, 0.34f), h * 0.5f, li, 0.35f); dot (g, at (0.72f, 0.34f), h * 0.15f, li, 1.3f);
            for (int layer = 0; layer < 2; ++layer)
                for (int i = 0; i < 15; ++i)
                {
                    const float bw = w / 15, base = 0.28f + 0.42f * hash (i * 3 + layer * 71), lv = layer == 0 ? base + 0.16f : base * (0.75f + 0.2f * std::sin (t * (2 + hash (i) * 3) + i) * (0.5f + e));
                    auto b = R (x0 + i * bw + 1, r.getBottom() - lv * h * 0.85f, bw - 2, lv * h * 0.85f);
                    if (layer == 0) { g.setColour (juce::Colour (m.bottom).brighter (0.12f)); g.fillRect (b); continue; }
                    g.setColour (ink); g.fillRect (b);
                    for (float y = r.getBottom() - 5; y > b.getY() + 3; y -= 5.0f)
                    {
                        const float u = (r.getBottom() - y) / (h * 0.8f);
                        g.setColour (u > 0.62f ? Colours::amber : ac.interpolatedWith (Colours::import, juce::jlimit (0.0f, 1.0f, 1 - u * 1.7f)));
                        g.fillRect (b.getX() + 1.5f, y, b.getWidth() - 3, 2.8f);
                    }
                }
            break;
        case 4:    // test tubes, bubbling
            for (int i = 0; i < 5; ++i)
            {
                const P o = at (0.14f + 0.18f * i, 0.5f); const float tw = w * 0.1f, th = h * (0.64f + 0.14f * hash (i + 2)), fill = 0.45f + 0.25f * hash (i * 5);
                const auto lc = i % 2 ? ac : ac.withRotatedHue (0.16f + 0.05f * i);
                auto tube = R (tw, th).withCentre (o);
                halo (g, { o.x, tube.getBottom() - th * fill * 0.5f }, tw * 1.5f, lc, 0.3f + 0.2f * e);
                juce::Path liq; auto lr = tube.withTop (tube.getBottom() - th * fill);
                liq.startNewSubPath (lr.getX(), lr.getY() + std::sin (t * 2 + i) * 2); liq.quadraticTo (lr.getCentreX(), lr.getY() - std::sin (t * 2 + i) * 3, lr.getRight(), lr.getY() - std::sin (t * 2 + i) * 2);
                liq.lineTo (lr.getRight(), lr.getBottom() - tw / 2); liq.addCentredArc (o.x, lr.getBottom() - tw / 2, tw / 2, tw / 2, 0, juce::MathConstants<float>::halfPi, juce::MathConstants<float>::pi * 1.5f); liq.closeSubPath();
                g.setColour (lc.withAlpha (0.75f)); g.fillPath (liq);
                for (int b = 0; b < 5; ++b) { const float u = frac (t * (0.25f + 0.3f * e) * (0.6f + hash (b + i * 7)) + hash (b * 3 + i)); g.setColour (li.withAlpha (0.8f * (1 - u))); g.drawEllipse (R (3.0f + b, 3.0f + b).withCentre ({ o.x + (hash (b + i) - 0.5f) * tw * 0.55f, lr.getBottom() - 6 - u * (lr.getHeight() - 6) }), 1.0f); }
                juce::Path gl; gl.addRoundedRectangle (tube.getX(), tube.getY(), tw, th, tw * 0.5f, tw * 0.5f, false, false, true, true);
                g.setColour (li.withAlpha (0.7f)); g.strokePath (gl, juce::PathStrokeType (1.3f)); g.fillRect (tube.getX() - 2, tube.getY() - 1.5f, tw + 4, 2.5f);
                g.setColour (juce::Colours::white.withAlpha (0.3f)); g.fillRect (tube.getX() + 3, tube.getY() + 6, 1.8f, th * 0.6f);
            }
            break;
        case 5:    // lightning between two electrodes
        {
            const P a = at (0.13f, 0.5f), b = at (0.87f, 0.5f); const int step = (int) (t * (7 + 9 * e));
            halo (g, c, h * 0.8f, ac, 0.3f + 0.25f * hash (step) + 0.2f * e);
            for (int k = 0; k < 4; ++k)
            {
                juce::Path p; p.startNewSubPath (a);
                for (int i = 1; i < 14; ++i) { const float u = i / 14.0f, env = std::sin (u * juce::MathConstants<float>::pi); p.lineTo (a + (b - a) * u + P (0, (hash (step * 31 + i * 7 + k * 101) - 0.5f) * h * 0.75f * env)); }
                p.lineTo (b); line (g, p, k == 0 ? li : ac.withAlpha (0.65f - 0.12f * k), k == 0 ? 1.8f : 1.0f);
            }
            for (auto q : { a, b })
            {
                for (int i = 0; i < 4; ++i) { auto d = R (w * 0.05f + 4, 5).withCentre (q.translated ((q.x < c.x ? -1 : 1) * 4.0f, 14.0f + i * 8)); g.setColour (ink); g.fillRoundedRectangle (d.expanded (1), 2); g.setColour (li.darker (0.35f)); g.fillRoundedRectangle (d, 2); }
                dot (g, q, h * 0.075f, li.darker (0.15f), 1.6f); g.setColour (juce::Colours::white.withAlpha (0.7f)); g.fillEllipse (R (4, 4).withCentre (q.translated (-2, -2)));
            }
            break;
        }
        case 6:    // sweeping club lights over a dance floor
            for (int i = 0; i < 6; ++i)
            {
                const P o = at (0.1f + 0.16f * i, -0.02f); const float a = juce::MathConstants<float>::halfPi + 0.55f * std::sin (t * (0.6f + 0.12f * i) + i * 1.3f), l = h * 1.25f, sp = 0.09f;
                const auto col = i % 3 == 0 ? ac : (i % 3 == 1 ? Colours::import : Colours::amber); const float al = 0.35f + 0.35f * std::pow (0.5f + 0.5f * std::sin (t * 4 + i * 2), 3.0f) * (0.4f + e);
                juce::Path p; p.addTriangle (o, o + P (std::cos (a - sp), std::sin (a - sp)) * l, o + P (std::cos (a + sp), std::sin (a + sp)) * l);
                juce::ColourGradient bm (col.withAlpha (juce::jmin (0.9f, al)), o, col.withAlpha (0.0f), o + P (std::cos (a), std::sin (a)) * l, false); g.setGradientFill (bm); g.fillPath (p); dot (g, o.translated (0, 3), 3, li);
            }
            for (int i = 0; i < 26; ++i)
            {
                const float hop = std::abs (std::sin (t * 3.6f + hash (i) * 2)) * h * 0.05f * (0.3f + e), hx = x0 + w * (i + 0.5f) / 26 + (hash (i) - 0.5f) * 6, hy = r.getBottom() - h * (0.11f + 0.1f * hash (i + 40)) - hop;
                g.setColour (ink); g.fillEllipse (R (9, 10).withCentre ({ hx, hy })); g.fillRoundedRectangle (hx - 7, hy + 5, 14, h * 0.4f, 5);
                if (i % 5 == 2) g.drawLine (hx + 5, hy + 9, hx + 10, hy - 11, 3.0f);
            }
            break;
        case 7:    // ringed planet in slow drift
        {
            for (int i = 0; i < 46; ++i) dot (g, at (frac (hash (i) + t * 0.004f * (1 + i % 3)), hash (i + 77)), 0.5f + hash (i + 5) * 0.8f, li.withAlpha (0.35f + 0.5f * (0.5f + 0.5f * std::sin (t * 1.5f + i))), 2.0f);
            const P o = at (0.56f, 0.5f + 0.02f * std::sin (t * 0.7f)); const float pr = h * 0.27f;
            halo (g, o, pr * 2.4f, ac, 0.4f + 0.2f * e);
            auto ring = [&] (bool front) { juce::Path p; for (int k = 0; k < 3; ++k) { p.addCentredArc (o.x, o.y, pr * (1.55f + 0.16f * k), pr * (0.36f + 0.04f * k), -0.32f, front ? juce::MathConstants<float>::halfPi : -juce::MathConstants<float>::halfPi, front ? juce::MathConstants<float>::pi * 1.5f : juce::MathConstants<float>::halfPi, true); } g.setColour (li.withAlpha (0.75f)); g.strokePath (p, juce::PathStrokeType (1.5f)); };
            ring (false);
            juce::ColourGradient pg (ac.brighter (0.4f), o.x - pr * 0.6f, o.y - pr * 0.6f, juce::Colour (m.bottom), o.x + pr, o.y + pr, true); g.setGradientFill (pg); g.fillEllipse (R (pr * 2, pr * 2).withCentre (o));
            ring (true);
            const float a = t * 0.35f; dot (g, o + P (std::cos (a) * pr * 2.3f, std::sin (a) * pr * 0.9f - 6), 3.4f, li, 2.0f);
            break;
        }
        case 8:    // fern-like growth, swaying with the output level
            halo (g, at (0.5f, 0.35f), h * 0.7f, li, 0.22f + 0.2f * e);
            for (int i = 0; i < 3; ++i) branch (g, at (0.24f + 0.26f * i, 1.02f), -juce::MathConstants<float>::halfPi + (i - 1) * 0.12f, h * (i == 1 ? 0.25f : 0.2f), 5, t + i, juce::Colour (m.bottom).brighter (0.25f), i == 1 ? li : ac, 0.035f + 0.05f * e);
            break;
        case 9:    // low sun, heat haze and embers
        {
            const P o = at (0.5f, 0.62f); const float pr = h * 0.34f;
            halo (g, o, pr * 2.6f, ac, 0.65f + 0.2f * e);
            juce::ColourGradient sg (li, o.x, o.y - pr, ac, o.x, o.y + pr, false); g.setGradientFill (sg); g.fillEllipse (R (pr * 2, pr * 2).withCentre (o));
            for (int i = 0; i < 6; ++i) { juce::Path p; const float y = o.y + pr * (0.05f + 0.2f * i); for (int k = 0; k <= 40; ++k) { const P q (x0 + w * k / 40.0f, y + std::sin (k * 0.5f + t * (1.2f + 0.2f * i) + i) * (1.5f + i * 0.5f)); if (k == 0) p.startNewSubPath (q); else p.lineTo (q); } g.setColour (juce::Colour (m.bottom).withAlpha (0.75f)); g.strokePath (p, juce::PathStrokeType (1.6f + i * 0.9f)); }
            for (int i = 0; i < 18; ++i) { const float u = frac (hash (i) + t * (0.05f + 0.09f * e) * (0.6f + hash (i + 3))); dot (g, at (hash (i + 31) + 0.03f * std::sin (t + i), 1 - u), 0.8f + hash (i) * 1.2f, li.withAlpha ((1 - u) * 0.9f), 2.6f); }
            break;
        }
        case 10:   // neon grid with a sliced sun
        {
            const float hy = y0 + h * 0.58f; const P o (c.x, hy - h * 0.1f); const float pr = h * 0.33f;
            halo (g, o, pr * 2.1f, ac, 0.4f + 0.2f * e);
            {
                juce::Graphics::ScopedSaveState s2 (g); juce::Path cp; cp.addEllipse (R (pr * 2, pr * 2).withCentre (o)); g.reduceClipRegion (cp); g.reduceClipRegion (juce::Rectangle<int> ((int) x0, (int) y0, (int) w + 1, (int) (hy - y0)));
                juce::ColourGradient sg (li, o.x, o.y - pr, ac, o.x, hy, false); g.setGradientFill (sg); g.fillRect (r);
                g.setColour (juce::Colour (m.top).darker (0.4f)); for (int i = 0; i < 5; ++i) { const float u = frac (i / 5.0f + t * 0.06f); g.fillRect (x0, o.y - pr * 0.2f + u * pr * 1.0f, w, 0.8f + u * 3.6f); }
            }
            g.setColour (juce::Colour (0xff0d0b26)); g.fillRect (r.withTop (hy));
            for (int i = -9; i <= 9; ++i) { g.setColour (ac.withAlpha (0.55f)); g.drawLine (c.x + i * w * 0.035f, hy, c.x + i * w * 0.19f, r.getBottom(), 1.0f); }
            for (int i = 0; i < 8; ++i) { const float u = frac (i / 8.0f + t * (0.12f + 0.2f * e)); g.setColour (ac.withAlpha (0.2f + 0.7f * u)); g.fillRect (x0, hy + u * u * (r.getBottom() - hy), w, 1.0f + u); }
            g.setColour (li); g.fillRect (x0, hy - 0.7f, w, 1.4f);
            break;
        }
        case 11:   // five strings under a bow, warm stage light
        {
            halo (g, at (0.3f, 0.2f), h * 0.9f, li, 0.25f + 0.15f * e);
            juce::Path body; body.startNewSubPath (at (0.0f, 0.95f)); body.cubicTo (at (0.2f, 0.62f), at (0.36f, 1.0f), at (0.5f, 0.82f)); body.cubicTo (at (0.66f, 0.64f), at (0.86f, 0.98f), at (1.0f, 0.74f)); body.lineTo (r.getBottomRight()); body.lineTo (r.getBottomLeft()); body.closeSubPath();
            g.setColour (juce::Colour (m.top).brighter (0.15f)); g.fillPath (body); g.setColour (ac.withAlpha (0.7f)); g.strokePath (body, juce::PathStrokeType (1.4f));
            const float bx = 0.5f + 0.24f * std::sin (t * 0.9f);
            for (int i = 0; i < 5; ++i)
            {
                juce::Path p; const float yy = 0.2f + 0.13f * i; const float amp = h * (0.012f + 0.03f * e) * (1 + 0.4f * std::sin (i * 2.0f));
                for (int k = 0; k <= 60; ++k) { const float u = k / 60.0f; const P q = at (u, yy + 0.05f * u).translated (0, std::sin (u * juce::MathConstants<float>::pi * (i + 1)) * std::sin (t * (11 + i * 2)) * amp); if (k == 0) p.startNewSubPath (q); else p.lineTo (q); }
                g.setColour (li.withAlpha (0.85f)); g.strokePath (p, juce::PathStrokeType (0.8f + 0.25f * i));
            }
            const P a = at (bx + 0.16f, -0.05f), b = at (bx - 0.16f, 1.05f);
            g.setColour (ink); g.drawLine ({ a.translated (6, 0), b.translated (6, 0) }, 4.5f); g.setColour (ac.darker (0.25f)); g.drawLine ({ a.translated (6, 0), b.translated (6, 0) }, 2.6f); g.setColour (li); g.drawLine ({ a, b }, 1.6f);
            break;
        }
        case 12:   // standing-wave figure in a petri dish
        {
            const float pr = h * 0.42f; halo (g, c, pr * 1.8f, ac, 0.3f + 0.2f * e);
            g.setColour (ac.withAlpha (0.14f)); g.fillEllipse (R (pr * 2, pr * 2).withCentre (c));
            const float n = 3.0f + 1.6f * std::sin (t * 0.13f), mm = 5.0f + 1.2f * std::cos (t * 0.11f);
            for (int i = 0; i < 620; ++i)
            {
                const float a = kPi2 * hash (i * 2 + 1), d = std::sqrt (hash (i * 2 + 7)); const float px = std::cos (a) * d, py = std::sin (a) * d;
                const float f = std::abs (std::cos (n * px * 3) * std::cos (mm * py * 3) - std::cos (mm * px * 3) * std::cos (n * py * 3));
                if (f < 0.24f) { const float s = 1.1f + (0.24f - f) * 4; g.setColour (li.withAlpha (0.45f + (0.24f - f) * 2)); g.fillEllipse (R (s, s).withCentre (c + P (px, py) * pr * 0.94f)); }
            }
            g.setColour (li.withAlpha (0.75f)); g.drawEllipse (R (pr * 2, pr * 2).withCentre (c), 1.6f); g.setColour (li.withAlpha (0.3f)); g.drawEllipse (R (pr * 2.14f, pr * 2.14f).withCentre (c), 1.0f);
            juce::Path hl; hl.addCentredArc (c.x, c.y, pr * 0.9f, pr * 0.9f, 0, -1.2f, -0.4f, true); g.setColour (juce::Colours::white.withAlpha (0.55f)); g.strokePath (hl, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            break;
        }
        case 13:   // sound hole with rosette and ringing strings
        {
            for (int i = 0; i < 12; ++i) { juce::Path p; const float y = y0 + h * (i + 0.4f) / 12; p.startNewSubPath (x0, y); p.cubicTo (x0 + w * 0.3f, y + 5 * std::sin (i * 2.0f), x0 + w * 0.7f, y - 6 * std::cos (i * 1.3f), x0 + w, y + 2); g.setColour (ink.withAlpha (0.14f)); g.strokePath (p, juce::PathStrokeType (1.2f)); }
            const float pr = h * 0.33f;
            for (int k = 0; k < 3; ++k) { g.setColour (k == 1 ? Colours::ink : li.withAlpha (0.8f)); g.drawEllipse (R (pr * (2.2f + 0.16f * k), pr * (2.2f + 0.16f * k)).withCentre (c), k == 1 ? 3.0f : 1.4f); }
            for (int i = 0; i < 40; ++i) { const float a = kPi2 * i / 40; dot (g, c + P (std::cos (a), std::sin (a)) * pr * 1.18f, 1.2f, i % 2 ? Colours::import : Colours::synth, 1); }
            juce::ColourGradient hg (juce::Colour (0xff140b0c), c, juce::Colour (0xff3a2016), c.translated (pr, 0), true); g.setGradientFill (hg); g.fillEllipse (R (pr * 2, pr * 2).withCentre (c));
            for (int i = 0; i < 6; ++i)
            {
                const float y = c.y + (i - 2.5f) * h * 0.095f, pl = std::exp (-2.2f * frac (t * 0.5f - i * 0.09f)) * h * (0.02f + 0.04f * e);
                juce::Path p; for (int k = 0; k <= 50; ++k) { const P q (x0 + w * k / 50.0f, y + std::sin (k / 50.0f * juce::MathConstants<float>::pi) * std::sin (t * (26 + i * 3)) * pl); if (k == 0) p.startNewSubPath (q); else p.lineTo (q); }
                g.setColour (ink.withAlpha (0.35f)); g.strokePath (p, juce::PathStrokeType (1.6f), juce::AffineTransform::translation (0, 2.2f)); g.setColour (li); g.strokePath (p, juce::PathStrokeType (1.7f - i * 0.17f));
            }
            break;
        }
        case 14:   // keyboard in the spotlight
        {
            const float sw = std::sin (t * 0.5f) * 0.12f; juce::Path cone; cone.addTriangle (at (0.5f + sw * 0.3f, -0.1f), at (0.2f + sw, 0.75f), at (0.8f + sw, 0.75f));
            juce::ColourGradient cg (li.withAlpha (0.7f), at (0.5f, -0.1f), li.withAlpha (0.05f), at (0.5f, 0.8f), false); g.setGradientFill (cg); g.fillPath (cone);
            for (int i = 0; i < 14; ++i) dot (g, at (frac (hash (i) + t * 0.01f), 0.6f * hash (i + 9)), 0.8f, li.withAlpha (0.5f), 2.2f);
            const int n = 14; const float ky = y0 + h * 0.6f, kw = w / n;
            for (int i = 0; i < n; ++i)
            {
                const float dn = std::pow (0.5f + 0.5f * std::sin (t * 2.2f - i * 0.9f), 10.0f) * (0.4f + 0.6f * e), lit = std::exp (-std::pow ((i + 0.5f) / n - 0.5f - sw, 2.0f) * 18);
                auto k = R (x0 + i * kw + 0.7f, ky + dn * 4, kw - 1.4f, h * 0.5f); g.setColour (li.darker (0.75f * (1 - lit))); g.fillRoundedRectangle (k, 2); if (dn > 0.02f) { g.setColour (ac.withAlpha (dn * 0.8f)); g.fillRoundedRectangle (k, 2); }
            }
            for (int i = 0; i < n; ++i) if (i % 7 != 2 && i % 7 != 6) { auto k = R (x0 + (i + 1) * kw - kw * 0.3f, ky, kw * 0.6f, h * 0.25f); g.setColour (ink); g.fillRoundedRectangle (k, 1.5f); g.setColour (juce::Colours::white.withAlpha (0.18f)); g.fillRect (k.reduced (1.5f, 0).withHeight (h * 0.19f).withWidth (1.5f)); }
            break;
        }
        case 15:   // singing lips with rings of sound
        {
            for (int i = 0; i < 6; ++i) { const float u = frac (i / 6.0f + t * (0.13f + 0.15f * e)); g.setColour (ac.withAlpha (0.65f * (1 - u))); g.drawEllipse (R (h * (0.5f + 2.0f * u), h * (0.36f + 1.2f * u)).withCentre (c), 1.7f); }
            const float op = h * (0.10f + 0.07f * (0.5f + 0.5f * std::sin (t * 2.1f)) + 0.08f * e), mw = h * 0.36f;
            juce::Path outer; outer.startNewSubPath (c.x - mw, c.y); outer.cubicTo (c.x - mw * 0.5f, c.y - op * 1.9f, c.x - mw * 0.2f, c.y - op * 2.3f, c.x, c.y - op * 1.75f); outer.cubicTo (c.x + mw * 0.2f, c.y - op * 2.3f, c.x + mw * 0.5f, c.y - op * 1.9f, c.x + mw, c.y); outer.cubicTo (c.x + mw * 0.5f, c.y + op * 2.5f, c.x - mw * 0.5f, c.y + op * 2.5f, c.x - mw, c.y); outer.closeSubPath();
            juce::ColourGradient lg (Colours::synth.brighter (0.15f), c.x, c.y - op * 2, Colours::synth.darker (0.45f), c.x, c.y + op * 2, false); g.setGradientFill (lg); g.fillPath (outer); g.setColour (ink); g.strokePath (outer, juce::PathStrokeType (1.6f));
            juce::Path in; in.startNewSubPath (c.x - mw * 0.8f, c.y); in.quadraticTo (c.x, c.y - op * 1.6f, c.x + mw * 0.8f, c.y); in.quadraticTo (c.x, c.y + op * 1.9f, c.x - mw * 0.8f, c.y); in.closeSubPath(); g.setColour (juce::Colour (0xff2a0d18)); g.fillPath (in);
            { juce::Graphics::ScopedSaveState s2 (g); g.reduceClipRegion (in); g.setColour (li); g.fillRoundedRectangle (c.x - mw * 0.45f, c.y - op * 1.3f, mw * 0.9f, op * 0.9f, 3); }
            g.setColour (juce::Colours::white.withAlpha (0.5f)); g.fillEllipse (c.x - mw * 0.25f, c.y + op * 1.15f, mw * 0.4f, op * 0.3f);
            break;
        }
        case 16:   // circuit board, pulses on the tracks
        {
            for (int i = 0; i < 13; ++i)
            {
                const bool left = i % 2 == 0; const float yy = 0.08f + 0.07f * i, kx = left ? 0.10f + 0.16f * hash (i) : 0.90f - 0.16f * hash (i), dy = (0.5f - yy) * 0.45f;
                const P a = at (left ? 0.0f : 1.0f, yy), b = at (kx, yy), d = at (left ? kx + 0.09f : kx - 0.09f, yy + dy), z = at (left ? 0.36f : 0.64f, yy + dy);
                juce::Path p; p.startNewSubPath (a); p.lineTo (b); p.lineTo (d); p.lineTo (z); g.setColour (ac.withAlpha (0.45f)); g.strokePath (p, juce::PathStrokeType (1.5f));
                const float len = p.getLength(), u = frac (t * (0.3f + 0.5f * e) + hash (i + 20)); dot (g, p.getPointAlongPath (len * u), 1.9f, li, 3.2f); g.setColour (ac); g.drawEllipse (R (5, 5).withCentre (b), 1.3f);
            }
            auto chip = R (w * 0.28f, h * 0.56f).withCentre (c); halo (g, c, h * 0.7f, ac, 0.2f + 0.3f * e);
            g.setColour (ink); g.fillRoundedRectangle (chip, 4); g.setColour (juce::Colours::white.withAlpha (0.12f)); g.drawRoundedRectangle (chip.reduced (2), 3, 1.0f);
            g.setColour (li.darker (0.2f)); for (int i = 0; i < 7; ++i) for (int s = 0; s < 2; ++s) g.fillRect (s ? chip.getRight() : chip.getX() - 5, chip.getY() + chip.getHeight() * (i + 0.7f) / 7.6f, 5.0f, 2.6f);
            for (int i = 0; i < 12; ++i) { const bool on = hash (i + (int) (t * 5) * 13) > 0.5f; Theme::led (g, { chip.getX() + chip.getWidth() * (0.2f + 0.2f * (i % 4)), chip.getY() + chip.getHeight() * (0.28f + 0.22f * (i / 4)) }, 2.4f, i % 3 == 0 ? Colours::amber : ac, on); }
            break;
        }
        case 17:   // cracked rock, glowing from inside
        default:
        {
            const float beat = std::exp (-3.0f * frac (t * 0.45f)); const P o = at (0.5f, 0.56f); halo (g, o, h * 0.85f, Colours::amber, 0.2f + 0.35f * beat + 0.2f * e);
            for (int i = 0; i < 3; ++i) { const float u = frac (t * 0.45f + i * 0.08f); g.setColour (li.withAlpha (0.4f * (1 - u))); g.drawEllipse (R (h * 2.2f * u, h * 1.1f * u).withCentre (o), 1.2f); }
            const int n = 9;
            for (int i = 0; i < n; ++i)
            {
                const float a0 = kPi2 * i / n + 0.2f, a1 = kPi2 * (i + 1) / n + 0.2f, r0 = h * (0.3f + 0.14f * hash (i + 3)), r1 = h * (0.3f + 0.14f * hash ((i + 1) % n + 3)), am = (a0 + a1) / 2, push = 2.0f + 5 * beat + 3 * e;
                const P off (std::cos (am) * push, std::sin (am) * push); juce::Path s; s.addTriangle (o + off + P (std::cos (am), std::sin (am)) * h * 0.05f, o + off + P (std::cos (a0) * r0 * 1.25f, std::sin (a0) * r0), o + off + P (std::cos (a1) * r1 * 1.25f, std::sin (a1) * r1));
                g.setColour (ac.interpolatedWith (juce::Colour (m.bottom), 0.25f + 0.6f * (0.5f + 0.5f * std::sin (am - 0.6f)))); g.fillPath (s); g.setColour (li.withAlpha (0.35f)); g.strokePath (s, juce::PathStrokeType (0.9f));
            }
            for (int i = 0; i < 16; ++i) { const float u = frac (t * 0.45f), a = kPi2 * hash (i + 50); dot (g, o + P (std::cos (a) * h * 1.2f, std::sin (a) * h * 0.7f) * (0.2f + u * (0.5f + hash (i) * 0.6f)), 1.4f * (1 - u) + 0.3f, li.withAlpha (1 - u), 2.4f); }
            break;
        }
    }
    // printed cel: paper grain and a soft vignette tie the pictures together
    Theme::grain (g, r, 0.10f);
    juce::ColourGradient v (juce::Colours::transparentBlack, c, juce::Colour (0xff080a1a).withAlpha (0.55f), P (x0, y0), true);
    v.addColour (0.6, juce::Colours::transparentBlack); g.setGradientFill (v); g.fillRect (r);
}
}
