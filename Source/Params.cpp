#include "Params.h"
#include "Wavetable.h"

namespace ef
{
static const char* kWaves = "Sinus|Dreieck|S\xc3\xa4ge|Rechteck|Sample & Hold";
static const char* kDivs  = "1/1|1/2|1/2.|1/2T|1/4|1/4.|1/4T|1/8|1/8.|1/8T|1/16|1/16.|1/16T|1/32";
static const char* kTables = "Klassik|Obert\xc3\xb6ne|Formant (Vokale)|Pulsbreite|Sync-Sweep|FM-Glocke|Digital|Spektral-Wandel|Eigene (importiert)";
static const char* kWarps  = "Aus|Sync|Biegen +|Biegen \xe2\x88\x92|Spiegeln|Quantisieren";
static const char* kChan  = "Omni|1|2|3|4|5|6|7|8|9|10|11|12|13|14|15|16";

const std::vector<GroupDef>& groupDefs()
{
    static const std::vector<GroupDef> g {
        { "osc",     "Synth Oszillatoren" },
        { "flt",     "Synth Filter" },
        { "env",     "Synth H\xc3\xbcllkurven" },
        { "lfo",     "Synth LFO" },
        { "voice",   "Synth Stimme" },
        { "smp",     "Sampler" },
        { "grain",   "Sampler Granular" },
        { "smpfx",   "Sampler Verfremdung" },
        { "bass",    "Bass-Labor" },
        { "kick",    "Bass-Labor Kick" },
        { "sc",      "Sidechain" },
        { "scale",   "Tonart" },
        { "fx",      "Effekte" },
    };
    return g;
}

const std::vector<ParamDef>& paramDefs()
{
    using P = PType;
    static const std::vector<ParamDef> d {
        // ---------------- Oscillators
        { "oscAType",  "Osc A Typ",        "Typ",      "osc", P::Choice, 0, 2, 0, 0, "Analog-Morph|Wavetable|Saite", "", false },
        { "oscATable", "Osc A Wavetable",  "Wavetable","osc", P::Choice, 0, 8, 0, 0, kTables, "", false },
        { "oscAWarpMode","Osc A Warp-Modus","Warp",    "osc", P::Choice, 0, 5, 0, 0, kWarps, "", false },
        { "oscAWarp",  "Osc A Warp",       "Warp-Menge","osc", P::Float, 0, 1, 0, 0, nullptr, "", true },
        { "oscAWave",  "Osc A Wellenform / Position", "Form/Pos.", "osc", P::Float, 0, 1, 0.5f, 0, nullptr, "", true },
        { "oscAOct",   "Osc A Oktave",     "Oktave",   "osc", P::Int,  -3, 3, 0, 0, nullptr, "", false },
        { "oscASemi",  "Osc A Halbton",    "Halbton",  "osc", P::Int, -12, 12, 0, 0, nullptr, "st", false },
        { "oscAFine",  "Osc A Fein",       "Fein",     "osc", P::Float, -100, 100, 0, 0, nullptr, "ct", false },
        { "oscANoise", "Osc A Rauschen",   "Rauschen", "osc", P::Float, 0, 1, 0, 0, nullptr, "", true },
        { "oscBType",  "Osc B Typ",        "Typ",      "osc", P::Choice, 0, 2, 0, 0, "Analog-Morph|Wavetable|Saite", "", false },
        { "oscBTable", "Osc B Wavetable",  "Wavetable","osc", P::Choice, 0, 8, 0, 0, kTables, "", false },
        { "oscBWarpMode","Osc B Warp-Modus","Warp",    "osc", P::Choice, 0, 5, 0, 0, kWarps, "", false },
        { "oscBWarp",  "Osc B Warp",       "Warp-Menge","osc", P::Float, 0, 1, 0, 0, nullptr, "", true },
        { "oscBWave",  "Osc B Wellenform / Position", "Form/Pos.", "osc", P::Float, 0, 1, 0.75f, 0, nullptr, "", true },
        { "oscBOct",   "Osc B Oktave",     "Oktave",   "osc", P::Int,  -3, 3, 0, 0, nullptr, "", true },
        { "oscBSemi",  "Osc B Halbton",    "Halbton",  "osc", P::Int, -12, 12, 7, 0, nullptr, "st", true },
        { "oscBFine",  "Osc B Fein",       "Fein",     "osc", P::Float, -100, 100, 6, 0, nullptr, "ct", true },
        { "oscBNoise", "Osc B Rauschen",   "Rauschen", "osc", P::Float, 0, 1, 0, 0, nullptr, "", true },
        { "oscMix",    "Osc Mischung A/B", "Mix A/B",  "osc", P::Float, 0, 1, 0.3f, 0, nullptr, "", true },
        { "subLevel",  "Sub-Oszillator",   "Sub",      "osc", P::Float, 0, 1, 0, 0, nullptr, "", true },
        { "fmAmount",  "FM Menge (B>A)",   "FM",       "osc", P::Float, 0, 1, 0, 0, nullptr, "", true },
        { "drift",     "Analog-Drift",     "Drift",    "osc", P::Float, 0, 1, 0.15f, 0, nullptr, "", false },
        { "uniVoices", "Unison Stimmen (Osc A)", "Unison", "osc", P::Int, 1, 7, 1, 0, nullptr, "", false },
        { "uniDetune", "Unison Verstimmung", "Verstimm.", "osc", P::Float, 0, 1, 0.25f, 0, nullptr, "", false },
        { "uniWidth",  "Unison Stereo-Breite", "Breite", "osc", P::Float, 0, 1, 0.7f, 0, nullptr, "", false },
        // ---------------- Filter
        { "fltMode",   "Filter Typ",       "Typ",      "flt", P::Choice, 0, 4, 1, 0, "Tiefpass 12|Tiefpass 24|Bandpass|Hochpass|Notch", "", true },
        { "cutoff",    "Filter Cutoff",    "Cutoff",   "flt", P::Float, 20, 20000, 6000, 800, nullptr, "Hz", true },
        { "reso",      "Filter Resonanz",  "Resonanz", "flt", P::Float, 0, 1, 0.15f, 0, nullptr, "", true },
        { "fltEnv",    "Filter Mod-H\xc3\xbcllkurve", "Env",   "flt", P::Float, -1, 1, 0.25f, 0, nullptr, "", true },
        { "fltKey",    "Filter Key-Tracking", "Key",   "flt", P::Float, 0, 1, 0.5f, 0, nullptr, "", false },
        { "fltDrive",  "Filter Drive",     "Drive",    "flt", P::Float, 0, 1, 0, 0, nullptr, "", true },
        // ---------------- Envelopes
        { "ampA",      "Amp Attack",       "Attack",   "env", P::Float, 0.001f, 10, 0.005f, 0.4f, nullptr, "s", true },
        { "ampD",      "Amp Decay",        "Decay",    "env", P::Float, 0.005f, 15, 0.6f, 0.8f, nullptr, "s", true },
        { "ampS",      "Amp Sustain",      "Sustain",  "env", P::Float, 0, 1, 0.7f, 0, nullptr, "", true },
        { "ampR",      "Amp Release",      "Release",  "env", P::Float, 0.005f, 15, 0.3f, 0.8f, nullptr, "s", true },
        { "modA",      "Mod Attack",       "Attack",   "env", P::Float, 0.001f, 10, 0.005f, 0.4f, nullptr, "s", true },
        { "modD",      "Mod Decay",        "Decay",    "env", P::Float, 0.005f, 15, 0.5f, 0.8f, nullptr, "s", true },
        { "modS",      "Mod Sustain",      "Sustain",  "env", P::Float, 0, 1, 0.0f, 0, nullptr, "", true },
        { "modR",      "Mod Release",      "Release",  "env", P::Float, 0.005f, 15, 0.3f, 0.8f, nullptr, "s", true },
        { "pitchEnv",  "Mod > Tonh\xc3\xb6he", "> Pitch",  "env", P::Float, -1, 1, 0, 0, nullptr, "", true },
        { "fmEnv",     "Mod > FM",         "> FM",     "env", P::Float, -1, 1, 0, 0, nullptr, "", true },
        { "waveEnv",   "Mod > Wellenform A", "> Form", "env", P::Float, -1, 1, 0, 0, nullptr, "", true },
        { "mixEnv",    "Mod > Mischung",   "> Mix",    "env", P::Float, -1, 1, 0, 0, nullptr, "", true },
        { "dropAmt",   "Pitch-Drop",       "Pitch-Drop", "env", P::Float, 0, 36, 0, 0, nullptr, "st", false },
        { "dropTime",  "Pitch-Drop Zeit",  "Drop-Zeit", "env", P::Float, 0.002f, 0.5f, 0.04f, 0.05f, nullptr, "s", false },
        { "dropCurve", "Pitch-Drop Kurve", "Drop-Kurve", "env", P::Float, 1, 4, 1, 0, nullptr, "", false },
        { "burstHits", "Anschlag-Serie (Clap)", "Serie",   "env", P::Int, 1, 6, 1, 0, nullptr, "", false },
        { "burstTime", "Anschlag-Serie Abstand", "Abstand", "env", P::Float, 4, 60, 11, 15, nullptr, "ms", false },
        // ---------------- LFO
        { "lfoWave",   "LFO Wellenform",   "Form",     "lfo", P::Choice, 0, 4, 0, 0, kWaves, "", true },
        { "lfoRate",   "LFO Rate",         "Rate",     "lfo", P::Float, 0.02f, 30, 5, 3, nullptr, "Hz", true },
        { "lfoSync",   "LFO Tempo-Sync",   "Sync",     "lfo", P::Bool, 0, 1, 0, 0, nullptr, "", false },
        { "lfoDiv",    "LFO Notenwert",    "Notenwert","lfo", P::Choice, 0, 13, 4, 0, kDivs, "", false },
        { "lfoPitch",  "LFO > Vibrato",    "Vibrato",  "lfo", P::Float, 0, 1, 0, 0, nullptr, "", true },
        { "lfoFilter", "LFO > Filter",     "> Filter", "lfo", P::Float, 0, 1, 0, 0, nullptr, "", true },
        { "lfoAmp",    "LFO > Tremolo",    "Tremolo",  "lfo", P::Float, 0, 1, 0, 0, nullptr, "", true },
        { "lfoDelay",  "LFO Verz\xc3\xb6gerung", "Delay", "lfo", P::Float, 0, 3, 0, 0, nullptr, "s", false },
        // ---------------- Voice
        { "synthOn",   "Synth An",         "Synth", "voice", P::Bool, 0, 1, 1, 0, nullptr, "", false },
        { "voiceMode", "Stimmen-Modus",    "Modus",    "voice", P::Choice, 0, 2, 0, 0, "Poly|Mono|Legato", "", false },
        { "glide",     "Glide",            "Glide",    "voice", P::Float, 0, 5, 0, 0.5f, nullptr, "s", false },
        { "velSens",   "Anschlagdynamik",  "Velocity", "voice", P::Float, 0, 1, 0.6f, 0, nullptr, "", false },
        { "bendRange", "Pitchbend-Bereich","Bend",     "voice", P::Int, 0, 24, 2, 0, nullptr, "st", false },
        { "wheelTarget","Modrad Ziel",     "Modrad",   "voice", P::Choice, 0, 3, 0, 0, "Filter|Vibrato|FM|Wellenform", "", false },
        { "wheelAmount","Modrad Menge",    "Modrad %", "voice", P::Float, 0, 1, 0.6f, 0, nullptr, "", false },
        { "synthChan", "Synth MIDI-Kanal", "Kanal",    "voice", P::Choice, 0, 16, 0, 0, kChan, "", false },
        { "synthLevel","Synth Lautst\xc3\xa4rke", "Pegel", "voice", P::Float, -48, 18, -6, 0, nullptr, "dB", false },
        // ---------------- Sampler
        { "smpOn",     "Sampler An",       "Sampler","smp", P::Bool, 0, 1, 0, 0, nullptr, "", false },
        { "smpMode",   "Sampler Modus",    "Modus",    "smp", P::Choice, 0, 1, 0, 0, "Klassisch|Granular", "", false },
        { "smpRoot",   "Sampler Grundton", "Grundton", "smp", P::Int, 0, 127, 60, 0, nullptr, "", false },
        { "smpTune",   "Sampler Transponierung", "Transp.", "smp", P::Int, -24, 24, 0, 0, nullptr, "st", false },
        { "smpFine",   "Sampler Fein",     "Fein",     "smp", P::Float, -100, 100, 0, 0, nullptr, "ct", false },
        { "smpKeytrack","Sampler Key-Tracking","Keytrack","smp", P::Bool, 0, 1, 1, 0, nullptr, "", false },
        { "smpReverse","Sampler R\xc3\xbc" "ckw\xc3\xa4rts", "R\xc3\xbc" "ckw.", "smp", P::Bool, 0, 1, 0, 0, nullptr, "", false },
        { "smpLoop",   "Sampler Loop",     "Loop",     "smp", P::Bool, 0, 1, 0, 0, nullptr, "", false },
        { "smpStart",  "Sampler Start",    "Start",    "smp", P::Float, 0, 1, 0, 0, nullptr, "", false },
        { "smpEnd",    "Sampler Ende",     "Ende",     "smp", P::Float, 0, 1, 1, 0, nullptr, "", false },
        { "smpLoopStart","Sampler Loop-Start","Loop A","smp", P::Float, 0, 1, 0.2f, 0, nullptr, "", false },
        { "smpLoopEnd","Sampler Loop-Ende","Loop B",   "smp", P::Float, 0, 1, 0.8f, 0, nullptr, "", false },
        { "smpA",      "Sampler Attack",   "Attack",   "smp", P::Float, 0.001f, 10, 0.002f, 0.4f, nullptr, "s", false },
        { "smpD",      "Sampler Decay",    "Decay",    "smp", P::Float, 0.005f, 15, 0.5f, 0.8f, nullptr, "s", false },
        { "smpS",      "Sampler Sustain",  "Sustain",  "smp", P::Float, 0, 1, 1, 0, nullptr, "", false },
        { "smpR",      "Sampler Release",  "Release",  "smp", P::Float, 0.005f, 15, 0.3f, 0.8f, nullptr, "s", false },
        { "smpVel",    "Sampler Anschlag", "Velocity", "smp", P::Float, 0, 1, 0.6f, 0, nullptr, "", false },
        { "smpChan",   "Sampler MIDI-Kanal","Kanal",   "smp", P::Choice, 0, 16, 0, 0, kChan, "", false },
        { "smpKeyLow", "Sampler Tastatur von","Von",   "smp", P::Int, 0, 127, 0, 0, nullptr, "", false },
        { "smpKeyHigh","Sampler Tastatur bis","Bis",   "smp", P::Int, 0, 127, 127, 0, nullptr, "", false },
        { "smpPan",    "Sampler Panorama", "Pan",      "smp", P::Float, -1, 1, 0, 0, nullptr, "", false },
        { "smpLevel",  "Sampler Lautst\xc3\xa4rke", "Pegel", "smp", P::Float, -48, 6, -6, 0, nullptr, "dB", false },
        { "smpKit",    "Drum-Sampler",     "Drum-Sampler", "smp", P::Bool, 0, 1, 0, 0, nullptr, "", false },
        { "grainSize", "Grain Gr\xc3\xb6\xc3\x9f" "e", "Gr\xc3\xb6\xc3\x9f" "e", "grain", P::Float, 5, 500, 80, 60, nullptr, "ms", false },
        { "grainDensity","Grain Dichte",   "Dichte",   "grain", P::Float, 1, 120, 25, 20, nullptr, "/s", false },
        { "grainPos",  "Grain Position",   "Position", "grain", P::Float, 0, 1, 0, 0, nullptr, "", false },
        { "grainScan", "Grain Scan-Tempo", "Scan",     "grain", P::Float, -2, 2, 1, 0, nullptr, "x", false },
        { "grainSpray","Grain Streuung",   "Streuung", "grain", P::Float, 0, 1, 0.05f, 0, nullptr, "", false },
        { "grainPitch","Grain Tonh\xc3\xb6hen-Zufall", "Pitch-Zuf.", "grain", P::Float, 0, 12, 0, 0, nullptr, "st", false },
        { "grainWidth","Grain Stereo-Breite","Breite", "grain", P::Float, 0, 1, 0.5f, 0, nullptr, "", false },
        { "smpCrush",  "Bitcrusher",       "Bits",     "smpfx", P::Float, 0, 1, 0, 0, nullptr, "", false },
        { "smpDownsample","Downsampling",  "Rate-Red.","smpfx", P::Float, 0, 1, 0, 0, nullptr, "", false },
        { "smpDrive",  "Sampler Drive",    "Drive",    "smpfx", P::Float, 0, 1, 0, 0, nullptr, "", false },
        { "smpFltMode","Sampler Filter Typ","Filter",  "smpfx", P::Choice, 0, 2, 0, 0, "Tiefpass|Bandpass|Hochpass", "", false },
        { "smpCutoff", "Sampler Cutoff",   "Cutoff",   "smpfx", P::Float, 20, 20000, 20000, 800, nullptr, "Hz", false },
        { "smpReso",   "Sampler Resonanz", "Resonanz", "smpfx", P::Float, 0, 1, 0.1f, 0, nullptr, "", false },
        // ---------------- Bass lab
        { "bassOn",     "Bass An",              "Bass",      "bass", P::Bool, 0, 1, 0, 0, nullptr, "", false },
        { "bassLib",    "Bass Quelle Library",  "Library-Bass",   "bass", P::Bool, 0, 1, 0, 0, nullptr, "", false },
        { "bassMode",   "Bass Modus",           "Modus",     "bass", P::Choice, 0, 2, 1, 0, "Sub|808|Reese", "", false },
        { "bassOct",    "Bass Oktave",          "Oktave",    "bass", P::Int, -2, 2, 0, 0, nullptr, "", false },
        { "bassShape",  "Bass Wellenform",      "Form",      "bass", P::Float, 0, 1, 0.1f, 0, nullptr, "", false },
        { "bassDrop",   "808 Pitch-Drop",       "Drop",      "bass", P::Float, 0, 24, 5, 0, nullptr, "st", false },
        { "bassDropTime","808 Drop-Zeit",       "Drop-Zeit", "bass", P::Float, 0.005f, 0.6f, 0.06f, 0.08f, nullptr, "s", false },
        { "bassA",      "Bass Attack",          "Attack",    "bass", P::Float, 0.001f, 2, 0.002f, 0.05f, nullptr, "s", false },
        { "bassDecay",  "Bass Decay",           "Decay",     "bass", P::Float, 0.05f, 10, 1.6f, 1.0f, nullptr, "s", false },
        { "bassS",      "Bass Sustain",         "Sustain",   "bass", P::Float, 0, 1, 0.0f, 0, nullptr, "", false },
        { "bassR",      "Bass Release",         "Release",   "bass", P::Float, 0.005f, 4, 0.15f, 0.3f, nullptr, "s", false },
        { "reeseDetune","Reese Verstimmung",    "Detune",    "bass", P::Float, 0, 1, 0.35f, 0, nullptr, "", false },
        { "reeseWidth", "Reese Stereo-Breite",  "Breite",    "bass", P::Float, 0, 1, 0.5f, 0, nullptr, "", false },
        { "reeseMove",  "Reese Bewegung",       "Bewegung",  "bass", P::Float, 0, 1, 0.3f, 0, nullptr, "", false },
        { "bassCutoff", "Bass Cutoff",          "Cutoff",    "bass", P::Float, 20, 20000, 2500, 600, nullptr, "Hz", false },
        { "bassReso",   "Bass Resonanz",        "Resonanz",  "bass", P::Float, 0, 1, 0.15f, 0, nullptr, "", false },
        { "bassFltEnv", "Bass Filter-H\xc3\xbcllkurve", "Filt-Env", "bass", P::Float, -1, 1, 0.0f, 0, nullptr, "", false },
        { "bassDistType","Bass Verzerrung Typ", "Verzerrung","bass", P::Choice, 0, 3, 0, 0, "Warm|Hart|Fold|Bitcrush", "", false },
        { "bassDrive",  "Bass Verzerrung",      "Drive",     "bass", P::Float, 0, 1, 0.2f, 0, nullptr, "", false },
        { "bassGlide",  "Bass Glide",           "Glide",     "bass", P::Float, 0, 1, 0.05f, 0.15f, nullptr, "s", false },
        { "bassGlideMode","Bass Glide-Modus",   "Glide-Modus","bass", P::Choice, 0, 1, 0, 0, "Nur Legato|Immer", "", false },
        { "bassBend",   "Bass Pitchbend-Bereich","Bend",     "bass", P::Int, 0, 24, 12, 0, nullptr, "st", false },
        { "bassMono",   "Bass Mono/Legato",     "Mono",      "bass", P::Bool, 0, 1, 1, 0, nullptr, "", false },
        { "bassChan",   "Bass MIDI-Kanal",      "Kanal",     "bass", P::Choice, 0, 16, 0, 0, kChan, "", false },
        { "bassKeyLow", "Bass Tastatur von",    "Von",       "bass", P::Int, 0, 127, 0, 0, nullptr, "", false },
        { "bassKeyHigh","Bass Tastatur bis",    "Bis",       "bass", P::Int, 0, 127, 127, 0, nullptr, "", false },
        { "bassLevel",  "Bass Lautst\xc3\xa4rke", "Pegel",  "bass", P::Float, -48, 6, -6, 0, nullptr, "dB", false },
        // sub layer: clean sine/triangle an octave below, unfiltered and undistorted
        { "bsubOn",     "Sub-Schicht An",       "Sub",       "bass", P::Bool, 0, 1, 0, 0, nullptr, "", false },
        { "bsubOct",    "Sub-Schicht Oktave",   "Sub-Okt.",  "bass", P::Int, -2, 0, -1, 0, nullptr, "", false },
        { "bsubShape",  "Sub-Schicht Form",     "Sub-Form",  "bass", P::Float, 0, 1, 0, 0, nullptr, "", false },
        { "bsubLevel",  "Sub-Schicht Pegel",    "Sub-Pegel", "bass", P::Float, 0, 1, 0.6f, 0, nullptr, "", false },
        // sample layer: a bass sample played chromatically, through filter and drive
        { "bsmpOn",     "Bass-Sample An",       "Sample",    "bass", P::Bool, 0, 1, 0, 0, nullptr, "", false },
        { "bsmpLevel",  "Bass-Sample Pegel",    "Smp-Pegel", "bass", P::Float, 0, 1, 0.8f, 0, nullptr, "", false },
        { "bsmpTune",   "Bass-Sample Tuning",   "Smp-Tune",  "bass", P::Int, -24, 24, 0, 0, nullptr, "st", false },
        { "bsmpRoot",   "Bass-Sample Grundton", "Smp-Root",  "bass", P::Int, 0, 127, 36, 0, nullptr, "", false },
        { "bsmpStart",  "Bass-Sample Start",    "Smp-Start", "bass", P::Float, 0, 0.5f, 0, 0, nullptr, "", false },
        // wobble LFO on the bass filter
        { "bLfoAmt",    "Bass Wobble Menge",    "Wobble",    "bass", P::Float, 0, 1, 0, 0, nullptr, "", false },
        { "bLfoRate",   "Bass Wobble Rate",     "Wob-Rate",  "bass", P::Float, 0.1f, 20, 2, 2, nullptr, "Hz", false },
        { "bLfoSync",   "Bass Wobble Tempo-Sync","Wob-Sync", "bass", P::Bool, 0, 1, 1, 0, nullptr, "", false },
        { "bLfoDiv",    "Bass Wobble Notenwert","Wob-Takt",  "bass", P::Choice, 0, 13, 7, 0, kDivs, "", false },
        { "bLfoShape",  "Bass Wobble Form",     "Wob-Form",  "bass", P::Choice, 0, 3, 0, 0, "Sinus|Dreieck|S\xc3\xa4ge ab|Rechteck", "", false },
        // bus: glue compressor and mono low end
        { "bassComp",   "Bass Druck (Kompressor)", "Druck",  "bass", P::Float, 0, 1, 0, 0, nullptr, "", false },
        { "bassMonoLo", "Bass Mono unter",      "Mono unter","bass", P::Float, 0, 300, 0, 0, nullptr, "Hz", false },
        { "kickOn",     "Kick An",              "Kick",      "kick", P::Bool, 0, 1, 1, 0, nullptr, "", false },
        { "kickSource", "Kick Quelle",          "Quelle",    "kick", P::Choice, 0, 1, 0, 0, "Synth-Kick|Sample", "", false },
        { "kickTone",   "Kick Grundton",        "Ton",       "kick", P::Float, 30, 120, 50, 0, nullptr, "Hz", false },
        { "kickPunch",  "Kick Punch",           "Punch",     "kick", P::Float, 0, 1, 0.6f, 0, nullptr, "", false },
        { "kickDecay",  "Kick Decay",           "Decay",     "kick", P::Float, 0.05f, 1.5f, 0.35f, 0.3f, nullptr, "s", false },
        { "kickClick",  "Kick Klick",           "Klick",     "kick", P::Float, 0, 1, 0.3f, 0, nullptr, "", false },
        { "kickTune",   "Kick-Sample Tuning",   "Tuning",    "kick", P::Int, -24, 24, 0, 0, nullptr, "st", false },
        { "kickLevel",  "Kick Lautst\xc3\xa4rke", "Pegel", "kick", P::Float, -48, 6, -3, 0, nullptr, "dB", false },
        { "bassOffset", "Bass-Einsatz nach Kick","Versatz",  "kick", P::Float, 0, 120, 0, 0, nullptr, "ms", false },
        { "kickDuck",   "Bass weicht der Kick", "Ducking",   "kick", P::Float, 0, 1, 0.5f, 0, nullptr, "", false },
        // ---------------- Sidechain
        { "scSource",   "Sidechain Quelle",     "Quelle",    "sc", P::Choice, 0, 2, 0, 0, "Aus|Sidechain-Eingang|MIDI-Trigger", "", false },
        { "scTarget",   "Sidechain Ziel",       "Ziel",      "sc", P::Choice, 0, 3, 0, 0, "Alles|Synth|Sampler|Bass-Labor", "", false },
        { "scAmount",   "Sidechain Tiefe",      "Tiefe",     "sc", P::Float, 0, 1, 0.7f, 0, nullptr, "", false },
        { "scThreshold","Sidechain Schwelle",   "Schwelle",  "sc", P::Float, -60, 0, -24, 0, nullptr, "dB", false },
        { "scAttack",   "Sidechain Attack",     "Attack",    "sc", P::Float, 0.1f, 50, 2, 5, nullptr, "ms", false },
        { "scRelease",  "Sidechain Release",    "Release",   "sc", P::Float, 10, 1000, 180, 150, nullptr, "ms", false },
        { "scChan",     "Sidechain MIDI-Kanal", "Trigger-Kanal","sc", P::Choice, 0, 15, 15, 0, "1|2|3|4|5|6|7|8|9|10|11|12|13|14|15|16", "", false },
        // ---------------- Scale lock
        { "scaleOn",   "Tonart-Sperre",        "Tonart",    "scale", P::Bool, 0, 1, 0, 0, nullptr, "", false },
        { "scaleRoot", "Tonart Grundton",      "Grundton",  "scale", P::Choice, 0, 11, 0, 0, "C|C#|D|D#|E|F|F#|G|G#|A|A#|H", "", false },
        { "scaleType", "Tonart Skala",         "Skala",     "scale", P::Choice, 0, 10, 1, 0, "Dur|Moll|Harmonisch Moll|Melodisch Moll|Dorisch|Phrygisch|Lydisch|Mixolydisch|Pentatonik Dur|Pentatonik Moll|Blues", "", false },
        { "scaleMode", "Tonart fremde T\xc3\xb6ne", "Fremde T\xc3\xb6ne", "scale", P::Choice, 0, 1, 0, 0, "Stumm|Auf Tonart einrasten", "", false },
        // ---------------- FX
        { "chorusMix", "Chorus Mix",       "Mix",      "fx", P::Float, 0, 1, 0, 0, nullptr, "", false },
        { "chorusRate","Chorus Rate",      "Rate",     "fx", P::Float, 0.05f, 5, 0.6f, 1, nullptr, "Hz", false },
        { "chorusDepth","Chorus Tiefe",    "Tiefe",    "fx", P::Float, 0, 1, 0.4f, 0, nullptr, "", false },
        { "delayMix",  "Delay Mix",        "Mix",      "fx", P::Float, 0, 1, 0, 0, nullptr, "", false },
        { "delaySync", "Delay Tempo-Sync", "Sync",     "fx", P::Bool, 0, 1, 1, 0, nullptr, "", false },
        { "delayDiv",  "Delay Notenwert",  "Notenwert","fx", P::Choice, 0, 13, 8, 0, kDivs, "", false },
        { "delayTime", "Delay Zeit",       "Zeit",     "fx", P::Float, 10, 2000, 350, 300, nullptr, "ms", false },
        { "delayFb",   "Delay Feedback",   "Feedback", "fx", P::Float, 0, 0.95f, 0.35f, 0, nullptr, "", false },
        { "delayPing", "Delay Ping-Pong",  "Ping-Pong","fx", P::Bool, 0, 1, 1, 0, nullptr, "", false },
        { "reverbMix", "Hall Mix",         "Mix",      "fx", P::Float, 0, 1, 0.12f, 0, nullptr, "", false },
        { "reverbSize","Hall Gr\xc3\xb6\xc3\x9f" "e", "Gr\xc3\xb6\xc3\x9f" "e", "fx", P::Float, 0, 1, 0.6f, 0, nullptr, "", false },
        { "reverbDamp","Hall D\xc3\xa4mpfung", "D\xc3\xa4mpfung", "fx", P::Float, 0, 1, 0.4f, 0, nullptr, "", false },
        { "fxWidth",   "Stereo-Breite",    "Breite",   "fx", P::Float, 0, 1, 0, 0, nullptr, "", false },
        { "master",    "Master",           "Master",   "fx", P::Float, -48, 6, 0, 0, nullptr, "dB", false },
        // rack: every module is off by default, so older sounds stay exactly as they were
        { "fxWidthMode","Stereo-Breite Art", "Art",    "fx", P::Choice, 0, 1, 0, 0, "Klar|Diffus", "", false },
        { "gateOn",    "Gate An",          "Gate",     "fx", P::Bool, 0, 1, 0, 0, nullptr, "", false },
        { "gateThr",   "Gate Schwelle",    "Schwelle", "fx", P::Float, -80, 0, -48, 0, nullptr, "dB", false },
        { "gateRel",   "Gate Release",     "Release",  "fx", P::Float, 5, 800, 80, 100, nullptr, "ms", false },
        { "compOn",    "Kompressor An",    "Kompressor","fx", P::Bool, 0, 1, 0, 0, nullptr, "", false },
        { "compThr",   "Kompressor Schwelle","Schwelle","fx", P::Float, -50, 0, -20, 0, nullptr, "dB", false },
        { "compRatio", "Kompressor Ratio", "Ratio",    "fx", P::Float, 1, 20, 4, 4, nullptr, ":1", false },
        { "compAtk",   "Kompressor Attack","Attack",   "fx", P::Float, 0.1f, 100, 10, 8, nullptr, "ms", false },
        { "compRel",   "Kompressor Release","Release", "fx", P::Float, 20, 1000, 120, 150, nullptr, "ms", false },
        { "compGain",  "Kompressor Aufholpegel","Aufholen","fx", P::Float, 0, 24, 3, 0, nullptr, "dB", false },
        { "trnAtk",    "Transienten Anschlag","Anschlag","fx", P::Float, -1, 1, 0, 0, nullptr, "", false },
        { "trnSus",    "Transienten Ausklang","Ausklang","fx", P::Float, -1, 1, 0, 0, nullptr, "", false },
        { "drvOn",     "Verst\xc3\xa4rker An", "Amp",    "fx", P::Bool, 0, 1, 0, 0, nullptr, "", false },
        { "drvType",   "Verst\xc3\xa4rker Typ","Typ",    "fx", P::Choice, 0, 5, 1, 0, "Warm|R\xc3\xb6hre|Crunch|High-Gain|Fuzz|Falter", "", false },
        { "drvGain",   "Verst\xc3\xa4rker Gain","Gain",  "fx", P::Float, 0, 1, 0.4f, 0, nullptr, "", false },
        { "drvBass",   "Verst\xc3\xa4rker B\xc3\xa4sse","B\xc3\xa4sse","fx", P::Float, -1, 1, 0, 0, nullptr, "", false },
        { "drvMid",    "Verst\xc3\xa4rker Mitten","Mitten","fx", P::Float, -1, 1, 0, 0, nullptr, "", false },
        { "drvTreble", "Verst\xc3\xa4rker H\xc3\xb6hen","H\xc3\xb6hen","fx", P::Float, -1, 1, 0, 0, nullptr, "", false },
        { "drvCab",    "Verst\xc3\xa4rker Box", "Box",   "fx", P::Choice, 0, 6, 0, 0, "Ohne|4x12 Modern|4x12 Vintage|2x12 Kombi|1x12 Klein|8x10 Bass|Radio", "", false },
        { "drvMix",    "Verst\xc3\xa4rker Mix", "Mix",   "fx", P::Float, 0, 1, 1, 0, nullptr, "", false },
        { "drvLevel",  "Verst\xc3\xa4rker Pegel","Pegel", "fx", P::Float, -24, 12, 0, 0, nullptr, "dB", false },
        { "eqOn",      "EQ An",            "EQ",       "fx", P::Bool, 0, 1, 0, 0, nullptr, "", false },
        { "eqCut",     "EQ Low-Cut",       "Low-Cut",  "fx", P::Float, 20, 1000, 20, 150, nullptr, "Hz", false },
        { "eqLow",     "EQ Tiefen",        "Tiefen",   "fx", P::Float, -18, 18, 0, 0, nullptr, "dB", false },
        { "eqMidF",    "EQ Mitten-Frequenz","Mitten Hz","fx", P::Float, 150, 8000, 1200, 1200, nullptr, "Hz", false },
        { "eqMid",     "EQ Mitten",        "Mitten",   "fx", P::Float, -18, 18, 0, 0, nullptr, "dB", false },
        { "eqHigh",    "EQ H\xc3\xb6hen",  "H\xc3\xb6hen", "fx", P::Float, -18, 18, 0, 0, nullptr, "dB", false },
        { "phsOn",     "Phaser An",        "Phaser",   "fx", P::Bool, 0, 1, 0, 0, nullptr, "", false },
        { "phsRate",   "Phaser Rate",      "Rate",     "fx", P::Float, 0.03f, 8, 0.4f, 0.8f, nullptr, "Hz", false },
        { "phsDepth",  "Phaser Tiefe",     "Tiefe",    "fx", P::Float, 0, 1, 0.7f, 0, nullptr, "", false },
        { "phsFb",     "Phaser Feedback",  "Feedback", "fx", P::Float, 0, 0.9f, 0.4f, 0, nullptr, "", false },
        { "phsMix",    "Phaser Mix",       "Mix",      "fx", P::Float, 0, 1, 0.5f, 0, nullptr, "", false },
        { "flgOn",     "Flanger An",       "Flanger",  "fx", P::Bool, 0, 1, 0, 0, nullptr, "", false },
        { "flgRate",   "Flanger Rate",     "Rate",     "fx", P::Float, 0.03f, 8, 0.25f, 0.8f, nullptr, "Hz", false },
        { "flgDepth",  "Flanger Tiefe",    "Tiefe",    "fx", P::Float, 0, 1, 0.6f, 0, nullptr, "", false },
        { "flgFb",     "Flanger Feedback", "Feedback", "fx", P::Float, -0.95f, 0.95f, 0.5f, 0, nullptr, "", false },
        { "flgMix",    "Flanger Mix",      "Mix",      "fx", P::Float, 0, 1, 0.5f, 0, nullptr, "", false },
        { "rngMix",    "Ringmodulator Mix","Mix",      "fx", P::Float, 0, 1, 0, 0, nullptr, "", false },
        { "rngFreq",   "Ringmodulator Frequenz","Frequenz","fx", P::Float, 5, 4000, 220, 300, nullptr, "Hz", false },
        { "trmOn",     "Tremolo An",       "Tremolo",  "fx", P::Bool, 0, 1, 0, 0, nullptr, "", false },
        { "trmType",   "Tremolo Art",      "Art",      "fx", P::Choice, 0, 2, 0, 0, "Tremolo|Auto-Pan|Zerhacker", "", false },
        { "trmSync",   "Tremolo Tempo-Sync","Sync",    "fx", P::Bool, 0, 1, 1, 0, nullptr, "", false },
        { "trmDiv",    "Tremolo Notenwert","Notenwert","fx", P::Choice, 0, 13, 8, 0, kDivs, "", false },
        { "trmRate",   "Tremolo Rate",     "Rate",     "fx", P::Float, 0.05f, 30, 5, 4, nullptr, "Hz", false },
        { "trmDepth",  "Tremolo Tiefe",    "Tiefe",    "fx", P::Float, 0, 1, 0.6f, 0, nullptr, "", false },
        { "lofOn",     "Lo-Fi An",         "Lo-Fi",    "fx", P::Bool, 0, 1, 0, 0, nullptr, "", false },
        { "lofBits",   "Lo-Fi Bits",       "Bits",     "fx", P::Float, 0, 1, 0.2f, 0, nullptr, "", false },
        { "lofRate",   "Lo-Fi Rate-Reduktion","Rate-Red.","fx", P::Float, 0, 1, 0.2f, 0, nullptr, "", false },
        { "lofWow",    "Lo-Fi Leiern",     "Leiern",   "fx", P::Float, 0, 1, 0.3f, 0, nullptr, "", false },
        { "lofNoise",  "Lo-Fi Knistern",   "Knistern", "fx", P::Float, 0, 1, 0.15f, 0, nullptr, "", false },
        { "lofTone",   "Lo-Fi Klang",      "Klang",    "fx", P::Float, 0, 1, 0.6f, 0, nullptr, "", false },
        { "delayType", "Delay Art",        "Art",      "fx", P::Choice, 0, 3, 0, 0, "Digital|Bandecho|Dunkel|Telefon", "", false },
        { "reverbType","Hall Art",         "Art",      "fx", P::Choice, 0, 5, 0, 0, "Klassik|Raum|Halle|Platte|Feder|Schimmer", "", false },
        { "reverbPre", "Hall Vorverz\xc3\xb6gerung","Pre-Delay","fx", P::Float, 0, 200, 0, 40, nullptr, "ms", false },
        { "reverbCut", "Hall Low-Cut",     "Low-Cut",  "fx", P::Float, 20, 1000, 20, 150, nullptr, "Hz", false },
        { "limOn",     "Limiter An",       "Limiter",  "fx", P::Bool, 0, 1, 0, 0, nullptr, "", false },
        { "limGain",   "Limiter Schub",    "Schub",    "fx", P::Float, 0, 24, 3, 0, nullptr, "dB", false },
        { "limCeil",   "Limiter Decke",    "Decke",    "fx", P::Float, -12, 0, -0.5f, 0, nullptr, "dB", false },
        // which modules run through the effects (the others go to the master dry)
        { "fxToSynth", "Effekte auf Synth","Synth",    "fx", P::Bool, 0, 1, 1, 0, nullptr, "", false },
        { "fxToSampler","Effekte auf Sampler","Sampler","fx", P::Bool, 0, 1, 1, 0, nullptr, "", false },
        { "fxToBass",  "Effekte auf Bass-Labor","Bass-Labor","fx", P::Bool, 0, 1, 1, 0, nullptr, "", false },
    };
    return d;
}

const std::vector<const char*>& quickAccessIds()
{
    static const std::vector<const char*> q {
        "cutoff", "reso", "fltEnv", "fltDrive", "oscAWave", "oscMix", "fmAmount", "synthLevel",       // Klang
        "ampA", "ampD", "ampS", "ampR", "modD", "pitchEnv", "lfoRate", "lfoPitch",                   // Huellkurven
        "bassMode", "bassDecay", "bassDrop", "bassDrive", "bassCutoff", "reeseDetune", "kickPunch", "bassLevel", // Bass
        "smpMode", "grainPos", "grainScan", "grainSize", "smpCrush", "smpCutoff", "smpR", "smpLevel", // Sampler
        "chorusMix", "delayMix", "delayFb", "reverbMix", "reverbSize", "scAmount", "scRelease", "master" // Effekte
    };
    return q;
}

const ParamDef* findDef (const juce::String& id)
{
    for (auto& d : paramDefs())
        if (id == d.id) return &d;
    return nullptr;
}

juce::StringArray choicesFor (const ParamDef& d)
{
    juce::StringArray s;
    if (d.choices != nullptr)
        s.addTokens (juce::String::fromUTF8 (d.choices), "|", "");
    return s;
}

juce::NormalisableRange<float> rangeFor (const ParamDef& d)
{
    if (d.type == PType::Int || d.type == PType::Choice || d.type == PType::Bool)
        return { d.min, d.max, 1.0f };
    juce::NormalisableRange<float> r (d.min, d.max);
    if (d.centre > 0) r.setSkewForCentre (d.centre);
    return r;
}

bool isSynthParam (const ParamDef& d)
{
    juce::String g (d.group);
    return g == "osc" || g == "flt" || g == "env" || g == "lfo" || g == "voice";
}
bool isSamplerParam (const ParamDef& d)
{
    juce::String g (d.group);
    return g == "smp" || g == "grain" || g == "smpfx";
}

static juce::String formatValue (const ParamDef& d, float v)
{
    juce::String u (d.unit);
    if (u == "Hz" && d.max <= 30) return juce::String (v, v < 1 ? 2 : 1) + " Hz";
    if (u == "Hz")  return v >= 1000 ? juce::String (v / 1000.0f, 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
    if (u == "s")   return v < 1 ? juce::String (juce::roundToInt (v * 1000)) + " ms" : juce::String (v, 2) + " s";
    if (u == "ms")  return juce::String (juce::roundToInt (v)) + " ms";
    if (u == "dB")  return juce::String (v, 1) + " dB";
    if (u == "ct")  return juce::String (juce::roundToInt (v)) + " ct";
    if (u == "st")  return juce::String (v, d.type == PType::Int ? 0 : 1) + " st";
    if (u == "x")   return juce::String (v, 2) + "x";
    if (u == "/s")  return juce::String (v, 1) + "/s";
    if (u == ":1")  return juce::String (v, 1) + ":1";
    if (d.type == PType::Int) return juce::String (juce::roundToInt (v));
    if (d.min < 0)  return juce::String (juce::roundToInt (v * 100)) + " %";
    if (d.max <= 1) return juce::String (juce::roundToInt (v * 100)) + " %";
    return juce::String (v, 2);
}

static juce::String noteName (int n) { return juce::MidiMessage::getMidiNoteName (n, true, true, 3); }

static bool isNoteParam (const ParamDef& d)
{
    const juce::String id (d.id);
    return id.endsWith ("KeyLow") || id.endsWith ("KeyHigh") || id == "smpRoot" || id == "bsmpRoot";
}

// What a person types into the host (info line, quick control, automation lane): the reverse of formatValue, with
// decimal comma, units, note names. Without this "2.5 kHz" would be read as 2.5 Hz.
static float parseValue (const ParamDef& d, const juce::String& text)
{
    auto t = text.trim().toLowerCase().replaceCharacter (',', '.').replace (juce::String::fromUTF8 ("\xe2\x88\x92"), "-");
    const juce::String u (d.unit);
    if (isNoteParam (d) && t.isNotEmpty() && ! juce::CharacterFunctions::isDigit (t[0]))
    {
        static const int semis[] = { 9, 11, 0, 2, 4, 5, 7 };                     // a b c d e f g
        const auto c = t[0] == 'h' ? (juce::juce_wchar) 'b' : t[0];
        if (c >= 'a' && c <= 'g')
        {
            int n = semis[c - 'a'], i = 1;
            if (t[i] == '#') { ++n; ++i; } else if (t[i] == 'b') { --n; ++i; }
            return juce::jlimit (d.min, d.max, (float) (n + 12 * (t.substring (i).trim().getIntValue() + 2)));       // C3 = 60, as in Cubase
        }
    }
    if (u == "dB" && t.startsWith ("-") && (t.contains ("oo") || t.contains ("inf") || t.contains (juce::String::fromUTF8 ("\xe2\x88\x9e")))) return d.min;
    float v = t.getFloatValue();
    if (u == "Hz" && t.containsChar ('k')) v *= 1000.0f;
    if (u == "s" && (t.contains ("ms") || (! t.containsChar ('s') && v > d.max))) v *= 0.001f;
    if (u == "ms" && t.containsChar ('s') && ! t.contains ("ms")) v *= 1000.0f;
    const bool percent = u.isEmpty() && d.type == PType::Float && (d.min < 0 || d.max <= 1);
    if (percent && (t.containsChar ('%') || ! (t.containsChar ('.') && std::abs (v) <= 1.0f))) v *= 0.01f;          // "0.5" stays 0.5, "50" is 50 %
    return juce::jlimit (d.min, d.max, v);
}

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    // Quick-access pages first: hosts and controllers such as Komplete Kontrol map
    // parameters in this order, eight per page.
    const auto& quick = quickAccessIds();
    for (int pass = 0; pass <= (int) groupDefs().size(); ++pass)
    {
        const bool isQuick = pass == 0;
        const GroupDef g = isQuick ? GroupDef { "quick", "Schnellzugriff" } : groupDefs()[(size_t) pass - 1];
        auto group = std::make_unique<juce::AudioProcessorParameterGroup> (g.id, juce::String::fromUTF8 (g.name), " | ");
        std::vector<const ParamDef*> list;
        if (isQuick) { for (auto* id : quick) list.push_back (findDef (id)); }
        else for (auto& d : paramDefs())
        {
            if (juce::String (d.group) != g.id) continue;
            if (std::find_if (quick.begin(), quick.end(), [&d] (const char* q) { return juce::String (q) == d.id; }) != quick.end()) continue;
            list.push_back (&d);
        }
        for (auto* dptr : list)
        {
            const ParamDef& d = *dptr;
            juce::ParameterID pid { d.id, 1 };
            auto name = juce::String::fromUTF8 (d.name);
            const ParamDef* dp = &d;
            switch (d.type)
            {
                // the unit is part of the text; as a label as well, hosts would show it twice
                case PType::Float:
                    group->addChild (std::make_unique<juce::AudioParameterFloat> (pid, name, rangeFor (d), d.def,
                        juce::AudioParameterFloatAttributes()
                            .withStringFromValueFunction ([dp] (float v, int) { return formatValue (*dp, v); })
                            .withValueFromStringFunction ([dp] (const juce::String& t) { return parseValue (*dp, t); })));
                    break;
                case PType::Int:
                    group->addChild (std::make_unique<juce::AudioParameterInt> (pid, name, (int) d.min, (int) d.max, (int) d.def,
                        juce::AudioParameterIntAttributes()
                            .withStringFromValueFunction ([dp] (int v, int) { return isNoteParam (*dp) ? noteName (v) : formatValue (*dp, (float) v); })
                            .withValueFromStringFunction ([dp] (const juce::String& t) { return juce::roundToInt (parseValue (*dp, t)); })));
                    break;
                case PType::Bool:
                    group->addChild (std::make_unique<juce::AudioParameterBool> (pid, name, d.def > 0.5f,
                        juce::AudioParameterBoolAttributes()
                            .withStringFromValueFunction ([] (bool v, int) { return juce::String (v ? "An" : "Aus"); })
                            .withValueFromStringFunction ([] (const juce::String& t)
                            {
                                const auto x = t.trim().toLowerCase();
                                return x == "an" || x == "ein" || x == "on" || x == "ja" || x == "true" || x.getIntValue() > 0;
                            })));
                    break;
                case PType::Choice:
                    group->addChild (std::make_unique<juce::AudioParameterChoice> (pid, name, choicesFor (d), (int) d.def));
                    break;
            }
        }
        layout.add (std::move (group));
    }
    return layout;
}

SynthParams makeSynthParams (const ValueGetter& g)
{
    SynthParams p;
    p.on = g ("synthOn") > 0.5f; p.level = g ("synthLevel"); p.channel = (int) g ("synthChan");
    p.oscAWave = g ("oscAWave"); p.oscBWave = g ("oscBWave");
    p.oscAType = (int) g ("oscAType"); p.oscBType = (int) g ("oscBType");
    p.oscATable = (int) g ("oscATable"); p.oscBTable = (int) g ("oscBTable");
    p.oscAWarpMode = (int) g ("oscAWarpMode"); p.oscBWarpMode = (int) g ("oscBWarpMode");
    p.oscAWarp = g ("oscAWarp"); p.oscBWarp = g ("oscBWarp");
    p.tableA = p.oscATable == customWavetableIndex() ? nullptr : builtinWavetable (p.oscATable);
    p.tableB = p.oscBTable == customWavetableIndex() ? nullptr : builtinWavetable (p.oscBTable);
    p.oscAOct = (int) g ("oscAOct"); p.oscBOct = (int) g ("oscBOct");
    p.oscASemi = g ("oscASemi"); p.oscBSemi = g ("oscBSemi");
    p.oscAFine = g ("oscAFine"); p.oscBFine = g ("oscBFine");
    p.oscANoise = g ("oscANoise"); p.oscBNoise = g ("oscBNoise");
    p.oscMix = g ("oscMix"); p.subLevel = g ("subLevel"); p.fmAmount = g ("fmAmount"); p.fmEnv = g ("fmEnv");
    p.pitchEnv = g ("pitchEnv"); p.dropAmt = g ("dropAmt"); p.dropTime = g ("dropTime"); p.dropCurve = g ("dropCurve"); p.burstHits = (int) std::round (g ("burstHits")); p.burstTime = g ("burstTime"); p.waveEnv = g ("waveEnv"); p.mixEnv = g ("mixEnv"); p.drift = g ("drift");
    p.uniVoices = juce::jlimit (1, 7, (int) std::round (g ("uniVoices"))); p.uniDetune = g ("uniDetune"); p.uniWidth = g ("uniWidth");
    p.fltMode = (int) g ("fltMode"); p.cutoff = g ("cutoff"); p.reso = g ("reso");
    p.fltEnv = g ("fltEnv"); p.fltKey = g ("fltKey"); p.fltDrive = g ("fltDrive");
    p.ampA = g ("ampA"); p.ampD = g ("ampD"); p.ampS = g ("ampS"); p.ampR = g ("ampR");
    p.modA = g ("modA"); p.modD = g ("modD"); p.modS = g ("modS"); p.modR = g ("modR");
    p.lfoWave = (int) g ("lfoWave"); p.lfoRate = g ("lfoRate"); p.lfoSync = g ("lfoSync") > 0.5f; p.lfoDiv = (int) g ("lfoDiv");
    p.lfoPitch = g ("lfoPitch"); p.lfoFilter = g ("lfoFilter"); p.lfoAmp = g ("lfoAmp"); p.lfoDelay = g ("lfoDelay");
    p.voiceMode = (int) g ("voiceMode"); p.glide = g ("glide"); p.velSens = g ("velSens"); p.bendRange = g ("bendRange");
    p.wheelTarget = (int) g ("wheelTarget"); p.wheelAmount = g ("wheelAmount");
    return p;
}

SamplerParams makeSamplerParams (const ValueGetter& g)
{
    SamplerParams p;
    p.on = g ("smpOn") > 0.5f; p.kit = g ("smpKit") > 0.5f; p.level = g ("smpLevel"); p.pan = g ("smpPan");
    p.channel = (int) g ("smpChan"); p.keyLow = (int) g ("smpKeyLow"); p.keyHigh = (int) g ("smpKeyHigh");
    p.root = (int) g ("smpRoot"); p.tune = g ("smpTune"); p.fine = g ("smpFine");
    p.keytrack = g ("smpKeytrack") > 0.5f; p.reverse = g ("smpReverse") > 0.5f; p.loop = g ("smpLoop") > 0.5f;
    p.start = g ("smpStart"); p.end = g ("smpEnd"); p.loopStart = g ("smpLoopStart"); p.loopEnd = g ("smpLoopEnd");
    p.mode = (int) g ("smpMode");
    p.grainSize = g ("grainSize"); p.density = g ("grainDensity"); p.position = g ("grainPos"); p.scan = g ("grainScan");
    p.spray = g ("grainSpray"); p.grainPitch = g ("grainPitch"); p.grainWidth = g ("grainWidth");
    p.crush = g ("smpCrush"); p.downsample = g ("smpDownsample"); p.drive = g ("smpDrive");
    p.fltMode = (int) g ("smpFltMode"); p.cutoff = g ("smpCutoff"); p.reso = g ("smpReso");
    p.ampA = g ("smpA"); p.ampD = g ("smpD"); p.ampS = g ("smpS"); p.ampR = g ("smpR"); p.velSens = g ("smpVel");
    return p;
}

FxParams makeFxParams (const ValueGetter& g)
{
    FxParams p;
    p.chorusMix = g ("chorusMix"); p.chorusRate = g ("chorusRate"); p.chorusDepth = g ("chorusDepth");
    p.delayMix = g ("delayMix"); p.delayTime = g ("delayTime"); p.delayFeedback = g ("delayFb");
    p.delaySync = g ("delaySync") > 0.5f; p.delayDiv = (int) g ("delayDiv"); p.pingPong = g ("delayPing") > 0.5f;
    p.width = g ("fxWidth"); p.reverbMix = g ("reverbMix"); p.reverbSize = g ("reverbSize"); p.reverbDamp = g ("reverbDamp");
    p.master = g ("master");
    p.widthMode = (int) g ("fxWidthMode");
    p.gateOn = g ("gateOn") > 0.5f; p.gateThr = g ("gateThr"); p.gateRel = g ("gateRel");
    p.compOn = g ("compOn") > 0.5f; p.compThr = g ("compThr"); p.compRatio = g ("compRatio"); p.compAtk = g ("compAtk"); p.compRel = g ("compRel"); p.compGain = g ("compGain");
    p.trnAtk = g ("trnAtk"); p.trnSus = g ("trnSus");
    p.drvOn = g ("drvOn") > 0.5f; p.drvType = (int) g ("drvType"); p.drvGain = g ("drvGain"); p.drvBass = g ("drvBass"); p.drvMid = g ("drvMid"); p.drvTreble = g ("drvTreble");
    p.drvCab = (int) g ("drvCab"); p.drvMix = g ("drvMix"); p.drvLevel = g ("drvLevel");
    p.eqOn = g ("eqOn") > 0.5f; p.eqCut = g ("eqCut"); p.eqLow = g ("eqLow"); p.eqMidF = g ("eqMidF"); p.eqMid = g ("eqMid"); p.eqHigh = g ("eqHigh");
    p.phsOn = g ("phsOn") > 0.5f; p.phsRate = g ("phsRate"); p.phsDepth = g ("phsDepth"); p.phsFb = g ("phsFb"); p.phsMix = g ("phsMix");
    p.flgOn = g ("flgOn") > 0.5f; p.flgRate = g ("flgRate"); p.flgDepth = g ("flgDepth"); p.flgFb = g ("flgFb"); p.flgMix = g ("flgMix");
    p.rngMix = g ("rngMix"); p.rngFreq = g ("rngFreq");
    p.trmOn = g ("trmOn") > 0.5f; p.trmType = (int) g ("trmType"); p.trmSync = g ("trmSync") > 0.5f; p.trmDiv = (int) g ("trmDiv"); p.trmRate = g ("trmRate"); p.trmDepth = g ("trmDepth");
    p.lofOn = g ("lofOn") > 0.5f; p.lofBits = g ("lofBits"); p.lofRate = g ("lofRate"); p.lofWow = g ("lofWow"); p.lofNoise = g ("lofNoise"); p.lofTone = g ("lofTone");
    p.delayType = (int) g ("delayType"); p.reverbType = (int) g ("reverbType"); p.reverbPre = g ("reverbPre"); p.reverbCut = g ("reverbCut");
    p.limOn = g ("limOn") > 0.5f; p.limGain = g ("limGain"); p.limCeil = g ("limCeil");
    return p;
}

BassParams makeBassParams (const ValueGetter& g)
{
    BassParams p;
    p.on = g ("bassOn") > 0.5f; p.lib = g ("bassLib") > 0.5f; p.mode = (int) g ("bassMode"); p.oct = (int) g ("bassOct"); p.shape = g ("bassShape");
    p.drop = g ("bassDrop"); p.dropTime = g ("bassDropTime"); p.a = g ("bassA"); p.decay = g ("bassDecay"); p.s = g ("bassS"); p.r = g ("bassR");
    p.detune = g ("reeseDetune"); p.width = g ("reeseWidth"); p.move = g ("reeseMove");
    p.cutoff = g ("bassCutoff"); p.reso = g ("bassReso"); p.fltEnv = g ("bassFltEnv"); p.distType = (int) g ("bassDistType"); p.drive = g ("bassDrive");
    p.glideAlways = (int) g ("bassGlideMode") == 1; p.bendRange = g ("bassBend");
    p.glide = g ("bassGlide"); p.mono = g ("bassMono") > 0.5f; p.channel = (int) g ("bassChan");
    p.keyLow = (int) g ("bassKeyLow"); p.keyHigh = (int) g ("bassKeyHigh"); p.level = g ("bassLevel");
    p.kickOn = g ("kickOn") > 0.5f; p.kickSource = (int) g ("kickSource"); p.kickTone = g ("kickTone"); p.kickPunch = g ("kickPunch");
    p.kickDecay = g ("kickDecay"); p.kickClick = g ("kickClick"); p.kickTune = (int) g ("kickTune"); p.kickLevel = g ("kickLevel");
    p.offsetMs = g ("bassOffset"); p.duck = g ("kickDuck");
    p.subOn = g ("bsubOn") > 0.5f; p.subOct = (int) g ("bsubOct"); p.subShape = g ("bsubShape"); p.subLevel = g ("bsubLevel");
    p.smpOn = g ("bsmpOn") > 0.5f; p.smpLevel = g ("bsmpLevel"); p.smpTune = (int) g ("bsmpTune"); p.smpRoot = (int) g ("bsmpRoot"); p.smpStart = g ("bsmpStart");
    p.lfoAmt = g ("bLfoAmt"); p.lfoRate = g ("bLfoRate"); p.lfoSync = g ("bLfoSync") > 0.5f; p.lfoDiv = (int) g ("bLfoDiv"); p.lfoShape = (int) g ("bLfoShape");
    p.comp = g ("bassComp"); p.monoLo = g ("bassMonoLo");
    return p;
}

SidechainParams makeSidechainParams (const ValueGetter& g)
{
    SidechainParams p;
    p.source = (int) g ("scSource"); p.target = (int) g ("scTarget"); p.midiChannel = (int) g ("scChan") + 1;
    p.amount = g ("scAmount"); p.threshold = g ("scThreshold"); p.attackMs = g ("scAttack"); p.releaseMs = g ("scRelease");
    return p;
}

bool scaleContains (int root, int type, int note)
{
    static const int masks[] = {
        0b101010110101, // major (bit i = semitone i, read from LSB)
        0b010110101101, // natural minor
        0b100110101101, // harmonic minor
        0b101010101101, // melodic minor
        0b011010101101, // dorian
        0b010110101011, // phrygian
        0b101011010101, // lydian
        0b011010110101, // mixolydian
        0b001010010101, // major pentatonic
        0b010010101001, // minor pentatonic
        0b010011101001, // blues
    };
    const int pc = ((note - root) % 12 + 12) % 12;
    return (masks[juce::jlimit (0, 10, type)] >> pc) & 1;
}

int scaleSnap (int root, int type, int note)
{
    for (int d = 0; d < 7; ++d)
    {
        if (note - d >= 0 && scaleContains (root, type, note - d)) return note - d;
        if (note + d <= 127 && scaleContains (root, type, note + d)) return note + d;
    }
    return note;
}

double divisionToBeats (int div)
{
    static const double beats[] = { 4.0, 2.0, 3.0, 4.0 / 3.0, 1.0, 1.5, 2.0 / 3.0, 0.5, 0.75, 1.0 / 3.0, 0.25, 0.375, 1.0 / 6.0, 0.125 };
    return beats[juce::jlimit (0, 13, div)];
}

juce::StringArray divisionNames() { ParamDef d {}; d.choices = kDivs; return choicesFor (d); }
} // namespace ef
