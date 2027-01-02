#pragma once
#include "Core/Model.h"
#include <set>

class EchoformProcessor;
namespace ef { struct PresetInfo; }
namespace st
{
class Processor;
// Single sounds the way CELL does it: one stroke or note of the recording is rebuilt by CELL's synthesizer, plays the
// rhythm (or the melody) of the recording from then on, and can be opened in CELL to change every part of it.
class Cloner : private juce::Timer
{
public:
    explicit Cloner (Processor&); ~Cloner() override;
    static juce::String whyNot (const Source*);                       // empty if this element can be cloned
    bool start (int slot, int quality, juce::String& error, std::function<void (juce::String error, int score)> done); void cancel();
    bool busy() const { return slot >= 0; } int current() const { return slot; } float progress() const;
    void attach (Source&, const ef::PresetInfo&);                      // library sounds can be edited as well
    // editing: the patch of a slot sits in `lab`, whose own editor changes it; the slot follows a moment later
    EchoformProcessor* edit (int slot); void endEdit(); int edited() const { return editSlot; }
    void play (juce::AudioBuffer<float>&, int samples); void prepare (double rate, int block);      // audio thread: the keys of CELL's window sound
private:
    struct Cut { juce::AudioBuffer<float> audio; double sr = 48000; Pattern pattern; int pitch = 60; double hold = 0; bool tonal = false; float peak = 0; };
    static bool cut (Source&, const Pattern& now, Cut&, juce::String& error); void timerCallback() override; void finish(); void begin (Cut); EchoformProcessor& get (std::unique_ptr<EchoformProcessor>&);
    Source::Ptr play (const juce::MemoryBlock& patch, int note, double hold, float gain, const Source& like, float wantPeak);
    Source::Ptr render (const juce::MemoryBlock& patch, int note, double hold, float gain, const Source& like, float wantPeak, const std::set<int>& keys); static std::set<int> keysOf (const Pattern&);
    Processor& proc; std::unique_ptr<EchoformProcessor> match, lab, player; int slot = -1, editSlot = -1; Source::Ptr from, editing; Cut piece; std::function<void (juce::String, int)> done; juce::uint32 begun = 0; bool started = false;
    std::vector<float> values, newer; juce::uint32 changedAt = 0; std::vector<float> read() const; juce::SpinLock live; bool liveOn = false; juce::AudioBuffer<float> buf; double rate = 48000; int block = 512; std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};
} // namespace st
