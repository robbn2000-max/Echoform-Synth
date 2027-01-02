// the window as a person uses it: dropping files, clicking, drawing strokes, undo, saving, loading
template <class T> static T* findIn (juce::Component& c, const std::function<bool (T&)>& is) { if (auto* t = dynamic_cast<T*> (&c)) if (is (*t)) return t; for (auto* k : c.getChildren()) if (auto* t = findIn<T> (*k, is)) return t; return nullptr; }
static juce::TextButton* key (juce::Component& c, const juce::String& text) { return findIn<juce::TextButton> (c, [&] (juce::TextButton& b) { return b.getButtonText() == text && b.isVisible(); }); }
static void pump (int ms = 60) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
static bool press (juce::Component& c, const juce::String& text) { auto* b = key (c, text); check (b != nullptr, "Taste fehlt: " + text); if (b == nullptr) return false; b->triggerClick(); pump (150); return true; }
static juce::MouseEvent mouse (juce::Component& c, juce::Point<float> p, juce::Point<float> down, bool moved) { const auto t = juce::Time::getCurrentTime(); return { juce::Desktop::getInstance().getMainMouseSource(), p, juce::ModifierKeys::leftButtonModifier, 1.0f, 0, 0, 0, 0, &c, &c, t, down, t, 1, moved }; }
static void drag (juce::Component& c, juce::Point<float> a, juce::Point<float> b) { c.mouseDown (mouse (c, a, a, false)); if (a != b) c.mouseDrag (mouse (c, b, a, true)); c.mouseUp (mouse (c, b, a, a != b)); pump (20); }
static void paintAll (Editor& e) { e.createComponentSnapshot (e.getLocalBounds(), true, 0.5f); }
static bool waitFor (const std::function<bool()>& f) { for (int i = 0; i < 400 && ! f(); ++i) pump (50); return f(); }

static void testUi()
{
    Rig r (100); auto& p = r.p; std::unique_ptr<juce::AudioProcessorEditor> made (p.createEditor()); auto& e = dynamic_cast<Editor&> (*made); auto& w = e.window(); auto& c = w.ctx; paintAll (e); auto used = [&] { int n = 0; for (int s = 0; s < kSlots; ++s) n += p.slot (s).used(); return n; };
    // two files dropped at once take the free slots
    check (e.isInterestedInFileDrag ({ kLoop + "Kick.wav" }) && ! e.isInterestedInFileDrag ({ "/tmp/x.txt" }), "nur Audio und Presets annehmen"); const auto at = e.getLocalPoint (&w.rack, juce::Point<int> (200, 40)); e.filesDropped ({ kLoop + "Kick.wav", kLoop + "Keys.wav" }, at.x, at.y);
    check (waitFor ([&] { return used() == 2; }), "zwei Dateien hineingezogen: " + juce::String (used())); pump (200); int keys = -1, kick = -1; for (int s = 0; s < kSlots; ++s) if (p.slot (s).used()) (p.slot (s).name.containsIgnoreCase ("kick") ? kick : keys) = s; check (kick >= 0 && keys >= 0, "beide erkannt"); if (kick < 0 || keys < 0) return;
    // every page for a filled and an empty slot
    for (int s : { kick, keys, 15 }) { c.select (s); for (auto* t : { "Klang", "Nachbau", "Effekte", "Rhythmus", "Noten" }) { press (w.detail, t); paintAll (e); } }
    // a knob reaches the sound of the chosen slot only
    c.select (keys); press (w.detail, "Klang"); auto* tune = findIn<Ctl> (w.detail, [] (Ctl& k) { return k.k == pTune && k.isShowing() == k.isShowing() && k.getParentComponent()->isVisible(); }); check (tune != nullptr, "Tonhöhe-Regler"); if (tune != nullptr) { auto* s = findIn<juce::Slider> (*tune, [] (juce::Slider&) { return true; }); s->setValue (5); pump(); check (p.params.get (keys, pTune) == 5 && p.params.get (kick, pTune) == 0, "Regler wirkt auf das gewählte Element"); }
    // vary and take back
    const auto before = p.params.get (keys, pCutoff); juce::MemoryBlock a, b, d; p.getStateInformation (a); press (w.detail, "Variieren"); p.getStateInformation (b); check (! (a == b), "Variieren ändert etwas"); press (w, T ("Zurück")); p.getStateInformation (d); check (p.params.get (keys, pCutoff) == before && p.params.get (keys, pTune) == 5, "Zurück stellt alles wieder her");
    // rhythm: on, a stroke away, its strength, back again
    c.select (kick); press (w.detail, "Rhythmus"); press (w.detail, "Rhythmus an"); const auto steps = p.slot (kick).pattern.steps; check (p.slot (kick).pattern.on && ! steps.empty(), "Rhythmus aus der Aufnahme"); auto* grid = findIn<StepGrid> (w.detail, [] (StepGrid&) { return true; }); paintAll (e); pump (80);
    if (grid != nullptr && ! steps.empty())
    {
        auto count = [&] { return (int) p.slot (kick).pattern.steps.size(); }; const int n = count(), cells = std::min (64, (int) std::lround (p.slot (kick).pattern.beats * 4)); const auto g = grid->cellArea(); auto cell = [&] (int i, float h) { return juce::Point<float> (g.getX() + g.getWidth() * ((float) i + 0.5f) / (float) cells, g.getY() + g.getHeight() * h); }; const int i = (int) std::lround (steps[0].beat * 4);
        drag (*grid, cell (i, 0.5f), cell (i, 0.5f)); check (count() == n - 1, "Klick löscht den Schlag: " + juce::String (count()) + " statt " + juce::String (n - 1)); drag (*grid, cell (i, 0.5f), cell (i, 0.5f)); check (count() == n, "Klick setzt ihn wieder"); drag (*grid, cell (i, 0.3f), cell (i, 0.8f)); check (count() == n && p.slot (kick).pattern.steps.back().velocity < 0.5f, "Ziehen ändert die Stärke"); for (int k = 0; k < 3; ++k) press (w, T ("Zurück")); check (count() == n && std::abs (p.slot (kick).pattern.steps[0].beat - steps[0].beat) < 1e-9, "drei Schritte zurück");
    }
    // play key, tube, key list
    press (w, "Start"); check (p.engine.previewing(), "Start spielt"); press (w, "Stopp"); check (! p.engine.previewing(), "Stopp hält an"); w.root.setSelectedId (6, juce::sendNotificationSync); check (p.songKey().root == 4, "Tonart von Hand: E"); w.root.setSelectedId (1, juce::sendNotificationSync);
    // dragging out gives files that exist
    check (p.midiFile (keys).existsAsFile() && p.audioFile (keys).existsAsFile() && p.mixFile().existsAsFile(), "MIDI, Audio und Mix zum Herausziehen");
    // save one element, delete it, drop the preset on another slot
    const auto home = juce::File::createTempFile (""); home.createDirectory(); PresetMeta m; m.name = "Probe"; m.genre = "Trap"; const auto f = home.getChildFile ("Probe.songstarter"), all = home.getChildFile ("Alles.songstarter"); check (p.saveSlot (keys, f, m), "Element gespeichert"); check (p.savePreset (all, m), "Songstarter gespeichert"); c.select (keys); w.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)); check (! p.slot (keys).used(), "Entf entfernt das Element"); w.useFile (f, 9); pump (100); check (p.slot (9).used() && p.params.get (9, pTune) == 5, "Element-Preset auf Platz 10");
    p.clearAll(); check (used() == 0, "alles leer"); pump(); paintAll (e); w.useFile (all, -1); pump (100); check (used() == 2 && p.params.get (keys, pTune) == 5, "ganzer Songstarter geladen"); home.deleteRecursively();
    // closing while something loads must not hurt
    w.useFile (juce::File (kLoop + "Strings.wav"), 12); made = nullptr; check (waitFor ([&] { return ! p.loading (12); }), "Laden endet ohne Fenster");
    // a small and a large window
    std::unique_ptr<juce::AudioProcessorEditor> two (p.createEditor()); for (int x : { 640, 1920 }) { two->setSize (x, x * 860 / 1280); pump(); paintAll (dynamic_cast<Editor&> (*two)); }
}
