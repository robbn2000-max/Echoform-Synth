#pragma once
#include "PluginProcessor.h"
#include "UiComponents.h"
#include "Ui/Transport.h"

// The preset library. A film strip of sound worlds on top, below it the drawer with the other orders
// (sound type, classic categories, genres), the list and the "specimen" monitor with the chosen sound.
// All orders filter together, and every number shows what choosing that entry would leave.
class LibraryPage : public juce::Component, public juce::ListBoxModel, private juce::Timer
{
public:
    explicit LibraryPage (EchoformProcessor&);
    ~LibraryPage() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;

    void step (int delta);                    // previous / next sound of the current selection (header keys)
    void openSavePanel();                     // store the current sound as an own preset
    void syncToProcessor();                   // after a preset or a project was loaded

    // ListBoxModel
    int getNumRows() override { return (int) shown.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void selectedRowsChanged (int row) override;
    juce::var getDragSourceDescription (const juce::SparseSet<int>& rows) override;      // onto a pad of the drum sampler
    std::function<void (const juce::String& id)> onToPad, onToBass;

    static juce::Colour categoryColour (const juce::String& category);
    static juce::Colour genreColour (const juce::String& genre);

    struct Filter
    {
        juce::String world, classic, group, category, genre, bank, text;
        bool favourites = false; int sort = 1;
        int engine = 0;                       // 0 all, 1 made by the synth (adjustable), 2 recordings in the sampler
    };
    void setFilter (const Filter& f);
    const Filter& getFilter() const { return filter; }
    juce::String shownId (int row) const { return shown[(size_t) row]; }
    void showAnimationFrame (float seconds);  // tests: advance all animations by this time
    enum Order { byType, byClassic, byGenre };
    void showOrder (int order);

private:
    class WorldStrip;
    class Drawer;
    class FilterChips;
    class Specimen;
    class SavePanel;
    class EngineSwitch;

    void timerCallback() override;
    void tick (float dt);
    void checkLibrary();
    void refilter();
    void load (const juce::String& id, bool audition);
    void audition();
    void stopAudition();
    void toggleFavourite (const juce::String& id);
    void showSimilar();
    void rowMenu (int row);
    void savePreset (const ef::PresetInfo& meta);

    EchoformProcessor& proc;
    juce::SharedResourcePointer<ef::PresetLibrary> lib;
    Filter filter;
    std::vector<juce::String> shown;
    juce::StringArray similarTo;              // non-empty: the list shows sounds close to the chosen one
    std::map<juce::String, int> worldCount, classicCount, categoryCount, groupCount, genreCount;
    int worldTotal = 0, libVersion = -1, engineCount[3] {};
    bool internalSelect = false;
    // animation state
    float time = 0, cascade = 1, level = 0, countShown = 0, burst = 1;
    juce::String burstId;
    float restAfter = 6, pace = 1; juce::Point<int> lastMouse;   // see tick()

    juce::TextEditor search;
    juce::ComboBox bankBox, sortBox;
    juce::TextButton favOnly, autoPlay, randomButton, padButton, starButton, similarButton, saveButton;
    juce::ListBox list;
    std::unique_ptr<WorldStrip> worlds;
    std::unique_ptr<Drawer> drawer;
    std::unique_ptr<FilterChips> chips;
    std::unique_ptr<Specimen> specimen;
    std::unique_ptr<SavePanel> savePanel;
    std::unique_ptr<EngineSwitch> engines;
    ef::PreviewTransport transport { proc, ef::Colours::import };
    juce::Rectangle<int> topArea, worldArea, drawerArea, listArea, monitorArea;
};

// Header display: name of the loaded sound with its star; a click opens the library.
class PresetDisplay : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit PresetDisplay (EchoformProcessor& p) : proc (p) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent& e) override;
    std::function<void()> onOpen;
private:
    EchoformProcessor& proc;
    juce::SharedResourcePointer<ef::PresetLibrary> lib;
};
