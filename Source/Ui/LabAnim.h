// Moving pictures of the sound import: the dish in which candidate sounds evolve, and result keys with a score bar. Part of PluginEditor.cpp.
#pragma once

// While CELL searches, every cell is a candidate. They swim, divide and die; the closer the best one gets to the original,
// the tighter they gather around the nucleus. When the search is done the four variants stay in the dish.
class EvolutionDish : public juce::Component, private juce::Timer
{
public:
    explicit EvolutionDish (EchoformProcessor& p) : proc (p) { for (int i = 0; i < 26; ++i) cells.push_back (fresh()); }
    std::function<void (int)> onPick; int picked = -1;
    juce::String howTo;
    void visibilityChanged() override { if (isVisible()) startTimerHz (30); else stopTimer(); }
    struct Cell { juce::Point<float> p, v; float r = 8, hue = 0, age = 0, life = 4, split = 0; };
    Cell fresh() { Cell c; const float a = rnd.nextFloat() * kTwoPi, d = 0.6f + 0.35f * rnd.nextFloat(); c.p = { std::cos (a) * d, std::sin (a) * d }; c.v = { rnd.nextFloat() - 0.5f, rnd.nextFloat() - 0.5f }; c.r = 0.035f + 0.045f * rnd.nextFloat(); c.hue = 0.42f + 0.20f * rnd.nextFloat(); c.life = 2.0f + 4 * rnd.nextFloat(); return c; }
    void step (float dt)
    {
        clock += dt; auto& mt = proc.getMatcher(); const bool run = mt.running(), done = ! run && ! mt.results().empty(); best += ((run || done ? (float) mt.bestScore() * 0.01f : 0.0f) - best) * 0.08f; energy += ((run ? 1.0f : 0.25f) - energy) * 0.06f; settled += ((done ? 1.0f : 0.0f) - settled) * 0.10f;
        const float ring = 0.86f - 0.62f * best;
        for (auto& c : cells)
        {
            c.age += dt * energy; const float d = std::max (0.02f, c.p.getDistanceFromOrigin()); const auto in = c.p / d;
            c.v += in * (ring - d) * dt * 2.6f + juce::Point<float> (-in.y, in.x) * dt * 0.35f + juce::Point<float> (rnd.nextFloat() - 0.5f, rnd.nextFloat() - 0.5f) * dt * 3.0f * energy; c.v *= 1 - 1.6f * dt; c.p += c.v * dt;
            if (c.p.getDistanceFromOrigin() > 0.93f) c.p = c.p / c.p.getDistanceFromOrigin() * 0.93f;
        }
        if (run) for (size_t i = 0; i < cells.size(); ++i) if (cells[i].age > cells[i].life) { if (rnd.nextFloat() < 0.5f && cells.size() < 44) { auto k = cells[i]; k.age = 0; k.split = 1; k.v = k.v * -1.0f + juce::Point<float> (rnd.nextFloat() - 0.5f, rnd.nextFloat() - 0.5f) * 0.6f; k.life = 1.5f + 3 * rnd.nextFloat(); k.hue = juce::jlimit (0.38f, 0.98f, k.hue + 0.1f * (rnd.nextFloat() - 0.4f)); cells[i].age = 0; cells[i].split = 1; cells.push_back (k); } else cells[i] = fresh(); }
        for (auto& c : cells) c.split = std::max (0.0f, c.split - dt * 1.4f); while (! run && cells.size() > 26) cells.pop_back();
        level += (juce::jlimit (0.0f, 1.0f, proc.outputLevel.load()) - level) * 0.4f; repaint();
    }
    void timerCallback() override { step (1.0f / 30); }
    juce::Point<float> variantAt (int i) const { const float a = -1.57f + kTwoPi * (float) i / 4 + 0.12f * std::sin (clock * 0.5f + (float) i); return centre + juce::Point<float> (std::cos (a), std::sin (a)) * R * 0.60f; }
    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat(); Theme::metalPanel (g, *this, b, Colours::panel); Theme::labelPlate (g, { 16, 6, b.getWidth() - 40, 19 }, T ("Zuchtschale"), Colours::import); auto glass = Theme::crt (g, *this, b.reduced (6).withTrimmedTop (22));
        juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (glass.toNearestInt()); auto& mt = proc.getMatcher(); const auto res = mt.results(); const bool run = mt.running(), empty = proc.getReferenceMono().empty();
        auto text = glass.reduced (12, 8); if (empty || (! run && res.empty())) { text = text.removeFromRight (glass.getWidth() * 0.44f); g.setColour (juce::Colour (0xffd9f3ee)); g.setFont (Theme::browser (13.5f)); g.drawFittedText (howTo, text.toNearestInt(), juce::Justification::centredLeft, 14, 0.85f); glass = glass.withTrimmedRight (glass.getWidth() * 0.46f); }
        centre = glass.getCentre(); R = std::min (glass.getWidth(), glass.getHeight()) * 0.46f;
        // the dish with its score as a ring of light
        for (int i = 0; i < 3; ++i) { const float q = R * (1.0f - 0.03f * (float) i); g.setColour (Colours::phosphor.withAlpha (0.30f - 0.08f * (float) i)); g.drawEllipse (juce::Rectangle<float> (2 * q, 2 * q).withCentre (centre), 1.2f); }
        for (int i = 0; i < 60; ++i) { const float a = kTwoPi * (float) i / 60 - 1.5708f; const bool on = (float) i / 60 < best; g.setColour ((on ? Colours::amber : Colours::phosphor).withAlpha (on ? 0.95f : 0.22f)); g.drawLine ({ centre + juce::Point<float> (std::cos (a), std::sin (a)) * R * 1.02f, centre + juce::Point<float> (std::cos (a), std::sin (a)) * R * (on ? 1.09f : 1.055f) }, on ? 2.2f : 1.2f); }
        if (run) { const float a = clock * 1.7f; juce::Path sw; sw.addPieSegment (juce::Rectangle<float> (2 * R, 2 * R).withCentre (centre), a, a + 0.7f, 0); juce::ColourGradient cg (Colours::phosphor.withAlpha (0.22f), centre.x, centre.y, Colours::phosphor.withAlpha (0.02f), centre.x + R, centre.y, true); g.setGradientFill (cg); g.fillPath (sw); }
        auto cell = [&] (juce::Point<float> c, float r, juce::Colour col, float wob, float seed) { juce::Path m; for (int i = 0; i <= 30; ++i) { const float a = kTwoPi * (float) i / 30, q = r * (1 + wob * std::sin (a * 3 + clock * 2 + seed) + wob * 0.6f * std::sin (a * 5 - clock * 1.3f + seed)); const juce::Point<float> pt (c.x + std::cos (a) * q, c.y + std::sin (a) * q); if (i == 0) m.startNewSubPath (pt); else m.lineTo (pt); } m.closeSubPath(); g.setColour (col.withMultipliedAlpha (0.30f)); g.fillPath (m); g.setColour (col.withMultipliedAlpha (0.95f)); g.strokePath (m, juce::PathStrokeType (1.4f)); g.fillEllipse (juce::Rectangle<float> (r * 0.5f, r * 0.5f).withCentre (c + juce::Point<float> (r * 0.12f * std::sin (clock + seed), 0))); };
        int k = 0; for (auto& c : cells)
        {
            const float fade = juce::jlimit (0.0f, 1.0f, c.age * 2) * (run ? juce::jlimit (0.0f, 1.0f, (c.life - c.age) * 2) : 1.0f) * (1 - 0.75f * settled); const auto p = centre + c.p * R; const auto col = juce::Colour::fromHSV (c.hue, 0.38f, 0.85f, 1.0f).withAlpha (std::max (0.12f, fade));
            if (c.split > 0) { const auto off = juce::Point<float> (c.v.x, c.v.y) * R * 0.12f; g.setColour (col.withMultipliedAlpha (c.split)); g.drawLine ({ p - off, p + off }, c.r * R * c.split); } cell (p, c.r * R, col, 0.10f, (float) ++k);
        }
        // the original in the middle: a cell that carries the wave of the imported sound
        if (! empty) { const float r = R * (0.13f + 0.03f * best + 0.05f * level); juce::ColourGradient hl (Colours::import.withAlpha (0.35f + 0.3f * level), centre.x, centre.y, Colours::import.withAlpha (0.0f), centre.x + r * 2.4f, centre.y, true); g.setGradientFill (hl); g.fillEllipse (juce::Rectangle<float> (r * 4.8f, r * 4.8f).withCentre (centre)); cell (centre, r, Colours::import.brighter (0.4f), 0.05f, 0); }
        if (settled > 0.05f)
            for (int i = 0; i < std::min (4, (int) res.size()); ++i)
            {
                const auto c = variantAt (i); const bool on = i == picked; const float s = settled, r = R * (0.13f + 0.09f * (float) res[(size_t) i].score * 0.01f) * s * (on ? 1.0f + 0.25f * level : 1.0f); const auto col = on ? Colours::amber : (i == hover ? Colours::phosphor.brighter (0.6f) : Colours::phosphor);
                g.setColour (col.withAlpha (0.25f * s)); g.drawLine ({ centre, c }, on ? 2.4f : 1.0f); if (on) { g.setColour (col.withAlpha (0.20f)); g.fillEllipse (juce::Rectangle<float> (r * 3, r * 3).withCentre (c)); } g.setColour (Colours::glass); g.fillEllipse (juce::Rectangle<float> (2 * r, 2 * r).withCentre (c)); cell (c, r, col, 0.05f, (float) i * 2);
                g.setColour (juce::Colours::white.withAlpha (s)); g.setFont (Theme::browser (15.0f, true)); g.drawText (juce::String (res[(size_t) i].score) + " %", juce::Rectangle<float> (60, 18).withCentre (c.translated (0, r + 11)), juce::Justification::centred); g.setColour (Colours::ink); g.setFont (Theme::browser (14.0f, true)); g.drawText (juce::String (i + 1), juce::Rectangle<float> (20, 20).withCentre (c), juce::Justification::centred);
            }
        if (run) { g.setColour (Colours::amber); g.setFont (Theme::browser (22.0f, true)); g.drawText (juce::String (juce::roundToInt (best * 100)) + " %", getLocalBounds().toFloat().reduced (20, 34).removeFromTop (24), juce::Justification::topLeft); g.setColour (Colours::phosphor); g.setFont (Theme::browser (13.0f)); g.drawText (T ("beste Ähnlichkeit"), getLocalBounds().toFloat().reduced (20, 58).removeFromTop (16), juce::Justification::topLeft); }
        Theme::crtOverlay (g, *this, getLocalBounds().toFloat().reduced (6).withTrimmedTop (22).reduced (6));
    }
    int at (juce::Point<float> q) const { if (settled < 0.5f) return -1; for (int i = 0; i < std::min (4, (int) proc.getMatcher().results().size()); ++i) if (variantAt (i).getDistanceFrom (q) < R * 0.22f) return i; return -1; }
    void mouseMove (const juce::MouseEvent& e) override { hover = at (e.position); setMouseCursor (hover >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); }
    void mouseDown (const juce::MouseEvent& e) override { const int i = at (e.position); if (i >= 0 && onPick) onPick (i); }
    EchoformProcessor& proc; std::vector<Cell> cells; juce::Random rnd { 99 }; float clock = 0, best = 0, energy = 0.25f, settled = 0, level = 0, R = 50; juce::Point<float> centre; int hover = -1;
};

// result key: fills like a test tube up to its similarity
class VariantKey : public juce::TextButton, private juce::Timer
{
public:
    void setScore (int s) { if (s != score) { score = s; if (s <= 0) shown = 0; startTimerHz (60); } }
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        juce::TextButton::paintButton (g, over, down); if (shown <= 0.5f) return; auto r = getLocalBounds().toFloat().reduced (9, 0).removeFromBottom (12).removeFromTop (5);
        g.setColour (Colours::ink.withAlpha (0.5f)); g.fillRoundedRectangle (r, 2.5f); const auto c = Colours::import.interpolatedWith (Colours::amber, juce::jlimit (0.0f, 1.0f, (shown - 60) / 40)); g.setColour (c); g.fillRoundedRectangle (r.withWidth (r.getWidth() * shown * 0.01f), 2.5f); g.setColour (juce::Colours::white.withAlpha (0.5f)); g.fillRoundedRectangle (r.withWidth (r.getWidth() * shown * 0.01f).withHeight (1.6f), 0.8f);
    }
private:
    void timerCallback() override { shown += ((float) score - shown) * 0.09f; if (std::abs ((float) score - shown) < 0.3f) { shown = (float) score; stopTimer(); } repaint(); }
    int score = 0; float shown = 0;
};

// the little monitor beside the logo: living cells, and the door to the library
class CellMonitor : public juce::Button, private juce::Timer
{
public:
    explicit CellMonitor (EchoformProcessor& p) : juce::Button ("Library"), proc (p) { setButtonText ("Library"); setTooltip (T ("Library öffnen: alle Sounds nach Klangwelt, Klang und Genre")); setMouseCursor (juce::MouseCursor::PointingHandCursor); setClickingTogglesState (true); startTimerHz (20); }
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const auto b = getLocalBounds().toFloat(); const bool on = getToggleState(); glow += ((on ? 1.0f : (over ? 0.6f : 0.0f)) - glow) * 0.3f;
        if (glow > 0.02f) { g.setColour (Colours::amber.withAlpha (0.55f * glow)); g.fillRoundedRectangle (b.reduced (0.5f), 8); }
        auto glass = Theme::crt (g, *this, b.reduced (3)); juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (glass.toNearestInt());
        for (int i = 0; i < 6; ++i)
        {
            const float s = (float) i * 1.7f, r = 4.5f + 2.2f * std::sin (s * 2.1f) + level * 5; const juce::Point<float> c (glass.getCentreX() + std::sin (clock * 0.35f + s * 1.3f) * glass.getWidth() * 0.36f, glass.getCentreY() + std::cos (clock * 0.28f + s * 2.2f) * glass.getHeight() * 0.28f);
            juce::Path m; for (int k = 0; k <= 22; ++k) { const float a = kTwoPi * (float) k / 22, q = r * (1 + 0.12f * std::sin (a * 3 + clock * 1.5f + s)); const juce::Point<float> p (c.x + std::cos (a) * q, c.y + std::sin (a) * q); if (k == 0) m.startNewSubPath (p); else m.lineTo (p); } m.closeSubPath();
            const auto col = (on ? Colours::amber : Colours::phosphor).brighter (0.2f * glow); g.setColour (col.withAlpha (0.25f)); g.fillPath (m); g.setColour (col.withAlpha (0.9f)); g.strokePath (m, juce::PathStrokeType (1.2f)); g.fillEllipse (juce::Rectangle<float> (r * 0.6f, r * 0.6f).withCentre (c));
        }
        Theme::crtOverlay (g, *this, glass);
    }
    void timerCallback() override { if (! isShowing()) return; level = std::max (level * 0.8f, juce::jlimit (0.0f, 1.0f, proc.outputLevel.load())); const bool live = isOver() || level > 0.01f || rest > 0; rest = isOver() || level > 0.01f ? 60 : rest - 1; if (live) { clock += 0.05f * (1 + 2 * level); repaint(); } }
    EchoformProcessor& proc; float clock = 2, glow = 0, level = 0; int rest = 120;
};
