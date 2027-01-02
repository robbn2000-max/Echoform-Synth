#pragma once
#include "Widgets.h"

namespace st
{
// The library: whole Songstarters or single elements, sorted by kind and genre
class Browser : public juce::Component, private juce::ListBoxModel, private juce::ChangeListener, private juce::Timer
{
public:
    explicit Browser (Ctx& c) : ctx (c), proc (c.proc)
    {
        // the tabs act a moment later: a button still looks through its neighbours while it is clicked, and chips() replaces some of them
        for (auto* b : { &songTab, &partTab }) { styleTab (*b, Col::accent); b->setRadioGroupId (71); addAndMakeVisible (b); b->onClick = [this, b] { if (b->getToggleState()) juce::MessageManager::callAsync ([me = juce::Component::SafePointer<Browser> (this)] { if (me != nullptr) me->pick (-1); }); }; } songTab.setToggleState (true, juce::dontSendNotification);
        styleField (search, T ("Suchen: Name, Pack, Tonart …")); search.onTextChange = [this] { filter(); }; addAndMakeVisible (search);
        genre.addItem ("Alle Genres", 1); genre.addItemList (allGenres(), 2); genre.setSelectedId (1, juce::dontSendNotification); genre.onChange = [this] { filter(); }; kind.addItemList ({ "Alles", "Nur Loops", "Nur One-Shots", "Nur Presets", "Favoriten" }, 1); kind.setSelectedId (1, juce::dontSendNotification); kind.onChange = [this] { filter(); }; addAndMakeVisible (genre); addAndMakeVisible (kind);
        list.setModel (this); list.setRowHeight (38); list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack); addAndMakeVisible (list);
        styleKey (play, Col::import, false); styleKey (load, Col::accent, false); load.setColour (juce::TextButton::buttonColourId, Col::accent); load.setColour (juce::TextButton::textColourOffId, Col::ink); styleKey (folders, Col::import, false); play.setTooltip (T ("Vorhören in Songtempo und Songtonart")); play.onClick = [this] { if (proc.isAuditioning()) stop(); else hear (list.getSelectedRow()); }; load.onClick = [this] { use (list.getSelectedRow(), -1); }; folders.onClick = [this] { sources(); }; for (auto* b : { &play, &load, &folders }) addAndMakeVisible (b);
        volume.setRange (0, 1); volume.setValue (proc.engine.auditionLevel.load(), juce::dontSendNotification); volume.setSliderStyle (juce::Slider::LinearHorizontal); volume.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0); volume.setColour (juce::Slider::trackColourId, Col::accent); volume.setTooltip (T ("Lautstärke beim Vorhören")); volume.onValueChange = [this] { proc.engine.auditionLevel = (float) volume.getValue(); }; addAndMakeVisible (volume);
        ctx.lib->addChangeListener (this); chips(); filter(); startTimerHz (8);
    }
    ~Browser() override { ctx.lib->removeChangeListener (this); list.setModel (nullptr); }
    juce::Component& loadKey() { return load; }
    std::function<void (const Item&, int slot)> onUse; Items all; std::vector<int> shown;
    bool songs() const { return songTab.getToggleState(); }
    void showParts() { songTab.setToggleState (false, juce::dontSendNotification); partTab.setToggleState (true, juce::dontSendNotification); pick (-1); } void pick (int g) { group = g; sub = -1; chips(); filter(); } void showSelected (int r) { list.selectRow (r); }

    void paint (juce::Graphics& g) override { Theme::panel (g, getLocalBounds().toFloat()); g.setColour (Col::dim); g.setFont (Theme::browser (12.5f)); g.drawText (ctx.lib->busy() ? T ("Sammlung wird gelesen …") : juce::String ((int) shown.size()) + (shown.size() == 1 ? " Eintrag" : T (" Einträge")), countArea, juce::Justification::centredLeft); }
    void resized() override
    {
        auto r = getLocalBounds().reduced (12, 10); auto t = r.removeFromTop (32); songTab.setBounds (t.removeFromLeft (t.getWidth() / 2 - 2)); t.removeFromLeft (4); partTab.setBounds (t); r.removeFromTop (6); search.setBounds (r.removeFromTop (28)); r.removeFromTop (6);
        const int cols = 3, w = (r.getWidth() - 2 * 4) / cols; int x = 0; juce::Rectangle<int> line; for (auto* c : chip) { if (x % cols == 0) { line = r.removeFromTop (25); r.removeFromTop (2); } c->setBounds (line.removeFromLeft (w)); line.removeFromLeft (4); ++x; } r.removeFromTop (3);
        auto q = r.removeFromTop (26); genre.setBounds (q.removeFromLeft (q.getWidth() / 2 - 2)); q.removeFromLeft (4); kind.setBounds (q); auto foot = r.removeFromBottom (32); r.removeFromBottom (4); auto c = r.removeFromBottom (18); countArea = c; list.setBounds (r.withTrimmedTop (5)); play.setBounds (foot.removeFromLeft (70)); foot.removeFromLeft (4); load.setBounds (foot.removeFromRight (74)); foot.removeFromRight (4); folders.setBounds (foot.removeFromRight (64)); volume.setBounds (foot.reduced (2, 4));
    }
    void stop() { proc.stopAudition(); play.setButtonText (T ("Hören")); }
private:
    void chips()
    {
        chip.clear(); auto add = [this] (const juce::String& t, bool on, juce::Colour c, std::function<void()> f) { auto* b = chip.add (new juce::TextButton (t)); styleKey (*b, c, false); b->setColour (juce::TextButton::buttonColourId, Col::panelHi); b->setColour (juce::TextButton::textColourOffId, c); b->setToggleState (on, juce::dontSendNotification); b->onClick = [f] { juce::MessageManager::callAsync (f); }; addAndMakeVisible (b); };
        juce::Component::SafePointer<Browser> me (this);
        if (! songs())
        {
            const auto& g = soundGroups(); for (int i = 0; i < (int) g.size(); ++i) add (T (g[(size_t) i].name), i == group, roleColour (g[(size_t) i].roles[0]), [me, i] { if (me != nullptr) me->pick (me->group == i ? -1 : i); });
            if (group >= 0 && g[(size_t) group].roles.size() > 3) { while (chip.size() % 3 != 0) add ("", false, Col::dim, [] {}); for (int i = 0; i < (int) g[(size_t) group].roles.size(); ++i) { const auto r = g[(size_t) group].roles[(size_t) i]; add (r == Role::drums ? juce::String ("Drum-Loops") : roleName (r), i == sub, roleColour (r), [me, i] { if (me != nullptr) { me->sub = me->sub == i ? -1 : i; me->chips(); me->filter(); } }); } }
            for (auto* b : chip) b->setVisible (b->getButtonText().isNotEmpty());
        }
        resized(); repaint();
    }
    void filter()
    {
        all = ctx.lib->items(); shown.clear(); juce::StringArray words; words.addTokens (search.getText().toLowerCase(), " ", ""); words.removeEmptyStrings(); const auto want = genre.getSelectedId() > 1 ? genre.getText() : juce::String(); const int k = kind.getSelectedId();
        if (all != nullptr) for (int i = 0; i < (int) all->size(); ++i)
        {
            const auto& q = (*all)[(size_t) i]; if (q.song != songs()) continue; if (want.isNotEmpty() && ! q.genres.contains (want)) continue; if ((k == 2 && (! q.loop || q.kind == Item::preset)) || (k == 3 && q.loop) || (k == 4 && q.kind != Item::preset) || (k == 5 && ! ctx.lib->isFavourite (q.id))) continue;
            if (! songs() && group >= 0) { const auto& r = soundGroups()[(size_t) group].roles; if (sub >= 0 ? q.role != r[(size_t) sub] : std::find (r.begin(), r.end(), q.role) == r.end()) continue; } bool ok = true; for (auto& w : words) ok = ok && q.haystack.contains (w); if (ok) shown.push_back (i);
        }
        list.updateContent(); list.deselectAllRows(); repaint();
    }
    int getNumRows() override { return (int) shown.size(); }
    void paintListBoxItem (int r, juce::Graphics& g, int w, int h, bool sel) override
    {
        if (r < 0 || r >= (int) shown.size() || all == nullptr) return; const auto& q = (*all)[(size_t) shown[(size_t) r]]; auto b = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (1, 1.5f); const bool on = proc.isAuditioning() && r == heard;
        if (sel) { g.setColour (Col::raised); g.fillRoundedRectangle (b, 4); } else if (r % 2) { g.setColour (juce::Colours::white.withAlpha (0.022f)); g.fillRoundedRectangle (b, 4); }
        const auto c = q.song && q.kind == Item::preset ? Col::accent : roleColour (q.role); const auto dot = juce::Rectangle<float> (16, 16).withCentre ({ 14, b.getCentreY() }); g.setColour (on ? juce::Colours::white : c); g.fillEllipse (q.kind == Item::cell ? dot.reduced (1.5f) : dot);
        g.setColour (Col::ink.withAlpha (0.75f)); if (q.kind == Item::preset) { for (int i = 0; i < 3; ++i) g.fillRect (dot.getX() + 4, dot.getY() + 4.0f + 3.3f * (float) i, 8.0f, 1.6f); } else if (q.loop) { static const float tall[] { 4, 8, 5.5f, 3 }; for (int i = 0; i < 4; ++i) g.fillRect (dot.getCentreX() - 4.3f + 2.4f * (float) i, dot.getCentreY() - tall[i] / 2, 1.4f, tall[i]); } else g.fillRect (dot.getCentreX() - 0.8f, dot.getY() + 4, 1.6f, 8.0f);
        g.setColour (Col::text); g.setFont (Theme::browser (14.5f, true)); g.drawFittedText (q.name, 29, 3, w - 54, 18, juce::Justification::centredLeft, 1, 0.8f); juce::String t; if (q.bpm > 0) t << juce::String (q.bpm, 0) << " BPM   "; if (q.key.known()) t << q.key.text() << "   "; if (q.kind == Item::preset && q.song) t << q.slots << " Elemente   "; else if (! q.song) t << roleName (q.role) << "   "; t << q.pack;
        g.setColour (Col::dim); g.setFont (Theme::browser (12.5f)); g.drawText (t, 29, 20, w - 54, 14, juce::Justification::centredLeft); const bool star = ctx.lib->isFavourite (q.id); juce::Path s; s.addStar ({ (float) w - 15, b.getCentreY() }, 5, 3.2f, 7); g.setColour (star ? Col::amber : Col::dim.withAlpha (0.35f)); if (star) g.fillPath (s); else g.strokePath (s, juce::PathStrokeType (1));
    }
    juce::String getTooltipForRow (int r) override { if (r < 0 || r >= (int) shown.size()) return {}; const auto& q = (*all)[(size_t) shown[(size_t) r]]; return q.file != juce::File() ? q.file.getFileName() : q.name; }
    void listBoxItemClicked (int r, const juce::MouseEvent& e) override { if (r >= (int) shown.size()) return; if (e.x > list.getVisibleRowWidth() - 28) { ctx.lib->toggleFavourite ((*all)[(size_t) shown[(size_t) r]].id); return; } if (e.mods.isPopupMenu()) { menu (r); return; } hear (r); }
    void listBoxItemDoubleClicked (int r, const juce::MouseEvent& e) override { if (e.x < list.getVisibleRowWidth() - 28) use (r, -1); } void returnKeyPressed (int r) override { use (r, -1); }
    juce::var getDragSourceDescription (const juce::SparseSet<int>& s) override { return s.isEmpty() || s[0] >= (int) shown.size() ? juce::var() : juce::var ("lib:" + juce::String (shown[(size_t) s[0]])); }
    void hear (int r) { if (r < 0 || r >= (int) shown.size()) return; const auto& q = (*all)[(size_t) shown[(size_t) r]]; heard = r; if (q.kind == Item::sample) proc.audition (q.file); else if (q.kind == Item::cell) { juce::SharedResourcePointer<ef::PresetLibrary> lib; if (q.cellIndex < (int) lib->all().size()) proc.audition (proc.cellSound (lib->all()[(size_t) q.cellIndex])); } else return; play.setButtonText ("Stopp"); list.repaint(); }
    void use (int r, int slot) { if (r < 0 || r >= (int) shown.size()) return; stop(); if (onUse) onUse ((*all)[(size_t) shown[(size_t) r]], slot); }
    void menu (int r)
    {
        const auto q = (*all)[(size_t) shown[(size_t) r]]; juce::PopupMenu m; m.addItem (1, "Laden"); m.addItem (2, ctx.lib->isFavourite (q.id) ? "Kein Favorit mehr" : "Als Favorit merken"); if (q.file != juce::File()) m.addItem (3, T ("Im Finder zeigen")); juce::Component::SafePointer<Browser> me (this);
        m.showMenuAsync (juce::PopupMenu::Options(), [me, q, r] (int k) { if (me == nullptr) return; if (k == 1) me->use (r, -1); else if (k == 2) me->ctx.lib->toggleFavourite (q.id); else if (k == 3) q.file.revealToUser(); });
    }
    void sources()
    {
        juce::PopupMenu m; m.addSectionHeader (T ("Woher die Samples kommen")); const auto l = ctx.lib->sources(); for (int i = 0; i < l.size(); ++i) m.addItem (100 + i, "Entfernen: " + juce::File (l[i]).getFileName()); if (Library::folder().getChildFile ("collection.txt").existsAsFile()) m.addItem (4, T ("Collection-Liste ist aktiv"), false, true); m.addSeparator(); m.addItem (1, T ("Ordner hinzufügen …")); m.addItem (2, T ("Liste mit Dateien hinzufügen …")); m.addItem (3, "Neu einlesen"); juce::Component::SafePointer<Browser> me (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&folders), [me, l] (int k)
        {
            if (me == nullptr || k == 0) return; if (k >= 100) { me->ctx.lib->removeSource (l[k - 100]); return; } if (k == 3) { me->ctx.lib->rescan(); return; }
            me->chooser = std::make_unique<juce::FileChooser> (k == 1 ? T ("Ordner mit Samples") : T ("Textdatei mit einem Pfad pro Zeile"), juce::File(), k == 1 ? "*" : "*.txt"); me->chooser->launchAsync (juce::FileBrowserComponent::openMode | (k == 1 ? juce::FileBrowserComponent::canSelectDirectories : juce::FileBrowserComponent::canSelectFiles), [me] (const juce::FileChooser& f) { if (me != nullptr && f.getResult() != juce::File()) me->ctx.lib->addSource (f.getResult()); });
        });
    }
    void changeListenerCallback (juce::ChangeBroadcaster*) override { const auto now = ctx.lib->items(); if (now != all) filter(); else { list.repaint(); repaint(); } }
    void timerCallback() override { if (proc.isAuditioning() != wasOn) { wasOn = proc.isAuditioning(); play.setButtonText (wasOn ? "Stopp" : T ("Hören")); list.repaint(); } }
    Ctx& ctx; Processor& proc; juce::TextButton songTab { "Songstarter" }, partTab { "Instrumente" }, play { T ("Hören") }, load { "Laden" }, folders { "Quellen" }; juce::TextEditor search; juce::ComboBox genre, kind; juce::OwnedArray<juce::TextButton> chip; juce::ListBox list; juce::Slider volume; juce::Rectangle<int> countArea; int group = -1, sub = -1, heard = -1; bool wasOn = false; std::unique_ptr<juce::FileChooser> chooser;
};
} // namespace st
