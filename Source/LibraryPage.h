#pragma once
#include "PluginProcessor.h"
#include "UiComponents.h"

// The preset library: category keys, genre tapes, result list and the "specimen" monitor with the chosen sound.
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
    void syncToProcessor();                   // after a project was loaded or a preset came from somewhere else
    void choose (const juce::String& id, bool audition);

    // ListBoxModel
    int getNumRows() override { return (int) shown.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void selectedRowsChanged (int row) override;
    juce::String getTooltipForRow (int row) override;

    static juce::Colour categoryColour (const juce::String& category);

    struct Filter { juce::String category, genre, bank, text; bool favourites = false; int sort = 1; };
    void setFilter (const Filter& f);         // also used by the tests
    const Filter& getFilter() const { return filter; }
    juce::String shownId (int row) const { return shown[(size_t) row]; }

private:
    class CategoryKeys;
    class GenreTapes;
    class Specimen;
    class SavePanel;

    void timerCallback() override;
    void refilter();
    void load (const juce::String& id, bool audition);
    void audition();
    void stopAudition();
    void toggleFavourite (const juce::String& id);
    void showSimilar();
    void rowMenu (int row);
    float specimenAngle() const;
    void savePreset (const juce::String& name, const juce::String& category, const juce::StringArray& genres);

    EchoformProcessor& proc;
    juce::SharedResourcePointer<ef::PresetLibrary> lib;
    Filter filter;
    std::vector<juce::String> shown;
    juce::StringArray similarTo;              // non-empty: the list shows sounds close to the chosen one
    std::map<juce::String, int> catCounts, genreCounts;
    int total = 0, libVersion = -1, heldNote = -1;
    juce::uint32 releaseAt = 0;
    bool internalSelect = false;

    juce::TextEditor search;
    juce::ComboBox bankBox, sortBox;
    juce::TextButton favOnly, autoPlay, randomButton, playButton, starButton, similarButton, saveButton;
    juce::ListBox list;
    std::unique_ptr<CategoryKeys> keys;
    std::unique_ptr<GenreTapes> tapes;
    std::unique_ptr<Specimen> specimen;
    std::unique_ptr<SavePanel> savePanel;
    juce::Rectangle<int> topArea, genreArea, keyArea, listArea, monitorArea;
};
