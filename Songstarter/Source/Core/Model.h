#pragma once
#include <map>
#include "Analysis.h"
#include "Sculptor.h"
#include <mutex>

namespace st
{
// One stroke or note of a slot's own rhythm. Places in quarter notes from the start of the loop.
constexpr int kShot = 4096;                                            // Step::slice from here on: one of the single strokes that came with the recording
struct Step
{
    double beat = 0; float velocity = 0.8f; int slice = 0;            // which stroke of the recording sounds
    float length = 0;                                                 // quarter notes, 0 = as long as the recording
    int semis = 0, repeats = 1; float chance = 1; bool over = false;      // over: on top of what sounds, instead of taking its place
    bool operator== (const Step& o) const { return beat == o.beat && velocity == o.velocity && slice == o.slice && length == o.length && semis == o.semis && repeats == o.repeats && chance == o.chance && over == o.over; }
};
struct Pattern { bool on = false; double beats = 4; std::vector<Step> steps; bool operator== (const Pattern& o) const { return on == o.on && beats == o.beats && steps == o.steps; } };

// What a slot plays: a recording and everything known about it. Shared between threads, replaced as a whole when something changes.
struct Source
{
    using Ptr = std::shared_ptr<Source>;
    Clip::Ptr clip; Analysis info; juce::String file;                 // file: where it came from
    juce::String origin;                                             // "loop", "stem", "cell", "clone" ...
    const std::vector<Note>& notes (const std::function<bool (float)>& progress = {});      // finds them on first use; any thread
    bool hasNotes() const { return ready.load(); }
    void setNotes (std::vector<Note> n) { std::lock_guard<std::mutex> l (lock); found = std::move (n); ready = true; }
    Transcriber::Options options() const;
    std::shared_ptr<Source> copy() const;
    juce::MemoryBlock patch; int patchNote = 60; double patchHold = 0.5; float patchGain = 1; std::map<int, std::shared_ptr<Source>> tuned;       // tuned: other keys of it, played by the synth and not stretched; sounds made by CELL: the patch and the key that plays them
    std::vector<std::shared_ptr<Source>> shots;                       // single strokes of a drum stem that ring out in full; their origin: "open", "closed", "normal" or "ghost"
    const juce::uint64 id = nextId();
private:
    static juce::uint64 nextId() { static std::atomic<juce::uint64> n { 1 }; return n++; }
    mutable std::mutex lock; std::vector<Note> found; std::atomic<bool> ready { false };
};
Source::Ptr makeSource (Clip::Ptr, const juce::String& name, const juce::String& file = {});

Pattern patternFromHits (const Source&, double speedBeats = 1.0);      // the rhythm of the recording as steps, one per stroke
// a rhythm for a layer: every kick (or snare, hi-hat) of a drum loop, with its strength and exact place
enum class Lane { kick, snare, hat, all };
Pattern layerPattern (const Source&, Lane);
std::vector<Step> compiled (const Pattern&, float quantise, float swing);   // in playing order, repeats written out

// standard MIDI files. Notes in seconds are written at the given tempo; stretch: length of the loop in the song against the recording
juce::MidiFile midiOf (const std::vector<Note>& seconds, double recordingBpm, double songBpm, int transpose, const juce::String& name);
juce::MidiFile midiOf (const Pattern&, double songBpm, int key, const juce::String& name);
} // namespace st
