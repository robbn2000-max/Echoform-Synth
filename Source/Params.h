#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <functional>

namespace ef
{
class Wavetable;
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
const std::vector<const char*>& quickAccessIds();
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
    int   oscAType = 0, oscBType = 0, oscATable = 0, oscBTable = 0, oscAWarpMode = 0, oscBWarpMode = 0;
    float oscAWarp = 0, oscBWarp = 0;
    const Wavetable* tableA = nullptr;   // resolved wavetable (nullptr = fall back to analog morph)
    const Wavetable* tableB = nullptr;
    int   oscAOct = 0, oscBOct = 0;
    float oscASemi = 0, oscBSemi = 0, oscAFine = 0, oscBFine = 0;
    float oscANoise = 0, oscBNoise = 0;
    float oscMix = 0.0f, subLevel = 0, fmAmount = 0, fmEnv = 0;
    float pitchEnv = 0, waveEnv = 0, mixEnv = 0, drift = 0;
    float dropAmt = 0, dropTime = 0.04f, dropCurve = 1;   // curve 1 = exponential fall, higher = holds longer, then falls faster;   // 808 pitch drop: start offset (semitones) decaying with time constant dropTime
    int   burstHits = 1; float burstTime = 11;   // clap-like series of quick hits at the note start (ms apart)
    int   uniVoices = 1; float uniDetune = 0, uniWidth = 0;   // unison on oscillator A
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
    bool  on = true, kit = false;          // kit: the pads play instead of the single sample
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
    float width = 0;      // mono-compatible stereo widener (side signal above ~150 Hz)
    int   widthMode = 0;  // 0 = clear (phase rotation only, no echoes), 1 = diffuse (short allpass echoes, for pads)
    bool  gateOn = false; float gateThr = -48, gateRel = 80;
    bool  compOn = false; float compThr = -20, compRatio = 4, compAtk = 10, compRel = 120, compGain = 3;
    float trnAtk = 0, trnSus = 0;
    bool  drvOn = false; int drvType = 1, drvCab = 0; float drvGain = 0.4f, drvBass = 0, drvMid = 0, drvTreble = 0, drvMix = 1, drvLevel = 0;
    bool  eqOn = false; float eqCut = 20, eqLow = 0, eqMidF = 1200, eqMid = 0, eqHigh = 0;
    bool  phsOn = false; float phsRate = 0.4f, phsDepth = 0.7f, phsFb = 0.4f, phsMix = 0.5f;
    bool  flgOn = false; float flgRate = 0.25f, flgDepth = 0.6f, flgFb = 0.5f, flgMix = 0.5f;
    float rngMix = 0, rngFreq = 220;
    bool  trmOn = false, trmSync = true; int trmType = 0, trmDiv = 8; float trmRate = 5, trmDepth = 0.6f;
    bool  lofOn = false; float lofBits = 0.2f, lofRate = 0.2f, lofWow = 0.3f, lofNoise = 0.15f, lofTone = 0.6f;
    int   delayType = 0, reverbType = 0; float reverbPre = 0, reverbCut = 20;
    bool  limOn = false; float limGain = 3, limCeil = -0.5f;
    float makeup = 1;     // fixed level of the loaded sound (see EchoformProcessor::fxMakeup), not a control
};

FxParams makeFxParams (const ValueGetter& get);

// ---------------------------------------------------------------- bass lab
struct BassParams
{
    bool on = false; int mode = 1, oct = 0; float shape = 0.1f, drop = 5, dropTime = 0.06f;
    float a = 0.002f, decay = 1.6f, s = 0, r = 0.15f;
    float detune = 0.35f, width = 0.5f, move = 0.3f;
    float cutoff = 2500, reso = 0.15f, fltEnv = 0; int distType = 0; float drive = 0.2f;
    float glide = 0.05f, bendRange = 12; bool mono = true, glideAlways = false; int channel = 0, keyLow = 0, keyHigh = 127; float level = -6;
    bool kickOn = true; int kickSource = 0; float kickTone = 50, kickPunch = 0.6f, kickDecay = 0.35f, kickClick = 0.3f;
    int kickTune = 0; float kickLevel = -3, offsetMs = 0, duck = 0.5f;
    bool subOn = false; int subOct = -1; float subShape = 0, subLevel = 0.6f;
    bool smpOn = false; float smpLevel = 0.8f; int smpTune = 0, smpRoot = 36; float smpStart = 0;
    float lfoAmt = 0, lfoRate = 2; bool lfoSync = true; int lfoDiv = 7, lfoShape = 0;
    float comp = 0, monoLo = 0;
    bool lib = false;                       // a library bass (synth patch) is the sound source instead of the oscillators here
    double bpm = 120.0;                     // set by the processor (wobble sync)
};
BassParams makeBassParams (const ValueGetter& get);

struct SidechainParams
{
    int source = 0, target = 0, midiChannel = 16; float amount = 0.7f, threshold = -24, attackMs = 2, releaseMs = 180;
};
SidechainParams makeSidechainParams (const ValueGetter& get);

bool scaleContains (int root, int type, int note);
int scaleSnap (int root, int type, int note);   // nearest note inside the scale (prefers below)

double divisionToBeats (int div);
juce::StringArray divisionNames();
} // namespace ef
