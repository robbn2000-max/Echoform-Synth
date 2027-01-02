#pragma once
#include "Renderer.h"
#include "../../../Source/Effects.h"                                 // CELL's effect rack

namespace st
{
enum class Play { loop, slices, keys };                                  // what MIDI notes do: start the loop, play single strokes, play the sound like an instrument

struct LiveParams                                                       // everything that works while the sound runs
{
    bool on = true, solo = false, follow = true; Play play = Play::loop; // follow: runs along with the song without MIDI
    float level = 0, pan = 0, attack = 0, length = 1, velocity = 0.6f;    // dB, -1..1, ms, 0..1, 0..1
    int filter = 0; float cutoff = 20000, reso = 0.1f;                   // off, low-pass, high-pass, band-pass
    int stutter = 0; float stutterPart = 0.25f;                          // 0 off, else kStutters; the last part of every bar
    int duckBy = 0; float duck = 0.6f, duckRelease = 160;                // 0 nobody, 1 kicks, 2 kicks and snares, 3.. slot n - 2
    ef::FxParams fx;
};
constexpr float kStutters[6] { 0, 0.5f, 0.25f, 1.0f / 6, 0.125f, 0.0625f };    // quarter notes

struct Clock { bool running = false; double ppq = 0, bpm = 120; };

class Slot
{
public:
    void prepare (double sr, int block);
    void reset();
    void set (int semis, Rendered::Ptr r);                               // any thread; semis -24..24
    void set (Steps::Ptr s);
    void clear();
    bool has (int semis, juce::uint64 key) const;
    Rendered::Ptr current() const;                                        // for the display
    std::function<void (int semis)> onWant;                              // a key that is not rendered yet (audio thread; must not block)

    void begin();                                                         // once per block: takes over what is new
    void noteOn (int note, float velocity, int offset);
    void noteOff (int note, int offset);
    void allOff();
    struct Trigger { int at; float kick, snare; };
    void render (float* l, float* r, int n, const LiveParams&, const Clock&);      // adds nothing, overwrites
    void effects (float* l, float* r, int n, const LiveParams&, const Clock&, const std::vector<Trigger>& duckers);
    const std::vector<Trigger>& triggers() const { return fired; }
    std::atomic<float> position { -1 }, meter { 0 }, ducked { 0 }; std::atomic<juce::uint32> strokes { 0 }; std::atomic<int> lastSlice { -1 };
    bool sounding() const { return active; }
private:
    struct Reader { Rendered::Ptr r; double pos = 0, rate = 1; float g = 0, dg = 0, amp = 1; int left = -1; bool wrap = true, on = false; };
    void read (Reader&, float* l, float* r, int n);
    struct Loop { bool on = false, locked = false, ending = false; int note = 60, semis = 0; double beat = 0; float vel = 1, env = 0; Reader rd[6]; int slice = -1; Rendered::Ptr playing; Steps::Ptr rhythm; bool hop = false; float gate = 1; int gateHold = 0; int start = 0; };
    void runLoop (Loop&, float* l, float* r, int n, const LiveParams&, const Clock&);
    Reader& startReader (Loop&, Rendered::Ptr, double pos, double rate, int fade);
    struct Shot { bool on = false; Reader rd; int wait = 0, note = -1; float gain = 1, env = 1, fall = 0; int hold = 0; bool held = false; const void* joins = nullptr; };
    Shot* strike (const Rendered::Ptr& r, int slice, double rate, float vel, int offset, float seconds, int note, const LiveParams&, bool choke);
    Rendered::Ptr bestFor (int semis, double& rate);
    struct Event { int at, note; float vel; bool on; };
    double sr = 48000; int order = 0; bool active = false;
    mutable juce::SpinLock swap; Rendered::Ptr next[49], now[49]; Steps::Ptr nextSteps, steps; bool fresh = false;
    Loop loops[3]; Shot shots[16]; std::vector<Event> events; std::vector<Trigger> fired; std::vector<float> tl, tr;
    ef::FxChain fx; ef::Svf svf[2]; juce::SmoothedValue<float> gainL, gainR, cut; bool snap = true;
    std::vector<float> ring[2]; int rec = 0, grain = 0; double lastBeat = -1; float stutWet = 0; double beatNow = 0;
    float duckNow = 1; int duckT = 1 << 30; float duckFrom = 1;
};

class Engine
{
public:
    void prepare (double sampleRate, int block);
    Slot slots[kSlots], audition;                                        // audition: sounds from the browser, in song tempo and key
    // out[0] main, out[1 + i] single output of slot i or nullptr
    void process (float* const* main, float* const (*single)[2], int n, const juce::MidiBuffer& midi, const LiveParams* p, const Clock& host);
    void startPreview (double fromBeat = 0) { previewAt = fromBeat; preview = true; }
    void stopPreview() { preview = false; }
    bool previewing() const { return preview; }
    std::atomic<int> auditionStart { 0 }; std::atomic<float> auditionLevel { 0.8f };   // 1 start, -1 stop
    std::atomic<double> songBeat { 0 }; std::atomic<bool> running { false };
    std::atomic<int> chroma[12] {}; std::atomic<bool> mute[kSlots] {};                                    // what the keys play, for finding the key of the song
private:
    double sr = 48000; int maxBlock = 512; Buffer work; std::vector<Slot::Trigger> duckers; std::atomic<bool> preview { false }; std::atomic<double> previewAt { -1 }; double ppq = 0; bool auditioning = false, auditionNew = false;
};
} // namespace st
