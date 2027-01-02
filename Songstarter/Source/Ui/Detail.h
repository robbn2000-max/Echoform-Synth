#pragma once
#include "Widgets.h"

namespace st
{
// The rhythm of one element in sixteenths: click places or removes a stroke, dragging sets its strength
class StepGrid : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit StepGrid (Ctx& c) : ctx (c), proc (c.proc) { setTooltip (T ("Klick setzt oder löscht einen Schlag, Ziehen ändert die Stärke, Rechtsklick öffnet Rolls, Zufall, Tonhöhe und mehr.")); startTimerHz (30); }
    int brush = 0, page = 0; juce::Rectangle<float> cellArea() const { return area; }
    void paint (juce::Graphics& g) override
    {
        const auto& s = proc.slot (ctx.selected); const auto glass = getLocalBounds().toFloat(); Theme::field (g, glass, 5); area = glass.reduced (8, 6); if (! s.used()) return; const auto& p = s.pattern; const auto c = roleColour (s.role);
        const auto r = proc.engine.slots[ctx.selected].current(); const int slices = r != nullptr ? (int) r->slices.size() : 0; strip = slices > 1 ? area.removeFromTop (26) : juce::Rectangle<float>(); area.removeFromTop (slices > 1 ? 4 : 0);
        if (slices > 1) for (int i = 0; i < slices; ++i)
        {
            const auto q = strip.withWidth (strip.getWidth() / (float) slices).translated (strip.getWidth() / (float) slices * (float) i, 0).reduced (0.7f, 0); const auto& k = r->slices[(size_t) i]; const auto col = k.kick > 0.4f ? roleColour (Role::kick) : k.snare > 0.4f ? roleColour (Role::snare) : roleColour (Role::hat); g.setColour (col.withAlpha (i == brush ? 0.95f : 0.35f)); g.fillRoundedRectangle (q, 2); g.setColour (Col::ink.withAlpha (0.8f)); g.setFont (Theme::mono (10.5f)); if (q.getWidth() > 13) g.drawText (juce::String (i + 1), q.toNearestInt(), juce::Justification::centred);
        }
        const int n = cells(), first = page * 64; const float w = area.getWidth() / (float) n;
        for (int i = 0; i < n; ++i) { auto q = area.withWidth (w).translated (w * (float) i, 0).reduced (w > 8 ? 1.0f : 0.4f, 0); g.setColour (Col::phosphor.withAlpha (i % 16 == 0 ? 0.15f : i % 4 == 0 ? 0.105f : 0.05f)); g.fillRoundedRectangle (q, 3); }
        if (! p.on) { g.setColour (Col::phosphor.withAlpha (0.8f)); g.setFont (Theme::browser (16)); g.drawFittedText (s.source->info.isLoop ? T ("Der Loop läuft mit seinem eigenen Rhythmus. „Rhythmus an“ legt jeden Schlag einzeln auf das Raster.") : T ("Klick auf ein Feld setzt den ersten Schlag, oder wähle unter „Muster“ einen fertigen Rhythmus."), area.reduced (20, 4).toNearestInt(), juce::Justification::centred, 2); return; }
        for (size_t i = 0; i < p.steps.size(); ++i)
        {
            const auto& q = p.steps[i]; const float x = area.getX() + w * (float) (q.beat * 4 - first); if (x < area.getX() - 1 || x >= area.getRight()) continue; const int parts = juce::jlimit (1, 8, q.repeats); auto cell = juce::Rectangle<float> (x, area.getY(), w, area.getHeight()).reduced (w > 8 ? 1.5f : 0.6f, 1); auto bar = cell.withTop (cell.getBottom() - std::max (4.0f, cell.getHeight() * q.velocity));
            auto col = c; if (slices > 1) { const auto& k = r->slices[(size_t) (q.slice % slices)]; col = (k.kick > 0.4f ? roleColour (Role::kick) : k.snare > 0.4f ? roleColour (Role::snare) : roleColour (Role::hat)).brighter (0.15f); } for (int k = 0; k < parts; ++k) { g.setColour (col.withAlpha (0.35f + 0.6f * q.chance)); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() / (float) parts).translated (bar.getWidth() / (float) parts * (float) k, 0).withTrimmedRight (parts > 1 ? 1.0f : 0.0f), 2); }
            g.setColour (Col::ink); g.setFont (Theme::mono (10.5f)); if (w > 15) { if (q.semis != 0) g.drawText ((q.semis > 0 ? "+" : "") + juce::String (q.semis), cell.withTop (cell.getBottom() - 13).toNearestInt(), juce::Justification::centred); else if (slices > 1) g.drawText (juce::String (q.slice % slices + 1), cell.withTop (cell.getBottom() - 13).toNearestInt(), juce::Justification::centred); }
        }
        if (head >= 0) { const float x = area.getX() + w * (float) (head * 4 - first); if (x >= area.getX() && x < area.getRight()) { g.setColour (juce::Colours::white.withAlpha (0.8f)); g.fillRect (x, area.getY(), 1.5f, area.getHeight()); } }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        held = -1; const auto& s = proc.slot (ctx.selected); if (! s.used()) return; const auto r = proc.engine.slots[ctx.selected].current(); if (strip.contains (e.position) && r != nullptr && ! r->slices.empty()) { brush = juce::jlimit (0, (int) r->slices.size() - 1, (int) ((e.position.x - strip.getX()) / strip.getWidth() * (float) r->slices.size())); repaint(); return; }
        if (! area.contains (e.position)) return; if (! s.pattern.on && s.source->info.isLoop) return; ctx.remember(); auto p = s.pattern; if (! p.on) { p.on = true; if (p.steps.empty()) p.beats = 4; } const int i = page * 64 + juce::jlimit (0, cells() - 1, (int) ((e.position.x - area.getX()) / area.getWidth() * (float) cells()));
        for (size_t k = 0; k < p.steps.size(); ++k) if ((int) std::lround (p.steps[k].beat * 4) == i) held = (int) k; if (e.mods.isPopupMenu()) { if (held >= 0) menu (held); return; } made = held < 0;
        if (made) { Step q; q.beat = i * 0.25; q.slice = brush; q.velocity = 0.8f; p.steps.push_back (q); held = (int) p.steps.size() - 1; proc.setPattern (ctx.selected, p); } grab = p.steps[(size_t) held].velocity; repaint();
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (held < 0 || e.mods.isPopupMenu()) return; if (std::abs (e.getDistanceFromDragStartY()) > 3) { made = true; auto p = proc.slot (ctx.selected).pattern; if (held >= (int) p.steps.size()) return; p.steps[(size_t) held].velocity = juce::jlimit (0.05f, 1.0f, grab - (float) e.getDistanceFromDragStartY() / area.getHeight()); proc.setPattern (ctx.selected, p); repaint(); } }
    void mouseUp (const juce::MouseEvent& e) override { if (held >= 0 && ! made && ! e.mods.isPopupMenu()) { auto p = proc.slot (ctx.selected).pattern; if (held < (int) p.steps.size()) { p.steps.erase (p.steps.begin() + held); proc.setPattern (ctx.selected, p); } } held = -1; repaint(); }
    int pages() const { return std::max (1, (int) std::ceil (length() * 4 / 64.0)); }
private:
    double length() const { const auto& s = proc.slot (ctx.selected); return s.pattern.on ? s.pattern.beats : s.used() && s.source->info.isLoop ? s.source->info.beats : 4; }
    int cells() const { return juce::jlimit (4, 64, (int) std::lround (length() * 4) - page * 64); }
    void menu (int k)
    {
        const auto q = proc.slot (ctx.selected).pattern.steps[(size_t) k]; juce::PopupMenu m, roll, chance, pitch, len; for (int i : { 1, 2, 3, 4, 6, 8 }) roll.addItem (100 + i, i == 1 ? juce::String ("Kein Roll") : juce::String (i) + "-fach", true, q.repeats == i); for (int i : { 100, 75, 50, 25 }) chance.addItem (200 + i, juce::String (i) + " %", true, std::lround (q.chance * 100) == i); for (int i = 12; i >= -12; --i) pitch.addItem (400 + i, (i > 0 ? "+" : "") + juce::String (i) + " HT", true, q.semis == i);
        const char* names[] { "So lang wie die Aufnahme", "1/16", "1/8", "1/4", "1/2" }; const float v[] { 0, 0.25f, 0.5f, 1, 2 }; for (int i = 0; i < 5; ++i) len.addItem (500 + i, names[i], true, q.length == v[i]); m.addSubMenu ("Roll", roll); m.addSubMenu ("Wahrscheinlichkeit", chance); m.addSubMenu (T ("Tonhöhe"), pitch); m.addSubMenu (T ("Länge"), len); m.addItem (1, T ("Löschen")); juce::Component::SafePointer<StepGrid> me (this); const int slot = ctx.selected;
        m.showMenuAsync (juce::PopupMenu::Options(), [me, k, slot] (int i) { if (me == nullptr || i == 0) return; auto p = me->proc.slot (slot).pattern; if (k >= (int) p.steps.size()) return; auto& x = p.steps[(size_t) k]; static const float v2[] { 0, 0.25f, 0.5f, 1, 2 }; if (i == 1) p.steps.erase (p.steps.begin() + k); else if (i < 200) x.repeats = i - 100; else if (i <= 300) x.chance = (float) (i - 200) / 100; else if (i < 450) x.semis = i - 400; else x.length = v2[i - 500]; me->proc.setPattern (slot, p); me->repaint(); });
    }
    void timerCallback() override { if (! isShowing()) return; const double b = proc.engine.running.load() ? std::fmod (proc.engine.songBeat.load(), std::max (1.0, length())) : -1; if (b != head) { head = b; repaint(); } }
    Ctx& ctx; Processor& proc; juce::Rectangle<float> area, strip; int held = -1; bool made = false; float grab = 0; double head = -1;
};

// What the element plays, as notes
class NoteView : public juce::Component
{
public:
    explicit NoteView (Ctx& c) : ctx (c), proc (c.proc) {}
    void paint (juce::Graphics& g) override
    {
        const auto glass = getLocalBounds().toFloat(); Theme::field (g, glass, 5); const auto a = glass.reduced (8, 6); const auto& s = proc.slot (ctx.selected); auto say = [&] (const juce::String& t) { g.setColour (Col::phosphor.withAlpha (0.85f)); g.setFont (Theme::browser (16)); g.drawFittedText (t, a.toNearestInt(), juce::Justification::centred, 2); };
        if (! s.used()) return; std::vector<Note> n; double beats = 4;
        if (isDrum (s.role) || s.pattern.on) { const auto p = s.pattern.on ? s.pattern : layerPattern (*s.source, Lane::all); beats = p.beats; for (auto& q : compiled (p, proc.params.get (ctx.selected, pQuant), proc.params.get (ctx.selected, pSwing))) n.push_back ({ q.beat, q.beat + 0.2, 60 + q.semis, q.velocity }); }
        else if (! s.source->hasNotes()) { proc.findNotes (ctx.selected); say (T ("Noten werden erkannt …")); return; }
        else { const double k = s.source->info.isLoop ? s.source->info.bpm / 60 : proc.tempo() / 60; beats = s.source->info.isLoop ? s.source->info.beats : std::max (1.0, s.source->info.loopSeconds * k); const int st = proc.transposeFor (ctx.selected) + juce::roundToInt (proc.params.get (ctx.selected, pTune)); for (auto q : s.source->notes()) n.push_back ({ q.start * k, q.end * k, q.pitch + st, q.velocity }); }
        if (n.empty()) { say (T ("Keine Noten gefunden.")); return; } int lo = 127, hi = 0; for (auto& q : n) { lo = std::min (lo, q.pitch); hi = std::max (hi, q.pitch); } lo -= 2; hi += 2; if (hi - lo < 14) { const int m = (hi + lo) / 2; lo = m - 7; hi = m + 7; } const float h = a.getHeight() / (float) (hi - lo + 1);
        for (int p = lo; p <= hi; ++p) { const float y = a.getBottom() - h * (float) (p - lo + 1); const int k = p % 12; if (k == 1 || k == 3 || k == 6 || k == 8 || k == 10) { g.setColour (Col::ink.withAlpha (0.35f)); g.fillRect (a.getX(), y, a.getWidth(), h); } if (k == 0) { g.setColour (Col::phosphor.withAlpha (0.5f)); g.setFont (Theme::mono (10)); g.drawText ("C" + juce::String (p / 12 - 2), (int) a.getX() + 1, (int) (y + h / 2) - 6, 24, 12, juce::Justification::left); } }
        for (double b = 0; b < beats; b += 1) { g.setColour (Col::phosphor.withAlpha (std::fmod (b, 4.0) == 0 ? 0.3f : 0.09f)); g.fillRect (a.getX() + a.getWidth() * (float) (b / beats), a.getY(), 1.0f, a.getHeight()); }
        const auto c = roleColour (s.role); for (auto& q : n) { auto r = juce::Rectangle<float> (a.getX() + a.getWidth() * (float) (q.start / beats), a.getBottom() - h * (float) (q.pitch - lo + 1), std::max (2.5f, a.getWidth() * (float) ((q.end - q.start) / beats) - 1), std::max (2.5f, h - 1)); g.setColour (c.withAlpha (0.4f + 0.6f * q.velocity)); g.fillRoundedRectangle (r, 1.5f); g.setColour (juce::Colours::white.withAlpha (0.35f)); g.fillRect (r.withHeight (1)); }
    }
private:
    Ctx& ctx; Processor& proc;
};

// The chosen element: one line of actions and five pages from simple to deep
class Detail : public juce::Component, private juce::ChangeListener
{
public:
    explicit Detail (Ctx& c) : ctx (c), proc (c.proc), grid (c), notes (c),
        midi (T ("MIDI ziehen"), Col::import, [this] { const auto f = proc.slot (ctx.selected).used() ? proc.midiFile (ctx.selected) : juce::File(); if (f == juce::File()) ctx.say (T ("Hier gibt es keine Noten.")); return f; }), audio (T ("Audio ziehen"), Col::sampler, [this] { return proc.slot (ctx.selected).used() ? proc.audioFile (ctx.selected) : juce::File(); })
    {
        static const char* const names[] { "Klang", "Nachbau", "Effekte", "Rhythmus", "Noten" }; for (int i = 0; i < 5; ++i) { auto* b = tabs.add (new juce::TextButton (names[i])); styleTab (*b, Col::accent); b->setRadioGroupId (72); b->onClick = [this, i] { show (i); }; addAndMakeVisible (b); }
        auto box = [this] (int page, const char* t, juce::Colour col, std::initializer_list<std::initializer_list<int>> l) { auto* b = boxes.add (new Box (proc, T (t), col, l)); pageOf.push_back (page); addChildComponent (b); };
        box (0, "Mischen", Col::synth, { { pLevel, pPan }, { pDuck, pDuckBy } }); box (0, "Tonhöhe", Col::import, { { pTune, pFine, pFormant }, { pKeyFollow, pKeepForm, pTape } }); box (0, "Form", Col::sampler, { { pAttack, pLength, pPunch, pRing }, { pSpeed, pReverse, pQuant } }); box (0, "Farbe", Col::amber, { { pDrive, pCrush, pComp }, { pLow, pHigh, pReverb } });
        box (1, "Neu gespielt", Col::import, { { pRebuild, pCharacter }, { pWave, pOctave } }); box (1, "Dichte", Col::synth, { { pUnison, pSub }, { pSmear } }); box (1, "Klangfarbe der Aufnahme", Col::amber, { { pBright, pBody, pNoise }, { pStroke } });
        box (2, "Filter", Col::import, { { pFilter }, { pCutoff, pReso } }); box (2, "Sättigung", Col::sampler, { { pDriveType }, { pDrive, pCrush } }); box (2, "Bewegung", Col::synth, { { pTremType, pTremDiv, pTrem }, { pStutter, pStutPart, pWidth } }); box (2, "Raum", Col::fx, { { pDelayType, pDelayDiv, pDelay }, { pReverbType, pReverbSize, pReverb } }); box (2, "Platz machen", Col::amber, { { pDuckBy }, { pDuck, pDuckRel } });
        box (3, "Timing", Col::sampler, { { pQuant, pSwing }, { pVel } }); box (4, "Spielweise", Col::phosphor, { { pPlay }, { pFollow, pVel } });
        addChildComponent (grid); addChildComponent (notes); addAndMakeVisible (midi); addAndMakeVisible (audio); midi.setTooltip (T ("Die Noten dieses Elements in den Arranger oder den Key-Editor ziehen.")); audio.setTooltip (T ("Dieses Element als fertige Audiodatei in Songtempo und Songtonart herausziehen."));
        for (auto* b : { &vary1, &more, &rhythm, &pattern, &bars }) { styleKey (*b, Col::amber, false); addAndMakeVisible (b); } amount.setRange (0.1, 1); amount.setValue (0.6, juce::dontSendNotification); amount.setSliderStyle (juce::Slider::LinearHorizontal); amount.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0); amount.setColour (juce::Slider::trackColourId, Col::accent); amount.setTooltip (T ("Wie weit sich die Variation vom Original entfernt")); addAndMakeVisible (amount);
        vary1.setTooltip (T ("Erfindet eine neue Version dieses Elements: Tonhöhe, Länge, Klangfarbe, Oszillatoren, Effekte. Jeder Klick eine andere.")); vary1.onClick = [this] { if (! proc.slot (ctx.selected).used()) return; ctx.remember(); vary (proc, ctx.selected, (float) amount.getValue(), dice); };
        styleKey (cloneKey, Col::sampler, false); addChildComponent (cloneKey); cloneKey.onClick = [this] { if (onClone) onClone (ctx.selected); }; more.onClick = [this] { if (onMenu) onMenu (ctx.selected); }; rhythm.onClick = [this] { toggleRhythm(); }; pattern.onClick = [this] { patterns(); }; bars.onClick = [this] { if (grid.pages() > 1) { grid.page = (grid.page + 1) % grid.pages(); refresh(); return; } lengths(); };
        for (int r = 0; r < kRoles; ++r) role.addItem (roleName ((Role) r), r + 1); role.onChange = [this] { const int r = role.getSelectedId() - 1; if (r >= 0 && proc.slot (ctx.selected).used() && (int) proc.slot (ctx.selected).role != r) proc.setRole (ctx.selected, (Role) r); }; role.setTooltip ("Art des Elements"); addAndMakeVisible (role);
        name.setEditable (false, true, false); name.setFont (Theme::browser (17, true)); name.setColour (juce::Label::textColourId, Col::text); name.setTooltip ("Doppelklick benennt um"); name.onTextChange = [this] { if (proc.slot (ctx.selected).used()) proc.rename (ctx.selected, name.getText()); }; addAndMakeVisible (name); proc.addChangeListener (this); tabs[0]->setToggleState (true, juce::dontSendNotification); show (0); refresh();
    }
    ~Detail() override { proc.removeChangeListener (this); }
    std::function<void (int)> onMenu, onClone; void showClone() { const auto& q = proc.slot (ctx.selected).source; const bool mine = proc.cloner.busy() && proc.cloner.current() == ctx.selected, made = q != nullptr && ! q->patch.isEmpty(); cloneKey.setButtonText (mine ? juce::String ((int) (100 * proc.cloner.progress())) + " %" : made ? T ("In CELL öffnen") : T ("Klonen")); cloneKey.setEnabled (q != nullptr && ! proc.cloner.busy() && (made || Cloner::whyNot (q.get()).isEmpty())); cloneText = q == nullptr ? juce::String() : mine ? T ("Der Klang wird gerade nachgebaut …") : made ? T ("Dieser Klang kommt aus dem Synthesizer von CELL. Dort ist jeder Teil davon veränderbar, du hörst es gleich im Loop.") : Cloner::whyNot (q.get()).isEmpty() ? (q->info.isLoop && isDrum (q->info.role) ? T ("Baut einen Schlag mit dem Synthesizer von CELL nach. Akustische Drums klingen als Original natürlicher: Lege ihnen lieber über „Mehr“ einen CELL-Sound dazu.") : T ("Baut einen einzelnen Schlag oder Ton mit dem Synthesizer von CELL nach. Der Rhythmus bleibt.")) : Cloner::whyNot (q.get()); repaint(); } int page = 0;
    void show (int p) { page = p; tabs[p]->setToggleState (true, juce::dontSendNotification); for (int i = 0; i < boxes.size(); ++i) boxes[i]->setVisible (pageOf[(size_t) i] == p); grid.setVisible (p == 3); notes.setVisible (p == 4); for (auto* b : { &rhythm, &pattern, &bars }) b->setVisible (p == 3); cloneKey.setVisible (p == 1); resized(); repaint(); }
    void refresh()
    {
        const int s = ctx.selected; const auto& i = proc.slot (s); for (auto* b : boxes) { b->bind (s); b->tint (i.used() ? roleColour (i.role) : Col::dim); b->setEnabled (i.used()); b->setAlpha (i.used() ? 1.0f : 0.55f); } for (auto* b : tabs) b->setColour (juce::TextButton::buttonOnColourId, i.used() ? roleColour (i.role) : Col::dim); name.setColour (juce::Label::textColourId, i.used() ? roleColour (i.role) : Col::dim); name.setText (i.used() ? i.name : T ("Leerer Platz ") + juce::String (s + 1), juce::dontSendNotification); role.setSelectedId (i.used() ? (int) i.role + 1 : 0, juce::dontSendNotification);
        if (s != last) { last = s; grid.page = 0; grid.brush = 0; } grid.page = std::min (grid.page, grid.pages() - 1); rhythm.setButtonText (i.pattern.on ? "Rhythmus aus" : "Rhythmus an"); bars.setButtonText (grid.pages() > 1 ? "Teil " + juce::String (grid.page + 1) + " von " + juce::String (grid.pages()) : T ("Länge: ") + juce::String ((i.pattern.on ? i.pattern.beats : 4) / 4, 0) + (i.pattern.beats > 4 && i.pattern.on ? " Takte" : " Takt")); showClone();
    }
    void paint (juce::Graphics& g) override { if (page == 1) { Theme::panel (g, cloneBox.toFloat(), Col::panelHi); Theme::title (g, cloneBox.toFloat().withHeight (18).translated (13, 6), "One-Shot"); g.setColour (Col::text); g.setFont (Theme::browser (13.5f)); g.drawFittedText (cloneText, cloneBox.reduced (12, 0).withTrimmedTop (28).withTrimmedBottom (52), juce::Justification::topLeft, 9, 1.0f); } Theme::panel (g, getLocalBounds().withHeight (40).toFloat()); const auto c = roleColour (proc.slot (ctx.selected).role); g.setColour (c); g.fillRoundedRectangle (10, 9, 30, 22, 4); g.setColour (Col::ink); g.setFont (Theme::mono (15)); g.drawText (juce::String (ctx.selected + 1), 10, 9, 30, 22, juce::Justification::centred); }
    void resized() override
    {
        auto r = getLocalBounds(); auto h = r.removeFromTop (40).reduced (8, 6); h.removeFromLeft (38); audio.setBounds (h.removeFromRight (106)); h.removeFromRight (4); midi.setBounds (h.removeFromRight (102)); h.removeFromRight (10); more.setBounds (h.removeFromRight (84)); h.removeFromRight (4); amount.setBounds (h.removeFromRight (80)); h.removeFromRight (4); vary1.setBounds (h.removeFromRight (92)); h.removeFromRight (8); role.setBounds (h.removeFromRight (120).reduced (0, 2)); h.removeFromRight (6); name.setBounds (h);
        r.removeFromTop (5); auto t = r.removeFromTop (30); const int w = (t.getWidth() - 4 * 6) / 5; for (auto* b : tabs) { b->setBounds (t.removeFromLeft (w)); t.removeFromLeft (6); } r.removeFromTop (5);
        if (page == 3) { auto side = r.removeFromLeft (190); for (int i = 0; i < boxes.size(); ++i) if (pageOf[(size_t) i] == 3) boxes[i]->setBounds (side); r.removeFromLeft (6); auto k = r.removeFromTop (30); rhythm.setBounds (k.removeFromLeft (130)); k.removeFromLeft (5); pattern.setBounds (k.removeFromLeft (120)); k.removeFromLeft (5); bars.setBounds (k.removeFromLeft (140)); r.removeFromTop (5); grid.setBounds (r); return; }
        if (page == 4) { for (int i = 0; i < boxes.size(); ++i) if (pageOf[(size_t) i] == 4) boxes[i]->setBounds (r.removeFromLeft (190)); r.removeFromLeft (6); notes.setBounds (r); return; }
        if (page == 1) { cloneBox = r.removeFromRight (196); r.removeFromRight (6); cloneKey.setBounds (cloneBox.reduced (12, 10).removeFromBottom (32)); } float sum = 0; int n = 0; for (int i = 0; i < boxes.size(); ++i) if (pageOf[(size_t) i] == page) { sum += boxes[i]->units() + 0.35f; ++n; } const float avail = (float) (r.getWidth() - 6 * (n - 1)); float x = (float) r.getX(); for (int i = 0; i < boxes.size(); ++i) if (pageOf[(size_t) i] == page) { const float q = avail * (boxes[i]->units() + 0.35f) / sum; boxes[i]->setBounds ((int) x, r.getY(), (int) q, r.getHeight()); x += q + 6; }
    }
private:
    void toggleRhythm() { const int s = ctx.selected; const auto& i = proc.slot (s); if (! i.used()) return; ctx.remember(); auto p = i.pattern; if (p.on) p.on = false; else if (p.steps.empty()) { if (i.source->info.isLoop) p = patternFromHits (*i.source); else { p.on = true; p.beats = 4; } } else p.on = true; proc.setPattern (s, p); }
    void patterns()
    {
        if (! proc.slot (ctx.selected).used()) return; juce::PopupMenu m; const auto& b = beats(); m.addItem (200, T ("Rhythmus der Aufnahme"), proc.slot (ctx.selected).source->info.isLoop); m.addItem (201, "Alles leeren"); m.addSeparator(); for (size_t i = 0; i < b.size(); ++i) { if (i > 0 && b[i].role != b[i - 1].role) m.addSeparator(); m.addItem ((int) i + 1, T (b[i].name)); } juce::Component::SafePointer<Detail> me (this); const int s = ctx.selected;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&pattern), [me, s] (int k) { if (me == nullptr || k == 0) return; me->ctx.remember(); auto p = me->proc.slot (s).pattern; if (k == 200) p = patternFromHits (*me->proc.slot (s).source); else if (k == 201) { p.on = true; p.steps.clear(); } else p = patternOf (beats()[(size_t) k - 1]); me->proc.setPattern (s, p); });
    }
    void lengths() { juce::PopupMenu m; for (int i : { 1, 2, 4, 8 }) m.addItem (i, juce::String (i) + (i == 1 ? " Takt" : " Takte")); juce::Component::SafePointer<Detail> me (this); const int s = ctx.selected; m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&bars), [me, s] (int k) { if (me == nullptr || k == 0 || ! me->proc.slot (s).used()) return; me->ctx.remember(); auto p = me->proc.slot (s).pattern; const double was = p.beats; p.beats = k * 4; if (p.beats > was) { const auto one = p.steps; for (double o = was; o < p.beats - 0.01; o += was) for (auto q : one) { q.beat += o; if (q.beat < p.beats) p.steps.push_back (q); } } else p.steps.erase (std::remove_if (p.steps.begin(), p.steps.end(), [&] (const Step& q) { return q.beat >= p.beats; }), p.steps.end()); p.on = true; me->proc.setPattern (s, p); }); }
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    Ctx& ctx; Processor& proc; juce::OwnedArray<juce::TextButton> tabs; juce::OwnedArray<Box> boxes; std::vector<int> pageOf; StepGrid grid; NoteView notes; DragOut midi, audio; juce::TextButton vary1 { "Variieren" }, more { T ("Mehr …") }, rhythm { "Rhythmus an" }, pattern { "Muster" }, bars { T ("Länge") }; juce::Slider amount; juce::ComboBox role; juce::Label name; juce::TextButton cloneKey { "Klonen" }; juce::String cloneText; juce::Rectangle<int> cloneBox; juce::Random dice; int last = -1;
};
} // namespace st
