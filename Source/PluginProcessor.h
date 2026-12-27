#pragma once
#include <array>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "Params.h"
#include "SynthEngine.h"
#include "SamplerEngine.h"
#include "Effects.h"
#include "SoundMatcher.h"
#include "Presets.h"
#include "PresetLibrary.h"
#include "BassEngine.h"
#include "Sidechain.h"
#include "Wavetable.h"
#include "DrumKit.h"
#include <unordered_map>

class EchoformProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    EchoformProcessor();
    ~EchoformProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override { flushRequest = true; }          // the host stops processing: nothing old may sound when it starts again
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "CELL"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    bool fxIdle() const { return fx.isIdle(); }       // nothing left to hear, effects asleep
    double getTailLengthSeconds() const override;           // follows release, delay and reverb (freeze, export, plug-in suspend)

    // one unnamed program: with a list of programs Cubase shows that list instead of its preset browser
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    void applyFactorySound (int index);
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---------------------------------------------------------------- API for the editor (message thread)
    juce::AudioProcessorValueTreeState apvts;
    juce::MidiKeyboardState keyboardState;
    juce::AudioFormatManager formatManager;

    bool loadSamplerFile (const juce::File& f, juce::String& error);
    void loadSamplerBuffer (const juce::AudioBuffer<float>& audio, double sr, const juce::String& name, const juce::String& path);
    ef::SampleData::Ptr getSample() const { return currentSample; }
    void getSamplerPlayPositions (juce::Array<float>& out) const;

    bool importReference (const juce::File& f, juce::String& error);
    const ef::SoundAnalysis& getReferenceAnalysis() const { return refAnalysis; }
    const std::vector<float>& getReferenceMono() const { return refMono; }
    double getReferenceRate() const { return refRate; }
    juce::String getReferenceName() const { return refName; }
    // loops/melodies: the importer cuts one note out; the full loop and its notes stay available
    bool referenceIsLoop() const { return refIsLoop; }
    const std::vector<float>& getReferenceLoop() const { return refLoop; }
    const std::vector<ef::NoteEvent>& getReferenceNotes() const { return refNotes; }
    double getReferenceTempo() const { return refTempo; }
    float getReferenceSide() const { return refSide; }
    const juce::AudioBuffer<float>& getReferenceStereo() const { return refStereo; }   // the recreated part, original channels
    bool exportReferenceMidi (const juce::File& f) const;
    void referenceToSampler();
    void startMatching (int quality);
    ef::SoundMatcher& getMatcher() { return matcher; }
    void applyMatchResult (int index);
    void previewReference();
    bool previewFile (const juce::File& f);
    bool loadKickFile (const juce::File& f, juce::String& error);
    bool loadBassSampleFile (const juce::File& f, juce::String& error);   // sample layer of the Bass-Labor (root detected)
    ef::SampleData::Ptr getBassSample() const { return bassSample; }
    bool loadWavetableFile (const juce::File& f, juce::String& error);
    const ef::Wavetable* tableForIndex (int index) const;   // message thread (UI preview)
    juce::String customWavetableName() const { return customTable != nullptr ? customTable->name : juce::String(); }
    ef::SampleData::Ptr getKickSample() const { return kickSample; }
    float getDuckReduction() const { return duckDisplay.load(); }
    bool isSidechainConnected() const;
    // optional outputs after the main one: a module with its own output leaves the main mix (dry, same level)
    enum DirectOut { outSynth, outSampler, outBass, outKick, numDirectOuts };
    bool isDirectOutActive (int which) const;

    // ---- listening: files (sample finder, import) play past the effects, library sounds play as a note of the loaded
    // sound. Both can be paused and stopped, share one volume, and end as soon as somebody plays a key.
    void stopPreview();                                     // fades out within a few milliseconds
    void pausePreview (bool shouldPause) { previewPaused = shouldPause; }
    bool isPreviewPaused() const { return previewPaused.load(); }
    bool isPreviewing() const { return previewPos.load() >= 0 || auditioning.load() || auditionCmd.load() == 1; }
    bool isFilePreview() const { return previewPos.load() >= 0; }
    float previewProgress() const;                          // 0..1 while a file plays, otherwise -1
    void seekPreview (float where);
    void audition (int note, float velocity, float seconds);
    int  auditionNote() const { return auditioning.load() ? auditionNoteNow.load() : -1; }
    float previewVolume() const { return previewVol.load(); }          // 0..1, 0.8 = the level of the sound itself
    void setPreviewVolume (float v);
    static float previewGainFor (float v) { return v * v / 0.64f; }
    void previewSample (ef::SampleData::Ptr s);

    // ---- drum sampler: 64 pads in four banks
    const ef::Pad& pad (int i) const { return kit[(size_t) i]; }
    void setPadSettings (int i, const ef::PadSettings& s);
    void setPadSample (int i, ef::SampleData::Ptr s, const juce::String& category, const juce::String& origin);
    bool loadPadFile (int i, const juce::File& f, juce::String& error);
    bool loadPadPreset (int i, const ef::PresetInfo& p, bool undoable = true);    // plays the library sound once in the background and keeps the recording
    void clearPad (int i);
    void swapPads (int a, int b);
    void copyPad (int from, int to);
    void clearKit();
    int  freePad (int from = 0) const;
    void hitPad (int i, float velocity);
    int  padForNote (int note) const;
    const ef::DrumEngine& padEngine() const { return sampler.pads(); }
    std::function<void()> onKitChanged;
    ef::SampleData::Ptr renderPreset (const ef::PresetInfo& p, double maxSeconds = 7.0);

    // ---- library bass inside the Bass-Labor
    bool applyLibraryBass (const ef::PresetInfo& p);
    juce::String bassPatchName() const { return bassPatch != nullptr ? bassPatch->name : juce::String(); }
    juce::String bassPatchId() const { return bassPatch != nullptr ? bassPatch->id : juce::String(); }
    float compReduction() const { return fx.gainReduction(); }

    void setParamValue (const juce::String& id, float realValue);
    float getParamValue (const juce::String& id) const;
    void pushUndoSnapshot();
    bool undo();
    void mutate (float amount);
    void randomize();
    void resetSynthToDefaults();
    void applyBassPreset (int index);
    // presets: complete patches (synth, bass lab, effects, which modules sound; the sampler only if it is on)
    static bool isPatchParam (const ef::ParamDef& d);
    bool loadLibraryPreset (const ef::PresetInfo& preset);
    bool saveUserPreset (const juce::File& f, const ef::PresetInfo* meta = nullptr);
    bool loadUserPreset (const juce::File& f);
    juce::String currentPresetId() const   { return apvts.state.getProperty ("presetId").toString(); }
    juce::String currentPresetName() const { return apvts.state.getProperty ("presetName").toString(); }
    void setCurrentPreset (const juce::String& id, const juce::String& name);
    static juce::File userPresetFolder();
    static juce::ValueTree defaultState();                  // every parameter at its default, synth only (for the host presets)

    std::atomic<float> outputLevel { 0.0f };
    // last output samples for the monitor screen on the effects page (written by the audio thread, read by the UI;
    // a torn read only shows as one odd dot, never as a glitch in the sound)
    static constexpr int scopeSize = 2048;
    std::array<std::atomic<float>, scopeSize> scopeL {}, scopeR {};
    std::atomic<int> scopeWrite { 0 };
    std::atomic<int64_t> scopeCount { 0 };       // samples written so far: tells the screen whether new audio arrived
    // A whole new sound arrives: fade out, swap every parameter in silence, start clean. Otherwise the tail of the
    // old sound would be bent through all half-loaded settings in between.
    struct SwapGuard
    {
        explicit SwapGuard (EchoformProcessor&);
        ~SwapGuard();
        EchoformProcessor& p;
    };
    juce::String lastLoadMessage;
    std::function<void()> onPresetLoaded;

private:
    void timerCallback() override;
    ef::ValueGetter getter() const;

    // Parameter values as the audio thread sees them. Hosts hand over one value per block; continuous controls travel
    // there across the block, so automation sounds the same at 32 and at 2048 samples. Nothing is computed while no
    // control moves.
    struct LiveParams
    {
        void init (juce::AudioProcessorValueTreeState&, const std::unordered_map<std::string, std::atomic<float>*>&);
        bool begin (bool snap);                             // new block; true if any value changed
        void advance (float where);                         // 0..1 inside the block
        void finish() { advance (1.0f); movers.clear(); }
        bool moving() const { return ! movers.empty(); }
        float get (const char* id) const;
    private:
        struct Move { int index; float from, to; };
        std::vector<std::atomic<float>*> source; std::vector<float> now, target; std::vector<char> smooth;
        std::vector<juce::NormalisableRange<float>> range; std::vector<Move> movers;
        // ids are string literals: their address finds the value without building a string
        struct Slot { const char* key = nullptr; int index = 0; };
        mutable std::array<Slot, 1024> slots {};
        const std::unordered_map<std::string, std::atomic<float>*>* byName = nullptr;
    };
    LiveParams live;
    ef::ValueGetter liveGetter;
    ef::FxParams fxNow;
    void applyLiveParams (double bpm);
    void setFxMakeup (float gain);
    static float makeupFor (float reverbMix) { return reverbMix > 0.001f ? 2.0f : 1.0f; }
    // Older versions doubled the dry level as soon as the reverb was on, and all sounds were levelled that way. The
    // factor now belongs to the loaded sound and no longer jumps when the reverb knob is moved.
    std::atomic<float> fxMakeup { 2.0f };
    std::atomic<bool> flushRequest { false }, snapRequest { true };
    double lastBpm = 0, expectedPpq = -1.0e9; bool wasPlaying = false;
    float directGain = 1;
    ef::SampleData::Ptr engineSample[3];                    // what the engines play (export waits for its band-limited copies)
    std::map<juce::String, float> synthValues() const;

    std::unordered_map<std::string, std::atomic<float>*> raw;
    ef::BassEngine bass;
    ef::Ducker ducker;
    juce::AudioBuffer<float> synthBuf, smpBuf, bassBuf, kickBuf, scBuf;
    std::vector<float> gains;
    std::vector<int> triggers;
    int noteMap[17][128];
    std::atomic<float> duckDisplay { 0.0f };
    ef::SampleData::Ptr kickSample, pendingKick;
    bool kickPending = false;
    ef::SampleData::Ptr bassSample, pendingBassSmp;
    bool bassSmpPending = false;
    ef::Wavetable::Ptr customTable, pendingTable, audioTable;
    enum Swap { swapNone, swapFadeOut, swapMuted, swapStart };
    std::atomic<int> swapState { swapNone };
    std::atomic<juce::uint32> lastBlockTime { 0 };
    int swapDepth = 0;
    bool tablePending = false;
    juce::ReferenceCountedArray<ef::Wavetable> tableKeepAlive;
    static ef::SampleData::Ptr makeSample (const juce::AudioBuffer<float>& audio, double sr, const juce::String& name, const juce::String& path,
                                           juce::MemoryBlock flac = {}, bool forPlaying = true);
    static constexpr double maxEmbedSeconds = 121.0;        // everything the sampler can load travels with the project
    static void writeSampleTree (juce::ValueTree& parent, const char* tag, ef::SampleData* s);
    void writeWavetable (juce::ValueTree& parent);
    ef::SampleData::Ptr tableAsSample; ef::Wavetable::Ptr tableAsSampleOf;
    static void encodeFlac (ef::SampleData& s);
    ef::SampleData::Ptr readSampleTree (const juce::ValueTree& t);
    ef::SynthEngine synth;
    ef::SamplerEngine sampler;
    ef::FxChain fx;

    // sample handover
    juce::SpinLock sampleLock;
    ef::SampleData::Ptr pendingSample, currentSample;
    bool samplePending = false;
    juce::ReferenceCountedArray<ef::SampleData> keepAlive;

    // reference sound (import)
    std::vector<float> refMono;
    double refRate = 44100.0;
    juce::String refName, refPath;
    ef::SoundAnalysis refAnalysis;
    bool refIsLoop = false;
    std::vector<float> refLoop;
    std::vector<ef::NoteEvent> refNotes;
    std::vector<ef::NoteCut> refExtras;
    double refTempo = 0;
    float refSide = 0, refHighShare = 1;
    float refPeak = 1;                     // peak of the reference mono fold-down (the analysis works peak-normalised)
    juce::AudioBuffer<float> refStereo;     // stereo image of the imported sound
    ef::SoundMatcher matcher;
    std::atomic<int> previewPos { -1 };
    juce::SpinLock previewLock;
    juce::AudioBuffer<float> previewBuf;                    // two channels
    double previewFrac = 0, previewRate = 44100.0;
    std::atomic<bool> previewPaused { false }, previewStop { false }, auditioning { false };
    std::atomic<int> auditionCmd { 0 }, auditionNoteReq { 60 }, auditionNoteNow { 60 };
    std::atomic<float> auditionVel { 0.8f }, auditionHold { 0.6f }, previewVol { 0.8f };
    float previewFade = 0, auditionGain = 1, holdFade = 1; juce::int64 auditionLeft = 0; bool auditionReleased = false, auditionCut = false;
    void keepSamplerDry(); juce::uint32 saveSettingsAt = 0;
    void startPreview (juce::AudioBuffer<float>&& stereo, double rate);
    void endAudition (float ms);
    static juce::File settingsFile();
    juce::AudioBuffer<float> dryBuf;                        // modules that go past the effects
    // drum sampler
    std::array<ef::Pad, ef::DrumEngine::numPads> kit; std::array<bool, ef::DrumEngine::numPads> padPending {}; bool anyPadPending = false;
    std::array<std::atomic<float>, ef::DrumEngine::numPads> padHit {}; std::atomic<bool> anyPadHit { false };
    void sendPad (int i);
    void writeKit (juce::ValueTree& parent) const; void readKit (const juce::ValueTree& t);
    std::unique_ptr<EchoformProcessor> recorder;            // a silent second instance that plays library sounds for the pads
    // library bass
    struct BassPatch { juce::String id, name; std::map<juce::String, float> values; };
    std::shared_ptr<BassPatch> bassPatch; ef::SynthParams pendingBassPatch; bool bassPatchPending = false;
    void setBassPatch (std::shared_ptr<BassPatch> p);
    void writeBassPatch (juce::ValueTree& parent) const; void readBassPatch (const juce::ValueTree& t);
    struct UndoStep { std::vector<float> values; float makeup = 2; ef::Wavetable::Ptr table; juce::String presetId, presetName; std::array<ef::Pad, ef::DrumEngine::numPads> kit; std::shared_ptr<BassPatch> bassPatch; };
    std::vector<UndoStep> undoStack;
    void useWavetable (ef::Wavetable::Ptr t);
    void resetPatch();
    juce::Random random;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EchoformProcessor)
    std::shared_ptr<int> lifeToken = std::make_shared<int> (0);
    // builds the band-limited copies of loaded samples without holding up loading; shared by all instances and kept
    // alive by them, so the last one to go waits for a running job
    struct MipBuilder { juce::ThreadPool pool { 1 }; };
    juce::SharedResourcePointer<MipBuilder> mipBuilder;
};
