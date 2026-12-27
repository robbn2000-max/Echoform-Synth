#pragma once
#include <juce_core/juce_core.h>
#include <atomic>
#include <map>
#include <mutex>
#include <set>
#include <vector>

namespace ef
{
// One entry of the preset library: either a factory preset (values embedded in the plug-in)
// or a preset file on disk (own presets and local banks).
struct PresetInfo
{
    juce::String id;                 // stable key for favourites: "cell/<category>/<name>" or "file/<relative path>"
    juce::String name, category, bank;
    juce::StringArray genres, tags;  // every sound is filed in all orders: category, genre, world and classic
    juce::StringArray worlds, classics;
    int note = 60;                   // key that shows the sound best
    float hold = 0.6f;               // seconds the audition key is held
    float brightness = 0, length = 0;   // measured (centroid in Hz, seconds), used by the sound map
    enum Engine { synth, sampler, bassLab, drumKit };
    Engine engine = synth;           // what makes the sound: an adjustable synth patch or a recording in the sampler
    bool isSampled() const { return engine == sampler || engine == drumKit; }
    juce::File file;                 // set for presets on disk
    std::vector<std::pair<juce::String, float>> values;   // factory: only what differs from the defaults
    juce::String haystack;           // lower-case search text
    bool isFactory() const { return file == juce::File(); }
};

// All presets, shared by every plug-in instance: the embedded factory bank plus everything in the
// user's preset folder. The first sub-folder of the preset folder names the bank.
class PresetLibrary
{
public:
    PresetLibrary();

    static const juce::StringArray& categories();
    static const juce::StringArray& genres();
    static const juce::StringArray& worlds();                         // curated sound worlds
    static const juce::StringArray& classics();                       // classic patch categories
    static juce::String worldText (const juce::String& world);        // one-line description
    struct Group { juce::String name; juce::StringArray categories; };
    static const std::vector<Group>& groups();                        // Drums, Bass, Synths ... -> categories
    static juce::String groupOf (const juce::String& category);
    static juce::String unsorted();
    // files saved without (or with unknown) metadata still have to show up in every order
    static void fileInEveryOrder (PresetInfo& p);
    static juce::String factoryBank() { return "CELL"; }
    static juce::String ownBank();

    const std::vector<PresetInfo>& all() const { return presets; }    // message thread only
    const PresetInfo* find (const juce::String& id) const;
    int version() const { return versionCounter; }
    juce::StringArray banks() const;

    void rescanUserFolder();                                          // reads only the head of each file

    bool isFavourite (const juce::String& id) const { return favourites.count (id) > 0; }
    void setFavourite (const juce::String& id, bool on);
    int numFavourites() const;

    // metadata of a preset file (attributes of the root element)
    static bool readHeader (const juce::File& f, PresetInfo& info);
    static juce::File favouritesFile();
    static juce::File presetFolder();
    static std::vector<PresetInfo> parseFactory (const juce::String& json);

private:
    void loadFavourites();
    void saveFavourites() const;
    std::vector<PresetInfo> presets;
    size_t numFactory = 0;
    std::map<juce::String, size_t> index;
    std::set<juce::String> favourites;
    int versionCounter = 0;
};
} // namespace ef
