#pragma once
#include "Common.h"

namespace st
{
enum class Mode { major, minor };
struct Key
{
    int root = -1; Mode mode = Mode::minor; float confidence = 0, lead = 0;          // lead: how far before the next key with other notes; root -1: unknown
    bool known() const { return root >= 0; }
    juce::String text() const;
    static Key fromText (const juce::String&);                                      // "Am", "C#min", "F major" ...
};
// Semitones that bring material in key "from" into key "to", the short way round. A minor loop goes into a major song by way of the relative key.
int semitonesBetween (const Key& from, const Key& to);

enum class Role { drums, kick, snare, hat, percussion, bass, chords, lead, pad, vocal, guitar, piano, fx, mix, other };
constexpr int kRoles = 15;
juce::String roleName (Role);
juce::String roleId (Role);
Role roleFromId (const juce::String&);
inline bool isDrum (Role r) { return r <= Role::percussion; }

struct Hit { double time = 0; float strength = 1; float kick = 0, snare = 0, hat = 0; };     // time in seconds, the three shares 0..1

struct Analysis
{
    double bpm = 0; double beats = 0; double loopSeconds = 0; bool isLoop = false;     // beats: length in quarter notes
    bool tempoFromName = false, keyFromName = false;
    Key key; float cents = 0;                                                        // tuning against A = 440 Hz
    Role role = Role::other; std::vector<Hit> hits; float peak = 0, rms = 0;
};

struct NameHints { double bpm = 0; Key key; Role role = Role::other; bool rootOnly = false, oneShot = false, loop = false, songstarter = false; juce::String genre; };
NameHints hintsFromName (const juce::String& fileName);                             // the way sample packs write it: "XX_93_drum_loop_dusty_Am.wav"

std::vector<Hit> findHits (const std::vector<float>& mono, double sr, float sensitivity = 0.5f);
Key findKey (const std::vector<float>& mono, double sr, float* cents = nullptr);
Key keyFromChroma (const float* chroma12); double keyFit (const float* chroma12, const Key&);      // -1 to 1
double findTempo (const std::vector<float>& mono, double sr, double* beats);         // for a recording cut to whole bars as well as for longer ones
Analysis analyse (const Buffer&, double sr, const juce::String& name);
} // namespace st
