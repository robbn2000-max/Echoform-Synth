// The bass presets on top of the Bass-Labor: its own eight and every bass of the library. Part of PluginEditor.cpp.
#pragma once

class BassShelf : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit BassShelf (EchoformProcessor& p) : proc (p), transport (p, Colours::import), useLib (p.apvts, *findDef ("bassLib"), Colours::sampler)
    {
        genre.addItem (T ("Alle Genres"), 1); for (int i = 0; i < PresetLibrary::genres().size(); ++i) genre.addItem (PresetLibrary::genres()[i], i + 2); genre.setSelectedId (1, juce::dontSendNotification); genre.onChange = [this] { refill(); };
        transport.onPlay = [this] { listen(); }; useLib.compact = true; useLib.setTooltip (T ("An: der gewählte Library-Bass ist die Klangquelle. Aus: die Oszillatoren des Bass-Labors.")); addAndMakeVisible (useLib); addAndMakeVisible (genre); addAndMakeVisible (transport); setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    struct Item { juce::String id, name, sub; juce::Colour c; int labor = -1; };
    static const juce::StringArray& shelves() { static const juce::StringArray s { "Labor", "808", "Bass", "Reese" }; return s; }
    void visibilityChanged() override { if (isVisible()) { if (version != lib->version()) refill(); reveal(); startTimerHz (40); } else stopTimer(); }
    void refill()
    {
        version = lib->version(); items.clear(); const auto g = genre.getSelectedId() > 1 ? PresetLibrary::genres()[genre.getSelectedId() - 2] : juce::String(); std::fill (std::begin (count), std::end (count), 0); count[0] = (int) bassPresets().size();
        genre.setEnabled (shelf > 0);
        if (shelf == 0) { int i = 0; for (auto& b : bassPresets()) items.push_back ({ {}, T (b.name), T ("Bass-Labor"), Colours::sampler, i++ }); }
        for (auto& p : lib->all())
        {
            const int s = shelves().indexOf (p.category); if (s < 1 || p.engine != PresetInfo::synth || (g.isNotEmpty() && ! p.genres.contains (g))) continue; ++count[s];
            if (s == shelf) items.push_back ({ p.id, p.name, p.genres.joinIntoString (", ") + (p.isFactory() ? juce::String() : "  ·  " + p.bank), LibraryPage::categoryColour (p.category), -1 });
        }
        scroll = target = 0; appear = 0; repaint();
    }
    // the page opens with the shelf the sounding bass stands on
    void reveal()
    {
        if (proc.getParamValue ("bassLib") < 0.5f || proc.bassPatchId().isEmpty()) return;
        if (auto* p = lib->find (proc.bassPatchId())) if (const int s = shelves().indexOf (p->category); s > 0 && s != shelf) { shelf = s; genre.setSelectedId (1, juce::dontSendNotification); refill(); }
        for (int i = 0; i < (int) items.size(); ++i) if (items[(size_t) i].id == proc.bassPatchId()) target = juce::jlimit (0.0f, maxScroll(), (float) i * 164 - rail().getWidth() * 0.4f);
    }
    juce::Rectangle<float> tab (int i) const { return { 150.0f + (float) i * 92, 6, 87, 25 }; }
    juce::Rectangle<float> rail() const { return { 10, 37, (float) getWidth() - 20, (float) getHeight() - 45 }; }
    juce::Rectangle<float> key (int i) const { const float w = shelf == 0 ? (rail().getWidth() + 6) / 8 - 6 : 158; return { rail().getX() + (float) i * (w + 6) - scroll, rail().getY(), w, rail().getHeight() }; }
    float maxScroll() const { return items.empty() ? 0.0f : std::max (0.0f, key ((int) items.size() - 1).getRight() + scroll - rail().getRight()); }
    bool lit (const Item& i) const { return i.labor < 0 ? proc.getParamValue ("bassLib") > 0.5f && proc.bassPatchId() == i.id : i.labor == lastLabor && proc.getParamValue ("bassLib") < 0.5f; }
    void paint (juce::Graphics& g) override
    {
        Theme::metalPanel (g, *this, getLocalBounds().toFloat(), Colours::panel, false); Theme::labelPlate (g, { 14, 8, 126, 19 }, T ("Bass-Regal"), Colours::sampler);
        for (int i = 0; i < shelves().size(); ++i)
        {
            const auto r = tab (i); const bool on = i == shelf; const auto c = i == 0 ? Colours::sampler : LibraryPage::categoryColour (shelves()[i]);
            g.setColour (Colours::ink); g.fillRoundedRectangle (r, 5); g.setColour (on ? c : juce::Colour (0xffd3c9b1)); g.fillRoundedRectangle (r.reduced (1.4f).withTrimmedBottom (on ? 0.0f : 2.0f), 4); g.setColour (Colours::text); g.setFont (Theme::browser (14.5f, true)); g.drawText (shelves()[i], r.reduced (9, 0), juce::Justification::centredLeft); g.setColour (Colours::text.withAlpha (0.6f)); g.setFont (Theme::mono (11.5f)); g.drawText (juce::String (count[i]), r.reduced (8, 0), juce::Justification::centredRight);
        }
        const auto rl = rail(); g.setColour (Colours::ink); g.fillRoundedRectangle (rl.expanded (3), 6); g.setColour (juce::Colour (0xff2a2d38)); g.fillRoundedRectangle (rl.expanded (1.5f), 5);
        juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (rl.toNearestInt());
        for (int i = 0; i < (int) items.size(); ++i)
        {
            auto r = key (i); if (r.getRight() < rl.getX() || r.getX() > rl.getRight()) continue; const auto& it = items[(size_t) i]; const bool on = lit (it);
            const float a = juce::jlimit (0.0f, 1.0f, appear * 2.2f - 0.08f * (r.getX() - rl.getX()) / 80.0f), e = 1 - (1 - a) * (1 - a) * (1 - a); r = r.translated (0, (1 - e) * 26); if (e <= 0) continue;
            const auto base = juce::Colour (0xffd3c9b1).interpolatedWith (it.c, on ? 0.85f : (i == hover ? 0.38f : 0.12f)); g.setColour (Colours::ink); g.fillRoundedRectangle (r, 5); auto cap = r.reduced (1.5f).withTrimmedBottom (on ? 0.5f : 3); juce::ColourGradient cg (base.brighter (0.14f), 0, cap.getY(), base.darker (0.10f), 0, cap.getBottom(), false); g.setGradientFill (cg); g.fillRoundedRectangle (cap, 4);
            g.setColour (on ? Colours::ink.withAlpha (0.6f) : it.c); g.fillRoundedRectangle (cap.reduced (5, 6).withWidth (4), 2);
            if (on) { juce::Path q; const auto w = cap.reduced (14, 0).removeFromBottom (12); for (int k = 0; k <= 40; ++k) { const float u = (float) k / 40, y = w.getCentreY() + std::sin (u * 25 + clock * 9) * std::sin (u * 3.14159f) * (1 + level * 9); if (k == 0) q.startNewSubPath (w.getX(), y); else q.lineTo (w.getX() + u * w.getWidth(), y); } g.setColour (Colours::ink.withAlpha (0.7f)); g.strokePath (q, juce::PathStrokeType (1.5f)); }
            auto t = cap.reduced (15, 4); g.setColour (Colours::text); g.setFont (Theme::browser (15.0f, true)); g.drawFittedText (it.name, t.removeFromTop (it.sub.isEmpty() ? t.getHeight() : 19).toNearestInt(), juce::Justification::centredLeft, 1, 0.72f); if (! on) { g.setColour (Colours::text.withAlpha (0.62f)); g.setFont (Theme::browser (12.0f)); g.drawFittedText (it.sub, t.toNearestInt(), juce::Justification::centredLeft, 1, 0.75f); }
        }
        for (int s = 0; s < 2; ++s) if (s == 0 ? scroll > 3 : scroll < maxScroll() - 3) { const float x = s == 0 ? rl.getX() : rl.getRight() - 40; juce::ColourGradient f (juce::Colour (0xff15161d).withAlpha (0.95f), s == 0 ? x : x + 40, 0, juce::Colour (0x0015161d), s == 0 ? x + 40 : x, 0, false); g.setGradientFill (f); g.fillRect (x, rl.getY(), 40.0f, rl.getHeight()); juce::Path p; const float cx = s == 0 ? x + 11 : x + 29, d = s == 0 ? 1.0f : -1.0f; p.startNewSubPath (cx + 4 * d, rl.getCentreY() - 8); p.lineTo (cx - 4 * d, rl.getCentreY()); p.lineTo (cx + 4 * d, rl.getCentreY() + 8); g.setColour (Colours::amber); g.strokePath (p, { 3, juce::PathStrokeType::curved, juce::PathStrokeType::rounded }); }
    }
    int at (juce::Point<float> q) const { if (rail().contains (q)) for (int i = 0; i < (int) items.size(); ++i) if (key (i).contains (q)) return i; return -1; }
    void mouseMove (const juce::MouseEvent& e) override { const int h = at (e.position); if (h != hover) { hover = h; setTooltip (h < 0 ? T ("Bässe aus der Library spielen hier mit allen Reglern des Bass-Labors: Hüllkurve, Filter, Drop, Glide, Wobble, Kick und Sub.") : items[(size_t) h].name); repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { const float d = std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY; target = juce::jlimit (0.0f, maxScroll(), target - d * 500); }
    void mouseDown (const juce::MouseEvent& e) override { from = target; moved = false; for (int i = 0; i < shelves().size(); ++i) if (tab (i).contains (e.position)) { shelf = i; refill(); moved = true; } }
    void mouseDrag (const juce::MouseEvent& e) override { if (std::abs (e.getDistanceFromDragStartX()) > 5 && rail().contains (e.mouseDownPosition)) { moved = true; target = scroll = juce::jlimit (0.0f, maxScroll(), from - (float) e.getDistanceFromDragStartX()); repaint(); } }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (moved || ! rail().contains (e.position)) return;
        if (e.position.x < rail().getX() + 30 && scroll > 3) { target = std::max (0.0f, target - rail().getWidth() * 0.7f); return; } if (e.position.x > rail().getRight() - 30 && scroll < maxScroll() - 3) { target = std::min (maxScroll(), target + rail().getWidth() * 0.7f); return; }
        const int i = at (e.position); if (i < 0) return; const auto it = items[(size_t) i];
        if (it.labor >= 0) { proc.applyBassPreset (it.labor); lastLabor = it.labor; } else if (auto* p = lib->find (it.id)) { const PresetInfo info (*p); if (! proc.applyLibraryBass (info)) juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "CELL", T ("Dieser Sound nutzt eine eigene Wavetable und lässt sich nur im Synth spielen.")); lastLabor = -1; }
        listen(); repaint();
    }
    void listen() { int n = 36; float h = 0.9f; if (proc.getParamValue ("bassLib") > 0.5f) if (auto* p = lib->find (proc.bassPatchId())) { n = p->note; h = p->hold; } proc.audition (n, 0.85f, h); }
    void timerCallback() override
    {
        clock += 0.025f; const float o = scroll; scroll += (target - scroll) * 0.25f; if (std::abs (target - scroll) < 0.4f) scroll = target; bool go = o != scroll; if (appear < 1) { appear = std::min (1.0f, appear + 0.045f); go = true; }
        level = std::max (level * 0.85f, juce::jlimit (0.0f, 1.0f, proc.outputLevel.load())); if (version != lib->version()) refill(); if (lastPatch != proc.bassPatchId()) { lastPatch = proc.bassPatchId(); if (! isMouseOver (true)) reveal(); } if (go || level > 0.01f || sig != proc.bassPatchId() + juce::String (lastLabor)) { sig = proc.bassPatchId() + juce::String (lastLabor); repaint(); }
    }
    void resized() override { transport.setBounds (getWidth() - 262, 4, 252, 30); genre.setBounds (getWidth() - 412, 6, 140, 25); useLib.setBounds (getWidth() - 528, 5, 108, 27); }
    EchoformProcessor& proc; juce::SharedResourcePointer<PresetLibrary> lib; juce::ComboBox genre; PreviewTransport transport; ParamControl useLib; std::vector<Item> items; int shelf = 0, hover = -1, lastLabor = -1, version = -1, count[4] {}; float scroll = 0, target = 0, from = 0, appear = 1, clock = 0, level = 0; bool moved = false; juce::String sig, lastPatch;
};
