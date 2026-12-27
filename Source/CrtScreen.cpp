#include "CrtScreen.h"
#include <cmath>

namespace ef
{
CrtScreen::CrtScreen (juce::Component& s) : stage (s)
{
    setOpaque (true);
    setOpaque (true);                            // hides the stage from normal painting
    setWantsKeyboardFocus (false);
    setMouseClickGrabsKeyboardFocus (false);     // clicks give focus to the control underneath, not to the glass
}

void CrtScreen::resized() { cache = {}; out = {}; repaint(); }

juce::Point<float> CrtScreen::toStage (juce::Point<float> q) const
{
    const float hw = getWidth() * 0.5f, hh = getHeight() * 0.5f;
    if (hw <= 0 || hh <= 0) return q;
    const float x = (q.x - hw) / hw, y = (q.y - hh) / hh;
    const float sx = x * (1.0f + curvature * y * y), sy = y * (1.0f + curvature * x * x);
    return { hw + sx * hw, hh + sy * hh };
}

juce::Point<float> CrtScreen::toDisplay (juce::Point<float> s) const
{
    // fixed-point iteration: q = s - (f(q) - q), converges quickly for small curvature
    auto q = s;
    for (int i = 0; i < 12; ++i) q = s - (toStage (q) - q);
    return q;
}

juce::Rectangle<int> CrtScreen::displayAreaFor (juce::Rectangle<int> a) const
{
    // display pixels that show stage area a: inverse-map its outline
    float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
    const auto fa = a.toFloat();
    for (int i = 0; i <= 8; ++i)
    {
        const float t = i / 8.0f;
        for (auto p : { juce::Point<float> (fa.getX() + t * fa.getWidth(), fa.getY()), juce::Point<float> (fa.getX() + t * fa.getWidth(), fa.getBottom()),
                        juce::Point<float> (fa.getX(), fa.getY() + t * fa.getHeight()), juce::Point<float> (fa.getRight(), fa.getY() + t * fa.getHeight()) })
        {
            const auto q = toDisplay (p);
            minX = std::min (minX, q.x); minY = std::min (minY, q.y); maxX = std::max (maxX, q.x); maxY = std::max (maxY, q.y);
        }
    }
    return juce::Rectangle<float>::leftTopRightBottom (minX, minY, maxX, maxY).getSmallestIntegerContainer().expanded (2).getIntersection (getLocalBounds());
}

void CrtScreen::renderStage (juce::Rectangle<int> area, float scale)
{
    area = area.getIntersection (getLocalBounds());
    if (area.isEmpty()) return;
    stats.stagePixels += (juce::int64) area.getWidth() * area.getHeight();
    juce::Graphics g (cache);
    g.addTransform (juce::AffineTransform::scale (scale));
    g.reduceClipRegion (area);
    g.setOrigin (stage.getPosition());
    stage.paintEntireComponent (g, true);
}

void CrtScreen::paint (juce::Graphics& g)
{
    const double t0 = juce::Time::getMillisecondCounterHiRes();
    struct Done { CrtScreen& s; double t0; ~Done() { s.lastPaintMs = (float) (juce::Time::getMillisecondCounterHiRes() - t0); s.stats.ms += s.lastPaintMs; ++s.stats.paints; } } done { *this, t0 };
    const float scale = juce::jlimit (1.0f, 2.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const int pw = juce::roundToInt (getWidth() * scale), ph = juce::roundToInt (getHeight() * scale);
    if (pw <= 0 || ph <= 0) return;
    const auto clip = g.getClipBounds().getIntersection (getLocalBounds());
    if (clip.isEmpty()) return;
    if (stats.clips.size() < 64) stats.clips.add (clip);
    const bool fresh = ! cache.isValid() || cache.getWidth() != pw || cache.getHeight() != ph || cacheScale != scale;
    if (fresh)
    {
        cache = juce::Image (juce::Image::ARGB, pw, ph, true, juce::SoftwareImageType());
       #if JUCE_MAC
        out = juce::Image (juce::Image::ARGB, pw, ph, true, juce::NativeImageType());       // stays ready for the screen while only the snow moves
       #else
        out = juce::Image (juce::Image::ARGB, pw, ph, true, juce::SoftwareImageType());
       #endif
        cacheScale = scale;
        stageDirty.clear(); outDirty.clear();
        renderStage (getLocalBounds(), scale);
        outDirty.add (getLocalBounds());
    }
    else
    {
        // 1. bring the stage picture up to date where the stage really changed (and nowhere else)
        for (auto r : stageDirty) renderStage (r.expanded (2), scale);
        stageDirty.clear();
        if (! watching) { renderStage (clipToStageArea (clip), scale); outDirty.add (clip); }   // no change tracking: assume everything in the clip
    }

    // 2. warp: display pixels that show changed stage pixels (or all of the clip while the tube animates)
    if (anim != Anim::none) warp (clip, scale);
    else
    {
        juce::RectangleList<int> todo (outDirty);
        todo.clipTo (clip);
        for (auto r : todo) warp (r, scale);
        outDirty.subtract (clip);
    }
    g.drawImage (out, clip.getX(), clip.getY(), clip.getWidth(), clip.getHeight(),
                 juce::roundToInt (clip.getX() * scale), juce::roundToInt (clip.getY() * scale),
                 juce::roundToInt (clip.getWidth() * scale), juce::roundToInt (clip.getHeight() * scale));

    if (ambient != still) paintAmbient (g);

    // 3. glass: a soft curved reflection on the tube
    {
        const auto b = getLocalBounds().toFloat();
        juce::Graphics::ScopedSaveState ss (g);
        juce::Path refl;
        refl.startNewSubPath (b.getX() + b.getWidth() * 0.04f, b.getY() + b.getHeight() * 0.03f);
        refl.quadraticTo (b.getCentreX(), b.getY() - b.getHeight() * 0.01f, b.getRight() - b.getWidth() * 0.06f, b.getY() + b.getHeight() * 0.03f);
        refl.quadraticTo (b.getCentreX(), b.getY() + b.getHeight() * 0.09f, b.getX() + b.getWidth() * 0.04f, b.getY() + b.getHeight() * 0.03f);
        juce::ColourGradient rg (juce::Colours::white.withAlpha (0.05f), b.getCentreX(), b.getY(), juce::Colours::transparentWhite, b.getCentreX(), b.getY() + b.getHeight() * 0.09f, false);
        g.setGradientFill (rg); g.fillPath (refl);
    }
}

juce::Rectangle<int> CrtScreen::clipToStageArea (juce::Rectangle<int> clip) const
{
    float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
    const auto fc = clip.toFloat();
    for (int i = 0; i <= 8; ++i)
    {
        const float t = i / 8.0f;
        for (auto p : { juce::Point<float> (fc.getX() + t * fc.getWidth(), fc.getY()), juce::Point<float> (fc.getX() + t * fc.getWidth(), fc.getBottom()),
                        juce::Point<float> (fc.getX(), fc.getY() + t * fc.getHeight()), juce::Point<float> (fc.getRight(), fc.getY() + t * fc.getHeight()) })
        {
            const auto s = toStage (p);
            minX = std::min (minX, s.x); minY = std::min (minY, s.y); maxX = std::max (maxX, s.x); maxY = std::max (maxY, s.y);
        }
    }
    return juce::Rectangle<float>::leftTopRightBottom (minX, minY, maxX, maxY).getSmallestIntegerContainer().expanded (2);
}

// a stage component (or one of its children) asked to be repainted: refresh exactly the display pixels that show it
void CrtScreen::stageChanged (juce::Rectangle<int> stageLocal)
{
    const auto r = (stageLocal + stage.getPosition()).getIntersection (getLocalBounds());
    if (r.isEmpty()) return;
    if (stats.stageRects.size() < 64) stats.stageRects.add (r);
    stageDirty.add (r);
    const auto d = displayAreaFor (r);
    outDirty.add (d);
    repaint (d);
}

// The stage is covered by the opaque screen, so it never paints itself. This hook sees every repaint request
// of the stage and its children (JUCE routes them through the stage's cached image) and forwards them.
struct CrtScreen::StageWatcher : public juce::CachedComponentImage
{
    explicit StageWatcher (CrtScreen& c) : crt (c) {}
    void paint (juce::Graphics&) override {}
    bool invalidateAll() override { crt.stageChanged (crt.stage.getLocalBounds()); return false; }
    bool invalidate (const juce::Rectangle<int>& area) override { crt.stageChanged (area); return false; }
    void releaseResources() override {}
    CrtScreen& crt;
};

void CrtScreen::visibilityChanged()
{
    watching = isVisible();
    stage.setCachedComponentImage (watching ? new StageWatcher (*this) : nullptr);
    cache = {}; out = {};
    if (! watching) { anim = Anim::none; stage.repaint(); }
    ambientClock();
}

CrtScreen::~CrtScreen()
{
    if (watching) stage.setCachedComponentImage (nullptr);
}

void CrtScreen::warp (juce::Rectangle<int> area, float scale)
{
    const int pw = out.getWidth(), ph = out.getHeight();
    const int x0 = juce::jlimit (0, pw, (int) std::floor (area.getX() * scale)), x1 = juce::jlimit (0, pw, (int) std::ceil (area.getRight() * scale));
    const int y0 = juce::jlimit (0, ph, (int) std::floor (area.getY() * scale)), y1 = juce::jlimit (0, ph, (int) std::ceil (area.getBottom() * scale));
    if (x1 <= x0 || y1 <= y0) return;
    stats.pixels += (juce::int64) (x1 - x0) * (y1 - y0);
    {
        const juce::Image::BitmapData src (cache, juce::Image::BitmapData::readOnly);
        juce::Image::BitmapData dst (out, x0, y0, x1 - x0, y1 - y0, juce::Image::BitmapData::writeOnly);
        const float hw = pw * 0.5f, hh = ph * 0.5f, k = curvature;
        const float linePeriod = 3.0f * scale;   // scanline every 3 logical pixels, following the curve
        float lineGain[64];
        for (int i = 0; i < 64; ++i) lineGain[i] = 0.972f + 0.028f * std::cos (6.2831853f * i / 64.0f);
        const float lineScale = 64.0f / linePeriod;
        // animation state for this frame
        const float u = animT;
        float openY = 1.0f, flash = 0.0f, jitterAmp = 0.0f, roll = 0.0f, noiseAmt = 0.0f;
        if (anim == Anim::powerOn)
        {
            // 0-0.22: a thin bright line; then it opens vertically with an overshoot glow
            const float o = u < 0.22f ? 0.0f : (u - 0.22f) / 0.78f;
            const float e = 1.0f - std::pow (1.0f - o, 3.0f);
            openY = std::max (0.006f, e);
            flash = (1.0f - e) * 1.6f + 0.25f * std::max (0.0f, 1.0f - u * 3.0f);
            noiseAmt = 0.25f * (1.0f - u);
        }
        else if (anim == Anim::channel)
        {
            const float d = (1.0f - u) * (1.0f - u);
            jitterAmp = 0.0035f * d; roll = 0.05f * d; noiseAmt = 0.22f * d; flash = 0.12f * d;
        }
        else if (anim == Anim::powerOff)
        {
            // the picture folds into a line, the line into a dot
            openY = std::max (0.004f, std::pow (1.0f - std::min (1.0f, u / 0.55f), 3.0f)); flash = 1.4f * u;
            noiseAmt = 0.12f * u;
        }
        const float openX = anim == Anim::powerOff && u > 0.5f ? std::max (0.004f, std::pow (1.0f - (u - 0.5f) / 0.5f, 2.0f)) : 1.0f;
        const bool animating = anim != Anim::none;
        const float ty0 = tearLeft > 0 ? (tearAt - tearSize * 0.5f) * (float) ph : -1.0f, ty1 = tearLeft > 0 ? (tearAt + tearSize * 0.5f) * (float) ph : -1.0f;
        const juce::uint32 seed = frameNo * 2654435761u;
        constexpr juce::uint64 glow = 42;
        const float lineScale256 = lineScale / 256.0f;
        for (auto* v : { &rowX0, &rowY0, &rowGain, &rowBorder }) v->resize ((size_t) std::max (1, x1 - x0));
        for (int y = y0; y < y1; ++y)
        {
            const float ny = (y + 0.5f - hh) / hh;
            const float rowX = 1.0f + k * ny * ny;
            // per-row horizontal tear during a channel change
            float rowShift = 0.0f;
            if (jitterAmp > 0)
            {
                const juce::uint32 h = (juce::uint32) ((y / (int) std::max (1.0f, 3.0f * scale)) * 0x9E3779B1u) ^ seed;
                rowShift = jitterAmp * (((h >> 8) & 1023) / 511.5f - 1.0f) * ((h & 15) == 0 ? 2.5f : 1.0f);
            }
            if ((float) y >= ty0 && (float) y < ty1)
            {
                // a strip that lost its horizontal hold: strongest in the middle, every line a little different
                const float v = ((float) y - ty0) / (ty1 - ty0), win = std::sin (3.14159265f * v);
                const juce::uint32 h = ((juce::uint32) ((float) y / (2.0f * scale)) * 0x9E3779B1u) ^ seed;
                rowShift += win * win * (0.010f * std::sin (v * 9.0f + (float) (seed >> 28)) + 0.006f * ((float) ((h >> 9) & 1023) / 511.5f - 1.0f));
            }
            auto* d = reinterpret_cast<juce::uint32*> (dst.getLinePointer (y - y0));
            if (! animating)
            {
                // still picture: the whole row's geometry first (vectorised by the compiler), then the pixels
                const int n = x1 - x0; const float gy = 1.0f / hw, edgeScale = hw * 0.5f / scale;
                auto* gx = rowX0.data(); auto* gyA = rowY0.data(); auto* gg = rowGain.data(); auto* gb = rowBorder.data();
                for (int i = 0; i < n; ++i)
                {
                    const float nx = ((float) (x0 + i) + 0.5f - hw) * gy, nx2 = nx * nx;
                    const float sx = nx * rowX + rowShift, sy = ny * (1.0f + k * nx2);
                    const float ex = 1.0f - std::abs (sx), ey = 1.0f - std::abs (sy), edge = ex < ey ? ex : ey;
                    const float b0 = edge * edgeScale, b1 = b0 < 1.0f ? b0 : 1.0f, b2 = b1 > 0.0f ? b1 : 0.0f;
                    const float r2 = nx2 * 0.8f + ny * ny;
                    gb[i] = b2; gg[i] = b2 * (1.0f - 0.06f * r2 * r2) * 256.0f;
                    gx[i] = (sx * hw + hw - 0.5f) * 256.0f; gyA[i] = (sy * hh + hh - 0.5f) * 256.0f;
                }
                for (int i = 0; i < n; ++i)
                {
                    if (gb[i] <= 0.0f) { d[i] = 0xff07090f; continue; }
                    const int qx = juce::jlimit (0, (pw - 1) * 256 - 1, (int) gx[i]), qy = juce::jlimit (0, (ph - 1) * 256 - 1, (int) gyA[i]);
                    const juce::uint32 fx = (juce::uint32) (qx & 255), fy = (juce::uint32) (qy & 255);
                    const auto* r0 = reinterpret_cast<const juce::uint32*> (src.data + (qy >> 8) * src.lineStride) + (qx >> 8);
                    const auto* r1 = reinterpret_cast<const juce::uint32*> (reinterpret_cast<const juce::uint8*> (r0) + src.lineStride);
                    // all four channels at once in one 64-bit word
                    auto wide = [] (juce::uint32 p) { return ((juce::uint64) (p & 0xff00ff00u) << 24) | (p & 0x00ff00ffu); };
                    const juce::uint64 mask = 0x00ff00ff00ff00ffull;
                    const juce::uint64 t = ((wide (r0[0]) * (256 - fx) + wide (r0[1]) * fx) >> 8) & mask, u2 = ((wide (r1[0]) * (256 - fx) + wide (r1[1]) * fx) >> 8) & mask;
                    juce::uint64 v = ((t * (256 - fy) + u2 * fy) >> 8) & mask;
                    v = ((v * std::min (254u, (juce::uint32) (gg[i] * lineGain[((int) (gyA[i] * lineScale256)) & 63]))) >> 8) & mask;
                    // a tube glows: a sixth more light than the flat picture, bright parts run into white without wrapping round
                    v += ((v * glow) >> 8) & mask; { const juce::uint64 o = (v >> 8) & 0x0001000100010001ull; v = (v | ((o << 8) - o)) & mask; }
                    juce::uint32 pix = (juce::uint32) (v & 0x00ff00ffu) | ((juce::uint32) (v >> 24) & 0x0000ff00u);
                    if (gb[i] < 1.0f) { const juce::uint32 bg = (juce::uint32) ((1.0f - gb[i]) * 15.0f); pix += (bg / 2 << 16) + ((bg / 2 + 1) << 8) + bg; }
                    else pix += 0x100;
                    d[i] = 0xff000000u | pix;
                }
                continue;
            }
            for (int x = x0; x < x1; ++x)
            {
                const float nx = (x + 0.5f - hw) / hw;
                float sx = nx * rowX, sy = ny * (1.0f + k * nx * nx);
                if (animating)
                {
                    sx = (sx + rowShift) / openX;
                    sy = sy / openY + roll;
                    if (roll != 0.0f) { if (sy > 1.0f) sy -= 2.0f; else if (sy < -1.0f) sy += 2.0f; }
                }
                // soft dark border where the curved picture ends, plus tube vignette
                const float edge = std::min (1.0f - std::abs (sx), 1.0f - std::abs (sy));
                if (edge <= 0.0f) { d[x - x0] = 0xff07090f; continue; }
                const float border = std::min (1.0f, edge * hw * 0.5f / scale);          // ~2 px anti-aliased edge
                const float r2 = nx * nx * 0.8f + ny * ny;
                const float px = (sx * hw + hw) - 0.5f, py = (sy * hh + hh) - 0.5f;
                const float gain = border * (1.0f - 0.06f * r2 * r2) * lineGain[((int) (py * lineScale)) & 63];
                const int ix = juce::jlimit (0, pw - 2, (int) px), iy = juce::jlimit (0, ph - 2, (int) py);
                const int fx = juce::jlimit (0, 256, (int) ((px - ix) * 256.0f)), fy = juce::jlimit (0, 256, (int) ((py - iy) * 256.0f));
                const auto* r0 = reinterpret_cast<const juce::uint32*> (src.getLinePointer (iy)) + ix;
                const auto* r1 = reinterpret_cast<const juce::uint32*> (src.getLinePointer (iy + 1)) + ix;
                // bilinear in 8.8 fixed point on two channel pairs at once (R|B and G)
                const juce::uint32 a = r0[0], b = r0[1], c = r1[0], e = r1[1];
                auto lerp2 = [] (juce::uint32 p, juce::uint32 q, juce::uint32 f) -> juce::uint32
                {
                    const juce::uint32 rbP = p & 0x00ff00ffu, gP = (p >> 8) & 0x000000ffu;
                    const juce::uint32 rbQ = q & 0x00ff00ffu, gQ = (q >> 8) & 0x000000ffu;
                    const juce::uint32 rb = ((rbP * (256 - f) + rbQ * f) >> 8) & 0x00ff00ffu;
                    const juce::uint32 gg = ((gP * (256 - f) + gQ * f) >> 8) & 0xffu;
                    return rb | (gg << 8);
                };
                const juce::uint32 top = lerp2 (a, b, (juce::uint32) fx), bot = lerp2 (c, e, (juce::uint32) fx);
                const juce::uint32 pix = lerp2 (top, bot, (juce::uint32) fy);
                const int gi = (int) (gain * (256.0f + (float) glow));
                const int bg = (int) ((1.0f - border) * 15.0f);
                int rr = ((int) ((pix >> 16) & 255) * gi >> 8) + bg / 2, gg = ((int) ((pix >> 8) & 255) * gi >> 8) + bg / 2 + 1, bb = ((int) (pix & 255) * gi >> 8) + bg;
                if (animating)
                {
                    const juce::uint32 nh = ((juce::uint32) x * 73856093u) ^ ((juce::uint32) y * 19349663u) ^ seed;
                    const int nz = (int) (((nh >> 7) & 255) - 128) * (int) (noiseAmt * 256.0f) >> 8;
                    const int fl = (int) (flash * 200.0f);
                    rr = std::max (0, rr + nz + fl); gg = std::max (0, gg + nz + fl); bb = std::max (0, bb + nz + fl + fl / 4);
                }
                d[x - x0] = 0xff000000u | ((juce::uint32) std::min (255, rr) << 16) | ((juce::uint32) std::min (255, gg) << 8) | (juce::uint32) std::min (255, bb);
            }
        }
    }
}

// ----------------------------------------------------------------- animations
void CrtScreen::playPowerOn()       { stageReadyForAnim = false; anim = Anim::powerOn; animStart = juce::Time::getMillisecondCounterHiRes(); animT = 0; startTimerHz (60); repaint(); }
void CrtScreen::playChannelSwitch() { if (anim == Anim::powerOn) return; stageReadyForAnim = false; anim = Anim::channel; animStart = juce::Time::getMillisecondCounterHiRes(); animT = 0; startTimerHz (60); repaint(); }

void CrtScreen::playPowerOff (std::function<void()> done) { afterOff = std::move (done); anim = Anim::powerOff; animStart = juce::Time::getMillisecondCounterHiRes(); animT = 0; startTimerHz (60); repaint(); }

// ----------------------------------------------------------------- the living picture
void CrtScreen::ambientClock()
{
    if (anim != Anim::none) return;                                                          // the animation runs the clock and hands it back
    if (ambient == still || ! isVisible()) { stopTimer(); if (tearLeft > 0) { tearLeft = 0; outDirty.add (tearArea); repaint (tearArea); } return; }
    // a slow machine gets fewer pictures instead of a slow user interface
    startTimerHz (cost > 16.0f ? 6 : (cost > 9.0f ? 10 : 15)); lastTick = juce::Time::getMillisecondCounterHiRes();
}

void CrtScreen::stepAmbient (float dt)
{
    const float amount = ambient == full ? 1.0f : 0.5f; ++frameNo;
    humPos += dt / 7.5f; if (humPos > 1.25f) humPos = -0.25f;
    flicker = 0.6f * flicker + 0.4f * (rnd.nextFloat() - 0.5f);
    snowNow = (snowNow + 1 + rnd.nextInt (4)) % 6; snowAt = { rnd.nextInt (256), rnd.nextInt (256) };
    for (auto& f : flecks) f.a -= dt * 9.0f;
    flecks.erase (std::remove_if (flecks.begin(), flecks.end(), [] (auto& f) { return f.a <= 0; }), flecks.end());
    for (int i = rnd.nextInt (ambient == full ? 7 : 3); --i >= 0;) flecks.push_back ({ rnd.nextFloat(), rnd.nextFloat(), 2.0f + rnd.nextFloat() * rnd.nextFloat() * 26.0f, 0.35f + 0.65f * rnd.nextFloat() });
    const auto old = tearArea; const bool was = tearLeft > 0;
    if (tearLeft > 0) { tearLeft -= dt; tearAt += dt * 0.10f; }
    else if ((nextTear -= dt) <= 0) { nextTear = (4.0f + 8.0f * rnd.nextFloat()) / amount; tearLeft = 0.16f + 0.30f * rnd.nextFloat(); tearAt = 0.08f + 0.8f * rnd.nextFloat(); tearSize = 0.025f + 0.05f * rnd.nextFloat(); }
    if (tearLeft > 0 || was)
    {
        tearArea = juce::Rectangle<float> (0, (tearAt - tearSize * 0.5f) * (float) getHeight() - 3, (float) getWidth(), tearSize * (float) getHeight() + 6).getSmallestIntegerContainer().getIntersection (getLocalBounds());
        outDirty.add (was ? tearArea.getUnion (old) : tearArea);
    }
}

void CrtScreen::showAmbientFrame (float seconds, bool tearing)
{
    ambient = full; for (float t = 0; t < seconds; t += 0.066f) stepAmbient (0.066f);
    tearLeft = tearing ? 0.2f : 0.0f; if (tearing) { tearAt = 0.36f; tearSize = 0.07f; }
    stopTimer(); outDirty.add (getLocalBounds()); repaint();
}

void CrtScreen::paintAmbient (juce::Graphics& g)
{
    if (snow[0].isNull())
        for (auto& im : snow)
        {
            // coarse, horizontally smeared grain, like the noise of a receiver behind its narrow video filter
            im = juce::Image (juce::Image::ARGB, 256, 256, true); juce::Image::BitmapData b (im, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < 256; ++y)
            {
                float v = 0;
                for (int x = 0; x < 256; ++x)
                {
                    v = 0.45f * v + 0.55f * (rnd.nextFloat() + rnd.nextFloat() - 1.0f);
                    const float a = juce::jlimit (0.0f, 1.0f, std::abs (v) * 1.25f); b.setPixelColour (x, y, (v > 0 ? juce::Colour (0xffe6f4ff) : juce::Colour (0xff02040c)).withAlpha (a));
                }
            }
        }
    const float amount = ambient == full ? 1.0f : 0.5f, w = (float) getWidth(), h = (float) getHeight(); const auto clip = g.getClipBounds();
    g.setTiledImageFill (snow[snowNow], -snowAt.x, -snowAt.y, 0.115f * amount); g.fillRect (clip);
    // hum bar: a wide soft band with a darker edge in front of it
    {
        const float y = humPos * h, half = h * 0.13f;
        juce::ColourGradient hum (juce::Colours::transparentWhite, 0, y - half, juce::Colours::transparentWhite, 0, y + half * 1.35f, false);
        hum.addColour (0.42, juce::Colour (0xffdff1ff).withAlpha (0.060f * amount)); hum.addColour (0.62, juce::Colour (0xffdff1ff).withAlpha (0.018f * amount)); hum.addColour (0.80, juce::Colour (0xff050a18).withAlpha (0.055f * amount));
        g.setGradientFill (hum); g.fillRect (juce::Rectangle<float> (0, y - half, w, half * 2.35f));
    }
    if (flicker > 0) { g.setColour (juce::Colours::white.withAlpha (juce::jlimit (0.0f, 0.03f, flicker * 0.05f * amount))); g.fillRect (clip); }
    for (auto& f : flecks)
    {
        g.setColour (juce::Colour (0xfff2f8ff).withAlpha (juce::jlimit (0.0f, 1.0f, f.a) * 0.42f * amount)); g.fillRect (f.x * w, f.y * h, f.w, 1.3f);
    }
    if (tearLeft > 0)
    {
        const auto t = juce::Rectangle<float> (0, (tearAt - tearSize * 0.5f) * h, w, tearSize * h);
        g.setColour (juce::Colour (0xffeaf6ff).withAlpha (0.05f)); g.fillRect (t);
        for (int i = 0; i < 26; ++i) { g.setColour (juce::Colours::white.withAlpha (0.10f + 0.30f * rnd.nextFloat())); g.fillRect (rnd.nextFloat() * w, t.getY() + rnd.nextFloat() * t.getHeight(), 10 + rnd.nextFloat() * 90, 1.2f); }
    }
}

void CrtScreen::timerCallback()
{
    if (anim == Anim::none)
    {
        if (ambient == still) { stopTimer(); return; }
        if (! isShowing()) return;
        const double now = juce::Time::getMillisecondCounterHiRes(); stepAmbient ((float) juce::jlimit (0.0, 0.2, (now - lastTick) * 0.001)); lastTick = now;
        const float before = cost; cost = 0.9f * cost + 0.1f * lastPaintMs; if ((before > 9.0f) != (cost > 9.0f) || (before > 16.0f) != (cost > 16.0f)) ambientClock();
        repaint(); return;
    }
    const double len = anim == Anim::powerOn ? 750.0 : (anim == Anim::powerOff ? 420.0 : 260.0);
    animT = (float) juce::jlimit (0.0, 1.0, (juce::Time::getMillisecondCounterHiRes() - animStart) / len);
    ++frameNo;
    if (animT >= 1.0f)
    {
        const bool off = anim == Anim::powerOff; anim = Anim::none; stopTimer(); outDirty.add (getLocalBounds()); ambientClock();
        if (off && afterOff) { auto f = std::move (afterOff); afterOff = nullptr; f(); return; }
    }
    repaint();
}

// ----------------------------------------------------------------- mouse
void CrtScreen::forward (const juce::MouseEvent& e, bool outside, bool buttonsReleased)
{
    auto* peer = getPeer();
    if (peer == nullptr) return;
    auto stagePos = outside ? juce::Point<float> (-100000.0f, -100000.0f) : toStage (e.getEventRelativeTo (this).position);
    const auto screen = outside ? stagePos : localPointToGlobal (stagePos);
    const auto inPeer = outside ? stagePos : peer->globalToLocal (screen);
    const juce::ScopedValueSetter<bool> svs (forwarding, true);
    // the event's own modifiers carry the pressed buttons; on mouse-up the released state is sent
    const auto mods = buttonsReleased ? e.mods.withoutMouseButtons() : e.mods;
    peer->handleMouseEvent (juce::MouseInputSource::InputSourceType::pen, inPeer, mods,
                            juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation, e.eventTime.toMilliseconds());
    updateMouseCursor();
}

void CrtScreen::mouseMove (const juce::MouseEvent& e)  { forward (e, false, true); }
void CrtScreen::mouseEnter (const juce::MouseEvent& e) { forward (e, false, true); }
void CrtScreen::mouseExit (const juce::MouseEvent& e)  { if (! e.mods.isAnyMouseButtonDown()) forward (e, true, true); }
void CrtScreen::mouseDown (const juce::MouseEvent& e)  { forward (e); }
void CrtScreen::mouseDrag (const juce::MouseEvent& e)  { forward (e); }
void CrtScreen::mouseUp (const juce::MouseEvent& e)    { forward (e, false, true); }

void CrtScreen::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (auto* peer = getPeer())
    {
        const auto inPeer = peer->globalToLocal (localPointToGlobal (toStage (e.getEventRelativeTo (this).position)));
        const juce::ScopedValueSetter<bool> svs (forwarding, true);
        peer->handleMouseWheel (juce::MouseInputSource::InputSourceType::pen, inPeer, e.eventTime.toMilliseconds(), w);
    }
}

void CrtScreen::mouseMagnify (const juce::MouseEvent& e, float f)
{
    if (auto* peer = getPeer())
    {
        const auto inPeer = peer->globalToLocal (localPointToGlobal (toStage (e.getEventRelativeTo (this).position)));
        const juce::ScopedValueSetter<bool> svs (forwarding, true);
        peer->handleMagnifyGesture (juce::MouseInputSource::InputSourceType::pen, inPeer, e.eventTime.toMilliseconds(), f);
    }
}

juce::Component* CrtScreen::hovered() const
{
    for (auto& s : juce::Desktop::getInstance().getMouseSources())
        if (s.isPen())
            if (auto* c = s.getComponentUnderMouse())
                if (stage.isParentOf (c)) return c;
    return nullptr;
}

juce::MouseCursor CrtScreen::getMouseCursor()
{
    if (auto* c = hovered()) return c->getMouseCursor();
    return juce::MouseCursor::NormalCursor;
}

juce::String CrtScreen::getTooltip()
{
    for (auto* c = hovered(); c != nullptr && c != &stage; c = c->getParentComponent())
        if (auto* t = dynamic_cast<juce::TooltipClient*> (c))
        {
            auto s = t->getTooltip();
            if (s.isNotEmpty()) return s;
        }
    return {};
}
} // namespace ef
