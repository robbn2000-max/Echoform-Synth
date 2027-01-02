#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Core/Engine.h"

namespace st
{
enum P { pOn, pSolo, pFollow, pPlay, pLevel, pPan, pVel,
         pTune, pFine, pFormant, pKeepForm, pTape, pSpeed, pReverse, pKeyFollow, pQuant, pSwing,
         pRebuild, pWave, pCharacter, pOctave, pUnison, pSub, pBright, pBody, pNoise, pStroke, pSmear,
         pAttack, pLength, pPunch, pRing, pFilter, pCutoff, pReso,
         pDrive, pDriveType, pCrush, pComp, pLow, pHigh, pWidth,
         pTrem, pTremType, pTremDiv, pStutter, pStutPart,
         pDelay, pDelayDiv, pDelayType, pReverb, pReverbType, pReverbSize,
         pDuckBy, pDuck, pDuckRel, kSlotParams };
struct Def
{
    const char *id, *name; enum Kind { toggle, choice, number } kind; float lo, hi, def, mid; const char* choices; const char* unit; bool renders; const char* help;      // renders: the sound is computed anew in the background
    juce::String text (float v) const; juce::StringArray list() const;
};
const Def& def (int p);
juce::String paramId (int slot, int p);                                  // "s1_level"

class Params
{
public:
    explicit Params (juce::AudioProcessor&);
    juce::AudioProcessorValueTreeState state;
    float get (int slot, int p) const { return slots[slot][p]->load (std::memory_order_relaxed); }
    void set (int slot, int p, float v);                                 // real value; message thread
    void resetSlot (int slot);
    LiveParams live (int slot) const;
    // everything for the background renderer except the source and the tempo
    RenderSpec spec (int slot) const;
    std::atomic<float> *master, *keyRoot, *keyMode, *keyAuto, *transpose, *limiter, *clockMode;
private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    std::atomic<float>* slots[kSlots][kSlotParams];
};
} // namespace st
