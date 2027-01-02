#pragma once
#include "Model.h"
#include "Stretch.h"
#include <map>

namespace st
{
// A recording ready to be played: in song tempo, in song key, at the rate of the sound card
struct Rendered : public juce::ReferenceCountedObject
{
    using Ptr = juce::ReferenceCountedObjectPtr<Rendered>;
    Buffer audio; double sr = 48000, bpm = 120, beats = 0;                  // beats 0: a single sound, no loop
    struct Slice { int start = 0, end = 0; double beat = 0; float kick = 0, snare = 0, strength = 0; };
    std::vector<Slice> slices; juce::uint64 key = 0; int semis = 0; std::vector<Ptr> shots;      // shots: the single strokes
    const Slice& at (int slice) const { return slice >= kShot && ! shots.empty() ? shots[(size_t) (slice - kShot) % shots.size()]->slices.front() : slices[(size_t) std::max (0, slice) % slices.size()]; }
};
// The rhythm of a slot, ready to be played
struct Steps : public juce::ReferenceCountedObject { using Ptr = juce::ReferenceCountedObjectPtr<Steps>; double beats = 4; std::vector<Step> steps; };

struct RenderSpec
{
    Source::Ptr source; SculptParams sculpt; double bpm = 120, sr = 48000;
    float semitones = 0, formant = 0; bool keepFormants = false, varispeed = true, reverse = false; int speed = 0;      // speed: -1 half, 0 as it is, 1 double
    float quantise = 0, swing = 0;
    juce::uint64 key() const;                                            // the same key means the same sound
};
Rendered::Ptr render (const RenderSpec&, Clip::Ptr sculpted, const std::atomic<bool>* cancel);

// Renders in the background. The newest request for a place wins, older ones are given up.
class Renderer
{
public:
    Renderer(); ~Renderer();
    std::function<void (int slot, int semis, Rendered::Ptr)> onDone;     // called from a worker thread
    void request (int slot, int semis, const RenderSpec&);               // semis: added to the spec's pitch, for keys other than the root
    void forget (int slot);
    bool busy (int slot) const; bool busy() const;
    bool wait (int milliseconds);                                        // until nothing is left to do
    void collect();                                                      // frees what nobody plays any more; message thread
private:
    struct Job; friend struct Job;
    Clip::Ptr sculpted (const RenderSpec&, const std::atomic<bool>* cancel);
    juce::ThreadPool pool; mutable std::mutex lock; std::condition_variable idle;
    struct Entry { juce::uint64 key = 0; std::shared_ptr<std::atomic<bool>> cancel; bool done = true; }; std::map<std::pair<int, int>, Entry> entries; int open = 0;
    std::mutex cacheLock, slotLock[kSlots + 1]; struct Cached { juce::uint64 source; SculptParams p; Clip::Ptr clip; juce::uint32 used; }; std::vector<Cached> cache; juce::uint32 clock = 0;
    std::vector<Rendered::Ptr> alive;
};
} // namespace st
