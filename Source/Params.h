#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <functional>

namespace ef
{
inline juce::String T (const char* utf8) { return juce::String::fromUTF8 (utf8); }

enum class PType { Float, Int, Bool, Choice };

struct ParamDef
{
    const char* id;
    const char* name;      // UTF-8, shown in Cubase automation lists
    const char* shortName; // UTF-8, shown under the knob
    const char* group;     // group id
    PType type;
    float min, max, def;
    float centre;          // skew centre for Float (0 = linear)
    const char* choices;   // '|' separated, for Choice
    const char* unit;
    bool searchable;       // used by the sound matcher
};

struct GroupDef { const char* id; const char* name; };

const std::vector<ParamDef>& paramDefs();
const std::vector<GroupDef>& groupDefs();
const ParamDef* findDef (const juce::String& id);
juce::NormalisableRange<float> rangeFor (const ParamDef& d);
juce::StringArray choicesFor (const ParamDef& d);
juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
bool isSynthParam (const ParamDef& d);
bool isSamplerParam (const ParamDef& d);

using ValueGetter = std::function<float (const char*)>;

// ---------------------------------------------------------------- synth
struct SynthParams
{
    bool  on = true;
    float level = 0.0f;        // dB
    int   channel = 0;         // 0 = omni
    float oscAWave = 0.5f, oscBWave = 0.5f;
    int   oscAOct = 0, oscBOct = 0;
    float oscASemi = 0, oscBSemi = 0, oscAFine = 0, oscBFine = 0;
    float oscANoise = 0, oscBNoise = 0;
    float oscMix = 0.0f, subLevel = 0, fmAmount = 0, fmEnv = 0;
    float pitchEnv = 0, waveEnv = 0, mixEnv = 0, drift = 0;
    int   fltMode = 0;
    float cutoff = 8000, reso = 0.1f, fltEnv = 0, fltKey = 0.5f, fltDrive = 0;
    float ampA = 0.005f, ampD = 0.3f, ampS = 1.0f, ampR = 0.2f;
    float modA = 0.005f, modD = 0.3f, modS = 0.0f, modR = 0.2f;
    int   lfoWave = 0; float lfoRate = 4; bool lfoSync = false; int lfoDiv = 4;
    float lfoPitch = 0, lfoFilter = 0, lfoAmp = 0, lfoDelay = 0;
    int   voiceMode = 0; float glide = 0, velSens = 0.6f, bendRange = 2;
    int   wheelTarget = 0; float wheelAmount = 0.5f;
};

SynthParams makeSynthParams (const ValueGetter& get);

// ---------------------------------------------------------------- sampler
struct SamplerParams
{
    bool  on = true;
    float level = 0, pan = 0;
    int   channel = 0, keyLow = 0, keyHigh = 127;
    int   root = 60; float tune = 0, fine = 0;
    bool  keytrack = true, reverse = false, loop = false;
    float start = 0, end = 1, loopStart = 0, loopEnd = 1;
    int   mode = 0;
    float grainSize = 80, density = 20, position = 0, scan = 1, spray = 0.1f, grainPitch = 0, grainWidth = 0.5f;
    float crush = 0, downsample = 0, drive = 0;
    int   fltMode = 0; float cutoff = 20000, reso = 0.1f;
    float ampA = 0.002f, ampD = 0.3f, ampS = 1, ampR = 0.3f, velSens = 0.6f;
};

SamplerParams makeSamplerParams (const ValueGetter& get);

// ---------------------------------------------------------------- fx
struct FxParams
{
    float chorusMix = 0, chorusRate = 0.6f, chorusDepth = 0.4f;
    float delayMix = 0, delayTime = 350, delayFeedback = 0.35f; bool delaySync = true; int delayDiv = 3; bool pingPong = true;
    float reverbMix = 0.15f, reverbSize = 0.6f, reverbDamp = 0.4f;
    float master = 0;
};

FxParams makeFxParams (const ValueGetter& get);

double divisionToBeats (int div);
juce::StringArray divisionNames();
} // namespace ef
