#pragma once
#include "Widgets.h"

namespace st
{
// The sixteen elements of a Songstarter, one under the other on a common time line
class Rack : public juce::Component, public juce::DragAndDropTarget, public juce::SettableTooltipClient, private juce::Timer, private juce::ChangeListener
{
public:
    explicit Rack (Ctx& c) : ctx (c), proc (c.proc) { proc.addChangeListener (this); startTimerHz (30); changeListenerCallback (nullptr); setWantsKeyboardFocus (false); }
    ~Rack() override { proc.removeChangeListener (this); }
    std::function<void (int item, int slot)> onDropItem; std::function<void (juce::File, int slot)> onDropFile; std::function<void (int slot)> onMenu;

    int slotAt (juce::Point<int> p) const { for (size_t i = 0; i < rows.size(); ++i) if (rowArea ((int) i).contains (p.toFloat())) return rows[i]; return rows.empty() ? 0 : rows.back(); }
    void dropHint (int s) { if (s != hint) { hint = s; repaint(); } }

    bool isInterestedInDragSource (const SourceDetails& d) override { return d.description.toString().startsWith ("lib:"); }
    void itemDragMove (const SourceDetails& d) override { dropHint (slotAt (d.localPosition)); } void itemDragExit (const SourceDetails&) override { dropHint (-1); }
    void itemDropped (const SourceDetails& d) override { const int s = slotAt (d.localPosition); dropHint (-1); if (onDropItem) onDropItem (d.description.toString().substring (4).getIntValue(), s); }

    void paint (juce::Graphics& g) override
    {
        Theme::metalPanel (g, *this, getLocalBounds().toFloat(), Col::panel); const double beats = span; const auto lane = waveArea (0);
        // ruler
        g.setFont (Theme::mono (11)); for (double b = 0; b < beats; b += 4) { const float x = lane.getX() + lane.getWidth() * (float) (b / beats); g.setColour (Col::text); g.drawText (juce::String ((int) (b / 4) + 1), (int) x + 3, 8, 30, 12, juce::Justification::left); g.setColour (Col::text.withAlpha (0.35f)); g.fillRect (x, 8.0f, 1.0f, 12.0f); }
        g.setColour (Col::text); g.setFont (juce::FontOptions (11.0f, juce::Font::bold)); g.drawText ("ELEMENTE", 16, 7, 120, 14, juce::Justification::left);
        for (size_t i = 0; i < rows.size(); ++i) if (g.getClipBounds().toFloat().intersects (rowArea ((int) i))) paintRow (g, (int) i);
        if (proc.jobProgress.load() >= 0)
        {
            auto b = getLocalBounds().toFloat().withSizeKeepingCentre (380, 92); g.setColour (Col::ink); g.fillRoundedRectangle (b.expanded (2), 8); g.setColour (Col::glass); g.fillRoundedRectangle (b, 7); g.setColour (Col::phosphor); g.setFont (Theme::browser (16, true)); g.drawFittedText (proc.jobText(), b.withHeight (50).reduced (12, 0).toNearestInt(), juce::Justification::centred, 2);
            auto bar = b.withTrimmedTop (54).withHeight (12).reduced (20, 0); g.setColour (Col::ink); g.fillRoundedRectangle (bar, 4); g.setColour (Col::import); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * proc.jobProgress.load()), 4); g.setColour (Col::phosphor.withAlpha (0.6f)); g.setFont (Theme::browser (12)); g.drawText (T ("Klick bricht ab"), b.withTrimmedTop (72).toNearestInt(), juce::Justification::centred);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (proc.jobProgress.load() >= 0) { proc.cancelJob(); return; } drag = none; const int i = rowAt (e.position); if (i < 0) return; const int s = rows[(size_t) i]; ctx.select (s); repaint(); if (e.mods.isPopupMenu()) { if (onMenu) onMenu (s); return; } if (! proc.slot (s).used()) return; row = i;
        if (muteArea (i).contains (e.position)) proc.params.set (s, pOn, proc.params.get (s, pOn) > 0.5f ? 0.0f : 1.0f); else if (soloArea (i).contains (e.position)) proc.params.set (s, pSolo, proc.params.get (s, pSolo) > 0.5f ? 0.0f : 1.0f); else if (levelArea (i).expanded (4).contains (e.position)) { drag = level; grab = proc.params.get (s, pLevel); } else if (e.position.x < 40) drag = move; repaint();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    { if (row < 0 || row >= (int) rows.size()) return; if (drag == level) { proc.params.set (rows[(size_t) row], pLevel, juce::jlimit (-48.0f, 12.0f, grab + (float) e.getDistanceFromDragStartX() * (e.mods.isShiftDown() ? 0.05f : 0.25f))); repaint (rowArea (row).toNearestInt()); } else if (drag == move) dropHint (slotAt (e.getPosition())); }
    void mouseUp (const juce::MouseEvent& e) override { if (drag == move) { const int a = rows[(size_t) row], b = slotAt (e.getPosition()); dropHint (-1); if (a != b) { ctx.remember(); proc.swapSlots (a, b); ctx.select (b); } } drag = none; row = -1; }
    void mouseDoubleClick (const juce::MouseEvent& e) override { const int i = rowAt (e.position); if (i >= 0 && levelArea (i).expanded (4).contains (e.position)) proc.params.set (rows[(size_t) i], pLevel, 0); }
    void mouseMove (const juce::MouseEvent& e) override
    {
        const int i = rowAt (e.position); juce::String t; if (i >= 0) { const int s = rows[(size_t) i]; if (! proc.slot (s).used()) t = T ("Loop, Preset oder One-Shot hierher ziehen. Auch direkt aus Cubase oder vom Schreibtisch."); else if (muteArea (i).contains (e.position)) t = "Stumm"; else if (soloArea (i).contains (e.position)) t = "Solo"; else if (levelArea (i).contains (e.position)) t = T ("Pegel: seitlich ziehen, Doppelklick setzt auf 0 dB"); else if (e.position.x < 40) t = T ("MIDI-Kanal dieses Elements. Ziehen vertauscht zwei Elemente."); else t = T ("Rechtsklick öffnet das Menü dieses Elements."); } setTooltip (t);
    }
private:
    enum Drag { none, level, move };
    float rowHeight() const { return juce::jlimit (23.0f, 52.0f, ((float) getHeight() - 32) / (float) std::max<size_t> (1, rows.size())); }
    juce::Rectangle<float> rowArea (int i) const { const float h = rowHeight(); return { 8, 24 + h * (float) i, (float) getWidth() - 16, h - 3 }; }
    int rowAt (juce::Point<float> p) const { for (size_t i = 0; i < rows.size(); ++i) if (rowArea ((int) i).contains (p)) return (int) i; return -1; }
    juce::Rectangle<float> waveArea (int i) const { return rowArea (i).withTrimmedLeft (306).reduced (2, 2); }
    juce::Rectangle<float> muteArea (int i) const { auto r = rowArea (i); return juce::Rectangle<float> (22, 19).withCentre ({ r.getX() + 192, r.getCentreY() }); } juce::Rectangle<float> soloArea (int i) const { return muteArea (i).translated (25, 0); }
    juce::Rectangle<float> levelArea (int i) const { auto r = rowArea (i); return juce::Rectangle<float> (62, 7).withCentre ({ r.getX() + 264, r.getCentreY() }); }

    void paintRow (juce::Graphics& g, int i)
    {
        const int s = rows[(size_t) i]; const auto& info = proc.slot (s); const auto r = rowArea (i); const bool sel = s == ctx.selected, on = proc.params.get (s, pOn) > 0.5f; const auto c = roleColour (info.role);
        if (s == hint) { g.setColour (Col::phosphor); g.fillRoundedRectangle (r.expanded (2), 7); } else if (sel) { g.setColour (Col::amber); g.fillRoundedRectangle (r.expanded (1.8f), 7); }
        g.setColour (Col::ink); g.fillRoundedRectangle (r, 6);
        if (! info.used())
        {
            g.setColour (juce::Colour (0xff343b4c)); g.fillRoundedRectangle (r.reduced (1.5f), 5); g.setColour (Col::cream.withAlpha (0.5f)); g.setFont (Theme::browser (15)); const juce::String t = proc.loading (s) ? T ("wird geladen und analysiert …") : T ("+  Loop, One-Shot oder Preset hierher ziehen"); g.drawText (t, r.withTrimmedLeft (44).toNearestInt(), juce::Justification::centredLeft); g.setFont (Theme::mono (13)); g.drawText (juce::String (s + 1), r.withWidth (34).toNearestInt(), juce::Justification::centred); return;
        }
        g.setColour (Col::panelHi.interpolatedWith (c, sel ? 0.22f : 0.08f).darker (on ? 0.0f : 0.3f)); g.fillRoundedRectangle (r.reduced (1.5f), 5);
        { auto tab = r.reduced (1.5f).withWidth (32); juce::Path p; p.addRoundedRectangle (tab.getX(), tab.getY(), tab.getWidth(), tab.getHeight(), 5, 5, true, false, true, false); g.setColour (c.darker (on ? 0.05f : 0.4f)); g.fillPath (p); const float hit = flash[s]; if (hit > 0.02f) { g.setColour (juce::Colours::white.withAlpha (0.5f * hit)); g.fillPath (p); } g.setColour (Col::ink); g.setFont (Theme::mono (14)); g.drawText (juce::String (s + 1), tab.toNearestInt(), juce::Justification::centred); }
        auto text = r.withTrimmedLeft (40).withWidth (136); const bool two = r.getHeight() > 32; g.setColour (Col::text.withAlpha (on ? 1.0f : 0.5f)); g.setFont (Theme::browser (14.5f, true)); g.drawFittedText (info.name, (two ? text.withTrimmedBottom (text.getHeight() * 0.45f) : text).toNearestInt(), two ? juce::Justification::bottomLeft : juce::Justification::centredLeft, 1, 0.85f);
        if (two) { juce::String t = roleName (info.role); const int st = proc.transposeFor (s); const auto& a = info.source->info; if (a.isLoop) t << "  " << juce::String (a.bpm, a.bpm == std::floor (a.bpm) ? 0 : 1); if (a.key.known() && ! isDrum (info.role)) t << "  " << a.key.text(); if (st != 0) t << (st > 0 ? " +" : " ") << st; g.setColour (Col::dim.darker (0.2f)); g.setFont (Theme::browser (12)); g.drawFittedText (t, text.withTrimmedTop (text.getHeight() * 0.53f).toNearestInt(), juce::Justification::topLeft, 1, 0.8f); }
        auto key = [&] (juce::Rectangle<float> b, const char* t, bool lit, juce::Colour k) { g.setColour (Col::ink); g.fillRoundedRectangle (b, 4); g.setColour (lit ? k : juce::Colour (0xffbfb59b)); g.fillRoundedRectangle (b.reduced (1.3f).withTrimmedBottom (1.5f), 3); g.setColour (Col::ink); g.setFont (juce::FontOptions (12.0f, juce::Font::bold)); g.drawText (t, b.toNearestInt(), juce::Justification::centred); };
        key (muteArea (i), "M", ! on, juce::Colour (0xffd0574a)); key (soloArea (i), "S", proc.params.get (s, pSolo) > 0.5f, Col::amber);
        { const auto l = levelArea (i); const float v = (proc.params.get (s, pLevel) + 48) / 60, m = juce::jlimit (0.0f, 1.0f, (db (shownMeter[s]) + 48) / 60); g.setColour (Col::ink); g.fillRoundedRectangle (l.expanded (1.5f), 4); g.setColour (Col::slot); g.fillRoundedRectangle (l, 3); g.setColour (c.brighter (0.2f)); g.fillRoundedRectangle (l.withWidth (std::max (2.0f, l.getWidth() * m)), 3); g.setColour (Col::cream); g.fillRoundedRectangle (juce::Rectangle<float> (5, 15).withCentre ({ l.getX() + l.getWidth() * v, l.getCentreY() }), 2); }
        paintWave (g, i, s, c, on);
    }
    void paintWave (juce::Graphics& g, int i, int s, juce::Colour c, bool on)
    {
        const auto w = waveArea (i); g.setColour (Col::glass); g.fillRoundedRectangle (w, 4); juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (w.toNearestInt());
        for (double b = 0; b < span; b += 1) { const float x = w.getX() + w.getWidth() * (float) (b / span); g.setColour (Col::phosphor.withAlpha (std::fmod (b, 4.0) == 0 ? 0.28f : 0.08f)); g.fillRect (x, w.getY(), 1.0f, w.getHeight()); }
        const auto r = proc.engine.slots[s].current(); const auto& info = proc.slot (s); const double beatsNow = info.pattern.on ? info.pattern.beats : r != nullptr ? r->beats : 0; if (r != nullptr && peaksOf[s] != r.get()) { peaksOf[s] = r.get(); makePeaks (*r, peaks[s]); }
        const auto bright = c.brighter (0.35f).withAlpha (on ? 1.0f : 0.35f); const auto& pk = peaks[s]; const float mid = w.getCentreY(), half = w.getHeight() * 0.46f;
        auto wave = [&] (float x0, float x1, float from, float to, float gain, juce::Colour k) { if (pk.empty() || x1 <= x0) return; g.setColour (k); juce::RectangleList<float> l; for (float x = std::floor (x0); x < x1; x += 1) { const float u = from + (to - from) * (x - x0) / (x1 - x0); const int a = juce::jlimit (0, (int) pk.size() - 1, (int) (u * (float) pk.size())); const float h = std::max (0.6f, pk[(size_t) a] * gain * half); l.addWithoutMerging ({ x, mid - h, 1.0f, 2 * h }); } g.fillRectList (l); };
        const float top = pk.empty() ? 1.0f : 1.0f / std::max (0.05f, *std::max_element (pk.begin(), pk.end()));
        if (info.pattern.on && r != nullptr && ! r->slices.empty())
        {
            const auto steps = compiled (info.pattern, proc.params.get (s, pQuant), proc.params.get (s, pSwing)); const float len = (float) r->audio.getNumSamples();
            for (double off = 0; off < span - 0.01; off += std::max (1.0, beatsNow)) for (size_t k = 0; k < steps.size(); ++k)
            {
                const auto& q = steps[k]; const double at = off + q.beat; if (at >= span) break; const auto& sl = r->slices[(size_t) (q.slice % (int) r->slices.size())]; const double next = k + 1 < steps.size() ? steps[k + 1].beat - q.beat : beatsNow - q.beat, mine = (sl.end - sl.start) / r->sr * r->bpm / 60.0, d = std::min (next, mine); const float x = w.getX() + w.getWidth() * (float) (at / span), x2 = x + w.getWidth() * (float) (d / span);
                wave (x, x2, (float) sl.start / len, (float) (sl.start + (sl.end - sl.start) * d / std::max (1e-6, mine)) / len, top * (0.35f + 0.65f * q.velocity), bright.withMultipliedAlpha (off > 0 ? 0.55f : 1.0f)); g.setColour (Col::amber.withAlpha (off > 0 ? 0.35f : 0.8f)); g.fillRect (x, w.getY(), 1.4f, w.getHeight());
            }
        }
        else if (r != nullptr && r->beats > 0) for (double off = 0; off < span - 0.01; off += r->beats) wave (w.getX() + w.getWidth() * (float) (off / span), w.getX() + w.getWidth() * (float) ((off + r->beats) / span), 0, 1, top, bright.withMultipliedAlpha (off > 0 ? 0.5f : 1.0f));
        else if (r != nullptr) { const double d = r->audio.getNumSamples() / r->sr * proc.tempo() / 60; wave (w.getX() + 2, w.getX() + w.getWidth() * (float) std::min (1.0, d / span), 0, (float) std::min (1.0, span / d), top, bright); g.setColour (Col::phosphor.withAlpha (0.6f)); g.setFont (Theme::browser (12)); g.drawText (T ("One-Shot: wartet auf MIDI oder einen Rhythmus"), w.withTrimmedRight (8).toNearestInt(), juce::Justification::centredRight); }
        if (proc.rendering (s) || r == nullptr) { g.setColour (Col::glass.withAlpha (0.6f)); g.fillRect (w); g.setColour (Col::phosphor); g.setFont (Theme::browser (13)); g.drawText (T ("wird berechnet …"), w.toNearestInt(), juce::Justification::centred); }
        if (head >= 0) { const float x = w.getX() + w.getWidth() * head; g.setColour (juce::Colours::white.withAlpha (0.25f)); g.fillRect (x - 2, w.getY(), 5.0f, w.getHeight()); g.setColour (juce::Colours::white); g.fillRect (x, w.getY(), 1.3f, w.getHeight()); }
    }
    static void makePeaks (const Rendered& r, std::vector<float>& o) { const int n = r.audio.getNumSamples(), k = std::min (1400, std::max (1, n / 32)); o.assign ((size_t) k, 0.0f); for (int i = 0; i < k; ++i) { const int a = (int) ((juce::int64) i * n / k), b = std::max (a + 1, (int) ((juce::int64) (i + 1) * n / k)); for (int c = 0; c < 2; ++c) o[(size_t) i] = std::max (o[(size_t) i], r.audio.getMagnitude (c, a, std::min (b, n) - a)); } }

    void changeListenerCallback (juce::ChangeBroadcaster*) override
    {
        rows.clear(); int empty = -1; for (int s = 0; s < kSlots; ++s) if (proc.slot (s).used() || proc.loading (s)) rows.push_back (s); else if (empty < 0) empty = s;
        if (empty >= 0) { rows.push_back (empty); std::sort (rows.begin(), rows.end()); } for (int s = 0; s < kSlots && rows.size() < 6; ++s) if (std::find (rows.begin(), rows.end(), s) == rows.end()) { rows.push_back (s); std::sort (rows.begin(), rows.end()); } span = std::max (4.0, proc.loopBeats()); repaint();
    }
    void timerCallback() override
    {
        if (! isShowing()) return; const bool run = proc.engine.running.load(); const float was = head; const double b = std::fmod (proc.engine.songBeat.load(), span); head = run ? (float) ((b < 0 ? b + span : b) / span) : -1;
        if (head != was) { const auto w = waveArea (0); for (float h : { was, head }) if (h >= 0) repaint ((int) (w.getX() + w.getWidth() * h) - 4, 22, 9, getHeight() - 26); }
        for (size_t i = 0; i < rows.size(); ++i)
        {
            const int s = rows[i]; auto& e = proc.engine.slots[s]; const auto n = e.strokes.load(); float f = flash[s] * 0.8f; if (n != seen[s]) { seen[s] = n; f = 1; } if (f < 0.02f) f = 0; const float m = e.meter.load(); const auto a = rowArea ((int) i); if (f != flash[s]) { flash[s] = f; repaint (a.withWidth (36).toNearestInt()); } if (std::abs (m - shownMeter[s]) > 0.002f) { shownMeter[s] = m; repaint (levelArea ((int) i).expanded (4, 6).toNearestInt()); }
            const bool r = proc.rendering (s) || proc.loading (s); const auto* cur = e.current().get(); if (r != busy[s] || cur != peaksOf[s]) { busy[s] = r; repaint (a.toNearestInt()); }
        }
        const float j = proc.jobProgress.load(); if (j != lastJob) { lastJob = j; repaint(); } const double sp = std::max (4.0, proc.loopBeats()); if (sp != span) { span = sp; repaint(); }
    }
    Ctx& ctx; Processor& proc; std::vector<int> rows; int hint = -1, row = -1; Drag drag = none; float grab = 0, head = -1, lastJob = -1; double span = 4;
    float flash[kSlots] {}, shownMeter[kSlots] {}; juce::uint32 seen[kSlots] {}; bool busy[kSlots] {}; std::vector<float> peaks[kSlots]; const void* peaksOf[kSlots] {};
};
} // namespace st
