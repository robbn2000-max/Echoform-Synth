#pragma once
#include "Model.h"

namespace st
{
// Takes a finished loop apart. The separation itself is a program of its own (see docs/SEPARATION.md), so its model can be exchanged
// without touching the plug-in and a crash there never takes Cubase along.
struct Stem { Clip::Ptr clip; juce::String name; Role role = Role::other; std::vector<Clip::Ptr> shots; };      // shots: single strokes, named after their kind
class Separator
{
public:
    static juce::File home();                                            // ~/Library/Application Support/Songstarter/Separator
    static juce::StringArray command();                                  // empty: not installed
    static juce::String problem();                                       // empty: ready; otherwise what is missing, for the user
    static bool available() { return ! command().isEmpty(); }
    // loops that were taken apart beforehand and checked by ear: <library>/<name of the loop>/stems.json
    static juce::File prepared (const juce::File& loop);                 // the folder, or nothing
    static std::vector<Stem> load (const juce::File& folder);            // empty: something is missing, use the loop as it is
    // blocks; call it from a worker thread. progress returns false to give up
    static std::vector<Stem> separate (const Clip&, juce::String& error, const std::function<bool (float, const juce::String&)>& progress);
};
Clip::Ptr readAudio (const juce::File&, juce::String& error, double maxSeconds = 600);
bool writeWav (const juce::File&, const Buffer&, double sr, int bits = 24);
} // namespace st
