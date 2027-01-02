#pragma once
#include "Params.h"
#include "Core/Separator.h"
#include "Cloner.h"
#include "Core/Rhythm.h"

class EchoformProcessor;
namespace ef { struct PresetInfo; }

namespace st
{
struct SlotInfo { juce::String name; Role role = Role::other; Source::Ptr source; Pattern pattern; bool used() const { return source != nullptr; } };

struct PresetMeta                                                        // what the library shows
{
    juce::String name, section = "songstarter", category, sub, genre;     // section: "songstarter" or "instrument"
    double bpm = 0; Key key; int slots = 0; juce::StringArray tags; juce::File file;
    juce::var toVar() const; static PresetMeta fromVar (const juce::var&);
};

class Processor : public juce::AudioProcessor, public juce::VST3ClientExtensions, public juce::ChangeBroadcaster, private juce::Timer
{
public:
    Processor(); ~Processor() override;
    Params params; Engine engine; Renderer renderer; juce::MidiKeyboardState keys;

    // ---- slots (message thread)
    const SlotInfo& slot (int i) const { return info[i]; }
    bool loadFile (int slot, const juce::File&, juce::String& error);
    void setSource (int slot, Source::Ptr, const juce::String& name, bool resetParams = true);
    void setRole (int slot, Role); void rename (int slot, const juce::String&);
    void setPattern (int slot, const Pattern&);
    int numUsed() const { int n = 0; for (auto& i : info) n += i.used(); return n; } void clearSlot (int slot); void clearAll(); void swapSlots (int a, int b); void copySlot (int from, int to);
    int freeSlot (int from = 0) const;
    // a second sound on top of the strokes of a slot, in a slot of its own; returns it or -1
    int addLayer (int from, Lane, Source::Ptr sound, const juce::String& name);
    bool splitDrums (int from);                                          // one slot per kind of stroke, without separation: kick, snare, hi-hat as patterns of slices
    // takes a loop apart into a new Songstarter (background); done is called on the message thread
    using Parts = std::vector<std::pair<Source::Ptr, juce::String>>; static Parts partsOf (const std::vector<Stem>&, const Source& whole); int placeParts (int slot, const Parts&, Source::Ptr whole);      // where the silent original went, -1: no room
    void separateIntoSlots (Source::Ptr, std::function<void (juce::String error)> done);
    std::atomic<float> jobProgress { -1 }; juce::String jobText() const { const juce::ScopedLock l (textLock); return jobLabel; } void cancelJob() { jobCancel = true; }
    Groove groove[kSlots]; Pattern diced[kSlots];                                            // the last rhythm the plug-in made up itself, so that one drawn by hand is never replaced by chance

    // ---- song
    double tempo() const { return bpm.load(); } Key songKey() const; Key heardKey() const; juce::String keySourceText() const;
    int transposeFor (int slot) const;                                   // semitones that bring the slot into the song's key
    void forgetKey();
    double loopBeats() const;                                            // the longest loop

    // ---- results
    juce::MidiFile midi (int slot);                                       // notes of the slot in song tempo and key (finds them if need be)
    juce::File midiFile (int slot); juce::File audioFile (int slot); juce::File mixFile();      // temporary files to drag into the host
    Buffer bounce (int slot, double beats, bool dry = false);              // slot -1: everything
    bool settle (int ms = 60000);                                        // waits until every slot is rendered
    void update();                                                        // orders what has changed; called by the timer and by offline renders
    bool rendering (int slot) const { return renderer.busy (slot); }

    // ---- listening to files
    void audition (const juce::File&); void audition (Source::Ptr); void stopAudition(); juce::File auditioned() const { return auditionFile; } bool isAuditioning() const { return auditionOn; }

    // ---- presets
    PresetMeta meta; bool savePreset (const juce::File&, PresetMeta); bool loadPreset (const juce::File&, juce::String& error);
    void writeState (juce::OutputStream&, const PresetMeta&, int onlySlot = -1); bool readState (juce::InputStream&, juce::String& error, int intoSlot = -1);
    bool saveSlot (int slot, const juce::File&, PresetMeta); bool loadSlot (int slot, const juce::File&, juce::String& error);      // one element by itself: a preset of the section "Instrumente"
    // everything about the slots, for undo; cheap, because recordings are shared
    struct Snapshot { SlotInfo info[kSlots]; float values[kSlots][kSlotParams]; PresetMeta meta; Groove groove[kSlots]; Pattern diced[kSlots]; }; std::shared_ptr<Snapshot> snapshot() const; void restore (const Snapshot&);
    void loadLater (int slot, const juce::File&, std::function<void (juce::String error)> done = {}, bool replaceAll = false);      // reads and analyses in the background
    bool loading (int slot) const { return pending[slot].load() > 0; }
    void findNotes (int slot);                                            // in the background, announces itself when they are there
    static bool readMeta (const juce::File&, PresetMeta&); static juce::File presetFolder();

    // ---- CELL as a source of single sounds
    Source::Ptr cellSound (const ef::PresetInfo&); EchoformProcessor& cell();

    // ---- AudioProcessor
    void prepareToPlay (double, int) override; void releaseResources() override {} bool isBusesLayoutSupported (const BusesLayout&) const override; void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override; void reset() override;
    juce::AudioProcessorEditor* createEditor() override; bool hasEditor() const override { return true; } const juce::String getName() const override { return "Songstarter"; } bool acceptsMidi() const override { return true; } bool producesMidi() const override { return false; } double getTailLengthSeconds() const override { return 4.0; }
    int getNumPrograms() override { return 1; } int getCurrentProgram() override { return 0; } void setCurrentProgram (int) override {} const juce::String getProgramName (int) override { return {}; } void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override; void setStateInformation (const void*, int) override;
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return this; } bool getPluginHasMainInput() const override { return false; }      // the input is for listening only: a side chain
    void hostChord (int root, int mask);                                 // the chord track, where the host tells it
    std::atomic<float> level { 0 }; std::atomic<int> uiWidth { 1240 }; std::atomic<bool> tube { false };
private:
    std::atomic<int> found { -1 }, foundBy { 0 }, chordCount { 0 }, lastChord { -1 }; std::atomic<bool> hostRuns { false }, forgetHeard { false }; void reconsiderKey(); Key fixedKey() const;
    static BusesProperties buses(); void timerCallback() override; RenderSpec specFor (int slot) const; void publish (int slot); void listen (const float* l, const float* r, int n);
    mutable juce::CriticalSection model, textLock; SlotInfo info[kSlots]; juce::String jobLabel; std::atomic<bool> jobCancel { false }; juce::ThreadPool jobs { 1 };
    std::atomic<double> bpm { 120 }; double rate = 48000, stableBpm = 0; int stableFor = 0; std::atomic<double> madeFor { 120 }; double lastBpm = 0, nextPpq = 0; int restFor = 0; bool wasRunning = false; std::atomic<bool> gliding { false }; void aim (double now, double before, bool exact); std::atomic<juce::uint64> wanted[kSlots] {}; std::atomic<int> extra[kSlots][2] {}, pending[kSlots] {};
    struct Packed { juce::uint64 id; juce::MemoryBlock flac; }; std::vector<Packed> packed;
    std::atomic<float> heard[12] {}, chords[12] {}; std::vector<float> ear; int earPos = 0; double earRate = 0, earPhase = 0; float earLow = 0; std::atomic<bool> earReady { false }; std::vector<float> earCopy; Key heardNow; float heardFrom = 0;
    juce::File auditionFile; bool auditionOn = false; std::atomic<juce::uint32> auditionId { 0 }; std::unique_ptr<EchoformProcessor> cellEngine; float limGain = 1; Buffer scratch; LiveParams live[kSlots];
public:
    Cloner cloner { *this };
private:
    JUCE_DECLARE_WEAK_REFERENCEABLE (Processor)
};
} // namespace st
