#include "LibraryPage.h"
#include "DspCommon.h"

using namespace ef;

namespace
{
const juce::Colour kPaper (0xffe9f3ef), kGold (0xffd8a83a);
const juce::String kStar = juce::String::fromUTF8 ("\xe2\x98\x85"), kStarOpen = juce::String::fromUTF8 ("\xe2\x98\x86"), kDot = juce::String::fromUTF8 ("  \xc2\xb7  ");

void drawKeycap (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour base, bool down, int seed)
{
    const float press = down ? 2.0f : 0.0f;
    g.setColour (Colours::ink); g.fillRoundedRectangle (r, 5);
    auto cap = r.reduced (1.5f).withTrimmedBottom (3.0f - press).translated (0, press);
    g.setColour (base.darker (0.3f)); g.fillRoundedRectangle (cap, 4);
    auto face = cap.reduced (2.5f, 1.5f).withTrimmedBottom (3);
    juce::ColourGradient fg (base.brighter (0.12f), face.getX(), face.getY(), base.darker (0.06f), face.getX(), face.getBottom(), false);
    g.setGradientFill (fg); g.fillRoundedRectangle (face, 3);
    Theme::grime (g, face, 0.4f, seed);
}
}

juce::Colour LibraryPage::categoryColour (const juce::String& c)
{
    static const juce::uint32 cols[] = { 0xffd2668c, 0xffd8784f, 0xffd88a48, 0xffd4b04e, 0xffb9b257, 0xffa3b35c, 0xffc45a5a, 0xff52aeb0, 0xff4a8fa8, 0xffc873a8,
                                         0xff6fae7a, 0xffc9a36a, 0xff8fc0c4, 0xff8b88c4, 0xffa184bd, 0xffcf9a4a, 0xff5fa58f, 0xff6290c2, 0xffb5665f, 0xff7d8fb0 };
    const int i = PresetLibrary::categories().indexOf (c);
    return juce::Colour (i >= 0 ? cols[i] : 0xff958f80);
}

// ===================================================================================== category keys
class LibraryPage::CategoryKeys : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit CategoryKeys (LibraryPage& p) : page (p) {}
    int count() const { return PresetLibrary::categories().size() + 1; }
    juce::Rectangle<float> bounds (int i) const
    {
        // the first key ("Alle") spans both columns
        const int rows = 1 + (count() - 1 + 1) / 2;
        const float gap = 5.0f, h = (getHeight() - (rows - 1) * gap) / (float) rows, w = (getWidth() - gap) / 2.0f;
        if (i == 0) return { 0, 0, (float) getWidth(), h };
        return { ((i - 1) % 2) * (w + gap), (1 + (i - 1) / 2) * (h + gap), w, h };
    }
    int at (juce::Point<float> p) const { for (int i = 0; i < count(); ++i) if (bounds (i).contains (p)) return i; return -1; }
    void paint (juce::Graphics& g) override
    {
        for (int i = 0; i < count(); ++i)
        {
            const juce::String name = i == 0 ? T ("Alle Sounds") : PresetLibrary::categories()[i - 1];
            const bool sel = i == 0 ? page.filter.category.isEmpty() : page.filter.category == name;
            const auto it = page.catCounts.find (name);
            const int n = i == 0 ? page.total : (it != page.catCounts.end() ? it->second : 0);
            const auto cc = i == 0 ? Colours::cream.darker (0.25f) : categoryColour (name);
            const auto r = bounds (i);
            drawKeycap (g, r, sel ? cc : juce::Colour (0xffd3c9b1).interpolatedWith (cc, hover == i ? 0.3f : 0.12f), sel, i * 7);
            auto face = r.reduced (4, 3).withTrimmedBottom (4).translated (0, sel ? 2.0f : 0.0f);
            g.setColour (sel ? Colours::ink.withAlpha (0.6f) : cc); g.fillRoundedRectangle (face.withWidth (4).reduced (0, 4).translated (4, 0), 2);
            g.setColour (n > 0 || i == 0 ? Colours::text : Colours::dim);
            g.setFont (Theme::browser (15.0f, true));
            g.drawFittedText (name, face.withTrimmedLeft (13).withTrimmedRight (26).toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
            g.setColour (Colours::text.withAlpha (0.6f)); g.setFont (Theme::mono (12.0f));
            g.drawText (juce::String (n), face.withTrimmedRight (5).toNearestInt(), juce::Justification::centredRight);
        }
    }
    void mouseMove (const juce::MouseEvent& e) override { const int h = at (e.position); if (h != hover) { hover = h; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const int i = at (e.position); if (i < 0) return;
        auto f = page.filter; const auto name = i == 0 ? juce::String() : PresetLibrary::categories()[i - 1];
        f.category = f.category == name ? juce::String() : name;
        page.setFilter (f);
    }
    LibraryPage& page; int hover = -1;
};

// ===================================================================================== genre tapes
// little cassette labels, two rows
class LibraryPage::GenreTapes : public juce::Component
{
public:
    explicit GenreTapes (LibraryPage& p) : page (p) {}
    int count() const { return PresetLibrary::genres().size() + 1; }
    juce::Rectangle<float> bounds (int i) const
    {
        const float gap = 5.0f, all = 92.0f, h = (getHeight() - gap) / 2.0f;
        if (i == 0) return { 0, 0, all, (float) getHeight() };
        const int perRow = (count()) / 2; const int k = i - 1;
        const float w = (getWidth() - all - perRow * gap) / (float) perRow;
        return { all + gap + (k % perRow) * (w + gap), (k / perRow) * (h + gap), w, h };
    }
    int at (juce::Point<float> p) const { for (int i = 0; i < count(); ++i) if (bounds (i).contains (p)) return i; return -1; }
    void paint (juce::Graphics& g) override
    {
        for (int i = 0; i < count(); ++i)
        {
            const juce::String name = i == 0 ? T ("Alle Genres") : PresetLibrary::genres()[i - 1];
            const bool sel = i == 0 ? page.filter.genre.isEmpty() : page.filter.genre == name;
            const auto it = page.genreCounts.find (name);
            const int n = i == 0 ? 1 : (it != page.genreCounts.end() ? it->second : 0);
            auto r = bounds (i).reduced (0.5f);
            const auto accent = i == 0 ? Colours::amber : juce::Colour::fromHSV ((float) (i - 1) / 20.0f * 0.92f + 0.93f, 0.42f, 0.78f, 1.0f);
            // cassette shell with label and two hubs
            g.setColour (Colours::ink); g.fillRoundedRectangle (r, 4);
            g.setColour (sel ? accent : (hover == i ? Colours::shadow.brighter (0.28f) : Colours::shadow.brighter (0.12f))); g.fillRoundedRectangle (r.reduced (1.4f), 3);
            auto label = r.reduced (4.0f, 4.0f);
            if (! sel) { g.setColour (accent.withAlpha (0.85f)); g.fillRect (label.withHeight (2.5f)); }
            else       { g.setColour (juce::Colours::white.withAlpha (0.35f)); g.fillRect (label.withHeight (1.5f)); }
            if (i == 0)
            {
                // the "all" tape is taller: reels in the lower half
                auto win = label.withTrimmedTop (label.getHeight() * 0.52f).reduced (8, 2);
                g.setColour (Colours::ink.withAlpha (0.75f)); g.fillRoundedRectangle (win, win.getHeight() * 0.5f);
                for (float x : { win.getX() + win.getHeight() * 0.5f, win.getRight() - win.getHeight() * 0.5f })
                {
                    const float rad = win.getHeight() * 0.34f;
                    g.setColour (Colours::cream); g.fillEllipse (juce::Rectangle<float> (rad * 2, rad * 2).withCentre ({ x, win.getCentreY() }));
                    g.setColour (Colours::ink);
                    for (int s = 0; s < 3; ++s)
                    {
                        const float a = page.specimenAngle() + s * juce::MathConstants<float>::twoPi / 3;
                        g.drawLine (x, win.getCentreY(), x + std::cos (a) * rad, win.getCentreY() + std::sin (a) * rad, 1.6f);
                    }
                }
                label = label.withHeight (label.getHeight() * 0.52f);
            }
            g.setColour (sel ? Colours::ink : (n > 0 ? Colours::cream : Colours::cream.withAlpha (0.4f)));
            g.setFont (Theme::browser (14.5f, true));
            g.drawFittedText (name, label.withTrimmedTop (2).toNearestInt(), juce::Justification::centred, 1, 0.7f);
        }
    }
    void mouseMove (const juce::MouseEvent& e) override { const int h = at (e.position); if (h != hover) { hover = h; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const int i = at (e.position); if (i < 0) return;
        auto f = page.filter; const auto name = i == 0 ? juce::String() : PresetLibrary::genres()[i - 1];
        f.genre = f.genre == name ? juce::String() : name;
        page.setFilter (f);
    }
    LibraryPage& page; int hover = -1;
};

// ===================================================================================== specimen monitor
// The chosen sound as a living cell: bright sounds grow spikes, dark ones stay round, long ones are larger.
// It breathes slowly, reacts to the output level and morphs when another sound is chosen.
class LibraryPage::Specimen : public juce::Component, private juce::Timer
{
public:
    explicit Specimen (LibraryPage& p) : page (p) { setInterceptsMouseClicks (false, false); }
    void show (const PresetInfo* p, const juce::String& fallback)
    {
        if (p != nullptr)
        {
            name = p->name; category = p->category; genres = p->genres.joinIntoString (kDot); bank = p->bank;
            tags = p->tags.joinIntoString (kDot);
            colour = categoryColour (p->category);
            const float br = p->brightness > 0 ? std::log2 (p->brightness / 150.0f) / 6.0f : 0.4f;
            tSpike = juce::jlimit (0.0f, 1.0f, br);
            tSize = juce::jlimit (0.55f, 1.0f, 0.55f + 0.16f * std::log2 (1.0f + p->length * 2.0f));
            const auto h = (juce::uint32) p->id.hashCode();
            tLobes = 5.0f + (float) (h % 5u); seed = (float) (h % 1000u) * 0.01f;
        }
        else { name = fallback; category = {}; genres = {}; tags = {}; bank = {}; colour = Colours::phosphor; tSpike = 0.2f; tSize = 0.7f; }
        flash = 1.0f;
        repaint();
    }
    void run (bool on) { if (on) startTimerHz (24); else stopTimer(); }
    float angle = 0;
    void paint (juce::Graphics& g) override
    {
        auto glass = Theme::crt (g, getLocalBounds().toFloat());
        {
            juce::Graphics::ScopedSaveState ss (g);
            juce::Path clip; clip.addRoundedRectangle (glass, 8); g.reduceClipRegion (clip);
            // counting grid of a microscope slide
            const juce::Point<float> c (glass.getCentreX(), glass.getY() + glass.getHeight() * 0.40f);
            const float R = std::min (glass.getWidth(), glass.getHeight() * 0.8f) * 0.36f;
            g.setColour (Colours::phosphor.withAlpha (0.14f));
            for (float k : { 1.25f, 0.8f, 0.4f }) g.drawEllipse (juce::Rectangle<float> (R * 2 * k, R * 2 * k).withCentre (c), 1.0f);
            g.drawLine (c.x - R * 1.4f, c.y, c.x + R * 1.4f, c.y, 1.0f); g.drawLine (c.x, c.y - R * 1.4f, c.x, c.y + R * 1.4f, 1.0f);

            juce::ColourGradient halo (shownColour.withAlpha (0.28f + 0.35f * level), c.x, c.y, shownColour.withAlpha (0.0f), c.x + R * 1.7f, c.y, true);
            g.setGradientFill (halo); g.fillEllipse (juce::Rectangle<float> (R * 3.4f, R * 3.4f).withCentre (c));

            auto membrane = [&] (float scale, float phase, float wob)
            {
                juce::Path p; const int N = 180;
                for (int i = 0; i <= N; ++i)
                {
                    const float a = kTwoPi * i / N;
                    const float soft = 0.05f * std::sin (a * 3 + t * 0.9f + seed) + 0.035f * std::sin (a * 2 - t * 0.6f + phase);
                    const float sp = std::pow (0.5f + 0.5f * std::sin (a * std::round (lobes) * 2 + angle + phase), 3.0f) * spike * 0.30f;
                    const float au = level * 0.16f * std::sin (a * 9 - t * 9.0f);
                    const float r = R * scale * size * (0.86f + soft * wob + sp + au);
                    const auto q = c + juce::Point<float> (std::cos (a) * r, std::sin (a) * r);
                    if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
                }
                p.closeSubPath(); return p;
            };
            auto outer = membrane (1.0f, 0, 1.0f);
            juce::ColourGradient body (shownColour.withAlpha (0.42f), c.x - R * 0.3f, c.y - R * 0.4f, shownColour.darker (0.8f).withAlpha (0.35f), c.x + R, c.y + R, true);
            g.setGradientFill (body); g.fillPath (outer);
            Theme::glowPath (g, outer, shownColour, 1.8f + flash * 1.6f);
            g.setColour (shownColour.brighter (0.4f).withAlpha (0.35f)); g.strokePath (membrane (0.82f, 1.7f, 1.6f), juce::PathStrokeType (1.0f));
            // organelles drift around the nucleus
            for (int i = 0; i < 9; ++i)
            {
                const float a = seed * 3 + i * 2.4f + t * (0.12f + 0.03f * (i % 3)), d = R * size * (0.36f + 0.05f * (i % 5));
                const float s = 3.0f + (i % 4) * 1.6f + level * 5.0f;
                g.setColour (shownColour.brighter (0.6f).withAlpha (0.45f));
                g.fillEllipse (juce::Rectangle<float> (s, s).withCentre (c + juce::Point<float> (std::cos (a) * d, std::sin (a) * d * 0.9f)));
            }
            const float nr = R * size * (0.24f + 0.10f * level);
            const auto nc = c + juce::Point<float> (std::sin (t * 0.5f + seed) * 5.0f, std::cos (t * 0.43f) * 4.0f);
            juce::ColourGradient nu (kPaper.withAlpha (0.85f), nc.x - nr * 0.3f, nc.y - nr * 0.3f, shownColour.withAlpha (0.55f), nc.x + nr, nc.y + nr, true);
            g.setGradientFill (nu); g.fillEllipse (juce::Rectangle<float> (nr * 2, nr * 2).withCentre (nc));
            if (flash > 0.02f)   // scan ring while a new sound settles in
            {
                g.setColour (shownColour.brighter (0.5f).withAlpha (flash * 0.6f));
                const float rr = R * (0.4f + (1.0f - flash) * 1.4f); g.drawEllipse (juce::Rectangle<float> (rr * 2, rr * 2).withCentre (c), 2.0f);
            }
        }
        auto t2 = glass.reduced (14, 10).withTop (glass.getY() + glass.getHeight() * 0.74f);
        g.setColour (shownColour.brighter (0.2f)); g.setFont (Theme::browser (13.0f, true));
        g.drawText (Theme::upper (category) + (bank.isNotEmpty() ? "  /  " + Theme::upper (bank) : juce::String()), t2.removeFromTop (17), juce::Justification::centredLeft);
        g.setColour (kPaper); g.setFont (Theme::browser (25.0f, true));
        g.drawFittedText (name, t2.removeFromTop (29).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
        g.setColour (Colours::phosphor); g.setFont (Theme::browser (14.0f));
        g.drawFittedText (genres, t2.removeFromTop (18).toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
        g.setColour (Colours::phosphor.withAlpha (0.65f));
        g.drawFittedText (tags, t2.removeFromTop (18).toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
        Theme::crtOverlay (g, glass);
    }
private:
    void timerCallback() override
    {
        const float dt = 1.0f / 24.0f, k = 0.16f;
        const float l = juce::jlimit (0.0f, 1.0f, page.proc.outputLevel.load() * 1.6f);
        level += (l - level) * (l > level ? 0.6f : 0.14f);
        t += dt; angle += dt * (0.18f + level * 2.2f);
        size += (tSize - size) * k; spike += (tSpike - spike) * k; lobes += (tLobes - lobes) * k;
        shownColour = shownColour.interpolatedWith (colour, 0.2f);
        flash *= 0.88f;
        repaint();
        if (level > 0.02f || ++idle % 4 == 0) page.tapes->repaint (page.tapes->bounds (0).toNearestInt());
    }
    LibraryPage& page;
    juce::String name, category, genres, tags, bank;
    juce::Colour colour = Colours::phosphor, shownColour = Colours::phosphor;
    float t = 0, level = 0, flash = 0, seed = 0, size = 0.7f, tSize = 0.7f, spike = 0.2f, tSpike = 0.2f, lobes = 6, tLobes = 6;
    int idle = 0;
};
float LibraryPage::specimenAngle() const { return specimen != nullptr ? specimen->angle * 2.0f : 0.0f; }

// ===================================================================================== save panel
class LibraryPage::SavePanel : public juce::Component
{
public:
    explicit SavePanel (LibraryPage& p) : page (p)
    {
        name.setFont (Theme::browser (20.0f)); name.setIndents (12, 0); name.setJustification (juce::Justification::centredLeft);
        name.setColour (juce::TextEditor::backgroundColourId, Colours::slot); name.setColour (juce::TextEditor::textColourId, Colours::phosphor);
        name.setColour (juce::TextEditor::outlineColourId, Colours::ink); name.setColour (juce::TextEditor::focusedOutlineColourId, Colours::import);
        name.setColour (juce::CaretComponent::caretColourId, Colours::phosphor);
        name.setTextToShowWhenEmpty (T ("Name des Sounds"), Colours::phosphor.withAlpha (0.45f));
        name.onReturnKey = [this] { commit(); }; name.onEscapeKey = [this] { setVisible (false); };
        category.addItemList (PresetLibrary::categories(), 1);
        for (auto& g : PresetLibrary::genres())
        {
            auto* b = genreKeys.add (new juce::TextButton (g)); b->setClickingTogglesState (true);
            b->setColour (juce::TextButton::buttonOnColourId, Colours::amber); addAndMakeVisible (b);
        }
        ok.setColour (juce::TextButton::buttonColourId, Colours::import);
        ok.onClick = [this] { commit(); }; cancel.onClick = [this] { setVisible (false); };
        for (auto* c : std::initializer_list<juce::Component*> { &name, &category, &ok, &cancel }) addAndMakeVisible (c);
    }
    void open (const PresetInfo* from, const juce::String& current)
    {
        name.setText (current, false);
        category.setSelectedId (from != nullptr ? PresetLibrary::categories().indexOf (from->category) + 1 : 0, juce::dontSendNotification);
        category.setTextWhenNothingSelected (T ("Kategorie wählen"));
        for (auto* b : genreKeys) b->setToggleState (from != nullptr && from->genres.contains (b->getButtonText()), juce::dontSendNotification);
        message.clear(); setVisible (true); toFront (true); name.grabKeyboardFocus(); name.selectAll();
    }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff0c1024).withAlpha (0.55f));
        const auto b = box().toFloat();
        Theme::metalPanel (g, b, Colours::panel);
        Theme::labelPlate (g, { b.getX() + 16, b.getY() + 7, b.getWidth() - 40, 19 }, T ("Eigenen Sound speichern"), Colours::import);
        g.setColour (Colours::text); g.setFont (Theme::browser (14.0f, true));
        g.drawText (T ("Genres (mehrere möglich)"), box().getX() + 22, box().getY() + 126, 300, 18, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xffa8372e)); g.drawText (message, box().getX() + 22, box().getBottom() - 50, 330, 30, juce::Justification::centredLeft);
    }
    juce::Rectangle<int> box() const { return getLocalBounds().withSizeKeepingCentre (640, 400); }
    void resized() override
    {
        auto r = box().reduced (22, 14).withTrimmedTop (26);
        name.setBounds (r.removeFromTop (38)); r.removeFromTop (8);
        category.setBounds (r.removeFromTop (32).withWidth (280)); r.removeFromTop (32);
        const int cols = 4, h = 32;
        for (int i = 0; i < genreKeys.size(); ++i)
            genreKeys[i]->setBounds (r.getX() + (i % cols) * (r.getWidth() / cols), r.getY() + (i / cols) * (h + 4), r.getWidth() / cols - 6, h);
        auto bottom = box().reduced (22, 14).removeFromBottom (38);
        ok.setBounds (bottom.removeFromRight (130)); bottom.removeFromRight (8); cancel.setBounds (bottom.removeFromRight (120));
    }
    void mouseDown (const juce::MouseEvent& e) override { if (! box().contains (e.getPosition())) setVisible (false); }
    void commit()
    {
        const auto n = juce::File::createLegalFileName (name.getText().trim());
        if (n.isEmpty()) { message = T ("Bitte einen Namen eingeben."); repaint(); return; }
        if (category.getSelectedId() == 0) { message = T ("Bitte eine Kategorie wählen."); repaint(); return; }
        const auto file = PresetLibrary::presetFolder().getChildFile (n + ".efpreset");
        if (file.existsAsFile() && confirmed != n) { confirmed = n; message = T ("Gibt es schon. Noch einmal klicken zum Überschreiben."); repaint(); return; }
        juce::StringArray g; for (auto* b : genreKeys) if (b->getToggleState()) g.add (b->getButtonText());
        confirmed.clear(); setVisible (false);
        page.savePreset (n, PresetLibrary::categories()[category.getSelectedId() - 1], g);
    }
    LibraryPage& page;
    juce::TextEditor name; juce::ComboBox category; juce::OwnedArray<juce::TextButton> genreKeys;
    juce::TextButton ok { T ("Speichern") }, cancel { T ("Abbrechen") };
    juce::String message, confirmed;
};

// ===================================================================================== page
LibraryPage::LibraryPage (EchoformProcessor& p) : proc (p)
{
    search.setTextToShowWhenEmpty (T ("Sounds suchen: Name, Stil, Charakter …"), Colours::phosphor.withAlpha (0.45f));
    search.setColour (juce::TextEditor::backgroundColourId, Colours::slot);
    search.setColour (juce::TextEditor::outlineColourId, Colours::ink);
    search.setColour (juce::TextEditor::focusedOutlineColourId, Colours::import);
    search.setColour (juce::TextEditor::textColourId, Colours::phosphor);
    search.setColour (juce::CaretComponent::caretColourId, Colours::phosphor);
    search.setJustification (juce::Justification::centredLeft); search.setIndents (12, 0); search.setFont (Theme::browser (18.0f));
    search.onTextChange = [this] { auto f = filter; f.text = search.getText(); setFilter (f); };
    search.onReturnKey = [this] { list.grabKeyboardFocus(); if (! shown.empty() && list.getSelectedRow() < 0) list.selectRow (0); };

    favOnly.setButtonText (kStar + T (" Favoriten")); favOnly.setClickingTogglesState (true);
    favOnly.setColour (juce::TextButton::buttonOnColourId, kGold);
    favOnly.onClick = [this] { auto f = filter; f.favourites = favOnly.getToggleState(); setFilter (f); };
    bankBox.setTooltip (T ("Bank: mitgelieferte CELL-Sounds, eigene Sounds und Unterordner deines Preset-Ordners"));
    bankBox.onChange = [this] { auto f = filter; f.bank = bankBox.getSelectedId() <= 1 ? juce::String() : bankBox.getText(); if (f.bank != filter.bank) setFilter (f); };
    sortBox.addItemList ({ T ("Kategorie"), T ("Name"), T ("Dunkel → Hell"), T ("Kurz → Lang") }, 1);
    sortBox.setSelectedId (1, juce::dontSendNotification);
    sortBox.onChange = [this] { auto f = filter; f.sort = sortBox.getSelectedId(); setFilter (f); };
    randomButton.setButtonText (T ("Überrasch mich"));
    randomButton.setTooltip (T ("Lädt einen zufälligen Sound aus der aktuellen Auswahl"));
    randomButton.onClick = [this] { if (! shown.empty()) { const int r = juce::Random::getSystemRandom().nextInt ((int) shown.size()); list.selectRow (r); list.scrollToEnsureRowIsOnscreen (r); } };
    autoPlay.setButtonText (T ("Auto-Vorhören")); autoPlay.setClickingTogglesState (true);
    autoPlay.setToggleState (true, juce::dontSendNotification); autoPlay.setColour (juce::TextButton::buttonOnColourId, Colours::import);
    autoPlay.setTooltip (T ("Spielt jeden Sound beim Auswählen kurz an"));
    playButton.setButtonText (T ("Anspielen")); playButton.onClick = [this] { audition(); };
    starButton.setButtonText (kStarOpen + T (" Merken")); starButton.setColour (juce::TextButton::buttonOnColourId, kGold);
    starButton.onClick = [this] { if (auto id = proc.currentPresetId(); lib->find (id) != nullptr) toggleFavourite (id); };
    similarButton.setButtonText (T ("Ähnliche Sounds")); similarButton.onClick = [this] { showSimilar(); };
    similarButton.setColour (juce::TextButton::buttonOnColourId, Colours::fx);
    saveButton.setButtonText (T ("Als eigenen Sound speichern …")); saveButton.onClick = [this] { openSavePanel(); };

    list.setModel (this); list.setRowHeight (40);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    list.setColour (juce::ListBox::outlineColourId, juce::Colours::transparentBlack);

    keys = std::make_unique<CategoryKeys> (*this);
    tapes = std::make_unique<GenreTapes> (*this);
    specimen = std::make_unique<Specimen> (*this);
    savePanel = std::make_unique<SavePanel> (*this);
    for (auto* c : std::initializer_list<juce::Component*> { &search, &bankBox, &sortBox, &favOnly, &autoPlay, &randomButton, keys.get(), tapes.get(), &list, specimen.get(),
                                                               &playButton, &starButton, &similarButton, &saveButton })
        addAndMakeVisible (c);
    addChildComponent (*savePanel);
    timerCallback();
    syncToProcessor();
    startTimerHz (20);
}

LibraryPage::~LibraryPage() { stopAudition(); }

void LibraryPage::visibilityChanged()
{
    specimen->run (isVisible());
    if (isVisible()) { lib->rescanUserFolder(); timerCallback(); }
}

void LibraryPage::timerCallback()
{
    if (heldNote >= 0 && juce::Time::getMillisecondCounter() >= releaseAt) stopAudition();
    if (lib->version() == libVersion) return;
    libVersion = lib->version();
    const auto banks = lib->banks();
    bankBox.clear (juce::dontSendNotification);
    bankBox.addItem (T ("Alle Bänke"), 1);
    for (int i = 0; i < banks.size(); ++i) bankBox.addItem (banks[i], i + 2);
    if (! banks.contains (filter.bank)) filter.bank = {};
    bankBox.setSelectedId (filter.bank.isEmpty() ? 1 : banks.indexOf (filter.bank) + 2, juce::dontSendNotification);
    refilter();
    syncToProcessor();
}

void LibraryPage::setFilter (const Filter& f)
{
    filter = f; similarTo.clear();
    if (search.getText() != f.text) search.setText (f.text, false);
    favOnly.setToggleState (f.favourites, juce::dontSendNotification);
    sortBox.setSelectedId (f.sort, juce::dontSendNotification);
    refilter();
}

void LibraryPage::refilter()
{
    juce::StringArray words; words.addTokens (filter.text.trim().toLowerCase(), " ", "\""); words.removeEmptyStrings();
    shown.clear(); catCounts.clear(); genreCounts.clear(); total = 0;
    std::vector<const PresetInfo*> hits;
    if (! similarTo.isEmpty())
        for (auto& id : similarTo) if (auto* p = lib->find (id)) hits.push_back (p);
    for (auto& p : lib->all())
    {
        if (filter.bank.isNotEmpty() && p.bank != filter.bank) continue;
        if (filter.favourites && ! lib->isFavourite (p.id)) continue;
        bool ok = true;
        for (auto& w : words) if (! p.haystack.contains (w)) { ok = false; break; }
        if (! ok) continue;
        const bool inCat = filter.category.isEmpty() || p.category == filter.category;
        const bool inGenre = filter.genre.isEmpty() || p.genres.contains (filter.genre);
        // each key shows what choosing it would give
        if (inGenre) { ++total; ++catCounts[p.category]; }
        if (inCat) for (auto& g : p.genres) ++genreCounts[g];
        if (inCat && inGenre && similarTo.isEmpty()) hits.push_back (&p);
    }
    if (similarTo.isEmpty())
    {
        const auto& cats = PresetLibrary::categories();
        auto rank = [&cats] (const PresetInfo* p) { const int i = cats.indexOf (p->category); return i < 0 ? 999 : i; };
        std::map<const PresetInfo*, int> ranks; if (filter.sort == 1) for (auto* p : hits) ranks[p] = rank (p);
        std::stable_sort (hits.begin(), hits.end(), [&] (auto* a, auto* b)
        {
            if (filter.sort == 1 && ranks[a] != ranks[b]) return ranks[a] < ranks[b];
            if (filter.sort == 3 && a->brightness != b->brightness) return a->brightness < b->brightness;
            if (filter.sort == 4 && a->length != b->length) return a->length < b->length;
            return a->name.compareNatural (b->name) < 0;
        });
    }
    for (auto* p : hits) shown.push_back (p->id);
    similarButton.setToggleState (! similarTo.isEmpty(), juce::dontSendNotification);
    internalSelect = true;
    list.updateContent(); list.deselectAllRows();
    const auto cur = proc.currentPresetId();
    if (cur.isNotEmpty())
        for (int r = 0; r < (int) shown.size(); ++r) if (shown[(size_t) r] == cur) { list.selectRow (r); break; }
    internalSelect = false;
    list.repaint(); keys->repaint(); tapes->repaint(); repaint (listArea);
}

void LibraryPage::syncToProcessor()
{
    const auto id = proc.currentPresetId();
    const auto* p = lib->find (id);
    const auto nm = proc.currentPresetName();
    specimen->show (p, nm.isNotEmpty() ? nm : T ("Freier Klang"));
    const bool fav = p != nullptr && lib->isFavourite (id);
    starButton.setEnabled (p != nullptr); similarButton.setEnabled (p != nullptr && p->isFactory());
    starButton.setButtonText ((fav ? kStar : kStarOpen) + (fav ? T (" Favorit") : T (" Merken")));
    starButton.setToggleState (fav, juce::dontSendNotification);
    for (int r = 0; r < (int) shown.size(); ++r)
        if (shown[(size_t) r] == id && list.getSelectedRow() != r) { internalSelect = true; list.selectRow (r); internalSelect = false; }
}

void LibraryPage::load (const juce::String& id, bool play)
{
    auto* p = lib->find (id); if (p == nullptr) return;
    const PresetInfo copy (*p);
    stopAudition();
    if (! proc.loadLibraryPreset (copy))
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "CELL", T ("Der Sound konnte nicht geladen werden: ") + copy.name);
        return;
    }
    if (play) audition();
}

void LibraryPage::choose (const juce::String& id, bool play) { load (id, play); }

void LibraryPage::audition()
{
    stopAudition();
    int note = 60; float hold = 0.6f;
    if (auto* p = lib->find (proc.currentPresetId())) { note = p->note; hold = p->hold; }
    proc.keyboardState.noteOn (1, note, 0.8f);
    heldNote = note; releaseAt = juce::Time::getMillisecondCounter() + (juce::uint32) (hold * 1000.0f);
}

void LibraryPage::stopAudition()
{
    if (heldNote >= 0) proc.keyboardState.noteOff (1, heldNote, 0.0f);
    heldNote = -1;
}

void LibraryPage::step (int d)
{
    if (shown.empty()) return;
    const int n = (int) shown.size(), cur = list.getSelectedRow();
    const int r = cur < 0 ? (d > 0 ? 0 : n - 1) : (cur + d + n) % n;
    list.selectRow (r); list.scrollToEnsureRowIsOnscreen (r);
}

void LibraryPage::toggleFavourite (const juce::String& id)
{
    lib->setFavourite (id, ! lib->isFavourite (id));
    timerCallback();
}

void LibraryPage::showSimilar()
{
    if (! similarTo.isEmpty()) { similarTo.clear(); refilter(); return; }
    auto* p = lib->find (proc.currentPresetId()); if (p == nullptr) return;
    // distance of two patches: every knob on its 0..1 scale, plus measured brightness and length
    auto vec = [] (const PresetInfo& i)
    {
        std::map<juce::String, float> m; for (auto& [k, v] : i.values) m[k] = v;
        std::vector<float> out;
        for (auto& d : paramDefs())
        {
            const juce::String id (d.id);
            if (! EchoformProcessor::isPatchParam (d) || id == "synthLevel") continue;
            const auto it = m.find (id); const float v = it != m.end() ? it->second : d.def;
            const float n = rangeFor (d).convertTo0to1 (juce::jlimit (d.min, d.max, v));
            out.push_back (d.type == PType::Choice || d.type == PType::Bool ? n * 0.5f : n);
        }
        out.push_back (2.0f * std::log2 (1.0f + i.brightness / 100.0f) / 7.0f);
        out.push_back (1.5f * std::log2 (1.0f + i.length * 4.0f) / 5.0f);
        return out;
    };
    const auto me = vec (*p);
    std::vector<std::pair<float, juce::String>> d;
    for (auto& q : lib->all())
    {
        if (! q.isFactory()) continue;
        const auto v = vec (q); float s = 0; for (size_t i = 0; i < v.size(); ++i) s += (v[i] - me[i]) * (v[i] - me[i]);
        d.push_back ({ s, q.id });
    }
    std::sort (d.begin(), d.end());
    for (size_t i = 0; i < std::min<size_t> (d.size(), 40); ++i) similarTo.add (d[i].second);
    refilter();
    list.scrollToEnsureRowIsOnscreen (0);
}

void LibraryPage::openSavePanel() { savePanel->open (lib->find (proc.currentPresetId()), proc.currentPresetName()); }

void LibraryPage::savePreset (const juce::String& name, const juce::String& category, const juce::StringArray& genres)
{
    PresetInfo m; m.name = name; m.category = category; m.genres = genres;
    if (auto* p = lib->find (proc.currentPresetId())) { m.note = p->note; m.hold = p->hold; m.tags = p->tags; m.brightness = p->brightness; m.length = p->length; }
    const auto f = PresetLibrary::presetFolder().getChildFile (name + ".efpreset");
    if (! proc.saveUserPreset (f, &m))
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "CELL", T ("Speichern fehlgeschlagen: ") + f.getFullPathName());
        return;
    }
    lib->rescanUserFolder();
    proc.setCurrentPreset ("file/" + f.getFileName(), name);
    Filter fl; fl.bank = PresetLibrary::ownBank();
    timerCallback(); setFilter (fl); timerCallback();
    bankBox.setSelectedId (lib->banks().indexOf (fl.bank) + 2, juce::dontSendNotification);
}

void LibraryPage::rowMenu (int row)
{
    auto* p = lib->find (shown[(size_t) row]); if (p == nullptr) return;
    const auto id = p->id; const auto file = p->file; const auto name = p->name;
    juce::PopupMenu m;
    m.addItem (1, lib->isFavourite (id) ? T ("Aus Favoriten entfernen") : T ("Zu Favoriten hinzufügen"));
    if (file != juce::File()) { m.addSeparator(); m.addItem (2, T ("Im Ordner zeigen")); m.addItem (3, T ("In den Papierkorb legen")); }
    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe = juce::Component::SafePointer<LibraryPage> (this), id, file, name] (int r)
    {
        if (safe == nullptr) return;
        if (r == 1) safe->toggleFavourite (id);
        else if (r == 2) file.revealToUser();
        else if (r == 3)
        {
            if (! file.moveToTrash()) juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "CELL", T ("Konnte nicht in den Papierkorb gelegt werden: ") + name);
            safe->lib->rescanUserFolder(); safe->timerCallback();
        }
    });
}

// ---------------- list
void LibraryPage::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (! juce::isPositiveAndBelow (row, (int) shown.size())) return;
    auto* p = lib->find (shown[(size_t) row]); if (p == nullptr) return;
    const auto cc = categoryColour (p->category);
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (4, 2);
    if (selected)
    {
        g.setColour (cc.withAlpha (0.30f)); g.fillRoundedRectangle (r, 4);
        g.setColour (cc.darker (0.2f)); g.fillRoundedRectangle (r.withWidth (5), 2);
    }
    g.setColour (Colours::ink.withAlpha (0.08f)); g.fillRect (r.getX() + 8, r.getBottom() + 1.5f, r.getWidth() - 16, 1.0f);
    auto tag = juce::Rectangle<float> (r.getX() + 12, r.getCentreY() - 9, 18, 18);
    g.setColour (Colours::ink.withAlpha (0.7f)); g.fillEllipse (tag.expanded (1));
    g.setColour (cc); g.fillEllipse (tag);
    g.setColour (juce::Colours::white.withAlpha (0.35f)); g.fillEllipse (tag.getX() + 4, tag.getY() + 3, 6, 5);
    const float star = 34, tx = tag.getRight() + 10;
    g.setColour (Colours::text); g.setFont (Theme::browser (17.0f, true));
    g.drawText (p->name, juce::Rectangle<float> (tx, r.getY() + 1, r.getRight() - tx - star - 100, 20), juce::Justification::centredLeft, true);
    g.setColour (Colours::text.withAlpha (0.62f)); g.setFont (Theme::browser (13.0f));
    g.drawText (p->category + kDot + p->genres.joinIntoString (", ") + (p->tags.isEmpty() ? juce::String() : kDot + p->tags.joinIntoString (" ")),
                juce::Rectangle<float> (tx, r.getY() + 20, r.getRight() - tx - star - 6, 16), juce::Justification::centredLeft, true);
    if (! p->isFactory())
    {
        g.setFont (Theme::browser (12.0f, true)); g.setColour (Colours::import.darker (0.35f));
        g.drawText (Theme::upper (p->bank), juce::Rectangle<float> (r.getRight() - star - 100, r.getY() + 3, 94, 16), juce::Justification::centredRight, true);
    }
    const bool fav = lib->isFavourite (p->id);
    g.setColour (fav ? kGold.darker (0.1f) : Colours::text.withAlpha (0.35f)); g.setFont (Theme::browser (22.0f));
    g.drawText (fav ? kStar : kStarOpen, juce::Rectangle<float> (r.getRight() - star, r.getY(), star, r.getHeight()), juce::Justification::centred);
}

void LibraryPage::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (! juce::isPositiveAndBelow (row, (int) shown.size())) return;
    if (e.mods.isPopupMenu()) { rowMenu (row); return; }
    if (e.x > list.getVisibleRowWidth() - 44) { toggleFavourite (shown[(size_t) row]); return; }
    if (shown[(size_t) row] == proc.currentPresetId() && autoPlay.getToggleState() && heldNote < 0) audition();   // click again = hear again
}

void LibraryPage::listBoxItemDoubleClicked (int, const juce::MouseEvent&) { audition(); }

void LibraryPage::selectedRowsChanged (int row)
{
    if (internalSelect || ! juce::isPositiveAndBelow (row, (int) shown.size())) return;
    if (shown[(size_t) row] != proc.currentPresetId()) load (shown[(size_t) row], autoPlay.getToggleState());
}

juce::String LibraryPage::getTooltipForRow (int) { return {}; }

// ---------------- layout
void LibraryPage::paint (juce::Graphics& g)
{
    Theme::metalPanel (g, topArea.toFloat(), Colours::panel, false);
    Theme::metalPanel (g, genreArea.toFloat(), Colours::panel, false);
    Theme::metalPanel (g, keyArea.toFloat(), Colours::panel);
    Theme::labelPlate (g, { keyArea.getX() + 14.0f, keyArea.getY() + 6.0f, keyArea.getWidth() - 28.0f, 19.0f }, T ("Kategorien"), Colours::synth);
    Theme::metalPanel (g, listArea.toFloat(), Colours::panel);
    const auto title = ! similarTo.isEmpty() ? T ("Ähnliche Sounds") : juce::String ((int) shown.size()) + (shown.size() == 1 ? T (" Sound") : T (" Sounds"));
    Theme::labelPlate (g, { listArea.getX() + 14.0f, listArea.getY() + 6.0f, listArea.getWidth() - 28.0f, 19.0f }, title, filter.category.isEmpty() ? Colours::synth : categoryColour (filter.category));
    Theme::metalPanel (g, monitorArea.toFloat(), Colours::panel);
    Theme::labelPlate (g, { monitorArea.getX() + 14.0f, monitorArea.getY() + 6.0f, monitorArea.getWidth() - 28.0f, 19.0f }, T ("Präparat"), Colours::import);
    if (shown.empty())
    {
        g.setColour (Colours::text.withAlpha (0.7f)); g.setFont (Theme::browser (17.0f));
        g.drawFittedText (filter.favourites ? T ("Noch keine Favoriten in dieser Auswahl.\nMit dem Stern neben einem Sound merkst du ihn dir hier.") : T ("Kein Sound passt zu dieser Auswahl.\nNimm eine Kategorie, ein Genre oder ein Suchwort heraus."),
                          listArea.reduced (40).withHeight (160), juce::Justification::centred, 3);
    }
}

void LibraryPage::resized()
{
    auto r = getLocalBounds();
    topArea = r.removeFromTop (52); r.removeFromTop (6);
    genreArea = r.removeFromTop (84); r.removeFromTop (6);
    {
        auto t = topArea.reduced (12, 9);
        search.setBounds (t.removeFromLeft (340)); t.removeFromLeft (10);
        favOnly.setBounds (t.removeFromLeft (124)); t.removeFromLeft (8);
        bankBox.setBounds (t.removeFromLeft (170).reduced (0, 2)); t.removeFromLeft (8);
        sortBox.setBounds (t.removeFromLeft (170).reduced (0, 2)); t.removeFromLeft (8);
        autoPlay.setBounds (t.removeFromRight (140)); t.removeFromRight (8);
        randomButton.setBounds (t.removeFromRight (std::min (150, t.getWidth())));
    }
    tapes->setBounds (genreArea.reduced (12, 9));
    keyArea = r.removeFromLeft (262); r.removeFromLeft (8);
    keys->setBounds (keyArea.reduced (12).withTrimmedTop (20));
    monitorArea = r.removeFromRight (340); r.removeFromRight (8);
    listArea = r;
    list.setBounds (listArea.reduced (8, 8).withTrimmedTop (22));
    auto m = monitorArea.reduced (12).withTrimmedTop (20);
    saveButton.setBounds (m.removeFromBottom (36)); m.removeFromBottom (6);
    auto row = m.removeFromBottom (36); m.removeFromBottom (8);
    const int w = (row.getWidth() - 12) / 3;
    playButton.setBounds (row.removeFromLeft (w)); row.removeFromLeft (6);
    starButton.setBounds (row.removeFromLeft (w)); row.removeFromLeft (6);
    similarButton.setBounds (row);
    specimen->setBounds (m);
    savePanel->setBounds (getLocalBounds());
}
