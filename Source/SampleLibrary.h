#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include <mutex>

namespace ef
{
struct LibEntry
{
    juce::String path, name, folder, category;
    bool loop = false, analysed = false, favourite = false;
    float duration = 0, bpm = 0, brightness = 0;
    int key = -1;            // 0..11 pitch class, -1 unknown
    bool minor = false;
    bool excluded = false;   // not a production sample (whole song, podcast, free beat, voice memo ...)
    juce::int64 modTime = 0;
    juce::String keyName() const;
};

// Index of all audio samples in the user's folders. Shared by all plugin instances,
// scanned in the background and cached on disk.
class SampleLibrary : private juce::Thread
{
public:
    SampleLibrary();
    ~SampleLibrary() override;

    juce::StringArray getFolders() const;
    void addFolder (const juce::File& f);
    void removeFolder (const juce::String& path);
    void addWholeComputer();
    void rescan();

    std::vector<LibEntry> snapshot() const;
    int version() const { return versionCounter.load(); }
    bool scanning() const { return isThreadRunning(); }
    juce::String statusText() const;
    void setFavourite (const juce::String& path, bool fav);

    static const juce::StringArray& categories();
    static juce::String categoryFromName (const juce::String& lowerName);
    static juce::String padCategory (const juce::String& name);        // the same guess in the terms of the preset library (colours of the drum pads)
    static void parseName (const juce::String& name, float& bpm, int& key, bool& minor, bool& loopHint);
    static void analyseFile (LibEntry& e, juce::AudioFormatManager& fm);
    static bool unsuitableByName (const juce::String& lowerPath);      // songs, podcasts, beats, recordings by their name/folder
    static bool unsuitableByDuration (float seconds, bool loopHint);
    static juce::File indexFile();

private:
    void run() override;
    void load();
    void save() const;
    static bool skipDirectory (const juce::File& d);

    mutable std::mutex lock;
    juce::StringArray folders;
    std::vector<LibEntry> entries;
    std::atomic<int> versionCounter { 0 }, phase { 0 }, done { 0 }, total { 0 };
    std::atomic<bool> restart { false };
    juce::AudioFormatManager formats;
};
} // namespace ef
