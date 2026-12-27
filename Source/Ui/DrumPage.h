// The drum sampler: pads mapped to keys, a browser next to them to drag sounds from, the chosen pad below. Part of PluginEditor.cpp.
#pragma once

// a place inside the page that takes files dragged in from the desktop or the host
struct FileZone
{
    virtual ~FileZone() = default;
    virtual void filesOver (juce::Point<int> local, bool inside) = 0;
    virtual bool takeFiles (const juce::StringArray& files, juce::Point<int> local) = 0;
};

class PadGrid : public juce::Component, public juce::DragAndDropTarget, public FileZone, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit PadGrid (EchoformProcessor& p) : proc (p) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    std::function<void (int)> onSelect; std::function<void (int)> onEmpty;
    std::function<juce::StringArray()> finderFiles;                                          // files of a drag that started in the sample finder
    int bank = 0, selected = 0;

    void visibilityChanged() override { if (isVisible()) startTimerHz (60); else stopTimer(); }
    // like a hardware pad: the lowest key sits at the bottom left
    juce::Rectangle<float> cell (int k) const { const float g = 8, w = ((float) getWidth() - 3 * g) / 4, h = ((float) getHeight() - 3 * g) / 4; return { (float) (k % 4) * (w + g), (float) (3 - k / 4) * (h + g), w, h }; }
    int at (juce::Point<float> q) const { for (int k = 0; k < 16; ++k) if (cell (k).contains (q)) return bank * 16 + k; return -1; }
    void select (int i) { selected = i; if (onSelect) onSelect (i); repaint(); }
    void setBank (int b) { bank = b; turn = 0; select (b * 16 + selected % 16); }
    void pop (int i) { born[(size_t) i] = 0; }
    static juce::String noteName (int n) { return juce::MidiMessage::getMidiNoteName (n, true, true, 3); }

    void paint (juce::Graphics& g) override
    {
        for (int k = 0; k < 16; ++k)
        {
            const int i = bank * 16 + k; const auto& pad = proc.pad (i); const bool full = pad.smp != nullptr, sel = i == selected, over = i == hover || i == dropAt;
            const float hit = flash[(size_t) i], b = juce::jlimit (0.0f, 1.0f, born[(size_t) i]), t = juce::jlimit (0.0f, 1.0f, turn * 1.6f - 0.04f * (float) k);
            if (t <= 0) continue;
            auto r = cell (k); const float spring = b < 1 ? 1 - std::exp (-5 * b) * std::cos (10 * b) * 0.35f : 1.0f;
            r = r.withSizeKeepingCentre (r.getWidth() * spring * (0.7f + 0.3f * t), r.getHeight() * spring * (0.7f + 0.3f * t) * (1 - 0.02f * hit));
            const auto cc = full ? LibraryPage::categoryColour (pad.category) : Colours::panelLo;
            // light spills onto the console when the pad is struck
            if (hit > 0.01f) { g.setColour (cc.brighter (0.4f).withAlpha (0.45f * hit)); g.fillRoundedRectangle (r.expanded (2 + 6 * hit), 12); }
            if (sel || i == dropAt) { const float p = i == dropAt ? 0.6f + 0.4f * std::sin (clock * 9) : 1.0f; g.setColour ((i == dropAt ? Colours::phosphor : Colours::amber).withAlpha (p)); g.fillRoundedRectangle (r.expanded (2.6f), 10); }
            g.setColour (Colours::ink); g.fillRoundedRectangle (r, 8);
            // rubber with a coloured rim
            auto rim = r.reduced (2); g.setColour (cc.darker (full ? 0.15f : 0.35f).interpolatedWith (cc.brighter (0.8f), hit)); g.fillRoundedRectangle (rim, 7);
            auto top = rim.reduced (3.2f); const auto rubber = juce::Colour (0xff373b46).interpolatedWith (cc, full ? 0.20f + 0.5f * hit : 0.02f).brighter (over ? 0.12f : 0);
            juce::ColourGradient cg (rubber.brighter (0.16f), top.getX(), top.getY(), rubber.darker (0.35f), top.getX(), top.getBottom(), false); g.setGradientFill (cg); g.fillRoundedRectangle (top, 5);
            g.setColour (juce::Colours::white.withAlpha (0.07f)); g.fillRoundedRectangle (top.reduced (4, 3).withHeight (top.getHeight() * 0.28f), 4);
            {
                juce::Graphics::ScopedSaveState ss (g); juce::Path clip; clip.addRoundedRectangle (top, 5); g.reduceClipRegion (clip);
                if (full)
                {
                    const auto& pk = peaks (i, *pad.smp); const auto wv = top.reduced (8, 0).withTrimmedTop (top.getHeight() * 0.34f).withTrimmedBottom (18); const float pos = proc.padEngine().position[(size_t) i].load();
                    for (size_t c = 0; c < pk.size(); ++c) { const float u = (float) c / (float) pk.size(), x = wv.getX() + u * wv.getWidth(), h = std::max (1.0f, pk[c] * wv.getHeight() * (0.8f + 0.4f * hit)); const float lit = pos >= 0 ? std::max (0.0f, 1 - std::abs (u - pos) * 9) : 0; const bool out = u < pad.set.start || u > pad.set.end; g.setColour (cc.brighter (0.35f + lit).withAlpha (out ? 0.2f : 0.75f)); g.fillRect (x, wv.getCentreY() - h / 2, wv.getWidth() / (float) pk.size() * 0.62f, h); }
                    // rings run outwards from the stroke
                    if (hit > 0.02f) for (int q = 0; q < 2; ++q) { const float d = (1 - hit) * top.getWidth() * (1.2f + 0.5f * (float) q) + 12; g.setColour (juce::Colours::white.withAlpha (0.30f * hit)); g.drawEllipse (juce::Rectangle<float> (d, d).withCentre (strike[(size_t) i].isOrigin() ? top.getCentre() : top.getTopLeft() + strike[(size_t) i]), 2.0f); }
                    g.setColour (juce::Colour (0xfff1ece0).withAlpha (pad.set.mute ? 0.4f : 1.0f)); g.setFont (Theme::browser (14.5f, true)); g.drawFittedText (pad.smp->name, top.reduced (8, 4).withHeight (18).toNearestInt(), juce::Justification::centredLeft, 1, 0.68f);
                }
                else { g.setColour (juce::Colour (0xfff1ece0).withAlpha (over ? 0.75f : 0.22f)); g.setFont (Theme::browser (26.0f)); g.drawText ("+", top.withTrimmedBottom (10), juce::Justification::centred); }
                auto foot = top.reduced (8, 3).removeFromBottom (15); const bool down = proc.keyboardState.isNoteOnForChannels (0xffff, pad.set.note);
                g.setFont (Theme::mono (12.0f)); g.setColour ((down ? Colours::amber : juce::Colour (0xffcfd6dc)).withAlpha (full ? 0.9f : 0.4f)); g.drawText (noteName (pad.set.note), foot, juce::Justification::centredLeft);
                juce::String marks; if (pad.set.choke > 0) marks << T ("⨯") << pad.set.choke << " "; if (pad.set.reverse) marks << T ("◂ "); if (pad.set.gate) marks << T ("▬ "); if (pad.set.mute) marks << "M";
                g.drawText (marks, foot, juce::Justification::centredRight);
            }
        }
    }

    void mouseMove (const juce::MouseEvent& e) override { const int h = at (e.position); if (h != hover) { hover = h; setTooltip (h < 0 ? juce::String() : (proc.pad (h).smp != nullptr ? T ("Anklicken spielt, unten lauter als oben. Ziehen tauscht zwei Pads, mit Alt kopierst du. Rechtsklick: mehr.") : T ("Leeres Pad: Sound hierher ziehen oder klicken, um eine Datei zu laden."))); repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const int i = at (e.position); if (i < 0) return; pressed = i;
        if (e.mods.isPopupMenu()) { select (i); menu (i); pressed = -1; return; }
        const auto c = cell (i % 16); strike[(size_t) i] = e.position - c.getPosition() - juce::Point<float> (5, 5); select (i);
        if (proc.pad (i).smp != nullptr) proc.hitPad (i, 0.45f + 0.55f * juce::jlimit (0.0f, 1.0f, (e.position.y - c.getY()) / c.getHeight() * 1.15f));
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (pressed < 0 || e.getDistanceFromDragStart() < 12 || proc.pad (pressed).smp == nullptr) return;
        if (auto* c = juce::DragAndDropContainer::findParentDragContainerFor (this); c != nullptr && ! c->isDragAndDropActive())
        {
            juce::Image im (juce::Image::ARGB, 150, 40, true); { juce::Graphics g (im); paintGhost (g, proc.pad (pressed).smp->name, LibraryPage::categoryColour (proc.pad (pressed).category)); }
            c->startDragging ("cell-pad|" + juce::String (pressed), this, juce::ScaledImage (im), false, nullptr, &e.source);
        }
    }
    void mouseUp (const juce::MouseEvent& e) override { if (pressed >= 0 && proc.pad (pressed).smp == nullptr && ! e.mouseWasDraggedSinceMouseDown() && onEmpty) onEmpty (pressed); pressed = -1; }
    static void paintGhost (juce::Graphics& g, const juce::String& name, juce::Colour c)
    {
        g.setColour (Colours::ink.withAlpha (0.9f)); g.fillRoundedRectangle (0, 0, 150, 34, 7); g.setColour (c); g.drawRoundedRectangle (1.5f, 1.5f, 147, 31, 6, 2);
        g.setColour (Colours::cream); g.setFont (Theme::browser (14.0f, true)); g.drawFittedText (name, 10, 2, 130, 30, juce::Justification::centredLeft, 1, 0.7f);
    }

    // ---- drag & drop inside the plug-in
    bool isInterestedInDragSource (const SourceDetails& d) override { const auto s = d.description.toString(); return s == "echoform-samples" || s.startsWith ("cell-"); }
    void itemDragMove (const SourceDetails& d) override { over (at (d.localPosition.toFloat())); }
    void itemDragExit (const SourceDetails&) override { over (-1); }
    void itemDropped (const SourceDetails& d) override
    {
        const int i = at (d.localPosition.toFloat()); over (-1); if (i < 0) return;
        const auto s = d.description.toString();
        if (s == "echoform-samples") { if (finderFiles) loadFiles (finderFiles(), i); }
        else if (s.startsWith ("cell-files|")) loadFiles (juce::StringArray::fromTokens (s.fromFirstOccurrenceOf ("|", false, false), "|", ""), i);
        else if (s.startsWith ("cell-preset|")) loadPresets (juce::StringArray::fromTokens (s.fromFirstOccurrenceOf ("|", false, false), "|", ""), i);
        else if (s.startsWith ("cell-pad|")) { const int from = s.fromFirstOccurrenceOf ("|", false, false).getIntValue(); if (from != i) { if (juce::ModifierKeys::currentModifiers.isAltDown()) proc.copyPad (from, i); else proc.swapPads (from, i); pop (i); pop (from); select (i); } }
    }
    // ---- files from outside
    void filesOver (juce::Point<int> local, bool inside) override { over (inside ? at (local.toFloat()) : -1); }
    bool takeFiles (const juce::StringArray& files, juce::Point<int> local) override { int i = at (local.toFloat()); over (-1); if (i < 0) i = proc.freePad (bank * 16); if (i < 0) return false; loadFiles (files, i); return true; }

    void loadFiles (const juce::StringArray& files, int first)
    {
        juce::String err; int i = first, done = 0;
        for (auto& f : files) { if (i < 0 || i >= DrumEngine::numPads) break; if (proc.loadPadFile (i, juce::File (f), err)) { pop (i); ++done; } i = files.size() > 1 ? nextFree (i) : i + 1; }
        select (first); if (done == 0 && err.isNotEmpty()) juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "CELL", err);
        else if (done == 1) proc.hitPad (first, 0.9f);
    }
    void loadPresets (const juce::StringArray& ids, int first)
    {
        juce::SharedResourcePointer<PresetLibrary> lib; int i = first, done = 0;
        for (auto& id : ids) { if (i < 0) break; if (auto* p = lib->find (id)) { const PresetInfo info (*p); if (proc.loadPadPreset (i, info)) { pop (i); ++done; } } i = nextFree (i); }
        select (first); if (done == 1) proc.hitPad (first, 0.9f);
    }
    int nextFree (int after) const { for (int k = after + 1; k < DrumEngine::numPads; ++k) if (proc.pad (k).smp == nullptr) return k; return -1; }

    void menu (int i)
    {
        juce::PopupMenu m, ch; const auto& s = proc.pad (i).set; const bool full = proc.pad (i).smp != nullptr;
        m.addItem (1, T ("Datei laden …")); m.addSeparator();
        for (int k = 0; k <= 8; ++k) ch.addItem (100 + k, k == 0 ? T ("keine") : T ("Gruppe ") + juce::String (k), full, s.choke == k);
        m.addSubMenu (T ("Choke-Gruppe (schneidet sich gegenseitig ab)"), ch, full);
        m.addItem (2, T ("Rückwärts"), full, s.reverse); m.addItem (3, T ("Nur solange die Taste gehalten wird"), full, s.gate); m.addItem (4, T ("Stumm"), full, s.mute);
        m.addSeparator(); m.addItem (5, T ("Taste lernen: nächste gespielte Taste"), true); m.addItem (6, T ("Auf nächstes freies Pad kopieren"), full); m.addItem (7, T ("Pad leeren"), full);
        m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe = juce::Component::SafePointer<PadGrid> (this), i] (int r)
        {
            if (safe == nullptr || r == 0) return; auto& proc = safe->proc; auto s = proc.pad (i).set;
            if (r == 1) { if (safe->onEmpty) safe->onEmpty (i); return; }
            if (r == 5) { safe->learn = i; for (int n = 0; n < 128; ++n) safe->wasDown[(size_t) n] = proc.keyboardState.isNoteOnForChannels (0xffff, n); return; }
            if (r == 6) { const int f = proc.freePad (i + 1); if (f >= 0) { proc.copyPad (i, f); safe->pop (f); } return; }
            if (r == 7) { proc.clearPad (i); return; }
            proc.pushUndoSnapshot(); if (r == 2) s.reverse = ! s.reverse; if (r == 3) s.gate = ! s.gate; if (r == 4) s.mute = ! s.mute; if (r >= 100) s.choke = r - 100;
            proc.setPadSettings (i, s); if (safe->onSelect) safe->onSelect (safe->selected); safe->repaint();
        });
    }
    void finishAnimations() { turn = 1; born.fill (1); flash.fill (0); repaint(); }
    void showHit (int i, float f) { flash[(size_t) i] = f; repaint(); }
    int learn = -1;
private:
    void over (int i) { if (i != dropAt) { dropAt = i; repaint(); } }
    const std::vector<float>& peaks (int i, const SampleData& s)
    {
        auto& c = cache[(size_t) i]; if (c.first == &s) return c.second;
        c.first = &s; c.second.assign (34, 0.0f); const int len = s.audio.getNumSamples(); float top = 1.0e-4f;
        for (int k = 0; k < 34; ++k) { const int a = (int) ((juce::int64) k * len / 34), n = std::max (1, len / 34); c.second[(size_t) k] = s.audio.getMagnitude (a, std::min (n, len - a)); top = std::max (top, c.second[(size_t) k]); }
        for (auto& v : c.second) v = std::pow (v / top, 0.7f); return c.second;
    }
    void timerCallback() override
    {
        const float dt = 1.0f / 60; clock += dt; bool busy = dropAt >= 0;
        if (turn < 1) { turn = std::min (1.0f, turn + dt * 3.2f); busy = true; }
        for (int i = 0; i < DrumEngine::numPads; ++i)
        {
            const auto h = proc.padEngine().hits[(size_t) i].load();
            if (h != seen[(size_t) i]) { seen[(size_t) i] = h; flash[(size_t) i] = proc.padEngine().level[(size_t) i].load(); if (pressed != i) strike[(size_t) i] = {}; }
            if (flash[(size_t) i] > 0.005f) { flash[(size_t) i] *= 0.90f; busy = true; } else flash[(size_t) i] = 0;
            if (born[(size_t) i] < 1) { born[(size_t) i] += dt * 1.8f; busy = true; }
            if (proc.padEngine().position[(size_t) i].load() >= 0) busy = true;
        }
        if (learn >= 0) for (int n = 0; n < 128; ++n) { const bool d = proc.keyboardState.isNoteOnForChannels (0xffff, n); if (d && ! wasDown[(size_t) n]) { auto s = proc.pad (learn).set; s.note = n; proc.setPadSettings (learn, s); if (onSelect) onSelect (selected); learn = -1; busy = true; break; } wasDown[(size_t) n] = d; }
        if (busy || wasBusy) repaint(); wasBusy = busy;
    }
    EchoformProcessor& proc; std::array<float, 64> flash {}, born = [] { std::array<float, 64> a; a.fill (1); return a; }(); std::array<uint32_t, 64> seen {}; std::array<juce::Point<float>, 64> strike {};
    std::array<std::pair<const SampleData*, std::vector<float>>, 64> cache {}; std::array<bool, 128> wasDown {};
    int hover = -1, dropAt = -1, pressed = -1; float turn = 1, clock = 0; bool wasBusy = false;
};

// ------------------------------------------------------------------------------------------------ browser beside the pads
class PadBrowser : public juce::Component, public juce::ListBoxModel, private juce::Timer
{
public:
    PadBrowser (EchoformProcessor& p) : proc (p), transport (p, Colours::import)
    {
        for (auto* b : { &fromLibrary, &fromFiles }) { b->setClickingTogglesState (true); b->setRadioGroupId (412); b->setColour (juce::TextButton::buttonOnColourId, Colours::sampler); b->onClick = [this] { refill(); }; addAndMakeVisible (b); }
        fromLibrary.setToggleState (true, juce::dontSendNotification);
        search.setTextToShowWhenEmpty (T ("Suchen …"), Colours::phosphor.withAlpha (0.45f)); search.setColour (juce::TextEditor::backgroundColourId, Colours::slot); search.setColour (juce::TextEditor::outlineColourId, Colours::ink); search.setColour (juce::TextEditor::focusedOutlineColourId, Colours::import);
        search.setColour (juce::TextEditor::textColourId, Colours::phosphor); search.setColour (juce::CaretComponent::caretColourId, Colours::phosphor); search.setFont (Theme::browser (16.0f)); search.setIndents (10, 0); search.setJustification (juce::Justification::centredLeft); search.onTextChange = [this] { refill(); };
        genre.addItem (T ("Alle Genres"), 1); for (int i = 0; i < PresetLibrary::genres().size(); ++i) genre.addItem (PresetLibrary::genres()[i], i + 2); genre.setSelectedId (1, juce::dontSendNotification); genre.onChange = [this] { refill(); };
        list.setModel (this); list.setRowHeight (30); list.setMultipleSelectionEnabled (true); list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack); list.setColour (juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
        transport.onPlay = [this] { listen (list.getSelectedRow()); };
        place.setTooltip (T ("Legt den gewählten Sound auf das markierte Pad und springt zum nächsten freien. Ein Doppelklick tut dasselbe.")); place.onClick = [this] { put(); };
        for (auto* c : std::initializer_list<juce::Component*> { &search, &genre, &list, &transport, &place }) addAndMakeVisible (c);
    }
    std::function<void (const juce::StringArray& ids, bool files)> onPlace;
    void visibilityChanged() override { if (isVisible()) { refill(); startTimerHz (4); } else stopTimer(); }
    struct Row { juce::String id, name, info; juce::Colour c; };
    bool files() const { return fromFiles.getToggleState(); }
    static const juce::StringArray& kinds() { static const juce::StringArray k { "Alle", "Kick", "Snare", "Clap", "Hi-Hat", "Becken", "Percussion", "808", "Bass", "FX" }; return k; }
    void refill()
    {
        rows.clear(); juce::StringArray words; words.addTokens (search.getText().trim().toLowerCase(), " ", "\""); words.removeEmptyStrings(); const auto want = kinds()[kind];
        genre.setEnabled (! files());
        if (! files())
        {
            const auto g = genre.getSelectedId() > 1 ? PresetLibrary::genres()[genre.getSelectedId() - 2] : juce::String(); const auto drums = PresetLibrary::groups()[0].categories;
            for (auto& p : lib->all())
            {
                if (kind == 0 ? ! (drums.contains (p.category) || words.size() > 0) : p.category != want) continue; if (p.engine == PresetInfo::drumKit) continue;
                if (g.isNotEmpty() && ! p.genres.contains (g)) continue; bool ok = true; for (auto& w : words) ok = ok && p.haystack.contains (w); if (! ok) continue;
                rows.push_back ({ p.id, p.name, p.genres.joinIntoString (", ") + (p.isFactory() ? juce::String() : "  ·  " + p.bank), LibraryPage::categoryColour (p.category) });
            }
        }
        else
            for (auto& e : samples->snapshot())
            {
                if (e.loop) continue; const auto c = SampleLibrary::padCategory (e.name); const auto cat = c.isNotEmpty() ? c : juce::String (e.category);
                if (kind > 0 && cat != want) continue; const auto hay = (e.name + " " + e.folder).toLowerCase(); bool ok = true; for (auto& w : words) ok = ok && hay.contains (w); if (! ok) continue;
                rows.push_back ({ e.path, e.name, e.folder, LibraryPage::categoryColour (cat) }); if (rows.size() >= 20000) break;
            }
        quiet = true; list.updateContent(); list.deselectAllRows(); quiet = false; list.repaint(); cascade = 0; repaint(); libV = lib->version(); smpV = samples->version(); startTimerHz (40);
    }
    void timerCallback() override
    {
        if (libV != lib->version() || (files() && smpV != samples->version())) refill();
        if (cascade < 1) { cascade = std::min (1.0f, cascade + 0.06f); list.repaint(); if (cascade >= 1) startTimerHz (4); }
    }
    int getNumRows() override { return (int) rows.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool sel) override
    {
        if (! juce::isPositiveAndBelow (row, (int) rows.size())) return; const auto& e = rows[(size_t) row];
        const int k = juce::jlimit (0, 14, row - std::max (0, list.getRowContainingPosition (2, 2))); const float a = cascade >= 1 ? 1.0f : juce::jlimit (0.0f, 1.0f, cascade * 2.4f - 0.09f * (float) k), ea = 1 - (1 - a) * (1 - a) * (1 - a); if (ea <= 0) return;
        if (ea < 1) g.addTransform (juce::AffineTransform::translation ((1 - ea) * 30, 0));
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (3, 1);
        if (sel) { g.setColour (e.c.withAlpha (0.35f)); g.fillRoundedRectangle (r, 5); g.setColour (e.c.darker (0.3f)); g.drawRoundedRectangle (r.reduced (0.5f), 5, 1.1f); }
        g.setColour (Colours::ink.withAlpha (0.08f)); g.fillRect (r.getX() + 6, r.getBottom(), r.getWidth() - 12, 1.0f);
        const auto dot = juce::Rectangle<float> (12, 12).withCentre ({ r.getX() + 14, r.getCentreY() }); g.setColour (Colours::ink.withAlpha (0.7f * ea)); g.fillEllipse (dot.expanded (1)); g.setColour (e.c.withMultipliedAlpha (ea)); g.fillEllipse (dot);
        g.setColour (Colours::text.withAlpha (ea)); g.setFont (Theme::browser (15.5f, true)); const float nw = juce::jmin (r.getWidth() * 0.62f, juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), e.name) + 8); g.drawText (e.name, juce::Rectangle<float> (r.getX() + 28, r.getY(), nw, r.getHeight()), juce::Justification::centredLeft, true);
        g.setColour (Colours::text.withAlpha (0.6f * ea)); g.setFont (Theme::browser (12.5f)); g.drawText (e.info, juce::Rectangle<float> (r.getX() + 32 + nw, r.getY(), r.getWidth() - nw - 38, r.getHeight()), juce::Justification::centredRight, true);
    }
    void selectedRowsChanged (int row) override { if (! quiet && list.getNumSelectedRows() == 1) listen (row); }
    void listBoxItemClicked (int row, const juce::MouseEvent& e) override { if (! e.mods.isAnyModifierKeyDown() && list.getNumSelectedRows() == 1 && ! proc.isPreviewing() && heard == row) listen (row); }
    void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override { put(); }
    void returnKeyPressed (int) override { put(); }
    juce::StringArray chosen() const { juce::StringArray s; for (int i = 0; i < list.getNumSelectedRows(); ++i) if (const int r = list.getSelectedRow (i); juce::isPositiveAndBelow (r, (int) rows.size())) s.add (rows[(size_t) r].id); return s; }
    juce::var getDragSourceDescription (const juce::SparseSet<int>& r) override { juce::StringArray s; for (int i = 0; i < r.size(); ++i) if (juce::isPositiveAndBelow (r[i], (int) rows.size())) s.add (rows[(size_t) r[i]].id); return s.isEmpty() ? juce::var() : juce::var ((files() ? "cell-files|" : "cell-preset|") + s.joinIntoString ("|")); }
    void put() { if (onPlace && list.getNumSelectedRows() > 0) onPlace (chosen(), files()); }
    void listen (int row)
    {
        if (! juce::isPositiveAndBelow (row, (int) rows.size())) return; heard = row; const auto id = rows[(size_t) row].id;
        if (files()) { proc.previewFile (juce::File (id)); return; }
        // library sounds are played once by a silent second instance, so the sound loaded in the synth stays untouched
        for (auto& c : cache) if (c.first == id) { proc.previewSample (c.second); return; }
        if (auto* p = lib->find (id)) { const PresetInfo info (*p); if (auto s = proc.renderPreset (info)) { cache.push_back ({ id, s }); if (cache.size() > 24) cache.erase (cache.begin()); proc.previewSample (s); } }
    }
    juce::Rectangle<float> chip (int i) const { const auto a = chipArea.toFloat(); const float w = (a.getWidth() - 4 * 5) / 5, h = (a.getHeight() - 5) / 2; return { a.getX() + (float) (i % 5) * (w + 5), a.getY() + (float) (i / 5) * (h + 5), w, h }; }
    void paint (juce::Graphics& g) override
    {
        Theme::metalPanel (g, *this, getLocalBounds().toFloat(), Colours::panel, false);
        for (int i = 0; i < kinds().size(); ++i)
        {
            const auto r = chip (i); const auto c = i == 0 ? Colours::amber : LibraryPage::categoryColour (kinds()[i]); const bool on = i == kind;
            g.setColour (Colours::ink); g.fillRoundedRectangle (r, 5); g.setColour (on ? c : juce::Colour (0xffd3c9b1).interpolatedWith (c, 0.16f)); g.fillRoundedRectangle (r.reduced (1.4f).withTrimmedBottom (on ? 0.0f : 2.0f), 4);
            if (! on) { g.setColour (c); g.fillRoundedRectangle (r.reduced (5, 5).withWidth (4), 2); } g.setColour (Colours::text); g.setFont (Theme::browser (13.5f, true)); g.drawFittedText (T (kinds()[i].toRawUTF8()), r.reduced (10, 0).toNearestInt(), juce::Justification::centred, 1, 0.7f);
        }
        if (rows.empty()) { g.setColour (Colours::text.withAlpha (0.7f)); g.setFont (Theme::browser (15.0f)); g.drawFittedText (files() ? T ("Keine Samples gefunden.\nOrdner legst du im Sample-Finder fest.") : T ("Kein Sound passt zu dieser Auswahl."), list.getBounds(), juce::Justification::centred, 3); }
    }
    void mouseDown (const juce::MouseEvent& e) override { for (int i = 0; i < kinds().size(); ++i) if (chip (i).contains (e.position)) { kind = i; refill(); } }
    void resized() override
    {
        auto r = getLocalBounds().reduced (10, 9); auto t = r.removeFromTop (30); fromLibrary.setBounds (t.removeFromLeft (112)); t.removeFromLeft (5); fromFiles.setBounds (t.removeFromLeft (140)); t.removeFromLeft (8); genre.setBounds (t.removeFromRight (128).reduced (0, 1)); t.removeFromRight (6); search.setBounds (t);
        r.removeFromTop (7); chipArea = r.removeFromTop (59); r.removeFromTop (5); auto b = r.removeFromBottom (36); r.removeFromBottom (5); place.setBounds (b.removeFromRight (168)); b.removeFromRight (10); transport.setBounds (b); list.setBounds (r);
    }
    void finishAnimations() { cascade = 1; list.repaint(); }
    EchoformProcessor& proc; juce::SharedResourcePointer<PresetLibrary> lib; juce::SharedResourcePointer<SampleLibrary> samples;
    juce::TextButton fromLibrary { T ("Library") }, fromFiles { T ("Meine Samples") }, place { T ("Auf das Pad legen") }; juce::TextEditor search; juce::ComboBox genre; juce::ListBox list; PreviewTransport transport;
    std::vector<Row> rows; std::vector<std::pair<juce::String, SampleData::Ptr>> cache; int kind = 0, libV = -1, smpV = -1, heard = -1; float cascade = 1; bool quiet = false; juce::Rectangle<int> chipArea;
};

// ------------------------------------------------------------------------------------------------ the chosen pad
class PadEditor : public juce::Component, private juce::Timer
{
public:
    struct Knob : public juce::Component
    {
        Knob (const juce::String& n, double lo, double hi, double def, double centre, std::function<juce::String (double)> f) : name (n), format (std::move (f))
        {
            k.setRange (lo, hi); if (centre != 0) k.setSkewFactorFromMidPoint (centre); k.setColour (juce::Slider::rotarySliderFillColourId, Colours::sampler); k.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true); k.setMouseDragSensitivity (220); k.setDoubleClickReturnValue (true, def); addAndMakeVisible (k);
        }
        void paint (juce::Graphics& g) override { auto v = getLocalBounds().removeFromBottom (15).withTrimmedBottom (1); Theme::lcdWindow (g, v.toFloat().reduced (5, 0.5f)); g.setColour (Colours::lcdInk); g.setFont (Theme::mono (11.0f)); g.drawText (format (k.getValue()), v, juce::Justification::centred); g.setColour (Colours::text); g.setFont (juce::FontOptions (11.5f, juce::Font::bold)); g.drawText (Theme::upper (name), 0, getHeight() - 30, getWidth(), 14, juce::Justification::centred); }
        void resized() override { k.setBounds (getLocalBounds().withTrimmedBottom (29).reduced (6, 2)); }
        juce::String name; std::function<juce::String (double)> format; GlowKnob k;
    };
    explicit PadEditor (EchoformProcessor& p) : proc (p)
    {
        auto pct = [] (double v) { return juce::String (juce::roundToInt (v * 100)) + " %"; };
        auto add = [this] (const char* n, double lo, double hi, double def, double c, std::function<juce::String (double)> f, std::function<float& (PadSettings&)> ref) { auto* k = knobs.add (new Knob (T (n), lo, hi, def, c, std::move (f))); refs.push_back (ref); addAndMakeVisible (k); k->k.onDragStart = [this] { proc.pushUndoSnapshot(); }; const size_t i = refs.size() - 1; k->k.onValueChange = [this, k, i] { k->repaint(); if (filling) return; auto s = proc.pad (pad).set; refs[i] (s) = (float) k->k.getValue(); proc.setPadSettings (pad, s); repaint (wave); }; };
        add ("Pegel", -36, 12, 0, 0, [] (double v) { return juce::String (v, 1) + " dB"; }, [] (PadSettings& s) -> float& { return s.level; });
        add ("Pan", -1, 1, 0, 0, [] (double v) { return std::abs (v) < 0.01 ? juce::String ("Mitte") : (v < 0 ? "L " : "R ") + juce::String (juce::roundToInt (std::abs (v) * 100)); }, [] (PadSettings& s) -> float& { return s.pan; });
        add ("Tonhöhe", -24, 24, 0, 0, [] (double v) { return (v > 0 ? "+" : "") + juce::String (v, 1) + " st"; }, [] (PadSettings& s) -> float& { return s.tune; });
        add ("Dynamik", 0, 1, 0.7, 0, pct, [] (PadSettings& s) -> float& { return s.vel; });
        add ("Attack", 0, 1, 0, 0, [] (double v) { return juce::String (juce::roundToInt (1500 * v * v * v)) + " ms"; }, [] (PadSettings& s) -> float& { return s.attack; });
        add ("Decay", 0, 1, 1, 0, [] (double v) { const double t = 0.015 * std::pow (400.0, v); return v >= 0.995 ? T ("ganz") : (t < 1 ? juce::String (juce::roundToInt (t * 1000)) + " ms" : juce::String (t, 1) + " s"); }, [] (PadSettings& s) -> float& { return s.decay; });
        add ("Filter", -1, 1, 0, 0, [] (double v) { return std::abs (v) < 0.01 ? T ("offen") : (v < 0 ? "LP " : "HP ") + juce::String (juce::roundToInt (std::abs (v) * 100)); }, [] (PadSettings& s) -> float& { return s.filter; });
        add ("Drive", 0, 1, 0, 0, pct, [] (PadSettings& s) -> float& { return s.drive; });
        for (int i = 0; i < 3; ++i)
        {
            const char* n[] = { "Rückwärts", "Halten", "Stumm" }; auto* b = keys.add (new juce::TextButton (T (n[i]))); b->setClickingTogglesState (true); b->setColour (juce::TextButton::buttonOnColourId, Colours::sampler); addAndMakeVisible (b);
            b->onClick = [this, i, b] { proc.pushUndoSnapshot(); auto s = proc.pad (pad).set; (i == 0 ? s.reverse : (i == 1 ? s.gate : s.mute)) = b->getToggleState(); proc.setPadSettings (pad, s); repaint(); };
        }
        keys[1]->setTooltip (T ("An: klingt nur, solange die Taste gehalten wird. Aus: jeder Schlag spielt bis zum Ende."));
        for (int n = 0; n < 128; ++n) note.addItem (PadGrid::noteName (n), n + 1); note.setTooltip (T ("Taste, die dieses Pad spielt")); note.onChange = [this] { if (filling) return; auto s = proc.pad (pad).set; s.note = note.getSelectedId() - 1; proc.setPadSettings (pad, s); if (onChanged) onChanged(); };
        choke.addItem (T ("Choke: aus"), 1); for (int n = 1; n <= 8; ++n) choke.addItem (T ("Choke: Gruppe ") + juce::String (n), n + 1); choke.setTooltip (T ("Pads derselben Gruppe schneiden sich gegenseitig ab, zum Beispiel offene und geschlossene Hi-Hat.")); choke.onChange = [this] { if (filling) return; auto s = proc.pad (pad).set; s.choke = choke.getSelectedId() - 1; proc.setPadSettings (pad, s); if (onChanged) onChanged(); };
        clear.onClick = [this] { proc.clearPad (pad); }; for (auto* c : std::initializer_list<juce::Component*> { &note, &choke, &clear }) addAndMakeVisible (c);
        show (0);
    }
    std::function<void()> onChanged;
    void visibilityChanged() override { if (isVisible()) startTimerHz (40); else stopTimer(); }
    void show (int i)
    {
        const auto& p = proc.pad (i); const bool other = i != pad || p.smp.get() != shown; pad = i; filling = true; auto s = p.set;
        for (int k = 0; k < knobs.size(); ++k) { knobs[k]->k.setValue (refs[(size_t) k] (s), juce::dontSendNotification); knobs[k]->setEnabled (p.smp != nullptr); knobs[k]->setAlpha (p.smp != nullptr ? 1.0f : 0.5f); knobs[k]->repaint(); }
        keys[0]->setToggleState (s.reverse, juce::dontSendNotification); keys[1]->setToggleState (s.gate, juce::dontSendNotification); keys[2]->setToggleState (s.mute, juce::dontSendNotification); note.setSelectedId (s.note + 1, juce::dontSendNotification); choke.setSelectedId (s.choke + 1, juce::dontSendNotification); clear.setEnabled (p.smp != nullptr); filling = false;
        if (other)
        {
            shown = p.smp.get(); peaks.clear(); reveal = 0;
            if (p.smp != nullptr) { const int len = p.smp->audio.getNumSamples(); for (int c = 0; c < 420; ++c) { const int a = (int) ((juce::int64) c * len / 420), n = std::max (1, std::min (len - a, len / 420 + 1)); float lo = 0, hi = 0; for (int ch = 0; ch < 2; ++ch) { const auto m = p.smp->audio.findMinMax (ch, a, n); lo = std::min (lo, m.getStart()); hi = std::max (hi, m.getEnd()); } peaks.push_back ({ lo, hi }); } }
        }
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        Theme::metalPanel (g, *this, getLocalBounds().toFloat(), Colours::panel); const auto& p = proc.pad (pad); const auto cc = p.smp != nullptr ? LibraryPage::categoryColour (p.category) : Colours::sampler;
        Theme::labelPlate (g, { 16.0f, 6.0f, (float) getWidth() - 40.0f, 19.0f }, "Pad " + juce::String::charToString ((juce::juce_wchar) ('A' + pad / 16)) + juce::String (pad % 16 + 1) + (p.smp != nullptr ? "   " + p.smp->name : juce::String()), cc);
        auto glass = Theme::crt (g, *this, wave.toFloat()); auto a = glass.reduced (8, 14); area = a;
        if (peaks.empty()) { g.setColour (Colours::phosphor.withAlpha (0.8f)); g.setFont (Theme::browser (15.0f)); g.drawFittedText (T ("Leeres Pad.\nZieh rechts aus der Library einen Sound auf das Pad oder eine Datei aus dem Finder."), glass.reduced (14).toNearestInt(), juce::Justification::centred, 3); Theme::crtOverlay (g, *this, glass); return; }
        const auto& s = p.set; const float pos = proc.padEngine().position[(size_t) pad].load(), n = (float) peaks.size(); float top = 0.05f; for (auto& k : peaks) top = std::max (top, std::max (-k.first, k.second));
        const float secs = (float) (p.smp->audio.getNumSamples() / p.smp->sampleRate), region = std::max (0.001f, (s.end - s.start) * secs);
        auto envAt = [&] (float u) { if (u < s.start || u > s.end) return 0.0f; const float t = (s.reverse ? s.end - u : u - s.start) * secs / std::exp2 (s.tune / 12.0f), at = 1.5f * s.attack * s.attack * s.attack; float e = at > 0.001f ? std::min (1.0f, t / at) : 1.0f; if (s.decay < 0.995f) e *= std::exp (-6.9f * std::max (0.0f, t - at) / (0.015f * std::pow (400.0f, s.decay))); return e; };
        juce::ignoreUnused (region);
        for (size_t c = 0; c < peaks.size(); ++c)
        {
            const float u = (float) c / n, x = a.getX() + u * a.getWidth(), e = envAt (u), t = juce::jlimit (0.0f, 1.0f, reveal * 1.8f - u * 0.8f), gr = reveal >= 1 ? 1.0f : 1 - std::exp (-5 * t) * std::cos (9 * t), k = a.getHeight() * 0.5f / top * gr, lit = pos >= 0 ? std::max (0.0f, 1 - std::abs (u - pos) * 26) : 0.0f;
            g.setColour (cc.withAlpha (0.18f)); g.fillRect (x, a.getCentreY() - peaks[c].second * k, a.getWidth() / n * 0.8f, std::max (1.0f, (peaks[c].second - peaks[c].first) * k));
            g.setColour (cc.interpolatedWith (juce::Colours::white, 0.8f * lit).withAlpha (0.9f)); if (e > 0.01f) g.fillRect (x, a.getCentreY() - peaks[c].second * k * e, a.getWidth() / n * 0.8f, std::max (1.0f, (peaks[c].second - peaks[c].first) * k * e));
        }
        { juce::Path q; for (int i = 0; i <= 160; ++i) { const float u = s.start + (s.end - s.start) * (float) i / 160, x = a.getX() + u * a.getWidth(), y = a.getBottom() - envAt (u) * a.getHeight(); if (i == 0) q.startNewSubPath (x, y); else q.lineTo (x, y); } g.setColour (Colours::phosphor.withAlpha (0.55f)); g.strokePath (q, juce::PathStrokeType (1.3f)); }
        for (int i = 0; i < 2; ++i) { const float x = a.getX() + (i == 0 ? s.start : s.end) * a.getWidth(); g.setColour (Colours::amber); g.fillRect (x - 0.8f, glass.getY() + 2, 1.6f, glass.getHeight() - 4); g.fillRoundedRectangle (x - 8, glass.getY() + 1, 16, 12, 3); g.setColour (Colours::ink); g.setFont (juce::FontOptions (10.0f, juce::Font::bold)); g.drawText (i == 0 ? "S" : "E", (int) x - 8, (int) glass.getY() + 1, 16, 12, juce::Justification::centred); }
        if (pos >= 0) { const float x = a.getX() + pos * a.getWidth(); g.setColour (cc.brighter (0.8f).withAlpha (0.35f)); g.fillRect (x - 3, a.getY(), 6.0f, a.getHeight()); g.setColour (juce::Colours::white); g.fillRect (x - 0.7f, a.getY(), 1.4f, a.getHeight()); }
        g.setColour (Colours::phosphor.withAlpha (0.8f)); g.setFont (Theme::mono (12.0f)); g.drawText (juce::String (secs, 2) + " s   " + p.origin, glass.reduced (8, 3), juce::Justification::bottomLeft); Theme::crtOverlay (g, *this, glass);
    }
    void mouseDown (const juce::MouseEvent& e) override { drag = -1; if (peaks.empty() || ! wave.contains (e.getPosition())) return; const auto& s = proc.pad (pad).set; const float a = std::abs (e.position.x - area.getX() - s.start * area.getWidth()), b = std::abs (e.position.x - area.getX() - s.end * area.getWidth()); if (std::min (a, b) < 14) { drag = a < b ? 0 : 1; proc.pushUndoSnapshot(); } else proc.hitPad (pad, 0.9f); }
    void mouseDrag (const juce::MouseEvent& e) override { if (drag < 0) return; auto s = proc.pad (pad).set; const float u = juce::jlimit (0.0f, 1.0f, (e.position.x - area.getX()) / area.getWidth()); if (drag == 0) s.start = std::min (u, s.end - 0.005f); else s.end = std::max (u, s.start + 0.005f); proc.setPadSettings (pad, s); repaint(); }
    void mouseMove (const juce::MouseEvent& e) override { setMouseCursor (wave.contains (e.getPosition()) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); }
    void resized() override
    {
        auto r = getLocalBounds().reduced (10).withTrimmedTop (20); wave = r.removeFromLeft (getWidth() * 44 / 100); r.removeFromLeft (12);
        auto col = r.removeFromRight (156); for (auto* c : std::initializer_list<juce::Component*> { &note, &choke }) { c->setBounds (col.removeFromTop (27)); col.removeFromTop (5); }
        for (auto* b : keys) { b->setBounds (col.removeFromTop (27)); col.removeFromTop (4); } clear.setBounds (col.removeFromTop (27)); r.removeFromRight (10);
        const int w = r.getWidth() / 4, h = std::min (92, r.getHeight() / 2); for (int i = 0; i < knobs.size(); ++i) knobs[i]->setBounds (r.getX() + (i % 4) * w + (w - 80) / 2, r.getY() + (i / 4) * (h + 4), 80, h);
    }
    void timerCallback() override { if (reveal < 1) { reveal = std::min (1.0f, reveal + 0.05f); repaint (wave); } else if (const float p = proc.padEngine().position[(size_t) pad].load(); p >= 0 || last >= 0) { last = p; repaint (wave); } }
    void finishAnimations() { reveal = 1; repaint(); }
    EchoformProcessor& proc; juce::OwnedArray<Knob> knobs; std::vector<std::function<float& (PadSettings&)>> refs; juce::OwnedArray<juce::TextButton> keys; juce::ComboBox note, choke; juce::TextButton clear { T ("Pad leeren") };
    std::vector<std::pair<float, float>> peaks; const SampleData* shown = nullptr; int pad = -1, drag = -1; float reveal = 1, last = -1; bool filling = false; juce::Rectangle<int> wave; juce::Rectangle<float> area;
};

// ------------------------------------------------------------------------------------------------ page
class DrumView : public juce::Component, private juce::Timer
{
public:
    explicit DrumView (EchoformProcessor& p) : proc (p), grid (p), browser (p), editor (p)
    {
        for (int b = 0; b < 4; ++b) { auto* k = banks.add (new juce::TextButton (juce::String::charToString ((juce::juce_wchar) ('A' + b)))); k->setRadioGroupId (413); k->setClickingTogglesState (true); k->setColour (juce::TextButton::buttonOnColourId, Colours::amber); k->setTooltip (T ("Pads ") + PadGrid::noteName (36 + b * 16) + T (" bis ") + PadGrid::noteName (juce::jmin (127, 51 + b * 16))); k->onClick = [this, b] { grid.setBank (b); }; addAndMakeVisible (k); }
        banks[0]->setToggleState (true, juce::dontSendNotification);
        kitGenre.addItem (T ("Alle Genres"), 1); for (int i = 0; i < PresetLibrary::genres().size(); ++i) kitGenre.addItem (PresetLibrary::genres()[i], i + 2); kitGenre.setSelectedId (3, juce::dontSendNotification); kitGenre.setTooltip (T ("Genre für das gewürfelte Kit"));
        dice.setColour (juce::TextButton::buttonColourId, Colours::sampler); dice.setTooltip (T ("Stellt aus der Library ein komplettes Kit zusammen: Kick, Snare, Clap, Hi-Hats, Percussion, Becken und 808. Belegte Pads dieser Bank werden ersetzt, „Zurück“ holt sie wieder.")); dice.onClick = [this] { roll(); };
        empty.setTooltip (T ("Leert alle Pads")); empty.onClick = [this] { queue.clear(); proc.clearKit(); };
        for (auto* c : std::initializer_list<juce::Component*> { &grid, &browser, &editor, &kitGenre, &dice, &empty }) addAndMakeVisible (c);
        grid.onSelect = [this] (int i) { editor.show (i); }; grid.onEmpty = [this] (int i) { choose (i); }; editor.onChanged = [this] { grid.repaint(); };
        browser.onPlace = [this] (const juce::StringArray& ids, bool files) { const int i = grid.selected; proc.stopPreview(); if (files) grid.loadFiles (ids, i); else grid.loadPresets (ids, i); const int f = proc.freePad (i); if (f >= 0) { if (f / 16 != grid.bank) { banks[f / 16]->setToggleState (true, juce::dontSendNotification); grid.setBank (f / 16); } grid.select (f); } };
    }
    void changed() { editor.show (grid.selected); grid.repaint(); }
    void choose (int i)
    {
        chooser = std::make_unique<juce::FileChooser> (T ("Sounds für die Pads laden"), juce::File(), kAudioWildcard);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems, [safe = juce::Component::SafePointer<DrumView> (this), i] (const juce::FileChooser& fc) { if (safe == nullptr) return; juce::StringArray f; for (auto& x : fc.getResults()) f.add (x.getFullPathName()); if (! f.isEmpty()) safe->grid.loadFiles (f, i); });
    }
    // sixteen fitting sounds, in the usual places of the GM drum map; one per timer tick, so the pads pop up one after the other
    void roll()
    {
        static const char* const plan[16] { "Kick", "Percussion", "Snare", "Clap", "Snare", "Percussion", "Hi-Hat", "Percussion", "Hi-Hat", "Percussion", "Open Hat", "Percussion", "Kick", "Becken", "808", "FX" };
        queue.clear(); auto& rnd = juce::Random::getSystemRandom(); const auto g = kitGenre.getSelectedId() > 1 ? PresetLibrary::genres()[kitGenre.getSelectedId() - 2] : juce::String(); juce::StringArray used;
        for (int k = 0; k < 16; ++k)
        {
            const juce::String want (plan[k]); const bool open = want == "Open Hat"; std::vector<const PresetInfo*> fit;
            for (int pass = 0; pass < 2 && fit.empty(); ++pass)
                for (auto& p : lib->all()) if (p.isFactory() && p.category == (open ? "Hi-Hat" : want) && (pass == 1 || g.isEmpty() || p.genres.contains (g)) && ! used.contains (p.id) && (want != "Hi-Hat" || ! p.name.contains ("Open")) && (! open || p.name.contains ("Open") || pass == 1)) fit.push_back (&p);
            if (fit.empty()) continue; auto* p = fit[(size_t) rnd.nextInt ((int) fit.size())]; used.add (p->id); queue.push_back ({ grid.bank * 16 + k, p->id });
        }
        proc.pushUndoSnapshot(); startTimer (20);
    }
    void timerCallback() override
    {
        if (queue.empty()) { stopTimer(); return; } const auto [i, id] = queue.front(); queue.erase (queue.begin());
        if (auto* p = lib->find (id)) { const PresetInfo info (*p); if (proc.loadPadPreset (i, info, false)) { grid.pop (i); grid.select (i); } }
        if (queue.empty()) grid.select (grid.bank * 16);
    }
    void finishAnimations() { while (! queue.empty()) timerCallback(); grid.finishAnimations(); browser.finishAnimations(); editor.finishAnimations(); }
    void resized() override
    {
        auto r = getLocalBounds(); auto low = r.removeFromBottom (226); r.removeFromBottom (8); editor.setBounds (low);
        browser.setBounds (r.removeFromRight (r.getWidth() * 46 / 100)); r.removeFromRight (10);
        auto t = r.removeFromTop (32); r.removeFromTop (7); for (auto* b : banks) { b->setBounds (t.removeFromLeft (42)); t.removeFromLeft (4); } t.removeFromLeft (8); empty.setBounds (t.removeFromRight (92)); t.removeFromRight (6); dice.setBounds (t.removeFromRight (124)); t.removeFromRight (6); kitGenre.setBounds (t.reduced (0, 2)); grid.setBounds (r);
    }
    EchoformProcessor& proc; juce::SharedResourcePointer<PresetLibrary> lib; PadGrid grid; PadBrowser browser; PadEditor editor; juce::OwnedArray<juce::TextButton> banks; juce::ComboBox kitGenre; juce::TextButton dice { T ("Kit würfeln") }, empty { T ("Kit leeren") };
    std::vector<std::pair<int, juce::String>> queue; std::unique_ptr<juce::FileChooser> chooser;
};
