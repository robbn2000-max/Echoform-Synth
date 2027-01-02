#pragma once
#include "Processor.h"
#include "Core/Rhythm.h"

namespace st
{
// Everything the browser offers: own presets, recordings from the sample folders and the single sounds of CELL.
// File names and folders are enough to sort a recording, so thousands of files are listed without opening one.
struct Item
{
    enum Kind { preset, sample, cell } kind = sample;
    juce::String name, pack, id, haystack; juce::File file; int cellIndex = -1;
    bool song = false;                                                   // belongs to the section "Songstarter"
    Role role = Role::other; bool loop = true; juce::StringArray genres; double bpm = 0; Key key; int slots = 1;
};
using Items = std::shared_ptr<const std::vector<Item>>;

// the big groups of the section "Instrumente"
struct Group { const char* name; std::vector<Role> roles; };
const std::vector<Group>& soundGroups();
const juce::StringArray& allGenres();
juce::StringArray genresFromText (const juce::String&);                  // from the name of a pack or file

class Library : public juce::ChangeBroadcaster, private juce::Thread
{
public:
    Library(); ~Library() override;
    Items items() const { const juce::ScopedLock l (lock); return list; }
    void rescan();
    bool busy() const { return isThreadRunning(); } void stopWaiting() { waitForThreadToExit (20000); }
    // where recordings come from: folders, or lists of files (one path per line), so a collection stays exactly the collection
    juce::StringArray sources() const { const juce::ScopedLock l (lock); return roots; } void addSource (const juce::File&); void removeSource (const juce::String&);
    bool isFavourite (const juce::String& id) const { const juce::ScopedLock l (lock); return stars.contains (id); } void toggleFavourite (const juce::String& id);
    static juce::File folder();                                           // Documents/Songstarter
    static Item describe (const juce::File&);
    static juce::String shortName (const juce::File&);                    // without the code of the label, tempo and key: "drum loop fresco"
private:
    void run() override; void save() const; void load();
    juce::CriticalSection lock; Items list; juce::StringArray roots, stars;
};

// A tasteful variation of one slot: pitch, length, saturation, filter, direction ... as far as they suit the kind of sound. amount 0..1
void vary (Processor&, int slot, float amount, juce::Random&);
bool varyRhythm (Processor&, int slot, int style, float amount, juce::Random&);      // drums: another rhythm with the same strokes; style -1: a new idea for the groove of this slot
bool playGroove (Processor&, int slot);      // the same idea again, after its density or its instruments have changed
// Ready rhythms for single sounds, in quarter notes
struct Beat { const char* name; Role role; double beats; const char* steps; };   // one character per sixteenth: . nothing, 1..9 velocity, r roll of 3, R roll of 4
const std::vector<Beat>& beats();
Pattern patternOf (const Beat&);
} // namespace st
