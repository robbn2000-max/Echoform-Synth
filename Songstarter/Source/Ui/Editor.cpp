#include "Editor.h"
#include "../../../Source/PresetLibrary.h"
#include "../../../Source/PluginProcessor.h"

namespace st
{
juce::AudioProcessorEditor* makeEditor (Processor& p) { return new Editor (p); }

// ---------------------------------------------------------------------------------------------------------------- saving
struct Window::SavePanel : public juce::Component
{
    SavePanel (Window& o, bool only) : owner (o), one (only)
    {
        styleField (name, "Name"); const auto& s = owner.proc.slot (owner.ctx.selected); name.setText (one ? s.name : owner.proc.meta.name.isEmpty() ? T ("Neuer Songstarter") : owner.proc.meta.name); addAndMakeVisible (name); genre.addItemList (allGenres(), 1); const int g = allGenres().indexOf (owner.proc.meta.genre); genre.setSelectedId (g >= 0 ? g + 1 : 2, juce::dontSendNotification); addAndMakeVisible (genre);
        part.addItemList ({ "Ganzer Songstarter", "Nur Drums" }, 1); part.setSelectedId (1, juce::dontSendNotification); if (! one) addAndMakeVisible (part); for (auto* b : { &ok, &no }) { styleKey (*b, Col::synth, false); addAndMakeVisible (b); } ok.onClick = [this] { store(); }; no.onClick = [this] { close(); }; name.onReturnKey = [this] { store(); }; name.onEscapeKey = [this] { close(); };
    }
    void close() { juce::MessageManager::callAsync ([w = juce::Component::SafePointer<Window> (&owner)] { if (w != nullptr) w->panel = nullptr; }); }
    void store()
    {
        PresetMeta m; m.name = name.getText().trim(); if (m.name.isEmpty()) return; m.genre = genre.getText(); auto& p = owner.proc; const auto& s = p.slot (owner.ctx.selected); m.category = one ? roleId (s.role) : part.getSelectedId() == 2 ? "drums" : "mix"; const auto dir = Processor::presetFolder().getChildFile (one ? "Instrumente" : "Songstarter").getChildFile (juce::File::createLegalFileName (m.genre)); const auto f = dir.getChildFile (juce::File::createLegalFileName (m.name) + ".songstarter");
        const bool good = one ? p.saveSlot (owner.ctx.selected, f, m) : p.savePreset (f, m); owner.say (good ? T ("Gespeichert: ") + m.name : T ("Das Preset konnte nicht gespeichert werden.")); if (good) owner.ctx.lib->rescan(); close();
    }
    void paint (juce::Graphics& g) override { g.fillAll (Col::ink.withAlpha (0.55f)); Theme::metalPanel (g, box().toFloat(), Col::panel); Theme::labelPlate (g, box().toFloat().withHeight (18).withWidth (230).translated (14, 8), Theme::upper (one ? T ("Element speichern") : T ("Songstarter speichern")), Col::synth); g.setColour (Col::text); g.setFont (Theme::browser (13)); g.drawText ("Genre", box().getX() + 20, box().getY() + 78, 80, 26, juce::Justification::centredLeft); if (! one) g.drawText ("Inhalt", box().getX() + 20, box().getY() + 110, 80, 26, juce::Justification::centredLeft); }
    void resized() override { auto b = box().reduced (20, 0); name.setBounds (b.getX(), b.getY() + 38, b.getWidth(), 30); genre.setBounds (b.getX() + 80, b.getY() + 78, b.getWidth() - 80, 26); part.setBounds (b.getX() + 80, b.getY() + 110, b.getWidth() - 80, 26); ok.setBounds (b.getRight() - 110, b.getBottom() - 42, 110, 30); no.setBounds (b.getRight() - 226, b.getBottom() - 42, 110, 30); }
    void visibilityChanged() override { if (isShowing()) name.grabKeyboardFocus(); }
    juce::Rectangle<int> box() const { return getLocalBounds().withSizeKeepingCentre (400, 196); }
    Window& owner; bool one; juce::TextEditor name; juce::ComboBox genre, part; juce::TextButton ok { "Speichern" }, no { "Abbrechen" };
};

// CELL itself, opened on the patch of one element
struct Window::CellWindow : public juce::DocumentWindow
{
    CellWindow (Window& o, EchoformProcessor& p, const juce::String& n) : juce::DocumentWindow ("CELL: " + n, Col::bg, juce::DocumentWindow::closeButton), owner (o) { setUsingNativeTitleBar (true); setContentOwned (p.createEditor(), true); setResizable (false, false); setAlwaysOnTop (true); }
    void closeButtonPressed() override { juce::MessageManager::callAsync ([w = juce::Component::SafePointer<Window> (&owner)] { if (w != nullptr) w->closeCell(); }); }
    Window& owner;
};
void Window::closeCell() { if (cellWindow == nullptr) return; proc.cloner.endEdit(); cellWindow = nullptr; if (onCellClosed) onCellClosed(); }
void Window::editInCell (int s)
{
    closeCell(); ctx.select (s); ctx.remember(); auto* p = proc.cloner.edit (s); if (p == nullptr) { say (T ("Dieses Element stammt nicht aus CELL. Klone es zuerst.")); return; } cellWindow = std::make_unique<CellWindow> (*this, *p, proc.slot (s).name); if (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_SNAPSHOTS", {}).isEmpty()) { cellWindow->centreAroundComponent (this, cellWindow->getWidth(), cellWindow->getHeight()); cellWindow->setVisible (true); cellWindow->toFront (true); }
}
void Window::clone (int s)
{
    juce::String e; ctx.select (s); ctx.remember(); juce::Component::SafePointer<Window> me (this);
    if (proc.cloner.start (s, 2, e, [me] (juce::String x, int score) { if (me != nullptr) me->say (x.isNotEmpty() ? x : T ("Geklont, Ähnlichkeit ") + juce::String (score) + T (" von 100. „In CELL öffnen“ macht jeden Teil des Klangs veränderbar.")); })) say (T ("Der Klang wird nachgebaut, das Original spielt solange weiter.")); else { ctx.forget(); say (e); }
}

// ---------------------------------------------------------------------------------------------------------------- window
Window::Window (Processor& p) : ctx (p), proc (p), browser (ctx), rack (ctx), detail (ctx), mix (T ("Mix ziehen"), Col::synth, [this] { return proc.mixFile(); })
{
    for (auto* c : std::initializer_list<juce::Component*> { &browser, &rack, &detail, &prev, &next, &saveKey, &back, &play, &tube, &mix, &root, &mode, &master }) addAndMakeVisible (c);
    for (auto* b : { &prev, &next, &saveKey, &back }) styleKey (*b, Col::amber, false); styleKey (play, Col::phosphor, true); styleKey (tube, Col::import, true); mix.setTooltip (T ("Alles zusammen als Audiodatei herausziehen."));
    ctx.onSelect = [this] { detail.refresh(); rack.repaint(); }; ctx.onSay = [this] (juce::String t) { say (t); };
    browser.onUse = [this] (const Item& i, int s) { use (i, s); }; rack.onDropItem = [this] (int i, int s) { const auto l = browser.all; if (l != nullptr && i >= 0 && i < (int) l->size()) { browser.stop(); use ((*l)[(size_t) i], s); } }; rack.onMenu = [this] (int s) { slotMenu (s); }; detail.onMenu = [this] (int s) { slotMenu (s); }; detail.onClone = [this] (int s) { const auto& q = proc.slot (s).source; if (q != nullptr && ! q->patch.isEmpty()) editInCell (s); else clone (s); };
    prev.onClick = [this] { step (-1); }; next.onClick = [this] { step (1); }; saveKey.onClick = [this] { juce::PopupMenu m; m.addItem (1, T ("Ganzen Songstarter speichern …")); m.addItem (2, T ("Nur das gewählte Element speichern …"), proc.slot (ctx.selected).used()); m.addSeparator(); m.addItem (3, T ("Neu anfangen (alles leeren)")); juce::Component::SafePointer<Window> me (this); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&saveKey), [me] (int k) { if (me == nullptr) return; if (k == 1 || k == 2) me->save (k == 2); else if (k == 3) { me->ctx.remember(); me->proc.clearAll(); } }); };
    back.onClick = [this] { if (! ctx.undo()) say (T ("Es gibt nichts zurückzunehmen.")); }; play.onClick = [this] { if (play.getToggleState()) proc.engine.startPreview(); else proc.engine.stopPreview(); play.setButtonText (play.getToggleState() ? "Stopp" : "Start"); }; play.setTooltip (T ("Spielt den Songstarter, auch wenn Cubase steht.")); tube.onClick = [this] { if (onTube) onTube (tube.getToggleState()); }; tube.setToggleState (proc.tube.load(), juce::dontSendNotification);
    root.addItemList ({ T ("Tonart: automatisch"), "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "H" }, 1); mode.addItemList ({ "Dur", "Moll" }, 1);
    auto put = [this] (const char* id, float v) { auto* q = proc.params.state.getParameter (id); q->beginChangeGesture(); q->setValueNotifyingHost (q->convertTo0to1 (v)); q->endChangeGesture(); };
    root.onChange = [this, put] { const int r = root.getSelectedId() - 1; put ("keyauto", r == 0 ? 1.0f : 0.0f); if (r > 0) put ("keyroot", (float) r); sync(); proc.update(); }; mode.onChange = [this, put] { put ("keymode", mode.getSelectedId() == 2 ? 1.0f : 0.0f); sync(); proc.update(); }; root.setTooltip (T ("Alle melodischen Elemente folgen dieser Tonart. Automatisch: aus der Akkordspur, dem Mithör-Eingang oder gespielten Noten."));
    master.setSliderStyle (juce::Slider::LinearHorizontal); master.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0); master.setColour (juce::Slider::trackColourId, Col::synth); master.setTooltip (T ("Gesamtlautstärke")); masterTie = std::make_unique<juce::SliderParameterAttachment> (*proc.params.state.getParameter ("master"), master);
    for (int s = 0; s < kSlots; ++s) if (proc.slot (s).used()) { ctx.selected = s; break; } detail.refresh(); proc.addChangeListener (this); sync(); setWantsKeyboardFocus (true);
}
Window::~Window() { closeCell(); proc.removeChangeListener (this); proc.engine.stopPreview(); proc.stopAudition(); }
void Window::sync() { root.setSelectedId (proc.params.keyAuto->load() > 0.5f ? 1 : juce::roundToInt (proc.params.keyRoot->load()) + 1, juce::dontSendNotification); mode.setSelectedId (proc.params.keyMode->load() > 0.5f ? 2 : 1, juce::dontSendNotification); mode.setEnabled (root.getSelectedId() > 1); repaint (0, 0, getWidth(), 56); }
void Window::say (const juce::String& t) { message = t; messageAt = juce::Time::getMillisecondCounter(); repaint(); }
int Window::firstFree() const { return proc.slot (ctx.selected).used() ? proc.freeSlot() : ctx.selected; }

void Window::step (int by)
{
    const auto l = ctx.lib->items(); if (l == nullptr) return; std::vector<const Item*> v; for (auto& i : *l) if (i.kind == Item::preset && i.song) v.push_back (&i); if (v.empty()) { say (T ("Noch keine eigenen Songstarter gespeichert.")); return; } int at = by > 0 ? -1 : 0; for (size_t i = 0; i < v.size(); ++i) if (v[i]->file == proc.meta.file) at = (int) i; use (*v[(size_t) ((at + by + (int) v.size()) % (int) v.size())], -1);
}
void Window::use (const Item& i, int s)
{
    juce::String e;
    if (i.kind == Item::preset && i.song) { ctx.remember(); if (! proc.loadPreset (i.file, e)) say (e); for (int k = 0; k < kSlots; ++k) if (proc.slot (k).used()) { ctx.select (k); break; } return; }
    if (s < 0) s = firstFree(); if (s < 0) { say (T ("Alle 16 Plätze sind belegt.")); return; } ctx.remember();
    if (i.kind == Item::preset) { if (! proc.loadSlot (s, i.file, e)) say (e); ctx.select (s); }
    else if (i.kind == Item::cell)
    {
        juce::SharedResourcePointer<ef::PresetLibrary> lib; if (i.cellIndex >= (int) lib->all().size()) return; const auto& p = lib->all()[(size_t) i.cellIndex]; if (auto c = proc.cellSound (p)) { const auto was = proc.slot (s); proc.setSource (s, c, p.name); if (was.used() && was.pattern.on && was.role == i.role) proc.setPattern (s, was.pattern); ctx.select (s); }      // a single sound takes over the rhythm of the one it replaces
    }
    else useFile (i.file, s);
}
void Window::useFile (const juce::File& f, int s)
{
    if (f.hasFileExtension ("songstarter")) { Item i; i.kind = Item::preset; PresetMeta m; Processor::readMeta (f, m); i.song = m.section != "instrument"; i.file = f; use (i, s); return; }
    if (s < 0) s = firstFree(); if (s < 0) { say (T ("Alle 16 Plätze sind belegt.")); return; } ctx.select (s); juce::Component::SafePointer<Window> me (this);
    proc.loadLater (s, f, [me, s] (juce::String e)
    {
        if (me == nullptr) return; me->say (e); me->detail.refresh(); if (e.isNotEmpty() || me->proc.slot (s).role != Role::mix || ! Separator::available()) return;
        juce::PopupMenu m; m.addSectionHeader (T ("Das ist ein ganzer Songstarter-Loop")); m.addItem (1, T ("In einzelne Elemente zerlegen")); m.addItem (2, T ("Als Ganzes verwenden")); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&me->rack), [me, s] (int k) { if (me != nullptr && k == 1) me->takeApart (s); });
    });
}
void Window::takeApart (int s)
{
    if (! Separator::available()) { say (T ("Die Stem Separation ist auf diesem Rechner noch nicht installiert.")); return; } ctx.remember(); juce::Component::SafePointer<Window> me (this); proc.separateIntoSlots (proc.slot (s).source, [me] (juce::String e) { if (me == nullptr) return; me->say (e.isEmpty() ? T ("Der Loop ist zerlegt. Jedes Element liegt auf einem eigenen Platz.") : e); me->ctx.select (0); });
}
void Window::save (bool one) { panel = std::make_unique<SavePanel> (*this, one); panel->setBounds (getLocalBounds()); addAndMakeVisible (*panel); panel->name.grabKeyboardFocus(); panel->name.selectAll(); }

void Window::slotMenu (int s)
{
    const auto& i = proc.slot (s); juce::PopupMenu m; const bool used = i.used(), drums = used && i.source->info.hits.size() > 1 && isDrum (i.role), rhythm = used && (i.pattern.on || i.source->info.isLoop);
    juce::SharedResourcePointer<ef::PresetLibrary> lib; static const struct { const char* cat; const char* text; Lane lane; } kinds[] { { "Kick", "Kick dazu", Lane::kick }, { "Snare", "Snare dazu", Lane::snare }, { "Clap", "Clap dazu", Lane::snare }, { "Hi-Hat", "Hi-Hat dazu", Lane::hat } }; juce::PopupMenu layers;
    for (int k = 0; k < 4; ++k) { juce::PopupMenu one; int n = 0, at = 0; for (auto& p : lib->all()) { if (p.category == kinds[k].cat && p.isFactory()) { one.addItem (10000 * (k + 1) + at, p.name); if (++n % 26 == 0) one.addColumnBreak(); } ++at; } layers.addSubMenu (kinds[k].text, one); }
    m.addSubMenu (T ("One-Shot aus CELL auf die Schläge legen"), layers, rhythm); m.addItem (2, T ("Drums in Kick, Snare und Hi-Hat aufteilen"), drums); m.addItem (3, T ("In einzelne Elemente zerlegen (Stem Separation)"), used); m.addItem (8, T ("Klonen: mit dem Synthesizer von CELL nachbauen"), used && ! proc.cloner.busy() && Cloner::whyNot (i.source.get()).isEmpty()); m.addItem (9, T ("Klang in CELL öffnen …"), used && ! i.source->patch.isEmpty()); m.addSeparator();
    juce::PopupMenu tempo; if (used && i.source->info.isLoop) { const double b = i.source->info.bpm; tempo.addItem (20, juce::String (b / 2, 1) + " BPM (halb)"); tempo.addItem (21, juce::String (b * 2, 1) + " BPM (doppelt)"); } m.addSubMenu (T ("Tempo der Aufnahme berichtigen"), tempo, used && i.source->info.isLoop); juce::PopupMenu keys; if (used) for (int k = 0; k < 24; ++k) { Key q; q.root = k % 12; q.mode = k < 12 ? Mode::minor : Mode::major; keys.addItem (40 + k, q.text(), true, i.source->info.key.root == q.root && i.source->info.key.mode == q.mode); if (k == 11) keys.addColumnBreak(); } m.addSubMenu (T ("Tonart der Aufnahme berichtigen"), keys, used && ! isDrum (i.role)); m.addSeparator();
    m.addItem (4, "Duplizieren", used && proc.freeSlot() >= 0); m.addItem (5, T ("Alles zurücksetzen"), used); m.addItem (6, T ("Element speichern …"), used); m.addItem (7, "Entfernen", used); juce::Component::SafePointer<Window> me (this);
    m.showMenuAsync (juce::PopupMenu::Options(), [me, s] (int k)
    {
        if (me == nullptr || k == 0) return; auto& p = me->proc; auto& c = me->ctx;
        if (k >= 10000) { juce::SharedResourcePointer<ef::PresetLibrary> l; const auto& q = l->all()[(size_t) (k % 10000)]; c.remember(); const int t = p.addLayer (s, kinds[k / 10000 - 1].lane, p.cellSound (q), q.name); if (t < 0) me->say (T ("Kein Platz mehr frei.")); else { c.select (t); me->say (q.name + T (" spielt jetzt jeden dieser Schläge mit.")); } return; }
        if (k == 3) { me->takeApart (s); return; } if (k == 6) { c.select (s); me->save (true); return; } if (k == 8) { me->clone (s); return; } if (k == 9) { me->editInCell (s); return; } c.remember();
        if (k == 2) { if (! p.splitDrums (s)) me->say (T ("Dafür sind zu wenige Plätze frei oder zu wenige verschiedene Schläge da.")); } else if (k == 4) { const int t = p.freeSlot (s); p.copySlot (s, t); c.select (t); } else if (k == 5) p.params.resetSlot (s); else if (k == 7) p.clearSlot (s);
        else { auto src = p.slot (s).source->copy(); auto& a = src->info; if (k == 20) { a.bpm /= 2; a.beats /= 2; } else if (k == 21) { a.bpm *= 2; a.beats *= 2; } else { a.key.root = (k - 40) % 12; a.key.mode = k < 52 ? Mode::minor : Mode::major; a.key.confidence = 1; } p.setSource (s, src, p.slot (s).name, false); }
    });
}

bool Window::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 0)) { back.triggerClick(); return true; } if (k.getKeyCode() == juce::KeyPress::deleteKey || k.getKeyCode() == juce::KeyPress::backspaceKey) { if (proc.slot (ctx.selected).used()) { ctx.remember(); proc.clearSlot (ctx.selected); } return true; } return false;      // the space bar stays with the host
}
void Window::mouseDown (const juce::MouseEvent& e) { if (lcd.contains (e.getPosition())) browser.pick (-1); }

void Window::paint (juce::Graphics& g)
{
    Theme::cached (g, *this, getLocalBounds().toFloat(), "wall", [this] (juce::Graphics& q)
    {
        juce::ColourGradient w (Col::bg.brighter (0.22f), 0, 56, Col::wallLo.darker (0.15f), 0, (float) getHeight(), false); q.setGradientFill (w); q.fillAll(); for (int y = 56; y < getHeight(); y += 250) for (int x = 0; x < getWidth(); x += 240) { const auto p = juce::Rectangle<float> ((float) x + 2, (float) y + 2, 236, 246); q.setColour (Col::ink.withAlpha (0.28f)); q.drawRect (p.expanded (1.5f), 1.5f); q.setColour (juce::Colours::white.withAlpha (0.1f)); q.fillRect (p.withHeight (2)); q.fillRect (p.withWidth (2)); for (auto c : { p.getTopLeft().translated (9, 9), p.getBottomRight().translated (-9, -9) }) Theme::rivet (q, c, 3); } Theme::grain (q, getLocalBounds().toFloat(), 0.12f); Theme::grime (q, getLocalBounds().toFloat(), 0.7f, 5);
    });
    const auto hdr = juce::Rectangle<float> (0, 0, (float) getWidth(), 56);
    Theme::cached (g, *this, hdr.withHeight (58), "header", [&] (juce::Graphics& q)
    {
        juce::ColourGradient h (Col::shadow.interpolatedWith (Theme::ambient, 0.35f).brighter (0.1f), 0, 0, Col::shadow.interpolatedWith (Theme::ambient, 0.2f).darker (0.15f), 0, 50, false); q.setGradientFill (h); q.fillRect (hdr); q.setColour (juce::Colours::white.withAlpha (0.12f)); q.fillRect (hdr.withHeight (1.5f)); Theme::grain (q, hdr, 0.12f); Theme::grime (q, hdr, 0.4f, 9); q.setColour (Col::ink); q.fillRect (hdr.withTop (50)); Theme::stripes (q, { 0, 50, hdr.getWidth(), 7 }, { Col::synth, Col::amber, Col::import }); for (float x : { 7.0f, hdr.getRight() - 7 }) for (float y : { 8.0f, 42.0f }) Theme::rivet (q, { x, y }, 2.6f);
        juce::GlyphArrangement a; a.addLineOfText (juce::Font (juce::FontOptions (30.0f, juce::Font::bold)).withHorizontalScale (1.02f).withExtraKerningFactor (0.03f), "SONGSTARTER", 15, 33); juce::Path p; a.createPath (p); p.applyTransform (juce::AffineTransform::shear (-0.18f, 0).translated (6, 0)); q.setColour (Col::import); q.fillPath (p, juce::AffineTransform::translation (3.2f, 2.4f)); q.setColour (Col::synth); q.fillPath (p, juce::AffineTransform::translation (1.6f, 1.2f)); q.setColour (Col::cream); q.fillPath (p); q.setColour (Col::ink); q.strokePath (p, juce::PathStrokeType (1.2f)); q.setColour (Col::phosphor.withAlpha (0.85f)); q.setFont (juce::FontOptions (9.0f, juce::Font::bold)); q.drawText ("LOOP-LABOR", 18, 38, 130, 10, juce::Justification::left);
    });
    Theme::lcdWindow (g, lcd.toFloat()); g.setColour (Col::lcdInk); g.setFont (Theme::browser (16, true)); g.drawFittedText (proc.meta.name.isEmpty() ? T ("Neuer Songstarter") : proc.meta.name, lcd.reduced (10, 2).withTrimmedBottom (14), juce::Justification::centredLeft, 1, 0.8f); g.setFont (Theme::mono (11.5f)); int n = 0; for (int s = 0; s < kSlots; ++s) n += proc.slot (s).used(); g.drawText (juce::String (n) + " von 16 Elementen", lcd.reduced (10, 2).withTop (lcd.getBottom() - 16), juce::Justification::centredLeft);
    Theme::lcdWindow (g, song.toFloat()); g.setColour (Col::lcdInk); g.setFont (Theme::mono (17)); g.drawText (juce::String (proc.tempo(), 1).replaceCharacter ('.', ',') + " BPM", song.reduced (8, 1).withTrimmedBottom (15), juce::Justification::centredLeft); g.setFont (Theme::mono (11.5f)); const auto k = proc.songKey(); g.drawText (k.known() ? k.text() + (proc.params.keyAuto->load() > 0.5f ? " (" + proc.keySourceText() + ")" : juce::String()) : T ("keine Tonart"), song.reduced (8, 1).withTop (song.getBottom() - 16), juce::Justification::centredLeft);
    { auto m = meter.toFloat(); g.setColour (Col::ink); g.fillRoundedRectangle (m, 4); auto f = m.reduced (4); g.setColour (Col::slot); g.fillRoundedRectangle (f, 2); for (int i = 0; i < 16; ++i) { const float v = (float) i / 16; g.setColour ((i > 13 ? juce::Colour (0xffe0503f) : i > 10 ? Col::amber : Col::phosphor).withAlpha (needle > v ? 1.0f : 0.14f)); g.fillRect (f.getX() + 2 + (f.getWidth() - 4) * v, f.getY() + 2, (f.getWidth() - 4) / 16 - 1.5f, f.getHeight() - 4); } }
}
void Window::paintOverChildren (juce::Graphics& g)
{
    Theme::cached (g, *this, getLocalBounds().toFloat(), "room", [this] (juce::Graphics& q) { const auto b = getLocalBounds().toFloat(); q.setColour (Theme::ambient.withAlpha (0.06f)); q.fillRect (b.withTrimmedTop (56)); Theme::grain (q, b, 0.05f); juce::ColourGradient v (juce::Colours::transparentBlack, b.getCentreX(), b.getCentreY() * 0.9f, juce::Colour (0xff0c1024).withAlpha (0.28f), 0, 0, true); q.setGradientFill (v); q.fillRect (b); });
    if (message.isNotEmpty()) { const float age = (float) (juce::Time::getMillisecondCounter() - messageAt) / 1000, a = juce::jlimit (0.0f, 1.0f, 4.5f - age); const auto f = Theme::browser (16); auto b = juce::Rectangle<float> (juce::GlyphArrangement::getStringWidth (f, message) + 44, 34).withCentre ({ (float) rack.getBounds().getCentreX(), (float) rack.getBottom() - 30 }); g.setColour (Col::ink.withAlpha (0.9f * a)); g.fillRoundedRectangle (b, 8); g.setColour (Col::phosphor.withAlpha (a)); g.drawRoundedRectangle (b.reduced (1.5f), 7, 1.2f); g.setFont (f); g.drawText (message, b.toNearestInt(), juce::Justification::centred); }
}
void Window::resized()
{
    auto r = getLocalBounds(); auto h = r.removeFromTop (56).reduced (16, 7).withTrimmedBottom (2); h.removeFromLeft (232); prev.setBounds (h.removeFromLeft (28).reduced (0, 3)); h.removeFromLeft (3); lcd = h.removeFromLeft (190).reduced (0, 1); h.removeFromLeft (3); next.setBounds (h.removeFromLeft (28).reduced (0, 3)); h.removeFromLeft (6); saveKey.setBounds (h.removeFromLeft (92).reduced (0, 3)); h.removeFromLeft (4); back.setBounds (h.removeFromLeft (74).reduced (0, 3)); h.removeFromLeft (12); play.setBounds (h.removeFromLeft (76).reduced (0, 3)); h.removeFromLeft (8);
    song = h.removeFromLeft (122).reduced (0, 1); h.removeFromLeft (5); root.setBounds (h.removeFromLeft (122).reduced (0, 7)); h.removeFromLeft (3); mode.setBounds (h.removeFromLeft (62).reduced (0, 7)); tube.setBounds (h.removeFromRight (72).reduced (0, 3)); h.removeFromRight (6); auto v = h.withTrimmedLeft (8); meter = v.removeFromTop (17); master.setBounds (v.withTrimmedTop (3));
    r.reduce (10, 8); browser.setBounds (r.removeFromLeft (318)); r.removeFromLeft (8); detail.setBounds (r.removeFromBottom (318)); r.removeFromBottom (7); rack.setBounds (r); mix.setBounds (rack.getRight() - 112, rack.getY() + 3, 100, 20); mix.toFront (false); if (panel != nullptr) panel->setBounds (getLocalBounds());
}
void Window::tick()
{
    if (cellWindow != nullptr && proc.cloner.edited() < 0) closeCell(); if (const int p = proc.cloner.busy() ? (int) (100 * proc.cloner.progress()) : -1; p != shownPercent) { shownPercent = p; detail.showClone(); }
    const float t = juce::jlimit (0.0f, 1.0f, (db (proc.level.load()) + 48) / 48), was = needle; needle += (t - needle) * (t > needle ? 0.7f : 0.2f); if (std::abs (needle - was) > 0.004f) repaint (meter); const auto k = proc.songKey().text() + (proc.params.keyAuto->load() > 0.5f ? proc.keySourceText() : juce::String()); if (proc.tempo() != shownBpm || k != shownKey) { shownBpm = proc.tempo(); shownKey = k; repaint (song); rack.repaint(); }
    if (message.isNotEmpty()) { if (juce::Time::getMillisecondCounter() - messageAt > 4600) message.clear(); if (message.isEmpty() || juce::Time::getMillisecondCounter() - messageAt > 3400) repaint (rack.getBounds()); } if (play.getToggleState() != proc.engine.previewing()) { play.setToggleState (proc.engine.previewing(), juce::dontSendNotification); play.setButtonText (play.getToggleState() ? "Stopp" : "Start"); }
}

// ---------------------------------------------------------------------------------------------------------------- frame
static bool quiet() { return juce::SystemStats::getEnvironmentVariable ("ECHOFORM_SNAPSHOTS", {}).isNotEmpty(); }
Editor::Editor (Processor& p) : juce::AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&look); juce::LookAndFeel::setDefaultLookAndFeel (&look); content = std::make_unique<Window> (p); addAndMakeVisible (stage); stage.addAndMakeVisible (*content); content->setBounds (0, 0, baseW, baseH); crt = std::make_unique<ef::CrtScreen> (stage); addChildComponent (*crt); crt->setAmbient (quiet() ? 0 : 1); content->onCellClosed = [this] { juce::LookAndFeel::setDefaultLookAndFeel (&look); }; content->onTube = [this] (bool on) { setTube (on); }; setTube (p.tube.load());
    const int w = juce::jlimit (baseW / 2, baseW * 2, p.uiWidth.load()); setResizable (true, true); setResizeLimits (baseW / 2, baseH / 2, baseW * 2, baseH * 2); if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) baseW / baseH); setSize (w, w * baseH / baseW); startTimerHz (30);
}
Editor::~Editor() { stopTimer(); crt = nullptr; content = nullptr; juce::LookAndFeel::setDefaultLookAndFeel (nullptr); setLookAndFeel (nullptr); }
void Editor::setTube (bool on) { const bool fresh = on && ! crt->isVisible() && isShowing(); crt->setVisible (on); if (fresh) crt->playPowerOn(); proc.tube = on; content->tube.setToggleState (on, juce::dontSendNotification); repaint(); }
void Editor::resized() { stage.setBounds (getLocalBounds()); crt->setBounds (getLocalBounds()); content->setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW)); proc.uiWidth = getWidth(); }
void Editor::timerCallback() { content->tick(); }
juce::Point<int> Editor::inside (int x, int y) const { juce::Point<float> p ((float) x, (float) y); if (crt->isVisible()) p = crt->toStage (p); return content->rack.getLocalPoint (&stage, p).roundToInt(); }
static bool usable (const juce::String& f) { return juce::File (f).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3;songstarter"); }
bool Editor::isInterestedInFileDrag (const juce::StringArray& f) { for (auto& x : f) if (usable (x)) return true; return false; }
void Editor::fileDragMove (const juce::StringArray&, int x, int y) { const auto p = inside (x, y); content->rack.dropHint (content->rack.contains (p) ? content->rack.slotAt (p) : -1); }
void Editor::fileDragExit (const juce::StringArray&) { content->rack.dropHint (-1); }
void Editor::filesDropped (const juce::StringArray& f, int x, int y) { const auto p = inside (x, y); int s = content->rack.contains (p) ? content->rack.slotAt (p) : -1; content->rack.dropHint (-1); content->ctx.remember(); for (auto& q : f) if (usable (q)) { content->useFile (juce::File (q), s); s = -1; for (int k = 0; k < kSlots; ++k) if (! proc.slot (k).used() && ! proc.loading (k)) { s = k; break; } if (s < 0) break; } }
} // namespace st
