#include "Presets.h"

namespace ef
{
const std::vector<FactoryPreset>& factoryPresets()
{
    static const std::vector<FactoryPreset> p {
        { "Init", { { "synthLevel", -5.5f } } },
        { "Warmer Pad", { { "synthLevel", -1.6f }, { "oscAWave", 0.5f }, { "oscBWave", 0.5f }, { "oscBSemi", 0 }, { "oscBFine", 9 }, { "oscMix", 0.5f },
                          { "cutoff", 1800 }, { "reso", 0.2f }, { "fltEnv", 0.2f }, { "ampA", 0.9f }, { "ampD", 1.5f }, { "ampS", 0.8f },
                          { "ampR", 2.0f }, { "modA", 1.5f }, { "modD", 3.0f }, { "lfoPitch", 0.15f }, { "lfoRate", 0.3f }, { "chorusMix", 0.5f },
                          { "reverbMix", 0.35f }, { "drift", 0.4f } } },
        { "Glas-Glocke", { { "synthLevel", -8.0f }, { "oscAWave", 0.0f }, { "oscBWave", 0.0f }, { "oscBOct", 1 }, { "oscBSemi", 7 }, { "oscBFine", 0 },
                           { "fmAmount", 0.35f }, { "fmEnv", 0.4f }, { "oscMix", 0.1f }, { "fltMode", 0 }, { "cutoff", 12000 },
                           { "ampA", 0.002f }, { "ampD", 2.5f }, { "ampS", 0.0f }, { "ampR", 1.8f }, { "modD", 0.6f }, { "reverbMix", 0.3f } } },
        { "Sub-Bass", { { "synthLevel", 0.8f }, { "oscAWave", 0.2f }, { "oscBWave", 0.5f }, { "oscBOct", -1 }, { "oscBSemi", 0 }, { "oscBFine", 0 }, { "oscMix", 0.25f },
                        { "subLevel", 0.6f }, { "fltMode", 1 }, { "cutoff", 300 }, { "reso", 0.25f }, { "fltEnv", 0.35f }, { "modD", 0.25f },
                        { "ampA", 0.003f }, { "ampD", 0.4f }, { "ampS", 0.85f }, { "ampR", 0.12f }, { "voiceMode", 2 }, { "glide", 0.06f },
                        { "reverbMix", 0.0f } } },
        { "Saure Linie", { { "synthLevel", -6.9f }, { "oscAWave", 0.5f }, { "oscMix", 0.0f }, { "fltMode", 1 }, { "cutoff", 350 }, { "reso", 0.82f },
                           { "fltEnv", 0.65f }, { "fltDrive", 0.5f }, { "modD", 0.22f }, { "ampD", 0.3f }, { "ampS", 0.6f }, { "ampR", 0.08f },
                           { "voiceMode", 2 }, { "glide", 0.08f }, { "delayMix", 0.2f }, { "reverbMix", 0.05f } } },
        { "Pluck", { { "synthLevel", 1.9f }, { "oscAWave", 0.62f }, { "oscBWave", 0.5f }, { "oscBSemi", 12 }, { "oscMix", 0.3f }, { "fltMode", 0 }, { "cutoff", 600 },
                     { "reso", 0.3f }, { "fltEnv", 0.6f }, { "modD", 0.18f }, { "ampA", 0.001f }, { "ampD", 0.5f }, { "ampS", 0.0f },
                     { "ampR", 0.3f }, { "delayMix", 0.25f }, { "reverbMix", 0.2f } } },
        { "Geister-Chor", { { "synthLevel", 5.4f }, { "oscAWave", 0.1f }, { "oscANoise", 0.35f }, { "oscBWave", 0.3f }, { "oscBSemi", 0 }, { "oscBFine", -12 },
                            { "oscMix", 0.5f }, { "fltMode", 2 }, { "cutoff", 900 }, { "reso", 0.7f }, { "lfoFilter", 0.25f }, { "lfoRate", 0.2f },
                            { "lfoWave", 1 }, { "ampA", 1.4f }, { "ampS", 1.0f }, { "ampR", 2.5f }, { "chorusMix", 0.6f }, { "reverbMix", 0.5f } } },
        { "Metall-Perkussion", { { "synthLevel", -1.2f }, { "oscAWave", 0.75f }, { "oscBWave", 0.0f }, { "oscBOct", 2 }, { "oscBSemi", 3 }, { "oscBFine", 37 },
                                 { "fmAmount", 0.55f }, { "fmEnv", 0.3f }, { "pitchEnv", 0.25f }, { "modD", 0.08f }, { "fltMode", 3 },
                                 { "cutoff", 700 }, { "ampA", 0.001f }, { "ampD", 0.35f }, { "ampS", 0.0f }, { "ampR", 0.25f }, { "reverbMix", 0.25f } } },
        { "Kick-Synth", { { "synthLevel", 8.0f }, { "oscAWave", 0.0f }, { "oscMix", 0.0f }, { "pitchEnv", 0.42f }, { "modD", 0.07f }, { "modS", 0.0f }, { "cutoff", 4000 },
                          { "ampA", 0.001f }, { "ampD", 0.45f }, { "ampS", 0.0f }, { "ampR", 0.2f }, { "fltDrive", 0.4f }, { "reverbMix", 0.0f } } },
        { "Wind", { { "synthLevel", -0.1f }, { "oscANoise", 1.0f }, { "oscMix", 0.0f }, { "fltMode", 2 }, { "cutoff", 1200 }, { "reso", 0.75f }, { "lfoFilter", 0.45f },
                    { "lfoRate", 0.15f }, { "lfoWave", 4 }, { "ampA", 2.0f }, { "ampS", 1.0f }, { "ampR", 3.0f }, { "reverbMix", 0.45f } } },
        { "Lead Sync-Sweep", { { "synthLevel", -7.4f }, { "oscAWave", 0.55f }, { "oscBWave", 0.85f }, { "oscBSemi", 7 }, { "oscMix", 0.45f }, { "waveEnv", 0.4f },
                               { "modA", 0.4f }, { "modD", 1.2f }, { "modS", 0.3f }, { "cutoff", 3500 }, { "reso", 0.3f }, { "lfoPitch", 0.25f },
                               { "lfoDelay", 0.6f }, { "voiceMode", 2 }, { "glide", 0.05f }, { "delayMix", 0.2f }, { "reverbMix", 0.2f } } },
        { "Evolving Drone", { { "synthLevel", 4.6f }, { "oscAWave", 0.35f }, { "oscBWave", 0.65f }, { "oscBOct", -1 }, { "oscBFine", 4 }, { "oscMix", 0.5f },
                              { "mixEnv", -0.4f }, { "waveEnv", 0.5f }, { "modA", 6.0f }, { "modD", 8.0f }, { "modS", 0.5f }, { "cutoff", 900 },
                              { "fltEnv", 0.35f }, { "lfoFilter", 0.15f }, { "lfoRate", 0.08f }, { "ampA", 3.0f }, { "ampS", 1.0f }, { "ampR", 6.0f },
                              { "reverbMix", 0.55f }, { "reverbSize", 0.9f } } },
    };
    return p;
}


const std::vector<FactoryPreset>& bassPresets()
{
    static const std::vector<FactoryPreset> p {
        { "808 Klassik",     { { "bassLevel", -11.6f }, { "bassMode", 1 }, { "bassShape", 0.15f }, { "bassDrop", 4 }, { "bassDropTime", 0.05f }, { "bassDecay", 2.0f },
                               { "bassDrive", 0.25f }, { "kickOn", 0 } } },
        { "808 Verzerrt",    { { "bassLevel", -13.5f }, { "bassMode", 1 }, { "bassShape", 0.75f }, { "bassDrop", 7 }, { "bassDropTime", 0.08f }, { "bassDecay", 2.5f },
                               { "bassDistType", 0 }, { "bassDrive", 0.65f }, { "bassCutoff", 3500 }, { "kickOn", 0 } } },
        { "Trap Kick + 808", { { "bassLevel", -13.8f }, { "kickLevel", -10.8f }, { "bassMode", 1 }, { "bassShape", 0.3f }, { "bassDrop", 5 }, { "bassDecay", 2.2f }, { "bassDrive", 0.35f },
                               { "kickOn", 1 }, { "kickTone", 55 }, { "kickPunch", 0.75f }, { "kickDecay", 0.25f }, { "kickClick", 0.45f },
                               { "bassOffset", 12 }, { "kickDuck", 0.7f } } },
        { "House Kick + Sub",{ { "bassLevel", -13.5f }, { "kickLevel", -10.5f }, { "bassMode", 0 }, { "bassShape", 0.0f }, { "bassDecay", 0.6f }, { "bassS", 0.6f }, { "bassR", 0.08f }, { "bassDrive", 0.1f },
                               { "kickOn", 1 }, { "kickTone", 48 }, { "kickPunch", 0.55f }, { "kickDecay", 0.4f }, { "kickDuck", 0.85f } } },
        { "Reiner Sub",      { { "bassLevel", -12.8f }, { "bassMode", 0 }, { "bassShape", 0.0f }, { "bassA", 0.004f }, { "bassDecay", 1.0f }, { "bassS", 1.0f }, { "bassR", 0.12f },
                               { "bassDrive", 0.0f }, { "kickOn", 0 } } },
        { "Reese Dunkel",    { { "bassLevel", -13.3f }, { "bassMode", 2 }, { "reeseDetune", 0.45f }, { "reeseWidth", 0.4f }, { "reeseMove", 0.35f }, { "bassShape", 0.5f },
                               { "bassCutoff", 700 }, { "bassReso", 0.25f }, { "bassS", 1.0f }, { "bassDecay", 1.0f }, { "bassR", 0.2f },
                               { "bassDrive", 0.4f }, { "kickOn", 0 }, { "bassGlide", 0.03f } } },
        { "Reese Breit",     { { "bassLevel", -11.0f }, { "bassMode", 2 }, { "reeseDetune", 0.65f }, { "reeseWidth", 1.0f }, { "reeseMove", 0.6f }, { "bassShape", 0.3f },
                               { "bassCutoff", 2200 }, { "bassFltEnv", 0.3f }, { "bassS", 1.0f }, { "bassDecay", 1.0f }, { "bassR", 0.25f },
                               { "bassDistType", 2 }, { "bassDrive", 0.35f }, { "kickOn", 0 } } },
        { "DnB Reese + Kick",{ { "bassLevel", -14.9f }, { "kickLevel", -11.9f }, { "bassMode", 2 }, { "reeseDetune", 0.5f }, { "reeseWidth", 0.7f }, { "reeseMove", 0.5f }, { "bassCutoff", 1200 },
                               { "bassS", 1.0f }, { "bassR", 0.15f }, { "bassDrive", 0.5f }, { "kickOn", 1 }, { "kickTone", 52 }, { "kickPunch", 0.8f },
                               { "kickDecay", 0.22f }, { "kickDuck", 0.9f } } },
    };
    return p;
}
} // namespace ef
